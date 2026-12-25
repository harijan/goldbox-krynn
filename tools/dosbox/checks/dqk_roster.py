#!/usr/bin/env python3
"""The Dark Queen of Krynn's roster in DOSBox-X against the original (DARK-QUEEN.md's step 4, part 51d:
dqk-51d-roster; docs/checks.md, "Checks against the original": dqk_roster).

Three flows (--flows, default all of them):

- icon: the camp's Icon ("a", "i" the picker): a test block (PROGRAM 9) in place of block 1 of a copy of
  DISK3\\ECL.GLB, saved game A as it is with variable 0x12 4. Right, Done, Escape, Exit: the picture given up and
  taken again, 0 draws throughout.
- npc: the camp from main with every member an NPC (fixture npc1 of probes/fixtures51.py): Remove of TIMASALIN
  (Yes, Yes, the NPC's removal), Remove again (No), Remove (Yes), and stop there.
- emptied: from the start menu's Load and Begin, every member an NPC: PROGRAM 0 in a test block (the adventure's
  camp, mode 0), six Removes (r, y, y each, one draw at the second y), the Add of CINDER from her file, Begin, the adventure's menu, Load: the camp from main
  with no party.

The runners are dqk_road's (the steps, the states, the port's keys) and dqk_levels' (the camp from main, the
saved game's rebuild), with two differences: the saved game is rebuilt from the variables given (dqk_road's
FIXTURE is not added: the flows run saved game A as it is), and every box and eclplay run gets a folder of real
copies of the saves (a Remove or an Add reads and writes the members' files; nothing goes through a link).

    python3 tools/dosbox/checks/dqk_roster.py [--flows icon,npc,emptied] [--workdir DIR] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import shutil
import subprocess
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: dqkecl, hlib, cokbox
import checklib  # noqa: E402
import cokbox  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_levels as V  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_rest as C  # noqa: E402
import dqk_road as R  # noqa: E402
import dqk_shops  # noqa: E402
import dqk_treasure as T  # noqa: E402
import dqk_view_mouse as M  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402
from dqkecl import imm  # noqa: E402

S = R.S
SAVES = dqk_lib.ASSETS / "SAVE"


def port_block(work, name, glb, qsv, typed, seed, start_menu=False):
    """dqk_road.port_run with a folder of real copies of the saves (the members' files, for an Add or a Remove), the
    test block's ECL.GLB and the saved game QSV: eclplay's screens, variables, state and records."""
    folder = work / f"port-{name}"
    shutil.rmtree(folder, ignore_errors=True)
    shutil.copytree(SAVES, folder / "save")
    (folder / "save/SAVGAMA.QSV").write_bytes(qsv)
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
    args = [str(cokbox.ECLPLAY), *R.GAME, "--seed", str(seed), "--vars", str(folder / "vars"),
            "--keys", keys, *start, "--saves", str(folder / "save"), "--records", str(folder / "rec"),
            "--state", str(folder / "state"), "--shots", str(folder / "shots"), "--mouse", str(assets)]
    result = subprocess.run(args, capture_output=True, text=True, cwd=cokbox.ROOT, timeout=300)
    log = result.stdout + result.stderr
    (work / f"port-{name}.txt").write_text(log)
    return R.read_port(folder, name, log, folder / "shots")


def original_block(work, name, qsv, glb, first, steps):
    """dqk_road.original_run with the saves' real copies in the box (its SAVE folder: the members' files)."""
    mouse = any(s["keys"].startswith("\\m") for s in steps)
    extra = {"extra_conf": M.CONF} if mouse else {}
    states = []
    files = {**L.files(glb), "SAVE/SAVGAMA.QSV": qsv}
    with M.ViewBox(workdir=work / f"box-{name}", game="dark-queen", timeout=1500, files=files,
                   saves=[SAVES], **extra) as box:
        dqk_ecl.wait_screen(box)
        dqk_lib.escape_title(box)
        box.write((box.ds - 0x422E + 0x261B) * 16 + 0x05BE, b"\xcb")
        dqk_lib.load_saved_game(box, "a")
        box.keys("b")
        box.settled(tolerance=64)
        _, _, answer = dqk_lib.protection(box)
        box.keys(answer + "\\r")
        dqk_ecl.wait_press_key(box)
        L.freeze_purges(box)
        T.freeze_frame(box)
        box.set_seed(R.SEED)
        if first:
            box.keys(first)
        for k, step in enumerate(steps):
            if k:
                R.original_step(box, step["keys"])
            t0 = time.monotonic()
            while not box.waiting() and time.monotonic() - t0 < 60:
                time.sleep(0.05)
            shot = box.settled(quiet=1.2, tolerance=0)
            shot.save_png(work / f"orig-{name}-{k:02d}.png")
            state = R.original_state(box)
            state["shot"] = shot
            states.append(state)
    return states


def block_run(v, work, name, variables, members, ops, steps, start_menu=False):
    """dqk_road.road_run for a test block of OPS with the saved game as it is plus VARIABLES and MEMBERS (the test
    block replaces block 1: variable 0x16 is its number, as road_run sets it). Each step's states are compared with the
    port's (the screen, the variables, the records, RandSeed, the mode) and the measured RandSeed checked."""
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    values = {0x16: R.BLOCK_ONE, **variables}
    glb = hlib.replace(glb, R.BLOCK_ONE, dqkecl.assemble(V.block(ops)))
    qsv = V.rebuild(values, members)
    back_by = 0
    if start_menu:
        entry = port_block(work, f"{name}-entry", glb, qsv, "", dqk_lib.seed_before_begin(R.SEED), True)
        back_by = R.draws(int(entry["st"]["seed"], 16))
    seed = R.back(dqk_lib.seed_before_begin(R.SEED), back_by)
    states = original_block(work, name, qsv, glb, "\\r", steps)
    for k, (step, o) in enumerate(zip(steps, states)):
        label = f"{name} {step['keys'] or 'the start'}"
        typed = R.typed_upto("\\r", steps, k)
        p = port_block(work, f"{name}-{k:02d}", glb, qsv, typed, seed, start_menu)
        v.check(o["waiting"], f"the original waits for a key at {label}")
        last = p["log"].strip().splitlines()[-1:] or [""]
        v.check(p["st"].get("seed") is not None and "error:" not in p["log"],
                f"eclplay runs to {label} with no error", last[0])
        if o["waiting"]:
            v.check(last[0].startswith("(out of keys"), f"eclplay waits at {label} (its keys are out)", last[0])
        if p["shot"] is not None:
            v.screen(f"the screen at {label}", o["shot"], p["shot"], work=work)
        else:
            v.check(False, f"eclplay saves the screen at {label}")
        differing = [a for a in range(1, R.VARIABLES + 1)
                     if a not in step["skip"] and o["vars"][a - 1] != p["vars"][a - 1]]
        v.check(len(p["vars"]) >= R.VARIABLES and not differing, f"the variables at {label} agree",
                ", ".join(f"{a:x}: original {o['vars'][a - 1]:02x}, port {p['vars'][a - 1]:02x}"
                          for a in differing[:8]))
        want = [dqk_shops.masked(raw) for raw in o["rec"]]
        have = [dqk_shops.masked(raw) for raw in p["rec"]]
        v.check(want == have, f"the party's records at {label} agree (pointers masked)",
                f"{len(have)} records, the original {len(want)}")
        v.value(f"RandSeed at {label} agrees", o["seed"], p["st"].get("seed"))
        if step["seed"] is not None:
            v.check(o["seed"] == f"{step['seed']:08x}", f"the original's RandSeed at {label} is as measured",
                    f"{o['seed']}, measured {step['seed']:08x}")
        v.value(f"the mode at {label} agrees", o["mode"], int(p["st"].get("mode", -1)))
        if step["mode"] is not None:
            v.check(o["mode"] == step["mode"], f"the original's mode at {label} is as measured",
                    f"{o['mode']}, measured {step['mode']}")
    return states


