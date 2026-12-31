#ifndef COK_QUEEN_CAMP_H
#define COK_QUEEN_CAMP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "adventure.h"

/* Dark Queen's camp: the rest (part 45a, queen_camp.c). The routines are the adventure's camp's
 * Rest: 7070:0aac, 7070:0001 (a member's minutes), 1396:0d7d (the rest), 1396:06dc (its menu),
 * 1396:05e7 and 05aa (the rest time), 1396:041c and 04de (carried and subtracted), 1396:07f6 (a
 * day's healing), 7fd8:45d7's camp branch (the spell's text). The statics they use are in
 * dark_queen.c, reached through the wrappers below (named queen_ as dark_queen.c exports them). */

/* dark_queen.c: pass_time (1396:044d), status_line (5e22:03f8), screen_as_it_was (177e:1ad1),
 * member_key (5e22:067c), bar_menu with the extended keys and the picture's animation (as the
 * camp's menu, Alt and Magic call it; the rest's own menu does not animate), and 177e:1665, the
 * camp's or the battle's text cleared by the mode. */
bool queen_pass_time(cok_adventure *game, unsigned count, unsigned unit);
void queen_status_line(cok_adventure *game);
bool queen_screen_as_it_was(cok_adventure *game);
void queen_member_key(cok_adventure *game, int key);
int queen_camp_bar_menu(cok_adventure *game, const char *prompt, const char *const *items,
                        size_t count);
void queen_camp_clear_text(cok_adventure *game);

/* dark_queen.c: the camp's own pieces the rest draws with. queen_camp_text: a string at cell x, y in
 * colour fg on the window's grey (1a62:0046). queen_camp_clear: cells x1-x2 by y1-y2 cleared to the
 * grey (1a62:09a1). queen_camp_yes_no: a bar question, Yes 1, No 0, -1 where the keys ran out
 * (1bdb:0424; anim is DS:ae64, game->picture_shown). queen_camp_bottom_bar: the bottom bar drawn
 * again (1bdb:036c). queen_camp_party_list: the party's list (5e22:023b).
 * queen_camp_timers_on: every timed effect's flag set (DS:a260).
 * The speed's wait is cok_dark_queen_speed_wait (dark_queen.h). */
void queen_camp_text(cok_adventure *game, int x, int y, const char *text, unsigned fg);
void queen_camp_clear(cok_adventure *game, int x1, int y1, int x2, int y2);
int queen_camp_yes_no(cok_adventure *game, const char *prompt, bool anim);
void queen_camp_bottom_bar(cok_adventure *game);
void queen_camp_party_list(cok_adventure *game);
void queen_camp_timers_on(cok_adventure *game);
/* dark_queen.c: a day's turn of the moons (1396:00f8: Solinari, Lunitari and Nuitari), which a carry into
 * the days makes in the rest's time as in the clock's. */
void queen_camp_moons(cok_adventure *game);

/* queen_camp.c: the camp's Rest (7070:0aac). Every member's minutes to learn what it has marked
 * are the longest; the rest runs them (queen_rest, interactive, with its menu). Its time is cleared
 * and the status line drawn after. True where the run went on; *interrupted is set where an encounter
 * ("Your repose is suddenly interrupted!") ended the rest. */
bool queen_camp_rest(cok_adventure *game, bool *interrupted);

/* queen_camp.c (part 47a): the camp's Fix (7070:2ad0): the cures the able members could
 * memorise in a day are counted (not what they have memorised), then the first pass's rest, its
 * cures and the healing, then the second pass's rest and its cures. True where the run went on;
 * *interrupted is set where an encounter ended one of its rests (the menu ends, as for Rest).
 * Encamp's menu calls it for "Fix". */
bool queen_camp_fix(cok_adventure *game, bool *interrupted);
/* DS:b7fb: true only while one of Fix's two rests runs (queen_camp_fix); queen_effect.c's green fire
 * then skips its burn (7070:2b88, 2cc0 around them). */
bool queen_camp_fix_resting(void);

/* 1396:0d7d: the rest itself, interactive (the camp's, with its menu and questions) or not. learn is
 * whether the members learn the spells they have marked (45b: 1396:0c2c, 0cda, 089b, 0995); Fix's rests
 * (7070:2b88, 2cc0, part 47a) do not. True where the run went on; *interrupted is set where the rest was
 * interrupted. resting (DS:af40) is set while it runs and cleared on every way out. */
