/* Dark Queen's camp rest (part 45a; see queen_camp.h). Read from the disassembly: 7070:0aac and 0001,
 * 1396:0d7d, 06dc, 05aa, 05e7, 041c, 04de, 07f6 and 7fd8:45d7's camp branch. The statics the rest needs
 * are dark_queen.c's, reached through the wrappers in queen_camp.h and dark_queen.h. */

#include "queen_camp.h"

#include <stdio.h>
#include <string.h>

#include "arena.h"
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
#include "round.h"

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
       REST_ITEM_KIND = 0x28, REST_ITEM_LEFT = 0x29, REST_ITEM_COUNT = 0x35,
       REST_ITEM_SPELLS = 0x36, REST_ITEM_SPELL_COUNT = 3 };

unsigned queen_camp_spell_level(const cok_rules *rules, unsigned spell)
{
    return cok_data_held(rules->data, REST_SPELL_TABLE + (long)spell * REST_SPELL_RECORD + 2);
}

static unsigned rest_level(cok_adventure *game, unsigned spell)
{
    return queen_camp_spell_level(cok_game_rules(game), spell);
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

/* Learning at rest (part 45b): 1396:0c2c, each tick; 0cda, each tick of the rest's own count t, which
 * makes an hour; 089b, a memorised spell; 0995, a scroll's; 442e (queen_scroll_use_up), a spell used up on
 * its scroll. The study hours (+0x86, written by 7070:0001) count down an hour at a time, and the
 * member's timer (learn_ticks) then runs down by ticks to its next spell. */

/* 7fd8:43f7: whether an item holds spells the study reads: a scroll (0x27), a spell item (0x28), or a
 * bundle (0x49). */
static bool study_holds(const uint8_t *item)
{
    return item[REST_ITEM_KIND] == REST_KIND_SCROLL || item[REST_ITEM_KIND] == REST_KIND_SPELL ||
           item[REST_ITEM_KIND] == REST_KIND_BUNDLE;
}

/* The known bit of a spell (+0x157: bit (spell - 1) % 8 of byte (spell - 1) / 8), set by 0995 before the
 * scroll's spell is used up. */
static void study_know(cok_adventure *game, cok_character *m, unsigned spell)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    size_t at = cok_field_offset(L, COK_FIELD_KNOWN_SPELL_BITS) + (spell - 1) / 8;
    m->record[at] |= (uint8_t)(1u << ((spell - 1) % 8));
}

/* 1396:089b: the first memorised spell with its mark (bit 7) in member m's +0xce.. bytes. With *did clear, the
 * mark goes, the time is shown and "has memorized" said, and did is set; with did set, the spell is only
 * looked at: its level is returned (the table's, else 1396:0f69's), its mark kept. 0 when none is left, when
 * learning is off, or when the member cannot act (+0x18b 0). */
static unsigned study_memorised(cok_adventure *game, cok_character *m, bool learning, bool *did)
{
    if (!learning) return 0;
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *c = m->record;
    if (cok_field_u8(L, c, COK_FIELD_ACTIVE) == 0) return 0;
    unsigned level = 0;
    for (size_t k = 0; k < REST_MEMORIZED_COUNT && level == 0; ++k) {
        uint8_t *b = &c[REST_MEMORIZED + k];
        if ((*b & 0x80) == 0) continue;
        unsigned spell = *b & 0x7f;
        if (!*did) {
            *b &= 0x7f;
            rest_time_line(game, 0);
            queen_camp_spell_text(game, c, "has memorized", spell);
            *did = true;
        } else {
            level = rest_level(game, spell);
            if (level == 0) level = queen_camp_special_level(spell);
        }
    }
    return level;
}

/* 1396:0995: the scrolls' (and spell items') spells of member m, in item order, as the walk reads them. With
 * *did clear, the first marked spell (a byte above 0x80, bit 7 and a spell) is scribed: its known bit set,
 * the spell used up on the item (queen_scroll_use_up), the time shown, "has scribed" said, and did set. With
 * did set, the level of the next marked spell is returned (the table's). The walk goes on through the same
 * item after a use-up, as 442e left it (the used byte 0), whether it is still held or removed: the freed
 * record keeps its bytes (1df9:03c1 only clears its bit in the pool's map). But 177e:148c made a removed
 * item's next pointer nil, so the walk ends with it: a later scroll is not looked at until the next tick
 * that learns (measured). A bundle with contents stops (1396:09e2). 0 for the level when learning is off. */
