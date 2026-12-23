/* Dark Queen's camp rest (part 45a; see queen_camp.h). Read from the disassembly: 7070:0aac and 0001,
 * 1396:0d7d, 06dc, 05aa, 05e7, 041c, 04de, 07f6 and 7fd8:45d7's camp branch. The statics the rest needs
 * are dark_queen.c's, reached through the wrappers in queen_camp.h and dark_queen.h. */

#include "queen_camp.h"

#include <stdio.h>
#include <string.h>

#include "data.h"
#include "dark_queen.h"
#include "ecl.h"
#include "effect.h"
#include "field.h"
#include "party.h"
#include "queen.h"
#include "queen_view.h"
#include "rules.h"
#include "rules_dark_queen_magic.h"

/* DS:27e9: the spell table, 0x16 bytes a spell by id; a spell's level is the byte at +2
 * (queen_spells.c's spell_level). */
enum { REST_SPELL_TABLE = 0x27e9, REST_SPELL_RECORD = 0x16 };

/* The rest's units: minutes, tens of minutes, hours, days, months, years (DS:634b). */
static const uint16_t rest_limit[7] = {10, 10, 6, 24, 30, 12, 100};

/* The rest menu's items by index (1396:06dc: Rest is 0, the units 1 to 3, Add 4, Subtract 5,
 * Exit 6). */
enum {
    REST_ITEM_REST, REST_ITEM_DAYS, REST_ITEM_HOURS, REST_ITEM_MINS, REST_ITEM_ADD,
    REST_ITEM_SUBTRACT, REST_ITEM_EXIT, REST_ITEMS
};
static const char *const rest_words[REST_ITEMS] = {"Rest", "Days", "Hours", "Mins", "Add",
                                                   "Subtract", "Exit"};

/* The item kinds that hold spells (7fd8:43f7): a scroll (0x27), a spell item (0x28) and a bundle
 * (0x49), whose contents the port does not hold. */
enum { REST_KIND_SCROLL = 0x27, REST_KIND_SPELL = 0x28, REST_KIND_BUNDLE = 0x49 };

/* The memorised spells: 0x89 bytes at +0xce (the layout holds 0x4a of them; the rest is the
 * original's). The marks are bit 7. */
enum { REST_MEMORIZED = 0xce, REST_MEMORIZED_COUNT = 0x89, REST_STUDY_HOURS = 0x86,
       REST_ITEM_SPELLS = 0x36, REST_ITEM_SPELL_COUNT = 3, REST_ITEM_COUNT = 0x35 };

static unsigned rest_level(cok_adventure *game, unsigned spell)
{
    const cok_rules *rules = cok_game_rules(game);
    return cok_data_held(rules->data, REST_SPELL_TABLE + (long)spell * REST_SPELL_RECORD + 2);
}

unsigned queen_camp_special_level(unsigned spell)
{
    switch (spell) {
    case 0x39: return 4; /* the globe */
    case 0x3d: return 3;
    case 0x3b: return 2;
    default: return 1;
    }
}

/* 1396:0368: the time carried up by the limits, unit by unit from the minutes. A carry into the
 * days turns the moons (1396:00f8), measured: 24 hours added in the rest's menu turn them. The
 * years' unit cannot be reached by a rest: its months stay below 12 after every normalise. */
static void rest_carry(cok_adventure *game, uint16_t *t)
{
    for (unsigned i = 0; i < 6; ++i) {
        if (t[i] < rest_limit[i]) continue;
        ++t[i + 1];
        t[i] = (uint16_t)(t[i] - rest_limit[i]);
        if (i == 3) queen_camp_moons(game);
    }
}

/* 1396:041c: the time carried, its months turned into days (30 each, then none) and the days capped
 * at 99 where there were months. */
static void rest_normalise(cok_adventure *game, uint16_t *t)
{
    rest_carry(game, t);
    if (t[5] > 0) {
        t[4] = (uint16_t)(t[4] + rest_limit[4] * t[5]);
        t[5] = 0;
        if (t[4] > 99) t[4] = 99;
    }
}

static bool rest_any(const uint16_t *t)
{
    return t[4] != 0 || t[3] != 0 || t[2] != 0 || t[1] != 0;
}

/* 1396:04de: amount of unit taken from the rest. Nothing is taken from a rest with no time left. A
 * unit short of amount borrows from the next nonzero unit above it below the days, each unit between
 * gaining its limit less one and the one borrowed from the limit; with none, the rest is all zero
 * and amount is 0. Champions' camp.c's cok_camp_subtract is the same algorithm. */
