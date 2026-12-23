/* Dark Queen's camp Magic (part 46a; see queen_camp.h). Read from the disassembly: 7070:1671 (the menu),
 * 05b1 (may this member cast, memorise or scribe), 0c33 (Memorize), 073b (the table of what is left to choose),
 * 0328 (what is left of a level), 0b64 (the sort) and 01d4 (the marks dropped), with 849a:2080's list
 * (queen_spells.c). The probes' screens are in the scope's probes/shots/memo. */

#include "queen_camp.h"

#include <stdio.h>
#include <string.h>

#include "data.h"
#include "dark_queen.h"
#include "ecl.h"
#include "field.h"
#include "party.h"
#include "queen.h"
#include "queen_view.h"
#include "rules.h"
#include "rules_dark_queen_magic.h"

/* The record's bytes, as the routines read them: the status word +0x64, active +0x18b, study hours
 * +0x86, intelligence +0x7b, wisdom +0x7d, the levels from +0xa5 (the mage's is +0xa5 + 5), the deity
 * +0x19b, the order +0x19d, the spells a day +0x166 + class * 9 + level (class 0 cleric, 1 druid, 2
 * magic-user). The memorised spell bytes are the layout's COK_FIELD_MEMORIZED, 0x89 of them. */
enum {
    MEMO_STATUS = 0x64, MEMO_ACTIVE = 0x18b, MEMO_STUDY = 0x86, MEMO_INT = 0x7b, MEMO_WIS = 0x7d,
    MEMO_CLERIC = 0xa5, MEMO_MAGE = 0xaa, MEMO_DEITY = 0x19b, MEMO_ORDER = 0x19d,
    MEMO_PER_DAY = 0x166, MEMO_BYTES = 0x89, MEMO_LEVELS = 9,
    MEMO_CLASS_CLERIC = 0, MEMO_CLASS_DRUID = 1, MEMO_CLASS_MAGE = 2, MEMO_CLASS_SPECIAL = 3,
};

/* The cells of the table's values: 0x0e + 3 * (level - 1), and the rows from 0x12. */
enum { MEMO_TABLE_VALUE = 0x0e, MEMO_TABLE_ROW = 0x12 };

static uint8_t *memo_bytes(cok_adventure *game, cok_character *m)
{
    return m->record + cok_field_offset(cok_game_rules(game)->character, COK_FIELD_MEMORIZED);
}

static unsigned memo_status(const cok_character *m)
{
    return m->record[MEMO_STATUS] | m->record[MEMO_STATUS + 1] << 8;
}

/* The character the camp's menu has selected (vm.character), or NULL. */
static cok_character *memo_selected(cok_adventure *game)
{
    if (game->vm.character == NULL) return NULL;
    size_t i = cok_party_index(&game->party, game->vm.character);
    return i < game->party.count ? game->party.members[i] : NULL;
}

/* The spell's kind (the table's word at +0) and level (+2), from DS:27e9. */
static unsigned memo_kind(cok_adventure *game, unsigned id)
{
    return (unsigned)queen_spell_byte(game, id, 0) | (unsigned)queen_spell_byte(game, id, 1) << 8;
}

static unsigned memo_level(cok_adventure *game, unsigned id)
{
    return queen_spell_byte(game, id, 2);
}

/* The memorised spells (marked or not) of kind and level (the count 0328 takes off the day's). */
static int memo_count(cok_adventure *game, cok_character *m, unsigned level, unsigned kind)
{
    const uint8_t *b = memo_bytes(game, m);
    int count = 0;
    for (unsigned k = 0; k < MEMO_BYTES; ++k) {
        if (b[k] == 0) continue;
        unsigned id = b[k] & 0x7f;
        if (memo_kind(game, id) == kind && memo_level(game, id) == level) ++count;
    }
    return count;
}

/* 7070:05b1: may m do what kind says (1 cast, 2 memorise, 3 scribe). A refusal is said with its wait
 * (cannot cast in this area, or no condition, which is also when m is inactive). Returns 1 where it may,
 * 0 where refused, -1 where the keys ran out. */
int queen_magic_may(cok_adventure *game, cok_character *m, unsigned kind)
{
    const char *text = NULL;
    if (kind == 1 && cok_ecl_load_var(&game->vm, 2) > 0) {
        text = "cannot cast spells in this area";
    } else if (memo_status(m) == 1 || m->record[MEMO_ACTIVE] == 0) {
        text = kind == 1 ? "is in no condition to cast any spells"
               : kind == 2 ? "is in no condition to memorize spells"
                           : "is in no condition to scribe any scrolls";
    }
    if (text == NULL) return 1;
    cok_dark_queen_camp_say(game, m->record, text, true);
    return game->vm.abort ? -1 : 0;
}

