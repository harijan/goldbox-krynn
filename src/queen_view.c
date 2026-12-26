#include "queen_view.h"

#include "arena.h"
#include "dark_queen.h"
#include "ecl.h"
#include "queen_camp.h"
#include "queen_items.h"
#include "queen_levels.h"
#include "queen_shop.h"
#include "queen_vault.h"
#include "round.h"
#include "treasure.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The character sheet's menu of The Dark Queen of Krynn: Items
 * (dqk 86b8:0f41) and the routines it calls (see docs/games.md, "Dark
 * Queen's saved games and party"). */

enum {
    ITEM_TYPE = 0x28, ITEM_BONUS = 0x30, ITEM_READIED = 0x32, ITEM_UNKNOWN = 0x33,
    ITEM_FLAG = 0x34, ITEM_COUNT = 0x35, ITEM_WEIGHT = 0x2c, ITEM_SPECIAL = 0x36,
    SCROLL = 0x49,
};

/* The Items menu's buttons' numbers, by the order of DS:4fb0's words
 * "Rdy Use Trade Deposit Drop Halve Join Sell Id Exit" (1bdb:0005 adds
 * them). */
enum { B_READY, B_USE, B_TRADE, B_DEPOSIT, B_DROP, B_HALVE, B_JOIN, B_SELL, B_ID, B_EXIT };
/* The member last given to (DS:c3eb), by Items' Trade and the coins': the
 * member viewed where View starts (queen_view_start, 86b8:0b1d). Cast's picker
 * (part 46c) keeps it too, and clears it where it is left. The original clears it
 * nowhere else but at the program's start (6478:074d): after a load or a removal
 * (Drop) it still points at the record's place in the pool, so its picker opens on
 * whoever was loaded there, or on none (the freed record: measured). The port
 * forgets it at a new game and at a load; a member removed since is not read, only
 * looked for: the picker opens on the first member then (queen_which_member). */
static cok_character *last_target;

void queen_view_start(cok_character *member)
{
    last_target = member;
}

cok_character *queen_view_last(void)
{
    return last_target;
}

void queen_view_set_last(cok_character *member)
{
    last_target = member;
}

void queen_view_forget_last(void)
{
    last_target = NULL;
}

static const char *const button_names[] = {"Rdy",  "Use",  "Trade", "Deposit", "Drop",
                                           "Halve", "Join", "Sell",  "Id",      "Exit"};

static bool stats(cok_adventure *game, cok_character *character)
{
    char error[300];
    if (cok_character_stats(character, cok_game_rules(game), &game->item_types, error,
                            sizeof error))
        return true;
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", error);
    return false;
}

/* The scrolls (6fd8:43f7: the types of the import's scroll_types). */
static bool is_scroll(const cok_rules *rules, const uint8_t *item)
{
    for (const uint8_t *t = rules->characters.import->scroll_types; *t != 0xff; ++t)
        if (item[rules->item_record.type] == *t) return true;
    return false;
}

/* 86b8:0da0: whether item may be given away or dropped: not readied ("Must
 * be unreadied"); a scroll with a spell to scribe (+0x36-+0x38's 0x80) asks
 * "<name> was going to scribe from that scroll" and "is it Okay to lose
 * it?". The cells 1-38 by 21-22 are cleared after. */
static int may_lose(cok_adventure *game, cok_character *character, const uint8_t *item)
{
    int answer = 1;
    const cok_rules *rules = cok_game_rules(game);
    if (item[ITEM_READIED] != 0) {
        queen_bar_message(game, "Must be unreadied");
        answer = 0;
    } else if (is_scroll(rules, item) &&
               ((item[ITEM_SPECIAL] | item[ITEM_SPECIAL + 1] | item[ITEM_SPECIAL + 2]) & 0x80) !=
                   0) {
        if (item[ITEM_TYPE] == SCROLL)
            return cok_adventure_not_yet(game, "an unscribed scroll bundle dropped", "dqk 86b8:0da0")
                       ? 1
                       : -1;
        queen_name_line(game, character, 1, 0x15, false);
        char name[17];
        cok_field_name(rules->character, character->record, name);
        game->vm.cursor = (cok_text_cursor){(int)strlen(name) + 2, 0x15};
        if (!queen_print_window(game, " was going to scribe from that scroll", 1, 0x15, 0x26, 0x16,
                                0x0b, false))
            return -1;
        answer = queen_ask(game, "is it Okay to lose it? ", false);
        if (answer < 0) return -1;
    }
    queen_clear_cells(game, 1, 0x15, 0x26, 0x16);
    return answer;
}

/* 86b8:2fbf's join test (stack only, with a count): who holds an item a of item's kind, the
 * words (+0x29-+0x2b), type, bonus, +0x31, flag, weight (+0x2c word), special (+0x36, below 2)
 * and +0x37-+0x38 equal. The count of a is not tested and +0x33 is not compared (1fda does). */
static bool joinable(const cok_character *who, const uint8_t *item)
{
    for (size_t j = 0; j < who->item_count; ++j) {
        const uint8_t *a = who->items[j];
        if (a[0x29] == item[0x29] && a[0x2a] == item[0x2a] && a[0x2b] == item[0x2b] &&
            a[ITEM_TYPE] == item[ITEM_TYPE] && a[ITEM_BONUS] == item[ITEM_BONUS] &&
            a[0x31] == item[0x31] && a[ITEM_FLAG] == item[ITEM_FLAG] &&
            a[ITEM_WEIGHT] == item[ITEM_WEIGHT] && a[ITEM_WEIGHT + 1] == item[ITEM_WEIGHT + 1] &&
            a[ITEM_SPECIAL] == item[ITEM_SPECIAL] && a[ITEM_SPECIAL] < 2 &&
            a[0x37] == item[0x37] && a[0x38] == item[0x38])
            return true;
    }
    return false;
}

/* Whether the weight of item (its weight times its count) would overload
 * who (86b8:2fbf: the sixteenth item, or past the strength's allowance and
 * 1,500 more). With stack (Take's items, 771f:0295), an item with a count
 * that joins one of who's is not refused for the sixteenth. Trade passes
 * false. */
static bool overloads(cok_adventure *game, cok_character *who, const uint8_t *item, bool stack,
                      bool *failed)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    char error[300];
    *failed = !cok_character_stats(who, rules, &game->item_types, error, sizeof error);
    if (*failed) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", error);
        return false;
    }
    bool over = false;
    bool joins = stack && item[ITEM_COUNT] > 0 && joinable(who, item);
    if (cok_field_u8(L, who->record, COK_FIELD_ITEM_COUNT) > 15 && !joins) over = true;
    uint16_t weight = (uint16_t)(item[ITEM_WEIGHT] | item[ITEM_WEIGHT + 1] << 8);
    if (item[ITEM_COUNT] != 0) weight = (uint16_t)(weight * item[ITEM_COUNT]);
    int16_t allowance;
    if (!cok_character_allowance(who->record, rules, &allowance, error, sizeof error)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", error);
        *failed = true;
        return false;
    }
    uint16_t most = (uint16_t)((uint16_t)allowance + 0x5dc);
    if (most < (uint16_t)(cok_field_u16(L, who->record, COK_FIELD_WEIGHT) + weight)) over = true;
    return over;
}

