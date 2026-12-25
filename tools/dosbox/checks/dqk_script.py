#!/usr/bin/env python3
"""The Dark Queen of Krynn's script's DAMAGE, SPELL and ADD NPC against the original in DOSBox-X (DARK-QUEEN.md's
step 4, part 52c: dqk-52c-script; docs/checks.md, "Checks against the original": dqk_script).

Nine flows (--flows, default all of them), each a test block in place of block 1 of a copy of DISK3\\ECL.GLB and
saved game A with dqk_road.py's runner (road_run: the screens, the variables, the records, RandSeed, the mode and the
facing are compared at each step, and each step is also run in eclplay). The saved game is taken as it is, in 3D (SAVED:
the runner's overland fixture undone), but in road and lostroad. The seeds, hit points and SPELL's variables given
here were measured in the original:

- all: DAMAGE to the whole party three times (one die and no save; a save each, the made save taking all; a save each):
  the forms 224, 208 and 192.
- each: LOAD CHARACTER 2, then five DAMAGE forms on one member (the selected member with no save and with one, the
  random one, the blows).
- made: a made save hurt too (0x10): the selected member takes half (8 of 16), the random one all (12).
- road: the overland entered (dqk_road's overland_start), sixteen blows (16).
- spell: SPELL four times (31, 0x99, 1, 3: its records HOLDERS) and ADD NPC 112, 113, 114 (no room for 114: 8 in the
  party, and +0x9b of 113, the selected one, is written) and 115 after LOAD CHARACTER 1.
- lost and lost2: a party lost in a DAMAGE of the entry's script, from the start menu, then part 52b's menu (Inv, Area,
  a turn, View, Encamp; or a turn and a step) and the camp from main, with its Load. The defeat stands 3 seconds
  before its prompt: the state is read after a wait ("\\r~4").
- lostroad: the same on the overland (its menu of Encamp and the directions).
- loststep: the party lost in a GOSUB of the script a step runs: no menu, the camp from main at once.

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


def made_block(b):
    """Saves made (with the bonus 15), the made one hurt too (0x10): the selected member's half (6c70:241c), then
    the random one's whole (6c70:248b)."""
    b.op("PRESS_KEY")
    b.op("LOAD_CHARACTER", imm(2))
    damage(b, 159, 4, 6, 1, 130)
    damage(b, 159, 3, 6, 1, 0)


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


def step_block(b):
    """From the start menu: the party lost in a GOSUB of the location vector's script, which a step runs: neither the
    rest of the GOSUB nor the script's after it is reached."""
    b.op("PRESS_KEY")
    start_files(b, 1)
    b.op("EXIT")
    b.label("vector1")
    b.op("GOSUB", dqkecl.Ref("lost"))
    b.op("PRINTCLEAR", text("NOT REACHED"))
    b.op("PRESS_KEY")
    b.op("EXIT")
    b.label("lost")
    b.op("PRINTCLEAR", text("GO"))
    b.op("DAMAGE", imm(244), imm(10), imm(10), imm(255), imm(0))
    b.op("PRINTCLEAR", text("NOT REACHED"))
    b.op("PRESS_KEY")
    b.op("RETURN")


def hit_points(states):
    """The hit points of the party at the last step, in the party's order (the records of the original)."""
    return [record[HIT_POINTS] for record in states[-1]["rec"]]


