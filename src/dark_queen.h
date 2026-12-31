#ifndef COK_DARK_QUEEN_H
#define COK_DARK_QUEEN_H

#include "adventure.h"

/* The Dark Queen of Krynn's own drawing (adventure.h's cok_drawing): VGA's
 * 320x200 in 256 colours (vga.h), its HLIB libraries (hlib.h), its font,
 * its window library's text window, bottom bar, buttons, lists and input
 * field, its screens' frames, its 3D view of pre-drawn pieces, its small
 * and big pictures, its title, main and camp menus, its demonstration and
 * its ending (DARK-QUEEN.md's steps 1 and 2). Addresses are
 * build/DQK_FULL.EXE's ("dqk"), its data segment DS 0x422e.
 *
 * Drawing goes to the one screen: the original draws to a back page and
 * flips it, its palette's changes flushed at the flip (dqk 19a4:05ee,
 * 06d3, 261b:0455), always before it waits, so that at every wait the
 * screen is all drawn so far, as here. Its colour cycles (261b:05be) run
 * as the game's time passes. */
extern const cok_drawing cok_dark_queen_drawing;

/* Whether a load is asked (DS:b7a7): the overland's mark after a fight is not made then
 * (dqk 5f07:0974; rules.h's combat load_asked). */
bool cok_dark_queen_load_asked(cok_adventure *game);

/* COMBAT's redraw after a fight on the overland (dqk 177e:1ad1, screen_as_it_was) and the party's
 * mark there after it (dqk 7065:0011, the marker); monster.c's combat calls them for Dark Queen. */
bool cok_dark_queen_redraw(cok_adventure *game);
void cok_dark_queen_mark(cok_adventure *game);

/* The overhead map of Area (dqk 6fea:0427, 8a8b:000d), for the tests: its origin (x0, y0), the party's record
 * (0x11 + facing / 2) and a square's record (1 plus 1 << d for each wall on side d). */
void cok_dark_queen_area_origin_for_test(cok_adventure *game, int *x0, int *y0, unsigned *party);
unsigned cok_dark_queen_area_id_for_test(const cok_adventure *game, int x, int y);
/* Inv's list (6fea:0241) for the tests: the names of the items held, in order (shown, at least 40 entries); the count. */
size_t cok_dark_queen_inventory_items_for_test(cok_adventure *game, const char **shown);
/* The adventure's 'again' flag (main starts over after a lost party), for the tests. */
bool cok_dark_queen_again_for_test(const cok_adventure *game);

/* A wait of ms as the game's 1df9:052a does it (one random(1000) first for ms != 0): the wait of
 * ADD EP (1a62:0949 -> 1df9:052a, var 0x12's 100 ms times). */
void cok_dark_queen_wait(cok_adventure *game, unsigned ms);

/* The speed's wait (1a62:0960: DS:1cd8's time for variable 0x12, one draw): the spell's damage's wait
 * after a kill is not made (queen_cast.c). */
void cok_dark_queen_speed_wait(cok_adventure *game);

/* 177e:156e outside a battle: a member's say in the camp's shape (its name on row 18, the text from row 19 with the text's
 * delay and its draws), then with wait the speed's wait (one draw) and the camp's text cleared (177e:1665). The battle's
 * shape is cok_arena_say's (mode 5); cok_arena_say outside a battle is COK's camp say, without the Dark Queen's draws. */
void cok_dark_queen_camp_say(cok_adventure *game, const uint8_t *c, const char *text, bool wait);

/* The random scroll (6c70:1a83, 1a4e): its 17 bytes into entry, drawing from *seed (RandSeed).
 * TREASURE ITEMS' id 0xff and STOCK TREASURE's stock 0xff (part 40a, queen_shop.c) make it. */
void cok_dark_queen_random_scroll(const cok_rules *rules, uint32_t *seed,
                                  uint8_t entry[COK_ITEM_ENTRY]);

/* The treasure branch of COMBAT with no monsters (75cc:135c; rules.h's no_monsters_treasure). */
void cok_dark_queen_no_monsters_treasure(cok_adventure *game);
/* What Display (7070:12b6) calls effect id; NULL for one it does not list or has no name for. */
const char *cok_dark_queen_effect_text(uint8_t id);
/* The colours' cycles no longer step (for a check that has stopped the original's, 261b:05be). */
void cok_dark_queen_still_cycles(cok_adventure *game);
/* DS:ae65 set at a battle's end (5045:0781), before that branch: the lost party's words are typed. */
void cok_dark_queen_text_delay_on(cok_adventure *game);

