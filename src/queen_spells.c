#include "queen.h"

#include "data.h"
#include "field.h"
#include "party.h"
#include "queen_view.h"
#include "rules_dark_queen_magic.h"

#include <stdio.h>
#include <string.h>

/* The spell picker of Dark Queen's Cast (849a:2080 for kind 0 in mode 1): the memorised spells
 * the character may cast (849a:0b39 with 05cc, 849a:0031), in a list by level with a heading
 * before each level (849a:0b39's tail), under the menu "Choose Spell:" (849a:019c). Cast
 * (52db:2543, queen_cast.c's queen_cast_command) is the picker's one caller in a battle. */

enum {
    SPELL_BYTES = 0x89,       /* +0xce to +0x156: the memorised spell bytes (0b39's k 0-0x88) */
    SPELL_TABLE = 0x27e9,     /* DS:27e9: the spells, 0x16 bytes each by id */
    SPELL_RECORD = 0x16,
    CLASS_LEVELS = 0xa5,      /* +0xa5 + class: the levels (177e:2234) */
    WISDOM = 0x7d,
    INTELLIGENCE = 0x7b,
    RACE = 0x58,              /* a word: 6 is a human */
    ARMOUR = 2,               /* slot 2 (+0x14): the armour readied */
    MODE_BATTLE = 5,
    MENU_ROWS = 2 * SPELL_BYTES, /* spell rows and the headings among them */
};

/* The spell table's kind (a word at +0) and level (the byte at +2) of spell id. */
static unsigned spell_kind(const cok_rules *rules, unsigned id)
{
    long at = SPELL_TABLE + (long)id * SPELL_RECORD;
    return (unsigned)cok_data_held(rules->data, at) |
           (unsigned)cok_data_held(rules->data, at + 1) << 8;
}

static unsigned spell_level(const cok_rules *rules, unsigned id)
{
    return cok_data_held(rules->data, SPELL_TABLE + (long)id * SPELL_RECORD + 2);
}

/* 849a:0031's kind 2 (the mage's): intelligence above 8, then the class 5 level above 0 unless the
 * human with armour is in the battle (mode 5) at class 4 8 or less; class 4 above 8; with the
 * scroll flag, class 6 above 10. */
static bool kind_two(const cok_adventure *game, const cok_character *character, bool scroll)
{
    const uint8_t *c = character->record;
    if (c[INTELLIGENCE] <= 8) return false;
    if (c[CLASS_LEVELS + 5] > 0) {
        bool exempt = (c[RACE] | c[RACE + 1] << 8) == 6 && character->slots[ARMOUR] != 0 &&
                      c[CLASS_LEVELS + 4] <= 8 && game->vm.mode == MODE_BATTLE;
        if (!exempt) return true;
    }
    if (c[CLASS_LEVELS + 4] > 8) return true;
    return scroll && c[CLASS_LEVELS + 6] > 10;
}

bool queen_spell_usable(cok_adventure *game, const cok_character *character, uint8_t spell,
                        bool scroll)
{
    const uint8_t *c = character->record;
    const cok_rules *rules = cok_game_rules(game);
    unsigned id = spell & 0x7f;
    unsigned kind = spell_kind(rules, id);
    /* Class levels are bytes compared unsigned: a level of 0x80 or more is large. */
    switch (kind) {
    case 0: case 3:
        return c[WISDOM] > 8 && (c[CLASS_LEVELS] > 0 || c[CLASS_LEVELS + 1] > 5 ||
                                 c[CLASS_LEVELS + 3] > 8);
    case 1:
        return c[WISDOM] > 8 && c[CLASS_LEVELS + 4] > 7;
    case 2:
        return kind_two(game, character, scroll);
    default:
        return false; /* kind 4 and above: no class may use it here */
    }
}

