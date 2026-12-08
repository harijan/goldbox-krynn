#include "queen.h"

#include "arena.h"
#include "cloud.h"
#include "combat.h"
#include "data.h"
#include "ecl.h"
#include "field.h"
#include "attack.h"
#include "cast.h"
#include "effect.h"
#include "round.h"

#include <stdlib.h>

/* The Dark Queen of Krynn's clouds (part 39): the cloud spells' lay (7fd8:09c4, part 39d), the round's clouds (148f:2817,
 * the drawing's round_clouds: part 39d ages them, Dispel Magic's dispel is 39f's) and the square test (148f:12ab, the
 * drawing's square: part 39e's branches, the cough). The list is combat->clouds (cok_combat_cloud nodes, cloud.h), with Dark
 * Queen's kinds: tile 0x1d stinking, 0x1c Cloud Kill, 0x1b Blade Barrier, 0x46 acid (39g's pools). Cell k of a node (1-9) is
 * its cell plus the step of DS:6341[k] (DS:6189, 6192). */

/* The nodes' pool DS:b3d4 (649e:00a0(0x46): 0x21-byte slots, 1df9:02fc and 03c1). */
enum { QCLOUD_POOL = 0x46 };

/* The cell of node p, k 1-9: x or y. */
static int qcloud_x(const cok_adventure *game, const cok_combat_cloud *p, unsigned k)
{
    const cok_data_segment *D = cok_game_rules(game)->data;
    return p->x + cok_data_s8_at(D, COK_DATA_STEP_X, cok_data_u8_at(D, COK_DATA_CLOUD_CELLS, k));
}

static int qcloud_y(const cok_adventure *game, const cok_combat_cloud *p, unsigned k)
{
    const cok_data_segment *D = cok_game_rules(game)->data;
    return p->y + cok_data_s8_at(D, COK_DATA_STEP_Y, cok_data_u8_at(D, COK_DATA_CLOUD_CELLS, k));
}

static bool qcloud_undefined(cok_adventure *game, const char *what)
{
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", what);
    return false;
}

/* The map's cell x, y (the original's map + 7 + y * 50 + x, written as the cloud's kind or the terrain kept). */
static bool qcloud_set(cok_adventure *game, int x, int y, uint8_t tile)
{
    if (x < 0 || x >= COK_COMBAT_WIDTH || y < 0 || y >= COK_COMBAT_HEIGHT)
        return qcloud_undefined(game, "a cloud's cell is written outside the map (7fd8:09c4, 148f:2817)");
    game->combat.cells[y][x] = tile;
    return true;
}

/* Whether a body not taken back lies at x, y (148f:2817's test on DS:c5d3's entries: the record, x and y). */
static bool qcloud_body_at(const cok_combat *combat, int x, int y)
{
    for (unsigned j = 1; j <= combat->bodies && j <= COK_COMBAT_BODIES; ++j) {
        const cok_combat_body *b = &combat->body[j - 1];
        if (b->character != NULL && b->x == x && b->y == y) return true;
    }
    return false;
}

/* 148f:2766: every remaining node's covered cells take its kind again, in the list's order. */
static bool qcloud_relay(cok_adventure *game)
{
    for (const cok_combat_cloud *p = game->combat.clouds; p != NULL; p = p->next)
        for (unsigned k = 1; k <= 9; ++k)
            if (p->covered[k] && !qcloud_set(game, qcloud_x(game, p, k), qcloud_y(game, p, k), p->tile))
                return false;
    return true;
}

/* 7fd8:09c4, the lay (Stinking Cloud 0x22, Cloud Kill 0x5b, Blade Barrier 0x65; queen_area_handler's): a node for the selected
 * caster at the spell's cell (DS:bd2c, bd49), its level and rounds the caster level (177e:1900, capped); Blade Barrier's rounds
 * times three (a byte). Cells 1 to 4 (0x22, 0x65: kind 0x1d, 0x1b) or 1 to 9 (0x5b: kind 0x1c); each on the map (x 0-0x31, y 0-0x18)
 * keeps the terrain under it (5837:137a, cok_cloud_under), is covered unless that is 0 or a wall (cost 0xff), and a covered cell
 * takes the kind on the map. Its combatant is noted, unless an earlier cell's. The node goes first in the list (DS:c2d6), the
 * screen is centred on the cell (forced), and each combatant noted goes through the square test (148f:12ab(c, save, 0), with a
 * save). No text. */
