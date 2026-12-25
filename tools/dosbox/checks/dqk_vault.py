#!/usr/bin/env python3
"""The Dark Queen of Krynn's vault in the original and in eclplay (DARK-QUEEN.md's step 4, part 43a:
dqk-43a-vault; docs/checks.md, "Checks against the original": dqk_vault). Flows (--flows, default
all of them):

A test block (tools/dqkecl.py) replaces block 1 of a copy of DISK3\\ECL.GLB, and the original runs
it from a saved game (the box's SAVE folder holds the save "bank" and the vault's file, see FILES),
with the seed set after the block's entry PRESS KEY:

    PRESS KEY; LOAD FILES 2 1; PICTURE 130; per visit: PRINTCLEAR "WELCOME TO THE BANK."; PRESS KEY;
    CLEARMONSTERS; SAVE 1 -> 0x31; COMBAT; SAVE 0 -> 0x31; PRINTCLEAR "GOOD DAY."; PRESS KEY;
    [PROGRAM 0, the camp]; ...; PRESS KEY; EXIT

The vault (COMBAT's menu, var 0x31) is the flows' subject. Each flow types its keys one group at a
time for the original, and in full for eclplay's run that ends at each group (--load of a copy of
the saved game in a folder of real files, --play, the same keys typed). Each group is compared: the
screen whole (the mouse's cursor too), the block's variables, the party's records (pointers masked),
the pool's coins 4-6, the pool's items and each record's items, RandSeed, and every VAULT*.DAT file
of the save folder (the same names, the same bytes); the frame advance must still be frozen.

- `coins` (vault empty, two visits): Money (400, the question again, Escape), the other 600 (Steel,
  Jewelry 1, Return alone), View's Deposit of a gem, Exit; the second visit's pool is the file's. The
  steps stop at each of the three questions.
- `signed` (vault some): CINDER's 60000 steel and 40000 gems shown as -5536 and -25536, put in
  whole; View's Deposit with Return; Escape leaves.
- `items` (vault v49): the readied sword's "Must be unreadied", the marked scroll (No, then Yes:
  50 in the vault), refused twice, Take's list of 50, BALTHIR refused, Exit: 50 items in the file.
- `full` (vault v50): 10 Arrows: "Vault is full!" stays through Down, Up and Rdy; Halve and Join wipe
  it; the readied sword halved is refused. Then one item is taken (49), the arrows go in (50) and the
  next is refused: the count goes down with Take.
- `take` (vault some): ROARK's sixteen items: Overloaded; all the money (Jewelry, Gems, Steel); the
  empty vault's file.
- `save` (vault some, two visits, the camp after each): 1005, an item refused and one in, Save as B
  (VAULTB.DAT is VAULTT.DAT), Begin and the second visit: 1012, Exit.
- `load` (vault some, one visit, the camp): money and a marked scroll in, out, Save B. Then each side
  starts a second run from the saved game B it wrote itself, its VAULTB.DAT beside it, with saved game A
  and a VAULTA.DAT of 49 items there too (B_FILES): the vault holds what B's does, and Exit writes
  VAULTT.DAT. The camp's own Load loads here (part 52b: the menu's Encamp, then the camp from main
  takes the load), but B is still loaded by a second run of each side, as the flow has always done.
- the shop's Drop (dqk_stock.py's `drop`) is the shop's, not here.

    python3 tools/dosbox/checks/dqk_vault.py [--workdir DIR] [--flows coins,signed,items,full,take,save,load] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import shutil
import struct
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: hlib, dqkecl
import checklib  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_fight  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_shops  # noqa: E402
import dqk_stock as S  # noqa: E402
import dqk_treasure as T  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402
from dqkecl import Block, imm, text, var  # noqa: E402

cokbox = checklib.cokbox
JUMP = dqk_ecl.JUMP
SEED = dqk_ecl.SEED
VARIABLES = dqk_ecl.VARIABLES
VAULT_VAR = 0x31  # COMBAT opens the vault where this is 1 (rules_dark_queen.c's COK_VAR_VAULT)
VAULT_SIZE = 866  # the file as shipped and as written: 12 coins, ffff, the count, 50 items of 17
ROLAND, TIMASALIN, CINDER, BALTHIR, ROARK = 0, 1, 2, 3, 4  # the bank save's members
ENTRY = "\\r"  # the block's entry PRESS KEY, typed by the original before its seed's keys
WELCOME = "\\r"  # the first visit's WELCOME PRESS KEY

E = S.entry
coins = S.coins


def _bank_items():
    return {ROLAND: [E(0x1C, x32=1), E(0xFB, x33=0x10, x36=0x85), E(0x01), E(0xF3), E(0x1C)],
            TIMASALIN: [], BALTHIR: [E(0x3D)], ROARK: [E(0x0A)] * 16}


def _bank_coins():
    return {ROLAND: coins(1000, 2, 3), TIMASALIN: coins(0), CINDER: coins(60000, 40000),
            BALTHIR: coins(0), ROARK: coins(5)}


# The bank save (fixtures43.py's 'bank'): ROLAND every coin, a readied long sword, a marked
# scroll, arrows, an unknown potion, a sword; TIMASALIN nothing; CINDER 60000 steel and 40000 gems;
# BALTHIR one item; ROARK sixteen items (the 0x0a entry) and 5 steel.
def bank_save():
    return S.rebuild(_bank_items(), _bank_coins())


# The vaults (fixtures43.py's VAULTS): the coins, then the items.
VAULTS = {
    "empty": ((0, 0, 0), []),
    "some": ((1000, 5, 7), [E(0x1C), E(0x01), E(0xF3)]),
    "v49": ((10, 0, 0), [E(0x0A)] * 48 + [E(0x01)]),
    "v50": ((0, 0, 0), [E(0x0A)] * 50),
}


def vault_bytes(name):
    """A vault's file as fixtures43.py writes it (its padding: the 17 bytes of ff, then ITEM.DAT)."""
    c, items = VAULTS[name]
    d = struct.pack("<3I2H", *c, 0xFFFF, len(items)) + b"".join(items)
    n = 50 - len(items)
    return d + ((b"\xff" * 17 + S.DAT)[:17 * n] if n else b"")


