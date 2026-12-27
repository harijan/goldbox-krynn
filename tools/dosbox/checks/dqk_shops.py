#!/usr/bin/env python3
"""The Dark Queen of Krynn's temple in the original and in eclplay (DARK-QUEEN.md's step 4,
part 42: dqk-temple; part 51b: the cures; docs/checks.md, "Checks against the original": dqk_shops).
Flows (--flows, default all):

A test block (tools/dqkecl.py) replaces block 1 of a copy of DISK3\\ECL.GLB, and the original
runs it from a saved game (dqk_fight's enter: plta, Begin Adventuring, the copy protection
answered), with the seed set after the block's entry PRESS KEY:

    PRESS KEY; LOAD FILES 2 1 (the jumper's, as dqk_ecl_text.start: the 3D view's files and
    the wall set DS:ca03); SAVE 1 -> var 0x14 (the temple: 5f07:0861); COMBAT; EXIT

COMBAT with no monsters opens the temple (7825:0af6): "Heal View Repair Exit". Each flow then
types its keys, one step at a time for the original and in full for eclplay's run that ends at
each step (--load of a copy of the saved game, --play, the same keys typed). Each step is compared:
the screen in RGB, the block's 1 KB of variables (DS:b20f, 1 to 0x400), the party's records (pointers
masked), RandSeed, and the selected member's name; at the last step the effect chains too.

- `temple` (saved game A as it is): the temple's menu; View (v: the sheet, then its menu) and the
  sheet's Escape back; Heal (h, 7825:0615): its list of cures (Down 9 times to Stone to Flesh,
  Enter: "is not stoned. cast cure anyway?", n for No, which changes nothing), then Escape back to
  the temple's menu; and Exit (e): the block's EXIT returns to the adventure.
- `wounded` (saved game A with Roland's hit points at 100 of 134, +0x198): Heal's list on the
  wounded member (the hit points' colour, 7825:0615's attribute), then Escape and Exit.
- `stoned` (saved game A with Roland stoned, status +0x64 7): Heal, Stone to Flesh by keys (Down
  9 times, Enter: no question, the member cured: status 0, active, 1 hit point), the list again,
  Escape and Exit.
- `cures`, `cures2`, `cures3` (the temple's ten cures, part 51b: queen_temple.c), `repair` and
  `repair2` (the temple's Repair, 7825:08fa; `repair2` its order: the dead, the gone and the stoned
  with the poison, and an animated member, whom Raise Dead then raises): each from its own saved game (CURE_FIXTURES: saved game A
  with the members' hit points, status, effects and drains set, nothing inserted into a record but
  its effect chains), with the draws of each step (its RandSeed after the step, CURE_STEPS).

The mouse's shield is masked at each step; the pointer after Exit is the view's wider arrow
(dqk_ecl_text.POINTER_WIDE).

    python3 tools/dosbox/checks/dqk_shops.py [--workdir DIR] [--flows temple,wounded,stoned,...]
                                             [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import shutil
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: hlib, dqkecl
import checklib  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_ecl_text  # noqa: E402
import dqk_fight  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_modify  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402
from dqkecl import Block, imm, var  # noqa: E402

cokbox = checklib.cokbox
JUMP = dqk_ecl.JUMP
SEED = dqk_ecl.SEED
VARIABLES = dqk_ecl.VARIABLES
TEMPLE = 0x14  # the variable COMBAT reads for the temple (5f07:0861)
ROLAND = 0  # the first member of saved game A (dqk_modify.record_at)
WOUNDED = 100  # Roland's hit points in the wounded copy (his most is 134: +0x89)
STONED = 7  # the status +0x64 that 7825:0524 tests for stone
NAME = 0x68  # the record's name, 16 bytes (rules_dark_queen.c's COK_FIELD_NAME)

QUIET = 2.5  # game seconds a screen must stand: "is raised" stands for longer than settled's 0.5 before the menu is back

# The steps: (what, the keys typed at it). Each flow's steps run after the block's entry PRESS KEY.
DOWN9 = "\\v" * 9  # the list's Down nine times: Stone to Flesh (its index 9)
TEMPLE_STEPS = [("the temple's menu", ""), ("View's sheet", "v"),
                ("the temple's menu after the sheet", "\\e"),
                ("Heal's menu", "h"),
                ("Heal's question for Stone to Flesh", DOWN9 + "\\r"),
                ("Heal's menu after No", "n"),
                ("the temple's menu after Heal", "\\e"),
                ("the temple's menu after Down: the next member selected", "\\v"),
                ("the temple's menu after Up: the first member selected", "\\^"),
                ("the adventure after Exit", "e")]
WOUNDED_STEPS = [("the temple's menu", ""),
                 ("Heal's menu, Roland wounded", "h"),
                 ("the temple's menu after Heal", "\\e"),
                 ("the adventure after Exit", "e")]
STONED_STEPS = [("the temple's menu", ""),
                ("Heal's menu, Roland stoned", "h"),
                ("Heal's menu after Stone to Flesh", DOWN9 + "\\r"),
                ("the temple's menu after Heal", "\\e"),
                ("the adventure after Exit", "e")]
# The mouse pointer at the corner (the original's; eclplay has none), as dqk_fight masks it.
MASKS = [(2, 2, 16, 18, "the mouse cursor (the shield at the corner)")]

# The temple's cures (part 51b). Typed keys: D is Down, U is Up, E is Enter, ESC is Escape; a list's
# index stays where the last cure left it (7825:0615's list position). Each step is
# (what, keys, RandSeed after it as hex or None for unchanged, the selected member's index).
# Member indexes: ROLAND 0, TIMASALIN 1, CINDER 2, BALTHIR 3, ROARK 4, WALKER 5.
D, U, E, ESC = "\\v", "\\^", "\\r", "\\e"
CURE_STEPS = {
    "cures": [
        ("the temple's menu (the entry)", "", "00003039", 0),
        ("Heal's list", "h", "00003039", 0),
        ("Cure Blindness: not blind, a question", E, "64e44872", 0),
        ("No", "n", "c7d7027b", 0),
        ("Cure Disease: not diseased", D + E, "f17ddcab", 0),
        ("Cure Light Wounds: hit points 100 to 108", D + E, "7e25b3b8", 0),
        ("Cure Serious Wounds: 108 to 112", D + E, "46a1f01e", 0),
        ("Cure Critical Wounds: 112 to 134", D + E, "7dead665", 0),
        ("Heal at the most: nothing", D + E, "3039fd9a", 0),
        ("Neutralize Poison: not poisoned, a question", D + E, "f70e560a", 0),
        ("No", "n", None, 0),
        ("Neutralize Poison asked again", E, "ba29f27a", 0),
        ("Yes", "y", None, 0),
        ("Raise Dead: not dead, a question", D + E, "7c115a6e", 0),
        ("No", "n", None, 0),
        ("Raise Dead asked again", E, "8f24cca2", 0),
        ("Yes", "y", None, 0),
        ("Remove Curse: not cursed, a question", D + E, "06dbe3cc", 0),
        ("No", "n", None, 0),
        ("Remove Curse asked again", E, "17a46e86", 0),
        ("Yes", "y", None, 0),
        ("Restoration: no lost levels, a question", D + D + E, "9db6d7dd", 0),
        ("No", "n", None, 0),
        ("Restoration asked again", E, "abe68b38", 0),
        ("Yes", "y", None, 0),
        ("Escape: the temple's menu", ESC, None, 0),
        ("Exit", "e", None, 0),
    ],
    "cures2": [
        ("the temple's menu (the entry)", "", "00003039", 0),
        ("Down: TIMASALIN selected", D, None, 1),
        ("Heal's list for TIMASALIN", "h", None, 1),
        ("Cure Blindness: 0x21 gone", E, "148f3d3e", 1),
        ("Cure Disease: 0x22 and 0x2c gone", D + E, "7659370f", 1),
        ("Heal: hit points 30 to 59, 0x44 gone", D * 4 + E, "1756582c", 1),
        ("Escape: the temple's menu", ESC, None, 1),
        ("Down: CINDER selected", D, None, 2),
        ("Heal's list for CINDER", "h", None, 2),
        ("Neutralize Poison: the poison gone, 1 hit point", D * 6 + E, None, 2),
        ("Escape: the temple's menu", ESC, None, 2),
        ("Down: BALTHIR selected", D, None, 3),
        ("Heal's list for BALTHIR", "h", None, 3),
        ("Up, wrapped: Restoration, drained: nothing asked", U + E, None, 3),
        ("Escape: the temple's menu", ESC, None, 3),
        ("Down: ROARK selected", D, None, 4),
        ("Heal's list for ROARK", "h", None, 4),
        ("Raise Dead: ROARK raised", D * 7 + E, "ff55e92a", 4),
        ("Escape: the temple's menu", ESC, None, 4),
        ("Down: WALKER selected", D, None, 5),
        ("Heal's list for WALKER", "h", None, 5),
        ("Remove Curse: WALKER's 0x24 stays", D * 8 + E, None, 5),
        ("Escape: the temple's menu", ESC, None, 5),
        ("Exit", "e", None, 5),
    ],
    "cures3": [
        ("the temple's menu (the entry)", "", "00003039", 0),
        ("Heal's list", "h", None, 0),
        ("Raise Dead: ROLAND raised", D * 7 + E, "7659370f", 0),
        ("Escape: the temple's menu", ESC, None, 0),
        ("Down: TIMASALIN selected", D, None, 1),
        ("Heal's list for TIMASALIN", "h", None, 1),
        ("Raise Dead: a dead elf, cannot be raised", D * 7 + E, "7f26a01c", 1),
        ("Yes: still dead", "y", None, 1),
        ("Escape: the temple's menu", ESC, None, 1),
        ("Down: CINDER selected", D, None, 2),
        ("Down: BALTHIR selected", D, None, 3),
        ("Down: ROARK selected", D, None, 4),
        ("Heal's list for ROARK", "h", None, 4),
        ("Raise Dead: gone, beyond our help", D * 7 + E, "aa723152", 4),
        ("Yes: still gone", "y", None, 4),
        ("Escape: the temple's menu", ESC, None, 4),
        ("Down: WALKER selected", D, None, 5),
        ("Heal's list for WALKER", "h", None, 5),
        ("Up, Up: Stone to Flesh, WALKER no longer stone", U + U + E, None, 5),
        ("Escape: the temple's menu", ESC, None, 5),
        ("Repair: nothing said (hit points to the most, CINDER dying no more)", "r", None, 5),
        ("Exit", "e", None, 5),
    ],
    "repair": [
        ("the temple's menu (the entry)", "", "00003039", 0),
        ("Repair: ROLAND resurrected", "r", "6e21bac8", 0),
        ("Repair again: nothing", "r", None, 0),
        ("Exit", "e", None, 0),
    ],
    "repair2": [
        ("the temple's menu (the entry)", "", "00003039", 0),
        ("Repair: ROLAND resurrected, the poisoned ones cured whole", "r", "6e21bac8", 0),
        ("Repair again: nothing", "r", None, 0),
        ("Down: TIMASALIN selected", D, None, 1),
        ("Down: CINDER selected", D, None, 2),
        ("Down: BALTHIR selected", D, None, 3),
        ("Down: ROARK selected", D, None, 4),
        ("Heal's list for ROARK, animated", "h", None, 4),
        ("Raise Dead: ROARK raised", D * 7 + E, "423741e6", 4),
        ("Escape: the temple's menu", ESC, None, 4),
        ("Exit", "e", None, 4),
    ],
}
CURE_FIXTURE = {"cures": "temple", "cures2": "temple", "cures3": "temple2", "repair": "repair",
                "repair2": "repair2"}


def temple_block():
    """Block 1: the entry PRESS KEY, the temple's variable set, COMBAT (no monsters), EXIT."""
    b = Block()
    b.op("PRESS_KEY")
    b.op("LOAD_FILES", imm(2), imm(1))  # the jumper's (block 1, ECL 8025), as dqk_ecl_text.start
    b.op("SAVE", imm(1), var(TEMPLE))
    b.op("COMBAT")
    b.op("EXIT")
    return b