/* 86b8:3ae5: which member to give to: the party's list with the current
 * one (the last asked, *to; no row where that is NULL: the vault's Items before any View; Select
 * gives none then, Up and Home the last member (3cb6), and Down and End, which read the next one
 * through NULL (3c3d), here the first) in light cyan, the bar
 * "prompt" over Select and Exit; Down or End the next member, Up or Home
 * the one before (wrapping), Select its member, Exit or Escape none.
 * NULL for none; *failed where the run stopped. */
cok_character *queen_which_member(cok_adventure *game, const char *prompt, cok_character *to,
                                  bool *failed)
{
    return queen_pick_member(game, prompt, to, true, failed);
}

/* queen_which_member with the bar's Exit (exit_item) or without it: "Select" alone, and Escape takes the
 * member shown (WHO's, measured). A click on a member's row makes it the current one in both. WHO gives the
 * selected member itself as the pointer (6c70:304d: &DS:ad67), so there it moves with the list. */
cok_character *queen_pick_member(cok_adventure *game, const char *prompt, cok_character *to,
                                  bool exit_item, bool *failed)
{
    static const char *const items[] = {"Select", "Exit"};
    cok_party *party = &game->party;
    cok_ecl *vm = &game->vm;
    size_t at = to != NULL ? cok_party_index(party, to->record) : 0;
    if (at >= party->count) at = 0;
    bool none = to == NULL && exit_item;
    char line[64];
    snprintf(line, sizeof line, "%s ", prompt);
    for (;;) {
        if (!exit_item) vm->character = party->members[at]->record;
        queen_party_list(game, none ? NULL : party->members[at]->record);
        cok_adventure_log(game, "menu", exit_item ? "Select Exit" : "Select");
        /* Each member's row of the list is a mouse area (1bdb:0c00, mode 7:
         * the rows from pixel 32, 8 a member): a click makes that member
         * the current one. */
        queen_rect rows[9];
        size_t n = party->count < 9 ? party->count : 9; /* 0c38 */
        for (size_t i = 0; i < n; ++i)
            rows[i] = (queen_rect){32 + 8 * (int)i, vm->mode == 0 ? 8 : 136, 40 + 8 * (int)i, 320};
        int choice = queen_bar_menu_areas(game, line, items, exit_item ? 2 : 1, true, rows, n);
        if (choice >= QUEEN_AREA && choice < QUEEN_AREA + (int)n) {
            at = (size_t)(choice - QUEEN_AREA);
            none = false;
            continue;
        }
        if (choice < 0) {
            *failed = true;
            return NULL;
        }
        if (choice == 0) return none ? NULL : party->members[at];
        if (exit_item && (choice == 1 || choice == 0x1b)) return NULL;
        if (choice == 0x1b) return party->members[at];
        if (choice == 0x84 || choice == 0x85) { /* Down, End */
            at = !none && at + 1 < party->count ? at + 1 : 0;
            none = false;
        } else if (choice == 0x87 || choice == 0x88) { /* Home, Up */
            at = !none && at > 0 ? at - 1 : party->count - 1;
            none = false;
        }
    }
}

/* The selected member (vm.character, DS:ad67: 16f7's holder), NULL where none is (undefined). */
static cok_character *selected(cok_adventure *game)
{
    size_t i = game->vm.character == NULL ? game->party.count : cok_party_index(&game->party, game->vm.character);
    if (i >= game->party.count) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "an item's power is read through the selected member, none "
                                                    "is (DS:ad67, 86b8:16f7)");
        return NULL;
    }
    return game->party.members[i];
}

/* 78e4:4f34 (effect 0x7f, the item's power on or off; its effect is item[0x37]): removing takes the first effect of that
 * id off c (017d, no node); else the id is added for 0 minutes, value 0xff, on remove unless it is 0x96 (19c2). Readying
 * the spiritual hammer, Remove Curse's unready and 86b8:16f7's power 0 go through it. */
bool queen_item_power(cok_adventure *game, cok_character *c, uint8_t *item, bool removing)
{
    uint8_t id = item[0x37];
    if (removing) return cok_effects_remove(&game->effects, c, NULL, id) || cok_adventure_effect_failed(game);
    return queen_add_raw(game, c, id, 0, 0xff, id != 0x96);
}

/* The item's index in c's list (the cast may move the list, so the item is held by it), or c's count where it is not one of them. */
static size_t power_index(const cok_character *c, const uint8_t *item)
{
    for (size_t i = 0; i < c->item_count; ++i)
        if (c->items[i] == item) return i;
    return c->item_count;
}

/* The row of spell id in the spell table (DS:27e9, 0x16 bytes each): its kind (a word at +0) and its level (+2). */
static void power_spell(const cok_rules *rules, unsigned id, unsigned *kind, unsigned *level)
{
    long at = 0x27e9 + (long)id * 0x16;
    *kind = (unsigned)cok_data_held(rules->data, at) | (unsigned)cok_data_held(rules->data, at + 1) << 8;
    *level = cok_data_held(rules->data, at + 2);
}

/* part 50b, 86b8:16f7's power 0 for the cursed Eyes (+0x37 0x8c), put on: in a battle the item's name ("Item:" and the
 * name on row 23, the holder's stone) is drawn with its pause and cleared, and in the camp the pause alone (one draw); then
 * the gaze's cast (queen_cast, 0x8c, capped by +0x18c) with rolls.item 1 and the holder as the caster (DS:ad67, put back
 * after). A computer's (+0x18c 1) gets no redraw first, a player's does (mode 5). The item is held by its index while the
 * cast runs, as Use does, since the cast may take items away. DS:bd91 (the original sets it to 1 here) is not ported
 * (DARK-QUEEN.md's decision 1). */
static bool power_gaze(cok_adventure *game, cok_character *c, uint8_t *item)
{
    cok_ecl *vm = &game->vm;
    uint8_t *r = c->record;
    if (vm->mode == 5 && r[0x18c] == 0 && !cok_arena_redraw(game)) return false;
    if (vm->mode == 5) {
        char name[96];
        queen_item_name(&game->party, item, false, name, sizeof name);
        if (!cok_arena_text(game, 0, 0x17, "Item:", 7, 0)) return false;
        if (!cok_arena_text(game, 5, 0x17, name, 7, 0)) return false;
    }
    cok_arena_pause(game);
    if (vm->mode == 5) cok_arena_clear_text(game);
    game->effects.rolls.item = 1;
    uint8_t *holder = vm->character;
    vm->character = r;
    size_t at = power_index(c, item);
    c->held = at < c->item_count ? at + 1 : 0;
    bool unused;
    bool ok = queen_cast(game, 0x8c, r[0x18c] != 0, false, &unused);
    c->held = 0;
    vm->character = holder;
    game->effects.rolls.item = 0;
    return ok;
}

/* part 50b, 86b8:16f7: an item's power put on (on) or off, after its readied byte (+0x32) is written. The holder is c (DS:ad67
 * in the original, the same member here). Power 0 (+0x38 0x80's low bits): the cursed Eyes' gaze on (power_gaze), else
 * queen_item_power. Power 1 (the mage's fifth-level spells): +0x17d is n on the mage's level (c[0xaa], 1 to 29; the table of
 * queen_mage_fifth_spells) and twice n on; off, n, and the memorised spells (+0xce, 0x89 bytes) of the level-5 kind 2 above it
 * are taken away, in order, from the one past n. A marked spell (bit 7) is not read: the spell rows past 0x7f are not kind 2
 * level 5 (checked on the table), so the original counts and clears none of them. Powers 3 and 5 recompute the strength
 * (cok_effects_ability, the stat 0); power 9 off takes effect 0x17 off. Every other power does nothing. */
