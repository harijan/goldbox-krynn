#!/usr/bin/env python3
"""The Dark Queen of Krynn's script's DAMAGE, SPELL and ADD NPC against the original in DOSBox-X (DARK-QUEEN.md's
step 4, part 52c: dqk-52c-script; docs/checks.md, "Checks against the original": dqk_script).

Four flows (--flows, default all of them), each a test block in place of block 1 of a copy of DISK3\\ECL.GLB and
saved game A with dqk_road.py's runner (road_run: the fixture, the screens, the variables, the records and RandSeed
are compared at each step, and each step is also run in eclplay):

- all: DAMAGE to the whole party three times (one die, a save each, the made save taking all): 224, 208 and 192 forms.
  The hit points at the end are measured (119 53 67 98 87 58 in the party's order).
- each: LOAD CHARACTER 2, then five DAMAGE forms on one member (its save, the selected member, the random one, the
  blows): hit points 134 53 40 76 83 14.
- road: the overland entered (dqk_road's overland_start), one DAMAGE to all with no save: 120 49 78 98 79 43.
- spell: SPELL three times (31, 0x99, 1, 3) and ADD NPC 112, 113, 114 (no room for 114: 8 in the party) and 115 after
  LOAD CHARACTER 1: the variables 0x100-0x107 are compared at each step.

The flows lost and lost2 (a party lost in a DAMAGE from the start menu, then part 52b's menu after it) are written
here but not registered in run_all.py: they need 52b's menu and its runner's wait steps ("~SECONDS"), which are on
branch dqk-52b-menu, not in this part's base.

    python3 tools/dosbox/checks/dqk_script.py [--flows all,each] [--workdir DIR] [--verbose]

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
from dqkecl import imm, var, text  # noqa: E402

S = R.S
HIT_POINTS = 0x198  # COK_FIELD_HIT_POINTS, in a record of the original
dqkecl.OPCODES.update({"DAMAGE": 0x2E, "ADD_NPC": 0x36, "SPELL": 0x3B})


def damage(b, *operands):
    """A DAMAGE step: the GO text, DAMAGE with its five operands (flags, dice, sides, added, the save or the
    bonus) and a PRESS KEY (the hurts' prompts take their Returns too: the steps' keys say which)."""
    b.op("PRINTCLEAR", text("GO"))
    b.op("DAMAGE", *[imm(n) for n in operands])
    b.op("PRESS_KEY")


def all_block(b):
    b.op("PRESS_KEY")
    damage(b, 224, 1, 10, 0, 0)
    damage(b, 208, 2, 6, 1, 1)
    damage(b, 192, 2, 6, 1, 3)


def each_block(b):
    b.op("PRESS_KEY")
    b.op("LOAD_CHARACTER", imm(2))
    damage(b, 160, 4, 9, 3, 128)
    damage(b, 144, 3, 6, 0, 130)
    damage(b, 128, 3, 6, 0, 130)
    damage(b, 144, 3, 6, 0, 0)
    damage(b, 15, 3, 4, 2, 60)


def road_block(b):
    b.op("PRESS_KEY")
    R.overland_start(b)
    b.op("PRINTCLEAR", text("GO"))
    b.op("DAMAGE", imm(16), imm(2), imm(6), imm(0), imm(60))
    b.op("PRINTCLEAR", text("AFTER"))
    b.op("PRESS_KEY")


def spell_block(b):
    b.op("PRESS_KEY")
    for i, spell in enumerate((31, 0x99, 1, 3)):
        b.op("SPELL", imm(spell), var(0x100 + 2 * i), var(0x101 + 2 * i))
    b.op("PRESS_KEY")
    b.op("LOAD_CHARACTER", imm(2))
    for npc in (112, 113):
        b.op("ADD_NPC", imm(npc), imm(100))
        b.op("PRESS_KEY")
    b.op("ADD_NPC", imm(114), imm(85))
    b.op("PRESS_KEY")
    b.op("LOAD_CHARACTER", imm(1))
    b.op("ADD_NPC", imm(115), imm(80))
    b.op("PRESS_KEY")


def lost_block(b):
    """From the start menu: the map and the start's PRESS KEY, then a DAMAGE that kills the party (244, 10 dice of 10
    with +255 and no save: a defeat), the window after it and its PRESS KEY."""
    b.op("PRESS_KEY")
    start_files(b, 1)
    b.op("PRINTCLEAR", text("GO"))
    b.op("DAMAGE", imm(244), imm(10), imm(10), imm(255), imm(0))
    b.op("PRINTCLEAR", text("AFTER"))
    b.op("PRESS_KEY")


def hit_points(states):
    """The hit points of the party at the last step, in the party's order (the records of the original)."""
    return [record[HIT_POINTS] for record in states[-1]["rec"]]


