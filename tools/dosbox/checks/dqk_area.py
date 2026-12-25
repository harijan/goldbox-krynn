#!/usr/bin/env python3
"""The Dark Queen of Krynn's adventure menu against the original in DOSBox-X (DARK-QUEEN.md's step 4, part 52b:
dqk-52b-menu; docs/checks.md, "Checks against the original": dqk_area).

Three flows (--flows, default all of them), each a test block in place of block 1 of a copy of DISK3\\ECL.GLB and
saved game A with dqk_road.py's runner (road_run; the fixture, the RandSeed at each step, the screens and the
variables are compared there):

- area: Area on, off and on (the overhead map), the list of five items (Inv), the Escape and the Exit, View.
  Variable 0x1a 0.
- area2: Area with variable 0x1a set and no Helm: "not here"; Inv with no item: "Empty!". Each message stays up
  for its time: the original is left 3 seconds (the wait steps "~3").
- hall: from the start menu (its Load and Begin): PROGRAM 0 in the block, the camp in mode 0, its Load (l, Yes to
  the unsaved game, Tdqk, A): the camp from main, then Exit (\\^).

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
from dqkecl import imm  # noqa: E402

S = R.S


def area_block(b):
    """The entry's PRESS KEY (the entry Return answers it), then the LOAD FILES map and the start's PRESS KEY."""
    b.op("PRESS_KEY")
    start_files(b, 1)


def hall_block(b):
    """area_block, then PROGRAM 0 (the camp from the block, mode 0)."""
    area_block(b)
    b.op("PROGRAM", imm(0))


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
FLOWS = {"area": AREA, "area2": AREA2, "hall": HALL}


def run_flow(v, work, name):
    variables, block, steps = FLOWS[name]
    # hall's camp is main's: the start menu's Load and Begin (eclplay --play has no main, so its load ends the run).
    R.road_run(v, work, name, variables, {}, block, steps, start_menu=name == "hall")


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