def block(o):
    """Block 1 of a flow: the entry PRESS KEY, the 3D view's files, the picture 130, each visit (the
    WELCOME, COMBAT with var 0x31 set, GOOD DAY, the camp's PROGRAM 0 when o's camp), EXIT."""
    b = Block()
    b.op("PRESS_KEY")
    b.op("LOAD_FILES", imm(2), imm(1))
    b.op("PICTURE", imm(130))
    for _ in range(o["visits"]):
        b.op("PRINTCLEAR", text("WELCOME TO THE BANK."))
        b.op("PRESS_KEY")
        b.op("CLEARMONSTERS")
        b.op("SAVE", imm(1), var(VAULT_VAR))
        b.op("COMBAT")
        b.op("SAVE", imm(0), var(VAULT_VAR))
        b.op("PRINTCLEAR", text("GOOD DAY."))
        b.op("PRESS_KEY")
        if o.get("camp"):
            b.op("PROGRAM", imm(0))
    b.op("PRESS_KEY")
    b.op("EXIT")
    return b


# The steps: (what, the keys typed at it). A step's keys are typed after the previous step's; the
# first step is the vault's menu, reached by ENTRY and WELCOME typed before it.
COINS_STEPS = [
    ("the vault's menu", ""),
    ("Money, Steel: the question", "m\\r"),
    ("400 steel, the question again, Escape: 0", "400\\r\\r\\e"),
    ("the other 600; Jewelry: the question", "\\r9999\\r\\v\\r"),
    ("Jewelry 1, Return alone: 0; the menu, the window clear", "1\\r\\v\\r\\r\\e"),
    ("View's Deposit, Gems: the question", "vd\\r"),
    ("a gem; the pool 1000, 1, 1", "1\\r\\e\\e"),
    ("Exit: GOOD DAY., VAULTT.DAT", "e"),
    ("the second visit: 1000, 1, 1", "\\r\\r"),
    ("Exit again", "e"),
]
SIGNED_STEPS = [
    ("the vault's menu", ""),
    ("CINDER: 60000 steel and 40000 gems, -5536 and -25536 shown, the pool 61000, 40004, 7",
     "\\v\\vm\\r60000\\r\\v\\r39999\\r\\e"),
    ("View's Deposit: Return: nothing", "vd\\r\\e\\e\\e\\r"),
    ("Escape leaves: GOOD DAY.", "\\e"),
]
ITEMS_STEPS = [
    ("the vault's menu", ""),
    ("ROLAND: Items, Deposit: Must be unreadied", "id"),
    ("the marked scroll: No; Yes: 50 in the vault", "\\vdndy"),
    ("refused twice", "dd\\e"),
    ("Take's list of 50, left", "ti\\e\\e"),
    ("BALTHIR refused; no Money on the bar", "\\v\\v\\vid\\e"),
    ("Exit: 50 items in the file, no padding", "e"),
]
FULL_STEPS = [
    ("the vault's menu", ""),
    ("10 Arrows: Vault is full!, still there after Down, Up and Rdy", "i\\v\\vd\\v\\^r"),
    ("the readied arrows: Must be unreadied; unreadied", "dr"),
    ("the text again; Halve wipes it", "dh"),
    ("again; Join wipes it", "dj"),
    ("the readied sword halved: refused", "\\v\\v\\vh"),
    ("Take's first item: 49 in the vault", "\\et\\r\\e"),
    ("the arrows go in: 50; the next is refused", "i\\v\\vdd"),
    ("Escape, Exit: 50 items in the file", "\\ee"),
]
TAKE_STEPS = [
    ("the vault's menu", ""),
    ("ROARK, sixteen items: Overloaded", "\\v\\v\\v\\vti\\r\\e"),
    ("all the money: Jewelry, Gems, Steel; Items Exit is left", "m\\r7\\r\\r5\\r\\r1000\\r"),
    ("TIMASALIN, who had nothing: all three; the menu without Take", "e\\^\\^\\^ti\\r\\r\\r"),
    ("Exit: an empty vault's file", "e"),
]
SAVE_STEPS = [
    ("the vault's menu", ""),
    ("1005", "m\\r5\\r\\e"),
    ("the readied sword refused, then 10 Arrows in", "id\\v\\vd\\e"),
    ("out, the camp's menu", "e\\r"),
    ("Save B: VAULTB.DAT is VAULTT.DAT", "sb"),
    ("Begin; the second visit, no picture", "b\\r"),
    ("1012", "m\\r7\\r\\e"),
    ("Exit: VAULTT.DAT new, VAULTB.DAT as the save left it", "e"),
]
# The camp's Load loads B in eclplay now (part 52b: a load asked, then main takes the camp from main), but
# each side still loads B by a second run (AGAIN_STEPS) from its own saved game, as the flow did before.
LOAD_STEPS = [
    ("the vault's menu", ""),
    ("1005", "m\\r5\\r\\e"),
    ("the marked scroll in", "i\\vdy\\e"),
    ("out, the camp's menu", "e\\r"),
    ("Save B", "sb"),
]
AGAIN_STEPS = [
    ("B loaded: the vault's menu", ""),
    ("Take's list: B's four items, 1005 steel", "ti"),
    ("Exit: VAULTT.DAT new, the others as they were", "\\e\\ee"),
]
B_FILES = ("SAVGAMB.QSV", "VAULTB.DAT")
FLOWS = {
    "coins": dict(opts=dict(visits=2, camp=False), vault="empty", steps=COINS_STEPS),
    "signed": dict(opts=dict(visits=1, camp=False), vault="some", steps=SIGNED_STEPS),
    "items": dict(opts=dict(visits=1, camp=False), vault="v49", steps=ITEMS_STEPS),
    "full": dict(opts=dict(visits=1, camp=False), vault="v50", steps=FULL_STEPS),
    "take": dict(opts=dict(visits=1, camp=False), vault="some", steps=TAKE_STEPS),
    "save": dict(opts=dict(visits=2, camp=True), vault="some", steps=SAVE_STEPS),
    "load": dict(opts=dict(visits=1, camp=True), vault="some", steps=LOAD_STEPS,
                 again=AGAIN_STEPS),
}


