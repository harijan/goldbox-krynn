#!/usr/bin/env python3
"""The Dark Queen of Krynn's overland, read against the original in DOSBox-X (DARK-QUEEN.md's step 4, part 52a:
dqk-52a-overland; docs/checks.md, "Checks against the original": dqk_road).

Five flows (--flows, default all of them). Three play the shipped block 5 (the overland) from the saved game A
with the fixture below, typed by keys (walk, ev) or with the mouse on the overland's areas (mouse). Two run a test
block in place of block 1 of a copy of DISK3\\ECL.GLB (treas: a treasure outside 3D, then PROGRAM 9; event: a
wagon's picture, a temple and the overland's picture again):

    python3 tools/dosbox/checks/dqk_road.py [--flows walk,mouse] [--workdir DIR] [--verbose]

The original runs once per flow, its steps typed one after another. Each step is also run in eclplay alone, typed up to
that step (a fresh run of the port for each step), so that the port's state at a step is what the port reaches with
the keys of the steps so far. Each step is compared: the screen whole, the 1 KB of variables (a step's skipped ones
are said), the party's records (pointers masked), RandSeed (the port against the original, and against the measured
value the step gives), the mode and the facing (DS:c9f2; the port's from eclplay's --facing).

The port's state is what eclplay's --state and --vars hold after the run, and the run has ended by then: where the keys
run out in one of COMBAT's own menus, COMBAT still goes through its ending (5f07:0917: the mode 3 on the overland or 4,
variable 0x14 0 after the temple) before the files are written. At the wait itself the port has the original's values
(seen with gdb at the last key read: mode 6 in the treasure, mode 1 and variable 0x14 1 in the temple;
tests/test_monster.c checks the same). So at those steps (treas's five in the treasure, event's one in the temple) the
port's mode is not compared, nor variable 0x14 in the temple; the original's mode is still checked against the measured
one, and all the rest is compared.

run_flow's road_run(v, work, name, variables, members, block, steps, start_menu=False) is the runner the overland's
later flows (52b, 52c, 52e) import: variables are added to the fixture (and var 0x16 is 1 for a block), members is
dqk_levels.rebuild's, block is None (the shipped ECL) or a function of a dqkecl.Block that writes the block's ops
(its first op a PRESS_KEY, which the entry Return answers) and steps are S(keys, seed, mode, ...) rows, the
first being the start (keys ""). start_menu types the start menu's Load first, as eclplay's --start-menu does.

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import shutil
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: dqkecl, hlib
import checklib  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_ecl_misc  # noqa: E402,F401  (registers its opcodes)
import dqk_ecl_party  # noqa: E402,F401  (registers WHO)
import dqk_ecl_text  # noqa: E402,F401  (registers PRINTCLEAR, CLEAR_BOX)
import dqk_fight  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_levels  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_shops  # noqa: E402
import dqk_treasure as T  # noqa: E402
import dqk_view_mouse as M  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402
from dqkecl import Block, imm, var  # noqa: E402

cokbox = checklib.cokbox
SEED = dqk_ecl.SEED
GAME = ("--game", "dark-queen")
VARIABLES = dqk_ecl.VARIABLES
RECORD = 0x19E
# The saved game's changes, in hex addresses (the variables read as eclplay's --set and dqk_levels.rebuild take them).
FIXTURE = {0x16: 5, 0x22: 0, 0x24: 1, 0x3E: 0xF0, 0x25: 0x0C, 0x26: 8, 0x111: 0x0C, 0x112: 8, 0x10F: 1, 0x9E: 1,
           0x11: 2}
BLOCK_ONE = 1  # the block a test block replaces (dqk_ecl.JUMP)


def S(keys="", seed=None, mode=None, skip=(), facing=None, seed_compared=True, mode_compared=True, screen=True,
      selected=False):
    """One step: the keys typed at it; the original's measured RandSeed, mode and facing after them (None: no
    measured value; the two are compared all the same); the variables not compared (skip); whether RandSeed is
    compared between the two (False in a treasure's menu: its picture's frames advance with the clock); and
    whether the mode is (False where the keys run out in one of COMBAT's menus: the module's doc); and whether the
    screen is (False for a hover step that the port's keys end with Escape, as WHO's: the click after it compares);
    and whether the selected member's name is (DS:ad67 against --state's place; dqk_list's steps)."""
    return dict(keys=keys, seed=seed, mode=mode, skip=tuple(skip), facing=facing, seed_compared=seed_compared,
                mode_compared=mode_compared, screen=screen, selected=selected)


