# The original's bugs, mended

Part of the [developer notes](../DEVELOPERS.md).

The port keeps the originals' quirks (each part's notes list them), but for
the bugs below, which it mends by default. With `COK_ORIGINAL_BUGS=1` in the
environment `krynn` and `eclplay` keep them as the originals have them
(`cok_original_bugs`, `effects.original_bugs`); the DOSBox-X checks
(`tools/dosbox/cokbox.py`) always run the port so, as they compare it with the
originals as shipped, and so do the unit tests' vectors taken from them.

| Bug | Games | Original | Mended |
| --- | --- | --- | --- |
| No score is adjusted by race at creation | Champions (`4def:1680`), Death Knights (`49cb:1586`) | the code tests the race list's loop counter, always 6, the human | the race: elves +1 dexterity, -1 constitution; half-elves +2 dexterity; dwarves +1 constitution, -1 charisma; kender -1 strength, +2 dexterity (`race_adjustment`, `create.c`), then the race's and class's limits as before. Dark Queen's (`66e5:1a90`) works, with the same numbers |
| A negative constitution bonus over two or three classes | all three (`4def:4b3a`, `580d:3193`, `86b8:380e`) | the bonuses' sum is divided as an unsigned byte: a level gives some 126 (two classes) or 84 (three) hit points too many, and a level drained (Death Knights, Dark Queen) takes as many | divided signed; a level gives, or its loss takes, at least 1 hit point (`cok_level_hit_points`, `party.c`) |
| Magic resistance's chance wraps | Champions (`60f4:04f3`), Death Knights (`638c:04c9`) | resistance + 5 × (11 - caster level) is a byte: a low resistance always resists a caster of level 12 or more, and a high one seldom resists a low level | not wrapped: 0 or below never resists, 100 or more always does (`effect.c`). Dark Queen's (`148f:02ed`) is a signed word already |

## Champions' spells are memorized again

Not a bug, but a convenience of the later games given to the first, under the
same switch. Champions clears a spell's byte when it is used (`6346:161b`), and
its camp unmarks what was to be memorized as it opens and closes (`4888:06b8`),
so that each spell is picked again before each rest. Death Knights
(`65cd:17c4`) and Dark Queen (`177e:1346`) mark the byte instead (| 0x80), as
Memorize does, and keep the marks. The port does so in Champions too
(`cok_game_forget_mark`):

- a spell cast, aborted, lost to a blow, or used by Knock on a door is marked,
  and Rest takes the time to memorize all that is marked. A mark still counts
  in the day's spells;
- the camp unmarks only the scrolls, so spells picked in Memorize and not yet
  rested for stay picked;
- the computer's choice of a spell (`cok_ai_cast`), the command menu's `Cast`
  and View's `Spells` pass over marked spells, which as shipped are never there
  outside the camp;
- Fix sets each member's hours of preparation before it rests, which the
  original leaves at 0: a mark would be memorized in its first five minutes.

Saying No to Memorize's `Memorize These Spells? ` unmarks them all. The bonus
spells the moons gave are memorized again after the moon has waned, as in Death
Knights. A saved game with marks loads in the original, whose camp unmarks
them; in a battle before that, its computer would read a mark as a spell past
its table.

## The rest

Characters made before keep the scores and hit points they have.

Modify Character's Keep (`4def:35ea`) divides the constitution's bonus the same
unsigned way for the base hit points (`+0x11b`) it stores; that is still as the
original's.