def vault_folder(box_root):
    return box_root / "c" / "DQK" / "SAVE"


def vault_files(folder):
    """The VAULT*.DAT files of a save folder: name -> bytes (any case; none if the folder is not)."""
    out = {}
    if folder.is_dir():
        for p in sorted(folder.iterdir()):
            if p.is_file() and p.name.upper().startswith("VAULT") and p.name.upper().endswith(".DAT"):
                out[p.name.upper()] = p.read_bytes()
    return out


def original(work, name, patched, flow, steps, letter="a", saves=None):
    """The original's state at each of STEPS (dqk_treasure.step_state with items) and the save folder's
    VAULT files after each step, from saved game LETTER. Its save folder is a box's own copy: its
    writes stay there. SAVES are more files of the folder (name: bytes)."""
    box_root = work / f"box-{name}"
    files = {**L.files(patched), "SAVE/SAVGAMA.QSV": bank_save(),
             "SAVE/VAULTA.DAT": vault_bytes(flow["vault"]),
             **{f"SAVE/{n}": data for n, data in (saves or {}).items()}}
    out = []
    with cokbox.Box(workdir=box_root, game="dark-queen", timeout=1500, files=files) as box:
        dqk_fight.enter(box, letter)
        T.freeze_frame(box)
        box.set_seed(SEED)
        box.keys(ENTRY + WELCOME)  # the entry PRESS KEY and WELCOME: the vault's menu
        for what, keys in steps:
            if keys:
                box.keys(keys)
            box.settled(quiet=1.0, tolerance=0)  # the state is read once the screen has settled
            state = T.step_state(box, what, items=True)
            state["files"] = vault_files(vault_folder(box_root))
            out.append(state)
    return out