# Saved game A as it is, in 3D (mode 4), as the seeds were measured: dqk_road's fixture (the overland's) undone.
SAVED = {**{a: 0 for a in R.FIXTURE if a != 0x16}, 0x22: 1}
# SPELL's records: member 0 not active; 31, the marked 0x63 and 1 at the places SPELL's variables then give.
HOLDERS = {0: {0x18B: 0}, 1: {0xCF: 0x1F}, 2: {0xCE: 0x63}, 3: {0x150: 0x01}}
# The flows: (variables added to the fixture, the test block, the steps; the first step is the start).
ALL = (SAVED, all_block, [
    S("", 0x5C0869B4), S(r"\r", 0x5C0869B4), S(r"\r", 0x5C0869B4), S(r"\r", 0x5C0869B4),
    S(r"\r", 0x7659370F), S(r"\r", 0x64E44872), S(r"\r", 0x64E44872), S(r"\r", 0x64E44872),
    S(r"\r", 0x7D23A2C0), S(r"\r", 0x7D23A2C0),
])
EACH = (SAVED, each_block, [
    S("", 0x00F61BD0), S(r"\r", 0x00F61BD0), S(r"\r", 0xC7D7027B), S(r"\r", 0xC7D7027B),
    S(r"\r", 0xFF55E92A), S(r"\r", 0xFF55E92A), S(r"\r", 0xD2C1100D), S(r"\r", 0xD2C1100D),
    S(r"\r", 0x21B43784), S(r"\r", 0xA392891D), S(r"\r", 0x8E3F0459), S(r"\r", 0x03F33312),
    S(r"\r", 0x03F33312),
])
ROAD = ({}, road_block, [
    S("", 0xF17DDCAB), S(r"\r", 0xADEF456F), S(r"\r", 0x472E04B7), S(r"\r", 0xA392891D),
    S(r"\r", 0x7C115A6E), S(r"\r", 0x7C115A6E), S(r"\r", 0x7C115A6E),
])
SPELL = (SAVED, spell_block, [
    S("", 0x3039), S(r"\r", 0x3039), S(r"\r", 0x3039), S(r"\r", 0x3039), S(r"\r", 0x3039),
])
MADE = (SAVED, made_block, [
    S("", 0xED699511), S(r"\r", 0xED699511), S(r"\r", 0x6E21BAC8), S(r"\r", 0x6E21BAC8),
])
# Lost from the start menu (52b's menu after the defeat; the waits "~4" and "~3" are the runner's). The seeds
# and modes are the probe's (probes/logs/lost.log, lost2.log): the camp from main is the mode-0 step.
LOST = (SAVED, lost_block, [
    S("", 0x3039), S(r"\r", 0x23057A5D), S(r"\r~4", 0x64E44872), S(r"\r", 0x64E44872),
    S("i", 0xC7D7027B), S("~3", 0xC7D7027B), S("a", 0xC7D7027B), S(r"\>", 0xC7D7027B), S("v", 0xC7D7027B),
    S("e", 0xC7D7027B), S("a", 0xC7D7027B), S("e", 0xC7D7027B, mode=0), S("a", 0xC7D7027B, mode=0),
])
LOST2 = (SAVED, lost_block, [
    S("", 0x3039), S(r"\r", 0x23057A5D), S(r"\r~4", 0x64E44872), S(r"\r", 0x64E44872),
    S(r"\<", 0x64E44872), S(r"\^", 0x64E44872, mode=0), S("l", 0x64E44872, mode=0),
])
LOSTROAD = ({}, lost_block, [
    S("", 0x3039), S(r"\r", 0x23057A5D), S(r"\r~4", 0x64E44872), S(r"\r", 0x64E44872, mode=3),
    S(r"\<", 0x64E44872, mode=0), S(r"\^", 0x64E44872, mode=0),
])
LOSTSTEP = (SAVED, step_block, [
    S("", 0x3039), S(r"\r", 0x3039), S(r"\^", 0x64E44872), S(r"\r~4", 0xC7D7027B), S(r"\r", 0xC7D7027B, mode=0),
])
FLOWS = {"all": ALL, "each": EACH, "made": MADE, "road": ROAD, "spell": SPELL, "lost": LOST, "lost2": LOST2,
         "lostroad": LOSTROAD, "loststep": LOSTSTEP}
# The hit points at the end, in the party's order, and SPELL's variables 0x100-0x107.
HIT_POINTS_END = {"all": [119, 53, 67, 98, 87, 58], "each": [134, 53, 40, 76, 83, 14],
                  "made": [122, 61, 70, 106, 98, 69], "road": [120, 49, 78, 98, 79, 43]}
SPELL_VARIABLES = "0101ff058203ff05"


def run_flow(v, work, name):
    variables, block, steps = FLOWS[name]
    states = R.road_run(v, work, name, variables, HOLDERS if name == "spell" else {}, block, steps, start_menu=name.startswith("lost"))
    if name in HIT_POINTS_END:
        v.value(f"the hit points at the end ({name}), measured", HIT_POINTS_END[name], hit_points(states))
    if name == "spell":
        v.value("SPELL's variables 0x100-0x107, measured", SPELL_VARIABLES, states[-1]["vars"][0xFF:0x107].hex())


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) +
                        " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_script")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in FLOWS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        run_flow(v, work, name)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
