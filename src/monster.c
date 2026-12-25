#include "monster.h"

#include "arena.h"
#include "camp.h"
#include "dark_queen.h"
#include "effect.h"
#include "items.h"
#include "round.h"
#include "screen.h"
#include "shop.h"
#include "treasure.h"
#include "vga.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void log_text(cok_adventure *game, const char *kind, const char *text)
{
    cok_adventure_log(game, kind, text);
}

static void name_of(const cok_character_layout *L, const uint8_t *c, char out[16])
{
    cok_field_name(L, c, out);
}

/* The file's number as Str(DS:5782) with a width of 1 makes it: its first
 * digit (the rules' file_digit). */
static char file_digit(const cok_adventure *game)
{
    return cok_game_rules(game)->archives.file_digit(game->vm.file);
}

void cok_pool_free(cok_pool *pool)
{
    free(pool->items);
    memset(pool, 0, sizeof *pool);
}

void cok_monster_reset(cok_adventure *game)
{
    game->icon_slot = 8;
    game->sprite_loaded = game->closeup_shown = false;
}

/* LOAD MONSTER. */

/* Read MON<file><kind>.DAX record id; NULL with *size 0 when the record is
 * missing, or for SPC and ITM the file (DS:5884 set). A missing CHA file
 * makes the original ask for the disk and wait: that fails the run. */
static bool monster_part(cok_adventure *game, const char *kind, uint8_t id, uint8_t **data,
                         size_t *size)
{
    char name[16];
    snprintf(name, sizeof name, "%s%c%s", cok_game_rules(game)->archives.monster, file_digit(game),
             kind);
    bool no_file;
    *size = 0;
    *data = cok_adventure_find_record(game, name, id, size, &no_file);
    if (*data != NULL || !no_file ||
        strcmp(kind, cok_game_rules(game)->archives.monster_record) != 0)
        return true;
    cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "%s", game->error);
    return false;
}

/* A monster from a library of whole monsters (dqk 604b:257c, with its
 * second argument 0: the items from the shared pool): record id, a
 * big-endian size, then PackBits of that many bytes (into a buffer of
 * 0x269 on the original's stack): the record (the layout's size), a count
 * of effects and of items (the item count's), the effects of 5 bytes (a
 * 9-byte effect's without its next pointer), the items of the item
 * record's file_size; the pointers cleared, the usable classes made again from the classes
 * with levels. */
static bool library_monster(cok_adventure *game, uint8_t id, cok_character *m)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    const cok_rules_item_record *I = &rules->item_record;
    const char *name = rules->archives.monster_library;
    size_t size;
    bool no_file;
    uint8_t *data = cok_adventure_find_record(game, name, id, &size, &no_file);
    if (data == NULL) {
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "%s", game->error);
        return false;
    }
    enum { BUFFER = 0x269 };
    uint8_t out[BUFFER] = {0};
    size_t need = size >= 2 ? (size_t)(data[0] << 8 | data[1]) : 0;
    bool fits = need >= (size_t)L->size + 2 && need <= BUFFER;
    size_t got = fits ? cok_vga_unpack(data + 2, size - 2, out, need) : 0;
    free(data);
    size_t effects = out[L->size], items = out[L->size + 1],
           end = L->size + 2 + effects * 5 + items * I->file_size;
    if (!fits || got < need || end > need) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED,
                           "%s record %u unpacks to %zu bytes of %zu, its monster's %zu "
                           "(604b:257c's buffer 0x269)",
                           name, id, got, need, end);
        return false;
    }
    memcpy(m->record, out, L->size);
    cok_field_set8(L, m->record, COK_FIELD_ITEM_COUNT, (uint8_t)items);
    const uint8_t *p = out + L->size + 2;
    for (size_t i = 0; i < effects; ++i, p += 5)
        if (cok_character_add_effect(m, p[0], (uint16_t)(p[1] | p[2] << 8), p[3], p[4] != 0) ==
            NULL) {
            cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
            return false;
        }
    for (size_t i = 0; i < items; ++i, p += I->file_size) {
        uint8_t item[COK_ITEM_SIZE] = {0};
        memcpy(item + I->file_at, p, I->file_size);
        if (!cok_character_insert_item(m, m->item_count, item)) {
            cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
            return false;
        }
    }
    for (int f = 0; f < COK_FIELD_COUNT; ++f)
        if (cok_field_present(L, (cok_field)f) && L->field[f].pointer)
            memset(m->record + cok_field_offset(L, (cok_field)f), 0,
                   cok_field_size(L, (cok_field)f));
    uint8_t usable = 0;
    for (size_t k = 0; k < cok_field_count(L, COK_FIELD_CLASS_LEVEL); ++k)
        if (cok_field_u8_at(L, m->record, COK_FIELD_CLASS_LEVEL, k) > 0)
            usable = (uint8_t)(usable + rules->characters.class_usable[k]);
    cok_field_set8(L, m->record, COK_FIELD_USABLE_CLASSES, usable);
    return true;
}

bool cok_monster_read(cok_adventure *game, uint8_t id, cok_character *m)
{
    memset(m, 0, sizeof *m);
    if (cok_game_rules(game)->archives.monster_library != NULL) {
        if (library_monster(game, id, m)) return true;
        cok_character_free(m);
        return false;
    }
    const cok_rules_archives *a = &cok_game_rules(game)->archives;
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *data;
    size_t size;
    if (!monster_part(game, a->monster_record, id, &data, &size)) return false;
    if (size == 0) {
        free(data);
        log_text(game, "print", "Unable to load monster");
        cok_adventure_prompt_key(game, "Unable to load monster");
        log_text(game, "quit", "to DOS");
        cok_adventure_quit(game);
        return false;
    }
    if (size < L->file_size) {
        free(data);
        cok_adventure_fail(game, COK_ECL_UNDEFINED,
                           "%s%c%s record %u has %zu bytes; 4b6d:161b copies %u, past it",
                           a->monster, file_digit(game), a->monster_record, id, size,
                           (unsigned)L->file_size);
        return false;
    }
    memcpy(m->record, data, L->file_size);
    free(data);
    /* The far pointers the port does not keep: the items, the effects, the
     * next record and the combat record (the readied items' are kept); and
     * the spells' block's (dkk 46b2:19a2). */
    static const cok_field pointers[] = {COK_FIELD_ITEMS, COK_FIELD_EFFECTS, COK_FIELD_NEXT,
                                         COK_FIELD_COMBAT};
    for (size_t i = 0; i < sizeof pointers / sizeof *pointers; ++i)
        memset(m->record + cok_field_offset(L, pointers[i]), 0, cok_field_size(L, pointers[i]));
    if (L->spells_size != 0) cok_field_set_spells(L, m->record, false);
    /* A game that keeps the spells apart (dkk 46b2:19a2): the monster's
     * spells' block, the record of its id in MON1WIZ if it has one, moved
     * whole (0xdc bytes; the port takes what there is, the rest 0). */
    if (a->monster_spells != NULL) {
        if (!monster_part(game, a->monster_spells, id, &data, &size)) return false;
        if (size > 0) {
            cok_field_set_spells(L, m->record, true);
            memcpy(m->record + L->spells_offset, data,
                   size < L->spells_size ? size : L->spells_size);
        }
        free(data);
    }
    if (!monster_part(game, a->monster_effects, id, &data, &size)) return false;
    if (size % COK_EFFECT_SIZE != 0) {
        free(data);
        cok_adventure_fail(game, COK_ECL_UNDEFINED,
                           "%s%c%s record %u is not whole effects; 4b6d:161b reads past it",
                           a->monster, file_digit(game), a->monster_effects, id);
        return false;
    }
    bool ok = true;
    for (size_t at = 0; at < size && ok; at += COK_EFFECT_SIZE) {
        const uint8_t *e = data + at;
        ok = cok_character_add_effect(m, e[0], (uint16_t)(e[1] | e[2] << 8), e[3], e[4] != 0) !=
             NULL;
    }
    free(data);
    if (ok && !monster_part(game, a->monster_items, id, &data, &size)) return false;
    if (ok && size % COK_ITEM_SIZE != 0) {
        free(data);
        cok_adventure_fail(game, COK_ECL_UNDEFINED,
                           "%s%c%s record %u is not whole items; 4b6d:161b reads past it",
                           a->monster, file_digit(game), a->monster_items, id);
        return false;
    }
    if (ok && size > 0) {
        m->items = (uint8_t (*)[COK_ITEM_SIZE])(void *)data;
        m->item_count = size / COK_ITEM_SIZE;
    } else if (ok) {
        free(data);
    }
    if (!ok) cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
    else cok_adventure_flush(game); /* 4b6d:18ec */
    return ok;
}