bool queen_cloud_lay(cok_adventure *game)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    uint8_t spell = game->effects.rolls.spell, level;
    if (!queen_spell_level(game, spell, true, &level)) return false;
    unsigned cells;
    uint8_t kind;
    switch (spell) {
    case 0x22: cells = 4; kind = 0x1d; break;
    case 0x5b: cells = 9; kind = 0x1c; break;
    case 0x65: cells = 4; kind = 0x1b; break;
    default: return qcloud_undefined(game, "a cloud's lay with a spell other than the three (7fd8:09c4's fall-through at 0a53)");
    }
    /* 1df9:02fc takes the node from the pool DS:b3d4 of 0x46 slots (649e:00a0's, set at the start): every node of the list
     * holds one until 148f:2817 or the battle's end frees it. With all in use it gives NULL, and the memset and the fields
     * that follow write the interrupt table at 0000:0000. */
    unsigned used = 0;
    for (const cok_combat_cloud *q = combat->clouds; q != NULL; q = q->next) ++used;
    if (used >= QCLOUD_POOL)
        return qcloud_undefined(game, "a cloud laid with the pool's 0x46 nodes in use: 1df9:02fc gives NULL and 7fd8:09c4 "
                                      "writes the node at 0000:0000");
    cok_combat_cloud *p = calloc(1, sizeof *p);
    if (p == NULL) return qcloud_undefined(game, "out of memory laying a cloud");
    p->caster = game->vm.character;
    p->x = game->spell_x;
    p->y = game->spell_y;
    p->level = level;
    p->age = spell == 0x65 ? (uint8_t)(level * 3) : level;
    p->tile = kind;
    uint8_t occupant[10] = {0}; /* k 1-9: the combatant noted for cell k, 0 for none */
    for (unsigned k = 1; k <= cells; ++k) {
        int x = qcloud_x(game, p, k), y = qcloud_y(game, p, k);
        if (x < 0 || x >= COK_COMBAT_WIDTH || y < 0 || y >= COK_COMBAT_HEIGHT) {
            p->covered[k] = 0; /* off the map: not covered */
            continue;
        }
        uint8_t who, terrain;
        cok_combat_cell(combat, (int8_t)x, (int8_t)y, &who, &terrain);
        for (unsigned j = 1; j < k; ++j)
            if (occupant[j] == who) who = 0;
        occupant[k] = who;
        uint8_t under = cok_cloud_under(game, (int8_t)x, (int8_t)y, terrain);
        if (under != 0 && under >= cok_data_count(rules->data, COK_DATA_TERRAIN, 0)) {
            free(p);
            return qcloud_undefined(game, "terrain past the table is read (7fd8:09c4's 6197 table)");
        }
        p->covered[k] = under != 0 && cok_combat_terrain(rules, under).cost < 0xff;
        p->saved[k] = under;
        if (p->covered[k] && !qcloud_set(game, x, y, kind)) {
            free(p);
            return false;
        }
    }
    p->next = combat->clouds;
    combat->clouds = p;
    if (!cok_arena_centre(game, game->spell_x, game->spell_y, 0xff, 8)) return false;
    for (unsigned k = 1; k <= cells; ++k) {
        if (occupant[k] == 0) continue;
        cok_character *o = combat->combatant[occupant[k]].character;
        if (o == NULL) return qcloud_undefined(game, "a cell's combatant has no record (7fd8:09c4, 148f:12ab's caller)");
        if (!cok_round_square(game, o, true, false)) return false;
    }
    return true;
}

/* 148f:2817, the round's clouds: dispelled false at the round's end, each node whose rounds are 1 or fewer goes, the others
 * lose one (unsigned); dispelled true (Dispel Magic, 39f), each node marked 0xff goes and the others keep theirs. A node that
 * goes puts back each covered cell's kept terrain, or the body's tile where a body (not taken back) lies, and is unlinked and
 * freed. If any went: every node's cells are laid again (2766), "The blade barrier is gone" for a Blade Barrier, then "The acid
 * drains" for acid, else "The air clears a little..." (the bar's notices, 177e:153c). */