/* A memorised spell in a list (05cc's row): the spell's id (bit 7 off) and how many are memorised. */
typedef struct {
    uint8_t spell;
    uint8_t count;
    uint8_t marked; /* the lead " *": a marked byte (bit 7), or a mark list's row */
} spell_row;

/* 849a:05cc: the sorted insert. The spell goes before the first spell of a higher level, after
 * the spells of its own level, and the same spell adds one to its count. */
static void add_spell(const cok_rules *rules, spell_row *rows, size_t *n, uint8_t spell, uint8_t marked)
{
    unsigned level = spell_level(rules, spell);
    size_t at = 0;
    while (at < *n && spell_level(rules, rows[at].spell) <= level && rows[at].spell != spell)
        ++at;
    if (at < *n && rows[at].spell == spell) {
        rows[at].count++;
        return;
    }
    memmove(rows + at + 1, rows + at, (*n - at) * sizeof *rows);
    rows[at].spell = spell;
    rows[at].count = 1;
    rows[at].marked = marked;
    ++*n;
}

/* The list kinds (849a:2080's first argument): 0 the memorised spells that may be cast (kind 0
 * of 0b39), 5 the marked ones (kind 5: the bytes with bit 7), 1 the known spells (the grimoire,
 * kind 1 of 0b39). */
enum { MEMO_LIST_MEMORIZED = 0, MEMO_LIST_KNOWN = 1, MEMO_LIST_MARKED = 5 };
/* The modes (849a:2080's second argument): 0 View's Spells, 1 the battle's Cast, 2 Memorize's
 * choice, 5 the marks' list with none, 8 "spells OK?". */
enum { MEMO_MODE_VIEW = 0, MEMO_MODE_CAST = 1, MEMO_MODE_CHOOSE = 2, MEMO_MODE_NONE = 5, MEMO_MODE_KEEP = 8 };
enum { MEMO_KNOWN_BITS = 0x157, MEMO_KNOWN_LAST = 0x7e, MEMO_CLASS_SPECIAL = 3, SPELLS_A_DAY = 0x166, MAGIC_ORDER = 0x19d };

/* 849a:0b39: whether the spell is known (the bit of id - 1 in the known bits, DS:68bc). */
static bool memo_known(const cok_character *character, unsigned id)
{
    return (character->record[MEMO_KNOWN_BITS + (id - 1) / 8] >> ((id - 1) % 8) & 1) != 0;
}

/* Whether the spell is memorised, marked or not, in the memorised bytes m (0x89 of them). */
static bool memo_memorised(const uint8_t *m, unsigned id)
{
    for (unsigned k = 0; k < SPELL_BYTES; ++k)
        if (m[k] != 0 && (m[k] & 0x7f) == id) return true;
    return false;
}

/* 849a:0a4a's scroll rows (part 46b; kinds 3 and 6), with 08cb (one scroll) and 03e6 (the row). The scrolls
 * are the member's items in order: a spell item (type 0x27, 0x28 or 0x49) of the order's bit (order 1: 0x20 in
 * +0x33, order 2: 0x10; any other order has none). A bundle (0x49) walks its contents, which the port does not
 * hold: one with a count is a stop, an empty one has none. Each scroll (08cb), with the cleric's scrolls (slot
 * 0x0c of the item type table) skipped: the bits 0-2 of +0x33 are cleared where the member holds effect 0x10 (Read
 * Magic) or has a cleric level and the slot is 0x0c (the scroll is read for good); a scroll whose bits 0-2 stay
 * set is hidden. Its bytes +0x36 to +0x38 go to the rows where queen_spell_usable allows them: marked (kind 6)
 * above 0x80, else above 0 (a marked byte too, with its low 7 bits and " *"). The rows are in order, with no
 * sorting and no count (03e6). Returns false where the run stopped. */
