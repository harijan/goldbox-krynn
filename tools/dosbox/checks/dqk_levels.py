#!/usr/bin/env python3
"""The Dark Queen of Krynn's new spell of a training and the level drain by a script, in the original and in
eclplay (DARK-QUEEN.md's step 4, part 48a: dqk-48a-levels; docs/checks.md, "Checks against the original": dqk_levels).
Eight flows (--flows, default all of them).

The learn flows (learn, grimoire, robes) play the shipped saved game A from a patched copy in both (fixtures below:
variables and characters' bytes, nothing inserted): Train Character (the camp's t, or \\v t for the next member)
asks the training's new spell from the mages' list (6be8:05fb-06a6, 849a:2080's kind 4 and mode 4): the list,
Escape and Exit asking again, Learn (l), and a list with every spell known asking nothing. Each step is typed at
the camp in the original, and eclplay's run is started at the camp (the start menu's Load, --seed) and typed to
the same point; each is compared: the screen whole, the variables, RandSeed, the mode, the party's records (pointers
masked) and the effect chains.

The drain flows (drain, drained, moons, ranger, loadchar) run a test block (tools/dqkecl.py) in place of block 1 of a copy of
DISK3\\ECL.GLB, from the saved game A, with the seed set after the block's entry PRESS KEY (the entry Return is typed
by the original, and by eclplay's --keys). The block is the shipped script's shape: WHO (the member who is bitten),
PROGRAM 3 twice (a level drain each), the words, PRESS KEY. Each step is compared as the vault's flows are: the
screen whole, the variables, the records, the pool, the items, RandSeed and the frame advance (the VAULT files
are not wanted here).

    python3 tools/dosbox/checks/dqk_levels.py [--flows learn,drain] [--workdir DIR] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2]))  # tools/: dqkecl, hlib
import checklib  # noqa: E402
import dqk_ecl  # noqa: E402
import dqk_ecl_party  # noqa: E402,F401  (registers WHO)
import dqk_ecl_text  # noqa: E402,F401  (registers PRINT RETURN)
import dqk_fight  # noqa: E402
import dqk_fight_lib as L  # noqa: E402
import dqk_lib  # noqa: E402
import dqk_rest as R  # noqa: E402
import dqk_shops  # noqa: E402
import dqk_treasure as T  # noqa: E402
import dqk_vault as V  # noqa: E402
import dqkecl  # noqa: E402
import hlib  # noqa: E402
from dqkecl import Block, imm, text, var  # noqa: E402

cokbox = checklib.cokbox
SEED = dqk_ecl.SEED
CAMP = "\\k\\eplta"  # eclplay's keys: the start menu's Load of saved game A, to the camp
MENU_DRAWS = 7       # the start menu's draws before the camp: --seed is that many back from SEED
VARIABLES = dqk_ecl.VARIABLES


def menu_seed():
    seed = SEED
    for _ in range(MENU_DRAWS):
        seed = (seed - 1) * pow(0x6D25, -1, 1 << 32) % (1 << 32)
    return seed


# The saved game's changes (fixtures48 of the probes): SAVGAMA.QSV's variables and characters' bytes, by index (the
# party: 0 ROLAND, 1 TIMASALIN, 2 CINDER, 3 BALTHIR, 4 ROARK, 5 WALKER), nothing inserted.
def _save_bytes():
    return (dqk_lib.ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes()


def characters(data):
    """(offset, size) of each character of a .QSV (see dqk_train.characters)."""
    count = data[0x40D] | data[0x40E] << 8
    at, out = 0x40F, []
    for _ in range(count):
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


def rebuild(variables, members):
    data = bytearray(_save_bytes())
    for address, value in variables.items():
        data[address - 1] = value
    chars = characters(data)
    for index, changes in members.items():
        for offset, value in changes.items():
            value = value if isinstance(value, bytes) else bytes([value])
            data[chars[index][0] + offset:chars[index][0] + offset + len(value)] = value
    return bytes(data)


def X(value):
    return struct.pack("<i", value)


def bits(ids):
    b = bytearray(16)
    for i in ids:
        b[(i - 1) // 8] |= 1 << ((i - 1) % 8)
    return bytes(b)


ALL_KNOWN = bits(range(1, 0x7F))
HALL = {0x30: 0x7F}  # the training hall: every class


def memo(ids):
    return bytes(ids) + bytes(0x89 - len(ids))


FIXTURES = {
    # learn: 1 TIMASALIN (white) mage 8 -> 9 with 400000, nothing of the list known bar some; 2 CINDER (red) mage 8 -> 9,
    # 350000; 3 BALTHIR's ranger 8 -> 9 with 225001, no mage spell known
    "mage": (HALL, {1: {0x44: X(400000)}, 2: {0x44: X(350000)},
                    3: {0xA9: 8, 0x44: X(225001), 0x157: bits([])}}),
    # bare: 1 TIMASALIN trains all three classes, nothing known; 2 CINDER every spell known
    "bare": (HALL, {1: {0x44: X(800000), 0x157: bits([])}, 2: {0x44: X(350000), 0x157: ALL_KNOWN}}),
    # black: 2 CINDER of order 3, nothing known; 1 TIMASALIN with intelligence 11 at mage 11 -> 12; 3 BALTHIR ranger 14 -> 15
    "black": (HALL, {2: {0x19D: 3, 0x44: X(400000), 0x157: bits([])},
                     1: {0xAA: 11, 0xA7: 14, 0xA5: 12, 0x7B: 11, 0x44: X(1000000), 0x157: bits([])},
                     3: {0xA9: 14, 0xA5: 12, 0x44: X(1950001), 0x157: bits([])}}),
    # drain: 1 TIMASALIN cleric 9, fighter 9, mage 8 with spells; 2 CINDER (red) mage 12, the red moon full (var 0x1fb 2);
    # 3 BALTHIR; 4 ROARK fighter 1 alone with 5 hit points; 5 WALKER 1 hit point
    "drain": ({0x12: 4, 0x1FA: 0, 0x1FB: 2}, {
        1: {0xCE: memo([3, 3, 15, 15, 47, 81, 82, 91])},
        2: {0xAA: 12, 0x44: X(950000), 0x157: ALL_KNOWN,
            0xCE: memo([3, 9, 15, 29, 30, 45, 47, 50, 83, 84, 85, 87, 92, 118, 119, 92, 110, 111, 115, 0x80 | 115])},
        4: {0xA7: 1, 0xAB: 0, 0x44: X(100), 0x198: 5, 0x89: 5, 0xC0: 5},
        5: {0x198: 1}}),
    # moon: 1 TIMASALIN of order 0 (var 0x1f9), 2 CINDER of order 7 (var 0x200), mage 12, six fifth-level spells each; 4 ROARK
    "moon": ({0x12: 4}, {
        1: {0x19D: 0, 0xAA: 12, 0x44: X(950000), 0xCE: memo([91, 92, 93, 94, 91, 92, 0x80 | 93])},
        2: {0x19D: 7, 0xAA: 12, 0x44: X(950000), 0xCE: memo([91, 92, 93, 94, 91, 92, 0x80 | 93])},
        4: {0xA7: 1, 0xAB: 0, 0x44: X(100), 0x198: 5, 0x89: 5, 0xC0: 5}}),
    # ranger: 3 BALTHIR cleric 10, ranger 11 and 5 WALKER ranger 15 alone, each with one level-1 mage's spell too many after
    # two levels (three memorised) and one to memorise
    "ranger": ({0x12: 4}, {
        3: {0xA9: 11, 0x44: X(1500000), 0xCE: memo([15, 15, 15, 3, 0x80 | 15])},
        5: {0xA5: 0, 0xAB: 0, 0xA9: 15, 0x44: X(2400000), 0xCE: memo([15, 15, 15, 0x80 | 15])}}),
    # thin: 0 ROLAND dead (status 6) already; 1 TIMASALIN order 0; 2 CINDER order 7; 3 BALTHIR drained before
    "thin": ({0x12: 4}, {0: {0x64: 6, 0x18B: 0, 0x198: 0}, 1: {0x19D: 0, 0xCE: memo([15, 47, 91])},
                         2: {0x19D: 7, 0xCE: memo([15, 47, 85])}, 3: {0x9E: 12, 0x48: X(1000001), 0xBE: 120}}),
}


def fixture(name):
    return rebuild(*FIXTURES[name])


# The learn flows: (what, the keys typed at it, RandSeed after them or None). The camp is the first step.
LEARN = {
    "learn": ("mage", [
        ("TIMASALIN: a level 9 Magic-User?", "\\vt", 0x3039),
        ("the list", "y", 0x148F3D3E),
        ("Escape", "\\e", None),
        ("asked again", "e", None),
        ("Fumble", "\\v\\v", None),
        ("Fumble learnt", "\\r", 0x5C0869B4),
        ("CINDER: a training", "\\vt", None),
        ("CINDER: the list", "y", 0xE238EB05),
        ("the row picked", "\\r", 0x6A61C4E3),
        ("BALTHIR: a training", "\\vt", None),
        ("BALTHIR: no list", "y", 0x44BAC876),
    ]),
    "grimoire": ("bare", [
        ("TIMASALIN: a training", "\\vt", 0x3039),
        ("34 rows, the scroll bar", "y", 0x148F3D3E),
        ("Feeblemind", "\\#51\\#51", None),
        ("Learn: Feeblemind", "l", 0x5C0869B4),
        ("a second training", "t", None),
        ("the name in light magenta", "y", 0xE238EB05),
        ("the last row", "\\^", None),
        ("the last row learnt", "\\r", 0x6A61C4E3),
        ("Not Enough Experience", "t", 0x00F61BD0),
        ("CINDER: all known, no list", "\\vt", None),
        ("CINDER's training", "y", 0x7659370F),
    ]),
    "robes": ("black", [
        ("TIMASALIN: a training", "\\vt", 0x3039),
        ("no level past 5", "y", 0x148F3D3E),
        ("the next page", "\\#51", None),
        ("Hold Person", "\\r", 0x148F3D3E),
        ("CINDER: a training", "\\vt", None),
        ("CINDER: order 3", "y", 0xF5C73FF7),
        ("two pages", "\\#51\\#51", None),
        ("Cone of Cold", "\\r", 0xE238EB05),
        ("BALTHIR: a training", "\\vt", None),
        ("BALTHIR: no list", "y", 0xEE4B18BA),
    ]),
}


def learn_run(v, work, name, fixture_name, steps):
    save = fixture(fixture_name)
    with cokbox.Box(workdir=work / f"box-{name}", game="dark-queen", timeout=1500,
                    files={"SAVE/SAVGAMA.QSV": save}) as box:
        dqk_ecl.wait_screen(box)
        dqk_lib.escape_title(box)
        box.write((box.ds - 0x422E + 0x261B) * 16 + 0x05BE, b"\xcb")
        dqk_lib.load_saved_game(box)
        L.freeze_purges(box)
        T.freeze_frame(box)
        box.set_seed(SEED)
        typed = ""
        for i, (what, keys, seed) in enumerate([("the camp", "", None)] + steps):
            typed += keys
            port = R.port_run(work, f"{name}-{i}", CAMP + typed, save, menu_seed())
            v.check("error:" not in port.log, f"eclplay runs to {what} with no error ({name})",
                    port.log.strip()[-200:])
            if keys:
                box.keys(keys)
            shot = box.settled(quiet=1.0, tolerance=0)
            R.compare(v, name, box, what, shot, port, [], False, work)
            if seed is not None:
                v.value(f"RandSeed at {what} ({name}), measured", seed, port.seed)


# The drain flows: the block's operations (a test block's), and the steps (what, the keys typed at it, RandSeed or
# None). The entry Return is typed by the original before the steps, and by eclplay's --keys.
def block(ops):
    b = Block()
    b.op("PRESS_KEY")
    b.op("LOAD_FILES", imm(2), imm(1))
    for op, *args in ops:
        b.op(op, *args)
    b.op("EXIT")
    return b


WHO = ("WHO", text("WHO?"))
BITE = [WHO, ("PRINTCLEAR", text("THE MAN SINKS HIS TEETH.")), ("PRESS_KEY",), ("PROGRAM", imm(3)),
        ("PROGRAM", imm(3)), ("PRINT_RETURN",), ("PRINT_RETURN",),
        ("PRINT", text("SMOKE POURS OUT OF THE OTHER COFFINS.")), ("PRESS_KEY",)]
# The moons read are 0x1f9 (TIMASALIN, order 0) and 0x200 (CINDER, order 7); their neighbours 0x1fa and 0x201 differ, so
# a read one off keeps another number of spells
MOON = [("SAVE", imm(2), var(0x1F9)), ("SAVE", imm(1), var(0x200)), ("SAVE", imm(3), var(0x1FA)),
        ("SAVE", imm(2), var(0x201))] + [WHO, ("PROGRAM", imm(3)), ("PRESS_KEY",)] * 3 + [
        ("PROGRAM", imm(3)), ("PRESS_KEY",), ("PRINT", text("NEXT")), ("PRESS_KEY",)]
# LOAD CHARACTER's change of the selection is undone by PROGRAM
LOAD = [("LOAD_CHARACTER", imm(5)), ("PROGRAM", imm(3)), ("PRESS_KEY",), ("PROGRAM", imm(3)),
        ("PRESS_KEY",), ("PRINT", text("NEXT")), ("PRESS_KEY",), ("PROGRAM", imm(4)), ("PRESS_KEY",)]
DRAIN_STEPS = [
    ("WHO", "", 0x3039), ("ROLAND bitten", "s", 0x427245C1), ("ROLAND 11 to 9", "\\r", 0xFC06B2FE),
    ("TIMASALIN", "\\r\\vs", 0xDAA94FA6), ("TIMASALIN bitten", "\\r", 0x60EF7885),
    ("CINDER", "\\r\\vs", 0x8E6A0D8D), ("CINDER, spells gone", "\\r", 0x6FEEB710),
    ("BALTHIR", "\\r\\vs", 0x284A56F8), ("BALTHIR, two classes", "\\r", 0xE84A6A0F),
    ("ROARK", "\\r\\vs", 0x5FA98D57), ("ROARK dies, drained again", "\\r", 0x3C162EEC),
    ("WALKER", "\\r\\vs", 0xADAFC854), ("WALKER collapses twice", "\\r", 0xF5173769),
]
DRAINS = {
    "drain": ("drain", BITE * 6, DRAIN_STEPS),
    # the same keys to BALTHIR, the same seeds: the block of four bites
    "drained": ("thin", BITE * 4, DRAIN_STEPS[:9]),
    "moons": ("moon", MOON, [
        ("WHO", "", 0x3039), ("TIMASALIN, order 0, keeps five", "\\vs", 0x6E21BAC8),
        ("CINDER, order 7, keeps four", "\\r\\vs", 0xF17DDCAB), ("ROARK dies, slowly", "\\r\\v\\vs", 0x23A11198),
        ("ROARK, no level left", "\\r", 0x5B728D6B), ("NEXT", "\\r", 0xFC7BDF17),
    ]),
    # a ranger's spells over the count are kept: the moon's extra never set (78e4:158d) is 0x72 in every drain read
    "ranger": ("ranger", BITE * 2, [
        ("WHO", "", 0x3039), ("BALTHIR bitten", "\\v\\v\\vs", 0x427245C1), ("BALTHIR, a ranger, keeps his spells", "\\r", 0xE1A89974),
        ("WALKER", "\\r\\v\\vs", 0x720DA7DC), ("WALKER, a ranger, keeps his spells", "\\r", 0xC7A60977),
    ]),
    "loadchar": ("drain", LOAD, [
        ("ROLAND, not WALKER", "", 0x64E44872), ("the second PROGRAM 3", "\\r", 0xD2C1100D),
        ("NEXT", "\\r", 0x48F85199), ("PROGRAM 4", "\\r", 0x48F85199),
    ]),
}


def drain_run(v, work, name, fixture_name, ops, steps):
    glb = (dqk_lib.ASSETS / "DISK3" / "ECL.GLB").read_bytes()
    save = fixture(fixture_name)
    patched = hlib.replace(glb, dqk_ecl.JUMP, dqkecl.assemble(block(ops)))
    found = []
    with cokbox.Box(workdir=work / f"box-{name}", game="dark-queen", timeout=1500,
                    files={**L.files(patched), "SAVE/SAVGAMA.QSV": save}) as box:
        dqk_fight.enter(box, "a")
        T.freeze_frame(box)
        box.set_seed(SEED)
        box.keys("\\r")
        for what, keys, _ in steps:
            if keys:
                box.keys(keys)
            box.settled(quiet=1.0, tolerance=0)
            found.append(T.step_state(box, what, items=True))
            found[-1]["files"] = {}  # the VAULT files are not wanted here
    check_drain_steps(v, work, patched, name, steps, found, save)


def check_drain_steps(v, work, patched, name, steps, found, qsv):
    """Each step: eclplay's run typed up to it (the keys of the steps so far; the entry Return is eclplay's) agrees with
    the original there: the screen whole, the variables, the records, the pool's coins and items, RandSeed, the frame
    advance (as dqk_vault.check_steps, without the VAULT files)."""
    for i, ((what, _, seed), o) in enumerate(zip(steps, found)):
        typed = "".join(keys for _, keys, _ in steps[:i + 1])
        variables, ported, lines, transcript, shot, _ = V.port(
            work, f"{name}-{i}", patched, qsv, {}, typed, shots=True, mouse=True)
        v.check(o["waiting"], f"the original waits for a key at {what} ({name})")
        v.check(len(variables) == VARIABLES and "error:" not in transcript,
                f"eclplay runs to {what} with no error ({name})", transcript.strip()[-200:])
        if shot is not None:
            v.screen(f"the screen at {what} ({name})", o["shot"], shot, masks=[], work=work)
        else:
            v.check(False, f"eclplay saves the screen at {what} ({name})")
        differing = [a for a in range(1, VARIABLES + 1) if o["vars"][a - 1] != variables[a - 1]]
        v.check(not differing, f"the variables at {what} agree ({name})",
                ", ".join(f"{a:x}: original {o['vars'][a - 1]:02x}, port {variables[a - 1]:02x}"
                          for a in differing[:8]))
        want = [dqk_shops.masked(raw) for raw in o["records"]]
        have = [dqk_shops.masked(raw) for raw in ported]
        v.check(len(want) == len(have) and want == have,
                f"the party's records at {what} agree (pointers masked, {name})",
                f"{len(have)} records, the original {len(want)}")
        port_pool = tuple(int(x) for x in lines.get("pool", "").split())
        v.check(port_pool == o["pool"], f"the pool's coins 4-6 at {what} agree ({name})",
                f"original {o['pool']}, port {port_pool}")
        v.check(lines.get("seed") == o["seed"], f"RandSeed at {what} agrees ({name})",
                f"original {o['seed']}, port {lines.get('seed')}")
        if seed is not None:
            v.check(o["seed"] == f"{seed:08x}", f"RandSeed at {what} is {seed:08x}, measured ({name})",
                    f"original {o['seed']}")
        T.check_items(v, what, o, lines, name)
        v.check(o["frozen"], f"the frame advance is still frozen at {what} ({name})")


FLOWS = {name: name for name in ["learn", "grimoire", "robes", "drain", "drained", "moons", "ranger", "loadchar"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", default=",".join(FLOWS),
                        help="which flows: " + ", ".join(FLOWS) + " (comma-separated)")
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_levels")
    v = checklib.Verdict()
    for name in opts.flows.split(","):
        if name in LEARN:
            fixture_name, steps = LEARN[name]
            learn_run(v, work, name, fixture_name, steps)
        elif name in DRAINS:
            fixture_name, ops, steps = DRAINS[name]
            drain_run(v, work, name, fixture_name, ops, steps)
        else:
            parser.error(f"flow {name}: one of {', '.join(FLOWS)}")
    return v.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