bool queen_clouds_age(cok_adventure *game, bool dispelled)
{
    cok_combat *combat = &game->combat;
    bool went = false, blade = false, acid = false;
    cok_combat_cloud *prev = NULL;
    for (cok_combat_cloud *p = combat->clouds, *next; p != NULL; p = next) {
        next = p->next;
        bool keep = dispelled ? p->age != 0xff : p->age > 1;
        if (keep) {
            prev = p;
            if (!dispelled) --p->age;
            continue;
        }
        if (p->tile == 0x46) acid = true;
        if (p->tile == 0x1b) blade = true;
        for (unsigned k = 1; k <= 9; ++k) {
            if (!p->covered[k]) continue;
            int x = qcloud_x(game, p, k), y = qcloud_y(game, p, k);
            uint8_t tile = qcloud_body_at(combat, x, y) ? COK_COMBAT_BODY : p->saved[k];
            if (!qcloud_set(game, x, y, tile)) return false;
        }
        went = true;
        if (prev == NULL)
            combat->clouds = next;
        else
            prev->next = next;
        free(p);
    }
    if (!went) return true;
    if (!qcloud_relay(game)) return false;
    if (blade) cok_arena_notice(game, "The blade barrier is gone");
    cok_arena_notice(game, acid ? "The acid drains" : "The air clears a little...");
    return true;
}

/* 148f:2817 at the round's end: queen_clouds_age (not dispelled). */
bool queen_round_clouds(cok_adventure *game)
{
    return queen_clouds_age(game, false);
}

/* part 39e: the square test (148f:12ab, the drawing's square). The statics are qsquare_ named. */

/* 148f:0512's event 9 for the square (an effect being added: the minor globe's guard may zero the amount). */
static bool qsquare_event9(cok_adventure *game, cok_character *c)
{
    if (cok_effects_dispatch(&game->effects, c, 9)) return true;
    return cok_adventure_effect_failed(game);
}

/* 148f:12ab's 0x1b branch (Blade Barrier, 0x65): the amount is 0xff and event 9 may zero it; then, unless a save (type 4)
 * is made on save, "is cut by knives" (row 10, no wait), the pause and 8d8 with no save. */
static bool qsquare_blade(cok_adventure *game, cok_character *c, bool save)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *r = &game->effects.rolls;
    r->spell = 0x65;
    r->amount16 = 0xff;
    r->amount = 0xff;
    if (!qsquare_event9(game, c)) return false;
    bool cut = r->amount16 != 0 && cok_field_u8(L, c->record, COK_FIELD_ACTIVE) != 0;
    if (cut && save) {
        bool made;
        if (!queen_save(game, c, 4, 0, &made)) return false;
        cut = !made;
    }
    if (!cut) return true;
    if (!cok_arena_say(game, c, "is cut by knives", 10, false)) return false;
    cok_arena_pause(game);
    return queen_cast_damage(game, c, cok_dice_count(&game->vm.seed, 8, 8, &r->dice), 0, false);
}

/* 148f:12ab's 0x1c branch (Cloud Kill, 0x5b) for an active record without the 0x10 flag (+0xc8): by its highest level
 * (+0x91, unsigned): 0 to 4 dies; 5 dies unless a save of type 0 at -4 is made; 6 unless a save of type 0 is made;
 * 7 and up takes 1d10 of damage type 0x88 (no save). Dying: "is Poisoned" (row 10), the pause, the 0x37 added for
 * good (value 0xff), "is killed" (status 6). */
