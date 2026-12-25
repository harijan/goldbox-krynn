#ifndef COK_QUEEN_SHOP_H
#define COK_QUEEN_SHOP_H

#include "adventure.h"

/* STOCK TREASURE (dqk 6c70:335e, part 40a): the pool is cleared (75cc:151b), the stock's items
 * go into it first (a random scroll for id 0xff, drawn afresh), then the shop (771f:06f4) runs
 * until its Exit, and the pool is cleared again (34c8). A stop or the keys running out leaves
 * the pool and the mode as they are. */
void queen_stock(cok_adventure *game);

/* The shop alone (771f:06f4, its menu from the pool as it is), for the tests: the pool and the
 * members set by the test, no STOCK clears them. False where the run stopped. */
bool queen_shop_for_test(cok_adventure *game);

/* The shop's calls of dark_queen.c's routines (one-line wrappers there, beside
 * queen_screen_as_it_was). queen_view_member is the sheet (86b8:0b0c: View); queen_pool_flags the
 * pool's money (coins 4-6) and items (74b9:092c); queen_overloaded the overload test of an amount
 * (74b9:0000: *over, and *fit the room left); queen_take_money the coins' Take (74b9:0683);
 * queen_share_pool the Share (74b9:01ee); queen_log_menu and queen_log_choice the log's lines. */
bool queen_view_member(cok_adventure *game);
void queen_pool_flags(cok_adventure *game, bool *money, bool *items);
bool queen_overloaded(cok_adventure *game, const uint8_t *c, uint32_t amount, bool *over,
                      uint16_t *fit);
bool queen_take_money(cok_adventure *game);
/* Take (75cc:0d01, part 43a: the vault's Take too): the pool's money and items to the selected member,
 * the bar "Take:" with Money, Items and Exit (treasure_take in dark_queen.c). False where the run stopped. */
bool queen_take(cok_adventure *game);
bool queen_share_pool(cok_adventure *game);
void queen_log_menu(cok_adventure *game, const char *const *items, size_t count);
void queen_log_choice(cok_adventure *game, int choice);

/* The shop's Sell and Id of an item of who (the selected member), index in its items (part 41a,
 * 771f:0be4 and 771f:0e61). The caller has done Sell's may_lose (not readied, no marked scroll
 * kept). Each returns false where the run stopped; the item may have left the member (Sell). */
bool queen_sell(cok_adventure *game, cok_character *who, size_t index);
bool queen_identify(cok_adventure *game, cok_character *who, size_t index);

#endif
