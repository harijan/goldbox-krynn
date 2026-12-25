#!/usr/bin/env python3
"""The battle's end in the original and in eclplay (DARK-QUEEN.md's step 4, part 51a: dqk-51a-spoils; docs/checks.md,
"Checks against the original": dqk_spoils). Four flows (--flows, default all of them).

Each runs a test block (tools/dqkecl.py) in place of block 1 of a copy of DISK3\\ECL.GLB: the entry PRESS KEY, the fight
(dqkecl.fight: one group of monsters, no key waits before COMBAT), EXIT. The original runs it from saved game A (or the
fixture of the flow) with the seed set after the entry PRESS KEY: the entry Return gives the command menu, then the
flow's keys, each read at the key wait it reaches (the seed, the mode, the variables, the records, the items and the
screen). eclplay's run (--load, --play, --combat auto) is typed the keys after its entry Return and stops at the same
point; its seed, mode, records, effect chains, items and screen are compared with the original's there, and its variables too.
The party's six records are what is compared: the monsters' own effects (0xb0 and 0xd0 at the battle's end) are not, and the
repo tests (test_dark_queen.c) cover their removal.

All four flows start from the baaz fixture (variable 0x12 0 and every member's +0x7e and +0x7f 3): the seeds measured
at the command menu (c7d7027b, 48f85199, 122cbf56) are read from it, saved game A gives other ones.

- surrender: 39 x1 SHAMBLING MOUND. Alt-Q at the command menu: the mound loses heart (intelligence above 5) and the
  computer's surrender runs; "Continue Battle?" at round 4 (no enemy able): n. The results: "each character receives 1166".
- squid: 17 x1 GIANT SQUID. Alt-Q; "Continue Battle?" at round 3 ("Got Away"): n. The results: "receives 0".
- standing: 17 x2 GIANT SQUIDS. Alt-Q; the results at round 18 with one squid still standing ("receives 0"); Return: the
  adventure's menu, mode 4.
- weapons: 87 x3 ENCHANTED BAAZ. Alt-Q; the
  results at round 17 ("receives 2023"). The BAAZ's grip took ROLAND's and TIMASALIN's long swords and WALKER's hoopak:
  each is given back to its owner (the hoopak last, unreadied), and the lost list is empty.

    python3 tools/dosbox/checks/dqk_spoils.py [--flows surrender,squid] [--workdir DIR] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import re
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: dqkecl, hlib
import checklib  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_ecl_text  # noqa: E402
import dqk_fight  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_levels  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_shops  # noqa: E402
import dqk_treasure as T  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402
from dqkecl import Block  # noqa: E402

cokbox = checklib.cokbox
SEED = dqk_ecl.SEED
VARIABLES = dqk_ecl.VARIABLES
JUMP = dqk_ecl.JUMP
SPRITE = 82
MASKS = [dqk_ecl_text.POINTER_WIDE]
STOP = re.compile(r"\(out of keys in block 1 at [0-9a-f]{4}\)")
LOST_HEAD = 0xB415       # DS:b415, the weapons lost in combat (far pointer; nil when empty)
KEYS_WAIT_SECONDS = 400  # the Alt-Q runs of the weapons and the standing monsters take about 75 seconds

FLOWS = {name: name for name in ["surrender", "squid", "standing", "weapons"]}

# flow: (monster, count, fixture, the original's steps (what, keys, RandSeed or None), the port's runs (the step, typed)).
# The fixture "baaz" is the one the measured seeds were read in (variable 0x12 0, every member's +0x7e and +0x7f 3).
# The port's keys are Return (its entry) and then typed: "n" answers "Continue Battle?", "" stops at the results' key wait.
SPECS = {
    "surrender": (39, 1, "baaz",
                  [("the command menu", "\\r", 0xC7D7027B), ("Continue Battle?", "\\@Q", 0xE130311A),
                   ("the results", "n", None)],
                  [(2, "n")]),
    "squid": (17, 1, "baaz",
              [("the command menu", "\\r", 0xC7D7027B), ("Continue Battle?", "\\@Q", 0xBD18FE62),
               ("the results", "n", None)],
              [(2, "n")]),
    "standing": (17, 2, "baaz",
                 [("the command menu", "\\r", 0x48F85199), ("the results", "\\@Q", 0x397904F0),
                  ("the adventure's menu", "\\r", None)],
                 [(1, ""), (2, "\\r")]),
    "weapons": (87, 3, "baaz",
                [("the command menu", "\\r", 0x122CBF56), ("the results", "\\@Q", 0x9B36B4BA)],
                [(1, "")]),
}


def fixture(name):
    """The saved game of a flow: None for saved game A, or the baaz fixture (variable 0x12 0, every member +0x7e and
    +0x7f 3), built as dqk_levels builds its saved games (nothing inserted)."""
    if name == "baaz":
        return dqk_levels.rebuild({0x12: 0}, {m: {0x7E: 3, 0x7F: 3} for m in range(6)})
    return None


def block(monster, count):
    """The entry PRESS KEY, the fight (one group, no key waits before COMBAT), EXIT."""
    b = Block()
    b.op("PRESS_KEY")
    dqkecl.fight(b, [(monster, count)], sprite=SPRITE, pause=False)
    b.op("EXIT")
    return b


def patched(monster, count):
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    return hlib.replace(glb, JUMP, dqkecl.assemble(block(monster, count)))


def settled_key_wait(box, what, seconds=KEYS_WAIT_SECONDS):
    """The screen at the game's next key wait, settled, and read once it has stayed put: the seed moves after
    box.waiting() turns true in the middle of a fight's texts (dqk_fight's aging note), so it is read twice."""
    end = time.monotonic() + seconds
    while True:
        if time.monotonic() > end:
            raise cokbox.BoxError(f"no key wait at {what} after {seconds} s")
        if not box.waiting():
            time.sleep(0.2)
            continue
        shot = box.settled(quiet=1.0, tolerance=64, seconds=seconds)
        first = box.ds_dword(L.DS_SEED)
        box.settle(1.0)
        if box.waiting() and box.ds_dword(L.DS_SEED) == first:
            return shot


def snapshot(box, what):
    """The original's state at a key wait: RandSeed, the mode, the variables, the records (raw), the pool's and the
    records' items, whether the lost list is empty, and the screen."""
    shot = settled_key_wait(box, what)
    return dict(what=what, shot=shot, seed=box.ds_dword(L.DS_SEED), mode=box.ds_word(L.DS_MODE),
                vars=dqk_fight.block_vars(box), records=[raw for _, raw in L.records(box)],
                chains=L.effect_chains(box), pool_items=T.pool_items(box), member_items=T.member_items(box),
                lost_empty=L.far(box, LOST_HEAD) is None, waiting=box.waiting())


