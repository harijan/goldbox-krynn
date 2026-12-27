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
  heal      the cast fixture's ROLAND at 50 hit points, TIMASALIN with two Heals (0x24) memorised, and CINDER's first
            effect node a disease (0xb9): Heal on ROLAND (Up from the caster, Select), the second Heal on CINDER (the
            picker starts on ROLAND, two Downs, Select): "is Cured", the disease's death, and the list empty ("has
            no spells memorized", gone at the step's end), the Magic menu after it, the camp's menu, the 3D view.
  command   the cast fixture with no Encamp: the adventure's command bar, End to TIMASALIN, Cast (c): the same list,
            Bless, and Escape back to the 3D view.
  sweep     a fixture (sweep_fixture): TIMASALIN with 12 other memorised spells (SWEEP_CASTS), the messages' speed 0,
            ROLAND dead, ROARK stoned, CINDER diseased and slowed, BALTHIR blind, WALKER with a readied cursed item: each
            cast in the list's order, to the camp's menu.
  sweep2    the same with the other nine (SWEEP2_CASTS), a box of its own for the time limit: Remove Curse, Haste, Dispel
            Magic, Fire Shield (its "Flame type: " left by Escape, No, then Yes; and answered), Stone to Flesh.
  scribe    (part 46b) a fixture (scribe_fixture): TIMASALIN with five memorised spells, Shield (0x13) not known, and
            six scrolls: one with Shield alone (count 0x64, used up by it); Detect Magic, Invisibility and Cone of Cold;
            Read Magic; and three not listed (order 2's, one not read, a cleric's). CINDER (order 2) has one of each
            order's, BALTHIR (made order 3) one with both orders' bits. Magic (m), TIMASALIN (\\v), Scribe (s): each
            answer in turn (marked, known, already, none a day), "scribe these spells? " with Exit (cleared), the two
            marks again with Keep, Scribe again (the question first), CINDER's and BALTHIR's Scribe, then Rest cut to 04:40
            (56 ticks): Shield is learned at tick 51, its scroll is removed, and Invisibility comes at 52, where a walk
            that went on to the next scroll would bring it at 57. The items are compared at every step: dqk_treasure's
            member_items (the 17 bytes at +0x28 of each record's +8 list) against eclplay's --items.
  display   (part 46b) a fixture (display_fixture): ROLAND has the four effects with an empty name (a blank row each),
            TIMASALIN every one with a name (56), CINDER ones that are left out ("<No Spell Effects>"), BALTHIR a mix.
            Magic (m), Display (d), the list paged through (the scroll bar), a blank row the current one, Escape; again,
            and Return.

  raise     a fixture (dqk_modify): ROLAND, CINDER and BALTHIR dead (BALTHIR of poison, node 0 0x37), ROARK dead and drained
            (fighter 8 of 9, thief 8 of 10, experience 130,000 of 500,000), TIMASALIN's memorised 0x0e 0x1a 0x23 0x43 0x43
            0x4b 0x4b 0x66 0x66 0x66 0x69, eclplay's --seed 3. Magic, TIMASALIN's list: Friends (self), Slow Poison and
            Strength on BALTHIR and WALKER, Neutralize twice on BALTHIR (the second "is unaffected"), Raise Dead on CINDER
            (an elf: nothing) and ROLAND (raised), Restoration three times on ROARK (thief, then the undrained experience
            with a fighter level), Resurrection on ROARK; then the Magic menu and the camp's menu, Escape to the adventure.
  restore   Restoration's other cases (RESTORE_CHANGES): a knight below the top level, two pairs of classes that need the same
            experience, a constitution of 3, a human who changed class, and nothing lost.
  use       (part 50a) a fixture (use_fixture): ROLAND, TIMASALIN and CINDER with their potions, Wands and bundles of charges
            (USE_ITEMS: ITEM.DAT's entries, readied, the counts and charges of the scoping's), and the hit points of
            USE_CHANGES. Items (v, i) then Use (u) down the list: Speed (movement 12 to 24), two Giant Strengths (strength 21,
            the item gone), Extra Healing (charges 3 to 2), the Girdle not readied ("Must be readied"), TIMASALIN's Youth
            (94 to 89), the combat-only Magic Missiles (Yes: its last charge gone), Fireball (No keeps two charges, Yes
            leaves one), the Javelin (Yes: gone), CINDER's Invisibility and Protection from dragon breath, and the last
            Fireball charge. Each Use is said ("uses an item") and waited for.
  mighty    ROLAND of base strength 21 uses Giant Strength, against DQK.EXE with the value it never sets made 121.
  scroll    (part 50a) a fixture (scroll_fixture): TIMASALIN's scrolls and ROARK (thief 11, SCROLL_ITEMS): Use lists the
            spells on a scroll (Cast, Exit) and the picker casts (Dispel Magic, the byte cleared); an unread mage's scroll
            says nothing; a cleric's read scroll casts Restoration; Globe is cast with no picker; ROARK's thief lists
            Slow, which is combat-only: d100 of 62 reads and No keeps it. The items are compared at every step.

Not compared: the texts of the timed messages (gone at the step's end). Rest is compared at its end in
`memorize` only; dqk_rest.py's flows compare the rest itself.
Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import dataclasses
import pathlib
import shutil
import subprocess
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
import dqk_treasure  # noqa: E402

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
    tick: bool = False   # a key that lands in a rest at a tick that may differ: the clock, the rest time line
                         # and the variables the clock changes are not compared (dqk_rest's tick)


@dataclasses.dataclass(frozen=True)
class Flow:
    name: str
    steps: tuple
    fixture: object = None   # a dict of dqk_modify changes (None: saved game A)
    rewrites: object = None  # a dict of dqk_modify rewrites (the members' effect nodes)
    camp: bool = True       # Encamp (E) first; False: the adventure's command bar (command)
    seed: object = None     # eclplay's --seed for the port (None: its default)
    make: object = None      # a function returning the saved game's bytes (sweep_fixture, part 46b's
                             # fixtures), or None
    exe: object = None       # a function returning DQK.EXE's bytes in place of the user's (mighty_exe), or None
    items: bool = False      # the items are compared at each step (eclplay --items; the box's record +8 chain)


# part 46c (cast, heal, command): the fixtures and the steps. The cast fixture: TIMASALIN's memorised spells (0xce on, the
# ids Bless 1, Cure Light Wounds 3 twice, Detect Magic 5, Burning Hands 9, Enlarge 0xc, Shocking Grasp 0x14, Cure Disease
# 0x27) and 30 hit points; ROLAND at 100. The heal fixture: two Heals (0x24) and CINDER's first node a disease (0xb9).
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
    Step("Cast again: the picker on ROLAND (the last pick)", "c", "say"),
    Step("c at the picker: no answer of it", "c", "say"),
    Step("Down twice: CINDER", "\\v\\v"),
    Step("Select: Heal on CINDER: cured, the disease's death; no spells left, the Magic menu", "s", "say"),
    Step("the camp's menu after Escape", "\\e", "say"),
    Step("the 3D view after Escape", "\\e"),
)

COMMAND_STEPS = (
    Step("the adventure's command bar (no Encamp): TIMASALIN selected by End", "\\#4f", picture=False),
    Step("Cast: TIMASALIN's list from the first row", "c", picture=False),
    Step("Bless cast on the party: the list again", "c", "say", picture=False),
    Step("Escape from the list: the 3D view and the command bar", "\\e"),
)

# part 46c's review (sweep): (the spell, what is cast, the keys: a string after Cast in one step, at the picker in a second
# step, or a tuple of keys for a step each). The order is the list's: by level, then as memorised.
PICK, MENU = "pick", "menu"
SWEEP_CASTS = (
    (0x03, "Cure Light Wounds on ROLAND, dead", PICK, "\\^s"),
    (0x03, "Cure Light Wounds on ROARK, stoned", PICK, "\\^\\^s"),
    (0x0C, "Enlarge on WALKER", PICK, "\\vs"),
    (0x0C, "Enlarge on WALKER again", PICK, "s"),
    (0x0D, "Reduce on WALKER", PICK, "s"),
    (0x50, "Invisibility to Animals, a touch, on WALKER", PICK, "s"),
    (0x50, "Invisibility to Animals, a touch, on WALKER again", PICK, "s"),
    (0x1C, "Spiritual Hammer", None, ""),
    (0x1E, "Invisibility on TIMASALIN", PICK, "\\v\\vs"),
    (0x20, "Mirror Image, TIMASALIN revealed", None, ""),
    (0x27, "Cure Disease on CINDER", PICK, "\\vs"),
    (0x25, "Cure Blindness on BALTHIR", PICK, "\\vs"),
)
SWEEP2_CASTS = (
    (0x2B, "Remove Curse on WALKER: the item", PICK, "\\v\\v\\v\\vs"),
    (0x2B, "Remove Curse on WALKER: nothing", PICK, "s"),
    (0x30, "Haste: CINDER's slow cured, the others older", None, ""),
    (0x30, "Haste again", None, ""),
    (0x29, "Dispel Magic on WALKER", PICK, "s"),
    (0x55, "Fire Shield left by Escape", MENU, ("\\e", "n", "\\e", "y")),
    (0x55, "Fire Shield, cold", MENU, ("c",)),
    (0x71, "Stone to Flesh on ROARK", PICK, "\\^s"),
    (0x7A, "Mind Blank on ROARK", PICK, "s"),
)


def sweep_fixture(casts):
    """Saved game A with the casts' spells memorised, and the members' states and effect nodes set (each node appended to
    the member's own chain, so the file grows: 9 bytes, the next pointer nil only in the last)."""
    slow, disease = (0x2A, 30, 5, 0), (0x22, 500, 8, 1)
    nodes = {2: [disease, slow], 3: [(0x21, 500, 8, 1)]}
    memorised = {0xCE + n: cast[0] for n, cast in enumerate(casts)}
    data = bytearray(dqk_modify.modified(changes={
        0: {0x64: 6, 0x18B: 0, 0x198: 0}, 1: {**memorised, 0xA9: 10, 0x198: 20},
        4: {0x64: 7, 0x18B: 0}, 2: {0x198: 40}, 3: {0x198: 20}}))
    data[0x12 - 1] = 0                                              # variable 0x12, the messages' speed
    walker = dqk_modify.record_at(data, 5) + 0x19E
    data[walker + 10] = data[walker + 12] = 1                       # item 0: readied, cursed
    for member in sorted(nodes, reverse=True):
        at, end = (dqk_modify.record_at(data, m) for m in (member, member + 1))
        first = at + 0x19E + 17 * data[at + 8]
        chain = [bytes(data[i:i + 5]) for i in range(first, end, 9)]
        chain += [bytes([id_]) + minutes.to_bytes(2, "little") + bytes([value, flag])
                  for id_, minutes, value, flag in nodes[member]]
        data[first:end] = b"".join(node + (b"\1\0\1\0" if k + 1 < len(chain) else bytes(4))
                                   for k, node in enumerate(chain))
        data[at + 4:at + 8] = b"\1\0\1\0"
    return bytes(data)


def sweep_steps(casts):
    steps = [Step("the Magic menu", "m"), Step("TIMASALIN selected in the Magic menu", "\\v"),
             Step("Cast: the list", "c", picture=False)]
    for n, (_, what, kind, keys) in enumerate(casts):
        empty = n == len(casts) - 1                           # no list after it: the Magic menu, its picture
        if kind == PICK:
            steps += [Step(f"{what}: the picker", "c", "say"), Step(what, keys, "say", picture=empty)]
        elif kind == MENU:
            steps.append(Step(f"{what}: Flame type", "c", "say", picture=False))
            steps += [Step(f"{what}: {key}", key, "say", picture=False) for key in keys]
        else:
            steps.append(Step(what, "c" + keys, "say", picture=False))
    return (*steps, Step("the camp's menu", "\\e", "say"))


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

# part 46b: the scribe fixture. The scroll's 17 bytes in the file, from +0x28: type 0x27, the use count (+0x29), 0x27,
# 0x89, the word 1 at +0x2c, 0xb8 0x0b, 1 at +0x30, flags (+0x33: 0x20 for order 1), the spells (+0x36 to +0x38).
SCRIBE_MEMO = (0x01, 0x03, 0x09, 0x12, 0x16)


def scroll_bytes(count, spells, flag=0x20):
    return bytes([0x27, count, 0x27, 0x89, 1, 0, 0xB8, 0x0B, 1, 0, 0, flag, 0, 0]
                 + list(spells) + [0] * (3 - len(spells)))


def scroll_item(data, member, item, scroll):
    """The member's item INDEX replaced by a scroll (scroll_bytes' 17 bytes)."""
    d = bytearray(data)
    at = dqk_modify.record_at(d, member)
    if d[at + 8] <= item:
        raise cokbox.BoxError(f"member {member} has {d[at + 8]} items, not {item + 1}")
    a = at + 0x19E + 17 * item
    d[a:a + 17] = scroll
    return bytes(d)


def scroll_add(data, member, scroll):
    """A scroll as the member's next item: 17 bytes inserted after the items (the effects follow them in the
    file, as dqk_modify.record_at reads them), the item count at +8 raised by one."""
    d = bytearray(data)
    at = dqk_modify.record_at(d, member)
    n = d[at + 8] | d[at + 9] << 8
    d[at + 0x19E + 17 * n:at + 0x19E + 17 * n] = scroll
    d[at + 8:at + 10] = (n + 1).to_bytes(2, "little")
    return bytes(d)


def effects_set(data, member, ids):
    """The member's effect chain replaced by one of IDS, in order (each: no minutes, value 0xff, flag 0): 9 bytes
    each after the items, the next pointer (+5, and the record's +4 to the first) nil only in the last."""
    d = bytearray(data)
    at = dqk_modify.record_at(d, member)
    end = dqk_modify.record_at(d, member + 1)
    start = at + 0x19E + 17 * (d[at + 8] | d[at + 9] << 8)
    nodes = b"".join(bytes([id_, 0, 0, 0xFF, 0]) + (bytes(4) if k == len(ids) - 1 else b"\1\0\0\x50")
                     for k, id_ in enumerate(ids))
    d[start:end] = nodes
    d[at + 4:at + 8] = b"\1\0\0\x50" if ids else bytes(4)
    return bytes(d)


def scribe_fixture():
    """TIMASALIN (order 1, mage 8: spells a day to level 4) does not know Shield (0x13, bit 2 of +0x159) or
    Invisibility (0x1e). BALTHIR (ranger 10, so the mage's spells are usable) is made of order 3."""
    first = dqk_modify.modified()
    known = first[dqk_modify.record_at(first, 1) + 0x159]
    data = dqk_modify.modified(changes={1: {**{0xCE + i: b for i, b in enumerate(SCRIBE_MEMO)}, 0x198: 30,
                                            0x159: known & ~4}, 3: {0x19D: 3}})
    data = scroll_item(data, 1, 4, scroll_bytes(0x64, (0x13,)))          # used up by its one spell: removed
    for scroll in (scroll_bytes(0x66, (0x0B, 0x1E, 0x5C)),               # known; to mark; level 5: none a day
                   scroll_bytes(0x64, (0x12,)),                          # a level below the row before
                   scroll_bytes(0x64, (0x1F,), 0x10),                    # order 2's: not listed
                   scroll_bytes(0x64, (0x23,), 0x21),                    # not read (bit 0): not listed
                   b"\x28" + scroll_bytes(0x64, (0x01,))[1:]):           # a cleric's: not listed
        data = scroll_add(data, 1, scroll)
    data = scroll_add(data, 2, scroll_bytes(0x64, (0x1D,), 0x20))        # CINDER, order 2: order 1's, not listed
    data = scroll_add(data, 2, scroll_bytes(0x64, (0x21,), 0x10))        # and order 2's
    return scroll_add(data, 3, scroll_bytes(0x64, (0x1E,), 0x30))        # order 3: neither bit counts


# Every id 7070:12b6 names, in its order; ids it leaves out though the table DS:6524 has a name for them; and
# the four it counts with an empty name.
DISPLAY_SHOWN = (0x01, 0x02, 0x04, 0x05, 0x06, 0x08, 0x09, 0x0A, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x13, 0x14, 0x15,
                 0x17, 0x18, 0x19, 0x1C, 0x1D, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x29, 0x2A, 0x2D, 0x2E,
                 0x31, 0x32, 0x36, 0x37, 0x38, 0x39, 0x3D, 0x3F, 0x44, 0x45, 0x47, 0x4A, 0x4E, 0x59, 0x5C, 0x5D,
                 0x62, 0x73, 0x77, 0x79, 0x7A, 0x7B, 0xAC)
DISPLAY_LEFT_OUT = (0x03, 0x07, 0x0B, 0x12, 0x1B, 0x1E, 0x1F, 0x34, 0x35, 0x49, 0x4C, 0x4D, 0x6A, 0x6B, 0x6F, 0x71,
                    0x82)
DISPLAY_NAMELESS = (0x20, 0x3E, 0x4B, 0x7E)


def display_fixture():
    data = dqk_modify.modified()
    data = effects_set(data, 0, DISPLAY_NAMELESS)
    data = effects_set(data, 1, DISPLAY_SHOWN)            # more than the 18 rows shown
    data = effects_set(data, 2, DISPLAY_LEFT_OUT)         # "<No Spell Effects>"
    return effects_set(data, 3, (0x5F, 0x01, 0x20, 0x37))


SCRIBE_STEPS = (
    Step("the Magic menu", "m"),
    Step("TIMASALIN selected in Magic", "\\v"),
    Step("Scribe: the list on Scrolls, Shield first", "s", picture=False),
    Step("Shield marked: the first scroll's one spell", "s", picture=False),
    Step("Detect Magic: already known", "\\vs", "say", picture=False),
    Step("Invisibility marked", "\\vs", picture=False),
    Step("Invisibility again: already scribing", "s", "say", picture=False),
    Step("Cone of Cold: no spells a day of its level", "\\vs", "say", picture=False),
    Step("Read Magic, under a second 1st Level heading: already known", "\\vs", "say", picture=False),
    Step("scribe these spells? after Escape", "\\e", picture=False),
    Step("the Magic menu after Exit: the marks cleared", "e"),
    Step("Scribe again: the list with no marks", "s", picture=False),
    Step("Shield and Invisibility marked again", "s\\v\\vs", picture=False),
    Step("the Magic menu after Escape and Keep", "\\e\\r"),
    Step("Scribe with marks made: scribe these spells? first", "s", picture=False),
    Step("the Magic menu after Keep", "\\r"),
    Step("CINDER's Scribe: order 2's scroll only", "\\vs", picture=False),
    Step("the Magic menu after Escape: nothing marked, nothing asked", "\\e"),
    Step("BALTHIR's Scribe, order 3: no copyable scrolls", "\\vs", "say"),
    Step("Rest in the Magic menu: 04:45 for the two marks", "r"),
    Step("Mins, Subtract: 04:40, 56 ticks", "ms"),
    # Shield at tick 51 uses its scroll up, which ends that tick's walk: Invisibility comes at 52 (45b), not at
    # 57, past the rest's end.
    Step("the rest: both learned, the first scroll gone", "r", "rest"),
)

DISPLAY_STEPS = (
    Step("the Magic menu (ROLAND)", "m"),
    Step("Display: ROLAND's four nameless effects, TIMASALIN's first ones", "d", picture=False),
    Step("Down twice: a nameless row is the current one, blank", "\\v\\v", picture=False),
    Step("PgDn: the bottom row shown", "\\#51", picture=False),
    Step("PgDn: a page down", "\\#51", picture=False),
    Step("PgDn: another", "\\#51", picture=False),
    Step("PgDn: another, to CINDER's <No Spell Effects>", "\\#51", picture=False),
    Step("Up past the start: the last row", "\\#49" * 8 + "\\^", picture=False),
    Step("the Magic menu after Escape", "\\e"),
    Step("Display again", "d", picture=False),
    Step("the Magic menu after Return", "\\r"),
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

# part 50a (use, scroll): the items of the two flows, as probes' mk50.py put them (the scoping's bytes). An item is
# ITEM.DAT's entry (1-based) with +0x32 (byte 10) 1 unless the entry's changes say otherwise; the changes are at offsets
# within the 17 bytes from +0x28 (11 is +0x33, 13 the count +0x35, 14 to 16 the charges and spells). A member's slots
# are replaced in order (the base holds enough items: member 0 four, 1 five, 2 five, 4 three).
USE_CHANGES = {0: {0x198: 100}, 1: {0x198: 40}, 2: {0x198: 30}}
USE_ITEMS = {0: {0: (243, {}), 1: (247, {13: 2}), 2: (245, {}), 3: (204, {10: 0})},
             1: {0: (248, {}), 1: (241, {14: 1}), 2: (239, {14: 2}), 3: (206, {}), 4: (244, {})},
             2: {0: (246, {}), 1: (249, {}), 2: (239, {14: 1})}}
SCROLL_CHANGES = {4: {0xAB: 11}}
SCROLL_ITEMS = {1: {0: (253, {11: 0x20}), 1: (253, {11: 0x21}), 2: (250, {11: 1}), 3: (253, {11: 0x20, 14: 0, 16: 0})},
                4: {0: (251, {11: 0x10}), 1: (251, {11: 0x10, 10: 0})}}


def put_items(data, items):
    """The members' item slots (items: member -> slot -> (ITEM.DAT entry, {offset: byte})) replaced by the entries."""
    dat = (dqk_lib.ASSETS / "DISK1" / "ITEM.DAT").read_bytes()
    d = bytearray(data)
    for m, slots in items.items():
        a = dqk_modify.record_at(d, m) + 0x19E
        for k, (entry, more) in slots.items():
            e = bytearray(dat[(entry - 1) * 17:entry * 17])
            e[10] = 1
            for o, v in more.items():
                e[o] = v
            d[a + 17 * k:a + 17 * (k + 1)] = e
    return bytes(d)


def use_fixture():
    return put_items(dqk_modify.modified(changes=USE_CHANGES), USE_ITEMS)


def mighty_fixture():
    return put_items(dqk_modify.modified(changes={0: {0x78: 21, 0x79: 21}}), {0: {0: (247, {13: 2})}})


def mighty_exe():
    """DQK.EXE's bytes with Giant Strength's value (7fd8:1c9a's [bp-1], unset where the strength is not raised: 0x3a read, a byte
    of the data segment's address) 121 from the start: sub sp,2 becomes push 7979h."""
    exe = bytearray((dqk_lib.ASSETS / "DQK.EXE").read_bytes())
    code = bytes.fromhex("558bec83ec02168d46ff50b00050b01550ff36e5c5")
    if exe.count(code) != 1:
        raise cokbox.BoxError("7fd8:1c9a is not where it was expected in DQK.EXE")
    at = exe.find(code) + 3
    exe[at:at + 3] = b"\x68\x79\x79"
    return bytes(exe)


def scroll_fixture():
    return put_items(dqk_modify.modified(changes=SCROLL_CHANGES), SCROLL_ITEMS)


# after the port, mighty: Giant Strength on a base strength of 21: nothing is said, the strength stays 21, 0x71 is added
MIGHTY_STEPS = (
    Step("ROLAND's Items: Giant Strength at a base of 21, one left", "viu", "say", picture=False),
    Step("the camp's menu", "\\e\\e"),
)

# part 50a, use: the Items menu of each member in turn (v, i), Use (u) on the first item and the next; a Use says its
# text, so each step with a u, c, s or y waits for the say.
USE_STEPS = (
    Step("ROLAND's Items: Speed by Use, movement 12 to 24", "viu", "say", picture=False),
    Step("Giant Strength of count 2: strength 21, one left", "u", "say", picture=False),
    Step("Giant Strength again: the item gone", "u", "say", picture=False),
    Step("Extra Healing: 100 to 106, charges 3 to 2", "u", "say", picture=False),
    Step("the Girdle, not readied: Must be readied", "\\v\\v\\vu", "say", picture=False),
    Step("TIMASALIN's Items: the Elixir of Youth, 94 to 89", "\\e\\e\\vviu", "say", picture=False),
    Step("Magic Missiles, combat-only, Yes: its last charge gone", "uy", "say", picture=False),
    Step("Fireball, combat-only, No keeps its two charges", "un", "say", picture=False),
    Step("Fireball, Yes leaves one charge", "uy", "say", picture=False),
    Step("the Javelin, Yes: gone, the hand empty", "\\vuy", "say", picture=False),
    Step("CINDER's Items: Invisibility", "\\e\\e\\vviu", "say", picture=False),
    Step("Protection from dragon breath", "u", "say", picture=False),
    Step("the last Fireball charge, then the camp's menu", "uy\\e\\e", "say"),
)

# part 50a, scroll: the scrolls' list (Use, then Cast, then the picker's Select where the spell wants one).
SCROLL_STEPS = (
    Step("TIMASALIN's scroll: Dispel Magic on the picker, the byte cleared", "\\vviucs", "say", picture=False),
    Step("the unread mage's scroll: nothing", "\\vu", "say", picture=False),
    Step("the cleric's read scroll: Restoration", "\\vucs", "say", picture=False),
    Step("Globe: cast with no picker", "\\vuc", "say", picture=False),
    Step("ROARK, thief 11: the list, left", "\\e\\e\\v\\v\\vviu\\e", "say", picture=False),
    Step("d100 of 62 reads Slow, combat-only: No keeps it, then the camp's menu", "ucn\\e\\e", "say"),
)

# part 50b, powers: the items put on and taken off at the camp's Items menu (v, i, r: Rdy). TIMASALIN's spells (the level-5
# spells a day: 4 at level 12, 8 readied and 4 again), ROLAND's Girdle (strength 23), ROARK's Gauntlets (18/99 to 18/100), and
# BALTHIR's cursed Eyes (the gaze stones the holder on readying; a second Rdy: "It's Cursed!"). The member is the party's cursor
# (\v: the next member, \^: the one before). The RandSeed is fa80e98d at the camp's menu.
POWER_CHANGES = {1: {0xAA: 12, 0xCE: 0x5B, 0xCF: 0x5C, 0xD0: 0xDD, 0xD1: 0x5E, 0xD2: 0x76, 0xD3: 0x77, 0xD4: 0x2E}}
POWER_ITEMS = {0: {0: (204, {10: 0})}, 1: {0: (236, {10: 0})}, 3: {0: (219, {10: 0})}, 4: {0: (202, {10: 0})}}
POWER_SEED = 0xFA80E98D


def power_fixture():
    return put_items(dqk_modify.modified(changes=POWER_CHANGES), POWER_ITEMS)


POWER_STEPS = (
    Step("ROLAND's Girdle: strength 23 and the weapon's bonuses, back, on again", "virrr\\e\\e", "menu"),
    Step("TIMASALIN's ring readied: +0x17d 8 at the menu", "\\vvir\\e\\e", "menu"),
    Step("TIMASALIN's ring off, then on again: +0x17d 8 at the menu", "\\vvirr\\e\\e", "menu"),
    Step("ROARK's Gauntlets: 18/99 to 18/100, back", "\\v\\v\\vvirr\\e\\e", "menu"),
    Step("BALTHIR's Eyes: stone (status 7), 0 hit points, no Use on the bar", "\\^vir", "say", picture=False),
    Step("the cursed Eyes: It's Cursed!, still readied", "r\\e\\e", "say"),
)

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
    "sweep": Flow("sweep", sweep_steps(SWEEP_CASTS), make=lambda: sweep_fixture(SWEEP_CASTS)),
    "sweep2": Flow("sweep2", sweep_steps(SWEEP2_CASTS), make=lambda: sweep_fixture(SWEEP2_CASTS)),
    # part 46b (dqk-46b-scribe): Scribe and Display; the items are compared at each step of scribe
    "scribe": Flow("scribe", SCRIBE_STEPS, make=scribe_fixture, items=True),
    "display": Flow("display", DISPLAY_STEPS, make=display_fixture),
    "raise": Flow("raise", RAISE_STEPS, fixture=RAISE_CHANGES, rewrites=RAISE_REWRITES, seed=3),
    "restore": Flow("restore", RESTORE_STEPS, fixture=RESTORE_CHANGES),
    # part 50a (dqk-50a-use): Use an item and a scroll's list; the items are compared at each step
    "use": Flow("use", USE_STEPS, make=use_fixture, items=True),
    "mighty": Flow("mighty", MIGHTY_STEPS, make=mighty_fixture, exe=mighty_exe, items=True),
    "scroll": Flow("scroll", SCROLL_STEPS, make=scroll_fixture, items=True),
    # part 50b (dqk-50b-powers): the items' powers on and off; the items are compared at each step
    "powers": Flow("powers", POWER_STEPS, make=power_fixture, items=True, seed=POWER_SEED),
}


def fixture_bytes(flow):
    if flow.make:
        return flow.make()
    return dqk_modify.modified(rewrites=flow.rewrites, changes=flow.fixture)


def port_run(work, name, keys, fixture=None, seed=None):
    """dqk_rest.port_run with --items too: the port's items (the pool's, then each record's: a line "pool" and a
    line "i" then its items' hex, the 17 bytes from +0x28), as parse_items reads them."""
    saves = work / f"saves-{name}"
    if saves.exists():
        shutil.rmtree(saves)
    shutil.copytree(dqk_lib.ASSETS / "SAVE", saves)
    if fixture is not None:
        (saves / "SAVGAMA.QSV").write_bytes(fixture)
    shots = work / f"shots-{name}"
    if shots.exists():
        shutil.rmtree(shots)
    paths = {k: work / f"{k}-{name}.{ext}" for k, ext in
             (("vars", "bin"), ("state", "txt"), ("records", "bin"), ("effects", "txt"), ("items", "txt"))}
    args = [str(cokbox.ECLPLAY), "--game", "dark-queen", "--mouse", "--start-menu", "--saves", str(saves),
            "--shots", str(shots), "--keys", keys, "--vars", str(paths["vars"]),
            "--state", str(paths["state"]), "--records", str(paths["records"]),
            "--effects", str(paths["effects"]), "--items", str(paths["items"])]
    if seed is not None:
        args += ["--seed", str(seed)]
    result = subprocess.run([*args, str(dqk_lib.ASSETS)], capture_output=True, text=True,
                            cwd=dqk_rest.ROOT, timeout=300)
    log = result.stdout + result.stderr
    (work / f"port-{name}.txt").write_text(log)
    files = sorted(shots.glob("*.bmp"), key=lambda p: int(p.stem))
    if not files:
        raise cokbox.BoxError(f"eclplay wrote no screen for {name}: {log[-300:]}")
    shot = cokbox.RGBScreen.load(files[-1])
    state = dict(line.split(maxsplit=1) for line in paths["state"].read_text().splitlines()
                 if line.split(maxsplit=1)[0] in ("mode", "seed"))
    raw = paths["records"].read_bytes()
    members = (len(raw) - 3) // dqk_rest.RECORD
    records = [raw[i * dqk_rest.RECORD:(i + 1) * dqk_rest.RECORD] for i in range(members)]
    items = parse_items(paths["items"].read_text()) if paths["items"].exists() else None
    return dqk_rest.Port(shot, log, paths["vars"].read_bytes(), int(state["mode"]),
                         int(state["seed"], 16), records, paths["effects"]), items


def parse_items(text):
    """The port's party items: per record (its index first), the list of hex strings of its items."""
    out = []
    for line in text.splitlines():
        parts = line.split()
        if parts and parts[0].isdigit():
            out.append(parts[1:])
    return out


def items_agree(verdict, flow, label, box, port_items):
    original = dqk_treasure.member_items(box)
    verdict.value(f"{flow}: the items at {label} (the 17 bytes from +0x28, members in order)",
                  original, port_items)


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
    fixture = fixture_bytes(flow) if flow.fixture or flow.rewrites or flow.make else None
    # The keys before the flow's steps: Encamp (E), or nothing for the command bar (no Encamp).
    prefix = dqk_camp.START + ("E" if flow.camp else "")
    ported = [port_run(work, f"{flow.name}-0", prefix, fixture, seed=flow.seed)]
    typed = ""
    for n, step in enumerate(flow.steps, 1):
        typed += step.keys
        ported.append(port_run(work, f"{flow.name}-{n}", prefix + typed, fixture, seed=flow.seed))
    for port, _ in ported:
        if "not yet ported" in port.log:
            verdict.check(False, f"{flow.name}: the port runs its keys (no stop)",
                          port.log.strip().splitlines()[-1])
    files = {"SAVE/SAVGAMA.QSV": fixture} if fixture is not None else {}
    if flow.exe:
        files["DQK.EXE"] = flow.exe()
    box_dir = work / f"box-{flow.name}"
    # The timeout is DOSBox-X's -time-limit, in the game's seconds: a turbo box runs about seven a second, so sweep's two
    # minutes came to its end at 900.
    with cokbox.Box(workdir=box_dir, game="dark-queen", verbose=verbose, timeout=1800,
                    files=files or None) as box:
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
        box.set_seed(ported[0][0].seed)
        if flow.camp:
            box.keys("e")
        shot = dqk_camp.wait_key(box)
        label = "the camp's menu" if flow.camp else "the command bar"
        dqk_rest.compare(verdict, flow.name, box, label, shot, ported[0][0],
                         dqk_rest.masks_for(box, False), False, work)
        if flow.items:
            items_agree(verdict, flow.name, label, box, ported[0][1])
        for n, step in enumerate(flow.steps, 1):
            dqk_rest.type_step(box, step)
            shot = settle(box, step.wait)
            masks = dqk_rest.masks_for(box, step.tick) if step.picture else [POINTER]
            dqk_rest.compare(verdict, flow.name, box, step.label, shot, ported[n][0], masks, step.tick,
                             work)
            if flow.items:
                items_agree(verdict, flow.name, step.label, box, ported[n][1])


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