def port(work, name, patched, qsv, vaults, typed, shots=False, mouse=False, letter="A"):
    """eclplay's run of the block from a folder of real files: the saved game (qsv, --load, by its
    LETTER) and the vaults; the keys TYPED after the entry. Its save folder is the one --saves names, made here and
    never linked to the user's. Returns (variables, the records, the state's lines, the transcript,
    the screen or None, the folder's VAULT files)."""
    folder = work / f"save-{name}"
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    data = bytearray(qsv)
    data[0x16 - 1] = JUMP
    (folder / f"SAVGAM{letter}.QSV").write_bytes(bytes(data))
    for vault_name, content in vaults.items():
        (folder / vault_name).write_bytes(content)
    records = work / f"port-{name}.records"
    state = work / f"port-{name}.state"
    shot_dir = work / f"port-{name}-shots"
    screen = work / f"port-{name}.bmp"
    items_path = work / f"port-{name}.items"
    for path in (records, state, screen, items_path):
        if path.exists():
            path.unlink()
    if shot_dir.exists():
        shutil.rmtree(shot_dir)
    extra = ["--load", str(folder / f"SAVGAM{letter}.QSV"), "--saves", str(folder), "--play",
             "--records", str(records), "--state", str(state), "--items", str(items_path)]
    extra += ["--shots", str(shot_dir)] if shots else ["--screen", str(screen)]
    extra += ["--mouse"] if mouse else []
    variables, _, _ = dqk_ecl.port(work, name, patched, typed=typed, extra=extra, block=None)
    data = records.read_bytes() if records.exists() else b""
    size = L.RECORD
    ported = [data[k:k + size] for k in range(0, max(len(data) - 3, 0), size)]
    lines = {}
    if state.exists():
        for line in state.read_text().splitlines():
            key, _, value = line.partition(" ")
            lines[key] = value
    if items_path.exists():
        for line in items_path.read_text().splitlines():
            fields = line.split()
            if fields[0] == "pool":
                lines["pool_items"] = fields[1:]
            else:
                lines.setdefault("member_items", []).append(fields[1:])
    transcript = (work / f"port-{name}.txt").read_text()
    if shots:
        waits = sorted(shot_dir.glob("*.bmp"), key=lambda p: int(p.stem)) if shot_dir.is_dir() else []
        picture = cokbox.RGBScreen.load(waits[-1]) if waits else None
    else:
        picture = cokbox.RGBScreen.load(screen) if screen.exists() else None
    return variables, ported, lines, transcript, picture, vault_files(folder)


