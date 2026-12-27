# The Dark Queen of Krynn: plan

The goal is for this port to play *The Dark Queen of Krynn* (1992, SSI,
version 1.1 of July 29, 1992) as well as *Champions of Krynn* and *Death
Knights of Krynn*. This file records what the games share, what differs, how
the port will hold the third game, and the order of the work. How the port
holds two games is in [DEATH-KNIGHTS.md](DEATH-KNIGHTS.md).

Dark Queen's files and Ghidra output go in `DQKAssets/` (not in git); `make
dqk-merged` builds its merged image, `build/DQK_FULL.EXE` (`tools/dqkmerge.py`:
its overlays are inside `DQK.EXE`). Addresses written `dqk 5f07:0cc5` are
Ghidra's numbering of that image (the map's segment + 0x1000), as the port's
`dkk ...` citations are.

## The short of it

Dark Queen is not a third version of the same program. SSI rewrote the engine
in C (Borland C++, large model, .RTLink overlays); Champions and Death Knights
are both Turbo Pascal. The game logic is mostly the same, re-coded. The files,
screen, sound and data segment are all new. Death Knights was a second
descriptor plus its own code where it differed. Dark Queen is closer to a
second port of every routine, sharing the logic where the logic is the same.

## What the games share and what differs

Measured on 2026-10-26 by matching every routine of the three merged images on
their decompiled C (the earlier byte-level matcher finds one identical routine
in all of Dark Queen), decoding every file in `DQKAssets/`, and running the
original in DOSBox-X.

**Engine code.** Dark Queen has 1,510 routines (388 KB of code; Death Knights
1,090 and 313 KB). Of Death Knights' 1,085 routines, 74 match a Dark Queen
routine exactly and 32 nearly (most of them trivial), 450 are the same
algorithm re-coded (similarity 0.5 or more), 278 are rewritten and 251 are
gone. 954 of Dark Queen's routines have no counterpart. Of the 662 routines
the port cites, 41 (6%) are identical or nearly so in Dark Queen, against
58% in Death Knights.

| Area | Median similarity of the cited routines |
| --- | --- |
| Effects | 0.65 |
| Combat, rounds, AI, arena, clouds | 0.54 |
| Casting | 0.52 |
| Camp | 0.45 |
| Treasure, items, shops | 0.42 |
| Menus, text, sheet (a new window library) | 0.41 |
| Files, config, start | 0.41 |
| ECL interpreter | 0.40 |
| Creation, training, roster | 0.32 |
| 3D view, pictures, icons | 0.24 |
| Sound | 0.24 |
| Mouse and input | 0.00 |

The match uses only the decompiled C's tokens; random pairs score a median of
0.18 (90th percentile 0.33), and the same matcher on Champions against Death
Knights gives figures close to the published ones above.

**Data segment.** Not a shifted copy of Death Knights' (42 paired addresses
give 38 different shifts): every `DS:` address is found again. Of the 59
tables the port copies, 20 are byte-identical, all small combat and geometry
ones (formations, moves, quadrants, start positions, step and line directions,
thief race and dexterity adjustments, cleric spells, Death Knights' cloud
cells). Every large table differs (names are C strings; spells, classes, THAC0
and levels, saving throws, spells per day, item words, stock, treasure).

**Files.**

| Files | In Dark Queen |
| --- | --- |
| Containers | No DAX. `.TLB` (pictures) and `.GLB` (data) are "HLIB" libraries, uncompressed, with optional id maps and nested libraries. |
| Pictures | 256 colours, a byte a pixel, stored plane by plane (pixel x in plane x%4); raw, raw with 0xff transparent, ANDed and XORed on (0x11), PackBits (0x80 doing nothing), transparent runs, and records drawn from the library's others at their places (0x19, `dqk 269b:0aec`); drawn at a place less the record's hotspot (its header's row and column, `269b:0a9c`). All 1,827 decode. |
| Palettes | Records of 8-bit RGB plus an EGA colour each, partial per library (combat icons 0x90-0xff, frame 0x10-0x1f, pictures 0x20-0xff), some with colour cycles (`261b:05be`); set at once, no fades, and flushed by changed range (`261b:0455`). |
| Title, ending | `TITLE.TLB` 10 scenes, `FINAL.TLB` 3: palettes, 320×200 backdrops, overlays and animation frames. |
| Pictures by id | PICA/B/C (67 pictures, 88×88 plus animation), BIGPIC (3 overland maps 304×120), SPRIT (32, 3 frames each), CPIC (190 combat icons, id and id+0x80), CBODY (98), COMSPR (46); no CHEAD. |
| Combat tiles | DUNGCOM 6 and WILDCOM 4 sets of 24×24 tiles, each with a palette. |
| 3D view | No WALLDEF and no 8×8 tile composition: 17 wall sets (8X8DB/C) of 47 pre-drawn perspective pieces each; BACK 20 backdrops, 88×88. FRAME, GEN, ALWAYS (icons, base palette), TOPVIEW (overhead cells). |
| ECL | `ECL.GLB`, 47 blocks (ids 1-67), without DAX's `88 13` header, loaded at 0x8000 with the same five vectors, operand types and 6-bit strings. Blocks reach 12,000 bytes (its buffer 0x2ee3, `64b2:0131`). Its handlers' table (`dqk 5f07:0d34`) decodes 44,780 instructions (0x00-0x41): Death Knights' operand counts but LOAD FILES with two (a map and a wall set) and 0x37 finding a member by name (Death Knights' LOAD PIECES, 3); CHECKPARTY does nothing, 0x3c gives treasure. Death Knights' table's 52 IF skips that disagreed were its own (no list skipped, SETUP MONSTERS 3): Dark Queen's skip loads what the handler does, lists whole (`6c70:1385`). |
| ECL variables | Bytes, as in Death Knights, but in a new flat range: 0x0001-0x0400 the 1 KB at far `DS:b20f` (the saved game's first), 0x0401-0x0800 the selected character's fields (`6c70:040d`; its name s[0401]); nothing at 0x4b00, 0x7a00, 0x7c00; some operands address the block itself (from 0x8000). |
| Maps | `GEO.GLB`, 20 maps of their own size (10×10 to 39×20 and 22×34): 8 bytes (height, width, the wall sets of three slots, three backdrops), then four planes of a byte a square (`8a8b:12e3`); not 1026 bytes. |
| Monsters | `MONCHA.GLB`, 98, each a big-endian size and PackBits (`10d7:0a1c`, read by `604b:257c`): the record, then counts of effects and items, effects of 5 bytes and items of 17; no MON*WIZ. |
| Characters | `SAVE\*.QCH`, 482-517 bytes: the record, 0x19e bytes, then 17-byte items and 9-byte effects (`dqk 604b:05fd`). Death Knights' `.PC` characters import (`604b:0b82`; listed by `604b:054a`). |
| Saved games | `SAVGAM?.QSV`, 7,965 bytes: 1 KB of variables, the place, modes and wall set, the characters as `.QCH` images, then the rest of the file from the item table's buffer, which no loader reads (`604b:31a7`). `VAULT?.DAT` 866 bytes: coins, a count of items and their 17 bytes each, padded to 50 so (`63ee:00df`). |
| Items | 17-byte entries everywhere; `ITEM.DAT` 254 of them (like Death Knights' ITEM0.DAX); `ITEMS.DAT` Champions' 2050-byte table without its header, contents changed. |
| `DQK.CFG` | Binary, 144 bytes (devices, Death Knights' save path, the game's path), in `DISK1\`. |
| Font | `GAME.FON`, 1,152 bytes: 8×12 for the 96 characters 0x20-0x7f, of which VGA draws rows 0, 1, 3, 4, 6, 8, 9 and 10 in an opaque cell of 8×8 (`22b7:0c96`); the earlier games draw text from 8X8D tiles. |
| Music | XMIDI songs, three a device in its own arrangement (AdLib, MT-32, Tandy, speaker), played by Miles AIL v2 drivers (`*.ADV`); `INSTR.AD` the AdLib timbres. |
| Sound effects | 13 effects: `SFXDQ.VOC` (4-bit Creative ADPCM, Sound Blaster) and `SOUNDS.GLB` (4-bit samples the speaker plays by pulse width). |

**Screen.** VGA's 320×200 in 256 colours, unchained (`65fa:06c3`, `22b7:0a0b`: two pages flipped); EGA and Tandy
(16 colours, each picture's colours quantised per register) are installable;
no CGA. The layout keeps the earlier games' grammar with new frame art, boxed
hotkey buttons and the bottom prompt bar.

**Input.** Every menu item has a hotkey letter; the mouse is read (INT 33h);
the joystick by port 201h.

**Copy protection.** BEGIN ADVENTURING asks a word from the journal
("JOURNAL, PAGE (11) / WHAT IS WORD # 5 / AFTER THE HEADING ..."); the answers
look like obfuscated strings in the EXE.

**The original in DOSBox-X.** It runs without installing: `DQKAssets/` copied
to `C:\DQK`, machine `svga_s3`, a Sound Blaster 16 at 220h IRQ 7, `dqk SB220
SI7 RB330`. Logo at 8 s, title at 26 s, then PLAY / DEMO / QUIT, the camp
menu, loading `SAVGAMA` with its party, up to the copy protection.

## The design

The same as Death Knights': one executable, the game chosen once at startup
into `game->rules`, and shared code that never asks which game it is. What
changes is how much goes in a game's own code.

- **Shared, with a Dark Queen descriptor:** the rules, combat, rounds, the AI,
  casting and effects (similarity above 0.5). Each shared routine is checked
  against its Dark Queen counterpart and cites both; where the logic differs,
  a function pointer, as in Death Knights.
- **Dark Queen's own, behind interfaces the earlier games already have:**
  - its archive reader (HLIB);
  - its pictures and palettes;
  - its 3D view (pre-drawn pieces);
  - its window library, menus and font;
  - its file and save formats;
  - its sound driver.

  Where the interface doesn't fit (a 256-colour palette, maps of any size,
  a variable-length character record), the interface grows for all three
  games, behaviour-neutral for the first two.
- **The ECL:** the same interpreter, with Dark Queen's opcode table, variable
  space and buffer size in the descriptor; changed handlers go in its table.

The port's checks stay the same for Champions and Death Knights at every part:
`make test`, `make sanitize`, the golden transcripts, and `make
dosbox-checks`/`make dkk-checks` at the end of a part.

## The order of the work

The order follows the agreed lessons: get the real game's data on screen early,
keep the gates light, and check against the original in DOSBox-X from the
start.

0. **Tools** (done, 2026-10-26: `dqk-box`): a Dark Queen profile in the DOSBox-X harness
   (`DQK.EXE`, its data segment from `DQK_FULL.EXE`, screenshots compared in
   RGB rather than 16 fixed colours, the copy protection answered or patched in
   the box only); the routine matcher and the HLIB reader moved from the
   scratchpad into `tools/`; `make dqk-checks`.
1. **Read Dark Queen headless** (done, 2026-10-26: `dqk-read`; MONCHA's
   records moved to step 2): `--game dark-queen`; the HLIB
   reader; the pictures, palettes and font; ECL.GLB with the larger buffer,
   its opcode table and variable space; maps of any size; its 3D view from
   pre-drawn pieces. `eclplay` shows its scripts, text and views, agreeing with
   DOSBox-X (`dqk_views`). The display grows a 256-entry palette with fades
   (behaviour-neutral for the 16-colour games). VGA only: EGA and the Tandy came in step 6.
2. **Characters, saves and the start** (done, 2026-10-29: `dqk-chars`,
   `dqk-screens`, `dqk-saves`, `dqk-create`; View's Spells, Deposit, Lay, Cure,
   Use, Sell, Id, item powers, Train's spell picker and Encamp moved to step 4;
   the 3D view's mouse areas to step 3) (split like Death Knights' step 2):
   `.QCH`, `.QSV`, the vault, items, MONCHA; the binary `DQK.CFG`; the title
   and start menu, the window library and its menus; loading the shipped game
   and playing up to the first fight; importing Death Knights' characters;
   creation, Modify, training.
3. **The ECL's changed opcodes** (done, 2026-11-02: `dqk-eclbox`,
   `dqk-mouse3d`, `dqk-ecl-input`, `dqk-ecl-text`, `dqk-ecl-flow`,
   `dqk-ecl-misc`, `dqk-ecl-party`, `dqk-ecl-items`, `dqk-program0`; test
   blocks run in the original and the port, `dqk_ecl*.py`; left for step 4:
   LOAD MONSTER, SETUP MONSTERS, APPROACH, COMBAT, DAMAGE, SPELL, TREASURE
   ITEMS, STOCK TREASURE, ADD NPC, PROGRAM 3 and 9, PROGRAM 0's redraw in
   modes 1, 2, 6 and 10, the party list's mouse control (part 52e) and the mouse branches of YES NO and the bar menus; all done in step 4): each handler of `dqk 5f07:0d34`
   checked against the port's, the 52 IF-skip differences explained, changed
   handlers ported.
4. **Combat and the rules** (done, 2026-12-26, in 53 parts; what is left is in
   [Left for after the port](#left-for-after-the-port)) (the biggest step, split like Death Knights'
   step 3): the tables from its data segment; every shared routine checked
   against its Dark Queen counterpart; the battlefield, rounds, AI, casting,
   effects, clouds, treasure, shops, the temple, camp, levels.
5. **Sound** (done, 2026-12-26, in ten parts, below; the MT-32's music is not
   ported): an XMIDI sequencer with an AIL-style voice allocator and
   `INSTR.AD`'s timbres, on the existing OPL2 model (AdLib, and the Sound
   Blaster's music); the Sound Blaster's ADPCM effects; Tandy and the speaker
   on the same sequencer. The MT-32 needs an emulator and its ROMs (decided by
   the user: left out).
6. **EGA and Tandy** (done, 2026-12-26, in seven parts, below): the
   256-colour libraries are converted into 16-colour ones as they load, as the
   original's `INSTALL.EXE` converts them on the disk (the user's files stay
   VGA), and drawn as the original's two 16-colour displays do.
7. **Checks against the original** (done, 2026-12-26, on step 6's branch, whose files are the merged ones):
   the full `make dqk-checks` (270 of 270, `dqk_music` on its second run, alone), and the other games'
   unchanged: `make dkk-checks` (43 of 43) and `make dosbox-checks` (84 of 84, five of them run again
   after the disk filled up; `d_altq` is unsteady, before this work too: docs/checks.md, #25). A full
   `make dosbox-checks` left about 32 GB in `build/dosbox-checks` (since then an agreeing check's folder is deleted).

All seven steps are done; what is left to decide or to try is in
[Left for after the port](#left-for-after-the-port).

Steps 1 and 2 run one after another; inside step 2, characters and the start
menu can run side by side. Step 5 can run beside step 3 or 4, since it
touches only the sound files.

### Step 5's parts: sound

Scoped on 2026-12-26. The original's own drivers (`DISK1/*.ADV`) were run in an
8086 interpreter; the port's writes to the hardware are compared with theirs.

| Part | What | State |
| --- | --- | --- |
| 54a1 `dqk-54a1-calls` | The game's missing sound calls: the title's, the ending's and the scripts' songs, the 3D step, the stops before the camp and after the treasure, the beep, Alt-S and Alt-T | done |
| 54a2 `dqk-54a2-slots` | What plays, what stops and what waits (`2023`, `1fd3`), by device | done |
| 54a3 `dqk-54a3-routing` | The devices of DQK.CFG, `--sound blaster`, the files loaded, the game held while a sound plays | done |
| 54a4 `dqk-54a4-checks` | The sequence of sound calls and the toggles beside the original in every `dqk_play` flow | done |
| 54b1 `dqk-54b1-voices` | The AdLib music driver's voices: `ADLIB.ADV`'s opening, `INSTR.AD`'s instruments, notes and volume on the OPL2 (`16b2`, `161f`, `1a4d`, `1dbc`) | done |
| 54b2 `dqk-54b2-sequencer` | The XMIDI sequencer, the same in all three drivers (`21c6`-`365e`): play, stop, volume, service; every song write for write | done |
| 54b3 `dqk-54b3-check` | The title's song against DOSBox-X's capture of the chip (`dqk_music.py`) | done |
| 54c1 `dqk-54c1-voc` | The 13 effects on the Sound Blaster: `SFXDQ.VOC` (4-bit ADPCM), `SBDIG.ADV`'s writes, mixed with the AdLib's music | done |
| 54c2 `dqk-54c2-speaker-fx` | The 13 effects on the PC speaker, for the speaker, Tandy and AdLib rows: `SOUNDS.GLB` (4-bit samples, `28fc:0016`, `10d7:10df`) | done |
| 54c3 `dqk-54c3-small` | The music on the Tandy and the speaker: `TANDY.ADV`'s and `PCSPKR.ADV`'s voices on the shared sequencer | done |

What is not ported, and why: the MT-32's music (decided; the game says so
once); what no shipped song sends or the game never calls (bends, the sustain
pedal, Miles' loops, locks, callbacks, fades, tempo changes, pause;
`SBDIG.ADV`'s buffers, pause and pan, VOC blocks other than 1 and 4;
`28fc:035a`, `25ff:011b`); the driver's memory shortage and the two tones
played without a driver (`2023:016f`, `DS:a846`); the ports of the command
line (RB, SB, SI). As before, a toggle typed ahead of a cleared keyboard is
lost.

### Step 6's parts: EGA and Tandy

Scoped on 2026-12-26. The game converts nothing: the installer turns the
`.TLB` files into EGA's or the Tandy's, by the EGA colours their palettes
carry, without dithering; both hold the same pixels. A throw-away port was
compared with the original in both displays: 0 pixels apart.

| Part | What | State |
| --- | --- | --- |
| 55a1 `dqk-55a1-convert` | The installer's art converter in memory: VGA libraries to EGA, byte for byte (`INSTALL.EXE` `0899:14f8`, `129e:0ba4`) | done |
| 55a2 `dqk-55a2-read16` | The picture decoder reads EGA's and the Tandy's records and palettes | done |
| 55a3 `dqk-55a3-check` | `dqk_art`: the converter against INSTALL.EXE's own, run in DOSBox-X, EGA and Tandy | done |
| 55b1 `dqk-55b1-colours` | Drawing in 16 colours: libraries converted as they load, one palette, no cycles, EGA's and the Tandy's columns | done |
| 55b2 `dqk-55b2-options` | `--display vga`, `ega`, `tandy` in `krynn` and `eclplay`, DQK.CFG's display | done |
| 55b3 `dqk-55b3-tandy` | The Tandy's own two: mirrored pictures with their pixel pairs unswapped (`10d7:1fd8`), what the scroll bar leaves (`1b05:0055`) | done |
| 55b4 `dqk-55b4-checks` | `dqk_display`: 11 flows beside the original in EGA and Tandy, the port on the user's own files | done |

Not ported: the installer's Tandy packing (`INSTALL.EXE` `1013:000f`: the
same pixels as EGA's), its nearest colour (`0899:0001`: only for a palette
without EGA colours, TOPVIEW.TLB's, whose pictures do not need it), a Tandy
install over an EGA one (it changes nothing), and the Tandy's "There is not
enough memory to load sound driver" (`2023:016f`: the port has no memory to
run out of).

### Step 4's remaining effects: parts 35-39

Measured on 2026-12-01. After part 34, 130 rows of the effects' handler table
(`cok_dark_queen_effect_handlers`) were `COK_FX_MISSING` (none is left after part 39). They cover 121
routines and about 20 KB of the original: 99 routines in 78e4, 22 in 7e76 and
`52db:4fd1` (0x75's, which the handler table reaches through the stub
`2d99:10a3`). 112 of the 130 are on an event list (`cok_dark_queen_event_lists`).
A row stops a run only when a holder has the effect, so the parts follow what
holds each one, not the routines' addresses.

The holders were found by decoding all 98 MONCHA records (the 5-byte effects
after the 0x19e-byte record) and the 679 LOAD MONSTER instructions in ECL.GLB
whose monster is an immediate (`ecldump --game dark-queen`). Monsters carry 74
of the missing ids. 71 of those are carried by the 83 monsters a script loads.
0x6c and 0xca are carried only by monsters that no script loads (73
SALAMANDER, 84 BALDRIC). 0x61 is carried by 115 TASSLEHOFF and 119 DAWNSHINE,
whom no LOAD MONSTER loads: they join the party by ADD NPC (five and one in
ECL.GLB), which the port runs since part 52c. The other 56 ids are
added during play, by spells, attacks, items or other effects.

| Part | Holders | Ids | Routines, bytes |
| --- | --- | --- | --- |
| 35 | The undead: ZOMBIE (0x62 0x8d 0x8f 0x9e), SKEL WARRIOR, MUMMY, ZOMBIE MINOTAUR, GHAST, SPECTRE, the VAMPIREs, WRAITH, LICH | 0x42 0x58 0x62 0x65 0x66 0x67 0x7c 0x7e 0x84 0x89 0x8a 0x8d 0x8e 0x8f 0x9e 0xa8 0xa9 0xaa 0xab | 19, ~1.4 KB |
| 36 | The dragons and their heads (breath on event 0x0e: `7e76:12a1`, `0ebf`, `10ab`; the fear 0x49), the mages (THENOL, MINOTAUR, DARK WIZARD), the draconians' living powers, BAKALI | 0x49 0x54 0x55 0x5a 0x5b 0x60 0x79 0x7a 0x7b 0x97 0xa5 0xb4 0xbb 0xc0 0xc7 0xcc | 12, ~2.3 KB |
| 37 | The other monsters: sea (worm, snake, squid, eye, anemone), fire (elemental, minion, fireshadow, giant mage), IRON GOLEM, UMBER HULK, OTYUGH, WHISPER SPIDER, BEHOLDER, SHAMBLING MOUND, BLACK PUDDING, DISIR, GAS SPORE, 2 HEADED TROLL; also the three no script loads | 0x3c 0x40 0x46 0x4c 0x4f 0x56 0x5d 0x61 0x6c 0x70 0x75 0x7d 0x85 0x86 0x87 0xa1 0xad 0xae 0xaf 0xb0 0xb5 0xb6 0xb8 0xba 0xc1 0xc5 0xc6 0xc9 0xca 0xcd 0xce 0xd0 0xd1 0xd3 0xd4 | 35, ~5.4 KB |
| 38 | Added during play: spells' lasting effects (Blink, Minor Globe, Invisibility to Animals, Dispel Evil), the power-0 items' effects (Hoopak, Dragonlance, Dragon Slayer, vorpal blade, Mace of Disruption, cloak, boots, stone, ring), the GORGON's breath (added by its 0xc3), the timers (constitution, the MUMMY's rot, the paladin's cure), the water (0x95); 18 ids no shipped data adds | 0x20 0x25 0x3a 0x3d 0x3e 0x3f 0x41 0x43 0x45 0x4a 0x4b 0x4e 0x50 0x51 0x52 0x59 0x63 0x68 0x6b 0x6e 0x71 0x72 0x73 0x74 0x78 0x7f 0x81 0x82 0x83 0x88 0x8b 0x91 0x93 0x95 0xac 0xc8 0xcb 0xd6 0xd7 | 39, ~5.2 KB (0x7f's 126 bytes already ported as the item power) |
| 39 | The deaths: the draconians' death throes and their pending lists (0x9a 0xbc 0xbd: `148f:2ab8`, `2c4f`, `2d9b`), the AURAK's revivals, blast and zap (0x98 0xa0 0xa2 0xa3 0xa6 0xa7), the KAPAK's acid pools (0x9c), the lost weapon (0x99, no shipped source); the clouds: the cloud spells' lay `7fd8:09c4` (owned by no part before), their aging `148f:2817`, the square test `148f:12ab` with the stinking cloud's cough 0x1e, Dispel Magic's clouds | 0x1e 0x98 0x99 0x9a 0x9c 0xa0 0xa2 0xa3 0xa6 0xa7 0xbc 0xbd | 12 ids and 9 routines, ~7.5 KB (the ids ~3.4 KB) |

The sizes run from each routine to the next known handler, so they include any
helpers in between. They are rough.

- **The order is 35 first.** It is the smallest, and saved game A's ZOMBIEs
  stop on the save, damage and effect-added events until it is in. (MONCHA's
  ZOMBIE holds 0x62 0x8d 0x8f 0x9e and 0x9f, which does nothing. 0x8e is not in
  its record but is in the same family, between 0x8d and 0x8f.) After part 35
  the existing flows can use saved game A's real monsters.
- **The parts run one at a time. Each splits into lettered sub-parts** on
  parallel branches, merged in pairs after review, as parts 33 and 34 were. A
  sub-part takes one monster family, with that monster as the DOSBox-X flow's
  fixture where the shipped saves or `dqk_modify` can reach it.
- **Part 38 starts by finding each id's source**: the spell, attack, item or
  effect that adds it. That source is its flow's way in. 0x63's routine
  (`78e4:14a6`) is 43 bytes, not ~1.5 KB: the size ran to the next handler
  over 0x64's presence (`14d1`) and the two drain helpers (`158d`, `17dd`),
  all ported. The largest left in part 38 is 0x74's (`78e4:1df6`, 559).
- **Part 35's sub-parts.** All four run in parallel, merged in pairs (a with
  b, c with d). Every fixture is `dqk_fight.py`'s `fight_block(monster=N)`
  with an undead MONCHA id: ZOMBIE 37, WRAITH 36, SKEL WARRIOR 24, MUMMY 38,
  GHAST 52, VAMPIRE 32, LICH 31.

  | Sub-part | Ids (event lists) | Routines, bytes | Flow's monster |
  | --- | --- | --- | --- |
  | 35a `dqk-undead-a`: the undead against spells and saves | 0x8a 0x8d 0x8e 0x9e (9), 0x8f (9, 0x0c), 0x7e (0x0c), 0x62 (6) | 7, ~140 | ZOMBIE: a spell and a save on one; VAMPIRE for 0x7e |
  | 35b `dqk-undead-b`: the undead's hits | 0x65 0x66 0x84 0xaa (2, 3), 0x58 (2, 0x0e), 0x9b (none: 0x84's routine) | 5, ~350 | WRAITH (also Energy Drain's level drain), SPECTRE, GHAST, MUMMY, LICH |
  | 35c `dqk-undead-c`: hits on the undead | 0x42 0x67 0xa9 (5), 0xa8 (5, 6) | 4, ~270 | SKEL WARRIOR, MUMMY |
  | 35d `dqk-undead-d`: the larger three | 0x89 (0x0f) and the 0x94 it adds (0x0a), 0xab (8, the setup), 0x7c (no list: find its caller first) | 3, ~680 | GHAST, MUMMY, VAMPIRE |

  0x84's routine (`78e4:213a`) is 0x9b's too, so 35b ports both rows (0x9b
  is listed under 35b, not 38).
- **Cited labels move with this split.** In the code: 0x40 (`78e4:0e7d`) is
  part 37, not 35; 0x70 (`78e4:1b39`) is part 37 (ported in 37a), not 36;
  0x65 (`7e76:093b`) is part 35, not 38. 0x41 stays part 38.
- **Part 36's sub-parts** (scoped 2026-12-06). The part's 16 ids run 12
  routines of about 3.2 KB, not 2.3: 736 bytes of that is 0x97, which nothing
  reaches. All six sub-parts run in parallel and are merged in pairs: a with
  b, c with d, e with f. Then the a+b pair with the c+d pair. Then the e+f
  pair last, so e is merged last (the user's choice). e touches only shared
  code (`effect.c`, `effect.h`, `rules.h`, `rules_dark_queen.c`,
  `adventure.c`), and f touches none of those files.
  Real fixtures are `wild_block(..., monster=N)`. Where the real monster
  cannot be the fixture, the id goes on a party member's node with
  `dqk_modify`.

  | Sub-part | Ids (event lists) | Routines, bytes | Flow's monster |
  | --- | --- | --- | --- |
  | 36a `dqk-36a-breath`: the cone breath | 0x54 0x55 0x60 0xb4, with 0x53 0xca (0x0e); 0x49 (6); 0xa5 (5, 6, 9) | `7e76:12a1`, `78e4:10c5`, `316c`: 3, ~940 | RED DRAGON; 0xa5 on ROARK |
  | 36b `dqk-36b-breath2`: steam, poison, lightning | 0x5a 0xcc 0x5b (0x0e) | `7e76:0ebf`, `10ab`: 2, ~790 | BLUE DRAGON (GREEN DRAGON if it breathes in a short run) |
  | 36c `dqk-36c-mages`: the mages and BAKALI | 0x79 (2, 3), with 0x6c (3); 0x7a (0x0b); 0x7b (9); 0xc0 (6) | `7e76:0ad9`, `78e4:20c9`, `20dd`, `4207`: 4, ~190 | BAKALI FIGHTER; 0x79 on BALTHIR, 0x7b on WALKER; THENOL WIZARD |
  | 36d `dqk-36d-draconians`: BAAZ and KAPAK | 0xbb (5); 0xc7 (2, 3) | `78e4:3f58`, `4830`: 2, ~560 | 0xbb on ROARK, 0xc7 on BALTHIR |
  | 36e `dqk-36e-resist`: magic resistance | none: the roll at events 6 and 9 | `148f:02ed`: 1, 124 | SPECTRAL MINION, SKEL WARRIOR |
  | 36f `dqk-36f-aurak`: the AURAKs' breath and bolt | 0x97 (no list: only a flag-1 removal, `148f:017d`) | `78e4:259d`: 1, 736 | none: repo tests only |

  0x53 (part 38's) and 0xca (part 37's) share `12a1`, so 36a ports their
  rows. 0x6c (part 37's) shares `0ad9`, so 36c ports it. 0x97 (`78e4:259d`,
  the AURAKs' breath and bolt) is ported in 36f with repo tests only (the
  user's choice), as 0x7c was in 35d. Nothing reaches it, so no flow can
  compare it. No event list holds it, and its only removals (in 0xa0's and
  0xa3's routines) go through `148f:017d`, which runs a handler only for a
  node with flag 1. The AURAKs' nodes have flag 0. Item carriers are
  unverified. The tests reach it by removing a flag-1 node
  (`cok_effects_remove`).

  Magic resistance (36e) cited `dqk 02ed` and `177e:1900` as one routine: the
  stop was `02ed`'s roll, and `177e:1900` is the caster level, which
  `queen_caster_level` already ported. Now the roll runs at the level through
  the effects' `spell_level` hook. 02ed has no amount test, and its chance
  (MR + 5 * (11 - level)) is a signed 16-bit word, where COK's is a byte.
- **Part 37's sub-parts** (scoped 2026-12-06). 0x6c and 0xca were ported in
  36c and 36a, so the part has 33 ids. Six ids of parts 38 and 39 join it,
  because only a part-37 routine adds them: 0xb1 0xb2 0xb3 (the engulf, ported in 37c, so 38 and 39 do not list them),
  0xc4 (the green fire), 0xb9 (the spore's disease) and 0xcf (the DISIR's
  venom). With the bite's helper `7e76:05b9` and the BEHOLDER's two helpers,
  that is about 7 KB of original, not 5.4.

  | Sub-part | Ids (event lists) | Routines, bytes | Flow's monster |
  | --- | --- | --- | --- |
  | 37a `dqk-37a-golem`: the IRON GOLEM and the fire monsters | 0x3c 0x7d (5), 0x5d (6, 9), 0x4c (9): rows; 0x4f (6, 9); 0x86 0x87 (6); 0x70 (5); 0x85 (none) | `78e4:0d8c` `210a` `1347` `10f3` `1115` `2214` `2228` `1b39` `2152`: 9, ~700 | IRON GOLEM, FIRE MINION, DARK WIZARD |
  | 37b `dqk-37b-spiders`: the spiders' poison, the UMBER HULK's gaze | 0x40 (3), 0x56 (2, 3); 0x46 (0x0e) | `78e4:0e7d` `129a` `0f6b`, `7e76:05b9`: 4, ~600 | WHISPER SPIDER, UMBER HULK |
  | 37c `dqk-37c-engulf`: the SHAMBLING MOUND and the GIANT SQUID | 0xad (6), 0xae (5, 6), 0xaf (5), 0xb0 0xd0 (2, 3); 0xb1 (0x0f), 0xb2 (0x12), 0xb3 (0x0d, 0x0e) | `78e4:3842` `386c` `38c4` `38d5` `4a8d` `3a1f` `3a4d`, `7e76:0dc6`: 8, ~1250 | SHAMBLING MOUND, GIANT SQUID |
  | 37d `dqk-37d-shadow`: the FIRESHADOW's turn | 0xa1 (0x0f), 0xc6 (0x0e) | `78e4:2f61` `45e2`: 2, ~920 | FIRESHADOW |
  | 37e `dqk-37e-greenfire`: the FIRESHADOW's melee | 0xc9 (4), 0xc5 (5); 0xc4 (a flag-1 removal) | `78e4:4873` `4596` `445c`: 3, ~600 | FIRESHADOW |
  | 37f `dqk-37f-spore`: the GAS SPORE | 0xb6 (0x0d), 0xb8 (2, 3); 0xb9 (a flag-1 removal) | `78e4:3bda` `3d76` `3e15`: 3, ~600 | GAS SPORE; 0xb9 on BALTHIR |
  | 37g `dqk-37g-pudding`: the BLACK PUDDING, the DISIR, the NPCs' save | 0xba (4), 0xc1 (5), 0xcd (6, 0x0c), 0xce (2, 3), 0xcf (0x10), 0x61 (0x0c) | `78e4:3e36` `4223` `49c2` `49e4` `4a68` `140c`: 6, ~680 | BLACK PUDDING, DISIR |
  | 37h `dqk-37h-sea`: the EYE OF THE DEEP, the GIANT ANEMONE, regeneration | 0xd1 (0x0e), 0xd3 0xd4 (2, 3), 0xb5 (0x13) | `78e4:4bec` `4def` `4e63` `3baa`: 4, ~810 | EYE OF THE DEEP, GIANT ANEMONE, 2 HEADED TROLL |
  | 37i `dqk-37i-beholder`: the BEHOLDER's rays | 0x75 (0x0e) | `52db:4fd1` with `4edb`, `4f32`: 3, ~1030 | BEHOLDER |

  All nine run in parallel and are merged in pairs: a with b, c with d, e with
  f, g with h. Then (a+b) with (c+d), and (e+f) with (g+h). Then those two,
  and i last. d and e (the FIRESHADOW) are a pair: each stops on the other's
  ids until they are merged, so the FIRESHADOW's own melee joins a flow after
  that merge. No sub-part touches shared code (`effect.c`, `effect.h`,
  `rules.h`, `rules_dark_queen.c`, `adventure.c`, `attack.c`, `combat.c`), so
  none needs the golden gate, if the decisions go as recommended. 37h alone
  touches `queen_cast.c`: a word-typed damage for the acid's type 0x100,
  which the byte `rolls.damage_type` cannot hold.
  0x85 (`78e4:2152`, the FIRE MINION's burst) is unreachable, as 0x97 was: no
  event list holds it, nothing passes it to `78e4:58e5`, and its node has
  flag 0. 37a ports it with repo tests only if the user agrees.
  Measured in the scoping probes: curing the spore's disease kills. Cure
  Disease and Heal remove 0xb9 with its flag-1 handler, "dies from disease",
  which does not test the curing flag.

- **Part 38's sub-parts** (scoped 2026-12-07). Each id's source was found
  first (the 79 calls of `148f:19c2` and `252c`, the spell records' effect at
  +0x0e, ITEM.DAT's +0x37 with power 0, MONCHA, the shipped saves). Five ids
  move to part 39, because only a part-39 routine adds them: 0x1e (the
  stinking cloud's square, `148f:12ab`, adds it and runs its handler) and
  0xa2 0xa3 0xa6 0xa7 (the AURAK's death, 0x98 `78e4:287d` and 0xa0 `2e60`).
  0x7f's routine `78e4:4f34` is the item power 0, already ported as
  `queen_item_power` (part 32e); the runner calls it through row 0x7f's
  pointer whatever the id (DS:bd91), and no node of id 0x7f is ever added, so
  38g only makes its stop precise. 18 ids have no source in the shipped data
  (0x3a 0x41 0x43 0x4b 0x50 0x51 0x52 0x63 0x68 0x6b 0x71 0x72 0x74 0x81 0x82
  0x88 0x8b 0x91): 38e-38i port them with repo tests only, if the user
  agrees, as for 0x7c, 0x97 and 0x85. That leaves 39
  ids, about 5.2 KB of original, in nine sub-parts.

  | Sub-part | Ids (event lists) | Routines, bytes | Flow's fixture |
  | --- | --- | --- | --- |
  | 38a `dqk-38a-weapons`: the power-0 weapons | 0x83 (4, 0x0a), 0x93 (4), 0xc8 (4), 0xd6 (4, 0x0b), 0x73 (2) | `7e76:0c28` `0d36` `0ded` `0e24` `0b74`: 5, ~650 | BALTHIR's node (the item's effect) striking SHARKMAN 64, RED DRAGON 45, BLACK DRAGON 46, SKEL WARRIOR 24, FIRESHADOW 40 |
  | 38b `dqk-38b-worn`: the worn items and the spells' guards | 0x3d (6, 0x0c), 0x59 (8, 0x10), 0x4a (0x12), 0x4e (none), 0x45 (1, 0x10), 0x25 (1, 0x10), 0x3f (6, 9), 0x78 (4, 0x0a), 0x20 (2, 3) | `78e4:0d99` `12f3` `10e0` `1106` `0f33` `20ab` `0e3e`, `7e76:058c` `028c`: 9, ~570 | BALTHIR's node 1 striking FIRE MINION 2 (0x20) and SHARKMAN 2 (0x78, 0x4a); repo tests for the rest |
  | 38c `dqk-38c-gorgon`: the GORGON's stone breath | 0xcb (0x0e) | `78e4:425b`: 1, 513 | GORGON 20 (its 0xc3 adds 0xcb at the set-up) |
  | 38d `dqk-38d-timers`: the timers and the water | 0x3e 0xd7 0xac 0x6e (flag-1 removals), 0x95 (4) | `78e4:0df6` `4ee7` `37aa` `1b0b` `2515`: 5, ~480 | members' nodes with 1 minute (the `timer` flow's shape); underwater SHARKMAN (var 0x3c) |
  | 38e `dqk-38e-gazes`: the stoning and paralysing gazes | 0x3a 0x72 (0x0e) | `78e4:0b50` `1c12`: 2, ~960 | none: repo tests only |
  | 38f `dqk-38f-touches`: the touches and blows | 0x41 (2, 3), 0x81 (2), 0x82 (7), 0x8b (3), 0x68 (3), 0x4b (4), 0x91 (4) | `7e76:069f` `0bc0` `0985` `07c8` `0d07`, `78e4:2128` `24ae`: 7, ~460 | none: repo tests only |
  | 38g `dqk-38g-struck`: the struck defences and the odd ones | 0x43 0x50 0x51 0x52 (5), 0x63 (0x12), 0x71 (none); row 0x7f | `78e4:0eeb` `11d1` `1214` `1257` `14a6` `1bd5`: 6, ~380 | none: repo tests only |
  | 38h `dqk-38h-claws`: the natural attacks by form | 0x74 (4) | `78e4:1df6`: 1, 559 | none: repo tests only |
  | 38i `dqk-38i-sides`: the side changes | 0x6b 0x88 (none) | `7e76:09e8`, `78e4:227f`: 2, ~515 | none: repo tests only |

  All nine run in parallel and are merged in pairs: a with b, c with d, e with
  f, g with h. Then (a+b) with (c+d), and (e+f) with (g+h). Then those two,
  and i last. No sub-part touches shared code (`effect.c`, `effect.h`,
  `rules.h`, `rules_dark_queen.c`, `adventure.c`, `attack.c`, `combat.c`,
  `round.c`, `party.c`), so none needs the golden gate, if the decisions go
  as recommended: the helpers they need are ported already
  (`cok_character_strength_bonus` is `177e:1168` and `11f9`,
  `cok_character_dexterity_missile` is `177e:104d`,
  `cok_combat_missile_weapon` is `51c2:0cbf`; `10d7:263c` is the runtime's
  signed min). 38d edits `tests/test_effect.c`'s 0x3e case, which expects
  the stop today. The full notes are in `.claude/scope/dqk-38/scope.md`.

- **Part 39's sub-parts** (scoped 2026-12-07). Each id's source was found
  first, as for part 38. The twelve ids were all the rows then `COK_FX_MISSING`. Event 0x0d's list (a death: `148f:00d4` and the
  goes-down path) holds the draconians' ids, so most of the part hangs off
  a death. The cloud spells' lay `7fd8:09c4` (Stinking Cloud 0x22, Cloud
  Kill 0x5b, Blade Barrier 0x65) joins the part: no part owned it, and
  without it no cloud is ever laid. 0x99 has no source in the shipped data
  (repo tests and a member's node, if the user agrees). The pending lists
  run at the strike's after-slot guard (`52db:17a5`, measured), not at the
  turn's tail. The KAPAK's pools (0x46) share the clouds' list (DS:c2d6) and
  age with them. Measured in DOSBox-X: the death of a member holding 0x9a,
  0xbc, 0xbd, 0x98, 0xa0, 0x99 or 0x9c (the draws, the RandSeed, the hit
  points, the chains). The cloud lay could not be measured: the box exited.

  | Sub-part | Ids, stops (event lists) | Routines, bytes | Flow's fixture |
  | --- | --- | --- | --- |
  | 39a `dqk-39a-throes`: the hooks, the pending lists, the death throes (DONE 2026-12-07, merged in 5f01ca9) | 0x9a 0xbc 0xbd (0x0d); the stop `148f:2ab8, 2c4f, 2d9b` | `849a:000c`, `148f:2ab8` `2c4f` `2d9b`, `78e4:2b1e` `4147` `41a7`: 7, ~1.4 KB; three `cok_drawing` hooks (shared: golden-gated) | ROARK's node 2 = the id, at 1 hit point, struck to death by TIMASALIN |
  | 39b `dqk-39b-aurak`: the AURAK's revivals | 0x98 (0x0d, 0x0e), 0xa0 (0x0d), 0xa2 (0x0a), 0xa3 (flag-1 removal) | `78e4:287d` `2e60` `30a9` `30c2`: 4, ~660 (`148f:26c1` reused) | ROARK's node 2 = 0x98 or 0xa0, struck to death |
  | 39c `dqk-39c-blast`: the AURAK's blast and zap | 0xa6 (flag-1 removal), 0xa7 (0x0f) | `78e4:317f` `3441`: 2, ~1.1 KB | ROARK's node (0xa6, 1 minute, flag 1) at the round's end; (0xa7) at his turn |
  | 39d `dqk-39d-qclouds`: the cloud spells and their aging | spells 0x22 0x5b 0x65 (the stop `7fd8:09c4`); the stop `148f:2817` | `7fd8:09c4`, `148f:2817` `2766`: 3, ~1.5 KB | BALTHIR's memorised cloud spell on an empty cell, E to the end |
  | 39e `dqk-39e-qsquare`: the square test and the cough | 0x1e (0x0b, 0x0f); the stop `148f:12ab` | `148f:12ab`, `7e76:01fb`: 2, ~1.2 KB | the cloud spells cast on SHARKMEN |
  | 39f `dqk-39f-dispel-clouds`: Dispel Magic on the clouds | the stop `7fd8:12cc` | `7fd8:114e`'s `1271-13b2`, `10d9`: ~450 | a cloud laid, then Dispel Magic on it |
  | 39g `dqk-39g-acid`: the KAPAK's pools and the lost weapon | 0x9c (0x0d), 0x99 (0x0d) | `78e4:2d38` `2b7e` `2949`: 3, ~1.2 KB | ROARK's node 2 = 0x9c or 0x99, struck to death |

  The order: 39a, 39b and 39c in parallel; b merged with c, then with a.
  Then 39d. Then 39e, 39f and 39g in parallel from 39d's merge; e merged
  with f, then g. Only 39a touches shared code (`adventure.h`, `round.c`,
  `round.h`, `combat.h`, `rules.h`, `ai.c`), so only 39a needs the golden
  gate, if the decisions go as recommended. The full notes are in
  `.claude/scope/dqk-39/scope.md`.

From part 37f (the GAS SPORE, 2026-12-06):

- **Curing the spore's disease kills (measured).** Cure Disease and Heal remove 0xb9 with its flag-1 handler (`148f:017d`), which does not test the curing flag, so the holder dies ("dies from disease" after "is Cured"). The probe in the flow `spore` shows BALTHIR at 0 hit points, status 6, inactive. 0xb9 is ported in 37f, so part 38's list loses it.

From part 36d (the draconians' grip and venom, 2026-12-06):

- **The grip's loss is unmeasured in DOSBox-X.** The repo tests (`test_draconians_grip_lose`) cover it, and the flow `draconians` measures the keep (the d20 below dex - 3, TIMASALIN's weapon kept). A fixture for a real loss (ROARK's dexterity unchanged, another attacker, or the real ENCHANTED BAAZ 87 struck by BALTHIR on the open ground) was not tried.
- **The lost weapons go back at `75cc:1297`** (part 51a: `dark_queen.c`'s `spoils_weapons_back`, the treasure's start, before var 0x2e). Measured by `dqk_spoils-weapons` (the ENCHANTED BAAZ's grip in a won battle: the three weapons back to their owners in order, the hoopak last and unreadied, the list empty). The disarm's loss (0x99, `78e4:2949`, `acid_disarm` in `queen_effect.c`, which takes the weapon through `draconian_lose` too) and the owner-gone and over-his-load cases are in the repo tests (`test_monster.c`) only. The flow `acid` measures a loss (`lost`, `checks.md`); the battle's end after it is in the repo tests only.
- **The venom's failed save** (3d6 drawn and never read, then the holder's paralysis on its target) is in the repo tests only: the shipped fixtures' save is made.

### Step 4's camp: parts 45 and 46

Scoped in December 2026 from the disassembly and about a dozen DOSBox-X runs of the
original. Part 45 is the camp's Rest, part 46 its Magic menu (Cast, Memorize,
Scribe, Display, Rest). They share code: Memorize and Scribe only mark spells
(bit 7), and Rest turns the marks into time and learns them. Neither needs
`5f07:01ae` (PROGRAM 9 on the overland, part 52a). The member keys
(`5e22:067c`) are ported already as `member_key`; 45a calls it where the camp's
menu, Alt, Order and the commands stop today.

| Sub-part, branch | Routines and stops | Bytes | Flow's fixture |
| --- | --- | --- | --- |
| 45a `dqk-45a-rest`: rest itself, the say and clear of the camp (shared code) | stop `7070:0aac`; `7070:0001`, `1396:041c 04de 05aa 05e7 06dc 07f6 0d7d 0f69`, `7fd8:45d7`'s camp branch, `5f07:0b5a` (vectors 4 and 5) | ~2.4 KB | saved game A; two members hurt (`day`); eclplay's `--seed 3` (`broken`) |
| 45b `dqk-45b-study`: learning at rest | `1396:089b 0995 0c2c 0cda 0f69`, `7fd8:442e`; stop `1396:09e2` (a bundle's scrolls) | ~1.8 KB | `dqk_rest`: `study` (marks written into TIMASALIN's record) |
| 45c `dqk-45c-tails`: effects, damage and deaths outside a battle | stops `148f:2214`, `177e:156e`, `5e22:0065`, `78e4:382a` (all removed in 45c) | ~0.6 KB of tails | members' nodes 0x3e 0x2b 0x2c 0x16; 0xac 0xc4 |
| 46a `dqk-46a-memorize`: the Magic menu, Memorize, View's Spells (checked: `dqk_magic.py`'s `memorize`, `view`, `refuse` agree; with the lists' scroll bar, `21e9:082d`; its mouse zones are part 53e's) | stops `7070:0688`, `0e63`, `12b6` (the menu's Cast, Scribe, Display, left to 46b and 46c); `7070:01d4 0328 05b1 073b 0b64 0c33 1671`, `849a:2080`'s modes 0 2 5 8 | ~4.4 KB, half of it new | saved game A (`memorize`); fixtures: marks only and a long list (`view`), a used-up level and an inactive member (`refuse`) |
| 46b `dqk-46b-scribe`: Scribe and Display (checked: `dqk_magic.py`'s `scribe` and `display` agree; the scrolls' lists, the marks forgotten and the learning at rest in `scribe`; a bundle with contents is a stop no play reaches, as the game has no bundle, type 0x49) | `7070:0e63 12b6 0218 1246`, `849a:08cb 0a4a 03e6`; a bundle with contents stops at `7070:0e63`, `0218` and `849a:0a4a` | ~3.0 KB | a scroll written into TIMASALIN's items |
| 46c `dqk-46c-cast`: Cast in camp and from the commands (repo tests pass; flows `cast`, `heal` and `command` agree, three runs each: `dqk_magic.py`) | stops `849a:145b` (outside a battle) and `7fd8:0e9f` (Heal out of combat) removed; the commands' Cast (`6fea:0476`) ported; `7070:0688`, `849a:135e`, `7fd8:1044` (Cure Disease) ported; the eight ids with no handler are part 46d's (the row below) | ~1.6 KB | memorised spells written into TIMASALIN's record; the picker's last pick |
| 46d `dqk-46d-raise`: the camp's spells with no handler: Friends, Slow Poison, Strength, Neutralize Poison (0x43, 0x6b), Raise Dead, Restoration, Resurrection (repo tests pass; flows `raise` (26 steps) and `restore` (7 casts) agree: `dqk_magic.py`) | stops `7fd8:04cd`, `0778`, `0c83`, `1e5d`, `219f`, `2ccc`, `2f60` removed; the temple's cures: part 51b (see "The temple's cures and Repair" below) | ~230 lines | memorised spells, marks and drained levels written into the members' records; the picker's last pick |

- **45a: done (2026-12-23, `dqk-45a-rest`).** The rest is ported in `src/queen_camp.c`, with the camp's
  say and clear as two hooks of `cok_drawing` (`camp_say`, `camp_clear_text`; NULL for Champions).
  `dqk_rest.py`'s four flows (`plain`, `day`, `broken`, `stop`) agree with the original at each step.
  The original's extra draws at Encamp and in the interrupted rest are its memory cache's purges
  (`27fa:0f14`), frozen in the box. The counters `heal_ticks` and `rest_ticks` are not in eclplay's output,
  so they are not compared directly. Learning is 45b (below), and the effects in camp are 45c's, ported here.
- **45b: ported and checked (2026-12-23, `dqk-45b-study`, merged into `dqk-45-46`).** Learning at rest is in `src/queen_camp.c`:
  `1396:0c2c` and `0cda` (the timer and the hour), `089b` and `0995` (the marked spells, "has memorized" and
  "has scribed"), `7fd8:442e` (`queen_scroll_use_up`, for Use) and `0f69`. `queen_rest` takes a learn flag (Fix's
  rests pass false). A bundle with contents stops at `1396:09e2`. `dqk_rest.py`'s `study` flow agrees with the
  original at each step (36 checks): a rest of 56 ticks learns two of the three marks (ticks 51 and 54), the next one the third.
  Scribing was measured with poked marks (its repo test); 46b's flow compares it. The repo tests are `test_study_*`.
- **The order.** 45a first and alone. Then 45b, 45c and 46a side by side
  (merge 45c, 45b, then 46a). Then 46b and 46c side by side (merge either
  first). Only 45a touches code that Champions and Death Knights run, so only
  45a needs the golden gate.
- **The camp's text.** Outside a battle `cok_arena_say` is Champions' camp
  text. 45a gives the drawing table two hooks (the say and the clear), and every
  spell and effect that speaks in camp follows.
- **Spells in camp** (parts 46a to 46d). Cast in camp and from the commands goes through
  `queen_cast_menu`, and every spell a member can memorise has a handler after 46d.
  The potions (0x7f, 0x80, 0x83, 0x84, 0x86, 0x89) are ported in part 50a (an item's
  Use, `queen_band_c.c`'s `use_*`); the ids with no routine in the original (0x41, 0x5f,
  0x61, 0x63) stay stops.
- **The temple's cures and Repair (part 51b, done 2026-12-25).** The temple's ten other cures
  (`7825:0001`-`0614`) and Repair (`7825:08fa`) are in `queen_temple.c` (`queen_temple_cure`,
  `queen_temple_repair`); Heal calls the cure of each pick, and the list keeps its position. Each
  question is "cast cure anyway? " after its text, and the cures with a question that the keys
  answer (No or Yes) change nothing unless their dispatch runs (Raise Dead 0x4b, Restoration 0x66,
  Resurrection 0x69 in Repair). Stone to Flesh moved there unchanged. Fix (`7070:2664`, part 47) is
  not changed: the camp's Fix dispatches 0x66 only, the temple's Repair 0x69 (`7825:0a18`) and 0x66 (`0a7d`).
- **Fix** (`7070:2ad0`) is part 47's, below.
- **A stop no play reaches**: the game has no bundle of scrolls (type 0x49), so a filled one (the port keeps no bundle's
  contents; a bundle's contents stop Scribe, the marks forgotten and the scroll lists at `7070:0e63`, `0218` and
  `849a:0a4a`, part 46b). A combat-only item used in camp is part 50a's, done.

The full notes and the briefs are in `.claude/scope/dqk-45-46/`.

### Step 4's camp: part 47

Fix, scoped in December 2026 from the disassembly and thirteen DOSBox-X runs of the
original, all as read. It uses none of the memorised spells: it counts what the
members could memorise in a day for the cures they know, rests about that long,
rolls the spells and cures and heals, then rests again for the cures still needed
and cures once more. All it calls is ported.

| Sub-part, branch | Routines and stops | Bytes | Flow's fixture |
| --- | --- | --- | --- |
| 47a `dqk-47a-fix`: Fix (done 2026-12-24: repo tests pass; flows `dqk_rest`'s `fix`, `fixlevels`, `fixbroken` and `fixlate` agree) | stop `7070:2ad0`; `7070:1dd9 1e31 1f60 1f81 2103 21ba 2202 239c 259d 2638`; `78e4:44b4` (the green fire does not burn in Fix's rests, DS:b7fb) | 3.9 KB, about 250 lines | `dqk_rest`: `fix`, `fixlevels` (dead, stoned, blind, poisoned, drained members, spells a day written into the records), `fixbroken`, `fixlate` (either rest interrupted: eclplay's `--seed 3` and `16`) |

- **Ported as they are, the original's slips** (measured): one Restoration a day can give
  back several levels (`266a` lowers the pointer, not the count); Cure Blindness cures the
  selected member, not the blind one (`2a8a`); a holder of 0x24 "is relieved of a curse"
  and keeps it. Read: the dead and the drained are never counted for the second rest's time
  (`1e8c`, `1ea0`).
- **Stays a stop**: Restoration's undefined cases (part 46d), and "regains sight" with no
  member selected.
- Repair (`7825:08fa`) shares none of Fix's routines, only the handlers.

The notes and the brief are in `.claude/scope/dqk-47/`.

### Step 4's items: part 50

Use, the powers of a readied item and the bundles of scrolls, scoped in December
2026 from the disassembly and about fifty DOSBox-X runs of the original, all as
read. **A filled bundle of scrolls cannot exist in play**: no code makes one (each
writer of an item's contents, +0x39, starts from a bundle that has some), and
neither Dark Queen's data nor Death Knights' holds one. The stops for a bundle's
contents stay, as cited and unreachable.

| Sub-part, branch | Routines and stops | Bytes | Flow's fixture |
| --- | --- | --- | --- |
| 50a `dqk-50a-use`: Use an item. **Done** (2026-12-24): `use_item` (`86b8:2175`), the Items menu's Use, `849a:2080`'s kind 2 (one scroll's spells, `queen_scroll_pick`), a combat-only item in camp (`849a:1509`), and the potions and the wand 0x7f 0x80 0x83 0x84 0x86 0x89 (`7fd8:1bf9 1c9a 1d57 1d97 1e05 2c6e`, `queen_band_c.c`) | 1.6 KB, about 300 lines | `dqk_magic`: `use` (potions, wands, a Javelin; 13 steps) and `scroll` (six scrolls, ROARK a thief of 11; 6 steps): both agree at every step, the items compared too. Repo tests `test_use_*`. The original's Healing says "is Healed" at full hit points (`148f:25f7`, flag 0), as the port does. |
| 50b `dqk-50b-powers`: the battle's Use, the powers put on and off | stops `86b8:0f41` (`5045:09a7`), `86b8:16f7` (0 with 0x8c, 1, 3, 5, 9), Modify's (`66e5:4d51`) and the levels' (`8bcc:0a0b`) put-by | 0.7 KB, about 170 lines | **Done** (2026-12-24): `dqk_magic`: `powers` (six steps: Girdle, Ring of Wizardry readied and again, Gauntlets, the Eyes stoned, the cursed Eyes); `dqk_fight`: `useitem` (five counts), `eyes` (six counts). All agree; the 17 flows of the part's list agree. Mutants caught: ring 2n as n, power 5's strength, the charges not used up. Decision 1 (DS:bd91) not ported. |
| 50c `dqk-50c-aging`: the aging report at a battle's end | the stop `5045:012f` (`aging_unported`) is gone: `cok_dark_queen_aging_report` (`dark_queen.c`) through the drawing's `aging_report` hook, which `rounds()` calls where it stopped | 792 bytes, about 80 lines | **Done** (2026-12-24): `dqk_fight`: `aging`, five cases of a won battle after the clock's hundredth year (nobody old; one very old; one death with no witness; one death with one very old first; two deaths), each key wait against the original. `useitem` ends at its battle's end now. **A death from age is a known difference** (decided by the user, 2026-12-24): the original crashes after its last key press and the port goes on (the member stays dead, the battle ends normally). Golden gate (`GOLDEN_DKK=1`, against b870759): eclplay 506 runs identical, 0 differing; 81 tool outputs identical; Krynn 50 identical, with 4 unseeded and 7 real-time runs that differ as the gate classes them (exit 0). It touches `round.c`, `adventure.h` and `rules.h`. |

50b stands on 50a: both edit `queen_view.c`.

- **To port as they are, the original's slips** (measured): after "Nothing Happens" (the
  Necklace of Missiles under water) DS:b7fc stays 1, so the next memorised spell cast is an
  item's (level 6, no "casts", not forgotten); an aim left with "Abort Spell" and "oops!"
  use up the charge or the scroll's spell in a battle; Yes to "Is a combat-only item..."
  uses the charge for nothing; a scroll of Restoration in a battle is not refused.
- **Powers 1 and 3 are shipped too**: the Ring of Wizardry (ITEM.DAT 236) and the Gauntlets
  of Ogre Power (202). Only 9 is on no item.
- **Not ported** (decision 1, decided by the user 2026-12-24): DS:bd91 stays 1 after the cursed Eyes (0x8c) are
  readied, and the next effect handler of anyone is replaced by the item power's (`78e4:4f34`),
  which reads the effect's node as an item. It depends on the order of the original's
  memory (measured once: the handler was skipped, nothing was added).
- **Stays a stop**: the bundles' (above, which no play reaches: the game has no bundle, type 0x49); an item gone after its own cast; the levels'
  put-by of a power when a character joins from the roster.
- `6fea:0241`, the adventure's Inv, lists the party's plot items, not the members': not
  part of 50; part 52b (dqk-52b-menu) ports it.

The notes and the briefs are in `.claude/scope/dqk-50/`.

### Step 4's shops: parts 40 and 41

The script's STOCK, the shop, and View's Sell and Id, scoped in December 2026 from the
disassembly and 33 DOSBox-X runs of the original.

| Sub-part, branch | Routines and stops | Size | Flow's fixture |
| --- | --- | --- | --- |
| 40a `dqk-40a-shop`: STOCK, the shop and Buy (done 2026-12-25: repo tests pass; `dqk_stock`'s `buy`, `wide` and `scrolls` agree; `dqk_shops`, `dqk_treasure`'s `takeitems`, `takeboth`, `items` and `pool`, `dqk_items`, `dqk_ecl_items` and `dqk_view_mouse` agree) | stops `6c70:335e`, `771f:03b4` (a member with no items takes a counted item) and mode 1 of `177e:1ad1`, all three ported; `771f:06f4 0490 0005 03ce` | 2.6 KB, about 370 lines, `queen_shop.c` | a new `dqk_stock`: `buy` (stock 1), `wide` (stock 9, twice the price), `scrolls` (stock 7, then the temple) |
| 41a `dqk-41a-sell`: Appraise, Sell and Id (done 2026-12-25: repo tests pass; `dqk_stock`'s `appraise`, `sell` and `identify` agree) | stops `771f:0be4`, `771f:0e61`, `74b9:097c` (all three ported), `74b9:007a` as `sell_give` | 3.2 KB, about 300 lines, `queen_shop.c` and `queen_view.c` | `dqk_stock`: `appraise`, `sell`, `identify` (saves with the members' items and coins replaced) |

41a stands on 40a: its flows go through the shop.

- **The price's factor is variable 0x28** (1 2 4 8: a sixteenth to a half; 0x20 0x40 0x80: two
  to eight times; any other: the value). Variable 0x14 opens the temple and hides Sell and Id.
  The shipped scripts use every stock but 4, at half, once and twice the value.
- **The temple loses its picture today** (measured on both sides): after View the port's is
  black. 40a puts it right.
- **To port as they are, the original's slips**: a piece of jewelry kept by a member with no
  items is lost (a gem is not); Id takes its 20 steel when there is nothing new (both measured);
  steel over 32767 shows as negative in Buy (measured).
- **A known difference**: Sell's and Id's questions let a picture of several frames animate
  over the sheet, and after No the original leaves part of it there. Only the debug room's shop has one (128).
- **Not part of 40 and 41**: the vault and Deposit (43, below), the temple's cures and Repair.

The notes and the briefs are in `.claude/scope/dqk-40-41/`.

### Step 4's vault: part 43

The bank's vault and Deposit, scoped in December 2026 from the disassembly and 22 DOSBox-X runs
of the original.

| Sub-part, branch | Routines and stops | Size | Flow's fixture |
| --- | --- | --- | --- |
| 43a `dqk-43a-vault`: the vault's menu, its file, Deposit of coins and items, Take's count (done 2026-12-25: repo tests pass; `dqk_vault`'s seven flows and `dqk_stock`'s `drop` agree on the rebuilt binary; the golden gate: see the notes below) | stops `771f:09a0`, mode 10 of `177e:1ad1`, `86b8:2c32` and `86b8:1315` (Deposit), `63ee:00db` (Take's items); `604b:35bc 3600` over the reader and writer there are | 1.5 KB new, about 300 lines, a new `queen_vault.c`, `queen_view.c` | a new `dqk_vault`: `coins`, `signed`, `items` (49 items in the vault), `full` (50), `take`, `save`, `load` (Load B by a second run from its own B and vault), the vault's files compared byte for byte; `dqk_stock`: `drop` |

- **It is in play**: block 38's Imperial Bank of Kristophan (`a29d`: variable 0x31, then COMBAT).
- **Every visit writes `VAULTT.DAT`** and makes the vault's letter 'T'; a Save turns it into the
  saved game's. A visit never writes the letter's own file (measured).
- **The golden gate** (`GOLDEN_DKK=1 sh tools/golden/go.sh 80f4f66`, at `10fdbd3`; no source changed
  after it): all 506 `eclplay` runs and 81 tool runs identical; of 61 `krynn` runs 12 unseeded or
  real-time ones differ, and one in its count of dropped sound samples only (the machine's speed).
  The shared code it touches is `cok_treasure_vault` (`treasure.c`), which COMBAT calls, handing
  Dark Queen's over; no other shared code changes.
- **Found on the way** (43a puts it right): coins dropped in a shop or the treasure go into the
  pool (the shop's measured, by `dqk_stock`'s `drop`); the port loses them. The treasure's drop
  (mode 6) has a repo test only (`test_dark_queen.c`'s `test_vault_drop_modes`, modes 1, 6 and 2);
  no flow runs it.
- **To port as it is, the original's slip**: the count of the vault's items (`DS:acd4`) stays the
  last vault's in a new game, so "Vault is full!" can come early.
- **A known difference** (decision 1, left as it is): Items' Trade in the vault when nobody has been
  viewed since the program started lights the first member; the original lights no name.
- **Stays a stop**: a marked bundle of scrolls and a filled one in the file, which no play reaches (the game has no bundle, type 0x49). The
  camp's Load asked in PROGRAM 0 (`5f07:11f3`, DS:b7a7 set after the entry's run) was a cited
  stop until part 52b, which takes it on (the load, then main's camp); `load` still compares Load B by a second run.

The notes and the brief are in `.claude/scope/dqk-43/`.

### Step 4's levels: parts 48 and 49

The spell a mage chooses when training, and the level drain a script calls (PROGRAM 3), scoped in
December 2026 from the disassembly and eleven DOSBox-X runs of the original. Most of both is there: the
list's machinery (46a) and the drain with its words, pause and deaths (35b, 45a, 45c).

| Sub-part, branch | Routines and stops | Size | Flow's fixture |
| --- | --- | --- | --- |
| 48a `dqk-48a-levels`: Learn a spell after training, and PROGRAM 3 (done) | the picker `849a:2080` kind 4, mode 4 (Train, `6be8:05fb`-`06a6`) and PROGRAM 3's drain (`78e4:15bc`, `78e4:18ac`) ported, with PROGRAM 3 itself (`5f07:0c58`) | 180 bytes of data (DS:1728, the mages' lists), about 100 lines of code in `src/` (the picker's kind and mode included) | a new `dqk_levels`: `learn` (two mages and a ranger), `grimoire` (nothing known, two trainings; all known), `robes` (intelligence 11, order 3); `drain` (the shipped script's shape on all six members), `drained`, `moons` (orders 0 and 7, one with no level left), `loadchar` (LOAD CHARACTER's selection undone first) |

- **One spell a training, and it cannot be refused**: Escape and Exit ask again (measured). The list is
  the order's spells (order 1, or any other) of the levels with spells a day, those not known.
- **A ranger is never asked**, though the original tests for one: training has just made known every
  mage spell of the levels a ranger can cast (measured at 9 and 15, computed for 8 to 40).
- **PROGRAM 3 is in play once**: block 61's vampires (`a1df`, `a1e2`), twice in a row on the member
  who looks into the coffer. One of a single level dies at the first and is drained again.
- **Stays a stop**: the drain in a battle of one with no class level, and `849a:2080`'s kind 7.

The notes and the brief are in `.claude/scope/dqk-48-49/`.

### Step 4's last leftovers: part 51 (View, the temple, the treasure, the camp, the roster, the battle's end)

Scoped from a5ad00f; briefs in `.claude/scope/dqk-51-52/51`. Order: a, e, b, c, d, f.

| Part | What | State |
| --- | --- | --- |
| 51a `dqk-51a-spoils` | The battle's end: a computer's surrender (`148f:1a69`), effects 0xb0 and 0xd0 removed (`5045:0051`), a crash with a monster of race 7 standing at the results (`177e:1fe5`), the lost weapons back (`75cc:1297`). Golden gate | done, merged in 18fc241 (code 0143f5b, 1931842, 471642f; `dqk_spoils` ab710c1 with 28765b1; docs f8edfb7, 4af09ec). Golden at 471642f: 506 eclplay runs identical; krynn runs: none seeded differing (the 12 that differ are unseeded or real-time); `dqk_spoils` (4 flows) and the flows that reach the removed stops agree |
| 51b `dqk-51b-cures` | The temple's ten other cures (`7825:0001`-`0614`) and Repair (`7825:08fa`); both free | done 2026-12-25: `queen_temple.c`; repo tests `test_temple_*`; `dqk_shops`' `temple`, `wounded`, `stoned`, `cures`, `cures2`, `cures3`, `repair` and `repair2`, and `dqk_rest`'s `fix`, agree with the original |
| 51c `dqk-51c-lay` | View's Lay and Cure (`86b8:3200`, `3319`), the former paladin (`177e:21bd`), the temple's View that ends on a key (DS:c2f5) | code and repo tests done: `queen_view_lay`, `queen_view_cure` and `queen_former_paladin` (`queen_view.c`); the temple's View ends on a filtered key (`bar_key` and `temple_view` in `dark_queen.c`, `queen_view_ended`); repo tests `test_lay_former_paladin`, `test_lay_view` and `test_lay_temple_view` (`test_monster.c`); `dqk_lay.py`'s flows `lay`, `lay2` and `temple` agree with the original |
| 51d `dqk-51d-roster` | The treasure's Detect (`75cc:10da`), Icon in the camp (`7070:1da5`), Remove of an NPC (`7368:06b2`), the party emptied (`5ebd:039b`: the camp from main) | done, merged in 18fc241 (2026-12-25): tests `test_dark_queen_treasure_menu` (Detect), `test_roster_icon` (C and Python) and `test_camp_alt_icon` (the Icon), `test_roster_npc_removed`, `test_roster_emptied` and `test_program_0` (Python); `dqk_treasure` `detect` and `dqk_roster` `icon`, `npc` and `emptied` agree with the original and the measured seeds |
| 51e `dqk-51e-pointer` | Aim's Manual with the mouse (`52db:40a7`, `40d6`) | done: `queen_manual_menu` and `manual_walk` (`queen_aim.c`); `dqk_pointer` walk, strips, own, own_away and own_foe, and `dqk_fight` aim and mouse, agree with the original |
| 51f `dqk-51f-demo` | The demonstration's battle (`5045:06cf`, `75cc:1390`). Golden gate; after 52's ADD NPC | done (2026-12-25): `demo_key`, `demo_halt` and `startup_state` (`dark_queen.c`), `demo_ended` (`round.c`), `drop_key` (`combat.c`); DELAY's draw (`5f07:0a26`); tests `test_demo_key`, `test_demo_battle`, `test_dark_queen_demo_treasure`, `test_demo_rounds` (Death Knights') and `test_demonstration` (Python); `dqk_demo`'s `whole`, `won`, `escape` and `begin` agree with the original. Left: about 1 demonstration in 500 stops at an older part's stop (8 of 3,999 seeds: 5 at the FIRESHADOW's immolation over more than 9 combatants, `78e4:2f61`, where the original, run from two of the five, hangs in the same turn; 3 at a timer's kept node removed with an AURAK's effects, `1396:019f`) |

Closed without code: movement under water in View (46c's finding) is invisible, as View computes it again before it prints (measured 2 becomes 6; only the record's +0x199 differs, and the battle computes its own). The stops that stay, each with its reason, are listed in `scope.md`.

### Step 4's last leftovers: part 52 (the script's commands, the overland, the adventure's menu)

Scoped from a5ad00f; briefs in `.claude/scope/dqk-51-52/52`. Order: a, b, c, e; d beside b or c, after 51a.

| Part | What | State |
| --- | --- | --- |
| 52a `dqk-52a-overland` | The overland: its commands and mouse (`6fea:0605`), when its picture is drawn (`5e22:0000`), Encamp there (`5f07:01ae`), the mark after a fight (`7065:0011`). Golden gate | done 2026-12-25: `dqk_road`'s five flows agree with the original; golden gate clean |
| 52b `dqk-52b-menu` | Area (`6fea:0427`, `8a8b:000d`), Inv (`6fea:0241`), the black view of a loaded game (`5f07:11bb`), the menu after a lost party and main again (`5f07:11f3`, `5ebd:039b`), PRINT of a number from 32768 up (`6c70:1d18`) | done, merged in 18fc241 (2026-12-25): tests `test_menu52_*`, `dqk_area` (`area`, `area2`, `hall`, `loaded`, `off`, `battle`) |
| 52c `dqk-52c-script` | DAMAGE (`6c70:22ac`), SPELL (`6c70:260f`), ADD NPC (`6c70:307b`) | done, merged in 18fc241 (2026-12-25): tests `test_script_*`; `dqk_script`'s nine flows agree with the original, `lost` and `lost2` (after 52b's merge) too |
| 52d `dqk-52d-fallen` | A battle with a fallen member (`59c7:1c0d`), magic resistance before the first spell (`177e:1900`), the armour a BLACK PUDDING dissolves (`78e4:3f30`). Golden gate | done 2026-12-25: `dqk_fallen`'s `bodies` agrees with the original; the body table and the spell being cast cleared at each battle's setup; golden gate clean |
| 52e `dqk-52e-list` | The mouse on the party's list (`1bdb:0c00`, `0a33`), WHO's Escape and mouse (`6c70:2fe0`) | done, merged in 18fc241: the bars that show the list take a click on a row (`bar_menu_list`: Encamp, Alt, Order with its move, the commands in 3D, Magic, Take, the treasure's end, the temple, the shop and the vault); the camp's list too (a click on the one selected is View); WHO picks with Select alone, Escape taking the member shown (`queen_pick_member`). `dqk_list`'s eleven flows agree with the original; `test_list_area_*` in `test_dark_queen.c`. No shared code, so no golden gate |

Closed without code: the party's list takes no click in YES NO (`1bdb:0424`), View, Speed, Rest, Appraise (`74b9:0b2b`) and on the overland, as in the original. The stops that stay are listed in `scope.md`; what part 53 runs is in `53-gate.md`.

### Step 4's gate: part 53

| Part | What | State |
| --- | --- | --- |
| 53a `dqk-53a-stops` | The two stops random play reached: a spell of kind above 4, the timers' kept node | done: `dqk_fight`'s `reversed` and `spentwalk` agree with the original |
| 53b | An audit of the opcodes and effects against the original | done: none unported; its findings are 53d's and 53e's |
| 53c `dqk-53c-play` | Long plays beside the original (below) | done: `dqk_play`'s seven flows agree |
| 53d `dqk-53d-gaps` | A battle of more than 53 records, an import's gauntlets and cloak, block 23's missing sprites | done: `dqk_add`'s four runs agree |
| 53e `dqk-53e-scroll` | A list's scroll bar with the mouse, held and dragged; `krynn` gives Dark Queen a press once | done: `dqk_list`'s `scroll` agrees |

On the gate itself: random play with memory checks found a selected member read after a lost battle freed it (mended), and a missile that never lands now lands (the user's decision, 2026-12-26).

Part 53c `dqk-53c-play` (2026-12-25): long plays beside the original from main's menu, compared at every key (`dqk_play`'s seven flows: a new party to its first battle, that battle won and the way on, the overland, saves exchanged, five blocks' views, the ending's battle, random walks). Six differences, mended: two after a lost battle (`DS:ae65` at `5045:0781`; the frame's colours after `64b2:0500`), the member picked in a script's menu (`6c70:0ec2`) and in WHO (`6c70:304d`), the view's frame after a moving picture (`20b2:022c`), and the list drawn again after any key in the adventure's menu (`6fea:05f2`). Its review's walks (2026-12-26) found nine more, mended: a NEWECL in the block a saved game was in kept that block's variables 0x97-0xc8 (`DS:b1ed` cleared at `6c70:1dc1`); View's Trade left at the first list of coins asked for a member again (`86b8:2bb8`); "Overloaded" there without its pause's draw (`86b8:285e`); the vault's Items' Trade opened on the first member before any View, where the original marks nobody (`DS:c3eb` 0, `86b8:3ae5`); FIND NPC stored one byte where the original stores a word, the name's type giving the width (`6c70:329a`), so the next variable kept its value; Items' Drop said "Your ... will be gone forever" from where the last text ended (`86b8:15d7`); the camp's menu took Up and Down but not Home and End (`7368:00e6`); Remove's "New file name:" was not in the field it asks in, which holds 15 characters (`604b:24ed`); and a picture clipped at the left started a byte column (4 pixels) too far left where its place is no multiple of 4 (`269b:0906-0971`: one door of wall set 7, in 23 views of blocks 10, 26 and 50). Left: a click while an amount is typed (`86b8:2586`) is not lost in the original but taken by the next menu (`22b7:235f`); the port drops it, and draws the pointer's shape anew there; the side panel of a member whose items went (`7fd8:3245`, Disintegrate) still names the weapon, read through a freed pointer (+0xc), in the original alone.

## Size

Rough: each of steps 2 and 4 is about as large as all of Death Knights was,
since 94% of the cited routines have to be checked against new code rather
than confirmed identical, and steps 1 and 5 are new subsystems. Expect two to
three times Death Knights' work.

## Decisions

The user chose on 2026-10-26:

1. Shared logic in one executable, as in [The design](#the-design).
2. VGA only first; EGA and Tandy stay the optional step 6. (Done after step 5,
   as the user asked on 2026-12-26.)
3. Sound: AdLib and the Sound Blaster (music and effects) first, then Tandy
   and the speaker; no MT-32.
4. Copy protection: logged and skipped, as for Champions' camp Save; the
   DOSBox-X box answers or patches it.

## Open findings

From part 53a (dqk-53a-stops, 2026-12-25), the stops random play reached:

- **Cause Blindness's and Bestow Curse's effect level is a chosen value, 31** (`STALE_LEVEL_LOADED`, `queen_cast.c`). The original's is a byte of the address DOS loads the game at (`177e:1900`'s unset `[bp-2]`: the overlay manager's segment), which the port does not have. 31 is the byte in the checks' box (`HOOK.COM` resident, PSP 087b), so `dqk_fight`'s `reversed` compares it, and that of 97 of the 256 bytes. DOSBox-X without `HOOK.COM` loads the game at PSP 0813: 0xbc there, 28 to Dispel Magic. Only Dispel Magic (`7fd8:114e`) reads it: at level 10 it takes the blindness or the curse away 8 times in 100 with 31, 14 with 28. Left for after the port: whether to take the value of the plain DOSBox-X instead.
- **Magic resistance for these spells rolls at 44** (`queen_resist_level`, part 52d's value for spell 0), but the original's byte differs by the spell and the caster (the party given a resistance of 1 and the calls logged). At event 9: 0 for 0x26, 0x28 and 0x2c cast by a THENOL PRIEST, 0 for 0x2c by a SAHGN PRIESTESS, 250 for 0x26 by a FIRE GNT SHAMAN, 245 for 0x44's own and 68 for its poison's, 10 for 0x4c's and 0x68's, and no fixed value for 0x02 (0x24, 0x2c, 0xb0, 0xdc). For the damage: 0 for 0x04, 0x20 for 0x42, 0x20 or 0 for 0x4c. It matters only where a holder of magic resistance is the target of a monster's reversed spell; no member of the saved party has any.
- **An ENCHANTED BOZAK left in its pending list past the battle** (`148f:2c4f`) is a freed record in the next one (only the lists' own runners empty them, `148f:2ab8`, `2c4f` and `2d9b`: neither the battle's end nor the next setup does, and the next guard reads the freed record): a cited stop (block 36, seed 268 of random play; one run in some 12000). Before part 53a the port read freed memory there.

From part 48a (dqk-48a-levels, 2026-12-25):

- **The 3D view was black after a test block's EXIT** where the block runs LOAD FILES and no CALL 1 (measured with PRESS KEY, LOAD FILES 2 1, EXIT: 7178 pixels, (24, 24)-(111, 111)). Closed in part 52b: the original draws the view of a loaded game after its entry (`5f07:11bb`), and every test block runs from one. At least 28 shipped blocks need it too (a game saved in 3D there and loaded): `dqk_area`'s `area` and `loaded` compare it.

From part 41a (dqk-41a-sell, 2026-12-25):

- **PRINT and PRINTCLEAR of a number are signed in the original** (`6c70:1d18` calls `2093:01c3`, which is "%d" of a word, as the sheet's coins are); the port prints a number from 32768 up unsigned (`dark_queen.c`, `COK_ECL_PRINT`). Closed in part 52b: the port prints it signed (`test_menu52_print`). From the code; whether a script of the game prints such a number was not looked for.
- **The picture over the sheet** (measured with a picture of 128, the only one of more than one frame: the debug room's shop): after Sell's and Id's questions the original draws it over the sheet; the port does not. No flow checks it.
- **Id of a scroll bundle (0x49)**: "Fool! You must remove them from the bundle first!" stays on rows 21 and 22 in the original, which then draws only the cursor's row; the port draws the whole list, rows 5 to 21, and clears the text's first line. From the code. No other text of Sell or Id is left there, so nothing else shows.

From part 40a (dqk-40a-shop, 2026-12-25):

- **Closed in part 51c (dqk-51c-lay): the temple's View ends one Escape late** (`7825:0bb5` passes DS:c2f5 itself as View's "done" byte, `86b8:0b0c`). Ported: the flag is `bar_key` (set by `bar_menu_areas` and `list_menu_rows` as they end, cleared as a bar is drawn) and the temple sets `temple_view` while it runs View; Items' loop and View leave on it (after Items, Spells, Trade, Drop, Lay and Cure), a question's Escape inside them too. An amount (`86b8:2586`) is no bar: its Escape leaves the flag at 0 and the coins are listed again, in Drop and in Trade (measured). The finding as it was first written: (`7825:0bb5` passes DS:c2f5 itself as View's "done" byte, `86b8:0b0c`). c2f5 is 1 when the last menu ended by a special key, so in the temple only, Escape out of Items ends View at once (`86b8:0d66`-`0d8b`) and the original is back at the temple's menu; the port shows the sheet again. Measured (`v`, `i`, Escape); leaving Items by its Exit (`e`) keeps the sheet in both. Older than 40a. The shop, the adventure, the camp and the battle pass a local, so they are not affected. Part 51 should port it: a flag in `queen` set where `bar_menu_areas` and `list_menu_rows` return a key's code and cleared where they return an item, and a View that tests it after each choice, for the temple only. First trace the other writers of c2f5 (`1bdb:08f7`, `1bdb:1206`, `86b8:3488`) for Trade and Drop; that is why it is not in 40a. No flow takes this path (`scrolls` leaves the temple's sheet by Escape, which agrees).

From part 50 (2026-12-24):

- **Known difference, decided by the user (2026-12-24): a death from age crashes the original.** The aging report (`5045:012f`, part 50c) puts a member over its race's age limit to death, and the witnesses' text is copied into a 42-byte buffer it never fits (`5045:035c-03db`, `10d7:2564`): it overwrites the return address, so in six measured runs the game hung or stopped with "Error: 17" after the last key press. The port goes on: the member stays dead (status 8) and the battle ends normally with its results and treasure. Up to the last key press the port matches the original (`dqk_fight`: `aging`).
- **ROB of a readied Spiritual Hammer also takes the item after it** (`monster.c`, `rob_one`). The original writes through NULL there, so it should be a stop, as in DESTROY ITEMS. Read, not measured.
- **The adventure's Inv (`6fea:0241`), a list of the party's plot items, belongs to no part yet.** Closed in part 52b (`dqk_area`'s `area` and `area2` agree).
- **No repo test covers a new game clearing `effects.aging`** (`6478:0a01`, `new_game` in `dark_queen.c`). The tests set the flag themselves; the line is right by reading.

From part 46c (dqk-46c-cast, 2026-12-23):

- **Movement under water with variable 0x3c set is divided by 3 outside a battle too** (`177e:0be2` to `177e:0a5f`: +0x199 / 3 unless effect 0x96, and it also adds variable 0x1c and effect 0xb2). The port divides only in a battle: with 0x3c = 1 the original gives 2/4/3/4/4/3 and the port 6/12/9/12/12/9 at the command bar, before any cast (View prints the value, `86b8:0830`). Closed in part 51 without code: View computes it again undivided before it prints (measured, 2 becomes 6), so only the record's byte +0x199 differs, and the battle computes its own.

From part 39e (dqk-39e-qsquare):

- **Closed (fixed in e01154b): the round's start ignores Dark Queen's clouds.** round.c's `cok_combat_round_start` now takes the cloud from the footprint's marks (`cok_combat_marks`, as 52db:0004 does) under `may_use_needs_no_cloud`, so a record in her cloud at a round's start no longer keeps may cast and may use, and the qsquare round-two menus agree.
- **The minor globe does not stop Blade Barrier.** The brief's 0x3f guard on
  the square's event 9 cancels magic of level 3 and below only; Blade Barrier is
  level 6, so only the greater globe (0x28, below 8) zeroes the cut.
- 39d's open "combatant dedupe" (7fd8:0b0e) is now tested (`test_qsquare_occupant`).

From part 39d (dqk-39d-qclouds):

- **The icon slots 0x98-0x9c are closed as the scratch slots.** `5045:00fb-0111`'s
  `204c:004d(k)` for k 0x98..0x9c are the mirror and the missile frames, not cloud
  icons: `cok_dark_queen_battle_icons` leaves them (a comment, no code). Nothing
  reads them after the battle, so the stale scratch-slot stop in `queen_arena.c`
  stays as it is.
- **The cloud spells' "box deaths" were the harness, not the original.** The two
  scoping probes and the implementer's two drafts ended with `OSError: [Errno 5]`
  because each waited for a trap that its keys never reached (Stinking Cloud's
  cursor left the spell's range of 3, so Manual offered no Target and T did nothing;
  Cloud Kill and Blade Barrier begin casting at C, C, so their Aim comes at a later
  turn), and DOSBox-X's `-time-limit` (cokbox's `timeout`, counted in the game's
  seconds: about seven times the host's in a turbo box) ended the box with status 0
  first. The original lays and ages all three (flow `qclouds`, AGREES). `Box.read`
  now raises a BoxError naming the ended box and its time limit.
- **The cloud pool holds 0x46 nodes.** `1df9:02fc` takes a node from DS:b3d4
  (649e:00a0(0x46), set at the start); with all in use it gives NULL and the lay
  writes the node over the interrupt table at 0000:0000. The port stops there
  (undefined); unreached in play.

From part 38f (dqk-38f-touches, 2026-12-07):

- **0x91 is in no event list.** Part 38's split (and this brief) put 0x91 on
  event 4, but `148f:0512`'s case 4 (`1d 69 78 4b 74 95 83 93 ba c8 c9`, then
  the shared tail for 0x0b's `d6`) does not call it, and no other case does:
  `dqk_ev4` agrees with the original. The row `7e76:0d07` (plus three on a
  reptile, `COK_FX_QUEEN_BANE_PLUS3`) runs only through a list that names it,
  so nothing in the game reaches it; its repo test runs the handler alone.
  The lists are not edited.

From part 37h (dqk-37h-sea, 2026-12-06):

- **0xd4 is looked for on the attacker's target** (148f:0742): 0512's events 2 and 3 pass 0369 the address of the attacker's combat target (+0x40, then +0x0b) for 0xd4 alone, so the acid runs when a blow strikes a GIANT ANEMONE, on the striker (0369 passes DS:ad67, which 52db:18d6 sets to the attacker): BALTHIR's strike at ANEMONE 2 does 7, then "is squirted by anemone's acid!" and 3d4 = 9 "from Acid" on him (measured with traps at 78e4:4e63 and 4e97, DS:ad67 BALTHIR; the sting 0xd3 does not run there). The port's `effect.c` (`acting_holder`, under the rules' `acting_id`, which only the Dark Queen sets) now does the same; the flow `sea` agrees (13 draws). The sting 0xd3 runs on the ANEMONE's own blows, at its combat target (the flow's sting case agrees: two stings on BALTHIR).
- **The stun's value 6** at the flow's 3 E is not the EYE's ray: it is the EYE's own Hold Person (0x17, round 1), whose node value is the caster level (849a:1e0d), as band c1's [0x34, 14, 10, 0] is BALTHIR's level 10. The ray (0xd1) never fires in that fight (its aim is not done at either EYE's turns, in both): it is repo-tested only.
- **148f:16b4** is the square test's acid (12ab's last branch), closed by part 39e: `queen_square`'s acid uses `queen_cast_damage_typed` (type 0x100, the byte 0).

Findings from the parts (state on 2026-12-25). Each names the part that should pick it up. Planned stops (cited in the code) are not repeated
here; search for their `dqk SEG:OFF`.

From part 37d (`dqk-37d-shadow`, 2026-12-06):

- **The FIRESHADOW's immolation 0xa1 (`78e4:2f61`)** is measured since 2026-12-27 in the demonstration
  (`dqk_demo`'s flow `fire`: enemies burnt, RandSeed at every turn). Before, repo tests only: no flow held a member there: BALTHIR's strike
  reaches it, but his turn runs 0xc5 (part 37e's melee) first. Its say ("immolates") runs on the flow's FIRESHADOW turns with nobody near; the RandSeed there agrees with the original.
- **The ray's "is disintegrated" status 8** is set only from a dying target (status 5). A ready one (status 1) that the
  ray takes to 0 is killed by the damage first (status 6), and the kill keeps 6 (`60f4:00eb` leaves a status of 6 to 8
  alone). Both are from the disassembly; neither is measured in the original, and the repo tests pin the port's reading.

From part 37e (the FIRESHADOW's skin, green touch and green fire, 2026-12-06):

- **The timer walk after a removal** (`dark_queen.c`'s `pass_time`,
  `1396:019f`): the original reads the node's next before the removal (02b2)
  and goes on from it (031c). A handler that re-adds its id (0xc4, and 0x2b's
  and 0x2c's `again`, `78e4:00bf`) appends the new node (`148f:19c2`), so the
  new node is reached in the same pass only when the removed node was not the
  last. The port went on from the kept node's link, which reached the appended
  node after a last node too: a one-minute 0xc4 then burned again and again in
  one round's end, to 0 hit points. The walk now ends a record's pass where the
  removed node was the last. Measured (review of part 37e, DOSBox-X, saved game
  A with 0xc4 on five members' first nodes, SHARKMEN on the open ground, E at
  every menu): one burn a round for a member whose 0xc4 is its only node, two
  for one with a node after it; eclplay agrees on RandSeed, records, blocks,
  turn list and chains at the menus after 5, 6 and 12 E (round 1 and 2), and
  the old walk does not (every 0xc4 member at 0 after round 1). Since part 53a
  the walk goes on from the next node itself, a freed one by its bytes.
- **The FIRESHADOW's melee** (0xc9 the touch, 0xc4 on the victim): flow
  `greenfire`'s melee case, after the 37d+37e merge, measures it: FIRESHADOW x2,
  E at every menu, the first member struck at 12 E (record 5 gets 0xc4, one
  minute, flag 1; 69 to 33). It agrees with eclplay at that menu (RandSeed
  0xdc324493, records, blocks, turn list, chains, screen). Still unmeasured: the
  burn at the next round's end (the case stops at that menu), and 0xa1's
  immolation of a member beside a FIRESHADOW on its own turn (BALTHIR next to one).
- **The bare skin case** (0xc5's 0 with no weapon or a bonus-0 weapon) is
  repo-tested only: no striker with no readied weapon was found in saved game A.

From part 32 (spell band c, 2026-11-22):

- **Slow Poison's effect 0x16** was ported in part 33b; its camp tail is listed under part 33.
- **Cure Disease 0x27/0x6a** in camp needs no export of `cure_disease`: its
  handler (`7fd8:1044`) is ported and serves the camp too, once `849a:145b`'s
  stop goes (part 46c). Heal outside a battle stopped at `7fd8:0e9f` (removed in 46c);
  the original runs the battle's code there (measured), so 46c only removes
  the stop.
- **The camp's picker and the cast's text (resolved, part 46c).** The first
  `cast` and `heal` runs differed on the two picker screens that open after a
  cast (19,205 and 19,231 px in `cast`, 18,843 and 18,859 px in `heal`): the
  list's screen was there with "TIMASALIN CASTS / CURE LIGHT WOUNDS" on rows
  19-20 over it. The cause is the flow, not the port and not the original's
  text: a cast says "casts" as a timed message (the speed's wait, `1a62:0960`,
  the table `DS:1cd8` at variable 0x12, which is 4 here: 1000 ms), and the
  picker opens after it. The steps that open the picker were waited for with
  the default wait, which returns inside a timed message, so they caught the
  moment between the two. They now wait with `say` (`dqk_magic.py`'s
  `settle`: the text window and RandSeed still for 1.6 s, then the wait for a
  key). The port's clear of rows 19-20 (`queen_camp_spell_text`'s end,
  `177e:1665`) was right. `cast`, `heal` and `command` agree at every step,
  three runs each. Not masked, no tolerance.
- **Item powers** (part 50): in `86b8:16f7` powers 2, 4, 6, 7 and 8 do nothing;
  0 (the cursed Eyes' gaze, 32e and 50b), 1 (the mage's fifth spells), 3 and 5 (strength) and 9 (off:
  effect 0x17) are ported in part 50b.
- **Berserk at a battle's end** (a fixture with confusion's 61-80 roll): 0x4d
  is removed with its handler at the battle's end; the original's order there
  (`5045:0001`, removal before or after the combat blocks are freed) is not
  measured, and it decides which side a berserk monster ends on.
- **Dispel Magic's freed-next guard** (`7fd8:1232`, an undefined stop) can be
  reached in real play: 0x38 appends its 0x19 at the end of the chain, so
  Dispel on a holder whose chain ends [.., 0x38, 0x19] stops. If a play-through
  meets it, measure the original before changing the stop.
- **Dispel Magic's clouds** (part 39f): ported (`queen_band_c.c`'s
  `dispel_clouds`, flow `dispel_clouds`); the stop `7fd8:12cc` is gone.
  What remains: `10d9` reads `DS:c7e5` when the caster's level is below the
  cloud's. When this cast's targets' loop tried an effect (`11b7`, the
  port's `stale`) that is exact; when it tried none, the byte is what an
  earlier spell left (Enlarge `7fd8:02fd`, Sleep `061c`, Death Spell
  `3140`; not in a saved game, 0 at the start), and the port stops,
  undefined and cited (decision 4). Keeping the byte game-wide would remove
  the stop (four writers). Not measured: the flow's caster is above the
  cloud's level.
- **Event 9's list** holds 0x3f 0x4c 0x4f 0x5d, whose rows were
  still `COK_FX_MISSING`, so a Haste, Slow or other event-9 target holding one
  stopped. (The list itself agrees with `148f:0512`, checked on 2026-12-06. Part
  35a ported 0x8a 0x8d 0x8e 0x8f 0x9e.) Parts 36a and 36c ported 0xa5 (the
  cancel, `78e4:316c`) and 0x7b (the mind guard, `78e4:20dd`, in the mages flow);
  part 37a ported 0x4c 0x4f 0x5d. Part 38b ported 0x3f (the minor globe, `78e4:0e3e`; repo tests only, no flow), so no id on event 9's list is unported now: this finding is closed.
- **From part 36c:** the source of 0x7b is Mind Blank: spell 0x7a's record
  (DS:27e9 + 0x16 * 0x7a) has 0x7b at +0x0e, the effect the apply adds (read
  in part 38's scoping, not measured). The
  fire touch's 0x6c (SALAMANDER 73) is repo-tested only: no script loads it.
  (The armour's AC gain in the mages flow, 50 -> 61 on the struck wizard, is
  measured and explained: its 0x11, `78e4:02b9`, raises AC to 0x39 on the same
  event 0x0b before 0x7a adds 4.)
- **Unreachable today, guard if that changes:** ROB with "all" on a readied
  hammer frees it twice in the original (`6c70:293c`); in the port it would
  remove the next item. The AI's weapon swap (`queen_ai.c`, `chosen`) could
  shift if a readied hammer before it were freed. Both need the hammer to
  outlive a battle, which it does not (0x17 is battle-only).
- **Repo tests only, no DOSBox-X flow yet:** Slow (eclplay agrees with the
  scoping probe), Reduce, Entangle, Confusion, a kept sleeper, Fear's failed
  save, Feeblemind's effect 0x44, berserk 0x4d, Cause Disease, Poison, Slay
  Living and Harm (computer-only), Remove Curse, the hammer's readying, Dispel
  Magic. Dispel's flow is cheap: `dqk_modify` can write BALTHIR's chain nodes
  as `effects_1_case` does, then C, C, E, Aim at his own cell, T (~40 lines).

From part 33 (spell band d, 2026-11-24):

- **Flesh to Stone never adds 0x41** (`7e76:069f`, part 38; confirmed in
  part 38's scoping: nothing in the shipped data adds 0x41, so 38f ported it
  with repo tests only, `3043226`, and it is still unreachable). A member who
  starts a battle not active is a body now: the placement's stop `59c7:1c0d`
  is ported (part 52d, `dqk_fallen`), so that stop no longer stands in a
  Stone to Flesh flow.
- **Monster Summoning searches around the first list record, not the
  caster**; an off-map neighbour cell hangs the original (the port passes
  over it, see "Left for after the port").
  A summoned size past the footprints (size 11) is unmeasured.
- **Slow Poison 0x16 at camp**: a kill in camp is now measured (0xac's and
  0xb9's): two RandSeed draws, and `cok_combat_kill` has that shape with the camp's say
  (parts 45a and 45c). When 0x16 ran out at rest on a
  0x37 holder, the original did nothing: no text, no death, no draw.
- **Item powers 0x8a, 0x8b, 0x8c** (part 50): ported with repo tests only
  (since 50a an item's Use casts them, 0x8c on ready is 50b's).
  Test them through items; 0x8c's caster must be in the party list or it
  stops; 0x8b's missile direction/frames and 0x8c's wait, pause and screen
  clear are unobserved.
- **Iron Skin** (`7fd8:370d`): if it adds 0x77 with on_remove, removing the
  node re-runs `78e4:2039` with the stale damage; measure the original if met.
- **Repo tests only, no DOSBox-X flow yet:** Destruction
  (computer-only), Disintegrate's kill and item strip (WALKER saves at the
  flow's seed, on the edge 11 vs 11), Flesh to Stone, Death Spell's and PW
  Kill's kills (the band_d3 flow casts both but nobody dies), Otto's hit path,
  Stone to Flesh, Mass Charm's NULL-caster stop.
- **Flow lesson:** eclplay writes a mark for every turn, the original's tail
  trap only stops at the party's command turns, and End draws nothing, so
  several marks can share a RandSeed. Take marks by number, never by seed.

From part 35 (the undead, 2026-12-05):

- **35a: the SPECTRAL MINION is a spell fixture now (36e).** Its magic
  resistance of 20 (MONCHA 21, +0xcc) stopped every spell's event 6 or 9 at
  the unported roll (dqk 02ed); 36e ports it, and the `resist` flow runs
  band b4's Cone of Cold on it (not resisted: 92 -> 75). The 35a flow `undead_a`
  still puts 0x7e and 0x8e on WALKER's node 0; a save on the minion (the 0x7e
  flow the plan meant) is left to the coordinator, since it is one constant
  in `undead_a`'s set-up.
- **35a: repo tests only.** 0x7e's roll of 0x14 needs damage of type 0x10,
  which 0x46 (`78e4:0fbb`, inside its routine at `0f6b`) now writes (37b: the
  gaze's save on a 0x7e holder, `test_spiders_gaze`). The flow `spiders` does not
  reach 0x7e (its optional case, the hulk on a 0x7e holder, was not run). 0x72
  (`1c59`, inside its routine `78e4:1c12`: ported in 38e, still unreachable: nothing adds 0x72) and 0x7c
  (`7e76:11fc`) write it too (parts 38 and 35d). 0x8f's roll
  of 0x64 needs a save of type 0, and every save the port makes is of type 4
  or 1. 0x8a needs Confusion's 0x23 (band c2's Confusion has no flow either).
- **35a: the save roll is compared in the original only.** 0x8f at event 9
  reads the last save's type word (DS:c2eb), stale. `undead_a`'s sleep case
  reads the original's: 0 at the menu (as the port's `rolls.save_type` starts)
  and DS:b2e7 0x64 at the tail. eclplay writes no save roll, so the port's is
  pinned by `test_undead_a_poison` alone; a type word left by an earlier
  save of another type is not measured.
- **35b: Energy Drain's drain is repo-tested only.** 0x65's routine is the
  WRAITH's too, which the `undead_b` flow runs; the cast (computer only)
  has no flow. Its NULL target returns and a freed one stops as undefined
  (part 33's finding, lifted).
- **35b: the paralysis' failed save has no flow.** The real LICH's 0x58
  (`78e4:12b5`, event 0x0e) fails WALKER's save only after the 15th E, and
  the cruel blow that follows ends the battle, so no menu is compared; the
  repo tests pin the 0x34 node and the words. The real GHAST (0x89, 0x8d,
  0x8f) and MUMMY (0xab at the setup) have no flow yet; 35a and 35d are merged; 0x84 and 0xaa are run from BALTHIR's node 1 in the flow.
- **35b: the MUMMY's 0xd7 and 0xac are added raw** (`78e4:3620`, flag 1).
  Ported in part 38d (`78e4:4ee7` the mending, `37aa` the rot, queen_effect.c): each re-adds itself when it counts down (10 and 30 days).
- **38d: the camp's rot drew RandSeed in the original, not in eclplay: fixed** (flow `timers`, checks.md). 8 draws (0x3039 ->
  0xed699511): 177e:156e's camp shape draws one random(1000) per character of "Rots..." while the text is slow (1a62:0311's
  1df9:052a) and one for the speed's wait (1a62:0960); the port said it through `cok_arena_say`, which outside a battle is COK's
  camp say (no draws). The rot says it with `cok_arena_say`, the camp's say outside a battle (part 45a's hooks). Its death outside a battle is `cok_combat_kill` as in a battle (part 45c): measured two draws, the say with no wait, and flow `deaths`; any Dark Queen death in camp (0xb9's "dies from disease" too) takes the same path.
- **35b: PROGRAM 3 cites the drain** (`dark_queen.c`'s `program_cite`): settled in part 48a. PROGRAM 3
  drains the selected member a level (`queen_level_drain`); the cite is gone. The drain outside a battle
  says the camp's shape (177e:156e), and 148f:00d4's kill outside combat redraws the party list.
- **35b: a drained mage of order 0 or past 6**: settled in part 48a. The moon is var 0x1f9 + order with no
  clamp (`queen_effect.c`'s `drain_forget`, measured in the `moons` flow: order 0 keeps five, order 7 keeps four).
  Party mages have orders 1-3.
- 35c: **The real MUMMY flow** (MONCHA 38: 0xa8 0x62 0x9e 0x8f 0x8d 0x67 0xa9
  0xaa 0xab) has no flow yet; parts 35a (0x62, event 6) and 35d (0xab, the battle's setup) are merged. `undead_c` puts 0xa8 and 0xa9 on party members with `dqk_modify`
  (a SHARKMAN's chain comes from MONCHA, which no flow patches); once the
  pairs merge, a melee and a Fireball on MUMMIES can replace those cases.
- 35c: **0xa8 at event 5 is unmeasured with a type set**: `52db:01dd` clears
  DS:bebd after its events and 849a:10f9's end clears it after a spell, so
  every melee the flows reach sees type 0. A path that leaves a type set
  before a melee's damage (none found) would add the dice count there.
- 35c: **`0d35`'s other callers**: 0x3c (`0d8c`, need 3) and 0x7d (`210a`, need 2)
  are rows of `COK_FX_QUEEN_NEEDS_BONUS` with their value (part 37a ported them);
  0xc1 (`4223`, part 37g) calls `0d35(0xff)` and then looks up the struck item again.
- 37g: **The dissolve's freed read** (`78e4:3f30`): settled in part 52d, from the
  disassembly (read, not measured in DOSBox-X): `177e:13d2` writes 0 in the
  freed armour's link, so the walk ends there, the damage is 0, and a readied
  armour after it is not touched (repo tests `test_pudding_dissolve`). 0xba's
  "Disolving" and "Dissolves" texts are taken from the image, as printed.
- 37g: **0x61 (TASSLEHOFF, DAWNSHINE) is repo-tested only:** they join the
  party by ADD NPC (part 52c: the shared `add_npc`); `dqk_script`'s spell flow asks for 115
  (TASSLEHOFF) with the party full, so no flow holds it.
- 37g: **0xcf is not reached at the DISIRs' menu after 12 E:** the original
  has nobody crippled there: the DISIRs' four swings by then all miss
  BALTHIR (eclplay's log), so 0xce (events 2 and 3, on a hit) never runs and
  the DISIR case measures none of 37g's code. The flow prints this as a note,
  not a check. The venom and the cripple stay repo-tested only (a longer
  fight, or 0xce on BALTHIR's node as `draconians_venom` does 0xc7, was not
  tried).
- 35c: **Repo tests only:** a missile against 0x42, 0x67 or 0xa9 (`07d4`
  takes the ammunition first; saved game A's bows and arrows all have type
  byte 7 1 and bonus 2, so a shot looks like the melee), a cursed weapon
  (bonus 0xff passes 0x67 but not 0xa9), a monster of race 7 striking a
  holder of 0x67 bare, and an arrows' type past ITEMS (stopped).
- **35d: 0x7c (the VAMPIREs' gaze, `7e76:11d6`) is unreachable in the shipped
  data.** No event list holds it and no code calls it by id: `78e4:58e5` reads
  the handler table with a variable id only for 017d's removal of a flag-1
  node, the event lists and an item's power (`86b8:17f1`; `78e4:4f34` adds the
  item's +0x37 with flag 1 on ready). MONCHA 32-35's 0x7c nodes are flag 0 and
  permanent, and no MONCHA item has +0x37 0x7c. Ported with repo tests only;
  part 40 (treasure) or 50 (item powers) should flow it if an item with 0x7c
  turns up. (Part 38's scoping read all 254 ITEM.DAT entries: none has
  0x7c as a power-0 effect; item 252's 0x7c is a scroll's spell byte.)
- **35d: the GHAST's stench puts 0x94 on the GHAST**, not on the one that
  failed the save (`78e4:247f` pushes the holder), one node per failure; only
  the first counts at event 0x0a. Reproduced.
- **35d: no flow yet; the parts are merged:** a real GHAST (52: 0x84
  0x8d 0x8f, 35a/35b), a VAMPIRE (32: 0x62 0x06 0x67 0x7e 0x66 0x5c, 35a-c)
  and the MUMMY past its first turn (0xa8 0x62 0x9e 0x8f 0x8d 0x67 0xa9 0xaa).
  `undead_d`'s stench on BALTHIR reaches only the say and an empty list (no
  enemy within 1 at his first turn); the saves, "Affected" and 0x94 are repo
  tests until a GHAST fight reaches a member.
- **35d: the stench's loop counter is the global DS:ae26** (the port's is a
  local). A routine its body reaches that stores DS:ae26 would move the loop;
  none on event 0x0c's list does today (the 78e4 writers are 0x84's `213a` and 0xa7's
  `3441`, on other events). Recheck if one is added to event 0x0c.
- **35d: `load_original`'s hold can come before the first turn** where the
  set-up's texts wait (the MUMMY's saves): the spin and a timed wait both leave
  the polls still. `undead_d` passes `ready` (the turn list made); a flow with
  set-up texts should do the same.
- **35d: effect.c's "loses" log line** reads the first name byte as a length,
  as Champions' names are stored; Dark Queen's are C strings, so it logs
  "UMMY loses 0xab". Cosmetic (the transcript's `effect:` lines only).

From part 36a (the dragons' cone breath, 2026-12-06):

- **36a: the missile's endpoint is unobserved.** The breath's missile flies to
  the first target's cell (`cok_arena_missile`, one frame, delay 0x1e); the port
  mutant that aims it at the spell's cell survives. The drawing table is a
  static const, the flight restores the screen, and the view recentres the same
  for both cells, so nothing in the run tells them apart. A hook would need
  the flight's cell coordinates from the original (a breakpoint at `7e76:12a1`'s
  missile call, not measured).
- **36a: the side test's cancel is repo-tested only.** A breath whose target
  shares the holder's side is cancelled (no words, no damage, no turn end,
  value kept); no fixture of the original puts a dragon among its own side.
- **36a: WHITE, BLACK and DEATH dragons, and 0xca's paralysis, are unmeasured.**
  Their ids run the same routine (`12a1`) with other widths, words and types;
  the breath flow covers the RED DRAGON only, and the 0xca case is repo tests.
- **36a: 0x49 on a target is repo tests only.** The protect case (WALKER's node
  0 as 0x49 with `dqk_modify`) was not run; the cancel's type mask (type & 0x20)
  is pinned by `test_breath_cone_protect` alone.
- **36a: the 0x53 breath's dice amount is 16-bit (24d10 + 12, at most 252).** The brief said it can pass 255;
  `cok_dice_count` returns a byte, so the maximum is 252. The port keeps a
  16-bit amount, which is unreachable for 24d10 and so not measured either way.
- **36a: the cone's unwritten side byte.** Under `7e76:12a1`, when the cone's
  centre line meets no one, `849a:19ff` reads its unwritten bp-5 byte. Under
  12a1 that byte would come from `52db:1f78`'s frame (bp-9, the high byte of
  the picked record's segment), not the 0xff that `queen_cone` assumes. Not
  reached in 228 lone-target placements x 20 seeds (0x54, 0x55, 0xca, 0x60),
  because Hold Person's reach is inside every cone.

From part 36b (the dragons' steam, poison and lightning breath, 2026-12-06):

- **36b: the GREEN DRAGON's poison (0x5a, `7e76:0ebf`) and the SEA DRAGON's steam (0xcc)
  are unmeasured in the original.** A probe of the GREEN DRAGON (MONCHA 83, counts 11 and
  12) was refused by the permission check, so there is no flow case for them; their routine
  is repo-tested only. The BLUE DRAGON's lightning (0x5b, `7e76:10ab`) is in flow
  `breath_bolt`.
- **36b: the NULL first target of Lightning Bolt (`7e76:10ab`, `5837:16dd`) is cited, not
  tested.** A done aim lists its cell's combatant in every layout tried, so the stop is
  unreached; the count-0 branch of the cone (`7e76:0ebf`) is unreached for the same reason.
- **36b: two mutants survive the repo tests:** the lightning's missile to target 1's cell
  (missiles are not logged, and a done aim's target 1 is on the spell's cell) and the cone's
  count-0 return. Each is an observation the tests do not make, not a wrong branch.

From part 36f (the AURAKs' breath and bolt, 2026-12-06):

- **36f: 0x97 is ported with repo tests only; no record reaches it.** Its only
  removals are 0xa0's and 0xa3's (`148f:017d`, both part 39's: 39b), and 017d runs
  a handler only for a flag-1 node; both AURAK holders' nodes are flag 0, and
  nothing re-adds 0x97 with flag 1. (Part 38's scoping found no item, save or
  MONCHA record with +0x37 0x97, and 0xa0 and 0xa3 move to part 39.) Part 39b
  (`dqk-39b-aurak`) ports those two removals, so 0x97 now goes with no handler
  when 0xa0 or 0xa3 runs out (repo tests only, `test_aurak_form` and
  `test_aurak_spent`; no flow case holds 0x97, so removal is not shown by the
  flow `aurak`): its node is still flag 0, so its own handler is still never run. If an item turns up that carries it, or
  DQK's timer walk turns out to remove through 017d with the handler (a node's
  minutes running out in a battle round, not measured), a flow becomes possible.

From part 37b (the spiders' poison and the UMBER HULK's gaze, 2026-12-06):

- **37b: the gaze's aim takes the selected member as caster.** The aim is Poison's targeting (`queen_targets` for 0x44, DS:c6ed), which pushes `(&done, 1, 0x44)` only. The caster is the selected member (DS:ad67), not the holder, and the code follows that.
- **37b: the gaze's distance-2 branch has no test.** `queen_targets` for 0x44 never picked a victim two squares away over 300 seeds (along a row and a diagonal), so the real aim never reaches the distance test (`51c2:0b26`, below 2).
- **37b: two cases are repo tests only.** The UMBER HULK on a 0x7e holder (the save rolls 20, no 0x23) and the ENORMOUS SPIDER's 0x40 in the second slot (event 3) are not in flow `spiders`.
- **37b: the failed bite's exact draw count is not pinned.** `cok_cast_add_effect`'s say and the kill's waits draw, so `test_spiders_bite` asserts the outcome and the save roll, not the RandSeed after a failed save.

## Left for after the port

Things kept as they are on purpose, to be decided once the port is complete.

- **The FIRESHADOW's fire with nine or ten combatants beside it** (done, 2026-12-27; `78e4:2f61`, effect 0xa1). The
  original burns them all, then hangs as the routine returns: its frame holds eight, and the ninth goes over the saved BP.
  The port stopped there; now it burns them all and goes on. Measured: the original as shipped hangs in the same turn
  (RandSeed 90 and 1423 at main's menu, then the demonstration) with RandSeed as the port's after the fire; with a longer
  frame (five bytes of a copy of `DQK.EXE`) it plays both battles to main's menu, draw for draw as the port does
  (`dqk_demo`'s flow `fire`, 1423). With the side test taken out of both, so that the ninth is burnt too (481), the
  original again hangs only after the nine draws. (The seeds noted before, 200 and 3307, no longer reach it, in the original either.)

- **A GAS SPORE that bursts with more than eight round it** (done, 2026-12-27; `78e4:3bda`, effect 0xb6; block 66 only).
  Its frame holds eight as well. Measured in the original as shipped: with ten round it the ninth and tenth are spared (their
  places in the frame are overwritten before they are read) and the battle goes on; with thirteen it hangs. The port
  stopped at nine; now everyone in range is hit. With a longer frame (five bytes of a copy of `DQK.EXE`) the original does the
  same, draw for draw (`dqk_fight`'s flow `spore`: the bursts among thirteen and ten).
- **An AURAK that explodes** (done, 2026-12-27; `78e4:317f`, effect 0xa6) had the same stop, never listed here. It cannot be
  reached in the game's own fights: both AURAKs (MONCHA 77 and 91) stand on one square, with room for eight round it. The stop
  is gone all the same, and everyone beside it is hit (repo test only, `test_blast_explodes`; not compared with the original).

- **Monster Summoning with the first combatant at the edge of the map** (done, 2026-12-27; `7fd8:3fa4`). The original means
  to pass over a place off the map, but its four jumps (`40aa`, `40b3`, `40bc`, `40c5`) land just past the step to the next
  direction, so it tries the same place for ever (measured). The port stopped; now it passes over it. With the jumps repaired
  (four bytes of a copy of `DQK.EXE`) the original gates the two monsters in on the same places, draw for draw
  (`dqk_fight`'s flow `band_d6`: ROLAND at the top edge and at the bottom edge).

- **The rest of the original's own failures** (done, 2026-12-27; `dqk_fight`'s flow `rare`, `dqk_levels`' `ranger`,
  `dqk_magic`'s `mighty`). Each was a stop; each was read or run in the original as shipped first:
  - **Aim, for a member the battle had no room for** (`52db:3465`). Not as rare as it was thought: in a dungeon the last
    member of the party has no cell whenever the five others are unconscious as the fight begins. He is in no list, and Aim
    quits to DOS (seen). Now Aim shows him himself, with no Target, as the original does once its call that quits (`34ae`)
    is jumped over: the same at each of nine keys.
  - **Cone of Cold and Fear aimed at the caster** (`849a:1a9d`). The original sends the cone along bytes it never wrote and
    hits no one (measured: levels 9 and 2, and Fear). Now such a cone has no targets and the spell is spent, draw for draw as
    the original as shipped in those three. On other ground its stray cone might meet someone; the port's never does.
  - **A ranger drained of a level with more mage's spells than he may have** (`78e4:158d`). The byte never set was 0x72 in
    all seven drains it was read in (levels 11 and 15, three members, by a script, a WRAITH and a SPECTRE), so he keeps
    the spells, and so he does in the port.
  - **The Hoopak's effect with no weapon readied** (`7e76:0c28`). The original adds a stray byte to the damage (2 and 114
    read). The port adds nothing, as the original does with one byte of a copy of `DQK.EXE` changed.
  - **A potion of Giant Strength at a base strength of 21 or more** (`7fd8:1cdd`). The strength stays, nothing is said and the
    potion is used up, in both; the port's effect has the usual value, 121, where the original's is a stray byte.
  - **A drain on one with no level left** (`78e4:18ac`), in a battle too: he dies of it, in both. His experience is nonsense
    in both (0x40000000 here, as in the original outside a battle; 0x41018202 there, read far past his record).

### Where the original itself fails, and the port stops and says so

- **A sweep** at a target that is not among the neighbours it counted: a byte
  never set (`src/attack.c` 865, `432f:110b`, which the three games share). Dark Queen
  cannot reach it: a sweep needs neighbours below level 1, and no monster of the
  game's (98 in MONCHA) is below level 1. Left as it is.

### Where the port stops and the original goes on

- **Dispel Magic on a higher-level Stinking Cloud** of an enemy's, with no
  effect on anyone in the area: the run ends, because the byte an earlier spell
  left is not kept (`src/queen_band_c.c` 727, `7fd8:10d9`). Uncommon. Kept by
  the user's decision in part 39. No check of the original reaches it.

### Where the port goes on and the original does not

- **A missile that never lands:** a long shot at someone on the very edge of the
  battlefield can fly for ever in the original (`51c2:00df`; about 2 of 1,000
  random shots). By the user's decision the port lets it leave the view twice,
  as the original does, then shows it at its target (`fight.missile_lands`,
  `src/arena.c`). Every other shot is unchanged. Champions and Death Knights
  still stop there.
- **Death from old age:** the original crashes after its last message; the port
  lets the member stay dead.

### Known differences, small

- The cursed Eyes: the original then skips or garbles the next effect of
  someone. Left out by decision.
- A picture of several frames is not drawn over the sheet after Sell and Id (the
  debug shop only).
- A mouse button held on a list's row and moved: the original's current row
  follows the pointer and the list scrolls past its ends (`1b05:0579`), at the
  machine's speed; the port keeps the row clicked. The scroll bar itself can be
  held and dragged in both.
- A click made while the game is busy, or while an amount is typed: the original
  keeps it for the next menu (`22b7:178c`, `235f`, `DS:cb49`); the port loses it.
  At the amount's prompt the original's pointer keeps its last shape.
- The panel of a member whom Disintegrate killed still names the weapon in the
  original, read through a freed pointer. Not to be copied.
- Quick: Alt-S, Alt-T and a mouse press thrown away with the waiting keys
  (`2093:0136`) are not followed exactly.
- A melodic channel set to bank 127 (the drums') is moved to the drum's own note
  by the original's AdLib driver, not by the port. The game's songs use bank 0
  alone.

### Never compared with the original

- The story as one chain: each block was run and compared by itself; nobody has
  played both from start to end.
- Entering a town from the overland; the numbers of magic resistance before a
  program's first spell (a chosen value, 44).
- By ear: the music and the effects were compared by their writes to the
  hardware, the title's song by its sound too, with the measured curves of
  DOSBox-X; nobody has listened to both.
- Long fights to the end; sounds in step with the picture; speed; real mice and
  joysticks. Left out of the 16-colour displays: the adapter check (the port
  has every display), the Tandy's memory message on a 640K machine, and colour
  6 shown brown on a VGA card in EGA mode (the port shows it light red).
- Monsters: a real GHAST or VAMPIRE at work, the MUMMY past its first turn, the
  LICH's paralysis failed; the DISIR's venom; the breath of WHITE, BLACK, DEATH,
  GREEN and SEA DRAGONs, and where a breath's missile ends; the grip's loss.
- Spells, tested in the port only: Slow, Reduce, Entangle, Confusion, Fear with
  a failed save, Feeblemind, Destruction, Disintegrate's kill, Flesh to Stone,
  Stone to Flesh in battle, Death Spell and Power Word Kill with a kill, Otto's,
  Mass Charm, Slay Living, Harm, Poison, Cause Disease, Energy Drain as a spell.
- The burn of green fire at a round's end, Berserk at a battle's end, Iron Skin
  wearing off.

### Checks that cover nothing, and code that nothing reaches

- Effects no monster, item or spell of the game gives: 0x3a, 0x41, 0x43, 0x50,
  0x51, 0x52, 0x63, 0x72, 0x7c, 0x85, 0x91, 0x97. Ported and tested in the port;
  no play shows them.
- Bundles of scrolls: ten stops and a few texts, and no bundle in the game
  (`src/queen_camp.c` 223, 338, 412; `src/queen_magic.c` 311, 338, 360;
  `src/queen_spells.c` 188; `src/queen_view.c` 98, 487, 555).
- NPC 140 in block 4: the variable that asks for it is never set by any script.
- Dispel Magic on a higher-level cloud (`src/queen_band_c.c` 727): no check of
  the original reaches it today.
