#!/usr/bin/env python3
"""The party's list as a mouse area of the bars, the camp's, and WHO's Escape and mouse, against the original in
DOSBox-X (DARK-QUEEN.md's step 4, part 52e: dqk-52e-list; docs/checks.md, "Checks against the original": dqk_list).

Eleven flows (--flows, default all of them), each a test block in place of block 1 of a copy of DISK3\\ECL.GLB with saved
game A, compared with dqk_road.py's runner (road_run: the screens, the variables, the records, RandSeed, the mode and
the facing at each step, and the selected member, DS:ad67, except while WHO waits):

- menus: the adventure's commands in 3D and their clicks on the list's rows: View's Exit, Encamp (its rows, then the
  rows past the six members, and Encamp's Exit), and the rows outside the list (a click at 300,80 is no area).
- treasure: the treasure's menu (a click on a row picks the member and the menu is built again for it), Exit's Yes
  No (a click there is not taken) and No, then the temple's menu.
- who: WHO's Select with the mouse: a click on a row selects it, a click outside does nothing, Select picks it.
  The hover steps are not compared by themselves: the port's keys end them with Escape, which ends WHO there (the
  click after each compares the screen, the hover's cursor shown in it).
- who2: WHO's Up, then Escape, which takes the member shown (the original does not stop there).
- camp: from the start menu, the camp from main (PROGRAM 0): a click on another member selects it, a click on the one
  selected is View Character, then Load's three keys.
- alt: Encamp's Alt and its Order (not measured before): a click on a row selects its member, Select then a click
  moves the member to the row (Place ends the moving), Exit.
- magic: Encamp's Magic (a click selects, on the one selected too), then the bars without the list, where a click
  does nothing: Rest's and Alt's Speed's.
- take: the treasure's Take (the bar Money Items Exit): a click selects, and Items is that member's.
- shop: the shop's menu, a click there, then Appraise's bar, which has no list (74b9:0b2b): a click does nothing.
- temple: the temple's menu, a click on another member and on the one selected.
- vault: the vault's menu (771f:0ac0): a click selects and the bar stays as it was: Money for a member with no coins
  comes back at once, and Items is that member's.
- scroll: part 53e, the memorise list's scroll bar with the mouse (21e9:0a0f): TIMASALIN's Memorize list, clicks on the
  arrows, the track above and below the thumb and the bar's edges, the button held on them, the thumb dragged.

    python3 tools/dosbox/checks/dqk_list.py [--flows menus,who] [--workdir DIR] [--verbose]

The measured values (RandSeed, the mode) are the original's, read in the flows. Each flow's block and fixture are the
scoping's (probes/ops, probes/logs). Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: dqkecl
import checklib  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_road as R  # noqa: E402
import dqk_ecl_party  # noqa: E402,F401  (registers WHO)
import dqk_ecl_text  # noqa: E402,F401  (registers PRINTCLEAR)
import dqk_vault  # noqa: E402
import dqkecl  # noqa: E402
from dqk_ecl_flow import start_files  # noqa: E402
from dqkecl import imm, var  # noqa: E402


def S(*args, selected=True, **more):
    """dqk_road's step, the selected member compared (selected=False while WHO waits: the original writes DS:ad67 as
    the picker goes on, 1bdb:3ae5, the port when it ends)."""
    return R.S(*args, selected=selected, **more)


SEED_START = 0x3039
# The variables of the 3D flows (the overland's fixture, as dqk_area's 3D flows give them).
IN_3D = {0x1A: 0, 0x22: 1, 0x24: 1}


def c(x, y):
    """A click at x, y (its button 1)."""
    return f"\\m{x},{y},1."


def h(x, y):
    """The pointer moved to x, y (no button)."""
    return f"\\m{x},{y}."


def menus_block(b):
    """The entry's PRESS KEY (the entry Return answers it), the start's LOAD FILES map and PRESS KEY, then the 3D
    commands (the block's EXIT ends it there)."""
    b.op("PRESS_KEY")
    start_files(b, 1)
    b.op("EXIT")


def treasure_block(b):
    """A treasure of 5 steel (COMBAT with no monsters, its treasure's menu), its PRESS KEY, variable 0x14
    set and COMBAT again (the temple's), then the end."""
    b.op("PRESS_KEY")
    start_files(b, 1)
    b.op("CLEARMONSTERS")
    b.op("TREASURE_ITEMS", imm(5), imm(0), imm(0), imm(0))
    b.op("COMBAT")
    b.op("PRINTCLEAR", dqkecl.text("BACK"))
    b.op("PRESS_KEY")
    b.op("SAVE", imm(1), var(0x14))
    b.op("COMBAT")
    b.op("PRESS_KEY")
    b.op("EXIT")


def who_block(b):
    """WHO's prompt on the bar (its text CHOOSE) after the start's text, then PRESS KEY and the end."""
    b.op("PRESS_KEY")
    start_files(b, 1)
    b.op("PRINTCLEAR", dqkecl.text("WHO GOES"))
    b.op("WHO", dqkecl.text("CHOOSE"))
    b.op("PRESS_KEY")
    b.op("EXIT")


def camp_block(b):
    """From the start menu: the start's text, then the camp from main (PROGRAM 0)."""
    b.op("PRESS_KEY")
    start_files(b, 1)
    b.op("PROGRAM", imm(0))
    b.op("EXIT")


def take_block(b):
    """A treasure of coins and items (500 steel, a gem, a jewel and two items), so Take has its bar."""
    b.op("PRESS_KEY")
    start_files(b, 1)
    b.op("CLEARMONSTERS")
    b.op("TREASURE_ITEMS", dqkecl.word(500), imm(1), imm(1), imm(2), imm(1), imm(0x50))
    b.op("COMBAT")
    b.op("PRESS_KEY")
    b.op("EXIT")


def shop_block(b):
    """The shop of stock 1 at the price factor 0x10."""
    b.op("PRESS_KEY")
    start_files(b, 1)
    b.op("SAVE", imm(0x10), var(0x28))
    b.op("STOCK", imm(1))
    b.op("PRESS_KEY")
    b.op("EXIT")


def service_block(variable):
    """COMBAT with variable set: the temple (0x14) or the vault (0x31)."""
    def block(b):
        b.op("PRESS_KEY")
        start_files(b, 1)
        b.op("CLEARMONSTERS")
        b.op("SAVE", imm(1), var(variable))
        b.op("COMBAT")
        b.op("SAVE", imm(0), var(variable))
        b.op("PRESS_KEY")
        b.op("EXIT")
    return block


# The flows: (variables added to the fixture, the test block, the steps; the first step is the start). The start menu
# is typed for camp (its Load and Begin, as dqk_area's hall: road_run's start_menu).
MENUS = (IN_3D, menus_block, [
    S("", SEED_START), S(r"\r", SEED_START),
    S(c(200, 50), SEED_START), S(c(200, 50), SEED_START),
    S("v", SEED_START), S("e", SEED_START), S("e", SEED_START, mode=2),
    S(c(200, 66), SEED_START), S(c(200, 75), SEED_START), S(c(200, 84), SEED_START),
    S("e", SEED_START, mode=4),
    S(c(140, 33), SEED_START), S(c(137, 40), SEED_START), S(h(135, 40), SEED_START),
    S(c(300, 79), SEED_START), S(c(300, 80), SEED_START),
])
TREASURE = (IN_3D, treasure_block, [
    S("", SEED_START), S(r"\r", SEED_START, mode=6, mode_compared=False),
    S(c(200, 50), SEED_START, mode=6, mode_compared=False),
    S(c(200, 58), SEED_START, mode=6, mode_compared=False),
    S(c(200, 58), SEED_START, mode=6, mode_compared=False),
    S("e", SEED_START, mode=6, mode_compared=False),
    S(c(200, 34), SEED_START, mode=6, mode_compared=False),
    S(r"\r", SEED_START, mode=6, mode_compared=False),
    S(c(200, 42), SEED_START, mode=6, mode_compared=False),
    S(c(200, 42), SEED_START, mode=6, mode_compared=False),
    S("v", SEED_START, mode=6, mode_compared=False),
    S("e", SEED_START, mode=6, mode_compared=False),
    S("e", 0x472E04B7, mode=6, mode_compared=False),
    S(c(200, 58), 0x472E04B7, mode=6, mode_compared=False),
    S("n", 0xC44DFDA3, mode=4),
    S(r"\r", 0xC44DFDA3, mode=1, mode_compared=False, skip=(0x14,)),
])


def W(keys, **more):
    """A step while WHO waits, at its measured RandSeed."""
    return S(keys, 0xED699511, selected=False, **more)


WHO = (IN_3D, who_block, [
    S("", SEED_START), W(r"\r"),
    W(h(200, 50), screen=False), W(c(200, 50)), W(c(200, 66)), W(c(60, 66)), W(c(200, 66)), W(r"\v"),
    W(h(80, 190), screen=False), S(c(80, 190), 0xED699511),
])
WHO2 = (IN_3D, who_block, [
    S("", SEED_START), W(r"\r"), W(r"\^"), S(r"\e", 0xED699511),
])
CAMP = ({}, camp_block, [
    S("", SEED_START), S(r"\r", SEED_START, mode=0),
    S(c(100, 50), SEED_START), S(c(100, 50), SEED_START),
    S("e", SEED_START), S(c(30, 58), SEED_START),
    S("l", SEED_START), S("y", SEED_START), S("t", SEED_START), S("a", SEED_START),
    S(r"\^", SEED_START),
])
# Encamp's Alt, then Order: a row picks (Select), Select begins a move, a row click moves the member to it, Place ends it.
# No RandSeed is measured here: the original's after Select is not the scoping's 3039 (it draws), so the port is compared with it.
ALT = (IN_3D, menus_block, [
    S(""), S(r"\r"),
    S("e", SEED_START, mode=2), S("a"),
    S(c(200, 58)), S(c(200, 66)),
    S("o"),
    S(c(200, 42)), S("s"), S(c(200, 66)), S("p"),
    S(c(200, 50)), S("e"), S("e"),
])
MAGIC = (IN_3D, menus_block, [
    S(""), S(r"\r"), S("e", mode=2), S("m"),
    S(c(200, 58)), S(c(200, 58)), S(c(200, 84)), S("e"),
    S("r"), S(c(200, 42)), S("e"),
    S("a"), S("s"), S(c(200, 42)), S("e"), S("e"),
])


def M(keys, **more):
    """A step in one of COMBAT's menus (the mode is not compared where the keys run out: dqk_road's doc)."""
    return S(keys, mode_compared=False, **more)


# BALTHIR (3) has a gem for the shop's Appraise, and no coins at the vault; ROLAND (0) keeps his 200 steel.
GEM, NO_COINS = {3: {0x4C: struct.pack("<3H", 0, 1, 0)}}, {3: {0x4C: bytes(6)}}
TAKE = (IN_3D, take_block, [
    S(""), M(r"\r"), M(r"\r"), M("t"), M(c(200, 58)), M(c(200, 58)), M("i"), M(r"\e"), M(c(200, 42)), M("e"),
])
SHOP = (IN_3D, shop_block, [
    S(""), M(r"\r"), M(c(200, 58)), M(c(200, 58)), M("a"), M(c(200, 42)), M("e"), M(c(200, 42)), M("v"),
], GEM)
TEMPLE = (IN_3D, service_block(0x14), [
    S(""), *(M(k, skip=(0x14,)) for k in (r"\r", c(200, 58), c(200, 58), "v", "e", c(200, 34))),
])
VAULT = (IN_3D, service_block(0x31), [
    S(""), M(r"\r"), M(c(200, 58)), M(c(200, 58)), M("m"), M(c(200, 34)), M(c(200, 50)), M("i"), M(r"\e"),
    M("m"), M(r"\e"),
], NO_COINS)


def held(x, y, to_x, to_y, seconds=3):
    """The button pressed at x, y, moved to to_x, to_y and held there for SECONDS; eclplay's for 800 of its polls (8
    seconds of its clock): each long enough for the list to stop."""
    return f"\\m{x},{y},1.\\h{to_x},{to_y},800.~{seconds}"


# Part 53e: the memorise list of TIMASALIN (Magic, Down to him, Memorize), longer than its ten rows, so it has the
# scroll bar (21e9:0a0f's mouse) at column 296, its cursor the sword: the arrow up takes rows 38 to 49 (drawn at 40 to
# 47), the track 50 to 111 (the thumb 8 pixels), the arrow down 112 to 121 (drawn at 112 to 119); a page is rows - 1
# = 9 rows. First clicks: each arrow's first and last pixels and the pixels past them, the track above and below the
# thumb, the thumb, the bar's columns 303 and 304; then the button held on each arrow and on the track (the pages end
# at the pointer), the up arrow left with the button down (at the list's top), the thumb dragged (to the middle, past
# the track's end, and off the bar, where it goes back), and keys after them; after Escape a click where
# the bar was does nothing in the Magic menu. The box is not turbo: a held arrow gives
# a row each 7 ticks (96 ms), which a click in a turbo box's faster time can reach.
SCROLL = (IN_3D, menus_block, [
    S(""), S(r"\r"), S("e", SEED_START, mode=2), S("m"), M(r"\v"), M("m"),
    M(c(299, 115)), M(c(299, 121)), M(c(299, 122)), M(c(299, 111)), M(c(299, 112)),
    M(c(299, 50)), M(c(299, 49)), M(c(299, 38)), M(c(299, 37)), M(c(299, 52)), M(c(299, 66)),
    M(c(303, 115)), M(c(304, 115)), M(c(299, 101)),
    M(held(299, 115, 299, 115, 8)), M(held(299, 45, 299, 45, 8)), M(held(299, 45, 280, 45)),
    M(held(299, 100, 299, 100)), M(held(299, 55, 299, 55)), M(held(299, 53, 299, 80)), M(held(299, 82, 299, 140)),
    M(r"\v"), M(held(299, 60, 200, 60)), M(r"\^"), M(r"\e"), M(c(299, 115)),
])
FLOWS = {"menus": MENUS, "treasure": TREASURE, "who": WHO, "who2": WHO2, "camp": CAMP, "alt": ALT, "magic": MAGIC,
         "take": TAKE, "shop": SHOP, "temple": TEMPLE, "vault": VAULT, "scroll": SCROLL}


def run_flow(v, work, name):
    variables, block, steps, *members = FLOWS[name]
    R.road_run(v, work, name, variables, members[0] if members else {}, block, steps, start_menu=name == "camp",
               vault=dqk_vault.vault_bytes("some") if name == "vault" else None,
               turbo=False if name == "scroll" else None)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) + " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_list")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in FLOWS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        run_flow(v, work, name)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
