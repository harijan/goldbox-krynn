#!/usr/bin/env python3
"""The Dark Queen of Krynn's camp Magic (the menu's Magic 7070:1671, Memorize 7070:0c33, its table
7070:073b and 0328, the sort 0b64 and the marks dropped 01d4, the list 849a:2080 in modes 2, 5 and 8,
and View's Spells 86b8:0d24 in mode 0) in the original and in eclplay (DARK-QUEEN.md's step 4, part
46a: dqk-46a-memorize; docs/checks.md, "Checks against the original": dqk_magic). Both sides start as
dqk_camp's walk does (saved game A, or a fixture of dqk_modify.modified), then Encamp (e) and the
flow's keys, step by step; each step is compared as dqk_rest's are: the screen (RGB; the mouse's
pointer masked, the camping picture masked on the menus that show it), the variables
0x0001-0x0400, the RandSeed, the mode (DS:ae57), the party's records (bytes 0x44 on) and the effect
chains. The RandSeed is copied before Encamp and must agree at every step (dqk_fight_lib.freeze_purges
freezes the memory cache's purges, which draw nothing here).

The flows (--flows, one or more of them):
  memorize  saved game A: Magic (m), TIMASALIN (\\v), Memorize (m), three spells marked (m, m, m), Escape
            ("spells OK? "), Keep (\\r), Escape to the camp's menu, Escape to the adventure: the list's
            rows, the marks sorted (Detect Magic, the special, drops out of the list, so the row after
            it is Bless), the table, "spells OK? " and the Magic menu again. His grimoire is longer than
            its ten rows, so the list has the scroll bar (21e9:082d); before Escape it is scrolled: past
            the window's end, back up inside it, a spell marked there (the rows stay as they were scrolled,
            DS:1d14), a page down and up, past both ends, and up to the first heading. After Keep, Rest (r) in
            the Magic menu: the rest menu's time is the longest the marks need, 4 hours and 15 minutes a level
            (the level-1 marks Detect Magic, Bless twice and the scrolled Enlarge, four in all: 05:00, 60 ticks,
            read on both screens); Rest (r) runs it, and the Magic menu is back, the rest not interrupted (the
            vector's rolls at ticks 16, 32 and 48 do not interrupt with eclplay's default seed).
  view      a fixture (dqk_modify): ROLAND's one memorised spell is marked only (0x81), TIMASALIN has
            22 bytes memorised, out of order, spell 3 twice (the count "(2)"), more rows than the 17
            shown. The sheet of ROLAND (v), its Spells (s): nothing drawn (the marked spell is not
            listed), the sheet's menu again; Escape to the camp, TIMASALIN (\\v),
            TIMASALIN's sheet (v), Spells (s): the list "in Memory" with the longest scroll bar, two pages
            down, then the sheet again (Escape), and the camp's menu (Escape).
  refuse    a fixture: TIMASALIN's cleric level 1 a day is 1 (0x167), he has learned spells 0x0f and 0x2f,
            and CINDER is inactive (+0x18b 0).
            Magic with TIMASALIN: Memorize marks Detect Magic (the special), then Bless, and a second Bless is
            ignored (the level is used up); Escape, then Exit at "spells OK? " (the marks dropped, a 0 left before
            and after the learned spells); Memorize again, Detect Magic marked and sorted, dropped by Escape; ROLAND
            (Up) has no spells: "cannot memorize any spells"; CINDER (two Downs) is inactive:
            "is in no condition to memorize spells".

    python3 tools/dosbox/checks/dqk_magic.py [--workdir DIR] [--flows memorize,view] [--verbose]

  cast      a fixture (dqk_modify): TIMASALIN's grimoire holds eight memorised spells (Bless, Cure Light Wounds twice,
            Detect Magic, Burning Hands, Enlarge, Shocking Grasp, Cure Disease) and 30 hit points; ROLAND 100. The
            Magic menu's Cast: the list from its first row, Bless (on the party, the picker not asked), Cure Light
            Wounds (Down, Cast: the picker on the caster, Return ignored, Select), the picker left by Escape with the
            spell kept, Burning Hands refused ("Can't be cast here...", "Lose it? ", No), Detect Magic on the caster
            (self), the list's Escape, the Magic menu and the camp's menu.
  heal      the cast fixture's ROLAND at 50 hit points, TIMASALIN with two Heals (0x24) memorised, and BALTHIR's first
            effect node a disease (0xb9): Heal on ROLAND (Up from the caster, Select), the second Heal on BALTHIR (the
            picker starts on ROLAND, two Downs, Select): "is Cured", the disease's death, and the list empty ("has
            no spells memorized"), the Magic menu after it.
  command   the cast fixture with no Encamp: the adventure's command bar, End to TIMASALIN, Cast (c): the same list,
            Bless, and Escape back to the 3D view.

  raise     a fixture (dqk_modify): ROLAND, CINDER and BALTHIR dead (BALTHIR of poison, node 0 0x37), ROARK dead and drained
            (fighter 8 of 9, thief 8 of 10, experience 130,000 of 500,000), TIMASALIN's memorised 0x0e 0x1a 0x23 0x43 0x43
            0x4b 0x4b 0x66 0x66 0x66 0x69, eclplay's --seed 3. Magic, TIMASALIN's list: Friends (self), Slow Poison and
            Strength on BALTHIR and WALKER, Neutralize twice on BALTHIR (the second "is unaffected"), Raise Dead on CINDER
            (an elf: nothing) and ROLAND (raised), Restoration three times on ROARK (thief, then the undrained experience
            with a fighter level), Resurrection on ROARK; then the Magic menu and the camp's menu, Escape to the adventure.
  restore   Restoration's other cases (RESTORE_CHANGES): a knight below the top level, two pairs of classes that need the same
            experience, a constitution of 3, a human who changed class, and nothing lost.

Not compared: Scribe and Display (their stops; part 46b). Rest is compared at its end in `memorize` only;
dqk_rest.py's flows compare the rest itself.
Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import dataclasses
import pathlib
import sys
import time

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import checklib  # noqa: E402
import dqk_camp  # noqa: E402
import dqk_fight  # noqa: E402
import dqk_fight_lib  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_modify  # noqa: E402
import dqk_rest  # noqa: E402

cokbox = checklib.cokbox
VARIABLES = 0x400
DS_SEED = dqk_lib.DS_SEED    # DS:ca0e
DS_MODE = 0xAE57
C2EF = dqk_camp.C2EF
POINTER = dqk_camp.POINTER
# The record offsets the fixtures write (dqk_modify's changes: a member's record bytes).
MEMO_CLERIC_LEVEL_1 = 0x166 + 1      # the spells a day: cleric (class 0), level 1
MEMO_INACTIVE = 0x18B                # active: 0 is inactive (the refusal of 05b1)
MEMO_BYTES = 0xCE                    # the memorised spell bytes (0x89 of them)
# View's list: 22 memorised bytes TIMASALIN (cleric 9, mage 8) may cast, out of order, spell 3 twice.
MEMO_LONG = (0x10, 3, 1, 0x3c, 0x17, 5, 6, 3, 8, 9, 0x0a, 0x0b, 0x0c, 0x16, 0x0d, 0x0e, 0x0f, 0x18, 0x19, 0x1a,
             0x1b, 0x1c)


@dataclasses.dataclass(frozen=True)
class Step:
    label: str
    keys: str            # typed after the previous step's keys (the camp's menu is E)
    wait: str = "menu"   # "menu": a key is waited for; "say": a timed message first, then the key wait
    picture: bool = True # the camping picture is on the screen, animating: masked. A list or a sheet
                         # covers it (DS:c2ef stays above 0): there its cells hold the spells' names


@dataclasses.dataclass(frozen=True)
class Flow:
    name: str
    steps: tuple
    fixture: object = None   # a dict of dqk_modify changes (None: saved game A)
    rewrites: object = None  # a dict of dqk_modify rewrites (the members' effect nodes)
    camp: bool = True       # Encamp (E) first; False: the adventure's command bar (command)
    seed: object = None     # eclplay's --seed for the port (None: its default)


# part 46c (cast, heal, command): the fixtures and the steps. The cast fixture: TIMASALIN's memorised spells (0xce on, the
# ids Bless 1, Cure Light Wounds 3 twice, Detect Magic 5, Burning Hands 9, Enlarge 0xc, Shocking Grasp 0x14, Cure Disease
# 0x27) and 30 hit points; ROLAND at 100. The heal fixture: two Heals (0x24) and BALTHIR's first node a disease (0xb9).
CAST_CHANGES = {0: {0x198: 100},
                1: {0xCE: 0x01, 0xCF: 0x03, 0xD0: 0x03, 0xD1: 0x05, 0xD2: 0x09, 0xD3: 0x0C, 0xD4: 0x14,
                    0xD5: 0x27, 0x198: 30}}
HEAL_CHANGES = {0: {0x198: 50}, 1: {0xCE: 0x24, 0xCF: 0x24}}
HEAL_REWRITES = {2: {0: (0xB9, 900, 0xFF, 1)}}

CAST_STEPS = (
    Step("the Magic menu", "m"),
    Step("TIMASALIN selected in the Magic menu", "\\v"),
    Step("Cast: TIMASALIN's list from the first row", "c", picture=False),
    Step("Bless cast on the party: the list again", "c", "say", picture=False),
    Step("Cast Cure Light Wounds (the first row): the picker on the caster", "c", "say"),
    Step("Return ignored at the picker", "\\r"),
    Step("Select: Cure Light Wounds on TIMASALIN", "s", "say", picture=False),
    Step("Cast the row again: the picker opens", "c", "say"),
    Step("Escape at the picker: the spell kept, back to the list", "\\e", picture=False),
    Step("Down: Detect Magic's row; Cast: self, 'casts', the list again", "\\vc", "say", picture=False),
    Step("Cast: Burning Hands's row, Can't be cast here..., Lose it? ", "c", picture=False),
    Step("Lose it? No: nothing, the list again", "n", picture=False),
    Step("Cast again: Lose it? ", "c", picture=False),
    Step("Lose it? Yes: Burning Hands forgotten", "y", picture=False),
    Step("Escape from the list: the Magic menu", "\\e"),
    Step("Escape from Magic: the camp's menu", "\\e"),
)

HEAL_STEPS = (
    Step("the Magic menu", "m"),
    Step("TIMASALIN selected in the Magic menu", "\\v"),
    Step("Cast: TIMASALIN's list", "c", picture=False),
    Step("Heal: the picker on the caster", "c", "say"),
    Step("Up: ROLAND", "\\^"),
    Step("Select: Heal on ROLAND", "s", "say", picture=False),
    Step("Cast again: the picker for the second Heal", "c", "say"),
    Step("Heal: the picker on ROLAND (the last pick)", "c", "say"),
    Step("Down twice: BALTHIR", "\\v\\v"),
    Step("Select: Heal on BALTHIR: cured, the disease's death", "s", "say"),
    Step("the list empty: has no spells memorized", "\\e", "say"),
    Step("the camp's menu after Escape", "\\e"),
)

COMMAND_STEPS = (
    Step("the adventure's command bar (no Encamp): TIMASALIN selected by End", "\\#4f", picture=False),
    Step("Cast: TIMASALIN's list from the first row", "c", picture=False),
    Step("Bless cast on the party: the list again", "c", "say", picture=False),
    Step("Escape from the list: the 3D view and the command bar", "\\e"),
)

MEMORIZE_STEPS = (
    Step("the Magic menu", "m"),
    Step("TIMASALIN selected in the Magic menu", "\\v"),
    Step("Memorize: TIMASALIN's list from the first row", "m", picture=False),
    Step("the first spell marked (Detect Magic, the special)", "m", picture=False),
    Step("the second marked (Bless, now the first row)", "m", picture=False),
    Step("the third marked (Bless again)", "m", picture=False),
    Step("Down past the window's last row: scrolled", "\\v" * 10, picture=False),
    Step("two Ups: the rows stay scrolled", "\\^\\^", picture=False),
    Step("a spell marked there: the list comes back scrolled as it was", "m", picture=False),
    Step("PgDn: the bottom row shown", "\\#51", picture=False),
    Step("PgDn again: a page down", "\\#51", picture=False),
    Step("PgUp: the top row shown", "\\#49", picture=False),
    Step("PgUp four times more: the first spell", "\\#49" * 4, picture=False),
    Step("Up: past the start to the last spell", "\\^", picture=False),
    Step("Down: past the end to the first spell, its heading shown", "\\v", picture=False),
    Step("ten Downs and ten Ups: the first spell at the top, its heading hidden", "\\v" * 10 + "\\^" * 10,
         picture=False),
    Step("Up: the heading shown, the first spell still the current one", "\\^", picture=False),
    Step("spells OK? after Escape from the list", "\\e", picture=False),
    Step("the Magic menu after Keep", "\\r"),
    Step("Rest in the Magic menu: the rest menu, its time the four marks need (05:00)", "r"),
    Step("Rest: the rest runs and is not interrupted; the Magic menu after it", "r", "rest"),
    Step("the camp's menu after Escape from Magic", "\\e"),
    Step("the adventure after Escape from the camp", "\\e"),
)

VIEW_STEPS = (
    Step("the sheet of ROLAND (v)", "v", picture=False),
    Step("ROLAND's Spells: nothing drawn, the sheet's menu again", "s", picture=False),
    Step("the camp's menu after the sheet's Escape", "\\e"),
    Step("TIMASALIN selected in the camp's menu", "\\v"),
    Step("TIMASALIN's sheet", "v", picture=False),
    Step("TIMASALIN's Spells: the list in Memory", "s", picture=False),
    Step("the list two pages down", "\\#51\\#51", picture=False),
    Step("the sheet again after the list's Escape", "\\e", picture=False),
    Step("the camp's menu after the sheet's Escape", "\\e"),
)

REFUSE_STEPS = (
    Step("the Magic menu (ROLAND)", "m"),
    Step("TIMASALIN selected in Magic", "\\v"),
    Step("Memorize: TIMASALIN's list", "m", picture=False),
    Step("Detect Magic marked (the special's one)", "m", picture=False),
    Step("Bless marked (the cleric level 1's one)", "m", picture=False),
    Step("a second Bless ignored: the level used up", "m", picture=False),
    Step("spells OK? after Escape", "\\e", picture=False),
    Step("the Magic menu after Exit: the marks dropped", "e"),
    Step("Memorize again: the list, the marks' places empty round the two learned", "m", picture=False),
    Step("Detect Magic marked in the first of them, and sorted", "m", picture=False),
    Step("spells OK? after Escape again", "\\e", picture=False),
    Step("the Magic menu after Escape: the mark dropped", "\\e"),
    Step("ROLAND selected (Up): no spells", "\\^"),
    Step("Memorize for ROLAND: cannot memorize any spells", "m", "say"),
    Step("CINDER selected (two Downs): inactive", "\\v\\v"),
    Step("Memorize for CINDER: no condition to memorize", "m", "say"),
)

# part 46d (raise): the camp's spells with no handler before it. The fixture: ROLAND, CINDER and BALTHIR dead (BALTHIR of
# poison: node 0 is 0x37), ROARK dead and drained (fighter 8 of 9, thief 8 of 10, experience 130,000 of 500,000, most 80 of 98,
# base hit points 52), TIMASALIN's memorised bytes 0x0e 0x1a 0x23 0x43 0x43 0x4b 0x4b 0x66 0x66 0x66 0x69. WALKER is alive.
# eclplay's --seed 3: Strength's die is 1 (18/100 for WALKER, the d6 read from the seed).
RAISE_DEAD = {0x64: 6, 0x65: 0, 0x18B: 0, 0x198: 0}   # the status word, its high byte, active, hit points
RAISE_MEMO = (0x0E, 0x1A, 0x23, 0x43, 0x43, 0x4B, 0x4B, 0x66, 0x66, 0x66, 0x69)


def raise_le(value, count, at):
    """The bytes of value, little-endian, from at: count of them (the experience's longs)."""
    return {at + i: (value >> (8 * i)) & 0xFF for i in range(count)}


RAISE_CHANGES = {
    0: RAISE_DEAD,
    1: {MEMO_BYTES + i: b for i, b in enumerate(RAISE_MEMO)},
    2: RAISE_DEAD,
    3: RAISE_DEAD,
    4: {**RAISE_DEAD, 0xA0: 9, 0xA7: 8, 0xA4: 10, 0xAB: 8, 0xBE: 98, 0x89: 80, 0xC0: 52,
        **raise_le(130000, 4, 0x44), **raise_le(500000, 4, 0x48)},
}
RAISE_REWRITES = {3: {0: (0x37, 0, 0xFF, 0)}}

# Each Cast's picker says "casts" first (wait "say"); the spells with a text say it (the self cast, Slow Poison, Neutralize,
# Raise Dead, Resurrection); Strength, the nothing-said raises and Restoration are quiet. Each Cast's row is the first one
# left: a cast spell (its bit 7) leaves the list. Up and Down move the picker from the last pick.
RAISE_STEPS = (
    Step("the Magic menu", "m"),
    Step("TIMASALIN selected in the Magic menu", "\\v"),
    Step("Cast: TIMASALIN's list from the first row", "c", picture=False),
    Step("Friends cast on TIMASALIN (self): casts, the list again", "c", "say", picture=False),
    Step("Slow Poison: the picker on TIMASALIN, casts first", "c", "say"),
    Step("Down twice: BALTHIR; Select: Slow Poison on BALTHIR, is affected", "\\v\\vs", "say", picture=False),
    Step("Strength: the picker on BALTHIR", "c", "say"),
    Step("Down twice: WALKER; Select: Strength on WALKER (nothing said)", "\\v\\vs", picture=False),
    Step("Neutralize Poison: the picker on WALKER", "c", "say"),
    Step("Up twice: BALTHIR; Select: Neutralize on BALTHIR, is unpoisoned", "\\^\\^s", "say", picture=False),
    Step("Neutralize again: the picker on BALTHIR", "c", "say"),
    Step("Select: Neutralize on BALTHIR again, is unaffected", "s", "say", picture=False),
    Step("Raise Dead: the picker on BALTHIR", "c", "say"),
    Step("Up: CINDER; Select: Raise Dead on CINDER (an elf: nothing, used up)", "\\^s", picture=False),
    Step("Raise Dead again: the picker on CINDER", "c", "say"),
    Step("Up twice: ROLAND; Select: Raise Dead on ROLAND, is raised", "\\^\\^s", "say", picture=False),
    Step("Restoration: the picker on ROLAND", "c", "say"),
    Step("Up twice: ROARK (past the start to WALKER); Select: Restoration on ROARK", "\\^\\^s", picture=False),
    Step("Restoration again: the picker on ROARK", "c", "say"),
    Step("Select: Restoration on ROARK again (thief 10)", "s", picture=False),
    Step("Restoration again: the picker on ROARK", "c", "say"),
    Step("Select: Restoration on ROARK again (fighter 9, the undrained experience)", "s", picture=False),
    Step("Resurrection: the picker on ROARK", "c", "say"),
    Step("Select: Resurrection on ROARK, is resurrected; the list empty", "s", "say"),
    Step("Escape from the Magic menu: the camp's menu", "\\e"),
    Step("Escape from the camp: the adventure", "\\e"),
)

# restore: Restoration's other cases, each member drained alive. ROLAND, a knight of 8 of 11 (constitution 17: 3 a level below
# the top of 10); TIMASALIN, cleric 11 and White Robe 11 of 12 (both need 1,000,000: the mage, the later; then the cleric, the
# last level: the experience before); CINDER, cleric 3 and mage 4 of 5, constitution 3 (-2 over the two classes with a level
# before the drain: the fighter's byte is 0); BALTHIR made a human who was a cleric of 8 and is a ranger of 9 of 10: the old class
# is taken for a drained one, and he becomes a cleric of 1 with no experience, as the original has it; ROARK, fighter 6 and
# thief 7 of 8 (both need 70,001: the thief); WALKER with nothing lost and experience for a level: only may-train.
def restore_drained(level, undrained, most, most_before, base, points, experience, before):
    """A drained member's bytes: the levels now and before, the most hit points now and before, their base, the hit points,
    the experience now and before."""
    return {**{0xA5 + k: v for k, v in enumerate(level)}, **{0x9E + k: v for k, v in enumerate(undrained)},
            0x89: most, 0xBE: most_before, 0xC0: base, 0x198: points,
            **raise_le(experience, 4, 0x44), **raise_le(before, 4, 0x48)}


RESTORE_CHANGES = {
    0: restore_drained((0, 8, 0, 0, 0, 0, 0), (0, 11, 0, 0, 0, 0, 0), 100, 134, 73, 5, 300000, 1000001),
    1: {**restore_drained((11, 0, 9, 0, 0, 11, 0), (12, 0, 9, 0, 0, 12, 0), 61, 90, 61, 40, 900000, 2000000),
        **{MEMO_BYTES + i: 0x66 for i in range(8)}},
    2: {**restore_drained((3, 0, 9, 0, 0, 4, 0), (5, 0, 0, 0, 0, 5, 0), 40, 77, 40, 250, 20000, 30000), 0x80: 3, 0x81: 3},
    3: {**restore_drained((0, 0, 0, 0, 9, 0, 0), (8, 0, 0, 0, 10, 0, 0), 70, 106, 60, 3, 300000, 500000),
        0x58: 6, 0xAC: 8, 0x92: 8},
    4: restore_drained((0, 0, 6, 0, 0, 0, 7), (0, 0, 8, 0, 0, 0, 8), 60, 75, 35, 60, 65000, 60000),
    5: restore_drained((10, 0, 0, 0, 0, 0, 12), (10, 0, 0, 0, 0, 0, 12), 60, 69, 69, 69, 900000, 0),
}


def restore_steps(casts):
    """Two steps a cast: the picker (on the last pick), and the keys to the member and Select."""
    steps = [Step("the Magic menu", "m"), Step("TIMASALIN selected in the Magic menu", "\\v"),
             Step("Cast: TIMASALIN's list", "c", picture=False)]
    for who, move in casts:
        steps += [Step(f"the picker for {who}", "c", "say"), Step(f"Restoration on {who}", move + "s", picture=False)]
    return tuple(steps)


RESTORE_STEPS = restore_steps((
    ("ROLAND (knight 9)", "\\^"), ("TIMASALIN (mage 12)", "\\v"), ("TIMASALIN again (cleric 12, the last level)", ""),
    ("CINDER (constitution 3)", "\\v"), ("BALTHIR (a class changed)", "\\v"), ("ROARK (thief 8)", "\\v"),
    ("WALKER (nothing lost)", "\\v")))

FLOWS = {
    "memorize": Flow("memorize", MEMORIZE_STEPS),
    "view": Flow("view", VIEW_STEPS, fixture={0: {MEMO_BYTES: 0x81},
                                              1: {MEMO_BYTES + i: b
                                                  for i, b in enumerate(MEMO_LONG)}}),
    "refuse": Flow("refuse", REFUSE_STEPS, fixture={1: {MEMO_CLERIC_LEVEL_1: 1, MEMO_BYTES: 0x0F,
                                                     MEMO_BYTES + 1: 0x2F},
                                                    2: {MEMO_INACTIVE: 0}}),
    "cast": Flow("cast", CAST_STEPS, fixture=CAST_CHANGES),
    "heal": Flow("heal", HEAL_STEPS, fixture=HEAL_CHANGES, rewrites=HEAL_REWRITES),
    "command": Flow("command", COMMAND_STEPS, fixture=CAST_CHANGES, camp=False),
    "raise": Flow("raise", RAISE_STEPS, fixture=RAISE_CHANGES, rewrites=RAISE_REWRITES, seed=3),
    "restore": Flow("restore", RESTORE_STEPS, fixture=RESTORE_CHANGES),
}


def fixture_bytes(flow):
    return dqk_modify.modified(rewrites=flow.rewrites, changes=flow.fixture)


def settle(box, wait):
    """The original's state after a step's keys: a timed message (say) ends first, or a rest ends (and
    its text), then the game's wait for a key."""
    if wait == "say":
        time.sleep(1)
        dqk_rest.still_text(box)
    elif wait == "rest":
        time.sleep(1)                 # the rest starts after its key is taken
        while box.ds_byte(dqk_rest.DS_RESTING):
            time.sleep(0.1)
        dqk_rest.still_text(box)
    return dqk_camp.wait_key(box)


def run_flow(verdict, flow, work, verbose):
    fixture = fixture_bytes(flow) if flow.fixture or flow.rewrites else None
    # The keys before the flow's steps: Encamp (E), or nothing for the command bar (no Encamp).
    prefix = dqk_camp.START + ("E" if flow.camp else "")
    ported = [dqk_rest.port_run(work, f"{flow.name}-0", prefix, fixture, seed=flow.seed)]
    typed = ""
    for n, step in enumerate(flow.steps, 1):
        typed += step.keys
        ported.append(dqk_rest.port_run(work, f"{flow.name}-{n}", prefix + typed, fixture, seed=flow.seed))
    for port in ported:
        if "not yet ported" in port.log:
            verdict.check(False, f"{flow.name}: the port runs its keys (no stop)",
                          port.log.strip().splitlines()[-1])
    files = {"SAVE/SAVGAMA.QSV": fixture} if fixture is not None else None
    box_dir = work / f"box-{flow.name}"
    with cokbox.Box(workdir=box_dir, game="dark-queen", verbose=verbose, timeout=900,
                    files=files) as box:
        for _ in range(600):
            shot = box.screenshot()
            if (shot.width, shot.height) == (320, 200) and len(shot.colours()) >= 8:
                break
            box.settle(0.1)
        dqk_lib.escape_title(box)
        freeze = (box.ds - 0x422E + 0x261B) * 16 + 0x05BE   # dqk_menus' freeze_cycles
        if box.read(freeze, 1) != b"\x55":
            raise cokbox.BoxError("261b:05be is not where it was expected")
        box.write(freeze, b"\xcb")
        dqk_lib.load_saved_game(box)
        box.keys("b")
        box.settled(tolerance=64)
        _, _, answer = dqk_lib.protection(box)
        box.keys(answer + "\\r")
        box.settled(tolerance=64)
        box.keys(dqk_camp.ORIGINAL_WALK)
        box.settled(tolerance=64)

        # The RandSeed is the port's at the camp's menu (its --state): frozen purges, then copied.
        dqk_fight_lib.freeze_purges(box)
        box.set_seed(ported[0].seed)
        if flow.camp:
            box.keys("e")
        shot = dqk_camp.wait_key(box)
        label = "the camp's menu" if flow.camp else "the command bar"
        dqk_rest.compare(verdict, flow.name, box, label, shot, ported[0],
                         dqk_rest.masks_for(box, False), False, work)
        for n, step in enumerate(flow.steps, 1):
            dqk_rest.type_step(box, step)
            shot = settle(box, step.wait)
            masks = dqk_rest.masks_for(box, False) if step.picture else [POINTER]
            dqk_rest.compare(verdict, flow.name, box, step.label, shot, ported[n], masks, False, work)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--workdir")
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS))
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_magic")
    verdict = checklib.Verdict()
    for name in opts.flows.split(","):
        if name not in FLOWS:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
        run_flow(verdict, FLOWS[name], work, opts.verbose)
    return verdict.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