static bool study_scrolls(cok_adventure *game, cok_character *m, bool learning, bool *did,
                          unsigned *level)
{
    *level = 0;
    if (!learning) return true;
    bool removed = false;
    for (size_t i = 0; i < m->item_count && *level == 0 && !removed; ++i) {
        uint8_t item[COK_ITEM_SIZE];
        memcpy(item, m->items[i], sizeof item);
        if (!study_holds(item)) continue;
        if (item[REST_ITEM_KIND] == REST_KIND_BUNDLE) {
            if (item[REST_ITEM_COUNT] != 0)
                return cok_adventure_not_yet(game, "a bundle's scrolls in the camp's study",
                                             "dqk 1396:09e2 (a bundle's scrolls)");
            continue;
        }
        for (unsigned j = 1; j <= REST_ITEM_SPELL_COUNT && *level == 0; ++j) {
            uint8_t b = item[REST_ITEM_SPELLS + j - 1];
            if (b <= 0x80) continue;
            unsigned spell = b & 0x7f;
            if (*did) {
                *level = rest_level(game, spell);
                continue;
            }
            study_know(game, m, spell);
            if (!queen_scroll_use_up(game, m, i, spell, &removed)) return false;
            unsigned used = REST_ITEM_SPELL_COUNT;
            while ((item[REST_ITEM_SPELLS + used - 1] & 0x7f) != spell) --used;
            item[REST_ITEM_SPELLS + used - 1] = 0; /* as 442e did: the last one with the spell */
            rest_time_line(game, 0);
            queen_camp_spell_text(game, m->record, "has scribed", spell);
            *did = true;
        }
    }
    return true;
}

/* 1396:0c2c, each tick: each member's timer runs down, and at 0 with no study hours left (+0x86 0) the
 * member learns: the scrolls first (0995), else the memorised spell (089b, with the scrolls' did). The
 * timer is set to three ticks a level of the next spell, 0 for none. False where the run stopped. */
static bool study_tick(cok_adventure *game, bool learning)
{
    for (size_t i = 0; i < game->party.count && i < COK_PARTY_MAX; ++i) {
        cok_character *m = game->party.members[i];
        if (game->learn_ticks[i] > 0) --game->learn_ticks[i];
        if (game->learn_ticks[i] != 0 || m->record[REST_STUDY_HOURS] != 0) continue;
        bool did = false;
        unsigned n = 0;
        if (!study_scrolls(game, m, learning, &did, &n)) return false;
        if (n == 0) n = study_memorised(game, m, learning, &did);
        game->learn_ticks[i] = (uint8_t)(3 * n);
    }
    return true;
}

/* 1396:0cda, each tick: *t counts the ticks of the rest (zeroed by each rest, 1396:0d7d's t); at 12 an hour
 * has passed, t goes back to 0, and each member whose study hours are above 0 (a signed byte) loses one. When
 * the last one goes, the first spell is found (did set: the scrolls, then the memorised, give the level, and
 * no mark goes) and the timer set as in 0c2c. False where the run stopped. */
static bool study_hour(cok_adventure *game, uint8_t *t, bool learning)
{
    if (++*t < 12) return true;
    *t = 0;
    for (size_t i = 0; i < game->party.count && i < COK_PARTY_MAX; ++i) {
        cok_character *m = game->party.members[i];
        uint8_t *hours = &m->record[REST_STUDY_HOURS];
        if ((int8_t)*hours <= 0) continue;
        if (--*hours != 0) continue;
        bool did = true;
        unsigned n = 0;
        if (!study_scrolls(game, m, learning, &did, &n)) return false;
        if (n == 0) n = study_memorised(game, m, learning, &did);
        game->learn_ticks[i] = (uint8_t)(3 * n);
    }
    return true;
}

/* 442e (export: queen_scroll_use_up): a scroll's spell used up. The last of its three spell bytes (+0x36 to
 * +0x38) whose low seven bits are the spell becomes 0; the count (+0x29: 0x64 and the spells left) goes down
 * by one, and below 0x64 the item is removed (177e:13d2). A bundle stops (its contents are not held). */
bool queen_scroll_use_up(cok_adventure *game, cok_character *c, size_t index, unsigned spell,
                         bool *removed)
{
    *removed = false;
    uint8_t *item = c->items[index];
    if (item[REST_ITEM_KIND] == REST_KIND_BUNDLE)
        return cok_adventure_not_yet(game, "a bundle's scroll used up",
                                     "dqk 7fd8:442e (a bundle's scrolls)");
    unsigned last = 0;
    for (unsigned j = 1; j <= REST_ITEM_SPELL_COUNT; ++j)
        if ((item[REST_ITEM_SPELLS + j - 1] & 0x7f) == spell) last = j;
    if (last == 0) return true;
    item[REST_ITEM_SPELLS + last - 1] = 0;
    --item[REST_ITEM_LEFT];
    if (item[REST_ITEM_LEFT] < 0x64) {
        cok_character_remove_item(c, index);
        *removed = true;
    }
    return true;
}