# ---- the test blocks (the overland's, from the probe's ops: PRESS KEY, the overland entered, ...) ----

def overland_start(b):
    """The overland entered: variable 0x22 1 then 0 (the shipped blocks do both), 0x24 1, the picture 0xf0
    (var 0x3e), the party at 12, 8, and the big picture."""
    b.op("SAVE", imm(1), var(0x22))
    b.op("SAVE", imm(0), var(0x22))
    b.op("SAVE", imm(1), var(0x24))
    b.op("SAVE", imm(0xF0), var(0x3E))
    b.op("SAVE", imm(12), var(0x25))
    b.op("SAVE", imm(8), var(0x26))
    b.op("PICTURE", var(0x3E))


def treas_block(b):
    """A treasure's end outside 3D: COMBAT with no monsters and the treasure's items, then PROGRAM 9 (the
    Encamp on the overland, which ends the run: NOT REACHED is not printed)."""
    b.op("PRESS_KEY")
    overland_start(b)
    b.op("PRESS_KEY")
    b.op("CLEARMONSTERS")
    b.op("TREASURE_ITEMS", imm(5), imm(0), imm(0), imm(0))
    b.op("COMBAT")
    b.op("PRINTCLEAR", dqkecl.text("BACK"))
    b.op("PRESS_KEY")
    b.op("PROGRAM", imm(9))
    b.op("PRINTCLEAR", dqkecl.text("NOT REACHED"))
    b.op("PRESS_KEY")


def event_block(b):
    """A wagon on the overland: the picture 131 and then 255; a temple (COMBAT with variable 0x14 set and no
    monsters, as block 5's priest has it), and the overland's picture again."""
    b.op("PRESS_KEY")
    overland_start(b)
    b.op("SAVE", imm(1), var(0x22))
    b.op("CLEAR_BOX")
    b.op("SAVE", imm(0), var(0x22))
    b.op("PRINTCLEAR", dqkecl.text("YOU CLIMB INTO A WAGON."))
    b.op("PICTURE", imm(131))
    b.op("PRESS_KEY")
    b.op("PICTURE", imm(255))
    b.op("PRESS_KEY")
    b.op("SAVE", imm(1), var(0x22))
    b.op("CLEAR_BOX")
    b.op("SAVE", imm(0), var(0x22))
    b.op("PICTURE", imm(138))
    b.op("CLEARMONSTERS")
    b.op("SAVE", imm(1), var(0x14))
    b.op("COMBAT")
    b.op("PRINTCLEAR", dqkecl.text("THEY BLESS YOU."))
    b.op("PRESS_KEY")
    b.op("PICTURE", var(0x3E))
    b.op("PRINTCLEAR", dqkecl.text(" "))


# ---- the flows: (variables added to the fixture, block or None, the steps; the first step is the start) ----

WALK = ({0x97: 6}, None, [
    S("", 0x3039),
    S(r"\^", 0xF5C73FF7), S(r"\>", 0xE238EB05), S(r"\v", 0x6A61C4E3), S(r"\<", 0xED699511),
    S(r"\#47", 0x7659370F), S("e", 0x7659370F, mode=2), S(r"\e", 0x3D79D4AE, mode=3),
    S(r"\#49", 0xDEF31FA4), S(r"\#4f", 0xFF55E92A),
])
EV = ({0x97: 0}, None, [
    S("", 0x3039),
    S(r"\^", 0xF5C73FF7), S(r"\>", 0xE238EB05), S(r"\v", 0x6A61C4E3), S(r"\>", 0xED699511),
    S(r"\v", 0x7659370F), S(r"\>", 0x23057A5D), S(r"\v", 0xC7D7027B), S(r"\<", 0x476726E9),
    S(r"\<", 0xE7DCB994),  # TROLLS ATTACK!
])
# The mouse's spots on the overland (the cursor over each, seed 3039), then the clicks (the areas' codes).
MOUSE_SPOTS = [(106, 74), (50, 74), (106, 30), (200, 74), (106, 150), (50, 30), (250, 20), (250, 150), (20, 150),
               (30, 190)]
MOUSE = ({0x97: 6}, None,
         [S("", 0x3039)] + [S(f"\\m{x},{y}.", 0x3039) for x, y in MOUSE_SPOTS] + [
             S("\\m106,30,1.", 0xF5C73FF7), S("\\m200,150,1.", 0xE238EB05), S("\\m112,83,1.", 0x6A61C4E3),
             S("\\m30,192,1.", 0x6A61C4E3, mode=2)])
