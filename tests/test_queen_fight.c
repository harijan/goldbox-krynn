/* The Dark Queen of Krynn's battle where it differs from Champions' and Death
 * Knights' (dqk 52db:4dd2, 4d50, the computer flags and leadership before 59c7:1dd7;
 * its var 0x36, FLED): on records made by hand in its layout, the game opened on
 * DQKAssets/ (skipped without). */
#include "adventure.h"
#include "arena.h"
#include "attack.h"
#include "cast.h"
#include "cloud.h"
#include "combat.h"
#include "dark_queen.h"
#include "data.h"
#include "dark_queen.h"
#include "ecl.h"
#include "effect.h"
#include "party.h"
#include "queen.h"
#include "queen_levels.h"
#include "queen_view.h"
#include "round.h"
#include "rules.h"
#include "step.h"
#include "treasure.h"
#include "vga.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static const cok_rules *const R = &cok_rules_dark_queen;
static cok_adventure game;
static char log_text[1 << 14];

#define LOGGED(text) (strstr(log_text, text) != NULL)

static void log_line(cok_adventure *g, const char *kind, const char *text, void *context)
{
(void)g, (void)context;
    size_t used = strlen(log_text);
    snprintf(log_text + used, sizeof log_text - used, "%s: %s;", kind, text);
}

static int no_key(void *context)
{
    (void)context;
    return -1;
}

/* A seed whose first d(sides) rolls are in their bounds (the triples: sides, low, high). */
static uint32_t seed_from(unsigned n, const unsigned *triples)
{
    for (uint32_t start = 1;; ++start) {
        uint32_t seed = start;
        bool ok = true;
        for (unsigned i = 0; i < n && ok; ++i) {
            unsigned d = cok_dice(&seed, 1, (uint8_t)triples[3 * i]);
            ok = d >= triples[3 * i + 1] && d <= triples[3 * i + 2];
        }
        if (ok) return start;
    }
}

/* A party record in Dark Queen's layout, named by a letter: fighting level 3 (its class
 * level 1), hostile or not, an NPC (the flag 0x80 at +0x9b) or not, intelligence 10. */
static cok_character *record(char name, uint8_t hostile, int npc)
{
    const cok_character_layout *L = R->character;
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL && cok_party_append(&game.party, c));
    char text[2] = {name, '\0'}; /* Dark Queen's name is a C string */
    cok_field_set_name(L, c->record, text, 1);
    cok_field_set8(L, c->record, COK_FIELD_HOSTILE, hostile);
    cok_field_set8(L, c->record, COK_FIELD_NPC, npc ? 0x80 : 0);
    cok_field_set8_at(L, c->record, COK_FIELD_SCORE, COK_SCORE_INTELLIGENCE, 10);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 1, 3);
    cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, 10);
    return c;
}

static uint8_t computer(cok_character *c)
{
    return cok_field_u8(R->character, c->record, COK_FIELD_COMPUTER);
}

/* Leadership (dqk 52db:4dd2): the computer flags (+0x18c: 1 for a hostile, 0x80 for an NPC,
 * 0 else) before the leaders; a leader of order 1 (chance 20) leads the NPC on a roll below
 * 20 (no announcement: nothing logged), and the NPC's flag then clears; a roll of 60 leads
 * nothing and the flag holds. Dark Queen's 4d50 keeps no chance from one knight to the next
 * (its own frame): a knight of no order stops the run, where dkk's would use the last chance. */
static void test_leadership(void)
{
    const cok_character_layout *L = R->character;
    for (int lead = 0; lead < 2; ++lead) {
        cok_party_free(&game.party);
        log_text[0] = '\0';
        game.vm.status = COK_ECL_OK;
        cok_character *a = record('A', 0, 0), *n = record('N', 0, 1), *m = record('M', 1, 0);
        cok_field_set8(L, a->record, COK_FIELD_KNIGHT_ORDER, 1);
        const unsigned lead_dice[] = {100, 1, 19};
        const unsigned hold_dice[] = {100, 60, 100};
        game.vm.seed = seed_from(1, lead ? lead_dice : hold_dice);
        CHECK(cok_combat_leadership(&game) == true);
        CHECK(game.vm.status == COK_ECL_OK && strstr(log_text, "print:") == NULL);
        CHECK(computer(m) == 1);
        CHECK(computer(n) == (lead ? 0 : 0x80));
        CHECK(computer(a) == 0);
    }
    /* A leader of order 1 (its chance 20) does not lead the NPC on 100; then a leader of no
     * order: Dark Queen's chance is not kept from one call to the next, so it stops. */
    cok_party_free(&game.party);
    game.vm.status = COK_ECL_OK;
    cok_character *a = record('A', 0, 0), *b = record('B', 0, 0), *n = record('N', 0, 1);
    cok_field_set8(L, a->record, COK_FIELD_KNIGHT_ORDER, 1);
    cok_field_set8(L, b->record, COK_FIELD_KNIGHT_ORDER, 0);
    const unsigned dice[] = {100, 60, 100};
    game.vm.seed = seed_from(1, dice);
    CHECK(!cok_combat_leadership(&game) && game.vm.status == COK_ECL_UNDEFINED &&
          strstr(game.error, "52db:4d50") != NULL && computer(n) == 0x80);
    game.vm.status = COK_ECL_OK;
    cok_party_free(&game.party);
}

/* Dark Queen's var 0x36 is FLED (59c7:1e3e clears it, 52db:2aef sets it). */
static void test_fled(void)
{
    CHECK(cok_ecl_has_var(R, COK_VAR_FLED) && R->ecl.vars[COK_VAR_FLED].address == 0x36);
    cok_ecl_set_var(&game.vm, COK_VAR_FLED, 1);
    CHECK(cok_ecl_var(&game.vm, COK_VAR_FLED) == 1);
    cok_ecl_set_var(&game.vm, COK_VAR_FLED, 0);
    CHECK(cok_ecl_var(&game.vm, COK_VAR_FLED) == 0);
}

/* The combat records (dqk 59c7:0f7b, its combat block): the party's direction's quadrant
 * (2 for direction 4), +4 for a hostile one; effect 0xd5 faces 2 whoever it is on; the
 * records past the party's size are not_party (block +0x14); every record is in_battle
 * (block +0x17); an NPC past the party gets the party size's byte + 0x80 (0f7b:10b1 reads
 * var 0x20); and with var 0x3c set, effect 0x95 goes to each record that is not hostile. */
static void test_combat_records(void)
{
    const cok_character_layout *L = R->character;
    const cok_combat_block *B = R->combat.combat_block;
    CHECK(B != NULL && B->spell == 0x00 && B->facing == 0x0a && B->not_party == 0x14 &&
          B->in_battle == 0x17 && B->fleeing == 0x15);
    CHECK(cok_rules_champions.combat.combat_block == NULL &&
          cok_rules_death_knights.combat.combat_block == NULL);
    for (int gate = 0; gate < 2; ++gate) {
        cok_party_free(&game.party);
        game.vm.status = COK_ECL_OK;
        game.vm.direction = 4;
        cok_ecl_set_var(&game.vm, COK_VAR_PARTY_SIZE, 1);
        cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, (uint16_t)gate);
        cok_character *a = record('A', 0, 0), *n = record('N', 0, 1), *m = record('M', 1, 0);
        cok_character *x = record('X', 0, 0);
        cok_effect *fx = cok_character_add_effect(m, B->facing_effect, 0, 0, false);
        CHECK(fx != NULL);
        char error[300] = "";
        CHECK(cok_combat_records(&game, error, sizeof error));
        uint8_t quadrant = cok_data_u8_at(R->data, COK_DATA_QUADRANT_DIRECTIONS, 2);
        CHECK(a->combat->facing == quadrant && a->combat->not_party == 0);
        CHECK(n->combat->not_party == 1 && n->combat->facing == quadrant);
        CHECK(m->combat->facing == 2 && m->combat->not_party == 1);
        CHECK(x->combat->not_party == 1 && x->combat->in_battle == 1);
        CHECK(a->combat->in_battle == 1 && n->combat->in_battle == 1 && m->combat->in_battle == 1);
        CHECK(cok_field_u8(L, n->record, COK_FIELD_NPC) == 0x81);
        CHECK((cok_character_find_effect(a, B->gate_effect) != NULL) == (gate != 0));
        CHECK((cok_character_find_effect(n, B->gate_effect) != NULL) == (gate != 0));
        CHECK(cok_character_find_effect(m, B->gate_effect) == NULL);
    }
    /* Without the effect a hostile record faces the quadrant plus 4. */
    cok_party_free(&game.party);
    game.vm.direction = 4;
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 0);
    cok_character *h = record('H', 1, 0);
    char error[300] = "";
    CHECK(cok_combat_records(&game, error, sizeof error));
    CHECK(h->combat->facing == (cok_data_u8_at(R->data, COK_DATA_QUADRANT_DIRECTIONS, 2) + 4) % 8);
    cok_party_free(&game.party);
}

/* The aging report (dqk 5045:012f, the battle's end: rounds()'s aging_unported) is a cited stop
 * when effects.aging is set (the year's pass_time, 1396:0368), and the battle goes on past it when
 * not. The battle is over before its first round (COK_COMBAT_WON), so the stop is the one after
 * the loop; the battle's end (cok_combat_end) is run only when the report is not due. */
static void test_aging(void)
{
    for (int aged = 0; aged < 2; ++aged) {
        cok_party_free(&game.party);
        log_text[0] = '\0';
        game.vm.status = COK_ECL_OK;
        game.vm.abort = false;
        game.error[0] = '\0';
        game.combat_stub = COK_COMBAT_WON;
        game.effects.aging = aged != 0;
        /* A 3D area's battle ground: DUNGCOM's set 4 (test_dark_queen's arena_tiles). */
        cok_ecl_set_var(&game.vm, COK_VAR_3D, 1);
        game.wall_ids[0] = 4;
        /* Active (+0x18b 1): a record not active is a body, placed on its cell (1c0d). */
        const cok_character_layout *L = R->character;
        cok_field_set8(L, record('A', 0, 0)->record, COK_FIELD_ACTIVE, 1);
        cok_field_set8(L, record('B', 0, 0)->record, COK_FIELD_ACTIVE, 1);
        bool ok = cok_combat_battle(&game);
        if (aged) {
            CHECK(!ok && game.vm.status == COK_ECL_UNPORTED);
            CHECK(strstr(game.error, "the aging report") != NULL &&
                  strstr(game.error, "dqk 5045:012f") != NULL);
            CHECK(strstr(log_text, "combat: won;") != NULL);
        } else {
            CHECK(ok && game.vm.status == COK_ECL_OK && game.error[0] == '\0');
            CHECK(strstr(log_text, "combat: won;") != NULL);
        }
    }
    game.effects.aging = false;
    game.wall_ids[0] = 0;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 0);
    game.combat_stub = COK_COMBAT_UNPORTED;
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    cok_party_free(&game.party);
}

/* A record as a combatant at x, y on the battle's map (test_dark_queen's place), with a combat
 * record of its own, its footprint of size cells (place: 1). */
static void place_sized(cok_character *c, int8_t x, int8_t y, uint8_t size)
{
    cok_combat *k = &game.combat;
    c->combat = calloc(1, sizeof *c->combat);
    CHECK(c->combat != NULL);
    cok_combatant *e = &k->combatant[k->count];
    e->x = x;
    e->y = y;
    e->size = size;
    e->character = c;
    ++k->count;
    k->combatant[k->count].size = 0;
    k->combatant[k->count].character = NULL;
    CHECK(cok_combat_occupy(k, R));
}
static void place(cok_character *c, int8_t x, int8_t y)
{
    place_sized(c, x, y, 1);
}

/* An empty battle: the floor everywhere, no combatant but the one that count 1 leaves (combatant 0
 * is no one's), no party, nothing listed, no one yelled. */
static void battle_clear(void)
{
    cok_combat *k = &game.combat;
    memset(k->cells, COK_COMBAT_FLOOR, sizeof k->cells);
    memset(k->occupant, 0, sizeof k->occupant);
    memset(k->combatant, 0, sizeof k->combatant);
    memset(k->enemies, 0, sizeof k->enemies);
    k->count = 1;
    /* The bodies' table is cleared too (the battle's setup clears only its count; a stale entry
     * would be a freed record's address here). */
    k->bodies = 0;
    memset(k->body, 0, sizeof k->body);
    k->listed_count = 0;
    k->see_all = 0;
    k->yelled = NULL;
    cok_party_free(&game.party);
}

/* The seed after n draws of d(sides) from seed, and the n-th draw's value (n from 1). */
static uint32_t after_draws(uint32_t seed, unsigned n, uint8_t sides)
{
    for (unsigned i = 0; i < n; ++i) cok_dice(&seed, 1, sides);
    return seed;
}

static uint8_t draw_number(uint32_t seed, unsigned n, uint8_t sides)
{
    seed = after_draws(seed, n - 1, sides);
    return cok_dice(&seed, 1, sides);
}

/* The pick of a target with flag (dqk 52db:3d9e, Dark Queen's pick_tries_listed): one draw first,
 * not used, then as many tries as listed. Three enemies, the first pick found: the seed is after
 * two draws (the unused one and the pick), and the target is the pick's combatant. With 20 listed
 * and the first of them yelled at (c holds effect 0x8c, COK_EFFECT_YELLED_AT), the yell takes the
 * head at tries 19 with no draw: the seed is after the unused draw only. With 19 listed the yell
 * does not apply: the try's pick is a draw, and a pick other than the head comes up here. */
static void test_pick_listed(void)
{
    cok_combat *k = &game.combat;
    bool found = false;
    battle_clear();
    cok_character *c = record('C', 0, 0);
    place(c, 5, 5);
    place(record('A', 1, 0), 8, 5);
    place(record('B', 1, 0), 5, 8);
    place(record('D', 1, 0), 2, 5);
    game.vm.seed = 0x1234;
    uint32_t want = after_draws(game.vm.seed, 2, 3);
    uint8_t pick = draw_number(game.vm.seed, 2, 3);
    CHECK(cok_combat_pick_target(&game, c, 0xff, true, false, &found) && found);
    CHECK(game.vm.seed == want);
    CHECK(c->combat->target == k->combatant[k->enemies[pick]].character->record);

    for (int listed = 20; listed >= 19; --listed) {
        battle_clear();
        c = record('C', 0, 0);
        place(c, 25, 12);
        cok_character *first = NULL;
        for (int i = 0; i < 20; ++i) {
            cok_character *m = record('M', 1, 0);
            place(m, (int8_t)(2 + i), 2);
            if (i == 0) first = m;
        }
        CHECK(cok_character_add_effect(c, 0x8c, 0, 0, false) != NULL);
        k->yelled = first->record;
        if (listed == 19) k->combatant[21].size = 0; /* the twentieth monster is not listed */
        /* A seed whose second draw, the pick of 19, is not the head (the 19 case only). */
        uint32_t seed = 1;
        while (draw_number(seed, 2, 19) == 1) ++seed;
        game.vm.seed = seed;
        found = false;
        if (listed == 20) {
            want = after_draws(seed, 1, 20);
            CHECK(cok_combat_pick_target(&game, c, 0xff, true, false, &found) && found);
            CHECK(game.vm.seed == want && c->combat->target == first->record);
        } else {
            want = after_draws(seed, 2, 19);
            uint8_t p = draw_number(seed, 2, 19);
            CHECK(cok_combat_pick_target(&game, c, 0xff, true, false, &found) && found);
            CHECK(game.vm.seed == want);
            CHECK(c->combat->target == k->combatant[k->enemies[p]].character->record);
            CHECK(c->combat->target != first->record);
        }
    }
    battle_clear();
}

/* The geometry of the battle's lists on a made-up map (dqk 5d71's routines, identical to the
 * shared ones: 0328 sight, 048f in_arc, 07d7 the list, 0b26 the distance, 5837:16dd the direction).
 * The map is floor with a wall at 11, 10 (value 1 of DS:6197: cost 255, eye 1, block 2, which
 * blocks the sight past eye 1). C is at 10, 10; A at 12, 10, behind the wall; B at 9, 8; D at
 * 13, 13. */
static void test_geometry(void)
{
    cok_combat *k = &game.combat;
    battle_clear();
    cok_character *c = record('C', 0, 0);
    cok_character *a = record('A', 1, 0), *b = record('B', 1, 0), *d = record('D', 1, 0);
    place(c, 10, 10);
    place(a, 12, 10);
    place(b, 9, 8);
    place(d, 13, 13);
    k->cells[10][11] = 1;
    /* The sight: the wall stops it at its cell (11, 10) after one step (2 half cells); with
     * see_all, the sight goes on to 12, 10 at 4 half cells. */
    int8_t x1 = 12, y1 = 10;
    uint16_t range = 0xff;
    bool seen = true;
    CHECK(cok_combat_sight(k, R, 10, 10, &x1, &y1, &range, &seen) && !seen);
    CHECK(x1 == 11 && y1 == 10 && range == 2);
    k->see_all = 1;
    x1 = 12;
    y1 = 10;
    range = 0xff;
    CHECK(cok_combat_sight(k, R, 10, 10, &x1, &y1, &range, &seen) && seen && range == 4);
    k->see_all = 0;
    /* The list: A is hidden, so B (5 half cells, north) and D (9, south-east) are listed nearest
     * first, in the order of the combatants and the directions 0 and 3. */
    uint8_t n = 0;
    CHECK(cok_combat_side_list(&game, c, 0xff, false, true, &n) && n == 2);
    CHECK(k->enemies[1] == 3 && k->enemies[2] == 4);
    CHECK(k->listed[1].distance == 5 && k->listed[1].direction == 0);
    CHECK(k->listed[2].distance == 9 && k->listed[2].direction == 3);
    /* The distance sees all: A at 4 half cells, so 2 cells; D 9, so 4. Its list holds C too (at 0,
     * the origin's own cell), so the count is 4; entry 1's index is put back after it (B's again),
     * and the count is not. */
    uint8_t dist = 0;
    CHECK(cok_combat_distance(k, R, c->record, a->record, &dist) && dist == 2);
    CHECK(cok_combat_distance(k, R, c->record, d->record, &dist) && dist == 4);
    CHECK(cok_combat_distance(k, R, c->record, b->record, &dist) && dist == 2);
    CHECK(k->listed[1].index == 3 && k->listed_count == 4);
    /* The direction of each wedge: a combatant four cells off on each of the eight lines. */
    static const int dx[8] = {0, 1, 1, 1, 0, -1, -1, -1}, dy[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    battle_clear();
    cok_character *ring[8];
    c = record('C', 0, 0);
    place(c, 10, 10);
    for (unsigned w = 0; w < 8; ++w) {
        ring[w] = record('W', 1, 0);
        place(ring[w], (int8_t)(10 + 4 * dx[w]), (int8_t)(10 + 4 * dy[w]));
    }
    for (unsigned w = 0; w < 8; ++w) {
        uint8_t dir = 9;
        CHECK(cok_combat_direction(k, c, ring[w], &dir) && dir == w);
    }
    /* The arcs' corners: each neighbour of the combatant is in its own arc (and the cell itself)
     * and not in the opposite one. */
    for (unsigned w = 0; w < 8; ++w) {
        bool in = false;
        int8_t ahead_x = (int8_t)(10 + dx[w]), ahead_y = (int8_t)(10 + dy[w]);
        int8_t behind_x = (int8_t)(10 - dx[w]), behind_y = (int8_t)(10 - dy[w]);
        CHECK(cok_combat_in_arc(10, 10, ahead_x, ahead_y, (uint8_t)w, &in) && in);
        CHECK(cok_combat_in_arc(10, 10, 10, 10, (uint8_t)w, &in) && in);
        CHECK(cok_combat_in_arc(10, 10, behind_x, behind_y, (uint8_t)w, &in) && !in);
    }
    /* North's corner: (11, 8) is in the arc, (12, 8) is not; (9, 8) is, (8, 8) is not. */
    bool in = false;
    CHECK(cok_combat_in_arc(10, 10, 11, 8, 0, &in) && in);
    CHECK(cok_combat_in_arc(10, 10, 12, 8, 0, &in) && !in);
    CHECK(cok_combat_in_arc(10, 10, 9, 8, 0, &in) && in);
    CHECK(cok_combat_in_arc(10, 10, 8, 8, 0, &in) && !in);
    battle_clear();
}

/* The computer's spell choice (dqk 5bb8:0306, queen_ai.c): it casts nothing when fleeing, when var
 * COK_VAR_NO_MAGIC is set, when it may not cast, or when it is a monster with Magic off; and nothing
 * with no memorised spell (no draw). A monster with Magic on, and an NPC (+0x9b 0x80) even with
 * Magic off, go on to the choice, which is no stop: with the bytes at +0xce empty it casts nothing. */
static void test_spell_choice(void)
{
    battle_clear();
    cok_character *m = record('M', 1, 0);
    place(m, 8, 5);
    cok_character *n = record('N', 0, 1);
    n->combat = calloc(1, sizeof *n->combat);
    CHECK(n->combat != NULL);
    bool cast = true;
    m->combat->may_cast = 1;
    game.combat.magic_on = false;
    cok_ecl_set_var(&game.vm, COK_VAR_NO_MAGIC, 0);
    /* Refusals: Magic off for a monster; fleeing; the var; may_cast 0 (with Magic on). */
    CHECK(queen_spell_choice(&game, m, &cast) && !cast && game.vm.status == COK_ECL_OK);
    m->combat->fleeing = 1;
    game.combat.magic_on = true;
    CHECK(queen_spell_choice(&game, m, &cast) && !cast && game.vm.status == COK_ECL_OK);
    m->combat->fleeing = 0;
    cok_ecl_set_var(&game.vm, COK_VAR_NO_MAGIC, 1);
    CHECK(queen_spell_choice(&game, m, &cast) && !cast && game.vm.status == COK_ECL_OK);
    cok_ecl_set_var(&game.vm, COK_VAR_NO_MAGIC, 0);
    m->combat->may_cast = 0;
    CHECK(queen_spell_choice(&game, m, &cast) && !cast && game.vm.status == COK_ECL_OK);
    /* Past them: the choice, a cited stop, for a monster with Magic on, and for an NPC with it
     * off. */
    m->combat->may_cast = 1;
    CHECK(queen_spell_choice(&game, m, &cast) && !cast && game.vm.status == COK_ECL_OK);
    game.combat.magic_on = false;
    n->combat->may_cast = 1;
    CHECK(queen_spell_choice(&game, n, &cast) && !cast && game.vm.status == COK_ECL_OK);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.combat.magic_on = false;
    battle_clear();
}

/* Slot 1's dice of c in Dark Queen's layout: count and sides, and the damage bonus (177e:0be2's
 * +0x192, +0x194, +0x196 for slot 1). */
static void dice(cok_character *c, uint8_t count, uint8_t sides, int8_t bonus)
{
    const cok_character_layout *L = R->character;
    c->record[cok_field_offset_unchecked(L, COK_FIELD_DICE, 0, 1)] = count;
    c->record[cok_field_offset_unchecked(L, COK_FIELD_DICE_SIDES, 0, 1)] = sides;
    c->record[cok_field_offset_unchecked(L, COK_FIELD_DAMAGE_BONUS, 0, 1)] = (uint8_t)bonus;
}

/* Dark Queen's to-hit bonus (dqk 148f:1771's step 4): a party member's var 0x2f plus the
 * difficulty's adjustment (1 +2, 2 +1, 3 0, 4 -1, 5 -2), a monster's var 0x01 with none. The roll
 * is 8 and thac0 10: a party member at difficulty 1 hits AC 20, at 5 hits 16 but not 20. A monster
 * with var 0x01 1 hits 19 but not 20, even at difficulty 1. A 17 that hits is critical (DS:c6b9), a
 * 17 that misses is not. */
static void test_hit_bonus(void)
{
    battle_clear();
    cok_character *a = record('A', 0, 0), *m = record('M', 1, 0);
    place(a, 5, 5);
    place(m, 6, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_THAC0, 10);
    cok_field_set8(R->character, m->record, COK_FIELD_THAC0, 10);
    cok_ecl_set_var(&game.vm, COK_VAR_HIT_PARTY, 0);
    cok_ecl_set_var(&game.vm, COK_VAR_HIT_MONSTERS, 0);
    const unsigned eight[] = {20, 8, 8}, seventeen[] = {20, 17, 17};
    const struct { uint8_t difficulty, ac; bool hit; } party[] = {
        {1, 20, true}, {5, 20, false}, {5, 16, true}};
    for (size_t i = 0; i < sizeof party / sizeof *party; ++i) {
        cok_ecl_set_var(&game.vm, COK_VAR_DIFFICULTY, party[i].difficulty);
        game.vm.seed = seed_from(1, eight);
        bool hit = !party[i].hit;
        CHECK(cok_combat_hit(&game, a, m, party[i].ac, &hit) && hit == party[i].hit);
    }
    cok_ecl_set_var(&game.vm, COK_VAR_DIFFICULTY, 1);
    cok_ecl_set_var(&game.vm, COK_VAR_HIT_MONSTERS, 1);
    game.vm.seed = seed_from(1, eight);
    bool hit = false;
    CHECK(cok_combat_hit(&game, m, a, 19, &hit) && hit);
    game.vm.seed = seed_from(1, eight);
    CHECK(cok_combat_hit(&game, m, a, 20, &hit) && !hit);
    /* A 17: critical when it hits (AC 27 with thac0 10 and no bonus at difficulty 3), not when it
     * misses (AC 28). */
    cok_ecl_set_var(&game.vm, COK_VAR_DIFFICULTY, 3);
    cok_ecl_set_var(&game.vm, COK_VAR_HIT_MONSTERS, 0);
    game.effects.rolls.critical = false;
    game.vm.seed = seed_from(1, seventeen);
    CHECK(cok_combat_hit(&game, a, m, 27, &hit) && hit && game.effects.rolls.critical);
    game.vm.seed = seed_from(1, seventeen);
    CHECK(cok_combat_hit(&game, a, m, 28, &hit) && !hit && !game.effects.rolls.critical);
    cok_ecl_set_var(&game.vm, COK_VAR_DIFFICULTY, 1);
    battle_clear();
}

/* Dark Queen's damage roll (dqk 52db:01dd): a total below 0 is 0 (1d4 with bonus -5 is not a
 * wrapped byte, in amount16 or amount). A thief's backstab multiplies the word: 2 at level 1, 5 at
 * level 13 and at 17 (capped), 5 for level 0 by effect 0xbe, and 5 for level 0x80 (a non-zero
 * level, unsigned: 52db:278f's test and 01dd's zero-extended level). A target at 255 hit points with 300 dealt (a word)
 * dies (status 6). */
static void test_damage(void)
{
    battle_clear();
    cok_character *a = record('A', 0, 0), *t = record('T', 1, 0);
    place(a, 5, 5);
    place(t, 6, 5);
    dice(a, 1, 4, -5);
    game.vm.seed = seed_from(1, (const unsigned[]){4, 1, 4});
    uint32_t seed = game.vm.seed;
    CHECK(cok_combat_damage_roll(&game, a, t, 1) && game.effects.rolls.amount16 == 0 &&
          game.effects.rolls.amount == 0);
    CHECK(game.vm.seed == after_draws(seed, 1, 4));
    /* The backstab: the target hit twice, a square away and turned to face the attacker. */
    struct { uint8_t level; bool effect; int16_t times; } thieves[] = {
        {1, false, 2}, {13, false, 5}, {17, false, 5}, {0, true, 5}, {0x80, false, 5}};
    for (size_t i = 0; i < sizeof thieves / sizeof *thieves; ++i) {
        battle_clear();
        a = record('A', 0, 0);
        place(a, 5, 5);
        t = record('T', 1, 0);
        place(t, 6, 5);
        dice(a, 1, 4, 0);
        cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 6, thieves[i].level);
        if (thieves[i].effect) CHECK(cok_character_add_effect(a, 0xbe, 0, 0, false) != NULL);
        t->combat->hits = 2;
        uint8_t d;
        CHECK(cok_combat_direction(&game.combat, a, t, &d));
        t->combat->facing = d;
        game.vm.seed = seed_from(1, (const unsigned[]){4, 3, 3});
        CHECK(cok_combat_damage_roll(&game, a, t, 1) &&
              game.effects.rolls.amount16 == 3 * thieves[i].times);
    }
    battle_clear();
    t = record('T', 1, 0);
    place(t, 6, 5);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 255);
    CHECK(cok_combat_damage(&game.combat, t, R, 300, 0) &&
          cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 6 &&
          cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0);
    battle_clear();
}

/* Dark Queen's ranger (dqk 78e4:1aa2, 0x69, at the damage): the holder's target within a square of
 * creature flag 0 bit 3 takes the holder's ranger level (10 here) more on the word, and the byte
 * amount with it. Two squares away, or no bit 3, gives the roll alone. The word: 250 + 10 is 260,
 * amount 4. A removal changes nothing. A NULL target within a square fails, cited (0000:00c7). */
static void test_ranger(void)
{
    game.effects.in_battle = true;
    battle_clear();
    cok_character *a = record('A', 0, 0), *t = record('T', 1, 0);
    place(a, 5, 5);
    place(t, 6, 5);
    dice(a, 1, 4, 0);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 4, 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 8);
    CHECK(cok_character_add_effect(a, 0x69, 0, 0, false) != NULL);
    a->combat->target = t->record;
    game.vm.seed = seed_from(1, (const unsigned[]){4, 3, 3});
    CHECK(cok_combat_damage_roll(&game, a, t, 1) && game.effects.rolls.amount16 == 13 &&
          game.effects.rolls.amount == 13);
    /* Two squares away, and a target without bit 3: the roll alone. */
    for (int k = 0; k < 2; ++k) {
        battle_clear();
        a = record('A', 0, 0);
        place(a, 5, 5);
        t = record('T', 1, 0);
        place(t, k == 0 ? 7 : 6, 5);
        if (k == 1) cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 0);
        else cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 8);
        cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 4, 10);
        CHECK(cok_character_add_effect(a, 0x69, 0, 0, false) != NULL);
        a->combat->target = t->record;
        dice(a, 1, 4, 0);
        game.vm.seed = seed_from(1, (const unsigned[]){4, 3, 3});
        CHECK(cok_combat_damage_roll(&game, a, t, 1) && game.effects.rolls.amount16 == 3 &&
              game.effects.rolls.amount == 3);
    }
    /* The word: a roll of 250 with the level 10 is 260 on the word, its low byte 4 the amount. */
    battle_clear();
    a = record('A', 0, 0);
    place(a, 5, 5);
    t = record('T', 1, 0);
    place(t, 6, 5);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 4, 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 8);
    CHECK(cok_character_add_effect(a, 0x69, 0, 0, false) != NULL);
    a->combat->target = t->record;
    dice(a, 1, 255, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){255, 250, 250});
    CHECK(cok_combat_damage_roll(&game, a, t, 1) && game.effects.rolls.amount16 == 260 &&
          game.effects.rolls.amount == 4);
    /* A removal (the effect's on_remove set, flag 1) changes nothing: the amounts stay. */
    battle_clear();
    a = record('A', 0, 0);
    place(a, 5, 5);
    t = record('T', 1, 0);
    place(t, 6, 5);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 4, 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 8);
    a->combat->target = t->record;
    cok_effect *e = cok_character_add_effect(a, 0x69, 0, 0, true);
    CHECK(e != NULL);
    game.effects.rolls.amount16 = 3;
    game.effects.rolls.amount = 3;
    CHECK(cok_effects_remove(&game.effects, a, e, 0x69) && game.effects.rolls.amount16 == 3 &&
          game.effects.rolls.amount == 3 && game.vm.status == COK_ECL_OK);
    /* A NULL target within a square: the distance is the last listed entry's, within a square
     * here (the target placed beside it), so the target's +0xc7 is read at 0000:00c7: a cited
     * failure. */
    battle_clear();
    a = record('A', 0, 0);
    place(a, 5, 5);
    t = record('T', 1, 0);
    place(t, 6, 5);
    CHECK(cok_character_add_effect(a, 0x69, 0, 0, false) != NULL);
    a->combat->target = NULL;
    dice(a, 1, 4, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){4, 3, 3});
    CHECK(!cok_combat_damage_roll(&game, a, t, 1) && game.vm.status == COK_ECL_EFFECT_FAILED &&
          strstr(game.error, "0000:00c7") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.effects.in_battle = false;
    battle_clear();
}

/* Forgetting (dqk 177e:1346): the first of Dark Queen's 0x89 memorized bytes from +0xce that is the
 * spell is marked 0x80, the 0x50th byte of the field included (its count is 0x4a). */
static void test_forget(void)
{
    cok_character *c = record('C', 0, 0);
    uint8_t *r = c->record;
    memset(r + 0xce, 0, 0x89);
    r[0xce + 0x50] = 0x21;
    cok_combat_forget(R, r, 0x21);
    CHECK(r[0xce + 0x50] == 0xa1);
    r[0xce + 0x10] = 0x22;
    cok_combat_forget(R, r, 0x22);
    CHECK(r[0xce + 0x10] == 0xa2);
    battle_clear();
}

/* The icon slot the fight's records draw from: the monsters' CPIC 64 (both images), loaded by
 * main, so that a facing above 3 has a picture to mirror. */
#define ICON_SLOT 8

/* A swing's attacker: one party record with slot 1's two attacks, 1d4 with no bonus, thac0 10, and
 * a target beside it, a monster of 10 hit points, both up (record() leaves ACTIVE 0). Var 0x12 (the
 * speed) is 0, so the swing's waits (1a62:0949, 100 ms times var 0x12) draw nothing; a wait for the
 * speed's time (1a62:0960, DS:1cd8's 10 ms at speed 0) still draws its random(1000). */
static void duel_at(cok_character **a, cok_character **t, int8_t tx, int8_t ty)
{
    battle_clear();
    *a = record('A', 0, 0);
    place(*a, 5, 5);
    *t = record('M', 1, 0);
    place(*t, tx, ty);
    cok_field_set8(R->character, (*a)->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, (*t)->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, (*a)->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(R->character, (*t)->record, COK_FIELD_ICON, ICON_SLOT);
    (*a)->combat->attack_slot = 1;
    cok_field_set8_at(R->character, (*a)->record, COK_FIELD_ATTACKS_LEFT, 1, 2);
    dice(*a, 1, 4, 0);
    cok_field_set8(R->character, (*a)->record, COK_FIELD_THAC0, 10);
    cok_field_set8(R->character, (*t)->record, COK_FIELD_HIT_POINTS, 10);
    memset(game.combat.throes_count, 0, sizeof game.combat.throes_count);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    log_text[0] = '\0';
    game.error[0] = '\0';
    game.vm.status = COK_ECL_OK;
}

static void duel(cok_character **a, cok_character **t)
{
    duel_at(a, t, 6, 5);
}

/* Dark Queen's strike (dqk 52db:1417): a swing that misses (d20 1), then one that hits (d20 20,
 * then 1d4): the seed is after the three draws, the hit's sound is 8 (the miss's, 0x0a, is not
 * made), and the swings used up end the turn. Its sweeps are kept. */
static void test_strike(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.seed = seed_from(3, (const unsigned[]){20, 1, 1, 20, 20, 20, 4, 1, 4});
    uint32_t seed = game.vm.seed;
    bool over = false;
    a->combat->sweeps = 2;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over);
    uint32_t expect = after_draws(seed, 2, 20);
    cok_dice(&expect, 1, 4);
    CHECK(game.vm.seed == expect);
    CHECK(LOGGED("sound: 8;") && !LOGGED("sound: 10;") && !LOGGED("sound: 7;"));
    CHECK(a->combat->sweeps == 2);
    /* The miss with no item sounds 0x0a; with an item (the missile's) not. */
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    over = false;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over && LOGGED("sound: 10;") &&
          LOGGED("and Misses"));
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(cok_combat_strike(&game, a, t, false, true, &over) && !LOGGED("sound: 10;") &&
          LOGGED("and Misses"));
    /* A 0x9a holder struck to death explodes at the slot's guard, after the slot's attacks (the measured order): the
     * BOZAK's blast hurts the attacker (the one other listed), the holder is laid and the list is empty after. */
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    CHECK(cok_character_add_effect(t, 0x9a, 0, 0xff, false) != NULL);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 4, 1, 4});
    over = false;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("explodes.") && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0);
    CHECK(game.combat.throes_count[0] == 0 && !game.combat.throes_running[0]);
    battle_clear();
}

/* A hit for no damage (1d4 with bonus -5) by a holder of effect 0xb8 runs the next slot's event
 * (dqk 52db:1417's 0xb8 test): the touch (dqk 78e4:3d76) runs, the target takes the disease 0xb9 and the
 * holder, the spore, dies (part 37f); without the effect the same hit is no event. */
static void test_hit_event(void)
{
    for (int holds = 0; holds < 2; ++holds) {
        cok_character *a, *t;
        duel(&a, &t);
        dice(a, 1, 4, -5);
        cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
        if (holds) CHECK(cok_character_add_effect(a, 0xb8, 0, 0, false) != NULL);
        a->combat->target = t->record; /* the attack's aim (attack.c's ca->target, before the strike) */
        game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 4, 1, 4});
        bool over = false;
        bool ok = cok_combat_strike(&game, a, t, false, false, &over);
        if (holds)
            CHECK(ok && LOGGED("is Diseased") && cok_character_find_effect(t, 0xb9) != NULL &&
                  cok_field_u8(R->character, a->record, COK_FIELD_STATUS) == 6);
        else
            CHECK(ok && over && LOGGED("sound: 8;"));
    }
    battle_clear();
}

/* A helpless target (effect 0x33) takes the cruel blow of its hit points + 5 as a word (dqk
 * 52db:1417): 260 on 255 hit points is 5 over, dying (status 5), where a byte would leave 4 of
 * them (status 0). */
static void test_helpless_blow(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 255);
    CHECK(cok_character_add_effect(t, 0x33, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){4, 1, 4});
    bool over = false;
    cok_combat_strike(&game, a, t, false, false, &over);
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 5);
    CHECK(LOGGED("print: slays helpless;") && LOGGED("attack: M with one cruel blow;"));
    battle_clear();
}

/* Dark Queen's report (dqk 52db:02c0's words through cok_arena_say and the log): a hit for 1 and
 * for 5 (the point and the points), a miss, a backstab (the header "-Backstabs-") and one from
 * behind ("(from behind) "). The strikes are made with one swing: d20 20 hits (a critical), then
 * the 1d4 with bonus -3 (1 damage) or +4 (5 damage); a miss is a d20 of 1. */
static void test_report_text(void)
{
    cok_character *a, *t;
    struct { int bonus; uint8_t roll; bool behind; const char *text; } hits[] = {
        {-3, 4, false, "attack: M Hitting for 1 point of damage;"},
        {4, 1, false, "attack: M Hitting for 5 points of damage;"},
        {-3, 4, true, "attack: M (from behind) Hitting for 1 point of damage;"}};
    for (size_t i = 0; i < sizeof hits / sizeof *hits; ++i) {
        duel(&a, &t);
        dice(a, 1, 4, (int8_t)hits[i].bonus);
        cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
        /* The target's rear armour class is 254 here (its stats, with no armour): the blow needs
         * a thac0 of 0xff to reach it from behind. */
        cok_field_set8(R->character, a->record, COK_FIELD_THAC0, 0xff);
        game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 4, hits[i].roll, hits[i].roll});
        bool over = false;
        CHECK(cok_combat_strike(&game, a, t, hits[i].behind, false, &over) && over);
        CHECK(LOGGED(hits[i].text));
    }
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    bool over = false;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over);
    CHECK(LOGGED("attack: M and Misses;"));
    /* A backstab: a thief (class level 6), the target hit twice and facing the attacker. */
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 6, 1);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    cok_field_set8(R->character, a->record, COK_FIELD_THAC0, 0xff); /* against the rear AC, 250 */
    uint8_t d;
    CHECK(cok_combat_direction(&game.combat, a, t, &d));
    t->combat->hits = 2;
    t->combat->facing = d;
    game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 4, 2, 2});
    over = false;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over);
    CHECK(LOGGED("print: -Backstabs-;") && LOGGED("attack: M Hitting for "));
    battle_clear();
}

/* The report's cells (dqk 52db:02c0's 1a62:0311 from 0x17, 13 to 0x26, 16, in 177e:156e's
 * cleared rows 12-21): with the pause passing, the text is drawn on row 13 in cells 0x17-0x26, row
 * 12 past the name's cell is still the window's grey, and row 17 there too (the pixel of row 21's
 * cell). The screen is VGA: a byte a pixel, 8 units of 8 to a row. */
static int spy_armed;
static size_t spy_row12, spy_row13, spy_row17;

/* The pixels in row's cells from x1 to 0x26 that differ from grey. */
static size_t ink(const cok_adventure *g, int row, int x1, uint8_t grey)
{
    size_t n = 0;
    const cok_picture *p = &g->screen;
    for (int y = row * 8; y < row * 8 + 8; ++y)
        for (int x = x1 * 8; x < (0x26 + 1) * 8; ++x)
            n += p->pixels[(size_t)y * p->units * 8 + (size_t)x] != grey;
    return n;
}

static void delay_spy(cok_adventure *g, unsigned ms, void *context)
{
    (void)context;
    if (!spy_armed || ms == 0) return;
    spy_armed = 0;
    uint8_t grey = g->screen.pixels[21 * 8 * g->screen.units * 8 + 0x17 * 8];
    spy_row12 = ink(g, 12, 0x18, grey); /* past the name's cell 0x17 */
    spy_row13 = ink(g, 13, 0x17, grey);
    spy_row17 = ink(g, 17, 0x17, grey);
}

static void test_report_cells(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 4);
    dice(a, 1, 4, -3);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 4, 4, 4});
    game.hooks.delay = delay_spy;
    spy_armed = 1;
    bool over = false;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over);
    game.hooks.delay = NULL;
    CHECK(spy_row12 == 0 && spy_row13 > 0 && spy_row17 == 0);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    battle_clear();
}

/* The report's pause (dqk 1a62:0949: var 0x12 times 100 ms, one draw unless it is 0): one draw per
 * report, a hit (after its d20 and damage) or a miss (after its d20); none at speed 0. */
static void test_report_pause(void)
{
    for (int speed = 0; speed < 5; speed += 4) {
        cok_character *a, *t;
        duel(&a, &t);
        cok_ecl_set_var(&game.vm, COK_VAR_SPEED, (uint16_t)speed);
        dice(a, 1, 4, -3);
        cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
        game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 4, 4, 4});
        uint32_t seed = game.vm.seed;
        bool over = false;
        CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over);
        CHECK(game.vm.seed == after_draws(seed, speed != 0 ? 3 : 2, 20));
        duel(&a, &t);
        cok_ecl_set_var(&game.vm, COK_VAR_SPEED, (uint16_t)speed);
        cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
        game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
        seed = game.vm.seed;
        CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over);
        CHECK(game.vm.seed == after_draws(seed, speed != 0 ? 2 : 1, 20));
    }
    battle_clear();
}

/* A hit on a target casting (dqk 52db:02c0's "lost a spell", 177e:156e with its wait, then
 * 177e:1346 and 51c2:0c11): the pause and the say's wait are two draws, the memorized byte is
 * marked 0x80 and the target's turn ends (spell and initiative 0). */
static void test_report_spell(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 4);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    dice(a, 1, 4, -3);
    memset(t->record + 0xce, 0, 0x89);
    t->record[0xce + 0x50] = 0x21;
    t->combat->spell = 0x21;
    t->combat->initiative = 5;
    game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 4, 4, 4});
    uint32_t seed = game.vm.seed;
    bool over = false;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over);
    CHECK(game.vm.seed == after_draws(seed, 4, 20));
    CHECK(LOGGED("print: lost a spell;") && t->record[0xce + 0x50] == 0xa1);
    CHECK(t->combat->spell == 0 && t->combat->initiative == 0);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    battle_clear();
}

/* A target brought down (dqk 52db:02c0's 5837:0d55 after "is killed" and the event 0x0d): the death
 * on the battlefield (cok_arena_kill) at no battle's mode: the sound 6, no body; the strike is over
 * (the attacks used up), and the target is not active. */
static void test_report_kill(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    dice(a, 1, 4, 20);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 4, 1, 4});
    bool over = false;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over);
    CHECK(game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0);
    CHECK(LOGGED("sound: 6;"));
    battle_clear();
}

/* One brought down whose creature flags hold bit 8 (dqk 52db:0529-0532, +0xc8 & 8) only goes
 * down: "goes down" is said, but neither "and is Dying" nor "is killed", and the death is the same
 * (sound 6). */
static void test_report_quiet(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1,
                      cok_field_u8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1) | 8);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    dice(a, 1, 4, 20);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 4, 1, 4});
    bool over = false;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && over);
    CHECK(game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0);
    CHECK(LOGGED("goes down;") && LOGGED("sound: 6;"));
    CHECK(!LOGGED("and is Dying") && !LOGGED("is killed"));
    battle_clear();
}

/* The target's facing (dqk 52db:18d6's 16dd: the direction from the target to the attacker, then
 * (d + 4) % 8), or 2 for a record with effect 0xd5 (177e:1734). */
static void test_attack_facing(void)
{
    /* The target below the attacker (the direction d from it is 0), hidden (its size 0: no pose
     * draws it, and a pose sets the facing as it is drawn): (d + 4) % 8, or 2 with effect 0xd5. */
    for (int with = 0; with < 2; ++with) {
        cok_character *a, *t;
        duel_at(&a, &t, 5, 6);
        cok_combat *k = &game.combat;
        k->combatant[cok_combat_index(k, t->record)].size = 0;
        dice(a, 1, 4, 0);
        cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
        if (with) CHECK(cok_character_add_effect(t, 0xd5, 0, 0, false) != NULL);
        uint8_t d;
        CHECK(cok_combat_direction(k, t, a, &d) && d == 0);
        game.vm.seed = 1;
        bool over = false;
        CHECK(cok_combat_attack(&game, a, t, false, 0, &over) && over);
        CHECK(t->combat->facing == (with ? 2 : 4));
    }
    battle_clear();
}

/* An attack's wait (dqk 52db:18d6's 1df9:052a, 100 ms): one draw before the swing's d20. The
 * swing is a miss (the d20 of 1), the seed after the wait's draw and that d20. */
static void test_attack_wait(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    dice(a, 1, 4, 0);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    uint32_t s = 1;
    while (draw_number(s, 2, 20) != 1) ++s;
    game.vm.seed = s;
    bool over = false;
    CHECK(cok_combat_attack(&game, a, t, false, 0, &over) && over);
    CHECK(game.vm.seed == after_draws(s, 2, 20) && LOGGED("attack: M and Misses;"));
    battle_clear();
}

/* An item or a readied weapon of type 0x1c (dqk 52db:18d6's 2888 calls, part 17): its pictures are
 * chosen and it flies (51c2:00df, part 17b), a sling stone's two frames at 20 ms, then the
 * strike. */
static int enter_key(void *context)
{
    (void)context;
    return 13; /* the text's page after the attack's report waits for one */
}

static void test_attack_missile(void)
{
    cok_character *a, *t;
    uint8_t item[COK_ITEM_SIZE] = {0};
    game.vm.abort = false; /* an earlier test's stop leaves it set */
    game.keys.read = enter_key;
    for (int weapon = 0; weapon < 2; ++weapon) {
        duel(&a, &t);
        CHECK(cok_character_insert_item(a, 0, item));
        if (weapon) {
            a->items[0][0x28] = 0x1c;
            a->slots[0] = 1;
        }
        bool over = false;
        CHECK(cok_combat_attack(&game, a, t, false, weapon ? 0 : 1, &over));
        CHECK(game.vm.status == COK_ECL_OK && !game.vm.abort);
    }
    game.keys.read = no_key;
    battle_clear();
}

/* The missile's pictures (dqk 52db:2888): an arrow (the rules' list: 4, 5, 7, 0x0c, 0x1e, 0x42,
 * 0x4a) is one picture of slot 0x0f + d % 4 (image d / 4) for an even direction, and of slot 0x10
 * for an odd one (image 1 for 3 and 5, mirrored for 5 and 7; 51c2:0fc8). Its sound 0x0d, one frame,
 * 10 ms. Types 2, 3, 6 spin (51c2:0053: slot 0x12, the four pictures, 50 ms, sound 0x0a); a sling
 * stone (0x1c, 0x1d, 0x43) is slot 0x16's two (10 ms, sound 7); any other (0x36 too: no thrown
 * kind) slot 0x15's two (20 ms, sound 0x0a). No leading sound (the flight is not drawn here). */
static void test_missile_pictures(void)
{
    static const struct { uint8_t d, slot, image; bool mirror; } arrows[] = {
        {0, 0x0f, 0, false}, {1, 0x10, 0, false}, {2, 0x11, 0, false}, {3, 0x10, 1, false},
        {4, 0x0f, 1, false}, {5, 0x10, 1, true},   {6, 0x11, 1, false}, {7, 0x10, 0, true},
    };
    cok_missile_pictures p;
    static const uint8_t arrow_types[] = {4, 0x4a, 0x42, 0x0c, 0x1e, 5, 7};
    for (unsigned t = 0; t < sizeof arrow_types; ++t) {
        for (unsigned k = 0; k < sizeof arrows / sizeof *arrows; ++k) {
            cok_combat_missile_pictures(R, arrows[k].d, arrow_types[t], &p);
            const cok_missile_picture *m = &p.pictures[0];
            CHECK(p.count == 1 && p.flight_frames == 1 && p.delay == 10 && p.sound == 0x0d);
            CHECK(m->slot == arrows[k].slot && m->image == arrows[k].image &&
                  m->mirror == arrows[k].mirror && m->frame == 0);
        }
    }
    static const uint8_t spinning[] = {2, 3, 6};
    static const uint8_t images[4] = {0, 0, 1, 1}, mirrors[4] = {0, 1, 1, 0};
    for (unsigned t = 0; t < sizeof spinning; ++t) {
        cok_combat_missile_pictures(R, 1, spinning[t], &p);
        CHECK(p.count == 4 && p.flight_frames == 4 && p.delay == 0x32 && p.sound == 0x0a);
        for (uint8_t k = 0; k < 4; ++k) {
            const cok_missile_picture *m = &p.pictures[k];
            CHECK(m->slot == 0x12 && m->image == images[k] && m->frame == k &&
                  m->mirror == (mirrors[k] != 0));
        }
    }
    static const uint8_t stones[] = {0x1c, 0x1d, 0x43};
    for (unsigned t = 0; t < sizeof stones; ++t) {
        cok_combat_missile_pictures(R, 1, stones[t], &p);
        CHECK(p.count == 2 && p.flight_frames == 2 && p.delay == 10 && p.sound == 7);
        CHECK(p.pictures[0].slot == 0x16 && p.pictures[0].image == 0 && p.pictures[0].frame == 0);
        CHECK(p.pictures[1].slot == 0x16 && p.pictures[1].image == 1 && p.pictures[1].frame == 1 &&
              !p.pictures[1].mirror);
    }
    /* 0x36 is another's (the rules have no thrown kind): slot 0x15, 20 ms, sound 0x0a. */
    cok_combat_missile_pictures(R, 1, 0x36, &p);
    CHECK(p.count == 2 && p.delay == 0x14 && p.sound == 0x0a && p.pictures[0].slot == 0x15 &&
          p.pictures[1].slot == 0x15 && p.pictures[1].image == 1 && p.pictures[1].frame == 1);
}

/* The readied weapon's type is at the item record's type (+0x28, dqk 177e:0be2): a hoopak (0x43)
 * and a thrown axe (3, flags 0x14) read there, not at Champions' +0x2e; a dart (5, flags 0x1a) is
 * not thrown. */
/* The flight (dqk 51c2:00df, part 17b; cok_arena_missile on Dark Queen's ground). Its waits are
 * the hooks' delay: 2 * delay ms a frame, the target's too when delay > 0, each a RandSeed draw
 * (1df9:052a), and each frame drawn is a 20 ms wait for an arrow (delay 10). */
static unsigned waits;
static unsigned wait_ms[256];

static void wait_spy(cok_adventure *g, unsigned ms, void *context)
{
    (void)g, (void)context;
    if (waits < 256) wait_ms[waits] = ms;
    ++waits;
}

/* The screen (320 by 200, a byte a pixel) saved and put back, and the flight's start from a fresh
 * battle view. */
static uint8_t screen_a[64000], screen_b[64000];

static size_t screen_size(void)
{
    return (size_t)game.screen.units * 8 * game.screen.height;
}

static void flight_start(void)
{
    battle_clear();
    game.combat.view_x = 0;
    game.combat.view_y = 0;
    game.vm.mode = 5;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    waits = 0;
    game.hooks.delay = wait_spy;
}

static void test_flight(void)
{
    CHECK(screen_size() <= sizeof screen_a);
    /* With delay > 0 the flight puts back all it covered: each frame's 24 by 24 under it
     * (19a4:09eb, 0aba), and the target's. The view is drawn before the screen is saved (the
     * flight's centring would draw it, and that is not the flight's change). */
    flight_start();
    CHECK(cok_arena_missile_frame(&game, 0x0f, 0, 0, false));
    CHECK(cok_arena_centre(&game, 3, 3, 0xff, 8));
    memcpy(screen_a, game.screen.pixels, screen_size());
    CHECK(cok_arena_missile(&game, 1, 1, 5, 1, 1, 10) && game.vm.status == COK_ECL_OK);
    CHECK(memcmp(game.screen.pixels, screen_a, screen_size()) == 0);
    /* An arrow (one frame, delay 10) flies 1, 1 to 5, 1 on the view: a 20 ms wait a frame, each
     * step drawn (delay > 0), the target's too; one RandSeed draw for each wait. */
    flight_start();
    CHECK(cok_arena_missile_frame(&game, 0x0f, 0, 0, false));
    uint32_t want = game.vm.seed;
    CHECK(cok_arena_missile(&game, 1, 1, 5, 1, 1, 10) && game.vm.status == COK_ECL_OK);
    /* Twelve sub-cells east (3 to 15): eleven frames drawn along the line, and the target's. */
    CHECK(waits == 12);
    for (unsigned i = 0; i < waits; ++i) {
        CHECK(wait_ms[i] == 20);
        cok_tp_random(&want, 1000);
    }
    CHECK(game.vm.seed == want);
    /* A stone (two frames, delay 0x14: the 2 * delay is 40 ms) flies the same way. */
    flight_start();
    CHECK(cok_arena_missile_frame(&game, 0x16, 0, 0, false) &&
          cok_arena_missile_frame(&game, 0x16, 1, 1, false));
    want = game.vm.seed;
    CHECK(cok_arena_missile(&game, 1, 1, 5, 1, 2, 0x14) && game.vm.status == COK_ECL_OK);
    CHECK(waits == 12);
    for (unsigned i = 0; i < waits; ++i) {
        CHECK(wait_ms[i] == 40);
        cok_tp_random(&want, 1000);
    }
    CHECK(game.vm.seed == want);
    /* With delay 0 each frame waits 0 ms, which draws nothing: the seed stays. */
    flight_start();
    want = game.vm.seed;
    CHECK(cok_arena_missile(&game, 1, 1, 5, 1, 1, 0) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want);
    for (unsigned i = 0; i < waits; ++i) CHECK(wait_ms[i] == 0);
    /* The ends kept on the battlefield (51c2:00df's clamp, x 0-0x31, y 0-0x18): a flight to -5, 30
     * is the one to 0, 24, the same waits, draws and screen. */
    flight_start();
    CHECK(cok_arena_missile_frame(&game, 0x0f, 0, 0, false));
    memcpy(screen_a, game.screen.pixels, screen_size());
    uint32_t seed0 = game.vm.seed;
    CHECK(cok_arena_missile(&game, 1, 1, -5, 30, 1, 10) && game.vm.status == COK_ECL_OK);
    unsigned waits_a = waits;
    uint32_t seed_a = game.vm.seed;
    memcpy(screen_b, game.screen.pixels, screen_size());
    memcpy(game.screen.pixels, screen_a, screen_size());
    flight_start();
    game.vm.seed = seed0;
    CHECK(cok_arena_missile(&game, 1, 1, 0, 24, 1, 10) && game.vm.status == COK_ECL_OK);
    CHECK(waits == waits_a && game.vm.seed == seed_a);
    CHECK(memcmp(game.screen.pixels, screen_b, screen_size()) == 0);
    battle_clear();
    game.hooks.delay = NULL;
}

/* The frame's place (51c2:00a0's 4 * unit + 0x1f44, through 251e:0595): sub-cell 3, 3 is pixel
 * 8 + 8 * 3, 32, both ways, and the 24 by 24 under it is put back (19a4:09eb, 0aba). The arrow has
 * opaque pixels outside the top-left 12 by 12, so a save of 12 by 12 fails here. */
static void test_flight_place(void)
{
    flight_start();
    CHECK(cok_arena_missile_frame(&game, 0x0f, 0, 0, false));
    const uint8_t *record = NULL;
    size_t size = 0;
    CHECK(queen_icon(&game, 0x0f, 0, &record, &size) && record != NULL);
    cok_vga_image arrow = {0};
    CHECK(cok_vga_decode(record, size, NULL, &arrow) == COK_VGA_OK);
    CHECK(arrow.width == 24 && arrow.height == 24);
    uint8_t under[24][24];
    for (unsigned y = 0; y < 24; ++y)
        for (unsigned x = 0; x < 24; ++x) under[y][x] = game.screen.pixels[(32 + y) * 320 + 32 + x];
    CHECK(cok_adventure_drawing(&game)->arena_missile_draw(&game, 0, 3, 3));
    unsigned shown = 0, outside = 0;
    for (unsigned y = 0; y < 24; ++y)
        for (unsigned x = 0; x < 24; ++x) {
            size_t j = (size_t)y * 24 + x;
            if (arrow.mask != NULL && arrow.mask[j] != 0) continue;
            CHECK(game.screen.pixels[(32 + y) * 320 + 32 + x] == arrow.pixels[j]);
            ++shown;
            if (x >= 12 || y >= 12) ++outside;
        }
    CHECK(shown > 0 && outside > 0);
    CHECK(cok_adventure_drawing(&game)->arena_missile_restore(&game, 3, 3));
    for (unsigned y = 0; y < 24; ++y)
        for (unsigned x = 0; x < 24; ++x)
            CHECK(game.screen.pixels[(32 + y) * 320 + 32 + x] == under[y][x]);
    cok_vga_free(&arrow);
    battle_clear();
    game.hooks.delay = NULL;
}

static void test_item_type_at(void)
{
    CHECK(game.item_types.record_type_at == 0x28);
    cok_character *a = record('A', 0, 0);
    uint8_t hoopak[COK_ITEM_SIZE] = {0}, decoy[COK_ITEM_SIZE] = {0};
    hoopak[0x28] = 0x43;
    decoy[0x28] = 5;
    decoy[0x2e] = 0x43;
    CHECK(cok_character_insert_item(a, 0, hoopak) && cok_character_insert_item(a, 1, decoy));
    a->slots[0] = 1;
    CHECK(cok_combat_hoopak(&game.item_types, a));
    a->slots[0] = 2;
    CHECK(!cok_combat_hoopak(&game.item_types, a));
    bool thrown;
    CHECK(cok_combat_thrown(&game.item_types, a, &thrown) && !thrown);
    uint8_t axe[COK_ITEM_SIZE] = {0};
    axe[0x28] = 3;
    CHECK(cok_character_insert_item(a, 2, axe));
    a->slots[0] = 3;
    CHECK(cok_combat_thrown(&game.item_types, a, &thrown) && thrown);
    battle_clear();
}

/* The use-up (dqk 52db:18d6's 1ad2-1c0d) at the record's count (+0x35), readied (+0x32) and effect
 * (+0x37): an arrow's count goes down by the attacks made with slot 1 and it stays; a thrown axe
 * (3) at 0 goes into the pool as the missile, unreadied, and is removed; a spiritual hammer (0x17)
 * is removed but not put in the pool; a hoopak is never used up. */
static void test_use_up(void)
{
    cok_character *a = record('A', 0, 0);
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x28] = 0x1e;
    item[0x35] = 3;
    CHECK(cok_character_insert_item(a, 0, item));
    game.combat.swings[1] = 1;
    CHECK(cok_combat_use_up(&game, a, 1) && a->items[0][0x35] == 2 && a->item_count == 1);
    cok_pool_free_items(&game.pool);
    memset(item, 0, sizeof item);
    item[0x28] = 3;
    item[0x35] = 1;
    item[0x32] = 1;
    /* The name's words 2-3 and the weight (+0x2a-+0x2d) are not a link here: the pool keeps
     * them. */
    item[0x2a] = 0x41;
    item[0x2b] = 0x42;
    item[0x2c] = 0x07;
    item[0x2d] = 0x01;
    CHECK(cok_character_insert_item(a, 1, item));
    a->slots[0] = 2;
    CHECK(cok_combat_use_up(&game, a, 2) && a->item_count == 1 && a->slots[0] == 0);
    CHECK(game.pool.item_count == 1 && game.pool.missile == 1);
    CHECK(game.pool.items[0][0x28] == 3 && game.pool.items[0][0x32] == 0);
    CHECK(game.pool.items[0][0x2a] == 0x41 && game.pool.items[0][0x2b] == 0x42);
    CHECK(game.pool.items[0][0x2c] == 0x07 && game.pool.items[0][0x2d] == 0x01);
    /* The hammer (+0x37 0x17) goes, not into the pool. */
    item[0x37] = 0x17;
    CHECK(cok_character_insert_item(a, 1, item));
    a->slots[0] = 2;
    CHECK(cok_combat_use_up(&game, a, 2) && a->item_count == 1 && game.pool.item_count == 1);
    /* A hoopak is never used up. */
    memset(item, 0, sizeof item);
    item[0x28] = 0x43;
    item[0x35] = 1;
    CHECK(cok_character_insert_item(a, 1, item));
    a->slots[0] = 2;
    CHECK(cok_combat_use_up(&game, a, 2) && a->item_count == 2);
    cok_pool_free_items(&game.pool);
    battle_clear();
}

/* The sweep (dqk 52db:52e4): the list is not swapped for the one yelled at (54b5 has no swap), so
 * with the target second listed and the third yelled at, the swept are the target and the first
 * listed, the target put first; the third is not swept. Two sweeps with three listed and one attack
 * left: the sweep says "sweeps" first. */
static void test_sweep(void)
{
    cok_combat *k = &game.combat;
    battle_clear();
    cok_character *a = record('A', 0, 0);
    place(a, 5, 5);
    cok_character *x = record('X', 1, 0), *y = record('Y', 1, 0), *z = record('Z', 1, 0);
    cok_field_set8(R->character, a->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(R->character, x->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(R->character, y->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(R->character, z->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, x->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, y->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, z->record, COK_FIELD_ACTIVE, 1);
    place(x, 6, 5);
    place(y, 5, 6);
    place(z, 4, 5);
    CHECK(cok_character_add_effect(a, 0x8c, 0, 0, false) != NULL);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    a->combat->sweeps = 2;
    dice(a, 1, 4, 0);
    uint8_t n;
    CHECK(cok_combat_side_list(&game, a, 1, false, false, &n) && n == 3);
    cok_character *target = k->combatant[k->enemies[2]].character;
    cok_character *first = k->combatant[k->enemies[1]].character;
    cok_character *third = k->combatant[k->enemies[3]].character;
    k->yelled = third->record;
    game.vm.seed = 1;
    bool swept = false;
    CHECK(cok_combat_sweep(&game, a, target, &swept) && swept);
    CHECK(k->combatant[k->enemies[1]].character == target);
    CHECK(target->combat->hits == 1 && first->combat->hits == 1 && third->combat->hits == 0);
    CHECK(LOGGED("print: sweeps;"));
    battle_clear();
}

/* The death on the battlefield (dqk 5837:0d55, cok_arena_kill under Dark Queen's descriptor): a
 * record on a battle of its own at x, y, mode 5 with the view at the map's corner (its footprint
 * shown whole: no centring) and speed 4 (the pause 400 ms, one draw; each flash 10 ms, one draw). */
static cok_character *slain(char name, int8_t x, int8_t y)
{
    battle_clear();
    cok_combat *k = &game.combat;
    cok_character *c = record(name, 0, 0);
    place(c, x, y);
    cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 1);
    k->view_x = 0;
    k->view_y = 0;
    game.vm.mode = 5;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 4);
    log_text[0] = '\0';
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    return c;
}

/* The flashes: each 10 ms wait of the death samples the screen at two pixels (the skull's point in
 * the footprint's first and second cells). */
static size_t flashes;
static uint8_t flash_at[2][9];
static size_t flash_pixel[2];

static void flash_spy(cok_adventure *g, unsigned ms, void *context)
{
    (void)context;
    if (ms != 10 || flashes >= 9) return;
    for (unsigned i = 0; i < 2; ++i) flash_at[i][flashes] = g->screen.pixels[flash_pixel[i]];
    ++flashes;
}

/* The screen's index of pixel (px, py) of cell (x, y) of the view at the corner. */
static size_t cell_pixel(int x, int y, int px, int py)
{
    return (size_t)(8 + 24 * y + py) * game.screen.units * 8 + (size_t)(8 + 24 * x + px);
}

/* A skull's pixel the two images differ at, both not transparent: its place in the 24 by 24. */
static bool skull_point(const cok_vga_image img[2], int *px, int *py)
{
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 24; ++x) {
            size_t j = (size_t)y * 24 + (size_t)x;
            bool shown0 = img[0].mask == NULL || img[0].mask[j] == 0;
            bool shown1 = img[1].mask == NULL || img[1].mask[j] == 0;
            if (shown0 && shown1 && img[0].pixels[j] != img[1].pixels[j]) {
                *px = x, *py = y;
                return true;
            }
        }
    return false;
}

/* The skull, its images decoded: the death's flashes are records 0 and 1 of icon slot 0x18. */
static void skull_images(cok_vga_image img[2])
{
    for (unsigned i = 0; i < 2; ++i) {
        const uint8_t *record = NULL;
        size_t size = 0;
        CHECK(queen_icon(&game, 0x18, i, &record, &size) && record != NULL);
        CHECK(cok_vga_decode(record, size, NULL, &img[i]) == COK_VGA_OK);
        CHECK(img[i].width == 24 && img[i].height == 24 && img[i].x == 0 && img[i].y == 0);
    }
}

static void test_kill_dqk(void)
{
    cok_vga_image skull[2] = {{0}, {0}};
    skull_images(skull);
    int px = -1, py = -1;
    CHECK(skull_point(skull, &px, &py));
    cok_combat *k = &game.combat;
    uint32_t want;

    /* A party record of footprint 4 (2 by 2) at 2, 3: the skull flashes on each of its shown
     * cells nine times, 10 ms apart, the image k & 1 ready then attacking; then one pause (400 ms)
     * and one draw, nine draws of the flashes and ten in all. The body lies on its top-left cell,
     * the floor, which becomes 0x1f; the spell is kept, the turn's initiative, movement and guard
     * are cleared, and the sound is 6. */
    cok_character *a = slain('A', 2, 3);
    cok_combatant *e = &k->combatant[cok_combat_index(k, a->record)];
    e->size = 4;
    CHECK(cok_combat_occupy(k, R));
    a->combat->initiative = 5;
    a->combat->movement = 6;
    a->combat->spell = 7;
    a->combat->guarding = 1;
    flash_pixel[0] = cell_pixel(2, 3, px, py);
    flash_pixel[1] = cell_pixel(3, 4, px, py);
    flashes = 0;
    want = game.vm.seed;
    for (unsigned i = 0; i < 10; ++i) cok_tp_random(&want, 1000);
    game.hooks.delay = flash_spy;
    CHECK(cok_arena_kill(&game, a, 0, NULL) && game.vm.status == COK_ECL_OK);
    game.hooks.delay = NULL;
    CHECK(flashes == 9);
    for (unsigned f = 0; f < 9; ++f)
        for (unsigned i = 0; i < 2; ++i)
            CHECK(flash_at[i][f] == skull[f & 1].pixels[(size_t)py * 24 + (size_t)px]);
    CHECK(flash_at[0][0] != flash_at[0][1]);
    CHECK(game.vm.seed == want);
    CHECK(LOGGED("sound: 6;") && !LOGGED("sound: 5;"));
    CHECK(k->bodies == 1 && k->body[0].character == a && k->body[0].x == 2 && k->body[0].y == 3);
    CHECK(k->body[0].cell == COK_COMBAT_FLOOR && k->cells[3][2] == COK_COMBAT_BODY);
    CHECK(e->size == 0 && k->occupant[3][2] == 0);
    CHECK(a->combat->initiative == 0 && a->combat->movement == 0 && a->combat->guarding == 0);
    CHECK(a->combat->spell == 7);

    /* Outside combat: the sound 6 and one draw (the pause), nothing else. */
    a = slain('B', 4, 4);
    game.vm.mode = 4;
    want = game.vm.seed;
    cok_tp_random(&want, 1000);
    CHECK(cok_arena_kill(&game, a, 0, NULL) && game.vm.seed == want && k->bodies == 0);
    CHECK(LOGGED("sound: 6;") && k->combatant[1].size == 1);

    /* A record already a body (of the bodies 1-8, the search's entry): nothing, no draw, no sound. */
    a = slain('C', 5, 5);
    k->body[0].character = a;
    want = game.vm.seed;
    CHECK(cok_arena_kill(&game, a, 0, NULL) && game.vm.seed == want && k->bodies == 0);
    CHECK(!LOGGED("sound:"));
    k->body[0].character = NULL;

    /* Status 8 leaves no body: the cell is kept and the record's footprint is gone all the same;
     * the nine flashes and the pause are the ten draws. */
    a = slain('D', 4, 1);
    cok_combat_set_field_word(R, a->record, COK_FIELD_STATUS, 8);
    want = game.vm.seed;
    for (unsigned i = 0; i < 10; ++i) cok_tp_random(&want, 1000);
    CHECK(cok_arena_kill(&game, a, 0, NULL) && k->bodies == 0);
    CHECK(game.vm.seed == want);
    CHECK(k->cells[1][4] == COK_COMBAT_FLOOR && k->combatant[1].size == 0);

    /* Status 7 lays a stone: 0x1e, and the body's cell is the floor. */
    a = slain('E', 5, 2);
    cok_combat_set_field_word(R, a->record, COK_FIELD_STATUS, 7);
    CHECK(cok_arena_kill(&game, a, 0, NULL) && k->bodies == 1);
    CHECK(k->cells[2][5] == 0x1e && k->body[0].cell == COK_COMBAT_FLOOR);

    /* The cells 0x1d, 0x1c and 0x46 are kept under a body; 0x1b is not (and its cell is the body's
     * cell). */
    a = slain('F', 1, 5);
    k->cells[5][1] = 0x46;
    CHECK(cok_arena_kill(&game, a, 0, NULL) && k->bodies == 1);
    CHECK(k->cells[5][1] == 0x46 && k->body[0].cell == 0x46);
    a = slain('G', 3, 4);
    k->cells[4][3] = 0x1b;
    CHECK(cok_arena_kill(&game, a, 0, NULL) && k->bodies == 1);
    CHECK(k->cells[4][3] == COK_COMBAT_BODY && k->body[0].cell == 0x1b);
    a = slain('H', 4, 4);
    k->cells[4][4] = 0x1d;
    CHECK(cok_arena_kill(&game, a, 0, NULL) && k->bodies == 1 && k->cells[4][4] == 0x1d);
    a = slain('K', 6, 6);
    k->cells[6][6] = 0x1c;
    CHECK(cok_arena_kill(&game, a, 0, NULL) && k->bodies == 1 && k->cells[6][6] == 0x1c);
    CHECK(k->body[0].cell == 0x1c);

    /* A cell under a body is the body's cell: 0x1f looks through to the last body there (137a). */
    a = slain('I', 0, 0);
    k->cells[0][0] = 0x1f;
    k->bodies = 1;
    k->body[0].character = NULL;
    k->body[0].x = 0;
    k->body[0].y = 0;
    k->body[0].cell = 0x1b;
    CHECK(cok_arena_kill(&game, a, 0, NULL) && k->bodies == 2 && k->body[1].cell == 0x1b);

    /* A party member not in the party (+0x14, not_party) leaves no body; its turn still ends. */
    a = slain('J', 2, 2);
    a->combat->not_party = 1;
    want = game.vm.seed;
    for (unsigned i = 0; i < 10; ++i) cok_tp_random(&want, 1000);
    CHECK(cok_arena_kill(&game, a, 0, NULL) && game.vm.seed == want && k->bodies == 0);
    CHECK(k->cells[2][2] == COK_COMBAT_FLOOR);

    cok_vga_free(&skull[0]);
    cok_vga_free(&skull[1]);
    game.vm.mode = 0;
    battle_clear();
}

/* The death off the view (dqk 5837:0d55): a record whose footprint is not shown whole has the view centred on it
 * first (5837:0846(x, y, 3, 8), the margin 3), then the skull flashes; after the kill its body (the top-left
 * cell, 0x1f) is on the view, and the view has moved from the corner it was. The record is at 30, 20, a combatant
 * of size 1, with the view at 0, 0 (slain's), so the centring is what brings it on the view. */
static void test_kill_off_view(void)
{
    cok_character *a = slain('A', 30, 20);
    cok_combat *k = &game.combat;
    cok_combatant *e = &k->combatant[cok_combat_index(k, a->record)];
    CHECK(e->size == 1 && k->view_x == 0 && k->view_y == 0);
    a->combat->initiative = 5;
    a->combat->movement = 6;
    a->combat->guarding = 1;
    /* The skull flashes on the centred view (corner 27, 17: 30, 20 at its cell 3, 3), so the centring comes
     * before the flashes; the closing centring (view + 3) keeps that corner. */
    cok_vga_image skull[2] = {{0}, {0}};
    skull_images(skull);
    int px = -1, py = -1;
    CHECK(skull_point(skull, &px, &py));
    flash_pixel[0] = flash_pixel[1] = cell_pixel(3, 3, px, py);
    flashes = 0;
    game.hooks.delay = flash_spy;
    CHECK(cok_arena_kill(&game, a, 0, NULL) && game.vm.status == COK_ECL_OK);
    game.hooks.delay = NULL;
    CHECK(flashes == 9 && k->view_x == 27 && k->view_y == 17);
    for (unsigned f = 0; f < 9; ++f)
        CHECK(flash_at[0][f] == skull[f & 1].pixels[(size_t)py * 24 + (size_t)px]);
    cok_vga_free(&skull[0]);
    cok_vga_free(&skull[1]);
    CHECK(k->bodies == 1 && k->body[0].character == a && k->body[0].x == 30 && k->body[0].y == 20);
    CHECK(k->cells[20][30] == COK_COMBAT_BODY && e->size == 0 && k->occupant[20][30] == 0);
    CHECK(a->combat->initiative == 0 && a->combat->movement == 0 && a->combat->guarding == 0);
    game.vm.mode = 0;
    battle_clear();
}

/* 137a (cok_cloud_under) under Dark Queen's list (fight.under_tiles: 0x1d, 0x1c, 0x1b, 0x46): a
 * cloud node's cell k=1 holds the terrain it kept, given for those values only. */
static void test_under_cloud(void)
{
    battle_clear();
    static cok_combat_cloud node;
    memset(&node, 0, sizeof node);
    node.x = 10;
    node.y = 10;
    node.covered[1] = 1;
    node.saved[1] = 0x2a;
    int8_t x1 = (int8_t)(10 + cok_step_x[cok_data_u8_at(R->data, COK_DATA_CLOUD_CELLS, 1)]);
    int8_t y1 = (int8_t)(10 + cok_step_y[cok_data_u8_at(R->data, COK_DATA_CLOUD_CELLS, 1)]);
    game.combat.clouds = &node;
    CHECK(cok_cloud_under(&game, x1, y1, 0x1d) == 0x2a);
    CHECK(cok_cloud_under(&game, x1, y1, 0x1b) == 0x2a);
    CHECK(cok_cloud_under(&game, x1, y1, 0x1e) == 0x1e); /* not one of 137a's */
    CHECK(cok_cloud_under(&game, (int8_t)(x1 + 1), y1, 0x1d) == 0x1d || node.covered[2]);
    CHECK(cok_cloud_under(&game, 0, 0, 0x1d) == 0x1d);
    game.combat.clouds = NULL;
    battle_clear();
}

/* battle_clear with the clouds freed (the lists are the battle's; battle_clear leaves them). */
static void qcloud_reset(void)
{
    cok_cloud_free(&game.combat);
    battle_clear();
}

/* Part 39d (queen_cloud.c): the cloud spells' lay (queen_cloud_lay, 7fd8:09c4) and the aging of combat->clouds
 * (queen_clouds_age, 148f:2817 and its 2766 re-lay), with Dark Queen's kinds (0x1d, 0x1c, 0x1b). The map is the battle's floor;
 * the caster is not a combatant unless a test places it (a combatant on a cell goes to the square test, which stops). */
static uint8_t qcloud_wall(void)
{
    for (unsigned v = 1; v < cok_data_count(R->data, COK_DATA_TERRAIN, 0); ++v)
        if (cok_combat_terrain(R, (uint8_t)v).cost == 0xff) return (uint8_t)v;
    CHECK(!"no wall terrain in the table");
    return 0;
}

/* A terrain value whose cost is cost, its tile in the dungeon's set (below 0x1a: the arena draws it; 26's tile 0x26 is not
 * loaded in the tests' battle, and 44 (tile 0x0c) is the first that is). */
static uint8_t qcloud_cost(uint8_t cost)
{
    for (unsigned v = 1; v < cok_data_count(R->data, COK_DATA_TERRAIN, 0); ++v)
        if (cok_combat_terrain(R, (uint8_t)v).cost == cost && cok_combat_terrain(R, (uint8_t)v).tile < 0x1a) return (uint8_t)v;
    CHECK(!"no terrain of that cost in the table");
    return 0;
}

/* The cell of node p's k (1-9), by the table DS:6341 and the steps. */
static int qcloud_x(const cok_combat_cloud *p, unsigned k)
{
    return p->x + cok_step_x[cok_data_u8_at(R->data, COK_DATA_CLOUD_CELLS, k)];
}

static int qcloud_y(const cok_combat_cloud *p, unsigned k)
{
    return p->y + cok_step_y[cok_data_u8_at(R->data, COK_DATA_CLOUD_CELLS, k)];
}

static bool qcloud_on_map(int x, int y)
{
    return x >= 0 && x < COK_COMBAT_WIDTH && y >= 0 && y < COK_COMBAT_HEIGHT;
}

/* A caster record (not a combatant) with the spell's cell at x, y and the spell cast. */
static cok_character *qcloud_caster(int8_t x, int8_t y, uint8_t spell)
{
    cok_character *a = record('A', 0, 0);
    game.vm.character = a->record;
    game.spell_x = x;
    game.spell_y = y;
    game.effects.rolls.spell = spell;
    return a;
}

static unsigned qcloud_count(const char *text)
{
    unsigned n = 0;
    for (const char *p = log_text; (p = strstr(p, text)) != NULL; p += strlen(text)) ++n;
    return n;
}

/* 7fd8:09c4 for Stinking Cloud (4 cells, 0x1d), Cloud Kill (9, 0x1c) and Blade Barrier (4, 0x1b, rounds three times the level):
 * the node first in the list, its caster, cell, level and rounds; each cell on the map covered and laid, the terrain under it
 * kept (floor), the cells 5-9 of the others not; off the map (x 50 or -1) not covered; a wall kept, not covered; a body's cell
 * kept as the body's cell says; a second cloud over the first keeps the terrain under the first (not its kind) and goes first. */
static void test_qcloud_lay(void)
{
    const uint8_t wall = qcloud_wall();
    static const struct {
        uint8_t spell, tile, cells;
    } kinds[] = {{0x22, 0x1d, 4}, {0x5b, 0x1c, 9}, {0x65, 0x1b, 4}};
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; ++i) {
        qcloud_reset();
        game.combat.active = true;
        cok_character *a = qcloud_caster(10, 10, kinds[i].spell);
        uint8_t lv = 0;
        CHECK(queen_spell_level(&game, kinds[i].spell, true, &lv));
        CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
        cok_combat_cloud *p = game.combat.clouds;
        CHECK(p != NULL && p->next == NULL && p->caster == a->record && p->x == 10 && p->y == 10);
        CHECK(p->level == lv && p->tile == kinds[i].tile);
        CHECK(p->age == (kinds[i].spell == 0x65 ? (uint8_t)(lv * 3) : lv));
        for (unsigned k = 1; k <= 9; ++k) {
            int x = qcloud_x(p, k), y = qcloud_y(p, k);
            bool laid = k <= kinds[i].cells && qcloud_on_map(x, y);
            CHECK(p->covered[k] == laid);
            if (k <= kinds[i].cells && qcloud_on_map(x, y)) {
                CHECK(p->saved[k] == COK_COMBAT_FLOOR && game.combat.cells[y][x] == kinds[i].tile);
            } else if (qcloud_on_map(x, y)) {
                CHECK(game.combat.cells[y][x] == COK_COMBAT_FLOOR); /* not laid */
            }
        }
        qcloud_reset();
    }
    /* The edge: Cloud Kill at x 49 (the east cells are past the map's 50 columns) and at x 0 (the west cells are -1). */
    qcloud_reset();
    game.combat.active = true;
    qcloud_caster(49, 10, 0x5b);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    cok_combat_cloud *p = game.combat.clouds;
    CHECK(p != NULL && p->x == 49);
    for (unsigned k = 1; k <= 9; ++k)
        CHECK(p->covered[k] == qcloud_on_map(qcloud_x(p, k), qcloud_y(p, k)));
    CHECK(!p->covered[2] && !p->covered[3] && p->covered[1]);
    qcloud_reset();
    game.combat.active = true;
    qcloud_caster(0, 10, 0x5b);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    p = game.combat.clouds;
    for (unsigned k = 1; k <= 9; ++k)
        CHECK(p->covered[k] == qcloud_on_map(qcloud_x(p, k), qcloud_y(p, k)));
    qcloud_reset();
    /* A wall (cost 0xff) on cell 2 (Stinking Cloud's east cell): kept, not covered, the map keeps the wall. */
    game.combat.active = true;
    game.combat.cells[10][11] = wall;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    p = game.combat.clouds;
    CHECK(!p->covered[2] && p->saved[2] == wall && game.combat.cells[10][11] == wall && p->covered[1]);
    qcloud_reset();
    /* A body's cell (cell 4, south: 10, 11) with the body's cell floor: the terrain kept is the body's (cok_cloud_under). */
    game.combat.active = true;
    game.combat.cells[11][10] = COK_COMBAT_BODY;
    game.combat.body[0].character = game.party.count > 0 ? game.party.members[0] : NULL;
    game.combat.body[0].x = 10;
    game.combat.body[0].y = 11;
    game.combat.body[0].cell = COK_COMBAT_FLOOR;
    game.combat.bodies = 1;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    p = game.combat.clouds;
    CHECK(p->covered[4] && p->saved[4] == COK_COMBAT_FLOOR && game.combat.cells[11][10] == 0x1d);
    qcloud_reset();
    /* Over the first: the second's saved terrain for the shared cells is the first's kept floor, and the second is the head. */
    game.combat.active = true;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    cok_combat_cloud *first = game.combat.clouds;
    qcloud_caster(11, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    cok_combat_cloud *second = game.combat.clouds;
    CHECK(second != first && second->next == first && first->next == NULL);
    CHECK(second->saved[1] == COK_COMBAT_FLOOR && second->covered[1]);
    CHECK(game.combat.cells[10][11] == 0x1d);
    qcloud_reset();
}

/* Part 39e (queen_cloud.c's queen_square, 148f:12ab, and queen_effect.c's cough, 7e76:01fb). A pinned d20 decides the saves:
 * a 20 saves and a 1 fails (queen_save), whatever the bonuses; 13 with a saving throw of type 0 at 10 is a save at bonus 0
 * and a failure at -4. */
static uint32_t qsquare_seed(unsigned d20)
{
    const unsigned dice[] = {20, d20, d20};
    return seed_from(1, dice);
}

/* A fresh battle (the clouds freed, the party freed by battle_clear), in mode 5 (the battle's). */
static void qsquare_fresh(void)
{
    qcloud_reset();
    game.combat.active = true;
    game.effects.in_battle = true; /* the held and the other battle-only effects (cok_effects) */
    game.vm.mode = 5;
    game.error[0] = '\0';
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    log_text[0] = '\0';
}

/* A party member on the battle's map at x, y with footprint size, active, with its may-use and may-cast set and 100 hit points. */
static cok_character *qsquare_member(int8_t x, int8_t y, uint8_t size)
{
    cok_character *m = record('S', 0, 0);
    cok_field_set8(R->character, m->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, m->record, COK_FIELD_HIT_POINTS, 100);
    place_sized(m, x, y, size);
    m->combat->may_use = 1;
    m->combat->may_cast = 1;
    return m;
}

/* 148f:12ab on the stinking cloud: the made save ("starts to cough", 0x1e, its handler: "is coughing", the item and spell
 * uses off, -2 armour), the failed one (0x1f, held), a spell being cast lost, undead, held 0x1f or 0x8f, +0xc8 bits 0x18,
 * the round's end, and the selected member kept. */
static void test_qsquare_stinking(void)
{
    const cok_character_layout *L = R->character;
    char err[300];
    qsquare_fresh();
    cok_character *a = qsquare_member(10, 10, 1);
    cok_character *b = qsquare_member(3, 3, 1);
    game.combat.cells[10][10] = 0x1d;
    CHECK(cok_character_stats(a, R, &game.item_types, err, sizeof err));
    uint8_t ac = cok_field_u8(L, a->record, COK_FIELD_AC), behind = cok_field_u8(L, a->record, COK_FIELD_AC_BEHIND);
    game.vm.character = b->record;
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, a, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("starts to cough") && !LOGGED("chokes and gags") && LOGGED("is coughing"));
    CHECK(cok_character_find_effect(a, 0x1e) != NULL && cok_character_find_effect(a, 0x1f) == NULL);
    CHECK(a->combat->may_use == 0 && a->combat->may_cast == 0);
    CHECK(cok_field_u8(L, a->record, COK_FIELD_AC) == (uint8_t)(ac - 2));
    CHECK(cok_field_u8(L, a->record, COK_FIELD_AC_BEHIND) == (uint8_t)(behind - 2));
    CHECK(game.vm.character == b->record && game.effects.rolls.damage_type == 8);
    /* A member casting a spell: "lost a spell", the spell forgotten and the turn ended (after the cough). */
    qsquare_fresh();
    a = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1d;
    a->combat->spell = 0x5b;
    a->combat->initiative = 5;
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, a, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("starts to cough") && LOGGED("lost a spell"));
    CHECK(a->combat->spell == 0 && a->combat->initiative == 0);
    /* The save failed: "chokes and gags from nausea", 0x1f held and not the cough. */
    qsquare_fresh();
    cok_character *f = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1d;
    game.vm.seed = qsquare_seed(1);
    CHECK(queen_square(&game, f, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("chokes and gags from nausea") && !LOGGED("starts to cough"));
    CHECK(cok_character_find_effect(f, 0x1f) != NULL && cok_character_find_effect(f, 0x1e) == NULL);
    CHECK(f->combat->may_use == 1 && f->combat->may_cast == 1);
    /* Nothing: undead (the word +0x5c), holding 0x1f or 0x8f, +0xc8 with 0x08 or 0x10 (the 0x18 bits). */
    cok_character *u;
    const unsigned skip[] = {1, 2, 3, 4, 5};
    for (unsigned n = 0; n < sizeof skip / sizeof skip[0]; ++n) {
        qsquare_fresh();
        u = qsquare_member(10, 10, 1);
        game.combat.cells[10][10] = 0x1d;
        game.vm.seed = qsquare_seed(20);
        if (n == 0) cok_field_set8(R->character, u->record, COK_FIELD_UNDEAD, 1);
        if (n == 1) CHECK(queen_add_raw(&game, u, 0x1f, 0, 0xff, false));
        if (n == 2) CHECK(queen_add_raw(&game, u, 0x8f, 0, 0xff, false));
        if (n == 3) cok_field_set8_at(R->character, u->record, COK_FIELD_CREATURE_FLAGS, 1, 0x08);
        if (n == 4) cok_field_set8_at(R->character, u->record, COK_FIELD_CREATURE_FLAGS, 1, 0x10);
        CHECK(queen_square(&game, u, false, false) && game.vm.status == COK_ECL_OK);
        CHECK(!LOGGED("starts to cough") && !LOGGED("chokes and gags"));
        CHECK(cok_character_find_effect(u, 0x1e) == NULL && game.effects.rolls.damage_type == 8);
    }
    /* At the round's end the stinking cloud does nothing (12f0-12fc). */
    qsquare_fresh();
    u = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1d;
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, u, false, true) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("starts to cough") && cok_character_find_effect(u, 0x1e) == NULL);
    qsquare_fresh();
}

/* 148f:12ab's Cloud Kill (0x1c): level 3 dies ("is Poisoned", 0x37 for good, "is killed"); level 5 and 6 by a save (type 0 at
 * -4 and at 0) that a failed save dies by; level 7 and up takes 1d10 of damage type 0x88 and does not die; creature flags 0x10
 * (+0xc8) nothing. */
static void test_qsquare_cloudkill(void)
{
    const cok_character_layout *L = R->character;
    static const struct {
        uint8_t level, roll;
        bool dies;
    } cases[] = {{3, 1, true}, {5, 20, false}, {5, 1, true}, {6, 20, false}, {6, 1, true}, {5, 13, true}, {6, 13, false}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        qsquare_fresh();
        cok_character *m = qsquare_member(10, 10, 1);
        game.combat.cells[10][10] = 0x1c;
        cok_field_set8(L, m->record, COK_FIELD_HIGHEST_LEVEL, cases[i].level);
        cok_field_set8_at(L, m->record, COK_FIELD_SAVING_THROW, 0, 10);
        game.vm.seed = qsquare_seed(cases[i].roll);
        CHECK(queen_square(&game, m, false, false) && game.vm.status == COK_ECL_OK);
        bool died = cok_field_u8(L, m->record, COK_FIELD_STATUS) == 6;
        CHECK(died == cases[i].dies);
        CHECK(LOGGED("is Poisoned") == cases[i].dies && (cok_character_find_effect(m, 0x37) != NULL) == cases[i].dies);
        CHECK(LOGGED("is killed") == cases[i].dies);
    }
    for (unsigned lv = 7; lv <= 8; ++lv) {
        qsquare_fresh();
        cok_character *big = qsquare_member(10, 10, 1);
        game.combat.cells[10][10] = 0x1c;
        cok_field_set8(L, big->record, COK_FIELD_HIGHEST_LEVEL, (uint8_t)lv);
        game.vm.seed = qsquare_seed(1); /* no save is drawn for 7 and up: a failed one would not matter */
        CHECK(queen_square(&game, big, false, false) && game.vm.status == COK_ECL_OK);
        CHECK(cok_field_u8(L, big->record, COK_FIELD_HIT_POINTS) < 100 && cok_field_u8(L, big->record, COK_FIELD_STATUS) == 0);
        CHECK(game.effects.rolls.damage_type == 0x88 && !LOGGED("is Poisoned"));
    }
    qsquare_fresh();
    cok_character *flagged = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1c;
    cok_field_set8(L, flagged->record, COK_FIELD_HIGHEST_LEVEL, 3);
    cok_field_set8_at(L, flagged->record, COK_FIELD_CREATURE_FLAGS, 1, 0x10);
    CHECK(queen_square(&game, flagged, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is Poisoned") && cok_field_u8(L, flagged->record, COK_FIELD_STATUS) == 0);
    qsquare_fresh();
}

/* 148f:12ab's Blade Barrier (0x1b): the amount 0xff through event 9 (the minor globe, 0x3f, zeroes it: nothing), then "is cut by
 * knives" and 8d8 unless the save (type 4, on a save) is made. */
static void test_qsquare_blade(void)
{
    const cok_character_layout *L = R->character;
    qsquare_fresh();
    cok_character *m = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1b;
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, m, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is cut by knives") && cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) < 100);
    qsquare_fresh();
    m = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1b;
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, m, true, false) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is cut by knives") && cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 100);
    qsquare_fresh();
    m = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1b;
    game.vm.seed = qsquare_seed(1);
    CHECK(queen_square(&game, m, true, false) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is cut by knives"));
    qsquare_fresh();
    m = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1b;
    CHECK(queen_add_raw(&game, m, 0x28, 0, 0xff, false));
    game.vm.seed = qsquare_seed(1);
    CHECK(queen_square(&game, m, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is cut by knives") && cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 100);
    /* The minor globe (0x3f) cancels spells of level 3 or below only (worn_globe): Blade Barrier is level 6, so it cuts. */
    qsquare_fresh();
    m = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1b;
    CHECK(queen_add_raw(&game, m, 0x3f, 0, 0xff, false));
    game.vm.seed = qsquare_seed(1);
    CHECK(queen_square(&game, m, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is cut by knives") && cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) < 100);
    /* The save is of type 4 (163a-165d): a 13 against a type 4 throw of 10 is made (nothing), where type 0's 20 would fail. */
    qsquare_fresh();
    m = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1b;
    cok_field_set8_at(L, m->record, COK_FIELD_SAVING_THROW, 0, 20);
    cok_field_set8_at(L, m->record, COK_FIELD_SAVING_THROW, 4, 10);
    game.vm.seed = qsquare_seed(13);
    CHECK(queen_square(&game, m, true, false) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is cut by knives") && cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 100);
    qsquare_fresh();
}

/* 148f:12ab at the round's end (rec, 0, 1): only the Stinking Cloud is skipped (12f0-12fc); Blade Barrier cuts with no save
 * (save false) and Cloud Kill hurts again. */
static void test_qsquare_round_end(void)
{
    const cok_character_layout *L = R->character;
    qsquare_fresh();
    cok_character *m = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1b;
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, m, false, true) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is cut by knives") && cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) < 100);
    qsquare_fresh();
    m = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x1c;
    cok_field_set8(L, m->record, COK_FIELD_HIGHEST_LEVEL, 8);
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, m, false, true) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) < 100 && game.effects.rolls.damage_type == 0x88);
    /* The whole round's end (5045:0f6c, cok_combat_end_round) in the battle: acid in the first cell of a size 2 footprint,
     * floor in the rest, counts: its 1d6 is said and dealt. */
    qsquare_fresh();
    m = qsquare_member(10, 10, 2);
    int8_t dx = 0, dy = 0;
    unsigned probe = 0;
    while (probe < 8 && !cok_combat_footprint(R, 2, probe, &dx, &dy)) ++probe;
    CHECK(probe < 8);
    game.combat.cells[10 + dy][10 + dx] = 0x46;
    game.vm.seed = qsquare_seed(20);
    bool done = false;
    CHECK(game.vm.mode == 5 && cok_combat_end_round(&game, &done) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) < 100 && LOGGED("from Acid"));
    qsquare_fresh();
}

/* 148f:12ab's acid (0x46): 1d6 of acid (the type 0x100) with no centring and no kind; with Cloud Kill's cell too, both. */
static void test_qsquare_acid(void)
{
    const cok_character_layout *L = R->character;
    qsquare_fresh();
    cok_character *m = qsquare_member(10, 10, 1);
    game.combat.cells[10][10] = 0x46;
    game.effects.rolls.damage_type = 0;
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, m, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) < 100 && LOGGED("from Acid"));
    CHECK(game.effects.rolls.damage_type == 0);
    qsquare_fresh();
    cok_character *big = qsquare_member(10, 10, 2);
    for (unsigned j = 0; j < 8; ++j) {
        int8_t dx, dy;
        if (!cok_combat_footprint(R, 2, j, &dx, &dy)) continue;
        game.combat.cells[10 + dy][10 + dx] = j == 0 ? 0x46 : 0x1c;
    }
    cok_field_set8(L, big->record, COK_FIELD_HIGHEST_LEVEL, 8);
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, big, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, big->record, COK_FIELD_HIT_POINTS) <= 98 && LOGGED("from Acid"));
    /* 16b4: DS:bebd is left 0x100 (its byte 0), not put back to Cloud Kill's 0x88. */
    CHECK(game.effects.rolls.damage_type == 0);
    /* Level 3 under the same footprint: the Cloud Kill kills first ("is killed", no hit points left), and the acid after it
     * deals nothing to the dead (148f:2214's active test): no acid text. */
    qsquare_fresh();
    cok_character *dead = qsquare_member(10, 10, 2);
    for (unsigned j = 0; j < 8; ++j) {
        int8_t dx, dy;
        if (!cok_combat_footprint(R, 2, j, &dx, &dy)) continue;
        game.combat.cells[10 + dy][10 + dx] = j == 0 ? 0x46 : 0x1c;
    }
    cok_field_set8(L, dead->record, COK_FIELD_HIGHEST_LEVEL, 3);
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_square(&game, dead, false, false) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, dead->record, COK_FIELD_STATUS) == 6 && LOGGED("is killed"));
    CHECK(cok_field_u8(L, dead->record, COK_FIELD_HIT_POINTS) == 0 && !LOGGED("from Acid"));
    qsquare_fresh();
}

/* 7e76:01fb (events 0x0b and 0x0f): nothing outside a battle, nothing with no combat record; in a battle "is coughing" (only
 * where may-use was set), the uses off, the armour 2 less. */
static void test_qsquare_cough(void)
{
    const cok_character_layout *L = R->character;
    qsquare_fresh();
    cok_character *m = qsquare_member(10, 10, 1);
    CHECK(queen_add_raw(&game, m, 0x1e, 0, 0xff, false));
    char err[300];
    CHECK(cok_character_stats(m, R, &game.item_types, err, sizeof err));
    uint8_t ac = cok_field_u8(L, m->record, COK_FIELD_AC);
    game.vm.mode = 0;
    CHECK(cok_effects_dispatch(&game.effects, m, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(m->combat->may_use == 1 && cok_field_u8(L, m->record, COK_FIELD_AC) == ac);
    game.vm.mode = 5;
    game.vm.character = m->record;
    CHECK(cok_effects_dispatch(&game.effects, m, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is coughing") && m->combat->may_use == 0 && m->combat->may_cast == 0);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_AC) == (uint8_t)(ac - 2));
    /* With no item use left, the cough says nothing (the may-use test), and still stops the casting. */
    log_text[0] = '\0';
    m->combat->may_cast = 1;
    CHECK(cok_effects_dispatch(&game.effects, m, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is coughing") && m->combat->may_cast == 0);
    /* A holder with no combat record: nothing. */
    cok_character *bare = record('T', 0, 0);
    log_text[0] = '\0';
    CHECK(queen_add_raw(&game, bare, 0x1e, 0, 0xff, false));
    CHECK(cok_effects_dispatch(&game.effects, bare, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is coughing"));
    qsquare_fresh();
}

/* The stinking cloud's occupant once (queen_cloud_lay's dedupe): a size-2 footprint over two of the cloud's cells gets the
 * square once (one cough, pinned to a made save). */
static void test_qsquare_occupant(void)
{
    qsquare_fresh();
    cok_character *m = qsquare_member(10, 10, 2);
    int covered = 0;
    for (unsigned j = 0; j < 8; ++j) {
        int8_t dx, dy;
        if (!cok_combat_footprint(R, 2, j, &dx, &dy)) continue;
        int x = 10 + dx, y = 10 + dy;
        /* the stinking cloud's cells: 10,10 (the centre), 11,10 (east), 11,11 (south-east), 10,11 (south) */
        if ((x == 10 && y == 10) || (x == 11 && y == 10) || (x == 11 && y == 11) || (x == 10 && y == 11)) ++covered;
    }
    CHECK(covered >= 2);
    qcloud_caster(10, 10, 0x22);
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    CHECK(qcloud_count("starts to cough") == 1 && cok_character_find_effect(m, 0x1e) != NULL);
    qsquare_fresh();
}

/* A party member on the spell's centre (cell 1 of Stinking Cloud) is an occupant: the cloud is laid, and its square runs at
 * the lay (part 39e: a made save, pinned, "starts to cough"; the square's stinking branch, not a stop). */
static void test_qcloud_occupant(void)
{
    qcloud_reset();
    game.combat.active = true;
    cok_character *a = record('A', 0, 0);
    place(a, 10, 10);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    game.vm.character = a->record;
    game.spell_x = 10;
    game.spell_y = 10;
    game.effects.rolls.spell = 0x22;
    game.error[0] = '\0';
    log_text[0] = '\0';
    game.vm.seed = qsquare_seed(20);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.combat.clouds != NULL && game.combat.clouds->covered[1]);
    CHECK(qcloud_count("starts to cough") == 1 && cok_character_find_effect(a, 0x1e) != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    qcloud_reset();
}

/* 148f:2817 (not dispelled) on a node of 3 rounds: 2, then 1, then gone at the third round's end: its cells back to the terrain
 * kept, "The air clears a little..." once. A Blade Barrier: "The blade barrier is gone" then "The air clears a little...". A
 * body (not taken back) on a cell takes the body's tile (0x1f). Two overlapping clouds, the first going: the second's cells are
 * laid again (2766); the first's own cells that the second does not cover are the floor. A node of rounds 0x80 keeps and
 * counts down to 0x7f (unsigned). */
static void test_qcloud_age(void)
{
    qcloud_reset();
    game.combat.active = true;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    cok_combat_cloud *p = game.combat.clouds;
    p->age = 3;
    log_text[0] = '\0';
    CHECK(queen_clouds_age(&game, false) && game.combat.clouds == p && p->age == 2);
    CHECK(game.combat.pools == NULL && game.combat.cells[10][10] == 0x1d && !LOGGED("The air clears"));
    CHECK(queen_clouds_age(&game, false) && game.combat.clouds == p && p->age == 1);
    CHECK(queen_clouds_age(&game, false) && game.combat.clouds == NULL);
    CHECK(game.combat.cells[10][10] == COK_COMBAT_FLOOR && game.combat.cells[10][11] == COK_COMBAT_FLOOR);
    CHECK(qcloud_count("The air clears a little...") == 1 && !LOGGED("blade barrier"));
    qcloud_reset();

    /* A body on the centre when it goes: its tile (0x1f) on the cell, the others' floor. */
    game.combat.active = true;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    p = game.combat.clouds;
    p->age = 1;
    game.combat.body[0].character = game.party.count > 0 ? game.party.members[0] : NULL;
    game.combat.body[0].x = 10;
    game.combat.body[0].y = 10;
    game.combat.body[0].cell = COK_COMBAT_FLOOR;
    game.combat.bodies = 1;
    CHECK(queen_clouds_age(&game, false) && game.combat.clouds == NULL);
    CHECK(game.combat.cells[10][10] == COK_COMBAT_BODY && game.combat.cells[10][11] == COK_COMBAT_FLOOR);
    qcloud_reset();

    /* A Blade Barrier: the blade's text first, then the air's. */
    game.combat.active = true;
    qcloud_caster(10, 10, 0x65);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    game.combat.clouds->age = 1;
    log_text[0] = '\0';
    CHECK(queen_clouds_age(&game, false) && game.combat.clouds == NULL);
    const char *blade = strstr(log_text, "The blade barrier is gone");
    const char *air = strstr(log_text, "The air clears a little...");
    CHECK(blade != NULL && air != NULL && blade < air);
    qcloud_reset();

    /* Two overlapping clouds: (10, 10) with age 1 goes; the second at (11, 10) (age 5) keeps its cells, laid again. */
    game.combat.active = true;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    cok_combat_cloud *first = game.combat.clouds;
    first->age = 1;
    qcloud_caster(11, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    cok_combat_cloud *second = game.combat.clouds;
    second->age = 5;
    CHECK(queen_clouds_age(&game, false) && game.combat.clouds == second && second->next == NULL);
    /* map rows are y: (10, 10) and (10, 11) are the first's alone (floor); (11, 10) and (11, 11) are the second's again */
    CHECK(game.combat.cells[10][10] == COK_COMBAT_FLOOR && game.combat.cells[11][10] == COK_COMBAT_FLOOR);
    CHECK(game.combat.cells[10][11] == 0x1d && game.combat.cells[11][11] == 0x1d);
    qcloud_reset();

    /* An unsigned count: a node of 0x80 rounds keeps (no signed test) and counts down. */
    game.combat.active = true;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    game.combat.clouds->age = 0x80;
    CHECK(queen_clouds_age(&game, false) && game.combat.clouds != NULL && game.combat.clouds->age == 0x7f);
    qcloud_reset();
}

/* The lay's edges: a cell of terrain 0 is kept and not covered (5837:137a gives 0: 7fd8:0b6c's under > 0); the screen is
 * centred on the spell's cell (5837:0846, forced) as cok_arena_centre alone centres it; a body taken back (its record NULL:
 * 148f:2817's test at 2913) is not a body when the cloud goes (the cell takes the terrain kept, not 0x1f); and the pool's 0x46
 * nodes in use stop the next lay (1df9:02fc's NULL, written at 0000:0000), the 0x46th itself laid. */
static void test_qcloud_edges(void)
{
    qcloud_reset();
    game.combat.active = true;
    game.combat.cells[10][11] = 0;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    CHECK(!game.combat.clouds->covered[2] && game.combat.clouds->saved[2] == 0 && game.combat.cells[10][11] == 0);
    qcloud_reset();

    game.combat.active = true;
    game.combat.view_x = 0;
    game.combat.view_y = 0;
    CHECK(cok_arena_centre(&game, 30, 20, 0xff, 8));
    int8_t vx = game.combat.view_x, vy = game.combat.view_y;
    CHECK(vx != 0 || vy != 0);
    qcloud_reset();
    game.combat.active = true;
    game.combat.view_x = 0;
    game.combat.view_y = 0;
    qcloud_caster(30, 20, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.combat.view_x == vx && game.combat.view_y == vy);
    qcloud_reset();

    game.combat.active = true;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    game.combat.clouds->age = 1;
    game.combat.body[0].character = NULL;
    game.combat.body[0].x = 10;
    game.combat.body[0].y = 10;
    game.combat.body[0].cell = COK_COMBAT_FLOOR;
    game.combat.bodies = 1;
    CHECK(queen_clouds_age(&game, false) && game.combat.clouds == NULL);
    CHECK(game.combat.cells[10][10] == COK_COMBAT_FLOOR);
    qcloud_reset();

    game.combat.active = true;
    for (unsigned n = 1; n <= 0x46; ++n) {
        qcloud_caster(10, 10, 0x22);
        CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    }
    qcloud_caster(10, 10, 0x22);
    game.error[0] = '\0';
    CHECK(!queen_cloud_lay(&game) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "1df9:02fc") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    qcloud_reset();
}

/* queen_clouds_age (dispelled true, Dispel Magic's, 39f's): a node marked 0xff goes, its cells back; the others keep their
 * rounds (no count down). */
static void test_qcloud_dispel(void)
{
    qcloud_reset();
    game.combat.active = true;
    qcloud_caster(10, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    cok_combat_cloud *gone = game.combat.clouds;
    gone->age = 0xff;
    qcloud_caster(20, 10, 0x5b);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    cok_combat_cloud *kept = game.combat.clouds;
    kept->age = 4;
    CHECK(queen_clouds_age(&game, true) && game.combat.clouds == kept && kept->next == NULL && kept->age == 4);
    CHECK(game.combat.cells[10][10] == COK_COMBAT_FLOOR && game.combat.cells[10][20] == 0x1c);
    CHECK(queen_clouds_age(&game, true) && game.combat.clouds == kept && kept->age == 4);
    qcloud_reset();
}

/* Battle-only effects (148f:1b66 = cok_combat_battle_only): the list's effect goes, and berserk
 * with the NPC's byte 0xb3 turns the record back to the party (hostile word 0); not without. Leaving
 * (148f:1a69 = cok_combat_leave): inactive, its status, hit points 0 (unless it runs, 3), it leaves
 * the map and loses the battle-only effect. Placing (5837:10bd = cok_combat_place): a free cell
 * takes it, an occupied one does not. */
static void test_battle_only_leave_place(void)
{
    const cok_character_layout *L = R->character;
    /* The list (DS:00a2, 16 ids) holds berserk (0x4d) as its 11th id (DS:00ac): 148f:1b66's loop
     * (148f:017d removes the first node of each id) takes one berserk before 177e:1734 looks for
     * one, so a turned record's single berserk is gone when the test runs, and the record stays
     * hostile; with a second berserk left, it goes back (+0x66 0). The removal's other id is the
     * list's second entry (0x03). */
    uint8_t only = cok_data_u8_at(R->data, COK_DATA_BATTLE_ONLY, 1);
    for (int berserk = 0; berserk < 3; ++berserk) {
        battle_clear();
        cok_character *c = record('T', 1, 0);
        CHECK(cok_character_add_effect(c, only, 0, 0, false) != NULL);
        for (int n = 0; n < berserk; ++n)
            CHECK(cok_character_add_effect(c, 0x4d, 0, 0, false) != NULL);
        cok_field_set8(L, c->record, COK_FIELD_NPC, berserk != 0 ? 0xb3 : 0);
        CHECK(cok_combat_battle_only(&game, c) && game.vm.status == COK_ECL_OK);
        CHECK(cok_character_find_effect(c, only) == NULL);
        CHECK((cok_character_find_effect(c, 0x4d) != NULL) == (berserk == 2));
        CHECK(cok_combat_field_word(R, c->record, COK_FIELD_HOSTILE) == (berserk == 2 ? 0u : 1u));
    }
    battle_clear();
    /* Leaving: a record on the map, its combatant off. */
    cok_character *c = slain('L', 3, 3);
    CHECK(cok_character_add_effect(c, cok_data_u8_at(R->data, COK_DATA_BATTLE_ONLY, 0), 0, 0,
                                   false) != NULL);
    CHECK(cok_combat_leave(&game, c, 4, "Surrenders") && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, c->record, COK_FIELD_ACTIVE) == 0 &&
          cok_combat_field_word(R, c->record, COK_FIELD_STATUS) == 4);
    CHECK(cok_combat_field_word(R, c->record, COK_FIELD_HIT_POINTS) == 0);
    CHECK(game.combat.combatant[1].size == 0 && game.combat.occupant[3][3] == 0);
    CHECK(cok_character_find_effect(c, cok_data_u8_at(R->data, COK_DATA_BATTLE_ONLY, 0)) == NULL);
    game.vm.mode = 0;
    battle_clear();
    /* Placing: a combatant of size 1 is put at (9, 9), which is free; another placed there after it
     * is not (its occupant), and its size is 0. */
    battle_clear();
    c = record('P', 0, 0);
    cok_field_set8(L, c->record, COK_FIELD_SIZE, 1);
    place(c, 1, 1);
    bool placed = false;
    CHECK(cok_combat_place(&game.combat, 5, c, R, 9, 9, false, &placed) && placed);
    CHECK(game.combat.occupant[9][9] == cok_combat_index(&game.combat, c->record));
    cok_character *d = record('Q', 0, 0);
    cok_field_set8(L, d->record, COK_FIELD_SIZE, 1);
    place(d, 2, 2);
    CHECK(cok_combat_place(&game.combat, 5, d, R, 9, 9, false, &placed) && !placed);
    CHECK(game.combat.combatant[cok_combat_index(&game.combat, d->record)].size == 0);
    game.vm.mode = 0;
    battle_clear();
}


/* The spell engine (queen_cast.c, dqk 177e:1900, 849a:0f34, 101b, 10f9, 148f:2214, 7fd8:00f8, 050a):
 * the spell records are the table's (data_dark_queen.c's), so the ids below are the table's kinds:
 * MM (0x0f) kind 2, CLW (0x03) kind 0, Curse (0x02) kind 0xff, a kind 1, a kind 3 and a kind 4 spell
 * by search. The caster is a record with the class levels set, selected (vm.character). */
static uint8_t spell_of_kind(unsigned kind)
{
    for (unsigned id = 1; id < 0x8d; ++id)
        if (queen_spell_word(&game, id, 0) == kind) return (uint8_t)id;
    return 0;
}

static void set_class(cok_character *c, unsigned k, uint8_t level)
{
    cok_field_set8_at(R->character, c->record, COK_FIELD_CLASS_LEVEL, k, level);
}

/* The caster level (dqk 177e:1900): the non-caster's 6, the kinds' (cleric and mage classes, the moon
 * of the order, the fixed 12), the item's 6, the cap at 0x1f and the undefined kind above 4. */
static void test_caster_level(void)
{
    cok_character *a = record('A', 0, 0);
    uint8_t lv = 0;
    uint8_t mm = 0x0f, clw = 0x03, k1 = spell_of_kind(1), k3 = spell_of_kind(3), k4 = spell_of_kind(4);
    CHECK(k1 != 0 && k3 != 0 && k4 != 0);
    set_class(a, 0, 0);
    set_class(a, 1, 0);
    set_class(a, 4, 0);
    set_class(a, 5, 0);
    CHECK(queen_caster_level(&game, a->record, mm, false, &lv) && lv == 6); /* a non-caster */
    set_class(a, 0, 3);
    set_class(a, 1, 7);
    CHECK(queen_caster_level(&game, a->record, clw, false, &lv) && lv == 7); /* cleric 3, class 1 7 */
    set_class(a, 0, 0);
    set_class(a, 1, 9);
    set_class(a, 4, 6);
    CHECK(queen_caster_level(&game, a->record, k1, false, &lv) && lv == 0); /* class 4 6: -1, none */
    set_class(a, 4, 10);
    CHECK(queen_caster_level(&game, a->record, k1, false, &lv) && lv == 3); /* class 4 10 */
    set_class(a, 4, 0);
    set_class(a, 5, 9);
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, 0);
    a->record[0x19d] = 1; /* magic order 1 */
    CHECK(queen_caster_level(&game, a->record, mm, false, &lv) && lv == 8); /* moon 0: class 5 less 1 */
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, 2);
    CHECK(queen_caster_level(&game, a->record, mm, false, &lv) && lv == 10); /* moon 2: class 5 plus 1 */
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, 1);
    CHECK(queen_caster_level(&game, a->record, mm, false, &lv) && lv == 9); /* moon 1: no change */
    set_class(a, 5, 5);
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, 2);
    CHECK(queen_caster_level(&game, a->record, mm, false, &lv) && lv == 5); /* moon 2, class 5 of 5 */
    set_class(a, 5, 9);
    set_class(a, 4, 18);
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, 0);
    CHECK(queen_caster_level(&game, a->record, mm, false, &lv) && lv == 10); /* class 4 18: 10 over 8 */
    a->record[0x19d] = 0;
    set_class(a, 5, 0);
    set_class(a, 4, 10);
    CHECK(queen_caster_level(&game, a->record, mm, false, &lv) && lv == 2); /* no order: class 4 less 8 */
    CHECK(queen_caster_level(&game, a->record, k4, false, &lv) && lv == 12);
    game.effects.rolls.item = 1;
    CHECK(queen_caster_level(&game, a->record, k4, false, &lv) && lv == 12); /* an item, kind 4 stays */
    CHECK(queen_caster_level(&game, a->record, mm, false, &lv) && lv == 6);  /* an item: 6 */
    game.effects.rolls.item = 0;
    /* The cap: class 0 of 0x25 (37) is 0x1f capped, 37 uncapped. */
    set_class(a, 0, 0x25);
    set_class(a, 1, 0);
    CHECK(queen_caster_level(&game, a->record, clw, true, &lv) && lv == 0x1f);
    CHECK(queen_caster_level(&game, a->record, clw, false, &lv) && lv == 0x25);
    /* The cap compares signed (177e:1900's jle): levels of 0x90 and 0x80 are -112 and -128, the
     * larger 0x90, and it is not capped. */
    set_class(a, 0, 0x90);
    set_class(a, 1, 0x80);
    CHECK(queen_caster_level(&game, a->record, clw, true, &lv) && lv == 0x90);
    /* The larger of classes 0 and 1 is signed (177e:1900's jl): 5 over 0x90 (-112). */
    set_class(a, 0, 5);
    set_class(a, 1, 0x90);
    CHECK(queen_caster_level(&game, a->record, clw, false, &lv) && lv == 5);
    set_class(a, 0, 0x25);
    set_class(a, 1, 0);
    /* A kind above 4 (Curse's 0xff): undefined for a caster, 6 with an item. */
    set_class(a, 0, 0);
    set_class(a, 1, 9);
    set_class(a, 4, 10);
    CHECK(!queen_caster_level(&game, a->record, 0x02, false, &lv) &&
          game.vm.status == COK_ECL_UNDEFINED);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.effects.rolls.item = 1;
    CHECK(queen_caster_level(&game, a->record, 0x02, false, &lv) && lv == 6);
    game.effects.rolls.item = 0;
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, 0);
}

/* The effects' spell_level hook (effect.h, set by adventure.c for 02ed, part 36e): queen_spell_level for the
 * selected character, uncapped (the cap is 0x1f: a class 0 of 0x25 reads 0x25); with none selected the
 * hook fails with the stop (DS:ad67) in the effects' error. */
static void test_resist_level(void)
{
    cok_character *a = record('A', 0, 0);
    uint8_t lv = 0;
    set_class(a, 0, 0x25);
    set_class(a, 1, 0);
    CHECK(game.effects.spell_level != NULL);
    game.vm.character = a->record;
    CHECK(game.effects.spell_level(&game.effects, 0x03, &lv, game.effects.context) && lv == 0x25);
    CHECK(queen_spell_level(&game, 0x03, true, &lv) && lv == 0x1f);
    game.vm.character = NULL;
    CHECK(!game.effects.spell_level(&game.effects, 0x03, &lv, game.effects.context) &&
          strstr(game.effects.error, "DS:ad67") != NULL && game.effects.failed);
    game.effects.failed = false;
    game.effects.error[0] = '\0';
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
}

/* The range (dqk 849a:0f34): MM at level 2 is 14 (the base 6 and 4 a level), CLW 1 (its base 0 and a
 * target), an item's 4 * 6 + 6 (30), the quarter of spell 0x7d, and the caster-level-free kind 4. */
static void test_spell_range(void)
{
    cok_character *a = record('A', 0, 0);
    uint8_t range = 0;
    set_class(a, 4, 10); /* kind 2 at level 2 (class 4 less 8) */
    game.vm.character = a->record;
    CHECK(queen_spell_range(&game, 0x0f, &range) && range == 14);
    CHECK(queen_spell_range(&game, 0x03, &range) && range == 1);
    game.effects.rolls.item = 1;
    CHECK(queen_spell_range(&game, 0x0f, &range) && range == 30);
    game.effects.rolls.item = 0;
    CHECK(queen_spell_range(&game, 0x7d, &range) && range == 1); /* 2 / 4, with a target */
    game.vm.character = NULL;
    CHECK(!queen_spell_range(&game, 0x0f, &range) && game.vm.status == COK_ECL_UNDEFINED);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.vm.character = NULL;
    battle_clear();
}

/* The duration (dqk 849a:101b): the fixed ids, the dice (1d4 + 1, 5d4, 1d4 * 10 + 40) and the caster
 * level's default (level times the table's per-level byte, plus its base). */
static void test_spell_duration(void)
{
    cok_character *a = record('A', 0, 0);
    set_class(a, 4, 10);
    game.vm.character = a->record;
    uint16_t minutes = 0;
    game.vm.seed = 7;
    CHECK(queen_spell_duration(&game, 0x1a, &minutes) && minutes == 0x0ec4);
    CHECK(queen_spell_duration(&game, 0x7a, &minutes) && minutes == 0x5a0);
    uint32_t want = 7;
    CHECK(queen_spell_duration(&game, 0x79, &minutes) && minutes == cok_dice(&want, 1, 4) + 1);
    CHECK(game.vm.seed == want);
    game.vm.seed = 7;
    want = 7;
    CHECK(queen_spell_duration(&game, 0x7f, &minutes) && minutes == cok_dice(&want, 5, 4));
    CHECK(game.vm.seed == want);
    game.vm.seed = 7;
    want = 7;
    CHECK(queen_spell_duration(&game, 0x80, &minutes) && minutes == cok_dice(&want, 1, 4) * 10 + 40);
    /* Bless (0x01): the level 2 (kind 0 with no class 0 or 1 level: class 1 at 0, class 4 10, so the
     * class 4 level's 2 is not the cleric's; here the kind 0 level is max(0, 0) = 0). */
    set_class(a, 4, 0);
    set_class(a, 1, 0);
    CHECK(queen_spell_duration(&game, 0x01, &minutes) &&
          minutes == queen_spell_byte(&game, 0x01, 6) * 0 + queen_spell_byte(&game, 0x01, 5));
    game.vm.character = NULL;
    battle_clear();
}

/* Magic Missile (dqk 7fd8:050a, 849a:10f9) on a hostile in the battle: the level 2 caster's (class 4
 * 10) lv 3 gives one die, 1d4 + 1. The target loses it, says "takes N points of damage from Magic"
 * in the flash (one draw for the die, then the flash's four frames: five draws), and may no longer
 * cast. */
static void test_magic_missile(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    t->combat->may_cast = 1;
    set_class(a, 4, 10);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = 0x0f;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 0x4e);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 0x4e);
    game.vm.seed = seed_from(1, (const unsigned[]){4, 3, 3}); /* the die is 3: 4 points */
    uint32_t want = game.vm.seed;
    cok_dice(&want, 1, 4);
    for (unsigned k = 0; k < 4; ++k) cok_tp_random(&want, 1000);
    CHECK(queen_magic_missile(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 0x4e - 4);
    CHECK(LOGGED("takes 4 points of damage from Magic") && t->combat->may_cast == 0);
    CHECK(game.effects.rolls.damage_type == 0);
    battle_clear();
    game.spell_target_count = 0;
}

/* The caster's dice and the target's hit points in CLW (dqk 7fd8:00f8): a deity 4 caster rolls its
 * bonus d8 first, then the heal's d8; another rolls the heal's alone; none with no target. The heal
 * is "is partially healed"; the guard (effect 0xd7) keeps it. */
static void test_cure_light(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = 0x03;
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 40);
    a->record[0x19b] = 4;
    game.vm.seed = 11;
    uint32_t want = 11;
    uint8_t bonus = cok_dice(&want, 1, 8);
    uint8_t amount = (uint8_t)(cok_dice(&want, 1, 8) + bonus);
    cok_tp_random(&want, 1000); /* the say's speed wait (speed 0: 10 ms, one draw) */
    CHECK(queen_cure_light(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 1 + amount);
    CHECK(LOGGED("is partially healed"));
    a->record[0x19b] = 0;
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    game.vm.seed = 11;
    want = 11;
    amount = cok_dice(&want, 1, 8);
    cok_tp_random(&want, 1000);
    CHECK(queen_cure_light(&game) && game.vm.seed == want);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 1 + amount);
    /* Fully: the most is 5, the heal takes it there. */
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 5);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    log_text[0] = '\0';
    CHECK(queen_cure_light(&game) && LOGGED("is fully healed"));
    /* The guard: effect 0xd7 holds the heal off. */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    CHECK(cok_character_add_effect(t, 0xd7, 0, 0, false) != NULL);
    log_text[0] = '\0';
    CHECK(queen_cure_light(&game) && cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 1);
    CHECK(!LOGGED("healed"));
    /* No target: no roll at all. */
    game.spell_target_count = 0;
    want = game.vm.seed;
    CHECK(queen_cure_light(&game) && game.vm.seed == want);
    game.vm.character = NULL;
    battle_clear();
}

/* The saving throw (dqk 148f:1886, queen_save) against a type 4 saving throw of 10 (the record's
 * byte at +0x8f). A holder of 0x76 rolls 1 and fails with one draw and no event; a natural 1 fails
 * and a 20 saves, both with no event 0x0c (save_type keeps its sentinel). Otherwise the roll is d20
 * plus the save bonus (+0xcb, signed) plus the mage's moon (class 5 above 0 and order above 0, both
 * unsigned: order 1-3 reads COK_VAR_MOONS, 4-6 COK_VAR_MOON_DAYS; the byte 0 takes one off, 2 adds
 * one); the event 0x0c runs with save_type set. An order past the moons stops, cited. */
static void test_queen_save(void)
{
    const uint8_t type = 4;
    const cok_character_layout *L = R->character;
    cok_character *a, *t;
    bool made;
    game.vm.mode = 5; /* the battle */
    duel(&a, &t);
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, type, 10);
    CHECK(cok_character_add_effect(t, 0x76, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    game.effects.rolls.save_type = 0x55;
    made = true;
    CHECK(queen_save(&game, t, type, 0, &made) && !made && game.vm.seed == want);
    CHECK(game.effects.rolls.save_roll == 1 && game.effects.rolls.save_type == 0x55);
    CHECK(game.vm.status == COK_ECL_OK);
    /* Without the holder: a natural 20 saves and a natural 1 fails, both with no event. */
    duel(&a, &t);
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, type, 10);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    game.effects.rolls.save_type = 0x55;
    made = false;
    CHECK(queen_save(&game, t, type, 0, &made) && made && game.effects.rolls.save_type == 0x55);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    made = true;
    CHECK(queen_save(&game, t, type, 0, &made) && !made && game.effects.rolls.save_type == 0x55);
    /* A roll of 10 against 10 saves; the mage of order 1 with moon 0 rolls 9 (fails), moon 2 rolls
     * 11, and moon 1 or 3 leave the 10. Threshold 11 then saves only with moon 2. */
    for (unsigned threshold = 10; threshold <= 11; ++threshold)
        for (uint8_t phase = 0; phase <= 3; ++phase) {
            duel(&a, &t);
            set_class(t, 5, 3);
            cok_field_set8(L, t->record, COK_FIELD_MAGIC_ORDER, 1);
            cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, phase);
            cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, type, (uint8_t)threshold);
            game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
            made = false;
            CHECK(queen_save(&game, t, type, 0, &made) && game.vm.status == COK_ECL_OK);
            int roll = 10 + (phase == 0 ? -1 : phase == 2 ? 1 : 0);
            CHECK(made == (roll >= (int)threshold));
            CHECK(game.effects.rolls.save_roll == roll && game.effects.rolls.save_type == type);
        }
    /* Order 4 reads COK_VAR_MOON_DAYS[0] (0 takes one off), not the phases. */
    duel(&a, &t);
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, type, 10);
    set_class(t, 5, 3);
    cok_field_set8(L, t->record, COK_FIELD_MAGIC_ORDER, 4);
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOON_DAYS, 0, 0);
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, 2);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    made = true;
    CHECK(queen_save(&game, t, type, 0, &made) && !made && game.effects.rolls.save_roll == 9);
    /* Class 5 0x80 is above 0 (unsigned): the same moon 0 takes one off. */
    duel(&a, &t);
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, type, 10);
    set_class(t, 5, 0x80);
    cok_field_set8(L, t->record, COK_FIELD_MAGIC_ORDER, 1);
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    made = true;
    CHECK(queen_save(&game, t, type, 0, &made) && !made && game.effects.rolls.save_roll == 9);
    /* The save bonus is signed: -2 (0xfe) takes 2 off the 10. */
    duel(&a, &t);
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, type, 9);
    cok_field_set8(L, t->record, COK_FIELD_SAVE_BONUS, 0xfe);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    made = true;
    CHECK(queen_save(&game, t, type, 0, &made) && !made && game.effects.rolls.save_roll == 8);
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, type, 8);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    made = false;
    CHECK(queen_save(&game, t, type, 0, &made) && made);
    /* The roll wraps as a byte and is compared unsigned (1886's jbe): -16 (0xf0) on a 10 is 0xfa,
     * at or above a saving throw of 10. */
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, type, 10);
    cok_field_set8(L, t->record, COK_FIELD_SAVE_BONUS, 0xf0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    made = false;
    CHECK(queen_save(&game, t, type, 0, &made) && made && game.effects.rolls.save_roll == 0xfa);
    /* Order 7 is past the moons' days: stopped, cited. */
    duel(&a, &t);
    set_class(t, 5, 3);
    cok_field_set8(L, t->record, COK_FIELD_MAGIC_ORDER, 7);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    made = true;
    CHECK(!queen_save(&game, t, type, 0, &made) && game.vm.status == COK_ECL_UNPORTED &&
          strstr(game.error, "148f:1886") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    battle_clear();
}

/* The apply's saving throw (dqk 849a:10f9) with Ray of Enfeeblement (0x21: save kind 1, type 4, effect
 * 0x1d "is weakened"): a natural 20 saves it (no effect, "is Unaffected"), a natural 1 fails it (the
 * effect is added with its text); status 10 saves it with no roll, so a roll of 1 does not fail it. */
static void test_spell_apply(void)
{
    const uint8_t ray = 0x21, type = 4;
    cok_character *a, *t;
    CHECK(queen_spell_word(&game, ray, 0x0a) == 1 && queen_spell_byte(&game, ray, 0x0c) == type &&
          queen_spell_byte(&game, ray, 0x0e) == 0x1d);
    game.vm.mode = 5; /* the battle */
    /* No target (count 0): the damage type it was given is kept (DS:bebd is set before 10f9's
     * count test). */
    game.spell_target_count = 0;
    game.effects.rolls.damage_type = 8;
    CHECK(queen_spell_apply(&game, 0x0f, 0, false, 3, 2, "") && game.effects.rolls.damage_type == 2);
    /* Saved by a natural 20. */
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = ray;
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, type, 10);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    CHECK(queen_spell_apply(&game, ray, 0, false, 0, 0, "is weakened") && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x1d) == NULL && LOGGED("is Unaffected"));
    /* A natural 1 fails it: the effect is added and said. */
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = ray;
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, type, 10);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(queen_spell_apply(&game, ray, 0, false, 0, 0, "is weakened") && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x1d) != NULL && LOGGED("is weakened"));
    /* Status 10 saves it without a roll: the natural 1 that would fail it is not drawn. */
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = ray;
    cok_field_set8(R->character, t->record, COK_FIELD_STATUS, 10);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(queen_spell_apply(&game, ray, 0, false, 0, 0, "is weakened") && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x1d) == NULL && LOGGED("is Unaffected"));
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* The touch (dqk 849a:10f9's +3 0xff): each target's hit roll (148f:1771, the caster against its
 * armour class, 0 here: a natural 20 hits, a natural 1 misses). A hit applies the damage; a miss zeroes
 * the damage for this target and every later one, and saves this target. Invisibility to Animals (0x50,
 * save kind 0, effect 0x45) takes its effect either way; Cause Blindness (0x26, save kind 1, type 4,
 * effect 0x21) is refused once a miss has saved its target. */
static void test_spell_touch(void)
{
    const uint8_t invis = 0x50, blind = 0x26;
    cok_character *a, *t, *t2;
    game.vm.mode = 5; /* the battle */
    CHECK(queen_spell_byte(&game, invis, 0x03) == 0xff && queen_spell_word(&game, invis, 0x0a) == 0 &&
          queen_spell_byte(&game, invis, 0x0e) == 0x45);
    CHECK(queen_spell_byte(&game, blind, 0x03) == 0xff && queen_spell_word(&game, blind, 0x0a) == 1 &&
          queen_spell_byte(&game, blind, 0x0e) == 0x21);
    /* A hit: 3 points of damage, and the effect. */
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = invis;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    CHECK(queen_spell_apply(&game, invis, 0, false, 3, 8, "") && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 7);
    CHECK(LOGGED("takes 3 points of damage from Magic") && cok_character_find_effect(t, 0x45) != NULL);
    /* A miss on the first target and a hit on the second (armour class 0): no damage to either, since
     * the miss zeroed the amount; both take the kind-0 effect. */
    duel(&a, &t);
    game.vm.character = a->record;
    t2 = record('N', 1, 0);
    place(t2, 7, 5);
    cok_field_set8(R->character, t2->record, COK_FIELD_ACTIVE, 1);
    game.spell_targets[1] = t;
    game.spell_targets[2] = t2;
    game.spell_target_count = 2;
    game.effects.rolls.spell = invis;
    game.vm.seed = seed_from(2, (const unsigned[]){20, 1, 1, 20, 20, 20});
    CHECK(queen_spell_apply(&game, invis, 0, false, 3, 8, "") && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 10);
    CHECK(cok_field_u8(R->character, t2->record, COK_FIELD_HIT_POINTS) == 10);
    CHECK(!LOGGED("takes 3") && cok_character_find_effect(t, 0x45) != NULL &&
          cok_character_find_effect(t2, 0x45) != NULL);
    /* A miss saves its target: Cause Blindness's kind-1 effect is refused, with the save roll (1) first
     * and the touch's miss (1) after it. */
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = blind;
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 1, 1, 20, 1, 1});
    CHECK(queen_spell_apply(&game, blind, 0, false, 0, 0, "is blind") && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x21) == NULL && LOGGED("is Unaffected"));
    /* A hit with the save failed: the kind-1 effect is added. */
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = blind;
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 1, 1, 20, 20, 20});
    CHECK(queen_spell_apply(&game, blind, 0, false, 0, 0, "is blind") && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x21) != NULL && LOGGED("is blind"));
    /* The touch's event 0x0b runs on the target with no stop: a holder of 0x04 (Dispel Evil's; 78e4:0168,
     * now ported as the row's COK_FX_EVIL_AVOID) makes an attacker of creature flag 1 7 worse. The touch's
     * hit roll (148f:1771) rolls its d20 after that event and overwrites the roll, so the touch hits as it
     * does without 0x04 (the d20 of 4 hits either way: thac0 0, AC 0). The -7 itself is checked at event
     * 0x0b (cok_effects_dispatch), with the attacker's flag 1 and without it. */
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = invis;
    cok_field_set8(R->character, a->record, COK_FIELD_THAC0, 0);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CREATURE_FLAGS, 0, 1);
    CHECK(cok_character_add_effect(t, 0x04, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 4, 4});
    CHECK(queen_spell_apply(&game, invis, 0, false, 3, 8, "") && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 7 && game.effects.rolls.attack_roll == 4);
    game.effects.rolls.attack_roll = 9;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0b) && game.effects.rolls.attack_roll == 2);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CREATURE_FLAGS, 0, 0);
    game.effects.rolls.attack_roll = 9;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0b) && game.effects.rolls.attack_roll == 9);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* The plain applies (queen_cast.c's table, 7fd8's routines): queen_spell_handler takes the plain ids
 * (their texts are checked against the routines in test_dark_queen.c) and CLW and MM, and no other id.
 * Shield (0x13: save kind 0, the caster alone) adds its effect to the caster with "is shielded" said. */
static void test_plain_apply(void)
{
    game.vm.mode = 5; /* the battle */
    uint16_t ds = 0;
    static const unsigned band_a2[] = {0x04, 0x09, 0x14, 0x25, 0x3a, 0x40, 0x42, 0x47, 0x48, 0x62};
    for (unsigned id = 0; id < 0x100; ++id) {
        bool plain = queen_plain_text((uint8_t)id, &ds) != NULL;
        bool a2 = false;
        for (size_t i = 0; i < sizeof band_a2 / sizeof *band_a2; ++i) a2 = a2 || band_a2[i] == id;
        bool a3 = id == 0x01 || id == 0x02 || id == 0x20 || id == 0x2a || id == 0x3e || id == 0x49 ||
                  id == 0x76;
        bool b2 = id == 0x2f || id == 0x73 || id == 0x85 || id == 0x4a || id == 0x57; /* queen_area.c's band b2 */
        bool b3 = id == 0x33 || id == 0x81; /* queen_area.c's band b3 */
        bool c1 = id == 0x17 || id == 0x31 || id == 0x5e || id == 0x6c || id == 0x4f || id == 0x51 || id == 0x0a ||
                  id == 0x3f || id == 0x60 || id == 0x1b; /* queen_band_c.c's c1 */
        bool c2 = id == 0x15 || id == 0x4e || id == 0x52 || id == 0x54; /* queen_area.c's band c2 */
        bool c3 = id == 0x56 || id == 0x5d; /* queen_band_c.c's c3 */
        bool c4 = id == 0x30 || id == 0x37 || id == 0x0c || id == 0x0d; /* queen_band_c.c's c4 */
        bool c5 = id == 0x1c || id == 0x2b || id == 0x3d || id == 0x59; /* queen_band_c.c's c5 */
        bool c6 = id == 0x24 || id == 0x46 || id == 0x28 || id == 0x44 || id == 0x38 || id == 0x4c ||
                  id == 0x27 || id == 0x6a; /* queen_band_c.c's c6 (Cure Disease 0x27, 0x6a: part 46c) */
        bool c7 = id == 0x29 || id == 0x2e || id == 0x53 || id == 0x55; /* queen_band_c.c's c7 */
        bool d1 = id == 0x67 || id == 0x68 || id == 0x6f || id == 0x72 || id == 0x8a; /* queen_band_d.c's d1 */
        bool d2 = id == 0x74; /* queen_cast.c's Mass Invisibility (band d2) */
        bool d3 = id == 0x6e || id == 0x7d || id == 0x8b || id == 0x8c; /* queen_band_d.c's d3 (Death Spell, Power Word Kill, 0x8b, 0x8c) */
        bool d4 = id == 0x6d || id == 0x75 || id == 0x7b; /* queen_band_d.c's d4 */
        bool d5 = id == 0x78 || id == 0x79; /* queen_band_d.c's d5 */
        bool d6 = id == 0x7e || id == 0x71; /* queen_band_d.c's d6 */
        bool cl = id == 0x22 || id == 0x5b || id == 0x65; /* part 39d: queen_cloud.c's lay (queen_area.c's switch) */
        bool u = id == 0x7f || id == 0x80 || id == 0x83 || id == 0x84 || id == 0x86 || id == 0x89; /* part 50a: queen_band_c.c's use_* (Use an item) */
        bool raise = id == 0x0e || id == 0x1a || id == 0x23 || id == 0x43 || id == 0x6b || id == 0x4b || id == 0x66 ||
                     id == 0x69; /* queen_band_c.c's raise block (part 46d: the camp's seven, Neutralize twice) */
        CHECK((queen_spell_handler((uint8_t)id) != NULL) ==
              (plain || a2 || id == 0x03 || id == 0x0f || a3 || b2 || b3 || id == 0x5c || id == 0x7c || c1 || c2 || c3 ||
               c4 || c5 || c6 || c7 || d1 || d2 || d3 || d4 || d5 || d6 || cl || raise || u)); /* 0x5c: band b4, 0x7c: b5 */
    }
    CHECK(queen_spell_handler(0x5f) == NULL); /* no routine in the original (DS:af45 + 0x17c): the stand-in for a spell with no handler */
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = a;
    game.spell_target_count = 1;
    game.effects.rolls.spell = 0x13;
    uint8_t effect = queen_spell_byte(&game, 0x13, 0x0e);
    CHECK(effect != 0 && queen_spell_word(&game, 0x13, 0x0a) == 0);
    CHECK(queen_spell_handler(0x13) != NULL && queen_spell_handler(0x13)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(a, effect) != NULL && LOGGED("is shielded"));
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* The slot a test's handler of event 0x0b puts in place of the target (none: kept), and the count of
 * targets it leaves (0: kept). */
static cok_character *slot_to;
static uint8_t slot_count;

static bool swap_slot(cok_effects *fx, void *context)
{
    cok_adventure *g = context;
    if (slot_to != NULL) *fx->target = slot_to;
    if (slot_count != 0) g->spell_target_count = slot_count;
    return true;
}

/* The touch reads the slot again after its event 0x0b (dqk 849a:10f9 1247-133e) and the count each
 * pass (1347). No ported Dark Queen handler swaps a slot (its 0x47 is Faerie Fire's armour, a row of its own), so a copy of
 * the rules puts effect 0x22 (in no list) on event 0x0b alone with Champions' 0x4a handler (3f44:26a5:
 * a d20 of 1 calls fx->dispel), whose hook here swaps the slot or cuts the count. The swap: the hit
 * roll (against its armour class, not recomputed), the damage and the effect go to the record put in
 * the slot. The cut to 1 on the first target's
 * event leaves the second untouched. */
static void test_spell_touch_slot(void)
{
    const uint8_t invis = 0x50, turn = 0x22;
    const cok_rules_effects *E = &R->effects;
    static cok_rules rules;
    static cok_rules_effect handlers[0x100];
    static const uint8_t *events[0x20];
    static const uint8_t on_touch[] = {turn, 0};
    CHECK(turn < E->count && E->count <= 0x100 && 0x0b < E->event_count && E->event_count <= 0x20);
    rules = *R;
    memcpy(handlers, E->handlers, E->count * sizeof *handlers);
    handlers[turn] = (cok_rules_effect){.handler = COK_FX_DISPELLING};
    for (unsigned e = 0; e < E->event_count; ++e) events[e] = E->events[e];
    events[0x0b] = on_touch;
    rules.effects.handlers = handlers;
    rules.effects.events = events;
    bool (*dispel)(cok_effects *, void *) = game.effects.dispel;
    game.rules = game.effects.rules = &rules;
    game.effects.dispel = swap_slot;
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t, *t2;
    for (int cut = 0; cut < 2; ++cut) {
        duel(&a, &t);
        t2 = record('N', 1, 0);
        place(t2, 7, 5);
        cok_field_set8(R->character, t2->record, COK_FIELD_ACTIVE, 1);
        CHECK(cok_character_add_effect(t, turn, 0, 0, false) != NULL);
        game.vm.character = a->record;
        game.spell_targets[1] = t;
        game.spell_targets[2] = cut ? t2 : NULL;
        game.spell_target_count = cut ? 2 : 1;
        game.effects.rolls.spell = invis;
        slot_to = cut ? NULL : t2;
        slot_count = cut ? 1 : 0;
        /* The stats (0be2) are recomputed for the target before the event, and the armour class is
         * read from the slot after it: the swap's t has 60 from its base and t2 keeps its 0 over a
         * base of 60; the cut's t has 0 from its base over a stale 60. The hit's 10 (with THAC0 10)
         * meets 0, not 60. */
        cok_field_set8(R->character, t->record, COK_FIELD_BASE_AC, cut ? 0 : 60);
        cok_field_set8(R->character, t->record, COK_FIELD_AC, 60);
        cok_field_set8(R->character, t2->record, COK_FIELD_BASE_AC, 60);
        /* The handler's d20 of 1, then the hit's 10. */
        game.vm.seed = seed_from(2, (const unsigned[]){20, 1, 1, 20, 10, 10});
        CHECK(queen_spell_apply(&game, invis, 0, false, 3, 8, "") && game.vm.status == COK_ECL_OK);
        cok_character *hit = cut ? t : t2, *left = cut ? t2 : t;
        CHECK(game.spell_targets[1] == hit && game.spell_target_count == 1);
        CHECK(cok_field_u8(R->character, hit->record, COK_FIELD_HIT_POINTS) == 7 &&
              cok_character_find_effect(hit, 0x45) != NULL);
        CHECK(cok_field_u8(R->character, left->record, COK_FIELD_HIT_POINTS) == 10 &&
              cok_character_find_effect(left, 0x45) == NULL);
    }
    game.rules = game.effects.rules = R;
    game.effects.dispel = dispel;
    slot_to = NULL;
    slot_count = 0;
    game.spell_targets[2] = NULL;
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* The damage's text and the death (dqk 148f:2214): a casting target "lost a spell" and its byte
 * marked 0x80; one brought down says "Goes Down and is Dying" (status 5), and quiet with bit 8 says
 * "Goes Down" alone; a hit 10 or more past the hit points leaves status 6 (177e:17a0), "is killed"
 * alone, without "Goes Down". */
static void test_spell_damage(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    memset(t->record + 0xce, 0, 0x89);
    t->record[0xce + 0x50] = 0x21;
    t->combat->spell = 0x21;
    t->combat->initiative = 5;
    game.vm.seed = seed_from(1, (const unsigned[]){4, 4, 4});
    uint32_t want = game.vm.seed;
    for (unsigned k = 0; k < 5; ++k) cok_tp_random(&want, 1000); /* 4 frames, "lost a spell"'s wait */
    CHECK(queen_cast_damage(&game, t, 2, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want);
    CHECK(LOGGED("lost a spell") && t->record[0xce + 0x50] == 0xa1);
    CHECK(t->combat->spell == 0 && t->combat->initiative == 0 && t->combat->may_cast == 0);
    CHECK(LOGGED("takes 2 points of damage from Magic"));
    battle_clear();
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_STATUS, 6);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){4, 4, 4});
    /* The damage leaves the target dying (status 5) before the text is chosen (148f:2214 reads the
     * status after 177e:17a0): "Goes Down and is Dying", the death's sound 6 and the target inactive. */
    CHECK(queen_cast_damage(&game, t, 5, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("Goes Down and is Dying;") && LOGGED("sound: 6;"));
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0);
    battle_clear();
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_STATUS, 5);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 8);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){4, 4, 4});
    CHECK(queen_cast_damage(&game, t, 5, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("Goes Down;") && !LOGGED("and is Dying") && !LOGGED("is killed"));
    battle_clear();
    /* 12 points on 1: 11 past it, status 6 (177e:17a0's > 9), "is killed" alone. */
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){4, 4, 4});
    CHECK(queen_cast_damage(&game, t, 12, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6);
    CHECK(LOGGED("is killed;") && !LOGGED("Goes Down") && !LOGGED("and is Dying"));
    battle_clear();
    /* A save of kind 2 halves the damage (signed: 5 is 2), and one point is the singular text. */
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 10);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){4, 4, 4});
    CHECK(queen_cast_damage(&game, t, 5, 2, true) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 8);
    CHECK(LOGGED("takes 2 points of damage from Magic"));
    CHECK(queen_cast_damage(&game, t, 1, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("takes 1 point of damage from Magic"));
    /* The source by the type less bit 8: 9 is Fire, 2 Cold; 0x10 has none (not 1, 2, 4, nor 8 alone). */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    game.effects.rolls.damage_type = 9;
    CHECK(queen_cast_damage(&game, t, 1, 0, false) && LOGGED("takes 1 point of damage from Fire;"));
    game.effects.rolls.damage_type = 2;
    CHECK(queen_cast_damage(&game, t, 1, 0, false) && LOGGED("takes 1 point of damage from Cold;"));
    log_text[0] = '\0';
    game.effects.rolls.damage_type = 0x10;
    CHECK(queen_cast_damage(&game, t, 1, 0, false) && LOGGED("takes 1 point of damage ;"));
    game.effects.rolls.damage_type = 0;
    battle_clear();
}

/* A flash in the battle (dqk 51c2:0731, mode 5): kind 0 draws its four frames and the speed's pause
 * (var 0x12 at 2: a draw of 200 ms), kind 1 its passes of four frames (var 0x12 + 1 times) and no
 * pause. A target off the view is centred on (the view moves). */
static void test_flash_draws(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x17));
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 2);
    game.vm.seed = 5;
    uint32_t want = 5;
    for (unsigned k = 0; k < 5; ++k) cok_tp_random(&want, 1000);
    CHECK(cok_arena_flash(&game, t, 0, "burst") && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && LOGGED("sound: 4;") && !LOGGED("sound: 5;"));
    log_text[0] = '\0';
    game.vm.seed = 5;
    want = 5;
    for (unsigned k = 0; k < 12; ++k) cok_tp_random(&want, 1000);
    CHECK(cok_arena_flash(&game, t, 1, "effect") && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && LOGGED("sound: 5;") && !LOGGED("sound: 4;"));
    /* A target off the view (30, 20 from the corner 0, 0) is centred on first (5837:0846(x, y, 3,
     * 8): the corner 27, 17). */
    duel_at(&a, &t, 30, 20);
    CHECK(game.combat.view_x == 0 && game.combat.view_y == 0);
    CHECK(cok_arena_flash(&game, t, 0, "burst") && game.vm.status == COK_ECL_OK);
    CHECK(game.combat.view_x == 27 && game.combat.view_y == 17);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    battle_clear();
}

/* Band a2's one-target damage and heals (queen_cast.c's, 7fd8's band a2): each handler's draws in the original's
 * order (the dice before the level; a deity 4 caster's bonus before the target test), the amount, the damage's
 * text, and the flash that follows a hit (four frames at speed 0). Their saves and touches are the apply's. */
static bool run_handler(uint8_t spell)
{
    queen_spell_fn *handler = queen_spell_handler(spell);
    return handler != NULL && handler(&game) && game.vm.status == COK_ECL_OK;
}

static void set_target(cok_character *a, cok_character *t, uint8_t spell)
{
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = spell;
}

static uint8_t hit_points(const cok_character *c)
{
    return cok_field_u8(R->character, c->record, COK_FIELD_HIT_POINTS);
}

static void set_hit_points(cok_character *c, uint8_t hp, uint8_t max)
{
    cok_field_set8(R->character, c->record, COK_FIELD_HIT_POINTS, hp);
    cok_field_set8(R->character, c->record, COK_FIELD_MAX_HIT_POINTS, max);
}

static void flash_draws(uint32_t *want, unsigned n)
{
    for (unsigned k = 0; k < n; ++k) cok_tp_random(want, 1000);
}

static void test_band_a2_damage(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    /* The apply reads the caster level for every spell (its effect's value, 849a:10f9), and the kind 255 of the
     * damage spells (Cause Light, Serious and Critical: the computer's only) has none for a caster with class
     * levels: the non-caster's 6 (class 0, 5 and 4 below 8, 1 below 9) is the level here. */
    set_class(a, 0, 0);
    set_class(a, 1, 0);
    set_class(a, 4, 0);
    set_class(a, 5, 0);
    uint8_t lv = 0;
    /* Cause Light (0x04, a touch): 1d8, then the hit roll (20 hits), the damage from magic; one die counted. */
    set_target(a, t, 0x04);
    set_hit_points(t, 0xf0, 0xf0);
    game.vm.seed = seed_from(2, (const unsigned[]){8, 1, 8, 20, 20, 20});
    uint32_t want = game.vm.seed;
    uint8_t amount = cok_dice(&want, 1, 8);
    cok_dice(&want, 1, 20);
    flash_draws(&want, 4);
    CHECK(run_handler(0x04) && game.vm.seed == want);
    CHECK(hit_points(t) == (uint8_t)(0xf0 - amount) && game.effects.rolls.dice == 1);
    CHECK(LOGGED("from Magic") && game.effects.rolls.damage_type == 0);
    /* Cause Serious (0x42, no touch): 2d8 + 1, two dice counted. */
    set_target(a, t, 0x42);
    set_hit_points(t, 0xf0, 0xf0);
    game.vm.seed = 13;
    want = 13;
    amount = (uint8_t)(cok_dice(&want, 2, 8) + 1);
    flash_draws(&want, 4);
    log_text[0] = '\0';
    CHECK(run_handler(0x42) && game.vm.seed == want && game.effects.rolls.dice == 2);
    CHECK(hit_points(t) == (uint8_t)(0xf0 - amount) && LOGGED("from Magic"));
    /* Cause Critical (0x48, a touch, save kind 1): 3d8 + 3 after the save (a natural 1 fails it: one roll) and
     * the hit roll (20). Three dice counted. */
    set_target(a, t, 0x48);
    set_hit_points(t, 0xf0, 0xf0);
    game.vm.seed = seed_from(5, (const unsigned[]){8, 1, 8, 8, 1, 8, 8, 1, 8, 20, 1, 1, 20, 20, 20});
    want = game.vm.seed;
    amount = (uint8_t)(cok_dice(&want, 3, 8) + 3);
    cok_dice(&want, 1, 20);
    cok_dice(&want, 1, 20);
    flash_draws(&want, 4);
    log_text[0] = '\0';
    CHECK(run_handler(0x48) && game.vm.seed == want && game.effects.rolls.dice == 3);
    CHECK(hit_points(t) == (uint8_t)(0xf0 - amount) && LOGGED("from Magic"));
    /* Shocking Grasp (0x14, a touch, the mage's kind 2): 1d8 + the level, the sum a byte. Class 5 at 250 is the
     * level 250 (-6 read as a byte, the floor at class 4's 0 less 8); 8 + 250 is 2 as a byte, and the sum as a
     * word would be 258. Electricity. */
    set_class(a, 0, 40);
    set_class(a, 1, 40);
    set_class(a, 4, 0);
    set_class(a, 5, 250);
    CHECK(queen_caster_level(&game, a->record, 0x14, false, &lv) && lv == 250);
    set_target(a, t, 0x14);
    set_hit_points(t, 0xf0, 0xf0);
    game.vm.seed = seed_from(2, (const unsigned[]){8, 8, 8, 20, 20, 20});
    want = game.vm.seed;
    cok_dice(&want, 1, 8);
    cok_dice(&want, 1, 20);
    flash_draws(&want, 4);
    log_text[0] = '\0';
    CHECK(run_handler(0x14) && game.vm.seed == want);
    CHECK(hit_points(t) == 0xf0 - 2 && LOGGED("takes 2 points of damage from Electricity"));
    /* Burning Hands (0x09 and 0x40, not a touch): the uncapped level (40, the cap would give 31), no dice, from
     * fire (type 9) for the mage's kind; the cleric's (0x40) is the same 40. */
    set_class(a, 0, 40);
    set_class(a, 1, 40);
    set_class(a, 5, 40);
    CHECK(queen_caster_level(&game, a->record, 0x09, false, &lv) && lv == 40);
    CHECK(queen_caster_level(&game, a->record, 0x09, true, &lv) && lv == 31); /* the cap: 0x1f */
    CHECK(queen_caster_level(&game, a->record, 0x40, false, &lv) && lv == 40);
    const uint8_t bh[] = {0x09, 0x40};
    for (unsigned i = 0; i < 2; ++i) {
        set_target(a, t, bh[i]);
        set_hit_points(t, 0xf0, 0xf0);
        game.vm.seed = 17;
        want = 17;
        flash_draws(&want, 4);
        log_text[0] = '\0';
        CHECK(run_handler(bh[i]) && game.vm.seed == want);
        CHECK(hit_points(t) == 0xf0 - 40 && LOGGED("takes 40 points of damage from Fire"));
    }
    /* Underwater: the bar says it has no effect (177e:153c's speed wait: one draw at speed 0) and nothing else: no
     * dice, no damage. */
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1);
    set_target(a, t, 0x09);
    set_hit_points(t, 0xf0, 0xf0);
    game.vm.seed = 17;
    want = 17;
    cok_tp_random(&want, 1000);
    log_text[0] = '\0';
    CHECK(run_handler(0x09) && game.vm.seed == want);
    CHECK(LOGGED("That has no effect underwater!") && hit_points(t) == 0xf0 && !LOGGED("takes"));
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 0);
    /* Shocking Grasp's touch miss (a natural 1 on the hit roll): the dice drawn, nothing dealt, no flash. */
    set_class(a, 0, 0);
    set_class(a, 1, 0);
    set_class(a, 4, 0);
    set_class(a, 5, 0);
    set_target(a, t, 0x14);
    set_hit_points(t, 0xf0, 0xf0);
    game.vm.seed = seed_from(2, (const unsigned[]){8, 1, 8, 20, 1, 1});
    want = game.vm.seed;
    cok_dice(&want, 1, 8);
    cok_dice(&want, 1, 20);
    log_text[0] = '\0';
    CHECK(run_handler(0x14) && game.vm.seed == want);
    CHECK(hit_points(t) == 0xf0 && !LOGGED("takes") && game.effects.rolls.damage_type == 0);
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* The heals (7fd8's 1c2e, 2073 and 2c32; queen_cast.c's heal_first): Cure Serious takes the deity 4 caster's d8
 * first when it has a target, then 2d8, the bonus and 1; Cure Critical reads the bonus before the target test,
 * then 3d8 and the bonus; the druid's Cure Light draws one d8 and ignores the deity. Each heal is "is partially
 * healed" and waits once (the say, one draw at speed 0). */
static void test_band_a2_heals(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    uint32_t want;
    uint8_t amount;
    /* Cure Serious, deity 4: the bonus first (1d8), then 2d8, the bonus and 1. */
    a->record[0x19b] = 4;
    set_hit_points(t, 1, 40);
    game.effects.rolls.spell = 0x3a;
    game.vm.seed = 11;
    want = 11;
    uint8_t bonus = cok_dice(&want, 1, 8);
    amount = (uint8_t)(cok_dice(&want, 2, 8) + bonus + 1);
    cok_tp_random(&want, 1000);
    log_text[0] = '\0';
    CHECK(run_handler(0x3a) && game.vm.seed == want);
    CHECK(hit_points(t) == 1 + amount && LOGGED("is partially healed"));
    /* Deity 0: no bonus die, 2d8 + 1. */
    a->record[0x19b] = 0;
    set_hit_points(t, 1, 40);
    game.vm.seed = 11;
    want = 11;
    amount = (uint8_t)(cok_dice(&want, 2, 8) + 1);
    cok_tp_random(&want, 1000);
    CHECK(run_handler(0x3a) && game.vm.seed == want && hit_points(t) == 1 + amount);
    /* No target: nothing rolled (not even a deity 4 caster's bonus: the test is first, 7fd8:1c34), nothing
     * healed. */
    a->record[0x19b] = 4;
    game.spell_target_count = 0;
    set_hit_points(t, 1, 40);
    game.vm.seed = 11;
    want = 11;
    CHECK(run_handler(0x3a) && game.vm.seed == want && hit_points(t) == 1);
    game.spell_target_count = 1;
    /* Cure Critical, deity 4, no target: its bonus d8 still drawn (before the target test), nothing healed. */
    a->record[0x19b] = 4;
    game.spell_target_count = 0;
    game.vm.seed = 11;
    want = 11;
    cok_dice(&want, 1, 8);
    CHECK(run_handler(0x47) && game.vm.seed == want && hit_points(t) == 1);
    /* Deity 0, no target: no draw at all. */
    a->record[0x19b] = 0;
    game.vm.seed = 11;
    want = 11;
    CHECK(run_handler(0x47) && game.vm.seed == want);
    game.spell_target_count = 1;
    /* Cure Critical with a target: deity 4 is d8 + 3 (the bonus first), then 3d8 and the bonus; deity 0 is 3. */
    a->record[0x19b] = 4;
    set_hit_points(t, 1, 40);
    game.vm.seed = 11;
    want = 11;
    bonus = (uint8_t)(cok_dice(&want, 1, 8) + 3);
    amount = (uint8_t)(cok_dice(&want, 3, 8) + bonus);
    cok_tp_random(&want, 1000);
    CHECK(run_handler(0x47) && game.vm.seed == want && hit_points(t) == 1 + amount);
    a->record[0x19b] = 0;
    set_hit_points(t, 1, 40);
    game.vm.seed = 11;
    want = 11;
    amount = (uint8_t)(cok_dice(&want, 3, 8) + 3);
    cok_tp_random(&want, 1000);
    CHECK(run_handler(0x47) && game.vm.seed == want && hit_points(t) == 1 + amount);
    /* The druid's Cure Light (0x62): one d8, deity 4 or not; no target, no draw. */
    a->record[0x19b] = 4;
    set_hit_points(t, 1, 40);
    game.vm.seed = 11;
    want = 11;
    amount = cok_dice(&want, 1, 8);
    cok_tp_random(&want, 1000);
    CHECK(run_handler(0x62) && game.vm.seed == want && hit_points(t) == 1 + amount);
    game.spell_target_count = 0;
    game.vm.seed = 11;
    CHECK(run_handler(0x62) && game.vm.seed == 11);
    game.spell_target_count = 1;
    a->record[0x19b] = 0;
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* Cure Blindness (7fd8:0ff6, 148f:1bc6): a holder of the blindness (0x21) is said "is Cured" (waited), loses it,
 * and the target "can see" is flashed (kind 1: one pass of four frames at speed 0). A target without it: nothing.
 * The blindness's own handler (78e4:0672, applied_only) does nothing at its removal, flag 1: the cure says both
 * and the target's armour class stays as it was. */
static void test_band_a2_cure(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = 0x25;
    CHECK(cok_character_add_effect(t, 0x21, 0, 0, false) != NULL);
    game.vm.seed = 11;
    uint32_t want = 11;
    cok_tp_random(&want, 1000); /* the say's wait */
    flash_draws(&want, 4);      /* the flash's frames */
    CHECK(queen_spell_handler(0x25) != NULL && queen_spell_handler(0x25)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && cok_character_find_effect(t, 0x21) == NULL);
    CHECK(LOGGED("is Cured") && LOGGED("can see"));
    /* A target without it: nothing said, no flash, no draw. */
    log_text[0] = '\0';
    game.vm.seed = 11;
    CHECK(queen_spell_handler(0x25)(&game) && game.vm.status == COK_ECL_OK && game.vm.seed == 11);
    CHECK(!LOGGED("is Cured") && !LOGGED("can see"));
    /* A blindness that asks for its handler at removal (flag 1): applied_only, so the removal runs nothing; the
     * cure says "is Cured" and "can see", the node is gone, and the target's AC (+0x18e) is unchanged. */
    CHECK(cok_character_add_effect(t, 0x21, 0, 0, true) != NULL);
    uint8_t ac = cok_field_u8(R->character, t->record, COK_FIELD_AC);
    log_text[0] = '\0';
    game.vm.seed = 11;
    want = 11;
    cok_tp_random(&want, 1000);
    flash_draws(&want, 4);
    CHECK(queen_spell_handler(0x25)(&game) && game.vm.status == COK_ECL_OK && game.vm.seed == want);
    CHECK(LOGGED("is Cured") && LOGGED("can see") && cok_character_find_effect(t, 0x21) == NULL);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_AC) == ac);
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* applied_only (rules.h): a flag-1 node of Bless (0x01, 78e4:0132) removed runs nothing, so the morale and the
 * attack roll stay; the same node held at event 0x0a adds 5 to the morale and 1 to the roll. */
static void test_applied_only(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_effect *e = cok_character_add_effect(t, 0x01, 0, 0, true);
    CHECK(e != NULL);
    game.effects.rolls.morale = 50;
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_remove(&game.effects, t, e, 0x01) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.morale == 50 && game.effects.rolls.attack_roll == 10 &&
          cok_character_find_effect(t, 0x01) == NULL);
    CHECK(cok_character_add_effect(t, 0x01, 0, 0, false) != NULL);
    game.effects.rolls.morale = 50;
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0a) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.morale == 55 && game.effects.rolls.attack_roll == 11);
    battle_clear();
}

/* The seeing check (dqk 78e4:054a, 0x19, events 1 and 0x10): the selected character a without 0x18 cannot attack
 * the holder t (untargetable 1, the roll 4 worse at each of the two events); with 0x18 neither. */
static void test_invisible_sees(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x19, 0, 0, false) != NULL);
    game.vm.character = a->record;
    game.effects.rolls.untargetable = 0;
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 1) && game.effects.rolls.untargetable == 1 &&
          game.effects.rolls.attack_roll == 6);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x10) && game.effects.rolls.attack_roll == 6);
    CHECK(cok_character_add_effect(a, 0x18, 0, 0, false) != NULL);
    game.effects.rolls.untargetable = 0;
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 1) && game.effects.rolls.untargetable == 0 &&
          game.effects.rolls.attack_roll == 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x10) && game.effects.rolls.attack_roll == 10);
    game.vm.character = NULL;
    battle_clear();
}

/* 78e4:010d (0x1b, 0x1f, 0x33, 0x34, 0x35, HELD; 0x6a, PW Stun's, 1af9 the same): at event 7 the holder's turn ends (its initiative, spell,
 * guarding and movement are 0), with either flag: the effect removed ends it too. */
static void test_held_ends_turn(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    game.effects.in_battle = true;
    static const uint8_t held[] = {0x1b, 0x1f, 0x33, 0x34, 0x35, 0x6a};
    for (size_t i = 0; i < sizeof held / sizeof *held; ++i)
        for (int removing = 0; removing < 2; ++removing) {
            cok_combat_record *cr = t->combat;
            cok_effect *e = cok_character_add_effect(t, held[i], 0, 0, removing != 0);
            CHECK(e != NULL);
            cr->initiative = 3;
            cr->spell = 2;
            cr->guarding = 7;
            cr->movement = 8;
            if (removing) CHECK(cok_effects_remove(&game.effects, t, e, held[i]));
            else CHECK(cok_effects_dispatch(&game.effects, t, 7));
            CHECK(game.vm.status == COK_ECL_OK && cr->initiative == 0 && cr->spell == 0 &&
                  cr->guarding == 0 && cr->movement == 0);
            if (!removing) CHECK(cok_effects_remove(&game.effects, t, e, held[i]));
        }
    game.effects.in_battle = false;
    battle_clear();
}

/* The cancel's word (dqk 78e4:00a1): a damage whose type the record is immune to (the 2a6d block: +0xc8 bit
 * 0x10 against 0x80) takes nothing, and the word is zeroed (amount16, not only its byte); a holder of 0x06
 * (78e4:0184, the cancel of type 4) hit by type 0x0c loses the damage and the pending effect; type 1 is not
 * cancelled. The racial cancel 0x5c (value 0x6f) zeroes the word at event 9. */
static void test_cancel_word(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.character = a->record;
    game.effects.in_battle = true;
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 0x10);
    game.effects.rolls.damage_type = 0x80;
    CHECK(queen_cast_damage(&game, t, 5, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 0);
    CHECK(cok_character_add_effect(t, 0x06, 0, 0, false) != NULL);
    game.effects.rolls.damage_type = 0x0c;
    game.effects.rolls.pending = 0x6f;
    CHECK(queen_cast_damage(&game, t, 5, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 10 && game.effects.rolls.pending == 0);
    game.effects.rolls.damage_type = 1;
    game.effects.rolls.pending = 0x6f;
    CHECK(queen_cast_damage(&game, t, 5, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 5 && game.effects.rolls.pending == 0x6f);
    /* The racial 0x5c (cancel 0x6f) at event 9: the pending 0x6f cancelled, its word zeroed. */
    cok_character *u = record('U', 0, 0);
    CHECK(cok_character_add_effect(u, 0x5c, 0, 0, false) != NULL);
    game.effects.rolls.amount16 = 5;
    game.effects.rolls.amount = 5;
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_dispatch(&game.effects, u, 9) && game.effects.rolls.amount16 == 0 &&
          game.effects.rolls.amount == 0 && game.effects.rolls.pending == 0);
    game.effects.rolls.damage_type = 0;
    game.effects.in_battle = false;
    game.vm.character = NULL;
    battle_clear();
}

/* A game with no hook for its own routines (effect.h's own, NULL) fails the run's call with the routine's
 * address (dqk 78e4:0184, 0x06), rather than calling NULL. */
static void test_own_hook_missing(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x06, 0, 0, false) != NULL);
    __typeof__(game.effects.own) hook = game.effects.own;
    game.effects.own = NULL;
    CHECK(!cok_effects_run(&game.effects, t, 0x06, NULL) && strstr(game.effects.error, "0184") != NULL &&
          strstr(game.effects.error, "with no hook") != NULL);
    game.effects.own = hook;
    game.effects.failed = false;
    game.effects.error[0] = '\0';
    battle_clear();
}

/* effects-4: the 7e76 four (queen_effect.c's charm, silence, confusion and terror). Each returns at once with no
 * combat record (the original's rec+0x40 NULL), before its flag test. */
/* The whole side word (+0x66): the routines write its high byte 0. */
static unsigned side_of(const cok_character *c)
{
    return cok_combat_field_word(R, c->record, COK_FIELD_HOSTILE);
}

static uint8_t npc_of(const cok_character *c)
{
    return cok_field_u8(R->character, c->record, COK_FIELD_NPC);
}

static void set_side(cok_character *c, unsigned side)
{
    cok_combat_set_field_word(R, c->record, COK_FIELD_HOSTILE, side);
}

static void set_npc(cok_character *c, uint8_t npc, uint8_t computer)
{
    cok_field_set8(R->character, c->record, COK_FIELD_NPC, npc);
    cok_field_set8(R->character, c->record, COK_FIELD_COMPUTER, computer);
}

/* 7e76:007a (0x0b, charm; ev 0x0f, not applied_only): the first run takes hold (value 0x05 on side 0: value 0x25,
 * side 0, computer 1, NPC 0xb3, target NULL, the sides counted, morale 100); a second run with bit 5 set is the
 * morale only; a value 0x85 on side 1 gains the side and 0x20 (0xe5) and the side is 1; removing puts the side
 * back from bit 6 and an NPC 0xb3 back to a player (computer 0), an NPC not 0xb3 is left alone; with no block
 * nothing runs, either way (h_charm would fail). */
static void test_effects_four_charm(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    set_side(t, 0x0100); /* the low byte read (0), the whole word written */
    set_npc(t, 0, 0);
    t->combat->target = a->record;
    cok_effect *e = cok_character_add_effect(t, 0x0b, 0, 0x05, true);
    CHECK(e != NULL);
    game.combat.sides[0] = game.combat.sides[1] = 9;
    game.effects.rolls.morale = 50;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(e->value == 0x25 && side_of(t) == 0 && npc_of(t) == 0xb3 && computer(t) == 1);
    CHECK(t->combat->target == NULL && game.combat.sides[0] == 2 && game.combat.sides[1] == 0);
    CHECK(game.effects.rolls.morale == 100);
    /* Bit 5 set: the morale only. */
    t->combat->target = a->record;
    game.effects.rolls.morale = 50;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(e->value == 0x25 && t->combat->target == a->record && game.effects.rolls.morale == 100);
    /* Value 0x85 on side 1, NPC 0x80 (bit 7 kept, not made 0xb3): 0xe5 and side 1. */
    e->value = 0x85;
    set_side(t, 1);
    set_npc(t, 0x80, 0);
    t->combat->target = a->record;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(e->value == 0xe5 && side_of(t) == 1 && npc_of(t) == 0x80 && computer(t) == 1);
    CHECK(t->combat->target == NULL);
    /* Removing it (value 0xe5: side 1 in bit 6): the side is 1, the NPC 0x80 and computer 1 stay. */
    game.effects.rolls.morale = 50;
    CHECK(cok_effects_remove(&game.effects, t, e, 0x0b) && game.vm.status == COK_ECL_OK);
    CHECK(side_of(t) == 1 && npc_of(t) == 0x80 && computer(t) == 1 && game.effects.rolls.morale == 50);
    CHECK(cok_character_find_effect(t, 0x0b) == NULL);
    /* Removing one with NPC 0xb3 (value 0x05: side 0): side 0, NPC 0 and computer 0. */
    e = cok_character_add_effect(t, 0x0b, 0, 0x05, true);
    set_side(t, 0x0101);
    set_npc(t, 0xb3, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x0b) && game.vm.status == COK_ECL_OK);
    CHECK(side_of(t) == 0 && npc_of(t) == 0 && computer(t) == 0);
    /* No block: nothing, first run or removal. */
    cok_combat_record *saved = t->combat;
    t->combat = NULL;
    e = cok_character_add_effect(t, 0x0b, 0, 0x05, true);
    set_side(t, 1);
    set_npc(t, 0xb3, 1);
    game.effects.rolls.morale = 50;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(e->value == 0x05 && side_of(t) == 1 && npc_of(t) == 0xb3 && computer(t) == 1);
    CHECK(game.effects.rolls.morale == 50);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x0b) && game.vm.status == COK_ECL_OK);
    CHECK(side_of(t) == 1 && npc_of(t) == 0xb3 && computer(t) == 1);
    t->combat = saved;
    battle_clear();
}

/* 7e76:012c (0x15, silence; ev 0x0f, applied_only; shared within 1): a block that may use items is said "is
 * Silenced" (row 10, waited); a pending spell is forgotten (cok_combat_forget, marked as Dark Queen's rules say:
 * 0x80); the spell, may_use and may_cast are 0 and no turn ends (initiative kept, unlike a "lost a spell"). A
 * holder within 1 silences a member who holds nothing. With no block, nothing. */
static void test_effects_four_silence(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_combat_record *cr = t->combat;
    cok_effect *e = cok_character_add_effect(t, 0x15, 0, 10, false);
    CHECK(e != NULL);
    cr->may_use = 1;
    cr->may_cast = 1;
    cr->spell = 0x0f;
    cr->initiative = 3;
    cok_field_set8_at(R->character, t->record, COK_FIELD_MEMORIZED, 0, 0x0f);
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is Silenced") && !LOGGED("lost a spell"));
    CHECK(cr->may_use == 0 && cr->may_cast == 0 && cr->spell == 0 && cr->initiative == 3);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_MEMORIZED, 0) == (0x0f | R->fight.forget_mark));
    /* No block: nothing said. */
    cok_combat_record *saved = cr;
    t->combat = NULL;
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK && !LOGGED("is Silenced"));
    t->combat = saved;
    CHECK(cok_effects_remove(&game.effects, t, e, 0x15) && game.vm.status == COK_ECL_OK);
    /* Shared: a holder at 5, 5 silences t at 6, 5 (within 1), who holds nothing. */
    CHECK(cok_character_add_effect(a, 0x15, 0, 10, false) != NULL);
    cr->may_use = 1;
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is Silenced") && cr->may_use == 0);
    game.vm.character = NULL;
    battle_clear();
}

/* A seed whose first d100 is in low..high, whose next draws are the effect's flash (cok_arena_flash: its four
 * frames, one draw each; the text is said with no wait), and whose d20 after them, the save's, is save. */
static uint32_t confusion_seed(unsigned low, unsigned high, unsigned save)
{
    for (uint32_t start = 1;; ++start) {
        uint32_t s = start;
        unsigned d = cok_dice(&s, 1, 100);
        if (d < low || d > high) continue;
        for (unsigned k = 0; k < 4; ++k) cok_tp_random(&s, 1000);
        if (cok_dice(&s, 1, 20) == save) return start;
    }
}

/* 7e76:033f (0x23, confusion; ev 0x15, applied_only): one d100 by the original's table. 1-10 runs away: the 0x23
 * removed, the block forced and computer controlled, its target NULL, and 0x6f added for ten minutes. 11-60 "is
 * confused" and the turn ends. 61-80 0x4d is added and run (berserk, band c3: the target is listed[2], the sides
 * flipped), then the save. 81-100 "is enraged". Then the save (type 4, bonus -2): made removes the 0x23, failed keeps
 * it; a d20 of 10 leaves the save roll at the save bonus + 10 - 2 (the bonus is -2). */
static void test_effects_four_confusion(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_combat_record *cr = t->combat;
    set_npc(t, 0, 0);
    cr->forced = 0;
    cr->target = a->record;
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    /* 1-10: runs away (the save failed: the 0x23 is gone by the run's own removal). */
    CHECK(cok_character_add_effect(t, 0x23, 0, 0, false) != NULL);
    game.vm.seed = confusion_seed(1, 10, 1);
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, t, 0x15) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x23) == NULL && cr->forced == 1 && computer(t) == 1 && npc_of(t) == 0xb3);
    CHECK(cr->target == NULL && LOGGED("runs away"));
    cok_effect *run = cok_character_find_effect(t, 0x6f);
    CHECK(run != NULL && run->duration == 10 && run->on_remove && run->value == 0);
    CHECK(cok_effects_remove(&game.effects, t, run, 0x6f) && game.vm.status == COK_ECL_OK);
    /* 11-60, saved: "is confused", the turn ends, and the 0x23 is removed. */
    cr->forced = 0;
    set_npc(t, 0, 0);
    cr->initiative = 3;
    CHECK(cok_character_add_effect(t, 0x23, 0, 0, false) != NULL);
    game.vm.seed = confusion_seed(11, 60, 20);
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, t, 0x15) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is confused") && cr->initiative == 0 && cok_character_find_effect(t, 0x23) == NULL);
    CHECK(cr->forced == 0 && npc_of(t) == 0 && computer(t) == 0);
    /* 11-60, failed save: the 0x23 kept. */
    CHECK(cok_character_add_effect(t, 0x23, 0, 0, false) != NULL);
    game.vm.seed = confusion_seed(11, 60, 1);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x15) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x23) != NULL);
    /* The save bonus: a d20 of 10 leaves the roll at the save bonus, 10 and -2. */
    game.vm.seed = confusion_seed(11, 60, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x15) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll ==
          (uint8_t)(cok_field_s8(R->character, t->record, COK_FIELD_SAVE_BONUS) + 10 + 0xfe));
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0x23), 0x23) &&
          game.vm.status == COK_ECL_OK);
    /* 61-80: 0x4d added and run (berserk: the target is a, the other listed; t's side becomes a's side ^ 1), then the
     * save, made here (20), removes the 0x23. */
    cr->forced = 0;
    set_npc(t, 0, 0);
    set_side(t, 0);
    cr->target = a->record;
    CHECK(cok_character_add_effect(t, 0x23, 0, 0, false) != NULL);
    game.vm.seed = confusion_seed(61, 80, 20);
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, t, 0x15) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("goes berserk") && cok_character_find_effect(t, 0x23) == NULL);
    CHECK(cok_character_find_effect(t, 0x4d) != NULL && computer(t) == 1 && npc_of(t) == 0xb3);
    CHECK(cr->target == a->record && cr->may_cast == 0 && side_of(t) == 1);
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0x4d), 0x4d) &&
          game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0 && computer(t) == 0 && side_of(t) == 0);
    /* 81-100: "is enraged" and the save: made removes it. */
    CHECK(cok_character_add_effect(t, 0x23, 0, 0, false) != NULL);
    game.vm.seed = confusion_seed(81, 100, 20);
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, t, 0x15) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is enraged") && cok_character_find_effect(t, 0x23) == NULL);
    game.vm.character = NULL;
    battle_clear();
}

/* 7e76:0b3c (0x6f, terror; no event, not applied_only): only removing does anything: an NPC 0xb3 goes back to a
 * player (computer 0) and the block's forced is 0; not removing, nothing; with no block, nothing (h_terror
 * fails there). */
static void test_effects_four_terror(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_combat_record *cr = t->combat;
    cok_effect *e = cok_character_add_effect(t, 0x6f, 0, 0, true);
    CHECK(e != NULL);
    set_npc(t, 0xb3, 1);
    cr->forced = 1;
    CHECK(cok_effects_run(&game.effects, t, 0x6f, e) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0xb3 && computer(t) == 1 && cr->forced == 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x6f) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0 && computer(t) == 0 && cr->forced == 0);
    /* No block: nothing, removal included. */
    cok_combat_record *saved = cr;
    t->combat = NULL;
    e = cok_character_add_effect(t, 0x6f, 0, 0, true);
    set_npc(t, 0xb3, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x6f) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0xb3 && computer(t) == 1);
    t->combat = saved;
    game.vm.character = NULL;
    battle_clear();
}

/* Bless (dqk 7fd8:0001, 00a2) and Curse (00c9): a target whose word +0x66 is not the side is cleared (the
 * whole word: a 0x0100 there is the other side). A Bless of spell 1 (not 0x3e) in a battle also clears one
 * of the side with an enemy within 1 (51c2:0980). The rest take the effect (1, 2) with "is Blessed" or
 * "is Cursed", and Bless sets the images flag. The caster is a (side 0), the enemy t (side 1) at 6, 5. */
static void test_bless_curse(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t, *near, *far, *wide;
    duel(&a, &t);
    near = record('N', 0, 0);
    place(near, 7, 5); /* beside t: an enemy within 1 */
    far = record('F', 0, 0);
    place(far, 1, 1);
    wide = record('W', 0, 0);
    place(wide, 1, 3);
    cok_combat_set_field_word(R, wide->record, COK_FIELD_HOSTILE, 0x0100); /* not side 0 */
    game.vm.character = a->record;
    uint8_t bless = 0x01, bless_power = 0x3e, curse = 0x02;
    CHECK(queen_spell_byte(&game, bless, 0x0e) == 1 && queen_spell_byte(&game, bless_power, 0x0e) == 1);
    CHECK(queen_spell_byte(&game, curse, 0x0e) == 2);
    /* Bless (0x01): near is cleared (beside the enemy), far kept, t and wide (the other side) cleared. */
    game.spell_targets[1] = near;
    game.spell_targets[2] = far;
    game.spell_targets[3] = t;
    game.spell_targets[4] = wide;
    game.spell_target_count = 4;
    game.effects.rolls.spell = bless;
    game.effects.rolls.images = 0;
    CHECK(queen_spell_handler(bless)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_targets[1] == NULL && game.spell_targets[2] == far && game.spell_targets[3] == NULL &&
          game.spell_targets[4] == NULL);
    CHECK(game.effects.rolls.images == 1);
    CHECK(cok_character_find_effect(far, 1) != NULL && cok_character_find_effect(near, 1) == NULL &&
          cok_character_find_effect(t, 1) == NULL && cok_character_find_effect(wide, 1) == NULL);
    CHECK(LOGGED("is Blessed"));
    /* Bless's power (0x3e): no melee test, so near is kept and takes the effect. */
    game.spell_targets[1] = near;
    game.spell_targets[2] = far;
    game.spell_targets[3] = t;
    game.spell_targets[4] = wide;
    game.spell_target_count = 4;
    game.effects.rolls.spell = bless_power;
    CHECK(queen_spell_handler(bless_power)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_targets[1] == near && game.spell_targets[2] == far && game.spell_targets[3] == NULL);
    CHECK(cok_character_find_effect(near, 1) != NULL);
    /* Outside a battle (mode 4) the melee test does not run: one beside the enemy (not yet blessed) is kept
     * for Bless too and takes the effect. */
    cok_character *beside = record('B', 0, 0);
    place(beside, 6, 6); /* beside t */
    game.vm.mode = 4;
    game.spell_targets[1] = beside;
    game.spell_targets[2] = NULL;
    game.spell_targets[3] = NULL;
    game.spell_targets[4] = NULL;
    game.spell_target_count = 1;
    game.effects.rolls.spell = bless;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_spell_handler(bless)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_targets[1] == beside && cok_character_find_effect(beside, 1) != NULL);
    game.vm.mode = 5;
    /* The caster's side is its whole word too: a caster of word 0x0100 blesses that side only (wide, not far)
     * and curses the side 0 (51c2:08fd: the word is not 0), so far is kept and t cleared. */
    duel(&a, &t);
    cok_combat_set_field_word(R, a->record, COK_FIELD_HOSTILE, 0x0100);
    game.vm.character = a->record;
    far = record('F', 0, 0);
    place(far, 1, 1);
    wide = record('W', 0, 0);
    place(wide, 1, 3);
    cok_combat_set_field_word(R, wide->record, COK_FIELD_HOSTILE, 0x0100);
    game.spell_targets[1] = far;
    game.spell_targets[2] = wide;
    game.spell_target_count = 2;
    game.effects.rolls.spell = bless;
    CHECK(queen_spell_handler(bless)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_targets[1] == NULL && game.spell_targets[2] == wide);
    CHECK(cok_character_find_effect(wide, 1) != NULL && cok_character_find_effect(far, 1) == NULL);
    game.spell_targets[1] = far;
    game.spell_targets[2] = t;
    game.spell_target_count = 2;
    game.effects.rolls.spell = curse;
    CHECK(queen_spell_handler(curse)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_targets[1] == far && game.spell_targets[2] == NULL);
    CHECK(cok_character_find_effect(far, 2) != NULL && cok_character_find_effect(t, 2) == NULL);
    /* Curse (0x02) of a side-0 caster: the other side (1) is kept; far and near are cleared. */
    duel(&a, &t);
    game.vm.character = a->record;
    far = record('F', 0, 0);
    place(far, 1, 1);
    game.spell_targets[1] = far;
    game.spell_targets[2] = t;
    game.spell_target_count = 2;
    game.effects.rolls.spell = curse;
    CHECK(queen_spell_handler(curse)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_targets[1] == NULL && game.spell_targets[2] == t);
    CHECK(cok_character_find_effect(t, 2) != NULL && cok_character_find_effect(far, 2) == NULL);
    CHECK(LOGGED("is Cursed"));
    /* A hostile caster (word 1) curses the side 0. */
    duel(&a, &t);
    cok_field_set8(R->character, a->record, COK_FIELD_HOSTILE, 1);
    game.vm.character = a->record;
    far = record('F', 0, 0);
    place(far, 1, 1);
    game.spell_targets[1] = far;
    game.spell_targets[2] = t;
    game.spell_target_count = 2;
    game.effects.rolls.spell = curse;
    CHECK(queen_spell_handler(curse)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_targets[1] == far && game.spell_targets[2] == NULL);
    CHECK(cok_character_find_effect(far, 2) != NULL);
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* Prayer (dqk 7fd8:13b7): the caster's level (capped at 0x1f; class 0 here) plus 0x80 where bit 0 of the caster's
 * byte +0x66 is set, the effect (0x31) with "is praying". Bit 1 and bit 7 of that byte do nothing. */
static void test_prayer(void)
{
    game.vm.mode = 5; /* the battle */
    const uint8_t prayer = 0x2a;
    CHECK(queen_spell_byte(&game, prayer, 0x0e) == 0x31 && queen_spell_word(&game, prayer, 0x0a) == 0);
    static const struct { uint8_t hostile, level, value; } cases[] = {
        {0, 5, 5}, {1, 5, 0x85}, {2, 5, 5}, {0x80, 5, 5}, {0x81, 5, 0x85},
        {0, 40, 0x1f}, {1, 40, 0x9f}, /* the level capped at 0x1f (uncapped: 0x28, 0xa8) */
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_character *a, *t;
        duel(&a, &t);
        set_class(a, 0, cases[k].level);
        cok_field_set8(R->character, a->record, COK_FIELD_HOSTILE, cases[k].hostile);
        game.vm.character = a->record;
        game.spell_targets[1] = t;
        game.spell_target_count = 1;
        game.effects.rolls.spell = prayer;
        CHECK(queen_spell_handler(prayer)(&game) && game.vm.status == COK_ECL_OK);
        cok_effect *e = cok_character_find_effect(t, 0x31);
        CHECK(e != NULL && e->value == cases[k].value);
        CHECK(LOGGED("is praying"));
    }
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* Mirror Image (dqk 7fd8:0957): a d4 first, then the value d << 5 | the caster level (kind 2: BALTHIR's mage
 * level 2 from class 4 10: max(class 5 0, 10 - 8)), the effect 0x1c with "is duplicated". The level is capped
 * at 0x1f (class 5 40). A moon past the three (order 4) stops after the draw. */
static void test_mirror_image(void)
{
    game.vm.mode = 5; /* the battle */
    const uint8_t mirror = 0x20;
    CHECK(queen_spell_word(&game, mirror, 0x00) == 2 && queen_spell_byte(&game, mirror, 0x0e) == 0x1c);
    cok_character *a, *t;
    /* The level 2: d4 = the first draw, then 2. */
    duel(&a, &t);
    set_class(a, 4, 10);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = mirror;
    game.vm.seed = 77;
    uint32_t want = 77;
    uint8_t d = cok_dice(&want, 1, 4);
    CHECK(queen_spell_handler(mirror)(&game) && game.vm.status == COK_ECL_OK);
    cok_effect *e = cok_character_find_effect(t, 0x1c);
    CHECK(e != NULL && e->value == (uint8_t)((d << 5) | 2) && LOGGED("is duplicated"));
    /* The cap: class 5 40 (order 0) is level 0x1f. */
    duel(&a, &t);
    set_class(a, 4, 10);
    set_class(a, 5, 40);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.vm.seed = 77;
    CHECK(queen_spell_handler(mirror)(&game) && game.vm.status == COK_ECL_OK);
    e = cok_character_find_effect(t, 0x1c);
    CHECK(e != NULL && e->value == (uint8_t)((d << 5) | 0x1f));
    /* A magic order past the moons stops in the level, after the draw: one draw is made. */
    duel(&a, &t);
    set_class(a, 4, 10);
    set_class(a, 5, 2);
    cok_field_set8(R->character, a->record, COK_FIELD_MAGIC_ORDER, 4);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.vm.seed = 77;
    CHECK(!queen_spell_handler(mirror)(&game) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(game.vm.seed == after_draws(77, 1, 4));
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* Dispel Evil (dqk 7fd8:210b): effect 4 on the caster for the spell's duration with value 0 (148f:252c,
 * no text), then the spell's effect (0x20) on the target with the level as its value and "is affected". */
static void test_dispel_evil(void)
{
    game.vm.mode = 5; /* the battle */
    const uint8_t dispel = 0x49;
    CHECK(queen_spell_byte(&game, dispel, 0x0e) == 0x20 && queen_spell_word(&game, dispel, 0x0a) == 0);
    cok_character *a, *t;
    duel(&a, &t);
    set_class(a, 0, 6);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = dispel;
    uint8_t lv = 0;
    uint16_t minutes = 0;
    CHECK(queen_caster_level(&game, a->record, dispel, true, &lv) &&
          queen_spell_duration(&game, dispel, &minutes));
    CHECK(queen_spell_handler(dispel)(&game) && game.vm.status == COK_ECL_OK);
    cok_effect *self = cok_character_find_effect(a, 4), *target = cok_character_find_effect(t, 0x20);
    CHECK(self != NULL && self->duration == minutes && self->value == 0 && !self->on_remove);
    CHECK(target != NULL && target->duration == minutes && target->value == lv);
    CHECK(self->made < target->made); /* the caster's first */
    CHECK(LOGGED("is affected"));
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* Fire Touch (dqk 7fd8:36d6): underwater (var 0x3c) the bar's refusal only (its speed's wait, one draw), no
 * effect; else the effect (0x79) with "is covered in flame". */
static void test_fire_touch(void)
{
    game.vm.mode = 5; /* the battle */
    const uint8_t fire = 0x76;
    CHECK(queen_spell_byte(&game, fire, 0x0e) == 0x79 && queen_spell_byte(&game, fire, 0x03) != 0xff);
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    game.effects.rolls.spell = fire;
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1);
    game.vm.seed = 5;
    uint32_t want = 5;
    cok_tp_random(&want, 1000); /* the bar's speed wait (177e:153c: one draw at speed 0) */
    CHECK(queen_spell_handler(fire)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && cok_character_find_effect(t, 0x79) == NULL && !LOGGED("is covered"));
    CHECK(LOGGED("That has no effect underwater!"));
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 0);
    CHECK(queen_spell_handler(fire)(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x79) != NULL && LOGGED("is covered in flame"));
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* A seed whose draws are dice (count, sides), then rounds of a d20 with four flash frames after each (a target's save and
 * its damage's flash, queen_cast_damage): every d20 is 2 to 19, so a save is the saving throw's alone (a natural 1 fails,
 * a 20 saves). */
static uint32_t mid_seed(unsigned count, uint8_t sides, unsigned rounds)
{
    for (uint32_t start = 1;; ++start) {
        uint32_t w = start;
        cok_dice(&w, (uint8_t)count, sides);
        bool ok = true;
        for (unsigned i = 0; i < rounds && ok; ++i) {
            uint8_t r = cok_dice(&w, 1, 20);
            ok = r >= 2 && r <= 19;
            flash_draws(&w, 4);
        }
        if (ok) return start;
    }
}

/* A target the spells of band b2 hit with no saving throw (30: above any roll) or with one (0: any roll but a 1 saves),
 * on the saving throw of type 4 (the spell records' type), at full hit points. */
static void b2_target(cok_character *t, uint8_t throw_value)
{
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, throw_value);
    set_hit_points(t, 0xf0, 0xf0);
}

/* Band b2's Fireball family (dqk 7fd8:1519) on the non-caster's level 6 (class 0 and 5 at 0): nd6 of fire (type 9) at the
 * level, the save (kind 2: half on a save), the flash. Delayed Blast Fireball adds the level to the dice (before the
 * half); the Necklace rolls a d3 first and counts (2d + 1)d6 with no bonus. Underwater the bar says it has no effect
 * (its wait one draw) and nothing else. Lightning's underwater area (queen_fireball with 0x33) lists the two combatants at
 * radius 2, and each takes the one amount, nearest first. */
static void test_band_b2_fireball(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    uint8_t lv = 0;
    game.vm.character = a->record; /* the caster the level is read from (DS:ad67) */
    CHECK(queen_spell_level(&game, 0x2f, false, &lv) && lv == 6);
    /* The records: the save kind 2 (half) and type 4 for the three spells. */
    CHECK(queen_spell_word(&game, 0x2f, 0x0a) == 2 && queen_spell_word(&game, 0x73, 0x0a) == 2 &&
          queen_spell_word(&game, 0x85, 0x0a) == 2 && queen_spell_word(&game, 0x2f, 0x0c) == 4);
    for (unsigned k = 0; k < 2; ++k) {
        /* Fireball (0x2f): one target, a d20 for the save, then the damage's flash. */
        uint8_t throw_value = k == 0 ? 30 : 0;
        b2_target(t, throw_value);
        set_target(a, t, 0x2f);
        uint32_t seed = mid_seed(6, 6, 1);
        game.vm.seed = seed;
        uint32_t want = seed;
        uint8_t sum = cok_dice(&want, 6, 6);
        cok_dice(&want, 1, 20);
        flash_draws(&want, 4);
        uint8_t amount = k == 0 ? sum : (uint8_t)(sum / 2);
        log_text[0] = '\0';
        game.effects.rolls.images = 0;
        CHECK(run_handler(0x2f) && game.vm.seed == want && game.effects.rolls.dice == 6);
        CHECK(hit_points(t) == (uint8_t)(0xf0 - amount) && LOGGED("from Fire") && game.effects.rolls.images == 1);
        /* Delayed Blast Fireball (0x73): the level added to the dice, before the half. */
        b2_target(t, throw_value);
        set_target(a, t, 0x73);
        seed = mid_seed(6, 6, 1);
        game.vm.seed = seed;
        want = seed;
        uint8_t total = (uint8_t)(cok_dice(&want, 6, 6) + lv);
        cok_dice(&want, 1, 20);
        flash_draws(&want, 4);
        amount = k == 0 ? total : (uint8_t)(total / 2);
        log_text[0] = '\0';
        CHECK(run_handler(0x73) && game.vm.seed == want && game.effects.rolls.dice == 6);
        CHECK(hit_points(t) == (uint8_t)(0xf0 - amount) && LOGGED("from Fire"));
    }
    /* The Necklace (0x85): a d3 first, then (2d + 1) d6, the count stored, no bonus; not underwater the same. */
    b2_target(t, 30);
    set_target(a, t, 0x85);
    uint32_t seed = 1;
    for (;; ++seed) {
        uint32_t w = seed;
        uint8_t n = (uint8_t)(cok_dice(&w, 1, 3) * 2 + 1);
        cok_dice(&w, n, 6);
        uint8_t r = cok_dice(&w, 1, 20);
        if (r >= 2 && r <= 19) break;
    }
    game.vm.seed = seed;
    uint32_t want = seed;
    uint8_t n = (uint8_t)(cok_dice(&want, 1, 3) * 2 + 1);
    uint8_t sum = cok_dice(&want, n, 6);
    cok_dice(&want, 1, 20);
    flash_draws(&want, 4);
    log_text[0] = '\0';
    CHECK(run_handler(0x85) && game.vm.seed == want && game.effects.rolls.dice == n);
    CHECK(hit_points(t) == (uint8_t)(0xf0 - sum) && LOGGED("from Fire"));
    /* A mage of level 60 (class 5): the level is uncapped (not 31), and the Delayed Blast's 60d6 + 60 is a byte (the
     * seed's sum is past 255, so it wraps: 148f:199e's byte and 1625's byte add). */
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 5, 60);
    CHECK(queen_spell_level(&game, 0x73, false, &lv) && lv == 60);
    CHECK(queen_spell_level(&game, 0x73, true, &lv) && lv == 0x1f);
    b2_target(t, 30);
    set_target(a, t, 0x73);
    for (seed = 1;; ++seed) {
        uint32_t w = seed;
        unsigned whole = 60;
        for (unsigned i = 0; i < 60; ++i) whole += cok_tp_random(&w, 6) + 1u;
        uint8_t r = cok_dice(&w, 1, 20);
        if (whole > 0xff && (uint8_t)whole < 0xf0 && r >= 2 && r <= 19) break;
    }
    game.vm.seed = seed;
    want = seed;
    sum = (uint8_t)(cok_dice(&want, 60, 6) + 60);
    cok_dice(&want, 1, 20);
    flash_draws(&want, 4);
    log_text[0] = '\0';
    CHECK(run_handler(0x73) && game.vm.seed == want && game.effects.rolls.dice == 60);
    CHECK(hit_points(t) == (uint8_t)(0xf0 - sum) && LOGGED("from Fire"));
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 5, 0);
    /* Underwater (var 0x3c), the Fireball is refused: the bar (one draw at speed 0), no damage. */
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1);
    b2_target(t, 30);
    set_target(a, t, 0x2f);
    game.vm.seed = 17;
    want = 17;
    cok_tp_random(&want, 1000);
    log_text[0] = '\0';
    CHECK(run_handler(0x2f) && game.vm.seed == want);
    CHECK(LOGGED("That has no effect underwater!") && hit_points(t) == 0xf0 && !LOGGED("takes"));
    /* Lightning underwater (0x33) through queen_fireball: the area at radius 2 round (6, 5) lists the target (nearest)
     * and the caster, and each takes the one amount of nd6 (level 6): two saves (a natural 1 fails, a 20 saves, so the
     * seed is mid) and two flashes, nothing for the centre. */
    b2_target(t, 30);
    b2_target(a, 30);
    set_hit_points(a, 0xf0, 0xf0);
    game.spell_x = 6;
    game.spell_y = 5;
    set_target(a, t, 0x33);
    seed = mid_seed(6, 6, 2);
    game.vm.seed = seed;
    want = seed;
    sum = cok_dice(&want, 6, 6);
    for (unsigned i = 0; i < 2; ++i) {
        cok_dice(&want, 1, 20);
        flash_draws(&want, 4);
    }
    log_text[0] = '\0';
    CHECK(queen_fireball(&game) && game.vm.status == COK_ECL_OK && game.vm.seed == want);
    CHECK(game.spell_target_count == 2 && game.effects.rolls.images == 1);
    CHECK(hit_points(t) == (uint8_t)(0xf0 - sum) && hit_points(a) == (uint8_t)(0xf0 - sum) && LOGGED("from Fire"));
    /* The radius is 2: round (8, 5) the target (6, 5) is listed, the caster (5, 5) is not, and he takes nothing. */
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1);
    b2_target(t, 30);
    b2_target(a, 30);
    game.spell_x = 8;
    game.spell_y = 5;
    set_target(a, a, 0x33);
    seed = mid_seed(6, 6, 1);
    game.vm.seed = seed;
    want = seed;
    sum = cok_dice(&want, 6, 6);
    cok_dice(&want, 1, 20);
    flash_draws(&want, 4);
    log_text[0] = '\0';
    CHECK(queen_fireball(&game) && game.vm.status == COK_ECL_OK && game.vm.seed == want);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == t);
    CHECK(hit_points(t) == (uint8_t)(0xf0 - sum) && hit_points(a) == 0xf0);
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 0);
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* Band b2's Flame Strike (dqk 7fd8:2157): 6d8 of fire (type 9), halved by a save; underwater the bar only. */
static void test_band_b2_flame(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    CHECK(queen_spell_word(&game, 0x4a, 0x0a) == 2);
    for (unsigned k = 0; k < 2; ++k) {
        b2_target(t, k == 0 ? 30 : 0);
        set_target(a, t, 0x4a);
        uint32_t seed = mid_seed(6, 8, 1);
        game.vm.seed = seed;
        uint32_t want = seed;
        uint8_t sum = cok_dice(&want, 6, 8);
        cok_dice(&want, 1, 20);
        flash_draws(&want, 4);
        uint8_t amount = k == 0 ? sum : (uint8_t)(sum / 2);
        log_text[0] = '\0';
        game.effects.rolls.images = 0;
        CHECK(run_handler(0x4a) && game.vm.seed == want && game.effects.rolls.dice == 6);
        CHECK(hit_points(t) == (uint8_t)(0xf0 - amount) && LOGGED("from Fire") && game.effects.rolls.images == 1);
    }
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1);
    b2_target(t, 30);
    set_target(a, t, 0x4a);
    game.vm.seed = 17;
    uint32_t want = 17;
    cok_tp_random(&want, 1000);
    log_text[0] = '\0';
    CHECK(run_handler(0x4a) && game.vm.seed == want);
    CHECK(LOGGED("That has no effect underwater!") && hit_points(t) == 0xf0 && !LOGGED("takes"));
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 0);
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* Band b2's Ice Storm (dqk 7fd8:28fb): 3d10 of magic (type 8), one roll for every target (the second target takes the
 * same), no save roll (save kind 0), and the image flag; underwater 1d10. */
static void test_band_b2_ice(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    CHECK(queen_spell_word(&game, 0x57, 0x0a) == 0);
    for (unsigned k = 0; k < 2; ++k) {
        b2_target(t, 30);
        b2_target(a, 30);
        set_target(a, t, 0x57);
        game.spell_targets[2] = a;
        game.spell_target_count = 2;
        uint32_t seed = 9 + k;
        game.vm.seed = seed;
        uint32_t want = seed;
        uint8_t amount = cok_dice(&want, k == 0 ? 3 : 1, 10);
        flash_draws(&want, 4);
        flash_draws(&want, 4);
        log_text[0] = '\0';
        game.effects.rolls.images = 0;
        CHECK(run_handler(0x57) && game.vm.seed == want && game.effects.rolls.dice == (k == 0 ? 3 : 1));
        CHECK(hit_points(t) == (uint8_t)(0xf0 - amount) && hit_points(a) == (uint8_t)(0xf0 - amount));
        CHECK(LOGGED("from Magic") && game.effects.rolls.images == 1 && game.effects.rolls.damage_type == 0);
        if (k == 0) cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1); /* the underwater round below */
    }
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 0);
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* Band b3 (part 31d): the bolt (dqk 7fd8:1772, queen_bolt) and its hit (7fd8:1a54), Lightning Bolt (7fd8:1ac3) and Javelin
 * of Lightning (7fd8:1d20). The bolt walks 2 * len half-cells from the spell's cell away from the caster (vm.character): a
 * straight step is 2, a diagonal one 3. A segment ends at another combatant, a cell costing more than 1, or the line's end,
 * and hits its last cell's combatant once (the save of type 4, halved where saved). The walks below are the listing's
 * (7fd8:1772's charges and ends), worked out by hand. The missiles draw random numbers too (their waits), so a test
 * does not model the seed: it searches for a start seed whose saves roll what the expected outcome needs (a throw of 30
 * saves only a roll of 20, a throw of 0 only a roll of 1 fails), and checks the hit points of every combatant. */

/* The selected member, C, at x, y in a battle of its own: the bolt's missile icons (slot 0x14) loaded, its save of type 4 at
 * 30, full hit points (record()'s are 10), and the damage's type electricity (0x0c, as the Lightning and the Javelin set it). */
static cok_character *bolt_caster(int8_t x, int8_t y)
{
    battle_clear();
    cok_character *c = record('C', 0, 0);
    place(c, x, y);
    cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8_at(R->character, c->record, COK_FIELD_SAVING_THROW, 4, 30);
    cok_field_set8(R->character, c->record, COK_FIELD_HIT_POINTS, 0xf0);
    cok_field_set8(R->character, c->record, COK_FIELD_MAX_HIT_POINTS, 0xf0);
    game.effects.rolls.damage_type = 0x0c; /* the Lightning's electricity: the text of the bolt's hits */
    game.vm.character = c->record;
    game.vm.mode = 5;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x14));
    return c;
}

/* A foe at x, y: full hit points, saving throws 30 of the other types and throw_value of type 4. */
static cok_character *bolt_foe(int8_t x, int8_t y, uint8_t throw_value)
{
    cok_character *t = record('M', 1, 0);
    place(t, x, y);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    for (unsigned k = 0; k < 4; ++k) cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, k, 30);
    b2_target(t, throw_value);
    return t;
}

/* The start seeds tried by a test (the first whose outcome is the test's). */
enum { BOLT_SEEDS = 4096 };

/* The hits of amount logged since log_text was cleared ("takes N points of damage", once a hit). */
static unsigned bolt_logged(unsigned amount)
{
    char text[40];
    snprintf(text, sizeof text, "takes %u points of damage", amount);
    unsigned n = 0;
    for (const char *p = strstr(log_text, text); p != NULL; p = strstr(p + 1, text)) ++n;
    return n;
}

/* queen_bolt(len, 20, flag) from a cleared log, true where it ran with hits hits of 20 and no saved one (10): a search's
 * seed then has every throw failed, so the hit points count the hits (an extra hit cannot pass as two saved halves). */
static bool bolt_run(uint8_t len, bool flag, unsigned hits)
{
    log_text[0] = '\0';
    return queen_bolt(&game, len, 20, flag) && bolt_logged(20) == hits && bolt_logged(10) == 0;
}

/* Four hits on a straight line east: the spell's cell 7, 10 and the foes at 9, 11, 13 (the charges 4, 4, 2, 2 walk the 14
 * half-cells to 13 and past). Each foe once, all 20 (throw 30); the caster at 5, 10 behind the spell is not in line. */
static void test_band_b3_straight(void)
{
    cok_character *c = NULL, *f[4] = {NULL, NULL, NULL, NULL};
    uint32_t start;
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        f[0] = bolt_foe(7, 10, 30);
        f[1] = bolt_foe(9, 10, 30);
        f[2] = bolt_foe(11, 10, 30);
        f[3] = bolt_foe(13, 10, 30);
        game.spell_x = 7;
        game.spell_y = 10;
        game.vm.seed = start;
        log_text[0] = '\0';
        if (bolt_run(7, false, 4) && hit_points(f[0]) == 0xf0 - 20 && hit_points(f[1]) == 0xf0 - 20 &&
            hit_points(f[2]) == 0xf0 - 20 && hit_points(f[3]) == 0xf0 - 20 && hit_points(c) == 0xf0)
            break;
    }
    CHECK(start < BOLT_SEEDS && game.vm.status == COK_ECL_OK && LOGGED("from Electricity"));
    battle_clear();
}

/* The lengths: a straight step is 2 half-cells, a diagonal one 3. len 3 (6 half-cells) from the spell 6, 9 with the caster at
 * 5, 10 walks the diagonal 7, 8 then 8, 7 (charges 3, 3): those two are hit and 9, 6 is not. Straight from 6, 10 it walks
 * 7, 8, 9 (charges 2, 2, 2): all three are hit and 10, 10 is not. len 1 (2 half-cells) walks one cell: 7, 10 is hit, 8, 10
 * is not. */
static void test_band_b3_lengths(void)
{
    cok_character *c = NULL, *d1 = NULL, *d2 = NULL, *d3 = NULL;
    uint32_t start;
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        d1 = bolt_foe(7, 8, 30);
        d2 = bolt_foe(8, 7, 30);
        d3 = bolt_foe(9, 6, 30);
        game.spell_x = 6;
        game.spell_y = 9;
        game.vm.seed = start;
        if (bolt_run(3, false, 2) && hit_points(d1) == 0xf0 - 20 && hit_points(d2) == 0xf0 - 20 &&
            hit_points(d3) == 0xf0 && hit_points(c) == 0xf0)
            break;
    }
    CHECK(start < BOLT_SEEDS);
    battle_clear();

    cok_character *s[4] = {NULL, NULL, NULL, NULL};
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        s[0] = bolt_foe(7, 10, 30);
        s[1] = bolt_foe(8, 10, 30);
        s[2] = bolt_foe(9, 10, 30);
        s[3] = bolt_foe(10, 10, 30);
        game.spell_x = 6;
        game.spell_y = 10;
        game.vm.seed = start;
        if (bolt_run(3, false, 3) && hit_points(s[0]) == 0xf0 - 20 && hit_points(s[1]) == 0xf0 - 20 &&
            hit_points(s[2]) == 0xf0 - 20 && hit_points(s[3]) == 0xf0 && hit_points(c) == 0xf0)
            break;
    }
    CHECK(start < BOLT_SEEDS);
    battle_clear();

    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        cok_character *one = bolt_foe(7, 10, 30), *two = bolt_foe(8, 10, 30);
        game.spell_x = 6;
        game.spell_y = 10;
        game.vm.seed = start;
        if (bolt_run(1, false, 1) && hit_points(one) == 0xf0 - 20 && hit_points(two) == 0xf0 &&
            hit_points(c) == 0xf0)
            break;
    }
    CHECK(start < BOLT_SEEDS);
    battle_clear();
}

/* One hit at the spell's cell with throw 0 (saved by any roll but a 1): half the damage, the save of type 4 (the other
 * types' throws are 30, so a save by any type but 4 takes all of it). */
static void test_band_b3_save(void)
{
    cok_character *c = NULL, *g = NULL;
    uint32_t start;
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        g = bolt_foe(7, 10, 0);
        game.spell_x = 7;
        game.spell_y = 10;
        game.vm.seed = start;
        log_text[0] = '\0';
        if (queen_bolt(&game, 1, 20, false) && hit_points(g) == 0xf0 - 10) break;
    }
    CHECK(start < BOLT_SEEDS && LOGGED("takes 10 points of damage from Electricity") && hit_points(c) == 0xf0);
    battle_clear();
}

/* A wall (terrain 1, cost 255) at 9, 10 between the spell (7, 10) and the caster (5, 10); the foe G at 2, 10 is beyond the
 * caster. The walk from 7 (charge 4) bounces at the wall, back toward the caster along the line (8 half-cells long: no
 * doubling without flag). The new line from 9 hits the spell's foe again (charge 0, so 2; the rest 8), then the caster at 5
 * (charge 4), and the walk ends at 3, short of G. With flag the walk back is doubled once (line 8, charge 8): the second hit
 * on the spell's foe comes with its first charge wrapped (4 - 8), which ends the bolt, so the caster is not hit. Any cell
 * costing more than 1 ends a segment and bounces (1772's DS:6197 > 1): the same with terrain 44 (cost 2) for the wall. */
static void test_band_b3_bounce(void)
{
    cok_character *c = NULL, *f = NULL, *g = NULL;
    uint32_t start;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 1);
    CHECK(cok_ecl_load_var(&game.vm, 0x22) == 1);
    static const uint8_t walls[] = {1, 44};
    for (size_t w = 0; w < sizeof walls; ++w) {
        CHECK(cok_combat_terrain(R, walls[w]).cost > 1);
        for (start = 1; start < BOLT_SEEDS; ++start) {
            c = bolt_caster(5, 10);
            f = bolt_foe(7, 10, 30);
            g = bolt_foe(2, 10, 30);
            game.combat.cells[10][9] = walls[w];
            game.spell_x = 7;
            game.spell_y = 10;
            game.vm.seed = start;
            if (bolt_run(7, false, 3) && hit_points(f) == 0xf0 - 40 && hit_points(c) == 0xf0 - 20 && hit_points(g) == 0xf0)
                break;
        }
        CHECK(start < BOLT_SEEDS);
        battle_clear();
        for (start = 1; start < BOLT_SEEDS; ++start) {
            c = bolt_caster(5, 10);
            f = bolt_foe(7, 10, 30);
            g = bolt_foe(2, 10, 30);
            game.combat.cells[10][9] = walls[w];
            game.spell_x = 7;
            game.spell_y = 10;
            game.vm.seed = start;
            if (bolt_run(7, true, 2) && hit_points(f) == 0xf0 - 40 && hit_points(c) == 0xf0 && hit_points(g) == 0xf0) break;
        }
        CHECK(start < BOLT_SEEDS);
        battle_clear();
    }
}

/* flag is spent at the first bounce, doubled or not: len 13 (26 half-cells), the caster at 5, 10, the spell's foe F at 6, 10,
 * walls at 10, 10 and 3, 10. The walk 6 -> 10 (charge 8, the rest 18) bounces with the line back 10 long (no doubling) and
 * clears flag; the new line hits F at 6 (charge 2), the caster at 5 (2) and bounces at 3 (charge 4, the rest 10; the line back
 * 4 long, but flag is clear); the next line hits the caster at 5 again and its first charge wraps (4 - 14): the end. F and
 * the caster each twice. (flag kept to the second bounce would double its line to 28: charge 18, the rest 0, the caster
 * hit once.) */
static void test_band_b3_second_bounce(void)
{
    cok_character *c = NULL, *f = NULL;
    uint32_t start;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 1);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        f = bolt_foe(6, 10, 30);
        game.combat.cells[10][10] = 1;
        game.combat.cells[10][3] = 1;
        game.spell_x = 6;
        game.spell_y = 10;
        game.vm.seed = start;
        if (bolt_run(13, true, 4) && hit_points(f) == 0xf0 - 40 && hit_points(c) == 0xf0 - 40) break;
    }
    CHECK(start < BOLT_SEEDS);
    battle_clear();
}

/* A bounce off the caster's own cell (terrain 44, cost 2, under the caster at 5, 10; var 0x22 1): the spell's foe F at 7,
 * 10, a wall at 9, 10. The walk bounces at 9 (charge 4, the rest 10), the new line hits F (2) and the caster (charge 4, the
 * rest 4), whose cell bounces it again: the next line is from the caster's cell to itself, zero long. Its segment walks
 * nothing and keeps the occupant last read (the caster's, 1772's bp-0x3e), so no hit, and its charge wraps (0 - 8): the end.
 * F twice, the caster once. */
static void test_band_b3_caster_bounce(void)
{
    cok_character *c = NULL, *f = NULL;
    uint32_t start;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 1);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        f = bolt_foe(7, 10, 30);
        game.combat.cells[10][5] = 44;
        game.combat.cells[10][9] = 1;
        game.spell_x = 7;
        game.spell_y = 10;
        game.vm.seed = start;
        if (bolt_run(7, false, 3) && hit_points(f) == 0xf0 - 40 && hit_points(c) == 0xf0 - 20) break;
    }
    CHECK(start < BOLT_SEEDS && game.vm.status == COK_ECL_OK);
    battle_clear();
}

/* The wrapped first charge is the bolt's own: a foe M at 8, 10 between the spell and the wall at 9, 10 (the spell's foe F at
 * 7, 10). The first segment hits M (charge 2), the wall bounces the bolt (charge 4 - 2 = 2, the line 4 long), and the new
 * line's first segment hits M again: its charge is 2 - 4, which wraps, so the bolt ends there. The caster at 5, 10 is not
 * hit. (A charge reset after the bounce would charge the new line's first segment 2 - 0, so the bolt would go on: hit F at 7
 * and the caster at 5.) */
static void test_band_b3_wrap(void)
{
    cok_character *c = NULL, *f = NULL, *m = NULL;
    uint32_t start;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 1);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        f = bolt_foe(7, 10, 30);
        m = bolt_foe(8, 10, 30);
        game.combat.cells[10][9] = 1;
        game.spell_x = 7;
        game.spell_y = 10;
        game.vm.seed = start;
        if (bolt_run(7, false, 3) && hit_points(f) == 0xf0 - 20 && hit_points(m) == 0xf0 - 40 &&
            hit_points(c) == 0xf0)
            break;
    }
    CHECK(start < BOLT_SEEDS);
    battle_clear();
}

/* Open ground (var 0x22 0): a wall never bounces; the walk goes on through it. The spell's foe F at 7, 10, the wall at 9, 10,
 * the foe G at 10, 10 beyond it: G is hit, the caster at 5, 10 is not. */
static void test_band_b3_open(void)
{
    cok_character *c = NULL, *f = NULL, *g = NULL;
    uint32_t start;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 0);
    CHECK(cok_ecl_load_var(&game.vm, 0x22) == 0);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        f = bolt_foe(7, 10, 30);
        g = bolt_foe(10, 10, 30);
        game.combat.cells[10][9] = 1;
        game.spell_x = 7;
        game.spell_y = 10;
        game.vm.seed = start;
        if (bolt_run(7, false, 2) && hit_points(f) == 0xf0 - 20 && hit_points(g) == 0xf0 - 20 &&
            hit_points(c) == 0xf0)
            break;
    }
    CHECK(start < BOLT_SEEDS);
    battle_clear();
}

/* Off the map: the walk from 48, 10 reaches 49 (F, hit), then 50 is off the map (no combatant, terrain 0): the end steps back
 * to 49 (rem 0), and the cell is hit again (the last occupant F, the off-map cell's 0 as the occupant now). No bounce, even
 * with var 0x22 1 and the caster at 47, 10 behind the spell in line. */
static void test_band_b3_offmap(void)
{
    cok_character *c = NULL, *f = NULL;
    uint32_t start;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 1);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(47, 10);
        f = bolt_foe(49, 10, 30);
        game.spell_x = 48;
        game.spell_y = 10;
        game.vm.seed = start;
        if (bolt_run(3, false, 2) && hit_points(f) == 0xf0 - 40 && hit_points(c) == 0xf0) break;
    }
    CHECK(start < BOLT_SEEDS);
    battle_clear();
    /* Off the bottom edge on a diagonal step the walk ends there (terrain 0: rem 0), though the line's next step would come
     * back on the map: from the spell's (empty) cell 10, 23 away from the caster at 8, 22 the walk is 11, 24, 12, 24, then
     * 13, 25 off the map (stepped back to 12, 24); G at 13, 24, the step after it, is not hit. */
    cok_character *g = NULL;
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(8, 22);
        g = bolt_foe(13, 24, 30);
        game.spell_x = 10;
        game.spell_y = 23;
        game.vm.seed = start;
        if (bolt_run(7, false, 0) && hit_points(g) == 0xf0 && hit_points(c) == 0xf0) break;
    }
    CHECK(start == 1 && game.vm.status == COK_ECL_OK);
    battle_clear();
}

/* The own-cell aim: the spell's cell is the caster's (5, 10). The hit on the caster (type 4, throw 30), then the zero-length
 * line: its segments walk nothing (len 3: three, each charged 2), and the first compares the caster with the occupant
 * never read, 0 (measured: the poses before the handler leave it), so the caster is hit again; after that last is 0 too,
 * so no more hits. The caster twice, no stop. */
static void test_band_b3_own_cell(void)
{
    cok_character *c = NULL;
    uint32_t start;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 0);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        game.spell_x = 5;
        game.spell_y = 10;
        game.vm.seed = start;
        if (bolt_run(3, false, 2) && hit_points(c) == 0xf0 - 40) break;
    }
    CHECK(start < BOLT_SEEDS && game.vm.status == COK_ECL_OK);
    battle_clear();
}

/* Lightning Bolt (0x33) dry: the caster level's d6 first (the sum is the damage, rolls.dice its count), then the bolt (its
 * own damage type 0x0c: the caster's battle leaves it 0). On the open ground the walk of len 7 from the foe F at the spell's
 * cell 7, 10 reaches 14, 10 (14 half-cells: G hit) and not 15, 10 (H). With var 0x22 1 and a wall at 9, 10 (the caster at
 * 5, 10) flag doubles the walk back: F is hit again and the bolt ends (test_band_b3_bounce's), the caster untouched. The
 * search needs the saves to roll no 20 after the dice. */
static void test_band_b3_lightning(void)
{
    cok_character *c = bolt_caster(5, 10);
    uint8_t lv = 0;
    CHECK(queen_spell_level(&game, 0x33, false, &lv) && lv > 0);
    battle_clear();
    uint32_t start;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 0);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        cok_character *f = bolt_foe(7, 10, 30), *g = bolt_foe(14, 10, 30), *h = bolt_foe(15, 10, 30);
        game.effects.rolls.damage_type = 0;
        game.spell_x = 7;
        game.spell_y = 10;
        game.effects.rolls.spell = 0x33;
        uint32_t w = start;
        uint8_t sum = cok_dice(&w, lv, 6);
        game.vm.seed = start;
        log_text[0] = '\0';
        if (run_handler(0x33) && hit_points(f) == (uint8_t)(0xf0 - sum) && hit_points(g) == (uint8_t)(0xf0 - sum)) {
            CHECK(game.effects.rolls.dice == lv && game.effects.rolls.damage_type == 0x0c);
            CHECK(LOGGED("from Electricity") && hit_points(c) == 0xf0 && hit_points(h) == 0xf0);
            break;
        }
    }
    CHECK(start < BOLT_SEEDS);
    battle_clear();
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 1);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        cok_character *f = bolt_foe(7, 10, 30);
        game.combat.cells[10][9] = 1;
        game.spell_x = 7;
        game.spell_y = 10;
        game.effects.rolls.spell = 0x33;
        uint32_t w = start;
        uint8_t sum = cok_dice(&w, lv, 6);
        game.vm.seed = start;
        log_text[0] = '\0';
        if (run_handler(0x33) && hit_points(f) == (uint8_t)(0xf0 - 2 * sum)) {
            CHECK(hit_points(c) == 0xf0);
            break;
        }
    }
    CHECK(start < BOLT_SEEDS);
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 0);
    battle_clear();
}

/* Lightning Bolt underwater (var 0x3c): the Fireball family's area (queen_fireball, radius 2) with the spell kept at 0x33: the
 * level's d6 (the damage, type 9 "from Fire"), the foe at the spell's cell takes it, and the caster 5 away is not listed. */
static void test_band_b3_lightning_wet(void)
{
    cok_character *c = bolt_caster(5, 10);
    uint8_t lv = 0;
    CHECK(queen_spell_level(&game, 0x33, false, &lv) && lv > 0);
    battle_clear();
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1);
    uint32_t start;
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        cok_character *f = bolt_foe(6, 5, 30);
        cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1);
        game.spell_x = 6;
        game.spell_y = 5;
        game.effects.rolls.spell = 0x33;
        uint32_t w = start;
        uint8_t sum = cok_dice(&w, lv, 6);
        game.vm.seed = start;
        log_text[0] = '\0';
        if (run_handler(0x33) && hit_points(f) == (uint8_t)(0xf0 - sum)) {
            CHECK(game.effects.rolls.spell == 0x33 && LOGGED("from Fire") && hit_points(c) == 0xf0);
            break;
        }
    }
    CHECK(start < BOLT_SEEDS);
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 0);
    battle_clear();
}

/* Javelin of Lightning (0x81): no dice, 20 points of electricity (its own type 0x0c: the battle leaves it 0), a bolt of 3
 * with no flag. On the open ground the walk from the foe F at the spell's cell 7, 10 reaches 10, 10 (6 half-cells: G hit)
 * and not 11, 10 (H). With var 0x22 1, a foe M at 8, 10 and a wall at 9, 10 (test_band_b3_wrap's): M (charge 2), the wall
 * (2, the rest 2) bounces undoubled, and the new line's first segment hits M again (its charge wraps: the end). (flag
 * would double the line back to 8: charge 6, the end at the wall, M hit once.) */
static void test_band_b3_javelin(void)
{
    cok_character *c = NULL, *f = NULL, *g = NULL, *h = NULL, *m = NULL;
    uint32_t start;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 0);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        f = bolt_foe(7, 10, 30);
        g = bolt_foe(10, 10, 30);
        h = bolt_foe(11, 10, 30);
        game.effects.rolls.damage_type = 0;
        game.spell_x = 7;
        game.spell_y = 10;
        game.vm.seed = start;
        log_text[0] = '\0';
        if (run_handler(0x81) && bolt_logged(20) == 2 && hit_points(f) == 0xf0 - 20 && hit_points(g) == 0xf0 - 20) break;
    }
    CHECK(start < BOLT_SEEDS && game.effects.rolls.damage_type == 0x0c && LOGGED("from Electricity"));
    CHECK(hit_points(c) == 0xf0 && hit_points(h) == 0xf0);
    battle_clear();
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 1);
    for (start = 1; start < BOLT_SEEDS; ++start) {
        c = bolt_caster(5, 10);
        f = bolt_foe(7, 10, 30);
        m = bolt_foe(8, 10, 30);
        game.combat.cells[10][9] = 1;
        game.spell_x = 7;
        game.spell_y = 10;
        game.vm.seed = start;
        log_text[0] = '\0';
        if (run_handler(0x81) && bolt_logged(20) == 3 && hit_points(f) == 0xf0 - 20 && hit_points(m) == 0xf0 - 40 &&
            hit_points(c) == 0xf0)
            break;
    }
    CHECK(start < BOLT_SEEDS);
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 0);
    battle_clear();
}

/* The cone (dqk 849a:19ff, queen_cone) on the made-up map: the caster's cell is 10, 10 unless the test places it.
 * Its walk: a straight step adds 2 to the walk, a diagonal one 3; the aim goes on along its own steps until the walk
 * is 2 * len. Each test checks the targets the cone lists (spell_targets 1 to the count). */
static cok_character *cone_target(char name, int8_t x, int8_t y)
{
    cok_character *t = record(name, 1, 0);
    place(t, x, y);
    return t;
}

/* The nth cell (1 on) of the line from x0, y0 to x1, y1 (cok_combat_line). */
static void line_cell(int8_t x0, int8_t y0, int8_t x1, int8_t y1, unsigned nth, int8_t *x, int8_t *y)
{
    cok_combat_line line = {.x0 = x0, .y0 = y0, .x1 = x1, .y1 = y1};
    cok_combat_line_start(&line);
    for (unsigned i = 0; i < nth; ++i) CHECK(cok_combat_line_step(&line, R));
    *x = (int8_t)line.x;
    *y = (int8_t)line.y;
}

/* effects-5: the timers' helpers. */
static unsigned effects_of(const cok_character *c, uint8_t id)
{
    unsigned n = 0;
    for (const cok_effect *e = c->effects; e != NULL; e = e->next)
        if (e->id == id) ++n;
    return n;
}

static unsigned effects_with(const cok_character *c, uint8_t id, uint8_t value)
{
    unsigned n = 0;
    for (const cok_effect *e = c->effects; e != NULL; e = e->next)
        if (e->id == id && e->value == value) ++n;
    return n;
}

/* Whether every id of c with value has flag 0 (no handler on its removal), and there is one. */
static bool held_for_good(const cok_character *c, uint8_t id, uint8_t value)
{
    unsigned n = 0;
    for (const cok_effect *e = c->effects; e != NULL; e = e->next)
        if (e->id == id && e->value == value) {
            if (e->on_remove) return false;
            ++n;
        }
    return n > 0;
}

static uint8_t strength_of(const cok_character *c)
{
    return cok_field_u8_at(R->character, c->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH);
}

static uint8_t hit_points_of(const cok_character *c)
{
    return cok_field_u8(R->character, c->record, COK_FIELD_HIT_POINTS);
}

/* Removes every effect id of c with curing set, so that a timer adds nothing back. */
static void clear_effect(cok_character *c, uint8_t id)
{
    cok_effect *e;
    game.effects.rolls.curing = 1;
    while ((e = cok_character_find_effect(c, id)) != NULL)
        CHECK(cok_effects_remove(&game.effects, c, e, id) && game.vm.status == COK_ECL_OK);
    game.effects.rolls.curing = 0;
}

/* Whether the draws of a wait are the text's: DS:ae65 (the slow text) is set, one random(1000) a character. The probe is the
 * window's text of one character, as the camp's own test does. */
static bool tails_slow(void)
{
    game.vm.seed = 0x3039;
    CHECK(queen_print_window(&game, "X", 1, 0x11, 0x26, 0x16, 7, true));
    return game.vm.seed != 0x3039;
}

/* 148f:2214 outside a battle (45c, the camp's branch): the damage's text said in the camp's shape with its wait (one draw),
 * the hit points dealt, and no "lost a spell" though the target holds a pending spell (the battle's only). Inactive: "Goes
 * Down" with no wait, then the speed's wait alone (two draws in all); status 5 adds " and is Dying"; status 6 says "is killed".
 * Mutant: the wait taken off the text, the battle branch (the 0x0d event, the kill) run in camp. */
static void test_tails_damage_camp(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 2;
    game.vm.abort = false; /* an earlier test's stop leaves it set, and a set abort skips the waits */
    bool slow = tails_slow();
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    t->combat->spell = 3; /* a pending spell: lost a spell is the battle's */
    game.vm.seed = 0x3039;
    log_text[0] = '\0';
    CHECK(queen_cast_damage(&game, t, 3, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(hit_points_of(t) == 7 && LOGGED("takes 3 points of damage ") && !LOGGED("lost a spell"));
    CHECK(t->combat->spell == 3 && cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 1);
    if (!slow) {
        uint32_t want = 0x3039;
        cok_tp_random(&want, 1000); /* the flash's text wait */
        CHECK(game.vm.seed == want);
    }
    /* Inactive, status 5: "Goes Down and is Dying", the waits: the flash's and the speed's. */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 2);
    cok_field_set8(R->character, t->record, COK_FIELD_STATUS, 0);
    game.vm.seed = 0x3039;
    log_text[0] = '\0';
    CHECK(queen_cast_damage(&game, t, 5, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(hit_points_of(t) == 0 && cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 5);
    CHECK(LOGGED("Goes Down and is Dying") && !LOGGED("lost a spell"));
    if (!slow) {
        uint32_t want = 0x3039;
        cok_tp_random(&want, 1000);
        cok_tp_random(&want, 1000);
        CHECK(game.vm.seed == want);
    }
    /* A member in camp has no combat record: nothing of it is read. The quiet flag (8 at +0xc8): "Goes Down" only. */
    free(t->combat);
    t->combat = NULL;
    uint8_t flags = cok_field_u8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, (uint8_t)(flags | 8));
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 2);
    cok_field_set8(R->character, t->record, COK_FIELD_STATUS, 0);
    log_text[0] = '\0';
    CHECK(queen_cast_damage(&game, t, 5, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 5 && LOGGED("Goes Down") && !LOGGED("Dying"));
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, flags);
    /* Status 6 (over 9 hit points): "is killed", not "Dying". */
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_STATUS, 0);
    log_text[0] = '\0';
    CHECK(queen_cast_damage(&game, t, 12, 0, false) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6 && LOGGED("is killed") && !LOGGED("Dying"));
    game.vm.mode = 5;
    battle_clear();
}

/* 78e4:023d (0x0f, poison; either flag): removed, it adds 0x1a for ten minutes with its value (the original's
 * re-add of 0x1a, not 0x0f) and takes a point ("takes 1 point of damage ") from a character with more than one hit
 * point; run (flag 0) the same; at one hit point, the 0x1a only; with rolls.curing set, nothing is added and nothing
 * hurts. Outside a battle the point is the camp's (said, dealt, the party's list drawn again); no node is a stop too. */
static void test_effects5_poison(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    cok_effect *e = cok_character_add_effect(t, 0x0f, 0, 0x05, true);
    CHECK(e != NULL);
    log_text[0] = '\0';
    game.effects.rolls.damage_type = 8; /* the timer's damage is of type 0 */
    CHECK(cok_effects_remove(&game.effects, t, e, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.damage_type == 0);
    cok_effect *p = cok_character_find_effect(t, 0x1a);
    CHECK(p != NULL && p->duration == 10 && p->value == 0x05 && p->on_remove);
    CHECK(effects_of(t, 0x0f) == 0 && hit_points_of(t) == 9 && LOGGED("takes 1 point of damage "));
    clear_effect(t, 0x1a);
    /* Run (flag 0) from a node of value 0x05: the same, 9 -> 8. */
    e = cok_character_add_effect(t, 0x0f, 0, 0x05, true);
    CHECK(cok_effects_run(&game.effects, t, 0x0f, e) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x1a) != NULL && hit_points_of(t) == 8);
    clear_effect(t, 0x1a);
    clear_effect(t, 0x0f);
    /* At two hit points: the point (more than one, unsigned). */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 2);
    e = cok_character_add_effect(t, 0x0f, 0, 0x05, true);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(hit_points_of(t) == 1);
    clear_effect(t, 0x1a);
    /* At one hit point: the 0x1a, no damage. */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    e = cok_character_add_effect(t, 0x0f, 0, 0x05, true);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x1a) != NULL && hit_points_of(t) == 1 && !LOGGED("takes"));
    clear_effect(t, 0x1a);
    /* Curing: nothing added, no damage. */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    game.effects.rolls.curing = 1;
    e = cok_character_add_effect(t, 0x0f, 0, 0x05, true);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x0f) && game.vm.status == COK_ECL_OK);
    game.effects.rolls.curing = 0;
    CHECK(cok_character_find_effect(t, 0x1a) == NULL && hit_points_of(t) == 10 && !LOGGED("takes"));
    /* Outside a battle (the camp): the point is said in the camp's shape and dealt (148f:2214's camp branch), and the 0x1a
     * is added for its ten minutes. */
    game.vm.mode = 2;
    e = cok_character_add_effect(t, 0x0f, 0, 0x05, true);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x1a) != NULL && hit_points_of(t) == 9 && LOGGED("takes 1 point of damage "));
    clear_effect(t, 0x1a);
    game.vm.mode = 5;
    game.vm.status = COK_ECL_OK;
    game.error[0] = game.effects.error[0] = '\0';
    /* No node: the stop that reads the node's value (0000:0003). */
    CHECK(!cok_effects_run(&game.effects, t, 0x0f, NULL) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(game.effects.error, "dqk 78e4:023d") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = game.effects.error[0] = '\0';
    clear_effect(t, 0x1a);
    clear_effect(t, 0x0f);
    battle_clear();
}

/* The damage word and its type and the save roll (as set_rolls, which is defined further down). */
static void band_d_rolls(int16_t amount, uint8_t type, uint8_t save_roll)
{
    game.effects.rolls.amount16 = amount;
    game.effects.rolls.amount = (uint8_t)amount;
    game.effects.rolls.damage_type = type;
    game.effects.rolls.save_roll = save_roll;
}

/* 78e4:2039 (0x77, Prot. from Fire; either flag, event 6): fire (type & 1) is absorbed at 12 a point of the value. A value
 * of 3 (36) against 10 fire leaves 0 and the value 2 (26 / 12); against 40 the absorb is spent (4 gets through) and the node
 * goes; against 36 nothing gets through and it goes. Other types (8 and 0) are untouched. Of two nodes, the first 0x77 goes
 * whichever node runs. With no node, a cited stop. */
static void test_band_d_fire_absorb(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x77, 0, 3, false) != NULL);
    band_d_rolls(10, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    cok_effect *e = cok_character_find_effect(t, 0x77);
    CHECK(e != NULL && e->value == 2 && game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0);
    clear_effect(t, 0x77);
    CHECK(cok_character_add_effect(t, 0x77, 0, 3, false) != NULL);
    band_d_rolls(40, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x77) == NULL && game.effects.rolls.amount16 == 4 && game.effects.rolls.amount == 4);
    CHECK(cok_character_add_effect(t, 0x77, 0, 3, false) != NULL);
    band_d_rolls(36, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x77) == NULL && game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0);
    /* Absorbed with less than 12 left (36 against 30: 6 / 12 is 0): nothing gets through and the node goes (2087 jne). */
    CHECK(cok_character_add_effect(t, 0x77, 0, 3, false) != NULL);
    band_d_rolls(30, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x77) == NULL && game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0);
    /* The compare is signed (205c jle): a damage word of -5 is below the absorb of 36, which takes it (41 / 12 is 3); an
     * unsigned compare would take 36 from 0xfffb and remove the node. */
    CHECK(cok_character_add_effect(t, 0x77, 0, 3, false) != NULL);
    band_d_rolls(-5, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x77) != NULL && cok_character_find_effect(t, 0x77)->value == 3 &&
          game.effects.rolls.amount16 == 0);
    clear_effect(t, 0x77);
    /* Other types: the node stays and the damage is as it was. */
    CHECK(cok_character_add_effect(t, 0x77, 0, 3, false) != NULL);
    band_d_rolls(40, 8, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x77) != NULL && cok_character_find_effect(t, 0x77)->value == 3 &&
          game.effects.rolls.amount16 == 40 && game.effects.rolls.amount == 40);
    band_d_rolls(40, 0, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x77) != NULL && game.effects.rolls.amount16 == 40);
    clear_effect(t, 0x77);
    /* Two nodes of value 3: the run's node is the one that is not first, and the first goes. */
    cok_effect *x = cok_character_add_effect(t, 0x77, 0, 3, false);
    cok_effect *y = cok_character_add_effect(t, 0x77, 0, 3, false);
    CHECK(x != NULL && y != NULL);
    cok_effect *head = cok_character_find_effect(t, 0x77);
    cok_effect *other = head == x ? y : x;
    band_d_rolls(40, 1, 10);
    CHECK(cok_effects_run(&game.effects, t, 0x77, other) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 4 && cok_character_find_effect(t, 0x77) == other);
    clear_effect(t, 0x77);
    /* No node: the stop that reads the node's value (dqk 78e4:2039). */
    CHECK(!cok_effects_run(&game.effects, t, 0x77, NULL) && strstr(game.effects.error, "no effect") != NULL);
    CHECK(strstr(game.effects.error, "dqk 78e4:2039") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = game.effects.error[0] = '\0';
    band_d_rolls(0, 0, 0);
    battle_clear();
}

/* 78e4:0337 (0x16, Slow Poison; applied_only). Run (flag 0) on a holder of 0x37 (poison) it "dies from poison" (status 6) and
 * keeps the 0x37; then the first 0x0f goes with the curing flag set, so its 0x1a is not added, and the flag is 0 after. A
 * holder without 0x37 is not killed, and the 0x0f goes all the same. A flag-1 node does nothing (its 0x0f stays). */
static void test_band_d_slow_poison(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x37, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(t, 0x0f, 0, 0x05, true) != NULL);
    cok_effect *e = cok_character_add_effect(t, 0x16, 0, 0, true);
    CHECK(e != NULL);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x16) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x0f) != NULL && cok_character_find_effect(t, 0x37) != NULL && !LOGGED("dies"));
    e = cok_character_add_effect(t, 0x16, 0, 0, true);
    CHECK(e != NULL && cok_effects_run(&game.effects, t, 0x16, e) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6 && LOGGED("dies from poison"));
    CHECK(cok_character_find_effect(t, 0x37) != NULL && cok_character_find_effect(t, 0x0f) == NULL &&
          cok_character_find_effect(t, 0x1a) == NULL && game.effects.rolls.curing == 0);
    battle_clear();
    /* No 0x37: no kill, the 0x0f goes, its 0x1a is not added (curing). */
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x0f, 0, 0x05, true) != NULL);
    e = cok_character_add_effect(t, 0x16, 0, 0, true);
    log_text[0] = '\0';
    CHECK(e != NULL && cok_effects_run(&game.effects, t, 0x16, e) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) != 6 && !LOGGED("dies") &&
          cok_character_find_effect(t, 0x0f) == NULL && cok_character_find_effect(t, 0x1a) == NULL &&
          game.effects.rolls.curing == 0);
    battle_clear();
}

/* 78e4:2025 (0x76, Otto's dance's armour; not applied_only, so either flag): the AC and the AC behind 4 worse, each run. */
static void test_band_d_dance_armour(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_AC, 0x20);
    cok_field_set8(R->character, t->record, COK_FIELD_AC_BEHIND, 0x21);
    cok_effect *e = cok_character_add_effect(t, 0x76, 0, 0, false);
    CHECK(e != NULL && cok_effects_run(&game.effects, t, 0x76, e) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_AC) == 0x1c &&
          cok_field_u8(R->character, t->record, COK_FIELD_AC_BEHIND) == 0x1d);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0b) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_AC) == 0x18 &&
          cok_field_u8(R->character, t->record, COK_FIELD_AC_BEHIND) == 0x19);
    /* Removed with flag 1 (a node that asks for it), it is run again: the same four. */
    e = cok_character_add_effect(t, 0x76, 0, 0, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, t, e, 0x76) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_AC) == 0x14 &&
          cok_field_u8(R->character, t->record, COK_FIELD_AC_BEHIND) == 0x15);
    clear_effect(t, 0x76);
    battle_clear();
}

/* 7fd8:34b9 (Mass Invisibility, 0x74): Bless's routine with the caster's side and "is Invisible (spell)". A same-side
 * target beside an enemy is cleared (the enemy test runs for 0x74 as for Bless's spell 1), the far one takes 0x19 for good
 * at the caster level, and the other side is cleared. */
static void test_band_d_mass_invisibility(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t, *near, *far, *wide;
    duel(&a, &t);
    near = record('N', 0, 0);
    place(near, 7, 5); /* beside t: an enemy within 1 */
    far = record('F', 0, 0);
    place(far, 1, 1);
    wide = record('W', 0, 0);
    place(wide, 1, 3);
    cok_combat_set_field_word(R, wide->record, COK_FIELD_HOSTILE, 0x0100);
    game.vm.character = a->record;
    game.spell_targets[1] = near;
    game.spell_targets[2] = far;
    game.spell_targets[3] = t;
    game.spell_targets[4] = wide;
    game.spell_target_count = 4;
    game.effects.rolls.spell = 0x74;
    game.effects.rolls.images = 0;
    CHECK(run_handler(0x74));
    CHECK(game.spell_targets[1] == NULL && game.spell_targets[2] == far && game.spell_targets[3] == NULL &&
          game.spell_targets[4] == NULL);
    CHECK(game.effects.rolls.images == 1 && LOGGED("is Invisible (spell)"));
    uint8_t lv = 0;
    CHECK(queen_spell_level(&game, 0x74, true, &lv) && lv > 0);
    cok_effect *e = cok_character_find_effect(far, 0x19);
    CHECK(e != NULL && e->duration == 0 && e->value == lv && !e->on_remove);
    CHECK(cok_character_find_effect(near, 0x19) == NULL && cok_character_find_effect(t, 0x19) == NULL &&
          cok_character_find_effect(wide, 0x19) == NULL);
    /* Outside a battle the enemy test does not run: a target beside the enemy is kept. */
    game.vm.mode = 4;
    game.spell_targets[1] = near;
    game.spell_targets[2] = NULL;
    game.spell_targets[3] = NULL;
    game.spell_targets[4] = NULL;
    game.spell_target_count = 1;
    game.vm.status = COK_ECL_OK;
    CHECK(run_handler(0x74) && game.spell_targets[1] == near && cok_character_find_effect(near, 0x19) != NULL);
    game.vm.mode = 5;
    game.vm.character = NULL;
    battle_clear();
}

/* 849a:10f9's touch as the export (queen_touch, for Otto's): the hit roll (a natural 20 hits, 1 misses) on a copy of the
 * slot, and the spell_targets entry is not written by the call. */
static void test_queen_touch_copy(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.character = a->record;
    game.spell_targets[1] = t;
    game.spell_target_count = 1;
    cok_character *local = t;
    bool hit = false;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    CHECK(queen_touch(&game, &local, &hit) && game.vm.status == COK_ECL_OK && hit && local == t);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(queen_touch(&game, &local, &hit) && game.vm.status == COK_ECL_OK && !hit && local == t);
    CHECK(game.spell_targets[1] == t && game.spell_target_count == 1);
    game.vm.character = NULL;
    game.spell_target_count = 0;
    battle_clear();
}

/* 78e4:08ba (0x2b, strength drain; either flag): again for an hour with its value (flag 1); a strength above 3 "is
 * weakened" (row 10) and loses a point; a strength of 3 or less brings 0x1f for good (flag 0, 0xff), and with a 0x1f
 * already held there are two (no holds-it test). Run (flag 0) from its node, the same. With no node, a cited stop. */
static void test_effects5_drain(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 10);
    cok_effect *e = cok_character_add_effect(t, 0x2b, 0, 0x05, true);
    CHECK(e != NULL);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x2b) && game.vm.status == COK_ECL_OK);
    cok_effect *d = cok_character_find_effect(t, 0x2b);
    CHECK(d != NULL && d->duration == 60 && d->value == 0x05 && d->on_remove);
    CHECK(LOGGED("is weakened") && strength_of(t) == 9 && effects_of(t, 0x1f) == 0);
    /* Run (flag 0) from the node: 9 -> 8, a second 0x2b. */
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, t, 0x2b, d) && game.vm.status == COK_ECL_OK);
    CHECK(strength_of(t) == 8 && effects_of(t, 0x2b) == 2 && LOGGED("is weakened"));
    clear_effect(t, 0x2b);
    /* Strength 4: still weakened, 4 -> 3. */
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 4);
    e = cok_character_add_effect(t, 0x2b, 0, 0x05, true);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x2b) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is weakened") && strength_of(t) == 3 && effects_of(t, 0x1f) == 0);
    clear_effect(t, 0x2b);
    /* Strength 3: 0x1f for good, even with one held (two then). */
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 3);
    CHECK(cok_character_add_effect(t, 0x1f, 0, 0, false) != NULL);
    e = cok_character_add_effect(t, 0x2b, 0, 0x05, true);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x2b) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is weakened") && strength_of(t) == 3);
    CHECK(effects_of(t, 0x1f) == 2 && effects_with(t, 0x1f, 0xff) == 1 && held_for_good(t, 0x1f, 0xff));
    CHECK(cok_character_find_effect(t, 0x2b) != NULL);
    clear_effect(t, 0x2b);
    /* Outside a battle the say is the camp's (177e:156e in its shape, with its wait): "is weakened", the strength down by one,
     * the 0x2b added again for 60 minutes. */
    game.vm.mode = 2;
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 10);
    e = cok_character_add_effect(t, 0x2b, 0, 0x05, true);
    game.vm.abort = false; /* an earlier stop leaves it set, and a set abort skips the waits */
    bool slow = tails_slow();
    log_text[0] = '\0';
    game.vm.seed = 0x3039;
    CHECK(cok_effects_remove(&game.effects, t, e, 0x2b) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is weakened") && strength_of(t) == 9 && cok_character_find_effect(t, 0x2b) != NULL);
    uint32_t waited = 0x3039;
    cok_tp_random(&waited, 1000);
    CHECK(slow || game.vm.seed == waited);
    game.vm.mode = 5;
    game.vm.status = COK_ECL_OK;
    game.error[0] = game.effects.error[0] = '\0';
    clear_effect(t, 0x2b);
    /* No node: the stop that reads the node's value. */
    CHECK(!cok_effects_run(&game.effects, t, 0x2b, NULL) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(game.effects.error, "dqk 78e4:08ba") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = game.effects.error[0] = '\0';
    battle_clear();
}

/* 78e4:0920 (0x2c, wasting; either flag): again for ten minutes with its value (flag 1); a character with more than one
 * hit point takes a point ("takes 1 point of damage "); at one hit point or none, 0x1f for good (flag 0, 0xff), with
 * no test for one held (two then). */
static void test_effects5_wasting(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    cok_effect *e = cok_character_add_effect(t, 0x2c, 0, 0x05, true);
    CHECK(e != NULL);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x2c) && game.vm.status == COK_ECL_OK);
    cok_effect *d = cok_character_find_effect(t, 0x2c);
    CHECK(d != NULL && d->duration == 10 && d->value == 0x05 && d->on_remove);
    CHECK(hit_points_of(t) == 9 && LOGGED("takes 1 point of damage ") && effects_of(t, 0x1f) == 0);
    clear_effect(t, 0x2c);
    /* At two hit points: the point. */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 2);
    e = cok_character_add_effect(t, 0x2c, 0, 0x05, true);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x2c) && game.vm.status == COK_ECL_OK);
    CHECK(hit_points_of(t) == 1 && effects_of(t, 0x1f) == 0);
    clear_effect(t, 0x2c);
    /* At one hit point, with a 0x1f held: no damage, the 0x2c again, a second 0x1f. */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 1);
    CHECK(cok_character_add_effect(t, 0x1f, 0, 0, false) != NULL);
    e = cok_character_add_effect(t, 0x2c, 0, 0x05, true);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x2c) && game.vm.status == COK_ECL_OK);
    CHECK(hit_points_of(t) == 1 && !LOGGED("takes") && cok_character_find_effect(t, 0x2c) != NULL);
    CHECK(effects_of(t, 0x1f) == 2 && effects_with(t, 0x1f, 0xff) == 1 && held_for_good(t, 0x1f, 0xff));
    clear_effect(t, 0x2c);
    battle_clear();
}

/* 78e4:0696 (0x22, cause disease; applied_only): run (flag 0) it runs 0x2b and 0x2c with its value: the strength drops
 * a point ("is weakened") and a point is taken (ten-minute wasting). Removed (flag 1), nothing. */
static void test_effects5_disease(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 10);
    cok_effect *e = cok_character_add_effect(t, 0x22, 0, 0x05, false);
    CHECK(e != NULL);
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, t, 0x22, e) && game.vm.status == COK_ECL_OK);
    cok_effect *drain = cok_character_find_effect(t, 0x2b), *wasting = cok_character_find_effect(t, 0x2c);
    CHECK(drain != NULL && drain->duration == 60 && drain->value == 0x05);
    CHECK(wasting != NULL && wasting->duration == 10 && wasting->value == 0x05);
    CHECK(strength_of(t) == 9 && hit_points_of(t) == 9 && LOGGED("is weakened") && LOGGED("takes 1 point of damage "));
    /* 0x2b first: its say before the damage, its node before the 0x2c's. */
    CHECK(strstr(log_text, "is weakened") < strstr(log_text, "takes 1 point of damage "));
    const cok_effect *first = t->effects;
    while (first != NULL && first->id != 0x2b && first->id != 0x2c) first = first->next;
    CHECK(first != NULL && first->id == 0x2b);
    clear_effect(t, 0x2b);
    clear_effect(t, 0x2c);
    /* Removed (its node with flag 1): nothing, the strength and the hit points kept. */
    e = cok_character_add_effect(t, 0x22, 0, 0x05, true);
    CHECK(e != NULL);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, e, 0x22) && game.vm.status == COK_ECL_OK);
    CHECK(effects_of(t, 0x2b) == 0 && effects_of(t, 0x2c) == 0 && strength_of(t) == 10 && hit_points_of(t) == 10);
    CHECK(!LOGGED("is weakened") && !LOGGED("takes"));
    battle_clear();
}

static void test_cone(void)
{
    cok_combat *k = &game.combat;
    cok_character *c, *t, *u, *v, *x, *y, *z, *w, *p;
    /* The walk from 10, 10 at 11, 10 with len 4: 2, 4, 6, 8 (three steps on), the end 14, 10; 15, 10 is past it. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    t = cone_target('T', 14, 10);
    u = cone_target('U', 15, 10);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 10, 10, 11, 10, 1, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == t && u != NULL);
    /* A diagonal step adds 3: from 10, 10 at 11, 11 with len 4, 3, 6, 9: the end 13, 13; 14, 14 is past it. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    t = cone_target('T', 13, 13);
    u = cone_target('U', 14, 14);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 10, 10, 11, 11, 1, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == t && u != NULL);
    /* The map's edge: from 46, 10 at 47, 10 the walk stops at 49, 10 (the edge, x1 0x31); the target there is taken. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 46, 10);
    t = cone_target('T', 49, 10);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 46, 10, 47, 10, 1, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == t);
    /* The sight: a wall at 12, 10 (value 1, block 2) stops it at its own cell, so 13, 10 is not reached. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    k->cells[10][12] = 1;
    t = cone_target('T', 11, 10);
    v = cone_target('V', 13, 10);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 10, 10, 11, 10, 1, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == t && v != NULL);
    k->cells[10][12] = 0;
    /* The sight's range is the doubled len: an aim 10 cells east (20, 10) with len 2 walks no further (its line is
     * 20 long, past the walk's 4), and the sight, of range 4 (limit 2 * 4 + 1 = 9 of length), stops at 15, 10 (length
     * 10). A range of len (limit 5) would stop at 13, 10 and leave 14, 10 out. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    t = cone_target('T', 14, 10);
    u = cone_target('U', 16, 10);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 10, 10, 20, 10, 1, 2) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == t && u != NULL);
    /* The centre line's quirk: a creature X of two cells (a footprint of 1 by 2: 12, 9 and 12, 10) on the line
     * from 12, 8 south meets it twice, so no later occupant on the line is added: Y at 12, 11 is not. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 12, 8);
    x = record('X', 1, 0);
    place_sized(x, 12, 9, 2);
    uint8_t xi = (uint8_t)(k->count - 1), occ, terrain;
    cok_combat_cell(k, 12, 9, &occ, &terrain);
    CHECK(occ == xi);
    cok_combat_cell(k, 12, 10, &occ, &terrain);
    CHECK(occ == xi);
    y = cone_target('Y', 12, 11);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 12, 8, 12, 9, 1, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == x && y != NULL);
    /* Width 2: the centre's end 14, 10 (P) and then the right side from 14, 11 (Z, the end's neighbour by east, 2);
     * width 3 adds the left at 14, 9 (W). Width 1 is the centre line alone. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    p = cone_target('P', 14, 10);
    z = cone_target('Z', 14, 11);
    w = cone_target('W', 14, 9);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 10, 10, 11, 10, 2, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 2 && game.spell_targets[1] == p && game.spell_targets[2] == z);
    CHECK(queen_cone(&game, 10, 10, 11, 10, 3, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 3 && game.spell_targets[1] == p && game.spell_targets[2] == z &&
          game.spell_targets[3] == w);
    CHECK(queen_cone(&game, 10, 10, 11, 10, 1, 4) && game.spell_target_count == 1);
    /* The walk takes the first line's steps in turn, from its first again after its last: from 10, 10 at 12, 11 (a
     * diagonal step, then a straight one: the walk 5) with len 6, the steps 3, 2, 3 (8, 10, 13): the end 15, 13.
     * Its first step alone would end at 15, 14, its last alone at 16, 11. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    t = cone_target('T', 15, 13);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 10, 10, 12, 11, 1, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == t);
    /* The side is the direction of the step that met the last occupant, not the line's last step: from 10, 10 at
     * 13, 9 with len 4 the end is 14, 9 and the line's cells 11, 10 (east), 12, 9 (north-east), 13, 9, 14, 9 (east).
     * O at 12, 9: the side 1, the right end 15, 9 (Q); east's right end 14, 10 (S) is not reached. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    p = cone_target('O', 12, 9);
    z = cone_target('Q', 15, 9);
    w = cone_target('S', 14, 10);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 10, 10, 13, 9, 2, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 2 && game.spell_targets[1] == p && game.spell_targets[2] == z && w != NULL);
    /* The caster is never a target: she stands on the centre line at 12, 10 and is listed, then left out. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 12, 10);
    p = cone_target('P', 14, 10);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 10, 10, 11, 10, 1, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == p);
    /* No one on the centre line (from 10, 10 at 11, 10 with len 4: the end 14, 10): the side 0xff (849a:1c4a reads a
     * local the line never wrote: the high byte of the caller's BP), the sides at DS:8dc7 on: the right end 14 + 0x53,
     * 10 + 0x43 clamped to 49, 24, the left 14 + 0x63, 10 clamped to 49, 10. R on the right line's third cell, L at
     * 20, 10 on the left line; D at 14, 9 (east's left side) on neither. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    int8_t rx, ry;
    line_cell(10, 10, 49, 24, 3, &rx, &ry);
    CHECK(ry != 10);
    t = cone_target('R', rx, ry);
    u = cone_target('L', 20, 10);
    v = cone_target('D', 14, 9);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 10, 10, 11, 10, 2, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == t);
    CHECK(queen_cone(&game, 10, 10, 11, 10, 3, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 2 && game.spell_targets[1] == t && game.spell_targets[2] == u && v != NULL);
    /* From x 45 on the right end's x wraps (45 + 0x53 is -128 as a byte) and is clamped to 0: from 44, 10 at 45, 10
     * with len 1 (no walk on) the right end is 0, 24. */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 44, 10);
    line_cell(44, 10, 0, 24, 3, &rx, &ry);
    t = cone_target('R', rx, ry);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    CHECK(queen_cone(&game, 44, 10, 45, 10, 2, 1) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == t);
    /* The stop: aimed at the caster's own cell (the walk reads the directions of a line with no steps: 849a:1a9d). */
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    game.vm.character = c->record;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    CHECK(!queen_cone(&game, 10, 10, 10, 10, 1, 4) && game.vm.status == COK_ECL_UNDEFINED &&
          strstr(game.error, "849a:1a9d") != NULL);
    game.vm.status = COK_ECL_OK;
    game.vm.character = NULL;
    battle_clear();
}

/* Cone of Cold (dqk 7fd8:299c) for the caster's mage level lv (class 5, no magic order: the level is lv): a cone of
 * width 2 and length (lv + 1) / 2, at least 1, from the caster at 5, 5 to the spell's cell 6, 5. The target at 6, 5
 * is on the centre line for every length (so the side is set); the targets at 7, 5 and 10, 5 are reached only by
 * length 5 (the walk 2 to 10; length 2 reaches 7, 5), the one at 11, 5 by none. Then lv d4 + lv of cold, "from Cold", half on a save. The first saving throw after the dice is the
 * first target's (queen_save: a roll of 1 fails, a 20 saves, else the throw at most the roll): saving throw 1 saves
 * on any roll but 1, 21 saves on a 20 only. */
static void test_cone_of_cold(void)
{
    cok_character *a, *t, *u, *n, *f;
    const unsigned levels[3] = {1, 2, 9};
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned save = 0; save < 2; ++save) {
            duel_at(&a, &t, 6, 5);
            u = cone_target('U', 10, 5);
            n = cone_target('N', 7, 5);
            f = cone_target('F', 11, 5);
            cok_field_set8(R->character, u->record, COK_FIELD_ACTIVE, 1);
            cok_field_set8(R->character, n->record, COK_FIELD_ACTIVE, 1);
            cok_field_set8(R->character, f->record, COK_FIELD_ACTIVE, 1);
            game.vm.mode = 5;
            set_class(a, 5, (uint8_t)levels[i]);
            a->record[0x19d] = 0;
            game.vm.character = a->record;
            game.spell_x = 6;
            game.spell_y = 5;
            game.effects.rolls.spell = 0x5c;
            cok_character *both[4] = {t, u, n, f};
            for (unsigned j = 0; j < 4; ++j) {
                cok_field_set8(R->character, both[j]->record, COK_FIELD_HIT_POINTS, 0x4e);
                cok_field_set8(R->character, both[j]->record, COK_FIELD_MAX_HIT_POINTS, 0x4e);
                cok_field_set8_at(R->character, both[j]->record, COK_FIELD_SAVING_THROW, 4, save ? 1 : 21);
            }
            uint8_t lv = 0;
            CHECK(queen_spell_level(&game, 0x5c, false, &lv) && lv == levels[i]);
            uint32_t seed0 = 7, after = seed0;
            uint8_t amount = (uint8_t)(cok_dice(&after, lv, 4) + lv);
            uint8_t roll = cok_dice(&after, 1, 20);
            bool made = save ? roll != 1 : roll == 20;
            game.vm.seed = seed0;
            game.vm.status = COK_ECL_OK;
            game.error[0] = '\0';
            log_text[0] = '\0';
            CHECK(queen_spell_handler(0x5c) != NULL && queen_spell_handler(0x5c)(&game) &&
                  game.vm.status == COK_ECL_OK);
            CHECK(made == (save != 0)); /* the seed's first save roll: the branch each variant tests */
            unsigned hit = made ? amount / 2u : amount;
            CHECK(LOGGED("takes ") && LOGGED("from Cold"));
            CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 0x4e - hit);
            /* Only length 5 (lv 9) reaches the targets at 7, 5 and 10, 5, whose own saves are later rolls: full or
             * half; none reaches 11, 5. */
            cok_character *reached[2] = {n, u};
            for (unsigned j = 0; j < 2; ++j) {
                uint8_t hp = cok_field_u8(R->character, reached[j]->record, COK_FIELD_HIT_POINTS);
                if (levels[i] == 9)
                    CHECK(hp == 0x4e - amount || hp == 0x4e - amount / 2u);
                else
                    CHECK(hp == 0x4e);
            }
            CHECK(cok_field_u8(R->character, f->record, COK_FIELD_HIT_POINTS) == 0x4e);
            game.vm.character = NULL;
            battle_clear();
        }
    }
}

/* The length of the line from x0, y0 to x1, y1 (every step of cok_combat_line). */
static unsigned line_length(int8_t x0, int8_t y0, int8_t x1, int8_t y1)
{
    cok_combat_line line = {.x0 = x0, .y0 = y0, .x1 = x1, .y1 = y1};
    cok_combat_line_start(&line);
    while (cok_combat_line_step(&line, R)) {
    }
    return line.length;
}

/* Meteor Swarm's tries (dqk 7fd8:3a73, queen_meteor_try) on the made-up map: the caster at 10, 10 aims at 20, 12. The
 * steps of meteor m are {-1, 1, -1, 1} and {-1, -1, 1, 1} (DS:8788, DS:8790). Try 1 is the diagonal neighbour, try 2 the
 * aimed x with my kept, try 3 the neighbour's x with the aimed y, try 4 the aimed x with my kept. */
static void test_meteor_try(void)
{
    static const int8_t dx[4] = {-1, 1, -1, 1}, dy[4] = {-1, -1, 1, 1};
    cok_combat *k = &game.combat;
    cok_character *c;
    int8_t mx = 0, my = 0;
    uint16_t range = 0;
    bool seen = false;
    battle_clear();
    c = record('C', 0, 0);
    place(c, 10, 10);
    game.vm.character = c->record;
    for (unsigned m = 1; m <= 4; ++m) {
        CHECK(queen_meteor_try(&game, 10, 10, 20, 12, 1, m, &mx, &my, &range, &seen));
        CHECK(mx == 20 + dx[m - 1] && my == 12 + dy[m - 1] && seen);
        CHECK(range == line_length(10, 10, mx, my) / 2);
        int8_t first_y = my;
        CHECK(queen_meteor_try(&game, 10, 10, 20, 12, 2, m, &mx, &my, &range, &seen));
        CHECK(mx == 20 && my == first_y && seen && range == line_length(10, 10, 20, first_y) / 2);
        CHECK(queen_meteor_try(&game, 10, 10, 20, 12, 3, m, &mx, &my, &range, &seen));
        CHECK(mx == 20 + dx[m - 1] && my == 12 && seen);
        CHECK(queen_meteor_try(&game, 10, 10, 20, 12, 4, m, &mx, &my, &range, &seen));
        CHECK(mx == 20 && my == 12 && seen);
    }
    /* Try 2 keeps the y it is given (a mutant's my = ty would give 12). */
    my = 7;
    CHECK(queen_meteor_try(&game, 10, 10, 20, 12, 2, 1, &mx, &my, &range, &seen));
    CHECK(mx == 20 && my == 7 && seen);
    /* So does try 4 (as after a try 3 whose sight pulled the y back; a mutant's my = ty would give 12). */
    my = 7;
    CHECK(queen_meteor_try(&game, 10, 10, 20, 12, 4, 1, &mx, &my, &range, &seen));
    CHECK(mx == 20 && my == 7 && seen);
    /* The map's edges are on it (x 0 and 0x31, y 0 and 0x18): tried, and seen across the floor. */
    my = 12;
    CHECK(queen_meteor_try(&game, 10, 10, 0, 12, 2, 1, &mx, &my, &range, &seen) && mx == 0 && my == 12 && seen);
    CHECK(queen_meteor_try(&game, 10, 10, 0x31, 12, 2, 1, &mx, &my, &range, &seen) && mx == 0x31 && seen);
    CHECK(queen_meteor_try(&game, 10, 10, 20, 0, 3, 1, &mx, &my, &range, &seen) && mx == 19 && my == 0 && seen);
    CHECK(queen_meteor_try(&game, 10, 10, 20, 0x18, 3, 1, &mx, &my, &range, &seen) && my == 0x18 && seen);
    /* A cell off the map stops the try: no sight, the range 0xff halved to 0x7f, the cell kept (x -1 from 0; y -1). */
    CHECK(queen_meteor_try(&game, 10, 10, 0, 5, 1, 1, &mx, &my, &range, &seen));
    CHECK(mx == -1 && my == 4 && !seen && range == 0x7f);
    CHECK(queen_meteor_try(&game, 10, 10, 0, 0, 1, 2, &mx, &my, &range, &seen));
    CHECK(mx == 1 && my == -1 && !seen && range == 0x7f);
    /* A wall at 11, 10 stops the sight at its own cell: try 2 at 13, 10 with my 10 is pulled to 11, 10 (length 2, halved). */
    k->cells[10][11] = 1;
    my = 10;
    CHECK(queen_meteor_try(&game, 10, 10, 13, 12, 2, 1, &mx, &my, &range, &seen));
    CHECK(mx == 11 && my == 10 && !seen && range == 1);
    k->cells[10][11] = 0;
    /* The own cell at length 0: the sight gives range 0 there, so the cone's walk never runs (849a:1a9d is not reached). */
    CHECK(queen_cone(&game, 10, 10, 10, 10, 1, 0) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 0);
    game.vm.character = NULL;
    battle_clear();
}

/* Meteor Swarm's fixture: the caster C at x, y (hit points 0xff, its record active), the spell's cell 20, 12 (the four
 * meteors land at 19, 11; 21, 11; 19, 13; 21, 13: each try 1 is seen across the open floor). */
static cok_character *meteor_field(int8_t x, int8_t y)
{
    battle_clear();
    cok_character *c = record('C', 0, 0);
    place(c, x, y);
    set_hit_points(c, 0xff, 0xff);
    cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, c->record, COK_FIELD_ICON, ICON_SLOT);
    game.vm.mode = 5;
    game.vm.character = c->record;
    game.spell_x = 20;
    game.spell_y = 12;
    game.effects.rolls.spell = 0x7c;
    game.effects.rolls.images = 0;
    return c;
}

/* A hostile target at x, y: hit points 0xff, active or not, saving throw 4 of 21 (saved on a 20 only: the cone's test). */
static cok_character *meteor_target(char name, int8_t x, int8_t y, bool active)
{
    cok_character *t = record(name, 1, 0);
    place(t, x, y);
    set_hit_points(t, 0xff, 0xff);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, active ? 1 : 0);
    cok_field_set8(R->character, t->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    return t;
}

/* The handler from seed: the final seed (the status and the bar's text checked by the caller). */
static uint32_t meteor_run(uint32_t seed)
{
    game.vm.seed = seed;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    CHECK(run_handler(0x7c));
    return game.vm.seed;
}

/* The draws of one hit: a saving throw's d20 first when in the area (the save before the dice), then 10d4 and the flash's
 * four draws. */
static void meteor_hit(uint32_t *s, bool area)
{
    if (area) cok_dice(s, 1, 20);
    cok_dice(s, 10, 4);
    flash_draws(s, 4);
}

/* Whether a and b are within one cell of each other. */
static bool within_one(int a, int b)
{
    return a - b <= 1 && b - a <= 1;
}

/* The hits of the four meteors on the fixture's map, counted as the handler lists them: each active target on a meteor's
 * line (the caster out, once each) takes a hit with no save, and each active combatant within 1 of the meteor's cell (the
 * caster in) takes a hit with a save. The draws are one stream, so the hits' draws advance the seed in any order. Returns
 * the number of hits in *hits. */
static void meteor_model(cok_character *c, uint32_t *s, unsigned *hits)
{
    static const int8_t dx[4] = {-1, 1, -1, 1}, dy[4] = {-1, -1, 1, 1};
    cok_combat *k = &game.combat;
    int8_t cx = cok_combat_x(k, c->record), cy = cok_combat_y(k, c->record);
    *hits = 0;
    for (unsigned m = 1; m <= 4; ++m) {
        int8_t mx = (int8_t)(20 + dx[m - 1]), my = (int8_t)(12 + dy[m - 1]);
        cok_character *on_line[30];
        unsigned n = 0;
        cok_combat_line line = {.x0 = cx, .y0 = cy, .x1 = mx, .y1 = my};
        cok_combat_line_start(&line);
        while (cok_combat_line_step(&line, R)) {
            uint8_t occ, terrain;
            cok_combat_cell(k, (int8_t)line.x, (int8_t)line.y, &occ, &terrain);
            if (occ == 0 || k->combatant[occ].character == c) continue;
            cok_character *t = k->combatant[occ].character;
            bool again = false;
            for (unsigned j = 0; j < n; ++j) again |= on_line[j] == t;
            if (!again) on_line[n++] = t;
        }
        for (unsigned j = 0; j < n; ++j)
            if (cok_field_u8(R->character, on_line[j]->record, COK_FIELD_ACTIVE) != 0) {
                meteor_hit(s, false);
                ++*hits;
            }
        for (unsigned i = 1; i <= k->count; ++i) {
            cok_character *t = k->combatant[i].character;
            if (t == NULL || !within_one(cok_combat_x(k, t->record), mx) ||
                !within_one(cok_combat_y(k, t->record), my))
                continue;
            if (cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) != 0) {
                meteor_hit(s, true);
                ++*hits;
            }
        }
    }
}

/* The seed after the meteors' arena alone: the caster at x, y, inactive (no one is hit), and no target. The view's first run
 * differs from the later ones (the centring), so the run is made twice, and the second is the baseline. */
static uint32_t meteor_base(uint32_t seed, int8_t x, int8_t y)
{
    for (unsigned k = 0; k < 2; ++k) {
        cok_character *c = meteor_field(x, y);
        cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 0);
        meteor_run(seed);
        battle_clear();
    }
    cok_character *c = meteor_field(x, y);
    cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 0);
    uint32_t base = meteor_run(seed);
    battle_clear();
    return base;
}

/* The first facing whose quarter holds x1, y1 from x0, y0 (5d71:048f). */
static uint8_t meteor_facing(int8_t x0, int8_t y0, int8_t x1, int8_t y1)
{
    uint8_t dir = 0;
    bool in = false;
    for (;;) {
        CHECK(dir < 8 && cok_combat_in_arc(x0, y0, x1, y1, dir, &in));
        if (in) return dir;
        ++dir;
    }
}

/* The four meteors' arena from the caster c at its cell, made of the shared calls with the original's arguments (7fd8:3b99:
 * 09ab(rec, dir, 1, 0), 0053(0x20), 0fc8(dir, 0x20), 00df(cx, cy, mx, my, 1, 0x1e), the cell, 0def(1, 0x19, 0x0c), then
 * 0626 and the poses), from seed; the meteors at 19, 11; 21, 11; 19, 13; 21, 13. Returns the seed after it. */
static uint32_t meteor_arena(cok_character *c, uint32_t seed)
{
    static const int8_t dx[4] = {-1, 1, -1, 1}, dy[4] = {-1, -1, 1, 1};
    cok_combat *k = &game.combat;
    int8_t cx = cok_combat_x(k, c->record), cy = cok_combat_y(k, c->record);
    game.vm.seed = seed;
    for (unsigned m = 1; m <= 4; ++m) {
        int8_t mx = (int8_t)(20 + dx[m - 1]), my = (int8_t)(12 + dy[m - 1]);
        uint8_t dir = meteor_facing(cx, cy, mx, my);
        k->show_actions = true;
        CHECK(cok_arena_pose(&game, c, dir, 1, false));
        CHECK(cok_arena_missile_frames(&game, 0x20) && queen_direction_picture(&game, dir, 0x20));
        CHECK(cok_arena_missile(&game, cx, cy, mx, my, 1, 0x1e));
        game.spell_x = mx;
        game.spell_y = my;
        CHECK(queen_burst(&game, 1, 0x19, 0x0c));
        bool shown = false;
        CHECK(cok_combat_visible(k, R, c->record, false, &shown));
        if (shown) {
            uint8_t facing = c->combat->facing;
            CHECK(cok_arena_pose(&game, c, facing, 1, true) && cok_arena_pose(&game, c, facing, 0, false));
        }
    }
    return game.vm.seed;
}

static void test_meteor_swarm(void)
{
    const uint32_t seed = 1234;
    uint32_t base, want, ran;
    unsigned hits = 0;
    cok_character *c, *t4, *l, *a, *inactive;
    /* Underwater the bar says so, its one draw (the bar's wait, as the Fireball's underwater test) and no meteor: no image,
     * the damage type left as it was. */
    c = meteor_field(10, 10);
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1);
    game.vm.seed = seed;
    game.effects.rolls.damage_type = 0;
    uint32_t bar = seed;
    cok_tp_random(&bar, 1000);
    CHECK(run_handler(0x7c) && game.vm.seed == bar && game.effects.rolls.images == 0);
    CHECK(game.effects.rolls.damage_type == 0 && LOGGED("That has no effect underwater!"));
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 0);
    battle_clear();

    /* The caster alone at 10, 10: the four meteors' arena (the poses, the missiles, the bursts), and the image and type. */
    base = meteor_base(seed, 10, 10);
    c = meteor_field(10, 10);
    ran = meteor_run(seed);
    CHECK(ran == base && game.effects.rolls.images == 1 && game.effects.rolls.damage_type == 9);
    /* The spell's cell is the fourth meteor's, and the caster faces it (the pose before its missile). */
    CHECK(game.spell_x == 21 && game.spell_y == 13 && c->combat->facing == meteor_facing(10, 10, 21, 13));
    battle_clear();
    /* That arena's draws are the shared calls' with the original's arguments (the burst of radius 1, ...), from the
     * same view (the one meteor_base's runs leave). */
    c = meteor_field(10, 10);
    cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 0);
    CHECK(meteor_arena(c, seed) == base);
    battle_clear();

    /* The tries in the handler: walls at 21, 13, at 20, 13 and at 21, 12 stop the fourth meteor's tries 1 to 3 (each sight
     * pulled back to the wall), so try 4 (20, the y of try 3's wall: 12) is seen and the meteor falls there. */
    c = meteor_field(10, 10);
    game.combat.cells[13][21] = 1;
    game.combat.cells[13][20] = 1;
    game.combat.cells[12][21] = 1;
    meteor_run(seed);
    CHECK(game.vm.status == COK_ECL_OK && game.spell_x == 20 && game.spell_y == 12);
    battle_clear();
    /* A wall next to the caster (11, 10) stops every try of every meteor: the last try's cell (the wall's, where its
     * sight stopped) is used. */
    c = meteor_field(10, 10);
    game.combat.cells[10][11] = 1;
    meteor_run(seed);
    CHECK(game.vm.status == COK_ECL_OK && game.spell_x == 11 && game.spell_y == 10);
    battle_clear();

    /* One target at 22, 14: within 1 of the fourth meteor's cell (21, 13) and of no other, nor on any line. Its hit comes
     * after the fourth meteor's arena: a d20 (the save, first), then 10d4 (half on a save), then the flash's draws. */
    /* Several seeds: a seed whose 10d4 is the same one draw later would not tell the orders apart. */
    for (uint32_t k = 0; k < 4; ++k) {
        uint32_t s0 = seed + 7 * k;
        base = meteor_base(s0, 10, 10);
        c = meteor_field(10, 10);
        t4 = meteor_target('T', 22, 14, true);
        uint8_t needed = k % 2 == 0 ? 21 : 2; /* 2: saved but on a 1 (half the damage) */
        cok_field_set8_at(R->character, t4->record, COK_FIELD_SAVING_THROW, 4, needed);
        ran = meteor_run(s0);
        uint32_t p = base;
        uint8_t roll = (uint8_t)cok_dice(&p, 1, 20);
        bool saved = roll == 20 || (roll != 1 && roll >= needed);
        uint8_t dealt = cok_dice(&p, 10, 4);
        flash_draws(&p, 4);
        CHECK(ran == p);
        CHECK(hit_points(t4) == (uint8_t)(0xff - (saved ? dealt / 2 : dealt)));
        battle_clear();
    }

    /* Line and area: the target on meteor 1's line next to its cell is hit twice (the line, then the area); the one at 18,
     * 10 in its area only; the inactive one at 19, 10 is skipped. The seed is the model's, its hits in any order. */
    base = meteor_base(seed, 10, 10);
    c = meteor_field(10, 10);
    cok_combat_line line = {.x0 = 10, .y0 = 10, .x1 = 19, .y1 = 11};
    cok_combat_line_start(&line);
    unsigned steps = 0;
    while (cok_combat_line_step(&line, R)) ++steps;
    int8_t lx = 0, ly = 0;
    line_cell(10, 10, 19, 11, steps - 1, &lx, &ly);
    l = meteor_target('L', lx, ly, true);
    a = meteor_target('A', 18, 10, true);
    inactive = meteor_target('I', 19, 10, false);
    ran = meteor_run(seed);
    want = base;
    meteor_model(c, &want, &hits);
    CHECK(ran == want && hits >= 3);
    CHECK(hit_points(l) < 0xff && hit_points(a) < 0xff && hit_points(inactive) == 0xff);
    battle_clear();

    /* The caster in the area: adjacent to meteor 1's cell (19, 11), so hit with a save; the line leaves her out. */
    base = meteor_base(seed, 18, 10);
    c = meteor_field(18, 10);
    inactive = meteor_target('I', 19, 10, false);
    ran = meteor_run(seed);
    want = base;
    meteor_model(c, &want, &hits);
    CHECK(ran == want && hits == 1);
    CHECK(hit_points(c) < 0xff && hit_points(inactive) == 0xff);
    battle_clear();
    game.vm.character = NULL;
}

/* Effects-2 (step 4, part 34b): the damage word and the rolls. Each routine runs on its holder at its event (6, 4, 0x0c) with
 * the damage (amount16 and its byte) and the rolls set by hand; the handler is the test's, not the spells'. A spell id of level
 * L is the first with its table byte 2 at L (the table's level), so the premises are checked. */
static unsigned spell_of_level(unsigned level)
{
    for (unsigned id = 1; id < 0x90; ++id)
        if (queen_spell_byte(&game, id, 2) == level) return id;
    return 0;
}

/* c2 (part 32b): Sleep (7fd8:05c4), Entangle (22f5), Confusion (243f), Fear (257a), in queen_area.c. The allowance and the
 * saves are the seed's: seed_for_dice and seed_from pick the seed; the draws are counted after the handler. */

/* The first seed whose count d sides sum to want (from 1 on). */
static uint32_t seed_for_dice(unsigned count, uint8_t sides, unsigned want)
{
    for (uint32_t start = 1;; ++start) {
        uint32_t seed = start;
        if (cok_dice(&seed, (uint8_t)count, sides) == want) return start;
    }
}

/* A record in the battle at x, y (combat record and cell), its saving throw of type 4 at 21 (it saves on a 20 only). */
static cok_character *c2_target(char name, uint8_t npc, int8_t x, int8_t y)
{
    cok_character *t = record(name, 1, npc);
    place(t, x, y);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    return t;
}

/* Sleep's target: a record of highest level lv (+0x91), at x, y, with the race word's low byte race (+0x58). */
static cok_character *sleeper(char name, uint8_t lv, uint8_t race, int8_t x, int8_t y)
{
    cok_character *t = record(name, 1, 0);
    place(t, x, y);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, lv);
    cok_field_set8(R->character, t->record, COK_FIELD_RACE, race);
    return t;
}

/* The caster for the c2 spells: a record at x, y (the selected member), the battle's mode 5, the spell's cell 6, 5. */
static cok_character *c2_caster(int8_t x, int8_t y)
{
    battle_clear();
    cok_character *a = record('A', 0, 0);
    place(a, x, y);
    game.vm.character = a->record;
    game.vm.status = COK_ECL_OK;
    game.vm.mode = 5;
    game.spell_x = 6;
    game.spell_y = 5;
    game.effects.rolls.images = 0;
    game.error[0] = '\0';
    log_text[0] = '\0';
    return a;
}

/* Sleep (7fd8:05c4): the allowance 4d4 and the weights by highest level (+0x91, read unsigned: 1 1, 2 2, 3 4, 4 6, 5 10 for race
 * 7 and 20 otherwise, 0 and 6 and up 20), the status 1 and the 0x35 held dropped. The allowance is spent in list order: 10 at the
 * start goes 1, 6, 2 (9, 3, 1 left) and a 10 is dropped. The images flag stays set; no draw but the allowance's. */
static void test_band_c2_sleep(void)
{
    cok_character *a = c2_caster(5, 5);
    cok_character *w1 = sleeper('a', 1, 0, 20, 20), *w6 = sleeper('b', 4, 0, 21, 20), *w2 = sleeper('c', 2, 0, 22, 20);
    cok_character *w10 = sleeper('d', 5, 7, 23, 20);
    cok_character *list[4] = {w1, w6, w2, w10};
    for (unsigned i = 0; i < 4; ++i) game.spell_targets[i + 1] = list[i];
    game.spell_target_count = 4;
    game.effects.rolls.spell = 0x15;
    uint32_t seed0 = seed_for_dice(4, 4, 10);
    game.vm.seed = seed0;
    CHECK(run_handler(0x15) && game.vm.character == a->record);
    CHECK(game.spell_targets[1] == w1 && game.spell_targets[2] == w6 && game.spell_targets[3] == w2 &&
          game.spell_targets[4] == NULL);
    CHECK(cok_character_find_effect(w1, 0x35) != NULL && cok_character_find_effect(w6, 0x35) != NULL &&
          cok_character_find_effect(w2, 0x35) != NULL && cok_character_find_effect(w10, 0x35) == NULL);
    CHECK(game.effects.rolls.images == 1 && LOGGED("falls asleep"));
    /* One target at a time, each on a fresh record: the boundaries of the weight and the drops. */
    struct {
        uint8_t lv, race;
        uint16_t race_word; /* 0 for the byte alone */
        bool status, held;
        unsigned allowance;
        bool kept;
    } cases[] = {
        {0, 0, 0, false, false, 16, false},  /* level 0 weighs 20 (unsigned): dropped */
        {5, 7, 0x107, false, false, 16, false}, /* race word 0x107 is not 7: weighs 20, dropped */
        {5, 7, 0, false, false, 10, true},   /* 10 against 10: kept, the allowance 0 after */
        {5, 7, 0, false, false, 9, false},   /* 10 against 9: dropped */
        {1, 0, 0, true, false, 16, false},   /* status word 1 (asleep): dropped */
        {1, 0, 0, false, true, 16, false},   /* holds 0x35 already: dropped */
    };
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        c2_caster(5, 5);
        cok_character *s = sleeper('s', cases[i].lv, cases[i].race, 20, 20);
        if (cases[i].race_word != 0) {
            s->record[0x58] = (uint8_t)cases[i].race_word;
            s->record[0x59] = (uint8_t)(cases[i].race_word >> 8);
        }
        if (cases[i].status) cok_field_set8(R->character, s->record, COK_FIELD_STATUS, 1);
        if (cases[i].held) CHECK(cok_character_add_effect(s, 0x35, 0, 0, false) != NULL);
        game.spell_targets[1] = s;
        game.spell_target_count = 1;
        game.effects.rolls.spell = 0x15;
        uint32_t allowance_seed = seed_for_dice(4, 4, cases[i].allowance);
        game.vm.seed = allowance_seed;
        CHECK(run_handler(0x15));
        bool kept = game.spell_targets[1] != NULL;
        CHECK(kept == cases[i].kept);
        /* Dropped: the allowance's four draws and nothing more (a kept target's add draws too). */
        if (!kept) CHECK(game.vm.seed == after_draws(allowance_seed, 4, 4));
    }
    /* The weights of levels 1 to 4 (1, 2, 4, 6), each before a race-7 level 5 (10): an allowance of the weight + 10 keeps both,
     * one less drops the second. Then a dropped target (holding 0x35, level 1) spends nothing: 10 keeps the 10 after it. */
    static const uint8_t weights[] = {1, 2, 4, 6};
    for (unsigned lv = 1; lv <= 4; ++lv) {
        for (unsigned less = 0; less <= 1; ++less) {
            c2_caster(5, 5);
            cok_character *s = sleeper('s', (uint8_t)lv, 0, 20, 20), *u = sleeper('u', 5, 7, 21, 20);
            game.spell_targets[1] = s;
            game.spell_targets[2] = u;
            game.spell_target_count = 2;
            game.effects.rolls.spell = 0x15;
            game.vm.seed = seed_for_dice(4, 4, weights[lv - 1] + 10u - less);
            CHECK(run_handler(0x15));
            CHECK(game.spell_targets[1] == s && (game.spell_targets[2] == u) == (less == 0));
        }
    }
    c2_caster(5, 5);
    cok_character *h = sleeper('h', 1, 0, 20, 20), *k = sleeper('k', 5, 7, 21, 20);
    CHECK(cok_character_add_effect(h, 0x35, 0, 0, false) != NULL);
    game.spell_targets[1] = h;
    game.spell_targets[2] = k;
    game.spell_target_count = 2;
    game.effects.rolls.spell = 0x15;
    game.vm.seed = seed_for_dice(4, 4, 10);
    CHECK(run_handler(0x15) && game.spell_targets[1] == NULL && game.spell_targets[2] == k);
    game.vm.character = NULL;
    battle_clear();
}

/* Entangle (7fd8:22f5): nothing with var 0x22 set (the seed kept, no text, the image cleared). Else each target saves by type 4
 * (its own d20), and unless it saved "is entangled" (0x1b, the duration of 0x4e). */
static void test_band_c2_entangle(void)
{
    c2_caster(5, 5);
    cok_character *t1 = c2_target('e', 0, 20, 20), *t2 = c2_target('f', 0, 21, 20);
    game.spell_targets[1] = t1;
    game.spell_targets[2] = t2;
    game.spell_target_count = 2;
    game.effects.rolls.spell = 0x4e;
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 1);
    game.vm.seed = 9;
    CHECK(run_handler(0x4e));
    CHECK(game.vm.seed == 9 && cok_character_find_effect(t1, 0x1b) == NULL && cok_character_find_effect(t2, 0x1b) == NULL);
    CHECK(game.effects.rolls.images == 0 && !LOGGED("is entangled"));
    /* Var 0x22 clear: the first target's d20 is 20 (saved), the second's 2 to 19 (not saved). */
    cok_ecl_set_var(&game.vm, COK_VAR_3D, 0);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 20, 2, 19});
    CHECK(run_handler(0x4e));
    CHECK(cok_character_find_effect(t1, 0x1b) == NULL);
    const cok_effect *e = cok_character_find_effect(t2, 0x1b);
    uint16_t minutes = 0;
    CHECK(e != NULL && queen_spell_duration(&game, 0x4e, &minutes) && e->duration == minutes);
    CHECK(game.effects.rolls.images == 0 && LOGGED("is entangled"));
    game.vm.character = NULL;
    battle_clear();
}

/* Confusion (7fd8:243f): the count 2d8 is drawn first and the targets past it dropped (DS:c6f4 is the count kept); then each
 * target's d20 save and "is confused" (0x23, the duration of 0x52) unless it saved. The seed: 2d8 is 2, the first target saves
 * (20), the second and the two past the count do not (2 to 19): a cap after the saves would confuse the last two. */
static void test_band_c2_confusion(void)
{
    c2_caster(5, 5);
    cok_character *t[4];
    for (unsigned i = 0; i < 4; ++i) t[i] = c2_target('g', 0, (int8_t)(20 + i), 20);
    for (unsigned i = 0; i < 4; ++i) game.spell_targets[i + 1] = t[i];
    game.spell_target_count = 4;
    game.effects.rolls.spell = 0x52;
    uint32_t seed0 = 1;
    for (;; ++seed0) {
        uint32_t s = seed0;
        if (cok_dice(&s, 2, 8) != 2) continue;
        uint8_t r1 = cok_dice(&s, 1, 20);
        bool fail = true;
        for (unsigned k = 0; k < 3; ++k) {
            uint8_t r = cok_dice(&s, 1, 20);
            fail = fail && r >= 2 && r <= 19;
        }
        if (r1 == 20 && fail) break;
    }
    game.vm.seed = seed0;
    CHECK(run_handler(0x52));
    CHECK(game.spell_target_count == 2);
    CHECK(cok_character_find_effect(t[0], 0x23) == NULL && cok_character_find_effect(t[1], 0x23) != NULL);
    CHECK(cok_character_find_effect(t[2], 0x23) == NULL && cok_character_find_effect(t[3], 0x23) == NULL);
    /* The two past the count are not rolled: their saves would have failed (the seed), so no draw of theirs ran. */
    uint16_t minutes = 0;
    const cok_effect *e = cok_character_find_effect(t[1], 0x23);
    CHECK(e != NULL && queen_spell_duration(&game, 0x52, &minutes) && e->duration == minutes);
    CHECK(game.effects.rolls.images == 0 && LOGGED("is confused"));
    game.vm.character = NULL;
    battle_clear();
}

/* Fear (7fd8:257a): the cone of width 3 and length 6 from the caster (10, 10) at the spell's cell (11, 10), the centre line's
 * end 16, 10. A target on the centre line (11, 10, M) saves or not; one on the left line (16, 9, L; the side is east, 2, so
 * the left end is 0 and -1 from the end) is reached by width 3 only. A failed save adds 0x6f and makes the combat record run:
 * forced, computer, NPC 0xb3 (M's NPC kept at 0x80: bit 7), target NULL. A made save says "is unaffected" and writes nothing. */
static void fear_battle(cok_character **m, cok_character **l)
{
    c2_caster(10, 10);
    game.spell_x = 11;
    game.spell_y = 10;
    game.effects.rolls.spell = 0x54;
    *m = record('M', 1, 1);
    place(*m, 11, 10);
    cok_field_set8_at(R->character, (*m)->record, COK_FIELD_SAVING_THROW, 4, 21);
    *l = c2_target('L', 0, 16, 9);
}

static void test_band_c2_fear(void)
{
    static uint8_t dummy;
    cok_character *m, *l, *p;
    uint16_t minutes = 0;
    /* Both fail (rolls 2 to 19): the centre's and the left line's targets, in the cone's order (the centre line first). F at 17,
     * 10, one past the centre line's end (length 6), is not reached. */
    fear_battle(&m, &l);
    m->combat->target = &dummy;
    cok_character *f = c2_target('F', 0, 17, 10);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 2, 19, 20, 2, 19});
    CHECK(run_handler(0x54));
    CHECK(game.spell_target_count == 2 && cok_character_find_effect(f, 0x6f) == NULL);
    CHECK(game.effects.rolls.images == 0 && LOGGED("flees in terror") && !LOGGED("is unaffected"));
    CHECK(queen_spell_duration(&game, 0x54, &minutes));
    const cok_effect *e = cok_character_find_effect(m, 0x6f);
    CHECK(e != NULL && e->on_remove && e->duration == minutes);
    CHECK(m->combat->forced == 1 && computer(m) == 1 && cok_field_u8(R->character, m->record, COK_FIELD_NPC) == 0x80 &&
          m->combat->target == NULL);
    CHECK(cok_character_find_effect(l, 0x6f) != NULL && l->combat->forced == 1 && computer(l) == 1 &&
          cok_field_u8(R->character, l->record, COK_FIELD_NPC) == 0xb3 && l->combat->target == NULL);
    battle_clear();
    /* The centre's target saves (20) and the left line's fails: M untouched, "is unaffected" said, L's block written. */
    fear_battle(&m, &l);
    m->combat->target = &dummy;
    game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 20, 2, 19});
    CHECK(run_handler(0x54));
    CHECK(cok_character_find_effect(m, 0x6f) == NULL && m->combat->forced == 0 && computer(m) == 0 &&
          m->combat->target == &dummy && LOGGED("is unaffected"));
    CHECK(cok_character_find_effect(l, 0x6f) != NULL && l->combat->forced == 1 && computer(l) == 1);
    battle_clear();
    /* The made save alone (M, no one else in the cone): its d20 and the say's wait (one draw), nothing more. */
    c2_caster(10, 10);
    game.spell_x = 11;
    game.spell_y = 10;
    game.effects.rolls.spell = 0x54;
    m = record('M', 1, 1);
    place(m, 11, 10);
    cok_field_set8_at(R->character, m->record, COK_FIELD_SAVING_THROW, 4, 21);
    uint32_t want = seed_from(1, (const unsigned[]){20, 20, 20});
    game.vm.seed = want;
    CHECK(run_handler(0x54) && LOGGED("is unaffected"));
    (void)cok_dice(&want, 1, 20);
    cok_tp_random(&want, 1000);
    CHECK(game.vm.seed == want);
    battle_clear();
    /* A failed save whose 0x6f is refused (the racial 0x5c cancels it at event 9): no effect, so the block is not written. */
    fear_battle(&m, &l);
    l->combat->target = &dummy;
    CHECK(cok_character_add_effect(l, 0x5c, 0, 0, false) != NULL);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 20, 20, 20, 2, 19});
    CHECK(run_handler(0x54));
    CHECK(cok_character_find_effect(l, 0x6f) == NULL && l->combat->forced == 0 && computer(l) == 0 &&
          l->combat->target == &dummy);
    battle_clear();
    /* A cone whose centre line meets no one (side 0xff): the left line's end is 49, 10 (x 16 + 0x63, clamped) and the target
     * at 30, 10 is on it: reached by the 0xff side's left line alone. */
    c2_caster(10, 10);
    game.spell_x = 11;
    game.spell_y = 10;
    game.effects.rolls.spell = 0x54;
    p = c2_target('P', 0, 30, 10);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    CHECK(run_handler(0x54) && game.spell_target_count == 1 && game.spell_targets[1] == p);
    CHECK(cok_character_find_effect(p, 0x6f) != NULL && p->combat->forced == 1);
    battle_clear();
    /* Outside the battle (mode 4): nothing, the image flag still set, no draw. */
    fear_battle(&m, &l);
    game.vm.mode = 4;
    game.vm.seed = 5;
    CHECK(run_handler(0x54) && game.vm.seed == 5 && game.effects.rolls.images == 1);
    CHECK(cok_character_find_effect(m, 0x6f) == NULL && cok_character_find_effect(l, 0x6f) == NULL);
    game.vm.mode = 5;
    game.vm.character = NULL;
    battle_clear();
}

static void set_rolls(int16_t amount, uint8_t type, uint8_t save_roll)
{
    game.effects.rolls.amount16 = amount;
    game.effects.rolls.amount = (uint8_t)amount;
    game.effects.rolls.damage_type = type;
    game.effects.rolls.save_roll = save_roll;
}

/* Resist Cold (0x0a, 78e4:01f4) and Resist Fire (0x14, 0313): the type's damage halved as a signed word, the save 3 better.
 * 300 of fire is 150 (the byte alone would be 22). Each leaves the other type alone. */
static void test_effects2_resist(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_character *u = record('U', 0, 0);
    CHECK(cok_character_add_effect(t, 0x14, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(u, 0x0a, 0, 0, false) != NULL);
    set_rolls(7, 9, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 3 && game.effects.rolls.amount == 3 && game.effects.rolls.save_roll == 13);
    set_rolls(7, 2, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 7 && game.effects.rolls.save_roll == 10);
    set_rolls(300, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 150 &&
          game.effects.rolls.amount == 150 && game.effects.rolls.save_roll == 13);
    set_rolls(7, 2, 10);
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 3 && game.effects.rolls.amount == 3 &&
          game.effects.rolls.save_roll == 13);
    set_rolls(7, 9, 10);
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 7 && game.effects.rolls.save_roll == 10);
    set_rolls(300, 2, 10);
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 150 &&
          game.effects.rolls.amount == 150 && game.effects.rolls.save_roll == 13);
    set_rolls(0, 0, 0);
    battle_clear();
}

/* Shield (0x11, 78e4:02b9): the holder's AC raised to 0x39 (not lowered from 0x40), the save 1 better, Magic Missile's damage
 * word zeroed with its pending effect kept; another spell's damage stays. */
static void test_effects2_shield(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x11, 0, 0, false) != NULL);
    cok_field_set8(R->character, t->record, COK_FIELD_AC, 0x20);
    set_rolls(5, 0, 10);
    game.effects.rolls.spell = 0x0f;
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_AC) == 0x39 && game.effects.rolls.save_roll == 11 &&
          game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && game.effects.rolls.pending == 0x6f);
    cok_field_set8(R->character, t->record, COK_FIELD_AC, 0x40);
    set_rolls(5, 0, 10);
    game.effects.rolls.spell = 0x09;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_AC) == 0x40 && game.effects.rolls.save_roll == 11 &&
          game.effects.rolls.amount16 == 5 && game.effects.rolls.amount == 5);
    game.effects.rolls.spell = 0;
    game.effects.rolls.pending = 0;
    set_rolls(0, 0, 0);
    battle_clear();
}

/* Barkskin (0x0d, 78e4:021d): the save 1 better unless the damage is magic (type 8), the attack roll 1 worse, always. The
 * Ray of Enfeeblement (0x1d, 0654): the holder's strike of 9 is 7 (9 - 9 / 4). */
static void test_effects2_barkskin_ray(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x0d, 0, 0, false) != NULL);
    set_rolls(5, 1, 10);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0c) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll == 11 && game.effects.rolls.attack_roll == 9);
    set_rolls(5, 8, 10);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0c) && game.effects.rolls.save_roll == 10 &&
          game.effects.rolls.attack_roll == 9);
    battle_clear();
    duel(&a, &t);
    CHECK(cok_character_add_effect(a, 0x1d, 0, 0, false) != NULL);
    set_rolls(9, 0, 0);
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 7 && game.effects.rolls.amount == 7);
    set_rolls(0, 0, 0);
    battle_clear();
}

/* Globe (0x28, 78e4:073b): a spell of level below 8 cancelled (its damage and pending effect), level 8 not, and none (spell 0)
 * not. Globe of Invulnerability (0x39, 0b11): rolls.spell above 0, level 4 or below and the magic type (8): level 1 with type
 * 9 cancelled; the same with type 1 not; level 5 with type 8 not, level 4 with type 8 cancelled. */
static void test_effects2_globes(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_character *u = record('U', 0, 0);
    const unsigned below = spell_of_level(7), eight = spell_of_level(8);
    CHECK(below != 0 && eight != 0);
    CHECK(cok_character_add_effect(t, 0x28, 0, 0, false) != NULL);
    set_rolls(5, 1, 0);
    game.effects.rolls.spell = (uint8_t)below;
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && game.effects.rolls.pending == 0);
    set_rolls(5, 1, 0);
    game.effects.rolls.spell = (uint8_t)eight;
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 5 && game.effects.rolls.pending == 0x6f);
    set_rolls(5, 1, 0);
    game.effects.rolls.spell = 0;
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 5 && game.effects.rolls.pending == 0x6f);
    CHECK(queen_spell_byte(&game, 0x09, 2) == 1 && queen_spell_byte(&game, 0x5c, 2) == 5);
    CHECK(cok_character_add_effect(u, 0x39, 0, 0, false) != NULL);
    set_rolls(5, 9, 0);
    game.effects.rolls.spell = 0x09;
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && game.effects.rolls.pending == 0);
    set_rolls(5, 1, 0);
    game.effects.rolls.spell = 0x09;
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 5 && game.effects.rolls.pending == 0x6f);
    set_rolls(5, 8, 0);
    game.effects.rolls.spell = 0x5c;
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 5);
    set_rolls(5, 8, 0);
    game.effects.rolls.spell = (uint8_t)spell_of_level(4); /* level 4, the last cancelled */
    game.effects.rolls.pending = 0x6f;
    CHECK(game.effects.rolls.spell != 0 && cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 0 &&
          game.effects.rolls.pending == 0);
    set_rolls(5, 8, 0);
    game.effects.rolls.spell = 0;
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 5);
    game.effects.rolls.pending = 0;
    set_rolls(0, 0, 0);
    game.effects.rolls.spell = 0;
    battle_clear();
}

/* Resistant (0x32, 78e4:0a22: cold, saved by 2; the fire of it is doubled unsaved) and 0x36 (0a7e: the mirror, fire saved and cold
 * doubled). A saved type adds 2 to the save roll; its damage is zeroed when the save is made, halved when not. */
static void test_effects2_resistant(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_character *u = record('U', 0, 0);
    CHECK(cok_character_add_effect(t, 0x32, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(u, 0x36, 0, 0, false) != NULL);
    game.effects.rolls.save_made = 1;
    set_rolls(8, 2, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 0 && game.effects.rolls.save_roll == 12);
    game.effects.rolls.save_made = 0;
    set_rolls(8, 2, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 4 && game.effects.rolls.save_roll == 12);
    set_rolls(8, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 16 && game.effects.rolls.save_roll == 10);
    game.effects.rolls.save_made = 1;
    set_rolls(8, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 8 && game.effects.rolls.save_roll == 10);
    game.effects.rolls.save_made = 1;
    set_rolls(8, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 0 && game.effects.rolls.save_roll == 12);
    game.effects.rolls.save_made = 0;
    set_rolls(8, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 4 && game.effects.rolls.save_roll == 12);
    set_rolls(8, 2, 10);
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 16 && game.effects.rolls.save_roll == 10);
    game.effects.rolls.save_made = 1;
    set_rolls(8, 2, 10);
    CHECK(cok_effects_dispatch(&game.effects, u, 6) && game.effects.rolls.amount16 == 8);
    game.effects.rolls.save_made = 0;
    set_rolls(0, 0, 0);
    battle_clear();
}

/* Each of the nine is applied_only: a node of flag 1 removed changes no roll, even with the damage, the type and the spell that
 * would change them: the type 0x0b (fire, cold and magic) is one each of the nine acts on when applied (0x0a's cold and 0x32's
 * cold among them, which fire and magic alone leave alone). */
static void test_effects2_applied_only(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    static const uint8_t ids[] = {0x0a, 0x0d, 0x11, 0x14, 0x1d, 0x28, 0x32, 0x36, 0x39};
    for (size_t i = 0; i < sizeof ids / sizeof *ids; ++i) {
        cok_effect *e = cok_character_add_effect(t, ids[i], 0, 0, true);
        CHECK(e != NULL);
        set_rolls(9, 0x0b, 10);
        game.effects.rolls.spell = 0x0f;
        game.effects.rolls.attack_roll = 10;
        game.effects.rolls.pending = 0x6f;
        game.effects.rolls.save_made = 1;
        CHECK(cok_effects_remove(&game.effects, t, e, ids[i]) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == 9 && game.effects.rolls.amount == 9 && game.effects.rolls.save_roll == 10 &&
              game.effects.rolls.attack_roll == 10 && game.effects.rolls.pending == 0x6f);
        CHECK(cok_character_find_effect(t, ids[i]) == NULL);
    }
    game.effects.rolls.save_made = 0;
    game.effects.rolls.spell = 0;
    game.effects.rolls.pending = 0;
    set_rolls(0, 0, 0);
    game.effects.rolls.attack_roll = 0;
    battle_clear();
}

/* effects-3 (queen_effect.c's images, haste, slow, prayer, missiles and add_invisible, dqk 78e4:0580, 06e8, 0877,
 * 09d3, 0832, 0acf): the first seed whose first draw of d(sides) is want (the handler's die). */
static uint32_t seed_showing(uint8_t sides, uint8_t want)
{
    for (uint32_t s = 1;; ++s) {
        uint32_t t = s;
        if (cok_dice(&t, 1, sides) == want) return s;
    }
}

/* 78e4:0580 (0x1c, Mirror Image; ev 5, 6, 9; applied_only): in mode 5 a d(value >> 5 + 1) above 1 takes an image: the
 * damage word and pending effect cancelled, "lost an image", the high nibble counts down (the first 0x1c goes at 0).
 * A d of 1 keeps all, one draw either way. With the images flag set, a spell of ALLIES 0 (Bless, 0x01) loses the image,
 * a spell of ALLIES 1 (Magic Missile, 0x0f) keeps it, and no spell keeps it; with the flag clear the spell is not tested. */
static void test_effects3_images(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    uint32_t big = seed_showing(4, 3), small = seed_showing(4, 1);
    CHECK(queen_spell_word(&game, 0x01, 0x13) == 0 && queen_spell_word(&game, 0x0f, 0x13) != 0);
    game.effects.rolls.images = 0; /* an earlier test's cone leaves the flag set */
    game.effects.rolls.spell = 0;
    /* A d4 of 3 at event 6: the damage cancelled, the pending effect too, the value 0x62 -> 0x42. */
    duel(&a, &t);
    cok_effect *e = cok_character_add_effect(t, 0x1c, 0, 0x62, false);
    CHECK(e != NULL);
    game.effects.rolls.amount16 = 300;
    game.effects.rolls.amount = 44;
    game.effects.rolls.pending = 0x6f;
    game.vm.seed = big;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && game.effects.rolls.pending == 0);
    /* The d4, then the say's wait (one random(1000), 1df9:052a). */
    uint32_t want = big;
    (void)cok_dice(&want, 1, 4);
    cok_tp_random(&want, 1000);
    CHECK(e->value == 0x42 && LOGGED("lost an image") && game.vm.seed == want);
    /* The strike (event 5): the word zeroed, the image lost. */
    duel(&a, &t);
    e = cok_character_add_effect(t, 0x1c, 0, 0x62, false);
    game.effects.rolls.amount16 = 300;
    game.effects.rolls.amount = 44;
    game.vm.seed = big;
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && e->value == 0x42);
    /* A d4 of 1: nothing but the draw. */
    duel(&a, &t);
    e = cok_character_add_effect(t, 0x1c, 0, 0x62, false);
    game.effects.rolls.amount16 = 300;
    game.effects.rolls.pending = 0x6f;
    game.vm.seed = small;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 300 && game.effects.rolls.pending == 0x6f && e->value == 0x62);
    CHECK(!LOGGED("lost an image") && game.vm.seed == after_draws(small, 1, 4));
    /* The last image: value 0x22 (one image) at a d2 of 2 goes, the node with it. */
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x1c, 0, 0x22, false) != NULL);
    game.vm.seed = seed_showing(2, 2);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x1c) == NULL && LOGGED("lost an image"));
    /* The images flag and the spell: (flag, spell, lost). */
    static const struct { uint8_t images, spell; bool lost; } flagged[] = {
        {1, 0x01, true}, {1, 0x0f, false}, {1, 0, false}, {0, 0x0f, true},
    };
    for (size_t k = 0; k < sizeof flagged / sizeof *flagged; ++k) {
        duel(&a, &t);
        e = cok_character_add_effect(t, 0x1c, 0, 0x62, false);
        game.effects.rolls.images = flagged[k].images;
        game.effects.rolls.spell = flagged[k].spell;
        game.effects.rolls.amount16 = 300;
        game.vm.seed = big;
        CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
        if (flagged[k].lost) CHECK(e->value == 0x42 && game.effects.rolls.amount16 == 0 && game.vm.seed == want);
        else CHECK(e->value == 0x62 && game.effects.rolls.amount16 == 300 && game.vm.seed == after_draws(big, 1, 4));
        game.effects.rolls.images = 0;
        game.effects.rolls.spell = 0;
    }
    /* Outside battle (mode 4): nothing, no draw. */
    duel(&a, &t);
    e = cok_character_add_effect(t, 0x1c, 0, 0x62, false);
    game.vm.mode = 4;
    game.effects.rolls.amount16 = 300;
    game.vm.seed = big;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(e->value == 0x62 && game.effects.rolls.amount16 == 300 && game.vm.seed == big);
    game.vm.mode = 5;
    /* Removed (flag 1): 0x1c, 0x31 and 0x29 are applied_only: no draw, no text, the rolls kept (0x29 run with no member
     * selected would stop). */
    static const uint8_t removed[] = {0x1c, 0x31, 0x29};
    for (size_t k = 0; k < sizeof removed / sizeof *removed; ++k) {
        duel(&a, &t);
        game.vm.character = NULL;
        e = cok_character_add_effect(t, removed[k], 0, 0x62, true);
        game.effects.rolls.amount16 = 300;
        game.effects.rolls.attack_roll = 10;
        game.vm.seed = big;
        CHECK(e != NULL && cok_effects_remove(&game.effects, t, e, removed[k]) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == 300 && game.effects.rolls.attack_roll == 10 && game.vm.seed == big);
        CHECK(!LOGGED("lost an image"));
    }
    /* A terrible presence (0x64, effect.c's h_presence) sets the images flag across its walk (dqk 78e4:14d7, 1584): its
     * add's event 9 on a Mirror Image holder draws the d4 and, with no spell, keeps the image; the terror is added. */
    duel(&a, &t);
    e = cok_character_add_effect(a, 0x1c, 0, 0x62, false);
    CHECK(e != NULL && cok_character_add_effect(t, 0x64, 0, 0, false) != NULL);
    game.effects.rolls.images = 0;
    game.effects.rolls.spell = 0;
    game.vm.seed = big;
    CHECK(cok_effects_run(&game.effects, t, 0x64, NULL) && game.vm.status == COK_ECL_OK);
    CHECK(e->value == 0x62 && !LOGGED("lost an image") && cok_character_find_effect(a, 0x78) != NULL);
    CHECK(game.effects.rolls.images == 0);
    /* No node: the port stops, cited. */
    CHECK(!cok_effects_run(&game.effects, t, 0x1c, NULL) && strstr(game.effects.error, "no effect") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.effects.failed = false;
    game.effects.error[0] = '\0';
    game.vm.character = NULL;
    battle_clear();
}

/* 78e4:06e8 (0x27, haste; ev 0x12; applied_only): the first run (bit 5 clear) gives 0x20, "ages", the age up a year and the
 * aging asked for; every run doubles the movement and the rate. A removal does nothing. */
static void test_effects3_haste(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    const cok_character_layout *L = R->character;
    cok_field_set16(L, t->record, COK_FIELD_AGE, 40);
    cok_effect *e = cok_character_add_effect(t, 0x27, 0, 0, false);
    CHECK(e != NULL);
    game.effects.aging = false;
    game.effects.rolls.rate = 3;
    game.effects.rolls.movement = 5;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x12) && game.vm.status == COK_ECL_OK);
    CHECK(e->value == 0x20 && LOGGED("ages") && cok_field_u16(L, t->record, COK_FIELD_AGE) == 41 && game.effects.aging);
    CHECK(game.effects.rolls.rate == 6 && game.effects.rolls.movement == 10);
    /* Again: the value's bit 5 is set: no text, no year, the rates doubled once more. */
    log_text[0] = '\0';
    game.effects.aging = false;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x12) && game.vm.status == COK_ECL_OK);
    CHECK(e->value == 0x20 && !LOGGED("ages") && cok_field_u16(L, t->record, COK_FIELD_AGE) == 41 && !game.effects.aging);
    CHECK(game.effects.rolls.rate == 12 && game.effects.rolls.movement == 20);
    /* Removed (flag 1): applied_only, nothing. */
    e = cok_character_add_effect(t, 0x27, 0, 0x20, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, t, e, 0x27) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.rate == 12 && game.effects.rolls.movement == 20 && cok_field_u16(L, t->record, COK_FIELD_AGE) == 41);
    battle_clear();
}

/* 78e4:0877 (0x2a, slow; ev 0x12; applied_only): the movement and the rate halved, unless the holder holds effect 0x96
 * (177e:1734): then nothing. A removal does nothing. */
static void test_effects3_slow(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x2a, 0, 0, false) != NULL);
    game.effects.rolls.rate = 6;
    game.effects.rolls.movement = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x12) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.rate == 3 && game.effects.rolls.movement == 5);
    /* Removed (flag 1), 0x96 not held: applied_only, nothing. */
    cok_effect *e = cok_character_add_effect(t, 0x2a, 0, 0, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, t, e, 0x2a) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.rate == 3 && game.effects.rolls.movement == 5);
    CHECK(cok_character_add_effect(t, 0x96, 0, 0, false) != NULL);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x12) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.rate == 3 && game.effects.rolls.movement == 5);
    e = cok_character_add_effect(t, 0x2a, 0, 0, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, t, e, 0x2a) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.rate == 3 && game.effects.rolls.movement == 5);
    battle_clear();
}

/* 78e4:09d3 (0x31, prayer; ev 0x0a and 0x0c; applied_only): the side in bit 7 of the value against the holder's side word:
 * equal, the attack roll and the save 1 better; else both 1 worse. Bit 4 is not the side (value 0x85 is side 1). */
static void test_effects3_prayer(void)
{
    game.vm.mode = 5; /* the battle */
    static const struct { unsigned side; uint8_t value; int change; } cases[] = {
        {1, 0x85, 1}, {0, 0x85, -1}, {0, 0x05, 1}, {1, 0x05, -1},
    };
    static const uint8_t events[] = {0x0a, 0x0c};
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k)
        for (size_t v = 0; v < sizeof events / sizeof *events; ++v) {
            cok_character *a, *t;
            duel(&a, &t);
            set_side(t, cases[k].side);
            CHECK(cok_character_add_effect(t, 0x31, 0, cases[k].value, false) != NULL);
            game.effects.rolls.attack_roll = 10;
            game.effects.rolls.save_roll = 10;
            CHECK(cok_effects_dispatch(&game.effects, t, events[v]) && game.vm.status == COK_ECL_OK);
            CHECK(game.effects.rolls.attack_roll == 10 + cases[k].change && game.effects.rolls.save_roll == 10 + cases[k].change);
        }
    battle_clear();
}

/* 78e4:0832 (0x29, Protection from Normal Missiles; ev 5; applied_only): the selected member's missile item (07d4) with no
 * bonus (+0x30 byte 0) avoids a blow from more than a square off: "Avoids it", the damage 0, the attack roll 0xff, one hit
 * less, one d100 drawn. A bonus of 1, an adjacent attacker, or no readied weapon: nothing, no draw. */
static void test_effects3_missiles(void)
{
    game.vm.mode = 5; /* the battle */
    game.effects.in_battle = true;
    static const struct { int8_t tx; uint8_t bonus, weapon; bool avoided; } cases[] = {
        {7, 0, 1, true}, {7, 1, 1, false}, {6, 0, 1, false}, {7, 0, 0, false},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_character *a, *t;
        duel_at(&a, &t, cases[k].tx, 5);
        uint8_t axe[COK_ITEM_SIZE] = {0};
        axe[0x28] = 3; /* a thrown axe: its ammunition is the weapon itself */
        axe[0x30] = cases[k].bonus;
        CHECK(cok_character_insert_item(a, 0, axe));
        a->slots[0] = cases[k].weapon;
        CHECK(cok_character_add_effect(t, 0x29, 0, 0, false) != NULL);
        game.vm.character = a->record;
        game.effects.rolls.amount16 = 9;
        game.effects.rolls.amount = 9;
        game.effects.rolls.attack_roll = 10;
        game.effects.rolls.hits[0] = 2;
        game.vm.seed = 1234;
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        if (cases[k].avoided) {
            CHECK(LOGGED("Avoids it") && game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0);
            CHECK(game.effects.rolls.attack_roll == 0xff && game.effects.rolls.hits[0] == 1);
            uint32_t want = 1234; /* the d100, then the say's wait (one random(1000)) */
            (void)cok_dice(&want, 1, 100);
            cok_tp_random(&want, 1000);
            CHECK(game.vm.seed == want);
        } else {
            CHECK(!LOGGED("Avoids it") && game.effects.rolls.amount16 == 9 && game.effects.rolls.attack_roll == 10);
            CHECK(game.effects.rolls.hits[0] == 2 && game.vm.seed == 1234);
        }
        game.vm.character = NULL;
    }
    /* A bow (its type's flags 9: arrows, slot 11): 07d4 takes the arrows, so the arrows' bonus decides, not the bow's. */
    uint8_t row[16];
    memcpy(row, game.item_types.type[3], sizeof row);
    game.item_types.type[3][14] = 9;
    static const struct { uint8_t bow, arrows; bool avoided; } shot[] = {{1, 0, true}, {0, 1, false}};
    for (size_t k = 0; k < sizeof shot / sizeof *shot; ++k) {
        cok_character *a, *t;
        duel_at(&a, &t, 7, 5);
        uint8_t bow[COK_ITEM_SIZE] = {0}, arrows[COK_ITEM_SIZE] = {0};
        bow[0x28] = 3;
        bow[0x30] = shot[k].bow;
        arrows[0x30] = shot[k].arrows;
        CHECK(cok_character_insert_item(a, 0, bow) && cok_character_insert_item(a, 1, arrows));
        a->slots[0] = 1;
        a->slots[11] = 2;
        CHECK(cok_character_add_effect(t, 0x29, 0, 0, false) != NULL);
        game.vm.character = a->record;
        game.effects.rolls.amount16 = 9;
        game.effects.rolls.attack_roll = 10;
        game.vm.seed = 1234;
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(LOGGED("Avoids it") == shot[k].avoided && (game.effects.rolls.attack_roll == 0xff) == shot[k].avoided);
        game.vm.character = NULL;
    }
    memcpy(game.item_types.type[3], row, sizeof row);
    game.effects.in_battle = false;
    battle_clear();
}

/* 78e4:0acf (0x38, add invisibility; ev 8; not applied_only): event 8 adds 0x19 for a minute, value 0x0c, flag 0. Removed
 * in battle (mode 5) it takes the first 0x19; removed outside battle nothing goes. */
static void test_effects3_add_invisible(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x38, 0, 0, false) != NULL);
    CHECK(cok_effects_dispatch(&game.effects, t, 8) && game.vm.status == COK_ECL_OK);
    cok_effect *inv = cok_character_find_effect(t, 0x19);
    CHECK(inv != NULL && inv->duration == 1 && inv->value == 0x0c && !inv->on_remove);
    /* A second 0x19 after it: the removal takes the first, the later stays. */
    CHECK(cok_character_add_effect(t, 0x19, 1, 0x55, false) != NULL);
    cok_effect *gone = cok_character_add_effect(t, 0x38, 0, 0, true);
    CHECK(gone != NULL && cok_effects_remove(&game.effects, t, gone, 0x38) && game.vm.status == COK_ECL_OK);
    cok_effect *left = cok_character_find_effect(t, 0x19);
    CHECK(left != NULL && left->value == 0x55 && left != inv);
    /* Outside battle, nothing is removed. */
    game.vm.mode = 4;
    gone = cok_character_add_effect(t, 0x38, 0, 0, true);
    CHECK(gone != NULL && cok_effects_remove(&game.effects, t, gone, 0x38) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x19) == left);
    game.vm.mode = 5;
    battle_clear();
}

/* effects-3's add_raw stop (the effects' pool, effect.c's add): with the pool full, 0x19 is not added: the port stops,
 * cited as effect.c's (dqk 19c2). */
static void test_effects3_pool(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    unsigned n = 0;
    for (size_t i = 0; i < game.party.count; ++i)
        for (const cok_effect *e = game.party.members[i]->effects; e != NULL; e = e->next) ++n;
    for (; n + 1 < R->effects.pool_size; ++n) CHECK(cok_character_add_effect(t, 0x01, 0, 0, false) != NULL);
    /* One node short of full: the add is made (the pool then full). */
    CHECK(cok_effects_run(&game.effects, t, 0x38, NULL) && cok_character_find_effect(t, 0x19) != NULL);
    CHECK(!cok_effects_run(&game.effects, a, 0x38, NULL));
    CHECK(strstr(game.effects.error, "effect 0x19") != NULL && strstr(game.effects.error, "pool is full") != NULL &&
          strstr(game.effects.error, "19c2") != NULL);
    CHECK(cok_character_find_effect(a, 0x19) == NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.effects.failed = false;
    game.effects.error[0] = '\0';
    battle_clear();
}

/* part 35a (dqk-undead-a): the undead against spells and saves, 78e4:148c (0x62), 24a1 (0x8a), 24c8 (0x8d), 24dd (0x8e),
 * 2e53 (0x9e), 24ea (0x8f) and 2117 (0x7e). The rolls reset after each (set_rolls, the pending effect and the save's type). */
static void undead_a_reset(void)
{
    set_rolls(0, 0, 0);
    game.effects.rolls.pending = 0;
    game.effects.rolls.save_type = 0;
    game.effects.rolls.save_made = 0;
}

/* 0x62 (78e4:148c, the ZOMBIE's and WRAITH's cold; ev 6; applied_only): 00f7(2) inline: damage with the cold bit (type & 2)
 * is cancelled (00a1(0): the word, its byte and the pending effect, whatever it is); fire, magic and type 0 alone keep it.
 * The word is zeroed, not its byte alone (300 is 0x2c in the byte). Event 9 does not run it (event 6's list only), and a
 * removed node of flag 1 changes nothing (the routine's [bp+0xe] test). */
static void test_undead_a_cold(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x62, 0, 0xff, false) != NULL);
    static const struct { uint8_t type; bool cancelled; } cases[] = {
        {0x02, true}, {0x03, true}, {0x0a, true}, {0x3e, true}, {0x01, false}, {0x08, false}, {0x3d, false}, {0x00, false},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        set_rolls(300, cases[i].type, 10);
        game.effects.rolls.pending = 0x6f;
        CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
        if (cases[i].cancelled)
            CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && game.effects.rolls.pending == 0);
        else
            CHECK(game.effects.rolls.amount16 == 300 && game.effects.rolls.amount == (uint8_t)300 &&
                  game.effects.rolls.pending == 0x6f);
        CHECK(game.effects.rolls.save_roll == 10);
    }
    /* A negative word of cold is zeroed too (no sign test). */
    set_rolls(-5, 2, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 0);
    /* Not on event 9's list. */
    set_rolls(300, 2, 10);
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.effects.rolls.amount16 == 300 && game.effects.rolls.pending == 0x6f);
    /* applied_only: a node of flag 1 removed in the cold changes nothing. */
    cok_effect *e = cok_character_add_effect(t, 0x62, 0, 0xff, true);
    CHECK(e != NULL);
    set_rolls(300, 2, 10);
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_remove(&game.effects, t, e, 0x62) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 300 && game.effects.rolls.pending == 0x6f && cok_character_find_effect(t, 0x62) != NULL);
    undead_a_reset();
    battle_clear();
}

/* 0x8a (24a1: 00a1(0x23), the confusion), 0x8e (24dd) and 0x9e (2e53, the ZOMBIE's: both 00a1(0x34), the hold) and 0x8d (24c8,
 * the ZOMBIE's: 00a1(0x0b), then 00a1(0x35): the charm and the sleep), all on event 9: a pending effect of the id is cancelled
 * with the damage word, any other is kept, and none (pending 0) keeps the damage (00a1 of an id is not 00a1(0)). Not on
 * event 6's list. None tests [bp+0xe]: a removed node of flag 1 runs it (not applied_only). */
static void test_undead_a_cancels(void)
{
    static const struct { uint8_t id, cancels[2]; } rows[] = {
        {0x8a, {0x23, 0}}, {0x8e, {0x34, 0}}, {0x9e, {0x34, 0}}, {0x8d, {0x0b, 0x35}},
    };
    static const uint8_t pendings[] = {0x0b, 0x23, 0x34, 0x35, 0x37, 0x6f, 0};
    game.vm.mode = 5; /* the battle */
    for (size_t k = 0; k < sizeof rows / sizeof *rows; ++k) {
        cok_character *a, *t;
        duel(&a, &t);
        CHECK(cok_character_add_effect(t, rows[k].id, 0, 0xff, false) != NULL);
        for (size_t i = 0; i < sizeof pendings / sizeof *pendings; ++i) {
            uint8_t p = pendings[i];
            bool cancelled = p != 0 && (p == rows[k].cancels[0] || p == rows[k].cancels[1]);
            set_rolls(300, 0, 10);
            game.effects.rolls.pending = p;
            CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.vm.status == COK_ECL_OK);
            CHECK(game.effects.rolls.amount16 == (cancelled ? 0 : 300) &&
                  game.effects.rolls.amount == (cancelled ? 0 : (uint8_t)300) &&
                  game.effects.rolls.pending == (cancelled ? 0 : p) && game.effects.rolls.save_roll == 10);
        }
        set_rolls(300, 0, 10);
        game.effects.rolls.pending = rows[k].cancels[0];
        CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.amount16 == 300 &&
              game.effects.rolls.pending == rows[k].cancels[0]);
        cok_effect *e = cok_character_add_effect(t, rows[k].id, 0, 0xff, true);
        CHECK(e != NULL);
        set_rolls(300, 0, 10);
        game.effects.rolls.pending = rows[k].cancels[0];
        CHECK(cok_effects_remove(&game.effects, t, e, rows[k].id) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.pending == 0);
        battle_clear();
    }
    undead_a_reset();
}

/* 0x8f (24ea, the ZOMBIE's and SPECTRAL MINION's; ev 9 and 0x0c): 00a1(0x37) and 00a1(0x34), the poison and the hold; then
 * while the save's type word (DS:c2eb, rolls.save_type) is 0 the save roll is 0x64, at either event: at event 9 the type is
 * the last save's (148f:1886 writes it only past a natural 1 or 20). Through the save (148f:1886): a type 0 save against a
 * throw of 21 is made on a d20 of 2 (roll 0x64, the bonus overwritten); a type 4 one is not; a natural 1 still fails and a
 * natural 20 makes it without the event (roll 20, type left). A removed node of flag 1 runs it (not applied_only). */
static void test_undead_a_poison(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x8f, 0, 0xff, false) != NULL);
    static const uint8_t pendings[] = {0x37, 0x34, 0x0b, 0x23, 0x35, 0x6f, 0};
    for (size_t i = 0; i < sizeof pendings / sizeof *pendings; ++i) {
        uint8_t p = pendings[i];
        bool cancelled = p == 0x37 || p == 0x34;
        set_rolls(300, 0, 10);
        game.effects.rolls.pending = p;
        game.effects.rolls.save_type = 4;
        CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == (cancelled ? 0 : 300) && game.effects.rolls.pending == (cancelled ? 0 : p) &&
              game.effects.rolls.save_roll == 10);
    }
    /* The stale type 0 at event 9: the roll is 0x64, the damage and pending effect kept. */
    set_rolls(300, 0, 10);
    game.effects.rolls.pending = 0x6f;
    game.effects.rolls.save_type = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.effects.rolls.save_roll == 0x64 &&
          game.effects.rolls.amount16 == 300 && game.effects.rolls.pending == 0x6f);
    /* Event 0x0c by type: 0 alone. */
    for (uint8_t type = 0; type <= 4; ++type) {
        set_rolls(0, 0, 7);
        game.effects.rolls.save_type = type;
        CHECK(cok_effects_dispatch(&game.effects, t, 0x0c) && game.effects.rolls.save_roll == (type == 0 ? 0x64 : 7));
    }
    /* Not on event 6's list. */
    set_rolls(300, 0, 10);
    game.effects.rolls.pending = 0x34;
    game.effects.rolls.save_type = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.pending == 0x34 && game.effects.rolls.save_roll == 10);
    /* The save: throws of 21, a save bonus of 3 (+0xcb). */
    for (uint8_t type = 0; type <= 4; ++type) cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, type, 21);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 3);
    bool made = false;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 2});
    CHECK(queen_save(&game, t, 0, 0, &made) && made && game.effects.rolls.save_roll == 0x64 && game.effects.rolls.save_type == 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 2});
    CHECK(queen_save(&game, t, 4, 0, &made) && !made && game.effects.rolls.save_roll == 5 && game.effects.rolls.save_type == 4);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(queen_save(&game, t, 0, 0, &made) && !made && game.effects.rolls.save_roll == 1 && game.effects.rolls.save_type == 4);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    CHECK(queen_save(&game, t, 0, 0, &made) && made && game.effects.rolls.save_roll == 20 && game.effects.rolls.save_type == 4);
    /* Removed with flag 1: it runs (the hold cancelled, the stale type 4 leaves the roll). */
    cok_effect *e = cok_character_add_effect(t, 0x8f, 0, 0xff, true);
    CHECK(e != NULL);
    set_rolls(300, 0, 10);
    game.effects.rolls.pending = 0x34;
    CHECK(cok_effects_remove(&game.effects, t, e, 0x8f) && game.effects.rolls.pending == 0 && game.effects.rolls.amount16 == 0 &&
          game.effects.rolls.save_roll == 10);
    undead_a_reset();
    battle_clear();
}

/* 0x7e (2117, the SPECTRAL MINION's; ev 0x0c): damage with bit 0x10 of its type (the byte at DS:bebd) makes the save roll
 * 0x14, whatever it was: through the save, a throw of 20 is made on a d20 of 2, and a d20 of 19 with a bonus of 3 (22) fails a
 * throw of 21 that it makes without the bit (the roll can go down). Natural 1s and 20s run no event. Not on events 6 and 9.
 * On event 0x0c's list 0x7e runs before 0x8f: a holder of both at a type 0 save rolls 0x64, at type 2 0x14. A removed node of
 * flag 1 runs it (not applied_only). (0x8b's immunity on the real row is test_band_d3_gaze's.) */
static void test_undead_a_save_20(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x7e, 0, 0xff, false) != NULL);
    static const struct { uint8_t type; bool twenty; } cases[] = {
        {0x10, true}, {0x18, true}, {0x1f, true}, {0xff, true}, {0x08, false}, {0xef, false}, {0x00, false}, {0x20, false},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        set_rolls(0, cases[i].type, 7);
        game.effects.rolls.save_type = 4;
        CHECK(cok_effects_dispatch(&game.effects, t, 0x0c) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.save_roll == (cases[i].twenty ? 0x14 : 7));
    }
    set_rolls(0, 0x10, 7);
    CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.effects.rolls.save_roll == 7);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.save_roll == 7);
    /* The save, type 4. */
    bool made = false;
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 20);
    set_rolls(0, 0x10, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 2});
    CHECK(queen_save(&game, t, 4, 0, &made) && made && game.effects.rolls.save_roll == 0x14);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 3);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 19, 19});
    CHECK(queen_save(&game, t, 4, 0, &made) && !made && game.effects.rolls.save_roll == 0x14);
    set_rolls(0, 0x08, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 19, 19});
    CHECK(queen_save(&game, t, 4, 0, &made) && made && game.effects.rolls.save_roll == 22);
    set_rolls(0, 0x10, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(queen_save(&game, t, 4, 0, &made) && !made && game.effects.rolls.save_roll == 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    CHECK(queen_save(&game, t, 4, 0, &made) && made && game.effects.rolls.save_roll == 20);
    /* With 0x8f too (the SPECTRAL MINION's pair): 0x7e's 0x14, then 0x8f's 0x64 at a type 0 save. */
    CHECK(cok_character_add_effect(t, 0x8f, 0, 0xff, false) != NULL);
    set_rolls(0, 0x10, 7);
    game.effects.rolls.save_type = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0c) && game.effects.rolls.save_roll == 0x64);
    set_rolls(0, 0x10, 7);
    game.effects.rolls.save_type = 2;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0c) && game.effects.rolls.save_roll == 0x14);
    /* Removed with flag 1: it runs. */
    cok_effect *e = cok_character_add_effect(t, 0x7e, 0, 0xff, true);
    CHECK(e != NULL);
    set_rolls(0, 0x10, 7);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x7e) && game.effects.rolls.save_roll == 0x14);
    undead_a_reset();
    battle_clear();
}

/* c1: the holds and charms (queen_band_c.c: 849a:1e0d, and 7fd8's 06e9, 2fd4, 2396, 23c5, 022a, 2b3a, 0813). A hold
 * takes one roll of the d20 per target (the last listed first; a missile from the caster before each target but the
 * first handled, whose waits draw too), so a single target's roll is the first d20 of the seed, and a second target's
 * is only seen in its outcome where it is the last listed. A save of 10 is made by a roll of 10 or more, a save of 21 by a
 * natural 20 only. */
static cok_character *hold_target(char name, int8_t x, int8_t y, uint8_t save)
{
    cok_character *t = record(name, 1, 0);
    place(t, x, y);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, save);
    return t;
}

/* The caster for a hold or charm: a battle's caster at 5, 5, selected (vm.character), with the icon of the missile (slot
 * 0x13). */
static cok_character *holds_caster(void)
{
    battle_clear();
    cok_character *a = record('A', 0, 0);
    place(a, 5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SAVING_THROW, 4, 10);
    game.vm.character = a->record;
    game.vm.mode = 5;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x13));
    return a;
}

static void set_targets(cok_character *a, uint8_t spell, cok_character *const *list, unsigned n)
{
    game.vm.character = a->record;
    for (unsigned i = 0; i < n; ++i) game.spell_targets[i + 1] = list[i];
    game.spell_target_count = (uint8_t)n;
    game.effects.rolls.spell = spell;
}

static bool c1_run(uint8_t spell)
{
    queen_spell_fn *handler = queen_spell_handler(spell);
    return handler != NULL && handler(&game) && game.vm.status == COK_ECL_OK;
}

static unsigned count_of(const char *text)
{
    unsigned n = 0;
    for (const char *p = log_text; (p = strstr(p, text)) != NULL; p += strlen(text)) ++n;
    return n;
}

/* The effect a spell's hold adds (0x5e, 0x17 and 0x31: 0x34; Hold Animal and Hold Person are the same). */
static cok_effect *held(const cok_character *t)
{
    return cok_character_find_effect(t, 0x34);
}

/* 849a:1e0d's order and missiles: the last listed target is handled first and gets no missile. Three targets under 0x17 with
 * the last one of race 7 (forced saved, whatever its roll): "is Unaffected" comes before the first missile, and the two
 * others each take one (two "sound: 3"), with their rolls (a save of 21: only a natural 20 saves them). Mutants: a missile
 * for every target (three "sound: 3"); the first listed handled first (its missile before the "is Unaffected"). */
static void test_band_c1_order(void)
{
    cok_character *a = holds_caster(), *t, *u, *v;
    t = hold_target('T', 6, 5, 21);
    u = hold_target('U', 7, 5, 21);
    v = hold_target('V', 8, 5, 21);
    cok_combat_set_field_word(R, v->record, COK_FIELD_RACE, 7);
    cok_character *list[3] = {t, u, v};
    set_targets(a, 0x17, list, 3);
    game.vm.seed = 1;
    CHECK(c1_run(0x17));
    CHECK(count_of("sound: 3;") == 2);
    CHECK(LOGGED("is Unaffected"));
    CHECK(strstr(log_text, "is Unaffected") < strstr(log_text, "sound: 3;"));
    CHECK(held(v) == NULL && held(u) != NULL && held(t) != NULL);
    battle_clear();
}

/* The one-target save: a single target is the first handled and roll the first d20 (no missile before it). Hold Person
 * 0x17 takes a bonus of 0xfe (-2) and 0x31 one of 0xfd (-3): a roll of 12 saves against 10 under 0x17 only. */
static void test_band_c1_bonus(void)
{
    cok_character *a, *t;
    for (unsigned k = 0; k < 2; ++k) {
        uint8_t spell = k == 0 ? 0x17 : 0x31;
        a = holds_caster();
        t = hold_target('T', 6, 5, 10);
        set_targets(a, spell, (cok_character *[]){t}, 1);
        uint32_t seed = seed_from(1, (const unsigned[]){20, 12, 12});
        game.vm.seed = seed;
        CHECK(c1_run(spell));
        CHECK((held(t) == NULL) == (k == 0)); /* saved under 0x17 (12 - 2 = 10), not under 0x31 (12 - 3 = 9) */
        CHECK((LOGGED("is Unaffected")) == (k == 0));
        battle_clear();
    }
    /* The bonus per count: the last listed target is the first handled, so its roll is the seed's first d20. A roll of 10
     * under Hold Person (0x17) with two targets is 9 (bonus 0xff): held; with three it is 10 (bonus 0): saved. */
    for (unsigned n = 2; n <= 3; ++n) {
        a = holds_caster();
        cok_character *ts[3];
        for (unsigned i = 0; i < n; ++i) ts[i] = hold_target((char)('T' + i), (int8_t)(6 + i), 5, 10);
        set_targets(a, 0x17, ts, n);
        game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
        CHECK(c1_run(0x17));
        CHECK((held(ts[n - 1]) == NULL) == (n == 3));
        battle_clear();
    }
    /* Five or more: the bonus is a local never written (06e9): undefined, the run stopped. */
    a = holds_caster();
    cok_character *ts[5];
    for (unsigned i = 0; i < 5; ++i) ts[i] = hold_target((char)('T' + i), (int8_t)(6 + i), 5, 10);
    set_targets(a, 0x17, ts, 5);
    CHECK(!c1_run(0x17) && game.vm.status == COK_ECL_UNDEFINED);
    battle_clear();
}

/* The race 7 forces the Hold Person's saves (0x17) but not Hold Monsters' (0x5e); a roll of 2 fails any save of 10 but a
 * forced one. An animal (flag 0x40) is not forced under Hold Animal (0x6c), and its roll of 12 less 4 (0xfc) fails 10. */
static void test_band_c1_forced(void)
{
    cok_character *a = holds_caster(), *t;
    t = hold_target('T', 6, 5, 10);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 7);
    set_targets(a, 0x17, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 2});
    CHECK(c1_run(0x17) && held(t) == NULL && LOGGED("is Unaffected"));
    battle_clear();

    /* Hold Person's other id (0x31) forces the race 7 too: 12 - 3 = 9 would hold it. */
    a = holds_caster();
    t = hold_target('T', 6, 5, 10);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 7);
    set_targets(a, 0x31, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    CHECK(c1_run(0x31) && held(t) == NULL && LOGGED("is Unaffected"));
    battle_clear();

    a = holds_caster();
    t = hold_target('T', 6, 5, 10);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 7);
    set_targets(a, 0x5e, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    CHECK(c1_run(0x5e) && held(t) != NULL); /* 12 - 3 (one target's 0xfd) = 9 < 10: held, race 7 or not */
    battle_clear();

    a = holds_caster();
    t = hold_target('T', 6, 5, 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 0x40); /* an animal: not forced */
    set_targets(a, 0x6c, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    CHECK(c1_run(0x6c) && held(t) != NULL); /* 12 - 4 = 8 < 10: not saved, held (bonus 0 would save it) */
    battle_clear();
}

/* A creature without flag 0x40 is forced under Hold Animal (0x6c): saved outright, though its roll of 12 less 4 (0xfc) fails
 * 10. (A roll of 2 would not show it: 2 + 0xfc wraps to 0xfe as a byte, 148f:1923, and saves.) Then Hold Animal's bonus by
 * the count on animals (2: 0xfe, 3: 0xff, 4: 0): the last listed target's roll (the seed's first d20) at the bonus's
 * threshold saves it and one below holds it. */
static void test_band_c1_animal_forced(void)
{
    cok_character *a = holds_caster(), *t = hold_target('T', 6, 5, 10);
    set_targets(a, 0x6c, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    CHECK(c1_run(0x6c) && held(t) == NULL && LOGGED("is Unaffected"));
    battle_clear();

    for (unsigned n = 2; n <= 4; ++n)
        for (unsigned below = 0; below < 2; ++below) {
            unsigned roll = 10 + (4 - n) - below; /* 10 less the bonus (2, 1, 0), less one */
            a = holds_caster();
            cok_character *ts[4];
            for (unsigned i = 0; i < n; ++i) {
                ts[i] = hold_target((char)('T' + i), (int8_t)(6 + i), 5, 10);
                cok_field_set8_at(R->character, ts[i]->record, COK_FIELD_CREATURE_FLAGS, 0, 0x40);
            }
            set_targets(a, 0x6c, ts, n);
            game.vm.seed = seed_from(1, (const unsigned[]){20, roll, roll});
            CHECK(c1_run(0x6c));
            CHECK((held(ts[n - 1]) != NULL) == (below == 1));
            battle_clear();
        }
}

/* A holder of effect 0x96 saves against the holds (849a:1e0d's test: 0x17, 0x31 and 0x5e), whatever its roll; not against
 * Hold Animal (0x6c, on an animal). A save of 21 and a roll of 5 to 19 hold it unforced (no byte wrap: 5 - 4 is 1). */
static void test_band_c1_effect_96(void)
{
    static const uint8_t spells[4] = {0x17, 0x31, 0x5e, 0x6c};
    for (unsigned k = 0; k < 4; ++k) {
        cok_character *a = holds_caster(), *t = hold_target('T', 6, 5, 21);
        if (spells[k] == 0x6c) cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 0x40);
        CHECK(cok_character_add_effect(t, 0x96, 0, 0, false) != NULL);
        set_targets(a, spells[k], (cok_character *[]){t}, 1);
        game.vm.seed = seed_from(1, (const unsigned[]){20, 5, 19});
        CHECK(c1_run(spells[k]));
        CHECK((held(t) == NULL) == (spells[k] != 0x6c));
        battle_clear();
    }
}

/* 7fd8:2396 (Faerie Fire 0x4f): the last listed target is "is Unaffected" with no roll, though the first d20 of the seed (2
 * to 19) would not save it against 21; the first target takes its roll and, not saved, the AC effect 0x47 ("is highlighted").
 * Mutant: the last listed rolled (it gets the effect). */
static void test_band_c1_faerie_last(void)
{
    cok_character *a = holds_caster(), *t, *u;
    t = hold_target('T', 6, 5, 21);
    u = hold_target('U', 7, 5, 21);
    cok_character *list[2] = {t, u};
    set_targets(a, 0x4f, list, 2);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    CHECK(c1_run(0x4f));
    CHECK(LOGGED("is Unaffected") && cok_character_find_effect(u, 0x47) == NULL);
    CHECK(cok_character_find_effect(t, 0x47) != NULL && LOGGED("is highlighted"));
    battle_clear();
}

/* 0x51 (Charm Monsters): the last listed "is Unaffected" with no roll (as 0x4f); the first handled takes its roll, and the
 * value is the caster level with the caster's side in bit 7 and on remove. Charm's run (0x0b) gives the held NPC 0xb3 and
 * the computer's 1. */
static void test_band_c1_charm_monsters(void)
{
    cok_character *a = holds_caster(), *t, *u;
    set_class(a, 5, 5);
    t = hold_target('T', 6, 5, 21);
    u = hold_target('U', 7, 5, 21);
    cok_character *list[2] = {t, u};
    set_targets(a, 0x51, list, 2);
    uint8_t lv = 0;
    CHECK(queen_spell_level(&game, 0x51, true, &lv) && lv == 5);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    CHECK(c1_run(0x51));
    CHECK(LOGGED("is Unaffected") && cok_character_find_effect(u, 0x0b) == NULL);
    cok_effect *e = cok_character_find_effect(t, 0x0b);
    CHECK(e != NULL && (e->value & 0x1f) == lv && e->on_remove && npc_of(t) == 0xb3 && computer(t) == 1);
    CHECK(LOGGED("is charmed"));
    battle_clear();

    /* The caster's side (+0x66 1) in bit 7 of the holds' value: side 1 after the run. */
    a = holds_caster();
    set_class(a, 5, 5);
    cok_combat_set_field_word(R, a->record, COK_FIELD_HOSTILE, 1);
    t = hold_target('T', 6, 5, 21);
    u = hold_target('U', 7, 5, 21);
    cok_character *list2[2] = {t, u};
    set_targets(a, 0x51, list2, 2);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    CHECK(c1_run(0x51));
    e = cok_character_find_effect(t, 0x0b);
    CHECK(e != NULL && (e->value & 0x80) != 0 && side_of(t) == 1);
    battle_clear();
}

/* 7fd8:022a (Charm Person 0x0a): race 7 with no flag 2, or a size above 1, is "is unaffected" (lower case) and no charm;
 * else the charm: value the caster level (5, the caster's side 0), on remove, the 0x0b run (NPC 0xb3, computer 1). The
 * roll is the first d20 of the seed (the apply's single target, no waits before it). */
static void test_band_c1_charm_person(void)
{
    cok_character *a = holds_caster(), *t;
    set_class(a, 5, 5);
    t = hold_target('T', 6, 5, 21);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 7);
    set_targets(a, 0x0a, (cok_character *[]){t}, 1);
    uint32_t before = game.vm.seed;
    CHECK(c1_run(0x0a) && LOGGED("is unaffected") && cok_character_find_effect(t, 0x0b) == NULL);
    cok_tp_random(&before, 1000); /* the say's wait (the speed's 10 ms): one random(1000) */
    CHECK(game.vm.seed == before);
    battle_clear();

    /* Race 8 with no flag 2: not refused (the test is race 7 alone, not 2b3a's 7 or more). */
    a = holds_caster();
    set_class(a, 5, 5);
    t = hold_target('T', 6, 5, 21);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 8);
    set_targets(a, 0x0a, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    CHECK(c1_run(0x0a) && !LOGGED("is unaffected") && cok_character_find_effect(t, 0x0b) != NULL);
    battle_clear();

    a = holds_caster();
    set_class(a, 5, 5);
    t = hold_target('T', 6, 5, 21);
    cok_field_set8(R->character, t->record, COK_FIELD_SIZE, 2);
    set_targets(a, 0x0a, (cok_character *[]){t}, 1);
    CHECK(c1_run(0x0a) && LOGGED("is unaffected") && cok_character_find_effect(t, 0x0b) == NULL);
    battle_clear();

    /* Race 7 with flag 2 (a creature of the flag): charmed, its roll of 2 not a save. */
    a = holds_caster();
    set_class(a, 5, 5);
    t = hold_target('T', 6, 5, 21);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 7);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 2);
    set_targets(a, 0x0a, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    uint8_t lv = 0;
    CHECK(queen_spell_level(&game, 0x0a, true, &lv) && lv == 5);
    CHECK(c1_run(0x0a) && LOGGED("is charmed") && !LOGGED("is unaffected"));
    cok_effect *e = cok_character_find_effect(t, 0x0b);
    CHECK(e != NULL && (e->value & 0x1f) == lv && e->on_remove && npc_of(t) == 0xb3 && computer(t) == 1);
    battle_clear();

    /* The caster's side (+0x66 1) in bit 7 of the value: side 1 after the run. */
    a = holds_caster();
    set_class(a, 5, 5);
    cok_combat_set_field_word(R, a->record, COK_FIELD_HOSTILE, 1);
    t = hold_target('T', 6, 5, 21);
    set_targets(a, 0x0a, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    CHECK(c1_run(0x0a));
    e = cok_character_find_effect(t, 0x0b);
    CHECK(e != NULL && (e->value & 0x80) != 0 && side_of(t) == 1);
    battle_clear();
}

/* 7fd8:2b3a (Charm Person or Mammal 0x60): race 7 with no flag 2 is "is not Charmed" (a flag 0x10, the Death Knights'
 * mammal flag, does not count here); race 7 with flag 2 and any race below 7 are charmed. */
static void test_band_c1_charm_mammal(void)
{
    cok_character *a = holds_caster(), *t;
    set_class(a, 5, 5);
    t = hold_target('T', 6, 5, 21);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 7);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 0x10);
    set_targets(a, 0x60, (cok_character *[]){t}, 1);
    uint32_t before = game.vm.seed;
    CHECK(c1_run(0x60) && LOGGED("is not Charmed") && cok_character_find_effect(t, 0x0b) == NULL);
    cok_tp_random(&before, 1000); /* the say's wait: one random(1000) */
    CHECK(game.vm.seed == before);
    battle_clear();

    /* Race 8 with no flag 2: refused too (7 or more, signed). */
    a = holds_caster();
    set_class(a, 5, 5);
    t = hold_target('T', 6, 5, 21);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 8);
    set_targets(a, 0x60, (cok_character *[]){t}, 1);
    CHECK(c1_run(0x60) && LOGGED("is not Charmed") && cok_character_find_effect(t, 0x0b) == NULL);
    battle_clear();

    a = holds_caster();
    set_class(a, 5, 5);
    t = hold_target('T', 6, 5, 21);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 7);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 2);
    set_targets(a, 0x60, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    CHECK(c1_run(0x60) && LOGGED("is Charmed") && cok_character_find_effect(t, 0x0b) != NULL);
    CHECK(npc_of(t) == 0xb3 && computer(t) == 1);
    battle_clear();

    a = holds_caster();
    set_class(a, 5, 5);
    t = hold_target('T', 6, 5, 21);
    cok_combat_set_field_word(R, t->record, COK_FIELD_RACE, 6);
    set_targets(a, 0x60, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    CHECK(c1_run(0x60) && cok_character_find_effect(t, 0x0b) != NULL);
    battle_clear();
}

/* 7fd8:0813 (Snake Charm 0x1b): the snakes (flag 0x10, active, not held) in list order while their hit points fit in
 * what is left of the caster's (10). A snake of 4, one of 9 (too big after 4: left 6), one of 6 (left 0), one of 1 (none
 * left): the first and third are held. A snake caster is the first listed: its 10 takes all the allowance. */
static void test_band_c1_snakes(void)
{
    cok_character *a = holds_caster(), *s[4];
    static const unsigned hp[4] = {4, 9, 6, 1};
    for (unsigned i = 0; i < 4; ++i) {
        s[i] = hold_target((char)('S' + i), (int8_t)(8 + i), 5, 21);
        cok_field_set8_at(R->character, s[i]->record, COK_FIELD_CREATURE_FLAGS, 0, 0x10);
        cok_field_set8(R->character, s[i]->record, COK_FIELD_HIT_POINTS, (uint8_t)hp[i]);
    }
    game.spell_target_count = 0;
    game.effects.rolls.spell = 0x1b;
    CHECK(c1_run(0x1b));
    CHECK(game.spell_target_count == 2 && game.spell_targets[1] == s[0] && game.spell_targets[2] == s[2]);
    CHECK(cok_character_find_effect(s[0], 0x33) != NULL && cok_character_find_effect(s[1], 0x33) == NULL);
    CHECK(cok_character_find_effect(s[2], 0x33) != NULL && cok_character_find_effect(s[3], 0x33) == NULL);
    CHECK(LOGGED("is Charmed"));
    battle_clear();

    /* The caster is a snake: listed first, its 10 hit points take all the allowance. */
    a = holds_caster();
    cok_field_set8_at(R->character, a->record, COK_FIELD_CREATURE_FLAGS, 0, 0x10);
    s[0] = hold_target('S', 8, 5, 21);
    cok_field_set8_at(R->character, s[0]->record, COK_FIELD_CREATURE_FLAGS, 0, 0x10);
    cok_field_set8(R->character, s[0]->record, COK_FIELD_HIT_POINTS, 4);
    game.vm.character = a->record;
    game.spell_target_count = 0;
    game.effects.rolls.spell = 0x1b;
    CHECK(c1_run(0x1b));
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == a);
    CHECK(cok_character_find_effect(a, 0x33) != NULL && cok_character_find_effect(s[0], 0x33) == NULL);
    battle_clear();

    /* A snake not active (+0x18b 0) and one already held (0x33) are skipped: only the third (1 hit point each) is listed. */
    holds_caster();
    for (unsigned i = 0; i < 3; ++i) {
        s[i] = hold_target((char)('S' + i), (int8_t)(8 + i), 5, 21);
        cok_field_set8_at(R->character, s[i]->record, COK_FIELD_CREATURE_FLAGS, 0, 0x10);
        cok_field_set8(R->character, s[i]->record, COK_FIELD_HIT_POINTS, 1);
    }
    cok_field_set8(R->character, s[0]->record, COK_FIELD_ACTIVE, 0);
    CHECK(cok_character_add_effect(s[1], 0x33, 0, 0, false) != NULL);
    game.spell_target_count = 0;
    game.effects.rolls.spell = 0x1b;
    CHECK(c1_run(0x1b));
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == s[2]);
    battle_clear();
}

/* 0x47 (Faerie Fire's effect, 78e4:10a6): its applied flag only: applied, AC and AC behind 2 worse (raw bytes +0x18e and
 * +0x18f), and removing it (flag 1) leaves them. Event 0x0b runs it. */
static void test_band_c1_row_47(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    t->record[0x18e] = 50;
    t->record[0x18f] = 60;
    cok_effect *e = cok_character_add_effect(t, 0x47, 0, 0xfe, true); /* on remove: the removal runs it, flag 1 */
    CHECK(e != NULL);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0b) && game.vm.status == COK_ECL_OK);
    CHECK(t->record[0x18e] == 48 && t->record[0x18f] == 58);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x47) && game.vm.status == COK_ECL_OK);
    CHECK(t->record[0x18e] == 48 && t->record[0x18f] == 58);
    battle_clear();
}

/* c3: Fumble (0x56, queen_band_c.c: 7fd8:27ef) and Feeblemind (0x5d, 2a48), and their effects: 0x44 (feeblemind, 7e76:06f6)
 * and 0x4d (berserk, 7e76:081f). A save of 21 is made by a natural 20 only; a save of 17 by 17 and up. The caster is c2_caster's
 * (5, 5, the battle's mode 5); the target stands at 6, 5 with side 1 and no save bonus. */
static cok_character *c3_target(char name, uint8_t save, uint8_t klass)
{
    cok_character *t = record(name, 1, 0);
    place(t, 6, 5);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, save);
    cok_field_set8(R->character, t->record, COK_FIELD_CLASS, klass);
    return t;
}

static void c3_set_target(cok_character *a, cok_character *t, uint8_t spell)
{
    set_target(a, t, spell);
    game.spell_x = 6;
    game.spell_y = 5;
}

/* Fumble: a failed save (roll 2) holds the target ("is clumsy", 0x1b, the duration of 0x56, run in battle: a held ends the
 * turn); a saved one (roll 20) is slowed ("is slowed", 0x2a). The damage type 0x40 stays set. A holder of 0x96 is passed over:
 * no draw, no text. Mutant: a trailing apply (Death Knights' cast.c) would say "is clumsy" twice and roll the save again. */
static void test_band_c3_fumble(void)
{
    cok_character *a = c2_caster(5, 5);
    cok_character *t = c3_target('F', 21, 0);
    c3_set_target(a, t, 0x56);
    uint16_t minutes = 0;
    CHECK(queen_spell_duration(&game, 0x56, &minutes));
    uint32_t seed0 = seed_from(1, (const unsigned[]){20, 2, 19});
    game.vm.seed = seed0;
    game.effects.rolls.damage_type = 0;
    t->combat->initiative = 3;
    game.effects.in_battle = true; /* the held effect ends the turn in battle (3f44:00f7) */
    CHECK(run_handler(0x56) && game.vm.status == COK_ECL_OK);
    const cok_effect *e = cok_character_find_effect(t, 0x1b);
    CHECK(e != NULL && e->duration == minutes && e->value == 0 && !e->on_remove && cok_character_find_effect(t, 0x2a) == NULL);
    CHECK(LOGGED("is clumsy") && !LOGGED("is slowed") && count_of("is clumsy") == 1);
    CHECK(game.effects.rolls.damage_type == 0x40 && t->combat->initiative == 0);
    game.effects.in_battle = false;
    /* A saved one: the slow (0x2a) for the same duration, "is slowed" once. */
    battle_clear();
    a = c2_caster(5, 5);
    t = c3_target('F', 21, 0);
    c3_set_target(a, t, 0x56);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    log_text[0] = '\0';
    game.effects.rolls.movement = 8;
    game.effects.rolls.rate = 6;
    CHECK(run_handler(0x56) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.movement == 4 && game.effects.rolls.rate == 3); /* the slow's run (78e4:0877) */
    e = cok_character_find_effect(t, 0x2a);
    CHECK(e != NULL && e->duration == minutes && e->value == 0 && !e->on_remove && cok_character_find_effect(t, 0x1b) == NULL);
    CHECK(LOGGED("is slowed") && !LOGGED("is clumsy") && count_of("is slowed") == 1);
    /* The save's bonus is 0: save 17, roll 16 fails. With barkskin (0x0d: the save 1 better unless the damage type has 8) and
     * the damage type 8 before the cast, the same roll saves: the save's event sees 0x40. */
    battle_clear();
    a = c2_caster(5, 5);
    t = c3_target('F', 17, 0);
    c3_set_target(a, t, 0x56);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 16, 16});
    game.effects.in_battle = true; /* the held run ends the turn */
    CHECK(run_handler(0x56) && cok_character_find_effect(t, 0x1b) != NULL && cok_character_find_effect(t, 0x2a) == NULL);
    game.effects.in_battle = false;
    battle_clear();
    a = c2_caster(5, 5);
    t = c3_target('F', 17, 0);
    CHECK(cok_character_add_effect(t, 0x0d, 0, 0, true) != NULL);
    c3_set_target(a, t, 0x56);
    game.effects.rolls.damage_type = 8;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 16, 16});
    CHECK(run_handler(0x56) && cok_character_find_effect(t, 0x2a) != NULL && cok_character_find_effect(t, 0x1b) == NULL);
    /* A holder of 0x96: passed over, nothing drawn or said. */
    battle_clear();
    a = c2_caster(5, 5);
    t = c3_target('F', 21, 0);
    CHECK(cok_character_add_effect(t, 0x96, 0, 0, false) != NULL);
    c3_set_target(a, t, 0x56);
    game.vm.seed = 7;
    log_text[0] = '\0';
    CHECK(run_handler(0x56) && game.vm.seed == 7);
    CHECK(cok_character_find_effect(t, 0x1b) == NULL && cok_character_find_effect(t, 0x2a) == NULL && log_text[0] == '\0');
    game.vm.character = NULL;
    battle_clear();
}

/* Feeblemind: the save of type 4 is made against the byte shifted by the class (0 takes 1 off, 5 adds 4, else 2), the byte
 * put back after. Save 17 with roll 16: class 0 (16) saves, a shift of 0 (17) would not; class 5 (21) fails a roll of 18, which
 * a 17 would save; class 3 (19) fails 18. A failed save adds 0x44 by the apply, whose run says "loses intellect", sets the
 * intelligence and wisdom to 3 and clears the cast spells' bits (+0xce, bit 7); the spell's byte is kept. Mutant: the byte not
 * put back, or the shift left out. */
static void test_band_c3_feeblemind_shift(void)
{
    cok_character *a = c2_caster(5, 5);
    cok_character *t = c3_target('G', 17, 0);
    c3_set_target(a, t, 0x5d);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 16, 16});
    CHECK(run_handler(0x5d) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x44) == NULL && !LOGGED("loses intellect"));
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4) == 17);
    battle_clear();
    a = c2_caster(5, 5);
    t = c3_target('G', 17, 5);
    c3_set_target(a, t, 0x5d);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 18, 18});
    CHECK(run_handler(0x5d) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x44) != NULL && cok_field_u8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4) == 17);
    battle_clear();
    a = c2_caster(5, 5);
    t = c3_target('G', 17, 3);
    c3_set_target(a, t, 0x5d);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 18, 18});
    CHECK(run_handler(0x5d) && cok_character_find_effect(t, 0x44) != NULL);
    battle_clear();
    /* The shifts' sizes: class 3 (19) saves a roll of 19, which 21 would not; class 5 (21) fails it, which 19 would save. */
    a = c2_caster(5, 5);
    t = c3_target('G', 17, 3);
    c3_set_target(a, t, 0x5d);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 19, 19});
    CHECK(run_handler(0x5d) && cok_character_find_effect(t, 0x44) == NULL);
    battle_clear();
    a = c2_caster(5, 5);
    t = c3_target('G', 17, 5);
    c3_set_target(a, t, 0x5d);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 19, 19});
    CHECK(run_handler(0x5d) && cok_character_find_effect(t, 0x44) != NULL);
    battle_clear();
    /* The class is a word (2a60's mov ax): 0x0100 is neither 0 nor 5, so +2 (19) and a roll of 18 fails, which class 0 (16)
     * would save. */
    a = c2_caster(5, 5);
    t = c3_target('G', 17, 0);
    t->record[cok_field_offset(R->character, COK_FIELD_CLASS) + 1] = 1;
    c3_set_target(a, t, 0x5d);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 18, 18});
    CHECK(run_handler(0x5d) && cok_character_find_effect(t, 0x44) != NULL);
    battle_clear();
    /* A target with no block: 0x44's run does nothing (06f6's block test), so 2a48's own loop clears the cast bits (the last of
     * the 0x89 bytes too), the scores kept and nothing said. */
    a = c2_caster(5, 5);
    t = c3_target('G', 17, 0);
    cok_combat_record *kept = t->combat;
    t->combat = NULL;
    t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED)] = 0x95;
    t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED) + 0x88] = 0x80;
    t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED) + 0x89] = 0x80;
    c3_set_target(a, t, 0x5d);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 2});
    log_text[0] = '\0';
    CHECK(run_handler(0x5d) && cok_character_find_effect(t, 0x44) != NULL && !LOGGED("loses intellect"));
    CHECK(t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED)] == 0 &&
          t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED) + 0x88] == 0 &&
          t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED) + 0x89] == 0x80);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_INTELLIGENCE) == 10);
    t->combat = kept;
    battle_clear();
    /* A failed save (roll 2): 0x44 added and run in place; the cast bits of the memorised spells cleared, the others kept. */
    a = c2_caster(5, 5);
    t = c3_target('G', 17, 0);
    t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED)] = 0x95;
    t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED) + 1] = 0x0c;
    c3_set_target(a, t, 0x5d);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 2});
    log_text[0] = '\0';
    CHECK(run_handler(0x5d) && game.vm.status == COK_ECL_OK);
    const cok_effect *e = cok_character_find_effect(t, 0x44);
    CHECK(e != NULL && LOGGED("loses intellect") && count_of("loses intellect") == 1);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_INTELLIGENCE) == 3);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_WISDOM) == 3);
    CHECK(t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED)] == 0 &&
          t->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED) + 1] == 0x0c);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4) == 17);
    game.vm.character = NULL;
    battle_clear();
}

/* Effect 0x44 (feeblemind, 7e76:06f6), run on a record: with no block nothing (the scores and the bytes kept); with one, the
 * scores 3 and "loses intellect" (outside a battle too), the cast bits cleared. In a battle the block's may cast is 0 and its
 * pending spell (0x0c) is forgotten and said "lost a spell" (its byte, forgotten as 0x8c, then cleared with the cast bits:
 * 0), the memorised 0x2a kept. Outside a battle the pending spell and may cast stay. Mutant: the cast bits not cleared. */
static void test_effects_feeblemind(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    uint8_t *memo = t->record + cok_field_offset(R->character, COK_FIELD_MEMORIZED);
    cok_combat_record *cr = t->combat;
    memo[0] = 0x0c;
    memo[1] = 0x95;
    memo[2] = 0x2a;
    cr->spell = 0x0c;
    cr->may_cast = 1;
    cok_effect *e = cok_character_add_effect(t, 0x44, 0, 0, false);
    CHECK(e != NULL);
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, t, 0x44, e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("loses intellect") && LOGGED("lost a spell") && cr->may_cast == 0 && cr->spell == 0);
    CHECK(memo[0] == 0 && memo[1] == 0 && memo[2] == 0x2a);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_INTELLIGENCE) == 3);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_WISDOM) == 3);
    /* Outside a battle: the scores and the cast bits, but no pending spell is touched. */
    game.vm.mode = 0;
    memo[1] = 0x95;
    memo[0] = 0x0c;
    cr->spell = 0x0c;
    cr->may_cast = 1;
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, t, 0x44, e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("loses intellect") && !LOGGED("lost a spell"));
    CHECK(cr->may_cast == 1 && cr->spell == 0x0c && memo[0] == 0x0c && memo[1] == 0);
    /* No block: nothing. */
    cok_combat_record *saved = cr;
    t->combat = NULL;
    memo[1] = 0x95;
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_WISDOM, 9);
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, t, 0x44, e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("loses intellect") && memo[1] == 0x95);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_WISDOM) == 9);
    t->combat = saved;
    game.vm.mode = 5;
    game.vm.character = NULL;
    battle_clear();
}

/* Effect 0x4d (berserk, 7e76:081f). Removal with a block: an NPC 0xb3 goes back to a player (computer 0) and the side is 0; with
 * no block the removal does nothing (the block test is first). Not removing, outside a battle: computer 1, the NPC 0xb3 (0xb2 for
 * bit 7 set and not 0xb3), and the target and side kept. In a battle: the target is the listed[2] (the other, nearest one: a),
 * may cast 0, the side the target's ^ 1 and "goes berserk". A list of one reads the stale listed[2] (here the holder itself);
 * an entry past the combatants, or with no record, is undefined. Mutant: the removal's test before the block test. */
static void test_effects_berserk(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_combat_record *cr = t->combat;
    /* Removal with a block. */
    cok_effect *e = cok_character_add_effect(t, 0x4d, 1, 0, true);
    CHECK(e != NULL);
    set_npc(t, 0xb3, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x4d) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0 && computer(t) == 0 && side_of(t) == 0);
    /* Removal with an NPC not 0xb3 (0xb2): the side is 0 all the same; the NPC and the computer are kept. */
    e = cok_character_add_effect(t, 0x4d, 1, 0, true);
    set_npc(t, 0xb2, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x4d) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0xb2 && computer(t) == 1 && side_of(t) == 0);
    /* Removal with no block: nothing. */
    cok_combat_record *saved = cr;
    t->combat = NULL;
    e = cok_character_add_effect(t, 0x4d, 1, 0, true);
    set_npc(t, 0xb3, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x4d) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0xb3 && computer(t) == 1 && side_of(t) == 1);
    t->combat = saved;
    /* Outside a battle: the computer and the NPC, the target and the side kept. */
    game.vm.mode = 0;
    set_npc(t, 0, 0);
    set_side(t, 0);
    cr->target = a->record;
    e = cok_character_add_effect(t, 0x4d, 1, 0, true);
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, t, 0x4d, e) && game.vm.status == COK_ECL_OK);
    CHECK(computer(t) == 1 && npc_of(t) == 0xb3 && cr->target == a->record && side_of(t) == 0 && !LOGGED("goes berserk"));
    /* Bit 7 set and not 0xb3 becomes 0xb2; 0xb3 stays. */
    set_npc(t, 0x80, 0);
    CHECK(cok_effects_run(&game.effects, t, 0x4d, e) && npc_of(t) == 0xb2);
    set_npc(t, 0xb3, 0);
    CHECK(cok_effects_run(&game.effects, t, 0x4d, e) && npc_of(t) == 0xb3);
    /* In a battle: a is listed[2] (the list is t, then a at distance 2), so the target is a, may cast 0, the side a's ^ 1 (a
     * is side 0, so t's becomes 1) and "goes berserk". */
    game.vm.mode = 5;
    set_npc(t, 0, 0);
    set_side(t, 0);
    cr->target = NULL;
    cr->may_cast = 1;
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, t, 0x4d, e) && game.vm.status == COK_ECL_OK);
    CHECK(cr->target == a->record && cr->may_cast == 0 && side_of(t) == 1 && npc_of(t) == 0xb3 && computer(t) == 1);
    CHECK(LOGGED("goes berserk") && count_of("goes berserk") == 1);
    battle_clear();
    /* A list of one: t alone (the list's first), so listed[2] is the stale entry left in the list: here 1 (t itself). */
    t = record('M', 0, 0);
    place(t, 6, 5);
    t->combat->target = NULL;
    game.combat.listed[2].index = 1;
    e = cok_character_add_effect(t, 0x4d, 1, 0, true);
    CHECK(cok_effects_run(&game.effects, t, 0x4d, e) && game.vm.status == COK_ECL_OK);
    CHECK(t->combat->target == t->record && game.combat.listed_count == 1);
    /* A stale entry past the combatants: undefined (the target is read at 0x0b of the list's index 0xff). */
    game.combat.listed[2].index = 0xff;
    CHECK(!cok_effects_run(&game.effects, t, 0x4d, e) && game.vm.status == COK_ECL_UNDEFINED);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.effects.error[0] = '\0';
    game.vm.character = NULL;
    battle_clear();
}

/* c4 (part 32d): Haste and Slow (queen_band_c.c: 163f, 175a, 1b11), Enlarge (02e8) and Reduce (0438). The caster is the
 * battle's A at 5, 5, of the mage's kind (2): its level is class 5 (c4_level), and class 4 at 8 keeps the non-caster
 * rule off, so a level of 0 is 0. Targets are placed records of a side (c4_target). Each save is the seed's d20. */

static cok_character *c4_target(char name, int8_t x, int8_t y, uint8_t hostile)
{
    cok_character *t = record(name, hostile, 0);
    place(t, x, y);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    return t;
}

static void c4_level(cok_character *a, uint8_t lv)
{
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 5, lv);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 4, 8);
}

static bool c4_run(uint8_t spell)
{
    queen_spell_fn *handler = queen_spell_handler(spell);
    return handler != NULL && handler(&game) && game.vm.status == COK_ECL_OK;
}

static unsigned c4_count(const cok_character *t, uint8_t id)
{
    unsigned n = 0;
    for (const cok_effect *e = t->effects; e != NULL; e = e->next) n += e->id == id;
    return n;
}

/* 163f's order, side and count: the caster's level (2) is the count of targets on its side that take the effect; those
 * past it, and those on the other side, are dropped. Each hasted one is said "is Hasted" once, and gets event 0x12: the
 * haste's first run ages it a year and sets 0x20 in its value (effects-3's haste). Mutants: the side filter ignored (T4
 * hasted), n read as 3 (T3 hasted), the event 0x12 left out (no 0x20, no age). */
static void test_band_c4_hasten(void)
{
    cok_character *a = holds_caster(), *t1, *t2, *t3, *t4;
    c4_level(a, 2);
    t1 = c4_target('T', 6, 5, 0);
    t2 = c4_target('U', 7, 5, 0);
    t3 = c4_target('V', 8, 5, 0);
    t4 = c4_target('W', 9, 5, 1);
    cok_field_set16(R->character, t1->record, COK_FIELD_AGE, 40);
    cok_character *list[4] = {t1, t2, t3, t4};
    set_targets(a, 0x30, list, 4);
    game.effects.rolls.images = 0;
    CHECK(c4_run(0x30));
    CHECK(game.effects.rolls.images == 1); /* 7fd8:1645 */
    CHECK(c4_count(t1, 0x27) == 1 && c4_count(t2, 0x27) == 1);
    CHECK(c4_count(t3, 0x27) == 0 && c4_count(t4, 0x27) == 0);
    CHECK(game.spell_targets[3] == NULL && game.spell_targets[4] == NULL);
    CHECK(count_of("is Hasted") == 2);
    cok_effect *e = cok_character_find_effect(t1, 0x27);
    CHECK(e != NULL && (e->value & 0x20) != 0 && LOGGED("ages"));
    e = cok_character_find_effect(t2, 0x27); /* event 0x12 on each slot left, not the first only */
    CHECK(e != NULL && (e->value & 0x20) != 0 && count_of("ages") == 2);
    CHECK(cok_field_u16(R->character, t1->record, COK_FIELD_AGE) == 41);
    battle_clear();

    /* The cure: a holder of 0x2a (Slow) on T1 is cured ("is Cured") and dropped, and its count spent: T2 takes the second
     * count (0x27 on T2 only), and T3 finds none left and is dropped. */
    a = holds_caster();
    c4_level(a, 2);
    t1 = c4_target('T', 6, 5, 0);
    t2 = c4_target('U', 7, 5, 0);
    t3 = c4_target('V', 8, 5, 0);
    CHECK(cok_character_add_effect(t1, 0x2a, 0, 0, true) != NULL); /* applied_only: its removal runs only when on remove */
    cok_character *list2[3] = {t1, t2, t3};
    set_targets(a, 0x30, list2, 3);
    CHECK(c4_run(0x30));
    CHECK(c4_count(t1, 0x2a) == 0 && c4_count(t1, 0x27) == 0 && LOGGED("is Cured"));
    CHECK(c4_count(t2, 0x27) == 1 && c4_count(t3, 0x27) == 0);
    battle_clear();

    /* A globe 0x39 holder on the caster's side: the event 9 pass (level 3, magic) cancels the pending 0x2a, so the entry
     * is kept and no count is spent: G and U (the next, with the last count of 1) are both hasted. Mutant: the count spent
     * before the event (U dropped). */
    a = holds_caster();
    c4_level(a, 1);
    cok_character *g = c4_target('G', 6, 5, 0), *u = c4_target('U', 7, 5, 0);
    CHECK(cok_character_add_effect(g, 0x39, 0, 0, false) != NULL);
    cok_character *list3[2] = {g, u};
    set_targets(a, 0x30, list3, 2);
    CHECK(c4_run(0x30));
    CHECK(c4_count(g, 0x27) == 1 && c4_count(g, 0x39) == 1 && c4_count(u, 0x27) == 1);
    CHECK(count_of("is Hasted") == 2);
    battle_clear();

    /* The event comes before the cure: a globe holder that also holds Slow (0x2a) is cancelled at event 9, so it is not
     * cured, keeps its 0x2a and is hasted (both nodes). Mutant: the cure before the event (G cured and dropped). */
    a = holds_caster();
    c4_level(a, 1);
    g = c4_target('G', 6, 5, 0);
    CHECK(cok_character_add_effect(g, 0x39, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(g, 0x2a, 0, 0, true) != NULL);
    set_targets(a, 0x30, (cok_character *[]){g}, 1);
    CHECK(c4_run(0x30));
    CHECK(c4_count(g, 0x2a) == 1 && c4_count(g, 0x27) == 1 && !LOGGED("is Cured") && game.spell_targets[1] == g);
    battle_clear();

    /* A count of 0 (the caster's level 0): nothing on the targets is hasted, and the spell's apply adds nothing. */
    a = holds_caster();
    c4_level(a, 0);
    t1 = c4_target('T', 6, 5, 0);
    set_targets(a, 0x30, (cok_character *[]){t1}, 1);
    CHECK(c4_run(0x30) && c4_count(t1, 0x27) == 0 && !LOGGED("is Hasted"));
    battle_clear();
}

/* 7fd8:1b11, Slow: the target t[1] holding 0x96 (kept whatever the count, here 0) stops it with no draw; else the other side
 * (the caster's 0 gives side 1) is slowed, the others dropped. A NULL or freed t[1] stops (queen_first_target). Mutant: t[1]
 * not read when the count is 0 (the 0x96 test skipped: the slow would run on nothing and say nothing: "is Slowed" is
 * logged on a 0x96 holder). */
static void test_band_c4_slow(void)
{
    cok_character *a = holds_caster(), *s = c4_target('S', 6, 5, 1), *f = c4_target('F', 7, 5, 0);
    c4_level(a, 2);
    cok_character *list[2] = {s, f};
    set_targets(a, 0x37, list, 2);
    CHECK(c4_run(0x37));
    CHECK(c4_count(s, 0x2a) == 1 && c4_count(f, 0x2a) == 0 && game.spell_targets[2] == NULL);
    CHECK(LOGGED("is Slowed") && count_of("is Slowed") == 1);
    battle_clear();

    /* A holder of 0x96 in t[1] with an empty count: nothing, no text. */
    a = holds_caster();
    s = c4_target('S', 6, 5, 1);
    CHECK(cok_character_add_effect(s, 0x96, 0, 0, false) != NULL);
    game.vm.character = a->record;
    game.spell_targets[1] = s;
    game.spell_target_count = 0;
    game.effects.rolls.spell = 0x37;
    CHECK(c4_run(0x37) && game.vm.status == COK_ECL_OK && !LOGGED("is Slowed") && c4_count(s, 0x2a) == 0);
    battle_clear();

    /* The same with a count of 2: 1b11 returns before 163f, so the second target (on the slowed side) is not slowed, the
     * images flag is left as it was and nothing is drawn. Mutant: the 0x96 test left out. */
    a = holds_caster();
    c4_level(a, 2);
    s = c4_target('S', 6, 5, 1);
    cok_character *s2 = c4_target('R', 7, 5, 1);
    CHECK(cok_character_add_effect(s, 0x96, 0, 0, false) != NULL);
    set_targets(a, 0x37, (cok_character *[]){s, s2}, 2);
    game.effects.rolls.images = 0;
    game.vm.seed = 7;
    CHECK(c4_run(0x37) && c4_count(s2, 0x2a) == 0 && !LOGGED("is Slowed"));
    CHECK(game.effects.rolls.images == 0 && game.vm.seed == 7);
    battle_clear();

    /* An empty count with t[1] (kept) holding no 0x96: 163f runs on nothing, but its images flag is set. Mutant: the
     * empty count returning before 163f. */
    a = holds_caster();
    s = c4_target('S', 6, 5, 1);
    game.vm.character = a->record;
    game.spell_targets[1] = s;
    game.spell_target_count = 0;
    game.effects.rolls.spell = 0x37;
    game.effects.rolls.images = 0;
    CHECK(c4_run(0x37) && game.effects.rolls.images == 1 && !LOGGED("is Slowed") && c4_count(s, 0x2a) == 0);
    battle_clear();

    /* Slow cures Haste (0x27, 1b11's id): a hasted holder on the slowed side is "is Cured" and dropped, not slowed.
     * Mutant: Slow passing Haste's 0x2a. */
    a = holds_caster();
    c4_level(a, 2);
    s = c4_target('S', 6, 5, 1);
    CHECK(cok_character_add_effect(s, 0x27, 0, 0, true) != NULL);
    set_targets(a, 0x37, (cok_character *[]){s}, 1);
    CHECK(c4_run(0x37) && LOGGED("is Cured") && c4_count(s, 0x27) == 0 && c4_count(s, 0x2a) == 0);
    CHECK(game.spell_targets[1] == NULL && !LOGGED("is Slowed"));
    battle_clear();

    /* The caster on side 1: the other side is 0, so the side 0 holder is slowed and the side 1 one dropped. */
    a = holds_caster();
    cok_field_set8(R->character, a->record, COK_FIELD_HOSTILE, 1);
    c4_level(a, 2);
    s = c4_target('S', 6, 5, 1);
    f = c4_target('F', 7, 5, 0);
    cok_character *list2[2] = {f, s};
    set_targets(a, 0x37, list2, 2);
    CHECK(c4_run(0x37));
    CHECK(c4_count(f, 0x2a) == 1 && c4_count(s, 0x2a) == 0);
    battle_clear();

    /* A NULL first target stops (undefined). */
    a = holds_caster();
    game.spell_target_count = 0;
    game.spell_targets[1] = NULL;
    game.effects.rolls.spell = 0x37;
    CHECK(!c4_run(0x37) && game.vm.status == COK_ECL_UNDEFINED);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    battle_clear();
}

/* 7fd8:02e8, Enlarge: the strength value added by the level (uncapped): 1 to 6 are 18 with exceptional 0, 1, 0x33, 0x4c,
 * 0x5b, 0x64 (value exc + 1); 7 to 9 are 19 to 21 (value str + 100); 0 and 10 and up are 22. The effect 0x0c lasts lv * 10
 * minutes, on remove, and says "is stronger". Mutant: level 0 as level 1 (value 1, not 0x7a). */
static void test_band_c4_enlarge(void)
{
    static const uint8_t want[11] = {0x7a, 1, 2, 0x34, 0x4d, 0x5c, 0x65, 0x77, 0x78, 0x79, 0x7a};
    for (unsigned lv = 0; lv <= 10; ++lv) {
        cok_character *a = holds_caster();
        c4_level(a, (uint8_t)lv);
        cok_character *t = c4_target('T', 6, 5, 0);
        set_targets(a, 0x0c, (cok_character *[]){t}, 1);
        CHECK(c4_run(0x0c));
        cok_effect *e = cok_character_find_effect(t, 0x0c);
        CHECK(e != NULL && e->value == want[lv] && e->duration == lv * 10 && e->on_remove && LOGGED("is stronger"));
        battle_clear();
    }

    /* A base 19 holder: 18 does not raise it (19 is not below 18), 18/xx does when its base exceptional is below the
     * value's (level 2: 1); 19 (level 7) does not, 20 (level 8) does with 120. Its exceptional at 1 is not below 1. */
    cok_character *a = holds_caster(), *t;
    c4_level(a, 2);
    t = c4_target('T', 6, 5, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE_BASE, 0, 19);
    cok_field_set8(R->character, t->record, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, 0);
    set_targets(a, 0x0c, (cok_character *[]){t}, 1);
    CHECK(c4_run(0x0c) && cok_character_find_effect(t, 0x0c)->value == 2);
    battle_clear();
    for (unsigned k = 0; k < 3; ++k) {
        uint8_t lv = k == 0 ? 2 : k == 1 ? 7 : 1; /* 18 with exceptional 1 (not below 1); 19; 18 with 0 (not below 0) */
        a = holds_caster();
        c4_level(a, lv);
        t = c4_target('T', 6, 5, 0);
        cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE_BASE, 0, 19);
        cok_field_set8(R->character, t->record, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, k == 0 ? 1 : 0);
        set_targets(a, 0x0c, (cok_character *[]){t}, 1);
        CHECK(c4_run(0x0c) && c4_count(t, 0x0c) == 0 && LOGGED("is unaffected"));
        battle_clear();
    }
    a = holds_caster();
    c4_level(a, 8);
    t = c4_target('T', 6, 5, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE_BASE, 0, 19);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, 0, 19);
    set_targets(a, 0x0c, (cok_character *[]){t}, 1);
    game.vm.seed = 7;
    CHECK(c4_run(0x0c) && cok_character_find_effect(t, 0x0c)->value == 120);
    /* 148f:1dfc (02e8's last call): the strength is 20 now; "is stronger"'s wait is the one draw. */
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE, 0) == 20 && game.vm.seed == after_draws(7, 1, 20));
    battle_clear();

    /* A holder of a globe (0x39 or 0x3f) is "is unaffected": no effect added. */
    for (unsigned k = 0; k < 2; ++k) {
        a = holds_caster();
        c4_level(a, 2);
        t = c4_target('T', 6, 5, 0);
        CHECK(cok_character_add_effect(t, k == 0 ? 0x39 : 0x3f, 0, 0, false) != NULL);
        set_targets(a, 0x0c, (cok_character *[]){t}, 1);
        CHECK(c4_run(0x0c) && c4_count(t, 0x0c) == 0 && LOGGED("is unaffected"));
        battle_clear();
    }

    /* A second node: a holder of 0x0c keeps its own and gets another (the raw add). */
    a = holds_caster();
    c4_level(a, 2);
    t = c4_target('T', 6, 5, 0);
    CHECK(cok_character_add_effect(t, 0x0c, 0, 0, true) != NULL);
    set_targets(a, 0x0c, (cok_character *[]){t}, 1);
    CHECK(c4_run(0x0c) && c4_count(t, 0x0c) == 2);
    battle_clear();

    /* A NULL first target stops. */
    a = holds_caster();
    game.spell_target_count = 0;
    game.spell_targets[1] = NULL;
    game.effects.rolls.spell = 0x0c;
    CHECK(!c4_run(0x0c) && game.vm.status == COK_ECL_UNDEFINED);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    battle_clear();
}

/* 7fd8:0438, Reduce: a save of type 4 (a roll of 12 saves a 10; 9 does not, and 20 saves outright) is silent; with no 0x0c
 * the target is silent; else the first 0x0c goes and "has been reduced" is said. A count of 0 or no target: no draw. */
static void test_band_c4_reduce(void)
{
    cok_character *a = holds_caster(), *t = c4_target('T', 6, 5, 0);
    CHECK(cok_character_add_effect(t, 0x0c, 0, 0, true) != NULL);
    CHECK(cok_character_add_effect(t, 0x0c, 0, 0, true) != NULL);
    set_targets(a, 0x0d, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    CHECK(c4_run(0x0d) && c4_count(t, 0x0c) == 2 && !LOGGED("has been reduced"));
    battle_clear();

    a = holds_caster();
    t = c4_target('T', 6, 5, 0);
    CHECK(cok_character_add_effect(t, 0x0c, 0, 0, true) != NULL);
    CHECK(cok_character_add_effect(t, 0x0c, 0, 0, true) != NULL);
    set_targets(a, 0x0d, (cok_character *[]){t}, 1);
    uint32_t seed = seed_from(1, (const unsigned[]){20, 9, 9});
    game.vm.seed = seed;
    CHECK(c4_run(0x0d) && c4_count(t, 0x0c) == 1 && LOGGED("has been reduced"));
    CHECK(game.vm.seed == after_draws(seed, 2, 20)); /* the save's d20 and the say's wait */
    battle_clear();

    /* No 0x0c: silent (the save's one draw is the only one). */
    a = holds_caster();
    t = c4_target('T', 6, 5, 0);
    set_targets(a, 0x0d, (cok_character *[]){t}, 1);
    game.vm.seed = seed;
    CHECK(c4_run(0x0d) && !LOGGED("has been reduced") && c4_count(t, 0x0c) == 0);
    CHECK(game.vm.seed == after_draws(seed, 1, 20)); /* the save comes first (0x0464), then 1734 */
    battle_clear();

    /* No target (the count 0) and a NULL first one: nothing, no draw. */
    a = holds_caster();
    t = c4_target('T', 6, 5, 0);
    CHECK(cok_character_add_effect(t, 0x0c, 0, 0, true) != NULL);
    set_targets(a, 0x0d, (cok_character *[]){t}, 0);
    game.spell_targets[1] = t;
    game.vm.seed = 7;
    CHECK(c4_run(0x0d) && game.vm.seed == 7 && c4_count(t, 0x0c) == 1);
    game.spell_targets[1] = NULL;
    game.spell_target_count = 1;
    CHECK(c4_run(0x0d) && game.vm.seed == 7 && c4_count(t, 0x0c) == 1);
    battle_clear();
}

/* c5 (part 32e): Spiritual Hammer (0x1c, queen_band_c.c: 08e3) and its effect 0x17 (78e4:0397, queen_effect.c): the hammer
 * item (type 6, name 0x79, power 0x80) made and readied when the first hand is free, the permanent 0x17 that readying adds
 * (queen_item_power: 78e4:4f34), the round's-end run (event 0x13) and the removal; Remove Curse (0x2b, 13ef); queen_item_power
 * both ways. The caster is c2_caster(5, 5), with every class's items usable. */

static cok_character *c5_caster(void)
{
    cok_character *a = c2_caster(5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_USABLE_CLASSES, 0xff);
    return a;
}

/* An item (63 bytes): its type, readied, cursed flag, effect and power byte. */
static void c5_item(cok_character *c, uint8_t type, uint8_t readied, uint8_t cursed, uint8_t effect, uint8_t power)
{
    uint8_t item[COK_ITEM_SIZE];
    memset(item, 0, sizeof item);
    item[0x28] = type;
    item[0x32] = readied;
    item[0x34] = cursed;
    item[0x37] = effect;
    item[0x38] = power;
    CHECK(cok_character_insert_item(c, c->item_count, item));
}

/* The hammer as made: type 6 and name 0x79 (the first such item in the list), NULL for none. */
static const uint8_t *c5_hammer(const cok_character *c)
{
    for (size_t i = 0; i < c->item_count; ++i)
        if (c->items[i][0x28] == 6 && c->items[i][0x2b] == 0x79) return c->items[i];
    return NULL;
}

/* The permanent 0x17 that the readying adds (0 minutes, value 0xff). */
static unsigned c5_permanent(const cok_character *c)
{
    unsigned n = 0;
    for (const cok_effect *e = c->effects; e != NULL; e = e->next)
        n += e->id == 0x17 && e->duration == 0 && e->value == 0xff;
    return n;
}

/* 0be2 on c: the record's item count (+0xc9) is what the hammer's limit reads, as last counted by the stats. */
static void c5_stats(cok_character *c)
{
    char error[300];
    CHECK(cok_character_stats(c, R, &game.item_types, error, sizeof error));
}

static bool c5_effect(cok_character *c)
{
    return cok_effects_run(&game.effects, c, 0x17, NULL) && game.vm.status == COK_ECL_OK;
}

/* 08e3 with a decoy unreadied first: the hammer is made after it (index 1), readied (its slot 0 is the hammer's), with the
 * permanent 0x17 beside the spell's own; "Gains an item". Mutants: the readied flag not forced (hammer +0x32 0), the hammer
 * inserted first (index 0), no permanent node (the readying's 4f34 left out). */
static void test_band_c5_hammer(void)
{
    cok_character *a = c5_caster();
    c5_item(a, 0x14, 0, 0, 0, 0);
    set_target(a, a, 0x1c);
    CHECK(c4_run(0x1c) && LOGGED("Gains an item"));
    const uint8_t *h = c5_hammer(a);
    CHECK(a->item_count == 2 && h == a->items[1] && a->items[0][0x28] == 0x14);
    CHECK(h[0x2a] == 6 && h[0x30] == 1 && h[0x37] == 0x17 && h[0x38] == 0x80 && h[0x32] == 1);
    CHECK(a->slots[0] == 2 && c5_permanent(a) == 1 && c4_count(a, 0x17) == 2);
    /* The spell's own 0x17 (timed) runs 0397 when it goes (08e3's apply: on remove 1). */
    for (const cok_effect *e = a->effects; e != NULL; e = e->next)
        if (e->id == 0x17 && e->duration != 0) CHECK(e->on_remove);
    battle_clear();

    /* A class that cannot use the hammer: 86b8:1965 refuses ("Wrong Class"), yet 0397 forces the readied flag (+0x32 1) with no
     * power's effect, so no permanent node. */
    a = c2_caster(5, 5);
    set_target(a, a, 0x1c);
    CHECK(c4_run(0x1c) && LOGGED("Wrong Class") && LOGGED("Gains an item"));
    h = c5_hammer(a);
    CHECK(h != NULL && h[0x32] == 1 && c5_permanent(a) == 0);
    battle_clear();

    /* A weapon readied in the first hand: the hammer is made but not readied, no permanent node ("Gains an item" still). */
    a = c5_caster();
    c5_item(a, 0x14, 1, 0, 0, 0);
    a->slots[0] = 1;
    set_target(a, a, 0x1c);
    CHECK(c4_run(0x1c) && LOGGED("Gains an item"));
    h = c5_hammer(a);
    CHECK(a->item_count == 2 && h == a->items[1] && h[0x32] == 0 && a->slots[0] == 1);
    CHECK(c5_permanent(a) == 0 && c4_count(a, 0x17) == 1);
    battle_clear();
}

/* The hammer is not made while one is held, nor with 16 items (the record's count +0xc9), and is made with 15. */
static void test_band_c5_hammer_limits(void)
{
    cok_character *a = c5_caster();
    c5_item(a, 6, 1, 0, 0x17, 0x80);
    a->items[0][0x2b] = 0x79;
    a->items[0][0x30] = 1;
    a->slots[0] = 1;
    game.vm.seed = 9;
    cok_field_set8(R->character, a->record, COK_FIELD_HANDS, 2);
    CHECK(c5_effect(a) && a->item_count == 1 && !LOGGED("Gains an item") && game.vm.seed == 9);
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_HANDS) < 2); /* 0be2 on the found path too */
    battle_clear();

    /* The limit reads the record's count (+0xc9, as last counted), not the list: 16 counted with none held, no hammer. */
    a = c5_caster();
    cok_field_set8(R->character, a->record, COK_FIELD_ITEM_COUNT, 16);
    CHECK(c5_effect(a) && a->item_count == 0 && !LOGGED("Gains an item"));
    battle_clear();

    a = c5_caster();
    for (unsigned i = 0; i < 15; ++i) c5_item(a, 0x14, 0, 0, 0, 0);
    c5_stats(a);
    CHECK(c5_effect(a) && a->item_count == 16 && c5_hammer(a) != NULL);
    battle_clear();

    a = c5_caster();
    for (unsigned i = 0; i < 16; ++i) c5_item(a, 0x14, 0, 0, 0, 0);
    c5_stats(a);
    CHECK(c5_effect(a) && a->item_count == 16 && c5_hammer(a) == NULL && !LOGGED("Gains an item"));
    battle_clear();
}

/* The round's end (event 0x13 runs 0x17 on each holder): a hammer gone is made again ("Gains an item"); a held one is kept. */
static void test_band_c5_round_end(void)
{
    cok_character *a = c5_caster();
    CHECK(cok_character_add_effect(a, 0x17, 0, 0xff, true) != NULL);
    cok_character *t = a;
    cok_character *other = record('B', 0, 0);
    game.vm.character = other->record; /* another selected: 0397 sets DS:ad67 to the holder and puts it back */
    CHECK(cok_effects_dispatch_at(&game.effects, &t, 0x13) && game.vm.status == COK_ECL_OK);
    CHECK(c5_hammer(a) != NULL && LOGGED("Gains an item") && c5_hammer(a)[0x32] == 1);
    CHECK(game.vm.character == other->record);
    log_text[0] = '\0';
    t = a;
    CHECK(cok_effects_dispatch_at(&game.effects, &t, 0x13) && game.vm.status == COK_ECL_OK);
    CHECK(a->item_count == 1 && !LOGGED("Gains an item"));
    battle_clear();
}

/* The removal frees the hammer without unreadying it first: the 0x17 removed is the permanent one, and the timed one stays
 * (an unready first would take the first 0x17, the timed one). */
static void test_band_c5_remove(void)
{
    cok_character *a = c5_caster();
    CHECK(cok_character_add_effect(a, 0x17, 5, 3, true) != NULL);
    CHECK(c5_effect(a) && c5_hammer(a) != NULL && c5_permanent(a) == 1);
    cok_effect *perm = NULL;
    for (cok_effect *e = a->effects; e != NULL; e = e->next)
        if (e->id == 0x17 && e->duration == 0) perm = e;
    CHECK(perm != NULL && cok_effects_remove(&game.effects, a, perm, 0x17) && game.vm.status == COK_ECL_OK);
    CHECK(c5_hammer(a) == NULL && a->item_count == 0 && a->slots[0] == 0 && c4_count(a, 0x17) == 1);
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_HANDS) == 0); /* 0be2 after the free */
    battle_clear();
}

/* 86b8:16f7's power 0 through the readying (the hammer, the permanent 0x17) and the unready (removed); power 1 (the mage's
 * fifth-level spells, part 50b) readied and unreadied, and the cursed Eyes' 0x8c (power 0, part 50b: its gaze cast on
 * readying, rolls.item 0 after it, the status OK) with no target. */
static void test_band_c5_power(void)
{
    cok_character *a = c5_caster();
    c5_item(a, 0x14, 0, 0, 0x17, 0x81);
    CHECK(queen_item_ready(&game, a, 0) && game.vm.status == COK_ECL_OK && a->items[0][0x32] == 1);
    CHECK(queen_item_ready(&game, a, 0) && game.vm.status == COK_ECL_OK && a->items[0][0x32] == 0);
    battle_clear();

    a = c5_caster();
    c5_item(a, 0x14, 0, 0, 0x8c, 0x80);
    CHECK(queen_item_ready(&game, a, 0) && game.vm.status == COK_ECL_OK && a->items[0][0x32] == 1);
    CHECK(game.effects.rolls.item == 0 && game.vm.character == a->record);
    CHECK(queen_item_ready(&game, a, 0) && game.vm.status == COK_ECL_OK && a->items[0][0x32] == 0);
    battle_clear();

    a = c5_caster();
    c5_item(a, 6, 0, 0, 0x17, 0x80);
    a->items[0][0x2b] = 0x79;
    a->items[0][0x30] = 1;
    CHECK(queen_item_ready(&game, a, 0) && a->items[0][0x32] == 1 && c5_permanent(a) == 1);
    CHECK(queen_item_ready(&game, a, 0) && a->items[0][0x32] == 0 && c5_permanent(a) == 0);
    battle_clear();
}

/* queen_item_power (78e4:4f34): on adds the id for 0 minutes at 0xff, on remove unless it is 0x96 (flag 0); off removes the
 * first such effect. Mutant: the 0x96 flag inverted (on remove set for it). */
static void test_band_c5_power_flag(void)
{
    cok_character *a = c5_caster();
    uint8_t item[COK_ITEM_SIZE];
    memset(item, 0, sizeof item);
    item[0x37] = 0x96;
    CHECK(queen_item_power(&game, a, item, false));
    cok_effect *e = cok_character_find_effect(a, 0x96);
    CHECK(e != NULL && e->duration == 0 && e->value == 0xff && !e->on_remove);
    item[0x37] = 0x17;
    CHECK(queen_item_power(&game, a, item, false));
    e = cok_character_find_effect(a, 0x17);
    CHECK(e != NULL && e->duration == 0 && e->value == 0xff && e->on_remove);
    CHECK(queen_item_power(&game, a, item, true) && c4_count(a, 0x17) == 0 && c4_count(a, 0x96) == 1);
    battle_clear();
}

/* 13ef, Remove Curse (0x2b): the strength drain cured ("is Cured", "is un-cursed"), the cursed item left readied; a 0x24 (Bestow
 * Curse's) is not cured (the mutant that cures it unreadies the item instead). A readied cursed item is unreadied (still
 * cursed), with "has an item un-cursed"; a powered one's 0x17 is removed too. Nothing cursed: silent, no draw. */
static void test_band_c5_remove_curse(void)
{
    cok_character *a = c5_caster();
    CHECK(cok_character_add_effect(a, 0x2b, 0, 0, false) != NULL);
    c5_item(a, 0x14, 1, 1, 0, 0);
    set_target(a, a, 0x2b);
    CHECK(c4_run(0x2b) && LOGGED("is Cured") && LOGGED("is un-cursed") && !LOGGED("has an item un-cursed"));
    CHECK(c4_count(a, 0x2b) == 0 && a->items[0][0x32] == 1 && a->items[0][0x34] == 1);
    battle_clear();

    a = c5_caster();
    CHECK(cok_character_add_effect(a, 0x24, 0, 0, false) != NULL);
    c5_item(a, 0x14, 1, 1, 0, 0);
    set_target(a, a, 0x2b);
    CHECK(c4_run(0x2b) && !LOGGED("is un-cursed") && LOGGED("has an item un-cursed"));
    CHECK(c4_count(a, 0x24) == 1 && a->items[0][0x32] == 0 && a->items[0][0x34] == 1);
    battle_clear();

    a = c5_caster();
    c5_item(a, 0x14, 1, 1, 0x17, 0x80);
    c5_item(a, 0x14, 1, 1, 0, 0);
    CHECK(cok_character_add_effect(a, 0x17, 0, 0xff, true) != NULL);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE_BASE, 5, 12);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, 5, 3);
    set_target(a, a, 0x3d);
    CHECK(c4_run(0x3d) && LOGGED("has an item un-cursed") && a->items[0][0x32] == 0);
    CHECK(c4_count(a, 0x17) == 0);
    CHECK(a->items[1][0x32] == 1); /* the first found only (the loop ends at it) */
    CHECK(cok_field_u8_at(R->character, a->record, COK_FIELD_SCORE, 5) == 12); /* 1dfc for 0 to 5: charisma recomputed */
    battle_clear();

    a = c5_caster();
    c5_item(a, 0x14, 0, 1, 0, 0);
    game.vm.seed = 7;
    set_target(a, a, 0x59);
    CHECK(c4_run(0x59) && game.vm.seed == 7 && !LOGGED("un-cursed") && a->items[0][0x32] == 0);
    battle_clear();
}

/* c6 (part 32f): the cures (7fd8:0e9f with 0dc0), Sticks to Snakes (1fcb, its effect 0x03 through the row), the
 * computer-only Cause Disease (1068), Poison (1f41), Harm (1b5c) and Slay Living (223e), in queen_band_c.c. A
 * caster with no class levels is the non-caster of level 6 (177e:1900). The waits and the touches draw too, so
 * the tests take their rolls from seed_from's ranges or from a draw of the same seed. */
static void no_classes(cok_character *c)
{
    for (unsigned i = 0; i < 7; ++i) cok_field_set8_at(R->character, c->record, COK_FIELD_CLASS_LEVEL, i, 0);
}

static cok_character *c6_target(char name, int8_t x, int8_t y, uint8_t hostile)
{
    cok_character *t = record(name, hostile, 0);
    place(t, x, y);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    return t;
}

static void c6_reset(void)
{
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
}

/* Heal's order and cures: 0xb9 ("is no longer diseased" after its "is Cured"), the disease's (0x22, with its drain 0x2b,
 * its 0x2c and 0x1f), blindness 0x21 ("is no longer blind"), then "is Healed". The nodes are all gone, and the hit
 * points are the maximum less d4 (20 to a maximum of 30: 26 to 29). Mutant: the cures in another order (the texts
 * out of order). */
static void test_band_c6_heal_cures(void)
{
    cok_character *a = holds_caster(), *t = c6_target('T', 6, 5, 0);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 30);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 20);
    CHECK(cok_character_add_effect(t, 0xb9, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, true) != NULL);
    CHECK(cok_character_add_effect(t, 0x21, 0, 0, true) != NULL);
    CHECK(cok_character_add_effect(t, 0x2b, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(t, 0x2c, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(t, 0x1f, 0, 0, false) != NULL);
    set_targets(a, 0x24, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    CHECK(c1_run(0x24));
    const char *a1 = strstr(log_text, "is no longer diseased"), *a2 = strstr(log_text, "is cured"),
               *a3 = strstr(log_text, "is no longer blind"), *a4 = strstr(log_text, "is Healed");
    CHECK(a1 != NULL && a2 != NULL && a3 != NULL && a4 != NULL);
    CHECK(a1 < a2 && a2 < a3 && a3 < a4);
    CHECK(count_of("is Cured") == 4); /* 0xb9, 0x22, 0x2b, 0x21 */
    CHECK(cok_character_find_effect(t, 0xb9) == NULL && cok_character_find_effect(t, 0x22) == NULL && cok_character_find_effect(t, 0x21) == NULL);
    CHECK(cok_character_find_effect(t, 0x2b) == NULL && cok_character_find_effect(t, 0x2c) == NULL &&
          cok_character_find_effect(t, 0x1f) == NULL);
    unsigned hp = cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS);
    CHECK(hp >= 26 && hp <= 29);
    battle_clear();
}

/* Heal's d4, drawn always: a target at its maximum takes it (the seed is one d4 on), gets 0 and is still "is Healed". One
 * below the maximum gets 0 too (any d4 reaches it). Mutant: d4 skipped when the target is full (the seed unmoved). */
static void test_band_c6_heal_full(void)
{
    cok_character *a = holds_caster(), *t = c6_target('T', 6, 5, 0);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 30);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 30);
    set_targets(a, 0x24, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    CHECK(c1_run(0x24));
    uint32_t want = 1;
    (void)cok_dice(&want, 1, 4);
    CHECK(game.vm.seed == want && LOGGED("is Healed") && !LOGGED("is cured"));
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 30);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 29);
    c6_reset();
    game.vm.seed = 1;
    CHECK(c1_run(0x24) && LOGGED("is Healed"));
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 29);
    /* Camp (mode 2): the same Heal (part 46c), its one d4 drawn and the hit points up. */
    game.vm.mode = 2;
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    c6_reset();
    game.vm.seed = 1;
    CHECK(c1_run(0x24) && game.vm.status == COK_ECL_OK && game.vm.seed != 1);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) > 10);
    game.vm.mode = 5;
    battle_clear();
}

/* Sticks to Snakes: a highest level of 6 or more smashes them flat (row 10, waited) with no effect; the level is an
 * unsigned byte, so 0x80 (negative as a signed byte) smashes too. A helpless target (held, 0x33) gets nothing at all:
 * no text, no effect. Mutant: the level as a signed byte (0x80 applies). */
static void test_band_c6_sticks_smash(void)
{
    cok_character *a = holds_caster(), *t = c6_target('T', 6, 5, 0);
    set_targets(a, 0x46, (cok_character *[]){t}, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, 6);
    game.vm.seed = 1;
    uint32_t want = 1;
    cok_tp_random(&want, 1000); /* the smash's wait, its only draw */
    CHECK(c1_run(0x46) && LOGGED("smashes them flat") && cok_character_find_effect(t, 0x03) == NULL && game.vm.seed == want);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, 0x80);
    log_text[0] = '\0';
    CHECK(c1_run(0x46) && LOGGED("smashes them flat") && cok_character_find_effect(t, 0x03) == NULL);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, 18);
    CHECK(cok_character_add_effect(t, 0x33, 0, 0, false) != NULL);
    log_text[0] = '\0';
    CHECK(c1_run(0x46) && !LOGGED("smashes") && cok_character_find_effect(t, 0x03) == NULL && log_text[0] == '\0');
    battle_clear();
}

/* Sticks to Snakes' apply: a level below 6 gets the spell's effect 0x03 for the caster's level (capped), silently (no
 * save, no touch). Then 0x03 through event 7 (the holder's turn): the attacks left of its target (+0x190 and +0x191,
 * 1) counts its value down and "is fighting with snakes" is flashed; the value at or below the attacks ends it (the
 * first 0x03 removed). Mutant: 0x03 without its row (COK_FX_MISSING: the event stops). */
static void test_band_c6_sticks_snakes(void)
{
    cok_character *a = holds_caster(), *t = c6_target('T', 6, 5, 0);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 0, 40); /* capped: 0x1f (177e:1900's cap) */
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, 5);
    set_targets(a, 0x46, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    uint8_t lv = 0, uncapped = 0;
    CHECK(queen_spell_level(&game, 0x46, true, &lv) && lv >= 2);
    CHECK(queen_spell_level(&game, 0x46, false, &uncapped) && uncapped != lv);
    CHECK(c1_run(0x46));
    cok_effect *e = cok_character_find_effect(t, 0x03);
    CHECK(e != NULL && e->value == lv && !e->on_remove);
    cok_field_set8_at(R->character, t->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    cok_field_set8_at(R->character, t->record, COK_FIELD_ATTACKS_LEFT, 2, 0);
    cok_character *slot = t;
    game.spell_targets[1] = t;
    CHECK(cok_effects_dispatch_at(&game.effects, &slot, 7) && slot == t);
    CHECK(e->value == lv - 1 && LOGGED("is fighting with snakes") && cok_character_find_effect(t, 0x03) == e);
    e->value = 1;
    CHECK(cok_effects_dispatch_at(&game.effects, &slot, 7));
    CHECK(cok_character_find_effect(t, 0x03) == NULL);
    battle_clear();
}

/* Cause Disease on a target that saved (its type 4 save: a roll of 2 to 20 saves a 0) and held 0x22 from before: "is
 * Unaffected" is said, and the old node's handler runs anyway (1734 finds it): the drain 0x2b is added. Mutant: the run
 * skipped when the target saved (no drain). */
static void test_band_c6_cause_disease(void)
{
    cok_character *a = holds_caster(), *t = c6_target('T', 6, 5, 0);
    no_classes(a);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 0);
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, true) != NULL);
    set_targets(a, 0x28, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 20});
    CHECK(c1_run(0x28) && LOGGED("is Unaffected"));
    CHECK(cok_character_find_effect(t, 0x22) != NULL && cok_character_find_effect(t, 0x2b) != NULL);
    battle_clear();
}

/* Harm: the damage type 8 and the disease added for good (0x22, no text); "is Diseased" is said; above 4 hit points the
 * damage from magic is the hit points less a d4, so d4 is left (1 to 4). At 4 or fewer hit points nothing is damaged and
 * the disease is still added. Mutant: the damage to 4 or fewer. */
static void test_band_c6_harm(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    set_targets(a, 0x38, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    game.effects.rolls.damage_type = 0x40; /* a stale type: Harm's own 8 gives "from Magic" */
    CHECK(c1_run(0x38) && LOGGED("is Diseased") && LOGGED("from Magic"));
    unsigned hp = cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS);
    CHECK(hp >= 1 && hp <= 4 && cok_character_find_effect(t, 0x22) != NULL); /* the damage is hp - d4: d4 is left */
    battle_clear();
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 4);
    set_targets(a, 0x38, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    uint32_t want = 1;
    cok_tp_random(&want, 1000); /* "is Diseased"'s wait; no d4 at 4 hit points */
    CHECK(c1_run(0x38) && LOGGED("is Diseased") && !LOGGED("from Magic") && game.vm.seed == want);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 4);
    CHECK(cok_character_find_effect(t, 0x22) != NULL);
    battle_clear();
    /* 5 hit points (above 4, unsigned): damaged to d4. */
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 5);
    set_targets(a, 0x38, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    want = 1;
    cok_tp_random(&want, 1000);
    uint8_t d = cok_dice(&want, 1, 4);
    CHECK(c1_run(0x38) && LOGGED("from Magic") && cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == d);
    battle_clear();
}

/* Slay Living. The stale pending (a 0x6f left in rolls.pending: 223e does not set it) reaches a 0x5c holder's cancel:
 * the amount is 0 and "is unaffected" is said, the target untouched. A failed save of type 4 kills (cok_combat_kill:
 * status 6, "is slain", no hit points). A failed save against a creature with the quiet bit (8 in +0xc8) is not killed:
 * the damage from magic (2d8 + 1, 3 to 17) is taken. Mutants: the pending 0x4c (the 0x5c cancel misses: no "is
 * unaffected"); the quiet bit ignored (killed). */
static void test_band_c6_slay(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    CHECK(cok_character_add_effect(t, 0x5c, 0, 0, true) != NULL);
    game.effects.rolls.pending = 0x6f;
    set_targets(a, 0x4c, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    uint32_t waited = 1;
    cok_tp_random(&waited, 1000); /* "is unaffected"'s wait, the only draw */
    CHECK(c1_run(0x4c) && LOGGED("is unaffected") && !LOGGED("is slain") && game.vm.seed == waited);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 10);
    battle_clear();

    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    set_targets(a, 0x4c, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    CHECK(c1_run(0x4c) && LOGGED("is slain"));
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6 &&
          cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 0 &&
          cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0);
    battle_clear();

    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 8);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 30);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 30);
    set_targets(a, 0x4c, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 19});
    uint32_t want = game.vm.seed;
    cok_dice(&want, 1, 20); /* the save */
    uint8_t d = cok_dice(&want, 2, 8);
    CHECK(c1_run(0x4c) && !LOGGED("is slain"));
    unsigned hp = cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS);
    CHECK(hp == 30u - (d + 1u) && cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 1);
    battle_clear();
}

/* Poison. The caster's combat record NULL (outside combat): nothing at all, no draw. In combat the spell's apply rolls
 * its targets' saves, then event 9 runs on the caster's target (its combat record's), not the spell's target, with the
 * pending 0x40; with no handler to cancel it, 0x40 runs on the caster (part 37b: the bite, 7e76:05b9, on the caster's
 * target: one save's draw). The seed after shows the event 9 went to the caster's target: a 0x5f holder there draws its
 * d100 and then the bite's save; the spell's target holding 0x5f draws nothing but the bite's save. */
static void test_band_c6_poison(void)
{
    cok_character *a, *t, *x;
    duel(&a, &t);
    no_classes(a);
    cok_combat_record *keep = a->combat;
    set_targets(a, 0x44, (cok_character *[]){t}, 1);
    a->combat = NULL;
    game.vm.seed = 1;
    CHECK(c1_run(0x44) && game.vm.seed == 1);
    a->combat = keep;
    battle_clear();

    duel(&a, &t);
    no_classes(a);
    x = record('X', 1, 0);
    place(x, 4, 5);
    cok_field_set8(R->character, x->record, COK_FIELD_ACTIVE, 1);
    a->combat->target = x->record;
    set_targets(a, 0x44, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    uint32_t one = 1;
    cok_dice(&one, 1, 20); /* the apply's save of the spell's target */
    uint32_t want = one;
    cok_dice(&want, 1, 20); /* then the bite's save of the caster's target x (0x40, bonus 0): made here, so "is Unaffected" */
    cok_dice(&want, 1, 20); /* is said with a wait: one more draw (cok_cast_add_effect's say, shared) */
    CHECK(c1_run(0x44) && game.vm.seed == want && LOGGED("is Unaffected"));
    c6_reset();

    duel(&a, &t);
    no_classes(a);
    x = record('X', 1, 0);
    place(x, 4, 5);
    cok_field_set8(R->character, x->record, COK_FIELD_ACTIVE, 1);
    a->combat->target = x->record;
    c6_reset();
    CHECK(cok_character_add_effect(x, 0x5f, 0, 0, false) != NULL);
    set_targets(a, 0x44, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    want = one;
    (void)cok_dice(&want, 1, 100); /* x's event 9: the d100 (0x5f's resist; it never cancels 0x40) */
    (void)cok_dice(&want, 1, 20);  /* then the bite's save */
    (void)cok_dice(&want, 1, 100); /* the bite's own add of 0x37 runs event 9 on x again: its 0x5f's d100 */
    bool ran = c1_run(0x44);
    if (game.effects.rolls.save_made) (void)cok_dice(&want, 1, 20); /* a made save's "is Unaffected" wait */
    CHECK(ran && game.vm.seed == want);
    battle_clear();

    /* The spell's target holds 0x5f and the caster's target does not: no event 9 on the spell's target, no draw. */
    duel(&a, &t);
    no_classes(a);
    x = record('X', 1, 0);
    place(x, 4, 5);
    cok_field_set8(R->character, x->record, COK_FIELD_ACTIVE, 1);
    a->combat->target = x->record;
    CHECK(cok_character_add_effect(t, 0x5f, 0, 0, false) != NULL);
    set_targets(a, 0x44, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    want = one;
    (void)cok_dice(&want, 1, 20); /* the bite's save of x; t's 0x5f draws nothing (not on the caster's target) */
    bool ran4 = c1_run(0x44);
    if (game.effects.rolls.save_made) (void)cok_dice(&want, 1, 20); /* a made save's "is Unaffected" wait */
    CHECK(ran4 && game.vm.seed == want);
    battle_clear();

    /* The caster's target holds a minor globe (0x28: a spell below level 8 cancelled, the pending effect too): 0x40 is not
     * run, no stop. */
    duel(&a, &t);
    no_classes(a);
    x = record('X', 1, 0);
    place(x, 4, 5);
    cok_field_set8(R->character, x->record, COK_FIELD_ACTIVE, 1);
    a->combat->target = x->record;
    c6_reset();
    CHECK(cok_character_add_effect(x, 0x28, 0, 0, false) != NULL);
    set_targets(a, 0x44, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    CHECK(c1_run(0x44) && game.effects.rolls.pending != 0x40);
    battle_clear();
}

/* Heal's cures in full: 0xb9, the cure of disease's four (0x22; the drain 0x2b and the wasting 0x2c with flag 1, as
 * again() adds them, and 0x1f; 0xd7 with its 0xac), blindness 0x21 and the mind 0x44. The curing flag keeps the drain's
 * and the wasting's removals from adding again (no "is weakened", no new node); 0xd7 (25f7's guard) is cured before the
 * heal, so the target is healed; the strength and the mind scores are recomputed from their bases. Six "is Cured" waits
 * (a draw each), then the d4: Heal's own texts do not wait. Mutants: no curing flag; 0xd7, 0xac or 0x44 left; no
 * recompute; a Heal text waited. */
static void test_band_c6_heal_all(void)
{
    const cok_character_layout *L = R->character;
    cok_character *a = holds_caster(), *t = c6_target('T', 6, 5, 0);
    cok_field_set8(L, t->record, COK_FIELD_MAX_HIT_POINTS, 30);
    cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 10);
    static const uint8_t base[3] = {16, 15, 14}, now[3] = {12, 3, 3};
    for (unsigned s = 0; s < 3; ++s) {
        cok_field_set8_at(L, t->record, COK_FIELD_SCORE_BASE, s, base[s]);
        cok_field_set8_at(L, t->record, COK_FIELD_SCORE, s, now[s]);
    }
    static const struct { uint8_t id; bool flag; } held_ids[] = {
        {0xb9, false}, {0x22, true}, {0x2b, true}, {0x2c, true}, {0x1f, false},
        {0xd7, false}, {0xac, false}, {0x21, true}, {0x44, false},
    };
    for (size_t i = 0; i < sizeof held_ids / sizeof *held_ids; ++i)
        CHECK(cok_character_add_effect(t, held_ids[i].id, 0, 5, held_ids[i].flag) != NULL);
    set_targets(a, 0x24, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    uint32_t want = 1;
    for (unsigned k = 0; k < 6; ++k) cok_tp_random(&want, 1000); /* the six "is Cured" waits */
    uint8_t d = cok_dice(&want, 1, 4);
    CHECK(c1_run(0x24) && game.vm.seed == want && count_of("is Cured") == 6);
    const char *p1 = strstr(log_text, "is no longer diseased"), *p2 = strstr(log_text, "is cured"),
               *p3 = strstr(log_text, "is no longer blind"), *p4 = strstr(log_text, "regains intellect"),
               *p5 = strstr(log_text, "is Healed");
    CHECK(p1 != NULL && p2 != NULL && p3 != NULL && p4 != NULL && p5 != NULL);
    CHECK(p1 < p2 && p2 < p3 && p3 < p4 && p4 < p5 && !LOGGED("is weakened"));
    for (size_t i = 0; i < sizeof held_ids / sizeof *held_ids; ++i)
        CHECK(cok_character_find_effect(t, held_ids[i].id) == NULL);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 30 - d);
    for (unsigned s = 0; s < 3; ++s) CHECK(cok_field_u8_at(L, t->record, COK_FIELD_SCORE, s) == base[s]);
    /* 0xd7 alone is a cure of disease too: "is cured". */
    CHECK(cok_character_add_effect(t, 0xd7, 0, 5, false) != NULL);
    c6_reset();
    CHECK(c1_run(0x24) && LOGGED("is cured") && cok_character_find_effect(t, 0xd7) == NULL);
    battle_clear();
}

/* Cause Disease on a target whose save fails (a throw of 21: a roll below 20 fails) and whose touch hits (20): "is
 * Diseased" is flashed and the disease 0x22 added for good with the non-caster's level (6) and flag 1 (on remove); its
 * handler then runs on the new node: the drain 0x2b and the wasting 0x2c are added. Mutants: flag 0; no text; another
 * value. */
static void test_band_c6_cause_disease_fails(void)
{
    cok_character *a = holds_caster(), *t = c6_target('T', 6, 5, 0);
    no_classes(a);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    set_targets(a, 0x28, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(2, (const unsigned[]){20, 1, 19, 20, 20, 20});
    CHECK(c1_run(0x28) && LOGGED("is Diseased") && !LOGGED("is Unaffected"));
    cok_effect *e = cok_character_find_effect(t, 0x22);
    CHECK(e != NULL && e->value == 6 && e->on_remove && e->duration == 0);
    CHECK(cok_character_find_effect(t, 0x2b) != NULL && cok_character_find_effect(t, 0x2c) != NULL);
    battle_clear();
}

/* The keys the bar's menus read in the next tests: the string's bytes in order, then -1 (the keys ran out). */
static const char *c7_keys = "";
static size_t c7_at;

static int c7_read(void *context)
{
    (void)context;
    if (c7_keys[c7_at] == '\0') return -1;
    return (unsigned char)c7_keys[c7_at++];
}

static void c7_script(const char *keys)
{
    c7_keys = keys;
    c7_at = 0;
    game.keys.read = c7_read;
}

/* 7fd8:114e's chance and removal: the caster a (its level set by the test) and a new target at x, y holding a removable
 * effect (0x0d) of value. Dispel Magic (0x2e) at seed: whether the node is gone. The caller clears the battle; each
 * target's cell is its own (x 6 to 9, y 6 to 9). */
static bool c7_dispelled(cok_character *a, int8_t x, int8_t y, uint8_t value, uint32_t seed)
{
    cok_character *t = c4_target((char)('A' + (y - 6) * 4 + (x - 6)), x, y, 0);
    CHECK(cok_character_add_effect(t, 0x0d, 0, value, false) != NULL);
    set_targets(a, 0x2e, (cok_character *[]){t}, 1);
    game.vm.seed = seed;
    CHECK(c4_run(0x2e));
    return c4_count(t, 0x0d) == 0;
}

/* 7fd8:114e (Dispel Magic, 0x2e) with the caster at level 10 (the spell's level read back): the chance is 50 at a level equal,
 * 5 a level above (lv - lev) with 50 over and 2 a level below with 50 under (lev - lv), a byte: a level 26 below is always
 * taken (the subtraction wraps to 0xfe), 25 below never (a chance of 0). A d100 at or under the chance removes the node. The
 * value's low five bits are the level (0x1a is 26; Death Knights' & 0x0f would make it 10: a d100 of 30 removes it there and
 * keeps it here). */
static void test_band_c7_dispel_chance(void)
{
    cok_character *a = holds_caster();
    c4_level(a, 10);
    uint8_t lv = 0;
    CHECK(queen_spell_level(&game, 0x2e, false, &lv) && lv == 10);
    game.spell_x = 20;
    game.spell_y = 20;
    CHECK(c7_dispelled(a, 6, 6, 10, seed_from(1, (const unsigned[]){100, 50, 50})));  /* equal: 50 */
    CHECK(!c7_dispelled(a, 7, 6, 10, seed_from(1, (const unsigned[]){100, 51, 100}))); /* 51 is kept */
    CHECK(c7_dispelled(a, 8, 6, 15, seed_from(1, (const unsigned[]){100, 40, 40})));  /* 5 below: 50 - 10 = 40 */
    CHECK(!c7_dispelled(a, 9, 6, 15, seed_from(1, (const unsigned[]){100, 41, 100})));
    CHECK(c7_dispelled(a, 6, 7, 5, seed_from(1, (const unsigned[]){100, 75, 75})));  /* 5 above: 50 + 25 = 75 */
    CHECK(!c7_dispelled(a, 7, 7, 5, seed_from(1, (const unsigned[]){100, 76, 100})));
    CHECK(c7_dispelled(a, 8, 7, 0x1a, seed_from(1, (const unsigned[]){100, 18, 18}))); /* 16 below: 50 - 32 = 18 */
    CHECK(!c7_dispelled(a, 9, 7, 0x1a, seed_from(1, (const unsigned[]){100, 30, 100}))); /* & 0x0f's 10 would take 30 */
    battle_clear();

    /* The byte wrap: at level 5, a level 25 above is 0 (never taken: 1 is kept); a level 26 above is 0xfe (always: 100). */
    a = holds_caster();
    c4_level(a, 5);
    CHECK(queen_spell_level(&game, 0x2e, false, &lv) && lv == 5);
    game.spell_x = 20;
    game.spell_y = 20;
    CHECK(!c7_dispelled(a, 6, 6, 30, seed_from(1, (const unsigned[]){100, 1, 1})));
    CHECK(c7_dispelled(a, 7, 6, 31, seed_from(1, (const unsigned[]){100, 100, 100})));
    battle_clear();

    /* A value of 0xff: skipped with no draw, kept. */
    a = holds_caster();
    c4_level(a, 10);
    cok_character *t = c4_target('T', 6, 6, 0);
    CHECK(cok_character_add_effect(t, 0x0d, 0, 0xff, false) != NULL);
    set_targets(a, 0x2e, (cok_character *[]){t}, 1);
    game.spell_x = 20;
    game.spell_y = 20;
    game.vm.seed = 9;
    CHECK(c4_run(0x2e) && game.vm.seed == 9 && c4_count(t, 0x0d) == 1);
    battle_clear();
}

/* Dispel Magic's targets: each target t[i] (not t[1] on each pass) and the flash "is affected" once, for a target with a
 * removal only. The first target holds only a 0xff effect (skipped, no draw); the second's d100 (level 5 at 5: 50) takes its
 * node; the third's chance is 0 (level 30 against 5: 25 below), never taken whatever the draw. */
static void test_band_c7_dispel_targets(void)
{
    cok_character *a = holds_caster();
    c4_level(a, 5);
    game.spell_x = 20;
    game.spell_y = 20;
    cok_character *t1 = c4_target('T', 6, 6, 0), *t2 = c4_target('U', 7, 6, 0), *t3 = c4_target('V', 8, 6, 0);
    CHECK(cok_character_add_effect(t1, 0x0d, 0, 0xff, false) != NULL);
    CHECK(cok_character_add_effect(t2, 0x0d, 0, 5, false) != NULL);
    CHECK(cok_character_add_effect(t3, 0x0d, 0, 30, false) != NULL);
    set_targets(a, 0x2e, (cok_character *[]){t1, t2, t3}, 3);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 50});
    CHECK(c4_run(0x2e));
    CHECK(c4_count(t1, 0x0d) == 1 && c4_count(t2, 0x0d) == 0 && c4_count(t3, 0x0d) == 1);
    CHECK(count_of("is affected") == 1);
    battle_clear();

    /* No removal: no flash. */
    a = holds_caster();
    c4_level(a, 10);
    game.spell_x = 20;
    game.spell_y = 20;
    t1 = c4_target('T', 6, 6, 0);
    CHECK(cok_character_add_effect(t1, 0x0d, 0, 10, false) != NULL);
    set_targets(a, 0x2e, (cok_character *[]){t1}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 51, 100});
    CHECK(c4_run(0x2e) && c4_count(t1, 0x0d) == 1 && count_of("is affected") == 0);
    battle_clear();
}

/* Dispel Magic's removal: the node taken is the one tried (not the first of its id: a 0xff node of the same id before it
 * is kept), and a node added on remove runs its removal handler (0x38's, in battle: the first 0x19 goes, here the one
 * before it). A removal handler that frees the next node (0x38 followed by its 0x19) stops: 7fd8:1232 reads the next
 * node from freed memory. */
static void test_band_c7_dispel_removal(void)
{
    cok_character *a = holds_caster();
    c4_level(a, 5);
    game.spell_x = 20;
    game.spell_y = 20;
    cok_character *t = c4_target('T', 6, 6, 0);
    CHECK(cok_character_add_effect(t, 0x0d, 0, 0xff, false) != NULL);
    CHECK(cok_character_add_effect(t, 0x0d, 0, 5, false) != NULL);
    set_targets(a, 0x2e, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 50});
    CHECK(c4_run(0x2e) && c4_count(t, 0x0d) == 1 && t->effects != NULL && t->effects->value == 0xff);
    battle_clear();

    a = holds_caster();
    c4_level(a, 5);
    game.spell_x = 20;
    game.spell_y = 20;
    t = c4_target('T', 6, 6, 0);
    CHECK(cok_character_add_effect(t, 0x19, 1, 0xff, false) != NULL);
    CHECK(cok_character_add_effect(t, 0x38, 0, 5, true) != NULL);
    set_targets(a, 0x2e, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 50});
    CHECK(c4_run(0x2e) && c4_count(t, 0x38) == 0 && c4_count(t, 0x19) == 0);
    battle_clear();

    a = holds_caster();
    c4_level(a, 5);
    game.spell_x = 20;
    game.spell_y = 20;
    t = c4_target('T', 6, 6, 0);
    CHECK(cok_character_add_effect(t, 0x38, 0, 5, true) != NULL);
    CHECK(cok_character_add_effect(t, 0x19, 1, 0xff, false) != NULL);
    set_targets(a, 0x2e, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 50});
    CHECK(!c4_run(0x2e) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "7fd8:1232") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    battle_clear();
}

/* Dispel Magic's clouds (mode 5): a cloud terrain (0x1d or 0x1c) among the 9 cells round the spell's cell with no cloud on
 * the map is centred on the spell's cell (the view moves; no stop). Part 39f: with a cloud elsewhere (not one of its cells
 * the spell reaches) nothing is drawn and the cloud stays; the cloud walk's dispel is test_dispelc_*. Other terrain: nothing. */
static void test_band_c7_dispel_clouds(void)
{
    cok_character *a = holds_caster();
    c4_level(a, 10);
    game.spell_x = 20;
    game.spell_y = 20;
    game.combat.cells[20][20] = 0x1d;
    game.combat.view_x = 0;
    game.combat.view_y = 0;
    set_targets(a, 0x2e, NULL, 0);
    CHECK(c4_run(0x2e) && game.combat.view_x == 17 && game.combat.view_y == 17); /* centred: spell cell less 3 */
    game.combat.view_x = 15; /* the view's centre (18, 18) within 3 of the spell's cell: margin 3 keeps it */
    game.combat.view_y = 15;
    CHECK(c4_run(0x2e) && game.combat.view_x == 15 && game.combat.view_y == 15);
    /* A cloud node at (0, 0), out of the spell's reach: no draw (seed 9 kept), the node kept (rounds 0). */
    cok_combat_cloud node;
    memset(&node, 0, sizeof node);
    game.combat.clouds = &node;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.vm.seed = 9;
    CHECK(c4_run(0x2e) && game.vm.status == COK_ECL_OK && game.vm.seed == 9 && game.combat.clouds == &node && node.age == 0);
    game.combat.clouds = NULL;
    battle_clear();
}

/* Part 39f (7fd8:1271-13b2 and 7fd8:10d9): the cloud walk of Dispel Magic in a battle. A node of tile and level lev at x, y, on
 * the heap (queen_clouds_age frees it when it goes), rounds 5, its nine cells covered with the floor kept under them (a cloud
 * cell on the map is always covered: the view draws it from the floor; an uncovered cloud terrain has no tile in the test's set).
 * The terrain on the map is the test's (set by each test). */
static cok_combat_cloud *dispelc_cloud(int8_t x, int8_t y, uint8_t tile, uint8_t lev)
{
    cok_combat_cloud *p = calloc(1, sizeof *p);
    CHECK(p != NULL);
    p->x = x;
    p->y = y;
    p->tile = tile;
    p->level = lev;
    p->age = 5;
    for (unsigned k = 1; k <= 9; ++k) { /* covered: the drawing takes the floor under a covered cell (cok_cloud_under) */
        p->covered[k] = 1;
        p->saved[k] = COK_COMBAT_FLOOR;
    }
    p->next = game.combat.clouds;
    game.combat.clouds = p;
    return p;
}

/* Dispel Magic (0x2e) by the caster a at x, y with no targets, the seed set: the walk alone. */
static bool dispelc_run(cok_character *a, int8_t x, int8_t y, uint32_t seed)
{
    game.spell_x = x;
    game.spell_y = y;
    set_targets(a, 0x2e, NULL, 0);
    game.vm.seed = seed;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    return c4_run(0x2e);
}

/* 7fd8:10d9's chance and the walk's take: a Stinking Cloud of level 5 at (10, 10) (its cell, the spell's, 0x1d) and Dispel
 * Magic at (10, 10) by a caster of level 9: 50 plus 5 a level over (9 - 5) is 70. A d100 of 70 or under takes it (gone, its
 * cell back, "The air clears a little..."); 71 keeps it (rounds unchanged, no count down). The walk draws once. */
static void test_dispelc_taken(void)
{
    qcloud_reset();
    game.combat.active = true;
    cok_character *a = holds_caster();
    c4_level(a, 9);
    game.combat.cells[10][10] = 0x1d;
    cok_combat_cloud *p = dispelc_cloud(10, 10, 0x1d, 5);
    log_text[0] = '\0';
    CHECK(dispelc_run(a, 10, 10, seed_from(1, (const unsigned[]){100, 1, 70})) && game.combat.clouds == NULL);
    CHECK(game.combat.cells[10][10] == COK_COMBAT_FLOOR && qcloud_count("The air clears a little...") == 1);
    game.combat.cells[10][10] = 0x1d;
    p = dispelc_cloud(10, 10, 0x1d, 5);
    log_text[0] = '\0';
    CHECK(dispelc_run(a, 10, 10, seed_from(1, (const unsigned[]){100, 71, 71})) && game.combat.clouds == p);
    CHECK(p->age == 5 && p->next == NULL && game.combat.cells[10][10] == 0x1d && !LOGGED("The air clears"));
    qcloud_reset();
    battle_clear();
}

/* Part 39f (7fd8:1271's cells): the spell's neighbour cell k 0-8 is tested by its terrain (0x1d: 4 cells of the node, 0x1c:
 * 9). Aimed at (11, 10) with a 0x1d node at (10, 10): the neighbour (11, 9) (k 0, the north) of terrain 0x1d reaches the
 * node's cells 1-4 only, so the node's cell 9 (11, 9) is not tried: no draw. The same with the neighbour of terrain 0x1c: the
 * cell 9 is tried: one draw (kept at a roll of 100). A 0x1c node matched by two cells (the spell's cell and the cell south of
 * it, both 0x1c) draws twice. */
static void test_dispelc_cells(void)
{
    qcloud_reset();
    cok_character *a = holds_caster();
    c4_level(a, 9);
    cok_combat_cloud *p = dispelc_cloud(10, 10, 0x1d, 5);
    game.combat.cells[9][11] = 0x1d;
    CHECK(dispelc_run(a, 11, 10, 77) && game.vm.seed == 77 && p->age == 5);
    game.combat.cells[9][11] = 0x1c;
    uint32_t one = seed_from(1, (const unsigned[]){100, 100, 100}), want = one;
    cok_dice(&want, 1, 100);
    CHECK(dispelc_run(a, 11, 10, one) && game.vm.seed == want && p->age == 5);
    game.combat.cells[9][11] = COK_COMBAT_FLOOR;
    qcloud_reset();
    a = holds_caster(); /* the reset frees the party: the caster again */
    c4_level(a, 9);

    /* A Cloud Kill's node (0x1c) at (10, 10): the spell's cell (10, 10) and the cell south of it (10, 11), both 0x1c, each
     * tries the node's cell (10, 10) and (10, 11): two draws. */
    p = dispelc_cloud(10, 10, 0x1c, 5);
    game.combat.cells[10][10] = 0x1c;
    game.combat.cells[11][10] = 0x1c;
    /* Both draws keep the node (rounds 5): the seed shows two draws. */
    uint32_t two = seed_from(2, (const unsigned[]){100, 100, 100, 100, 100, 100}), twant = two;
    cok_dice(&twant, 1, 100);
    cok_dice(&twant, 1, 100);
    CHECK(dispelc_run(a, 10, 10, two) && game.vm.seed == twant && p->age == 5);
    qcloud_reset();
    game.combat.cells[10][10] = COK_COMBAT_FLOOR;
    game.combat.cells[11][10] = COK_COMBAT_FLOOR;
    battle_clear();
}

/* Part 39f (7fd8:1271-13b2): the walk draws for every matching cell, a node already taken (rounds 0xff) included: 1358 marks it
 * and nothing skips it. A Stinking Cloud of level 5 at (10, 10) with its four cells 0x1d on the map (10, 10), (11, 10), (11, 11),
 * (10, 11), Dispel Magic at (10, 10) by a caster of level 9 (chance 70): the walk reaches the node from the neighbours east (k 2),
 * south-east (3), south (4) and the spell's own cell (8): four draws. The first takes it (a roll of 70 or under); the other three
 * still draw. The node goes, its cells back, and the bar's "The air clears a little..." draws once more (177e:153c). */
static void test_dispelc_again(void)
{
    qcloud_reset();
    cok_character *a = holds_caster();
    c4_level(a, 9);
    dispelc_cloud(10, 10, 0x1d, 5);
    game.combat.cells[10][10] = game.combat.cells[10][11] = game.combat.cells[11][11] = game.combat.cells[11][10] = 0x1d;
    uint32_t seed = seed_from(1, (const unsigned[]){100, 1, 70}), want = seed;
    for (unsigned n = 0; n < 5; ++n) cok_dice(&want, 1, 100); /* the walk's four, the notice's one */
    CHECK(dispelc_run(a, 10, 10, seed) && game.vm.seed == want && game.combat.clouds == NULL);
    CHECK(game.combat.cells[10][10] == COK_COMBAT_FLOOR && game.combat.cells[11][11] == COK_COMBAT_FLOOR);
    qcloud_reset();
    battle_clear();
}

/* Part 39f (7fd8:10d9's stale DS:c7e5): a cloud of level 7 at (10, 10) (0x1d) against a caster of level 3 is a chance of
 * 50 - 2 * (c7e5 - 3), c7e5 the stale byte: the last effect level this cast tried. A target holding an effect of value 5 is
 * tried first (its chance is 46 too, its d100 of 100 keeps it); so the stale is 5 and the cloud's chance 46, not 42 (the
 * node's own level 7). A roll of 46 takes the cloud; 47 keeps it. With no effect tried (no targets), the walk stops, cited.
 * With equal levels (7 against 7, nothing tried) the chance is 50 and nothing is read. */
static void test_dispelc_stale(void)
{
    qcloud_reset();
    cok_character *a = holds_caster();
    c4_level(a, 3);
    game.combat.cells[10][10] = 0x1d;
    cok_character *t = c4_target('T', 6, 6, 0);
    CHECK(cok_character_add_effect(t, 0x0d, 0, 5, false) != NULL);
    cok_combat_cloud *p = dispelc_cloud(10, 10, 0x1d, 7);
    set_targets(a, 0x2e, (cok_character *[]){t}, 1);
    game.spell_x = 10;
    game.spell_y = 10;
    game.vm.seed = seed_from(2, (const unsigned[]){100, 100, 100, 100, 46, 46});
    CHECK(c4_run(0x2e) && c4_count(t, 0x0d) == 1 && game.combat.clouds == NULL);
    battle_clear();

    a = holds_caster();
    c4_level(a, 3);
    game.combat.cells[10][10] = 0x1d;
    t = c4_target('T', 6, 6, 0);
    CHECK(cok_character_add_effect(t, 0x0d, 0, 5, false) != NULL);
    p = dispelc_cloud(10, 10, 0x1d, 7);
    set_targets(a, 0x2e, (cok_character *[]){t}, 1);
    game.spell_x = 10;
    game.spell_y = 10;
    game.vm.seed = seed_from(2, (const unsigned[]){100, 100, 100, 100, 47, 47});
    CHECK(c4_run(0x2e) && c4_count(t, 0x0d) == 1 && game.combat.clouds == p && p->age == 5);
    qcloud_reset();
    battle_clear();

    /* Nothing tried: the byte is not known to the port (an earlier spell left it): stopped before the draw, cited. */
    a = holds_caster();
    c4_level(a, 3);
    game.combat.cells[10][10] = 0x1d;
    p = dispelc_cloud(10, 10, 0x1d, 7);
    game.vm.seed = 5;
    CHECK(!dispelc_run(a, 10, 10, 5) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "7fd8:10d9") != NULL);
    CHECK(game.vm.seed == 5 && game.combat.clouds == p && p->age == 5);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    qcloud_reset();
    battle_clear();

    /* Equal levels, nothing tried: the chance is 50, no read: a roll of 50 takes it. */
    a = holds_caster();
    c4_level(a, 7);
    game.combat.cells[10][10] = 0x1d;
    dispelc_cloud(10, 10, 0x1d, 7);
    CHECK(dispelc_run(a, 10, 10, seed_from(1, (const unsigned[]){100, 50, 50})) && game.combat.clouds == NULL);
    battle_clear();
}

/* Part 39f (7fd8:1271's terrain test): a Blade Barrier (0x1b) and a pool (0x46) under the spell are never dispelled: the walk
 * draws nothing for them and the node (a Stinking Cloud at the spell's cell, of level 5 against 9) stays with its rounds. */
static void test_dispelc_kinds(void)
{
    qcloud_reset();
    cok_character *a = holds_caster();
    c4_level(a, 9);
    cok_combat_cloud *p = dispelc_cloud(10, 10, 0x1b, 5);
    game.combat.cells[10][10] = 0x1b;
    CHECK(dispelc_run(a, 10, 10, 77) && game.vm.seed == 77 && game.combat.clouds == p && p->age == 5);
    game.combat.cells[10][10] = 0x46;
    CHECK(dispelc_run(a, 10, 10, 77) && game.vm.seed == 77 && game.combat.clouds == p && p->age == 5);
    CHECK(game.combat.cells[10][10] == 0x46);
    qcloud_reset();
    battle_clear();
}

/* 7fd8:24f0, Dimension Door (0x53): the caster is erased and placed at the aimed cell (here 9, 5, empty), the screen centred
 * on it (margin 0: the view's corner 3 less), "teleports" said, and no draw. */
static void test_band_c7_door(void)
{
    cok_character *a = holds_caster();
    game.spell_x = 9;
    game.spell_y = 5;
    game.combat.view_x = 0;
    game.combat.view_y = 0;
    set_targets(a, 0x53, NULL, 0);
    game.vm.seed = 7;
    uint32_t want = 7;
    cok_tp_random(&want, 1000); /* the say's speed wait (speed 0: one draw) */
    CHECK(c4_run(0x53) && game.vm.seed == want);
    CHECK(cok_combat_x(&game.combat, a->record) == 9 && cok_combat_y(&game.combat, a->record) == 5);
    CHECK(game.combat.view_x == 6 && game.combat.view_y == 2); /* centred on 9, 5 */
    CHECK(LOGGED("teleports") && count_of("teleports") == 1);
    battle_clear();

    /* A placement past its tables (a size past the footprints' table: 5837:10bd reads beyond it) is undefined, as
     * queen_commands' undo: no "teleports". */
    a = holds_caster();
    game.spell_x = 9;
    game.spell_y = 5;
    set_targets(a, 0x53, NULL, 0);
    cok_field_set8(R->character, a->record, COK_FIELD_SIZE, 0x7f);
    CHECK(!c4_run(0x53) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "5837:10bd") != NULL);
    CHECK(!LOGGED("teleports"));
    battle_clear();
}

/* 7fd8:26b4, Fire Shield (0x55) for a computer member in battle (+0x18c): a d2 chooses (1 Hot, 2 Cold), no menu. */
static void test_band_c7_shield_computer(void)
{
    cok_character *a = holds_caster();
    a->record[0x18c] = 1;
    c7_script(""); /* a menu would read -1 and add nothing */
    game.vm.seed = seed_from(1, (const unsigned[]){2, 1, 1});
    CHECK(c4_run(0x55) && cok_character_find_effect(a, 0x32) != NULL && cok_character_find_effect(a, 0x70) != NULL);
    CHECK(cok_character_find_effect(a, 0x36) == NULL && count_of("is Protected") == 1);
    battle_clear();

    a = holds_caster();
    a->record[0x18c] = 1;
    c7_script("");
    game.vm.seed = seed_from(1, (const unsigned[]){2, 2, 2});
    CHECK(c4_run(0x55) && cok_character_find_effect(a, 0x36) != NULL && cok_character_find_effect(a, 0x32) == NULL);
    CHECK(cok_character_find_effect(a, 0x70) != NULL && count_of("is Protected") == 1);
    battle_clear();
}

/* 7fd8:26b4's menu (not a computer member): "Flame type: " with Hot and Cold by their first letters; Escape asks "Abort Spell"
 * (Yes ends the spell silently, No asks the flame again); the keys running out ends the run with nothing added. Cold says "is
 * Protected" too (a mutant that is silent fails). */
static void test_band_c7_shield_menu(void)
{
    cok_character *a = holds_caster();
    c7_script("H");
    CHECK(c4_run(0x55) && cok_character_find_effect(a, 0x32) != NULL && cok_character_find_effect(a, 0x70) != NULL);
    CHECK(count_of("is Protected") == 1 && c7_at == 1);
    battle_clear();

    a = holds_caster();
    c7_script("C");
    CHECK(c4_run(0x55) && cok_character_find_effect(a, 0x36) != NULL && cok_character_find_effect(a, 0x70) != NULL);
    CHECK(LOGGED("is Protected") && cok_character_find_effect(a, 0x32) == NULL);
    battle_clear();

    /* Escape, then Yes: the spell is gone; nothing added, nothing said, and the H after it is not read (the menu not
     * asked again). */
    a = holds_caster();
    c7_script("\x1b" "YH");
    CHECK(c4_run(0x55) && cok_character_find_effect(a, 0x32) == NULL && cok_character_find_effect(a, 0x36) == NULL);
    CHECK(cok_character_find_effect(a, 0x70) == NULL && !LOGGED("is Protected") && c7_at == 2);
    battle_clear();

    /* Escape, then No: the flame menu again, and Cold. */
    a = holds_caster();
    c7_script("\x1b" "NC");
    CHECK(c4_run(0x55) && cok_character_find_effect(a, 0x36) != NULL && c7_at == 3);
    battle_clear();

    /* The keys run out at the menu: the run ends with nothing added. */
    a = holds_caster();
    c7_script("");
    CHECK(c4_run(0x55) && cok_character_find_effect(a, 0x70) == NULL && cok_character_find_effect(a, 0x32) == NULL);
    battle_clear();
    game.keys.read = no_key;
}

/* 7fd8:26b4's Hot underwater (var 0x3c): refused, "That has no effect underwater!" on the bar, and the spell is gone; Cold is
 * not refused. */
static void test_band_c7_shield_underwater(void)
{
    cok_character *a = holds_caster();
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 1);
    c7_script("H");
    CHECK(c4_run(0x55) && cok_character_find_effect(a, 0x32) == NULL && cok_character_find_effect(a, 0x70) == NULL);
    CHECK(LOGGED("That has no effect underwater!") && c7_at == 1);
    c7_script("C");
    CHECK(c4_run(0x55) && cok_character_find_effect(a, 0x36) != NULL);
    cok_ecl_set_var(&game.vm, COK_VAR_RECORD_EFFECT, 0);
    battle_clear();
    game.keys.read = no_key;
}

/* d1: the kills (queen_band_d.c: 7fd8:2ebc, 2eee, 31cc, 344d, 41e7). The tests' copy of the rules puts COK_FX_DISPELLING on
 * row 0x65 (the drain's, cited as 093b in the real rules) and on row 0x22, which event 9 lists alone: a d20 of 1 calls the
 * test's hook game.effects.dispel (a counter, a slot swap, or a NULL). Each test's caster and target are duel()'s. */
static cok_rules d1_rules;
static cok_rules_effect d1_handlers[0x100];
static const uint8_t *d1_events[0x20];
static const uint8_t d1_on_nine[] = {0x22, 0};
static unsigned d1_calls;
static cok_character *d1_target;

static void d1_rules_set(void)
{
    const cok_rules_effects *E = &R->effects;
    CHECK(0x65 < E->count && 0x22 < E->count && E->count <= 0x100 && 9 < E->event_count && E->event_count <= 0x20);
    d1_rules = *R;
    memcpy(d1_handlers, E->handlers, E->count * sizeof *d1_handlers);
    d1_handlers[0x65] = (cok_rules_effect){.handler = COK_FX_DISPELLING};
    d1_handlers[0x22] = (cok_rules_effect){.handler = COK_FX_DISPELLING};
    for (unsigned e = 0; e < E->event_count; ++e) d1_events[e] = E->events[e];
    d1_events[9] = d1_on_nine;
    d1_rules.effects.handlers = d1_handlers;
    d1_rules.effects.events = d1_events;
    game.rules = game.effects.rules = &d1_rules;
}

static void d1_end(void)
{
    game.rules = game.effects.rules = R;
    game.effects.dispel = NULL;
    slot_to = NULL;
    slot_count = 0;
    battle_clear();
}

static bool d1_count(cok_effects *fx, void *context)
{
    (void)context;
    ++d1_calls;
    d1_target = fx->target != NULL ? *fx->target : NULL;
    return true;
}

static bool d1_null(cok_effects *fx, void *context)
{
    (void)context;
    *fx->target = NULL;
    return true;
}

/* Energy Drain (0x67): the caster's combat target is the first target's record, NULL allowed (a target written as it is, a
 * freed one too: 093b reads it). Effect 0x65 runs on the caster (the hook's target), once. Its real row (7e76:093b, part
 * 35b) drains the target of a level ("gets drained", class 1's level 3 to 2); a NULL target is nothing (no text); a freed
 * first target (&cok_arena_freed's record, in no list) is read by 17dd: undefined. A caster outside its combat record is
 * read through NULL (undefined). Mutants: the target left unwritten; 0x65 run on the first target. */
static void test_band_d1_drain(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    d1_rules_set();
    game.effects.dispel = d1_count;
    set_targets(a, 0x67, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    d1_calls = 0;
    d1_target = NULL;
    CHECK(c1_run(0x67) && d1_calls == 1 && d1_target == a && a->combat->target == t->record);
    game.spell_targets[1] = NULL;
    game.spell_target_count = 0;
    a->combat->target = t->record;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    d1_calls = 0;
    CHECK(c1_run(0x67) && d1_calls == 1 && a->combat->target == NULL);
    d1_end();

    duel(&a, &t);
    game.vm.mode = 5;
    set_targets(a, 0x67, (cok_character *[]){t}, 1);
    c6_reset();
    game.vm.seed = 1;
    cok_field_set8(R->character, t->record, COK_FIELD_KNIGHT_ORDER, 1); /* a knight of the Crown: a row of experience */
    CHECK(c1_run(0x67) && a->combat->target == t->record && LOGGED("gets drained"));
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, 1) == 2);
    game.spell_targets[1] = NULL;
    c6_reset();
    CHECK(c1_run(0x67) && a->combat->target == NULL && !LOGGED("gets drained"));
    game.spell_targets[1] = &cok_arena_freed;
    c6_reset();
    CHECK(!c1_run(0x67) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "093b") != NULL);
    game.spell_targets[1] = t;
    cok_combat_record *keep = a->combat;
    a->combat = NULL;
    c6_reset();
    CHECK(!c1_run(0x67) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "2ec7") != NULL);
    a->combat = keep;
    battle_clear();
}

/* Destruction (0x68): a kill of status 8 with no body and no active (cok_combat_kill), "is destroyed", no save. The quiet
 * bit (8 in +0xc8) gives "is unaffected" with the one wait's draw and no kill (not nothing, unlike Slay Living). A cancelled
 * amount (a 0x5c holder against pending 0x6f) is "is unaffected" too. The kill goes to the handler's redirected copy, and the
 * slot keeps its record (a redirect changes the copy only). A target NULL after event 9 is undefined (2f1d); the first
 * target NULL is undefined (DS:c5e3). Mutants: status 6; the quiet test dropped; the say unwaited; the slot redirected. */
static void test_band_d1_destruction(void)
{
    cok_character *a, *t, *t2;
    duel(&a, &t);
    set_targets(a, 0x68, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    CHECK(c1_run(0x68) && LOGGED("is destroyed") && !LOGGED("is unaffected"));
    CHECK(game.effects.rolls.damage_type == 0x48);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 8 &&
          cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0 && hit_points(t) == 0);
    battle_clear();

    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 8);
    set_targets(a, 0x68, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    uint32_t want = 1;
    cok_tp_random(&want, 1000); /* "is unaffected"'s wait, the only draw */
    CHECK(c1_run(0x68) && LOGGED("is unaffected") && !LOGGED("is destroyed") && game.vm.seed == want);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0 && hit_points(t) == 10);
    battle_clear();

    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x5c, 0, 0, true) != NULL);
    game.effects.rolls.pending = 0x6f;
    set_targets(a, 0x68, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    want = 1;
    cok_tp_random(&want, 1000);
    CHECK(c1_run(0x68) && LOGGED("is unaffected") && game.vm.seed == want);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0 && hit_points(t) == 10);
    battle_clear();

    duel(&a, &t);
    t2 = record('N', 1, 0);
    place(t2, 7, 5);
    cok_field_set8(R->character, t2->record, COK_FIELD_ACTIVE, 1);
    d1_rules_set();
    game.effects.dispel = swap_slot;
    slot_to = t2;
    slot_count = 0;
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, false) != NULL);
    set_targets(a, 0x68, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(c1_run(0x68) && game.spell_targets[1] == t);
    CHECK(cok_field_u8(R->character, t2->record, COK_FIELD_STATUS) == 8 &&
          cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0 && hit_points(t) == 10);
    d1_end();

    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, false) != NULL);
    d1_rules_set();
    game.effects.dispel = d1_null;
    set_targets(a, 0x68, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    c6_reset();
    CHECK(!c1_run(0x68) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "2f1d") != NULL);
    d1_end();

    duel(&a, &t);
    c6_reset();
    set_targets(a, 0x68, (cok_character *[]){t}, 1);
    game.spell_targets[1] = NULL;
    CHECK(!c1_run(0x68) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "c5e3") != NULL);
    battle_clear();
}

/* Disintegrate (0x6f): a failed save of type 4 kills (cok_combat_kill, status 6, "disintegrates") and every item goes,
 * readied ones too (their slots cleared); a saved one is "is unaffected" with the wait's draw and keeps its items; a
 * cancelled amount is the same with no save draw; a dead target is still stripped (the kill returns early). Mutants: the
 * items kept; the say unwaited; only the first item removed. */
static void test_band_d1_disintegrate(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    c5_item(t, 0x14, 1, 0, 0, 0);
    c5_item(t, 0x15, 0, 0, 0, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    set_targets(a, 0x6f, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    CHECK(c1_run(0x6f) && LOGGED("disintegrates") && t->item_count == 0);
    CHECK(game.effects.rolls.damage_type == 0x48);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6 && hit_points(t) == 0);
    for (unsigned i = 0; i < COK_ITEM_SLOTS; ++i) CHECK(t->slots[i] == 0);
    battle_clear();

    duel(&a, &t);
    c5_item(t, 0x14, 0, 0, 0, 0);
    c5_item(t, 0x15, 0, 0, 0, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 0);
    set_targets(a, 0x6f, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    uint32_t want = game.vm.seed;
    cok_dice(&want, 1, 20); /* the save */
    cok_tp_random(&want, 1000); /* "is unaffected"'s wait */
    CHECK(c1_run(0x6f) && LOGGED("is unaffected") && !LOGGED("disintegrates") && t->item_count == 2);
    CHECK(game.vm.seed == want && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    battle_clear();

    duel(&a, &t);
    c5_item(t, 0x14, 0, 0, 0, 0);
    CHECK(cok_character_add_effect(t, 0x5c, 0, 0, true) != NULL);
    game.effects.rolls.pending = 0x6f;
    set_targets(a, 0x6f, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    want = 1;
    cok_tp_random(&want, 1000);
    CHECK(c1_run(0x6f) && LOGGED("is unaffected") && t->item_count == 1 && game.vm.seed == want);
    battle_clear();

    duel(&a, &t);
    c5_item(t, 0x14, 0, 0, 0, 0);
    c5_item(t, 0x15, 0, 0, 0, 0);
    cok_field_set8(R->character, t->record, COK_FIELD_STATUS, 6);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    set_targets(a, 0x6f, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    CHECK(c1_run(0x6f) && t->item_count == 0);
    battle_clear();

    /* The save is type 4 with bonus 0, at its edge (seed 1's d20 is a 1, a failure whatever the throw): a d20 of 10
     * against save[4] 10 is made, against 11 failed, the other throws 0; the quiet bit changes nothing. Mutants: type 3;
     * bonus 1; a quiet test. */
    for (uint8_t need = 10; need <= 11; ++need) {
        duel(&a, &t);
        c5_item(t, 0x14, 0, 0, 0, 0);
        cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, need);
        cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 8);
        set_targets(a, 0x6f, (cok_character *[]){t}, 1);
        game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
        CHECK(c1_run(0x6f) && LOGGED("disintegrates") == (need == 11));
        CHECK(t->item_count == (need == 11 ? 0u : 1u));
        battle_clear();
    }
}

/* Flesh to Stone (0x72): a failed save of type 4 turns the target to stone (cok_combat_kill, status 7, "is turned to
 * stone"). A save, and a cancelled amount, are silent: a save draws its d20 only, a cancel nothing. Mutants: status 6; a
 * say on the save. */
static void test_band_d1_flesh(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    set_targets(a, 0x72, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    CHECK(c1_run(0x72) && LOGGED("is turned to stone") && !LOGGED("is unaffected"));
    CHECK(game.effects.rolls.damage_type == 0x40);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 7 && hit_points(t) == 0);
    battle_clear();

    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 0);
    set_targets(a, 0x72, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    uint32_t want = game.vm.seed;
    cok_dice(&want, 1, 20); /* the save only */
    CHECK(c1_run(0x72) && !LOGGED("turned") && !LOGGED("is unaffected") && game.vm.seed == want);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0 && hit_points(t) == 10);
    battle_clear();

    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x5c, 0, 0, true) != NULL);
    game.effects.rolls.pending = 0x6f;
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    set_targets(a, 0x72, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    CHECK(c1_run(0x72) && game.vm.seed == 1 && !LOGGED("turned") && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    battle_clear();

    /* The save's edge as Disintegrate's: a d20 of 10 against save[4] 10 is made, against 11 stone. Mutants: type 3;
     * bonus 1. */
    for (uint8_t need = 10; need <= 11; ++need) {
        duel(&a, &t);
        cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, need);
        set_targets(a, 0x72, (cok_character *[]){t}, 1);
        game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
        CHECK(c1_run(0x72) && (cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 7) == (need == 11));
        battle_clear();
    }
}

/* The item power 0x8a (41e7): no combat target, nothing (no draws); with one, two d6 are drawn, the first one's sum dead,
 * and the second d6 plus 9 is the damage from no save (target 30 hit points: 30 less the damage). The damage type is left as
 * it stands (0x40 here). Mutants: the first d6 used (the damage 10 more); one draw only; the damage type set to 8. */
static void test_band_d1_item_power(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    a->combat->target = NULL;
    set_targets(a, 0x8a, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    CHECK(c1_run(0x8a) && game.vm.seed == 1);
    battle_clear();

    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 30);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 30);
    a->combat->target = t->record;
    set_targets(a, 0x8a, (cok_character *[]){t}, 1);
    game.effects.rolls.damage_type = 0x40;
    game.effects.rolls.dice = 7;
    game.vm.seed = seed_from(2, (const unsigned[]){6, 1, 1, 6, 6, 6});
    CHECK(c1_run(0x8a) && hit_points(t) == 30 - (6 + 9) && game.effects.rolls.damage_type == 0x40);
    CHECK(game.effects.rolls.dice == 1); /* 199e's count (DS:b7f4) */
    battle_clear();

    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 30);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 30);
    a->combat->target = t->record;
    cok_combat_record *keep = a->combat;
    a->combat = NULL;
    c6_reset();
    set_targets(a, 0x8a, (cok_character *[]){t}, 1);
    CHECK(!c1_run(0x8a) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "41eb") != NULL);
    a->combat = keep;
    battle_clear();
}

/* d3: Death Spell (0x6e, queen_band_d.c's death_spell). A seed whose four draws (cok_dice, 4d20) sum to sum: the pool is twice
 * the sum, so a target dies when its weight is at most that. */
static uint32_t pool_seed(unsigned sum)
{
    for (uint32_t s = 1;; ++s) {
        uint32_t t = s;
        if (cok_dice(&t, 4, 20) == sum) return s;
    }
}

/* A Death Spell target of level and most hit points beside the caster's line (x, row 5), active, a monster. */
static cok_character *d3_target(char name, int8_t x, uint8_t level, uint8_t most)
{
    cok_character *t = record(name, 1, 0);
    place(t, x, 5);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, level);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, most);
    return t;
}

/* One target of level and most hit points, beside the caster's: whether it dies (status 6) to a Death Spell with the pool of
 * sum (4 draws). */
static bool death_one(uint8_t level, uint8_t most, unsigned sum)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, level);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, most);
    set_targets(a, 0x6e, (cok_character *[]){t}, 1);
    game.vm.seed = pool_seed(sum);
    CHECK(c1_run(0x6e));
    bool dead = cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6;
    battle_clear();
    return dead;
}

/* Event 9 hook for the weight test: the target's level goes to 9 (weight 162) once its event 9 runs (the d20 of 1 calls it). */
static bool d3_grow(cok_effects *fx, void *context)
{
    (void)context;
    if (fx->target != NULL && *fx->target != NULL)
        cok_field_set8(R->character, (*fx->target)->record, COK_FIELD_HIGHEST_LEVEL, 9);
    return true;
}

/* Death Spell (0x6e): every weight at its boundary. Levels 0-3 weigh 1, 2, 8, 8: a pool of 8 kills them all (the pool equal to
 * the weight kills). Levels 4-5 weigh 16 (a pool of 14 does not, 16 does); level 6 weighs 16 at 51 most hit points, 20 at 52
 * (18 and 20); levels 7-8 weigh 20; 9 and 0x80 weigh 162, which no pool reaches (160). The weight is unsigned: a pool of 160 kills
 * a level 7 (signed, 160 is -96 and would not). */
static void test_band_d3_death_weights(void)
{
    CHECK(death_one(0, 1, 4) && death_one(1, 1, 4) && death_one(2, 1, 4) && death_one(3, 1, 4));
    CHECK(!death_one(4, 1, 7) && death_one(4, 1, 8) && !death_one(5, 1, 7) && death_one(5, 1, 8));
    CHECK(death_one(6, 51, 8) && death_one(6, 51, 9) && !death_one(6, 52, 9) && death_one(6, 52, 10));
    CHECK(!death_one(7, 1, 9) && death_one(7, 1, 10) && death_one(7, 1, 80) && !death_one(8, 1, 9) && death_one(8, 1, 10));
    CHECK(!death_one(9, 1, 80) && !death_one(0x80, 1, 80));
}

/* Death Spell's pool in list order: a target too heavy is NULLed and a lighter one after it still dies; a target that takes the
 * pool below the next one's weight leaves that one NULLed (the pool is spent: two 16s need 32, a pool of 20 kills one). The
 * slot of a NULLed target is cleared; a dead one keeps its slot. */
static void test_band_d3_death_pool(void)
{
    cok_character *a, *t, *heavy, *light, *m1, *m2;
    duel(&a, &t);
    heavy = d3_target('H', 7, 9, 1);
    light = d3_target('L', 8, 0, 1);
    set_targets(a, 0x6e, (cok_character *[]){heavy, light}, 2);
    game.vm.seed = pool_seed(4);
    CHECK(c1_run(0x6e) && game.spell_targets[1] == NULL && game.spell_targets[2] == light);
    CHECK(cok_field_u8(R->character, light->record, COK_FIELD_STATUS) == 6 && LOGGED("drops dead"));
    CHECK(cok_field_u8(R->character, heavy->record, COK_FIELD_STATUS) == 0);
    battle_clear();

    duel(&a, &t);
    m1 = d3_target('M', 7, 4, 1);
    m2 = d3_target('N', 8, 4, 1);
    set_targets(a, 0x6e, (cok_character *[]){m1, m2}, 2);
    game.vm.seed = pool_seed(10);
    CHECK(c1_run(0x6e) && game.spell_targets[1] == m1 && game.spell_targets[2] == NULL);
    CHECK(cok_field_u8(R->character, m1->record, COK_FIELD_STATUS) == 6 &&
          cok_field_u8(R->character, m2->record, COK_FIELD_STATUS) == 0);
    battle_clear();
}

/* Death Spell's quiet target (+0xc8 & 8) and cancelled amount: NULLed, silent, the pool's four draws only. A target with a 0x5c
 * holder and the stale pending 0x6f has its amount cancelled (as Destruction's test). The images flag and the damage type 0x40
 * are set; rolls.dice is not written (cok_dice). */
static void test_band_d3_death_quiet(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 8);
    game.effects.rolls.images = 0;
    game.effects.rolls.damage_type = 0x21;
    game.effects.rolls.dice = 0x55;
    set_targets(a, 0x6e, (cok_character *[]){t}, 1);
    game.vm.seed = pool_seed(80);
    uint32_t want = game.vm.seed;
    cok_dice(&want, 4, 20);
    CHECK(c1_run(0x6e) && game.spell_targets[1] == NULL && !LOGGED("drops dead"));
    CHECK(game.vm.seed == want && game.effects.rolls.images == 1 && game.effects.rolls.damage_type == 0x40 &&
          game.effects.rolls.dice == 0x55);
    battle_clear();

    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x5c, 0, 0, true) != NULL);
    game.effects.rolls.pending = 0x6f;
    set_targets(a, 0x6e, (cok_character *[]){t}, 1);
    game.vm.seed = pool_seed(80);
    want = game.vm.seed;
    cok_dice(&want, 4, 20);
    CHECK(c1_run(0x6e) && game.spell_targets[1] == NULL && !LOGGED("drops dead") && game.vm.seed == want);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    game.effects.rolls.pending = 0;
    battle_clear();
}

/* Death Spell's event 9 may redirect the local copy (not the slot): the kill goes to the copy and the slot keeps its target. The
 * weight is the one read before event 9 (a level 0 target: 1), not the level the handler gives the target. Mutants: the weight read
 * after event 9 (the target's level 9 would make 162, and the pool of 8 would not kill); the slot used for the kill. */
static void test_band_d3_death_local(void)
{
    cok_character *a, *t, *t2;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, 0);
    d1_rules_set();
    game.effects.dispel = d3_grow;
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, false) != NULL);
    set_targets(a, 0x6e, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(5, (const unsigned[]){20, 1, 1, 20, 1, 1, 20, 1, 1, 20, 1, 1, 20, 1, 1});
    CHECK(c1_run(0x6e) && LOGGED("drops dead") && game.spell_targets[1] == t);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6);
    d1_end();
    game.effects.rolls.pending = 0;
    battle_clear();

    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, 0);
    t2 = record('X', 1, 0);
    place(t2, 7, 5);
    cok_field_set8(R->character, t2->record, COK_FIELD_ACTIVE, 1);
    d1_rules_set();
    game.effects.dispel = swap_slot;
    slot_to = t2;
    slot_count = 0;
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, false) != NULL);
    set_targets(a, 0x6e, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(5, (const unsigned[]){20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 1, 1});
    CHECK(c1_run(0x6e) && game.spell_targets[1] == t);
    CHECK(cok_field_u8(R->character, t2->record, COK_FIELD_STATUS) == 6 &&
          cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    d1_end();
    game.effects.rolls.pending = 0;
    battle_clear();
}

/* d3: Power Word Kill (0x7d, queen_band_d.c's power_word_kill). Two targets, the first of most hit points most1 and current hp
 * hp1, the second of most2: whether each dies. The damage type must be left as it is. */
static void pw_pair(uint8_t most1, uint8_t hp1, uint8_t most2, bool *dead1, bool *dead2)
{
    cok_character *a, *t, *f, *s;
    duel(&a, &t);
    f = d3_target('F', 7, 0, most1);
    cok_field_set8(R->character, f->record, COK_FIELD_HIT_POINTS, hp1);
    s = d3_target('S', 8, 0, most2);
    set_targets(a, 0x7d, (cok_character *[]){f, s}, 2);
    game.effects.rolls.damage_type = 0x55;
    game.effects.rolls.images = 0;
    game.vm.seed = 1;
    CHECK(c1_run(0x7d) && game.effects.rolls.images == 1 && game.effects.rolls.damage_type == 0x55);
    *dead1 = cok_field_u8(R->character, f->record, COK_FIELD_STATUS) == 6;
    *dead2 = cok_field_u8(R->character, s->record, COK_FIELD_STATUS) == 6;
    battle_clear();
}

/* The boundaries of most hit points: a first target of 11 to 60 alone (the second, of 5, lives); 61 leaves it to the group, where
 * the second dies alone; 10 is the group's (both die); a 200 is more than 60 (signed, it would be -56 and at most 10). */
static void test_band_d3_pw_bounds(void)
{
    bool dead1, dead2;
    pw_pair(11, 10, 5, &dead1, &dead2);
    CHECK(dead1 && !dead2);
    pw_pair(60, 10, 5, &dead1, &dead2);
    CHECK(dead1 && !dead2);
    pw_pair(61, 10, 5, &dead1, &dead2);
    CHECK(!dead1 && dead2);
    pw_pair(10, 10, 5, &dead1, &dead2);
    CHECK(dead1 && dead2);
    pw_pair(200, 10, 5, &dead1, &dead2);
    CHECK(!dead1 && dead2);
    pw_pair(10, 10, 61, &dead1, &dead2);
    CHECK(dead1 && !dead2);
}

/* The branch reads most hit points (+0x89), not the current: a first target of most 30 at 5 hit points is the alone one (the
 * second, of 5, lives), where its current 5 would send both to the group. */
static void test_band_d3_pw_most(void)
{
    bool dead1, dead2;
    pw_pair(30, 5, 5, &dead1, &dead2);
    CHECK(dead1 && !dead2);
}

/* The group skips NULL targets and those of more than 10 most hit points; no targets draw nothing and set the images flag. */
static void test_band_d3_pw_group(void)
{
    cok_character *a, *t, *x, *y;
    duel(&a, &t);
    x = d3_target('X', 7, 0, 5);
    y = d3_target('Y', 8, 0, 50);
    set_targets(a, 0x7d, (cok_character *[]){NULL, x, y}, 3);
    game.vm.seed = 1;
    CHECK(c1_run(0x7d) && game.spell_targets[1] == NULL && game.spell_targets[2] == x && game.spell_targets[3] == y);
    CHECK(cok_field_u8(R->character, x->record, COK_FIELD_STATUS) == 6 &&
          cok_field_u8(R->character, y->record, COK_FIELD_STATUS) == 0);
    battle_clear();

    duel(&a, &t);
    game.effects.rolls.images = 0;
    game.vm.seed = 1;
    set_targets(a, 0x7d, (cok_character *[]){t}, 0);
    CHECK(c1_run(0x7d) && game.effects.rolls.images == 1 && game.vm.seed == 1);
    battle_clear();
}

/* Event 9 may redirect the slot: the first target's slot then holds the other target, which is the one slain (the slot is read
 * again after event 9). A local copy would slay the first. The d20 of 1 (the stale 0x22 holder) calls the hook. */
static void test_band_d3_pw_slot(void)
{
    cok_character *a, *t, *t2;
    duel(&a, &t);
    t2 = record('X', 1, 0);
    place(t2, 7, 5);
    cok_field_set8(R->character, t2->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 30);
    d1_rules_set();
    game.effects.dispel = swap_slot;
    slot_to = t2;
    slot_count = 0;
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, false) != NULL);
    set_targets(a, 0x7d, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(c1_run(0x7d) && game.spell_targets[1] == t2 && game.effects.rolls.amount16 == 0xff); /* review: the amount 0xff */
    CHECK(cok_field_u8(R->character, t2->record, COK_FIELD_STATUS) == 6 &&
          cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    d1_end();
    battle_clear();

    /* A slot NULLed by event 9 (the hook) with the amount left: read through NULL (3f09). */
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 30);
    d1_rules_set();
    game.effects.dispel = d1_null;
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, false) != NULL);
    set_targets(a, 0x7d, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    c6_reset();
    CHECK(!c1_run(0x7d) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "3f09") != NULL);
    d1_end();
    battle_clear();
}

/* d3: the item power 0x8b (stone_gaze, 7fd8:4250). Repo tests only. A d20 of 10 (seed) against a throw
 * of 10 saves (total equal), 11 is turned; a natural 1 is not used here. Type 4 at 21 is the wrong save: a type 4 mutant fails. */
static void test_band_d3_gaze(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 1, 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 21);
    set_targets(a, 0x8b, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    CHECK(c1_run(0x8b) && !LOGGED("is turned to stone") && !LOGGED("reflects"));
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0 && game.effects.rolls.target == t->record);
    battle_clear();

    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 1, 11);
    set_targets(a, 0x8b, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    CHECK(c1_run(0x8b) && LOGGED("is turned to stone") && game.effects.rolls.target == t->record);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 7 &&
          cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0 && hit_points(t) == 0);
    battle_clear();

    /* Holding 0x4f: a failed save is nothing (no stone, no text). */
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x4f, 0, 0, false) != NULL);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 1, 11);
    set_targets(a, 0x8b, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    CHECK(c1_run(0x8b) && !LOGGED("is turned to stone") && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    battle_clear();

    /* Holding 0x7e: the save's event 0x0c runs its row (78e4:2117, part 35a). With no damage type 0x10 (the type 0 here) the
     * roll stays the d20's 10 and the save fails (throw 11): the 0x7e test leaves the holder, no stone, no text. With type 0x10
     * the roll is 0x14 and the save is made. */
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x7e, 0, 0, false) != NULL);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 1, 11);
    set_targets(a, 0x8b, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    c6_reset();
    game.effects.rolls.damage_type = 0;
    CHECK(c1_run(0x8b) && game.effects.rolls.save_made == 0 && game.effects.rolls.save_roll == 10);
    CHECK(!LOGGED("is turned to stone") && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    battle_clear();
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x7e, 0, 0, false) != NULL);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 1, 11);
    set_targets(a, 0x8b, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    c6_reset();
    game.effects.rolls.damage_type = 0x10;
    CHECK(c1_run(0x8b) && game.effects.rolls.save_made == 1 && game.effects.rolls.save_roll == 0x14);
    CHECK(!LOGGED("is turned to stone") && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    game.effects.rolls.damage_type = 0;
    battle_clear();

    /* Holding 0x48 reflects it: "reflects it!" on the target, then the caster is the victim (its throw 21 fails the roll of 10),
     * turned to stone, and the target is not. rolls.target is the caster's record at the end. Mutants: no reflection swap (the
     * target would save and be left alone), a save of type 4 (the caster's type 4 is 0). */
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x48, 0, 0, true) != NULL);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SAVING_THROW, 1, 21);
    set_targets(a, 0x8b, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    waits = 0;
    game.hooks.delay = wait_spy;
    CHECK(c1_run(0x8b) && LOGGED("reflects it!") && LOGGED("is turned to stone") && game.effects.rolls.target == a->record);
    CHECK(waits > 0 && wait_ms[0] == 90); /* the missile's first frame: 2 x its delay 0x2d ms (no missile: the kill's 10 first) */
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_STATUS) == 7 &&
          cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    battle_clear();

    /* A first target NULL: read through NULL (4279). */
    duel(&a, &t);
    set_targets(a, 0x8b, (cok_character *[]){NULL}, 1);
    c6_reset();
    CHECK(!c1_run(0x8b) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "4279") != NULL);
    battle_clear();
}

/* d3: the item power 0x8c (stone_self, 7fd8:4369). Repo tests only (16f7 readies it, part 50b). In mode 5 the caster is turned to
 * stone: "is turned to stone" (row 10), status word 7, inactive, no hit points, the stone tile (the kill's arena). A caster of
 * status 6-8 keeps its status and its active flag: the text only. Mutant: no 6-8 guard (status 6 would become 7, and active 0). */
static void test_band_d3_stone_self(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    game.vm.character = a->record;
    game.effects.rolls.spell = 0x8c;
    game.vm.seed = 1;
    uint8_t only = cok_data_u8_at(R->data, COK_DATA_BATTLE_ONLY, 0); /* the battle's first effect id: lost in battle */
    CHECK(cok_character_add_effect(a, only, 0, 0, false) != NULL);
    CHECK(c1_run(0x8c) && LOGGED("is turned to stone") && cok_character_find_effect(a, only) == NULL);
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_STATUS) == 7 &&
          cok_field_u8(R->character, a->record, COK_FIELD_ACTIVE) == 0 && hit_points(a) == 0);
    battle_clear();

    for (uint8_t status = 6; status <= 8; ++status) {
        duel(&a, &t);
        game.vm.mode = 5;
        game.vm.character = a->record;
        cok_combat_set_field_word(R, a->record, COK_FIELD_STATUS, status);
        log_text[0] = '\0';
        CHECK(c1_run(0x8c) && LOGGED("is turned to stone") && !LOGGED("is slain"));
        CHECK(cok_field_u8(R->character, a->record, COK_FIELD_STATUS) == status &&
              cok_field_u8(R->character, a->record, COK_FIELD_ACTIVE) == 1);
        battle_clear();
    }

    /* No character selected: read through NULL (DS:ad67, 4369). */
    duel(&a, &t);
    game.vm.character = NULL;
    c6_reset();
    CHECK(!c1_run(0x8c) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "4369") != NULL);
    battle_clear();
}

/* d3 review: Power Word Kill's cancelled amount (a 0x5c holder with the stale pending 0x6f, as Death Spell's quiet test). The first
 * target alone (most 30) cancelled is left, and the group does not run after it (the second, of 5, lives: 3eee-3ef5 returns); in
 * the group a cancelled one is skipped and the next still dies, the amount word 0xff after its event 9. Mutants: the cancel
 * ignored (first or group); the first branch falling to the group; another amount. */
static void test_band_d3_pw_cancel(void)
{
    cok_character *a, *t, *f, *s;
    duel(&a, &t);
    f = d3_target('F', 7, 0, 30);
    s = d3_target('S', 8, 0, 5);
    CHECK(cok_character_add_effect(f, 0x5c, 0, 0, true) != NULL);
    game.effects.rolls.pending = 0x6f;
    set_targets(a, 0x7d, (cok_character *[]){f, s}, 2);
    game.vm.seed = 1;
    log_text[0] = '\0';
    CHECK(c1_run(0x7d) && !LOGGED("is slain"));
    CHECK(cok_field_u8(R->character, f->record, COK_FIELD_STATUS) == 0 &&
          cok_field_u8(R->character, s->record, COK_FIELD_STATUS) == 0);
    battle_clear();

    duel(&a, &t);
    f = d3_target('F', 7, 0, 5);
    s = d3_target('S', 8, 0, 5);
    CHECK(cok_character_add_effect(f, 0x5c, 0, 0, true) != NULL);
    game.effects.rolls.pending = 0x6f;
    set_targets(a, 0x7d, (cok_character *[]){f, s}, 2);
    game.vm.seed = 1;
    CHECK(c1_run(0x7d) && game.effects.rolls.amount16 == 0xff);
    CHECK(cok_field_u8(R->character, f->record, COK_FIELD_STATUS) == 0 &&
          cok_field_u8(R->character, s->record, COK_FIELD_STATUS) == 6);
    game.effects.rolls.pending = 0;
    battle_clear();
}

/* d3 review: the group's event 9 runs on the slot too (3f4d-3f5e pushes &t[i]): a target of 5 whose event 9 puts the other in
 * its slot has that one slain (the slot read again at 3f81). Mutant: a local copy in the group. */
static void test_band_d3_pw_group_slot(void)
{
    cok_character *a, *t, *t2;
    duel(&a, &t);
    t2 = record('X', 1, 0);
    place(t2, 7, 5);
    cok_field_set8(R->character, t2->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 5);
    d1_rules_set();
    game.effects.dispel = swap_slot;
    slot_to = t2;
    slot_count = 0;
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, false) != NULL);
    set_targets(a, 0x7d, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(c1_run(0x7d) && game.spell_targets[1] == t2);
    CHECK(cok_field_u8(R->character, t2->record, COK_FIELD_STATUS) == 6 &&
          cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    d1_end();
}

/* d3 review: Death Spell reads the quiet bit from the local copy after event 9 (316c): a target redirected to a quiet one is
 * NULLed and nobody dies; the amount word is 100. Mutant: the quiet bit read from the slot (the first target, not quiet: the
 * redirected one would die). */
static void test_band_d3_death_quiet_copy(void)
{
    cok_character *a, *t, *t2;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL, 0);
    t2 = record('X', 1, 0);
    place(t2, 7, 5);
    cok_field_set8(R->character, t2->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8_at(R->character, t2->record, COK_FIELD_CREATURE_FLAGS, 1, 8);
    d1_rules_set();
    game.effects.dispel = swap_slot;
    slot_to = t2;
    slot_count = 0;
    CHECK(cok_character_add_effect(t, 0x22, 0, 0, false) != NULL);
    set_targets(a, 0x6e, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(5, (const unsigned[]){20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 20, 1, 1});
    log_text[0] = '\0';
    CHECK(c1_run(0x6e) && game.spell_targets[1] == NULL && !LOGGED("drops dead") && game.effects.rolls.amount16 == 100);
    CHECK(cok_field_u8(R->character, t2->record, COK_FIELD_STATUS) == 0 &&
          cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 0);
    d1_end();
}

/* d3 review: 0x8c's status is a word (438f, 43a8): a status word 0x0106 is not 6-8, so the caster is stoned and the word is 7 (the
 * high byte cleared). It is not cok_combat_kill: a holder of 0x9a (event 0x0d's list, its row unported) is stoned with no stop.
 * The arena kill lays the body. Mutants: the status read or written as a byte; cok_combat_kill in its place; no arena kill. */
static void test_band_d3_stone_self_word(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    game.vm.character = a->record;
    cok_combat_set_field_word(R, a->record, COK_FIELD_STATUS, 0x106);
    CHECK(cok_character_add_effect(a, 0x9a, 0, 0, false) != NULL);
    c6_reset();
    CHECK(c1_run(0x8c) && LOGGED("is turned to stone"));
    CHECK(cok_combat_field_word(R, a->record, COK_FIELD_STATUS) == 7 &&
          cok_field_u8(R->character, a->record, COK_FIELD_ACTIVE) == 0 && hit_points(a) == 0);
    CHECK(game.combat.bodies == 1 && game.combat.body[0].character == a);
    battle_clear();
}

/* d4: Prot. from Fire (queen_band_d.c: 7fd8:301a). A ranger target (its own class level at +0xa9 above 0) takes 0x77, the
 * fire absorb, valued at the caster's level for 0x6d uncapped: a caster ranger 40 gives 33 (capped, 31), no minutes. A target
 * that is no ranger takes 0x14 (value 0, the spell's duration, 0 minutes), whatever the caster's level; the target's level
 * decides, not the caster's (a caster of 0 with a ranger target gives 0x77 at 6, the caster not a caster). "is Protected"
 * each. No target: nothing, no stop. A record freed since: undefined. Mutants: the caster's level tested for the ranger; the
 * value capped; the ranger test dropped (0x77 always); the NULL target a stop. */
static void test_band_d4_prot_fire(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 4, 40);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, 4, 1);
    set_targets(a, 0x6d, (cok_character *[]){t}, 1);
    uint8_t lv = 0;
    CHECK(queen_spell_level(&game, 0x6d, false, &lv) && lv == 33);
    game.effects.rolls.images = 0; /* 301a never writes DS:c280 (PW Stun and Blind do) */
    CHECK(run_handler(0x6d) && LOGGED("is Protected") && game.effects.rolls.images == 0);
    cok_effect *e = cok_character_find_effect(t, 0x77);
    CHECK(e != NULL && e->value == 33 && e->duration == 0 && !e->on_remove && cok_character_find_effect(t, 0x14) == NULL);
    clear_effect(t, 0x77);

    /* The target's level, not the caster's: a caster of 0 (not a caster: level 6) and a ranger target of 1 take 0x77 at 6. */
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 4, 0);
    CHECK(queen_spell_level(&game, 0x6d, false, &lv) && lv == 6);
    log_text[0] = '\0';
    CHECK(run_handler(0x6d) && LOGGED("is Protected"));
    e = cok_character_find_effect(t, 0x77);
    CHECK(e != NULL && e->value == 6 && e->duration == 0 && !e->on_remove);
    clear_effect(t, 0x77);

    /* A caster of 40 with a target that is no ranger: 0x14, value 0, duration 0 (no 0x77). */
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 4, 40);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, 4, 0);
    log_text[0] = '\0';
    CHECK(run_handler(0x6d) && LOGGED("is Protected"));
    e = cok_character_find_effect(t, 0x14);
    CHECK(e != NULL && e->value == 0 && e->duration == 0 && !e->on_remove && cok_character_find_effect(t, 0x77) == NULL);
    clear_effect(t, 0x14);

    /* No target: nothing (no text, no node, no stop). */
    game.spell_targets[1] = NULL;
    game.spell_target_count = 1;
    log_text[0] = '\0';
    CHECK(run_handler(0x6d) && !LOGGED("is Protected") && cok_character_find_effect(t, 0x14) == NULL);

    /* A record freed since is undefined (queen_first_target's convention; the original reads it where the heap put it). */
    game.spell_targets[1] = &cok_arena_freed;
    CHECK(!run_handler(0x6d) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "301a") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.vm.character = NULL;
    battle_clear();
}

/* d4: PW Stun (queen_band_d.c: 7fd8:3569). One image. The rounds by the target's hit points: 1 and 30 are 4d4, 31 and 60 are
 * 2d4, 61 and 90 are 1d4; 0 and 91 are none, with no draw, no node and no text. The seed after the handler is the seed after
 * exactly that band's dice, so a count off by one shows. The node is 0x6a for the rounds, "is STUNNED", its value the caster's
 * level capped (a mage of 40: 31, uncapped 40), and the holder's turn ends at event 7 (the held row, 1af9). Mutants: the band
 * boundary off by one (31 rolls 4d4); the level uncapped; a node for 0 rounds. */
static void test_band_d4_pw_stun(void)
{
    game.vm.mode = 5; /* the battle */
    game.effects.in_battle = true;
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 5, 40);
    set_targets(a, 0x75, (cok_character *[]){t}, 1);
    uint8_t lv = 0;
    CHECK(queen_spell_level(&game, 0x75, false, &lv) && lv == 40);
    CHECK(queen_spell_level(&game, 0x75, true, &lv) && lv == 31);
    /* Every d4 of the seed is a 4, so the rounds are 4 a die: 16 for 4d4, 8 for 2d4, 4 for 1d4 (a count off by one shows).
     * The text's flash and wait draw after the dice, so the seed is not compared here. */
    static const struct {
        uint8_t hp, sum;
    } bands[] = {{1, 16}, {30, 16}, {31, 8}, {60, 8}, {61, 4}, {90, 4}};
    static const unsigned fours[] = {4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4};
    for (size_t i = 0; i < sizeof bands / sizeof *bands; ++i) {
        set_hit_points(t, bands[i].hp, 100);
        game.vm.seed = seed_from(4, fours);
        game.effects.rolls.images = 0; /* so the handler's own 1 (3569's DS:c280) shows */
        log_text[0] = '\0';
        CHECK(run_handler(0x75) && LOGGED("is STUNNED") && game.effects.rolls.images == 1);
        cok_effect *e = cok_character_find_effect(t, 0x6a);
        CHECK(e != NULL && e->duration == bands[i].sum && e->value == 31 && !e->on_remove);
        if (i == 1) {
            /* The held row ends the holder's turn at event 7 (test_held_ends_turn's check, on this node). */
            cok_combat_record *cr = t->combat;
            cr->initiative = 3;
            cr->spell = 2;
            cr->guarding = 7;
            cr->movement = 8;
            CHECK(cok_effects_dispatch(&game.effects, t, 7) && game.vm.status == COK_ECL_OK);
            CHECK(cr->initiative == 0 && cr->spell == 0 && cr->guarding == 0 && cr->movement == 0);
        }
        clear_effect(t, 0x6a);
    }
    /* 0 and 91 and up: no rounds, no draw, no node, no text. */
    static const uint8_t none[] = {0, 91, 200};
    for (size_t i = 0; i < sizeof none / sizeof *none; ++i) {
        set_hit_points(t, none[i], 100);
        game.vm.seed = 7;
        log_text[0] = '\0';
        CHECK(run_handler(0x75) && game.vm.seed == 7 && cok_character_find_effect(t, 0x6a) == NULL && !LOGGED("is STUNNED"));
    }
    game.effects.in_battle = false;
    game.vm.character = NULL;
    battle_clear();
}

/* A record for a blindness target: its maximum hit points (+0x89) and its cell. */
static cok_character *blind_target(char name, int8_t x, int8_t y, uint8_t max)
{
    cok_character *c = record(name, 0, 0);
    place(c, x, y);
    cok_field_set8(R->character, c->record, COK_FIELD_MAX_HIT_POINTS, max);
    return c;
}

/* d4: PW Blind (queen_band_d.c: 7fd8:396a). One image. Two walks over the targets while the sum of their maximum hit points
 * is at most 100: a target over 100 is skipped, and so is one that would take the sum over 100 (a 22 after 78 is taken, a 1
 * after 100 is not); a later small one is taken after a skipped one (50 after 120, then 40 after 60 skipped). The second walk
 * gives 0x21 ("is blinded", for no minutes) to each target taken, once. One d4 is drawn between the walks: with no target the
 * seed is one die on. No target (NULL): undefined (3994). Mutants: the cap at 99 (78 then 22 skipped); the cap's sum test
 * as >=; no draw between the walks; the add in the first walk too; a skipped target blinded. */
static void test_band_d4_pw_blind(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 78);
    cok_character *u = blind_target('U', 1, 1, 78);
    cok_character *v = blind_target('V', 1, 3, 120);
    cok_character *w = blind_target('W', 1, 5, 50);
    cok_character *x = blind_target('X', 1, 7, 60);
    cok_character *y = blind_target('Y', 1, 9, 40);
    cok_character *z = blind_target('Z', 1, 11, 22);
    cok_character *q = blind_target('Q', 1, 13, 1);

    /* 78 and 78: the first only (78 + 78 is over 100). */
    set_targets(a, 0x7b, (cok_character *[]){t, u}, 2);
    game.effects.rolls.images = 0; /* so the handler's own 1 (396a's DS:c280) shows */
    log_text[0] = '\0';
    CHECK(run_handler(0x7b) && game.effects.rolls.images == 1);
    CHECK(cok_character_find_effect(t, 0x21) != NULL && cok_character_find_effect(u, 0x21) == NULL && count_of("is blinded") == 1);
    cok_effect *e = cok_character_find_effect(t, 0x21);
    CHECK(e->duration == 0 && e->value == 0 && !e->on_remove);
    clear_effect(t, 0x21);

    /* 120 (skipped), 50 (taken, the sum 50), 60 (110: skipped), 40 (90: taken). */
    set_targets(a, 0x7b, (cok_character *[]){v, w, x, y}, 4);
    log_text[0] = '\0';
    CHECK(run_handler(0x7b) && count_of("is blinded") == 2);
    CHECK(cok_character_find_effect(v, 0x21) == NULL && cok_character_find_effect(w, 0x21) != NULL &&
          cok_character_find_effect(x, 0x21) == NULL && cok_character_find_effect(y, 0x21) != NULL);
    clear_effect(w, 0x21);
    clear_effect(y, 0x21);

    /* 78, 22 (exactly 100: taken), 1 (101: skipped). */
    set_targets(a, 0x7b, (cok_character *[]){t, z, q}, 3);
    log_text[0] = '\0';
    CHECK(run_handler(0x7b) && count_of("is blinded") == 2);
    CHECK(cok_character_find_effect(t, 0x21) != NULL && cok_character_find_effect(z, 0x21) != NULL &&
          cok_character_find_effect(q, 0x21) == NULL);
    clear_effect(t, 0x21);
    clear_effect(z, 0x21);

    /* No target: the one draw still happens (d4 drawn, the walks add nothing). */
    set_targets(a, 0x7b, (cok_character *[]){t}, 0);
    game.vm.seed = 5;
    uint32_t want = 5;
    (void)cok_dice(&want, 1, 4);
    CHECK(run_handler(0x7b) && game.vm.seed == want && game.effects.rolls.images == 1);

    /* A NULL first target is read through NULL: undefined. */
    set_targets(a, 0x7b, (cok_character *[]){NULL}, 1);
    CHECK(!run_handler(0x7b) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "3994") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.vm.character = NULL;
    battle_clear();
}

/* d5: Mass Charm (queen_band_d.c: 7fd8:372b). An enemy is charmed when flag 2 of byte 1 of its creature flags is set (byte 0 does
 * not count) and it is not on the caster's side; otherwise it is "is unaffected" (one wait draw). A charmable target that fails
 * its save (type 4, bonus -2: a d20 of 11 fails against 10, 12 is made) takes effect 0x0b, on remove, its value the caster's
 * level (6 here, a non-caster) with the caster's side in bit 7, and the charm's run follows. The cap is the caster's level
 * uncapped, doubled: a target over the sum is passed over with no text, a smaller one after it may fit, and the walk ends at the
 * cap exactly (the targets hold 0x76, so every save fails). A class 5 of 40 makes the cap 80 and the value 31 (capped).
 * Mutants: byte 0 for byte 1; the bonus 0; the side test dropped; `>=` in the cap; a skip that ends the walk; the capped level
 * in the cap; no run; done never set; an unaffected or NULL target ending the walk; the level read signed; the run only when
 * not saved. */
static void test_band_d5_mass_charm(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    uint8_t lv = 0;
    uint32_t want = 0;

    /* Flag 2 of byte 0 only: unaffected, one wait draw, no charm. */
    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 2);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 0);
    set_targets(a, 0x78, (cok_character *[]){t}, 1);
    CHECK(queen_spell_level(&game, 0x78, false, &lv) && lv == 6);
    game.effects.rolls.images = 0;
    game.vm.seed = 1;
    want = 1;
    cok_tp_random(&want, 1000);
    CHECK(run_handler(0x78) && LOGGED("is unaffected") && cok_character_find_effect(t, 0x0b) == NULL);
    CHECK(game.vm.seed == want && game.effects.rolls.images == 1);
    battle_clear();

    /* Flag 2 of byte 1, the save at its edge (type 4 at 10, bonus -2, no save bonus): a d20 of 11 fails (9), 12 is made (10). */
    for (uint8_t d = 11; d <= 12; ++d) {
        duel(&a, &t);
        cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
        cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
        cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 0);
        set_targets(a, 0x78, (cok_character *[]){t}, 1);
        game.vm.seed = seed_from(1, (const unsigned[]){20, d, d});
        log_text[0] = '\0';
        CHECK(run_handler(0x78) && game.vm.status == COK_ECL_OK);
        cok_effect *e = cok_character_find_effect(t, 0x0b);
        CHECK((e != NULL) == (d == 11));
        if (d == 11) {
            CHECK(LOGGED("is charmed") && !LOGGED("is Unaffected") && e->on_remove && e->duration == 0);
            CHECK((e->value & 0x1f) == 6 && (e->value & 0x80) == 0 && computer(t) == 1);
        } else {
            CHECK(LOGGED("is Unaffected") && !LOGGED("is charmed"));
        }
        battle_clear();
    }

    /* A target that saves (d20 12) but already holds 0x0b (value 5, not yet taken hold) is still run (383f: the find after the
     * add, whatever the save): the node takes hold (0x65: its side 1 in bit 6, and 0x20) and the target turns computer. */
    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 0);
    set_npc(t, 0, 0);
    cok_effect *pre = cok_character_add_effect(t, 0x0b, 0, 0x05, true);
    CHECK(pre != NULL);
    set_targets(a, 0x78, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    log_text[0] = '\0';
    CHECK(run_handler(0x78) && LOGGED("is Unaffected") && !LOGGED("is charmed"));
    CHECK(cok_character_find_effect(t, 0x0b) == pre && pre->value == 0x65 && computer(t) == 1);
    battle_clear();

    /* The same side (the caster's word at +0x66 equal to the target's), with flag 2: unaffected, one wait draw. */
    duel(&a, &t);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
    set_side(t, side_of(a));
    set_targets(a, 0x78, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    want = 1;
    cok_tp_random(&want, 1000);
    log_text[0] = '\0';
    CHECK(run_handler(0x78) && LOGGED("is unaffected") && cok_character_find_effect(t, 0x0b) == NULL);
    CHECK(game.vm.seed == want);
    battle_clear();

    /* The caster on side 1 (its byte +0x66 set: the value's bit 7) against an enemy on side 0, failing its save. */
    duel(&a, &t);
    set_side(a, 1);
    set_side(t, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 0);
    set_targets(a, 0x78, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 11, 11});
    CHECK(run_handler(0x78) && game.vm.status == COK_ECL_OK);
    cok_effect *e = cok_character_find_effect(t, 0x0b);
    CHECK(e != NULL && (e->value & 0x80) != 0 && (e->value & 0x1f) == 6);
    battle_clear();

    /* The cap: 6 doubled is 12. Four enemies that fail every save (0x76 rolls 1): A (9) is taken; B (5) would make 14, passed
     * over with no text; C (3) makes 12, taken (D (1) would not fit either: the walk's end at the cap is the next case's). */
    duel(&a, &t);
    cok_character *ta = blind_target('A', 1, 1, 20), *tb = blind_target('B', 1, 3, 20);
    cok_character *tc = blind_target('C', 1, 5, 20), *td = blind_target('D', 1, 7, 20);
    cok_character *cap[] = {ta, tb, tc, td};
    const uint8_t hd[] = {9, 5, 3, 1};
    for (unsigned i = 0; i < 4; ++i) {
        set_side(cap[i], 1);
        cok_field_set8_at(R->character, cap[i]->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
        cok_field_set8(R->character, cap[i]->record, COK_FIELD_HIGHEST_LEVEL, hd[i]);
        CHECK(cok_character_add_effect(cap[i], 0x76, 0, 0, false) != NULL);
    }
    set_targets(a, 0x78, cap, 4);
    game.vm.seed = 1;
    log_text[0] = '\0';
    CHECK(run_handler(0x78) && count_of("is charmed") == 2 && !LOGGED("is unaffected"));
    CHECK(cok_character_find_effect(ta, 0x0b) != NULL && cok_character_find_effect(tb, 0x0b) == NULL &&
          cok_character_find_effect(tc, 0x0b) != NULL && cok_character_find_effect(td, 0x0b) == NULL);
    battle_clear();

    /* The walk's order and its end: an unaffected one (the caster's side) and a NULL are passed over, not ends; the walk ends
     * when the sum is the cap (done), so a later level 0 (which would fit: 12 + 0) is not taken and a later one on the
     * caster's side is not said. The level is unsigned (+0x91, 37b7): 0x90 is over the cap, not -0x70.
     * [U, NULL, H 0x90, A 9, B 5, C 3, D 0, V]: A and C charmed, U said once, H passed over, D and V not reached. */
    duel(&a, &t);
    cok_character *tu = blind_target('U', 1, 1, 20), *wa = blind_target('W', 1, 3, 20);
    cok_character *wb = blind_target('X', 1, 5, 20), *wc = blind_target('Y', 1, 7, 20);
    cok_character *wd = blind_target('Z', 1, 9, 20), *tv = blind_target('V', 1, 11, 20);
    cok_character *wh = blind_target('Q', 1, 13, 20);
    cok_character *walk[] = {tu, NULL, wh, wa, wb, wc, wd, tv};
    const uint8_t whd[] = {1, 0, 0x90, 9, 5, 3, 0, 1};
    for (unsigned i = 0; i < 8; ++i) {
        if (walk[i] == NULL) continue;
        set_side(walk[i], i == 0 || i == 7 ? side_of(a) : 1);
        cok_field_set8_at(R->character, walk[i]->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
        cok_field_set8(R->character, walk[i]->record, COK_FIELD_HIGHEST_LEVEL, whd[i]);
        CHECK(cok_character_add_effect(walk[i], 0x76, 0, 0, false) != NULL);
    }
    set_targets(a, 0x78, walk, 8);
    game.vm.seed = 1;
    log_text[0] = '\0';
    CHECK(run_handler(0x78) && count_of("is charmed") == 2 && count_of("is unaffected") == 1);
    CHECK(cok_character_find_effect(wa, 0x0b) != NULL && cok_character_find_effect(wb, 0x0b) == NULL &&
          cok_character_find_effect(wc, 0x0b) != NULL && cok_character_find_effect(wd, 0x0b) == NULL &&
          cok_character_find_effect(tu, 0x0b) == NULL && cok_character_find_effect(tv, 0x0b) == NULL &&
          cok_character_find_effect(wh, 0x0b) == NULL);
    battle_clear();

    /* The cap is the uncapped level: a class 5 of 40 gives 40 (the cap 80; the value is 31, capped). A target of 70 is taken
     * (the capped cap, 62, would pass it over); a target of 10 makes 80 (the one of 1 after it would not fit). */
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 5, 40);
    cok_character *big = blind_target('G', 1, 1, 20), *small = blind_target('H', 1, 3, 20);
    cok_character *after = blind_target('I', 1, 5, 20);
    cok_character *mage[] = {big, small, after};
    const uint8_t mhd[] = {70, 10, 1};
    for (unsigned i = 0; i < 3; ++i) {
        set_side(mage[i], 1);
        cok_field_set8_at(R->character, mage[i]->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
        cok_field_set8(R->character, mage[i]->record, COK_FIELD_HIGHEST_LEVEL, mhd[i]);
        CHECK(cok_character_add_effect(mage[i], 0x76, 0, 0, false) != NULL);
    }
    set_targets(a, 0x78, mage, 3);
    CHECK(queen_spell_level(&game, 0x78, false, &lv) && lv == 40);
    CHECK(queen_spell_level(&game, 0x78, true, &lv) && lv == 31);
    game.vm.seed = 1;
    CHECK(run_handler(0x78) && cok_character_find_effect(big, 0x0b) != NULL &&
          cok_character_find_effect(small, 0x0b) != NULL && cok_character_find_effect(after, 0x0b) == NULL);
    CHECK((cok_character_find_effect(big, 0x0b)->value & 0x1f) == 31);
    battle_clear();
}

/* d5: Otto's Irresistible Dance (queen_band_d.c: 7fd8:388c). A holder of 0x96 is passed over (no draw, no text). A touch that
 * misses (d20 1) adds nothing. A hit (d20 20 on an armour class 0 target) adds 0x1b, held, for its own 1d4 + 1 minutes, then 0x76
 * "begins to dance wildly" for a second 1d4 + 1, both valued at the caster's level capped (31 for a class 5 of 40); images is not set. The 0x76 armour is 4 worse on its run
 * (d2's row). The touch on a copy: a 0x0b redirect (effect 0x22's dispel swapping the slot, as test_spell_touch_slot) takes the
 * hit and the adds, and spell_targets[1] keeps the first target. Mutants: one duration for both; the 0x96 test dropped; a miss
 * adding; the first target's record for the adds; the level uncapped; images set. Equivalent: the dance's kind 1 (not saved). */
static void test_band_d5_otto(void)
{
    game.vm.mode = 5; /* the battle */
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0x96, 0, 0, false) != NULL);
    set_targets(a, 0x79, (cok_character *[]){t}, 1);
    game.vm.seed = 1;
    log_text[0] = '\0';
    CHECK(run_handler(0x79) && game.vm.seed == 1 && !LOGGED("begins to dance"));
    CHECK(cok_character_find_effect(t, 0x1b) == NULL && cok_character_find_effect(t, 0x76) == NULL);
    battle_clear();

    duel(&a, &t);
    set_targets(a, 0x79, (cok_character *[]){t}, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    log_text[0] = '\0';
    CHECK(run_handler(0x79) && cok_character_find_effect(t, 0x1b) == NULL && cok_character_find_effect(t, 0x76) == NULL);
    CHECK(!LOGGED("begins to dance"));
    battle_clear();

    /* The hit: the draws are the touch's d20 (20), then the first duration, then the second. The caster is a class 5 of 40
     * (the values 31, capped); images is not set (0 stays 0). */
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 5, 40);
    set_targets(a, 0x79, (cok_character *[]){t}, 1);
    game.effects.rolls.images = 0;
    cok_field_set8(R->character, t->record, COK_FIELD_AC, 0);
    cok_field_set8(R->character, t->record, COK_FIELD_BASE_AC, 0);
    const uint32_t s0 = seed_from(3, (const unsigned[]){20, 20, 20, 4, 1, 2, 4, 3, 4});
    uint32_t s = s0;
    cok_dice(&s, 1, 20);
    const uint8_t first = (uint8_t)cok_dice(&s, 1, 4), second = (uint8_t)cok_dice(&s, 1, 4);
    game.vm.seed = s0;
    log_text[0] = '\0';
    CHECK(run_handler(0x79) && game.vm.status == COK_ECL_OK && LOGGED("begins to dance wildly"));
    cok_effect *held_e = cok_character_find_effect(t, 0x1b), *dance = cok_character_find_effect(t, 0x76);
    CHECK(held_e != NULL && dance != NULL);
    CHECK(held_e->duration == first + 1 && dance->duration == second + 1 && held_e->duration != dance->duration);
    CHECK(held_e->value == 31 && dance->value == 31 && !held_e->on_remove && !dance->on_remove);
    CHECK(game.effects.rolls.images == 0);
    cok_field_set8(R->character, t->record, COK_FIELD_AC, 0x20);
    cok_field_set8(R->character, t->record, COK_FIELD_AC_BEHIND, 0x21);
    CHECK(cok_effects_run(&game.effects, t, 0x76, dance) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_AC) == 0x1c &&
          cok_field_u8(R->character, t->record, COK_FIELD_AC_BEHIND) == 0x1d);
    battle_clear();

    /* The touch's copy: the 0x22 on the target has its dispel swap the slot to t2 on the event 0x0b (d20 1), then the hit
     * (d20 20) is t2's. The adds go to t2; spell_targets[1] keeps t. */
    const uint8_t turn = 0x22;
    const cok_rules_effects *E = &R->effects;
    static cok_rules rules;
    static cok_rules_effect handlers[0x100];
    static const uint8_t *events[0x20];
    static const uint8_t on_touch[] = {turn, 0};
    CHECK(turn < E->count && E->count <= 0x100 && 0x0b < E->event_count && E->event_count <= 0x20);
    rules = *R;
    memcpy(handlers, E->handlers, E->count * sizeof *handlers);
    handlers[turn] = (cok_rules_effect){.handler = COK_FX_DISPELLING};
    for (unsigned e2 = 0; e2 < E->event_count; ++e2) events[e2] = E->events[e2];
    events[0x0b] = on_touch;
    rules.effects.handlers = handlers;
    rules.effects.events = events;
    bool (*dispel)(cok_effects *, void *) = game.effects.dispel;
    game.rules = game.effects.rules = &rules;
    game.effects.dispel = swap_slot;
    duel(&a, &t);
    cok_character *t2 = record('N', 1, 0);
    place(t2, 7, 5);
    cok_field_set8(R->character, t2->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t2->record, COK_FIELD_AC, 0);
    cok_field_set8(R->character, t2->record, COK_FIELD_BASE_AC, 0);
    CHECK(cok_character_add_effect(t, turn, 0, 0, false) != NULL);
    set_targets(a, 0x79, (cok_character *[]){t}, 1);
    slot_to = t2;
    slot_count = 0;
    game.vm.seed = seed_from(2, (const unsigned[]){20, 1, 1, 20, 20, 20});
    CHECK(run_handler(0x79) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t2, 0x1b) != NULL && cok_character_find_effect(t2, 0x76) != NULL);
    CHECK(cok_character_find_effect(t, 0x1b) == NULL && cok_character_find_effect(t, 0x76) == NULL);
    CHECK(game.spell_targets[1] == t && game.spell_target_count == 1);
    slot_to = NULL;
    game.rules = game.effects.rules = R;
    game.effects.dispel = dispel;
    battle_clear();
}

/* d6: Monster Summoning (queen_band_d.c's summon, 7fd8:3fa4) and Stone to Flesh (stone_to_flesh, 7fd8:3297). The battle is made
 * by hand: every cell of one tile, var 0x22 set or clear (the wanted floor is 0x17 with it set, 0x45 clear), and the list's records
 * in order. The waiting extras (status word 9, size 0) stand at 40, 20, out of the way of the walk's first cells. A placement in
 * mode 5 draws the cells round it, and the test's battle set has no picture for 0x45: the tests that want that tile run in mode 0
 * (no draw; the search is the same, the placement's checks are cok_combat_place's, tested with the stone). */
static void summon_start(uint8_t tile, uint8_t var22, unsigned mode)
{
    battle_clear();
    cok_ecl_store(&game.vm, 0x22, var22);
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0); /* the waits draw one random each (speed 0), as the swing tests' */
    game.vm.mode = (uint8_t)mode;
    memset(game.combat.cells, tile, sizeof game.combat.cells);
    c6_reset();
}

/* A waiting extra: a record of the battle, status word 9, footprint size (+0x8a, the byte's low 3 bits used), and max hit
 * points (+0x89); placed as a size 0 combatant at 40, 20 (no footprint). */
static cok_character *waiting_extra(char name, uint8_t size, uint8_t max_hp)
{
    cok_character *w = record(name, 1, 0);
    cok_combat_set_field_word(R, w->record, COK_FIELD_STATUS, 9);
    cok_field_set8(R->character, w->record, COK_FIELD_SIZE, size);
    cok_field_set8(R->character, w->record, COK_FIELD_MAX_HIT_POINTS, max_hp);
    place_sized(w, 40, 20, 0);
    return w;
}

/* The combatant's cell of record c (as cok_combat_x and y read it). */
static bool at_cell(const cok_character *c, int x, int y)
{
    return cok_combat_x(&game.combat, c->record) == x && cok_combat_y(&game.combat, c->record) == y;
}

/* Monster Summoning (0x7e): the anchor is the list's head (20, 10, not the caster at 5, 5); its north cell first (0), then
 * north-east: two waiting extras gate in there (size 3, hit points 36 from +0x89, status 0, active, side 0 (the
 * caster's, not the extras' 1)), "gates in" each; the third stays waiting (the limit of 2). Mutants: the anchor the caster
 * (the cells at 5, 4); the limit 3; the side not copied (1). The second cannot take north-east (its footprint covers it), and
 * goes east: the k order goes on after a placement (a mutant that restarts at north would find it taken too, so this is no
 * test of that restart). */
static void test_band_d6_summon_order(void)
{
    summon_start(0x17, 1, 5);
    cok_character *h = record('H', 0, 0);
    place(h, 20, 10);
    cok_character *a = record('A', 0, 0);
    place(a, 5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_character *w1 = waiting_extra('W', 3, 36), *w2 = waiting_extra('V', 3, 36), *w3 = waiting_extra('U', 3, 36);
    game.vm.character = a->record;
    log_text[0] = '\0';
    game.vm.status = COK_ECL_OK;
    CHECK(c1_run(0x7e) && game.vm.status == COK_ECL_OK);
    cok_combat *k = &game.combat;
    /* A size 3 footprint is two cells (0, 0) and (1, 0): w1 at (20, 9) covers (21, 9), so w2 goes on to east (21, 10). */
    CHECK(at_cell(w1, 20, 9) && at_cell(w2, 21, 10) && at_cell(h, 20, 10) && at_cell(a, 5, 5));
    CHECK(k->combatant[cok_combat_index(k, w1->record)].size == 3 && k->combatant[cok_combat_index(k, w2->record)].size == 3);
    CHECK(cok_field_u8(R->character, w1->record, COK_FIELD_STATUS) == 0 && cok_field_u8(R->character, w1->record, COK_FIELD_ACTIVE) == 1);
    CHECK(hit_points(w1) == 36 && hit_points(w2) == 36);
    CHECK(cok_combat_field_word(R, w1->record, COK_FIELD_HOSTILE) == 0 && cok_combat_field_word(R, w2->record, COK_FIELD_HOSTILE) == 0);
    CHECK(cok_combat_field_word(R, w3->record, COK_FIELD_STATUS) == 9 && cok_field_u8(R->character, w3->record, COK_FIELD_ACTIVE) == 0);
    CHECK(at_cell(w3, 40, 20) && k->combatant[cok_combat_index(k, w3->record)].size == 0);
    CHECK(count_of("gates in") == 2);
    battle_clear();
}

/* The next free cell in the order: N (20, 9) taken by a party member B, the first waiting takes NE (21, 9), the second E (21, 10).
 * The tile by var 0x22: with a north cell of 0x45 and the rest floor (0x17), var 0x22 clear takes the north (0x45 is the want), set
 * takes north-east (the north is the wrong tile); mode 0, as the ground's 0x45 has no picture here. With var 0x22 clear and the floor
 * everywhere, nothing is the want: the text is said with its one draw. Mutants: the occupied cell taken; the tile by var 0x22 ignored
 * (the floor always, or 0x45 always). */
static void test_band_d6_summon_cells(void)
{
    summon_start(0x17, 1, 5);
    cok_character *h = record('H', 0, 0);
    place(h, 20, 10);
    cok_character *a = record('A', 0, 0);
    place(a, 5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_character *b = record('B', 0, 0);
    place(b, 20, 9);
    cok_character *w1 = waiting_extra('W', 1, 10), *w2 = waiting_extra('V', 1, 10);
    game.vm.character = a->record;
    CHECK(c1_run(0x7e));
    CHECK(at_cell(w1, 21, 9) && at_cell(w2, 21, 10) && hit_points(w1) == 10);
    battle_clear();

    for (unsigned var22 = 0; var22 <= 1; ++var22) {
        summon_start(0x17, (uint8_t)var22, 0);
        game.combat.cells[9][20] = 0x45; /* north: the wanted tile with var 0x22 clear, the wrong one set */
        h = record('H', 0, 0);
        place(h, 20, 10);
        a = record('A', 0, 0);
        place(a, 5, 5);
        cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
        w1 = waiting_extra('W', 1, 10);
        game.vm.character = a->record;
        CHECK(c1_run(0x7e) && (var22 == 0 ? at_cell(w1, 20, 9) : at_cell(w1, 21, 9)));
        battle_clear();
    }

    summon_start(0x17, 0, 5);
    h = record('H', 0, 0);
    place(h, 20, 10);
    a = record('A', 0, 0);
    place(a, 5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    w1 = waiting_extra('W', 1, 10);
    game.vm.character = a->record;
    log_text[0] = '\0';
    uint32_t want = game.vm.seed;
    cok_tp_random(&want, 1000); /* "summons is not answered"'s wait, the only draw */
    CHECK(c1_run(0x7e) && LOGGED("summons is not answered") && game.vm.seed == want);
    CHECK(cok_combat_field_word(R, w1->record, COK_FIELD_STATUS) == 9 && at_cell(w1, 40, 20));
    battle_clear();
}

/* The order goes on after a placement: the first waiting (size 3, footprint (0, 0) and (1, 0)) cannot take north (B stands
 * there) nor north-east (its footprint's (22, 9) is C's), so it takes east (21, 10); the second (size 1) goes on from east to
 * south-east (21, 11), where a restart at north-east (the mutant that resets k after a placement) would take it. */
static void test_band_d6_summon_after(void)
{
    summon_start(0x17, 1, 5);
    cok_character *h = record('H', 0, 0);
    place(h, 20, 10);
    cok_character *a = record('A', 0, 0);
    place(a, 5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_character *b = record('B', 0, 0), *c = record('C', 0, 0);
    place(b, 20, 9);
    place(c, 22, 9);
    cok_character *w1 = waiting_extra('W', 3, 36), *w2 = waiting_extra('V', 1, 10);
    game.vm.character = a->record;
    CHECK(c1_run(0x7e));
    CHECK(at_cell(w1, 21, 10) && at_cell(w2, 21, 11));
    CHECK(cok_combat_field_word(R, w2->record, COK_FIELD_STATUS) == 0 && count_of("gates in") == 2);
    battle_clear();
}

/* The walk after eight failed directions round the head (its eight cells taken by tile 0x1a): the head's next record (the
 * caster) is the anchor, and its north cell (5, 4) takes the first extra, its north-east (6, 4) the second. Mutant: no walk (the
 * text instead). */
static void test_band_d6_summon_walk(void)
{
    summon_start(0x17, 1, 5);
    cok_character *h = record('H', 0, 0);
    place(h, 20, 10);
    static const int8_t around[8][2] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
    for (unsigned i = 0; i < 8; ++i) game.combat.cells[10 + around[i][1]][20 + around[i][0]] = 0x1a;
    cok_character *a = record('A', 0, 0);
    place(a, 5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_character *w1 = waiting_extra('W', 1, 10), *w2 = waiting_extra('V', 1, 10);
    game.vm.character = a->record;
    CHECK(c1_run(0x7e));
    CHECK(at_cell(w1, 5, 4) && at_cell(w2, 6, 4));
    battle_clear();
}

/* Nothing placed round any cell (all of tile 0x1a): the walk goes head, caster, the waiting record (its cell 40, 20), then the
 * caster again, and ends (a waiting anchor ends it at the caster). The text is said with its one draw, and no extra moves.
 * With no waiting record at all, the text at once (no walk, one draw). Mutant: the text without its draw. */
static void test_band_d6_summon_none(void)
{
    summon_start(0x1a, 1, 5);
    cok_character *h = record('H', 0, 0);
    place(h, 20, 10);
    cok_character *a = record('A', 0, 0);
    place(a, 5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_character *w1 = waiting_extra('W', 1, 10);
    game.vm.character = a->record;
    log_text[0] = '\0';
    uint32_t want = game.vm.seed;
    cok_tp_random(&want, 1000);
    CHECK(c1_run(0x7e) && LOGGED("summons is not answered") && game.vm.seed == want);
    CHECK(cok_combat_field_word(R, w1->record, COK_FIELD_STATUS) == 9 && at_cell(w1, 40, 20));
    battle_clear();

    summon_start(0x17, 1, 5);
    h = record('H', 0, 0);
    place(h, 20, 10);
    a = record('A', 0, 0);
    place(a, 5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    game.vm.character = a->record;
    log_text[0] = '\0';
    want = game.vm.seed;
    cok_tp_random(&want, 1000);
    CHECK(c1_run(0x7e) && LOGGED("summons is not answered") && game.vm.seed == want);
    battle_clear();
}

/* The stops: the off-map cell from the head (0, 0): north is off the map, the original retries it forever (undefined, 40aa); a
 * waiting record that is no combatant (40fa): entry 0. Mutant: the off-map cell skipped (the next direction tried). */
static void test_band_d6_summon_stops(void)
{
    summon_start(0x17, 1, 5);
    cok_character *h = record('H', 0, 0);
    place(h, 0, 0);
    cok_character *a = record('A', 0, 0);
    place(a, 5, 5);
    waiting_extra('W', 1, 10);
    game.vm.character = a->record;
    c6_reset();
    CHECK(!c1_run(0x7e) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "40aa") != NULL);
    battle_clear();

    summon_start(0x17, 1, 5);
    h = record('H', 0, 0);
    place(h, 20, 10);
    a = record('A', 0, 0);
    place(a, 5, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_character *lost = record('W', 1, 0);
    cok_combat_set_field_word(R, lost->record, COK_FIELD_STATUS, 9); /* waiting, but no combatant */
    game.vm.character = a->record;
    c6_reset();
    CHECK(!c1_run(0x7e) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "40fa") != NULL);
    battle_clear();
}

/* Stone to Flesh (0x71): a target that is not stoned gets only the apply (no text, its status and hit points kept). A stone
 * with a readied item of type 0x8c (+0x37 0x8c, +0x32 set): "spell dosn't work!" with no name line, and it stays 7. Mutant: no
 * 0x8c check (the stone freed). */
static void test_band_d6_stone_refusal(void)
{
    battle_clear();
    game.vm.mode = 5;
    cok_character *a = record('A', 0, 0), *t = record('T', 0, 0);
    place(a, 5, 5);
    place(t, 20, 10);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    set_targets(a, 0x71, (cok_character *[]){t}, 1);
    c6_reset();
    CHECK(c1_run(0x71) && !LOGGED("statue") && !LOGGED("dosn't"));
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0 && hit_points(t) == 10);
    battle_clear();

    battle_clear();
    game.vm.mode = 5;
    a = record('A', 0, 0);
    t = record('T', 0, 0);
    place(a, 5, 5);
    place(t, 20, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 0);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 7);
    c5_item(t, 0, 1, 0, 0x8c, 0);
    CHECK(queen_readied_8c(t));
    set_targets(a, 0x71, (cok_character *[]){t}, 1);
    c6_reset();
    CHECK(c1_run(0x71) && LOGGED("spell dosn't work!") && !LOGGED("statue"));
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 7 && cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 0);
    battle_clear();
}

/* Stone to Flesh's stoned target in the battle: status word 0 (the word written: its high byte is 0 before and after, so a
 * byte write would look the same here), active, 1 hit point, "is no longer a
 * statue"; its body entry removed (the later entries shifted down, the count less one), the map cell back to the terrain the
 * body covered, and t placed on its cell (centred on the spell's cell). The second case (no bodies after it) is the same
 * with its entry first. The stops: no entry among 1-8 (3316), a count of 0 (33e1), t1 NULL (c5e3); outside a battle the text and
 * the apply only (no body). Mutants: the entries not shifted; the cell not restored. The status byte only is EQUIVALENT here,
 * not caught (the word is 7, high byte 0). */
static void test_band_d6_stone_body(void)
{
    battle_clear();
    game.vm.mode = 5;
    cok_character *a = record('A', 0, 0), *t = record('T', 0, 0), *x = record('X', 0, 0), *y = record('Y', 0, 0);
    place(a, 5, 5);
    place(t, 20, 10);
    cok_field_set8(R->character, a->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_SIZE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 0);
    cok_combat *k = &game.combat;
    /* t is a stone: its combatant has no footprint (size 0), the cell of its body (the floor under it) is the body tile. */
    k->combatant[cok_combat_index(k, t->record)].size = 0;
    CHECK(cok_combat_occupy(k, R));
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 7);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 0);
    k->body[0] = (cok_combat_body){x, 30, 15, COK_COMBAT_FLOOR};
    k->body[1] = (cok_combat_body){t, 20, 10, COK_COMBAT_FLOOR};
    k->body[2] = (cok_combat_body){y, 31, 16, COK_COMBAT_FLOOR};
    k->bodies = 3;
    k->cells[15][30] = COK_COMBAT_BODY;
    k->cells[10][20] = COK_COMBAT_BODY;
    k->cells[16][31] = COK_COMBAT_BODY;
    game.spell_x = 20;
    game.spell_y = 10;
    set_targets(a, 0x71, (cok_character *[]){t}, 1);
    c6_reset();
    CHECK(c1_run(0x71) && LOGGED("is no longer a statue"));
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0 && cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 1);
    CHECK(hit_points(t) == 1 && k->bodies == 2);
    CHECK(k->body[0].character == x && k->body[1].character == y);
    CHECK(k->cells[10][20] == COK_COMBAT_FLOOR && k->cells[15][30] == COK_COMBAT_BODY && k->cells[16][31] == COK_COMBAT_BODY);
    uint8_t idx = cok_combat_index(k, t->record), occ, terrain;
    cok_combat_cell(k, 20, 10, &occ, &terrain);
    CHECK(idx != 0 && occ == idx && at_cell(t, 20, 10) && k->combatant[idx].size == 1);
    battle_clear();

    /* No entry among the eight: undefined (the search runs past the table). */
    battle_clear();
    game.vm.mode = 5;
    a = record('A', 0, 0);
    t = record('T', 0, 0);
    place(a, 5, 5);
    place(t, 20, 10);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 7);
    k = &game.combat;
    for (unsigned i = 0; i < COK_COMBAT_BODIES; ++i) k->body[i] = (cok_combat_body){a, 5, 5, COK_COMBAT_FLOOR};
    k->bodies = COK_COMBAT_BODIES;
    set_targets(a, 0x71, (cok_character *[]){t}, 1);
    c6_reset();
    CHECK(!c1_run(0x71) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "3316") != NULL);
    battle_clear();

    /* A count of 0 with the entry found: undefined (the count goes to 255). */
    battle_clear();
    game.vm.mode = 5;
    a = record('A', 0, 0);
    t = record('T', 0, 0);
    place(a, 5, 5);
    place(t, 20, 10);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 7);
    k = &game.combat;
    k->body[0] = (cok_combat_body){t, 20, 10, COK_COMBAT_FLOOR};
    k->bodies = 0;
    set_targets(a, 0x71, (cok_character *[]){t}, 1);
    c6_reset();
    CHECK(!c1_run(0x71) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "33e1") != NULL);
    battle_clear();

    /* Outside a battle: the text and the apply only; the bodies are not touched (no body in mode 0 either). */
    battle_clear();
    game.vm.mode = 0;
    a = record('A', 0, 0);
    t = record('T', 0, 0);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 7);
    set_targets(a, 0x71, (cok_character *[]){t}, 1);
    c6_reset();
    CHECK(c1_run(0x71) && LOGGED("is no longer a statue") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0);
    game.vm.mode = 5;
    battle_clear();

    /* The first target NULL: undefined (DS:c5e3). */
    battle_clear();
    game.spell_targets[1] = NULL;
    c6_reset();
    CHECK(!c1_run(0x71) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "c5e3") != NULL);
    battle_clear();
}

/* part 35b: the undead's hits (queen_effect.c): the level drain 0x65 and 0x66 (7e76:093b, 0960; 78e4:17dd, 158d), the
 * paralysis 0x84 and 0x9b (78e4:213a, 0000) and 0x58 (12b5), and the MUMMY's 0xaa (3620). */

static uint8_t b_level(const cok_character *c, unsigned k)
{
    return cok_field_u8_at(R->character, c->record, COK_FIELD_CLASS_LEVEL, k);
}

static void b_set_level(cok_character *c, unsigned k, uint8_t level)
{
    cok_field_set8_at(R->character, c->record, COK_FIELD_CLASS_LEVEL, k, level);
}

/* The experience level asks of class k (8bcc:0e9c). */
static int32_t b_need(const cok_character *c, unsigned level, unsigned k)
{
    int32_t xp;
    char error[200];
    CHECK(cok_queen_experience(R, c->record, level, k, &xp, error, sizeof error));
    return xp;
}

/* The drained target: a fighter (class 2) of level, nothing else, experience 50000, 30 of 40 hit points, constitution 15,
 * nothing before a drain, no level changed class at; the holder a, whose combat record's target it is, holding id (flag 0). The battle's
 * mode. */
static void b_drain_duel(cok_character **a, cok_character **t, uint8_t id, uint8_t level)
{
    const cok_character_layout *L = R->character;
    duel(a, t);
    game.vm.mode = 5;
    no_classes(*t);
    b_set_level(*t, 2, level);
    cok_field_set32(L, (*t)->record, COK_FIELD_EXPERIENCE, 50000);
    cok_field_set32(L, (*t)->record, COK_FIELD_UNDRAINED_EXPERIENCE, 0);
    cok_field_set8(L, (*t)->record, COK_FIELD_MAX_HIT_POINTS, 40);
    cok_field_set8(L, (*t)->record, COK_FIELD_HIT_POINTS, 30);
    cok_field_set8(L, (*t)->record, COK_FIELD_UNDRAINED_MAX_HIT_POINTS, 0);
    cok_field_set8(L, (*t)->record, COK_FIELD_CHANGE_LEVEL, 0);
    cok_field_set8_at(L, (*t)->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 15);
    for (unsigned k = 0; k < 7; ++k) cok_field_set8_at(L, (*t)->record, COK_FIELD_UNDRAINED_LEVEL, k, 0);
    (*a)->combat->target = (*t)->record;
    if (id != 0) CHECK(cok_character_add_effect(*a, id, 0, 0, false) != NULL);
    game.vm.seed = 77;
}

/* Every effect of c dropped with no routine run (0xd7's and 0xac's are part 38's). */
static void b_strip(cok_character *c)
{
    while (c->effects != NULL) {
        cok_effect *next = c->effects->next;
        free(c->effects);
        c->effects = next;
    }
}

static void b_reset(void)
{
    game.vm.status = COK_ECL_OK;
    game.error[0] = game.effects.error[0] = '\0';
    log_text[0] = '\0';
}

/* 7e76:093b (0x65, ev 2 and 3; no flag test): in a battle the target of the holder's combat record loses a level of its
 * highest class (17dd): "gets drained" (no wait, no draw at speed 0); the level before (5), the experience before (50000)
 * and the most hit points before (40) are kept; the experience is halfway into the level below (level 4's need plus half
 * of level 5's less it); the hit points of 86b8:380e (class 2's bit, divided by the count 1, taken away: a model copy with
 * the same seed). Outside a battle nothing; a removal (flag 1) drains too; event 3 too; a NULL target is nothing; a
 * freed one (in no list) and no combat record are undefined. 0x66 (0960) drains two levels. Mutants: the mode test
 * dropped; applied_only on 0x65; the levels' value 2 on 0x65. */
static void test_undead_b_drain(void)
{
    const cok_character_layout *L = R->character;
    cok_character *a, *t;
    b_drain_duel(&a, &t, 0x65, 5);
    cok_character model = *t;
    b_set_level(&model, 2, 4);
    uint32_t seed = game.vm.seed;
    cok_queen_hit_points(&model, R, &seed, cok_data_held(R->data, 0x63fa + 2), 1, false);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gets drained") && b_level(t, 2) == 4 && game.vm.seed == seed);
    CHECK(cok_field_u8_at(L, t->record, COK_FIELD_UNDRAINED_LEVEL, 2) == 5);
    CHECK(cok_field_u32(L, t->record, COK_FIELD_UNDRAINED_EXPERIENCE) == 50000);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_UNDRAINED_MAX_HIT_POINTS) == 40);
    int32_t low = b_need(t, 4, 2), high = b_need(t, 5, 2);
    CHECK((int32_t)cok_field_u32(L, t->record, COK_FIELD_EXPERIENCE) == low + (high - low) / 2);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_MAX_HIT_POINTS) == cok_field_u8(L, model.record, COK_FIELD_MAX_HIT_POINTS));
    CHECK(cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == cok_field_u8(L, model.record, COK_FIELD_HIT_POINTS));
    CHECK(cok_field_u8(L, t->record, COK_FIELD_MAX_HIT_POINTS) < 40);
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0);
    /* Event 3 drains too: 4 -> 3. */
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK && b_level(t, 2) == 3);
    /* Outside a battle: nothing, no text. */
    game.vm.mode = 2;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && b_level(t, 2) == 3);
    CHECK(!LOGGED("gets drained"));
    game.vm.mode = 5;
    /* A removal (flag 1) runs it: 3 -> 2. */
    cok_effect *e = cok_character_add_effect(a, 0x65, 1, 0, true);
    CHECK(e != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x65) && game.vm.status == COK_ECL_OK && b_level(t, 2) == 2);
    /* A NULL target: nothing, no text. */
    a->combat->target = NULL;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && !LOGGED("gets drained"));
    /* A freed target (in no list): undefined, cited. */
    a->combat->target = cok_arena_freed.record;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "7e76:093b") != NULL && !LOGGED("gets drained"));
    /* No combat record: undefined. */
    a->combat->target = t->record;
    cok_combat_record *keep = a->combat;
    a->combat = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0000:000b") != NULL);
    a->combat = keep;
    /* 0x66: two levels, 5 -> 3, the level before 5. */
    b_drain_duel(&a, &t, 0, 5);
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x66, NULL) && game.vm.status == COK_ECL_OK);
    CHECK(b_level(t, 2) == 3 && cok_field_u8_at(L, t->record, COK_FIELD_UNDRAINED_LEVEL, 2) == 5);
    CHECK(count_of("gets drained") == 1);
    battle_clear();
}

/* 17dd's class and the kept values: the highest level by unsigned bytes (0x81 above 5: class 0 drained, to 0x80); of two
 * equal, the later is taken when the earlier's level asks more experience (8bcc:0e9c), so the one asking less is drained;
 * the level before a drain kept where larger, unsigned (0x90 stays); the experience before replaced where not above the
 * present, signed (0x80000000 is below). The hit points are lost only for a level now at least the level changed class
 * at (+0x92: 9 against 4, nothing lost and no draw). Mutants: the levels compared signed; the tie's comparison turned; the
 * level before compared signed; the experience before compared unsigned; the +0x92 gate dropped. */
static void test_undead_b_drain_class(void)
{
    const cok_character_layout *L = R->character;
    cok_character *a, *t;
    /* Unsigned levels: class 0 at 0x81 against class 2 at 5. */
    b_drain_duel(&a, &t, 0x65, 5);
    b_set_level(t, 0, 0x81);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(b_level(t, 0) == 0x80 && b_level(t, 2) == 5);
    /* The tie: classes 0 and 2 at level 3; the one whose level 3 asks less experience is drained. */
    b_drain_duel(&a, &t, 0x65, 3);
    b_set_level(t, 0, 3);
    int32_t xp0 = b_need(t, 3, 0), xp2 = b_need(t, 3, 2);
    CHECK(xp0 != xp2);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    unsigned drained = xp0 > xp2 ? 2 : 0, kept = 2 - drained;
    CHECK(b_level(t, drained) == 2 && b_level(t, kept) == 3);
    CHECK(cok_field_u8_at(L, t->record, COK_FIELD_UNDRAINED_LEVEL, drained) == 3);
    CHECK(cok_field_u8_at(L, t->record, COK_FIELD_UNDRAINED_LEVEL, kept) == 0);
    /* The level before kept where larger (unsigned); the experience before replaced where not above (signed). */
    b_drain_duel(&a, &t, 0x65, 5);
    cok_field_set8_at(L, t->record, COK_FIELD_UNDRAINED_LEVEL, 2, 0x90);
    cok_field_set32(L, t->record, COK_FIELD_UNDRAINED_EXPERIENCE, 0x80000000u);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8_at(L, t->record, COK_FIELD_UNDRAINED_LEVEL, 2) == 0x90);
    CHECK(cok_field_u32(L, t->record, COK_FIELD_UNDRAINED_EXPERIENCE) == 50000);
    /* A larger experience before is kept. */
    b_drain_duel(&a, &t, 0x65, 5);
    cok_field_set32(L, t->record, COK_FIELD_UNDRAINED_EXPERIENCE, 60000);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u32(L, t->record, COK_FIELD_UNDRAINED_EXPERIENCE) == 60000);
    /* The level changed class at (9) above the new level (4): no hit points lost, no draw. */
    b_drain_duel(&a, &t, 0x65, 5);
    cok_field_set8(L, t->record, COK_FIELD_CHANGE_LEVEL, 9);
    uint32_t seed = game.vm.seed;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(b_level(t, 2) == 4 && game.vm.seed == seed);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_MAX_HIT_POINTS) == 40 && cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 30);
    /* At the new level itself (4): lost. */
    b_drain_duel(&a, &t, 0x65, 5);
    cok_field_set8(L, t->record, COK_FIELD_CHANGE_LEVEL, 4);
    seed = game.vm.seed;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed != seed && cok_field_u8(L, t->record, COK_FIELD_MAX_HIT_POINTS) < 40);
    battle_clear();
}

/* 17dd's ends: level 2 falls to halfway into level 2's need from 0; level 1 to 0 experience, and with no level left "dies
 * from draining" (148f:00d4, status 8), also with its most hit points kept (no loss below +0x92); a level left and no hit points (1 of 40 before: the loss takes the last) "collapses
 * from draining" (status 4). A record with no level at all drains a class never set: undefined. A knight of no order (no
 * row of experience) is undefined. Mutants: status 6 for the death; the any-level test dropped. */
static void test_undead_b_drain_ends(void)
{
    const cok_character_layout *L = R->character;
    cok_character *a, *t;
    b_drain_duel(&a, &t, 0x65, 2);
    cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 40); /* unhurt: the loss to level 1's most leaves some */
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && b_level(t, 2) == 1);
    CHECK((int32_t)cok_field_u32(L, t->record, COK_FIELD_EXPERIENCE) == b_need(t, 2, 2) / 2);
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && b_level(t, 2) == 0);
    CHECK(cok_field_u32(L, t->record, COK_FIELD_EXPERIENCE) == 0);
    CHECK(LOGGED("dies from draining") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 8);
    /* No level left with the most hit points kept (level 1 to 0 below the level changed class at, 1: no loss): dies. */
    b_drain_duel(&a, &t, 0x65, 1);
    cok_field_set8(L, t->record, COK_FIELD_CHANGE_LEVEL, 1);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && b_level(t, 2) == 0);
    CHECK(LOGGED("dies from draining") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 8);
    /* Collapses: a level left, 1 hit point. */
    b_drain_duel(&a, &t, 0x65, 5);
    cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 1);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && b_level(t, 2) == 4);
    CHECK(LOGGED("collapses from draining") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 4);
    /* No level at all: the class is never set (undefined). */
    b_drain_duel(&a, &t, 0x65, 0);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "78e4:18ac") != NULL);
    /* A knight of no order: no row of experience (undefined). */
    b_drain_duel(&a, &t, 0x65, 0);
    b_set_level(t, 1, 3);
    cok_field_set8(L, t->record, COK_FIELD_KNIGHT_ORDER, 0);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "8bcc:0e9c") != NULL);
    battle_clear();
}

/* 78e4:158d after a drain: a fighter's memorised spells all go (no spells a day: the bytes cleared in both passes, to
 * memorise too). A mage of order 1 at level 4 drained to 3, memorising one more level-1 spell of list 2 than level 3's
 * spells a day: with the moon's phase 1 (one extra) or 2 (two) all are kept, with phase 0 the last is cleared; one to
 * memorise (bit 7) over the count is cleared whatever the moon (the second extra of phase 2 is not for it). A cleric (the
 * extra unset) over the count of list 0 is cleared with no stop: the unset extra is read only for list 2. An order past the moons' days is a cited stop. Mutants: the extra not
 * read (the last always cleared); the second pass keeping its bytes. */
static void test_undead_b_drain_forget(void)
{
    const cok_character_layout *L = R->character;
    cok_character *a, *t;
    size_t memo = cok_field_offset(L, COK_FIELD_MEMORIZED);
    b_drain_duel(&a, &t, 0x65, 5);
    t->record[memo] = 0x0f;
    t->record[memo + 1] = 0x8f;
    t->record[memo + 0x50] = 0x03; /* past the field's 0x4a, within 158d's 0x89 */
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(t->record[memo] == 0 && t->record[memo + 1] == 0 && t->record[memo + 0x50] == 0);
    CHECK(queen_spell_word(&game, 0x0f, 0) == 2 && queen_spell_byte(&game, 0x0f, 2) == 1);
    for (int phase = 0; phase < 3; ++phase) {
        b_drain_duel(&a, &t, 0x65, 0);
        b_set_level(t, 5, 4);
        cok_field_set8(L, t->record, COK_FIELD_MAGIC_ORDER, 1);
        cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, (uint16_t)phase);
        cok_character model = *t;
        b_set_level(&model, 5, 3);
        char error[300];
        CHECK(cok_queen_levels(&model, R, &game.item_types, error, sizeof error));
        uint8_t a_day = cok_field_u8_at2(L, model.record, COK_FIELD_SPELLS_A_DAY, 2, 1);
        CHECK(a_day > 0 && a_day < 0x40);
        for (unsigned i = 0; i <= a_day; ++i) t->record[memo + i] = 0x0f;
        t->record[memo + a_day + 1] = 0x8f;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && b_level(t, 5) == 3);
        for (unsigned i = 0; i < a_day; ++i) CHECK(t->record[memo + i] == 0x0f);
        CHECK(t->record[memo + a_day] == (phase != 0 ? 0x0f : 0));
        CHECK(t->record[memo + a_day + 1] == 0);
    }
    cok_ecl_set_var_at(&game.vm, COK_VAR_MOONS, 0, 0);
    /* A cleric (no mage level: the extra unset) over the count of list 0 (Bless): cleared, no stop. */
    b_drain_duel(&a, &t, 0x65, 0);
    b_set_level(t, 0, 5);
    cok_field_set8_at(L, t->record, COK_FIELD_SCORE, COK_SCORE_WISDOM, 10);
    CHECK(queen_spell_word(&game, 0x01, 0) == 0 && queen_spell_byte(&game, 0x01, 2) == 1);
    cok_character model = *t;
    b_set_level(&model, 0, 4);
    char error[300];
    CHECK(cok_queen_levels(&model, R, &game.item_types, error, sizeof error));
    uint8_t a_day = cok_field_u8_at2(L, model.record, COK_FIELD_SPELLS_A_DAY, 0, 1);
    CHECK(a_day > 0 && a_day < 0x40);
    for (unsigned i = 0; i <= a_day; ++i) t->record[memo + i] = 0x01;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && b_level(t, 0) == 4);
    for (unsigned i = 0; i < a_day; ++i) CHECK(t->record[memo + i] == 0x01);
    CHECK(t->record[memo + a_day] == 0);
    /* An order past the moons' days (7): stopped, cited. */
    b_drain_duel(&a, &t, 0x65, 0);
    b_set_level(t, 5, 4);
    cok_field_set8(L, t->record, COK_FIELD_MAGIC_ORDER, 7);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(game.error, "78e4:15bc") != NULL);
    battle_clear();
}

/* 78e4:213a (0x84, ev 2 and 3; 0x9b the same routine, no list; no flag test) -> 0000: the target of the holder's combat
 * record (DS:bce3, rolls.target) saves (type 0, bonus 0: a d20 of 10 leaves the roll at its bonus + 10); failed (d20 1),
 * effect 0x34 for ten minutes, value 0x0c, flag 0, "paralyzed by poison"; the holder holding 0x58: "paralyzed"; made (20):
 * "is Unaffected", nothing added. A removal (flag 1) runs it. A NULL target, a freed one and no combat record are
 * undefined. Mutants: the save of type 4; the minutes 100; the 0x58 test on the target; the save's result not passed. */
static void test_undead_b_paralysis(void)
{
    const cok_character_layout *L = R->character;
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, 0, 10);
    CHECK(cok_character_add_effect(a, 0x84, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    game.effects.rolls.target = NULL;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    cok_effect *p = held(t);
    CHECK(p != NULL && p->duration == 10 && p->value == 0x0c && !p->on_remove);
    CHECK(LOGGED("paralyzed by poison") && game.effects.rolls.target == t->record);
    clear_effect(t, 0x34);
    /* The save's type and bonus: a d20 of 10 (made against 10). */
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_type == 0);
    CHECK(game.effects.rolls.save_roll == (uint8_t)(cok_field_s8(L, t->record, COK_FIELD_SAVE_BONUS) + 10));
    CHECK(held(t) == NULL && LOGGED("is Unaffected"));
    /* Made (20): "is Unaffected", nothing added. */
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(held(t) == NULL && LOGGED("is Unaffected") && !LOGGED("paralyzed"));
    /* The holder holds 0x58: "paralyzed" (0x84 run alone). */
    CHECK(cok_character_add_effect(a, 0x58, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x84, NULL) && game.vm.status == COK_ECL_OK);
    CHECK(held(t) != NULL && LOGGED("paralyzed") && !LOGGED("paralyzed by poison"));
    clear_effect(t, 0x34);
    clear_effect(a, 0x58);
    /* The target holding 0x58 changes nothing. */
    CHECK(cok_character_add_effect(t, 0x58, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x84, NULL) && game.vm.status == COK_ECL_OK);
    CHECK(held(t) != NULL && LOGGED("paralyzed by poison"));
    clear_effect(t, 0x34);
    clear_effect(t, 0x58);
    /* 0x9b: the same routine. */
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x9b, NULL) && game.vm.status == COK_ECL_OK);
    CHECK(held(t) != NULL && LOGGED("paralyzed by poison"));
    clear_effect(t, 0x34);
    /* A removal (flag 1) runs it. */
    cok_effect *e = cok_character_add_effect(a, 0x84, 1, 0, true);
    CHECK(e != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x84) && game.vm.status == COK_ECL_OK && held(t) != NULL);
    clear_effect(t, 0x34);
    /* A NULL target, a freed one, no combat record: undefined. */
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_run(&game.effects, a, 0x84, NULL) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:0024") != NULL);
    a->combat->target = cok_arena_freed.record;
    b_reset();
    CHECK(!cok_effects_run(&game.effects, a, 0x84, NULL) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:0000") != NULL);
    a->combat->target = t->record;
    cok_combat_record *keep = a->combat;
    a->combat = NULL;
    b_reset();
    CHECK(!cok_effects_run(&game.effects, a, 0x84, NULL) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:213a") != NULL);
    a->combat = keep;
    battle_clear();
}

/* 78e4:12b5 (0x58, ev 2 and 0x0e; applied_only): the distance to the holder's target (51c2:0b26) below 2 brings the
 * paralysis (0000: "paralyzed", the holder holding 0x58); at 2 nothing and no draw. Removed (flag 1): nothing. A NULL target
 * within a square is read by the save (undefined). Mutants: the distance's bound at 2 included; applied_only dropped. */
static void test_undead_b_touch(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(a, 0x58, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(held(t) != NULL && LOGGED("paralyzed") && !LOGGED("by poison"));
    clear_effect(t, 0x34);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 0x0e) && game.vm.status == COK_ECL_OK && held(t) != NULL);
    clear_effect(t, 0x34);
    /* Removed: nothing. */
    cok_effect *e = cok_character_add_effect(a, 0x58, 1, 0, true);
    CHECK(e != NULL);
    uint32_t seed = game.vm.seed = 5;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x58) && game.vm.status == COK_ECL_OK);
    CHECK(held(t) == NULL && game.vm.seed == seed && !LOGGED("paralyzed"));
    /* A NULL target within a square: the save reads it (undefined). */
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:0024") != NULL);
    /* Two squares off: nothing, no draw. */
    duel_at(&a, &t, 7, 5);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(a, 0x58, 0, 0, false) != NULL);
    seed = game.vm.seed = 5;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(held(t) == NULL && game.vm.seed == seed && !LOGGED("paralyzed") && !LOGGED("Unaffected"));
    battle_clear();
}

/* 78e4:3620 (0xaa, ev 2 and 3; no flag test): the target (DS:bce3) gets 0xd7 for 0x3840 minutes, value 0xff, and 0xac for
 * 0xa8c0 minutes, value 1d6 << 5 + 0x1f (6: 0xdf, 1: 0x3f), both flag 1 and no event, then "is Diseased" (row 10,
 * waited). A target holding 0x32 or 0xd7: nothing, no draw. A removal runs it. A NULL target and a freed one are
 * undefined. Mutants: the 0x32 test dropped; the 0xd7 test dropped; 0xac's flag 0; the value's shift 4. */
static void test_undead_b_mummy(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(a, 0xaa, 0, 0, false) != NULL);
    for (unsigned d = 1; d <= 6; d += 5) {
        game.vm.seed = seed_from(1, (const unsigned[]){6, d, d});
        game.effects.rolls.target = NULL;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, d == 1 ? 2 : 3) && game.vm.status == COK_ECL_OK);
        cok_effect *x = cok_character_find_effect(t, 0xd7), *y = cok_character_find_effect(t, 0xac);
        CHECK(x != NULL && x->duration == 0x3840 && x->value == 0xff && x->on_remove);
        CHECK(y != NULL && y->duration == 0xa8c0 && y->value == (d == 1 ? 0x3f : 0xdf) && y->on_remove);
        CHECK(LOGGED("is Diseased") && game.effects.rolls.target == t->record);
        CHECK(effects_of(t, 0xd7) == 1 && effects_of(t, 0xac) == 1);
        uint32_t want = after_draws(seed_from(1, (const unsigned[]){6, d, d}), 1, 6);
        cok_tp_random(&want, 1000); /* the say's speed wait (speed 0: 10 ms, one draw) */
        CHECK(game.vm.seed == want);
        /* Held 0xd7: nothing more, no draw. */
        uint32_t seed = game.vm.seed;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && game.vm.seed == seed);
        CHECK(effects_of(t, 0xd7) == 1 && effects_of(t, 0xac) == 1 && !LOGGED("is Diseased"));
        b_strip(t); /* 0xd7's and 0xac's routines (part 38) are not run */
    }
    /* Held 0x32: nothing, no draw. */
    CHECK(cok_character_add_effect(t, 0x32, 0, 0, false) != NULL);
    uint32_t seed = game.vm.seed;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && game.vm.seed == seed);
    CHECK(effects_of(t, 0xd7) == 0 && effects_of(t, 0xac) == 0 && !LOGGED("is Diseased"));
    b_strip(t);
    /* A removal runs it. */
    cok_effect *e = cok_character_add_effect(a, 0xaa, 1, 0, true);
    CHECK(e != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0xaa) && game.vm.status == COK_ECL_OK && effects_of(t, 0xd7) == 1);
    b_strip(t);
    /* A NULL target and a freed one: undefined. */
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:3646") != NULL);
    a->combat->target = cok_arena_freed.record;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:3620") != NULL);
    battle_clear();
}

/* Part 35c: hits on the undead (queen_effect.c's type7_half, needs_bonus, fire_dice and bonus_half: dqk 78e4:0e98,
 * 1a95 -> 0d35, 35ca, 35e8). Event 5 runs on the holder t with a the selected member (DS:ad67), whose readied weapon
 * (07d4) the three weapon routines read. */
static cok_rules uc_rules;
static cok_rules_effect uc_handlers[0x100];

/* A duel with a selected and t holding id (flag on_remove), the damage word (and byte) at amount. */
static void uc_duel(cok_character **a, cok_character **t, uint8_t id, bool on_remove, int16_t amount)
{
    game.vm.mode = 5; /* the battle */
    duel(a, t);
    CHECK(cok_character_add_effect(*t, id, 0, 0, on_remove) != NULL);
    game.vm.character = (*a)->record;
    set_rolls(amount, 0, 0);
}

/* a's readied weapon: an item of the type and bonus, in slot 0 (the item's index + 1). */
static void uc_weapon(cok_character *a, uint8_t type, uint8_t bonus)
{
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x28] = type;
    item[0x30] = bonus;
    CHECK(cok_character_insert_item(a, a->item_count, item));
    a->slots[0] = a->item_count;
}

static void uc_end(void)
{
    game.vm.character = NULL;
    set_rolls(0, 0, 0);
    game.effects.rolls.dice = 0;
    game.rules = game.effects.rules = R;
    battle_clear();
}

/* 0x42 (78e4:0e98, SKEL WARRIOR's; ev 5): the weapon whose type's byte 7 is 0 or 1 halves the damage word (signed: -7 is -3;
 * 300 is 150, the byte 150 with it); 2 and 0x80 do not; no weapon does nothing. A bow's arrows (07d4's ammunition) decide, not
 * the bow. An arrows' type past ITEMS stops (DS:ae3e, 0e98); no selected member stops (07d4 through DS:ad67). A removal runs
 * it too (no flag test). Mutants: `< 1` for `<= 1`, the byte halved (amount alone), the bow's type read. */
static void test_undead_c_type7(void)
{
    enum { K = 3 }; /* an item type whose row is borrowed (restored at the end) */
    uint8_t row[16];
    memcpy(row, game.item_types.type[K], sizeof row);
    static const struct { uint8_t b7; int16_t amount, want; } cases[] = {
        {0, 9, 4}, {1, 9, 4}, {2, 9, 9}, {0x80, 9, 9}, {1, -7, -3}, {1, 300, 150}, {0x81, 300, 300},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_character *a, *t;
        uc_duel(&a, &t, 0x42, false, cases[k].amount);
        memcpy(game.item_types.type[K], row, sizeof row);
        game.item_types.type[K][7] = cases[k].b7;
        game.item_types.type[K][14] = 0; /* no ammunition */
        uc_weapon(a, K, 0);
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
    }
    /* No weapon readied (slot 0 empty, an item carried): nothing. */
    cok_character *a, *t;
    uc_duel(&a, &t, 0x42, false, 9);
    game.item_types.type[K][7] = 1;
    uc_weapon(a, K, 0);
    a->slots[0] = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.effects.rolls.amount16 == 9);
    /* A bow (type K, flags 9: arrows in slot 11): the arrows' type (K + 1) decides. */
    uint8_t next[16];
    memcpy(next, game.item_types.type[K + 1], sizeof next);
    static const struct { uint8_t bow7, arrows7; int16_t want; } shot[] = {{0x80, 1, 4}, {1, 0x80, 9}};
    for (size_t k = 0; k < sizeof shot / sizeof *shot; ++k) {
        uc_duel(&a, &t, 0x42, false, 9);
        game.item_types.type[K][7] = shot[k].bow7;
        game.item_types.type[K][14] = 9;
        game.item_types.type[K + 1][7] = shot[k].arrows7;
        uc_weapon(a, K + 1, 0); /* the arrows, item 1 */
        uc_weapon(a, K, 0);     /* the bow, item 2, readied */
        a->slots[11] = 1;
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == shot[k].want);
    }
    /* Arrows of a type past ITEMS: the table is read past, a stop. */
    uc_duel(&a, &t, 0x42, false, 9);
    game.item_types.type[K][14] = 9;
    uc_weapon(a, 200, 0);
    uc_weapon(a, K, 0);
    a->slots[11] = 1;
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && strstr(game.error, "ae3e") != NULL &&
          strstr(game.error, "0e98") != NULL);
    memcpy(game.item_types.type[K + 1], next, sizeof next);
    /* No selected member: 07d4 reads through DS:ad67, a stop. */
    uc_duel(&a, &t, 0x42, false, 9);
    game.item_types.type[K][14] = 0;
    game.vm.character = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && strstr(game.error, "ad67") != NULL &&
          strstr(game.error, "0e98") != NULL);
    /* A removal runs it (no flag test): halved. */
    uc_duel(&a, &t, 0x42, true, 9);
    game.item_types.type[K][7] = 0;
    uc_weapon(a, K, 0);
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0x42), 0x42) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 4 && cok_character_find_effect(t, 0x42) == NULL);
    memcpy(game.item_types.type[K], row, sizeof row);
    uc_end();
}

/* 0x67 (78e4:1a95 -> 0d35(1); ev 5): the damage word and byte are 0 unless the weapon's bonus is 1 or more, unsigned (0x80 and
 * a cursed 0xff pass, 0 does not), or with no weapon the selected member's race word is 7 and its highest level 5 or more (4
 * fails, race 6 fails, the word 0x107 fails). The row's value is the need: a copy with 3 needs a bonus of 3 or a highest level
 * of 9. No selected member stops (0d35). A removal runs it. Mutants: the bonus compared signed, `>` for `>=`, the race's byte
 * alone, the need 1 hard-coded. */
static void test_undead_c_needs_bonus(void)
{
    static const struct { uint8_t bonus; int16_t want; } armed[] = {{0, 0}, {1, 9}, {2, 9}, {0x80, 9}, {0xff, 9}};
    for (size_t k = 0; k < sizeof armed / sizeof *armed; ++k) {
        cok_character *a, *t;
        uc_duel(&a, &t, 0x67, false, 9);
        uc_weapon(a, 0x12, armed[k].bonus);
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == armed[k].want && game.effects.rolls.amount == (uint8_t)armed[k].want);
    }
    static const struct { uint16_t race; uint8_t highest; int16_t want; } bare[] = {
        {7, 5, 300}, {7, 4, 0}, {7, 0xff, 300}, {6, 18, 0}, {0x107, 18, 0}, {0, 18, 0},
    };
    for (size_t k = 0; k < sizeof bare / sizeof *bare; ++k) {
        cok_character *a, *t;
        uc_duel(&a, &t, 0x67, false, 300);
        cok_combat_set_field_word(R, a->record, COK_FIELD_RACE, bare[k].race);
        cok_field_set8(R->character, a->record, COK_FIELD_HIGHEST_LEVEL, bare[k].highest);
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == bare[k].want && game.effects.rolls.amount == (uint8_t)bare[k].want);
    }
    /* The need from the row (0d8c's 3, as part 37a's 0x3c passes): bonus 2 fails, 3 passes; bare, level 8 fails, 9 passes. */
    uc_rules = *R;
    CHECK(R->effects.count <= 0x100);
    memcpy(uc_handlers, R->effects.handlers, R->effects.count * sizeof *uc_handlers);
    uc_handlers[0x67].value = 3;
    uc_rules.effects.handlers = uc_handlers;
    static const struct { int armed; uint8_t v; int16_t want; } three[] = {{1, 2, 0}, {1, 3, 9}, {0, 8, 0}, {0, 9, 9}};
    for (size_t k = 0; k < sizeof three / sizeof *three; ++k) {
        cok_character *a, *t;
        uc_duel(&a, &t, 0x67, false, 9);
        game.rules = game.effects.rules = &uc_rules;
        if (three[k].armed) {
            uc_weapon(a, 0x12, three[k].v);
        } else {
            cok_combat_set_field_word(R, a->record, COK_FIELD_RACE, 7);
            cok_field_set8(R->character, a->record, COK_FIELD_HIGHEST_LEVEL, three[k].v);
        }
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == three[k].want);
        game.rules = game.effects.rules = R;
    }
    /* No selected member: a stop. */
    cok_character *a, *t;
    uc_duel(&a, &t, 0x67, false, 9);
    game.vm.character = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && strstr(game.error, "ad67") != NULL &&
          strstr(game.error, "0d35") != NULL);
    /* A removal runs it (no flag test): bare and race 0, the damage goes. */
    uc_duel(&a, &t, 0x67, true, 9);
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0x67), 0x67) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0);
    uc_end();
}

/* 0xa8 (78e4:35ca, MUMMY's; ev 5, 6): a damage type of both fire (1) and magic (8) adds the dice count (DS:b7f4) to the damage
 * word: 9 and 0x19 do, 1, 8 and 0 do not; 100 + 200 is 300 (the byte 44); -5 + 3 is -2. No weapon read, no selected member
 * needed. In the melee (cok_combat_damage_roll) event 5 sees the type left from before (52db:01dd clears it after the events):
 * a stale 9 adds the roll's one die, 0 adds nothing. Mutants: `||` for `&&`, the dice as signed, the type cleared before event 5. */
static void test_undead_c_fire_dice(void)
{
    static const struct { uint8_t type, event; int16_t amount; uint8_t dice; int16_t want; } cases[] = {
        {9, 6, 7, 3, 10}, {0x19, 6, 7, 3, 10}, {1, 6, 7, 3, 7}, {8, 6, 7, 3, 7}, {0, 6, 7, 3, 7},
        {9, 5, 7, 3, 10}, {9, 6, 100, 200, 300}, {9, 6, -5, 3, -2}, {9, 5, 7, 0, 7},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_character *a, *t;
        uc_duel(&a, &t, 0xa8, false, cases[k].amount);
        game.vm.character = NULL;
        game.effects.rolls.damage_type = cases[k].type;
        game.effects.rolls.dice = cases[k].dice;
        CHECK(cok_effects_dispatch(&game.effects, t, cases[k].event) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
    }
    /* The melee's damage roll: 1d4 of 3, the type left at 9 by an earlier spell: 3 + the one die; then the type is 0. */
    for (int stale = 0; stale < 2; ++stale) {
        cok_character *a, *t;
        uc_duel(&a, &t, 0xa8, false, 0);
        dice(a, 1, 4, 0);
        game.effects.rolls.damage_type = stale ? 9 : 0;
        game.vm.seed = seed_from(1, (const unsigned[]){4, 3, 3});
        CHECK(cok_combat_damage_roll(&game, a, t, 1) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.dice == 1 && game.effects.rolls.amount16 == (stale ? 4 : 3) &&
              game.effects.rolls.damage_type == 0);
    }
    /* A removal runs it (no flag test). */
    cok_character *a, *t;
    uc_duel(&a, &t, 0xa8, true, 7);
    game.effects.rolls.damage_type = 9;
    game.effects.rolls.dice = 2;
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0xa8), 0xa8) && game.effects.rolls.amount16 == 9);
    uc_end();
}

/* 0xa9 (78e4:35e8, MUMMY's; ev 5): the weapon whose bonus is above 0, signed (1 and 0x7f; not 0, 0x80 or a cursed 0xff), halves
 * the damage word (-7 is -3, 301 is 150); no weapon does nothing. No selected member stops (35e8). A removal runs it. Mutants:
 * the bonus unsigned, `>= 0`, the byte halved. */
static void test_undead_c_bonus_half(void)
{
    static const struct { uint8_t bonus; int16_t amount, want; } cases[] = {
        {1, 9, 4}, {0x7f, 9, 4}, {0, 9, 9}, {0x80, 9, 9}, {0xff, 9, 9}, {2, -7, -3}, {2, 301, 150},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_character *a, *t;
        uc_duel(&a, &t, 0xa9, false, cases[k].amount);
        uc_weapon(a, 0x12, cases[k].bonus);
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
    }
    cok_character *a, *t;
    uc_duel(&a, &t, 0xa9, false, 9);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.effects.rolls.amount16 == 9); /* no weapon */
    game.vm.character = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && strstr(game.error, "ad67") != NULL &&
          strstr(game.error, "35e8") != NULL);
    uc_duel(&a, &t, 0xa9, true, 9);
    uc_weapon(a, 0x12, 2);
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0xa9), 0xa9) && game.effects.rolls.amount16 == 4);
    uc_end();
}

/* part 35d: the larger three of the undead (0x89 the GHAST's stench and its 0x94, 0xab the MUMMY's fear, 0x7c the
 * VAMPIREs' gaze). */

/* A seed whose first d20 (a save's) is d, then the flash's four draws (cok_arena_flash: one random(1000) a frame), and
 * so on for n saves; *after is the seed after them all. */
static uint32_t saves_seed(unsigned n, const unsigned *d20, const bool *flashed, uint32_t *after)
{
    for (uint32_t start = 1;; ++start) {
        uint32_t s = start;
        bool ok = true;
        for (unsigned i = 0; i < n && ok; ++i) {
            ok = cok_dice(&s, 1, 20) == d20[i];
            if (flashed[i])
                for (unsigned k = 0; k < 4; ++k) cok_tp_random(&s, 1000);
        }
        if (ok) {
            *after = s;
            return start;
        }
    }
}

/* 78e4:2391 (0x89, the GHAST's stench; ev 0x0f, no flag test). The GHAST t (side 1) at 6, 5 with a (side 0) beside it:
 * "emits an evil stench", the list around t (range 1: t, then a), a's save of type 4 with bonus 0 (10 against 11 fails), no 0x76, so
 * "Affected" flashes on a and 0x94 (0 minutes, value 0xff, flag 0) goes on t, not a; the seed is after the d20 and the
 * flash's four draws. A natural 20 saves: nothing flashed or added. A holder of 0x76 that fails: no flash, no 0x94. One
 * on t's side, or two cells off, is not saved for (no draw). Two that fail add two 0x94 to t. */
static void test_undead_d_stench(void)
{
    const cok_character_layout *L = R->character;
    game.vm.mode = 5;
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    cok_field_set8_at(L, a->record, COK_FIELD_SAVING_THROW, 4, 11);
    CHECK(cok_character_add_effect(t, 0x89, 0, 0xff, false) != NULL);
    uint32_t after;
    game.vm.seed = saves_seed(1, (const unsigned[]){10}, (const bool[]){true}, &after);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("emits an evil stench") && LOGGED("Affected") && game.vm.seed == after);
    CHECK(game.effects.rolls.save_roll == 10 && game.effects.rolls.save_type == 4);
    cok_effect *n = cok_character_find_effect(t, 0x94);
    CHECK(n != NULL && n->duration == 0 && n->value == 0xff && !n->on_remove && effects_of(t, 0x94) == 1);
    CHECK(cok_character_find_effect(a, 0x94) == NULL && game.combat.listed_count == 2);
    /* A natural 20: nothing flashed or added. */
    CHECK(cok_effects_remove(&game.effects, t, n, 0x94));
    log_text[0] = '\0';
    game.vm.seed = saves_seed(1, (const unsigned[]){20}, (const bool[]){false}, &after);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("emits an evil stench") && !LOGGED("Affected") && game.vm.seed == after);
    CHECK(cok_character_find_effect(t, 0x94) == NULL);
    /* a holds 0x76 (the save's own 1 and one draw): no flash, no 0x94. */
    cok_effect *ward = cok_character_add_effect(a, 0x76, 0, 0, false);
    CHECK(ward != NULL);
    log_text[0] = '\0';
    game.vm.seed = 1;
    after = after_draws(1, 1, 20);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("Affected") && cok_character_find_effect(t, 0x94) == NULL && game.vm.seed == after);
    CHECK(cok_effects_remove(&game.effects, a, ward, 0x76));
    /* On t's side: no save drawn. */
    set_side(a, 1);
    game.vm.seed = 1;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == 1 && cok_character_find_effect(t, 0x94) == NULL);
    battle_clear();
    /* Two cells off (8, 5) is not listed at range 1; b at 6, 6 and c at 7, 5 fail and each adds a 0x94 to t. */
    t = record('G', 1, 0);
    place(t, 6, 5);
    a = record('A', 0, 0);
    place(a, 8, 5);
    cok_character *b = record('B', 0, 0), *c = record('C', 0, 0);
    place(b, 6, 6);
    place(c, 7, 5);
    cok_field_set8_at(L, b->record, COK_FIELD_SAVING_THROW, 4, 10);
    cok_field_set8_at(L, c->record, COK_FIELD_SAVING_THROW, 4, 10);
    CHECK(cok_character_add_effect(t, 0x89, 0, 0xff, false) != NULL);
    game.vm.seed = saves_seed(2, (const unsigned[]){1, 1}, (const bool[]){true, true}, &after);
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(game.combat.listed_count == 3 && effects_of(t, 0x94) == 2 && count_of("Affected") == 2);
    CHECK(game.vm.seed == after);
    battle_clear();
}

/* 78e4:250b (0x94; ev 0x0a): the attack roll 2 worse (a byte: 1 becomes 0xff); removed with flag 1 it runs too (no flag
 * test). 78e4:2391 runs on its removal with flag 1 as well; outside a battle it stops, cited. */
static void test_undead_d_flags(void)
{
    game.vm.mode = 5;
    cok_character *a, *t;
    duel(&a, &t);
    cok_effect *n = cok_character_add_effect(t, 0x94, 0, 0xff, true);
    CHECK(n != NULL);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0a) && game.effects.rolls.attack_roll == 8);
    game.effects.rolls.attack_roll = 1;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0a) && game.effects.rolls.attack_roll == 0xff);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_remove(&game.effects, t, n, 0x94) && game.effects.rolls.attack_roll == 8);
    /* 0x89 removed with flag 1: the stench runs (a on t's side: no save). */
    set_side(a, 1);
    n = cok_character_add_effect(t, 0x89, 0, 0xff, true);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, n, 0x89) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("emits an evil stench"));
    /* Outside a battle: the camp's text and the freed list, a stop. */
    game.vm.mode = 0;
    n = cok_character_add_effect(t, 0x89, 0, 0xff, false);
    CHECK(!cok_effects_run(&game.effects, t, 0x89, n) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(game.error, "78e4:2391") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.vm.mode = 5;
    battle_clear();
}

/* 78e4:36db (0xab, the MUMMY's fear; ev 8). The MUMMY m (side 1); a (side 0, able to act) saves (type 0) at 13 with
 * a d20 of 10: with the sides [5, ..] and race 0 the bonus is 0 and it fails: 1d4 minutes of 0x34 (value 0x0c, flag
 * 0) and "is paralyzed with fear"; the 0xab is gone from every record (m's, a second MUMMY's, which then does
 * nothing at its event 8, and an inactive member's, who is not saved for); one on m's side is not saved for; the seed
 * is after the d20, the d4 and the flash's four draws.
 * With the sides [6, ..] the bonus is 1, and race 6 adds 2: 13, a made save, "is Unaffected" and no 0x34. */
static void test_undead_d_mummy(void)
{
    const cok_character_layout *L = R->character;
    game.vm.mode = 5;
    battle_clear();
    cok_character *m = record('M', 1, 0), *a = record('A', 0, 0), *z = record('Z', 1, 0), *b = record('B', 0, 0),
                  *f = record('F', 1, 0);
    place(m, 6, 5);
    place(a, 5, 5);
    place(z, 9, 9);
    place(b, 2, 2);
    place(f, 3, 9);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, 0x19));
    cok_field_set8(L, m->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, a->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, z->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, f->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, b->record, COK_FIELD_ACTIVE, 0); /* not able to act */
    cok_field_set8_at(L, a->record, COK_FIELD_SAVING_THROW, 0, 13);
    cok_field_set8_at(L, b->record, COK_FIELD_SAVING_THROW, 0, 13); /* it would fail, were it saved for */
    CHECK(cok_character_add_effect(m, 0xab, 0, 0xff, false) != NULL);
    CHECK(cok_character_add_effect(z, 0xab, 0, 0xff, false) != NULL);
    CHECK(cok_character_add_effect(b, 0xab, 0, 0xff, false) != NULL);
    game.combat.sides[0] = 5;
    game.combat.sides[1] = 3;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    uint8_t minutes = draw_number(game.vm.seed, 2, 4);
    uint32_t after = after_draws(game.vm.seed, 2, 4); /* the d20 and the d4, one draw each */
    for (unsigned k = 0; k < 4; ++k) cok_tp_random(&after, 1000); /* the flash's four frames */
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, m, 8) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll == 10 && game.vm.seed == after);
    cok_effect *held_a = cok_character_find_effect(a, 0x34);
    CHECK(held_a != NULL && held_a->duration == minutes && held_a->value == 0x0c && !held_a->on_remove);
    CHECK(LOGGED("is paralyzed with fear") && count_of("is paralyzed with fear") == 1);
    CHECK(cok_character_find_effect(m, 0xab) == NULL && cok_character_find_effect(z, 0xab) == NULL);
    CHECK(cok_character_find_effect(b, 0xab) == NULL && cok_character_find_effect(b, 0x34) == NULL);
    CHECK(cok_character_find_effect(f, 0x34) == NULL && cok_character_find_effect(z, 0x34) == NULL);
    /* The second MUMMY's event 8 finds no 0xab: no draw. */
    uint32_t seed = game.vm.seed;
    CHECK(cok_effects_dispatch(&game.effects, z, 8) && game.vm.seed == seed);
    CHECK(cok_effects_remove(&game.effects, a, held_a, 0x34));
    /* The sides [6, ..]: bonus 1, 11 fails against 13; race 6 adds 2: 13 saves, "is Unaffected", no 0x34. */
    game.combat.sides[0] = 6;
    CHECK(cok_character_add_effect(m, 0xab, 0, 0xff, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    CHECK(cok_effects_dispatch(&game.effects, m, 8) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll == 11 && (held_a = cok_character_find_effect(a, 0x34)) != NULL);
    CHECK(cok_effects_remove(&game.effects, a, held_a, 0x34));
    cok_combat_set_field_word(R, a->record, COK_FIELD_RACE, 6);
    CHECK(cok_character_add_effect(m, 0xab, 0, 0xff, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, m, 8) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll == 13 && cok_character_find_effect(a, 0x34) == NULL);
    CHECK(LOGGED("is Unaffected") && !LOGGED("is paralyzed with fear"));
    /* The race's word: 0x0106 is not 6. */
    cok_combat_set_field_word(R, a->record, COK_FIELD_RACE, 0x0106);
    CHECK(cok_character_add_effect(m, 0xab, 0, 0xff, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    CHECK(cok_effects_dispatch(&game.effects, m, 8) && game.effects.rolls.save_roll == 11);
    CHECK((held_a = cok_character_find_effect(a, 0x34)) != NULL && cok_effects_remove(&game.effects, a, held_a, 0x34));
    /* A MUMMY on side 0 (a member holding it) frightens side 1, not its own. */
    cok_combat_set_field_word(R, a->record, COK_FIELD_RACE, 0);
    cok_field_set8_at(L, f->record, COK_FIELD_SAVING_THROW, 0, 13);
    CHECK(cok_character_add_effect(a, 0xab, 0, 0xff, false) != NULL);
    game.combat.sides[1] = 3;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(cok_effects_dispatch(&game.effects, a, 8) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(a, 0x34) == NULL && cok_character_find_effect(b, 0x34) == NULL);
    CHECK(cok_character_find_effect(m, 0x34) != NULL || cok_character_find_effect(z, 0x34) != NULL);
    /* No flag test: a node of flag 1 removed runs the fear, whose own removal of 0xab finds that node again (017d runs
     * the handler before it unlinks): the original recurses until its stack wraps; the port stops 64 deep. */
    cok_effect *own = cok_character_add_effect(m, 0xab, 0, 0xff, true);
    CHECK(!cok_effects_remove(&game.effects, m, own, 0xab) && game.vm.status == COK_ECL_EFFECT_FAILED);
    CHECK(strstr(game.error, "64 removals deep") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    battle_clear();
}

/* 7e76:11d6 (0x7c, the VAMPIREs' gaze; no list). Outside a battle it stops at the camp's targets (2d99:0fd1); with no
 * one selected, 52db:1f78's caster is read through NULL. In a battle the VAMPIRE v, selected, with a of no worth to
 * Charm Person (+0xc8 bit 2 clear) is not done: nothing said, the images flag cleared by the targets. With a worth
 * it, v picks a by the computer's aim, "gazes", turns to it (west, 6) and Charm Person's handler (7fd8:022a, band c1)
 * runs on a; after it the spell is left 0x0a, the damage type is 0 (849a:000c's guard) and the flag is cleared. */
static void test_undead_d_gaze(void)
{
    cok_character *a, *v;
    duel(&a, &v);
    cok_effect *n = cok_character_add_effect(v, 0x7c, 0, 0xff, false);
    CHECK(n != NULL);
    game.vm.mode = 0;
    game.vm.character = v->record;
    CHECK(!cok_effects_run(&game.effects, v, 0x7c, n) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(game.error, "2d99:0fd1") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.vm.mode = 5;
    game.vm.character = NULL;
    CHECK(!cok_effects_run(&game.effects, v, 0x7c, n) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "52db:1f78") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    /* A target of no worth to Charm Person (+0xc8 bit 2 clear): not done, nothing said, no draw of the cast. */
    game.vm.character = v->record;
    game.vm.abort = false;
    game.effects.rolls.damage_type = 0;
    game.effects.rolls.spell = 0;
    game.effects.rolls.images = 1;
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, v, 0x7c, n) && game.vm.status == COK_ECL_OK && !LOGGED("gazes"));
    CHECK(game.effects.rolls.damage_type == 0 && game.effects.rolls.spell == 0 && game.effects.rolls.images == 0);
    /* Size 1 and +0xc8 bit 2: a is picked; "gazes", v faces it (west, 6), and Charm Person's handler runs. */
    cok_field_set8_at(R->character, a->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
    cok_field_set8(R->character, a->record, COK_FIELD_SIZE, 1);
    v->combat->facing = 2;
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, v, 0x7c, n) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gazes") && (LOGGED("is charmed") || LOGGED("is Unaffected")));
    CHECK(game.spell_targets[1] == a && game.spell_x == 5 && game.spell_y == 5 && v->combat->facing == 6);
    CHECK(game.effects.rolls.damage_type == 0 && game.effects.rolls.spell == 0x0a && game.effects.rolls.images == 0);
    /* The images flag across the cast: a target with Mirror Image (0x1c, seven images) loses none to Charm Person
     * (its +0x13 word is 1, so 78e4:0580 keeps the image with the flag set), whatever the d8 of event 9 gives: twelve
     * seeds at which the computer's aim picks it (the pick draws, so some seeds pick no one). */
    unsigned gazed = 0;
    for (uint32_t seed = 1; seed <= 400 && gazed < 12; ++seed) {
        while (a->effects != NULL) CHECK(cok_effects_remove(&game.effects, a, a->effects, a->effects->id));
        CHECK(cok_character_add_effect(a, 0x1c, 0, 0xe0, false) != NULL);
        set_side(a, 0);
        set_npc(a, 0, 0);
        cok_field_set8_at(R->character, a->record, COK_FIELD_CREATURE_FLAGS, 1, 2); /* the charm's stats clear them */
        cok_field_set8(R->character, a->record, COK_FIELD_SIZE, 1);
        game.vm.seed = seed;
        log_text[0] = '\0';
        CHECK(cok_effects_run(&game.effects, v, 0x7c, n) && game.vm.status == COK_ECL_OK);
        CHECK(!LOGGED("lost an image") && cok_character_find_effect(a, 0x1c)->value == 0xe0);
        gazed += LOGGED("gazes");
    }
    CHECK(gazed == 12);
    while (a->effects != NULL) CHECK(cok_effects_remove(&game.effects, a, a->effects, a->effects->id));
    set_side(a, 0);
    /* No flag test: a node of flag 1 removed runs the gaze too (the targets clear the images flag). */
    cok_effect *own = cok_character_add_effect(v, 0x7c, 0, 0xff, true);
    game.effects.rolls.images = 1;
    CHECK(cok_effects_remove(&game.effects, v, own, 0x7c) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.images == 0);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    game.effects.rolls.images = 0;
    game.effects.rolls.spell = 0;
    game.effects.rolls.damage_type = 0;
    game.vm.character = NULL;
    battle_clear();
}

/* part 36c: the mages' and the BAKALI's effects (queen_effect.c). The fire touch 7e76:0ad9 (0x79, and 0x6c, which shares it) at
 * the holder's combat target: the target's type 4 save (bonus 0; the record's type 4 word 10, its type 0 word 20 so a
 * wrong type shows), then 2d6, the damage type 9, the dice count 2 (DS:b7f4), halved by a made save. The save's d20 is
 * drawn before the dice: the seed is after three draws. Nothing outside a battle, with no target (no draw) or NULL
 * combat record (a stop). */
static void mage_hit_setup(cok_character **a, cok_character **t)
{
    const cok_character_layout *L = R->character;
    duel(a, t);
    game.vm.mode = 5;
    (*a)->combat->target = (*t)->record;
    cok_field_set8_at(L, (*t)->record, COK_FIELD_SAVING_THROW, 0, 20);
    cok_field_set8_at(L, (*t)->record, COK_FIELD_SAVING_THROW, 4, 10);
    cok_field_set8(L, (*t)->record, COK_FIELD_SAVE_BONUS, 0);
    cok_field_set8(L, (*t)->record, COK_FIELD_MAX_HIT_POINTS, 60);
    cok_field_set8(L, (*t)->record, COK_FIELD_HIT_POINTS, 60);
}

static void test_mages_fire_touch(void)
{
    const cok_character_layout *L = R->character;
    static const struct { uint8_t event; uint8_t id; } ev[] = {{2, 0x79}, {3, 0x79}, {3, 0x6c}};
    for (size_t k = 0; k < sizeof ev / sizeof *ev; ++k) {
        cok_character *a, *t;
        mage_hit_setup(&a, &t);
        CHECK(cok_character_add_effect(a, ev[k].id, 0, 0, false) != NULL);
        /* Made (d20 15 against 10): 2d6 of 4 and 3 (drawn after the save's d20) is 7, halved to 3. */
        game.vm.seed = seed_from(3, (const unsigned[]){20, 15, 15, 6, 4, 4, 6, 3, 3});
        b_reset();
        set_rolls(0, 0, 0);
        game.effects.rolls.dice = 0;
        CHECK(cok_effects_dispatch(&game.effects, a, ev[k].event) && game.vm.status == COK_ECL_OK);
        CHECK(cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 57);
        CHECK(game.effects.rolls.damage_type == 9 && game.effects.rolls.dice == 2 && game.effects.rolls.save_roll == 15);
        /* Failed (d20 5): 2d6 of 7 in full, and the type 4 save is the one checked (type 0 would fail it at 15 too). */
        cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 60);
        game.vm.seed = seed_from(3, (const unsigned[]){20, 5, 5, 6, 4, 4, 6, 3, 3});
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, ev[k].event) && game.vm.status == COK_ECL_OK);
        CHECK(cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 53 && game.effects.rolls.save_roll == 5);
    }
    /* Outside a battle: nothing, no draw. */
    cok_character *a, *t;
    mage_hit_setup(&a, &t);
    CHECK(cok_character_add_effect(a, 0x79, 0, 0, false) != NULL);
    game.vm.mode = 0;
    game.vm.seed = 5;
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && game.vm.seed == 5);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 60);
    /* No target: nothing, no draw. */
    game.vm.mode = 5;
    a->combat->target = NULL;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && game.vm.seed == 5);
    /* A NULL combat record: read through NULL, a stop. */
    a->combat->target = t->record;
    cok_combat_record *keep = a->combat;
    a->combat = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "dqk 7e76:0ad9 reads the holder's combat block") != NULL);
    a->combat = keep;
    battle_clear();
}

/* part 36c: 78e4:20c9 (0x7a, the armour: ev 0x0b; no flag test). AC and AC behind rise by 4 (the row's value) on the event, and
 * again when the node is removed, whatever its flag (the handler adds on every run). Mutants: applied_only; AC alone. */
static void test_mages_armour(void)
{
    const cok_character_layout *L = R->character;
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8(L, t->record, COK_FIELD_AC, 10);
    cok_field_set8(L, t->record, COK_FIELD_AC_BEHIND, 12);
    CHECK(cok_character_add_effect(t, 0x7a, 0, 0, false) != NULL);
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0b) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_AC) == 14 && cok_field_u8(L, t->record, COK_FIELD_AC_BEHIND) == 16);
    cok_effect *e = cok_character_add_effect(t, 0x7a, 1, 0, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, t, e, 0x7a) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_AC) == 18 && cok_field_u8(L, t->record, COK_FIELD_AC_BEHIND) == 20);
    battle_clear();
}

/* part 36c: 78e4:20dd (0x7b, the mind guard; ev 9: an effect being added). A pending 0x0b, 0x23, 0x34, 0x44 or 0x6f is cancelled
 * (the damage word and the pending effect cleared); 0x3d (DKK's Mind Blank's) and 0x35 are kept. A removed node (flag 1) runs it
 * too. Mutants: 0x3d for 0x44; the 0x6f dropped; applied_only. */
static void test_mages_mind_guard(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(t, 0x7b, 0, 0, false) != NULL);
    static const struct { uint8_t pending; bool cancelled; } cases[] = {
        {0x34, true}, {0x44, true}, {0x3d, false}, {0x0b, true}, {0x23, true}, {0x6f, true}, {0x35, false},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        set_rolls(300, 0, 0);
        game.effects.rolls.pending = cases[k].pending;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.vm.status == COK_ECL_OK);
        if (cases[k].cancelled)
            CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && game.effects.rolls.pending == 0);
        else
            CHECK(game.effects.rolls.amount16 == 300 && game.effects.rolls.pending == cases[k].pending);
    }
    set_rolls(300, 0, 0);
    game.effects.rolls.pending = 0x44;
    cok_effect *e = cok_character_add_effect(t, 0x7b, 1, 0, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, t, e, 0x7b) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.pending == 0);
    set_rolls(0, 0, 0);
    battle_clear();
}

/* part 36c: 78e4:4207 (0xc0, the BAKALI's cold; ev 6). With bit 2 of the damage type (cold, 0x0a, 0x22) the damage word grows by a
 * fifth of itself, signed: 20 is 24, 4 is 4, -7 is -8; fire (0x21) and type 0 are unchanged. The byte follows. Mutants: `& 0x20`;
 * unsigned division; a quarter. */
static void test_mages_cold_weak(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0xc0, 0, 0, false) != NULL);
    static const struct { uint8_t type; int16_t amount, want; } cases[] = {
        {0x0a, 20, 24}, {0x22, 20, 24}, {0x0a, 4, 4}, {0x0a, -7, -8}, {0x21, 20, 20}, {0x00, 20, 20}, {0x09, 300, 300},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        set_rolls(cases[k].amount, cases[k].type, 10);
        CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
    }
    /* A removed node (flag 1) runs it too. */
    cok_effect *e = cok_character_add_effect(t, 0xc0, 1, 0, true);
    set_rolls(20, 0x0a, 10);
    CHECK(e != NULL && cok_effects_remove(&game.effects, t, e, 0xc0) && game.effects.rolls.amount16 == 24);
    set_rolls(0, 0, 0);
    battle_clear();
}

/* Part 36d: the draconians' living powers (queen_effect.c's draconian_grip, draconian_lose, draconian_venom): the BAAZ's
 * grip 0xbb (78e4:3f58, ev 5: the selected member a strikes the holder t, adjacent unless said) and the KAPAK's venom 0xc7
 * (78e4:4830, ev 2 and 3). */

/* The holder t (0xbb) beside the selected member a (DS:ad67), the damage word, a's dexterity byte, the seed. */
static void dr_setup(cok_character **a, cok_character **t, int8_t tx, int8_t ty, int16_t amount, uint8_t dex)
{
    duel_at(a, t, tx, ty);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(*t, 0xbb, 0, 0, false) != NULL);
    game.vm.character = (*a)->record;
    set_rolls(amount, 0, 0);
    game.effects.rolls.spell = 0;
    cok_field_set8_at(R->character, (*a)->record, COK_FIELD_SCORE, COK_SCORE_DEXTERITY, dex);
    b_reset();
}

/* A weapon (type, bonus, the flag at +0x34, the name at +0x2b) readied (+0x32: a slot holds only readied items) in
 * slot 0. */
static void dr_weapon(cok_character *a, uint8_t type, uint8_t bonus, uint8_t flag, uint8_t name)
{
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x28] = type;
    item[0x30] = bonus;
    item[0x32] = 1;
    item[0x34] = flag;
    item[0x2b] = name;
    CHECK(cok_character_insert_item(a, a->item_count, item));
    a->slots[0] = a->item_count;
}

static void dr_end(void)
{
    free(game.lost_weapons);
    game.lost_weapons = NULL;
    game.lost_weapon_count = 0;
    game.vm.character = NULL;
    game.effects.rolls.spell = 0;
    set_rolls(0, 0, 0);
    battle_clear();
}

/* 0xbb, the lost weapon (78e4:3f58, the d20 at or above dex - 3 (7 for 10); the weapon unreadied, copied with its owner to
 * the lost weapons, removed from a and the slot 0 cleared; "loses his weapon" waited (one draw), the d20 drawn and one more
 * draw for the wait. The return is at the battle's end (75cc:1297, not run here). */
static void test_draconians_grip_lose(void)
{
    cok_character *a, *t;
    dr_setup(&a, &t, 6, 5, 6, 10);
    uint8_t carried[COK_ITEM_SIZE] = {0}; /* an item carried before the weapon: the weapon is not the first */
    carried[0x28] = 0x12;
    carried[0x30] = 1;
    CHECK(cok_character_insert_item(a, 0, carried));
    dr_weapon(a, 0x12, 0, 0, 0);
    uint8_t before[COK_ITEM_SIZE];
    memcpy(before, a->items[1], sizeof before);
    before[0x32] = 0; /* copied after the unready (86b8:1965 at 4049, the copy at 4050) */
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    cok_tp_random(&want, 1000); /* the say's wait (speed 0: one draw) */
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("loses his weapon"));
    CHECK(a->item_count == 1 && a->items[0][0x30] == 1 && a->slots[0] == 0);
    CHECK(game.lost_weapon_count == 1 && game.lost_weapons[0].owner == a->record);
    CHECK(memcmp(game.lost_weapons[0].item, before, sizeof before) == 0);
    CHECK(game.vm.seed == want);
    dr_end();
    /* A bow readied in slot 0 (type 3, ammunition type 4) with its arrows (index 0, slot 11): the arrows are the item
     * struck (07d4), lost and removed; the bow stays in the list and the weapon slot 0 is cleared (not the bow's). */
    uint8_t row[16], next[16];
    memcpy(row, game.item_types.type[3], sizeof row);
    memcpy(next, game.item_types.type[4], sizeof next);
    game.item_types.type[3][14] = 9;
    dr_setup(&a, &t, 6, 5, 6, 10);
    uint8_t arrows[COK_ITEM_SIZE] = {0}, bow[COK_ITEM_SIZE] = {0};
    arrows[0x28] = 4;
    arrows[0x32] = 1;
    bow[0x28] = 3;
    bow[0x32] = 1;
    CHECK(cok_character_insert_item(a, a->item_count, arrows));
    CHECK(cok_character_insert_item(a, a->item_count, bow));
    a->slots[0] = 2;
    a->slots[11] = 1;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    uint32_t after = after_draws(game.vm.seed, 1, 20);
    cok_tp_random(&after, 1000);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("loses his weapon") && game.vm.seed == after);
    CHECK(game.lost_weapon_count == 1 && game.lost_weapons[0].item[0x28] == 4 && game.lost_weapons[0].owner == a->record);
    CHECK(a->item_count == 1 && a->items[0][0x28] == 3 && a->slots[0] == 0 && a->slots[11] == 0);
    CHECK(game.lost_weapons[0].item[0x32] == 0 && a->items[0][0x32] == 1); /* the arrows unreadied, the bow left readied */
    memcpy(game.item_types.type[3], row, sizeof row);
    memcpy(game.item_types.type[4], next, sizeof next);
    dr_end();
}

/* The early returns and the one d20 (78e4:3f58): distance 2 (no draw), damage 0 and 7 (no draw), the d20 below dex - 3
 * (one draw, nothing said), a spell being cast (one draw, nothing), no weapon (one draw), a cursed weapon (one draw, no
 * words; the weapon kept). */
static void test_draconians_grip_keep(void)
{
    cok_character *a, *t;
    uint32_t seed = 5;
    dr_setup(&a, &t, 7, 5, 6, 10); /* distance 2 */
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.seed = seed;
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == seed && a->item_count == 1 && !LOGGED("loses"));
    dr_end();
    dr_setup(&a, &t, 6, 5, 0, 10); /* no damage */
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.seed = seed;
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == seed && a->item_count == 1 && !LOGGED("loses"));
    dr_end();
    dr_setup(&a, &t, 6, 5, 7, 10); /* not a multiple of 3 */
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.seed = seed;
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == seed && a->item_count == 1 && !LOGGED("loses"));
    dr_end();
    /* The d20 below dex - 3 (7): 6 draws nothing more. */
    dr_setup(&a, &t, 6, 5, 6, 10);
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 6});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && a->item_count == 1 && !LOGGED("loses"));
    dr_end();
    /* A spell being cast: the d20 passes the dexterity test, then nothing. */
    dr_setup(&a, &t, 6, 5, 6, 10);
    dr_weapon(a, 0x12, 0, 0, 0);
    game.effects.rolls.spell = 0x0a;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    want = after_draws(game.vm.seed, 1, 20);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && a->item_count == 1 && !LOGGED("loses"));
    dr_end();
    /* No weapon readied (an item carried, slot 0 empty): one draw. */
    dr_setup(&a, &t, 6, 5, 6, 10);
    dr_weapon(a, 0x12, 0, 0, 0);
    a->slots[0] = 0;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    want = after_draws(game.vm.seed, 1, 20);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && a->item_count == 1 && !LOGGED("loses"));
    dr_end();
    /* A cursed weapon (+0x34 1): one draw, no words, kept. */
    dr_setup(&a, &t, 6, 5, 6, 10);
    dr_weapon(a, 0x12, 0, 1, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    want = after_draws(game.vm.seed, 1, 20);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && a->item_count == 1 && a->slots[0] == 1 && !LOGGED("loses"));
    dr_end();
}

/* The spiritual hammer (type 6, named 0x79): the words, then nothing (the hammer kept, nothing lost). */
static void test_draconians_grip_hammer(void)
{
    cok_character *a, *t;
    dr_setup(&a, &t, 6, 5, 6, 10);
    uint8_t row[16];
    memcpy(row, game.item_types.type[6], sizeof row);
    game.item_types.type[6][14] = 0; /* no ammunition: the weapon itself */
    dr_weapon(a, 6, 0, 0, 0x79);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    cok_tp_random(&want, 1000);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("loses his weapon") && game.vm.seed == want);
    CHECK(a->item_count == 1 && a->slots[0] == 1 && game.lost_weapon_count == 0);
    memcpy(game.item_types.type[6], row, sizeof row);
    dr_end();
}

/* Signed arithmetic (78e4:3f58): a damage word of -6 (remainder 0) loses, -7 (remainder -1) does not; dexterity 2 (dex - 3
 * is -1, a signed compare: any d20 passes) loses on a d20 of 1. Mutants: `% 3` unsigned (65530 leaves 1); the dexterity
 * compared unsigned. */
static void test_draconians_grip_negative(void)
{
    cok_character *a, *t;
    dr_setup(&a, &t, 6, 5, -6, 2);
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    cok_tp_random(&want, 1000);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("loses his weapon") && game.vm.seed == want);
    CHECK(game.lost_weapon_count == 1 && a->item_count == 0);
    dr_end();
    dr_setup(&a, &t, 6, 5, -7, 10);
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.seed = 5;
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == 5 && !LOGGED("loses") && a->item_count == 1);
    dr_end();
}

/* 78e4:4830 (0xc7): the holder's combat target t saves (type 4, bonus -4: the save roll is d20 + the save bonus - 4, against
 * the saving throw of type 4 at 10). A d20 of 14 saves (10 <= 10); 13 fails (9), so 3d6 are drawn and never read, then the
 * holder's paralysis on t: the save of type 0 (a d20 of 1 fails) and 0x34, "paralyzed by poison", on t, not on the holder.
 * A holder with a NULL target stops (78e4:4849). Mutants: bonus 0 or +4 (13 saves), no 3d6, the venom on the holder. */
static void test_draconians_venom(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(a, 0xc7, 0, 0, false) != NULL);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 0, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 0);
    /* Made (14 - 4 = 10): nothing, one d20 drawn, nothing said. */
    game.vm.seed = seed_from(1, (const unsigned[]){20, 14, 14});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && held(t) == NULL && !LOGGED("paralyzed"));
    /* Event 3 runs it too; a failed save (13 - 4 = 9): 3d6, then t's save (1), 0x34 on t. */
    game.vm.seed = seed_from(5, (const unsigned[]){20, 13, 13, 6, 1, 6, 6, 1, 6, 6, 1, 6, 20, 1, 1});
    want = game.vm.seed;
    cok_dice(&want, 1, 20);
    cok_dice(&want, 3, 6);
    cok_dice(&want, 1, 20);
    for (unsigned k = 0; k < 4; ++k) cok_tp_random(&want, 1000); /* the flash of "paralyzed by poison" (four frames) */
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want);
    CHECK(held(t) != NULL && held(a) == NULL && LOGGED("paralyzed by poison"));
    CHECK(held(t)->duration == 10 && held(t)->value == 0x0c);
    clear_effect(t, 0x34);
    /* The NULL target: the save reads it (undefined). */
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:4849") != NULL);
    a->combat->target = t->record;
    battle_clear();
}

/* The grip with no selected member: the distance is worked out, then 07d4 stops (dqk 78e4:3f58, the selected member). */
static void test_draconians_stops(void)
{
    cok_character *a, *t;
    dr_setup(&a, &t, 6, 5, 6, 10);
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.character = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "3f58") != NULL && strstr(game.effects.error, "ad67") != NULL);
    dr_end();
}

/* part 36a: the dragons' cone breath (dqk 7e76:12a1, on event 0x0e: 0x53 0x54 0x55 0x60 0xb4 and 0xca) and its two
 * protections (0x49's cancel of breath damage, 0xa5's cancel of all). The holder d (side 1, maximum hit points 6, the
 * selected member, so the computer's Hold Person aims at the party) stands at 6, 5; party members b at 4, 5 and c at 3,
 * 5 (side 0, creature flags 2, a saving throw of type 3 at 10). The aim draws, so the tests search for the seeds at
 * which it finds the cone's targets, and pin the RandSeed after the breath. */

/* The set-up: the battle cleared, d, b and c placed as above with their icons, d's node of id at value (flag 0), and
 * d's turn marked (initiative 5: a breath ends it). Mode 5. */
static cok_character *breath_set(cok_character **b, cok_character **c, uint8_t id, uint8_t value, cok_effect **node)
{
    const cok_character_layout *L = R->character;
    battle_clear();
    cok_character *d = record('D', 1, 0);
    *b = record('B', 0, 0);
    *c = record('C', 0, 0);
    place(d, 6, 5);
    place(*b, 4, 5);
    place(*c, 3, 5);
    cok_character *all[3] = {d, *b, *c};
    for (unsigned i = 0; i < 3; ++i) {
        cok_field_set8(L, all[i]->record, COK_FIELD_ACTIVE, 1);
        cok_field_set8(L, all[i]->record, COK_FIELD_ICON, ICON_SLOT);
    }
    cok_field_set8(L, d->record, COK_FIELD_MAX_HIT_POINTS, 6);
    for (unsigned i = 1; i < 3; ++i) {
        cok_field_set8_at(L, all[i]->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
        cok_field_set8_at(L, all[i]->record, COK_FIELD_SAVING_THROW, 3, 10);
        cok_field_set8(L, all[i]->record, COK_FIELD_HIT_POINTS, 10);
    }
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, ICON_SLOT));
    game.vm.mode = 5;
    game.vm.character = d->record;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    game.effects.rolls.round = 0;
    game.effects.rolls.images = 0;
    game.effects.rolls.damage_type = 0;
    game.effects.rolls.amount16 = 0;
    game.effects.rolls.pending = 0;
    d->combat->initiative = 5;
    *node = cok_character_add_effect(d, id, 0, value, false);
    CHECK(*node != NULL);
    return d;
}

static uint8_t hp_of(const cok_character *x)
{
    return cok_field_u8(R->character, x->record, COK_FIELD_HIT_POINTS);
}

/* The first seed (from 1) at which d's breath of id (value 0xff, round 0) says word, finds both b and c, and whose saves
 * leave b on want_b and c on want_c hit points (b made: half of d's 6, c failed: all 6, for 10 each). */
static uint32_t breath_seed(uint8_t id, const char *word, unsigned want_b, unsigned want_c)
{
    for (uint32_t s = 1; s <= 2000; ++s) {
        cok_character *b, *c;
        cok_effect *n;
        cok_character *d = breath_set(&b, &c, id, 0xff, &n);
        game.vm.seed = s;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED(word) && game.spell_target_count == 2 && hp_of(b) == want_b && hp_of(c) == want_c) return s;
    }
    CHECK(!"no seed in 1..2000 finds the cone's targets with that outcome");
    return 0;
}

/* Part 39g (queen_effect.c's acid_pools and acid_disarm, queen_cloud.c's queen_acid_pool): the KAPAK's acid pools 0x9c
 * (78e4:2d38, ev 0x0d) and the lost weapon 0x99 (78e4:2949, the disarm, ev 0x0d). */

struct acid_cell {
    int x, y;
    uint8_t age;
};

/* The pools the routine lays for a holder at x, y from seed, from the map as it is now: the cells dx outer and dy inner, each
 * drawing 1d2 first, a pool where the draw is 1 or the cell is the centre, on the map and on cost-1 ground, with its 1d6 drawn
 * then. Returns their count, the seed after them in *after. */
static unsigned acid_sim(uint32_t seed, int x, int y, struct acid_cell *out, uint32_t *after)
{
    unsigned n = 0;
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy) {
            uint16_t r = cok_tp_random(&seed, 2);
            if (r != 1 && !(dx == 0 && dy == 0)) continue;
            int nx = x + dx, ny = y + dy;
            if (!qcloud_on_map(nx, ny) || cok_combat_terrain(R, game.combat.cells[ny][nx]).cost != 1) continue;
            out[n].x = nx;
            out[n].y = ny;
            out[n].age = cok_dice(&seed, 1, 6);
            ++n;
        }
    *after = seed;
    return n;
}

/* The acid node (kind 0x46) on cell x, y, or NULL; and the count of nodes in the list. */
static cok_combat_cloud *acid_node(int x, int y)
{
    for (cok_combat_cloud *p = game.combat.clouds; p != NULL; p = p->next)
        if (p->tile == 0x46 && p->x == x && p->y == y) return p;
    return NULL;
}

static unsigned acid_count(void)
{
    unsigned n = 0;
    for (const cok_combat_cloud *p = game.combat.clouds; p != NULL; p = p->next) ++n;
    return n;
}

/* A battle with the floor and a holder (a party record, a combatant) at x, y with its hit points and activity, and the effect id
 * on it (0x9c or 0x99). */
static cok_character *acid_holder(int8_t x, int8_t y, uint8_t hit_points, uint8_t active, uint8_t id)
{
    qcloud_reset();
    game.combat.active = true;
    game.vm.mode = 5;
    cok_character *h = record('K', 0, 0);
    place(h, x, y);
    cok_field_set8(R->character, h->record, COK_FIELD_HIT_POINTS, hit_points);
    cok_field_set8(R->character, h->record, COK_FIELD_ACTIVE, active);
    CHECK(cok_character_add_effect(h, id, 0, 0, false) != NULL);
    b_reset();
    return h;
}

/* 78e4:2d38 (0x9c): a holder at 0 hit points or inactive lays a pool on each cell the draws and the terrain allow, the centre
 * always; an active holder with hit points lays none and draws nothing. Each node: the holder as caster, its cell, kind 0x46,
 * level 0, 1d6 rounds, covered and saved as the floor (the terrain under it); the map cells 0x46; "dissolves into acid!" (no
 * wait); the holder's own 0x9c kept. Edges: a holder in the corner (x and y off the map are skipped) and at the far corner; a
 * wall (cost 0xff) skipped. Mutants (each caught by a seed or a holder here): the centre's draw not exempt (the centre's draw
 * is 1 on no seed below), the cost test `<=` 1 (floor is 1: a wall is not), the hit point test alone (a holder at 0 hit
 * points that is active lays), the map write only when covered (the floor is covered: not seen here; test_acid_pool_body
 * covers the wall), and the centre's pool missing. */
static void test_acid_pools(void)
{
    /* An active holder with hit points: nothing, no draw, no words. */
    cok_character *h = acid_holder(10, 10, 5, 1, 0x9c);
    game.vm.seed = 12345;
    uint32_t keep = game.vm.seed;
    CHECK(cok_effects_dispatch(&game.effects, h, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(acid_count() == 0 && game.vm.seed == keep && !LOGGED("dissolves"));
    CHECK(cok_character_find_effect(h, 0x9c) != NULL);

    /* A holder at 0 hit points, and one inactive at 5 hit points: both lay the pools the seed gives. */
    static const struct {
        int8_t x, y;
        uint8_t hit_points, active;
    } holders[] = {{10, 10, 0, 1}, {10, 10, 5, 0}, {0, 0, 0, 1}, {49, 24, 0, 1}};
    for (size_t i = 0; i < sizeof holders / sizeof holders[0]; ++i) {
        for (uint32_t s = 1; s <= 8; ++s) {
            h = acid_holder(holders[i].x, holders[i].y, holders[i].hit_points, holders[i].active, 0x9c);
            /* a wall beside the holder, on the cell (9, 9) or (x + 1, y) where the map allows: the cost test skips it */
            int wx = holders[i].x == 0 ? 1 : holders[i].x - 1, wy = holders[i].y == 0 ? 1 : holders[i].y - 1;
            game.combat.cells[wy][wx] = qcloud_wall();
            /* a cost-2 cell (rough ground, not open: the test is cost == 1, not < 0xff) beside it, on the other side */
            int cx = holders[i].x + 1 < COK_COMBAT_WIDTH ? holders[i].x + 1 : holders[i].x - 1;
            game.combat.cells[holders[i].y][cx] = qcloud_cost(2);
            game.vm.seed = s;
            struct acid_cell want[9];
            uint32_t after = 0;
            unsigned n = acid_sim(s, holders[i].x, holders[i].y, want, &after);
            CHECK(cok_effects_dispatch(&game.effects, h, 0x0d) && game.vm.status == COK_ECL_OK);
            CHECK(acid_count() == n && game.vm.seed == after && LOGGED("dissolves into acid!"));
            CHECK(acid_node(holders[i].x, holders[i].y) != NULL); /* the centre: always */
            CHECK(cok_character_find_effect(h, 0x9c) != NULL);
            CHECK(game.combat.cells[wy][wx] != 0x46 && game.combat.cells[holders[i].y][cx] != 0x46);
            for (unsigned k = 0; k < n; ++k) {
                cok_combat_cloud *p = acid_node(want[k].x, want[k].y);
                CHECK(p != NULL && p->caster == h->record && p->level == 0 && p->age == want[k].age);
                CHECK(p->tile == 0x46 && p->covered[1] == 1 && p->saved[1] == COK_COMBAT_FLOOR);
                CHECK(game.combat.cells[want[k].y][want[k].x] == 0x46);
            }
        }
    }
    qcloud_reset();
}

/* A pool laid on a cell with a cloud over it keeps the terrain under the cloud (the floor), and is covered; a pool on a wall (no
 * cloud) is not covered, keeps the wall as its saved terrain, and still takes the map cell (0x46 whether covered or not). */
static void test_acid_pool_body(void)
{
    const uint8_t wall = qcloud_wall();
    cok_character *h = acid_holder(10, 10, 0, 1, 0x9c);
    qcloud_caster(11, 10, 0x22);
    CHECK(queen_cloud_lay(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.combat.cells[10][11] == 0x1d);
    game.vm.seed = 7;
    CHECK(queen_acid_pool(&game, h, 11, 10) && game.vm.status == COK_ECL_OK);
    cok_combat_cloud *p = acid_node(11, 10);
    CHECK(p != NULL && p->covered[1] == 1 && p->saved[1] == COK_COMBAT_FLOOR && game.combat.cells[10][11] == 0x46);
    CHECK(p->age >= 1 && p->age <= 6 && p->level == 0 && p->caster == h->record);

    game.combat.cells[9][12] = wall;
    CHECK(queen_acid_pool(&game, h, 12, 9) && game.vm.status == COK_ECL_OK);
    p = acid_node(12, 9);
    CHECK(p != NULL && p->covered[1] == 0 && p->saved[1] == wall && game.combat.cells[9][12] == 0x46);
    qcloud_reset();
}

/* Set up for the disarm: the killer a (the selected member, dexterity dex) at 5, 5, the holder t (its 0x99) at tx, 5, the
 * battle, the seed left to the caller. */
static void acid_disarm_setup(cok_character **a, cok_character **t, uint8_t dex, int8_t tx)
{
    duel_at(a, t, tx, 5);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(*t, 0x99, 0, 0, false) != NULL);
    game.vm.character = (*a)->record;
    set_rolls(0, 0, 0);
    game.effects.rolls.spell = 0;
    cok_field_set8_at(R->character, (*a)->record, COK_FIELD_SCORE, COK_SCORE_DEXTERITY, dex);
    b_reset();
}

/* 78e4:2949 (0x99): one d20 always; the killer's dexterity less 3 above it or equal loses; a spell, no weapon, a cursed weapon,
 * a pending list running and a distance other than 1 keep it (after the d20 only: the distance keeps with no words); "loses his
 * weapon" (waited: one draw more) and the weapon unreadied, copied to the lost weapons with its owner, removed, slot 0 cleared;
 * a spiritual hammer (type 6, named 0x79) is said and kept. Mutants: the dexterity without the 3 (a d20 of 7 at dex 10 loses),
 * the distance `<= 1` (distance 2 keeps), the pending flags not read (a running list keeps), the dexterity without the 3 (see
 * above). */
static void test_acid_disarm(void)
{
    cok_character *a, *t;
    /* the d20 of 7 at dexterity 10 (10 - 3): loses */
    acid_disarm_setup(&a, &t, 10, 6);
    dr_weapon(a, 0x12, 0, 0, 0);
    uint8_t before[COK_ITEM_SIZE];
    memcpy(before, a->items[0], sizeof before);
    before[0x32] = 0;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 7});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    cok_tp_random(&want, 1000);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("loses his weapon") && game.vm.seed == want);
    CHECK(a->item_count == 0 && a->slots[0] == 0);
    CHECK(game.lost_weapon_count == 1 && game.lost_weapons[0].owner == a->record);
    CHECK(memcmp(game.lost_weapons[0].item, before, sizeof before) == 0);
    dr_end();

    /* a d20 of 6 at dexterity 10: keeps, one draw, nothing said */
    acid_disarm_setup(&a, &t, 10, 6);
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 6});
    want = after_draws(game.vm.seed, 1, 20);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("loses") && game.vm.seed == want && a->item_count == 1 && game.lost_weapon_count == 0);
    dr_end();

    /* a spell being cast: one draw, nothing */
    acid_disarm_setup(&a, &t, 10, 6);
    dr_weapon(a, 0x12, 0, 0, 0);
    game.effects.rolls.spell = 0x20;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    want = after_draws(game.vm.seed, 1, 20);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("loses") && game.vm.seed == want && a->item_count == 1);
    dr_end();

    /* no weapon: one draw, nothing */
    acid_disarm_setup(&a, &t, 10, 6);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    want = after_draws(game.vm.seed, 1, 20);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("loses") && game.vm.seed == want);
    dr_end();

    /* a cursed weapon (+0x34): one draw, nothing */
    acid_disarm_setup(&a, &t, 10, 6);
    dr_weapon(a, 0x12, 0, 1, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    want = after_draws(game.vm.seed, 1, 20);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("loses") && game.vm.seed == want && a->item_count == 1);
    dr_end();

    /* a pending list running (each of the three flags, DS:b257, c6f2, c6f3): one draw, nothing */
    for (unsigned j = 0; j < 3; ++j) {
        acid_disarm_setup(&a, &t, 10, 6);
        dr_weapon(a, 0x12, 0, 0, 0);
        game.combat.throes_running[j] = true;
        game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
        want = after_draws(game.vm.seed, 1, 20);
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, t, 0x0d) && game.vm.status == COK_ECL_OK);
        CHECK(!LOGGED("loses") && game.vm.seed == want && a->item_count == 1);
        game.combat.throes_running[j] = false;
        dr_end();
    }

    /* distance 0 (the holder on the killer's cell, not reachable in play): the d20 drawn, no words, nothing lost */
    acid_disarm_setup(&a, &t, 10, 5);
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    want = after_draws(game.vm.seed, 1, 20);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("loses") && game.vm.seed == want && a->item_count == 1);
    dr_end();

    /* distance 2: the d20 drawn, no words, nothing lost */
    acid_disarm_setup(&a, &t, 10, 7);
    dr_weapon(a, 0x12, 0, 0, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    want = after_draws(game.vm.seed, 1, 20);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("loses") && game.vm.seed == want && a->item_count == 1);
    dr_end();

    /* a spiritual hammer (type 6, named 0x79): said, the d20 and the wait drawn, kept */
    acid_disarm_setup(&a, &t, 10, 6);
    dr_weapon(a, 6, 0, 0, 0x79);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 7, 20});
    want = after_draws(game.vm.seed, 1, 20);
    cok_tp_random(&want, 1000);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("loses his weapon") && game.vm.seed == want);
    CHECK(a->item_count == 1 && a->slots[0] == 1 && game.lost_weapon_count == 0);
    dr_end();
}

/* Round 0, the RED DRAGON (0x54) at value 0xff: round 0 sets the count to 3 and the breath takes one (2 left). b's save
 * made takes half of d's 6 (3 hit points), c's failed takes all 6, both saves of type 3. The turn ends (initiative 0),
 * the images flag is clear, and the seed is the aim's draws then the two saves'. */
#define BREATH_FIRE_SEED_AFTER 0xaf5f75e8u /* seed 1 of breath_seed: the aim, then the two saves */
static void test_breath_cone_fire(void)
{
    uint32_t s = breath_seed(0x54, "breathes Fire", 7, 4);
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0x54, 0xff, &n);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("breathes Fire") && game.spell_target_count == 2);
    CHECK(game.effects.rolls.damage_type == 0x21 && game.effects.rolls.save_type == 3);
    CHECK(hp_of(b) == 7 && hp_of(c) == 4);
    CHECK(n->value == 2 && d->combat->initiative == 0 && game.effects.rolls.images == 0);
    CHECK(game.vm.seed == BREATH_FIRE_SEED_AFTER);
}

/* The value: round 1 with 2 breathes and leaves 1; value 0 breathes nothing (no draw, no words, the turn kept); round 3
 * with 0xff counts 3 and leaves 2 (the same as round 0, not 0xff - 1). */
static void test_breath_cone_value(void)
{
    cok_character *b, *c;
    cok_effect *n;
    uint32_t s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        cok_character *d = breath_set(&b, &c, 0x54, 2, &n);
        game.effects.rolls.round = 1;
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("breathes Fire")) s = t;
    }
    CHECK(s != 0);
    cok_character *d = breath_set(&b, &c, 0x54, 2, &n);
    game.effects.rolls.round = 1;
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("breathes Fire") && n->value == 1 && d->combat->initiative == 0);
    /* Value 0 in round 1: nothing said, no draw, the turn kept. */
    d = breath_set(&b, &c, 0x54, 0, &n);
    game.effects.rolls.round = 1;
    game.vm.seed = 77;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("breathes") && game.vm.seed == 77 && n->value == 0 && d->combat->initiative == 5);
    CHECK(game.effects.rolls.images == 0);
    /* Round 0 sets any value to 3: value 1 breathes and leaves 2 (not 0). */
    s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        d = breath_set(&b, &c, 0x54, 1, &n);
        game.effects.rolls.round = 0;
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("breathes Fire")) s = t;
    }
    CHECK(s != 0 && n->value == 2);
    /* 0xff in round 3 is set to 3, and the breath leaves 2. */
    s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        d = breath_set(&b, &c, 0x54, 0xff, &n);
        game.effects.rolls.round = 3;
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("breathes Fire")) s = t;
    }
    CHECK(s != 0 && n->value == 2);
}

/* The side test: a combatant of d's own side in the cone (c, side 1, on the line) cancels the breath: no words, no
 * damage, the turn kept, the value kept at 3 (round 0). */
static void test_breath_cone_side(void)
{
    cok_character *b, *c;
    cok_effect *n;
    uint32_t s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        cok_character *d = breath_set(&b, &c, 0x54, 0xff, &n);
        set_side(c, 1);
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (game.spell_target_count == 2) s = t;
    }
    CHECK(s != 0);
    cok_character *d = breath_set(&b, &c, 0x54, 0xff, &n);
    set_side(c, 1);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("breathes") && hp_of(b) == 10 && hp_of(c) == 10);
    CHECK(n->value == 3 && d->combat->initiative == 5 && game.effects.rolls.images == 0);
}

/* The kinds: cold (0x55, type 0x22), acid (0x60, 0x20), death (0xb4, 0x60), each with b made and c failed (the damage
 * the whole of 6, half for the made). 0x53: 24d10 + 12 (rolls.dice 0x18, the count), made and failed on 255-point
 * targets: the failed one takes the whole, the made half of it. */
static void test_breath_cone_kinds(void)
{
    static const struct { uint8_t id; const char *word; uint8_t type; } kinds[] = {
        {0x55, "breathes cold", 0x22}, {0x60, "breathes acid", 0x20}, {0xb4, "breathes death", 0x60}};
    for (unsigned k = 0; k < sizeof kinds / sizeof *kinds; ++k) {
        uint32_t s = breath_seed(kinds[k].id, kinds[k].word, 7, 4);
        cok_character *b, *c;
        cok_effect *n;
        cok_character *d = breath_set(&b, &c, kinds[k].id, 0xff, &n);
        game.vm.seed = s;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        CHECK(LOGGED(kinds[k].word) && game.effects.rolls.damage_type == kinds[k].type && n->value == 2);
        CHECK(hp_of(b) == 7 && hp_of(c) == 4);
    }
    /* 0x53: the Fire cone with 24d10 + 12. */
    uint32_t s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        cok_character *b, *c;
        cok_effect *n;
        cok_character *d = breath_set(&b, &c, 0x53, 0xff, &n);
        cok_field_set8(R->character, b->record, COK_FIELD_HIT_POINTS, 255);
        cok_field_set8(R->character, c->record, COK_FIELD_HIT_POINTS, 255);
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        unsigned lost_b = 255 - hp_of(b), lost_c = 255 - hp_of(c);
        if (LOGGED("breathes Fire") && game.spell_target_count == 2 && lost_c >= 36 && lost_b * 2 == lost_c)
            s = t;
    }
    CHECK(s != 0);
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0x53, 0xff, &n);
    cok_field_set8(R->character, b->record, COK_FIELD_HIT_POINTS, 255);
    cok_field_set8(R->character, c->record, COK_FIELD_HIT_POINTS, 255);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.dice == 0x18 && game.effects.rolls.damage_type == 0x21);
    CHECK(n->value == 2 && 255 - hp_of(c) >= 36 && 255 - hp_of(c) <= 252);
}

/* 0xca (BALDRIC, unloaded): its first draw (d2) picks the paralysis (1: a 4-wide, 5-long cone, the damage type left as it
 * was) or the cold (0: a 3 by 7 cone, type 0x22). Either way its loop paralyses the failed saves ("paralyzed", 0x34 for
 * 10 minutes, value 0x0c, flag 0) and does no damage. */
static void test_breath_cone_baldric(void)
{
    for (unsigned branch = 0; branch < 2; ++branch) {
        uint32_t s = 0;
        /* The generator's first draws are 0 for small seeds, so the seeds are spread out (k times a golden step). */
        for (uint32_t k = 0; k < 4000 && s == 0; ++k) {
            uint32_t t = 1 + k * 0x9e3779b9u;
            cok_character *b, *c;
            cok_effect *n;
            cok_character *d = breath_set(&b, &c, 0xca, 0xff, &n);
            uint32_t first = t;
            if (cok_tp_random(&first, 2) != (branch ? 1 : 0)) continue;
            game.effects.rolls.damage_type = 0x7;
            game.vm.seed = t;
            CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
            bool bh = cok_character_find_effect(b, 0x34) != NULL, ch = cok_character_find_effect(c, 0x34) != NULL;
            if (game.spell_target_count == 2 && bh != ch) s = t;
        }
        CHECK(s != 0);
        cok_character *b, *c;
        cok_effect *n;
        cok_character *d = breath_set(&b, &c, 0xca, 0xff, &n);
        game.effects.rolls.damage_type = 0x7;
        game.vm.seed = s;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        CHECK(LOGGED(branch ? "breathes paralysis" : "breathes cold") && n->value == 2);
        CHECK(hp_of(b) == 10 && hp_of(c) == 10);
        CHECK(game.effects.rolls.damage_type == (branch ? 0x7 : 0x22));
        cok_effect *held = cok_character_find_effect(b, 0x34) ? cok_character_find_effect(b, 0x34)
                                                             : cok_character_find_effect(c, 0x34);
        CHECK(held != NULL && held->duration == 10 && held->value == 0x0c && !held->on_remove);
        CHECK(LOGGED("paralyzed") && d->combat->initiative == 0);
    }
}

/* 0x49 (the fear's row, applied_only): breath damage (type & 0x20) is cancelled on event 6 with the damage word and its
 * byte and the pending effect; other types are kept; a removal of the node does nothing (applied_only). 0xa5 (CHROMATIC
 * DRAGN's, not applied_only): cancels all on events 5, 6 and 9, and on its own removal too. */
static void test_breath_cone_protect(void)
{
    cok_character *b, *c;
    cok_effect *n;
    breath_set(&b, &c, 0x54, 0xff, &n);
    cok_effect *fear = cok_character_add_effect(b, 0x49, 0, 0xff, true);
    CHECK(fear != NULL);
    game.effects.rolls.damage_type = 0x21;
    game.effects.rolls.amount16 = 10;
    game.effects.rolls.amount = 10;
    game.effects.rolls.pending = 0x23;
    CHECK(cok_effects_dispatch(&game.effects, b, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && game.effects.rolls.pending == 0);
    game.effects.rolls.damage_type = 0x01; /* not breath: kept */
    game.effects.rolls.amount16 = 10;
    game.effects.rolls.amount = 10;
    CHECK(cok_effects_dispatch(&game.effects, b, 6) && game.effects.rolls.amount16 == 10);
    /* Removing the node (flag 1) runs nothing: applied_only. */
    game.effects.rolls.damage_type = 0x21;
    CHECK(cok_effects_remove(&game.effects, b, fear, 0x49) && game.effects.rolls.amount16 == 10);
    CHECK(cok_character_find_effect(b, 0x49) == NULL);
    /* 0xa5: events 5, 6 and 9 clear the damage and the pending effect. */
    cok_effect *all = cok_character_add_effect(c, 0xa5, 0, 0, false);
    CHECK(all != NULL);
    static const uint8_t events[] = {5, 6, 9};
    for (unsigned i = 0; i < 3; ++i) {
        game.effects.rolls.amount16 = 10;
        game.effects.rolls.amount = 10;
        game.effects.rolls.pending = 0x23;
        CHECK(cok_effects_dispatch(&game.effects, c, events[i]) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.pending == 0);
    }
    /* Its removal with flag 1 cancels too (not applied_only). */
    cok_effect *removal = cok_character_add_effect(c, 0xa5, 0, 0, true);
    CHECK(removal != NULL);
    game.effects.rolls.amount16 = 10;
    CHECK(cok_effects_remove(&game.effects, c, removal, 0xa5) && game.effects.rolls.amount16 == 0);
}

/* The stops: outside a battle the aim is the camp's picker (dqk 2d99:0fd1); with no one selected the aim's caster is
 * read through NULL (dqk 52db:1f78). A value of 0 (round 1) outside a battle breathes nothing, so it does not stop. */
static void test_breath_cone_stops(void)
{
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0x54, 0xff, &n);
    game.vm.mode = 0;
    game.vm.seed = 5;
    CHECK(!cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(game.error, "2d99:0fd1") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    d = breath_set(&b, &c, 0x54, 0xff, &n);
    game.vm.character = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "52db:1f78") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    d = breath_set(&b, &c, 0x54, 0, &n);
    game.effects.rolls.round = 1; /* round 0 would set the count to 3 */
    game.vm.mode = 0;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK && n->value == 0);
    battle_clear();
}

/* Review of part 36a: each id's cone (7e76:12a1's width and length) pinned. d (side 1, maximum hit points 1) at 10, 12
 * and seventeen of the party (255 hit points, above 0x53's 24d10 + 12, so no one falls) east of it, on its row (2 and 5
 * to 10 away) and off it. At each seed tried the breath's targets must be queen_cone's for the id's width and length
 * from d's cell to the aim's (spell_x, spell_y), and the geometry must tell that cone from the ones a width or a length
 * off (else the next seed). 0xca draws first: a 1 is the paralysis (4 by 5; width 4 is width 3 in queen_cone, so not
 * told apart), a 0 the cold (3 by 7). */
static cok_character *breath_cone_spread(uint8_t id, cok_effect **node)
{
    static const int8_t cells[][2] = {{12, 12}, {15, 12}, {16, 12}, {17, 12}, {18, 12}, {19, 12}, {20, 12},
                                      {14, 10}, {14, 14}, {16, 10}, {16, 14}, {18, 10}, {18, 14},
                                      {17, 11}, {17, 13}, {15, 11}, {15, 13}};
    const cok_character_layout *L = R->character;
    battle_clear();
    cok_character *d = record('D', 1, 0);
    place(d, 10, 12);
    cok_field_set8(L, d->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, d->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(L, d->record, COK_FIELD_MAX_HIT_POINTS, 1);
    for (size_t i = 0; i < sizeof cells / sizeof *cells; ++i) {
        cok_character *m = record((char)('a' + i), 0, 0);
        place(m, cells[i][0], cells[i][1]);
        cok_field_set8(L, m->record, COK_FIELD_ACTIVE, 1);
        cok_field_set8(L, m->record, COK_FIELD_ICON, ICON_SLOT);
        cok_field_set8_at(L, m->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
        cok_field_set8_at(L, m->record, COK_FIELD_SAVING_THROW, 3, 10);
        cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, 255);
    }
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, ICON_SLOT));
    game.vm.mode = 5;
    game.vm.character = d->record;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    game.effects.rolls.round = 0;
    game.effects.rolls.images = 0;
    d->combat->initiative = 5;
    *node = cok_character_add_effect(d, id, 0, 0xff, false);
    CHECK(*node != NULL);
    return d;
}

/* queen_cone's targets from d's cell to the aim's cell for width w and length l, into list (count returned). */
static unsigned breath_cone_list(cok_character *d, unsigned w, unsigned l, cok_character **list)
{
    int8_t x = cok_combat_x(&game.combat, d->record), y = cok_combat_y(&game.combat, d->record);
    CHECK(queen_cone(&game, x, y, game.spell_x, game.spell_y, (uint8_t)w, (uint8_t)l));
    memcpy(list, game.spell_targets, sizeof game.spell_targets);
    return game.spell_target_count;
}

static void test_breath_cone_shapes(void)
{
    static const struct { uint8_t id; unsigned w, l; int branch; } kinds[] = {
        {0x54, 3, 9, -1}, {0x53, 3, 9, -1}, {0x55, 3, 7, -1}, {0x60, 1, 6, -1}, {0xb4, 1, 8, -1},
        {0xca, 4, 5, 1}, {0xca, 3, 7, 0}};
    for (size_t k = 0; k < sizeof kinds / sizeof *kinds; ++k) {
        const unsigned w = kinds[k].w, l = kinds[k].l, ws = w > 3 ? 3 : w;
        const unsigned alt[][2] = {{ws == 1 ? 2 : ws - 1, l}, {ws, l - 1}, {ws, l + 1}};
        bool found = false;
        for (uint32_t i = 0; i < 4000 && !found; ++i) {
            uint32_t t = 1 + i * 0x9e3779b9u, first = t;
            if (kinds[k].branch >= 0 && cok_tp_random(&first, 2) != (uint32_t)kinds[k].branch) continue;
            cok_effect *n;
            cok_character *d = breath_cone_spread(kinds[k].id, &n);
            game.vm.seed = t;
            CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
            if (!LOGGED("breathes") || n->value != 2) continue;
            cok_character *got[COK_PARTY_RECORDS + 1], *want[COK_PARTY_RECORDS + 1], *other[COK_PARTY_RECORDS + 1];
            unsigned ng = game.spell_target_count;
            memcpy(got, game.spell_targets, sizeof got);
            unsigned nw = breath_cone_list(d, ws, l, want);
            if (ng != nw || memcmp(got + 1, want + 1, ng * sizeof *got) != 0) continue;
            bool told = true;
            for (size_t a = 0; a < 3 && told; ++a) {
                unsigned no = breath_cone_list(d, alt[a][0], alt[a][1], other);
                told = no != nw || memcmp(other + 1, want + 1, nw * sizeof *want) != 0;
            }
            found = told;
        }
        CHECK(found);
    }
    battle_clear();
}

/* Review of part 36a: 0x53's damage is 24d10 + 12 drawn first (before the aim), exactly: the failed save takes it all,
 * the made one half. */
static void test_breath_cone_dice(void)
{
    for (uint32_t i = 0, hits = 0; i < 4000 && hits < 3; ++i) {
        uint32_t t = 1 + i * 0x9e3779b9u, first = t;
        unsigned want = (unsigned)cok_dice(&first, 0x18, 10) + 12;
        cok_character *b, *c;
        cok_effect *n;
        cok_character *d = breath_set(&b, &c, 0x53, 0xff, &n);
        cok_field_set8(R->character, b->record, COK_FIELD_HIT_POINTS, 255);
        cok_field_set8(R->character, c->record, COK_FIELD_HIT_POINTS, 255);
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (!LOGGED("breathes Fire") || game.spell_target_count != 2) continue;
        unsigned lost_b = 255u - hp_of(b), lost_c = 255u - hp_of(c);
        CHECK((lost_b == want || lost_b == want / 2) && (lost_c == want || lost_c == want / 2));
        ++hits;
    }
    battle_clear();
}

/* part 36b: the dragons' breath (7e76:0ebf, the steam and poison cone; 7e76:10ab, the lightning bolt). The dragon v
 * (hostile, side 1, maximum hit points 12) at 6, 5 is the selected member; a (side 0) at 5, 5 is the aim's target and
 * b (side 0) at 4, 6 is in the cone of its end. Both have 40 hit points. The node of id with value is added to v. */
static cok_effect *breath_fight(cok_character **v, cok_character **a, cok_character **b, uint8_t id, uint8_t value)
{
    const cok_character_layout *L = R->character;
    duel(a, v);
    *b = record('B', 0, 0);
    place(*b, 4, 6);
    cok_field_set8(L, (*b)->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, (*b)->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(L, (*b)->record, COK_FIELD_HIT_POINTS, 40);
    cok_field_set8(L, (*a)->record, COK_FIELD_HIT_POINTS, 40);
    cok_field_set8(L, (*v)->record, COK_FIELD_MAX_HIT_POINTS, 12);
    game.vm.mode = 5;
    game.vm.character = (*v)->record;
    game.effects.rolls.round = 0;
    game.effects.rolls.images = 0;
    (*v)->combat->initiative = 5;
    (*v)->combat->spell = 0x55;
    (*v)->combat->movement = 3;
    log_text[0] = '\0';
    game.error[0] = '\0';
    game.vm.status = COK_ECL_OK;
    cok_effect *n = cok_character_add_effect(*v, id, 0, value, false);
    CHECK(n != NULL);
    return n;
}

/* a saves by type 3 only (0 there, 0xff for the others: made unless its roll is 1); b holds 0x76, which rolls 1. */
static void breath_saves(cok_character *a, cok_character *b)
{
    for (unsigned k = 0; k < 5; ++k) cok_field_set8_at(R->character, a->record, COK_FIELD_SAVING_THROW, k, 0xff);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SAVING_THROW, 3, 0);
    CHECK(cok_character_add_effect(b, 0x76, 0, 0, false) != NULL);
}

/* The turn ended (51c2:0c11): the initiative, the spell and the movement are 0. */
static bool breath_turn_ended(const cok_character *v)
{
    return v->combat->initiative == 0 && v->combat->spell == 0 && v->combat->movement == 0;
}

/* 7e76:0ebf, poison (0x5a) at round 0: the value 3 -> 2, "breathes poison", the damage type 0x20, the aim's two targets
 * (the cone of 0xff from the dragon's cell to a) each saving by type 3: b (0x76) takes 12, a takes 12 or half (6) as its
 * save goes, over the seeds both are seen; the turn ends, the flag is cleared. */
static void test_breath_wide_poison(void)
{
    cok_character *v, *a, *b;
    unsigned halves = 0;
    for (uint32_t seed = 1; seed <= 200; ++seed) {
        cok_effect *n = breath_fight(&v, &a, &b, 0x5a, 0xff);
        breath_saves(a, b);
        game.vm.seed = seed;
        CHECK(cok_effects_run(&game.effects, v, 0x5a, n) && game.vm.status == COK_ECL_OK);
        CHECK(n->value == 2 && LOGGED("breathes poison") && !LOGGED("breathes steam"));
        CHECK(game.effects.rolls.damage_type == 0x20);
        CHECK(game.spell_target_count == 2 && game.spell_targets[1] != NULL && game.spell_targets[2] != NULL);
        CHECK((game.spell_targets[1] == a && game.spell_targets[2] == b) ||
              (game.spell_targets[1] == b && game.spell_targets[2] == a));
        CHECK(cok_field_u8(R->character, b->record, COK_FIELD_HIT_POINTS) == 28);
        uint8_t ha = cok_field_u8(R->character, a->record, COK_FIELD_HIT_POINTS);
        CHECK(ha == 28 || ha == 34);
        halves += ha == 34;
        CHECK(breath_turn_ended(v) && game.effects.rolls.images == 0);
    }
    /* a is made unless its roll is 1 (about 190 of 200); a type other than 3 is made only on a 20 (about 10) */
    CHECK(halves >= 150 && halves < 200);
    battle_clear();
}

/* 7e76:0ebf, the steam (0xcc: "breathes steam", DS:871b) and the value rule: round 2 with 0xff is not capped (0xfe after
 * the breath); value 0 does nothing at all (no draw, no words, no turn end, the value kept). */
static void test_breath_wide_value(void)
{
    cok_character *v, *a, *b;
    cok_effect *n = breath_fight(&v, &a, &b, 0xcc, 0xff);
    breath_saves(a, b);
    game.effects.rolls.round = 2;
    game.vm.seed = 1;
    CHECK(cok_effects_run(&game.effects, v, 0xcc, n) && game.vm.status == COK_ECL_OK);
    CHECK(n->value == 0xfe && LOGGED("breathes steam") && !LOGGED("breathes poison"));
    CHECK(breath_turn_ended(v));

    /* round 1 is no round 0: the 0xff breathes and leaves 0xfe as well */
    n = breath_fight(&v, &a, &b, 0x5a, 0xff);
    breath_saves(a, b);
    game.effects.rolls.round = 1;
    CHECK(cok_effects_run(&game.effects, v, 0x5a, n) && game.vm.status == COK_ECL_OK);
    CHECK(n->value == 0xfe && LOGGED("breathes poison"));

    n = breath_fight(&v, &a, &b, 0xcc, 0);
    breath_saves(a, b);
    game.effects.rolls.round = 2;
    uint32_t seed = 7;
    game.vm.seed = seed;
    CHECK(cok_effects_run(&game.effects, v, 0xcc, n) && game.vm.status == COK_ECL_OK);
    CHECK(n->value == 0 && game.vm.seed == seed && !LOGGED("breathes") && !LOGGED("sound"));
    CHECK(v->combat->initiative == 5 && v->combat->spell == 0x55 && v->combat->movement == 3);
    CHECK(cok_field_u8(R->character, b->record, COK_FIELD_HIT_POINTS) == 40);
    CHECK(game.effects.rolls.images == 0);
    battle_clear();
}

/* The dragon alone on the field (no one to aim at), selected, with the breath's node added (the value and round 0). */
static cok_effect *breath_alone(cok_character **v, uint8_t id, uint8_t value)
{
    battle_clear();
    game.vm.mode = 5;
    *v = record('M', 1, 0);
    place(*v, 6, 5);
    cok_field_set8(R->character, (*v)->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, (*v)->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(R->character, (*v)->record, COK_FIELD_MAX_HIT_POINTS, 12);
    game.vm.character = (*v)->record;
    game.effects.rolls.round = 0;
    game.effects.rolls.images = 0;
    (*v)->combat->initiative = 5;
    (*v)->combat->spell = 0x55;
    (*v)->combat->movement = 3;
    log_text[0] = '\0';
    game.error[0] = '\0';
    game.vm.status = COK_ECL_OK;
    cok_effect *n = cok_character_add_effect(*v, id, 0, value, false);
    CHECK(n != NULL);
    return n;
}

/* A combatant placed at x, y, active, with its hit points hp (the breath tests' actors). */
static cok_character *breath_actor(char name, uint8_t hostile, int8_t x, int8_t y, uint8_t hp)
{
    cok_character *c = record(name, hostile, 0);
    place(c, x, y);
    cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, c->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(R->character, c->record, COK_FIELD_HIT_POINTS, hp);
    return c;
}

/* 7e76:0ebf's cone of 0xff and length 3 (849a:19ff): the walk of the centre line from the dragon's cell (12, 5) through
 * the aim's cell (a at 11, 5) ends at 9, 5, so c at 5, 5 is out of the cone. A length of 4 would reach it (the walk ends
 * at 8, 5, within 3 of it): c is not hit, and the count is 1. */
static void test_breath_wide_reach(void)
{
    battle_clear();
    game.vm.mode = 5;
    cok_character *v = breath_actor('M', 1, 12, 5, 12);
    cok_character *a = breath_actor('A', 0, 11, 5, 40);
    cok_character *c = breath_actor('C', 0, 5, 5, 40);
    cok_field_set8(R->character, v->record, COK_FIELD_MAX_HIT_POINTS, 12);
    game.vm.character = v->record;
    game.effects.rolls.round = 0;
    v->combat->initiative = 5;
    cok_effect *n = cok_character_add_effect(v, 0x5a, 0, 0xff, false);
    CHECK(n != NULL);
    game.vm.seed = 9;
    CHECK(cok_effects_run(&game.effects, v, 0x5a, n) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 1 && game.spell_targets[1] == a);
    CHECK(cok_field_u8(R->character, c->record, COK_FIELD_HIT_POINTS) == 40);
    battle_clear();
}

/* 7e76:10ab's bolt of 9 (7fd8:1772's len: 18 half-cells of walk) from the aim's cell (a at 23, 5, the only enemy) away
 * from the dragon (24, 5). c and d are on the dragon's side (never aimed at, but the bolt hits anyone): c at 14, 5 is 9
 * cells on (the walk's last step reaches it), d at 13, 5 is 10 on (out of reach). Both hold 0x76 (the save fails: the
 * full 12). A walk of 8 misses c; a walk of 10 hits d. */
static void test_breath_bolt_reach(void)
{
    for (uint32_t seed = 1; seed <= 20; ++seed) {
        battle_clear();
        game.vm.mode = 5;
        cok_character *v = breath_actor('M', 1, 24, 5, 12);
        cok_character *a = breath_actor('A', 0, 23, 5, 40);
        cok_character *c = breath_actor('C', 1, 14, 5, 40);
        cok_character *d = breath_actor('D', 1, 13, 5, 40);
        cok_field_set8(R->character, v->record, COK_FIELD_MAX_HIT_POINTS, 12);
        CHECK(cok_character_add_effect(c, 0x76, 0, 0, false) != NULL);
        CHECK(cok_character_add_effect(d, 0x76, 0, 0, false) != NULL);
        game.vm.character = v->record;
        game.effects.rolls.round = 0;
        v->combat->initiative = 5;
        cok_effect *n = cok_character_add_effect(v, 0x5b, 0, 0xff, false);
        CHECK(n != NULL);
        game.vm.seed = seed;
        log_text[0] = '\0';
        CHECK(cok_effects_run(&game.effects, v, 0x5b, n) && game.vm.status == COK_ECL_OK);
        CHECK(game.spell_x == 23 && game.spell_y == 5 && game.spell_targets[1] == a);
        uint8_t ha = cok_field_u8(R->character, a->record, COK_FIELD_HIT_POINTS);
        CHECK(ha == 28 || ha == 34);
        CHECK(cok_field_u8(R->character, c->record, COK_FIELD_HIT_POINTS) == 28);
        CHECK(cok_field_u8(R->character, d->record, COK_FIELD_HIT_POINTS) == 40);
    }
    battle_clear();
}

/* 7e76:0ebf, steam with no one in the cone: no words, no turn ends, the value kept (3, set by round 0). The dragon is
 * alone: the aim's cell has no one in it, so the cone's count is 0. */
static void test_breath_wide_steam(void)
{
    cok_character *v;
    cok_effect *n = breath_alone(&v, 0xcc, 0xff);
    game.vm.seed = 3;
    game.effects.rolls.damage_type = 0;
    CHECK(cok_effects_run(&game.effects, v, 0xcc, n) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.damage_type == 0); /* 0f47: 0x20 only once the cone holds someone */
    /* round 0 sets the value to 3, and no breath takes it down: 3 is kept */
    CHECK(!LOGGED("breathes") && v->combat->initiative == 5 && n->value == 3);
    CHECK(game.effects.rolls.images == 0 && game.spell_target_count == 0);
    battle_clear();
}

/* 7e76:10ab, the lightning (0x5b, "breathes lightning", DS:873a) at round 0: the value 3 -> 2, the damage type 0x24,
 * the sound 9, the bolt (queen_bolt, the dragon's 12 or the save's half, or a miss) along the line from a to the wall
 * (b is off it, untouched); the turn ends. */
static void test_breath_bolt_lightning(void)
{
    cok_character *v, *a, *b;
    unsigned hits = 0;
    for (uint32_t seed = 1; seed <= 60; ++seed) {
        cok_effect *n = breath_fight(&v, &a, &b, 0x5b, 0xff);
        breath_saves(a, b);
        game.vm.seed = seed;
        CHECK(cok_effects_run(&game.effects, v, 0x5b, n) && game.vm.status == COK_ECL_OK);
        CHECK(n->value == 2 && LOGGED("breathes lightning") && LOGGED("sound: 9;"));
        CHECK(game.effects.rolls.damage_type == 0x24);
        CHECK(breath_turn_ended(v) && game.effects.rolls.images == 0);
        /* the aim picks a or b (its cell is the bolt's start): whoever the line meets takes 12, half, or nothing */
        uint8_t ha = cok_field_u8(R->character, a->record, COK_FIELD_HIT_POINTS);
        uint8_t hb = cok_field_u8(R->character, b->record, COK_FIELD_HIT_POINTS);
        CHECK((ha == 40 || ha == 34 || ha == 28) && (hb == 40 || hb == 34 || hb == 28));
        hits += (unsigned)(ha != 40) + (unsigned)(hb != 40);
    }
    CHECK(hits > 0);
    battle_clear();
}

/* 7e76:10ab's value: round 1 with 0xff is 3 then 2; round 1 with 2 is 1; with 0 nothing at all (no draw, no words,
 * no turn end). A value above 3 is 3 in round 1 too. */
static void test_breath_bolt_value(void)
{
    cok_character *v, *a, *b;
    cok_effect *n = breath_fight(&v, &a, &b, 0x5b, 0xff);
    breath_saves(a, b);
    game.effects.rolls.round = 1;
    CHECK(cok_effects_run(&game.effects, v, 0x5b, n) && game.vm.status == COK_ECL_OK && n->value == 2);

    n = breath_fight(&v, &a, &b, 0x5b, 2);
    breath_saves(a, b);
    game.effects.rolls.round = 1;
    CHECK(cok_effects_run(&game.effects, v, 0x5b, n) && n->value == 1 && LOGGED("breathes lightning"));

    n = breath_fight(&v, &a, &b, 0x5b, 0);
    breath_saves(a, b);
    game.effects.rolls.round = 1;
    game.vm.seed = 11;
    CHECK(cok_effects_run(&game.effects, v, 0x5b, n) && n->value == 0 && game.vm.seed == 11);
    CHECK(!LOGGED("breathes") && !LOGGED("sound") && v->combat->initiative == 5);
    battle_clear();
}

/* 7e76:10ab with no one to aim at (the dragon alone): the computer's aim finds nothing (done clear), so no words, no
 * turn end, and the value is kept (3, set by round 0). The first target read through NULL (5837:16dd's stop, cited
 * 7e76:10ab) needs the aim to find a cell the area does not list, which this layout does not reach: not pinned. */
static void test_breath_bolt_empty(void)
{
    cok_character *v;
    cok_effect *n = breath_alone(&v, 0x5b, 0xff);
    game.effects.rolls.damage_type = 0;
    CHECK(cok_effects_run(&game.effects, v, 0x5b, n) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("breathes") && !LOGGED("sound") && n->value == 3);
    CHECK(game.effects.rolls.damage_type == 0x24); /* 10d7: set before the aim, kept when it finds no one */
    CHECK(v->combat->initiative == 5 && game.spell_target_count == 0);
    battle_clear();
}

/* The stops, for both kinds: outside a battle (the camp's targets, 2d99:0fd1); with no one selected (52db:1f78's
 * caster, read through NULL). */
static void test_breath_stops(void)
{
    cok_character *v, *a, *b;
    const uint8_t ids[] = {0x5a, 0x5b};
    const char *cites[] = {"7e76:0ebf", "7e76:10ab"};
    for (unsigned k = 0; k < 2; ++k) {
        cok_effect *n = breath_fight(&v, &a, &b, ids[k], 0xff);
        game.vm.mode = 0;
        CHECK(!cok_effects_run(&game.effects, v, ids[k], n) && game.vm.status == COK_ECL_UNPORTED);
        CHECK(strstr(game.error, "2d99:0fd1") != NULL);
        game.vm.status = COK_ECL_OK;
        game.error[0] = '\0';
        game.vm.mode = 5;
        game.vm.character = NULL;
        CHECK(!cok_effects_run(&game.effects, v, ids[k], n) && game.vm.status == COK_ECL_UNDEFINED);
        CHECK(strstr(game.error, "52db:1f78") != NULL && strstr(game.error, cites[k]) != NULL);
        game.vm.status = COK_ECL_OK;
        game.error[0] = '\0';
        battle_clear();
    }
}

/* The ray's set-up: breath_set's d (the FIRESHADOW, value on 0xc6) with b and c at 100 hit points, the round set. */
static cok_character *ray_set(cok_character **b, cok_character **c, uint8_t value, unsigned round)
{
    cok_effect *n;
    cok_character *d = breath_set(b, c, 0xc6, value, &n);
    game.effects.rolls.round = (uint8_t)round;
    cok_field_set8(R->character, (*b)->record, COK_FIELD_HIT_POINTS, 100);
    cok_field_set8(R->character, (*c)->record, COK_FIELD_HIT_POINTS, 100);
    return d;
}

/* part 37d: the FIRESHADOW's immolation (0xa1, 78e4:2f61; ev 0x0f) and its ray (0xc6, 78e4:45e2; ev 0x0e). The ray uses
 * 36a's fight-turn scaffolding (breath_set: d, the selected member, on side 1 at 6, 5; b and c on side 0 at 4, 5 and 3, 5).
 * The immolation's list is 35d's stench list: the holder f with its neighbours. */

/* The holder f (side 1, size 1) at 6, 5 with b (side 0) at 5, 5, c (side 0) at 6, 6, a (side 1, an ally) at 7, 5 and e (side 0,
 * inactive) at 5, 4, all with 40 hit points; mode 5; f's turn is the event's (no node yet). */
static cok_character *shadow_immolate_set(cok_character **b, cok_character **c, cok_character **a, cok_character **e)
{
    const cok_character_layout *L = R->character;
    battle_clear();
    cok_character *f = record('F', 1, 0);
    *b = record('B', 0, 0);
    *c = record('C', 0, 0);
    *a = record('A', 1, 0);
    *e = record('E', 0, 0);
    place(f, 6, 5);
    place(*b, 5, 5);
    place(*c, 6, 6);
    place(*a, 7, 5);
    place(*e, 5, 4);
    cok_character *all[5] = {f, *b, *c, *a, *e};
    for (unsigned i = 0; i < 5; ++i) {
        cok_field_set8(L, all[i]->record, COK_FIELD_ACTIVE, 1);
        cok_field_set8(L, all[i]->record, COK_FIELD_ICON, ICON_SLOT);
        cok_field_set8(L, all[i]->record, COK_FIELD_HIT_POINTS, 40);
    }
    cok_field_set8(L, (*e)->record, COK_FIELD_ACTIVE, 0);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, ICON_SLOT));
    game.vm.mode = 5;
    game.vm.character = f->record;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    game.effects.rolls.round = 0;
    game.effects.rolls.damage_type = 0;
    f->combat->initiative = 5;
    return f;
}

/* f with a (an ally) beside it, or alone (a NULL): the immolation's say, no enemy. */
static cok_character *shadow_pair(cok_character **a)
{
    const cok_character_layout *L = R->character;
    battle_clear();
    cok_character *f = record('F', 1, 0);
    place(f, 6, 5);
    cok_field_set8(L, f->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, f->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(L, f->record, COK_FIELD_HIT_POINTS, 40);
    if (a != NULL) {
        *a = record('A', 1, 0);
        place(*a, 7, 5);
        cok_field_set8(L, (*a)->record, COK_FIELD_ACTIVE, 1);
        cok_field_set8(L, (*a)->record, COK_FIELD_ICON, ICON_SLOT);
        cok_field_set8(L, (*a)->record, COK_FIELD_HIT_POINTS, 40);
    }
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, ICON_SLOT));
    game.vm.mode = 5;
    game.vm.character = f->record;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    game.effects.rolls.round = 0;
    game.effects.rolls.damage_type = 0;
    f->combat->initiative = 5;
    return f;
}

/* 78e4:2f61 (0xa1; ev 0x0f, no flag test). The say "immolates" comes always. Each listed (from the second) that can act
 * and is on the other side from f takes 1d6 (fire, kind 0 no save, so 40 is the most it loses); the ally a is skipped, the
 * inactive e is skipped. Each copied record that can act sets the damage type to 1 first (the ally, alone beside f, too).
 * Alone, the say only: no draw. Ten listed (9 beside f, and f) stops: more than 8 copied is undefined. Mutants: the say
 * only with someone near; the ally not skipped; the damage type set only for enemies; the inactive not skipped; the
 * frame's count; the stop missing. */
static void test_shadow_immolate(void)
{
    const cok_character_layout *L = R->character;
    cok_character *b, *c, *a, *e;
    cok_character *f = shadow_immolate_set(&b, &c, &a, &e);
    CHECK(cok_character_add_effect(f, 0xa1, 0, 0, false) != NULL);
    game.vm.seed = 5;
    CHECK(cok_effects_dispatch(&game.effects, f, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("immolates") && game.effects.rolls.dice == 1 && game.effects.rolls.damage_type == 1);
    CHECK(game.vm.seed != 5);
    CHECK(hp_of(b) >= 34 && hp_of(b) < 40 && hp_of(c) >= 34 && hp_of(c) < 40);
    CHECK(hp_of(a) == 40 && hp_of(e) == 40 && hp_of(f) == 40);
    /* Pinned (seed 5): b loses 1 and c 4, each from its own 1d6 (mutants: the dice drawn once for both, another die). */
    CHECK(game.vm.seed == 0xe619bbc8 && hp_of(b) == 39 && hp_of(c) == 36);
    battle_clear();
    /* Alone, or with an ally beside it: the draws are the say's alone (the same seed after cok_arena_say by itself),
     * the damage type is 1 with the ally there (set before the side test), and the ally is not hurt. */
    f = shadow_pair(NULL);
    CHECK(cok_character_add_effect(f, 0xa1, 0, 0, false) != NULL);
    game.vm.seed = 9;
    CHECK(cok_arena_say(&game, f, "immolates", 10, true));
    uint32_t said = game.vm.seed;
    log_text[0] = '\0';
    game.vm.seed = 9;
    CHECK(cok_effects_dispatch(&game.effects, f, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("immolates") && game.vm.seed == said && game.effects.rolls.damage_type == 0);
    f = shadow_pair(&a);
    CHECK(cok_character_add_effect(f, 0xa1, 0, 0, false) != NULL);
    game.vm.seed = 9;
    CHECK(cok_effects_dispatch(&game.effects, f, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.damage_type == 1 && hp_of(a) == 40 && LOGGED("immolates"));
    /* Only an inactive enemy beside it: it sets no damage type and draws nothing (the say's draws alone). */
    f = shadow_pair(NULL);
    cok_character *dead_one = record('E', 0, 0);
    place(dead_one, 7, 5);
    cok_field_set8(L, dead_one->record, COK_FIELD_HIT_POINTS, 40);
    CHECK(cok_character_add_effect(f, 0xa1, 0, 0, false) != NULL);
    game.vm.seed = 9;
    CHECK(cok_arena_say(&game, f, "immolates", 10, true));
    said = game.vm.seed;
    log_text[0] = '\0';
    game.vm.seed = 9;
    CHECK(cok_effects_dispatch(&game.effects, f, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == said && game.effects.rolls.damage_type == 0 && hp_of(dead_one) == 40);
    battle_clear();
    /* Nine enemies beside a 3 x 3 holder (its footprint from the table, at 6, 5): with the holder, ten listed, undefined.
     * The enemies take the first nine free cells beside the footprint (range 1) in scan order. */
    f = record('F', 1, 0);
    place_sized(f, 6, 5, 3);
    int8_t fx[COK_COMBAT_FOOTPRINT_CELLS], fy[COK_COMBAT_FOOTPRINT_CELLS];
    unsigned nf = 0;
    for (unsigned k = 0; k < COK_COMBAT_FOOTPRINT_CELLS; ++k) {
        int8_t dx, dy;
        if (!cok_combat_footprint(R, 3, k, &dx, &dy)) continue;
        fx[nf] = (int8_t)(dx + 6);
        fy[nf] = (int8_t)(dy + 5);
        ++nf;
    }
    unsigned placed = 0;
    for (int y = 0; y < 12 && placed < 9; ++y)
        for (int x = 0; x < 16 && placed < 9; ++x) {
            bool inside = false, beside = false;
            for (unsigned i = 0; i < nf; ++i) {
                int dx = x - fx[i], dy = y - fy[i];
                if (dx == 0 && dy == 0) inside = true;
                if (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) beside = true;
            }
            if (inside || !beside) continue;
            cok_character *x_rec = record('X', 0, 0);
            place(x_rec, (int8_t)x, (int8_t)y);
            cok_field_set8(L, x_rec->record, COK_FIELD_ACTIVE, 1);
            cok_field_set8(L, x_rec->record, COK_FIELD_HIT_POINTS, 40);
            ++placed;
        }
    CHECK(placed == 9);
    cok_field_set8(L, f->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, f->record, COK_FIELD_HIT_POINTS, 40);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, ICON_SLOT));
    game.vm.mode = 5;
    game.vm.character = f->record;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    CHECK(cok_character_add_effect(f, 0xa1, 0, 0, false) != NULL);
    game.vm.seed = 9;
    CHECK(!cok_effects_dispatch(&game.effects, f, 0x0f) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(game.combat.listed_count == 10 && LOGGED("immolates"));
    CHECK(strstr(game.error, "copies more than 8 listed records") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    battle_clear();
}

/* The ray's value: the first seed (from 1) at which the ray of value in round says "flashes ray", with targets of them
 * (0: any). */
static uint32_t ray_seed(uint8_t value, unsigned round, unsigned targets)
{
    for (uint32_t t = 1; t <= 2000; ++t) {
        cok_character *b, *c;
        cok_character *d = ray_set(&b, &c, value, round);
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("flashes ray") && (targets == 0 || game.spell_target_count == targets)) return t;
    }
    CHECK(!"no seed in 1..2000 fires the ray");
    return 0;
}

/* 78e4:45e2 (0xc6; ev 0x0e). In round 1 or any round not a multiple of 6 a value above 1 is set to 1 (2 fires and leaves 0),
 * and a value of 0 does nothing (no draw, no words, the turn kept, the images flag clear). In round 6 (a multiple of 6) a
 * value of 0 is back to 1 and fires; round 5 keeps 0. Where the aim finds nothing, the value stays 1 and the turn is kept.
 * Mutants: the round test (6, or 0), value above 1 not capped, the value of 0 not doing nothing. */
static void test_shadow_ray_value(void)
{
    cok_character *b, *c;
    uint32_t s = ray_seed(2, 1, 2);
    cok_character *d = ray_set(&b, &c, 2, 1);
    cok_effect *n = cok_character_find_effect(d, 0xc6);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("flashes ray") && n->value == 0 && d->combat->initiative == 0 && game.effects.rolls.images == 0);
    /* Value 0 in round 1: nothing at all. */
    d = ray_set(&b, &c, 0, 1);
    n = cok_character_find_effect(d, 0xc6);
    game.vm.seed = 77;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("flashes") && game.vm.seed == 77 && n->value == 0 && d->combat->initiative == 5);
    CHECK(game.effects.rolls.images == 0);
    /* Round 5 keeps 0 (no draw). */
    d = ray_set(&b, &c, 0, 5);
    n = cok_character_find_effect(d, 0xc6);
    game.vm.seed = 77;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("flashes") && game.vm.seed == 77 && n->value == 0);
    /* Round 6: 0 is back to 1 and fires, leaving 0. */
    s = ray_seed(0, 6, 0);
    d = ray_set(&b, &c, 0, 6);
    n = cok_character_find_effect(d, 0xc6);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("flashes ray") && n->value == 0 && d->combat->initiative == 0);
    /* The aim finds nothing (no one else in the battle): value 1 kept, the turn kept, the images flag clear. */
    battle_clear();
    cok_character *lone = record('D', 1, 0);
    place(lone, 6, 5);
    cok_field_set8(R->character, lone->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, lone->record, COK_FIELD_ICON, ICON_SLOT);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, ICON_SLOT));
    game.vm.mode = 5;
    game.vm.character = lone->record;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    game.effects.rolls.round = 1;
    game.effects.rolls.images = 0;
    lone->combat->initiative = 5;
    cok_effect *ln = cok_character_add_effect(lone, 0xc6, 0, 1, false);
    CHECK(ln != NULL);
    game.vm.seed = 9;
    CHECK(cok_effects_dispatch(&game.effects, lone, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("flashes ray") && ln->value == 1 && lone->combat->initiative == 5 && game.effects.rolls.images == 0);
    battle_clear();
}

/* 78e4:45e2 (0xc6): the ray of two party members in its line (the aim's two) is fired (the words "flashes ray", the
 * turn ended, the value 0, the images flag clear), each taking 4d4 after its type-3 save, and the one at 1 hit point
 * "is disintegrated" (status 8, no body). The dice count is 4 for each target. */
static void test_shadow_ray(void)
{
    const cok_character_layout *L = R->character;
    cok_character *b, *c;
    /* A seed that fires at both targets and leaves them different (each draws its own 4d4). */
    uint32_t s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        cok_character *d = ray_set(&b, &c, 0xff, 1);
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("flashes ray") && game.spell_target_count == 2 && hp_of(b) != hp_of(c)) s = t;
    }
    CHECK(s != 0);
    cok_character *d = ray_set(&b, &c, 0xff, 1);
    cok_effect *n = cok_character_find_effect(d, 0xc6);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("flashes ray") && game.spell_target_count == 2);
    CHECK(n->value == 0 && d->combat->initiative == 0 && game.effects.rolls.images == 0);
    CHECK(game.effects.rolls.dice == 4 && game.effects.rolls.save_type == 3);
    CHECK(hp_of(b) >= 84 && hp_of(b) <= 96 && hp_of(c) >= 84 && hp_of(c) <= 96);
    /* A target at 1 hit point (status 0) that the ray takes down by 10 or less is left dying (5) by the damage, and
     * "is disintegrated" (status 8, no body) makes it 8. The seed search finds such a one (the damage is 4d4). */
    uint32_t dead = 0;
    for (uint32_t t = 1; t <= 4000 && dead == 0; ++t) {
        d = ray_set(&b, &c, 0xff, 1);
        cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, 1);
        cok_combat_set_field_word(R, c->record, COK_FIELD_STATUS, 0);
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("is disintegrated") && cok_combat_field_word(R, c->record, COK_FIELD_STATUS) == 8) dead = t;
    }
    CHECK(dead != 0);
    d = ray_set(&b, &c, 0xff, 1);
    cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, 1);
    cok_combat_set_field_word(R, c->record, COK_FIELD_STATUS, 0);
    game.vm.seed = dead;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is disintegrated") && hp_of(c) == 0 && cok_combat_field_word(R, c->record, COK_FIELD_STATUS) == 8);
    battle_clear();
}

/* 78e4:45e2 (0xc6): kind 0 (a made save does not halve the 4d4). The same seed draws the same dice whichever way b's
 * save goes (the d20 is one draw either way), so b, saved with throw 1 and with throw 20 (one of them made, the other
 * failed), takes the same damage. Mutant: a kind 2 halves the made one and this fails. */
static void test_shadow_ray_made(void)
{
    const cok_character_layout *L = R->character;
    uint32_t s = ray_seed(0xff, 1, 2);
    uint8_t left[2];
    for (unsigned k = 0; k < 2; ++k) {
        cok_character *b, *c;
        cok_character *d = ray_set(&b, &c, 0xff, 1);
        cok_field_set8_at(L, b->record, COK_FIELD_SAVING_THROW, 3, k == 0 ? 1 : 20);
        game.vm.seed = s;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        CHECK(LOGGED("flashes ray"));
        left[k] = hp_of(b);
    }
    CHECK(left[0] == left[1] && left[0] < 100);
    battle_clear();
}

/* 78e4:45e2 (0xc6): a party member of the FIRESHADOW's own side in the line cancels the ray: no words, no draw for the
 * damage, the turn kept, the value kept (1 after round 1's cap of 0xff). Mutant: the side test not made (or made for
 * the first target only). */
static void test_shadow_ray_side(void)
{
    cok_character *b, *c;
    uint32_t s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        cok_character *d = ray_set(&b, &c, 0xff, 1);
        set_side(c, 1);
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (game.spell_target_count == 2) s = t;
    }
    CHECK(s != 0);
    cok_character *d = ray_set(&b, &c, 0xff, 1);
    set_side(c, 1);
    cok_effect *n = cok_character_find_effect(d, 0xc6);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("flashes") && hp_of(b) == 100 && hp_of(c) == 100);
    CHECK(n->value == 1 && d->combat->initiative == 5 && game.effects.rolls.images == 0);
    battle_clear();
}

/* part 36f: the AURAKs' breath and energy bolt (0x97; repo tests only, no flow: no record reaches it, docs/games.md).
 * The holder v is the AURAK (side 1, at 6, 5) with its node. a and b are the party's (side 0; a at 5, 5 and b at 5, 6
 * when near, else a at 2, 2 and no b), and h is on v's side at 7, 5. The victims' saving throw of type 3 is 0xff, so a
 * save is made only on a natural 20. v is the selected member, the caster of the computer's aim (vm.character). */
static cok_character *aurak_v, *aurak_a, *aurak_b, *aurak_h;

static cok_effect *aurak_battle(bool near, uint8_t value, bool on_remove)
{
    const cok_character_layout *L = R->character;
    battle_clear();
    game.vm.mode = 5;
    game.effects.rolls.round = 2;
    aurak_v = record('V', 1, 0);
    place(aurak_v, 6, 5);
    aurak_a = record('A', 0, 0);
    place(aurak_a, near ? 5 : 2, near ? 5 : 2);
    aurak_h = record('H', 1, 0);
    place(aurak_h, 7, 5);
    aurak_b = NULL;
    if (near) {
        aurak_b = record('B', 0, 0);
        place(aurak_b, 5, 6);
    }
    cok_character *all[] = {aurak_v, aurak_a, aurak_h, aurak_b};
    for (size_t i = 0; i < sizeof all / sizeof *all; ++i) {
        if (all[i] == NULL) continue;
        cok_field_set8(L, all[i]->record, COK_FIELD_ACTIVE, 1);
        cok_field_set8(L, all[i]->record, COK_FIELD_HIT_POINTS, 100);
    }
    cok_field_set8_at(L, aurak_a->record, COK_FIELD_SAVING_THROW, 3, 0xff);
    if (aurak_b != NULL) cok_field_set8_at(L, aurak_b->record, COK_FIELD_SAVING_THROW, 3, 0xff);
    aurak_v->combat->initiative = 5;
    aurak_v->combat->movement = 3;
    game.vm.character = aurak_v->record;
    game.vm.seed = 1;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.effects.rolls.save_type = 0xee; /* a roll of 1 leaves the save type as it was: a sentinel */
    log_text[0] = '\0';
    game.error[0] = '\0';
    return cok_character_add_effect(aurak_v, 0x97, 0, value, on_remove);
}

/* The 0x21 nodes on the two victims (a and b). */
static unsigned aurak_blinded(void)
{
    return effects_of(aurak_a, 0x21) + (aurak_b != NULL ? effects_of(aurak_b, 0x21) : 0);
}

/* The last combatant listed from 2 on (the breath's target, 26a1's found) on another side than v; NULL for none. */
static cok_character *aurak_last_other(void)
{
    const cok_combat *k = &game.combat;
    cok_character *last = NULL;
    for (unsigned i = 2; i <= k->listed_count; ++i) {
        cok_character *t = k->combatant[k->listed[i].index].character;
        if (cok_combat_field_word(R, t->record, COK_FIELD_HOSTILE) !=
            cok_combat_field_word(R, aurak_v->record, COK_FIELD_HOSTILE))
            last = t;
    }
    return last;
}

/* The first seed (from 1) at which the breath with value happens and its save fails (failed; a roll of 1 is not
 * taken: it leaves the save type alone) or is made. The say's waited draws come before the save, so the seed is
 * searched, each try in a fresh battle. */
static uint32_t aurak_breath_seed(bool failed, uint8_t value)
{
    for (uint32_t s = 1; s < 100000; ++s) {
        cok_effect *n = aurak_battle(true, value, false);
        game.vm.seed = s;
        CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
        if (LOGGED("Breathes!") && (aurak_blinded() != 0) == failed &&
            (!failed || game.effects.rolls.save_type == 3))
            return s;
    }
    CHECK(false);
    return 0;
}

/* 78e4:259d (0x97) through cok_effects_remove (148f:017d): a flag-1 node runs the handler before its unlink; a first d100
 * above 75 is its one draw. A flag-0 node removed runs nothing: the seed is unmoved and no words are said. The row is
 * no longer COK_FX_MISSING. Mutant: the handler not run for a flag-1 removal. */
static void test_aurak_reach(void)
{
    CHECK(R->effects.handlers[0x97].handler == COK_FX_QUEEN_AURAK);
    cok_effect *n = aurak_battle(true, 9, true);
    game.effects.rolls.round = 0;
    game.vm.seed = seed_from(1, (const unsigned[]){100, 76, 100});
    uint32_t after = after_draws(game.vm.seed, 1, 100);
    CHECK(cok_effects_remove(&game.effects, aurak_v, n, 0x97) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == after && cok_character_find_effect(aurak_v, 0x97) == NULL);
    CHECK(!LOGGED("Breathes!") && !LOGGED("Fires An Energy Bolt!"));
    n = aurak_battle(true, 9, false);
    game.vm.seed = 7;
    CHECK(cok_effects_remove(&game.effects, aurak_v, n, 0x97) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == 7 && cok_character_find_effect(aurak_v, 0x97) == NULL);
    CHECK(!LOGGED("Breathes!") && !LOGGED("Fires An Energy Bolt!"));
    battle_clear();
}

/* A first d100 above 75 is one draw and nothing else: in round 2 the value is kept (9), and in round 0 it is 3 whatever
 * it was (0xff). Mutants: `>= 75`, the value reset in round 2, the value not set in round 0. */
static void test_aurak_skip(void)
{
    cok_effect *n = aurak_battle(true, 9, false);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 76, 100});
    uint32_t after = after_draws(game.vm.seed, 1, 100);
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == after && n->value == 9);
    CHECK(!LOGGED("Breathes!") && !LOGGED("Fires An Energy Bolt!"));
    n = aurak_battle(true, 0xff, false);
    game.effects.rolls.round = 0;
    game.vm.seed = seed_from(1, (const unsigned[]){100, 76, 100});
    after = after_draws(game.vm.seed, 1, 100);
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == after && n->value == 3);
    /* A first draw of exactly 75 is not above 75: the bolts follow (value 0, no second draw). */
    n = aurak_battle(true, 0, false);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 75, 75});
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("Fires An Energy Bolt!"));
    battle_clear();
}

/* A breath with the holder of size 2 and a party member at 6, 7, two cells off: the list around the holder is made with the
 * literal size 1 (not the holder's), so a is not listed and no breath is said; the value is kept. */
static void test_aurak_size(void)
{
    const cok_character_layout *L = R->character;
    battle_clear();
    game.vm.mode = 5;
    game.effects.rolls.round = 2;
    aurak_v = record('V', 1, 0);
    place_sized(aurak_v, 6, 5, 2);
    aurak_a = record('A', 0, 0);
    place(aurak_a, 6, 7); /* listed for size 2 (the holder's), not for size 1 */
    aurak_b = NULL;
    aurak_h = NULL;
    cok_field_set8(L, aurak_v->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, aurak_a->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8_at(L, aurak_a->record, COK_FIELD_SAVING_THROW, 3, 0xff);
    game.vm.character = aurak_v->record;
    cok_effect *n = cok_character_add_effect(aurak_v, 0x97, 0, 3, false);
    game.vm.seed = seed_from(2, (const unsigned[]){100, 1, 75, 100, 1, 25});
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("Breathes!") && aurak_blinded() == 0 && n->value == 3);
    battle_clear();
}

/* The breath, the save failed: "Breathes!"; 0x21 "is blinded" (0 minutes, value 0, flag 0) on the last other-side
 * combatant listed (a or b; h, on v's side, is never breathed on); 20 damage (the save kind 0 does nothing to a failed
 * save); the holder's turn ends (initiative and movement 0); the value counts down to 2; no bolt. Mutants: the first
 * other-side kept, the holder's own side breathed on, the turn not ended, 0x21 with 10 minutes, value 1 or flag 1, the
 * value not decremented, a bolt fired after the breath, the save kind 2 (halving applies only when made). */
static void test_aurak_breath_failed(void)
{
    uint32_t s = aurak_breath_seed(true, 3);
    cok_effect *n = aurak_battle(true, 3, false);
    game.vm.seed = s;
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    cok_character *victim = aurak_last_other();
    CHECK(victim != NULL && (victim == aurak_a || victim == aurak_b));
    cok_character *other = victim == aurak_a ? aurak_b : aurak_a;
    CHECK(LOGGED("Breathes!") && LOGGED("is blinded") && !LOGGED("Fires An Energy Bolt!"));
    CHECK(effects_of(victim, 0x21) == 1 && (other == NULL || effects_of(other, 0x21) == 0));
    CHECK(effects_of(aurak_h, 0x21) == 0 && effects_of(aurak_v, 0x21) == 0);
    cok_effect *blind = cok_character_find_effect(victim, 0x21);
    CHECK(blind != NULL && blind->duration == 0 && blind->value == 0 && !blind->on_remove);
    CHECK(game.effects.rolls.save_type == 3 && game.effects.rolls.save_made == 0);
    CHECK(game.effects.rolls.amount16 == 20 && game.effects.rolls.amount == 20);
    CHECK(aurak_v->combat->initiative == 0 && aurak_v->combat->movement == 0);
    CHECK(n->value == 2);
    /* The draws in order: d100, d100, the say's wait (one draw), then the save's d20 (2214 comes after the save). And
     * the damage is said before the add (26ff, then 2724). Mutants: the say not waited, the save before the say, the
     * add before the damage. */
    uint32_t at = after_draws(s, 2, 100);
    cok_tp_random(&at, 1000);
    uint8_t d20 = cok_dice(&at, 1, 20);
    int8_t bonus = cok_field_s8(R->character, victim->record, COK_FIELD_SAVE_BONUS);
    CHECK(game.effects.rolls.save_roll == (uint8_t)(bonus + d20));
    const char *hurt = strstr(log_text, "takes 20 points of damage"), *blinded = strstr(log_text, "is blinded");
    CHECK(hurt != NULL && blinded != NULL && hurt < blinded);
    battle_clear();
}

/* The breath, the save made: "Breathes!", 10 damage, no 0x21, the turn NOT ended (initiative 5 and movement 3 kept), the
 * value 2, no bolt. Mutants: the turn ended on a made save; the made damage 20. */
static void test_aurak_breath_made(void)
{
    uint32_t s = aurak_breath_seed(false, 3);
    cok_effect *n = aurak_battle(true, 3, false);
    game.vm.seed = s;
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("Breathes!") && !LOGGED("is blinded") && !LOGGED("Fires An Energy Bolt!"));
    CHECK(aurak_blinded() == 0 && game.effects.rolls.save_made == 1);
    CHECK(game.effects.rolls.amount16 == 10 && game.effects.rolls.amount == 10);
    CHECK(aurak_v->combat->initiative == 5 && aurak_v->combat->movement == 3);
    CHECK(n->value == 2);
    battle_clear();
}

/* One breath takes the value from 0xff to 0xfe, with round 2 (no reset). Mutant: the decrement before the breath's
 * damage, or a second decrement for the save. */
static void test_aurak_round(void)
{
    uint32_t s = aurak_breath_seed(true, 0xff);
    cok_effect *n = aurak_battle(true, 0xff, false);
    game.vm.seed = s;
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(n->value == 0xfe);
    battle_clear();
}

/* A d100 of 25 or under with no one listed on another side: no breath words, the bolts follow (the aim takes a, at 2, 2,
 * which is no adjacent cell), and the value is kept: the bolts do not count it down. */
static void test_aurak_no_one(void)
{
    cok_effect *n = aurak_battle(false, 3, false);
    game.vm.seed = seed_from(2, (const unsigned[]){100, 1, 75, 100, 1, 25});
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("Breathes!") && LOGGED("Fires An Energy Bolt!"));
    CHECK(n->value == 3 && aurak_v->combat->initiative == 0);
    battle_clear();
}

/* The bolts (value 0 in round 2: no second d100): the aim takes a (the computer's spell 0x82, v selected), "Fires An
 * Energy Bolt!" once, the missile, then 1d8 + 2 twice at a while it stays active (7 and 6 here: a at 87), and the
 * turn ends. b, out of the aim, is untouched. Mutants: the second bolt re-aimed (a second "Fires"), 1d8 + 1, the turn
 * not ended, the value counted down. */
static void test_aurak_bolts(void)
{
    cok_effect *n = aurak_battle(true, 0, false);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 75});
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(count_of("Fires An Energy Bolt!") == 1 && count_of("points of damage") == 2);
    CHECK(LOGGED("takes 7 points of damage") && LOGGED("takes 6 points of damage"));
    CHECK(cok_field_u8(R->character, aurak_a->record, COK_FIELD_HIT_POINTS) == 87);
    CHECK(cok_field_u8(R->character, aurak_b->record, COK_FIELD_HIT_POINTS) == 100);
    CHECK(aurak_v->combat->initiative == 0 && n->value == 0);
    battle_clear();
}

/* A target felled by the first bolt (a at 1 hit point, down and dying): the loop aims again, and the second bolt goes
 * to b, with a new missile ("Fires" twice); the turn ends. */
static void test_aurak_felled(void)
{
    cok_effect *n = aurak_battle(true, 0, false);
    cok_field_set8(R->character, aurak_a->record, COK_FIELD_HIT_POINTS, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 75});
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(count_of("Fires An Energy Bolt!") == 2 && LOGGED("Goes Down"));
    CHECK(cok_field_u8(R->character, aurak_a->record, COK_FIELD_ACTIVE) == 0);
    CHECK(cok_field_u8(R->character, aurak_b->record, COK_FIELD_HIT_POINTS) < 100);
    /* One bolt each: b, still active after the second aim's bolt, gets no other (n is 2, 2821). Mutant: the n == 1 test
     * dropped. */
    CHECK(count_of("points of damage") == 2);
    CHECK(aurak_v->combat->initiative == 0);
    /* a felled with no one else to aim at: the second aim picks none (not done; DS:c5e3 still names a), so no other
     * bolt, and the turn ends for the first. Mutant: the done test dropped (a second "Fires" at a). */
    n = aurak_battle(false, 0, false);
    cok_field_set8(R->character, aurak_a->record, COK_FIELD_HIT_POINTS, 1);
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 75});
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(count_of("Fires An Energy Bolt!") == 1 && count_of("points of damage") == 1 && LOGGED("Goes Down"));
    CHECK(game.spell_targets[1] == aurak_a && aurak_v->combat->initiative == 0);
    battle_clear();
}

/* No target picked (both party members on v's side): no bolt, no words, and the turn is not ended. */
static void test_aurak_no_target(void)
{
    cok_effect *n = aurak_battle(true, 0, false);
    cok_combat_set_field_word(R, aurak_a->record, COK_FIELD_HOSTILE, 1);
    cok_combat_set_field_word(R, aurak_b->record, COK_FIELD_HOSTILE, 1);
    game.spell_targets[1] = NULL; /* none picked: the first target is not read */
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 75});
    CHECK(cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("Fires An Energy Bolt!") && aurak_v->combat->initiative == 5 && n->value == 0);
    battle_clear();
}

/* part 37h: the EYE OF THE DEEP's ray (0xd1, ev 0x0e), the GIANT ANEMONE's sting (0xd3, ev 2 and 3) and acid (0xd4), the
 * troll's regeneration (0xb5, ev 0x13), and the acid's word type in the damage text (queen_cast_damage_typed). A save
 * is forced to fail by effect 0x76 (queen_save rolls 1), and a type-0 save at 0 is made unless the roll is 1; the seeds
 * are searched where the outcome is wanted, as breath_seed does. */

/* The type-0 saving throw at value (the type-4 one at 21, so a save of the wrong type is not made). */
static void sea_save(cok_character *x, uint8_t value)
{
    cok_field_set8_at(R->character, x->record, COK_FIELD_SAVING_THROW, 0, value);
    cok_field_set8_at(R->character, x->record, COK_FIELD_SAVING_THROW, 4, 21);
    cok_field_set8(R->character, x->record, COK_FIELD_SAVE_BONUS, 0);
}

/* The save always fails: effect 0x76 (queen_save's roll of 1). */
static void sea_fail(cok_character *x)
{
    CHECK(cok_character_add_effect(x, 0x76, 0, 0, false) != NULL);
}

/* The first seed (from 1) at which the eye's ray, from d (breath_set's holder, side 1) at the two party members b and c
 * (side 0), finds both and stuns each for 5 minutes or more (2d4: a 1d4 never does). b's save fails (made_b false) or is
 * made (type 0 at 0 and a roll other than 1); c's always fails. */
static uint32_t sea_eye_seed(bool made_b)
{
    for (uint32_t s = 1; s <= 2000; ++s) {
        cok_character *b, *c;
        cok_effect *n;
        cok_character *d = breath_set(&b, &c, 0xd1, 0, &n);
        if (made_b) sea_save(b, 0);
        else sea_fail(b);
        sea_fail(c);
        game.vm.seed = s;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (game.spell_target_count != 2 || held(c) == NULL || held(c)->duration < 5) continue;
        if (made_b ? (held(b) == NULL && LOGGED("is Unaffected")) : (held(b) != NULL && held(b)->duration >= 5))
            return s;
    }
    CHECK(!"no seed in 1..2000 stuns the two with 5 minutes or more");
    return 0;
}

/* 78e4:4bec (0xd1): the aim finds b and c, "gazes" and each failed save takes 0x34 for 2d4 minutes, value 0xff (the
 * flow's 0x34 of value 6 is the EYE's Hold Person, docs/checks.md), the stun's text; a made save (b) says "is Unaffected" and takes nothing. The turn
 * ends, the images flag is clear, the damage type is 0. The side and aim stops are the next two tests. */
static void test_sea_eye(void)
{
    cok_character *b, *c;
    cok_effect *n;
    uint32_t s = sea_eye_seed(false);
    cok_character *d = breath_set(&b, &c, 0xd1, 0, &n);
    sea_fail(b);
    sea_fail(c);
    game.vm.seed = s;
    game.effects.rolls.damage_type = 0x10;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gazes") && game.spell_target_count == 2);
    CHECK(held(b) != NULL && held(c) != NULL && LOGGED("is stunned by the Eye of the Deep's Blinding Ray"));
    CHECK(held(b)->value == 0xff && held(c)->value == 0xff && !held(b)->on_remove);
    CHECK(held(b)->duration >= 5 && held(b)->duration <= 8 && held(c)->duration >= 5 && held(c)->duration <= 8);
    CHECK(d->combat->initiative == 0 && game.effects.rolls.images == 0 && game.effects.rolls.damage_type == 0);
    /* b's save made (a seed where it is made): b is unaffected and takes nothing, c is stunned still. */
    /* The first seed at which b's type-0 save is made is 1 (pinned: under a wrong save type the search finds another). */
    CHECK(sea_eye_seed(true) == 1);
    s = 1;
    d = breath_set(&b, &c, 0xd1, 0, &n);
    sea_save(b, 0);
    sea_fail(c);
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is Unaffected") && held(b) == NULL && held(c) != NULL && held(c)->duration >= 5);
    /* No one to aim at (b and c on the eye's own side, so no enemy is listed for the aim): nothing said, the turn kept, the
     * images flag clear. */
    d = breath_set(&b, &c, 0xd1, 0, &n);
    set_side(b, 1);
    set_side(c, 1);
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("gazes") && d->combat->initiative == 5 && game.effects.rolls.images == 0);
    battle_clear();
}

/* The eye's side test: a combatant of the eye's own side on the line (c, side 1) cancels the ray: no words, no stun, the turn
 * kept, the images flag clear. */
static void test_sea_eye_side(void)
{
    cok_character *b, *c;
    cok_effect *n;
    uint32_t s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        cok_character *d = breath_set(&b, &c, 0xd1, 0, &n);
        set_side(c, 1);
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (game.spell_target_count == 2) s = t;
    }
    CHECK(s != 0);
    cok_character *d = breath_set(&b, &c, 0xd1, 0, &n);
    set_side(c, 1);
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("gazes") && held(b) == NULL && held(c) == NULL && d->combat->initiative == 5);
    CHECK(game.effects.rolls.images == 0);
}

/* 78e4:4def (0xd3, the GIANT ANEMONE's sting, ev 2): the holder's combat target (not a stale rolls.target, which the sting
 * sets) with a failed save takes 1d6 onto the damage word (drawn after the save), then 0x34 for 3d6 minutes, value 0x0c,
 * "paralyzed by poison". A made save draws the save's d20 only. */
static void test_sea_sting(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(a, 0xd3, 0, 0, false) != NULL);
    a->combat->target = t->record;
    game.effects.rolls.target = a->record; /* stale: the sting reads the combat target */
    game.effects.rolls.amount16 = 5;
    game.effects.rolls.amount = 5;
    sea_fail(t);
    uint32_t s0 = 1234, x = s0;
    cok_dice(&x, 1, 20);
    uint8_t d6 = cok_dice(&x, 1, 6);
    uint16_t minutes = cok_dice(&x, 3, 6);
    uint32_t want = x;
    for (unsigned k = 0; k < 4; ++k) cok_tp_random(&want, 1000); /* the flash of the text (four frames) */
    game.vm.seed = s0;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 5 + d6);
    CHECK(held(t) != NULL && held(t)->duration == minutes && held(t)->value == 0x0c && !held(t)->on_remove);
    CHECK(LOGGED("paralyzed by poison") && game.vm.seed == want && game.effects.rolls.target == t->record);
    CHECK(held(a) == NULL);
    clear_effect(t, 0x34);
    /* A made save (type 0 at 0, a roll other than 1: the seed's first d20 is 2 to 20): one d20 drawn, nothing added to the
     * damage, no stun. */
    clear_effect(t, 0x76);
    sea_save(t, 0);
    uint32_t made = seed_from(1, (const unsigned[]){20, 2, 20});
    game.effects.rolls.amount16 = 5;
    game.vm.seed = made;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK);
    uint32_t one = made;
    cok_dice(&one, 1, 20);
    CHECK(game.vm.seed == one && game.effects.rolls.amount16 == 5 && held(t) == NULL && !LOGGED("paralyzed"));
    /* No combat target: the save reads it (undefined). */
    a->combat->target = NULL;
    game.effects.rolls.target = t->record;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "4e10") != NULL);
    battle_clear();
}

/* 78e4:4e63 (0xd4, the GIANT ANEMONE's acid, ev 2): the event on the attacker (a, the selected member) finds 0xd4 on a's
 * combat target (t, the struck ANEMONE: 0512's 0xd4), and a, next to t, with damage 9 (at most 15) is squirted: "is
 * squirted by anemone's acid!", 3d4 on a with the text "from Acid", and the damage type restored after. 0xd4 on the
 * attacker itself is not found (an ANEMONE striking one without it squirts no one). Damage 16 is nothing; a target 2
 * squares away (distance 2) is nothing; no combat target finds nothing; no combat record is read through NULL (a stop). */
static void test_sea_acid(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 60);
    CHECK(cok_character_add_effect(t, 0xd4, 0, 0, false) != NULL);
    game.effects.rolls.amount16 = 9;
    game.effects.rolls.amount = 9;
    game.effects.rolls.damage_type = 0x10;
    game.vm.seed = 4321;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is squirted by anemone's acid!"));
    /* 3d4 on a (the say's draws come first, so the count is read back): 3 to 12, the text "from Acid". */
    unsigned dealt = 60 - hp_of(a);
    char text[64];
    snprintf(text, sizeof text, "takes %u points of damage from Acid", dealt);
    CHECK(dealt >= 3 && dealt <= 12 && LOGGED(text) && hp_of(t) == 10);
    CHECK(game.effects.rolls.damage_type == 0x10 && game.effects.rolls.target == a->record);
    /* 0xd4 on the attacker, not on its target: not found, nothing. */
    clear_effect(t, 0xd4);
    CHECK(cok_character_add_effect(a, 0xd4, 0, 0, false) != NULL);
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 60);
    game.vm.seed = 77;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("squirted") && game.vm.seed == 77 && hp_of(a) == 60);
    clear_effect(a, 0xd4);
    CHECK(cok_character_add_effect(t, 0xd4, 0, 0, false) != NULL);
    /* Damage 16 (above 15): nothing, no draw. */
    game.effects.rolls.amount16 = 16;
    game.vm.seed = 77;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("squirted") && game.vm.seed == 77 && hp_of(a) == 60);
    /* No combat target (a blow always has one, 52db:18d6's 1a17): nothing found, nothing done. No combat record: read
     * through NULL, a stop. */
    a->combat->target = NULL;
    game.effects.rolls.amount16 = 9;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && !LOGGED("squirted"));
    a->combat->target = t->record;
    cok_combat_record *keep = a->combat;
    a->combat = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && strstr(game.effects.error, "148f:0745") != NULL);
    a->combat = keep;
    /* Distance 2 (the target two squares off): nothing. */
    battle_clear();
    duel_at(&a, &t, 7, 5);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 60);
    CHECK(cok_character_add_effect(t, 0xd4, 0, 0, false) != NULL);
    game.effects.rolls.amount16 = 9;
    game.vm.seed = 77;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("squirted") && game.vm.seed == 77 && hp_of(a) == 60);
    battle_clear();
}

/* queen_cast_damage_typed (148f:2214's text, the word type): 0x100 is "from Acid", 1 and 9 (the 8 masked) "from Fire", 0 and
 * 8 "from Magic", 3 nothing (no source). queen_cast_damage with a byte is unchanged: 4 is "from Electricity". */
static void test_sea_damage_text(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    static const struct { uint16_t type; const char *text; } cases[] = {
        {0x100, "from Acid"}, {1, "from Fire"}, {9, "from Fire"}, {0, "from Magic"}, {8, "from Magic"}, {3, NULL},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 60);
        b_reset();
        CHECK(queen_cast_damage_typed(&game, t, 5, 0, false, cases[i].type) && game.vm.status == COK_ECL_OK);
        if (cases[i].text != NULL) {
            CHECK(LOGGED(cases[i].text) && LOGGED("takes 5 points of damage "));
        } else {
            CHECK(LOGGED("takes 5 points of damage ;") && !LOGGED("from"));
        }
    }
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 60);
    b_reset();
    game.effects.rolls.damage_type = 4;
    CHECK(queen_cast_damage(&game, t, 5, 0, false) && LOGGED("from Electricity"));
    battle_clear();
}

/* 78e4:3baa (0xb5, the troll's regeneration, ev 0x13): with enemies up (combat.sides[1] above 0) a hurt troll gets one hit
 * point back ("is partially healed", and "is fully healed" when that makes it whole). At full hit points, or with no
 * enemies, nothing. */
static void test_sea_regenerate(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(a, 0xb5, 0, 0xff, false) != NULL);
    cok_field_set8(R->character, a->record, COK_FIELD_MAX_HIT_POINTS, 10);
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 5);
    game.combat.sides[1] = 1;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 0x13) && game.vm.status == COK_ECL_OK);
    CHECK(hp_of(a) == 6 && LOGGED("is partially healed"));
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 9);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 0x13) && game.vm.status == COK_ECL_OK);
    CHECK(hp_of(a) == 10 && LOGGED("is fully healed"));
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 0x13) && game.vm.status == COK_ECL_OK);
    CHECK(hp_of(a) == 10 && !LOGGED("healed"));
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 5);
    game.combat.sides[1] = 0;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 0x13) && game.vm.status == COK_ECL_OK);
    CHECK(hp_of(a) == 5 && !LOGGED("healed"));
    game.combat.sides[1] = 1;
    battle_clear();
}

/* part 38d: the mending (78e4:0df6, 78e4:4ee7; a flag-1 removal re-adds the node by its id), the rot (78e4:37aa), the cures
 * back (78e4:1b0b) and the underwater blow (78e4:2515). The removals run through cok_effects_remove (the handler with the
 * removing flag, then the node unlinked), as the timer walk and the cures do. */
static uint8_t timers_charisma(cok_character *c)
{
    return cok_field_u8_at(R->character, c->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA);
}

/* 78e4:0df6 (0x3e) and 78e4:4ee7 (0xd7), the mending, no flag test: the removal re-adds the node with its id and value
 * (flag 1) for 60 minutes (0x3e) or 0x3840 (0xd7); a hurt holder in battle is healed by 1 ("is partially healed", 177e:187a);
 * at full hit points nothing is healed or said; while curing (DS:b184) nothing is added at all; in camp a hurt holder is healed
 * and said the same, then the party's list is drawn (177e:187a's 5e22:0065), the node re-added already. */
static void test_timers_mending(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    cok_field_set8(R->character, a->record, COK_FIELD_MAX_HIT_POINTS, 12);
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 12);
    /* Full hit points: re-added (60 minutes, value 0x21 passed on, flag 1), no heal, no text. */
    cok_effect *e = cok_character_add_effect(a, 0x3e, 0, 0x21, true);
    CHECK(e != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x3e) && game.vm.status == COK_ECL_OK);
    cok_effect *n = cok_character_find_effect(a, 0x3e);
    CHECK(n != NULL && n->duration == 60 && n->value == 0x21 && n->on_remove);
    CHECK(hp_of(a) == 12 && !LOGGED("healed"));
    /* Hurt in battle: re-added, 1 hit point back, "is partially healed". */
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 9);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, n, 0x3e) && game.vm.status == COK_ECL_OK);
    n = cok_character_find_effect(a, 0x3e);
    CHECK(n != NULL && n->duration == 60 && n->value == 0x21 && hp_of(a) == 10 && LOGGED("is partially healed"));
    /* While curing: nothing added, nothing healed, nothing said. */
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 9);
    game.effects.rolls.curing = 1;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, n, 0x3e) && game.vm.status == COK_ECL_OK);
    game.effects.rolls.curing = 0;
    CHECK(cok_character_find_effect(a, 0x3e) == NULL && hp_of(a) == 9 && !LOGGED("healed"));
    /* 0xd7 (the MUMMY's disease): re-added for 0x3840 minutes, value 0xff, healed the same way. */
    e = cok_character_add_effect(a, 0xd7, 0, 0xff, true);
    CHECK(e != NULL);
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 11);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0xd7) && game.vm.status == COK_ECL_OK);
    n = cok_character_find_effect(a, 0xd7);
    CHECK(n != NULL && n->duration == 0x3840 && n->value == 0xff && n->on_remove && hp_of(a) == 12 &&
          LOGGED("is fully healed"));
    clear_effect(a, 0xd7);
    /* Camp, hurt: the node is re-added, the heal is made (11 to 12), and "is fully healed" is said (its wait, then the list). */
    duel(&a, &t);
    game.vm.mode = 2;
    cok_field_set8(R->character, a->record, COK_FIELD_MAX_HIT_POINTS, 12);
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 11);
    e = cok_character_add_effect(a, 0x3e, 0, 0xff, true);
    CHECK(e != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x3e) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(a, 0x3e) != NULL && hp_of(a) == 12 && LOGGED("is fully healed"));
    /* Camp, at full hit points: re-added, nothing said. */
    duel(&a, &t);
    game.vm.mode = 4;
    cok_field_set8(R->character, a->record, COK_FIELD_MAX_HIT_POINTS, 12);
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 12);
    e = cok_character_add_effect(a, 0x3e, 0, 0xff, true);
    CHECK(e != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x3e) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(a, 0x3e) != NULL && !LOGGED("healed"));
    battle_clear();
}

/* 78e4:37aa (0xac, the rot, no flag test): "Rots..." (waited), the charisma down by 2 above 3, then at least 3; the value
 * above 0x3f (value / 0x20 > 1) takes 0x20 off and re-adds the node for 0xa8c0 minutes with that value; else the holder dies
 * ("Dies rots away", status 8). While curing, nothing. Mutants: the charisma floor at 2, the death at value / 0x20 > 0. */
static void test_timers_rot(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA, 12);
    cok_effect *e = cok_character_add_effect(a, 0xac, 0, 0x7f, true);
    CHECK(e != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0xac) && game.vm.status == COK_ECL_OK);
    cok_effect *n = cok_character_find_effect(a, 0xac);
    CHECK(LOGGED("Rots...") && timers_charisma(a) == 10);
    CHECK(n != NULL && n->value == 0x5f && n->duration == 0xa8c0 && n->on_remove);
    /* Value 0x5f: 2 rounds above 1, so again: 0x3f, 30 days. */
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, n, 0xac) && game.vm.status == COK_ECL_OK);
    n = cok_character_find_effect(a, 0xac);
    CHECK(n != NULL && n->value == 0x3f && timers_charisma(a) == 8);
    /* Value 0x3f: the last round: the holder dies. */
    cok_field_set8(R->character, a->record, COK_FIELD_STATUS, 0);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, n, 0xac) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("Dies rots away") && cok_field_u8(R->character, a->record, COK_FIELD_STATUS) == 8);
    CHECK(cok_character_find_effect(a, 0xac) == NULL);
    /* Charisma 4: 2, then 3; 3 stays 3. */
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA, 4);
    e = cok_character_add_effect(a, 0xac, 0, 0x7f, true);
    CHECK(e != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0xac) && timers_charisma(a) == 3);
    clear_effect(a, 0xac);
    cok_field_set8(R->character, a->record, COK_FIELD_STATUS, 0);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA, 3);
    e = cok_character_add_effect(a, 0xac, 0, 0x3f, true);
    CHECK(e != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0xac) && timers_charisma(a) == 3 &&
          cok_field_u8(R->character, a->record, COK_FIELD_STATUS) == 8);
    /* While curing: nothing, not even the text. */
    cok_field_set8(R->character, a->record, COK_FIELD_STATUS, 0);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA, 12);
    e = cok_character_add_effect(a, 0xac, 0, 0x7f, true);
    CHECK(e != NULL);
    game.effects.rolls.curing = 1;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0xac) && game.vm.status == COK_ECL_OK);
    game.effects.rolls.curing = 0;
    CHECK(!LOGGED("Rots") && timers_charisma(a) == 12 && cok_character_find_effect(a, 0xac) == NULL);
    battle_clear();
}

/* 78e4:37aa in camp (mode not 5): "Rots..." in the camp's shape (177e:156e: dark_queen.c's cok_dark_queen_camp_say), whose
 * slow text draws one random(1000) per character and whose wait draws one: 8 draws for "Rots..." (the flow timers measured
 * RandSeed 0x3039 -> 0xed699511, 8 steps of 2102:0234). The death (148f:00d4): two draws more. */
static void test_timers_rot_camp(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 4;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 4);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA, 12);
    cok_effect *e = cok_character_add_effect(a, 0xac, 0, 0x7f, true);
    CHECK(e != NULL);
    b_reset();
    game.vm.abort = false; /* an earlier test's stop leaves it set */
    /* The text's delay state (DS:ae65) as the harness has left it (a battle's setup clears it): one character printed
     * draws while it is set. */
    game.vm.seed = 0x3039;
    CHECK(queen_print_window(&game, "X", 1, 0x11, 0x26, 0x16, 7, true));
    bool slow = game.vm.seed != 0x3039;
    game.vm.seed = 0x3039;
    uint32_t want = 0x3039;
    for (int k = 0; k < (slow ? 8 : 1); ++k) want = want * 0x6d25u + 1;
    CHECK(cok_effects_remove(&game.effects, a, e, 0xac) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && (!slow || want == 0xed699511u));
    cok_effect *n = cok_character_find_effect(a, 0xac);
    CHECK(n != NULL && n->value == 0x5f && n->duration == 0xa8c0 && timers_charisma(a) == 10);
    /* The last round in camp: the death as in a battle ("Dies rots away", 148f:00d4: status 8, no hit points, inactive, the
     * node gone). Its draws: "Rots..." one (its wait), then the kill's pause and the speed's wait, two more (when the text is
     * not slow). */
    n->value = 0x3f;
    uint32_t before = game.vm.seed;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, n, 0xac) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("Dies rots away") && cok_field_u8(R->character, a->record, COK_FIELD_STATUS) == 8);
    CHECK(hp_of(a) == 0 && cok_field_u8(R->character, a->record, COK_FIELD_ACTIVE) == 0);
    CHECK(cok_character_find_effect(a, 0xac) == NULL && timers_charisma(a) == 8);
    if (!slow) {
        uint32_t after = before;
        for (int k = 0; k < 3; ++k) cok_tp_random(&after, 1000);
        CHECK(game.vm.seed == after);
    }
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    battle_clear();
}

/* 78e4:1b0b (0x6e, the paladin's cures back): on a removal (flag 1) the holder's cures (+0x88, COK_FIELD_KNIGHT_TIER) are the
 * class 3 (paladin) level by 5, plus 1: level 12 gives 3. A run that is not a removal does nothing. */
static void test_timers_cures(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 3, 12);
    cok_field_set8(R->character, a->record, COK_FIELD_KNIGHT_TIER, 0);
    cok_effect *e = cok_character_add_effect(a, 0x6e, 0, 0, true); /* View's Cure adds it with flag 1 */
    CHECK(e != NULL);
    /* Not a removal: nothing. */
    CHECK(cok_effects_run(&game.effects, a, 0x6e, e) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_KNIGHT_TIER) == 0);
    /* A removal: 12 / 5 + 1 = 3. */
    CHECK(cok_effects_remove(&game.effects, a, e, 0x6e) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_KNIGHT_TIER) == 3);
    /* Level 4: 1; level 0: 1. */
    cok_field_set8_at(R->character, a->record, COK_FIELD_CLASS_LEVEL, 3, 4);
    e = cok_character_add_effect(a, 0x6e, 0, 0, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, a, e, 0x6e));
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_KNIGHT_TIER) == 1);
    battle_clear();
}

/* 78e4:2515 (0x95, the underwater blow; event 4, no flag test). Underwater, the attacker's damage word is capped at its
 * damage bonus + 1 when it struck with a weapon whose type's byte 7 is not 0 (a slashing or blunt weapon): a bonus of 2
 * caps 9 at 3, a bonus of -1 at 0; a piercing one (byte 7 0) is untouched; a missile weapon does 0; the 0x96 effect (free
 * action) and no item leave the damage. A type past ITEMS is a stop. Mutants: the min as a max, the missile test on the
 * item, the 0x96 test dropped. */
static void test_timers_water(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    enum { K = 3 }; /* an item type whose row is borrowed (restored at the end) */
    uint8_t row[16];
    memcpy(row, game.item_types.type[K], sizeof row);
    game.item_types.type[K][14] = 0; /* no ammunition */
    CHECK(cok_character_add_effect(a, 0x95, 0, 0, false) != NULL);
    game.vm.character = a->record;
    static const struct { uint8_t b7, bonus; int16_t amount, want; } cases[] = {
        {1, 2, 9, 3}, {0x80, 2, 9, 3}, {1, 0xff, 9, 0}, {1, 2, 2, 2}, {0, 2, 9, 9}, {1, 2, -7, -7},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        memcpy(game.item_types.type[K], row, sizeof row);
        game.item_types.type[K][7] = cases[k].b7;
        game.item_types.type[K][12] = 1; /* a melee weapon: range 1 */
        game.item_types.type[K][14] = 0;
        uc_weapon(a, K, 0);
        cok_field_set8_at(R->character, a->record, COK_FIELD_DAMAGE_BONUS, 1, cases[k].bonus);
        set_rolls(cases[k].amount, 0, 0);
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
        a->slots[0] = 0;
    }
    /* A missile weapon (the readied weapon's range 2): 0, whatever its byte 7. */
    memcpy(game.item_types.type[K], row, sizeof row);
    game.item_types.type[K][7] = 1;
    game.item_types.type[K][12] = 2;
    uc_weapon(a, K, 0);
    cok_field_set8_at(R->character, a->record, COK_FIELD_DAMAGE_BONUS, 1, 2);
    set_rolls(9, 0, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK && game.effects.rolls.amount16 == 0);
    memcpy(game.item_types.type[K], row, sizeof row);
    /* A bow (type K, flags 9: the arrows in slot 11, K + 1) on a fresh holder (no items of the cases above): the readied
     * bow's range decides, not the struck arrows' (range 1, slashing): 0. */
    battle_clear();
    duel(&a, &t);
    game.vm.mode = 5;
    game.vm.character = a->record;
    CHECK(cok_character_add_effect(a, 0x95, 0, 0, false) != NULL);
    uint8_t next[16];
    memcpy(next, game.item_types.type[K + 1], sizeof next);
    game.item_types.type[K][7] = 1;
    game.item_types.type[K][12] = 2;
    game.item_types.type[K][14] = 9;
    game.item_types.type[K + 1][7] = 1;
    game.item_types.type[K + 1][12] = 1;
    uc_weapon(a, K + 1, 0); /* the arrows, item 1 */
    uc_weapon(a, K, 0);     /* the bow, item 2, readied */
    a->slots[11] = 1;
    cok_field_set8_at(R->character, a->record, COK_FIELD_DAMAGE_BONUS, 1, 2);
    set_rolls(9, 0, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK && game.effects.rolls.amount16 == 0);
    memcpy(game.item_types.type[K + 1], next, sizeof next);
    game.item_types.type[K][14] = 0;
    a->slots[11] = 0;
    a->slots[0] = 0;
    /* 0x96 held (free action) with a slashing weapon readied: 9, the cap not applied. */
    game.item_types.type[K][7] = 1;
    game.item_types.type[K][12] = 1;
    uc_weapon(a, K, 0);
    CHECK(cok_character_add_effect(a, 0x96, 0, 0, false) != NULL);
    set_rolls(9, 0, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.effects.rolls.amount16 == 9);
    clear_effect(a, 0x96);
    /* No weapon readied: 9. */
    a->slots[0] = 0;
    set_rolls(9, 0, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.effects.rolls.amount16 == 9);
    /* A type past ITEMS: a stop. */
    uc_weapon(a, 0x81, 0);
    set_rolls(9, 0, 0);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && strstr(game.effects.error, "past the table") != NULL);
    a->slots[0] = 0;
    b_reset();
    clear_effect(a, 0x95);
    memcpy(game.item_types.type[K], row, sizeof row);
    battle_clear();
}

/* Part 38g (queen_effect.c's guard_*): the struck defences 0x43, 0x50, 0x51 and 0x52, the second slot's attacks 0x63, the gains
 * 0x71 and effect 0x7f's node read as an item. The struck items are uc_weapon's, as part 35c's tests (uc_duel). */

/* 0x43 (78e4:0eeb, guard_type80; ev 5; no flag test): the weapon whose type's byte 7 has 0x80 halves the damage word (signed: 9
 * is 4, -9 is -4, 301 is 150); 1 and 0 do not, and 0x81 does (the bit). No weapon does nothing; a type past ITEMS stops
 * (DS:ae3e, 0eeb); no selected member stops (07d4 through DS:ad67); a removal runs it. Mutants: the bit tested as 1, the
 * damage not halved, the removal not run. */
static void test_guard_type80(void)
{
    enum { K = 3 }; /* an item type whose row is borrowed (restored at the end) */
    uint8_t row[16];
    memcpy(row, game.item_types.type[K], sizeof row);
    static const struct { uint8_t b7; int16_t amount, want; } cases[] = {
        {0x80, 9, 4}, {0x80, -9, -4}, {0x80, 301, 150}, {0x81, 9, 4}, {1, 9, 9}, {0, 9, 9},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_character *a, *t;
        uc_duel(&a, &t, 0x43, false, cases[k].amount);
        memcpy(game.item_types.type[K], row, sizeof row);
        game.item_types.type[K][7] = cases[k].b7;
        game.item_types.type[K][14] = 0; /* no ammunition */
        uc_weapon(a, K, 0);
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
    }
    /* No weapon readied (slot 0 empty, an item carried): nothing. */
    cok_character *a, *t;
    uc_duel(&a, &t, 0x43, false, 9);
    game.item_types.type[K][7] = 0x80;
    game.item_types.type[K][14] = 0;
    uc_weapon(a, K, 0);
    a->slots[0] = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.effects.rolls.amount16 == 9);
    /* Ammunition of a type past ITEMS (the bow's arrows, slot 11): the table is read past, a stop. */
    uc_duel(&a, &t, 0x43, false, 9);
    game.item_types.type[K][14] = 9;
    uc_weapon(a, 200, 0);
    uc_weapon(a, K, 0);
    a->slots[11] = 1;
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && strstr(game.error, "ae3e") != NULL &&
          strstr(game.error, "0eeb") != NULL);
    game.item_types.type[K][14] = 0;
    /* No selected member: 07d4 reads through DS:ad67, a stop. */
    uc_duel(&a, &t, 0x43, false, 9);
    game.vm.character = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && strstr(game.error, "ad67") != NULL &&
          strstr(game.error, "0eeb") != NULL);
    /* A removal runs it (no flag test): halved. */
    uc_duel(&a, &t, 0x43, true, 9);
    game.item_types.type[K][7] = 0x80;
    game.item_types.type[K][14] = 0;
    uc_weapon(a, K, 0);
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0x43), 0x43) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 4 && cok_character_find_effect(t, 0x43) == NULL);
    memcpy(game.item_types.type[K], row, sizeof row);
    uc_end();
}

/* 0x50 (78e4:11d1, need 3) and 0x51 (78e4:1214, need 4); ev 5; no flag test: the weapon whose bonus is below the need, signed,
 * halves the damage word. 0x50: a bonus of 2, 0 and a cursed 0xff (-1) and 0x80 do; 3 and 0x7f do not. 0x51: 3 and a cursed 0xff
 * do; 4 and 0x7f do not. No weapon does nothing; no selected member stops (the routine's cite); a removal runs it. Mutants: the
 * bonus compared unsigned, the need of 0x50 at 4, the need of 0x51 at 3, `<=` for `<`. */
static void test_guard_bonus(void)
{
    static const struct { uint8_t id, bonus; int16_t want; } cases[] = {
        {0x50, 2, 4}, {0x50, 3, 9}, {0x50, 0, 4}, {0x50, 0xff, 4}, {0x50, 0x80, 4}, {0x50, 0x7f, 9},
        {0x51, 3, 4}, {0x51, 4, 9}, {0x51, 0xff, 4}, {0x51, 0x7f, 9},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_character *a, *t;
        uc_duel(&a, &t, cases[k].id, false, 9);
        uc_weapon(a, 0x12, cases[k].bonus);
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
    }
    cok_character *a, *t;
    uc_duel(&a, &t, 0x50, false, 9);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.effects.rolls.amount16 == 9); /* no weapon */
    uc_duel(&a, &t, 0x51, false, 9);
    game.vm.character = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && strstr(game.error, "ad67") != NULL &&
          strstr(game.error, "1214") != NULL);
    uc_duel(&a, &t, 0x50, true, 9);
    uc_weapon(a, 0x12, 2);
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0x50), 0x50) && game.effects.rolls.amount16 == 4);
    uc_end();
}

/* 0x52 (78e4:1257, guard_slain; ev 5 and 0x0f; no flag test): the weapon of type 0x4a (the quarrels' second type, rules.characters.
 * quarrels_also) struck with kills its holder t: "is slain" (row 10), status 6; the selected a is not killed. Another type and
 * no weapon do nothing; no selected member stops (1257); a removal runs it. Mutants: the selected killed for the holder, the
 * type's test inverted, the status not 6. */
static void test_guard_slain(void)
{
    cok_character *a, *t;
    uc_duel(&a, &t, 0x52, false, 9);
    uc_weapon(a, 0x4a, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is slain") && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6);
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_STATUS) != 6);
    uc_duel(&a, &t, 0x52, false, 9);
    uc_weapon(a, 0x12, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is slain") && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) != 6);
    uc_duel(&a, &t, 0x52, false, 9);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && !LOGGED("is slain"));
    uc_duel(&a, &t, 0x52, false, 9);
    game.vm.character = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && strstr(game.error, "ad67") != NULL &&
          strstr(game.error, "1257") != NULL);
    uc_duel(&a, &t, 0x52, true, 9);
    uc_weapon(a, 0x4a, 0);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0x52), 0x52) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is slain") && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6);
    /* 0x52 is on event 0x0f's list too (148f:0512's case 0x0f, 148f:1112): at the start of the holder's turn the selected
     * member is the holder (round.c's cok_combat_turn), so its own weapon of type 0x4a slays it; another type does not. */
    uc_duel(&a, &t, 0x52, false, 9);
    uc_weapon(t, 0x4a, 0);
    game.vm.character = t->record;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is slain") && cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6);
    uc_duel(&a, &t, 0x52, false, 9);
    uc_weapon(t, 0x12, 0);
    game.vm.character = t->record;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && !LOGGED("is slain") &&
          cok_field_u8(R->character, t->record, COK_FIELD_STATUS) != 6);
    uc_end();
}

/* 0x63 (78e4:14a6, guard_attacks; ev 0x12, the round's start, per record; no flag test): one d4 a round; a 1 gives the holder's
 * second slot (+0x191: COK_FIELD_ATTACKS_LEFT index 2) 8 attacks, a 2, 3 or 4 gives 4; the slot 1 (+0x190) is not written, and
 * one draw is made. Mutants: 4 for 8, `d <= 2` for `d == 1`, the first slot written, a second draw. */
static void test_guard_attacks(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(t, 0x63, 0, 0, false) != NULL);
    static const struct { unsigned d; uint8_t want; } cases[] = {{1, 8}, {2, 4}, {3, 4}, {4, 4}};
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_field_set8_at(R->character, t->record, COK_FIELD_ATTACKS_LEFT, 1, 0x55);
        cok_field_set8_at(R->character, t->record, COK_FIELD_ATTACKS_LEFT, 2, 0);
        uint32_t s = seed_from(1, (const unsigned[]){4, cases[k].d, cases[k].d}), after = s;
        cok_dice(&after, 1, 4);
        game.vm.seed = s;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, t, 0x12) && game.vm.status == COK_ECL_OK);
        CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_ATTACKS_LEFT, 2) == cases[k].want);
        CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_ATTACKS_LEFT, 1) == 0x55 && game.vm.seed == after);
    }
    /* The die is a d4 (148f:1968 (1, 4)): over 200 spread seeds the slot is 8 exactly when that d4 is 1 (a d6 or a d3
     * differs; small seeds all roll 1). */
    for (uint32_t i = 1; i <= 200; ++i) {
        uint32_t s = i * 0x9e3779b9u, after = s;
        uint8_t want = cok_dice(&after, 1, 4) == 1 ? 8 : 4;
        game.vm.seed = s;
        CHECK(cok_effects_dispatch(&game.effects, t, 0x12) && game.vm.status == COK_ECL_OK);
        CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_ATTACKS_LEFT, 2) == want && game.vm.seed == after);
    }
    battle_clear();
}

/* 0x71 (78e4:1bd5, guard_gains; applied_only): run as added (a flag-0 node), "gains Giant Strength" (row 10, waited) and no
 * other effect. A removal (flag 1) says nothing: the routine tests the removing flag first. Mutant: the text on the removal
 * (the row's applied_only and the case's guard both dropped). */
static void test_guard_gains(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    cok_effect *n = cok_character_add_effect(t, 0x71, 0, 0, false);
    CHECK(n != NULL);
    b_reset();
    uint32_t waited = game.vm.seed;
    cok_tp_random(&waited, 1000); /* the say's wait (177e:156e with wait 1), the only draw */
    CHECK(cok_effects_run(&game.effects, t, 0x71, n) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gains Giant Strength") && game.vm.seed == waited);
    cok_effect *m = cok_character_add_effect(t, 0x71, 0, 0, true);
    CHECK(m != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, t, m, 0x71) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("gains") && cok_character_find_effect(t, 0x71) == n);
    battle_clear();
}

/* 0x7f (78e4:4f34, guard_power_node): a node of id 0x7f read as an item (its +0x37, past its five bytes) is undefined: a
 * flag-1 node removed stops, cited 4f34; so does a flag-0 node run as added. A flag-0 node removed runs nothing (remove_effect
 * runs a handler only for flag 1): it is taken off, and the status is OK. The item power itself (queen_item_power) is not this
 * row. Mutant: the flag-0 removal calling the hook. */
static void test_guard_power_node(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    cok_effect *n = cok_character_add_effect(t, 0x7f, 0, 0xff, true);
    CHECK(n != NULL);
    b_reset();
    CHECK(!cok_effects_remove(&game.effects, t, n, 0x7f) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "4f34") != NULL);
    duel(&a, &t);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(t, 0x7f, 0, 0xff, false) != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0x7f), 0x7f) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x7f) == NULL);
    duel(&a, &t);
    game.vm.mode = 5;
    n = cok_character_add_effect(t, 0x7f, 0, 0xff, false);
    CHECK(n != NULL);
    b_reset();
    CHECK(!cok_effects_run(&game.effects, t, 0x7f, n) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "4f34") != NULL);
    battle_clear();
}

/* The stops: outside a battle the breath's list (dqk 78e4:259d outside combat, 5d71:07d7) and the bolts' aim (dqk
 * 2d99:0fd1, the camp's picker); with no one selected the aim reads 52db:1f78's caster through NULL (undefined). */
static void test_aurak_stops(void)
{
    cok_effect *n = aurak_battle(true, 3, false);
    game.vm.mode = 0;
    game.vm.seed = seed_from(2, (const unsigned[]){100, 1, 75, 100, 1, 25});
    CHECK(!cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(game.error, "259d outside combat") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    n = aurak_battle(true, 0, false);
    game.vm.mode = 0;
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 75});
    CHECK(!cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(game.error, "2d99:0fd1") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    n = aurak_battle(true, 0, false);
    game.vm.character = NULL;
    game.vm.seed = seed_from(1, (const unsigned[]){100, 1, 75});
    CHECK(!cok_effects_run(&game.effects, aurak_v, 0x97, n) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "52db:1f78") != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    battle_clear();
}

/* part 37a: the IRON GOLEM and the fire monsters (dqk 78e4): 0x3c and 0x7d (need), 0x5d (fire cancelled), 0x4c (the
 * disease's 0x22), 0x4f (the golem), 0x86 (cold doubled), 0x87 (fire heals by a byte), 0x70 (the fire shield) and 0x85
 * (the burst, on no event list). Each case runs through the real rows (cok_effects_dispatch, cok_effects_remove). */

static void golem_add(cok_character *t, uint8_t id)
{
    CHECK(cok_character_add_effect(t, id, 0, 0xff, false) != NULL);
}

/* 0x3c (need 3) and 0x7d (need 2): a weapon below the need does no damage, at the need it does (event 5). */
static void test_golem_rows(void)
{
    static const struct { uint8_t id, bonus; int16_t want; } need[] = {
        {0x3c, 2, 0}, {0x3c, 3, 9}, {0x7d, 1, 0}, {0x7d, 2, 9},
    };
    cok_character *a, *t;
    for (size_t k = 0; k < sizeof need / sizeof *need; ++k) {
        uc_duel(&a, &t, need[k].id, false, 9);
        uc_weapon(a, 0x12, need[k].bonus);
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == need[k].want && game.effects.rolls.amount == (uint8_t)need[k].want);
    }
    uc_end();
    /* 0x5d: fire (1) and fire with magic (9) cancelled, cold (2) kept, at events 6 and 9; no flag test: a removal too. */
    static const struct { uint8_t type; bool cancelled; } fire[] = {{1, true}, {9, true}, {2, false}};
    static const uint8_t events[] = {6, 9};
    for (size_t k = 0; k < sizeof fire / sizeof *fire; ++k) {
        duel(&a, &t);
        golem_add(t, 0x5d);
        for (size_t i = 0; i < sizeof events; ++i) {
            set_rolls(300, fire[k].type, 10);
            game.effects.rolls.pending = 0x6f;
            CHECK(cok_effects_dispatch(&game.effects, t, events[i]) && game.vm.status == COK_ECL_OK);
            if (fire[k].cancelled)
                CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.pending == 0);
            else
                CHECK(game.effects.rolls.amount16 == 300 && game.effects.rolls.pending == 0x6f);
        }
    }
    duel(&a, &t);
    cok_effect *e = cok_character_add_effect(t, 0x5d, 0, 0xff, true);
    CHECK(e != NULL);
    set_rolls(300, 1, 10);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x5d) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0);
    /* 0x4c (00a1(0x22), applied_only): event 9 cancels a pending 0x22 with the damage, keeps 0x23; a removal does nothing. */
    duel(&a, &t);
    golem_add(t, 0x4c);
    set_rolls(300, 0, 10);
    game.effects.rolls.pending = 0x22;
    CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.pending == 0);
    set_rolls(300, 0, 10);
    game.effects.rolls.pending = 0x23;
    CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.effects.rolls.amount16 == 300 && game.effects.rolls.pending == 0x23);
    e = cok_character_add_effect(t, 0x4c, 0, 0xff, true);
    CHECK(e != NULL);
    set_rolls(300, 0, 10);
    game.effects.rolls.pending = 0x22;
    CHECK(cok_effects_remove(&game.effects, t, e, 0x4c) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 300 && game.effects.rolls.pending == 0x22);
    uc_end();
}

/* 0x4f with fire and magic (type 9) heals by the word sum, capped at the maximum (a byte), "Is Healed." (row 10). Type 1 alone
 * does not heal: the damage is only cancelled. The word sum (10 + 300 at 255: 255; a byte sum would be 54) and the cap are
 * tested. Mutants: heal on type 1 alone; a byte sum. */
static void test_golem_heal(void)
{
    static const struct { uint8_t hp, max, type; int16_t amount; uint8_t want; } cases[] = {
        {50, 80, 9, 30, 80}, {70, 80, 9, 30, 80}, {40, 80, 9, 30, 70}, {40, 80, 9, 300, 80},
        {10, 255, 9, 300, 255}, {200, 250, 9, 100, 250}, {40, 80, 0x0d, 30, 70},
    };
    cok_character *a, *t;
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        duel(&a, &t);
        golem_add(t, 0x4f);
        set_hit_points(t, cases[k].hp, cases[k].max);
        set_rolls(cases[k].amount, cases[k].type, 10);
        CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
        CHECK(hit_points_of(t) == cases[k].want && game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0);
        CHECK(LOGGED("Is Healed."));
    }
    duel(&a, &t);
    golem_add(t, 0x4f);
    set_hit_points(t, 40, 80);
    set_rolls(30, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(hit_points_of(t) == 40 && game.effects.rolls.amount16 == 0 && !LOGGED("Is Healed."));
    uc_end();
}

/* 0x4f with electricity (4): 0x2a added raw (3 minutes, value 0xff, flag 0; no save), "is Slowed",
 * the damage cancelled and the hit points kept. Fire without magic (5) slows too; 0x0d heals and does not slow (the else). */
static void test_golem_slow(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    golem_add(t, 0x4f);
    set_hit_points(t, 50, 80);
    set_rolls(30, 4, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    const cok_effect *s = cok_character_find_effect(t, 0x2a);
    CHECK(s != NULL && s->duration == 3 && s->value == 0xff && !s->on_remove);
    CHECK(effects_of(t, 0x2a) == 1);
    CHECK(LOGGED("is Slowed") && !LOGGED("Is Healed.") && hit_points_of(t) == 50 && game.effects.rolls.amount16 == 0);
    uc_end();
    duel(&a, &t);
    golem_add(t, 0x4f);
    set_hit_points(t, 50, 80);
    set_rolls(30, 5, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(effects_of(t, 0x2a) == 1 && hit_points_of(t) == 50 && game.effects.rolls.amount16 == 0);
    uc_end();
    duel(&a, &t);
    golem_add(t, 0x4f);
    set_hit_points(t, 50, 80);
    set_rolls(30, 0x0d, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(effects_of(t, 0x2a) == 0 && hit_points_of(t) == 80 && LOGGED("Is Healed.") && !LOGGED("is Slowed"));
    uc_end();
}

/* Event 9 runs the same code, and its type is the stale one left by the last damage: a pending 0x2a is cancelled with the
 * damage (nothing else); a stale electricity type slows at event 9 as at 6. Mutant: the slow through event 9 kept out. */
static void test_golem_event9(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    golem_add(t, 0x4f);
    set_hit_points(t, 50, 80);
    set_rolls(30, 0, 10);
    game.effects.rolls.pending = 0x2a;
    CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.pending == 0);
    CHECK(effects_of(t, 0x2a) == 0 && hit_points_of(t) == 50 && !LOGGED("Is Healed.") && !LOGGED("is Slowed"));
    set_rolls(30, 4, 10);
    game.effects.rolls.pending = 0x6f;
    CHECK(cok_effects_dispatch(&game.effects, t, 9) && game.vm.status == COK_ECL_OK);
    CHECK(effects_of(t, 0x2a) == 1 && game.effects.rolls.amount16 == 0 && game.effects.rolls.pending == 0);
    uc_end();
}

/* 0x86 (the FIRE MINION's cold, event 6): the cold (2) doubles the damage word, as a word: 17 is 34, -7 is -14; fire (1) alone
 * is unchanged. Mutant: 0x86 on type 1. */
static void test_golem_cold_double(void)
{
    static const struct { int16_t amount; uint8_t type; int16_t want; } cases[] = {
        {17, 0x0a, 34}, {-7, 2, -14}, {17, 1, 17}, {17, 0, 17},
    };
    cok_character *a, *t;
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        duel(&a, &t);
        golem_add(t, 0x86);
        set_rolls(cases[k].amount, cases[k].type, 10);
        CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
    }
    uc_end();
}

/* 0x87 (the FIRE MINION's fire, event 6): fire with magic (9) adds the damage's low byte to the hit points as a byte (200 + 100
 * wraps to 44, under the maximum 250), capped at the maximum (100 + 100 at 150 is 150), "is healed"; fire alone (1) is
 * cancelled with no heal; no fire (2) keeps the damage. Mutants: a word add (44 becomes 300, capped at 250), no cap. */
static void test_golem_fire_fed(void)
{
    static const struct { uint8_t hp, max, type; int16_t amount; uint8_t want; int16_t kept; bool healed; } cases[] = {
        {200, 250, 9, 100, 44, 0, true},
        {100, 150, 9, 100, 150, 0, true},
        {40, 250, 9, 20, 60, 0, true},
        {40, 250, 1, 20, 40, 0, false},
        {40, 250, 2, 20, 40, 20, false},
    };
    cok_character *a, *t;
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        duel(&a, &t);
        golem_add(t, 0x87);
        set_hit_points(t, cases[k].hp, cases[k].max);
        set_rolls(cases[k].amount, cases[k].type, 10);
        CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
        CHECK(hit_points_of(t) == cases[k].want && game.effects.rolls.amount16 == cases[k].kept);
        CHECK(LOGGED("is healed") == cases[k].healed);
    }
    uc_end();
}

/* 0x70 (the fire shield, event 5, applied_only): an adjacent attacker (the selected record) takes double the damage (6 is 12)
 * as magic from Fire Shield (spell 0x55: "gets zapped"), and the holder keeps its 6; the damage type and the spell are
 * restored. At distance 2 nothing; 0 damage nothing; a negative damage is left doubled (the original's quirk); a removal
 * nothing. Mutants: distance above 2, the old damage at the attacker, not restored. */
static void test_golem_fire_shield(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    golem_add(t, 0x70);
    set_hit_points(a, 100, 100);
    game.vm.character = a->record;
    set_rolls(6, 1, 10);
    game.effects.rolls.spell = 0x12;
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gets zapped") && hit_points_of(a) == 88 && LOGGED("takes 12 points of damage from Magic"));
    CHECK(game.effects.rolls.amount16 == 6 && game.effects.rolls.amount == 6);
    CHECK(game.effects.rolls.damage_type == 1 && game.effects.rolls.spell == 0x12);
    uc_end();
    duel_at(&a, &t, 7, 5);
    golem_add(t, 0x70);
    set_hit_points(a, 100, 100);
    game.vm.character = a->record;
    set_rolls(6, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("gets zapped") && hit_points_of(a) == 100 && game.effects.rolls.amount16 == 6);
    uc_end();
    duel(&a, &t);
    golem_add(t, 0x70);
    set_hit_points(a, 100, 100);
    game.vm.character = a->record;
    set_rolls(0, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("gets zapped") && hit_points_of(a) == 100 && game.effects.rolls.amount16 == 0);
    uc_end();
    duel(&a, &t);
    golem_add(t, 0x70);
    set_hit_points(a, 100, 100);
    game.vm.character = a->record;
    set_rolls(-3, 1, 10);
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("gets zapped") && hit_points_of(a) == 100 && game.effects.rolls.amount16 == -6);
    uc_end();
    duel(&a, &t);
    cok_effect *e = cok_character_add_effect(t, 0x70, 0, 0xff, true);
    CHECK(e != NULL);
    set_hit_points(a, 100, 100);
    game.vm.character = a->record;
    set_rolls(6, 1, 10);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x70) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("gets zapped") && hit_points_of(a) == 100 && game.effects.rolls.amount16 == 6);
    uc_end();
    /* The zap is spell 0x55 (level 4) of type 8 while the attacker's event 6 runs: an attacker holding the minor globe 0x39 (a
     * spell of level 4 or below with the magic bit, cancelled) takes nothing; the spell (0) and the type (1) are restored.
     * Mutants: the zap's type or spell not set. */
    duel(&a, &t);
    golem_add(t, 0x70);
    golem_add(a, 0x39);
    set_hit_points(a, 100, 100);
    game.vm.character = a->record;
    set_rolls(6, 1, 10);
    game.effects.rolls.spell = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gets zapped") && hit_points_of(a) == 100 && !LOGGED("of damage"));
    CHECK(game.effects.rolls.amount16 == 6 && game.effects.rolls.damage_type == 1 && game.effects.rolls.spell == 0);
    uc_end();
    /* A monster attacker (the acting record not in the party: golem_attacker finds it among the combatants) is zapped too:
     * the holder is a (the party's first), the attacker t, outside the party's count while the event runs. Mutant: the
     * attacker by selected_member (the party only). */
    duel(&a, &t);
    golem_add(a, 0x70);
    set_hit_points(t, 100, 100);
    game.vm.character = t->record;
    set_rolls(6, 1, 10);
    game.party.count = 1;
    bool ran = cok_effects_dispatch(&game.effects, a, 5);
    game.party.count = 2;
    CHECK(ran && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gets zapped") && hit_points_of(t) == 88 && game.effects.rolls.amount16 == 6);
    uc_end();
}

/* 0x85 (the FIRE MINION's burst, run directly: no event list holds it): queen_burst, then each combatant round the holder but
 * itself (the first listed) takes 1d6 of fire, counted as one die (rolls.dice 1). A lone holder takes nothing. Mutant: the
 * burst from the first listed (the holder too). */
static void test_golem_minion_burst(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    set_hit_points(a, 100, 100);
    set_hit_points(t, 100, 100);
    cok_character *b = record('B', 0, 0), *c = record('C', 0, 0), *d = record('D', 0, 0);
    place(b, 6, 6);
    place(c, 7, 4);
    place(d, 9, 9);
    cok_character *all[] = {b, c, d};
    for (size_t i = 0; i < sizeof all / sizeof *all; ++i) {
        cok_field_set8(R->character, all[i]->record, COK_FIELD_ACTIVE, 1);
        set_hit_points(all[i], 100, 100);
    }
    cok_effect *n = cok_character_add_effect(t, 0x85, 0, 0xff, false);
    CHECK(n != NULL);
    game.vm.seed = 1;
    CHECK(cok_effects_run(&game.effects, t, 0x85, n) && game.vm.status == COK_ECL_OK);
    CHECK(count_of("of damage") == 3 && game.effects.rolls.dice == 1);
    CHECK(hit_points_of(t) == 100 && hit_points_of(d) == 100);
    CHECK(hit_points_of(a) < 100 && hit_points_of(b) < 100 && hit_points_of(c) < 100);
    CHECK(hit_points_of(a) >= 94 && hit_points_of(b) >= 94 && hit_points_of(c) >= 94);
    battle_clear();
    t = record('M', 1, 0);
    place(t, 6, 5);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    set_hit_points(t, 100, 100);
    n = cok_character_add_effect(t, 0x85, 0, 0xff, false);
    log_text[0] = '\0';
    CHECK(n != NULL && cok_effects_run(&game.effects, t, 0x85, n) && game.vm.status == COK_ECL_OK);
    CHECK(count_of("of damage") == 0 && hit_points_of(t) == 100);
    battle_clear();
}

/* part 37b: the spiders' poison (78e4:0e7d for 0x40 and 78e4:129a for 0x56, both on 7e76:05b9) and the UMBER HULK's gaze
 * (78e4:0f6b, 0x46). The statics are spiders_ named (sibling sub-parts). */

/* A holder a whose target t (saving throw of type 0 at 11) holds id: the bite's set-up, in a battle. */
static void spiders_bite_duel(cok_character **a, cok_character **t, uint8_t id)
{
    duel(a, t);
    game.vm.mode = 5;
    (*a)->combat->target = (*t)->record;
    cok_field_set8_at(R->character, (*t)->record, COK_FIELD_SAVING_THROW, 0, 11);
    CHECK(cok_character_add_effect(*a, id, 0, 0, false) != NULL);
    b_reset();
}

/* 7e76:05b9 through 78e4:129a (0x56, bonus -2) and 78e4:0e7d (0x40, bonus 0), on event 2 or 3: the target's save of type 0
 * with the bonus (148f:1886; save_roll is the save bonus plus the d20 plus the bonus), a failed save adds 0x37 (0, 0xff,
 * flag 0) and "is POISONED", and the target holding 0x37 is killed (status 6, inactive); a made one is "is Unaffected".
 * A target holding 0x92 adds its value to the bonus of 0x40 (0 for 0x56, a negative bonus becoming 0). A removal does
 * nothing; a holder with no combat record does nothing; a NULL target is undefined. Mutants: 0x56's bonus 0; 0x92's
 * value added to a negative bonus; the save type 4; no kill; the kill without 0x37; 0x40 applied on removal. */
static void test_spiders_bite(void)
{
    const cok_character_layout *L = R->character;
    cok_character *a, *t;
    /* 0x56, a d20 of 12 against 11 less 2: failed. Poisoned and killed. */
    spiders_bite_duel(&a, &t, 0x56);
    uint8_t sb = (uint8_t)cok_field_s8(L, t->record, COK_FIELD_SAVE_BONUS);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    uint32_t seed = game.vm.seed;
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_type == 0 && game.effects.rolls.save_roll == (uint8_t)(sb + 12 - 2));
    CHECK(game.effects.rolls.target == t->record && LOGGED("is POISONED") && !LOGGED("is Unaffected"));
    CHECK(cok_field_u8(L, t->record, COK_FIELD_STATUS) == 6 && cok_field_u8(L, t->record, COK_FIELD_ACTIVE) == 0);
    CHECK(seed != game.vm.seed && LOGGED("is killed"));
    cok_effect *poisoned = cok_character_find_effect(t, 0x37); /* kept by the kill: 0 minutes, value 0xff, flag 0 */
    CHECK(poisoned != NULL && poisoned->duration == 0 && poisoned->value == 0xff && !poisoned->on_remove);
    battle_clear();

    /* The same d20 for 0x40 (bonus 0): 12 against 11 is made. "is Unaffected", no 0x37, no kill. */
    spiders_bite_duel(&a, &t, 0x40);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll == (uint8_t)(sb + 12) && LOGGED("is Unaffected") && !LOGGED("is POISONED"));
    CHECK(cok_character_find_effect(t, 0x37) == NULL && cok_field_u8(L, t->record, COK_FIELD_ACTIVE) == 1);
    battle_clear();

    /* The same made save at speed 0 and 4: the save's d20 and the "is Unaffected" wait, and at speed 4 the pause (1a62:0949,
     * one draw unless var 0x12 is 0) after the add. Mutant: no pause. */
    for (int speed = 0; speed < 5; speed += 4) {
        spiders_bite_duel(&a, &t, 0x40);
        cok_ecl_set_var(&game.vm, COK_VAR_SPEED, (uint16_t)speed);
        game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
        seed = game.vm.seed;
        CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK && LOGGED("is Unaffected"));
        CHECK(game.vm.seed == after_draws(seed, speed != 0 ? 3 : 2, 20));
        cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
        battle_clear();
    }

    /* 0x40 failed (a d20 of 1): poisoned and killed (the kill is on the 0x37 just added). */
    spiders_bite_duel(&a, &t, 0x40);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is POISONED") && cok_field_u8(L, t->record, COK_FIELD_STATUS) == 6);
    battle_clear();

    /* A target holding 0x92 (value 3): 0x56's bonus is 0 (the negative bonus becomes 0), 0x40's 0 + 3. The d20 of 12
     * made in both; the save rolls show the bonuses. */
    spiders_bite_duel(&a, &t, 0x56);
    CHECK(cok_character_add_effect(t, 0x92, 0, 3, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.effects.rolls.save_roll == (uint8_t)(sb + 12));
    CHECK(LOGGED("is Unaffected"));
    battle_clear();
    spiders_bite_duel(&a, &t, 0x40);
    CHECK(cok_character_add_effect(t, 0x92, 0, 3, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.effects.rolls.save_roll == (uint8_t)(sb + 12 + 3));
    battle_clear();

    /* Removed: nothing, no draw, no text. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_effect *e = cok_character_add_effect(a, 0x40, 1, 0, true);
    CHECK(e != NULL);
    uint32_t keep = game.vm.seed = 5;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x40) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == keep && !LOGGED("POISONED") && !LOGGED("Unaffected"));
    battle_clear();

    /* No combat record (the block NULL): nothing, no draw. */
    duel(&a, &t);
    game.vm.mode = 5;
    cok_combat_record *block = a->combat;
    a->combat = NULL;
    cok_effect *bite = cok_character_add_effect(a, 0x40, 0, 0, false);
    CHECK(bite != NULL);
    game.vm.seed = keep = 9;
    b_reset();
    /* The handler alone: event 3's list now holds 0xd4, which reads the combat record through NULL (undefined). */
    CHECK(cok_effects_run(&game.effects, a, 0x40, bite) && game.vm.status == COK_ECL_OK && game.vm.seed == keep);
    a->combat = block;
    battle_clear();

    /* A NULL target: the 1734 read of its effects is undefined (cited). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = NULL;
    CHECK(cok_character_add_effect(a, 0x56, 0, 0, false) != NULL);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "7e76:05b9") != NULL);
    battle_clear();
}

/* 0x40 on event 3 only (the second slot's blows, 148f:0512); 0x56 on both 2 and 3. A d20 of 1 fails the save, so a run that
 * reaches the bite draws. Mutant: 0x40 on event 2 (the list). */
static void test_spiders_events(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(a, 0x40, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    uint32_t seed = game.vm.seed;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == seed && !LOGGED("POISONED"));
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed != seed && LOGGED("POISONED"));
    battle_clear();

    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(a, 0x56, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 1, 1});
    seed = game.vm.seed;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK && game.vm.seed != seed);
    CHECK(LOGGED("POISONED"));
    battle_clear();
}

/* The UMBER HULK's gaze (0x46, ev 0x0e): the holder h (a monster, side 1) and the victim v (side 0) at vx, vy, with the
 * holder in its own cell at 5, 5. The holder's node is *node. */
static cok_character *hulk, *victim;

static void hulk_set(int8_t vx, int8_t vy, cok_effect **node)
{
    const cok_character_layout *L = R->character;
    battle_clear();
    hulk = record('H', 1, 0);
    victim = record('V', 0, 0);
    place(hulk, 5, 5);
    place(victim, vx, vy);
    cok_field_set8(L, hulk->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, victim->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, hulk->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(L, victim->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(L, victim->record, COK_FIELD_HIT_POINTS, 30);
    cok_field_set8(L, victim->record, COK_FIELD_MAX_HIT_POINTS, 30);
    cok_field_set8_at(L, victim->record, COK_FIELD_SAVING_THROW, 4, 11);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, ICON_SLOT));
    game.vm.mode = 5;
    game.vm.character = hulk->record;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    game.effects.rolls.round = 0;
    game.effects.rolls.images = 0;
    game.effects.rolls.damage_type = 0;
    game.effects.rolls.amount16 = 0;
    game.effects.rolls.pending = 0;
    hulk->combat->initiative = 5;
    *node = cok_character_add_effect(hulk, 0x46, 0, 0, false);
    CHECK(*node != NULL);
}

/* The aim alone (queen_targets for Poison, as the gaze runs it first): done, and the seed after it. */
static bool hulk_aim(uint32_t seed, uint32_t *after)
{
    bool done = false;
    game.vm.seed = seed;
    CHECK(queen_targets(&game, hulk, 0x44, true, &done));
    *after = game.vm.seed;
    return done;
}

/* The first seed (from 1) at which the hulk's aim is done on the victim and the save's outcome is made (or failed, as
 * wanted): the seed then holds the aim's draws, the save's d20, and so on. */
static uint32_t hulk_seed(int8_t vx, int8_t vy, bool made)
{
    for (uint32_t s = 1; s <= 2000; ++s) {
        cok_effect *n;
        hulk_set(vx, vy, &n);
        uint32_t after;
        if (!hulk_aim(s, &after) || game.spell_targets[1] != victim) continue;
        hulk_set(vx, vy, &n);
        game.vm.seed = s;
        CHECK(cok_effects_dispatch(&game.effects, hulk, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("gazes...") && game.effects.rolls.save_made == made) return s;
    }
    CHECK(!"no seed in 1..2000 gives the gaze's victim with that save");
    return 0;
}

/* 78e4:0f6b (0x46, ev 0x0e; applied_only): a victim at distance 1 is gazed at: "gazes..." (no wait), the type 0x10 left in
 * DS:bebd, the save of type 4 (bonus 0), then if failed 1d10 + 2 minutes of 0x23 with the holder's byte at +0x66 (1) and
 * flag 1, "stares blankly". The order of the draws: the aim, the save's d20, the d10. A made save: no 0x23, no d10. A
 * (The victim at distance 2 is not reached: see the note in the body.) A victim holding 0x7e: its save rolls 20 (made), no 0x23. A removal: nothing.
 * Mutants: the damage type not left; 0x23's value 0xff and flag 0; no 0x7e test; the d10 before the save. */
static void test_spiders_gaze(void)
{
    cok_effect *n;
    /* The draws of the gaze after its aim (this aim draws none): three before the save (the missile's), the save's d20, the
     * 1d10 after it (the minutes), then four for the 0x23's text and flash (the shared add's). */
    uint32_t s = hulk_seed(4, 5, false), after = 0;
    hulk_set(4, 5, &n);
    CHECK(hulk_aim(s, &after));
    uint32_t want = after;
    for (unsigned j = 0; j < 3; ++j) (void)cok_dice(&want, 1, 20);
    (void)cok_dice(&want, 1, 20);
    uint8_t d10 = cok_dice(&want, 1, 10);
    for (unsigned j = 0; j < 4; ++j) (void)cok_dice(&want, 1, 20);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, hulk, 0x0e) && game.vm.status == COK_ECL_OK);
    cok_effect *confused = cok_character_find_effect(victim, 0x23);
    CHECK(LOGGED("gazes...") && LOGGED("stares blankly"));
    CHECK(game.effects.rolls.damage_type == 0x10 && game.effects.rolls.save_type == 4 && game.effects.rolls.save_made == 0);
    CHECK(confused != NULL && confused->duration == d10 + 2 && confused->value == 1 && confused->on_remove);
    CHECK(game.vm.seed == want);
    battle_clear();

    /* A made save: no 0x23 and no 1d10: the seed is the aim's, the missile's and the save's draws only. */
    s = hulk_seed(4, 5, true);
    hulk_set(4, 5, &n);
    CHECK(hulk_aim(s, &after));
    want = after;
    for (unsigned j = 0; j < 4; ++j) (void)cok_dice(&want, 1, 20);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, hulk, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gazes...") && !LOGGED("stares blankly") && cok_character_find_effect(victim, 0x23) == NULL);
    CHECK(game.vm.seed == want);
    battle_clear();

    /* The distance 2 test is not here: the aim (queen_targets for 0x44) picks no victim two squares off (300 seeds, along a
     * row and a diagonal), so the gaze's distance test (51c2:0b26, below 2) is not reached through the aim. */
    /* A victim holding 0x7e: its save rolls 20 (0x7e's handler, the type 0x10 left), which a saving throw of 25 fails, so
     * only 0x7e's immunity keeps the 0x23 off: no d10, "gazes..." said, the save's draws only. */
    s = hulk_seed(4, 5, false);
    hulk_set(4, 5, &n);
    cok_field_set8_at(R->character, victim->record, COK_FIELD_SAVING_THROW, 4, 25);
    CHECK(cok_character_add_effect(victim, 0x7e, 0, 0, false) != NULL);
    CHECK(hulk_aim(s, &after));
    want = after;
    for (unsigned j = 0; j < 4; ++j) (void)cok_dice(&want, 1, 20);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, hulk, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gazes...") && !LOGGED("stares blankly") && cok_character_find_effect(victim, 0x23) == NULL);
    CHECK(game.effects.rolls.save_roll == 20 && game.effects.rolls.save_made == 0 && game.vm.seed == want);
    battle_clear();

    /* Removed: nothing, no draw. */
    hulk_set(4, 5, &n);
    cok_effect *e = cok_character_add_effect(hulk, 0x46, 1, 0, true);
    CHECK(e != NULL);
    game.vm.seed = 5;
    uint32_t keep = game.vm.seed;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, hulk, e, 0x46) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == keep && !LOGGED("gazes"));
    battle_clear();
}

/* part 37c: the SHAMBLING MOUND's and the GIANT SQUID's engulf (0xb0, 0xd0), the mound's damage (0xad, 0xae, 0xaf), the
 * smother (0xb1), held fast (0xb2) and the squeeze (0xb3). duel's a holds the effects and t (the second combatant, index 2)
 * is the target. */

/* The first spell id whose save kind word (+0x0a) is 0 (kind false) or not 0 (kind true); 0 if none. */
static uint8_t engulf_spell(bool kind)
{
    for (unsigned id = 1; id < 0x8d; ++id)
        if ((queen_spell_word(&game, id, 0x0a) != 0) == kind) return (uint8_t)id;
    return 0;
}

/* a's saving throw of type 4: made on any roll above 1 (0), failed on any roll (0xff). */
static void engulf_saves(cok_character *a, bool made)
{
    cok_field_set8_at(R->character, a->record, COK_FIELD_SAVING_THROW, 4, made ? 0 : 0xff);
}

/* a holds id only, t nothing, t active and its movement 9, the blow's hits[0] hits, the seed 1234, the log clear. */
static void engulf_reset(cok_character *a, cok_character *t, uint8_t id, uint8_t hits)
{
    b_strip(a);
    b_strip(t);
    CHECK(cok_character_add_effect(a, id, 0, 0, false) != NULL);
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    t->combat->movement = 9;
    game.effects.rolls.hits[0] = hits;
    game.vm.seed = 1234;
    b_reset();
}

/* 78e4:3842, 386c and 38c4 (the mound's damage): lightning cancels the damage and its pending effect, a d8 unused and +8
 * hit points past the maximum; fire or cold (events 5 and 6) halve the damage, or take it to 0 on a made save of a spell
 * with a save kind (0xae's); signed (0xaf, idiv); type 0 does nothing. */
static void test_engulf_mound_damage(void)
{
    cok_character *a, *t;
    const cok_character_layout *L = R->character;
    uint32_t seed;
    duel(&a, &t);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(a, 0xad, 0, 0, false) != NULL);
    cok_field_set8(L, a->record, COK_FIELD_MAX_HIT_POINTS, 12);
    cok_field_set8(L, a->record, COK_FIELD_HIT_POINTS, 10);
    set_rolls(20, 4, 0);
    game.effects.rolls.pending = 0x23;
    seed = game.vm.seed = 77;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && game.effects.rolls.pending == 0);
    CHECK(cok_field_u8(L, a->record, COK_FIELD_HIT_POINTS) == 18);
    CHECK(game.vm.seed == after_draws(seed, 1, 8));
    /* Fire (type 1) on the same node: nothing, no draw. */
    set_rolls(20, 1, 0);
    game.effects.rolls.pending = 0x23;
    seed = game.vm.seed;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 20 && game.effects.rolls.pending == 0x23);
    CHECK(cok_field_u8(L, a->record, COK_FIELD_HIT_POINTS) == 18 && game.vm.seed == seed);

    /* 0xae: a made save (type 4, a roll above 1) of a spell with a save kind takes fire or cold to 0 (one draw). */
    uint8_t kind = engulf_spell(true), plain = engulf_spell(false);
    CHECK(kind != 0 && plain != 0);
    duel(&a, &t);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(a, 0xae, 0, 0, false) != NULL);
    game.effects.rolls.spell = kind;
    engulf_saves(a, true);
    set_rolls(21, 2, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 20});
    seed = game.vm.seed;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.vm.seed == after_draws(seed, 1, 20));
    /* A made save of a spell with no save kind halves it (21 to 10, signed). */
    game.effects.rolls.spell = plain;
    set_rolls(21, 2, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 2, 20});
    seed = game.vm.seed;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 10 && game.vm.seed == after_draws(seed, 1, 20));
    /* A failed save halves it, whatever the spell. */
    game.effects.rolls.spell = kind;
    engulf_saves(a, false);
    set_rolls(-21, 2, 0);
    seed = game.vm.seed;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 5) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == -10 && game.vm.seed == after_draws(seed, 1, 20));
    /* Type 0 (neither fire nor cold) and 4 (electricity): nothing, no draw. */
    for (uint8_t type = 0; type <= 4; type += 4) {
        set_rolls(21, type, 0);
        seed = game.vm.seed;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, 6) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == 21 && game.vm.seed == seed);
    }

    /* 0xaf (event 5): the damage halved as a signed word: -7 to -3, 9 to 4. */
    duel(&a, &t);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(a, 0xaf, 0, 0, false) != NULL);
    set_rolls(-7, 1, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 5) && game.vm.status == COK_ECL_OK && game.effects.rolls.amount16 == -3);
    set_rolls(9, 1, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 5) && game.vm.status == COK_ECL_OK && game.effects.rolls.amount16 == 4);
    battle_clear();
}

/* 78e4:38d5 (0xb0, the SHAMBLING MOUND): with the blow that hit in slot 1 at 2 (rolls.hits[0]), the target t active and
 * holding neither 0xb2, 0xb1 nor 0x96, t is said "engulfs M" (row 12, waited; one draw), gets 0xb2 with value 2 (its
 * combatant index, flag 0) run at once (its movement 0), 0xb1 with 2d4 (flag 0), and the holder 0xb3 with value 2 (flag 1).
 * Any other hits, a t held or inactive: nothing, no draw. A NULL block or target is read through NULL: undefined. */
static void test_engulf_mound(void)
{
    cok_character *a, *t;
    const cok_character_layout *L = R->character;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_combat_index(&game.combat, t->record) == 2);
    engulf_reset(a, t, 0xb0, 2);
    uint32_t want = 1234;
    cok_tp_random(&want, 1000); /* the say's wait, before the effects */
    want = after_draws(want, 2, 4);
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    cok_effect *x = cok_character_find_effect(t, 0xb2), *y = cok_character_find_effect(t, 0xb1);
    cok_effect *z = cok_character_find_effect(a, 0xb3);
    CHECK(LOGGED("engulfs M"));
    CHECK(x != NULL && x->value == 2 && !x->on_remove && x->duration == 0);
    CHECK(y != NULL && y->value >= 2 && y->value <= 8 && !y->on_remove);
    CHECK(z != NULL && z->value == 2 && z->on_remove);
    CHECK(t->combat->movement == 0);
    CHECK(game.vm.seed == want);

    /* Any other hits (1, 3): nothing. */
    uint32_t seed;
    for (uint8_t hits = 1; hits <= 3; hits += 2) {
        engulf_reset(a, t, 0xb0, hits);
        seed = game.vm.seed;
        CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
        CHECK(effects_of(t, 0xb2) == 0 && effects_of(t, 0xb1) == 0 && effects_of(a, 0xb3) == 0);
        CHECK(!LOGGED("engulfs") && game.vm.seed == seed && t->combat->movement == 9);
    }

    /* t holds 0xb2, 0xb1 or 0x96: nothing, no draw. */
    static const uint8_t held[] = {0xb2, 0xb1, 0x96};
    for (unsigned k = 0; k < 3; ++k) {
        engulf_reset(a, t, 0xb0, 2);
        CHECK(cok_character_add_effect(t, held[k], 0, 0, false) != NULL);
        seed = game.vm.seed;
        CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
        CHECK(effects_of(a, 0xb3) == 0 && !LOGGED("engulfs") && game.vm.seed == seed);
    }

    /* t inactive: nothing, no draw. */
    engulf_reset(a, t, 0xb0, 2);
    cok_field_set8(L, t->record, COK_FIELD_ACTIVE, 0);
    seed = game.vm.seed;
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(effects_of(a, 0xb3) == 0 && !LOGGED("engulfs") && game.vm.seed == seed);
    cok_field_set8(L, t->record, COK_FIELD_ACTIVE, 1);

    /* No combat block, or no target: read through NULL, undefined (cited). */
    engulf_reset(a, t, 0xb0, 2);
    cok_combat_record *saved = a->combat;
    a->combat = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:38d5") != NULL);
    a->combat = saved;
    engulf_reset(a, t, 0xb0, 2);
    a->combat->target = NULL;
    game.vm.status = COK_ECL_OK;
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:38d5") != NULL);
    a->combat->target = t->record;
    b_strip(a);
    b_strip(t);
    battle_clear();
}

/* 78e4:4a8d (0xd0, the GIANT SQUID): a d10 first, and 5 or more is nothing (one draw, no more); 4 or less goes on as the
 * mound's engulf, "constricts M" (value 1). */
static void test_engulf_squid(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    engulf_reset(a, t, 0xd0, 2);
    game.vm.seed = seed_for_dice(1, 10, 5);
    uint32_t seed = game.vm.seed;
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("constricts") && game.vm.seed == after_draws(seed, 1, 10));
    CHECK(effects_of(t, 0xb2) == 0 && effects_of(a, 0xb3) == 0 && t->combat->movement == 9);
    engulf_reset(a, t, 0xd0, 2);
    game.vm.seed = seed_for_dice(1, 10, 4);
    uint32_t want = game.vm.seed;
    want = after_draws(want, 1, 10);
    cok_tp_random(&want, 1000);
    want = after_draws(want, 2, 4);
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("constricts M") && !LOGGED("engulfs"));
    CHECK(effects_of(t, 0xb2) == 1 && effects_of(t, 0xb1) == 1 && effects_of(a, 0xb3) == 1);
    CHECK(t->combat->movement == 0 && game.vm.seed == want);
    b_strip(a);
    b_strip(t);
    battle_clear();
}

/* 78e4:3a1f (0xb1, the smother; event 0x0f): its value counts down, 2 to 1 to 0, and at 0 the holder "Suffocates"
 * (status 6, 148f:00d4). */
static void test_engulf_smother(void)
{
    cok_character *a, *t;
    const cok_character_layout *L = R->character;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(t, 0xb1, 0, 2, false) != NULL);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0xb1)->value == 1 && !LOGGED("Suffocates"));
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0xb1)->value == 0 && !LOGGED("Suffocates"));
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("Suffocates") && cok_field_u8(L, t->record, COK_FIELD_STATUS) == 6);
    battle_clear();
}

/* 7e76:0dc6 (0xb2, held fast; event 0x12): the holder's block's movement left is 0 and rolls.rate stays (its clear is never
 * run: DS:b7f5 is never set). With no block nothing. */
static void test_engulf_held(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->movement = 6;
    CHECK(cok_character_add_effect(a, 0xb2, 0, 0, false) != NULL);
    game.effects.rolls.rate = 7;
    b_reset();
    uint32_t seed = game.vm.seed;
    CHECK(cok_effects_dispatch(&game.effects, a, 0x12) && game.vm.status == COK_ECL_OK);
    CHECK(a->combat->movement == 0 && game.effects.rolls.rate == 7 && game.vm.seed == seed);
    cok_combat_record *saved = a->combat;
    a->combat = NULL;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 0x12) && game.vm.status == COK_ECL_OK);
    a->combat = saved;
    b_strip(a);
    battle_clear();
}

/* Set up the squeeze: a holds 0xb3 with value (t's combatant index, 2) and flag 1, t holds 0xb2 and 0xb1, the activity
 * given, the holder's turn under way (initiative 5, spell 0x55, movement 3) and the seed 4321. */
static void engulf_squeeze_reset(cok_character *a, cok_character *t, bool holder, bool target)
{
    const cok_character_layout *L = R->character;
    b_strip(a);
    b_strip(t);
    CHECK(cok_character_add_effect(a, 0xb3, 0, cok_combat_index(&game.combat, t->record), true) != NULL);
    CHECK(cok_character_add_effect(t, 0xb2, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(t, 0xb1, 0, 3, false) != NULL);
    cok_field_set8(L, a->record, COK_FIELD_ACTIVE, holder);
    cok_field_set8(L, t->record, COK_FIELD_ACTIVE, target);
    a->combat->initiative = 5;
    a->combat->spell = 0x55;
    a->combat->movement = 3;
    t->combat->movement = 0;
    game.vm.character = a->record;
    game.effects.rolls.target = NULL;
    game.vm.seed = 4321;
    b_reset();
}

/* 78e4:3a4d (0xb3, the squeeze; events 0x0e and 0x0d, and its flag-1 removal): both active on the holder's turn: one attack
 * on the target (the turn ended, the target kept with 0xb2 and 0xb1); a target down: 0xb3 removed (its release run first),
 * t's 0xb2 and 0xb1 off, its movement again (base 12, hostile: 24); a target down before, or the holder down, the release:
 * 0xb2 and 0xb1 off t, its movement again and 0xb3 removed; a removal with the holder active: the release, and 0xb3 left to
 * the removal; no combatant at its index: removed with flag 0, undefined with flag 1 (the removal runs it again). */






static void test_engulf_squeeze(void)
{
    cok_character *a, *t;
    const cok_character_layout *L = R->character;
    duel(&a, &t);
    game.vm.mode = 5;
    cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 40);
    cok_field_set8(L, t->record, COK_FIELD_BASE_MOVEMENT, 12);
    a->combat->target = t->record;
    /* Both active: the attack, the turn ended, nothing removed. */
    engulf_squeeze_reset(a, t, true, true);
    uint32_t seed = game.vm.seed;
    CHECK(cok_effects_dispatch(&game.effects, a, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.target == t->record && game.vm.seed != seed);
    CHECK(LOGGED("M (from behind)")); /* the attack is from behind (the squeeze's 1) */
    CHECK(breath_turn_ended(a));
    CHECK(effects_of(a, 0xb3) == 1 && effects_of(t, 0xb2) == 1 && effects_of(t, 0xb1) == 1);
    /* The target dropped by the squeeze's first blow (13 hit points; the thac0 0xff hits from behind; seed 17's first blow
     * is 16, past 1d4, 1d8 and 2d6: slot 1's dice are 2d8): the second blow is not swung, so the strike leaves the turn going
     * (slot 1's attacks left 1, slot 2's 0 though it held 1) and only the squeeze's own 51c2:0c11 ends it; then 0xb3 off the
     * holder (its release first), 0xb2 and 0xb1 off t (3b5c-3ba6). */
    engulf_squeeze_reset(a, t, true, true);
    cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 13);
    cok_field_set8(L, a->record, COK_FIELD_THAC0, 0xff);
    cok_field_set8_at(L, a->record, COK_FIELD_ATTACKS_LEFT, 2, 1);
    game.vm.seed = 17;
    CHECK(cok_effects_dispatch(&game.effects, a, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("M (from behind) Hitting for 16 points") && cok_field_u8(L, t->record, COK_FIELD_ACTIVE) == 0);
    CHECK(cok_field_u8_at(L, a->record, COK_FIELD_ATTACKS_LEFT, 1) == 1 &&
          cok_field_u8_at(L, a->record, COK_FIELD_ATTACKS_LEFT, 2) == 0);
    CHECK(breath_turn_ended(a));
    CHECK(effects_of(a, 0xb3) == 0 && effects_of(t, 0xb2) == 0 && effects_of(t, 0xb1) == 0);
    cok_field_set8(L, a->record, COK_FIELD_THAC0, 10);
    cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 40);
    cok_field_set8(L, t->record, COK_FIELD_STATUS, 0);
    /* The target down before: released, the movement 24, and 0xb3 removed. */
    engulf_squeeze_reset(a, t, true, false);
    CHECK(cok_effects_dispatch(&game.effects, a, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(effects_of(a, 0xb3) == 0 && effects_of(t, 0xb2) == 0 && effects_of(t, 0xb1) == 0);
    CHECK(t->combat->movement == 24 && game.vm.seed == 4321);
    /* The holder down (both events): released, 0xb3 removed. */
    engulf_squeeze_reset(a, t, false, true);
    CHECK(cok_effects_dispatch(&game.effects, a, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(effects_of(a, 0xb3) == 0 && effects_of(t, 0xb2) == 0 && effects_of(t, 0xb1) == 0 && t->combat->movement == 24);
    /* A removal with the holder active: released, 0xb3 left to the removal (the outer one unlinks it). */
    engulf_squeeze_reset(a, t, true, false);
    cok_effect *e = cok_character_find_effect(a, 0xb3);
    CHECK(cok_effects_remove(&game.effects, a, e, 0xb3) && game.vm.status == COK_ECL_OK);
    CHECK(effects_of(a, 0xb3) == 0 && effects_of(t, 0xb2) == 0 && effects_of(t, 0xb1) == 0 && t->combat->movement == 24);
    /* No combatant at the index, flag 0: removed. */
    engulf_squeeze_reset(a, t, true, true);
    e = cok_character_find_effect(a, 0xb3);
    e->value = 0;
    e->on_remove = false;
    CHECK(cok_effects_dispatch(&game.effects, a, 0x0e) && game.vm.status == COK_ECL_OK && effects_of(a, 0xb3) == 0);
    /* No combatant at the index, flag 1: the removal runs it again with the node linked: undefined (cited). */
    engulf_squeeze_reset(a, t, true, true);
    e = cok_character_find_effect(a, 0xb3);
    e->value = 0;
    CHECK(!cok_effects_dispatch(&game.effects, a, 0x0e) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "3af9") != NULL);
    b_strip(a);
    b_strip(t);
    game.vm.character = NULL;
    battle_clear();
}

/* part 37f: the GAS SPORE (dqk 78e4:3bda the burst 0xb6, 3d76 the touch 0xb8, 3e15 the disease 0xb9). The spore's holder is
 * s; its members and the other spores are records of the party, placed with the save of type 2 at 10. */
static cok_character *spore_member(char name, int8_t x, int8_t y, uint8_t hostile)
{
    const cok_character_layout *L = R->character;
    cok_character *c = record(name, hostile, 0);
    place(c, x, y);
    cok_field_set8(L, c->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, c->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8_at(L, c->record, COK_FIELD_SAVING_THROW, 2, 10);
    cok_field_set8(L, c->record, COK_FIELD_MAX_HIT_POINTS, 60);
    cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, 60);
    return c;
}

/* The spore s at 5, 5 (its 0xb6), a member m at 6, 5, a member n at 5, 3 and another spore t (0xb7) at 3, 5: the battle the
 * burst is run in. */
static void spore_fight(cok_character **s, cok_character **m, cok_character **n, cok_character **t)
{
    battle_clear();
    game.vm.mode = 5;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    *s = spore_member('S', 5, 5, 1);
    *m = spore_member('M', 6, 5, 0);
    *n = spore_member('N', 5, 3, 0);
    *t = spore_member('T', 3, 5, 1);
    CHECK(cok_character_add_effect(*s, 0xb6, 0, 0xff, false) != NULL);
    CHECK(cok_character_add_effect(*t, 0xb7, 0, 0xff, false) != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
}

enum { SPORE_BURST_DRAWS = 33 };

/* The burst's draws. For each listed from the second, a d20 (15 made, 5 failed for n: the seed is searched for those alone), then
 * 6d6 unless the listed holds 0xb7 (the free draws, any value). The totals are replayed from the seed for the expectations
 * (spore_total, spore_made, spore_who by listed order). */
static unsigned spore_total[12];
static bool spore_made[12], spore_hit[12];
static cok_character *spore_who[12];
static unsigned spore_count;

static void spore_draws(cok_character *n, uint32_t *seed, uint32_t *after)
{
    /* The draws in the burst's order: the waited "explodes." (one draw, before the list's saves), then each listed's d20, its 6d6
     * when it is not a spore's, and the waited damage text after its damage (four draws, measured). Only the d20s are constrained. */
    unsigned tr[3 * 60];
    unsigned draws = 0;
    spore_count = 0;
    cok_combat_list(&game.combat, R, 5, 5, 2, 0xff, 1);
    tr[3 * draws] = 6, tr[3 * draws + 1] = 1, tr[3 * draws + 2] = 6;
    ++draws;
    for (unsigned k = 2; k <= game.combat.listed_count; ++k) {
        cok_character *w = game.combat.combatant[game.combat.listed[k].index].character;
        unsigned roll = w == n ? 5 : 15;
        tr[3 * draws] = 20, tr[3 * draws + 1] = roll, tr[3 * draws + 2] = roll;
        ++draws;
        spore_who[spore_count] = w;
        spore_hit[spore_count] = cok_character_find_effect(w, 0xb7) == NULL;
        if (spore_hit[spore_count])
            for (unsigned d = 0; d < 10; ++d) { /* the 6d6, then the damage's text (four draws, measured) */
                tr[3 * draws] = 6, tr[3 * draws + 1] = 1, tr[3 * draws + 2] = 6;
                ++draws;
            }
        ++spore_count;
    }
    *seed = seed_from(draws, tr);
    /* The replay for the expectations, in the same order. */
    *after = *seed;
    unsigned done = 1;
    cok_dice(after, 1, 6);
    for (unsigned i = 0; i < spore_count; ++i) {
        spore_made[i] = cok_dice(after, 1, 20) == 15;
        spore_total[i] = 0;
        ++done;
        if (!spore_hit[i]) continue;
        for (unsigned d = 0; d < 6; ++d) spore_total[i] += cok_dice(after, 1, 6), ++done;
        for (unsigned d = 0; d < 4; ++d) cok_dice(after, 1, 6), ++done; /* the damage's waited text: four draws */
    }
    /* The rest is the kill's: the body's flashes and the pause. 33 draws in all from the seed (measured). */
    for (; done < SPORE_BURST_DRAWS; ++done) cok_dice(after, 1, 6);
}

/* The seed after n draws from seed (the burst's measured steps). */
static uint32_t spore_steps(uint32_t seed, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) cok_dice(&seed, 1, 6);
    return seed;
}

/* The hit points a listed member keeps after the burst: 60 less its damage (a made save halves the 6d6). */
static uint8_t spore_expect(const cok_character *w)
{
    for (unsigned i = 0; i < spore_count; ++i)
        if (spore_who[i] == w)
            return (uint8_t)(60 - (spore_made[i] ? spore_total[i] / 2 : spore_total[i]));
    return 60;
}

/* 78e4:3bda (0xb6; ev 0x0d, the holder's death). The spore s explodes: "explodes.", the list within 2 (s first), a save of type 2
 * for each of the others (n fails: its full 6d6, m and n's saves made: half; the other spore t has no damage, and its save is
 * drawn all the same), then s is inactive with status 6 and its body is drawn, and the pending lists run. A holder with 0xc2
 * (it has touched) does nothing: no say, no draw. Nobody near: the say only. Nine listed (eight others) fill the frame of
 * eight words; ten listed: undefined (the ninth word is 177e:1734's node pointer). Outside a battle: a stop. */
static void test_spore_burst(void)
{
    const cok_character_layout *L = R->character;
    cok_character *s, *m, *n, *t;
    /* The explosion: the draws, the damage (6d6 halved by a made save, 18 whole on a failed one), t at full hit points. */
    spore_fight(&s, &m, &n, &t);
    uint32_t seed, after;
    spore_draws(n, &seed, &after);
    CHECK(game.combat.listed_count == 4 && game.combat.combatant[game.combat.listed[1].index].character == s);
    game.vm.seed = seed;
    CHECK(cok_effects_dispatch(&game.effects, s, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("explodes.") && game.vm.seed == after && game.effects.rolls.dice == 6);
    CHECK(spore_count == 3);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == spore_expect(m));   /* made: half of the 6d6 */
    CHECK(cok_field_u8(L, n->record, COK_FIELD_HIT_POINTS) == spore_expect(n));   /* failed: the whole */
    CHECK(cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 60);                /* another spore: no damage */
    CHECK(cok_field_u8(L, s->record, COK_FIELD_ACTIVE) == 0 && cok_field_u8(L, s->record, COK_FIELD_STATUS) == 6);
    CHECK(game.combat.bodies == 1 && game.combat.body[0].character == s);
    CHECK(game.combat.throes_count[1] == 0);
    /* A holder with 0xc2 (it touched): nothing, no draw. */
    spore_fight(&s, &m, &n, &t);
    CHECK(cok_character_add_effect(s, 0xc2, 0, 0xff, true) != NULL);
    game.vm.seed = 7;
    CHECK(cok_effects_dispatch(&game.effects, s, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("explodes.") && game.vm.seed == 7 && cok_field_u8(L, s->record, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 60 && game.combat.bodies == 0);
    /* Nobody near (the list is the holder alone): the say only, then the death. */
    battle_clear();
    game.vm.mode = 5;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    s = spore_member('S', 5, 5, 1);
    CHECK(cok_character_add_effect(s, 0xb6, 0, 0xff, false) != NULL);
    m = spore_member('M', 15, 15, 0);
    game.vm.seed = 9;
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, s, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("explodes.") && game.vm.seed == spore_steps(9, 10) && cok_field_u8(L, s->record, COK_FIELD_STATUS) == 6);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 60);
    /* Nine listed: the frame of eight words is full, the burst runs (each of the eight takes its 6d6, under its 60). Ten
     * listed: the ninth word is 177e:1734's node pointer, overwritten before it is read: undefined, stopped (cited). */
    static const int8_t cells[9][2] = {{4, 4}, {5, 4}, {6, 4}, {4, 5}, {6, 5}, {4, 6}, {5, 6}, {6, 6}, {3, 5}};
    for (unsigned others = 8; others <= 9; ++others) {
        battle_clear();
        game.vm.mode = 5;
        cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
        s = spore_member('S', 5, 5, 1);
        CHECK(cok_character_add_effect(s, 0xb6, 0, 0xff, false) != NULL);
        cok_character *first = NULL;
        for (unsigned i = 0; i < others; ++i) {
            cok_character *w = spore_member((char)('A' + i), cells[i][0], cells[i][1], 0);
            if (i == 0) first = w;
        }
        game.vm.seed = 9;
        log_text[0] = '\0';
        bool ok = cok_effects_dispatch(&game.effects, s, 0x0d);
        if (others == 8) {
            CHECK(ok && game.vm.status == COK_ECL_OK && cok_field_u8(L, s->record, COK_FIELD_STATUS) == 6);
            CHECK(cok_field_u8(L, first->record, COK_FIELD_HIT_POINTS) < 60);
        } else {
            CHECK(!ok && game.vm.status == COK_ECL_UNDEFINED && game.combat.listed_count == 10);
            CHECK(strstr(game.effects.error, "copies more than 8 listed records") != NULL &&
                  game.vm.seed == spore_steps(9, 1));
        }
    }
    game.vm.status = COK_ECL_OK;
    game.effects.error[0] = '\0';
    /* Outside a battle: the list is the battle's, a stop (cited). */
    battle_clear();
    s = spore_member('S', 5, 5, 1);
    CHECK(cok_character_add_effect(s, 0xb6, 0, 0xff, false) != NULL);
    game.vm.mode = 0;
    CHECK(!cok_effects_dispatch(&game.effects, s, 0x0d) && game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(game.effects.error, "5d71:07d7") != NULL);
    game.vm.status = COK_ECL_OK;
    game.effects.error[0] = '\0';
    battle_clear();
}

/* 78e4:3d76 (0xb8; ev 2 and 3: the attacker after its blow). The target (the holder's combat record's, +0x40 then +0x0b) gets
 * disease 0xb9 (0x5a0 minutes, value 0xff, flag 1) and "is Diseased"; the holder gets 0xc2 (flag 1) and dies with no burst (its
 * 0xb6 says nothing). A target holding 0x4c (the OTYUGH's immunity): no 0xb9, no text, the spore still dies. No target: a stop. */
static void test_spore_touch(void)
{
    const cok_character_layout *L = R->character;
    for (int immune = 0; immune < 2; ++immune) {
        cok_character *a, *t;
        duel_at(&a, &t, 6, 5);
        game.vm.mode = 5;
        a->combat->target = t->record;
        CHECK(cok_character_add_effect(a, 0xb8, 0, 0, false) != NULL);
        CHECK(cok_character_add_effect(a, 0xb6, 0, 0xff, false) != NULL);
        if (immune) CHECK(cok_character_add_effect(t, 0x4c, 0, 0, false) != NULL);
        game.vm.seed = 9;
        log_text[0] = '\0';
        CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
        /* The death's nine flashes (the body) and, unless immune, the waited "is Diseased" (one draw) before them. */
        CHECK(game.vm.seed == spore_steps(9, immune ? 9 : 10) && !LOGGED("explodes."));
        cok_effect *d = cok_character_find_effect(t, 0xb9);
        if (immune) {
            CHECK(d == NULL && !LOGGED("is Diseased"));
        } else {
            CHECK(d != NULL && d->duration == 0x5a0 && d->value == 0xff && d->on_remove);
            CHECK(effects_of(t, 0xb9) == 1 && LOGGED("is Diseased"));
        }
        cok_effect *m = cok_character_find_effect(a, 0xc2);
        CHECK(m != NULL && m->duration == 0 && m->value == 0xff && m->on_remove);
        CHECK(cok_field_u8(L, a->record, COK_FIELD_STATUS) == 6 && cok_field_u8(L, a->record, COK_FIELD_ACTIVE) == 0);
        CHECK(cok_field_u8(L, t->record, COK_FIELD_ACTIVE) == 1);
        battle_clear();
    }
    /* No target: read through NULL, a stop. */
    cok_character *a, *t;
    duel_at(&a, &t, 6, 5);
    game.vm.mode = 5;
    a->combat->target = NULL;
    CHECK(cok_character_add_effect(a, 0xb8, 0, 0, false) != NULL);
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:3d76") != NULL);
    game.vm.status = COK_ECL_OK;
    game.effects.error[0] = '\0';
    battle_clear();
}

/* 78e4:3e15 (0xb9; on no event list: a flag-1 removal runs it). Removed with flag 1, the holder dies ("dies from disease"); with
 * flag 0, nothing; run not removing, nothing; Cure Disease (queen_cure, curing set): "is Cured", then the death (the measured
 * case). */
static void test_spore_disease(void)
{
    const cok_character_layout *L = R->character;
    cok_character *t;
    game.vm.mode = 5;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    /* flag 1, removed: the death. */
    battle_clear();
    game.vm.mode = 5;
    t = spore_member('D', 5, 5, 0);
    cok_effect *n = cok_character_add_effect(t, 0xb9, 0x5a0, 0xff, true);
    CHECK(n != NULL);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, n, 0xb9) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("dies from disease") && cok_field_u8(L, t->record, COK_FIELD_STATUS) == 6);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_ACTIVE) == 0 && cok_character_find_effect(t, 0xb9) == NULL);
    /* flag 0, removed: nothing. */
    battle_clear();
    game.vm.mode = 5;
    t = spore_member('D', 5, 5, 0);
    n = cok_character_add_effect(t, 0xb9, 0x5a0, 0xff, false);
    CHECK(n != NULL);
    log_text[0] = '\0';
    CHECK(cok_effects_remove(&game.effects, t, n, 0xb9) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("dies from disease") && cok_field_u8(L, t->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_ACTIVE) == 1);
    /* flag 1, run not removing (the handler's entry with removing false): nothing. */
    battle_clear();
    game.vm.mode = 5;
    t = spore_member('D', 5, 5, 0);
    n = cok_character_add_effect(t, 0xb9, 0x5a0, 0xff, true);
    CHECK(n != NULL && cok_effects_run(&game.effects, t, 0xb9, n) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("dies from disease") && cok_field_u8(L, t->record, COK_FIELD_STATUS) == 0);
    /* Cure Disease on its holder (curing set, as cure_disease sets it): "is Cured", then the death. */
    game.effects.rolls.curing = 1;
    bool cured = false;
    CHECK(queen_cure(&game, t, 0xb9, &cured) && cured && game.vm.status == COK_ECL_OK);
    game.effects.rolls.curing = 0;
    CHECK(LOGGED("is Cured") && LOGGED("dies from disease"));
    CHECK(strstr(log_text, "is Cured") < strstr(log_text, "dies from disease"));
    CHECK(cok_field_u8(L, t->record, COK_FIELD_STATUS) == 6 && cok_character_find_effect(t, 0xb9) == NULL);
    battle_clear();
}

/* part 37e: the FIRESHADOW's skin (0xc5, event 5), green touch (0xc9, event 4) and green fire (0xc4, its timer's removal). */

/* A duel with t at (tx, ty) holding id (flag on_remove), the selected member a, the damage word at amount. */
static void gf_duel(cok_character **a, cok_character **t, int8_t tx, int8_t ty, uint8_t id, bool on_remove, int16_t amount)
{
    game.vm.mode = 5;
    duel_at(a, t, tx, ty);
    CHECK(cok_character_add_effect(*t, id, 0, 0, on_remove) != NULL);
    game.vm.character = (*a)->record;
    set_rolls(amount, 0, 0);
}

/* How many nodes of id c holds. */
static unsigned gf_count(const cok_character *c, uint8_t id)
{
    unsigned n = 0;
    for (const cok_effect *e = c->effects; e != NULL; e = e->next)
        if (e->id == id) ++n;
    return n;
}

/* The first node of id c holds. */
static cok_effect *held_green(const cok_character *c)
{
    return cok_character_find_effect(c, 0xc4);
}

/* Unlinks and frees every node of id c without running its handler (0xc4's would burn). */
static void gf_drop(cok_character *c, uint8_t id)
{
    cok_effect **link = &c->effects;
    while (*link != NULL) {
        if ((*link)->id == id) {
            cok_effect *e = *link;
            *link = e->next;
            free(e);
        } else {
            link = &(*link)->next;
        }
    }
}

/* 78e4:4596 (0xc5; ev 5; no flag test): the holder's damage word is 0 from beside (distance 1) with no weapon readied, or one of
 * bonus 0; a bonus of 1 or 0xff (cursed) keeps it; two cells off keeps it whatever the weapon. Mutants: distance < 1 (the
 * far case cleared), bonus > 0 for the cursed weapon (0xff cleared), bonus 0 kept. */
static void test_greenfire_skin(void)
{
    enum { K = 3 }; /* an item type whose row is borrowed (restored at the end) */
    uint8_t row[16];
    memcpy(row, game.item_types.type[K], sizeof row);
    static const struct { uint8_t bonus; int8_t tx; bool weapon; int16_t want; } cases[] = {
        {0, 6, false, 0}, {0, 6, true, 0}, {1, 6, true, 9}, {0xff, 6, true, 9}, {0, 7, true, 9}, {1, 7, false, 9},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_character *a, *t;
        gf_duel(&a, &t, cases[k].tx, 5, 0xc5, false, 9);
        game.item_types.type[K][14] = 0; /* no ammunition */
        if (cases[k].weapon) uc_weapon(a, K, cases[k].bonus);
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
    }
    memcpy(game.item_types.type[K], row, sizeof row);
    uc_end();
}

/* 78e4:4873 (0xc9; ev 4; no flag test): a failed type 4 save (bonus 0, the throw 10: a roll of 9 fails, 12 is made) adds 0xc4 for
 * one minute, value 0, flag 1, and "is turning to green fire!" with damage; with damage 0 nothing is said; a target at 0 hit
 * points says "is engulfed in green fire!". A made save does nothing and draws once. A target holding 0xc4 gets no second node.
 * A NULL target (the holder's combat target) is undefined. Mutants: the save type 0, flag 0, the say without damage (damage 0
 * said), the say on the hit points' other side. */
static void test_greenfire_touch(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(a, 0xc9, 0, 0, false) != NULL);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 0);
    /* Made (12): nothing, one d20 drawn, nothing said, nothing added. */
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    set_rolls(9, 0, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && held_green(t) == NULL && !LOGGED("green fire"));
    /* Failed (9), damage 9: the node (one minute, value 0, flag 1), "is turning to green fire!". */
    game.vm.seed = seed_from(1, (const unsigned[]){20, 9, 9});
    set_rolls(9, 0, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(held_green(t) != NULL && held_green(t)->duration == 1 && held_green(t)->value == 0 && held_green(t)->on_remove);
    CHECK(LOGGED("is turning to green fire!") && gf_count(t, 0xc4) == 1);
    /* Failed, damage 0: the node, nothing said. */
    gf_drop(t, 0xc4);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 9, 9});
    set_rolls(0, 0, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(held_green(t) != NULL && !LOGGED("green fire"));
    /* Already holding 0xc4: no second node (the save still fails). */
    game.vm.seed = seed_from(1, (const unsigned[]){20, 9, 9});
    set_rolls(9, 0, 0);
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && gf_count(t, 0xc4) == 1);
    gf_drop(t, 0xc4);
    /* A target at 0 hit points (already down): "is engulfed in green fire!". */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 9, 9});
    set_rolls(9, 0, 0);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is engulfed in green fire!") && !LOGGED("is turning"));
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    /* The NULL target: the holder's target is read through NULL (a stop, cited). */
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "4879") != NULL);
    a->combat->target = t->record;
    battle_clear();
}

/* Runs 0xc4 (the green fire's burn and re-add) on holder c, as its removal would with a node of flag 1 (the node is not in the
 * chain: the handler does not read it). */
static bool gf_burn(cok_character *c)
{
    cok_effect node = {.id = 0xc4, .duration = 1, .value = 0xff, .on_remove = true};
    game.effects.running = 0xc4;
    return cok_dark_queen_effect(&game, COK_FX_QUEEN_GREEN_FIRE, true, &node, c);
}

/* How many times text is in the log. */
static unsigned gf_said(const char *text)
{
    unsigned n = 0;
    for (const char *at = strstr(log_text, text); at != NULL; at = strstr(at + 1, text)) ++n;
    return n;
}

/* 78e4:445c (0xc4; flag 1, no flag test): in a battle a hurt holder takes 1d8 of fire, "is turning to green fire!", and is
 * re-added for one minute (value 0xff, flag 1); at 0 it says "is engulfed by green fire!" (status 4 or 5 becomes 6), no
 * re-add; at full hit points or curing nothing is drawn and nothing is re-added; at 0 hit points nothing. Outside a battle the
 * damage is the camp's (148f:2214: said, dealt, ten minutes again). Mutants: hp > max for >= (the full holder burns), the re-add at 0, curing
 * ignored, the damage type 0, 10 minutes in a battle, no re-add. */
static void test_greenfire_burn(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    /* Hurt (5 of 10), 1d8 = 2: hit points 3, said, re-added for one minute. */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 5);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 10);
    game.vm.seed = seed_from(1, (const unsigned[]){8, 2, 2});
    b_reset();
    CHECK(gf_burn(t) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 3 && game.effects.rolls.damage_type == 1);
    CHECK(LOGGED("is turning to green fire!") && gf_count(t, 0xc4) == 1);
    CHECK(held_green(t)->duration == 1 && held_green(t)->value == 0xff && held_green(t)->on_remove);
    gf_drop(t, 0xc4);
    /* 1d8 = 5 takes a party member (a) to 0 in a battle: "is engulfed by green fire!", status 6 where it was 4, no re-add, and
     * no kill (a battle's kill lays a body of its own in combat.bodies, the damage's one only). */
    unsigned bodies = game.combat.bodies;
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 5);
    cok_field_set8(R->character, a->record, COK_FIELD_MAX_HIT_POINTS, 10);
    cok_field_set8(R->character, a->record, COK_FIELD_STATUS, 4);
    game.vm.seed = seed_from(1, (const unsigned[]){8, 5, 5});
    b_reset();
    CHECK(gf_burn(a) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_HIT_POINTS) == 0);
    CHECK(LOGGED("is engulfed by green fire!") && gf_count(a, 0xc4) == 0);
    /* The damage's own death lays one body (cok_combat_damage); the burn lays no other. */
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_STATUS) == 6 && game.combat.bodies == bodies + 1);
    gf_drop(a, 0xc4);
    /* At full hit points: nothing drawn, nothing re-added. */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_STATUS, 0);
    game.vm.seed = seed_from(1, (const unsigned[]){8, 2, 2});
    uint32_t seed = game.vm.seed;
    CHECK(gf_burn(t) && game.vm.seed == seed && gf_count(t, 0xc4) == 0);
    /* At 0 hit points: nothing. */
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 0);
    CHECK(gf_burn(t) && game.vm.seed == seed && gf_count(t, 0xc4) == 0);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 5);
    /* Curing: nothing drawn, nothing re-added. */
    game.effects.rolls.curing = 1;
    CHECK(gf_burn(t) && game.vm.seed == seed && gf_count(t, 0xc4) == 0);
    game.effects.rolls.curing = 0;
    /* Outside a battle (mode 2, the camp) the burn is the camp's: the damage (148f:2214's text and wait), "is turning to green
     * fire!", and the re-add for ten minutes (78e4:445c's minutes outside a battle). The member is up again: the kill above
     * left it inactive, and an inactive one takes no damage. */
    cok_field_set8(R->character, t->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 5);
    cok_field_set8(R->character, t->record, COK_FIELD_STATUS, 0);
    game.vm.mode = 2;
    game.vm.seed = seed_from(1, (const unsigned[]){8, 2, 2});
    b_reset();
    CHECK(gf_burn(t) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 3 && LOGGED("is turning to green fire!"));
    CHECK(gf_count(t, 0xc4) == 1 && held_green(t)->duration == 10);
    gf_drop(t, 0xc4);
    /* Burnt down in camp: "Goes Down", the status 6, then the kill (148f:00d4) says its text and returns at once, for the
     * status is 6 already: no wait, so the die and the damage's two waits are all the draws (measured: flow deaths2). */
    game.vm.abort = false; /* an earlier stop leaves it set, and a set abort skips the waits */
    bool slow = tails_slow();
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 2);
    game.vm.seed = seed_from(1, (const unsigned[]){8, 5, 5});
    uint32_t burnt = game.vm.seed;
    cok_dice(&burnt, 1, 8);
    cok_tp_random(&burnt, 1000);
    cok_tp_random(&burnt, 1000);
    b_reset();
    CHECK(gf_burn(t) && game.vm.status == COK_ECL_OK && LOGGED("Goes Down") && LOGGED("is engulfed by green fire!"));
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_STATUS) == 6 && gf_count(t, 0xc4) == 0);
    CHECK(slow || game.vm.seed == burnt);
    game.vm.mode = 5;
    gf_drop(t, 0xc4);
    battle_clear();
}

/* 0xc4 through the round's clock (5045:0f6c, 1396:019f's walk in dark_queen.c's pass_time, one minute in a battle): the walk
 * goes on from the node after the removed one, read before the removal (02b2, 031c). 0xc4 the last node: one burn, the
 * re-added node (appended, 148f:19c2) left for the next round. 0xc4 with a node after it: the walk reaches the re-added node
 * in the same pass, so two burns (two d8), and the second re-add waits. Measured in the original (DOSBox-X, saved game A,
 * 0xc4 on members' first nodes, SHARKMEN on the open ground, E at every menu): RandSeed and records agree with eclplay at
 * round 1 and 2 only so. Mutant: the walk going on from the kept node's link after a last node (the re-added node burned
 * again and again, to 0 hit points). */
static void test_greenfire_timer(void)
{
    cok_character *a, *t;
    /* The last node: one burn (2), re-added for a minute. */
    duel(&a, &t);
    game.vm.mode = 5;
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 8);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 20);
    CHECK(cok_character_add_effect(t, 0xc4, 1, 0xff, true) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){8, 2, 2});
    b_reset();
    CHECK(cok_dark_queen_round_clock(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 6 && gf_said("is turning to green fire!") == 1);
    CHECK(t->effects != NULL && t->effects->id == 0xc4 && t->effects->duration == 1 && t->effects->value == 0xff &&
          t->effects->on_remove && t->effects->next == NULL);
    /* A node after it (0xc2, no minutes; its routine is a retf): two burns (the first 2; the say's wait draws between them),
     * the chain 0xc2 then the re-added 0xc4. */
    gf_drop(t, 0xc4);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 8);
    CHECK(cok_character_add_effect(t, 0xc4, 1, 0xff, true) != NULL);
    CHECK(cok_character_add_effect(t, 0xc2, 0, 0xff, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){8, 2, 2});
    b_reset();
    CHECK(cok_dark_queen_round_clock(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) < 6 && gf_said("is turning to green fire!") == 2);
    CHECK(t->effects != NULL && t->effects->id == 0xc2 && t->effects->next != NULL && t->effects->next->id == 0xc4 &&
          t->effects->next->duration == 1 && t->effects->next->next == NULL);
    gf_drop(t, 0xc4);
    gf_drop(t, 0xc2);
    battle_clear();
}

/* Part 37g (queen_effect.c's pudding_*): the BLACK PUDDING's dissolving touch 0xba (78e4:3e36, event 4, on the holder with
 * its combat target), its skin 0xc1 (78e4:4223, event 5), the DISIR's hide 0xcd (78e4:49c2, events 6 and 0x0c) and venom 0xce
 * (78e4:49e4, events 2 and 3), crippled 0xcf (78e4:4a68, event 0x10) and the hardy save 0x61 (78e4:140c, event 0x0c). */

/* The item types the dissolve reads: 0x1f, 0x23, 0x24 and 0x26 are armour (type byte 0 = 2; the last three the -1 types),
 * 0x12 a weapon (type byte 1). Their rows are borrowed and restored at the end of the dissolve test. */
static const uint8_t pudding_kinds[5] = {0x1f, 0x23, 0x24, 0x26, 0x12};
static uint8_t pudding_rows[5][16];

static void pudding_types_save(void)
{
    for (size_t k = 0; k < 5; ++k) {
        memcpy(pudding_rows[k], game.item_types.type[pudding_kinds[k]], 16);
        game.item_types.type[pudding_kinds[k]][0] = k == 4 ? 1 : 2;
    }
}

static void pudding_types_restore(void)
{
    for (size_t k = 0; k < 5; ++k) memcpy(game.item_types.type[pudding_kinds[k]], pudding_rows[k], 16);
}

/* An item of type and bonus in t's list, readied (+0x32) or not. */
static void pudding_item(cok_character *t, uint8_t type, uint8_t bonus, bool readied)
{
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x28] = type;
    item[0x30] = bonus;
    item[0x32] = readied ? 1 : 0;
    CHECK(cok_character_insert_item(t, t->item_count, item));
}

/* The holder a with 0xba and its combat target t, a battle, the damage amount (type 0). */
static void pudding_touch(cok_character **a, cok_character **t, int16_t amount)
{
    game.vm.mode = 5;
    duel(a, t);
    CHECK(cok_character_add_effect(*a, 0xba, 0, 0, false) != NULL);
    (*a)->combat->target = (*t)->record;
    set_rolls(amount, 0, 0);
    b_reset();
}

/* 0xba (78e4:3e36): a readied armour (type byte 2) loses a bonus above its threshold (signed: -1 for 0x23, 0x24, 0x26, else 0)
 * and is "is Disolving" (waited, one draw); at or below it is "Dissolves", removed, and the original reads the freed item's
 * next pointer: undefined, stopped there. Any armour found makes the damage 0. An unreadied armour and a weapon do nothing.
 * No combat record or target is a stop. Mutants: threshold -1 for all, an unsigned bonus compare, found only on removal,
 * no stop after the removal. */
static void test_pudding_dissolve(void)
{
    cok_character *a, *t;
    pudding_types_save();
    /* A readied armour of bonus 2 loses one (to 1), with one draw for the say. */
    pudding_touch(&a, &t, 9);
    pudding_item(t, 0x1f, 2, true);
    uint32_t want = game.vm.seed;
    cok_tp_random(&want, 1000);
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is Disolving") && t->item_count == 1 && t->items[0][0x30] == 1);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.amount == 0 && game.vm.seed == want);
    /* The holder (A) says it, with the target's whole name (t + 0x68, a C string: M). */
    CHECK(LOGGED("print: A;print: is Disolving M's armor!;"));
    battle_clear();
    /* Every readied armour is walked: two lowered (2 to 1, and 0x24's 1 to 0), two says (two draws), the damage 0. */
    pudding_touch(&a, &t, 9);
    pudding_item(t, 0x1f, 2, true);
    pudding_item(t, 0x24, 1, true);
    want = game.vm.seed;
    cok_tp_random(&want, 1000);
    cok_tp_random(&want, 1000);
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(t->item_count == 2 && t->items[0][0x30] == 1 && t->items[1][0x30] == 0 && game.vm.seed == want);
    CHECK(strstr(strstr(log_text, "is Disolving M's armor!") + 1, "is Disolving M's armor!") != NULL);
    CHECK(game.effects.rolls.amount16 == 0);
    battle_clear();
    /* The -1 types at bonus 0 go to -1 (0xff) and are not removed. */
    static const uint8_t thin[3] = {0x23, 0x24, 0x26};
    for (size_t k = 0; k < 3; ++k) {
        pudding_touch(&a, &t, 9);
        pudding_item(t, thin[k], 0, true);
        CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
        CHECK(LOGGED("is Disolving") && t->item_count == 1 && t->items[0][0x30] == 0xff);
        CHECK(game.effects.rolls.amount16 == 0);
        battle_clear();
    }
    /* The bonus is signed: 0x7f (127) on a plain armour is above 0 and loses one; 0x80 (-128) is not and goes. */
    pudding_touch(&a, &t, 9);
    pudding_item(t, 0x1f, 0x7f, true);
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is Disolving") && t->items[0][0x30] == 0x7e && game.effects.rolls.amount16 == 0);
    battle_clear();
    pudding_touch(&a, &t, 9);
    pudding_item(t, 0x1f, 0x80, true);
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(LOGGED("print: A;print: Dissolves M's armor!;") && t->item_count == 0);
    CHECK(strstr(game.effects.error, "78e4:3f30") != NULL);
    game.vm.status = COK_ECL_OK;
    battle_clear();
    /* A plain armour at bonus 0 is not above 0: removed, then the stop (the -1 types are the only ones that go to -1). */
    pudding_touch(&a, &t, 9);
    pudding_item(t, 0x1f, 0, true);
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(t->item_count == 0 && strstr(game.effects.error, "78e4:3f30") != NULL);
    game.vm.status = COK_ECL_OK;
    battle_clear();
    /* The -1 types at 0xff are not above -1: removed, then the stop. */
    pudding_touch(&a, &t, 9);
    pudding_item(t, 0x23, 0xff, true);
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(t->item_count == 0 && strstr(game.effects.error, "78e4:3f30") != NULL);
    game.vm.status = COK_ECL_OK;
    battle_clear();
    /* An unreadied armour and a readied weapon: untouched, the damage kept (no armour found). */
    pudding_touch(&a, &t, 9);
    pudding_item(t, 0x1f, 0, false);
    pudding_item(t, 0x12, 0, true);
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(t->item_count == 2 && t->items[0][0x30] == 0 && t->items[1][0x30] == 0);
    CHECK(game.effects.rolls.amount16 == 9 && game.effects.rolls.amount == 9 && !LOGGED("armor"));
    battle_clear();
    /* No combat record of the holder, and no target: stops. */
    pudding_touch(&a, &t, 9);
    cok_combat_record *saved = a->combat;
    a->combat = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:3e36") != NULL);
    game.vm.status = COK_ECL_OK;
    a->combat = saved;
    a->combat->target = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "78e4:3e36") != NULL);
    game.vm.status = COK_ECL_OK;
    battle_clear();
    pudding_types_restore();
}

/* 0xc1 (78e4:4223): needs_bonus(0xff) first (0d35: a weapon of bonus 0xff or more passes; with no weapon the race 7 and level
 * clause), then with no weapon and no magic (damage type bit 8) the damage is 0. Mutants: 0d35 dropped; the magic test
 * inverted; 0xff read as signed. A removal runs it too (no flag test). No selected member is a stop at 0d35. */
static void test_pudding_skin(void)
{
    cok_character *a, *t;
    static const struct { uint8_t bonus; int16_t want; } armed[] = {{0, 0}, {2, 0}, {0x7f, 0}, {0xfe, 0}, {0xff, 300}, {0x80, 0}};
    for (size_t k = 0; k < sizeof armed / sizeof *armed; ++k) {
        uc_duel(&a, &t, 0xc1, false, 300);
        uc_weapon(a, 0x12, armed[k].bonus);
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == armed[k].want && game.effects.rolls.amount == (uint8_t)armed[k].want);
        uc_end();
    }
    /* Bare: the race 7 clause passes at level 1 or above (0d35), then magic keeps the damage; without magic it goes. */
    static const struct { uint8_t type; uint16_t race; uint8_t highest; int16_t want; } bare[] = {
        {8, 7, 5, 300}, {8, 7, 0, 0}, {8, 6, 18, 0}, {0, 7, 5, 0}, {0, 6, 18, 0}, {0x0c, 7, 5, 300},
    };
    for (size_t k = 0; k < sizeof bare / sizeof *bare; ++k) {
        uc_duel(&a, &t, 0xc1, false, 300);
        cok_combat_set_field_word(R, a->record, COK_FIELD_RACE, bare[k].race);
        cok_field_set8(R->character, a->record, COK_FIELD_HIGHEST_LEVEL, bare[k].highest);
        game.effects.rolls.damage_type = bare[k].type;
        CHECK(cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == bare[k].want);
        uc_end();
    }
    /* A removal runs it: a weapon of bonus 2 does nothing, the damage goes. */
    uc_duel(&a, &t, 0xc1, true, 300);
    uc_weapon(a, 0x12, 2);
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0xc1), 0xc1) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0);
    uc_end();
    /* No selected member: 0d35 stops (the weapon is read through DS:ad67). */
    uc_duel(&a, &t, 0xc1, false, 300);
    game.vm.character = NULL;
    CHECK(!cok_effects_dispatch(&game.effects, t, 5) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0d35") != NULL);
    game.vm.status = COK_ECL_OK;
    uc_end();
}

/* 0xcd (78e4:49c2, the DISIR's hide; events 6 and 0x0c): fire (bit 1 of the damage type) makes the damage a fifth less (signed
 * idiv by 5, times 4) and the save 4 better; other types nothing. -23 is -16 (idiv rounds toward 0), 300 is 240. The save byte
 * wraps. Mutants: /4*3, unsigned, no save +4, the fire bit tested as 8. */
static void test_pudding_hide(void)
{
    cok_character *a, *t;
    static const struct { int16_t amount; uint8_t type; uint8_t event; int16_t want; uint8_t save; } cases[] = {
        {23, 1, 6, 16, 4}, {-23, 1, 6, -16, 4}, {300, 1, 6, 240, 4}, {23, 2, 6, 23, 0}, {23, 9, 6, 16, 4},
        {23, 1, 0x0c, 16, 4}, {23, 8, 0x0c, 23, 0}, {0, 1, 6, 0, 4},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        uc_duel(&a, &t, 0xcd, false, cases[k].amount);
        game.effects.rolls.damage_type = cases[k].type;
        set_rolls(cases[k].amount, cases[k].type, 7);
        CHECK(cok_effects_dispatch(&game.effects, t, cases[k].event) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.amount == (uint8_t)cases[k].want);
        CHECK(game.effects.rolls.save_roll == (uint8_t)(7 + cases[k].save));
        uc_end();
    }
    /* The save byte wraps: 252 + 4 is 0. */
    uc_duel(&a, &t, 0xcd, false, 10);
    set_rolls(10, 1, 252);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.effects.rolls.save_roll == 0);
    uc_end();
}

/* 0xce (78e4:49e4, the DISIR's venom; events 2 and 3): the target saves (type 0, bonus 0). Made: nothing. Failed: "is crippled
 * by venom." (said to the target, waited), any 0xcf on the target removed, and a new 0xcf of 1d4 minutes, value 0xff, flag 0
 * (after the save's draw and the say's wait). A NULL target is a stop. Mutants: save type 4, no removal of an old 0xcf. */
static void test_pudding_venom(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(a, 0xce, 0, 0, false) != NULL);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 0, 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 20);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 0);
    /* Made: a d20 of 15 (at or over the type 0 throw of 10; the type 4 throw of 20 would fail it). Nothing said, no 0xcf, one draw. */
    game.vm.seed = seed_from(1, (const unsigned[]){20, 15, 15});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == want && cok_character_find_effect(t, 0xcf) == NULL && !LOGGED("crippled"));
    /* Failed: a d20 of 5 (under 10). An old 0xcf (9 minutes, value 0x10) goes; the say (one draw), then 1d4 for the new one. */
    CHECK(cok_character_add_effect(t, 0xcf, 9, 0x10, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 5, 5});
    want = after_draws(game.vm.seed, 1, 20);
    cok_tp_random(&want, 1000);
    uint8_t minutes = cok_dice(&want, 1, 4);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("print: M;print: is crippled by venom.;") && game.vm.seed == want); /* said by the target */
    size_t n = 0;
    for (const cok_effect *e = t->effects; e != NULL; e = e->next)
        if (e->id == 0xcf) ++n;
    CHECK(n == 1 && cok_character_find_effect(t, 0xcf)->duration == minutes);
    CHECK(cok_character_find_effect(t, 0xcf)->value == 0xff && !cok_character_find_effect(t, 0xcf)->on_remove);
    clear_effect(t, 0xcf);
    /* A NULL target: the save reads it. */
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "4a05") != NULL);
    game.vm.status = COK_ECL_OK;
    a->combat->target = t->record;
    battle_clear();
}

/* 0xcf (78e4:4a68, crippled; event 0x10): not removing, the holder's attack roll is one less. Removing (the hook run with the
 * flag set) removes the first 0xcf on the holder, and the attack roll stays. A flag-0 node removed by cok_effects_remove runs
 * no handler. Mutants: the attack roll one more, the removing branch dropped. */
static void test_pudding_crippled(void)
{
    cok_character *a, *t;
    uc_duel(&a, &t, 0xcf, false, 0);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x10) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.attack_roll == 9);
    cok_effect *node = cok_character_find_effect(t, 0xcf);
    CHECK(node != NULL);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_dark_queen_effect(&game, COK_FX_QUEEN_CRIPPLED, true, node, t) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0xcf) == NULL && game.effects.rolls.attack_roll == 10);
    CHECK(cok_character_add_effect(t, 0xcf, 0, 0, false) != NULL);
    CHECK(cok_effects_remove(&game.effects, t, NULL, 0xcf) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0xcf) == NULL);
    uc_end();
}

/* 0x61 (78e4:140c, TASSLEHOFF's and DAWNSHINE's hardy save; event 0x0c; applied_only): types 4 and 2 get the constitution's
 * bonus, the bands of 0x5e: 4-6 +1, 7-10 +2, 11-13 +3, 14-17 +4, 18-20 +5. Type 0 nothing; a removal nothing; a constitution
 * of 3 or 21 is the uninitialised local: a stop, cited. Mutants: type 0 included, the bands shifted. */
static void test_pudding_hardy(void)
{
    cok_character *a, *t;
    static const struct { uint8_t con, bonus; } bands[] = {
        {4, 1}, {6, 1}, {7, 2}, {10, 2}, {11, 3}, {13, 3}, {14, 4}, {17, 4}, {18, 5}, {20, 5},
    };
    for (size_t k = 0; k < sizeof bands / sizeof *bands; ++k) {
        for (uint8_t type = 4; type >= 2; type -= 2) {
            uc_duel(&a, &t, 0x61, false, 0);
            cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, bands[k].con);
            set_rolls(0, 0, 7);
            game.effects.rolls.save_type = type;
            CHECK(cok_effects_dispatch(&game.effects, t, 0x0c) && game.vm.status == COK_ECL_OK);
            CHECK(game.effects.rolls.save_roll == 7 + bands[k].bonus);
            uc_end();
        }
    }
    /* Type 0 and removal: nothing. */
    uc_duel(&a, &t, 0x61, false, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 10);
    set_rolls(0, 0, 7);
    game.effects.rolls.save_type = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0c) && game.effects.rolls.save_roll == 7);
    game.effects.rolls.save_type = 4;
    CHECK(cok_effects_remove(&game.effects, t, cok_character_find_effect(t, 0x61), 0x61) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll == 7 && cok_character_find_effect(t, 0x61) == NULL);
    uc_end();
    /* Constitution 3 and 21: the uninitialised local, a stop. */
    static const uint8_t outside[] = {3, 21};
    for (size_t k = 0; k < sizeof outside; ++k) {
        uc_duel(&a, &t, 0x61, false, 0);
        cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, outside[k]);
        set_rolls(0, 0, 7);
        game.effects.rolls.save_type = 4;
        CHECK(!cok_effects_dispatch(&game.effects, t, 0x0c) && game.vm.status == COK_ECL_UNDEFINED);
        CHECK(strstr(game.effects.error, "78e4:140c") != NULL);
        game.vm.status = COK_ECL_OK;
        uc_end();
    }
}

/* part 37i: the BEHOLDER's rays and spells (dqk 52db:4fd1, the event 0x0e of 0x75, through the stub 2d99:10a3). The
 * monster beholder_v (side 1, 40 hit points, the selected member, initiative 5, movement 3) at 6, 5; the party's targets
 * (side 0, 40 hit points) are placed by each test. A target holding 0x76 rolls 1 on every save, so its save fails. */
static cok_character *beholder_v;

static unsigned logged_count(const char *text)
{
    unsigned n = 0;
    for (const char *p = log_text; (p = strstr(p, text)) != NULL; p += strlen(text)) ++n;
    return n;
}

static cok_effect *beholder_battle(void)
{
    const cok_character_layout *L = R->character;
    battle_clear();
    game.vm.mode = 5;
    game.effects.rolls.round = 0;
    game.effects.rolls.images = 0;
    beholder_v = record('V', 1, 0);
    place(beholder_v, 6, 5);
    cok_field_set8(L, beholder_v->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, beholder_v->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(L, beholder_v->record, COK_FIELD_HIT_POINTS, 40);
    cok_field_set8(L, beholder_v->record, COK_FIELD_MAX_HIT_POINTS, 40);
    game.vm.character = beholder_v->record;
    beholder_v->combat->initiative = 5;
    beholder_v->combat->spell = 0x55;
    beholder_v->combat->movement = 3;
    log_text[0] = '\0';
    game.error[0] = '\0';
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    game.vm.seed = 1;
    cok_effect *n = cok_character_add_effect(beholder_v, 0x75, 0, 0xff, false);
    CHECK(n != NULL);
    return n;
}

/* A party target at x, y (active, 40 hit points); fails makes its saves fail (0x76). */
static cok_character *beholder_target(char name, int8_t x, int8_t y, bool fails)
{
    cok_character *t = breath_actor(name, 0, x, y, 40);
    if (fails) CHECK(cok_character_add_effect(t, 0x76, 0, 0, false) != NULL);
    return t;
}

/* The bands (52db:504c..51c2): four targets at 2 that fail their saves. Act 1 takes the disintegrate ray (2, type 3)
 * and the target dies ("is disintegrated"); the repick takes the next at 2, the flesh to stone (3, type 1, "is Stoned");
 * the third, the death ray (4, type 0x48 then 8 at the next act, "is killed"); the fourth, Cause Serious Wounds (5, 2d8 + 1
 * with rolls.dice 2 and the spell 0x42; it does not kill). Four acts, each once a turn, and the turn is kept (initiative 5
 * and movement 3). Mutants: dist < 2 for <= 2 (disintegrate never), a ray used twice (a second "is disintegrated"), the
 * count 3 (no fourth act, no wounds), the rays ending the turn (initiative 0). */
static void test_beholder_rays(void)
{
    cok_effect *n = beholder_battle();
    beholder_target('A', 4, 5, true);
    beholder_target('B', 4, 6, true);
    beholder_target('C', 4, 4, true);
    beholder_target('D', 5, 4, true);
    CHECK(game.effects.distance != NULL);
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    CHECK(logged_count("is disintegrated") == 1 && logged_count("is Stoned") == 1 && logged_count("is killed") == 1);
    CHECK(logged_count("fires a disintegrate ray") == 1 && logged_count("fires a flesh to stone ray") == 1);
    CHECK(logged_count("fires a death ray") == 1 && logged_count("Causes Serious Wounds") == 1);
    CHECK(game.effects.rolls.spell == 0x42 && game.effects.rolls.dice == 2);
    CHECK(game.effects.rolls.amount16 >= 3 && game.effects.rolls.amount16 <= 17);
    CHECK(beholder_v->combat->initiative == 5 && beholder_v->combat->movement == 3);
    CHECK(game.effects.rolls.damage_type == 8);
    CHECK(game.vm.seed == 0xdc1d311c); /* RandSeed pinned: the picks' and saves' draws */
    battle_clear();
}

/* One band at a time: the disintegrate ray at 2 ("is disintegrated", the damage type 8) and the flesh to
 * stone at 3 ("is Stoned"), each ending the act with no further ray (the target dead, the repick none), and the
 * death ray at 4 (type 0x48 and save type 0, "is killed"). Mutant: the death ray's type 8. */
static void test_beholder_bands(void)
{
    cok_effect *n = beholder_battle();
    beholder_target('A', 4, 5, true);
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("fires a disintegrate ray") && LOGGED("is disintegrated") && !LOGGED("flesh to stone"));
    CHECK(game.effects.rolls.damage_type == 8);
    CHECK(beholder_v->combat->initiative == 5);
    battle_clear();

    n = beholder_battle();
    beholder_target('A', 3, 5, true);
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("fires a flesh to stone ray") && LOGGED("is Stoned") && !LOGGED("fires a disintegrate ray"));
    CHECK(game.effects.rolls.damage_type == 8);
    battle_clear();

    n = beholder_battle();
    beholder_target('A', 2, 5, true);
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("fires a death ray") && LOGGED("is killed") && !LOGGED("fires a disintegrate ray"));
    CHECK(game.effects.rolls.damage_type == 0x48);
    battle_clear();
}

/* Cause Serious Wounds at 5 (no save: no kill words, the target taking its damage): rolls.dice 2, the damage is the
 * dice's sum plus one (3 to 17), and the target's hit points less that damage. Over 400 seeds, so the sum of 2 (both dice
 * 1, one seed in 64) comes up: the +1 is what keeps it at 3. Mutant: the +1 missing. */
static void test_beholder_wounds(void)
{
    for (uint32_t s = 1; s <= 400; ++s) {
        cok_effect *n = beholder_battle();
        cok_character *a = beholder_target('A', 1, 5, false);
        game.vm.seed = s;
        CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
        CHECK(LOGGED("Causes Serious Wounds") && !LOGGED("is killed") && !LOGGED("is Stoned"));
        CHECK(game.effects.rolls.dice == 2);
        CHECK(game.effects.rolls.amount16 >= 3 && game.effects.rolls.amount16 <= 17);
        CHECK(hp_of(a) == 40 - game.effects.rolls.amount16);
        battle_clear();
    }
}

/* The disintegrate ray at 2 on a target whose saves are 0 (made unless the roll is 1), over 200 seeds: the target dies
 * ("is disintegrated") exactly when the save fails. A saved target stays the one picked, so the flesh to stone (3) is
 * then the act that follows, and a dead one leaves no target to fire at. Both outcomes must come up. Mutant: a kill on
 * a made save (the made test dropped). */
static void test_beholder_saves(void)
{
    unsigned killed = 0, saved = 0;
    for (uint32_t s = 1; s <= 200; ++s) {
        cok_effect *n = beholder_battle();
        cok_character *a = beholder_target('A', 4, 5, false);
        for (unsigned k = 0; k < 5; ++k) cok_field_set8_at(R->character, a->record, COK_FIELD_SAVING_THROW, k, 0);
        game.vm.seed = s;
        CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
        bool dead = LOGGED("is disintegrated"), flesh = LOGGED("fires a flesh to stone ray");
        CHECK(dead != flesh && LOGGED("fires a disintegrate ray"));
        if (dead) ++killed;
        else ++saved;
        battle_clear();
    }
    CHECK(killed > 0 && saved > 0);
}

/* Fear, Slow and Sleep at 6 (the target out of every ray's band): each cast once, in this order, with the spell set
 * first (rolls.spell is left at 0 by the cast, but the words name it: "Spell:" with its name). The turn ends at four
 * acts with the target still there. Mutants: the spells' order, a spell cast twice (the bit), the repick after a spell
 * (a ray's act is none here: no kill, no second target). */
static void test_beholder_spells(void)
{
    cok_effect *n = beholder_battle();
    cok_character *a = beholder_target('A', 0, 5, false);
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    /* Fear's words (saved: "is unaffected", else "flees in terror") come before Slow's ("is Slowed"). */
    const char *fear = strstr(log_text, "is unaffected");
    if (fear == NULL) fear = strstr(log_text, "flees in terror");
    const char *slow = strstr(log_text, "is Slowed");
    CHECK(fear != NULL && slow != NULL && fear < slow);
    CHECK(logged_count("Casts a Spell") == 3);
    CHECK(!LOGGED("fires a disintegrate ray") && !LOGGED("Causes Serious Wounds"));
    CHECK(a != NULL);
    CHECK(game.vm.seed == 0x63927856); /* RandSeed pinned: the three casts' draws */
    battle_clear();
}

/* No enemy: the pick finds none, and the turn has no act: no words, the turn kept (initiative 5, movement 3). */
static void test_beholder_none(void)
{
    cok_effect *n = beholder_battle();
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    CHECK(log_text[0] == '\0' && beholder_v->combat->initiative == 5 && beholder_v->combat->target == NULL);
    battle_clear();
}

/* The turn's first pick (52db:4f32 with flag 1) pushes 52db:3d9e (holder, 0xff, 0, flag, 0): 4f32's flag is 3d9e's force
 * ([bp+0xe]: the target cleared, no second pass with sight not blocked), and 3d9e's own flag ([bp+0xc]: a pick taken in
 * that second pass without the attack test) is 0; the repick (flag 0) passes 0 for both. A lone target at 2 that the
 * BEHOLDER cannot see (0x19, invisible; the BEHOLDER the selected, without 0x18) fails the attack test: no target, no act.
 * With a visible A at 2 as well, A is picked and disintegrated, and the repick refuses the invisible B: one act. Mutants:
 * 4f32's flag passed as 3d9e's flag (the lone invisible target fired at); the repick's flag 1 (B stoned). */
static void test_beholder_unseen(void)
{
    cok_effect *n = beholder_battle();
    cok_character *b = beholder_target('B', 4, 5, true);
    CHECK(cok_character_add_effect(b, 0x19, 0, 0, false) != NULL);
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("fires") && !LOGGED("Casts a Spell") && beholder_v->combat->target == NULL && hp_of(b) == 40);
    battle_clear();

    n = beholder_battle();
    beholder_target('A', 4, 6, true);
    b = beholder_target('B', 4, 5, true);
    CHECK(cok_character_add_effect(b, 0x19, 0, 0, false) != NULL);
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    CHECK(logged_count("fires") == 1 && logged_count("is disintegrated") == 1 && !LOGGED("Casts a Spell"));
    CHECK(beholder_v->combat->target == NULL && cok_combat_field_word(R, b->record, COK_FIELD_STATUS) == 0);
    battle_clear();
}

/* The first pick's force (above) at a target out of sight: a wall (terrain 1) down column 5 between the BEHOLDER at 6, 5
 * and A at 4, 5. Both passes list no enemy (sight blocked, no second pass with see_all): no target, no act. Mutant: the
 * first pick without force (its second pass lists A with see_all, and the disintegrate ray fires). */
static void test_beholder_walled(void)
{
    cok_effect *n = beholder_battle();
    cok_character *a = beholder_target('A', 4, 5, true);
    for (int y = 0; y < 11; ++y) game.combat.cells[y][5] = 1;
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("fires") && beholder_v->combat->target == NULL && hp_of(a) == 40);
    battle_clear();
}

/* Each ray's save column and its kill's status: the target's saving throws all 0 but the ray's type (3 for the
 * disintegrate at 2, 1 for the flesh to stone at 3, 0 for the death ray at 4), which is 20 (made only on a 20). Over 40
 * seeds the ray's own words come up on most, and each time the target's status is the ray's (8, 7, 6). Mutants: each
 * ray's save type (another column, made but on a 1), each kill's status. */
static void test_beholder_columns(void)
{
    static const struct {
        int8_t x;
        uint8_t type, status;
        const char *words;
    } rays[] = {{4, 3, 8, "is disintegrated"}, {3, 1, 7, "is Stoned"}, {2, 0, 6, "is killed"}};
    for (unsigned k = 0; k < sizeof rays / sizeof rays[0]; ++k) {
        unsigned killed = 0;
        for (uint32_t s = 1; s <= 40; ++s) {
            cok_effect *n = beholder_battle();
            cok_character *a = beholder_target('A', rays[k].x, 5, false);
            for (unsigned j = 0; j < 5; ++j)
                cok_field_set8_at(R->character, a->record, COK_FIELD_SAVING_THROW, j, j == rays[k].type ? 20 : 0);
            game.vm.seed = s;
            CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
            if (LOGGED(rays[k].words)) {
                ++killed;
                CHECK(cok_combat_field_word(R, a->record, COK_FIELD_STATUS) == rays[k].status);
            }
            battle_clear();
        }
        CHECK(killed > 30);
    }
}

/* A target kept: A at 2 and B at 2, their saves 0, and a seed (2) that picks A and whose three ray saves are made. Each
 * repick (flag 0, no force) keeps A with no draw, so the flesh to stone, the death ray and CSW all go at A (10 of its 40),
 * B untouched. RandSeed is pinned. Mutant: a ray's repick with force (A cleared and picked again between A and B: more
 * draws). */
static void test_beholder_kept(void)
{
    cok_effect *n = beholder_battle();
    cok_character *a = beholder_target('A', 4, 5, false);
    cok_character *b = beholder_target('B', 4, 6, false);
    for (unsigned j = 0; j < 5; ++j) {
        cok_field_set8_at(R->character, a->record, COK_FIELD_SAVING_THROW, j, 0);
        cok_field_set8_at(R->character, b->record, COK_FIELD_SAVING_THROW, j, 0);
    }
    game.vm.seed = 2;
    CHECK(cok_effects_run(&game.effects, beholder_v, 0x75, n) && game.vm.status == COK_ECL_OK);
    CHECK(logged_count("fires") == 3 && LOGGED("Causes Serious Wounds") && !LOGGED("is "));
    CHECK(hp_of(a) == 30 && hp_of(b) == 40 && beholder_v->combat->target == a->record);
    CHECK(game.vm.seed == 0x7ed8a465);
    battle_clear();
}

/* A spell (1 to 0x7f) of the given level (queen_spell_byte's level byte), 0 for none. */
static unsigned worn_spell_at_level(unsigned level)
{
    for (unsigned s = 1; s < 0x80; ++s)
        if (queen_spell_byte(&game, (uint8_t)s, 2) == level) return s;
    return 0;
}

/* part 38b: 0x3d (78e4:0d99, fire resistance; ev 6; applied_only). A fire damage (bit 1) above 0 is worn down 2 a pass for the
 * dice, floored at the dice count; the save roll 4 more; a damage with no magic (8) is then cancelled (pending too). Cold, a
 * removal and no dice: nothing (dice 0 runs no pass). Mutants: the floor at 0, the cancel on type & 8, the pass count. */
static void test_worn_fire(void)
{
    cok_character *a, *t;
    static const struct { uint8_t type, dice; int16_t amount, want; uint8_t save; } cases[] = {
        {9, 3, 10, 4, 4}, {9, 3, 5, 3, 4}, {9, 0, 10, 10, 4}, {1, 3, 10, 0, 4}, {2, 3, 10, 10, 0}, {0, 3, 10, 10, 0},
    };
    for (size_t k = 0; k < sizeof cases / sizeof *cases; ++k) {
        uc_duel(&a, &t, 0x3d, false, 0);
        game.effects.rolls.dice = cases[k].dice;
        set_rolls(cases[k].amount, cases[k].type, 0);
        game.effects.rolls.pending = 0x34;
        CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == cases[k].want && game.effects.rolls.save_roll == cases[k].save);
        CHECK(game.effects.rolls.pending == (cases[k].type == 1 ? 0 : 0x34));
        uc_end();
    }
    /* The fire cancel on event 0x0c: the save 4 more, and the pending effect cleared with the damage. */
    uc_duel(&a, &t, 0x3d, false, 0);
    game.effects.rolls.dice = 1;
    set_rolls(6, 1, 0);
    game.effects.rolls.pending = 0x34;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0c) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0 && game.effects.rolls.pending == 0 && game.effects.rolls.save_roll == 4);
    uc_end();
    /* A removal: nothing (applied_only). */
    uc_duel(&a, &t, 0x3d, true, 0);
    game.effects.rolls.dice = 3;
    set_rolls(10, 9, 0);
    CHECK(cok_effects_remove(&game.effects, t, NULL, 0x3d) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 10 && game.effects.rolls.save_roll == 0);
    uc_end();
}

/* part 38b: 0x59 (78e4:12f3, displacement; ev 8 and 0x10; applied_only). Round 0 with no attack roll (the set-up) clears the
 * node's 0x10 (the high nibble). Else, a node without 0x10 makes the attack roll 0xff and sets 0x10: the first attack misses;
 * a second leaves the roll alone. Mutants: the reset without the roll test, the roll without the 0x10 test. */
static void test_worn_displaced(void)
{
    cok_character *a, *t;
    uc_duel(&a, &t, 0x59, false, 0);
    cok_effect *node = cok_character_find_effect(t, 0x59);
    CHECK(node != NULL);
    node->value = 0x1f;
    game.effects.rolls.round = 0;
    game.effects.rolls.attack_roll = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 8) && game.vm.status == COK_ECL_OK);
    CHECK(node->value == 0x0f && game.effects.rolls.attack_roll == 0);
    game.effects.rolls.round = 1;
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x10) && game.vm.status == COK_ECL_OK);
    CHECK(node->value == 0x1f && game.effects.rolls.attack_roll == 0xff);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x10) && game.vm.status == COK_ECL_OK);
    CHECK(node->value == 0x1f && game.effects.rolls.attack_roll == 10);
    /* Round 1 and a roll of 0 with no 0x10: the roll is still 0xff (the reset needs round 0). */
    node->value = 0x0f;
    game.effects.rolls.attack_roll = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x10) && game.vm.status == COK_ECL_OK);
    CHECK(node->value == 0x1f && game.effects.rolls.attack_roll == 0xff);
    /* Round 0 with a roll (not the set-up): no reset, so the first attack still misses. */
    node->value = 0x0f;
    game.effects.rolls.round = 0;
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x10) && game.vm.status == COK_ECL_OK);
    CHECK(node->value == 0x1f && game.effects.rolls.attack_roll == 0xff);
    uc_end();
}

/* part 38b: 0x4a (78e4:10e0, speed; ev 0x12; applied_only): the movement byte doubled at the round's start; 0x4e (78e4:1106,
 * luck; no list holds it): the save roll 1 more when run directly, and its removal is a no-op. Mutants: the movement once only,
 * luck's removal running. */
static void test_worn_speed(void)
{
    cok_character *a, *t;
    uc_duel(&a, &t, 0x4a, false, 0);
    game.effects.rolls.movement = 3;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x12) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.movement == 6);
    uc_end();
    uc_duel(&a, &t, 0x4a, true, 0);
    game.effects.rolls.movement = 3;
    CHECK(cok_effects_remove(&game.effects, t, NULL, 0x4a) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.movement == 3);
    uc_end();
    uc_duel(&a, &t, 0x4e, false, 0);
    cok_effect *node = cok_character_find_effect(t, 0x4e);
    CHECK(node != NULL);
    set_rolls(0, 0, 7);
    CHECK(cok_dark_queen_effect(&game, COK_FX_QUEEN_LUCK, false, node, t) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll == 8);
    uc_end();
    uc_duel(&a, &t, 0x4e, true, 0);
    set_rolls(0, 0, 7);
    CHECK(cok_effects_remove(&game.effects, t, NULL, 0x4e) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll == 7 && cok_character_find_effect(t, 0x4e) == NULL);
    uc_end();
}

/* part 38b: 0x45 (78e4:0f33, invisible to animals; ev 1 and 0x10; applied_only). The holder's creature flags (+0xc7) hold 0x40
 * and it has no 0x18: the attack roll 4 less; with 0x18: unchanged; a party member's flags are 0, so holding 0x45 changes
 * nothing. Mutants: the attacker's flags tested, the 0x18 test dropped. */
static void test_worn_animal(void)
{
    cok_character *a, *t;
    uc_duel(&a, &t, 0x45, false, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 0x40);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 1) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.attack_roll == 6);
    CHECK(cok_character_add_effect(t, 0x18, 0, 0, false) != NULL);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 1) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.attack_roll == 10);
    clear_effect(t, 0x18);
    uc_end();
    /* A party member (flags 0) holding 0x45: nothing. */
    uc_duel(&a, &t, 0x45, false, 0);
    CHECK(cok_character_add_effect(a, 0x45, 0, 0, false) != NULL);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, a, 1) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.attack_roll == 10);
    uc_end();
}

/* part 38b: 0x25 (7e76:058c, blink; ev 1 and 0x10; applied_only). In a battle, a block whose word +3 (Dark Queen's initiative
 * word; the attack slot is +5) is 0 makes the holder untargetable (DS:ae66 1) and its attack roll 0xff, whatever its attack
 * slot (2 from every round's start, 52db:00e1). A block with an initiative (or a negative one, the word 0xffff) does nothing;
 * no block does nothing; a removal does nothing. Mutants: the block test dropped, the attack slot tested too. */
static void test_worn_blink(void)
{
    cok_character *a, *t;
    uc_duel(&a, &t, 0x25, false, 0);
    cok_combat_record *keep = t->combat;
    CHECK(keep != NULL);
    keep->initiative = 0;
    keep->attack_slot = 0;
    game.effects.rolls.untargetable = 0;
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 1) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.untargetable == 1 && game.effects.rolls.attack_roll == 0xff);
    game.effects.rolls.untargetable = 0;
    keep->initiative = 1;
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 1) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.untargetable == 0 && game.effects.rolls.attack_roll == 10);
    keep->initiative = -1;
    CHECK(cok_effects_dispatch(&game.effects, t, 1) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.untargetable == 0 && game.effects.rolls.attack_roll == 10);
    /* The attack slot (+5 in the block, 2 after the round's start) is not in the word: still blinked. */
    keep->initiative = 0;
    keep->attack_slot = 2;
    CHECK(cok_effects_dispatch(&game.effects, t, 1) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.untargetable == 1 && game.effects.rolls.attack_roll == 0xff);
    game.effects.rolls.untargetable = 0;
    game.effects.rolls.attack_roll = 10;
    keep->attack_slot = 0;
    t->combat = NULL;
    CHECK(cok_effects_dispatch(&game.effects, t, 1) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.untargetable == 0 && game.effects.rolls.attack_roll == 10);
    t->combat = keep;
    uc_end();
    uc_duel(&a, &t, 0x25, true, 0);
    CHECK(t->combat != NULL);
    t->combat->initiative = 0;
    t->combat->attack_slot = 0;
    game.effects.rolls.untargetable = 0;
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_remove(&game.effects, t, NULL, 0x25) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.untargetable == 0 && game.effects.rolls.attack_roll == 10);
    uc_end();
}

/* part 38b: 0x3f (78e4:0e3e, minor globe; ev 6 and 9; applied_only). A spell of level 3 or below with the magic bit (8) is
 * cancelled; level 4 is not; the fire-type damage (1) of a level 3 spell is not; no spell is not. Mutants: the level test at
 * 4, the magic test dropped. */
static void test_worn_globe(void)
{
    cok_character *a, *t;
    unsigned three = worn_spell_at_level(3), four = worn_spell_at_level(4);
    CHECK(three != 0 && four != 0);
    uc_duel(&a, &t, 0x3f, false, 0);
    game.effects.rolls.spell = (uint8_t)three;
    set_rolls(5, 8, 0);
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0);
    set_rolls(5, 8, 0);
    game.effects.rolls.spell = (uint8_t)four;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 5);
    set_rolls(5, 1, 0);
    game.effects.rolls.spell = (uint8_t)three;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 5);
    set_rolls(5, 8, 0);
    game.effects.rolls.spell = 0;
    CHECK(cok_effects_dispatch(&game.effects, t, 6) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 5);
    uc_end();
}

/* part 38b: 0x78 (78e4:20ab, terrified; ev 4 and 0x0a; no flag test). The damage word 2 less (0 at 2 or below, a negative word
 * too; 3 gives 1), the attack roll 2 less; a removal runs it too (cok_effects_remove). Mutants: the floor at 3, the roll 2 more. */
static void test_worn_terrified(void)
{
    cok_character *a, *t;
    uc_duel(&a, &t, 0x78, false, 5);
    CHECK(cok_effects_dispatch(&game.effects, t, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 3);
    set_rolls(3, 0, 0);
    CHECK(cok_effects_dispatch(&game.effects, t, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 1);
    set_rolls(2, 0, 0);
    CHECK(cok_effects_dispatch(&game.effects, t, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0);
    set_rolls(-3, 0, 0);
    CHECK(cok_effects_dispatch(&game.effects, t, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 0);
    game.effects.rolls.attack_roll = 10;
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0a) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.attack_roll == 8);
    uc_end();
    uc_duel(&a, &t, 0x78, true, 5);
    CHECK(cok_effects_remove(&game.effects, t, NULL, 0x78) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 3);
    uc_end();
}

/* part 38b: 0x20 (7e76:028c, dispel evil; ev 2 and 3; applied_only). The holder's block (none: nothing) names its target (+0x0b:
 * none is a stop, 0000:00c7). The target's save by type 4 is always rolled. An evil target (flags bit 1) that fails is
 * "is dispelled" (status 8) and the holder loses 0x04 and 0x20; a target that saves, or is not evil, "resists dispel evil"
 * after its save. Mutants: the save skipped for a target not evil, the evil test inverted, the holder's removals dropped. */
static void test_worn_dispel(void)
{
    cok_character *a, *t;
    /* Evil and failed: a d20 of 5 under the type 4 throw of 10. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 1);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 0);
    CHECK(cok_character_add_effect(a, 0x20, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(a, 0x04, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 5, 5});
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is dispelled") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 8);
    CHECK(cok_character_find_effect(a, 0x20) == NULL && cok_character_find_effect(a, 0x04) == NULL);
    battle_clear();
    /* Evil and saved: a d20 of 15 (at the throw of 10): "resists dispel evil", the holder keeps both. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 1);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 0);
    CHECK(cok_character_add_effect(a, 0x20, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(a, 0x04, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 15, 15});
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("resists dispel evil") && !LOGGED("is dispelled"));
    CHECK(cok_character_find_effect(a, 0x20) != NULL && cok_character_find_effect(a, 0x04) != NULL);
    battle_clear();
    /* Not evil, failed: "resists dispel evil" after its save (one d20 drawn, then the say's wait as in the venom case). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_field_set8_at(R->character, t->record, COK_FIELD_SAVING_THROW, 4, 10);
    cok_field_set8(R->character, t->record, COK_FIELD_SAVE_BONUS, 0);
    CHECK(cok_character_add_effect(a, 0x20, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 5, 5});
    uint32_t want = after_draws(game.vm.seed, 1, 20);
    cok_tp_random(&want, 1000);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("resists dispel evil") && !LOGGED("is dispelled") && game.vm.seed == want);
    CHECK(cok_character_find_effect(a, 0x20) != NULL);
    battle_clear();
    /* A NULL target (the block's, +0x0b): read through 0000:00c7, a stop. A NULL block: nothing. */
    duel(&a, &t);
    game.vm.mode = 5;
    CHECK(cok_character_add_effect(a, 0x20, 0, 0, false) != NULL);
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "02b8") != NULL);
    game.vm.status = COK_ECL_OK;
    a->combat->target = t->record;
    cok_combat_record *keep = a->combat;
    a->combat = NULL;
    b_reset();
    /* The dispatcher itself looks for 0xd4 on the attacker's target (no record here), so the handler runs directly. */
    cok_effect *guard = cok_character_find_effect(a, 0x20);
    CHECK(guard != NULL && cok_dark_queen_effect(&game, COK_FX_QUEEN_DISPEL_EVIL, false, guard, a) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("dispelled"));
    a->combat = keep;
    battle_clear();
}

/* part 38a: the power-0 weapons (queen_effect.c's weapons_ routines): the Hoopak 0x83, the Mace of Disruption 0x93, the
 * Footman's Dragonlance 0xc8, the Long Sword +3 Dragon Slayer 0xd6 and the vorpal Long Sword 0x73. Each holder has its
 * effect added by hand (the item's power adds it when readied), and each event is dispatched on the holder as the
 * original's list runs it (4, 0x0a, 0x0b, 2). */

/* The holder's battle: a party member of 18 strength and 3 dexterity, its base THAC0 10, the effect added, the selected
 * member (the holder) and its target at tx (the duel's at 6, 5 is a square off). */
static void weapons_holder(cok_character **a, cok_character **t, int8_t tx, uint8_t effect)
{
    duel_at(a, t, tx, 5);
    cok_field_set8_at(R->character, (*a)->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 18);
    cok_field_set8_at(R->character, (*a)->record, COK_FIELD_SCORE, COK_SCORE_DEXTERITY, 3);
    cok_field_set8(R->character, (*a)->record, COK_FIELD_BASE_THAC0, 10);
    CHECK(cok_character_add_effect(*a, effect, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = (*a)->record;
    (*a)->combat->target = (*t)->record;
    b_reset();
}

/* A readied weapon in slot 0 whose bonus byte (+0x30, item_record's bonus) is bonus. */
static void weapons_ready(cok_character *a, uint8_t bonus)
{
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[R->item_record.bonus] = bonus;
    CHECK(cok_character_insert_item(a, 0, item));
    a->slots[0] = 1;
}

/* 7e76:0c28 (0x83, the Hoopak; events 4 and 0x0a, no flag test). A square off: 1d6 + the strength damage bonus + the weapon's
 * bonus + 2 is the damage word, and the THAC0 is the base plus the strength hit bonus. Two squares off: 1d4 + the bonus + 1,
 * and the THAC0 the base plus the dexterity missile bonus. A cursed bonus (0xff) adds 255. No readied weapon is a stop (the
 * bonus is an uninitialised local); outside a battle nothing is drawn. */
static void test_weapons_hoopak(void)
{
    cok_character *a, *t;
    char why[200];
    weapons_holder(&a, &t, 6, 0x83);
    weapons_ready(a, 2);
    int8_t sdam = 0, shit = 0;
    CHECK(cok_character_strength_bonus(a->record, R, true, &sdam, why, sizeof why));
    CHECK(cok_character_strength_bonus(a->record, R, false, &shit, why, sizeof why));
    int8_t dex = cok_character_dexterity_missile(a->record, R);
    CHECK(sdam != 0 && dex != sdam);
    /* A square off, on both events. */
    for (int k = 0; k < 2; ++k) {
        uint32_t x = 1234;
        uint8_t die = cok_dice(&x, 1, 6);
        game.effects.rolls.amount16 = 0;
        cok_field_set8(R->character, a->record, COK_FIELD_THAC0, 99);
        game.vm.seed = 1234;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, k == 0 ? 4 : 0x0a) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == die + sdam + 2 + 2 && game.vm.seed == x);
        CHECK(cok_field_u8(R->character, a->record, COK_FIELD_THAC0) == (uint8_t)(10 + shit));
    }
    /* A cursed bonus: 255 counts. */
    weapons_ready(a, 0xff);
    {
        uint32_t x = 1234;
        uint8_t die = cok_dice(&x, 1, 6);
        game.effects.rolls.amount16 = 0;
        game.vm.seed = 1234;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == die + sdam + 255 + 2 && game.vm.seed == x);
    }
    /* Many seeds a square off: the die is a d6 (one seed alone cannot tell it from a d4). */
    weapons_ready(a, 2);
    for (uint32_t s = 1; s <= 64; ++s) {
        uint32_t x = s * 0x9e3779b9u;
        uint8_t die = cok_dice(&x, 1, 6);
        game.vm.seed = s * 0x9e3779b9u;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == die + sdam + 2 + 2 && game.vm.seed == x);
    }
    battle_clear();
    /* Two squares off (the target at 7, 5): 1d4 + the bonus + 1, the THAC0 the base plus the dexterity bonus. */
    weapons_holder(&a, &t, 7, 0x83);
    weapons_ready(a, 2);
    {
        uint32_t x = 1234;
        uint8_t die = cok_dice(&x, 1, 4);
        game.effects.rolls.amount16 = 0;
        game.vm.seed = 1234;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == die + 2 + 1 && game.vm.seed == x);
        CHECK(cok_field_u8(R->character, a->record, COK_FIELD_THAC0) == (uint8_t)(10 + dex));
    }
    /* Many seeds two squares off: the die is a d4. */
    for (uint32_t s = 1; s <= 64; ++s) {
        uint32_t x = s * 0x9e3779b9u;
        uint8_t die = cok_dice(&x, 1, 4);
        game.vm.seed = s * 0x9e3779b9u;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.amount16 == die + 2 + 1 && game.vm.seed == x);
    }
    /* No readied weapon: a stop, cited. */
    weapons_holder(&a, &t, 6, 0x83);
    a->slots[0] = 0;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "7e76:0c28") != NULL);
    /* Outside a battle: nothing, no draw. */
    weapons_holder(&a, &t, 6, 0x83);
    weapons_ready(a, 2);
    game.vm.mode = 0;
    game.effects.rolls.amount16 = 9;
    game.vm.seed = 1234;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 9 && game.vm.seed == 1234);
    battle_clear();
}

/* 7e76:0d36 (0x93, the Mace of Disruption; event 4; applied_only). An undead target (+0xc7 & 0x20) takes the damage word
 * doubled, no draw. Else the target is killed ("is disrupted", status 8) when its +0x5c word is not 0, or when it holds 0xc6
 * and a d2 comes up 1 (drawn only then; a 2 leaves the word test). Otherwise nothing. A removal does nothing. A NULL target
 * is read through NULL: a stop. */
static void test_weapons_disrupt(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(a, 0x93, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    /* Undead: doubled, no draw, no kill. */
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 0, 0x20);
    cok_combat_set_field_word(R, t->record, COK_FIELD_UNDEAD, 1);
    game.effects.rolls.amount16 = 7;
    game.vm.seed = 99;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 14 && game.vm.seed == 99 && !LOGGED("is disrupted"));
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) != 8);
    /* A removal of the mace on the same undead: nothing (applied_only). */
    game.effects.rolls.amount16 = 7;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, cok_character_find_effect(a, 0x93), 0x93) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 7 && game.vm.seed == 99);
    battle_clear();
    /* Neither (no 0xc6, a +0x5c word of 0): nothing, and no draw. */
    duel(&a, &t);
    CHECK(cok_character_add_effect(a, 0x93, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    game.effects.rolls.amount16 = 7;
    game.vm.seed = 99;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 7 && game.vm.seed == 99 && !LOGGED("is disrupted"));
    battle_clear();
    /* A +0x5c word not 0 (no 0xc6): killed, no draw. */
    duel(&a, &t);
    CHECK(cok_character_add_effect(a, 0x93, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    cok_combat_set_field_word(R, t->record, COK_FIELD_UNDEAD, 1);
    game.effects.rolls.amount16 = 7;
    game.vm.seed = 99;
    /* Outside a battle first: nothing. */
    game.vm.mode = 0;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is disrupted") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) != 8);
    game.vm.mode = 5;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is disrupted") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 8);
    battle_clear();
    /* 0xc6 held: a d2 of 1 kills (no word test needed); a 2 with a 0 word does not, the draw is made either way. */
    static const struct { unsigned d2; bool word; bool killed; } cases[] = {
        {1, false, true}, {2, false, false}, {2, true, true},
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        duel(&a, &t);
        CHECK(cok_character_add_effect(a, 0x93, 0, 0, false) != NULL);
        CHECK(cok_character_add_effect(t, 0xc6, 0, 0, false) != NULL);
        game.vm.mode = 5;
        game.vm.character = a->record;
        a->combat->target = t->record;
        if (cases[i].word) cok_combat_set_field_word(R, t->record, COK_FIELD_UNDEAD, 1);
        uint32_t seed = seed_from(1, (const unsigned[]){2, cases[i].d2, cases[i].d2});
        uint32_t after = seed;
        cok_dice(&after, 1, 2);
        game.effects.rolls.amount16 = 7;
        game.vm.seed = seed;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
        /* The kill's text draws its own frames, so the draw of the d2 is checked where nothing is killed. */
        CHECK((cases[i].killed || game.vm.seed == after) && game.effects.rolls.amount16 == 7);
        CHECK(LOGGED("is disrupted") == cases[i].killed);
        CHECK((cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 8) == cases[i].killed);
        battle_clear();
    }
    /* No combat target: the holder's combat record's target is read through NULL, a stop. */
    duel(&a, &t);
    CHECK(cok_character_add_effect(a, 0x93, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0d60") != NULL);
    battle_clear();
}

/* 7e76:0ded (0xc8, the Footman's Dragonlance; event 4; no flag test). A dragon (+0xc8 & 0x80) takes the holder's hit points as
 * the damage word; another target is unchanged. Outside a battle nothing. A NULL target is read through NULL: a stop. */
static void test_weapons_lance(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(a, 0xc8, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    cok_field_set8(R->character, a->record, COK_FIELD_HIT_POINTS, 17);
    /* A dragon: the holder's hit points, no draw. */
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 0x80);
    game.effects.rolls.amount16 = 5;
    game.vm.seed = 99;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 17 && game.vm.seed == 99);
    /* Not a dragon (the other flag byte's 0x20 set, the dragon's bit clear): unchanged. */
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 0x20);
    game.effects.rolls.amount16 = 5;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 5);
    /* Outside a battle: nothing. */
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 0x80);
    game.vm.mode = 0;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 5);
    game.vm.mode = 5;
    /* No target: a stop. */
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0df9") != NULL);
    battle_clear();
}

/* 7e76:0e24 (0xd6, the Long Sword +3 Dragon Slayer; events 4 and 0x0b, no flag test). The holder selected (event 4) with a
 * dragon target: 3d12 + the strength damage bonus + 6 (three draws), or with the target holding 0x54 (the RED DRAGON's
 * breath) 6 more on the word (no draw). Not a dragon: nothing. The holder not selected (event 0x0b, the selected member the
 * attacker): a dragon selected adds 3 to the attack roll. */
static void test_weapons_slayer(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 18);
    CHECK(cok_character_add_effect(a, 0xd6, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    int8_t sdam = 0;
    char why[200];
    CHECK(cok_character_strength_bonus(a->record, R, true, &sdam, why, sizeof why));
    CHECK(sdam != 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 0x80);
    /* A dragon without 0x54: 3d12 + the strength damage bonus + 6 (three draws), the attack roll unchanged. */
    uint32_t x = 1234;
    uint8_t three = cok_dice(&x, 3, 12);
    game.effects.rolls.amount16 = 0;
    game.effects.rolls.attack_roll = 10;
    game.vm.seed = 1234;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == three + sdam + 6 && game.vm.seed == x);
    CHECK(game.effects.rolls.attack_roll == 10);
    /* Outside a battle: nothing, no draw. */
    game.vm.mode = 0;
    game.effects.rolls.amount16 = 5;
    game.vm.seed = 1234;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 5 && game.vm.seed == 1234);
    game.vm.mode = 5;
    /* With 0x54 on the dragon: 6 more on the word, no draw. */
    CHECK(cok_character_add_effect(t, 0x54, 0, 0, false) != NULL);
    game.effects.rolls.amount16 = 5;
    game.vm.seed = 1234;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 11 && game.vm.seed == 1234);
    clear_effect(t, 0x54);
    /* Not a dragon: nothing, no draw. */
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 0);
    game.effects.rolls.amount16 = 5;
    game.vm.seed = 1234;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 5 && game.vm.seed == 1234);
    battle_clear();
    /* Event 0x0b on the holder (the target here, not selected): the selected a dragon adds 3 to the attack roll. */
    duel(&a, &t);
    CHECK(cok_character_add_effect(t, 0xd6, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    cok_field_set8_at(R->character, a->record, COK_FIELD_CREATURE_FLAGS, 1, 0x80);
    game.effects.rolls.attack_roll = 10;
    game.effects.rolls.amount16 = 5;
    game.vm.seed = 1234;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0b) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.attack_roll == 13 && game.effects.rolls.amount16 == 5 && game.vm.seed == 1234);
    /* The selected not a dragon: nothing. */
    cok_field_set8_at(R->character, a->record, COK_FIELD_CREATURE_FLAGS, 1, 0);
    game.effects.rolls.attack_roll = 10;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, t, 0x0b) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.attack_roll == 10);
    /* No selected member, the holder not selected: read through NULL, a stop. */
    game.vm.character = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, t, 0x0b) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0eaa") != NULL);
    battle_clear();
}

/* 7e76:0b74 (0x73, the vorpal Long Sword; event 2; applied_only). In a battle on a critical (rolls.critical), a target
 * without +0xc8 & 0x20 is beheaded: "is beheaded", status 6. With the bit, no critical, a removal, outside a battle: nothing.
 * A NULL target is read through NULL: a stop. */
static void test_weapons_vorpal(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    CHECK(cok_character_add_effect(a, 0x73, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    game.effects.rolls.critical = true;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is beheaded") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 6);
    battle_clear();
    /* The immune (+0xc8 & 0x20): nothing. */
    duel(&a, &t);
    CHECK(cok_character_add_effect(a, 0x73, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    game.effects.rolls.critical = true;
    cok_field_set8_at(R->character, t->record, COK_FIELD_CREATURE_FLAGS, 1, 0x20);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is beheaded") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) != 6);
    battle_clear();
    /* No critical: nothing. */
    duel(&a, &t);
    CHECK(cok_character_add_effect(a, 0x73, 0, 0, false) != NULL);
    game.vm.mode = 5;
    game.vm.character = a->record;
    a->combat->target = t->record;
    game.effects.rolls.critical = false;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is beheaded") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) != 6);
    /* A removal on a critical: nothing (applied_only). */
    game.effects.rolls.critical = true;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, cok_character_find_effect(a, 0x73), 0x73) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is beheaded") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) != 6);
    /* Outside a battle: nothing. */
    game.vm.mode = 0;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("is beheaded"));
    game.vm.mode = 5;
    /* No target: read through NULL, a stop (the removal above took the node; it is added again). */
    CHECK(cok_character_add_effect(a, 0x73, 0, 0, false) != NULL);
    a->combat->target = NULL;
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0b9f") != NULL);
    battle_clear();
}

/* part 38c: the GORGON's stone breath (dqk 78e4:425b, 0xcb; ev 0x0e). The holder d (breath_set: side 1 at 6, 5, the
 * selected member) and the party members b (4, 5) and c (3, 5). A save is made by gorgon_made (type 1 at 0, type 0 at
 * 21: a save of the wrong type fails) or forced to fail (sea_fail, effect 0x76). The aim draws, so the seeds are searched
 * where the aim finds both b and c, as breath_seed does. */

/* A type-1 save that is made (any roll but 1), with every other type's save (0, 2, 3, 4) at 21 so no other type is made. */
static void gorgon_made(cok_character *x)
{
    cok_field_set8_at(R->character, x->record, COK_FIELD_SAVING_THROW, 1, 0);
    cok_field_set8_at(R->character, x->record, COK_FIELD_SAVING_THROW, 0, 21);
    cok_field_set8_at(R->character, x->record, COK_FIELD_SAVING_THROW, 2, 21);
    cok_field_set8_at(R->character, x->record, COK_FIELD_SAVING_THROW, 3, 21);
    cok_field_set8_at(R->character, x->record, COK_FIELD_SAVING_THROW, 4, 21);
    cok_field_set8(R->character, x->record, COK_FIELD_SAVE_BONUS, 0);
}

/* The first seed (from 1) at which the breath of value 4 (round 0, the GORGON's 0xcb) says "breathes" with both b and c
 * found, c's save failed (sea_fail) and b's made (gorgon_made) or failed (sea_fail) as want_b_made says. */
static uint32_t gorgon_seed(bool want_b_made)
{
    for (uint32_t s = 1; s <= 2000; ++s) {
        cok_character *b, *c;
        cok_effect *n;
        cok_character *d = breath_set(&b, &c, 0xcb, 4, &n);
        if (want_b_made) gorgon_made(b);
        else sea_fail(b);
        sea_fail(c);
        game.vm.seed = s;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("breathes") && game.spell_target_count == 2) return s;
    }
    CHECK(!"no seed in 1..2000 finds both targets under the breath");
    return 0;
}

/* The breath (value 4, round 0): the value is spent to 3, "breathes" (the aim finds both), the turn ends (initiative 0),
 * the images flag is clear, the damage type is 0. b's type-1 save is made: nothing happens to b. c's save fails: c is
 * petrified ("is petrified by the gorgon's breath"), status 7, hit points 0. */
/* The seed after the aim's draws and the two saves' (seed gorgon_seed(true) finds). */
#define GORGON_SEED_AFTER 0xfdffd289u
static void test_gorgon_breath(void)
{
    uint32_t s = gorgon_seed(true);
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0xcb, 4, &n);
    gorgon_made(b);
    sea_fail(c);
    game.vm.seed = s;
    b_reset();
    game.effects.rolls.damage_type = 0x10; /* left by an earlier run: the breath sets 0 (DS:bebd) */
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("breathes") && game.spell_target_count == 2 && n->value == 3);
    CHECK(LOGGED("is petrified by the gorgon's breath") && !LOGGED("is Unaffected"));
    CHECK(cok_combat_field_word(R, c->record, COK_FIELD_STATUS) == 7 && hp_of(c) == 0);
    CHECK(cok_combat_field_word(R, b->record, COK_FIELD_STATUS) != 7 && hp_of(b) == 10);
    CHECK(d->combat->initiative == 0 && game.effects.rolls.images == 0 && game.effects.rolls.damage_type == 0);
    CHECK(game.vm.seed == GORGON_SEED_AFTER);
    /* b's save failed as well: both are petrified (status 7). */
    s = gorgon_seed(false);
    d = breath_set(&b, &c, 0xcb, 4, &n);
    sea_fail(b);
    sea_fail(c);
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(count_of("is petrified by the gorgon's breath") == 2);
    CHECK(cok_combat_field_word(R, b->record, COK_FIELD_STATUS) == 7 && cok_combat_field_word(R, c->record, COK_FIELD_STATUS) == 7);
    CHECK(d->combat->initiative == 0 && game.effects.rolls.images == 0);
    battle_clear();
}

/* The cone's reach: a fourth party member E five cells along the line (1, 5), beyond b and c, is in the breath's cone
 * (width 2, length 6), and stoned by its failed save. The seed is the first at which the aim finds all three with its
 * spell cell off E (the aim on E walks the cone to E whatever the length: the cone's reach is then not tested). */
static void test_gorgon_cone(void)
{
    cok_character *b, *c, *e = NULL;
    cok_effect *n;
    uint32_t s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        cok_character *d = breath_set(&b, &c, 0xcb, 4, &n);
        e = record('E', 0, 0);
        place(e, 1, 5);
        cok_field_set8(R->character, e->record, COK_FIELD_ACTIVE, 1);
        cok_field_set8(R->character, e->record, COK_FIELD_ICON, ICON_SLOT);
        cok_field_set8_at(R->character, e->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
        cok_field_set8_at(R->character, e->record, COK_FIELD_SAVING_THROW, 3, 10);
        cok_field_set8(R->character, e->record, COK_FIELD_HIT_POINTS, 10);
        gorgon_made(b);
        sea_fail(c);
        sea_fail(e);
        game.vm.seed = t;
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("breathes") && game.spell_target_count == 3 && game.spell_x != 1) s = t;
    }
    CHECK(s != 0);
    cok_character *d = breath_set(&b, &c, 0xcb, 4, &n);
    e = record('E', 0, 0);
    place(e, 1, 5);
    cok_field_set8(R->character, e->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, e->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8_at(R->character, e->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
    cok_field_set8_at(R->character, e->record, COK_FIELD_SAVING_THROW, 3, 10);
    cok_field_set8(R->character, e->record, COK_FIELD_HIT_POINTS, 10);
    gorgon_made(b);
    sea_fail(c);
    sea_fail(e);
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(game.spell_target_count == 3 && cok_combat_field_word(R, e->record, COK_FIELD_STATUS) == 7);
    CHECK(cok_combat_field_word(R, b->record, COK_FIELD_STATUS) != 7 && d->combat->initiative == 0);
    battle_clear();
}

/* The value 0 breathes nothing: no draw, no words, the images flag never set, the turn kept. */
static void test_gorgon_spent(void)
{
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0xcb, 0, &n);
    game.vm.seed = 77;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == 77 && !LOGGED("breathes") && n->value == 0);
    CHECK(d->combat->initiative == 5 && game.effects.rolls.images == 0);
    battle_clear();
}

/* A combatant of the GORGON's own side in the cone (c, side 1) cancels the breath: the value is spent (4 to 3), no words, no
 * save, the turn kept, the images flag clear. */
static void test_gorgon_ally(void)
{
    cok_character *b, *c;
    cok_effect *n;
    uint32_t s = 0;
    for (uint32_t t = 1; t <= 2000 && s == 0; ++t) {
        cok_character *d = breath_set(&b, &c, 0xcb, 4, &n);
        set_side(c, 1);
        game.vm.seed = t;
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        if (game.spell_target_count == 2) s = t;
    }
    CHECK(s != 0);
    cok_character *d = breath_set(&b, &c, 0xcb, 4, &n);
    set_side(c, 1);
    sea_fail(c);
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("breathes") && !LOGGED("petrified") && n->value == 3);
    CHECK(cok_combat_field_word(R, c->record, COK_FIELD_STATUS) != 7 && d->combat->initiative == 5);
    CHECK(game.effects.rolls.images == 0);
    battle_clear();
}

/* The aim finds no enemy (b and c on the GORGON's side): the value is spent (4 to 3) before the aim, nothing else is said, the
 * turn kept, the images flag clear. */
static void test_gorgon_no_aim(void)
{
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0xcb, 4, &n);
    set_side(b, 1);
    set_side(c, 1);
    game.vm.seed = 77;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("breathes") && n->value == 3 && d->combat->initiative == 5);
    CHECK(game.effects.rolls.images == 0);
    battle_clear();
}

/* part 38e: the stoning and paralysing gazes (0x3a, with the aim by spell 0x82; 0x72, by Charm Person; ev 0x0e; repo tests
 * only). The holder gazes_g (a monster, side 1) and the victim gazes_v (a party member, side 0) at vx, vy, the holder in its
 * cell at 5, 5. Both of them have their type 1 save set to the same value (0 for a made save, 0xff for a failed one, unless
 * the d20 is a natural 20). */
static cok_character *gazes_g, *gazes_v;

static void gazes_set(int8_t vx, int8_t vy, uint8_t id, cok_effect **node)
{
    const cok_character_layout *L = R->character;
    battle_clear();
    gazes_g = record('G', 1, 0);
    gazes_v = record('V', 0, 0);
    place(gazes_g, 5, 5);
    place(gazes_v, vx, vy);
    cok_field_set8(L, gazes_g->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, gazes_v->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, gazes_g->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(L, gazes_v->record, COK_FIELD_ICON, ICON_SLOT);
    cok_field_set8(L, gazes_v->record, COK_FIELD_HIT_POINTS, 30);
    cok_field_set8(L, gazes_v->record, COK_FIELD_MAX_HIT_POINTS, 30);
    /* Charm Person's aim takes a size 1 target with +0xc8 bit 2 (test_undead_d_gaze). */
    cok_field_set8_at(L, gazes_v->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
    cok_field_set8(L, gazes_v->record, COK_FIELD_SIZE, 1);
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, ICON_SLOT));
    game.vm.mode = 5;
    game.vm.character = gazes_g->record;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
    game.effects.rolls.round = 0;
    game.effects.rolls.images = 0;
    game.effects.rolls.damage_type = 0;
    game.effects.rolls.amount16 = 0;
    game.effects.rolls.pending = 0;
    game.spell_targets[1] = gazes_v; /* DS:c5e3 as left by an earlier aim: never a freed record */
    gazes_g->combat->initiative = 5;
    *node = cok_character_add_effect(gazes_g, id, 0, 0, false);
    CHECK(*node != NULL);
}

/* The first seed (from 1) at which the gaze (id, ev 0x0e) on the victim is done (its aim picks the victim) and its first save
 * comes out made (or failed, as wanted) with "gazes..." said. extra_g and extra_v (0 for none) are ids added to the holder
 * and to the victim first. The fixture is left set up at that seed. */
static uint32_t gazes_seed(uint8_t id, uint8_t extra_g, uint8_t extra_v, int8_t vx, int8_t vy, bool made)
{
    for (uint32_t s = 1; s <= 2000; ++s) {
        cok_effect *n;
        gazes_set(vx, vy, id, &n);
        if (extra_g != 0) CHECK(cok_character_add_effect(gazes_g, extra_g, 0, 0, false) != NULL);
        if (extra_v != 0) CHECK(cok_character_add_effect(gazes_v, extra_v, 0, 0, false) != NULL);
        cok_field_set8_at(R->character, gazes_g->record, COK_FIELD_SAVING_THROW, 1, made ? 0 : 0xff);
        cok_field_set8_at(R->character, gazes_v->record, COK_FIELD_SAVING_THROW, 1, made ? 0 : 0xff);
        game.vm.seed = s;
        game.effects.rolls.save_roll = 0; /* a save that runs sets its roll, never 0 */
        CHECK(cok_effects_dispatch(&game.effects, gazes_g, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("gazes...") && game.effects.rolls.save_made == made) return s;
    }
    CHECK(!"no seed in 1..2000 gives the gaze with that save");
    return 0;
}

/* 78e4:0b50 (0x3a): the aim by spell 0x82 on the victim, a failed type 1 save: "gazes...", the missile, the victim "is turned
 * to stone" (status 7). A made save: nothing. A victim holding 0x7e or 0x4f keeps a failed save from stoning it. The damage
 * type is not written (0x3a's row leaves DS:bebd as it was). */
static void test_gazes_stone(void)
{
    (void)gazes_seed(0x3a, 0, 0, 4, 5, false);
    CHECK(LOGGED("gazes...") && LOGGED("is turned to stone"));
    CHECK(cok_combat_field_word(R, gazes_v->record, COK_FIELD_STATUS) == 7);
    CHECK(game.effects.rolls.damage_type == 0 && !breath_turn_ended(gazes_g));
    battle_clear();

    (void)gazes_seed(0x3a, 0, 0, 4, 5, true);
    CHECK(LOGGED("gazes...") && !LOGGED("is turned to stone"));
    CHECK(cok_combat_field_word(R, gazes_v->record, COK_FIELD_STATUS) != 7);
    battle_clear();

    static const uint8_t immune[] = {0x7e, 0x4f};
    for (unsigned k = 0; k < sizeof immune; ++k) {
        (void)gazes_seed(0x3a, 0, immune[k], 4, 5, false);
        CHECK(LOGGED("gazes...") && !LOGGED("is turned to stone") && game.effects.rolls.save_roll != 0);
        CHECK(cok_character_find_effect(gazes_v, immune[k]) != NULL);
        CHECK(cok_combat_field_word(R, gazes_v->record, COK_FIELD_STATUS) != 7);
        battle_clear();
    }

    /* The save's type 1 and bonus 0: a seed whose first save has a d20 of 2 to 19 (drawn after the aim's draws and the
     * missile's three). The victim's type 1 value is that d20 plus 1, every other type's 0: a bonus of 3, or any other
     * type, would make the save; type 1 with bonus 0 fails it, and the victim is stoned. */
    uint32_t s = 0;
    uint8_t roll = 0;
    for (uint32_t k = 1; k <= 2000 && roll == 0; ++k) {
        cok_effect *n;
        bool done;
        gazes_set(4, 5, 0x3a, &n);
        game.vm.seed = k;
        CHECK(queen_targets(&game, gazes_g, 0x82, true, &done));
        if (!done || game.spell_targets[1] != gazes_v) continue;
        uint32_t want = game.vm.seed;
        for (unsigned j = 0; j < 3; ++j) (void)cok_dice(&want, 1, 20);
        uint8_t d = cok_dice(&want, 1, 20);
        if (d < 2 || d >= 19) continue;
        s = k;
        roll = d;
    }
    CHECK(roll != 0);
    battle_clear();
    cok_effect *n;
    gazes_set(4, 5, 0x3a, &n);
    for (unsigned type = 0; type < 5; ++type)
        cok_field_set8_at(R->character, gazes_v->record, COK_FIELD_SAVING_THROW, type, type == 1 ? roll + 1 : 0);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, gazes_g, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gazes...") && game.effects.rolls.save_roll == roll && game.effects.rolls.save_type == 1);
    CHECK(!game.effects.rolls.save_made && LOGGED("is turned to stone"));
    CHECK(cok_combat_field_word(R, gazes_v->record, COK_FIELD_STATUS) == 7);
    battle_clear();
}

/* 78e4:0b50's reflection: the holder with 0x3b and the victim with 0x48 ("reflects it!", said by the victim; the missile back),
 * so the holder is the one saved and stoned on a failure. Only one of the two: no reflection, the victim is stoned. */
static void test_gazes_mirror(void)
{
    (void)gazes_seed(0x3a, 0x3b, 0x48, 4, 5, false);
    CHECK(LOGGED("reflects it!") && LOGGED("is turned to stone"));
    CHECK(cok_combat_field_word(R, gazes_g->record, COK_FIELD_STATUS) == 7);
    CHECK(cok_combat_field_word(R, gazes_v->record, COK_FIELD_STATUS) != 7);
    battle_clear();

    (void)gazes_seed(0x3a, 0x3b, 0, 4, 5, false);
    CHECK(!LOGGED("reflects it!") && LOGGED("is turned to stone"));
    CHECK(cok_combat_field_word(R, gazes_v->record, COK_FIELD_STATUS) == 7);
    battle_clear();

    (void)gazes_seed(0x3a, 0, 0x48, 4, 5, false);
    CHECK(!LOGGED("reflects it!") && LOGGED("is turned to stone"));
    CHECK(cok_combat_field_word(R, gazes_v->record, COK_FIELD_STATUS) == 7);
    CHECK(cok_combat_field_word(R, gazes_g->record, COK_FIELD_STATUS) != 7);
    battle_clear();
}

/* 78e4:1c12 (0x72): the aim by Charm Person, a failed type 1 save with bonus 3: "gazes...", 0x34 for 10 minutes, value 0x0c,
 * flag 0 ("paralyzed"); the damage type 0x10 is left in DS:bebd. A made save, or a victim holding 0x7e (saved after a failed
 * one): "is Unaffected", no 0x34. The bonus counts: a made save whose value is the save roll itself (the d20 plus 3). */
static void test_gazes_paralyse(void)
{
    cok_effect *n;
    (void)gazes_seed(0x72, 0, 0, 4, 5, false);
    cok_effect *p = cok_character_find_effect(gazes_v, 0x34);
    CHECK(LOGGED("gazes...") && LOGGED("paralyzed") && p != NULL);
    CHECK(p != NULL && p->duration == 10 && p->value == 0x0c && !p->on_remove);
    CHECK(game.effects.rolls.damage_type == 0x10 && !breath_turn_ended(gazes_g));
    battle_clear();

    (void)gazes_seed(0x72, 0, 0, 4, 5, true);
    CHECK(LOGGED("Unaffected") && cok_character_find_effect(gazes_v, 0x34) == NULL);
    battle_clear();

    (void)gazes_seed(0x72, 0, 0x7e, 4, 5, false);
    CHECK(LOGGED("Unaffected") && cok_character_find_effect(gazes_v, 0x34) == NULL && game.effects.rolls.save_roll != 0);
    CHECK(cok_character_find_effect(gazes_v, 0x7e) != NULL);
    /* 0x7e's save (78e4:2117, event 0x0c) sees the type 0x10 written at 1c59 before the save: its roll is 0x14. */
    CHECK(game.effects.rolls.save_roll == 0x14);
    battle_clear();

    /* The bonus: a seed whose first save fails with a roll of 2 to 19 (the d20 of the save, drawn after the aim's draws and the
     * missile's three, as test_spiders_gaze counts them). The save roll is that d20 plus 3, so a victim whose value is the save
     * roll plus 3 saves ("is Unaffected", no 0x34); a bonus of 0 would fail it. */
    uint32_t s = 0;
    uint8_t roll = 0;
    for (uint32_t k = 1; k <= 2000 && roll == 0; ++k) {
        bool done;
        gazes_set(4, 5, 0x72, &n);
        game.vm.seed = k;
        CHECK(queen_targets(&game, gazes_g, 0x0a, true, &done));
        if (!done || game.spell_targets[1] != gazes_v) continue;
        uint32_t want = game.vm.seed;
        for (unsigned j = 0; j < 3; ++j) (void)cok_dice(&want, 1, 20);
        uint8_t d = cok_dice(&want, 1, 20);
        if (d < 2 || d == 20) continue;
        gazes_set(4, 5, 0x72, &n);
        cok_field_set8_at(R->character, gazes_v->record, COK_FIELD_SAVING_THROW, 1, 0xff);
        game.vm.seed = k;
        game.effects.rolls.save_roll = 0;
        CHECK(cok_effects_dispatch(&game.effects, gazes_g, 0x0e) && game.vm.status == COK_ECL_OK);
        if (LOGGED("gazes...") && !game.effects.rolls.save_made && game.effects.rolls.save_roll == d + 3) {
            s = k;
            roll = d;
        }
    }
    CHECK(roll != 0);
    battle_clear();
    gazes_set(4, 5, 0x72, &n);
    cok_field_set8_at(R->character, gazes_v->record, COK_FIELD_SAVING_THROW, 1, roll + 3);
    game.vm.seed = s;
    CHECK(cok_effects_dispatch(&game.effects, gazes_g, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_made && LOGGED("Unaffected") && cok_character_find_effect(gazes_v, 0x34) == NULL);
    battle_clear();

    /* The reflection: the holder with 0x3b and the victim with 0x48 reflect the paralysis: the holder is paralysed. */
    (void)gazes_seed(0x72, 0x3b, 0x48, 4, 5, false);
    CHECK(LOGGED("reflects it!") && LOGGED("paralyzed"));
    CHECK(cok_character_find_effect(gazes_g, 0x34) != NULL && cok_character_find_effect(gazes_v, 0x34) == NULL);
    battle_clear();
}

/* The ally case and the aim not done (both ids): the victim on the holder's side is never gazed at (the side test), and an
 * aim that finds no one (the victim in a corner) says nothing and draws only the aim's draws. Removing the node does
 * nothing, and no draw. A NULL target 1 read by the side test is a stop, cited. */
static void test_gazes_ally(void)
{
    static const struct { uint8_t id; const char *cite; uint8_t spell; } cases[] = {
        {0x3a, "dqk 78e4:0b77", 0x82}, {0x72, "dqk 78e4:1c39", 0x0a},
    };
    for (unsigned k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_effect *n;
        bool done;
        /* An ally: the victim on the holder's side (1), no aim draw kept beyond the aim's. */
        gazes_set(4, 5, cases[k].id, &n);
        cok_field_set8(R->character, gazes_v->record, COK_FIELD_ACTIVE, 1);
        set_side(gazes_v, 1);
        game.vm.seed = 1234;
        CHECK(queen_targets(&game, gazes_g, cases[k].spell, true, &done));
        uint32_t after = game.vm.seed;
        gazes_set(4, 5, cases[k].id, &n);
        set_side(gazes_v, 1);
        game.vm.seed = 1234;
        CHECK(cok_effects_dispatch(&game.effects, gazes_g, 0x0e) && game.vm.status == COK_ECL_OK);
        CHECK(!LOGGED("gazes...") && !LOGGED("is turned to stone") && !LOGGED("paralyzed"));
        CHECK(game.vm.seed == after);
        battle_clear();

        /* No one listed: the victim in the corner with +0xc8 bit 2 clear (no worth to Charm Person), not done: nothing said,
         * the aim's draws only. */
        gazes_set(0, 0, cases[k].id, &n);
        cok_field_set8_at(R->character, gazes_v->record, COK_FIELD_CREATURE_FLAGS, 1, 0);
        game.vm.seed = 1234;
        CHECK(queen_targets(&game, gazes_g, cases[k].spell, true, &done) && !done);
        uint32_t none = game.vm.seed;
        gazes_set(0, 0, cases[k].id, &n);
        cok_field_set8_at(R->character, gazes_v->record, COK_FIELD_CREATURE_FLAGS, 1, 0);
        game.vm.seed = 1234;
        CHECK(cok_effects_dispatch(&game.effects, gazes_g, 0x0e) && game.vm.status == COK_ECL_OK);
        CHECK(!LOGGED("gazes...") && game.vm.seed == none);
        battle_clear();

        /* The same with target 1 NULL: the side test reads it through NULL, a stop cited. */
        gazes_set(0, 0, cases[k].id, &n);
        cok_field_set8_at(R->character, gazes_v->record, COK_FIELD_CREATURE_FLAGS, 1, 0);
        game.spell_targets[1] = NULL;
        game.vm.seed = 1234;
        CHECK(!cok_effects_dispatch(&game.effects, gazes_g, 0x0e) && game.vm.status == COK_ECL_UNDEFINED);
        CHECK(strstr(game.error, cases[k].cite) != NULL);
        game.vm.status = COK_ECL_OK;
        game.error[0] = '\0';
        battle_clear();

        /* Removing: nothing, no draw. */
        gazes_set(4, 5, cases[k].id, &n);
        n->on_remove = true;
        uint32_t keep = 77;
        game.vm.seed = keep;
        CHECK(cok_effects_remove(&game.effects, gazes_g, n, cases[k].id) && game.vm.status == COK_ECL_OK);
        CHECK(game.vm.seed == keep && !LOGGED("gazes..."));
        battle_clear();
    }
}

/* The side test itself (78e4:0b77, 1c39): the aim's caster is the selected member (DS:ad67), the side test the holder's.
 * With the victim selected, its aim picks the holder (on the other side from the victim); target 1 is then on the
 * holder's own side, so nothing is done: nothing said, no draw past the aim's, no save. */
static void test_gazes_side(void)
{
    static const struct { uint8_t id, spell; } cases[] = {{0x3a, 0x82}, {0x72, 0x0a}};
    for (unsigned k = 0; k < sizeof cases / sizeof *cases; ++k) {
        cok_effect *n;
        uint32_t s = 0, after = 0;
        for (uint32_t q = 1; q <= 2000 && s == 0; ++q) {
            bool done;
            gazes_set(4, 5, cases[k].id, &n);
            cok_field_set8_at(R->character, gazes_g->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
            cok_field_set8(R->character, gazes_g->record, COK_FIELD_SIZE, 1);
            game.vm.character = gazes_v->record;
            game.vm.seed = q;
            CHECK(queen_targets(&game, gazes_v, cases[k].spell, true, &done));
            if (done && game.spell_targets[1] == gazes_g) {
                s = q;
                after = game.vm.seed;
            }
        }
        CHECK(s != 0);
        battle_clear();
        gazes_set(4, 5, cases[k].id, &n);
        cok_field_set8_at(R->character, gazes_g->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
        cok_field_set8(R->character, gazes_g->record, COK_FIELD_SIZE, 1);
        game.vm.character = gazes_v->record;
        game.vm.seed = s;
        game.effects.rolls.save_roll = 0;
        CHECK(cok_effects_dispatch(&game.effects, gazes_g, 0x0e) && game.vm.status == COK_ECL_OK);
        CHECK(game.spell_targets[1] == gazes_g && !LOGGED("gazes...") && game.vm.seed == after);
        CHECK(game.effects.rolls.save_roll == 0 && game.effects.rolls.damage_type == 0);
        CHECK(cok_character_find_effect(gazes_g, 0x34) == NULL);
        CHECK(cok_combat_field_word(R, gazes_g->record, COK_FIELD_STATUS) != 7);
        battle_clear();
    }
}

/* part 38f: the saving throws of a touch's target: type's value, the others 21 (failed by any roll). */
static void touch_save(cok_character *x, uint8_t type, uint8_t value)
{
    for (unsigned j = 0; j < 5; ++j) cok_field_set8_at(R->character, x->record, COK_FIELD_SAVING_THROW, j, 21);
    cok_field_set8_at(R->character, x->record, COK_FIELD_SAVING_THROW, type, value);
    cok_field_set8(R->character, x->record, COK_FIELD_SAVE_BONUS, 0);
}

/* 7e76:069f (0x41, the stone touch; ev 2, 3; applied_only): a failed type 1 save (a d20 of 10 against 11) turns the
 * target to stone, status 7, "is turned to stone" (cok_combat_kill). A made save (12) adds nothing, one draw. No combat
 * record: nothing, no draw (the block is tested). A NULL target is read through NULL by the save: undefined, cited
 * (06d1). A removal does nothing. Mutants: the save's type 4; the save's bonus 2; the stone's status 6; applied_only
 * dropped; the block test dropped. */
static void test_touch_stone(void)
{
    cok_character *a, *t;
    const cok_character_layout *L = R->character;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    touch_save(t, 1, 11);
    CHECK(cok_character_add_effect(a, 0x41, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.save_roll == 10 && game.effects.rolls.target == t->record);
    CHECK(LOGGED("is turned to stone") && cok_field_u8(L, t->record, COK_FIELD_STATUS) == 7);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_ACTIVE) == 0);
    battle_clear();

    /* A made save (a d20 of 12 against 11; a type 4 save would fail it): nothing said, the status kept, one draw. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    touch_save(t, 1, 11);
    CHECK(cok_character_add_effect(a, 0x41, 0, 0, false) != NULL);
    uint32_t s = seed_from(1, (const unsigned[]){20, 12, 12});
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == after_draws(s, 1, 20) && !LOGGED("stone") && cok_field_u8(L, t->record, COK_FIELD_STATUS) != 7);
    battle_clear();

    /* No combat record: nothing, no draw. */
    duel(&a, &t);
    game.vm.mode = 5;
    cok_combat_record *block = a->combat;
    touch_save(t, 1, 11);
    CHECK(cok_character_add_effect(a, 0x41, 0, 0, false) != NULL);
    a->combat = NULL;
    game.vm.seed = s = 9;
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x41, cok_character_find_effect(a, 0x41)) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == s && !LOGGED("stone"));
    a->combat = block;
    battle_clear();

    /* A NULL target: the save reads it through NULL (undefined, cited). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = NULL;
    CHECK(cok_character_add_effect(a, 0x41, 0, 0, false) != NULL);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "06d1") != NULL);
    battle_clear();

    /* Removed: nothing, no draw, no text (applied_only). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    touch_save(t, 1, 11);
    cok_effect *e = cok_character_add_effect(a, 0x41, 1, 0, true);
    CHECK(e != NULL);
    game.vm.seed = s = 5;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x41) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == s && !LOGGED("stone") && cok_field_u8(L, t->record, COK_FIELD_STATUS) != 7);
    battle_clear();
}

/* 7e76:0bc0 (0x81, the stunning touch; ev 2; applied_only): in a battle a failed type 1 save adds 0x82 to the target
 * for 3 minutes, value 0, flag 0, "is stunned" (148f:252c, kind 0, not saved; a d20 of 10 against 11). A made save (12)
 * adds nothing. Outside a battle, nothing and no draw. No combat record is read through NULL (cited, 0bd6); a NULL
 * target through NULL (cited, 0bef). A removal does nothing. Mutants: the minutes 0; the save's bonus 2; the save's
 * made case stuns; applied_only dropped; the mode test dropped. */
static void test_touch_stun(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    touch_save(t, 1, 11);
    CHECK(cok_character_add_effect(a, 0x81, 0, 0, false) != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 10, 10});
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    cok_effect *stunned = cok_character_find_effect(t, 0x82);
    CHECK(stunned != NULL && stunned->duration == 3 && stunned->value == 0 && !stunned->on_remove);
    CHECK(LOGGED("is stunned") && !LOGGED("is Unaffected"));
    battle_clear();

    /* A made save (a d20 of 12 against 11): no 0x82, one draw. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    touch_save(t, 1, 11);
    CHECK(cok_character_add_effect(a, 0x81, 0, 0, false) != NULL);
    uint32_t s = seed_from(1, (const unsigned[]){20, 12, 12});
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(t, 0x82) == NULL && game.vm.seed == after_draws(s, 1, 20) && !LOGGED("stunned"));
    battle_clear();

    /* Outside a battle: nothing, no draw. */
    duel(&a, &t);
    game.vm.mode = 0;
    a->combat->target = t->record;
    touch_save(t, 1, 11);
    CHECK(cok_character_add_effect(a, 0x81, 0, 0, false) != NULL);
    game.vm.seed = s = 11;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == s && cok_character_find_effect(t, 0x82) == NULL);
    battle_clear();

    /* No combat record: read through NULL (cited). */
    duel(&a, &t);
    game.vm.mode = 5;
    cok_combat_record *block = a->combat;
    a->combat = NULL;
    CHECK(cok_character_add_effect(a, 0x81, 0, 0, false) != NULL);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0bd6") != NULL);
    a->combat = block;
    battle_clear();

    /* A NULL target: the save reads it (undefined, cited). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = NULL;
    CHECK(cok_character_add_effect(a, 0x81, 0, 0, false) != NULL);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0bef") != NULL);
    battle_clear();

    /* Removed: nothing (applied_only). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    touch_save(t, 1, 11);
    cok_effect *e = cok_character_add_effect(a, 0x81, 1, 0, true);
    CHECK(e != NULL);
    game.vm.seed = s = 5;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x81) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == s && cok_character_find_effect(t, 0x82) == NULL);
    battle_clear();
}

/* 78e4:2128 (0x82, stunned; ev 7, the holder's turn at the menu or the computer's: the same event; no flag test): 51c2:0c11
 * ends the turn (initiative, spell, guard and movement cleared), with no draw. A removal ends it too (no flag test). No
 * combat record: nothing (cok_combat_end_turn is NULL-safe). Mutants: the turn's movement kept (no end). */
static void test_touch_stunned(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->initiative = 5;
    a->combat->spell = 3;
    a->combat->guarding = 1;
    a->combat->movement = 6;
    CHECK(cok_character_add_effect(a, 0x82, 0, 0, false) != NULL);
    uint32_t keep = game.vm.seed = 7;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 7) && game.vm.status == COK_ECL_OK);
    CHECK(a->combat->initiative == 0 && a->combat->spell == 0 && a->combat->guarding == 0 && a->combat->movement == 0);
    CHECK(game.vm.seed == keep);
    battle_clear();

    /* A removal ends the turn too. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->movement = 6;
    cok_effect *e = cok_character_add_effect(a, 0x82, 1, 0, true);
    CHECK(e != NULL);
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x82) && game.vm.status == COK_ECL_OK);
    CHECK(a->combat->movement == 0);
    battle_clear();

    /* No combat record: nothing. */
    duel(&a, &t);
    game.vm.mode = 5;
    cok_combat_record *block = a->combat;
    a->combat = NULL;
    cok_effect *n = cok_character_add_effect(a, 0x82, 0, 0, false);
    CHECK(n != NULL);
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x82, n) && game.vm.status == COK_ECL_OK);
    a->combat = block;
    battle_clear();
}

/* 78e4:24ae (0x8b, the bite; ev 2 and 3; no flag test): 7e76:05b9 with the bonus -2 (the row's value 0xfe), 37b's
 * COK_FX_QUEEN_POISON_BITE. A d20 of 12 is made for 0x40 (bonus 0, the spiders' test) and failed for 0x8b (10 against 11):
 * poisoned and killed (status 6), on each of events 2 and 3. A removal runs it too (no flag test). A NULL target is read
 * through NULL (cited, 05b9). Mutants: the bonus 0; the bonus -1; event 2 dropped from the list. */
static void test_touch_bite(void)
{
    cok_character *a, *t;
    const cok_character_layout *L = R->character;
    for (uint8_t ev = 2; ev <= 3; ++ev) {
        spiders_bite_duel(&a, &t, 0x8b);
        uint8_t sb = (uint8_t)cok_field_s8(L, t->record, COK_FIELD_SAVE_BONUS);
        game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, a, ev) && game.vm.status == COK_ECL_OK);
        CHECK(game.effects.rolls.save_roll == (uint8_t)(sb + 12 - 2));
        CHECK(LOGGED("is POISONED") && !LOGGED("is Unaffected"));
        CHECK(cok_field_u8(L, t->record, COK_FIELD_STATUS) == 6);
        battle_clear();
    }

    /* The same d20 for 0x40 (bonus 0) is made. */
    spiders_bite_duel(&a, &t, 0x40);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && LOGGED("is Unaffected"));
    battle_clear();

    /* A removal runs the bite too: a d20 of 12 is poisoned. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    touch_save(t, 0, 11);
    cok_effect *e = cok_character_add_effect(a, 0x8b, 1, 0, true);
    CHECK(e != NULL);
    game.vm.seed = seed_from(1, (const unsigned[]){20, 12, 12});
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x8b) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("is POISONED"));
    battle_clear();

    /* A NULL target: read through NULL (cited). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = NULL;
    CHECK(cok_character_add_effect(a, 0x8b, 0, 0, false) != NULL);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 2) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "05b9") != NULL);
    battle_clear();
}

/* 7e76:0985 (0x68, the shock; ev 3; no flag test): in a battle the holder's record and target are read with no test (a
 * NULL record is read through NULL: cited, 0995; a NULL target is nothing). The damage type is 9 (left), a type 4 save
 * with no bonus, then 4d6 (counted, rolls.dice 4) and 148f:2214 with kind 2: full on a failed save ("takes N points of
 * damage from Fire": type 9's text), half on a made one (d20s of 10 and 12 against 11). Outside a battle, nothing.
 * Mutants: the kind 0; the dice 3d6; the save type 1; the save's bonus 2. */
static void test_touch_shock(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    touch_save(t, 4, 11);
    CHECK(cok_character_add_effect(a, 0x68, 0, 0, false) != NULL);
    uint32_t s = seed_from(1, (const unsigned[]){20, 10, 10});
    uint32_t x = s;
    cok_dice(&x, 1, 20);
    unsigned sum = cok_dice(&x, 4, 6);
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == (int16_t)sum && game.effects.rolls.damage_type == 9);
    CHECK(game.effects.rolls.dice == 4 && LOGGED("from Fire"));
    battle_clear();

    /* A made save (12; a type 1 save would fail it): the dice halved, the same type. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    touch_save(t, 4, 11);
    CHECK(cok_character_add_effect(a, 0x68, 0, 0, false) != NULL);
    s = seed_from(1, (const unsigned[]){20, 12, 12});
    x = s;
    cok_dice(&x, 1, 20);
    sum = cok_dice(&x, 4, 6);
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == (int16_t)(sum / 2) && game.effects.rolls.dice == 4);
    battle_clear();

    /* A NULL target: nothing, no draw. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = NULL;
    CHECK(cok_character_add_effect(a, 0x68, 0, 0, false) != NULL);
    game.vm.seed = s = 13;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK && game.vm.seed == s);
    battle_clear();

    /* No combat record: read through NULL (cited). */
    duel(&a, &t);
    game.vm.mode = 5;
    cok_combat_record *block = a->combat;
    a->combat = NULL;
    CHECK(cok_character_add_effect(a, 0x68, 0, 0, false) != NULL);
    b_reset();
    CHECK(!cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0995") != NULL);
    a->combat = block;
    battle_clear();

    /* Outside a battle: nothing, no draw. */
    duel(&a, &t);
    game.vm.mode = 0;
    a->combat->target = t->record;
    CHECK(cok_character_add_effect(a, 0x68, 0, 0, false) != NULL);
    game.vm.seed = s = 17;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, a, 3) && game.vm.status == COK_ECL_OK && game.vm.seed == s);
    battle_clear();
}

/* 7e76:07c8 (0x4b, the giant bane; ev 4; applied_only): a giant target (creature flags' byte 1 with bit 1, +0xc8) takes
 * the damage word 6d6 counted plus the holder's strength damage bonus (177e:11f9, signed) and the attack roll goes up
 * by one. Not a giant (0, or bit 2 alone): nothing, no draw. No combat record: nothing. A NULL target is read through
 * NULL (cited, 07ee). A removal does nothing. Mutants: the giant bit 2; the bonus dropped; the bonus unsigned; the
 * attack roll not raised. */
static void test_touch_giant(void)
{
    cok_character *a, *t;
    const cok_character_layout *L = R->character;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_field_set8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1, 1);
    CHECK(cok_character_add_effect(a, 0x4b, 0, 0, false) != NULL);
    /* Strength 18 for a damage bonus (none at 0), so the bonus's sum is what the word holds. */
    cok_field_set8_at(L, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 18);
    int8_t bonus = 0;
    char why[200] = "";
    CHECK(cok_character_strength_bonus(a->record, R, true, &bonus, why, sizeof why));
    CHECK(bonus != 0);
    uint32_t s = 77, x = 77;
    unsigned sum = cok_dice(&x, 6, 6);
    game.vm.seed = s;
    game.effects.rolls.attack_roll = 20;
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x4b, cok_character_find_effect(a, 0x4b)) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == (int16_t)((int)sum + bonus) && game.effects.rolls.attack_roll == 21);
    CHECK(game.effects.rolls.dice == 6 && game.vm.seed == x);
    battle_clear();

    /* Strength 3: the bonus is negative and added signed (7e76:0811's cbw), not as a byte. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_field_set8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1, 1);
    CHECK(cok_character_add_effect(a, 0x4b, 0, 0, false) != NULL);
    cok_field_set8_at(L, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 3);
    CHECK(cok_character_strength_bonus(a->record, R, true, &bonus, why, sizeof why));
    CHECK(bonus < 0);
    s = 77;
    x = 77;
    sum = cok_dice(&x, 6, 6);
    game.vm.seed = s;
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x4b, cok_character_find_effect(a, 0x4b)) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == (int16_t)((int)sum + bonus));
    battle_clear();

    /* Bit 2 alone (not a giant): nothing, no draw. */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_field_set8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1, 2);
    CHECK(cok_character_add_effect(a, 0x4b, 0, 0, false) != NULL);
    game.effects.rolls.amount16 = 5;
    game.effects.rolls.attack_roll = 20;
    game.vm.seed = s = 21;
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x4b, cok_character_find_effect(a, 0x4b)) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 5 && game.effects.rolls.attack_roll == 20 && game.vm.seed == s);
    battle_clear();

    /* No combat record: nothing. */
    duel(&a, &t);
    game.vm.mode = 5;
    cok_combat_record *block = a->combat;
    a->combat = NULL;
    CHECK(cok_character_add_effect(a, 0x4b, 0, 0, false) != NULL);
    game.vm.seed = s = 23;
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x4b, cok_character_find_effect(a, 0x4b)) && game.vm.seed == s);
    a->combat = block;
    battle_clear();

    /* A NULL target: read through NULL (cited). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = NULL;
    CHECK(cok_character_add_effect(a, 0x4b, 0, 0, false) != NULL);
    b_reset();
    CHECK(!cok_effects_run(&game.effects, a, 0x4b, cok_character_find_effect(a, 0x4b)) &&
          game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "07ee") != NULL);
    battle_clear();

    /* Removed: nothing (applied_only). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_field_set8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1, 1);
    cok_effect *e = cok_character_add_effect(a, 0x4b, 1, 0, true);
    CHECK(e != NULL);
    game.vm.seed = s = 25;
    game.effects.rolls.attack_roll = 20;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x4b) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.seed == s && game.effects.rolls.attack_roll == 20);
    battle_clear();
}

/* 7e76:0d07 (0x91, plus three; no flag test): a target with bit 4 of its creature flags' byte 1 (+0xc8: a reptile) takes +3
 * on the damage word, both bytes. Other flags (0, 1, 2, 8, 0x0b: no bit 4) take nothing. Removal runs it too (no flag test).
 * No event list names 0x91 (queen_effect.c's note), so these run the handler alone. Outside a battle nothing. A NULL record
 * or target is read through NULL (cited, 0d17 and 0d25). Mutants: bit 1 for bit 4; +2; applied_only. */
static void test_touch_plus3(void)
{
    cok_character *a, *t;
    const cok_character_layout *L = R->character;
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_effect *node = cok_character_add_effect(a, 0x91, 0, 0, false);
    CHECK(node != NULL);
    cok_field_set8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1, 4);
    game.effects.rolls.amount16 = 5;
    game.effects.rolls.amount = 5;
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x91, node) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 8 && game.effects.rolls.amount == 8);
    static const uint8_t others[] = {0, 1, 2, 8, 0x0b};
    for (unsigned k = 0; k < sizeof others / sizeof *others; ++k) {
        cok_field_set8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1, others[k]);
        game.effects.rolls.amount16 = 5;
        game.effects.rolls.amount = 5;
        b_reset();
        CHECK(cok_effects_run(&game.effects, a, 0x91, node) && game.effects.rolls.amount16 == 5);
    }
    battle_clear();

    /* Removed: +3 too (no flag test). */
    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = t->record;
    cok_field_set8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1, 4);
    cok_effect *e = cok_character_add_effect(a, 0x91, 1, 0, true);
    CHECK(e != NULL);
    game.effects.rolls.amount16 = 5;
    game.effects.rolls.amount = 5;
    b_reset();
    CHECK(cok_effects_remove(&game.effects, a, e, 0x91) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.amount16 == 8);
    battle_clear();

    /* Outside a battle: nothing. */
    duel(&a, &t);
    game.vm.mode = 0;
    a->combat->target = t->record;
    cok_field_set8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1, 4);
    node = cok_character_add_effect(a, 0x91, 0, 0, false);
    CHECK(node != NULL);
    game.effects.rolls.amount16 = 5;
    b_reset();
    CHECK(cok_effects_run(&game.effects, a, 0x91, node) && game.effects.rolls.amount16 == 5);
    battle_clear();

    /* No combat record, then a NULL target: read through NULL (cited). */
    duel(&a, &t);
    game.vm.mode = 5;
    cok_combat_record *block = a->combat;
    a->combat = NULL;
    node = cok_character_add_effect(a, 0x91, 0, 0, false);
    CHECK(node != NULL);
    b_reset();
    CHECK(!cok_effects_run(&game.effects, a, 0x91, node) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0d17") != NULL);
    a->combat = block;
    battle_clear();

    duel(&a, &t);
    game.vm.mode = 5;
    a->combat->target = NULL;
    node = cok_character_add_effect(a, 0x91, 0, 0, false);
    CHECK(node != NULL);
    b_reset();
    CHECK(!cok_effects_run(&game.effects, a, 0x91, node) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.effects.error, "0d25") != NULL);
    battle_clear();
}

/* part 38h: the blade by form (dqk 78e4:1df6, 0x74; ev 4, the attacker's damage roll; no flag test). The strength is 3
 * (the damage bonus -1, the hit bonus -3, so a read of the hit's is seen), with the strength bonuses flag set. The form
 * (DS:b2ef, the swings of attack slot 1: combat.swings[1]) is driven through queen_effect.c's claws_blade
 * (cok_dark_queen_claws_for_test): the dice drawn, the word and the text "<name>+4" in the window (cells 0x17-0x26 by
 * rows 7-9: the cursor is left after the text, within them). */
static void claws_strength(cok_character *a)
{
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 3);
    cok_field_set8(R->character, a->record, COK_FIELD_STRENGTH_BONUSES, 1);
}

static void test_claws_forms(void)
{
    static const struct { uint8_t count, sides; const char *text; } forms[6] = {
        {1, 10, "Two-Handed Sword+4"}, {2, 4, "Bastard Sword+4"}, {1, 8, "Long Sword+4"},
        {1, 8, "Scimitar+4"},          {1, 4, "Dagger+4"},        {1, 6, "Spear+4"},
    };
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    claws_strength(a);
    for (unsigned f = 1; f <= 6; ++f) {
        unsigned top = 0;
        /* Enough seeds that each die's sides are seen at their top (a wrong sides count is caught). */
        for (uint32_t k = 0; k < 200; ++k) {
            const uint32_t s = k * 2654435761u + f;
            char text[41] = "junk";
            uint32_t p = s;
            const uint8_t d = cok_dice(&p, forms[f - 1].count, forms[f - 1].sides);
            if (d > top) top = d;
            game.vm.seed = s;
            game.vm.cursor = (cok_text_cursor){0, 0};
            game.effects.rolls.amount16 = 0;
            CHECK(cok_dark_queen_claws_for_test(&game, a, f, text) && game.vm.status == COK_ECL_OK);
            CHECK(game.vm.seed == after_draws(s, forms[f - 1].count, forms[f - 1].sides));
            CHECK((int)game.effects.rolls.amount16 == d - 1 + 4 && game.effects.rolls.amount == (uint8_t)(d + 3));
            CHECK(strcmp(text, forms[f - 1].text) == 0);
            CHECK(game.vm.cursor.x > 0x17 && game.vm.cursor.x <= 0x27 && game.vm.cursor.y >= 7 &&
                  game.vm.cursor.y <= 9);
        }
        CHECK(top == (unsigned)forms[f - 1].count * forms[f - 1].sides);
    }
    battle_clear();
}

/* Form 0 (a swing of slot 2) and 7: no draw, the word unchanged, the empty text (the window still drawn, cleared: the
 * cursor homed to its corner). */
static void test_claws_default(void)
{
    static const unsigned forms[] = {0, 7};
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    claws_strength(a);
    for (unsigned i = 0; i < 2; ++i) {
        const uint32_t s = 0x2000 + i;
        char text[41] = "junk";
        game.vm.seed = s;
        game.vm.cursor = (cok_text_cursor){0, 0};
        game.effects.rolls.amount16 = 77;
        game.effects.rolls.amount = 77;
        CHECK(cok_dark_queen_claws_for_test(&game, a, forms[i], text) && game.vm.status == COK_ECL_OK);
        CHECK(game.vm.seed == s && game.effects.rolls.amount16 == 77 && game.effects.rolls.amount == 77);
        CHECK(text[0] == '\0' && game.vm.cursor.x == 0x17 && game.vm.cursor.y == 7);
    }
    battle_clear();
}

/* The row (0x74 on the attacker, event 4): the kind is COK_FX_QUEEN_FORM_BLADE with no flag test, and the form is
 * combat.swings[1]: 1 draws the Two-Handed Sword's 1d10, 0 (a swing of slot 2) and 7 draw nothing. */
static void test_claws_row(void)
{
    static const struct { uint8_t swings; bool draws; } cases[] = {{1, true}, {0, false}, {7, false}};
    cok_character *a, *t;
    CHECK(R->effects.handlers[0x74].handler == COK_FX_QUEEN_FORM_BLADE && !R->effects.handlers[0x74].applied_only);
    for (unsigned i = 0; i < 3; ++i) {
        duel(&a, &t);
        game.vm.mode = 5;
        claws_strength(a);
        CHECK(cok_character_add_effect(a, 0x74, 0, 0xff, false) != NULL);
        game.combat.swings[1] = cases[i].swings;
        game.vm.seed = 0x3000;
        uint32_t p = 0x3000;
        const uint8_t d = cok_dice(&p, 1, 10);
        game.effects.rolls.amount16 = 77;
        game.effects.rolls.amount = 77;
        CHECK(cok_effects_dispatch(&game.effects, a, 4) && game.vm.status == COK_ECL_OK);
        if (cases[i].draws)
            CHECK(game.vm.seed == p && game.effects.rolls.amount16 == d + 3 && game.effects.rolls.amount == d + 3);
        else
            CHECK(game.vm.seed == 0x3000 && game.effects.rolls.amount16 == 77 && game.effects.rolls.amount == 77);
    }
    battle_clear();
}

/* A strike (dqk 52db:1417) by a holder of 0x74 with one attack in slot 1: its swing is slot 1's first (DS:b2ef 1 at the
 * damage roll's event 4), so the weapon's 1d4 is replaced by the Two-Handed Sword's 1d10 - 1 + 4: the seed is after the
 * hit's d20, the 1d4 and the 1d10, and the target takes the 1d10's word. */
static void test_claws_strike(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    game.vm.mode = 5;
    claws_strength(a);
    CHECK(cok_character_add_effect(a, 0x74, 0, 0xff, false) != NULL);
    cok_field_set8_at(R->character, a->record, COK_FIELD_ATTACKS_LEFT, 1, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 40);
    a->combat->target = t->record;
    game.vm.seed = seed_from(1, (const unsigned[]){20, 20, 20});
    uint32_t p = game.vm.seed;
    cok_dice(&p, 1, 20);
    cok_dice(&p, 1, 4);
    const uint8_t d = cok_dice(&p, 1, 10);
    bool over = false;
    CHECK(cok_combat_strike(&game, a, t, false, false, &over) && game.vm.status == COK_ECL_OK);
    CHECK(game.combat.swings[1] == 1 && game.vm.seed == p);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 40 - (d + 3));
    battle_clear();
}

/* Effect 0x6b (turncoat, 7e76:09e8). Removal with no block: nothing, whatever the node's value. Not removing with no block:
 * nothing either way. Not removing in a battle: computer 1, the colour 0xb3 (from 0 or 0x7f) or 0xb2 (from 0x80 and 0x85,
 * bit 7 set and not 0xb3), the target the list's pick (a, listed[2]), the side a's ^ 1, nothing said. The removal: an NPC
 * 0xb3 goes back to 0 and the side is the node's value (0x40 here), the computer kept at 1. Mutants: the colour's bit 7
 * test as 0x80 <= 0x80 (the 0x80 case), the side not flipped, the side back to 0 on removal, the berserk text. */
static void test_sides_turncoat(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_combat_record *cr = t->combat;
    cok_effect *e;
    /* Removal with no block: nothing. */
    t->combat = NULL;
    e = cok_character_add_effect(t, 0x6b, 1, 0x40, true);
    set_npc(t, 0xb3, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x6b) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0xb3 && computer(t) == 1 && side_of(t) == 1);
    /* Not removing, no block: nothing. */
    e = cok_character_add_effect(t, 0x6b, 1, 0x40, true);
    set_npc(t, 0, 0);
    CHECK(cok_effects_run(&game.effects, t, 0x6b, e) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0 && computer(t) == 0 && side_of(t) == 1);
    /* Removal with the block: an NPC 0xb3 goes back to 0, the side is the node's value and the computer stays 1. */
    t->combat = cr;
    e = cok_character_add_effect(t, 0x6b, 1, 0x40, true);
    set_npc(t, 0xb3, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x6b) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0 && computer(t) == 1 && side_of(t) == 0x40);
    /* Removal with an NPC 0xb2: kept, the side still the node's value. */
    e = cok_character_add_effect(t, 0x6b, 1, 0x05, true);
    set_npc(t, 0xb2, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x6b) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0xb2 && computer(t) == 1 && side_of(t) == 5);
    /* In a battle: a is the pick, the side a's ^ 1 (a is side 0, so t's becomes 1), nothing said. */
    game.vm.mode = 5;
    set_side(a, 0);
    e = cok_character_add_effect(t, 0x6b, 0, 0, false);
    const uint8_t colours[][2] = {{0, 0xb3}, {0x7f, 0xb3}, {0x80, 0xb2}, {0x85, 0xb2}, {0xb3, 0xb3}};
    for (unsigned k = 0; k < sizeof colours / sizeof colours[0]; ++k) {
        set_npc(t, colours[k][0], 0);
        set_side(t, 0);
        cr->target = NULL;
        cr->may_cast = 1;
        log_text[0] = '\0';
        CHECK(cok_effects_run(&game.effects, t, 0x6b, e) && game.vm.status == COK_ECL_OK);
        CHECK(computer(t) == 1 && npc_of(t) == colours[k][1] && cr->target == a->record && side_of(t) == 1);
        CHECK(cr->may_cast == 1 && log_text[0] == '\0');
    }
    /* The other side: a's side 1 makes t's 0. */
    set_side(a, 1);
    set_side(t, 1);
    cr->target = NULL;
    CHECK(cok_effects_run(&game.effects, t, 0x6b, e) && game.vm.status == COK_ECL_OK);
    CHECK(cr->target == a->record && side_of(t) == 0 && !LOGGED("goes berserk"));
    /* The side is the target's flipped, not the holder's own: a on 0, t on 1, t stays 1 (a mutant flipping t's own gives 0). */
    set_side(a, 0);
    set_side(t, 1);
    cr->target = NULL;
    CHECK(cok_effects_run(&game.effects, t, 0x6b, e) && game.vm.status == COK_ECL_OK);
    CHECK(cr->target == a->record && side_of(t) == 1);
    /* No mode test (7e76:09eb tests the block only): with the block and DS:ae57 not 5 the turn is made all the same. */
    game.vm.mode = 0;
    set_npc(t, 0, 0);
    set_side(t, 0);
    cr->target = NULL;
    CHECK(cok_effects_run(&game.effects, t, 0x6b, e) && game.vm.status == COK_ECL_OK);
    CHECK(computer(t) == 1 && npc_of(t) == 0xb3 && cr->target == a->record && side_of(t) == 1);
    battle_clear();
}

/* Effect 0x88 (the berserk side, 78e4:227f). Not removing, outside a battle: computer 1 and the colour only; the target, the
 * side and the may cast kept. In a battle: the target a (listed[2]), may cast 0, the side a's ^ 1 and "goes berserk" (once).
 * With no block in a battle the run stops undefined (hit_block). Removing (flag 1): an NPC 0xb3 goes back to 0 with computer
 * 0, the side 0, whatever the block; an NPC 0xb2 keeps the computer flag at 1. Mutants: the removal's computer cleared
 * without the colour test, the berserk text in 0x88's outside-a-battle run, the side not cleared. */
static void test_sides_berserk(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_combat_record *cr = t->combat;
    cok_effect *e;
    /* Outside a battle: computer 1, the colour; the target, the side and may cast kept. */
    game.vm.mode = 0;
    set_npc(t, 0, 0);
    set_side(t, 0);
    set_side(a, 0);
    cr->target = a->record;
    cr->may_cast = 1;
    e = cok_character_add_effect(t, 0x88, 1, 0, false);
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, t, 0x88, e) && game.vm.status == COK_ECL_OK);
    CHECK(computer(t) == 1 && npc_of(t) == 0xb3 && cr->target == a->record && side_of(t) == 0 && cr->may_cast == 1);
    CHECK(!LOGGED("goes berserk"));
    /* In a battle: a is the pick, may cast 0, the side a's ^ 1 (1), "goes berserk" once. */
    game.vm.mode = 5;
    set_npc(t, 0x80, 0);
    set_side(t, 0);
    cr->target = NULL;
    cr->may_cast = 1;
    log_text[0] = '\0';
    CHECK(cok_effects_run(&game.effects, t, 0x88, e) && game.vm.status == COK_ECL_OK);
    CHECK(cr->target == a->record && cr->may_cast == 0 && side_of(t) == 1 && npc_of(t) == 0xb2 && computer(t) == 1);
    CHECK(LOGGED("goes berserk") && count_of("goes berserk") == 1);
    /* The side is the target's flipped, not the holder's own: a on 1, t on 1, t becomes 0. */
    set_side(a, 1);
    set_side(t, 0);
    cr->target = NULL;
    CHECK(cok_effects_run(&game.effects, t, 0x88, e) && game.vm.status == COK_ECL_OK);
    CHECK(cr->target == a->record && side_of(t) == 0);
    /* In a battle with no block: the run stops undefined. */
    t->combat = NULL;
    CHECK(!cok_effects_run(&game.effects, t, 0x88, e) && game.vm.status == COK_ECL_UNDEFINED);
    game.vm.status = COK_ECL_OK;
    t->combat = cr;
    /* Removal, colour 0xb3: an NPC 0xb3 goes back to 0 with computer 0 and the side 0. */
    e = cok_character_add_effect(t, 0x88, 1, 0, true);
    set_npc(t, 0xb3, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x88) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0 && computer(t) == 0 && side_of(t) == 0);
    /* Removal, colour 0xb2: the computer kept at 1, the side 0 all the same. */
    e = cok_character_add_effect(t, 0x88, 1, 0, true);
    set_npc(t, 0xb2, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x88) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0xb2 && computer(t) == 1 && side_of(t) == 0);
    /* Removal with no block: the same (the block is not tested). */
    t->combat = NULL;
    e = cok_character_add_effect(t, 0x88, 1, 0, true);
    set_npc(t, 0xb3, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x88) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0 && computer(t) == 0 && side_of(t) == 0);
    t->combat = cr;
    battle_clear();
}

/* The removal branch runs only for a node with flag 1 (cok_effects_remove runs a handler whose node is on_remove): 0x88's
 * with flag 1 clears the NPC and the side, with flag 0 nothing runs; 0x6b's flag 0 does nothing either. */
static void test_sides_removal_runs(void)
{
    cok_character *a, *t;
    duel(&a, &t);
    cok_effect *e;
    e = cok_character_add_effect(t, 0x88, 1, 0, true);
    set_npc(t, 0xb3, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x88) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0 && computer(t) == 0 && side_of(t) == 0);
    e = cok_character_add_effect(t, 0x88, 1, 0, false);
    set_npc(t, 0xb3, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x88) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0xb3 && computer(t) == 1 && side_of(t) == 1);
    e = cok_character_add_effect(t, 0x6b, 1, 0x40, false);
    set_npc(t, 0xb3, 1);
    set_side(t, 1);
    CHECK(cok_effects_remove(&game.effects, t, e, 0x6b) && game.vm.status == COK_ECL_OK);
    CHECK(npc_of(t) == 0xb3 && computer(t) == 1 && side_of(t) == 1);
    battle_clear();
}


/* part 39a, the death throes (queen_lists.c). The holders are members of the battle made by hand: their status
 * (10 as the adder leaves an exploding holder) and their node of the id (the adder removes it). */
static void throes_reset(void)
{
    battle_clear();
    memset(game.combat.throes, 0, sizeof game.combat.throes);
    memset(game.combat.throes_count, 0, sizeof game.combat.throes_count);
    memset(game.combat.throes_running, 0, sizeof game.combat.throes_running);
    game.effects.rolls.damage_type = 0;
    game.vm.character = NULL; /* no selected member until a test picks one (a freed record must not be read) */
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
}

/* part 39c: the AURAK's blast (0xa6) and zap (0xa7). The holder H (side 0) at 5, 5; A, a member at 6, 5; B, a monster at 4, 5;
 * C, a monster at 5, 6 that is inactive; D, a monster at 5, 4 holding 0xa6 (immune). Every record's type-4 save
 *  is 0 (made unless the roll is 1); sea_fail makes a save fail. The immunity list is 0x98, 0xa0, 0xa6. */
static void blast_fight(cok_character **h, cok_character **a, cok_character **b, cok_character **c, cok_character **d)
{
    battle_clear();
    game.vm.mode = 5;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    *h = spore_member('H', 5, 5, 0);
    *a = spore_member('A', 6, 5, 0);
    *b = spore_member('B', 4, 5, 1);
    *c = spore_member('C', 5, 6, 1);
    *d = spore_member('D', 5, 4, 1);
    cok_field_set8(R->character, (*c)->record, COK_FIELD_ACTIVE, 0);
    /* 0xa6, not 0xa0, marks D: 0xa0 is on the death event's list (148f:00d4's 0x0d), so a shared 0xa0 near a dying holder runs
     * its unported revival (39b); 0xa6 is immune the same way and no event lists it. */
    CHECK(cok_character_add_effect(*d, 0xa6, 0, 0xff, false) != NULL);
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
}

static cok_character *throes_holder_at(char name, int8_t x, int8_t y, uint8_t id, uint8_t active, unsigned status)
{
    cok_character *c = record(name, 1, 0);
    place(c, x, y);
    cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, active);
    cok_combat_set_field_word(R, c->record, COK_FIELD_STATUS, status);
    if (id != 0) CHECK(cok_character_add_effect(c, id, 0, 0xff, false) != NULL);
    return c;
}

/* The adders (78e4:2b1e, 4147, 41a7): an inactive holder goes to its list at status 10 and loses its node; an active
 * one adds nothing and keeps it; 0xbc and 0xbd fill lists 1 and 2; a 21st holder is not stored and the count stays 20;
 * a count of 255 wraps to 1. */
static void test_throes_add(void)
{
    static const uint8_t ids[] = {0x9a, 0xbc, 0xbd};
    for (unsigned list = 0; list < 3; ++list) {
        throes_reset();
        cok_character *h = throes_holder_at('H', 5, 5, ids[list], 0, 0);
        cok_effect *node = cok_character_find_effect(h, ids[list]);
        CHECK(node != NULL && queen_throes_add(&game, h, node) && game.vm.status == COK_ECL_OK);
        CHECK(cok_field_u8(R->character, h->record, COK_FIELD_STATUS) == 10);
        CHECK(game.combat.throes_count[list] == 1 && game.combat.throes[list][1] == h);
        CHECK(cok_character_find_effect(h, ids[list]) == NULL);
        for (unsigned other = 0; other < 3; ++other)
            if (other != list) CHECK(game.combat.throes_count[other] == 0);
    }
    /* An active holder: nothing, and its node stays. */
    throes_reset();
    cok_character *act = throes_holder_at('A', 5, 5, 0x9a, 1, 0);
    cok_effect *kept = cok_character_find_effect(act, 0x9a);
    CHECK(queen_throes_add(&game, act, kept) && game.combat.throes_count[0] == 0);
    CHECK(cok_field_u8(R->character, act->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_character_find_effect(act, 0x9a) == kept);
    /* A 21st: not stored, the count held at 20, the holder at status 10, its node removed. */
    throes_reset();
    cok_character *h = throes_holder_at('H', 5, 5, 0x9a, 0, 0);
    cok_effect *node = cok_character_find_effect(h, 0x9a);
    game.combat.throes_count[0] = 20;
    CHECK(queen_throes_add(&game, h, node) && game.combat.throes_count[0] == 20);
    CHECK(cok_field_u8(R->character, h->record, COK_FIELD_STATUS) == 10);
    for (unsigned k = 1; k <= 20; ++k) CHECK(game.combat.throes[0][k] != h);
    CHECK(cok_character_find_effect(h, 0x9a) == NULL);
    /* A count of 255 wraps to 1 (a count of 0 is not a list). */
    throes_reset();
    h = throes_holder_at('H', 5, 5, 0x9a, 0, 0);
    node = cok_character_find_effect(h, 0x9a);
    game.combat.throes_count[0] = 255;
    CHECK(queen_throes_add(&game, h, node) && game.combat.throes_count[0] == 1 && game.combat.throes[0][1] == h);
    battle_clear();
}

/* The BOZAK's blast (148f:2ab8): "explodes.", 1d6 to each other listed holder not exploding (the holder itself and a
 * status 10 one take none), then the holder's death and body (5837:0d55), the list emptied, the flag clear after. A
 * holder whose blast kills another 0x9a holder runs it in the same pass (the count read again). */
static void test_throes_bozak(void)
{
    throes_reset();
    cok_character *h = throes_holder_at('H', 10, 10, 0, 0, 10);
    cok_character *o = throes_holder_at('O', 11, 10, 0, 1, 0);
    cok_character *s = throes_holder_at('S', 11, 11, 0, 1, 10);
    game.combat.throes[0][1] = h;
    game.combat.throes_count[0] = 1;
    game.effects.rolls.damage_type = 8;
    game.vm.seed = seed_from(1, (const unsigned[]){6, 6, 6}); /* review: the blast's first draw is its 1d6, a 6 */
    CHECK(queen_pending_lists(&game) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("explodes.") && game.effects.rolls.damage_type == 0);
    unsigned hurt = 10 - cok_field_u8(R->character, o->record, COK_FIELD_HIT_POINTS);
    CHECK(hurt == 6);
    CHECK(cok_field_u8(R->character, s->record, COK_FIELD_HIT_POINTS) == 10);
    CHECK(cok_field_u8(R->character, h->record, COK_FIELD_HIT_POINTS) == 10);
    CHECK(cok_field_u8(R->character, h->record, COK_FIELD_STATUS) == 6);
    CHECK(cok_field_u8(R->character, h->record, COK_FIELD_ACTIVE) == 0);
    CHECK(game.combat.bodies == 1 && game.combat.body[0].character == h);
    CHECK(game.combat.throes_count[0] == 0 && !game.combat.throes_running[0]);
    /* The second pass: h's blast kills m (hit points 1, a 0x9a node): m's death adds it to the list while h runs, and
     * m runs in the same pass after h. */
    throes_reset();
    h = throes_holder_at('H', 10, 10, 0, 0, 10);
    cok_character *m = throes_holder_at('M', 11, 10, 0x9a, 1, 0);
    cok_field_set8(R->character, m->record, COK_FIELD_HIT_POINTS, 1);
    game.combat.throes[0][1] = h;
    game.combat.throes_count[0] = 1;
    CHECK(queen_pending_lists(&game) && game.vm.status == COK_ECL_OK);
    CHECK(strstr(log_text, "explodes.") != NULL);
    CHECK(cok_field_u8(R->character, m->record, COK_FIELD_STATUS) == 6);
    CHECK(cok_field_u8(R->character, m->record, COK_FIELD_ACTIVE) == 0);
    CHECK(game.combat.bodies == 2 && game.combat.body[1].character == m);
    CHECK(game.combat.throes_count[0] == 0);
    battle_clear();
}

/* 148f:2c4f, the ENCHANTED BOZAK: the spell's cell is the holder's, "explodes" said, the combatants round it (the
 * holder itself among them), Ice Storm's handler run directly, then the holder's death (list 1). The guard's flag clear. */
static void test_throes_enchanted(void)
{
    throes_reset();
    cok_character *e = throes_holder_at('E', 10, 10, 0, 0, 10);
    cok_character *t = throes_holder_at('T', 11, 10, 0, 1, 0);
    cok_character *sel = throes_holder_at('L', 2, 2, 0, 1, 0); /* the selected member: Ice Storm's caster */
    game.vm.character = sel->record;
    game.combat.throes[1][1] = e;
    game.combat.throes_count[1] = 1;
    game.effects.rolls.damage_type = 8;
    CHECK(queen_pending_lists(&game) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("explodes") && game.spell_x == cok_combat_x(&game.combat, e->record) &&
          game.spell_y == cok_combat_y(&game.combat, e->record));
    CHECK(game.effects.rolls.spell == 0x57 && game.effects.rolls.damage_type == 0);
    /* The targets are the listed round the cell, the holder first (2c4f copies from 1, unlike 2ab8's 2). */
    CHECK(game.spell_targets[1] == e && game.spell_target_count >= 2 && game.spell_targets[2] == t);
    CHECK(cok_field_u8(R->character, e->record, COK_FIELD_STATUS) == 6);
    CHECK(cok_field_u8(R->character, e->record, COK_FIELD_ACTIVE) == 0);
    /* Ice Storm's damage may kill T (listed too), whose body comes first: E's is among the bodies. */
    bool laid = false;
    for (unsigned b = 0; b < game.combat.bodies; ++b) laid = laid || game.combat.body[b].character == e;
    CHECK(laid);
    CHECK(game.combat.throes_count[1] == 0 && !game.combat.throes_running[1]);
    battle_clear();
}

/* 148f:2d9b, the ENCHANTED SIVAK: Meteor Swarm through the dispatch with the holder as the selected record, which is
 * restored after the spell (DS:ad67). */
static void test_throes_sivak(void)
{
    throes_reset();
    cok_character *sel = throes_holder_at('L', 2, 2, 0, 1, 0);
    cok_character *e = throes_holder_at('E', 10, 10, 0, 0, 10);
    game.combat.throes[2][1] = e;
    game.combat.throes_count[2] = 1;
    /* The holder is the caster (its meteor's flight draws its icon, facing 4 and above): an icon, as duel_at's. */
    cok_field_set8(R->character, e->record, COK_FIELD_ICON, ICON_SLOT);
    game.vm.character = sel->record;
    CHECK(queen_pending_lists(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.character == sel->record);
    CHECK(LOGGED("explodes") && game.effects.rolls.spell == 0x7c);
    CHECK(cok_field_u8(R->character, e->record, COK_FIELD_STATUS) == 6);
    CHECK(game.combat.throes_count[2] == 0 && !game.combat.throes_running[2]);
    battle_clear();
}

/* 849a:000c, the guard: a list whose flag is set is skipped (list 0 here, with its holder left in it), and lists 1 and 2
 * run (empty, so they only set the damage type to 0). */
static void test_throes_guard(void)
{
    throes_reset();
    cok_character *h = throes_holder_at('H', 10, 10, 0, 0, 10);
    game.combat.throes[0][1] = h;
    game.combat.throes_count[0] = 1;
    game.combat.throes_running[0] = true;
    game.effects.rolls.damage_type = 8;
    CHECK(queen_pending_lists(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.combat.throes_count[0] == 1 && game.combat.throes[0][1] == h && game.combat.throes_running[0]);
    CHECK(game.effects.rolls.damage_type == 0 && !game.combat.throes_running[1] && !game.combat.throes_running[2]);
    CHECK(!LOGGED("explodes"));
    battle_clear();
}

/* A NULL entry is written through by the original (5837:0d55 at 0000:...): undefined, cited. */
static void test_throes_null(void)
{
    throes_reset();
    game.combat.throes_count[0] = 1;
    game.combat.throes[0][1] = NULL;
    CHECK(!queen_pending_lists(&game) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "148f:2ab8") != NULL);
    battle_clear();
}

/* review: 148f:2ab8's frame holds the copies as words from [bp-0x12]: a ninth other listed lands on [bp-0x2] and its high
 * byte (0) on the loop bound [bp-0x1], so the blast hurts no one (defined, no 1d6); a tenth overwrites the saved bp
 * (undefined, cited). A holder of footprint 2 (one cell by two) has ten cells round it. */
static void test_throes_ninth(void)
{
    static const int8_t ring[][2] = {{9, 9}, {10, 9}, {11, 9}, {9, 10}, {11, 10}, {9, 11}, {11, 11}, {9, 12}, {10, 12},
                                     {11, 12}};
    for (unsigned others = 9; others <= 10; ++others) {
        throes_reset();
        cok_character *h = record('H', 1, 0);
        place_sized(h, 10, 10, 2);
        cok_combat_set_field_word(R, h->record, COK_FIELD_STATUS, 10);
        cok_character *o[10];
        for (unsigned i = 0; i < others; ++i) o[i] = throes_holder_at('O', ring[i][0], ring[i][1], 0, 1, 0);
        game.combat.throes[0][1] = h;
        game.combat.throes_count[0] = 1;
        bool ran = queen_pending_lists(&game);
        CHECK(game.combat.listed_count == others + 1);
        if (others == 9) {
            CHECK(ran && game.vm.status == COK_ECL_OK);
            for (unsigned i = 0; i < others; ++i) CHECK(cok_field_u8(R->character, o[i]->record, COK_FIELD_HIT_POINTS) == 10);
            CHECK(cok_field_u8(R->character, h->record, COK_FIELD_STATUS) == 6 && game.combat.throes_count[0] == 0);
        } else {
            CHECK(!ran && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "148f:2ab8") != NULL);
        }
    }
    battle_clear();
}

/* review: a holder freed with its list not run (a death with no guard after it, the last enemy's at the round's end, and
 * the battle over): cok_cast_forget leaves &cok_arena_freed in the list, which the next guard reads: undefined, cited
 * (the original reads the freed far pointer). */
static void test_throes_freed(void)
{
    throes_reset();
    cok_character *h = throes_holder_at('H', 10, 10, 0, 0, 10);
    game.combat.throes[1][1] = h;
    game.combat.throes_count[1] = 1;
    cok_cast_forget(&game, h);
    CHECK(game.combat.throes[1][1] == &cok_arena_freed);
    CHECK(!queen_pending_lists(&game) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "148f:2c4f") != NULL);
    battle_clear();
}

/* review: the guard's order and its nesting. With lists 1 and 2 both filled, list 1's Ice Storm runs the guard at its own
 * end (849a:10f9's 1350-1357, 849a:000c): list 2 (Meteor Swarm) runs there, so the SIVAK is laid before the BOZAK that
 * started it. Lists 2 before 1 would lay them the other way round. */
static void test_throes_nesting(void)
{
    throes_reset();
    cok_character *sel = throes_holder_at('L', 2, 2, 0, 1, 0);
    cok_character *e1 = throes_holder_at('E', 10, 10, 0, 0, 10);
    cok_character *e2 = throes_holder_at('S', 20, 10, 0, 0, 10);
    cok_field_set8(R->character, e2->record, COK_FIELD_ICON, ICON_SLOT);
    game.vm.character = sel->record;
    game.combat.throes[1][1] = e1;
    game.combat.throes_count[1] = 1;
    game.combat.throes[2][1] = e2;
    game.combat.throes_count[2] = 1;
    CHECK(queen_pending_lists(&game) && game.vm.status == COK_ECL_OK);
    unsigned at1 = 99, at2 = 99;
    for (unsigned b = 0; b < game.combat.bodies; ++b) {
        if (game.combat.body[b].character == e1) at1 = b;
        if (game.combat.body[b].character == e2) at2 = b;
    }
    CHECK(at2 < at1 && at1 < game.combat.bodies);
    CHECK(game.vm.character == sel->record);
    CHECK(game.combat.throes_count[1] == 0 && game.combat.throes_count[2] == 0);
    CHECK(!game.combat.throes_running[1] && !game.combat.throes_running[2]);
    battle_clear();
}

static uint8_t blast_hp(const cok_character *c)
{
    return cok_field_u8(R->character, c->record, COK_FIELD_HIT_POINTS);
}

/* 78e4:317f (0xa6): the holder's node (0xa6, 0, 0xff, flag 1) removed: "explodes!" and the holder's status 8 (its kill), then each
 * active record in the area takes 3d6 (16d8 with 0xbf) and a failed save of type 4 stuns it (0x35, "is stunned"). The inactive
 * C takes nothing; D is immune to the stun (not to the damage). */
static void test_blast_explodes(void)
{
    cok_character *h, *a, *b, *c, *d;
    blast_fight(&h, &a, &b, &c, &d);
    sea_fail(a);
    sea_fail(b);
    sea_fail(d);
    cok_effect *e = cok_character_add_effect(h, 0xa6, 0, 0xff, true);
    CHECK(e != NULL);
    CHECK(cok_effects_remove(&game.effects, h, e, 0xa6) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("explodes!") && cok_field_u8(R->character, h->record, COK_FIELD_STATUS) == 8);
    CHECK(blast_hp(a) < 60 && blast_hp(a) >= 60 - 18 && blast_hp(b) < 60 && blast_hp(b) >= 60 - 18);
    CHECK(blast_hp(d) < 60 && blast_hp(c) == 60);
    CHECK(cok_character_find_effect(a, 0x35) != NULL && cok_character_find_effect(b, 0x35) != NULL);
    CHECK(cok_character_find_effect(d, 0x35) == NULL && cok_character_find_effect(c, 0x35) == NULL);
    CHECK(LOGGED("is stunned") && !LOGGED("gets zapped"));
    /* A target already stunned (0x35) keeps one node of it: the stun is not added twice. */
    blast_fight(&h, &a, &b, &c, &d);
    CHECK(cok_character_add_effect(b, 0x35, 0, 0xff, false) != NULL);
    sea_fail(b);
    e = cok_character_add_effect(h, 0xa6, 0, 0xff, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, h, e, 0xa6) && game.vm.status == COK_ECL_OK);
    int stuns = 0;
    for (cok_effect *x = b->effects; x != NULL; x = x->next) stuns += x->id == 0x35;
    CHECK(stuns == 1);
    /* With 0xbf held: 16d8 (at least 16 each). */
    blast_fight(&h, &a, &b, &c, &d);
    CHECK(cok_character_add_effect(h, 0xbf, 0, 0, false) != NULL);
    sea_fail(a);
    e = cok_character_add_effect(h, 0xa6, 0, 0xff, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, h, e, 0xa6) && game.vm.status == COK_ECL_OK);
    CHECK(blast_hp(a) <= 60 - 16 && blast_hp(b) < 60);
    /* A made save (B alone adjacent, no sea_fail): the last save's outcome is the record's (rolls.save_made); a made save leaves
     * the record unstunned, a failed one stuns it. */
    battle_clear();
    game.vm.mode = 5;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    h = spore_member('H', 5, 5, 0);
    b = spore_member('B', 4, 5, 1);
    e = cok_character_add_effect(h, 0xa6, 0, 0xff, true);
    CHECK(e != NULL && cok_effects_remove(&game.effects, h, e, 0xa6) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("explodes!") && blast_hp(b) < 60);
    bool made = game.effects.rolls.save_made != 0;
    CHECK((cok_character_find_effect(b, 0x35) == NULL) == made);
    battle_clear();
}

/* 78e4:317f's flag-0 node (0xa0's own 0xa6: 148f:017d runs no handler for it): removed, nothing happens. */
static void test_blast_flag0(void)
{
    cok_character *h, *a, *b, *c, *d;
    blast_fight(&h, &a, &b, &c, &d);
    cok_effect *e = cok_character_add_effect(h, 0xa6, 0, 0xff, false);
    CHECK(e != NULL && cok_effects_remove(&game.effects, h, e, 0xa6) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("explodes!") && cok_field_u8(R->character, h->record, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_field_u8(R->character, h->record, COK_FIELD_STATUS) == 0 && blast_hp(a) == 60 && blast_hp(b) == 60);
    CHECK(cok_character_find_effect(a, 0x35) == NULL && cok_character_find_effect(b, 0x35) == NULL);
    /* Run without removing (cok_effects_run passes removing 0): the handler does nothing, the node is kept. */
    e = cok_character_add_effect(h, 0xa6, 0, 0xff, true);
    CHECK(e != NULL && cok_effects_run(&game.effects, h, 0xa6, e) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("explodes!") && cok_field_u8(R->character, h->record, COK_FIELD_STATUS) == 0 && blast_hp(a) == 60);
    battle_clear();
}

/* 78e4:3441 (0xa7, ev 0x0f, the holder's turn's start): the first enemy in the area is zapped: "gets zapped!", 2d6 (8d8 with
 * 0xbf), and the holder's turn ends. The fight: the holder H (side 0) at 5, 5; a friend A at 6, 5 (skipped); an enemy B at 4, 5.
 * With only the friend adjacent nothing happens and the turn goes on. */
static void zap_fight(cok_character **h, cok_character **a, cok_character **b)
{
    battle_clear();
    game.vm.mode = 5;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    *h = spore_member('H', 5, 5, 0);
    *a = spore_member('A', 6, 5, 0);
    *b = spore_member('B', 4, 5, 1);
    CHECK(cok_character_add_effect(*h, 0xa7, 0, 0xff, false) != NULL);
    (*h)->combat->initiative = 3;
    game.vm.status = COK_ECL_OK;
    game.error[0] = '\0';
    log_text[0] = '\0';
}

static void test_blast_zap(void)
{
    cok_character *h, *a, *b;
    zap_fight(&h, &a, &b);
    CHECK(cok_effects_dispatch(&game.effects, h, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("gets zapped!") && h->combat->initiative == 0);
    CHECK(blast_hp(b) < 60 && blast_hp(b) >= 60 - 12 && blast_hp(a) == 60);
    /* 8d8 with 0xbf. */
    zap_fight(&h, &a, &b);
    CHECK(cok_character_add_effect(h, 0xbf, 0, 0, false) != NULL);
    CHECK(cok_effects_dispatch(&game.effects, h, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(blast_hp(b) <= 60 - 8 && blast_hp(b) >= 60 - 64 && h->combat->initiative == 0);
    /* Only a friend adjacent: nothing happens and the turn goes on. */
    battle_clear();
    game.vm.mode = 5;
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
    h = spore_member('H', 5, 5, 0);
    a = spore_member('A', 4, 5, 0);
    CHECK(cok_character_add_effect(h, 0xa7, 0, 0xff, false) != NULL);
    h->combat->initiative = 3;
    log_text[0] = '\0';
    CHECK(cok_effects_dispatch(&game.effects, h, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("gets zapped!") && h->combat->initiative == 3 && blast_hp(a) == 60);
    battle_clear();
}

/* 78e4:317f and 3441's dice pinned by the seed (the values eclplay gives from RandSeed 0x1234567 and 0x7654321: the blast flow
 * checks the same routines' draws against the original), the stun's immunity by 0x98 and by 0xa0 (each on its own fixture: B
 * beside H with C, inactive, both saves failed), and the pending guard last (849a:000c clears DS:bebd, the damage type, with its lists
 * empty). */
enum { BLAST_EXACT_HP = 48, BLAST_EXACT_ZAP_HP = 56 };

static void test_blast_exact(void)
{
    const uint8_t immune[] = {0, 0x98, 0xa0};
    for (size_t k = 0; k < sizeof immune; ++k) {
        battle_clear();
        game.vm.mode = 5;
        cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 0);
        cok_character *h = spore_member('H', 5, 5, 0);
        cok_character *b = spore_member('B', 4, 5, 1);
        cok_character *c = spore_member('C', 5, 6, 1); /* inactive: skipped before its dice (78e4:326c) */
        cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 0);
        sea_fail(b);
        sea_fail(c);
        if (immune[k] != 0) CHECK(cok_character_add_effect(b, immune[k], 0, 0xff, false) != NULL);
        cok_effect *e = cok_character_add_effect(h, 0xa6, 0, 0xff, true);
        game.vm.status = COK_ECL_OK;
        game.vm.seed = 0x1234567u;
        game.effects.rolls.damage_type = 0x33;
        log_text[0] = '\0';
        CHECK(e != NULL && cok_effects_remove(&game.effects, h, e, 0xa6) && game.vm.status == COK_ECL_OK);
        CHECK(blast_hp(b) == BLAST_EXACT_HP && blast_hp(c) == 60 && cok_character_find_effect(c, 0x35) == NULL);
        CHECK((cok_character_find_effect(b, 0x35) == NULL) == (immune[k] != 0));
        CHECK(LOGGED("is stunned") == (immune[k] == 0));
        CHECK(game.effects.rolls.damage_type == 0);
    }
    cok_character *h, *a, *b;
    zap_fight(&h, &a, &b);
    game.vm.seed = 0x7654321u;
    CHECK(cok_effects_dispatch(&game.effects, h, 0x0f) && game.vm.status == COK_ECL_OK);
    CHECK(blast_hp(b) == BLAST_EXACT_ZAP_HP && h->combat->initiative == 0);
    battle_clear();
}

/* part 39b: the AURAK's revivals (78e4:287d, 2e60, 30a9, 30c2; queen_effect.c's aurak_*). The holder d is placed by breath_set
 * with the node under test; its death is cok_combat_kill's (status 6, inactive, 0 hit points, event 0x0d). */

/* The holder's node ids in list order, 0-ended, equal to want. */
static bool aurak_chain(const cok_character *c, const uint8_t *want)
{
    const cok_effect *e = c->effects;
    for (; *want != 0; ++want, e = e == NULL ? NULL : e->next)
        if (e == NULL || e->id != *want) return false;
    return e == NULL;
}

/* A node of id with these minutes, value and flag. */
static bool aurak_is(const cok_character *c, uint8_t id, uint16_t minutes, uint8_t value, bool flag)
{
    for (const cok_effect *e = c->effects; e != NULL; e = e->next)
        if (e->id == id && e->duration == minutes && e->value == value && e->on_remove == flag) return true;
    return false;
}

/* The AURAK's memorised spells (+0xce, the 0x89 bytes) hold 0x81 at the first, 0x42 at the last and 0x55 just past them. */
static void aurak_memorised(cok_character *d, uint8_t first)
{
    size_t at = cok_field_offset(R->character, COK_FIELD_MEMORIZED);
    d->record[at] = first;
    d->record[at + 0x88] = 0x42;
    d->record[at + 0x89] = 0x55;
}

static void aurak_dead(cok_character *d)
{
    cok_field_set8(R->character, d->record, COK_FIELD_STATUS, 6);
    cok_field_set8(R->character, d->record, COK_FIELD_ACTIVE, 0);
    cok_field_set8(R->character, d->record, COK_FIELD_HIT_POINTS, 0);
}

/* 78e4:287d (0x98, ev 0x0d): the death puts the AURAK back ("goes mad!", 20 hit points, status 0, active 1), adds 0xa0, 0xa1,
 * 0xa2 (0 minutes, value 0xff, flag 0) and 0xa3 (6 minutes, value 0xff, flag 1), removes 0x98 and clears the memorised
 * spells (the 0x89 bytes; the byte past them stays). The walk's own 0xa0 finds status 0 and does nothing. A living holder at
 * 0x0e with status 0 is left alone. A failed placement (every cell impassable) leaves status 0, active 1, hit points 0, the
 * node 0x98 and no adds, and the memorised spells as they were. */
static void test_aurak_mad(void)
{
    static const uint8_t mad[] = {0xa0, 0xa1, 0xa2, 0xa3, 0};
    static const uint8_t none[] = {0x98, 0};
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0x98, 0xff, &n);
    uint8_t *r = d->record;
    aurak_memorised(d, 0x81);
    b_reset();
    CHECK(cok_combat_kill(&game, d, 6, "is killed") && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("goes mad!") && !LOGGED("rises in a new form"));
    CHECK(cok_field_u8(R->character, r, COK_FIELD_STATUS) == 0 && cok_field_u8(R->character, r, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_field_u8(R->character, r, COK_FIELD_HIT_POINTS) == 20);
    CHECK(aurak_chain(d, mad) && aurak_is(d, 0xa3, 6, 0xff, true) && aurak_is(d, 0xa0, 0, 0xff, false));
    CHECK(aurak_is(d, 0xa1, 0, 0xff, false) && aurak_is(d, 0xa2, 0, 0xff, false));
    CHECK(cok_character_find_effect(d, 0x98) == NULL);
    size_t at = cok_field_offset(R->character, COK_FIELD_MEMORIZED);
    CHECK(r[at] == 0 && r[at + 0x88] == 0 && r[at + 0x89] == 0x55);
    /* A holder with status 0 at a normal turn (0x0e): nothing. */
    battle_clear();
    d = breath_set(&b, &c, 0x98, 0xff, &n);
    r = d->record;
    aurak_memorised(d, 0x81);
    cok_field_set8(R->character, d->record, COK_FIELD_HIT_POINTS, 3);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
    CHECK(aurak_chain(d, none) && !LOGGED("goes mad!") && d->record[at] == 0x81);
    CHECK(cok_field_u8(R->character, r, COK_FIELD_HIT_POINTS) == 3);
    /* A failed placement: every cell impassable (0 terrain). Status 0, active 1, hit points 0, node 0x98 kept, no adds. */
    battle_clear();
    d = breath_set(&b, &c, 0x98, 0xff, &n);
    r = d->record;
    aurak_dead(d);
    cok_field_set8(R->character, d->record, COK_FIELD_SIZE, 1); /* a size-0 record has no footprint to probe */
    memset(game.combat.cells, 0, sizeof game.combat.cells);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(!LOGGED("goes mad!") && cok_field_u8(R->character, d->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(R->character, d->record, COK_FIELD_ACTIVE) == 1 && cok_field_u8(R->character, d->record, COK_FIELD_HIT_POINTS) == 0);
    CHECK(aurak_chain(d, none));
    battle_clear();
}

/* 78e4:287d (0x98) at the computer's fight turn (event 0x0e, queen_fight's first dispatch): the test is status word +0x64 not 0,
 * so any non-zero status revives the holder there, alive or not (decision 7: ported exactly). An active holder of status 1 or 6
 * with 3 hit points goes mad: status 0, active 1, 20 hit points, the four adds, 0x98 gone, the memorised spells cleared. */
static void test_aurak_mad_turn(void)
{
    static const uint8_t mad[] = {0xa0, 0xa1, 0xa2, 0xa3, 0};
    cok_character *b, *c;
    cok_effect *n;
    for (uint8_t status = 1; status <= 6; status += 5) {
        cok_character *d = breath_set(&b, &c, 0x98, 0xff, &n);
        uint8_t *r = d->record;
        aurak_memorised(d, 0x81);
        cok_field_set8(R->character, r, COK_FIELD_STATUS, status);
        cok_field_set8(R->character, r, COK_FIELD_HIT_POINTS, 3);
        b_reset();
        CHECK(cok_effects_dispatch(&game.effects, d, 0x0e) && game.vm.status == COK_ECL_OK);
        CHECK(LOGGED("goes mad!"));
        CHECK(cok_field_u8(R->character, r, COK_FIELD_STATUS) == 0 && cok_field_u8(R->character, r, COK_FIELD_ACTIVE) == 1);
        CHECK(cok_field_u8(R->character, r, COK_FIELD_HIT_POINTS) == 20);
        CHECK(aurak_chain(d, mad) && aurak_is(d, 0xa3, 6, 0xff, true));
        CHECK(r[cok_field_offset(R->character, COK_FIELD_MEMORIZED)] == 0);
        battle_clear();
    }
}

/* 78e4:2e60 (0xa0, ev 0x0d; no flag test): "rises in a new form", 20 hit points; adds 0xa5, 0xd2, 0xa6 (3 minutes, value 0xff,
 * flag 0) and 0xa7, removes 0xa0, 0x97, 0xa1, 0xa2 and 0xa3 (the first of each id); the memorised spells stay. With 0xa3 held
 * (flag 1) and 0x97 too, 0xa3's removal runs its handler (a second 0xa5, the flag-1 0xa6 and 0xd5 added) and 0x97 goes with
 * no handler (its flag 0). */
static void test_aurak_form(void)
{
    static const uint8_t form[] = {0xa5, 0xd2, 0xa6, 0xa7, 0};
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0xa0, 0xff, &n);
    uint8_t *r = d->record;
    aurak_memorised(d, 0x81);
    aurak_dead(d);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("rises in a new form") && !LOGGED("goes mad!"));
    CHECK(cok_field_u8(R->character, r, COK_FIELD_STATUS) == 0 && cok_field_u8(R->character, r, COK_FIELD_HIT_POINTS) == 20);
    CHECK(aurak_chain(d, form) && aurak_is(d, 0xa6, 3, 0xff, false) && aurak_is(d, 0xa7, 0, 0xff, false));
    CHECK(d->record[cok_field_offset(R->character, COK_FIELD_MEMORIZED)] == 0x81);
    battle_clear();
    /* 0xa0 with 0xa3 (6, flag 1) and 0x97 (flag 0) held. */
    static const uint8_t both[] = {0xa5, 0xd2, 0xa6, 0xa7, 0xa5, 0xa6, 0xd5, 0};
    d = breath_set(&b, &c, 0xa0, 0xff, &n);
    CHECK(cok_character_add_effect(d, 0xa3, 6, 0xff, true) != NULL);
    CHECK(cok_character_add_effect(d, 0x97, 0, 0xff, false) != NULL);
    aurak_dead(d);
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0d) && game.vm.status == COK_ECL_OK);
    CHECK(LOGGED("rises in a new form") && cok_field_u8(R->character, d->record, COK_FIELD_HIT_POINTS) == 20);
    CHECK(aurak_chain(d, both) && aurak_is(d, 0xa6, 3, 0xff, true) && aurak_is(d, 0xa6, 3, 0xff, false));
    CHECK(cok_character_find_effect(d, 0x97) == NULL && cok_character_find_effect(d, 0xa3) == NULL);
    CHECK(cok_character_find_effect(d, 0xa0) == NULL && cok_character_find_effect(d, 0xd5) != NULL);
    battle_clear();
}

/* 78e4:30a9 (0xa2, ev 0x0a; no flag test): the attack roll 2 more, the holder's armour bytes (+0x18e, +0x18f) 2 more each, at
 * every attack roll: twice, +4 each. The bytes wrap at 255. */
static void test_aurak_rage(void)
{
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0xa2, 0xff, &n);
    const cok_character_layout *L = R->character;
    cok_field_set8(L, d->record, COK_FIELD_AC, 10);
    cok_field_set8(L, d->record, COK_FIELD_AC_BEHIND, 20);
    game.effects.rolls.attack_roll = 5;
    b_reset();
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0a) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.attack_roll == 7);
    CHECK(cok_field_u8(L, d->record, COK_FIELD_AC) == 12 && cok_field_u8(L, d->record, COK_FIELD_AC_BEHIND) == 22);
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0a) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.attack_roll == 9);
    CHECK(cok_field_u8(L, d->record, COK_FIELD_AC) == 14 && cok_field_u8(L, d->record, COK_FIELD_AC_BEHIND) == 24);
    cok_field_set8(L, d->record, COK_FIELD_AC, 255);
    CHECK(cok_effects_dispatch(&game.effects, d, 0x0a) && cok_field_u8(L, d->record, COK_FIELD_AC) == 1);
    battle_clear();
}

/* 78e4:30c2 (0xa3; a flag-1 removal only): the timer's removal adds 0xa5, 0xa6 (3 minutes, value 0xff, flag 1) and 0xd5, and
 * removes 0x97, 0xa0, 0xa1 and 0xa2 (their first nodes). Run without removing (a flag-0 run): nothing. */
static void test_aurak_spent(void)
{
    static const uint8_t spent[] = {0xa5, 0xa6, 0xd5, 0};
    static const uint8_t kept[] = {0xa3, 0x97, 0xa0, 0xa1, 0xa2, 0};
    cok_character *b, *c;
    cok_effect *n;
    cok_character *d = breath_set(&b, &c, 0xa3, 0xff, &n);
    CHECK(n->on_remove == false);
    n->on_remove = true;
    n->duration = 6;
    CHECK(cok_character_add_effect(d, 0x97, 0, 0xff, false) != NULL);
    CHECK(cok_character_add_effect(d, 0xa0, 0, 0xff, false) != NULL);
    CHECK(cok_character_add_effect(d, 0xa1, 0, 0xff, false) != NULL);
    CHECK(cok_character_add_effect(d, 0xa2, 0, 0xff, false) != NULL);
    b_reset();
    CHECK(cok_effects_run(&game.effects, d, 0xa3, n) && game.vm.status == COK_ECL_OK);
    CHECK(aurak_chain(d, kept) && !aurak_is(d, 0xa6, 3, 0xff, false));
    CHECK(cok_effects_remove(&game.effects, d, NULL, 0xa3) && game.vm.status == COK_ECL_OK);
    CHECK(aurak_chain(d, spent) && aurak_is(d, 0xa6, 3, 0xff, true) && aurak_is(d, 0xa5, 0, 0xff, false));
    CHECK(aurak_is(d, 0xd5, 0, 0xff, false) && cok_character_find_effect(d, 0xa3) == NULL);
    battle_clear();
}

/* 46d (part 46d): the camp's spells with no handler before it, in camp (mode 2): Friends, Slow Poison, Strength,
 * Neutralize Poison, Raise Dead, Resurrection and Restoration (queen_band_c.c's raise block). A camp member is a party
 * record with no combat record (record()); the caster is the selected member and the target its first target. */
static cok_character *raise_member(char name, unsigned status, uint8_t hp, uint8_t most)
{
    cok_character *c = record(name, 0, 0);
    cok_combat_set_field_word(R, c->record, COK_FIELD_STATUS, status);
    cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, status == 0 ? 1 : 0);
    cok_field_set8(R->character, c->record, COK_FIELD_HIT_POINTS, hp);
    cok_field_set8(R->character, c->record, COK_FIELD_MAX_HIT_POINTS, most);
    cok_field_set8(R->character, c->record, COK_FIELD_RACE, 2);
    cok_field_set8_at(R->character, c->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, 14);
    cok_field_set8_at(R->character, c->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 14);
    return c;
}

static void raise_camp(cok_character *caster, cok_character *t, uint8_t spell)
{
    game.vm.mode = 2;
    game.vm.abort = false;
    c6_reset();
    set_target(caster, t, spell);
}

/* Friends (0x0e, 7fd8:04cd): the 2d4 is drawn first and is the effect's value, 9 minutes on remove; the selected member's
 * charisma is base + value, and the effect's end takes it back. Mutants: the dice not drawn (a value of 0), the recompute
 * left out (the charisma unchanged), the charisma of the target taken (the same member here: the selected one is read). */
static void test_raise_friends(void)
{
    cok_character *a = raise_member('A', 0, 10, 10);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE_BASE, COK_SCORE_CHARISMA, 11);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA, 11);
    raise_camp(a, a, 0x0e);
    uint32_t s = 0x3039;
    uint8_t value = cok_dice(&s, 2, 4);
    game.vm.seed = 0x3039;
    CHECK(c4_run(0x0e));
    cok_effect *e = cok_character_find_effect(a, 0x0e);
    CHECK(e != NULL && e->value == value && e->duration > 0 && e->on_remove);
    CHECK(cok_field_u8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA) == 11 + value);
    CHECK(LOGGED("is friendly"));
    clear_effect(a, 0x0e);
    CHECK(cok_field_u8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA) == 11);
}

/* Slow Poison (0x1a, 7fd8:0778). An animated target (status 1) is dropped from the targets, nothing drawn. One without the
 * poison (0x37) is left alone. A poisoned one, dead too: status 0, active 1, hit points 0 to 1 (5 stays 5), the chain 0x37,
 * then 0x16 (3780 minutes, value 0xff) and 0x0f (10 minutes, value 0xff), the last two added in that order. Mutants: the
 * status 1 test left out (the target stays), the 0x0f added first (its order in the chain), the hit points not set to 1. */
static void test_raise_slow_poison(void)
{
    cok_character *a = raise_member('A', 0, 10, 10);
    cok_character *t = raise_member('T', 1, 0, 10);
    raise_camp(a, t, 0x1a);
    cok_character_add_effect(t, 0x37, 0, 0, false);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 1);
    game.vm.seed = 0x3039;
    CHECK(c4_run(0x1a) && game.spell_targets[1] == NULL);
    CHECK(game.vm.seed == 0x3039 && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 1);
    CHECK(cok_character_find_effect(t, 0x16) == NULL);
    /* Not poisoned: nothing. */
    clear_effect(t, 0x37);
    raise_camp(a, t, 0x1a);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 6);
    CHECK(c4_run(0x1a) && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 6);
    CHECK(cok_character_find_effect(t, 0x16) == NULL && cok_character_find_effect(t, 0x0f) == NULL);
    /* Dead and poisoned, with no hit points: up again, the chain. */
    cok_character_add_effect(t, 0x37, 0, 0, false);
    raise_camp(a, t, 0x1a);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 0);
    CHECK(c4_run(0x1a));
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0 && cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 1);
    CHECK(hit_points_of(t) == 1);
    const cok_effect *e = t->effects;
    CHECK(e != NULL && e->id == 0x37);
    CHECK(e->next != NULL && e->next->id == 0x16 && e->next->duration == 3780 && e->next->value == 0xff && e->next->on_remove);
    CHECK(e->next->next != NULL && e->next->next->id == 0x0f && e->next->next->duration == 10 &&
          e->next->next->value == 0xff && e->next->next->on_remove && e->next->next->next == NULL);
    /* Hit points above 0 stay. */
    raise_camp(a, t, 0x1a);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 5);
    CHECK(c4_run(0x1a) && hit_points_of(t) == 5);
}

/* Strength (0x23, 7fd8:0c83). The die by the classes, in order (mage 1d4, cleric or thief 1d6, fighter-type 1d8; the last
 * rolled counts), then the effect 0x26 with value die + 100 for 60 minutes a caster's level, on remove; nothing said. The
 * effect's value is read by party.c's cok_effect_strength: 101 (a die of 1) is 18/100 whatever the base; above it the die is
 * added to the base strength, with the exceptional strength for a fighter above 18. Mutants: the dice in another order (the
 * last counts), the value taken from enlarges (not die + 100), the strength recomputed left out. */
static void test_raise_strength(void)
{
    cok_character *a = raise_member('A', 0, 10, 10);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH, 11);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 11);
    /* The cleric (0), the fighter (2) and the mage (5): three draws, the d8 last. */
    for (unsigned k = 0; k < 7; ++k) set_class(a, k, 0);
    set_class(a, 0, 3);
    set_class(a, 2, 3);
    set_class(a, 5, 3);
    uint32_t s = 0x3039;
    cok_dice(&s, 1, 4);
    cok_dice(&s, 1, 6);
    uint8_t d8 = cok_dice(&s, 1, 8);
    raise_camp(a, a, 0x23);
    game.vm.seed = 0x3039;
    CHECK(c4_run(0x23));
    CHECK(game.vm.seed == s);
    cok_effect *e = cok_character_find_effect(a, 0x26);
    CHECK(e != NULL && e->value == d8 + 100 && e->duration > 0 && e->duration % 60 == 0 && e->on_remove);
    unsigned want = 11u + d8;
    CHECK(cok_field_u8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == (want > 18 ? 18 : want));
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_STRENGTH_EXCEPTIONAL) == (want > 18 ? (want - 18) * 10 : 0));
    CHECK(log_text[0] == '\0' && c4_count(a, 0x26) == 1);
    /* A second cast adds a second 0x26. */
    raise_camp(a, a, 0x23);
    CHECK(c4_run(0x23) && c4_count(a, 0x26) == 2);
    /* The mage alone with a die of 1 (a seed scanned for it): value 101, read back as 18/100. */
    clear_effect(a, 0x26);
    for (unsigned k = 0; k < 7; ++k) set_class(a, k, 0);
    set_class(a, 5, 3);
    uint32_t seed1 = 1; /* the first seed whose d4 is 1 */
    for (;; ++seed1) {
        uint32_t probe = seed1;
        if (cok_dice(&probe, 1, 4) == 1) break;
    }
    raise_camp(a, a, 0x23);
    game.vm.seed = seed1;
    CHECK(c4_run(0x23) && cok_character_find_effect(a, 0x26)->value == 101);
    CHECK(cok_field_u8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == 18);
    CHECK(cok_field_u8(R->character, a->record, COK_FIELD_STRENGTH_EXCEPTIONAL) == 100);
    /* A non-fighter of base 18 is not raised (nothing added); a fighter with the exceptional strength at 100 is not either. */
    clear_effect(a, 0x26);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH, 18);
    cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 18);
    cok_field_set8(R->character, a->record, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, 0);
    raise_camp(a, a, 0x23);
    CHECK(c4_run(0x23) && c4_count(a, 0x26) == 0);
    for (unsigned k = 0; k < 7; ++k) set_class(a, k, 0);
    set_class(a, 2, 3);
    cok_field_set8(R->character, a->record, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, 100);
    raise_camp(a, a, 0x23);
    CHECK(c4_run(0x23) && c4_count(a, 0x26) == 0);
    /* No class level at all: the die is never set, undefined. */
    for (unsigned k = 0; k < 7; ++k) set_class(a, k, 0);
    raise_camp(a, a, 0x23);
    CHECK(!c4_run(0x23) && game.vm.status == COK_ECL_UNDEFINED);
}

/* Neutralize Poison (0x43 and 0x6b, 7fd8:1e5d). An animated target is dropped (nothing drawn); one without the poison is
 * "is unaffected". Else the poison's three effects 0x37, 0x16 and 0x0f go with no damage (the curing flag), "is unpoisoned",
 * the target active and status 0 (from 4 too). Mutants: the damage of 0x0f not held off (hit points fall), the order
 * (0x16's routine removes the first 0x0f itself). */
static void test_raise_neutralize(void)
{
    cok_character *a = raise_member('A', 0, 10, 10);
    cok_character *t = raise_member('T', 4, 0, 10);
    for (uint8_t spell = 0x43; spell <= 0x6b; spell += 0x28) {
        raise_camp(a, t, spell);
        cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 1);
        cok_character_add_effect(t, 0x37, 0, 0, false);
        game.vm.seed = 0x3039;
        CHECK(c4_run(spell) && game.spell_targets[1] == NULL && game.vm.seed == 0x3039);
        CHECK(cok_character_find_effect(t, 0x37) != NULL && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 1);
        clear_effect(t, 0x37);
        /* Not poisoned: "is unaffected", one draw. */
        raise_camp(a, t, spell);
        cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 4);
        game.vm.seed = 0x3039;
        CHECK(c4_run(spell) && LOGGED("is unaffected") && game.vm.seed != 0x3039);
        CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 4);
        /* Poisoned, the chain 0x37, 0x16, 0x0f, unconscious with no hit points. */
        cok_character_add_effect(t, 0x37, 0, 0, false);
        cok_character_add_effect(t, 0x16, 3780, 0xff, true);
        cok_character_add_effect(t, 0x0f, 10, 0xff, true);
        cok_character_add_effect(t, 0x69, 0, 0, false);
        raise_camp(a, t, spell);
        cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 5);
        CHECK(c4_run(spell) && LOGGED("is unpoisoned"));
        CHECK(cok_character_find_effect(t, 0x37) == NULL && cok_character_find_effect(t, 0x16) == NULL &&
              cok_character_find_effect(t, 0x0f) == NULL && cok_character_find_effect(t, 0x69) != NULL);
        CHECK(hit_points_of(t) == 5 && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0);
        CHECK(cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 1);
        clear_effect(t, 0x69);
        /* Unconscious with no hit points: one, and no damage from the 0x0f, as the chain goes. */
        cok_character_add_effect(t, 0x37, 0, 0, false);
        cok_character_add_effect(t, 0x16, 3780, 0xff, true);
        cok_character_add_effect(t, 0x0f, 10, 0xff, true);
        cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 4);
        raise_camp(a, t, spell);
        cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 0);
        CHECK(c4_run(spell) && cok_character_find_effect(t, 0x37) == NULL && cok_character_find_effect(t, 0x0f) == NULL);
        CHECK(hit_points_of(t) == 1 && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0);
    }
}

/* Raise Dead (0x4b, 7fd8:219f): a dead (6) or animated (1) target with a base constitution above 0 and a race that is not
 * an elf's (0 Silvanesti, 1 Qualinesti) is raised: 0x37 removed, status 0, active, the base constitution one less (the most falls, the hit
 * points 1 after it), "is raised". Mutants: the race test left out (an elf raised), status 1 not taken, the hit points set
 * before the recompute (the most's fall takes them). */
static void test_raise_dead(void)
{
    cok_character *a = raise_member('A', 0, 10, 10);
    cok_character *t = raise_member('T', 6, 0, 10);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, 17);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 17);
    cok_effects_ability(&game.effects, t, COK_SCORE_CONSTITUTION);
    uint8_t most17 = cok_field_u8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS);
    /* Status 7 (stone), 8 (gone) and 0 (alive): not raised. */
    static const unsigned keep[] = {0, 7, 8};
    for (size_t i = 0; i < sizeof keep / sizeof *keep; ++i) {
        raise_camp(a, t, 0x4b);
        cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, keep[i]);
        cok_character_add_effect(t, 0x37, 0, 0, false);
        CHECK(c4_run(0x4b) && cok_character_find_effect(t, 0x37) != NULL && !LOGGED("is raised"));
        CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == keep[i]);
        clear_effect(t, 0x37);
    }
    /* Race 0 and 1 (the elves): not raised. */
    for (unsigned race = 0; race <= 1; ++race) {
        cok_field_set8(R->character, t->record, COK_FIELD_RACE, (uint8_t)race);
        raise_camp(a, t, 0x4b);
        cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 6);
        CHECK(c4_run(0x4b) && !LOGGED("is raised") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 6);
    }
    cok_field_set8(R->character, t->record, COK_FIELD_RACE, 2);
    /* Base constitution 0: not raised. */
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, 0);
    raise_camp(a, t, 0x4b);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 6);
    CHECK(c4_run(0x4b) && !LOGGED("is raised"));
    /* Dead, constitution 17 (the most is the recompute's): raised, 16, hit points 1, the most down, the poison gone. */
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, 17);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 17);
    cok_effects_ability(&game.effects, t, COK_SCORE_CONSTITUTION);
    most17 = cok_field_u8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS);
    raise_camp(a, t, 0x4b);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 6);
    cok_character_add_effect(t, 0x37, 0, 0, false);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 0);
    CHECK(c4_run(0x4b) && LOGGED("is raised"));
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0 && cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION) == 16);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS) < most17);
    CHECK(hit_points_of(t) == 1 && cok_character_find_effect(t, 0x37) == NULL);
}

/* Resurrection (0x69, 7fd8:2f60): only a dead (6) target with the raise's constitution and race: the poison removed, status 0,
 * active, the hit points the most, "is resurrected"; the constitution keeps its value. Mutants: status 1 raised (it is not),
 * the constitution taken down, the hit points left as they were. */
static void test_raise_resurrection(void)
{
    cok_character *a = raise_member('A', 0, 10, 10);
    cok_character *t = raise_member('T', 1, 0, 34);
    raise_camp(a, t, 0x69);
    CHECK(c4_run(0x69) && !LOGGED("is resurrected") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 1);
    cok_field_set8(R->character, t->record, COK_FIELD_RACE, 1);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, 6);
    raise_camp(a, t, 0x69);
    CHECK(c4_run(0x69) && !LOGGED("is resurrected") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 6);
    cok_field_set8(R->character, t->record, COK_FIELD_RACE, 2);
    cok_character_add_effect(t, 0x37, 0, 0, false);
    raise_camp(a, t, 0x69);
    CHECK(c4_run(0x69) && LOGGED("is resurrected"));
    CHECK(cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0 && cok_field_u8(R->character, t->record, COK_FIELD_ACTIVE) == 1);
    CHECK(hit_points_of(t) == 34 && cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION) == 14);
    CHECK(cok_character_find_effect(t, 0x37) == NULL);
}

/* Restoration (0x66, 7fd8:2ccc), with the real tables (the cleric and the others' experience). A cleric of 9 with one level
 * drained (10 undrained) and 400,000 of 500,000 experience: level 10, the experience the undrained 500,000 (one level lost
 * and below it), the most and base hit points 62 to 69 (gain 7, the constitution's 0 at the top), hit points 50 to 57, nothing
 * said. A thief and a fighter drained two levels: the level of least need (the thief here) goes up and the experience is the
 * new level's need (not the undrained one: more than one level lost). Nothing lost: only may-train. A knight of order 0: undefined.
 * Mutants: the tie rule, the lost == 1 test dropped, the constitution not divided by the classes, the most copied from the
 * undrained at once (gain ignored). */
static void test_raise_restoration(void)
{
    cok_character *a = raise_member('A', 0, 10, 10);
    cok_character *t = raise_member('T', 0, 50, 62);
    for (unsigned k = 0; k < 7; ++k) set_class(t, k, 0);
    set_class(t, 0, 9);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 0, 10);
    cok_field_set32(R->character, t->record, COK_FIELD_EXPERIENCE, 400000);
    cok_field_set32(R->character, t->record, COK_FIELD_UNDRAINED_EXPERIENCE, 500000);
    cok_field_set8(R->character, t->record, COK_FIELD_UNDRAINED_MAX_HIT_POINTS, 69);
    cok_field_set8(R->character, t->record, COK_FIELD_BASE_HIT_POINTS, 62);
    raise_camp(a, t, 0x66);
    CHECK(c4_run(0x66) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, 0) == 10);
    CHECK(cok_field_u32(R->character, t->record, COK_FIELD_EXPERIENCE) == 500000);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS) == 69);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_BASE_HIT_POINTS) == 69);
    CHECK(hit_points_of(t) == 57 && log_text[0] == '\0');
    /* Nothing lost: no level, no experience change, may-train still set. */
    raise_camp(a, t, 0x66);
    game.vm.seed = 0x3039;
    uint32_t before = cok_field_u32(R->character, t->record, COK_FIELD_EXPERIENCE);
    CHECK(c4_run(0x66) && cok_field_u8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, 0) == 10);
    CHECK(cok_field_u32(R->character, t->record, COK_FIELD_EXPERIENCE) == before && game.vm.seed == 0x3039);
    /* Two levels lost (fighter 8 of 9, thief 8 of 10) with 130,000 of 500,000: the least need takes its level; the experience
     * is that need, whatever the undrained one. */
    for (unsigned k = 0; k < 7; ++k) set_class(t, k, 0);
    set_class(t, 2, 8);
    set_class(t, 6, 8);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 0, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 2, 9);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 6, 10);
    cok_field_set32(R->character, t->record, COK_FIELD_EXPERIENCE, 130000);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 80);
    cok_field_set8(R->character, t->record, COK_FIELD_UNDRAINED_MAX_HIT_POINTS, 98);
    int32_t need_f9 = 0, need_t9 = 0;
    char error[300];
    CHECK(cok_queen_experience(R, t->record, 9, 2, &need_f9, error, sizeof error));
    CHECK(cok_queen_experience(R, t->record, 9, 6, &need_t9, error, sizeof error));
    int32_t least = need_t9 <= need_f9 ? need_t9 : need_f9;
    raise_camp(a, t, 0x66);
    CHECK(c4_run(0x66));
    bool thief = need_t9 <= need_f9;
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, thief ? 6 : 2) == 9);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, thief ? 2 : 6) == 8);
    CHECK((int32_t)cok_field_u32(R->character, t->record, COK_FIELD_EXPERIENCE) == least);
    /* The gain 18 / 3 = 6 (the most 86, hit points 57 to 63, base 69 to 75: no constitution at this level). */
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS) == 86 && hit_points_of(t) == 63 &&
          cok_field_u8(R->character, t->record, COK_FIELD_BASE_HIT_POINTS) == 75);
    /* A tie: a fighter and a thief both at 40 (every class's need past 0x28 is 0x7fffffff): the later class, the thief, takes the
     * level. */
    for (unsigned k = 0; k < 7; ++k) set_class(t, k, 0);
    set_class(t, 2, 40);
    set_class(t, 6, 40);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 2, 41);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 6, 41);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 0, 0);
    cok_field_set32(R->character, t->record, COK_FIELD_EXPERIENCE, 1000);
    cok_field_set32(R->character, t->record, COK_FIELD_UNDRAINED_EXPERIENCE, 0);
    raise_camp(a, t, 0x66);
    CHECK(c4_run(0x66) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, 6) == 41);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, 2) == 40);
    /* The constitution's hit points over the classes: a cleric of 3 (5 undrained) and a mage of 1 (1 undrained), constitution 16
     * (the term 2): two classes lose a level, so the term is divided by 2 (signed, toward 0; 1), taken off the base; gain (40 - 30) / 2 = 5. */
    for (unsigned k = 0; k < 7; ++k) {
        set_class(t, k, 0);
        cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, k, 0);
    }
    set_class(t, 0, 3);
    set_class(t, 5, 1);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 0, 5);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 5, 1);
    cok_field_set8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS, 30);
    cok_field_set8(R->character, t->record, COK_FIELD_UNDRAINED_MAX_HIT_POINTS, 40);
    cok_field_set8(R->character, t->record, COK_FIELD_BASE_HIT_POINTS, 20);
    cok_field_set8(R->character, t->record, COK_FIELD_HIT_POINTS, 25);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, 16);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 16);
    cok_field_set32(R->character, t->record, COK_FIELD_EXPERIENCE, 0);
    cok_field_set32(R->character, t->record, COK_FIELD_UNDRAINED_EXPERIENCE, 0);
    cok_field_set8_at(R->character, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, 14);
    int con = 0;
    if (4 < cok_data_held(R->data, 0x640a + 0)) con = cok_queen_constitution(R, t->record, 0) / 2;
    raise_camp(a, t, 0x66);
    CHECK(c4_run(0x66) && game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_CLASS_LEVEL, 0) == 4);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_MAX_HIT_POINTS) == 35);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_HIT_POINTS) == 30);
    CHECK(cok_field_u8(R->character, t->record, COK_FIELD_BASE_HIT_POINTS) == (uint8_t)(20 + 5 - con));
    game.vm.status = COK_ECL_OK;

    /* A knight of order 0: no row of experience: undefined. */
    for (unsigned k = 0; k < 7; ++k) set_class(t, k, 0);
    set_class(t, 1, 2);
    cok_field_set8_at(R->character, t->record, COK_FIELD_UNDRAINED_LEVEL, 1, 3);
    cok_field_set8(R->character, t->record, COK_FIELD_KNIGHT_ORDER, 0);
    raise_camp(a, t, 0x66);
    CHECK(!c4_run(0x66) && game.vm.status == COK_ECL_UNDEFINED);
    game.vm.status = COK_ECL_OK;
}

/* The conditions the tests above leave open (the review's mutants). Strength is reckoned from the current scores: a weakened
 * cleric (15, now 5) and a fighter of 18/90 with no exceptional strength now are not raised, nor one at 18/100 (the cap); a
 * knight, a paladin and a ranger alone roll the d8, a thief alone the d6; 60 minutes a caster's level. */
static void test_raise_strength_scores(void)
{
    cok_character *a = raise_member('A', 0, 10, 10);
    static const struct { uint8_t class_, base, now, exc_base, exc_now; } none[] = {
        {0, 15, 5, 0, 0}, {2, 18, 18, 90, 0}, {2, 18, 18, 100, 100}};
    for (size_t i = 0; i < sizeof none / sizeof *none; ++i) {
        for (unsigned k = 0; k < 7; ++k) set_class(a, k, k == none[i].class_ ? 9 : 0);
        cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH, none[i].base);
        cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, none[i].now);
        cok_field_set8(R->character, a->record, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, none[i].exc_base);
        cok_field_set8(R->character, a->record, COK_FIELD_STRENGTH_EXCEPTIONAL, none[i].exc_now);
        raise_camp(a, a, 0x23);
        CHECK(c4_run(0x23) && c4_count(a, 0x26) == 0);
    }
    static const struct { uint8_t class_, sides; } die[] = {{1, 8}, {2, 8}, {3, 8}, {4, 8}, {5, 4}, {6, 6}, {0, 6}};
    cok_field_set8(R->character, a->record, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, 0);
    for (size_t i = 0; i < sizeof die / sizeof *die; ++i)
        for (uint32_t seed = 1; seed < 9; ++seed) {
            for (unsigned k = 0; k < 7; ++k) set_class(a, k, k == die[i].class_ ? 9 : 0);
            cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH, 8);
            cok_field_set8_at(R->character, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 8);
            uint32_t s = seed * 0x01234567u;
            raise_camp(a, a, 0x23);
            game.vm.seed = s;
            CHECK(c4_run(0x23));
            cok_effect *e = cok_character_find_effect(a, 0x26);
            uint8_t lv = 0;
            CHECK(queen_spell_level(&game, 0x23, false, &lv));
            CHECK(e != NULL && e->value == cok_dice(&s, 1, die[i].sides) + 100 && e->duration == 60 * lv && game.vm.seed == s);
            clear_effect(a, 0x26);
        }
}

/* An animated member is raised too; the curing flag is clear after Raise Dead and after a Neutralize with no 0x16 (whose own
 * routine clears it). */
static void test_raise_animated(void)
{
    cok_character *a = raise_member('A', 0, 10, 10);
    cok_character *t = raise_member('T', 1, 0, 10);
    cok_character_add_effect(t, 0x37, 0, 0, false);
    raise_camp(a, t, 0x4b);
    CHECK(c4_run(0x4b) && LOGGED("is raised") && cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION) == 13 && hit_points_of(t) == 1);
    CHECK(cok_character_find_effect(t, 0x37) == NULL && game.effects.rolls.curing == 0);
    cok_character_add_effect(t, 0x37, 0, 0, false);
    raise_camp(a, t, 0x43);
    CHECK(c4_run(0x43) && LOGGED("is unpoisoned") && game.effects.rolls.curing == 0);
}

/* A drained member: levels now and before, the most hit points now and before, the base and the hit points, the experience. */
static void raise_drained(cok_character *t, const uint8_t *level, const uint8_t *undrained, uint8_t most, uint8_t most_before,
                          uint8_t con, uint32_t xp, uint32_t xp_before)
{
    const cok_character_layout *L = R->character;
    for (unsigned k = 0; k < 7; ++k) {
        set_class(t, k, level[k]);
        cok_field_set8_at(L, t->record, COK_FIELD_UNDRAINED_LEVEL, k, undrained[k]);
    }
    cok_field_set8(L, t->record, COK_FIELD_MAX_HIT_POINTS, most);
    cok_field_set8(L, t->record, COK_FIELD_UNDRAINED_MAX_HIT_POINTS, most_before);
    cok_field_set8(L, t->record, COK_FIELD_BASE_HIT_POINTS, 40);
    cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 20);
    cok_field_set8_at(L, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, con);
    cok_field_set8_at(L, t->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, con);
    cok_field_set32(L, t->record, COK_FIELD_EXPERIENCE, xp);
    cok_field_set32(L, t->record, COK_FIELD_UNDRAINED_EXPERIENCE, xp_before);
}

#define RAISE_IS(t, level0, level5, xp, most, base)                                                                      \
    (cok_field_u8_at(R->character, (t)->record, COK_FIELD_CLASS_LEVEL, 0) == (level0) &&                                 \
     cok_field_u8_at(R->character, (t)->record, COK_FIELD_CLASS_LEVEL, 5) == (level5) &&                                 \
     cok_field_u32(R->character, (t)->record, COK_FIELD_EXPERIENCE) == (xp) &&                                           \
     cok_field_u8(R->character, (t)->record, COK_FIELD_MAX_HIT_POINTS) == (most) &&                                      \
     cok_field_u8(R->character, (t)->record, COK_FIELD_BASE_HIT_POINTS) == (base))

/* Restoration's other cases (dqk_magic.py's restore has the first three kinds, and a class changed, in the original). */
static void test_raise_restoration_cases(void)
{
    const cok_character_layout *L = R->character;
    cok_character *a = raise_member('A', 0, 10, 10);
    cok_character *t = raise_member('T', 0, 20, 40);
    cok_field_set8(L, t->record, COK_FIELD_MAGIC_ORDER, 1);
    /* A cleric and White Robe both short of 12, which each need 1,000,000: the mage, the later; then the cleric, the last
     * level lost: the experience before. Past the top level no constitution. */
    raise_drained(t, (uint8_t[7]){11, 0, 0, 0, 0, 11, 0}, (uint8_t[7]){12, 0, 0, 0, 0, 12, 0}, 61, 90, 18, 900000, 2000000);
    raise_camp(a, t, 0x66);
    CHECK(c4_run(0x66) && RAISE_IS(t, 11, 12, 1000000, 75, 54));
    /* The levels recomputed: the highest (+0x91) and the THAC0 and saves they give. */
    CHECK(t->record[0x91] == 12 && t->record[0x87] != 0 && t->record[0x8b] != 0);
    CHECK(c4_run(0x66) && RAISE_IS(t, 12, 12, 2000000, 90, 69));
    /* Nothing lost: only may-train is set (here from 1 to 0, then with experience to 1). */
    cok_field_set8(L, t->record, COK_FIELD_MAY_TRAIN, 1);
    cok_field_set32(L, t->record, COK_FIELD_EXPERIENCE, 1000000);
    CHECK(c4_run(0x66) && RAISE_IS(t, 12, 12, 1000000, 90, 69) && cok_field_u8(L, t->record, COK_FIELD_MAY_TRAIN) == 0);
    cok_field_set32(L, t->record, COK_FIELD_EXPERIENCE, 1300000);
    CHECK(c4_run(0x66) && cok_field_u8(L, t->record, COK_FIELD_MAY_TRAIN) == 1);
    /* A constitution of 3 (-2 a level) over two classes, one drained to nothing (it still counts): 1 given to the base. */
    raise_drained(t, (uint8_t[7]){3, 0, 0, 0, 0, 0, 0}, (uint8_t[7]){5, 0, 0, 0, 0, 1, 0}, 40, 70, 3, 0, 0);
    raise_camp(a, t, 0x66);
    CHECK(c4_run(0x66) && RAISE_IS(t, 3, 1, 0, 50, 51)); /* a mage's first level needs 0: the least */
    /* The top level of 10: from 8 to 9 the constitution's 2 is taken off the base, from 9 to 10 none. */
    raise_drained(t, (uint8_t[7]){8, 0, 0, 0, 0, 0, 0}, (uint8_t[7]){10, 0, 0, 0, 0, 0, 0}, 40, 60, 16, 0, 0);
    raise_camp(a, t, 0x66);
    CHECK(c4_run(0x66) && cok_field_u8(L, t->record, COK_FIELD_BASE_HIT_POINTS) == 48);
    CHECK(c4_run(0x66) && cok_field_u8(L, t->record, COK_FIELD_BASE_HIT_POINTS) == 58);
    /* The last level lost with more experience than before the drain: the level's need all the same. */
    raise_drained(t, (uint8_t[7]){9, 0, 0, 0, 0, 0, 0}, (uint8_t[7]){10, 0, 0, 0, 0, 0, 0}, 40, 60, 16, 600000, 500001);
    int32_t need = 0;
    char error[200];
    CHECK(cok_queen_experience(R, t->record, 10, 0, &need, error, sizeof error));
    raise_camp(a, t, 0x66);
    CHECK(c4_run(0x66) && RAISE_IS(t, 10, 0, (uint32_t)need, 60, 60));
    /* The most not below the one before the drain: the level only. */
    raise_drained(t, (uint8_t[7]){8, 0, 0, 0, 0, 0, 0}, (uint8_t[7]){9, 0, 0, 0, 0, 0, 0}, 70, 60, 16, 0, 0);
    raise_camp(a, t, 0x66);
    CHECK(c4_run(0x66) && cok_field_u8_at(L, t->record, COK_FIELD_CLASS_LEVEL, 0) == 9 && hit_points_of(t) == 20);
    CHECK(cok_field_u8(L, t->record, COK_FIELD_MAX_HIT_POINTS) == 70 && cok_field_u8(L, t->record, COK_FIELD_BASE_HIT_POINTS) == 40);
    /* A constitution 177e:20ce sets nothing for: undefined below the top level, not read from it on. */
    static const uint8_t unset[] = {2, 20};
    for (size_t i = 0; i < sizeof unset; ++i) {
        raise_drained(t, (uint8_t[7]){9, 0, 0, 0, 0, 0, 0}, (uint8_t[7]){10, 0, 0, 0, 0, 0, 0}, 40, 60, unset[i], 0, 0);
        raise_camp(a, t, 0x66);
        CHECK(c4_run(0x66));
        raise_drained(t, (uint8_t[7]){8, 0, 0, 0, 0, 0, 0}, (uint8_t[7]){10, 0, 0, 0, 0, 0, 0}, 40, 60, unset[i], 0, 0);
        raise_camp(a, t, 0x66);
        CHECK(!c4_run(0x66) && game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "20ce") != NULL);
    }
    game.vm.status = COK_ECL_OK;
}
#undef RAISE_IS

int main(void)
{
    struct stat st;
    if (stat("DQKAssets/DISK2/DUNGCOM.TLB", &st) != 0) {
        puts("queen fight: no DQKAssets/; the battle's leadership not checked");
        return 0;
    }
    cok_keyboard keys = {no_key, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, &hooks));
    /* The battle's ground (set 1: no palette cycle, so no draw), for the report's window. */
    CHECK(cok_adventure_drawing(&game)->arena_tiles(&game, false, 1));
    CHECK(cok_adventure_drawing(&game)->arena_load_icon(&game, "CPIC.TLB", 64, ICON_SLOT));
    test_leadership();
    test_fled();
    test_combat_records();
    test_aging();
    test_pick_listed();
    test_geometry();
    test_spell_choice();
    test_hit_bonus();
    test_damage();
    test_ranger();
    test_forget();
    test_strike();
    test_hit_event();
    test_helpless_blow();
    test_report_text();
    test_report_cells();
    test_report_pause();
    test_report_spell();
    test_report_kill();
    test_report_quiet();
    test_attack_facing();
    test_attack_wait();
    test_attack_missile();
    test_flight();
    test_flight_place();
    test_missile_pictures();
    test_item_type_at();
    test_use_up();
    test_sweep();
    test_kill_dqk();
    test_kill_off_view();
    test_under_cloud();
    test_qcloud_lay();
    test_qcloud_occupant();
    test_qcloud_age();
    test_qcloud_dispel();
    test_qcloud_edges();
    test_qsquare_stinking();
    test_qsquare_cloudkill();
    test_qsquare_blade();
    test_qsquare_round_end();
    test_qsquare_acid();
    test_qsquare_cough();
    test_qsquare_occupant();
    test_battle_only_leave_place();
    test_flash_draws();
    test_caster_level();
    test_resist_level();
    test_spell_range();
    test_spell_duration();
    test_magic_missile();
    test_cure_light();
    test_queen_save();
    test_spell_apply();
    test_spell_touch();
    test_spell_touch_slot();
    test_plain_apply();
    test_bless_curse();
    test_prayer();
    test_mirror_image();
    test_dispel_evil();
    test_fire_touch();
    test_spell_damage();
    test_band_a2_damage();
    test_band_a2_heals();
    test_band_a2_cure();
    test_applied_only();
    test_invisible_sees();
    test_held_ends_turn();
    test_cancel_word();
    test_own_hook_missing();
    test_effects_four_charm();
    test_effects_four_silence();
    test_effects_four_confusion();
    test_effects_four_terror();
    test_band_b2_fireball();
    test_band_b2_flame();
    test_band_b2_ice();
    test_band_b3_straight();
    test_band_b3_lengths();
    test_band_b3_save();
    test_band_b3_bounce();
    test_band_b3_second_bounce();
    test_band_b3_caster_bounce();
    test_band_b3_wrap();
    test_band_b3_open();
    test_band_b3_offmap();
    test_band_b3_own_cell();
    test_band_b3_lightning();
    test_band_b3_lightning_wet();
    test_band_b3_javelin();
    test_tails_damage_camp();
    test_effects5_poison();
    test_effects5_drain();
    test_effects5_wasting();
    test_effects5_disease();
    test_band_d_fire_absorb();
    test_band_d_slow_poison();
    test_band_d_dance_armour();
    test_band_d_mass_invisibility();
    test_queen_touch_copy();
    test_cone();
    test_cone_of_cold();
    test_meteor_try();
    test_meteor_swarm();
    test_band_c2_sleep();
    test_band_c2_entangle();
    test_band_c2_confusion();
    test_band_c2_fear();
    test_effects2_resist();
    test_effects2_shield();
    test_effects2_barkskin_ray();
    test_effects2_globes();
    test_effects2_resistant();
    test_effects2_applied_only();
    test_effects3_images();
    test_effects3_haste();
    test_effects3_slow();
    test_effects3_prayer();
    test_effects3_missiles();
    test_effects3_add_invisible();
    test_effects3_pool();
    test_undead_a_cold();
    test_undead_a_cancels();
    test_undead_a_poison();
    test_undead_a_save_20();
    test_band_c1_order();
    test_band_c1_bonus();
    test_band_c1_forced();
    test_band_c1_animal_forced();
    test_band_c1_effect_96();
    test_band_c1_faerie_last();
    test_band_c1_charm_monsters();
    test_band_c1_charm_person();
    test_band_c1_charm_mammal();
    test_band_c1_snakes();
    test_band_c1_row_47();
    test_band_c3_fumble();
    test_band_c3_feeblemind_shift();
    test_effects_feeblemind();
    test_effects_berserk();
    test_band_c4_hasten();
    test_band_c4_slow();
    test_band_c4_enlarge();
    test_band_c4_reduce();
    test_band_c5_hammer();
    test_band_c5_hammer_limits();
    test_band_c5_round_end();
    test_band_c5_remove();
    test_band_c5_power();
    test_band_c5_power_flag();
    test_band_c5_remove_curse();
    test_raise_friends();
    test_raise_slow_poison();
    test_raise_strength();
    test_raise_neutralize();
    test_raise_dead();
    test_raise_resurrection();
    test_raise_restoration();
    test_raise_strength_scores();
    test_raise_animated();
    test_raise_restoration_cases();
    test_band_c6_heal_cures();
    test_band_c6_heal_full();
    test_band_c6_sticks_smash();
    test_band_c6_sticks_snakes();
    test_band_c6_cause_disease();
    test_band_c6_harm();
    test_band_c6_slay();
    test_band_c6_poison();
    test_spiders_bite();
    test_spiders_events();
    test_spiders_gaze();
    test_band_c6_heal_all();
    test_band_c6_cause_disease_fails();
    test_band_c7_dispel_chance();
    test_band_c7_dispel_targets();
    test_band_c7_dispel_removal();
    test_band_c7_dispel_clouds();
    test_dispelc_taken();
    test_dispelc_cells();
    test_dispelc_again();
    test_dispelc_stale();
    test_dispelc_kinds();
    test_band_c7_door();
    test_band_c7_shield_computer();
    test_band_c7_shield_menu();
    test_band_c7_shield_underwater();
    test_band_d1_drain();
    test_band_d1_destruction();
    test_band_d1_disintegrate();
    test_band_d1_flesh();
    test_band_d1_item_power();
    test_band_d3_death_weights();
    test_band_d3_death_pool();
    test_band_d3_death_quiet();
    test_band_d3_death_local();
    test_band_d3_pw_bounds();
    test_band_d3_pw_most();
    test_band_d3_pw_group();
    test_band_d3_pw_slot();
    test_band_d3_gaze();
    test_band_d3_stone_self();
    test_band_d3_pw_cancel();
    test_band_d3_pw_group_slot();
    test_band_d3_death_quiet_copy();
    test_band_d3_stone_self_word();
    test_band_d4_prot_fire();
    test_band_d4_pw_stun();
    test_band_d4_pw_blind();
    test_band_d5_mass_charm();
    test_band_d5_otto();
    test_band_d6_summon_order();
    test_band_d6_summon_cells();
    test_band_d6_summon_after();
    test_band_d6_summon_walk();
    test_band_d6_summon_none();
    test_band_d6_summon_stops();
    test_band_d6_stone_refusal();
    test_band_d6_stone_body();
    test_undead_b_drain();
    test_undead_b_drain_class();
    test_undead_b_drain_ends();
    test_undead_b_drain_forget();
    test_undead_b_paralysis();
    test_undead_b_touch();
    test_undead_b_mummy();
    test_undead_c_type7();
    test_undead_c_needs_bonus();
    test_undead_c_fire_dice();
    test_undead_c_bonus_half();
    test_undead_d_stench();
    test_undead_d_flags();
    test_undead_d_mummy();
    test_undead_d_gaze();
    test_mages_fire_touch();
    test_mages_armour();
    test_mages_mind_guard();
    test_mages_cold_weak();
    test_draconians_grip_lose();
    test_draconians_grip_keep();
    test_draconians_grip_hammer();
    test_draconians_grip_negative();
    test_draconians_venom();
    test_draconians_stops();
    /* part 39g: the acid pools (0x9c) and the disarm (0x99) */
    test_acid_pools();
    test_acid_pool_body();
    test_acid_disarm();
    test_breath_cone_fire();
    test_breath_cone_value();
    test_breath_cone_side();
    test_breath_cone_kinds();
    test_breath_cone_baldric();
    test_breath_cone_protect();
    test_breath_cone_stops();
    test_breath_cone_shapes();
    test_breath_cone_dice();
    /* part 36b: the dragons' breath */
    test_breath_wide_poison();
    test_breath_wide_value();
    test_breath_wide_steam();
    test_breath_bolt_lightning();
    test_breath_bolt_value();
    test_breath_bolt_empty();
    test_breath_wide_reach();
    test_breath_bolt_reach();
    test_breath_stops();
    test_shadow_immolate();
    test_shadow_ray_value();
    test_shadow_ray();
    test_shadow_ray_made();
    test_shadow_ray_side();
    test_aurak_reach();
    test_aurak_skip();
    test_aurak_breath_failed();
    test_aurak_breath_made();
    test_aurak_round();
    test_aurak_no_one();
    test_aurak_bolts();
    test_aurak_felled();
    test_aurak_no_target();
    test_aurak_stops();
    test_aurak_size();
    /* part 37a: the IRON GOLEM and the fire monsters */
    test_golem_rows();
    test_golem_heal();
    test_golem_slow();
    test_golem_event9();
    test_golem_cold_double();
    test_golem_fire_fed();
    test_golem_fire_shield();
    test_golem_minion_burst();
    /* part 37c: the mound's and the squid's engulf, the mound's damage, the smother, held fast and the squeeze */
    test_engulf_mound_damage();
    test_engulf_mound();
    test_engulf_squid();
    test_engulf_smother();
    test_engulf_held();
    test_engulf_squeeze();
    test_spore_burst();
    test_spore_touch();
    test_spore_disease();
    /* part 37e: the FIRESHADOW's skin and green touch */
    test_greenfire_skin();
    test_greenfire_touch();
    test_greenfire_burn();
    test_greenfire_timer();
    /* part 37g: the BLACK PUDDING, the DISIR and the NPCs' save */
    test_pudding_dissolve();
    test_pudding_skin();
    test_pudding_hide();
    test_pudding_venom();
    test_pudding_crippled();
    test_pudding_hardy();
    /* part 37h: the EYE OF THE DEEP, the GIANT ANEMONE and the troll's regeneration */
    test_sea_eye();
    test_sea_eye_side();
    test_sea_sting();
    test_sea_acid();
    test_sea_damage_text();
    test_sea_regenerate();
    test_throes_add();
    test_throes_bozak();
    test_throes_enchanted();
    test_throes_sivak();
    test_throes_guard();
    test_throes_null();
    test_throes_ninth();
    test_throes_freed();
    test_throes_nesting();
    test_aurak_mad();
    test_aurak_mad_turn();
    test_aurak_form();
    test_aurak_rage();
    test_aurak_spent();
    test_timers_mending();
    test_timers_rot();
    test_timers_rot_camp();
    test_timers_cures();
    test_timers_water();
    test_guard_type80();
    test_guard_bonus();
    test_guard_slain();
    test_guard_attacks();
    test_guard_gains();
    test_guard_power_node();
    /* part 37i: the BEHOLDER's rays and spells */
    test_beholder_rays();
    test_beholder_bands();
    test_beholder_wounds();
    test_beholder_saves();
    test_beholder_spells();
    test_beholder_none();
    test_beholder_unseen();
    test_beholder_walled();
    test_beholder_columns();
    test_beholder_kept();
    /* part 38b: the worn items and the spells' guards */
    test_worn_fire();
    test_worn_displaced();
    test_worn_speed();
    test_worn_animal();
    test_worn_blink();
    test_worn_globe();
    test_worn_terrified();
    test_worn_dispel();
    /* part 38a: the power-0 weapons */
    test_weapons_hoopak();
    test_weapons_disrupt();
    test_weapons_lance();
    test_weapons_slayer();
    test_weapons_vorpal();
    /* part 38c: the GORGON's stone breath */
    test_gorgon_breath();
    test_gorgon_spent();
    test_gorgon_ally();
    test_gorgon_no_aim();
    test_gorgon_cone();
    /* part 38e: the stoning and paralysing gazes */
    test_gazes_stone();
    test_gazes_mirror();
    test_gazes_paralyse();
    test_gazes_ally();
    test_gazes_side();
    /* part 38f: the touches and blows */
    test_touch_stone();
    test_touch_stun();
    test_touch_stunned();
    test_touch_bite();
    test_touch_shock();
    test_touch_giant();
    test_touch_plus3();
    /* part 38h: the blade by form */
    test_claws_forms();
    test_claws_default();
    test_claws_row();
    test_claws_strike();
    /* part 38i: the side changes (the turncoat, the berserk side and their removals) */
    test_sides_turncoat();
    test_sides_berserk();
    test_sides_removal_runs();
    /* part 39c: the AURAK's blast and zap */
    test_blast_explodes();
    test_blast_flag0();
    test_blast_zap();
    test_blast_exact();
    cok_party_free(&game.party);
    puts("queen fight tests passed");
    return 0;
}