static bool power_change(cok_adventure *game, cok_character *c, uint8_t *item, bool on)
{
    const cok_rules *rules = cok_game_rules(game);
    uint8_t *r = c->record;
    switch (item[0x38] & 0x7f) {
    case 0:
        if (on && item[0x37] == 0x8c) return power_gaze(game, c, item);
        return queen_item_power(game, c, item, !on);
    case 1: {
        uint8_t n = queen_mage_fifth_spells(rules, r);
        if (on) {
            r[0x17d] = (uint8_t)(2 * n);
            return true;
        }
        r[0x17d] = n;
        unsigned count = 0;
        for (unsigned i = 0; i <= 0x88; ++i) {
            uint8_t id = r[0xce + i];
            if (id == 0 || (id & 0x80) != 0) continue;
            unsigned kind, level;
            power_spell(rules, id, &kind, &level);
            if (kind != 2 || level != 5) continue;
            if (++count > n) r[0xce + i] = 0;
        }
        return true;
    }
    case 3:
    case 5: return cok_effects_ability(&game->effects, c, 0) || cok_adventure_effect_failed(game);
    case 9:
        if (on) return true;
        return cok_effects_remove(&game->effects, c, NULL, 0x17) || cok_adventure_effect_failed(game);
    default: return true;
    }
}

/* 86b8:1965's readied branch with the holder named (c, DS:ad67 in the original; the levels' put-by and the others use it):
 * a cursed item ("It's Cursed!") stays readied; else it is unreadied, and one with a power (+0x38 0x80) takes it off through
 * power_change. c is needed only for an item with a power (NULL otherwise). */
bool queen_item_put_by(cok_adventure *game, cok_character *c, uint8_t *item)
{
    if (item[ITEM_FLAG] != 0) {
        queen_bar_message(game, "It's Cursed!");
        return true;
    }
    item[ITEM_READIED] = 0;
    if ((item[0x38] & 0x80) != 0) return power_change(game, c, item, false);
    return true;
}

/* 8bcc:0a15-0a49: the member is the selected one (DS:ad67) while its item is put by, which a removal's handler may read (0xd6, the
 * Dragon Slayer's, 7e76:0e24), and the one before is put back. */
static bool put_by_game(void *context, cok_character *c, uint8_t *item)
{
    cok_adventure *game = context;
    uint8_t *before = game->vm.character;
    game->vm.character = c->record;
    bool ok = queen_item_put_by(game, c, item);
    game->vm.character = before;
    return ok;
}

bool queen_levels(cok_adventure *game, cok_character *character)
{
    char error[300] = "";
    const cok_rules *rules = cok_game_rules(game);
    if (cok_queen_levels_by(character, rules, &game->item_types, put_by_game, game, error, sizeof error)) return true;
    if (game->vm.status == COK_ECL_OK) cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", error);
    return false;
}

bool queen_new_order(cok_adventure *game, cok_character *character)
{
    char error[300] = "";
    const cok_rules *rules = cok_game_rules(game);
    if (cok_queen_new_order_by(character, rules, &game->item_types, put_by_game, game, error, sizeof error)) return true;
    if (game->vm.status == COK_ECL_OK) cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", error);
    return false;
}

/* 86b8:1965's readied branch (Rdy off, DESTROY ITEMS and ROB): the selected member is the holder (queen_item_put_by), and
 * none for a cursed item or one with no power is needed. False where the run stopped. */
bool queen_item_unready(cok_adventure *game, uint8_t *item)
{
    cok_character *c = NULL;
    if (item[ITEM_FLAG] == 0 && (item[0x38] & 0x80) != 0 && (c = selected(game)) == NULL) return false;
    return queen_item_put_by(game, c, item);
}

/* 86b8:1965: ready or unready item (View's Ready, and the computer's weapon choice, queen_ai.c). */
bool queen_item_ready(cok_adventure *game, cok_character *character, size_t index)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    uint8_t *item = character->items[index];
    const uint8_t *c = character->record;
    bool power = (item[0x38] & 0x80) != 0;
    if (item[ITEM_READIED] != 0) return queen_item_unready(game, item);
    const uint8_t *type = game->item_types.type[item[ITEM_TYPE]];
    unsigned code = 0, slot = type[0];
    if (cok_field_u8(L, c, COK_FIELD_HANDS) + type[1] > 2) code = 3;
    if (slot <= 8) {
        if (character->slots[slot] != 0) code = 2;
    } else if (slot == 9) {
        if (character->slots[10] != 0) code = 2;
    }
    if (item[ITEM_TYPE] == 0x27) {
        uint8_t order = cok_field_u8(L, c, COK_FIELD_MAGIC_ORDER), thief = c[0xab];
        bool usable = (order == 2 && (item[ITEM_UNKNOWN] & 0x10) != 0) ||
                      (order == 1 && (item[ITEM_UNKNOWN] & 0x20) != 0) || thief > 9;
        if (!usable) code = thief > 0 && thief < 10 ? 6 : 4;
    }
    if (item[ITEM_TYPE] == 0x43 && cok_field_s8(L, c, COK_FIELD_RACE) != 5) code = 5;
    if (item[ITEM_TYPE] == rules->characters.arrows && character->slots[11] != 0) {
        code = 2;
        slot = 11;
    }
    if ((item[ITEM_TYPE] == rules->characters.quarrels ||
         item[ITEM_TYPE] == rules->characters.quarrels_also) &&
        character->slots[12] != 0) {
        code = 2;
        slot = 12;
    }
    if ((type[0xd] & cok_field_u8(L, c, COK_FIELD_USABLE_CLASSES)) == 0 &&
        !(item[ITEM_TYPE] == 0x43 && cok_field_s8(L, c, COK_FIELD_RACE) == 5))
        code = 1;
    char text[96], name[48];
    switch (code) {
    case 0:
        item[ITEM_READIED] = 1;
        if (power) return power_change(game, character, item, true);
        break;
    case 1: queen_bar_message(game, "Wrong Class"); break;
    case 2:
        queen_item_name(&game->party, character->items[character->slots[slot] - 1], false, name,
                        sizeof name);
        snprintf(text, sizeof text, "already using %s", name);
        queen_bar_message(game, text);
        break;
    case 3:
        if (game->vm.mode == 5 && c[0x18c] != 0) break;
        queen_bar_message(game, "Your hands are full!");
        break;
    case 4: queen_bar_message(game, "Wrong Magical Order"); break;
    case 5: queen_bar_message(game, "Usable Only By Kender"); break;
    default: queen_bar_message(game, "Thief Level Too Low"); break;
    }
    return true;
}

/* 604b:0c5e-0cb3, the end of the import of a Death Knights character (0b82): each readied item of type 0x3a (the Cloak of
 * Displacement) with +0x34 0 is put by and readied again (86b8:1965 twice, c as the selected member): its effect is taken off
 * and added anew, last in the chain, its value 0xff. The original's record has no slots yet (0d65 clears them and 177e:0be2
 * sets them later), so the second call never finds another item in the way: the slots are put aside here, as the port's import
 * has run the stats. */
