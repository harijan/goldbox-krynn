# Champions of Krynn port: developer notes

How the port is built, how each part follows the original, and how it is
checked. To build and play the game, see [README.md](README.md).

The native tools are a C17 DAX archive reader, decompressor, image
exporter, picture and text compositor, ECL script interpreter and
disassembler, and a headless script player that shows the scripts' text,
menus, pictures, 3D view and party on the adventure screen, and plays the
game from its title and start menu; and `krynn`, which plays the game in a
window with SDL2, from the title, with the keyboard, the mouse or a joystick
(see [The mouse and the joystick](docs/front-end.md#the-mouse-and-the-joystick)) and with its sound: the
Tandy's three voices and noise, the AdLib's YM3812 or the PC speaker, the
effects and the title's music (Death Knights' songs too) (see [Playing](docs/front-end.md#playing) and [Sound](docs/sound.md#sound)), in the display mode `KRYNN.CFG`
names: EGA, the Tandy's or CGA's four colours (see [Display modes](docs/front-end.md#display-modes)), after
the original's text-mode setup when there is no `KRYNN.CFG` (see [Startup
and the setup](docs/front-end.md#startup-and-the-setup)). The original DOS executable, decompiler output, and game
data are reference inputs, kept in `COKAssets/`; saved games from the
original, if any, go in `SAVE/`. The sequels' files go in `DKKAssets/`
(Death Knights of Krynn: see [Games](docs/games.md#games)) and `DQKAssets/` (The Dark Queen
of Krynn, which `krynn --game dark-queen` plays and `ecldump` and `eclplay` read headless: see [The Dark
Queen](docs/games.md#the-dark-queen)); like `COKAssets/`, they are not in git.
The plan for playing Death Knights of Krynn too, and what it shares with
this game, is in [DEATH-KNIGHTS.md](DEATH-KNIGHTS.md).

## Build and verify

Run from the project directory, with a C compiler and Make installed:

```sh
make
./build/daxcheck COKAssets/TITLE.DAX
./build/daxcheck --list COKAssets/TITLE.DAX
./build/daximages COKAssets/TITLE.DAX build/title
./build/daximages --entry 0 --frame 0 COKAssets/PIC1.DAX build/portrait
./build/daxcompose build/demo.bmp fill 0 0 40 200 1 \
    draw COKAssets/PIC1.DAX 0 4 1 1 sprite COKAssets/SPRIT1.DAX 0 0 4 12 \
    text COKAssets/8X8D1.DAX 0 1 23 14 0 "Champions of Krynn"
./build/ecldump --block 16 COKAssets/ECL1.DAX
./build/ecldump --summary COKAssets/ECL*.DAX
./build/eclplay --test-party 4 --keys '\r\r\r\r\r' --shots build/shots COKAssets 16
./build/eclplay --play --set 4be6=1 --keys '\r\rm\^\r\^\^' COKAssets 32
./build/eclplay --load SAVE/SAVGAMA.DAT --play --keys '\r\r\r' COKAssets
./build/eclplay --play --set 4be6=1 --saves build --keys '\rerharsan\e' COKAssets 32
./build/eclplay --test-party 4 --play --set 4bf2=11 --set 4bc3=1 --set 4bc4=3 \
    --set 4c2d=1 --keys 'nm98y' COKAssets 16
mkdir -p build/roster
./build/eclplay --start-menu --saves build/roster \
    --keys '\kxP\r\v\v\v\v\v\v\r\r\v\r\rNBOB\r\eYY\vS\rE\v\v\v\v\v\vS' COKAssets
./build/eclplay --start-menu --saves build/roster --wav build/title.wav --keys '\t' COKAssets
./build/eclplay --start-menu --display cga --saves build/roster --shots build/cga \
    --keys '\kxP\r\v\v\v\v\v\v\r\r\v\r\rNBOB\r\r\e' COKAssets
rm -f build/krynn.cfg
./build/eclplay --start-menu --config build/krynn.cfg --keys '243d:\\krynn\r\t' COKAssets
./build/eclplay --start-menu --mouse --shots build/mouse --keys '\kx\m190,195,1.' COKAssets
./build/ecldump --game death-knights --block 48 DKKAssets/ECL2.DAX
./build/eclplay --game death-knights --set 4be6=1 --screen build/dkk48.bmp --keys '\r' DKKAssets 48
./build/eclplay --game death-knights --character DKKAssets/SAVE/CHRDATA1.GAM \
    --character DKKAssets/SAVE/CHRDATA2.GAM --play --keys 'ev\r\e' DKKAssets 17
./build/ecldump --game dark-queen --block 4 DQKAssets/DISK3/ECL.GLB
./build/eclplay --game dark-queen --set 22=1 --screen build/dqk4.bmp --keys '\r' DQKAssets 4
./build/eclplay --game dark-queen --start-menu --shots build/dqk-title \
    --keys '\k \k \k \k \k \k \k \k Q' DQKAssets
./build/eclplay --game dark-queen --character DQKAssets/SAVE/BALTHIRN.QCH \
    --start 9695 --set bf=0 --keys '\r' DQKAssets 5
./build/eclplay --game dark-queen --start-menu --mouse --shots build/dqk-camp \
    --keys '\k\ePL\eEY' DQKAssets
./build/eclplay --game dark-queen --set 3e=f0 --screen build/dqk-overland.bmp DQKAssets 5
./build/eclplay --game dark-queen --start-menu --vars build/dqk.vars --keys '\k\ePLTA' DQKAssets
./build/eclplay --game dark-queen --start-menu --mouse --shots build/dqk-party \
    --keys '\k\ePLTAV\eB\r\r\rP\r\r\r\r\rL\r\^\^\^' DQKAssets
mkdir -p build/dqk-saves; ./build/eclplay --game dark-queen --start-menu --mouse \
    --saves build/dqk-saves --keys \
    '\k\ePC\m30,75,1.\m170,43,1.\m30,167,1.\m30,103,1.\m30,131,1.ddZarth\r\>dy' DQKAssets
./build/krynn --game dark-queen
python3 tools/hlib.py list DQKAssets/DISK1/TITLE.TLB
python3 tools/hlib.py pngs DQKAssets/DISK1/TITLE.TLB build/dqk-title \
    --palette DQKAssets/DISK1/ALWAYS.TLB --palette DQKAssets/DISK3/FRAME.TLB
python3 tools/funcmatch/funcmatch.py match DKKAssets/death-START_FULL.EXE.c \
    DQKAssets/DQK_FULL.EXE.c --out build/dkk_dqk.tsv
make test
make sanitize
make krynn
./build/krynn
make dosbox-selftest
make dqk-checks
```

Run `make -j16 test` (`-j` the machine's cores, `nproc`), and `make -j16
sanitize`. Make compiles each source once for each set of flags, into
`build/obj/` (`CFLAGS`), `build/obj-asan/` (`ASAN_FLAGS`: `make
sanitize`'s AddressSanitizer and UBSan) and `build/obj-tsan/`
(`TSAN_FLAGS`: `build/krynn_tsan`), each with its headers in a `.d` file
(`-MMD -MP`), and links every program from those objects, so that a
change recompiles only the objects that include it; SDL2's flags go to the
three files that include `SDL.h` (`src/krynn.c`, `src/keymap.c`,
`tests/test_keymap.c`). Each test program's run, and each test script's,
is a target of its own (`run-NAME`; `tests/test_eclplay.py` in four parts,
`COK_TEST_SHARD=K/N` running every Nth test from the Kth), so that `make
-j` runs them side by side; plain `make test` runs them one after another.
`run-test_eclplay` then checks, from the ids each part lists, that the
parts ran each of its tests once. `tests/test_krynn.py` plays in real time
and runs last, alone, once the others are done, its own tests side by
side, each in a process of its own (`COK_TEST_JOBS` at once, by default
half the cores up to 8; `COK_TEST_JOBS=1` one after another, and a test
named runs alone): they are mostly asleep, a hundred seconds one after
another, 22 s at 8. A clean `make -j16 test` takes about 30 s on a
16-core host (`make -j16 sanitize` 20 s). Beside others a failing run's lines are mixed with
theirs, and its `Error` line is not the last: `make -j16 -Otarget test`
shows each run's output whole once it ends (and `tests/test_krynn.py`'s
progress only at its end, so it is not the default). The tests'
temporary files go to `build/tmp` (`TEST_TMPDIR`, as `TMPDIR`; the C
tests' folders through `tests/test_temp.h`): the dev container's `/tmp`
is a FUSE overlay, several times slower to write their many small files.

`make krynn` builds `build/krynn`, the playable front end (see [Playing](docs/front-end.md#playing)), which
needs SDL2 2.0.18 or later and finds it with `pkg-config sdl2` (Debian and
Ubuntu: `libsdl2-dev`; Fedora: `SDL2-devel`; macOS: Homebrew's `sdl2` and
`pkg-config`). Nothing else needs SDL2: `make`, `make test` and `make
sanitize` work without it, and then skip `build/krynn` and its tests, saying
so. With it, `make test` also builds the front end and checks it under
SDL's dummy video driver (`tests/test_keymap.c`, `tests/test_krynn.py`).
The dev container installs `libsdl2-dev` but has no display: build and run
`krynn` on the host (`make krynn && ./build/krynn` from the project directory,
with the game's files in `COKAssets/`), or give the container the host's X
server (on a Linux host, run it with `-v /tmp/.X11-unix:/tmp/.X11-unix -e
DISPLAY=$DISPLAY` and allow it with `xhost +local:`; or `ssh -X` into a
machine with the build). SDL picks Wayland, X11 or the console's driver
itself; `SDL_VIDEODRIVER` overrides it; likewise PulseAudio, PipeWire or
ALSA for the sound, `SDL_AUDIODRIVER` overriding it (the container has no
sound device: `krynn` says so and plays silently; `SDL_AUDIODRIVER=disk`
writes the samples to `sdlaudio.raw` or `SDL_DISKAUDIOFILE`, 16-bit mono
at 44,100 Hz).

The Dark Queen of Krynn's research tools (see
[DARK-QUEEN.md](DARK-QUEEN.md)) are Python 3 with the standard library
only: `tools/hlib.py` reads its HLIB libraries (`.TLB`, `.GLB`): lists
their records, extracts one, and renders its pictures (every format,
1,857 pictures in all) as PNGs in their palettes (`tests/test_hlib.py`,
in `make test`, on made-up libraries and, where `DQKAssets/` holds them,
on the game's, skipped saying so otherwise; `replace` rewrites one record);
`eclplay --game dark-queen --ground FILE --ground-set dungcom4 --screen OUT.bmp DQKAssets 4` draws a battle's ground from a map file (a line "view X Y", then 25 lines of 50 terrain values in hex) through the game's arena hooks (queen_arena.c, the set and palette of `arena_tiles`; the set names are DUNGCOM 1-6, WILDCOM 1, 2, 4 or 5); `dqk_fight.py`'s flow `ground` writes that file from the original's first turn, names the set from the original's DS:ca03 and var 0x22, and compares the screens; `tests/test_dark_queen.py`'s `test_ground` checks it against tools/hlib.py's drawing of a made-up map, with the terrain table read from build/DQK_FULL.EXE (DS:6197), and `tests/test_queen_arena.c` checks the palette's seed draws;
`eclplay --game dark-queen --field FILE` (with `--load`, `--play` and the keys to a battle's placement) writes the battlefield as the run left it: RandSeed, the view's origin, the header's cursor, cursor size and see-all (+6, +7, +8) the 50 by 25 cells and occupants in hex, and the combatants (a line each: `n x y size`, DS:c3f1 + 6n below the count DS:c3ef), then the bodies (a count, then `k party-index x y cell` a line each: the body table, DS:c526 + 9k below the count DS:c5d3; `melee-dying` compares them); `dqk_fight.py`'s flow `field` compares them with the original's trap at `59c7:1e94` (the arena's redraw, after the placement at `59c7:1864`). `--icons FILE` (the same run) writes the combat icons' table (dark_queen.c's `queen_icon`), a line per slot 0-0x25 and image 0-1: `slot image hex`, the record with its header, `-` when the slot is empty. `--blocks FILE` (the same run) writes each party record's combat block in Dark Queen's layout, 0x18 bytes a record in list order: the named bytes at their offsets (spell +0x00, facing +0x0a, not_party +0x14, in_battle +0x17, rules.h's `cok_combat_block`), the rest 0 (unnamed); the flows `field`, `load`, `clear`, `six` and `encounter` check each block against the original's at +0x40 (at the arena's redraw, 59c7:1e94). `--turns FILE` (the same run, at the first turn's stop) writes the turn list as the round's start left it (5045:0447's DS:bd99 + 4n): a line `n index initiative` per entry, index the record's place in `--records`' order; `turns_agree` (`dqk_fight.py`) compares it with the original's list. `--state FILE` (the same run) writes the end-of-combat flags (DS:af3f, c7de, c7df, b1da and b7a7), the mode, the COMPARE flags and RandSeed; `dqk_treasure.py` compares them with the original's at the treasure's stops. `--items FILE` (any game; written when asked) writes the pool's items, then each party record's, as their file bytes (the item record's file_size at file_at) in hex: a line `pool` with the pool's items in order, then a line a record (its index, then its items), each item one token of hex digits; `dqk_treasure.py`'s flow `items` compares them with the original's lists (`pool_items`, `member_items`). `--effects FILE` (the same run, or any `--load`) writes each record's effect chain in list order: a line a record (its index, the party's then the monsters'), then each node in chain order as `id,minutes,value,flag` in hex (the flag is the node's on-remove byte, 0 or 1; a record with none is its index alone). `dqk_fight.py`'s `chains_agree` compares it with the original's chains (`dqk_fight_lib.effect_chains`: the same four fields, in order) in the flows that reach the first turn (`load`, `clear`, `six`, `encounter`, `field`'s placements, `turns`, `round`), so the GORGONs' 0xcb and the SHARKMEN's and dragons' effects are checked against the original's lists, and in the `timer` flow (`dqk_fight.py`: ECL_CLOCK 1 2 with rewritten nodes and record bytes, `dqk_modify.modified`), which compares the chains before and after ten minutes, the records of members 4 and 5, the clock variables and RandSeed.
`tools/dqkecl.py` writes ECL test blocks for `dqk_ecl`, `dqk_ecl_input`, `dqk_ecl_text`, `dqk_ecl_flow`, `dqk_ecl_misc`, `dqk_ecl_party`, `dqk_ecl_items`, `dqk_fight` and `dqk_program0` (see [docs/checks.md](docs/checks.md));
`tools/funcmatch/` matches
two games' routines by Ghidra's C and scans the port's citations
([its README](tools/funcmatch/README.md): the method and the noise floor).
`make dqk-checks` runs the original in DOSBox-X and compares its title,
texts, 3D view, menus, input, big picture, saved game, camp and party to
the first fight, and Train Character, Knight new Order and Add (the levels)
with `eclplay --game dark-queen`'s (see [DOSBox-X
harness](docs/dosbox.md#dosbox-x-harness)). `krynn --game dark-queen`
plays the game in 256 colours, or in 16 as on EGA and the Tandy, from the title or from a saved game
(`DQKAssets/DISK1/DQK.CFG` read
as the game reads it; the saved games in `--saves`, which the camp's Save
and Remove write: `--saves DQKAssets/SAVE` for the shipped one, which
eclplay reads there without `--saves`; see [Dark Queen's saved games and
party](docs/games.md#dark-queens-saved-games-and-party)).

`daxcheck` reads archives without modifying them. It validates every directory
entry and decompresses every record, checking the decoded byte count. It exits
nonzero if any file or record fails. `--list` prints metadata for each validated
record; directory entry numbers are zero-based. Duplicate IDs are retained.
`make test` includes synthetic malformed inputs, all supplied DAX archives,
export checks for all 26 supported graphics archives (2,363 images), and
tests of the picture, text, menu, 3D view, overhead map, party and spell
effect routines, the sound (`tests/test_sound.c`: the drivers' port writes
against the original's, recorded in an emulator, and the synthesis; the
AdLib's chip in `tests/test_opl2.c`; Death Knights' songs' driver in
`tests/test_songs.c`, against its original's, skipped without `DKKAssets/`),
`KRYNN.CFG` and `DQK.CFG` (`tests/test_config.c`), the games' descriptors and `--game`
(`tests/test_rules.c`, see [Games](docs/games.md#games)), The Dark Queen of Krynn's
libraries, pictures, palettes and colour cycles (`tests/test_vga.c`: made-up records,
and its 1,827 pictures where `DQKAssets/` holds them), the installer's art converter
for EGA and the Tandy (`tests/test_ega.c`: made-up libraries against the installer's own
bytes, the 19 libraries' sizes where `DQKAssets/` holds them; `build/test_ega --convert IN OUT`),
its scripts,
title, 3D view, menus, input, big pictures, start, DQK.CFG, krynn's
256 colours, its saved game loaded and saved, the camp, View's sheet, its
Items and its coins (`src/queen_items.c`'s item names, `src/queen_view.c`'s
menus), Create Character (`src/queen_create.c`: the form, the roll, the name, the
icons, the file; its tables in `src/queen_create_data.c`) and Modify Character
(`src/queen_modify.c`), Train Character and Knight new Order, and the way to the
first fight (`tests/test_dark_queen.py`, skipped without `DQKAssets/`, whose
creation tests drive `eclplay --mouse --keys` and compare the files with the
original's digests; its item names in
`tests/test_queen_items.c` with the words checked against `build/DQK_FULL.EXE`,
its level tables and hit points in `tests/test_dark_queen.c`, and the silent
training in `tests/test_queen_train.c`), and its characters, items, saved games, vault and
monsters (its `.QCH`, `.QSV` and `VAULT` files read and written again,
Death Knights' imported, MONCHA's
98: `tests/test_party.c`, `tests/test_monster.c`, `tests/test_ecl.c`), Death Knights of Krynn's descriptor,
tools and scripts where `DKKAssets/` holds its files
(`tests/test_death_knights.c` against `build/death-START_FULL.EXE`, which
`make test` then builds, and `tests/test_death_knights.py`; each says so
in a line and skips without them), the character record's layout
(`tests/test_layout.c`), startup's setup and text screen
(`tests/test_setup.c`: against the original's, run in an emulator), the
mouse's clicks and the joystick (`tests/test_input.c`: against the
original's, run in an emulator), the display modes
(`tests/test_display.c`: each screen type's drawing in CGA, EGA and Tandy
mode against what the original's graphics and text units left, run in an
emulator),
the adventure loop, the camp, casting spells, the character sheet with its
items, monsters and encounters, the battlefield, the rounds of a battle,
treasure and the end of combat, the shops and the temple, the combat
screen, the portraits, NPCs and the other remaining opcodes, the
attacks, and the start menu with creating, training and modifying
characters, their icons and the roster, the debug mode
(`tests/test_debug.c`),
including PIC delta decoding on `PIC1.DAX` and the game font in
`8X8D1.DAX`, and plays the opening scripts, the view of Throtl and, with
a party made up for testing (`eclplay --test-party`), its fights, round
by round, a walk through it and a camp, travel on the overland map
with its encounters, NPCs joining and leaving, a shop's portrait and the
title screen's demonstration. It builds `build/START_FULL.EXE` (see [Disassembly
image](docs/disassembly.md#disassembly-image)) to check the original's tables that the port uses. With the
original's saved games in `SAVE/` (`SAVGAMA.DAT` and its `CHRDATA*`
files), it also plays those with their party, through encounters, fights
resolved by `--combat` and every treasure the scripts give out, checks the
stats recomputed for their characters, runs their spell effects, and saves
them again to compare the files; those tests are skipped without them.
`make sanitize` repeats these checks with AddressSanitizer and UBSan. `make
dosbox-selftest` runs the original game in DOSBox-X instead (see [DOSBox-X
harness](docs/dosbox.md#dosbox-x-harness)); it needs `dosbox-x`, `Xvfb` and `xdotool`.
Tests also require Python 3 (standard library only). The native tools have no
third-party dependencies. Sanitizer targets require the compiler's ASan/UBSan
runtime libraries, which were unavailable on the initial development system.

### Golden transcripts

To show that a change leaves the Champions and Death Knights as they were,
record every run the tests make of `build/eclplay`, `build/krynn` and the
tools they run (`build/daximages`, `daxcompose`, `ecldump`, `daxcheck`),
at a base revision and in the working tree, then compare the recordings:

```sh
GOLDEN_DKK=1 sh tools/golden/go.sh main . /tmp/golden
```

`go.sh BASE_REV HEAD_TREE OUT` makes a detached worktree of `BASE_REV`
under `OUT` (removed afterwards), builds both trees, runs the suites in each
(`tests/test_eclplay.py`, the eclplay lines of `make sanitize`,
`tests/test_images_cli.py`, `tests/test_krynn.py`, and with `GOLDEN_DKK=1`
`tests/test_death_knights.py`), and prints the comparison (also in
`OUT/cmp.txt`; the records are in `OUT/out-base` and `OUT/out-head`). About
four minutes on a 16-core host. Exit 1 when a run differs or a tool's output
does. Not counted as differing: krynn runs without `--seed` (the clock's
Random), and krynn runs that follow the real clock (`--log-times`,
`--sound-clock real`, SDL's disk audio), whose output varies even between
two runs of one tree; they are listed as such. `run.sh TREE OUTDIR` records
one built tree, and `compare.sh BASE HEAD` compares two recordings. Nothing
here is part of `make test`, and no DOSBox-X is needed.

## The notes

The rest of the notes are in `docs/`, one file per part of the port:

- [Games](docs/games.md): The games' descriptors, Death Knights of Krynn's differences, the character record's layout, the data segment's tables and the spells.
- [The front end](docs/front-end.md): `krynn`: playing in a window, startup and the setup, the mouse and the joystick, the display modes.
- [The panel](docs/panel.md): `krynn`'s panel beside the screen: the explored map, the party, a battle's combatants, and the cheats.
- [Sound](docs/sound.md): The devices, the effects driver, the title's music, Death Knights' songs, timing and the hardware's emulation.
- [Images and the library](docs/library.md): Image export, picture composition and the shared library.
- [Scripts](docs/scripts.md): ECL scripts, how `eclplay` plays them, and the debug mode.
- [Adventure](docs/adventure.md): The 3D view, the overhead map, the adventure loop, the overland map, monsters and encounters.
- [The party](docs/party.md): The party, derived stats and spell effects.
- [Camp, casting and View](docs/camp.md): The camp menu, casting spells outside combat and the character sheet.
- [Combat](docs/combat.md): The battlefield, the rounds and the combat screen.
- [Combat turns](docs/combat-turns.md): Attacks, movement and death; the computer's turns; the player's commands.
- [Spells in combat](docs/combat-spells.md): Spells in combat; clouds, pools and breath.
- [Treasure and shops](docs/treasure-shops.md): Treasure and the end of combat; shops and the temple.
- [The start menu](docs/start-menu.md): The start menu, creating characters and training.
- [The original's bugs, mended](docs/fixes.md): What the port plays differently on purpose, and `COK_ORIGINAL_BUGS`.
- [DOSBox-X harness](docs/dosbox.md): Running the original in DOSBox-X for checks.
- [Checks against the original](docs/checks.md): The numbered checks of the port against the original game.
- [Disassembly image](docs/disassembly.md): The unpacked executables used for disassembly and table checks.