enum { SCROLL_KIND = 0x28, SCROLL_FLAGS = 0x33, SCROLL_COUNT = 0x35, SCROLL_SPELLS = 0x36, SCROLL_SPELL_BYTES = 3,
       SCROLL_BUNDLE = 0x49, SCROLL_SPELL_SCROLL = 0x27, SCROLL_SPELL_ITEM = 0x28, SCROLL_CLERIC_SLOT = 0x0c,
       SCROLL_READ_MAGIC = 0x10, SCROLL_ORDER_ONE = 0x20, SCROLL_ORDER_TWO = 0x10, SCROLL_READ_BITS = 0x07,
       SCROLL_ORDER = 0x19d, SCROLL_ORDER_ONE_KEY = 1, SCROLL_ORDER_TWO_KEY = 2 };

/* The item type table's slot (byte 0 of its 16-byte row, DS:ae3e + 16 * type) for an item's type. Types past the
 * table (COK_ITEM_TYPES) read 0 here: the DQK items have none. */
static unsigned scroll_slot(const cok_adventure *game, uint8_t kind)
{
    return kind < COK_ITEM_TYPES ? game->item_types.type[kind][0] : 0;
}

/* 08cb's rows for one scroll (item) of the member: marked is the kind's (kind 6 marked). by_scroll is 08cb's
 * first test's argument: 1 (kinds 3 and 6) skips a cleric's scroll, 0 (kind 2, one scroll's list) does not. */
static void scroll_rows(cok_adventure *game, cok_character *character, uint8_t *item, bool marked, bool by_scroll,
                        spell_row *rows, size_t *n)
{
    unsigned slot = scroll_slot(game, item[SCROLL_KIND]);
    /* 08cb's first test: a cleric's scroll (by scroll) is skipped. */
    if (by_scroll && slot == SCROLL_CLERIC_SLOT) return;
    bool read = cok_character_find_effect(character, SCROLL_READ_MAGIC) != NULL ||
                (character->record[CLASS_LEVELS] > 0 && slot == SCROLL_CLERIC_SLOT);
    if (read) item[SCROLL_FLAGS] &= (uint8_t)~SCROLL_READ_BITS;
    if ((item[SCROLL_FLAGS] & SCROLL_READ_BITS) != 0) return; /* hidden */
    for (unsigned k = 0; k < SCROLL_SPELL_BYTES; ++k) {
        uint8_t b = item[SCROLL_SPELLS + k];
        bool listed = marked ? b > 0x80 : b > 0;
        if (!listed || !queen_spell_usable(game, character, b, true)) continue;
        if (*n >= SPELL_BYTES) return; /* 3 bytes a scroll, a member's scrolls: the row table is this big */
        rows[*n].spell = (uint8_t)(b & 0x7f);
        rows[*n].count = 0;
        rows[*n].marked = (uint8_t)(b & 0x80);
        ++*n;
    }
}

/* 0a4a(marked, by scroll 1) for the selected member; see above. */
static bool scroll_list(cok_adventure *game, cok_character *character, bool marked, spell_row *rows, size_t *n)
{
    *n = 0;
    unsigned order = character->record[SCROLL_ORDER];
    for (size_t i = 0; i < character->item_count; ++i) {
        uint8_t *item = character->items[i];
        unsigned kind = item[SCROLL_KIND];
        if (kind != SCROLL_SPELL_SCROLL && kind != SCROLL_SPELL_ITEM && kind != SCROLL_BUNDLE) continue;
        bool wanted = (order == SCROLL_ORDER_ONE_KEY && (item[SCROLL_FLAGS] & SCROLL_ORDER_ONE) != 0) ||
                      (order == SCROLL_ORDER_TWO_KEY && (item[SCROLL_FLAGS] & SCROLL_ORDER_TWO) != 0);
        if (!wanted) continue;
        if (kind == SCROLL_BUNDLE) {
            if (item[SCROLL_COUNT] != 0)
                return cok_adventure_not_yet(game, "a bundle's scrolls in the scribe's list",
                                             "dqk 849a:0a4a (a bundle's scrolls)");
            continue; /* an empty bundle holds no scroll */
        }
        scroll_rows(game, character, item, marked, true, rows, n);
    }
    return true;
}

