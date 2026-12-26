#!/usr/bin/env python3
"""The Dark Queen of Krynn's Add Character (dqk 7368:08dc, 604b:2021: the
character read, its stats 177e:0be2 and its levels 8bcc:07f1 recomputed)
in the original against eclplay --game dark-queen --start-menu (DARK-
QUEEN.md's step 2: dqk-create; docs/checks.md, "Checks against the
original": dqk_add), compared in RGB with the game's own mouse cursor (the
port's with --mouse).

From the camp with no party: Add, Tdqk (shipped saved characters), then
Dkk (characters of Death Knights' saved game A copied as roster files into
DKK\\SAVE: 604b:0b82), then Save Current Game as J. Two runs: Roland of
Dust and Walker Keys with Celeste, Flavius, Lillith and Neacail; and
Balthir Nomoon (a ranger), Cinder, Roark, Roland (a knight of the Sword,
his file's order patched) with Celeste and Lillith made a paladin of the
twelfth level (the roster file patched), whose levels give spells to
know. Two more (part 53d) with items of a power readied (ITEM0.DAX's): c,
Lillith a pure cleric and Celeste a pure mage with the Gauntlets of Ogre
Power, which neither may use here and the levels put by (86b8:1965, 16f7),
Flavius with them, who may, and Neacail with the Cloak of Displacement,
which the import puts by and readies again (604b:0c6d-0cb3: its effect goes
last, its value 0xff again); d, Load's Dkk (604b:2bcf) of saved game A with
that cloak on Neacail. The files are patched on disk for both, no memory.
Compared: every screen, the random seed at the end, and the saved game
written (from its party's size: the characters as the original holds them
once added, but the heap's far pointers). About two minutes.

    python3 tools/dosbox/checks/dqk_add.py [--workdir DIR] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what
differs."""
import argparse
import pathlib
import shutil
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import checklib  # noqa: E402
import dqk_lib  # noqa: E402
from dqk_train import CURSOR, GAME, SEED, characters, pointer_mask  # noqa: E402

cokbox = checklib.cokbox
ROOT = cokbox.ROOT
DKK = ROOT / "DKKAssets" / "SAVE"

# Each run: the roster's characters (name: Death Knights' CHRDATAA<n>), the
# keys (what, typed), and the patches.
RUNS = {
    "a": dict(
        roster={"CELESTE": 6, "FLAVIUS": 4, "LILLITH": 2, "NEACAIL": 5}, patch=lambda s, r: None,
        steps=[("the camp", "p"), ("Add", "a"), ("Tdqk", "t"), ("down 1", "v"), ("down 2", "v"),
               ("down 3", "v"), ("Add Roland", "a"), ("down 4", "v"), ("down 5", "v"),
               ("Add Walker", "a"), ("Exit", "e"), ("Add again", "a"), ("Dkk", "d"),
               ("Add Celeste", "a"), ("down to Flavius", "v"), ("Add Flavius", "a"),
               ("down to Lillith", "v"), ("Add Lillith", "a"), ("down to Neacail", "v"),
               ("Add Neacail", "a"), ("Save Current Game", "s"), ("save J", "j")]),
    "b": dict(
        roster={"CELESTE": 6, "LILLITH": 2}, patch="knights",
        steps=[("the camp", "p"), ("Add", "a"), ("Tdqk", "t"), ("Add Balthir", "a"),
               ("down 1", "v"), ("Add Cinder", "a"), ("down 2", "v"), ("Add Roark", "a"),
               ("down 3", "v"), ("Add Roland", "a"), ("Exit", "e"), ("Add again", "a"),
               ("Dkk", "d"), ("Add Celeste", "a"), ("down to Lillith", "v"),
               ("Add Lillith", "a"), ("Save Current Game", "s"), ("save J", "j")]),
    "c": dict(
        roster={"CELESTE": 6, "FLAVIUS": 4, "LILLITH": 2, "NEACAIL": 5}, patch="powers", members=4,
        steps=[("the camp", "p"), ("Add", "a"), ("Dkk", "d"), ("Add Celeste", "a"),
               ("down to Flavius", "v"), ("Add Flavius", "a"), ("down to Lillith", "v"),
               ("Add Lillith", "a"), ("down to Neacail", "v"), ("Add Neacail", "a"), ("Exit", "e"),
               ("Save Current Game", "s"), ("save J", "j")]),
    "d": dict(
        roster={}, patch="cloak",
        steps=[("the camp", "p"), ("Load", "l"), ("Dkk", "d"), ("Load A", "a"),
               ("Save Current Game", "s"), ("save J", "j")]),
}
# ITEM0.DAX's entries 71 (the Gauntlets of Ogre Power: +0x38 0x83) and 78 (the Cloak of
# Displacement: type 0x3a, +0x37 the effect 0x59, +0x38 0x80), 17 bytes at an item's +0x2e.
GAUNTLETS = bytes.fromhex("484e5a4803000006000200004c1d000083")
CLOAK = bytes.fromhex("3a3a5a2c02020006000100002e22005980")
# The cloak's effect as a battle in Death Knights leaves it (0x59, the first attack missed: 0x1f).
DISPLACED = bytes([0x59, 0, 0, 0x1F, 1, 0, 0, 0, 0])


