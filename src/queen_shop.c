#include "queen_shop.h"

#include "dark_queen.h"
#include "ecl.h"
#include "monster.h"
#include "queen.h"
#include "queen_camp.h"
#include "queen_items.h"
#include "queen_view.h"
#include "shop.h"
#include "treasure.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The shop of The Dark Queen of Krynn (dqk 6c70:335e, 771f:06f4, 771f:0490): STOCK TREASURE and
 * the shop's menu (Buy, View, Take, Pool, Share, Appraise, Exit) and its Buy. Item fields of the
 * 63-byte record, as queen_view.c names them: the 17 bytes of the item file sit at +0x28. */
enum {
    SHOP_TYPE = 0x28, SHOP_KIND = 0x2b, SHOP_WEIGHT = 0x2c, SHOP_VALUE = 0x2e,
    SHOP_UNKNOWN = 0x33, SHOP_COUNT = 0x35, SHOP_BUNDLE = 0x49,
};

/* A list row of Buy: the name, and the price ending at column 34 (34 columns, 0-33). */
enum { SHOP_WIDTH = 34, SHOP_ROW = SHOP_WIDTH + 1 };

/* The ids of each stock (6c70:335e's DS:75c6, 75d8 and 75ea: the first and last of each stock
 * and the ids in order). A run {stock, first, last} gives first..last in the list's order; 0xff
 * is the random scroll. */
static const struct {
    uint8_t stock, first, last;
} shop_runs[] = {
    {1, 0x01, 0x1f},
    {2, 0x20, 0x23}, {2, 0x31, 0x31}, {2, 0xdf, 0xdf},
    {3, 0x24, 0x2b},
    {4, 0x05, 0x05}, {4, 0x09, 0x09}, {4, 0x01, 0x01}, {4, 0x0b, 0x0b}, {4, 0x0f, 0x0f},
    {4, 0x14, 0x14}, {4, 0x3d, 0x3d}, {4, 0x56, 0x56},
    {5, 0x16, 0x16}, {5, 0x19, 0x19}, {5, 0x01, 0x01}, {5, 0x0b, 0x0b}, {5, 0x0f, 0x0f},
    {5, 0x14, 0x14}, {5, 0x3b, 0x3b}, {5, 0x50, 0x50},
    {6, 0xf3, 0xf7},
    {7, 0xfa, 0xfa}, {7, 0xfa, 0xfa}, {7, 0xff, 0xff}, {7, 0xff, 0xff}, {7, 0xff, 0xff},
    {8, 0x2f, 0x2f}, {8, 0xd0, 0xd0}, {8, 0xee, 0xee}, {8, 0xf0, 0xf0}, {8, 0xf1, 0xf1},
    {9, 0x01, 0x23}, {9, 0x31, 0x31}, {9, 0xdf, 0xdf}, {9, 0x24, 0x2b},
};

/* The pool's insert of an item at the head (the shop's stock: the last id is listed first). */
static bool shop_put(cok_adventure *game, const uint8_t *item)
{
    if (!cok_adventure_pool_insert(game, 0, item)) {
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
        return false;
    }
    return true;
}

/* 771f:0490's price (shop_price): the value word (+0x2e, the entry's bytes 6 and 7 of ITEM.DAT;
 * 0 is made 1 in the pool's item, for good), by cok_shop_price with variable 0x28 (another factor
 * is x1: its result is not used), a counted item (above 1) times its count, and 0 made 1. All
 * 16-bit. */
static uint16_t shop_price(cok_adventure *game, uint8_t *item)
{
    uint16_t value = (uint16_t)(item[SHOP_VALUE] | item[SHOP_VALUE + 1] << 8);
    if (value == 0) {
        value = 1;
        item[SHOP_VALUE] = 1;
        item[SHOP_VALUE + 1] = 0;
    }
    uint16_t price;
    cok_shop_price(value, cok_ecl_load_var(&game->vm, 0x28), &price);
    if (item[SHOP_COUNT] > 1) price = (uint16_t)(price * item[SHOP_COUNT]);
    if (price == 0) price = 1;
    return price;
}

/* 771f:0005's row: 34 blanks with the price ("%u") ending at column 34, the item's name over
 * it from column 0 (the name's own text covers the price where they meet). */