/* 849a:2080 kind 2 (part 50a): the spells on one scroll, item, for Use an item (queen_scroll_pick). Its rows are 08cb's
 * with by scroll 0 (a cleric's scroll is listed), marked bytes too (" *"), and no test of the order. */
static bool use_scroll_rows(cok_adventure *game, cok_character *character, uint8_t *item, spell_row *rows, size_t *n)
{
    *n = 0;
    scroll_rows(game, character, item, false, false, rows, n);
    return true;
}

/* 849a:0b39: the rows of a list of kind (see the list kinds): the memorised bytes without bit 7 (kind 0) or
 * with it (kind 5), those queen_spell_usable allows; the known spells, usable and not refused by 849a:200f (a
 * class 3 spell already memorised, marked or not, is left out); or the scroll rows (kinds 3 and 6). Each memorised
 * or known row is added through add_spell, so the rows are sorted by level with a count above one for the same
 * spell. False where the run stopped. */
static bool memo_rows(cok_adventure *game, cok_character *character, int kind, uint8_t *item, spell_row *rows,
                      size_t *n)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    uint8_t *m = character->record + cok_field_offset(L, COK_FIELD_MEMORIZED);
    *n = 0;
    if (kind == QUEEN_LIST_SCROLLS || kind == QUEEN_LIST_TO_SCRIBE)
        return scroll_list(game, character, kind == QUEEN_LIST_TO_SCRIBE, rows, n);
    if (kind == QUEEN_LIST_SCROLL) return use_scroll_rows(game, character, item, rows, n);
    if (kind == QUEEN_LIST_TO_CHOOSE) {
        /* 849a:0cf9 (part 48a, the training's new spell): list 2 for order 1, else list 3; the levels with spells a
         * day in list 2 (+0x166 + 2 * 9 + level), each level's ids from DS:16ce (a 0 ends a level), those not known.
         * No test of the class, wisdom or intelligence. */
        unsigned list = character->record[MAGIC_ORDER] == 1 ? 2 : 3;
        for (unsigned l = 1; l <= 9; ++l) {
            if (character->record[SPELLS_A_DAY + 2 * 9 + l] == 0) continue;
            for (unsigned k = 0; k < 10; ++k) {
                unsigned id = cok_data_held(rules->data, 0x16ce + (long)(list - 1) * 0x5a + (long)(l - 1) * 10 + k);
                if (id == 0) break;
                if (!memo_known(character, id)) add_spell(rules, rows, n, (uint8_t)id, 0);
            }
        }
        return true;
    }
    if (kind == MEMO_LIST_KNOWN) {
        for (unsigned id = 1; id <= MEMO_KNOWN_LAST; ++id) {
            if (!memo_known(character, id)) continue;
            if (!queen_spell_usable(game, character, (uint8_t)id, false)) continue;
            if (spell_kind(rules, id) == MEMO_CLASS_SPECIAL && memo_memorised(m, id)) continue; /* 200f */
            add_spell(rules, rows, n, (uint8_t)id, 0);
        }
        return true;
    }
    for (unsigned k = 0; k < SPELL_BYTES; ++k) {
        uint8_t b = m[k];
        if (b == 0 || (b >= 0x80) != (kind == MEMO_LIST_MARKED)) continue;
        if (queen_spell_usable(game, character, b, false))
            add_spell(rules, rows, n, b & 0x7f, kind == MEMO_LIST_MARKED ? 1 : 0);
    }
    return true;
}

bool queen_spell_listed(cok_adventure *game, const cok_character *character, int kind)
{
    spell_row rows[SPELL_BYTES];
    size_t n = 0;
    if (!memo_rows(game, (cok_character *)character, kind, NULL, rows, &n)) return false;
    return n > 0;
}

