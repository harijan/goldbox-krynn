#!/usr/bin/env python3
"""The Dark Queen of Krynn in 16 colours, EGA's and the Tandy's (part 55b4 of DARK-QUEEN.md's step 6; docs/checks.md,
"Checks against the original": dqk_display): other dqk_* scripts' flows, run with the original on that machine and the
files INSTALL.EXE's own converter makes for it (tools/dosbox/dqkart.py), against the port on the user's own VGA files
(DQKAssets, linked) with DQK.CFG's first word changed to the display. So the port's converter, its decoder, its
configuration and its 16-colour drawing are all in what is compared.

A flow is DISPLAY-SCRIPT[-FLOW] (FLOWS): the display (ega or tandy), the script whose flows it runs (views, play,
create or camp) and that script's flow, if it has one. One flow a run (--flows, required). In this process, before the
script's own main() runs: the original's folder is converted (one box, a few seconds) and its DQK.CFG set; the port's
folder is made of links to DQKAssets (without the sources), its DQK.CFG a changed copy; the game's profile takes the
display, the converted folder and started() (below); and what depends on the display is set: the title draws no
random numbers in 16 colours (dqk_levels.MENU_DRAWS), and the sounds' counts are the original's in 16 colours
(SOUND_COUNTS: the random numbers run otherwise than in VGA, so the fights do too).

    python3 tools/dosbox/checks/dqk_display.py --flows ega-views [--workdir DIR] [--verbose]

Ends with VERDICT: AGREES, or VERDICT: DIFFERS new (...) listing what differs."""
import argparse
import importlib
import pathlib
import shutil
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import checklib  # noqa: E402
import dqk_levels  # noqa: E402
import dqk_lib  # noqa: E402
import dqkart  # noqa: E402

cokbox = checklib.cokbox

FLOWS = ["ega-views", "tandy-views", "ega-play-newgame", "tandy-play-newgame", "ega-play-fight",
         "tandy-play-fight", "ega-play-ending", "tandy-play-overland", "ega-create-fighter",
         "ega-camp", "tandy-camp"]
WORD = {"ega": 1, "tandy": 2}           # DQK.CFG's first word: the display (1 EGA, 2 Tandy)
MODE = {"ega": 0x0D, "tandy": 9}       # the BIOS mode the original sets (65fa:00a1)
NO_SOUND = 6                            # DQK.CFG's second word: the sound (6 is none)
# In VGA the title's colour cycles draw random numbers, and the waits' too; in 16 colours nothing cycles, and the
# sounds' counts are those of the original in 16 colours (measured in the original, the same on both displays).
SOUND_COUNTS = {"newgame": 81, "fight": 347, "overland": 2, "ending": 68}
TANDY_MESSAGE_KEY = cokbox.key_word(" ")  # Space: past "There is not enough memory to load sound driver"


def configured(folder, display):
    """FOLDER's DQK.CFG with the display and no sound. A link is removed before the file is written in its place:
    writing through it would change the user's own file."""
    cfg = folder / "DISK1" / "DQK.CFG"
    data = bytearray(cfg.read_bytes())
    data[0:4] = bytes((WORD[display], 0, NO_SOUND, 0))
    cfg.unlink()
    cfg.write_bytes(data)
    return folder


def port_folder(folder, display):
    """The user's files as links, the sources left out: the port converts the files itself. DQK.CFG is a copy,
    changed (configured)."""
    shutil.rmtree(folder, ignore_errors=True)
    shutil.copytree(dqk_lib.ASSETS, folder, ignore=shutil.ignore_patterns("*.c", "*.h"),
                    copy_function=lambda src, dst: pathlib.Path(dst).symlink_to(pathlib.Path(src).resolve()))
    return configured(folder, display)


def started(display):
    """What each box does once it is up: waits for the original to be in the display's BIOS mode (a check of 16 colours
    in VGA would agree with nothing) and, on the Tandy, passes its message. A 640K Tandy has too little memory left for
    the sound driver (2023:016f), whatever DQK.CFG says: "There is not enough memory to load sound driver", waiting for
    a key, once. Space is typed until the game is past it (DS:a847 is not 0). Else BoxError."""
    def wait(box):
        for _ in range(300):
            box.settle(0.1)
            if box.byte(0x449) != MODE[display]:
                continue
            if display == "ega" or box.ds_byte(0xA847):
                return
            if box.hook("polls"):
                box.push_key(TANDY_MESSAGE_KEY)
                box.settle(0.3)
        raise cokbox.BoxError(f"the original did not start in mode {MODE[display]:#x}")
    return wait


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--flows", required=True, choices=FLOWS, metavar="FLOW",
                        help="one of: " + ", ".join(FLOWS))
    parser.add_argument("--workdir")
    parser.add_argument("--verbose", "-v", action="store_true")
    opts = parser.parse_args()
    dqk_lib.need_assets()
    work = checklib.workdir(opts.workdir, "dqk_display")
    display, script, *flow = opts.flows.split("-")
    if (work / "files").exists():
        shutil.rmtree(work / "files")
    # The original's folder: converted by INSTALL.EXE's converter, before the profile takes the display (the
    # converter's own box is VGA).
    files = configured(dqkart.convert(display, work / "files"), display)
    profile = cokbox.GAMES["dark-queen"]
    profile.update(machine=display, assets=str(files), started=started(display))
    dqk_lib.ASSETS = port_folder(work / "port", display)
    dqk_levels.MENU_DRAWS = 0
    module = importlib.import_module(f"dqk_{script}")
    if script == "play":
        module.SOUND_COUNTS = SOUND_COUNTS
    sys.argv = [f"dqk_{script}.py", "--workdir", str(work / "run")] + (["--flows", flow[0]] if flow else [])
    return module.main()


if __name__ == "__main__":
    sys.exit(checklib.run(main))