static void shop_row(cok_adventure *game, uint8_t *item, char *row)
{
    char digits[8], name[96];
    uint16_t price = shop_price(game, item);
    memset(row, ' ', SHOP_WIDTH);
    snprintf(digits, sizeof digits, "%u", (unsigned)price); /* at most five digits */
    size_t len = strlen(digits);
    if (len >= sizeof digits) len = sizeof digits - 1;
    memcpy(row + SHOP_WIDTH - len, digits, len);
    queen_item_name(&game->party, item, false, name, sizeof name);
    size_t l = strlen(name);
    if (l > SHOP_WIDTH) l = SHOP_WIDTH;
    memcpy(row, name, l);
    row[SHOP_WIDTH] = '\0';
}

/* 771f:03ce: the funds in colour 0x0b, the member's steel (+0x4c, a signed word: 60000 is -5536)
 * on row 0x14 as "Personal funds:" and the pool's coins 4 (a long) on row 0x15 as "Pooled funds:"
 * (each number in 10 columns, padded on the left with blanks). */
static void shop_funds(cok_adventure *game, const cok_character_layout *L, const uint8_t *c)
{
    char text[48];
    int16_t steel = (int16_t)cok_field_u16_at(L, c, COK_FIELD_COINS, 4);
    snprintf(text, sizeof text, "Personal funds:%10d", (int)steel);
    queen_say(game, 1, 0x14, text, 0x0b);
    snprintf(text, sizeof text, "Pooled funds:  %10ld", (long)(int32_t)game->pool.coins[4]);
    queen_say(game, 1, 0x15, text, 0x0b);
}

/* 771f:0490, Buy: the full window once, then the pool's items as a list (Buy, Exit: Return buys
 * the row, Exit and Escape leave; at is kept from one purchase to the next). Each pass draws the
 * funds and the rows (their prices). Buying: the price is paid from the member's steel first and
 * then from the pool's steel (coin 4), the item is given (queen_take_item: "Too many Bundles!"
 * and "OverLoaded" refuse it) and the money leaves after the item is given, without a recompute
 * of the weight (+0x56: it still counts the price). The pool keeps its item. Not enough money is
 * "not enough money." on the bar. The message after a purchase is "<name> buys <item> " (a
 * counted item) or "<name> buys a <item> ". False where the run stopped. */
static bool shop_buy(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    static const char *const bar[] = {"Buy", "Exit"};
    size_t i = cok_party_index(&game->party, vm->character);
    if (i >= game->party.count) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no member selected");
        return false;
    }
    cok_character *who = game->party.members[i];
    const cok_character_layout *L = cok_game_rules(game)->character;
    queen_full_window(game); /* 20b2:0030, once */
    size_t at = 0;
    for (;;) {
        shop_funds(game, L, who->record);
        size_t n = game->pool.item_count, cap = n > 0 ? n : 1;
        char *rows = malloc(cap * SHOP_ROW);
        const char **shown = malloc(cap * sizeof *shown);
        if (rows == NULL || shown == NULL) {
            free(rows);
            free(shown);
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory");
            return false;
        }
        for (size_t k = 0; k < n; ++k) {
            shop_row(game, game->pool.items[k], rows + SHOP_ROW * k);
            shown[k] = rows + SHOP_ROW * k;
        }
        int picked = queen_list_menu(game, "items : ", bar, 2, shown, n, &at, 1, 1, 0x12, 0x26);
        if (picked < 0) {
            free(rows);
            free(shown);
            return false;
        }
        if (picked != 0) { /* Exit (1) or Escape */
            free(rows);
            free(shown);
            return true;
        }
        size_t which = at < n ? at : 0;
        if (n == 0) {
            free(rows);
            free(shown);
            continue;
        }
        uint8_t *item = game->pool.items[which];
        uint16_t price = shop_price(game, item);
        free(rows);
        free(shown);
        uint32_t steel = cok_field_u16_at(L, who->record, COK_FIELD_COINS, 4);
        uint32_t pool = game->pool.coins[4];
        bool failed = false;
        if (steel >= price) {
            if (!queen_take_item(game, item, &failed)) return false;
            if (failed) continue;
            cok_field_set16_at(L, who->record, COK_FIELD_COINS, 4, (uint16_t)(steel - price));
        } else if ((int32_t)price > (int32_t)(uint32_t)(steel + pool)) {
            queen_bar_message(game, "not enough money.");
            continue;
        } else {
            if (!queen_take_item(game, item, &failed)) return false;
            if (failed) continue;
            game->pool.coins[4] = (uint32_t)(pool - (price - steel));
            cok_field_set16_at(L, who->record, COK_FIELD_COINS, 4, 0);
        }
        char name[96], text[160], member[17];
        queen_item_name(&game->party, item, false, name, sizeof name);
        cok_field_name(L, who->record, member);
        if (item[SHOP_COUNT] > 0)
            snprintf(text, sizeof text, "%s buys %s ", member, name);
        else
            snprintf(text, sizeof text, "%s buys a %s ", member, name);
        queen_bar_message(game, text);
    }
}