static bool qsquare_cloud_kill(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *r = &game->effects.rolls;
    r->spell = 0x5b;
    if (cok_field_u8(L, c->record, COK_FIELD_ACTIVE) == 0) return true;
    if ((cok_field_u8_at(L, c->record, COK_FIELD_CREATURE_FLAGS, 1) & 0x10) != 0) return true;
    uint8_t level = cok_field_u8(L, c->record, COK_FIELD_HIGHEST_LEVEL);
    if (level >= 7) {
        r->damage_type = 0x88;
        return queen_cast_damage(game, c, cok_dice_count(&game->vm.seed, 1, 10, &r->dice), 0, false);
    }
    bool dies = level <= 4;
    if (level == 5 || level == 6) {
        bool made;
        if (!queen_save(game, c, 0, level == 5 ? 0xfc : 0, &made)) return false;
        dies = !made;
    }
    if (!dies) return true;
    if (!cok_arena_say(game, c, "is Poisoned", 10, false)) return false;
    cok_arena_pause(game);
    if (!queen_add_raw(game, c, 0x37, 0, 0xff, false)) return false;
    return cok_combat_kill(game, c, 6, "is killed");
}

/* 148f:12ab's 0x1d branch (Stinking Cloud, 0x1d; not at the round's end, the caller's test): the spell 0x22. Skipped for an
 * undead record (the word +0x5c), one holding 0x1f or 0x8f, or with 0x18 in its +0xc8. Else a type 0 save: made, 0x1e (cough)
 * for 1d4 + 1 minutes with value 0xff, its handler run at once with no node (the spell being cast is then lost: "lost a
 * spell", forgotten, the turn ended); failed, 0x1f (nausea, held) the same way with its node. The selected member is kept. */
static bool qsquare_stinking(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_rolls *r = &game->effects.rolls;
    r->spell = 0x22;
    if (cok_combat_field_word(rules, c->record, COK_FIELD_UNDEAD) != 0) return true;
    if (cok_character_find_effect(c, 0x1f) != NULL || cok_character_find_effect(c, 0x8f) != NULL) return true;
    if ((cok_field_u8_at(L, c->record, COK_FIELD_CREATURE_FLAGS, 1) & 0x18) != 0) return true;
    bool made;
    if (!queen_save(game, c, 0, 0, &made)) return false;
    uint8_t *selected = game->vm.character;
    bool ok;
    if (made) {
        uint16_t minutes = (uint16_t)(cok_dice(&game->vm.seed, 1, 4) + 1);
        ok = cok_cast_add_effect(game, c, 0x1e, minutes, 0xff, false, 0, true, "starts to cough");
        if (ok && cok_character_find_effect(c, 0x1e) != NULL) {
            /* 0x1e's handler reads no node (148f:1431's unset local is passed). */
            ok = cok_effects_run(&game->effects, c, 0x1e, NULL) || cok_adventure_effect_failed(game);
            if (ok && c->combat != NULL && c->combat->spell > 0) ok = lost_spell(game, c);
        }
    } else {
        uint16_t minutes = (uint16_t)(cok_dice(&game->vm.seed, 1, 4) + 1);
        ok = cok_cast_add_effect(game, c, 0x1f, minutes, 0xff, false, 0, false, "chokes and gags from nausea");
        cok_effect *node = ok ? cok_character_find_effect(c, 0x1f) : NULL;
        if (ok && node != NULL)
            ok = cok_effects_run(&game->effects, c, 0x1f, node) || cok_adventure_effect_failed(game);
    }
    game->vm.character = selected;
    return ok;
}

/* The square's kind (the marks' last 0x1b, 0x1c or 0x1d; 148f:12ab's first branch): the screen centred on c when its footprint
 * is not all on the view and the actions are shown (5837:0626, 0846), the damage type 8, then the kind's branch. */
static bool qsquare_kind(cok_adventure *game, cok_character *c, bool save, uint8_t kind)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    bool whole;
    if (!cok_combat_visible(combat, rules, c->record, true, &whole)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", "a footprint past the table (6beb:06ef, 5837:0626)");
        return false;
    }
    if (!whole && combat->show_actions &&
        !cok_arena_centre(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 0xff, 8))
        return false;
    game->effects.rolls.damage_type = 8;
    switch (kind) {
    case 0x1b: return qsquare_blade(game, c, save);
    case 0x1c: return qsquare_cloud_kill(game, c);
    case 0x1d: return qsquare_stinking(game, c);
    default: return true;
    }
}

/* 148f:12ab's acid (the marks' 0x46, after everything: for any kind, and with no kind (a pool alone)): 1d6 of acid (type 0x100,
 * the byte 0 as part 37h's acid does), no save. 16b4 leaves DS:bebd 0x100 (37h's 78e4 routine puts it back; 12ab does not). */