/* The spells a day of class at level (the record's byte). */
static int memo_per_day(const cok_character *m, unsigned cls, unsigned level)
{
    return m->record[MEMO_PER_DAY + 9 * cls + level];
}

/* 7070:0328(level, class): what is left of a level to choose. Class 3 (special) with no cleric level is
 * undefined in the original (a stop). False where the run stopped; *left otherwise. */
static bool memo_left(cok_adventure *game, cok_character *m, unsigned level, unsigned cls,
                      int *left)
{
    const uint8_t *c = m->record;
    if (cls == MEMO_CLASS_SPECIAL) {
        if (c[MEMO_CLERIC] == 0) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7070:0328");
            return false;
        }
        int n = c[MEMO_DEITY] == 4 ? 3 : c[MEMO_DEITY] == 6 ? 0 : 1;
        const uint8_t *b = memo_bytes(game, m);
        for (unsigned k = 0; k < MEMO_BYTES; ++k) {
            unsigned id = b[k] & 0x7f;
            if (id == 0x39 || (id >= 0x3b && id <= 0x40)) --n;
        }
        *left = n;
        return true;
    }
    int per = memo_per_day(m, cls, level);
    int count = memo_count(game, m, level, cls);
    int n = per - (count < per ? count : per);
    if (cls == MEMO_CLASS_MAGE) {
        if (c[MEMO_INT] < 12 && level > 6) n = 0;
        if (c[MEMO_INT] < 14 && level > 7) n = 0;
        if (c[MEMO_INT] < 16 && level > 8) n = 0;
        if (c[MEMO_INT] < 18 && level > 9) n = 0;
    } else if (cls == MEMO_CLASS_CLERIC) {
        if (c[MEMO_WIS] < 17 && level > 6) n = 0;
        if (c[MEMO_WIS] < 18 && level > 7) n = 0;
    }
    *left = n;
    return true;
}

/* 7070:073b, the mage's bonus (c281): a mage (level above 0) with an order: the moon's variable 0x1f9 +
 * order, 1 gives 1 and 2 gives 2; what the mage has memorised beyond the day's spells, at each level,
 * is taken off, and below 0 it is 0. */
static int memo_bonus(cok_adventure *game, cok_character *m)
{
    const uint8_t *c = m->record;
    if (c[MEMO_MAGE] == 0 || c[MEMO_ORDER] == 0) return 0;
    unsigned moon = (unsigned)cok_ecl_load_var(&game->vm, 0x1f9 + c[MEMO_ORDER]);
    int bonus = moon == 1 ? 1 : moon == 2 ? 2 : 0;
    for (unsigned l = 1; l <= MEMO_LEVELS; ++l) {
        int over = memo_count(game, m, l, MEMO_CLASS_MAGE) - memo_per_day(m, MEMO_CLASS_MAGE, l);
        if (over > 0) bonus -= over;
    }
    return bonus < 0 ? 0 : bonus;
}

/* Whether the class has spells a day at any level. */
static bool memo_has_day(const cok_character *m, unsigned cls)
{
    for (unsigned l = 1; l <= MEMO_LEVELS; ++l)
        if (memo_per_day(m, cls, l) > 0) return true;
    return false;
}

/* 7070:073b: the table on the frame's lower half, a row for each class with spells a day, the special
 * (a cleric level and a deity other than 6) and the bonus. Each value is what is left (0328). The
 * cells are cleared first when anything is shown. *bonus is c281. True if any row was shown. */