def check_steps(v, work, patched, name, steps, found, qsv, vaults, letter="A"):
    """Each group: eclplay's run typed up to it (the entry, WELCOME, then the keys) agrees with the
    original's state there: its last screen whole (the cursor too), the variables, the records, the
    pool's coins and items, the party's items, RandSeed, the VAULT files, and the frame advance."""
    for i, ((what, _), o) in enumerate(zip(steps, found)):
        typed = WELCOME + "".join(keys for _, keys in steps[:i + 1])
        variables, ported, lines, transcript, shot, files = port(
            work, f"{name}-{i}", patched, qsv, vaults, typed, shots=True, mouse=True, letter=letter)
        v.check(o["waiting"], f"the original waits for a key at {what} ({name})")
        v.check(len(variables) == VARIABLES and "error:" not in transcript,
                f"eclplay runs to {what} with no error ({name})", transcript.strip()[-200:])
        if shot is not None:
            v.screen(f"the screen at {what} ({name})", o["shot"], shot, masks=[], work=work)
        else:
            v.check(False, f"eclplay saves the screen at {what} ({name})")
        differing = [a for a in range(1, VARIABLES + 1) if o["vars"][a - 1] != variables[a - 1]]
        v.check(not differing, f"the variables at {what} agree ({name})",
                ", ".join(f"{a:x}: original {o['vars'][a - 1]:02x}, port {variables[a - 1]:02x}"
                          for a in differing[:8]))
        want = [dqk_shops.masked(raw) for raw in o["records"]]
        have = [dqk_shops.masked(raw) for raw in ported]
        v.check(len(want) == len(have) and want == have,
                f"the party's records at {what} agree (pointers masked, {name})",
                f"{len(have)} records, the original {len(want)}")
        port_pool = tuple(int(x) for x in lines.get("pool", "").split())
        v.check(port_pool == o["pool"], f"the pool's coins 4-6 at {what} agree ({name})",
                f"original {o['pool']}, port {port_pool}")
        v.check(lines.get("seed") == o["seed"], f"RandSeed at {what} agrees ({name})",
                f"original {o['seed']}, port {lines.get('seed')}")
        T.check_items(v, what, o, lines, name)
        v.check(files == o["files"], f"the vault files at {what} agree ({name})",
                f"original {sorted((k, len(x)) for k, x in o['files'].items())}, "
                f"port {sorted((k, len(x)) for k, x in files.items())}")
        v.check(o["frozen"], f"the frame advance is still frozen at {what} ({name})")


def run_flow(v, work, patched, name):
    flow = FLOWS[name]
    steps = flow["steps"]
    found = original(work, name, patched, flow, steps)
    check_steps(v, work, patched, name, steps, found, bank_save(),
                {"VAULTA.DAT": vault_bytes(flow["vault"])})
    if "again" not in flow:
        return
    # The second run, from saved game B: each side's own B files, and an A with another vault.
    folders = {"original": vault_folder(work / f"box-{name}"),
               "eclplay": work / f"save-{name}-{len(steps) - 1}"}
    wrote = {side: {n: (folder / n).read_bytes() for n in B_FILES if (folder / n).is_file()}
             for side, folder in folders.items()}
    for side, files in wrote.items():
        v.check(sorted(files) == sorted(B_FILES), f"{side} wrote B's saved game and vault ({name})",
                ", ".join(files))
    if any(len(files) < len(B_FILES) for files in wrote.values()):
        return
    other = dict(flow, vault="v49")
    found = original(work, f"{name}-again", patched, other, flow["again"], letter="b",
                     saves=wrote["original"])
    mine = wrote["eclplay"]
    check_steps(v, work, patched, f"{name}-again", flow["again"], found, mine["SAVGAMB.QSV"],
                {"VAULTA.DAT": vault_bytes("v49"), "VAULTB.DAT": mine["VAULTB.DAT"]}, letter="B")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--workdir")
    parser.add_argument("--flows", default="coins,signed,items,full,take,save,load",
                        help="which flows: coins, signed, items, full, take, save, load (comma-separated)")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_vault")
    v = checklib.Verdict()
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    for flow in opts.flows.split(","):
        if flow not in FLOWS:
            parser.error(f"flow {flow}: one of {', '.join(FLOWS)}")
        patched = hlib.replace(glb, JUMP, dqkecl.assemble(block(FLOWS[flow]["opts"])))
        run_flow(v, work, patched, flow)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