bool queen_rest(cok_adventure *game, bool interactive, bool *interrupted, bool learn);

/* 7fd8:45d7 outside a battle: the camp's spell text for the member c (the window cleared from row 0x12,
 * c's name on 0x13, the text after it, the spell's name on 0x14, in colour 7; the speed's wait, then the
 * camp's text cleared). Callers: "has memorized" and "has scribed" (45b), "casts" (46c). */
void queen_camp_spell_text(cok_adventure *game, const uint8_t *c, const char *text, unsigned spell);

/* 442e (45b; Scribe's and Use an item's, 86b8:2492): a scroll's spell used up. The item is index in c's items:
 * its last spell byte (+0x36 to +0x38) with the spell becomes 0, and its count goes down; below 0x64 the
 * item is removed (*removed set). A bundle is a cited stop. True where the run went on. */
bool queen_scroll_use_up(cok_adventure *game, cok_character *c, size_t index, unsigned spell,
                         bool *removed);

/* 1396:04de on the rest's units, the rest as it stands (game->rest): amount of unit taken off, the
 * time carried and normalised after. Champions' cok_camp_subtract is the same algorithm (the test). */
void queen_camp_subtract(cok_adventure *game, unsigned amount, unsigned unit);

/* The level of a spell in the spell table (column 2). */
unsigned queen_camp_spell_level(const cok_rules *rules, unsigned spell);

/* 7070:0001: the minutes member m needs to learn what it has marked, and its study hours written at
 * +0x86. False where the run stopped (a bundle with contents). */
bool queen_camp_minutes(cok_adventure *game, cok_character *m, unsigned *minutes);

/* 1396:0f69: the level a special spell (0x39, 0x3b, 0x3d) counts for when the spell table says 0 (45b
 * uses it): 0x39 4, 0x3d 3, 0x3b 2, any other 1. */
unsigned queen_camp_special_level(unsigned spell);

/* queen_magic.c: the camp's Magic (part 46a). 7070:1671: the Magic menu "Cast Memorize Scribe Display Rest
 * Exit" (Rest left out as the camp's menu leaves it); Memorize (7070:0c33) is queen_magic_memorize; Cast
 * is queen_cast_menu (46c, queen_cast.c); Scribe and Display stop (46b). Rest is queen_camp_rest. True where the run went on; *interrupted is
 * set where an interrupted rest ends the menu. */
bool queen_magic_menu(cok_adventure *game, bool *interrupted);

/* 7070:0c33: Memorize for the selected member (the table, the list of the spells to choose, the marks
 * dropped or kept, "spells OK?"). True where the run went on (a refusal is said and is not a stop). */
bool queen_magic_memorize(cok_adventure *game);
/* The routines Memorize uses, exported for the repo tests: 0328 (what is left of level for class, 0-2 and
 * 3 special; false where the run stopped), c281 (the mage's bonus), 073b (the table; true if a row was shown,
 * *bonus its c281) and 0b64 (the memorised bytes sorted). */
bool queen_magic_left(cok_adventure *game, cok_character *m, unsigned level, unsigned cls, int *left);
int queen_magic_bonus(cok_adventure *game, cok_character *m);
bool queen_magic_table(cok_adventure *game, cok_character *m, int *bonus);
void queen_magic_sort(cok_adventure *game, cok_character *m);
/* queen_magic.c: 7070:05b1, may m do what kind says (1 cast, 2 memorise, 3 scribe): 1 yes, 0 refused (said), -1 where the keys ran out. Exported for 46b and 46c. */
int queen_magic_may(cok_adventure *game, cok_character *m, unsigned kind);
/* queen_magic.c (part 46b): 7070:0e63, Scribe for the selected member (the scrolls' spells marked; Exit at the
 * last question clears the marks, Keep keeps them), and 7070:12b6, Display (each member's effects by name in the full window). True
 * where the run went on; a refusal is said and is not a stop. */
bool queen_magic_scribe(cok_adventure *game);
bool queen_magic_display(cok_adventure *game);

#endif
