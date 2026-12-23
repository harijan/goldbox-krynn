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

Not compared: Cast (its stop; part 46c); the texts of the timed messages (gone at the step's end). Rest is compared at its end in `memorize` only; dqk_rest.py's flows
compare the rest itself.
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
    make: object = None      # a function returning the saved game's bytes (part 46b's fixtures), or None
    items: bool = False      # the items are compared at each step (eclplay --items; the box's record +8 chain)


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

FLOWS = {
    "memorize": Flow("memorize", MEMORIZE_STEPS),
    "view": Flow("view", VIEW_STEPS, fixture={0: {MEMO_BYTES: 0x81},
                                              1: {MEMO_BYTES + i: b
                                                  for i, b in enumerate(MEMO_LONG)}}),
    "refuse": Flow("refuse", REFUSE_STEPS, fixture={1: {MEMO_CLERIC_LEVEL_1: 1, MEMO_BYTES: 0x0F,
                                                     MEMO_BYTES + 1: 0x2F},
                                                    2: {MEMO_INACTIVE: 0}}),
    # part 46b (dqk-46b-scribe): Scribe and Display; the items are compared at each step of scribe
    "scribe": Flow("scribe", SCRIBE_STEPS, make=scribe_fixture, items=True),
    "display": Flow("display", DISPLAY_STEPS, make=display_fixture),
}


def fixture_bytes(changes):
    return dqk_modify.modified(changes=changes)


def port_run(work, name, keys, fixture=None):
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
    fixture = flow.make() if flow.make else (fixture_bytes(flow.fixture) if flow.fixture else None)
    ported = [port_run(work, f"{flow.name}-0", dqk_camp.START + "E", fixture)]
    typed = ""
    for n, step in enumerate(flow.steps, 1):
        typed += step.keys
        ported.append(port_run(work, f"{flow.name}-{n}", dqk_camp.START + "E" + typed, fixture))
    for port, _ in ported:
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
        box.set_seed(ported[0][0].seed)
        box.keys("e")
        shot = dqk_camp.wait_key(box)
        dqk_rest.compare(verdict, flow.name, box, "the camp's menu", shot, ported[0][0],
                         dqk_rest.masks_for(box, False), False, work)
        if flow.items:
            items_agree(verdict, flow.name, "the camp's menu", box, ported[0][1])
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