/* A copy of the first record: the same bytes, its items and effects in the
 * reverse order, as each is put first in the copy's lists. */
static cok_character *copy_monster(const cok_character *first)
{
    cok_character *copy = calloc(1, sizeof *copy);
    if (copy == NULL) return NULL;
    memcpy(copy->record, first->record, sizeof copy->record);
    if (first->item_count > 0) {
        copy->items = malloc(first->item_count * sizeof *copy->items);
        if (copy->items == NULL) {
            free(copy);
            return NULL;
        }
        for (size_t i = 0; i < first->item_count; ++i)
            memcpy(copy->items[i], first->items[first->item_count - 1 - i], COK_ITEM_SIZE);
        copy->item_count = first->item_count;
    }
    for (const cok_effect *e = first->effects; e != NULL; e = e->next) {
        cok_effect *added = malloc(sizeof *added);
        if (added == NULL) {
            cok_character_free(copy);
            free(copy);
            return NULL;
        }
        *added = *e;
        added->next = copy->effects;
        copy->effects = added;
    }
    return copy;
}

/* Load the combat icons of id into slot (6d21:01d0; Dark Queen's 204c:00df):
 * CPIC<file> records id and id + 0x80, colour 0 transparent and colour 8 drawn
 * black (see arena.h). */
static bool load_icons(cok_adventure *game, uint8_t id, uint8_t slot)
{
    return cok_arena_load_icon(game, cok_game_rules(game)->archives.icons, id, slot);
}

/* LOAD MONSTER where COMBAT appends the monsters (dqk 6c70:29a3): unless
 * the icon slots are used up (DS:ad6b 0x0e), the slot's id, count and icon
 * are kept, the monsters flag is set and the slot is taken. Nothing is read
 * or appended yet: COMBAT does that (append_monsters). */
static void register_monster(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    if (game->icon_slot >= COK_MONSTER_SLOTS) return;
    uint8_t slot = game->icon_slot;
    game->monster_slots[slot].id = (uint8_t)cok_ecl_value(vm, 0);
    game->monster_slots[slot].count = (uint8_t)cok_ecl_value(vm, 1);
    game->monster_slots[slot].icon = (uint8_t)cok_ecl_value(vm, 2);
    game->monsters_loaded = true;
    ++game->icon_slot;
}

/* The difficulty, 1-5 (Novice to Champion), scales the hit points of a
 * hostile monster against the party by (d + 1) / 4, as bytes; either at 0
 * makes both 1 (dqk 6c70:29fc 2a54-2ac6, the same as Champions'). */
static void scale_hit_points(cok_adventure *game, cok_character *m)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *r = m->record;
    uint16_t difficulty = cok_ecl_var(&game->vm, COK_VAR_DIFFICULTY);
    if (cok_field_u8(L, r, COK_FIELD_HOSTILE) == 1 && difficulty >= 1 && difficulty <= 5) {
        uint8_t now = cok_field_u8(L, r, COK_FIELD_HIT_POINTS),
                most = cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS);
        now = (uint8_t)(((difficulty + 1u) * now) >> 2);
        most = (uint8_t)(((difficulty + 1u) * most) >> 2);
        if (now == 0 || most == 0) now = most = 1;
        cok_field_set8(L, r, COK_FIELD_HIT_POINTS, now);
        cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, most);
    }
}

/* LOAD MONSTER (2fd3:0465): unless 63 records were loaded since
 * CLEARMONSTERS, append monster op1 (4b6d:161b), scaled by the
 * difficulty, and op2 - 1 copies of it (0 counting as 1), until 63 are
 * loaded, all with icon slot DS:72eb, whose icons it loads from CPIC
 * record op3. */
static void load_monster(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    if (cok_game_rules(game)->combat.monsters_at_combat) {
        register_monster(game);
        return;
    }
    if (game->monsters >= COK_MONSTERS_MAX) {
        log_text(game, "monster", "none, 63 are loaded");
        return;
    }
    uint8_t id = (uint8_t)cok_ecl_value(vm, 0);
    cok_character *first = malloc(sizeof *first);
    if (first == NULL) {
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
        return;
    }
    if (!cok_monster_read(game, id, first)) {
        cok_character_free(first);
        free(first);
        return;
    }
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *r = first->record;
    scale_hit_points(game, first);
    if (cok_field_u8(L, r, COK_FIELD_UNDEAD) != 0) ++game->undead;
    uint8_t count = (uint8_t)cok_ecl_value(vm, 1), icon = (uint8_t)cok_ecl_value(vm, 2);
    if (count == 0) count = 1;
    uint8_t slot = game->icon_slot;
    if (!load_icons(game, icon, slot)) {
        cok_character_free(first);
        free(first);
        return;
    }
    /* The original copies the record before it sets the icon slot, then
     * gives every copy the slot too. */
    cok_character *template = first;
    cok_field_set8(L, r, COK_FIELD_ICON, slot);
    unsigned added = 0;
    cok_character *copy = first;
    for (uint8_t i = 1; copy != NULL; ++i) {
        if (!cok_party_append(&game->party, copy)) {
            cok_character_free(copy);
            free(copy);
            cok_adventure_fail(game, COK_ECL_UNDEFINED,
                               "the party list holds %u records; combat's tables hold no more",
                               COK_PARTY_RECORDS);
            return;
        }
        ++game->monsters;
        ++added;
        if (i >= count || game->monsters >= COK_MONSTERS_MAX) break;
        copy = copy_monster(template);
        if (copy == NULL) {
            cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
            return;
        }
        cok_field_set8(L, copy->record, COK_FIELD_ICON, slot);
    }
    ++game->icon_slot;
    game->monsters_loaded = true;
    char name[16], text[80];
    name_of(L, r, name);
    snprintf(text, sizeof text, "%u %s, icon %u in slot %u", added, name, icon, slot);
    log_text(game, "monster", text);
}