def roster_files(out, roster):
    """Death Knights' saved characters CHRDATAA<n>.GAM as roster files
    (<NAME>.PC with its .WIZ, .JNK and .EFF)."""
    out.mkdir(parents=True, exist_ok=True)
    for name, n in roster.items():
        for extension, source in (("PC", "GAM"), ("WIZ", "WIZ"), ("JNK", "JNK"), ("EFF", "EFF")):
            path = DKK / f"CHRDAT{'A'}{n}.{source}"
            if path.exists():
                shutil.copyfile(path, out / f"{name}.{extension}")


def patch_files(saves, roster):
    """The files of run b patched: Roland a knight of the Sword (+0x19a), and
    Lillith's paladin level 12 (Death Knights' +0x48)."""
    path = saves / "ROLANDOF.QCH"
    data = bytearray(path.read_bytes())
    data[0x19A] = 2
    path.write_bytes(data)
    path = roster / "LILLITH.PC"
    data = bytearray(path.read_bytes())
    data[0x48] = 12
    path.write_bytes(data)


def ready(path, entry, name):
    """The item of ENTRY, readied, after those of the .JNK file PATH."""
    item = bytearray(63)
    item[0:1 + len(name)] = bytes([len(name)]) + name
    item[0x2E:0x3F] = entry
    item[0x34] = 1
    path.write_bytes(path.read_bytes() + item)


def cloak_files(roster, base):
    """BASE's files with the Cloak of Displacement readied, its effect first in the .EFF."""
    ready(roster / f"{base}.JNK", CLOAK, b"Cloak")
    path = roster / f"{base}.EFF"
    path.write_bytes(DISPLACED + path.read_bytes())


def powers_files(roster):
    """Run c's files: a pure mage (Celeste), a pure cleric (Lillith) and Flavius with the
    Gauntlets of Ogre Power readied (strength 18(00) now, their own below it); Neacail's cloak."""
    for name, class_ in (("CELESTE", 5), ("LILLITH", 0), ("FLAVIUS", None)):
        path = roster / f"{name}.PC"
        data = bytearray(path.read_bytes())
        if class_ is not None:
            data[0x21] = class_
            for at in (0x45, 0x4D):
                data[at:at + 8] = bytes(9 if i == class_ else 0 for i in range(8))
        data[0x11], data[0x1C] = 18, 100
        path.write_bytes(data)
        ready(roster / f"{name}.JNK", GAUNTLETS, b"Gauntlets")
    cloak_files(roster, "NEACAIL")


class DarkBox(cokbox.Box):
    """The box with Death Knights' roster files in C:\\DKK\\SAVE (DQK.CFG's
    path), there before DOSBox-X reads its drive."""
    roster = None

    def prepare(self):
        super().prepare()
        shutil.copytree(self.roster, self.cdrive / "DKK" / "SAVE", dirs_exist_ok=True)