/* The member's steel and weight go up by amount (the coin add of 74b9:0652 with 86b8:2799: the money
 * weighs). Sell's own code adds the steel only; the menu's recompute after it makes the weight the
 * same. */
static void sell_pay(const cok_character_layout *L, uint8_t *c, uint16_t amount)
{
    cok_field_set16_at(L, c, COK_FIELD_COINS, 4,
                       (uint16_t)(cok_field_u16_at(L, c, COK_FIELD_COINS, 4) + amount));
    cok_field_set16(L, c, COK_FIELD_WEIGHT,
                    (uint16_t)(cok_field_u16(L, c, COK_FIELD_WEIGHT) + amount));
}

/* Money to the selected member (74b9:007a, part 41a): the amount's overload test with the weight as
 * it stands (queen_overloaded). Overloaded, the room's share goes to the member with the message on
 * the bar, and the rest to the pool's steel; else all of it. Sell and Appraise both pay so. False
 * where the run stopped. */
static bool sell_give(cok_adventure *game, uint8_t *c, uint16_t value, const char *overloaded)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    bool over;
    uint16_t fit;
    if (!queen_overloaded(game, c, value, &over, &fit)) return false;
    if (!over) {
        sell_pay(L, c, value);
        return true;
    }
    queen_bar_message(game, overloaded);
    sell_pay(L, c, fit);
    game->pool.coins[4] += (uint16_t)(value - fit);
    return true;
}

/* Appraise (74b9:097c, part 41a): the selected member's gems (coin 5, +0x4e) and jewelry (coin 6,
 * +0x50) are valued one at a time from the shop's menu. A gem is one d100 (1-25 5, 26-50 25, 51-70
 * 50, 71-90 250, 91-99 500, 100 2500); a jewel is a d100 that picks a range, then a random within
 * it on top of the base (1-10 50+450, 11-20 100+500, 21-40 150+750, 41-50 250+1500, 51-70 500+2500,
 * 71-90 1000+3000, 91-100 1000+5000; Champions' and Death Knights' 41-50 is 1250). Each is valued
 * on row 12 and then sold (its steel to the member, or the pool when overloaded), or kept (Keep:
 * below). The member's stats are recomputed after every pass, Exit's too. */
static uint16_t appraise_gem(uint32_t *seed)
{
    uint8_t roll = cok_dice(seed, 1, 100);
    return roll <= 25   ? 5
           : roll <= 50 ? 25
           : roll <= 70 ? 50
           : roll <= 90 ? 250
           : roll <= 99 ? 500
                        : 2500;
}

static uint16_t appraise_jewel(uint32_t *seed)
{
    static const struct { uint8_t top; uint16_t range, base; } ranges[] = {
        {10, 450, 50}, {20, 500, 100}, {40, 750, 150}, {50, 1500, 250},
        {70, 2500, 500}, {90, 3000, 1000}, {100, 5000, 1000},
    };
    uint8_t roll = cok_dice(seed, 1, 100);
    size_t i = 0;
    while (roll > ranges[i].top) ++i;
    return (uint16_t)(cok_tp_random(seed, ranges[i].range) + ranges[i].base);
}

/* Keep: a new item after the member's items: 63 bytes, the file's 17 at +0x28 (type 0x2f, kind
 * 0x7a "Gem" or 0x7b "Jewelry" at +0x2b, weight 1 as a word at +0x2c, twice the value as a word at
 * +0x2e). A member with no items keeps a gem, but a kept jewel is lost there: the original links
 * it to a local that is unset (10e6; measured, both). */