/* The records of one monster (dqk 6c70:29fc's 2b38-2c82): the first is the
 * record itself, then copies of it, count in all (a count of 0 is 1), while
 * the list has room under cap: copies take the items and effects in reverse,
 * as copy_monster does. */
static bool append_copies(cok_adventure *game, cok_character *first, unsigned count,
                          unsigned cap)
{
    cok_character *copy = first;
    for (unsigned i = 1; copy != NULL; ++i) {
        if (!cok_party_append(&game->party, copy)) {
            cok_character_free(copy);
            free(copy);
            cok_adventure_fail(game, COK_ECL_UNDEFINED,
                               "the party list holds %u records; combat's tables hold no more",
                               COK_PARTY_RECORDS);
            return false;
        }
        ++game->monsters;
        if (i >= count || game->monsters >= cap) break;
        copy = copy_monster(first);
        if (copy == NULL) {
            cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
            return false;
        }
    }
    return true;
}

/* One slot's monsters at COMBAT (dqk 6c70:29fc, from 2d82): nothing once
 * the list holds monster_records_max monsters; else the record read, the
 * difficulty, the undead count, the icons of the slot, and append_copies. */
static bool append_slot(cok_adventure *game, uint8_t slot)
{
    const cok_rules_combat *R = &cok_game_rules(game)->combat;
    if (game->monsters >= R->monster_records_max) return true;
    cok_character *first = malloc(sizeof *first);
    if (first == NULL) {
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
        return false;
    }
    if (!cok_monster_read(game, game->monster_slots[slot].id, first)) {
        cok_character_free(first);
        free(first);
        return false;
    }
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *r = first->record;
    scale_hit_points(game, first);
    if (cok_field_u8(L, r, COK_FIELD_UNDEAD) != 0) ++game->undead;
    uint8_t count = game->monster_slots[slot].count;
    if (count == 0) count = 1;
    if (!load_icons(game, game->monster_slots[slot].icon, slot)) {
        cok_character_free(first);
        free(first);
        return false;
    }
    /* The icon slot is set before the record is copied (dqk 29fc's 2b13). */
    cok_field_set8(L, r, COK_FIELD_ICON, slot);
    return append_copies(game, first, count, R->monster_records_max);
}

/* The extra monsters at COMBAT (dqk 6c70:170e): the table's pair for var
 * extra_monster_var, read and made a status 9 monster (placement drops it),
 * with the NPC bits 0x32, hostile where the var is 5, its icon in the next
 * slot, which the extras take (the slot is used up after them), and ten of
 * them, the first always appended, the rest while the list has room under
 * monster_records_extra. */
static bool append_extra(cok_adventure *game)
{
    const cok_rules_combat *R = &cok_game_rules(game)->combat;
    uint16_t v = cok_ecl_load_var(&game->vm, R->extra_monster_var);
    if (v >= R->extra_monster_count) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED,
                           "var %#x is %u, past the table of %u extra monsters (dqk 170e)",
                           R->extra_monster_var, v, R->extra_monster_count);
        return false;
    }
    cok_character *first = malloc(sizeof *first);
    if (first == NULL) {
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
        return false;
    }
    if (!cok_monster_read(game, R->extra_monsters[v][0], first)) {
        cok_character_free(first);
        free(first);
        return false;
    }
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *r = first->record;
    /* movw's: the status and the hostile flag are words, their high bytes 0. */
    cok_field_set8(L, r, COK_FIELD_STATUS, 9);
    r[0x65] = 0;
    cok_field_set8(L, r, COK_FIELD_NPC, (uint8_t)(cok_field_u8(L, r, COK_FIELD_NPC) | 0x32));
    cok_field_set8(L, r, COK_FIELD_HOSTILE, v == 5);
    r[0x67] = 0;
    uint8_t slot = game->icon_slot;
    if (!load_icons(game, R->extra_monsters[v][1], slot)) {
        cok_character_free(first);
        free(first);
        return false;
    }
    cok_field_set8(L, r, COK_FIELD_ICON, slot);
    if (!append_copies(game, first, R->extra_monsters_appended, R->monster_records_extra))
        return false;
    ++game->icon_slot;
    return true;
}

/* COMBAT's monsters appends where LOAD MONSTER registered them (dqk
 * 5f07:081b 8e6 and 8eb): 6c70:2d82 runs 29fc for each slot from 8 up to the
 * next, then 170e. */
static bool append_monsters(cok_adventure *game)
{
    for (unsigned slot = 8; slot < game->icon_slot; ++slot) /* 8: cok_monster_reset's first */
        if (!append_slot(game, (uint8_t)slot)) return false;
    return append_extra(game);
}

static void battle(cok_adventure *game);

/* COMBAT's monsters branch where the monsters were registered (dqk
 * 5f07:081b 88a-8f0): COMBAT lowers var COK_VAR_DISTANCE (dqk 0x37) to the open
 * squares (dqk 5f07:088f-08ba: 6c70:01c3, through 1d99:1247); then 5e98:0200(4)
 * loads the overlay, the text "A battle begins..." (1a62:0046), the appends, and
 * the battle, which the port does not carry out yet for Dark Queen (battle).
 * 63ae:02b0, before the open squares, frees the small picture (DS:c2f0, not an
 * overlay load): no call here; picture_loaded false is moot until the battle is
 * ported. */
static void queen_monsters(cok_adventure *game)
{
    const cok_rules_combat *R = &cok_game_rules(game)->combat;
    cok_ecl *vm = &game->vm;
    uint8_t open = cok_monster_open_squares(game, vm->map_x, vm->map_y, vm->direction);
    if (open < cok_ecl_var(vm, COK_VAR_DISTANCE)) cok_ecl_set_var(vm, COK_VAR_DISTANCE, open);
    cok_adventure_overlay(game); /* 5e98:0200(4) */
    log_text(game, "print", R->begins);
    cok_text_string(&game->screen, &game->font, R->begins, 0, 24, R->begins_colour, 0);
    if (!append_monsters(game)) return;
    battle(game);
}

/* CLEARMONSTERS (2fd3:12fe; Dark Queen's 5f07:07fe): forget the monsters
 * loaded, but leave their records in the list, and empty the treasure pool.
 * Dark Queen's 5f07:07fe calls 75cc:151b, which zeroes DS:c2ed (the undead
 * count), DS:c6f1 and DS:bd4e and sets the next icon slot DS:ad6b to 8, and
 * then 63ee:0002, which zeroes DS:b1db (Dark Queen's three coins) and frees
 * the list at DS:b1e7: the same as the shared clear (cok_monster_clear). */
void cok_monster_clear(cok_adventure *game)
{
    game->undead = 0;
    game->monsters = 0;
    game->monsters_loaded = false;
    game->icon_slot = 8;
    cok_pool_free(&game->pool);
}

static void clear_monsters(cok_adventure *game)
{
    cok_monster_clear(game);
    log_text(game, "monster", "cleared");
}