bool queen_import_ready_again(cok_adventure *game, cok_character *c)
{
    enum { CLOAK = 0x3a };
    uint8_t *before = game->vm.character;
    size_t slots[COK_ITEM_SLOTS];
    memcpy(slots, c->slots, sizeof slots);
    memset(c->slots, 0, sizeof c->slots);
    game->vm.character = c->record;
    bool ok = true;
    for (size_t i = 0; ok && i < c->item_count; ++i) {
        uint8_t *item = c->items[i];
        if (item[ITEM_TYPE] != CLOAK || item[ITEM_READIED] == 0 || item[ITEM_FLAG] != 0) continue;
        ok = queen_item_put_by(game, c, item) && queen_item_ready(game, c, i);
    }
    game->vm.character = before;
    memcpy(c->slots, slots, sizeof slots);
    return ok;
}

/* 86b8:1d13: the count of item halved, the half a new item after it ("Can't
 * halve that" for one). */
static bool halve_item(cok_adventure *game, cok_character *character, size_t index)
{
    uint8_t *item = character->items[index];
    uint8_t half = (uint8_t)(item[ITEM_COUNT] / 2);
    if (half == 0) {
        queen_bar_message(game, "Can't halve that");
        return true;
    }
    if (item[ITEM_TYPE] == SCROLL)
        return cok_adventure_not_yet(game, "a bundle of scrolls halved", "dqk 86b8:1d13");
    uint8_t copy[COK_ITEM_SIZE];
    memcpy(copy, item, sizeof copy);
    copy[ITEM_COUNT] = half;
    copy[ITEM_READIED] = 0;
    item[ITEM_COUNT] = (uint8_t)(item[ITEM_COUNT] - half);
    if (!cok_character_insert_item(character, index + 1, copy)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory");
        return false;
    }
    return true;
}

/* 86b8:1fda: the other items of the same kind (the words, bits, type,
 * bonuses, flag, weight and a special below 2) joined to item, up to 255. */
static void join_items(cok_character *character, size_t chosen)
{
    uint8_t running = character->items[chosen][ITEM_COUNT];
    for (size_t j = 0; j < character->item_count;) {
        if (j == chosen) {
            ++j;
            continue;
        }
        const uint8_t *a = character->items[j], *b = character->items[chosen];
        bool same = a[ITEM_COUNT] > 0 && a[0x29] == b[0x29] && a[0x2a] == b[0x2a] &&
                    a[0x2b] == b[0x2b] && a[ITEM_UNKNOWN] == b[ITEM_UNKNOWN] &&
                    a[ITEM_TYPE] == b[ITEM_TYPE] && a[ITEM_BONUS] == b[ITEM_BONUS] &&
                    a[0x31] == b[0x31] && a[ITEM_FLAG] == b[ITEM_FLAG] &&
                    a[ITEM_WEIGHT] == b[ITEM_WEIGHT] && a[ITEM_WEIGHT + 1] == b[ITEM_WEIGHT + 1] &&
                    a[ITEM_SPECIAL] < 2;
        if (!same) {
            ++j;
            continue;
        }
        if (a[ITEM_COUNT] + running <= 0xff) {
            running = (uint8_t)(running + a[ITEM_COUNT]);
            cok_character_remove_item(character, j);
            if (j < chosen) --chosen;
        } else {
            character->items[chosen][ITEM_COUNT] = 0xff;
            character->items[j][ITEM_COUNT] = (uint8_t)(a[ITEM_COUNT] - (0xff - running));
            running = character->items[j][ITEM_COUNT];
            chosen = j;
            ++j;
        }
    }
    character->items[chosen][ITEM_COUNT] = running;
}

/* 86b8:1c58: item given to a member: "Trade with whom?", not "Overloaded". */
static bool trade_item(cok_adventure *game, cok_character *character, size_t index,
                       cok_character **last)
{
    if (!queen_screen_as_it_was(game)) return false; /* 86b8:1c68: 177e:1ad1 */
    bool failed = false;
    cok_character *to = queen_which_member(game, "Trade with whom?", *last, &failed);
    if (failed) return false;
    if (to == NULL) return true;
    *last = to;
    bool bad;
    if (overloads(game, to, character->items[index], false, &bad)) {
        queen_bar_message(game, "Overloaded");
        return true;
    }
    if (bad) return false;
    uint8_t item[COK_ITEM_SIZE];
    memcpy(item, character->items[index], sizeof item);
    if (item[ITEM_TYPE] == SCROLL)
        return cok_adventure_not_yet(game, "a bundle of scrolls traded", "dqk 86b8:1c58");
    if (!cok_character_insert_item(to, to->item_count, item)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory");
        return false;
    }
    cok_character_remove_item(character, index);
    return stats(game, to);
}

/* 86b8:1f75: the bundles the party carries, the sum of each type-0x49 item's count over the
 * party's items (a word). */
static uint16_t bundles(const cok_party *party)
{
    uint16_t sum = 0;
    for (size_t i = 0; i < party->count; ++i) {
        const cok_character *c = party->members[i];
        for (size_t k = 0; k < c->item_count; ++k)
            if (c->items[k][ITEM_TYPE] == SCROLL) sum = (uint16_t)(sum + c->items[k][ITEM_COUNT]);
    }
    return sum;
}

/* 771f:0295: a pool item (item) to the selected member (game->vm.character): a bundle (0x49)
 * with the party's bundles and its count above 0 is "Too many Bundles!"; else overloads (stack,
 * 86b8:2fbf) is "OverLoaded"; both set *failed (the message on the bar, the item left in the
 * pool). Else a copy goes last in the member's items, joined with the others of its kind when
 * it has a count (86b8:1fda), and the member's stats are recomputed (177e:0be2). A member with
 * no items takes a counted item as any other: the original's join (1fda) is given an unset node
 * there (771f:03b4), which never matches anything (measured: the item keeps its count), so the
 * join is skipped and the item is simply added. False where the run stopped. */
bool queen_take_item(cok_adventure *game, const uint8_t *item, bool *failed)
{
    *failed = false;
    cok_party *party = &game->party;
    size_t index = cok_party_index(party, game->vm.character);
    if (index >= party->count) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no member selected");
        return false;
    }
    cok_character *who = party->members[index];
    if (item[ITEM_TYPE] == SCROLL &&
        (int16_t)(uint16_t)(bundles(party) + item[ITEM_COUNT]) > 0) {
        queen_bar_message(game, "Too many Bundles!");
        *failed = true;
        return true;
    }
    bool bad;
    if (overloads(game, who, item, true, &bad)) {
        queen_bar_message(game, "OverLoaded");
        *failed = true;
        return true;
    }
    if (bad) return false;
    uint8_t copy[COK_ITEM_SIZE];
    memcpy(copy, item, sizeof copy);
    size_t before = who->item_count;
    if (!cok_character_insert_item(who, before, copy)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory");
        return false;
    }
    /* A member with no items (771f:03b4) has nothing to join: 1fda would join to an unset node. */
    if (item[ITEM_COUNT] > 0 && before > 0) join_items(who, before);
    return stats(game, who);
}

bool queen_readied_8c(const cok_character *character)
{
    for (size_t i = 0; i < character->item_count; ++i) {
        const uint8_t *item = character->items[i];
        if (item[0x37] == 0x8c && item[ITEM_READIED] != 0) return true;
    }
    return false;
}

/* part 50a: an item's spell as the handler's id (86b8:2175's map at 23a3): 0x39 is 0x7f (Speed), 0x3b 0x80, 0x3c 0x81, 0x3d
 * 0x82, 0x3e 0x83, 0x3f 0x84, 0x40 0x85, 0x41 0x86, 0x5f 0x87, 0x61 0x88, 0x63 0x89; any other stays. A scroll's spell is not
 * mapped. */
