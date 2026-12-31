#ifndef COK_TRAIN_H
#define COK_TRAIN_H

#include "adventure.h"

#include <stdbool.h>
#include <stdint.h>

/* Training (4def:4d9e) and Knight Change Classes (4def:5812) from the
 * start menu (overlay 4def), with the hit points a level brings
 * (4def:4b3a). Training is free: nothing is paid. */

/* The experience a level needs (DS:3c65, ten rows of 99 bytes, a LongInt
 * per level from the row's start): the row of class for c (6346:371e) is 0
 * or 1 for a cleric by its deity (+0x5d above 4), 2 a fighter, 3-5 a
 * knight by its order (+0x5c 1-3), 6 a ranger, 7 or 8 a mage by its order
 * of magic (+0x5e 1 or not) and 9 a thief. For a druid or paladin, or a
 * knight of another order, 6346:371e returns its uninitialized local:
 * *row is then left as it was and the result is false. Training gives
 * such a class the previous class's row, or for the first 0x74, which
 * Pick Character leaves (see train.c): never trainable, a stop under free
 * training. */
bool cok_train_row(const uint8_t *c, const cok_rules *rules, unsigned class_, uint8_t *row);
/* The LongInt of row for level, reading the original's data as it lies;
 * false where it lies past DS:43bf. */
bool cok_train_experience(const cok_rules *rules, uint8_t row, int level, int32_t *need);

/* Whether class_ (of level) of c is at its race's highest level
 * (COK_DATA_LEVEL_LIMITS, dkk 49cb:43b6's DS:82d4 + race * 8 + class), or
 * where the game has the kender's limits instead, a kender fighter or
 * ranger at 5 below strength 17, at 6 with 17 or at 7 (4def:4d9e). Returns
 * false where the table does not hold the race. */
bool cok_train_at_limit(const cok_rules *rules, const uint8_t *c, unsigned class_, int level,
                        bool *at);

/* 4def:4789: the constitution bonus (DS:3c53 by +0x19) to a hit die of
 * class, one more for a fighter, ranger or knight at 17, two at 18, three
 * at 19-20, four at 21-23 and five at 24-25. */
int8_t cok_train_constitution(const uint8_t *c, const cok_rules *rules, unsigned class_);

/* 4def:257c: the constitution bonus to a hit die of class, for the
 * selected character c: -2 at 3, -1 at 4-6, 0 at 7-14, 1 at 15, 2 at 16,
 * and at 17-19 2, or 3-5 for a fighter, ranger or knight. False for any
 * other constitution, where it returns an uninitialized local. */
bool cok_train_hit_die(const uint8_t *c, const cok_rules *rules, unsigned class_, int8_t *bonus);

/* 4def:4b3a: the hit points of the levels of the classes in mask (bits of
 * DS:38f2) with a level, divided among count classes. Below its top level
 * (DS:3903) each rolls its dice twice (at level 1 DS:0b6e of DS:0b76's
 * sides, a cleric of a deity above 4 one; above 1 one), keeping the better,
 * and its constitution bonus times the dice; at or above it gets a fixed
 * 1-3, which replaces what came before. The sum and the bonus, each
 * divided by count (cok_level_hit_points), go to the maximum
 * hit points (+0x62), the sum, at least 1, to +0x11b, and the hit points
 * (+0x197) keep their distance below the maximum. Returns false with
 * game->vm.status set where count is 0, a division by zero. */
bool cok_train_hit_points(cok_adventure *game, uint8_t *c, uint8_t mask, uint8_t count);

/* Train Character (4def:4d9e) from the start menu: pick a character
 * (cok_start_pick), then train the selected one as the hall allows (var
 * 0x7ea8) or free training (DS:7140) does. */
void cok_train(cok_adventure *game);

/* 4def:4d9e for character creation (DS:4b58 set): with no screen, raise
 * each class whose experience allows by one level. Returns false once no
 * class can rise (DS:713f), or when the run must stop (game->vm.abort). */
bool cok_train_silently(cok_adventure *game, cok_character *character);

/* Knight Change Classes (4def:5812): pick a character; a knight of the
 * Crown or the Sword petitions for the next order, granted with Change if
 * it has the level, the experience and the scores (4def:567f). */
void cok_train_knight(cok_adventure *game);

/* 4def:567f: raise c's knightly order (+0x5c) by one, losing a knight
 * level, and its hit points, if its experience does not reach that level
 * in the new order's table, then recompute its levels (66c2:0433). */
bool cok_train_promote(cok_adventure *game, cok_character *character);

/* The aging after a battle in which an effect aged someone (dkk 3e05:0264,
 * when game->effects.aging, DS:c463, which it clears), for a game that has one
 * (the levels section's ages): each record of the party (not past its
 * size, +0x13 of the combat record) that is not dead, stoned or gone
 * (status below 6) and is past its race's ages (+0x20, +0x26) "who is
 * looking very old", or, past the last, is told of in the panel, and
 * "dies from age" (60f4:00eb's counterpart, status 8). The original then
 * says who witnessed it by a count that starts from an uninitialized local
 * ([bp-0x10]): the port stops there. Returns false when the run must
 * stop. */
bool cok_train_aging(cok_adventure *game);

/* Death Knights' level drain (dkk 504d:14c7, effects 0x43 and 0x44):
 * character "gets drained" (row 10, no wait, then a pause), then for each
 * level: the class of the highest level (of equals, the one whose level
 * asks more experience) loses one; the levels, experience and most hit
 * points not drained (+0x4d, +0x66, +0x6a) keep the higher; the
 * experience falls halfway into the level below; the hit points of a
 * level go (580d:3193 losing one); the levels are recomputed (69a8:050b)
 * and the spells no longer held forgotten (504d:1288). With no level left
 * or no most hit points it "dies from drainning" (status 8), else with no
 * hit points "collapses from drainning" (4). Returns false when the run
 * must stop. */
bool cok_train_drain(cok_adventure *game, cok_character *character, uint8_t drained);

/* dkk 580d:3454: the most hit points c's levels give (see train.c),
 * into *most; false, the run stopped, where 65cd:3c02's bonus is
 * uninitialized (a constitution past its cases). */
bool cok_train_most_hit_points(cok_adventure *game, const uint8_t *c, uint8_t *most);

/* Death Knights' Restoration (dkk 5dc5:2326, spell 0x11): of the classes
 * below the levels a drain took (+0x45-+0x4c against +0x4d-+0x54), the one
 * whose next level asks the least experience (65cd:382c's rows, below
 * 3,500,000, DS:7a6c; the later of equals) rises one: below the most hit
 * points not drained (+0x6a), the hit points, base hit points (+0x6c) and
 * most gain the lack divided by the levels lost in all, the base less the
 * hit die's constitution bonus (65cd:3c02) divided by the classes drained
 * where the level stays below its top (DS:72a4); the levels are recomputed
 * (69a8:050b), and the experience becomes that level's, or the experience
 * before the drain where one level was lost and it was more. Then may-train
 * (65cd:38c7). None lost: may-train alone. Returns false when the run must
 * stop. */
bool cok_train_restore(cok_adventure *game, cok_character *character);

#endif
