"""The Dark Queen of Krynn read headless (--game dark-queen): ecldump over
its ECL.GLB and eclplay's runs of its blocks and title, their text, menus,
screens and 3D view (the screens' digests those tools/dosbox/checks'
dqk_views.py and dqk_boot.py found equal to the original's). Skipped,
saying so, where DQKAssets/ is not there (stdlib only)."""
import hashlib
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import wave

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import dqkecl  # noqa: E402
import hlib  # noqa: E402
dqkecl.OPCODES["PRINTCLEAR"] = 0x12
BUILD = ROOT / "build"
ASSETS = ROOT / "DQKAssets"
ECL = ASSETS / "DISK3" / "ECL.GLB"
GAME = ("--game", "dark-queen")
POINTER = (1, 1, 16, 16)    # the mouse driver's pointer: not the port's
PARTY = (136, 8, 176, 120)  # the party's list and status: not drawn yet
FIGHTER_SCORES, FIGHTER_SIZE = "scores: 16 15 15 15 14 16 (0) age 29", 499
FIGHTER_DIGEST = "e2f5d1e48d7031fce6f4a6f2f20b1eaa"
# The adventure's keys from Begin Adventuring to the dragons' SETUP MONSTERS: to
# Caergoth (the palace, Leave), its commands and steps along the ruins.
TO_FIGHT = r"\^" * 10 + r"\>\^\^\^\>\^\^\<\^\^\^\>\^\^L\r\v\^\r\^\^\^"
# The title's eight scenes (000.bmp to 007.bmp) in 16 colours, the pointer masked.
TITLE_16_DIGESTS = ["4b0973ec522741a88f61ec2398225807", "240bc6e534085dc42c03aba1986ed870",
                    "b61751d141d2a84221e145eb7ad9cc0a", "d4af5484221e85e15c4b7a3ae40cea28",
                    "b526d494c998b5712aaca2b886ad5596", "c444f18b7dd277239cd8a3c70644f6d6",
                    "964c9739d22556398e3e0ac00f3e0500", "3b208881d02ee1baf877acef0e2688fa"]
FORM_DIGESTS = ["4bdabc0f2321fa13894e7f6a39f629ce", "b2799d8d1e3148afdfaceb811822cab0",
                "a48ac17deba6bf6d808c030b98e619a7", "013a9c8c6d86d460556ec3e8070d0ccd",
                "afddccf7a4452e69e351c8e8ce6f7401", "df450e074f4a296cb043095b2f88eb90",
                "60bd67b3551e42ea06c76a0f19cb022b", "d175dc92800fe291ce9b2e4985e5b392"]


def wav_samples(path):
    # The samples of eclplay's WAV: 16-bit mono at 44,100 Hz.
    with wave.open(str(path), "rb") as wav:
        assert wav.getnchannels() == 1 and wav.getsampwidth() == 2
        assert wav.getframerate() == 44100
        data = wav.readframes(wav.getnframes())
    return struct.unpack(f"<{len(data) // 2}h", data)


def pixels(bmp, masks=()):
    """A 24-bit BMP's pixels, top row first, those in MASKS (x, y, w, h)
    zeroed."""
    data = pathlib.Path(bmp).read_bytes()
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    stride = (width * 3 + 3) & ~3
    out = bytearray()
    for y in range(height):
        row = bytearray(data[offset + (height - 1 - y) * stride:][:width * 3])
        for mx, my, mw, mh in masks:
            if my <= y < my + mh:
                row[3 * mx:3 * (mx + mw)] = bytes(3 * mw)
        out += row
    return bytes(out)


def digest(bmp, masks=()):
    return hashlib.md5(pixels(bmp, masks)).hexdigest()


def characters(data):
    """(offset, size) of each character of a .QSV (dqk 604b:28f8): the
    record, its items of 17 bytes (their count the low word at +8) and its
    effects of 9 (a chain: each one's far pointer, +5, not nil, another
    follows)."""
    at, out = 0x40F, []
    for _ in range(data[0x40D] | data[0x40E] << 8):
        size = 0x19E + 17 * struct.unpack_from("<H", data, at + 8)[0]
        if data[at + 4:at + 8] != bytes(4):
            e = at + size
            while True:
                size += 9
                if data[e + 5:e + 9] == bytes(4):
                    break
                e += 9
        out.append((at, size))
        at += size
    return out


def without_pointers(data):
    """A .QSV's bytes from its party's size with the heap's far pointers
    (each character's next, effects, items but their count, slots and
    combat, and each effect's next) zeroed: what the original's file and
    the port's agree on."""
    data = bytearray(data)
    for at, size in characters(data):
        count = struct.unpack_from("<H", data, at + 8)[0]
        for off, n in [(0, 4), (4, 4), (10, 2), (0x40, 4)] + [(0xC + 4 * i, 4) for i in range(13)]:
            data[at + off:at + off + n] = bytes(n)
        for e in range(at + 0x19E + 17 * count, at + size, 9):
            data[e + 5:e + 9] = bytes(4)
    return bytes(data[0x40D:])