static uint8_t use_mapped(uint8_t spell)
{
    switch (spell) {
    case 0x39: return 0x7f;
    case 0x3b: return 0x80;
    case 0x3c: return 0x81;
    case 0x3d: return 0x82;
    case 0x3e: return 0x83;
    case 0x3f: return 0x84;
    case 0x40: return 0x85;
    case 0x41: return 0x86;
    case 0x5f: return 0x87;
    case 0x61: return 0x88;
    case 0x63: return 0x89;
    default: return spell;
    }
}

/* part 50a: the text of an item's use is cleared: the battle's (cok_arena_clear_text) in mode 5, the camp's otherwise
 * (177e:1665 outside a battle). */
static void use_clear_text(cok_adventure *game)
{
    if (game->vm.mode == 5) cok_arena_clear_text(game);
    else queen_camp_clear_text(game);
}

/* part 50a, 86b8:2175: the use of the item (index in the items of c, the member shown) with its spell: a scroll's list
 * (queen_scroll_pick, a scroll's spell not mapped, "oops!" for a member with no mage or cleric level, a thief above 9
 * reads on d100 of 75 or less), or a charged item's spell (+0x37 mapped by use_mapped; "Nothing Happens" for 0x40 with
 * variable 0x3c set, which keeps rolls.item 1). Where a spell is used: the item's name (the battle's "Item:" box, the
 * camp's text), its pause and the text cleared; then queen_cast, and the turn ended in a battle (word 0x0f). used is
 * set where the turn is ended or a cast was done (queen_cast's done); the item's use is then taken off: a scroll's
 * spell by queen_scroll_use_up, a charged item's count (+0x35) first, else its charges (+0x36, 0 for ever). False where
 * the run stopped (or the keys ran out: the item is not used up then). */
static bool use_item(cok_adventure *game, cok_character *c, size_t index, bool *used)
{
    uint8_t *item = c->items[index];
    const cok_rules *rules = cok_game_rules(game);
    cok_ecl *vm = &game->vm;
    *used = false;
    int spell = 0;
    game->effects.rolls.item = 0;
    bool scroll = is_scroll(rules, item);
    if (scroll) {
        spell = queen_scroll_pick(game, c, item);
        if (spell < 0) return false;
    } else {
        game->effects.rolls.item = 1;
        spell = item[0x37];
        if (spell == 0x40 && cok_ecl_load_var(vm, 0x3c) != 0) {
            queen_message(game, "Nothing Happens", 0, 0x0b, 8);
            spell = 0; /* rolls.item stays 1: a slip, kept */
        }
    }
    if (spell == 0) return true;
    if (vm->mode == 5 && c->record[0x18c] == 0 && !cok_arena_redraw(game)) return false;
    if (game->effects.rolls.item != 0) {
        if (!cok_arena_say(game, c, "uses an item", 10, false)) return false;
        char name[96];
        queen_item_name(&game->party, item, false, name, sizeof name);
        if (vm->mode == 5) {
            if (!cok_arena_text(game, 0, 0x17, "Item:", 7, 0)) return false;
            if (!cok_arena_text(game, 5, 0x17, name, 7, 0)) return false;
        } else {
            queen_camp_text(game, 1, 0x16, name, 7);
        }
        cok_arena_pause(game);
        use_clear_text(game);
    }
    game->effects.rolls.item = 1;
    bool cast = true;
    if (scroll) {
        use_clear_text(game);
        if (c->record[0xaa] == 0 && c->record[0xa5] == 0 &&
            !(c->record[0xab] > 9 && cok_dice(&vm->seed, 1, 100) <= 0x4b)) {
            if (!cok_arena_say(game, c, "oops!", (uint8_t)(vm->cursor.y + 1), true)) return false;
            cast = false;
        }
    } else {
        spell = use_mapped((uint8_t)spell);
    }
    if (cast) {
        /* The cast may add items (Spiritual Hammer) or take them away (Dispel Magic ending it): the original holds the item
         * by its pointer, the port by c->held (item is not valid after it). */
        c->held = index + 1;
        bool ok = queen_cast(game, (uint8_t)spell, c->record[0x18c] != 0, false, used);
        index = c->held - 1; /* past the list where the item is gone */
        c->held = 0;
        if (!ok || vm->abort) return false; /* abort: the keys ran out, the item is not used up */
    }
    game->effects.rolls.item = 0;
    if (vm->mode == 5 && queen_spell_word(game, (uint8_t)spell, 0x0f) != 0) {
        cok_combat_end_turn(c);
        *used = true;
    }
    if (!*used) return true;
    if (index >= c->item_count) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the item used is gone after its spell (dqk 86b8:2492)");
        return false;
    }
    uint8_t *now = c->items[index];
    if (scroll) {
        bool removed = false;
        return queen_scroll_use_up(game, c, index, (unsigned)spell, &removed);
    }
    if (now[ITEM_SPECIAL] > 0) { /* 0: used for ever */
        if (now[ITEM_COUNT] > 1) {
            now[ITEM_COUNT] = (uint8_t)(now[ITEM_COUNT] - 1);
        } else {
            now[ITEM_SPECIAL] = (uint8_t)(now[ITEM_SPECIAL] - 1);
            if (now[ITEM_SPECIAL] == 0) cok_character_remove_item(c, index);
        }
    }
    return true;
}

/* 86b8:1315, Items' Deposit in the vault (mode 10, part 43a; may_lose has passed it). One item goes
 * to the pool's end: the count (queen_vault_count) at 50 or more refuses it: "Vault is full!" (a
 * bundle: "Scroll Bundle won't fit into Vault!"), which stays on row 21 (*full, with the count it was
 * refused at). Else "Your <item>will be left in the vault" on row 21 in colour 0x0b, the count up one,
 * the wait of 100 ms times var 0x12, a copy of the item at the pool's end, then the item leaves the
 * member (its bytes all, a scroll's marks too: the copy first) and the row is cleared. A bundle is
 * one item here (the port holds no bundle in a vault: si is 1). False where the run stopped. */
static bool vault_deposit(cok_adventure *game, cok_character *character, size_t index, bool *full,
                          size_t *full_count)
{
    const int si = 1;
    int *count = queen_vault_count(game);
    uint8_t *held = character->items[index];
    char name[48], text[160];
    if (*count + si > 50) {
        snprintf(text, sizeof text, "%s", held[ITEM_TYPE] == SCROLL
                                              ? "Scroll Bundle won't fit into Vault!"
                                              : "Vault is full!");
        if (!queen_print_window(game, text, 1, 0x15, 0x26, 0x16, 0x0b, true)) return false;
        *full = true;
        *full_count = character->item_count;
        return true;
    }
    queen_item_name(&game->party, held, false, name, sizeof name);
    snprintf(text, sizeof text, "Your %swill be left in the vault", name);
    if (!queen_print_window(game, text, 1, 0x15, 0x26, 0x16, 0x0b, true)) return false;
    *count += si;
    cok_dark_queen_wait(game, 100u * cok_ecl_load_var(&game->vm, 0x12));
    uint8_t copy[COK_ITEM_SIZE];
    memcpy(copy, held, COK_ITEM_SIZE);
    if (!cok_adventure_pool_insert(game, game->pool.item_count, copy)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory");
        return false;
    }
    cok_character_remove_item(character, index);
    queen_clear_cells(game, 1, 0x15, 0x26, 0x16);
    return true;
}

