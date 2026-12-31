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

/* The scribe's pieces (part 46b). 7070:0218 (the marks cleared, forget_members' item loop, for one member) and the
 * spell items' bytes: a spell item (0x27 or 0x28) holds its spells at +0x36 to +0x38, its type at +0x28, its count
 * at +0x35 (a bundle, 0x49, has contents the port does not hold: one with a count is a stop). */
enum { SCRIBE_TYPE = 0x28, SCRIBE_COUNT = 0x35, SCRIBE_SPELLS = 0x36, SCRIBE_SPELL_BYTES = 3,
       SCRIBE_SCROLL = 0x27, SCRIBE_ITEM = 0x28, SCRIBE_BUNDLE = 0x49, SCRIBE_MARK = 0x80 };

/* An item of kind the scribe reads (7fd8:43f7: a scroll, a spell item or a bundle). */
static bool scribe_holds(const uint8_t *item)
{
    return item[SCRIBE_TYPE] == SCRIBE_SCROLL || item[SCRIBE_TYPE] == SCRIBE_ITEM ||
           item[SCRIBE_TYPE] == SCRIBE_BUNDLE;
}

/* 7070:0218 for member m: each scroll's marks (bit 7 of its +0x36 to +0x38) cleared, a bundle with contents a stop.
 * False where the run stopped. */
static bool scribe_forget_marks(cok_adventure *game, cok_character *m)
{
    for (size_t n = 0; n < m->item_count; ++n) {
        uint8_t *item = m->items[n];
        if (item[SCRIBE_TYPE] == SCRIBE_BUNDLE) {
            if (item[SCRIBE_COUNT] != 0)
                return cok_adventure_not_yet(game, "a bundle's scrolls in Scribe", "dqk 7070:0218 (a bundle's scrolls)");
            continue;
        }
        if (item[SCRIBE_TYPE] != SCRIBE_SCROLL && item[SCRIBE_TYPE] != SCRIBE_ITEM) continue;
        for (unsigned k = 0; k < SCRIBE_SPELL_BYTES; ++k) item[SCRIBE_SPELLS + k] &= 0x7f;
    }
    return true;
}

/* The member knows spell (its known bit, 1 + the bit of the 0x157 bytes). */
static bool scribe_known(const cok_character *m, unsigned spell)
{
    return (m->record[0x157 + (spell - 1) / 8] >> ((spell - 1) % 8) & 1) != 0;
}

/* 7070:0e63's walk "already scribing": each scroll in order until one has the spell marked (bit 7); each marked
 * byte equal to spell gets the bar's message ("You are already scribing that spell"), once for each byte of the
 * scroll, and the walk stops after that scroll. A bundle with contents stops; an empty one has none. False where
 * the run stopped; *already set where a scroll had the spell. */
static bool scribe_already(cok_adventure *game, cok_character *m, unsigned spell, bool *already)
{
    *already = false;
    for (size_t n = 0; n < m->item_count && !*already; ++n) {
        uint8_t *item = m->items[n];
        if (!scribe_holds(item)) continue;
        if (item[SCRIBE_TYPE] == SCRIBE_BUNDLE) {
            if (item[SCRIBE_COUNT] != 0)
                return cok_adventure_not_yet(game, "a bundle's scrolls in Scribe", "dqk 7070:0e63 (a bundle's scrolls)");
            continue;
        }
        for (unsigned k = 0; k < SCRIBE_SPELL_BYTES; ++k) {
            uint8_t b = item[SCRIBE_SPELLS + k];
            if ((b & SCRIBE_MARK) && (b & 0x7f) == spell) {
                queen_bar_message(game, "You are already scribing that spell");
                *already = true;
            }
        }
    }
    return true;
}

/* 7070:0e63's mark: the first item of any type (no test of its kind; a bundle's contents are a stop) with a spell byte
 * equal to spell gets bit 7 on that byte, and no other. False where the run stopped. */
static bool scribe_mark(cok_adventure *game, cok_character *m, unsigned spell)
{
    for (size_t n = 0; n < m->item_count; ++n) {
        uint8_t *item = m->items[n];
        if (item[SCRIBE_TYPE] == SCRIBE_BUNDLE) {
            if (item[SCRIBE_COUNT] != 0)
                return cok_adventure_not_yet(game, "a bundle's scrolls in Scribe", "dqk 7070:0e63 (a bundle's scrolls)");
            continue;
        }
        for (unsigned k = 0; k < SCRIBE_SPELL_BYTES; ++k) {
            if (item[SCRIBE_SPELLS + k] == spell) {
                item[SCRIBE_SPELLS + k] |= SCRIBE_MARK;
                return true;
            }
        }
    }
    return true;
}