@unittest.skipUnless(ECL.exists(), "needs The Dark Queen of Krynn in DQKAssets/")
class DarkQueenTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.folder = pathlib.Path(self.temp.name)

    def run_tool(self, tool, *args):
        return subprocess.run([str(BUILD / tool), *map(str, args)], capture_output=True,
                              text=True, cwd=ROOT)

    def play(self, *args):
        return self.run_tool("eclplay", *GAME, *args)

    def test_ecldump(self):
        # Every block decodes with the game's table (5f07:0d34): the five
        # vectors' GOTOs first, LOAD FILES with two operands, no 88 13.
        result = self.run_tool("ecldump", *GAME, "--summary", ECL)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        lines = result.stdout.splitlines()
        self.assertEqual(len(lines), 48)
        self.assertEqual(lines[-1], "Decoded 44780 instructions; "
                         "0 IFs skip an instruction by a different length")
        self.assertIn("ID 67: 448 instructions, vectors 9654 9654 9654 9654 8014", lines[-2])
        listing = self.run_tool("ecldump", *GAME, "--block", 4, ECL).stdout.splitlines()
        self.assertEqual(listing[0], f"; {ECL}: ID 4, 10100 bytes, "
                         "vectors 89df 8a27 89a8 897c 8014")
        for line in ["8066: LOAD FILES 4 4", "81bb: PRESS KEY", "829c: PICTURE 150"]:
            self.assertIn(line, listing)
        listing = self.run_tool("ecldump", *GAME, "--block", 1, ECL).stdout.splitlines()
        self.assertIn('811e: HORIZONTAL MENU [00bf] 5 : "JUMPER" "START" "DARG" "HIZD" "OVER"',
                      listing)
        listing = self.run_tool("ecldump", *GAME, "--block", 10, ECL).stdout.splitlines()
        self.assertIn("8077: FIND NPC s[01db] [00bf]", listing)
        listing = self.run_tool("ecldump", *GAME, "--block", 15, ECL).stdout.splitlines()
        self.assertIn("9474: TREASURE ITEMS 0 0 0 1 : 141", listing)
        # Read as a DAX archive (Champions'), it is not one.
        result = self.run_tool("ecldump", "--summary", ECL)
        self.assertEqual(result.returncode, 1)

    def test_text_and_menu(self):
        # Block 4 for a new game (0x16 0): Palanthas' picture, its text
        # typed into the window, PRESS KEY's Return, the bar's menu read by
        # its letters (Return picks none), LEAVE.
        result = self.play("--set", "22=1", "--keys", r"\r\r\r\rL\r", ASSETS, 4)
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertEqual(lines[0], "print: YOU ARRIVE IN PALANTHAS AS THE CITY AWAKENS AND "
                         "MERCHANTS AND TOWNSFOLK BEGIN TO CROWD THE STREETS. ALTHOUGH NOTHING "
                         "SEEMS OUTWARDLY WRONG, YOU SENSE A GREAT TENSION AMONG THE CITIZENS.")
        self.assertEqual(lines[1], "menu: ~Press button or enter to continue")
        self.assertIn("menu: ~PALACE ~TEMPLE ~HALL ~SHOP ~INN ~BAR ~LEAVE", lines)
        self.assertIn("choice: 6", lines)
        self.assertIn("print: THE GUARD STOPS YOU, ", lines)
        self.assertEqual(lines[-1], "(out of keys in block 4 at 82fe)")

    def test_continue_by_return(self):
        # "Press [Return] to continue." takes Return alone (1bdb:0495).
        result = self.play("--set", "22=1", "--keys", " x", ASSETS, 4)
        self.assertEqual(result.stdout.splitlines()[-1], "(out of keys in block 4 at 81bc)")

    def test_journal(self):
        result = self.play("--set", "22=1", "--keys", r"\r\r\rP\r\r\r\r\r", ASSETS, 4)
        lines = result.stdout.splitlines()
        self.assertIn("print: This is recorded as journal entry 54.", lines)

    def test_unported(self):
        # ADD NPC is carried out (part 52c): block 7 goes on past it to its
        # battle, and the keys run out there.
        result = self.play("--set", "22=1", ASSETS, 7)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        self.assertEqual(result.stdout.splitlines()[-1], "(out of keys in block 7 at 8501)")

    def test_characters(self):
        # --character adds .QCH characters (dqk 604b:05fd): block 5's patrol
        # compares a roll with the first one's class level 4 (0x0556) and
        # prints its name (s[0401], a C string at +0x68).
        save = ASSETS / "SAVE"
        for character, lines in [
                ("BALTHIRN.QCH", ["print: BALTHIR NOMOON",
                                  "print:  HELPS YOU EVADE THE THENOL ARMY PATROL.",
                                  "(done in block 5)"]),
                ("ROLANDOF.QCH", ["print: THE THENOL ARMY PATROL ATTACKS YOU!"])]:
            result = self.play("--character", save / character, "--character",
                               save / "WALKERKE.QCH", "--start", "9695", "--set", "bf=0",
                               "--keys", r"\r", ASSETS, 5)
            self.assertEqual(result.stdout.splitlines()[:len(lines)], lines, result.stderr)
        # A file that ends inside its items fails to load.
        short = self.folder / "SHORT.QCH"
        short.write_bytes((save / "ROLANDOF.QCH").read_bytes()[:0x1a0])
        result = self.play("--character", short, ASSETS, 5)
        self.assertEqual(result.returncode, 1)
        self.assertIn("the items end at byte 416 (604b:05fd)", result.stderr)

    def test_import_maps(self):
        # Dark Queen's import of Death Knights' ids (rules_dark_queen.c's
        # three maps) as its switches have them: 604b:1ea3's and 1bf1's
        # tables of keys and handlers, 604b:1cc7's jump table for 2-0x79,
        # each handler a mov si, imm (or xor si, si) and an id no case
        # lists kept.
        merged = self.folder / "DQK_FULL.EXE"
        result = subprocess.run(["python3", ROOT / "tools" / "dqkmerge.py",
                                 ASSETS / "DQK.EXE", merged], capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        exe = merged.read_bytes()
        header = struct.unpack_from("<H", exe, 8)[0] * 16

        def word(offset):
            return struct.unpack_from("<H", exe, header + 0x604b * 16 + offset - 0x10000)[0]

        def handler(at, x, end):
            code = exe[header + 0x604b * 16 + at - 0x10000:][:3]
            if code[0] == 0xbe:
                return struct.unpack_from("<H", code, 1)[0] & 0xff
            if code[:2] == b"\x33\xf6":
                return 0
            self.assertEqual(at, end)
            return x

        def cases(keys, count, end):
            return {word(keys + 2 * i): handler(word(keys + 2 * (i + count)), word(keys + 2 * i),
                                                end) for i in range(count)}

        spells = cases(0x1ec2, 0x25, 0x201c)
        words = cases(0x1c10, 0x14, 0x1cc2)
        effects = {x: handler(word(0x1ce3 + 2 * (x - 2)), x, 0x1e9e) for x in range(2, 0x7a)}
        source = (ROOT / "src" / "rules_dark_queen.c").read_text()

        def table(name):
            body = source.split(f"static const uint8_t {name}[][2] = {{")[1].split("};")[0]
            return {int(a, 16): int(b, 16) for a, b in re.findall(r"\{(0x\w+), (0x\w+)\}", body)}

        self.assertEqual(table("dark_queen_import_spells"),
                         {x: y for x, y in spells.items() if x != y})
        self.assertEqual(table("dark_queen_import_words"),
                         {x: y for x, y in words.items() if x != y})
        self.assertEqual(table("dark_queen_import_effects"),
                         {x: y for x, y in effects.items() if x != y})

    def test_create_tables(self):
        # The tables creation reads (src/queen_create_data.c) are the data
        # segment's (DS 0x422e) bytes, each at its offset; the spell
        # table's rows are the first three bytes of 22.
        merged = self.folder / "DQK_FULL.EXE"
        result = subprocess.run(["python3", ROOT / "tools" / "dqkmerge.py",
                                 ASSETS / "DQK.EXE", merged], capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        exe = merged.read_bytes()
        header = struct.unpack_from("<H", exe, 8)[0] * 16
        ds = header + 0x422e * 16 - 0x10000
        source = (ROOT / "src" / "queen_create_data.c").read_text()

        def table(name):
            body = source.split(f"const uint8_t {name}[")[1].split("};")[0].split("= {", 1)[1]
            return [int(v, 16) for v in re.findall(r"0x([0-9a-f]{2})", body)]

        for name, at in (("queen_race_classes", 0x328), ("queen_class_alignments", 0x563),
                         ("queen_age_dice", 0x3f3), ("queen_age_limits", 0x4b7),
                         ("queen_score_limits", 0x2b8), ("queen_class_minimums", 0x4fd),
                         ("queen_kits", 0x180d), ("queen_thac0", 0x6359),
                         ("queen_cleric_spells", 0x16cd)):
            values = table(name)
            self.assertEqual(bytes(values), exe[ds + at:ds + at + len(values)], name)
        spells = table("queen_spell_levels")
        self.assertEqual(len(spells), 0x7f * 3)
        for i in range(0x7f):
            self.assertEqual(bytes(spells[3 * i:3 * i + 3]),
                             exe[ds + 0x27e9 + 0x16 * i:][:3], f"spell {i}")

    def test_refused(self):
        # Parties from other saved games are not ported yet; --play needs a
        # party to begin the adventure with (the camp's Begin is off without one).
        result = self.play("--play", ASSETS, 4)
        self.assertEqual(result.returncode, 1)
        self.assertIn("--play: Begin Adventuring needs a party", result.stderr)
        result = self.play("--party", ASSETS / "SAVE" / "SAVGAMA.QSV", ASSETS)
        self.assertEqual(result.returncode, 2)
        self.assertIn("--party and --test-party are not ported yet", result.stderr)
        # Its displays are VGA, EGA and the Tandy: CGA is not one of them.
        result = self.play("--display", "cga", "--start-menu", ASSETS)
        self.assertEqual(result.returncode, 2)
        self.assertIn("--display: not one of this game's displays", result.stderr)

    def test_config(self):
        # DQK.CFG (6478:0000): its 0x90 bytes from DISK1, or the game ends
        # saying so. Its word 0 chooses the display (6478:00e2) and nothing is
        # refused: 1 EGA, 2 the Tandy, and --display overrides it.
        shipped = (ASSETS / "DISK1" / "DQK.CFG").read_bytes()
        short = self.folder / "short.cfg"
        short.write_bytes(shipped[:0x8f])
        for config, words in (("missing.cfg", "Error reading configuration file!"),
                              (short, "Error reading configuration file!")):
            result = self.play("--start-menu", "--config", self.folder / config, "--keys", "Q",
                               ASSETS)
            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stderr.splitlines()[0], words)
        ega = self.folder / "ega.cfg"
        ega.write_bytes(b"\x01\x00" + shipped[2:])
        tandy = self.folder / "tandy.cfg"
        tandy.write_bytes(b"\x02\x00" + shipped[2:])
        # The camp's menu (test_camp's keys): EGA and the Tandy the same in 16 colours, VGA
        # with --display vga, and the shipped file (VGA) in 16 colours with --display ega.
        for name, config, option, expected in (
                ("ega", ega, [], "0e03f7376168c89122c681ce1f40425a"),
                ("tandy", tandy, [], "0e03f7376168c89122c681ce1f40425a"),
                ("ega-vga", ega, ["--display", "vga"], "efb0b5e394057e108ead812d71070c16"),
                ("shipped-ega", None, ["--display", "ega"], "0e03f7376168c89122c681ce1f40425a")):
            shots = self.folder / f"config-{name}"
            args = ["--config", config] if config is not None else []
            result = self.play("--start-menu", *args, *option, "--shots", shots, "--keys",
                               r"\k\ePEY", ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(digest(shots / "002.bmp", [POINTER]), expected, name)
        # The creation's icon screens (test_create_icons_ega's digests) with the EGA file and no
        # --display: a Tandy default would draw other screens here.
        keys = self.clicks(self.HUMAN, self.FIGHTER, self.MALE, self.LAWFUL, self.GOOD)
        result, shots, _ = self.create(keys + r"ddZarth\r" + r"\>" + "dy", config=ega)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(len(list(shots.glob("*.bmp"))), 20)
        self.assertEqual([digest(shots / f"{n:03d}.bmp", [POINTER]) for n in range(16, 20)],
                         ["28506e08b0005dd35d6a2f3e05b0cdd4", "fcf910891d2967d3c96d621b535745f8",
                          "704a0a6e8da9fa5427f7bc8d52e5d565", "c6784656d82a08615b660361977b7c20"])

    def test_block_without_config(self):
        # A block run with no DQK.CFG read draws VGA's screens, as the shipped file does: block 4's
        # first screen (the start of the game's town), with the same keys.
        shots = self.folder / "no-config"
        result = self.play("--config", self.folder / "missing.cfg", "--shots", shots, "--keys",
                           r"\k\ePEY", ASSETS, 4)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(digest(shots / "000.bmp"), "c6a724781f9501f61cbd4a03d8b674fa")

    def test_front_end_display(self):
        # krynn with --display ega or tandy plays the title and the camp's menu as eclplay does
        # (test_front_end, test_camp_ega_and_tandy): 002.bmp masked, the same unmasked as
        # eclplay --mouse's, and its log names the display.
        if not (BUILD / "krynn").exists():
            self.skipTest("no build/krynn (SDL2)")
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        for display in ("ega", "tandy"):
            shots = self.folder / f"krynn-{display}"
            result = subprocess.run([str(BUILD / "krynn"), *GAME, "--display", display,
                                     "--no-delay", "--log", "--shots", str(shots), "--keys",
                                     r"\k\ePEY"], capture_output=True, text=True, cwd=ROOT,
                                    env=env)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(f"display: {'EGA' if display == 'ega' else 'Tandy'}",
                          result.stderr.splitlines())
            self.assertEqual(digest(shots / "002.bmp", [POINTER]),
                             "0e03f7376168c89122c681ce1f40425a")
            mine = self.folder / f"eclplay-{display}"
            result = self.play("--display", display, "--start-menu", "--mouse", "--shots", mine,
                               "--keys", r"\k\ePEY", ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(digest(shots / "002.bmp"), digest(mine / "002.bmp"))
        # Without --display, DQK.CFG's word 0 chooses the display: 1 is EGA.
        config = self.folder / "krynn-ega.cfg"
        config.write_bytes(b"\x01\x00" + (ASSETS / "DISK1" / "DQK.CFG").read_bytes()[2:])
        shots = self.folder / "krynn-word"
        result = subprocess.run([str(BUILD / "krynn"), *GAME, "--config", str(config),
                                 "--no-delay", "--log", "--shots", str(shots), "--keys",
                                 r"\k\ePEY"], capture_output=True, text=True, cwd=ROOT, env=env)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("display: EGA", result.stderr.splitlines())
        self.assertEqual(digest(shots / "002.bmp", [POINTER]), "0e03f7376168c89122c681ce1f40425a")

    def test_display_refused(self):
        # --display names one of the game's displays, else status 2: the Dark Queen's are VGA,
        # EGA and the Tandy (CGA is refused); Champions' and Death Knights' are CGA, EGA and the
        # Tandy (VGA is refused). krynn and eclplay alike; a name that is no display is usage.
        refused = "--display: not one of this game's displays"
        games = (("dark-queen", ASSETS, "cga"), ("champions", ROOT / "COKAssets", "vga"),
                 ("death-knights", ROOT / "DKKAssets", "vga"))
        for game, assets, display in games:
            result = self.run_tool("eclplay", "--game", game, "--display", display,
                                   "--start-menu", assets)
            self.assertEqual(result.returncode, 2, game)
            self.assertEqual(result.stderr.splitlines()[0], refused, game)
            if (BUILD / "krynn").exists():
                result = self.run_tool("krynn", "--game", game, "--display", display,
                                       "--assets", assets, "--keys", "Q")
                self.assertEqual(result.returncode, 2, game)
                self.assertEqual(result.stderr.splitlines()[0], refused, game)
        result = self.run_tool("eclplay", *GAME, "--display", "foo", "--start-menu", ASSETS)
        self.assertEqual(result.returncode, 2)
        if (BUILD / "krynn").exists():
            result = self.run_tool("krynn", *GAME, "--display", "foo", "--assets", ASSETS,
                                   "--keys", "Q")
            self.assertEqual(result.returncode, 2)

    def test_title(self):
        # Eight scenes, each passed by Space, then the menu: Quit.
        shots = self.folder / "title"
        result = self.play("--start-menu", "--shots", shots, "--keys", r"\k " * 8 + "Q",
                           ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines(),
                         ["music: 32", "menu: Play Demo Quit", "choice: 2", "(quit to DOS)"])
        self.assertEqual(digest(shots / "005.bmp"), "2aafd853fbc2c01992b442bb946c2e26")
        self.assertEqual(digest(shots / "008.bmp", [POINTER]),
                         "7460a39579c08ddd2d7fadd455184740")

    def test_camp(self):
        # Play: the camp's menu without a party (7368:046f), its buttons
        # read by letter; Load's "load from where?" (604b:2e87), Escape
        # back; Exit From Game, "Exit to DOS?" No, then Yes. The screens
        # are the original's (dqk_menus).
        shots = self.folder / "camp"
        result = self.play("--start-menu", "--shots", shots, "--keys", r"\k\ePmlx\eENEY",
                           ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        alone = ("menu: Create Character Delete Character Add Character Load Saved Game "
                 "Exit From Game")
        self.assertEqual(result.stdout.splitlines(),
                         ["music: 32", "menu: Play Demo Quit", "choice: 0", "music: 255", alone,
                          "choice: 8", "menu: Tdqk Dkk Exit", "choice: 27", alone, "choice: 11",
                          alone, "choice: 11", "(quit to DOS)"])
        self.assertEqual(digest(shots / "002.bmp", [POINTER]),
                         "efb0b5e394057e108ead812d71070c16")
        self.assertEqual(digest(shots / "003.bmp", [POINTER]),  # m: Modify is off
                         "efb0b5e394057e108ead812d71070c16")
        self.assertEqual(digest(shots / "004.bmp", [POINTER]),
                         "73d831f55db6ae1ab8ac2d52feb30b32")
        # A click on Create Character's button opens its form (the creation
        # starts with the generator's seed said).
        result = self.play("--start-menu", "--mouse", "--keys", r"\k\eP\m200,120,1.", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertRegex(result.stdout, r"seed: [0-9a-f]{8}\n\(out of keys")
        # Delete's roster when the save path has none: its message, back.
        result = self.play("--start-menu", "--saves", self.folder, "--keys", r"\k\ePDE",
                           ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("message: No characters to delete.", result.stdout)

    def assets_with(self, always):
        """DQKAssets as a folder of the test's: its files and folders as links, but SAVE
        (copied: nothing writes through a link), and DISK1's ALWAYS.TLB the bytes always."""
        root = self.folder / "assets"
        shutil.copytree(ASSETS / "SAVE", root / "SAVE")
        for path in ASSETS.rglob("*"):
            relative = path.relative_to(ASSETS)
            if relative.parts[0] == "SAVE":
                continue
            if path.is_dir():
                (root / relative).mkdir(parents=True, exist_ok=True)
            else:
                (root / relative).symlink_to(path.resolve())
        (root / "DISK1" / "ALWAYS.TLB").unlink()
        (root / "DISK1" / "ALWAYS.TLB").write_bytes(always)
        return root

    def test_title_ega_and_tandy(self):
        # The title's eight scenes in 16 colours, each passed by Space, as the VGA's: the same
        # screens for both displays (the title draws no cycle and no random number there).
        for display in ("ega", "tandy"):
            shots = self.folder / f"title-{display}"
            result = self.play("--display", display, "--start-menu", "--shots", shots,
                               "--keys", r"\k " * 8 + "Q", ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.splitlines(),
                             ["music: 32", "menu: Play Demo Quit", "choice: 2", "(quit to DOS)"])
            digests = [digest(shots / f"{n:03d}.bmp", [POINTER]) for n in range(8)]
            self.assertEqual(digests, TITLE_16_DIGESTS, display)

    def test_camp_ega_and_tandy(self):
        # test_camp's keys in 16 colours: the camp's menu and the sheet of the party's list.
        for display in ("ega", "tandy"):
            shots = self.folder / f"camp-{display}"
            result = self.play("--display", display, "--start-menu", "--shots", shots,
                               "--keys", r"\k\ePmlx\eENEY", ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(digest(shots / "002.bmp", [POINTER]),
                             "0e03f7376168c89122c681ce1f40425a")
            self.assertEqual(digest(shots / "004.bmp", [POINTER]),
                             "c4c0f73742777af24bcddf1c6a34be83")

    def ega_game(self, seed, keys, display="ega"):
        """Three dragons' run (in 16 colours, DISPLAY) from the saved party: --still --mouse, the seed,
        a copy of SAVE."""
        saves = self.folder / f"saves-{seed}-{display}"
        shutil.copytree(ASSETS / "SAVE", saves)
        shots = self.folder / f"game-{seed}-{display}"
        result = self.play("--display", display, "--start-menu", "--still", "--mouse", "--seed",
                           str(seed), "--saves", saves, "--shots", shots, "--keys", keys, ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        return shots

    def test_dragons_ega(self):
        # Three dragons over Caergoth, the 128 screens of the way (the 3D view, the shop, the
        # sheet, the fight), and a second run at seed 164 (45 screens), on EGA and the Tandy. The
        # Tandy's mirrored pictures change the last of the first run, and its scroll bar's 2 pixels
        # the spells' list when a heading is passed (044).
        keys_128 = (r"\k\e" + r"PAT\r\v\r\v\r\v\r\v\r\v\rVE\^B\r\r\rBDTTLI\rVI\v\r\eEMD\eERHHAREET"
                    r"\vVE\^H\v\v\rN\eEYSB\v\v\v\v\v\r\eVI\v\v\v\eEEH\v\vVEBP\r\r\r\r\rL\r\r"
                    r"\^\^\^\^\^\^\^\^\^\^\>\^\^\^\>\^\^\<\^\^\^\^\>\^\>\^\r\>\>\^\>\^\>\^\r")
        keys_45 = (r"\k\e" + r"PAT\r\v\r\v\r\v\r\v\r\v\rVE\^B\r\r\rI\rMM\^\^\r\r\^\^\^\^\r\r"
                   r"\^\^\^\^\^\^\^\^")
        # Shot 127 (the last of 128) and shot 044 (a heading passed), by display.
        last_and_heading = {"ega": ("6b2c448db28db7d2e94d244db1b4e4c5",
                                    "810b70683608a84f40bf07aac9287c47"),
                            "tandy": ("f2f6fedc184860a6152333a8057517c5",
                                      "d8999100a512dbd8cdd97cd4e816e97b")}
        for display, (last, heading) in last_and_heading.items():
            shots = self.ega_game(12345, keys_128, display)
            self.assertEqual(len(list(shots.glob("*.bmp"))), 128)
            self.assertEqual(digest(shots / "127.bmp", [POINTER]), last, display)
            shots = self.ega_game(164, keys_45, display)
            self.assertEqual(len(list(shots.glob("*.bmp"))), 45)
            # The spells' list before the key (043) is the same on both displays.
            self.assertEqual(digest(shots / "043.bmp", [POINTER]),
                             "47d1e779d823afd7bf83780ee888861a", display)
            self.assertEqual(digest(shots / "044.bmp", [POINTER]), heading, display)

    def test_converted_libraries(self):
        # ALWAYS.TLB converted as the installer converts it (build/test_ega --convert, 55a1):
        # VGA refuses the files, and EGA and the Tandy play the camp as the VGA files do.
        converted = self.folder / "ALWAYS.TLB"
        result = self.run_tool("test_ega", "--convert", ASSETS / "DISK1" / "ALWAYS.TLB", converted)
        self.assertEqual(result.returncode, 0, result.stderr)
        assets = self.assets_with(converted.read_bytes())
        result = self.play("--display", "vga", "--start-menu", "--keys", "Q", assets)
        self.assertEqual(result.returncode, 1)
        self.assertIn("these files were converted for 16 colours when they were installed: "
                      "--display ega or tandy shows them", result.stderr)
        for display in ("ega", "tandy"):
            shots = self.folder / f"converted-{display}"
            result = self.play("--display", display, "--start-menu", "--shots", shots,
                               "--keys", r"\k\ePmlx\eENEY", assets)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(digest(shots / "002.bmp", [POINTER]),
                             "0e03f7376168c89122c681ce1f40425a")
            self.assertEqual(digest(shots / "004.bmp", [POINTER]),
                             "c4c0f73742777af24bcddf1c6a34be83")

    def test_broken_library_ega(self):
        # A library cut to 100 bytes is refused in 16 colours: the game ends, its path said.
        always = (ASSETS / "DISK1" / "ALWAYS.TLB").read_bytes()
        assets = self.assets_with(always[:100])
        result = self.play("--display", "ega", "--start-menu", "--keys", "Q", assets)
        self.assertEqual(result.returncode, 1)
        self.assertIn(str(assets / "DISK1" / "ALWAYS.TLB") + ": not a library", result.stderr)

    def test_demonstration(self):
        # Demo runs block 7 past its ADD NPC (part 52c) into the demonstration's battle (part 51f): the
        # computer plays both sides, nothing stops it, and with no key the party is lost, the script goes
        # on to main's menu, and the keys run out there.
        result = self.play("--start-menu", "--keys", r"\k\eD", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        lines = result.stdout.splitlines()
        self.assertIn("print: A battle begins...", lines)
        self.assertIn("menu: Play Demo Quit", lines)
        self.assertEqual(lines[-1], "(out of keys in block 7 at 86ab)")
        # From RandSeed 0x3039 at main's menu (7 draws before it) the original's numbers, measured
        # (dqk_demo): as the battle begins (three DELAYs' draws before it), its first turn's end, its end, main's
        # menu after it; and with Escape waiting as the battle is set up, and in round 1's turn 7.
        state, polls = self.folder / "state", self.folder / "polls"
        for args, end, seed in (((), 0x575CD785, "bcec6959"),
                                (("--escape-at", "0,0"), 0xDC07F310, "b0715db6"),
                                (("--escape-at", "1,7"), None, "5316621b")):
            result = self.play("--start-menu", "--seed", 105927430, "--state", state, "--battle-polls",
                               polls, *args, "--keys", r"\k\eD", ASSETS)
            self.assertEqual((result.returncode, result.stderr), (0, ""))
            self.assertIn(f"seed {seed}", state.read_text().splitlines())
            self.assertIn("mode 4", state.read_text().splitlines())
            self.assertEqual(polls.read_text().splitlines()[0], "0 0 3fa12640")
            if end is not None:
                self.assertIn(f"combat: seed {end}", result.stdout.splitlines())
            if not args:
                self.assertIn("0 1 fa176eab", polls.read_text().splitlines())
        # An Escape for a turn the battle does not reach is said.
        result = self.play("--start-menu", "--escape-at", "50,1", "--keys", r"\k\eD", ASSETS)
        self.assertEqual(result.stderr, "(--escape-at 50,1: the Escape was not read)\n")
        # The state after a demonstration is a new game's (5ebd:039b), as measured at main's menu
        # (dqk_demo): variables 0x12, 0x22 and 0x27, the rest 0 (startup's lamps, 0x1fa-0x1fc, too).
        variables = self.folder / "vars"
        self.play("--start-menu", "--vars", variables, "--keys", r"\k\eD", ASSETS)
        self.assertEqual({k + 1: b for k, b in enumerate(variables.read_bytes()) if b},
                         {0x12: 4, 0x22: 1, 0x27: 3})
        # Before the first one, startup's (64b2:0131): the lamps 2.
        self.play("--start-menu", "--vars", variables, "--keys", r"\k\e", ASSETS)
        self.assertEqual({k + 1: b for k, b in enumerate(variables.read_bytes()) if b},
                         {0x12: 4, 0x22: 1, 0x27: 3, 0x1FA: 2, 0x1FB: 2, 0x1FC: 2})
        # A key typed behind the Escape is dropped before the menu (5ebd:040f).
        result = self.play("--start-menu", "--keys", r"\k\eD\[\eQ\]", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("(quit to DOS)", result.stdout)
        self.assertEqual(result.stdout.splitlines().count("menu: Play Demo Quit"), 2)
        # Escape typed in the demonstration (its first instruction's key test) ends it: back to the
        # menu, where Q quits.
        result = self.play("--start-menu", "--keys", r"\k\eD\k\eQ", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines(),
                         ["music: 32", "menu: Play Demo Quit", "choice: 1", "menu: Play Demo Quit",
                          "choice: 2", "(quit to DOS)"])

    def test_sound_calls(self):
        # The sound's calls (54a1) that eclplay --sound-calls prints, of the lines that start with
        # call, sound and music (its overlay and record calls dropped): the title's song 32, the camp
        # from main's 255, the beep (call: beep) for a key nothing takes, the toggles (call: toggle
        # for Alt-S, call: music toggle for Alt-T), and a step's effect (the log's sound: 11, the
        # call's command 11 with variable 0x3a not 3 or 6). Every line was measured: a bar without
        # the extended keys (main's menu, the saved games' letters) and the camp's menu toggle and
        # beep, a list menu toggles twice (its bar's filter, its own) and beeps, the bars with the
        # extended keys (Modify's, the coin's members) toggle alone. The camp's menu beeps for
        # another key only while no member is selected.
        saves = self.folder / "saves"
        shutil.copytree(ASSETS / "SAVE", saves)
        cases = (
            (r"\k\@s\@tx\@tq",
             # Alt-S while the title waits (6523:000c: no beep), the rest at main's menu.
             ["music: 32", "call: command 32", "call: toggle", "call: music toggle", "call: beep",
              "call: beep", "call: music toggle", "call: beep", "call: quit"]),
            (r"\k\eP\@s\@tLT\@sA",
             ["music: 32", "call: command 32", "music: 255", "call: command 255", "call: toggle",
              "call: beep", "call: music toggle", "call: beep", "call: toggle", "call: beep"]),
            (r"\k\eP\^zQ",
             ["music: 32", "call: command 32", "music: 255", "call: command 255", "call: beep",
              "call: beep", "call: beep"]),
            (r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^E\@s\@tzly",
             ["music: 32", "call: command 32", "music: 255", "call: command 255",
              "sound: 11", "call: command 11", "sound: 11", "call: command 11",
              "sound: 11", "call: command 11", "call: toggle", "call: music toggle",
              "call: beep"]),
            (r"\k\ePLTAVI\@s\@t\ee\ee",
             ["music: 32", "call: command 32", "music: 255", "call: command 255", "call: toggle",
              "call: toggle", "call: beep", "call: music toggle", "call: music toggle",
              "call: beep"]),
            (r"\k\ePLTAXzT\r\e\@s",  # the camp with a member selected: only the toggle beeps
             ["music: 32", "call: command 32", "music: 255", "call: command 255", "call: toggle",
              "call: beep"]),
            (r"\k\ePLTAVT\v\@s\@t",
             ["music: 32", "call: command 32", "music: 255", "call: command 255", "call: toggle",
              "call: music toggle"]),
            (r"\k\ePLTAMxab\@s\@t",
             ["music: 32", "call: command 32", "music: 255", "call: command 255", "call: beep",
              "call: beep", "call: toggle", "call: music toggle"]),
            # A coin's amount: Alt-S typed there gives one call, the amount is typed after it.
            (r"\k\ePLTAVT\vSS\@s5\r",
             ["music: 32", "call: command 32", "music: 255", "call: command 255",
              "call: toggle"]),
        )
        for keys, want in cases:
            result = self.play("--start-menu", "--mouse", "--saves", saves, "--sound-calls",
                               "--keys", keys, ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            lines = [line for line in result.stdout.splitlines()
                     if line.startswith(("call", "sound", "music"))
                     and line not in ("call: overlay", "call: overlay end", "call: record")]
            self.assertEqual(lines[:len(want)], want, keys)
            self.assertEqual(len(lines), len(want), keys)
        # A bar with the extended keys gives Alt-S's code after the toggle, as Alt and any letter:
        # the rest's menu ends by it (1396:06dc) and the camp's comes again.
        result = self.play("--start-menu", "--mouse", "--saves", saves, "--sound-calls", "--keys",
                           r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\rER\@s", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = [line for line in result.stdout.splitlines()
                 if line not in ("call: overlay", "call: overlay end", "call: record")]
        camp = "menu: View Magic Rest Alt Fix Load Save Exit"
        self.assertEqual(lines[lines.index(camp):][:4], [camp, "choice: 2", "call: toggle", camp])
        # Block 60 (the ending) from its start: its song 39 is sent, as the ECL's music call.
        result = self.play("--sound-calls", "--start", "9c43", "--keys", r"\r\r\r", ASSETS, 60)
        lines = result.stdout.splitlines()
        at = lines.index("music: 39")
        self.assertEqual(lines[at + 1], "call: command 39")

    def test_sound(self):
        # Dark Queen's sound (54a3): --wav renders the sound as the game's time passes, and the
        # game's waits (cok_sound_call_wait) are carried out by the front end's clock. The ending's
        # song 39 (block 60 from 9c43, keys \r\r\r) is heard on the Sound Blaster, and is silent
        # with --sound off. The same keys give the same log with and without --wav: the holds leave
        # no trace in the game. The first fight's WAV is longer with the holds than with the sound
        # off. --sound blaster is refused for another game, and a missing DQK.CFG names the Sound
        # Blaster as the device.
        keys = r"\r\r\r"
        wav = self.folder / "ending.wav"
        result = self.play("--sound-calls", "--wav", wav, "--sound", "blaster", "--start", "9c43",
                           "--keys", keys, ASSETS, 60)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("music: 39", result.stdout.splitlines())
        self.assertTrue(any(wav_samples(wav)))
        off = self.folder / "ending-off.wav"
        result = self.play("--sound-calls", "--wav", off, "--sound", "off", "--start", "9c43",
                           "--keys", keys, ASSETS, 60)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertFalse(any(wav_samples(off)))
        plain = self.play("--sound-calls", "--start", "9c43", "--keys", keys, ASSETS, 60)
        self.assertEqual(plain.returncode, 0, plain.stderr)
        with_wav = self.play("--sound-calls", "--wav", self.folder / "log.wav", "--sound",
                             "blaster", "--start", "9c43", "--keys", keys, ASSETS, 60)
        self.assertEqual(plain.stdout, with_wav.stdout)
        # The first fight (test_first_fight's walk to the dragons' battle) has its step sounds
        # (command 11, 43 ms each) 50 ms apart by the game's own delays, so no call waits for one
        # and the WAV is as long with the Sound Blaster as with the sound off; it has sound.
        # The waits themselves are test_sound.c's test_queen_waits.
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r" + TO_FIGHT + r"\r"
        fight = self.folder / "fight.wav"
        result = self.play("--start-menu", "--wav", fight, "--sound", "blaster", "--keys", walk,
                           ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        fight_off = self.folder / "fight-off.wav"
        result = self.play("--start-menu", "--wav", fight_off, "--sound", "off", "--keys", walk,
                           ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(any(wav_samples(fight)))
        self.assertEqual(len(wav_samples(fight)), len(wav_samples(fight_off)))
        # Another game refuses the Sound Blaster (its file of bytes is Dark Queen's alone).
        result = self.run_tool("eclplay", "--game", "champions", "--sound", "blaster", "--wav",
                               self.folder / "champions.wav", "COKAssets", 0)
        self.assertEqual(result.returncode, 2)
        self.assertEqual(result.stderr, "--sound blaster: only for the Dark Queen of Krynn\n")
        # No DQK.CFG: the device is the shipped file's, the Sound Blaster, and the note says so.
        result = self.play("--wav", self.folder / "quiet.wav", "--config",
                           self.folder / "missing.cfg", "--start", "9c43", "--keys", keys, ASSETS,
                           60)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue(result.stderr.endswith(": the Sound Blaster\n"), result.stderr)
        # The same sound as with --sound blaster (a boolean: a failing assertEqual on two
        # million samples would print a diff for minutes).
        self.assertTrue(wav_samples(self.folder / "quiet.wav") == wav_samples(wav))

    def wav_length(self, device, keys):
        """The samples of eclplay's WAV of the start menu and keys, and its
        log: the game's time and the holds."""
        wav = self.folder / f"{device}.wav"
        result = self.play("--start-menu", "--seed", 3, "--sound-calls", "--wav", wav, "--sound",
                           device, "--keys", keys, ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        with wave.open(str(wav), "rb") as file:
            return file.getnframes(), result.stdout

    def test_sound_holds(self):
        # The game held while a sound plays. A key main's menu does not take beeps for 69 ms and
        # holds 14 more (2102:0193: to the 5th tick and the 6th), whatever the device, off too.
        for device in ("blaster", "tandy", "adlib", "speaker", "off"):
            none, _ = self.wav_length(device, r"\k\e")
            two, log = self.wav_length(device, r"\k\ezz")
            self.assertEqual(log.count("call: beep"), 2)
            self.assertLessEqual(abs(two - none - 2 * 83 * 44.1), 3 * 44.1, device)
        # The dragons' battle, the party on Quick. On the AdLib every effect (SOUNDS.GLB's, by the
        # speaker) holds the game for its own length; the Sound Blaster's hold it only where one
        # comes while another plays. The log is the same without a sound.
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r" + TO_FIGHT + r"\rQQQQ"
        off, quiet = self.wav_length("off", walk)
        adlib, log = self.wav_length("adlib", walk)
        self.assertEqual(log, quiet)
        lengths = [825, 695, 967, 636, 744, 281, 515, 292, 45, 1073, 65, 99, 130]  # ms, up
        played = [int(n) - 3 for n in re.findall(r"^call: command (\d+)$", log, re.M)
                  if 3 <= int(n) <= 15]
        self.assertGreater(len(set(played)), 4)
        self.assertLessEqual(abs(adlib - off - sum(lengths[n] for n in played) * 44.1), 44.1)
        blaster, log = self.wav_length("blaster", walk)
        self.assertEqual(log, quiet)
        self.assertGreater(blaster, off + 4410)
        self.assertLess(blaster, adlib)

    def krynn(self, *args, driver="dummy", **more):
        """krynn's command and environment, its saves in the test's folder."""
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_RENDER_DRIVER="software",
                   SDL_AUDIODRIVER=driver, **more)
        return [str(BUILD / "krynn"), "--saves", str(self.folder / "saves"), *args], env

    def test_front_end_sound(self):
        # krynn's sound: by the game's clock the samples eclplay --wav renders, the holds with them
        # (the beep, the toggles, the battle's effects); in real time the holds take their time.
        if not (BUILD / "krynn").exists():
            self.skipTest("no build/krynn (SDL2)")
        command, env = self.krynn("--game", "champions", "--sound", "blaster")
        result = subprocess.run(command, capture_output=True, text=True, cwd=ROOT, env=env)
        self.assertEqual(result.returncode, 2)
        self.assertEqual(result.stderr, "--sound blaster: only for the Dark Queen of Krynn\n")
        shutil.copytree(ASSETS / "SAVE", self.folder / "saves")
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r" + TO_FIGHT + r"\rQQQQ"
        raw = self.folder / "disk.raw"
        for device, keys in (("tandy", r"\k\ezz\@Sz\@T\@Tz"), ("blaster", walk),
                             ("speaker", walk)):
            self.wav_length(device, keys)
            command, env = self.krynn(*GAME, "--no-delay", "--seed", "3", "--sound", device,
                                      "--keys", keys, driver="disk", SDL_DISKAUDIOFILE=str(raw),
                                      SDL_DISKAUDIODELAY="0")
            result = subprocess.run(command, capture_output=True, text=True, cwd=ROOT, env=env)
            self.assertEqual(result.returncode, 0, result.stderr)
            expected = (self.folder / f"{device}.wav").read_bytes()[44:]
            self.assertTrue(any(expected))
            data = raw.read_bytes()
            at = data.find(expected)
            self.assertGreaterEqual(at, 0, device)
            self.assertFalse(any(data[:at]) or any(data[at + len(expected):]), device)

        # The ms from main's menu to the next one, wrong keys typed between.
        def between(keys, driver, **more):
            command, env = self.krynn(*GAME, "--sound", "off", "--log", "--log-times", "--keys",
                                      keys, driver=driver, **more)
            process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
                                       text=True, cwd=ROOT, env=env)
            times = []
            for line in process.stderr:
                if " menu: " in line:
                    times.append(int(line.split()[0]))
                if len(times) == 2:
                    break
            process.kill()  # the disk writer would sleep on
            process.stderr.close()
            process.wait()
            self.assertEqual(len(times), 2)
            return times[1] - times[0]
        self.assertGreaterEqual(between(r"\k\ezzzzP\e", "dummy"), 4 * 69)
        # A device that takes no sound (the disk writer asleep after its first buffer): one wait is
        # given up after 5 s, and the keys after it are not held.
        late = between(r"\k\ezzzP\e", "disk", SDL_DISKAUDIOFILE=str(raw),
                       SDL_DISKAUDIODELAY="600000")
        self.assertGreaterEqual(late, 4900)
        self.assertLess(late, 9000)

    def test_front_end(self):
        # krynn plays the title and the camp's menu in 256 colours, its
        # frames eclplay's, with the game's own mouse cursor (the shield).
        if not (BUILD / "krynn").exists():
            self.skipTest("no build/krynn (SDL2)")
        shots = self.folder / "krynn"
        env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        result = subprocess.run([str(BUILD / "krynn"), *GAME, "--no-delay", "--shots",
                                 str(shots), "--keys", r"\k\ePEY"], capture_output=True,
                                text=True, cwd=ROOT, env=env)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(digest(shots / "002.bmp", [POINTER]),
                         "efb0b5e394057e108ead812d71070c16")
        self.assertNotEqual(digest(shots / "002.bmp"), "1d62a33cf8633397f4f43349f89fe0fe")
        mine = self.folder / "eclplay"
        self.play("--start-menu", "--mouse", "--shots", mine, "--keys", r"\k\ePEY", ASSETS)
        self.assertEqual(digest(shots / "002.bmp"), digest(mine / "002.bmp"))

    def test_menus(self):
        # VERTICAL MENU (1bdb:1f25): Up wraps to the last, Down back to the
        # first, others beep, Return selects (block 18's "WHO SENT YOU?").
        shots = self.folder / "vertical"
        result = self.play("--set", "22=1", "--start", "83fb", "--shots", shots, "--keys",
                           r"\^\vx\r", ASSETS, 18)
        self.assertIn("choice: 0", result.stdout.splitlines())
        self.assertEqual(digest(shots / "001.bmp"), "0b0ce6b58c9acf368b0b24b808c619f5")
        result = self.play("--set", "22=1", "--start", "83fb", "--keys", r"\v\v\e", ASSETS,
                           18)
        self.assertIn("choice: 2", result.stdout.splitlines())  # Escape keeps it
        # INPUT NUMBER (6c70:2e7c): typed, Backspace, Return; block 1's
        # developers' menu goes to the block typed.
        shots = self.folder / "input"
        result = self.play("--set", "22=1", "--start", "842d", "--shots", shots, "--keys",
                           r"1x\b4\r", ASSETS, 1)
        self.assertIn("input: 14", result.stdout.splitlines())
        self.assertEqual(digest(shots / "002.bmp"), "de5ab1aa892c78efecc6d92498472aa0")

    def test_main_menu_keys(self):
        # Escape at main's menu is Play (1bdb:06c6's filter gives 0x1b,
        # which 5ebd:00ef takes as anything but Demo and Quit), after a
        # demonstration too; an extended key at the title ends it (6523:000c
        # gives its code's low byte, not Space).
        alone = ("menu: Create Character Delete Character Add Character Load Saved Game "
                 "Exit From Game")
        for keys, before in ((r"\k\e\eEY", ["music: 32", "menu: Play Demo Quit", "choice: 27",
                                             "music: 255"]),
                             (r"\k\eD\k\e\eEY", ["music: 32", "menu: Play Demo Quit",
                                                   "choice: 1", "menu: Play Demo Quit",
                                                   "choice: 27", "music: 255"])):
            result = self.play("--start-menu", "--keys", keys, ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.splitlines(),
                             before + [alone, "choice: 11", "(quit to DOS)"])
        result = self.play("--start-menu", "--keys", r"\k\^\kQ", ASSETS)
        self.assertEqual(result.stdout.splitlines(),
                         ["music: 32", "menu: Play Demo Quit", "choice: 2", "(quit to DOS)"])

    def test_input(self):
        # INPUT NUMBER as 2d84:000b reads it: up to the first other
        # character, 16 bits, empty 0; a negative one asked again.
        for keys, number in ((r"12x\r", "12"), (r"70000\r", "4464"), (r"\r", "0"),
                             (r"-5\r7\r", "7"), (r"10h\r", "16"), (r" 12\r", "12")):
            result = self.play("--set", "22=1", "--start", "842d", "--keys", keys, ASSETS, 1)
            self.assertEqual([l for l in result.stdout.splitlines() if l.startswith("input")],
                             [f"input: {number}"], keys)
        # INPUT STRING (6c70:2ec8): upper case, 35 at most, " " for none,
        # stored on Escape too; then block 1's FIND NPC stops.
        for keys, text in ((r"ab\r", "AB"), (r"ab\e", "AB"), (r"\r", " "),
                           ("x" * 40 + r"\r", "X" * 35)):
            result = self.play("--set", "22=1", "--start", "9bfd", "--keys", keys, ASSETS, 1)
            self.assertIn(f"input: {text}", result.stdout.splitlines(), keys)

    def vertical(self, keys, *more, number=False):
        """A VERTICAL MENU of six items (I0-I5, from string variables) with
        an empty prompt: four rows (18-21), so that it scrolls. NUMBER makes
        the first item the immediate 7 (its type 0), the rest as before."""
        items = [0x300 + 0x10 * i for i in range(6)]
        code = [0x15, 0x01, 0xBF, 0x00, 0x81, 0x00, 0x02, 0x00, len(items)]
        for i, a in enumerate(items):
            code += [0x00, 7] if number and i == 0 else [0x81, a & 0xFF, a >> 8]
        code.append(0)
        sets = [(0x8014 + i, b) for i, b in enumerate(code)]
        for i, a in enumerate(items):
            sets += [(a, ord("I")), (a + 1, ord(str(i)))]
        args = [x for a, b in sets for x in ("--set", f"{a:x}={b:x}")]
        return self.play("--start", "8014", *args, *more, "--keys", keys, ASSETS, 4)

    def test_vertical_scrolls(self):
        # Down past the rows scrolls; PgUp the top row shown, then a page;
        # PgDn the bottom one, then a page; End wraps (1b05:0664).
        def choice(keys, *more):
            result = self.vertical(keys, *more)
            return [l for l in result.stdout.splitlines() if l.startswith("choice")]
        self.assertEqual(choice(r"\v\v\v\v\v\r"), ["choice: 5"])
        self.assertEqual(choice(r"\v\v\v\v\v\#49\r"), ["choice: 2"])  # top shown: 2
        self.assertEqual(choice(r"\v\v\v\v\v\#49\#49\r"), ["choice: 0"])
        self.assertEqual(choice(r"\#51\r"), ["choice: 3"])
        self.assertEqual(choice(r"\#51\#51\r"), ["choice: 5"])
        self.assertEqual(choice(r"\#47\r"), ["choice: 5"])  # Home: up, wrapping
        shots = self.folder / "scroll"
        self.vertical(r"\v\v\v\v\v\r", "--shots", shots)
        top, bottom = pixels(shots / "000.bmp"), pixels(shots / "005.bmp")
        self.assertNotEqual(top, bottom)
        # Clicks: a row makes it current, a click on the current one or on
        # Select takes it.
        self.assertEqual(choice(r"\m20,152,1.\m20,152,1.", "--mouse"), ["choice: 1"])
        self.assertEqual(choice(r"\m20,160,1.\m20,190,1.", "--mouse"), ["choice: 2"])

    def test_vertical_store_takes_the_first_items_width(self):
        # The choice is stored as wide as the first item (1bdb's 6c70:1e91
        # reads DS:b216, the first item's type): a number first makes a
        # byte store, which leaves the byte after the header variable (0xc0)
        # as it was; strings first make a word, clearing it.
        for number, after in ((True, 0x55), (False, 0)):
            varfile = self.folder / f"vars{number}"
            result = self.vertical(r"\v\r", "--set", "c0=55", "--vars", varfile,
                                   number=number)
            self.assertIn("choice: 1", result.stdout.splitlines())
            variables = varfile.read_bytes()
            self.assertEqual(variables[0xBF - 1], 1)
            self.assertEqual(variables[0xC0 - 1], after, number)

    def test_bar_clicks(self):
        # A click on a HORIZONTAL MENU's button (block 1's jumper: START at
        # x 64) and on ASK MENU's (its "what do you do?": WORKING at 48).
        result = self.play("--set", "22=1", "--mouse", "--keys", r"\m70,190,1.", ASSETS, 1)
        self.assertIn("choice: 1", result.stdout.splitlines())
        result = self.play("--set", "22=1", "--mouse", "--start", "9ac8", "--keys",
                           r"\m60,190,1.", ASSETS, 1)
        self.assertIn("menu: ~AM I ~WORKING", result.stdout.splitlines())
        self.assertIn("choice: 1", result.stdout.splitlines())

    def test_big_pictures(self):
        # The overland (block 5's PICTURE [3e], BIGPIC 240: 63ae:0321), in
        # mode 3 (its SAVE 0 [0022] from 3D) with the party's place (ALWAYS
        # 29 past 0x25, 0x26: 7065:0011), and the ending (block 60's
        # PROGRAM 1: 6523:03cb, FINAL.TLB).
        bmp = self.folder / "overland.bmp"
        self.play("--set", "22=1", "--set", "16=5", "--set", "3e=f0", "--set", "25=a", "--set",
                  "26=5", "--screen", bmp, ASSETS, 5)
        self.assertEqual(digest(bmp), "fb0bc519ce58e409de84eb27643172c7")
        shots = self.folder / "ending"
        result = self.play("--start", "9c43", "--shots", shots, "--keys", r"\r\r\r", ASSETS,
                           60)
        self.assertIn("music: 39", result.stdout.splitlines())
        self.assertEqual(digest(shots / "002.bmp"), "bdf98d9fcd66eacd24be5012005941fd")

    def test_animation(self):
        # CALL [0003] (5f07:0aba): the frame drawn, record 1 and over it the
        # frame's record past frame 0, then the next; past the last, the
        # loop's first: 0 for picture 0x17 (records 1-3), 1 for 0x46
        # (63ae:0262). Block 4's code from 8014 written: PICTURE, CALLs, EXIT.
        def screen(picture, calls):
            code = [0x0E, 0, picture] + [0x2D, 1, 3, 0] * calls + [0]
            sets = [a for i, b in enumerate(code) for a in ("--set", f"{0x8014 + i:x}={b:x}")]
            bmp = self.folder / f"anim-{picture}-{calls}.bmp"
            result = self.play("--start", "8014", *sets, "--screen", bmp, ASSETS, 4)
            self.assertEqual(result.returncode, 0, result.stderr)
            return digest(bmp)
        for picture, back in ((0x17, 1), (0x46, 2)):
            shots = [screen(picture, n) for n in range(5)]
            self.assertEqual(shots[1], shots[0])  # frame 0: record 1 alone
            self.assertEqual(len({shots[1], shots[2], shots[3]}), 3)
            self.assertEqual(shots[4], shots[back])

    def test_screens_and_views(self):
        # The first screen (block 4: Palanthas' picture and text), block 1's
        # jumper and block 14's arrival in the sea (wall sets 13, 14, 11),
        # and block 18's corridor (its night's backdrop) facing each way.
        shots = self.folder / "first"
        self.play("--set", "22=1", "--set", "1fa=2", "--set", "1fb=2", "--set", "1fc=2",
                  "--shots", shots, "--keys", r"\r", ASSETS, 4)
        self.assertEqual(digest(shots / "000.bmp", [POINTER, PARTY]),
                         "9d526387beb5bd73959dc1e057393688")
        shots = self.folder / "jumper"
        self.play("--set", "22=1", "--shots", shots, "--keys", r"D\r", ASSETS, 1)
        self.assertEqual(digest(shots / "000.bmp", [POINTER, PARTY]),
                         "57cf38dc7bbff0f3a8b5cddb718083a7")
        self.assertEqual(digest(shots / "001.bmp", [POINTER, PARTY]),
                         "0094edc0b3181d061086a056bf2785c5")
        views = {}
        for facing in (0, 1, 2, 3):
            bmp = self.folder / f"hizden-{facing}.bmp"
            self.play("--start", "8065", "--set", "34=6", "--set", "35=d", "--set",
                      f"11={facing}", "--set", "22=1", "--set", "16=1", "--screen", bmp,
                      ASSETS, 18)
            views[facing] = digest(bmp)
        # (CALL 1 draws the status too, 6c70:1685: the square and the time.)
        self.assertEqual(views, {0: "0a976746efa49e955e574a615bf329e6",
                                 1: "9a90511dc44cb98068119db80de00bc4",
                                 2: "584012cb6e5b8a267d80151b2452911b",
                                 3: "78ee9900f8cefeea87b261916a58febd"})

    def test_lost_party_view(self):
        # A lost party leaves the view black: block 18's corridor (LOAD FILES at 8065), then
        # COMBAT with no party and no monsters (0593 keeps DS:b7a7: the lost party, 1460, its
        # continue prompt answered) and COMBAT's ending redraws the screen in mode 4 (177e:1b5d),
        # whose view (5e22:0000) draws nothing while DS:b7a7 is set (5e22:0000-0005).
        bmp, state = self.folder / "lost-view.bmp", self.folder / "lost-view.state"
        result = self.play("--start", "8065", "--set", "806a=24", "--set", "806b=0", "--set",
                           "34=6", "--set", "35=d", "--set", "22=1", "--set", "16=1", "--keys",
                           r"\r", "--state", state, "--screen", bmp, ASSETS, 18)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("b7a7 1", state.read_text().splitlines())
        self.assertIn("mode 4", state.read_text().splitlines())
        data = pixels(bmp)
        view = {data[3 * (320 * y + x):][:3] for y in range(24, 112) for x in range(24, 112)}
        self.assertEqual(view, {bytes(3)})

    def test_saved_game(self):
        # Load Saved Game, Tdqk, A: SAVE/SAVGAMA.QSV (604b:2e87, 28f8) and
        # the camp with its party; Down; View (86b8:0b0c) and Exit; Begin
        # Adventuring, the copy protection passed over, block 4's first
        # text with the party's list and the status. The screens are the
        # original's (dqk_party), its cursor too (--mouse).
        shots = self.folder / "loaded"
        result = self.play("--start-menu", "--mouse", "--shots", shots, "--keys",
                           r"\k\ePLTA\vV\eB", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        party = ("menu: Create Character Delete Character Modify Character View Character "
                 "Remove Character Load Saved Game Save Current Game Begin Adventuring "
                 "Exit From Game")
        lines = result.stdout.splitlines()
        self.assertEqual(lines[6:17], ["menu: Tdqk Dkk Exit", "choice: 0", "menu: A",
                                       "choice: 0", party, party, "choice: 5",
                                       "menu: Items Trade Drop Exit", "choice: 7", party,
                                       "choice: 10"])
        self.assertEqual(lines[17], "protection: the journal's word, passed over "
                         "(dqk 65cc:008b)")
        self.assertEqual(digest(shots / "005.bmp"), "31f954e7a44fbb5e834220525b0c98e5")
        self.assertEqual(digest(shots / "007.bmp"), "d0577b581dae6c184f892c088927a6a7")
        self.assertEqual(digest(shots / "009.bmp"), "3b674649f17f2d0b8e5eaa1fe11117ca")

    def test_new_party_to_a_lost_battle(self):
        # dqk_play's newgame flow up to its battle's end, typed from the title with RandSeed set once: a new party of
        # the six saved characters, Palanthas, Caergoth, the three dragons (block 4 at 8b54) and the party lost.
        # --reads gives the state at each key wait. The lost party's words are typed, a draw a letter (DS:ae65, set
        # again by the battle's end, 5045:0781), and main's camp after it keeps the block's frame colours: a new
        # game's clear of variable 0x3a does not set them (64b2:0500). Seeds and screens are the original's.
        saves, reads, shots = (self.folder / name for name in ("saves", "reads", "shots"))
        saves.mkdir()
        reads.mkdir()
        for name in (ASSETS / "SAVE").iterdir():
            (saves / name.name).write_bytes(name.read_bytes())
        keys = (r"\k\ePAT\r\v\r\v\r\v\r\v\r\v\rVE\^B\r\r\rBDTTLI\rVI\v\r\eEMD\eERHHAREET\vVE\^H\v\v\rN\eEYSB"
                r"\v\v\v\v\v\r\eVI\v\v\v\eEEH\v\vVEBP\r\r\r\r\rL\r\r\^\^\^\^\^\^\^\^\^\^\>\^\^\^\>\^\^\<\^\^\^\^\>"
                r"\^\>\^\r\>\>\^\>\^\>\^\rV\eU\eANT\v\v\vDANE\eGANE\e\^\^\>BSFE\@q\r")
        result = self.play("--start-menu", "--seed", 105927430, "--mouse", "--still", "--saves", saves,
                           "--reads", reads, "--shots", shots, "--keys", keys, ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines()[-1], "(out of keys in the start menu)")
        # The song's stop before each camp from main (5ebd:025e, 0331): the first, and the lost party's.
        self.assertEqual(result.stdout.splitlines().count("music: 255"), 2)
        lines = [line.split() for line in (reads / "reads.txt").read_text().splitlines()]
        self.assertEqual(len(lines), 156)
        # number, shot, block, address, facing, x, y, round, turn: WALKER's first turn, the words, the camp
        self.assertEqual(lines[127], ["127", "128", "4", "8c20", "0", "9", "8", "0", "1"])
        self.assertTrue((reads / "127.field").exists() and (reads / "127.blocks").exists())
        self.assertFalse((reads / "154.field").exists())
        self.assertEqual((reads / "154.state").read_text().splitlines()[:2], ["mode 6", "seed 55a167d7"])
        self.assertEqual(digest(shots / "155.bmp"), "0f48e113ead883f72fb9738624ca7d2d")
        self.assertEqual((reads / "155.state").read_text().splitlines()[0], "mode 0")
        self.assertEqual((reads / "155.vars").stat().st_size, 0x400)
        self.assertEqual(digest(shots / "156.bmp"), "feef44d4177828d2233e900decf15259")

    # The adventure's menu (part 52b): a saved game in 3D, block 1 replaced by a test block that shows the view
    # and ends; Return is its PRESS KEY's.
    CAMP = ("menu: Create Character Delete Character Modify Character View Character Remove Character "
            "Load Saved Game Save Current Game Begin Adventuring Exit From Game")
    NO_PARTY = "menu: Create Character Delete Character Add Character Load Saved Game Exit From Game"

    def menu52(self, name, keys, body=None, start_menu=True, block=1, fallen=False, variables=(),
               loaded=True, members=None, shots=False):
        """eclplay's run from saved game A changed: its block, 3D, the variables; body adds the test block's ops
        (None: the shipped block). loaded False: the block entered by a new game's lone member instead. members:
        the characters' bytes changed, {index: {offset: byte}}. shots: the screen at each key read too, with
        a mouse."""
        folder = self.folder / name
        assets = folder / "assets"
        (assets / "DISK3").mkdir(parents=True)
        for entry in ASSETS.iterdir():
            if entry.name == "DISK3":
                for x in entry.iterdir():
                    if x.name != "ECL.GLB":
                        (assets / "DISK3" / x.name).symlink_to(x.resolve())
            elif entry.name != "SAVE":
                (assets / entry.name).symlink_to(entry.resolve())
        glb = ECL.read_bytes()
        if body is not None:
            b = dqkecl.Block()
            b.op("PRESS_KEY")
            b.op("LOAD_FILES", dqkecl.imm(2), dqkecl.imm(1))
            body(b)
            b.op("EXIT")
            glb = hlib.replace(glb, block, dqkecl.assemble(b))
        (assets / "DISK3" / "ECL.GLB").write_bytes(glb)
        saves = folder / "saves"
        saves.mkdir()
        data = bytearray((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        changes = {0x16: block, 0x1A: 0, 0x22: 1, 0x24: 1}
        changes.update(variables)
        for address, value in changes.items():
            data[address - 1] = value
        if fallen:  # no member stands: the status 2, not active
            for at, _ in characters(data):
                data[at + 0x64], data[at + 0x65], data[at + 0x18B] = 2, 0, 0
        for index, changed in (members or {}).items():
            for offset, value in changed.items():
                data[characters(data)[index][0] + offset] = value
        (saves / "SAVGAMA.QSV").write_bytes(bytes(data))
        (saves / "BALTHIRN.QCH").write_bytes((ASSETS / "SAVE" / "BALTHIRN.QCH").read_bytes())
        start = ["--start-menu"] if start_menu else ["--load", saves / "SAVGAMA.QSV", "--play"]
        if not loaded:
            start = ["--character", saves / "BALTHIRN.QCH", "--play", "--set", "22=1", "--set", "24=1"]
        result = self.play(*start, "--saves", saves, "--keys", (r"\k\ePLTAB" if start_menu else "") + keys,
                           "--screen", folder / "end.bmp", "--vars", folder / "vars", "--state",
                           folder / "state", "--records", folder / "records",
                           *(["--shots", folder / "shots", "--mouse"] if shots else []), assets,
                           *([] if loaded else [block]))
        return result, folder

    @staticmethod
    def view_of(bmp):
        data = pixels(bmp)
        return b"".join(data[3 * (320 * y + 24):3 * (320 * y + 112)] for y in range(24, 112))

    @staticmethod
    def colours_of(view):
        return {view[k:k + 3] for k in range(0, len(view), 3)}

    @staticmethod
    def lost_battle(b):
        b.op("CLEARMONSTERS")
        b.op("COMBAT")
        b.op("PRINTCLEAR", dqkecl.text("NOT REACHED"))
        b.op("PRESS_KEY")

    def test_menu52_loaded(self):
        # A game loaded in 3D (block 10 at 5, 5; the bytes past the variables: the place, the modes 4, the wall
        # set) whose entry draws no view has it drawn all the same (5f07:11bb-11da; dqk_area's loaded): the view
        # that turning around and back draws. With mode 3 there (the overland) it is not.
        place = {0x15: 10, 0x13: 10, 0xC6: 10, 0x401: 5, 0x402: 5, 0x403: 0, 0x404: 0, 0x405: 0,
                 0x407: 0, 0x409: 0, 0x40A: 2, 0x40B: 0, 0x40C: 2, 0x40D: 0}
        views = {}
        for name, mode, keys in (("entry", 4, ""), ("turned", 4, r"\v\v"), ("overland", 3, "")):
            result, folder = self.menu52(name, keys, block=10, start_menu=False,
                                         variables={**place, 0x406: mode, 0x408: mode,
                                                    **({0x22: 0, 0x3E: 0xF0} if mode == 3 else {})})
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(f"mode {mode}", (folder / "state").read_text().splitlines())
            views[name] = self.view_of(folder / "end.bmp")
        self.assertGreater(len(self.colours_of(views["entry"])), 4)
        self.assertEqual(views["entry"], views["turned"])
        self.assertNotEqual(views["entry"], views["overland"])
        # A block entered with no game loaded: as before, no view but the script's.
        for name, loaded in (("saved", True), ("new", False)):
            result, folder = self.menu52(name, r"\r", lambda b: None, start_menu=False, loaded=loaded)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("mode 4", (folder / "state").read_text().splitlines())
            views[name] = self.view_of(folder / "end.bmp")
        self.assertEqual(self.colours_of(views["new"]), {bytes(3)})
        self.assertNotEqual(self.colours_of(views["saved"]), {bytes(3)})

    def test_menu52_lost_battle(self):
        # A battle lost in the block's entry ends the script (5f07:0fcb) and the adventure's menu waits once more
        # over the empty list (5f07:11f3). Inv, Area, Cast, View, Search and a turn stay in it; the keys out
        # there, the run ends without main's new game.
        result, _ = self.menu52("stays", r"\r\riaacvss\v\>", self.lost_battle, fallen=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("NOT REACHED", result.stdout)
        self.assertIn("message: Empty!", result.stdout.splitlines())
        self.assertEqual(result.stdout.splitlines().count(self.NO_PARTY), 1)  # the start menu's, before Load
        self.assertTrue(result.stdout.splitlines()[-1].startswith("(out of keys in block 1"), result.stdout)
        # Encamp, a step (Up) and Look end it: main makes a new game and takes the camp from main
        # (5ebd:039b, 64b2:04ec), which has no party.
        for name, key in (("encamp", "e"), ("step", r"\^"), ("look", "l")):
            result, folder = self.menu52(name, r"\r\r" + key, self.lost_battle, fallen=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.splitlines().count(self.NO_PARTY), 2, name)
            self.assertNotIn("NOT REACHED", result.stdout)
            variables = (folder / "vars").read_bytes()
            self.assertEqual((variables[0x20 - 1], variables[0x16 - 1]), (0, 0))
            self.assertIn("b7a7 0", (folder / "state").read_text().splitlines())
        # Lost in Look's script (the location vector), the loop ends with no menu more (5f07:126c, 132e).
        def look(b):
            b.op("EXIT")
            b.label("vector1")
            self.lost_battle(b)
        result, _ = self.menu52("in-look", r"\rl\r", look, fallen=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertEqual(lines.count(self.NO_PARTY), 2, lines)
        self.assertEqual(sum(line.startswith("menu: Area Cast") for line in lines), 1, lines)
        # A member added there and Begin: the copy protection is asked again (5ebd:00ef) and the new game's
        # block 4 begins.
        result, _ = self.menu52("begun", r"\r\re" + r"ATA\eB", self.lost_battle, fallen=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertEqual(sum(line.startswith("protection:") for line in lines), 2, lines)
        self.assertTrue(any(line.startswith("print: YOU ARRIVE IN PALANTHAS") for line in lines), lines)

    def test_menu52_script_menu_picks_a_member(self):
        # A script's menu moves the selected member with Down, End, Up and Home, wrapping, and asks again
        # (6c70:0ec2-0f06); Left and Escape only ask again, and so do all of them on the overland and with variable 0x22 not 1. WHO's
        # list moves the selected member itself with each key (6c70:304d). dqk_play's walk under the sea.
        def ask(b):
            b.op("HORIZONTAL_MENU", dqkecl.var(0x100), dqkecl.imm(2), dqkecl.text("GO"), dqkecl.text("STAY"))
            b.op("ASK_MENU", dqkecl.var(0x100), dqkecl.imm(2), dqkecl.text("GO"), dqkecl.text("STAY"))

        def outside(value):
            def body(b):
                b.op("SAVE", dqkecl.imm(value), dqkecl.var(0x22))
                ask(b)
            return body

        def who(b):
            b.op("WHO", dqkecl.text("WHO?"))

        for name, keys, body, selected in (
                ("none", r"\r", ask, 0), ("down", r"\r\v", ask, 1), ("up", r"\r\^", ask, 5),
                ("around", r"\r\^\v\v", ask, 1), ("others", r"\r\v\<\e", ask, 1),
                ("ask", r"\r\vg\v", ask, 2), ("overland", r"\r\v", outside(0), 0),
                ("other", r"\r\v", outside(2), 0),
                ("who", r"\r\v\v", who, 2)):
            result, folder = self.menu52(name, keys, body)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue(result.stdout.splitlines()[-1].startswith("(out of keys in block 1"), result.stdout)
            self.assertIn(f"selected {selected}", (folder / "state").read_text().splitlines(), name)

    def test_menu52_any_key_draws_the_list_again(self):
        # A script's LOAD CHARACTER before its CLEAR BOX leaves another member's name bright at its end (block 26's
        # hunger). In the adventure's menu a key that does nothing there (Alt-Q) draws the list again (6fea:05f2); in
        # a script's menu it only draws the selected member's row (6c70:0eda-0f06).
        def loaded(b):
            b.op("LOAD_CHARACTER", dqkecl.imm(5))
            b.op("CLEAR_BOX")

        def asked(b):
            loaded(b)
            b.op("LOAD_CHARACTER", dqkecl.imm(0))
            b.op("HORIZONTAL_MENU", dqkecl.var(0x100), dqkecl.imm(2), dqkecl.text("GO"), dqkecl.text("STAY"))

        def bright(bmp):
            data = pixels(bmp)
            rows = [data[3 * (320 * y + 136):3 * (320 * y + 256)] for y in range(32, 80)]
            cyan = bytes((0xFF, 0xFF, 0x55))
            return [k for k in range(6) if any(row[i:i + 3] in (cyan, cyan[::-1])
                                               for row in rows[8 * k:8 * k + 8] for i in range(0, len(row), 3))]

        for name, keys, body, expected in (
                ("left", r"\r", loaded, [5]), ("alt-q", r"\r\@q", loaded, [0]), ("down", r"\r\v", asked, [1, 5]),
                ("menu", r"\r", asked, [5]), ("menu-alt-q", r"\r\@q", asked, [0, 5]),
                ("menu-escape", r"\r\e", asked, [5])):
            result, folder = self.menu52(name, keys, body)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(bright(folder / "end.bmp"), expected, name)

    def test_menu52_moving_picture_leaves_the_frame_whole(self):
        # A picture whose loop does not go back to its first frame (0x87) and which moves in a menu is drawn over
        # the view's frame: the next picture, or the view, draws the frame and its lamps again (20b2:022c, DS:58ca).
        # Block 15's journey from the DARGONESTI's city (PICTURE 135, then 239), in one of dqk_play's walks.
        def shown(*pictures):
            def body(b):
                for n in pictures:
                    b.op("PICTURE", dqkecl.imm(n))
                    b.op("PRESS_KEY")
            return body

        def border(bmp):
            data = pixels(bmp)
            return b"".join(data[3 * (320 * y + 8):3 * (320 * y + 128)] for y in range(112, 128))

        for last in (239, 255):
            ends = {}
            for name, pictures in (("moved", (135, last)), ("alone", (239, last))):
                result, folder = self.menu52(f"{name}{last}", r"\r\r", shown(*pictures))
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertTrue(result.stdout.splitlines()[-1].startswith("(out of keys in block 1"), result.stdout)
                ends[name] = border(folder / "end.bmp")
            self.assertEqual(ends["moved"], ends["alone"], last)

    # Part 53c's review: what its random walks beside the original found.
    def draws53(self, before, after):
        """RandSeed's draws from one run's --state to another's."""
        seeds = [int((folder / "state").read_text().splitlines()[1].split()[1], 16) for folder in (before, after)]
        for count in range(100):
            if seeds[0] == seeds[1]:
                return count
            seeds[0] = (seeds[0] * 0x6D25 + 1) % (1 << 32)
        return None

    def test_walk53_trade_ends_at_an_exit_before_any_coin(self):
        # View's Trade: Exit from "select type of coin " ends it (86b8:2bb8's byte is set by nothing before), but
        # once an amount was asked and coins are left it asks "trade to? " again. "Overloaded" is on the bar for the
        # speed's wait and then the speed's pause (1a62:0960, 0949): two draws, where a trade makes none.
        members = {0: {0x4C: 200, 0x4D: 0}}  # ROLAND: 200 steel
        rich = {0: {0x4C: 0x60, 0x4D: 0xEA}}  # 60000: more than TIMASALIN can carry
        select, sheet = "menu: Select Exit", "menu: Items Trade Drop Exit"
        folders = {}
        for name, keys, who, picks, last in (
                ("exit", r"\rVT\vSE", members, 1, sheet), ("escape", r"\rVT\vS\e", members, 1, sheet),
                ("amount", r"\rVT\vS\r5", members, 1, select), ("traded", r"\rVT\vS\r5\r", members, 1, select),
                ("again", r"\rVT\vS\r5\rE", members, 2, select), ("out", r"\rVT\vS\r5\rEE", members, 2, sheet),
                ("asked", r"\rVT\vS\r60000", rich, 1, select), ("heavy", r"\rVT\vS\r60000\r", rich, 1, select)):
            result, folders[name] = self.menu52(name, keys, self.shown53, members=who)
            self.assertEqual(result.returncode, 0, result.stderr)
            lines = [line for line in result.stdout.splitlines() if not line.startswith(("choice", "message"))]
            self.assertEqual(lines[-2], last, name)
            self.assertEqual("message: Overloaded" in result.stdout, name == "heavy", name)
        self.assertEqual(self.draws53(folders["amount"], folders["traded"]), 0)
        self.assertEqual(self.draws53(folders["asked"], folders["heavy"]), 2)
        names = {name: self.view_of(folders[name] / "end.bmp") for name in ("traded", "again", "exit", "out")}
        self.assertNotEqual(names["traded"], names["again"])  # the sheet, and the adventure's screen under "trade to? "
        self.assertEqual(names["exit"], names["traded"])
        self.assertEqual(names["out"], names["exit"])

    @staticmethod
    def shown53(b):
        b.op("CLEAR_BOX")

    def test_walk53_new_file_name_is_the_fields_prompt(self):
        # Remove (BALTHIR, whose .QCH is there): No asks "New file name:" in the field itself (604b:24ed), black on
        # grey, 15 characters at most: the caret starts at cell 16 and a 16th character changes nothing.
        def row(name, keys):
            result, folder = self.menu52(name, r"\r\v\v\vRN" + keys, self.hall, start_menu=False, shots=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            data = pixels(max((folder / "shots").iterdir()))
            return [[data[3 * (320 * y + x):3 * (320 * y + x) + 3] for y in range(189, 197) for x in range(8 * c, 8 * c + 8)]
                    for c in range(1, 39)]
        black, asked = bytes(3), row("asked", "")
        self.assertEqual([c + 1 for c, cell in enumerate(asked) if set(cell) == {black}], [16])
        self.assertTrue(all(len(set(asked[c])) == 2 and black in asked[c] for c in range(14) if c not in (3, 8)))
        self.assertEqual(row("most", "A" * 15), row("more", "A" * 16))
        self.assertNotEqual(row("fewer", "A" * 14), row("most-again", "A" * 15))

    def test_walk53_drop_says_it_from_the_left(self):
        # Items' Drop clears its two rows and starts at their first cell (86b8:15d7: the clear argument is 1), where
        # the last text ended there too: the question a second time looks as it did the first.
        rows = []
        for name, keys in (("once", r"\rVI\v\v\v\rD"), ("twice", r"\rVI\v\v\v\rDND")):
            result, folder = self.menu52(name, keys, self.shown53)
            self.assertEqual(result.returncode, 0, result.stderr)
            data = pixels(folder / "end.bmp")
            rows.append(data[3 * 320 * 16:3 * 320 * 32] + data[3 * 320 * 165:])
        self.assertEqual(rows[0], rows[1])

    def test_walk53_vault_trade_starts_on_nobody(self):
        # The vault's Items' Trade opens its list on the member last given to (DS:c3eb), which only View sets: before
        # any View no row is bright, and Select gives nothing; Up goes to the last member (86b8:3cb6), a click to its
        # row's. After a View it opens on the member viewed.
        def vault(b):
            b.op("CLEARMONSTERS")
            b.op("SAVE", dqkecl.imm(1), dqkecl.var(0x31))
            b.op("COMBAT")

        def bright(bmp):
            data = pixels(bmp)
            rows = [data[3 * (320 * y + 136):3 * (320 * y + 256)] for y in range(32, 80)]
            cyan = bytes((0xFF, 0xFF, 0x55))
            return [k for k in range(6) if any(row[i:i + 3] in (cyan, cyan[::-1])
                                               for row in rows[8 * k:8 * k + 8] for i in range(0, len(row), 3))]

        items = "menu: Rdy Trade Deposit Halve Join Exit"
        for name, keys, expected in (("first", r"\rI\v\v\v\rT", []), ("up", r"\rI\v\v\v\rT\^", [5]),
                                     ("click", r"\rI\v\v\v\rT\m270,52,1.", [2]),
                                     ("viewed", r"\rVEI\v\v\v\rT", [0])):
            result, folder = self.menu52(name, keys, vault, shots=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(bright(max((folder / "shots").iterdir())), expected, name)
        for name, keys, given in (("nobody", r"\rI\v\v\v\rTS", False), ("last", r"\rI\v\v\v\rT\^S", True)):
            result, folder = self.menu52(name, keys, vault)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn(items, result.stdout.splitlines()[-3:], name)
            listed = result.stdout.splitlines()[-6:]
            self.assertEqual(sum("Solamnic Plate" in line for line in listed), 0 if given else 1, name)

    def test_walk53_newecl_from_a_loaded_games_block(self):
        # A saved game's block keeps its variables 0x97-0xc8 as it is entered; a NEWECL there clears them for the
        # next block (6c70:1dc1 clears DS:b1ed before 6c70:0001).
        def on(b):
            b.op("NEWECL", dqkecl.imm(4))
        for name, body, kept in (("stays", self.shown53, 7), ("moves", on, 0)):
            result, folder = self.menu52(name, r"\r", body, variables={0xBF: 7})
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual((folder / "vars").read_bytes()[0xBF - 1], kept, name)

    def test_menu52_area_off(self):
        # Area's map goes off with a script's store to variable 0x1a that is not 0, the view drawn at once
        # (6c70:0740-0758: Look's location vector stores it and waits) and with a load (604b:2a10).
        def look(b):
            b.op("EXIT")
            b.label("vector1")
            b.op("SAVE", dqkecl.imm(1), dqkecl.var(0x1A))
            b.op("PRESS_KEY")
            b.op("SAVE", dqkecl.imm(0), dqkecl.var(0x1A))
        views = {}
        for name, keys in (("view", r"\r"), ("map", r"\ra"), ("stored", r"\ral"),
                           ("loaded", r"\ra" + "ely" + "TAB" + r"\r")):
            result, folder = self.menu52(name, keys, look)
            self.assertEqual(result.returncode, 0, result.stderr)
            views[name] = self.view_of(folder / "end.bmp")
        self.assertNotEqual(views["map"], views["view"])
        self.assertEqual(views["stored"], views["view"])
        self.assertEqual(views["loaded"], views["view"])

    # Part 51d: the camp's Icon, an NPC's Remove and the party emptied in PROGRAM 0's camp.
    NPC = {0x9B: 0x80, 0xBD: 117}  # fixtures51.py's npc1
    ALL_NPC = dict.fromkeys(range(6), NPC)

    @staticmethod
    def hall(b):
        b.op("PROGRAM", dqkecl.imm(0))
        b.op("PRINTCLEAR", dqkecl.text("AFTER THE HALL"))
        b.op("PRESS_KEY")

    @staticmethod
    def party_of(folder):
        """Each member's (name, record) in the run's --records."""
        data = (folder / "records").read_bytes()
        records = [data[k:k + 0x19E] for k in range(0, len(data) - 3, 0x19E)]
        return [(r[0x68:0x78].split(b"\0")[0].decode(), r) for r in records]

    @staticmethod
    def files_of(folder):
        return {p.name: p.read_bytes() for p in (folder / "saves").iterdir()}

    def test_roster_npc_removed(self):
        # Remove Character of an NPC (7368:06b2) is Alt's Drop (0ee9): two questions, no file written.
        names = ["ROLAND OF DUST", "TIMASALIN", "'CINDER'", "BALTHIR NOMOON", "ROARK 'CROAKER'", "WALKER KEYS"]
        shipped = (ASSETS / "SAVE" / "SAVGAMA.QSV").stat().st_size
        out = {**self.NPC, 0x18B: 0}
        for name, keys, member, message, left in (
                ("gone", "Ryy", self.NPC, "ROLAND OF DUST bids you farewell.", names[1:]),
                ("dumped", "Ryy", out, "You dump ROLAND OF DUST out back.", names[1:]),
                ("no", "Rn", self.NPC, "ROLAND OF DUST breathes a sigh of relief.", names),
                ("unsure", "Ryn", self.NPC, "ROLAND OF DUST breathes a sigh of relief.", names)):
            result, folder = self.menu52(name, r"\r" + keys, self.hall, start_menu=False, members={0: member})
            self.assertEqual(result.returncode, 0, result.stderr)
            lines = result.stdout.splitlines()
            self.assertEqual([x for x in lines if x.startswith("message: ")], ["message: " + message], name)
            self.assertEqual([n for n, _ in self.party_of(folder)], left, name)
            self.assertEqual((folder / "vars").read_bytes()[0x20 - 1], len(left), name)
            self.assertFalse([x for x in lines if x.startswith("save: ")], name)
            files = self.files_of(folder)
            self.assertEqual(sorted(files), ["BALTHIRN.QCH", "SAVGAMA.QSV"], name)
            self.assertEqual(len(files["SAVGAMA.QSV"]), shipped, name)
            self.assertEqual(files["BALTHIRN.QCH"], (ASSETS / "SAVE" / "BALTHIRN.QCH").read_bytes(), name)
            self.assertEqual(lines.count(self.NO_PARTY), 0, name)

    def test_roster_emptied(self):
        # The party emptied in PROGRAM 0's camp (7368:06dc sets DS:b7a7), from the start menu: the camp's menu
        # goes on with no party.
        def run(name, keys):
            result, folder = self.menu52(name, r"\r" + "Ryy" * 6 + keys, self.hall, members=self.ALL_NPC)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertNotIn("not yet", result.stdout + result.stderr)
            self.assertNotIn("AFTER THE HALL", result.stdout)  # the script goes no further (5f07:0fc4)
            state = dict(x.split(" ", 1) for x in (folder / "state").read_text().splitlines() if " " in x)
            return result.stdout.splitlines(), folder, state

        def protections(lines):
            return sum(x.startswith("protection:") for x in lines)
        lines, folder, state = run("empty", "")
        emptied = state["seed"]
        self.assertEqual((lines.count(self.NO_PARTY), state["mode"]), (2, "0"))  # the start menu's, and the hall's
        self.assertEqual(self.party_of(folder), [])
        # A member added and Begin: the adventure's menu waits once (5f07:11f3); Look ends it, the member is
        # freed (5f07:1338) and main makes a new game and takes the camp from main (5ebd:039b), no draw.
        lines, folder, state = run("waits", r"ATA\eB")
        self.assertEqual((lines.count(self.NO_PARTY), state["mode"]), (2, "4"))
        self.assertTrue(lines[-2].startswith("menu: Area Cast"), lines[-3:])
        lines, folder, state = run("again", r"ATA\eBl")
        self.assertEqual((lines.count(self.NO_PARTY), lines[-2]), (3, self.NO_PARTY))
        self.assertEqual((state["mode"], state["b7a7"], state["seed"]), ("0", "0", emptied))
        self.assertEqual(self.party_of(folder), [])
        variables = (folder / "vars").read_bytes()
        self.assertEqual((variables[0x20 - 1], variables[0x16 - 1]), (0, 0))
        self.assertEqual(protections(lines), 1)
        # Begin there with a new member asks the copy protection again (5ebd:00ef), and block 4 begins.
        lines, folder, state = run("begun", r"ATA\eBl" + r"ATA\eB")
        self.assertEqual(protections(lines), 2)
        self.assertTrue(any(x.startswith("print: YOU ARRIVE IN PALANTHAS") for x in lines), lines[-5:])
        # Exit From Game in the hall quits, with the party empty or with a member again (asked twice).
        for name, keys in (("quit", "EY"), ("quit-with", r"ATA\eEYY")):
            lines, folder, state = run(name, keys)
            self.assertTrue(lines[-1].startswith("(quit to DOS"), lines[-3:])
            self.assertEqual(protections(lines), 1)
        lines, folder, state = run("stays", r"ATA\eEN")
        self.assertTrue(lines[-1].startswith("(out of keys"), lines[-3:])
        # A load asked after the party was emptied (no question: nobody is selected), or with a member again
        # ("Game not saved. Load anyway? "): saved game A in the camp from main, and Begin asks nothing.
        for name, keys in (("load", "LTA"), ("load-with", r"ATA\eLYTA")):
            lines, folder, state = run(name, keys)
            self.assertEqual((lines.count(self.NO_PARTY), len(self.party_of(folder))), (2, 6), name)
            self.assertTrue(lines[-2].startswith("menu: Create Character Delete Character Modify"), lines[-3:])
            lines, folder, state = run(name + "-begun", keys + "B")
            self.assertEqual((protections(lines), state["b7a7"]), (1, "0"), name)
        # The camp's list keys: Down and End the next member, Up and Home the one before (7368:00e6).
        for name, keys, selected in (("down", r"\v", "1"), ("end", r"\#4F", "1"), ("up", r"\^", "5"),
                                     ("home", r"\#47", "5"), ("around", r"\#47\#4F\#4F", "1")):
            lines, folder, state = run("list-" + name, "LTA" + keys)
            self.assertEqual(state["selected"], selected, name)

    def test_roster_icon(self):
        # Alt's Icon (7070:1da5) in the camp of PROGRAM 9: Done keeps the picked icon and the colour, Exit and
        # Escape the record; an NPC is asked nothing (the same e leaves Alt).
        def camp(b):
            b.op("PROGRAM", dqkecl.imm(9))
        alt = "menu: ~Order ~Drop ~Speed ~Icon ~Level ~Exit"

        def run(name, keys, members=None):
            result, folder = self.menu52(name, r"\ra" + keys, camp, start_menu=False, members=members)
            self.assertEqual(result.returncode, 0, result.stderr)
            return result.stdout.splitlines(), self.party_of(folder)[0][1]
        _, before = run("before", "")
        self.assertEqual((before[0xC4], before[0xC5]), (0, 0))
        for name, keys, icon in (("done", r"i\>d", 1), ("exit", r"i\ve", 0), ("escape", r"i\v\e", 0)):
            lines, after = run(name, keys)
            want = bytearray(before)
            want[0xC4] = icon
            self.assertEqual(after, bytes(want), name)
            self.assertEqual(lines.count(alt), 2, name)
        lines, after = run("npc", "ie", {0: self.NPC})
        self.assertEqual(lines.count(alt), 2)
        self.assertTrue(lines[-2].startswith("menu: View Magic Rest"), lines[-3:])
        self.assertEqual(after[0xC4:0xC6], before[0xC4:0xC6])
        lines, after = run("out", r"i\>")  # the keys out in the picker
        self.assertTrue(lines[-1].startswith("(out of keys"), lines)

    def test_camp_load_from_adventure(self):
        # Encamp's Load (7070:2efe) asks "Game not saved. Load anyway? " (Yes); the run
        # ends (DS:acc4, DS:b7a7) and main takes the camp from main again (5ebd:0331, 1d99:1175
        # with 1): its Load (Yes to its question, Tdqk, A) loads saved game A, and Begin (B)
        # takes the game on from its block (10cd), with no copy protection question (only
        # 5ebd:00ef's Begin asks it).
        start = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        saves = self.folder / "load"
        shutil.copytree(ASSETS / "SAVE", saves)
        result = self.play("--start-menu", "--mouse", "--saves", saves, "--keys",
                           start + "Ely" + "TAB", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("not yet", result.stderr)
        lines = result.stdout.splitlines()
        camp = ("menu: Create Character Delete Character Modify Character View Character "
                "Remove Character Load Saved Game Save Current Game Begin Adventuring "
                "Exit From Game")
        encamp = "menu: View Magic Rest Alt Fix Load Save Exit"
        at = lines.index(encamp)
        self.assertEqual(lines[at:at + 8], [encamp, "choice: 5", "menu: Tdqk Dkk Exit",
                                            "choice: 0", "menu: A", "choice: 0", "music: 255",
                                            camp])
        self.assertEqual(lines[at + 8], "choice: 10")  # Begin: the block's first text next
        self.assertTrue(lines[at + 9].startswith("print: YOU ARRIVE IN PALANTHAS"))
        self.assertEqual(sum(line.startswith("protection:") for line in lines), 1)

    def test_camp_alt(self):
        # The adventure's camp at Caergoth's three steps west: Encamp (e), then Alt
        # (7070:1ce2) with Speed (1bab) Slower, Level (1b15) Champion, Order (19a3)
        # Select, Down (the member moved down), Place, Exit, Drop (7368:0ee9) of the
        # selected member (ROLAND, Yes and Yes: "bids you farewell"), Exit, and the
        # camp's Exit. The menus and choices in the log; the variables after: the speed
        # (0x12, from 4), the party's size (0x20, from 6) and the difficulty (0x27).
        start = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        keys = start + r"Eas" + r"se" + r"lc" + r"os\vped" + r"yye\e"
        saves = self.folder / "saves"
        shutil.copytree(ASSETS / "SAVE", saves)
        varfile = self.folder / "alt.vars"
        result = self.play("--start-menu", "--mouse", "--saves", saves, "--vars", varfile,
                           "--keys", keys, ASSETS)
        self.assertNotIn("not yet", result.stderr)
        lines = result.stdout.splitlines()
        camp = "menu: View Magic Rest Alt Fix Load Save Exit"
        alt = "menu: ~Order ~Drop ~Speed ~Icon ~Level ~Exit"
        self.assertIn(camp, lines)
        at = lines.index(camp)
        self.assertEqual(lines[at:at + 29], [
            camp, "choice: 3",
            alt, "choice: 2",
            "menu: ~Faster ~Slower ~Exit", "choice: 1",
            "menu: ~Faster ~Slower ~Exit", "choice: 2",
            alt, "choice: 4",
            "menu: ~Novice ~Squire ~Veteran ~Adept ~Champion", "choice: 4",
            alt, "choice: 0",
            "menu: ~Select ~Exit", "choice: 0",
            "menu: ~Place ~Exit", "choice: 132",
            "menu: ~Place ~Exit", "choice: 0",
            "menu: ~Select ~Exit", "choice: 1",
            alt, "choice: 1",
            "message: ROLAND OF DUST bids you farewell.",
            alt, "choice: 5",
            camp, "choice: 7"])
        variables = varfile.read_bytes()
        self.assertEqual((variables[0x11], variables[0x1F], variables[0x26]), (5, 5, 5))

    def test_camp_alt_icon(self):
        # The same camp (Encamp, then Alt, 7070:1ce2): Icon (i, 7070:1da5) picks the icon of
        # the selected member, ROLAND: Right (\>) and Done (d); Icon again, Down (\v) and Exit
        # (e), both leaving the picker with the menu again; then Alt's Exit and the camp's Exit.
        # No stop: "not yet" is not in stderr.
        start = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        keys = start + r"Ea" + r"i\>d" + r"i\ve" + r"e" + r"\e"
        saves = self.folder / "icon"
        shutil.copytree(ASSETS / "SAVE", saves)
        result = self.play("--start-menu", "--mouse", "--saves", saves, "--keys", keys, ASSETS)
        self.assertNotIn("not yet", result.stderr)
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        camp = "menu: View Magic Rest Alt Fix Load Save Exit"
        alt = "menu: ~Order ~Drop ~Speed ~Icon ~Level ~Exit"
        at = lines.index(camp)
        # Encamp's Alt, Icon (Done), Icon (Exit), Alt's Exit (5), the camp's Exit (7). The picker's
        # screens are not logged; its record is checked by the DOSBox flow (dqk_roster icon).
        self.assertEqual(lines[at:at + 10], [camp, "choice: 3", alt, "choice: 3", alt,
                                             "choice: 3", alt, "choice: 5", camp, "choice: 7"])

    def camp_alt_saves(self, name="alt", speed=None):
        """SAVE copied, saved game A's variable 0x12 set to speed when given."""
        saves = self.folder / name
        shutil.copytree(ASSETS / "SAVE", saves)
        if speed is not None:
            data = bytearray((saves / "SAVGAMA.QSV").read_bytes())
            data[0x11] = speed  # the variables' byte n - 1 is variable n
            (saves / "SAVGAMA.QSV").write_bytes(bytes(data))
        return saves

    def test_camp_alt_order(self):
        # Alt's Order (19a3) with ROLAND, the first member, moved up: Up on the first
        # wraps him to the last (179b, as cok_party_move does), Place, Exit. The camp's
        # Save (C, No) then writes the party in its new order: each record's name (the
        # C string at +0x68).
        start = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        saves = self.camp_alt_saves()
        shipped = (saves / "SAVGAMA.QSV").read_bytes()
        names = [self.name_of(shipped, at) for at, _ in characters(shipped)]
        result = self.play("--start-menu", "--mouse", "--saves", saves, "--keys",
                           start + r"Eaos\^pe" + r"e" + "SCN" + r"\e", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("choice: 136", result.stdout.splitlines())  # Up, while moving
        saved = (saves / "SAVGAMC.QSV").read_bytes()
        self.assertEqual([self.name_of(saved, at) for at, _ in characters(saved)],
                         names[1:] + names[:1])

    @staticmethod
    def name_of(data, at):
        return bytes(data[at + 0x68:at + 0x78]).split(b"\0")[0].decode("latin-1")

    def test_camp_alt_speed_bounds(self):
        # Alt's Speed reads variable 0x12 (7070:1bab), not the game's speed. At 0 the
        # menu is "Slower Exit" alone and Down does nothing; Exit leaves it at 0. At 9 the
        # menu is "Faster Exit" alone and Up does nothing; Faster goes to 8.
        start = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        for speed, keys, menu, pick, want in (
                (0, r"\ve", "menu: ~Slower ~Exit", "choice: 132", 0),
                (9, r"\^fe", "menu: ~Faster ~Exit", "choice: 136", 8)):
            saves = self.camp_alt_saves(f"speed{speed}", speed)
            varfile = self.folder / f"speed{speed}.vars"
            result = self.play("--start-menu", "--mouse", "--saves", saves, "--vars", varfile,
                               "--keys", start + "Eas" + keys + r"\e" + r"\e", ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            lines = result.stdout.splitlines()
            self.assertIn(menu, lines)
            self.assertIn(pick, lines)
            self.assertEqual(varfile.read_bytes()[0x11], want)

    def test_camp_alt_selected_colour(self):
        # Order's Select (177e:156e, the camp's branch): "has been selected" on row 19 in
        # colour 7 (1a62:0311), as the original draws it (170, 170, 170), not colour 10.
        start = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        shots = self.folder / "selected"
        result = self.play("--start-menu", "--mouse", "--saves", self.camp_alt_saves(), "--shots",
                           shots, "--keys", start + "Eaos", ASSETS)
        self.assertIn("menu: ~Place ~Exit", result.stdout.splitlines())
        bmp = sorted(shots.glob("*.bmp"))[-1]
        width = struct.unpack_from("<i", bmp.read_bytes(), 18)[0]
        data = pixels(bmp)
        text = {data[3 * (y * width + x):3 * (y * width + x) + 3]
                for y in range(152, 159) for x in range(9, 144)}
        self.assertIn(bytes((170, 170, 170)), text)
        self.assertNotIn(bytes((85, 255, 85)), text)

    def test_program_0(self):
        # PROGRAM 0 (5f07:0c15) in block 39, the training hall (92f2), with
        # BALTHIRN alone, from the adventure (7368:046f with 0): View and
        # Escape back to the camp's menu, then Begin Adventuring, the block
        # going on to its end. Then Remove the only member (no new game, the
        # menu without a party: 7368:06dc) and Exit From Game, Yes.
        camp = ("menu: Create Character Delete Character Modify Character View Character "
                "Add Character Remove Character Load Saved Game Save Current Game "
                "Begin Adventuring Exit From Game")
        shots = self.folder / "hall"
        result = self.play("--character", ASSETS / "SAVE" / "BALTHIRN.QCH", "--start", "92f2",
                           "--shots", shots, "--keys", "VeB", ASSETS, 39)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines(), [
            camp, "choice: 5", "menu: Items Trade Drop Exit", "choice: 7", camp, "choice: 10",
            "(done in block 39)"])
        saves = self.folder / "saves"
        saves.mkdir()
        result = self.play("--character", ASSETS / "SAVE" / "BALTHIRN.QCH", "--start", "92f2",
                           "--saves", saves, "--keys", "REY", ASSETS, 39)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines(), [
            camp, "choice: 7", "save: BALTHIRN.QCH",
            "menu: Create Character Delete Character Add Character Load Saved Game Exit From Game",
            "choice: 11", "(quit to DOS in block 39)"])
        # Remove the only member (DS:b7a7 set; the file is written first, "save:"),
        # the camp's menu is then the one with no party (Add, Load and Exit lit), Add
        # her back (the roster's list is the saves folder's as it was at the start, so
        # the file is there first) and Begin: the ECL run halts at the camp's end
        # (5f07:0fc4), the adventure's loop frees the party (5f07:1338) and the block
        # ends. Under --start there is no main, so the new game and the camp from main
        # (5ebd:039b, the adventure's again) are not run: the run ends where it did.
        saves = self.folder / "removed"
        saves.mkdir()
        (saves / "BALTHIRN.QCH").write_bytes((ASSETS / "SAVE" / "BALTHIRN.QCH").read_bytes())
        result = self.play("--character", ASSETS / "SAVE" / "BALTHIRN.QCH", "--start", "92f2",
                           "--saves", saves, "--keys", "REYATAEB", ASSETS, 39)
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertIn("save: BALTHIRN.QCH", lines)
        self.assertIn("menu: Create Character Delete Character Add Character Load Saved Game "
                      "Exit From Game", lines)
        self.assertEqual(lines[-2:], ["choice: 10", "(done in block 39)"])

    def test_items(self):
        # View's Items (86b8:0f41) of Roland of Dust: the list with its
        # ready column, Trade and Drop of a readied item refused, "Can't
        # halve that"; the helm unreadied (Rdy), Drop asked and refused,
        # then traded to Timasalin (3ae5's picker: Down, Select); back in
        # the camp Save Current Game as the saved game the original writes
        # (dqk_items compares the screens and the saved game).
        saves = self.folder / "saves"
        saves.mkdir()
        (saves / "SAVGAMA.QSV").write_bytes((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        keys = r"\k\ePLTAVITDHJ\vRDN" r"T\vSEESA"
        result = self.play("--start-menu", "--saves", saves, "--keys", keys, ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        out = result.stdout.splitlines()
        self.assertIn("menu: Rdy Trade Drop Halve Join Exit", out)
        self.assertIn("item:  Yes\tLong Sword +2 ", out)
        self.assertIn("item:  No\t Helm +2 ", out)
        messages = [l for l in out if l.startswith("message: ")]
        self.assertEqual(messages, ["message: Must be unreadied", "message: Must be unreadied",
                                    "message: Can't halve that"])
        self.assertIn("menu: Select Exit", out)
        written = (saves / "SAVGAMA.QSV").read_bytes()
        at, counts = 0x40f, []
        for _ in range(written[0x40d]):
            items = written[at + 8]
            counts.append(items)
            effects = any(written[at + 4:at + 8])
            at += 0x19e + 17 * items
            while effects:
                effects = any(written[at + 5:at + 9])
                at += 9
        # The helm went from Roland (4 items) to Timasalin (5, then 6).
        self.assertEqual(counts[:2], [3, 6])

    def test_items_ready_halve_join(self):
        # The second member's Items (Timasalin): his bow readied past two
        # hands refused ("already using Long Sword +2": the weapon's slot,
        # 86b8:1965), his arrows (40) halved into two stacks of 20 (1d13)
        # and joined again (1fda).
        saves = self.folder / "saves"
        saves.mkdir()
        shipped = (ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes()

        def arrows(data):
            at, members = 0x40f, []
            for _ in range(2):
                n = data[at + 8]
                members.append((n, at + 0x19e))
                effects = any(data[at + 4:at + 8])
                at += 0x19e + 17 * n
                while effects:
                    effects = any(data[at + 5:at + 9])
                    at += 9
            n, first = members[1]
            return n, [data[first + 17 * k + 13] for k in range(n) if data[first + 17 * k] == 0x1e]

        for keys, message, expected in ((r"\k\ePLTA\vVI\vR\^HEESA", "already using Long Sword +2 ",
                                         (6, [20, 20])),
                                        (r"\k\ePLTA\vVIHJEESA", None, (5, [40])),
                                        # The sword unreadied, then the bow: a shield and
                                        # two hands more.
                                        (r"\k\ePLTA\vVI\v\vR\^R" r"EESA", "Your hands are full!",
                                         (5, [40]))):
            (saves / "SAVGAMA.QSV").write_bytes(shipped)
            result = self.play("--start-menu", "--saves", saves, "--keys", keys, ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            if message:
                self.assertIn("message: " + message, result.stdout.splitlines())
            self.assertEqual(arrows((saves / "SAVGAMA.QSV").read_bytes()), expected)

    def test_coins(self):
        # View's Trade (86b8:286a) and Drop (86b8:2c32): 5 steel traded to
        # Timasalin (the picker's Down and Select, the type of coin, the
        # amount typed), Exit asking whom again; then 129 typed and a 9
        # more, which the number cannot pass (195, the steel left), a
        # Backspace and 19 dropped. The saved game holds the coins and the
        # weights (dqk_items compares the screens with the original's).
        saves = self.folder / "saves"
        saves.mkdir()
        shipped = (ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes()
        (saves / "SAVGAMA.QSV").write_bytes(shipped)
        keys = r"\k\ePLTAVT\vSS5\rEEDS1299" r"9\b\rEESA"
        result = self.play("--start-menu", "--saves", saves, "--keys", keys, ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("menu: Select Exit", result.stdout)

        def records(data):
            at, out = 0x40f, []
            for _ in range(data[0x40d]):
                out.append(data[at:at + 0x19e])
                items = data[at + 8]
                effects = any(data[at + 4:at + 8])
                at += 0x19e + 17 * items
                while effects:
                    effects = any(data[at + 5:at + 9])
                    at += 9
            return out

        before = records(shipped)
        after = records((saves / "SAVGAMA.QSV").read_bytes())
        steel = lambda r: r[0x4c] | r[0x4d] << 8
        weight = lambda r: r[0x56] | r[0x57] << 8
        self.assertEqual(steel(before[0]) - steel(after[0]), 5 + 19)
        self.assertEqual(steel(after[1]) - steel(before[1]), 5)
        self.assertEqual(weight(before[0]) - weight(after[0]), 5 + 19)
        self.assertEqual(weight(after[1]) - weight(before[1]), 5)

    def test_modify_tables(self):
        # Modify's tables (data_dark_queen_modify.c) as the original's data
        # segment holds them (DS 0x422e of the merged image): the races'
        # limits (DS:02b8), the classes' least (04fd), the constitution's
        # hit points (082d) and the spells' class (a word) and level
        # (DS:27e9, 0x16 bytes each).
        merged = self.folder / "DQK_FULL.EXE"
        result = subprocess.run(["python3", ROOT / "tools" / "dqkmerge.py",
                                 ASSETS / "DQK.EXE", merged], capture_output=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        exe = merged.read_bytes()
        header = struct.unpack_from("<H", exe, 8)[0] * 16
        ds = header + 0x422e * 16 - 0x10000
        source = (ROOT / "src" / "data_dark_queen_modify.c").read_text()

        def array(name):
            body = source.split(f"{name}[")[1].split("= {", 1)[1].split("};")[0]
            return [int(x) for x in re.findall(r"\d+", body)]

        self.assertEqual(array("cok_queen_limits"), list(exe[ds + 0x2b8:ds + 0x2b8 + 7 * 16]))
        self.assertEqual(array("cok_queen_minimums"), list(exe[ds + 0x4fd:ds + 0x4fd + 17 * 6]))
        self.assertEqual(array("cok_queen_constitution_bonus"),
                         list(exe[ds + 0x82d:ds + 0x82d + 32]))
        classes = [struct.unpack_from("<H", exe, ds + 0x27e9 + 0x16 * i)[0] for i in range(127)]
        levels = [exe[ds + 0x27e9 + 0x16 * i + 2] for i in range(127)]
        self.assertEqual(array("cok_queen_spell_class"), classes)
        self.assertEqual(array("cok_queen_spell_level"), levels)

    def modify(self, keys, saved=None):
        """Modify's keys from the camp with saved game A loaded, the saves
        (SAVE, the saved game changed) in self.folder / "saves"; the shots
        and the output."""
        saves = self.folder / "saves"
        if saves.exists():
            shutil.rmtree(saves)
        shutil.copytree(ASSETS / "SAVE", saves)
        if saved is not None:
            (saves / "SAVGAMA.QSV").write_bytes(saved)
        shots = self.folder / "shots"
        if shots.exists():
            shutil.rmtree(shots)
        result = self.play("--start-menu", "--mouse", "--saves", saves, "--shots", shots,
                           "--keys", r"\k\ePLTA" + keys, ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        return shots, result.stdout.splitlines()

    def test_modify(self):
        # Modify Character (6a87:1293; dqk_modify compares each key's screen
        # with the original's): the sheet with "Modify:" and strength lit;
        # Add (Right) twice and Next (Down), then Exit; the screens' digests
        # are those dqk_modify found equal to the original's.
        items = (8, 168, 120, 16)
        pointer = (0, 0, 24, 24)
        shots, lines = self.modify(r"m\>\>\ve")
        bar = "menu: Next Previous Add Sub Keep Exit"
        self.assertEqual(lines[11:], ["choice: 2", bar, bar, bar, bar,
                                     "menu: Create Character Delete Character Modify Character "
                                     "View Character Remove Character Load Saved Game Save "
                                     "Current Game Begin Adventuring Exit From Game",
                                     "(out of keys in the start menu)"], lines)
        for shot, expected in [(6, "cf5e0523649495e363454014bff55f13"),
                               (7, "0ad14b6e0dbfaf012118d605e6f6fd20"),
                               (8, "ee635ee9ae1af898643538d063e98a9c"),
                               (9, "51b22cddde793c4f2847299c3f014671")]:
            self.assertEqual(digest(shots / f"{shot:03d}.bmp", (items, pointer)), expected)

    def test_modify_exit_and_names(self):
        # Exit gives the scores, the exceptional strength, the most hit
        # points and the name back; the items it unreadied stay so (the
        # original's, 86b8:1965). A name taken by another of the party
        # stays (the message names it); a character of another experience
        # is not modified.
        shots, lines = self.modify(r"m\>\>\ve" + "ry")
        saves = self.folder / "saves"
        written = (saves / "ROLANDOF.QCH").read_bytes()
        shipped = (ASSETS / "SAVE" / "ROLANDOF.QCH").read_bytes()
        self.assertEqual(written[0x68:0x90], shipped[0x68:0x90])   # name, scores, hit points
        self.assertEqual(written[0x84:0x8a], shipped[0x84:0x8a])
        count = written[8]
        readied = [written[0x19e + 17 * k + 0x0a] for k in range(count)]
        self.assertEqual(readied, [0] * count)
        self.assertTrue(any(shipped[0x19e + 17 * k + 0x0a] for k in range(count)))
        shots, lines = self.modify(r"mpp" + r"\#53" * 14 + "TIMASALIN" + r"\r")
        self.assertIn("message: Already a TIMASALIN in party!", lines)
        data = bytearray((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        data[0x40f + 0x44:0x40f + 0x48] = bytes([1, 0, 0, 0])
        shots, lines = self.modify("m", bytes(data))
        self.assertIn("message: ROLAND OF DUST can't be modified.", lines)
        self.assertNotIn("menu: Next Previous Add Sub Keep Exit", lines)

    def test_modify_limits(self):
        # Roland with strength 18/99 (the human's most 100), intelligence 18
        # (most), wisdom 10, dexterity 8 and constitution 10 (the knight's
        # least) and charisma 3 (the human's least): Add and Sub stop at the
        # limits (6a87:03c7-0b84), the exceptional strength counts, the
        # hit points keep within their most (86b8:354b) and least (6a87:007e).
        # The screens' digests those dqk_modify found equal to the original's.
        data = bytearray((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        for k, v in enumerate([18, 18, 10, 8, 10, 3]):
            data[0x40f + 0x78 + 2 * k] = data[0x40f + 0x79 + 2 * k] = v
        data[0x40f + 0x84] = data[0x40f + 0x85] = 99
        keys = (r"m\>\>\<n\>n\<n\<n\<\>n\<\>pp\^\^\^\^\>\>\<\<e")
        shots, lines = self.modify(keys, bytes(data))
        digests = [
            "d973da50cd1bea4eba1236cd2f9afdcd", "727544507d41efbe3aacec890ea0fc6a",
            "727544507d41efbe3aacec890ea0fc6a", "d973da50cd1bea4eba1236cd2f9afdcd",
            "40308e0783ced3f15633351557d9728f", "40308e0783ced3f15633351557d9728f",
            "e14f85ff449193d54081eb8523e2c13a", "e14f85ff449193d54081eb8523e2c13a",
            "c6a256a407b6ba2668d3b63f54650009", "c6a256a407b6ba2668d3b63f54650009",
            "bbd908a6c6d9921c621c5f309ede0295", "e0f8b8ec65acec3fd285355778b8f904",
            "87fd9918bbb42d620c69445801df0d84", "eeb44c89245790db0b0e879e1e5e533e",
            "eeb44c89245790db0b0e879e1e5e533e", "c7d0384a40d8316b8181d08479a1996f",
            "7660a8cfe669a631c6eac15a2e5f506d", "850876e9703224946c8f9d50615f4501",
            "d96533a651803984a68a546f6d46e8e4", "f697b9e63f6ee8ca1024591f7cb5e5bd",
            "0335ca16bb9fd2f5d3bc7cd377e2f9f2", "2a8b908070ac52837fb0004953cdf895",
            "2a8b908070ac52837fb0004953cdf895", "2a8b908070ac52837fb0004953cdf895",
            "34a6a6f1bce5e49f8b9c5dcb8744aa18", "235505f02ed777d5965ac93bc707e466"]
        masks = ((8, 168, 120, 16), (0, 0, 24, 24))
        for shot, expected in enumerate(digests, 6):
            self.assertEqual(digest(shots / f"{shot:03d}.bmp", masks), expected,
                             f"after key {shot}")

    def test_modify_names(self):
        # The name edited in place (6a87:0d30): all 14 characters deleted,
        # TIMASALIN typed and taken by another member (the bar says so), two
        # Backspaces and 16 letters (15 at most), Home on to charisma; the
        # screen is the original's (dqk_modify's, but the cursor's cell).
        keys = r"mpp" + r"\#53" * 14 + "TIMASALIN" + r"\r\b\b" + "XYZABCDEFGHIJKLM" + r"\#47"
        shots, lines = self.modify(keys)
        self.assertEqual(lines.count("message: Already a TIMASALIN in party!"), 1)
        masks = ((8, 168, 120, 16), (0, 0, 24, 24), (128, 8, 8, 8))
        self.assertEqual(digest(shots / "051.bmp", masks), "7eedd32197ef5a0c2862c011705e12a2")

    def test_modify_cases(self):
        # Modify's other paths, each the screens' digests (but the sheet's
        # readied lines, the cursor and the pointer) dqk_modify found equal
        # to the original's: a mountain dwarf paladin's charisma held at 17,
        # wisdom's Add setting a cleric's first level spells a day to 1 and
        # constitution's Add raising 50 hit points to the levels' least;
        # a female's strength at her race's most; the name's cursor
        # wrapping and a full name taking no letter; the third and fourth
        # members, of the other two experiences; a cursed readied item
        # staying readied.
        def patched(changes, member=0):
            data = bytearray((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
            at = 0x40f
            for _ in range(member):
                items, more = data[at + 8] | data[at + 9] << 8, any(data[at + 4:at + 8])
                at += 0x19e + 17 * items
                while more:
                    more = any(data[at + 5:at + 9])
                    at += 9
            for offset, value in changes.items():
                data[at + offset] = value
            return bytes(data)

        items, pointer = (8, 168, 120, 16), (0, 0, 24, 24)
        cases = [
            ("dwarf", patched({0x58: 3, 0x5a: 3, 0x83: 17, 0x82: 17, 0x167: 3, 0x89: 10,
                               0x198: 10}), r"mnn\>nn\>n\<\<\<\>\>e",
             {6: "ce8e03f979525a70fb20c044d6ed0ebf", 9: "f85db2af412f25d1f4f09fdaa25ad8cb",
              12: "fe35b09d34a6ab9da27d9a4ef168909f", 14: "0a4e2b90d6d660627e12151af71fe65c",
              16: "0a4e2b90d6d660627e12151af71fe65c", 18: "0a4e2b90d6d660627e12151af71fe65c",
              19: "be6a20d157f5a6d4f295efd39132fd1e"}),
            ("female", patched({0x79: 15, 0x78: 15}, 2), r"\v\vm\>\>\>e",
             {8: "ea70548d46b0b36b4223e6a00ef9c6c4", 9: "92078f33c52df7d0168c2c5a4cd2c39a",
              11: "92078f33c52df7d0168c2c5a4cd2c39a", 12: "56e8f74515109f875e4abb9c87c98518"}),
            ("members", None, r"\vm\>e\v\vm\>e",
             {7: "421025b47ae54acda620517e705ceca7", 8: "f780da7c0def10fd60b278600c7cccee",
              9: "a95787fd5ed30d74d30a8d7ede8c95cf", 12: "d7fc65e6018db0807cd58a9182d7d88f",
              13: "e178ef19c6a82002e61d369bdbda4ba9", 14: "117ffff88f321eaa56297c6c6069b6da"}),
            ("cursed", patched({0x19e + 0x0c: 1}), r"m\>e",
             {6: "d511984db63d3b9de0fd8c08baf066ce", 7: "29bc9e899d8f4fdf7fac7b69d019edbc",
              8: "7903e253b6e51d4c982d51810899656f"}),
        ]
        for name, saved, keys, digests in cases:
            with self.subTest(name):
                shots, lines = self.modify(keys, saved)
                for shot, expected in digests.items():
                    self.assertEqual(digest(shots / f"{shot:03d}.bmp", (items, pointer)),
                                     expected, f"{name}: after key {shot}")
                if name == "cursed":
                    self.assertIn("message: It's Cursed!", lines)
                if name == "dwarf":
                    # Wisdom's Add set the cleric's first level spells a day
                    # to 1 (the record it writes: +0x167).
                    shots, lines = self.modify(keys + "ry", saved)
                    written = (self.folder / "saves" / "ROLANDOF.QCH").read_bytes()
                    self.assertEqual(written[0x167], 1)
        # The name's cursor wraps from the start to the end and the other
        # way; a full name takes no letter: after Return it reads
        # "ROLAND OF DUSTz" (the second letter finds it full).
        shots, lines = self.modify(r"mpp\<z\>y\>\r")
        self.assertEqual(digest(shots / "014.bmp", (items, pointer)),
                         "b188baed3ba2d88e84ae15b01136132b")

    # Create Character's clicks: the form's buttons (66e5:2a6c: rows from 24
    # by 8, columns 12 and 148) and the keys after it.
    HUMAN, SILVANESTI, HILL_DWARF, KENDER = (30, 75), (30, 27), (30, 59), (30, 67)
    CLERIC, FIGHTER, THIEF, CLERIC_RANGER = (170, 27), (170, 43), (170, 75), (170, 99)
    MALE, FEMALE = (30, 167), (30, 175)
    LAWFUL, CHAOTIC, GOOD, NEUTRAL_AXIS = (30, 103), (30, 119), (30, 131), (30, 139)

    @staticmethod
    def clicks(*spots):
        return "".join(r"\m%d,%d,1." % spot for spot in spots)

    def create(self, keys, mouse=True, name="Zarth", display=None, config=None):
        """eclplay's Create Character from the camp with KEYS (the pointer's
        clicks where MOUSE, on DISPLAY if given, with CONFIG as --config if
        given): its result, the folder of its shots and the saved file
        NAME.QCH's bytes (or None)."""
        saves, shots = self.folder / "saves", self.folder / "shots"
        for folder in (saves, shots):
            if folder.exists():
                shutil.rmtree(folder)
        saves.mkdir()
        result = self.play(*(["--mouse"] if mouse else []),
                           *(["--display", display] if display else []),
                           *(["--config", config] if config is not None else []),
                           "--shots", shots, "--saves", saves,
                           "--start-menu", "--keys", r"\k\ePC" + keys, ASSETS)
        written = saves / (name.upper() + ".QCH")
        return result, shots, written.read_bytes() if written.exists() else None

    @staticmethod
    def without_pointers(data):
        """A character file but its far pointers (a record's, its items'
        and its effects', each effect's next: the original's are its heap's;
        dqk_create compares the rest with the original's)."""
        data = bytearray(data)
        for at, n in ((0, 8), (10, 2), (0xc, 0x34)):
            data[at:at + n] = bytes(n)
        at = 0x19e + 17 * (data[8] | data[9] << 8)
        for at in range(at, len(data) - 8, 9):  # the effects: all that follows
            data[at + 5:at + 9] = bytes(4)
        return bytes(data)

    def test_create_form(self):
        # The form (66e5:2a6c) as the original draws it, a screen's digest
        # (dqk_create and its formcmp compare these with the original's): at
        # first, a Silvanesti, a cleric, a female lawful good; the cleric's
        # multi-class buttons and the neutral axis for the chaotic.
        spots = [self.SILVANESTI, self.CLERIC, self.FEMALE, self.LAWFUL, self.GOOD,
                 self.CHAOTIC, self.CLERIC_RANGER]
        result, shots, _ = self.create(self.clicks(*spots))
        self.assertEqual(result.returncode, 0, result.stderr)
        digests = [digest(shots / f"{n:03d}.bmp") for n in range(3, 11)]
        self.assertEqual(digests, FORM_DIGESTS)
        self.assertEqual(len(set(digests)), 8)
        # A button takes the clicks within its text and 16 pixels more (the
        # original's hit-test, checked with the original's screens): Human at
        # columns 12 to 67 takes the one at 67, not at 68 (the pointer's cursor
        # left out of the compare).
        same = []
        for x in (68, 67):
            result, folder, _ = self.create(self.clicks(self.SILVANESTI, (x, 75)))
            masks = [(18, 14, 32, 32), (x - 9, 62, 32, 32)]
            same.append(digest(folder / "005.bmp", masks) == digest(folder / "004.bmp", masks))
        self.assertEqual(same, [True, False])

    def test_create_fighter(self):
        # A human male lawful good fighter made as dqk_create makes it (the
        # same seed): the roll (66e5:1a90), Done, the name, the icon moved
        # right once, saved: ZARTH.QCH byte for byte as the original writes
        # it but the far pointers (the digest of the original's own file).
        keys = self.clicks(self.HUMAN, self.FIGHTER, self.MALE, self.LAWFUL, self.GOOD)
        result, shots, data = self.create(keys + r"ddZarth\r\>dy")
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertEqual(lines[lines.index("input: ZARTH") - 1], FIGHTER_SCORES)
        self.assertEqual(len(data), FIGHTER_SIZE)
        self.assertEqual(hashlib.md5(self.without_pointers(data)).hexdigest(), FIGHTER_DIGEST)
        record = data[:0x19e]
        self.assertEqual(record[0x68:0x6d], b"ZARTH")
        self.assertEqual([record[0x58], record[0x5a], record[0x60], record[0x62]],
                         [6, 2, 0, 0])
        self.assertEqual(record[0xc4], 4)  # the default body, 3 (66e5:0001), moved right once

    def test_create_icons_ega(self):
        # The fighter's creation in 16 colours, on EGA and the Tandy: the icon cells (the roll's and
        # the icon moved right) drawn as the original draws them, the last four screens' digests.
        # The last screen is the same on both; the three before it differ in "ready    action" alone,
        # at pixel 188: a byte's column takes it to 184 on EGA, and the Tandy's leaves it (22b7:15fc).
        keys = self.clicks(self.HUMAN, self.FIGHTER, self.MALE, self.LAWFUL, self.GOOD)
        icons = {"ega": ["28506e08b0005dd35d6a2f3e05b0cdd4", "fcf910891d2967d3c96d621b535745f8",
                         "704a0a6e8da9fa5427f7bc8d52e5d565", "c6784656d82a08615b660361977b7c20"],
                 "tandy": ["80765f91a859d75d0bca59d4ce4d2d48", "aa0e143653f8e29c83e04b347b909a09",
                           "3f3389c379bb1d528ceecffcd12ab6f0", "c6784656d82a08615b660361977b7c20"]}
        for display, want in icons.items():
            result, shots, _ = self.create(keys + r"ddZarth\r" + r"\>" + "dy", display=display)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(len(list(shots.glob("*.bmp"))), 20)
            digests = [digest(shots / f"{n:03d}.bmp", [POINTER]) for n in range(16, 20)]
            self.assertEqual(digests, want, display)

    def test_create_modify(self):
        # The sheet's Modify (creation's flag: no name to edit, charisma's
        # Next the hit points): strength and intelligence added, Keep (the
        # sheet again), every field in turn, the hit points added to, Exit;
        # the file the original's (dqk_create's "modify" case).
        keys = self.clicks(self.HUMAN, self.FIGHTER, self.MALE, self.LAWFUL, self.GOOD)
        modifying = r"dm\>n\>km" + "n" * 7 + r"p\>e"
        result, _, data = self.create(keys + modifying + r"dQuin\rdy", name="Quin")
        lines = result.stdout.splitlines()
        # The sheet again after Keep (strength 17, intelligence 16) and Exit.
        self.assertEqual([l for l in lines if l.startswith("scores:")],
                         ["scores: 16 15 15 15 14 16 (0) age 29",
                          "scores: 17 16 15 15 14 16 (0) age 29",
                          "scores: 17 16 15 15 14 16 (0) age 29"])
        self.assertEqual(hashlib.md5(self.without_pointers(data)).hexdigest(),
                         "7be22ddbf1894b665034f7848ae3cdbe")

    def test_create_keyboard(self):
        # No mouse: the form's keys (66e5:2967) Left and Right for the
        # column, Up and Down for the row (not through the gaps), Return
        # for the button: the same human fighter, the same file.
        spots = (self.HUMAN, self.FIGHTER, self.MALE, self.LAWFUL, self.GOOD)
        tail = r"ddZarth\r\>dy"
        _, _, mouse = self.create(self.clicks(*spots) + tail)
        keys = (r"\v" * 6 + r"\r" + r"\v\r" + r"\v" * 3 + r"\r" + r"\v\v\r" + r"\>" + r"\^" * 13
                + r"\r" + r"\<\^\^\^\^\^\^\^\^\^\^\^\^\^\^\^\^")
        _, _, keyboard = self.create(keys + tail, mouse=False)
        self.assertIsNotNone(mouse)
        self.assertEqual(keyboard, mouse)

    def test_create_icon_keys(self):
        # The picker's arrows (66e5:09e4) wrap in the 7 by 7 grid: the human
        # fighter's icon starts at 3 (66e5:0001) and Right seven times is 3,
        # Up once 45 (the bottom row), Left four times 6, Down seven times 3
        # and a click on a cell (24 pixels each from 8, 8) takes it.
        keys = self.clicks(self.HUMAN, self.FIGHTER, self.MALE, self.LAWFUL, self.GOOD)
        for icons, expected in ((r"\>" * 7, 3), (r"\^", 45), (r"\<" * 4, 6), (r"\v" * 7, 3),
                                (r"\>\v\<", 10), (self.clicks((8 + 24 * 3 - 1, 8 + 24 * 3 + 5)), 23)):
            _, _, data = self.create(keys + r"ddZarth\r" + icons + "dy")
            self.assertEqual(data[0xc4], expected, icons)

    def test_create_long_name(self):
        # The name is 15 characters at most (66e5:193f), the file's the first
        # eight.
        keys = self.clicks(self.HUMAN, self.FIGHTER, self.MALE, self.LAWFUL, self.GOOD)
        _, _, data = self.create(keys + r"ddabcdefghijklmnopq\rdy", name="abcdefgh")
        self.assertEqual(data[0x68:0x78], b"ABCDEFGHIJKLMNO\0")

    def test_create_refused_name(self):
        # 66e5:193f copies a name with its NUL and no more: after a refused
        # one ("1ABCDEFGHI") the bytes past the new name's NUL stay, as in the
        # original's file (dqk_create's knights case).
        keys = self.clicks(self.HUMAN, self.FIGHTER, self.MALE, self.LAWFUL, self.GOOD)
        _, _, data = self.create(keys + r"dd1abcdefghi\rZed\rdy", name="Zed")
        self.assertEqual(data[0x68:0x78], b"ZED\0DEFGHI\0\0\0\0\0\0")

    def test_create_cleric(self):
        # A Silvanesti cleric (lawful good): the deity's list (66e5:36b0:
        # Paladine, Majere, Kiri-Jolith, Mishakal), the second chosen, a
        # Reroll Stats (another roll), the sheet's Done; and a dwarf cleric
        # gets Reorx without being asked.
        keys = self.clicks(self.SILVANESTI, self.CLERIC, self.FEMALE, self.LAWFUL, self.GOOD)
        result, _, data = self.create(keys + r"d\vsrdElara\rdy", name="Elara")
        lines = result.stdout.splitlines()
        self.assertIn("list: Pick Diety", lines)
        self.assertEqual([l for l in lines if l.startswith("item:")],
                         ["item: \tPaladine", "item: \tMajere", "item: \tKiri-Jolith",
                          "item: \tMishakal"])
        self.assertIn("choice: Majere", lines)
        scores = [l for l in lines if l.startswith("scores:")]
        self.assertEqual(len(scores), 2)
        self.assertNotEqual(scores[0], scores[1])
        self.assertEqual(data[0x19b], 2)
        keys = self.clicks(self.HILL_DWARF, self.CLERIC, self.MALE, self.LAWFUL, (30, 139))
        result, _, data = self.create(keys + r"ddDorn\rdy", name="Dorn")
        self.assertNotIn("list: Pick Diety", result.stdout)
        self.assertEqual(data[0x19b], 6)

    def test_create_ends(self):
        # Exit from the form, a name that is a digit's or empty asks again,
        # Escape from the name, Exit from the icons and No to the save
        # leave no file; the screens come back to the camp.
        keys = self.clicks(self.HUMAN, self.FIGHTER, self.MALE, self.LAWFUL, self.GOOD)
        for ending in ("e", r"d\e", "de", r"ddZ\e", r"ddZarth\re", r"ddZarth\rdn"):
            # Back at the camp, C begins another: a second seed is said.
            result, _, data = self.create(keys + ending + "C")
            self.assertIsNone(data, ending)
            self.assertEqual(result.stdout.count("seed: "), 2, ending)
            self.assertEqual(result.stdout.splitlines()[-1], "(out of keys in the start menu)")
        result, _, data = self.create(keys + r"dd" + "\\r" + "1a\\r" + "0b\\r" + r"Zarth\r" + "dy")
        self.assertIsNotNone(data)
        self.assertEqual([l for l in result.stdout.splitlines() if l.startswith("input:")],
                         ["input: ZARTH"])

    def test_modify_keep(self):
        # Modify's Keep (6a87:025e) for a knight, a cleric, fighter and mage
        # and a cleric and ranger: the spells a day and known (8bcc:01e7,
        # 6a87:1599's forgetting a bit off, 66e5:30d3), the hit points' base;
        # the .QCH Remove Character writes, as the original's but the far
        # pointers (the md5 of the original's, dqk_modify's "Keep" cases).
        for keys, name, expected in (
                (r"m\>k", "ROLANDOF", "dacbb7e09e251d99da3657346b6bb3ae"),
                (r"\vmn\>k", "TIMASALI", "afba4624c9d314bb95fe7b2f32c3ee59"),
                (r"\v\v\vmnn\<k", "BALTHIRN", "564bdf50a73083986ead4dbd26e3d9b5")):
            saves = self.folder / "saves"
            if saves.exists():
                shutil.rmtree(saves)
            saves.mkdir()
            (saves / "SAVGAMA.QSV").write_bytes((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
            result = self.play("--start-menu", "--saves", saves, "--keys",
                               r"\k\ePLTA" + keys + "ry", ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            data = (saves / f"{name}.QCH").read_bytes()
            self.assertEqual(hashlib.md5(self.without_pointers(data)).hexdigest(), expected, name)

    @staticmethod
    def hand_made(data):
        """The shipped saved game with its first member made by hand
        (dqk_stats.py): a body armour (type 0x1f) of +100, so that the armour
        class sum wraps below 0 and 177e:0f5f compares it unsigned, a cloak
        (0x3a) that magic armour keeps, and effect 0x4a, which doubles the
        movement."""
        data = bytearray(data)
        at = 0x40F
        items = at + 0x19E
        for k, (kind, bonus) in ((1, (0x3A, 3)), (3, (0x1F, 100))):
            item = items + 17 * k
            data[item], data[item + 8], data[item + 10], data[item + 13] = kind, bonus, 1, 0
        data[at + 4:at + 8] = bytes([0x51, 0x00, 0x71, 0x58])
        end = items + 17 * (data[at + 8] | data[at + 9] << 8)
        data[end:end] = bytes([0x4A, 0, 0, 0xFF, 0, 0, 0, 0, 0])
        return bytes(data)

    @staticmethod
    def saved_without_pointers(data):
        """A .QSV but the heap's far pointers: each character's (next,
        effects, the items' count word's first, the slots, combat) and each
        effect's next."""
        data = bytearray(data)
        at = 0x40F
        for _ in range(data[0x40D]):
            items = data[at + 8] | data[at + 9] << 8
            effects = any(data[at + 4:at + 8])
            for off, n in [(0, 4), (4, 4), (10, 2), (0x40, 4)] + [(0xC + 4 * i, 4)
                                                                  for i in range(13)]:
                data[at + off:at + off + n] = bytes(n)
            at += 0x19E + 17 * items
            while effects:
                effects = any(data[at + 5:at + 9])
                data[at + 5:at + 9] = bytes(4)
                at += 9
        return bytes(data)

    def test_recompute_hand_made(self):
        # 177e:0be2 on a record the original had not already recomputed (the
        # shipped characters were): Load recomputes (604b:28f8), Save Current
        # Game writes it, as the original's own save is but for its pointers
        # (dqk_stats.py's digest). It drives the cloak 0x3a kept by magic
        # armour, the armour class compared unsigned, the cloak's part of
        # the armour class from behind and effect 0x4a on the movement.
        saves = self.folder / "saves"
        saves.mkdir()
        (saves / "SAVGAMA.QSV").write_bytes(
            self.hand_made((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes()))
        result = self.play("--start-menu", "--saves", saves, "--keys", r"\k\ePLTAsa", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        data = (saves / "SAVGAMA.QSV").read_bytes()
        record = data[0x40F:0x40F + 0x19E]
        self.assertEqual([record[0x18E], record[0x18F], record[0x199]], [160, 153, 18])
        self.assertEqual(hashlib.md5(self.saved_without_pointers(data)).hexdigest(),
                         "149066432d22bda4ab7838419aeed6cf")

    def test_trade_members(self):
        # The picker of Trade (86b8:3ae5) starts on the member viewed (86b8:0b1d
        # sets DS:c3eb), not the one last given to, and each member's row is a
        # mouse area: a click makes it the current member (checked in the
        # original's picker). Roland gives 5 to the second member; Cinder's View
        # then gives 5 to the one below her (the fourth), by Down; and the
        # first member, viewed again, gives 5 to the sixth by a click on its row.
        def steel(data):
            at, out = 0x40F, []
            for _ in range(data[0x40D]):
                out.append(data[at + 0x4C] | data[at + 0x4D] << 8)
                effects = any(data[at + 4:at + 8])
                at += 0x19E + 17 * (data[at + 8] | data[at + 9] << 8)
                while effects:
                    effects = any(data[at + 5:at + 9])
                    at += 9
            return out

        saves = self.folder / "saves"
        saves.mkdir()
        (saves / "SAVGAMA.QSV").write_bytes((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        trade = r"SS5\rEE"  # Select, the steel, 5, Return, Exit the coins, Exit the picker
        keys = (r"\k\ePLTAVT\v" + trade + r"E" + r"\v\vVT\v" + trade + r"E" +
                r"\^\^VT\m20,76,1." + trade + "E" + "SA")
        result = self.play("--mouse", "--start-menu", "--saves", saves, "--keys", keys, ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(steel((saves / "SAVGAMA.QSV").read_bytes()),
                         [190, 205, 195, 205, 200, 205])

    def test_first_fight(self):
        # To Caergoth (the palace, Leave), its commands and steps (6fea:0365,
        # 0753) along the ruins to the dragons' fight: SETUP MONSTERS, APPROACH
        # and the sprite (step 4, part 6), then the battle, where the port stops.
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r" + TO_FIGHT
        result = self.play("--start-menu", "--keys", walk + r"\r", ASSETS)
        # The keys run out at the first turn's command menu (5045:08cf), which ends the run.
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        self.assertEqual(result.stdout.splitlines()[-1], "(out of keys in block 4 at 8c20)")
        self.assertIn("menu: Aim Use Guard Quick@Delay View Speed End",
                      result.stdout.splitlines())
        moves = [line for line in result.stdout.splitlines()
                 if line.startswith(("step:", "turn:"))]
        self.assertEqual(len(moves), 30)
        self.assertEqual(moves[:3], ["step: 4,2 facing 2", "step: 5,2 facing 2",
                                     "step: 6,2 facing 2"])
        self.assertEqual(moves[-2], "step: 13,8 facing 2")
        # The first turn: TIMASALIN (record 1, the turn list's first: dqk_fight's turn list agrees
        # with the original's 5045:0447) draws the side panel and reads the command menu; the keys
        # run out there. The copy protection's two draws (Begin's adventure, 65cc:00cb and 00d8)
        # and the per-character draws of the texts (1a62:0311's delay, while DS:ae65 is set) move
        # RandSeed, so the initiative (1d6 and dexterity) is 7. The "what do you do?" after the
        # PRINT before it draws none: PRINT clears DS:ae65 (6c70:1d84). dqk_fight's flow `walk`
        # checks the walk against the original: RandSeed agrees from the protection on.
        self.assertEqual(moves[-1], "turn: TIMASALIN (initiative 7)")
        self.assertIn("print: HUGE SHADOWS SKIM OVER THE GROUND. GIANT SHAPES DISAPPEAR OVER "
                      "THE TREE TOPS.", result.stdout)
        # End at that menu: the turn's tail runs (no pending list, damage type 0, the colour
        # cycles), the round goes on, and the next turn's menu is where the keys run out:
        # 'CINDER' (initiative 7, the turn list's second: entry 1 is at initiative 0 by then).
        result = self.play("--start-menu", "--keys", walk + r"\rE", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr, "")
        self.assertEqual(result.stdout.splitlines()[-1], "(out of keys in block 4 at 8c20)")
        self.assertIn("turn: 'CINDER' (initiative 7)", result.stdout.splitlines())

    def test_load_and_play(self):
        # eclplay --load SAVGAMA.QSV is the start menu's Load (cok_drawing.load),
        # and --play its Begin Adventuring (cok_drawing.play): the variables and
        # the screen at block 4's first text equal the start menu's \k\ePLTAB
        # ones, and the same keys walk to the same battle as test_first_fight's.
        saves = self.folder / "saves"
        saves.mkdir()
        for name in ("SAVGAMA.QSV", "VAULTA.DAT"):
            shutil.copy(ASSETS / "SAVE" / name, saves / name)
        menu, loaded = self.folder / "menu", self.folder / "loaded"
        result = self.play("--start-menu", "--saves", saves, "--vars", menu.with_suffix(".vars"),
                           "--screen", menu.with_suffix(".bmp"), "--keys", r"\k\ePLTAB", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines()[-1], "(out of keys in block 4 at 81bc)")
        result = self.play("--load", saves / "SAVGAMA.QSV", "--play", "--vars",
                           loaded.with_suffix(".vars"), "--screen", loaded.with_suffix(".bmp"),
                           ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.splitlines()[-1], "(out of keys in block 4 at 81bc)")
        self.assertEqual(loaded.with_suffix(".vars").read_bytes(),
                         menu.with_suffix(".vars").read_bytes())
        self.assertEqual(loaded.with_suffix(".bmp").read_bytes(),
                         menu.with_suffix(".bmp").read_bytes())
        walk = r"\r\r\rP\r\r\r\r\rL\r" + TO_FIGHT + r"\r"
        outs = []
        # The start menu's title draws seven random(8) (its palette cycles, 261b:00b1 -> 261b:03db
        # -> 2102:0234) that --load skips: 0x3e6298eb, the seed they leave from 0, is the
        # --start-menu route's RandSeed at the battle.
        for result in (self.play("--load", saves / "SAVGAMA.QSV", "--play", "--seed", "1046649067",
                                 "--keys", walk, ASSETS),
                       self.play("--start-menu", "--saves", saves, "--keys", r"\k\ePLTAB" + walk,
                                 ASSETS)):
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout.splitlines()[-1], "(out of keys in block 4 at 8c20)")
            self.assertEqual(sum(line.startswith(("step:", "turn:"))
                                 for line in result.stdout.splitlines()), 30)
            # The whole walk from "protection:" on agrees, the turn order and the rounds included.
            outs.append(result.stdout[result.stdout.index("protection:"):].splitlines(True))
        self.assertEqual(outs[0], outs[1])

    def test_overland_walk(self):
        # The overland (block 5, mode 3) from saved game A with dqk_road.py's fixture (variables 16=5 22=0
        # 24=1 3e=f0 25=c 26=8 111=c 112=8 10f=1 9e=1 11=2 97=6) and the keys of its walk flow: the seed
        # RandSeed has after each step (the original's measured values, the table of dqk_road.py), and the
        # mode. The seed the --play run starts from is the one that gives 3039 at the first menu (the
        # copy protection's two draws and the entry's seven, back from 12345).
        def back(x, n):
            inverse = pow(0x6D25, -1, 1 << 32)
            for _ in range(n):
                x = (x - 1) * inverse % (1 << 32)
            return x
        data = bytearray((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        for address, value in {0x16: 5, 0x22: 0, 0x24: 1, 0x3E: 0xF0, 0x25: 0x0C, 0x26: 8, 0x111: 0x0C,
                               0x112: 8, 0x10F: 1, 0x9E: 1, 0x11: 2, 0x97: 6}.items():
            data[address - 1] = value
        saved = self.folder / "SAVGAMA.QSV"
        saved.write_bytes(data)
        start = str(back(12345, 9))
        # The pad keys' codes: up 0x88 (facing 0), right 0x82 (2), down 0x84 (4), left 0x86 (6), Home 0x87 (7),
        # PgUp 0x81 (1), End 0x85 (5); the log's last turn line is the facing.
        steps = [(r"\^", "f5c73ff7", 3, 0), (r"\>", "e238eb05", 3, 2), (r"\v", "6a61c4e3", 3, 4),
                 (r"\<", "ed699511", 3, 6), (r"\#47", "7659370f", 3, 7), ("e", "7659370f", 2, None),
                 (r"\e", "3d79d4ae", 3, None), (r"\#49", "def31fa4", 3, 1), (r"\#4f", "ff55e92a", 3, 5)]
        typed, screens = "", []
        for i, (keys, seed, mode, facing) in enumerate([("", "00003039", 3, None)] + steps):
            typed += keys
            state, shots = self.folder / f"walk-{i}.txt", self.folder / f"walk-{i}"
            result = self.play("--load", saved, "--play", "--seed", start, "--keys", typed,
                               "--state", state, "--shots", shots, ASSETS)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("(out of keys in block 5", result.stdout.splitlines()[-1])
            lines = dict(line.split(" ", 1) for line in state.read_text().splitlines() if " " in line)
            self.assertEqual(lines["seed"], seed, f"RandSeed after {keys or 'the start'}")
            self.assertEqual(int(lines["mode"]), mode, f"the mode after {keys or 'the start'}")
            if facing is not None:
                turns = [line for line in result.stdout.splitlines() if line.startswith("turn: ")]
                self.assertTrue(turns and turns[-1].endswith(f" facing {facing}"), f"the facing after {keys}")
            screens.append(pixels(max(shots.glob("*.bmp"), key=lambda p: int(p.stem))))
        # A step does not set DS:ae27 (6fea:0753-07b9): the picture stays and only the mark moves. The first
        # step, north from 12, 8 (column 104, row 72) to 12, 7 (row 64), changes those two cells alone, in the
        # picture (8-311 by 8-127), and both of them.
        def cells(a, b):
            return {(x // 8, y // 8) for y in range(8, 128) for x in range(8, 312)
                    for at in [3 * (320 * y + x)] if a[at:at + 3] != b[at:at + 3]}
        self.assertEqual(cells(screens[0], screens[1]), {(13, 9), (13, 8)})
        # Encamp's end sets it (5f07:0b85): the picture and the mark are back as they were before the camp.
        self.assertNotEqual(cells(screens[5], screens[6]), set())
        self.assertEqual(cells(screens[5], screens[7]), set())

    def test_view_clicks(self):
        # The view's areas of the commands' bar (1bdb:1aef, with the mouse on):
        # a click gives the arrow key's command (1206's codes, 126e): columns
        # 0-39 turn left, 40-95 step ahead, 96-135 turn right, rows 100-159
        # turn around (an arrow key's Left, Up, Right, Down); a click on
        # nothing beeps (2aa6:169d). From Caergoth's 3D view at 3,2 facing 2.
        # The original's check: dqk_view_mouse.py.
        clicks = [(39, 50), (96, 50), (40, 50), (95, 50), (135, 90), (0, 0), (60, 99),
                  (60, 100), (135, 120), (60, 159), (136, 90), (60, 160), (136, 120),
                  (20, 150)]
        keys = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r" + "".join(
            r"\m%d,%d,1." % spot for spot in clicks)
        result = self.play("--start-menu", "--mouse", "--keys", keys, ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        moves = [line for line in result.stdout.splitlines()
                 if line.startswith(("step:", "turn:"))]
        self.assertEqual(moves, ["turn: 3,2 facing 0", "turn: 3,2 facing 2",
                                 "step: 4,2 facing 2", "step: 5,2 facing 2",
                                 "turn: 5,2 facing 4", "turn: 5,2 facing 2",
                                 "step: 6,2 facing 2", "turn: 6,2 facing 6",
                                 "turn: 6,2 facing 2", "turn: 6,2 facing 6",
                                 "turn: 6,2 facing 2"])

    def hover_shot(self, x, y):
        """The pixels of the shot with the pointer at x, y in the commands'
        bar, the menu waiting again after an Escape (its controls live)."""
        shots = self.folder / f"hover-{x}-{y}"
        keys = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r" + r"\m%d,%d,0.\e" % (x, y)
        result = self.play("--start-menu", "--mouse", "--shots", shots, "--keys", keys, ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        return pixels(sorted(shots.glob("*.bmp"))[-1])

    def test_view_cursors(self):
        # The pointer's shape over the view's areas (2aa6:15e3's cursor, 1bdb:1aef's
        # records: ALWAYS.TLB's 26 over columns 0-39, 11 over 40-95, 25 over
        # 96-135, 27 over rows 100-159) and the shield (2) elsewhere, each drawn
        # at its hotspot (the header's row, then column). The pixels a move to
        # the spot changes (the shot less the one with the pointer parked at
        # 250,150, within 24 pixels of it) are the record's opaque pixels there,
        # nine in ten of them or more.
        always = hlib.load(ASSETS / "DISK1" / "ALWAYS.TLB")
        park = self.hover_shot(250, 150)
        for (x, y), record in [((39, 50), 26), ((40, 50), 11), ((96, 50), 25),
                               ((60, 100), 27), ((136, 90), 2)]:
            shot = self.hover_shot(x, y)
            near = [(c, r) for r in range(max(0, y - 24), min(200, y + 24))
                    for c in range(max(0, x - 24), min(320, x + 24))]
            moved = {(c, r) for c, r in near
                     if shot[3 * (r * 320 + c):][:3] != park[3 * (r * 320 + c):][:3]}
            w, h, hot_row, hot_col, _, rows = hlib.picture(always.record(record))
            placed = {(x - hot_col + c, y - hot_row + r) for r in range(h) for c in range(w)
                      if rows[r][c] is not None}
            placed = {(c, r) for c, r in placed if 0 <= c < 320 and 0 <= r < 200}
            agreed = len(moved & placed) / len(moved | placed)
            self.assertGreaterEqual(agreed, 0.9, f"the pointer at {x},{y}: record {record}")

    def test_save_and_remove(self):
        # With --saves: Load A, Save Current Game as B (604b:3395, 31a7):
        # SAVGAMB.QSV the same as SAVGAMA.QSV but for the characters' far
        # pointers, the vault copied to VAULTB.DAT; Remove Character
        # (604b:23a7) writes ROLANDOF.QCH, his bytes in the saved game but
        # his pointers; then Exit asks "Game not saved. Exit anyway?".
        saves = self.folder / "saves"
        saves.mkdir()
        shipped = (ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes()
        (saves / "SAVGAMA.QSV").write_bytes(shipped)
        (saves / "VAULTA.DAT").write_bytes((ASSETS / "SAVE" / "VAULTA.DAT").read_bytes())
        result = self.play("--start-menu", "--saves", saves, "--keys", r"\k\ePLTASBREYY",
                           ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("menu: ABCDEFGHIJ", result.stdout)
        self.assertTrue(result.stdout.endswith("(quit to DOS)\n"), result.stdout)
        written = (saves / "SAVGAMB.QSV").read_bytes()
        self.assertEqual(len(written), len(shipped))

        def masked(data):
            # Each character's far pointers (+0-7, +0xc-0x43: not the items'
            # count at +8) and its effects' next pointers.
            data = bytearray(data)
            at = 0x40f
            for _ in range(data[0x40d]):
                items, effects = data[at + 8], data[at + 4] | data[at + 5]
                data[at:at + 8] = bytes(8)
                data[at + 0xc:at + 0x44] = bytes(0x38)
                at += 0x19e + 17 * items
                while effects:
                    effects = any(data[at + 5:at + 9])
                    data[at + 5:at + 9] = bytes(4)
                    at += 9
            return bytes(data)

        self.assertEqual(masked(written), masked(shipped))
        self.assertEqual((saves / "VAULTB.DAT").read_bytes(),
                         (ASSETS / "SAVE" / "VAULTA.DAT").read_bytes())
        roland = (saves / "ROLANDOF.QCH").read_bytes()
        original = shipped[0x40f:0x40f + len(roland)]  # the saved game's first
        self.assertEqual(roland[0x44:], original[0x44:])
        self.assertEqual(roland[8:12], original[8:12])
        # Remove leaves the game not saved (7368:061b): Exit to DOS's Yes
        # asks "Game not saved. Exit anyway?" (one Y does not quit).
        result = self.play("--start-menu", "--saves", saves, "--keys", r"\k\ePLTASBREY",
                           ASSETS)
        self.assertTrue(result.stdout.endswith("(out of keys in the start menu)\n"),
                        result.stdout)
        # Without --saves the port writes nothing: Save says so.
        result = self.play("--start-menu", "--keys", r"\k\ePLTASB", ASSETS)
        self.assertIn("error: Save: no save path (--saves)", result.stdout)

    def test_add_and_delete(self):
        # Add Character (7368:08dc) from Tdqk: the roster by name, Balthir
        # and Roland added ("* " before them), Exit, the camp with them;
        # Delete Character (7368:0c23): Balthir, "Delete ... forever?" No.
        # The screens are the original's (whole, its cursor too).
        shots = self.folder / "add"
        result = self.play("--start-menu", "--mouse", "--shots", shots, "--keys",
                           r"\k\ePAT\vA\v\v\rED\vDN", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("list: add a character:", result.stdout)
        self.assertEqual(digest(shots / "004.bmp"), "16014acc9126b26203b39e277296d221")
        self.assertEqual(digest(shots / "006.bmp"), "1e98bb6ac691dd6c6a321666070171c9")
        self.assertEqual(digest(shots / "010.bmp"), "a0e66bfa3329d4c376d75bf50a5bd0e0")
        self.assertEqual(digest(shots / "013.bmp"), "0cf157a7c2e6d764a07229d5ec619d28")
        # Delete Yes, Yes erases the file from --saves.
        saves = self.folder / "saves"
        saves.mkdir()
        for name in ("ROLANDOF.QCH", "WALKERKE.QCH"):
            (saves / name).write_bytes((ASSETS / "SAVE" / name).read_bytes())
        result = self.play("--start-menu", "--saves", saves, "--keys", r"\k\ePDDYYE", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(sorted(p.name for p in saves.iterdir()), ["WALKERKE.QCH"])

    def patched_saves(self, hall, experience):
        """SAVE copied with saved game A's variable 0x30 (the training
        hall's classes) and its characters' experience (index: value)
        patched, as tools/dosbox/checks/dqk_train.py does."""
        saves = self.folder / "saves"
        saves.mkdir()
        for path in (ASSETS / "SAVE").iterdir():
            (saves / path.name).write_bytes(path.read_bytes())
        data = bytearray((saves / "SAVGAMA.QSV").read_bytes())
        data[0x2F] = hall
        chars = characters(data)
        for index, value in experience.items():
            struct.pack_into("<I", data, chars[index][0] + 0x44, value)
        (saves / "SAVGAMA.QSV").write_bytes(data)
        return saves

    def test_train_and_knight_order(self):
        # Load A with the hall open to every class and Roland (a knight
        # of the Crown), Roark and Walker holding the experience of the
        # next level: Knight new Order (7368:10c2: the sword, then the
        # rose), Train Character (6be8:0022) for Roland, Roark (his
        # experience held below the level after's), Walker and Timasalin
        # ("Not Enough Experience"), the same seed (DS:ca0e) as the
        # original's run (dqk_train), whose SAVGAMA.QSV this writes but
        # for the heap's far pointers.
        saves = self.patched_saves(0x7F, {0: 1200001, 4: 1000001, 5: 700000})
        keys = r"\k\ePlta" + "ty" + "kcke" + r"\v" * 4 + "ty" + r"\v" + "ty" + r"\^" * 4 + "tsa"
        result = self.play("--start-menu", "--seed", 5, "--saves", saves, "--keys", keys,
                           ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        for line in ("a level 12 Knight", "knight of the sword", "knight of the rose",
                     "a level 10 Fighter", "a level 13 Thief", "Not Enough Experience"):
            self.assertIn(line, result.stdout)
        saved = (saves / "SAVGAMA.QSV").read_bytes()
        self.assertEqual(len(saved), 7965)
        self.assertEqual(hashlib.md5(without_pointers(saved)).hexdigest(),
                         "135c38c7993e6be4615f294571df97f4")

    def test_knight_too_inexperienced(self):
        # A knight of the Crown below the third knight level, though the
        # experience asked: "is too inexperienced" (7368:10c2), nothing
        # to change.
        saves = self.patched_saves(0x7F, {0: 1200001})
        data = bytearray((saves / "SAVGAMA.QSV").read_bytes())
        data[characters(data)[0][0] + 0xA6] = 2
        (saves / "SAVGAMA.QSV").write_bytes(data)
        result = self.play("--start-menu", "--saves", saves, "--keys", r"\k\ePltak", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("print: ROLAND OF DUST is too inexperienced", result.stdout)
        self.assertNotIn("may become", result.stdout)

    def test_train_hall_of_knights(self):
        # The hall of knights only (variable 0x30 = 0x40): Roark, a
        # fighter and thief, is told "we don't train that class here"
        # and nothing is written but what Save wrote.
        saves = self.patched_saves(0x40, {4: 1000001})
        before = (saves / "SAVGAMA.QSV").read_bytes()
        result = self.play("--start-menu", "--saves", saves, "--keys",
                           r"\k\ePlta" + r"\v" * 4 + "t", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("we don't train that class here", result.stdout)
        self.assertEqual((saves / "SAVGAMA.QSV").read_bytes(), before)

    @unittest.skipUnless((ROOT / "DKKAssets" / "SAVE" / "SAVGAMA.PTY").exists(),
                         "needs Death Knights' saved games in DKKAssets/SAVE")
    def test_death_knights_game(self):
        # Load, Dkk (604b:2bcf): Death Knights' saved game A from --import,
        # its six characters imported and joined, the first selected.
        result = self.play("--start-menu", "--import", ROOT / "DKKAssets" / "SAVE", "--keys",
                           r"\k\ePLDAV\e", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        lines = result.stdout.splitlines()
        self.assertEqual(lines[6:11], ["menu: Tdqk Dkk Exit", "choice: 1", "menu: AB",
                                      "choice: 0",
                                      "menu: Create Character Delete Character Modify "
                                      "Character View Character Remove Character Load Saved "
                                      "Game Save Current Game Begin Adventuring Exit From "
                                      "Game"])

    # Death Knights' ITEM0.DAX, entries 71 and 78, as an item holds them from +0x2e: the
    # Gauntlets of Ogre Power (+0x3e 0x83: power 3) and the Cloak of Displacement (type 0x3a,
    # its effect 0x59, +0x3e 0x80).
    GAUNTLETS = bytes.fromhex("484e5a4803000006000200004c1d000083")
    CLOAK = bytes.fromhex("3a3a5a2c02020006000100002e22005980")

    def death_knight(self, folder, number, entry, base=None, class_=None, cursed=False):
        """Death Knights' saved character CHRDATA<NUMBER> in FOLDER, as a roster's (BASE.PC) or,
        without BASE, a saved game's, with one more item, ENTRY, readied; CLASS_: of that class
        alone, level 9."""
        folder.mkdir(exist_ok=True)
        source, to = ROOT / "DKKAssets" / "SAVE", base or f"CHRDATA{number}"
        for extension in ("GAM", "WIZ", "JNK", "EFF"):
            path = source / f"CHRDATA{number}.{extension}"
            data = bytearray(path.read_bytes() if path.exists() else b"")
            if extension == "GAM":
                if class_ is not None:
                    data[0x21] = class_
                    for at in (0x45, 0x4D):
                        data[at:at + 8] = bytes(9 if i == class_ else 0 for i in range(8))
                if entry == self.GAUNTLETS:
                    data[0x11], data[0x1C] = 18, 100  # strength 18(00) now, its own beside it
            elif extension == "JNK":
                item = bytearray(63)
                item[:5] = b"\x04Test"
                item[0x2E:0x3F] = entry
                item[0x34], item[0x36] = 1, cursed
                data += item
            elif extension == "EFF" and entry == self.CLOAK:
                data[:0] = bytes([0x59, 0, 0, 0x1F, 1, 0, 0, 0, 0])  # as a battle leaves it
            (folder / f"{to}.{'PC' if base and extension == 'GAM' else extension}").write_bytes(data)

    def camp_saved(self, keys, folder):
        """The camp played with KEYS, Death Knights' files in FOLDER, then the game saved as J:
        each character's record, items (17 bytes, +0x28 on) and effects (id, minutes, value,
        flag), and --state's lines."""
        saves = self.folder / "camp_saved"
        shutil.rmtree(saves, ignore_errors=True)
        saves.mkdir()
        state = self.folder / "state"
        result = self.play("--start-menu", "--import", folder, "--saves", saves, "--state", state,
                           "--keys", r"\k\ep" + keys + "sj", ASSETS)
        self.assertEqual(result.returncode, 0, result.stdout[-500:] + result.stderr)
        self.assertNotIn("Cursed", result.stdout)  # a cursed item is passed over, not tried
        data, out = (saves / "SAVGAMJ.QSV").read_bytes(), []
        for at, size in characters(data):
            items = at + 0x19E
            effects = items + 17 * struct.unpack_from("<H", data, at + 8)[0]
            out.append((data[at:items], [data[i:i + 17] for i in range(items, effects, 17)],
                        [struct.unpack_from("<BHBB", data, e) for e in range(effects, at + size, 9)]))
        return out, state.read_text().splitlines()

    @unittest.skipUnless((ROOT / "DKKAssets" / "SAVE" / "SAVGAMA.PTY").exists(),
                         "needs Death Knights' saved games in DKKAssets/SAVE")
    def test_added_with_gauntlets(self):
        # Add Character, Dkk (7368:08dc, 604b:2198): a readied item with a power that the class
        # may not use is put by by the levels (8bcc:0a3b, 86b8:1965), its power taken off (16f7:
        # power 3, the strength again); a class that may use it keeps it, and a cursed one stays
        # (8bcc:09f7). dqk_add.py's run c compares such records with the original's.
        for name, number, class_, cursed, kept in (
                ("a mage", 6, 5, False, False), ("a cleric", 2, 0, False, False),
                ("a fighter too", 4, None, False, True), ("cursed", 6, 5, True, True)):
            with self.subTest(name):
                folder = self.folder / name
                self.death_knight(folder, number, self.GAUNTLETS, "HOLDER", class_, cursed)
                source = (ROOT / "DKKAssets" / "SAVE" / f"CHRDATA{number}.GAM").read_bytes()
                party, state = self.camp_saved("adae", folder)
                self.assertEqual(len(party), 1)
                record, items, _ = party[0]
                self.assertEqual([i[0x32 - 0x28] for i in items if i[0] == 0x48], [int(kept)])
                # The strength, its own and now (+0x78, 79), the exceptional one now and its own (+0x84, 85).
                own = (source[0x10], source[0x1D])
                self.assertEqual((record[0x78], record[0x85]), own)
                self.assertEqual((record[0x79], record[0x84]), (18, 100) if kept else own)
                self.assertIn("selected 0", state)
        # Two of them: the first stays the selected one (DS:ad67, put back at 8bcc:0a45) until
        # the second joins (604b:3491).
        folder = self.folder / "both"
        self.death_knight(folder, 6, self.GAUNTLETS, "HOLDER", 5)
        self.death_knight(folder, 2, self.GAUNTLETS, "SECOND", 0)
        party, state = self.camp_saved(r"ada\vae", folder)
        self.assertEqual(len(party), 2)
        self.assertIn("selected 1", state)

    @unittest.skipUnless((ROOT / "DKKAssets" / "SAVE" / "SAVGAMA.PTY").exists(),
                         "needs Death Knights' saved games in DKKAssets/SAVE")
    def test_imported_cloak(self):
        # The import's end (604b:0c5e-0cb3): a readied Cloak of Displacement is put by and
        # readied again, so its effect goes last, its value 0xff again; a cursed one is left. By
        # Add Character and by Load's Dkk (604b:2bcf), as dqk_add.py's runs c and d measured.
        own = [(0x5C, 0, 0xFF, 0), (0x5E, 0, 0xFF, 0), (0x83, 0, 0xFF, 1)]
        again = own + [(0x59, 0, 0xFF, 1)]
        for cursed, chain in ((False, again), (True, [(0x59, 0, 0x1F, 1)] + own)):
            with self.subTest(cursed=cursed):
                folder = self.folder / f"cloak-{cursed}"
                self.death_knight(folder, 5, self.CLOAK, "HOLDER", None, cursed)
                party, _ = self.camp_saved("adae", folder)
                self.assertEqual(len(party), 1)
                self.assertEqual([i[0x32 - 0x28] for i in party[0][1] if i[0] == 0x3A], [1])
                self.assertEqual(party[0][2], chain)
        folder = self.folder / "game"
        shutil.copytree(ROOT / "DKKAssets" / "SAVE", folder)
        self.death_knight(folder, 5, self.CLOAK)
        party, _ = self.camp_saved("lda", folder)
        self.assertEqual(len(party), 6)
        self.assertEqual(party[4][2], again)

    def saved_game(self, data, name="SAVGAMA.QSV"):
        saves = self.folder / "edited"
        saves.mkdir(exist_ok=True)
        (saves / name).write_bytes(bytes(data))
        return saves

    def test_missing_sprites(self):
        # Block 23's SETUP MONSTERS name sprites 43 and 23, which SPRIT.TLB lacks, but the SETUP
        # before each has shown its close-up by then, so neither is looked up (6c70:0266, 02f8):
        # MOVE FORWARD at the chest (21,14) goes on to the battle, at the golems' door (10,23)
        # to the second menu, as in the original.
        for x, y, end, pc in ((21, 15, "round: 1:", "a413"), (10, 24, "SILENT, UNMOVING", "a6e7")):
            with self.subTest(x=x, y=y):
                data = bytearray((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
                for at, value in ((0x16, 23), (0x15, 23), (0x13, 22), (0xC6, 22), (0x22, 1),
                                  (0x24, 0), (0x11, 0)):
                    data[at - 1] = value
                data[0x400:0x40D] = bytes([x, y, 0, 0, 0, 4, 0, 4, 0, 1, 0, 1, 0])
                saves = self.saved_game(data, "S.QSV")
                result = self.play("--seed", 3, "--load", saves / "S.QSV", "--play", "--saves", saves,
                                   "--keys", r"\^\r\rm\r\r", ASSETS)
                self.assertEqual(result.returncode, 0, result.stdout[-300:] + result.stderr)
                self.assertIn(end, result.stdout)
                self.assertIn(f"in block 23 at {pc})", result.stdout)

    def test_loaded_locals(self):
        # A loaded game's first block keeps its locals 0x97-0xc8 (6c70:0001
        # with DS:b1ed set by 604b:2e87): 0xc8 written in the saved game is
        # still there at block 4's first text (eclplay --vars).
        data = bytearray((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        data[0xc8 - 1] = 0x5a
        saves = self.saved_game(data)
        out = self.folder / "vars"
        result = self.play("--start-menu", "--saves", saves, "--vars", out, "--keys",
                           r"\k\ePLTAB", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(out.read_bytes()[0xc8 - 1], 0x5a)

    def test_loaded_scroll_and_short(self):
        # A saved game whose first character's first item is a scroll
        # holding a spell (604b:05fd): its contents read past and dropped,
        # "SCROLLS DROPPED!"; a party's size past its characters: the load
        # fails at the first missing one, cited.
        shipped = (ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes()
        at = 0x40f + 0x19e  # Roland's first item
        item = bytearray(shipped[at:at + 17])
        item[0] = 0x49
        item[0x35 - 0x28] = 1
        data = bytearray(shipped[:at]) + item + bytes(17) + shipped[at + 17:]
        data = data[:0x1f1d]
        result = self.play("--start-menu", "--saves", self.saved_game(data), "--keys",
                           r"\k\ePLTA", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("print: SCROLLS DROPPED!", result.stdout)
        data = bytearray(shipped)
        data[0x40d] = 0x40  # the item table after them read as characters, until short
        result = self.play("--start-menu", "--saves", self.saved_game(data, "SAVGAMB.QSV"),
                           "--keys", r"\k\ePLTB", ASSETS)
        self.assertEqual(result.returncode, 1)
        self.assertIn("SAVGAMB.QSV: character 9: the items end at byte 2815 (604b:05fd)",
                      result.stderr)


    def test_encamp(self):
        # The adventure's camp (Encamp, 6fea:0365's key 4, then 5f07:0b3b): its
        # menu's words, View and its sheet, Exit back to the commands; Magic
        # stops, cited; Save writes the game to a new slot (SAVGAMC.QSV). The
        # walk to the commands is dqk_camp.py's.
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        saves = self.saved_game((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        result = self.play("--start-menu", "--saves", saves, "--keys", walk + r"Ev\e\e", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("menu: View Magic Rest Alt Fix Load Save Exit", result.stdout)
        self.assertIn("choice: 0", result.stdout)
        self.assertEqual(result.stdout.count("choice: 7"), 2, result.stdout)
        self.assertIn("menu: Area Cast View Encamp Search Look Inv", result.stdout)
        result = self.play("--start-menu", "--saves", saves, "--keys", walk + "ESCN\\e", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertTrue((saves / "SAVGAMC.QSV").exists())
        # Magic (7070:1671) is the bar "Cast Memorize Scribe Display Rest Exit"; the keys run out there.
        result = self.play("--start-menu", "--keys", walk + "EM", ASSETS)
        self.assertIn("menu: Cast Memorize Scribe Display Rest Exit", result.stdout)
        self.assertNotIn("not yet ported", result.stderr + result.stdout)

    def test_encamp_marks(self):
        # The camp forgets the scrolls' marks (7070:0218, at the camp's start and end):
        # an item of type 0x27 (its type at +0x28) loses bit 7 of its spells at
        # 0x36-0x38, so the game saved from the camp holds them clear. The saved
        # game's first character's first item is made one with marks 0x81 and 0x83.
        data = bytearray((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        item = characters(data)[0][0] + 0x19E
        data[item] = 0x27
        data[item + 0x0E:item + 0x11] = bytes([0x81, 0x83, 0x00])
        saves = self.saved_game(data)
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        result = self.play("--start-menu", "--saves", saves, "--keys", walk + "ESCN\\e", ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        saved = (saves / "SAVGAMC.QSV").read_bytes()
        item = characters(saved)[0][0] + 0x19E
        self.assertEqual(saved[item], 0x27)
        self.assertEqual(saved[item + 0x0E:item + 0x11], bytes([0x01, 0x03, 0x00]))

    def test_encamp_load(self):
        # Save, then Exit (5f07:0ba6 clears the game saved, DS:ae5b), then Encamp and
        # Load: "Game not saved. Load anyway? " is asked, and No goes back to the menu
        # (7070:2f07), so the menu is shown four times and the run ends at Exit.
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        saves = self.saved_game((ASSETS / "SAVE" / "SAVGAMA.QSV").read_bytes())
        result = self.play("--start-menu", "--saves", saves, "--keys", walk + "ESCN\\eEln\\e",
                           ASSETS)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("not yet ported", result.stderr + result.stdout)
        self.assertEqual(result.stdout.count("menu: View Magic Rest Alt Fix Load Save Exit"), 4,
                         result.stdout)

    def test_encamp_arrows(self):
        # The camp's menu takes the arrow keys as the adventure's commands do: Down picks the
        # next member (5e22:067c, part 45a's member_key) and the menu is drawn again; Escape
        # leaves it for the commands. The log does not name the member; the repo test
        # test_member_keys (tests/test_dark_queen.c) checks which one is picked.
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        result = self.play("--start-menu", "--keys", walk + "E\\v\\e", ASSETS)
        self.assertNotIn("not yet ported", result.stderr + result.stdout)
        lines = result.stdout.splitlines()
        camp = "menu: View Magic Rest Alt Fix Load Save Exit"
        at = lines.index(camp)
        # The camp's menu drawn, Down's pick drawn again, then Escape's exit to the commands.
        self.assertEqual(lines[at + 1], camp)
        self.assertEqual(lines[at + 2], "choice: 7")
        self.assertTrue(lines[at + 3].startswith("menu: Area Cast View Encamp"), lines[at + 3])

    def camp_run(self, keys, *args):
        # The walk to the commands, then KEYS: the last screen and the state's mode and seed.
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        folder = pathlib.Path(self.enterContext(tempfile.TemporaryDirectory()))
        result = self.play("--start-menu", "--shots", folder / "shots", "--state", folder / "state",
                           "--keys", walk + keys, *args, ASSETS)
        self.assertNotIn("not yet ported", result.stderr + result.stdout)
        last = max((folder / "shots").glob("*.bmp"), key=lambda p: int(p.stem))
        state = dict(line.split(maxsplit=1) for line in (folder / "state").read_text().splitlines()
                     if line.split(maxsplit=1)[0] in ("mode", "seed"))
        return last.read_bytes(), int(state["mode"]), int(state["seed"], 16)

    def test_member_key_menus(self):
        # A member picked by a key (5e22:067c) in each menu that takes it is the one Down picks in
        # the camp's: the same screen whichever menu read the key. The commands take End (Down
        # turns the party there).
        for menu, picked, plain in ((r"Ea\v", r"E\va", "Ea"), (r"Eao\v", r"E\vao", "Eao"),
                                    (r"\#4fE", r"E\v", "E")):
            with self.subTest(menu):
                shot = self.camp_run(menu)[0]
                self.assertEqual(shot, self.camp_run(picked)[0])
                self.assertNotEqual(shot, self.camp_run(plain)[0])

    def test_rest_ticks_kept(self):
        # The ticks toward an interruption (DS:c2e8) outlive the camp (only the start and a new game
        # clear them, 6478:072f, 0920): with variable 0x2b 16, two camps of eight ticks (40 minutes)
        # draw one d100 at the second's end, and one camp draws none.
        rest = "r" + "a" * 8 + "r"
        seed = self.camp_run("E")[2]
        self.assertEqual(self.camp_run("E" + rest)[2], seed)
        self.assertEqual(self.camp_run("E" + rest + r"\eE" + rest)[2],
                         (seed * 0x6D25 + 1) & 0xFFFFFFFF)

    def test_rest_ticks_new_game(self):
        # Eight ticks rested before a Tdqk load still count after it: the second eight end in the
        # d100. A new game (the last member removed in main's camp: 64b2:04ec) clears them.
        rest = "r" + "a" * 8 + "r"
        again = "TAB" + r"\r\r\rP\r\r\r\r\rL\r\^\^\^" + "E" + rest
        seed = self.camp_run("Ely" + again)[2]
        self.assertEqual(self.camp_run("E" + rest + "ly" + again)[2],
                         (seed * 0x6D25 + 1) & 0xFFFFFFFF)
        self.assertEqual(self.camp_run("E" + rest + "lyTA" + "RY" * 6 + "L" + again)[2], seed)

    def test_rest_interrupted(self):
        # An interrupted rest (seed 3: the 16th tick's roll is 1) ends the camp's menu and runs the
        # vectors after it (5f07:0b5a): the text of saved game A's, in the adventure's mode.
        walk = r"\k\ePLTAB\r\r\rP\r\r\r\r\rL\r\^\^\^"
        result = self.play("--start-menu", "--seed", "3", "--keys", walk + "Erhaar", ASSETS)
        self.assertIn("print: YOU AWAKEN TO VULTURES PECKING AT YOUR FLESH!", result.stdout)
        self.assertEqual(self.camp_run("Erhaar", "--seed", "3")[1], 4)

    def test_ground(self):
        # The battle's ground (queen_arena.c, eclplay --ground): a made-up map of 50
        # by 25 terrain values, its view at 3, 2, drawn with DUNGCOM's set 4 (the
        # palettes of ALWAYS and FRAME under it) as tools/hlib.py draws each cell:
        # the terrain table's tile (DS:6197 of build/DQK_FULL.EXE, the 4th byte of
        # its entry; the port's own table is not the oracle) as record tile + 1 of
        # the set, its 24 by 24 pixels at 8 + 24 * column, 8 + 24 * row, in the
        # palette's colours (the shown bits 2-7 of each 8-bit value). A value of 0
        # or past 0x4c is drawn as 0x15 (5837:172c:1784-1790).
        exe = BUILD / "DQK_FULL.EXE"
        if not exe.exists():
            self.skipTest("build/DQK_FULL.EXE not built (make dqk-merged)")
        image = exe.read_bytes()
        ds = struct.unpack_from("<H", image, 8)[0] * 16 + 0x322E * 16
        terrain = image[ds + 0x6197:ds + 0x6197 + 308]
        self.assertEqual(len(terrain), 308)
        dungeon = hlib.Library(hlib.load(ASSETS / "DISK2" / "DUNGCOM.TLB").record(4))
        # The clouds and bodies (0x1b-0x1f, 0x46) stop the port (5837:172c, 137a).
        clouds = {0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x46}
        shown_value = lambda v: 0x15 if v == 0 or v > 0x4C else v
        # Values whose tile is in the set (tile + 1 is one of its records).
        usable = [v for v in range(1, 0x4D) if v not in clouds and
                  terrain[4 * v + 3] + 1 < len(dungeon.records)]
        view_x, view_y = 3, 2
        cells = [[usable[(x * 7 + y * 3) % len(usable)] for x in range(50)] for y in range(25)]
        # Out-of-range values in the map, outside the view: they draw as 0x15 where
        # the view has them.
        for x, y in ((0, 0), (49, 24), (1, 24)):
            cells[y][x] = (0x00, 0x4D, 0xFF)[x % 3]
        cells[view_y + 1][view_x + 1] = 0x00
        cells[view_y + 2][view_x + 5] = 0xFE
        mapfile = self.folder / "ground.txt"
        lines = [f"view {view_x} {view_y}"]
        lines += ["".join(f"{v:02x}" for v in row) for row in cells]
        mapfile.write_text("\n".join(lines) + "\n")
        bmp = self.folder / "ground.bmp"
        result = self.play("--ground", mapfile, "--ground-set", "dungcom4", "--screen", bmp,
                           ASSETS, 4)
        self.assertEqual(result.returncode, 0, result.stderr)
        base = {}
        for name in ("ALWAYS.TLB", "FRAME.TLB"):
            base.update(hlib.palettes(hlib.load(ASSETS / ("DISK1" if name[0] == "A" else "DISK3") / name)))
        colours = dict(base)
        colours.update(hlib.palettes(dungeon))
        shown = lambda q: bytes(((c >> 2) << 2) | ((c >> 2) >> 4) for c in q)
        got = pixels(bmp)
        for row in range(7):
            for col in range(7):
                value = shown_value(cells[view_y + row][view_x + col])
                tile = terrain[4 * value + 3]
                _, _, _, _, _, rows = hlib.picture(dungeon.records[tile + 1], dungeon)
                for j in range(24):
                    for i in range(24):
                        index = rows[j][i]
                        # The BMP stores blue, green, red.
                        want = shown(colours.get(index, (index, index, index)))[::-1]
                        y = 8 + 24 * row + j
                        at = (y * 320 + 8 + 24 * col + i) * 3
                        # pixels() gives the rows from the top.
                        self.assertEqual(got[at:at + 3], want, (row, col, i, j))
        self.assertEqual(self.play("--ground", mapfile, "--ground-set", "dungcom7", ASSETS, 4).returncode, 2)
        # A cloud or body in the view is drawn (the ground under it and COMSPR's overlay, 172c): the
        # run goes on for each, and nothing cites the old stop.
        for shown_cell in (0x1C, 0x46):
            cells[view_y + 3][view_x + 2] = shown_cell
            mapfile.write_text("\n".join([f"view {view_x} {view_y}"] +
                                         ["".join(f"{v:02x}" for v in row) for row in cells]) + "\n")
            result = self.play("--ground", mapfile, "--ground-set", "dungcom4", "--screen", bmp,
                               ASSETS, 4)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertNotIn("172c", result.stderr)

if __name__ == "__main__":
    unittest.main()