TREAS = ({}, treas_block, [
    S("", 0x00F61BD0),
    # The treasure's menu (mode 6): the module's doc has why the port's mode is not compared there.
    *(S(keys, mode=6, seed_compared=False, mode_compared=False) for keys in (r"\r", "e", r"\r", r"\^", "e")),
    S(r"\e", 0xC005DD75, mode=3), S(r"\r", 0xC005DD75, mode=2), S(r"\>", 0xC005DD75),
    # The camp left: PROGRAM 9 ends the block's run (5f07:01ae), so the overland's menu comes with no
    # NOT REACHED on the screen; then a step there.
    S(r"\e", 0x720DA7DC, mode=3), S(r"\>", 0x720DA7DC, facing=2),
])
EVENT = ({}, event_block, [
    S("", 0xF17DDCAB),
    S(r"\r", 0xF17DDCAB),
    S(r"\r", 0xF17DDCAB, mode=1, skip=(0x14,), mode_compared=False),  # the temple's menu: the module's doc
    S("e", 0xAA723152, mode=3),
    S(r"\r", 0xF70E560A),
    S(r"\>", 0xF70E560A, facing=2),
])
FLOWS = {"walk": WALK, "ev": EV, "mouse": MOUSE, "treas": TREAS, "event": EVENT}


# ---- eclplay's runs of the port ----

def typed_keys(keys, last):
    """The keys one step types into eclplay: a mouse step is its click, or its hover (the last one ends
    the wait with a key: dqk_view_mouse.hover), else the keys without their wait ("~SECONDS" at the end, or
    alone: the original is left that long, eclplay has nothing to type)."""
    keys = keys.partition("~")[0]
    if not keys.startswith("\\m") or "\\h" in keys:
        return keys
    x, y, *button = keys[2:].rstrip(".").split(",")
    if button:
        return M.click(int(x), int(y))
    return M.hover(int(x), int(y)) if last else ""


def typed_upto(first, steps, k):
    """The keys eclplay is given for the state after step k: FIRST (the entry Return of a block), then the
    keys of steps 1..k (step 0 is the start)."""
    parts = [first]
    for j in range(1, k + 1):
        parts.append(typed_keys(steps[j]["keys"], last=j == k))
    return "".join(parts)


def draws(want):
    """Draws from the seed of the copy protection's two draws (dqk_lib.seed_before_begin) that reach WANT."""
    s = dqk_lib.seed_before_begin(SEED)
    s = (s * 0x6D25 + 1) % (1 << 32)
    s = (s * 0x6D25 + 1) % (1 << 32)
    n = 0
    while s != want:
        s = (s * 0x6D25 + 1) % (1 << 32)
        n += 1
        if n > 100000:
            raise cokbox.BoxError(f"no draws reach RandSeed {want:08x}")
    return n


def back(x, n):
    """X after N draws back."""
    for _ in range(n):
        x = (x - 1) * pow(0x6D25, -1, 1 << 32) % (1 << 32)
    return x


def member_name(raw):
    """A record's name (16 bytes, NUL-ended), or "" for no member."""
    return raw[:16].split(b"\0")[0].decode("latin-1")


def read_port(folder, name, log, shots):
    """The port's files after a run: the screen (its last shot), variables, state and records."""
    files = sorted(shots.glob("*.bmp"), key=lambda p: int(p.stem)) if shots.is_dir() else []
    rec = folder / "rec"
    raw = rec.read_bytes() if rec.exists() else b""
    state = {}
    if (folder / "state").exists():
        state = dict(line.split(" ", 1) for line in (folder / "state").read_text().splitlines() if " " in line)
    return dict(
        vars=(folder / "vars").read_bytes() if (folder / "vars").exists() else b"",
        st=state, log=log,
        facing=int((folder / "facing").read_text()) if (folder / "facing").exists() else None,
        rec=[raw[k:k + RECORD] for k in range(0, max(len(raw) - 3, 0), RECORD)],
        shot=cokbox.RGBScreen.load(files[-1]) if files else None)


