#!/usr/bin/env python3
"""The Dark Queen of Krynn's adventure menu against the original in DOSBox-X (DARK-QUEEN.md's step 4, part 52b:
dqk-52b-menu; docs/checks.md, "Checks against the original": dqk_area).

Six flows (--flows, default all of them), each a test block in place of block 1 of a copy of DISK3\\ECL.GLB (loaded:
the shipped block 10) and saved game A with dqk_road.py's runner (road_run; the fixture, the RandSeed at each step, the screens and the
variables are compared there):

- area: Area on, off and on (the overhead map), the list of five items (Inv), the Escape and the Exit, View.
  Variable 0x1a 0.
- area2: Area with variable 0x1a set and no Helm: "not here"; Inv with no item: "Empty!". Each message stays up
  for its time: the original is left 3 seconds (the wait steps "~3").
- hall: from the start menu (its Load and Begin): PROGRAM 0 in the block, the camp in mode 0, its Load (l, Yes to
  the unsaved game, Tdqk, A): the camp from main, then Up (\\^).
- loaded: a game saved in 3D in block 10, whose entry ends at once: the view is drawn all the same (5f07:11bb).
- off: from the start menu: Area's map off by a script's store to variable 0x1a (Look's location vector,
  6c70:0740), with the view drawn at once; then Area on, Encamp's Load and Begin: the loaded game has the map off
  (604b:2a10). Variable 0x19 is not compared at Look's PRESS KEY: eclplay writes its files after the run has
  unwound, and Look puts it back then (5f07:1261).
- battle: from the start menu, a battle lost in the block's entry (no member stands): the script stops at COMBAT
  (5f07:0fcb), the adventure's menu waits over an empty list (5f07:11f3), Inv, Area, a turn and Cast (nobody is
  selected: nothing) stay in it, and Encamp ends it: the camp from main with an empty party (5ebd:039b), then its
  Load. View there is not typed: the original reads a record through NULL, shows garbage and hangs (measured);
  the port does nothing. The port's mode is not compared at the defeat's prompt (dqk_road's doc: COMBAT's ending
  runs before eclplay writes it); the original's is 6.

    python3 tools/dosbox/checks/dqk_area.py [--flows area,area2,hall] [--workdir DIR] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: dqkecl
import checklib  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_road as R  # noqa: E402
import dqkecl  # noqa: E402
from dqk_ecl_flow import start_files  # noqa: E402
from dqkecl import imm, var  # noqa: E402

S = R.S


def area_block(b):
    """The entry's PRESS KEY (the entry Return answers it), then the LOAD FILES map and the start's PRESS KEY."""
    b.op("PRESS_KEY")
    start_files(b, 1)


def hall_block(b):
    """area_block, then PROGRAM 0 (the camp from the block, mode 0)."""
    area_block(b)
    b.op("PROGRAM", imm(0))


def off_block(b):
    """area_block; its location vector (Look runs it) stores 1 in variable 0x1a, waits and stores 0 again."""
    area_block(b)
    b.op("EXIT")
    b.label("vector1")
    b.op("SAVE", imm(1), var(0x1A))
    b.op("PRESS_KEY")
    b.op("SAVE", imm(0), var(0x1A))


def battle_block(b):
    """area_block, then COMBAT with no monsters: with no member standing the party is lost (75cc:0593), and the
    PRINTCLEAR after it is not reached."""
    area_block(b)
    b.op("CLEARMONSTERS")
    b.op("COMBAT")
    b.op("PRINTCLEAR", dqkecl.text("NOT REACHED"))
    b.op("PRESS_KEY")


# The flows: (variables added to the fixture, the test block, the steps; the first step is the start).
# Each step's RandSeed is the measured one (the original's, checked against the port's too).
AREA = ({0x1A: 0, 0x22: 1, 0x24: 1, 0x6F: 1, 0x71: 1, 0x8D: 1, 0x96: 1, 0x90: 1}, area_block, [
    S("", 0x3039), S(r"\r", 0x3039), S("a", 0x3039), S(r"\>", 0x3039), S(r"\<", 0x3039),
    S("a", 0x3039), S("i", 0x3039), S(r"\v", 0x3039), S(r"\v", 0x3039), S("e", 0x3039),
    S("i", 0x3039), S(r"\e", 0x3039), S("a", 0x3039), S("v", 0x3039), S("e", 0x3039),
    S(r"\^", 0x148F3D3E),
])
AREA2 = ({0x1A: 1, 0x22: 1, 0x24: 1}, area_block, [
    S("", 0x3039), S(r"\r", 0x3039),
    S("i", 0x148F3D3E), S("~3", 0x148F3D3E),  # "Empty!"
    S("a", 0xF5C73FF7), S("~3", 0xF5C73FF7),  # "not here"
    S("v", 0xF5C73FF7), S("e", 0xF5C73FF7),
    S(r"\^", 0x5C0869B4),
])
HALL = ({}, hall_block, [
    S("", 0x3039), S(r"\r", 0x3039, mode=0), S("l", 0x3039, mode=0), S("y", 0x3039, mode=0),
    S("t", 0x3039, mode=0), S("a", 0x3039, mode=0), S(r"\^", 0x3039, mode=0),
])
# The shipped block 10 loaded in 3D at 5, 5 (its map 10, the wall set 2, the modes 4: the file's bytes past the
# variables): its entry ends at once and draws no view.
LOADED = ({0x16: 10, 0x15: 10, 0x13: 10, 0xC6: 10, 0x22: 1, 0x24: 1, 0x401: 5, 0x402: 5, 0x403: 0, 0x404: 0,
           0x405: 0, 0x406: 4, 0x407: 0, 0x408: 4, 0x409: 0, 0x40A: 2, 0x40B: 0, 0x40C: 2, 0x40D: 0}, None, [
    S("", 0x3039), S("a", 0x3039), S(r"\>", 0x3039), S("a", 0x3039), S("v", 0x3039), S("e", 0x3039),
])
OFF = ({0x1A: 0, 0x22: 1, 0x24: 1}, off_block, [
    S("", 0x3039), S(r"\r", 0x3039), S("a", 0x3039), S("l", 0x3039, skip=(0x19,)), S(r"\r", 0x3039),
    S("a", 0x3039), S("e", 0x3039, mode=2), S("l", 0x3039), S("y", 0x3039), S("t", 0x3039), S("a", 0x3039, mode=0),
    S("b", 0x3039), S(r"\r", 0x3039), S(r"\r", 0x3039),
])
BATTLE = ({0x1A: 0, 0x22: 1, 0x24: 1}, battle_block, [
    S("", 0x3039), S(r"\r", 0xFC7BDF17, mode=6, mode_compared=False), S(r"\r", 0xFC7BDF17),
    S("i", 0x3BE40954), S("~3", 0x3BE40954), S("a", 0x3BE40954), S(r"\>", 0x3BE40954), S("c", 0x3BE40954),
    S("e", 0x3BE40954, mode=0), S("l", 0x3BE40954, mode=0),
])
FLOWS = {"area": AREA, "area2": AREA2, "hall": HALL, "loaded": LOADED, "off": OFF, "battle": BATTLE}
# No member stands: the status 2, not active (dqk_treasure's lost).
FALLEN = {index: {0x64: 2, 0x65: 0, 0x18B: 0} for index in range(6)}


def run_flow(v, work, name):
    variables, block, steps = FLOWS[name]
    # hall's camp is main's: the start menu's Load and Begin (eclplay --play has no main, so its load ends the run).
    R.road_run(v, work, name, variables, FALLEN if name == "battle" else {}, block, steps,
               start_menu=name in ("hall", "off", "battle"))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) + " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_area")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in FLOWS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        run_flow(v, work, name)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