/* Turbo Pascal's Real (1a46), in parts: the exponent, the sign and the
 * 40-bit mantissa with its leading 1. */
typedef struct {
    int exponent;
    bool negative;
    uint64_t mantissa;
} real_parts;

static real_parts real_split(cok_real r)
{
    uint64_t m = 0;
    for (int i = 5; i >= 1; --i) m = m << 8 | r.b[i];
    return (real_parts){r.b[0], (r.b[5] & 0x80) != 0, (m & 0x7fffffffffu) | 1ull << 39};
}

static cok_real real_join(real_parts p)
{
    cok_real r = {{0}};
    if (p.exponent == 0) return r;
    r.b[0] = (uint8_t)p.exponent;
    for (int i = 1; i <= 5; ++i) r.b[i] = (uint8_t)(p.mantissa >> (8 * (i - 1)));
    r.b[5] = (uint8_t)((r.b[5] & 0x7f) | (p.negative ? 0x80 : 0));
    return r;
}

cok_real cok_real_from_long(int32_t value)
{
    if (value == 0) return real_join((real_parts){0, false, 0});
    uint32_t n = value < 0 ? 0u - (uint32_t)value : (uint32_t)value;
    int exponent = 0xa0;
    while ((n & 0x80000000u) == 0) {
        n <<= 1;
        --exponent;
    }
    return real_join((real_parts){exponent, value < 0, (uint64_t)n << 8});
}

/* The common end of multiply and divide (1a46:0fc0): p holds the 48-bit
 * result with its top bit at bit 47 or 46, exponent that for bit 47; one
 * shift normalises it, then it rounds on bit 7, ties up. */
static bool real_finish(uint64_t p, int exponent, bool negative, cok_real *out)
{
    if (p < 1ull << 47) {
        p <<= 1;
        --exponent;
    }
    p += 0x80;
    if (p >= 1ull << 48) {
        p = 1ull << 47;
        ++exponent;
    }
    if (exponent <= 0) {
        *out = real_join((real_parts){0, false, 0}); /* underflow: no error */
        return true;
    }
    if (exponent >= 256) return false;
    *out = real_join((real_parts){exponent, negative, p >> 8});
    return true;
}

bool cok_real_multiply(cok_real a, cok_real b, cok_real *out)
{
    real_parts x = real_split(a), y = real_split(b);
    if (x.exponent == 0 || y.exponent == 0) {
        *out = real_join((real_parts){0, false, 0});
        return true;
    }
    uint64_t p;
    const uint64_t low = 0xffffff;
    if ((x.mantissa & low) == 0 || (y.mantissa & low) == 0) {
        /* 1a46:0f23: a 16-bit multiplier times the other's three parts,
         * the lowest byte only by the multiplier's high byte. */
        uint64_t s = (x.mantissa & low) == 0 ? x.mantissa >> 24 : y.mantissa >> 24;
        uint64_t l = (x.mantissa & low) == 0 ? y.mantissa : x.mantissa;
        p = ((s * (l >> 24)) << 16) + s * ((l >> 8) & 0xffff) + (s >> 8) * (l & 0xff);
    } else {
        /* The top 48 bits of the 80-bit product. */
        uint64_t xh = x.mantissa >> 32, xl = x.mantissa & 0xffffffffu;
        uint64_t yh = y.mantissa >> 32, yl = y.mantissa & 0xffffffffu;
        p = (xh * yh << 32) + xh * yl + xl * yh + (xl * yl >> 32);
    }
    return real_finish(p, x.exponent + y.exponent - 0x80, x.negative != y.negative, out);
}

bool cok_real_divide(cok_real a, cok_real b, cok_real *out)
{
    real_parts x = real_split(a), y = real_split(b);
    if (y.exponent == 0) return false;
    if (x.exponent == 0) {
        *out = real_join((real_parts){0, false, 0});
        return true;
    }
    /* 42 quotient bits of the mantissas, by restoring division. */
    uint64_t q = x.mantissa / y.mantissa, r = x.mantissa % y.mantissa;
    for (int i = 0; i < 41; ++i) {
        r <<= 1;
        q <<= 1;
        if (r >= y.mantissa) {
            r -= y.mantissa;
            q |= 1;
        }
    }
    return real_finish(q << 6, x.exponent - y.exponent + 0x81, x.negative != y.negative, out);
}

bool cok_real_trunc(cok_real value, int32_t *out)
{
    real_parts x = real_split(value);
    if (x.exponent > 0x9f) return false;
    if (x.exponent < 0x80) {
        *out = 0;
        return true;
    }
    /* The mantissa's lowest byte is not looked at. */
    uint32_t v = (uint32_t)((x.mantissa >> 8) >> (0xa0 - x.exponent));
    *out = x.negative ? -(int32_t)v : (int32_t)v;
    return true;
}

/* The encounter's sprite. */

/* The open squares ahead, at most 2 (dqk 6c70:01c3, which COMBAT calls too). With no
 * 3D area it is 2 and sets the distance (Champions', Death Knights'), or the
 * distance wanted where the game's open_squares_wanted is set (dqk 01d9-01e4). */
uint8_t cok_monster_open_squares(cok_adventure *game, int x, int y, uint8_t direction)
{
    cok_ecl *vm = &game->vm;
    if (cok_ecl_var(vm, COK_VAR_3D) == 0) {
        cok_ecl_set_var(vm, cok_game_rules(game)->combat.open_squares_wanted
                                ? COK_VAR_DISTANCE_WANTED : COK_VAR_DISTANCE, 2);
        return 2;
    }
    /* The steps are bytes and do not wrap; the walls wrap the square. */
    uint8_t open = 0, bx = (uint8_t)x, by = (uint8_t)y;
    while (open < 2 && cok_view_wall(&game->view, direction, (int8_t)bx, (int8_t)by) == 0) {
        ++open;
        switch (direction) {
        case 0: --by; break;
        case 2: ++bx; break;
        case 4: ++by; break;
        case 6: --bx; break;
        default: break;
        }
    }
    return open;
}

/* Show the monster at distance (3775:0575): until the close-up is shown,
 * turn the overhead map off and load the sprite (in a 3D area), or redraw
 * the view to erase it, and in 3D mode draw the sprite's group distance +
 * 1; at distance 0 in 3D mode, outside ENCOUNTER MENU, replace it with the
 * close-up picture, or with var 0x7ee1 not 0xff the portrait of that head
 * over the close-up's body (3775:0538). */