/* 7070:0e63: Scribe for the selected member (the Magic menu's Scribe). The scrolls' marks for the spells are listed (mode 3:
 * Scribe chooses one, Exit leaves); a choice the member knows, or already scribes, or cannot have today, gets its
 * message; the others are marked. At "scribe these spells? " Keep keeps the marks, Exit clears them. Returns false where
 * the run stopped; a refusal is said and is not a stop. */
bool queen_magic_scribe(cok_adventure *game)
{
    cok_character *m = memo_selected(game);
    if (m == NULL) return true;
    int may = queen_magic_may(game, m, 3);
    if (may < 0) return false;
    if (may == 0) return true;
    int index = -1;
    bool nonempty = false, done = false, redraw = false;
    /* The marks already made: "scribe these spells? " first; Keep keeps them, Exit (or Escape) clears them. */
    if (queen_spell_listed(game, m, QUEEN_LIST_TO_SCRIBE)) {
        if (game->vm.abort) return false;
        redraw = true;
        int spell = queen_spell_list(game, m, QUEEN_LIST_TO_SCRIBE, QUEEN_MODE_SCRIBE_KEEP, &index, &nonempty);
        if (spell < 0) return false;
        if (spell != 0) done = true;
        else if (!scribe_forget_marks(game, m)) return false;
    }
    index = -1;
    while (!done) {
        int spell = queen_spell_list(game, m, QUEEN_LIST_SCROLLS, QUEEN_MODE_SCRIBE, &index, &nonempty);
        if (spell < 0) return false;
        if (spell == 0) {
            done = true;
            if (!nonempty) {
                cok_dark_queen_camp_say(game, m->record, "has no copyable scrolls", true);
                if (game->vm.abort) return false;
            } else {
                redraw = true;
            }
            break;
        }
        redraw = true;
        unsigned id = (unsigned)spell;
        if (scribe_known(m, id)) {
            queen_bar_message(game, "You already know that spell");
            continue;
        }
        bool already = false;
        if (!scribe_already(game, m, id, &already)) return false;
        if (already) continue;
        unsigned kind = memo_kind(game, id), level = memo_level(game, id);
        if (memo_per_day(m, kind, level) == 0) {
            queen_bar_message(game, "You can not scribe that spell.");
            continue;
        }
        if (!scribe_mark(game, m, id)) return false;
    }
    if (index != -1) {
        index = -1;
        int spell = queen_spell_list(game, m, QUEEN_LIST_TO_SCRIBE, QUEEN_MODE_SCRIBE_KEEP, &index, &nonempty);
        if (spell < 0) return false;
        if (spell == 0 && !scribe_forget_marks(game, m)) return false;
    }
    if (redraw) return queen_screen_as_it_was(game);
    return true;
}

/* The effects Display names (7070:12b6's table at DS:6524 by id): the listed ids with their names, "" where the game
 * has the id but no name (the row is still made, a blank " "). */