bool queen_rest(cok_adventure *game, bool interactive, bool *interrupted, bool learn)
{
    cok_ecl *vm = &game->vm;
    uint16_t *t = game->rest;
    bool stop = false, ok = true;
    unsigned shown = 0;
    uint8_t study_t = 0;
    *interrupted = false;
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
        if (!study_tick(game, learn) || !study_hour(game, &study_t, learn) || vm->abort) {
            ok = false;
            break;
        }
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
    bool ok = queen_rest(game, true, interrupted, true);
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

/* ---- Part 47a: the camp's Fix (7070:2ad0, reached from encamp_menu's Fix; the statics below are fix_'s). ----
 * The counts are the words of 2ad0's frame, kept in one array in the frame's order (bp-06 down to bp-20):
 * cures walks it with a pointer that moves a word at a time (2638's [bp+1e], moved by 2). The need counts
 * are what the members need cured; the others are what the party can do (the spells). All arithmetic is on
 * 16-bit words, as the original's. */
enum {
    FIX_RESTORE,      /* bp-06: Restoration, cleric 7 (the cures' walk starts here) */
    FIX_NEED_STONE,   /* bp-08: stoned members (status 7) without a readied 0x8c item */
    FIX_STONE,        /* bp-0a: Stone to Flesh, mage 6 */
    FIX_NEED_POISON,  /* bp-0c: members holding the poison 0x37 */
    FIX_POISON,       /* bp-0e: Neutralize Poison, cleric 4 */
    FIX_NEED_HEAL,    /* bp-10: members holding the mind 0x44 */
    FIX_HEAL,         /* bp-12: Heal, cleric 6 */
    FIX_NEED_SIGHT,   /* bp-14: members holding the blindness 0x21 (where not holding 0x44) */
    FIX_SIGHT,        /* bp-16: Cure Blindness, cleric 3 */
    FIX_NEED_CURSE,   /* bp-18: members holding Bestow Curse 0x24 */
    FIX_CURSE,        /* bp-1a: Remove Curse, cleric 3 and mage 3 (first pass) or mage 4 (second) */
    FIX_NEED_DEAD,    /* bp-1c: always 0: the dead (and the drained) are counted through moving pointers in the original */
    FIX_RAISE,        /* bp-1e: Raise Dead, cleric 5 */
    FIX_RESURRECT,    /* bp-20: Resurrection, cleric 6 (first pass) or cleric 7 (second) */
    FIX_WORDS
};

/* The spells Fix counts (the spell ids, 1 to 0x8c) and the effects it reads (the ids; their holders). */
enum {
    FIX_SPELL_CURE_LIGHT = 0x03, FIX_SPELL_CURE_BLINDNESS = 0x25, FIX_SPELL_CURE_SERIOUS = 0x3a,
    FIX_SPELL_CURE_CRITICAL = 0x47, FIX_SPELL_HEAL = 0x24, FIX_SPELL_NEUTRALIZE = 0x43,
    FIX_SPELL_RAISE_DEAD = 0x4b, FIX_SPELL_REMOVE_CURSE_CLERIC = 0x2b,
    FIX_SPELL_REMOVE_CURSE_MAGE = 0x59, FIX_SPELL_STONE_TO_FLESH = 0x71,
    FIX_SPELL_RESURRECTION = 0x69, FIX_SPELL_RESTORATION = 0x66,
    FIX_EFFECT_CURSE = 0x24,   /* Bestow Curse: Remove Curse's text and count */
    FIX_EFFECT_MIND = 0x44,    /* the mind: Heal's */
    FIX_EFFECT_BLIND = 0x21,   /* blindness */
    FIX_EFFECT_POISON = 0x37,  /* the poison */
    FIX_EFFECT_POISON_DEATH = 0x16,
    FIX_EFFECT_POISON_DAMAGE = 0x0f,
    FIX_STATUS_DEAD = 6,
    FIX_STATUS_STONE = 7,
    FIX_RACE_ABOVE = 1,        /* a raise needs a race word above this (the elves are 0 and 1) */
    FIX_TEXT_ROW = 10,         /* the row of the cures' texts (cok_arena_say's) */
    FIX_SPELL_CLERIC = 0, FIX_SPELL_DRUID = 1, FIX_SPELL_MAGE = 2, /* the rows of the spells a day */
};

/* The Fix's rests (DS:b7fb): true only around the two queen_rest calls below. */
static bool fix_resting;

bool queen_camp_fix_resting(void)
{
    return fix_resting;
}

/* 1f60: a member able to act (the status word 0). */
static bool fix_able(const cok_rules *R, const cok_character *m)
{
    return cok_combat_field_word(R, m->record, COK_FIELD_STATUS) == 0;
}

/* The spells a day of class row (0 cleric, 1 druid, 2 mage) at level (+0x166 + row * 9 + level). */
static unsigned fix_day(const cok_character_layout *L, const cok_character *m, unsigned row,
                        unsigned level)
{
    return cok_field_u8_at2(L, m->record, COK_FIELD_SPELLS_A_DAY, row, level);
}

/* Whether the spell is known (+0x157: bit (spell - 1) % 8 of byte (spell - 1) / 8). */
static bool fix_knows(const cok_character_layout *L, const cok_character *m, unsigned spell)
{
    size_t at = cok_field_offset(L, COK_FIELD_KNOWN_SPELL_BITS) + (spell - 1) / 8;
    return (m->record[at] & (1u << ((spell - 1) % 8))) != 0;
}

/* A word count added to, the 16-bit wrap of the original. */
static void fix_add(uint16_t *word, unsigned v)
{
    *word = (uint16_t)(*word + v);
}

/* 21ba: the hit points missing over every member, the dead too: the sum of most (+0x89) - hit points
 * (+0x198), a word that wraps. */
static uint16_t fix_missing(cok_adventure *game)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint16_t sum = 0;
    for (size_t i = 0; i < game->party.count; ++i) {
        const cok_character *m = game->party.members[i];
        int most = (int)cok_field_u8(L, m->record, COK_FIELD_MAX_HIT_POINTS);
        int hp = (int)cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS);
        fix_add(&sum, (unsigned)(most - hp));
    }
    return sum;
}