static void show_monster(cok_adventure *game, uint8_t distance)
{
    cok_ecl *vm = &game->vm;
    char text[64];
    /* A game with its own drawing of the encounter (Dark Queen's, dqk 6c70:0255). */
    const cok_drawing *drawing = cok_adventure_drawing(game);
    if (drawing != NULL && drawing->encounter != NULL) {
        drawing->encounter(game, distance);
        return;
    }
    /* dkk 3c1e:0515: a sprite of 0xff is none, and a close-up of 0xff. */
    bool none = cok_game_rules(game)->combat.show_none;
    bool sprite = !none || game->sprite_id != 0xff;
    if (!game->closeup_shown && sprite) {
        if (!game->sprite_loaded) {
            cok_adventure_overhead_off(game); /* DS:6d84, in any area */
            if (cok_ecl_var(vm, COK_VAR_3D) != 0) {
                cok_adventure_load_sprite(game, game->sprite_id);
                game->sprite_loaded = true;
                game->sprite_shown = true;
            }
        } else {
            game->redraw = true;
            cok_adventure_view(game);
        }
        if (vm->mode == 4 && distance > 2) {
            /* 6961:072e takes groups 1-3 only; a script that set 0x7ec1
             * above 2 would make it say so and quit to DOS. */
            log_text(game, "print", "Illegal range in Show3DSprite.");
            log_text(game, "quit", "to DOS");
            cok_adventure_quit(game);
            return;
        }
        if (vm->mode == 4) {
            cok_adventure_draw_sprite(game, distance + 1u);
            snprintf(text, sizeof text, "sprite %u at %u", game->sprite_id, distance);
            log_text(game, "monster", text);
        }
    }
    /* A game without portraits has no such variable (dkk 3c1e:0515): the
     * close-up is the picture's. */
    uint16_t head =
        cok_ecl_has_var(vm->rules, COK_VAR_PORTRAIT) ? cok_ecl_var(vm, COK_VAR_PORTRAIT) : 0xff;
    if (game->closeup_shown && game->closeup_head == head) return;
    if (none && game->closeup_id == 0xff) return;
    /* DS:4b50, which would show it in ENCOUNTER MENU too, is never set;
     * with no sprite, dkk 3c1e:0515 shows it at any distance. */
    if ((distance != 0 && sprite) || vm->mode != 4 || game->in_encounter) return;
    game->closeup_head = (uint8_t)head;
    game->picture_shown = true;
    game->closeup_shown = true;
    if (head != 0xff) {
        cok_adventure_portrait(game, (uint8_t)head, game->closeup_id); /* 3775:0538 */
        snprintf(text, sizeof text, "portrait %u and %u", (uint8_t)head, game->closeup_id);
        log_text(game, "monster", text);
        return;
    }
    cok_adventure_load_picture(game, game->closeup_id);
    cok_adventure_show_frame(game, 0);
    snprintf(text, sizeof text, "picture %u", game->closeup_id);
    log_text(game, "monster", text);
}

/* The distance wanted (var 0x7ec0), at most the open squares ahead, as
 * the current distance (var 0x7ec1); then show the monster there. Where
 * distance_16_is_2 (dqk 6c70:2e1c), a wanted 16 is 2 squares, in both vars. */
static void place_monster(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    const cok_rules_combat *R = &cok_game_rules(game)->combat;
    cok_ecl_set_var(vm, COK_VAR_DISTANCE,
                    cok_monster_open_squares(game, vm->map_x, vm->map_y, vm->direction));
    if (cok_ecl_var(vm, COK_VAR_DISTANCE_WANTED) < cok_ecl_var(vm, COK_VAR_DISTANCE))
        cok_ecl_set_var(vm, COK_VAR_DISTANCE, cok_ecl_var(vm, COK_VAR_DISTANCE_WANTED));
    if (R->distance_16_is_2 && cok_ecl_var(vm, COK_VAR_DISTANCE_WANTED) == 16) {
        cok_ecl_set_var(vm, COK_VAR_DISTANCE, 2);
        cok_ecl_set_var(vm, COK_VAR_DISTANCE_WANTED, 2);
    }
    show_monster(game, (uint8_t)cok_ecl_var(vm, COK_VAR_DISTANCE));
}

/* SETUP MONSTER (2fd3:03c9): sprite op1, distance op2, close-up op3; and
 * SETUP MONSTERS (dkk 3632:038f) with the ambush's directions op4
 * (DS:c4cc). */
static void setup_monster(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    game->sprite_id = (uint8_t)cok_ecl_value(vm, 0);
    cok_ecl_set_var(vm, COK_VAR_DISTANCE_WANTED, cok_ecl_value(vm, 1));
    game->closeup_id = (uint8_t)cok_ecl_value(vm, 2);
    if (cok_ecl_meaning(vm) == COK_ECL_SETUP_MONSTERS) game->ambush = (uint8_t)cok_ecl_value(vm, 3);
    place_monster(game);
}

/* APPROACH (2fd3:08d6): one square nearer, unless it is at 0. */
static void approach(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    if (cok_ecl_var(vm, COK_VAR_DISTANCE) == 0) return;
    cok_ecl_add_var(vm, COK_VAR_DISTANCE, -1);
    show_monster(game, (uint8_t)cok_ecl_var(vm, COK_VAR_DISTANCE));
}

/* SPRITE OFF (2fd3:2fe1): erase a sprite drawn over the view. The sprite
 * stays loaded (DS:8830). */
static void sprite_off(cok_adventure *game)
{
    if (!game->sprite_shown) return;
    game->redraw = true;
    cok_adventure_view(game);
    game->sprite_shown = false;
    game->picture_shown = false;
}

bool cok_monster_movement(const cok_party *party, const cok_rules *rules, uint8_t *fastest,
                          uint8_t *slowest)
{
    const cok_character_layout *L = rules->character;
    if (party->count == 0) return false;
    *fastest = *slowest = cok_field_u8(L, party->members[0]->record, COK_FIELD_MOVEMENT);
    for (size_t i = 0; i < party->count; ++i) {
        const cok_character *c = party->members[i];
        uint8_t m = cok_field_u8(L, c->record, COK_FIELD_MOVEMENT);
        if (cok_character_find_named(c, rules, COK_EFFECT_HASTED) != NULL)
            m = (uint8_t)(m << 1);
        else if (cok_character_find_named(c, rules, COK_EFFECT_SLOWED) != NULL)
            m >>= 1;
        if (m > *fastest) *fastest = m;
        if (m < *slowest) *slowest = m;
    }
    return true;
}

/* ENCOUNTER MENU (2fd3:23e5). */

/* The result codes stored (op4): the monsters fled, combat, the party got
 * away, talk. */
enum { FLED, FIGHT, AWAY, TALK };

/* Print one of the encounter's lines from the window's top, typed (the
 * text delay is on while the menu runs). */
static void encounter_line(cok_adventure *game, const char *text, bool clear)
{
    game->vm.cursor = (cok_text_cursor){1, 0x11};
    cok_adventure_print(game, text, cok_adventure_text_window, 10, clear);
}

/* ENCOUNTER MENU sprite distance picture result c0 c1 c2 c3 c4 text0 text1
 * text2 flee speed: show the monster as SETUP MONSTER does, then until a
 * result, describe it at its distance (the first text of the distance's,
 * then the next ones, that is not empty) and offer Combat, Wait, Flee and
 * Advance, or Parlay at distance 0 or outside 3D areas. The monsters'
 * reaction to each (c0-c4) decides: 0 they attack, 1 they hold, 2 they are
 * timid, 3 they advance, 4 they want to talk; 5 and up end it with nothing
 * stored. Fleeing needs the party's slowest movement to reach flee, and
 * timid monsters flee from Combat when speed beats its fastest. */