def play(work, name, run, verdict, verbose):
    steps = run["steps"]
    roster, saves = work / f"roster-{name}", work / f"saves-{name}"
    roster_files(roster, run["roster"])
    shutil.copytree(dqk_lib.ASSETS / "SAVE", saves, dirs_exist_ok=True)
    if run["patch"] == "knights":
        patch_files(saves, roster)
    elif run["patch"] == "powers":
        powers_files(roster)
    elif run["patch"] == "cloak":
        for path in [*DKK.glob("CHRDATA*"), DKK / "SAVGAMA.PTY"]:
            shutil.copyfile(path, roster / path.name)
        cloak_files(roster, "CHRDATA5")
    own = work / f"port-saves-{name}"
    shutil.copytree(saves, own, dirs_exist_ok=True)
    keys = "\\k\\e" + "".join("\\v" if k == "v" else k for _, k in steps)
    shots = work / f"port-shots-{name}"
    if shots.exists():
        shutil.rmtree(shots)
    subprocess.run([str(cokbox.ECLPLAY), *GAME, "--mouse", "--seed", str(SEED), "--saves", str(own),
                    "--state", str(work / f"port-state-{name}-camp.txt"), "--start-menu",
                    "--keys", keys[:len("\\k\\e") + 1], str(dqk_lib.ASSETS)],
                   capture_output=True, cwd=ROOT, timeout=300, check=True)
    result = subprocess.run([str(cokbox.ECLPLAY), *GAME, "--mouse", "--seed", str(SEED),
                             "--saves", str(own), "--import", str(roster), "--shots", str(shots),
                             "--state", str(work / f"port-state-{name}.txt"),
                             "--start-menu", "--keys", keys, str(dqk_lib.ASSETS)],
                            capture_output=True, text=True, cwd=ROOT, timeout=300)
    (work / f"port-{name}.txt").write_text(result.stdout + result.stderr)
    port = [cokbox.RGBScreen.load(p) for p in
            sorted(shots.glob("*.bmp"), key=lambda p: int(p.stem))]
    DarkBox.roster = roster
    original = work / f"original-{name}"
    original.mkdir(exist_ok=True)
    with DarkBox(workdir=work / f"box-{name}", game="dark-queen", verbose=verbose, seed=SEED,
                 saves=[saves], timeout=900) as box:
        for _ in range(600):
            shot = box.screenshot()
            if (shot.width, shot.height) == (320, 200) and len(shot.colours()) >= 8:
                break
            box.settle(0.1)
        dqk_lib.escape_title(box)
        freeze = (box.ds - 0x422E + 0x261B) * 16 + 0x05BE
        if box.read(freeze, 1) != b"\x55":
            raise cokbox.BoxError("261b:05be is not where it was expected")
        box.write(freeze, b"\xcb")
        for i, (what, key) in enumerate(steps):
            box.keys("\\v" if key == "v" else key)
            shot = box.settled(tolerance=64)
            shot.save_png(original / f"{i:02d}-{checklib.slug(what)}.png")
            if i == 0:
                camp = box.ds_dword(dqk_lib.DS_SEED)
            verdict.screen(f"{name}: {what}", shot, port[i + 2] if len(port) > i + 2 else None,
                           masks=[CURSOR], work=work)
        seed = box.ds_dword(dqk_lib.DS_SEED)
    # The original's seed is set at the title, whose pictures draw from it as each comes (the colour
    # cycles' random(8), 261b:00b1) until Escape ends it: so it is read at the camp. No draw is made from
    # there to the end in either.
    ends = [(work / f"port-state-{name}{which}.txt").read_text().splitlines()[1] for which in ("-camp", "")]
    verdict.check(seed == camp and ends[0] == ends[1], f"{name}: RandSeed as it was at the camp",
                  f"{seed:08x}, at the camp {camp:08x}; the port's {ends[1]}, at the camp {ends[0]}")
    theirs = work / f"box-{name}" / "c" / "DQK" / "SAVE" / "SAVGAMJ.QSV"
    ours = own / "SAVGAMJ.QSV"
    a, b = (p.read_bytes() if p.exists() else b"" for p in (theirs, ours))
    mask = pointer_mask(b) if b else set()
    # From the party's size: the variables and the square before it are the
    # new game's, which Begin Adventuring has not entered; to the end of the
    # item table's 255 entries, which fill the file after the characters
    # (604b:31a7): in a smaller party's file the heap past it follows.
    end = min(len(a), len(b))
    if b:
        end = min(end, sum(characters(b)[-1]) + 255 * 17)
    differing = [i for i in range(0x40D, end) if i not in mask and a[i] != b[i]]
    verdict.check(len(a) == len(b) == 7965 and not differing and len(characters(b)) == run.get("members", 6),
                  f"{name}: the saved game written (SAVGAMJ.QSV)",
                  f"{len(a)} and {len(b)} bytes, differing at {[hex(i) for i in differing[:16]]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    parser.add_argument("--runs", nargs="*", choices=RUNS, default=list(RUNS))
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_add")
    verdict = checklib.Verdict()
    for name in opts.runs:
        play(work, name, RUNS[name], verdict, opts.verbose)
    return verdict.finish()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