bool queen_view_items(cok_adventure *game, cok_character *character, bool *done)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_ecl *vm = &game->vm;
    size_t at = 0;
    bool heading = true;
    bool ended = false; /* part 50a: Use's item ended the turn in a battle (86b8:16db) */
    /* Part 43a: "Vault is full!" is on row 21 after a refused Deposit (86b8:1315), with the item
     * count it was refused at; the text stays until the list is drawn whole again (a heading, a
     * may_lose, a change of the count). */
    bool full = false;
    size_t full_count = 0;
    int choice = 0xff;
    do {
        uint8_t *c = character->record;
        if (character->item_count == 0) break;
        if (full && character->item_count != full_count) full = false;
        /* The menu: Rdy always; Use where the character can act and it
         * is not combat's or the party's turn; Trade where it is not an
         * NPC that can act and is not the party's; Drop (Deposit in the
         * vault); Halve below 16 items; Join; Sell and Id in a shop. */
        int list[10], n = 0;
        bool active = c[0x18b] != 0;
        bool npc = c[0x9b] >= 0x80;
        bool status_one = cok_field_s8(L, c, COK_FIELD_STATUS) == 1;
        list[n++] = B_READY;
        if (active && cok_ecl_load_var(vm, 2) == 0 &&
            (vm->mode == 2 || vm->mode == 3 || vm->mode == 4 ||
             (vm->mode == 5 && cok_character_combat(character)->may_use != 0)))
            list[n++] = B_USE;
        if ((!npc || !active || status_one) && vm->mode != 5) list[n++] = B_TRADE;
        list[n++] = vm->mode == 10 ? B_DEPOSIT : B_DROP;
        if (cok_field_u8(L, c, COK_FIELD_ITEM_COUNT) < 0x10) list[n++] = B_HALVE;
        list[n++] = B_JOIN;
        bool shop = vm->mode == 1 && cok_ecl_load_var(vm, 0x14) != 1;
        if ((!npc || !active || status_one) && shop) list[n++] = B_SELL;
        if (shop) list[n++] = B_ID;
        list[n++] = B_EXIT;
        const char *bar[10];
        char line[96] = "";
        for (int k = 0; k < n; ++k) {
            bar[k] = button_names[list[k]];
            size_t m = strlen(line);
            snprintf(line + m, sizeof line - m, "%s%s", m > 0 ? " " : "", bar[k]);
        }
        size_t rows = character->item_count;
        char **names = calloc(rows, sizeof *names);
        const char **shown = calloc(rows, sizeof *shown);
        if (names == NULL || shown == NULL) {
            free(names);
            free(shown);
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory");
            return false;
        }
        for (size_t i = 0; i < rows; ++i) {
            names[i] = malloc(96);
            if (names[i] == NULL) {
                cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory");
                return false;
            }
            queen_item_name(&game->party, character->items[i], true, names[i], 96);
            shown[i] = names[i];
        }
        if (heading) {
            full = false;
            queen_title_window(game);
            queen_name_line(game, character, 1, 1, true);
            char name[17];
            cok_field_name(L, c, name);
            queen_say(game, (int)strlen(name) + 4, 1, "Items", 7);
            queen_say(game, 1, 3, "Ready Item", 0x0b);
            heading = false;
        }
        for (size_t i = 0; i < rows; ++i) cok_adventure_log(game, "item", names[i]);
        cok_adventure_log(game, "menu", line);
        queen_list_keep(game, full);
        int picked = queen_list_menu(game, "", bar, (size_t)n, shown, rows, &at, 1, 5, 0x16, 0x26);
        queen_list_keep(game, false);
        for (size_t i = 0; i < rows; ++i) free(names[i]);
        free(names);
        free(shown);
        if (picked < 0) return false;
        choice = picked == 0x1b ? B_EXIT : list[picked];
        size_t index = at < character->item_count ? at : 0;
        bool ok = true;
        switch (choice) {
        case B_READY: ok = queen_item_ready(game, character, index); break;
        case B_USE: {
            uint8_t *item = character->items[index];
            if (item[ITEM_READIED] == 0) {
                queen_bar_message(game, "Must be readied");
                break;
            }
            /* 86b8:12a5-12b9: not a scroll and with no spell (+0x37 0) or a power worn (+0x38 0x80 and up): nothing at all,
             * no draw and the heading kept. */
            if (!is_scroll(rules, item) && (item[0x37] == 0 || item[0x38] >= 0x80)) break;
            bool used = false;
            ok = use_item(game, character, index, &used);
            if (vm->mode != 5) used = false;
            if (!used) heading = true;
            ended = used;
            break;
        }
        case B_TRADE:
            full = false;
            if (may_lose(game, character, character->items[index]) > 0)
                ok = trade_item(game, character, index, &last_target);
            else if (game->vm.status != COK_ECL_OK)
                ok = false;
            heading = true;
            break;
        case B_DEPOSIT: {
            full = false;
            int may = may_lose(game, character, character->items[index]);
            if (may < 0) {
                ok = false;
                break;
            }
            if (may == 0) break;
            ok = vault_deposit(game, character, index, &full, &full_count);
            break;
        }
        case B_DROP: {
            full = false;
            int may = may_lose(game, character, character->items[index]);
            if (may < 0) {
                ok = false;
                break;
            }
            if (may == 0) break;
            char name[48], text[160];
            queen_item_name(&game->party, character->items[index], false, name, sizeof name);
            snprintf(text, sizeof text, "Your %swill be gone forever", name);
            if (!queen_print_window(game, text, 1, 0x15, 0x26, 0x16, 0x0b, true)) {
                ok = false;
                break;
            }
            int yes = queen_ask(game, "Lose it? ", false);
            if (yes < 0) {
                ok = false;
                break;
            }
            if (yes) cok_character_remove_item(character, index);
            queen_clear_cells(game, 1, 0x15, 0x26, 0x16);
            break;
        }
        case B_HALVE: ok = halve_item(game, character, index); break;
        case B_JOIN: join_items(character, index); break;
        case B_SELL: {
            /* 771f:0be4 after may_lose (as Drop's): a readied item or a marked scroll kept is not sold. */
            full = false;
            int may = may_lose(game, character, character->items[index]);
            if (may < 0) {
                ok = false;
                break;
            }
            /* The heading is not drawn again: that is [bp-0x17] (113b), which only Use and Trade set
             * (130e). A changed item count (16a5) and Id's out flag set [bp-0x16], the list's rows
             * drawn again, which the port always does. */
            if (may > 0) ok = queen_sell(game, character, index);
            break;
        }
        /* 771f:0e61 has no may_lose: a readied item is identified too. */
        case B_ID: ok = queen_identify(game, character, index); break;
        default: break;
        }
        if (!ok || !stats(game, character)) return false;
        /* 86b8:16bc: in a battle a readied item of 0x8c ends the menu after any choice, Exit too,
         * with done set (86b8:16d1): the turn is over, the sheet is not drawn again. */
        if (done != NULL && vm->mode == 5 && queen_readied_8c(character)) {
            *done = true;
            break;
        }
        /* 86b8:16db: an item used in a battle ends the menu (the turn is over). */
        if (ended) {
            if (done != NULL) *done = true;
            break;
        }
    } while (choice != B_EXIT && !queen_view_ended(game));
    return true;
}

/* The coins: steel, gems and jewelry, a word each at +0x4c (the sheet's
 * names). */
static const char *const coin_names[3] = {"Steel", "Gems", "Jewelry"};