/* 1f81: each able member's memorisable spells: the pool (the estimate of the hit points
 * the healing spells give) and the counts of the cures it can give. Each spell is the one it knows. */
static void fix_memorisable(cok_adventure *game, uint16_t *w, uint16_t *pool)
{
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    for (size_t i = 0; i < game->party.count; ++i) {
        const cok_character *m = game->party.members[i];
        if (!fix_able(R, m)) continue;
        if (fix_knows(L, m, FIX_SPELL_CURE_LIGHT)) fix_add(pool, fix_day(L, m, FIX_SPELL_CLERIC, 1) * 9);
        if (fix_knows(L, m, FIX_SPELL_CURE_SERIOUS)) fix_add(pool, fix_day(L, m, FIX_SPELL_CLERIC, 4) * 17);
        if (fix_knows(L, m, FIX_SPELL_CURE_CRITICAL)) fix_add(pool, fix_day(L, m, FIX_SPELL_CLERIC, 5) * 27);
        if (fix_knows(L, m, FIX_SPELL_HEAL)) {
            fix_add(pool, fix_day(L, m, FIX_SPELL_CLERIC, 6) * 50);
            fix_add(&w[FIX_HEAL], fix_day(L, m, FIX_SPELL_CLERIC, 6));
        }
        if (fix_knows(L, m, FIX_SPELL_NEUTRALIZE))
            fix_add(&w[FIX_POISON], fix_day(L, m, FIX_SPELL_CLERIC, 4));
        if (fix_knows(L, m, FIX_SPELL_RAISE_DEAD))
            fix_add(&w[FIX_RAISE], fix_day(L, m, FIX_SPELL_CLERIC, 5));
        if (fix_knows(L, m, FIX_SPELL_REMOVE_CURSE_CLERIC))
            fix_add(&w[FIX_CURSE], fix_day(L, m, FIX_SPELL_CLERIC, 3));
        /* 0x59 is Remove Curse as the mage has it: its count is the mage's level 3 (+0x17b, the original's). */
        if (fix_knows(L, m, FIX_SPELL_REMOVE_CURSE_MAGE))
            fix_add(&w[FIX_CURSE], fix_day(L, m, FIX_SPELL_MAGE, 3));
        /* 0x71 is Stone to Flesh: the mage's level 6 (+0x17e). */
        if (fix_knows(L, m, FIX_SPELL_STONE_TO_FLESH))
            fix_add(&w[FIX_STONE], fix_day(L, m, FIX_SPELL_MAGE, 6));
        if (fix_knows(L, m, FIX_SPELL_CURE_BLINDNESS))
            fix_add(&w[FIX_SIGHT], fix_day(L, m, FIX_SPELL_CLERIC, 3));
        /* 0x69 is Resurrection, a level 7 spell: the original counts the cleric's level 6 (+0x16c, a slip). */
        if (fix_knows(L, m, FIX_SPELL_RESURRECTION))
            fix_add(&w[FIX_RESURRECT], fix_day(L, m, FIX_SPELL_CLERIC, 6));
    }
}

/* The end of 2202 (236b) and of 239c (256f): the minutes as the rest's hours, tens and units, with
 * no carry into the days (the rest's own normalising does it when the time runs). */
static void fix_set_time(cok_adventure *game, uint16_t minutes)
{
    uint16_t *t = game->rest;
    t[3] = (uint16_t)(minutes / 60);
    t[2] = (uint16_t)(minutes % 60 / 10);
    t[1] = (uint16_t)(minutes % 10);
}