static void encounter_menu(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    game->in_encounter = true;
    game->text_shown = true;
    game->text_delay = true; /* 2fd3:23f6 */
    uint8_t fastest, slowest;
    if (!cok_monster_movement(&game->party, cok_game_rules(game), &fastest, &slowest)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED,
                           "ENCOUNTER MENU with an empty party reads 0000:0198 (3775:1f8b)");
        game->in_encounter = false;
        return;
    }
    game->sprite_id = (uint8_t)cok_ecl_value(vm, 0);
    cok_ecl_set_var(vm, COK_VAR_DISTANCE_WANTED, cok_ecl_value(vm, 1));
    game->closeup_id = (uint8_t)cok_ecl_value(vm, 2);
    uint16_t result = cok_ecl_address(vm, 3);
    uint8_t reaction[5];
    for (size_t i = 0; i < 5; ++i) reaction[i] = (uint8_t)cok_ecl_value(vm, 4 + i);
    char texts[3][256];
    for (size_t i = 0; i < 3; ++i) memcpy(texts[i], vm->string[i], sizeof texts[i]);
    uint8_t flee = (uint8_t)cok_ecl_value(vm, 12), speed = (uint8_t)cok_ecl_value(vm, 13);
    place_monster(game);
    bool again = true;
    while (again && !vm->abort) {
        again = false;
        bool area = cok_ecl_var(vm, COK_VAR_3D) != 0;
        uint8_t distance = (uint8_t)cok_ecl_var(vm, COK_VAR_DISTANCE);
        const char *text = "";
        for (size_t k = 0; k < 3 && text[0] == '\0'; ++k) text = texts[(distance + k) % 3];
        /* Outside 3D areas the window is not cleared, and the text
         * overprints. */
        encounter_line(game, text, area && text[0] != '\0');
        bool parlay = distance == 0 || !area;
        game->menu_animates =
            game->picture_shown && game->view_replaced && area && game->picture_id != 9;
        if (game->menu_animates) cok_adventure_show_picture(game);
        int choice = cok_adventure_horizontal(
            game, "", parlay ? "~COMBAT ~WAIT ~FLEE ~PARLAY" : "~COMBAT ~WAIT ~FLEE ~ADVANCE", 10,
            false);
        game->menu_animates = false;
        if (choice < 0) break;
        char number[16];
        snprintf(number, sizeof number, "%d", choice);
        log_text(game, "choice", number);
        if (parlay && choice == 3) choice = 4;
        if (choice > 4) {
            /* 0xff, for a digit typed as P-Y, which these items have none
             * of, would read the stack below the table. */
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "ENCOUNTER MENU choice %d", choice);
            break;
        }
        uint8_t code = reaction[choice];
        int stored = -1;
        bool nearer = false, wait = false;
        switch (code) {
        case 0: stored = choice == 2 && slowest >= flee ? AWAY : FIGHT; break;
        case 1: case 3: case 4:
            if (choice == 0) stored = FIGHT;
            else if (choice == 2) stored = AWAY;
            else if (distance > 0 && (choice != 1 || code != 1)) nearer = true;
            else if (choice == 4 || (choice == 1 && code == 4)) stored = TALK;
            else wait = true;
            break;
        case 2: stored = choice == 0 && speed <= fastest ? FIGHT : FLED; break;
        default: break;
        }
        if (stored == FLED) {
            cok_ecl_store(vm, result, FLED);
            encounter_line(game, "The monsters flee.", true);
        } else if (stored >= 0) {
            cok_ecl_store(vm, result, (uint16_t)stored);
        } else if (nearer) {
            cok_ecl_add_var(vm, COK_VAR_DISTANCE, -1);
            show_monster(game, (uint8_t)cok_ecl_var(vm, COK_VAR_DISTANCE));
            again = true;
        } else if (wait) {
            encounter_line(game, "Both sides wait.", true);
            again = true;
        }
    }
    cok_text_clear(&game->screen, &game->font, 40, 0, 24, 0); /* 67b5:0c7b */
    game->text_delay = false; /* 2aae */
    game->in_encounter = false;
}

/* PARLAY a b c d e result (2fd3:2adf): store the operand of the attitude
 * chosen. */
static void parlay(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    int choice = cok_adventure_horizontal(game, " ", "~HAUGHTY ~SLY ~NICE ~MEEK ~ABUSIVE", 10,
                                          false);
    if (choice < 0) return;
    char number[16];
    snprintf(number, sizeof number, "%d", choice);
    log_text(game, "choice", number);
    cok_ecl_store(vm, cok_ecl_address(vm, 5), (uint8_t)cok_ecl_value(vm, (size_t)choice));
}

/* The party's numbers. Each walks the whole list, monsters loaded too. */

/* CHECKPARTY field effect min max average found (2fd3:1517, 14b9): with
 * field 0, whether a record has effect; with the variable of charisma
 * (0x7c19), a thief skill (0x7ca5-0x7cac) or movement (0x7c9f), their
 * least, greatest and average. A field given as a variable (type 1) is
 * its address; anything else stores nothing. */
static void check_party(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    uint16_t field = vm->operand[0].type == COK_ECL_VAR ? cok_ecl_address(vm, 0)
                                                        : cok_ecl_value(vm, 0);
    uint8_t effect = (uint8_t)cok_ecl_value(vm, 1);
    uint16_t offset = (uint16_t)(field - 0x7c00);
    uint8_t low = 0xff, high = 0, average = 0;
    bool found = false;
    const cok_party *party = &game->party;
    if (offset == 0x8400) {
        for (size_t i = 0; i < party->count && !found; ++i)
            found = cok_character_find_effect(party->members[i], effect) != NULL;
        low = high = 0;
    } else {
        /* Charisma, a thief skill 1-8 (which the range bounds) or the
         * movement. */
        const cok_character_layout *L = cok_game_rules(game)->character;
        size_t at;
        if (offset == 0x19) at = cok_field_offset_at(L, COK_FIELD_SCORE, COK_SCORE_CHARISMA);
        else if (offset >= 0xa5 && offset <= 0xac)
            at = cok_field_offset_at(L, COK_FIELD_THIEF_SKILL, offset - 0xa4u);
        else if (offset == 0x9f) at = cok_field_offset(L, COK_FIELD_MOVEMENT);
        else return;
        uint16_t sum = 0;
        uint8_t n = 0;
        for (size_t i = 0; i < party->count; ++i) {
            uint8_t value = party->members[i]->record[at];
            ++n;
            if (value > high) high = value;
            if (value < low) low = value;
            sum = (uint16_t)(sum + value);
        }
        if (n == 0) {
            vm->status = COK_ECL_DIVIDE_BY_ZERO;
            return;
        }
        average = (uint8_t)((int16_t)sum / n);
    }
    cok_ecl_store(vm, cok_ecl_address(vm, 2), low);
    cok_ecl_store(vm, cok_ecl_address(vm, 3), high);
    cok_ecl_store(vm, cok_ecl_address(vm, 4), average);
    cok_ecl_store(vm, cok_ecl_address(vm, 5), found);
}

/* PARTYSTRENGTH result (2fd3:136c): for each record, a tenth of its
 * mage levels times 8, its THAC0 better than 20 and armour class better
 * than 0 times 5 each, its hit points and its cleric levels times 4,
 * former levels counting for a human who may use them; summed as a byte. */