static void rest_subtract(cok_adventure *game, uint16_t *t, unsigned amount, unsigned unit)
{
    if (!rest_any(t)) return;
    while (amount > t[unit]) {
        unsigned k = unit + 1;
        while (k < 5 && t[k] == 0) ++k;
        if (k == 5) {
            memset(t, 0, 7 * sizeof *t);
            amount = 0;
        } else {
            for (unsigned j = k; j > unit; --j) {
                --t[j];
                t[j - 1] = (uint16_t)(t[j - 1] + rest_limit[j - 1]);
            }
        }
    }
    t[unit] = (uint16_t)(t[unit] - amount);
    rest_normalise(game, t);
}

void queen_camp_subtract(cok_adventure *game, unsigned amount, unsigned unit)
{
    rest_subtract(game, game->rest, amount, unit);
}

/* A count as two digits (05aa: "0%d" below 10, "%d" above). */
static void rest_two_digits(char out[3], unsigned value)
{
    snprintf(out, 3, "%02u", value % 100);
}

/* 1396:05e7: "Rest Time:" on row 0x11 from cell 1 in colour 7, then the days, hours and minutes as
 * two digits (the days at cell 0x0c, the hours at 0x0f, the minutes at 0x12) with their colons. The
 * selected unit's number is in colour 0x0b: 4 days, 3 hours, 2 minutes; 0 for none. */
static void rest_time_line(cok_adventure *game, unsigned selected)
{
    const uint16_t *t = game->rest;
    unsigned colour[7];
    for (unsigned i = 0; i < 7; ++i) colour[i] = 7;
    if (selected < 7) colour[selected] = 0x0b;
    queen_camp_text(game, 1, 0x11, "Rest Time:", 7);
    int x = 0x0b;
    char text[3];
    for (int i = 4; i >= 3; --i) {
        rest_two_digits(text, t[i]);
        queen_camp_text(game, x + 1, 0x11, text, colour[i]);
        queen_camp_text(game, x + 3, 0x11, ":", 7);
        x += 3;
    }
    rest_two_digits(text, (unsigned)(10 * t[2] + t[1]));
    queen_camp_text(game, x + 1, 0x11, text, colour[2]);
}

/* 1396:06dc: the rest's menu with no prompt, the time drawn each turn with the unit selected (starts
 * at minutes). Rest is 1 (the rest goes on), Exit 0; Add and Subtract change the unit (minutes add 5
 * and subtract 5, the others by 1); Up is Add, Down Subtract; Left and Right do nothing; any other
 * filtered key, Escape too, is Exit. -1 where the keys ran out. */
static int rest_menu(cok_adventure *game)
{
    uint16_t *t = game->rest;
    unsigned unit = 2;
    for (;;) {
        rest_time_line(game, unit);
        /* 0701: 1bdb:1e29's last argument is 0, so the camping picture stands still here. */
        int choice = queen_bar_menu(game, "", rest_words, REST_ITEMS, true);
        if (choice < 0) return -1;
        if (choice == 0x1b) choice = REST_ITEM_EXIT;
        if (choice >= 0x80) {
            switch (choice) {
            case 0x82: case 0x86: continue;
            case 0x88: choice = REST_ITEM_ADD; break;
            case 0x84: choice = REST_ITEM_SUBTRACT; break;
            default: choice = REST_ITEM_EXIT; break;
            }
        }
        switch (choice) {
        case REST_ITEM_REST: return 1;
        case REST_ITEM_EXIT: return 0;
        case REST_ITEM_DAYS: unit = 4; break;
        case REST_ITEM_HOURS: unit = 3; break;
        case REST_ITEM_MINS: unit = 2; break;
        case REST_ITEM_ADD:
            if (unit == 2) t[1] = (uint16_t)(t[1] + 5);
            else ++t[unit];
            rest_normalise(game, t);
            break;
        case REST_ITEM_SUBTRACT:
            if (unit == 2) rest_subtract(game, t, 5, 1);
            else rest_subtract(game, t, 1, unit);
            break;
        default: break;
        }
    }
}

/* Whether a member has a mark on a spell that rest would learn: a memorised spell with bit 7 or a
 * scroll's spell (items of kind 0x27 or 0x28, bit 7 of their spell bytes). 45b learns them. */
