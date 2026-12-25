#include "queen_vault.h"

#include "dark_queen.h"
#include "ecl.h"
#include "monster.h"
#include "party.h"
#include "queen.h"
#include "queen_camp.h"
#include "queen_shop.h"
#include "queen_view.h"
#include "treasure.h"

#include <stdio.h>
#include <string.h>

/* The vault's menu (dqk 771f:09a0, 580 bytes; the file's read and write at 604b:35bc and 3600).
 * Its shape is queen_shop.c's shop: the screen, the party's list, the bar and the keys of a
 * member. Each stop of a callee returns false at once, with nothing written. */

/* The letter of the visit's file: 'T' (DS:c3ea), the letter the vault has after a visit. 'Z' is
 * no vault (a new game). */
enum { VAULT_NONE = 'Z', VAULT_VISIT = 'T' };

/* The menu's codes, in the order the bar draws them. */
enum { VAULT_VIEW, VAULT_TAKE, VAULT_POOL, VAULT_MONEY, VAULT_ITEMS, VAULT_EXIT, VAULT_WORDS };
static const char *const vault_words[VAULT_WORDS] = {"View", "Take", "Pool", "Money", "Items",
                                                     "Exit"};

/* The selected member (vm->character), NULL for none. */
static cok_character *vault_member(cok_adventure *game)
{
    size_t i = cok_party_index(&game->party, game->vm.character);
    return i < game->party.count ? game->party.members[i] : NULL;
}

/* The member's coins 4-6 (steel, gems, jewelry) hold something: as an unsigned word each. */
static bool vault_has_money(cok_adventure *game, const cok_character *who)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    for (int k = 4; k < 7; ++k)
        if (cok_field_u16_at(L, who->record, COK_FIELD_COINS, k) != 0) return true;
    return false;
}

/* 604b:35bc: the letter's file (VAULT<letter>.DAT, any case) read into the pool: its three coins
 * (steel, gems, jewelry, each a little-endian long) and its items after the pool's, in the file's
 * order. The count is the number of items (queen_vault_count). Letter 'Z': nothing. No file: nothing
 * and the count not touched (an empty vault). A file that cannot be read: the run stops, LOAD_FAILED.
 * False where the run stopped. */
static bool vault_read(cok_adventure *game)
{
    if (game->vault_letter == VAULT_NONE) return true;
    const cok_rules *rules = cok_game_rules(game);
    char name[32], path[700];
    snprintf(name, sizeof name, "%s%c.%s", rules->saves.vault, game->vault_letter,
             rules->saves.vault_extension);
    if (!queen_find_save(game, name, path, sizeof path)) return true;
    cok_vault vault = {0};
    bool missing = false;
    if (!cok_vault_read_game(path, rules, &vault, &missing, game->error, sizeof game->error)) {
        if (missing) return true;
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "%s", game->error);
        return false;
    }
    for (int k = 0; k < 3; ++k)
        game->pool.coins[4 + k] =
            (uint32_t)vault.coins[4 * k] | (uint32_t)vault.coins[4 * k + 1] << 8 |
            (uint32_t)vault.coins[4 * k + 2] << 16 | (uint32_t)vault.coins[4 * k + 3] << 24;
    for (size_t i = 0; i < vault.item_count; ++i) {
        if (cok_adventure_pool_insert(game, game->pool.item_count, vault.items + i * COK_ITEM_SIZE))
            continue;
        cok_vault_free(&vault);
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
        return false;
    }
    *queen_vault_count(game) = (int)vault.item_count;
    cok_vault_free(&vault);
    return true;
}

/* 604b:3600: the pool (its three coins, then its items in order) written as VAULTT.DAT in the
 * save folder, with the item table as the fill (cok_vault_write_game). A failure stops the run.
 * False where it did. */