static bool appraise_keep(cok_adventure *game, cok_character *who, bool jewel, uint16_t value)
{
    if (who->item_count == 0 && jewel) {
        cok_adventure_log(game, "shop", "jewel kept and lost");
        return true;
    }
    uint8_t item[COK_ITEM_SIZE] = {0};
    uint16_t doubled = (uint16_t)(value * 2);
    item[SHOP_TYPE] = 0x2f;
    item[SHOP_KIND] = jewel ? 0x7b : 0x7a;
    item[SHOP_WEIGHT] = 1;
    item[SHOP_VALUE] = (uint8_t)(doubled & 0xff);
    item[SHOP_VALUE + 1] = (uint8_t)(doubled >> 8);
    if (!cok_character_insert_item(who, who->item_count, item)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory");
        return false;
    }
    cok_adventure_log(game, "shop", jewel ? "jewel kept" : "gem kept");
    return true;
}

/* The member's stats recomputed (177e:0be2), as queen_view.c's stats. */
static bool appraise_stats(cok_adventure *game, cok_character *who)
{
    char error[300];
    if (cok_character_stats(who, cok_game_rules(game), &game->item_types, error, sizeof error))
        return true;
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", error);
    return false;
}

/* The value of one piece, its row and its Sell or Keep. The room test is made before the recompute,
 * so the piece taken away still weighs its 1 in the test. */
static bool appraise_one(cok_adventure *game, cok_character *who, bool jewel)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *c = who->record;
    uint16_t value = jewel ? appraise_jewel(&game->vm.seed) : appraise_gem(&game->vm.seed);
    char text[48];
    snprintf(text, sizeof text, "The %s is valued at %u steel.", jewel ? "jewelry" : "gem", value);
    queen_say(game, 1, 12, text, 0x0b);
    bool over;
    uint16_t fit;
    if (!queen_overloaded(game, c, 1, &over, &fit)) return false;
    bool keep = !over && cok_field_u8(L, c, COK_FIELD_ITEM_COUNT) < 16;
    static const char *const sell_keep[] = {"Sell", "Keep"};
    queen_log_menu(game, sell_keep, keep ? 2 : 1);
    int pick = queen_bar_menu(game, "", sell_keep, keep ? 2 : 1, false);
    if (pick < 0) return false;
    if (keep && pick == 1) {
        queen_log_choice(game, 1);
        return appraise_keep(game, who, jewel, value);
    }
    queen_log_choice(game, 0);
    return sell_give(game, c, value, "Overloaded. Money will be put in Pool.");
}

enum { APPRAISE_GEMS, APPRAISE_JEWELRY, APPRAISE_EXIT };

static bool appraise(cok_adventure *game)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    size_t i = cok_party_index(&game->party, game->vm.character);
    if (i >= game->party.count) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no member selected");
        return false;
    }
    cok_character *who = game->party.members[i];
    uint8_t *c = who->record;
    if (cok_field_u16_at(L, c, COK_FIELD_COINS, 5) == 0 &&
        cok_field_u16_at(L, c, COK_FIELD_COINS, 6) == 0) {
        queen_bar_message(game, "No Gems or Jewelry");
        return true;
    }
    for (;;) {
        uint16_t gems = cok_field_u16_at(L, c, COK_FIELD_COINS, 5);
        uint16_t jewelry = cok_field_u16_at(L, c, COK_FIELD_COINS, 6);
        if (gems == 0 && jewelry == 0) break;
        queen_full_window(game);
        queen_name_line(game, who, 1, 1, false);
        queen_say(game, 1, 7, "You have a fine collection of:", 0x0b);
        char text[48];
        snprintf(text, sizeof text, "gems : %d", (int)(int16_t)gems); /* 1df9:0057, signed */
        queen_say(game, 1, 9, text, 0x0b);
        snprintf(text, sizeof text, "jewelry : %d", (int)(int16_t)jewelry);
        queen_say(game, 1, 10, text, 0x0b);
        const char *labels[3];
        int codes[3];
        size_t n = 0;
        if (gems != 0) { codes[n] = APPRAISE_GEMS; labels[n++] = "Gems"; }
        if (jewelry != 0) { codes[n] = APPRAISE_JEWELRY; labels[n++] = "Jewelry"; }
        codes[n] = APPRAISE_EXIT; labels[n++] = "Exit";
        queen_log_menu(game, labels, n);
        int choice = queen_bar_menu_list(game, "Appraise : ", labels, n, true);
        if (choice < 0) return false;
        /* Escape is Exit; a code that is no button does nothing (the pass ends anyway). */
        int code = choice == 0x1b ? APPRAISE_EXIT
                   : choice < (int)n ? codes[choice]
                                     : -1;
        bool exit = code == APPRAISE_EXIT;
        queen_log_choice(game, code);
        if (code == APPRAISE_GEMS) {
            cok_field_set16_at(L, c, COK_FIELD_COINS, 5, (uint16_t)(gems - 1));
            if (!appraise_one(game, who, false)) return false;
        } else if (code == APPRAISE_JEWELRY) {
            cok_field_set16_at(L, c, COK_FIELD_COINS, 6, (uint16_t)(jewelry - 1));
            if (!appraise_one(game, who, true)) return false;
        }
        if (!appraise_stats(game, who)) return false;
        if (exit) break;
    }
    return true;
}

