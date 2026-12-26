#ifndef COK_QUEEN_VIEW_H
#define COK_QUEEN_VIEW_H

#include "adventure.h"
#include "queen.h"

/* The sheet's menu (86b8:0b0c) of The Dark Queen of Krynn: Items
 * (86b8:0f41), Trade (86b8:286a), Deposit and Drop (86b8:2c32), Lay on
 * hands (86b8:3200) and Cure (86b8:3319), each of the character selected
 * (the party's member), drawn in the window the sheet left. They return
 * false where the run stopped (a routine of step 4's rules, cited). */
/* View's start (86b8:0b1d): the member the pickers of Trade start on is the
 * one viewed. */
void queen_view_start(cok_character *member);
/* The last member given to, viewed or cast on (DS:c3eb), shared by Trade and Cast's picker (part 46c): read, set, and
 * forgotten at a new game or a load (the port's: see queen_view.c). It may be a member removed since: do not read it. */
cok_character *queen_view_last(void);
void queen_view_set_last(cok_character *member);
void queen_view_forget_last(void);
/* 86b8:3ae5: the party's list picker (Select, Exit) with prompt, starting on to (NULL for the first); the member
 * picked, NULL for none (Exit, Escape); *failed where the run stopped. Trade and Cast's "Cast Spell on whom" use it. */
cok_character *queen_pick_member(cok_adventure *game, const char *prompt, cok_character *to,
                                  bool exit_item, bool *failed);
cok_character *queen_which_member(cok_adventure *game, const char *prompt, cok_character *to,
                                  bool *failed);
/* Items (86b8:0f41). done is NULL outside a battle; in one (mode 5), where a readied item of 0x8c
 * is held after a choice (86b8:16bc) or an item was used (86b8:16db), it is set and the menu left. */
bool queen_view_items(cok_adventure *game, cok_character *character, bool *done);
/* 177e:1389: whether a readied item (+0x32 set) has type 0x8c (+0x37): Items' tail in a battle
 * (86b8:16bc) and Stone to Flesh (7825:0524) read it. */
bool queen_readied_8c(const cok_character *character);
/* View's Lay on hands (86b8:3200, menu item 5) and Cure (86b8:3319, item 6) of the viewed member:
 * each draws its own sheet and returns false where the run stopped. */
bool queen_view_lay(cok_adventure *game, cok_character *character);
bool queen_view_cure(cok_adventure *game, cok_character *character);
/* 177e:21bd: whether a record's former paladin may lay hands and cure (View's Lay and Cure, with +0xaf above 0). */
bool queen_former_paladin(const uint8_t *c);
/* The temple's View ended on a filtered key (DS:c2f5 as "done", 7825:0bb5): the temple runs View and the last bar's
 * result was Escape, '`', a pad's code or Alt and a letter. Items' loop and view_character read it; an amount's Escape does not set it. */
bool queen_view_ended(cok_adventure *game);
bool queen_view_trade(cok_adventure *game, cok_character *character);
bool queen_view_drop(cok_adventure *game, cok_character *character);
/* The vault's Money (part 43a, 86b8:2c32 with 2bc6 in mode 10): the member's coins listed (Select, Exit) in
 * the window 1-0x26 by 0x11-0x16, each coin drawn from it and put in the pool (queen_view_drop's shape,
 * without the sheet). False where the run stopped. */
bool queen_vault_money(cok_adventure *game, cok_character *character);
/* 771f:0295: a pool item (item) given to the selected member (game->vm.character), as Take's
 * items does: "Too many Bundles!" or "OverLoaded" on the bar and *failed (nothing taken), else
 * a copy last in its items, joined (86b8:1fda) and its stats recomputed. A member with no items
 * takes a counted item too, not joined (771f:03b4: 1fda's unset node matches nothing; part 40a).
 * False where the run stopped. */
bool queen_take_item(cok_adventure *game, const uint8_t *item, bool *failed);
/* 86b8:1965's readied branch (Rdy off, DESTROY ITEMS and ROB): false where the
 * run stopped. */
bool queen_item_unready(cok_adventure *game, uint8_t *item);
/* part 50b, 86b8:1965's readied branch with the holder named (c, DS:ad67 in the original): a cursed item stays readied
 * ("It's Cursed!"), else it is unreadied and one with a power takes it off (86b8:16f7). c may be NULL for an item with no
 * power. False where the run stopped. */