/* 2202: the first rest's time from the spells the members can memorise. dice (the spells of 1d8, 2d8+1, 3d8+3 and
 * 4d8+3) is counted from each able member of wisdom above 3 (the cleric 1 and druid 2 for the first die, cleric
 * 4, 5 and 6 for the others); the longest of their times is the rest's, shortened by pool / missing where the pool
 * is over the missing (missing is not 0 here). Its study hours are not added. */
static void fix_first_time(cok_adventure *game, uint16_t dice[4], uint16_t pool, uint16_t missing)
{
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    for (unsigned k = 0; k < 4; ++k) dice[k] = 0;
    uint16_t longest = 0;
    for (size_t i = 0; i < game->party.count; ++i) {
        const cok_character *m = game->party.members[i];
        if (!fix_able(R, m)) continue;
        if (cok_field_u8_at(L, m->record, COK_FIELD_SCORE, COK_SCORE_WISDOM) <= 3) continue;
        unsigned c1 = fix_day(L, m, FIX_SPELL_CLERIC, 1), d2 = fix_day(L, m, FIX_SPELL_DRUID, 2);
        unsigned c4 = fix_day(L, m, FIX_SPELL_CLERIC, 4), c5 = fix_day(L, m, FIX_SPELL_CLERIC, 5);
        unsigned c6 = fix_day(L, m, FIX_SPELL_CLERIC, 6);
        fix_add(&dice[0], c1 + d2);
        fix_add(&dice[1], c4);
        fix_add(&dice[2], c5);
        fix_add(&dice[3], c6);
        uint16_t time = (uint16_t)(c1 * 15 + d2 * 30 + c4 * 60 + c5 * 75 + c6 * 90);
        if (time > longest) longest = time;
    }
    if (missing < pool) longest = (uint16_t)(longest / (pool / missing));
    fix_set_time(game, longest);
}

/* 2103: the spells' dice in order, one spell at a time: dice[0] of 1d8, dice[1] of 2d8 + 1, dice[2] of 3d8 + 3,
 * dice[3] of 4d8 + 3. Each die is a draw; the total is added to the pool, which still holds the estimate. */
static void fix_roll(cok_adventure *game, const uint16_t dice[4], uint16_t *pool)
{
    uint32_t *seed = &game->vm.seed;
    for (unsigned n = 0; n < dice[0]; ++n) fix_add(pool, cok_dice(seed, 1, 8));
    for (unsigned n = 0; n < dice[1]; ++n) fix_add(pool, cok_dice(seed, 2, 8) + 1u);
    for (unsigned n = 0; n < dice[2]; ++n) fix_add(pool, cok_dice(seed, 3, 8) + 3u);
    for (unsigned n = 0; n < dice[3]; ++n) fix_add(pool, cok_dice(seed, 4, 8) + 3u);
}

/* 259d: each member in order with the most (+0x89) above its hit points (+0x198): the amount, the most less the
 * hit points or the pool, whichever is less, is healed; the pool is spent only where the heal did heal (the dead,
 * the stoned and a holder of 0xd7 are not, and cost nothing). False where the run stopped. */
static bool fix_heal(cok_adventure *game, uint16_t *pool)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    for (size_t i = 0; i < game->party.count; ++i) {
        cok_character *m = game->party.members[i];
        unsigned most = cok_field_u8(L, m->record, COK_FIELD_MAX_HIT_POINTS);
        unsigned hp = cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS);
        if (most <= hp) continue;
        unsigned amount = most - hp;
        if (amount > *pool) amount = *pool;
        if (amount == 0) continue;
        bool healed = false;
        if (!cok_effects_heal(&game->effects, m, (uint8_t)amount, false, &healed))
            return cok_adventure_effect_failed(game);
        if (healed) *pool = (uint16_t)(*pool - amount);
    }
    return true;
}

/* 1e31: the need counts: the seven need words are 0, then each member counts what it needs cured: a stone with
 * no readied 0x8c item (status 7), Bestow Curse (0x24), the poison (0x37), the mind (0x44) else the blindness
 * (0x21). The original means to count the dead (status 6, race above 1) and the drained levels too, but moves its
 * pointers instead (1e8c, 1ea0): both stay 0 here, and FIX_NEED_DEAD ends Restoration's walk as 0. */
static void fix_needs(cok_adventure *game, uint16_t *w)
{
    const cok_rules *R = cok_game_rules(game);
    w[FIX_NEED_STONE] = w[FIX_NEED_POISON] = w[FIX_NEED_HEAL] = w[FIX_NEED_SIGHT] = 0;
    w[FIX_NEED_CURSE] = w[FIX_NEED_DEAD] = 0;
    for (size_t i = 0; i < game->party.count; ++i) {
        const cok_character *m = game->party.members[i];
        if (cok_combat_field_word(R, m->record, COK_FIELD_STATUS) == FIX_STATUS_STONE &&
            !queen_readied_8c(m))
            fix_add(&w[FIX_NEED_STONE], 1);
        if (cok_character_find_effect(m, FIX_EFFECT_CURSE) != NULL) fix_add(&w[FIX_NEED_CURSE], 1);
        if (cok_character_find_effect(m, FIX_EFFECT_POISON) != NULL) fix_add(&w[FIX_NEED_POISON], 1);
        if (cok_character_find_effect(m, FIX_EFFECT_MIND) != NULL) {
            fix_add(&w[FIX_NEED_HEAL], 1);
        } else if (cok_character_find_effect(m, FIX_EFFECT_BLIND) != NULL) {
            fix_add(&w[FIX_NEED_SIGHT], 1);
        }
    }
}