static const struct {
    uint8_t id;
    const char *name;
} scribe_display_names[] = {
    {0x01, "Blessed"}, {0x02, "Cursed"}, {0x04, "Dispelling Evil"}, {0x05, "Detecting Magic"},
    {0x06, "Immune to Electricity"}, {0x08, "Protected from Evil"}, {0x09, "Protected from Good"},
    {0x0a, "Resistant to Cold"}, {0x0c, "Enlarged"}, {0x0d, "Barkskin"}, {0x0e, "Friendly"},
    {0x0f, "Slow Poison"}, {0x10, "Reading Magic"}, {0x11, "Shielded"}, {0x13, "Able to Find Traps"},
    {0x14, "Fire Resistant (spell)"}, {0x15, "Silenced"}, {0x17, "Carries Spiritual Hammer"},
    {0x18, "Sees Invisible"}, {0x19, "Invisible (spell)"}, {0x1c, "Duplicated"}, {0x1d, "Weakened"},
    {0x20, ""}, {0x21, "Blind"}, {0x22, "Diseased"}, {0x23, "Confused"}, {0x24, "Accursed"},
    {0x25, "Blinking"}, {0x26, "Strengthened"}, {0x27, "Hastened"}, {0x29, "Protected from Normal Missiles"},
    {0x2a, "Slowed"}, {0x2d, "Protected from Evil, 10' Radius"}, {0x2e, "Protected from Good, 10' Radius"},
    {0x31, "Affected by Prayer"}, {0x32, "Fire Shield, Hot flames"}, {0x36, "Fire Shield, Cold flames"},
    {0x37, "POISONED"}, {0x38, "Invisible (ring)"}, {0x39, "Within Globe of Invulnerability"},
    {0x3d, "Fire Resistant (ring)"}, {0x3e, ""}, {0x3f, "In Minor Globe of Invulnerability"},
    {0x44, "Mentally Enfeebled"}, {0x45, "Invisible to Animals"}, {0x47, "Magically Highlighted"},
    {0x4a, "Wearing Magical Boots"}, {0x4b, ""}, {0x4e, "Carrying Magical Stone"},
    {0x59, "Wearing Magical Cloak"}, {0x5c, "Immune to Fear"}, {0x5d, "Immune to Fire"},
    {0x62, "Immune To Cold"}, {0x73, "vorpal weapon"}, {0x77, "Resist Fire (Druid)"}, {0x79, "Fire Touch"},
    {0x7a, "Iron Skin"}, {0x7b, "Shielded by Mind Blank"}, {0x7e, ""}, {0xac, "Diseased"},
};

/* Whether the effect id is listed by Display, and its name ("" for the nameless ones). */
static bool scribe_display_name(unsigned id, const char **name)
{
    for (size_t i = 0; i < sizeof scribe_display_names / sizeof *scribe_display_names; ++i) {
        if (scribe_display_names[i].id == id) {
            *name = scribe_display_names[i].name;
            return true;
        }
    }
    return false;
}

const char *cok_dark_queen_effect_text(uint8_t id)
{
    const char *name;
    return scribe_display_name(id, &name) && name[0] != '\0' ? name : NULL;
}

/* 7070:12b6: Display, the members' effects in the camp's full window: each member's name as a heading row, then
 * " <name>" for each of its effects in chain order whose id is listed (a nameless one is the blank " "), else " <No
 * Spell Effects>" when none is listed, then a blank row. Exit, Escape or Return leaves. Returns false where the run
 * stopped. */
bool queen_magic_display(cok_adventure *game)
{
    enum { ROWS = 0x400, TEXT = 41 };
    static char text[ROWS][TEXT];
    static const char *items[ROWS];
    static bool heading[ROWS];
    size_t n = 0;
    const cok_character_layout *L = cok_game_rules(game)->character;
    for (size_t i = 0; i < game->party.count && n + 2 < ROWS; ++i) {
        const cok_character *c = game->party.members[i];
        char name[16];
        cok_field_name(L, c->record, name);
        snprintf(text[n], TEXT, "%s", name);
        items[n] = text[n];
        heading[n] = true;
        ++n;
        size_t shown = 0;
        for (const cok_effect *e = c->effects; e != NULL && n + 2 < ROWS; e = e->next) {
            const char *what = NULL;
            if (!scribe_display_name(e->id, &what)) continue;
            snprintf(text[n], TEXT, " %s", what);
            items[n] = text[n];
            heading[n] = false;
            ++n;
            ++shown;
        }
        if (shown == 0) {
            snprintf(text[n], TEXT, " <No Spell Effects>");
            items[n] = text[n];
            heading[n] = false;
            ++n;
        }
        text[n][0] = '\0';
        items[n] = text[n];
        heading[n] = false;
        ++n;
    }
    for (size_t i = 0; i < n; ++i) cok_adventure_log(game, heading[i] ? "heading" : "item", items[i]);
    queen_full_window(game);
    static const char *const exit_bar[] = {"Exit"};
    size_t at = 0;
    int picked = queen_list_menu_rows(game, "", exit_bar, 1, items, heading, n, &at, 1, 4, 0x16, 0x26);
    if (picked < 0) return false;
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
            if (!queen_magic_scribe(game)) return false;
            break;
        case MEMO_ITEM_DISPLAY:
            if (!queen_magic_display(game)) return false;
            break;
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