static bool vault_write(cok_adventure *game)
{
    const cok_rules *rules = cok_game_rules(game);
    char path[700];
    snprintf(path, sizeof path, "%s/%s%c.%s", game->save_dir, rules->saves.vault, VAULT_VISIT,
             rules->saves.vault_extension);
    cok_vault vault = {0};
    for (int k = 0; k < 3; ++k)
        for (int b = 0; b < 4; ++b)
            vault.coins[4 * k + b] = (uint8_t)(game->pool.coins[4 + k] >> (8 * b));
    vault.items = (uint8_t *)game->pool.items;
    vault.item_count = game->pool.item_count;
    bool ok = cok_vault_write_game(path, rules, &vault, &game->item_table[0][0],
                                   sizeof game->item_table, game->error, sizeof game->error);
    if (!ok) cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "%s", game->error);
    return ok;
}

/* 771f:09a0 proper. The menu's bar: View; Take with money or items in the pool; Pool; Money with
 * coins in the member; Items with items; Exit. Escape is Exit; Down, End, Home and Up pick a
 * member (queen_member_key); other codes do nothing. View and Items draw the screen again after
 * (Items does not start the last member, View does). Take is queen_take (it draws the screen
 * itself). Money is queen_vault_money, then the clear of its window (1, 0x11 to 0x26, 0x16). Exit
 * ends the menu with no question. False where the run stopped or the keys ran out (nothing written,
 * the pool as it is). */
static bool vault_visit(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    if (game->save_dir[0] == '\0') {
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "no directory for the vault's files");
        return false;
    }
    vm->mode = 10;
    game->shop_frame = true; /* DS:db62 */
    if (!queen_screen_as_it_was(game)) return false; /* 177e:1ad1 */
    queen_camp_party_list(game);
    cok_pool_free_items(&game->pool);
    memset(game->pool.coins, 0, sizeof game->pool.coins);
    if (!vault_read(game)) return false;
    for (;;) {
        bool money, items;
        queen_pool_flags(game, &money, &items);
        cok_character *member = vault_member(game);
        bool member_money = member != NULL && vault_has_money(game, member);
        bool member_items = member != NULL && member->item_count > 0;
        const char *labels[VAULT_WORDS];
        int codes[VAULT_WORDS];
        size_t n = 0;
        codes[n] = VAULT_VIEW; labels[n++] = vault_words[VAULT_VIEW];
        if (money || items) { codes[n] = VAULT_TAKE; labels[n++] = vault_words[VAULT_TAKE]; }
        codes[n] = VAULT_POOL; labels[n++] = vault_words[VAULT_POOL];
        if (member_money) { codes[n] = VAULT_MONEY; labels[n++] = vault_words[VAULT_MONEY]; }
        if (member_items) { codes[n] = VAULT_ITEMS; labels[n++] = vault_words[VAULT_ITEMS]; }
        codes[n] = VAULT_EXIT; labels[n++] = vault_words[VAULT_EXIT];
        queen_log_menu(game, labels, n);
        int choice = queen_bar_menu_list(game, "", labels, n, true); /* 0ac0: 1bdb:1a1b, with the list */
        if (choice < 0) return false;
        member = vault_member(game); /* a click on the list may have picked another, the bar as it was */
        int code;
        if (choice == 0x1b) {
            code = VAULT_EXIT;
        } else if (choice == 0x84 || choice == 0x85 || choice == 0x87 || choice == 0x88) {
            queen_member_key(game, choice);
            continue;
        } else if (choice < (int)n) {
            code = codes[choice];
        } else {
            continue; /* other codes do nothing */
        }
        queen_log_choice(game, code);
        switch (code) {
        case VAULT_VIEW:
            if (!queen_view_member(game)) return false;
            if (!queen_screen_as_it_was(game)) return false;
            break;
        case VAULT_TAKE:
            if (!queen_take(game)) return false;
            break;
        case VAULT_POOL:
            cok_pool_gather(game);
            break;
        case VAULT_MONEY:
            if (!queen_vault_money(game, member)) return false;
            queen_clear_cells(game, 1, 0x11, 0x26, 0x16);
            break;
        case VAULT_ITEMS:
            if (!queen_view_items(game, member, NULL)) return false;
            if (!queen_screen_as_it_was(game)) return false;
            break;
        case VAULT_EXIT:
            game->vault_letter = VAULT_VISIT;
            if (!vault_write(game)) return false;
            cok_monster_clear(game); /* 75cc:151b: what is left in the pool goes */
            return true;
        default:
            break;
        }
    }
}

void queen_vault(cok_adventure *game)
{
    vault_visit(game);
}