def original(work, name, qsv, monster, count, steps, verbose):
    """The original's state after the entry Return and after each step's keys, in order."""
    files = L.files(patched(monster, count))
    if qsv is not None:
        files = {**files, "SAVE/SAVGAMA.QSV": qsv}
    out = []
    with cokbox.Box(workdir=work / f"box-{name}", game="dark-queen", verbose=verbose, timeout=1800,
                    files=files) as box:
        dqk_fight.enter(box)
        T.freeze_frame(box)
        box.set_seed(SEED)
        for what, keys, _ in steps:
            box.keys(keys)
            out.append(snapshot(box, what))
    return out


def port(work, name, patched_glb, qsv, typed):
    """eclplay's run from the saved game (--load, --play, --combat auto), the keys TYPED after its entry Return:
    the state's lines, the records (raw), the items, the effect chains (--effects), the variables, the last output
    line, the transcript and the screen where the keys ran out."""
    entry = dqk_shops.entry_file(work, name, qsv)
    records = work / f"port-{name}.records"
    state = work / f"port-{name}.state"
    items = work / f"port-{name}.items"
    effects = work / f"port-{name}.effects"
    screen = work / f"port-{name}.bmp"
    for path in (records, state, items, effects, screen):
        if path.exists():
            path.unlink()
    extra = ["--load", str(entry), "--play", "--combat", "auto", "--records", str(records),
             "--state", str(state), "--items", str(items), "--effects", str(effects), "--screen", str(screen)]
    variables, last, _ = dqk_ecl.port(work, name, patched_glb, typed=typed, extra=extra, block=None)
    data = records.read_bytes() if records.exists() else b""
    ported = [data[k:k + L.RECORD] for k in range(0, max(len(data) - 3, 0), L.RECORD)]
    lines = {}
    if state.exists():
        for line in state.read_text().splitlines():
            key, _, value = line.partition(" ")
            lines[key] = value
    if items.exists():
        for line in items.read_text().splitlines():
            fields = line.split()
            if fields and fields[0] == "pool":
                lines["pool_items"] = fields[1:]
            elif fields:
                lines.setdefault("member_items", []).append(fields[1:])
    transcript = (work / f"port-{name}.txt").read_text()
    picture = cokbox.RGBScreen.load(screen) if screen.exists() else None
    return dict(vars=variables, last=last, records=ported, lines=lines, transcript=transcript, shot=picture,
                effects=effects)