# The flows: (variables added to the fixture, the test block, the steps; the first step is the start).
ALL = ({}, all_block, [
    S("", 0x5C0869B4), S(r"\r", 0x5C0869B4), S(r"\r", 0x5C0869B4), S(r"\r", 0x5C0869B4),
    S(r"\r", 0x7659370F), S(r"\r", 0x64E44872), S(r"\r", 0x64E44872), S(r"\r", 0x64E44872),
    S(r"\r", 0x7D23A2C0), S(r"\r", 0x7D23A2C0),
])
EACH = ({}, each_block, [
    S("", 0x00F61BD0), S(r"\r", 0x00F61BD0), S(r"\r", 0xC7D7027B), S(r"\r", 0xC7D7027B),
    S(r"\r", 0xFF55E92A), S(r"\r", 0xFF55E92A), S(r"\r", 0xD2C1100D), S(r"\r", 0xD2C1100D),
    S(r"\r", 0x21B43784), S(r"\r", 0xA392891D), S(r"\r", 0x8E3F0459), S(r"\r", 0x03F33312),
    S(r"\r", 0x03F33312),
])
ROAD = ({}, road_block, [
    S("", 0xF17DDCAB), S(r"\r", 0xADEF456F), S(r"\r", 0x472E04B7), S(r"\r", 0xA392891D),
    S(r"\r", 0x7C115A6E), S(r"\r", 0x7C115A6E), S(r"\r", 0x7C115A6E),
])
SPELL = ({}, spell_block, [
    S("", 0x3039), S(r"\r", 0x3039), S(r"\r", 0x3039), S(r"\r", 0x3039), S(r"\r", 0x3039),
])
# Lost from the start menu (52b's menu after the defeat; the wait steps "~4" and "~3" are 52b's runner's). The seeds
# and modes are the probe's (probes/logs/lost.log, lost2.log): the camp from main is the mode-0 step.
LOST = ({}, lost_block, [
    S("", 0x3039), S(r"\r", 0x23057A5D), S(r"\r", 0x64E44872), S("~4", 0x64E44872), S(r"\r", 0x64E44872),
    S("i", 0xC7D7027B), S("~3", 0xC7D7027B), S("a", 0xC7D7027B), S(r"\>", 0xC7D7027B), S("v", 0xC7D7027B),
    S("e", 0xC7D7027B), S("a", 0xC7D7027B), S("e", 0xC7D7027B, mode=0), S("a", 0xC7D7027B, mode=0),
])
LOST2 = ({}, lost_block, [
    S("", 0x3039), S(r"\r", 0x23057A5D), S(r"\r", 0x64E44872), S("~4", 0x64E44872), S(r"\r", 0x64E44872),
    S(r"\<", 0x64E44872), S(r"\^", 0x64E44872, mode=0), S("l", 0x64E44872, mode=0),
])
FLOWS = {"all": ALL, "each": EACH, "road": ROAD, "spell": SPELL}
LOST_FLOWS = {"lost": LOST, "lost2": LOST2}


def run_flow(v, work, name):
    variables, block, steps = FLOWS.get(name) or LOST_FLOWS[name]
    states = R.road_run(v, work, name, variables, {}, block, steps, start_menu=name in LOST_FLOWS)
    if name in ("all", "each", "road"):
        measured = {"all": [119, 53, 67, 98, 87, 58], "each": [134, 53, 40, 76, 83, 14],
                    "road": [120, 49, 78, 98, 79, 43]}[name]
        have = hit_points(states)[:len(measured)]
        v.value(f"the hit points at the end ({name}) agree with the measured ones",
                measured, have)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(list(FLOWS) + list(LOST_FLOWS)) +
                        " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_script")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in FLOWS and name not in LOST_FLOWS:
            parser.error(f"flow {name}: one of {', '.join(list(FLOWS) + list(LOST_FLOWS))}")
        run_flow(v, work, name)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