def typed_after(steps):
    """The keys typed up to each step, in full (eclplay's run that ends at the step)."""
    return ["".join(k for _, k in steps[:i + 1]) for i in range(len(steps))]


# The cure fixtures (probes/fixtures51.py's build, rebuild and chars, copied): saved game A with
# variables and members' bytes set, and each member's effect chain written from a list of
# (id, minutes, value, flag) nodes (the chain's nodes are 9 bytes, the last's next pointer nil).
POISON = [(0x37, 0, 255, 0), (0x16, 10, 255, 0), (0x0f, 10, 255, 0)]


def _x(v):
    return struct.pack("<i", v)


def _chars(data):
    """Each member's (offset, size) in the saved game: its record and its effect chain."""
    out, at = [], dqk_modify.BASE
    for _ in range(struct.unpack_from("<H", data, 0x40D)[0]):
        size = 0x19E + 17 * struct.unpack_from("<H", data, at + 8)[0]
        if data[at + 4:at + 8] != b"\0" * 4:
            e = at + size
            while True:
                size += 9
                if data[e + 5:e + 9] == b"\0" * 4:
                    break
                e += 9
        out.append((at, size))
        at += size
    return out


def _nodes(nodes):
    """A chain's bytes: each node (id, minutes, value, flag) with the next pointer, nil at the end."""
    out = b""
    for k, (i, minutes, value, flag) in enumerate(nodes):
        nxt = bytes(4) if k == len(nodes) - 1 else b"\1\0\0\x50"
        out += struct.pack("<BHBB", i, minutes, value, flag) + nxt
    return out