def port_run(work, name, typed, qsv, glb, seed, start_menu=False, vault=None):
    """eclplay's run of the port with the saved game QSV (and its VAULTA.DAT, VAULT) and the patched ECL.GLB, typed
    TYPED, its RandSeed SEED at the start: the files are the variables, the state (mode, seed), the facing, the records, the
    screens."""
    folder = work / f"port-{name}"
    shutil.rmtree(folder, ignore_errors=True)
    (folder / "save").mkdir(parents=True)
    (folder / "save/SAVGAMA.QSV").write_bytes(qsv)
    if vault is not None:
        (folder / "save/VAULTA.DAT").write_bytes(vault)
    assets = folder / "assets"
    (assets / "DISK3").mkdir(parents=True)
    for entry in dqk_lib.ASSETS.iterdir():
        if entry.name == "DISK3":
            for x in entry.iterdir():
                if x.name != "ECL.GLB":
                    (assets / "DISK3" / x.name).symlink_to(x)
        elif entry.name != "SAVE":
            (assets / entry.name).symlink_to(entry)
    (assets / "DISK3/ECL.GLB").write_bytes(glb)
    keys = ("\\k\\ePLTAB" if start_menu else "") + typed
    start = ["--start-menu"] if start_menu else ["--load", str(folder / "save/SAVGAMA.QSV"), "--play"]
    args = [str(cokbox.ECLPLAY), *GAME, "--seed", str(seed), "--vars", str(folder / "vars"),
            "--keys", keys, *start, "--saves", str(folder / "save"), "--records", str(folder / "rec"),
            "--state", str(folder / "state"), "--facing", str(folder / "facing"),
            "--shots", str(folder / "shots"), "--mouse", str(assets)]
    result = subprocess.run(args, capture_output=True, text=True, cwd=cokbox.ROOT, timeout=300)
    log = result.stdout + result.stderr
    (work / f"port-{name}.txt").write_text(log)
    return read_port(folder, name, log, folder / "shots")


def original_step(box, keys):
    """One step typed in the original: a mouse step's pointer (and its click), else the keys, and then the
    step's wait ("~SECONDS" at the end, or alone), the state being read after it."""
    keys, _, seconds = keys.partition("~")
    if "\\h" in keys:  # a button held: \mX,Y,1.\hX,Y,N., "~SECONDS" how long
        press, there = (part.rstrip(".").split(",") for part in keys[2:].split("\\h"))
        box.hold(int(press[0]), int(press[1]), int(there[0]), int(there[1]), float(seconds))
        seconds = ""
    elif keys.startswith("\\m"):
        x, y, *button = keys[2:].rstrip(".").split(",")
        box.point(int(x), int(y))
        box.settle(0.5)
        if button:
            box.click(int(x), int(y))
    elif keys:
        box.keys(keys)
    if seconds:
        box.settle(float(seconds))


def original_state(box):
    """The original at a step: the screen, the variables, the records, RandSeed, the mode, the facing, the selected
    member's name and whether it waits for a key."""
    return dict(
        vars=dqk_fight.block_vars(box), rec=[r for _, r in L.records(box)],
        seed=f"{box.ds_dword(0xCA0E):08x}", mode=box.ds_word(0xAE57), dir=box.ds_byte(0xC9F2),
        selected=dqk_shops.selected_name(box), waiting=box.waiting())


def original_run(work, name, qsv, glb, first, steps, block, vault=None, turbo=None):
    """The original's states at each step: booted from the saved game as dqk_treasure's and dqk_fight's
    do, the seed set after the block's entry PRESS KEY (or the start), the steps typed one by one. turbo is the
    box's (None: its default)."""
    mouse = any(s["keys"].startswith("\\m") for s in steps)
    extra = {"extra_conf": M.CONF} if mouse else {}
    states = []
    files = {**L.files(glb), "SAVE/SAVGAMA.QSV": qsv}
    if vault is not None:
        files["SAVE/VAULTA.DAT"] = vault
    with M.ViewBox(workdir=work / f"box-{name}", game="dark-queen", timeout=1500, files=files, turbo=turbo,
                   **extra) as box:
        dqk_ecl.wait_screen(box)
        dqk_lib.escape_title(box)
        box.write((box.ds - 0x422E + 0x261B) * 16 + 0x05BE, b"\xcb")
        dqk_lib.load_saved_game(box, "a")
        box.keys("b")
        box.settled(tolerance=64)
        _, _, answer = dqk_lib.protection(box)
        box.keys(answer + "\\r")
        if block:
            dqk_ecl.wait_press_key(box)
        else:
            box.settled(quiet=1.5, tolerance=0)
        L.freeze_purges(box)
        T.freeze_frame(box)
        box.set_seed(SEED)
        if first:
            box.keys(first)
        for k, step in enumerate(steps):
            if k:
                original_step(box, step["keys"])
            t0 = time.monotonic()
            while not box.waiting() and time.monotonic() - t0 < 60:
                time.sleep(0.05)
            shot = box.settled(quiet=1.2, tolerance=0)
            shot.save_png(work / f"orig-{name}-{k:02d}.png")
            state = original_state(box)
            state["shot"] = shot
            states.append(state)
    return states