static unsigned coin_of(const cok_character *character, unsigned k)
{
    return (unsigned)(character->record[0x4c + 2 * k] | character->record[0x4d + 2 * k] << 8);
}

static void set_coin(cok_character *character, unsigned k, unsigned value)
{
    character->record[0x4c + 2 * k] = (uint8_t)value;
    character->record[0x4d + 2 * k] = (uint8_t)(value >> 8);
}

/* 86b8:2586: a number typed on the bar after its prompt (1a62:0046 at
 * row 24: the prompt white on the window's grey from cell 1, the digits
 * after it in light cyan, boxed): digits add one, but past max the number
 * is max's own; Backspace takes one off (a blank over its cell);
 * Return gives the number, Escape (or '`') 0: it is no bar's and leaves DS:c2f5 as it was (0 from the
 * coins' Select), so an Escape here asks for the coin again and never ends the temple's View. -1 where
 * the keys ran out. */
long queen_amount_input(cok_adventure *game, const char *prompt, long max)
{
    char text[32], max_text[16], buf[16] = "";
    snprintf(max_text, sizeof max_text, "%ld", max);
    int start = (int)strlen(prompt), cursor = start;
    queen_bottom_bar(game);
    queen_prompt_box(game, 0, prompt, 0x0f, 8);
    for (;;) {
        queen_input in;
        int key = queen_read_input(game, &in);
        if (key < 0) return -1;
        if (queen_sound_toggle(game, &in) || in.click) continue;
        if (in.key >= '0' && in.key <= '9') {
            size_t n = strlen(buf);
            if (n + 1 < sizeof buf) {
                buf[n] = (char)in.key;
                buf[n + 1] = '\0';
            }
            if (atol(buf) > max) {
                snprintf(buf, sizeof buf, "%s", max_text);
                cursor = (int)strlen(buf) + start;
            } else {
                ++cursor;
            }
            queen_prompt_box(game, start, buf, 0x0b, 8);
        } else if (in.key == 8) {
            size_t n = strlen(buf);
            if (n > 0) {
                buf[n - 1] = '\0';
                --cursor;
                queen_prompt_box(game, cursor, " ", 0, 8);
            }
        } else if (in.key == 0x0d || in.key == 0x1b || in.key == 0x60) {
            queen_bottom_bar(game);
            snprintf(text, sizeof text, "%s", buf);
            return in.key == 0x0d ? atol(text) : 0;
        }
    }
}

/* The coins in a list (86b8:2c32's, 286a's: each kept one a row of 18
 * cells, its name, blanks and its count, a signed word as the sheet's: 2093:01c3) under "select type of coin " and
 * Select and Exit, over cells x1 to 38 by rows y1 to y2; *coin the one
 * picked. 1 where one was picked, 0 for Exit or Escape, -1 where the
 * keys ran out. */
static int coin_menu(cok_adventure *game, const cok_character *character, int x1, int y1, int y2,
                     unsigned *coin)
{
    static const char *const bar[] = {"Select", "Exit"};
    char rows[3][24];
    const char *shown[3];
    unsigned which[3], n = 0;
    for (unsigned k = 0; k < 3; ++k) {
        unsigned count = coin_of(character, k);
        if (count == 0) continue;
        char number[16];
        snprintf(number, sizeof number, "%d", (int)(int16_t)count);
        int blanks = 18 - (int)strlen(coin_names[k]) - (int)strlen(number);
        snprintf(rows[n], sizeof rows[n], "%s%*s%s", coin_names[k], blanks > 0 ? blanks : 0, "",
                 number);
        which[n] = k;
        shown[n] = rows[n];
        ++n;
    }
    if (n == 0) return 0; /* 1bdb:1f2d: no list gives Escape at once (the vault's Money after a click on the party's list) */
    size_t at = 0;
    cok_adventure_log(game, "menu", "Select Exit");
    int picked = queen_list_menu(game, "select type of coin ", bar, 2, shown, n, &at, x1, y1,
                                 y2, 0x26);
    if (picked < 0) return -1;
    if (picked == 1 || picked == 0x1b) return 0;
    *coin = which[at < n ? at : 0];
    return 1;
}

/* 86b8:2c32 with 2bc6, the coins' list of Drop, Deposit and the vault's Money (part 43a):
 * coins given up until none are left or Exit. sheet: View's (the sheet's coins drawn first, the
 * list in 0x14, 9 to 0x0f); else the vault's Money (the list in 1, 0x11 to 0x16, nothing drawn
 * first). The prompt: in the vault (mode 10) "How much Steel will you deposit? ", "How many Gems
 * will you deposit? " and "How much Jewelry do you deposit? " (measured); else "How much <coin>
 * will you drop? ". The amount (queen_amount_input, up to the coin) is taken off the coin and the
 * weight (2bc6); in modes 1, 6 and 10 it goes to the pool's coin (32 bits, it wraps: a coin dropped
 * in a shop or the treasure is kept, measured), in the camp it is gone. False where the run
 * stopped. */
static bool vault_coins(cok_adventure *game, cok_character *character, bool sheet)
{
    const bool vault = game->vm.mode == 10;
    static const char *const deposit[3] = {"How much Steel will you deposit? ",
                                           "How many Gems will you deposit? ",
                                           "How much Jewelry do you deposit? "};
    if (sheet) queen_sheet_coins(game, character);
    for (;;) {
        unsigned coin;
        int picked = sheet ? coin_menu(game, character, 0x14, 9, 0x0f, &coin)
                           : coin_menu(game, character, 1, 0x11, 0x16, &coin);
        if (picked < 0) return false;
        if (picked == 0) return true;
        char prompt[64];
        if (vault)
            snprintf(prompt, sizeof prompt, "%s", deposit[coin]);
        else
            snprintf(prompt, sizeof prompt, "How much %s will you drop? ", coin_names[coin]);
        long amount = queen_amount_input(game, prompt, (long)coin_of(character, coin));
        if (amount < 0) return false;
        /* 86b8:2bc6: the coin and the weight (+0x56) less it. */
        set_coin(character, coin, coin_of(character, coin) - (unsigned)amount);
        uint16_t weight = (uint16_t)(character->record[0x56] | character->record[0x57] << 8);
        weight = (uint16_t)(weight - (uint16_t)amount);
        character->record[0x56] = (uint8_t)weight;
        character->record[0x57] = (uint8_t)(weight >> 8);
        int mode = game->vm.mode;
        if (vault || mode == 1 || mode == 6) game->pool.coins[4 + coin] += (uint32_t)amount;
        if (coin_of(character, 0) + coin_of(character, 1) + coin_of(character, 2) == 0)
            return true;
    }
}

/* A little-endian word of a record. */
static unsigned lay_word(const uint8_t *c, size_t at)
{
    return (unsigned)(c[at] | c[at + 1] << 8);
}

/* Whether a record's former paladin may lay hands and cure (177e:21bd with 21eb): human (the race
 * word +0x58 is 6), the first of its class levels (+0xa5-+0xaa) that is not 0, else +0xab, above
 * +0x92 (unsigned bytes). View's Lay and Cure take a former paladin (86b8:314e, 31af) with +0xaf above 0. */
bool queen_former_paladin(const uint8_t *c)
{
    if (lay_word(c, 0x58) != 6) return false;
    size_t k = 0;
    while (k < 6 && c[0xa5 + k] == 0) ++k;
    uint8_t level = c[0xa5 + k];
    return level > c[0x92];
}