/* The menu's rows: a heading before the first spell and before each spell whose level is above
 * the one before it (849a:0b39's tail), the spell's name after lead (a TAB, or " *" for the marks),
 * and " (n)" for n above one. Returns the number of rows. */
static size_t menu_rows(const cok_rules *rules, const spell_row *rows, size_t n, const char **items,
                        char (*text)[64], bool *heading, uint8_t *spells, bool scroll)
{
    size_t m = 0;
    unsigned prev = 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned level = spell_level(rules, rows[i].spell);
        /* 03e6 (the scroll rows) heads a level wherever it differs from the row before, the first included. */
        bool head = scroll ? level != prev : (i == 0 || level > prev);
        if (head) {
            items[m] = level < 10 ? cok_dark_queen_spell_levels[level] : "";
            heading[m] = true;
            spells[m++] = 0;
        }
        /* the names table starts at id 1 */
        snprintf(text[i], sizeof text[i], "%s%s", rows[i].marked ? " *" : "\t",
                 cok_dark_queen_spell_names[rows[i].spell - 1]);
        if (rows[i].count > 1) {
            size_t used = strlen(text[i]);
            snprintf(text[i] + used, sizeof text[i] - used, " (%u)", rows[i].count);
        }
        items[m] = text[i];
        heading[m] = false;
        spells[m++] = rows[i].spell;
        prev = level;
    }
    return m;
}

/* The heading after "Spells " in the title (849a:2080's table by kind). */
static const char *memo_heading(int kind)
{
    switch (kind) {
    case MEMO_LIST_KNOWN: return "in Grimoire";
    case MEMO_LIST_MARKED: return "to Memorize";
    case QUEEN_LIST_SCROLL: return "on Scroll";
    case QUEEN_LIST_SCROLLS: return "on Scrolls";
    case QUEEN_LIST_TO_SCRIBE: return "to Scribe";
    case QUEEN_LIST_TO_CHOOSE: return "to Choose";
    default: return "in Memory";
    }
}