def road_run(v, work, name, variables, members, block, steps, start_menu=False, vault=None, turbo=None):
    """Compares the original's flow with the port's: the steps' states (see the module's doc), each checked and
    named in the verdict v. variables are added to FIXTURE (var 0x16 is 1 for a test block, which replaces block
    1); members is dqk_levels.rebuild's; block None (the shipped ECL) or a function of a dqkecl.Block; vault is the
    saved game's vault file (VAULTA.DAT's bytes, both sides' own copies), for a flow that opens the vault; turbo is
    original_run's."""
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    values = dict(FIXTURE)
    values.update(variables)
    first = ""
    if block is not None:
        values[0x16] = BLOCK_ONE
        b = Block()
        block(b)
        b.op("EXIT")  # the specs above end before their EXIT
        glb = hlib.replace(glb, BLOCK_ONE, dqkecl.assemble(b))
        first = "\\r"
    qsv = dqk_levels.rebuild(values, members)
    # The port's --seed: for a shipped block (or the start menu) the entry's draws are measured once, a test block
    # needs none (its PRESS KEY is at the seed the protection leaves, as the original's is).
    back_by = 0
    if block is None or start_menu:
        entry = port_run(work, f"{name}-entry", "", qsv, glb, dqk_lib.seed_before_begin(SEED), start_menu)
        back_by = draws(int(entry["st"]["seed"], 16))
    seed = back(dqk_lib.seed_before_begin(SEED), back_by)
    states = original_run(work, name, qsv, glb, first, steps, block is not None, vault, turbo)
    for k, (step, o) in enumerate(zip(steps, states)):
        label = f"{name} {step['keys'] or 'the start'}"
        typed = typed_upto(first, steps, k)
        p = port_run(work, f"{name}-{k:02d}", typed, qsv, glb, seed, start_menu, vault)
        v.check(o["waiting"], f"the original waits for a key at {label}")
        last = p["log"].strip().splitlines()[-1:] or [""]
        v.check(p["st"].get("seed") is not None and "error:" not in p["log"],
                f"eclplay runs to {label} with no error", last[0])
        if o["waiting"]:
            v.check(last[0].startswith("(out of keys"), f"eclplay waits at {label} (its keys are out)", last[0])
        if not step.get("screen", True):
            pass
        elif p["shot"] is not None:
            v.screen(f"the screen at {label}", o["shot"], p["shot"], work=work)
        else:
            v.check(False, f"eclplay saves the screen at {label}")
        skip = set(step["skip"])
        differing = [a for a in range(1, VARIABLES + 1)
                     if a not in skip and o["vars"][a - 1] != p["vars"][a - 1]]
        v.check(len(p["vars"]) >= VARIABLES and not differing, f"the variables at {label} agree",
                ", ".join(f"{a:x}: original {o['vars'][a - 1]:02x}, port {p['vars'][a - 1]:02x}"
                          for a in differing[:8]))
        want = [dqk_shops.masked(raw) for raw in o["rec"]]
        have = [dqk_shops.masked(raw) for raw in p["rec"]]
        v.check(want == have, f"the party's records at {label} agree (pointers masked)",
                f"{len(have)} records, the original {len(want)}")
        if step["selected"]:
            at = int(p["st"].get("selected", -1))
            v.value(f"the selected member at {label} agrees", member_name(o["selected"]),
                    member_name(p["rec"][at][dqk_shops.NAME:]) if 0 <= at < len(p["rec"]) else "")
        if step["seed_compared"]:
            v.value(f"RandSeed at {label} agrees", o["seed"], p["st"].get("seed"))
        if step["seed"] is not None:
            v.value(f"RandSeed at {label}, measured", f"{step['seed']:08x}", o["seed"])
        if step["mode_compared"]:
            v.value(f"the mode at {label} agrees", o["mode"], int(p["st"].get("mode", -1)))
        if step["mode"] is not None:
            v.value(f"the mode at {label}, measured", step["mode"], o["mode"])
        v.value(f"the facing at {label} agrees", o["dir"], p["facing"])
        if step["facing"] is not None:
            v.value(f"the facing at {label}, measured", step["facing"], o["dir"])
    return states


def run_flow(v, work, name):
    variables, block, steps = FLOWS[name]
    road_run(v, work, name, variables, {}, block, steps)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) + " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_road")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in FLOWS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        run_flow(v, work, name)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