bool queen_item_put_by(cok_adventure *game, cok_character *c, uint8_t *item);
/* part 50b: the levels (8bcc:07f1) and the order's change (7368:0fe0) with the game: the put-by of a readied item with a power
 * runs (queen_item_put_by, the member as the holder); a stop set by it is kept, else the levels' error is the game's stop.
 * Used by the training (queen_train.c), the drain (queen_effect.c), the band (queen_band_c.c) and the order's change. False
 * where the run stopped. */
bool queen_levels(cok_adventure *game, cok_character *character);
bool queen_new_order(cok_adventure *game, cok_character *character);
/* 86b8:1965: ready or unready the item (index) of character, who must be the one the View shows
 * (ad67's record). False where the run stopped. */
bool queen_item_ready(cok_adventure *game, cok_character *character, size_t index);

/* 604b:0c5e-0cb3: a Death Knights character just imported (cok_character_import), not yet in the party: its readied Cloak of
 * Displacement put by and readied again. False where the run stopped. */
bool queen_import_ready_again(cok_adventure *game, cok_character *c);

/* What dark_queen.c's window library lends them beyond queen.h. */

/* 1bdb:1f25: the list menu of a bar of items (list_menu): the prompt on the
 * bar, its buttons (the first taken by Return), the rows from row y1 to y2
 * in cells x1 to x2; *at the current row. The index of the button or 0x1b
 * for Escape, -1 where the keys ran out. */
int queen_list_menu(cok_adventure *game, const char *prompt, const char *const *bar,
                    size_t bar_count, const char *const *items, size_t count, size_t *at,
                    int x1, int y1, int y2, int x2);
/* Vault's "Vault is full!" (part 43a): while keep is set, the list's rows past its last item are left as they are
 * (the text of row 21 stays) until it is reset; queen_view_items sets it for its list only. */
void queen_list_keep(cok_adventure *game, bool keep);
/* queen_list_menu with headings: heading[i] (when heading is not NULL) marks a row that is no
 * one's choice (drawn in light red, skipped by the keys and by a click). */
int queen_list_menu_rows(cok_adventure *game, const char *prompt, const char *const *bar,
                         size_t bar_count, const char *const *items, const bool *heading,
                         size_t count, size_t *at, int x1, int y1, int y2, int x2);
/* 86b8:2586: a number typed after its prompt on the bar, past max it is max; Return gives it,
 * Escape 0. -1 where the keys ran out. */
long queen_amount_input(cok_adventure *game, const char *prompt, long max);
/* 177e:153c: a message on the bar for the speed's time. */
void queen_bar_message(cok_adventure *game, const char *s);
/* 1a62:0311: text in cells x1-x2 by y1-y2, a character at a time while DS:ae65 is set. */
bool queen_print_window(cok_adventure *game, const char *s, int x1, int y1, int x2, int y2,
                        unsigned fg, bool clear);
/* The party's list (5e22:023b) with the member `selected` (a record, or
 * NULL for none) in light cyan. */
void queen_party_list(cok_adventure *game, const uint8_t *selected);
/* One member's row of the list drawn again (5e22:0065), its name in light cyan where selected. The row is not
 * cleared first: hit points that lose a digit leave the old first digit standing, as the original's do. */
void queen_party_row(cok_adventure *game, const uint8_t *c, bool selected);
/* A question with Yes and No (1bdb:0424), the small picture animating
 * where anim. */
int queen_ask(cok_adventure *game, const char *prompt, bool anim);
/* The title of a character's screen, 177e:1697: its name at cell x, y
 * (light grey; black where it cannot act, light magenta where it may
 * train) and, with "'s" set, those two characters after it. */
void queen_name_line(cok_adventure *game, const cok_character *character, int x, int y,
                     bool possessive);
/* 86b8:0590: the sheet's coins box drawn again. */
void queen_sheet_coins(cok_adventure *game, const cok_character *character);
/* 20b2:03b5: the full window with its title bar's line (FRAME 7 under row
 * 2). */
void queen_title_window(cok_adventure *game);

#endif