/* The shop's Sell (771f:0be4, part 41a): the price is half the value (the value word +0x2e), times
 * the count for a counted item (not a bundle of 0x49), a word. Above 0 the member is offered that
 * many steel pieces for the item, else told it is worthless (a single "is", several "are"). Yes:
 * the message, the item leaves the member's items (cok_character_remove_item: its weight is not
 * touched, the menu's recompute does that) and the money goes to the member (sell_give). The
 * item's name and count are read before it leaves. May_lose is the caller's (queen_view.c). False
 * where the run stopped. */
bool queen_sell(cok_adventure *game, cok_character *who, size_t index)
{
    uint8_t *item = who->items[index];
    uint16_t price = (uint16_t)((item[SHOP_VALUE] | item[SHOP_VALUE + 1] << 8) >> 1);
    bool bundle = item[SHOP_TYPE] == SHOP_BUNDLE;
    if (item[SHOP_COUNT] > 1 && !bundle) price = (uint16_t)(price * item[SHOP_COUNT]);
    char name[96], text[160], prompt[64];
    queen_item_name(&game->party, item, false, name, sizeof name);
    bool one = item[SHOP_COUNT] < 2;
    if (price > 0) {
        snprintf(text, sizeof text, "I'll give you %u steel pieces for your %s", (unsigned)price,
                 name);
        snprintf(prompt, sizeof prompt, "Will you sell %s", one || bundle ? "it? " : "them? ");
    } else if (one) {
        snprintf(text, sizeof text, "Your %s is worthless to me.", name);
        snprintf(prompt, sizeof prompt, "Shall I dispose of it for you? ");
    } else {
        snprintf(text, sizeof text, "Your %s are worthless.", name);
        snprintf(prompt, sizeof prompt, "Would you like to discard them? ");
    }
    if (!queen_print_window(game, text, 1, 0x15, 0x26, 0x16, 0x0b, true)) return false;
    int yes = queen_ask(game, prompt, game->picture_shown);
    if (yes < 0) return false;
    if (yes) {
        if (price > 0)
            queen_bar_message(game, "Sold!");
        else if (one)
            queen_bar_message(game, "I will give it to one of my sons.");
        else
            queen_bar_message(game, "Very well.\tI'll take them.");
        cok_character_remove_item(who, index);
        if (!sell_give(game, who->record, price, "Overloaded.\tMoney will be put in pool."))
            return false;
    }
    queen_clear_cells(game, 1, 0x15, 0x26, 0x16);
    return true;
}

/* The shop's Id (771f:0e61, part 41a): a bundle (0x49) is "Fool! You must remove them from the
 * bundle first!" and nothing else. Else 20 steel pieces for the item, asked "Is It a Deal? ": Yes
 * takes them from the member's steel, then from the member's steel and the pool's steel together
 * (the pool gives the rest), else "Not Enough Money" (its wait, the money kept). Paid, the
 * item's unknown bits (+0x33 bits 0-2) are cleared when set, and "It looks like some sort of %s"
 * says what it is now; when nothing is unknown, "I can't tell anything new about your %s". The
 * money is gone either way. A readied item is identified too. False where the run stopped. */