static void party_strength(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t sum = 0;
    for (size_t i = 0; i < game->party.count; ++i) {
        const uint8_t *c = game->party.members[i]->record;
        int former = cok_character_former_class(c, cok_game_rules(game)) ? 1 : 0;
        uint8_t mage = (uint8_t)(cok_field_s8_at(L, c, COK_FIELD_CLASS_LEVEL, 5) +
                                 cok_character_former_level(cok_game_rules(game), c, 5) * former);
        uint8_t cleric = (uint8_t)(cok_field_s8_at(L, c, COK_FIELD_CLASS_LEVEL, 0) +
                                   cok_character_former_level(cok_game_rules(game), c, 0) * former);
        uint8_t armour = cok_field_u8(L, c, COK_FIELD_AC), aim = cok_field_u8(L, c, COK_FIELD_THAC0);
        uint8_t ac = armour > 0x3c ? (uint8_t)(armour - 0x3c) : 0;
        uint8_t thac0 = aim > 0x27 ? (uint8_t)(aim - 0x27) : 0;
        unsigned total = cok_field_u8(L, c, COK_FIELD_HIT_POINTS) + ac * 5u + thac0 * 5u +
                         mage * 8u + cleric * 4u;
        sum = (uint8_t)(sum + (uint8_t)(total / 10));
    }
    cok_ecl_store(vm, cok_ecl_address(vm, 0), sum);
}

/* PARTY SURPRISE party monsters (2fd3:17b6): whether a record is a ranger
 * or a cleric/ranger (class +0x5b 4 or 10), and 0. */
static void party_surprise(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    bool ranger = false;
    for (size_t i = 0; i < game->party.count; ++i) {
        uint8_t class_ =
            cok_field_u8(cok_game_rules(game)->character, game->party.members[i]->record,
                         COK_FIELD_CLASS);
        if (class_ == 4 || class_ == 10) ranger = true;
    }
    cok_ecl_store(vm, cok_ecl_address(vm, 0), ranger);
    cok_ecl_store(vm, cok_ecl_address(vm, 1), 0);
}

/* SURPRISE a b c d (2fd3:1856): two d6 against d + 2 - a and b + 2 - c,
 * as signed bytes, for 1 (the monsters surprised), 2 (the party) or 0.
 * The original stores the result to address 0x2cb, which keeps nothing,
 * where it meant var 0x7ecb; only the dice remain. */
static void surprise(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    uint8_t o[4];
    for (size_t i = 0; i < 4; ++i) o[i] = (uint8_t)cok_ecl_value(vm, i);
    int8_t party = (int8_t)(o[3] + 2 - o[0]), monsters = (int8_t)(o[1] + 2 - o[2]);
    int8_t first = (int8_t)cok_dice(&vm->seed, 1, 6), second = (int8_t)cok_dice(&vm->seed, 1, 6);
    uint16_t result = 0;
    if (first <= party) result = second > monsters ? 1 : 3;
    if (second <= monsters) result = 2;
    cok_ecl_store(vm, 0x2cb, result);
}

/* ROB (2fd3:229e). */

/* Take the robbed share of c's money and items (3775:1c7c, 1da9; dkk
 * 3c1e:1a00, 1a7f: its three kinds of coin, steel, gems and jewelry), over
 * the kinds the game's records hold (the layout's COINS). The money is
 * factor times each coin as Reals, or kept times it over 100 as integers
 * (items' rob_integer; Dark Queen's 6c70:124f). Returns false, ending the
 * run, where the original would misbehave. */
static bool rob_one(cok_adventure *game, cok_character *c, cok_real factor, int16_t kept,
                    uint8_t chance)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    const cok_rules_item_record *R = &rules->item_record;
    uint8_t *r = c->record;
    size_t first = cok_field_first(L, COK_FIELD_COINS);
    for (size_t i = first; i < first + cok_field_count(L, COK_FIELD_COINS); ++i) {
        int32_t left;
        if (rules->items.rob_integer) {
            left = (int32_t)cok_field_u16_at(L, r, COK_FIELD_COINS, i) * kept / 100;
        } else {
            cok_real money;
            if (!cok_real_multiply(cok_real_from_long(cok_field_u16_at(L, r, COK_FIELD_COINS, i)),
                                   factor, &money) ||
                !cok_real_trunc(money, &left)) {
                cok_adventure_fail(game, COK_ECL_UNDEFINED, "ROB overflows a Real (3775:1c7c)");
                return false;
            }
        }
        cok_field_set16_at(L, r, COK_FIELD_COINS, i, (uint16_t)left);
    }
    /* A heavy item lowers the chance for it and every item after it; each
     * item costs a d100 whether it can be taken or not. */
    unsigned taken = 0;
    for (size_t i = 0; i < c->item_count;) {
        uint8_t *item = c->items[i];
        uint16_t weight = (uint16_t)(item[R->weight] | item[R->weight + 1] << 8);
        if (weight > 0xff)
            chance = chance > 90 ? (uint8_t)(chance - 90) : 0;
        else if (weight > 0x18)
            chance = chance > 50 ? (uint8_t)(chance - 50) : 0;
        if (cok_dice(&game->vm.seed, 1, 100) > chance) {
            ++i;
            continue;
        }
        if (item[R->readied] != 0 && !cok_item_unready_routine(game, item)) return false;
        cok_character_remove_item(c, i); /* 6346:1697, the stats left as they are */
        ++taken;
    }
    char name[16], text[64];
    name_of(L, r, name);
    snprintf(text, sizeof text, "%s robbed, %u items taken", name, taken);
    log_text(game, "monster", text);
    return true;
}

/* ROB all percent chance: take percent of the money of the selected
 * character, or with all of every record in the list, and each item with
 * the chance, less 50 from an item of 25 or more and 90 from one above
 * 255 on, in Turbo Pascal Reals (Dark Queen's money: integers). */
static void rob(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    uint8_t all = (uint8_t)cok_ecl_value(vm, 0), percent = (uint8_t)cok_ecl_value(vm, 1);
    uint8_t chance = (uint8_t)cok_ecl_value(vm, 2);
    int16_t kept = (int16_t)(100 - percent);
    cok_real factor;
    if (!cok_real_divide(cok_real_from_long(kept), cok_real_from_long(100), &factor)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "ROB's factor (2fd3:22c2)");
        return;
    }
    if (all == 0) {
        size_t i = cok_party_index(&game->party, vm->character);
        if (i == game->party.count) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED,
                               "ROB with no character selected reads through NULL (2fd3:229e, "
                               "dqk 6c70:293c)");
            return;
        }
        rob_one(game, game->party.members[i], factor, kept, chance);
        return;
    }
    for (size_t i = 0; i < game->party.count && !vm->abort; ++i)
        rob_one(game, game->party.members[i], factor, kept, chance);
}

/* COMBAT (2fd3:191c). */

/* The battle (3995:0172, see round.h), then the end of combat
 * (351b:1968) unless the battle could not be carried out or input ended. */