/* The round's and battle's hooks of rules.h's combat (5045:0f6c, 5045:0001, 5045:059d's tail):
 * the clock (1396:044d(1, 1)), "Your Teammate is Dying" (177e:153c), the Continue question
 * (1bdb:0424: true for Yes), the combat icons' empty slots (204c:004d), the colour cycles
 * (261b:05be) after a turn and the aging report (5045:012f). */
bool cok_dark_queen_round_clock(cok_adventure *game);
void cok_dark_queen_teammate_dying(cok_adventure *game);
bool cok_dark_queen_continue_battle(cok_adventure *game);
void cok_dark_queen_battle_icons(cok_adventure *game);
void cok_dark_queen_turn_tail_cycles(cok_adventure *game);

/* The aging report at a battle's end (dqk 5045:012f, rounds() after the battle's last round when
 * effects.aging is set): each member past its race's age limit dies of age, and the texts are shown.
 * False where a say or a kill fails; true where the keys ran out (vm.abort set) and where it ends. */
bool cok_dark_queen_aging_report(cok_adventure *game);

/* The end-of-combat flags the checks read (eclplay --state): DS:af3f, c7de, c7df, b1da, b7a7 and
 * the experience's share (DS:ae4f); all zero for a game with none. */
typedef struct {
    bool standing, fled, monsters_present, b7a7;
    uint8_t out;
    uint32_t share;
} cok_dark_queen_end_state;
cok_dark_queen_end_state cok_dark_queen_end_state_of(cok_adventure *game);
/* Sets DS:c7df, which 11b0 (part 19c) will set; the tests need it set before the end of combat. */
void cok_dark_queen_set_monsters_present_for_test(cok_adventure *game, bool present);
/* The camp's say of a member (member_say: its name line on row 18, the text from row 19), for the
 * tests: the stoned and Order's texts reach it through the camp's menus only. */
void cok_dark_queen_member_say_for_test(cok_adventure *game, const uint8_t *c, const char *text);
/* The adventure's Cast command on the selected member (6fea:048c-049a; part 46c's refusal test). */
bool cok_dark_queen_command_cast_for_test(cok_adventure *game);
/* The adventure's command (6fea:0365's any_commands: the overland's menu in mode 3, 3D's in 4) and the
 * view again (5e22:0000), and the party's mark as the port keeps it (col, row; true where marked). */
int cok_dark_queen_any_commands_for_test(cok_adventure *game);
/* A bar of items with the party's list as an area (list: 1 LIST_PICK, 2 LIST_MOVE, 3 LIST_END), and the camp's
 * menu with its flags (the item picked, or CAMP_SELECTED, CAMP_VIEW's code), for the tests. */
int cok_dark_queen_bar_list_for_test(cok_adventure *game, const char *const *items, size_t count, int list);
int cok_dark_queen_camp_for_test(cok_adventure *game);
void cok_dark_queen_view_for_test(cok_adventure *game);
bool cok_dark_queen_marked_for_test(cok_adventure *game, int *col, int *row);

/* A burst's spark (51c2:00be, 19a4:04e1): the missile frame (0-3, built by cok_arena_missile_frame) drawn
 * masked at the sub-cell place of x, y (0-18 across the view), nothing saved under it. False, with
 * game->error, where the frame is not built. */
bool cok_dark_queen_burst_spark(cok_adventure *game, uint8_t frame, int x, int y);

/* The small picture's frame (DS:b20e) and whether the menu waiting now animates it. */
unsigned cok_dark_queen_picture_frame(const cok_adventure *game);
bool cok_dark_queen_picture_animating(const cok_adventure *game);

/* Dark Queen's own effect routines (queen_effect.c, dqk 78e4 and 7e76): the handler of kind (spells.h's
 * COK_FX_QUEEN_*) for c, with the effect and flag removing, run through effect.h's own hook. The row of
 * effects.running is the descriptor's. False, with game->error, where the run stops. */
bool cok_dark_queen_effect(cok_adventure *game, uint8_t kind, bool removing, cok_effect *effect,
                           cok_character *c);
/* Part 38h's blade by form (queen_effect.c's claws_blade, dqk 78e4:1df6) for the tests: form as DS:b2ef (the swings of
 * attack slot 1) would give it, and the window's text (41 bytes) out. False, with game->error, where it stops. */
bool cok_dark_queen_claws_for_test(cok_adventure *game, cok_character *c, unsigned form, char text[41]);

#endif