# ---- icon: the picker (ico1.log: the states after each key; the record's +0xc4 and +0xc5 change) ----

ICON_OPS = [("PROGRAM", imm(9))]
ICON = [S("", 0x3039), S("a", 0x3039), S("i", 0x3039), S(r"\>", 0x3039), S("d", 0x3039), S("i", 0x3039),
        S(r"\v", 0x3039), S("e", 0x3039), S(r"\v", 0x3039), S("i", 0x3039), S(r"\<", 0x3039),
        S(r"\e", 0x3039), S("e", 0x3039), S("e", 0x3039, mode=4)]

# ---- emptied: the party emptied in a hall (emp1.log): the six Removes' seeds, the Add of CINDER, Begin ----

NPC_MEMBERS = {m: {0x9B: 0x80, 0xBD: 117} for m in range(6)}  # fixtures51.py's FX['npc1'] (variable 0x12 4)
# Every member is an NPC, as in emp1.log: each Remove asks twice ("Drop ... forever? ", "Are you sure? ") and the
# second Yes's message ("... bids you farewell.") is the one draw. A member's Remove asks once ("Update ...?") and
# draws nothing: with the saved game as it is the second y is a key of the camp's menu and RandSeed stays.
EMPTIED_SEEDS = [0x148F3D3E, 0xF5C73FF7, 0x5C0869B4, 0xE238EB05, 0xEE4B18BA, 0x6A61C4E3]
EMPTIED_OPS = [("PROGRAM", imm(0))]
EMPTIED = [S("", R.SEED, mode=0)]
for before, after in zip([R.SEED] + EMPTIED_SEEDS, EMPTIED_SEEDS):  # ROLAND first, WALKER KEYS last: each r, y, y
    EMPTIED += [S("r", before, mode=0), S("y", before, mode=0), S("y", after, mode=0)]
