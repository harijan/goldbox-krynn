# The panel beside the screen

Part of the [developer notes](../DEVELOPERS.md). None of this is the
originals': it is the port's own, in the manner of the Gold Box Companion.

Ctrl-P shows a panel at the right of the game's screen, or hides it; a game
starts without it. The front end keeps the key from the game: none of the
originals has a command on it, but their battles take its 16 for Alt-Q's scan
code, which puts the party on Auto. The window grows and shrinks by it, unless it is full screen or
maximized, where the screen makes room. `src/companion.c` draws it, in a
picture of 200 by 300 pixels with a font of its own; `src/krynn.c` shows it
beside the screen and passes it its clicks.

| Part | Shows |
| --- | --- |
| Map | in 3D areas, the squares explored: grey the ones the party was on, dark green those of them where a rest is safe, blue the ones it has only seen, white the walls, yellow the doors and arches, green the party and its facing; the square's coordinates above. A map larger than fits at 5 pixels a square is shown about the party |
| Status | under the map: the day, counted from the game's start, and the time; `No magic` where the area forbids casting; the moons of the White, Red and Black robes (white, red and blue, as on the games' frame), dark when new, half lit when waxing or waning, with the spells more (1 or 2) each now gives its mages; how safe a rest is where the party stands; and `relearn`, the rest that memorizes the spells marked, for the member who needs the longest, as Rest sets it |
| Party | each member's name, armour class (or what became of it), hit points and their bar, its spells (`Sp9+3`: 9 memorized, 3 marked to be memorized by resting), experience and what the next level asks (`TRAIN` when it has it, `top` where its race lets no class rise), and its spell effects by the names Display gives them, with the time left |
| Battle's map | in place of the map, at 4 pixels a cell: the whole battlefield, 50 cells by 25, where the game's screen shows 7 by 7 of it (the yellow frame). White has the turn, light cyan are the party and its allies, light red the enemies, each as large as its footprint, darker where it cannot act; a cyan dash is a fallen member. Grey is what stops a move, green trees and logs, brown what costs more than a step, light blue the river and dark blue its fords (Champions' water is all light blue), magenta clouds and pools |
| Battle's table | what the button at the top right (`Table`, then `Map`) shows in the map's place, until it is clicked again: whose turn it is and whose is next, and each combatant standing that is not a member, with its armour class, hit points and effects |

The panel only reads the game: it draws no random number and changes nothing,
so a game plays the same with it or without. `tests/test_krynn.py` plays one
new game both ways and compares the log, every screen and the saved game.

## How safe a rest is

An area's script says when a rest is interrupted: `Encamp` runs its camp vector
(`vectors[2]`), which sets how many five-minute ticks pass between rolls and the
percentage of each (`COK_VAR_REST_EVERY`, `_CHANCE`; `0x7ed2` and `0x7ed3`, Dark
Queen's `0x2b` and `0x2c`), often by the square. The panel runs that vector in a
copy of the script machine with the party on the square asked for
(`cok_companion_rest_on`), so that the game and its random numbers are not
touched.

| Shown | Means |
| --- | --- |
| `Rest: safe` | no roll, or none that can interrupt |
| `Rest: 15% per 8h` | one roll of 15% every 8 hours rested. The count towards the next roll goes on from one rest to the next, as in the games |
| `Rest: ambush` | interrupted after five minutes, always; `Rest: not here` in Dark Queen, whose camp then offers no Rest |
| `Rest: ?` | camping starts an event there (a fight, a question, another block), or the script machine has no block: the copy stops rather than guess |

The map's squares are worked out for those visited only, and again when the
variables, the script or the party's place changes. In camp the vector has run
already, and what it set is shown.

## The explored squares

The originals keep no record of where the party has been. `src/explored.c`
keeps it: each time the 3D view is drawn (`cok_adventure_explore`, from
`adventure.c`'s and `dark_queen.c`'s `draw_view`) the party's square is
visited, and seen are the three squares ahead and the ones beside them that no
wall hides. The demonstration marks nothing.

`game->explored` holds the squares, and is NULL (none kept) but in `krynn`,
which keeps them whether the panel shows or not. Saving a game writes them
beside it, in the saved game's name and `.map` (`saves/SAVGAMA.DAT.map`):
`COKMAP1` and a line feed, then for each map the ECL file, the GEO record, the
width and the height, a byte each, and a byte a square (1 seen, 2 visited).
Loading a game takes them back; a game with no such file, or one that is not
whole, starts with none. The saved game's own files are as the originals write
them, and `eclplay` writes no `.map`.

**Hidden ways.** A side the party can pass is drawn as a door only if most of
the map's sides with that wall type can be passed. Otherwise it looks like a
solid wall in the game too, and the map shows it as one until the party has
been on both sides of it.

**Areas with no Area map.** Where the originals answer "Not Here" to Area
(`0x4bfb`), the panel's map still works.

## Cheats

With `--cheats`, clicks in the panel change the game, while the adventure's
menu waits for a key (`game->at_commands`: in 3D or on the overland, not in
camp, a shop, an event's menu or a battle):

- a click on the map takes the party to that square, facing as it was. The
  square's event does not run, as it was not walked onto;
- a click on a member opens its editor: the scores (3-25, constitution to 19,
  where the tables of Modify Character end), exceptional strength at 18, hit
  points, the most hit points (to 127, in Dark Queen 255; the base they are
  built from moves with them), experience and money. Shift and a click changes
  ten steps. The stats that depend on them are worked out again as the games
  do (`cok_character_stats`, `cok_character_levels`). A level is still gained
  by training, and the hit points of one who is not okay cannot be edited;
- its Spells page adds and takes away memorized copies of the spells the
  character knows, past the spells a day if wanted, up to the bytes the record
  has for them.

`tests/test_companion.c` draws and clicks the panel for each game without a
window; given a folder (`build/test_companion DIR`) it saves what it drew there
as BMPs. In `krynn`'s `--keys`, `\cP` presses Ctrl-P, and `\mX,Y,1.` with X
320 and up clicks the panel's pixel X - 320, Y.