def check_port(v, work, name, what, o, p):
    """eclplay's run at the step WHAT against the original's state there."""
    v.check(o["waiting"], f"the original waits for a key at {what} ({name})")
    v.check(len(p["vars"]) == VARIABLES and "error:" not in p["transcript"],
            f"eclplay runs to {what} with no error ({name})", p["transcript"].strip()[-200:])
    lines = p["lines"]
    seed = int(lines["seed"], 16) if "seed" in lines else None
    v.check(seed == o["seed"], f"RandSeed at {what} agrees ({name})", f"original {o['seed']:#010x}, eclplay {seed}")
    v.check(lines.get("mode") == str(o["mode"]), f"the mode at {what} agrees ({name})",
            f"original {o['mode']}, eclplay {lines.get('mode')}")
    if p["shot"] is not None:
        masks = MASKS
        v.screen(f"the screen at {what} ({name})", o["shot"], p["shot"], masks=masks, work=work)
    else:
        v.check(False, f"eclplay saves the screen at {what} ({name})")
    differing = [a for a in range(VARIABLES) if o["vars"][a] != p["vars"][a]]
    v.check(not differing, f"the variables at {what} agree ({name})",
            ", ".join(f"{a + 1:x}: original {o['vars'][a]:02x}, port {p['vars'][a]:02x}" for a in differing[:8]))
    want = [dqk_shops.masked(raw) for raw in o["records"]]
    have = [dqk_shops.masked(raw) for raw in p["records"]]
    v.check(len(want) == len(have) and want == have, f"the party's records at {what} agree (pointers masked, {name})",
            f"{len(have)} records, the original {len(want)}")
    T.check_items(v, what, o, lines, name)
    dqk_fight.chains_agree(v, o["chains"], p["effects"], f" ({what}, {name})")


def run_flow(v, work, name, verbose):
    monster, count, fixture_name, steps, runs = SPECS[name]
    qsv = fixture(fixture_name) if fixture_name else None
    glb = patched(monster, count)
    orig = original(work, name, qsv, monster, count, steps, verbose)
    for o, (what, keys, seed) in zip(orig, steps):
        if seed is not None:
            v.check(o["seed"] == seed, f"RandSeed at {what} is {seed:08x}, measured ({name})",
                    f"original {o['seed']:08x}")
    final = orig[-1]
    if name == "weapons":
        v.check(final["lost_empty"], f"the lost list is empty at the results ({name})")
    for index, typed in runs:
        o = orig[index]
        what = steps[index][0]
        p = port(work, f"{name}-{index}", glb, qsv, typed)
        v.check(STOP.search(p["last"] or "") is not None,
                f"eclplay stops at {what} ({name}): the keys run out there", p["last"])
        check_port(v, work, name, what, o, p)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) + " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_spoils")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in SPECS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        run_flow(v, work, name, opts.verbose)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