/* cok_effects_remove with no node (148f:017d), a failed removal ending the run: queen_temple.c's. */
static bool lay_remove(cok_adventure *game, cok_character *c, uint8_t id)
{
    return cok_effects_remove(&game->effects, c, NULL, id) || cok_adventure_effect_failed(game);
}

/* View's Lay (86b8:3200, menu item 5): the screen as it was, then "Heal whom? " (its own blank, 909d, and
 * the picker's, 8d8a: two before Select) with the party's first member first. cok_effects_heal by twice the paladin's +0xa8: "<name> is unaffected" where the member
 * is not healed and holds no 0xb9; else 0xb9 goes and "<name> feels better". Effect 0x8c (1440
 * minutes) goes on the paladin always. Then the sheet again. Escape or Exit at the picker gives the sheet
 * alone. False where the run stopped. */
bool queen_view_lay(cok_adventure *game, cok_character *character)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (!queen_screen_as_it_was(game)) return false;
    cok_party *party = &game->party;
    cok_character *to = party->count > 0 ? party->members[0] : NULL;
    bool failed = false;
    to = queen_which_member(game, "Heal whom? ", to, &failed);
    if (failed) return false;
    if (to == NULL) return queen_sheet(game, character);
    bool healed = false;
    bool ok = cok_effects_heal(&game->effects, to, (uint8_t)(2 * character->record[0xa8]), false,
                               &healed) ||
              cok_adventure_effect_failed(game);
    if (!ok) return false;
    char name[17], text[48];
    cok_field_name(L, to->record, name);
    bool held = cok_character_find_effect(to, 0xb9) != NULL;
    if (!healed && !held) {
        snprintf(text, sizeof text, "%s is unaffected", name);
        queen_bar_message(game, text);
    } else {
        if (held && !lay_remove(game, to, 0xb9)) return false;
        snprintf(text, sizeof text, "%s feels better", name);
        queen_bar_message(game, text);
    }
    if (!queen_add_raw(game, character, 0x8c, 0x5a0, 0, false)) return false;
    return queen_sheet(game, character);
}

/* View's Cure (86b8:3319, menu item 6): the screen as it was, then "Cure whom?" from the party's first
 * member. "<name> is not diseased" of the one picked, and "cure anyway: " Yes or No. Yes: the paladin's
 * +0x88 goes down by one, and effect 0x6e (10080 minutes, on remove) goes on him unless he holds
 * it; "<paladin> cures the healthy" on the bar. The local that says diseased is never set (3351), so "is cured"
 * is out of reach. Escape or Exit at the picker, or No, gives the sheet. False where the run stopped. */
bool queen_view_cure(cok_adventure *game, cok_character *character)
{
    if (!queen_screen_as_it_was(game)) return false;
    cok_party *party = &game->party;
    cok_character *to = party->count > 0 ? party->members[0] : NULL;
    bool failed = false;
    to = queen_which_member(game, "Cure whom? ", to, &failed);
    if (failed) return false;
    if (to == NULL) return queen_sheet(game, character);
    cok_dark_queen_camp_say(game, to->record, "is not diseased", false);
    int answer = queen_camp_yes_no(game, "cure anyway: ", false);
    if (answer < 0) return false;
    queen_camp_clear(game, 1, 0x12, 0x26, 0x16);
    if (answer == 0) return queen_sheet(game, character);
    /* 3399-339e: the curing flag (DS:b184) set and cleared with nothing between, so nothing is cured. The
     * member's own flag, a local, is 0 from 3351 and never set: "is cured" (33ee) is never said. */
    game->effects.rolls.curing = true;
    game->effects.rolls.curing = false;
    uint8_t *c = character->record;
    if (c[0x88] > 0) --c[0x88];
    if (cok_character_find_effect(character, 0x6e) == NULL &&
        !queen_add_raw(game, character, 0x6e, 0x2760, 0, true))
        return false;
    const cok_character_layout *L = cok_game_rules(game)->character;
    char name[17], text[48];
    cok_field_name(L, character->record, name);
    snprintf(text, sizeof text, "%s cures the healthy", name);
    queen_bar_message(game, text);
    return queen_sheet(game, character);
}

/* View's Drop (86b8:2c32 in the camp, a shop, the treasure: part 43a's shape). Its Deposit in the vault
 * is the same (dark_queen.c's view_character). */
bool queen_view_drop(cok_adventure *game, cok_character *character)
{
    return vault_coins(game, character, true);
}

/* The vault's Money (part 43a): the member's coins, put in the pool. */
bool queen_vault_money(cok_adventure *game, cok_character *character)
{
    return vault_coins(game, character, false);
}

/* 86b8:286a: coins given to a member: "trade to?", then the coins one
 * type at a time ("How much Steel will you trade? "), "Overloaded"
 * (86b8:27ac) where the weight past the strength's allowance and 1,500
 * would be more. Exit from the coins asks whom again only once an amount was asked and coins are left:
 * that byte (bp-3) is set nowhere before, and holds what 86b8:0cb8 pushed, DS's high byte, not 0:
 * an Exit at once ends Trade. */
bool queen_view_trade(cok_adventure *game, cok_character *character)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    bool again = false; /* [bp-3] at 0 (2b8a) */
    for (;;) {
        if (!queen_screen_as_it_was(game)) return false; /* 86b8:287b: 177e:1ad1 */
        bool failed = false;
        cok_character *to = queen_which_member(game, "trade to?", last_target, &failed);
        if (failed) return false;
        if (to == NULL) return true;
        if (!queen_sheet(game, character)) return false;
        last_target = to;
        for (;;) {
            unsigned coin;
            int picked = coin_menu(game, character, 0x14, 9, 0x0f, &coin);
            if (picked < 0) return false;
            if (picked == 0) {
                if (!again) return true;
                break;
            }
            char prompt[64];
            snprintf(prompt, sizeof prompt, "How much %s will you trade? ", coin_names[coin]);
            long amount = queen_amount_input(game, prompt, (long)coin_of(character, coin));
            if (amount < 0) return false;
            char error[300];
            int16_t allowance;
            if (!cok_character_allowance(to->record, rules, &allowance, error, sizeof error)) {
                cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", error);
                return false;
            }
            uint32_t weight = cok_field_u16(L, to->record, COK_FIELD_WEIGHT);
            if (weight + (uint32_t)amount > (uint16_t)((uint16_t)allowance + 0x5dc)) {
                queen_bar_message(game, "Overloaded"); /* 2857, then the pause and the flush (285e, 2863) */
                cok_dark_queen_wait(game, 100u * cok_ecl_load_var(&game->vm, 0x12));
                cok_adventure_flush(game);
            } else {
                set_coin(character, coin, coin_of(character, coin) - (unsigned)amount);
                set_coin(to, coin, coin_of(to, coin) + (unsigned)amount);
                uint16_t mine = cok_field_u16(L, character->record, COK_FIELD_WEIGHT);
                cok_field_set16(L, character->record, COK_FIELD_WEIGHT,
                                (uint16_t)(mine - (uint16_t)amount));
                cok_field_set16(L, to->record, COK_FIELD_WEIGHT,
                                (uint16_t)(cok_field_u16(L, to->record, COK_FIELD_WEIGHT) +
                                           (uint16_t)amount));
            }
            if (coin_of(character, 0) + coin_of(character, 1) + coin_of(character, 2) == 0)
                return true;
            again = true;
        }
    }
}