/* 239c: the second pass's counts, added to what the first left, for each able member (no test of what it knows):
 * Restoration and Resurrection at cleric 7, Heal at cleric 6, Stone to Flesh at mage 6, Raise Dead at cleric 5,
 * Neutralize at cleric 4, Remove Curse at mage 4 and cleric 3, Cure Blindness at cleric 3. Then the rest's time
 * from the cures each need can take: the least of each count and its need, times the rest's spell time. Where
 * Resurrection is none, Raise Dead is dropped (a slip of the original: 2510). */
static void fix_second_time(cok_adventure *game, uint16_t *w)
{
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    for (size_t i = 0; i < game->party.count; ++i) {
        const cok_character *m = game->party.members[i];
        if (!fix_able(R, m)) continue;
        fix_add(&w[FIX_RESTORE], fix_day(L, m, FIX_SPELL_CLERIC, 7));
        fix_add(&w[FIX_RESURRECT], fix_day(L, m, FIX_SPELL_CLERIC, 7));
        fix_add(&w[FIX_HEAL], fix_day(L, m, FIX_SPELL_CLERIC, 6));
        fix_add(&w[FIX_STONE], fix_day(L, m, FIX_SPELL_MAGE, 6));
        fix_add(&w[FIX_RAISE], fix_day(L, m, FIX_SPELL_CLERIC, 5));
        fix_add(&w[FIX_POISON], fix_day(L, m, FIX_SPELL_CLERIC, 4));
        fix_add(&w[FIX_CURSE], fix_day(L, m, FIX_SPELL_MAGE, 4) + fix_day(L, m, FIX_SPELL_CLERIC, 3));
        fix_add(&w[FIX_SIGHT], fix_day(L, m, FIX_SPELL_CLERIC, 3));
    }
    uint16_t heal = w[FIX_HEAL] < w[FIX_NEED_HEAL] ? w[FIX_HEAL] : w[FIX_NEED_HEAL];
    uint16_t stone = w[FIX_STONE] < w[FIX_NEED_STONE] ? w[FIX_STONE] : w[FIX_NEED_STONE];
    uint16_t poison = w[FIX_POISON] < w[FIX_NEED_POISON] ? w[FIX_POISON] : w[FIX_NEED_POISON];
    uint16_t sight = w[FIX_SIGHT] < w[FIX_NEED_SIGHT] ? w[FIX_SIGHT] : w[FIX_NEED_SIGHT];
    uint16_t curse = w[FIX_CURSE] < w[FIX_NEED_CURSE] ? w[FIX_CURSE] : w[FIX_NEED_CURSE];
    uint16_t time = (uint16_t)(heal * 90 + stone * 90 + poison * 60 + sight * 45 + curse * 45);
    if (w[FIX_RESURRECT] == 0) w[FIX_RAISE] = 0;
    fix_set_time(game, time);
}

/* 7070:1dd9, the drained levels: the sum over the seven classes of the undrained level less the level,
 * where that is above 0; a byte. */
static unsigned fix_drained(const cok_character_layout *L, const cok_character *m)
{
    uint8_t total = 0;
    for (size_t k = 0; k < 7; ++k) {
        unsigned undrained = cok_field_u8_at(L, m->record, COK_FIELD_UNDRAINED_LEVEL, k);
        unsigned level = cok_field_u8_at(L, m->record, COK_FIELD_CLASS_LEVEL, k);
        if (undrained > level) total = (uint8_t)(total + (undrained - level));
    }
    return total;
}

/* The count at the walk's pointer p. The walk never leaves the counts: in the first pass FIX_RESTORE is 0 (nothing
 * adds to it before 239c), and in the second it stops at FIX_NEED_DEAD (bp-1c), which 1e31 zeroes and nothing raises.
 * The test of FIX_WORDS is only a guard. */
static uint16_t fix_count(const uint16_t *w, unsigned p)
{
    return p < FIX_WORDS ? w[p] : 0;
}

/* Remove a spell's effect from c, with no handler run beyond the effect's own (148f:017d). */
static bool fix_remove(cok_adventure *game, cok_character *c, uint8_t id)
{
    return cok_effects_remove(&game->effects, c, NULL, id) || cok_adventure_effect_failed(game);
}

