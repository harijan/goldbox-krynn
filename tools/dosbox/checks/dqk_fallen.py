#!/usr/bin/env python3
"""A battle that starts with a member who is not active, in the original and in eclplay (DARK-QUEEN.md's step 4,
part 52d: dqk-52d-fallen; docs/checks.md, "Checks against the original": dqk_fallen). One flow, `bodies` (--flows,
default that one).

Saved game A with three members changed (dqk_modify): member 1 (index 0), member 4 (index 3) and member 5 (index 4)
are not active (+0x18b 0) with status 6, 7 and 8 (+0x64) and no hit points (+0x198 0). A test block (tools/dqkecl.py)
replaces block 1 of a copy of DISK3\\ECL.GLB:

    PRESS KEY; LOAD FILES 2 1, SAVEs of the square and a PRESS KEY (dqk_ecl_flow.start_files); CLEARMONSTERS;
    LOAD MONSTER 2 x2; COMBAT; PRESS KEY; EXIT

The original runs it from the copy: the first PRESS KEY is answered by Return (the port's entry too), then the seed is
set to 0x3039 at the second PRESS KEY (`start`), and the battle begins at the second's Return (`battle`); the keys
q and q follow at the command menu (`q`, `qq`). At each of these the original's state is read: the screen, the 1 KB of
variables, RandSeed, the mode, the records (pointers masked), the combat blocks, the turn list, the battlefield (its cells,
occupants and header), the combatants, the effect chains and the body table (DS:c5d3 the count, DS:c526 + 9k the entries:
the character's far pointer, x and y as words, the cell). The RandSeed values measured in the original (3039, d2c1100d,
738e8f8e, 5202e7e7) are asserted: a difference is a difference in the block, not a seed to fit.

eclplay (--load of a copy of the modified save, --play, the keys typed after its entry Return) stops at each of the same
points; its --screen, --vars, --state (mode, seed), --records, --blocks, --turns, --field (the battlefield, the combatants
and its body table) and --effects must agree with the original's there, with no key left unread. The body table is
what the placement's 59c7:1c0d makes: members 1 and 4 are bodies (index 0 with cell 0x1f, index 3 with cell 0x1e at the
original's combatant positions), member 5 (status 8) is not, and the battle's footprints of the three are 0.

    python3 tools/dosbox/checks/dqk_fallen.py [--flows bodies] [--workdir DIR] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import re
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: hlib, dqkecl
import checklib  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_ecl_flow  # noqa: E402
import dqk_fight as F  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_modify  # noqa: E402
import dqk_views  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402
from dqkecl import Block, imm  # noqa: E402

cokbox = checklib.cokbox
JUMP = dqk_ecl.JUMP
SEED = dqk_ecl.SEED              # 0x3039: set at the block's second PRESS KEY
VARIABLES = dqk_ecl.VARIABLES
FLOWS = ("bodies",)

# Saved game A's members 1, 4 and 5 (indexes 0, 3 and 4): not active, status 6, 7 and 8, no hit points.
CHANGES = {0: {0x18B: 0, 0x64: 6, 0x198: 0},
           3: {0x18B: 0, 0x64: 7, 0x198: 0},
           4: {0x18B: 0, 0x64: 8, 0x198: 0}}
# The body table (59c7:1c0d's): the count, then entries of 9 bytes from k = 1 (+0 far pointer, +4 x, +6 y, +8 cell).
BODY_COUNT = 0xC5D3
BODY_TABLE = 0xC526
BODY_SIZE = 9
# The RandSeed values measured in the original, at each step (the seed read after each).
SEEDS = {"start": 0x3039, "battle": 0xD2C1100D, "q": 0x738E8F8E, "qq": 0x5202E7E7}
# The steps: the name, the keys typed at the block's second PRESS KEY and after (for eclplay, after its entry Return).
STEPS = [("start", "", None), ("battle", "\\r", None), ("q", "\\rq", None), ("qq", "\\rqq", None)]
# eclplay's stop where its keys run out at a wait: its block's last line (the wait's pc).
STOP = re.compile(r"\(out of keys in block 1 at [0-9a-f]{4}\)")
BATTLE_STOP = F.BATTLE_STOP
# The party members that are bodies: (party index, cell), in the table's order (k = 1, 2).
BODIES = [(0, 0x1F), (3, 0x1E)]
# The party's combatants (n = index + 1) of the members that are bodies, and of the one that is not (member 5).
COMBATANT = {0: 1, 3: 4, 4: 5}


def changed_save():
    """Saved game A with CHANGES (dqk_modify's bytes: the file keeps its size)."""
    return dqk_modify.modified({}, CHANGES)


def block():
    """The entry PRESS KEY, the square's LOAD FILES and PRESS KEY (dqk_ecl_flow.start_files), CLEARMONSTERS, a
    LOAD MONSTER of two SHARKMEN, COMBAT, a PRESS KEY, EXIT."""
    b = Block()
    b.op("PRESS_KEY")
    dqk_ecl_flow.start_files(b, 1)
    b.op("CLEARMONSTERS")
    b.op("LOAD_MONSTER", imm(2), imm(2), imm(2))
    b.op("COMBAT")
    b.op("PRESS_KEY")
    b.op("EXIT")
    return b


def patched():
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    return hlib.replace(glb, JUMP, dqkecl.assemble(block()))


def bodies_of_box(box, records):
    """The original's body table: (k, party index, x, y, cell) for each entry the count DS:c5d3 names. The index is the
    member's place in the list (its far pointer against the records'), -1 for none."""
    count = box.ds_byte(BODY_COUNT)
    out = []
    for k in range(1, count + 1):
        raw = box.ds_read(BODY_TABLE + BODY_SIZE * k, BODY_SIZE)
        off, seg = struct.unpack_from("<HH", raw, 0)
        x, y = struct.unpack_from("<hh", raw, 4)
        index = next((i for i, (ptr, _) in enumerate(records) if ptr == (seg, off)), -1)
        out.append((k, index, x, y, raw[8]))
    return out


def snap(box, full):
    """The original's state at a key wait: its screen, RandSeed, the mode, the variables, the records (raw), and (FULL,
    at the battle) the battlefield, the combatants, the combat blocks, the turn list, the effect chains and the body table."""
    shot = box.screenshot()
    records = L.records(box)
    d = dict(shot=shot, seed=box.ds_dword(L.DS_SEED), mode=box.ds_word(L.DS_MODE),
             vars=F.block_vars(box), records=[raw.hex() for _, raw in records],
             bodies=bodies_of_box(box, records))
    if full:
        d.update(F.snapshot(box))
    return d


def port(work, patched_glb, name, typed, save):
    """eclplay's run from the copy of the save, typed after its entry Return: its variables, its last line, and the
    files its state is read from (base: field, records, blocks, turns, effects, bmp; state for the mode and RandSeed)."""
    base = work / f"port-{name}"
    entry = F.saved_entry(work / f"save-{name}", save)
    variables, last = F.port(work, patched_glb, name=name, typed=typed, entry=entry,
                             field=base.with_suffix(".field"), records=base.with_suffix(".records"),
                             blocks=base.with_suffix(".blocks"), turns=base.with_suffix(".turns"),
                             effects=base.with_suffix(".effects"), screen=base.with_suffix(".bmp"),
                             state=base.with_suffix(".state"))
    lines = {}
    state = base.with_suffix(".state")
    if state.exists():
        for line in state.read_text().splitlines():
            key, _, value = line.partition(" ")
            lines[key] = value
    return dict(base=base, vars=variables, last=last, lines=lines)


def parse_bodies(path):
    """eclplay --field's body table: the lines after the combatants (a count, then k, index, x, y, cell a line each)."""
    lines = path.read_text().splitlines()
    count = int(lines[53].split()[1])
    at = 54 + count
    if not lines[at].startswith("bodies "):
        return None
    n = int(lines[at].split()[1])
    return [tuple(int(v) for v in lines[at + 1 + k].split()) for k in range(n)]


def check_state(v, what, o, p, name):
    """The state at WHAT: the screen, the variables, the mode and RandSeed (eclplay's --state), the stop."""
    v.check(STOP.search(p["last"] or "") is not None or BATTLE_STOP.search(p["last"] or "") is not None,
            f"eclplay stops at {what} ({name}): the keys run out there", p["last"])
    seed = int(p["lines"]["seed"], 16) if "seed" in p["lines"] else None
    v.check(seed == o["seed"], f"RandSeed at {what} agrees ({name})",
            f"original {o['seed']:#010x}, eclplay {seed}")
    v.check(p["lines"].get("mode") == str(o["mode"]), f"the mode at {what} agrees ({name})",
            f"original {o['mode']}, eclplay {p['lines'].get('mode')}")
    v.check(len(p["vars"]) == VARIABLES, f"eclplay saves the variables at {what} ({name})")
    differing = [a for a in range(VARIABLES) if o["vars"][a] != p["vars"][a]] \
        if len(p["vars"]) == VARIABLES else []
    v.check(not differing, f"the variables at {what} agree ({name}), 1 KB",
            ", ".join(f"{a + 1:x}: original {o['vars'][a]:02x}, port {p['vars'][a]:02x}" for a in differing[:8]))
    F.command_screen(v, f"{what} ({name})", o["shot"], p["base"].with_suffix(".bmp"),
                     dqk_views.POINTER if what == "start" else F.MENU_POINTER)


def check_battle(v, what, o, p, name):
    """The battle's state at WHAT (the command menu after the battle's start, or after q): the battlefield, the
    combatants, the body table, the records, the combat blocks, the turn list and the effect chains."""
    base = p["base"]
    field = base.with_suffix(".field")
    if not field.exists():
        v.check(False, f"eclplay writes its battlefield at {what} ({name})", p["last"])
        return
    fseed, view, header, cells, occupants, combatants = F.parse_field(field)
    want = o["field"]
    cells_differ = sum(a != b for a, b in zip(bytes.fromhex(cells), bytes.fromhex(want["cells"])))
    occupants_differ = sum(a != b for a, b in zip(bytes.fromhex(occupants), bytes.fromhex(want["occupants"])))
    v.check(cells_differ == 0 and occupants_differ == 0 and len(cells) == len(want["cells"]),
            f"the battlefield's cells and occupants agree at {what} ({name})",
            f"{cells_differ} cells and {occupants_differ} occupants differ")
    v.check(header == want["header"] and [F.s8(x) for x in want["view"]] == view,
            f"the header and the view agree at {what} ({name})",
            f"header {header} against {want['header']}, view {view} against {want['view']}")
    v.check(combatants == o["combatants"],
            f"the combatants agree at {what} ({name})",
            f"eclplay {combatants} against {o['combatants']}")
    bodies = parse_bodies(field)
    v.check(bodies is not None and bodies == o["bodies"] and len(bodies) == 2,
            f"the body table agrees at {what}: two entries, by member, cell and place ({name})",
            f"eclplay {bodies}, the original {o['bodies']}")
    F.command_state(v, f"{what} ({name})", o, dict(base=base, last=p["last"]), o["seed"])
    F.chains_agree(v, o["chains"], base.with_suffix(".effects"), f" at {what} ({name})")


def original(work, patched_glb, save, verbose):
    """The original's state at each step (the block's second PRESS KEY with the seed set, the battle's first menu, and
    after each q), each with its screen. Returns the states, in STEPS' order, and the ECL wait of the first."""
    out = []
    with cokbox.Box(workdir=work / "box-bodies", game="dark-queen", verbose=verbose, timeout=900,
                    files={**L.files(patched_glb), "SAVE/SAVGAMA.QSV": save}) as box:
        F.enter(box)                    # the block's first PRESS KEY, the seed not yet set
        box.keys("\\r")                 # answers it: the block runs to its second PRESS KEY (start_files')
        box.settled(tolerance=64)
        wait = dqk_lib.ecl_state(box)
        box.set_seed(SEED)
        out.append(dict(snap(box, False), wait=(wait["pc"], wait["opcode"])))
        box.keys("\\r")                 # the second PRESS KEY: CLEARMONSTERS, LOAD MONSTER, COMBAT: the battle begins
        box.settled(tolerance=64)
        out.append(snap(box, True))
        for key in ("q", "q"):
            box.keys(key)
            box.settled(tolerance=64)
            out.append(snap(box, True))
    return out


def bodies(v, work, opts):
    """The flow: the original's states, eclplay's at each stop, and the measured seeds."""
    glb = patched()
    save = changed_save()
    states = original(work, glb, save, opts.verbose)
    start, battle, q, qq = states
    # The original's block: waiting at its second PRESS KEY, the seed measured.
    v.check(start["wait"][1] == dqkecl.OPCODES["PRESS_KEY"],
            "the original waits in a PRESS KEY after the block's first (start_files' PRESS KEY)",
            f"pc {start['wait'][0]:#x}, opcode {start['wait'][1]:#x}")
    for what, o in zip(("start", "battle", "q", "qq"), states):
        v.check(o["seed"] == SEEDS[what], f"RandSeed at {what} is {SEEDS[what]:08x}, measured",
                f"original {o['seed']:08x}")
    v.check(battle["mode"] == 5, f"the battle's mode is 5 at the first menu", f"mode {battle['mode']}")
    # The original's bodies: DS:c5d3 is two; members 1 and 4 (indexes 0 and 3) are the entries, with their cells
    # (0x1f, 0x1e) on the battlefield at their combatants' positions; member 5 is not a body.
    cells = bytes.fromhex(battle["field"]["cells"])
    on_map = [cells[y * 50 + x] for (_, _, x, y, _) in battle["bodies"]]
    v.check(len(battle["bodies"]) == 2 and [b[1] for b in battle["bodies"]] == [0, 3] and
            [b[4] for b in battle["bodies"]] == [0x17, 0x17] and on_map == [0x1F, 0x1E],
            "the original's body table: two entries, members 1 and 4; each cell that was there is the floor "
            "(0x17), and the map shows 0x1f and 0x1e there",
            f"{battle['bodies']}, the map's cells there {[hex(c) for c in on_map]}")
    by_n = {c[0]: c for c in battle["combatants"]}
    v.check(all((b[2], b[3]) == (by_n[COMBATANT[b[1]]][1], by_n[COMBATANT[b[1]]][2]) for b in battle["bodies"]),
            "each body lies on its member's combatant's square",
            f"combatants {battle['combatants']}")
    v.check(all(by_n[COMBATANT[m]][3] == 0 for m in (0, 3, 4)),
            "the footprints of members 1, 4 and 5 are 0 (size 0)",
            f"combatants {battle['combatants']}")
    for what, o, typed in (("start", start, ""), ("battle", battle, "\\r"), ("q", q, "\\rq"),
                           ("qq", qq, "\\rqq")):
        p = port(work, glb, f"bodies-{what}", typed, save)
        check_state(v, what, o, p, f"bodies-{what}")
        if what != "start":
            check_battle(v, what, o, p, f"bodies-{what}")
        unread = "(keys left unread" in (work / f"port-bodies-{what}.txt").read_text()
        v.check(not unread, f"eclplay leaves no keys unread at {what}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) + " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_fallen")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in FLOWS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        bodies(v, work, opts)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