static bool rest_marked(cok_adventure *game)
{
    for (size_t i = 0; i < game->party.count; ++i) {
        cok_character *m = game->party.members[i];
        const uint8_t *c = m->record;
        for (size_t k = 0; k < REST_MEMORIZED_COUNT; ++k)
            if ((c[REST_MEMORIZED + k] & 0x80) != 0) return true;
        for (size_t n = 0; n < m->item_count; ++n) {
            const uint8_t *item = m->items[n];
            if (item[0x28] != REST_KIND_SCROLL && item[0x28] != REST_KIND_SPELL) continue;
            for (size_t k = 1; k <= REST_ITEM_SPELL_COUNT; ++k)
                if ((item[REST_ITEM_SPELLS + k - 1] & 0x80) != 0) return true;
        }
    }
    return false;
}

/* The rest's stop for what 45b will learn (1396:0c2c, not ported): a rest with any mark stops, before
 * anything is drawn. Reached in play only through spells cast in a battle (177e:1346 leaves them
 * marked). */
static bool rest_nothing_marked(cok_adventure *game)
{
    if (!rest_marked(game)) return true;
    return cok_adventure_not_yet(game, "spells learned while resting", "dqk 1396:0c2c");
}

/* 7070:0001, a member's minutes to learn what it has marked: the memorised spells with bit 7 (while
 * the member is active) and the scrolls' spells (kinds 0x27 and 0x28) are counted, each one's level
 * from the spell table (a memorised one of level 0 from 1396:0f69). The largest level and the sum of
 * the levels, memorised and scroll, give the study hours at +0x86 (4 if any, 6 if one is over 2), and
 * the minutes are the hours * 60 + 15 for each level. A bundle with contents stops: the port holds
 * none, so a bundle with a count of 0 is empty. False where the run stopped. */
bool queen_camp_minutes(cok_adventure *game, cok_character *m, unsigned *minutes)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *c = m->record;
    bool active = cok_field_u8(L, c, COK_FIELD_ACTIVE) != 0;
    unsigned max1 = 0, sum1 = 0, max2 = 0, sum2 = 0;
    if (active) {
        for (size_t i = 0; i < REST_MEMORIZED_COUNT; ++i) {
            uint8_t b = c[REST_MEMORIZED + i];
            if ((b & 0x80) == 0) continue;
            unsigned spell = b & 0x7f;
            unsigned level = rest_level(game, spell);
            if (level == 0) level = queen_camp_special_level(spell);
            if (level > max1) max1 = level;
            sum1 += level;
        }
    }
    for (size_t n = 0; n < m->item_count; ++n) {
        const uint8_t *item = m->items[n];
        uint8_t kind = item[0x28];
        if (kind == REST_KIND_BUNDLE) {
            if (item[REST_ITEM_COUNT] != 0) {
                *minutes = 0;
                return cok_adventure_not_yet(game, "a bundle's scrolls in the camp's rest",
                                             "dqk 7070:0001 (a bundle's scrolls)");
            }
            continue;
        }
        if (kind != REST_KIND_SCROLL && kind != REST_KIND_SPELL) continue;
        for (size_t k = 1; k <= REST_ITEM_SPELL_COUNT; ++k) {
            uint8_t b = item[REST_ITEM_SPELLS + k - 1];
            if ((b & 0x80) == 0) continue;
            unsigned level = rest_level(game, b & 0x7f);
            if (level > max2) max2 = level;
            sum2 += level;
        }
    }
    unsigned hours = 0;
    if (sum1 > 0 || sum2 > 0) hours = 4;
    if (max1 > 2 || max2 > 2) hours = 6;
    cok_field_set8(L, c, COK_FIELD_STUDY_HOURS, (uint8_t)hours);
    *minutes = hours * 60 + 15 * sum1 + 15 * sum2;
    return true;
}

/* 1396:07f6: a tick of five minutes toward a day's healing: at 288 ticks every member is healed by one
 * point (no text), the party's healing is said on row 0x13 (the list drawn where one was healed), the
 * speed's wait, and the text cleared. Interactive, the time line is drawn first. The text and the wait
 * are shown in either case, as the disassembly does. False where the run stopped. */
static bool rest_heal(cok_adventure *game, bool interactive)
{
    if (++game->heal_ticks < 0x120) return true;
    bool healed = false;
    for (size_t i = 0; i < game->party.count; ++i) {
        bool one = false;
        if (!cok_effects_heal(&game->effects, game->party.members[i], 1, false, &one))
            return false;
        healed = healed || one;
    }
    if (interactive) rest_time_line(game, 0);
    queen_camp_text(game, 1, 0x13, "The Whole Party Is Healed", 7);
    if (healed) queen_camp_party_list(game);
    cok_dark_queen_speed_wait(game);
    queen_camp_clear_text(game);
    game->heal_ticks = 0;
    return true;
}