/* 28cf-29e9, raised: the constitution one less (the base is kept) where above 0; then, with the constitution at 14
 * or more, the most (+0x89) drops by the loss (the most over the base, +0xc0) divided by the share the classes take
 * of the constitution: 2 * level at the constitution above 15 for the cleric, mage and thief, level for the others,
 * and (constitution - 14) * level for the fighter-types (levels 1 to 4). With no share the whole loss goes. The
 * most drops only where the constitution is under 17 or a fighter-type level 2 or 3 is held (the test the original
 * ends with, level[2] > +0x92, is 0 there and never decides). */
static void fix_raised(const cok_character_layout *L, cok_character *m)
{
    uint8_t *r = m->record;
    unsigned con = cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION);
    if (con > 0) {
        --con;
        cok_field_set8_at(L, r, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, (uint8_t)con);
    }
    unsigned most = cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS);
    unsigned base = cok_field_u8(L, r, COK_FIELD_BASE_HIT_POINTS);
    unsigned loss = most > base ? most - base : 0;
    if (con < 14) return;
    uint8_t share = 0;
    for (unsigned k = 0; k < 7; ++k) {
        unsigned level = cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, k);
        if (level == 0) continue;
        if (k >= 1 && k <= 4) share = (uint8_t)(share + (uint8_t)((con - 14) * level));
        else share = (uint8_t)(share + (con > 15 ? 2 * level : level));
    }
    if (share > 0) loss = loss / share;
    unsigned level2 = cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, 2);
    unsigned level3 = cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, 3);
    if (con < 17 || level2 > 0 || level3 > 0)
        cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, (uint8_t)(most - loss));
}

/* 7070:2638, the cures with the counts w, for each member in party order: the drained levels back by the
 * Restoration walk (queen_spell_dispatch 0x66 each, the pointer moves a count on); Heal (the mind 0x44 and
 * the blindness 0x21 gone, the stats recomputed); Stone to Flesh; the poison (detoxified); Raise Dead and
 * Resurrection (a dead holder of race above 1); Remove Curse (0x24 kept); and sight, for the selected member,
 * where the member was not healed. False where the run stopped. */