bool queen_identify(cok_adventure *game, cok_character *who, size_t index)
{
    uint8_t *item = who->items[index];
    const cok_character_layout *L = cok_game_rules(game)->character;
    char name[96], text[160];
    cok_ecl *vm = &game->vm;
    if (item[SHOP_TYPE] == SHOP_BUNDLE) {
        return queen_print_window(game, "Fool! You must remove them from the bundle first!", 1,
                                  0x15, 0x26, 0x16, 0x0b, true);
    }
    queen_item_name(&game->party, item, false, name, sizeof name);
    snprintf(text, sizeof text, "For 20 steel pieces I'll identify your %s", name);
    if (!queen_print_window(game, text, 1, 0x15, 0x26, 0x16, 0x0b, true)) return false;
    int yes = queen_ask(game, "Is It a Deal? ", game->picture_shown);
    if (yes < 0) return false;
    if (!yes) {
        queen_clear_cells(game, 1, 0x15, 0x26, 0x16);
        return true;
    }
    uint32_t steel = cok_field_u16_at(L, who->record, COK_FIELD_COINS, 4);
    uint32_t pool = game->pool.coins[4];
    if (steel >= 20) {
        cok_field_set16_at(L, who->record, COK_FIELD_COINS, 4, (uint16_t)(steel - 20));
    } else if ((int32_t)(uint32_t)(steel + pool) >= 20) {
        game->pool.coins[4] = (uint32_t)(pool - (20 - steel));
        cok_field_set16_at(L, who->record, COK_FIELD_COINS, 4, 0);
    } else {
        queen_bar_message(game, "Not Enough Money");
        cok_dark_queen_wait(game, 100u * cok_ecl_load_var(vm, 0x12));
        queen_clear_cells(game, 1, 0x15, 0x26, 0x16);
        return true;
    }
    if ((item[SHOP_UNKNOWN] & 7) == 0) {
        snprintf(text, sizeof text, "I can't tell anything new about your %s", name);
        if (!queen_print_window(game, text, 1, 0x15, 0x26, 0x16, 0x0b, true)) return false;
    } else {
        item[SHOP_UNKNOWN] &= 0xf8;
        queen_item_name(&game->party, item, false, name, sizeof name);
        snprintf(text, sizeof text, "It looks like some sort of %s", name);
        if (!queen_print_window(game, text, 1, 0x15, 0x26, 0x16, 0x0b, true)) return false;
    }
    cok_dark_queen_wait(game, 100u * cok_ecl_load_var(vm, 0x12));
    queen_clear_cells(game, 1, 0x15, 0x26, 0x16);
    return true;
}

/* The shop's menu (771f:06f4) and its codes, in the order the list draws them. */
enum { SHOP_BUY, SHOP_VIEW, SHOP_TAKE, SHOP_POOL, SHOP_SHARE, SHOP_APPRAISE, SHOP_EXIT, SHOP_ITEMS };
static const char *const shop_words[SHOP_ITEMS] = {"Buy", "View", "Take", "Pool", "Share",
                                                   "Appraise", "Exit"};

/* 771f:06f4, the shop: the mode is 1 (the one before in last_mode, put back on the way out) and the screen as it was
 * drawn without the shop's frame (the script's text stays under the menu, measured), the
 * party's list and the pool's coins cleared (all seven, as the temple does). The menu is "Buy
 * View Take Pool Share Appraise Exit" with money in the pool, else without Take and Share.
 * Every pick redraws the screen but Share (Pool's redraw is always made: it hangs on a local
 * that only Appraise sets). Escape is Exit; Down, End, Home and Up pick a member
 * (queen_member_key), other codes do nothing. Appraise is part 41a's. Exit with money in the
 * pool asks whether to go back for it: Yes goes on, No and Escape leave. False where the run
 * stopped or the keys ran out (the mode and the pool are left as they are). */