static void battle(cok_adventure *game)
{
    const char *unported = cok_game_rules(game)->combat.battle_unported;
    if (unported != NULL) {
        cok_adventure_not_yet(game, "battle", unported);
        return;
    }
    if (!cok_combat_battle(game) || game->vm.abort) return;
    /* Dark Queen's end of combat is 75cc:135c, the same branch as with no monsters
     * (dark_queen.c), called with no sound call around it (5f07:08f0-08f5). The battle's last act
     * sets the text's delay again (5045:0781), which its setup cleared. */
    if (cok_game_rules(game)->combat.no_monsters_treasure == COK_NO_MONSTERS_TREASURE_DARK_QUEEN) {
        cok_dark_queen_text_delay_on(game);
        cok_dark_queen_no_monsters_treasure(game);
        return;
    }
    /* The sound driver is off through the end of combat (2fd3:1b6e to
     * 1b84), with 351b's overlay loaded. */
    cok_adventure_sound(game, COK_SOUND_OVERLAY, 0);
    cok_treasure_end_of_combat(game);
    cok_adventure_sound(game, COK_SOUND_OVERLAY_END, 0);
}

/* COMBAT: fight the monsters loaded (DS:8851; a duel, DS:883e, is never
 * set in CoK), or, where the game has a vault (dkk 3632:16ec), open its
 * menu (var 0x4d00), or open a shop (0x7f6c) or the temple (0x7ee2), or with
 * none give out treasure; then the mode for the area, the Look bit of
 * 0x7eca cleared, the sprite forgotten and, unless a shop or temple
 * outside 3D areas, the screen redrawn. Around each overlay
 * it loads, the sound driver is unhooked and hooked again
 * (cok_adventure_overlay). The vault's menu, a shop and the temple the
 * port does not carry out for the game yet stop the run there. */
static void combat(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    const cok_rules *rules = cok_game_rules(game);
    const cok_rules_combat *R = &rules->combat;
    bool area = cok_ecl_var(vm, COK_VAR_3D) != 0;
    game->big_shown = false;
    bool moving = game->moving;
    game->moving = false;
    bool fought = true;
    if (game->monsters_loaded && cok_game_rules(game)->combat.monsters_at_combat) {
        queen_monsters(game);
        if (vm->abort) {
            game->moving = moving;
            return;
        }
    } else if (game->monsters_loaded) {
        uint8_t open = cok_monster_open_squares(game, vm->map_x, vm->map_y, vm->direction);
        if (open < cok_ecl_var(vm, COK_VAR_DISTANCE)) cok_ecl_set_var(vm, COK_VAR_DISTANCE, open);
        cok_adventure_overlay(game); /* 3995, 3cb2, 3afb, 432f, 6b30, 69ea */
        battle(game);
        if (vm->status == COK_ECL_OK && !vm->abort) cok_adventure_overlay(game); /* 475c or 6961 */
        if (!area && vm->status == COK_ECL_OK)
            cok_adventure_load_big(game, rules->view.overland_picture); /* 6961:07ed */
    } else if (R->vault && cok_ecl_var(vm, COK_VAR_VAULT) == 1) {
        cok_ecl_set_var(vm, COK_VAR_VAULT, 0);
        if (R->vault_unported != NULL)
            cok_adventure_not_yet(game, "vault", R->vault_unported);
        else
            cok_treasure_vault(game); /* dkk 3948:000e */
    } else if (cok_ecl_has_var(rules, COK_VAR_SHOP) && cok_ecl_var(vm, COK_VAR_SHOP) == 1) {
        cok_ecl_set_var(vm, COK_VAR_SHOP, 0);
        cok_adventure_overlay(game); /* 36d0 */
        cok_shop(game);
        if (vm->status == COK_ECL_OK && !vm->abort) cok_adventure_overlay(game);
        fought = area;
    } else if (cok_ecl_var(vm, COK_VAR_TEMPLE) == 1) {
        if (!R->temple_var_after) cok_ecl_set_var(vm, COK_VAR_TEMPLE, 0);
        cok_adventure_overlay(game); /* 340d */
        cok_temple(game);
        if (R->temple_var_after) cok_ecl_set_var(vm, COK_VAR_TEMPLE, 0);
        if (vm->status == COK_ECL_OK && !vm->abort) cok_adventure_overlay(game);
        fought = area;
    } else if (R->no_monsters_treasure == COK_NO_MONSTERS_TREASURE_DARK_QUEEN) {
        cok_dark_queen_no_monsters_treasure(game);
    } else {
        cok_adventure_overlay(game); /* 351b */
        cok_treasure_end_of_combat(game);
        if (vm->status == COK_ECL_OK && !vm->abort) cok_adventure_overlay(game);
    }
    if (vm->status != COK_ECL_OK && vm->status != COK_ECL_EFFECT_FAILED) {
        game->moving = moving;
        return;
    }
    /* The mode: 3 on the overland (no 3D area), else 4; Dark Queen's is 3 only where its
     * variable 0x24 is 1 too (5f07:0917). */
    bool overland = !area && (R->overland_var == 0 || cok_ecl_load_var(vm, R->overland_var) == 1);
    vm->mode = overland ? 3 : 4;
    cok_ecl_set_var(vm, COK_VAR_SEARCH, cok_ecl_var(vm, COK_VAR_SEARCH) & 1);
    game->sprite_loaded = game->closeup_shown = false;
    game->picture_shown = false;
    if (fought) {
        if (R->overland_var != 0) cok_dark_queen_redraw(game);
        else cok_adventure_redraw(game);
        if (R->overland_var != 0) {
            /* Dark Queen's mark on the overland (5f07:0974-0982) comes after a fought
             * end (vault, treasure) that did not abort and with no load asked (DS:b7a7). */
            bool asked = R->load_asked != COK_LOAD_ASKED_NONE && cok_adventure_load_asked(game);
            if (overland && !vm->abort && !asked) cok_dark_queen_mark(game);
        } else if (!area && !vm->abort && !cok_ecl_flag(vm, COK_VAR_OFF_MAP)) {
            cok_adventure_mark(game);
        }
    }
    game->moving = moving;
}

bool cok_monster_opcode(cok_adventure *game)
{
    switch (cok_ecl_meaning(&game->vm)) {
    case COK_ECL_LOAD_MONSTER: load_monster(game); return true;
    case COK_ECL_CLEARMONSTERS: clear_monsters(game); return true;
    case COK_ECL_SETUP_MONSTER: case COK_ECL_SETUP_MONSTERS: setup_monster(game); return true;
    case COK_ECL_APPROACH: approach(game); return true;
    case COK_ECL_SPRITE_OFF: sprite_off(game); return true;
    case COK_ECL_ENCOUNTER_MENU: encounter_menu(game); return true;
    case COK_ECL_PARLAY: parlay(game); return true;
    case COK_ECL_CHECKPARTY: check_party(game); return true;
    case COK_ECL_PARTYSTRENGTH: party_strength(game); return true;
    case COK_ECL_PARTY_SURPRISE: party_surprise(game); return true;
    case COK_ECL_SURPRISE: surprise(game); return true;
    case COK_ECL_ROB: rob(game); return true;
    case COK_ECL_COMBAT: combat(game); return true;
    default: return false;
    }
}
