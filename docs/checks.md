# Checks against the original

Part of the [developer notes](../DEVELOPERS.md).

These follow the disassembly. Each that can run unattended was then run in
the original under DOSBox-X (see [DOSBox-X harness](dosbox.md#dosbox-x-harness)) by a script in
`tools/dosbox/checks/`, which compares its screens (each with the port's
at the same key read), files and memory values with the port's for the
same keys and seed, or, where the port stops or does not model what the
original does, asserts what the original was seen to do; `make
dosbox-checks` runs them all.
The checks keep the numbers they had in this list (#1-#131, in its order),
which the scripts cite.

Checked in DOSBox-X, the original as the port unless said (where the
original's behaviour is recorded, its section says what it does):

- #1 Startup's text screens, in `machine=tandy` and `svga_s3`: at each of
  46 key reads the 80×25 text, its attributes (all 0x07) and the cursor,
  the note to Tandy users, Backspace back over a wrapped row's start,
  Ctrl-Break and Ctrl-C doing nothing, and `KRYNN.CFG` byte for byte; the
  setup closed at the path leaves an empty `KRYNN.CFG`, which the next
  start reads as CGA with no sound: `a_setup.py`.
- #3 The title's music with `KRYNN.CFG`'s `T` and `P`: the pitches, the
  tempo (within DOSBox-X's WAV error); LF line ends silent; the overland
  steps, and the 3D steps and turns, all matched by length (given a pause
  after the last key, without which `eclplay`'s run ends before the last
  turn's sound does); in a battle the drop's sound, the baaz turns' steps
  two or more commands within 100 ms in `eclplay`'s clock, which has no
  drawing time, sounding as one there where the original's spread (the
  rest below): `f_sound.py`.
- #4 The step before a record read is cut there, as in the port: silent in
  one run, 10 ms in another (a timer interrupt between the command and the
  read), never more than one interrupt's (how long the read keeps it:
  below): `f_sound.py`.
- #5 Ctrl-S after the demonstration leaves the sound off for good; Alt-R
  toggles it as Ctrl-S does, tried in the start menu (in combat: below):
  `a_ctrl_s.py`.
- #6 Stinking Cloud with a wall among its cells and over half another
  cloud: the tiles, who coughs and chokes, both clearings and no redraw,
  over four rounds (the rest below): `d_cloud.py`.
- #7 Dispel Magic at a cloud: in combat the original goes on, nothing
  written (see [Clouds, pools and breath](combat-spells.md#clouds-pools-and-breath) for what its walk read); in camp
  nothing happens, as in the port: `e_cloud_dispel.py`.
- #8 Slow Poison's 63 hours rested: the character "dies from poison", the
  game goes on, its free list corrupted (see [Spell effects](party.md#spell-effects)); Cause Disease
  and a constitution of 20 as in the port, the chains stopping in a camp's
  rest: `b_slow_poison_63h.py`, `slow_poison.py`, `b_timers.py`.
- #9 Sir Lebaum's d20 over ten rounds: his Dispel Magic took SIRRION's
  0x6f, as in the port: `d_lebaum.py`.
- #11 A bolt between two walls bounces for ever in the original, the game
  hung (on a combat map rewritten in memory; see [Spells in combat](combat-spells.md#spells-in-combat)):
  `e_bolt_bounce.py`.
- #12 The aurak's breath at one beside it that saves: 10 points, and its
  turn goes on to an attack: `d_aurak.py`.
- #13 The debug mode: the trace after each opcode, the status line's `*`,
  `DEBUG.TXT` (128 bytes held, CR LF, the rest written at Ctrl-D's close,
  identical files), Ctrl-2 quitting, Items' View and a shop's menu without
  `Exit`; in the caravan's battle the setup's trace of each combatant and
  the combat menu's `Done*`, 122 screens (the end of a game: below):
  `a_debug.py`, `a_debug_battle.py`.
- #14 `DEBUG.TXT` where it cannot be made: nothing is skipped and no
  runtime error comes, as in the port (see [Debug mode](scripts.md#debug-mode)):
  `e_debug_readonly.py`.
- #15 Aim, Manual, Escape, Down and Center in a first battle; with an
  earlier battle's record left in the entry the original centres on entry
  0's cell (see [The player's commands](combat-turns.md#the-players-commands)): `e_manual.py`.
- #16 Done's F8 ends the turn, Home guards, Del slows past 9: `d_done.py`.
- #17 Escape in Move after an attack of opportunity: back, the wounds
  kept: `d_move.py`.
- #18 `Target` after Manual's Exit: the original asks `Attack Ally:` (see
  [The player's commands](combat-turns.md#the-players-commands)): `e_manual.py`.
- #20 (part) The mouse with DOSBox-X's own driver: the arrow's look in
  Tandy and EGA mode, hidden through the title's waits and running text,
  clicks landing on the cell under its tip, a click in column 0 of the
  title's menu with `DS:6e2f`, `6e30`, `6e16` unset, both buttons at the
  title's menu; in CGA mode DOSBox-X's driver draws the arrow a bit a
  pixel, as these notes say, so its box is not compared there; after a
  camp the part of the overland mark under the arrow vanishes in the
  original, as recorded under The mouse and the joystick, where the port
  does not reproduce it (the rest below): `f_mouse.py`.
- #22 A cleric's long spell moves it down the order, the d2s as the
  port's: `d_cast.py`.
- #24 Space during the computer's turns: the turn given up, the next party
  member's the player's: `d_space.py`.
- #25 Alt-Q runs the first turn's 0x0f twice; event 7's effects end the
  turn before its menu, so that half cannot arise: `d_altq.py`. Until
  2026-12-27 about one run in four differed at the menu: a burst of keyboard
  polls as the battle begins was taken for the menu, and the check read the
  battle between SIR STRONGSWORD's hit and KAL's (`docs/dosbox.md`, `KeyPressed`).
- #26 The frame's tile set: border and moons the port's in Tandy, EGA and
  CGA mode: `load_game_screen.py`.
- #27 No light magenta and no holes in Throtl's 3D view, and its far walls
  the original's since the wall sets' fix (see Wall tiles and sky pictures
  below): `c_throtl.py`.
- #28 `Loading...Please Wait` shows where the port draws it, count for
  count in 33 phases, animation on and off, row 24 after a picture as the
  port leaves it: `f_loading.py`.
- #29 Game A's party list and status line (`7,13 N 00:00`) beside the
  outpost's view, and Solace's first page, row 24 included since the full
  stop's fix (see Load saved game A below): `c_outpost.py`,
  `load_game_screen.py`.
- #30 The pit in Throtl: three hits on one page (the view's walls: #27):
  `c_pit.py`.
- #31 Game A loaded and saved again: KAL and SIRRION know spell 8, every
  file the port's: `save_again.py`.
- #32 A human thief's skills with the 7: `b_thief_skills.py`.
- #33 Game B rested a day: its `.SFX` files unchanged:
  `b_rest_day_effects.py`.
- #34 A long timed effect loses twenty in the ten minutes where a short
  one ends: `b_effect_order.py`.
- #35 0x5e's bonus to saving throws: a kender of constitution 18 saves
  where a build without it fails (a dwarf saved by it alone was not met):
  `c_pit.py`.
- #36 Throtl's camp screen and its rest menu: `b_camp_screen.py`.
- #37 Enter right after `Encamp` opens `Save`, not `Alter`, in both (see
  [Camp](camp.md#camp)): `b_camp_screen.py`.
- #38 Games saved in Throtl's camp, the outpost inn's camp and `SAVE/`'s A
  resume as in the original, and saved again hold the same last mode,
  since the fix of the first block's vectors and last mode (see Save in
  camp below): `b_resume.py`.
- #39 `Fix`'s time with the stack's 14: `b_fix_time.py`.
- #40 A day's rest heals once only counting one camp's ticks (`DS:7136`):
  `b_heal_day.py`.
- #41 Scribing marks the other item and keeps the scroll: `b_scribe.py`.
- #42 `Pics`' down arrow turns the pictures off (and F7 the animation):
  `b_pics.py`.
- #43 The grimoire highlights its last row shown: `b_grimoire.py`.
- #44 `Display` shows 0x13 as `Find Traps`: `b_display_effects.py`.
- #45 A knight above level 6 with no cleric level marks a granted power
  again and again in the original too: `b_granted.py`.
- #46 Strength on a knight alone of strength 3: 18/30 from the commands'
  `Cast`, 18/100 from camp's `Magic`, in both (see [Casting](camp.md#casting)):
  `e_strength.py`.
- #47 Trade's byte in six camp cases (Magic and Alter first among them)
  and from the start menu's `View`; from the commands' `View` the
  original asks again or leaves by the run, the port leaves, not
  compared (see [View](camp.md#view)): `e_trade.py`.
- #48 After an item with `+0x3d` 0x80, a cast neither says "casts" nor
  forgets the spell: `b_item_spell0.py`.
- #49 Haste ages each member a year, once: `b_haste.py`.
- #50 A character's sheet, `Fighter/Red Mage` and `18(00)`: `b_sheet.py`.
- #51 The conjured Spiritual Hammer vanishes when unreadied; the item's
  permanent 0x17 stays, in both: `b_hammer.py`.
- #52 Backspace in an amount leaves the last digit shown: `b_amount.py`.
- #53 Throtl from the south: the guards' close-up at once: `c_throtl.py`.
- #54 A wandering monster's sprite at 2 and 1 over the view, and the
  close-up: `c_wander.py`, `c_temple33.py`.
- #55 The cleric round the corner: `Wait`, the menus' selection, `Sly`:
  `c_temple33.py`.
- #56 `ROB 0 10 0` leaves 476 of 530: `c_rob.py`.
- #57 The minotaurs of ECL3 block 80: fleeing fails (three seeds):
  `d_minotaurs.py`.
- #58-62 ECL1 block 32's chest: 1391 experience points, the results and
  treasure menu, `Take`'s jewelry first, `Share`'s gems, the pool's
  question, `Detect`: `c_chest.py`.
- #63 Fleeing: `The party has fled.` and 0 experience (every enemy gone
  first; a flight past living ones not tried): `d_flee.py`.
- #64 ECL3 block 98's hoard shared: what is left stays, `Share` still
  offered: `c_ecl3.py`.
- #65 A generated potion (type 0x30) can be used, as in the port (see
  [Treasure and the end of combat](treasure-shops.md#treasure-and-the-end-of-combat)): `c_ecl3.py`.
- #66 The outpost's armoury: its first screen, `Buy`'s list, the purchase
  (the `buys` line on row 24 comes between key reads and was not caught):
  `c_outpost.py`.
- #67 ECL2 block 50's weapon smith charges 15: `c_block50.py`.
- #68 Appraise's `Keep` with no items loses the gem; Escape sells it:
  `c_outpost.py`.
- #69 Leaving a temple with money in the pool: `c_outpost.py`.
- #70 `Heal`'s list after a cure bought: all ten cures again, the row
  picked highlighted, since the fix of Heal's frame (see In a temple's
  `Heal` below); the first time, the first cure highlighted:
  `c_outpost.py`.
- #71 Raise Dead loses the whole difference (constitution 15):
  `c_outpost.py`.
- #72 `10 Arrows +1` halved and sold: 6 for the two, 60 for one:
  `c_block50.py`.
- #73 A shop's `View` first, `Trade`, Escape: entered from the outpost's
  menu the original asks for a partner again (10 runs); after a `View`
  it leaves; in the outpost's temple it leaves at once; as the port (see
  [Shops and the temple](treasure-shops.md#shops-and-the-temple)): `e_trade.py`.
- #74 Throtl's gate's battlefield, every combatant's cell and facing:
  `d_gate.py`.
- #75 The second of four unconscious: its body right of the first, at the
  gate and on open ground: `d_ranks.py`.
- #76 The huge patrol, the party a step south-east from 30, 2 onto KERNEN
  at 31, 3: 5 bozaks and 9 sivaks find no place in both and each receives
  5033 (the bullet's 7, 9 and 4937 were `eclplay`'s with no 3D map at 0,
  0; from 30, 3 all 27 find a place, 7698 each): `d_patrol.py`.
- #77 Neraka's room at 12, 8: tables and chairs only in the rooms' blocks
  (the other rooms not fought in): `d_neraka.py`.
- #78 ECL3 block 97's red dragon: levels 1-3 "terrified" (no higher level
  in the party): `d_dragonfear.py`.
- #79 The outpost's patrol's surprise: the first round's order, all 33
  entries (no one of dexterity under 16 in the party): `d_patrol.py`.
- #80 Dying: the count (combat record `+0x0e`) and status in the
  original's memory at each round's end, status 6 at 10 with the hit
  points unchanged, as in the port, whose log says "Your Teammate is
  Dying" to the ninth round (the text itself, overwritten by the Continue
  prompt, was not caught on the original's screen); Bandage: `d_dying.py`.
- #81 "Continue Battle:" at each round's end of a won battle: `d_helm.py`.
- #82 `START x Helm` and Alt-X: "The Gods intervene!": `d_helm.py`.
- #83 The gate's combat screen as the battle begins: `d_gate.py`.
- #84 Game A's combat icons: `d_gate.py`.
- #88 Attacking a hobgoblin: the panel's rows, text and colours:
  `d_gate.py`.
- #89 Arrows counted down by the shots (a short bow: no long bow in the
  saved games; the rest below): `d_arrows.py`.
- #90 A bozak explodes beside two characters, 1-6 each; that route ends
  with the party destroyed, whose text is typed a letter at a time since
  the fix of the text delay (see Kill a bozak below): `d_bozak.py`.
- #91 A baaz's killer loses his sword and has it back after:
  `d_weapon.py`.
- #92 A step away draws one attack `(from behind)`: `d_move.py`.
- #93 `Area` in Throtl, the map following a step and a turn:
  `c_throtl.py`.
- #94 The map's doors and passable walls, Throtl's and Sanction's
  one-sided ones: `c_throtl.py`, `c_map80.py`.
- #95 A wandering monster with the map on: `c_wander.py`.
- #96 The catacombs' `Not Here`; with `Helm` the map, off at the next
  step: `c_catacombs.py`.
- #97 The catacombs entered with the map on show the 3D view:
  `c_catacombs.py`.
- #98 Leaving the first outpost: the overland map, the mark, a step east:
  `c_overland.py`.
- #99 Ctrl-F8 in `Move` camps without a step: `c_overland.py`.
- #100 Swimming off 35, 4: no step, the same again on 5 or F1:
  `c_overland.py`.
- #101 A won fight on the overland map leaves the mark where it was:
  `c_overland.py`.
- #102 The knights' camp left: the map again, the script ended:
  `c_overland.py`.
- #103 The magic shop's and the weapon smith's portraits: `c_block50.py`.
- #104 Skyla drawn as nothing, the kender's icon `CPIC1` record 15:
  `c_npc.py`.
- #105 Find Traps cast from the second character's memory at the trap:
  `c_pit.py`.
- #106 Leaving Throtl: the kender and Strangbourn leave: `c_npc.py`.
- #107 The demonstration: its party, the green dragon's close-up's 12
  frames, the title after its battle; each screen, read from memory every
  50 ms, the port's frame in order or one caught while the game drew (it
  clears the whole screen before the battle's frame, and a combatant's
  whole panel before writing it again): `a_demo.py`.
- #108 30 seconds at the title's menu, or F10, start the demonstration
  (its `Of` cannot be told from `of`: the font has capitals only):
  `a_demo.py`.
- #109 Escape then Save in the start menu: unsaved, `Quit anyway?`, No
  opens Save: `a_unsaved.py`.
- #110 Creation: no racial adjustment shown (the port with
  `COK_ORIGINAL_BUGS=1`, as in every check: [fixes](fixes.md)), a multi-class's money
  undivided, a human cleric of 19 losing a point of wisdom and one of 21
  not (20 not tried), a thief's skills: `a_create.py`.
- #111 A knight's Plate Mail, Shield and Long Sword carried, not readied;
  its weight until loaded again: `a_create.py`.
- #112 No key leaves the icon editor's `Parts` menu: `a_icon.py`.
- #113 A roster character with 128 jewels is not listed; a space first
  ends Add; and a space at a second Add left Add too (see [The roster](start-menu.md#the-roster)):
  `a_roster.py`.
- #114 A fourth ranger: `too many rangers in party`: `a_roster.py`.
- #115 Removed and saved over a file with No: the new name taken:
  `a_roster.py`.
- #116 Training cut the experience before No: `a_hall.py`.
- #117 F9 at Knight Change Classes changes the order: `a_hall.py`.
- #118 Modify's `K` keeps and ends; the wisdom's spell kept until loaded
  again: `a_modify.py`.
- #119 Magic Missile with Cast: the pose, the flight, `Casts a Spell`,
  `Spell:Magic Missile`; under 0x4a too: `d_cast.py`.
- #120 Hold Person at three targets, `Cannot target yourself`:
  `d_hold.py`.
- #122 Fear with `T` at once, the caster at one place (26, 13; the bullet
  asks for a few): the port's cone in Tandy, EGA and CGA mode with the
  game at a PSP of 0x08f0; another at 0x087b (see [Spells in combat](combat-spells.md#spells-in-combat)):
  `d_fear.py`.
- #123, #124 Every screen compared in CGA and EGA mode (the title, the
  start menu, character creation, Solace, the outpost, the camp, a sheet,
  the overland map, Throtl's 3D view, a battle's first turn and Aim, CGA's
  four colours, `Sorry, not in CGA`) is the port's (see In CGA mode
  below): `f_display_modes.py`.
- #126 A small picture's frames with little memory: fewer by mode, or
  `WARNING: Insufficient Memory` (see [Display modes](front-end.md#display-modes)): `f_frames.py`.
- #127 Lightning Bolt beside a wall comes back and hits the enemy again,
  and the caster too, in both (see [Spells in combat](combat-spells.md#spells-in-combat)): `d_bolt.py`.
- #128 A cleric hit while casting "lost a spell", and the spell is gone:
  `d_cast.py`.
- #129 Magic Missile reflected: the caster takes the damage:
  `d_turning.py`.
- #130 Molly's Hoopak unreadied outside combat (effect 0x07's handler,
  through no combat record): RandSeed one step on, as for no other item,
  and the items list as the port's; ROB of it stops the port (the THAC0
  left unknown) (see [The rounds](combat.md#the-rounds)):
  `e_kender.py`.
- #131 The training hall's Remove of the selection kept in `DS:43bf`:
  the freed record is never restored once LEAVE enters the next block;
  after the vault's Deposit and the INN it is (PROGRAM 9), the camp
  highlights nobody and Up selects nil, as the port (see [Treasure and the end of combat](treasure-shops.md#treasure-and-the-end-of-combat)):
  `e_freed_selection.py`.

Death Knights' title song (see [Death Knights' songs](sound.md#death-knights-songs))
on the Tandy and the AdLib, its pitches and tempo against `eclplay --wav`:
`tools/dosbox/checks/dkk_sound.py`, in `make dkk-checks` (about four
minutes, in real time).

The Dark Queen of Krynn (see [The Dark Queen](games.md#the-dark-queen)) is
checked by `tools/dosbox/checks/dqk_views.py`, `dqk_boot.py`,
`dqk_menus.py`, `dqk_party.py`, `dqk_view_mouse.py`, `dqk_pointer.py`, `dqk_demo.py`, `dqk_play.py`, `dqk_items.py`, `dqk_train.py`, `dqk_add.py`, `dqk_modify.py`, `dqk_stats.py`, `dqk_create.py`, `dqk_ecl.py`, `dqk_ecl_input.py`, `dqk_ecl_text.py`, `dqk_ecl_flow.py`, `dqk_ecl_misc.py`, `dqk_ecl_party.py`, `dqk_ecl_items.py`, `dqk_fight.py`, `dqk_program0.py`, `dqk_camp.py`, `dqk_rest.py`, `dqk_shops.py`, `dqk_lay.py`, `dqk_stock.py`, `dqk_vault.py`, `dqk_levels.py`, `dqk_spoils.py`, `dqk_road.py`, `dqk_script.py`, `dqk_roster.py`, `dqk_area.py`, `dqk_list.py`, `dqk_fallen.py`, `dqk_treasure.py`, `dqk_bar.py`, `dqk_art.py` and `dqk_display.py`, which `make dqk-checks` runs
(`run_all.py --set dqk`; about a minute each), in RGB
(the original in VGA, `RGBScreen`; the title's scenes taken as the
original waits in each, by its loop's scene number, `dqk_lib.title_scene`,
so that a loaded host does not change them). The title is left by `dqk_lib.escape_title`:
Escape, then DS:c5ce (main's menu's timeout, set once the title's loop returns) checked, Escape
again up to three times, else BoxError; a key typed between two scenes is dropped, and the next
key ends the title, so the keys after it would fall on main's menu. `dqk_boot.py` compares the first
screen of the game after Begin Adventuring (block 4's text over Palanthas'
picture) with `eclplay --game dark-queen`'s; `dqk_views.py` the title's
eight scenes (each passed by Space) and its menu, whole; the developers'
jumper (block 1, reached by setting the block variable, 0x16 of the 1 KB
at far `DS:b20f`, to 1 before Begin Adventuring: `5f07:10cd`), its text
and menu, and block 14's arrival in the Dargonesti's sea (D), whole but
the party's list and status (no party yet) and the mouse's pointer; and
the 3D view, cells 3-13, at each place of the adventure loop: block 14
(wall sets 13, 14 and 11) after a step east, its text read and three
turns, then on two squares whose views draw the third set (slot 2, types
11-15: the party's square and facing written, `DS:c9f0`-`c9f2` and
`c9f4`, and turned), and block 18's corridor (Hizden's house at night: wall set 1, the
night's backdrop) facing each way, the port running each block's load
vector from its `LOAD FILES` at the original's square and facing (read
from `DS:c9f0`). Not compared: the colours the title's scenes cycle
(`261b:05be`: the logo's, the twinkle, the letters' fire), which the port
does not run. All agree (2026-10-26).

`dqk_menus.py` compares its window library's screens whole, with the game's
own mouse cursor (`eclplay --mouse`): main's menu; Play's camp menu with no
party, its Load's "load from where?" (the prompt boxed, its buttons after
it) and Escape back, Exit From Game's "Exit to DOS?" and No; past Begin
Adventuring, block 1's developers' menus (JUMPER, NXT, NXT), BPIC's
`INPUT NUMBER` field with 240 typed (its blinking caret not compared) and
the big picture it shows (`BIGPIC` 240 in the overland's frame) with YES
NO; and, in a second box, Hizden's inn a step north of the party's start
(block 18): its greeting, `VERTICAL MENU`, Down, Return and its answer,
the port running the inn's event (`--start 898b`) at the original's square
and facing. The original's colour cycles are stopped in its box
(`261b:05be` made a `retf`), so that pictures with cycles (picture 142,
`BIGPIC` 240) settle and show their colours as set, as the port's shots
do; not compared: the party's list and status, and the inn's lamps: the
original's are its saved game's (variables `0x1fa`-`0x1fc`, 2 each, as they
stay all the way), drawn at Begin Adventuring (`20b2:00e4`), while the
port's inn run draws its frame as eclplay starts, before its `--set`, with
0 (`dqk_party.py`, from the start menu, compares them: they agree).

`dqk_party.py` (about a minute) loads the shipped saved game
(`SAVE\SAVGAMA.QSV`: Load, Tdqk, A) and compares the camp with its party,
Down, View's sheet (with its readied weapon and armour, rows 21-22:
`177e:03fc`) and Escape back; then, past Begin Adventuring (the
copy protection answered in the box), block 4's first text with the party's
list and status, Palanthas, the palace and Leave to Caergoth's 3D view and
commands; the variables 0x0001-0x0400 once loaded against `eclplay
--vars`'s; then 24 steps and turns along Caergoth to the widow's menu, the
clock (variables 5-11), last square (0x17, 0x18) and edge (0x21) there, the
party's square and facing after each (`DS:c9f0`-`c9f2`) against the port's
log, the widow's menu, the shadows and the step before the dragons, whole,
the mouse's cursor included; the original then runs the dragons' `SETUP MONSTERS`
where the port stops, cited (its ECL between them). All agree (2026-11-02).

`dqk_view_mouse.py` (about a minute) moves the mouse over the 3D view's areas at
the adventure's commands (`1bdb:1aef`, the mouse on), from Caergoth's view at
3,2 facing 2 (`dqk_party.py`'s route; the box's pointer, `sdl.mouse_emulation=always`):
fourteen spots, each side of the view's edges, the pointer moved to each (the
whole screen compared, the cursor included: ALWAYS.TLB's 26, 11, 25 or 27, or the
shield elsewhere), then clicked; the party's square and facing (`DS:c9f0`-`c9f2`)
before each spot and after the last click against the port's, one `eclplay
--mouse` run per spot (the pointer's move, then Escape: its last shot, with the
menu waiting). All agree (2026-11-02).

`dqk_items.py` (about two minutes) plays the sheet's menu from the same saved
game, one key a step, every screen compared whole: View's coin Trade
(`86b8:286a`: the picker of `86b8:3ae5`, the type of coin, an amount typed
on the bar by `86b8:2586`, Exit asking whom again) and Drop (`86b8:2c32`:
129 and a 9 more, which the number cannot pass, a Backspace, 19 dropped,
Escape from the amount), then Items (`86b8:0f41`) of the first member
(Trade and Drop of a readied item refused, "Can't halve that", Join, the
helm unreadied, Drop asked and refused, the helm traded to the second
member) and of the second (his arrows halved and joined, his bow refused
twice, "already using ..." and "Your hands are full!", then readied), the
third member's View and coin Trade (the picker starts on the member viewed,
not the one last given to), and Save Current Game: the saved game the original writes against the port's,
byte for byte but the characters' far pointers. All agree (2026-10-29).

`dqk_train.py` (about two minutes) plays the shipped saved game A from a
patched copy in both (variable 0x30, the hall of every class, and three
characters' experience; the same random seed, `DS:ca0e` and `--seed`): Knight
new Order (the sword, then the rose), Train Character for a knight, a dwarf
fighter and thief (his experience held below the level after's), a kender
cleric and thief and a character that cannot ("Not Enough Experience"), then
Save Current Game; every screen in RGB, and the saved game written (but the
heap's far pointers); a second run with the hall of knights alone (variable
0x40) says "we don't train that class here". `dqk_add.py` (about two minutes)
adds characters from the roster (Tdqk, and Dkk's imported from Death Knights'
saved game A as roster files) in two parties, a Death Knights paladin patched
to the twelfth level among them, and saves: the screens and the saved game
written (from its party's size), which hold the stats and levels
(`8bcc:07f1`) as the original computes them; a third party (part 53d) has the
Gauntlets of Ogre Power readied by a mage and a cleric who may not use them, and a
readied Cloak of Displacement; the fourth run loads Death Knights' game with
that cloak. All agree (2026-12-26). They are
in `make dqk-checks`.

`dqk_modify.py` (about three minutes) runs Modify Character (`6a87:1293`) on
the shipped saved game's first member, in the original and in `eclplay
--start-menu --mouse`, a key at a time in RGB (whole screens but the pointer's cursor, and the name's
cursor, a block the original toggles by the clock): Add, Sub, Next and
Previous over the scores, the name edited in place and the hit points, Exit
(then Remove Character's `.QCH`, compared byte for byte but the original's
far pointers); a saved game of its own with the scores at their race's and
class's limits and the hit points at theirs; a name taken by another of
the party, deleted and typed past its 15 characters; an experience creation
does not give ("can't be modified."); the clicks on a score's row and the hit
points (the box's mouse, `sdl.mouse_emulation=always`); and Keep
(`6a87:025e`: the spells a day and known by `8bcc:01e7`, the mage's spells
forgotten by `6a87:1599` and made again by `66e5:30d3`, the hit points' base)
for a knight, a cleric, fighter and mage and a cleric and ranger, each then
Removed to a `.QCH` compared. All agree (2026-10-29).

`dqk_create.py` (about two minutes a case; `--flows CASE`, `make dqk-checks`
splits them) makes characters in the original and in `eclplay --start-menu
--mouse`, from the camp's Create (`66e5:2f95`): the form's clicks (the box's
pointer, `sdl.mouse_emulation=always`, `Box.click`) of race, class, gender and
alignment, Done, the deity's list for a cleric (Down, Select), the roll and the
sheet (Reroll Stats once for the cleric), the name typed a letter a step, the
icon's picker (arrows, 7 left and 7 up past each edge, a click at a cell's edge),
and "Save NAME?"; every screen of each step in RGB (but the caret the name's
field blinks by the clock, and the camp's cursor where it comes back, which the original draws as
it was last drawn, in the form, until the pointer moves: the steps after it
agree), and the file written, `NAME.QCH`, byte for byte but the far
pointers (the readied slots, the original's pointers, are compared by
which are nil, against the slots the items readied fill). The generator is shared: the port logs its seed where the creation
starts (`seed:`) and the check writes it to the original's `DS:ca0e` as the
form opens, so every roll, hit point and silent training is the same. The cases:
a human fighter, a Silvanesti cleric (lawful good, the good gods), a hill dwarf cleric
(no deity asked), a kender thief, a half-elf fighter and mage, "knights" (a knight,
a paladin, a ranger, and a name refused for its digit, whose stale bytes
the file keeps), "casters" (a mage of the second order, a cleric, fighter
and mage, a cleric of the neutral gods), "modify" (the sheet's Modify) and "exits": Escape
from the sheet's bar, Exit from the form, the sheet and the icons, Escape from
the name and No to the save, each back at the camp and the next creation
going on from the generator as the abandoned one left it. All agree
(2026-10-29).

`dqk_stats.py` (about a minute) loads the shipped saved game A from a copy
whose first member is made by hand and saves it: a cloak (type `0x3a`) that
magic armour keeps, a body armour of +100 as its last item (its armour class
wraps below 0 as a signed byte, which `177e:0f5f` compares unsigned) and effect
`0x4a` (the movement doubled). The saved game written holds the recomputed
record (`177e:0be2`) of a character the original had not already recomputed;
the two agree but for the far pointers (2026-10-29), and `tests/test_dark_queen.py`
holds the digest.

`dqk_ecl.py` (about 50 seconds for its four blocks, and four more for the text's delay, DS:ae65: a PRINT, an ASK MENU and a VERTICAL MENU at speed 4, each ending in a RANDOM) runs test blocks of the
ECL in both (`tools/dqkecl.py` writes them, as `src/ecl.c` reads their
operands; `tools/hlib.py`'s `replace` puts one in a copy of `DISK3\ECL.GLB`
for block 1, the developers' jumper). The original's block variable is set to 1
before Begin Adventuring, as `dqk_views.py` does, and the block's first
instruction, PRESS KEY, is where the box sets the random seed (`DS:ca0e`, the
port's `--seed`, two draws back in a `--play` run: `dqk_lib.seed_before_begin`, as Begin's copy protection draws
two first). Checked, in order: the original waits in that PRESS KEY, and
its ECL stops at the block's last instruction (`DS:b7f9` reads the address past
the opcode it runs: the entry, 0x8015, reads 0x8016); the variables 0x100-0x17f
and 0x29 (`WINDOW`; each block zeroes them first) byte for byte, the original's
1 KB at far `DS:b20f` against `eclplay --game dark-queen --vars`; no other
variable changes on either side, from its start (the original's at its PRESS KEY,
eclplay's at an empty block's end, the blocks starting alike); and both sides
leave what the block should (values written by hand, and the random draws by
`2102:0234`'s formula). The blocks: the arithmetic and RANDOM narrow and wide;
COMPARE with every IF, 9 against 5 and 0xffff against 1 (greater as unsigned);
GOTO, GOSUB (nested) and RETURN; ON GOTO and ON GOSUB in range, at the count
and out of range; the flags AND and OR leave; RANDOM into a wide variable; RETURN
at depth 0, which ends the block; GETTABLE and SAVE TABLE; the wrap of 16-bit
sums and products. All agree (2026-11-01). DIVIDE by zero is not in the
blocks: the original never gets past it (DOSBox-X logs an unhandled INT 0
again and again, the game's screen and ECL stay at the DIVIDE, 832a), where
eclplay stops with "division by zero" there; a difference in a case the game
does not survive, not compared.

`dqk_ecl_input.py` (seven blocks, a few minutes; `--only NAME` runs one) runs the input and menu opcodes the same way, its keys typed after each
block's PRESS KEY (`eclplay --keys`, the box's keys as the game waits); its
machinery is `dqk_ecl.py`'s (`run_block`). `tools/dqkecl.py` writes a string
operand (`text`), the packing `src/ecl.c`'s unpack reads. The blocks: INPUT
NUMBER (an empty line, five digits at most, "-5" and Escape asked again, a suffix
base, out of range asked again, Escape after typed text discarding it, "3" Escape
"7" is 7; 300 into a narrow variable, the byte after it 0x55 still) and INPUT
STRING (lower case upper-cased, an empty line a space, Escape keeping the text, 40
letters keeping 35, Backspace); COMPARE AND (two pairs; a string pair never equal;
a wide variable against a word; a number against a string, whatever the original
gives); VERTICAL MENU (Down and Return, Escape keeping the current item, Up
wrapping; the store is as wide as the first item: a string makes a word, clearing
the byte after a wide header variable, a number first a byte, the byte after a
narrow one (0x151 0x55) kept, a string first and a number last a word (0x155
cleared)); HORIZONTAL and ASK MENU (a hotkey, the first item with its letter,
Escape and Down not ending it, a wide header variable as a word, a narrow one as
a byte with the byte after it, 0x55, kept); and YES NO (a hotkey, Escape as No,
Down not ending it, the flags cleared each time). Down at a bar menu runs the
party's member keys in the original (`1bdb:1e29`, DS:ad67), which the flow does
not compare: it has no party. LOAD CHARACTER is not in the blocks: its result is
which member is selected, which needs the same party on both sides. The flow
fails if eclplay leaves keys unread (its `(keys left unread in block N at ADDR)`
on stderr). Not run: the `DS:c2f5` paths. `1bdb:0424` (YES NO, 0452) and
`6c70:0e3f` (HORIZONTAL, ASK) branch on c2f5, which `1bdb:1206` sets to 1 for a
menu's code result (a key below 0x20 or an extended key, a view area's click), not
for a mouse hit on a control; no block clicks. All agree (2026-11-02); a port
string limit one short fails INPUT STRING's block.

`dqk_ecl_misc.py` (two blocks, in `make dqk-checks`) runs the ECL CLOCK, DUMP and FIND SPECIAL the
same way, with a party on both sides: the original loads saved game A (`plta`), and eclplay gets its
six members with `--character` for each `.QCH` in the order of the saved game (ROLANDOF, TIMASALI,
'CINDER', BALTHIRN, ROARK'CR, WALKERKE). The `clock` block: the years (one more makes 100, which comes
off), the member's age (`wvar` 0x04b1, the word at +0x52) before and after, unit 0, a day and a second
day (Lunitari's first turn), with the clock's variables 5-11, the moons' 0x1fa-0x1ff and the window
0x100-0x17f and 0x20 compared. The `party` block: FIND SPECIAL with 14 ids (the shipped 20, 24, 50,
57, 61, 63, 119 and 168, and the .QCH files' 92, 94, 95, 105, 26 and 47) for each member, the flags
expected from the files' effect lists; then DUMP of the middle member and of the first, with variable
0x20 and the new selection's age after each. All agree (2026-11-02).

`dqk_ecl_items.py` (two blocks, about a minute; in `make dqk-checks`) runs the item opcodes the same
way, with saved game A's party on both sides. The `items` block: FIND ITEM for each type the party
holds and one it does not, then DESTROY ITEMS with 0x80 (bonus items only) and without, the types
found after each step saved (the expected values: the types nobody destroyed stay, the bonus-less
0x44 stays under 0x80, the readied 0x25, 0x12 and 0x44 go, unreadied first), and ROLANDOF's armour
class (ECL 0x571, the base AC) as a word before the DESTROYs and after them, so the stats recompute
is compared. The `rob` block: ROB of ROARK'CR with 39 percent taken (61 kept) of the 200 of gold and
chance 100, the coins read as words (the gold becomes 122, an integer; as Reals it would be 121), and
the types of its items after the d100 draws, which are compared as they fall (one d100 per item, the
expected flags 0, 1, 1); then a RANDOM of range 10 after ROB, whose value is the seed after the three
draws, so the number and order of ROB's draws are checked. WALKERKE's readied power item (0x43) is no
block's: its routine is ported in part 50b; this block does not test it. The cursed path (an item with +0x34 set: "It's Cursed!") has no
DOSBox coverage: no item in saved game A is cursed, and the repo test (`test_adventure`) covers it.
All agree (2026-11-02).

`dqk_program0.py` (about half a minute; in `make dqk-checks`) runs PROGRAM 0, the camp from the
adventure, the same way, with the party of saved game A on both sides, in two flows; each is a test
block (PRESS KEY, SAVEs, PROGRAM 0, EXIT) in place of block 1. The hall's sets variable 0x30 and,
after PROGRAM 0, the marker 0x130. After the PRESS KEY's Enter the camp opens; View Character (`v`)
and Escape back, then Begin Adventuring (`b`) ends it and the block goes on. The overland's first
sets variable 0x22 to 1 and then 0 (the store makes mode 3), 0x24 to 1, 0x3e to 0xf0 (the big
picture) and 0x25 and 0x26 to 5 (the party's place), then PROGRAM 0 and a PRESS KEY: Begin (`b`),
and the screen at that second PRESS KEY, before the block's EXIT, shows the overland's map again
with the party's place (177e:1ad1). The screens agree at each wait (the PRESS KEY, the camp, the
view's sheet, the camp again, the overland after Begin), with the mouse's pointer, the status line
and the view's foot icons left out (the status line and the icons are the adventure's start, which
eclplay's block entry does not draw). The hall's adventure after Begin is the screen after the
block's EXIT, where the original's bottom bar shows the game's own DISK READ ERROR (left out): the
loop's redraw after the EXIT (the view's, CALL 1's DS:b7f8) is not reached in the original, so it is
not checked. The variables the original changed agree (0x30 and the marker; in the overland flow
0x22, 0x24, 0x3e, 0x25 and 0x26 too). The other variables are not compared: eclplay starts from a
fresh game, not saved game A (it had no `--load` then). All agree (2026-11-02).

`dqk_stock.py` (flows `buy`, `wide` and `scrolls`; in `make dqk-checks`) runs the shop of part 40a
(STOCK, the menu and Buy). A test block runs LOAD FILES 2 1 and PICTURE 130, sets var 0x28 (the
factor) and calls STOCK, from a saved game (the original's entry as `dqk_fight.py`'s). `buy` is stock 1,
factor 16, on a copy of saved game A with the members' items and coins replaced (ROLAND no items and
1000 steel, TIMASALIN sixteen items, CINDER 60000 steel, BALTHIR 5 steel): Buy for 20 Bolts and 40, the
sixteenth item OverLoaded, a purchase OverLoaded by weight with the funds at -5536, not enough for 15,
the Trident for 2, Pool's purchase, Take's 5 steel and a purchase of 15 with them (10 of the pool's),
Exit's question with both answers; PICTURE 255 before the shop frees the picture. `wide` is stock 9, factor 32,
TREASURE ITEMS first: the member keys End, Home, Up and Down, Pool, Take (100), Share, Buy of 10 Arrows,
View with its Items (Sell, Id) and Trade. `scrolls` is stock 7, factor 16, with var 0x14 set and COMBAT after the shop: Buy's "not enough",
View's Items (no Sell or Id), Exit, then the temple's View and Heal and the picture after each. Each step is compared: the screen
whole (the mouse's pointer too), the 1 KB of variables, the party's records (pointers masked), the
pool's coins and items, each record's items and RandSeed. The temple's variable 0x14 is not compared
while the temple's menu waits (from `scrolls`' step 8 to its last step), as `dqk_shops.py` does: eclplay's
run ends by the menu's return, which clears it. Part 41a adds `appraise`, `sell` and `identify` (stock 2, factor 8,
the saves `appr` and `sale` with the members' items and coins replaced): `appraise` values ROLAND's gem and jewels (kept and
sold, the overload's share to the pool), TIMASALIN's jewel with "Sell" alone (sixteen items), CINDER's "No Gems or Jewelry",
ROARK's gem sold by Escape and WALKER's jewel kept and lost (no items), Exit's question with No; `sell` sells in View's Items (the
Long Sword for 3, 10 Arrows worthless, 10 Arrows +2 for 7500 with the pool's share, the readied sword's "Must be unreadied", the
marked scroll's question with No and then Yes, the potion, the arrow "is worthless", CINDER's full sheet: 7500 and 125 to the pool),
and `identify` pays 20 steel (TIMASALIN's 15: "Not Enough Money"), clears the unknown bits (a potion of Speed; again nothing new),
refuses BALTHIR's 3 steel and pays from the pool. The steps stop at the offers and questions too, so their texts are compared.
Numbers from 32768 up are signed words: BALTHIR's 40000 gems in Appraise (-25536), CINDER's 63000 steel and her encumbrance on the
sheet and in Drop's list of coins (-2536).

`dqk_levels.py` (flows `learn`, `grimoire`, `robes`, `drain`, `drained`, `moons` and `loadchar`; in `make dqk-checks`, rows
`dqk_levels-<flow>`) is part 48a's check, from saved game A with some members' bytes changed. The first three are the training's
new spell: `learn` (two mages, and a ranger who is asked nothing; Escape and Exit ask again), `grimoire` (nothing known: 34 rows
and the scroll bar, two trainings; a mage who knows every spell is asked nothing) and `robes` (intelligence 11, order 3, a
ranger of 15). Each step is typed in the original and in eclplay and compared: the screen whole, the variables, RandSeed, the
mode, the records and the effect chains. The others run a test block with PROGRAM 3 in place of block 1: `drain` (the shipped
script's shape, WHO, the words and PROGRAM 3 twice, on each of the six members), `drained` (one dead already, orders 0 and 7, one
drained before), `moons` (order 0 keeps two spells more and order 7 one more, by the variables 0x1f9 and 0x200; ROARK dies and is
drained again with no level left) and `loadchar` (LOAD CHARACTER 5, then PROGRAM 3: ROLAND, selected before it, is drained). They
compare the screen whole, the variables, the records, the pool, the items and RandSeed. RandSeed is also compared with the values
measured in the original when the part was scoped.

`dqk_spoils.py` (flows `surrender`, `squid`, `standing` and `weapons`; in `make dqk-checks`, rows `dqk_spoils-<flow>`) is part 51a's check, the battle's end: a test block fights one group (SHAMBLING MOUND x1, GIANT SQUID x1 or x2, ENCHANTED BAAZ x3) from the baaz fixture (variable 0x12 0 and every member's +0x7e and +0x7f 3, the one the measured seeds were read in). The original types Return, then Alt-Q at the command menu, and answers "Continue Battle?" with n (`surrender`: the mound loses heart and surrenders, the round 4 question; `squid`: the squid gets away at round 3) or waits at the results (`standing`: one squid still standing at round 18, then Return to the adventure's menu; `weapons`: the BAAZ's grip takes ROLAND's and TIMASALIN's long swords and WALKER's hoopak, given back at the battle's end). eclplay's run (`--combat auto`) is typed the same keys and stops at the same point: RandSeed, the mode, the variables, the records (pointers masked), the effect chains, every member's and the pool's items, and the screen whole (the text of the results) are compared there. The measured seeds are checked in the original. The monsters' own effects (0xb0 and 0xd0 at the battle's end) are not compared: the repo tests (`test_dark_queen.c`) cover their removal. Run it alone with `make dqk-checks ARGS="--only dqk_spoils --jobs 2"` (COKBOX_DISPLAYS=170-173; about a minute for the four).

`dqk_road.py` (flows `walk`, `ev`, `mouse`, `treas` and `event`; in `make dqk-checks`, rows `dqk_road-<flow>`) is part 52a's check, the overland (`6fea:0605`, its picture `5e22:0000`, the mark after a fight, Encamp there). `walk`, `ev` and `mouse` play the shipped block 5 from saved game A with the fixture of the runner (variables 0x16 5, 0x22 0, 0x24 1, 0x3e 0xf0, 0x25 12, 0x26 8, 0x111 12, 0x112 8, 0x10f 1, 0x9e 1, 0x11 2 and 0x97 6 or 0): the pad keys and the mouse on the nine areas. `treas` and `event` run a test block in place of block 1 (the overland entered, a treasure's end outside 3D then PROGRAM 9; a wagon's picture and a temple). The original is typed one step at a time, and eclplay's run is started afresh for each step, typed up to it: the screen whole, the variables (1 KB), the records (pointers masked), RandSeed, the mode and the facing (eclplay's `--facing`) are compared at each step. The measured seeds and modes are checked in the original. The runner's `road_run` is what the later overland flows import. Run it alone with `make dqk-checks ARGS="--only dqk_road --jobs 2"` (COKBOX_DISPLAYS=184-187). The port's state is written after its run has ended. Where the keys run out in one of COMBAT's own menus (the treasure's, five steps of `treas`; the temple's, one step of `event`), COMBAT still goes through its ending first (`5f07:0917`: the mode 3, variable 0x14 0), so there the port's mode is not compared, nor variable 0x14 in the temple. At the wait itself the port has the original's values, 6 and 1 (seen with gdb at the last key read; `tests/test_monster.c` checks them). RandSeed is not compared in the treasure's menu, whose picture's frames advance with the clock.

`dqk_area.py` (flows `area`, `area2`, `hall`, `loaded`, `off` and `battle`; in `make dqk-checks`, rows `dqk_area-<flow>`) is part 52b's check, the adventure's menu (`6fea:0427` Area, `6fea:0241` Inv, the view in the menu, main's camp after a load, `5ebd:0312`, and after a lost party, `5ebd:039b`). It uses `dqk_road.py`'s `road_run`, with its wait steps (`~SECONDS`: the original is left that long, eclplay types nothing) for the messages of Empty! and not here. `area` plays Area on, off and on, the list of five items, Exit, Escape, View and the list again, from saved game A with variable 0x1a 0; `area2` plays Area with variable 0x1a set and no Helm ("not here") and Inv with no item ("Empty!") with the wait after each message. `hall` runs from the start menu (its Load and Begin): PROGRAM 0's camp, Load (l, Yes, Tdqk, A), which loads A and takes the camp from main (its menu comes back, as the original's does). `loaded` loads a game saved in the shipped block 10, whose entry draws no view (`5f07:11bb` does). `off`: Area's map goes off with a script's store to variable 0x1a (Look's location vector) and with Encamp's Load. `battle`: a battle lost in the entry's run: the script ends at COMBAT, the menu waits over the empty list, Inv, Area, a turn and Cast stay in it, Encamp ends it and the camp from main comes with no party. Its View is not typed: the original hangs there. The screens, variables, records, RandSeed, mode and facing are compared at each step as in `dqk_road.py`.

`dqk_list.py` (flows `menus`, `treasure`, `who`, `who2`, `camp`, `alt`, `magic`, `take`, `shop`, `temple`, `vault` and `scroll`; in `make dqk-checks`, rows `dqk_list-<flow>`) is part 52e's check: the party's list as a mouse area of the bars (`1bdb:0c00`: a click on a member's row selects it), WHO's picker (`6c70:2fe0`: Select alone, Escape takes the member shown) and the camp's list (`7368:03e4`). `menus` clicks the adventure's commands in 3D (Encamp's rows, the rows past six members and outside the list); `treasure` the treasure's menu (a click on a row ends it for that member, and the menu is built again), its Yes No and the temple's menu; `who` and `who2` WHO's Select, Up and Escape with the mouse; `camp` from the start menu, the camp from main with a click on another member and on the one selected (View); `alt` Encamp's Alt and its Order, where a row picks, Select then a row moves the member, Place ends the move (the port is compared with the original there: no RandSeed is measured); `magic`, `take`, `shop`, `temple` and `vault` a click on another member and on the one selected in those menus, then the bars without the list, where a click does nothing (Rest's and Speed's in `magic`, Appraise's in `shop`), and what the vault's Money and Items do for the member clicked. It uses `dqk_road.py`'s `road_run`, whose steps take `screen=False` for a hover step the port's keys end with Escape (WHO's: the click after it compares the screen). `scroll` (part 53e) is TIMASALIN's Memorize list, longer than its ten rows, with the mouse on its scroll bar: clicks on the arrows' first and last pixels and the pixels past them, the track above and below the thumb, the thumb, the bar's last column and the column past it; then the button held (`cokbox.py`'s `hold`, eclplay's `\hX,Y,N.`) on each arrow until the list's end, on the track until the thumb is past the pointer, on an arrow then off it, the thumb dragged along the track, past its end and off the bar, and keys after them. The box is not turbo, so that a click is one row (a held arrow repeats each 7 ticks of the game's timer). The screens agree at every step, the pointer's sword over the bar in them. The screens, variables, records, RandSeed, mode and facing are compared at each step; the selected member's name (DS:ad67, eclplay's `--state`: `S`'s `selected`) too, except while WHO waits, where the original writes DS:ad67 as the picker goes on and the port when it ends.

`dqk_roster.py` (flows `icon`, `npc` and `emptied`; in `make dqk-checks`, rows `dqk_roster-<flow>`) is part 51d's check, the roster: the camp's Icon (`7070:1da5`: Right, Done and Exit, the picture given up and taken again, 0 draws), an NPC removed from the camp from main (`7368:06b2`: every member an NPC, fixture npc1), and the party emptied in a hall from the start menu (six Removes, no file written, the Add of CINDER from her file, Begin, the adventure's menu, Load: the camp from main with no party). Each flow runs with a folder of real copies of the saves (a Remove or an Add writes or reads the members' files). In `emptied` every member is an NPC too (fixture npc1, as in the measured run): each Remove asks twice, and the second Yes's message is its one draw (the six measured RandSeeds). With the saved game as it is a member's Remove asks once ("Update ...?") and draws nothing, and the second `y` is only a key of the camp's menu.

`dqk_fallen.py` (flow `bodies`; in `make dqk-checks`, row `dqk_fallen-bodies`) is part 52d's check, a battle that starts with a member who is not active: a test block (`PRESS KEY`, the square's `LOAD FILES` and `PRESS KEY`, CLEARMONSTERS, a LOAD MONSTER of two BORING BEETLEs, COMBAT (which adds its ten GORGONs), `PRESS KEY`, EXIT) runs from saved game A with members 1, 4 and 5, counted from 0 (TIMASALIN, ROARK, WALKER KEYS), not active (`+0x18b` 0) with status 6, 7 and 8 and no hit points. The original types Return at the block's first PRESS KEY, has the seed set to 0x3039 at the second, and the battle starts at the second's Return; then `q` (Quick) and `q` again at the command menu. At each the original's screen, the 1 KB of variables, RandSeed, the mode, the records (pointers masked), the combat blocks, the turn list, the battlefield (cells, occupants, header and view), the combatants, the effect chains and the body table (DS:c5d3, DS:c526 + 9k) are compared with eclplay's (`--load` of the copy, `--play`, `--field` with the body table). The original's body table is checked too: two entries, members 1 and 4, each with the floor (0x17) as the cell that was there and the map 0x1f and 0x1e on them. Run it alone with `make dqk-checks ARGS="--only dqk_fallen-bodies --jobs 2"`. RandSeed at the four points is also checked against the values measured when the part was scoped (3039, d2c1100d, 738e8f8e, 5202e7e7).

`dqk_script.py` (flows `all`, `each`, `made`, `road`, `spell`, `lost`, `lost2`, `lostroad` and `loststep`; in `make dqk-checks`, rows `dqk_script-<flow>`) is part 52c's check, the script's DAMAGE, SPELL and ADD NPC, with `dqk_road.py`'s `road_run`. Each flow is a test block with saved game A as it is, in 3D (the runner's overland fixture undone), but `road` and `lostroad`, which are on the overland. `all` is DAMAGE to the whole party, `each` its forms on one member and the blows, `made` a made save that is hurt too (the selected member half, the random one all), `road` sixteen blows on the overland. `spell` is SPELL four times (its variables 0x100-0x107) and ADD NPC 112 to 115, the last two with no room. `lost` and `lost2` lose the party in the entry's script, from the start menu, and go on through 52b's menu to the camp from main; `lostroad` does so on the overland, `loststep` in a GOSUB of a step's script (no menu then). Each step's screen, variables, records, RandSeed, mode and facing are compared, and the seeds, the hit points at the end and SPELL's variables are the measured ones. The defeat stands 3 seconds before its prompt, so the state is read after a wait in the same step (`\r~4`).

`dqk_play.py` (flows `newgame`, `fight`, `overland`, `saves`, `views`, `ending`, `walks` and `toggles`; in `make dqk-checks`, rows `dqk_play-<flow>`) is part 53c's check: the port played beside the original over long stretches, as a player would. A flow is one row of keys from main's menu, RandSeed set once there and never again, typed one by one in the original and all at once in one run of the port, whose `--reads` and `--shots` give its state and screen at each key wait (`--still` holds the colours' cycles, which the check stops in the original too). At every wait it compares the whole screen, the 1 KB of variables, the records (pointers masked), effects and items of the party and of a battle's monsters, the treasure pool, RandSeed, the mode, the square, the facing and the selected member, and in a battle the round, the turn, the view, the field's cells and who stands on them, and the combat blocks. The first wait that differs ends the flow. The copy protection's question is the one wait not compared (the port does not ask).

The original's sound calls are compared too (part 54a4): the numbers sent to `2023:0006`, the beep (`2102:0193`) and the toggles of Alt-S and Alt-T (`2023:0247`, `0272`), in one order. A logger over the sound's start-up routine (`2023:016f`, dead by then) takes them into a ring of 128, read at every poll of the state, so that the up to 333 numbers that came between two keys (`fight`, on Quick) are not lost. At the end of a flow where the states agreed, the list is compared with the port's `sound:`, `music:`, `call: beep`, `call: toggle` and `call: music toggle` lines (`eclplay --sound-calls`), in order, without the title's `music: 32` (it comes before the logger). 1,221 calls in all the flows. The counts of the numbers are checked too, so a logger that logs nothing does not agree with nothing. Measured with part 54a1: `newgame` 81 numbers, `fight` 436, `overland` 290, `ending` 134, `walks`' six places 11, 3, 36, 1, 2 and 1 (sea, journey, garden, hands, door, otyughs); `saves` 5 and 4 (in 3D, and that file loaded in the other program), 1 and 1 (the overland); `views` 4, 4, 4, 2 and 4 (the sea, the ruins, the jungle, the flame, the Abyss); `toggles` 1 (0xff). `saves` and `views` were not measured before; these are what the original gives. At each flow's main menu, DS:1f1f is -999 (0xfc19), with DQK.CFG's sound 6.

`toggles` (92 keys in four runs, 1.1 min): saved game A in block 1, RandSeed 12346: Alt-S and Alt-T at the bar menus, the camp's menu, a timed wait, the amount's prompt and the edited name; then, from the shipped saved game T, in a list (twice, and the beep), in the camp's menu with a member selected, and in the rest's menu, which they leave. At each wait DS:cdc1 equals DS:24af and DS:a847 equals DS:24b0; the flips, S for the sounds and T for the music, are `S T T S T T S S T T S` in the original; a list's two leave the flags as they were, so only the calls show them.

- `newgame` (160 keys, 5,300 draws, 1.1 min): a new party of the six saved characters, Palanthas (the bar, the inn's camp, the temple, the shop, the hall, the palace), Caergoth's streets to the three dragons, their battle by hand (a sheet, Use, Aim, moves, Guard, Bandage, Speed), then on Quick and lost, main's camp again and a saved game begun from it.
- `fight` (223 keys, 8,000 draws, 2.1 min): the same with spells memorized at the inn: the dragons beaten on Quick (they carry no treasure), the widow, Fix in the camp, the sailors, their ship, the wreck's cave with its tripline and the twelve draconians, where the party is lost.
- `overland` (105 keys, 7,500 draws, 1.1 min): from a saved game there: trolls met by walking, beaten, their treasure taken and shared; the camp and eight hours' rest; Trilloman's pub, temple, shop and inn; ettins on the way on.
- `saves` (126 keys in four plays, 1.3 min): a game saved in the camp in 3D (Bless and Protection From Evil cast) and on the overland, in each program: the files the same but for the heap's addresses and the pad (`dqk_camp.saved_differences`) and the vaults byte for byte; then each one's file loaded in the other and played on, saved and loaded again from the camp.
- `views` (62 keys in five plays, 0.8 min): games made in blocks 14, 42, 54, 62 and 66 (the sea, a town's ruins by night, the jungle, the realm of flame, the Abyss): the first view, steps and turns, and Area's map.
- `ending` (95 keys, 7,300 draws, 1.6 min): from the Abyss (block 66) into Takhisis's chamber (67), the stone and the bell, the portal, the Tower of Flame (65), the egg and the battle with the five heads and the dragon, 16 rounds on Quick (the members given 255 hit points each); lost, and a saved game begun.
- `walks` (256 keys in three plays, 1,950 draws, 1.7 min): keys drawn at random in blocks 14, 15 and 26 (under the sea, the journey to Hizden, the garden), the three of some 60 such walks that found a difference.

It found two things a lost battle left wrong in the port, both mended: the words "The Dark Queen sneers" are typed with a draw a letter (`5045:0781` sets `DS:ae65` again at a battle's end), and main's camp after it keeps the block's frame colours (`64b2:0500` clears variable 0x3a without setting them); `test_new_party_to_a_lost_battle` in `tests/test_dark_queen.py` holds both. The random walks found four more, mended: Up, Down, Home and End in a script's menu pick a member (`6c70:0ec2`), WHO's list moves the selected member itself (`6c70:304d`), and the view's frame is drawn again after a picture that moved over it (`20b2:022c`), and a key that does nothing in the adventure's menu still draws the party's list again (`6fea:05f2`); `test_menu52_script_menu_picks_a_member`, `test_menu52_moving_picture_leaves_the_frame_whole` and `test_menu52_any_key_draws_the_list_again` hold them. Keys that are no flow's yet are tried with `--keys`, `--seed` and `--saves`.

`dqk_display.py` (flows `ega-views`, `tandy-views`, `ega-play-newgame`, `tandy-play-newgame`, `ega-play-fight`, `tandy-play-fight`, `ega-play-ending`, `tandy-play-overland`, `ega-create-fighter`, `ega-camp` and `tandy-camp`; in `make dqk-checks`, rows `dqk_display-<flow>`) is part 55b4's check: the flows of `dqk_views`, `dqk_play`, `dqk_create` and `dqk_camp` in 16 colours, the original on an EGA or a Tandy against the port. The original's folder is converted by INSTALL.EXE's own converter for that display (`tools/dosbox/dqkart.py`, one box, a few seconds), and its `DQK.CFG`'s first word is the display. The port runs on the user's own VGA files: its folder is links to `DQKAssets` (without the sources), which nothing writes through; only its `DQK.CFG` is a copy, with the same display word and the sound off. So the port's converter, its decoder, its configuration and its 16-colour drawing are all in what is compared, with the flows' own comparisons. Besides the display, three things change from the VGA flows: the title draws no random numbers in 16 colours (`dqk_levels.MENU_DRAWS` is 0), the sound calls of `dqk_play` are counted as the original makes them in 16 colours (`SOUND_COUNTS`: 81, 347, 2 and 68, the same on both displays), and the box waits until the original is in the display's BIOS mode (0x0d EGA, 9 Tandy), so a run that stayed in VGA is an error. A 640K Tandy's "not enough memory to load sound driver" is passed with Space, as the original always shows it. What the flows add: the title, the big pictures, the 3D views and the texts (`views`); a new party, the shop, the temple, the camp, a sheet and a fight by hand, the Tandy's mirrored figures (`newgame`); spells, a long fight with magic, the Tandy's scroll bar (`fight`); the ending's pictures (`ending`); the overland and its fight on the Tandy (`overland`); the creation of a fighter and its icon (`create-fighter`, EGA only); Encamp, its sheet and Save (`camp`; the camping picture is held at a frame and masked, as in VGA: on EGA its steps never let the screen rest). Not covered: `dqk_stock` (in 16 colours the harness reads its screens too early), and `dqk_road` (its event starts from another RandSeed on the Tandy, another count of the title's draws; `overland` covers the road). Measured: the flows 0.4 to 1.6 minutes each, the first nine 4.1 minutes together two at a time (`COKBOX_DISPLAYS=170-175 make dqk-checks ARGS="--only dqk_display-ega-views ... --jobs 2"`).

`dqk_music.py` (in `make dqk-checks`, row `dqk_music`, about 1.3 minutes in real time) is part 54b3's check: the title's song (`ADDQ1.XMI`, the AdLib's driver) in one box, with no key pressed. DOSBox-X's raw OPL capture (`DX-CAPTURE /O`) is judged against the port's writes of the same song (`build/test_ail ADDQ1`, the steps P and T) in three parts. The registers: the same registers and values in the same order from the first key-on to the end (11,485 writes, the writes that change nothing dropped from the port's list as the capture drops them). The time: each write's capture ms against the port's tick at 8.333 ms, both from the first key-on; the offset may fall back by 20 ms at most from its highest point (measured 11.5 to 13.0 ms in four runs) and grow by under 600 ms over the song (measured 174 to 282 ms). The sound: `eclplay --game dark-queen --start-menu --sound blaster --wav` (a pause of 61 s for the keys) against the box's WAV, the envelopes of both in 2-second windows of the first minute both have, 28 of the 30 windows above 0.85 (measured 29 or 30 of 30, the lowest 0.84 to 0.92; a recording played 3% fast has 24 or 25, one 2% off 23 to 29: the speed is the time part's to judge). Each window's match is looked for within 0.5 s of the whole song's own lag. Until 2026-12-27 it was looked for round the first sound of each WAV, but DOSBox-X's recording starts up to 0.4 s and more after the song, in the middle of a note: the matches lay as near as 95 ms to the search's edge, and with 0.4 s more cut from a good recording's front the check failed (21 of 30). That is the likely cause of its two failures in full runs, whose logs are gone. The box is now closed after 68 s of the game's time from the capture's first bytes, not of the host's. The level's ratio is printed, not judged (1.36 to 1.38). `f_sound.compare_music`'s pitch test is not used: it takes the strongest peak, and this song doubles its melody on two voices. Run it alone (a second real-time box steals the machine's time): `COKBOX_DISPLAYS=174-177 make dqk-checks ARGS="--only dqk_music"`.

`dqk_vault.py` (flows `coins`, `signed`, `items`, `full`, `take`, `save` and `load`; in `make dqk-checks`) runs
the bank's vault (part 43a) from a saved game: the members' items and coins replaced (`bank_save`, as
`dqk_stock`'s), with the vault's file `VAULTA.DAT` empty, with some items, or with 49 or 50. Each flow
has a folder of its own with real files (never a link). `coins` puts the steel, gems and jewelry in
(Money, View's Deposit), stopping at each question; `signed` shows the coins' signed words; `items` has
49 and puts in the 50th; `full` starts at 50, takes one and puts one in; `take` empties the vault; `save` puts
coins and an item in, saves B (`VAULTB.DAT` is `VAULTT.DAT`) and visits again; `load` saves B, then each side
starts a second run from its own B with its `VAULTB.DAT`, a saved game A with another vault beside it (the
camp's own Load, `5f07:11f3`, is not run: eclplay stops at a load asked there). Each step is compared as
`dqk_stock`'s steps are, and the vault's files byte for byte. `dqk_stock.py`'s `drop` (stock 2, factor 8,
the save `buy`) is View's Drop of 300 steel into the pool, then the question and No.

`dqk_shops.py` (flows `temple`, `wounded`, `stoned`, `cures`, `cures2`, `cures3`, `repair` and
`repair2`, about a minute each; in `make dqk-checks`) runs the temple: a test block (`tools/dqkecl.py`) runs LOAD FILES 2 1 (the jumper's, as
`dqk_ecl_text.py`'s start), sets var 0x14 and calls COMBAT with no monsters, from a saved game (the
original's entry as `dqk_fight.py`'s). `temple` is saved game A: the menu, View's sheet, the menu
after it, Heal's list (`h`), its Stone to Flesh question (Down nine times and Enter, then No), the
list after No, the menu after Heal (Escape), Down and Up at the menu (the selected member by name:
member 1, then member 0, `5e22:067c`) and Exit. `wounded` is a copy of saved game A with
Roland at 100 of 134 hit points (`+0x198`): Heal's list, the menu after it, Exit. `stoned` is a copy
with Roland's status `+0x64` 7: Heal, Stone to Flesh by keys (Down nine, Enter: no question; cured
to status 0, active, 1 hit point), the list again, the menu, Exit. `cures`, `cures2`, `cures3`,
`repair` and `repair2` (part 51b) are saved games of their own (`CURE_FIXTURES`: the members' hit points, status,
effects and drains) that type each of the ten cures, Stone to Flesh and Repair, with the question
answered No and Yes and the Up and Down wraps (`repair2`: Repair of the dead, the gone and the stoned
with the poison, which its cure makes whole, an elf too, and of an animated member, who stays
animated until Raise Dead); each step's RandSeed is the measured one (`CURE_STEPS`,
the draws of each text's animation included). Each step is compared in RGB (the mouse's shield masked,
the pointer's wider arrow at Exit), the 1 KB of variables (at the menu steps but var 0x14, which
eclplay's run has returned from by then), the party's records, RandSeed (the original's against the
table and eclplay's `--state`), and at Exit the effect chains (`--effects`).
The wounded hit points are drawn by the original's colour byte 0x00 (`7825:0737-074b`) on the
window's grey, which `dark_queen.c` writes as `0x80 | fg`: with a black background the Heal screen
differs by 121 pixels.

`dqk_lay.py` (flows `lay`, `lay2` and `temple`, part 51c; in `make dqk-checks`) checks View's Lay and Cure and the temple's View that ends on a key. `lay` and `lay2` are at the camp from main (as `dqk_levels.py`'s learn flows: the seed 0x3039 set there, the screen whole, no masks) from saved game LAY (ROLAND a paladin of 11, TIMASALIN at 30 hit points, CINDER at 20 with 0xb9, ROARK dead, WALKER a human former paladin of 9): View, Lay's picker (Down, Select: the heal and 0x8c), Cure's picker and question (Yes: +0x88 down and 0x6e), with the measured RandSeeds. A bar's message (`177e:153c`) waits about a second with the picker's screen still up, and the game polls the keyboard as it waits: the screen is taken once that wait is over (`dqk_rest.still_text`). `temple` is dqk_shops' block from the same saved game (TIMASALIN with two spells): Escape at Items, Trade's picker, Lay's picker, Drop's coins, Cure's question, Items' "Lose it?" and Spells' list ends View, back to the temple's menu; Items' Exit gives View's menu; an Escape at Drop's or Trade's amount gives the coins again. Result (2026-12-25): all three agree.

`dqk_treasure.py` (flows `won`, `fled`, `lost`, `pool`, `bonus`, `zero`, `negative`, `rest`, `gentle`,
`fledmix`, `lost9`, `enemy`, `enemyout`, `enemyhigh`, `take`, `share`, `gather`, `overload`, `takeall`, `items`, `takeitems` and `takeboth`; in `make dqk-checks`) runs the end of combat with no monsters from the treasure's start: a test block
(`tools/dqkecl.py`) runs LOAD FILES 2 1, COMPARE 1 1 (the flags `= <> < > <= >=` become 01 00 00 00 01
01), SAVE 1 to var 0x2e, the flow's own ops (TREASURE ITEMS for the pool's coins, SAVE 0 to var 0x20),
and COMBAT, from saved game A (`won`, `pool`), or from copies with every member's status 3 (`fled`),
status 2 and inactive (`lost`, `lost9`: var 0x20 set to 9), or changed records (`bonus`: the classes;
`zero` and `negative`: members inactive; `rest` and `gentle`: the statuses 2-5 and hit points, with
none fled, `gentle` with var 0x1d; `fledmix`: fled, the survivors matched to the saved game by name;
`enemy`: member 5 hostile; `enemyout`: member 5 hostile and inactive, var 0x15 set first; `enemyhigh`: its
hostile word 0x0101). The original is trapped in two stages: `2093:0015` (the flags' clear, always
resident) spins at the PRESS KEY before COMBAT; the flow's end is trapped too (`5f07:0987`, COMBAT's
return, which a lost party reaches after its continue prompt), and the
game waits at its first key (the results' bar, or the continue prompt): its screen is compared with
eclplay's last shot there (the keys ran out), the key typed, then the end's trap holds. Each flow's
state where it holds is compared with eclplay's end (`--vars`, `--records`, `--state`, `--screen`): the 1 KB of variables (var 0x2e included), the records (pointers
masked: the experience and may-train with them), the flags, DS:af3f, c7de, c7df, b1da, b7a7, the
share (DS:ae4f) and the pool's coins 4-6, the mode, RandSeed, and the 18 effect ids at DS:631e
(checked against the table). The expected values of each flow (the share, the pool, each member's
experience gained and may-train, as the flow's arithmetic gives) are checked against the original
too, so a mistake in a flow shows. eclplay runs `won`, `fled`, `rest`, `gentle`, `fledmix`, `zero`,
`enemy*` to COMBAT's end; `pool`, `bonus` and `negative` run the treasure menu (`75cc:0e93`) to COMBAT's
end, each wait of the menu compared in turn (the original's screen, variables, records, pool, RandSeed
and the selected record by name). The menu's animation is frozen in the original only: the frame
advance `1bdb:1168` (`incb DS:b20e`) is four nops (`freeze_frame`, checked by its bytes and at each
wait), as eclplay never advances a frame, so the screens are compared exactly, the treasure picture
included, and each wait settles at tolerance 0. `pool`'s steps: the sheet, Escape, Down, Exit's
question, Yes, the question again, No. Its frame check (bug 3): DS:b20e is poked to 2 at the sheet,
Escape redraws the menu, and the menu's entry (`1bdb:1073`) and first pass (`1bdb:113f`) read and draw
frame 2, the first pass's screen settling to the same screen; the frame is then 0 again. eclplay's side
is the repo test (`test_dark_queen_picture_frame_kept`), since it cannot be poked. Detect is typed
(part 51d: `detect`, the casts of 5 and 0x0b); `take`, `share` and `gather` type Take's coins, Share and Pool (the probe's
numbers); `takeitems` (part 21b) types Take's items with TIMASALIN selected by Down (id 80, the Red
Mage's scroll, then id 1: her items and weight, 6, 7 and 8 items at 660, 661 and 671), and `takeboth`
the bar's "OverLoaded" for ROLAND's steel 64000 (nothing taken), then TIMASALIN takes id 80; both run
eclplay with `--mouse` and compare their steps' screens whole: over the list (a control from cell 1, 1)
the game's own cursor at 8, 8 is the sword (2aa6:15e3), which reaches past the corner's mask. `items` (part 21a) types TREASURE ITEMS 0 0 0 5 : 1 0 255
255 80 (the random scrolls drawn from RandSeed 12345): the pool's four items at the menu, the share 266,
and eclplay's `--items` (the pool's items, then each record's, as their file bytes in hex) is compared
with the original's lists (`pool_items`: the 0x3d-byte nodes from DS:b1e7; `member_items`: each record's
list at +8), at each wait and at the end, with each item's 17 bytes at +0x28; `lost` and `lost9` run on to COMBAT's return (`5f07:0987`) and to the adventure's menu after it (`5f07:11f3`, part 52b: it waits there once more, the list empty, as the original's does; the end's screen is taken at that wait).
`lost` leaves the party empty (0736 removes it), and `enemy` leaves DS:c7df set (11b0 removes the
hostile member).
The `pool` flow's 4950 over 6 is 825; `zero` divides by 0 (LDIV@: 0xffffffff, member 0 gains -1);
`negative` divides by -2 (-2475). Saved game A's pool is empty, so `won` awards nothing.

`dqk_bar.py` (half a minute; in `make dqk-checks`) takes the original's screen while a bar
message is up: main's menu, Party and Delete Character with no `.QCH` in the box ("No characters to
delete.", `177e:153c`), the spin written at `177e:1560`, after the lcall `1a62:0046`. The box's black
edges must be at pixels 7 and 200 (rows 187-197) and the text from 8: 1a62:0046 boxes from cell x + 1,
and 177e:153c's x is 0. The port's side is `test_dark_queen.c`'s `test_bar_message_place` (the
screen at the message's wait, `hooks.delay`): eclplay's shots come at key waits, after the bar is
drawn again.

`dqk_art.py` (about 6 seconds; in `make dqk-checks`, row `dqk_art`) is part 55a3's check of the art converter for the EGA and the Tandy, against `DQKAssets/INSTALL.EXE`'s own. DOSBox-X runs the installer's converter (`tools/dosbox/dqkart.py`: a copy of INSTALL.EXE whose main only calls its converter on `C:\DQK\DISK1..3\*.TLB`, and whose progress bar answers "go on") in two boxes side by side, each on a copy of the libraries in its own folder: DQKAssets is only read, and INSTALL.EXE never runs on it. The port's converter (`build/test_ega --convert`) converts each of the 19 libraries; its bytes are compared with the box's EGA file record by record, the nested libraries walked and the id maps compared whole, and its pictures (`build/test_vga --pictures`) with the lines of the box's Tandy file. Left out, on both sides and in no other record: the bytes the original never sets, an EGA 0xd2 record's last 8 bytes and the pad byte of a 0x03 record whose size (12 + R + 4 * D) is odd, which no reader sees. The Tandy file is compared by its pictures, not its bytes: the port writes no Tandy files (the Tandy writer is not ported). The counts are judged too: 2,017 records (id maps included) and 2,002 pictures and palettes, so an empty comparison does not agree. Traps: `CONV.BAD` exists whatever the answer (DOSBox-X makes it before the test; 0 bytes is good); a library the installer cannot convert never returns, so no `CONV.OK` within 60 seconds is the failure; after the converter the box goes on to the game, so it is closed; `Box.start()` returns before the converter is done. Measured (2026-12-26): each box's conversion in 3 to 7 seconds, the check in 6 to 7 seconds. With `alike(a + n)` for `alike(a + n - 1)` in a scratch `src/ega.c`, TITLE, PICA, PICB, SPRIT and FINAL differ in size; with `c.table[0x56] = 6` left out, CPIC differs in 4 records, the first being record 149.

`dqk_camp.py` (about a minute; in `make dqk-checks`) runs the adventure's camp, Encamp (`e`) from
the commands after the same walk to Caergoth's 3D view as `dqk_party.py`, with saved game A's
party on both sides: the camp's menu, View's sheet (`v`) and the menu again (Escape), the adventure
after Exit (Escape), each with the screen in RGB (the mouse's pointer left out) and the variables
0x0001-0x0400; then Encamp, Save to slot C (`s`, `c`), "Exit to DOS? " answered No (`n`) and
Escape, the adventure's screen and variables, and the saved game C: byte for byte, with the far
pointers (the records' and items' and effects' next, the item pointer's high word) left out as
`dqk_create.py` leaves them and the effects' pointer and the 13 slots compared by nil-ness (the
original's slots are its readied items', `dqk_create.original_slots` and `model_slots`). Then
Encamp and Load: after Save and Exit the game is not saved (`5f07:0ba6`), so Load asks "Game not
saved. Load anyway? ", whose screen is compared. The camping picture is left out of the menus'
screens and the question: the original animates it while the menu waits (DS:c2ef above 0, checked
at each menu), so its frame at a shot is the animation's. Then the flow `alt` after Load's
question's No: the Alt menu, Speed (Slower, Exit), Level (Champion), Order (Select, then Down, Place, Exit),
Drop (Yes, Yes) with Exit, and Save to slot D (`s`, `d`, `n`, Escape), each with its screen
and the variables; the saved game D is compared as C is, and the bytes the save pads past the
item table (`604b:3352-3366`, from `DS:c6de`'s heap: the port writes 0) are masked. Magic, Rest,
Fix (`dqk_rest.py`) and Load's yes are not run in that camp; Icon is checked by `dqk_roster.py` (part 51d). All agree (2026-11-03).

`dqk_rest.py` (about half a minute a flow; in `make dqk-checks`, flows `plain`, `day`, `broken`, `stop`, `study`, and part 45c's `timers`, `timers2`, `deaths`, `deaths2`, and part 47a's `fix`, `fixlevels`, `fixbroken`, `fixlate`)
runs the camp's Rest (part 45a) from the same walk and Encamp: saved game A, or with ROLAND and
TIMASALIN hurt (`day`), eclplay's `--seed 3` (`broken`: the 16th tick's roll is 1, so the rest is
interrupted at once). Each step's screen in RGB (the mouse's pointer masked, the camping picture
where it animates), the variables 0x0001-0x0400, the RandSeed, the mode, the party's records (bytes
0x44 on; the pointers in 0-0x43 are not compared, the port holds none) and the effect chains
(`--effects`). `plain`: Rest, Add, Rest (a five-minute rest: the clock, no draw). `day`: Rest, Days,
Add, Rest (288 ticks: the healing, the moons, the 18 rolls). `broken`: Rest, Hours, Add, Add, Rest (the
interrupted rest's text and vectors, then the adventure's screen). `stop`: Rest, Days, Add, Rest and a
key during the rest (`\[x\]`, typed ahead of the rest's first poll), No, another key, Yes: the
question's screen with the rest time line and the clock masked, the clock and moon variables not
compared, the Yes drops the time left. `study` (part 45b): TIMASALIN's three marks (Bless twice, 0xce and 0xcf, and the special
Detect Magic, 0xd0 = 0xbc) from `dqk_modify`, Rest, Mins, Subtract, Rest: a rest of 56 ticks, one short of what the
three need, learns two of them (ticks 51 and 54) and leaves the third marked (it would go at 57), so a spell learned at
the wrong tick shows in the records; then Rest, Rest: the third is learned at tick 51 of the next one. eclplay's
default seed (`STUDY_SEED` None) lets none of the vector's 0x2b 16 rolls interrupt them. Scribing is not in the flow:
Encamp clears the scrolls' marks (`7070:0218`), so they can only be made by Magic's Scribe (46b). It was measured
in the original with the marks written into the items while the camp's menu waited (2026-12-23; the
values are `test_study_scrolls_measured`'s). The RandSeed is copied before Encamp and agrees at every step.
The memory cache's purges are frozen in the box (`dqk_fight_lib.freeze_purges`, below): left alone, each
draws a random(3) at `27fa:0f2c`, 1 to 3 of them at Encamp and 0 to 3 in the interrupted rest, as DS:d9ba
counts them (2026-12-23, every draw's caller logged). The mutants that each made a
flow differ: the rest's clock step at four minutes (`plain`), healing one tick late (`day`), the roll's
boundary (`broken`), Yes not ending the rest (`stop`). All agree (2026-12-23).

Part 47a (`dqk-47a-fix`): the camp's Fix on the fixtures `fix`, `fixlevels`, `fixbroken` and `fixlate` (dead, stoned, blind, poisoned and drained members, spells a day written into the records). `fix`: Fix, then Fix again with nothing to do (the first rest, the cures, the second rest; the healing). `fixlevels`: TIMASALIN selected, then Fix (Restoration of one member's cleric levels, Resurrection of a dead one). `fixbroken`: `fix` with eclplay's `--seed 3`, the first rest interrupted at once. `fixlate`: `fix` with `--seed 16`, the second rest interrupted. Each step's screen, variables, RandSeed, records and effect chains are compared as above. The mutants that each made a flow differ: the green fire's skip removed (`fix`), the walk's pointer step removed (`fixlevels`), and the selected member replaced by the one walked (`fix`). All agree (2026-12-24).

Part 50a's `use` and `scroll` (`dqk_magic.py`, fixtures `use_fixture` and `scroll_fixture`; the items are read from ITEM.DAT and compared at each step, `items=True`). `use` is 13 steps from the camp's menu: ROLAND's Items with Use, Speed (movement 12 to 24), Giant Strength twice (strength 21, the item gone), Extra Healing (100 to 106, charges 3 to 2), the Girdle not readied ("Must be readied"), TIMASALIN's Elixir of Youth (94 to 89), the combat-only Magic Missiles (Yes: its last charge gone), Fireball (No keeps two charges; Yes leaves one), a Javelin (Yes: gone), CINDER's Invisibility and Protection from dragon breath, and the last Fireball charge, then the camp's menu. `scroll` is 6 steps: TIMASALIN's scroll (Cast; the picker: Dispel Magic, the byte cleared), an unread mage's scroll (nothing), a cleric's read scroll (Restoration), Globe (cast with no picker), ROARK's list left (thief 11), and Slow, combat-only (d100 of 62 reads; No keeps it), then the camp's menu. Each Use waits for its text (`say`). The item lists cover the camping picture, so their screens are compared whole; the camp's menu keeps it masked. Both agree at every step (2026-12-24). Mutants: the charge's test (`count > 1` to `> 0`) and the map's 0x3b (to 0x81) each made `use` differ; the heading's redraw (`!used` to `used`) and the cleric's by-scroll skip kept for one scroll (`scroll_rows`) each make `scroll` differ, not `use`, whose lists leave the heading alone. The skip taken away altogether is Cast's and Scribe's lists' (kinds 3 and 6): no step of these two sees it, `test_dark_queen.c` does.

Part 50b's `powers` (`dqk_magic.py`, fixture `power_fixture`, the items compared at each step, `items=True`, seed FA80E98D): six steps from the camp's menu: ROLAND's Girdle readied (strength 23 with the weapon's bonuses), back and on again; TIMASALIN's Ring of Wizardry readied (+0x17d 8, the readied state compared at the menu: the doubled count, which an off path would overwrite with n at the next stop); the ring off, then on again (8); ROARK's Gauntlets (18/99 to 18/100, back); BALTHIR's Eyes stoned (status 7, 0 hit points, no Use on the bar; the picture not compared); and the cursed Eyes readied ("It's Cursed!", still readied). Each step's variables, RandSeed, mode, records, effect chains and items agree with the original's.

`dqk_magic.py` (about a minute a flow; in `make dqk-checks`, flows `memorize`, `view`, `refuse`, `cast`, `heal`,
`command`, `sweep`, `sweep2`, `scribe`, `display`, `raise`, `restore`, `use`, `mighty`, `scroll`, `powers`) runs the
camp's Magic (part 46a) from the same walk and Encamp, each step compared as `dqk_rest.py`'s are (the
screen, the variables, the RandSeed, the mode, the records, the effect chains; the RandSeed copied
before Encamp, the purges frozen). `memorize`: Magic, TIMASALIN (`\v`), Memorize, three spells marked
(Detect Magic, then Bless twice), Escape to "spells OK? ", Keep, and the menus left: the list's rows,
the marks sorted, the table, the marks kept. `view`: a fixture (`dqk_modify`) with ROLAND's one spell
marked only (nothing listed, nothing drawn) and TIMASALIN with 22 bytes memorised (spell 3 twice): the sheet's
Spells as a list "in Memory", then the sheet again, then the camp's menu. `refuse`: a fixture with
TIMASALIN's cleric level 1 a day at 1 and CINDER inactive: a second Bless ignored (the level used up),
Exit at "spells OK? " (the marks dropped), ROLAND's "cannot memorize any spells", and
CINDER's "is in no condition to memorize spells" (two Downs). TIMASALIN's grimoire is longer than its
ten rows, so `memorize` also scrolls it (past the window's end, back inside it with a mark there, pages,
both ends, the first heading), and after Keep Rest (r) in the Magic menu: the rest menu's time is 05:00 (four
marks at level 1: Detect Magic, Bless twice, the scrolled Enlarge; 4 hours and 15 minutes a level), and the rest runs
without an interruption to the Magic menu, and `view` pages through more than 17 rows, the scroll bar compared; the
view's picture is masked only where a step shows no list. In `refuse` the dropped marks leave a 0 before
and after the learned spells, and Memorize again sorts a mark into it. All three agree (2026-12-23). Not
compared: the scroll bar's mouse zones (ported in part 53e: `dqk_list`'s `scroll`).

Part 46c's three (`cast`, `heal`, `command`; about a minute each; the same walk, Encamp first, except `command`). A
fixture (`dqk_modify`): TIMASALIN with eight memorised spells (Bless, Cure Light Wounds twice, Detect Magic, Burning
Hands, Enlarge, Shocking Grasp, Cure Disease) and 30 hit points, ROLAND at 100. `cast`: the Magic menu's list, Bless on
the party, Cure Light Wounds on TIMASALIN (the picker on the caster, Return ignored, Select), the cast's picker left by
Escape with the spell kept, Burning Hands refused ("Can't be cast here...", "Lose it? ": No, then Yes), Detect Magic on
the caster, the list's Escape, the Magic menu and the camp's menu. `heal`: ROLAND at 50, two Heals (0x24) and CINDER's
first node a disease (0xb9): Heal on ROLAND, Heal on CINDER ("is Cured", the disease's death), the list empty ("has no
spells memorized"). `command`: no Encamp; the adventure's command bar, End to TIMASALIN, the commands' Cast: Bless, then
Escape to the 3D view. Each step that opens a picker after a timed message ("casts") waits with `say`, so the picker's
screen is compared with the picker and not with the message. All three agree at each step, three runs each (2026-12-23).
`sweep` and `sweep2` (two minutes each; the fixture `sweep_fixture`, the messages' speed 0) cast 21 more: Cure Light
Wounds on the dead and the stoned, Enlarge, Reduce, Invisibility to Animals (a touch), Spiritual Hammer, Invisibility,
Mirror Image, Cure Disease, Cure Blindness; Remove Curse (a cursed item, then nothing), Haste, Dispel Magic, Fire Shield
(its menu left by Escape, and answered), Stone to Flesh, Mind Blank.
Not compared: the mouse pointer, and the camping picture where no list covers it (it animates there).

Part 46b adds `scribe` and `display`. `scribe`: TIMASALIN with Shield made unknown and six scrolls written into the
items: Shield alone (count 0x64, so used up by it); Detect Magic, Invisibility and Cone of Cold; Read Magic; and three that
are not listed (order 2's, one not yet read, a cleric's). Scribe marks Shield and Invisibility and refuses the others
("already know", "already scribing", "can not scribe"); Exit at "scribe these spells? " clears the marks; made again and
kept, they bring the question first the next time. CINDER (order 2) is shown the order 2 scroll only, BALTHIR (made order 3)
"has no copyable scrolls". The rest is cut to 04:40, 56 ticks: Shield is learned at tick 51 and its scroll removed, which
ends that tick's walk, and Invisibility comes at 52; a walk that went on would bring it at 57, and the flow then DIFFERS (the
RandSeed, the records and the items; tried). The items are compared at every step against eclplay's `--items`
(dqk_treasure's `member_items`). With Invisibility alone marked, 04:25 (53 ticks) ends with no study hours left and nothing
learned in both; it needs 54. `display`: ROLAND has the four effects whose name is empty (20, 3e, 4b, 7e: each is a blank
row, and "<No Spell Effects>" is not said), TIMASALIN all 56 that have one, CINDER 17 that are left out, BALTHIR a mix; the
list is paged through with its scroll bar. Both agree (2026-12-23). Not compared: the texts of the timed messages; the
scroll bar's mouse zones (ported in part 53e: `dqk_list`'s `scroll`).

Part 46d's `raise` (`dqk_magic.py`; about two minutes): a fixture with ROLAND, CINDER and BALTHIR dead (BALTHIR poisoned), ROARK dead and drained (fighter 8 of 9, thief 8 of 10, experience 130,000 of 500,000) and TIMASALIN with eleven memorised spells (Friends, Slow Poison, Strength, Neutralize Poison twice, Raise Dead twice, Restoration three times, Resurrection); eclplay's `--seed 3`. The Magic menu's list casts each row in turn: Friends on TIMASALIN (self), Slow Poison and Strength on BALTHIR and WALKER, Neutralize twice on BALTHIR (the second "is unaffected"), Raise Dead on CINDER (an elf: nothing) and ROLAND, Restoration three times on ROARK, Resurrection on ROARK, then Escape to the camp's menu and the adventure. Each picker's "casts" waits with `say`; the picker screens keep the camping picture (masked). The records, the effect chains, the RandSeed and the variables agree at each step (2026-12-23). Not compared: the mouse pointer. `restore` is Restoration's other cases, seven casts: ROLAND (knight 8 of 11, constitution 17), TIMASALIN twice (cleric and mage 11 of 12, which need the same experience: the mage, then the cleric with the experience before the drain), CINDER (constitution 3 over two classes), BALTHIR (a human who changed class: the old class is taken for a drained one, and he becomes a cleric of 1 with no experience), ROARK (fighter 6 and thief 7 of 8, the same experience again) and WALKER (nothing lost: may-train only).

Part 45c's four (`dqk-45c-tails`, fixtures as `probes/mk45.py`'s `timers`, `timers2` and `deaths`): `timers` (box 1: Rest, Add three times, Rest: 15 minutes) and `timers2` (box 2: Rest, Add, Rest; Rest, Add twice, Rest: 5 then 10 minutes) run the timers that run out in a rest, and `deaths` (Rest, Add twice, Rest: 10 minutes) the rot's death and the green fire. All four AGREE at every step (the screen, the variables, RandSeed, the mode, the records, the effect chains). `timers`: TIMASALIN's 0x3e is added again at 60 (50 left after the rest), BALTHIR's 0x2b at 60 (50 left, strength down by one, re-added last in his chain), ROARK's 0x16 runs from 22 to 4. `timers2`: 0x2c added again at 10 (TIMASALIN from 10 hit points to 9 and 8, which the original's list shows as "19" and "18"), and ROARK's 0x16 runs out in the second rest, the node gone and nothing said while he holds 0x37. `deaths` (WALKER selected first, with Up: the green fire's row draws the name in grey): eclplay's `--seed 21` (the port's RandSeed at the camp's menu is that seed's, copied before Encamp), so WALKER's green fire takes 1 ("takes 1 point of damage", "is turning to green fire!", hit points 2 to 1; the measured case), ROARK "Rots..." then "Dies rots away" (status 8, 0 hit points, inactive, the node gone). `deaths2` (`--seed 1`): the fire takes 2, WALKER goes down ("Goes Down", then "is engulfed by green fire!" with no further draw), the case the scoping did not measure: the original agrees. A mutant (the camp's speed wait removed from the damage) makes `deaths2` DIFFER at its last step's RandSeed (original 1685243156, port 2128560087), so the flow can fail.

`dqk_ecl_text.py` (about a minute and a half for its eight blocks; in `make dqk-checks`)
runs the text, picture and wait opcodes the same way, with `dqk_views.py`'s screens:
each block starts with the jumper's LOAD FILES 2 1 and its SAVEs of the party's square
to 3,3 (ECL 1 at 8025 and 802b), then a PRESS KEY. The original is compared with eclplay
entered at the saved game's square (`--at`, read from the original before the block
runs) at every wait: the whole screen but the pointer, the party's list and, at a wait,
the status line (the original shows what the game drew when the saved game started, and
eclplay draws the status only at a redraw, so the status is compared after CLEAR EXIT),
and the variables 0x100-0x17f. The lamps under the view are compared: eclplay's `--set`
variables are set before its frame (as a saved game's are). Strings are the packed 6-bit
operands `src/ecl.c` unpacks (`text()` in the flow). Its blocks: PRINTCLEAR, PRINT with a
long text that waits at the window's end, numbers (an immediate, a wide word, a
variable), PRINT RETURN and DELAY; JOURNAL in colour 3 and in colour 7; PICTURE none, PIC
A, PIC C and a big picture; the view again after PIC A and after the big picture; PRINT
RETURN at the window's last row; CLEAR BOX between PRINTs, then CLEAR EXIT (compared
after it, the bottom bar left out). All agree (2026-11-02). `list_bar` (2026-12-23): VERTICAL MENU with
eight items in four rows, the shortest scroll bar; agrees. Found and fixed on the way:
JOURNAL's and ASK MENU's colour (`test_adventure`'s `test_dark_queen_journal` and
`test_dark_queen_ask`), the backdrop's square byte and the view's mode test
(`test_dark_queen_view_square` and `test_dark_queen_view_modes`).

`dqk_ecl_flow.py` (a few minutes for its nine blocks; `--only NAME` runs one; in `make
dqk-checks`) runs the block, map and call opcodes the same way, with `dqk_ecl_text.py`'s
start and comparison: CLEARMONSTERS (flow only) and NOTHING (six operands; none), CALL 1,
2, 3 and the other values (the stale high byte of an immediate, `others`), LOAD FILES
with wall sets 0 and 0xff (the screen), MUSIC, and NEWECL into a test block. An original
run whose keys are lost before its block starts (its ECL rests at 0x8000 or 0x8015 with
opcode 0 and never reaches a wait) is retried once; any other failure is not. All nine
agree (2026-11-02).

`dqk_ecl_party.py` (about a minute; in `make dqk-checks`) runs the party opcodes with
the saved game A's six members on both sides: eclplay takes their `.QCH` files in the
saved game's order (`--character`, ROLANDOF, TIMASALI, 'CINDER', BALTHIRN, ROARK'CR,
WALKERKE). The variables block reads each member's race and class (fields 0xad and
0xae, ECL 0x4ae and 0x4af) after LOAD CHARACTER 0, 1, 5 and 0x0a (past the end, the
selection stays), FIND NPC for a member's name and for a name not in the party, and
WHO with End, End, Home and S, which picks the second member (the keys all read: the
pick moves on End and Home too). The screen block runs ADD EP's words for one member and
for the party (the party's ADD EP is 0xffff, so its members may train), and WHO's pick,
at each wait, with the party's list and the pick's bottom bar compared whole (only the
pointer and the status line are left out); its waits take S at the pick (`wait_key`).
Not checked here: ADD EP's experience, which the ECL cannot read (the Dark Queen's
character variables do not reach it), so `test_adventure`'s `test_dark_queen_party`
checks its arithmetic and may-train (+0xcd), the party's list's redraw, the cursor, the
pause's variable and the pick's bar and keys.

To add a block: write it in `dqk_ecl.py`'s `BLOCKS` (a function returning the
`Block` and `expect`, the values it should leave by variable address), and the
flow runs it in both. Its results go in `WINDOW` (0x100-0x17f and 0x29): a block
that changes any other variable is a difference, on either side, so widen
`WINDOW` (for every block) to check more. A block whose last instruction is a
RETURN at depth 0 labels that RETURN `last`; otherwise it ends in its EXIT. A block
may also set `stop` (where its ECL rests, when that is not past its EXIT: NEWECL's
block 2) and `waits` (the count the original must wait); `dqk_ecl_flow.py`'s
`newecl` shows both.

The Dark Queen's first fight (`tools/dosbox/checks/dqk_fight.py`, flows `setup`, `load`, `clear`, `six`, `ground` and the rest below,
in `make dqk-checks`) is a test block of LOAD FILES 4 4, CLEARMONSTERS, a PRESS KEY labelled 'monsters', LOAD
MONSTER 64 x2, a PRESS KEY labelled 'loaded', SETUP MONSTERS, APPROACH and COMBAT, from saved game A, with the
sound off (below). The original's state (`dqk_fight_lib.py`: the records, combat records, combatants,
battlefield, turn, sides, round, mode, the monsters' flag and count, RandSeed) is read at the block's entry,
at 'monsters', at 'loaded' and at the first turn, where the battle's turn routine 5045:078b is made to spin
where it starts (`dqk_fight_lib.trap`). The spin is checked to hold (EB FE in place, the keyboard polls still
over a second), and untrapped the game goes on (the polls move). eclplay starts from a copy of
saved game A (`--load`, its block 1 named in variable 0x16 as the jumper sets it) with `--play`, which
enters the block as Begin Adventuring does (without it the block runs in mode 0), and no `--set`. The
block's variables (1 KB, through the far pointer at DS:b20f, var a at that pointer plus a, as dqk_ecl
reads them) are the save's with 0x16 = 1 at the entry; LOAD FILES 4 4 at 'monsters' sets 0x13 and 0xc6
to 4 in both. eclplay's variables at 'monsters' must equal the original's: `PORT_GAPS` is empty, and the
check asserts the exact set, so a new difference fails. An earlier version read DS:b210 and reported
twelve gaps (LOAD FILES' 0x03, 0x13, 0xc6 and the rest), which were that read's, not the port's. eclplay,
with no key after the entry's, waits at the same 'monsters' PRESS KEY (out of keys there). At the first
turn: turn 1, mode 5, both sides can act, the
monsters appended are exactly the two SHARKMEN, every record has its combat record, the monsters are
combatants on the map, the readings agree (`dqk_fight_lib.consistent`), and the RandSeed is 0x1756582c (11
draws from the seed). The states go to build/dqk-fight/setup.json with the heap pointers masked
(`dqk_fight_lib.portable`: a pointer becomes the index of its record in the list).
Part 27b (dqk-effects-dispatch): every flow that stops at the first turn also compares each record's effect chain (`--effects`, `chains_agree`: id, minutes, value and flag of each node, in order) with the original's (`effect_chains`). The flow `timer` (scope fixture 4) rewrites ROARK's and WALKER's effect nodes and two record bytes in a copy of saved game A (`dqk_modify.modified`: 0x26 and 0x44 added, ROARK's exceptional strength and WALKER's stored intelligence and wisdom) and runs ECL_CLOCK 1 2 between two PRESS KEYs: the chains before and after ten minutes, the records of members 4 and 5 (pointers masked), the stats the removals recompute (ROARK 18/99, WALKER 12 and 16), the clock variables and RandSeed agree with eclplay's.
The round's start (step 4, part 10a): the flows that stop at the first turn (`load`, `encounter` and `field`'s placements, with `--turns`) compare the turn list with the original's (`turns_agree`: each entry's place in the party list and its initiative, in order, after 5045:0447), and every combat block (0x18 bytes: the initiative, the attacks, the movement, may use and may cast) agrees. `setup` checks the first turn is combatant 1 in mode 5 with both sides able to act.
Flow `ground` (step 4, part 4): the same block to the first turn, where the original's screenshot and its battlefield
(`dqk_fight_lib.battlefield`: the view at +2 and +4, the 50 by 25 cells at +9) are read, and the set the battle drew:
DS:ca03 (the wall set, LOAD FILES' second operand) with var 0x22 (`dqk_fight.py`'s `block_vars`), which 59c7:0e70 turns
into DungCom1 (var 0x22 not 0) or WildCom1 (0f14-0f47), asserted to be DUNGCOM 4 here. eclplay's `--ground` draws
that map with that set (`queen_arena.c`, through the game's arena hooks, `--ground-set`), and the 7 by 7 view at 8, 8
must agree pixel for pixel in RGB. Masked: the six cells the combatants stand on (6 x 576 pixels, their icons: parts
11-12) and the 8 by 9 pixels of the mouse pointer at the corner (ALWAYS record 2, hotspot 7, 7, at 8, 8; 5837:0846
hides and shows it around the redraw; not drawn by the port, 72 pixels, 61 of them differ, and nothing else in the
ground does). Compared: 24,696 of the 28,224 ground pixels, 0 differing. DUNGCOM 1-3, 5, 6 and WILDCOM 1, 2, 4 differ on
the same map (on nearly every pixel); the check covers the choice of the set and the palette on set 4 only (the seed's
draws on set 3 and 6: `tests/test_queen_arena.c`).
Flow `load` (`LOADS`: two SHARKMEN and one MINOTAUR, then COMBAT with no SETUP MONSTERS or APPROACH; the
original allows it after LOAD FILES) reads the party list at the first turn (`5045:078b`, after the placement; trapped
once the battle's overlay is in and the block's last key is read; the records and blocks are then made, as
`59c7:0f7b` has run), and eclplay, started as setup's (`--load --play`), stops at the arena's redraw (`--records` and
`--blocks`: the records and the trailer, c6f1, ad6b and the undead count DS:c2ed; each combat block, 0x18 bytes). The original has 19 records (the six and
13 monsters: the SHARKMEN and the MINOTAUR, then ten GORGONs), c6f1 13, ad6b 11 and no undead; the monsters' records agree
whole (pointers masked), and so do the party's (`PARTY_GAPS` is empty: the save's import; with
`--character` four members' records differed), and every combat block agrees (0x18 bytes, the unnamed bytes 0 in both). eclplay's variables at the battle's start agree with the
original's (`PORT_GAPS`). It runs twice, with the entry's difficulty (3) and with difficulty 1 (`--set 27=1`
after the load in eclplay, as the original sets it at the entry), which halves the hostile monsters' hit
points (78 to 39, 107 to 53) and no GORGON's. Flow `clear` (LOAD MONSTER 49 x1, CLEARMONSTERS, LOAD MONSTER
64 x1, COMBAT): the MINOTAUR's slot and record are forgotten, so the original has 17 records, c6f1 11 and ad6b 10
(the SHARKMAN in slot 8, 170e's GORGONs in 9). Flow `six` (six LOAD MONSTERs x1: 64, 49, 41, 37, 36, 64, the ZOMBIE
and the WRAITH undead): 22 records, c6f1 16, ad6b 15 and the undead count 2, with 170e's icon in slot 14 (no icon
slot error; the icons load as they register, CPIC 64 into slot 8). Each run's eclplay transcript has no
error line but the battle's stop. A second fight in one block is not reached: the battle traps the original, and
the port stops at the battle too, so CLEARMONSTERS' undead reset (`75cc:151b`) is checked by `test_monster.c`'s
`test_dark_queen_undead_clear` only.
Flow `encounter` (step 4, parts 6 and 7: LOAD FILES 4 4, CLEARMONSTERS, two SHARKMEN, SETUP MONSTERS with the sprite 82,
distance wanted 16 and the close-up PICA 21, a PRESS KEY, APPROACH, a PRESS KEY, APPROACH, a PRESS KEY (the close-up at
distance 0), PICTURE 0xff, SETUP MONSTERS with the sprite 2 and distance wanted 3, a PRESS KEY, ADD 9 to var 0x37, a PRESS
KEY, COMBAT) waits at each of its five PRESS KEYs ('setup', 'near', 'nearer', 'wall', 'raised'). At each, the original's
1 KB of variables and its screen are read, and eclplay's, started from saved game A with that many keys (`--vars`,
`--screen`), must agree: the variables all (0x37 is the distance, 2, 1 and 0 at the approaches; the open squares at 'wall',
0 here, a wall at once; 9 at 'raised'), and the screen in RGB, all 320 by 200 pixels, except the mouse cursor (the shield at the corner, 16
by 18: the front end draws it, not the screen the port's BMP holds). After the arena's redraw (`59c7:1e99`) var 0x37 is the open
squares in both (COMBAT's lowering of 9), the party and the monsters' records and combat blocks, c6f1, ad6b and the undead count agree as in
`load`, and eclplay stops at the placement. The close-up is one frame (PICA 21), so its screen at distance 0 agrees; PIC 14
is not used: it animates during PRESS KEY (`63ae:0269`), so a settled screen catches a later frame than eclplay's.
Flow `field` (step 4, parts 7 and 9a: the battle's setup, the dungeon builder, and the combat records, `59c7:1dd7` to the placement). For two
party squares, the fixture's (saved game A's, 7, 13, facing 0) and the west edge's (0, 3, 2, written at DS:c9f0 and
eclplay's `--at`): the block as `encounter` gives it to COMBAT, the original trapped at `5045:078b` (the first turn, after the arena's redraw, which follows the placement; the placement's
entry, after the tiles, the dungeon builder and the combat records `59c7:0f7b`), where the 50 by 25 cells, each record's combat block, RandSeed and the mode are read (the original's
spin holds, and the battle is in 3D: var 0x22 set). Four squares: the fixture's, the west edge (0, 3, 2), (12, 12, 0)
(049e's door corner and the 17th column) and (4, 14, 0) (the 17th row, 0285's door again); each catches a mutation the
others do not: 049e's door corner off and its tile 8 -> 9 fail at (12, 12) only, and side_kind on the 16 by 16
bound fails at (12, 12) and (4, 14); the fixture and the west edge agree with each. eclplay's `--field` at its stop (`BATTLE_STOP`: the first turn's menu) must agree: the cells all 1250,
the header's +6, +7, +8 (cursor 0, cursor size 1, see-all 0), and RandSeed as the seed the battle began with: the
original draws nothing past SEED, as eclplay does, because the box freezes the memory cache's purge draw (below). The
purge counters (`PURGE_COUNTERS`, DS:d9ba and DS:da8c, read at SEED and at the trap) are still read and recorded: 0, 9,
9 and 0 at the four squares in the run that froze them (`field1.out`; the west edge 9, 9, 9, 11, 11 in five runs of that square,
the same inputs; the port has no heap). The party list's records agree at the placement, all 18 (pointers
masked, the computer flag +0x18c included: 52db:4dd2 sets it before the placement, and the records are compared whole
in the load flows too). The check also reads that eclplay prints "A battle begins..." once.
The memory cache's purge, frozen in the box only (`dqk_fight_lib.freeze_purges`, called by `dqk_fight.py`'s
`enter` after each flow's block entry, so every fight flow has it). 27fa:05f8 calls 27fa:0f14 while the free memory is
short, and 27fa:025b calls it when its table is full (the 0x30 entries of DS:d9bc); 0f14 adds one to DS:d9ba (argument
0) or DS:da8c, then draws random(3) at 0f2c (lcall 2102:0234, `9a 34 02 02 11` in the file, its segment relocated in the
box), and the `or ax,ax` at 0f32 picks the walk (0: the LRU order, DS:d6ba from its end; else the block numbers from the
top, da80-1 down to 0; both take the first block no handle in DS:d98a refers to). The box replaces the lcall with
`xor ax,ax` and three nops (`31 c0 90 90 90`): AX is 0, the same stack (the argument pushed at 0f2b is popped at 0f31's
`pop cx`), the purge still counts and evicts, and nothing is drawn. The bytes are checked first (push bp at 0f14, the
lcall with its relocated segment, push bp at 2102:0234; BoxError otherwise). Why it is safe: AX is the draw's only
result, read only at 0f32 (later writes of AX come first at 0f3e, 0f6e (cbtw) and 0f70; 0f9a's `mov al,0` is the no-victim
return), and AH is 0 in the draw too (random(3) gives 0..2); the callers read AL only (025b's 0329, 05f8's
062e, each `pop cx; or al,al`), or read BX, CX and DX only after writing them (05f8's 0a46 and 0baf, 0652's 03f7 and 087b), and
2102:0234 clobbers exactly BX, CX and DX (it keeps SI and BP). So the change is a legal outcome of the original's own
draw (0 is one of its three values) and only the victim differs: the victim is a block of the file-read cache (27fa:000d
reads a file into it, through 10d7:26ef with 3Fh; no `mov` of AH 40h, a write, appears in 27fa), which the cache reads
from its file again when it is next used (the reload is 27fa:000d's; the lookup that finds a block missing is not traced). Which block is cached when is the heap's state, which the port does not model, and nothing the check compares
(the cells, the records, the variables, RandSeed) depends on it: the field's 1250 cells and the records agree at all four
squares with the freeze, and the purge counts still vary (0 to 11). Every fight flow checks the draw's five bytes at its
trap (`dqk_fight_lib.frozen_at_trap`: `31 c0 90 90 90`), so a flow with no purge still proves the patch is in place.
Memory settings do not stop the purges: with `memsize=64`, `ems` and `xms` true, or `umb` true (the Box's own
settings are all off), the west edge's purges were 5 to 7 (2026-11-02, probes; umb moves DS:da80 at the battle's call
from 20 to 19, not the purges), and DQK_FULL.EXE makes no EMS call (no INT 67h). The view's
origin (DS:bedb +2, +4) is compared at the stop: it is written after the placement (`1dd7`'s `5837:0aea`, `0b19`).
Every combatant is compared, the entries of size 0 too (`placed` in `dqk_fight.py`: the trap's spin holds with the
count at 2 or more and the party's head set, so a stop taken before the placement is waited out, as the six-loads
flow needs).

Flow `wild` (step 4, part 8: the open ground's builders, `59c7:0e3b`, to the placement). The block is the fight
block with the battle outside 3D: after LOAD FILES it stores var 0x22 0, var 0x1a2 and var 0x33 (`dqkecl.fight`'s
`ground`), the variables 59c7:1dd7 and 0e3b read. Var 0x1a2 is the Abyss's encounter state: the only ECL SAVEs of it
are blocks 64 and 66 (values 0, 1, 2, 4), and 0783 reads it as the index into `DS:5d7b` (the flags, 32 of them) with
no other reader; var 0x33 is the river, read at 086a, and its shipped SAVEs are blocks 3, 5, 30 and 42 (0 or 1). So
the block stores values the game stores, not a saved square's (the overland's map and terrain are not in a saved
game). The rest is the game's own COMBAT: outside 3D, `6c70:01c3` only sets var 0x38 to 2. Two grounds from the same
seed: var 0x1a2 1 (flags 0x18, no river) and 2 (flags 0x11, the river). Each is checked as `field` checks the
dungeon: the original trapped at `59c7:0f7b`, the cells (1250), the header and the records agree with eclplay's
`--field` at the stop, and RandSeed is the original's after its draws past SEED (2502 and 2259: the trees, river and
scatter roll one for one), not SEED as the dungeon's is. The unit test (`test_dark_queen`'s `test_wilderness`) pins the builder with
flags 0x71 and 0x06 from seed 12345 under Dark Queen's generator; `test_monster` runs the flags index (var 0 and 1
differ; 32 stops with COK_ECL_UNDEFINED).

Flow `slots` (step 4, part 11a: the combatants' icons loaded, `dark_queen.c`'s icon table). The fixture's dungeon and
`WILD_GROUNDS[0]` (the open ground), each run as `field` runs it to the placement, and the original's screen read at the side
panel's entry (`177e:085f`, after the turn's cursor is drawn: `5045:0846` calls it after `5045:0827`'s `5837:12f5`; the stop
eclplay makes too, the cursor on). The original's head layers DS:a848 are all 0 (no CHEAD in Dark Queen, `204c:00e5`), its six party
members' records (+0xc4, +0xc5), each combatant 1 to count - 1 (its record, +0x9b, +0x18b, status +0x64, combat facing
+0xa, sx and sy at DS:aeac and DS:aee0 + n, size at DS:c3f1 + 6n + 5), the battle's set (DS:ca03, 4) and the GORGON's
CPIC id (DS:75b8 by var 0x3a). eclplay's run (`--load --play`) writes `--icons` (`slot image hex` a line per slot 0-0x25
and image, `-` when empty) and `--screen`. Checked: each party member's slot holds CBODY +0xc4 and +0xc4 + 0x80; the
SHARKMEN's slot 8 holds CPIC 64 and 192 and 170e's slot 9 the GORGON's CPIC id and +0x80; slots 0x0f-0x25 hold COMSPR
k - 15 and +0x80 (each byte for byte against hlib's records). Then the view (168 by 168 at 8, 8): each combatant drawn
(size > 0, +0x18b or status 10, cell 0-6) has its slot's image 0 decoded, mirrored for facing above 3 and laid at
24x + 8, 24y + 8 over eclplay's screen in the set's and ALWAYS's RGB (scope.md's note), and the result equals the
original's screenshot in the view with only the pointer masked (8, 8, 8, 9). The unit tests (`test_queen_arena`,
`test_monster`, `test_dark_queen`) pin the loader; this flow pins the table against the original's.

Flow `icons` (step 4, part 11b: the combatants' icons drawn). The runs of `slots` (the fixture's dungeon and `WILD_GROUNDS[0]`)
and the dungeon with the party on the west edge's square (0, 3, 2, `FIELD_SQUARES[1]`, where a SHARKMAN, slot 8, stands in the
view at (5, 4) in the original: the answer to Q2, read at DS:aeac and DS:aee0 + n; the fixture's SHARKMEN are at 10 and 8, outside),
each to the same stop (`177e:085f`: the turn's cursor is on in both, which `5045:078b` is not). eclplay's `--screen` (its icons drawn by the port, the combat frame of 20b2:02fa too) must
equal the original's screenshot over the whole 320 by 200 screen in RGB, with only the mouse pointer masked (`dqk_views.POINTER`,
ALWAYS 2 at the corner: 1-16 by 1-16, where the DOSBox pointer's arrow lies at 2-15 by 2-16): 0 pixels. Gated: at least 6
combatants drawn in the view in every run, no combatant at cell 0, 0 (under the pointer's mask), and a monster (CPIC) drawn in the
view in the square's run.

Flow `dispatch` (step 4, part 10b: the first turn's dispatch). The original's turn (`5045:078b`, held) is given back,
and its command menu (`5045:08cf`, the party's dispatch of `cok_combat_act`) is spun in the same copies (EB FE over
its entry, 0x144 on): the state is read where the dispatch starts. DS:ad67, the selected record, is the turn list's
first combatant (57fb:019e), and the records, blocks, combatants, battlefield, turn list and RandSeed (0x1756582c)
are those at the turn. eclplay stops at the command menu (`5045:08cf`, cited: part 22), after the side panel
(`177e:085f`, drawn by `combat_panel`), so its stop is compared with that state (`placement`). The computer's
(`5045:0891`, `5bb8:0000`) is not checked: the first turn is the party's. The menu's whole screen is
compared too (`menu_screen_agrees`: the original's at its wait, 08cf given back and settled for a second, against
eclplay's `--screen` at the menu's stop, the mouse pointer (8, 8, 10, 10) masked: 0 pixels). eclplay's menu line
is `Aim Use Guard Quick@Delay View Speed End`, which the flow checks.

Flow `keys` (step 4, part 22a: the command menu's keys). From the same first menu, End, Guard and Delay are each
typed in their own run (`keys_original`: the menu as `dispatch` reads it, then the key). The original's next
combatant's command menu is trapped at `5045:08cf` (ROARK, the turn list's next entry, in the same copies), and
its state read there: records, blocks, turn list, RandSeed, the variables and the selected record (DS:ad67). The
trap is given back and the menu drawn and settled a second before its screenshot. eclplay runs to the menu (its
menu screen and state, as `placement`) and to the next combatant's menu after the key (BATTLE_STOP, its last
turn line ROARK). Checked: the menu's line; the original's RandSeed past the menu (Guard: one draw, the message's
wait; End and Delay none), its DS:bd2d (End and Guard 2, Delay 1) and DS:ad67 as the turn list's entry for
DS:bd2d; the RandSeed, records, blocks, turn list, variables and the whole screen with the menu given back.
Traps: 078b is given back before 08cf is spun; 08cf is spun only after the key (the keyboard polls held over
4 s of the game's time: `wait_trap`. Until 2026-12-27 it was 0.6 s, less than the game's own timed messages, and `melee`
took such a message for its stop in about one run in three on a busy machine; `dqk_shops` had the same fault, its screens
"settled" while "is raised" still stood, and now wants 2.5 s without a change).

Flow `turns` (step 4, part 27a: dqk-round-end, part 15c). Five E keys from the first menu (settled between them), then
SHARKMAN's computer turn, trapped at `5045:0891` (the computer's dispatch, `COMPUTER`: 078b's copies + 0x106; turn
6). Checked against the original alone: RandSeed 0x1756582c with no draw past the menu, DS:bd2d 6, the sides
[6, 2], DS:bebd, the pending counts (bd4c, ad6e, ad6f), DS:c2d6 NULL, DS:1cb5 0, and the weapon choice (`weapon_original`
to the panel's call, 177e:085f: its draws exact, no event-1 effect, the pattern and target 0 at the entry, `weapon_entry`).
eclplay runs the same keys through the whole turn and stops at ROLAND OF DUST's menu (BATTLE_STOP, after "turn: ROLAND
OF DUST (initiative 3)"); no eclplay state is compared at SHARKMAN's entry, which its stop no longer shows (`melee` compares
that stop whole).

Flow `melee` (step 4, part 15c: `dqk_fight.py`'s `melee`, about a minute). One round of the computer's fight from the
first menu: five E keys (settled between), SHARKMAN 1's turn (the walk, the stuck steps and the pattern 6, its target),
ROLAND OF DUST's menu (trapped at `5045:08cf` after `0891` is given back, sel 57fb:0000), E, SHARKMAN 2's turn and
round 2's first menu (TIMASALIN, 57fb:019e). The original is compared with eclplay's stops after five and after six
E ("out of keys" at the menus): RandSeed 0x48f85199 (21 draws past the first menu's) and 0x473b4bc2 (29 past ROLAND's),
combatant 8 walked from 32, 18 to 28, 16, SHARKMAN 2 at 30, 11 by round 2, every record and combat block (the target
as eclplay writes it, the pattern), the turn lists, the combatants' places (`--field`), the effect chains, and the whole
screen at each menu (the mouse pointer masked; the screen at round 2 is taken once the menu is drawn: the original is
held at `08cf` until then).

Flow `melee-long` (step 4, part 15d: `dqk_fight.py`'s `melee-long`, about 100 s, in the default flows). The fight from the
first menu to round 6's first menu: each party menu trapped at `5045:08cf` with E typed there, each computer turn trapped at
`0891` and given back at once (the choreography of scope.md's measurement: both traps armed in 078b's copies, the trap armed
again before each key). At each round's first menu (DS:bd2d 1, rounds 2 to 6) eclplay's run after 6 * (round - 1) E keys is compared:
RandSeed 0x473b4bc2, 0x03f33312, 0xbd18fe62, 0xd1724551 and 0xad8313c7 (scope.md section 0's table), SHARKMAN 2 (7) and
SHARKMAN 1 (8) at their places, ROLAND OF DUST's hit points (record 0: 134, then 126 after the first strike in round 5), the
selected record (the turn list's first entry by name: TIMASALIN in rounds 2, 3 and 6, BALTHIR in round 4, ROARK in round 5), every record and
combat block, the turn list, the effect chains, the combatants' places (`--field`) and the screen (the mouse pointer
masked). The table's "TIMASALIN hp" is ROLAND's: TIMASALIN (record 1) stays at 61.

Flow `melee-dying` (step 4, part 16b: `dqk_fight.py`'s `melee-dying`, about a minute, in the default flows). The melee-long run with ROLAND OF DUST's hit points set to 1 before COMBAT (`fight_block(DYING_MEMBER)`: LOAD_CHARACTER 0, SAVE 1 into ECL 0x5fd, the field 0x1fc, on both sides). The first computer turn (SHARKMAN 1 at `5045:0891`), ROLAND's menu after it (five E) and each round's first menu, 2 to 6, are compared with eclplay's runs: the chains, RandSeed, records, blocks, turns, the battlefield's cells and occupants, the combatants' places, the bodies (eclplay's `--field` now writes them: part 16b) and the screen. SHARKMAN 1's target is record 2 (`57fb:033c`), not in reach in round 1, so ROLAND keeps his 1 hit point to round 5 and the fixture's first strike (round 5's turn 8) kills him: status word 5, 0 hit points, size 0 and his body on 27, 13 (cell 0x1f) at round 6's first menu.
Flow `alt_q` in `keys` (part 15c): the Alt-Q dispatch (`0891`) and the weapon choice's panel call are checked against
the original alone (`weapon_entry`). Its flight is `altq_missile`'s.

Flow `auto` (parts 18a, 18b2 and 18b3, `make dqk-checks ARGS="--only dqk_fight --flows auto"`, about 1.5 min, not in the default flows): Alt-Q typed at the first turn's menu in the original, and each round's end (`5045:0f6c`) made to spin and read, until the fight's last round: 30 rounds, the round limit (DS:ae4c + 1 >= DS:b45a: DS:b45a is 15 to round 14, 29 at round 15, 30 from 16; the sides are [6, 2] to round 15 and [6, 1] from 16, SHARKMAN 1 having got away). No trap is armed after the last round, and no continue question comes (DS:b7f3 stays 1, the sides [6, 1] at the round limit): the first key wait is the results' (18b3), read as `won`'s E (mode 6, the flags, standing, fled, monsters, out, b7a7, share, the pool's coins, the six records, the 1 KB of variables), and Return gives the adventure menu (mode 4, RandSeed unchanged), read the same way. Each reads its screen (the results' with the mouse pointer and the bar masked, the menu's with the pointer masked). eclplay's `--combat auto` run stops at the results' wait (`(out of keys in block 1 at 8030)`, with `--state`, `--records`, `--screen` there), and the same run with one more Return at the menu (`8031`); a fight past 40 rounds fails. Each round's screen is read flipped: `flip_continue` runs the original's page flip (`19a4:06d3`) at the spin, through a trampoline in the hook TSR's PSP command tail, and gives the routine back. The unflipped screen is out of date where the last turn's redraw is on the back page (DS:1cb5 set at 23 of the 30 ends; the screens of rounds 20 and 23 differ by 343 px unflipped, ROLAND's cursor box). eclplay runs the block three times, Alt-Q typed (`\r\r\@Q`), `--combat auto` (`\r\r`) and that with one more Return, and the first two must write the same 30 rounds' files (screens, records, blocks, field, turns). Each round's records (pointers masked), combat blocks (block +0x15, the fleeing byte: 1 for SHARKMAN 2 from round 16), turn list, combatants, battlefield, RandSeed and screen (MENU_POINTER masked) agree with the original's. A hold is taken as the round's end only where `5045:059d`'s loop can have left (the entry at DS:bd2d NULL, a side gone or DS:ae4c >= DS:b45a) and a second hold sees RandSeed and DS:bd2d unmoved: the keyboard polls also stand still for more than 0.6 s inside a turn (round 2's turn 4, SHARKMAN 1's), the spin not yet reached. The strict wait refused 41 holds in the run that measured them (47-48 in the scope's three runs); none of them was a round's end. The Quick check (`keys`) now runs past the hand-on: eclplay plays c's computer turn and waits at the next menu.

Flow `altq_missile` (part 15c, `make dqk-checks ARGS="--only dqk_fight --flows altq_missile"`, about a minute: 0.4 min in the last run): Alt-Q's
first missile flight. The original runs from the first menu with `\@Q` typed there, and its entry's trap is EB FE in the
copies of `52db:2888` in overlay 0 (`arm`; the root image has none); the wait holds when the spin does and RandSeed does
not move over a second, twice (the computer's turns run with no key wait). Then the flight's strike: `148f:077f`
(`mov al, 0x69`, event 4 on the attacker, in the root image, so its trap holds; `78e4:1aa2` is not trapped, overlay 9 is
loaded by that call), where the entry's trap is given back first. eclplay's run with the same keys stops at the strike
(`effect 0x69 (dqk 78e4:1aa2)`: since part 18b1 ported 0x69, a check build cites it unported again, `missile_eclplay`,
so the port stops where it first runs, before its handler), and its state there is compared: RandSeed 1039 draws past
the menu at the entry (`52db:2888`, 0x484d403f; 1034 past the panel call), 1044 at the strike (the flight's three frames, 148f:1771's d20 and
148f:199e's die), every record and combat block, the turn list, the combatants (`--field`), the selected record
(`57fb:04da`), and the whole screen with the menu's pointer masked (the flight's restore is in it). Earlier runs that
trapped `box.from_ghidra(0x52db, 0x2888)` hit no code (that maps only the root image), and their 72 and 202 draws were
moments of the computer's turns, not a flight.

Flow `round` (part 27a). Fixture 1: var 0x2e is 2 at the entry (before set_seed; `--set 2e=2` in eclplay); five E
keys, the state before the sixth, then the sixth key with 0891 and 08cf both armed: round 2's first menu (CINDER,
DS:bd2d 1, `08cf`'s copies). Checked: the records, blocks, turn list of round 2, RandSeed 0x427245c1, the whole
variables (var 6 0 -> 1: one minute; DS:ae4c 1), the sides [6, 2], the pending counts and DS:bebd, and the screen
after the menu is given back.

Flow `won` (part 27a: the battle's end, `dqk-round-end`). Fixture 2: the setup's end is trapped at
`148f:0512` (the 'loaded' PRESS KEY; a spin that the setup's pass reaches, 59c7:1eb9's event 8). Each SHARKMAN
is made to have 6 hit points and no action (+0x64, +0x18b), DS:b7f3 is 0 and var 0x2e 1 (so 135c's clear shows).
Then `2093:0015` (the flags' clear) is trapped, then `75cc:0723` and `0736`, and `75cc:0e93` (the treasure menu,
after the results' key) with `5f07:0987`. Checked at `2093:0015`: var 0x2e is 0, the sides [6, 0], DS:c6ed is
1d99:0fd1 (its segment is the map's load in the box: the pointer is only checked to name offset 0fd1, not the
segment's bytes), DS:c2d6 NULL. The records' effect chains are kept from 2093 to the treasure menu (the party's six;
none 0xb0, 0xd0 or 0x0b). At the treasure menu: mode 6, the flags 1 0 0 0 0 0, standing 1, fled 0, monsters 1, out 0,
b7a7 0, share 1336, pool 8 0 0, RandSeed 0x3039 (the won path draws nothing). eclplay's `--combat won` run to the
results' key wait (its screen, the mouse pointer and the bar masked: RETURN's cell blinks) and to the treasure menu
(`--state`, `--records`, the variables, the screen) agrees with them.

Flow `drop` (part 21c: a defeated monster's items go to the pool, `dqk_fight.py`'s `drop`, `make dqk-checks
ARGS="--only dqk_fight --flows drop"`, about 30 s, in the default flows). Won's run with THENOL WIZARD x2 (MONCHA 41: a
readied dagger and 20 darts each; the copy's list is reversed) in place of SHARKMAN, to the results' key wait, the
treasure menu, then Take's bar (`t`), its item list (`i`), ROLAND's Return on the darts, Escape and Exit's question
(`e`). The original's pool at the menu is 32 6 0 and the four items, head first; RandSeed 0x3039 at each wait; the
darts go to ROLAND (5 items, weight 910 to 1010). eclplay runs `--combat won --mouse --items` with the keys so far, and
`--shots` (the screen where the keys ran out: list_menu clears its controls on that exit, so `--screen` would miss the
sword cursor over the list): each screen agrees whole with the original's (the sword over the list, the pointer's corner
masked at the end only), and so do the variables, the records (pointers masked), the coins, RandSeed, the share and
the pool's and each record's items.

Flow `walk` (`make dqk-checks ARGS="--only dqk_fight --flows walk"`, about a minute): `tests/test_dark_queen.py`'s
`test_first_fight` in the original, the shipped ECL (no test block): the start menu, Load's saved game A (plta),
Begin, block 4's texts to Caergoth and the steps to the dragons (`TO_FIGHT`), THEY ATTACK!'s Return, the first
turn's menu (`5045:08cf`, `menu_from_turn`: to_menu's traps), End, the next turn's menu (`arm`). The original's
RandSeed at the start comes from its title's cycles, not eclplay's, so it is set at the start menu to eclplay's
there (0x3e6298eb: the title's seven random(8) from 0), and eclplay runs as `--load --play --seed 1046649067`
(`test_load_and_play` holds it equal to the `--start-menu` route; the two routes' turn lists are checked equal
too). Load draws nothing in the original. Begin's copy protection draws two in both (`65cc:00cb` random(20), the
entry; `00d8` random(3), the word; the redraw while the entry's word byte at DS:6dd2 + 0x14 entry + 5 is 0xff never
fires in the shipped table, so the port does not port it), so RandSeed is not set again: it is eclplay's at block
4's first text (`81bc`, asserted exact, still while it waits), and from there it agrees draw for draw: RandSeed at
THEY ATTACK!'s wait (`8c0e`, after the texts' delays and the steps: 1850 draws), the turn list (5045:0447: each
entry's record and initiative, all 19) and RandSeed at the first menu (TIMASALIN, initiative 7, DS:bd2d 1, the
selected record the first) and after End ('CINDER', initiative 7, the entry 1 at initiative 0 by then).

The tail's screen is the original's after its own page flip: 078b's tail redraw of the cell (`5837:025d`: the
ground by `172c` through `19a4:0515`, whose begin, `19a4:05ee`, copies the front page to the back, `22b7:0849`, and
draws to the back, `22b7:0c21(0)`, DS:1cb5 set; then the icon by `204c:030f`) is not shown until the next flip
(`19a4:06d3`, `22b7:0a0b`), before the game's next wait. At 066a the shown page still has the menu's cursor box
(356 pixels, the 24 by 24 cell at (104, 80)). So the flow checks DS:1cb5 is 1 there, then runs the flip at the spin
(`dqk_fight_lib.flip`: lcall `19a4:06d3` over the trapped lcall, then EB FE 5 bytes on, written paused; DS:1cb5
0 after it), and takes the screenshot after it. That is what eclplay's one screen holds, as at every wait.

The same flow runs the command menu's four commands (step 4, part 22b; `command_original`, `command_port`,
`commands`), each from the same first menu: Quick (Q) trapped at `5045:0a56` (the lcall to the computer's turn),
Alt-Q (`\@Q`) at the computer's dispatch `5045:0891` and flipped as above, Alt-M (`\@M`) and Speed (S, F, E) trapped at
`5045:0cd7` (the menu built again), the menu's wait screen taken once the trap is given back. Eclplay's stops are
the computer's turn (`5bb8:0000`), Alt-Q's missile flight (its strike, `148f:077f`: see `altq_missile`) and the keys running out at the menu or the speed bar.
Checked against the original: the RandSeed draws past the menu (Quick, Alt-Q and Alt-M one; Speed none), the
records' COMPUTER byte (Quick: record 1 only; Alt-Q: all eight, the monsters too), the combat blocks (record 1's
initiative 9 after Quick, 0x13 after Alt-Q), the turn list, DS:bd2d (1 after Quick and after Alt-Q), DS:b1cb
(0 to 1 with Alt-M, eclplay's "magic on" once and the menu built twice), var 0x12 (4 at the menu and on the speed
bar, 3 after F and after E) and the screens: the speed bar after S and after F with the mouse pointer masked
(`dqk_views.POINTER`), the others with the menu's pointer masked (Alt-Q's is compared at the strike: see `altq_missile`). Bandage and Yell have their runs
below; the mouse areas have theirs in the `mouse` flow.

Two more runs (step 4, part 22b's leftovers; `commands` after the four above). `altx` is `command_original`'s
Alt-X (`\@X`) trapped at `5045:0cd7`, as Alt-M: the box has no "Gem" argument, so the original answers
"That doesn't work" (`177e:153c`, one draw), the menu is built again and its screen is the check. Eclplay's run
says "That doesn't work", builds the menu twice and ends at the menu. The gods (with the Helm) have no run: the
box runs without "Gem", and the repo test (`test_alt_x`) checks them. `bandage` is a run on a patched saved
game: `dqk_modify.modified({}, {0: {0x64: 5}})` makes ROLAND (member 0) dying, so TIMASALIN's first menu has
Bandage; B is typed there (`keys_original` with `data`, the box's `SAVE/SAVGAMA.QSV`), the original is trapped at
the next combatant's menu (`5045:08cf`), and eclplay runs from the same saved game (`saved_entry` with the same
bytes). Checked: the first menu's text and placement, member 0 at status word 4 at the stop, the state there
(records, blocks, turns, RandSeed one draw past the menu: the say's wait), eclplay's "is bandaged" logged, and the
screen at the next menu (the pointer masked). `make dqk-checks ARGS="--only dqk_fight"` runs both as the rest.

`yell` (`yell_check`, last in `commands`) is E at TIMASALIN's and at ROARK's menus (each as `turns`: the menu trapped at
`5045:08cf`, the key, the trap held, given back, settled), then Y at WALKER KEYS' menu (a kender: the built text "Aim Use
Guard Quick@Delay Yell View Speed End" in the original's memory, searched, and eclplay's menu line), the next menu (BALTHIR
NOMOON's) trapped. Checked: RandSeed two draws past WALKER's menu (both SHARKMEN's saves, made), no record with 0x8c
(the chains agree with eclplay's `--effects`), DS:b45b (the yelled record) is WALKER's record, the records, blocks, turns
and variables at the stop, and the screen once given back (the pointer masked). eclplay's run is "EEY" from the first
menu. A failed save (its flash, a stop) and "is Unaffected" have no run: the repo tests (`test_yell`) check them.
The yell run also checks that the two Ends before Y (TIMASALIN's and ROARK's) draw nothing: RandSeed at WALKER's menu
is the first menu's.

`mouse` (`mouse_check`, last in `main`'s flows) is the command menu's mouse areas (`1bdb:1595`'s, with the mouse on,
which the box gives with `sdl.mouse_emulation=always`, as eclplay's `--mouse` does). The box reaches TIMASALIN's
menu (`to_menu`), and the pointer moves (`MouseBox.point`, xdotool) to a spot in each of the eight areas round her cell
(3, 4 on the view), then to the cell and to the gap above it (no area). At each spot the whole screen (nothing masked:
the game draws its cursor, whose shape is the area's) is compared with eclplay's `--mouse` run to the spot: its keys
`\r\r\mX,Y,0.\e` (the pointer's move, then an Escape, which leaves the menu waiting, its last shot taken after the
move). Space typed at the menu enters `1595` again (the menu takes it and goes on: its controls are kept, and the
type-7 control at `1810` answers with the same 0x20). Then the pointer is on area 4 and clicked: the original's
Move routine (5045:1099) is trapped where the turn's copies start (`arm`) and reached; the trap given back, the Move
menu ("MOVE/ATTACK, MOVE LEFT = 10", TIMASALIN at 27, 12) is drawn and waits, and the whole screen is compared with
eclplay's `--mouse` run to the click, whose last shot is that menu (the keys run out there); `code: 0x87` is logged.

`move` (`move`, after `mouse` in `main`'s flows; its originals `move_original`, `move_wild_original` and
`move_ally_original`) is Move with the keys (part 23). Three runs, each against eclplay's run of the same keys. The dungeon's `\>U`, then `\>\>D` (Right, Undo,
Right, Right into the wall, Done): the command menu's build (`5045:0cd7`) is trapped for the Undo's (the first), given
back, and re-armed for Done's; the state there agrees (RandSeed 23057a5d, one draw: the wall's message; TIMASALIN's facing
2 and movement 0x16 in her block; the combatants, the records, blocks and turn list), and the menu's screen after it
agrees. The wild's `\#51` three times, then `\v` (the diagonals, then Down into SHARKMAN 2): the melee's turn tail
(`5045:066a`) is reached (four draws, RandSeed 1ad549da, BALTHIR's block 000001000001000000010408000000000000000000000001),
and the next combatant's menu (`5045:08cf`, record 57fb:0816, armed before the tail's spin is given back: after the
release the overlay's copies can move) agrees with eclplay's stop there. The dungeon's `\>\v` (Right, then Down into
ROARK): the "ATTACK ALLY?" screen is compared with eclplay's last shot (the shield cursor at the corner masked).

`aim` (`aim`, after `move` in `main`'s flows; its originals `aim_screen_original` and `aim_exit_original`) is Aim with the keys (part 24a). The dungeon's `A` (self only): the Aim menu's whole screen after it is compared with eclplay's last shot ("AIM: RANGE = 0" on row 23, NEXT PREV MANUAL CENTER EXIT; the shield cursor at the corner masked). `AE`: the command menu's build (`5045:0cd7`) is trapped after Exit and its state agrees with eclplay's stop, the RandSeed unchanged (no draws), and the menu's screen agrees. The open ground's (`wild_block(1, 0)`) `AN`: the screen with SHARKMAN 2 shown ("AIM: RANGE = 5", the view on her) agrees; `ANPN` holds the RandSeed at the menu's (ce7f005e); `ANPNE` gives the menu after Exit, agreeing as the dungeon's. 17 checks. Part 24b adds Aim's Target on the open ground (`aim_target_check`): Move's three steps, Done, `A`, `N` (the screen with TARGET listed) agree; `T` is the strike, whose turn tail (4 draws past the menu, RandSeed `1ad549da`, BALTHIR's block) and the next combatant's menu (records, blocks, turn list, RandSeed, screen) agree with eclplay's. The carry-over, Move into ROARK and `Y` (`ally_yes_check`), is Move's, not Aim's (Aim's list has no one of her side): the original's var 0x36 is 1 at the tail, and eclplay's is 1 at its stop. The attack's effect 0x2f (ROARK's, `78e4:09b2`, ported in part 34a) runs on to the next command menu (out of keys), where the state (RandSeed `6e21bac8`, records, blocks, turn list) agrees with the original's next menu (`command_state`). 34 checks. Part 25 adds Aim's Manual (`manual_check`, 23 checks): `AM` on the dungeon (the Manual menu on TIMASALIN's own cell, CENTER EXIT) and `AM` then Right (the cell east) agree; `AM`, Right, `ECE` (Manual's Exit to Aim, Aim's Center: her view's origin 0x19, 0x0a with the cursor off, the command menu after Exit with no draws, the records, blocks, turn list, RandSeed and screen) agree with eclplay's stop. On the open ground `ANNPM` (SHARKMAN 2 under the cursor: CENTER EXIT at range 5 against 1) and `ANNPM` then Escape (Aim again) agree. Move's three steps, Done, `A`, `M` and one Down (TARGET listed) agree; `T` is Manual's Target, the strike, whose tail (4 draws, RandSeed `1ad549da`, BALTHIR's block), the next combatant's menu and its screen agree with eclplay's. 57 checks in all.
`turn` (`turn`, after `aim` in `main`'s flows; `turn_original`, `altq_original`, `turn_altq`) is Turn Undead (part 26). ZOMBIES (`wild_block(1, 0)` with monster 37, COUNT 2): BALTHIR's `T` (a cleric of level 10; ZOMBIE 2 destroyed, ZOMBIE 1 out of sight) and the original's next combatant's command menu (`5045:08cf`, reached once End is done) agree with eclplay's stop there: RandSeed 13 draws past the menu, one ZOMBIE at status 8 and inactive, DS:bd2e 1, DS:bd2d 2, every record and combat block, the turn list and the screen. ZOMBIE-DUNGEON (`fight_block(monster=37)`): TIMASALIN's `T`, "Nothing Happens..." (3 draws), the same agreement with nothing destroyed. Alt-Q at BALTHIR's menu: her computer turn, read at its tail (`5045:066a`, after her dispatch `5045:0891` and Alt-Q's wait: one draw): 16 draws past the menu, ZOMBIE 2 destroyed, DS:bd2e 1, against eclplay's second turn mark (`round.c`'s turn mark, `turn_eclplay`, the rounds' writers: the state after each turn's tail). The holds are 4 s of game time (`TURN_HOLD`): a message's wait stops the keyboard polls as a spin does, so the 0.6 s hold of `wait_trap` is too short here. After T the tail trap (`5045:066a`) holds before End (`0b29`), which is why the next menu is read. 28 checks.

`cast` (`cast`, last in `main`'s flows; `cast_original`, `cast_traps`, `cast_key`, `cast_screen`, `cast_hurt`) is Cast (part 28c: `52db:2543`, `849a:145b`, `52db:1f78`, `849a:21b5`, `queen_cast.c`) on the open ground (`wild_block(1, 0)`: two SHARKMEN) with BALTHIR's memorised bytes set by `dqk_modify.modified` (CLW at +0xce, MM at +0xcf; CAST-HURT also his hit points, 0x32 of 106). Three original runs, each key typed alone and waited for: the list (C, Escape: the menu again, no draw; C, Down, C: the Aim, one draw, row 23 "Spell:Magic Missile", N, then T: the tail, 19 draws counted from his menu, SHARKMAN 2 at 0x4b, the next menu WALKER KEYS at 57fb:0816); CLW (C, C: "Begins Casting", his turn ends at WALKER's menu, two draws; E, WALKER's End: his pending cast at its Aim, three draws; T: the tail at six draws, hit points 0x32 to 0x3d, +0xce 0x83); and the abort (C, C, E, E: "Abort Spell" Yes and No; Y: "Spell Aborted" and the tail at four draws, +0xce 0x83). `cast_traps` arms the next trap before the one before it is given back, so the game cannot run past the next stop; a trap in a flight is read once RandSeed has settled (`wait_seed`), as a flight polls no key. eclplay runs the same keys to its stops: the list, the Aim and the question screens agree (the shield at the corner masked), the records, blocks, turn lists and RandSeed agree at each stop, and its turn marks (`turn_port`'s 01 to 03: the first turn's tail, WALKER's, the third's) agree with the original's tails. The message "Spell Aborted" is checked on eclplay's side only (its `message:` line): the original's bar is already clear at the tail's trap, so no original screen shows it.

`cast_auto` (`cast_auto`, after `cast` in `main`'s flows; `cast_auto_original`) is Cast's computer turn (part 29a: `5bb8:0306`, `5bb8:0170`, `queen_ai.c`; part 29b: the computer's aim, `queen_cast.c`) on the same CAST fixture (CLW and MM memorised, the open ground): Alt-M at BALTHIR's menu (the magic on, one draw, the menu again), then Alt-Q (her computer turn: her dispatch at `5045:0891` with two draws past the menu, then the spell choice, which picks MM: its d100 and d5, the cast at once, the announce, the pick of MM's target by the computer's aim and the flight). The original is trapped at the turn's tail (`5045:066a`, once loaded and RandSeed settled: 25 draws past the menu, RandSeed 0x28390bdf, MM's target SHARKMAN 2 (hit points 0x4e to 0x49), the spell cell 32,18, DS:c6f4 1, BALTHIR's +0xcf 0x8f); the trap is then given back and the fight runs to its end (438 draws past the menu, RandSeed 0xadd80f40, both SHARKMEN status 5). eclplay runs the same keys with the turn marks (`turn_port`): its mark 02 (BALTHIR's computer turn's tail; 01 is the turn Alt-Q gives back) agrees with the original's tail (RandSeed, records, combat blocks, turn list; SHARKMAN 2 at 0x49, BALTHIR's +0xcf 0x8f), so the computer's aim and the cast are compared there; eclplay runs on through SHARKMAN's turn (effect 0x2f, ROARK's, ported in part 34a: `78e4:09b2`) to the fight's end, as the original does with no more keys, and stops out of keys in block 1 after it: its fight ends at the original's RandSeed (its `combat: seed` line and its stop, 0xadd80f40) with both SHARKMEN status 5, and BALTHIR's +0xcf is still 0x8f. Run it with `make dqk-checks ARGS="--only dqk_fight --flows cast_auto"`.

`cast_auto_area` (`cast_auto_area`, after `cast_auto` in `main`'s flows; `cast_auto_original` with `to_end` clear) is Cast's computer area cast (part 31f: `5bb8:0306`'s choice, `52db:2543`, the computer's area aim `52db:48aa`, the flight and the burst, carry-over C3: the handler reads the caster's level through vm.character, set by the computer's cast) on the fixture of `cast_auto` with BALTHIR memorising Delayed Blast Fireball (+0xce 0x73, his other byte clear, `dbf_save`): Alt-M at his menu (one draw, eb831397), Alt-Q (her computer turn: the dispatch's two draws, d9491fd4; then the choice, the aim and the flight). The original is trapped at the turn's tail (`5045:066a`, RandSeed settled): 171 draws past the menu (RandSeed 7ddc25dd), the burst's cell 35, 12, DS:c6f4 1 (one target: SHARKMAN 1, record 6, hit points 0x4e to 0x45), BALTHIR's +0xce 0xf3 (the spell forgotten). The original's run stops there (no fight to its end, unlike `cast_auto`). eclplay runs the same keys with the turn marks: its mark 02 agrees with the original's tail on RandSeed, records, combat blocks, turn list and effect chains, and its tail has SHARKMAN 1 at 0x45 and +0xce 0xf3. eclplay then runs on past the burst (ROARK's effect 0x1a, `7e76:01c7`, ported in part 34a) to its stop out of keys; the stop is printed, not checked. Run it with `make dqk-checks ARGS="--only dqk_fight --flows cast_auto_area"`.

`band_a1` (`band_a1`, after `cast_auto` in `main`'s flows; `band_a1_run`) is the plain apply (part 30a1b) on the Silence fixture (`silence_save`): BALTHIR memorises Silence (+0xce 0x19) and nothing else, on the open ground with the WILD block. C, C (Begins Casting: his turn ends at WALKER's menu, 2 draws past the menu), E (WALKER's End: his pending Silence at its Aim, 3 draws), N (SHARKMAN 2 under the cursor, no draw), then T: the tail (17 draws past the menu, RandSeed 0xf79afec7: the flight's 12, SHARKMAN 2's saving throw (saved: no effect chain, "is Unaffected"), the say's wait). At the tail DS:c6f4 is 1, the cell 32,18, BALTHIR's +0xce 0x99 (Silence forgotten) and his facing 3. eclplay runs the same keys: the Aim's screen (row 23 "Spell:Silence") is compared, and its turn mark 03 (the tail) agrees with the original's on RandSeed, records, combat blocks, effect chains (`.effects`, now written with each round and turn mark) and the turn list. The say's own screen ("is Unaffected") is not compared (no trap at the say). Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_a1"`.

`band_a2` (`band_a2`, after `band_a1` in `main`'s flows; `band_a2_shock`, `band_a2_clw`, `shock_run`) is the one-target damage and the heals (part 30b) on the open ground (the WILD block). Shocking Grasp on herself: BALTHIR memorises it alone (+0xce 0x14); C, C (the Aim at once, one draw), then T: the touch's hit roll misses (no text, no damage), and the tail is 3 draws past his menu (RandSeed 0x8a1edda5), his hit points stay 0x6a, +0xce 0x94 and he faces 0. The druid's Cure Light Wounds (0x62) at CAST-HURT's 0x32 (+0xce 0x62): C, C (Begins Casting: WALKER's menu, 2 draws), E (WALKER's End: his pending Aim, 3 draws), then T: the tail at 5 draws (RandSeed 0xb1457e83: the heal's d8 and the say's wait), the heal of 4 (0x32 to 0x36, "is partially healed"), +0xce 0xe2. eclplay runs the same keys to its stops: its Aim, its turn mark 01 (Shocking Grasp's tail) and its turn mark 03 (the druid's CLW's tail) agree with the original's on RandSeed, records, combat blocks, turn lists and effect chains, and its hit points and bytes at the tails agree. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_a2"`.

`band_a3` (`band_a3`, after `band_a1` in `main`'s flows; `band_a3_run`, `band_a3_spell`) is band a3's spells on BALTHIR's own turn (part 30c): one spell memorised at +0xce (his other byte clear), cast at once (kind 0, time 0: C, C, the list's first spell, no Aim), then the tail (5045:066a). Detect Magic (0x05: effect 5 for 10 minutes with value 10, his racial 0x5f runs at event 9 (a0)) and Mirror Image (0x20: effect 0x1c for 4 minutes with value d4 << 5 | 2, the d4 drawn first). The original's RandSeed at the tail: 22 draws past the menu (0xa1c0cee0) for Detect Magic, 23 (0x78f34661) for Mirror Image, the one draw more its d4; the new node and his memorised byte forgotten (+0xce 0x85, 0xa0) are checked on the original. eclplay's turn mark 01 (the tail) agrees with the original's on RandSeed, records, combat blocks, the turn list and the effect chains (the new node's value included). Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_a3"`.

`band_b1` (`band_b1`, after `band_a3` in `main`'s flows; `band_b1_run`, `dbf_save`) is the flight's picture and bursts (part 31a), run on to the turn's tail by part 31b: Delayed Blast Fireball (0x73) memorised at +0xce (his other byte clear), C, C (the Aim at once: one draw, RandSeed eb831397), N (SHARKMAN 2 under the cursor, no draw), then T, to the tail (5045:066a). The original's tail: 119 draws past the menu (RandSeed ad10be81), SHARKMAN 2 at 0x4e -> 0x4b, the byte forgotten (+0xce 0xf3), BALTHIR facing 3. eclplay's turn mark 01 agrees with the original's on RandSeed, records, blocks, turn list and effect chains. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_b1"`.
`band_b2` (`band_b2`, after `band_b1` in `main`'s flows; `band_b2_ice`, `band_b2_flame`, `ice_save`, `flame_save`, `cast_run_flame`, `mark_of_seed`) is band b2's damage (part 31b): Ice Storm (0x57 at +0xce, time 1: CLW's keys, C, C, E, then T on his own cell) and Flame Strike (0x4a, time 2: C, C, E, E, N, then T on SHARKMAN 2). The original's Ice Storm tail is 124 draws past the menu (RandSeed 379f92a2), the four listed targets each 20 hit points down (BALTHIR, WALKER, TIMASALIN, ROLAND), the byte forgotten (+0xce 0xd7), facing 0; its Flame Strike tail is 32 draws past the menu (2bdca33e), SHARKMAN 2 0x4e -> 0x40 (6d8 halved by his save), the byte forgotten (+0xce 0xca), and at WALKER's menu 3 draws (8a1edda5). eclplay's turn mark 03 (Ice Storm) and mark 05 (Flame Strike, found by its RandSeed) agree with the original's tails on RandSeed, records, blocks, turn list and effect chains. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_b2"`.

`band_b3` (`band_b3`, after `band_b2` in `main`'s flows; `band_b3`, `lightning_save`, `cast_run_lightning`, `BAND_B3_*`) is Lightning Bolt (part 31d): BALTHIR memorises it alone (+0xce 0x33, time 1), then C, C (WALKER's menu, 2 draws, RandSeed d9491fd4: the picks draw nothing), E (his pending Aim, 3 draws, 8a1edda5), N (SHARKMAN 2 under the cursor, no draw), then T: the tail (5045:066a). The original's tail is 38 draws past the menu (RandSeed a31f31d0): the level's d6 first, then the bolt's one hit on SHARKMAN 2 (2d6 = 12, not saved, 0x4e -> 0x42), the bolt walking on south-east off the map with no one else in line; BALTHIR's byte forgotten (+0xce 0xb3), facing 3. eclplay's turn mark 03 (the tail) agrees with the original's on RandSeed, records, blocks, turn list and effect chains. The 849a:21b5 point the scope measured (15 draws, e3a9db89) is not trapped here. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_b3"`.

`band_b4` (`band_b4`, after `band_b3` in `main`'s flows; `cone_save`; its keys are `band_a1_run`'s) is the cone (part 31c): Cone of Cold (0x5c) memorised at +0xce with BALTHIR's class 5 level poked to 9 (+0xaa 9: the mage level, a cone of length 5; no draw changes before the Aim), C, C (Begins Casting: WALKER's menu, 2 draws, RandSeed d9491fd4), E (his pending Aim, 3 draws, 8a1edda5), N (SHARKMAN 2 under the cursor, no draw), then T with the tail's trap (5045:066a, `MOVE_TAIL`). The original there: 30 draws past the menu (RandSeed 6eacbbd8), DS:c6f4 1, the cell 32, 18, SHARKMAN 2 from 0x4e to 0x3d (halved on its save), BALTHIR's +0xce 0xdc and facing 3. eclplay's run of the same keys (turn_port) shows the Aim's screen (row 23 "Spell:Cone of Cold") and its turn mark 03 agrees on RandSeed, records, combat blocks and effect chains. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_b4"`.

`band_b5` (`band_b5`, after `band_b4` in `main`'s flows; `meteor_save`; its run is `cast_run_meteor`) is Meteor Swarm (part 31e, 7fd8:3b99 and its try 3a73): the spell memorised at +0xce 0x7c (time 3), C, C (Begins Casting: WALKER's menu, 2 draws), E (WALKER's End: SHARKMAN 2's turn, then TIMASALIN's menu, 16 draws), E (CINDER's menu, 16), E (BALTHIR's pending Aim, 17 draws, RandSeed f79afec7), N (no target in range, no draw), then T: the four meteors from his own cell (29, 14). The original's tail is 358 draws past his menu (RandSeed a1ad7490): the cell 30, 15 (the fourth meteor's), DS:c6f4 2 (WALKER and BALTHIR, repeated), ROLAND 0x86 to 0x6f, TIMASALIN 0x3d to 0 (status 4), BALTHIR 0x6a to 0x2b, ROARK 0x62 to 0x3d, WALKER 0x45 to 0x1e (0x40 after SHARKMAN 2's hit), CINDER and both SHARKMEN untouched, +0xce 0xfc. eclplay runs CCEEENT: its Aim's screen (row 23 "Spell:Meteor Swarm") and its turn mark 06 agree on RandSeed, records, combat blocks and effect chains, and its hit points at the tail agree. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_b5"`.

`band_c1` (`band_c1`, after `band_b5` in `main`'s flows; `band_c1_save`, `band_c1_hold_run`; the charm's keys are `band_b1_run`) is the holds and charms (part 32a). Charm Person (0x0a) memorised at +0xce: C, C (the Aim at once, one draw), N (SHARKMAN 2 under the cursor, none), then T: the tail (15 draws past the menu, RandSeed e3a9db89), SHARKMAN 2 holds no charm node (d20 9 saves him), BALTHIR's byte 0x8a and facing 3; eclplay's CCNT agrees at turn mark 01. Hold Person (0x17): C, C (WALKER's menu), E (BALTHIR's pending Aim, 3 draws, RandSeed 8a1edda5), `\>` (Manual one east, onto WALKER), T (the first pick), then E (Exit the second): the tail (27 draws, RandSeed 719026ad), WALKER's node [0x34, 14, 10, 0] (d20 3 fails him), BALTHIR's byte 0x97; eclplay's CCE\>TE agrees at the mark whose RandSeed is the original's. The dispatch (849a:21b5, the 13 and 6 draws before the flights) is not checked: `arm()` spins 5045's copies only, so no flow traps a 849a routine yet.
`band_c2` (`band_c2`, after `band_b5` in `main`'s flows; `fear_save`, `sleep_save`; Fear's keys are `band_a1_run`'s, Sleep's `sleep_run`) is Fear and Sleep (part 32b): Fear (0x54) memorised at +0xce with mage level 9 (+0xaa 9), C, C (WALKER's menu, 2 draws), E (his pending Aim, 3 draws), N (SHARKMAN 2), then T: the tail 17 draws past the menu (RandSeed f79afec7), the cell 32, 18, SHARKMAN 2's save made (no chain), +0xce 0xd4, facing 3; eclplay's turn mark 03 agrees. Sleep (0x15) memorised at +0xce alone, C, C (the Aim at once), N, then T: the tail 17 draws past the menu (RandSeed f79afec7), SHARKMAN 2 dropped by its weight of 20 (no chain, nothing said), +0xce 0x95; eclplay's turn mark 01 agrees. The run: 29 agrees, the cast, band_a1 and band_b4 flows rerun (94 agrees, the cone's among them).
`band_c3` (`band_c3`, after `band_c2` in `main`'s flows; `fumble_save`, `band_a1_run`'s keys) is Fumble (part 32c): saved game A with BALTHIR memorising Fumble (+0xce 0x56), then C, C, E, N (SHARKMAN 2 under the cursor), T. The original's tail is 36 draws past the menu (RandSeed `02901eba`; the dispatch at 15 draws, `e3a9db89`): SHARKMAN 2 saves (d20 19 against its 6), so it holds effect 0x2a [0x2a, 2, 0, 0] ("is slowed"; no held 0x1b), BALTHIR's Fumble is forgotten (+0xce 0xd6) and he faces 3. eclplay's keys `CCENT` agree at the turn mark 03 (RandSeed, records, combat blocks, turn list, effect chains). Feeblemind and berserk have repo tests only. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_c3"`.
`band_c4` (`band_c4`, after `band_c2` in `main`'s flows; `band_c4_haste`, `band_c4_enlarge`) is Haste and Enlarge (part 32d). Haste (0x30) memorised at +0xce (time 1): C, C, E, T on his own cell. The original: the tail 47 draws past the menu (RandSeed b84994e9); BALTHIR and WALKER each hold a node 0x27 (5 minutes, value 0x22, flag 0); TIMASALIN and ROLAND hold no haste node (the count of 2 is spent; TIMASALIN keeps his own 0x5f); +0xce 0xb0. eclplay's turn mark 03 agrees (RandSeed, records, blocks, turn list, effect chains). Enlarge (0x0c) memorised: C, C, T: the tail 2 draws past the menu (d9491fd4), no node: 148f:1c87 refuses (BALTHIR's base strength 18, base exceptional 0x3b, level 2's exceptional 1); +0xce 0x8c; eclplay's turn mark 01 agrees. The flow alone: 22 agrees. Slow (optional, not run) and Reduce have no flow.
`band_c5` (`band_c5`, after `band_c4` in `main`'s flows; `band_c5_hammer`) is Spiritual Hammer (part 32e). BALTHIR memorising it (+0xce 0x1c, time 1, kind 0: no Aim): C, C (WALKER's menu), then E: WALKER's End and his tail (the trap at 5045:066a), BALTHIR's pending cast (5045:08e3, no Aim) and the computer dispatch of SHARKMAN 2 (5045:0891, the second trap, armed in the same call). The original: RandSeed 5 draws past the menu (b1457e83); BALTHIR's node [0x17, 10, 10, 1] last and his only 0x17 (he is not readied: his slot 0 holds a weapon, so no permanent node); the hammer last in his items, unreadied; +0xce 0x9c. eclplay's `CCE` agrees at turn mark 03 (RandSeed, records, combat blocks, turn list, effect chains, the items: `--items` at the mark, which the round mark now writes as `NN.items`). The readying and Remove Curse have repo tests only here. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_c5"`.

`band_c6` (`band_c6`, after `band_c4` in `main`'s flows; `band_c6_heal`, `band_c6_sticks`) is Heal and Sticks to Snakes (part 32f). Heal (0x24) memorised at +0xce (time 0), BALTHIR's hit points lowered to 0x50 in the save (full at 0x6a, a heal of 0): C, C, T on his own cell; the original's tail 2 draws past the menu (d9491fd4; the Aim at 1, eb831397); his hit points the maximum less d4; +0xce 0xa4; eclplay's turn mark 01 agrees. Sticks to Snakes (0x46) memorised: C, C, E, E, N (SHARKMAN 2 at 29,15), T, the flame's keys: the tail 21 draws past the menu (8eed26b3; the dispatch is not trapped); SHARKMAN 2 holds no snakes node (smashed flat at level 18); +0xce 0xc6; eclplay's turn mark 05 agrees. Cause Disease, Poison, Harm and Slay Living have no flow (repo tests only).

`band_c7` (`band_c7`, after `band_c4` in `main`'s flows; `band_c7_door_run`, `band_c7_shield_run`) is Dimension Door and Fire Shield (part 32g). Dimension Door (0x53) memorised at +0xce: C, C (the Aim at once), `\v`, `\v` (the Manual's cursor two cells south, the aimed cell (29, 16)), then T: the tail 8 draws past the menu (RandSeed 3cee8796), the spell's cell (29, 16), BALTHIR's +0xce 0xd3 and facing 4; eclplay's turn mark 01 agrees (RandSeed, records, blocks, turn list, effect chains). Fire Shield (0x55) memorised: C, C (WALKER's menu, 2 draws), E (WALKER's End: BALTHIR's flame menu, 3 draws, RandSeed 8a1edda5), H (Hot): the tail 25 draws past the menu (RandSeed 28390bdf), BALTHIR holds [0x32, 4, 0, 0] and [0x70, 4, 0, 0] and his byte is forgotten (+0xce 0xd5); eclplay's turn mark 03 agrees. Dispel Magic has no flow (saved game A's chains are all 0xff). Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_c7"`.

`band_d1` (`band_d1`, after `band_c7` in `main`'s flows; `band_d1_run`, `band_d1_disintegrate`) is Disintegrate (part 33a). Disintegrate (0x6f) memorised at +0xce: C, C (WALKER's menu: BALTHIR's turn ends), E (WALKER's End: TIMASALIN's menu), E (TIMASALIN's End: BALTHIR's pending Aim, "SPELL: DISINTEGRATE"; the cast's time 6 moves him up the turn list), `\>` (Manual, the cursor one east, onto WALKER), then T: the Aim 17 draws past the menu (RandSeed f79afec7), the tail 22 draws (RandSeed a1c0cee0); WALKER saves (status 0, his three items kept: "is unaffected", no kill, no removal), and BALTHIR's byte is forgotten (+0xce 0xef). eclplay's turn mark 05 agrees (RandSeed, records, blocks, turn list, effect chains, the items of each record). The kill and the removal are repo tests. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_d1"`.

`effects_1` (`effects_1`, after `band_b5` in `main`'s flows; `effects_1_run`, `effects_1_case`) is band a's melee at BALTHIR (part 34a, effects-1): his node 1 (his 0x69) rewritten to one effect with no cast (`dqk_modify`), E at his menu (WALKER's menu, no draw), then E at WALKER's (SHARKMAN 2's melee, then TIMASALIN's menu). Invisibility (0x19, events 1 and 0x10): SHARKMAN 2 cannot target BALTHIR and hits WALKER instead (69 to 59), BALTHIR's 106 unchanged, TIMASALIN's menu 17 draws past the menu (RandSeed `f79afec7`). Cause Blindness (0x21, events 0x0a to 0x0c): BALTHIR's AC 4 worse, one more hit (106 to 97), 15 draws (`e3a9db89`). With his 0x69 kept (the base) it would be 13 draws (`949f681b`), 106 to 101. eclplay's keys `EE` agree at the turn mark whose RandSeed is the original's at TIMASALIN's menu (records, blocks, turn list, effect chains). Run it with `make dqk-checks ARGS="--only dqk_fight --flows effects_1"`.

`effects_2` (`effects_2`, after `effects_1` in `main`'s flows; `effects_2_run`, `effects_2_case`) is Burning Hands on himself at BALTHIR (part 34b, effects-2): C, C (the Aim at once, one draw, `eb831397`), then T (himself), the tail 5045:066a, with his node 1 rewritten to one effect and the spell memorised (`dqk_modify`). Resist Fire (0x14): the fire halved, 2 to 1, 6 draws (`35e90ff0`), BALTHIR 0x6a to 0x69. Globe of Invulnerability (0x39): no damage, 1 draw (`eb831397`), 0x6a unchanged. The kept node 0x69 (the base): 6 draws, 0x6a to 0x68. Each: BALTHIR's Burning Hands forgotten (`+0xce 0x89`), and eclplay's turn mark 01 (`CCT`) agrees with the original's tail (RandSeed, records, blocks, turn list, effect chains). Run it with `make dqk-checks ARGS="--only dqk_fight --flows effects_2"`.

`band_d2` (`band_d2`, after `band_c7` in `main`'s flows; `band_d2_run`) is Mass Invisibility (part 33b). BALTHIR memorising it (+0xce 0x74, time 7): C, C (WALKER's menu), E (his pending Aim), E (his own cell), then T: the tail (`5045:066a`) 58 draws past the menu (RandSeed 2bcad61c); ROLAND and TIMASALIN hold [0x19, 0, 2, 0], BALTHIR, WALKER and SHARKMAN 2 hold no Invisibility (cleared), and BALTHIR's byte is forgotten (+0xce 0xf4); eclplay's turn mark 05 agrees (RandSeed, records, blocks, turn list, effect chains). The probe's dispatch point (`849a:21b5`, 17 draws, f79afec7) cannot be armed here (`arm()` reaches the 5045 overlay only), so the flow measures this later tail. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_d2"`.

`band_d3` (`band_d3`, after `band_d2` in `main`'s flows; `band_d3_death_run`, `band_d3_pw_run`, `band_d3_mark`) is Death Spell and Power Word Kill (part 33c), each BALTHIR's own cast memorised alone. Death Spell (+0xce 0x6e, time 6, +0xaa 0x0c: range 48) is pending as Disintegrate: C, C (WALKER's menu), E (TIMASALIN's menu), E (BALTHIR's pending Aim, 17 draws past the menu, RandSeed f79afec7), N (SHARKMAN 2, who has stepped beside him to 29, 15), then T: the area lists SHARKMAN 2, BALTHIR and WALKER (DS:c6f4 3), none of whom the pool pays for, so all three slots are NULLed and nobody dies; the tail is 25 draws past the menu (RandSeed 28390bdf), BALTHIR's byte forgotten (+0xce 0xee), and eclplay's turn mark 05 agrees (RandSeed, records, blocks, turn list, effect chains). Power Word Kill (+0xce 0x7d, immediate) has a quarter of its range (`849a:0f34`): one a level, so 3 at +0xaa 0x0c, short of SHARKMAN 2's 5, and the Aim offers no TARGET (NEXT PREV MANUAL CENTER EXIT); the flow pokes +0xaa 0x20 (range 8). C, C (the Aim), N (SHARKMAN 2), T: his 78 most hit points send the spell to the group branch, where no one has 10 or fewer, so nothing happens: the tail is the dispatch's 13 draws (RandSeed 949f681b), DS:c6f4 1 with the slot kept, SHARKMAN 2 alive with no chain, +0xce 0xfd; eclplay's turn mark 01 agrees. The kills, the pool's spending and the item powers 0x8b and 0x8c are repo tests. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_d3"`.

`band_d4` (`band_d4`, after `band_d2` in `main`'s flows; `band_d4_stun`, `band_d4_blind`, `band_d4_pfire`) is Prot. from Fire, PW Stun and PW Blind (part 33d). Stun (0x75) and Blind (0x7b) memorised by BALTHIR at mage level 12 (+0xaa 0x0c, the range to SHARKMAN 2): C, C (WALKER's menu: his turn ends), N (SHARKMAN 2 under the cursor), then T: the tail 34 draws past the menu (RandSeed 76badfb4). SHARKMAN 2 holds [0x6a, 2, 12, 0] after Stun and [0x21, 0, 0, 0] after Blind; BALTHIR's byte is forgotten (+0xce 0xf5 and 0xfb); eclplay's turn mark 01 agrees with each (RandSeed, records, blocks, turn list, effect chains). Prot. from Fire (0x6d) on himself: C, C, E (his pending Aim), T (his own cell): the tail 24 draws past the menu (RandSeed 10207906); BALTHIR holds [0x77, 0, 3, 0] (the ranger's level 10 less 7) and his byte is forgotten (+0xce 0xed); eclplay's turn mark 03 agrees. The probes' dispatch traps (`849a:21b5`) cannot be armed in these flows (as band d2's): the tails are measured. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_d4"`.

`band_d5` (`band_d5`, after `band_d4` in `main`'s flows; `band_d5_charm`, `band_d5_otto`) is Mass Charm and Otto's Irresistible Dance (part 33e). Mass Charm (0x78) memorised by BALTHIR at mage level 9 (+0xaa 9): C, C (WALKER's menu: his turn ends), E (WALKER's End: the next record's menu), E (its End: BALTHIR's pending Aim), N (SAHUAGIN 2 under the cursor), then T, on the SAHUAGIN fixture (MONCHA 18 x2: the wild block is built with `monster=SAHUAGIN`): the tail 43 draws past the menu (RandSeed d3e6c85d); SAHUAGIN 2 holds [0x0b, 0, 0x69, 1] (charmed: its save failed); BALTHIR and WALKER hold no charm ("is unaffected", a wait draw each); BALTHIR's byte is forgotten (+0xce 0xf8); eclplay's turn mark 05 agrees (RandSeed, records, blocks, turn list, effect chains; taken by number: mark 06, CINDER's turn cut short by the keys' end, shares its RandSeed). Otto's (0x79) on WALKER: C, C, E (BALTHIR's pending Aim), `\>` (onto WALKER), then T: the tail 7 draws past the menu (RandSeed 06787db1: the dispatch's 6 and the touch's d20 3, a miss); WALKER holds no dance node; BALTHIR's byte is forgotten (+0xce 0xf9); eclplay's turn mark 03 (by number) agrees. The hit path is repo tests. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_d5"`.

`band_d6` (`band_d6`, after `band_d2` in `main`'s flows; `band_d6_run`, `band_d6_summon`) is Monster Summoning (part 33f). BALTHIR memorising it (+0xce 0x7e, time 9: pending, no Aim), in the fixture's battle with the 10 GORGON extras (records 8-17, status 9): C, C (WALKER's menu, 2 draws), E (WALKER's End; SHARKMAN 2's turn follows), E (TIMASALIN's End), E (CINDER's End): the tail (`5045:066a`) 16 draws past the menu (RandSeed 3a060fce), the summons still pending (+0xce 0x7e); then BALTHIR's pending dispatch and E (ROARK's End): the tail 57 draws past the menu (RandSeed 7e87f23f); GORGONs 8 and 9 gated in (status 0, active, 36 hit points, side 0) as combatants 9 and 10 at (27, 12) and (25, 14), size 3; records 10-17 still waiting; BALTHIR's byte marked (+0xce 0xfe). eclplay's turn marks 05 (CINDER's End) and 07 (ROARK's End) agree (RandSeed, records, blocks, turn list, effect chains; at 07 the combatants, cells and occupants). The marks are taken by number, not by RandSeed: the trap at `066a` holds at the party's command turns only, End draws nothing, and mark 06 (BALTHIR's summons) has 07's RandSeed with ROARK's initiative and movement not yet cleared. Stone to Flesh is a repo test. `summon_edge` (2026-12-27): ROLAND, the first record, walks to the top edge (28, 0) or the bottom (34, 24) in three rounds, then BALTHIR casts. As shipped the original hangs in the summons (RandSeed unmoved for 12 seconds, no GORGON in); with its four jumps repaired (`summon_repaired`, a copy of `DQK.EXE`) the two GORGONs gate in at (29, 0) and (29, 1), or (35, 23) and (33, 23), and at the next menu (59 and 88 draws on) RandSeed, records, blocks, turn list, chains, combatants, map and screen agree with eclplay. Run it with `make dqk-checks ARGS="--only dqk_fight --flows band_d6"`.

`effects_4` (`effects_4`, after `effects_1` in `main`'s flows; `effects_4_run`, `effects_4`) is the 7e76 four (part 34d, effects-4): Silence on himself. Saved game A with BALTHIR memorising Silence (+0xce 0x19): C, C (WALKER's menu, 2 draws), E (his pending Silence at its Aim, 3 draws), T (his own cell, no N), then TIMASALIN's menu: 43 draws past the menu (RandSeed `d3e6c85d`). BALTHIR gains effect 0x15 (silence, 20 minutes, value 10, flag 0; his save failed), ROARK's hit points go 0x62 to 0x5b (SHARKMAN 2's hit, effect 0x2f), and TIMASALIN's combat block has may cast and may use 0 (silenced at his turn start by BALTHIR's node, shared within 1). eclplay's keys `CCET` agree at the turn mark whose RandSeed is the original's at TIMASALIN's menu (mark 05: records, blocks, turn list, effect chains). Run it with `make dqk-checks ARGS="--only dqk_fight --flows effects_4"`.
`effects_3` (`effects_3`, after `effects_4` in `main`'s flows; `effects_3_bh`, `effects_3_melee`) is Mirror Image (part 34c, effects-3): BALTHIR's node 1 rewritten to 0x1c with value 0x62 (three images, level 2). Burning Hands on himself: C, C, then T (himself): the tail is 3 draws past the menu (the Aim's, the d4's and the say's wait, RandSeed `8a1edda5`); BALTHIR's hit points stay 0x6a and his node goes to value 0x42 (one image lost); the spell is forgotten (`+0xce 0x89`), and eclplay's turn mark 01 (`CCT`) agrees (records, blocks, turn list, effect chains). The melee (E, E, nothing memorised): TIMASALIN's menu is 19 draws past the menu, RandSeed `ecf5f155`; BALTHIR's hit points stay 0x6a and his node goes to value 0x22 (both blows taken by images); eclplay's turn mark 03 (`EE`) agrees. Run it with `make dqk-checks ARGS="--only dqk_fight --flows effects_3"`.
`undead_b` (`undead_b`, after `effects_3` in `main`'s flows; `undead_b_original`, `undead_b_real`, `undead_b_strike`) is the undead's hits (part 35b). The real WRAITH (MONCHA 36: 0x67 0x65 0x62 0x5c), SPECTRE (25: 0x67 0x66 0x62 0x5c) and LICH (31: 0x67 0x58 0x62 0x06 0x5c) on the open ground (`wild_block(1, 0, monster=N)`): the party types E at every menu, so no one hits them (their 0x67 and 0x62 are 35c's and 35a's), and the computer takes the monsters' turns. The original's party menus are counted (each computer dispatch, `5045:0891`, given back at once; each stop's hold confirmed by RandSeed standing still for a second, `undead_b_wait`) and read at the menus after the counts of E in `UNDEAD_B_REAL`; eclplay's run with as many E stops at the same menu, out of keys (the marks taken by number, not by seed). At each: RandSeed, every record and combat block, the turn list, the effect chains and the whole screen (`MENU_POINTER` masked), and no one holding 0x34. The WRAITH after 24 E (169 draws past the first menu, RandSeed `18d34e8f`): WALKER KEYS has lost a level (+0x9e above +0xa5); the SPECTRE after 24 E (179 draws, `0d142235`): WALKER has lost four (both blows hit, two levels each). The LICH after 12 and 14 E: its 0x58 runs at the start of its fight turn (event 0x0e) on WALKER beside it, who saves ("is Unaffected"); its fireballs fell the rest first. After the 15th E WALKER fails ("paralyzed") and is slain, the battle lost, so the failed save is repo-tested only. Then 0x84 (the GHAST's) and 0xaa (the MUMMY's) on BALTHIR NOMOON's node 1 (`dqk_modify`, as `effects_1_case`'s rewrite; the effects fire when their holder hits, so a party member holds them) while he strikes SHARKMAN 2 by `AIM_TARGET_KEYS` (a hit for 7): the next menu (WALKER's) against eclplay's stop after the same keys (the same state and screen); SHARKMAN 2 saves against 0x84 (no 0x34) and takes 0xd7 (0x3840 minutes, 0xff, flag 1) and 0xac (0xa8c0 minutes, 1d6 << 5 + 0x1f, flag 1) from 0xaa. The real GHAST (0x89 is 35d's, 0x8d and 0x8f 35a's) and MUMMY (0xab at the setup, 35d's) have no flow yet; their parts are merged (see `undead_d`). Run it with `make dqk-checks ARGS="--only dqk_fight --flows undead_b"`; in the dev container, `COKBOX_DISPLAYS` keeps side-by-side runs apart.

`undead_a` (`undead_a`, after `effects_3` in `main`'s flows; `undead_a_cone`, `undead_a_sleep`, `undead_a_hold`) is the undead against spells and saves (part 35a). Two runs use the ZOMBIE fixture (MONCHA 37, effects 0x62 0x8d 0x9e 0x9f 0x8f, 9 hit points): band d5's wild block with that monster, ZOMBIE 2 in SHARKMAN 2's record (7) and cell (32, 18), its chain MONCHA's five last first (ZOMBIE 1's in MONCHA's order). Cone of Cold at ZOMBIE 2 by band b4's save and keys (C, C, E, N, T): its save runs 0x8f at event 0x0c (type 4: nothing), and 0x62 cancels the cold at event 6, so the 9d4 + 9 do not touch its 9 hit points; the tail is 25 draws past the menu (RandSeed `28390bdf`), BALTHIR's +0xce 0xdc, eclplay's turn mark 03 agrees. Sleep at ZOMBIE 2 by band c2's (C, C, N, T): ZOMBIE 2 weighs 2, so event 9 runs with 0x35 pending and 0x8d cancels it (0x9e and 0x8f run too): no record holds 0x35, the tail is 18 draws past the menu (`c7e18dc4`), +0xce 0x95, eclplay's turn mark 01 agrees; the original's DS:c2eb (the save's type) is 0 at the menu and the tail, so 0x8f at event 9 leaves DS:b2e7 (the save roll) 0x64 (the original's alone: eclplay writes no save roll; `test_undead_a_poison` pins the port's). The SPECTRAL MINION (MONCHA 21: 0x67 0x18 0x8f 0x5c 0x7e) is no fixture yet: its magic resistance of 20 stopped every spell's event 6 or 9 in the port until part 36e (dqk 02ed; the resist flow now runs it), and a hit runs its 0x67 (part 35c). So WALKER's node 0 (his 0x5c) is rewritten (`dqk_modify`) and band c1's Hold Person run on him (C, C, E, \>, T, E): with 0x7e his type 4 save runs it (no damage type 0x10: nothing) and he is held as in `band_c1` (27 draws, `719026ad`, node [0x34, 14, 10, 0]); with 0x8e event 9 cancels the hold's 0x34: "is Unaffected", no node, 8 draws (`3cee8796`). eclplay's turn mark 03 agrees in both. Each case compares RandSeed, records, blocks, the turn list and the effect chains, the marks taken by number. 0x8a (Confusion's 0x23) has no flow: it is a row of the kind 0x8e and 0x9e run. Run it with `make dqk-checks ARGS="--only dqk_fight --flows undead_a"`.

`undead_c` (`undead_c`, after `effects_3` in `main`'s flows; `undead_c_run`, `undead_c_case`) is part 35c's hits on the undead (0x42 `78e4:0e98`, 0x67 `1a95` -> `0d35`, 0xa8 `35ca`, 0xa9 `35e8`), four cases, each the original's stop against eclplay's turn mark taken by number (`cast_mark`, never by RandSeed: several marks share one). `skel`, the real fixture: SKEL WARRIOR x2 (MONCHA 24, holding 0x67 0x8a 0x5c 0x8d 0x8f 0x42) on the open ground (`wild_block(1, 0, monster=24)`); BALTHIR's melee by a step (`move`'s keys, PgDn three times, Down) into SKEL WARRIOR 2 (record 7) with his readied type 0x12 (byte 7 1, bonus 2): 0x42 halves the 7 a SHARKMAN takes to 3 (0x3c -> 0x39) and 0x67 keeps it; the tail is 4 draws past the menu (RandSeed `1ad549da`, the melee by a step's), and turn mark 01 agrees. 0x8a 0x8d 0x8f (part 35a) are on events 9 and 0x0c, which a melee does not reach. `unarmed`, 0x67's no-weapon branch: BALTHIR's node 1 rewritten to 0x67 (`dqk_modify`); SHARKMAN 2 (race 6, no weapon) hits him for 0, not 5 (0x6a stays 0x6a); TIMASALIN's menu is `effects_1`'s base (13 draws, RandSeed `949f681b`), and turn mark 03 agrees. `bonus`, 0xa9: the dungeon, ROARK's node 2 (his 0x2f) rewritten to 0xa9, TIMASALIN's Move into ROARK answered Yes (`ally_yes`'s keys): her type 0x12 of bonus 2 halves 6 to 3 (0x62 -> 0x5f); the tail is 4 draws past the menu (RandSeed `6e21bac8`), and turn mark 01 agrees. `fire`, 0xa8: BALTHIR's node 1 rewritten to 0xa8 and Fireball memorised (+0xce 0x2f): C, C (WALKER's menu), E (the pending cast at its Aim), T: the burst's 2d6 of 9 (type 9, caster level 2) is 11 on BALTHIR, its dice count (DS:b7f4, 2) added, and 9 on WALKER, who holds no 0xa8; DS:b7f4 is 0 at BALTHIR's first menu (so Burning Hands, which rolls no dice, would add 0: measured, not kept as a case); the tail is 127 draws past the menu (RandSeed `c9f3f259`), and turn mark 03 agrees. Each case's comparison is RandSeed, records, combat blocks, turn list and effect chains. There is no missile case: saved game A's bows and arrows all have byte 7 1 and bonus 2, so a shot takes the melee's path (the arrows' precedence in `07d4` is a repo test). A SHARKMAN cannot hold an id (`dqk_modify` writes the saved party; MONCHA is not patched), so 0xa8 and 0xa9 are on party members. The real MUMMY (MONCHA 38) has no flow yet; parts 35a and 35d are merged (its 0xab runs at the battle's setup, its 0x62 at any damage; see `undead_d`). `UNDEAD_C_CASES=fire` (a comma list) runs some cases only. Run it with `make dqk-checks ARGS="--only dqk_fight --flows undead_c"`.

`undead_d` (`undead_d`, in `main`'s flows before `mages`; `undead_d_mummy`, `undead_d_stench`) is part 35d's larger undead. The MUMMY's fear (0xab, event 8 at the set-up): the load block with two MUMMYs (MONCHA 38) up to the first turn, read once the turn list is made (`load_original`'s `ready`: the set-up's texts wait, and a timed wait leaves the polls as still as the spin does, so the hold alone came mid-set-up in the first run), with the load flow's checks (variables, records, blocks, turn list, effect chains, c6f1 12, ad6b 10, undead 1). No record holds 0xab at the first turn (the first MUMMY's run removes them all, the second's event 8 finds none); ROARK alone failed his save and holds 0x34 for 4 minutes, value 0x0c, flag 0; RandSeed at the first turn is `21b43784` in both (eclplay's `--field` at its first menu). The MUMMY's other ids run on later events (parts 35a-c), so the flow stops at the first turn. The GHAST's stench (0x89, event 0x0f): `dqk_modify` writes only the saved party, so BALTHIR's node 1 holds it (`(0x89, 0, 0xff, 0)`) on the open ground (`wild_block(1, 0)`); at his first menu (after his event 0x0f) "emits an evil stench" has been said and no one on the other side is within 1 (no save, no 0x94): RandSeed `ce7f005e` (no draw), and the records, blocks, turn list, effect chains and the menu's whole screen (the text in the window; the pointer masked) agree with eclplay's stop there. The saves, "Affected" and 0x94 are repo tests (`test_undead_d_stench`) until a real GHAST fight (MONCHA 52, with 35a's and 35b's ids) reaches a member. The VAMPIREs' gaze (0x7c) has no flow: no event or call reaches it with the shipped data (games.md, part 35d). Run it with `make dqk-checks ARGS="--only dqk_fight --flows undead_d"`.
`breath_bolt` (`breath_bolt`, in `main`'s flows after `breath_cone` and before `resist`; `breath_bolt`, `undead_b_original`, `melee_port`) is part 36b's lightning (`7e76:10ab`, 0x5b). The real BLUE DRAGONs (MONCHA 82, records 6 and 7; `wild_block(*WILD_GROUNDS[0], monster=82)`, the open ground, saved game A) with the party typing E at every menu, as `undead_b` does. The original's menus after 6, 11 and 12 E (the first breath is after 11: BLUE DRAGON 2, record 7, goes from 0xff to 2 in round 1; BLUE DRAGON 1, record 6, goes to 2 in round 2). At each, eclplay's stop after the same E is compared: RandSeed (0xc54ce798 at 6 E, 0x4ad43833 at 11, 0x8cb70bee at 12; the draws between the stops are 94, 55 and 91), every record, the combat blocks, the turn list, the effect chains (the 0x5b nodes too), and the whole screen (the pointer masked). Then the 0x5b node's values on records 6 and 7 (`BREATH_BOLT_VALUES`: 0xff 0xff, 0xff 2, 2 2) and the party's hit points (`BREATH_BOLT_HP`, records 0-5) as measured in the original (134 49 69 106 98 69; 134 49 29 106 58 69; 134 49 29 66 0 69). Run with `make dqk-checks ARGS="--only dqk_fight-breath_bolt --jobs 2"` (COKBOX_DISPLAYS=174-177): verdict AGREES, 0.8 min. Not measured: the GREEN DRAGON (MONCHA 83, 0x5a, `7e76:0ebf`, the poison cone) and the SEA DRAGON (14, 0xcc, the steam). A single probe of the GREEN DRAGON's original (counts 11 and 12) was refused by the sandbox's permission check, so no flow case exists for 0x5a or 0xcc: their routine is repo-tested only (`test_queen_fight.c`'s `test_breath_wide_*`).
`shadow` (`shadow`, in `main`'s flows after `resist`; `shadow_ray`) is part 37d's FIRESHADOW ray (`78e4:45e2`, event 0x0e). The FIRESHADOW pair (MONCHA 40, records 6 and 7) on the open ground (`wild_block(*WILD_GROUNDS[0], monster=40)`), E typed at every party menu (`undead_b_original`, counts 2 and 6). Measured in the original: RandSeed `ce7f005e` at the first menu, `e3aa8e72` at 2 E (44 draws past it), `858111c2` at 6 E (92 draws). At 2 E one ray goes through TIMASALIN and BALTHIR (61 -> 51, 106 -> 96), and FIRESHADOW 2 (record 7)'s 0xc6 value 0xff -> 0; at 6 E FIRESHADOW 1 (record 6)'s value is 1 (set, not fired). Each menu's RandSeed, records, combat blocks, turn list, effect chains and the whole screen (the pointer masked) agree with eclplay's stop after as many E. The flow's result: AGREES (19 checks, 2026-12-06, 0.6 min). Run it with `make dqk-checks ARGS="--only dqk_fight-shadow --jobs 2"` (`COKBOX_DISPLAYS=184-187`). Not in the flow: the immolation 0xa1 (`78e4:2f61`: its 1d6 is unmeasured, so repo tests only, `test_shadow_immolate`), the ray's side test and the disintegration (repo tests), and the FIRESHADOW's melee (0xc9, 0xc5, 0xc4, part 37e's), which flow `greenfire`'s melee case measures: this flow's menus stop before any melee, so its cases are the turns before it.

`breath_cone` (`breath_cone`, in `main`'s flows after `draconians` and before `breath_bolt`; `breath_cone_breath`, `breath_cone_chromatic`) is part 36a's dragons' cone breath (`7e76:12a1`, event 0x0e). The breath case: two real RED DRAGONs (MONCHA 45, records 6 and 7) on the open ground, E typed at every party menu (`undead_b_original`, counts 3 and 6). At the menu after 3 E RED DRAGON 2 casts a spell and nothing breathes: the party loses 25/12/12/12/25/12 (ROLAND to WALKER), the dragons' 0x54 nodes stay 0xff, RandSeed `4129c848` 174 draws past the first menu. At the menu after 6 E RED DRAGON 1 has breathed in round 0 (node 0xff -> 2): TIMASALIN 49 -> 0 (failed), BALTHIR 94 -> 50 (made), WALKER 57 -> 13 (made), so the party reads (109, 0, 66, 50, 73, 13); RandSeed `9220ad5c`, 250 draws; the dragons' values (2, 255). Each menu's RandSeed, records, combat blocks, turn list, effect chains and whole screen (the pointer masked) agree with eclplay's stop after as many E. The chromatic case: ROARK's node 2 is 0xa5 (`78e4:316c`) in the dungeon (`fight_block`), TIMASALIN's Move into ROARK, Yes (`ALLY_YES_KEYS`): the tail's 4 draws, RandSeed `6e21bac8`, ROARK keeps 98 hit points, eclplay's turn mark 01 (taken by number) agrees with the same checks. Unmeasured: the WHITE, BLACK and DEATH dragons (0x55, 0x60, 0xb4), 0xca's paralysis and cold, the side test's cancel (a dragon on its own side), 0x49 on a target (the protect case, optional, not run), and the missile's endpoint (not observable). The flow's result: AGREES (2026-12-06). Run it with `make dqk-checks ARGS="--only dqk_fight-breath_cone --jobs 2"`.

`beholder` (`beholder`, in `main`'s flows after `breath_bolt` and before `resist`; `beholder_fight`, `undead_b_original`, `melee_port`) is part 37i's BEHOLDER rays and spells (`52db:4fd1`, event 0x0e of 0x75). The real BEHOLDER x2 (MONCHA 4, `wild_block(*WILD_GROUNDS[0], monster=4)`, the open ground, saved game A) with E typed at every party menu (`undead_b_original`, counts 2 and 6). The original's RandSeed at the menu after 2 E is `4133259c`, 186 draws past the first menu; after 6 E `0e7702bb`, 237 draws. At 2 E every party member holds 0x2a (Slow: 9 minutes, value 6, flag 0), and WALKER (record 5) goes 69 -> 59; at 6 E the six 0x2a nodes have 8 minutes. Each menu's RandSeed, records, combat blocks, turn list, effect chains and whole screen (pointer masked) agree with eclplay's stop after as many E. Result: AGREES, 19 checks, 0 differences (`make dqk-checks ARGS="--only dqk_fight-beholder --jobs 2"` with COKBOX_DISPLAYS=210-213, 0.7 min). Unmeasured: the disintegrate, flesh to stone and death rays (no band reached them), the pick's sight, Fear and Sleep; their routines are repo-tested only.
`weapons` (`dqk_fight.py`, part 38a, `make dqk-checks ARGS="--only dqk_fight-weapons --jobs 2"`, COKBOX_DISPLAYS=170-173): the power-0 weapons on BALTHIR's node 1 (what readying the item adds), his strike at the second monster by Aim's Target (`mages_strike`), the next menu (WALKER's) against eclplay's stop after the same keys: RandSeed, records, combat blocks, turn list, effect chains and screen. Seven cases: the Hoopak (0x83) against SHARKMAN 2 (6 draws past BALTHIR's, 78 -> 66); the Dragon Slayer (0xd6) against RED DRAGON 2, which holds 0x54 (4 draws, 88 -> 75: the plain 6 more) and against BLACK DRAGON 2 (7 draws, 64 -> 28); the Dragonlance (0xc8) against RED DRAGON 2 (14 draws, 88 -> 0, status 6, inactive); the Mace of Disruption (0x93) against FIRESHADOW 2 (15 draws, the d2 kills: 62 -> 0, status 8, inactive) and against SKEL WARRIOR 2 (4 draws, 60 -> 53), with the same strike with no effect as the baseline (60 -> 57). The mace's 7 against the baseline's 3 fits the doubled word halved by SKEL WARRIOR's own 0x42 (inferred, not measured on its own). Result: all seven cases agree with eclplay. The vorpal's beheading is not in the flow: the plain strike at SKEL WARRIOR is no critical here (60 -> 57, as the baseline), so 0x73 is repo-tested only.

`worn` (`worn`, the last of `main`'s flows, after `beholder`; `worn_dispel`, `worn_terrified`, `worn_speed`) is part 38b's worn items and spells' guards, three of them measured against the original on BALTHIR's strike (`mages_strike`, his node 1 rewritten, on the open ground, saved game A). Dispel Evil (0x20 on his node 1, `7e76:028c`) on a strike at FIRE MINION 2 (MONCHA 70, record 7): WALKER's menu is 6 draws past BALTHIR's first, at RandSeed 0x35e90ff0, and FIRE MINION 2 goes 27 -> 20 with nothing dispelled (the save made or the target not evil; both say "resists dispel evil"). The terrified case (0x78 on his node 1, `78e4:20ab`) on a strike at SHARKMAN 2 (record 7): SHARKMAN 2 goes 0x4e -> 0x49, 5 less, and WALKER's menu is 4 draws past at RandSeed 0x1ad549da. Boots of Speed (0x4a on his node 1, `78e4:10e0`) on the same strike: BALTHIR's block movement (+7) at his first menu is 48, twice the terrified case's 24. Twice, not four times: `78e4:10e0` doubles DS:b1c6 at the round's start (event 0x12, `52db:010b`), but `177e:0a5f` (`52db:01c7`) then computes DS:b1c6 afresh, with its own 0x4a doubling, and stores it in the block, so the routine's write is lost in the original too. Each menu's RandSeed, records, combat blocks, turn list, effect chains and whole screen (pointer masked) agree with eclplay's stop. Result: AGREES, 28 checks, 0 differences (`make dqk-checks ARGS="--only dqk_fight-worn --jobs 2"` with COKBOX_DISPLAYS=174-177, 1.2 min). Repo tests only, no flow: the displaced (0x59) and blink (0x25) cases, and the guards fire (0x3d), animals (0x45), luck (0x4e) and the globe (0x3f): no cheap fixture reaches them, and no more DOSBox-X cases were added for part 38b.

- `gorgon` (`dqk_fight.py`, part 38c, `make dqk-checks ARGS="--only dqk_fight-gorgon --jobs 2"`, COKBOX_DISPLAYS=180-183): two GORGONs (MONCHA 20, `wild_block(*WILD_GROUNDS[0], monster=20)`) on the open ground with saved game A, E at every party menu. The original's menus after 2, 5 and 7 E against eclplay's stops after the same E: RandSeed (47, 98 and 113 draws past the first menu), every record, combat block, turn list, effect chains and screen agree at all three. At 2 E GORGON 2 (record 7) breathes first (its value 4 to 3) and stones TIMASALIN (1) and BALTHIR (3); at 5 E GORGON 1 (record 6) breathes (4 to 3) and stones WALKER (5) too; at 7 E GORGON 1's value drops to 2 with no new victim: GORGON 1's aim found no target (the exit at 78e4:42b7; shown by an eclplay trace with the flow's keys, where the original agrees at that stop; not trapped directly). The breath's values (records 6 and 7) and the stoned members (status 7, 0 hit points) are checked in the original at each count. Result: AGREES, 30 checks. Also `band_d6` (the GORGONs 8 and 9 gated in as combatants) agrees (0.6 min). The probe behind the table: `breath 20 8` (2026-12-07), its screens in the scratchpad's probe-work.
- `throes` (`dqk_fight.py`, part 39a, `make dqk-checks ARGS="--only dqk_fight-throes --jobs 2"`, COKBOX_DISPLAYS=170-173): three holders struck to death in ROARK's node 2 at the fight's tail, one per case: BOZAK (0x9a, 28 draws past the first menu), the enchanted BOZAK (0xbc, 137 draws) and the enchanted SIVAK (0xbd, 372 draws), each with its seed and hit points set by the case's table. At each tail the original and WALKER's menu agree on the RandSeed, the pending lists (empty), the hit points, and ROARK dead (status 6, inactive). At turn mark 01 the RandSeed, every record, combat block, the turn list and the effect chains agree with the original. Result: AGREES, 37 checks, 1.2 min. Also `--only dqk_fight --flows draconians,undead_c,melee,won,melee-dying` (the flows that kill members or monsters, run after the throes change): AGREES, 161 checks, 3.7 min. The full `make dqk-checks` was not run for this part.
- `aurak` (`dqk_fight.py`, part 39b, `make dqk-checks ARGS="--only dqk_fight-aurak --jobs 2"`, COKBOX_DISPLAYS=174-177): ROARK at 1 hit point in the dungeon (`fight_block(lower=4)`), his node 2 (his 0x2f) rewritten to 0x98, then to 0xa0, and in the third case his node 1 to 0xa3 (6 minutes, flag 1) with node 2 = 0xa0; TIMASALIN's Move into him answered Yes (`ALLY_YES_KEYS`) kills him. The original's stop at the turn's tail (`5045:066a`) and the next menu (WALKER's): RandSeed 0x7dead665 after 25 draws for 0x98 and for 0xa0 (the next menu has the same RandSeed), ROARK at 20 hit points, status 0, active 1, and his chain (0x98: [0x5e, 0x1a, 0xa0, 0xa1, 0xa2, 0xa3]; 0xa0: [0x5e, 0x1a, 0xa5, 0xd2, 0xa6, 0xa7]). The spent case (0xa0 with 0xa3 held in node 1: 0xa3's removal inside 0xa0's) has the chain [0x5e, 0xa5, 0xd2, 0xa6, 0xa7, 0xa5, 0xa6, 0xd5] and the same 20 hit points. Each stop is compared with eclplay's turn mark 01 (RandSeed, every record, combat blocks, turn list, effect chains). Result: AGREES, 26 checks (1.1 min). The memorised spells are not checked here (ROARK memorises none at the first menu); the repo tests cover their clear. The probe behind the table: `probe39.py death 98` and `death a0` (2026-12-07, the scratchpad's probe-work).
- `blast` (`dqk_fight.py`, part 39c, `make dqk-checks ARGS="--only dqk_fight-blast --jobs 2"`, COKBOX_DISPLAYS=180-183): the AURAK's blast (0xa6, `78e4:317f`) and zap (0xa7, `78e4:3441`) on the open ground (`wild_block(*WILD_GROUNDS[0])`, the two SHARKMEN) with saved game A rewritten (`dqk_modify`), E at every party menu (`undead_b_original`, its saved game given), each menu compared with eclplay's stop after as many keys. blast: ROARK's node 2 (his 0x2f) = (0xa6, 1 minute, 0xff, flag 1). The menu after 5 E (ROLAND's, round 1's last: 13 draws past BALTHIR's first menu, RandSeed 0x949f681b) still has the node; round 1's end (`5045:0f6c`'s clock, `1396:044d(1, 1)`) runs its last minute out and removes it with the handler: ROARK explodes (status 8, 0 hit points, inactive, the node gone), ROLAND, TIMASALIN and CINDER beside him take 9, 9 and 14 (3d6 each) and ROLAND alone fails the save (0x35, 0 minutes, 0xff, flag 0); BALTHIR (101 -> 99, not the blast's: 3d6 is at least 3) and WALKER are not beside him. BALTHIR's menu after 6 E (round 2's first) is 94 draws past, at RandSeed 0xc54ce798. zap: BALTHIR's node 1 (his 0x69) = (0xa7, 0, 0xff, 0) (a member's node: ROARK has no enemy beside him at his turns here), his strike at SHARKMAN 2 first (`AIM_TARGET_KEYS`, three steps beside it: 78 -> 71), then E. His round-1 turn start has no enemy in his area (nothing). In round 2 WALKER's menu comes first (after the strike and 5 E: 54 draws, RandSeed 0x948338c0); then BALTHIR's turn starts beside SHARKMAN 2: "gets zapped!", 2d6 = 12 (71 -> 59), his turn ends with no menu (his initiative 0 in the turn list), and the next menu is CINDER's (62 draws, RandSeed 0xfde489b8). zap_strong: the same with BALTHIR's node 0 (his 0x5f) = (0xbf, 0, 0xff, 0), the strong blast the ENCHANTED AURAK (MONCHA 91) holds from its record: 8d8 = 47 (71 -> 24), CINDER's menu 68 draws past (RandSeed 0xec14039a). At each menu the RandSeed and its draws, whose menu it is (DS:ad67), the hit points and the explosion's facts are checked in the original, and the RandSeed, every record, combat block, turn list, effect chains and whole screen (pointer masked) agree with eclplay's stop. Result: AGREES, 52 checks, 0 differences (1.7 min). A mutant of the blast's 3d6 as 2d6 differs at the menu after 6 E (RandSeed, records, blocks, turn list, chains, screen). The 16d8 blast is repo-tested only (it would kill most of the party). Measured 2026-12-07 (reviewer's probe, from the implementer's `probe-blast.py`).
- `qclouds` (`dqk_fight.py`, part 39d, `make dqk-checks ARGS="--only dqk_fight-qclouds --jobs 2"`, COKBOX_DISPLAYS=174-177): the cloud spells' lay (`7fd8:09c4`) and the round's aging (`148f:2817`, `2766`) on the open ground (`wild_block(*WILD_GROUNDS[0])`), BALTHIR memorising the spell (`dqk_modify`, +0xce), E at every other party menu (`undead_b_original` with `typed_at`, the cloud list DS:c2d6 read at each compared menu by `qcloud_clouds`), each compared menu against eclplay's stop after the same keys. stinking: C, C (the Aim at once), Manual, three Up, one Left, T: the node at (28, 11), level 2 (BALTHIR's mage level), rounds 2, kind 0x1d, the four cells covered (kept 0x45 0x45 0x44 0x44); rounds 1 at the menu after 6 keys (round 0's end), gone after 12 with the cells back. cloudkill: C, C (begins casting), E, then at BALTHIR's Aim Manual, two Down, T: (29, 16), nine cells 0x1c but cell 5 (28, 17, terrain 0x24, a wall) kept and not covered; rounds 2 after 3 keys, 1 after 7, gone after 13. blade: C, C, E at three menus, then at BALTHIR's later Aim (the casting time) Manual, two Down, T: (29, 16), level 10 (his cleric level), rounds 30 (three times), kind 0x1b; 29 after 7 keys. At each menu the node (cell, level, rounds, kind, covered, kept) and the footprint's map cells are checked in the original, and the RandSeed, every record, combat block, turn list, effect chains and the whole map agree with eclplay's stop. Result: AGREES, 84 checks, 0 differences (2.0 min). A mutant of the keep test (rounds >= 1) differs at the menus after 12 and 13 keys (map, blocks, turn list). The texts at the round's end wait for no key. Earlier probes of these spells ended with `OSError: [Errno 5]`: DOSBox-X's `-time-limit` (in the game's seconds) while the probe waited for a trap its keys never reached (docs/dosbox.md). Measured 2026-12-07 (reviewer's run).
- `qsquare` (`dqk_fight.py`, part 39e, `make dqk-checks ARGS="--only dqk_fight-qsquare --jobs 2"`, COKBOX_DISPLAYS=170-173): the square test (`148f:12ab`) and the cough (0x1e, `7e76:01fb`) with BALTHIR's cloud spells laid on the party on the open ground (`wild_block(*WILD_GROUNDS[0])`, `dqk_modify`'s +0xce), `undead_b_original` with `typed_at` and `qcloud_clouds` as in `qclouds`, each compared menu against eclplay's stop after the same keys. stinking: C, C, Manual, two Left, two Up, T: the cloud at (27, 12) over TIMASALIN and ROLAND; at the lay TIMASALIN's save is made ("starts to cough", 0x1e for 5, "is coughing", AC 2 less) and ROLAND's fails ("chokes and gags from nausea", 0x1f for 3, his turn skipped); at CINDER's menu PgUp, Done, End: her step into (27, 12) runs the party's step square, her save made (0x1e for 2). cloudkill: C, C, E, then Manual, Left, Up, T at BALTHIR's Aim: (28, 13), nine cells over TIMASALIN, BALTHIR, ROARK and ROLAND, 1d10 each (all are level 7 and up). blade: C, C, E at three menus, then Manual, two Left, Up, T: (27, 13) over ROLAND, TIMASALIN and ROARK, rounds 30: one failed type 4 save, ROLAND "is cut by knives" (8d8). beside: C, C, Manual, two Right, T: a Stinking Cloud at (31, 14) on the SHARKMEN's way; they walk round it (to round 2's first menu). At each menu the node's cell, kind and rounds and the holders of 0x1e and 0x1f (id, minutes) are checked in the original, and the RandSeed, every record, combat block, turn list, effect chains and the whole map agree with eclplay's stop. Result: AGREES, 90 checks, 0 differences (2.4 min). Round two is counted (`QSQUARE_ROUND_TWO`, with `QSQUARE_ROUND_START_FIXED` on since e01154b): the menus after round 1's end with someone in a cloud (Cloud Kill's second 1d10, Blade Barrier's cuts with no save, the cough at a turn's start in the cloud, which says nothing); their combat blocks' +2 (may use) was 0 in the original and 1 in eclplay until the round's start read the marks (e01154b), and they agree now. Repo tests only: Cloud Kill's deaths and saves (every party level is 9 to 12, the SHARKMEN's 18), the undead, 0x8f and +0xc8 skips, the lost spell, the acid, and the computer's step into a cloud. Measured 2026-12-07 (reviewer's run).
- `dispel_clouds` (`dqk_fight.py`, part 39f, `make dqk-checks ARGS="--only dqk_fight-dispel_clouds --jobs 2"`, COKBOX_DISPLAYS=174-177): Dispel Magic's cloud walk (`7fd8:1271-13b2`) and its chance (`7fd8:10d9`) on the open ground (`wild_block(*WILD_GROUNDS[0])`), BALTHIR memorising Stinking Cloud and Dispel Magic (`dqk_modify`, +0xce = 0x22, +0xcf = 0x29), `undead_b_original` with `typed_at`. At the first menu C, C, Manual, three Up, one Left, T lays the cloud at (28, 11) (qclouds' stinking case); E elsewhere; at BALTHIR's round-1 menu (after 7 keys) C, C goes straight to Dispel Magic's Aim, which is itself a party menu (after 8 keys: typed together with C, C the aim's keys are not taken and the box times out), where Manual, three Up, one Left, T aims at (28, 11). Measured in the original: the walk reaches the cloud from its four cells (four draws); the caster level is BALTHIR's cleric level 10 against the cloud's 2, chance 90 (DS:c7e4 0x5a; DS:c7e5 stays 0, unread); the cloud goes: the list empty and the cells back (0x45 0x45 0x44 0x44) at the menu after 9 keys, and still so after round 1's end (13 keys). At the menus after 7 (the cloud with rounds 1, the cells 0x1d), 9 and 13 keys the original's state is checked and eclplay's stop after the same keys agrees (RandSeed, every record, combat block, turn list, effect chains, the whole map); eclplay says "The air clears a little..." once from 9 keys on. Result: AGREES, 32 checks, 0 differences (0.9 min). A mutant that skips a node already taken (rounds 0xff) differs at the RandSeed after 9 and 13 keys. Measured 2026-12-07 (reviewer's run).
- `useitem` and `eyes` (`dqk_fight.py`, part 50b, `make dqk-checks ARGS="--only dqk_fight-useitem --jobs 2"` and the same for `dqk_fight-eyes`): the battle's Use and the powers of readied items, from BALTHIR's first menu (seed ce7f005e) in one saved game (`put_items`: the items each member holds, ROARK a thief of 11). `undead_b_original` stops after each count of keys, and eclplay runs to the same keys, compared as `dispel_clouds` compares them (RandSeed, records, combat blocks, turn list, effect chains, and the items with `command_port`'s new `items=`). `useitem` (five counts): a wand of Magic Missiles on SHARKMAN 2 (the charge 2 to 1), WALKER's last Fireballs, ROARK's potion of Speed; at the fifth count (ROLAND's menu) the state is compared as at the others: the battle goes on past the aging report (part 50c; `aging_report` runs with the flag set), and eclplay's last line is its key wait as at the others. `eyes` (six counts): BALTHIR's cursed Eyes readied (the gaze, the stone, the turn over, rolls.item 0 after it), WALKER's menu where DS:bd91 is written 0 (`poke` in `undead_b_original`, decision 1 of DARK-QUEEN.md, so the seeds after it are the original's with it at 0), ROARK's other Eyes (0x8b) used, their aim left by Escape and "Abort Spell" Yes, and the round after.
- `aging` (`dqk_fight.py`, part 50c, `make dqk-checks ARGS="--only dqk_fight-aging --jobs 2"`): the aging report at a battle's end (`5045:012f`), a won battle after the clock's hundredth year (block 1: SAVE 9 9 5 23 29 11 99 into variables 5 to 11, ECL_CLOCK 1 0, so every record is a year older and the flag is set, on both sides). Five cases from saved game A with the ages one year below the ages wanted (`aging_fixture`): `nobody`, `veryold` (1590 not old, 516, 199 at race 5's limit), `one1` (ROLAND at 121 over race 6's 120, the others status 1), `none1` (200 over race 5's 199), `stale` (120 very old, then 1601 and 300: two deaths). At each key wait the original stops at (the entry's two keys, then the keys given back; the last wait of a case with a death is not answered, as the original crashes there) its RandSeed, variables, records (pointers masked), effect chains and screen (only the mouse pointer masked, the bar's "Press Return to continue." compared) are compared with eclplay's stop after the same keys. The RandSeed at each wait is measured (`AGING_SEEDS`). `stale` also runs eclplay one key more, to the results' key wait: mode 6, members 1 and 5 with status 8, inactive, 0 hit points. In `one1` the first member looked at is over the limit, so the original reads its "very old" byte, `[bp-0x33]`, before it is set: the flow holds the report there (`5045:01a2`) and writes 1 (`aging_pin`; it finds 0x07), because an interrupt just before the call can leave a 0. The state is read once the screen has been still for a second of the game's time: the kill's waits poll the keyboard too, so `box.waiting()` alone is true in the middle of the kill, one draw early (`1756582c` for `23057a5d` in `one1`). Measured when written: agrees; `one1` differs at all three waits with the very-old start false (restored). `useitem` (part 50b) ends at its fifth count as the others now: the battle goes on past the aging report.
- `reversed` (`dqk_fight.py`, part 53a, `make dqk-checks ARGS="--only dqk_fight-reversed --jobs 2"`): the reversed cleric spells the computer casts, on the open ground, the party's saving throws all 21, E at every menu, each fight at a RandSeed of its own. Three THENOL PRIESTs (RandSeed 0x15): Cause Disease's 0x22 (level 10) at the menu after 26 E, Cause Blindness's 0x21 after 27. Two SAHGN PRIESTESSes (RandSeed 8): Bestow Curse's 0x24 (2070 minutes) after 24 E, Curse's 0x02 (level 31, 5 of its 6 minutes left after the round's end) after 26. 0x21's and 0x24's level is 31, the byte of the address the box loads the game at, which the port takes (the flow checks that the box's address gives it). At each menu the RandSeed, records, blocks, turn list, effect chains and screen agree, nothing masked but the records' pointers.
- `spentwalk` (`dqk_fight.py`, part 53a, `make dqk-checks ARGS="--only dqk_fight-spentwalk --jobs 2"`): the timers' walk past a removal that takes away the node before the removed one. ROARK's nodes are 0xa2, 0xa3 (1 minute, flag 1) and 0x05 (5 minutes); at the menu after 6 E, past round 1's end, his chain is 0x05 (4), 0xa5, 0xa6 (2 of its 3) and 0xd5 in the original, and eclplay agrees on everything compared, as at the menu after 5 E.
- `acid` (`dqk_fight.py`, part 39g, `make dqk-checks ARGS="--only dqk_fight-acid --jobs 2"`, COKBOX_DISPLAYS=180-183): ROARK at 1 hit point in the dungeon (`fight_block(lower=4)`), his node 2 rewritten to 0x9c (`pools`) or 0x99 (`disarm`, `lost`), and TIMASALIN's Move into him answered Yes (`ALLY_YES_KEYS`) kills him; the turn's tail and the next combatant's stop (WALKER's menu; in `lost` SHARKMAN's dispatch `5045:0891`) are the stops. Measured in the original: pools 26 draws past the first menu (RandSeed 0x3039fd9a), disarm 15 draws (0x190b743f), no weapon lost (the d20 is 3, TIMASALIN's dexterity 19); at the tail ROARK dying at 0 hit points (status 5) with his node kept; the pools' cloud list holds three nodes, one per 0x46 cell of the map (kind 0x46, level 0, 1 to 6 rounds, covered and saved). lost: TIMASALIN's dexterity 6 (3 >= 6 - 3) and CINDER's, BALTHIR's, ROARK's and WALKER's 11 (their initiative bonus 0, so TIMASALIN keeps the first turn): "loses his weapon" (16 draws, RandSeed 0x7f26a01c, the wait's draw), his long sword the one lost weapon (DS:b415) and gone from his five items. At turn mark 01 the RandSeed, every record and combat block, the turn list, the effect chains, every record's items and the whole map agree with eclplay's stop. Result: AGREES, 39 checks. The won battle's end (`75cc:1297`) is not reached; `test_acid_disarm` covers the rest.

- `dqk_pointer` (`dqk_pointer.py`, part 51e, `make dqk-checks ARGS="--only dqk_pointer-walk --jobs 2"`, and the same for `dqk_pointer-strips`, `-own`, `-own_away` and `-own_foe`, COKBOX_DISPLAYS=174-177): Aim's Manual with the mouse, from TIMASALIN's command menu of the fight block (saved game A, the mouse on, `dqk_fight.MouseBox`). Each flow's steps are keys and clicks (`@x,y`, eclplay's `\mX,Y,1.`): `walk` clicks the map, the four strips and Exit; `strips` the bottom strip, Center, the map, a strip, Right and the map again; `own` the cursor's own cell (Target not in the bar), Next and Escape; `own_away` the same click on the empty cell east of her (Center then on that cell) and on an ally out of range; `own_foe`, on the open ground, on an empty cell beside a foe in reach (Aim's Target gone, back after a Manual left by Escape) and on a foe out of range. After each step the original's cursor (DS:a943, a945) is checked against the cell the walk leaves (the brief's values), the screen (pointer and cursor in it) against the port's, and the view's corner (the far pointer at DS:bedb), the RandSeed (DS:ca0e) and the port's last menu line. The port runs once per prefix of the steps. Measured: all five flows agree with the original (walk 7 steps, strips 9, own 5, own_away 9, own_foe 12), the cursor at each brief cell.
- `dqk_demo` (`dqk_demo.py`, part 51f, `make dqk-checks ARGS="--only dqk_demo-whole --jobs 2"`, and the same for `dqk_demo-won`, `-fire`, `-escape` and `-begin`): the demonstration from main's menu, RandSeed set there, with no saved game. The original plays the same draws each time (measured twice), so exact seeds are compared: `whole` (0x3039: 3fa12640 as the battle begins, bcec6959 at main's menu after it; the party is lost in round 4) and `won` (0x4fe65f2f: 2cee593e, 9c5226c8; the enemies fall in round 5) and `fire` (1423: f84e141e, 66baa468; a FIRESHADOW immolates with nine beside it in round 5's turn 3, after which the original as shipped hangs, so this flow's is a copy of DQK.EXE with that routine's frame made longer, five bytes), each with RandSeed at every round and turn, read from the original as it plays, against eclplay's `--battle-polls`, and the field and the places at the first turn; `escape` (Escape typed in round 1's turn 7: the turn the battle ended after is read from the original and given to eclplay's `--escape-at`) and `begin` (typed as COMBAT runs, before the first turn: the round has none). All compare main's menu, the variables, the mode, the party (none) and RandSeed there. Not compared: the poll that sees the Escape (nothing is drawn between two of them in a turn), the battle's screens and the waits.

`touches` (part 38f, `dqk-38f-touches`): no flow; repo tests only (`test_touch_stone`, `_stun`, `_stunned`, `_bite`, `_shock`, `_giant`, `_plus3` in `test_queen_fight.c`). None of the seven ids has a shipped source to reach it, so a flow could only plant them on a member's node (`dqk_modify`, as 35b's 0x84 on BALTHIR); that optional flow was skipped. 0x91 is in no event list (DARK-QUEEN.md's open findings), so even a planted 0x91 would run nothing in the original. The unmeasured cases the brief named (0x41 at SKEL WARRIOR 24, 0x91 at BLACK DRAGON 46, 0x4b at ETTIN 47) are not run.

`mages` (`mages`, in `main`'s flows after `undead_d` and before `draconians`; `mages_fire`, `mages_cold`, `mages_armour`, `undead_a_hold` for the guard) is part 36c's mages and the BAKALI (0x79 and 0x6c `7e76:0ad9`, 0x7a `78e4:20c9`, 0x7b `78e4:20dd`, 0xc0 `78e4:4207`). Four cases, each against eclplay's stop after the same keys or its turn mark taken by number, comparing RandSeed, records, combat blocks, the turn list, the effect chains and (the strikes) the screen. `fire`: BALTHIR's node 1 rewritten to 0x79 (`dqk_modify`), his strike at SHARKMAN 2 by Aim's Target (`AIM_TARGET_KEYS`) on the open ground (`wild_block(1, 0)`): the next menu (WALKER's) is 12 draws past BALTHIR's first menu (RandSeed `a37eb592`), and SHARKMAN 2's hit points go from 78 to 68 (`0x4e -> 0x44`: the strike and the fire touch's 2d6 after its save). `cold`: Cone of Cold at BAKALI FIGHTER 2 (record 7, the real fixture MONCHA 53, on `wild_block(1, 0, monster=53)`) with `cone_save()` and undead_a's keys (C, C, E, N, T, `band_a1_run`): the tail is 30 draws past the menu (RandSeed `6eacbbd8`), BAKALI FIGHTER 2 66 -> 45 (the cold's fifth), BAKALI FIGHTER 1 (record 6) keeps 66, and eclplay's turn mark 03 agrees. `guard`: WALKER's node 0 rewritten to 0x7b, band_c1's Hold Person cast on him (undead_a's `hold_8e` with 0x7b for 0x8e): measured in the original, 8 draws past the menu (RandSeed `3cee8796`, the same as the 0x8e case), WALKER not held and keeping his 0x7b, BALTHIR's +0xce 0x97 forgotten; turn mark 03 agrees. `armour`: BALTHIR's strike at THENOL WIZARD 2 (record 7, the real fixture MONCHA 41, `wild_block(1, 0, monster=41)`) by Aim's Target: 6 draws past the menu (RandSeed `35e90ff0`); the struck wizard's AC 50 -> 61 and its AC behind 48 -> 52, record 6 unchanged. Both come from event 0x0b's list in order: the wizard's own 0x11 (Shield, `78e4:02b9`, before 0x7a in the list and the chain) raises an AC below 0x39 to 0x39 (57), then 0x7a adds 4 to AC (61) and AC behind (52); the stats recompute before the event (`177e:0be2`, `attack.c`'s `stats`) dispatches no event and leaves AC behind at 48, so it gives an AC at or below 0x39. So 0x7a's +4 shows on both bytes, and eclplay agrees on the whole record. Run it with `make dqk-checks ARGS="--only dqk_fight-mages --jobs 2"` (COKBOX_DISPLAYS=180-183 in the dev container): AGREES, as recorded (1.9 min). The first run differed only in the armour's expectation (it took the AC gain as 4), fixed in the flow.

`engulf` (`engulf`, in `main`'s flows after `mages` and before `draconians`; `engulf_cold`, `engulf_strike`, `engulf_mound`, `engulf_squid`, `engulf_stops`) is part 37c's engulf, the mound's damage and the squeeze (0xad, 0xae, 0xaf, 0xb0, 0xd0, 0xb1, 0xb2, 0xb3). Each case is the original against eclplay by number, as `undead_b_real`. `cold`: band b4's Cone of Cold at SHAMBLING MOUND 2 (record 7, MONCHA 39, `wild_block(*WILD_GROUNDS[0], monster=39)`, `cone_save()`, `band_a1_run`): the tail is 31 draws past BALTHIR's menu (RandSeed `8af21e39`), MOUND 2 49 -> 41 (0xae's half on a failed save), MOUND 1 keeps 49. eclplay's turn mark 03 agrees (RandSeed, records, combat blocks, turn list, effect chains). `strike`: BALTHIR's strike at MOUND 2 by Aim's Target (`AIM_TARGET_KEYS`, saved game A unchanged, `mages_strike`): WALKER's menu is 4 draws past BALTHIR's (RandSeed `1ad549da`), MOUND 2 49 -> 46 (the 7 halved by 0xaf). `mound`: E at every menu, the original's menus after 22 and 24 E: MOUND 1 (record 6) engulfs WALKER (record 5) between 21 and 22 E. At 22 E WALKER holds 0xb2 (value 6) and 0xb1 (value 2) at 5 hit points, and MOUND 1 holds 0xb3 (value 6, flag 1); RandSeed `c88f5358` (158 draws past BALTHIR's first menu) at 22 E and `9ccb1c2b` (31 more) at 24 E. Probed in the original to 30 E: no engulf at 21 E or 12 E, the first at 22 E. Also compared at 25 E (WALKER's turn begun: his 0xb1 counted down to 1 at event 0x0f; RandSeed still `9ccb1c2b`) and 29 E (ROLAND's menu, RandSeed `e1816a5b`, 16 draws past 25 E): MOUND 1's squeeze (0xb3 at its fight turn, from behind) dropped WALKER with its first blow (8 against his 5 hit points), so its own `51c2:0c11` ended the mound's turn (the strike had an attack left), and the drop path took 0xb2 and 0xb1 off WALKER and 0xb3 off the mound (its release first); eclplay agrees at both. `squid`: GIANT SQUID x2 with E at every menu, compared at 10 E and 12 E (RandSeed `ba899cc` at 10 E, 138 draws past the first menu; `84b73595` at 12 E, 73 more). At 10 E WALKER holds 0xb2 and 0xb1, SQUID 2 holds 0xb3. At 12 E WALKER is dead (0 hit points, inactive) and his 0xb2 is gone, while his 0xb1 and SQUID 2's 0xb3 stay. The reading: WALKER died of another blow, not the squeeze, since a squeeze that killed him would have run its release (0xb1 and 0xb3 off), and the original did not. The kill (`148f:00d4`, `148f:1b66`) removes the battle-only effects (DS:00a2): 0xb2 (its flag 0, no handler in the list) goes, and 0xb1 stays, as eclplay's `cok_combat_kill` also leaves it (the 12 E chains agree). The blow that killed WALKER between 10 and 12 E is not identified. Every stop agrees with eclplay: RandSeed, records, combat blocks, turn list, effect chains and the screen where taken. Run it with `python3 tools/dosbox/checks/dqk_fight.py --flows engulf` (or `make dqk-checks ARGS="--only dqk_fight-engulf --jobs 2"`): AGREES, 71 checks (3.7 min), with COKBOX_DISPLAYS=180-183.

`golem_fire` (`golem_fire`, in `main`'s flows after `mages` and before `draconians`; `golem_cone`, `golem_strike`, `golem_wizard`, `golem_minion_fire`) is part 37a's IRON GOLEM and fire monsters (`78e4:1115` 0x4f, `2214` 0x86, `2228` 0x87, `1b39` 0x70, and the rows 0x3c, 0x5d, 0x7d and 0x4c; 0x85 has no flow). Five cases, each against eclplay's stop after the same keys or its turn mark taken by number. `cold`: Cone of Cold (`cone_save`, `band_a1_run`'s keys C, C, E, N, T) at IRON GOLEM 2 (record 7, MONCHA 23, `wild_block(1, 0, monster=23)`): the tail is 25 draws past BALTHIR's menu (RandSeed `28390bdf`), both golems keep 80 (type 0x0a: no heal, no slow, the cone's damage cancelled); eclplay's turn mark 03 agrees. `minion cold`: the same cone at FIRE MINION 2 (MONCHA 70): the tail is 40 draws past the menu (RandSeed `ff9d6e76`), FIRE MINION 2 goes 27 -> 0 with status 6 and inactive (the cone doubled), FIRE MINION 1 keeps 27; turn mark 03 agrees. `strike`: BALTHIR's strike at IRON GOLEM 2 by Aim's Target (`AIM_TARGET_KEYS`, `undead_b_strike_run`): WALKER's menu is 4 draws past BALTHIR's first (RandSeed `1ad549da`), IRON GOLEM 2 keeps 80 (the need 0x3c: no damage). `wizard`: BALTHIR's strike at DARK WIZARD 2 (MONCHA 50). A DARK WIZARD (initiative 9) acts first, and its fireball at the party (BALTHIR 106 -> 61, 'CINDER' killed) comes before BALTHIR's first menu, so the case waits for that menu with `to_menu`'s `computer_first`: the hold again until DS:ad67 is a party member's and RandSeed stays put (the fireball's timed texts stop the polls as the menu's spin does, so the plain 1.5 s hold read RandSeed in the middle of the fireball, 2553-2556 draws from the seed: the old flake). BALTHIR's first menu is at RandSeed `f48eb1e5` (2724 draws), WALKER's menu 6 draws later (RandSeed `af3b9cef`); at both the wizards are at 37 and BALTHIR at 61; DARK WIZARD 2's 0x1c node value goes 0x74 -> 0x54 between them; the whole record set, blocks, turn list, chains and screen agree at WALKER's menu. The 6 draws are the strike, which loses one of DARK WIZARD 2's images ("lost an image": 0x1c, ahead of 0x70 in the chain, cancels the damage), so 0x70 runs on 0 damage and zaps no one: the case shows the row runs (no stop), not the zap, which is repo-tested (`test_golem_fire_shield`). `minion fire`: Fireball (`undead_c`'s fire keys C, C, E, T, Fireball memorised) with FIRE MINION x2: T takes the aim's first target, BALTHIR's own cell, so the burst hits the party (BALTHIR and WALKER 9 each, TIMASALIN and ROLAND 4), not the minions: the tail is undead_c's (127 draws, RandSeed `c9f3f259`), both minions stay at 27, and eclplay's turn mark 03 agrees (records, blocks, turn list, chains). 0x87 is not reached by any case: the byte heal and "is healed" are repo tests (`test_golem_fire_fed`). Run it with `make dqk-checks ARGS="--only dqk_fight --flows golem_fire"` (`COKBOX_DISPLAYS=170-173`). It AGREES in 3 runs in a row (`--only dqk_fight-golem_fire --jobs 2`).

`draconians` (`draconians`, in `main`'s flows after `mages` and before `breath_cone`; `draconians_grip`, `draconians_venom`) is part 36d's living powers (the BAAZ's grip 0xbb, `78e4:3f58`, and the KAPAK's venom 0xc7, `78e4:4830`). Two cases, each the original's stop against eclplay's stop taken by number (never by RandSeed). `grip`: the dungeon, ROARK's node 2 (his 0x2f) rewritten to 0xbb (`dqk_modify`), TIMASALIN's Move into ROARK answered Yes (`ALLY_YES_KEYS`, undead_c's bonus keys). ROARK takes 6 (a multiple of 3, adjacent), so the grip's d20 is drawn; TIMASALIN's dexterity is 19, the d20 falls below 16, and she keeps her weapon (the records agree with eclplay's, which a loss would break). Measured: TIMASALIN's menu at RandSeed `1756582c`; the stop 5 draws past it at `476726e9`; ROARK 0x62 -> 0x5c (6). Turn mark 01 agrees: RandSeed, records, combat blocks, turn list and effect chains. `venom`: BALTHIR's node 1 rewritten to 0xc7; his strike at SHARKMAN 2 by Aim's Target (`AIM_TARGET_KEYS`) on the open ground (`wild_block(*WILD_GROUNDS[0])`, `undead_b_strike_run`'s keys and screen). Measured: SHARKMAN 2 saves (no 0x34) and takes 7 (0x4e -> 0x47); WALKER's menu is 5 draws past BALTHIR's, at RandSeed `b1457e83`; the RandSeed, records, combat blocks, turn list, effect chains and the whole screen (the pointer masked) agree with eclplay's stop after the same keys. Unmeasured in DOSBox-X: the grip's loss (the d20 at or above dex - 3: only the repo tests reach it; a fixture was not tried), and the venom's failed save (3d6 and the paralysis: the repo tests). Run it with `make dqk-checks ARGS="--only dqk_fight-draconians --jobs 2"` (`COKBOX_DISPLAYS=184-187`): VERDICT AGREES in 0.7 minutes.
`greenfire` (`greenfire`, in `main`'s flows after `draconians` and before `breath_cone`; `greenfire_skin`, `greenfire_strike`) is part 37e's FIRESHADOW skin (0xc5, `78e4:4596`). Two cases. The skin: BALTHIR's strike at FIRESHADOW 2 (record 7, MONCHA 40, `wild_block(*WILD_GROUNDS[0], monster=40)`, undead_b's `AIM_TARGET_KEYS` keys and screen, saved game A unchanged). The original's WALKER's menu is 4 draws past BALTHIR's first (RandSeed `1ad549da`), FIRESHADOW 2 goes from 62 to 55 (BALTHIR's weapon has a bonus, so the skin keeps the blow), and FIRESHADOW 2 holds 0xc5. eclplay's stop after the same keys agrees on RandSeed, records, combat blocks, turn list, effect chains and the whole screen. The melee: the pair of FIRESHADOWs (MONCHA 40, records 6 and 7, `wild_block(*WILD_GROUNDS[0], monster=40)`, E typed at every party menu, `undead_b_original`, no strike of ours) has no 0xc4 node at the menus after 1 to 11 E; at the menu after 12 E record 5 holds 0xc4 (one minute, value 255, flag 1: the touch 0xc9's node), its hit points go from 69 to 33 and record 3's from 96 to 82. The case is that menu: RandSeed `dc324493` (181 draws past the first menu), the 11 and 12 E hit points, record 5's 0xc4 alone, and eclplay's stop after 12 E agrees on RandSeed, records, combat blocks, turn list, effect chains and the whole screen. Not in the flow: the burn (0xc4 at the next round's end, after the case's menu; the timer walk was measured in the review of part 37e, 0xc4 put on members by `dqk_modify` with SHARKMEN on the open ground, DARK-QUEEN.md's open findings), and the bare skin (a bonus-0 or unreadied weapon: 0 damage; unmeasured: a striker with no readied weapon was not found in saved game A). Run it with `make dqk-checks ARGS="--only dqk_fight --flows greenfire --jobs 2"` (`COKBOX_DISPLAYS=190-193`): VERDICT AGREES, both cases (2026-12-06).

`pudding` (`pudding`, last in `DEFAULT_FLOWS` and after `spore` in `main`'s dispatch; `pudding_skin`, `pudding_counts`, `pudding_disir`) is part 37g's BLACK PUDDING and DISIR (`78e4:4223`, `3e36`, `49e4`). Each case is compared with eclplay's stop (RandSeed, records, combat blocks, turn list, effect chains, the screen), as `breath_cone` does. The skin: BALTHIR's strike at BLACK PUDDING 2 (record 7) by Aim's Target, WALKER's menu 4 draws past his (RandSeed `1ad549da`); the struck pudding keeps its 45 hit points (0xc1: no damage). The dissolve: the real PUDDINGs (MONCHA 1) with E at every menu, the menu after 12 E compared (RandSeed `4f150f74`), with every record's items (`undead_b_original`'s `items`, eclplay's `--items`): by then the PUDDINGs' touches have lowered BALTHIR's and WALKER's armour three times (eclplay says "is Disolving" three times; the flow checks at least one), and the lowered bonuses agree with the original's. The texts' names are not on the compared screen: the repo test pins them. The DISIR: two real DISIRs (MONCHA 93) with E at every menu, the menu after 12 E compared (RandSeed `c54ce798`). Nobody is crippled at 12 E in the original: the DISIRs' four swings all miss BALTHIR, so 0xce never runs and this case measures none of 37g's code (it only shows the DISIRs' fight runs as the original's). The cripple (0xcf) is not checked: the flow prints a note there, and the venom and the cripple are repo tests only. eclplay runs out of keys at each menu, so the port reaches no undefined stop by 12 E; the fire (0xcd) has no case (no fire caster in saved game A). The flow's result: 28 checks agree, 0 differ (2026-12-06, 2.0 min). Run it with `make dqk-checks ARGS="--only dqk_fight-pudding --jobs 2"` (`COKBOX_DISPLAYS=200-203`).

`resist` (`resist`, last in `main`'s flows; `resist_cone`) is part 36e's magic resistance (`148f:02ed`, the roll at events 6 and 9). Band b4's Cone of Cold (`cone_save`, `band_a1_run`: C, C, E, N, T) at the second monster of two kinds, on the open ground: SPECTRAL MINION (MONCHA 21, magic resistance 20; the cone's chance 30 at mage level 9) and SKEL WARRIOR (MONCHA 24, magic resistance 90, chance 100). The original's tails: the minion's 31 draws past BALTHIR's menu, RandSeed `8af21e39`, MINION 2 (record 7) 92 -> 75 (not resisted; MINION 1 keeps 92); the skeleton's 26 draws, RandSeed `1a4caa3c`, SKEL WARRIOR 2 keeps 60 (resisted: the damage word 0). Each compares the tail's hit points, the record 7 chain (unchanged), BALTHIR's +0xce 0xdc, and the tail with eclplay's turn mark 03 (RandSeed, records, blocks, turn list, effect chains). Run it with `make dqk-checks ARGS="--only dqk_fight-resist --jobs 2"`.

`spiders` (`spiders`, after `resist` in `main`'s flows; `spiders_real`, `spiders_check`) is part 37b's spiders' poison and the UMBER HULK's gaze (`7e76:05b9`, 0x40, 0x56 and `78e4:0f6b`, 0x46). Two real monsters on the open ground (`wild_block(*WILD_GROUNDS[0], monster=N)`, saved game A), E typed at every party menu (`undead_b_original`). WHISPER SPIDER x2 (MONCHA 3, 0x56 on its hits) is compared with eclplay's stop after 2 and 6 E: at 6 E WALKER KEYS (record 5) holds 0x37 (0, 0xff, flag 0), hit points 0, inactive and status 6, poisoned and killed. UMBER HULK x2 (MONCHA 12, 0x46 on the computer's turn) is compared at 10 E: BALTHIR holds 0x23 (12 minutes, value 1, flag 1). Each stop compares RandSeed (the draws since the last stop), records, combat blocks, turn list, effect chains and the whole screen (the pointer masked), the marks taken by number as `undead_b`'s. Not in the flow: the hulk on a 0x7e holder and the ENORMOUS SPIDER's second-slot 0x40 (repo tests). Result: AGREES (2026-12-06). Run it with `make dqk-checks ARGS="--only dqk_fight-spiders --jobs 2"`.

`rare` (`rare`, after `spore` in `main`'s flows; `rare_cone`, `rare_aim`, `rare_hoopak`, `rare_drained`, `exe_patched`) is what the original does badly and the port goes on from, about 2 minutes. Cone of Cold at mage levels 9 and 2 and Fear aimed at BALTHIR's own cell (C, C, E, T), the original as shipped: RandSeed, records, blocks, turn list, chains, combatants and the screen after T. Aim by WALKER with the other five unconscious before the battle in the dungeon (his size 0), against `DQK.EXE` whose quit to DOS (`52db:34ae`) is jumped over: the same at each of A, Next, Prev, Center, Manual, Escape twice and Guard. BALTHIR's strike with the Hoopak's effect and his weapon not readied, against `DQK.EXE` whose bonus is then 0 (the `je` at `7e76:0c43`): SHARKMAN 2 78 -> 66. A WRAITH's touch on WALKER with no level (21 E): the same but for WALKER's experience, which the original reads far past his record. `dqk_levels`' flow `ranger` (BALTHIR, cleric 10 and ranger 11, and WALKER, ranger 15, two levels each by a script) and `dqk_magic`'s `mighty` (Giant Strength at a base of 21, against `DQK.EXE` with the unset value made 121) belong with it.

`spore` (`spore`, last in `main`'s flows after `resist`; `spore_burst`, `spore_cure`) is part 37f's GAS SPORE. The burst: BALTHIR's strike at GAS SPORE 2 (record 7, 1 hit point; `wild_block(..., monster=6)`, saved game A unchanged) by Aim's Target (AIM_TARGET_KEYS, `undead_b_strike_run`): WALKER's menu is 37 draws past BALTHIR's (RandSeed bbe9a2e3); GAS SPORE 2 goes 1 -> 0, status 6, inactive; BALTHIR 106 -> 95; only those two change hit points. eclplay's stop after the same keys agrees (RandSeed, records, blocks, turn list, effect chains, screen). The cure: 0xb9 (0x5a0 minutes, value 0xff, flag 1) on BALTHIR's node 1 with Heal memorised and his hit points at 0x50 (band c6's save), C, C, T on the open ground (`band_c4_enlarge_run`): the tail is 14 draws past the menu (RandSeed 5a5d8ae8), BALTHIR at 0 hit points, status 6, inactive, no 0xb9; eclplay's turn mark 01 agrees. The crowd (`spore_crowd`, 2026-12-27): ROARK with 0xb6 for his 0x2f and 1 hit point, E at every party menu, 20 HUGE BATs (or 3 GAS SPOREs and 15 HUGE BATs) round the party; he dies at the sixth E with thirteen (or ten) in his burst. The original runs with a longer frame there (`spore_longer_frame`, five bytes of a copy of `DQK.EXE`): RandSeed, records, blocks, turn list, chains and screen agree with eclplay after 5, 6 and 8 E, and every one of the thirteen (or ten) is hurt. As shipped it spares the ninth and tenth, and hangs with thirteen. The touch (0xb8) is covered by the repo tests only: no short run reaches a spore's blow.

Repo only, no flow: part 38h (`dqk-38h-claws`) adds 0x74, the blade by form (`78e4:1df6`, event 4), which no shipped source adds (games.md, part 38h). Its repo tests are `test_claws_forms`, `_default`, `_row` and `_strike` in `tests/test_queen_fight.c`.

`dqk-38i` (no flow: repo tests only): part 38i's side changes, the turncoat (0x6b, `7e76:09e8`) and the berserk side (0x88, `78e4:227f`), are checked by `test_sides_*` in `test_queen_fight.c` alone. Neither id is added by a shipped source (part 38's decision 3), so no DOSBox-X flow reaches them; the stops they cite (the empty list's stale pick, `dqk 7e76:0a79`; a battle with no block, `dqk 78e4:22c2`) are unmeasured.

`view` (`view_check`, last in `commands`) is V at TIMASALIN's first menu (`view_original`: the menu trapped at `5045:0cd7`
for the rebuilt menu, Escape typed on the sheet). Checked: the sheet's bar is "Items Drop Exit" (TIMASALIN has items and
steel, so no Trade in combat), eclplay out of keys there, and the sheet's screen agrees with the original's (its mouse
pointer, the shield at the corner, is masked with `SHEET_POINTER`, the box the only pixels that differ). After Escape the original draws nothing
past the menu (RandSeed unchanged, 0 draws), DS:ae27 is 1 at the menu before V and after the Escape (`177e:1ad1`; already 1 at the menu, so this does not show the store), and the command menu is built again: eclplay
builds it twice, ends out of keys there, and the records, blocks and turns agree; the screen once the trap is given back
agrees with the pointer masked (`MENU_POINTER`). That screen having no colour difference is what leaves `5837:00e4` (the
mode 5 tail) unported. eclplay's runs are "V" and "V\\e" from the first menu. The keys running out in the sheet,
the weapon attacks' value and Spells have no run: the repo tests (`test_view_combat`) check them.

The six MONCHA
ids the later combat parts check (`MONCHA.GLB` through `cok_monster_read`'s records, unpacked; hit points
are the base 0xc0, AC 0xbb, THAC0 0x87, size 0x8a, movement 0x90, undead 0x5c, magic resistance 0xcc):

- 64 SHARKMAN, a plain melee: size 1, THAC0 54, AC 54, movement 12, hit points 78, 4 attacks 1d6,
  no effects, no items (the flow's monsters, in two).
- 49 MINOTAUR, an archer and size 2: size 2, THAC0 54, AC 54, hit points 71, 1d4; items Two-Handed
  Sword (type 20), Long Bow (24), Arrow (30), Mail Plate (36).
- 41 THENOL WIZARD, a caster: size 1, THAC0 49, AC 50, hit points 40, 2 attacks 1d2; a mage of 22
  (class levels [0,0,0,0,0,22,0]), 22 spells, effects 0x11, 0x1c, 0x29, 0x14, 0x39, 0x7a; items
  Dagger (4), Dart (5).
- 37 ZOMBIE, an undead: size 1, THAC0 44, AC 52, movement 6, hit points 9, undead 2, 1d8,
  effects 0x62, 0x8d, 0x9e, 0x9f, 0x8f.
- 36 WRAITH, a level drainer: size 1, THAC0 45, AC 56, movement 24, hit points 27, undead 7, 1d6,
  effects 0x67, 0x65 (the drain, 7e76:093b), 0x62, 0x5c.
- 45 RED DRAGON, a dragon: size 4, THAC0 54, AC 61, movement 24, hit points 88, 4 + 2 attacks 1d8+4,
  effects 0x49, 0x64, 0x54 (the breath), 0x18.

Saved game A's six members (`DQKAssets/SAVE/*.QCH` in the order of `SAVGAMA.QSV`; race as the sheet's
list, class as its list, the class levels as the record's seven, the spells known and the spells a
day, rows 1-4): ROLAND OF DUST (ROLANDOF: Human, class 1 Knight, levels [0,11,0,0,0,0,0], no spells);
TIMASALIN (Qualinesti Elf, class 9 Cleric/Fighter/Mage, levels [9,0,9,0,0,8,0], 51 spells known,
spells a day [6,6,4,3,1] [5,3,3,2]); 'CINDER' (Qualinesti Elf, class 9, levels [8,0,9,0,0,8,0], 49
known, a day [6,6,4,3] [5,3,3,2]); BALTHIR NOMOON (Silvanesti Elf, class 10 Cleric/Ranger, levels
[10,0,0,0,10,0,0], 45 known, a day [6,6,4,4,2] [2] [1]); ROARK 'CROAKER' (Hill Dwarf, class 14
Fighter/Thief, levels [0,0,9,0,0,0,10], no spells); WALKER KEYS (Kender, class 12 Cleric/Thief,
levels [10,0,0,0,0,0,12], 28 known, a day [6,6,3,3,2]). No member has any spell memorized (the
record's memorized block is 0 in all six).

The original's fight: LOAD MONSTER (6c70:29a3) only registers the monsters (the flag at DS:bd4e, one icon slot more
at DS:ad6b, the slots from 8); COMBAT's monsters branch (6c70:2d82, through 29fc) appends their records, one per
slot, and then 6c70:170e appends ten GORGONs (MONCHA 20: DS:75aa[2 * var 0x3a], which is 0x14 with var 0x3a = 0),
each with an icon slot (6c70:1a3b). Placement (59c7:1d34-1d94) drops the GORGONs (size 0: unlinked and freed),
so at the first turn c6f1 is 12 (the two SHARKMEN and the ten GORGONs appended) and the list holds the party's
six and the SHARKMEN. The loads need LOAD FILES first: the shipped block 4 runs LOAD FILES 4 4 before its dragons
(8066), and block 7 runs LOAD FILES 26 1 (803e; in the box that block ends at once, so the flow uses block 4's).
Without LOAD FILES the fight stalls before placement, so the GORGONs stay on the list in those runs. During
APPROACH (8a8b:120f, then 19a4:0361 loading 8X8DB.TLB from disk 2) the bottom bar shows "INSERT DISK 2 AND PRESS A
KEY" (or "DISK READ ERROR"), the game waiting in 217e:03f2's loop, which prints the prompt (217e:0005) and loops
while its test (217e:01e3) returns 0. Once COMBAT starts, the monsters' loader (5837:00f1, then 19a4:06bf) fails a
read ("Disk read error") and 293f:0236 prints "LBIBase: Invalid Library File", which waits the same way. The disk
prompt is not a missing file. The review's reading (not re-traced here): APPROACH's view draw (8a8b:0874-0959)
loads the wall sets of slots 0-2 from the map buffer's header through 8a8b:119d, which names the library record
by the wall set's id ("8X8D%c": 'b' for ids below 10, then the record is the id); without LOAD FILES the buffer
is empty, so the wall set is 0, and 8X8DB.TLB has no record 0 (its ids run 1-9). After LOAD FILES 4 4 the header
reads 11 11 09 03 11 11 07 04. With LOAD FILES the slot tables read the same at 'monsters' and at the end, and
the first turn's list holds the two SHARKMEN (the flow's checks).
CLEARMONSTERS (5f07:07fe) calls 75cc:151b, which clears DS:c2ed (the undead count), DS:c6f1 and DS:bd4e and sets
the next icon slot DS:ad6b to 8, then 63ee:0002, which frees the treasure pool (the shared clear, as Champions'). It
does not clear the slot tables: DS:c7be + slot (icon), DS:c7c4 + slot (id) and DS:c7ca + slot (count), for slots 8
to 13 (6c70:29ac-29ee; COMBAT reads slots 8 up to DS:ad6b, 2d82). Nothing below slot 8 is read, and nothing in the
tables is stale: a slot is written by LOAD MONSTER before 2d82 reads it. DS:c7c4 + 2 is DS:c7c6, slot 8's icon (0x40,
the id the block passes as the icon).

The sound (round 4). The fight runs with the sound off. DQK.CFG's sound word (its u16 at 2) is 6, none, as
INSTALL writes it (`dqk_fight_lib.files`, `SOUND_NONE`); the sound driver's setup (1fd3:000b) compares DS:acd8
(that word) with 6 and skips the driver for it. With the sound on (the shipped 3, the Sound Blaster), a probe of the
setup block to the first turn with no freeze (dqk_fight's entry, the purge counters read at SEED and at the trap) read
20 draws past SEED in each of four runs here, the same seed (0xbd9c66b5): 9 purges (DS:d9ba + DS:da8c) and 11 other
draws, so the draws less the purges are the sound-off count of 11. The purges explain the extra draws in these runs.
Two things are not settled: an earlier note here had 11 draws in six sound-on runs (not reproduced by this probe, which
counts the purges as draws), and round 3's 18 draws (no run here gave 18; the cause of 18 is not traced). With the sound off the count
is 11 in five of five runs, and the callers are the same in each: every draw reaches 1df9:044d (random(n), which
calls 2102:0234 at 1df9:0453) from 148f:1988, which 8 draws reach from 5045:0624 (through 52db:0004 and 52db:013b)
and 3 from 5045:04d6 (called from 5045:064c). 27fa:05f8, which the scope's name pairing put beside the sound, is not the sound: it is the
battle's movement (27fa:0b20, called by the path walker at 2a3d:04e7; its retry picks an entry of the far-pointer
table at DS:d9bc by DS:da80 and draws random(3) through 27fa:0f14 when the point is off the battlefield), and it
drew in none of the runs here. Until the sound's timing is traced (step 5), fight checks run with the sound off.

Death Knights of Krynn, read headless (see [Games](games.md#games)), is checked by
`tools/dosbox/checks/dkk_views.py`, which `make dkk-checks` runs
(`run_all.py --set dkk`) or `python3 tools/dosbox/checks/dkk_views.py` (about a
minute; DOSBox-X in EGA mode, and two views in CGA mode). It compares,
with `daxcompose` and `eclplay --game death-knights`, the title's first two
pictures (`TITLE` records 1 and 2, whole screens); the first text of the
game where `DKKAssets/SAVE/SAVGAMA.PTY` resumes (ECL1 block 16 over the
overland map: the whole screen, the big picture's frame with the moons,
the map with the cursor, the text window and the menu's row); and the 3D
view with the adventure screen's frame around it (all but the party list
and the status line, cells 17-38 of rows 1-15, which need a party, the
text window and the menu's row) in four places of ECL1, the outpost's gate and a hall
(block 36, wall set 1 from `WALLDEF1`, `8X8D1` and `BACK1`) and the city's
street and a building (block 32, wall set 2 from the files of 4), out of
doors (`SKYGRND`'s ground) and in (`BACK`), facing each way the party turns
there (Move mode): nine views, and the gate's and the hall's first again
in CGA mode. The port could not load Death Knights' saved games when it
was written, so each place is a copy of `SAVGAMA.PTY` with the place written in
(the script says where), which the original resumes; the port runs the
block's load vector from `LOAD FILES` with its code patched (`--start`,
`--set` on the code) to stand on the same square, facing the same way, and
stop once the view is shown. All agree, 0 pixels in each region, after two
fixes the check found: `SKYGRND` and `BACK` are drawn opaque (loaded
without a mask, `DS:42d0`'s 0, not with colour 0 or the sky's
transparent), and the overland cursor too (its colour 13 drawn). With the
frames (see [Death Knights](games.md#death-knights)), after two more: the frame's tile set keeps its
colour 13 (loaded with 0 transparent, `70eb:002f`: the middle moon's
magenta), and the CGA backdrop has no line row and draws the pictures
(`6d21:0177`). The saved game copies carry the moons' phases the port is
given (`--set` 0x4cf9-0x4cfb); in block 32, whose script does not draw the
frame again after eclplay's first, they are the port's own at the start,
0.

Its front end, `tools/dosbox/checks/dkk_start.py` (about four minutes;
see [Death Knights' front end](start-menu.md#death-knights-front-end)), plays the same keys in the original and in
`eclplay --start-menu` through three flows: the title and Load, Save and
Begin of `DKKAssets/SAVE`'s game A, its first texts and camp (with the
party list); Load from Champions (the `SAVE/` games with their bank set);
and Remove, Add, Drop until no one is left. Each screen agrees, 0 pixels,
after four fixes it found: the camp's first line is Death Knights' own
(`the party makes camp`, `text.camp`), the questions' prompts are light
magenta (`6a69:2048`), the list goes back to its first row when the last
Drop ends the game, and the roster's erase takes the `.WIZ` too
(`46b2:09dc`). The saved games, vaults and characters agree but for the
original's stack bytes and pointers.

Its fights, `tools/dosbox/checks/dkk_fight.py` (about eighteen minutes, seeded
with `--seed`, 1 by default: `cokbox.Box(seed=N)` sets its RandSeed,
`DS:84ac`, as `eclplay --seed N`), with the Death Knights helpers of
`tools/dosbox/checks/dkk_lib.py` (its data segment's combat offsets, each
from the code that reads it, its records, combatants, turn order and
battlefield read from the original's memory; the port's state through
`d_lib`'s dump, with the variables `0x7c00`-`0x7fff` and the state where
the run ends, beside `--screen`): saved game A loaded and begun, block 16's
texts to the first fight, "THE BATTLE IS JOINED.", the leadership's
screen, and the battlefield at the first turn, where the original waits in
the player's menu and the port waits for a key, its menu not drawn: 0
pixels but the menu's rows and the actor's cursor, which the player's turn
draws; the
combatants, their cells, sizes, hit points, statuses, sides, the
computer's flags and effects, their combat records, the turn order, the
round, the battlefield's cells, the records and RandSeed equal (the dice
rolled alike from the title on). Then every enemy is written dead in the
original, as `--combat won` makes them, its turn ended (`E`) and the
battle with it (`continue battle?` No): the results' screen agrees with
`--combat won`'s, 0 pixels, and so do the party's experience and
may-train flags and the variables but the clock's minute (`0x4bc7`), the
round the original fought. The same battlefield with a river (var
`0x4bf3` set in a copy of the saved game) and with two ambushes (`DS:c4cc`
poked with `0x0e` and `0x0b` once `SETUP MONSTERS` has run, the port's
build taking `COK_DKK_AMBUSH`), whose last enemies face other than the
party, so that the first knight after them is laid out again and placed by
the enemy's side: the battlefields, the combatants' cells, their combat
records and RandSeed agree. And the first fight with the party put on
Auto (Alt-Q at the first turn, `eclplay --combat auto`) to its end: the
original is stopped at each round's end (`3e05:0ed0` made to spin,
`dkk_lib.trap`, its code found in the overlay buffer, `DS:8478`-`847c`,
by windows the loader's fixups leave alone; the round over when the turn
entry holds none or a side is gone, the game then standing still) and
read, against the port's state at the same place (`dkk_lib.round_mark`, a
mark `round.c` logs that `eclplay`'s log writes the state at): the
combatants, their records and combat records, the turn order, the round,
RandSeed and the screen, each of the 13 rounds equal and 0 pixels; then
"continue battle?" (No) and the results, 0 pixels, the records and the
party's experience equal, and combatant entry 0's bytes (`DS:b58c`,
`b58d`, the setup's tile-set flags) kept through the fight. The first runs
found the saving throw's moon (var `0x4cf8` + order, not Champions'
wrapped `0x4bf8`): the nightmares' smoke took hold of a mage the original
saved. `--flows fight,river,ambush,auto` picks the flows (each about
three and a half minutes, the auto flow four). The drain, mage and dragon flows play
the Auto fight with other monsters: block 16's two enemy `LOAD MONSTER`s
(`8621`, `8628`) poked once `SETUP MONSTERS` has run, in the original's
ECL code (`DS:8c39`, a far pointer to address `0x8000`; `dkk_lib.code_poke`)
and the port's (`COK_DKK_POKE`, a transform of `monster.c`): wights and
spectres (the level drain, 0x43 and 0x44), kuo-toas (0x53) and black
wizards (the computer's spells: Magic Missile, Hold Monsters, Hold
Person, Mass Invisibility), a blue dragon (its breath, 0x55) and ghouls,
fought by a copy of saved game A where no one turns undead (its cleric
levels 0, the paladin's 2); each round as the auto flow, and the party's
levels, experience and hit points after (`+0x28`, `+0x45`-`+0x6c`). A
spell's overlay loaded in a round can move the code the round's trap made
spin; the untrap gives back the moved copy too (`dkk_lib.untrap`). The spells flow (band B's
handlers): a copy of the saved game whose casters memorize Fireball and
Lightning Bolt (FLAVIUS), Shield and Haste (CELESTE), Dispel Magic and
Bless (NEACAIL, TANAR); keys from the first turn, each typed once the
original waits and stands still, cast them over the first two rounds (the
others guard), and the screen, the records and RandSeed are compared
where those keys end; then Alt-Q (Magic Off: the computer's own spell
choice is the cast flow's) and the rounds after, as the auto flow's
(about fifteen minutes).

Its treasure, `tools/dosbox/checks/dkk_treasure.py` (see [Death Knights'
treasure](treasure-shops.md#death-knights-treasure); seeded as `dkk_fight.py`; `--flows treasure,vault`, about two
and a half and one and a half minutes): the first fight left as
`dkk_fight.py` leaves it, then block 36's own way to the commander's
`TREASURE ITEMS` (the walk to the temple, Yes to the healing and to each
cure: two healed set var `0x4c04` to 2) and its `COMBAT`: the results
(the ring's experience), the treasure menu, Take's list, the ring taken,
Exit, `ADD EP` for the party, camp and Save Current Game C; and saved game
A with its block (var `0x4bf2`) 35, which Begin resumes in the vault of
Gargath: its screen, Pool, Take's coins, Money's deposit, Exit, camp and
Save C. Every screen agrees, 0 pixels, the treasure's and the vault's all
whole; the vault's `TMPVAULT.DAT` and `VAULTC.DAT` byte for byte, saved
game C and the characters' files but the stack's bytes and pointers, and
the ring in its taker's `.JNK` but the stack's bytes after its name. What
the first fight's end leaves different, where the original fought its
first turn and round and `--combat won` none, is masked and said: the
clock's minute on the status line (and var `0x4bc7` in the saved game),
`RANDOM`'s pick after it (the round's dice), the selection the block's
`EXIT` restores (the original's first turn's actor) and each record's
attacks left (`+0xce`). And camp's forget, which it found: the original's
(`4381:05b0`) clears only scrolls' marks, the port's (Champions' 4888)
also the spells cast, so the two cures cast before the save stay marked
(bit 7) in the original's `.WIZ` only (step 3's levels and training, with
camp). It found too that a menu's selection must not leak past the vault
into the adventure's menu (each Death Knights menu keeps its own, around
`DS:c0f7`), and the colour of camp's question after Save (`start.ask_colour`).

Its levels, `tools/dosbox/checks/dkk_levels.py` (see [Death Knights'
training](start-menu.md#death-knights-training) and [Death Knights' camp](camp.md#death-knights-camp); seeded; `--flows train,memorize`, about
a minute and a half each): saved game A with the hall's variable `0x7ea8`
at 127 and FLAVIUS's experience at 100,000, loaded: Knight Change Order
for SIR DRYDEN and Change, Train Character for FLAVIUS (the levels he
reaches, Yes, the spells to choose, the one learned), Save C: every screen
0 pixels apart, saved game C and the characters' files but the stack's
bytes and pointers; and saved game A with a spell of FLAVIUS's marked,
loaded and begun: block 16's rest, camp, Magic, Memorize's list of the
marked spells (Keep), Escape, the table of 8 levels and the grimoire,
Display, 0 pixels apart (its Exit by `6a69:1b82`, from column 0). It
found that Death Knights' Magic menu keeps its own selection and that
Display's blank rows are headings. Its flow `table` (saved game B begun,
camp, Magic, BALTHIR NOMOON's Memorize) shows the table with no name said
over it, 0 pixels apart.

Its Trade, `tools/dosbox/checks/dkk_trade.py` (see [Death Knights'
View](camp.md#death-knights-view); seeded; `--flows day,midnight`, a quarter of a minute
each): saved game A begun, block 16's rest, camp, View, Trade to TANAR,
Escape at the first coin list. The flag Trade tests, read from its frame,
is the high word of the DOS clock's hundredths (+ 30) as View's menu
began; by day nonzero, and Trade left as in the port (both screens 0
pixels apart); with the BIOS's clock set a second past midnight at camp's
menu, 0, and the original asks for another partner (the port, with no
clock of the day, is not compared there).

Its last menus by index, `tools/dosbox/checks/dkk_menus.py` (see [Death
Knights' camp](camp.md#death-knights-camp) and the ECL's opcodes; seeded; `--flows
lists,ecl,post,clicks,taskclicks`, half a minute each): the spell lists
(Cast's: Space read past, the scan code 0x45 leaving, Exit by Right and
Enter; Memorize's grimoire: Next, PgUp, 0x4e, Down, M, Escape and the
marked spells' Keep; View's to look, `Exit` alone from column 0) and
NEACAIL's memorized spells after; block 16's PRESS KEY by Escape, Space, F1
and the keypad's 5 read past, and its YES NO (6 to No, F1 and Escape read
past, 4 to Yes, No); saved game A made to resume in block 36 at 3,7 (as
`dkk_shops.py` does, with `0x4c1a` 3 and `0x4c2d` 1), a step north to the
soldiers and their HORIZONTAL MENU `CEMETERY PATROL GUARD` (Escape, Down,
5, Space read past, Right, C) and `0x4cec` after; with the mouse, Cast's
list clicked off it and its menu, on the heading's row, the spell's row
twice (cast), and the HORIZONTAL MENU clicked off it and on PATROL, then
PRESS KEY's item. Every screen 0 pixels apart (the eulogy's portrait's
eyes masked: PRESS KEY animates it, as the original's).

Its shops, `tools/dosbox/checks/dkk_shops.py` (see [Death Knights' shops](treasure-shops.md#death-knights-shops);
seeded; `--flows shop,temple`, about six and four minutes): saved game A
made to resume in ECL1 block 36 (the block, map 36 and wall set 1 in slot
0 written in, as `dkk_views.py` does; SIR DRYDEN given 2 gems, a jewel and
40 hit points), from the square south of the weapons store a step north,
Yes, and its shop: Buy of the Banded Mail and its funds, View's Items in
mode 1 with Sell of the Mace +1 and Id of the Banded Mail, Appraise (a gem
sold, the jewel kept), Pool, Buy of the Chain Mail from the pooled steel,
Exit with money left (Yes, from Yes), Share, Exit, camp and Save Current
Game C; and from the temple's square, a turn west into its wall (var
`0x4c06`, the wall ahead), Yes, and the temple: Heal's Cure Light Wounds,
Cure Blindness for one not blind (No), Heal, View's Items with Escape, back
at the temple's menu, and View with Right, which stays in View, and Up,
which leaves it (View's flag `DS:c0f8`), Exit, camp and Save C. Every screen agrees, 0 pixels, saved game C and
the characters' files byte for byte but the stack's bytes and pointers:
the Banded Mail bought holds its price line past its name in both, and
after the line what `STOCK`'s stack left in the original's.

Still to check, with why:

- (#1) Startup and the setup, the parts DOSBox-X cannot show: a hidden
  `krynn.cfg` should bring the setup back (`169c:04c1`'s `FindFirst`
  passes no attributes), but DOSBox-X's DOS returns hidden files to such a
  search, so there the game finds it: needs MS-DOS (booted in DOSBox-X, or
  a PC). With a joystick (DOSBox's `joysticktype`), the calibration's two
  screens and the thresholds written, against `eclplay --joystick` with
  `\j` keys: DOSBox-X's emulated stick did not move for mapper bindings
  pressed through X (needs a host joystick). And the 80-column mode's look
  (the ROM's font) against the port's 640×200 in unscii's 8×8 font, a
  judgement.
- (#2) The Tandy's chip given a tone of divisor 0 (the effects driver
  writes one, loud, on the first tick of commands 2, 4, 5, 6, 8 and 12):
  the port follows MAME in taking it as 1024, a 109 Hz tone; a chip that
  took it as a period of 0 would toggle every step, inaudibly. Record the
  first 5 ms of those sounds on a Tandy 1000. DOSBox-X's Tandy chip is
  MAME's code, as the port's, so only the real one tells.
- (#3) The sound (see [Sound](sound.md#sound)) on a Tandy 1000: the noise's character in the
  steps and the title's drums (the NCR 8496 feeds back bits 1 and 5 XNOR'd
  and keeps its register through the effects driver's rewrites of the
  noise control each tick; a chip that reset it on every write would sound
  different), the voices' loudness against each other and against the
  speaker's (the port's levels are MAME's, the speaker's a guess), and the
  clicks the coupling smooths: DOSBox-X's chip is MAME's code, as the
  port's. In DOSBox-X still: an arrow, Fireball and Lightning Bolt,
  against `eclplay --wav`.
- (#4) The sounds a record read cuts (see [Sound](sound.md#sound)): for how long the disk
  read keeps the sound stopped (DOSBox-X's reads take its own time: a real
  disk), and a sound followed by a portrait (not run).
- (#5) Alt-R in combat, where nothing else takes it, should turn the sound
  off as Ctrl-S does: tried only in the start menu.
- (#6) Clouds and pools (see [Clouds, pools and breath](combat-spells.md#clouds-pools-and-breath)): Stinking Cloud
  over a fallen party member's body (none fell where a cloud could go in
  the runs), and a kapak dying on a body that is raised before its pool
  drains: the port stops there (`3f44:2037`'s byte never set).
- (#10) Breath: a red dragon two cells across, a wall diagonally below its
  left cell, breathing at someone seen past its right cell (the cone's
  line stops at the wall, meeting no one): the side byte is a stack
  address's low byte, 0xe0 (0xea after a mirror) in a battle a vector of
  the adventure loop starts, 0xda (0xe4) after NEWECL, 0xd8 (0xe2) in a
  rest encounter, 0xb8 (0xc2) in one of PROGRAM 9's camp (ECL1 block 16's
  knights); compare who is hit in each (ECL3 block 98 at 8f44 with
  `eclplay --test-party 6 --combat auto --seed 8` is one). A green dragon
  breathing at a target when the last combatant listed lies in the
  target's column: the burst should fall beside the dragon (the range the
  target routine's last line left is 0). Acid or a dragon's breath at a
  target facing west (its icon drawn mirrored) whose icon's mask is opaque
  at the bottom-left: sight one cell in Tandy mode (its 2 leftmost pixels
  opaque); in EGA mode only where the 8 leftmost are; in CGA mode sight to
  3 cells whatever the mask (see [Display modes](front-end.md#display-modes)). Not run in DOSBox-X: each
  context needs its own route to a red dragon in that geometry (ECL3 block
  98's fight at 8f44 can be reached with a patched saved game); breath
  otherwise agrees (#12, #90).
- (#13) The debug mode at the end of a game: let the party die with the
  flag set, then press Ctrl-D: `DEBUG.TXT` should be empty again. Not run:
  the party must die (with `Woof` the title, and so the demonstration, is
  skipped).
- (#19) Aim's cursor's flight between targets (`6346:1ba6` with delay 0):
  compare with the port's. A person's judgement: DOSBox-X's screenshots
  come about three a second (an AVI, F12+I, could be looked at).
- (#20) The mouse: with both buttons at once, the digit read at
  `58e7:02f7` (the port gives it 0); and the pointer's image left in the
  overland map's old cell after a battle (after a camp it was not seen;
  see [The mouse and the joystick](front-end.md#the-mouse-and-the-joystick)).
- (#21) The joystick: the keys a push gives and their pace on a real
  machine (the port repeats a held push every 60 ms) and the calibration's
  timeout (20000 polls; about 400 seconds in the port). Needs a real
  machine and stick.
- (#23) A cleric on Auto against undead (see [The computer's turns](combat-turns.md#the-computers-turns)):
  `3afb:024b` takes the highest kind to turn from a stack byte its calls
  leave, the way of moving's last die's sides, 2 or 4. Put a cleric of
  level 5 or more on Auto (Alt-Q) against undead only of kinds (`+0xda`)
  above 4: the port's never tries to turn them, where the player's `Turn`
  would. Then against undead of kind 1 or 2, which it should try to turn.
  Not run: no fight reached had undead of those kinds on the map (in Sir
  Lebaum's, `d_lebaum.py`, his kind is 0 and the ghasts found no place;
  KAL, cleric 7 on Auto, never tried to turn in either).
- (#85) In the red dragons' fight (above), each terrified or frightened
  character should flash with sparkles, at speed 4 five times, 70 ms a
  picture, its name and "is terrified" or "is afraid" in the panel from
  row 10, and the text then cleared. A person's judgement (the flashing's
  timing).
- (#86) Have a character drop in combat: a skull should flash over it nine
  times, red and pink, then its body stay on its cell. A person's
  judgement (the timing).
- (#87) Shoot at a monster more than 6 cells away and out of the view: the
  arrow should fly to the view's edge, then the screen move to the target
  and the arrow come in from the edge near it. A person's judgement (the
  flight and the screen moving).
- (#89) Throw a hand axe until none is left and win: it should be in the
  treasure pool; darts and javelins thrown to the last should not (no
  character of `SAVE/`'s games carries one; a type patched into a `.STF`
  would do). That one picture of the arrow serves its whole flight is for
  a person to see.
- (#121) Cast Fear at an empty cell with no one on the line to it (and on
  past it, 6 cells in all), a creature on the line from the caster to 4
  cells east of the line's end and none on the line to the end itself: the
  creature should run in terror (the stack byte 0xc6, which needs DOS to
  load the game at a PSP of 0xnnf0: note DOSBox's, the segment `mem` shows
  for the game, or `DS - 0x0bd6`). Repeat in EGA and CGA mode. Not run: no
  fight reached gave such a cell without a search; `d_fear.py --psp` loads
  the game at a chosen PSP, and #122 shows the side line depending on it.
- (#125) In EGA mode, a draw of no width on a row of the 3D view or the
  combat map that nothing else marks (a picture placed just past the right
  edge, `127f:09c3` copying no byte): `127f:12e8` should copy 16 KB of the
  off-screen page A200 onto the screen from that row, where the port shows
  nothing new (it does not model the dirty rows; no run met one). Not run:
  no run is known to reach such a draw.

The port differences DOSBox-X found and the port has since fixed (the
checked list's #27, #29, #38, #70, #90, #123 and #124):

- Wall tiles and sky pictures are masked with colour 13 in the 3D view.
  Compare a view, such as Throtl's street from 7, 15 facing north, for light
  magenta or holes. Checked in DOSBox-X (`tools/dosbox/checks/c_throtl.py`
  on the `dosbox` branch): no light magenta and no holes, but the far
  walls differed, a two-set WALLDEF record's second set offset again (see
  [3D view](adventure.md#3d-view)); the port now offsets every set by the first slot's and agrees,
  0 pixels in every screen at a key read of `c_throtl.py`, `c_pit.py`,
  `c_chest.py`, `c_npc.py` and `c_temple33.py`.
- Load saved game A and compare the party list and status line beside the
  view: the columns of AC and hit points, the colours, and `7,13 N 00:00`.
  Partly done (`tools/dosbox/checks/load_game_screen.py`, in Tandy, EGA and
  CGA mode): the start menu with game A's party is the port's pixel for
  pixel, and so is Solace's first page after Begin Adventuring but for row
  24: the single-item menu's text there (`2fd3:116d`, the string at
  `2fd3:1146`) is `PRESS <ENTER>/<RETURN> TO CONTINUE`, without the full
  stop the port adds (`src/adventure.c`), which it draws black on white at
  column 34. Fixed: the port now writes it without (2fd3:1146), and
  Solace's first page is the original's pixel for pixel; the status line
  beside the view, `7,13 N 00:00`, agrees too (the checked list, #29).
- Save in camp, then load that game: it holds mode 2 (`0x1407`). Compare
  how the original resumes it with how it resumes a game saved from the
  party menu. Checked in DOSBox-X (`tools/dosbox/checks/b_resume.py`):
  besides Throtl's walls (above), the port set the last mode as the first
  block began, so the game saved in camp again held 4 at `0x1406` where the
  original's holds 2; and DOSBox-X checks of saves on the overland map and
  on squares with events (`d_firstblock.py`, `c_overland.py`, `c_npc.py`,
  `f_display_modes.py`) found the port running the first block's
  after-move and location vectors at Begin Adventuring (asking `YOU ARE
  NEAR THROTL. DO YOU ENTER?` again, a roll ahead), which the original
  runs only after the first command (see [Adventure loop](adventure.md#adventure-loop)). The port now
  does as the original: the three games resume with 0 pixels differing,
  their saves again the same (modes 2, 2 and 4, 2), and RandSeed and the
  step counter untouched until the first command.
- In CGA mode (`KRYNN.CFG`'s first line `C`): compare the title, the
  start menu, character creation, the overland map, combat, a 3D view and
  the camp with `eclplay --display cga --shots`, colour for colour; the
  palette should be black, light cyan, light magenta and white (the
  BIOS's palette 1 with intensity: on a CGA without it, or a monitor
  without intensity, the dark ones), the 3D view's ground cyan under a
  black sky with a white line and a magenta horizon (`DS:6d81`-`6d83`
  from 0xc05f 9 and 0xc059 0x41 on entering a block). In the icon
  editor, 1st-color should say `Sorry, not in CGA`. Checked in DOSBox-X
  (`tools/dosbox/checks/f_display_modes.py`): all agreed but Throtl's 3D
  view, whose far walls differed in every mode alike (the wall sets'
  offset, see the first of these checks); the port now agrees there too,
  0 pixels in Tandy, EGA and CGA mode.
- In EGA mode, the same screens should match `eclplay`'s (the Tandy's).
  Checked in DOSBox-X with the CGA check above: the same, Throtl's view
  included now.
- In a temple's `Heal`, buy a cure: on the list's return, which rows show
  and which is highlighted. Checked in DOSBox-X
  (`tools/dosbox/checks/c_outpost.py`, Raise Dead bought): the original
  shows all ten cures again, the row picked highlighted, where the port
  showed only that row (3,227 pixels): it redrew the frame each pass. The
  port now draws the frame once, as `340d:0be1` does (`0c81`, before its
  loop), and agrees, 0 pixels in every temple screen (#70).
- Kill a bozak beside two characters: "explodes." and each beside it
  "takes N points of damage" (1-6). Checked in DOSBox-X
  (`tools/dosbox/checks/d_bozak.py`): as the port; but the route ends with
  the party destroyed, whose text ("The monsters rejoice ...") the
  original types a letter at a time, the speed's delay between letters,
  where the port printed it at once. The port now keeps the original's
  text delay flag (`DS:4b59`, see [Library](library.md#library)) for every running text and
  types it, its frames showing the text grow as the original's
  screenshots do (#90).
- `sea` (`dqk_fight.py`, part 37h, `make dqk-checks ARGS="--only dqk_fight-sea --jobs 2"`, COKBOX_DISPLAYS=204-207): four cases.
  The EYE OF THE DEEP (MONCHA 15) x2 on the open ground, E at every party menu, the original's menus after 3, 6 and 11 E against
  eclplay's stops after the same E: RandSeed (90, 136, 204 draws past the first menu), every record, combat block, turn list, effect
  chains and screen agree at all three. The ray (0xd1) never fires in this fight, in either: its aim (the computer's Hold Person
  targets) is not done at the EYEs' fight turns, so the case compares 0xd1's no-ray path; the ray is repo-tested. WALKER KEYS's 0x34
  at 3 E (6 minutes, value 6) is the EYE's own Hold Person (cast in round 1, the node's value the caster level, 849a:1e0d). At 6 E
  WALKER is down (slain helpless); BALTHIR 106 -> 101 by 11 E. The GIANT ANEMONE (MONCHA 16): BALTHIR's strike at ANEMONE 2
  (`mages_strike`, no changes): his blow does 7 (72 -> 65, 4 draws), then the acid: 0512 looks for 0xd4 on the attacker's combat
  target (148f:0742), so it is found on the ANEMONE he struck and run for the selected (BALTHIR): "is squirted by anemone's acid!",
  3d4 = 9 "from Acid" (106 -> 97); WALKER's menu is 13 draws past BALTHIR's (0x949f681b), every record agrees, nobody holds 0x34.
  Measured with traps: 78e4:4e63 and 4e97 reached at 4 draws with DS:ad67 BALTHIR, the sting (78e4:4def) not run. The sting:
  BALTHIR steps next to ANEMONE 2 and ends his turn, E after; the ANEMONE strikes him five times (1, 3, 4, 1, 2), the third and the
  fifth sting him ("paralyzed by poison", the second 0x34 replacing the first); at ROLAND's menu and the next, RandSeed, every record,
  block, turn list, chain and screen agree, BALTHIR at 95 holding [0x34, 11, 0x0c, 0], then 10 minutes. The 2 HEADED
  TROLL (MONCHA 42): BALTHIR's strike at TROLL 2 (record 7): the next menu is 4 draws past (0x1ad549da), TROLL 2 45 -> 28, every
  record agrees; at the round's end (the strike and 5 E, BALTHIR's next menu) RandSeed 0xd15b3857 agrees and TROLL 2 is back at 29
  in both (0xb5 measured).
- `timers` (`dqk_fight.py`, part 38d, `make dqk-checks ARGS="--only dqk_fight-timers --jobs 2"`, COKBOX_DISPLAYS=184-187): the camp's
  clock (ECL_CLOCK 1 2) with four timers set on the members: ROARK's nodes 0 and 1 are 0x3e and 0xd7 (flag 1, one minute), WALKER's
  0xac (the rot, value 0x7f) and 0x6e (the paladin's cures); WALKER's charisma 12. The original's chains agree with eclplay's (ROARK's
  0x3e and 0xd7 added again for 50 and 14390 minutes, WALKER's 0xac for 43190 with value 0x5f, 0x6e gone, ROARK's 0x2f stays), the
  records of members 4 and 5 agree, WALKER's charisma is 10 (the rot's 2 less) and his +0x88 is 1, the clock's variables agree.
  RandSeed after the clock agrees: 0xed699511, 8 draws past SEED, all the rot's camp "Rots..." (177e:156e's camp shape: one draw
  per character of the slow text, one for the speed's wait; `cok_dark_queen_camp_say`). The underwater case (0x95) has no flow: its set-up (SAVE 1 [003c]
  before COMBAT, then BALTHIR's strike) was not run on the box, so it is repo-tested only.

- Repo tests only, no DOSBox-X flow (part 38e, `dqk-38e-gazes`): the stoning and paralysing gazes, 0x3a and 0x72. No shipped source adds either id: no call of the add routines pushes it, no spell record, power-0 item or MONCHA record holds it, and no `again` re-adds it, so no flow can reach them; the DKK import maps no source id to either. The tests pin the aim, the side test, the reflection, the stone and the paralysis (`test_gazes_*` in `tests/test_queen_fight.c`).

Part 38g (`dqk-38g-struck`) has no flow: its rows (0x43, 0x50, 0x51, 0x52, 0x63, 0x71 and 0x7f, `games.md`) are repo tests only (`test_queen_fight.c`'s `test_guard_*`). No shipped source adds 0x43, 0x50, 0x51, 0x52 or 0x63, and 0x71 is Potion of Frost's effect (spell 0x80 is ported: `dqk_magic`'s `use` drinks it); no DOSBox-X flow reaches the others, and no flow cites their stops. Row 0x7f's stop is precise and unreached (the item power is `queen_item_power`).