EMPTIED += [S(keys, EMPTIED_SEEDS[-1], mode=0) for keys in ("a", "t", r"\r", "e")]
EMPTIED += [S("b", EMPTIED_SEEDS[-1], mode=4), S("l", EMPTIED_SEEDS[-1], mode=0)]


# ---- npc: the camp from main, every member an NPC (npc1.log; fixture npc1 of fixtures51.py) ----

NPC = [("Down: TIMASALIN", "\\v", None), ("Remove: the question", "r", None), ("Yes", "y", None),
       ("Yes: the NPC is removed", "y", 0x148F3D3E), ("Remove again", "r", None), ("No", "n", None),
       ("Remove", "r", None), ("Yes", "y", None)]


def camp_run(v, work, name, save, steps):
    """dqk_levels.learn_run for SAVE bytes: the start menu's Load of saved game A, then the camp, the keys typed
    one by one; each step's screen, variables, records, RandSeed and mode compared with the port's. The box's
    saves are real copies too."""
    with cokbox.Box(workdir=work / f"box-{name}", game="dark-queen", timeout=1500,
                    files={"SAVE/SAVGAMA.QSV": save}, saves=[SAVES]) as box:
        dqk_ecl.wait_screen(box)
        dqk_lib.escape_title(box)
        box.write((box.ds - 0x422E + 0x261B) * 16 + 0x05BE, b"\xcb")
        dqk_lib.load_saved_game(box)
        L.freeze_purges(box)
        T.freeze_frame(box)
        box.set_seed(V.SEED)
        typed = ""
        for i, (what, keys, seed) in enumerate([("the camp", "", None)] + steps):
            typed += keys
            port = C.port_run(work, f"{name}-{i}", V.CAMP + typed, save, V.menu_seed())
            v.check("error:" not in port.log, f"eclplay runs to {what} with no error ({name})",
                    port.log.strip()[-200:])
            if keys:
                box.keys(keys)
            shot = box.settled(quiet=1.0, tolerance=0)
            C.compare(v, name, box, what, shot, port, [], False, work)
            if seed is not None:
                v.check(port.seed == seed, f"the port's RandSeed at {what} ({name}) is as measured",
                        f"{port.seed:08x}, measured {seed:08x}")


def run_flow(v, work, name):
    if name == "icon":
        block_run(v, work, name, {0x12: 4}, {}, ICON_OPS, ICON)
    elif name == "emptied":
        block_run(v, work, name, {0x12: 4}, NPC_MEMBERS, EMPTIED_OPS, EMPTIED, start_menu=True)
    elif name == "npc":
        camp_run(v, work, name, V.rebuild({0x12: 4}, NPC_MEMBERS), NPC)
    else:
        raise SystemExit(f"flow {name}: unknown")


FLOWS = {"icon": "icon", "npc": "npc", "emptied": "emptied"}


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) + " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_roster")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in FLOWS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        run_flow(v, work, name)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