static bool memo_table(cok_adventure *game, cok_character *m, int *bonus)
{
    const uint8_t *c = m->record;
    static const char *const names[3] = {"    Cleric :", "     Druid :", "Magic-User :"};
    *bonus = memo_bonus(game, m);
    bool special = c[MEMO_CLERIC] > 0 && c[MEMO_DEITY] != 6;
    bool any = special || *bonus > 0;
    for (unsigned cls = 0; cls < 3; ++cls) any = any || memo_has_day(m, cls);
    if (!any) return false;
    queen_camp_clear(game, 1, 0x11, 0x26, 0x16);
    int y = MEMO_TABLE_ROW;
    char text[16];
    for (unsigned cls = 0; cls < 3; ++cls) {
        if (!memo_has_day(m, cls)) continue;
        queen_camp_text(game, 1, y, names[cls], 7);
        for (unsigned l = 1; l <= MEMO_LEVELS; ++l) {
            if (memo_per_day(m, cls, l) == 0) continue;
            int left = 0;
            memo_left(game, m, l, cls, &left);
            snprintf(text, sizeof text, "%d", left);
            queen_camp_text(game, MEMO_TABLE_VALUE + 3 * ((int)l - 1), y, text, 7);
        }
        ++y;
    }
    if (special) {
        int left = 0;
        memo_left(game, m, 0, MEMO_CLASS_SPECIAL, &left);
        queen_camp_text(game, 1, y, "   Special :", 7);
        snprintf(text, sizeof text, "%d", left);
        queen_camp_text(game, MEMO_TABLE_VALUE, y, text, 7);
        ++y;
    }
    if (*bonus > 0) {
        snprintf(text, sizeof text, "%d", *bonus);
        queen_camp_text(game, 1, y, "     Bonus :", 7);
        queen_camp_text(game, MEMO_TABLE_VALUE, y, text, 7);
    }
    return true;
}

/* 7070:0b64: the memorised bytes sorted: the zeros last, and the spells by id (bit 7 off) in order; the
 * loops are the original's, so equal ids keep the order the swaps give. */
static void memo_sort(uint8_t *b)
{
    for (unsigned i = 0; i < MEMO_BYTES - 1; ++i)
        for (unsigned j = i + 1; j < MEMO_BYTES; ++j)
            if (b[i] == 0 || ((b[i] & 0x7f) > (b[j] & 0x7f) && b[j] != 0)) {
                uint8_t t = b[i];
                b[i] = b[j];
                b[j] = t;
            }
}

/* 7070:01d4: the marks dropped: every memorised byte with bit 7 is 0, and the study hours. */
static void memo_drop_marks(cok_adventure *game, cok_character *m)
{
    uint8_t *b = memo_bytes(game, m);
    for (unsigned k = 0; k < MEMO_BYTES; ++k)
        if (b[k] & 0x80) b[k] = 0;
    m->record[MEMO_STUDY] = 0;
}

/* The list kinds and modes Memorize uses (849a:2080's arguments: kind 1 the known spells, 5 the marks;
 * mode 2 the choice, 8 "spells OK?"). */
enum { MEMO_KIND_KNOWN = 1, MEMO_KIND_MARKED = 5, MEMO_MODE_CHOOSE = 2, MEMO_MODE_KEEP = 8 };

/* 7070:0c33: Memorize for the selected member. */
bool queen_magic_memorize(cok_adventure *game)
{
    cok_character *m = memo_selected(game);
    if (m == NULL) return true;
    int may = queen_magic_may(game, m, 2);
    if (may < 0) return false;
    if (may == 0) {
        if (m->record[MEMO_ACTIVE] != 0) {
            cok_dark_queen_camp_say(game, m->record, "cannot memorize any spells", true);
            if (game->vm.abort) return false;
        }
        return true;
    }
    int index = -1;
    bool nonempty = false, done = false;
    /* Marks already made: "spells OK?" first; Keep keeps them, Exit (or Escape) drops them. */
    if (queen_spell_listed(game, m, MEMO_KIND_MARKED)) {
        int spell = queen_spell_list(game, m, MEMO_KIND_MARKED, MEMO_MODE_KEEP, &index, &nonempty);
        if (spell < 0) return false;
        if (spell == 0) memo_drop_marks(game, m);
        else done = true;
    }
    index = -1;
    queen_full_window(game);
    queen_draw_frame(game, 7, 8 * 16, 0); /* 20b2:02e1: the window and the divider */
    while (!done) {
        int bonus = 0;
        if (!memo_table(game, m, &bonus)) {
            cok_dark_queen_camp_say(game, m->record, "cannot memorize any spells", true);
            if (game->vm.abort) return false;
            break;
        }
        int spell = queen_spell_list(game, m, MEMO_KIND_KNOWN, MEMO_MODE_CHOOSE, &index, &nonempty);
        if (spell < 0) return false;
        if (spell == 0) break;
        unsigned level = memo_level(game, (unsigned)spell), cls = memo_kind(game, (unsigned)spell);
        int left = 0;
        if (!memo_left(game, m, level, cls, &left)) return false;
        if (left > 0 || (cls == MEMO_CLASS_MAGE && bonus > 0)) {
            uint8_t *b = memo_bytes(game, m);
            unsigned k = 0;
            while (k < MEMO_BYTES && b[k] != 0) ++k;
            if (k == MEMO_BYTES) { /* 0db6 looks on for a 0 in the known spells' bits, and writes there */
                cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7070:0db6 (0x89 spells memorised)");
                return false;
            }
            b[k] = (uint8_t)(spell | 0x80);
            memo_sort(b);
        }
    }
    if (index != -1) {
        index = -1;
        int spell = queen_spell_list(game, m, MEMO_KIND_MARKED, MEMO_MODE_KEEP, &index, &nonempty);
        if (spell < 0) return false;
        if (nonempty && spell == 0) memo_drop_marks(game, m);
    }
    return queen_screen_as_it_was(game);
}

