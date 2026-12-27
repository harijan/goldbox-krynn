# Games

Part of the [developer notes](../DEVELOPERS.md).

The port is to play *Death Knights of Krynn* as well (see
[DEATH-KNIGHTS.md](../DEATH-KNIGHTS.md)), and *The Dark Queen of Krynn* (see
[DARK-QUEEN.md](../DARK-QUEEN.md)). Everything that differs between the
games goes in a descriptor, one a game: `cok_rules` in `src/rules.h`, with
Champions' in `src/rules.c` (`cok_rules_champions`), Death Knights' in
`src/rules_death_knights.c` (`cok_rules_death_knights`: see Death Knights
below) and Dark Queen's in `src/rules_dark_queen.c` (`cok_rules_dark_queen`,
read headless so far: see The Dark Queen below). A front end picks it once,
before any file is read, from `--game` (`champions`, the default,
`death-knights` or `dark-queen`;
`cok_rules_find`, an unknown name an error listing `cok_rules_names`), and
hands it to `cok_adventure_open`, which keeps it in
`game->rules`, read through `cok_game_rules(game)`; the code that has no game (`cok_character_read` and
`write`, `cok_sound_load`, `cok_config_find`, the setup, `daximages` and
`daxcompose`'s `cok_archive_layout`) takes it as an argument. Shared code
reads what it needs from it and never asks which game it is.
`cok_adventure_open` asserts that it was given one, and `cok_game_rules`,
which every read of `game->rules` goes through, that the game has one:
a path that builds a game some other way without it stops at the first
read of the rules, with the assertion, not reading through NULL. (Tests
that build a game by hand set `game.rules` themselves.)

The descriptor holds names, the character record's layout and the data
segment's tables, a section to a concern:

| Section | Holds | Champions |
| --- | --- | --- |
| `id`, `assets` | `--game`'s name; the assets' directory without `--assets` | `champions`, `COKAssets` |
| `text` | the window's title; the title menu's heading at startup and after a demonstration (`1000:0134`, spelt differently); camp's first line (`4888:2c31`) | `Champions of Krynn`, `Champions of Krynn v1.2`, `Champions Of Krynn v1.2`, `The party makes camp...` |
| `archives` | each DAX archive the game reads, by stem: with the ECL file's number (`GEO` makes `GEO1.DAX`), with `file_digit`'s digit (`MON`, with the kinds `CHA`, `SPC`, `ITM`; `ITEM`, `HEAD`, `BODY`, `CPIC`) or alone (`SKY`); the names `6d21:01d0` loads icons by as they are; records read from a file of their own, as a `cok_rules_record` (stem, file, 0 for none, record): the font and the overland map's cursor; and `file_digit`, the digit a file's number gives the names that hold one (Str into a string[1], `4b6d:161b`, `2fd3:1d21`, `6961:05b9`, `6d21:01d0`) | `ECL`, `GEO`, `WALLDEF`, `8X8D`, `PIC`, `SPRIT`, `BIGPIC`, `HEAD`, `BODY`, `CPIC`, `COMSPR`, `CHEAD`, `CBODY`, `SKY`, `TITLE`, `ITEM`, `MON`, `DUNGCOM`, `WILDCOM`, `RANDCOM`, `MIDI`, `SOUND`; font `8X8D1` record 201, cursor `CURSOR` record 1; the first decimal digit |
| `files` | the devices' file (looked for in upper case, then lower) and the paths its lines hold after the third (`config_paths`); the item types; the directory the setup takes the game to run in and the save path's default under it | `KRYNN.CFG`, 1, `ITEMS`, `C:\COK\`, `SAVE` |
| `setup` | the setup's words and answers when there is no devices' file (`src/setup.c`): the display's screen, whether its Tandy makes the mouse `N` (`tandy_no_mouse`), the sound screen's lines, its highest digit and each answer's letter (an answer past the letters writes no line), the letters the file's second line reads as the devices 0-4 (`sound_devices`, `config.c`), the input's screen, whether a third line of another letter leaves flags never set that the game reads (`input_unset`: the run stops after the note), the other paths' line, prompt and defaults (`other_*`, for `files.config_paths` past 1), the calibration's lines and its failure's, and the note at every start | `GRAPHICS ADAPTER TYPE:  [1] CGA ...` (`11c7:0114`), no; `SOUND TYPE:  [1] C/MS` and five more, 6, `CRATPS`; `CRATP` (`11c7:0a5a`); `ALTERNATE INPUT TYPE:  [1] JOYSTICK ...`; no; none; `Push JOYSTICK #1 ...` (`177c:029d`), `Couldn't read the joystick.  Aborting calibration.`; `TANDY 1000 USERS - Make sure NUMLOCK is on.` |
| `saves` | saved games (`SAVGAM` letter `.DAT`) and their characters' names (`CHRDAT` letter number); a character's extensions: in a saved game, in the roster, its items, its effects, its spells' block (a game that keeps one); the debug mode's trace; the saved game's layout past the variables' width (`ecl.variable_bytes`): its wall table's entries and those the loader loads again, and whether the loader keeps the saved last mode (see [Party](party.md#party)); the byte the roster's list leaves a record out by; the bank vault's files, or none | `SAVGAM`, `DAT`, `CHRDAT`, `SAV`, `WHO`, `STF`, `SFX`, none, `DEBUG.TXT`; 3 and 3 (`DS:6d8a`, `4b6d:1b34`), no (the saved mode becomes the last); `COINS` 6 (`4b6d:0453`); none |
| `images` | the archives `daximages` and `daxcompose` read, by layout: XOR deltas, collections, single images; stems, `NULL`-ended; and the frames a header's count byte 0xff gives (`frames_ff`: 255 where the loader takes the byte, `127f:1c2f`; Death Knights' 256, its 256-tile sets) | `PIC1-3`; `SPRIT1-3`; the 20 others; 255 |
| `character` | the character record's layout (`src/field.h`): its size, its file's size, where a spells' block of its own lies, and where each field lies | 409 bytes, none, the fields below |
| `characters` | the routines that recompute a character where the games' differ (`party.c`, each selected by an enum: the stats from the items, `cok_stats_routine`; the classes and levels, `cok_levels_routine`), the import of another game's characters (`cok_rules_import`, or `NULL`), a paladin's experience row and the classes that count as fighters' (exceptional strength, the hit points by constitution) | `6346:0d20`, `66c2:0433`; none; none, fighters, rangers and knights (`60f4:1743`, `1628`) |
| `data` | the original's data segment (`src/data.h`): the tables the port copied from it, by DS offset, and where each table the code reads lies and its shape | 46 tables (`src/data_champions.c`), 58 named; see below |
| `ecl` | the ECL's opcodes, by opcode byte (`cok_rules_opcode`): what each does (`meaning`, a `cok_ecl_opcode`), the operands its handler loads (or a list over a header of `header` operands, or none ever), the operands a failed `IF` skips with it, and the handler the port does not carry out yet (`unported`, cited); the routines `CALL` runs by address (`calls`); the bytes a variable address holds (`variable_bytes`); the variables code reads and writes by name (`vars`, a `cok_rules_var` each: address, width, elements, the value a flag is off at); what a block's start sets (`start`); the special addresses read and stored (`reads`, `stores`); the selected character's fields at `0x7c00`-`0x7fff` (`character`, a `cok_rules_character_var` each, and `class_bits` for a field of class bits); and three handlers' constants: `COMPARE AND` of strings, `DELAY`'s wait, `HORIZONTAL MENU`'s single item (see [ECL scripts](scripts.md#ecl-scripts)) | its 66 opcodes, each its own meaning (`2fd3:0050-36dc`, `3775:1e74`), none unported; `2e10` redraw, `b203` sound, `c01e` step, `c018` wall ahead, `6803` animate (`2fd3:329b`); 2; 53 names, each a word; the portrait 0xff, the rest's encounters 0, magic allowed (`3775:01e8`); 10 reads, 8 stores (`3775:0fca`, `0e06`); 36 entries (`3775:07d9`, `0c00`); values only, the speed's, yes |
| `view` | the 3D view's tile sets (each one's first and last value, `6e22:01ab`, and the colour each is loaded with as transparent, `tile_transparent`), the wall slot that holds wall types 1-5 and that `LOAD PIECES`' two-set path loads first, whether a record's wall sets share one tile set and whether tile values are moved by the slot's set; the overhead map's tiles; `PICTURE`'s overland map; whether CGA mode has a backdrop of its own (`cga_backdrop`: a line row, no pictures) | 1-0x2d, ..., 0x100-0x127 (`DS:1ec2`), each loaded with 13 transparent (`6e22:0050`); slot 1; a tile set each, moved (`69ea:1025`, `1230`); 0x104 and 0x100; 0x79; yes (`69ea:0184`) |
| `startup` | what startup loads past the font (`3e99:005b`): tile sets from `<tiles>1` and the missiles' icons from `COMSPR`, as (first id, first slot, count); the icon slots (`icon_slots`, at most `COK_ICON_SLOTS_MAX`, 35) and their table's DS offset, for messages; whether the missiles' icons are recoloured as a `CPIC`'s outside CGA (`missiles_recoloured`: 8 to 0) | sets 4 and 0, records 202 and 203; 0-11 into 13-24, 25 into 25; 26 slots at `DS:6172` (`3e99:0466` clears 0xd0 bytes); no (`6d21:01d0`: a `CPIC`'s only) |
| `spells` | what is keyed by spell id (`magic.c`, `cast.c`): the ids' count; their names and the spell lists' headings, with their tables' DS offsets and sizes for the messages; each id's handler (`cok_rules_cast`: the port's, a `cok_cast_handler`, and the original's address, or `unported`); the durations not taken from the spell table (`cok_rules_duration`); the spell ids the code names (`ids`, by `cok_named_spell`); the spell lists' sizes; the granted powers' ids; an item power's spell; Display's search; byte 7's values for the caster, one picked and the party; who may use a class's spells (`usable_paladin`, `usable_ranger`, `usable_mage_class`) | ids 1-0x6b (`DS:2077` + 41 × id, `DS:0bfa` + 41 × level), the handlers `5b04:58ed` stores at `DS:6e3a`, 7 durations (`5b04:0f78`), 23 names; 58 and 49 (`DS:473a`, `4774`); 101-107; above 0x38, 0x17 less (`3afb:04b2`); spells 1-0x38 (`4888:17ae`); 1, 2, 4 (`5b04:127e`); no paladin, a ranger from 7, any magic-user (`5b04:0083`) |
| `effects` | what is keyed by effect id (`effect.c`, `cast.c`, `magic.c`): the ids' count; each id's handler (`cok_rules_effect`, as the spells'); the ids each event runs; the ids the party shares and Prayer's reach; those magic resistance leaves pending; the effect ids the code names (by `cok_named_effect`); Display's ids and texts; the rules' routines a game does not have ported yet (the caster level, the saving throw, magic resistance, Display); the effect whose holder's saving throw rolls 1 and where that throw reads a mage's moon; what one an effect does not take "is" | 0x79 (`DS:6b94`, `5b04:58ed` and `3f44:38ea`), events 1-0x18 (`60f4:057c`), 0x15, 0x2d, 0x2e, 0x31 and 0x31 from 6 squares (`60f4:0332`, `0352`), 0x5b and 0x52 (`60f4:04f3`), 80 names, `4888:17ae`'s; none; none, the wrapped byte (`60f4:113a`); `is Unaffected` |
| `frame` | the screens' frames (`screen.c`), by `cok_screen` (the frame, the open frame, the adventure screen, a big picture's, Memorize's, the spell lists', combat's, the sheet's, the credits'): each a `cok_rules_screen`, the screen drawn under it first, the box cleared (`1128:07e6`) and its lines, rows and columns of tiles (`cok_rules_frame_line`: a tile, or a table by the cell's column or row, and on row 0 the moons), each the frame's `base` + its value; which frame main draws after the start menu (`menu_big`) and Begin Adventuring for a loaded game (`resumed`, a `cok_resumed`) | `1128:0000`-`077c`'s layouts, tiles 0x114 + `DS:0e3a`, `0e62`, `0e7a`, `0ea3`, `0eb0`, `0e8b`, `0ebd`, `0f02`, `0f19` and the code's; the big frame in mode 3 on the map (`1000:024b`); in block 0 or off the map (`4def:01b4`) |
| `start` | the front end (`start.c`, `roster.c`, camp's Save): the title's pictures (record, cell, whether the screen is cleared first, the seconds waited) and credits (lines, their wait, whether they show after a key), a new game's block and the demonstration's file and block; the start menu's items, prompt and word, each item's routine where the port does not carry it out for the game (`unported`, cited: choosing it stops the run); Initialize Mouse/Joystick's file and words (`mouse`, a `cok_rules_mouse_menu`: the file it reads and writes, its list's prompt, word and rows, the calibration's screens and failures); the words of Pick Character, Drop, Exit, Load, Save, the roster's Overwrite, Add, and "from where" for a game that imports another's; the questions' colour; and what its commands do where the games differ (Add's paladin rules, its space, its message and marks; a Drop or Remove that empties the party ending the game; Exit's No saving then quitting; Begin's mode; PROGRAM 0 marking the party on the map; the wall table's entry the end of a game sets) | `2f55:063c`'s pictures, 1, 2, 3 at 5, 1 and 4 at 0, 1 for 5, 10 and 10 seconds, the credits (`2f55:0267`) for 10 unless a key; 0x24, file 2 block 0x39; `DS:0878`, `Choose a FUNCTION `, `Select `, none unported; `krynn.cfg` and `4def:5cc7`'s and `638d`'s words; yellow; paladins, the space, the message and marks; no, no, the entry mode, no; the first |
| `combat` | the encounter and the battle's frame where the games differ (`monster.c`, `combat.c`, `round.c`, `treasure.c`'s end of combat): `COMBAT`'s vault branch and the vault a game's port does not carry out yet; the show at distance's `0xff` for none; leadership before the setup and its words; the dead exploding after a turn and a blow, a side gone ending the round there; the setup's line, its tile counts, whether a set is kept, the open ground's builder (`cok_wilderness_routine`), the dungeon's fill and corners; the placement's clears, ambush, distances, the cell under a body, status 9; the end of combat's lost weapons, shares, effects lost, may-train, the results' words and key, the treasure menu's condition and stop, a destroyed party's words and whether a party destroyed while a block is entered still reads the adventure's menu once (`killed_command`) | the vault none; no; no; yes, no; none; `A battle begins...`, 0x19 and 0x21, no, `COK_WILDERNESS_CHAMPIONS` (`3cb2:0fc8`), no fill, Champions' corners; 255, no ambush, status 9 off the map; weapons back, shares, `DS:0390`'s 11, no may-train, `The party has won.` ..., `press <enter>/<return> to continue`, always (`351b:1968`), no |
| `fight` | the rounds, the computer's turns and the attacks where the games differ (`round.c`, `ai.c`, `attack.c`, `arena.c`, `command.c`, `cloud.c`): their words (`cok_rules_fight_words`: the attack's message, fleeing, turning undead, the computer's, the round's end, the panel, guarding, Alt-X without the Helm cheat); the clouds (`cok_clouds_routine`: Champions' or Death Knights' Stinking Cloud, Cloud Kill, cloud square, the round's clouds and Dispel Magic's part) and their words (one coughing, one choking, a cloud gone, Stinking Cloud's, Cloud Kill's poison); the battlefield's cloud and pool tiles and whether they count as terrain; the death's search for a body, its cell kept for a pool, its spell cleared; the computer's turn: a target first, the items' spells, its spell choice (`cok_computer_cast_routine`), the undead it turns and the paladins who do, its reach, morale's compare and the fleeing's effects, the flight's way; the attack's sides, the free attacks' effect, the creature flag for no dying words, a lost spell's mark, the arrows, the missile's clamp, turning undead (`cok_turning_routine`) | Champions' words; `COK_CLOUDS_CHAMPIONS`, `starts to cough`, `chokes and gags from nausea`, `The air clears a little...`, `Creates a noxious cloud`, none; 0x1e and 0x1d, no; by the stack's byte, the cloud's only, yes; no, yes, `3afb:03b9`, the stack's byte, none, range less 1, unsigned, `DISPELLING` and `GIANT_SLAYER`, 0; no, none, none, cleared, 5, 7, 0x0c, 0x1e, no, `432f:12b7` |
| `menus` | the menu loop (`menu.c`, `cok_menus_routine`: by letters, or by index, `cok_menu_pick`), the Yes/No's items for the indexed loop (`camp.c`), and the adventure's menu where the games differ (`adventure.c`: whether it keeps its own selection, whether Escape leaves Move), whether camp's menu keeps its own selection (`camp.c`) and a special key's pick of a character (`devices.c`: whether a key but Up and Down keeps the one selected) | by letters (`67b5:03e2`, `177f`); none; no, no (`475c:09ec`); no (`4888:2c31`); no, the first is picked (`546c:3334`) |
| `commands` | the player's commands in a battle (`command.c`): the routine (`cok_commands_routine`: Champions' turn `3995:0573` or Death Knights' `3e05:08af`), the words of Move's steps and of attacking an ally and whether Yes turns the NPCs against the party, Death Knights' menus' words (its turn's two-row menu, Move's, aiming's, the cursor's, Speed's), the cursor's icon slot | `COK_COMMANDS_CHAMPIONS`; `Flee:`, `can't go there`, `Not with that weapon`, `Attack Ally: `, yes; none; 0x19 (`6beb:00fc`, `6346:1a26`) |
| `items` | View and the items menu (`sheet.c`, `items.c`; see [View](camp.md#view) and [Death Knights' View](camp.md#death-knights-view)): the routine (`cok_items_routine`: Champions' `546c:0d74` and `17f9` by letters, or Death Knights' `580d:0c66` and `0ffa` by index), Death Knights' menus' words; the items list's readied column; Ready's thief level for another order's scroll and its word; the words of Use of an item not readied, of the questions of parting with a scroll and of Drop, of Trade's pick for money and the coin lists' first item, of Death Knights' Deposit; Sell's and Id's words, Sell's divisor of a count's price, whether their question starts on Yes, whether Id waits twice; Death Knights' Heal and Cure (the class, the effect and its minutes, the words) | `COK_ITEMS_CHAMPIONS`; none; `" Yes  "`, `" No   "` (`6346:0473`); none; `Must be Readied`, `is it Okay to lose it? `, `Drop It? `, `Trade to?`, `" Select"`; none; `546c:2822`'s and `2a59`'s words, 20, no, no, no; none |
| `shops` | the shop, its Buy and Appraise, the temple and its Heal (`shop.c`; see [Shops and the temple](treasure-shops.md#shops-and-the-temple) and [Death Knights' shops](treasure-shops.md#death-knights-shops)): the routine (`cok_shops_routine`: Champions' `36d0:07da`, `0484`, `58e7:1929`, `340d:0ea9`, `0be1` by letters, or Death Knights' `3b89:06f3`, `0453`, `5c72:0dc2`, `3999:07d3`, `04e2` by index); whether mode 1's redraw shows the portrait last shown in 3D areas; whether a price (Buy's, Id's) is paid from the steel and then the pool's steel, rather than from the money in steel of every coin; Death Knights' words (the menus, Buy's, the funds, a purchase's, leaving money, Appraise's, Heal's, the cures' questions and words) and the spells its cures name (`DS:030c`) | `COK_SHOPS_CHAMPIONS`; yes (`6346:2c17`); no (`546c:3424`, `58e7:0155`); none |
| `treasure` | treasure where the games differ (`treasure.c`, `adventure.c`'s `DAMAGE` and `ADD EP`; see [Death Knights' treasure](treasure-shops.md#death-knights-treasure)): the item table `TREASURE ITEMS` and `STOCK` take items from (a `cok_rules_record` and how many entries it fills, or none); the treasure menus' ways (selections from each menu's first item, special keys told apart from letters, leaving's Yes/No from No) and words (leaving with treasure left, Take's, the items' and the coins' prompts, the coin questions'); taking an item's word when overloaded and whether a counted item joins its kind; the vault's menu items, its line and the deposit's question (View's money's too); `DAMAGE`'s saving throw bonus bits, whether a save made halves the damage, its key; `ADD EP`'s words and whether those who cannot act are passed over first | none (`TREASURE` reads `ITEM<file>`); no, no, no; `There is still treasure left.  ` ..., `Take: `, `Items: `, `Select type of coin `, `How Many `/`How much `; `OverLoaded`, no; none; 0x1f, no, `press <enter>/<return> to continue` (`2fd3:2c80`); `Congratulations ` ... `gains experience!`, no (`2fd3:36dc`) |
| `creation` | Create New Character, Modify Character and the icon editor where the games differ (`create.c`, `modify.c`, `icon.c`; their lists and menus by letters or by index as the `menus` section's routine): the lists' headings; by class id the levels and experience it starts with, a paladin's effect, the classes with no spells' block; the money (the classes' dice, or so much steel); a mage's spells and those creation's training gives by mage level and order (`cok_rules_created_spells`); the reroll's, name's and save's words and whether the save names the character and starts on Yes; the items every class starts with (`cok_rules_kit` by kind, or a knight's alone); Modify's experiences of a new character, its prompt, the race and class whose charisma is held at 17, whether Keep sets `SHARES`, its most hit points (`cok_most_routine`); the icon editor's words, frame slot and most head and body | `Pick Race` ... `Pick God`, `Pick Alignment`; `4def:0ae0`'s levels and experience, no paladin effect, none; the dice; 11, 18, 12, 15, 21 and levels 2-5 any order; `Reroll stats? `, `Character name: `, `Save NAME? ` from No; a knight's (`4def:5534`); 1500, 1251, 2000, 2001, 2251, 2500, 5000 and the level changed at 0, `Modify: `, none, yes, `4def:48e9`; `Is this icon ok? ` from No, `Sorry, not in CGA`, slot 25, 13 and 31 |
| `levels` | training, the knights' orders, aging, Memorize and Scribe where the games differ (`train.c`, `magic.c`, `camp.c`; see [Training](start-menu.md#training) and [Camp](camp.md#camp)): Train's words, whether its question starts on Yes, whether free training trains, the highest levels by race and class in place of the kender's limits, the row of a class without one, whether a ranger learns only when it rises; the fixed hit points at a class's top level and a floor of 0; Knight Change's words, whether Change is always offered and special keys do nothing, the level from which a lost level costs a fixed 2; the aging after a battle (by race the ages, and its words); the spell lists' prompt, the memorize table's labels and columns, how the spells marked are kept (a list with Keep, or a question) and Scribe's questions and words; whether the camp unmarks the spells to memorize; Display's headings; the Magic menu's own selection; the camp's Fix (`cok_fix_routine`: Champions' or Death Knights') and the rest's words (the day's healing, an encounter); the rest menu's items, `Stop Resting? ` and whether it starts on Yes, whether the camp's Rest starts the menu from its first item; the camp Save's quit question | `4def:4d9e`'s words, from No, free training, the kender's limits, row 0x74, every time; 2, 0, 3, 0, 2, 1, 2, 3 and wrapping; `Knight Of The `, `Sword`, `Rose`, not always, F9 as C, none; no aging; `Choose Spell: `, `    Cleric Spells:` ... at 20, the questions `Memorize These Spells? `, `Scribe These Spells? ` in yellow from No; yes (`4888:06b8`); 11; the last menu's; none; `Rest Days Hours Mins Add Subtract Exit`, `Stop Resting? ` from No, the first; `Quit TO DOS ` |

A `NULL` stem says the game has no such archive (Death Knights has no
`SKY`, `CURSOR`, `RANDCOM`, `HEAD` or `BODY`): code that reads it must not
be reached for that game. `archives` also holds `ground` and `backdrop`
(Death Knights' `SKYGRND` and `BACK`, `NULL` in Champions; the view draws
what was loaded, see [3D view](adventure.md#3d-view)) and, for a game that picks a record's file by
the record's id rather than by the ECL file, `pic_files`, `sprite_files`
and `wall_files` (256 file numbers each, 0 for the ECL file's; `NULL` in
Champions). Most record ids are still in the code that reads them (`SKY`'s
250-252 and `SKYGRND`'s 1 and 2 at startup, `RANDCOM`'s 1, the music
drivers' 4 and 5); the startup's tile sets and icons are the `startup`
section's; one that a game reads from another file goes in a
`cok_rules_record` (Death Knights' cursor is `8X8D1` record 204).
`archives.monster_spells` names a fourth kind of monster file, the
monsters' spells, where a game keeps them apart from the record (Death
Knights' `MON1WIZ`, as its characters' `.WIZ`; `NULL` in Champions,
whose record holds them): `cok_monster_read` reads a monster's record
of it, where there is one, into the record's spells' block.

To add to it: put the field in the section of its concern (a new
section, a struct of its own, for a new concern: the character record's
layout, the data segment's tables, the ECL's, the spells', the routines
that differ as function pointers), with a comment saying what it is and
where the original holds or reads it; give Champions' value in
`src/rules.c`; read it through `cok_game_rules(game)` (or the descriptor
passed in) where the literal was; and check it in `tests/test_rules.c`
(every file Champions' descriptor names must be in `COKAssets/`). The
message strings the game shows stay where they are. The port's own
messages that name a file build the name from the descriptor; the tests
check them (`tests/test_monster.c`'s damaged files: `MON1CHA`, `SPC`,
`ITM`, `GEO1`, `WALLDEF1`, `SPRIT1`; `tests/test_debug.c`'s `DEBUG.TXT`
without a saves directory), but for a few checked by review only:
`RANDCOM`'s "record 1 is too short" (unreachable with a record that loads
as its six tiles, which are longer than the map it would hold), and the
font's, `PIC`'s and `ECL`'s load errors. To add a game: a descriptor of its own
in a file of its own (`src/rules_death_knights.c`; every program that links
`src/rules.c` links it, as `src/data_champions.c`), listed in `games`
(`src/rules.c`), which `--game` then finds.

### Death Knights

`cok_rules_death_knights` (`src/rules_death_knights.c`, its addresses
`dkk SEG:OFF` in `build/death-START_FULL.EXE`, `make death-merged`, its data
segment at `DS` 0x1bce) is DEATH-KNIGHTS.md's step 1 and step 2 (its
frames, characters, saved games and front end) and the first three parts
of step 3 (the encounter, into and out of each fight; the fight, its
rounds, the computer's turns and melee; the player's commands; View and
the items menu; and of the later parts, among them, the shops and the
temple): the tools
and `eclplay
--game death-knights` read every one of its archives and run its scripts,
their text, menus and choices, its 3D view and its overland map, read,
recompute and write its characters and monsters and import Champions'
characters, and `krynn` and `eclplay --start-menu` play it from its title,
through its start menu and saved games, into its fights: the battlefield
set up and the combatants placed as the original's, the fight played by
keys from the player's menu, or to its end with the party on Auto (Alt-Q
at the player's turn, `eclplay --combat auto`) with the original's dice,
or left with `eclplay --combat won`, `fled` or `lost`, and the script
going on. It holds:

- its files: Champions' stems but `SKY`, `CURSOR`, `RANDCOM`, `HEAD`,
  `BODY` and the music's (`MUSIC` for its songs in place of `MIDI` and
  `SOUND`: see [Death Knights' songs](sound.md#death-knights-songs)), and
  `SKYGRND` and `BACK`; the digit of `MON`'s and `CPIC`'s files always 1
  (`46b2:198c`, `7090:016d`); `PIC4-7` and `SPRIT4` by picture id
  (`6ca1:00a4`), `WALLDEF`, `8X8D` and `BACK` by wall set id (1 in file 1,
  2 in 4, 3-4 in 2, 5-6 in 3, 7 in 5: `6d21:0ec5`); `DKK.CFG`, `C:\DKK\`;
  the saved games' names (`SAVGAM?.PTY`, `CHRDAT`; see [Party](party.md#party)), the
  characters' extensions (`.GAM` in a saved game and `.PC` in the roster,
  `46b2:0abc`; `.WIZ`, `.JNK`, `.EFF` beside them, `DS:71c0`); the image
  lists (`PIC1-7`, `SPRIT1-4`, `BACK1-5`,
  `SKYGRND`, `8X8D1-5`, ...: 30 archives) and 0xff frames meaning 256
  (`123c:1c58`);
- its ECL table (`3632`'s handlers, the dispatch `3632:2a54`, the skips
  `3c1e:1b48`): Champions' but for ten opcodes, which ecl.h names past
  Champions' meanings (`COK_ECL_SETUP_MONSTERS` and on), among them
  `TREASURE ITEMS` and `STOCK` (the treasure section's), and `DAMAGE` and
  `ADD EP` by Champions' with the treasure section's rules; `CALL`'s
  redraw at `2dcb`; byte variables,
  its named variables, special addresses and character fields (see [ECL
  scripts](scripts.md#ecl-scripts));
- its view: tile values 1-0xff all from tile set 0 and 0x100-0x12c from
  the frame's (`DS:43fa`, `4404`, `70eb:01f5`), the frame's set loaded
  with colour 0 transparent, so that its colour 13 shows (the moons'
  magenta), the others with 13 (`70eb:002f`), wall slot 0 first, one tile
  set of 256 tiles for a record's three wall sets, no tile moved
  (`6d21:0ec5`), the overhead map's 0x119 and 0x129 (`6d21:0000`), the
  overland map's `PICTURE 0x70`;
- its startup: the frame's tile set alone, `COMSPR` 0-21 into 13-34
  (`4f9a:00e1`), 35 icon slots (`DS:b474`, cleared at `4f9a:0556`);
- its frames (`110f`): other tiles of its frame's set, from 0x100: one
  frame (`110f:0000` with 0; every caller outside `110f` passes 0, so
  Champions' open frame is the same frame), row 0 from `DS:070c` with the
  moons, row 23 from `DS:0734`, the sides tile 7 between; the dividers
  across with their own ends (`DS:075c`: row 16 of the adventure screen
  `0162` and a big picture's `02ab`, row 2 of the spell lists' `0537`),
  column 16 from `DS:0784`, the 3D view's box with corners 0-3, rows of 4
  and columns of 7; Memorize's (`02f8`, `110f:0000` with 2: rows 1-16
  cleared), combat's (`0345`, `110f:0000` with 1: all cleared, the bottom
  row 22, column 22 from `DS:07ac`), the sheet's (`0392`: rows 8, 16 and
  20 inside the sides `DS:07d9` and `07ef` + row, column 19 from `DS:07fe`
  + row); the credits the frame (`35c6:026e`); after the start menu main
  draws the adventure screen always (`1000:01d1`), and Begin Adventuring
  a loaded game's frame by the mode (`49cb:010b`: 0 and 4 the adventure
  screen and the party list, 3 the big picture's frame); its CGA backdrop
  is the other modes' (`6d21:0177`: no line row, the pictures drawn);
- its data segment's tables (`src/data_death_knights.c`): all but the
  treasure templates and the temple's diseases, which it has no
  counterpart of, each with the routine that reads it (see The data
  segment's tables);
- its spells and effects (see The spells and effects): names (`DS:5825`
  + 41 × id, ids 1-0x72) and headings (`DS:3770` + 11 × level), the
  handler tables (127 of its 235 ids run Champions' handler, the others
  are unported), durations (`5dc5:0ef5`), byte 7's party value 3
  (`5dc5:1182`), the event lists (`638c:055b`), its cast (`5dc5:1298`)
  and magic resistance (`638c:04c9`, see [Death Knights' casting](camp.md#death-knights-casting); its
  caster level and saving throw: see [Death Knights' fight](combat.md#death-knights-fight)); `MON1WIZ`;
  its moons'
  tiles, 0x100 + phase + 0x15, 0x0d and 0x11 (`5b7d:0000`);
- its characters (see The character record's layout): the record's 216
  bytes (`.GAM`, `.PC`, `MON1CHA`), every field the code reads at its
  place there and the spells' block of 220 bytes (`.WIZ`, `MON1WIZ`) held
  after it; its recompute, the stats `65cd:0e46` (the movement with the
  effects that double and halve it, `65cd:1241`; no fighter level) and the
  levels `69a8:050b` (spells a day in the block to 8 levels, paladins',
  3 or 4 attacks, its own thief skills, no former classes), as
  `characters.stats` and `levels` select; and the import of Champions'
  characters (`characters.import`, `46b2:10d7`, below);
- its saved games (2913 bytes: byte variables, four wall entries, the
  first alone loaded again, the last mode kept: see [Party](party.md#party)), the bank
  vault's files (`VAULT?.DAT`, `TMPVAULT.DAT`), and the savings variable
  (`0x4c33`, a word over two) a Champions game's load copies;
- its front end (`start`, see [The start menu](start-menu.md#the-start-menu)): the title (`35c6:051c`)
  and credits (`35c6:026e`), its start menu (`49cb:010b`, `DS:0cf8`) and
  its words, Load and Add from Death Knights or Champions (`--import`),
  a Drop or Remove that empties the party ending the game, Exit's No
  saving then quitting, Begin's mode from the last mode; Initialize
  Mouse/Joystick's words and file (`52cd`, `58ec`; see [Death Knights'
  mouse](front-end.md#death-knights-mouse)); and a start menu command it does not carry out yet, which
  stops the run citing its routine (none now);
- its creation (the `creation` section; see [Death Knights' creation](start-menu.md#death-knights-creation)):
  Create New Character (`49cb:05c7`), its icon editor (`3cac`), its
  items (`4bea`) and Modify Character (`25d4`);
- its encounter and battle (the `combat` section; see [Death Knights'
  encounter](adventure.md#death-knights-encounter), battlefield, battle and end of combat): `COMBAT`'s vault
  first, the show at distance, leadership, its own open ground, the
  dungeon's fill and corners, the ambush's placement, a round ended by a
  side gone, no exploding dead, the end of combat's effects, may-train
  and words;
  its combat variables (`0x7ec0`-`0x7f72` at Champions' addresses, as its
  table `DS:836`-`864` has them; the vault's `0x4d00`, the river's
  `0x4bf3`); no former classes (`cok_character_former_class` false, the
  former levels read as 0: `cok_character_former_level`);
- its fight (the `fight` section; see [Death Knights' fight](combat.md#death-knights-fight)): the words of
  its rounds, turns and attacks, most in lower case; the player's turn
  (`3e05:08af`, its menu and commands below); the computer's turns (`3f63:0000`) with its own spell choice (`05d7`), no
  items' spells, a paladin's turning; its attacks (`5340`), turning undead
  (`119b`), the free attacks, the death on the battlefield (`6f03:0fbd`),
  a lost spell marked; its clouds (Stinking Cloud's and Cloud Kill's,
  `5dc5:2934`, see [Death Knights' clouds](combat-spells.md#death-knights-clouds)); its saving throw (`638c:10f8`) and the
  effects its first fights carry (0x07, 0x4f, 0x50, 0x5c, 0x5d, 0x69,
  0x6a, 0x6c, 0x72, 0x73).
- its effects (the effects section; see [Death Knights' effects](party.md#death-knights-effects)): the
  handlers that changed, every effect its monsters carry and its level
  drain (`504d:14c7`), the dragons' breaths, the vampires' gaze, a
  monster's Fireball and the fire minions' flames; six new effects left
  (0x02, 0x04, 0x15, 0x22, 0x30, 0x3a).
- its menus and the player's commands (the `menus` and `commands`
  sections; see [Library](library.md#library)'s menus by index and [Death Knights' commands](combat-turns.md#death-knights-commands)): the
  menu loop by index with two rows (`6a69:0f1b`), its Yes/No (`2048`), the
  adventure's menu (`4307:0257`), a special key's pick (`580d:2bb2`); the
  player's turn's menu (`3e05:0ccc`) and commands (`08af`), Move
  (`10bb`), aiming (`5340:3888`), Speed (`3e05:14aa`), Attack Ally
  (`5340:2b81`), the cursor's box (icon slot 0x1c) and the missiles' icons
  recoloured as `CPIC`'s (`7090:016f`).
- its View and items menu (the `items` section; see [Death Knights' View](camp.md#death-knights-view)):
  View (`580d:0c66`) and the items menu (`0ffa`) by index with their own
  selections, the list `6a69:1b82` (`cok_menu_indexed_rows`), the readied
  column a space shorter, Ready's thief level, Deposit in the vault for
  coins and items, Heal and Cure, Sell and Id with its words and its
  steel, and camp's menu keeping its own selection (`4381:3106`);
- its treasure (the `treasure` section and `COK_DATA_STOCK_*`; see [Death
  Knights' treasure](treasure-shops.md#death-knights-treasure)): the item table `ITEM0`, `TREASURE ITEMS`, `STOCK`,
  the treasure menu, Take, the bank vault's menu and its
  deposit, the vault's mode 7, `DAMAGE` and `ADD EP` with may-train;
- its shops and temple (the `shops` section; see [Death Knights' shops](treasure-shops.md#death-knights-shops)):
  the shop (`3b89:06f3`), Buy (`0453`) paid in steel, Appraise
  (`5c72:0dc2`), the temple (`3999:07d3`) and its free cures (`04e2`),
  mode 1's redraw with the small picture always (`65cd:2db0`);
- its levels (the `levels` section; see [Death Knights' training](start-menu.md#death-knights-training) and [Death
  Knights' camp](camp.md#death-knights-camp)): Train Character (`49cb:43b6`) to level 18 by the
  highest levels of `DS:82d4`, Knight Change Order (`49cb:4ea4`, `4da1`),
  the aging after a battle (`3e05:0264`) that its haste (effect 0x27,
  `504d:0d88`) asks for, Memorize, Scribe and the spells' table to 8
  levels (`4381:0f67`, `115d`, `09c7`), Display (`4381:15aa`), the camp
  unmarking only the scrolls (`4381:0626`), and the names of those who may
  train in light magenta (`65cd:1b3b`); and camp's Fix (`4381:2fd4`).

`krynn --game death-knights` and `eclplay --start-menu` play it from the
title into its fights: a saved game loaded (its own or Champions'), or
a party added from the roster or from Champions', saves and resumes, and
the adventure in its scripts, 3D view and overland map, camp (Magic's
Memorize, Scribe and Display, Fix), `PROGRAM`'s start menu (Train and Knight
Change Order too), the encounters and their battlefields, their fights on Auto
(the player's turn by keys, `3e05:08af`: its menu, `3e05:0ccc`, Move,
Aim, Cast up to the cast entry, Turn, Guard, Quick, Delay, Bandage, Yell,
Speed, End, Alt-Q and the hidden keys, View and Use with Death Knights'
sheet and items menu; `eclplay
--combat auto` presses Alt-Q, `melee` plays every turn as the port's
melee, and `won`, `fled` and `lost` decide the battle without its
rounds), their end
of combat and treasure menu, the bank vault with its View and Items, camp's
View and Items, the shops (`COMBAT`'s and `STOCK`'s) and the temple, until
a routine not ported yet,
a spell
(Death Knights' casting lists those that cast) or an effect not ported
yet (Death Knights' effects), a
spell or effect it does not name, or a start menu command above; there the run
stops with the reason (`not yet ported: ...`), `krynn` showing it on the
screen and quitting, as it does at any stop: the original never returns
to the start menu from the middle of a script, and the port's state there
is half done. `--load` and `--party` read its saved games.

Its characters' files: a record of 216 bytes, read whole into a zeroed
record and written whole (`46b2:10d7`, `46b2:0abc`); the spells' block,
read from `.WIZ` if there is one (what there is of it; the original says
"problem openning magic file" when it is short) and written if the record
holds one, the file erased first; items (`.JNK`) and effects (`.EFF`) as
Champions' `.STF` and `.SFX`: 63-byte records with the next pointer
at +0x2a, 9-byte ones with it at +5. A roster file `NAME.PC` is a saved
game's `.GAM` by another extension, its other files beside it (the name
made as Champions' roster's, `15fe:0580` and `064f`, identical to
`169c:050b` and `05da`: `cok_party_roster_name`). Its monsters (`46b2:19a2`):
`MON1CHA`'s record (216 bytes), its spells' block from `MON1WIZ`'s record
of the same id where there is one (14 of the 64), its effects (`SPC`) and
items (`ITM`); ADD NPC then joins it (`46b2:1d90`, its levels recomputed,
`69a8:050b`). Every one of `DKKAssets/SAVE`'s characters reads and writes
back byte for byte, but the far pointers the original writes as they are
in memory (`tests/test_party.c`), and its recompute gives each one's
derived fields back from nothing.

The import (`cok_character_import`, the start menu's Add Character to
Party, Champions; `46b2:10d7` with `DS:c468` 0): a Champions roster file
(`*.WHO` in the path of `DKK.CFG`'s fifth line), its 409 bytes read into a
zeroed block, moved by ten runs into the record zeroed (the descriptor's
`cok_rules_import`: Champions' `+0x00-0x1d` to `+0x00`, `+0x58` to `+0x1e`,
`+0xcf` to `+0x29`, `+0xda` to `+0x31`, `+0xf3` to `+0x3f`, `+0x11a` to
`+0x6b`, `+0x130` to `+0x6d`, `+0x135` to `+0x70`, `+0x142` to `+0x7c`,
`+0x188` to `+0xc7`), the pointers cleared; for a class but fighter, thief
and fighter/thief (2, 6, 0x0e) a spells' block with Champions' memorized
spells, known spells 1-107 and four classes' spells a day, 5 levels into
rows of 8; the age capped by race (1200, 1200, 200, 300, 300; a half-elf's
above 199 set to 70; 50); its items but those of types 42, 47, 58, 60, 63,
69 and 72 (the set at `46b2:10b7`) and its effects as they are; then
recomputed as a load is. Spell, item and effect ids are not translated:
Champions' ids stand for other spells in Death Knights, and Champions'
former levels (`+0x101`) land in Death Knights' levels before a drain
(`+0x4d`). The original's load also recomputes strength between the
stats and the levels (`638c:16d8` with 0, the effects engine's): the port
does not yet, which changes nothing a file holds unless an item or effect
gives strength by a rule that differs. Its stats add var `0x7f72` (the
party's movement bonus) to a party member's movement, which no Death
Knights script sets: 0 in the port's stats, which have no ECL variables.
Each of `SAVE/`'s Champions characters imported and written gives, but for
the far pointers, the files the original wrote for it (Add Character to
Party, Champions, then Save Current Game, in DOSBox-X: `tests/test_party.c`
holds their digests).

What it has not, or the port does not reach yet, is left out: a field of
the character record it has not (the fighter level, the level a human
changed class at, the levels shared out, an NPC's shares, the former
levels; the code that reads those asks the descriptor first: no former
classes, `cok_levels_former_classes`, the former levels and the level a
class was changed at read as 0, no sweeps, no shares) stops at its
accessor's assertion ("the game's records have no such field"), as does a table of the data segment it has not ("the game's
data segment has no such table"), a spell or effect it does not name
("the game has no such spell", "effect") and a variable it has not
(`cok_ecl_var`: "the game has no such variable"); the four opcodes not
carried out yet stop the run with `COK_ECL_UNPORTED` (see [ECL scripts](scripts.md#ecl-scripts)).
Champions' rules that read the former levels compute, with them 0, what
Death Knights' routines compute where those are the same (the backstab
`5340:27c1` and its damage `014f`, the scrolls `5dc5:08a5` and Use
`580d:1dd7`); who may use a class's spells (`5dc5:0078`) and the fighters'
classes (`638c:16d8`, `15e0`: paladins too) are the descriptor's; the
others differ beyond that: turning undead (`5340:119b`, paladins, levels
clamped, var `0x4cff`) is the fight section's own routine; the combat
menu's Turn (`3e05:0ccc`: clerics, and paladins above 2) is the commands'
routine's. The party list in its frame
is Champions' (`6346:07ba`; dkk `65cd:07a5` colours AC and hit points by
other ranges of its record, `+0xcc` and `+0xd6`), drawn with what the port
reads of the party.
`tests/test_death_knights.c` checks the descriptor against
`build/death-START_FULL.EXE` (its tables byte for byte, the level tables
following each other without a gap, each table's base in the code that
reads it, the names, the tile sets' bounds, the
wall sets' and `SPRIT4`'s files, startup's names, the version; the
frames' tables (each line's tiles a table `110f` reads, by the cell's
column or row), the moons' offsets in `110f:0000`, the frame's set's
transparent colour (`70eb:002f`), startup's `COMSPR` loop (`4f9a:07a6`)
and the icon slots' table it clears (`4f9a:0556`); the ECL
table, by following the compares of the skips `3c1e:1b48` and the dispatch
`3632:2a54` for each opcode and reading the operands its handler loads
first; its `0x7c00` variables' offsets, `DS:836`-`864`; the special
addresses `3c1e:0d85` compares and `0bc1`'s bound of 49000; the import's
moves in its code, the classes without a spells' block, the set of item
types dropped, the record's and block's sizes, the files' extensions;
and that each field Champions' import moves lies where the move puts it;
the encounter's section against its code: `COMBAT`'s branches in order,
`SETUP MONSTERS`' operand, the placement's ambush, its clears, distances,
facing and cell under a body, the setup's line and tiles, the river's
variable, leadership's tests, chances and words, the battle's routines,
the end of combat's effects, words and treasure menu, may-train's row and
table, who may use spells and the fighters' classes; the fight's section
against its code: its words, the clouds' routines (where the round's
end calls them, their words, Cloud Kill's levels, the rounds' compares,
the cover), the probe's tiles, the computer's turn's first target, its
limit and paladins, its spell's columns and levels, reach, morale and
flight, the attack's sides, the free attacks' effect, the quiet bit,
the lost spell's mark, the arrows, the missile's clamp, turning undead's
levels, clamps, variable, table and dice, and the saving throw's effect
0x39; the treasure section against its code: the item table's loader
and its call, `TREASURE ITEMS`' and `STOCK`'s tables and bounds, the
treasure menu's, Take's and the coins' words, taking an item's join, the
vault's items, line, deposit and the routines it calls, `DAMAGE`'s and
`ADD EP`'s constants and words;
the levels section against its code: Train's free training cleared, its
tables' bases, words and question, the routines it calls, the hit points'
fixed amounts and floor, Knight Change Order's words, menu, experience,
scores and fixed loss, the aging's ages and words, the memorize table's
labels, levels and columns, the lists' prompts, Scribe's question and
words, the camp's forget, Display's bound, texts and heading colour; the
items section against its code: View's and the items menu's words and
list, the readied column, Ready's thief level, the words where their
routines load them, the Yes/No's first, Sell's count and Id's steel, Heal's
class, effect and minutes, Cure's byte; camp's own selection)
and
`DKKAssets/` (each file and record it names, each picture and wall set in
the file its id names and no other, `COMSPR`'s icons), its view's wall
sets and tiles, its frames drawn (every screen's tiles by cell) and its
CGA backdrop; `tests/test_start.c` Begin Adventuring's frame for a game
loaded by mode and main's after the start menu, on a copy of Champions'
descriptor with those fields of Death Knights';
`tests/test_death_knights.py` the tools over `DKKAssets/` and `eclplay`'s
runs of its blocks, and its front end (the title to the game, Load and
Save of `DKKAssets/SAVE`'s games, Champions' party, the stops); its
descriptor's front end against the original too (`test_start` in
`tests/test_death_knights.c`: the start menu's items and words, the
title's pictures, waits and credits, a new game's and the
demonstration's blocks, the end of a game's wall entry, the saved games'
and vault's names and layout, the loader's one wall entry and kept last
mode, the roster's NPC flags and sizes); `tests/test_start.c` its saved
games, vault and start menu (`test_death_knights_saves`, `_menu`);
`tools/dosbox/checks/dkk_views.py`, `dkk_start.py`, `dkk_fight.py`,
`dkk_treasure.py`, `dkk_levels.py`, `dkk_items.py`, `dkk_shops.py`, `dkk_menus.py` and `dkk_trade.py` the original (see [Checks against the original](checks.md#checks-against-the-original));
`tests/test_death_knights.py` its first fight on Auto, by Alt-Q and by
`--combat auto`, 13 rounds as the original's; `tests/test_fight.c` its
fight on records made by hand (the cloud and pool tiles, a death that
finds its body, turning undead's levels and count, the nightmares' smoke,
the half damage of 0x5d, Alt-A, the computer's spell choice, the clouds:
laid, coughing and choking, Cloud Kill's deaths, aged, dispelled, a body
under one);
`tests/test_effect.c` its caster level and saving throw (and Champions'
moon); `tests/test_combat.c` its open
ground's builder on the first fight's seed against the map the original
builds, and a river's shape.

### The Dark Queen

`cok_rules_dark_queen` (`src/rules_dark_queen.c`, its addresses `dqk
SEG:OFF` in `build/DQK_FULL.EXE`, `make dqk-merged`, its data segment at
`DS` 0x422e) is DARK-QUEEN.md's step 1 and its step 2's screens and
saved games: `eclplay --game dark-queen` and `ecldump --game dark-queen`
read its libraries, run its scripts with their text, menus, input and
pictures, its 3D view, its title, main menu, camp and demonstration, load
its saved games and play them in 3D up to the first fight, as the
original draws them, and `krynn --game dark-queen` plays the same in a
window (`make dqk-checks`' `dqk_views.py`, `dqk_boot.py`, `dqk_menus.py`
and `dqk_party.py`: see [Checks against the original](checks.md)). Its
`--load` and `--play` take a saved game as the start menu's Load and Begin
Adventuring do (`cok_drawing`'s `load` and `play`, `dark_queen.c`'s
`load_saved` and `begin_adventuring`), and its `unplayable` says why parties
(`--party`, `--test-party`) stay refused. What is not ported is left
out of the descriptor (the data segment, spells, combat), so that code
reaching it stops at an assertion, and its opcodes that need them stop the
run, citing their handlers (`unported`). It holds:

- its files: HLIB libraries, not DAX archives (`archives.format`
  `COK_ARCHIVE_HLIB`, `src/hlib.c`: `"HLIB"`, u32 size, u16 count, u16
  flags, the type, count + 1 offsets; flag 0x100 an id map in record 0;
  a record starting `"HLIB"` a library nested in it; nothing compressed),
  each one file for every ECL file and named whole (`ECL.GLB`, `GEO.GLB`,
  `TITLE.TLB`; `cok_adventure_record` reads its record by id through the
  map), looked for in the assets and then in `DISK1`-`DISK3`
  (`archives.folders`, as the installed game keeps them: it reads
  `disk1\dqk.cfg`, `DS:608e`); `ecldump` reads a game's `ECL.GLB` by its
  id map;
- its drawing (`drawing`, `COK_DRAWING_DARK_QUEEN`): routines of its own
  (`src/dark_queen.c`, `cok_drawing` in `src/adventure.h`), which the
  adventure hands the screen to: startup, the frames, the view, the
  opcodes that draw or read keys, a special address of the host's
  (`COK_ECL_SPECIAL_HOST`), its stores, and the title. Its screen is a VGA
  picture (`picture.h`'s `vga`: a byte a pixel, shown in 256 colours,
  `cok_picture_create_vga`), on which the 16-colour routines draw nothing,
  and BMPs of it are its colours as DOSBox-X shows them (`image.h`'s
  `vga`). See The Dark Queen's screen below;
- its devices' file, `DQK.CFG` (`files.config_bytes`, `config_folder`:
  `disk1\dqk.cfg`, `DS:608e`, read by `6478:0000`, its 0x90 bytes to
  `DS:acd6`; `cok_config_parse_bytes`): u16 at 0 the display (0 VGA, 1
  EGA, 2 Tandy, else VGA: word 0 chooses the display, and nothing is
  refused (the original ends for an adapter it was not installed for,
  "Installed for EGA only!" or "...TANDY 16 color only!", `6478:00e2`; the
  port has every display), u16 at 2 the sound in INSTALL's order (the speaker,
  the Tandy, the AdLib, the Sound Blaster, the MT-32, the MT-32 and the
  Sound Blaster's effects, none: the port's speaker, Tandy, AdLib, AdLib,
  Roland, Roland, none), at 10 the save floppy's letter, at 12 Death
  Knights' save path (`DS:ace2`, `other_path`), at 78 the game's (unread).
  The game never writes it (`INSTALL.EXE` does) and has no setup: without
  it, or short, it prints "Error reading configuration file!" and ends,
  as `eclplay` and `krynn` do (looking for it in `--config`, the saves,
  then the assets' `DISK1`). `--display` takes `vga`, `ega` or `tandy` in
  place of it (`cga` is refused); `--sound` as the others'. The arguments it
  reads (`SB220 SI7 RB330`,
  `6478:0170`, the sound's ports; a monitor's name, `65fa:08d1`; Woof and
  Gem) have no port counterpart;
- its ECL: the opcodes of its handlers' table (`dqk 5f07:0d34`, loaded by
  `5f07:0013`), Champions' meanings but `CHECKPARTY` (now loading six
  operands and doing nothing, `5f07:0812`), `LOAD FILES` with a map and a
  wall set (`COK_ECL_LOAD_MAP`, `6c70:1dec`), `0x37` finding a member by
  name (`COK_ECL_FIND_NPC`, `6c70:31e8`) where Champions has `LOAD PIECES`,
  `0x3c` treasure from the item lists (`COK_ECL_STOCK_TREASURE`,
  `6c70:335e`), and Death Knights' `PRESS KEY`, `JOURNAL`, `YES NO`,
  `CLEAR EXIT`, `TREASURE ITEMS`, `NOTHING`, `MUSIC` and `ASK MENU` at
  their numbers; a failed `IF` skipping as many operands as the handler
  loads, and a list opcode's whole list (`6c70:1385`: `skip_list`); 44,780
  instructions in its 47 blocks (`ecldump --game dark-queen --summary
  DQKAssets/DISK3/ECL.GLB`), every IF agreeing. Its variables are the
  bytes of the 1 KB at far `DS:b20f`, `0x0001`-`0x0400`, the selected
  character's fields `0x0401`-`0x0800` (see Dark Queen's characters
  below), the block from `0x8000` in a buffer of 0x2ee3 bytes
  (`64b2:0131`), its record with no header (`cok_rules_ecl`'s layout:
  `area_first`, `game_*`, `scratch_*`, `code_size`, `block_header`,
  `name_address`); its special addresses inside the variables, each store
  kept in the variable too (`special_stores_kept`, `6c70:0728`, `0817`):
  0x11 the facing in steps, 0x23 the facing, 0x2d the square's byte, 0x32
  the wall ahead, 0x34 and 0x35 the square, 0x3d the square's backdrop
  (`8a8b:0807`), 0x10 0 (no member to have effect 5); `COMPARE AND`
  finding a pair of strings never equal (`5f07:05be` compares the slots'
  addresses: `compare_and_unequal_strings`); a block's start clearing
  0x2b and 0x2c (`start_stores`) and its locals 0x97-0xc8; `DELAY` 600 ms, with the wait's one draw
  of RandSeed (`5f07:0a26` -> `1df9:052a`, `058a`);
  `CALL` 1 the view again, 2 a step, 3 the picture's next frame
  (`5f07:0aba`); a new game's block 4 (`5f07:10cd`); ECL CLOCK (`5f07:0a35`:
  the count is the first operand, a byte, the unit the second, a word; `1396:044d` and its carry
  `1396:0368`: 100 years come off a full year, every member ages a year at +0x52
  and the aging is asked for (DS:bce7); `1396:00f8` turns the moons on a day, and
  their lamp is drawn by the port's `moon()` as `1396:000e` draws it outside mode
  3; the minutes of `1396:019f` run the effects, and an effect ending stops the run
  (`148f:017d`). A count of 255 loops for ever in the original, and a unit past
  6 writes its own locals, so both stop. Not modelled: 019f's camp case (mode 2,
  Encamp, `encamp`, whose Rest and Fix are ported, parts 45a and 47a; PROGRAM 9 runs it too), which runs only
  the members whose flags DS:a260 are set. The flags run to 0x4a bytes (`timed`, DS:a260 to
  a2a9): the memset (`1396:0d7d`) sets 0x35 of them, and the records from 53 on have none, so
  their timers do not run down (part 53d; block 35's battle of 56 records in the original: a295 to
  a2a9 stay 0 through its rounds). Checked on test blocks with saved game A's party (eclplay's
  `--character` for its six `.QCH` files): a year with the age, a day and a second
  day (`dqk_ecl_misc.py`, the clock block, 2026-11-02). DUMP (`5f07:0c9b`:
  `177e:1e31` unlinks the selection and frees its icon, the one before it or the
  second is selected, variable 0x20 counts out; a selection not in the party is
  kept, and none selects the first) and FIND SPECIAL (`5f07:0cc5`, the handler
  itself: `177e:1734` walks the selection's effects; with none selected the
  original reads through 0000:0004, and the port stops) are checked by
  `dqk_ecl_misc.py`'s party block (14 ids for each member; DUMP of the middle
  member and then the first; 2026-11-02). PROGRAM (`5f07:0baf`) does 0, the camp from
  the adventure (`5f07:0c15`: `7368:046f` with 0, the camp's menu as main's, its
  Remove of the last member setting DS:b7a7 where main makes a new game; then, on Begin
  Adventuring, the screen as it was (`177e:1ad1`, by the mode: 0 the full window, 3 the
  view again, 4 the adventure's screen, the view, the party's list and the status; all modes are drawn, `screen_as_it_was`) and the party's place on the overland
  (`7065:0011`) where picture 9 is not shown and variables 0x22 0 and 0x24 1, and the view
  again at the next CALL 1; DS:c2dc, cleared by a new game (`5f07:10d3`), is taken 0:
  nothing in the game sets it (only 5f07:10d3 clears it); with DS:b7a7 set the ECL run
  halts (`5f07:0fc4`), and the adventure's loop ends and frees the party (`5f07:1338-1370`,
  `177e:1e31`); a load asked (its Load, `7368:0758`: DS:acc4 by `5f07:0004`, DS:b7a7 by
  `7368:0761`) loads there (`604b:2e87`, the Load Saved Game below), then main takes the camp
  from main (`5ebd:0312-033a`); without one (a party lost, part 52b below, or emptied in the camp, part 51d), main makes a new
  game and takes the camp from main with no party (`5ebd:039b`, `64b2:04ec`), whose Begin asks the copy
  protection again; 1, the ending;
  2, the quit
  (`2093:002d`, as Exit ends a game); and 4-255 (`5f07:0c8c`: DS:b7f8, the view
  and status again at the next CALL 1, the port's view_changed), with the
  selection LOAD CHARACTER changed restored and Move mode kept, as the original's
  prelude does. At 3 the selected member loses a level (part 48a,
  `queen_level_drain`; the drain's words, pause and deaths as 35b and 45c); 9 is
  Encamp (below). The
  arithmetic (ADD, SUBTRACT,
  MULTIPLY, DIVIDE, AND, OR, SAVE, RANDOM), COMPARE with every IF (9 against 5, 0xffff
  against 1), GOTO, GOSUB (nested), RETURN (at depth 0 too), ON GOTO and ON GOSUB in
  range, at the count and out of range, the flags AND and OR leave, GETTABLE and SAVE
  TABLE agree with the original on test blocks, narrow and wide (`dqk_ecl.py`,
  2026-11-01); DIVIDE by zero does not run in the original at all: its INT 0 is
  unhandled and the game hangs (DOSBox-X's "Illegal Unhandled Interrupt Called 0"),
  where eclplay stops with "division by zero" at the same address, 832a; the input and menu opcodes
  agree on test blocks (`dqk_ecl_input.py`, 2026-11-02): INPUT NUMBER, INPUT
  STRING, COMPARE AND, VERTICAL MENU, HORIZONTAL MENU, ASK MENU and YES NO (their
  keys typed; LOAD CHARACTER not run, it needs a party on both sides). VERTICAL
  MENU's store takes the first item's type (`6c70:1e91` reads `DS:b216` in its
  item loop; the port took the last item's, fixed in 2026-11-02's part). The mouse
  branches of YES NO (`1bdb:0424`, 0452) and HORIZONTAL and ASK (`6c70:0e3f`) read
  `DS:c2f5`, which `1bdb:1206` sets when a menu's result is a code and not an item (a
  key below 0x20, an extended key, a view area's click; not a mouse hit on a control,
  nor a driver's flag as `queen.h` had it); the port tells codes apart by value; not run;
  its text, picture and wait opcodes (PRINT, PRINTCLEAR, PRINT RETURN, PRESS KEY,
  JOURNAL, DELAY, CLEAR BOX, CLEAR EXIT, PICTURE, and the view again after a small and
  after a big picture; `dqk_ecl_text.py`) agree with the original at every wait (the
  screen, but the party's list and the status line, and the variables) and after
  CLEAR EXIT (the status line too); the lamps under the view agree, drawn from the
  saved game's variables (2026-11-02). Fixed: JOURNAL's and ASK MENU's text are in
  colour 7 whatever variable 0x39 says (`6c70:32b2` and `6c70:200e` push 7; PRINT's
  3 is `6c70:1cd3`); the backdrop is chosen by the saved square's byte, DS:c9f4
  (`8a8b:0290` and `029d`), which a block's entry, a step and a saved game's load set
  and the view does not (`5e22:0000` recomputes nothing); the view is drawn in mode 4,
  or in mode 3 with variable 0x24 not 1 (`5e22:0032-0049`), and in no other mode.
  CALL 1 and CLEAR EXIT redraw through the shared `redraw_changed`, which recomputes
  the saved square as the original does (6c70:1685 writes DS:c9f4 from DS:c9f0-1 at
  1694, and CLEAR EXIT calls 1685; `dqk_ecl_flow.py`'s redraw block, 2026-11-02); the
  view itself (`5e22:0000`) recomputes nothing.
  FIND ITEM (`6c70:2f3b`), DESTROY ITEMS (`6c70:30ec`) and ROB (`6c70:28f8`) are carried out
  on Dark Queen's item record (the type at +0x28, readied at +0x32, the bonus at +0x30,
  the weight at +0x2c): DESTROY ITEMS' 0x80 takes the items with a bonus only, the stats
  are recomputed for the members that lost one (`31af`), and a readied item goes off by
  the readied branch of `86b8:1965` (`queen_item_unready`; a power, `86b8:16f7`, is taken
  off the selected member, part 50b); ROB's money is integers, each coin times the percent kept over 100 (`124f`),
  not Reals. TREASURE ITEMS' items (`6c70:218f`) are ported (part 21a, below); STOCK TREASURE
  (`6c70:335e`) is ported (part 40a, `queen_shop.c`; `1d99:1189` for STOCK).
  Checked by `dqk_ecl_items.py` (FIND and DESTROY, with ROLANDOF's base AC before and after;
  ROB's money, 200 with 39 taken coming to 122, not Reals' 121, and its three d100 draws
  and the RANDOM after them; on test blocks with saved game A's party; 2026-11-02). The cursed
  path (an item with +0x34 set: "It's Cursed!", still removed) has no DOSBox coverage, only
  the repo test.
  Not done: the overland's big picture is drawn without the picture flag (DS:ae27) that
  `5e22:0000` tests. PICTURE 0xff's sprite condition (DS:b419) and its clears (DS:c6f6,
  c6f7) are ported with the encounter (`5f07:0511-054b`; `test_monster.c`'s
  `test_dark_queen_picture_flags`); its drawing is the encounter flow's.
  The block, map and call opcodes agree with the original on test blocks
  (`dqk_ecl_flow.py`, 2026-11-02): CLEARMONSTERS, flow only (no monster is loaded: LOAD MONSTER came in step 4, so this flow does not compare `75cc:151b`'s monster variables); NOTHING
  with six operands (CHECKPARTY's, `5f07:0812`) and with none (`5f07:1449`); CALL 1, the
  view again, which recomputes the saved square byte (`6c70:1694`) where a store to 0x34
  or 0x35 does not; CALL 2, two steps (the square, the facing, the wall ahead); CALL 0,
  4 and a word 0x0101 do nothing. A CALL's value is its first operand's: a word is its
  own, but an immediate takes the high byte last set by an operand of type 1-3 at that
  index (`5f07:0ac8`), which at a block's start is 0x80 (the vectors' words), so the
  first `CALL imm(n)` does nothing, and after a word with high byte 3 `CALL imm(1)` is
  0x0301. CALL 3, the picture's next frame: PICTURE 14 (PICA's record 14, the coral base
  and its creature overlays, `63ae:000c`) and eight CALL 3s agree on the screen at a
  text's wait (a PRESS KEY would animate the frame in the original, and the block's EXIT
  redraws the view there); eclplay reports no frame, so the frame byte (DS:b20e) is
  compared through the picture, not as a value. LOAD FILES with wall sets 0 and 0xff
  agree on the screen; the wall set (DS:ca03, `6c70:1e57`, saved as the header's +9) is
  kept by LOAD FILES and checked by `test_adventure`'s `test_dark_queen_wall_set`; a
  different set frees the big picture and sets DS:ae43 to 0 (`6c70:1e41-1e4d`), which
  the port's `big_id` takes as 0. MUSIC (the variables; no sound compared). NEWECL 2
  from block 1 into a test block: two waits, the variables agree, and the run rests at
  0x8015 with opcode 0 once block 2's EXIT has run (vectors 1 and 2 run it; the variable
  0x16 reads 1 in block 2's body and 2 after). Still left out, no difference seen: the redraw at the
  end of LOAD FILES (`6c70:1e5a-1e88`: the adventure screen, the party, and `5e22:03f8`
  when the last mode is 3, the mode is not 3 and DS:beea is set); and NEWECL's entry in
  mode 3 with no LOAD FILES since the adventure was entered, where the port shows the
  view only with files loaded or from mode 4 to mode 4, and the original
  (`5f07:105e-107a`) shows it unless the last mode is 4 and the mode is not 4 (the mode-3 loop is part 52a's).
  The party opcodes (`dqk_ecl_party.py`, with the saved game A's six members on both
  sides): LOAD CHARACTER (0x0a past the end keeps the selection), WHO (`6c70:2fe0`: its
  prompt "who will attempt to disarm the trap?" is shown as "Who will try to disarm?",
  case-blind, `cok_rules_who_prompt`; its clear and its bottom bar (`cok_drawing`'s
  `pick_bar`: the prompt boxed, Select) are the Dark Queen's own; its keys are the
  shared pick's, with End and Home too (`menus.pick_end_home`, `76b8:3c12`)), ADD EP (`6c70:2719`, `gain_dark_queen`: the points times 100 divided among the
  class levels that are not 0, seven, unsigned; with none the software division leaves
  0xffffffff, a drop of one; then may-train by `cok_queen_may_train` (`177e:1fe5`); the
  words in colour 7 through the window routine; the party's list drawn again after a
  party's ADD EP, `6c70:2828`, and the cursor set to (1, 0x11) before a selected member
  that cannot act is passed over, `6c70:2755`; its pause is variable 0x12 as it is now
  (100 ms times, `1a62:0949` -> `1df9:052a`): as the game's wait it draws one random(1000)
  first (`cok_dark_queen_wait`, `pass`), then steps the colour cycles and waits by the delay hook)
  and FIND NPC (`6c70:31e8`: the first member whose name matches, case-blind, with bit 7
  of +0x9b, its position and 0x80 if it cannot act, else 0xff). ADD NPC (`6c70:307b`,
  part 52c) is the shared `add_npc` (`adventure.c`), which the Dark Queen's script uses as it is: NPC 140 (block 4)
  has no record: the original's `604b:257c` goes on with an unset stack buffer, and the port stops with "has no record 140". Found and fixed on the way: ADD EP's words went through the 16-colour wrap,
  which draws nothing on the VGA screen (`cok_drawing`'s `window_text` and `window_clear`
  now carry them).
- the combat ground (`queen_arena.c`, the arena hooks of `cok_drawing`, `dqk_fight.py`'s flow
  `ground`): the battlefield's 7 by 7 view of 24 by 24 tiles at 8, 8 (dqk 5837:06e6, the
  redraw), each cell the terrain table's tile (DS:6197, its fourth byte) as record tile + 1 of
  the set (5837:172c; a value of 0 or past 0x4c is drawn as 0x15, 172c:1784). The set is
  59c7:0e70's: DS:ca03 (the wall set, LOAD FILES' second operand) of DungCom1 where var 0x22 is
  not 0, else of WildCom1. combat.c's build calls `arena_tiles` in place of its 4-bit tiles,
  after 59c7:1dd7 -> 0e70, before the builders: the set's record 0 is its palette
  (204c:0007 -> 19a4:0b8c), whose colour cycles draw random(8) from the seed (261b:00b1), one
  for DUNGCOM 3 and 6 (`tests/test_queen_arena.c`). The clouds and the bodies (values 0x1b-0x1f
  and 0x46: 172c:17ac, 137a's lists DS:c2d6 and DS:c526, COMSPR's overlay) stop the drawing
  with their cite. The combatants' icons are drawn (part 11b: `cok_arena_icon` through the game's
  `arena_icon`, the blit of 204c:030f as `queen_arena.c`'s `cok_queen_arena_icon`: the table's
  entry, a facing above 3 mirrored (2796:000c, `cok_vga_mirror`), at 24 x + 8 and 24 y + 8 less the
  hotspot, clipped to the view), and so are the cursor's box (slot 0x1e, COMSPR 15, 5837:00f4) and a
  pose with effect 0xd5, which faces 2 (5837:09ab). The skull, the missiles and the text came in parts 11, 12, 16a and 17, never a picture left out. The redraw's frame (20b2:02fa: the panel cleared to 0x17 at
  cells 23-38 by 1-21, FRAME 1, 2, 3 and 5, FRAME 4 within rows 186-199, FRAME 6) is `combat_screen`
  in `dark_queen.c`, the screen's hook for COMBAT. The side panel (177e:085f, `combat_panel`, the
  `arena_panel` hook behind `cok_arena_panel`) is drawn at each turn's start: the name (177e:1697's
  colours), "Hitpoints" and the hit points (light cyan below the most), "AC" and the armour class,
  the readied weapon's name (177e:03fc, `queen_item_name`; 177e:0311 wraps it over rows 7-9, at
  once: no delay), and the status name, "(Helpless)" or "(Casting)" in light cyan, two rows below
  the weapon's text's last row (row 7 without one; 177e:0981 reads the cursor row 0311 left). Its status names are the
  pointers at DS:3bde (Okay ... Gone), not the other games' list at DS:1330.
  Arena.c's one cell draw (`terrain`) goes to the game's `arena_cell` (5837:04d4, 00f4, 172c)
  and its show does not blit the 4-bit buffer. `eclplay --ground FILE --ground-set dungcom4`
  draws a map file's ground and saves `--screen`.
- its fights' loads (`dqk_fight.py`, flows `setup`, `load`, `clear` and `six`): LOAD MONSTER
  only registers the monster (`6c70:29a3`: the flag DS:bd4e, the slot's id, count and icon,
  the next icon slot, below 0x0e), and COMBAT's monsters branch appends the records
  (`5f07:081b`, then `6c70:2d82` through `29fc` per slot, from slot 8 to DS:ad6b, the
  difficulty's hit points, the undead count DS:c2ed (`2ad6`, once per undead slot) and the
  icons), then `6c70:170e` appends ten GORGONs (MONCHA 0x14 by var 0x3a, status 9, the NPC
  bits 0x32, the icon in the next slot, which then is taken) that placement drops
  (`59c7:1d34`); the list's caps are 0x28 and 0x32. Port: `monster.c`'s `register_monster`,
  `append_slot` and `append_extra` (`rules_dark_queen.c`'s `combat.monsters_at_combat`).
  CLEARMONSTERS (`5f07:07fe`, which calls `75cc:151b` and `63ee:0002`) zeroes DS:c2ed, DS:c6f1
  and DS:bd4e, sets the next icon slot DS:ad6b to 8 and frees the treasure pool (DS:b1db's
  coins, the list at DS:b1e7): the shared clear (`monster.c`'s `clear_monsters`, as
  Champions'). The slot tables (DS:c7c4, c7ca, c7be) are not cleared, and nothing reads them
  above the next slot. The icon loads are ported (`204c:00df` loads one CPIC record into a slot
  and into slot + 0x26: `29fc:2b0b`, `170e:17d3`; dark_queen.c's `icon_load`, the table
  `queen_icon`), so each slot holds its monster's icons. The party's icons (`604b:05d7`: CBODY
  +0xc4 into +0xc5; an NPC's CPIC +0xbd) load in `loaded()` and the import, and Add Character loads
  CBODY for any joiner (`queen_added_icons`, 7368:0af4, 0ba7, no NPC test). The slot is the join's
  (`cok_party_add`, 604b:3491). Drop and the other removals free the member's slot (`177e:1e9d`:
  `queen_remove_icons`, 204c:004d). Creation's editor (66e5) and Alt Icon (7070:1ce2) call 05d7
  too: ported (`queen_pick_icon`, 51d). A record missing loads nothing and the original goes on (measured for a sprite).
  `icon_slots` is 15: LOAD MONSTER takes 8 to 13 (it stops at 0x0e, `29ac`), and 170e's
  extras take 14. COMBAT starts the battle (`5045:059d`, below) and with no monsters, the
  branches of `5f07:081b` in their order: the vault (var 0x31, `771f:09a0`) is ported (part 43a); the
  temple (var 0x14, `7825:0af6`) runs its menu, "Heal View Repair Exit" (`dark_queen.c`'s
  `cok_dark_queen_temple`): View (`86b8:0b0c`, the sheet, then the screen as it was) and Exit
  leave (Exit draws the party's list, `5e22:023b`), Up and Down pick a member; Heal (`7825:0615`,
  its list of eleven cures, `085f`'s table: Cure Blindness `0045`, Cure Disease `00b8`, Cure Light,
  Serious and Critical Wounds and Heal `0193`, Neutralize Poison `0394`, Raise Dead `02c0`, Remove
  Curse `0479`, Stone to Flesh `0524`, Restoration `059e`) runs, each cure in `queen_temple.c`
  (part 51b): the question "cast cure anyway? " after its text where a member is not blind, not
  poisoned, not dead, not cursed or has no lost levels (No or Yes changes nothing, except a Yes that
  dispatches the spell), Stone to Flesh (a stoned member with a readied item of type 0x8c, `+0x37`,
  is told "spell dosn't work!"; else status 0, active, 1 hit point; no money), and the wounds and Heal
  by `148f` (the roll, then the most less the hit points and the roll, or 0 past the most); Repair
  (`7825:08fa`, `queen_temple_repair`: each member's cures, Resurrection for a dead half-elf or
  better, Stone to Flesh's status, Restoration while a level is drained, the abilities, the hit
  points to the most) runs too; no money in either; the mode after it is 3
  only on the overland (var 0x22 0 and 0x24 1, `5f07:0917`), else 4, the variable 0x14 cleared
  after the call (`5f07:0861-0871`); the treasure with no monsters (`75cc:135c`): the lost weapons'
  walk `1297` (part 51a: each weapon lost in combat goes last to its owner, unreadied, through
  `queen_take_item`; an owner over his load keeps no weapon, "OverLoaded"; an owner no longer in the
  party is undefined, cited; empty with no battle), var 0x2e cleared, the
  flags `= <> < >` cleared (`2093:0015` with DS:b2f5 and 4; `<=` and `>=` kept), DS:c7df cleared
  (`1380`), then 0593, the party's after combat (unless the demonstration runs: then `1390` and 11b0 only,
  part 51f): b7a7, c7de, af3f and b1da set from the records, and the 18 effects that end with the battle
  (DS:631e) removed from each (a record holding one stops, cited `148f:017d`, part 27); when a member
  stands, 01fb (the experience: the pool's steel x2, gems x250 and jewelry x2200, and the magic items'
  bonuses x400, a magic item's bonus a signed word, over var 0x20 less those out, DS:b1da, which 01fb
  decrements where var 0x20 is no more; the division is Borland's LDIV@ (`10d7:2a72`, signed, with no
  test for 0: a divisor of 0 gives 0xffffffff, or 1 for a negative dividend, and no error); the
  monsters past the party add their coins and experience, and their items go to the pool first, in
  their list order, unreadied, at `02cb` (part 21c; `000b`, a merge of counted items, stops the run
  cited: no shipped monster has two of a kind; part 19b) and 0427 (the award by class, as Champions'; half and a third
  divide by LDIV@ too) run; then its rest from `75cc:0736`: with no load asked (b7a7 clear) each record
  until one past the party walks its status (3 revived, 4 revived with hit points or var 0x1d, else
  kept; 5 revived with var 0x1d, else 4), a fled party's members not status 3 are removed (`177e:1e31`:
  icons, the count one less); with the load asked (b7a7 set) every record until one past the party is
  removed and var 0x20 is 0 (`818-86e`). Then 135c sets the mode 6 (`1390`) and calls 11b0: each enemy (a
  record past the party, or hostile word 1) sets DS:c7df, counts in var 0x15 when inactive, and is removed
  (`177e:1e31`, the count one less only for a record in the party); the other records lose their combat
  blocks; the selection ends on the first record. Then 135c (part 19d) sets flag 1 and runs `177e:0be2`
  over the records; a lost party (b7a7) prints its three words (slow while DS:ae65 is set: each character's
  delay draws `random(1000)`, `1a62:0311`; DS:ae65 is the text's state: set at the start and a new game,
  set around each PRINT, PRINTCLEAR and JOURNAL and cleared after it (`6c70:1d02-1d84`, `32fc-3323`),
  cleared by the battle's setup (`59c7:1de2`), set by 135c (`14eb`), and every text window reads it, so
  the lines after a PRINT draw none) and waits at the continue prompt (`1460`, `1bdb:0511`, answered by
  Return or the button); then COMBAT's return (`5f07:0987`) and the adventure's menu, which waits once more with the
  list empty (`5f07:11f3`, part 52b, below); else fled frees the pool's items, otherwise flag 0 is set
  and flag 1 cleared (`1427`); the results (`091f`: "the party has fled." / "you have lost the fight." /
  "The party has won." with monsters, the share's "each character receives N experience points.", the
  treasure line and the bar's "Press button or enter to continue", whose wait ends on Return) run; with
  money or items the treasure menu runs (`75cc:0e93`: View, the sheet and the screen again; Exit's claim
  question, Yes or No; Escape is Exit; Up and Down pick a member (`5e22:067c`), End and Home do nothing (`75cc:103e`);
  Take (`75cc:0d01`: the coins' list, the amount, the "Take:" bar with items), Pool (`74b9:00f6`) and Share
  (`74b9:01ee`, the 32-bit overload test `74b9:0000`, n = 0 gives 0xffff each) are ported; Take's items
  (`75cc:0bbe`, part 21b: the pool's items as a list, Take and Exit; Take gives the row to the selected
  member (`771f:0295`: "Too many Bundles!" for a scroll bundle with the party's bundles, "OverLoaded" by
  the weight or the sixteenth item that does not join (`86b8:2fbf`, which joins with the stack flag),
  else a copy last in the member's items, joined with its kind (`86b8:1fda`, the count and +0x33) and
  the stats recomputed; a member with no items taking a counted item joins nothing (part 40a: the
  unset node at `771f:03b4` matches no item, so the item is only counted); the vault's
  Take's items, `63ee:00db`, are ported, part 43a) and Detect's cast (`849a:145b`, part 51d) is ported); the pool is emptied (`63ee:0002`),
  vars 0x01, 0x2f, 0x1c, 0x1e, 0x1d and 0x1f cleared, the monsters cleared (`75cc:151b`, monster.c's
  clear), and COMBAT's ending runs. TREASURE ITEMS (`6c70:2127`) adds its three header words to the pool's coins (steel, gems,
  jewelry), and then (`6c70:218f`, part 21a) each list id's item goes first in the pool: an id whose
  table entry starts 0xff (id 0 too) adds none, and 0xff is the random scroll (`6c70:1a83`,
  `cok_dark_queen_random_scroll`: three mage spells, the scroll's White or Red Mage word from r = 1
  or 2, drawn from RandSeed with 1a4e's test on DS:253e). A pool item is put by `pool_put`, the game's
  insert (`cok_adventure_pool_insert`), which keeps +0x2a-+0x2d (Dark Queen's words 2-3 and its weight: its item has no link, `link` 0; Champions' and Death Knights' clear it). The use-up of a thrown weapon in combat goes the same way (`52db:1b56`).
  Take's items (`75cc:0bbe`) are ported (part 21b). `dqk_treasure.py` checks the state at
  the treasure's stops: flows `won`, `fled` and `lost` (saved game A's pool is empty, so `won` awards nothing),
  and `pool`, `bonus`, `zero` and `negative` (the pool's coins, a divisor of 0 and a negative share),
  and `rest`, `gentle`, `fledmix` and `lost9` (the rest's statuses with and without var 0x1d, a fled
  party's removals, the lost party's var 0x20 at 0), and `enemy` (11b0's removal of a hostile member);
  the repo tests cover the magic items, the records past the party and the missile stop. The
  temple's View,
  Heal's list and its question agree with the original in `dqk_shops.py` (the wounded member's
  hit points in the colour the original draws: byte 0x00 on the window's grey; Stone to Flesh on a
  stoned member, by keys); the other cures are checked to stop at their routines.
  Its open squares (`6c70:01c3`, lowering var 0x37 to its result in
  `5f07:088f`-`08ba`, between the overlay's loads and the text) run now, as the encounter's
  (below). Both need LOAD FILES
  first, as the shipped block 4 runs it before its dragons (8066). Without it, in the
  original, APPROACH waits in its disk prompt and COMBAT in "LBIBase: Invalid Library File";
  with it the battle's first turn is reached (`5045:078b`), with the seed's 11 draws, and
  the fight checks run with the sound off (DQK.CFG's sound word 6, read by `1fd3:000b`).
  The load flow's party list at the first turn (`5045:078b`, after the placement): 19 records, the monsters'
  bytes equal (pointers masked, whole), and the party's too from the save (`--load`; with `--character`
  four members' import differed: known spells, saving throws, thief skills, not traced). The icons
  load unrecoloured into the table `queen_icon` (part 11a; `dqk_fight.py`'s flow `slots`); the
  combatants are drawn over the view (part 11b; `dqk_fight.py`'s flow `icons`).
  The sound's own draws are not traced: the fight's are the same with the sound off in every
  run, and the sound's effect on them is step 5's question (see [checks](checks.md)).
- the overland (step 4, part 52a; `dark_queen.c`'s `overland_commands`, `any_commands`, `view`, `marker`; `dqk_road.py`'s flows `walk`, `ev`, `mouse`, `treas`, `event`). In mode 3 with variable 0x24 1 the adventure's command is `6fea:0605`: variable 3 0, then the bar's Encamp and the nine areas over the picture with the mouse on (`bar_menu_areas`): the pad keys 0x81-0x88 (the facing, code & 7, into the direction, the party's cell read again at each turn), Encamp (4), the centre (0x20) and Escape or Alt keys wait on. Mode 4 keeps `commands`, and any other mode returns at once (variable 3 0, the text window cleared where shown). The areas are (x, y the party's cell times 8): west, north, east and south the four sides beside the cell, the four corners, and the centre (x+4 to x+16, y+4 to y+16); left and top belong to an area, right and bottom do not. The picture (`5e22:0000`) is drawn where DS:ae27 (`game->redraw`) is set: PICTURE 255 and Encamp's end set it, `177e:1ad1` (the screen as it was) sets it, and Look (`5f07:1243`) sets it before its view; a step on the overland does not, so only the mark moves (`7065:0011`). After a fight on the overland the screen is redrawn as it was and the party's mark is made where no load is asked (`5f07:0917-0987`, `7065:0011`). PROGRAM 9 is Encamp, then the script ends (`5f07:01ae`). Variable 0x24 0 in mode 3 (`6fea:0613`) is cited, not ported: no shipped script gets there.
- its adventure's camp (step 4, part 44; `dark_queen.c`'s `encamp`, `encamp_menu`,
  `program_encamp`; `dqk_camp.py`'s flow `encamp`): Encamp (the commands' key 4, `5f07:122c`,
  which calls `5f07:0b3b`) and PROGRAM 9 (`5f07:0c6d`, the ECL position kept across it). The camp
  vector (vectors[2], DS:b298) runs first, then the camp's menu (`7070:2d3c`): "View Magic Rest
  Alt Fix Load Save Exit" in mode 2, its screen the adventure's, the camping picture (0x80) at
  cell 3, 3, the party's list and the status (`177e:1ad1` in mode 2). The camp's start and end
  forget the scrolls' marks (`7070:0218`, `02f2`: an item of type 0x27 or 0x28 loses bit 7 of
  its spells at 0x36-0x38; a scroll's contents are none in the port). The menu takes the arrow
  and Alt keys as a filtered pick (`1bdb:1a1b`'s filter): Escape is Exit, any other filtered key
  stops at `5e22:067c` (a member picked by a key). Each item by its index: View, the sheet
  (`86b8:0b0c`, then the screen as it was: `86b8:0d97`); Save (`604b:3395`, then "Exit to DOS? "
  (`4776`), Yes quitting); Load asks "Game not saved. Load anyway? " where a member is selected
  and the game is not saved (`7070:2f07`): DS:acc4 (`5f07:0004`) and DS:b7a7 (`7070:2f2b`)
  are set and the run ends, the adventure's loop loads the game (`5f07:1338-137a`, the Load
  Saved Game below), then main takes the camp from main (`5ebd:0312-033a`). Exit puts the mode back, redraws the status and rows 18-22 and the
  bar, and the view is drawn (`5e22:0000`); then the party's mark is drawn where variable 0x22 is
  0 or 0x24 is 1 (`5f07:0b8f`, `7065:0011`), and the game is no longer saved (`5f07:0ba6`,
  DS:ae5b, read by Load's question and the start menu's camp). Rest and Fix are off where
  variable 0x2b is 1 and 0x2c 0x64 or more (`2dfd-2e09`). Rest (`7070:0aac`) is ported (part 45a,
  `queen_camp.c`: the rest menu `1396:06dc`, the rest `0d7d` and its minutes `7070:0001`, the day's
  healing `07f6`, the time carried and subtracted `041c`, `04de`; an interrupted rest runs vector
  4 (DS:af41, `5f07:0b5a`), then vector 5 (DS:af43) while a load was asked). Learning (part 45b, `queen_camp.c`):
  `1396:0c2c` and `0cda` (each member's learning timer and its study hours, counted by tick and by hour),
  `089b` (the first marked memorised spell: "has memorized"), `0995` (the first marked scroll's spell:
  "has scribed", its known bit set and the spell used up, `7fd8:442e`, by `queen_scroll_use_up`), and `0f69`
  (the special spells' levels); a bundle with contents stops at `1396:09e2`, an empty one is passed over. Fix's
  rests learn nothing (`queen_rest`'s learn flag, DS:b7fb, part 47a). Checked by `dqk_rest.py`'s flow `study`
  (2026-12-23). The camp's effects are part 45c's, ported. Magic (`7070:1671`, part 46a, `queen_magic.c`) is ported for its bar, Memorize, Rest, Scribe (`0e63`, part 46b: "Choose Spell:" on the
  scrolls with `849a:0a4a`, `08cb` and `03e6`, Keep or Exit at "scribe these spells? ", the marks forgotten at `7070:0218`) and Display
  (`12b6`: each member's effects by name, in the full window); a bundle with contents is a stop that no play reaches (`849a:0a4a`, `7070:0e63`, `0218`). Cast
  (`7070:0688`, part 46c, `queen_cast_menu` in `queen_cast.c`) is ported, with the camp's cast (`849a:145b` outside a battle, `135e`); Fix (`7070:2ad0`), part 47a, is ported (`queen_camp_fix`, below);
  PROGRAM 9 on the overland ends the script there (`5f07:01ae`, part 52a). Alt (`7070:1ce2`, "Order Drop Speed Icon Level Exit" in the bar, by its letters or
  index; Escape is Exit; Drop only with more than one member, variable 0x20): Order (`19a3`)
  Select or Place toggles the moving state ("has been selected" over the member, `177e:156e`),
  Down or End (`179b`, `18b6`: `cok_party_move`, the order wrapping) and Up or Home move it while
  moving, the list drawn after each, and Escape leaves; Down, End, Home and Up not moving stop at
  `5e22:067c` (the list's selection). Speed (`1bab`): "Game Speed (0=fastest 9=slowest) = N" on
  row 18, the bar's Faster (Down, above 0), Slower (Up, below 9) and Exit, the speed kept in
  variable 0x12 (the menu and the text's delay read it) and the game's speed. Level (`1b15`): "Novice Squire Veteran
  Adept Champion" sets variable 0x27 to 1-5, Escape keeps it. Drop (`7368:0ee9`): "Drop <name>
  forever? " and "Are you sure? " by Yes or No, No is "<name> breathes a sigh of relief.", else
  "<name> bids you farewell." (active, +0x18b) or "You dump <name> out back.", then the member
  removed (`177e:1e31`, as Remove Character does). Its removal also calls `177e:1c87`, which only
  gives the member's blocks back to their pools (memory; the port's `cok_party_remove` frees them):
  the saved game after a removal holds the original's heap past the item table (the save pads
  from `DS:c6de`, `604b:3352-3366`; the port writes 0 there), which `dqk_camp.py` masks.
  Icon (`2d99:13ff`, the combat icon editor) is ported for a member (part 51d, `queen_pick_icon`); an NPC has none. Escape and
  the rest of the bar's filtered keys do what the original's do: the others nothing, Down, End, Home
  and Up pick a member (`5e22:067c`). The camp's entry zeroes the rest time (DS:b1cc, 14 bytes) and
  DS:bce1 (`2d4e-2d5c`). The port has them as `game->rest` (DS:b1cc: minutes, tens, hours, days),
  `game->heal_ticks` (DS:bce1), `game->rest_ticks` (DS:c2e8, zeroed by the start,
  a new game and a Dkk import only: not by the camp's entry nor a Tdqk load),
  `game->learn_ticks` (DS:c5da) and `game->resting` (DS:af40).
  Checked by `dqk_camp.py` (2026-11-02): the menu, View's sheet and the menu again, the adventure
  after Exit, with the variables 0x0001-0x0400 at each; Save C with No: the saved game byte for
  byte with the far pointers masked and the slots and effects' pointer by nil-ness (the original
  writes its heap's addresses there, as `dqk_create.py` masks them); Load's question after Save
  and Exit. The camping picture animates while the camp's menu waits (DS:c2ef above 0), so it is
  masked on the screens that show it. Alt (`dqk_camp.py`'s flow `alt`, 2026-11-03): after Load's
  question's No, Speed (Slower, Exit), Level (Champion), Order (Select, then Down, Place,
  Exit), Drop (Yes, Yes) and Exit: each step's screen and the variables agree, and so does the
  saved game D after the Drop (the pad past the item table masked, as above).
  Rest (part 45a; `dqk_rest.py`, 2026-12-23): the rest menu's Add and Days, a five-minute rest, a
  day's rest with the healing and the interruption's rolls, an interrupted rest's text and vectors,
  and "Stop Resting?" answered No and then Yes agree with the original at each step: the screen, the
  variables (the clock and the moons not compared where a key lands in a rest), the RandSeed, the
  mode, the records and the effect chains. The original draws a few more at Encamp and in the
  interrupted rest, a different number each run: its memory cache's purges (`27fa:0f14`, above), which
  the port does not model and the check freezes. The camping picture stands still in the rest's menu and
  in "Stop Resting?" (`1bdb:1e29`'s last argument 0, and DS:ae64 0). 24 hours added in the menu turn the
  moons (`1396:0368` carries the rest's time and the clock alike).
  Magic (part 46a; `dqk_magic.py`, 2026-12-23): the bar "Cast Memorize Scribe Display Rest Exit" with
  TIMASALIN selected by a Down; Memorize's list (`849a:2080` in mode 2: the grimoire's known spells, the
  special one out once marked, the row kept after a choice), the table (`073b`, `0328`: the classes' and
  the special's values, the mage's bonus), three marks sorted (`0b64`: Bless twice, then Detect Magic,
  by id), "spells OK? " with Keep, a second Bless ignored at a used-up level, Exit at "spells
  OK? " dropping the marks (`01d4`), "cannot memorize any spells" (no spells), and "is in
  no condition to memorize spells" (inactive). All agree with the original at each step: the screen, the
  variables, the RandSeed, the records and the effect chains. The scroll bar's mouse (`21e9:0a0f`) is
  part 53e's (see `VERTICAL MENU`).
  Part 46b (`dqk-46b-scribe`): Scribe (`7070:0e63`, with the scroll lists `849a:0a4a`, `08cb`, `03e6`, and the
  marks forgotten at `7070:0218`) and Display (`7070:12b6`, each member's effects by name in the full window).
  Only orders 1 and 2 (+0x19d) have rows, by the scroll's bits 0x20 and 0x10 (+0x33). An effect with an empty name
  (20, 3e, 4b, 7e) is a blank row in Display. `dqk_magic.py`'s `scribe` (every answer, the marks cleared and kept, and a
  rest that learns from two scrolls, the first used up) and `display` (every name, the blank ones, a list longer than
  the window). Both agree with the original at each step. Not ported: `1bdb:0047` (the controls'
  array fill; Display's screens agree without it), and a bundle with contents is a stop that no play reaches, not a list.
  Part 45c (`dqk-45c-tails`): the stops outside a battle in the effects and the damage, in camp. The damage (`148f:2214`, `queen_cast_damage_typed`) says "takes N points of damage" with its wait (`cok_arena_flash`), deals the damage with the mode, and in camp leaves out the panel, the battle's lost spell, the battle-only removal, the event 0x0d and the kill: "Goes Down" (and " and is Dying" for status 5, "is killed" for 6 to 8) is said with no wait, then the speed's wait alone. A heal's "is fully/partially healed" (`177e:187a`, `queen_healed`) and the poison's and wasting's point (`ticking_damage`, `78e4:023d`, `0920`) draw the member's row of the party's list again, outside a battle (`5e22:0065`, `queen_party_row`). The original does not clear the row first, so hit points that lose a digit leave the old first digit standing until the whole list is drawn (`5e22:023b`): 10 to 9 shows "19", 100 to 99 "199" (measured, and kept). The drain's "is weakened" (`78e4:08ba`) is said in the camp's shape with its wait. The rot's death (`78e4:37aa`, "Dies rots away") is `cok_combat_kill` as in a battle (`148f:00d4`: two draws in camp, measured). `pass_time`'s 0xc4 draws the row after the burn outside the modes 5, 3, 0 and 10 (`1396:019f`), the selected member's name in its state's colour too (measured). A list key (`5e22:067c`) draws its two members' rows the same way. The same holds in 3D (a step's minute: measured). The green fire's burn (`78e4:445c`) runs in camp for 10 minutes; the original skips it while DS:b7fb is set (Fix's rests, part 47). Tests: `test_queen_fight.c` (`test_tails_damage_camp`, the poison, the drain, the mending, the rot, the green fire in camp) and `test_dark_queen.c` (`test_tails_timers_camp`: 0x3e, 0x2b, 0x2c, 0x0f, 0xc4 through `queen_pass_time` in mode 2, and the timers' flags; `test_tails_party_row`). The flows `timers`, `timers2`, `deaths` and `deaths2` (`dqk_rest.py`, checks.md) agree with the original.
- its encounter (step 4, part 6; `dqk_fight.py`'s flow `encounter`; `monster.c` and
  `dark_queen.c`'s `encounter`, the drawing hook `cok_drawing.encounter`). SETUP MONSTERS
  (`6c70:2db1`) takes four operands: the sprite (op 1, a SPRIT.TLB record, 82 in block 7:
  stored at DS:bee8, the low byte of effect 0's far pointer, `6c70:2dc3`; the port keeps it
  in `game->sprite_id` and leaves effect 0 as COK_FX_NOTHING: which handler id 0 calls once
  the stores have run is the effects part's question, not this one's), the distance wanted
  (op 2, var 0x38), the close-up's id (op 3, DS:b1ca) and the ambush (op 4, DS:c2e7). Then
  `6c70:01c3`, the open squares ahead (at most 2, the wall test `1d99:10f3` per step): var 0x37
  becomes the lower of the squares and var 0x38; with var 0x22 0 the squares are 2 and var
  0x38 is set to 2 (`01d9`-`01e4`); a wanted 16 (`2e1c`) makes both 2. Then `6c70:0255`, the
  sprite: with no close-up shown (DS:c6f6 byte 1) and sprite not 0xff, the overhead map off
  and, in a 3D area, the sprite's record loaded (`sprite_loaded`, DS:c6f6 byte 0; `sprite_shown`,
  DS:b419) or else the view redrawn (`5e22:0000`, DS:ae27); in mode 4 the sprite's group
  distance + 1 drawn over the view (`53ae:02e5`). The close-up (`picture_shown`, DS:ae64;
  `closeup_shown`) comes at distance 0, or where the sprite is 0xff, in mode 4 (`53ae:0078`,
  mode 0, and `53ae:000c`). The sprite is SPRIT.TLB's HLIB record of the id: record 0 its
  palette (0xb0-0xff), records 1-3 its frames (`dark_queen.c`'s `encounter`). SPRIT.TLB's ids are
  1-31 and 192-195, and block 23 names 43 (the chest, a3de) and 23 (the golems' door, a689). It
  never looks them up: the SETUP just before (`255 1 43 1` at a34b, `255 2 23 0` at a617) shows
  its close-up in mode 4, and `0266` and `02f8` then skip both parts (measured in the original at
  both squares, part 53d; `test_missing_sprites`). An id looked up and not found (a block run from
  a34b outside mode 4) stops the port ("SPRIT.TLB has no library 43"). The original's own text
  there is "Disk read error" (`217e:0005`, called at `217e:0371`), then the prompt for the disk
  (`217e:03f2`) again and again: C goes on without the sprite, Q quits to DOS. Not ported: no
  shipped block gets there. APPROACH
  (`6c70:2e4f`) steps var 0x37 one nearer unless it is 0 and draws the sprite there; its
  `incw DS:b7f9` is the ECL's read position (the VM moves past the opcode itself). 19a4:061a
  stores its argument at DS:1cb6, the pointer's hide and show: the front end's cursor, not
  modelled. Checked by `dqk_fight.py`'s flow `encounter` (2026-11-02): at each PRESS KEY (SETUP's
  `setup`, the APPROACHes' `near` and `nearer`, then `wall` and `raised`) the 1 KB of variables
  and the screen in RGB agree. var 0x37 is 2, 1, 0 at the approaches; at `wall`, a second SETUP
  with the wanted 3, it is the open squares (0: saved game A's square, (7, 13) facing north, is a
  wall at once); ADD makes it 9 at `raised`, and COMBAT
  lowers it to the open squares before the battle (`5f07:088f-08ba`, checked at the battle's
  call). The close-up at distance 0 is PICA 21, one frame (`dqk_fight.py`'s ENC_CLOSEUP), and
  agrees with the original's screen. PICTURE 14 is not used: it is animated (`63ae:0269`-`0287`,
  the loop from frame 5, stepped during PRESS KEY), so a settled screen shows a later frame than
  eclplay's first; that difference is the animation, not the close-up's drawing. PICTURE 0xff
  and the second SETUP draw the second sprite as the original does. The battle's start is the
  load flow's. Not checked against the original: 1 or 2 open squares (the count is the same
  routine; the repo test has a synthetic flat map for them).
- its battlefield (step 4, part 7; `dqk_fight.py`'s flow `field`; `combat.c`'s `build`,
  `cok_combat_dungeon` and `cok_combat_setup`, with the descriptor's `dungeon_*`, `door_corner_*`,
  `wilderness_unported`, `placement`, `menu_unported`, `computer_unported`, `spell_unported`, `pending_unported`, `round_clouds_unported`, `square_unported`, `ends_in_round` and `sides_ambush_0x20` fields). The battle (`5045:059d`) starts with its
  setup (`59c7:1dd7`, mode 5, the setup's clears), then the tiles and 3D map (`59c7:0e70`, part 4's
  set), then the dungeon builder (`59c7:06a7`) for a battle in 3D (var 0x22 set). The builder fills
  the 50 by 25 map with floor (0x16, every cell built), then for each of its 13 by 5 squares the
  four edges (`59c7:00ef`, `side_kind` on the map's own size, `59c7:0072`), the west edge
  (`014e`), the north edge (`01fb`), the north-west corner (`0285`: no door as a corner) and the
  north-east (`049e`: a door's corner, tile 7 where the east is open). Dark Queen's loop draws no
  tables and chairs (`dungeon_no_tables`: no dice, so RandSeed is the seed the battle began
  with). Checked by `dqk_fight.py`'s flow `field`: at the first turn (`5045:078b`, trapped, after the arena's redraw `59c7:1e99` and the placement `59c7:1864`), the
  original's 50 by 25 cells, the header (+6, +7, +8) and RandSeed agree with eclplay's (`--field`)
  for the fixture's square and for the west edge (0, 3, 2), (12, 12) and (4, 14). The original's
  RandSeed also advances by its memory cache's purges: 27fa:05f8 calls 27fa:0f14 while the free
  memory is short, and 0f14 adds one to DS:d9ba (argument 0) or DS:da8c and draws random(3) from
  the seed (`2102:0234` at `0f2c`) to pick the block to evict. The count varies from run to run
  with the heap's state (0 to 11 at the placement here), and the port does not model the heap. The
  checks freeze that draw in the box only (`dqk_fight_lib.freeze_purges`: AX = 0, so the victim is
  always DS:d6ba's order), so the original's RandSeed at the placement is the seed the battle began
  with, as eclplay's is; the purge counters are still read and recorded (`PURGE_COUNTERS`). The
  memory settings do not stop the purges (docs/checks.md).
  The battle's leadership (`52db:4dd2`, before `1dd7`, no announcement: the descriptor's
  `leadership_*` fields) is ported; Dark Queen's var 0x36 is FLED (`1dd7` clears it, `52db:2aef`
  sets it); and its setup has no prelude (`no_setup_prelude`: `5045:059d` and `1dd7` free no
  picture, clear no row, wait and print nothing, so "A battle begins..." is printed once, by COMBAT).
  The combat records (`59c7:0f7b`) are ported (`cok_combat_records`, the descriptor's `combat_block`):
  each record's 0x18-byte combat block at +0x40 is made with spell (+0x00, 0 here: 177e:09ef shows
  "(Casting)" above 0), facing (+0x0a: the quadrant's direction,
  +4 for a hostile one, 2 with effect 0xd5; read by 5045:10b4 and 52db:0b8c), not_party (+0x14: past var 0x20), in_battle (+0x17, 1 for
  every record; its readers not found yet), the morale's NPC flag (var 0x20 + 0x80), and effect 0x95
  for a record that is not hostile while var 0x3c is set (`148f:19c2`; the fixture's var 0x3c is 0, so
  no record gets it there). The other block bytes are unnamed and 0. The view's origin (DS:bedb +2, +4)
  is written after the placement and compared at the stop. The open ground (`59c7:0e3b`: the floor 0x45,
  the river (`0860`, var 0x33), trees (`09e7`) and scatter (`0b79`, its cell `0ce3` with a 0x2c band one
  roll wider and no 0x2c + d5) as Death Knights' builder does; the flags are `DS:5d7b` at var 0x1a2, the
  Abyss's encounter state (only blocks 64 and 66 store it: 0, 1, 2, 4), 32 entries) is ported
  (`COK_WILDERNESS_DARK_QUEEN`; `dqk_fight`'s flow `wild`). The placement's helpers (`1117` the
  both-out test, `113a` the cell try, `128e` the find, `16b3` the layout) are combat.c's shared
  ones, checked against the original: the layout's distance is the descriptor's `ambush_distance`
  (1, as Death Knights'); a record laid out again is placed on its own side (`layout_sets_side`
  off: 16b3's loop is a local), where Death Knights' 18c2 leaves it the enemy's (on). The
  The placement (`59c7:1864`, `cok_combat_place_dark_queen`: the jump table at `1abf` for the ambush's 0x20 with hostile records, a layout per record for the ambush directions, the search `128e` for the rest) is ported. A placed member who is not active, but for status 8 (`1c0d`, part 52d), gets a body entry with the cell under it (`5837:137a`), and the map's cell becomes 0x1e for a stone (status 7), else 0x1f; each setup clears the table (`1e29`), so a member who was a body in an earlier battle can fall again (`test_fallen_again`); a not-party record that finds no place (`1d57`, `177e:1e31`) is taken off the list. The 0x20 count quirk (`51c2:0920`'s `096a-0978`: side 1 one less while DS:c2e7 is 0x20, on every side count, `sides_ambush_0x20`) is in `cok_combat_count_sides`. The arena's redraw (`51c2:0c94`) runs: the view's origin and the screen positions are the shared scroll's, the combatants' icons are not drawn yet (part 11: the descriptor's `arena_icon` hook draws nothing), and then 1dd7's tail (`59c7:1e99`, below). The round's start and the first turn's stop follow it (below).

The setup's tail (`59c7:1e99`, 1dd7's tail, `setup_*` in rules.h): each record gets effect 8 only (`1ea5-1ed3`, no 0x16) and its block's turning byte (+0x12) is cleared, not turns (+0x11); Move mode is off (DS:af3d) and the cursors (DS:71a5, 71a6) are kept; the enemies' health (`52db:29f1`) leaves out a record of status 9. The tail also clears DS:b2ea, the spell being cast (`1ef9`), as `cok_combat_setup` does (part 52d), and combatant 0's x (DS:c3f1), which the port never writes: a part that does must clear it there.

The round's start (`5045:059d`, after 1dd7 returns; `cok_combat_round_start` and `rounds()` in round.c): an event 0x18 for each member, then the sides (`51c2:0920`, the 0x20 quirk), then `52db:0004` for each combatant in list order, then the turn list (`5045:0447`, `cok_combat_turn_order`), and the first turn (`5045:078b`) runs its arena turn (`5837:12f5`), which draws the cursor's box (`5837:00f4`); the side panel (`177e:085f`, `combat_panel`) is drawn after it (`5045:0846`), then the dispatch: the first combatant (a member: CINDER in the repo test's walk, TIMASALIN or BALTHIR NOMOON in
`dqk_fight`) ends at the command menu (`5045:08cf`), before the dispatch's ported part. The dispatch after it is ported (`cok_combat_act`, checked before `--combat`'s stubs): a combatant that can act (+0x18b) reads the command menu (`queen_commands.c`, `5045:08cf`, `menu_first`: the items of `0cd7` as the record allows (Aim, Use, Cast, Turn, Guard, Quick, Delay, Bandage, Yell, View, Speed, End; the built text is logged as "menu") shown by `queen_combat_menu` in two rows (`1bdb:1595`, Quick's '@' the break); End (`51c2:0c11`), Guard (`51c2:0c52`, "Guarding" in the bar unless forced) and Delay (`5045:0a60`, `cok_combat_delay`) are ported. Quick (`5045:0a2c`: the party's Auto (`5045:1791`), the bottom bar, the keys flushed (`cok_adventure_flush`; `2093:0136`'s mouse read `22b7:235f` not checked), 200 ms with one draw, then the computer's turn for c, `cok_combat_computer` (`5bb8:0000`, part 18a: run at once)) and Alt-A and Alt-Q (`5045:0c0f`: the turn index less one, initiative 0x14, every record of the combat list (`DS:c6e5`, `5045:0c20-0c4a`: the monsters too) on Auto, the bar, 200 ms, the turn ends) are ported; Alt-M (`5045:0bd7`) toggles the magic and says "magic on" or "magic off" in the bar, then the arena and the menu again (`5837:12f5` is the arena's turn); Speed (`5045:166c`, `queen_speed`) is "game speed: (N) " over Faster, Slower and Exit, Faster and Slower moving var 0x12 by one, Exit or Escape leaving it, then the arena and the menu again. Aim (`08cf`'s 0x97c: `52db:37dd`, `queen_aim.c`, part 24a) lists the targets (`52db:36c6`, `cok_combat_list` from her cell: herself first, then the enemies within sight that she can attack, the one she kept (+0x0b) shown first); Next and Prev step through them (`52db:3465`: on a step the party's side is passed while an enemy is listed, the cursor flies to the new one at `51c2:00df`), Center centres (`5837:0846`), Exit and Escape leave (the arena and the menu again). The menu (`52db:2b60`) is "Next Prev Manual Target Center Exit" with Target only where the weapon's range reaches the one shown and it is not herself (a missile weapon needs ammunition, a thrown one or none beside her); the distance is written on row 23 by `1a62:0046`, whose battle branch (`1a62:01d0`) draws the text one cell right of x at pixel row 178 over a grey line on row 177, and `1bdb:03a4` clears the line at the end. Target when attacking is the strike (`52db:2d46`, `queen_aim.c`'s `strike`, part 24b): the ally question (`queen_attack_ally`: Aim lists no one of her side, so it asks nothing here; Manual's pick can reach it), then the view centred on its corner plus 3 (`5837:0846`, margin 3), the book and the attack (a missile weapon's ammunition as the item, none when it is thrown at one square), the turn ended unless the attack leaves done clear (the target down with attacks left, `52db:18d6`); not done (that, or the question refused) the cursor off, the cell centred (margin 0) and the command menu again. Manual (`52db:2e9c`, `queen_aim.c`'s `manual`, part 25; the mouse's areas are part 51e, below) walks the cursor from her target's cell: each pass centres the view on it at margin 3 and steps it by the direction key given (the first pass has none; Aim's direction key is Manual's first key, so it steps on the second pass), Center centres at margin 0, Exit and Escape redraw the cell and leave (Aim again), Target picks it (`res` is the occupant's record, or a body's on terrain 0x1e or 0x1f, and the cell). The menu is "Target Center Exit", or "Center Exit" where the cell may not be picked: a foe beyond the weapon's range, herself, a body on 0x1f with no occupant, an ally unless she may attack it (`1030` with allies), and a missile needs its ammunition, or, at one square, a thrown one. Target from Manual is the strike as Aim's, so a party member asks "attack ally? " (No: not done, the cell centred at margin 0, the command menu again; Yes: the attack, the turn ended). With the mouse on, Manual's bar adds the map's five areas (`1bdb:1862`, read as 77 cells: the strips and the 7 by 7 map, the buttons first). A click on one (`1bdb:12f1`, mode 5) walks the cursor (`52db:40d6`, its loops' counts from the cursor's offset from the view, each step `40a7`: the view centred at margin 3, then the step; then clamped to 0..0x31 by 0..0x18), and the pass starts there with no centre or step (`queen_aim.c`'s `manual_walk`, `placed`). A left strip's cursor ends at view x - 1, a top strip's at view y - 1, a right strip's at view x + 8 and a bottom strip's at view y + 8, the other coordinate kept. A click on the cursor's own cell is Target, and where Target is not in the bar (herself, an empty cell, a creature out of reach) it is picked all the same but not struck (`37dd`'s `3a1d` -> `3d05`): Aim's menu comes back on its own target, the turn kept, with the range to the clicked cell, Center on that cell, and no Target until Next, Prev or a Manual left by Exit (measured: `dqk_pointer` own, own_away, own_foe). With the keys only, Manual is as before. A spell's Target (attack 0, part 28) gives back the record and cell. Bandage (`5045:0adb`: `51c2:0d63(1)`, then End) bandages a dying member who is not hostile (status word 4, dying 0) and says "is bandaged" in the battle's window: the say is `177e:156e` in mode 5 (the drawing's `arena_say`: the window cleared from row 10, the name on it, the text under it in grey, then with wait the speed's time and the window cleared again, one draw; logged as the say's are). With `--combat auto` (part 18a) the first party turn's pressed key is Alt-Q (scan code 0x10, `round.c`'s menu_first): the menu is drawn, then the key is taken (`1bdb:0d26` draws the menu before `0e37` reads), the Alt-Q result at once, every record on Auto and the turn ends; `--combat gods` presses Alt-X (0x2d) the same way. Alt-X (`5045:0c5d`, `52db:3feb`) answers only to the Helm: without it "That doesn't work" on the bar (`177e:153c`) and the menu again; with eclplay's and krynn's `--helm` (the original's third argument "Gem", the Helm's password) it is the gods (`cok_combat_gods`: "The Gods intervene!" on the bar, every hostile record (word +0x66 1) off the map with status word 6, every record's turn ended), then the arena's turn. Yell (`5045:0ae9`, `148f:0005`, `cok_combat_yell`) is a kender's (+0x58 5, +0x59 0) while no one has yelled this battle: the damage type is cleared (`148f:0020`, DS:bebd, before the saves), then each hostile record (word +0x66 1, not the yeller's side) with status word 0, intelligence above 3 and not helpless makes a save of kind 4 (`1886`, one roll); a save that fails takes effect 0x8c (YELLED_AT, 0 minutes, value 0xff, `252c` = cok_cast_add_effect) and its flash (`51c2:0731`: the drawing's `arena_flash`, part 28b). A save made says nothing. Then End (`0b29`). Effect 0x8c's handler does nothing (`78e4:24c3`); `attack.c` and `round.c` read YELLED_AT for the computer's targets and the casting's picks (parts 15 and 28 check them, not here); View's Lay tests 0x8c too (`86b8:314e`, a stop). The effect text said with no flash in the battle is "is Unaffected" (`effects.unaffected`, DS:01b5), through the battle's say. View (`5045:0af8`, `queen_view_combat`: `86b8:0b0c` with its done, then the mode 5 tail) is the sheet and its menu as the camp's: Items, Drop and Exit (no Trade in combat; Drop with coins), Spells and Use ported since (`849a:2080`, parts 28 and 46; `86b8:0f41`, part 50b), Escape or Exit leaves it. Items sets done where a readied item of 0x8c is held (`86b8:16bc`, after any Items choice, Exit too): the turn is over, the sheet is not drawn again and the menu is not built again. Then the weapon attacks (`52db:0edf`, `cok_combat_weapon_attacks`, which also stores DS:b7f5 = 0, read only by effect 0xb2's handler `7e76:0dc6`, held fast as part 37c's (`queen_effect.c`, which tests it only on a branch never taken), so nothing is lost), then, unless done, the arena again (`51c2:0c94`, nothing drawn) and the menu again, the turn kept. A former paladin's rule (`177e:21bd`) does not stop View in a battle (`86b8:314e`, `31af` give Lay and Cure 0 there). The tail's `5837:00e4` (the combat icons' palette made current again, DS:c5d4) is not ported: the check's screen after Escape agrees without it. The keys running out in the sheet end the run with the turn kept. Move (`5045:1099`, `queen_commands.c`'s `move`, part 23) is ported: a direction key or one of the mouse areas steps the combatant once at once, then the Move menu, "Move/Attack, Move Left = N" (`%2d` of the movement over 2) with Undo and Done (`queen_combat_menu` takes the prompt), is drawn; each further direction steps, Undo or Escape puts her back (`10bd`: the centre at margin 0, facing 2 while she holds effect 0xd5, else the turn's), and Done leaves, the movement under 2 then 0, and the menu comes again (`c8c`). A step: the pose and the probe. A combatant in the square is melee by the step (`15a3`: a missile weapon not thrown says "Not with that weapon", after "Can't use that underwater" when var 0x3c is set; else `52db:2aef`, `queen_attack_ally`: go where the target is on the other side (`51c2:08fd`: 1 where its word +0x66 is 0, else 0, equal to her word +0x66) or she is the computer's, else "attack ally? " asks, and Yes sets var 0x36 and counts the sides; DS:af3e, which nothing reads, is not kept; then the book and the attack, no sweep, Dark Queen's having none). A wall (terrain 0) asks "flee ? " (Yes flees and ends the turn; No or Escape keeps the turn); a cost above the movement says "can't go there" (one draw); else the opportunity, the step, the round's square (`148f:12ab`), and the end of the turn where she is inactive or helpless. The keys running out at a question or at the Move menu end the run with the turn kept. Use (`86b8:0f41`) is ported (part 50b); Cast (`52db:2543`, part 28c) is ported; Turn (`52db:1117`) is ported (part 26, below); with the mouse on, the menu's eight mouse areas round the combatant's cell (`1bdb:1595`'s `15de-1828`, `queen_combat_menu`'s p and q) give a click's code 0x81-0x88 (the arrow keys' codes: Move's), the cursor over each (`control_add_cursor`: 9, 11, 5, 7, 10, 4, 6, 8). The original adds them, and the type-7 control at `1810` (message 0x20, Space: `1570`), to a fresh control list only (`15de` and `1810` test DS:a6b5, the rebuilt flag `0d26` leaves), with or without a mouse; a list not rebuilt keeps them. So Space is taken either way: the port's filter takes it (`space`), and the control's only effect, the same 0x20, is not carried out (its `188f` draw is not traced). The port adds the areas on every call and gates them on the mouse, which the original does not, but no click comes without one; Escape and other keys show the menu again, and when the keys run out the run ends there with the turn kept. Its message waits (`pass`, `1df9:052a`) draw one random(1000) first, as the original's wait does; the waits that are not 1df9:052a (print_window's 1df9:009e, timed_wait) do not. A combatant with a spell pending is cast at `849a:145b` (cited), and a computer's turn stops at `5bb8:0000` (cited: part 15). A member that cannot act is ended at once (`08cf`'s `51c2:0c11`: initiative, spell, guard and movement zeroed, `cok_combat_end_turn`). After each turn, the tail (`5045:059d`'s `148f:2ab8`, `2c4f` and `2d9b`: DS:bebd 0 with the lists empty, `pending_unported` stops when one is not (its handlers 0x9a, 0xbc and 0xbd are part 39); the demonstration's key test `5045:06cf-070e` is the drawing's `demo_key` (part 51f: Escape or '`' halts the run, the round is finished and the battle ends, rounds' `vm.halt` test), the colour cycles `261b:05be` step, the drawing's `turn_tail_cycles`), then the sides and the early end (`ends_in_round`, Dark Queen's: a side gone or the round limit, the first time in a battle). The round's end (`5045:0f6c`) runs Dark Queen's own steps through the drawing's hooks, not the shared `cok_combat_end_round` alone: the clock `1396:044d(1, 1)` (`round_clock`: dark_queen.c's pass_time, its timers included, whose effect-end stop is `148f:017d`, part 27b); the clouds `148f:2817` (`round_clouds_unported`, when one exists); the square test `148f:12ab` (`square_unported`: a cloud or terrain 0x46 stops, cited, part 39); "Your Teammate is Dying" (`177e:153c`, `teammate_dying`); and the Continue question `1bdb:0424` (`continue_battle`: Yes keeps the battle, not asked in the demonstration). The battle's end (`5045:0001`, the shared `cok_combat_end`): each record loses the first effect 0xb0 and the first 0xd0 (`148f:017d`, no node: `cok_effects_remove`, part 51a; a record with neither is left alone; the keys running out, `vm.abort`, returns at once) before its charm test; the charm test with CHARMED (0x0b, status 3 with the enemy's side standing, else 0); `1b66`'s battle-only effects (`DS:00a2`); the icons' slots 0x0f-0x16 emptied (`204c:004d`, the drawing's `battle_icons`; the slots 0x98-0x9c are not traced, and no slot past 0x25 is kept); then 75cc:135c (monster.c's `battle()` runs `cok_dark_queen_no_monsters_treasure`, the same branch as with no monsters). The aging report (`5045:012f`, part 50c) runs in `rounds()` through the drawing's `aging_report` when `effects.aging` is set. The effect names (`effects.ids`): CHARMED 0x0b, BERSERK 0x4d, INVISIBLE 0x19, ENLARGED 0x0c, FRIENDLY 0x0e, STRENGTH 0x26 and YELLED_AT 0x8c, every other name 0 (none). `52db:0004` makes the combat record: may cast (a memorised spell, the scan of +0xce to +0x156, and not in a cloud), may use (not in a cloud: `may_use_needs_no_cloud`), the attack slot, the attacks (`52db:0edf`, Dark Queen's ammunition: none while var 0x3c is set, flags 0x0c as well as 0x0a for ammunition), the initiative (1d6 and dexterity, -6 on the side var 0x2e marks, 0 outside 0..20; `148f:1968`, `177e:104d`) and the movement (`177e:0a5f`'s, with the load cap `177e:038c`: party.c's `cok_character_queen_round_movement`, which the stats share). The turn list takes the initiative with the dice of the tie. A battle over before any round (a side gone at the start) goes to its end (`5045:0001`) as above.
- its maps: `GEO.GLB` records of their own size (`cok_view_set_geo`,
  `8a8b:12e3`): u8 height, u8 width, the wall sets of slots 0-2 and three
  backdrops, then four planes of a byte a square, row by row: the north
  and east walls, the south and west, the square's byte, the sides' ways
  through and the backdrop's choice; read through the view's
  `cok_view_wall`, `square`, `passage` (`8a8b:0628`, `075b`, `04a4`: off
  the map the far edge's square, its byte 0 unless the view wraps); a
  step (`CALL` 2) wraps at the map's own edges (`6c70:1186`); eclplay's
  `--at` stores the square at the game's own special addresses and its
  `--start` takes an address in the game's buffer.

The turn after a computer's dispatch (`5045:0891`, `COMPUTER`) and the round's end are ported (step 4, part 27a, `dqk-round-end`). The tail (`5045:059d`'s, `cok_combat_turn_tail`): the pending lists (`148f:2ab8`, `2c4f`, `2d9b`, with DS:bd4c, ad6e, ad6f) stop, cited, when one holds; `rolls.damage_type` is 0 (DS:bebd) with the lists empty; the demonstration's key test (`5045:06cf-070e`, part 51f) is ported; the colour cycles step (`261b:05be`). The round's end (`5045:0f6c`): the clock is `1396:044d(1, 1)` (var 6 a minute; the timers are part 27b's), the clouds stop (`148f:2817`) when one exists, each record's square is read by `148f:12ab` (its footprint's marks: cloud kinds 0x1b and 0x1c, and acid 0x46, stop, cited; 0x1d is skipped at the round's end), the dying count and bandage (`51c2:0d63`: status 5 and hostile 0 as words), "Your Teammate is Dying" and "continue battle?" (Yes keeps the battle). The battle's end (`5045:0001`): each record loses its first effect 0xb0 and 0xd0 (`148f:017d`, part 51a), the charm test (CHARMED 0x0b, status 0 as a word), `1b66` (BERSERK 0x4d, hostile 0; INVISIBLE 0x19 is removed by `148f:1b2a`), and the icon slots 0x0f-0x25 are emptied (`204c:004d`, k = 0..0x16 at `00e0-00f9`). The aging report (`5045:012f`, part 50c) is the drawing's `aging_report`, which `rounds()` runs when the battle aged someone. Dark Queen's own end of combat is `75cc:135c`, called with no sound call around it (`monster.c`'s `battle()`). Its checks: `dqk_fight.py`'s flows `keys`, `turns`, `round` and `won` (`docs/checks.md`), and the repo tests in `test_dark_queen.c` (`test_round_end`, `test_battle_icons`).
Part 13a (`dqk-ai-text`): the computer's texts and waits go through the drawing's hooks. The row 24 line (`5bb8:06b0`: "Move/Attack, Move Left = N", with no trailing space from ten up) is boxed on the bar in white on grey (`1a62:0046`, `arena_text`); the bar is blanked at the turn's start (`1bdb:036c`, `clear_bar`); the battle's text is cleared (`177e:1665`, `arena_clear_text`); the Alt-M, Guard and blocked-flee notices are the bar message (`177e:153c`, `notice`); the attack's 100 ms (`1df9:052a`, `wait`) and the report's pauses (`1a62:0949`: variable 0x12 times 100 ms, `pause`) draw one random each where the original's wait does. Repo tests: `test_dark_queen.c` (`test_moves_left_text`, `test_battle_clear`, `test_battle_text`, `test_battle_bar`, `test_battle_waits`).
Part 13b (`dqk-ai-keys`): the computer's keys (`5bb8:1050`: `cok_ai_keys` with the descriptor's `keys` routine, `COK_KEYS_DARK_QUEEN`): the keys waiting through the Dark Queen's reader (`queen_read_code`, the menus' codes: Alt-M 0xcc, Alt-X 0xd7; every key waiting is read and the last kept, `2093:0078`'s loop at `0x114`, the keyboard alone (`queen_key_waiting`)), Space gives the turn back as Champions' does, Alt-M toggles Magic On with its notice, Alt-X gives the gods with the Helm (`cok_combat_gods`; 52db:3feb's own test is the Helm), and nothing is flushed (`keys_unflushed`). The target pick (`52db:3d9e`, `pick_tries_listed`): one draw unused, then tries the number listed. The guard (`5bb8:0fec`) is the shared one, unchanged. The spell choice's prefix (`5bb8:0306`, `queen_spell_choice` in `queen_ai.c`): no cast when fleeing, var 0x02, may_cast 0, or a monster with Magic off; else the choice (part 29a). The geometry (`5d71`) is the shared code, pinned by `test_queen_fight.c`; the footprints have six cells, so `COK_COMBAT_FOOTPRINT_CELLS` is 6 (4 in Champions and Death Knights). Repo tests: `test_dark_queen.c` (`test_computer_keys`), `test_queen_fight.c` (`test_pick_listed`, `test_geometry`, `test_spell_choice`).
Part 13c (`dqk-ai-step`): the computer's step (`5bb8:06b0`, the shared `cok_ai_step` with the descriptor's values): its row 24 text is 13a's (colour 7, a blank below ten), no slot-2 test for a class 5 (`step_no_slot_test`), and its no-move tail (`5bb8:0af0`) runs the spell prefix first when movement is 0 and it is not fleeing (`no_move`, `queen_spell_choice`). The may-step test (`5bb8:0438`, `can_step`, `queen_can_step` in `queen_ai.c`) reads the way's turn from the ways table (`DS:5db4`, `ways`), probes and marks the square: a cloud (kinds 0x1b, 0x1c, 0x1d) or acid (0x46) costs all the movement unless the record is forced or holds what the original tests (0x39 and 0x8f for 0x1c; 0x1e, 0xa0, 0x8f, 0x3f and 0x39 for 0x1d; the record's +0xc8 bits 0x10 and 0x18; acid while the highest level is below 7, unsigned). No saving throw. The step's sound is 0x0b (`52db:06c0`, `step_sound`). The square test (`148f:12ab(c, 0, 0)`, `cok_round_square` at a step) stops, cited, at a cloud or acid, kind 0x1d too. The flight (`52db:0e26`): the ambush byte 0x20 blocks it ("Escape is blocked", `flee_blocked_by_ambush`), else "Got Away" as before. The free attacks (`52db:08e6`): free_attack_effect 0x1b as before, and the blow is barred (not made, the turn's attack used up, nothing drawn) by 0xd2, 0x6a, 0x1f, 0x33, 0x34, 0x35, 0x37, 0x76, 0x82 and 0xd5 (`free_attack_barred`); the over flag goes to `combat->attack_over` (DS:bd2e, which turning, part 26, sets to 1 at its end). The unbarred blow is the strike (part 14a: `52db:1417`, below). Repo tests: `test_queen_ai.c` (the ways rows, the may-step cases, the sound, the no-move tail, the flight, the barred blow, the unbarred blow, the stuck counter, the square test), `test_dark_queen.c` (the ways table's bytes against the executable).
Part 15a (`dqk-ai-fight-a`): the computer's turn's frame, `5bb8:0000` (`queen_computer` in `queen_ai.c`, reached from `cok_combat_computer` by the descriptor's `computer_routine`). A record with no target picks one first (`52db:3d9e` with 0xff, 1, 0, 0; the result unused); the facing effect 0xd5 ends its turn with no draw; the keys (`cok_ai_keys`), the bar and the text; a record that cannot act ends, and its way of moving is still drawn (`0074` falls through); morale (`cok_ai_morale`, with `morale_uncapped`: no 0x66 cap; `morale_signed` and var 0x1b, a byte, `COK_VAR_MORALE`; no effects removed on a flight); one fleeing and not forced says "flees in panic"; a pending spell's cast is part 29a's (`5bb8:0170`); turn undead (`5bb8:0268`: not fleeing, turns below the undead count, a cleric or a paladin above level 2; the search `52db:135e` (`queen_undead`, limit 13) finds one, and `queen_turn_undead` (`52db:1117`, part 26) turns it, the turn ending (`5bb8:01b8`)); the spell choice (`queen_spell_choice`, part 29a); the weapon's choice is ported (`queen_choose_weapon`, part 15b), then the keys again (`1050`), and the fight and its loop (`5bb8:0209`) are part 15c. `02f5` is not called (no draw). A surrender's leave (`148f:1a69`, part 51a) is `cok_combat_leave` with status 4, as the flight's (`52db:0e26`), which is ported. `computer_unported` is NULL. Quick (`5045:0a2c`) still stops at its hand-on, citing `5bb8:0000`: dqk_fight's quick_check compares its state there. Repo tests: `test_queen_ai.c` (`test_computer_*`, `test_morale_*`, `test_spell_choice`).
Part 26 (`dqk-turn`): Turn Undead, the command's and the computer's. The command (`queen_commands.c`'s `ITEM_TURN`, from `08cf`'s 0x9c7) checks again (a cleric, class level 0 above 0, or a paladin, class 3 above 2, with fewer turns (+0x12) than DS:c2ed, `game->undead`; else the menu again), runs `queen_turn_undead` (`52db:1117`) and ends the turn (`0b29`, `51c2:0c11`). `queen_turn_undead` (`queen_ai.c`): "turns undead..." on row 10, the bottom bar blanked, a pause (`1a62:0949`: one draw with var 0x12 nonzero), the turns up; the d20 is drawn first, then the level, which draws nothing: the cleric's level (signed), or the paladin's less 2 where higher; deity word 0x19b 2 adds 2; above 8 it is 9 below 14, else 10; var 0x0f (`COK_VAR_TURNING`, unsigned) is taken off it, or the level is 0 where the var is above it. The undead search (`queen_undead`, `52db:135e`, limit 13: the enemies in sight (`51c2:0980`), not forced (+0x11), the highest signed word +0x5c kind above 0 and no higher than the limit, the first of equals) gives each undead its table value v (DS:5a6a, the kind's row of 11, the level's column): |v| above the d20 lowers the limit, so the search goes on below that kind; else v above 0 is "is turned" (`cok_combat_leave`, status 3), and v 0 or below is "Is destroyed" (the arena's kill, status word 8, inactive). The count is 0xff until the first undead is hit, then 1d6 + 6 where v is negative (the bonus of six turns, `extra`) or else 1d12, and it drops by one per undead hit (the bonus first). None turned: "Nothing Happens..." (one draw). The sides are counted (`51c2:0920`), End (`51c2:0c11`), and DS:bd2e (`combat->attack_over`) is set to 1 (End's result). The computer's turn (`queen_computer`'s `turn_undead`, `5bb8:0268`) runs the search with limit 13 and, when it finds one, `queen_turn_undead`; the turn then ends (`cok_combat_end_turn`, `5bb8:01b8`; DS:ae48 is not modelled, see `queen_computer`). The tables and words: `data_dark_queen.c`'s turning table, `rules_dark_queen.c`'s `words.destroyed` and `words.nothing`, and var 0x0f. Repo tests: `test_queen_ai.c` (`test_computer_undead`, `test_computer_undead_count`, `test_undead_search`, `test_turn_undead_levels`, `test_turn_undead_d20`, `test_turn_undead_limit`), `test_dark_queen.c` (`test_command_turn`); the `turn` flow of `dqk_fight` is in docs/checks.md.

Part 14a (`dqk-strike-a`): the attack's roll, damage and strike (`attack.c`, `round.c`), with the descriptor's values for Dark Queen. The to-hit roll (`148f:1771`): the party's var 0x2f with the difficulty's adjustment (var 0x27: 1 +2, 2 +1, 3 0, 4 -1, 5 -2), a monster's var 0x01 (`COK_HIT_BONUS_DARK_QUEEN`); a natural 17-20 that hits sets the critical flag (DS:c6b9, `rolls.critical`, read by 148f:16e0, part 27). The damage (`52db:01dd`) is a signed word (`rolls.amount16`, DS:ae55), not below 0, and a backstab multiplies it by 5 for a thief of level 0 (by effect 0xbe), else by (level - 1) / 4 + 2 at most 5; the damage is dealt and reported as a word (`cok_combat_damage`, a helpless target's hp + 5 too). The backstab's weapon types add 0x3f and are read at the item type's 0x28 (`record_type_at`; Champions' and Death Knights' 0x2e). Forgetting (`177e:1346`) walks 0x89 memorized bytes and marks 0x80. The strike (`52db:1417`): sounds 8 on a hit and 0x0a on a miss (only with no item), the event slot + 1 also for a hit with no damage when the attacker holds 0xb8, the pending lists (`148f:2ab8`, `2c4f`, `2d9b`) after each slot, and the sweeps kept. The report's words are set (its layout is part 14b's). The range (`52db:1c9d`) and book (`52db:1853`) are the port's, unchanged. Done since (parts 16-18, 28-33): the missile and the readied weapon's flight (17), the kill (`5837:0d55`, 16a), the effect 0xb8's handler (`78e4:3d76`), and the other readers of DS:ae55 (the effect parts 27 and 34-38). Repo tests: `test_queen_fight.c` (`test_hit_bonus`, `test_damage`, `test_forget`, `test_strike`, `test_hit_event`, `test_helpless_blow`), `test_queen_ai.c` (`test_free_attack_blow`).
Part 14b (`dqk-strike-b`): the report (`52db:02c0`), the attack (`52db:18d6`) and the sweep (`52db:52e4`), with the descriptor's values for Dark Queen. The report's name is at 0x17, row 12 (`arena_name`, `queen_name_line`), its text is `print_window` in cells 0x17-0x26, rows 13-16, in grey (`arena_report`); "and is Dying" is `1a62:0046` in colour 7 (`dying_colour`); the pause is 13a's (`pause`, once after the text), and "lost a spell" is said with its wait, then the spell is forgotten (0x80) and the target's turn ends. The status tests read words (`cok_combat_field_word`). The attack turns the target (`turned`: 2 for effect 0xd5 (`facing_effect`), else (d + 4) % 8; a target shown is drawn at its pose, which sets the facing) and waits 100 ms (one draw). An item, or a readied weapon of type 0x1c or 0x1d, flies (`missile`, part 17b), and a target brought down goes to the death (`cok_arena_kill`, part 16a). The sweep lists the enemies without the yell swap (`sweep_no_yell`, 52db:54b5). Repo tests: `test_queen_fight.c` (`test_report_text`, `test_report_cells`, `test_report_pause`, `test_report_spell`, `test_report_kill`, `test_attack_facing`, `test_attack_wait`, `test_attack_missile`, `test_sweep`). Not done: the name's colour (no test), and a readied weapon's read when there is none (0000:0028, taken as none: `cok_combat_attack` says so).
Part 15b (`dqk-ai-fight-b`): the computer's weapon choice, `5bb8:1396` (`queen_choose_weapon` in `queen_ai.c`). Its needs (aca8-acab) come from the target's effects (`queen_weapon_needs_of`: 0x7d 2, 0x3c 3, 0x50, 0x51 or 0x67 1, 0x29 for flagged weapons alone, 0x42 and 0x43 halve); the score `5bb8:1271` (`queen_weapon_score`) reads the item's bonus, cursed (`rules.item_record.cursed`, Dark Queen's +0x34 only) and the type's bytes, with the hands taken off slots 0 and 1 for the while; the missile and melee choice, the side list (`cok_combat_side_list`, range 1), the slot 0 swap, the stats and attacks (`52db:0edf`, `cok_combat_weapon_attacks`, checked equal), slot 1's hands, the readying (`queen_item_ready`, View's `86b8:1965`, which needs the View's record shown: `vm.character`), and the panel when changed. No draw. Its checks: `test_queen_ai.c` (`test_weapon_*`), and `dqk_fight.py`'s `turns`/`AltQ` flows, which now run on through the turn (part 15c). Their weapon checks (`dqk_fight.py`'s `weapon_original`, `weapon_entry`) run a second original to the panel's call (`177e:085f`, from `5bb8:19a5`, return `19aa`): the draws from the entry to it are exact (the pattern's and the pick's), and no event-1 effect is held. eclplay's state is no longer compared there (its stop is later).

Part 15c (`dqk-ai-fight-c`): the computer's fight, `5bb8:0b3d` (`queen_fight` in `queen_ai.c`), and the turn's loop, step 14 of `queen_computer` (`5bb8:0209`): while the pick (`52db:3d9e` with 0xff, 1, 0, 0) finds a record with initiative above 0 and +0x18b set, a fight pass runs; the loop is bounded as `ai.c`'s, past 2 * COK_COMBATANTS + 8 passes it is undefined. A pass is the fight's prologue, the fleeing steps, the initiative and count tests, the reach (the weapon's type 12), the kept target, sight (`5d71:0328`, see_all 0), the enemies in reach (`cok_combat_side_list`): none means the pick (`52db:3d9e` with 0xff, 0, 0, 0: found, 13's step, where a spell begun ends the fight; not found, the guard and done); some means the pick by `d(1, n)` (`148f:1968`), and a missile weapon is chosen (`queen_choose_weapon`, the block's target, var 0x3c); in reach it is the centre, the sweep (which ends the turn), the book, the ammunition (`51c2:10c3`) and the attack (`cok_combat_attack`, part 14). A missile's flight (`52db:2888`, part 17b) is drawn by the game's hooks: the flow `altq_missile` checks its strike (`148f:077f`, see `docs/checks.md`). The listing restore of the distance (`51c2:0b26`, `cok_combat_distance`) keeps the listing's entry 0 and entry 1's index under `distance_kept_bytes` 4 (Dark Queen; 0, the default, keeps the whole restore of Champions' and Death Knights'; 1df9:0432 -> 10d7:2776). Repo tests: `test_queen_ai.c` (`test_fight_*`, `test_loop_initiative`, `test_distance_kept`, which pins the 4 bytes), `test_dark_queen.c`'s computer act. Its check is `dqk_fight.py`'s `melee` flow (`docs/checks.md`).

Part 15d (`dqk-ai-fight-d`): no code change; the computer's fight is checked to round 6's first menu (`melee-long`, `dqk_fight.py`). Over rounds 2 to 6 the original's RandSeed, places, records, combat blocks, turn lists, effect chains and screens at each round's first menu agree with eclplay's, with the first strike (round 5's turn 8, SHARKMAN 2 on ROLAND OF DUST, 8 points) in them: the attack (14a, 14b), the computer's step and keys (13a-c) and the fight loop (15a-c) run as the original's there. Part 16b (`dqk-death-b`): the box run `melee-dying` kills ROLAND OF DUST at round 5's turn 8 (the fixture's first strike, with his hit points lowered to 1 before COMBAT): status 5, 0 hit points, the body on the map (0x1f) and eclplay agrees at each round's first menu, the bodies included.

Part 16a (`dqk-death-a`): the death on the battlefield, `5837:0d55` (`cok_arena_kill`), with the descriptor's values for Dark Queen: the bodies 1-8 searched (`kill_finds_body`, no stale byte), the sound 6 outside combat too (`kill_sound`), no body at status 8 (`kill_no_body_status`), a stone (0x1e) at status 7 (`kill_stone_status`, `kill_stone_tile`), the cells 0x1d, 0x1c and 0x46 kept under a body (`body_spared`), the spell kept (`kill_clears_spell` false). The skull's nine flashes go through the drawing's icon hook (slot 0x18, facing 3; `204c:030f`, `arena_icon`), the waits through the drawing's wait and pause (one draw each: ten per death in a fight, one outside). 137a (`cok_cloud_under`) looks through `under_tiles` (0x1d, 0x1c, 0x1b, 0x46) and a body's cell. A cell under a cloud or body (0x1b-0x1f, 0x46) is drawn as the ground under it, then COMSPR's overlay of its own tile masked over it (`queen_arena.c`'s `overlay`, 172c:17ac-18d4). Verified, pinned by tests: `148f:1b66` (`cok_combat_battle_only`; its list (DS:00a2, 0x4d its 11th id; 148f:017d removes one node per id) goes before the berserk test, so a turned record needs a second berserk to go back to the party), `148f:1a69` (`cok_combat_leave`), `5837:10bd` (`cok_combat_place`). Champions and Death Knights keep their values (sound 5, the old spared cells, no status test). Repo tests: `test_queen_fight.c` (`test_kill_dqk`, `test_under_cloud`, `test_battle_only_leave_place`, `test_report_kill`, `test_report_quiet`), `test_queen_arena.c` (`test_overlays`). Not done: the box run (16b).
Part 17a (`dqk-missiles-a`): the missile's pictures and the use-up, with the descriptor's values for Dark Queen. `52db:2888` is `cok_combat_missile_pictures` (the choice, nothing drawn) then `missile`: an arrow (`fight.arrows`: 4, 5, 7, 0x0c, 0x1e, 0x42, 0x4a) is slot 0x0f + d % 4 (image d / 4) for an even direction, slot 0x10 for an odd one (image 1 for 3 and 5, mirrored for 5 and 7); spinning 2, 3, 6 are slot 0x12's four (sound 0x0a, 50 ms); a sling stone (0x1c, 0x1d, 0x43) is slot 0x16's two (sound 7, 10 ms); any other, 0x36 and 0x37 too (no thrown kind), slot 0x15's two (sound 0x0a, 20 ms); no leading sound. The item type is read at the record's type (`record_type_at`), as the hoopak (`177e:218e`) and the sling test are. The use-up (`cok_combat_use_up`, `52db:18d6`'s 1ad2-1c0d) reads the count (+0x35), readied (+0x32) and effect (`item_record.effect`, +0x37; 0x17 is the spiritual hammer, `COK_EFFECT_HAMMER`, which is not put in the pool). The flight is part 17b's (below). `use_up_freed` stops, cited, for Dark Queen's removal (`177e:13d2` writes through NULL for an item not in the list). A dart (type 5, flags 0x1a) is not thrown in the data (its flags have no 0x14): the pool tests use an axe (type 3, flags 0x14). Repo tests: `test_queen_fight.c` (`test_missile_pictures`, `test_item_type_at`, `test_use_up`, `test_attack_missile`), `test_attack.c` (`test_missile_pictures`, Champions' values), `test_dark_queen.c` (the effect names, HAMMER 0x17). Its check is the box run of part 17b.

Part 17b (`dqk-missiles-b`): the missile's flight, `51c2:00df` (`cok_arena_missile`, `arena.c`), with the descriptor's values for Dark Queen. The geometry and the steps are the DKK path's, checked line by line against the disassembly (the clamp of the ends to x 0-0x31, y 0-0x18: `missile_clamped`; the frame when a step is drawn; the walk back and the centring). The waits differ: 2 * delay per frame and for the target, one RandSeed draw each (`missile_wait_twice`, 1df9:052a(delay * 2)). Each frame goes through the drawing's hooks in `dark_queen.c` (`arena_missile_frame`: the icon table's picture decoded and mirrored, 51c2:0005; `arena_missile_draw`: the 24 by 24 under it saved, 19a4:09eb, and the picture drawn masked, 19a4:04e1; `arena_missile_restore`: 19a4:0aba). Its place is 8 + 8 per sub-cell (51c2:00a0's 4 * unit + 0x1f44 through 251e:0595; DS:cda0 and DS:cb7a are 4 at the first turn, read in the box). The save is 24 by 24: 19a4:09eb is called with 12, 12, which are relative (251e:0595 makes them 12 * (DS:cda0 >> 1) and 12 * (DS:cb7a >> 1), 24 each with both 4). The clip is the screen's (DS:cdae and cdb3 0, cdb5 320, cdb9 200 at the first turn; verified: 5837:0846 resets the view's clip (1367) to the screen (251e:075c) at its end, so during a flight it is the screen's). The stop (`missile_unported`) is removed. A flight that would leave the view for ever (the original hangs) is shown at its target after leaving twice (`missile_lands`, part 53, the port's choice). Dark Queen's spells that fly (`cast.c`'s `cok_arena_missile` callers) are reached since parts 28-33. In the original those flights also go through `51c2:00df` (52db:3465's and 4edb's calls), so each part that reaches them checks its own slots and delays. `use_up_freed`'s cite is 52db:1b30-1b56 then 177e:13d2. Repo tests: `test_queen_fight.c` (`test_flight`: the waits, the RandSeed draws, delay 0, the clamp with the screen; `test_flight_place`: the pixel place and the restore; `test_attack_missile`: a sling stone flies, then the strike). Not done: the archers' box check (a `melee` variant with MINOTAURs, not built; optional). `altq_missile` compares at effect 0x69 (148f:077f, the strike after the flight; `docs/checks.md`).

Part 18b3 (`dqk-auto-b3`): the first fight plays to its end under Auto (`--combat auto`, part 18a's Alt-Q). The 30th round is the round limit (DS:ae4c + 1 >= DS:b45a: DS:b45a is 30 from round 16) with the sides [6, 1] (SHARKMAN 1 got away in round 16), so no continue question is asked (DS:b7f3 stays 1). The first key wait is the results' ("THE PARTY HAS WON", 0 experience points, no treasure: mode 6, flags 1 0 0 0 0 0, standing 1, fled 0, monsters 1, share 0, pool 0 0 0, the six records and the variables as the original's), and Return gives the adventure menu (mode 4, RandSeed unchanged). eclplay stops at the results' wait (`(out of keys in block 1 at 8030)`, with `--state`, `--records` and `--screen`) and at the menu after one more Return (8031). `dqk_fight`'s `auto` flow checks all of it (see Checks against the original).

Part 27b (`dqk-effects-dispatch`): the effects' event lists (`148f:0512`, the 24 cases) are data in `rules_dark_queen_magic.c` (`cok_dark_queen_event_lists`), with the shared ids 0x15, 0x2d, 0x2e and 0x31 (Prayer in 6 squares). Event 6 runs 02ed (magic resistance: a holder with MR at +0xcc rolls whenever an effect is pending or the damage is magic, at the caster level of `177e:1900`, ported in part 36e) and 2a6d after its list (the record's +0xc8 clears the damage and the effect). 0369's 0xd4 handler gets the selected record. `148f:017d` is `cok_effects_remove`: the ids FRIENDLY 0x0e, ENLARGED 0x0c and STRENGTH 0x26 are named, and the stat recompute for 0x0e, 0x0c, 0x26 and 0x44 runs `148f:1dfc` (see below). `19c2` adds nothing for id 0 and stops cited past the 400-node pool (DS:bd51). The timers (`1396:019f`, dark_queen.c's `pass_time`) walk the whole list with the flags DS:a260 (a camp scan from index 2 to the party size + 1), remove each node the step runs out through `017d` and go on from the next node as read before the removal (part 53a, `timer_ends`; below), and stop cited at `5e22:0065` for 0xc4 outside modes 5, 3, 0 and 10. The battle's end removes the eighteen 75cc:0593 effects from each record (`017d`). The set-up's event 8 (`59c7:1eb9`) and the battle's start (event 0x18) run two handlers, ported (`effect.c`): 0x64 (`78e4:14d1`, Caergoth's dragons: every record on the other side of status 0 below level 7 without 0x78 or 0x5c "is terrified", 0x78 with flag 1, no saving throw) and 0xc3 (`78e4:4949`, 170e's GORGONs: the holder gets one 0xcb, 255 minutes, value 4), and 0x69 (`78e4:1aa2`, a ranger's damage: a target within a square of creature flag 0 bit 3 takes the holder's ranger level more on the word, the distance called first; `h_queen_ranger`, repo test `test_ranger`; the auto flow agrees to round 15, where it runs and the add does not apply). The chains are compared with the original's by `dqk_fight.py`'s flows (`--effects`, see DEVELOPERS.md) and the `timer` flow (ECL_CLOCK 1 2 over rewritten nodes and record bytes, `dqk_modify.modified`: the records of members 4 and 5 after ten minutes agree too). Repo tests: `test_effect.c` (`test_dark_queen`), `test_dark_queen.c` (`test_timer_walk`: a removal that removes the next node, and one that removes the kept node).

The racial effects (`dqk-spells-a0`): 0x5c (`78e4:1334`: the cancel of 0x6f, `COK_FX_CANCEL`, value 0x6f), 0x5e (`78e4:1355`: a saving throw of type 0, 2 or 4 gains the constitution's bonus, 1 at 4-6 up to 5 at 18-20, `COK_FX_CONSTITUTION_SAVE`; any other constitution stops, the original adding an unset local) and 0x5f (`78e4:13df`: a d100 of 90 or less cancels 0x0b and 0x35, `COK_FX_RESIST_CHARM_90`). The routines are Death Knights' (`504d:2162`, `21bd`, `223d`), but Dark Queen's tests the removing flag first and does nothing then; the shared handlers do not, and the racial nodes are made with the flag 0 (`queen_create.c`, `148f:19c2`), so they never run removing. ASLEEP is 0x35 (`cok_dark_queen_effect_ids`, as in Champions). Repo test `test_dark_queen.c` (`test_racial_effects`, the effect table and names checks).

Part 28a (`dqk-cast-a`): the spell picker Cast uses, `queen_spells.c`'s `queen_spell_pick` (`849a:2080` for kind 0 in mode 1; the other kinds and modes came with later parts, and kind 7 stays a stop). The list is the memorised spells (`+0xce`, the 0x89 bytes, each below 0x80) the character may cast (`queen_spell_usable`, `849a:0031`: the spell's kind word and level from `DS:27e9`, the class levels and wisdom or intelligence; kind 2's human-with-armour exception in the battle, the scroll's class 6 test unused by Cast), sorted by level (`849a:05cc`: a spell goes after its own level's spells, the same spell adds " (n)" for n above one). Each level's heading (`cok_dark_queen_spell_levels`, light red) comes before its first spell (`849a:0b39`'s tail): a heading is no one's choice, so the keys (Up, Down, Home, End, PgUp, PgDn) and a click skip it, and the list starts on the first spell. The title is `NAME's` and "Spells in Memory" at the name's length plus 4 on row 1 (the full window in the battle, the title window otherwise: `849a:2080`); the bar "Cast Exit" under the prompt "Choose Spell:" (`849a:019c`, rows 5 to 0x15). Cast (or Return) gives the current spell's id, Exit or Escape 0, the keys running out -1, and nothing is drawn with no memorised spell (0). The Cast command is part 28c (`queen_cast_command`, below). Within a level the memorised order is kept. The armour is the readied armour slot (`slots[2]`, `+0x14`).

Part 28b (`dqk-cast-b`): the spell engine in `queen_cast.c`, with the flash (`dark_queen.c`'s `arena_flash`, `51c2:0731`, its stop gone). The caster level (`177e:1900`, `queen_caster_level`, on the selected record): the non-caster's 6 (class 0 and 5 at 0, class 4 below 8, class 1 below 9), kind 0 and 3 the larger of classes 0 and 1 (signed), kind 1 class 4 less 7 (below 0 is 0), kind 2 class 5 with the moon of the magic order (`COK_VAR_MOONS`, element order - 1: phase 0 takes one off, 2 adds one above class 5 of 5, an order past 3 stops, the moons' days being read there), never below class 4 less 8, kind 4 12; a kind above 4 (the reversed cleric spells' word 0xff) leaves the level unset unless an item gives 6: what the stack then holds is part 53a's, below, and `queen_spell_level` and `queen_caster_level` stop (the magic resistance hook gives 44 there, part 52d); an item gives 6 unless the kind is 4; the cap (`capped`) is 0x1f, compared signed. The range (`849a:0f34`, `queen_spell_range`): the base at +3 plus the level times +4 (an item: 4 times 6 plus the base), the spell 0x7d a quarter, 0 with a targeting byte is 1, 0xff (a touch) is 1. The duration (`849a:101b`, `queen_spell_duration`): 0x1a 0x0ec4, 0x79 1d4 + 1, 0x7a 0x5a0, 0x7f and 0x82 5d4, 0x80 1d4 * 10 + 40, else the level times +6 plus +5. The apply (`849a:10f9`, `queen_spell_apply`, over `spell_targets` and the count): the damage type is the amount's type (0 for none, kept for a count of 0); the level (value, or the capped caster level); a save word at +0xa stops at `148f:1886` (saved already by status 10 or effect 0x96 with spell 0x37, as the original), a touch (+3 of the cast spell 0xff) stops at `849a:10f9 touch`, cited, before the damage; the damage (`148f:2214`, `queen_cast_damage`: event 6, then the save (1 none, 2 half, signed) or event 0x14, the "takes N points of damage " text with the type's source ("from Fire", "from Cold", "from Electricity", "from Acid" (0x100: a word's value, which the byte type cannot hold, so never matched), else "from Magic" where the type has no bits but 8), the panel, the flash (kind 0), `177e:17a0` (`cok_combat_damage`), the caster's may-cast cleared and "lost a spell" with its wait, forgotten and the turn ended, then a dead target says "Goes Down" (" and is Dying" for status 5, "is killed" for 6-8, neither when creature flags 1 have bit 8) on row cursor + 1 without a wait, its battle effects go (`cok_combat_battle_only`), event 0x0d, the death (`cok_arena_kill`) unless status 10 (else the speed's wait, `1a62:0960`); outside combat the damage stops, cited (`148f:2214 outside combat`). The heal (`148f:25f7` through `cok_effects_heal`, the guard 0xd7 honoured) and its text (`177e:187a`: "is fully healed" at hit points = maximum, else "is partially healed", row 10 with its wait; outside combat stops, `5e22:0065`). Cure Light Wounds (`7fd8:00f8`, `queen_cure_light`: a d8 bonus first for a caster of deity 4, then the heal's d8) and Magic Missile (`7fd8:050a`, `queen_magic_missile`: the level plus one, halved, that many d4 plus the count, the spell's apply with type 8 and no text). `queen_spell_handler` is the table of the ported ids (CLW 0x03, MM 0x0f) that the cast takes before `rules_dark_queen_magic.c`'s unported entries (the cast itself, the targets and the flight are part 28c). Done since (parts 16-18, 28-33): the saving throw (`148f:1886`), the touch's hit roll (`148f:1771`), and the other spells' handlers (`7fd8:xxxx`). The words are DS strings checked in `test_dark_queen.c` against `build/DQK_FULL.EXE`. Repo tests: `test_queen_fight.c` (`test_caster_level`, `test_spell_range`, `test_spell_duration`, `test_magic_missile`, `test_cure_light`, `test_spell_apply`, `test_spell_damage`, `test_flash_draws`), `test_dark_queen.c` (`test_yell`, now through the flash; the words).

Part 46c (`dqk-46c-cast`): the camp's cast. The Magic menu's Cast and the commands' Cast (`6fea:048c`-`049a`: no member selected is a cited stop, the original reads the status through NULL; a status word not 0 does nothing, else the picker) are `queen_cast_menu` (`7070:0688`): the list (the memorised spells that may be cast, its index kept), then the cast (`849a:145b`, outside a battle: "casts" unless an item; a spell with no word +8 says "Can't be cast here..." and asks "Lose it? ", Yes forgetting it; the targets `849a:135e` by the word +8: self, the picker "Cast Spell on whom" (its answer the last pick, shared with View and Trade; the port forgets it at a new game and a load, where the original keeps `DS:c3eb`, cleared only at the program's start, `6478:074d`), or the party), then the handler, the list again and "has no spells memorized" when nothing is left. The touch of 0x50 outside a battle takes the caster's party member as the attacker. Heal (`7fd8:0e9f`) runs out of combat, and Cure Disease (`7fd8:1044`, 0x27 and 0x6a) is a handler (`cure_disease`, "is cured"). The seven spells that had no handler (Friends 0x0e, Slow Poison 0x1a, Strength 0x23, Neutralize Poison 0x43 and 0x6b, Raise Dead 0x4b, Restoration 0x66, Resurrection 0x69) were still cited stops here: part 46d, below. The `cast`, `heal` and `command` flows of `dqk_magic.py` agree with the original (2026-12-23; see [checks](checks.md)).

Part 46d (`dqk-46d-raise`): the camp's spells with no handler, the seven of part 46c's list. The routines are in `queen_band_c.c` as one block (`raise_`): Friends (`7fd8:04cd`: 2d4 charisma, the selected member's charisma recomputed), Slow Poison (`0778`: a poisoned one, even dead, is up at 1 hit point with 0x16 for 3780 minutes and the damage 0x0f for ten; when 0x16 runs out in a rest nobody dies, the 0x37 staying: `78e4:0337` does nothing on a removal, measured), Strength (`0c83`: the die by class, 1d4 a mage, 1d6 a cleric or thief, 1d8 a fighter-type, the last one counting; effect 0x26 with die + 100, nothing said; a die of 1 reads back as 18/100), Neutralize Poison (`1e5d`, both ids: the poison's three effects gone with the curing flag, "is unpoisoned" or "is unaffected"), Raise Dead (`219f`: a dead or animated member with a base constitution above 0 who is no elf (races 0 and 1) is raised at 1 hit point, constitution less one), Resurrection (`2f60`: a dead one, at the most hit points, constitution kept) and Restoration (`2ccc`: one drained level back with no status test and nothing said; the least experience need takes the level, the experience becomes the undrained one when one level was lost and it was below, and the maximum gains the undrained difference over the levels lost, less the constitution's term divided by the classes (a constitution under 3 or over 19 is an undefined stop: `177e:20ce` leaves its local unset); the original's experience can fall, to the new level's need). None of them draws the party's row. The temple's cures came in part 51b: its Raise Dead and Restoration need a question, and then a dispatch of 0x4b or 0x66 to these handlers (a later part's), its Neutralize Poison is a copy of its own. The repo tests cover each branch (`test_queen_fight.c`, camp mode 2); the `raise` flow of `dqk_magic.py` agrees with the original at each of its 26 steps (one fixture of dead, poisoned and drained members, eclplay's `--seed 3`; 2026-12-23), and `restore` for Restoration's other cases. Not measured: Neutralize by a ranger (0x6b, the same routine), Raise Dead from a constitution of 20 or more (its own routine, 0x3e), and the texts' screens while they are said (the draws and the ends were).

Part 47a (`dqk-47a-fix`): the camp's Fix (`7070:2ad0`, `queen_camp_fix` in `queen_camp.c`). Nothing happens where variable 2 is set or no hit points are missing. It counts what the able members could memorise in a day (`1f81`: the spells a day of the cures they know; the memorised spells are neither read nor used), rests for the longest member's healing spells (`2202`; `queen_rest`, learning off), shortened where the estimate is over the hit points missing, rolls those spells' dice into the pool, which keeps the estimate (`2103`), cures each member (`2638`: Restoration, Heal, Stone to Flesh, the poison, the dead, the curse, the sight) and then gives the pool out (`259d`). Then it counts the needs (`1e31`; the dead and the drained are not counted, `1e8c`, `1ea0`), adds the slots again (`239c`), rests for the cures needed and cures again, with no healing. Restoration is dispatched to part 46d's handler, and its count is lowered by moving the pointer (`266a`), so that one a day can give several levels back; the walk ends at the count of the dead (bp-0x1c, always 0) at the latest. Fix raises and resurrects by its own code, not by part 46d's: 1 hit point, the constitution kept by Resurrection; Raise Dead takes a point of the current constitution and a share of the most hit points. A member cured by Heal is passed over by the sight in that pass (`2a5a`: it can still be blind, as two lasting blindnesses are two effects), and the sight goes to the selected member. The green fire's burn (`78e4:445c`) is skipped while DS:b7fb is set (`queen_camp_fix_resting`, part 45c's effect): Fix's rests do not burn. A Restoration's undefined cases and a sight with no member selected (`2a92`) are stops. The repo tests cover each branch (`test_dark_queen.c`, the `test_fix_*` tests); the mutants of the cures, the pool, the walk and the rests were each caught and restored (2026-12-24). The flows `fix` (two Fix; the first rest, the cures, the second rest and the healing of the fixture `fix`), `fixlevels` (Restoration and Resurrection, the fixture `fixlevels`), `fixbroken` (eclplay's `--seed 3`: the first rest interrupted) and `fixlate` (`--seed 16`: the second) of `dqk_rest.py` agree with the original (2026-12-24); the mutants of the green fire's skip, the walk's step and the selected member each made a flow differ.

Part 50a (`dqk-50a-use`): Use an item, the Items menu's Use (`use_item` in `queen_view.c`). A readied item is used: a scroll (0x27, 0x28, 0x49) by its spells, listed on "Spells on Scroll" (`queen_scroll_pick`, `queen_spells.c`'s kind 2: the scroll's spells, as the picker lists them, the marked ones too; a cleric's scroll is listed); a charged item (+0x37 a spell, +0x38 below 0x80) by its spell, mapped in `use_mapped` (0x39 to 0x7f Speed, 0x3b 0x80 Giant Strength, 0x3c 0x81, 0x3d 0x82, 0x3e 0x83 Healing, 0x3f 0x84 Youth, 0x40 0x85, 0x41 0x86 Wand, 0x5f 0x87, 0x61 0x88, 0x63 0x89 Extra Healing; any other id as it is). A readied item that is not a scroll and has no spell, or a worn power, says nothing. 0x40 with variable 0x3c set says "Nothing Happens" (one draw). Otherwise the item's name is said ("uses an item"), the spell is cast by `queen_cast`, and a battle's turn ends where the spell's word 0x0f is set. A scroll's spell with no mage or cleric level says "oops!" unless a thief above 9 rolls d100 of 75 or less. The use up: a scroll's count (+0x29) is one less, the scroll removed below 0x64 (`queen_scroll_use_up`); a charged item's count (+0x35) above 1 is one less, else its charges (+0x36) one less, the item removed at 0 (charges 0 is kept, as the original does). A used item ends the battle's Items menu. In camp a combat-only item says "That item" and "Is a combat-only item...", then "Use it? " (`queen_camp_yes_no`): Yes uses one charge or count, No keeps it. The potions and the wand, in `queen_band_c.c` (`use_speed`, `use_giant_strength`, `use_heal`, `use_youth`, `use_wand`): Speed 0x7f cures effect 0x2a, else "is Speedy"; Giant Strength 0x80 raises the first target's strength to 21 ("is stronger") with effect 0x71 for 1d4 * 10 + 40 minutes, value 121 (a strength not raised, a base of 21 and up, says nothing and adds the same effect: the original's value is then an unset local, `7fd8:1cdd`); Healing 0x83 and Extra Healing 0x89 heal 2d4 + 2 hit points, "is Healed" where the heal reports one; the original says "is Healed" even at full hit points (`148f:25f7` sets its result on every path not guarded or blocked by a status, flag 0), and the port follows it; Youth 0x84 takes 1d4 + 1 from the selected member's age, to 18 ("is now 18 years old") when below 18, else "becomes younger"; the Wand 0x86 is 2d4 + 2 of type 8 with no text. Repo tests: `test_dark_queen.c`'s `test_use_*`, with mutants of the charges, the map, the oops, the refusal, the age floor and the heal's text each caught. The flows `use` (13 steps: the potions, the wand, the Javelin, the combat-only items in camp, CINDER's items) and `scroll` (6 steps: the picker, the unread scroll, the cleric's scroll, Globe, the list with a thief of 11, the d100 of 62 reads Slow) of `dqk_magic.py` agree with the original at every step (2026-12-24), items compared at each step. The item used up is the one used whatever its own cast did to the list (`c->held`): Spiritual Hammer adds an item, Dispel Magic can take the hammer away.

Part 50b (`dqk-50b-powers`): the battle's Use and the powers of readied items. In a battle, Use (`queen_view_items`, the Items menu's Use in `5045:09a7`) ends the turn when an item is used, as View's Items does in a battle (`items_tail`, `0b04`). The power an item has when readied or unreadied (`86b8:16f7`, `power_change`, called by Rdy `86b8:1965` and, through `queen_item_put_by`, by Modify's opening and by the levels' put-by (`8bcc:0a0b`, `queen_levels.c`)): power 0 with the cursed Eyes (0x8c) readied casts its gaze as the item's Use does (`power_gaze`: the holder set for the cast and put back, "Item:" and the name on row 23, no redraw for a computer's member); power 1 (the Ring of Wizardry) doubles the mage's level-5 spells a day in +0x17d on (`queen_mage_fifth_spells`: the table by the level, clamped to 1 to 0x1d; 2n), and off sets +0x17d to n and clears the kind-2 level-5 spells above n (a marked one, bit 7 set, is neither counted nor cleared: the original's rows for 0x80 to 0xff are none of that kind and level); powers 3 and 5 (the Gauntlets, the Girdle) recompute the strength (`cok_effects_ability`, stat 0); power 9 off takes effect 0x17 off. The others do nothing. DS:bd91, which the gaze sets to 1, is not ported (decision 1 of DARK-QUEEN.md).

Part 48a (`dqk-48a-levels`): the spell a mage learns when trained (`849a:2080` in kind 4, mode 4: the list of the
mages' spells of the levels with spells a day, not known, Escape asking again; `queen_spell_list` in `queen_spells.c`,
DS:1728's two lists in `data_dark_queen.c`), and PROGRAM 3's level drain of the selected member (`queen_level_drain`
in `queen_effect.c`; `dark_queen.c`'s PROGRAM 3 no longer stops). The moon of a drained mage is var 0x1f9 + order.
Outside a battle a member with no level left is drained too: "gets drained", experience 0x40000000, a base hit point less, "dies
from draining" again; in a battle too (`dqk_fight`'s flow `rare`). Checked by `dqk_levels.py` (see `docs/checks.md`).

Part 40a (`dqk-40a-shop`): the shop's session, in `queen_shop.c` (`queen_stock` for STOCK TREASURE, `6c70:335e`; `shop` for the menu; `shop_buy`; `queen_shop_for_test` runs the shop alone). STOCK takes the stock list 1-9 (`shop_runs`; 0xff is a random scroll, `cok_dark_queen_random_scroll`) and puts each item at the head of the pool's items, its bits (`item[0x33] &= 0xf8`) cleared first; the monsters are cleared before the stock (`cok_monster_clear`, which frees the pool) and again after a shop that is left, and the shop clears the pool's coins when it opens. Each row's price is its value (+0x2e) times the count and the factor in var 0x28 (`cok_shop_price`); a value of 0 is written to the pool's item as 1, the price is not. The rows are the menu's list "items : " with Buy and Exit; Buy takes the item from the selected member's steel first, then from the pool's steel ("not enough money." when the two cannot pay), and says "buys" the item; the funds ("Personal funds", "Pooled funds") show above the list. The menu is Buy, View, Pool, Take, Share, Appraise and Exit: Take and Share show only with money in the pool, Appraise is part 41a's (below), Exit with money left asks, Yes goes back to the menu and No leaves. The shop's screen is mode 1 (`177e:1b08`): the adventure frame, the picture (record 1 at cell 3, 3, when one is loaded), the party's list and the status line. Take's counted item to a member with no items is ported (see Take above). The temple's View and Heal end with the screen as it was, so the picture comes back as it does in the original. Checked by `dqk_stock.py` (`buy`, `wide`, `scrolls`, see `docs/checks.md`).

Part 41a (`dqk-41a-sell`): Appraise, Sell and Id, in `queen_shop.c`. Appraise (`74b9:097c`, from the shop's menu, the screen drawn again after it) values the selected member's gems (coin 5, +0x4e) and jewelry (coin 6, +0x50): a gem is one d100 (1-25 5, 26-50 25, 51-70 50, 71-90 250, 91-99 500, 100 2500); a jewel is a d100 that picks a range, then `cok_tp_random` on its base (1-10 50+450, 11-20 100+500, 21-40 150+750, 41-50 250+1500, 51-70 500+2500, 71-90 1000+3000, 91-100 1000+5000; Champions' and Death Knights' 41-50 is 1250, `shop.c` cannot be used). Each piece is shown on row 12 and then sold (its steel to the member, the overload's rest to the pool, "Overloaded. Money will be put in Pool.") or, with "Sell Keep" (only where one more would not overload and the member has under 16 items), kept: a new item after the member's items (type 0x2f, kind 0x7a Gem or 0x7b Jewelry, weight 1, twice the value), except that a member with no items keeps a gem and loses a kept jewel (`10e6` links it to a local; measured). Escape at Appraise is Exit, at the piece it sells. The member's stats are recomputed after every pass. Sell (`771f:0be4`, from Items after `may_lose`, so a readied item or a marked scroll kept is not sold) prices the item at its value's half, times its count unless it is a bundle (0x49), as a word; above 0 it offers "I'll give you N steel pieces for your NAME" with "Will you sell it?" (one, or a bundle) or "them?", else "worthless" with "Shall I dispose of it for you?" or "discard them?". Yes gives the message ("Sold!", "I will give it to one of my sons.", "Very well.<tab>I'll take them."), removes the item (the member's weight still counts it until the menu's recompute), and pays the member through the overload test (`sell_give`). Id (`771f:0e61`, no `may_lose`) takes 20 steel: the member's steel first, then the member's and the pool's together (a bundle is "Fool! You must remove them from the bundle first!"); the money is paid before the item is looked at, so it is gone when nothing is new ("I can't tell anything new about your NAME"); else the unknown bits (+0x33 bits 0-2) are cleared and "It looks like some sort of NAME" says so. "Not Enough Money" waits and keeps the money. Both questions pass `game->picture_shown`. Neither draws the Items heading again: a changed item count (`86b8:16a5`) or an item identified only has the list's rows drawn again, which the port always does. The counts of Appraise, the sheet's coins and encumbrance and the lists of coins (Trade, Drop) are printed as signed words (`2093:01c3`, `1df9:0057`). Checked by `dqk_stock.py` (`appraise`, `sell`, `identify`, see `docs/checks.md`) and the repo tests `test_dark_queen_appraise` (`test_monster.c`) and `test_sell_*`, `test_identify_*` and `test_sheet_signed_words` (`test_dark_queen.c`).

Part 50c (`dqk-50c-aging`): the aging report at a battle's end (`5045:012f`, `cok_dark_queen_aging_report` in `dark_queen.c`). The drawing's `aging_report` hook runs it from `rounds()` where the battle's aging was a stop before (Champions' and Death Knights' have no drawing hook and run `cok_train_aging`). Each record that is not at status 6 or more and not past the party is looked at: over its race's limit (`DS:58d8`: 1600, 1600, 325, 525, 525, 199, 120; race 7, the NPCs' and monsters', reads 29477, so it is never old) it dies of age, and 10 years short of the limit it is very old ("who is looking very old", said with its wait). The very-old value carries from the member before, so the first member over the limit says it too (the original never sets the value there: the stack holds 0x07, or 0x2f after a round, but an interrupt just before the call can leave a 0, in 7 of 61,527 ends of a won round measured, and then the original does not say it; the port always does). A dying member gets "the strain of the last battle has worn heavily on NAME." and "he" or "she" with "breathes deeply one last time and crumples to the ground." (the original has no space after "he" or "she"), its kill (status 8, inactive, 0 hit points, "dies from age", `cok_combat_kill`), and the witnesses' text: the active members with status 0 and side 0 (none: "Sadly, no party member witnesses the passing of the champion."; one: "NAME weeps at the loss of such a venerable companion."; more: "The remaining party members are overcome with grief as they search NAME's body for valuables.", NAME the last witness). The flag `effects.aging` (`DS:bce7`) is cleared at the end, and by a new game. **Known difference, decided by the user (2026-12-24): after a death from age the original crashes.** The witness text is copied into a 42-byte buffer with no limit (`10d7:2564`) and overwrites the return address `5045:0446`, so in six measured runs the game hung or stopped with "Error: 17" after the last key press. The port goes on: the member stays dead (status 8) and the battle ends normally, with its results and treasure.

Part 52c (`dqk-52c-script`): the script's DAMAGE (`6c70:22ac`-`260e`) and SPELL (`6c70:260f`), in `queen_script.c`
(`queen_script_damage`, `queen_script_spell`). DAMAGE rolls its amount first (the sum of `count` draws of random(sides)+1,
and op4, as a word), then the target. For the whole party and for a random member a failed save takes half and a made one
nothing, or all with 0x10; for the selected member a failed one takes all and a made one nothing, or half with 0x10 (all
measured). The one-member hurt (`6c70:1550`) says "dies." when hit points + 10 are below the amount, else "is hit FOR n
points of Damage.", both signed; its damage (`177e:17a0`) runs no effect's event: only the save (event 0x0c) and the blow
(0x10) do. Without 0x80 op1 counts blows, each with its member's draw, its attack and a new amount. With no active member
left the tail sets DS:b7a7 (not the shared `game->party_killed`) and halts the run, shows the three lines for 3 s, and the
menu of part 52b or main follows. SPELL finds the first active member with the byte among its memorized spells (`+0xce`,
raw) and stores the index and the position. ADD NPC is the shared `add_npc`: with eight in the party nobody joins, but
+0x9b is written to the selected member all the same. The flows of `dqk_script` agree with the original.

Part 28c (`dqk-cast-c`): the Cast command (`52db:2543`, `queen_cast.c`'s `queen_cast_command`): the picker (`queen_spell_pick` with the selected record; -1 for keys out or another mode's stop), the camp-only (the word at +0x0f 0: "Camp Only Spell") and underwater (var 0x3c with 0x4a, 0x09, 0x2f, 0x76, 0x73 or 0x7c: "That has no effect underwater!") refusals on the bar, the arena again unless redrawn, then the time (+0x11 / 3): 0 casts at once (`queen_cast`), and the turn ends whatever it gave; else "Begins Casting" (row 10, with its wait), the spell kept, the initiative less the time (floor 1), the caster moved up the turn list past a higher initiative, a tie decided by the 1d2, and `turn_index` less one. The cast (`849a:145b`, `queen_cast`): the announce unless an item ("Casts a Spell" with its wait, the range line cleared, "Spell:NAME" on row 23); the targets (`52db:1f78`, `queen_targets`, by the spell's +7 kind: 0 the caster alone; 5 (Faerie Fire 0x4f, Charm 0x51) `several`, the allowance the caster's level for 0x4f or 2d4, the weights by the highest level (+0x91) or for 0x4f the size (+0x8a) less one, the computer's repeats counting the allowance down; 8 to 0x0e the area, picked as empty too, its radius by `area_radius`; 0x0f one target or the area by +7 >> 4; 1 to 4, 6 and 7 one-target picks (1 + (+7 & 3)): "Cannot target yourself" (0x17, 0x31) and "Already been targeted" are refused picks, and an Exit with no pick is done clear with the cell the caster's). Entry 0 alone is cleared; a stale entry past the count is kept. Exit at the Aim asks "Abort Spell": Yes gives "Spell Aborted" and the spell marked (not done); No aims again (the computer's `ai` aborts without asking; its aim is part 29b's). A done cast flies (`flight`: the missile's frames (slot 0x13, 0x20 for the Fireball family), the arc to the spell's cell (`cok_combat_in_arc`: the first facing whose quarter holds it), the Fireball family's picture by direction (`51c2:0fc8`, `queen_direction_picture`, part 31a) with one frame, the pose and sound (3; 9 for 0x33; 0xc for 0x2f), `cok_arena_missile` with 4 frames (1 for the Fireball family) and delay 0x1e (none to its own cell), the spell's burst (`51c2:0def`, `queen_burst`, part 31a, by the spell), the caster's visible pose again), then the reveal, the forget unless an item, and the dispatch (`handle_spell`: `queen_spell_handler`, CLW 0x03 and MM 0x0f, then 849a:000c; any other id stops "not yet ported: ... (dqk 7fd8:xxxx)" after the forget, as the original stands at 21b5). The spell's handler is cited where not ported (the flight's pictures and bursts are ported, part 31a), a cast outside a battle (`849a:145b`, camp, part 46). The pending cast at the party's turn (`5045:08e3`, the first block of `queen_commands`) is reached from a battle: `command.c`'s `cok_combat_commands` routes Dark Queen to `queen_commands` before its own pending cast (the COK branch and Death Knights' routing are where they were), and the descriptor's `spell_unported` is NULL, so `round.c` does not stop. The computer's pending cast is part 29a's (`queen_computer`, `5bb8:0170`). The `cast` flow of `dqk_fight.py` (checks.md) checks the list, Magic Missile, Cure Light Wounds and the abort against the original. Aim's Manual on an empty cell (C1, `queen_aim.c`): the tail's redraw and cell are `queen_cell_of`'s (the first combatant 1 to the count with no record, else combatant 0: `5837:0b79`), not the picked record's, so `next_target` gives a listed record again, as the original's `3465(0)` does.

Part 29a (`dqk-ai-cast-a`): the computer's spell choice (`5bb8:0306`, `queen_spell_choice`, `queen_ai.c`): the prefix (fleeing, var 0x02, may_cast, a monster with Magic off) as above, then `queen_best_spell` (`5bb8:1b1e`): the memorised bytes at +0xce (0x89 bytes, nonzero and below 0x80; a camp-only spell, +0x0f 0, is not listed) sorted by priority (+0x12), the later slot first among equals (`1a07`, `sort_spells`), walked (`19b0`, `next_candidate`) to the first spell that `queen_spell_worth` (`52db:4789`) gives above 0. The side is the caster's word +0x66, or the other side where the spell's allies word (+0x13) is set; kind 0 (+7 0) is the caster alone, else the combatants listed around the caster within the range (`cok_combat_list`, nearest first) until one is worth something. `queen_target_worth` (`52db:42cc`, exported for part 29b): -40 for the other side; else the spell's test by id (the table of 42cc's compare chain, the default being the spell's effect not held), 4 where it holds, then cut to 0 by the globe (0x39 below level 5, 0x3f below 4) and graded by magic resistance above 0x28 (3 at 0x29, 2 at 0x47, 1 at 0x65, 0 above 0x82; the grade overwrites an earlier 0). The dice: p is the class levels 2, 3, 4 and 1 summed as bytes and shifted two (70 levels give 24); a d100 at or below p casts nothing (one draw); a d5 above the spell's priority (+0x12) casts nothing (two draws); else `queen_cast_command` (`52db:2543`, redrawn), whose done ends the turn. The pending cast (`5bb8:0170`): `queen_cast` with the computer's ai, the spell still kept in `cr->spell` while it casts (the original's 0170 does not clear it first), then the turn ends (`cok_combat_end_turn` clears it). The caster is the selected record (`vm.character`): the choice and the pending cast set it to the computer's record and put it back (the turn sets it too, `round.c:941`). The computer's aim (part 29b, `queen_cast.c`: `pick`'s computer branch, `computer_pick` (`52db:1d42`: the pick of a target on the spell's side by `cok_combat_pick_target_side`, its allies test from the spell's word +0x13, then the target's worth above 0 by `queen_target_worth` on `queen_spell_side`, the shared side rule) and `area_aim` (`52db:48aa`: the sums of the worth, words, over the listed boxes round the caster or her target, reach clamped to 0x12, the half widths of DS:5a50, the cell with the most, a tie of positive sums drawn at 25 in 100 before the bounds test, the caster's cell seen from the cell (`5d71:0328` from the cell: its terrain gives the eye) within the range); not the player's Aim. Repo tests: `test_queen_ai.c` (`test_best_spell_order`, `test_spell_choice_dice`, `test_target_worth`, `test_spell_worth`, `test_pending_cast`, and part 29b's `test_computer_aim_allies`, `test_computer_aim_area`, `test_computer_aim_negative`, `test_computer_aim_edges`, `test_computer_aim_reach`, `test_computer_aim_radius`, `test_computer_aim_centre`, `test_computer_aim_sight`, `test_computer_aim_asymmetric`, `test_computer_aim_inactive`, `test_computer_aim_word_sums`, `test_computer_aim_far_edges`, `test_computer_aim_sight_range`, `test_computer_aim_forced`, `test_computer_aim_line`, `test_computer_aim_silence`); `dqk_fight`'s `cast_auto` and `cast_auto_area` (checks.md; part 31f: the computer's area cast of Delayed Blast Fireball, its burst against the original's tail). The monsters of the flows checked (SHARKMAN, GORGON, ZOMBIE, MINOTAUR) have no memorised bytes in any recorded state, so the choice draws nothing for them.

Part 30a (`dqk-spells-a1a`): the apply's saving throw and touch (`849a:10f9`, `queen_spell_apply`, `queen_cast.c`). `queen_save` (`148f:1886`, exported in `queen.h` for the effects bands) rolls d20 (one draw): a holder of 0x76 rolls 1; a 1 fails and a 20 saves, both with no event 0x0c; else a mage (class 5 above 0 and an order above 0, both unsigned) gets -1 when the byte of var 0x1f9 + order is 0 and +1 when it is 2 (orders 1-3 read `COK_VAR_MOONS`, 4-6 `COK_VAR_MOON_DAYS`; past 6 stops, cited); the roll is d20 plus the save bonus (+0xcb, signed) plus the bonus; the type (the spell's +0xc word) is set for the event 0x0c on a copy of the target (a swap there is read back); and the save is made when the record's saving throw of that type (+0x8b + type, unbounded within the record) is at most the roll. The apply's save: status word 10 saves with no roll, effect 0x96 with spell 0x37 saves, and a spell with a save word at +0xa calls `queen_save` otherwise. The touch (+3 0xff): each target's stats are recomputed (`177e:0be2`, `cok_character_stats`, an error undefined), event 0x0b runs on its slot (`cok_effects_dispatch_at`), then the hit roll (`148f:1771`, `cok_combat_hit`) of the caster (the combatant of `vm.character`, none undefined) against the target's armour class read after the event; a miss zeroes the amount for this and every later target and saves this one. Each use reads the target again and each pass the count. Not done: the other handlers (bands b-d); the plain applies are part 30a1b. Repo tests: `test_queen_fight.c` (`test_queen_save`, `test_spell_apply`, `test_spell_touch`, and `test_spell_touch_slot`: no ported Dark Queen handler swaps a slot, so a copy of the rules puts a test hook on event 0x0b that swaps the slot or cuts the count).

Part 30a1b (`dqk-spells-a1b`): the plain applies, 7fd8's 21 routines and 38 ids, each `849a:10f9(spell, 0, 0, 0, 0, DS:text)` (plain.txt): `queen_cast.c`'s `plain_table` gives each id its text and the DS offset its routine pushes (`queen_plain_text`), and `queen_spell_handler` returns the one plain handler for them, which applies the spell being cast (`rolls.spell`) with that text (the apply of part 30a: saves, touch, the effect for its duration). The texts: "is affected" (879e: 0x05, 0x0b, 0x12, 0x16, 0x1d, 0x3c, 0x4d), "is protected" (87aa: 0x06, 0x07, 0x10, 0x11, 0x34, 0x35, 0x36, 0x39, 0x45, 0x58, 0x70, 0x77, 0x7a), "is cold-resistant" (87b7: 0x08), "is shielded" (882a: 0x13 Shield), "is fire resistant" (884b: 0x18), "is silenced" (885d: 0x19, 0x3b), "is invisible" (8869: 0x1e, 0x32, 0x50), "Knock-Knock" (8876: 0x1f), "is weakened" (8890: 0x21), "is blind" (88f2: 0x26), "has been cursed!" (8929: 0x2c), "is blinking" (893a: 0x2d), "is paralyzed" (8964: 0x82), "is toughened" (8a2b: 0x5a), and "" (879d: 0x64, 0x87, 0x88, which add the effect silently). The camp-only 0x12, 0x16 and 0x1f and the item ids 0x82, 0x87 and 0x88 are carried too (the same routines, reached with parts 46 and 50). 0x50 (Invisibility to Animals) is a touch castable in combat and camp: outside combat its touch's combatant is undefined here (148f:1771 is well defined in the original), not reachable before part 46's camp Cast. Spiritual Hammer (0x1c, 7fd8:08e3) came in band c. Repo tests: `test_dark_queen.c`'s magic ids (the words at each DS offset, each plain routine's bytes against its id's table entry: 38 ids, and the routines that are not plain have no text) and `test_queen_fight.c`'s `test_plain_apply` (the handler of each id, and Shield on the caster: its effect added, "is shielded"). The flow `band_a1` (checks.md) runs Silence at SHARKMAN 2 on the original.

Part 30b (`dqk-spells-a2`): the one-target damage and the heals (`queen_cast.c`, `queen_spell_handler`'s ids 0x04, 0x09, 0x40, 0x14, 0x42, 0x48, 0x3a, 0x47, 0x62 and 0x25), each in its routine's order. Cause Light (`7fd8:0162`, a touch): 1d8, damage from magic (type 8). Burning Hands (`01e6`, 0x09 and 0x40): underwater the bar says "That has no effect underwater!" (`queen_bar_message`, whose speed wait draws one at speed 0) and nothing else; else the uncapped caster level, from fire (type 9). Shocking Grasp (`0588`, a touch): 1d8 first, then the uncapped level added as a byte, from electricity (type 0x0c). Cause Serious (`1e31`): 2d8 + 1 from magic. Cause Critical (`20df`, a touch, save kind 1): 3d8 + 3 from magic. The damage goes through `queen_spell_apply` (the save and touch of part 30a). Cure Serious (`1c2e`): with no target nothing is rolled; a deity 4 caster's d8 first, then 2d8, the bonus and 1. Cure Critical (`2073`): the deity's bonus (d8 + 3, or 3) is read before the target test, then 3d8 and the bonus. The druid's Cure Light Wounds (`2c32`, 0x62): 1d8, the deity ignored. Each heal goes through `heal_first` (`148f:25f7` with flag 0, then "is fully healed" or "is partially healed"). Cure Blindness (`0ff6`, no target test): `queen_cure` (`148f:1bc6`) says "is Cured" (row 10, waited) and removes the first 0x21 on the target as `cok_effects_remove` does (its handler only if the effect asks for one), then "can see" is flashed (kind 1). The apply reads the caster level for every spell, so the kind-255 damage spells (Cause Light, Serious and Critical: the computer's) stop with a caster who has class levels, as the scope says; the repo tests use a non-caster. The words "is Cured" (DS:0117), "can see" (DS:88ea) and the underwater text (DS:87c9) are in `test_dark_queen.c`'s list. Repo tests: `test_queen_fight.c`'s `test_band_a2_damage`, `test_band_a2_heals` and `test_band_a2_cure`, and the id check of `test_plain_apply`. The flow `band_a2` (checks.md) runs Shocking Grasp on herself (the touch misses) and the druid's Cure Light Wounds at 0x32 on the original.

Part 30c (`dqk-spells-a3`): Bless, Curse, Prayer, Mirror Image, Dispel Evil and Fire Touch, in `queen_cast.c`'s `queen_spell_handler` (ids 0x01, 0x3e, 0x02, 0x2a, 0x20, 0x49, 0x76). `7fd8:0001` (`bless`) is Bless's and Curse's shared routine: each target whose word +0x66 is not the side is cleared (the whole word, compared as a word: the caster's side for Bless, the other for Curse, `1` where the caster's word is 0); Bless of spell 1 (not 0x3e) in a battle also clears a target of the side with an enemy within 1 (`cok_combat_enemies`, 51c2:0980); a NULL target is read through (undefined). The images flag is set first, before the clears, and then the apply gives the effect (1, 2) with "is Blessed" or "is Cursed". Prayer (`13b7`): the caster level (capped) plus 0x80 where bit 0 of the caster's +0x66 is set, effect 0x31 with "is praying". Mirror Image (`0957`): a d4 drawn first, then d << 5 | the capped level, effect 0x1c with "is duplicated". Dispel Evil (`210b`): effect 4 on the caster for the spell's duration with value 0 and no text (`cok_cast_add_effect`), then the apply: effect 0x20 with "is affected". Fire Touch (`36d6`): underwater (var 0x3c) the bar's "That has no effect underwater!" only; else the apply, effect 0x79 with "is covered in flame". The effects' handlers (0x01, 0x02, 0x1c, 0x20, 0x31, 0x79) are ported in parts 34-38. Repo tests: `test_queen_fight.c`'s `test_bless_curse`, `test_prayer`, `test_mirror_image`, `test_dispel_evil`, `test_fire_touch` (the mutants of the melee test, the side's word, the mode, the images flag, the d4 order and cap, the bits, the order of Dispel Evil's effects, Fire Touch's bar), and the DS words in `test_dark_queen.c`. The flow `band_a3` (checks.md) runs Detect Magic and Mirror Image on the original.

Part 31a (`dqk-spells-b1`): the flight's picture and bursts (`queen_cast.c`'s `flight`, `queen_direction_picture` (`51c2:0fc8`), `queen_burst` (`51c2:0def`); `dark_queen.c`'s `cok_dark_queen_burst_spark` (`51c2:00be`, the spark masked with nothing saved under it); the sine table DS:5976 in `data_dark_queen.c`'s `tables[]`), and the skeleton of `src/queen_area.c` (`queen_area_handler`, with the band b markers; parts 31b to 31e fill it). The Fireball family's flight (0x2f, 0x73, 0x4a, 0x85) takes its picture by the facing (odd: slot + 1, image 1 for 3 and 5, mirrored for 5 and 7; even: slot + dir % 4, image dir / 4; slot 0x14 kept) and one frame; the others 4. The bursts after the missile: 0x22 and 0x5b radius 1 (slots 0x1b and 0x1c); 0x2f, 0x73 and 0x85 radius 2 with var 0x22 0 or for the Necklace (0x85), else 3 (slot 0x19); 0x33 underwater radius 2 (slot 0x14, sound 9); 0x57 radius 2, 3 underwater (slot 0x1a). A burst is 3 * radius + 1 rings, ring i of 2i - 1 sparks, each at a random angle a of 180: x from the sine of a + 45, y from the sine of a, times i, plus 50, over 100 (C's truncation), plus the view's offset (3 cells off an edge of the view: byte adds); a spark within 9 cells of the centre draws a random frame of the four. The four frames are the ready, the ready mirrored, the attacking and the attacking mirrored (0005's calls, not 0053's). Part 31b (`dqk-spells-b2`): `queen_area.c`'s `queen_fireball` (`7fd8:1519`: Fireball 0x2f, Delayed Blast Fireball 0x73 with its level added to the dice before a save's half, the Necklace 0x85 with a d3 first and (2d + 1)d6; underwater the bar refuses, except Lightning's 0x33 whose area is band b3's), `flame_strike` (`2157`: 6d8 of fire, half on a save; underwater the bar) and `ice_storm` (`28fb`: 3d10 of magic once for every target, 1d10 underwater, no save). `band_b1` (dqk_fight) checks Delayed Blast Fireball at SHARKMAN 2 on the open ground to the turn's tail (part 31b): 119 draws past the menu (RandSeed ad10be81), and eclplay's turn mark 01 agrees on RandSeed, records, blocks, turn list and effect chains. Part 31d (`dqk-spells-b3`): `queen_area.c`'s `queen_bolt` (`7fd8:1772`, exported in `queen.h`: the bolt from the spell's cell away from the caster, 2 * len half-cells of walk, a straight step 2 and a diagonal 3, each segment charged at least 2; it hits its last cell's combatant once (`hit`, `7fd8:1a54`: type 4, halved on a save, the missile's slot 0x14), ends at another combatant, a cell costing more than 1 or the line's end, and steps back off the map; a wall in var 0x22 1 bounces it back toward the caster (doubled once with flag where the walk back is 8 or fewer), the first charge after a bounce wraps as a byte; on the open ground a wall is walked through; a line of zero length (an aim at the caster's own cell) walks nothing and keeps the occupant last read, which an own-cell aim reads unwritten: 0, measured in DOSBox-X (849a:145b's poses of the caster leave it), so the caster is hit a second time), Lightning Bolt 0x33 (`lightning_bolt`, `7fd8:1ac3`: underwater the Fireball family's area (`queen_fireball`), else damage type 0x0c, the caster level's d6 first, then `queen_bolt` of 7 with the flag) and Javelin of Lightning 0x81 (`javelin_of_lightning`, `7fd8:1d20`: 20 points of electricity, no dice; its Use is part 50, so the repo tests only). The unit tests (`tests/test_queen_fight.c`, `test_band_b3_*`): the four hits on a straight line each once, the lengths, the save halved by type 4 alone, the bounce with and without flag (the wrapped charge ends the walk), a second bounce with flag spent, a bounce off the caster's cell (cost 2: a zero-length line), the wrap, the open ground, the off-map ends (straight and diagonal), the own-cell aim (the caster hit twice), and the spells' dice, reach, flag and hits, each search's seed with no save made; `tests/test_dark_queen.c`'s test_flight_bursts runs Lightning dry at a foe and at the caster's own cell (no burst: the handler's draws from the flight's), and underwater, to the end. The unit tests (`tests/test_dark_queen.c`): test_direction_picture (the pictures by facing, pixels), test_burst (98 draws for radius 2 at 32, 18; radius 1 at 0, 0 from a pinned seed, 9 sparks in view; the frames' mirrors) test_flight_burst (radius 2 with var 0x22 0, 3 with 1: the handler's draws from the burst's seed, the own-cell flight's seed read at Lightning's dry stop), test_flight_frames (at each of the flight's delays the missile shown is frame 0 for Flame Strike, the facing's picture; Magic Missile's 4 frames) and test_flight_bursts (each spell's burst at its own cell: the rings' draws, the sounds and the burst's slot, dry and underwater, the Necklace's 2 with var 0x22 1); test_burst also draws radius 3 near each edge and centres once more after a burst.

Part 31c (`dqk-spells-b4`): the cone (`849a:19ff`, `queen_area.c`'s `queen_cone`, exported for Meteor (band b5) and Fear (band c)): the aim walked on along its own steps (2 a straight step, 3 a diagonal one) until the walk is 2 * len, clamped to the map, pulled back by the sight (range 2 * len), then the centre line's combatants (each once, none after one met twice), the right side (width 2, the end's neighbour by the last step's direction, DS:8cc8), the left (width 3), or for width 0xff the combatants within 3 of the end; the caster left out. Cone of Cold (`7fd8:299c`): one image, a cone of width 2 and length (lv + 1) / 2 (at least 1), then dN(lv, 4) + lv of cold, "from Cold", half on a save. A cone whose centre line met no one reads a side the line never wrote (`849a:1c4a`): the high byte of the caller's BP, 0xff in every measured cast, so its sides are DS:8dc7's (`tables[]`): the right end x + 0x53, y + 0x43 as bytes, clamped (49, 24, or 0, 24 from x 45 on), the left x + 0x63, y. One aimed at its caster's own cell has no targets (the original walks on by bytes never written, `849a:1a9d`, and hit no one in the fights of `dqk_fight`'s flow `rare`). `band_b4` (dqk_fight) checks the cone at SHARKMAN 2 with BALTHIR at mage level 9: the tail after T, 30 draws past the menu, RandSeed 6eacbbd8, SHARKMAN 2 at 0x3d, and eclplay's turn mark 03 agrees.

Part 31e (`dqk-spells-b5`): Meteor Swarm (`7fd8:3b99`, `queen_area.c`'s `meteor_swarm`, after its try `3a73`, exported as `queen_meteor_try`): four meteors from the caster, each at the cell its try found: tries 1 to 4 by DS:8788 and DS:8790 steps (`{-1, 1, -1, 1}` and `{-1, -1, 1, 1}`) round the aimed cell, the sight from the caster may pull the cell back, a cell off the map is stopped (range 0xff, halved to 0x7f). Each meteor has its own picture and missile (the flight is not run for 0x7c), a burst of radius 1, the line's combatants (queen_cone, width 1, the caster out) hit whole (dN(10, 4)), then the radius-1 list (the caster in) hit after a save of type 4 (the save first, then the dice, half on a save); a target listed twice takes both. DS:c6f3 (the pending list's flag, 148f:2da1) is 0: the port never runs that list. Underwater, the bar only, one draw (its wait). `band_b5` (dqk_fight) checks the four meteors at BALTHIR's own cell: the tail 358 draws past his menu (RandSeed a1ad7490), TIMASALIN downed, and eclplay's turn mark 06 agrees.

Part 32a (`dqk-spells-c1`): the holds and the charms, in `src/queen_band_c.c` (the file band c fills; `queen_band_c_handler` is chained after `queen_area_handler` in `queen_spell_handler`). `849a:1e0d` (`holds`): the targets from the count down to 1; every target but the first handled takes a missile from the caster (sound 3, frames 0x13, 4 frames at delay 0x1e); then the save (`queen_save`, the spell's type and the bonus) unless 0x4f or 0x51's first handled target, which is "is Unaffected" (kind 1) with no roll; a race 7 is saved by Hold Person (0x17, 0x31), a creature without flag 0x40 by Hold Animal (0x6c), a holder of effect 0x96 by the holds. The value is the caster level (capped), Charm Monsters' with the caster's side in bit 7 and on remove; the effect (+0xe) is added for the spell's duration. Hold (`7fd8:06e9`, 0x17 0x31 0x5e): the bonus by count (1: 0xfe for 0x17, else 0xfd; 2: 0xff; 3 and 4: 0), "is held"; five or more is undefined (the original's bonus is a local never written). Hold Animal (`2fd4`, 0x6c): 1 0xfc, 2 0xfe, 3 0xff, else 0. Faerie Fire (`2396`, 0x4f): "is highlighted"; its effect 0x47 (`78e4:10a6`) is a descriptor row (AC and AC behind 2 worse, applied_only). Charm Monsters (`23c5`, 0x51): "is charmed", then effect 0x0b's run on each target that holds it. Charm Person (`022a`, 0x0a and 0x3f): a race 7 without flag 2, or a size above 1, is "is unaffected" (lower case, row 10, waited); else the charm (kind 1, type 4), then the run. Charm Person or Mammal (`2b3a`, 0x60): a race of 7 or more without flag 2 is "is not Charmed" (Death Knights' flag 0x10 is not tested); else the charm, "is Charmed". Snake Charm (`0813`, 0x1b): the snakes (flag 0x10, active, not held) in list order while their hit points fit in what is left of the caster's, no save, "is Charmed". The tests (`test_queen_fight.c`'s `test_band_c1_*`) pin each; `band_c1` (dqk_fight) runs the charm and the hold on BALTHIR's casts against eclplay's turn marks. The flow does not arm the dispatch (`849a:21b5`): `arm()` spins 5045's copies only.
Part 32b (`dqk-spells-c2`): the second half of `queen_area.c`'s table: Sleep (`7fd8:05c4`, 0x15: the image flag set and left set, the 4d4 allowance spent in list order, each target weighed by its highest level (+0x91, read unsigned: 1, 2, 4, 6; at 5 it is 10 for race word 7 and 20 otherwise; 0 and 6 and up weigh 20); a target at status word 1 or holding 0x35 is dropped; the apply then says "falls asleep"; a NULL target is undefined), Entangle (`22f5`, 0x4e: nothing with var 0x22 (`COK_VAR_3D`) set; else a save of type 4 and 0x1b per target, the image cleared at the end), Confusion (`243f`, 0x52: 2d8 drawn first and the targets past it dropped, then a save and 0x23 each) and Fear (`257a`, 0x54: outside the battle nothing, the image flag left set; else queen_cone at width 3 and length 6, so the left line counts; a made save says "is unaffected", a failed one adds 0x6f ("flees in terror") and, while the effect is on the target, makes its combat record run as confused() does: forced 1, computer, NPC 0xb3 unless bit 7, target NULL; a target with no combat record is undefined). None of the four stops any more. Tests: `tests/test_queen_fight.c`'s `test_band_c2_sleep`, `_entangle`, `_confusion` and `_fear` (the boundaries and the mutants named there). Check: flow `band_c2` (checks.md).
Part 32c (`dqk-spells-c3`): Fumble (`7fd8:27ef`, 0x56) and Feeblemind (`2a48`, 0x5d) in `queen_band_c.c`, and effects 0x44 (feeblemind, `7e76:06f6`, applied_only) and 0x4d (berserk, `7e76:081f`) in `queen_effect.c` (the kinds `COK_FX_QUEEN_FEEBLEMIND` and `COK_FX_QUEEN_BERSERK`; `COK_FX_QUEEN_HAMMER`, 0x17, is declared for part 32c5). Fumble: the first target; a holder of effect 0x96 is passed over (nothing said, no draw); else the damage type is 0x40 for the save's events and a save of type 4 is made: failed, 0x1b ("is clumsy", held: its run ends the turn in battle) for the spell's duration; saved, 0x2a ("is slowed") likewise. There is no apply after the save (Death Knights' has one). Feeblemind: the save's byte (+0x8f) is shifted by the class (+0x5a: 0 takes 1 off, 5 adds 4, any other adds 2) for the apply of 0x5d, which saves and adds 0x44; the byte is put back after; a holder of 0x44 has its memorised cast bits (bit 7 of +0xce to +0x156) cleared and its effect run. Effect 0x44: no block, nothing; else intelligence and wisdom 3 and "loses intellect" (row 10, waited); in a battle the may cast is 0 and a pending spell is forgotten with "lost a spell" (row 12, waited; `cok_combat_forget`), and the cast bits are cleared outside a battle too. Effect 0x4d (not applied_only; the block test is first): no block, nothing; a removal puts an NPC 0xb3 back to a player (computer 0, NPC 0) and the side word (+0x66) to 0; else computer 1 and NPC 0xb3 (0xb2 for bit 7 set and not 0xb3); in a battle its target is the combatant listed[2] around it (`cok_combat_list`, range and direction 0xff: the nearest other; the list's stale entry when fewer are listed, undefined past the combatants or with no record), its may cast 0, its side the target's ^ 1 and "goes berserk". Confusion's 61-80 runs it. The tests: `test_queen_fight.c`'s `test_band_c3_fumble`, `test_band_c3_feeblemind_shift`, `test_effects_feeblemind`, `test_effects_berserk` and the berserk case of `test_effects_four_confusion`; the words and the ported list in `test_dark_queen.c`. The mutants (the trailing apply, the byte not put back, the 0x44 run left out, the cast bits kept, the berserk side and listed[2], the removal before the block) all fail. Check: flow `band_c3` (checks.md) runs Fumble on SHARKMAN 2 against the original's tail and eclplay's turn mark 03.

Part 32d (`dqk-spells-c4`): Haste, Slow, Enlarge and Reduce in `src/queen_band_c.c` (`queen_cure` is exported from `queen_cast.c` for them; `queen_add_raw` is `queen_effect.c`'s 19c2 with its pool stop). `7fd8:163f` (`hasten`): the caster's level (uncapped) is the count of targets taken; each target on the side (word +0x66: the caster's for Haste, the other for Slow) gets the opposite effect's event 9 first, with its id pending and the magic type 8; if no handler cancelled the id, the cure of the id and one count spent (a holder is dropped); a cancelled entry is kept with no count spent; then the apply ("is Hasted" or "is Slowed") and event 0x12 on each target left. Haste (`175a`, 0x30) and Slow (`1b11`, 0x37: nothing when the first target, kept whatever the count, holds 0x96; the first target NULL or freed stops). Enlarge (`02e8`, 0x0c): the strength by the level (1 to 6: 18 with exceptional 0, 1, 0x33, 0x4c, 0x5b, 0x64; 7 to 9: 19 to 21; 0 and 10 and up: 22); `148f:1c87` refuses a target whose base strength (+0x78) is at least the value, or 18 with a base exceptional (+0x85) at least the value's, and a holder of a globe (0x39, 0x3f) is "is unaffected" too; else "is stronger" and effect 0x0c raw for level times 10 minutes, its value the raised strength, on remove, then the strength recomputed. Reduce (`0438`, 0x0d): a save of type 4 (bonus 0) is silent, and so is a target without 0x0c; else the first 0x0c is removed (its handler runs) and "has been reduced" is said. The tests (`test_band_c4_*` in `test_queen_fight.c`) pin each and the mutants named there. Check: flow `band_c4` (checks.md): Haste on the area and Enlarge on BALTHIR against the original's tails and eclplay's turn marks. Slow and Reduce have no flow.
Part 32e (`dqk-spells-c5`): Spiritual Hammer (`7fd8:08e3`, 0x1c) and its effect 0x17 (`78e4:0397`, `COK_FX_QUEEN_HAMMER`; not applied_only: its removal runs it, and event 0x13 runs it at each round's end), Remove Curse (`13ef`, 0x2b, 0x3d, 0x59) and the item power (`78e4:4f34`, `queen_item_power` in `queen_view.c`, called directly, as 0x7f's routine is only reached through 58e5 with the power flag set), in `src/queen_band_c.c` and `queen_effect.c`. The spell: the apply of 0x1c to the caster (no save, damage or text; its effect on remove, for its duration), then 0x17's run on the caster. 0x17 finds the hammer by its type 6 and name 0x79; removing frees it (not unreadied first). Else, with none held and fewer than 16 items (the record's count +0xc9, as last counted), a hammer is appended (0x3d bytes zeroed: type 6, +0x2a 6, name 0x79, bonus 1, effect 0x17, power 0x80); with the first hand empty (`slots[0]`) it is readied through `queen_item_ready` (the selected member set to the caster around it) and its +0x32 is then set to 1 whatever the ready said; "Gains an item" (row 10, waited); every path ends in the stats. 86b8:16f7's power 0 (+0x38 0x80, the index 0) is ported both ways: readying runs `queen_item_power` (on: the effect +0x37 for 0 minutes, value 0xff, on remove unless it is 0x96; the 0x8c cast came in part 50b), unreadying takes it off (the first such effect removed; the selected member's record, as 16f7 reads DS:ad67). Powers 1 to 9 and the others came in part 50b. Remove Curse: 0x2b is cured (`queen_cure`: "is Cured", then "is un-cursed", and nothing else is done; Bestow Curse's 0x24 stays); else the first item cursed and readied is unreadied (still cursed), with a power its effect is taken off and the stats 0 to 5 recomputed, and "has an item un-cursed" is flashed. Silent otherwise. The tests: `test_queen_fight.c`'s `test_band_c5_*` (the hammer made, readied, forced on a refused ready, not made when held, at 16 items, freed on removal without an unready; the round's end; power 0 both ways and the stops; the flag of 0x96; Remove Curse), and `test_adventure.c`'s DESTROY ITEMS and ROB with power 1 (still cited). The tests' unported spell is Monster Summoning (0x7e, `7fd8:3fa4`), not Spiritual Hammer. Check: flow `band_c5` (checks.md).

Part 32f (`dqk-spells-c6`): the cures and the computer's four in `src/queen_band_c.c`. `7fd8:0dc0` (`cure_disease`, the curing flag set): 0x22 is cured (applied only), then 0x2b (its 0x2c and 0x1f removed, the strength recomputed), 0xb9, 0xd7 (its 0xac removed); each held one says "is Cured". Heal (`0e9f`, 0x24; out of combat it stops, part 46's): "is no longer diseased" (0xb9), the cure of disease ("is cured"), "is no longer blind" (0x21), "regains intellect" (0x44: the mind scores recomputed), then d4 always drawn and the hit points healed to the maximum less d4 (0 when the sum reaches the maximum), "is Healed" whenever `25f7` says so. Sticks to Snakes (`1fcb`, 0x46): the highest level as an unsigned byte at 6 or more is "smashes them flat" (nothing for a helpless target), else the apply with the caster's level and effect 0x03 run on the target's node; effect 0x03 (`7e76:0009`) is effect.c's `h_snakes` (the row `[0x03] = {0x0009, COK_FX_SNAKES}`, its id in the Dark Queen table). Cause Disease (`1068`, 0x28, computer only): the apply ("is Diseased", on remove), then the target's 0x22 node runs, held or not. Poison (`1f41`, 0x44, computer only): the caster's combat record NULL does nothing; else the apply, event 9 on the caster's target with pending 0x40, and 0x40's handler on the caster; 0x40 (`78e4:0e7d`) is ported in part 37b (the bite). Harm (`1b5c`, 0x38, never cast in a battle): damage type 8, the disease for good, "is Diseased", then above 4 hit points the damage is hit points less d4. Slay Living (`223e`, 0x4c, computer only): the damage word 0x43 and event 9 with the stale pending; a cancel to 0 is "is unaffected"; a failed save of type 4 kills (`cok_combat_kill`, "is slain") unless the creature's quiet bit (8 in +0xc8) is set, else 2d8 + 1 of damage from magic. The tests (`test_band_c6_*` in `test_queen_fight.c`) pin each and the mutants named there. Check: flow `band_c6` (checks.md): Heal on BALTHIR and Sticks to Snakes on SHARKMAN 2 against the original's RandSeeds and eclplay's turn marks. The other three have no flow (repo tests only).

Part 32g (`dqk-spells-c7`): Dispel Magic, Dimension Door and Fire Shield, in `src/queen_band_c.c`. Dispel Magic (`7fd8:114e`, 0x29 0x2e): the images flag set; the caster level (uncapped) against each target t[i] (1 to the count, read again at each pass), each effect node (the next one read first) whose value is not 0xff: lev is the value & 0x1f (Death Knights' & 0x0f is not), and a d100 at or under the chance removes it (`cok_effects_remove`, its handler run; a removal that frees the next node is undefined). The chance: 5 a level above lev with 50 over, 2 a level below with 50 under (a byte: 25 below is 0, 26 below always), 50 at a level. A target with a removal is "is affected" (kind 1). In mode 5 the 9 cells round the spell's cell (the steps 0-8): a cloud terrain (0x1d, 0x1c) with a cloud on the map (`combat.clouds`) stops (`dqk 7fd8:12cc`, part 39: 10d9 reads the stale DS:c7e5, kept in a local; part 39f ports it); with none the screen is centred on the spell's cell (margin 3). Dimension Door (`24f0`, 0x53): the caster is erased and placed on the aimed cell (the placement's result is ignored, as the original's: where another stands the caster is left off the map), the screen centred on its cell (margin 0), "teleports" (row 10, waited); no draw, no effect. Fire Shield (`26b4`, 0x55): in mode 5 a computer member (+0x18c) takes its flame by a d2 (Hot 1, Cold 2), no menu; else "Flame type: " on the bar (Hot, Cold; Escape or another key asks "Abort Spell": Yes ends the spell silently, No asks again); Hot underwater (var 0x3c) is refused ("That has no effect underwater!") and the spell is gone; else Hot adds 0x32 and Cold 0x36 ("is Protected", kind 0, unsaved) for the spell's duration, then 0x70 silently. 0x70's handler (`78e4:1b39`, a melee hit on the holder) is queen_effect.c's fire shield (part 37a). The keys running out end the run. Tests: `test_queen_fight.c`'s `test_band_c7_*` (the chance both ways, the byte wrap, the 0xff skip, the targets, the flash, the cloud stop and the centre; the door's move, centre and "teleports"; the shield's d2, the menu, Escape then No, Yes, the underwater refusal and the keys running out) and the mutants named there; the words in `test_dark_queen.c`. Check: flow `band_c7` (checks.md): Dimension Door (Manual, two cells south) and Fire Shield (Hot) against the original's tails and eclplay's turn marks 01 and 03. Dispel Magic has no flow: saved game A's effect chains are all 0xff.

Part 33a (`dqk-spells-d1`): the kills, in `src/queen_band_d.c` (the file band d fills; `queen_band_d_handler` is chained after `queen_band_c_handler` in `queen_spell_handler`). Energy Drain (`7fd8:2ebc`, 0x67, computer only): the caster's combat target (block +0x0b) becomes the first target's record, NULL allowed, then effect 0x65's handler runs on the caster with no node; 0x65 (`7e76:093b`, the level drain) is still a cited row (part 35), so the cast stops there. Destruction (`2eee`, 0x68, computer only): damage type 0x48 and amount 0xff, event 9 on a local copy of the first target; a target with the quiet bit (8 in +0xc8) or a cancelled amount is "is unaffected" (row 10, waited); else `cok_combat_kill` at status 8 ("is destroyed", no body). Disintegrate (`31cc`, 0x6f): the same event 9 with type 0x48; a failed type-4 save (none for a cancelled amount) kills at status 6 ("disintegrates") and every item goes (`cok_character_remove_item`, readied ones too; the removal also for a target already dead); a saved one is "is unaffected". Flesh to Stone (`344d`, 0x72): type 0x40 and the same event 9; a failed type-4 save is `cok_combat_kill` at status 7 ("is turned to stone"), silent otherwise; effect 0x41 is not added (`7e76:069f`, a monster's touch; ported in part 38f, repo tests only). The item power 0x8a (`41e7`; an item's or a monster's, computer and use only): the caster's combat target takes 1d6 + 9 with no save, from the second of two d6 drawn (the first's strength bonus, `177e:11f9`, is dead and not called); the damage type is left as it stands. A NULL first target is undefined (DS:c5e3); a NULL target after event 9 is undefined (`2f1d`, `320c`, `348d`). The tests (`test_queen_fight.c`'s `test_band_d1_*`) pin each and the mutants named there. Check: flow `band_d1` (checks.md): Disintegrate on WALKER against the original's tail and eclplay's turn mark 05 (WALKER saves).

Part 33b (`dqk-spells-d2`): band d's effects and Mass Invisibility. `queen_cast.c`: Mass Invisibility (`7fd8:34b9`, 0x74) is bless's routine with the caster's side and "is Invisible (spell)" (bless's enemy-within-1 clear applies to 0x74 too); the touch of `849a:10f9` is exported as `queen_touch` (`queen.h`) for Otto's dance (band d, part 33b's d5), and queen_spell_apply calls it as before. `queen_effect.c`: Prot. from Fire's absorb 0x77 (`78e4:2039`): fire (type & 1) is absorbed at 12 a point of the value, the value kept while above 0, else the first 0x77 goes; event 6, so any damage to the holder runs it. Slow Poison 0x16 (`78e4:0337`): flag 0 only; a holder of 0x37 "dies from poison" (status 6) and keeps its 0x37 (COK's h_poisoned removes it), then the first 0x0f goes with the curing flag set. The rows: 0x6a (`78e4:1af9`, byte for byte 010d) is COK_FX_HELD; 0x76 (`78e4:2025`, Otto's dance: AC and AC behind 4 worse, no flag test) is COK_FX_ARMOUR with 0xfc, not applied_only. Tests: `test_queen_fight.c`'s `test_band_d_fire_absorb`, `_slow_poison`, `_dance_armour`, `_mass_invisibility` and `test_queen_touch_copy` (the held test takes 0x6a) and the mutants named there; `test_dark_queen.c`'s ported list. Check: flow `band_d2` (checks.md): Mass Invisibility at BALTHIR's own cell, against the original's tail and eclplay's turn mark 05. Golden: the two kinds in `spells.h`, run against 528f1fc: identical. Stopped: none new; the stops that remain cited are the spell's NULL target (`34d5`) and the effect's no-node run.

Part 33c (`dqk-spells-d3`): Death Spell, Power Word Kill and the item powers 0x8b and 0x8c, in `src/queen_band_d.c`. Death Spell (`7fd8:30ba`, 0x6e): the images flag set, damage type 0x40, a pool of two 4d20 (`cok_dice`: four draws; rolls.dice is not written). Each target in list order is weighed by its highest level (+0x91, read unsigned) before event 9 (amount 100) on a local copy: 0 weighs 1, 1 2, 2-3 8, 4-5 16, 6 16 at most hit points 51 or less else 20, 7-8 20, any other 162 (no pool reaches it). A target that is quiet (+0xc8 and 8, after event 9) or cancelled, or that the pool cannot pay, is NULLed in its slot; the others pay the weight and drop dead (`cok_combat_kill`, status 6, "drops dead"). Power Word Kill (`3ea6`, 0x7d): the images flag; the first target alone when its most hit points (+0x89, not the current) are 11-60, else every target of at most 10. Event 9 runs on the slot itself (amount 0xff, no draws of its own), then "is slain" (status 6) on the slot as event 9 left it; the damage type is not set. A slot NULLed by event 9 with the amount left is read through NULL (`3f09`, `3f89`). The item power 0x8b (`4250`, the stoning gaze; an item's Use, part 50): a holder of 0x48 reflects it ("reflects it!", the missile back, the caster the victim); the victim's type 1 save (bonus 0) fails to stone (status 7) unless it holds 0x7e or 0x4f. The item power 0x8c (`4369`, the user turned to stone; 16f7, part 50): in mode 5 "is turned to stone" is said on the caster; a caster of status 6-8 is left; else its status word is 7, inactive, no hit points, its battle effects removed, and the arena kill, the pause and (mode 5) the text cleared: `cok_combat_kill` without event 0x0d and the party list. The save's event 0x0c lists 0x7e, and its row (`78e4:2117`) came in part 35a. Tests: `test_queen_fight.c`'s `test_band_d3_*` and the mutants named there; the clear-text mutant of 0x8c survives (the screen clear is not observed). Check: flow `band_d3` (checks.md): Death Spell at SHARKMAN 2 by C, C, E, E, N, T (its pending Aim comes after TIMASALIN's End, as Disintegrate's; the area lists SHARKMAN 2, BALTHIR and WALKER, all NULLed, nobody dies) and Power Word Kill by C, C, N, T at +0xaa 0x20 (its range is a quarter: 3 at 0x0c, short of SHARKMAN 2's 5, where the Aim offers no TARGET), against the original's tails and eclplay's turn marks 05 and 01.

Part 33d (`dqk-spells-d4`): Prot. from Fire, PW Stun and PW Blind, in `src/queen_band_d.c`. Prot. from Fire (`7fd8:301a`, 0x6d): the first target (NULL: nothing, no stop, the original tests it; a record freed since is undefined, as `queen_first_target`'s); a target whose class level 4 (+0xa9) is above 0 takes 0x77 (the fire absorb of part 33b) valued at the caster's level uncapped, for no minutes; any other takes 0x14 (the resistance) for the spell's duration, value 0; both "is Protected". PW Stun (`3569`, 0x75): one image; the first target's rounds from its current hit points (1 to 30 4d4, 31 to 60 2d4, 61 to 90 1d4, else none, with no draw); then 0x6a (the held row of part 33b) for the rounds, the caster's level capped, the record's save kind and effect (+0xa, +0xe), "is STUNNED". PW Blind (`396a`, 0x7b): one image; two walks over the targets while the sum of their maximum hit points is at most 100 (a target over 100, or one that would take the sum over 100, is skipped); the second walk adds 0x21 "is blinded" for no minutes to each target taken; one d4 is drawn between the walks and never read (the original's 1d4 + 1, with its dead x10); a NULL target is undefined (`3994`). Tests: `test_queen_fight.c`'s `test_band_d4_prot_fire`, `test_band_d4_pw_stun` (the bands by forced dice, the level capped, the held row ending the turn) and `test_band_d4_pw_blind` (the cap, the skips, the draw, the NULL stop), and the mutants named there. Check: flow `band_d4` (checks.md): Stun and Blind on SHARKMAN 2, Prot. from Fire on BALTHIR, against the original's tails and eclplay's turn marks. Stopped: none new.

Part 33e (`dqk-spells-d5`): Mass Charm and Otto's Irresistible Dance, in `src/queen_band_d.c`. Mass Charm (`7fd8:372b`, 0x78): one image; the cap is the caster's level uncapped, doubled; the targets in list order, while the sum of their highest levels (+0x91) is short of the cap: a NULL target is skipped; an enemy with flag 2 of byte 1 of its creature flags (+0xc8, not byte 0) that is not on the caster's side is charmed unless it fails its save (type 4, bonus -2): effect 0x0b, on remove, its value the caster's level (capped) with the caster's side in bit 7, kind 1, "is charmed", then the charm runs; any other target is "is unaffected" (row 10, waited); a target over the sum is passed over with no text, and the walk ends at the cap. Otto's (`388c`, 0x79): the first target (`queen_first_target`'s stop); a holder of 0x96 is passed over (no draw); else `queen_touch` (part 33b's export) on a local copy of it: the stats recomputed, event 0x0b on the copy (a redirect changes the copy), the hit roll; a miss adds nothing; a hit adds 0x1b (held, no text) and then 0x76 (the armour, "begins to dance wildly"), each for its own 1d4 + 1 minutes and valued at the caster's level (capped), both on the copy. Tests: `test_queen_fight.c`'s `test_band_d5_mass_charm` (the flag byte, the save at its edge, the same side, the caster's side bit, the cap's skip and stop, the walk past an unaffected and a NULL target and its end at the cap, the level unsigned, the run of a saved holder, the uncapped cap) and `test_band_d5_otto` (0x96, a miss, the durations, the level capped, images untouched, the copy's redirect, the 0x76 armour), and the mutants named there. Check: flow `band_d5` (checks.md): the charm on the SAHUAGIN fixture and Otto's miss on WALKER, against the original's tails and eclplay's turn marks. Stopped: none. The descriptor rows' texts (`dqk 7fd8:372b`, `388c`) stay as citations that the handlers win over; no test or check names them.

Part 33f (`dqk-spells-d6`): Monster Summoning and Stone to Flesh, in `src/queen_band_d.c`. Monster Summoning (`7fd8:3fa4`, 0x7e; the caster's pending spell, and ELGYNORA's): the battle's waiting records (status word 9, the extra monsters) gate in, at most two, round the list's head (not the caster), each on the first free cell the eight directions give from the anchor, of tile 0x17 or, with var 0x22 clear, 0x45; the anchor moves on after eight failures (to the next record, the caster last or when the anchor is waiting), as the gate does. Each is put back with `cok_combat_revive` ("gates in"), its size from +0x8a and its side the caster's (+0x66). None: "summons is not answered" (waited). A cell off the map is passed over (the original, whose jumps miss the step to the next direction, tries it for ever, `40aa`), and a waiting record that is no combatant (`40fa`) is undefined. Stone to Flesh (`7fd8:3297`, 0x71): the first target (undefined if NULL); a stone with a readied item of type 0x8c is "spell dosn't work!" with no name line; else status word 0, active, 1 hit point, "is no longer a statue", and in battle its body entry taken back (past entry 8, `3316`, and a count of 0, `33e1`, are undefined), the cell restored, the record placed on its cell and the screen centred. The apply always follows. The tests' stand-in moves to Raise Dead (`0x4b`, `7fd8:219f`, camp-only, part 46) in the dispatch, flight and pending tests. Tests: `test_queen_fight.c`'s `test_band_d6_*` (the mutants named there) and the stand-in lines of `test_dark_queen.c`. Stone to Flesh is a repo test only (a stone is made in a fight only past the placement's body stop). Check: flow `band_d6` (checks.md): BALTHIR's pending Monster Summoning, against the original's tails at CINDER's End (pending) and ROARK's End (after the summons: 57 draws, RandSeed 7e87f23f, GORGONs 8 and 9 gated in as combatants 9 and 10 at (27, 12) and (25, 14), size 3) and eclplay's turn marks 05 and 07.

Part 34a (`dqk-effects-1`): the own-effect hook (`effect.h`'s `own`, set by `adventure.c` to `cok_dark_queen_effect`, `queen_effect.c`): a kind with no `handlers[]` entry (spells.h's `COK_FX_QUEEN_*`, all of the band a and later kinds now) runs Dark Queen's own routine, cited in its row; with no hook it fails with the routine's address. `applied_only` (rules.h): the routine does nothing when its effect is removed (flag 1), as DQK's routines test `[bp+0xe]` first (the rows 0x01, 0x02, 0x04, 0x06, 0x08, 0x09, 0x12, 0x1a, 0x21, 0x24, 0x2d, 0x2e, 0x2f, 0x5c, 0x5e, 0x5f, marked in `rules_dark_queen_magic.c`); the shared handlers run either way. `cancel()` and the 2a6d immunity zero the damage word (`rolls.amount16`) as well as its byte: Dark Queen's 78e4:00a1 zeroes the word, and Champions and Death Knights read it nowhere. 0x06 (`78e4:0184`, the cancel of a damage type, value 4) is `queen_effect.c`'s first routine. The rows of effects band a that the shared handlers carry out: 0x01, 0x02, 0x04, 0x08 and 0x2d (`78e4:0198`, `01c6`, `0168`), 0x09 and 0x2e, 0x12, 0x19 (`054a`: the selected character without 0x18 is untargetable, and 4 worse, at events 1 and 0x10; `SEES_INVISIBLE` is 0x18), 0x1a (ROARK's racial, `7e76:01c7`), 0x1b, 0x1f, 0x33-0x35 (HELD, `010d`), 0x21, 0x24, 0x2f (ROARK's `09b2`). A 0x04 on a touch (Dispel Evil's) runs with no stop, but its -7 is overwritten by the touch's d20 (`148f:1771` rolls after event 0x0b), so a touch hits as without it. The melee does the same in the original: `52db:1588` runs event 0x0b on the target, then `52db:16a7` calls `148f:1771`, whose d20 is written to DS:bec5 (the attack roll, `148f:1799`) after it, so 0x04's -7 never reaches a hit roll there either (the port's order, attack.c). Tests: `test_queen_fight.c` (`test_applied_only`, `test_invisible_sees`, `test_held_ends_turn`, `test_cancel_word`, `test_own_hook_missing`, and the rewritten 0x04 and blindness cure); `test_dark_queen.c` lists the ported ids with their segments. Stopped: 0x16, 0x17 and 0x4d (their parts).

Part 34b (`dqk-effects-2`): the damage word and the rolls, in `queen_effect.c`'s switch (the hook's kinds `COK_FX_QUEEN_RESIST`, `BARKSKIN`, `SHIELD`, `QUARTER_LESS`, `GLOBE`, `GLOBE_MAGIC`, `RESISTANT`; their rows in `rules_dark_queen_magic.c`, all `applied_only`). 0x0a (`78e4:01f4`, cold, value 2) and 0x14 (`0313`, fire, value 1): the type's word halved (`idiv`, a signed word: 300 of fire is 150), the save 3 better. 0x0d (`021d`): the save 1 better unless the damage is magic (type 8), the attack roll 1 worse. 0x11 (`02b9`): AC raised to at least 0x39 (`+0x18e`, unsigned), the save 1 better, and Magic Missile's (spell 0x0f) damage word zeroed, its pending effect kept. 0x1d (`0654`): the damage a quarter less. 0x28 (`073b`): a spell of level below 8 cancelled (`cancel(0)`, the word and the pending effect); 0x39 (`0b11`): a spell above 0 of level 4 or below with the magic type (8) cancelled. The level is the table's byte 2, compared as the listing does (`mov %al,%ah; cmp $4`: zero-extended, unsigned). 0x32 (`0a22`) and 0x36 (`0a7e`): the type's damage (2 for 0x32, 1 for 0x36) adds 2 to the save roll, and is zeroed when the save is made or halved when not; the other type, unsaved, is doubled (`shl`). Each row is `applied_only`: the routines return at once when their effect is removed. Tests: `test_queen_fight.c` (`test_effects2_resist`, `_shield`, `_barkskin_ray`, `_globes`, `_resistant`, `_applied_only`, each on its holder at its event, with a no-op case; the three mutants the tests catch: the byte halved, 0x39 without its type test, 0x32 without `!save_made`); `test_dark_queen.c` lists the nine ids. Stopped: 0x16, 0x17 and 0x4d (their parts). Check: flow `effects_2` (below).

Part 34c (`dqk-effects-3`): Mirror Image, haste, slow, prayer, missiles and Invisibility's add, in `queen_effect.c` (the kinds `COK_FX_QUEEN_IMAGES`, `HASTE`, `SLOW`, `PRAYER`, `MISSILES`, `ADD_INVISIBLE`; their rows in `rules_dark_queen_magic.c`: 0x1c, 0x27, 0x2a, 0x31 and 0x29 `applied_only`, 0x38 not). 0x1c (`78e4:0580`, ev 5, 6, 9): in mode 5 a d(value >> 5 + 1) (one draw always) above 1 takes an image, unless the images flag is set and the spell is none or its SPELL_ALLIES word is not 0; the damage word and the pending effect are cancelled, "lost an image" (row 10, waited), and the high nibble counts down (the first 0x1c goes at 0). 0x27 (`06e8`, ev 0x12): the first time (bit 5 clear) the value gains 0x20, "ages", the age goes up a year and the aging is asked for; every time the movement and the rate are doubled. 0x2a (`0877`, ev 0x12): the movement and rate halved unless the holder holds 0x96 (177e:1734). 0x31 (`09d3`, ev 0x0a, 0x0c): the side in bit 7 of the value against the side word (+0x66): equal, the save and the attack roll 1 better, else both 1 worse. 0x29 (`0832`, ev 5): the selected member's missile item (`07d4`: the ammunition when it has one, else the readied weapon) with no bonus (+0x30 byte 0) avoids a blow from more than a square off (`076e`): "Avoids it", the damage 0, the attack roll 0xff, one hit less, one d100 drawn (a chance of 100 is never exceeded). 0x38 (`0acf`, ev 8, not applied_only): event 8 adds 0x19 for a minute, value 0x0c; removed in battle (mode 5) the first 0x19 goes. `add_raw`, the own routines' 19c2, now stops on a full pool as effect.c's add does (400 nodes, the 19c2 cite): the carry-over of effects-1's review. Tests: `test_queen_fight.c`'s `test_effects3_images`, `_haste`, `_slow`, `_prayer`, `_missiles`, `_add_invisible` and `_pool`; `test_dark_queen.c`'s words ("lost an image", "ages", "Avoids it") and its ported list (the six ids). The mutants (haste's bit 0x10, prayer's bit 4, slow without 0x96, the pool check, the missiles' bonus, the images flag, Invisibility's mode, haste without applied_only) fail. The flow `effects_3` (checks.md) runs Mirror Image on Burning Hands and the melee. Stopped: 0x16, 0x17 and 0x4d (their parts).

Part 34d (`dqk-effects-4`): the 7e76 four in `queen_effect.c` (charm 0x0b, `7e76:007a`; silence 0x15, `012c`; confusion 0x23, `033f`; terror 0x6f, `0b3c`), each returning at once when the character has no combat record (`rec+0x40` NULL, before the flag test). Charm (not applied_only): removing puts the character back on the side in bit 6 of its value and an NPC the charm made (+0x9b 0xb3) back to a player (computer 0). The first run (bit 5 of the value clear) gives the value its side and 0x20, sets the side from bit 7 (the side is the word at +0x66: `cok_combat_set_field_word`), makes the character computer-controlled and an NPC (unless bit 7 of +0x9b), clears its block's target and counts the sides (`cok_combat_count_sides`); the morale is 100 after every run but a removal. Silence (applied_only): a block that may use items is said "is Silenced" (row 10, waited), a pending spell is forgotten (`cok_combat_forget`), and the spell, may_use and may_cast are 0; no turn ends and nothing is "lost". Confusion (applied_only): one d100 by the original's table: 1-10 removes the 0x23, forces the block, makes the character computer-controlled and adds 0x6f for ten minutes ("runs away"); 11-60 "is confused" (a flash) and the turn ends; 61-80 adds 0x4d ("goes berserk") and runs it (berserk, part 32c); 81-100 "is enraged" (a flash). Then the save (type 4, bonus -2): made removes the 0x23, failed keeps it. Terror (not applied_only): only its removal does anything: an NPC 0xb3 goes back to a player (computer 0) and the block's forced is 0. Tests: `test_queen_fight.c`'s `test_effects_four_charm`, `_silence`, `_confusion` and `_terror`, the words in `test_dark_queen.c` (at their DS offsets) and its ported list (the four ids). The mutants (charm's no-block removal, silence ending the turn, confusion's save bonus 0) fail. The flow `effects_4` (checks.md) runs Silence on himself on the original and eclplay's turn mark 05 agrees. Stopped: 0x16 and 0x17 (their parts).

Part 34e (`dqk-effects-5`): the poison and disease timers in `queen_effect.c`: poison 0x0f (`78e4:023d`), cause disease 0x22 (`0696`), the strength drain 0x2b (`08ba`) and wasting 0x2c (`0920`). Each runs when its node is removed with flag 1 (its count-down) or when called; the timers read the node's value, so a run with no node is a stop (the original reads 0000:0003). Poison (either flag) re-adds 0x1a, not 0x0f, for ten minutes with its value (the original's id, reproduced), and with more than one hit point takes 1 of type 0 through `queen_cast_damage`; outside a battle the member's row of the party's list is drawn again (part 45c). The drain (either flag) re-adds 0x2b for an hour; a strength (+0x79) above 3 "is weakened" (row 10, waited) and loses a point, else 0x1f for good (flag 0, 0xff), without the test for one held that COK's `h_drain` makes. Wasting (either flag) re-adds 0x2c for ten minutes; with more than one hit point it takes the point, else 0x1f (no test). Cause disease (applied_only) runs 0x2b and then 0x2c with its value and flag 0. Tests: `test_queen_fight.c`'s `test_effects5_poison`, `_drain`, `_wasting` and `_disease`; the words in `test_dark_queen.c` (`is weakened` at 835e) and its ported list (the four ids). The mutants (poison re-adding 0x0f, a holds-it test in the drain, cause disease without applied_only) fail. The flows `cast` and `effects_1` (checks.md) agree with the original, unchanged. No golden (Dark Queen files only). Stopped: none new; the stops for a node-less run are cited.

Part 35a (`dqk-undead-a`): the undead against spells and saves, in `queen_effect.c` and `rules_dark_queen_magic.c`; of the seven routines only 0x62's tests its removing flag. 0x62 (`78e4:148c`, ev 6; the ZOMBIE's, the WRAITH's and the BLACK PUDDING's): 00f7(2) inline, cold damage (type & 2) cancelled, the word, its byte and the pending effect; its row is 0x06's kind `COK_FX_QUEEN_TYPE_CANCEL` with value 2, `applied_only`. 0x8a (`24a1`), 0x8e (`24dd`) and 0x9e (`2e53`, the ZOMBIE's), ev 9: 00a1 of one id (0x23, the confusion; 0x34, the hold; 0x34): rows of the shared `COK_FX_CANCEL` as 0x5c is, not `applied_only`. The new kinds: `COK_FX_QUEEN_UNDEAD_MIND`, 0x8d (`24c8`, ev 9, the ZOMBIE's): 0x0b, then 0x35, cancelled; `COK_FX_QUEEN_UNDEAD_POISON`, 0x8f (`24ea`, ev 9 and 0x0c, the ZOMBIE's and the SPECTRAL MINION's): 0x37 and 0x34 cancelled, then while the save's type word (DS:c2eb, `rolls.save_type`) is 0 the save roll is 0x64, at either event: at event 9 the word is the last save's (148f:1886 writes it only past a natural 1 or 20); `COK_FX_QUEEN_SAVE_20`, 0x7e (`2117`, ev 0x0c, the SPECTRAL MINION's): damage with bit 0x10 of its type makes the save roll 0x14, which can lower it (that type is written by 0x46's `78e4:0fbb`, ported in part 37b, and by 0x72's `1c59` and 0x7c's `7e76:11fc`, for parts 38 and 35d). Event 0x0c's list runs 0x7e before 0x8f. Saved game A's ZOMBIEs no longer stop, nor does a 0x7e holder's save; 0x8b's 0x7e immunity test (part 33c) runs the real row (its rules copy is gone). Tests: `test_queen_fight.c`'s `test_undead_a_cold`, `_cancels`, `_poison` and `_save_20` (each id at its events and off them, the ids cancelled and kept, a pending 0, the word zeroed, the stale type, the save through 148f:1886 with its natural 1 and 20, 0x7e before 0x8f, the removals) and the 0x8b gaze's; `test_dark_queen.c`'s ported list (the seven ids; none says anything). 26 mutants, all caught: 0x62 at value 1 or 3 or not `applied_only`; 0x8a at 0x34, 0x8e at 0x35, 0x9e at 0; each of the seven `applied_only`; 0x8d without 0x0b or 0x35, or 00a1(0); 0x8f without 0x37 or 0x34, its roll at any type, added, 0x14, or at event 0x0c only; 0x7e on bit 8, on a type of 0x10 exactly, at 0x15, as a floor, or at any type. None is equivalent. Check: flow `undead_a` (checks.md): Cone of Cold and Sleep at ZOMBIE 2 (the original's DS:b2e7 0x64 after the sleep's event 9, its DS:c2eb 0), and Hold Person on WALKER holding 0x7e or 0x8e (the SPECTRAL MINION's magic resistance stopped a spell at 02ed until part 36e). The flows `cast`, `effects_1` to `effects_4`, `band_a1`, `band_b4`, `band_c1`, `band_c2`, `band_d1`, `band_d3`, `band_d5` and `turn` agree with the original, unchanged. No golden (Dark Queen files only). Stopped: none new.

Part 35b (`dqk-undead-b`): the undead's hits, in `queen_effect.c` (the kinds `COK_FX_QUEEN_LEVEL_DRAIN`, `PARALYZE`, `TOUCH_PARALYZE`, `MUMMY_ROT`; their rows in `rules_dark_queen_magic.c`). Each reads the target of the holder's combat record (+0x0b) with no test of the record (none is undefined, `0000:000b`); a NULL target is nothing for the drain and undefined for the others (the save or 177e:1734 reads it), and a record in no list (one freed since, as Energy Drain's `&cok_arena_freed`) is undefined. 0x65 (`7e76:093b`, the WRAITH's and Energy Drain's) and 0x66 (`0960`, the SPECTRE's and the VAMPIREs'; events 2 and 3, no flag test: not `applied_only`): in a battle (mode 5) the target loses one or two levels (`78e4:17dd`): "gets drained" (row 10, no wait) and the speed's pause; then for each level the class of the highest level (unsigned bytes; of two equal above 0 the later is taken when the earlier's level asks more experience, 8bcc:0e9c: the one asking less is drained; the class is kept from one level to the next, 0 for none, a record with no level: the original's is never set), the level before a drain (+0x9e), the experience before (+0x48, signed) and the most hit points before (+0xbe) kept where larger, the experience halfway into the level below (LDIV, signed), the level one down, the hit points lost (86b8:380e, the class's bit, divided by the classes counted) only for a level now at least the level changed class at (+0x92), the levels recomputed (8bcc:07f1) and the spells over the spells a day forgotten (`158d`: 36 counts by list and level; a mage keeps one or two more of list 2 by its order's moon, var 0x1f9 + order; one without a mage level reads that extra unset, only over the count of list 2: 0x72, the byte found there in every drain read, so a ranger keeps his, and off list 2 the byte is cleared either way; an order of 0 or past 6 reads the variable after or before the moons', part 48a). At the end no level left or no most hit points "dies from draining" (148f:00d4, status 8), else no hit points "collapses from draining" (status 4). Energy Drain's cast (part 33a) now drains. 0x84 and 0x9b (`78e4:213a`, the GHAST's; 0x9b is on no list; no flag test) and 0x58 (`12b5`, the LICH's; events 2 and 0x0e, `applied_only`: only within a square, 51c2:0b26) run the paralysis (`0000`): the target (kept in DS:bce3) saves (type 0, bonus 0; the 100 pushed is never read), then 0x34 for ten minutes, value 0x0c, flag 0, kind 1 with the save's result (148f:252c: a save made is "is Unaffected"), "paralyzed" when the holder holds 0x58, else "paralyzed by poison". 0xaa (`3620`, the MUMMY's; events 2 and 3, no flag test): a target holding 0x32 or 0xd7 is left; else 0xd7 (0x3840 minutes, 0xff) and 0xac (0xa8c0 minutes, 1d6 << 5 + 0x1f) added raw with flag 1 (148f:19c2, no event; their routines are part 38's), "is Diseased" (waited). Tests: `test_queen_fight.c`'s `test_undead_b_drain`, `_drain_class`, `_drain_ends`, `_drain_forget`, `_paralysis`, `_touch` and `_mummy`, band d1's drain lines (the drain, its NULL and freed targets); `test_dark_queen.c`'s words at their DS offsets (83c9, 83d6, 83e9, 8304, 830e, 84ad) and its ported list (the six ids). The 34 mutants named in the commits (part 35b's and its review's) all fail. Check: flow `undead_b` (checks.md): the real WRAITH, SPECTRE and LICH, and 0x84 and 0xaa on BALTHIR's strike; the real GHAST and MUMMY have no flow yet (see `undead_d`; their other effects are 35a's and 35d's, both merged). No golden change (Dark Queen files only). Stopped: `78e4:15bc` (a drained mage's moon past the named variables); the undefined reads cited above.

Part 35c (`dqk-undead-c`): the hits on the undead, in `queen_effect.c` (the kinds `COK_FX_QUEEN_TYPE7_HALF`, `NEEDS_BONUS`, `FIRE_DICE`, `BONUS_HALF`; their rows in `rules_dark_queen_magic.c`, none `applied_only`: no routine reads the removing flag, so a removal runs them too). The three weapon routines read the item the selected member (DS:ad67) strikes with, `78e4:07d4` (`missile_item`: the ammunition, 51c2:10c3, where the readied weapon has one, else the weapon; none with no readied weapon); no selected member is read through NULL, a cited stop. 0x42 (`78e4:0e98`, SKEL WARRIOR's, event 5): an item whose type's byte 7 (DS:ae3e + 16 * the type, unsigned) is 1 or below halves the damage word (`idiv`: -7 is -3); a type past ITEMS stops. 0x67 (`1a95`, which calls `0d35` with 1; the undead's, event 5): the damage word is 0 unless the item's bonus (+0x30) is 1 or more, compared unsigned (`jae`: a cursed 0xff passes), or, with no item, the selected member's race word (+0x58) is 7 and its highest level (+0x91) is at least (need - 1) * 2 + 5, a byte (5). The need is the row's value, so 0x3c (`0d8c`, `0d35(3)`) and 0x7d (`210a`, `0d35(2)`) are rows of this kind with no new code when part 37 comes; 0xc1 (`4223`) calls `0d35(0xff)` (a bonus of 0xff, a highest level of 1: 0xfe * 2 + 5 as a byte) and goes on. 0xa8 (`35ca`, MUMMY's, events 5 and 6): a damage type (DS:bebd) with both fire (1) and magic (8) adds the last roll's dice count (DS:b7f4, rolls.dice) to the damage word; at event 5 the type is whatever was left, since `52db:01dd` clears it after the events (and 849a:10f9's end after a spell), so in every melee the flows reach it is 0. 0xa9 (`35e8`, MUMMY's, event 5): an item whose bonus is above 0, signed (`jle`), halves the damage word. Tests: `test_queen_fight.c`'s `test_undead_c_type7`, `_needs_bonus`, `_fire_dice` and `_bonus_half` (byte 7 at 0, 1, 2 and 0x80; a bow whose arrows decide; an arrows' type past ITEMS; bonuses 0, 1, 0x7f, 0x80 and 0xff; the race word 0x107; the need 3 on a rules copy; the melee's stale type; signed and word-wide damage; no selected member; each removal); `test_dark_queen.c` lists the four ids. The 19 mutants fail a test: byte 7 `< 1`, the byte halved (0x42 and 0xa9), the bow's type read, 0x67's bonus signed or `>`, its race byte alone, its level `>`, its need hard-coded, only the byte zeroed, 0xa8's `||`, its dice signed, the type cleared before event 5, 0xa9's bonus unsigned or `>= 0`, and `applied_only` on each row. None is equivalent. The flow `undead_c` (checks.md) agrees: SKEL WARRIOR's real 0x42 and 0x67, 0x67's no-weapon branch, 0xa9 on a party member and 0xa8 on Fireball. The real MUMMY has no flow yet; parts 35a (0x62) and 35d (0xab) are merged (see `undead_d`). No golden (Dark Queen files only). Stopped: none new (no selected member, a type past ITEMS: both cited).

Part 35d (`dqk-undead-d`): the larger three of the undead, in `queen_effect.c` (the kinds `COK_FX_QUEEN_STENCH`, `NAUSEATED`, `MUMMY_FEAR` and `GAZE`; their rows in `rules_dark_queen_magic.c`, none `applied_only`: none of the four reads its flag or its node). 0x89, the GHAST's stench (`78e4:2391`, event 0x0f: the start of a turn, `5045:078b` after the panel): "emits an evil stench" (row 10, not waited; the text through the far pointer at DS:3ad2), the combatants within 1 listed (`5d71:07d7` at its cell, any direction, its size), and each listed from the second to the count (the global DS:ae26 against DS:c2dd, both read again each pass: a save's shared effect lists again and leaves the count) on another side (the words +0x66) saves, type 4, bonus 0; a failed save by one without 0x76 flashes "Affected" on it (`51c2:0731`, kind 1, no clear) and adds 0x94 (0 minutes, value 0xff, flag 0) to the GHAST, not the target: one node per failure (`78e4:247f` pushes the holder; reproduced). 0x94 (`78e4:250b`, event 0x0a; only 0x89 adds it) makes the attack roll 2 worse. 0xab, the MUMMY's fear (`78e4:36db`, event 8: the set-up): for each record of the list in order, 0xab is removed first (the first node; the holder's own too, so a second MUMMY's event 8 finds none), then one able to act (+0x18b) on the side `51c2:08fd` gives saves, type 0, with 1 where its side counts 6 or more (DS:b7f2, `combat.sides`, as the placement counted) and 2 more for the race word 6; then 1d4 minutes of 0x34, value 0x0c, flag 0, through the cast's add (`148f:252c`, save kind 1: a made save "is Unaffected"), "is paralyzed with fear". A flag-1 0xab removed recurses (017d runs the handler before it unlinks): the port stops 64 deep. 0x7c, the VAMPIREs' gaze (`7e76:11d6`): on no event list and never called by id; the handler table (DS:bee8) is read only by `78e4:58e5`, whose callers with a variable id are 017d's removal of a flag-1 node, the dispatch's lists and an item's power (`86b8:17f1`, and `78e4:4f34`'s add on ready, item +0x37). The VAMPIREs' nodes (MONCHA 32-35) are flag 0 and permanent, so no record runs it in the shipped data. When run: Charm Person's targets by the computer's aim (DS:c6ed, `52db:1f78` in a battle, its caster the selected record), and, done, the images flag (DS:c280) set, the damage type 0x10, "gazes" (waited), the turn to the first target (`5837:16dd`, `09ab`), the missile (slot 0x13, 4 frames, delay 0x32) to the spell's cell, the spell 0x0a (DS:b2ea, left set) and its handler (`849a:21b5`: `queen_cast.c` exports `handle_spell` as `queen_spell_dispatch` for it), then the flag cleared. Outside a battle the stench (the camp's text, `177e:156e`, then the freed list) and the gaze (DS:c6ed is `2d99:0fd1`, the camp's targets) stop, cited. Tests: `test_queen_fight.c`'s `test_undead_d_stench`, `_flags`, `_mummy` and `_gaze`; `test_dark_queen.c`'s words ("emits an evil stench" and "Affected" through DS:3ad2 and 3ace, "is paralyzed with fear" at 84b9, "gazes" at 874d) and its ported list (0x7c, 0x89, 0x94, 0xab, kept together at its end). Mutants that fail (30 tried): the stench's 0x94 on the target, its range 0xff, no 0x76 test, save type 0, bonus 1, the side test inverted, its say waited, 0x94 1 worse; the fear on the holder's own side, sides above 6, race +1, race as a byte, no 0xab removal, no active test, 1d6, value 0, save kind 0, flag 1, save type 4; the gaze with the player's aim, without its mode test, without the turn, its images flag not cleared or not set, its spell not set; `applied_only` on each of the four rows. Equivalent: the stench's loop from 1 (listed[1] is the GHAST itself, on its own side). Check: flow `undead_d` (checks.md): the MUMMYs' set-up to the first turn, and 0x89 on BALTHIR to his first menu. The real GHAST (0x84 0x8d 0x8f) and VAMPIRE (0x62 0x06 0x67 0x7e 0x66 0x5c) flows, and the MUMMY past its first turn (0xa8 0x62 0x9e 0x8f 0x8d 0x67 0xa9 0xaa), wait for 35a-c's merges.
Part 36c (`dqk-36c-mages`): the mages' and the BAKALI's effects, in `queen_effect.c` (the kinds `COK_FX_QUEEN_FIRE_TOUCH`, `MIND_GUARD` and `COLD_WEAK`; the armour 0x7a is a row of `COK_FX_ARMOUR`, value 4; their rows in `rules_dark_queen_magic.c`, none `applied_only`). 0x79 and 0x6c, the fire touch (`7e76:0ad9`, events 2 and 3; 0x6c shares the routine and is ported here though no script loads it): in a battle the target of the holder's combat record (+0x40, then +0x0b) takes 2d6 of fire and magic (damage type 9, DS:bebd). The target's type 4 save (bonus 0, `148f:1886`) is drawn first; then the dice (`148f:199e`, the count in DS:b7f4); a made save halves them (`148f:2214`'s kind 2). Not `effect.c`'s `h_fire_touch` (DKK's), which draws before its save and saves type 0. Outside a battle nothing and no draw; no target, nothing; a NULL combat record is read through NULL (a stop). 0x7a (`78e4:20c9`, event 0x0b, the armour): AC and AC behind rise by 4 on the event and on removal (no flag test); the blow runs it (`attack.c` dispatches 0x0b to the target before the attack roll). 0x7b, the mind guard (`78e4:20dd`, event 9: an effect being added): 00a1 of 0x0b, 0x23, 0x34, 0x44 and 0x6f in that order, a pending one of them cancelled with the damage. DKK's `h_mind_blank` cancels 0x3d where this cancels 0x44 (and has no 0x6f). 0xc0, the BAKALI's cold weakness (`78e4:4207`, event 6): with bit 2 of the damage type (cold: 0x0a, 0x22) the damage word grows by a fifth of itself, a signed word (idiv: -7 is -8). The source of 0x7b, Mind Blank (`7fd8:01aa`'s "is protected"), is unverified. Tests: `test_queen_fight.c`'s `test_mages_fire_touch`, `_armour`, `_mind_guard` and `_cold_weak`; `test_dark_queen.c`'s ported list (0x6c, 0x79, 0x7a, 0x7b, 0xc0). Mutants that fail (13 tried): the dice before the save; save type 0; damage type 1 and 0 for 9; no mode test; `applied_only` on 0x7a and on 0x7b; 0x7a's AC without AC behind (`effect.c`'s `h_armour`, changed temporarily); 0x7b's 0x3d for 0x44; 0x7b without 0x6f; 0xc0's `& 0x20`, unsigned division and a quarter. Check: flow `mages` (checks.md): the fire touch on BALTHIR's strike, the cold on the BAKALI FIGHTERs' cone, the guard on WALKER's Hold Person and the armour on THENOL WIZARD 2's blow. Part 36's other sub-parts (36a, 36b, 36d, 36e, 36f) keep their rows.

Part 36d (`dqk-36d-draconians`): the draconians' living powers, in `queen_effect.c` (the kinds `COK_FX_QUEEN_BAAZ_GRIP` and `COK_FX_QUEEN_KAPAK_VENOM`; their rows in `rules_dark_queen_magic.c`, neither `applied_only`: neither routine reads its removing flag). 0xbb, the BAAZ's grip (`78e4:3f58`, event 5: the holder took damage, the attacker is the selected member, DS:ad67). In order: the distance from the holder to the selected member (`51c2:0b26`) above 1 returns; a damage word of 0 returns; a word whose signed remainder of 3 (`idiv`) is not 0 returns (-6 passes, -7 does not). The struck item (`07d4`, `struck_item`: a stop, cited `dqk 78e4:3f58`, with no selected member) is looked up; then one d20 is drawn (the only draw, after the three tests above), and the selected member's dexterity byte less 3, compared signed, above it returns (dexterity 2 passes any d20). A spell being cast (`rolls.spell`) returns, no item returns, a cursed item (+0x34) returns. A pending list running (DS:b257, DS:c6f2, DS:c6f3) is always empty in the port, so it is not tested. Then "loses his weapon" (row 10, waited) on the member; a spiritual hammer (type 6, named 0x79) returns after the words, kept. Else the item is unreadied (`cok_item_unready_routine`: `86b8:1965`'s readied branch; the struck item is readied, its slot 0 or its ammunition's slot), copied with its owner (+0x3d) to `game->lost_weapons` (DS:b415, freed at a battle's set-up), removed from the member (`cok_character_remove_item`, as the View's Drop does: the removal clears a slot that holds it), the weapon slot 0 cleared (a bow's arrows are lost, and the bow in slot 0 is cleared too) and the panel drawn. The stats are not recomputed, as COK's `effect_lose_weapon` does not. The treasure gives the lost weapon back after the battle (`75cc:1297`, `spoils_weapons_back` in `dark_queen.c`, part 51a). 0xc7, the KAPAK's venom (`78e4:4830`, events 2 and 3: the holder hit someone). The holder's combat target saves (`148f:1886`, type 4, bonus -4, `0xfc`): the save roll is the save bonus plus the d20 less 4, and made against the type-4 saving throw (a natural 20 saves, a natural 1 fails). Made, nothing. Else 3d6 are drawn and never read (`148f:1968`, passed as `0000`'s unused second argument, as 0x84's 100 is), and the holder's paralysis runs (`paralyze`: the target's save of type 0, bonus 0, then 0x34 for ten minutes, value 0x0c, "paralyzed by poison", or "paralyzed" for a holder of 0x58). A NULL target is read by the save: a stop, cited `dqk 78e4:4849 (148f:1886)`. Tests: `test_queen_fight.c`'s `test_draconians_grip_lose` (the weapon unreadied, copied with its owner, removed, slot 0 cleared, one d20 and the wait; a bow in slot 0 whose arrows are struck), `_grip_keep` (distance 2, damage 0 and 7 with no draw, the d20 below dex - 3, a spell, no weapon, a cursed weapon), `_grip_hammer`, `_grip_negative` (-6 loses, -7 keeps, dexterity 2 loses on a d20 of 1), `test_draconians_venom` (a save made at 14 with the bonus -4 counted, nothing drawn; failed at 13: 3d6, the target's save, 0x34 on the target and not the holder; a NULL target stops) and `test_draconians_stops` (no selected member); `test_dark_queen.c` lists both ids in its ported list. Mutants (16 tried, each fails a test): distance `>= 1`; `% 3` unsigned; dexterity `- 2`; dexterity compared unsigned; the cursed test on +0x32 (readied), none; no spell test; no item test; the slot not cleared (the bow case); the hammer test before the words; the d20 after the item and cursed tests; the venom's bonus 0 and +4; no 3d6; the venom on the holder; no lost-weapon append. Flow `draconians` (checks.md) agrees on both cases.

Part 36a (`dqk-36a-breath`): the dragons' cone breath, in `queen_effect.c` (the kind `COK_FX_QUEEN_BREATH_CONE`, not `applied_only`: 7e76:12a1 has no flag test) with the rows of 0x53, 0x54, 0x55, 0x60, 0xb4 and 0xca on it (0x53 is part 38's and 0xca part 37's: their rows are ported here with the routine they share, decisions.md). The breath runs on event 0x0e. The holder's node is the count: round 0, or a value above 3, sets it to 3 first, and each breath takes one; a value of 0 breathes nothing, with no draw. The aim is the computer's Hold Person (0x17, `queen_targets`) by the selected member (outside a battle the camp's picker, `2d99:0fd1`, is a stop). The cone (`queen_cone`) runs from the holder's cell to the spell's, with the width and length of its id: Fire 3 by 9 (0x53, 0x54), cold 3 by 7 (0x55), acid 1 by 6 (0x60), death 1 by 8 (0xb4), and 0xca's d2 (`1df9:044d`) picks a paralysis of 4 by 5 (the damage type left stale) or the cold. Every target must be on the other side from the holder (`51c2:08fd`); one on the holder's own side cancels the breath: no words, no damage, no turn end, the value kept. Otherwise the word "breathes ..." is said (row 10, waited), the holder turns to the first target (`5837:16dd`, a stop where no wedge holds it), the missile flies to that target's cell (not the spell's), and each target saves, type 3, bonus 0: a failed save takes the holder's maximum hit points (+0x89) and a made one half (`148f:2214`). 0x53 takes 24d10 + 12 instead (the dice count kept in `rolls.dice`). 0xca paralyses its failed saves on either branch (0x34 for 10 minutes, value 0x0c, "paralyzed", `148f:252c`), its cold one too: the original's quirk, kept. The value drops by one and the turn ends (`51c2:0c11`). 0x49 (`78e4:10c5`, `applied_only`, value 0x20) cancels breath damage (type & 0x20) on event 6; 0xa5 (`78e4:316c`, not `applied_only`) cancels all on events 5, 6 and 9. The breath's stops are cited: `dqk 2d99:0fd1`, `dqk 52db:1f78` (no selected member) and `dqk 5837:16dd` (no wedge holds the first target: the original loops for ever). Tests: `test_queen_fight.c`'s `test_breath_cone_fire`, `_value`, `_side`, `_kinds`, `_baldric`, `_protect` and `_stops`; the aim draws, so each searches the seeds from 1 at which it finds the cone's targets, and the fire test pins the RandSeed. `test_dark_queen.c`'s words at their DS offsets (`breathes %s` at 8772, Fire 8753, paralysis 8758, cold 8762, acid 8767, death 876c, paralyzed 877e) and its ported list (eight ids). Mutants: 16 tried, 14 caught. `>= 3` for `> 3` is equivalent (a value of 3 stays 3). The missile at the spell's cell is not caught: the flight draws to the screen and restores it, and the view does not tell the cells apart (open in DARK-QUEEN.md). Check: flow `breath_cone` (checks.md): the RED DRAGON x2 at the menus after 3 and 6 E, and the chromatic dragon's 0xa5 on ROARK. No golden change (Dark Queen files only). Stopped: the three cited above and the undefined reads of a NULL target (`dqk 7e76:1447`).

Part 36b (`dqk-36b-breath2`): the dragons' steam, poison and lightning breath, in `queen_effect.c` (the kinds `COK_FX_QUEEN_BREATH_WIDE`, for 0x5a and 0xcc, and `COK_FX_QUEEN_BREATH_BOLT`, for 0x5b; their rows in `rules_dark_queen_magic.c`, none `applied_only`: neither reads its removing flag, and the handlers run on the node they are given). The aim is the selected member's (DS:ad67: NULL is a stop, `52db:1f78`) and a battle's (outside one, the camp's targets stop, `2d99:0fd1`). 0x5a and 0xcc (`7e76:0ebf`, the GREEN DRAGON's poison and the SEA DRAGON's steam; event 0x0e): the flag (images) is set, then in round 0 only the node's value is 3 (no cap: a value of 0xff stays 0xff and is 0xfe after a breath, from round 1 on); at 0 nothing happens. The computer's aim (spell 0x82, `queen_targets`) and then `queen_cone` with width 0xff and length 3 from the dragon's cell to the spell's (`849a:19ff`, no side test): no target, no words, no turn end. Else "breathes steam" (DS:871b) or "breathes poison" (DS:872a) (row 10, waited), the turn to the first target, the panel, the pose (image 1), the missile (slot 0x13, 1 frame, delay 0x1e) to its cell; each target saves by type 3 (bonus 0) and takes the dragon's maximum hit points (+0x89) or half (save kind 2, `queen_cast_damage`). The value drops, the turn ends. 0x5b (`7e76:10ab`, the lightning; event 0x0e): in round 0 or above 3 the value is 3 (a cap; at 0 nothing happens and the flag is not touched); the damage type is 0x24 before the aim, Lightning Bolt's (spell 0x33, the computer's area aim, picked "as empty too": done with no target is no words and no turn end). Else "breathes lightning" (DS:873a, waited), the turn to `spell_targets[1]` (NULL is a stop: `5837:16dd` reads it through NULL, cited `7e76:10ab`), the panel and pose, the sound 9, the missile (slot 0x14, 4 frames, delay 0x32) from the dragon's cell to the spell's, then `queen_bolt` (9, the dragon's maximum hit points; the walk and each hit's save by type 4 are `queen_bolt`'s, which this does not add to). The value drops, the turn ends. A direction with no wedge is a stop (`5837:16dd` loops for ever). Tests: `test_queen_fight.c`'s `test_breath_wide_poison` (the cone's two targets, a's save by type 3 pinned over 200 seeds, the turn and the flag), `_value` (round 1 and round 2 with 0xff, the value 0 with no draw), `_reach` (the cone of length 3, with a target that length 4 would add), `_steam` (the dragon alone: done clear), `test_breath_bolt_lightning` (the sound, the type, the bolt's hits over 60 seeds), `_value` (round 1 with 0xff, 2 and 0), `_empty` (the dragon alone: the type 0x24 is set before the aim and kept), `_reach` (the walk of 9: a record 9 cells on from the aim's cell is hit, one 10 on is not) and `test_breath_stops` (both kinds, outside a battle and with no one selected); `test_dark_queen.c`'s words (871b, 872a, 873a) and its ported list (0x5a, 0x5b and 0xcc). The NULL first target is not reached in the layouts tried (a lone dragon, a lone target): a done aim listed its cell's combatant there, so the stop is cited, not tested. Checks: flow `breath_bolt` (checks.md): the real BLUE DRAGONs (82) with 0x5b, the first breath after 11 E. No golden (Dark Queen files only). Stopped: the NULL first target (cited, `7e76:10ab`) and the stops above.

Part 36e (`dqk-36e-resist`): magic resistance, `148f:02ed` (124 bytes), the Dark Queen's roll at events 6 and 9 (`effect.c`'s `dispatch_event`, under the rules' `resist_word`; COK and Death Knights keep their byte roll). A holder with MR at +0xcc rolls one d100 whenever an effect is pending or the damage is magic, with no test of the amount. The chance is MR + 5 * (11 - level) as a signed word: a level above 11 takes it below MR (to 0 or below, never resisted), and MR 255 at level 1 is 305, always (a byte would wrap it to 49). The level is `177e:1900` for the selected character, uncapped: `effect.h`'s `spell_level` hook, which `adventure.c` sets to `queen_spell_level(game, spell, false, ...)`; with no selected character its stop passes through (the original's NULL read). Part 52d (`queen_resist_level`): where that would stop for a kind above 4 with no item giving 6 (spell 0, no spell being cast: DS:b2ea is 0 from each battle's setup, `59c7:1ef9`, and after each cast, `849a:1851`; 177e:1900's [bp-2] is never set), the level is 44. Measured in the original by forcing that path, 11 samples of the stale byte: 44 seven times, 176 twice, 47 and 139 once each; at 44 the chance is the resistance less 165, so it is below 1 but for the seven monsters above that (the BEHOLDER and the CHROMATIC DRAGON at 255, chance 90, and the five HEADs at 170 to 210, chance 5 to 45), and the d100 is still drawn (part 52's decision 1, the value taken). A roll at or below the chance zeroes the damage word and its byte and clears the pending effect, but for 0x5b and 0x52 (`resisted_pending`). The holders of magic resistance, by their MR: part 36 (14, 56, 57, 62, 65, 67, 71, 74, 77, 87, 88, 91); part 37 (4, 40); others (21, 24, 78, 81, 86, 89, 90). Tests: `test_effect.c`'s `test_dark_queen_resist` (MR 0 with no roll; the chance at 55 resists and 56 does not, one d100 each; magic damage with no pending rolls; no pending and no magic does not; 0x5b and 0x52 kept; MR 255 at level 1; level 15 with MR 10 never; the hook's failure and a NULL hook's stop) and `test_queen_fight.c`'s `test_resist_level` (the adventure's hook: uncapped, 0x25 where the cap gives 0x1f; with none selected, the stop). The mutants that fail: the amount test kept, the byte chance, `>=` for `<=`, the unsigned compare, no roll for magic damage, 0x5b cleared, amount16 kept, the capped level. The flow `resist` (`checks.md`): Cone of Cold at the SPECTRAL MINION (MR 20, chance 30 at mage level 9: not resisted, 92 -> 75) and at the SKEL WARRIOR (MR 90, chance 100: resisted, 60 stays), each on the original's tail and eclplay's turn mark 03. Stopped: none new.

Part 36f (`dqk-36f-aurak`): the AURAKs' breath and energy bolt, in `queen_effect.c` (the kind `COK_FX_QUEEN_AURAK`; its row in `rules_dark_queen_magic.c` is not `applied_only`: the routine never reads its removing flag). 0x97 (`78e4:259d`, 736 bytes) is on no event list, and no code pushes it as an id: the scan of every overlay and root segment finds the constant only in 0xa0's routine (`78e4:2f13`) and 0xa3's (`78e4:311e`), both of which remove the node with `148f:017d(c, 0x97, NULL)`. 017d runs a handler only for a node of flag 1 (`148f:01cd` skips the call while the flag byte is 0), and both AURAK holders' MONCHA nodes (AURAK DRACONIAN 77, ENCHANTED AURAK 91) have flag 0; nothing re-adds 0x97 with flag 1, and neither 0xa0 nor 0xa3 adds it. So only a flag-1 removal reaches it, and no ported path makes one. The routine is ported with repo tests and no flow, as 0x7c was in 35d; `docs/checks.md` has no entry for it, and part 36 has no flow for 0x97. The routine: the value is 3 in round 0; a first d100 above 75 returns at once; with a value, a second d100 at or under 25 breathes on the last combatant listed around the holder (range 1, any direction, size 1: the literal, not the holder's) on another side, "Breathes!", a type-3 save: made, 10 damage (save kind 0 does nothing to a saved hit); failed, 20 damage, then "is blinded" (0x21, 0 minutes, value 0, flag 0, a save of kind 0 not saved) and the holder's turn ends. The value counts down after a breath. Otherwise the bolts: the computer's aim (spell 0x82, the holder selected as caster) until two bolts are fired or no target is picked; each bolt is "Fires An Energy Bolt!" (the first only), the missile (slot 0x13, one frame, delay 0x1e) and 1d8 + 2 at the target; a target still active after the first gets a second bolt at once; the turn ends once any bolt is fired. Outside a battle the breath's list (`dqk 78e4:259d outside combat (5d71:07d7)`) and the aim (`dqk 2d99:0fd1`, the camp's picker) stop, cited; with no one selected the aim stops (`dqk 52db:1f78`, undefined). Tests in `test_queen_fight.c`: `test_aurak_reach` (a flag-1 node removed through `cok_effects_remove` runs it; a flag-0 one runs nothing), `_skip` (a first d100 above 75 is one draw, 75 itself is not above 75, round 0 sets 3), `_breath_failed`, `_breath_made`, `_round` (0xff to 0xfe), `_size` (the list's size is the literal 1), `_no_one` (the bolts when no one is listed), `_bolts`, `_felled` (the aim again after a kill), `_no_target` and `_stops`; `test_dark_queen.c` lists 0x97 among the ported ids and checks the words at DS:8412, 841c and 8427. The 16 mutants tried all fail a test: `>= 75`; a second d100 drawn with value 0; the first other-side combatant kept; the holder's own side breathed on; the list's size the holder's; the turn ended on a made save, not ended on a failed one, or ended with no bolt; 0x21 with 10 minutes; the save kind 2 on a made save; the second bolt re-aimed; the targets read before the done test; 1d8 + 1; no round-0 reset; the value counted down after the bolts, or not after a breath. Unverified: the bolts' damage type (the port reads `rolls.damage_type` as it is left, so a fresh battle says "from Magic"), and the high byte of 148f:199e's return, which the port takes as zero (the dice sum is at most 10; the return of 269b:0bd0 is not traced).
Part 37d (`dqk-37d-shadow`): the FIRESHADOW's immolation and ray, in `queen_effect.c` (the kinds `COK_FX_QUEEN_IMMOLATE` for 0xa1 and `COK_FX_QUEEN_SHADOW_RAY` for 0xc6; neither row is `applied_only`: neither routine reads its removing flag). 0xa1 (`78e4:2f61`, event 0x0f, the start of the holder's turn): the list round the holder (`cok_combat_list` at its cell, range 1, any direction, its size) is made, and "immolates" (row 10, waited) is said always, nobody near or not. The entries from the second are copied into an eight-word frame; a ninth and a tenth go over the saved BP and the return address, are burnt all the same, and the original hangs as it returns: the port burns them and goes on (2026-12-27; `dqk_demo`'s flow `fire`). Each copied record that can act (+0x18b) sets the damage type to 1 (fire) and, on the other side from the holder (`51c2:08fd`), takes 1d6 at kind 0 with no save (`148f:2214`, so no halving). Its damage is not measured in DOSBox-X (DARK-QUEEN.md's open findings). 0xc6 (`78e4:45e2`, event 0x0e, the fight turn): a value above 1, or any value in a round that is a multiple of 6 (`rolls.round % 6 == 0`), is set to 1; a value of 0 does nothing (no draw, no aim, the images flag untouched). Otherwise the images flag is set for the run and the aim is the computer's Hold Person (0x17, `queen_targets`) by the selected member, as the dragons' breath does (outside a battle the camp's picker, `2d99:0fd1`, is a stop; no one selected stops, `52db:1f78`). The line (`queen_cone`) is one wide and 13 long (the locals at `[bp-0x3]` and `[bp-0x2]`), from the holder's cell to the spell's. Every target must be on the other side from the holder; one on its own side cancels the ray (no words, no damage, no turn end, the value kept). Else "flashes ray" (row 10, waited), the holder turns to the first target (`5837:16dd`), the missile flies from the holder's cell to that target's (slot 0x13, one frame, delay 0x1e), and each target (a NULL one skipped) makes a save of type 3 (bonus 0, `148f:1886`), takes 4d4 (drawn per target) at kind 0, so a made save does not halve it, and a target at 0 hit points "is disintegrated" (`cok_combat_kill` with status 8, no body; a status of 6 to 8 already is kept, as `60f4:00eb` keeps it: a ready target the damage has killed stays 6). The value drops by one and the turn ends. Tests: `test_queen_fight.c`'s `test_shadow_immolate` (the say, the side, the inactive, the ten-listed stop), `test_shadow_ray_value` (the value, round 6, the aim that finds nothing), `test_shadow_ray` (two targets, the 4d4 each, the disintegration), `test_shadow_ray_made` (kind 0) and `test_shadow_ray_side`; `test_dark_queen.c` lists both ids. Mutants: 17 tried, 16 caught (the say only with someone near; the ally and the inactive not skipped; the damage type for enemies only; the ten-listed stop; the round test; the value cap at 2; the value of 0 not doing nothing; the dice once; kind 2; status 6; no disintegration; the turn not ended; the side test; its return). Not caught: the images flag left set after the ray, because `queen_targets` clears the flag at its start (as in the dragons' breath) so the port's flag is clear whatever `run` does. Check: flow `shadow` (checks.md), the ray only; the immolation has no flow case.

Part 53a (`dqk-53a-stops`): the level of a spell whose kind is above 4 (`177e:1900`'s `[bp-2]`, never set: `1986` jumps to `1a91`), in `queen_cast.c`. They are the thirteen reversed cleric spells (0x02, 0x04, 0x07, 0x26, 0x28, 0x2c, 0x38, 0x42, 0x44, 0x48, 0x4c, 0x67, 0x68), which only the computer casts; no monster holds 0x07, 0x48 or 0x67, and 0x38 is never chosen. The routine returns the byte the calls before left on the stack. It was logged in the original at every such call over the five monsters that cast them (FIRE GNT SHAMAN, THENOL PRIEST, VAMPIRE CLERIC, BAKALI SHAMAN, SAHGN PRIESTESS), and its writer read:
- the range (`849a:0f34`) and most durations (`849a:101b`) multiply it by 0, and a spell with no effect of its own (+0x0e 0) drops it in the apply (`849a:10f9`): no stop;
- Bestow Curse (0x2c) lasts ten minutes a level: 207 levels, 2070 minutes (0xcf, the last id of event 0x10's list, pushed by `148f:0512` for the touch's hit roll `148f:1771`);
- Curse's (0x02) effect has level 31: 0x37, the return address in the overlay manager's exit (`2d99:0234`) from `51c2:08fd`, capped;
- Cause Disease's (0x28) has level 10: the overlay's number, pushed by the same exit from the flight's last pose (`5837:09ab`);
- Cause Blindness's (0x26) and Bestow Curse's have the low byte of the overlay manager's segment, capped at 31 as a signed byte: it depends on the address DOS loads the game at. The port takes 31 (`STALE_LEVEL_LOADED`), a chosen value: the byte in the checks' box (`HOOK.COM` resident, the game's PSP 087b, the segment 2624: 0x24, capped), so that `dqk_fight`'s `reversed` compares it, and what 97 of the 256 bytes give. DOSBox-X without `HOOK.COM` loads the game at PSP 0813 (with DOSBox-X's own `[dos]` settings and from START.BAT too), where the byte is 0xbc, which is not capped: 28 to Dispel Magic. Only Dispel Magic (`7fd8:114e`) reads the level of these nodes (& 0x1f);
- where the caster is off the screen at the flight's end (no pose) the three are 31, 31 and, for the disease, 0 (the number of 5837's overlay); where the cast ends the caster's invisibility (`148f:1b2a`) 0x87, 0x87 and 0x8b (SI, the same at every cast logged). Measured with the monsters given 0x19 at each menu, and with `5837:0626` answering no.

The timers' walk (`1396:019f`, `timer_ends` in `dark_queen.c`) keeps the next node as read before a removal (`02b2`) and goes on from it (`031c`), whatever the handler took away before it: the AURAK's spent rage (0xa3) removes 0x97, 0xa0, 0xa1 and 0xa2, then the walk goes on to the node after it, and to the 0xa5, 0xa6 and 0xd5 appended where there was one. A next node that was freed too is followed by its bytes as they were (`1df9:03c1` only clears its bit). Two cases stop, cited: another node made in that removal (it may have the freed slot), and a freed node whose own minutes run out. Neither came in some 9000 random runs. An enemy removed after a battle (`75cc:11b0`) is also forgotten by the spell's targets and the pending death lists (`cok_cast_forget`), so an ENCHANTED BOZAK left in a list past its battle meets the list's cited stop.

Part 37e (`dqk-37e-greenfire`): the FIRESHADOW's skin, green touch and green fire, in `queen_effect.c` (the kinds `COK_FX_QUEEN_SHADOW_SKIN`, `COK_FX_QUEEN_GREEN_TOUCH` and `COK_FX_QUEEN_GREEN_FIRE`, rows `0xc5`, `0xc9` and `0xc4`, none `applied_only`). 0xc5, the shadow's skin (`78e4:4596`, event 5: the target's damage roll, the holder the struck FIRESHADOW): from a distance above 1 (`51c2:0b26`, the holder and the selected member) the damage is kept; else the item struck with (`07d4`, `struck_item`) with a bonus of 0, or none readied, does no damage. A cursed bonus (0xff) is not 0 and keeps the blow. 0xc9, the green touch (`78e4:4873`, event 4: the attacker's damage roll before it is taken): the holder's combat target (+0x40, then +0x0b; NULL is a stop) saves (`148f:1886`, type 4, bonus 0); made, nothing. Else 0xc4 is added for one minute, value 0, flag 1 (`148f:19c2`) unless the target has one; with damage, "is engulfed in green fire!" for a target at 0 hit points, else "is turning to green fire!" (row 10, waited). The green fire (`78e4:445c`, the kind `COK_FX_QUEEN_GREEN_FIRE`, row `0xc4`, no flag test) runs when its node's minutes run out (`dark_queen.c`'s `pass_time`, a flag-1 removal): status 4 or 5 becomes 6; a holder at 0 hit points or at or above its maximum (+0x89) does nothing more; curing (DS:b184) does nothing and adds nothing; the rest flag DS:b7fb is read as 0 (set only around the camp's `1396:0d7d`). Else 1d8 of fire (`148f:199e`, `148f:2214`, kind 0, not saved; outside a battle the camp's damage stops, `dqk 148f:2214 outside combat`); with damage and status not 3, a holder at 0 says "is engulfed by green fire!" in a battle or is killed with it outside (`148f:00d4`), one with hit points says "is turning to green fire!". With hit points it is re-added (`again`: 1 minute in a battle, 10 outside, value 0xff, flag 1). The timer walk ends a record's pass after removing its last node, as the original's (02b2, 031c) does: the re-added node waits for the next round where 0xc4 was the last node, and burns again in the same round where a node followed it (measured; see DARK-QUEEN.md's open findings). Tests: `test_queen_fight.c`'s `test_greenfire_skin` (adjacent with no weapon, bonus 0, bonus 1, bonus 0xff; two cells off kept) and `_touch` (a made save drawing once; a failed one with damage, without damage, with the second node not added; a target at 0 hit points; a NULL target stop); `_burn` (a hurt holder burned and re-added for a minute; taken to 0 in a battle, said, status 6, not re-added; full hit points, 0 hit points and curing: nothing drawn or added; outside a battle the camp's damage stop) and `_timer` (through `cok_dark_queen_round_clock`: 0xc4 alone burns once and is re-added; with a node after it, twice); `test_dark_queen.c`'s ported list (0xc4, 0xc5, 0xc9). Mutants (6 tried on the kept code; all caught): 0xc5 distance `> 0`; 0xc5's cursed bonus read as `<= 0`; 0xc9's save type 0; flag 0; the say without damage; no second-node test (the node always added). The burn's (7, all caught): `>` for `>=` at the maximum, curing ignored, the re-add at 0, no re-add, 10 minutes in a battle, the damage type 0, and the walk going on from the kept node's link after a last node; the battle kill at 0 hit points for the say is not caught (the damage has already laid the body and set status 6; only the say's wait differs). Flow `greenfire` (checks.md): the skin case agrees.

Part 37a (`dqk-37a-golem`): the IRON GOLEM and the fire monsters, in `queen_effect.c` (the kinds `COK_FX_QUEEN_GOLEM`, `COK_FX_QUEEN_COLD_DOUBLE`, `COK_FX_QUEEN_FIRE_FED`, `COK_FX_QUEEN_FIRE_SHIELD`, `COK_FX_QUEEN_MINION_BURST`; the rows `0x4f`, `0x86`, `0x87`, `0x70`, `0x85`) and the rows of the need (`0x3c` `0d8c`, need 3; `0x7d` `210a`, need 2: `COK_FX_QUEEN_NEEDS_BONUS`), the type cancels (`0x5d` `1347`, `COK_FX_QUEEN_TYPE_CANCEL`, value 1, not applied_only) and the disease's cancel (`0x4c` `10f3`, `COK_FX_CANCEL` 0x22, applied_only). `0x4f` (`78e4:1115`, events 6 and 9, no flag test): with fire and magic (type 9) the golem says "Is Healed." (row 10, waited) and its hit points take the damage word added as a word (no wrap): the maximum (a byte) when the sum passes it, else the sum's low byte; electricity (4) adds 0x2a raw (3 minutes, value 0xff, flag 0: no event 9, no save) and says "is Slowed"; the damage and pending effect are cancelled after either (00a1(0), always). `0x87` (`78e4:2228`, event 6): with fire the hit points take the damage's low byte as a byte (a sum past 255 wraps, then the cap), "is healed" when magic is also set, and the fire is cancelled; the golem's heal is a word, the minion's a byte. `0x86` (`78e4:2214`): cold doubles the damage word. `0x70` (`78e4:1b39`, the fire shield, event 5, applied_only): the holder's attacker (the acting record, a monster's too: `golem_attacker` finds it through the combatants) at distance 2 or more does nothing; else the damage word doubles and stays doubled, and above 0 (signed) the attacker takes it as magic from spell 0x55 ("gets zapped", row 10, waited, 148f:2214 with kind 0, not saved); the damage type, the spell and the holder's own damage (the old word) are restored whatever the cast did; a negative damage is left doubled (the original's quirk). `0x85` (`78e4:2152`, the FIRE MINION's burst, on no event list: only a repo test's `cok_effects_run` or a flag-1 removal reaches it, decision 2): the holder's cell is the spell's, queen_burst (radius 1, slot 0x19, sound 0x0c), then each combatant round the cell from the second listed takes 1d6 of fire (type 1, `rolls.dice` 1). The heal's words are "Is Healed." (the golem, DS:83a2) and "is healed" (the minion, DS:4221), and "is Slowed" is "is %s" with "Slowed" (DS:83ad, 6b15). The tests (`test_queen_fight.c`'s `test_golem_*`: rows, heal, slow, event9, cold_double, fire_fed, fire_shield, minion_burst) pin each case and the mutants named in the commit. Check: flow `golem_fire` (checks.md): the IRON GOLEM's and the FIRE MINION's cold (the cone's tails), the IRON GOLEM's strike (the need), the DARK WIZARD's strike (0x70 runs on 0 damage: a Mirror Image takes the blow first, so no zap) and Fireball with the FIRE MINIONs on the ground (its burst is at BALTHIR's cell: 0x87 is not reached). The zap (a party or a monster attacker) and 0x87 are repo tests only. The stops that are replaced: `78e4:0d8c`, `210a`, `1347`, `10f3`, `1115`, `2214`, `2228`, `1b39`, `2152` (the last with no stop: repo tests only).

Part 37b (`dqk-37b-spiders`): the spiders' poison and the UMBER HULK's gaze, in `queen_effect.c` (`spider_poison`, the bite `7e76:05b9`, for 0x40 and 0x56, the kind `COK_FX_QUEEN_POISON_BITE`; `spider_gaze`, `78e4:0f6b`, for 0x46, the kind `COK_FX_QUEEN_HULK_GAZE`; their rows in `rules_dark_queen_magic.c`, all `applied_only`). The bite reads the holder's target (+0x0b, kept in DS:bce3). A target holding 0x92 adds its value to the bonus, and a negative bonus becomes 0 instead: 0x40 saves at bonus 0, 0x56 at -2. The target saves by type 0. A failed save adds 0x37 (value 0xff, no minutes, flag 0) with "is POISONED", then the pause, and a target holding 0x37 is killed (`cok_combat_kill`, status 6, "is killed"); a made save says "is Unaffected" and adds nothing. 0x37 does nothing itself. 0x40 runs on event 3 only (the second slot's blows), 0x56 on events 2 and 3. A NULL holder block returns; a NULL target is undefined (`177e:1734` reads it through NULL). Poison (0x44, in `queen_band_c.c`) now runs 0x40's bite on its caster's target, where it stopped at 0x40's cite before. The gaze runs on event 0x0e. Its aim is Poison's targeting from the selected member (DS:ad67), and the first target is gazed at only at distance 1 (`51c2:0b26`, below 2). The damage type 0x10 is left in DS:bebd for 0x7e's save (35a), "gazes..." is said with no wait, and the missile (slot 0x14, 4 frames, delay 0x2d) flies. A save of type 4 made ends it, and so does a target holding 0x7e. Else 1d10 + 2 minutes of 0x23 (confusion) with the holder's byte at +0x66 as its value and flag 1, "stares blankly". The turn is not ended. Tests: `test_queen_fight.c`'s `test_spiders_bite`, `_events` and `_gaze` (no test reaches the distance-2 branch: the aim never picks such a victim), and band c6's `test_band_c6_poison`, whose draws now include the bite's save. About 14 hand-made mutants were caught (the implementer's count; the list was not kept). Check: flow `spiders` (`checks.md`): WHISPER SPIDER x2 (0x56) agrees at 2 and 6 E, with WALKER KEYS poisoned and killed at 6 E; UMBER HULK x2 (0x46) agrees at 10 E, with BALTHIR confused (12 minutes, value 1, flag 1). The hulk on a 0x7e holder, the second-slot 0x40 and the failed bite's exact draw count are not in the flow or pinned (`DARK-QUEEN.md`). No golden change (Dark Queen files only). Stopped: `dqk 7e76:05b9` (a NULL target, undefined).

Part 37c (`dqk-37c-engulf`): the SHAMBLING MOUND's damage and engulf and the GIANT SQUID's engulf, in `queen_effect.c` (the kinds `COK_FX_QUEEN_MOUND_SHOCK` 0xad, `MOUND_SAVE` 0xae, `HALF` 0xaf, `ENGULF` 0xb0 with value 0 and 0xd0 with value 1, `SMOTHER` 0xb1, `HELD_FAST` 0xb2 and `SQUEEZE` 0xb3; their rows in `rules_dark_queen_magic.c`, none `applied_only`). 0xad (`78e4:3842`): lightning cancelled with its pending effect, a d8 drawn and not used, the mound healed 8 with no cap. 0xae (`78e4:386c`): fire or cold, a type-4 save; a save made with the spell's save kind non-zero takes no damage, else half. 0xaf (`78e4:38c4`): the melee damage halved, signed. 0xb0 and 0xd0 (`78e4:38d5`, `4a8d`; the squid's d10 first, 5 or more is nothing): on two hits in slot 1, an active target without 0xb2, 0xb1 or 0x96 is engulfed ("engulfs", or "constricts" for the squid, on row 12 with a wait): 0xb2 (value the target's combatant index, `5837:0b79`, flag 0) runs at once, then 0xb1 (2d4 turns), and 0xb3 goes on the holder (flag 1). 0xb1 (`78e4:3a1f`) counts down at each start of turn, and at 0 the holder "Suffocates" (killed). 0xb2 (`7e76:0dc6`) leaves the block's movement 0 at the round's start; its DS:b7f5 branch is dead (b7f5 is only ever written 0), and rolls.rate is kept, since its clear never runs. 0xb3 (`78e4:3a4d`): on the holder's fight turn, while both are up, a squeeze from behind (two attacks of 2d8) that ends the turn; when the victim is down or the holder is not, the release (0xb2 and 0xb1 off the victim, the movement back, 0xb3 off the holder). With a NULL target and flag 1 the original recurses (`148f:017d` runs the handler before unlinking): the port stops undefined, citing `78e4:3af9`; flag 0 removes the node. The squeeze's own turn end (`51c2:0c11`) matters when its first blow drops the victim: the strike stops with an attack left, so `cok_combat_attack` does not end the turn, and without it the holder would fight on (the drop path: 0xb3 off the holder, its release first, then 0xb2 and 0xb1 off the victim; measured at the mound's 29 E). Measured in DOSBox-X by the `engulf` flow (`docs/checks.md`).

Part 37f (`dqk-37f-spore`): the GAS SPORE, in `queen_effect.c` (the kinds `COK_FX_QUEEN_SPORE_BURST`, `COK_FX_QUEEN_SPORE_TOUCH` and `COK_FX_QUEEN_SPORE_DISEASE`; their rows in `rules_dark_queen_magic.c` are not `applied_only`). The burst (0xb6, `78e4:3bda`, event 0x0d, the holder's death): a holder with 0xc2 (it has touched) does nothing. Else "explodes." (row 10, waited), then the combatants within 2 of its cell (range 2, any direction, its size) are listed; their indices from the second on are copied to a frame of eight words first (with more the original spares the ninth and tenth, whose words are 177e:1734's node pointer, overwritten by each 0xb7 test before they are read, and hangs from the twelfth on, over the saved BP; the port hits them all). Each makes a type-2 save (148f:1886, bonus 0; a spore's too), and each without 0xb7 takes 6d6 (148f:199e, 148f:2214's kind 2: a made save halves it). The holder is then inactive with status 6 and its body drawn; the kill draws it again after the event (148f:00d4, and the strike's report), a no-op only where a body was laid (`kill_finds_body`, a party member's): a monster such as the spore is drawn twice, in the original as in the port (the flow's 37 draws agree). The pending lists run last. The touch (0xb8, `78e4:3d76`, events 2 and 3): the holder's combat target (+0x40, then +0x0b, kept in DS:bce3) gets 0xb9 (0x5a0 minutes, value 0xff, flag 1) and "is Diseased" unless it holds 0x4c; the holder gets 0xc2 (flag 1) and dies (148f:00d4, the empty text), with no burst. The disease (0xb9, `78e4:3e15`, on no event list) kills its holder on a flag-1 removal, "dies from disease"; a removal with flag 0, or a run that is not a removal, does nothing. Measured: the cure kills. Cure Disease and Heal remove 0xb9 with its flag-1 handler after "is Cured", and the death follows (the probe `cure`). 0xb7 and 0xc2 are rows of `COK_FX_NOTHING`. Tests in `test_queen_fight.c`: `test_spore_burst`, `test_spore_touch`, `test_spore_disease`, and `test_hit_event` (the touch runs there now); `test_dark_queen.c` lists 0xb6, 0xb8 and 0xb9 among the ported ids. The burst's draws from its seed are 33 in the flow (the waited texts, four for each damage text, the body's nine flashes); the repo tests check that count, not each draw. The flow is `spore` (see [DOSBox-X checks](checks.md)).

Part 37g (`dqk-37g-pudding`): the BLACK PUDDING's skin and dissolving touch, the DISIR's hide and venom, crippled and the hardy save, in `queen_effect.c` (the kinds `COK_FX_QUEEN_DISSOLVE`, `PUDDING_SKIN`, `DISIR_HIDE`, `DISIR_VENOM`, `CRIPPLED` and `HARDY_SAVE`; their rows in `rules_dark_queen_magic.c`: 0xba, 0xc1, 0xcd, 0xce and 0xcf not `applied_only`, 0x61 `applied_only`). 0xba (`78e4:3e36`, event 4, the attacker's damage roll): the target's readied armour (a type whose first byte is 2 in `item_types`) loses a bonus, said "is Disolving" (the types 0x23, 0x24 and 0x26 go one step further, to -1), or is dissolved ("Dissolves") and removed (`cok_character_remove_item`); any armour touched makes the damage 0. After a removal the walk ends: `177e:13d2` writes 0 in the freed armour's link, which `78e4:3f30` reads (part 52d; read in the disassembly, not measured in DOSBox-X), so the damage is 0 and a readied armour after it is not touched. 0xc1 (`78e4:4223`, event 5): `needs_bonus(0xff)`, then with no struck weapon and no magic the damage is 0. 0xcd (`78e4:49c2`, events 6 and 0x0c): with fire the damage is a fifth less (signed, rounded toward zero) and the save roll 4 better. 0xce (`78e4:49e4`, events 2 and 3): a failed type-0 save says "is crippled by venom", removes an earlier 0xcf and adds 0xcf for 1d4 minutes (value 0xff). 0xcf (`78e4:4a68`, event 0x10): the attack roll against the holder is one less; its removing branch is tested inside. 0x61 (`78e4:140c`, event 0x0c, `applied_only`): TASSLEHOFF's and DAWNSHINE's hardy save, types 4 and 2 only, with the constitution band's bonus (+1 to +5); outside 4..20 the bonus is the uninitialised local, stopped as `h_constitution_save` does it (`dqk 78e4:140c`). `effect.c`'s `h_constitution_save` is not changed (shared). Tests: `test_queen_fight.c`'s `test_pudding_dissolve`, `_skin`, `_hide`, `_venom`, `_crippled` and `_hardy`; `test_dark_queen.c`'s ported list. Mutants (14 tried, each fails a test): 0xba threshold -1 for all; unsigned bonus compare; found only on removal; no undefined stop; 0xc1 without 0d35; 0xc1 magic test inverted; 0xcd /4*3; 0xcd unsigned; 0xcd no save +4; 0xce save type 4; 0xce no old-0xcf removal; 0xcf attack roll +1; 0xcf removing branch dropped; 0x61 with type 0; 0x61 bands shifted. Check: flow `pudding` (checks.md): BALTHIR's strike at a BLACK PUDDING (the skin, no damage), and the PUDDINGs' and the DISIRs' menus after 12 E. Nobody is crippled by then, so 0xcf is repo-tested only; 0x61 has no flow (its holders join by ADD NPC, which stops).

Part 37h (`dqk-37h-sea`): the EYE OF THE DEEP's ray, the GIANT ANEMONE's sting and acid, and the troll's regeneration, in `queen_effect.c` (the kinds `COK_FX_QUEEN_EYE_RAY`, `ANEMONE_STING`, `ANEMONE_ACID` and `REGENERATE`; their rows in `rules_dark_queen_magic.c`, none `applied_only`). 0xd1 (`78e4:4bec`, event 0x0e, every fight turn): the aim is the computer's Hold Person by the selected member, cones of width 2 and length 3 from the eye's cell (`queen_cone`); every target must be on the other side (else no words and the turn kept). Then "gazes", the turn, the missile, and each target's type-0 save (no bonus) with 0x34 for 2d4 minutes, value 0xff, flag 0, "is stunned by the Eye of the Deep's Blinding Ray" (a made save: "is Unaffected"). The turn ends; the images flag is set for the run and the damage type is 0. 0xd3 (`78e4:4def`, events 2 and 3, on the attacking ANEMONE's chain): a type-0 save of the holder's combat target (+0x40, +0x0b: the one it struck, kept in `rolls.target`); a failed one takes 1d6 onto the damage word (drawn after the save, unread after the blow), then 0x34 for 3d6 minutes, value 0x0c, "paralyzed by poison". 0xd4 (`78e4:4e63`, events 2 and 3): 0512 looks for it on the attacker's combat target, not the attacker (`148f:0742`; `effect.c`'s `acting_holder` under the rules' `acting_id`, which only the Dark Queen sets: shared code, Champions and Death Knights unchanged), so a blow that strikes an ANEMONE runs it, and the selected member (the attacker, 52db:18d6) is squirted if its target is within 1 and the damage word is 15 or less: "is squirted by anemone's acid!", 3d4 on the selected with the word type 0x100 ("from Acid", via `queen_cast_damage_typed`), the damage byte 0 for the events and restored after. 0xb5 (`78e4:3baa`, event 0x13, the round's end): with enemies up (`combat.sides[1]`), the holder is healed by 1 if hurt (`cok_effects_heal`, only hurt), "is partially healed" or "is fully healed". Tests: `test_queen_fight.c`'s `test_sea_eye` (the aim seed searched, the saves forced by effect 0x76, the made case's seed pinned at 1), `_eye_side`, `_sting` (the d6 and 3d6 pinned by the seed; the combat target, not a stale `rolls.target`), `_acid` (0xd4 on the struck one, not on the attacker; distance 2, damage 16 and no combat target nothing; no combat record a stop), `_damage_text` (0x100 Acid, 1 and 9 Fire, 0 and 8 Magic, 3 nothing; a byte Electricity) and `_regenerate`; `test_dark_queen.c`'s ported list (0xb5, 0xd1, 0xd3, 0xd4). Mutants (11 tried, all caught): the eye's save type 4, its minutes 1d4, its turn not ended; the sting's d6 not drawn and value 0xff; the acid at more than 16; the acid on the target; the type not restored; the text from the byte; the regeneration without the sides test and with only_hurt 0. Checks: flow `sea` (checks.md): the EYE's fight agrees with the original at 3, 6 and 11 E (its ray never fires there: the 0x34 of value 6 is its Hold Person, value the caster level), the acid on BALTHIR's strike at an ANEMONE agrees (9 from Acid, 13 draws),, the ANEMONE's own blows on BALTHIR next to it sting him twice in agreement (95, [0x34, 11, 0x0c, 0]), and the troll's regeneration agrees (29 at the round's end). Stopped: none new.

Part 37i (`dqk-37i-beholder`): the BEHOLDER's rays and spells, in `queen_effect.c` (the kind `COK_FX_QUEEN_BEHOLDER`, its row `[0x75] = {0x10a3, COK_FX_QUEEN_BEHOLDER}` in `rules_dark_queen_magic.c`, no flag test; the handler table's stub `2d99:10a3` jumps to `52db:4fd1`). The turn (event 0x0e, the computer's fight turn, before queen_fight's movement and attack, which go on: the rays do not end it): the block's target is cleared and picked (`52db:4f32` with flag 1: the pick, `52db:3d9e`, pushed as (holder, 0xff, 0, flag, 0): `cok_combat_pick_target` with range 0xff, its flag 0, no allies, and 4f32's flag as its force, so the first pick has no second pass with sight not blocked and every pick takes the attack test; a target found is sighted from the holder's cell, `5d71:0328`, which sets done only). Then up to four acts (count 4). Each reads the target and its distance (`51c2:0b26`, the hook, a NULL target too) and does the first of: the disintegrate ray (distance 2 or less, save type 3, "is disintegrated", status 8), the flesh to stone (3, type 1, "is Stoned", status 7), the death ray (4, damage type 0x48, type 0, "is killed", status 6), Cause Serious Wounds (5, 2d8 + 1 with `rolls.dice` 2 and the spell 0x42, no save); each ray once a turn, its missile (slot 0x13, one frame, delay 0x1e) and then a repick (flag 0). Else Fear (0x54), Slow (0x37), Sleep (0x15), each once in that order, as `queen_cast` (ai, announce); else nothing. The loop ends at count 0 or with no target. Measured by the flow `beholder` (see `checks.md`): the menus after 2 and 6 E agree with eclplay. Not measured: the rays (no band reached them), the pick's sight, Fear and Sleep. Repo tests in `test_queen_fight.c`: `test_beholder_rays`, `_bands`, `_wounds` (400 seeds), `_saves` (200 seeds), `_spells`, `_none`, `_unseen` (an invisible target refused by both picks), `_walled` (a target behind a wall: the first pick's force), `_columns` (each ray's save column and kill status), `_kept` (a saved target kept by the repick, RandSeed pinned); `test_dark_queen.c` lists 0x75 among the ported ids. Unverified: the repick after a spell (not observable with the repo fixtures); the block's target clear at the turn's start is redundant with the first pick's force.

Part 38a (`dqk-38a-weapons`): the power-0 weapons, in `queen_effect.c` (the kinds `COK_FX_QUEEN_HOOPAK`, `DISRUPT`, `DRAGONLANCE`, `DRAGON_SLAYER` and `VORPAL`; their rows in `rules_dark_queen_magic.c`: `applied_only` on the mace and the vorpal blade, none on the others). Each is an item's effect (+0x37) with power 0 (`queen_view.c`'s `queen_item_power` adds it when readied). 0x83 (`7e76:0c28`, the Hoopak, events 4 and 0x0a, no flag test): the target is measured from the holder (`51c2:0b26`); within a square the damage word is 1d6 (counted) plus the strength damage bonus, plus the readied weapon's bonus (+0x30, unsigned: a cursed 0xff adds 255) and 2, and the strength hit bonus is added to the THAC0 (+0x18d, set first to the base +0x87); two squares off it is 1d4 plus the bonus and 1, with the dexterity missile bonus on the THAC0. No readied weapon adds no bonus (the original adds an uninitialised local). 0x93 (`7e76:0d36`, the Mace of Disruption, event 4, applied_only): an undead target (+0xc7 & 0x20) takes the damage word doubled, no draw; else the target is killed ("is disrupted", status 8) when its +0x5c word is not 0, or when it holds 0xc6 and a d2 comes up 1 (drawn only then; a 2 leaves the word test). 0xc8 (`7e76:0ded`, the Footman's Dragonlance, event 4, no flag test): a dragon (+0xc8 & 0x80) takes the holder's hit points (+0x198) as the damage word. 0xd6 (`7e76:0e24`, the Long Sword +3 Dragon Slayer, events 4 and 0x0b, no flag test): with the holder selected and a dragon target, 3d12 (counted) plus the strength damage bonus plus 6 (three draws), or with the target holding 0x54 (the RED DRAGON's breath) 6 more on the word and no draw; with the selected member a dragon at event 0x0b (the attacker), the attack roll (DS:bec5) gets 3 more, which has no effect: each caller of event 0x0b (`52db:1588`, `7fd8:38cc`, `849a:123f`) then calls `148f:1771`, whose d20 overwrites the roll (`148f:1799`); ported as read. 0x73 (`7e76:0b74`, the vorpal Long Sword, event 2, applied_only): on a critical (`rolls.critical`), a target without +0xc8 & 0x20 is beheaded ("is beheaded", status 6). The holder's combat block and target are read through NULL where the original does (stops, cited). The undead case's comparison: the baseline strike with no effect takes SKEL WARRIOR 60 -> 57; with the mace it takes 60 -> 53, which fits the doubled word (14) halved by SKEL WARRIOR's own 0x42 (inferred). Tests (`test_queen_fight.c`): `test_weapons_hoopak` (both distances, both events, a cursed bonus, the stop, outside a battle), `_disrupt` (undead, a removal, neither with no draw, a +0x5c word, the d2 with 0xc6, the NULL target), `_lance`, `_slayer` (the 0x54 and no-0x54 draws, the selected and the attack roll, no selected a stop), `_vorpal` (the critical, the immune bit, no critical, a removal, outside a battle, the NULL target); `test_dark_queen.c`'s ported list gains 0x73, 0x83, 0x93, 0xc8 and 0xd6. Mutants (9 tried, all caught): the Hoopak's distance test `<= 2`, the 1d4's +1 dropped, the dexterity bonus in place of strength's, the mace's undead test on +0xc8, its d2 drawn without 0xc6, the lance's 0x80 tested as 0x20, the slayer's 0x54 test inverted, the slayer's +3 on the holder's own roll, the vorpal without the critical test. Not measured: a critical strike with 0x73 (SKEL WARRIOR's plain strike at this seed is not one), so the beheading is repo-tested only; the Hoopak through WALKER's real Hoopak +2 (optional, not done).

Part 38b (`dqk-38b-worn`): the worn items' effects and the spells' guards, in `queen_effect.c` (the kinds `COK_FX_QUEEN_FIRE_RESIST`, `DISPLACED`, `SPEED`, `LUCK`, `ANIMAL_HIDE`, `BLINK`, `MINOR_GLOBE`, `TERRIFIED` and `DISPEL_EVIL`; their rows in `rules_dark_queen_magic.c`, all `applied_only` except TERRIFIED, which tests no flag). The four items (0x3d Ring of Fire Resistance, 0x59 Cloak of Displacement, 0x4a Boots of Speed, 0x4e Stone of Good Luck) add their effect with flag 1 when readied (`78e4:4f34`). 0x3d (events 6 and 0x0c, `78e4:0d99`): fire damage (type bit 1) is worn down by 2 for each die, never below the dice count, and the save roll gets 4 more; then a damage without the magic bit (type 8) is cancelled, so a fire attack without it does nothing to the holder, as the original does. 0x59 (events 8 and 0x10, `78e4:12f3`): the battle's set-up (round 0, no attack roll yet) clears the node's 0x10 ("has missed"); the first attack roll against the holder is 0xff (a miss) and sets 0x10. 0x4a (event 0x12, `78e4:10e0`): DS:b1c6 (the movement byte) doubled; but at the round's start `177e:0a5f` (`52db:01c7`) computes DS:b1c6 afresh after the event, with its own 0x4a doubling, and stores that in the block, so the routine's write is lost and the movement is doubled once (measured). 0x4e (`78e4:1106`): one more save roll; no list holds it, so only a direct run would reach it, and its removal is a no-op. Its row is ported so that unreadying the stone does not stop. 0x45 (events 1 and 0x10, `78e4:0f33`): the attack roll against the holder is 4 less unless the holder has 0x18. The test is on the holder's own creature flags (+0xc7), not the attacker's, as the original reads it: a party member's flags are 0, so for the party it does nothing. 0x25 (events 1 and 0x10, `7e76:058c`): a holder whose combat block's initiative word (+3; the attack slot is +5) is 0, one that has had its turn or cannot act, is untargetable and its attack roll is 0xff; no block is nothing. 0x3f (events 6 and 9, `78e4:0e3e`): a spell of level 3 or less with the magic bit (type 8) is cancelled; a higher level is not. 0x78 (events 4 and 0x0a, `78e4:20ab`): the attacker's damage is 2 less (floored at 0) and its attack roll 2 less, with no flag test; the dragons' presence (0x64) adds it to the enemies of highest level below 7 that lack 0x78 and 0x5c. 0x20 (events 2 and 3, `7e76:028c`): after a blow, the target's save by type 4 is always rolled. An evil target (creature flag bit 1, read before the save) that fails is "is dispelled" (status 8), and the holder loses Protection from Evil (0x04) and this effect; any other target says "resists dispel evil". Measured by the flow `worn` (see `checks.md`): BALTHIR's Dispel Evil on a strike at FIRE MINION 2 (27 -> 20, nothing dispelled, 6 draws to WALKER's menu), his terrified strike at SHARKMAN 2 (0x4e -> 0x49, 4 draws), and Boots of Speed on the same strike (BALTHIR's block movement 48, twice 24). Repo tests only, not measured: fire (0x3d), displacement (0x59), luck (0x4e), animals (0x45), blink (0x25) and the globe (0x3f). Their routines are repo-tested in `test_queen_fight.c` (`test_worn_fire`, `_displaced`, `_speed` (with luck), `_animal`, `_blink`, `_globe`, `_terrified`, `_dispel`).

Part 38c (`dqk-38c-gorgon`): the GORGON's stone breath, in `queen_effect.c` (the kind `COK_FX_QUEEN_GORGON_BREATH`, its row `[0xcb] = {0x425b, COK_FX_QUEEN_GORGON_BREATH}`, no flag test). 0xcb (`78e4:425b`, event 0x0e, every fight turn; the GORGON's node starts at value 4, from its kin 0xc3 at the battle's set-up): a value of 0 does nothing (no draw, the images flag never set); else the value is spent before the aim (4 to 3, whether or not the breath fires), the four uses in all. The aim is the computer's Hold Person (`queen_targets`, as the EYE's); the cone is width 2 and length 6 (`queen_cone`) from the GORGON's cell to the spell's. Every target must be on the other side (else no words, the turn kept). Then "breathes" (row 10, waited), the GORGON turns to the first target, the missile (slot 0x13, 1 frame, delay 0x1e), and each target's save of type 1 (no bonus); a failed save kills it with status 7, "is petrified by the gorgon's breath" (`cok_combat_kill`, its event 0x0d before the next target). The turn ends; the images flag is set for the run and cleared at its end, and the damage type is 0. Tests (`test_queen_fight.c`, `test_gorgon_*`): the breath (value 3, the stone, a made save of type 1, the turn ended, the seed pinned), the value 0 (no draw), a GORGON's-side combatant in the cone (the value spent, no words), the aim finding no enemy (the value spent) and the cone's reach (a fourth member five cells along the line). Mutants caught: the decrement after the aim, the save of type 0, status 8, the ally test dropped, the turn not ended, the cone of length 3, the value 0 check dropped. The images flag's clear is not caught: `queen_targets` clears DS:c280 itself. Checks: flow `gorgon` (`checks.md`).

Part 38d (`dqk-38d-timers`): the timers and the water, in `queen_effect.c` (the kinds `COK_FX_QUEEN_MENDING`, `ROT`, `CURES_BACK` and `UNDERWATER`; rows 0x3e, 0xd7, 0xac, 0x6e and 0x95 in `rules_dark_queen_magic.c`, none `applied_only`). The four timers run when their node (flag 1) is removed: by the timer walk when its minutes run out, by a cure (which sets the curing flag, so `again` adds nothing) or at the battle's end. 0x3e and 0xd7 (`78e4:0df6`, `4ee7`, the mending): the node is added again with its own id and value, for 60 minutes (0x3e) or 0x3840 (0xd7); the kind picks the minutes by the id, since the row's value is a byte. Then one hit point is healed with the flag (`148f:25f7`, only below the maximum) and "is fully/partially healed" said (`177e:187a`); outside a battle `queen_healed` says it with its wait and then draws the member's row of the party's list (part 45c), so a hurt holder whose node runs out in camp is healed and said there. 0xac (`78e4:37aa`, the MUMMY's rot): "Rots..." (waited), the charisma down by 2 above 3 and at least 3, then a value above 0x3f (its rounds: `value / 0x20 > 1`) takes 0x20 off and adds the node again for 0xa8c0 minutes with that value; else "Dies rots away" (status 8). Outside a battle (the usual case: the node lasts 30 days) "Rots..." takes 177e:156e's camp shape (`dark_queen.c`'s `cok_dark_queen_camp_say`: the name on row 18, the text from row 19 a character at a time with one random(1000) each while the text is slow, the speed's wait `1a62:0960` with its draw, then `177e:1665`'s camp clear): 8 draws for "Rots...", measured by the flow `timers`. Outside a battle `cok_arena_say` is the camp's say (part 45a's hooks). The death outside a battle is `cok_combat_kill` as in a battle (part 45c; measured: two draws, the say with no wait). 0x6e (`78e4:1b0b`, View's paladin Cure): on a removal only, +0x88 (`COK_FIELD_KNIGHT_TIER`, named by `field.h` for this effect) is the class 3 level by 5, plus 1. 0x95 (`78e4:2515`, event 4, the attacker's damage roll, underwater): unless 0x96 is held, a missile weapon's damage is 0; a struck item whose type's byte 7 is not 0 caps the damage word at the holder's damage bonus plus 1 (`10d7:263c`, the signed minimum); a type past ITEMS is a stop. The row for 0x95 also runs at its removal (no flag test), as the original does. The repo tests are `test_queen_fight.c`'s `test_timers_mending`, `test_timers_rot`, `test_timers_rot_camp` (the camp's draws and the death), `test_timers_cures` and `test_timers_water` (mutants: the value passed on, the heal without its flag, the rot's floor at 2, the death at `value / 0x20 > 0`, 0x6e on apply, 0x95's minimum as a maximum, the missile test on the struck item, the 0x96 test dropped: all caught); `test_effect.c`'s 0x3e case (a harness with no game, so no hook: the stop names the own routine); and `test_dark_queen.c`'s ported list. The flow `timers` (camp) is in `checks.md`.

Part 38e (`dqk-38e-gazes`): the stoning and paralysing gazes, in `queen_effect.c` (the kinds `COK_FX_QUEEN_STONE_GAZE` and `COK_FX_QUEEN_PARALYSE_GAZE`; their rows in `rules_dark_queen_magic.c`, both `applied_only`: 0x3a `78e4:0b50` and 0x72 `78e4:1c12`, on event 0x0e, the computer's fight turn). Neither sets the images flag nor ends the turn. The shared look (`gazes_look`): the computer's aim (`queen_targets`: spell 0x82 for 0x3a, Charm Person 0x0a for 0x72, the caster the selected member), then the side test on target 1 (it must be on the other side from the holder). Target 1 is read whether or not the aim found one, so a NULL (or freed) target 1 is a stop, cited `dqk 78e4:0b77` (0x3a) or `1c39` (0x72). Done: 0x72 sets the damage type 0x10 (DS:bebd, `1c59`); "gazes..." is said by the holder with no wait (row 10); the missile (slot 0x14, 4 frames, delay 0x2d) flies from the holder's cell to the target's. With 0x3b on the holder and 0x48 on the target, "reflects it!" (row 0x0c, said by the target), the missile flies back, and the target becomes the holder. 0x3a's end (`gazes_stone`): a type 1 save with bonus 0; a made one ends it; a target holding 0x7e or 0x4f is immune; else status 7 with "is turned to stone" (148f:00d4). 0x72's end (`gazes_paralyse`): a type 1 save with bonus 3; saved by it, or by a 0x7e held (read after a failed save); then 0x34 for 10 minutes, value 0x0c, flag 0, kind 1 (a saved target "is Unaffected"), "paralyzed". The damage type 0x10 stays set after 0x72 (the original does not restore it), which 0x7e's save reads (35a). Repo tests only: no shipped source adds 0x3a or 0x72 (`docs/checks.md`, the last line). Tests: `test_gazes_stone`, `_mirror`, `_paralyse` and `_ally` in `test_queen_fight.c`, and `test_dark_queen.c`'s ported list.

Part 38f (`dqk-38f-touches`): the touches and blows, in `queen_effect.c` (the kinds `COK_FX_QUEEN_STONE_TOUCH`, `STUN_TOUCH`, `STUNNED`, `SHOCK_TOUCH`, `GIANT_BANE` and `BANE_PLUS3`, their rows in `rules_dark_queen_magic.c`; `applied_only` on 0x41, 0x81 and 0x4b). 0x41 (`7e76:069f`, events 2 and 3): the holder's combat record (+0x40, a NULL one returns) gives its target (+0x0b, read with no test); a failed type 1 save (no bonus) is "is turned to stone" (status 7, `cok_combat_kill`); a NULL target is read through NULL by the save (cited). 0x81 (`7e76:0bc0`, event 2): in a battle, a failed type 1 save adds 0x82 for 3 minutes, value 0, flag 0, "is stunned" (`cok_cast_add_effect`, kind 0, not saved). 0x82 (`78e4:2128`, event 7, no flag test): `51c2:0c11` ends the holder's turn (`cok_combat_end_turn`). 0x68 (`7e76:0985`, event 3, no flag test): in a battle, the damage type 9 (left in DS:bebd), a type 4 save with no bonus, 4d6 counted (`cok_dice_count`), then `queen_cast_damage` with kind 2 (half on a made save: "takes N points of damage from Fire"). 0x4b (`7e76:07c8`, event 4): a giant target (creature flags' byte 1, bit 1 of +0xc8) takes the damage word 6d6 counted plus the holder's strength damage bonus (`cok_character_strength_bonus`, signed), and the attack roll goes up by one. 0x91 (`7e76:0d07`, no flag test): a target with bit 4 of +0xc8 (a reptile) takes +3 on the damage word; no event list names 0x91, so only a run of its handler (the repo test) reaches it (DARK-QUEEN.md's open findings). 0x8b (`78e4:24ae`, events 2 and 3, no flag test) is a row of `COK_FX_QUEEN_POISON_BITE` with value 0xfe: 37b's `spider_poison` takes the bonus from the row, so -2 is the only difference from 0x40 and 0x56, and nothing else changes. None of the seven is added by shipped data (no call of `148f:19c2` or `252c` pushes them, no spell record, power-0 item or MONCHA record), so they are checked by repo tests only: `test_queen_fight.c`'s `test_touch_stone`, `_stun`, `_stunned`, `_bite`, `_shock`, `_giant` and `_plus3` (the saves forced by `touch_save`, each stop and each removal; the mutants named in the commit `3043226`), and `test_dark_queen.c`'s ported list (0x41, 0x4b, 0x68, 0x81, 0x82, 0x8b, 0x91). Flesh to Stone (`7fd8:344d`) still does not add 0x41 (part 33). Stops: the NULL combat records and targets read through NULL, each cited (`dqk 7e76:06b9`, `06d1`, `0bd6`, `0bda`, `0bef`, `0995`, `0999`, `07e2`, `07ee`, `0d17`, `0d1b`, `0d25`, `05b9`). Checks: none (repo tests only; see `checks.md`).

Part 38g (`dqk-38g-struck`): the struck defences, the second slot's attacks, the gains and row 0x7f, in `queen_effect.c` (the kinds `COK_FX_QUEEN_HALF_TYPE80` for 0x43, `HALF_BONUS` for 0x50 (value 3) and 0x51 (value 4), `SLAIN_BY_TYPE` for 0x52, `SECOND_ATTACKS` for 0x63, `GAINS` for 0x71 (`applied_only`) and `POWER_NODE` for 0x7f; their rows in `rules_dark_queen_magic.c`). 0x43 (`78e4:0eeb`, event 5): the item struck with (`78e4:07d4`: the selected member's weapon, or its ammunition) whose type's byte 7 has 0x80 halves the damage word (idiv, signed); 0x42's test (1 or below, `type7_half`) has the same shape. 0x50 (`78e4:11d1`) and 0x51 (`78e4:1214`), event 5: the struck item's bonus (+0x30) below 3 or 4, signed (so a cursed 0xff halves; 0d35 is unsigned and not this test), halves the damage word; no flag test. 0x52 (`78e4:1257`, events 5 and 0x0f): a struck item of type 0x4a (the quarrels' second type, the rules' `quarrels_also`) kills its holder: "is slain", status 6 (`148f:00d4`); at event 0x0f (the start of the holder's turn, `148f:1112`) the selected member is the holder, so its own weapon or ammunition of that type slays it (the brief named event 5 only). 0x63 (`78e4:14a6`, event 0x12, the round's start, per record; no flag test): one d4 each round, and a 1 gives the holder's second attack slot 8 attacks, else 4. That slot is `COK_FIELD_ATTACKS_LEFT` index 2 (+0x191; index 1 is +0x190). 0x71 (`78e4:1bd5`, `applied_only`): "gains Giant Strength" (row 10, waited) when added; its text is "gains " and the far pointer at DS:66e8 (`322e:6d11`, "Giant Strength"), which nothing in the code writes. 0x7f (`78e4:4f34`): the item power 0's routine; the port runs the item power directly as `queen_item_power` (part 32e), so this row runs only for a node of id 0x7f, which nothing adds. Read as an item (its +0x37, past the node's five bytes) it is undefined: the row stops, cited, on either flag. A flag-0 removal runs nothing (`remove_effect` runs a handler only for flag 1), so it never reaches the row. Repo tests only, for the reasons in `checks.md`: no shipped source adds 0x43, 0x50, 0x51, 0x52 or 0x63, and 0x71 is Potion of Frost's effect (spell 0x80, `7fd8:1c9a`, ported in part 50a as `use_giant_strength`; 0x71 is now reached). Tests: `test_queen_fight.c`'s `test_guard_type80`, `_bonus`, `_slain`, `_attacks`, `_gains` and `_power_node`; `test_dark_queen.c`'s ported list (0x43, 0x50, 0x51, 0x52, 0x63, 0x71 and 0x7f). `timer_walk` runs unchanged: its 0x71 is now the real row, and it still passes. Mutants (11 tried, all caught): 0x43's bit tested as 1; the bonus compared unsigned; 0x51's need 3; 0x52 killing the selected member; 0x52 with status 5; the d4's 1 giving 8 for 2, and the slot written at index 1; a second d4 drawn; 0x71's text on removal (the row and the case both dropped); 0x7f's flag-0 removal reaching the hook (`effect.c`, for the mutant only); 0x50 `applied_only`.

Part 38h (`dqk-38h-claws`): the natural attacks by form, in `queen_effect.c` (the kind `COK_FX_QUEEN_FORM_BLADE`, its row `[0x74] = {0x1df6, COK_FX_QUEEN_FORM_BLADE}` in `rules_dark_queen_magic.c`, no flag test). 0x74, the blade by form (`78e4:1df6`, event 4, the attacker's damage roll): the holder's strength damage bonus (`177e:11f9`), then the form in DS:b2ef: 1 Two-Handed Sword (1d10), 2 Bastard Sword (2d4), 3 Long Sword (1d8), 4 Scimitar (1d8), 5 Dagger (1d4), 6 Spear (1d6). The damage word is the dice plus the bonus plus 4, and the window (`1a62:0311`, cells 0x17-0x26 by rows 7-9, grey, cleared) shows "<name>+4". Any other form, the default, draws nothing, keeps the word and shows the empty text in the cleared window. DS:b2ef is DS:b2ee + 1, the swings made with attack slot 1 in the strike: `52db:1417` clears it (`1434`) and adds one per swing of slot 1 (`1694`, `inc byte [bx+b2ee]`, before the hit roll and the damage roll's event 4), and `52db:1afb` takes it off the ammunition's +0x35. The port's is `combat.swings[1]` (attack.c), so a holder's first swing with slot 1 is the Two-Handed Sword, its second the Bastard Sword and so on; a swing of slot 2 (made first, slot 1's count still 0) and the seventh on take the default. The helper takes the form as a parameter, which the tests also drive through `cok_dark_queen_claws_for_test` (dark_queen.h). Repo tests only: no shipped source adds 0x74 (no add pushes it, no spell record, power-0 item, MONCHA record or `again` has it; a Death Knights import cannot bring it), so no flow reaches it (decision 3 of part 38). Tests: `test_queen_fight.c`'s `test_claws_forms`, `_default`, `_row` and `_strike` (a real strike: slot 1's first swing draws the 1d10); `test_dark_queen.c`'s ported list has 0x74. Mutants that fail (4 tried): the Bastard Sword as 1d4, the + 4 dropped, the strength bonus from the hit (`177e:1168`), form 0 taken as case 0. None is equivalent.

Part 38i (`dqk-38i-sides`): the two side changes, in `queen_effect.c` (the kinds `COK_FX_QUEEN_TURNCOAT`, for 0x6b (`7e76:09e8`), and `COK_FX_QUEEN_BERSERK_SIDE`, for 0x88 (`78e4:227f`); their rows in `rules_dark_queen_magic.c`, neither `applied_only`). No event list holds either id, so they run only from a flag-1 removal (`148f:017d`) or a direct call. Both make the holder computer controlled with its colour (+0x9b 0xb3, or 0xb2 for bit 7 set and not 0xb3). In a battle the turn follows: the target NULL, the combatants listed around the holder (`cok_combat_list` at range and direction 0xff, its cell and its size: `5837:0aea`, `0b19` and `0b49`, the last being `cok_combat_size`), the target the list's pick (`DS:b2f8[DS:c2f9]`, listed[2]; undefined past the combatants, with no record, or with an empty list), and the side word the target's ^ 1. 0x6b has no mode test (its block is the battle's) and no text; its removal sets the side to the node's value, and clears an NPC 0xb3; with no block, nothing. 0x88 tests the battle by `DS:ae57` = 5 (a battle with no block stops at `hit_block`), sets the may cast 0 and says "goes berserk" (row 10, waited); its removal clears an NPC 0xb3 and the computer flag (a colour 0xb2 keeps the flag), with the side 0, whatever the block. Repo tests only: `test_sides_turncoat`, `test_sides_berserk` and `test_sides_removal_runs` in `test_queen_fight.c`, and `test_dark_queen.c`'s ported ids list 0x6b and 0x88. Neither id is added by a shipped source (no add pushes them, no spell record, no power-0 item, no MONCHA record), so no flow reaches them; the Death Knights import keeps 0x6b and maps DKK's berserk 0x4d to 0x88, unverified. Mutants (8 tried, all caught): the colour's bit 7 test read as <= 0x80, the side not flipped, the turncoat's side 0 on removal, its block test dropped, its "goes berserk" text, the berserk's computer flag cleared without the colour test, its side not cleared, its may cast kept. Stopped: the empty list's stale pick (`dqk 7e76:0a79`, `78e4:230d`), and a battle's side change with no block (`78e4:22c2`).
Part 39a (`dqk-39a-throes`): the death throes and the pending lists, in `queen_lists.c` and `queen_cloud.c`. The kind `COK_FX_QUEEN_THROES` (`queen_throes_add`, the rows `[0x9a] = {0x2b1e}`, `[0xbc] = {0x4147}` and `[0xbd] = {0x41a7}` in `rules_dark_queen_magic.c`, none `applied_only`) is on the death event 0x0d: it sets the holder's status to 10 (exploding), and counts it in `combat.throes_count` for its list (0 for BOZAK, 1 for the enchanted BOZAK, 2 for the enchanted SIVAK), wrapping from 255 to 1 and capped at 20; a holder already active is left alone. `queen_pending_lists` (the drawing's `pending_lists` hook, the guard 849a:000c) runs each list whose running flag (`combat.throes_running`) is clear, empty or not; each runner runs the guard again at its end, and Ice Storm's own 849a:10f9 ends with it too, so a list filled meanwhile runs nested (lists 1 and 2 both filled: the SIVAK is laid before the BOZAK). BOZAK (`throes_bozak`) says "explodes." and each listed combatant within radius 1 that is not exploding takes 1d6 (`queen_cast_damage`, kind 0, not saved); 2ab8's frame holds eight copies, a ninth zeroes the loop bound (no one hurt) and a tenth overwrites the saved bp (a cited stop). A holder freed with its list not run (a death at the round's end, the battle then over) is `&cok_arena_freed` in its list (`cok_cast_forget`): a cited stop. The enchanted BOZAK (`throes_enchanted`) says "explodes" and casts Ice Storm (0x57, `queen_area_handler`) at its cell. The enchanted SIVAK (`throes_sivak`) makes the holder the caster, says "explodes" and casts Meteor Swarm (0x7c, `queen_spell_dispatch`), then restores the selected member. Each runner ends in `throes_lay`: the node goes inactive, status 6, and the holder is killed with `cok_arena_kill`. The round's clouds and square are the drawing's `round_clouds` and `square` hooks (`queen_round_clouds`, `queen_square`); they still stop at the DQK clouds and square (148f:2817 and 148f:12ab), which parts 39d and 39e port. The three hooks are shared code: a run with no drawing keeps the rules-level stops (`pending_unported`, `round_clouds_unported`, `square_unported`). Golden (`tools/golden`, base fca43ce): the seeded krynn transcripts agree except the sound-sample count of one run; the unseeded and real-time runs differ in initiative and pacing, and a control of the base against itself differs in the same runs; the demonstration's battle (`\kx\t`) with 24 fixed seeds is the same on both. Tests (`test_queen_fight.c`): `test_throes_add`, `_bozak` (the 1d6 pinned), `_enchanted`, `_sivak`, `_guard`, `_null`, `_ninth`, `_freed` and `_nesting`, and the strike that kills a 0x9a holder; `test_dark_queen.c`'s ported list gains 0x9a, 0xbc and 0xbd. Mutants (7 tried): the active test inverted, the cap at 21, the count not re-read, status 10 not skipped, the targets from 2 (caught once the enchanted test checks its target list), the Ice Storm dispatch (equivalent: Ice Storm's own 849a:10f9 runs the guard at its end, so the dispatch's second guard finds every list run), and the running flag not set (the binary crashes). Flows: `throes` (`checks.md`), which agrees on the three holders at turn mark 01.

Part 39c (`dqk-39c-blast`): the AURAK's blast and zap, in `queen_effect.c` (the kinds `COK_FX_QUEEN_AURAK_BLAST`, for 0xa6 (`78e4:317f`), and `COK_FX_QUEEN_AURAK_ZAP`, for 0xa7 (`78e4:3441`); their rows in `rules_dark_queen_magic.c`, neither `applied_only`). 0xa6 runs only on a flag-1 removal (`148f:017d`; its adders are 0xa0's flag-0 node, which never explodes, and 0xa3's removal, flag 1). The holder's area (`cok_combat_list` at range 1, any direction, its size) is listed, the holder is killed with status 8 and "explodes!" (`cok_combat_kill`, event 0x0d), then the listed records from the second on are copied (the count is read after the kill). The original's frame is 8 words; the port has no such limit (see below). Each copied combatant that is active takes 16d8 (0xbf, the strong blast, held) or 3d6 (kind 0, no save first), then a type-4 save (bonus 0): a made save stops there; a record holding 0x98, 0xa0 or 0xa6 is immune to the stun; else "is stunned" (row 10, waited) and 0x35 (0 minutes, value 0xff, flag 0) unless it holds 0x35. The pending lists run last (`cok_combat_pending_lists`, "dqk 78e4:3436"). 0xa7 runs at the start of the holder's turn (event 0x0f, no flag test): the area is listed, the first record from the second on on the other side from the holder (its side word +0x66) is zapped: "gets zapped!" (row 10, waited), 8d8 (0xbf) or 2d6, kind 0, no save; the holder's turn ends (`cok_combat_end_turn`), so no menu shows. With no enemy in the area nothing happens. A NULL listed entry is skipped by both (the original tests the pointer). Outside a battle both are a stop (cited). Findings from the disassembly: the copy's ninth word (9 others listed, DS:c2dd 10) is `[bp-0x6]`, the node pointer that the earlier targets' immunity lookups (177e:1734) write, the tenth and eleventh overwrite the rest of it and the held flag (`[bp-0x1]`, cleared), the twelfth the saved BP; a radius-1 list round a size-1 holder holds at most 8 others, so the limit is not reached there. 0xbf (the strong blast, a row that does nothing) is held from its record by the ENCHANTED AURAK (MONCHA 91: 0xbf, 0x98, 0x97, 0x18), so the 16d8 and 8d8 branches are reached in play. The damage type is not set by either routine (the byte keeps its value, as the original). Tests (`test_queen_fight.c`): `test_blast_explodes` (the kill, the damage range, the immunity by 0xa6, the stun and the 0x35 once, 16d8 with 0xbf, a made save's last outcome through `rolls.save_made`), `test_blast_flag0` (the flag-0 node, nothing), `test_blast_zap` (the first enemy, the friend skipped, the turn ended; 8d8 with 0xbf; only a friend, the turn kept), `test_blast_exact` (the 3d6 and 2d6 pinned by the seed, an inactive record skipped before its dice, the immunity by 0x98 and by 0xa0, the pending guard's clear of the damage type); `test_dark_queen.c`'s ported list gains 0xa6 and 0xa7. `test_blast_explodes` marks its immune monster with 0xa6, not 0xa0: its 16d8 case can kill that monster, and a dying holder of 0xa0 runs the revival (39b's); `test_blast_exact` takes 0x98 and 0xa0 on a 3d6 that cannot kill. The DOSBox-X flow `blast` (docs/checks.md) measures both against the original: ROARK's flag-1 0xa6 explodes at round 1's end, BALTHIR's 0xa7 zaps SHARKMAN 2 at his round-2 turn (2d6, and 8d8 with 0xbf). 

Part 39b (`dqk-39b-aurak`): the AURAK's revivals, in `queen_effect.c` (the kinds `COK_FX_QUEEN_AURAK_RISES` for 0x98 (`78e4:287d`, events 0x0d and 0x0e) and 0xa0 (`78e4:2e60`, event 0x0d), `COK_FX_QUEEN_AURAK_RAGE` for 0xa2 (`78e4:30a9`, event 0x0a) and `COK_FX_QUEEN_AURAK_SPENT` for 0xa3 (`78e4:30c2`, a flag-1 removal only); their rows in `rules_dark_queen_magic.c`, none `applied_only`). The chain: a death (event 0x0d) of the AURAK with 0x98 puts it back (`148f:26c1`, `cok_combat_revive`: 20 hit points, "goes mad!"; status 0 and active 1 are written before the placement, as the original does), then adds 0xa0, 0xa1 and 0xa2 (0 minutes, flag 0) and 0xa3 (6 minutes, flag 1), removes 0x98 (its own node) and clears the memorised spells (+0xce, the 0x89 bytes). A second death (0xa0, "rises in a new form") adds 0xa5, 0xd2, 0xa6 (3 minutes, flag 0: it never explodes) and 0xa7, then removes 0xa0, 0x97, 0xa1, 0xa2 and 0xa3 (NULL nodes, in that order); the memorised spells stay. Removing 0xa3 (flag 1) runs its handler: 0xa5, 0xa6 (3 minutes, flag 1) and 0xd5 are added and 0x97, 0xa0, 0xa1 and 0xa2 removed (none left in the 0xa0 case). 0xa2 adds 2 to the attack roll and to the holder's AC and AC-behind bytes (+0x18e, +0x18f) at every attack roll, so they grow for as long as the node lasts. Quirks ported as read: at 0x0e any non-zero status revives a holder with 0x98; a failed placement leaves status 0, active 1 and 0 hit points; 0xa0's own 0xa6 is flag 0 and never explodes. 148f:017d runs a node's handler before it unlinks the node, and a NULL node is the holder's first of the id: the port's `cok_effects_remove` does the same. The walk of event 0x0d reaches the revived 0xa0 with status 0, so it does nothing on the same death. The tests (`test_queen_fight.c`: `test_aurak_mad`, `_form`, `_rage`, `_spent`) and the flow `aurak` (checks.md) are below. Mutants (7 tried, all caught): the status test inverted, the hit points 0x14 as the maximum, 0xa3's flag 0 in 0x98, 0xa6's flag 1 in 0xa0, 0xa3 on apply, the memset skipped, 0xa2's armour bytes untouched. The flow measured ROARK's death with 0x98 and with 0xa0 (25 draws, RandSeed 0x7dead665, ROARK at 20 hit points) and the spent case (0xa0 with 0xa3 held) against eclplay's turn mark 01 (RandSeed, records, combat blocks, turn list and chains agree); ROARK memorises no spells at the first menu, so the memset is repo-tested only. Stops: none new. Repo tests: `test_dark_queen.c`'s ported ids gain 0x98, 0xa0, 0xa2 and 0xa3.
Part 39d (`dqk-39d-qclouds`): the cloud spells' lay and the round's cloud aging, in `queen_cloud.c` (`qcloud_*` statics; `queen_cloud_lay` and `queen_clouds_age` in `queen.h`). The node is a `cok_combat_cloud` on `combat->clouds` (the list DS:c2d6, cloud.h's shape) with Dark Queen's fields: `caster`, `x`, `y`, `saved[1..9]`, `covered[1..9]`, `age` (rounds), `level`, `tile` (the kind: 0x1d Stinking Cloud, 0x1c Cloud Kill, 0x1b Blade Barrier, 0x46 the pools of 39g). Cell k is the spell's cell plus the step of DS:6341[k] (cok_data's COK_DATA_CLOUD_CELLS, DS:6189 and 6192). The lay (`7fd8:09c4`, `queen_cloud_lay`, queen_area.c's switch for 0x22, 0x5b and 0x65): the level is the caster's (`queen_spell_level`, capped); the rounds are the level, three times for Blade Barrier (a byte); 4 cells for 0x22 and 0x65, 9 for 0x5b; each cell on the map keeps the terrain under it (`cok_cloud_under`), is covered unless that is 0 or a wall (cost 0xff), and a covered cell takes the kind on the map; the combatant on a cell is noted once (an earlier cell's is not repeated); the node is head-inserted, the screen centred (forced, margin 8), and each noted combatant runs the square test (`cok_round_square(c, save true, round_end false)`). No text. The aging (`148f:2817`, `queen_clouds_age(game, dispelled)`; the round's clouds are `queen_round_clouds` = `false`, Dispel Magic's (39f) is `true`): not dispelled, a node of rounds 1 or fewer goes and the others lose one (unsigned: 0x80 keeps); dispelled, a node marked 0xff goes and the others keep theirs. A node that goes puts back each covered cell's kept terrain, or the body's tile 0x1f where a body not taken back lies, and is unlinked and freed; if any went, every node's covered cells take its kind again (`148f:2766`, `qcloud_relay`), then "The blade barrier is gone" if a Blade Barrier went, then "The acid drains" if a pool (0x46) went, else "The air clears a little..." (the bar's notices, `cok_arena_notice`, the drawing's `notice`). The battle's end (`5045:0001`) frees the list with `cok_cloud_free` and writes no map (the original's end frees with 1df9:03c1 only), so the port's `cok_cloud_free` is the same. The icon slots' comment (`cok_dark_queen_battle_icons`) now says 0x98-0x9c are the scratch slots, not cloud icons (no code). The square (`148f:12ab`, `queen_square`) is 39e's: a cloud or a pool at a square still stops there, cited, so the lay's occupant stops (cited) and the bursts of 0x22 and 0x5b stop at the caster's square after the lay. Tests (`test_queen_fight.c`): `test_qcloud_lay` (the three kinds, the edges at x 0 and 49, a wall, a body's cell, a second cloud over the first), `test_qcloud_occupant` (the square stops, cited, "the step's square"), `test_qcloud_age` (three rounds, a body on the centre, Blade Barrier's two texts, two overlapping clouds with the other's cells laid again, the unsigned count), `test_qcloud_dispel`; `test_dark_queen.c`: the round's end ages a cloud through the drawing's `round_clouds`, and the bursts of 0x22 and 0x5b stop at `148f:12ab`; `test_queen_fight.c`'s spell coverage gains 0x22, 0x5b and 0x65. Mutants (14 run: 12 caught, see the commit): the keep test at 0, the count not decremented, Blade Barrier not tripled, the wall covered, the body's 0x1f on every removal, no re-lay, the head insert at the tail, the signed keep, the dispelled keep flipped, Cloud Kill's four cells, the square with round_end true, the blade text dropped. Not caught: the square's save argument (`queen_square` does not read it until 39e), the acid text (no kind 0x46 in 39d), and the combatant dedupe (no footprint of two cells). A plain `cost <= 0xff` does not compile on a byte (-Werror), so the wall case stands for the cost test. The spell rows (`rules_dark_queen_magic.c` 0x22, 0x5b, 0x65) keep their `{0x09c4, COK_CAST_NONE, "dqk 7fd8:09c4"}` form: the cast takes `queen_area_handler`'s lay first, so the row is not reached (Ice Storm's row has the same shape). A lay with the pool DS:b3d4's 0x46 nodes in use stops, undefined (`1df9:02fc` gives NULL and the original writes the node at 0000:0000); `test_qcloud_edges` covers it with a cell of terrain 0 (kept, not covered), the centring (the view as `cok_arena_centre` alone gives it) and a body taken back (record NULL: the terrain kept, not 0x1f), which catch the mutants under > 0 dropped, the centring dropped, the body's record test dropped and the limit off by one. Flow `qclouds` (docs/checks.md): Stinking Cloud, Cloud Kill and Blade Barrier cast by BALTHIR on the open ground and aged, against eclplay; measured in the original: Stinking Cloud at (28, 11) level 2, rounds 2, gone at round 1's end; Cloud Kill at (29, 16) with its south-west cell (terrain 0x24, a wall) kept and not covered; Blade Barrier level 10 (his cleric level), rounds 30, then 29. The texts at the round's end do not wait for a key.
Part 39g (`dqk-39g-acid`): the KAPAK's acid pools and the disarm, in `queen_cloud.c` (`queen_acid_pool`, the one exported function, its own block) and `queen_effect.c` (the `acid_*` statics; the kinds `COK_FX_QUEEN_ACID_POOLS` for 0x9c (`78e4:2d38`, its pool `78e4:2b7e`) and `COK_FX_QUEEN_DISARM` for 0x99 (`78e4:2949`), both without a flag test). The pools: a holder at 0 hit points or inactive makes nine `cok_tp_random(…, 2)` draws round its square, and the centre is always a pool; each other cell whose draw is 1, that is on the map, inside the edges and on open ground (cost 1), takes a cloud node of kind 0x46 (rounds 1d6, level 0, the terrain under it saved and covered unless a wall) and the map cell 0x46, the screen centred on the holder; then "dissolves into acid!" (row 10, no wait). The pools age with the clouds (39d). The disarm (no source found at scoping, ported from the disassembly): the killer's d20 against his dexterity less 3 (signed), then no spell, a readied weapon, not cursed, no pending list running (39a's `throes_running`), the distance exactly 1; "loses his weapon" (row 10, waited); a spiritual hammer is kept, else `draconian_lose` (36d's, shared with 0xbb's grip) puts the weapon in `game->lost_weapons`. Tests (`test_queen_fight.c`): `test_acid_pools`, `test_acid_pool_body`, `test_acid_disarm`; the ported-ids list in `test_dark_queen.c` drops 0x99 and 0x9c. Mutants caught (commits 3a3ec95, 8c4db1e, 5e5d10f): the centre not exempt, the cost test `>= 0xff` (a cost-2 cell pooled), the hit point test alone, the map write only when covered, the disarm's distance `> 1`, the pending flags not read, the dexterity without the 3. The cost test `<= 1` is equivalent on this table (no cost-0 entry). Flow `acid` (checks.md): the pools, the disarm kept and the disarm's loss agree with the original.

Part 39e (`dqk-39e-qsquare`): the square test and the cough, in `queen_cloud.c` (`queen_square`, `148f:12ab`, the drawing's `square`; `qsquare_*` statics) and `queen_effect.c` (the kind `COK_FX_QUEEN_COUGH` for 0x1e, `7e76:01fb`, events 0x0b and 0x0f, no flag test; its row in `rules_dark_queen_magic.c`). The square test runs at the party's step (rec, save true, round_end false), the computer's step (false, false), the round's end (false, true) and for each occupant of a cloud's lay (true, false). A record that can act (+0x18b) reads its footprint's marks (`cok_combat_marks`, 5837:0bd1: the last cloud kind 0x1b, 0x1c or 0x1d, and acid 0x46) with the images flag set (DS:c280, cleared before the acid). A kind (not Stinking Cloud at the round's end) centres the screen when the footprint is not all on the view and the actions are shown (5837:0626, 0846 with 0xff, 8), sets the damage type 8, then: Blade Barrier (0x1b, spell 0x65): the amount 0xff, event 9 (a globe that cancels the spell zeroes it: the greater globe 0x28, level below 8; the minor globe 0x3f stops level 3 and below only, so not Blade Barrier's 6), then unless a type 4 save is made where save is true, "is cut by knives" (row 10), the pause and 8d8 ("from Magic"); at the round's end no save is rolled. Cloud Kill (0x1c, spell 0x5b), unless +0xc8 has 0x10: by the highest level +0x91 (the jump table at 155e): 0 to 4 dies, 5 dies unless a type 0 save at -4 is made, 6 unless one at 0 is made, 7 and up takes 1d10 of type 0x88 (no source in the text); dying is "is Poisoned" (row 10), the pause, 0x37 added for good (value 0xff) and "is killed" (status 6, `cok_combat_kill`). Stinking Cloud (0x1d, spell 0x22), skipped for an undead (the word +0x5c), a holder of 0x1f or 0x8f, or +0xc8 with 0x18: a type 0 save; made, 0x1e for 1d4+1 minutes (value 0xff) with "starts to cough" (`cok_cast_add_effect`), its handler run at once with no node, and a spell being cast lost (`lost_spell`, now exported from `queen_cast.c`: "lost a spell", forgotten, the turn ended); failed, 0x1f for 1d4+1 with "chokes and gags from nausea" and its handler (held). The selected record (DS:ad67) is put back. Acid (0x46) comes last, for any kind and with none: 1d6 of type 0x100 (`queen_cast_damage_typed`, the byte 0, left so as 16b4 leaves DS:bebd). The cough (0x1e): with no combat block, or outside a battle (mode 5), nothing; "is coughing" (row 10, waited) only if the holder may use items; then may use and may cast are 0, the stats recomputed (177e:0be2) and the armour class and AC behind (+0x18e, +0x18f) 2 less; the panel when the holder is the selected record. Tests (`test_queen_fight.c`): `test_qsquare_stinking`, `_cloudkill`, `_blade` (with the type 4 save against a type 0 throw), `_round_end` (Blade Barrier's cut with no save, Cloud Kill again), `_acid`, `_cough`, `_occupant` (a size-2 footprint over two cells of a lay gets the square once: 39d's occupant dedupe at 7fd8:0b0e), and `test_qcloud_occupant`; `test_dark_queen.c`'s and `test_queen_ai.c`'s square tests now run the branches; the ported ids gain 0x1e. Mutants (28 run by the review, all caught but: the cough's minutes 1d4 (the flow's chains catch it), the images flag not set, and the cough's panel never drawn (no repo test sees the panel)). Flow `qsquare` (docs/checks.md) measures the lay on the party, a member's step into a cloud and the SHARKMEN walking round one. The round's start (52db:0004) reads the marks' kind for may cast and may use; round.c's `cok_combat_round_start` read `cok_combat_probe`'s cloud, which Dark Queen's kinds never set, until e01154b (a shared change, approved by the user): under `may_use_needs_no_cloud` it reads the footprint's marks, so the round's start is fixed and the qsquare flow's round-two menus agree.

Part 39f (`dqk-39f-dispel-clouds`): Dispel Magic on the clouds, in `src/queen_band_c.c` (`dispel_clouds`, `dispelc_taken`, `dispelc_cell_x`/`_y`). After the targets' loop, in a battle (mode 5), `7fd8:1271-13b2` walks the spell's cell and its eight neighbours (the steps DS:6189/6192, k 0-8, the spell's own last); a cell of terrain 0x1d (Stinking Cloud) tests each node's cells 1-4, one of 0x1c (Cloud Kill) cells 1-9 (DS:6341, covered or not): the count comes from the cell's terrain, not the node's kind (decision 7). Each node with a tested cell on the walk's cell is tried by `7fd8:10d9`: taken, its rounds are 0xff. Nothing skips a node already taken, so a node reached from several of the nine cells draws once for each (a Stinking Cloud under the spell draws four times). The screen is centred on the spell's cell (margin 3, dir 8) after each cloud cell; then `queen_clouds_age(game, true)` (148f:2817) takes the marked nodes away ("The air clears a little...", whose bar draws once). Blade Barrier (0x1b) and the pools (0x46) are not these terrains: never dispelled. The chance (`10d9`, DS:c7e4): 50 at a level; the caster level lv (uncapped, as the targets' loop) above the node's level of, (lv - of) * 5 + 50; below it, 50 - 2 * (DS:c7e5 - lv), a byte. DS:c7e5 is read only there: it is the last effect level this cast's targets' loop tried (`11b7`, the port's `stale`); when this cast tried none, the byte is what an earlier spell left (Enlarge `02fd`, Sleep `061c`, Death Spell `3140`), which the port does not keep, so the walk stops, undefined and cited (`dqk 7fd8:10d9 reads DS:c7e5, ...`), as Death Knights' `dk_dispelled` does (decision 4). Tests (`test_queen_fight.c`): `test_dispelc_taken` (chance 70: 70 takes, 71 keeps), `_cells` (the count by the cell's terrain), `_again` (four draws on one node, the first taking it, and the notice's), `_stale` (the stale 5 gives 46, not 42: 46 takes, 47 keeps; nothing tried stops, undefined; equal levels read nothing), `_kinds` (0x1b and 0x46: no draw); `test_band_c7_dispel_clouds` no longer expects the stop. Mutants caught: the count by the node's kind, 0x1b or 0x46 dispelled, the chance's branches swapped, the stale read at equal levels or as the node's level, the aging (false) for the dispel, rounds 1 for 0xff, the own cell skipped, the roll's `<`, the stale's `- of`, the chance's 51, and a taken node not drawn again (`_again`, and the flow's RandSeed). Flow `dispel_clouds` (checks.md): BALTHIR's Stinking Cloud, then his Dispel Magic on its cell a round later: the caster level is his cleric level 10 against the cloud's 2 (chance 90, DS:c7e5 unread), and the cloud goes, against eclplay.

#### The Dark Queen's screen

VGA's mode 13h as the game sets it up (unchained, `65fa:06c3`), its
pictures and palettes from its libraries (`src/vga.c`): a picture record
(u16 height, i16 row and column of its hotspot, u8 width / 4, u8 format)
holds its pixels plane by plane, raw (0x10), raw with 0xff transparent
(0x15), ANDed and XORed on (0x11), PackBits of each row's four plane-rows
(0x12, 0x80 doing nothing: `10d7:0a1c`), runs of the planes' rows with
transparent ones (0x17), or entries of the library's records at their
places (0x19: `269b:0aec`); drawn at the place given less its hotspot, the
column down to a multiple of 4 (`269b:0a9c`), within a clip (`251e:06cb`).
A palette record (format 0x18: type, first, count, its cycles' count,
then 8-bit RGB, then its cycles, 4 bytes each: flags, rate, first, count)
sets its colours `>> 2` (`2796:0536`, `261b:00b1`), each shown as `(v <<
2) | (v >> 4)`, as DOSBox-X shows it, and its colour cycles
(`cok_vga_apply_palette`): the colours set are kept apart from the live
ones, which the cycles rotate (`DS:d145`, `cdc5`); a record changes
things where a colour differs from the one set, or where the cycles
running over its range are not as many as its own or one of them differs
in all four bytes from its own in order (the original's test); then the
cycles over the range stop, their colours shown unrotated again, and its
own start in the next free of 12 slots (`DS:d445`), each to step first at
the timer's tick (72.8 Hz, `251e:004d`) + random(8) + rate − 3; re-set
unchanged, the cycles run on. The changed colours are shown at once (the
original flushes them, `261b:0455`, at its next page flip, `19a4:06d3`,
before any wait: drawing goes to the back page between a begin, `05ee`,
and that flip, so that at every wait and delay the screen shows all drawn
so far, as the port's one screen does; the only moments it does not, a
picture's colours black for the time its decoding takes, no wait shows).
`261b:05be` steps the cycles that are due, each a colour along (up: each
takes the one before, the first the last) for each rate passed, as the
game waits: its delays (`1df9:052a`: the text's, `DELAY`'s, the
animation's, each let pass in steps to the cycles' times), the title's
wait, and, where a front end shows a key's wait as it passes, its menus'
waits (`1bdb:1008`: `cok_adventure_menu_animates`, `cok_drawing`'s
`animates`); eclplay's waits for keys pass no time. The cycles' random
numbers are the port's generator (`2102:0234` not ported); a wall set's
cycles move with its colours. The text is `GAME.FON`'s 96 glyphs of 12 rows, of
which VGA draws rows 0, 1, 3, 4, 6, 8, 9 and 10 in an opaque cell of 8 by
8 (`22b7:0c96`), a colour nibble mapped to itself but 8 to 0x17, the
window's grey (`DS:9d86`).

`src/dark_queen.c` draws, from `ALWAYS.TLB` (colours 0x00-0x0f) and
`FRAME.TLB` (0x10-0x1f, its record 41-44 by variable 0x3a, `20b2:047c`):
the full window (`20b2:0030`) and the 3D adventure screen (`20b2:00e4`:
the dividers, the view's frame, its lamps by variables 0x1fa-0x1fc, the
compass by the facing; the party's list and status: see Dark Queen's saved
games and party below); `PRINT` and `PRINTCLEAR` in the text window of cells 1-38 by 17-22
word by word (`1a62:0311`, colour 7, or 3 by variable 0x39); the bottom
bar's menus of framed buttons, each read by its first letter, Return
picking none (`1bdb:08ef`, `0801`, `008e`), `PRESS KEY`'s and a full
window's "Press [Return] to continue." (`1bdb:0495`), `YES NO`, `ASK
MENU`'s "what do you do?", `VERTICAL MENU`'s list; `PICTURE`'s small
pictures (`PICA`, `B` or `C` by id, `63ae:0078`, at cell 3, 3) and their
frames; and the 3D view (`8a8b:085a`): the map's wall sets loaded into
three slots from `8X8DB` and `8X8DC` (47 pieces each, a slot's colours
moved to 0x20 + 37 × slot, `8a8b:119d`), a backdrop from `BACK.TLB` by the
square (a night's one from hour 20 and before 6, variable 8), then the
pieces of the three rows ahead from the far one in, each place's piece at
its column and row (`8a8b:0435`, `DS:9134`), a door over its wall's,
clipped to cells 3-13. The title (`6523:0345`: `TITLE.TLB`'s eight
scenes, each on its backdrop, passed by Space, Escape or a key) and
main's menu (`5ebd:00ef`: Play, Demo, Quit) are `eclplay --start-menu`'s.

#### The Dark Queen in 16 colours

`DQK.CFG`'s word 0 at 1 (EGA: BIOS mode 0x0D) or 2 (the Tandy: mode 9) draws
its screens in 16 colours, as the original does with its files converted by
`INSTALL.EXE`, measured in DOSBox-X's EGA and Tandy. The port converts each
library as it loads it (`src/ega.c`, `cok_ega_convert`): the files stay VGA,
and a byte is still a pixel, holding colours 0-15. Against VGA:

- one palette, the 16 colours of `ALWAYS.TLB`'s record 0, set once at start;
  colour 6 (ab, 57, 00) shows as light red on both cards;
- no colour cycles, so no `random` draws (the title draws 7 in VGA, none in
  16 colours); the waits last as long as before;
- a colour to a pattern is the identity (8 stays 8), a fill takes colour & 15,
  the list's scroll fill is colour 8, and the wall sets are not recoloured by
  slot;
- a picture's column is 8 pixels on EGA and 2 on the Tandy (4 in VGA): the
  scroll bar's track shows it;
- the Tandy's mirror of a row turns its bytes but not the two pixels in each,
  as the original does, and its scroll bar is redrawn at each step.

Left out: the adapter check (the port has every display), and a 640K Tandy's
"not enough memory" message for its sound driver (the port has no memory to
run out of).

#### The Dark Queen's window library and start

Its menus are a list of controls (`2aa6`: buttons, areas, key filters),
each a rectangle the mouse hits and hotkeys, polled for a key or a click
(`2aa6:15e3`); `src/dark_queen.c` keeps each menu's own:

- the keys as `251e:00e7` codes them (an extended key from 0x100: Up
  0x108, Down 0x104, PgUp 0x101, PgDn 0x103, Home 0x107, End 0x105, Left
  0x106, Right 0x102, F1 0x110, Alt and a letter 0xff + the letter), a
  hotkey taking its letter in either case, `@` Return (0x0d or 0x0a), `#`
  Escape (or `` ` ``) (`2aa6:000e`); a key or click nothing takes beeps
  (`2102:0193`);
- the bottom bar's menu (`1bdb:1e29`, `0d26`, `08ef`, `0801`, `1206`): a
  prompt boxed from cell 1 (`1a62:0046`; a blank added unless it ends in
  `:`), a framed button an item after it, read by its first letter or a
  click on its box (rows 2 above to 10 below its top, 4 pixels past each
  end, `1bdb:008e`'s), the button then drawn pressed (FRAME 16-18, text
  0x83); disabled ones sunken in 0x80 with no hotkey; no current item,
  Return picking none; a filter before them giving Escape (and with the
  ECL's, the extended keys and Alt's) its code, which `HORIZONTAL MENU`
  reads past (`6c70:0e3f` with no escape: Up and Down would change the
  member selected), `YES NO` takes as No (`1bdb:0424`), main's menu as
  Play (`5ebd:00ef`: anything but Demo and Quit); Alt-S and Alt-T (the
  sound's toggles, `2023:0247`, `0272`: `docs/sound.md`'s "Dark Queen's
  sounds") toggle, then give their code as Alt and any letter does with the
  extended keys, else beep and the menu waits on; a menu that times out gives its item (main's: Demo after 70
  seconds, 12 after a demonstration: `DS:c5ce`, `c5d2`); the ECL's items
  as `6c70:0d51` has them (lower case, the `~`'s letter kept, a digit
  0x20 on: a letter P-Y), which `GAME.FON` draws as the capitals but for
  `f`; the small picture animating while it waits where one is shown
  (`1bdb:1008`: its frame drawn at once, the next each half second);
- "Press [Return] to continue." (`1bdb:0495`): Return, Ctrl-Enter or a
  click on its button; paging (`1a62:0311`) leaves its bar so, `PRESS
  KEY` draws the bar again;
- `VERTICAL MENU` (`6c70:1e91`, `1bdb:1f25`, the list `1b05:08b3`,
  `0055`, keys `0664`): the rows below the prompt to row 21, the current
  in light cyan; Up or Home, Down or End move it, wrapping; PgUp and PgDn
  go to the top or bottom row shown, then a page; the rows scroll; Select
  (S or Return), Escape or a click on the current row end it, the index
  stored either way; a click on another row makes it current. A longer
  list has the scroll bar beside it (`1b05:09aa`, `21e9:082d`: ALWAYS 12 and
  14, the track FRAME 20, 21 or 22 by the rows, the thumb FRAME 19); its
  mouse (`21e9:0a0f`, part 53e, `dqk_list`'s `scroll`), the pointer the sword
  over it: from the list's first pixel row, the up arrow takes rows -2 to 9 (a
  row up), the track the next length + 10 (above the thumb a page up, below it
  a page down, a page being rows - 1), the down arrow the next 10 (a row
  down). Each acts at once and, while the button is held and the pointer is on
  the arrow's picture (drawn pressed: ALWAYS 13, 15) or the track on its side
  of the thumb, again each 7 ticks of the timer (`21e9:02f3`: 96 ms); the thumb
  is dragged (`21e9:0570`), back at its place while the pointer is more than 40
  pixels past the track or off its sides, and the list follows at the release.
  **Known difference**: a button held on a row and moved over the others takes
  the current row along, scrolling past the list's ends (`1b05:0579`'s loop at
  `05fe`); the port takes the press alone. Every list of the game is this
  one; the rows start at the last list's top (`DS:1d14`), so a list come
  back to keeps its scroll;
- `INPUT NUMBER` and `INPUT STRING` (`6c70:2e7c`, `2ec8`, `1a62:0781`,
  `05c9`, the editor `6431:0001`): the bar's field, 38 cells, the text
  from cell 2 with its caret, Backspace or Left, Return; a number of five
  characters at most read as `2d84:000b` reads it (a last B, D, H or O
  its base; then digits below it, `-` making it negative, characters to
  0x20 passed over, any other ending it, in 16 bits: "12x" 12, "70000"
  4464, none 0), 0-32767 taken, asked again otherwise or on Escape; a string of 35 in upper case, stored on Escape
  too, " " for none;
- the mouse (`22b7:1be3`): on wherever a driver answers (the front ends'
  `--mouse` in eclplay; always in krynn), the pointer from pixel 8, 8,
  either button alike; its cursor drawn by the game, not the driver
  (`cok_drawing`'s `cursor`, `cok_adventure_cursor`): `ALWAYS.TLB`'s 1, a
  sword, over a control, its 2, a shield, elsewhere, at the pointer less
  its hotspot, to the pixel; hidden on the title, in the ending and while
  a line is edited.

`PICTURE` from 0xf0 shows a big picture (`63ae:0321`, `03b0`): `BIGPIC.TLB`'s
library n (240 and 241 the overland's halves, 242 the demonstration's),
loaded unless it is (colours 0x20-0xff black first), in the overland's
frame (`20b2:02d3`: the full window, FRAME 7 under row 16), its 304 by 120
at cell 1, 1, its palette with the water's cycles; on the overland (mode
3) the party's place over it, `ALWAYS.TLB` 29 at the cell past variables
0x25 and 0x26 (`7065:0011`). The graphics' state (`DS:5eac`, `5e98:0200`)
frees, as it changes, the small picture and the wall sets (reloaded by
the next view) or the big picture. The view again (`5e22:0000`, `PICTURE
0xff`) on the overland (variables 0x22 0, 0x24 1) is its map, variable
0x3e's, again; `CALL 3` waits its delay with no small picture too.
`PROGRAM 1` is the ending (`6523:03cb`): `FINAL.TLB`'s three scenes in the
overland's frame, each record over its first at cell 1, 1, with waits of
36 hundredths and more, as its code steps them; the other `PROGRAM`s but 0
(the camp, above) stop the run.

The start (`5ebd:00ef`): the title (`6523:0345`: each scene's wait,
`6523:000c`, gives its key's low byte, Space when the time runs out:
Space the next scene; Escape ends it, ALWAYS's colours not set again;
another key, or the last scene's end, ends it through `6523:0319`); main's menu (Play, Demo, Quit, its
name and version); Quit to DOS. Play is the camp's menu (`7368:046f`,
with no party): `GEN.TLB`'s picture under the window (`20b2:03ce`), twelve
buttons of 18 characters in two columns (`7368:01a7`), those a party needs
disabled (`DS:3c3e`); Exit From Game asks "Exit to DOS?" and quits
(`7368:081a`), Load Saved Game asks "load from where?" (`604b:2e87`: Tdqk,
Dkk, Exit; Exit back) and loads (see Dark Queen's saved games and party
below), Add and Delete their rosters, and Create makes a character (see Create Character below). Demo, or the menu's time, runs the
demonstration (`5f07:10cd` with `DS:ae59`): block 7's start with the speed
5, its keys read only where typed, Escape or `` ` `` ending it
(`5f07:0f46`, `DS:a890`), then a new game's state (`64b2:04ec` at `5ebd:039b`), the
title again (unless a key ended it), the keyboard flushed (`5ebd:040f`) and the menu.
The first one starts from startup's state (`64b2:0131`: a new game's with the lamps,
variables 0x1fa-0x1fc, 2; `startup_state`), as Play's first party does: variable 0x22 is 1,
so its battle is on the dungeon's field. Its battle (29 records, 3 against 16 that can act, the computer
playing both sides, part 51f) is lost or won with no question and no results (`75cc:1385`), and
the script goes on alike. Escape and `` ` `` are tested after each turn (`5045:06cf-070e`, the
drawing's `demo_key`) and by the keyboard's reader (`2093:0078`: the computer's keys and
the keys the battle's setup drops, `2093:0136`), not by a menu's read (`251e:00e7` alone): the battle
ends after that turn, or before the first, its round finished (`5045:0734-0765`). `krynn --game dark-queen`
shows it all in 256 colours (its frames eclplay's, its window's colours
compared with them in its `--shots`).

#### Dark Queen's characters

Its record is `dark_queen_character` (`src/rules_dark_queen.c`, each field
with its evidence: where Death Knights' import `604b:0d65` moves Death
Knights' field to, where the ECL's fields `6c70:040d` and the stats
`177e:0be2` have it): 0x19e bytes in memory and in its files alike, so
that the record is not of a variable length and fits the buffer
(`COK_CHARACTER_MAX`); what varies, its items and effects, the port holds
in the character's lists, as it holds the earlier games'. Its C rewrite
keeps an enum as an int: race, class, undead, gender, alignment, status,
hostile and deity are words, named by their low byte (the high one 0 in
every file and import), which the ECL reads as words. Its name is a C
string at +0x68 (the layout's `c_name`: `cok_field_name` and
`cok_field_set_name` read and write a name in either form), it knows its
spells as bits (`KNOWN_SPELL_BITS`, 16 bytes at +0x157, by id - 1) and
has nine levels of spells a day in each of its four rows; it has the
former levels and the level a human changed class at (+0xac, +0x92), but
no fighter level, shares, levels shared out, icon colours or experience
for a monster's hit points. The derived fields are recomputed as the
original recomputes them: the stats by `177e:0be2` (`COK_STATS_DARK_QUEEN`)
and the levels by `8bcc:07f1` (`COK_LEVELS_DARK_QUEEN`, below), the first
where the loaders run it, the second only where the original does (a
character joining the party from the roster, `604b:2021`, training and a
knight's new order: not a `.QCH`'s read, a saved game's load nor Death
Knights' `Dkk` load, so that a loaded record keeps those fields its file
holds): `cok_character`'s readied slots are the stats'.

A character's file is one (`saves.character_files`
`COK_CHARACTER_ONE_FILE`, `.QCH`; `cok_character_from_bytes` and
`to_bytes` for the copies a saved game holds): the record, then, while its
items' far pointer (+8) is not nil, items of 17 bytes, as many as the
pointer's low word (the writer `604b:2200` puts the count there, as a long),
then, while the effects' pointer (+4) is not nil, effects of 9 bytes, each
with its next pointer (`604b:05fd`). An item is 17 bytes in its files
(`rules.item_record`): the port holds it as the original's 0x3d-byte item
in memory, those bytes at +0x28 (+0x28 its type, +0x2c its weight, +0x32
readied, +0x35 how many), with a name at +5 that no file holds; a scroll
(type 0x49) is followed in a file by as many items as it holds, which
`604b:05fd` drops with it ("SCROLLS DROPPED!") whenever there are any, so
that the port holds no scroll's contents (its writer refuses one with
some). The pointers' bytes the original writes as its heap has them; its
loader tests them against nil only: the port writes the items' pointer as
the original does (their count), the effects' and each effect's next as 1
or 0, and the others 0. Every shipped `.QCH` reads and writes again byte
for byte but those, and the six characters of the shipped saved game
(`SAVE\SAVGAMA.QSV`, from byte 0x40f) read so are, but for the pointers,
the original's party in memory once it has loaded them, its recompute
`177e:0be2` run (DOSBox-X, 2026-10-27; `tests/test_party.c`). `ITEMS.DAT` is the item types, 128 of 16 bytes read
from its start (`64b2:0006`; `files.item_types_at` 0 where Champions'
skips 2); `ITEM.DAT` 254 items of 17 bytes, entries 1-254 of the
treasure's table (`64b2:066c`, entry 0 all 0xff).

Its monsters are `MONCHA.GLB`'s records by id (`archives.monster_library`:
`cok_monster_read`, `604b:257c`): a big-endian size, then PackBits of the
record, a count of effects and of items, the effects of 5 bytes and the
items of 17, its pointers cleared, its item count and the classes whose
items it can use (DS:63f3's bits by its classes with levels,
`characters.class_usable`) set again; all 98 read. Their icons are `CPIC.TLB`'s records
(`archives.icons`, the loader's names without digits: `file_digit` is 0).

Death Knights' characters import (`characters.import`'s
`COK_IMPORT_DARK_QUEEN`, `604b:0b82`, the `.pc` files of the Death Knights
save path `DQK.CFG` names, and `604b:2bcf` a Death Knights saved game's,
`SAVGAM<letter>.PTY`'s `CHRDAT<letter><n>.GAM`, its NPCs left out): the
record whole or not at all, 64 moves into a zeroed record, the name made a
C string, class 7 (the eighth's levels) made class 1; the effects (`.EFF`,
at most 0x8c bytes), each id by `604b:1cc7`'s map; the items (`.JNK`, at
most 0x3f0 bytes) each made Dark Queen's 61 bytes (`604b:181b`), its
name's words by `604b:1bf1`'s map and its spells by `604b:1ea3`'s (a
scroll's three, another's power an effect where +0x38 is 0x80), type 0x34
made 0x33, type 0x36 dropped; the spells (`.WIZ`, under 0xdd bytes): the
memorized and known by the spells' map, the known as bits, the spells a
day's rows 0-3 to rows 0, 1, 3, 2. The hit points are capped by level
(`86b8:354b`, `cok_queen_most_hit_points`) and the recompute follows when
the character joins; not ported: the item of type 0x3a readied again
(`86b8:1965`).

The levels (`src/queen_levels.c`, tables in `src/data_dark_queen.c` from
the data segment, `cok_dark_queen_data`, which `tests/test_dark_queen.c`
compares with `build/DQK_FULL.EXE` byte for byte; the descriptor's `data`):
the experience a level needs (`8bcc:0e9c`, 19 longs a row of `DS:0852`, the
row by class and deity, order or robes, `177e:1f39`; past level 17 so much
more a level from `DS:028c`, level 0x29 `0x7fffffff`), whether a class may
train (`177e:1fe5`, by race `DS:17dc`'s top levels, a knight of the Crown
the 18th, of the Sword the 18th, of the Rose the 40th), the spells a day
(`8bcc:000f`, 29 levels of 9 in the tables of `DS:0b96` chosen by `DS:0847`;
a wisdom's extra cleric spells), the saving throws (`8bcc:0c72`, `DS:13cc`,
7 classes of 22 levels of 5: the best of the classes with levels, a dwarf's,
kender's or ring's bonus), the thief's skills (`8bcc:0af3`), THAC0
(`DS:6359`), the highest level (+0x91), the attacks (+0xb3) and the classes'
items usable (+0xbf, `DS:63f3`; a readied item of a class no longer usable
is put by), and the hit points a level gains (`86b8:380e`: the better of two
rolls of the class's dice, a first level's several, plus the constitution's
(`86b8:3a5b`, `177e:20ce`), the sum over the classes counted; at the top level
(`DS:640a`) a flat 1, 2 or 3 by the row). The dice are the original's
generator (`cok_random_select`), so a seed set at the title (the port's
`--seed`, the box's `seed=`) rolls the same hit points in both.

The combat tables (`cok_dark_queen_data`'s `table[]`; `tests/test_dark_queen.c`
checks each element against the executable): the placement's moves, quadrants,
quadrant directions, the first rank's centres and formations (`59c7:128e`,
`59c7:16b3`), the line directions (`5bb8:1e9b`), the steps (`DS:6189`, `6192`),
the terrain (`DS:6197`: 77 values, to the footprints at `DS:62cb`; 4 bytes a
value; `59c7:0a69`, unbounded, so values 66-76 are read too), the terrain flags
(`DS:5d7b`: 32 bytes, all copied by `59c7:0783`, where Champions has 16),
turning undead (`DS:5a6a`: 13 kinds of 11, `52db:1117`), a spell's area half
widths (`DS:5a40`: words, 7 rows of 3, `52db:48aa`), the footprints (`DS:62cb`:
12 bytes a size, `5837:000a`; six cells, `5837:01b9`; eight sizes here as the
count is not bounded by any code found), a cloud's cells (`DS:6342`-`634a`, k
1-9, `5837:13c4`, nine where Champions has four), the helpless effects (`DS:6313`,
k 0-3, `177e:0a19`) and the battle-only effects (`DS:00a2`-`00b1`, k 1-16,
`148f:1b66`; the port's index is k - 1, which the shared loop in `round.c` counts
from 0 as well, so the table starts at `DS:00a2`, index 0). `75cc:06cb`
reads a second, 18-entry list at `DS:631e` (`631e` + k, k 0-17) whose role is not
named; it is not filled. Not filled: the beside tables (`DS:62f0` holds footprint
bytes; no reader found), the cone sides (`DS:8cc8`, casting), the area templates
(`DS:03b5`, treasure).
The spells and effects (`src/rules_dark_queen_magic.c`, `cok_rules_dark_queen`'s
`spells` and `effects`; `tests/test_dark_queen.c` checks them against the
executable): the names are far pointers at `DS:25c7` + 4 * id (pushed by
`8438:0009` and kin): ids 1-0x89 (0x41, 0x61 and 0x63 point at an empty string),
none for 0x8a-0x8c;
the spell list headings are `DS:8b2e` + 41 * level ('Special', '1st Level' to
'9th Level'); the spell records are `DS:27e9` + 22 * id (ids 0-0x8c, in
`spell_table`), the level at +2 and the effect at +14, not the 16-byte record the
shared readers take (so no `COK_DATA_SPELLS` shape yet); the handlers by spell id
are `DS:af45` + 4 * id, stored by `7fd8:46bb` and `4892` (136 ids; 0x41, 0x5f, 0x61
and 0x63 are never stored: `DS:af45` + 4 * id is 0:0 there, and their stop cites
that); and by effect id `DS:bee8` + 4 * id, stored by `78e4:4fb2` and `549e` (227
ids; 0x80, 0x90 and 0x9d are never stored, and their `{0}` stops "has no
handler"). Each handler is its routine, cited (`dqk seg:off`, past an overlay
stub: 0x75's `2d99:10a3` is `52db:4fd1`, ported in part 37i) and all ported, a bare retf included
(`push bp; mov bp,sp; pop bp; retf`, by its bytes): COK_FX_NOTHING for 40 effects
(`78e4:4f2f`, `0218`, `0238`, `02b4`, `09ce`, `0aca`, `0d30`, `10c0`, `24c3` and
`7e76:0075`). Effect 0 is COK_FX_NOTHING only until start-up's stores are run over:
`DS:bee8`-`beeb` is its far pointer, and SETUP MONSTERS (`6c70:2dc3`, `mov %al,
DS:bee8`) and other stores overwrite it, so id 0 = NOTHING holds only after
start-up (SETUP MONSTERS' sprite is kept apart from it, see the encounter above). `tools/dqk_magic_ids.py` prints the
handler lines from those stores. The named spell ids are the Dark Queen spells
of the same name (Entangle is 0x4e here, not Champions' 0x4f), and two roles:
an item's Fireball is the Necklace of Missiles (0x85, the dice at `7fd8:1545`),
a deity's granted Bless is 0x3e (kind 3, level 0, one of the granted powers
0x39, 0x3b-0x40; Bless 0x01 is the spell). Casting's `cast.c:2936` hard-codes
`level_of(game, 0x4f)` for Entangle, which is Faerie Fire here: done. The named effects' ids are `cok_dark_queen_effect_ids`, set by the effects' parts with each routine.

Train Character (`6be8:0022`, `src/queen_train.c`'s `queen_train`) and Knight
new Order (`7368:10c2`, `queen_knight_order`) are the camp's: the classes
the experience takes up a level in, in the hall variable `0x30`'s bits (or
anywhere with `DS:bd92` set, which no routine found sets), each a level, the
hit points, the screen "will become: a level n class" and Yes, "Congratulations...",
and the experience held below the level after's (6be8:0385); the order
changed with its hit points and levels lowered while the experience falls
short (`7368:0fe0`). The creation's silent training (`66e5:1a90`) is
`queen_train_silently`: the variable 0xff, `DS:bd92` 0, silent (no hall, no
experience cap, a mage's spells by order and level 3, 5 and 7), trained again
until nothing trains, the variable and `DS:bd92` put back. Checked against
the original by `dqk_train.py` (Train, Knight new Order, the saved game
written) and `dqk_add.py` (Add, the levels as the original computes them).
The item power put by when a readied item's class is lost (`86b8:1965`, `16f7`)
is ported (part 50b). The Add Character import's levels put it by too (part 53d: `queen_levels`
in `dark_queen.c`, so a single-class mage or cleric with Death Knights' Gauntlets of Ogre Power
readied is no stop). The import's own second readying of a readied Cloak of Displacement
(`604b:0c5e`-`0cb3`, `86b8:1965` twice) is `queen_import_ready_again`, in Add Character and in Load's
Dkk: the cloak's effect goes last, its value 0xff again (part 53d, `dqk_add.py`'s runs c and d). The new-spell picker of a mage's or ranger's training (part 48a) and the
level drain by PROGRAM 3 are ported too. What remains for step 4 (combat and effects): the NPCs'
levels at joining (`3491`).

The ECL's `0x0401`-`0x0800` are the selected character's fields alone
(`ecl.game_fields_only`; `game_first` 0x401): `0x041f`-`0x04ab` the
record's bytes from +0xce (the memorized spells and on, `COK_ECL_FIELD_RAW`;
a store of 0 forgets a spell there, 0x80, and 0xff is 0:
`COK_ECL_FIELD_FORGET`), the others by its table (`6c70:045a`, 58
addresses), the ints as words (`COK_ECL_FIELD_INT`), a store of the status
making it able to act or not (`COK_ECL_FIELD_STATUS_INT`); an address no
field is reads 0 and a store to it does nothing; a store goes in whole,
whatever its operand's width (`6c70:06d2`). `eclplay --game dark-queen
--character FILE.QCH` adds characters to run blocks that read them (the
party's other options are a playable game's).

#### Dark Queen's saved games and party

A saved game is `SAVGAM<letter>.QSV` (`saves.game_size` 0x1f1d: `604b:28f8`
reads it, `604b:31a7` writes it; `cok_saved_game_read` and `write`, which
hold it where they hold the earlier games'): the variables
`0x0001`-`0x0400` (the 1 KB at far `DS:b20f`, from its second byte); then
`DS:c9f0`-`c9f4`, the party's square, facing, wall ahead and square's
byte; the last mode and the mode (`DS:ae67`, `ae57`), words; the wall set
`LOAD FILES` last loaded (`DS:ca03`, a word: `wall_ids[0]`) and `DS:ca05`
(a word no routine found sets: `saved_extra`); the party's size, a word,
at 0x40d; each character as its `.QCH` holds it (`604b:05fd` for each,
the scrolls' contents the party read before it holds counted,
`86b8:1f75`, so that a scroll's are always dropped, "SCROLLS DROPPED!";
the writer `604b:2200` for at most eight); then, up to 0x1f1d bytes,
whatever `DS:c6de`'s buffer holds, which the loader reads none of: the
item table (`ITEM.DAT`'s 254 entries after entry 0's 0xff, read at startup
by `64b2:066c`: `files.item_table`, the adventure's `item_table`), its
first bytes. Both shipped saved games (`SAVE\SAVGAMA.QSV`, the one the game
loads, and the one beside `DQK.EXE`) read and write again byte for byte
but the characters' far pointers (the original's heap; `tests/test_party.c`).
The loader stops at a character it cannot read whole and fails, keeping
those it read before (the port fails the whole).

The vault is `VAULT<letter>.DAT` (`saves.vault_items` 50:
`cok_vault_read_game`, `write_game`; `63ee:0239` reads it, `63ee:00df`
writes it), 866 bytes as shipped: the coins, 12 bytes into `DS:b1db`; a
word the writer makes 0xffff and the reader passes over; the count of
items, a word; each item's 17 bytes (a scroll followed by its contents,
which the port refuses, holding none); then, for each item short of 50,
17 bytes of `DS:c6de` again. The shipped `SAVE\VAULTA.DAT` is empty (its
items the item table's first) and writes again byte for byte. The game
touches it as a saved game is written under another letter than its own
(`DS:c3ea`, 'Z' for none): the old letter's read (`604b:35bc`, an empty one
for 'Z') and written as the new letter's (`3600`); a load makes the
saved game's letter the vault's (`604b:2ab4`).

Part 43a (`dqk-43a-vault`, `queen_vault.c`): the vault's menu (`771f:09a0`, from `cok_treasure_vault`
when COMBAT wants the vault), its file and Deposit. Each visit reads the letter's file (none for 'Z';
a missing one is empty) into the pool and the count (`DS:acd4`), and Exit writes `VAULTT.DAT` with the
pool's items and makes the letter 'T' (a visit never writes the letter's own file). The menu lists View,
Take (with money or items in the pool), Pool, Money (a member's coins 4 to 6), Items (a member's items)
and Exit. Deposit (`86b8:1315`) puts an item last in the pool and stops at 50 with "Vault is full!" on
row 21 ("Scroll Bundle won't fit into Vault!" for a bundle); Take takes one from the count. View's Drop of
coins puts them in the pool in a shop, in the treasure and in the vault (`86b8:2c32`, modes 1, 6 and 10).
Known differences: in the vault's Items, Trade with nobody viewed since the program started lights the
first member, where the original lights no name (decision 1: left as it is; do not type Trade before a
View in a flow). "Vault is full!" can come early in a new game begun in a session with a fuller vault:
the original's count stays the last vault's, and the port keeps that. A vault file that is broken, or
cannot be written, stops the run with the error, as Save does; the original asks for the save disk in a
loop. Not ported: a marked bundle of scrolls and a filled one in the file (not in play).

The save path is the game's `SAVE` folder (`DQK.CFG`'s floppy letter 0,
`217e:0132` with 'S'): `--saves DIR` where given, else the assets' `SAVE`,
which the port reads but never writes (Save and Remove then log that
nothing was written).

The camp (`7368:046f`) with a party: the mode 0, the last mode the one it
was; its screen; the party's list where a member is selected; its buttons
on as `DS:3c3e`-`3c49` say (with a member selected all but Train and
Knight new Order where variable 0x30 is 0 and `DS:bd92` too, which no
routine found sets, and Add where six non-NPCs are
in; without, Create, Delete, Add, Load and Exit); Up and Down select the
member before or after. Load Saved Game (with a party not saved, "Game not
saved. Load anyway? ", `DS:7e93`; the party emptied): "load from where?
" Tdqk, the letters A-J of `SAVGAM?.QSV` there are, "load which game: "
with those alone (`DS:af15`'s list), "Loading...Please Wait", the saved
game read (`604b:2ab4`, `28f8`: `cok_adventure_restore`; `DS:b1ed` set,
so that the first block entered keeps its locals 0x97-0xc8, `6c70:0001`:
`keep_vars`), the game's speed the variable 0x12 (the shared waits' `game->speed`:
the original's waits read the variable, so the mirror is taken from it after the read;
`load_saved`), the frame's
colours where variable 0x3a changed, the map or the overland's big picture
again; none loaded, a new game's state (`64b2:04ec`). Dkk's (`604b:2bcf`)
lists the letters of `SAVGAM?.PTY` in Death Knights' save path (`DQK.CFG`'s,
the port's `--import`) and imports one: a new game's state, its party's
size (the byte at Death Knights' 0xa18, at most 8; `b1ed` clear again,
`64b2:04ec`), then `CHRDAT<letter><n>.GAM`
from 1 while there is one, each imported (`604b:0b82`) and joined unless an
NPC. Save Current Game
(`604b:3395`): "save which game: " A-J, "Saving...Please Wait", the file
and the vault as above, the game saved (`DS:ae5b`). Remove Character
(`7368:066f`): the member written to the save path (`604b:23a7`:
`<file name>.QCH`, `5e98:0044` taking out ` =+<>"[].*,?/\:;|`; where the file
is there, "Update <name>?", No asking "New file name:") and removed
(`177e:1e31`: the one before it selected, or after it where it was first),
the game not saved (`7368:061b`);
an NPC's removal is Alt's Drop (`7368:06b2`, `0ee9`: part 51d), with no file written. Add Character
(`7368:08dc`): "add from where? " Tdqk (the save path's `.QCH`) or Dkk
(Death Knights' `.PC`, imported); the roster (`604b:054a`, `028a`: each
named by its record, by name; none, "No characters to load." in the bar for
the speed's time, `177e:153c`), "add a character: " over its list ("Add
Exit"; the list as `VERTICAL MENU`'s, `1bdb:1f25`), each member's name
after "* ": Add (or Return) joins the current one but a member's where
fewer than six others (eight with an NPC) are in and fewer than three
rangers ("too many rangers in party"), until Exit or six. Delete Character
(`7368:0c23`): the save path's roster ("No characters to delete."),
"delete a character: " ("Delete Exit"), "Delete <name> forever? " and
"Are you sure? " erasing its file. View Character
(`86b8:0b0c`): the sheet (`86b8:0000`: its window, `20b2:00a4`; name and
status, gender and age, alignment, race, class with a cleric's deity
before it, a mage's order before "Mage" and a knight's order after, the
levels, the experience centred, the scores with a strength's exceptional
one and a '*' where a score is not its base, the coins, hit points and
their most, AC, encumbrance, THAC0, movement and damage), then its menu
(Items, Spells, Trade, Deposit, Drop, Lay, Cure, Exit by `86b8:0b0c`'s
tests), Exit or Escape back; its readied weapon and armour lines
(`177e:03fc`, rows 21 and 22: the item's name, `src/queen_items.c`: an
item's words +0x29-+0x2b last to first, each a C string by id from
`DS:3f55`'s table, those not hidden by +0x33's bits, a count first and the
last word's plural where there is more than one, "* " where an effect 5 is
on a member and the item has a bonus, and a ready column ` Yes\t` or ` No\t `
in Items' list), and, as the menu is built again each time, Items
(`86b8:0f41`: the member's items listed under "Ready Item", a bar of Rdy,
Use, Trade, Deposit or Drop, Halve, Join, Sell and Id and Exit by the
mode and the character, Return taking the first; Rdy `86b8:1965` readies
an item or unreadies it, with its messages "It's Cursed!", "Wrong Class",
"already using <item>", "Your hands are full!", "Wrong Magical Order",
"Usable Only By Kender" and "Thief Level Too Low"; Trade `86b8:1c58`
through the picker `86b8:3ae5` ("Trade with whom?": the party's list, Down
or End, Up or Home, Select, Exit; each row a mouse area, a click making that
member the current one; it starts on the member last given to, which View
sets to the member viewed, `86b8:0b1d`) and "Overloaded" `86b8:2fbf`; Drop asks
"Lose it?" under "Your <item>will be gone forever"; Halve `86b8:1d13`;
Join `86b8:1fda`; all but a bundle of scrolls, whose contents the port
holds none of (a scroll's own contents are read: Use is ported, part 50a), and
the shop's Sell and Id (part 41a) and the vault's Deposit (part 43a) are ported; the power an item puts on or takes off when it is readied is ported, part 50b), the coins' Trade (`86b8:286a`, the
picker's "trade to?", "select type of coin " over the coins' box, a number
typed on the bar `86b8:2586`, "Overloaded" `86b8:27ac`) and Drop
(`86b8:2c32`), and the stats' recompute it starts with (`177e:0be2`). Spells
(`86b8:0d24`, part 46a: the list in mode 0, then the sheet again; checked by `dqk_magic.py`'s `view`)
is ported; Lay and Cure (`86b8:3200`, `3319`: they heal and cure by effects,
step 4) are ported in part 51c (`queen_view_lay`, `queen_view_cure`), with a former paladin's
rule (`177e:21bd`, `queen_former_paladin`: human, a level over +0x92) that gives them too outside a battle. Begin Adventuring
returns to main, the mode the last (4 for none), its screen
(`7368:07af`-`0804`): a game not loaded with small picture 9 not shown
(`DS:ae42`) the overland's frame on the overland in mode 3, else the
adventure's screen, the party's list after either; a game loaded, in mode
0 or 4 the adventure's screen and the list, in mode 3 the overland's frame. Exit From Game with a
party not saved asks "Game not saved. Exit anyway? " (No saves it).

Create Character (`66e5:2f95`, `src/queen_create.c`; its tables, `DS:0328`
(the race's classes), `0563` (the class's alignments), `03f3`, `04b7`, `02b8`,
`04fd` (the ages and limits), `180d` (the kits), `6359`, `16cd` and `27e9`,
are `src/queen_create_data.c`, which `tests/test_dark_queen.py` compares with
the data segment): the record starts with armour class 0x32, THAC0 0x28, size 1,
active, icon slot 0x0d; then the form (`66e5:2a6c`), the cleric's deity, the
rolls, the name, the icon and "Save NAME?". The form is the dialog toolkit
(`2aa6`: 32-byte items, a group of radio buttons the pointer or, with no mouse,
`66e5:2967`'s keys select: Left and Right the column, Up and Down the row but
through the gaps, Return the button; Done and Exit on the bar, D and E) of
race, class, alignment (lawful, neutral, chaotic by good, neutral, evil) and
gender, whose buttons the callbacks (`2581`, `26d4`, `26a1`, `26c2`, `26c7`,
`2323`, `2459`, `2532`, `230c`) disable and enable; ALWAYS.TLB's records 16, 17
and 18 are a button off, on and disabled and the text is drawn only where
it changed (the original redraws the items that changed). Done (`220a`) gives
the race's effects and size (`1839`), the experience 1,000,001 (500,000 for two
classes, 333,333 for three), the class's first levels (`0dbf`), the thief's
skills, THAC0 and the classes usable (`DS:6359`, `63f3`) and the saving
throws. A cleric (not a dwarf) picks a deity from the good or the neutral
gods ("Pick Diety", `36b0`; dwarves are Reorx's) and gets its gifts. The roll
(`1a90`) is the age (the race's dice, `DS:03f3`; a multi-class has the most of
its first class's), each score the best of six rolls of 3d6 + 1, the race's
adjustments, then `0f47`'s age change and limits, the class's least and an
exceptional strength (d100 + 1); the money (200 steel), the spells a day and the
known spells, the hit points (`86b8:380e` over the classes, divided by their
count) and the silent training (`queen_train_silently`). The generator is
`2102:0234` over `DS:ca0e`, as in the camp's Train, so a seed set in both
rolls the same (`dqk_create.py` writes the port's, logged as `seed:`, to the
original). The sheet (86b8:0000) and its bar (Done, Reroll Stats, Modify, Exit;
Modify is `queen_modify` with `creating` set) follow; then the name
(`193f`: "Character name: ", up to 15 characters, not empty or a digit first,
asked again; Escape ends the creation), the body's default (`66e5:0001`) and
the icons' picker (`0cf1`: 49 bodies of CBODY.TLB in a 7 by 7 grid of 24-pixel
cells, ready and action shown at the right; arrows wrap, D is Done, E or Escape
Exit, a click picks a cell), the question "Save NAME?" and, on Yes, the known
spells (`30d3`: a mage's first level and those its order gives), the kit
(`34e4`: the race's and class's items, the first weapon readied) and the file
(`604b:23a7`, `NAME.QCH` in the save path). The mouse cursor over the form is the
sword over a button and the shield elsewhere; back at the camp the original
keeps the shape the form last gave it until the pointer moves, where the port
chooses it at each draw (a difference of the cursor's shape only, which the
check masks at the pointer and which the next move ends).
Checked against the original by `dqk_create.py` ([checks](checks.md)).

Modify Character (`6a87:1293`, `src/queen_modify.c`; the camp's and Create's
Modify button's, `queen_modify(game, character, creating)`): only a character
of the experiences creation gives (1,000,001, 500,000 or 333,333; the original
also takes "HALIBUT" as a fourth word on its command line, which the port has
no way to give) is modified, else its name and " can't be modified." on the
bar; each readied item is unreadied first (`86b8:1965`: a cursed one says "It's
Cursed!" and stays; one with a power, `+0x38` 0x80, has it taken off, `86b8:16f7`,
part 50b; the walk ends at a Spiritual Hammer, which its own power's removal frees); the sheet is drawn, the scores are set to their base (the
sheet's `*` gone), and the bar "Modify: Next Previous Add Sub Keep Exit" runs
over six fields in turn, the scores (STR to CHA), the name and the hit points
(DS:748a): Add (Right) and Sub (Left) change the lit one within its race's
limits (`DS:02b8`, 16 bytes a race: strength's by gender, its exceptional one
past 18 for a knight, fighter, paladin or ranger, the others' least and most)
and its class's least (`DS:04fd`, 6 a class), Next (Down, End) and Previous (Home,
Up) go to the next or the one before (strength's Previous is the hit points,
charisma's Next the name, or, in Create, the hit points; the hit points' Previous the
name or, in Create, charisma); wisdom keeps a cleric's first spell a day at 1;
a mountain dwarf paladin's charisma stays 17; constitution adds to or takes from
the hit points' most (the levels' least, `6a87:007e`, or most, `86b8:354b`),
and the hit points' Add and Sub within the same; a click on a score's row,
the hit points' (the right of row 3) or the name's takes it. The name is
edited in place (up to 15 characters, `x`-`z`, Left and Right wrapping,
Backspace, Delete; Return, Down or End on to the hit points, Home or Up to
charisma, unless another member has the name: "Already a NAME in party!");
the derived block (hit points, armour class, encumbrance, THAC0, movement,
damage) is recomputed (`86b8:065e`, `177e:0be2`) after each key. Exit
(`6a87:01e5`) gives the scores, the exceptional strength, the hit points' most
and the name back as they were and recomputes; Keep (`6a87:025e`) recomputes
the spells (`8bcc:01e7`, `cok_queen_spells`), makes the mage's spell book again
(`6a87:1599` forgets each mage's spell by `id / 8` and `id % 8`, a bit off from
the others' `(id - 1) / 8`, so the bit of the spell after it is cleared, then
`66e5:30d3`), the hit points' base from their most less the
levels' average constitution bonus, and keeps the scores as the base's.

The party's list (`5e22:023b`) is drawn from column 1 in the camp, else
0x11: "Name" and "AC" "HP" in light red on row 2, a row a member from 4,
the selected member's name in light cyan, others grey (black where it
cannot act, light magenta where it may train), its AC (0x3c less +0x18e)
ending at column 0x22 and hit points ending at 0x26, light cyan below their
most; not on the overland nor under a big picture shown outside it
(`DS:b256`). The status (`5e22:03f8`, `cok_drawing`'s `status`): the time
on row 15 ("h:mm AM", "12:mm PM", from variables 8, 7 and 6), the square
on row 13 unless variable 0x1a is set, the compass's needle, "camping" or
"searching" on row 14; `CALL 1` draws it too (`6c70:1685`). Its rows are mouse areas
in the bars that show it (part 52e: `bar_menu_list` and `list_click` in
`dark_queen.c`, `1bdb:0c00`): a click selects the member, Order's moves it
to the row, the treasure's ends its menu for that member; in the camp
(`camp_menu`, `7368:03e4`) a click on the member selected is View Character;
WHO's picker (`queen_pick_member`, `6c70:2fe0`) takes Select alone, and
Escape takes the member shown.

Begin Adventuring (`5ebd:00ef`): the copy protection (`65cc:008b`, a word
from the journal; DARK-QUEEN.md's decision) logged and passed over, its two
random draws (`65cc:00cb` random(20), `00d8` random(3)) made, the adventure's
screen with the party's list and status, then the game
(`5f07:10cd`): the block variable 0x16's, or a new game's 4, entered
(`cok_adventure_enter`); then its loop: the adventure's commands
(`6fea:0365`, in 3D, mode 4: "Area Cast View Encamp Search Look Inv" on
the bar; Right, Down and Left turn the party and draw the view
(`8a8b:085a`) and status again; Up checks the step (`6fea:000a`: an edge
sets variable 0x21) and ends the command; Search turns variable 0x19's
bit 0; Look sets its bit 1, passes ten minutes and runs the location
vector again (searching or not as before); View the sheet; Area and Inv are part 52b, below; the list's keys pick a member
(`5e22:067c`); Cast is part 46c, below; Encamp is below); the
after-move vector; the last square in variables 0x17 and 0x18; the step
(`6fea:0753`, `00c6`: where the way is open, the square ahead, wrapping at
the map's edges, a minute passed, ten searching; on the overland, with
variable 3 below 0xff, its travel, `6fea:01a7`: the mark's cell put back,
a square the way it faces within 0-37 by 0-14 into 0x25 and 0x26, the mark
again, twelve hours passed; then the small picture freed, `63ae:02b0`);
the view; the location
vector; each `NEWECL` entering its block (`5f07:0ff4`:
`cok_adventure_reenter`); a loaded game's locals are cleared again from
the block after its first (`DS:b1ed` cleared). The clock (`1396:044d`): variables 5-11 carried
by `DS:634b`'s 10, 10, 6, 24, 30, 12 and 100 (a hundred years age the
party), a day turning the moons (`1396:000e`: phases in 0x1fa-0x1fc, days
in 0x1fd-0x1ff, every 8, 1 and 6 days, the lamp drawn), then the party's
effects' minutes (`1396:019f`: one that runs out, `148f:017d`, stops the
run). The shipped saved game's party is at the start: block 4, Palanthas;
its palace and Leave take it to Caergoth, whose ruins (journal entry 65)
start variable 0xa0's count of steps: three on, huge shadows; six on,
dragons attack, whose fight (`SETUP MONSTERS`, `6c70:2db1`, and the battle, `5045:059d`) is
ported, with no stop (the encounter and the battle are both ported). The mouse's four areas over the view in the commands
(`1bdb:1aef`: turn left, step ahead, turn right and turn around, each a
click as its arrow key, with its cursor) are ported and checked
(`dqk_view_mouse.py`); the areas of the outside-3D commands (`1bdb:1beb`) are ported in part 52a (`bar_menu_areas`). The party list's control (`1bdb:0a33`) is ported in part 52e:
the bars that show the list take a click on a row (`dqk_list.py`).

Part 52b (`dark_queen.c`'s `area_map`, `inventory_show`, `commands`, `adventure` and `start`; `dqk_area.py`): Area
(`6fea:0427`) turns the overhead map on and off (`game->overhead`, DS:ca07) and draws the view; with variable 0x1a
set and no Helm it says "not here" and keeps the flag. The map (`8a8b:000d`) is the 11 by 11 squares around the
party from TOPVIEW.TLB: each square's record is 1, plus 1 << d for a wall on side d (`cok_view_wall`, dir 2d),
the origin kept inside the map, and the party's record 0x11 + facing / 2 at its square; it stays until Area is
chosen again, a script stores a value not 0 in variable 0x1a (`6c70:0740`: the view is drawn at once) or changes
0x22 (`6c70:07cd`), an encounter shows its sprite, or a game is loaded (`604b:2a10`) or a new one made
(`64b2:05b9`). Inv (`6fea:0241`) lists the party's 40 plot items (variables 0x6f-0x96, each not 0, in order, from
"Crylokon" to "Item 39") in a list with Exit, or "Empty!" where none, then the screen as it was (`177e:1ad1`);
View in the menu draws the screen as it was too. A game loaded in 3D draws its view after its entry
(`5f07:11bb`, the view not black). A lost battle ends the script at its COMBAT (`5f07:0fcb`). After a lost party in an
entry's run the menu waits once more (`5f07:11f3`), the list empty after a battle (`75cc:0736`); with nobody selected
Cast does nothing (`6fea:0490`; measured) and View, which hangs the original, nothing either; its first command that ends it (Encamp, a step, Look) goes to the run's end: a load asked
is loaded (the camp from main takes it), else main makes a new game and the camp from main (`again`,
`5ebd:039b`), the copy protection asked again. PRINT and PRINTCLEAR print a word signed (`6c70:1d18`: "%d":
32768 is -32768, 65535 is -1).

The stats (`148f:1dfc`) are Dark Queen's own recompute (`cok_effects_ability`, with the
descriptor's `ability_routine`): strength from the base at +0x78 and the readied items' 18/xx
(power 3 and 5) with the strength effects 0x26, 0x71 and 0x0c merged as their helpers give
(a fighter, a class 1-4 at a level, gets the excess as exceptional strength, added to the
stored exceptional strength at each recompute); intelligence and wisdom stored at +0x7b and
+0x7d, 3 while the holder has 0x44; charisma from 0x0e; constitution's hit points by class
(`148f:1d0e`: classes 1 and 4 a level more, the top's level less one) and the effect 0x3e
(60 minutes, value 0xff, flag 1) at 20 and up, added again at each recompute as the original
does not check for one held. The removal (`148f:017d`) recomputes for 0x0e, 0x0c, 0x26 and 0x44
(0x71's leaves the stats as they are). The heal (`148f:25f7`) is `cok_effects_heal`: without
its flag a holder of 0xd7 is not healed. The temple's cures that call them (`7825:0045`,
`00b8`, `0193`, `0394`) run them too (part 51b, `queen_temple.c`). A removal of 0x3e runs its handler (`78e4:0df6`, part 38d's
mending): the node is added again for 60 minutes, so a constitution that drops below 20 leaves 0x3e held.

#### The art for EGA

The installer (`DQKAssets/INSTALL.EXE`) rewrites every `.TLB` library when the game is installed for EGA or the Tandy (`0899:1616`, the library walk `129e:0ba4`; each rule's address is at its code in `src/ega.c`, `cok_ega_convert`). The port keeps the user's VGA files and converts them in memory, a whole library at a time, as it loads them: a palette holds for the records after it. It converts for EGA on both displays. The EGA and the Tandy files hold the same picture, pixel for pixel, and only the packing differs, so one conversion serves both (`src/vga.c` reads the EGA and Tandy formats too). A library that is already EGA's or the Tandy's passes through unchanged.

The picture records, by the VGA format (the header keeps its height and position; byte 6 becomes the width in bytes of one plane's row, a pixel per bit, so pixels / 8):

| VGA | EGA | What |
| --- | --- | --- |
| 0x10 | 0x00 | raw: plane 0's whole picture, then planes 1, 2 and 3 |
| 0x11, 0x15 | 0x01 | a mask (1 transparent), then the raw planes; 0x15's 0xff is transparent (entry 0's colour lies under the mask), 0x11's mask byte's top bit is the mask |
| 0x12 | 0xd2 | PackBits, each row (its four planes) packed alone; 8 zero bytes after |
| 0x17 | 0x03 | masked runs: R (code bytes), D (data bytes of each plane), the codes, then the planes' data |
| 0x18 | 0x08 | a palette: its type becomes 0, the first, count and cycles kept, then the 48 bytes of RGB at 8 |
| 0x19 | 0x19 | composed pictures: untouched |

A format below 0x10 and from 0xb0 on is copied as it is. A format that is none of these is refused.

The port reads both packings (`cok_vga_decode`, `src/vga.c`) to the same image: a byte a pixel, colours 0-15. Byte 6 is the width in bytes of a row (`w`), the picture is `h` rows, and a plane is `w * h` bytes. Which byte is which pixel:

| Format | Pixel `(row j, column c)` |
| --- | --- |
| EGA raw 0x00 | bit `p` is bit `7 - c % 8` of byte `p * w * h + j * w + c / 8`, for planes `p` 0-3; 8 pixels a byte |
| EGA masked 0x01 | the mask is the first `w * h` bytes, read as the raw one (bit `7 - c % 8` of byte `j * w + c / 8`); mask 1 is transparent (pixel 0). The pixels are the raw ones after the mask |
| EGA packed 0xd2 | unpacked, a row is `4w` bytes: plane `p` at `j * 4w + p * w`, read as the raw one |
| EGA runs 0x03 | the codes of each row in turn (`0` ends it; `0x01`-`0x3f` skip `n` bytes, `0x40+n` takes `n` mask bytes after the code, `0x80+n` repeats one data byte of each plane `n` times, `0xc0+n` takes `n` data bytes of each plane); the data position goes on over the rows |
| Tandy raw 0xb0, masked 0xb1, packed 0xb2, runs 0xb3 | the same, two pixels a byte: the high nibble of byte `j * w + c / 2` is the left one (`c` even), the low one the right; a mask is 1 where its nibble's bit 0 is 1, and 0xb3's data under a mask 0 is unused |
| 0x19 (EGA), 0xb9 (Tandy) | composed, as 0x19 always was: the entries are drawn from the library. Byte 6 is the width in bytes at 4 pixels (0x19) or the width in pixels (0xb9) |
| 0x08, 0xb8 | a palette of 16 colours: 48 bytes of 8-bit RGB after the 8-byte header (the game's format & 0xf == 8, and the colours of type bit 0 clear are 16) |

0xd2 is EGA's packing, not the Tandy's, though its byte is above 0xb0. The EGA and Tandy files of a library hold the same pictures, so `tests/test_vga.c` and the decoder give each picture the same pixels for both. The shipped files give 1,827 pictures (7 composed, 1,179 of 0x01 and 197 of 0x03), none refused.

A colour becomes one of the 16 by a table of 256, with no dithering and no nearest colour. Each palette record with type bit 2 gives the EGA colour of its entries as nibbles, the high nibble first, from `first` on (`count` of them, or all 256 when type bit 0 is clear; type bit 1 puts 4 bytes of cycles per cycle before them). At each palette the table starts as 0..15 themselves, then the nibbles set the rest. The table is kept from palette to palette, from a nested library to its parent and from file to file. TOPVIEW.TLB's palette (type bit 2 clear) gives the 16 standard colours instead, and sets no nibbles: its pictures use 0..15 only, so the original's nearest-colour search for other colours is left out. Only CPIC.TLB's colour 0x56 (288 pixels) and CBODY.TLB's 0x92 (4 pixels) reach back to an earlier file. The port starts the table with 0x56 at 6: with that and the rest as above, a file converted alone gives what the original gives over all the files in name order.

Of the bytes the original leaves unset, the port writes 0: the pad byte that makes an odd record even, and the 8 bytes after a 0x12 record (the original counts that record's header twice; nothing reads them). Libraries the installer would not convert are refused (`COK_EGA_INVALID`; on them the original hangs or reads on into the next record): not `HLIB`, offsets outside the library or out of order, nesting deeper than 4, a picture with an odd r[6] or more than 320 pixels a row, data short of its pixels, a PackBits or run input that ends early, and R or D over 0xffff. The tests are in `tests/test_ega.c`.

### The character record's layout

A character stays a record of raw bytes (`cok_character.record`), as the
files and the original hold it: the ECL reads its fields by offset
(0x7c00-0x7fff) and the saved files must be byte-exact in each game's own
layout. Code reaches a field by name through the game's layout,
`rules->character` (a `cok_character_layout`, `src/field.h`), which gives
each field of the enum `cok_field` its offset, width (1, 2 or 4 bytes,
little-endian), element count and first index for an array (as the
original's code counts them, a Pascal array's lower bound: the thief
skills 1-8, the class levels 0-7, the coins 0-6, known spells by spell id
1-108, the attacks left and their dice by attack 1-2, the icon's colours
1-6), the stride between elements (the scores, base and current,
interleave), rows for a table (spells a day: 4 spell classes by levels
1-5), whether the original reads it as signed (a record of the original,
for a later game's conversions: the accessors read any byte either way),
and whether it is a far pointer (meaningless in a file; 0 in the port). Champions' table, with
what each field is and where the original reads it, is
`champions_character` in `src/rules.c`; the layout's `size` is the
record's, at most `COK_CHARACTER_MAX`, the buffer every game's fits in,
and `file_size` the bytes of its file (`.SAV`, `.WHO`), which
`cok_character_read` and `write` read and write.

Death Knights' (`death_knights_character` in `src/rules_death_knights.c`,
each field with its evidence: where the import `46b2:10d7` moves
Champions' field to, and the offsets the routines matching Champions'
have where Champions' have the field's) is the record of its files, 216
bytes (`file_size` 0xd8), and after it, in the same buffer, the spells'
block that the record points to (`SPELLS`, a far pointer at +0xc2) and a
file of its own holds (`.WIZ`, `MON1WIZ`): `spells_offset` 0xd8 and
`spells_size` 0xdc, `size` 0x1b4, `COK_CHARACTER_MAX` (Champions' record
409 bytes). The block holds the memorized spells (74), the known ones (by
id 1-0x72) and the spells a day (4 spell classes, levels 1-8 in rows of
8), so that the accessors reach them as any field
(`cok_field_in_spells` says a field is the block's). A fighter or thief
has no block (the original's pointer nil): the port marks one held with
the pointer's first byte 1 (`cok_field_set_spells`,
`cok_field_has_spells`; 0 in files, the block's bytes 0 without one),
which the loaders set, the writer reads, the levels' recompute and the
ECL's fields test as the original tests the pointer (`69a8:0000`,
`3c1e:073a`). The original's arithmetic past a field (`size` bounds it)
reaches the block, where the original's reaches the heap after its
record. Death Knights has no fighter level, level a human changed class
at, levels shared out, NPC's shares or former levels (width 0); its own
fields are the levels, experience and maximum hit points before a drain
(`UNDRAINED_LEVEL` at +0x4d, `_EXPERIENCE` +0x66, `_MAX_HIT_POINTS` +0x6a:
`504d:14c7` keeps them, Restoration's `3999:045f` compares them), which
Champions has not. No two of its fields share a byte, and one byte, the
import's 0 at +0xc6, is none's. Dark Queen's (`dark_queen_character`:
see Dark Queen's characters above) is 0x19e bytes, its file's too, its
name a C string (`c_name`) and its known spells bits
(`KNOWN_SPELL_BITS`, a field of its own); no two of its fields share a
byte, and the bytes none holds are its ints' high bytes and those no
routine was found to read.

The accessors are `static inline` over the table, each check folding to
a compare or two (a combat round calls them often: the stat routines
alone, recomputing a character a million times, take a quarter longer
than with literal offsets, a tenth of a microsecond a character; the runs
of `tests/test_eclplay.py` take no measurably longer). Each takes the
layout (named `L` by convention: `const cok_character_layout *L =
cok_game_rules(game)->character;` once at a routine's top), the record,
the field and, for an array, the index (any integer type, as a subscript;
`_at`), or for a table the row and index (`_at2`). They are typed as the
expressions they replace were, which `-Wconversion` needs:

| Was | Is |
| --- | --- |
| `c[0x197]` | `cok_field_u8(L, c, COK_FIELD_HIT_POINTS)` |
| `(int8_t)c[0xf9 + class]`, `(int8_t)c[0x18d]` | `cok_field_s8_at(L, c, COK_FIELD_CLASS_LEVEL, class)`, `cok_field_s8(L, c, COK_FIELD_AC)`: every `(int8_t)` read is `s8`, whatever the field |
| `c[0x100] > c[0xce]` | `cok_field_u8_at(L, c, COK_FIELD_CLASS_LEVEL, 7) > ...`: every plain read is `u8`, whatever the field |
| `u16(c + 0x17d)`, `c[0x17d] \| c[0x17e] << 8` | `cok_field_u16(L, c, COK_FIELD_WEIGHT)` |
| `word(c + 0xeb + 2 * i)` | `cok_field_u16_at(L, c, COK_FIELD_COINS, i)` |
| the four bytes of +0x116 | `cok_field_u32(L, c, COK_FIELD_EXPERIENCE)` |
| `c[0x11b + k * 5 + level]` | `cok_field_u8_at2(L, c, COK_FIELD_SPELLS_A_DAY, k, level)` |
| `c[x] = v`, `put16`, ... | `cok_field_set8`, `set16`, `set32` (and `_at`, `set8_at2`) |
| `c[x] = (uint8_t)(c[x] + d)`, `++c[x]` | `cok_field_add8(L, c, f, d)` (and `_at`, `_at2`) |
| `&c[0xd0 + type]`, `c + 1`, `memset(c + 0x11c, 0, 0x14)` | `c + cok_field_offset_at(L, f, i)`, `cok_field_offset(L, f)`, `cok_field_size(L, f)` |
| `i <= 0x39` over the memorized spells | `i < cok_field_count(L, COK_FIELD_MEMORIZED)` |
| `for (i = 1; i <= 6; ++i)` over the coins but silver | from `cok_field_first(L, COK_FIELD_COINS)` (at least 1) to below first + `cok_field_count` |

Each asserts that the game has the field (a game without one gives it
width 0: `cok_field_present`), that the index is one of its elements, that
the access is as wide as the field, and that a single value's form is not
given an array. The assertions are compiled into the builds that play
(no `-DNDEBUG`): one that fails stops `krynn` and `eclplay`. Where the
original computes an offset it does not bound (`cok_magic_slots`' class
and level past the table, reaching other fields or the far pointers),
`cok_field_offset_unchecked` does its arithmetic from the layout and
`cok_field_pointer_at` says whether a byte is a far pointer's; the record
is then indexed with the result, checked against the layout's `size`.

Every routine reads every character field through the layout: no file
but `src/rules.c` names a character offset (the item records, 63 bytes, the
effects, 9, and the combat record are not the character record and keep
their offsets). They were converted in four parts: `party.c`, `items.c`,
`magic.c` and `sheet.c`; combat's in `attack.c`, `round.c`, `ai.c`,
`cast.c`, `effect.c`, `combat.c`, `arena.c` and `cloud.c`; those of
creation, Modify, training, the camp, the shops and temple, the treasure,
the icon editor, the combat commands and the roster in `create.c`,
`modify.c`, `train.c`, `camp.c`, `shop.c`, `treasure.c`, `icon.c`,
`command.c` and `roster.c`; and the ECL's, the adventure's, the monsters'
and `eclplay`'s in `ecl.c`, `adventure.c`, `monster.c` and `eclplay.c`,
with the debug mode's names in `debug.c`. The ECL's VM has the rules
(`cok_ecl_init(vm, rules, hooks)`, asserting them, as its first character
field read does again for a VM made otherwise), and its table of the
fields at `0x7c00`-`0x7fff` gives each one's field and element where it gave
an offset (see [ECL scripts](scripts.md#ecl-scripts)).
Those that took only a record take the rules after it
(`cok_character_stats(character, rules, types, ...)`,
`cok_character_former_class(record, rules)`, `cok_character_damage`, `heal`,
`allowance`, `strength_bonus`, `dexterity_missile`, the cleric spells,
saving throws and thief skills, `cok_party_add(party, rules, character)`,
`cok_party_draw`, `cok_magic_sort`, `cok_magic_slots`;
`cok_combat_damage(combat, c, rules, ...)`, `cok_combat_opposite(c, rules)`,
`cok_combat_auto`, `cok_combat_place(combat, mode, character, rules, ...)`,
and after the party `cok_combat_count_sides` and `cok_combat_enemy_health`;
`cok_create_icon(record, rules)`, `cok_create_knight_items`,
`cok_modify_least` and `cok_modify_most(c, rules, selected, ...)`,
`cok_train_row`, `cok_train_constitution` and `cok_train_hit_die`,
`cok_camp_preparation(character, rules)` and `cok_camp_forget`,
`cok_shop_money` and `cok_pool_pay(c, rules, steel)`;
`cok_monster_movement(party, rules, ...)` and
`cok_debug_name(record, rules, out)`); callers pass
`cok_game_rules(game)` (a spell's handler `cok_game_rules(cx->game)`), the
effects engine its own `fx->rules` (`cok_effects_init` takes them),
`cok_combat_records` the rules it is given, and tests
`&cok_rules_champions`. Four indices stay the original's unbounded
arithmetic, through `cok_field_offset_unchecked` and each site's own bound
as before: a helpless target's blow at attack slot 0 (`ATTACKS_LEFT`'s
offset for slot 0 is `AC_BEHIND`'s), checked against the record's size; a
saving throw's signed type (`SAVING_THROW` from `+0xd0`), likewise;
`cok_combat_damage_roll`'s slot, which its guard bounds at 2 only, so that
slot 0 reads `DICE`, `DICE_SIDES` and `DAMAGE_BONUS` one byte early
(`+0x190`, `+0x192`, `+0x194`), as the original's `+0x190 + slot` does; and
the spell scribing makes known (`KNOWN_SPELL` from `+0x62`), a scroll's byte
& 0x7f, which for 109-127 writes `+0xcf`-`+0xe1` past the known spells, as
the original does, the record's 409 bytes bound enough. Modify's name editor
reaches the name as the string it is (`cok_field_offset` of `NAME`), indexed
by the cursor and the length byte as before, which a file may make more than
15; the roster's list takes a `.WHO` of the layout's `file_size` and tests
the jewelry's low byte (`COINS` 6's offset, `+0xf7`). The indices the ECL
gives (the thief skills at `0x7ca5`-`0x7cac`, read and in `CHECKPARTY`, and
the spells memorized written at `0x7c20`-`0x7c59`) go through the checked
accessors: each address range is the field's elements exactly, 1-8 and
0-0x39, so the range's own test bounds them. A monster record is the
layout's `size` long, and its far pointers are cleared by field.

To add a field: name it for what it is in `cok_field` (`src/field.h`),
with a comment; give Champions' place in `champions_character`
(`src/rules.c`) with the macro of its shape (`BYTE`, `SBYTE`, `WORD`,
`DWORD`, `BYTES(offset, count, first)`, `SBYTES`, `WORDS`, `INTERLEAVED`,
`POINTER`, `POINTERS`) and a comment saying what it is and where the
original reads it, and Death Knights' in `death_knights_character`
(`src/rules_death_knights.c`; width 0, left out, where it has none, and a
field only it has left out of Champions'), and Dark Queen's in
`dark_queen_character` (`src/rules_dark_queen.c`); and add it to
`expected`, `dkk_expected` and `dqk_expected` in `tests/test_layout.c`, which check every field's place
and that no two share a byte (a field that does, as known spell 108 and
the highest fighter level do in Champions', is listed there as
documented); `tests/test_death_knights.c` checks that a field the import
moves lies where the move puts it.

To convert a file: take each raw character offset (`c[0x...]`,
`record[0x...]`, `c + 0x...`, a `u16`/`word` of one, a loop bound that is
an array's count or first index), find or add its field, and replace the
expression by the accessor of the same type: a plain byte read by `u8`,
an `(int8_t)` one by `s8`; a routine that has a game declares `L` at its
top, one that only has a record gains the rules after it and its callers
pass theirs. An index may go through a checked accessor only when it is a
constant, a loop bounded by the field's elements, a choice already checked
against them, or the game's own tables; one that comes from data (a
byte of an item, a monster, a file or the ECL: camp.c's scroll spell,
`item byte & 0x7f`, up to 127 where known spells end at 108; attack.c's
attack slot 0, which reaches AC_BEHIND by the original's `+0x18e + slot`)
goes through `cok_field_offset_unchecked` and the site's existing bound
(the record's size, as there), never through a checked accessor that
would stop where the code before went on.
Count the offsets before and after (none left but those an unbounded
original index needs, as above); then the golden outputs and the DOSBox-X
checks' replay show nothing changed.

### The data segment's tables

The tables the port copied from the original's initialized data (its data
segment, `DS`) are the descriptor's: `rules->data`, a `cok_data_segment`
(`src/data.h`). Champions' bytes are in `src/data_champions.c`, which only
the descriptor (`src/rules.c`, `champions_data`) includes; shared code and
the tests read them through the descriptor, never by name, so that
Death Knights' tables, moved and reshaped, go beside them without touching
it. The descriptor holds two things:

- `tables`, every table the port holds, as a `cok_ds_table`: its DS
  offset, its length, the stride between its bytes (1, or 16 for a column
  of the spell table) and the bytes. Those with a stride of 1 come first,
  in order of their offsets (the lookup's search relies on it), then the
  columns. A table's copy may run on into the next one's (the steps into
  the terrain, the terrain into the footprints, the cone's sides into the
  battle's effects); where two hold the same byte they must agree.
- `table[COK_DATA_...]`, a `cok_data_table` for each table the code reads,
  named for what it is (`COK_DATA_SPELLS`, `COK_DATA_THAC0`,
  `COK_DATA_SAVING_THROWS`, ...): `base`, the DS offset the original's
  arithmetic adds each index times its stride to, as its code has it (the
  thief skills' `DS:3908` for a table that starts at `DS:3911`, its level
  and skill counted from 1); one to three indices, outermost first, each
  with its first, its count and its stride (the innermost's the element's
  width); and `from` and `size`, the table's own bytes, by default its
  elements', given where the port held more than the elements (the ways
  of moving, turning undead, the cone's sides: what a read the code
  bounds by its copy may reach). Width 0: the game has no such table.

A lookup takes the segment (`const cok_data_segment *D =
cok_game_rules(game)->data;`, or `rules->data`) and the table's name, and
asserts that the game has the table and that it is given the table's
number of indices:

| Was | Is |
| --- | --- |
| `cok_ds_byte((uint16_t)(0x31b3u + 16u * spell + column), &b)` | `cok_data_byte(D, (uint16_t)cok_data_offset2(D, COK_DATA_SPELLS, spell, column), &b)` |
| `ds_byte(l, 0x4056 + class * 60 + level * 5 + type, ...)` (party.c) | `ds_byte(l, cok_data_offset3(l->D, COK_DATA_SAVING_THROWS, class, level, type), ...)` |
| `ds((uint16_t)(0x3903 + i))` (train.c, modify.c) | `ds(D, (uint16_t)cok_data_offset(D, COK_DATA_TOP_LEVELS, i))` |
| `cok_ds_string((uint16_t)(0x1330 + 13 * status), s)` | `cok_data_string(D, (uint16_t)cok_data_offset(D, COK_DATA_STATUS_NAMES, status), s)` |
| `at = 13 * kind + level`, bounded by the copy, then `turning[...]` | `at = cok_data_offset2(D, COK_DATA_TURNING, kind, level)`, `cok_data_holds(D, COK_DATA_TURNING, at)`, `cok_data_held(D, at)` |
| `formations[f][row][0]`, `quadrant_dir[q]` | `cok_data_s8_at3(D, COK_DATA_FORMATIONS, f, row, 0)`, `cok_data_u8_at(D, COK_DATA_QUADRANT_DIRECTIONS, q)` |
| `template_word(t)`: `word(template_table + 2 * t)` | `cok_data_u16_at(D, COK_DATA_TREASURE_TEMPLATES, t)` |
| `k < sizeof helpless`, `size >= COK_COMBAT_SIZES` | `k < cok_data_count(D, COK_DATA_HELPLESS, 0)`, `size >= cok_data_count(D, COK_DATA_FOOTPRINTS, 0)` |
| `cok_combat_terrain[v].cost` | `cok_combat_terrain(rules, v).cost` |

`cok_data_offset` (and `2`, `3`) is the original's arithmetic, unbounded,
as a `long`: the site converts and bounds it as it did before (a
`uint16_t`, as the original's 16-bit arithmetic wraps; or a check that it
lies in 0-0xffff, failing past the initialized data, as party.c's
`ds_byte`). `cok_data_byte` then reads the byte at that DS offset from
whichever of the game's tables holds it, so that an index past one table
reads the next as the original does (a level 13 cleric's THAC0 is the
next class's level 0; a spell id up to 0xff reads on past the spell
table), and returns false past the data the port holds; `cok_data_holds`
says whether an offset is one of a table's own bytes, for the reads the
port bounded by its copy of a table (the ways of moving, turning undead,
the names); `cok_data_held` reads a byte that must be held (asserted).
`cok_data_u8_at`, `s8`, `u16` (and `_at2`, `_at3`) are for the reads the
code kept within a table, as a C array's bound did: each index asserted to
be one of the table's, the width the element's. An index from data (a
spell id, a record's byte, the ECL's) goes through `cok_data_offset` and
the site's existing bound, never a checked accessor, as with the character
record's fields. `cok_data_string` reads a name, a Pascal string within
the name strings (`COK_DATA_NAMES`, `DS:0f5a`-`1dd3`), false where it would
start or end outside them or hold a NUL; `cok_data_first` and
`cok_data_count` give an index's range for a loop or a bound.

Routines that read a table and had neither a game nor the rules take the
rules: `cok_spell_class`, `level`, `effect(rules, id)`,
`cok_treasure_item(rules, seed, ...)`, `cok_train_experience(rules, row,
...)`; after the record `cok_train_constitution`, `cok_modify_least`,
`cok_modify_most`, `cok_camp_preparation`, `cok_combat_helpless(c,
rules)`; after the combat (whose map the footprints and the terrain lay
out) `cok_combat_occupy`, `probe`, `visible`, `sight`, `list`, `distance`,
`dungeon`, `wilderness`; `cok_combat_line_step(line, rules)` (the line's
directions); first `cok_combat_footprint(rules, ...)`; and
`cok_cast_step_byte(D, at)` the segment. `cok_combat_terrain` is a
function of the rules and a terrain value, which must be one the table
holds; the bounds that were `COK_COMBAT_TERRAINS` and `COK_COMBAT_SIZES`
are the tables' counts.

The steps by direction (`DS:1ed6`, `DS:1edf`), the compass, the same in
every game, are the code's own constants, `cok_step_x` and `cok_step_y`
(`src/step.h`), which test_data checks against `COK_DATA_STEP_X` and
`STEP_Y`. The descriptor lists those bytes (`DS:1ed6`-`1ee7`) only for the
reads that run on past direction 8 into the terrain table (a cone's, a
cloud's, the overland map's), which go through `cok_cast_step_byte`. A
footprint's cells are counted by the table (`COK_DATA_FOOTPRINTS`' second
index); the arrays that hold one footprint's cells are
`COK_COMBAT_FOOTPRINT_CELLS` long, which test_data checks the game's
count against (4 in both games). Not in the descriptor: the tables that
cite the data segment but the port never held as its copy of it: the
screen's frames
and colours, CGA's and the mouse's tables, the keypad's and the view's
keys, the 3D view's places and tile sets, the start menu's items, the
treasure's coin names and rates, the icon sizes' letters, the sound's
effects. A later part moves those a game changes. The spells' names and
the spell lists' headings are the `spells` section's (see The spells and
effects); the temple's diseases (`DS:01c6`) are a table here,
`COK_DATA_DISEASES`.

To add a table: its bytes in `src/data_champions.c` as the original
holds them, with a comment citing its DS range and what it is, declared in
`src/data_champions.h`; listed in `champions_tables` (`src/rules.c`) in
order of its offset; and, if the code reads it, named in `cok_data`
(`src/data.h`) with a comment, and placed in `champions_data` with the
macro of its shape (`LIST(base, width, first, count)`, `TABLE` for two
indices, `TABLE3` for three, `TABLE_IN` with its own bytes given) and a
comment citing the routines that read it. `tests/test_data.c` checks every
listed byte against `build/START_FULL.EXE` (`make test` builds it with
`make merged`), that overlapping tables agree, that every named table's
elements lie in its own bytes and are held; add the expression the code
had to `test_arithmetic`, over the whole range of its indices, the ones
past the table too. To add a lookup: replace the DS arithmetic by
`cok_data_offset` of the table's name (or a checked accessor for an index
the code keeps in range), keeping the site's own conversion and bound and
its messages, which print the DS offset as before.

A game's shapes differ (Death Knights' levels go to 18: THAC0 rows of 19,
saving throws 90 bytes a class, spells a day and experience rows of 204
with a spell level's 8 bytes apart, three spell lists of 8 levels,
turning undead's rows of 11, every base moved); its descriptor gives its
own bases, strides, counts and bytes, and the code that reads through the
names follows. A game's name strings may lie in more than one run: Death
Knights' item words lie apart from its other names, and
`cok_data_string` reads a name within either (`COK_DATA_NAMES`, or
`COK_DATA_ITEM_WORDS` where they are not within it).

### The spells and effects

What is keyed by spell id and effect id is the `spells` and `effects`
sections' (`src/rules.h`), so that a game brings its own spells and its
own handler of each id. Shared code never compares an id with a number:

- Ids the code names are named (`src/spells.h`: `cok_named_spell`,
  `cok_named_effect`, each with Champions' id and the routine it is
  from), and a game's `spells.ids` and `effects.ids` give each its id, 0
  for one it has not. `cok_spell_id(rules, COK_SPELL_KNOCK)` and
  `cok_effect_id(rules, COK_EFFECT_INVISIBLE)` (in the game's code
  `cok_game_spell(game, ...)`, `cok_game_effect(game, ...)`; in `cast.c`
  and `effect.c` the macros `SPELL(KNOCK)` and `EFFECT(INVISIBLE)`) assert
  that the game has it, as a field or a table a game has not; a test of
  an id goes through `cok_spell_is` and `cok_effect_is` (`IS_SPELL`,
  `IS_EFFECT`), false for a name the game has not, so that a handler
  shared by several ids (the poisons' `h_poison`, the breaths' dispatch)
  does not stop at a sibling the game lacks. The ids the messages cite
  stay Champions', with the handlers' addresses. A test that a character
  has a named effect goes through `cok_character_find_named` (`party.h`),
  NULL for a name the game has not. A value of a record's or an item's
  byte that both games test alike is not an id: it stays a constant, or a
  descriptor value where it is the game's (`spells.weapon_unscored`,
  0x53, the weapon score's test of an item's +0x3d, `3afb:14ca`).
- Each id's handler is a table entry: `spells.cast[id]` (`cok_rules_cast`)
  and `effects.handlers[id]` (`cok_rules_effect`) hold the port's handler,
  a `cok_cast_handler` or `cok_effect_handler` (one each of `cast.c`'s and
  `effect.c`'s handlers, by its function's name: `COK_CAST_PROTECTED` is
  `protected`, `COK_FX_HELD` is `h_held`), and the original routine's
  offset; `cast.c` and `effect.c` hold a function by kind and dispatch
  through the game's table, as the original through `DS:6e3a` and
  `DS:6b94`. An entry with `unported` set (the game's routine, "dkk
  5dc5:1daa") stops the run where the port would run it: casting stops
  with `COK_ECL_UNPORTED`, an effect's handler fails.
- What else differs by id is data: the durations not taken from the
  spell table, each a rule (`cok_duration_rule`) and its minutes; byte
  7's values (caster, one picked, the party); the ids each event runs,
  the ids the party shares, those magic resistance leaves pending;
  Display's ids and texts; the spell lists' sizes, the granted powers'
  ids, an item power's spell; the counts that bound the tables.
- A handler that both games share but for a constant takes it from its
  entry (`cok_rules_cast`'s `value`, `count`, `sides`, `type`: Death
  Knights' Enlarge, Lightning Bolt, and Flame Strike and Ice Storm by
  `COK_CAST_DICE`; its band B spells, see [Death Knights' casting](camp.md#death-knights-casting)), and
  its words where they are not Champions' from the entry's `text` (Death
  Knights' "is fire-resistant"; `COK_CAST_SAYING` and `COK_CAST_MISSILES`
  say only that); where the cast's own rules differ (its words, its
  targets, the damage's message, magic resistance, the cone's range,
  Dispel Magic's clouds), the casting section holds them (see [Death
  Knights' casting](camp.md#death-knights-casting)). Loops over spell levels and list entries are bounded
  by the tables' shapes (`COK_DATA_SPELL_LISTS`: Champions' 4 levels,
  Death Knights' 8), and each game's list sizes are at most
  `COK_SPELL_LIST_MOST`, `magic.c`'s arrays.

To add a spell or effect handler: its function in `cast.c` or `effect.c`,
its kind in `src/spells.h` and the function in the file's table by kind,
and the ids that run it in each game's table. To name an id: add it to
the enum with Champions' id and routine in a comment, give it in each
game's `ids` (0 where the game has not it), and read it through the
lookups. `tests/test_magic_rules.c` checks each game's names and headings
byte for byte, its handler tables against the stores of the routines
that fill them at startup (through the thunks), its event lists against
the dispatch's calls, the shared ids against the set the dispatch tests,
byte 7's values against the target routine's compares, the weapon
score's item byte, the learning list's levels and the moons against
their routines, in both executables; that ids of
one routine have one handler; and that every handler kind is one of
Champions'.

Death Knights' tables were made from its executable and Champions': its
handler tables (`DS:c150` by `5dc5:5622`, `DS:be7e` by `5dc5:5622` and
`504d:2948`) and each handler's code compared with Champions' instruction
by instruction (string arguments by their text, calls through the
routines they map to, thunks followed), an id taking Champions' handler
where the routine is the same but for data segment addresses and the
record's offsets (by the import's block moves, `46b2:10d7`), else
unported. Its named ids are Champions' where its handler of the id is
Champions' routine, or where a shared handler uses the id unchanged;
others are 0.