def cure_saved_game(fixture):
    """The saved game of a cure flow: its variables, members' bytes and effect chains (CURE_FIXTURES)."""
    variables, members, effects = CURE_FIXTURES[fixture]
    data = bytearray((dqk_lib.ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
    for a, v in variables.items():
        data[a - 1] = v
    for i, changes in members.items():
        at = _chars(bytes(data))[i][0]
        for off, v in changes.items():
            v = v if isinstance(v, bytes) else bytes([v])
            data[at + off:at + off + len(v)] = v
    for i, nodes in effects.items():
        at, size = _chars(bytes(data))[i]
        e = at + 0x19E + 17 * struct.unpack_from("<H", data, at + 8)[0]
        data[e:at + size] = _nodes(nodes)
        data[at + 4:at + 8] = b"\1\0\0\x50" if nodes else bytes(4)
    return bytes(data)


_HP = 0x198  # hit points (+0x198), most (+0x89), status (+0x64), active (+0x18b)
CURE_FIXTURES = {
    # 0 ROLAND healthy but wounded (134 most); 1 TIMASALIN blind and diseased (hp 30); 2 CINDER poisoned at 0
    # hit points, status 4; 3 BALTHIR drained (cleric 12); 4 ROARK dead (+0x64 6); 5 WALKER cursed (0x24, 0x5c)
    "temple": ({0x12: 4}, {0: {_HP: 100}, 1: {_HP: 30}, 2: {_HP: 0, 0x64: 4, 0x18b: 0},
                           3: {0x9e: 12, 0x48: _x(1000001), 0xbe: 120},
                           4: {0x64: 6, _HP: 0, 0x18b: 0}, 5: {_HP: 10}},
               {1: [(0x5f, 0, 255, 0), (0x21, 100, 255, 0), (0x44, 100, 255, 0), (0x22, 100, 255, 0),
                    (0x2c, 100, 255, 0)],
                2: [(0x5f, 0, 255, 0)] + POISON,
                5: [(0x24, 100, 255, 0), (0x5c, 0, 255, 0)]}),
    # 0 ROLAND dead; 1 TIMASALIN dead (an elf of saved game A: "cannot be raised"); 2 CINDER; 3 BALTHIR; 4 ROARK gone (+0x64 8);
    # 5 WALKER stoned (+0x64 7)
    "temple2": ({0x12: 4}, {0: {0x64: 6, _HP: 0, 0x18b: 0}, 1: {0x64: 6, _HP: 0, 0x18b: 0},
                            2: {0x64: 4, _HP: 0, 0x18b: 0}, 3: {_HP: 3},
                            4: {0x64: 8, _HP: 0, 0x18b: 0}, 5: {0x64: 7, _HP: 0, 0x18b: 0}}, {}),
    # 0 ROLAND dead (6), raised by Repair; 1 TIMASALIN blind, diseased; 2 CINDER poisoned
    "repair": ({0x12: 4}, {0: {0x64: 6, _HP: 0, 0x18b: 0},
                           1: {0x64: 6, _HP: 0, 0x18b: 0},
                           2: {_HP: 0, 0x64: 4, 0x18b: 0},
                           3: {0x9e: 12, 0x48: _x(1000001), 0xbe: 120},
                           4: {0x64: 7, _HP: 0, 0x18b: 0}, 5: {0x64: 8, _HP: 0, 0x18b: 0}},
               {1: [(0x5f, 0, 255, 0), (0x21, 100, 255, 0), (0x44, 100, 255, 0), (0x22, 100, 255, 0),
                    (0x2c, 100, 255, 0)],
                2: [(0x5f, 0, 255, 0)] + POISON}),
    # 0 ROLAND dead; 1 TIMASALIN an elf dead and poisoned; 2 CINDER dead and poisoned; 3 BALTHIR gone (8) and
    # poisoned; 4 ROARK animated (1); 5 WALKER stoned and poisoned
    "repair2": ({0x12: 4}, {0: {0x64: 6, _HP: 0, 0x18b: 0}, 1: {0x64: 6, _HP: 0, 0x18b: 0},
                            2: {0x64: 6, _HP: 0, 0x18b: 0}, 3: {0x64: 8, _HP: 0, 0x18b: 0},
                            4: {0x64: 1, _HP: 0, 0x18b: 0}, 5: {0x64: 7, _HP: 0, 0x18b: 0}},
                {i: [(0x5f, 0, 255, 0)] + POISON for i in (1, 2, 3, 5)}),
}


def flows():
    """Each flow: its steps, and the saved game's bytes (None: saved game A as it is)."""
    out = {
        # The member keys (7825:0af6 calls 5e22:067c): Down picks member 1 and Up member 0.
        "temple": dict(steps=TEMPLE_STEPS, qsv=None, selects={7: 1, 8: 0}),
        "wounded": dict(steps=WOUNDED_STEPS, qsv=dqk_modify.patched(
            {0x198: WOUNDED}, member=ROLAND)),
        "stoned": dict(steps=STONED_STEPS, qsv=dqk_modify.patched(
            {0x64: STONED}, member=ROLAND)),
    }
    for name, steps in CURE_STEPS.items():
        out[name] = dict(steps=[(what, keys) for what, keys, _, _ in steps],
                         qsv=cure_saved_game(CURE_FIXTURE[name]),
                         selects={i: member for i, (_, _, _, member) in enumerate(steps)},
                         seeds=[seed for _, _, seed, _ in steps])
    return out


def block_vars(box):
    """The block's 1 KB of variables (dqk_fight's read at DS:b20f)."""
    return dqk_fight.block_vars(box)


def selected_name(box):
    """The name of the selected record (DS:ad67, a far pointer), or b"" for none."""
    sel = box.far(box.ds * 16 + 0xAD67)
    return box.read(sel + NAME, 16) if sel is not None else b""


def entry_file(work, name, qsv):
    """The saved game (qsv, or saved game A) as dqk_fight.saved_entry makes it for --load: a
    folder of its own with real copies of the SAVE folder's other files beside it (the flow may
    save; a link would write through to the user's files), variable 0x16 at block 1."""
    folder = work / f"entry-{name}"
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    for entry in (dqk_lib.ASSETS / "SAVE").iterdir():
        if entry.name != "SAVGAMA.QSV" and entry.is_file():
            shutil.copy2(entry, folder / entry.name)
    data = bytearray(qsv if qsv is not None else
                     (dqk_lib.ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
    data[0x16 - 1] = JUMP
    (folder / "SAVGAMA.QSV").write_bytes(bytes(data))
    return folder / "SAVGAMA.QSV"


def original(work, name, steps, patched, qsv, verbose):
    """The original's state after the entry PRESS KEY's key and each later step's key: the
    screen, the variables, the party's records (raw), RandSeed, the selected record's name, whether
    the game waits for a key, and at the last step the effect chains."""
    saves = []
    if qsv is not None:
        folder = work / f"saves-{name}"
        if folder.exists():
            shutil.rmtree(folder)
        folder.mkdir(parents=True)
        (folder / "SAVGAMA.QSV").write_bytes(qsv)
        saves = [folder]
    out = []
    with cokbox.Box(workdir=work / f"box-{name}", game="dark-queen", verbose=verbose,
                    timeout=900, files=L.files(patched), saves=saves) as box:
        dqk_fight.enter(box)
        box.set_seed(SEED)
        box.keys("\\r")  # the entry PRESS KEY: SAVE, COMBAT, the temple's menu
        for i, (what, keys) in enumerate(steps):
            if i > 0:
                box.keys(keys)
            shot = box.settled(quiet=QUIET, tolerance=64)
            out.append(dict(what=what, screen=shot, vars=block_vars(box),
                            records=[raw for _, raw in L.records(box)],
                            selected=selected_name(box), waiting=box.waiting(),
                            seed=box.ds_dword(L.DS_SEED)))
        out[-1]["chains"] = L.effect_chains(box)
    return out


def port(work, name, patched, entry, typed):
    """eclplay's run of the block from the saved game's copy at ENTRY (--load, --play), the keys
    TYPED after the entry. The screen is the last of its shots (--shots: one at each key wait),
    the one where the keys ran out: a menu's, not the screen after its return (eclplay ends a
    menu by returning from it). Returns (variables, the screen's RGB or None, the party's records
    as raw bytes, the transcript, its last line); its RandSeed and effect chains are in
    work/port-NAME.state and work/port-NAME.effects (--state, --effects)."""
    records = work / f"port-{name}.records"
    shots = work / f"port-{name}-shots"
    for path in (records, shots):
        if path.is_dir():
            shutil.rmtree(path)
        elif path.exists():
            path.unlink()
    extra = ["--load", str(entry), "--play", "--records", str(records), "--shots", str(shots),
             "--state", str(work / f"port-{name}.state"),
             "--effects", str(work / f"port-{name}.effects")]
    variables, last, _ = dqk_ecl.port(work, name, patched, typed=typed, extra=extra, block=None)
    data = records.read_bytes() if records.exists() else b""
    size = L.RECORD
    ported = [data[k:k + size] for k in range(0, max(len(data) - 3, 0), size)]
    waits = sorted(shots.glob("*.bmp"), key=lambda p: int(p.stem)) if shots.is_dir() else []
    shot = cokbox.RGBScreen.load(waits[-1]) if waits else None
    transcript = (work / f"port-{name}.txt").read_text()
    return variables, shot, ported, transcript, last


def port_seed(work, name):
    """eclplay's RandSeed at its stop (--state's seed line), or None where it wrote none."""
    path = work / f"port-{name}.state"
    if not path.exists():
        return None
    for line in path.read_text().splitlines():
        if line.startswith("seed "):
            return int(line.split()[1], 16)
    return None


def masked(raw):
    return dqk_fight.masked(raw.hex())


def run_flow(v, work, patched, flow, spec, verbose):
    """One flow: the original's steps, then eclplay's at each, compared."""
    steps, qsv = spec["steps"], spec["qsv"]
    orig = original(work, flow, steps, patched, qsv, verbose)
    saved = qsv if qsv is not None else (dqk_lib.ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes()
    (work / f"original-{flow}").mkdir(exist_ok=True)
    for o in orig:
        o["screen"].save_png(work / f"original-{flow}" / f"{checklib.slug(o['what'])}.png")
    entry = entry_file(work, flow, qsv)
    last = len(steps) - 1
    seeds = spec.get("seeds")
    previous = None
    for i, ((what, _), typed) in enumerate(zip(steps, typed_after(steps))):
        o = orig[i]
        v.check(o["waiting"], f"the original waits for a key at {what} ({flow})")
        name = f"{flow}-{i}"
        variables, shot, ported, transcript, _ = port(work, name, patched, entry, typed)
        v.check(len(variables) == VARIABLES and "error:" not in transcript,
                f"eclplay runs the temple to {what} ({flow}) with no error",
                transcript.strip()[-200:])
        if shot is not None:
            masks = [dqk_ecl_text.POINTER_WIDE] if i == last else MASKS
            v.screen(f"the screen at {what} ({flow})", o["screen"], shot, masks=masks, work=work)
        else:
            v.check(False, f"eclplay saves the screen at {what} ({flow})")
        # The temple's variable reads 1 while its menu waits (cleared after the call returns);
        # eclplay's run ends by the menu's return, so it is not compared there (before Exit).
        ignore = {TEMPLE - 1} if i < last else set()
        differing = [a + 1 for a in range(VARIABLES)
                     if a not in ignore and o["vars"][a] != variables[a]]
        v.check(not differing, f"the variables at {what} agree (1 KB, {flow})",
                ", ".join(f"{a:x}: original {o['vars'][a - 1]:02x}, port {variables[a - 1]:02x}"
                          for a in differing[:8]))
        want = [masked(raw) for raw in o["records"]]
        have = [masked(raw) for raw in ported]
        v.check(len(want) == len(have) and want == have,
                f"the party's records at {what} agree (pointers masked, {flow})",
                f"{len(have)} records, the original {len(want)}")
        if seeds is not None:
            expect = previous if seeds[i] is None else int(seeds[i], 16)
            v.check(o["seed"] == expect, f"RandSeed at {what} is the original's ({flow})",
                    f"original {o['seed']:08x}, the table {expect:08x}")
            got = port_seed(work, name)
            v.check(got == o["seed"], f"eclplay's RandSeed at {what} agrees ({flow})",
                    f"eclplay {'none' if got is None else f'{got:08x}'}, the original {o['seed']:08x}")
            previous = o["seed"]
        if i in spec.get("selects", {}):
            member = spec["selects"][i]
            want_name = saved[dqk_modify.record_at(saved, member) + NAME:][:16]
            v.check(o["selected"] == want_name, f"the selected record at {what} is member "
                    f"{member} by name ({flow})", f"{o['selected']!r}, want {want_name!r}")
    if seeds is not None:
        dqk_fight.chains_agree(v, orig[last]["chains"], work / f"port-{flow}-{last}.effects",
                               f" at the end ({flow})")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--workdir")
    parser.add_argument("--flows", default="temple,wounded,stoned,cures,cures2,cures3,repair,repair2",
                        help="which flows: temple, wounded, stoned, cures, cures2, cures3, repair, "
                             "repair2 (comma-separated)")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_shops")
    v = checklib.Verdict()
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    patched = hlib.replace(glb, JUMP, dqkecl.assemble(temple_block()))
    known = flows()
    for flow in opts.flows.split(","):
        if flow not in known:
            parser.error(f"flow {flow}: one of {', '.join(known)}")
        run_flow(v, work, patched, flow, known[flow], opts.verbose)
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