/* The Magic menu's items: 7070:1671's bar "Cast Memorize Scribe Display Rest Exit". */
enum { MEMO_ITEM_CAST, MEMO_ITEM_MEMORIZE, MEMO_ITEM_SCRIBE, MEMO_ITEM_DISPLAY, MEMO_ITEM_REST,
       MEMO_ITEM_EXIT, MEMO_ITEMS };
static const char *const memo_words[MEMO_ITEMS] = {"Cast", "Memorize", "Scribe", "Display", "Rest",
                                                   "Exit"};

/* 7070:1671: the Magic menu in the camp. Rest is left out where var 0x2b is 1 and 0x2c at least 0x64,
 * as the camp's menu leaves it. Escape and Exit leave it; a filtered key goes to the member's keys.
 * Cast is queen_cast_menu (46c); Scribe and Display stop; Memorize is queen_magic_memorize; Rest is queen_camp_rest. */
bool queen_magic_menu(cok_adventure *game, bool *interrupted)
{
    cok_ecl *vm = &game->vm;
    *interrupted = false;
    bool rest_off = cok_ecl_load_var(vm, 0x2b) == 1 && cok_ecl_load_var(vm, 0x2c) >= 0x64;
    for (;;) {
        const char *shown[MEMO_ITEMS];
        int index[MEMO_ITEMS];
        size_t n = 0;
        char line[96] = "";
        for (int k = 0; k < MEMO_ITEMS; ++k) {
            if (k == MEMO_ITEM_REST && rest_off) continue;
            index[n] = k;
            shown[n++] = memo_words[k];
            size_t used = strlen(line);
            snprintf(line + used, sizeof line - used, "%s%s", used > 0 ? " " : "", memo_words[k]);
        }
        cok_adventure_log(game, "menu", line);
        int choice = queen_camp_bar_menu(game, "", shown, n);
        if (choice < 0) return false;
        /* A filtered key other than Escape (Up, Down, Home, End, Alt+a letter) picks a member. */
        if (choice >= 0x80) {
            queen_member_key(game, choice);
            continue;
        }
        int k = choice == 0x1b ? MEMO_ITEM_EXIT : choice < (int)n ? index[choice] : -1;
        if (k < 0) continue;
        char text[16];
        snprintf(text, sizeof text, "%d", k);
        cok_adventure_log(game, "choice", text);
        switch (k) {
        case MEMO_ITEM_CAST:
            if (!queen_cast_menu(game)) return false;
            break;
        case MEMO_ITEM_MEMORIZE:
            if (!queen_magic_memorize(game)) return false;
            break;
        case MEMO_ITEM_SCRIBE:
            return cok_adventure_not_yet(game, "Scribe in the adventure's camp", "dqk 7070:0e63");
        case MEMO_ITEM_DISPLAY:
            return cok_adventure_not_yet(game, "Display in the adventure's camp", "dqk 7070:12b6");
        case MEMO_ITEM_REST:
            if (!queen_camp_rest(game, interrupted)) return false;
            break;
        case MEMO_ITEM_EXIT:
            return true;
        default:
            break;
        }
        if (*interrupted) return true; /* an interrupted rest ends the menu */
    }
}

bool queen_magic_left(cok_adventure *game, cok_character *m, unsigned level, unsigned cls, int *left)
{
    return memo_left(game, m, level, cls, left);
}

int queen_magic_bonus(cok_adventure *game, cok_character *m)
{
    return memo_bonus(game, m);
}

bool queen_magic_table(cok_adventure *game, cok_character *m, int *bonus)
{
    return memo_table(game, m, bonus);
}

void queen_magic_sort(cok_adventure *game, cok_character *m)
{
    memo_sort(memo_bytes(game, m));
}