bool queen_rest(cok_adventure *game, bool interactive, bool *interrupted)
{
    cok_ecl *vm = &game->vm;
    uint16_t *t = game->rest;
    bool stop = false, ok = true;
    unsigned shown = 0;
    *interrupted = false;
    if (!rest_nothing_marked(game)) return false;
    /* 1396:0d8b-0db8: each member's learning timer 0. The original counts members from 1 (DS:c5da + 1
     * is the first's); learn_ticks counts them from 0. */
    for (size_t i = 0; i < game->party.count && i < COK_PARTY_MAX; ++i) game->learn_ticks[i] = 0;
    queen_camp_timers_on(game);
    if (interactive) {
        queen_camp_clear(game, 1, 0x11, 0x26, 0x16);
        rest_time_line(game, 0);
    }
    game->resting = true;
    if (interactive) {
        int choice = rest_menu(game);
        if (choice < 0) {
            game->resting = false;
            return false;
        }
        stop = choice != 1;
    }
    while (!stop && rest_any(t)) {
        if (interactive && queen_key_waiting(game)) {
            queen_read_code(game);
            rest_time_line(game, 0);
            /* 1bdb:0432: the question animates the picture by DS:ae64, which the camp's leaves alone. */
            int answer = queen_camp_yes_no(game, "Stop Resting?", game->picture_shown);
            if (answer < 0) {
                ok = false;
                break;
            }
            if (answer == 1) {
                stop = true;
                continue;
            }
            queen_camp_bottom_bar(game);
        }
        rest_subtract(game, t, 5, 1);
        ++shown;
        if (interactive && shown >= 5) {
            rest_time_line(game, 0);
            shown = 0;
        }
        if (!queen_pass_time(game, 5, 1) || vm->abort) {
            ok = false;
            break;
        }
        if (!rest_heal(game, interactive) || vm->abort) {
            ok = false;
            break;
        }
        /* 1396:0c2c and 0cda, the learning, come here in 45b. */
        uint8_t every = (uint8_t)cok_ecl_load_var(vm, 0x2b), chance = (uint8_t)cok_ecl_load_var(vm, 0x2c);
        if (every == 0) continue;
        if (++game->rest_ticks < every) continue;
        game->rest_ticks = 0;
        unsigned d100 = cok_dice(&vm->seed, 1, 100);
        if (d100 > chance) continue;
        queen_camp_clear_text(game);
        rest_time_line(game, 0);
        queen_camp_text(game, 1, 0x13, "Your repose is suddenly interrupted!", 0x0b);
        stop = *interrupted = true;
        cok_dark_queen_speed_wait(game);
    }
    queen_camp_clear(game, 1, 0x11, 0x26, 0x16);
    game->resting = false;
    return ok;
}

bool queen_camp_rest(cok_adventure *game, bool *interrupted)
{
    unsigned longest = 0;
    *interrupted = false;
    for (size_t i = 0; i < game->party.count; ++i) {
        unsigned minutes = 0;
        if (!queen_camp_minutes(game, game->party.members[i], &minutes)) return false;
        if (minutes > longest) longest = minutes;
    }
    uint16_t *t = game->rest;
    t[4] = (uint16_t)(longest / 1440);
    unsigned left = longest % 1440;
    t[3] = (uint16_t)(left / 60);
    left %= 60;
    t[2] = (uint16_t)(left / 10);
    t[1] = (uint16_t)(left % 10);
    bool ok = queen_rest(game, true, interrupted);
    memset(game->rest, 0, sizeof game->rest);
    queen_status_line(game);
    return ok;
}

void queen_camp_spell_text(cok_adventure *game, const uint8_t *c, const char *text, unsigned spell)
{
    if (spell == 0 || spell > 0x8c) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "spell %u has no name (7fd8:45d7)", spell);
        return;
    }
    const cok_character_layout *L = cok_game_rules(game)->character;
    char name[17] = "";
    size_t at = game->party.count;
    if (c != NULL) {
        cok_field_name(L, c, name);
        at = cok_party_index(&game->party, c);
    }
    queen_camp_clear(game, 1, 0x12, 0x26, 0x16);
    if (at < game->party.count) queen_name_line(game, game->party.members[at], 1, 0x13, false);
    queen_camp_text(game, (int)strlen(name) + 2, 0x13, text, 7);
    queen_camp_text(game, 1, 0x14, cok_dark_queen_spell_names[spell - 1], 7);
    cok_dark_queen_speed_wait(game);
    queen_camp_clear_text(game);
}