static bool qsquare_acid(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    r->damage_type = 0;
    uint16_t amount = cok_dice_count(&game->vm.seed, 1, 6, &r->dice);
    return queen_cast_damage_typed(game, c, amount, 0, false, 0x100);
}

/* 148f:12ab (rec, save, round_end): a record that can act (+0x18b) reads its footprint's marks (cok_combat_marks, probe 8:
 * 5837:0bd1) with the image flag set; a Blade Barrier, Cloud Kill or Stinking Cloud mark (not a Stinking Cloud at the round's
 * end) runs its branch (qsquare_kind), then the acid mark (0x46) its damage. save is the caller's (the party's step: true). */
bool queen_square(cok_adventure *game, cok_character *c, bool save, bool round_end)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_rolls *r = &game->effects.rolls;
    if (cok_field_u8(L, c->record, COK_FIELD_ACTIVE) == 0) return true;
    r->images = 1;
    uint8_t kind;
    bool acid;
    if (!cok_combat_marks(&game->combat, rules, c->record, 8, &kind, &acid)) {
        r->images = 0;
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", "a size past the footprints is read after them (6beb:0c9d)");
        return false;
    }
    bool ok = true;
    if (kind != 0 && (kind != 0x1d || !round_end)) ok = qsquare_kind(game, c, save, kind);
    r->images = 0;
    if (!ok) return false;
    return !acid || qsquare_acid(game, c);
}

/* part 39g: the KAPAK's acid pool of one cell (78e4:2b7e, from 0x9c's nine cells: queen_effect.c's acid_pools). A node of
 * kind 0x46 for the holder c goes first in the list (DS:c2d6), its rounds 1d6 (the draw comes before the cell's reads),
 * its level 0. Cell 1 is the cell x, y: its terrain under it (cok_cloud_under) is saved, and it is covered unless that is 0
 * or a wall (cost 0xff). The map cell takes 0x46 whether covered or not (the covered write in the original is the same
 * byte). The arena is centred on c (forced, margin 8): the original's last call, once per pool. No text. */
bool queen_acid_pool(cok_adventure *game, cok_character *c, int x, int y)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    /* 1df9:02fc takes the node from the pool of 0x46 slots, as queen_cloud_lay's check says: 0x9c's nine pools may run it out. */
    unsigned used = 0;
    for (const cok_combat_cloud *q = combat->clouds; q != NULL; q = q->next) ++used;
    if (used >= QCLOUD_POOL)
        return qcloud_undefined(game, "an acid pool laid with the pool's 0x46 nodes in use: 1df9:02fc gives NULL and 78e4:2b7e "
                                      "writes the node at 0000:0000");
    cok_combat_cloud *p = calloc(1, sizeof *p);
    if (p == NULL) return qcloud_undefined(game, "out of memory laying an acid pool");
    p->caster = c->record;
    p->x = (int8_t)x;
    p->y = (int8_t)y;
    p->tile = QCLOUD_POOL;
    p->level = 0;
    p->age = cok_dice(&game->vm.seed, 1, 6);
    uint8_t terrain = combat->cells[y][x];
    if (terrain >= cok_data_count(rules->data, COK_DATA_TERRAIN, 0)) {
        free(p);
        return qcloud_undefined(game, "terrain past the table is read (78e4:2b7e's 6197 table)");
    }
    uint8_t under = cok_cloud_under(game, (int8_t)x, (int8_t)y, terrain);
    if (under != 0 && under >= cok_data_count(rules->data, COK_DATA_TERRAIN, 0)) {
        free(p);
        return qcloud_undefined(game, "terrain past the table is read under an acid pool (78e4:2b7e's 6197 table)");
    }
    p->covered[1] = under != 0 && cok_combat_terrain(rules, under).cost < 0xff;
    p->saved[1] = under;
    if (!qcloud_set(game, x, y, QCLOUD_POOL)) {
        free(p);
        return false;
    }
    p->next = combat->clouds;
    combat->clouds = p;
    return cok_arena_centre(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 0xff, 8);
}
