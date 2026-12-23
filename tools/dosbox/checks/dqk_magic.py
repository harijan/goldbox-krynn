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
    make: object = None      # a function returning the saved game's bytes (sweep_fixture), or None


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
}


def fixture_bytes(flow):
    if flow.make:
        return flow.make()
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
    fixture = fixture_bytes(flow) if flow.fixture or flow.rewrites or flow.make else None
    # The keys before the flow's steps: Encamp (E), or nothing for the command bar (no Encamp).
    prefix = dqk_camp.START + ("E" if flow.camp else "")
    ported = [dqk_rest.port_run(work, f"{flow.name}-0", prefix, fixture)]
    typed = ""
    for n, step in enumerate(flow.steps, 1):
        typed += step.keys
        ported.append(dqk_rest.port_run(work, f"{flow.name}-{n}", prefix + typed, fixture))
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