static int spell_list(cok_adventure *game, cok_character *character, int kind, int mode, int *index,
                      bool *nonempty, uint8_t *item)
{
    *nonempty = false;
    bool kind_ok = kind == MEMO_LIST_MEMORIZED || kind == MEMO_LIST_KNOWN || kind == MEMO_LIST_MARKED ||
                   kind == QUEEN_LIST_SCROLLS || kind == QUEEN_LIST_TO_SCRIBE || kind == QUEEN_LIST_TO_CHOOSE ||
                   (kind == QUEEN_LIST_SCROLL && item != NULL);
    bool mode_ok = mode == MEMO_MODE_VIEW || mode == MEMO_MODE_CAST || mode == MEMO_MODE_CHOOSE ||
                   mode == MEMO_MODE_NONE || mode == MEMO_MODE_KEEP || mode == QUEEN_MODE_SCRIBE ||
                   mode == QUEEN_MODE_SCRIBE_KEEP || mode == QUEEN_MODE_LEARN;
    if (!kind_ok || !mode_ok) {
        char what[64];
        snprintf(what, sizeof what, "a spell list (kind %d, mode %d)", kind, mode);
        cok_adventure_not_yet(game, what, "dqk 849a:2080");
        return -1;
    }
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    spell_row rows[SPELL_BYTES];
    size_t n = 0;
    if (!memo_rows(game, character, kind, item, rows, &n)) return -1;
    if (n == 0) return 0; /* 2080's *nonempty 0: nothing drawn */
    *nonempty = true;
    /* 2080: the window when the list starts (index below 0) or is the battle's Cast; in a battle the
     * full window, else the title window, but none in mode 2 (the caller drew it). */
    if (*index < 0 || mode == MEMO_MODE_CAST) {
        if (game->vm.mode == MODE_BATTLE) queen_full_window(game);
        else if (mode != MEMO_MODE_CHOOSE) queen_title_window(game);
    }
    /* The name with "'s" and the heading, on row 1 (177e:1697 and 1df9:04f3). */
    queen_name_line(game, character, 1, 1, true);
    char name[17];
    cok_field_name(L, character->record, name);
    char title[32];
    snprintf(title, sizeof title, "Spells %s", memo_heading(kind));
    queen_say(game, (int)strlen(name) + 4, 1, title, 7);

    char text[SPELL_BYTES][64];
    const char *items[MENU_ROWS];
    bool heading[MENU_ROWS];
    uint8_t spells[MENU_ROWS];
    bool scroll = kind == QUEEN_LIST_SCROLLS || kind == QUEEN_LIST_TO_SCRIBE || kind == QUEEN_LIST_SCROLL;
    size_t count = menu_rows(rules, rows, n, items, text, heading, spells, scroll);
    for (size_t i = 0; i < count; ++i)
        cok_adventure_log(game, heading[i] ? "heading" : "item", items[i]);

    static const char *const cast_bar[] = {"Cast", "Exit"};
    static const char *const memorize_bar[] = {"Memorize", "Exit"};
    static const char *const keep_bar[] = {"Keep", "Exit"};
    static const char *const scribe_bar[] = {"Scribe", "Exit"};
    static const char *const learn_bar[] = {"Learn", "Exit"};
    static const char *const exit_bar[] = {"Exit"};
    const char *prompt = "";
    const char *const *bar = exit_bar;
    size_t bar_count = 1;
    int last = 0x16;
    switch (mode) {
    case MEMO_MODE_CAST: prompt = "Choose Spell:"; bar = cast_bar; bar_count = 2; break;
    case MEMO_MODE_CHOOSE:
        prompt = "Choose Spell:"; bar = memorize_bar; bar_count = 2; last = 0x0f;
        break;
    case MEMO_MODE_KEEP: prompt = "spells OK? "; bar = keep_bar; bar_count = 2; break;
    case QUEEN_MODE_SCRIBE: prompt = "Choose Spell:"; bar = scribe_bar; bar_count = 2; break;
    case QUEEN_MODE_SCRIBE_KEEP: prompt = "scribe these spells? "; bar = keep_bar; bar_count = 2; break;
    case QUEEN_MODE_LEARN: prompt = "Choose Spell:"; bar = learn_bar; bar_count = 2; break;
    default: break;
    }
    size_t at = *index < 0 ? 0 : (size_t)*index;
    int picked = queen_list_menu_rows(game, prompt, bar, bar_count, items, heading, count, &at, 1,
                                      5, last, 0x26);
    *index = (int)at;
    if (picked < 0) return -1;
    if (picked != 0) return 0; /* the second button, or Escape (0x1b) */
    return spells[at];
}

int queen_spell_list(cok_adventure *game, cok_character *character, int kind, int mode, int *index,
                     bool *nonempty)
{
    return spell_list(game, character, kind, mode, index, nonempty, NULL);
}

int queen_scroll_pick(cok_adventure *game, cok_character *c, uint8_t *item)
{
    int index = -1;
    bool nonempty = false;
    return spell_list(game, c, QUEEN_LIST_SCROLL, MEMO_MODE_CAST, &index, &nonempty, item);
}

int queen_spell_pick(cok_adventure *game, cok_character *character, int mode)
{
    int index = -1;
    bool nonempty = false;
    return queen_spell_list(game, character, MEMO_LIST_MEMORIZED, mode, &index, &nonempty);
}

/* View's Spells (86b8:0d24): the memorised spells' list in mode 0 from a fresh index, then the
 * sheet drawn again; nothing memorised draws nothing. False where the run stopped. */
bool queen_view_spells(cok_adventure *game, cok_character *character)
{
    int index = -1;
    bool nonempty = false;
    if (queen_spell_list(game, character, MEMO_LIST_MEMORIZED, MEMO_MODE_VIEW, &index, &nonempty) < 0)
        return false;
    return !nonempty || queen_sheet(game, character);
}