static bool fix_cures(cok_adventure *game, uint16_t *w)
{
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    unsigned p = FIX_RESTORE;
    for (size_t i = 0; i < game->party.count; ++i) {
        cok_character *m = game->party.members[i];
        uint8_t *c = m->record;
        bool healed = false;
        /* 266a: the pointer moves; the count stays. */
        while (fix_drained(L, m) > 0 && fix_count(w, p) > 0) {
            game->spell_targets[1] = m;
            game->effects.rolls.spell = FIX_SPELL_RESTORATION;
            if (!queen_spell_dispatch(game, FIX_SPELL_RESTORATION)) return false;
            ++p;
        }
        if (w[FIX_HEAL] > 0 && cok_character_find_effect(m, FIX_EFFECT_MIND) != NULL) {
            if (!fix_remove(game, m, FIX_EFFECT_MIND)) return false;
            if (cok_character_find_effect(m, FIX_EFFECT_BLIND) != NULL &&
                !fix_remove(game, m, FIX_EFFECT_BLIND))
                return false;
            healed = true;
            if (!cok_arena_say(game, m, "is healed", FIX_TEXT_ROW, true)) return false;
            --w[FIX_HEAL];
            /* 148f:1dfc for stats 1 and 2 (intelligence, wisdom), as the original recomputes them. */
            if (!cok_effects_ability(&game->effects, m, COK_SCORE_INTELLIGENCE)) return cok_adventure_effect_failed(game);
            if (!cok_effects_ability(&game->effects, m, COK_SCORE_WISDOM)) return cok_adventure_effect_failed(game);
        }
        if (w[FIX_STONE] > 0 && cok_combat_field_word(R, c, COK_FIELD_STATUS) == FIX_STATUS_STONE &&
            !queen_readied_8c(m)) {
            cok_combat_set_field_word(R, c, COK_FIELD_STATUS, 0);
            cok_field_set8(L, c, COK_FIELD_ACTIVE, 1);
            cok_field_set8(L, c, COK_FIELD_HIT_POINTS, 1);
            if (!cok_arena_say(game, m, "is changed back to flesh", FIX_TEXT_ROW, true)) return false;
            --w[FIX_STONE];
        }
        if (w[FIX_POISON] > 0 && cok_character_find_effect(m, FIX_EFFECT_POISON) != NULL) {
            if (cok_field_u8(L, c, COK_FIELD_HIT_POINTS) == 0) cok_field_set8(L, c, COK_FIELD_HIT_POINTS, 1);
            /* The curing flag is set while the three are removed; 0x16's own routine clears it in the middle
             * (the original's, not set again). */
            game->effects.rolls.curing = 1;
            if (!fix_remove(game, m, FIX_EFFECT_POISON) || !fix_remove(game, m, FIX_EFFECT_POISON_DEATH) ||
                !fix_remove(game, m, FIX_EFFECT_POISON_DAMAGE))
                return false;
            game->effects.rolls.curing = 0;
            cok_field_set8(L, c, COK_FIELD_ACTIVE, 1);
            cok_combat_set_field_word(R, c, COK_FIELD_STATUS, 0);
            if (!cok_arena_say(game, m, "is detoxified", FIX_TEXT_ROW, true)) return false;
            --w[FIX_POISON];
        }
        if ((w[FIX_RAISE] > 0 || w[FIX_RESURRECT] > 0) &&
            cok_combat_field_word(R, c, COK_FIELD_STATUS) == FIX_STATUS_DEAD &&
            (int16_t)cok_combat_field_word(R, c, COK_FIELD_RACE) > FIX_RACE_ABOVE) {
            game->effects.rolls.curing = 1;
            if (!fix_remove(game, m, FIX_EFFECT_POISON)) return false;
            game->effects.rolls.curing = 0;
            cok_field_set8(L, c, COK_FIELD_HIT_POINTS, 1);
            cok_combat_set_field_word(R, c, COK_FIELD_STATUS, 0);
            cok_field_set8(L, c, COK_FIELD_ACTIVE, 1);
            if (w[FIX_RESURRECT] > 0) {
                w[FIX_RAISE] = 0;
                if (!cok_arena_say(game, m, "has been resurrected", FIX_TEXT_ROW, true)) return false;
                --w[FIX_RESURRECT];
            } else {
                fix_raised(L, m);
                if (!cok_arena_say(game, m, "has been raised from the dead", FIX_TEXT_ROW, true)) return false;
                --w[FIX_RAISE];
            }
        }
        if (w[FIX_CURSE] > 0 && cok_character_find_effect(m, FIX_EFFECT_CURSE) != NULL) {
            /* 13ef, Remove Curse's own routine, called straight (not through 849a:21b5): the rolls' spell stays. */
            game->spell_targets[1] = m;
            if (!queen_band_c_handler(FIX_SPELL_REMOVE_CURSE_CLERIC)(game)) return false;
            if (!cok_arena_say(game, m, "is relieved of a curse", FIX_TEXT_ROW, true)) return false;
            --w[FIX_CURSE];
        }
        if (!healed && w[FIX_SIGHT] > 0 && cok_character_find_effect(m, FIX_EFFECT_BLIND) != NULL) {
            /* The sight is given to the selected member (DS:ad67), not to m: the test is m's. */
            cok_character *s = cok_adventure_selected(game);
            if (s == NULL) {
                cok_adventure_fail(game, COK_ECL_UNDEFINED,
                                   "the selected member is read through NULL (dqk 7070:2a92)");
                return false;
            }
            if (!fix_remove(game, s, FIX_EFFECT_BLIND)) return false;
            if (!cok_arena_say(game, s, "regains sight", FIX_TEXT_ROW, true)) return false;
        }
    }
    return true;
}

/* 7070:2ad0 (Fix): the first rest, then the cures and the healing, then the second rest (after the needs and the
 * second pass's counts) with its cures again. Nothing is done where var 2 is set or no hit points are missing.
 * Each rest is queen_rest without learning, with fix_resting set around it; an interrupted rest returns with the
 * game's rest as it stands (nothing cured after it). A finished pass puts the rest back as it was. */
bool queen_camp_fix(cok_adventure *game, bool *interrupted)
{
    *interrupted = false;
    if (cok_ecl_load_var(&game->vm, 2) != 0) return true;
    uint16_t missing = fix_missing(game);
    if (missing == 0) return true;
    uint16_t w[FIX_WORDS] = {0};
    uint16_t pool = 0;
    uint16_t dice[4];
    uint16_t saved[7];
    fix_memorisable(game, w, &pool);
    memcpy(saved, game->rest, sizeof saved);
    fix_first_time(game, dice, pool, missing);
    fix_resting = true;
    bool ok = queen_rest(game, false, interrupted, false);
    fix_resting = false;
    if (!ok) return false;
    if (*interrupted) return true;
    fix_roll(game, dice, &pool);
    if (!fix_cures(game, w)) return false;
    if (!fix_heal(game, &pool)) return false;
    queen_camp_party_list(game);
    queen_status_line(game);
    memcpy(game->rest, saved, sizeof saved);
    fix_needs(game, w);
    fix_second_time(game, w);
    fix_resting = true;
    ok = queen_rest(game, false, interrupted, false);
    fix_resting = false;
    if (!ok) return false;
    if (*interrupted) return true;
    if (!fix_cures(game, w)) return false;
    queen_camp_party_list(game);
    queen_status_line(game);
    memcpy(game->rest, saved, sizeof saved);
    return true;
}