static bool shop(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    vm->last_mode = vm->mode; /* 771f:06fd: DS:ae67, which the way out reads (0996) */
    vm->mode = 1;
    game->shop_frame = false; /* 771f:06fa: DS:bee9 clear while the screen is drawn */
    bool drawn = queen_screen_as_it_was(game);
    game->shop_frame = true;
    if (!drawn) return false;
    queen_camp_party_list(game);
    memset(game->pool.coins, 0, sizeof game->pool.coins);
    for (;;) {
        bool money, items;
        queen_pool_flags(game, &money, &items);
        const char *labels[SHOP_ITEMS];
        int codes[SHOP_ITEMS];
        size_t n = 0;
        codes[n] = SHOP_BUY; labels[n++] = shop_words[SHOP_BUY];
        codes[n] = SHOP_VIEW; labels[n++] = shop_words[SHOP_VIEW];
        if (money) { codes[n] = SHOP_TAKE; labels[n++] = shop_words[SHOP_TAKE]; }
        codes[n] = SHOP_POOL; labels[n++] = shop_words[SHOP_POOL];
        if (money) { codes[n] = SHOP_SHARE; labels[n++] = shop_words[SHOP_SHARE]; }
        codes[n] = SHOP_APPRAISE; labels[n++] = shop_words[SHOP_APPRAISE];
        codes[n] = SHOP_EXIT; labels[n++] = shop_words[SHOP_EXIT];
        queen_log_menu(game, labels, n);
        int choice = queen_bar_menu_list(game, "", labels, n, true);
        if (choice < 0) return false;
        int code;
        if (choice == 0x1b) {
            code = SHOP_EXIT;
        } else if (choice == 0x84 || choice == 0x85 || choice == 0x87 || choice == 0x88) {
            queen_member_key(game, choice); /* Down, End, Home, Up: all four, the treasure's two aside */
            continue;
        } else if (choice < (int)n) {
            code = codes[choice];
        } else {
            continue; /* other codes do nothing */
        }
        queen_log_choice(game, code);
        switch (code) {
        case SHOP_BUY:
            if (!shop_buy(game)) return false;
            if (!queen_screen_as_it_was(game)) return false;
            break;
        case SHOP_VIEW: /* the sheet draws the screen itself: once is enough */
            if (!queen_view_member(game)) return false;
            if (!queen_screen_as_it_was(game)) return false;
            break;
        case SHOP_TAKE:
            if (!queen_take_money(game)) return false;
            if (!queen_screen_as_it_was(game)) return false;
            break;
        case SHOP_POOL:
            cok_pool_gather(game);
            if (!queen_screen_as_it_was(game)) return false;
            break;
        case SHOP_SHARE:
            if (!queen_share_pool(game)) return false;
            break;
        case SHOP_APPRAISE:
            if (!appraise(game)) return false;
            if (!queen_screen_as_it_was(game)) return false;
            break;
        case SHOP_EXIT: {
            queen_pool_flags(game, &money, &items);
            if (!money) {
                vm->mode = vm->last_mode;
                return true;
            }
            if (!queen_print_window(game, "as you leave, the shopkeeper says, 'excuse me but you "
                                          "have left some money here.' ",
                                    1, 0x11, 0x26, 0x16, 7, true))
                return false;
            if (!queen_print_window(game, "do you want to go back and get your money?", 1, 0x11,
                                    0x26, 0x16, 0x0b, false))
                return false;
            int yes = queen_ask(game, "", game->picture_shown);
            if (yes < 0) return false;
            if (yes == 0) {
                vm->mode = vm->last_mode;
                return true;
            }
            queen_clear_cells(game, 1, 0x11, 0x26, 0x16);
            break;
        }
        default:
            break;
        }
    }
}

bool queen_shop_for_test(cok_adventure *game)
{
    return shop(game);
}

/* 6c70:335e, STOCK TREASURE n: the pool is cleared (75cc:151b), n (its low byte; below 1 or above 9
 * is 1) gives the items of its ids (each id's entry, skipped where the entry starts 0xff; id 0xff
 * is a random scroll, drawn afresh), each put at the head of the pool, then the shop (shop). Its
 * end clears the pool again (34c8), unless the shop stopped or the keys ran out: the flows read
 * the pool there. No redraw here. */
void queen_stock(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    cok_monster_clear(game);
    unsigned n = (uint8_t)cok_ecl_value(vm, 0);
    if (n < 1 || n > 9) n = 1;
    const cok_rules *rules = cok_game_rules(game);
    for (size_t r = 0; r < sizeof shop_runs / sizeof shop_runs[0]; ++r) {
        if (shop_runs[r].stock != n) continue;
        for (unsigned k = shop_runs[r].first; k <= shop_runs[r].last; ++k) {
            uint8_t entry[COK_ITEM_ENTRY];
            if (k == 0xff) {
                cok_dark_queen_random_scroll(rules, &vm->seed, entry);
            } else {
                if (game->item_table[k][0] == 0xff) continue;
                memcpy(entry, game->item_table[k], COK_ITEM_ENTRY);
            }
            uint8_t item[COK_ITEM_SIZE] = {0};
            memcpy(item + rules->item_record.file_at, entry, COK_ITEM_ENTRY);
            item[SHOP_UNKNOWN] &= 0xf8; /* the stock's item is known: its low three bits cleared */
            if (!shop_put(game, item)) return;
        }
    }
    if (!shop(game)) return;
    cok_monster_clear(game); /* 34c8: what is not bought, and the pool's money, are gone */
}
