#define _POSIX_C_SOURCE 200809L /* mkdtemp */

/* The Dark Queen of Krynn's levels (src/queen_levels.c) and the tables of
 * its data segment they read (src/data_dark_queen.c), against the original's
 * bytes in build/DQK_FULL.EXE (make dqk-merged) and the party of its shipped
 * saved game in DQKAssets/ (the checks needing either are skipped, with a
 * line saying so, where it is not there). */
#include "adventure.h"
#include "ai.h"
#include "arena.h"
#include "camp.h"
#include "cast.h"
#include "cloud.h"
#include "combat.h"
#include "ecl.h"
#include "dark_queen.h"
#include "queen_vault.h"
#include "queen_view.h"
#include "treasure.h"
#include "data_dark_queen.h"
#include "field.h"
#include "hlib.h"
#include "party.h"
#include "queen.h"
#include "queen_camp.h"
#include "queen_items.h"
#include "queen_levels.h"
#include "queen_modify.h"
#include "queen_shop.h"
#include "round.h"
#include "rules.h"
#include "step.h"
#include "rules_dark_queen_magic.h"
#include "test_temp.h"
#include "vga.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static const cok_rules *const R = &cok_rules_dark_queen;

/* A spell's name (magic.c's cok_spell_name, not linked here). */
static const char *spell_name(unsigned id)
{
    return id >= 1 && id < R->spells.count ? R->spells.names[id - 1] : NULL;
}

static size_t read_whole(const char *path, uint8_t *out, size_t size)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) return 0;
    size_t n = fread(out, 1, size, f);
    fclose(f);
    return n;
}

/* The tables byte for byte against the executable's data segment (DS
 * 0x422e: image paragraph 0x322e). */
static void test_tables(void)
{
    static uint8_t exe[1 << 20];
    size_t size = read_whole("build/DQK_FULL.EXE", exe, sizeof exe);
    if (size == 0) {
        puts("dark queen: build/DQK_FULL.EXE not built (make dqk-merged); its tables not checked");
        return;
    }
    CHECK(exe[0] == 'M' && exe[1] == 'Z');
    size_t header = (size_t)(exe[8] | exe[9] << 8) * 16, ds = header + (size_t)0x322e * 16;
    const cok_data_segment *D = R->data;
    CHECK(D == &cok_dark_queen_data && D->table_count > 0);
    for (size_t i = 0; i < D->table_count; ++i) {
        const cok_ds_table *t = &D->tables[i];
        CHECK(t->stride == 1 && ds + t->offset + t->size <= size);
        CHECK(memcmp(exe + ds + t->offset, t->bytes, t->size) == 0);
    }
}

/* The experience a level needs (8bcc:0e9c): the table's by level up to
 * 17, past it so much a level more, nothing past 0x28; a row for each
 * class by the deity, the order, the robes. */
static void test_experience(void)
{
    uint8_t c[COK_CHARACTER_MAX] = {0};
    char error[200];
    int32_t need;
    /* A fighter (row 2): 2,001 for the second level, 1,000,001 for the 12th. */
    CHECK(cok_queen_experience(R, c, 2, 2, &need, error, sizeof error) && need == 2001);
    CHECK(cok_queen_experience(R, c, 12, 2, &need, error, sizeof error) && need == 1000001);
    CHECK(cok_queen_experience(R, c, 17, 2, &need, error, sizeof error) && need == 2250001);
    CHECK(cok_queen_experience(R, c, 20, 2, &need, error, sizeof error) &&
          need == 2250001 + 3 * 250000);
    CHECK(cok_queen_experience(R, c, 0x29, 2, &need, error, sizeof error) && need == 0x7fffffff);
    /* A cleric of Paladine (deity 1) row 0, of Sirrion (5) row 1. */
    c[0x19b] = 1;
    CHECK(cok_queen_experience_row(R, c, 0) == 0);
    c[0x19b] = 5;
    CHECK(cok_queen_experience_row(R, c, 0) == 1);
    /* A knight's by the order; none has no row. */
    CHECK(cok_queen_experience_row(R, c, 1) == -1);
    CHECK(!cok_queen_experience(R, c, 3, 1, &need, error, sizeof error) && error[0] != '\0');
    for (int order = 1; order <= 3; ++order) {
        c[0x19a] = (uint8_t)order;
        CHECK(cok_queen_experience_row(R, c, 1) == order + 2);
    }
    CHECK(cok_queen_experience_row(R, c, 3) == 10 && cok_queen_experience_row(R, c, 4) == 6 &&
          cok_queen_experience_row(R, c, 6) == 9 && cok_queen_experience_row(R, c, 7) == -1);
    c[0x19d] = 1;
    CHECK(cok_queen_experience_row(R, c, 5) == 7);
    c[0x19d] = 2;
    CHECK(cok_queen_experience_row(R, c, 5) == 8);
}

/* The six characters of the shipped saved game, which the original had
 * recomputed (stats and levels) as it made them, recomputed again
 * (8bcc:07f1, 177e:0be2): every byte of each record the same but its
 * pointers. The hundred more cases of the original's own recompute
 * (the party of dqk_add's, a character trained) are the checks in
 * tools/dosbox/checks/. */
static void test_party_again(void)
{
    static uint8_t data[8192];
    static cok_item_types types;
    char error[300];
    if (read_whole("DQKAssets/SAVE/SAVGAMA.QSV", data, sizeof data) == 0 ||
        !cok_item_types_read_at("DQKAssets/DISK1/ITEMS.DAT", 0, &types, error, sizeof error)) {
        puts("dark queen: no DQKAssets/SAVE/SAVGAMA.QSV or ITEMS.DAT; its party's levels not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    size_t at = 0x40f, count = (size_t)(data[0x40d] | data[0x40e] << 8);
    CHECK(count == 6);
    for (size_t i = 0; i < count; ++i) {
        cok_character c;
        size_t used;
        CHECK(cok_character_from_bytes(&c, R, data + at, sizeof data - at, 0, &used, error,
                                       sizeof error));
        uint8_t before[COK_CHARACTER_MAX];
        memcpy(before, c.record, L->size);
        CHECK(cok_character_stats(&c, R, &types, error, sizeof error));
        CHECK(cok_character_levels(&c, R, &types, error, sizeof error));
        CHECK(cok_character_stats(&c, R, &types, error, sizeof error));
        for (size_t k = 0; k < L->size; ++k)
            if (!cok_field_pointer_at(L, (long)k) && before[k] != c.record[k])
                fprintf(stderr, "character %zu +0x%03zx: %02x, recomputed %02x\n", i, k,
                        before[k], c.record[k]);
        for (size_t k = 0; k < L->size; ++k)
            CHECK(cok_field_pointer_at(L, (long)k) || before[k] == c.record[k]);
        at += used;
        cok_character_free(&c);
    }
}

static bool have_assets(void)
{
    FILE *f = fopen("DQKAssets/DISK3/ECL.GLB", "rb");
    if (f == NULL) return false;
    fclose(f);
    return true;
}

static int no_keys(void *context)
{
    (void)context;
    return -1;
}

/* A Dark Queen character as its .QCH holds it (test_adventure's dqk_member). */
static cok_character *dqk_member(const cok_adventure *game, const char *base)
{
    char error[300];
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    CHECK(cok_character_read_file(c, R, "DQKAssets/SAVE", base, "QCH", &game->item_types, error,
                                  sizeof error));
    return c;
}

/* A record of the shared game as a combatant at x, y (test_round's record(), for Dark Queen). */
static void place(cok_adventure *game, cok_character *c, int8_t x, int8_t y)
{
    cok_combat *k = &game->combat;
    cok_combatant *e = &k->combatant[k->count];
    e->x = x;
    e->y = y;
    e->size = 1;
    e->character = c;
    ++k->count;
    k->combatant[k->count].size = 0;
    k->combatant[k->count].character = NULL;
    CHECK(cok_combat_occupy(k, R));
}

/* The round's start (dqk 5045:059d's loop, 52db:0004) in Dark Queen's game. CINDER (strength 12,
 * base movement 12) carries 640, over her allowance of 100 by more than 0x200: the load caps her
 * movement at 9 (177e:038c, 6346:03e6's), which her round's start doubles to 0x12. Var 0x3c (the
 * gate) takes a third of that unless effect 0x96 is on her; a cloud under her stops her items and
 * her casting (52db:0004's +1 and +2); with var 0x3c set, her ammunition is none (51c2:10cd). */
static void test_round_start_queen(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the round's start not checked");
        return;
    }
    /* Dark Queen's descriptor has no fight block yet, so its battlefield's cloud tile is 0 (the
     * probe's cloud is inert): this copy gives it Champions' 0x1e (6beb:0c9d). */
    static cok_rules rules;
    rules = *R;
    rules.fight.cloud_tile = 0x1e;
    static cok_adventure game;
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    CHECK(cok_adventure_open(&game, &rules, "DQKAssets", &keys, &hooks));
    const cok_character_layout *L = R->character;
    cok_character *c = dqk_member(&game, "'CINDER'");
    CHECK(cok_party_add(&game.party, R, c));
    c->combat = calloc(1, sizeof *c->combat);
    CHECK(c->combat != NULL);
    uint8_t *r = c->record;
    cok_field_set8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 12);
    cok_field_set8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL, 0);
    cok_field_set8(L, r, COK_FIELD_BASE_MOVEMENT, 12);
    cok_field_set16(L, r, COK_FIELD_WEIGHT, 640);
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_HOSTILE, 0);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_combat *k = &game.combat;
    memset(k->cells, COK_COMBAT_FLOOR, sizeof k->cells);
    k->count = 1; /* combatant 0 is no one's (test_round's reset) */
    place(&game, c, 5, 5);
    cok_ecl *vm = &game.vm;
    vm->seed = 1;
    CHECK(cok_combat_round_start(&game, c));
    CHECK(cok_field_u8(L, r, COK_FIELD_MOVEMENT) == 9 && c->combat->movement == 0x12);
    CHECK(c->combat->may_use == 1);
    /* Var 0x3c takes a third of the doubled movement (6); effect 0x96 leaves it whole (and no
     * effect is removed here: remove_effect asserts for an id that is no named effect). */
    cok_ecl_set_var(vm, COK_VAR_RECORD_EFFECT, 1);
    CHECK(cok_combat_round_start(&game, c) && c->combat->movement == 6);
    CHECK(cok_character_add_effect(c, 0x96, 0, 0x10, false) != NULL);
    CHECK(cok_combat_round_start(&game, c) && c->combat->movement == 0x12);
    /* A cloud under her (52db:0004: the marks' kind, 5837:0bd1, any of 0x1b-0x1d): no items and no casting. Acid (0x46) and
     * Champions' cloud tile are no kind. */
    cok_ecl_set_var(vm, COK_VAR_RECORD_EFFECT, 0);
    static const struct { uint8_t tile; bool cloud; } unders[] = {{0x1b, true}, {0x1c, true}, {0x1d, true}, {0x46, false},
                                                                  {0x1e, false}};
    for (size_t i = 0; i < sizeof unders / sizeof unders[0]; ++i) {
        k->cells[5][5] = unders[i].tile;
        CHECK(cok_combat_round_start(&game, c));
        CHECK(c->combat->may_use == !unders[i].cloud && (!unders[i].cloud || c->combat->may_cast == 0));
    }
    k->cells[5][5] = COK_COMBAT_FLOOR;
    CHECK(cok_combat_round_start(&game, c) && c->combat->may_use == 1);
    /* Ammunition: a weapon's type (the item's type at the rules' record offset) with flags 0x0a
     * or 0x0c has some; with var 0x3c set it has none. */
    CHECK(game.item_types.record_type_at == R->item_record.type);
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[R->item_record.type] = 5;
    size_t at = c->item_count;
    CHECK(cok_character_insert_item(c, at, item));
    c->slots[0] = at + 1;
    size_t ammo = 9;
    bool has = true;
    game.item_types.type[5][14] = 0x0c;
    CHECK(cok_combat_ammunition(&game, c, &ammo, &has) && has && ammo == 0);
    game.item_types.type[5][14] = 0x0a;
    CHECK(cok_combat_ammunition(&game, c, &ammo, &has) && has && ammo == 0);
    game.item_types.type[5][14] = 0x04;
    CHECK(cok_combat_ammunition(&game, c, &ammo, &has) && !has && ammo == 0);
    game.item_types.type[5][14] = 0x0c;
    cok_ecl_set_var(vm, COK_VAR_RECORD_EFFECT, 1);
    CHECK(cok_combat_ammunition(&game, c, &ammo, &has) && !has && ammo == 0);
    cok_ecl_set_var(vm, COK_VAR_RECORD_EFFECT, 0);
    /* Effect 0xb2 (event 0x12's list) runs its handler at the round's start (dqk 7e76:0dc6, queen_effect.c's held
     * fast, part 37c): the block's movement left is 0, and the round's start goes on. */
    CHECK(cok_character_add_effect(c, 0xb2, 0, 0x10, false) != NULL);
    c->combat->movement = 5;
    CHECK(cok_combat_round_start(&game, c) && game.vm.status == COK_ECL_OK);
    CHECK(c->combat->movement == 0);
    cok_adventure_close(&game);
}

/* The first turn's dispatch (dqk 5045:078b) in Dark Queen's game: a party member that can act
 * (+0x18b) stops at the command menu (5045:08cf), a computer's turn at 5bb8:0000, and a member
 * that cannot act is ended at once (08cf's 51c2:0c11: initiative, spell, guard and movement
 * zeroed). --combat's stubs do not pass over those stops. The round's end, the turn's tail and the
 * battle's end are cited stops too. */
static void test_turn_dispatch(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the turn's dispatch not checked");
        return;
    }
    static cok_rules rules;
    rules = *R;
    rules.fight.cloud_tile = 0x1e;
    static cok_adventure game;
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    CHECK(cok_adventure_open(&game, &rules, "DQKAssets", &keys, &hooks));
    const cok_character_layout *L = R->character;
    cok_character *c = dqk_member(&game, "'CINDER'");
    CHECK(cok_party_add(&game.party, R, c));
    c->combat = calloc(1, sizeof *c->combat);
    CHECK(c->combat != NULL);
    uint8_t *r = c->record;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_HOSTILE, 0);
    cok_field_set8(L, r, COK_FIELD_COMPUTER, 0);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_combat *k = &game.combat;
    memset(k->cells, COK_COMBAT_FLOOR, sizeof k->cells);
    k->count = 1;
    place(&game, c, 5, 5);
    game.vm.seed = 1;
    CHECK(cok_combat_round_start(&game, c));
    c->combat->initiative = 5;
    /* A party member that can act reads the command menu (5045:08cf): with no keys the run ends
     * there, its turn not ended and its initiative kept. */
    CHECK(cok_combat_act(&game, c, false) && game.vm.status == COK_ECL_OK);
    CHECK(c->combat->initiative == 5);
    /* A spell pending is cast first (5045:08e3, no stop): see test_pending_act. */
    /* One that cannot act (+0x18b 0): ended at once, its initiative, spell, guard and movement
     * zero (51c2:0c11), with a spell and movement set beforehand. */
    game.vm.status = COK_ECL_OK;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 0);
    c->combat->spell = 3;
    c->combat->guarding = 1;
    c->combat->movement = 2;
    CHECK(cok_combat_act(&game, c, false) && game.vm.status == COK_ECL_OK);
    CHECK(c->combat->initiative == 0 && c->combat->spell == 0);
    CHECK(c->combat->guarding == 0 && c->combat->movement == 0);
    /* A computer's turn is 5bb8:0000 (queen_computer): with no enemy the pick finds none, and the
     * turn is guarded and ends (5bb8:0209's guard, 0fec). */
    game.vm.status = COK_ECL_OK;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    c->combat->initiative = 5;
    game.vm.character = r; /* round.c's cok_combat_turn (933): the View's record for the weapon */
    CHECK(cok_combat_act(&game, c, true) && game.vm.status == COK_ECL_OK);
    CHECK(c->combat->initiative == 0);
    c->combat->initiative = 5;
    /* --combat's stubs do not pass over the stops: the party's menu (no keys: kept), the
     * computer's turn. */
    static const cok_combat_stub stubs[] = {COK_COMBAT_PASS, COK_COMBAT_MELEE};
    for (size_t i = 0; i < sizeof stubs / sizeof stubs[0]; ++i) {
        game.combat_stub = stubs[i];
        game.vm.status = COK_ECL_OK;
        CHECK(cok_combat_act(&game, c, false) && game.vm.status == COK_ECL_OK);
        CHECK(c->combat->initiative == 5);
        game.vm.status = COK_ECL_OK;
        CHECK(cok_combat_act(&game, c, true) && game.vm.status == COK_ECL_OK);
        c->combat->initiative = 5;
    }
    game.combat_stub = COK_COMBAT_UNPORTED;
    /* The keys ran out at the menus above: the run is over, and the tail, the round's end and
     * the battle's end are checked on their own (test_round_end). */
    cok_adventure_close(&game);
}

/* The scripted keys and the log of test_round_end. */
typedef struct {
    const char *keys;
    size_t at, length;
    char log[4096];
    char calls[256]; /* test_sound_calls: the sound's calls as "<call>:<value>;" */
} end_script;
static end_script es;

static int end_read(void *context)
{
    end_script *e = context;
    if (e->at == e->length) return -1;
    return (unsigned char)e->keys[e->at++];
}

static void end_log(cok_adventure *game, const char *kind, const char *text, void *context)
{
    (void)game;
    end_script *e = context;
    size_t used = strlen(e->log);
    snprintf(e->log + used, sizeof e->log - used, "%s: %s;", kind, text);
}

#define END_LOGGED(text) (strstr(es.log, text) != NULL)

/* The turn's tail (5045:059d's: the pending lists, damage type 0, the demonstration's key test,
 * the colour cycles), the round's end (5045:0f6c: the clouds, the teammate's text, the Continue
 * question) and the battle's end (5045:0001: effect 0xb0, the charm test, the icons), on the
 * first turn's one party member (CINDER). Each stop is one the port cites; the rest runs. */
/* 1396:019f's walk past a removal (dark_queen.c's timer_ends), a round's minute in a battle: the node after the removed one is
 * read before the removal, whatever the handler does to the rest of the chain. */
static cok_character *timer_walk(cok_adventure *game, const uint8_t (*nodes)[3], size_t count, bool *ok)
{
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    /* No removal of the game's frees the next node and makes none, so Slow Poison's routine (0x16, which takes the first
     * 0x0f away) is let run at its removal here, as the original's does not. */
    static cok_rules rules;
    static cok_rules_effect handlers[0xe6];
    rules = *R;
    memcpy(handlers, R->effects.handlers, sizeof handlers);
    handlers[0x16].applied_only = false;
    rules.effects.handlers = handlers;
    CHECK(cok_adventure_open(game, &rules, "DQKAssets", &keys, &hooks));
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL && cok_party_add(&game->party, R, c));
    cok_field_set8(R->character, c->record, COK_FIELD_HIT_POINTS, 20);
    cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 1);
    for (size_t i = 0; i < count; ++i)
        CHECK(cok_character_add_effect(c, nodes[i][0], nodes[i][1], 0xff, nodes[i][2] != 0) != NULL);
    game->vm.mode = 4;
    *ok = cok_dark_queen_round_clock(game);
    return c;
}

/* c's chain is the count (id, minutes) of want. */
static bool timer_chain(const cok_character *c, const uint8_t (*want)[2], size_t count)
{
    const cok_effect *e = c->effects;
    for (size_t i = 0; i < count; ++i, e = e->next)
        if (e == NULL || e->id != want[i][0] || e->duration != want[i][1]) return false;
    return e == NULL;
}

static void timer_close(cok_adventure *game)
{
    game->vm.status = COK_ECL_OK;
    game->vm.abort = false;
    cok_adventure_close(game);
}

#define TIMER_WALK(...) timer_walk(&game, (const uint8_t[][3])__VA_ARGS__, sizeof((const uint8_t[][3])__VA_ARGS__) / 3, &ok)
#define TIMER_CHAIN(c, ...) timer_chain(c, (const uint8_t[][2])__VA_ARGS__, sizeof((const uint8_t[][2])__VA_ARGS__) / 2)

static void test_timer_walk(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the timers' walk not checked");
        return;
    }
    static cok_adventure game;
    bool ok = false;
    /* The AURAK's spent rage (0xa3, 78e4:30c2) removes the four nodes before its own (0x97, 0xa0, 0xa1, 0xa2) and appends 0xa5,
     * 0xa6 and 0xd5. The walk goes on to the node after 0xa3 (0x1e, two minutes: one left), then to the three new ones: 0xa6's
     * three minutes are two after the same walk. Mutants: the walk ended there; begun again at the head (0x18's 5 minutes 3). */
    cok_character *c = TIMER_WALK({{0x18, 5, 0}, {0x97, 0, 0}, {0xa0, 0, 0}, {0xa1, 0, 0}, {0xa2, 0, 0}, {0xa3, 1, 1}, {0x1e, 2, 0}});
    CHECK(ok && game.vm.status == COK_ECL_OK);
    CHECK(TIMER_CHAIN(c, {{0x18, 4}, {0x1e, 1}, {0xa5, 0}, {0xa6, 2}, {0xd5, 0}}));
    timer_close(&game);
    /* 0xa3 the last node: the next read is NULL, and the new ones wait for the next minute (0xa6 keeps its three). */
    c = TIMER_WALK({{0x18, 5, 0}, {0x97, 0, 0}, {0xa0, 0, 0}, {0xa1, 0, 0}, {0xa2, 0, 0}, {0xa3, 1, 1}});
    CHECK(ok && TIMER_CHAIN(c, {{0x18, 4}, {0xa5, 0}, {0xa6, 3}, {0xd5, 0}}));
    timer_close(&game);
    /* 0x16 (as let above) removes the first 0x0f, here the next node: its freed bytes are read (its 5 minutes, its own
     * next), and the walk goes on to 0x05. */
    c = TIMER_WALK({{0x18, 5, 0}, {0x16, 1, 1}, {0x0f, 5, 0}, {0x05, 3, 0}});
    CHECK(ok && game.vm.status == COK_ECL_OK && TIMER_CHAIN(c, {{0x18, 4}, {0x05, 2}}));
    timer_close(&game);
    /* The freed next node with a minute of its own: the original would remove it a second time. Cited. */
    (void)TIMER_WALK({{0x16, 1, 1}, {0x0f, 1, 0}, {0x05, 3, 0}});
    CHECK(!ok && game.vm.status == COK_ECL_UNPORTED && strstr(game.error, "own minutes") != NULL);
    timer_close(&game);
    /* The next node freed and others made in the same removal (0xa3 with 0x97 after it): a new node may stand in the freed slot,
     * cited. */
    (void)TIMER_WALK({{0xa3, 1, 1}, {0x97, 0, 0}, {0x05, 3, 0}});
    CHECK(!ok && game.vm.status == COK_ECL_UNPORTED && strstr(game.error, "in its place") != NULL);
    timer_close(&game);
}

/* 1396:019f past the memset's 0x35 flags (DS:a260 on to 0x4a bytes, the array's): 58 records (the party's 8 and
 * the monsters after them, as in a battle). Place 52 has a timer and its flag from the memset, so it runs down;
 * place 53 has none (the original's zero bytes there), so its timer does not run down. Before the array grew it
 * stopped at place 53 ("the timers' flags past 0x35"). */
static void test_timers_past_fifty_three(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the timers past 0x35 not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, &hooks));
    enum { FIFTY_EIGHT = 58 };
    for (unsigned r = 0; r < FIFTY_EIGHT; ++r) {
        cok_character *c = calloc(1, sizeof *c);
        CHECK(c != NULL && cok_party_add(&game.party, R, c));
    }
    cok_character_add_effect(game.party.members[51], 0x05, 5, 0, false); /* place 52 */
    cok_character_add_effect(game.party.members[52], 0x05, 5, 0, false); /* place 53 */
    game.vm.mode = 4;
    CHECK(queen_pass_time(&game, 1, 1) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(game.party.members[51], 0x05)->duration == 4);
    CHECK(cok_character_find_effect(game.party.members[52], 0x05)->duration == 5);
    game.vm.status = COK_ECL_OK;
    cok_adventure_close(&game);
}

/* 1396:019f in camp (mode 2, the timers' flags set by queen_camp_timers_on), one minute, each member's node running out:
 * 0x3e (60 minutes again, a hit point back), 0x2b (60 again, strength 10 to 9), 0x2c (10 again, a hit point off), 0x0f (0x1a for
 * 10 minutes, a point off) and 0xc4 (10 again, the burn). Each is a member of its own; the state is checked, the texts and the
 * party's list are the flow's (45c's timers). */
static void test_tails_timers_camp(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's timers not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, &hooks));
    const cok_character_layout *L = R->character;
    cok_character *c[5];
    for (unsigned k = 0; k < 5; ++k) {
        c[k] = calloc(1, sizeof *c[k]);
        CHECK(c[k] != NULL && cok_party_add(&game.party, R, c[k]));
        cok_field_set8(L, c[k]->record, COK_FIELD_MAX_HIT_POINTS, 10);
        cok_field_set8(L, c[k]->record, COK_FIELD_HIT_POINTS, 10);
        cok_field_set8(L, c[k]->record, COK_FIELD_ACTIVE, 1);
        cok_field_set8_at(L, c[k]->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 10);
    }
    cok_field_set8(L, c[0]->record, COK_FIELD_HIT_POINTS, 9);
    cok_field_set8(L, c[4]->record, COK_FIELD_HIT_POINTS, 9); /* a 1d8 leaves it above 0: the re-add */
    cok_character_add_effect(c[0], 0x3e, 1, 0x21, true);
    cok_character_add_effect(c[1], 0x2b, 1, 0x05, true);
    cok_character_add_effect(c[2], 0x2c, 1, 0x05, true);
    cok_character_add_effect(c[3], 0x0f, 1, 0x05, true);
    cok_character_add_effect(c[4], 0xc4, 1, 0xff, true);
    game.vm.mode = 2;
    game.vm.seed = 0x3039;
    /* Without the timers' flags (DS:a260) set, the camp's clock walks no node: the 0x3e is still one minute. */
    CHECK(queen_pass_time(&game, 1, 1) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(c[0], 0x3e)->duration == 1);
    /* queen_camp_timers_on (the rest's 0d7d memset): every member's flag set, so the walk runs them out. */
    queen_camp_timers_on(&game);
    CHECK(queen_pass_time(&game, 1, 1) && game.vm.status == COK_ECL_OK);
    const cok_effect *e = cok_character_find_effect(c[0], 0x3e);
    CHECK(e != NULL && e->duration == 60 && e->value == 0x21);
    CHECK(cok_field_u8(L, c[0]->record, COK_FIELD_HIT_POINTS) == 10);
    e = cok_character_find_effect(c[1], 0x2b);
    CHECK(e != NULL && e->duration == 60 && cok_field_u8_at(L, c[1]->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == 9);
    e = cok_character_find_effect(c[2], 0x2c);
    CHECK(e != NULL && e->duration == 10 && cok_field_u8(L, c[2]->record, COK_FIELD_HIT_POINTS) == 9);
    e = cok_character_find_effect(c[3], 0x1a);
    CHECK(e != NULL && e->duration == 10 && cok_field_u8(L, c[3]->record, COK_FIELD_HIT_POINTS) == 9);
    e = cok_character_find_effect(c[4], 0xc4);
    CHECK(e != NULL && e->duration == 10 && cok_field_u8(L, c[4]->record, COK_FIELD_HIT_POINTS) < 9);
    cok_adventure_close(&game);
}

static void test_round_end(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the round's end not checked");
        return;
    }
    static cok_rules rules;
    rules = *R;
    static cok_adventure game;
    cok_keyboard keys = {end_read, &es, NULL, NULL};
    cok_adventure_hooks hooks = {.log = end_log, .context = &es};
    CHECK(cok_adventure_open(&game, &rules, "DQKAssets", &keys, &hooks));
    const cok_character_layout *L = R->character;
    cok_character *c = dqk_member(&game, "'CINDER'");
    CHECK(cok_party_add(&game.party, R, c));
    c->combat = calloc(1, sizeof *c->combat);
    CHECK(c->combat != NULL);
    uint8_t *r = c->record;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_HOSTILE, 0);
    cok_field_set8(L, r, COK_FIELD_COMPUTER, 0);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_combat *k = &game.combat;
    memset(k->cells, COK_COMBAT_FLOOR, sizeof k->cells);
    k->count = 1;
    place(&game, c, 5, 5);
    game.vm.seed = 1;
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    game.input_ended = false;

    /* The tail runs the pending lists (queen_pending_lists: all three empty here, so none runs), and the damage type is 0. */
    game.effects.rolls.damage_type = 8;
    CHECK(cok_combat_turn_tail(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.effects.rolls.damage_type == 0);
    /* The demonstration's key test (demo_key) reads no key here: test_demo_key. */
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;

    /* The round's end: a cloud of one round goes there (148f:2817, part 39d's aging through the drawing's round_clouds, the
     * hook cok_combat_end_round calls before the count of rounds). The rest of the round needs the arena's map (the centring),
     * which this fixture does not build, so the aging is checked alone here: the node is freed, its text is the bar's. */
    cok_combat_cloud *cloud = calloc(1, sizeof *cloud);
    CHECK(cloud != NULL);
    cloud->age = 1;
    k->clouds = cloud;
    CHECK(cok_adventure_drawing(&game)->round_clouds(&game) && game.vm.status == COK_ECL_OK);
    CHECK(k->clouds == NULL);
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;

    /* The square test (148f:12ab, probe 8's footprint: cok_combat_marks, part 39e's branches in queen_cloud.c): a cloud kind
     * 0x1b, 0x1c or 0x1d, or acid (0x46), runs its branch at the round's end and no longer stops cited at 148f:12ab (what the
     * branch does without the arena's pictures is this fixture's stop, not the square's: the branches, and the round's end
     * over a footprint's acid, are tested in test_queen_fight.c on a whole battle).
     * 0x1d is skipped at the round's end (12f0-12fc). */
    static const uint8_t squares[] = {0x1b, 0x1c, 0x1d, 0x46};
    uint8_t mode = game.vm.mode;
    game.vm.mode = 5; /* a round ends in a battle only: 148f:2214 would run its camp's side in another mode */
    for (size_t i = 0; i < sizeof squares / sizeof squares[0]; ++i) {
        k->cells[5][5] = squares[i];
        cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
        cok_field_set8(L, r, COK_FIELD_STATUS, 0);
        game.error[0] = '\0';
        bool done2 = false;
        (void)cok_combat_end_round(&game, &done2);
        CHECK(strstr(game.error, "148f:12ab") == NULL);
        game.vm.status = COK_ECL_OK;
        game.vm.abort = false;
    }
    game.vm.mode = mode;
    k->cells[5][5] = COK_COMBAT_FLOOR;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);

    /* The round's end runs the centring (the arena's map), which this fixture does not build:
     * its two texts are checked through their hooks. "Your Teammate is Dying" is in the bar;
     * the Continue question keeps the battle on Yes and not on no keys (an abort). */
    const cok_drawing *D = cok_adventure_drawing(&game);
    CHECK(D != NULL && D->teammate_dying != NULL && D->continue_battle != NULL);
    D->teammate_dying(&game);
    CHECK(END_LOGGED("message: Your Teammate is Dying;"));
    es.keys = "";
    es.length = 0;
    es.at = 0;
    CHECK(!D->continue_battle(&game)); /* the keys ran out: no answer */
    game.vm.abort = game.input_ended = false;
    es.keys = "Y";
    es.length = 1;
    es.at = 0;
    CHECK(D->continue_battle(&game)); /* Yes */
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;

    /* The battle's end (148f:017d, no node): the record loses the first effect 0xb0 before the
     * charm test. */
    es.keys = "";
    es.length = 0;
    es.at = 0;
    CHECK(cok_character_add_effect(c, 0xb0, 0, 0x10, false) != NULL);
    CHECK(cok_combat_end(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(c, 0xb0) == NULL);
    /* 0xd0 likewise, alone; both together are both gone, 0xb1 (neither) is kept. */
    CHECK(cok_character_add_effect(c, 0xd0, 0, 0x10, false) != NULL);
    CHECK(cok_combat_end(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(c, 0xd0) == NULL);
    CHECK(cok_character_add_effect(c, 0xb1, 0, 0x10, false) != NULL);
    CHECK(cok_character_add_effect(c, 0xb0, 0, 0x10, false) != NULL);
    CHECK(cok_combat_end(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(c, 0xb0) == NULL && cok_character_find_effect(c, 0xd0) == NULL);
    CHECK(cok_character_find_effect(c, 0xb1) != NULL);
    CHECK(cok_effects_remove(&game.effects, c, NULL, 0xb1));
    /* A second record holding 0xb0 loses it too. */
    cok_character *d = dqk_member(&game, "BALTHIRN");
    CHECK(cok_party_add(&game.party, R, d));
    CHECK(cok_character_add_effect(d, 0xb0, 0, 0x10, false) != NULL);
    CHECK(cok_combat_end(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(d, 0xb0) == NULL);
    /* The keys ran out (vm.abort): the battle's end returns at once and removes nothing. */
    CHECK(cok_character_add_effect(c, 0xb0, 0, 0x10, false) != NULL);
    game.vm.abort = true;
    CHECK(cok_combat_end(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(c, 0xb0) != NULL);
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    CHECK(cok_effects_remove(&game.effects, c, NULL, 0xb0));
    /* The charm test: charmed (0x0b) with status 0 is okay with the enemy's side standing (3),
     * else 0 (the enemy's side is gone here). */
    CHECK(cok_character_add_effect(c, 0x0b, 0, 1, false) != NULL);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    k->sides[1] = 2;
    CHECK(cok_combat_end(&game) && game.vm.status == COK_ECL_OK && !game.combat_targets);
    CHECK(cok_field_u8(L, r, COK_FIELD_STATUS) == 3);
    /* Dark Queen's status is an int (cok_combat_field_word): 0x0100 is not 0, so the charm test
     * leaves it (5045:0001's cmpw $0, +0x64), and the word is read and kept. */
    CHECK(cok_character_add_effect(c, 0x0b, 0, 1, false) != NULL);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    r[cok_field_offset(L, COK_FIELD_STATUS) + 1] = 1;
    CHECK(cok_combat_field_word(R, r, COK_FIELD_STATUS) == 0x100);
    CHECK(cok_combat_end(&game) && game.vm.status == COK_ECL_OK);
    CHECK(cok_combat_field_word(R, r, COK_FIELD_STATUS) == 0x100);
    cok_adventure_close(&game);
}

/* The demonstration's key test (demo_key: 5045:06cf-070e after a turn's pending lists, and the
 * opcode's test, 5f07:0f46) and the battle it ends (round.c's rounds, 5045:0734-0765). The keys
 * are read where the test is: '~' is the extended key 0 before its scan code (Alt-S is 0x1f). */
static int demo_read(void *context)
{
    end_script *e = context;
    if (e->at == e->length) return -1;
    char c = e->keys[e->at++];
    return c == '~' ? 0 : (unsigned char)c;
}

static cok_character *demo_gone[2]; /* no longer active from the first poll with a key waiting on */

static bool demo_pending(cok_adventure *game, void *context)
{
    (void)game;
    end_script *e = context;
    if (e->at == e->length) return false;
    for (int i = 0; i < 2; ++i)
        if (demo_gone[i] != NULL) cok_field_set8(R->character, demo_gone[i]->record, COK_FIELD_ACTIVE, 0);
    return true;
}

static void demo_keys(const char *keys)
{
    es.keys = keys;
    es.length = strlen(keys);
    es.at = 0;
}

static void test_demo_key(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the demonstration's key test not checked");
        return;
    }
    static cok_rules rules;
    rules = *R;
    static cok_adventure game;
    cok_keyboard keys = {demo_read, &es, NULL, NULL};
    cok_adventure_hooks hooks = {.log = end_log, .context = &es, .key_pending = demo_pending};
    CHECK(cok_adventure_open(&game, &rules, "DQKAssets", &keys, &hooks));
    const cok_drawing *D = cok_adventure_drawing(&game);
    CHECK(D != NULL && D->demo_key != NULL);
    game.demo = true;
    /* No key: nothing read, the run goes on. Escape and '`' halt the run; any other key is read and
     * dropped; Alt-S (the sound's toggle) is read and sent to the sound (no hook here). */
    static const struct { const char *keys; bool halt; size_t read; } cases[] = {
        {"", false, 0}, {"\x1b", true, 1}, {"`", true, 1}, {"x", false, 1}, {"~\x1f", false, 2},
        {"~\x1f\x1b", false, 2}, {"x\x1b", false, 1}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        demo_keys(cases[i].keys);
        game.vm.halt = false;
        D->demo_key(&game);
        CHECK(game.vm.halt == cases[i].halt && es.at == cases[i].read);
    }
    /* One key a test: the next test reads the Escape that followed 'x' (and the run halts there). */
    demo_keys("x\x1b");
    game.vm.halt = false;
    D->demo_key(&game);
    D->demo_key(&game);
    CHECK(game.vm.halt && es.at == 2);
    /* Keys read in the turn's tail: Escape there ends the run; the tail is no error (the status is OK). */
    demo_keys("\x1b");
    game.vm.halt = false;
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    game.combat_targets = true;
    CHECK(cok_combat_turn_tail(&game) && game.vm.status == COK_ECL_OK);
    CHECK(game.vm.halt && es.at == 1);
    /* The keyboard's read and its loop (2093:0078: 00ad, 0110) test each key; a menu's read (251e:00e7
     * alone) tests none: Escape answers the question and the demonstration goes on. */
    demo_keys("\x1bx");
    game.vm.halt = false;
    CHECK(queen_read_code(&game) != 0x1b && game.vm.halt && es.at == 2);
    demo_keys("x`");
    game.vm.halt = false;
    (void)queen_read_code(&game);
    CHECK(game.vm.halt && es.at == 2);
    demo_keys("\x1b");
    game.vm.halt = false;
    (void)queen_yes_no(&game, "?");
    CHECK(!game.vm.halt && es.at == 1);
    /* Outside the demonstration no reader halts the game. */
    game.demo = false;
    demo_keys("\x1b`");
    (void)queen_read_code(&game);
    CHECK(!game.vm.halt && es.at == 2);
    /* DELAY (5f07:0a26) draws one RandSeed for its wait (1df9:058a), nothing more. */
    game.vm.seed = 1;
    uint32_t want = 1;
    cok_tp_random(&want, 1000);
    memset(game.vm.code, 0, 4);
    game.vm.code[0] = 0x3a;
    game.vm.size = 2;
    game.vm.depth = 0;
    CHECK(cok_ecl_run(&game.vm, COK_ECL_BASE) == COK_ECL_OK && game.vm.seed == want);
    game.vm.status = COK_ECL_OK;
    /* With the demonstration off, the tail reads no key even with Escape pending. */
    game.demo = false;
    game.vm.halt = false;
    demo_keys("\x1b");
    CHECK(cok_combat_turn_tail(&game) && !game.vm.halt && es.at == 0);
    game.combat_targets = false;
    game.demo = false;
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    game.vm.halt = false;
    cok_adventure_close(&game);
}

/* A battle of two computer-played sides, CINDER and TIMASALIN (party, hostile 0) against BALTHIRN and
 * DAWNSHINE (hostile 1), with the keys as given and the demonstration on or off: true where the
 * battle's routine returned OK. Two a side, so one turn's kill leaves both sides standing: the first
 * turn's end is not the battle's end. Escape typed in that turn ends the battle after the round
 * (one turn taken, the round counted, the battle's end run: CINDER's 0xb0 removed, and no "Continue
 * Battle?" question). */
static cok_adventure demo_game;
static cok_character *demo_c, *demo_d, *demo_e, *demo_f;

/* The keys given to a battle are read from the battle's start on: its setup drops the keys waiting
 * (1614:0479), so they are put in place by the battlefield hook, which rounds() calls after the setup. */
static const char *demo_wanted;
static bool demo_early; /* they wait from the setup on */

static void demo_arm(cok_adventure *game, void *context)
{
    (void)game;
    (void)context;
    /* The four are computer-played (the setup leaves the party's turns to the player): no menu reads a key. */
    const cok_character_layout *L = R->character;
    cok_character *all[] = {demo_c, demo_d, demo_e, demo_f};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; ++i)
        cok_field_set8(L, all[i]->record, COK_FIELD_COMPUTER, 1);
    if (!demo_early) demo_keys(demo_wanted);
}

/* A record of the battle: active, hostile or not, computer-played, its hit points high. */
static void demo_setup(cok_character *c, uint8_t hostile)
{
    const cok_character_layout *L = R->character;
    uint8_t *r = c->record;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_HOSTILE, hostile);
    cok_field_set8(L, r, COK_FIELD_COMPUTER, 1);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 200);
    c->combat = calloc(1, sizeof *c->combat);
    CHECK(c->combat != NULL);
}

/* TIMASALIN hurt and with 0xb5 (demo_heal), the points it healed (demo_healed); the enemies gone in the
 * first turn (demo_leave). */
static bool demo_heal, demo_leave;
static int demo_healed;

static bool demo_battle(const char *keys, bool demo)
{
    static cok_rules rules;
    rules = *R;
    static bool open;
    if (!open) {
        cok_keyboard kb = {demo_read, &es, NULL, NULL};
        cok_adventure_hooks hooks = {.log = end_log, .context = &es, .key_pending = demo_pending};
        CHECK(cok_adventure_open(&demo_game, &rules, "DQKAssets", &kb, &hooks));
        demo_game.hooks.battlefield = demo_arm;
        open = true;
    }
    cok_adventure *game = &demo_game;
    cok_party_free(&game->party);
    demo_c = dqk_member(game, "'CINDER'");
    demo_e = dqk_member(game, "TIMASALI");
    demo_d = dqk_member(game, "BALTHIRN");
    demo_f = dqk_member(game, "ROLANDOF");
    demo_setup(demo_c, 0);
    demo_setup(demo_e, 0);
    demo_setup(demo_d, 1);
    demo_setup(demo_f, 1);
    CHECK(cok_character_add_effect(demo_c, 0xb0, 0, 0x10, false) != NULL);
    demo_gone[0] = demo_leave ? demo_d : NULL;
    demo_gone[1] = demo_leave ? demo_f : NULL;
    if (demo_heal) {
        CHECK(cok_character_add_effect(demo_e, 0xb5, 0, 0, false) != NULL);
        cok_field_set8(R->character, demo_e->record, COK_FIELD_MAX_HIT_POINTS, 250);
    }
    /* The party's list holds the monsters too, as the original's. */
    CHECK(cok_party_add(&game->party, R, demo_c));
    CHECK(cok_party_add(&game->party, R, demo_e));
    CHECK(cok_party_add(&game->party, R, demo_d));
    CHECK(cok_party_add(&game->party, R, demo_f));
    cok_combat *k = &game->combat;
    memset(k->cells, COK_COMBAT_FLOOR, sizeof k->cells);
    k->count = 0;
    place(game, demo_c, 5, 5);
    place(game, demo_d, 6, 5);
    place(game, demo_e, 5, 6);
    place(game, demo_f, 6, 6);
    /* The battle's pictures (as test_queen_fight's battle_ground): the missiles' and cursor's icons
     * and each record's own icon, so that a combatant facing 4 or more (the hostile side's) draws. */
    const cok_drawing *D = cok_adventure_drawing(game);
    CHECK(D != NULL && D->arena_tiles(game, false, 1));
    cok_character *all[] = {demo_c, demo_d, demo_e, demo_f};
    for (size_t i = 0; i < sizeof all / sizeof all[0]; ++i)
        CHECK(D->arena_load_icon(game, "CPIC.TLB", 64, cok_field_u8(R->character, all[i]->record, COK_FIELD_ICON)));
    game->wall_ids[0] = 4;
    game->combat_stub = COK_COMBAT_UNPORTED;
    game->demo = demo;
    game->vm.seed = 1;
    game->vm.status = COK_ECL_OK;
    game->vm.abort = false;
    game->vm.halt = false;
    game->input_ended = false;
    game->effects.rolls.round = 0;
    demo_wanted = keys;
    demo_keys(demo_early ? keys : "");
    es.log[0] = '\0';
    bool ok = cok_combat_battle(game);
    game->demo = false;
    demo_healed = cok_field_u8(R->character, demo_e->record, COK_FIELD_HIT_POINTS) - 200;
    return ok;
}

static void test_demo_battle(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the demonstration's battle not checked");
        return;
    }
    /* Escape in the first turn: the tail ends the run after that turn; the round is finished (the
     * count is one more), the battle's end runs (CINDER's 0xb0 goes), no question, no key left. */
    CHECK(demo_battle("\x1b", true) && demo_game.vm.status == COK_ECL_OK);
    CHECK(es.at == 1 && demo_game.vm.halt && !demo_game.vm.abort);
    CHECK(demo_game.effects.rolls.round == 1);
    CHECK(demo_game.combat.sides[0] == 2 && demo_game.combat.sides[1] == 2);
    CHECK(cok_character_find_effect(demo_c, 0xb0) == NULL);
    CHECK(!demo_game.combat_targets);
    demo_game.vm.halt = false;

    /* Escape typed while the battle is set up: 2093:0136 (59c7:1985 ...) drops the key, but its read
     * ends the demonstration: the round has no turn (065b's jump to 0734's test) and is finished. In a
     * game it is dropped and the battle is fought. */
    demo_early = true;
    CHECK(demo_battle("\x1b", true) && demo_game.vm.status == COK_ECL_OK);
    CHECK(es.at == 1 && demo_game.vm.halt && demo_game.effects.rolls.round == 1);
    CHECK(demo_game.combat.turn_index == 1 && !demo_game.combat_targets);
    demo_game.vm.halt = false;
    CHECK(demo_battle("\x1b", false) && !demo_game.vm.halt && es.at == 1);
    CHECK(demo_game.combat.turn_index > 1);
    /* Every key waiting is read (2093:0114), each tested: the Escape behind more others than the
     * setup has places that drop one. */
    CHECK(demo_battle("abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz\x1b", true));
    CHECK(demo_game.vm.halt && es.at == 53);
    CHECK(demo_game.combat.turn_index == 1);
    demo_game.vm.halt = false;
    demo_early = false;

    /* The sides are counted (06a5) in the turn the key ends the battle after, before the round's end:
     * with the enemies gone in it, TIMASALIN's 0xb5 (78e4:3baa: enemies up at the round's end) does
     * not heal. */
    demo_heal = true;
    CHECK(demo_battle("\x1b", true) && demo_game.vm.halt && demo_game.effects.rolls.round == 1);
    CHECK(demo_healed == 1); /* the enemies stand: healed */
    demo_game.vm.halt = false;
    demo_leave = true;
    CHECK(demo_battle("\x1b", true) && demo_game.vm.halt && demo_game.effects.rolls.round == 1);
    CHECK(demo_game.combat.sides[1] == 0 && demo_healed == 0);
    demo_leave = demo_heal = false;
    demo_gone[0] = demo_gone[1] = NULL;
    demo_game.vm.halt = false;

    /* Without a key the battle runs to a side's end (or the round limit), and the run is not halted. */
    CHECK(demo_battle("", true) && demo_game.vm.status == COK_ECL_OK);
    CHECK(!demo_game.vm.halt && es.at == 0);
    CHECK(demo_game.combat.sides[0] == 0 || demo_game.combat.sides[1] == 0 ||
          demo_game.effects.rolls.round >= demo_game.combat.round_limit);
    demo_game.vm.halt = false;

    /* Not a demonstration: no halt, and the battle runs to its end (the computer's key poll takes
     * the Escape as any reader does, and nothing ends the run). */
    CHECK(demo_battle("\x1b", false) && demo_game.vm.status == COK_ECL_OK);
    CHECK(!demo_game.vm.halt && es.at <= 1);
    cok_party_free(&demo_game.party);
    cok_adventure_close(&demo_game);
}

/* The "combat: seed N" line that round.c's rounds logs after its loop for --combat auto (eclplay
 * prints it as "combat: seed N"). CINDER is not active, so no side stands and the battle is over
 * before any round: rounds goes to its tail (the line) and the battle's end. */
static char seed_line[32];
static uint32_t seed_seen;

static void seed_log(cok_adventure *game, const char *kind, const char *text, void *context)
{
    (void)context;
    if (strcmp(kind, "combat") != 0 || strncmp(text, "seed ", 5) != 0) return;
    snprintf(seed_line, sizeof seed_line, "%s", text);
    seed_seen = game->vm.seed;
}

static void test_auto_seed_line(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the battle's seed line not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    hooks.log = seed_log;
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, &hooks));
    const cok_character_layout *L = R->character;
    cok_character *c = dqk_member(&game, "'CINDER'");
    CHECK(cok_party_add(&game.party, R, c));
    c->combat = calloc(1, sizeof *c->combat);
    CHECK(c->combat != NULL);
    uint8_t *r = c->record;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 0);
    cok_field_set8(L, r, COK_FIELD_HOSTILE, 0);
    cok_field_set8(L, r, COK_FIELD_COMPUTER, 0);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    game.combat_stub = COK_COMBAT_AUTO;
    game.wall_ids[0] = 4; /* the wall set the battle's tiles load (as the arena tests) */
    game.vm.seed = 1;
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    game.input_ended = false;
    seed_line[0] = '\0';
    CHECK(cok_combat_battle(&game) && game.vm.status == COK_ECL_OK);
    /* The line, as the RandSeed at the tail: the setup's draws (the battle's tiles and placement)
     * take the seed from 1 to this. */
    CHECK(strcmp(seed_line, "seed 1204427034") == 0 && seed_seen == 1204427034u);
    cok_adventure_close(&game);
}

/* A copy of path as dir/name with the byte at offset made value (0 of
 * offset: unchanged). */
static void copy_patched(const char *path, const char *dir, const char *name, size_t offset,
                         uint8_t value)
{
    static uint8_t bytes[2048];
    size_t n = read_whole(path, bytes, sizeof bytes);
    CHECK(n > 0);
    if (offset != 0) bytes[offset] = value;
    char to[1300];
    snprintf(to, sizeof to, "%s/%s", dir, name);
    FILE *f = fopen(to, "wb");
    CHECK(f != NULL && fwrite(bytes, 1, n, f) == n);
    fclose(f);
}

static uint32_t hash_character(uint32_t hash, const cok_character *c)
{
    const cok_character_layout *L = R->character;
    /* But its pointers and its party slot (+0xc5: 604b:3491 sets it as it joins). */
    for (size_t k = 0; k < L->size; ++k)
        hash = (hash ^ (cok_field_pointer_at(L, (long)k) || k == 0xc5 ? 0 : c->record[k])) *
               0x01000193u;
    for (size_t n = 0; n < c->item_count; ++n)
        for (size_t k = 0; k < 17; ++k) hash = (hash ^ c->items[n][0x28 + k]) * 0x01000193u;
    for (const cok_effect *e = c->effects; e != NULL; e = e->next) {
        const uint8_t b[5] = {e->id, (uint8_t)e->duration, (uint8_t)(e->duration >> 8), e->value,
                              e->on_remove};
        for (size_t k = 0; k < 5; ++k) hash = (hash ^ b[k]) * 0x01000193u;
    }
    return hash;
}

/* A character of a roster, added: its file in from (DQKAssets/SAVE's .QCH,
 * or DKKAssets/SAVE's CHRDATA*.GAM imported), a byte of it patched as the
 * check's files were (offset 0: none). */
typedef struct {
    const char *base, *from;
    bool import;
    size_t offset;
    uint8_t value;
} added;

/* Read (or import) one, with the siblings an import reads, patched in dir
 * where it is; its stats ran as it was read, then its levels (604b:2021). */
static void add(const added *w, const char *dir, const cok_item_types *types, cok_character *c)
{
    char error[300], from[700], to[700];
    const char *extension = w->import ? "GAM" : "QCH", *where = w->from;
    if (w->offset != 0) {
        static const char *const files[] = {"GAM", "QCH", "WIZ", "JNK", "EFF"};
        for (size_t i = 0; i < sizeof files / sizeof *files; ++i) {
            snprintf(from, sizeof from, "%s/%s.%s", w->from, w->base, files[i]);
            if (read_whole(from, (uint8_t[1]){0}, 1) == 0) continue;
            snprintf(to, sizeof to, "%s.%s", w->base, files[i]);
            bool main = strcmp(files[i], extension) == 0;
            copy_patched(from, dir, to, main ? w->offset : 0, main ? w->value : 0);
        }
        where = dir;
    }
    bool ok = w->import ? cok_character_import(c, R, where, w->base, extension, types, error,
                                               sizeof error)
                        : cok_character_read_file(c, R, where, w->base, extension, types, error,
                                                  sizeof error);
    if (!ok) fprintf(stderr, "%s: %s\n", w->base, error);
    CHECK(ok);
    CHECK(cok_character_levels(c, R, types, error, sizeof error));
}

/* Characters added from the camp (604b:2021: read, stats, levels) as the
 * original holds them (DOSBox-X, 2026-10-29, tools/dosbox/checks/dqk_add.py:
 * the parties it saved), hashed as test_party.c's: Roland of Dust and
 * Walker Keys from their .QCH, then Death Knights' Celeste, Flavius,
 * Lillith and Neacail imported; and a second party with a ranger, a
 * knight of the Sword, a paladin of the twelfth level. */
static void test_added(void)
{
    static cok_item_types types;
    char error[300], dir[512];
    if (read_whole("DQKAssets/SAVE/ROLANDOF.QCH", (uint8_t[1]){0}, 1) == 0 ||
        read_whole("DKKAssets/SAVE/CHRDATA6.GAM", (uint8_t[1]){0}, 1) == 0 ||
        !cok_item_types_read_at("DQKAssets/DISK1/ITEMS.DAT", 0, &types, error, sizeof error)) {
        puts("dark queen: no DQKAssets/ and DKKAssets/ saved characters; added ones not checked");
        return;
    }
    CHECK(test_temp_dir(dir, sizeof dir, "cok_dqk_added") != NULL);
    static const char *const dqk = "DQKAssets/SAVE", *const dkk = "DKKAssets/SAVE";
    const added parties[2][6] = {
        {{"ROLANDOF", dqk, false, 0, 0}, {"WALKERKE", dqk, false, 0, 0},
         {"CHRDATA6", dkk, true, 0, 0}, {"CHRDATA4", dkk, true, 0, 0},
         {"CHRDATA2", dkk, true, 0, 0}, {"CHRDATA5", dkk, true, 0, 0}},
        {{"'CINDER'", dqk, false, 0, 0}, {"BALTHIRN", dqk, false, 0, 0},
         {"ROARK'CR", dqk, false, 0, 0}, {"ROLANDOF", dqk, false, 0x19a, 2},
         {"CHRDATA6", dkk, true, 0, 0}, {"CHRDATA2", dkk, true, 0x48, 12}},
    };
    static const uint32_t expected[2] = {0x14d4d611u, 0x3f849c41u};
    for (int run = 0; run < 2; ++run) {
        uint32_t hash = 0x811c9dc5u;
        for (size_t i = 0; i < 6; ++i) {
            cok_character c;
            add(&parties[run][i], dir, &types, &c);
            hash = hash_character(hash, &c);
            cok_character_free(&c);
        }
        if (hash != expected[run]) fprintf(stderr, "Dark Queen's added party %d: 0x%08x\n", run, hash);
        CHECK(hash == expected[run]);
    }
}

/* Hit points (86b8:380e, 3a5b) of a fighter (class 2): the better of two
 * rolls of the class's dice (a first level's count, else one) and the
 * constitution's bonus a roll, a knight-like class's more at 17 to 25; at
 * the top level a flat 3 (a cleric's 1) over the sum. */
static void test_hit_points(void)
{
    static const uint8_t extra[] = {1, 2, 3, 3, 4, 4, 4, 5, 5};
    const cok_data_segment *D = R->data;
    const unsigned fighter = 2;
    uint8_t top = cok_data_held(D, 0x640a + fighter);
    /* The knight rolls two dice a first level, the fighter one. */
    for (unsigned k = 1; k <= fighter; ++k) {
        uint8_t mask = cok_data_held(D, 0x63fa + k), sides = cok_data_held(D, 0x6418 + k);
        for (unsigned level = 1; level <= 2; ++level)
            for (unsigned con = 3; con <= 25; ++con) {
                cok_character ch;
                memset(&ch, 0, sizeof ch);
                ch.record[0xa5 + k] = (uint8_t)level;
                ch.record[0x81] = (uint8_t)con;
                uint8_t count = level > 1 ? 1 : cok_data_held(D, 0x6411 + k);
                uint32_t seed = 12345 + con, mine = seed;
                uint8_t first = cok_dice(&mine, count, sides);
                uint8_t second = cok_dice(&mine, count, sides);
                uint8_t hit = first > second ? first : second;
                int bonus = (int8_t)cok_data_held(D, 0x82d + con);
                if (con >= 17) bonus += extra[con - 17];
                cok_queen_hit_points(&ch, R, &seed, mask, 1, true, false);
                CHECK(seed == mine);
                CHECK(ch.record[0xc0] == hit);
                int points = hit + bonus * count;
                CHECK(ch.record[0x89] == (points < 1 ? 1 : points));
                CHECK(ch.record[0x198] == ch.record[0x89]);
            }
    }
    /* A fighter/mage/thief of constitution 3, -2 each: -6 over three classes is
     * 2 less gained and 2 less lost; the original divides the byte 250, 83
     * more gained, and a level lost takes them all. */
    for (int bugs = 0; bugs < 2; ++bugs) {
        cok_character ch;
        memset(&ch, 0, sizeof ch);
        ch.record[0xa5 + 2] = ch.record[0xa5 + 5] = ch.record[0xa5 + 6] = 4;
        ch.record[0x81] = 3;
        ch.record[0x89] = ch.record[0x198] = 30;
        ch.record[0xc0] = 40;
        uint32_t seed = 7;
        cok_queen_hit_points(&ch, R, &seed, 0xff, 3, true, bugs != 0);
        int dice = ch.record[0xc0] - 40, points = dice - 2 < 1 ? 1 : dice - 2;
        CHECK(ch.record[0x89] == 30 + (bugs ? dice + 83 : points));
        CHECK(ch.record[0x198] == ch.record[0x89]);
        ch.record[0x89] = ch.record[0x198] = 15; /* below the levels' most, 18 */
        ch.record[0xc0] = 40;
        cok_queen_hit_points(&ch, R, &seed, 0xff, 3, false, bugs != 0);
        dice = 40 - ch.record[0xc0];
        points = dice - 2 < 1 ? 1 : dice - 2;
        CHECK(ch.record[0x89] == (bugs ? 0 : 15 - points));
    }
    for (unsigned deity = 0; deity < 2; ++deity) {
        cok_character ch;
        memset(&ch, 0, sizeof ch);
        uint32_t seed = 99;
        unsigned class_ = deity ? 0 : fighter;
        ch.record[0xa5 + class_] = deity ? cok_data_held(D, 0x640a) : top;
        ch.record[0x19b] = 1;
        ch.record[0x81] = 17;
        cok_queen_hit_points(&ch, R, &seed, cok_data_held(D, 0x63fa + class_), 1, true, false);
        CHECK(seed == 99 && ch.record[0xc0] == (deity ? 1 : 3) && ch.record[0x89] == ch.record[0xc0]);
    }
}

/* The combat tables the port reads, under the descriptor's lookups: every
 * element at the offset its lookup gives is the executable's byte there (the
 * elements' bytes as their width), and a few the code's own arithmetic
 * reads hold the values the original's routines would fetch. */
static void test_combat_tables(void)
{
    static uint8_t exe[1 << 20];
    size_t size = read_whole("build/DQK_FULL.EXE", exe, sizeof exe);
    if (size == 0) {
        puts("dark queen: build/DQK_FULL.EXE not built (make dqk-merged); combat tables not checked");
        return;
    }
    size_t ds = (size_t)(exe[8] | exe[9] << 8) * 16 + (size_t)0x322e * 16;
    const cok_data_segment *D = R->data;
    static const cok_data tables_checked[] = {
        COK_DATA_AREA_ROWS,           COK_DATA_TURNING,        COK_DATA_MOVES,
        COK_DATA_WAYS,
        COK_DATA_QUADRANTS,           COK_DATA_QUADRANT_DIRECTIONS,
        COK_DATA_START_COLUMNS,       COK_DATA_START_ROWS,     COK_DATA_FORMATIONS,
        COK_DATA_TERRAIN_FLAGS,       COK_DATA_LINE_DIRECTIONS, COK_DATA_STEP_X,
        COK_DATA_STEP_Y,              COK_DATA_TERRAIN,        COK_DATA_FOOTPRINTS,
        COK_DATA_HELPLESS,            COK_DATA_BATTLE_ONLY,    COK_DATA_CLOUD_CELLS,
    };
    for (size_t n = 0; n < sizeof tables_checked / sizeof *tables_checked; ++n) {
        cok_data t = tables_checked[n];
        const cok_data_table *s = &D->table[t];
        CHECK(s->width != 0 && s->indices >= 1 && s->indices <= 3);
        long at[3] = {0, 0, 0};
        unsigned total = 1;
        for (unsigned k = 0; k < s->indices; ++k) total *= s->index[k].count;
        for (unsigned e = 0; e < total; ++e) {
            unsigned rest = e;
            for (int k = s->indices - 1; k >= 0; --k) {
                at[k] = s->index[k].first + (long)(rest % s->index[k].count);
                rest /= s->index[k].count;
            }
            long offset = cok_data_offset_(D, t, s->indices, at[0], at[1], at[2]);
            CHECK(cok_data_holds(D, t, offset) && cok_data_holds(D, t, offset + s->width - 1));
            for (unsigned b = 0; b < s->width; ++b)
                CHECK(exe[ds + (size_t)offset + b] == cok_data_held(D, offset + (long)b));
        }
    }
    /* The original's own reads, by its code's arithmetic: the moves of a
     * quadrant's square 1 (59c7:1553), the turning of kind 1 at level 0 and
     * 1 (5045:3b6d), kind 13 at level 10, and the area of row -3 at radius
     * 1, a word (5045:74aa). */
    CHECK(cok_data_u8_at2(D, COK_DATA_MOVES, 1, 2) == 4);
    CHECK(cok_data_u8_at2(D, COK_DATA_MOVES, 1, 3) == 0);
    CHECK(cok_data_u8_at2(D, COK_DATA_TURNING, 1, 0) == 0x63);
    CHECK(cok_data_u8_at2(D, COK_DATA_TURNING, 1, 1) == 0x0a);
    CHECK(cok_data_u8_at2(D, COK_DATA_TURNING, 13, 10) == 0x0d);
    long area = cok_data_offset2(D, COK_DATA_AREA_ROWS, -3, 1);
    CHECK(cok_data_held(D, area) == 0xfd && cok_data_held(D, area + 1) == 0xff);
    /* The shapes the code gives: 77 terrains, up to the footprints at DS:62cb
     * (the terrain reads are unbounded; the table's end is the data's);
     * 5 formations; 9 cloud cells from 1 (5837:13c4, 148f:27a7); 6 footprint
     * cells (5837:01b9); 4 helpless effects from 0 (177e:0a19); 16 battle-only
     * effects from 1 (148f:1b66). */
    CHECK(cok_data_count(D, COK_DATA_TERRAIN, 0) == 77);
    CHECK(D->table[COK_DATA_TERRAIN].from + D->table[COK_DATA_TERRAIN].size ==
          D->table[COK_DATA_FOOTPRINTS].from);
    CHECK(D->table[COK_DATA_TERRAIN].from + D->table[COK_DATA_TERRAIN].size == 0x62cb);
    CHECK(cok_data_count(D, COK_DATA_FORMATIONS, 0) == 5);
    CHECK(cok_data_count(D, COK_DATA_CLOUD_CELLS, 0) == 9);
    CHECK(cok_data_first(D, COK_DATA_CLOUD_CELLS, 0) == 1);
    CHECK(cok_data_count(D, COK_DATA_FOOTPRINTS, 1) == 6);
    CHECK(cok_data_count(D, COK_DATA_HELPLESS, 0) == 4);
    CHECK(cok_data_first(D, COK_DATA_BATTLE_ONLY, 0) == 0); /* DS:00a2 + i: 1b66's k - 1 */
    CHECK(cok_data_count(D, COK_DATA_BATTLE_ONLY, 0) == 16);
    CHECK(cok_data_u8_at(D, COK_DATA_HELPLESS, 0) == 0x1f);
    CHECK(cok_data_u8_at(D, COK_DATA_BATTLE_ONLY, 0) == 0x03);
    CHECK(cok_data_u8_at(D, COK_DATA_BATTLE_ONLY, 15) == 0x76);
    CHECK(cok_data_u8_at(D, COK_DATA_CLOUD_CELLS, 9) == 0x01);
}

/* The spells' and effects' handler tables against the stores their fill
 * routines make in build/DQK_FULL.EXE, read again here: `movw $imm, disp16`
 * (c7 06) is an offset (or a segment given explicitly), `mov %cs, disp16`
 * (8c 0e) the routine's own segment. The routines are 7fd8:46bb-4892 and
 * 4892-4c2c for the spells (DS:af45 + 4 * id), 78e4:4fb2-549e and 549e-5a00
 * for the effects (DS:bee8 + 4 * id). Each id a store fills has the handler the
 * store gives, cited as its routine ("dqk seg:off", past an overlay stub), or
 * COK_FX_NOTHING where the routine is a bare retf; each id no store fills is
 * empty (a spell's stop cites its 0:0 bytes). */
struct fill_routine {
    uint16_t seg, start, end;
};
struct fill_cell {
    int stores;
    bool cs;
    uint16_t imm;
};

static void fill_check(const uint8_t *exe, size_t header, const struct fill_routine *routines,
                       size_t routine_count, uint16_t base, unsigned count, struct fill_cell *cells)
{
    size_t bytes = 4 * (size_t)count + 2;
    for (size_t r = 0; r < routine_count; ++r) {
        size_t at = header + (size_t)(routines[r].seg - 0x1000) * 16;
        for (size_t i = routines[r].start; i + 6 <= routines[r].end; ++i) {
            const uint8_t *p = exe + at + i;
            if (p[0] == 0xc7 && p[1] == 0x06) {
                uint16_t disp = (uint16_t)(p[2] | p[3] << 8);
                if (disp < base || (size_t)(disp - base) >= bytes) continue;
                struct fill_cell *c = &cells[disp - base];
                c->stores++;
                c->cs = false;
                c->imm = (uint16_t)(p[4] | p[5] << 8);
            } else if (p[0] == 0x8c && p[1] == 0x0e) {
                uint16_t disp = (uint16_t)(p[2] | p[3] << 8);
                if (disp < base || (size_t)(disp - base) >= bytes) continue;
                struct fill_cell *c = &cells[disp - base];
                c->stores++;
                c->cs = true;
                c->imm = routines[r].seg;
            }
        }
    }
}

/* The cell's routine: its own segment for mov %cs, else the explicit one
 * (Ghidra's numbering: the stored segment + 0x1000). */
static void fill_expect(const struct fill_cell *seg, uint16_t *out)
{
    *out = seg->cs ? seg->imm : (uint16_t)(seg->imm + 0x1000);
}

/* The routine a stored far pointer reaches: an overlay stub is an ljmp (0xea,
 * seg:off, the target in the map's numbering: +0x1000 here) that the merge
 * leaves at each stub's address (docs/disassembly.md). */
static void routine_of(const uint8_t *exe, size_t header, uint16_t *seg, uint16_t *off)
{
    for (int hop = 0; hop < 4; ++hop) {
        const uint8_t *p = exe + header + (size_t)(*seg - 0x1000) * 16 + *off;
        if (p[0] != 0xea) return;
        *off = (uint16_t)(p[1] | p[2] << 8);
        *seg = (uint16_t)((p[3] | p[4] << 8) + 0x1000);
    }
}

static void test_magic_ids(void)
{
    static uint8_t exe[1 << 20];
    size_t size = read_whole("build/DQK_FULL.EXE", exe, sizeof exe);
    if (size == 0) {
        puts("dark queen: build/DQK_FULL.EXE not built (make dqk-merged); spell and effect tables not checked");
        return;
    }
    size_t header = (size_t)(exe[8] | exe[9] << 8) * 16, ds = header + (size_t)0x322e * 16;
    CHECK(R->spells.count == 0x8d && R->effects.count == 0xe6);

    /* The names: the far pointers at DS:25c7 + 4 * id (the pushes at 8438:0009). */
    CHECK(R->spells.names_at == 0x25c7 && R->spells.name_size == 4);
    for (unsigned id = 1; id < R->spells.count; ++id) {
        uint16_t off = (uint16_t)(exe[ds + 0x25c7 + 4 * id] | exe[ds + 0x25c8 + 4 * id] << 8);
        uint16_t seg = (uint16_t)(exe[ds + 0x25c9 + 4 * id] | exe[ds + 0x25ca + 4 * id] << 8);
        const char *name = spell_name((uint8_t)id);
        if (off == 0) {
            CHECK(id >= 0x8a && name != NULL && name[0] == '\0'); /* 0000:0000: "" */
            continue;
        }
        CHECK(seg == 0x322e && name != NULL);
        CHECK(strcmp(name, (const char *)exe + ds + off) == 0);
    }
    /* The spell engine's and the fight's words (queen_cast.c), each the C string at its DS offset: the
     * damage's "takes %d%s" with " points of damage " (the amount as the word), "takes 1 point of
     * damage " for 1, the source suffixes "%sfrom Fire" (Cold, Electricity, Acid), "%sfrom Magic",
     * "Goes Down", "%s and is Dying", "is killed", "lost a spell", the heal's two texts and the
     * flash's "is Unaffected" (dqk 148f:2214, 177e:187a, 51c2:0731). */
    /* The plain applies' texts (queen_cast.c's table; "" at 879d). */
    static const struct { unsigned off; const char *text; } words[] = {
        {0x0c7, "lost a spell"},   {0x0fc, "is killed"},          {0x120, "takes %d%s"},
        {0x12b, " points of damage "}, {0x13e, "takes 1 point of damage "},
        {0x157, "%sfrom Fire"},    {0x163, "%sfrom Cold"},        {0x16f, "%sfrom Electricity"},
        {0x182, "%sfrom Acid"},    {0x18e, "%sfrom Magic"},       {0x19b, "Goes Down"},
        {0x1a5, "%s and is Dying"}, {0x1b5, "is Unaffected"},     {0x263, "is fully healed"},
        {0x273, "is partially healed"},
        {0x879d, ""},              {0x879e, "is affected"},       {0x87aa, "is protected"},
        {0x87b7, "is cold-resistant"}, {0x882a, "is shielded"},   {0x884b, "is fire resistant"},
        {0x885d, "is silenced"},   {0x8869, "is invisible"},      {0x8876, "Knock-Knock"},
        {0x8890, "is weakened"},   {0x88f2, "is blind"},          {0x8929, "has been cursed!"},
        {0x893a, "is blinking"},   {0x8964, "is paralyzed"},      {0x8a2b, "is toughened"},
        /* The band a2 words (7fd8:01e6's bar, 148f:1bc6's say, 7fd8:0ff6's flash). */
        {0x87c9, "That has no effect underwater!"}, {0x88ea, "can see"}, {0x0117, "is Cured"},
        /* Band a3's texts (7fd8:0001's "is %s" with "Blessed" and "Cursed", 13b7, 0957, 36d6). */
        {0x8798, "is %s"},         {0x693f, "Blessed"},           {0x6947, "Cursed"},
        {0x88fb, "is praying"},    {0x8882, "is duplicated"},     {0x8ab3, "is covered in flame"},
        /* Band c2's texts (7fd8:05c4's "falls asleep", 22f5's, 243f's, 257a's; 257a's "is unaffected" 87e8 is band c1's). */
        {0x8836, "falls asleep"},  {0x89c8, "is entangled"},      {0x89e4, "is confused"},
        {0x89fa, "flees in terror"},
        /* Band c3's texts (7fd8:27ef's "is clumsy" and "is slowed", 2a48's and 06f6's "loses intellect", 06f6's "lost a spell"). */
        {0x8a17, "is clumsy"},     {0x8a21, "is slowed"},         {0x86f2, "loses intellect"},
        {0x8702, "lost a spell"},
        /* Effects-4's texts (7e76:012c's "is %s" with "Silenced", 033f's, 0b3c's runs). */
        {0x8674, "is %s"},         {0x6a42, "Silenced"},          {0x86a7, "runs away"},
        {0x86b1, "is confused"},   {0x86bd, "goes berserk"},      {0x86ca, "is enraged"},
        /* Effects-3's texts (78e4:0580's "lost an image", 06e8's "ages", 0832's "Avoids it"). */
        {0x8341, "lost an image"}, {0x834f, "ages"},              {0x8354, "Avoids it"},
        /* Effects-5's drain (78e4:08ba's "is weakened", the same text as the Ray's at 8890). */
        {0x835e, "is weakened"},
        /* Band c1's texts (7fd8:022a's "is unaffected", 87f6's "is charmed", 1e0d's "is held" 8843, 2396's "is highlighted",
         * 2b3a's "is not %s" 8a38 and "Charmed" through DS:6550). */
        {0x87e8, "is unaffected"}, {0x87f6, "is charmed"},   {0x8843, "is held"},
        {0x89d5, "is highlighted"}, {0x8a38, "is not %s"},   {0x69d2, "Charmed"},
        /* Band c4's texts (7fd8:175a's "is Hasted", 1b11's "is Slowed", 02e8's "is stronger", 0438's "has been reduced"). */
        {0x8946, "is Hasted"},     {0x8950, "is Slowed"},         {0x8801, "is stronger"},
        {0x880d, "has been reduced"},
        /* Band c6's texts (7fd8:0e9f's "is no longer diseased", 88b2 "is cured", 88bb, 88ce, 88e0; 1fcb's "smashes them
         * flat" 89a3; 223e's "is slain" 89bf; 1b5c's "Diseased" 6abc, which "is %s" 8798 takes). */
        {0x889c, "is no longer diseased"}, {0x88b2, "is cured"}, {0x88bb, "is no longer blind"},
        {0x88ce, "regains intellect"},     {0x88e0, "is Healed"}, {0x89a3, "smashes them flat"},
        {0x89bf, "is slain"},              {0x6abc, "Diseased"},
        /* Band c7's texts (7fd8:24f0's "teleports", 26b4's "Flame type: " 4db9 and "Hot Cold" 4f36, and "is Protected" 8a0a). */
        {0x89f0, "teleports"},     {0x4db9, "Flame type: "},      {0x4f36, "Hot Cold"},
        {0x8a0a, "is Protected"},
        /* Band d1's texts (7fd8:2eee's "is destroyed", 31cc's "disintegrates", 344d's "is turned to stone"; their
         * "is unaffected" is 87e8, band c1's). */
        {0x8a42, "is destroyed"},  {0x8a69, "disintegrates"},     {0x8aa0, "is turned to stone"},
        /* Part 35b's texts (78e4:17dd's drain "gets drained", "dies from draining", "collapses from draining"; 0000's
         * "paralyzed" and "paralyzed by poison"; 3620's "is Diseased"). */
        {0x83c9, "gets drained"},  {0x83d6, "dies from draining"}, {0x83e9, "collapses from draining"},
        {0x8304, "paralyzed"},     {0x830e, "paralyzed by poison"}, {0x84ad, "is Diseased"},
        /* Part 35d's texts (78e4:2391's "emits an evil stench" and "Affected" through the far pointers at DS:3ad2 and
         * 3ace, checked below; 36db's "is paralyzed with fear"; 7e76:11d6's "gazes"). */
        {0x41ff, "emits an evil stench"}, {0x41f6, "Affected"},   {0x84b9, "is paralyzed with fear"},
        {0x874d, "gazes"},
        /* Part 36d's text (78e4:3f58's "loses his weapon"). */
        {0x8447, "loses his weapon"},
        /* Part 36a's texts (7e76:12a1's "breathes %s" with its words Fire, paralysis, cold, acid and death, and 0xca's
         * "paralyzed"; queen_effect.c writes the words as literals). */
        {0x8772, "breathes %s"}, {0x8753, "Fire"}, {0x8758, "paralysis"}, {0x8762, "cold"}, {0x8767, "acid"},
        {0x876c, "death"}, {0x877e, "paralyzed"},
        /* Part 36b's texts (7e76:0ebf's "breathes steam" and "breathes poison", 10ab's "breathes lightning"). */
        {0x871b, "breathes steam"}, {0x872a, "breathes poison"}, {0x873a, "breathes lightning"},
        /* Part 36f's texts (78e4:259d's "Breathes!", "is blinded" and "Fires An Energy Bolt!", pushed with DS at 8412,
         * 841c and 8427). */
        {0x8412, "Breathes!"},   {0x841c, "is blinded"},
        {0x8427, "Fires An Energy Bolt!"},
    };
    for (size_t i = 0; i < sizeof words / sizeof *words; ++i)
        CHECK(strcmp((const char *)exe + ds + words[i].off, words[i].text) == 0);
    /* Part 35d: 78e4:2391 pushes its two texts from the far pointers at DS:3ad2 and 3ace (322e:41ff and 322e:41f6). */
    CHECK(exe[ds + 0x3ad2] == 0xff && exe[ds + 0x3ad3] == 0x41 && exe[ds + 0x3ad4] == 0x2e && exe[ds + 0x3ad5] == 0x32);
    CHECK(exe[ds + 0x3ace] == 0xf6 && exe[ds + 0x3acf] == 0x41 && exe[ds + 0x3ad0] == 0x2e && exe[ds + 0x3ad1] == 0x32);
    CHECK(spell_name(0) == NULL && spell_name(0x8d) == NULL);

    /* The headings: 41 bytes a level, 'Special' for 0 (DS:8b2e). */
    CHECK(R->spells.level_count == 10 && R->spells.levels_at == 0x8b2e && R->spells.level_size == 41);
    for (unsigned level = 0; level < R->spells.level_count; ++level)
        CHECK(strcmp(R->spells.levels[level], (const char *)exe + ds + 0x8b2e + 41 * level) == 0);

    /* The spells' handlers. */
    static const struct fill_routine spell_routines[] = {{0x7fd8, 0x46bb, 0x4892}, {0x7fd8, 0x4892, 0x4c2c}};
    static struct fill_cell spell_cells[4 * 0x8d + 2];
    fill_check(exe, header, spell_routines, 2, 0xaf45, 0x8d, spell_cells);
    for (unsigned id = 0; id < R->spells.count; ++id) {
        const struct fill_cell *off = &spell_cells[4 * id], *seg = &spell_cells[4 * id + 2];
        const cok_rules_cast *h = &R->spells.cast[id];
        bool filled = off->stores != 0 || seg->stores != 0;
        CHECK(filled == (id != 0 && id != 0x41 && id != 0x5f && id != 0x61 && id != 0x63));
        if (!filled) {
            /* Never stored: DS:af45 + 4 * id holds 0:0 in the image (and the fills
             * above store nothing there), so the stop cites that. */
            const uint8_t *far = exe + ds + 0xaf45 + 4 * id;
            CHECK(far[0] == 0 && far[1] == 0 && far[2] == 0 && far[3] == 0);
            CHECK(h->address == 0 && h->handler == COK_CAST_NONE);
            if (id == 0) {
                CHECK(h->unported == NULL);
            } else {
                char text[64];
                snprintf(text, sizeof text, "DS:af45 + 0x%x is 0:0, never stored (7fd8:46bb, 7fd8:4892)",
                         4 * id);
                CHECK(h->unported != NULL && strcmp(h->unported, text) == 0);
            }
            continue;
        }
        CHECK(off->stores == 1 && seg->stores == 1 && !off->cs);
        uint16_t sg = 0, so = off->imm;
        fill_expect(seg, &sg);
        routine_of(exe, header, &sg, &so);
        char cite[32];
        snprintf(cite, sizeof cite, "dqk %04x:%04x", sg, so);
        CHECK(h->address == off->imm && h->handler == COK_CAST_NONE && h->unported != NULL);
        CHECK(strcmp(h->unported, cite) == 0);
    }

    /* The plain applies: a routine is 849a:10f9(spell, 0, 0, 0, 0, text) when its bytes are push ds; mov
     * ax, text; push ax; the zeros and the spell's word; call 749a:10f9; add sp, 14; retf (the text's offset
     * LL HH is the DS offset it pushes). Each such id's routine is one of them, with that offset and text,
     * and every other spell routine has none (38 ids; 21 routines serve them). */
    static const uint8_t plain_tail[] = {0x50, 0x33, 0xc0, 0x50, 0xb0, 0x00, 0x50, 0xb0, 0x00, 0x50, 0xb0, 0x00,
                                         0x50, 0xff, 0x36, 0xea, 0xb2, 0x9a, 0xf9, 0x10, 0x9a, 0x74, 0x83, 0xc4,
                                         0x0e, 0xcb};
    unsigned plain_ids = 0, plain_routines = 0;
    for (unsigned id = 1; id < R->spells.count; ++id) {
        const cok_rules_cast *h = &R->spells.cast[id];
        const uint8_t *p = exe + header + (size_t)(0x7fd8 - 0x1000) * 16 + h->address;
        uint16_t at = 0;
        const char *text = queen_plain_text((uint8_t)id, &at);
        bool shape = h->address != 0 && p[0] == 0x1e && p[1] == 0xb8 &&
                     memcmp(p + 4, plain_tail, sizeof plain_tail) == 0;
        if (text != NULL) plain_ids++;
        if (shape) {
            plain_routines++;
            CHECK(text != NULL && at == (uint16_t)(p[2] | p[3] << 8));
            CHECK(text != NULL && strcmp((const char *)exe + ds + at, text) == 0);
        } else {
            CHECK(text == NULL);
        }
    }
    CHECK(plain_ids == 38 && plain_routines == 38);

    /* The effects' handlers: a routine that is a bare retf (push bp; mov bp,sp;
     * pop bp; retf) does nothing, COK_FX_NOTHING; the rest are cited. */
    static const struct fill_routine effect_routines[] = {{0x78e4, 0x4fb2, 0x549e}, {0x78e4, 0x549e, 0x5a00}};
    static struct fill_cell effect_cells[4 * 0xe6 + 2];
    fill_check(exe, header, effect_routines, 2, 0xbee8, 0xe6, effect_cells);
    static const uint8_t retf_only[5] = {0x55, 0x8b, 0xec, 0x5d, 0xcb};
    /* The effects ported so far and their routines: 0x64, 0xc3, 0x69, the racial 0x5c, 0x5e and 0x5f
     * (1334, 1355, 13df), and effects band a's rows (part 34a, effects-1; 0x06 is the own hook's first
     * kind, queen_effect.c), each with the routine it runs (7e76 for 0x1a); effects-3's six (0x1c, 0x27, 0x29,
     * 0x2a, 0x31, 0x38: the own hook's kinds, queen_effect.c's images, haste, missiles, slow, prayer and
     * add_invisible); effects-5's three (0x22, 0x2b, 0x2c: disease, drain, wasting); band c1's 0x47 (Faerie Fire's armour,
     * a descriptor row); band c3's 0x44 (feeblemind) and 0x4d (berserk); band c5's 0x17 (the spiritual hammer); band c6's 0x03 (Sticks to Snakes' snakes, h_snakes
     * through the row); band d2's 0x16 (Slow Poison, queen_effect.c), 0x6a (PW Stun's hold, a row), 0x76 (Otto's armour, a row) and
     * 0x77 (Prot. from Fire's absorb, queen_effect.c); part 35's undead (queen_effect.c unless named): 35a's 0x62 (a row
     * of 0x06's kind, value 2), 0x7e, 0x8d and 0x8f, and 0x8a, 0x8e and 0x9e (rows of COK_FX_CANCEL); 35b's 0x58 (the LICH's
     * paralysis), 0x65 and 0x66 (the level drain), 0x84 and 0x9b (the paralysis, one routine) and 0xaa (the MUMMY's
     * disease); 35c's 0x42, 0x67, 0xa8 and 0xa9 (the hits on the undead); 35d's 0x7c, 0x89, 0x94 and 0xab (the gaze, the
     * stench, nauseated and the MUMMY's fear); 36c's 0x6c and 0x79 (the mages' fire touch, one routine), 0x7a (a row of
     * COK_FX_ARMOUR), 0x7b (the mind guard) and 0xc0 (the BAKALI's cold); 36d's 0xbb and 0xc7 (the draconians' grip and
     * venom); 37e's 0xc4, 0xc5 and 0xc9 (the FIRESHADOW's green fire, skin and green touch, queen_effect.c); 36a's 0x49,
     * 0x53, 0x54, 0x55, 0x60, 0xa5, 0xb4 and 0xca (the dragons' cone breath and its cancels,
     * queen_effect.c); 36b's 0x5a, 0x5b and 0xcc (the dragons' breath, queen_effect.c); 36f's 0x97 (the AURAKs' breath and
     * bolt, a flag-1 removal only); part 37a's 0x3c and 0x7d (the need, queen_effect.c's 0d35), 0x5d (the fire cancel), 0x4c
     * (a row of COK_FX_CANCEL), 0x4f (the IRON GOLEM), 0x70 (the fire shield), 0x85, 0x86 and 0x87 (the FIRE MINION's burst,
     * cold and fire); part 37c's 0xad, 0xae, 0xaf, 0xb0, 0xb1, 0xb2, 0xb3 and 0xd0 (the mound's and the squid's engulf,
     * queen_effect.c); part 37f's 0xb6, 0xb8 and 0xb9 (the GAS SPORE's burst, touch and disease, queen_effect.c); 37d's 0xa1
     * and 0xc6 (the FIRESHADOW's immolation and ray, queen_effect.c); 37g's 0x61 (the hardy save), 0xba and 0xc1
     * (the BLACK PUDDING's touch and skin), 0xcd, 0xce and 0xcf (the DISIR's hide and venom, crippled); 37h's 0xb5 (the
     * troll's regeneration), 0xd1 (the EYE OF THE DEEP's ray), 0xd3 and 0xd4 (the GIANT ANEMONE's sting and acid), queen_effect.c;
     * 37i's 0x75 (the BEHOLDER's rays); 38b's 0x20 (dispel evil), 0x25 (blink), 0x3d (fire resistance), 0x3f (the minor globe),
     * 0x45 (invisible to animals), 0x4a (speed), 0x4e (luck), 0x59 (displacement) and 0x78 (terrified), queen_effect.c; part 38a's
     * 0x73, 0x83, 0x93, 0xc8 and 0xd6 (the power-0 weapons: the vorpal blade, the Hoopak, the Mace of Disruption, the Footman's
     * Dragonlance and the Dragon Slayer, queen_effect.c); 38d's 0x3e and 0xd7 (the mending), 0xac (the rot), 0x6e (the cures back)
     * and 0x95 (the underwater blow); 38c's 0xcb (the GORGON's stone breath, queen_effect.c); 38e's 0x3a and 0x72 (the stoning and
     * paralysing gazes, queen_effect.c); 38f's 0x41, 0x4b, 0x68, 0x81, 0x82 and 0x91 (the touches and blows, queen_effect.c)
     * and 0x8b (a row of 37b's COK_FX_QUEEN_POISON_BITE, value 0xfe); 38g's 0x43, 0x50, 0x51, 0x52 (the struck defences),
     * 0x63 (the second slot's attacks), 0x71 (the gains) and 0x7f (a stop: the item power's routine read on a node,
     * queen_effect.c); 38h's 0x74 (the blade by form, queen_effect.c); 38i's 0x6b (the turncoat) and 0x88 (the berserk side),
     * queen_effect.c; part 39b's 0x98 and 0xa0 (the AURAK's rising, one routine), 0xa2 (the rage) and 0xa3 (the spent
     * timer, a flag-1 removal), queen_effect.c; part 39c's 0xa6 (the AURAK's blast) and 0xa7 (the AURAK's zap),
     * queen_effect.c; part 39e's 0x1e (the cough, queen_effect.c), part 39g's 0x99 (the disarm) and 0x9c (the KAPAK's acid
     * pools), queen_effect.c. The list is in id order. */
    static const struct { uint8_t id; uint16_t seg, off; } ported_effects[] = {
        {0x01, 0x78e4, 0x0132}, {0x02, 0x78e4, 0x0146}, {0x03, 0x7e76, 0x0009}, {0x04, 0x78e4, 0x0168},
        {0x06, 0x78e4, 0x0184},
        {0x08, 0x78e4, 0x0198}, {0x09, 0x78e4, 0x01c6}, {0x0a, 0x78e4, 0x01f4}, {0x0b, 0x7e76, 0x007a},
        {0x0d, 0x78e4, 0x021d}, {0x0f, 0x78e4, 0x023d}, {0x11, 0x78e4, 0x02b9}, {0x12, 0x78e4, 0x02e6},
        {0x14, 0x78e4, 0x0313}, {0x15, 0x7e76, 0x012c}, {0x16, 0x78e4, 0x0337}, {0x17, 0x78e4, 0x0397}, {0x19, 0x78e4, 0x054a}, {0x1a, 0x7e76, 0x01c7},
        {0x1b, 0x78e4, 0x010d}, {0x1c, 0x78e4, 0x0580}, {0x1d, 0x78e4, 0x0654}, {0x1e, 0x7e76, 0x01fb}, {0x1f, 0x78e4, 0x010d},
        {0x20, 0x7e76, 0x028c},
        {0x21, 0x78e4, 0x0672}, {0x22, 0x78e4, 0x0696}, {0x23, 0x7e76, 0x033f}, {0x24, 0x78e4, 0x06d3}, {0x25, 0x7e76, 0x058c},
        {0x27, 0x78e4, 0x06e8}, {0x28, 0x78e4, 0x073b}, {0x29, 0x78e4, 0x0832}, {0x2a, 0x78e4, 0x0877},
        {0x2b, 0x78e4, 0x08ba}, {0x2c, 0x78e4, 0x0920}, {0x2d, 0x78e4, 0x0198}, {0x2e, 0x78e4, 0x01c6},
        {0x2f, 0x78e4, 0x09b2}, {0x31, 0x78e4, 0x09d3}, {0x32, 0x78e4, 0x0a22}, {0x33, 0x78e4, 0x010d},
        {0x34, 0x78e4, 0x010d}, {0x35, 0x78e4, 0x010d}, {0x36, 0x78e4, 0x0a7e}, {0x38, 0x78e4, 0x0acf},
        {0x39, 0x78e4, 0x0b11}, {0x3a, 0x78e4, 0x0b50}, {0x3c, 0x78e4, 0x0d8c},
        {0x3d, 0x78e4, 0x0d99}, {0x3e, 0x78e4, 0x0df6}, {0x3f, 0x78e4, 0x0e3e},
        /* part 37b: the spiders' poison (0x40, 0x56: 7e76:05b9) and the UMBER HULK's gaze (0x46) */
        {0x40, 0x78e4, 0x0e7d},
        /* part 38f: the stone touch (7e76:069f), the giant bane (7e76:07c8), the shock (7e76:0985), the stun touch (7e76:0bc0),
         * stunned (78e4:2128), the bite's 0x8b (78e4:24ae) and plus three (7e76:0d07) */
        {0x41, 0x7e76, 0x069f}, {0x42, 0x78e4, 0x0e98},
        /* part 38g: the struck defence 0x43 (78e4:0eeb) */
        {0x43, 0x78e4, 0x0eeb}, {0x44, 0x7e76, 0x06f6},
        {0x45, 0x78e4, 0x0f33}, {0x46, 0x78e4, 0x0f6b}, {0x47, 0x78e4, 0x10a6},
        /* part 36a: the dragons' cone breath (7e76:12a1: 0x53 0x54 0x55 0x60 0xb4 0xca), the fear's cancel 0x49 (78e4:10c5)
         * and 0xa5's (78e4:316c) */
        {0x49, 0x78e4, 0x10c5},
        {0x4a, 0x78e4, 0x10e0}, {0x4b, 0x7e76, 0x07c8}, {0x4c, 0x78e4, 0x10f3},
        {0x4d, 0x7e76, 0x081f}, {0x4e, 0x78e4, 0x1106},
        {0x4f, 0x78e4, 0x1115},
        /* part 38g: the struck defences (0x50 and 0x51: the bonus below 3 and 4; 0x52: slain by a type 0x4a) */
        {0x50, 0x78e4, 0x11d1}, {0x51, 0x78e4, 0x1214}, {0x52, 0x78e4, 0x1257},
        {0x53, 0x7e76, 0x12a1},
        {0x54, 0x7e76, 0x12a1},
        {0x55, 0x7e76, 0x12a1},
        {0x56, 0x78e4, 0x129a},
        {0x58, 0x78e4, 0x12b5}, {0x59, 0x78e4, 0x12f3}, {0x5a, 0x7e76, 0x0ebf}, {0x5b, 0x7e76, 0x10ab},
        {0x5c, 0x78e4, 0x1334}, {0x5d, 0x78e4, 0x1347}, {0x5e, 0x78e4, 0x1355},
        {0x5f, 0x78e4, 0x13df},
        {0x60, 0x7e76, 0x12a1},
        /* part 37g: the hardy save (78e4:140c) */
        {0x61, 0x78e4, 0x140c},
        {0x62, 0x78e4, 0x148c},
        /* part 38g: the second slot's attacks (78e4:14a6) */
        {0x63, 0x78e4, 0x14a6}, {0x64, 0x78e4, 0x14d1}, {0x65, 0x7e76, 0x093b},
        {0x66, 0x7e76, 0x0960}, {0x67, 0x78e4, 0x1a95}, {0x68, 0x7e76, 0x0985}, {0x69, 0x78e4, 0x1aa2}, {0x6a, 0x78e4, 0x1af9},
        /* part 38i: the side changes (the turncoat 7e76:09e8, and the berserk side 78e4:227f) */
        {0x6b, 0x7e76, 0x09e8},
        /* part 37i: the BEHOLDER's rays (52db:4fd1, through the stub 2d99:10a3) */
        {0x6c, 0x7e76, 0x0ad9}, {0x6e, 0x78e4, 0x1b0b}, {0x6f, 0x7e76, 0x0b3c}, {0x70, 0x78e4, 0x1b39},
        /* part 38g: the gains (78e4:1bd5); part 38e: the paralysing gaze (78e4:1c12; repo tests only) */
        {0x71, 0x78e4, 0x1bd5}, {0x72, 0x78e4, 0x1c12},
        /* part 38a: the power-0 weapons (7e76:0b74, 0c28, 0d36, 0ded, 0e24) */
        {0x73, 0x7e76, 0x0b74},
        /* part 38h: the blade by form (78e4:1df6) */
        {0x74, 0x78e4, 0x1df6},
        {0x75, 0x52db, 0x4fd1}, {0x76, 0x78e4, 0x2025},
        {0x77, 0x78e4, 0x2039},
        {0x78, 0x78e4, 0x20ab}, {0x79, 0x7e76, 0x0ad9}, {0x7a, 0x78e4, 0x20c9}, {0x7b, 0x78e4, 0x20dd}, {0x7c, 0x7e76, 0x11d6},
        {0x7d, 0x78e4, 0x210a},
        {0x7e, 0x78e4, 0x2117},
        /* part 38g: 0x7f's routine (the item power 0, read on a node: a stop) */
        {0x7f, 0x78e4, 0x4f34},
        {0x81, 0x7e76, 0x0bc0}, {0x82, 0x78e4, 0x2128},
        {0x83, 0x7e76, 0x0c28},
        {0x84, 0x78e4, 0x213a}, {0x85, 0x78e4, 0x2152}, {0x86, 0x78e4, 0x2214},
        {0x87, 0x78e4, 0x2228}, {0x88, 0x78e4, 0x227f}, {0x89, 0x78e4, 0x2391}, {0x8a, 0x78e4, 0x24a1}, {0x8b, 0x78e4, 0x24ae},
        {0x8d, 0x78e4, 0x24c8}, {0x8e, 0x78e4, 0x24dd}, {0x8f, 0x78e4, 0x24ea}, {0x91, 0x7e76, 0x0d07},
        {0x93, 0x7e76, 0x0d36}, {0x94, 0x78e4, 0x250b}, {0x95, 0x78e4, 0x2515},
        {0x97, 0x78e4, 0x259d}, {0x98, 0x78e4, 0x287d},
        /* part 39a: the death throes, the adders of the pending lists (78e4:2b1e, 4147, 41a7; queen_lists.c); part 39g: the
         * disarm (0x99, 78e4:2949) and the KAPAK's acid pools (0x9c, 78e4:2d38) */
        {0x99, 0x78e4, 0x2949}, {0x9a, 0x78e4, 0x2b1e}, {0x9b, 0x78e4, 0x213a},
        {0x9c, 0x78e4, 0x2d38}, {0x9e, 0x78e4, 0x2e53},
        /* part 39b: the AURAK's revivals (0x98, 0xa0 the rising), the rage (0xa2) and the spent timer (0xa3) */
        {0xa0, 0x78e4, 0x2e60}, {0xa1, 0x78e4, 0x2f61}, {0xa2, 0x78e4, 0x30a9}, {0xa3, 0x78e4, 0x30c2},
        {0xa5, 0x78e4, 0x316c},
        /* part 39c: the AURAK's blast (0xa6, a flag-1 removal) and zap (0xa7, the holder's turn) */
        {0xa6, 0x78e4, 0x317f}, {0xa7, 0x78e4, 0x3441},
        {0xa8, 0x78e4, 0x35ca}, {0xa9, 0x78e4, 0x35e8},
        {0xaa, 0x78e4, 0x3620}, {0xab, 0x78e4, 0x36db}, {0xac, 0x78e4, 0x37aa},
        /* part 37c: the mound's damage (0xad, 0xae, 0xaf), the engulf (0xb0), the smother (0xb1), held fast (0xb2) and the squeeze (0xb3) */
        {0xad, 0x78e4, 0x3842}, {0xae, 0x78e4, 0x386c}, {0xaf, 0x78e4, 0x38c4}, {0xb0, 0x78e4, 0x38d5},
        {0xb1, 0x78e4, 0x3a1f}, {0xb2, 0x7e76, 0x0dc6}, {0xb3, 0x78e4, 0x3a4d},
        {0xb4, 0x7e76, 0x12a1},
        {0xb5, 0x78e4, 0x3baa},
        {0xb6, 0x78e4, 0x3bda}, {0xb8, 0x78e4, 0x3d76}, {0xb9, 0x78e4, 0x3e15},
        /* part 37g: the BLACK PUDDING's touch (78e4:3e36) and skin (78e4:4223) */
        {0xba, 0x78e4, 0x3e36},
        {0xbb, 0x78e4, 0x3f58},
        {0xbc, 0x78e4, 0x4147},
        {0xbd, 0x78e4, 0x41a7},
        {0xc0, 0x78e4, 0x4207},
        {0xc1, 0x78e4, 0x4223},
        {0xc3, 0x78e4, 0x4949},
        {0xc4, 0x78e4, 0x445c},
        {0xc5, 0x78e4, 0x4596},
        {0xc6, 0x78e4, 0x45e2},
        {0xc7, 0x78e4, 0x4830},
        {0xc8, 0x7e76, 0x0ded},
        {0xc9, 0x78e4, 0x4873},
        {0xca, 0x7e76, 0x12a1},
        /* part 38c: the GORGON's stone breath (78e4:425b) */
        {0xcb, 0x78e4, 0x425b},
        {0xcc, 0x7e76, 0x0ebf},
        /* part 37g: the DISIR's hide (78e4:49c2) and venom (78e4:49e4), crippled (78e4:4a68) */
        {0xcd, 0x78e4, 0x49c2}, {0xce, 0x78e4, 0x49e4}, {0xcf, 0x78e4, 0x4a68},
        {0xd0, 0x78e4, 0x4a8d},
        {0xd1, 0x78e4, 0x4bec}, {0xd3, 0x78e4, 0x4def}, {0xd4, 0x78e4, 0x4e63}, {0xd6, 0x7e76, 0x0e24},
        {0xd7, 0x78e4, 0x4ee7},
    };
    for (unsigned id = 0; id < R->effects.count; ++id) {
        const struct fill_cell *off = &effect_cells[4 * id], *seg = &effect_cells[4 * id + 2];
        const cok_rules_effect *h = &R->effects.handlers[id];
        bool filled = off->stores != 0 || seg->stores != 0;
        if (id == 0x80 || id == 0x90 || id == 0x9d) CHECK(!filled);
        else CHECK(filled);
        if (!filled) {
            CHECK(h->address == 0 && h->handler == COK_FX_MISSING && h->unported == NULL);
            continue;
        }
        CHECK(off->stores == 1 && seg->stores == 1 && !off->cs);
        uint16_t sg = 0, so = off->imm;
        fill_expect(seg, &sg);
        CHECK(h->address == off->imm);
        routine_of(exe, header, &sg, &so);
        if (id == 0x75) CHECK(sg == 0x52db && so == 0x4fd1 && off->imm == 0x10a3); /* 2d99:10a3, a stub */
        if (memcmp(exe + header + (size_t)(sg - 0x1000) * 16 + so, retf_only, sizeof retf_only) == 0) {
            CHECK(h->handler == COK_FX_NOTHING && h->unported == NULL);
        } else {
            char cite[32];
            snprintf(cite, sizeof cite, "dqk %04x:%04x", sg, so);
            size_t k = 0;
            while (k < sizeof ported_effects / sizeof *ported_effects && ported_effects[k].id != id)
                ++k;
            if (k < sizeof ported_effects / sizeof *ported_effects)
                CHECK(h->handler != COK_FX_MISSING && h->unported == NULL &&
                      sg == ported_effects[k].seg && so == ported_effects[k].off);
            else
                CHECK(h->handler == COK_FX_MISSING && h->unported != NULL && strcmp(h->unported, cite) == 0);
        }
    }
    /* The effect names the code uses (rules_dark_queen_magic.c): CHARMED, INVISIBLE, BERSERK,
     * and 017d's FRIENDLY, ENLARGED and STRENGTH have their ids, the yell's YELLED_AT, the
     * use-up's HAMMER (52db:1b26), the resist-charm's ASLEEP (78e4:13df), and 054a's test its
     * SEES_INVISIBLE, and band c6's SNAKES (0x03); every other name is 0. */
    CHECK(R->effects.ids == cok_dark_queen_effect_ids);
    CHECK(R->effects.ids[COK_EFFECT_YELLED_AT] == 0x8c &&
          R->effects.ids[COK_EFFECT_HAMMER] == 0x17);
    CHECK(R->effects.ids[COK_EFFECT_ASLEEP] == 0x35);
    CHECK(R->effects.ids[COK_EFFECT_CHARMED] == 0x0b && R->effects.ids[COK_EFFECT_BERSERK] == 0x4d);
    CHECK(R->effects.ids[COK_EFFECT_INVISIBLE] == 0x19 && R->effects.ids[COK_EFFECT_SEES_INVISIBLE] == 0x18);
    CHECK(R->effects.ids[COK_EFFECT_FRIENDLY] == 0x0e && R->effects.ids[COK_EFFECT_ENLARGED] == 0x0c);
    CHECK(R->effects.ids[COK_EFFECT_STRENGTH] == 0x26 && R->effects.ids[COK_EFFECT_SNAKES] == 0x03);
    for (unsigned n = 0; n < COK_EFFECT_NAMES; ++n)
        if (n != COK_EFFECT_CHARMED && n != COK_EFFECT_BERSERK && n != COK_EFFECT_INVISIBLE &&
            n != COK_EFFECT_SEES_INVISIBLE && n != COK_EFFECT_FRIENDLY && n != COK_EFFECT_ENLARGED && n != COK_EFFECT_STRENGTH &&
            n != COK_EFFECT_YELLED_AT && n != COK_EFFECT_HAMMER && n != COK_EFFECT_ASLEEP && n != COK_EFFECT_SNAKES)
            CHECK(R->effects.ids[n] == 0);

    /* The named spell ids: the Dark Queen names of the Champions spells the
     * shared code asks for; the names it has none of are 0. */
    static const struct {
        cok_named_spell spell;
        uint8_t id;
        const char *name;
    } named[] = {
        {COK_SPELL_BLESS, 0x01, "Bless"},
        {COK_SPELL_CURE_LIGHT_WOUNDS, 0x03, "Cure Light Wounds"},
        {COK_SPELL_MAGIC_MISSILE, 0x0f, "Magic Missile"},
        {COK_SPELL_HOLD_PERSON, 0x17, "Hold Person"},
        {COK_SPELL_KNOCK, 0x1f, "Knock"},
        {COK_SPELL_REMOVE_CURSE, 0x2b, "Remove Curse"},
        {COK_SPELL_FIREBALL, 0x2f, "Fireball"},
        {COK_SPELL_HOLD_PERSON_MAGE, 0x31, "Hold Person"},
        {COK_SPELL_LIGHTNING_BOLT, 0x33, "Lightning Bolt"},
        {COK_SPELL_CURE_SERIOUS_WOUNDS, 0x3a, "Cure Serious Wounds"},
        {COK_SPELL_CURE_CRITICAL_WOUNDS, 0x47, "Cure Critical Wounds"},
        {COK_SPELL_ENTANGLE, 0x4e, "Entangle"},
        {COK_SPELL_CHARM_MONSTERS, 0x51, "Charm Monsters"},
        {COK_SPELL_CONFUSION, 0x52, "Confusion"},
        {COK_SPELL_DIMENSION_DOOR, 0x53, "Dimension Door"},
        {COK_SPELL_FEAR, 0x54, "Fear"},
        {COK_SPELL_FIRE_SHIELD, 0x55, "Fire Shield"},
        {COK_SPELL_FUMBLE, 0x56, "Fumble"},
        {COK_SPELL_FIREBALL_ITEM, 0x85, "Necklace Of Missiles"},
        {COK_SPELL_BLESS_POWER, 0x3e, "Bless"},
    };
    for (size_t n = 0; n < sizeof named / sizeof *named; ++n) {
        CHECK(R->spells.ids[named[n].spell] == named[n].id);
        CHECK(strcmp(spell_name(named[n].id), named[n].name) == 0);
        CHECK(cok_spell_id(R, named[n].spell) == named[n].id);
    }
    /* The roles, from the executable. The item's Fireball: 7fd8:1545 is
     * `cmpb $id, DS:b2ea` (the spell cast) and takes the item's dice when it is
     * the Necklace's id. The granted Bless: of the spell records, the only one
     * that is kind 3 at level 0 and named Bless (kind word +0, level +2). */
    const uint8_t *cmp = exe + header + (size_t)(0x7fd8 - 0x1000) * 16 + 0x1545;
    CHECK(cmp[0] == 0x80 && cmp[1] == 0x3e && cmp[2] == 0xea && cmp[3] == 0xb2);
    CHECK(cmp[4] == R->spells.ids[COK_SPELL_FIREBALL_ITEM]);
    unsigned granted = 0, granted_id = 0;
    for (unsigned id = 1; id < R->spells.count; ++id) {
        const uint8_t *rec = exe + ds + 0x27e9 + 22 * id;
        if (rec[0] == 3 && rec[1] == 0 && rec[2] == 0 && strcmp(spell_name(id), "Bless") == 0) {
            granted++;
            granted_id = id;
        }
    }
    CHECK(granted == 1 && granted_id == R->spells.ids[COK_SPELL_BLESS_POWER]);
    for (unsigned name = 0; name < COK_SPELL_NAMES; ++name) {
        bool listed = false;
        for (size_t n = 0; n < sizeof named / sizeof *named; ++n) listed |= named[n].spell == name;
        CHECK(listed || R->spells.ids[name] == 0);
    }
}

/* The cells' hash (test_combat.c's). */
static uint32_t cells_hash(const cok_combat *c)
{
    uint32_t h = 0x811c9dc5u;
    for (int y = 0; y < COK_COMBAT_HEIGHT; ++y)
        for (int x = 0; x < COK_COMBAT_WIDTH; ++x) h = (h ^ c->cells[y][x]) * 0x01000193u;
    return h;
}

/* The draws from seed that reach target, one step each (every roll of the builders is above 1,
 * so each steps the seed once); ~0 if it is not reached. */
static uint32_t draws_to(uint32_t seed, uint32_t target)
{
    for (uint32_t n = 0; n < 100000; ++n) {
        if (seed == target) return n;
        cok_tp_random(&seed, 100);
    }
    return ~0u;
}

/* Dark Queen's open ground (dqk 59c7:0e3b): Death Knights' floor, river, trees and scatter, the
 * scatter's cell as 59c7:0ce3's, the flags of DS:5d7b's entry (flags 0x71: scatter's density 110,
 * tree chance 7, and flags 0x06: density 20, tree chance 1). The builders roll with Dark Queen's
 * generator (2102:0234, the descriptor's random), from seed 12345. The pinned hashes, seeds and
 * draw counts are the port's; the wild flow of tools/dosbox/checks/dqk_fight.py checked them
 * against the original's RandSeed at 59c7:0f7b when its grounds were these flags (terrain 12 and
 * 14, then 2629 and 2327 draws); the wild flow's grounds are now the shipped var 0x1a2 values 1 and 2
 * (flags 0x18 and 0x11), built by the same routines. */
static void test_wilderness(void)
{
    static cok_combat c;
    cok_random_select(R->random);
    uint8_t flags = cok_data_u8_at(R->data, COK_DATA_TERRAIN_FLAGS, 12);
    CHECK(flags == 0x71 && cok_data_u8_at(R->data, COK_DATA_TERRAIN_FLAGS, 14) == 0x06);
    uint32_t seed = 12345;
    CHECK(cok_ecl_var_address(R, COK_VAR_RIVER, 0) == 0x33 &&
          cok_ecl_var_address(R, COK_VAR_ABYSS, 0) == 0x1a2);
    cok_combat_wilderness(&c, R, flags, false, &seed);
    CHECK(cells_hash(&c) == 0x97ec18aau && seed == 2803431546u && draws_to(12345, seed) == 2629u);
    for (int y = 0; y < COK_COMBAT_HEIGHT; ++y)
        for (int x = 0; x < COK_COMBAT_WIDTH; ++x) CHECK(c.cells[y][x] != 0x34);
    seed = 12345;
    cok_combat_wilderness(&c, R, 0x06, true, &seed);
    CHECK(cells_hash(&c) == 0x4bcdffe2u && seed == 3122112960u && draws_to(12345, seed) == 2327u);
    /* The river: from a column 34 less 5d4, moved left to a multiple of 7 less 2 (on row 0), its
     * bank 0x34 and water or a ford 0x34-0x3d, the far bank 0x34 five on, a column right a row. */
    int x = -1;
    for (int k = 0; k < COK_COMBAT_WIDTH && x < 0; ++k)
        if (c.cells[0][k] == 0x34) x = k;
    CHECK(x >= 0 && (x + 2) % 7 == 0 && x >= 0x22 - 20 && x <= 0x22 - 5);
    for (int y = 0; y < COK_COMBAT_HEIGHT && x + 5 + y < COK_COMBAT_WIDTH - 1; ++y) {
        CHECK(c.cells[y][x + y] == 0x34 && c.cells[y][x + y + 5] == 0x34);
        for (int k = 1; k <= 4; ++k)
            CHECK(c.cells[y][x + y + k] >= 0x34 && c.cells[y][x + y + k] <= 0x3d);
    }
    cok_random_select(COK_RANDOM_PASCAL);
}

/* The placement's distance (dqk 59c7:16b3's flag): var 0x37, else 1 for a facing that is not
 * the party's, the same for the demonstration as none (its demonstration distance is 0). The
 * placement itself (59c7:1864) is not ported, so this checks the helper the layout shares. */
static void test_layout_distance(void)
{
    const cok_rules_combat *C = &R->combat;
    CHECK(cok_combat_layout_distance(C, 0, 2, 0, false) == 1);
    CHECK(cok_combat_layout_distance(C, 0, 0, 0, false) == 0);
    CHECK(cok_combat_layout_distance(C, 3, 2, 0, false) == 3);
    CHECK(cok_combat_layout_distance(C, 3, 0, 0, false) == 3);
    CHECK(cok_combat_layout_distance(C, 0, 2, 0, true) == 1);
    CHECK(cok_combat_layout_distance(C, 0, 0, 0, true) == 0);
}

/* A record of Dark Queen's layout: active, one cell, on side (0 the party, 1 against it), its
 * combat block allocated as the battle's records are. */
static cok_character *placed(cok_adventure *game, uint8_t side)
{
    const cok_character_layout *L = R->character;
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    c->combat = calloc(1, sizeof *c->combat);
    CHECK(c->combat != NULL);
    cok_field_set8(L, c->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, c->record, COK_FIELD_HOSTILE, side);
    cok_field_set8(L, c->record, COK_FIELD_SIZE, 1);
    CHECK(cok_party_append(&game->party, c));
    return c;
}

/* The placement's relayout (dqk 59c7:16b3's loop is a local, so a record laid out again keeps its
 * side; dkk 410b:18c2 leaves DS:86e8 1, so the descriptor's layout_sets_side is set for Death
 * Knights only). The battle stops at 59c7:1864, so this calls the placement itself, on a copy of
 * Dark Queen's descriptor with an ambush (its own has none, so no relayout is reached): an enemy
 * at facing 2 is laid out first, then a party record at the party's facing 0, laid out again. The
 * party record is placed on its side's formation, as Dark Queen's descriptor has it; with the flag
 * it takes the enemy's, and its cell differs. Skipped without DQKAssets/. */
static void test_relayout_side(void)
{
    struct stat st;
    if (stat("DQKAssets/DISK2", &st) != 0) {
        puts("dark queen: no DQKAssets/; the placement's relayout side not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {NULL, NULL, NULL, NULL};
    int x[2], y[2];
    for (int flag = 0; flag < 2; ++flag) {
        cok_rules rules = *R;
        rules.combat.ambush = true;
        rules.combat.layout_sets_side = flag;
        CHECK(cok_adventure_open(&game, &rules, "DQKAssets", &keys, NULL));
        game.vm.direction = 0;
        game.vm.map_x = game.vm.map_y = 7;
        game.vm.mode = 5;
        cok_ecl_set_var(&game.vm, COK_VAR_DISTANCE, 0);
        game.ambush = 0x2;
        placed(&game, 1);
        placed(&game, 0);
        memset(game.combat.cells, COK_COMBAT_FLOOR, sizeof game.combat.cells);
        CHECK(cok_combat_place_all(&game));
        cok_combatant *party = &game.combat.combatant[2];
        CHECK(party->character == game.party.members[1] && party->size == 1);
        x[flag] = party->x;
        y[flag] = party->y;
        cok_adventure_close(&game);
    }
    /* Dark Queen's (flag 0): its own side's formation, 5 on and 3 down from the party's square
     * (22, 10); with the flag, the enemy's, one row up. */
    CHECK(x[0] == 27 && y[0] == 13 && x[1] == 27 && y[1] == 12);
}

/* Part 52d (59c7:1c0d, combat.c's place_dark_queen): a battle's setup of n party members, each placed on its side (0).
 * Member i with off[i] is not active (+0x18b 0) and has status[i]; the others are active. The game is left open for
 * the checks (the caller closes it). Returns the setup's result. */
static bool fallen_setup(cok_adventure *game, unsigned n, const bool *off, const uint8_t *status, uint32_t seed)
{
    cok_keyboard keys = {NULL, NULL, NULL, NULL};
    if (!cok_adventure_open(game, R, "DQKAssets", &keys, NULL)) return false;
    game->vm.mode = 5;
    game->vm.map_x = game->vm.map_y = 7;
    game->vm.direction = 0;
    game->wall_ids[0] = 1; /* the battlefield's set (WILDCOM's record 1; the 3D map's set, 1 in the game's maps) */
    cok_ecl_set_var(&game->vm, COK_VAR_DISTANCE, 0);
    cok_ecl_set_var(&game->vm, COK_VAR_PARTY_SIZE, (uint16_t)n); /* the records past it are not_party (cok_combat_records) */
    for (unsigned i = 0; i < n; ++i) {
        cok_character *c = placed(game, 0);
        /* The party's combat icons, loaded as a game's load does (member_icon: CBODY record 1, slot 1 + i). */
        cok_field_set8(R->character, c->record, COK_FIELD_ICON_BODY, 1);
        cok_field_set8(R->character, c->record, COK_FIELD_ICON, (uint8_t)(1 + i));
        CHECK(queen_added_icons(game, c->record));
        if (off[i]) {
            cok_field_set8(R->character, c->record, COK_FIELD_ACTIVE, 0);
            cok_field_set8(R->character, c->record, COK_FIELD_STATUS, status[i]);
        }
    }
    game->vm.seed = seed;
    return cok_combat_setup(game);
}

/* Part 52d (59c7:1c0d): a battle's setup of the six with members 1, 4 and 5 not active (status 6, 7 and 8). Members
 * 1 and 4 are bodies, each with an entry (the character, x, y, the cell that was there), the map's cells 0x1f and 0x1e
 * there, and their footprints 0; member 5 (status 8) is not a body and its cell is unchanged (the floor). The seed after
 * the setup is the one with the same three at status 8, who leave no body: the body path draws nothing. A cell under a cloud's tile gives the
 * saved one (cok_cloud_under, checked directly: the setup frees the clouds before the placement, so the placement
 * itself never sees one). Skipped without DQKAssets/. */
static void test_fallen_bodies(void)
{
    struct stat st;
    if (stat("DQKAssets/DISK2", &st) != 0) {
        puts("dark queen: no DQKAssets/; the fallen bodies not checked");
        return;
    }
    static cok_adventure game;
    static const bool off[6] = {true, false, false, true, true, false};
    static const uint8_t status[6] = {6, 0, 0, 7, 8, 0};
    /* The same three not active, but at status 8 (not a body): the placement's cells, positions and seed. */
    static const uint8_t no_body[6] = {8, 0, 0, 8, 8, 0};
    CHECK(fallen_setup(&game, 6, off, no_body, 0x3039));
    CHECK(game.combat.bodies == 0);
    uint32_t plain_seed = game.vm.seed;
    int xy[6][2];
    uint8_t plain[6];
    for (unsigned j = 0; j < 6; ++j) {
        xy[j][0] = game.combat.combatant[j + 1].x;
        xy[j][1] = game.combat.combatant[j + 1].y;
        plain[j] = game.combat.cells[xy[j][1]][xy[j][0]];
    }
    cok_adventure_close(&game);
    /* Members 1, 4 and 5 not active (status 6, 7 and 8): bodies. */
    CHECK(fallen_setup(&game, 6, off, status, 0x3039));
    cok_combat *k = &game.combat;
    CHECK(k->bodies == 2);
    CHECK(k->body[0].character == game.party.members[0] && k->body[1].character == game.party.members[3]);
    CHECK(k->combatant[1].x == xy[0][0] && k->combatant[1].y == xy[0][1]);
    CHECK(k->combatant[4].x == xy[3][0] && k->combatant[4].y == xy[3][1]);
    CHECK(k->body[0].x == xy[0][0] && k->body[0].y == xy[0][1]);
    CHECK(k->body[1].x == xy[3][0] && k->body[1].y == xy[3][1]);
    CHECK(k->body[0].cell == plain[0] && k->body[1].cell == plain[3]);
    CHECK(k->cells[xy[0][1]][xy[0][0]] == COK_COMBAT_BODY && k->cells[xy[3][1]][xy[3][0]] == 0x1e);
    CHECK(k->combatant[1].size == 0 && k->combatant[4].size == 0 && k->combatant[5].size == 0);
    CHECK(k->combatant[5].character == game.party.members[4]);
    CHECK(k->cells[xy[4][1]][xy[4][0]] == plain[4]);
    CHECK(game.vm.seed == plain_seed);
    /* A cloud's tile (0x1d, under Dark Queen's list) at cell 1 of a cloud gives its saved terrain. */
    static cok_combat_cloud node;
    memset(&node, 0, sizeof node);
    node.x = 10;
    node.y = 10;
    node.covered[1] = 1;
    node.saved[1] = 0x2a;
    int8_t x1 = (int8_t)(10 + cok_step_x[cok_data_u8_at(R->data, COK_DATA_CLOUD_CELLS, 1)]);
    int8_t y1 = (int8_t)(10 + cok_step_y[cok_data_u8_at(R->data, COK_DATA_CLOUD_CELLS, 1)]);
    k->clouds = &node;
    CHECK(cok_cloud_under(&game, x1, y1, 0x1d) == 0x2a);
    k->clouds = NULL;
    cok_adventure_close(&game);
}

/* Part 52d (59c7:1e29 and 1ef9): the next battle's setup starts with an empty body table and no spell being cast. Members
 * 1 and 4 are bodies in the first battle; member 4 is well again in the second, where member 1 alone is one, and then
 * falls there: a body like any other (5837:0d74 searches all eight entries, so one left from the first battle would end
 * the kill before it). Members are counted from 1 here. Mutants: the table kept; the spell kept. Skipped without
 * DQKAssets/. */
static void test_fallen_again(void)
{
    struct stat st;
    if (stat("DQKAssets/DISK2", &st) != 0) {
        puts("dark queen: no DQKAssets/; the second battle's bodies not checked");
        return;
    }
    static cok_adventure game;
    static const bool off[6] = {true, false, false, true, false, false};
    static const uint8_t status[6] = {6, 0, 0, 7, 0, 0};
    CHECK(fallen_setup(&game, 6, off, status, 0x3039));
    cok_combat *k = &game.combat;
    cok_character *first = game.party.members[0], *fourth = game.party.members[3];
    CHECK(k->bodies == 2 && k->body[0].character == first && k->body[1].character == fourth);
    CHECK(cok_combat_end(&game));
    cok_field_set8(R->character, fourth->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(R->character, fourth->record, COK_FIELD_STATUS, 0);
    game.effects.rolls.spell = 0x5b; /* a cloud's, left set (queen_cloud.c) */
    CHECK(cok_combat_setup(&game));
    CHECK(game.effects.rolls.spell == 0);
    CHECK(k->bodies == 1 && k->body[0].character == first);
    for (unsigned i = 1; i < COK_COMBAT_BODIES; ++i) CHECK(k->body[i].character == NULL);
    CHECK(k->combatant[4].character == fourth && k->combatant[4].size == 1);
    cok_field_set8(R->character, fourth->record, COK_FIELD_ACTIVE, 0);
    cok_field_set8(R->character, fourth->record, COK_FIELD_STATUS, 6);
    CHECK(cok_arena_kill(&game, fourth, 0, NULL));
    CHECK(k->bodies == 2 && k->body[1].character == fourth && k->combatant[4].size == 0);
    CHECK(k->cells[k->combatant[4].y][k->combatant[4].x] == COK_COMBAT_BODY);
    cok_adventure_close(&game);
}

/* Part 52d (59c7:1c0d's ninth body): nine party members, all not active with status 6, make eight bodies, and the
 * ninth (bodies at 8 before it) is the cited stop, with no entry written past the table. Nine is more than Dark
 * Queen's party can be (eight at most): a model of the original's table, which the setup reaches only this way.
 * Skipped without DQKAssets/. */
static void test_fallen_nine(void)
{
    struct stat st;
    if (stat("DQKAssets/DISK2", &st) != 0) {
        puts("dark queen: no DQKAssets/; the ninth body not checked");
        return;
    }
    static cok_adventure game;
    static bool off[9];
    static uint8_t status[9];
    for (unsigned i = 0; i < 9; ++i) {
        off[i] = true;
        status[i] = 6;
    }
    CHECK(!fallen_setup(&game, 9, off, status, 0x3039) && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "DS:c526") != NULL);
    CHECK(game.combat.bodies == 8);
    game.vm.status = COK_ECL_OK;
    cok_adventure_close(&game);
}

/* Whether queen_icon's slot and image hold record id of the library, byte for byte. */
static bool icon_is(const cok_adventure *game, unsigned slot, unsigned image,
                    const hlib_library *lib, unsigned id)
{
    const uint8_t *want = NULL, *got = NULL;
    size_t want_size = 0, got_size = 0;
    return hlib_record(lib, id, &want, &want_size) == HLIB_OK &&
           queen_icon(game, slot, image, &got, &got_size) && got_size == want_size &&
           memcmp(got, want, want_size) == 0;
}

/* A loaded save's combat icons (dark_queen.c's loaded, member_icon, 604b:05d7): each member's
 * slot (+0xc5) holds CBODY +0xc4 and +0xc4 + 0x80. Skipped without DQKAssets/. */
static void test_loaded_icons(void)
{
    struct stat st;
    if (stat("DQKAssets/SAVE/SAVGAMA.QSV", &st) != 0 ||
        stat("DQKAssets/DISK3/CBODY.TLB", &st) != 0) {
        puts("dark queen: no DQKAssets/ saved game; its members' icons not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {NULL, NULL, NULL, NULL};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, NULL));
    const cok_drawing *d = cok_adventure_drawing(&game);
    CHECK(d != NULL && d->load != NULL && d->load(&game, "DQKAssets/SAVE/SAVGAMA.QSV"));
    uint8_t *bytes = NULL;
    size_t n = 0;
    hlib_library cbody;
    CHECK(hlib_read_file("DQKAssets/DISK3/CBODY.TLB", &bytes, &n) == HLIB_OK);
    CHECK(hlib_parse(bytes, n, &cbody) == HLIB_OK);
    const cok_character_layout *L = R->character;
    CHECK(game.party.count == 6);
    for (size_t k = 0; k < game.party.count; ++k) {
        const uint8_t *r = game.party.members[k]->record;
        unsigned slot = cok_field_u8(L, r, COK_FIELD_ICON);
        unsigned body = cok_field_u8(L, r, COK_FIELD_ICON_BODY);
        CHECK(slot < 8 && body < 0x80);
        CHECK(icon_is(&game, slot, 0, &cbody, body) &&
              icon_is(&game, slot, 1, &cbody, body + 0x80));
    }
    free(bytes);
    cok_adventure_close(&game);
}

/* Whether queen_icon's slot and image are empty. */
static bool icon_empty(const cok_adventure *game, unsigned slot, unsigned image)
{
    const uint8_t *got = NULL;
    size_t got_size = 1;
    return queen_icon(game, slot, image, &got, &got_size) && got == NULL && got_size == 0;
}

/* 5045:0001's icons (204c:004d, 00e0-00f9): the battle's end empties the slots 0x0f-0x25, the
 * cursor's 0x1e among them, and not a slot past them. Two members' CBODY go into 0x17 and 0x25
 * (queen_added_icons), then the battle's end's icons (cok_dark_queen_battle_icons). Skipped
 * without DQKAssets/. */
static void test_battle_icons(void)
{
    struct stat st;
    static cok_item_types types;
    char error[300];
    if (stat("DQKAssets/DISK3/CBODY.TLB", &st) != 0 ||
        stat("DQKAssets/SAVE/ROLANDOF.QCH", &st) != 0 ||
        !cok_item_types_read_at("DQKAssets/DISK1/ITEMS.DAT", 0, &types, error, sizeof error)) {
        puts("dark queen: no DQKAssets/ characters; the battle's icons not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {NULL, NULL, NULL, NULL};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, NULL));
    uint8_t *bytes = NULL;
    size_t n = 0;
    hlib_library cbody;
    CHECK(hlib_read_file("DQKAssets/DISK3/CBODY.TLB", &bytes, &n) == HLIB_OK);
    CHECK(hlib_parse(bytes, n, &cbody) == HLIB_OK);
    const cok_character_layout *L = R->character;
    static const unsigned slots[] = {0x17, 0x25};
    for (unsigned k = 0; k < 2; ++k) {
        cok_character *c = malloc(sizeof *c);
        CHECK(c != NULL && cok_character_read_file(c, R, "DQKAssets/SAVE", "ROLANDOF", "QCH",
                                                   &types, error, sizeof error));
        CHECK(cok_party_add(&game.party, R, c)); /* takes the lowest slot: set after */
        cok_field_set8(L, c->record, COK_FIELD_ICON, (uint8_t)slots[k]);
        CHECK(queen_added_icons(&game, c->record));
        unsigned body = cok_field_u8(L, c->record, COK_FIELD_ICON_BODY);
        CHECK(icon_is(&game, slots[k], 0, &cbody, body) &&
              icon_is(&game, slots[k], 1, &cbody, body + 0x80));
    }
    CHECK(!icon_empty(&game, 0x17, 0) && !icon_empty(&game, 0x25, 1));
    cok_dark_queen_battle_icons(&game);
    CHECK(icon_empty(&game, 0x0f, 0) && icon_empty(&game, 0x17, 0) && icon_empty(&game, 0x17, 1));
    CHECK(icon_empty(&game, 0x1e, 0) && icon_empty(&game, 0x1e, 1));
    CHECK(icon_empty(&game, 0x25, 0) && icon_empty(&game, 0x25, 1));
    free(bytes);
    cok_adventure_close(&game);
}

/* Add Character's joins and icons (cok_party_add's slot, 604b:3491; queen_added_icons, 7368:0af4):
 * each joined member takes the lowest of 0-7 no other member holds (the .QCH file's 0x0d is
 * replaced), and its CBODY goes into it; an NPC too. Skipped without DQKAssets/. */
static void test_join_icons(void)
{
    struct stat st;
    static cok_item_types types;
    char error[300];
    if (stat("DQKAssets/DISK3/CBODY.TLB", &st) != 0 ||
        stat("DQKAssets/SAVE/ROLANDOF.QCH", &st) != 0 ||
        !cok_item_types_read_at("DQKAssets/DISK1/ITEMS.DAT", 0, &types, error, sizeof error)) {
        puts("dark queen: no DQKAssets/ characters; the joins' icons not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {NULL, NULL, NULL, NULL};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, NULL));
    uint8_t *bytes = NULL;
    size_t n = 0;
    hlib_library cbody;
    CHECK(hlib_read_file("DQKAssets/DISK3/CBODY.TLB", &bytes, &n) == HLIB_OK);
    CHECK(hlib_parse(bytes, n, &cbody) == HLIB_OK);
    const cok_character_layout *L = R->character;
    static const char *const names[] = {"ROLANDOF", "WALKERKE", "BALTHIRN"};
    for (unsigned k = 0; k < 3; ++k) {
        cok_character *c = malloc(sizeof *c);
        CHECK(c != NULL && cok_character_read_file(c, R, "DQKAssets/SAVE", names[k], "QCH",
                                                   &types, error, sizeof error));
        if (k == 2) /* BALTHIRN as an NPC (+0x9b bit 7) */
            cok_field_set8(L, c->record, COK_FIELD_NPC,
                           cok_field_u8(L, c->record, COK_FIELD_NPC) | 0x80);
        CHECK(cok_party_add(&game.party, R, c));
        CHECK(queen_added_icons(&game, c->record));
        unsigned slot = cok_field_u8(L, c->record, COK_FIELD_ICON);
        unsigned body = cok_field_u8(L, c->record, COK_FIELD_ICON_BODY);
        CHECK(slot == k && body < 0x80);
        CHECK(icon_is(&game, slot, 0, &cbody, body) && icon_is(&game, slot, 1, &cbody, body + 0x80));
    }
    free(bytes);
    cok_adventure_close(&game);
}

/* A saved game whose members' icon slots are 0x0d, as the .QCH files hold them: loaded, the
 * members take 0-5 in list order (the restore's joins, 604b:28f8 with cok_party_add), each CBODY
 * into its slot (2ab4's loop). Then a member removed (177e:1e31) empties its slot and no other.
 * The copy is patched in a temporary folder. Skipped without DQKAssets/. */
static void test_loaded_slots(void)
{
    struct stat st;
    static uint8_t data[8192];
    static cok_item_types types;
    char error[300], dir[512], path[600];
    size_t n = read_whole("DQKAssets/SAVE/SAVGAMA.QSV", data, sizeof data);
    if (n == 0 || stat("DQKAssets/DISK3/CBODY.TLB", &st) != 0 ||
        !cok_item_types_read_at("DQKAssets/DISK1/ITEMS.DAT", 0, &types, error, sizeof error)) {
        puts("dark queen: no DQKAssets/ saved game; the loaded slots not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    size_t at = 0x40f, count = (size_t)(data[0x40d] | data[0x40e] << 8);
    CHECK(count == 6);
    for (size_t i = 0; i < count; ++i) {
        cok_character c;
        size_t used;
        CHECK(cok_character_from_bytes(&c, R, data + at, sizeof data - at, 0, &used, error,
                                       sizeof error));
        CHECK(data[at + 0xc5] == cok_field_u8(L, c.record, COK_FIELD_ICON));
        data[at + 0xc5] = 0x0d;
        at += used;
        cok_character_free(&c);
    }
    CHECK(test_temp_dir(dir, sizeof dir, "cok_dqk_slots") != NULL);
    snprintf(path, sizeof path, "%s/SAVGAMA.QSV", dir);
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL && fwrite(data, 1, n, f) == n);
    fclose(f);

    static cok_adventure game;
    cok_keyboard keys = {NULL, NULL, NULL, NULL};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, NULL));
    const cok_drawing *d = cok_adventure_drawing(&game);
    CHECK(d != NULL && d->load != NULL && d->load(&game, path));
    uint8_t *bytes = NULL;
    size_t cbody_size = 0;
    hlib_library cbody;
    CHECK(hlib_read_file("DQKAssets/DISK3/CBODY.TLB", &bytes, &cbody_size) == HLIB_OK);
    CHECK(hlib_parse(bytes, cbody_size, &cbody) == HLIB_OK);
    CHECK(game.party.count == 6);
    for (unsigned k = 0; k < 6; ++k) {
        const uint8_t *r = game.party.members[k]->record;
        unsigned body = cok_field_u8(L, r, COK_FIELD_ICON_BODY);
        CHECK(cok_field_u8(L, r, COK_FIELD_ICON) == k && body < 0x80);
        CHECK(icon_is(&game, k, 0, &cbody, body) && icon_is(&game, k, 1, &cbody, body + 0x80));
    }
    queen_remove_icons(&game, game.party.members[2]->record);
    CHECK(icon_empty(&game, 2, 0) && icon_empty(&game, 2, 1));
    CHECK(icon_is(&game, 3, 0, &cbody, cok_field_u8(L, game.party.members[3]->record,
                                                    COK_FIELD_ICON_BODY)));
    free(bytes);
    remove(path);
    cok_adventure_close(&game);
}

/* The combat screen (dark_queen.c's combat_screen, 20b2:02fa): the screen cleared, then the
 * panel's cells 23-38 by 1-21 to the window's grey (0x17), FRAME 1, 2, 3 and 5, FRAME 4 within
 * rows 186-199, FRAME 6, each drawn as cok_vga_draw_record draws it (the same records, the
 * same clip, the same order), and nothing else: the adventure's frame (compass, lamps, FRAME 7)
 * is not drawn. Skipped without DQKAssets/. */
static void test_combat_frame(void)
{
    struct stat st;
    if (stat("DQKAssets/DISK3/FRAME.TLB", &st) != 0) {
        puts("dark queen: no DQKAssets/ FRAME.TLB; the combat frame not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {NULL, NULL, NULL, NULL};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, NULL));
    uint8_t *bytes = NULL;
    size_t n = 0;
    hlib_library frame;
    CHECK(hlib_read_file("DQKAssets/DISK3/FRAME.TLB", &bytes, &n) == HLIB_OK);
    CHECK(hlib_parse(bytes, n, &frame) == HLIB_OK);
    cok_picture want;
    CHECK(cok_picture_create_vga(&want, game.screen.units, 200, 1, NULL) == COK_PICTURE_OK);
    cok_vga_fill(&game.screen, 0, 0, 320, 200, 0x00);
    cok_adventure_screen(&game, COK_SCREEN_COMBAT);
    cok_vga_fill(&want, 0, 0, 320, 200, 0x00);
    cok_vga_fill(&want, 8 * 23, 8, 8 * 16, 8 * 21, 0x17);
    for (unsigned id = 1; id <= 3; ++id)
        CHECK(cok_vga_draw_record(&want, &frame, id, 0, 0, NULL, NULL));
    CHECK(cok_vga_draw_record(&want, &frame, 5, 0, 0, NULL, NULL));
    const cok_vga_clip bottom = {186, 0, 200, 320};
    CHECK(cok_vga_draw_record(&want, &frame, 4, 0, 0, &bottom, NULL));
    CHECK(cok_vga_draw_record(&want, &frame, 6, 0, 0, NULL, NULL));
    CHECK(memcmp(want.pixels, game.screen.pixels, 320 * 200) == 0);
    cok_picture_free(&want);
    free(bytes);
    cok_adventure_close(&game);
}

/* Whether any pixel of cells x1-x2 in row (8 by 8 pixels a cell) is colour. */
static bool row_has(const cok_adventure *game, int x1, int x2, int row, uint8_t colour)
{
    for (int y = 8 * row; y < 8 * row + 8; ++y)
        for (int x = 8 * x1; x < 8 * (x2 + 1); ++x)
            if (game->screen.pixels[y * 320 + x] == colour) return true;
    return false;
}

/* Whether any pixel of cells 23-38 in row differs from the window's grey. */
static bool ink_row(const cok_adventure *game, int row)
{
    for (int y = 8 * row; y < 8 * row + 8; ++y)
        for (int x = 8 * 23; x < 8 * 39; ++x)
            if (game->screen.pixels[y * 320 + x] != 0x17) return true;
    return false;
}

/* The time the text's delay waited (hooks.delay): the weapon's name is printed without it. */
static unsigned waited_ms;

static void count_delay(cok_adventure *game, unsigned ms, void *context)
{
    (void)game;
    (void)context;
    waited_ms += ms;
}

/* 1a62:0311's character delay (1df9:052a: random(1000) through pass, 3 ms times the speed) while
 * DS:ae65 (the text's delay state) is set: the start sets it, and the battle's setup clears it
 * (59c7:1de2, arena_tiles). PRINT and JOURNAL set and clear it around their text (6c70:1d02-1d84,
 * 32fc-3323): dqk_ecl's speed blocks check that against the original. Skipped without DQKAssets/. */
static void test_text_delay_state(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the text's delay state not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    hooks.delay = count_delay;
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, &hooks));
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 4); /* 12 ms a character */
    game.vm.seed = 12345;
    uint32_t want = 12345;
    for (int i = 0; i < 5; ++i) cok_tp_random(&want, 1000);
    waited_ms = 0;
    CHECK(queen_print_window(&game, "HELLO", 1, 0x11, 0x26, 0x16, 7, true));
    CHECK(game.vm.seed == want && waited_ms == 5 * 12);
    /* The battle's setup clears the state: no delay, no draw. */
    CHECK(cok_adventure_drawing(&game)->arena_tiles(&game, false, 4));
    want = game.vm.seed;
    waited_ms = 0;
    CHECK(queen_print_window(&game, "HELLO", 1, 0x11, 0x26, 0x16, 7, true));
    CHECK(game.vm.seed == want && waited_ms == 0);
    cok_adventure_close(&game);
}

/* The side panel (dark_queen.c's combat_panel, cok_arena_panel's hook, 177e:085f): cells 23-38 by
 * 1-21 cleared to the window's grey, the name on row 1, "Hitpoints" and "AC" on rows 3 and 5,
 * the hit points in light cyan below the most (colour 0x0b), the armour class "-2" at 62, the
 * readied weapon's name on row 7 (at once, no delay), the casting line two rows below its last
 * row (row 9 for CINDER's one-line name, row 7 with none), and nothing else in the panel.
 * Skipped without DQKAssets/. */
static void test_combat_panel(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the side panel not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    hooks.delay = count_delay;
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, &hooks));
    cok_ecl_set_var(&game.vm, COK_VAR_SPEED, 2); /* the text's delay, 6 ms a character if slow */
    /* The battle's setup clears the text's delay state (59c7:1de2, arena_tiles): the weapon's
     * name is then printed at once. */
    CHECK(cok_adventure_drawing(&game)->arena_tiles(&game, false, 4));
    const cok_character_layout *L = R->character;
    cok_character *c = dqk_member(&game, "'CINDER'");
    CHECK(cok_party_add(&game.party, R, c));
    c->combat = calloc(1, sizeof *c->combat);
    CHECK(c->combat != NULL);
    uint8_t *r = c->record;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_HOSTILE, 0);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, 10);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 7);
    cok_field_set8(L, r, COK_FIELD_AC, 62);
    game.vm.mode = 5;
    memset(game.screen.pixels, 0x00, 320 * 200);
    game.combat.panel = true;
    CHECK(cok_arena_panel(&game, c) && !game.combat.panel);
    /* CINDER's readied weapon is on row 7 (its name, grey), the status line is not due. */
    CHECK(ink_row(&game, 1) && ink_row(&game, 3) && ink_row(&game, 5) && ink_row(&game, 7));
    CHECK(!ink_row(&game, 2) && !ink_row(&game, 4) && !ink_row(&game, 6));
    CHECK(!ink_row(&game, 8) && !ink_row(&game, 21));
    CHECK(row_has(&game, 23, 31, 3, 0x07) && !row_has(&game, 23, 38, 3, 0x0a));
    CHECK(row_has(&game, 33, 35, 3, 0x0b));
    CHECK(row_has(&game, 23, 24, 5, 0x07) && row_has(&game, 26, 27, 5, 0x07));
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 10);
    game.combat.panel = true;
    CHECK(cok_arena_panel(&game, c));
    CHECK(!row_has(&game, 33, 35, 3, 0x0b) && row_has(&game, 33, 34, 3, 0x07));
    /* A combatant who casts: "(Casting)" on row 9, two below CINDER's one-line weapon name's
     * row 7, in light cyan. */
    c->combat->spell = 3;
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 7);
    memset(game.screen.pixels, 0x00, 320 * 200);
    game.combat.panel = true;
    CHECK(cok_arena_panel(&game, c) && row_has(&game, 23, 38, 9, 0x0b));
    CHECK(!row_has(&game, 23, 38, 7, 0x0b) && !ink_row(&game, 8));
    /* With no readied weapon (slot 0 of the battle's items cleared) the line is on row 7. */
    size_t slot = c->slots[0];
    c->slots[0] = 0;
    memset(game.screen.pixels, 0x00, 320 * 200);
    game.combat.panel = true;
    CHECK(cok_arena_panel(&game, c) && row_has(&game, 23, 38, 7, 0x0b));
    CHECK(!ink_row(&game, 9) && !ink_row(&game, 8));
    c->slots[0] = slot;
    c->combat->spell = 0;
    /* A readied weapon's name (CINDER's, slot 0) is drawn on row 7 from column 23 in grey
     * (177e:0311), at once (no delay), and with no status nothing else is drawn on row 7. */
    CHECK(c->slots[0] != 0);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    memset(game.screen.pixels, 0x00, 320 * 200);
    game.combat.panel = true;
    waited_ms = 0;
    CHECK(cok_arena_panel(&game, c) && ink_row(&game, 7) && row_has(&game, 23, 38, 7, 0x07));
    CHECK(waited_ms == 0);
    cok_adventure_close(&game);
}

/* The command menu (dqk 5045:08cf's 0cd7 and 1595) and its first routines, through
 * queen_commands with a keyboard queue (script). CINDER is the one combatant. */
typedef struct {
    const char *keys;
    size_t at;
    int menus;          /* the "menu" lines logged (one per build) */
    char menu[64];      /* the last one */
    char all[512];      /* every "menu" line, each ended with ';' */
    char messages[256]; /* the messages logged, each ended with ';' */
    char codes[64];     /* the codes logged ("code: 0x87" lines), each ended with ';' */
    char whos[64];      /* the names logged by WHO ("who" lines), each ended with ';' */
    char rows[1024];    /* the list's rows logged ("item", "heading"), each ended with ';' (all nine levels: 40 rows) */
    char prints[512];   /* the texts said (the "print" lines), each ended with ';' */
    char sounds[64];    /* the sounds (the "sound" lines), each ended with ';' */
    bool pending;       /* a key waits while keys are left (the computer's keys' test only) */
    bool once;          /* a key read clears pending: the next waits only once the test sets it */
    void (*look)(void); /* a test's look at the game at each key read (NULL: none) */
    size_t wait_at;     /* when not 0, a key waits only while this one is the next (part 45a's question) */
    int flushes;        /* the keyboard's flushes */
    int delays;         /* the delays waited (hooks.delay) */
    unsigned delay_ms;  /* the first one's ms */
    uint32_t delay_seed; /* RandSeed when the first one began */
} menu_script;

static menu_script script;
static cok_adventure menu_game;
static bool menu_is_open;
static cok_character *menu_c;
static cok_character dummy_turn; /* a turn list entry that is not CINDER */

static void menu_close(void)
{
    if (menu_is_open) cok_adventure_close(&menu_game);
    menu_is_open = false;
}

/* The pixel a '\x01' key clicks at (the mouse's pointer, read with the click). */
static int16_t click_x, click_y;

/* The keys: each character is a key, '~' the extended key's 0 (its scan code follows), '\x01' a
 * click at click_x, click_y. A key read clears the pointer's click, as adventure.c's read does. */
static int menu_keys(void *context)
{
    menu_script *s = context;
    if (s->look != NULL) s->look();
    if (s->keys[s->at] == '\0') return -1;
    char c = s->keys[s->at++];
    menu_game.pointer.clicked = c == '\x01';
    if (s->once) s->pending = false;
    if (c == '\x01') {
        menu_game.pointer.x = click_x;
        menu_game.pointer.y = click_y;
        return 0;
    }
    return c == '~' ? 0 : (unsigned char)c;
}

static bool menu_pending(cok_adventure *game, void *context)
{
    (void)game;
    menu_script *s = context;
    if (s->wait_at != 0) return s->pending && s->at == s->wait_at;
    return s->pending && s->keys[s->at] != '\0';
}

static void menu_flush(cok_adventure *game, void *context)
{
    (void)game;
    ((menu_script *)context)->flushes++;
}

/* A test's look at the screen at each delay (NULL: none). */
static void (*delay_probe)(void);

static void menu_delay(cok_adventure *game, unsigned ms, void *context)
{
    menu_script *s = context;
    if (delay_probe != NULL) delay_probe();
    if (s->delays++ == 0) {
        s->delay_ms = ms;
        s->delay_seed = game->vm.seed;
    }
}

static void menu_log(cok_adventure *game, const char *kind, const char *text, void *context)
{
    (void)game;
    menu_script *s = context;
    if (strcmp(kind, "menu") == 0) {
        ++s->menus;
        snprintf(s->menu, sizeof s->menu, "%s", text);
        size_t used = strlen(s->all);
        snprintf(s->all + used, sizeof s->all - used, "%s;", text);
    } else if (strcmp(kind, "message") == 0) {
        size_t used = strlen(s->messages);
        snprintf(s->messages + used, sizeof s->messages - used, "%s;", text);
    } else if (strcmp(kind, "print") == 0) {
        size_t used = strlen(s->prints);
        snprintf(s->prints + used, sizeof s->prints - used, "%s;", text);
    } else if (strcmp(kind, "sound") == 0) {
        size_t used = strlen(s->sounds);
        snprintf(s->sounds + used, sizeof s->sounds - used, "%s;", text);
    } else if (strcmp(kind, "code") == 0) {
        size_t used = strlen(s->codes);
        snprintf(s->codes + used, sizeof s->codes - used, "%s;", text);
    } else if (strcmp(kind, "who") == 0) {
        size_t used = strlen(s->whos);
        snprintf(s->whos + used, sizeof s->whos - used, "%s;", text);
    } else if (strcmp(kind, "item") == 0 || strcmp(kind, "heading") == 0) {
        size_t used = strlen(s->rows);
        snprintf(s->rows + used, sizeof s->rows - used, "%s;", text);
    }
}

/* Opens Dark Queen's game with CINDER at (5, 5) as combatant 1 (the list's count is 1, as the round
 * tests set it), her turn to act with initiative 5, no items, no spells, no class levels, no weapon,
 * not dying: the menu's defaults (Aim, Guard, Quick, Delay, View, Speed, End). The keys are set by
 * menu_keys(script.keys). */
static void menu_open(void)
{
    static cok_rules rules;
    rules = *R;
    rules.fight.cloud_tile = 0x1e;
    menu_close();
    cok_keyboard keys = {menu_keys, &script, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    hooks.log = menu_log;
    hooks.context = &script;
    hooks.key_pending = menu_pending;
    hooks.flush = menu_flush;
    hooks.delay = menu_delay;
    CHECK(cok_adventure_open(&menu_game, &rules, "DQKAssets", &keys, &hooks));
    menu_is_open = true;
    const cok_character_layout *L = R->character;
    menu_c = dqk_member(&menu_game, "'CINDER'");
    CHECK(cok_party_add(&menu_game.party, R, menu_c));
    menu_c->combat = calloc(1, sizeof *menu_c->combat);
    CHECK(menu_c->combat != NULL);
    uint8_t *r = menu_c->record;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_HOSTILE, 0);
    cok_field_set8(L, r, COK_FIELD_COMPUTER, 0);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_field_set8(L, r, COK_FIELD_ITEM_COUNT, 0);
    cok_field_set8(L, r, COK_FIELD_RACE, 0);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 0, 0);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 3, 0);
    size_t at = cok_field_offset(L, COK_FIELD_MEMORIZED);
    memset(r + at, 0, 0x89);
    menu_c->slots[0] = 0;
    cok_combat *k = &menu_game.combat;
    memset(k->cells, COK_COMBAT_FLOOR, sizeof k->cells);
    k->count = 1; /* combatant 0 is no one's (cok_combat_index counts from 1) */
    place(&menu_game, menu_c, 5, 5);
    menu_game.vm.seed = 1;
    CHECK(cok_combat_round_start(&menu_game, menu_c));
    menu_c->combat->initiative = 5;
    menu_game.undead = 1;
    menu_c->combat->turns = 0;
    menu_c->combat->may_cast = 0;
    menu_c->combat->forced = 0;
    menu_c->combat->guarding = 0;
    script.menus = 0;
    script.menu[0] = '\0';
    script.all[0] = '\0';
    script.messages[0] = '\0';
    script.prints[0] = '\0';
    script.codes[0] = '\0';
    script.delays = 0;
}

/* Runs queen_commands on CINDER with keys and pressed (command.c's: a scan code the first read
 * gives, 0 for none), from a fresh menu's state (the keys' queue reset). */
static bool menu_run_pressed(const char *keys, uint8_t pressed)
{
    script.keys = keys;
    script.at = 0;
    script.menus = 0;
    script.menu[0] = '\0';
    script.all[0] = '\0';
    script.messages[0] = '\0';
    script.prints[0] = '\0';
    script.codes[0] = '\0';
    script.delays = 0;
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    return queen_commands(&menu_game, menu_c, pressed);
}

static bool menu_run(const char *keys)
{
    return menu_run_pressed(keys, 0);
}

/* The menu's text when CINDER is as the test set her: queen_commands with no keys (the menu
 * built, shown, and the keys run out at once). */
static void menu_expect(const char *text)
{
    CHECK(menu_run(""));
    if (strcmp(script.menu, text) != 0) {
        fprintf(stderr, "menu \"%s\", expected \"%s\"\n", script.menu, text);
        exit(1);
    }
    CHECK(menu_c->combat->initiative == 5 && menu_game.vm.status == COK_ECL_OK);
}

/* The menu's 13 conditions (0cd7): each item shown or hidden by the record's fields. */
static void test_command_menu_items(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the command menu's items not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    menu_open();
    uint8_t *r = menu_c->record;
    /* The defaults: Guard (no weapon), Quick and Delay, Aim, View, Speed and End. */
    menu_expect("Aim Guard Quick@Delay View Speed End");
    /* Use while the record has items (+0xc9). */
    cok_field_set8(L, r, COK_FIELD_ITEM_COUNT, 1);
    menu_expect("Aim Use Guard Quick@Delay View Speed End");
    cok_field_set8(L, r, COK_FIELD_ITEM_COUNT, 0);
    /* Cast: a memorised byte past the old count (+0x150, below +0xce + 0x4a), with var 2 (the
     * area's magic: COK_VAR_NO_MAGIC) 0 and the round's may-cast set; any of the three not, hides
     * it. */
    size_t at = cok_field_offset(L, COK_FIELD_MEMORIZED);
    r[0x150] = 0x03;
    menu_c->combat->may_cast = 1;
    menu_expect("Aim Cast Guard Quick@Delay View Speed End");
    cok_ecl_set_var(&menu_game.vm, COK_VAR_NO_MAGIC, 1);
    menu_expect("Aim Guard Quick@Delay View Speed End");
    cok_ecl_set_var(&menu_game.vm, COK_VAR_NO_MAGIC, 0);
    menu_c->combat->may_cast = 0;
    menu_expect("Aim Guard Quick@Delay View Speed End");
    menu_c->combat->may_cast = 1;
    r[0x150] = 0x80; /* the low 7 bits only count: this is no spell */
    menu_expect("Aim Guard Quick@Delay View Speed End");
    r[0x150] = 0;
    memset(r + at, 0, 0x89);
    /* Turn: a class's level above 0 (class 0 here, class 3 next), with fewer turns than undead. */
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 0, 1);
    menu_expect("Aim Turn Guard Quick@Delay View Speed End");
    menu_c->combat->turns = 1; /* as many as undead: none */
    menu_expect("Aim Guard Quick@Delay View Speed End");
    menu_c->combat->turns = 0;
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 0, 0xff); /* 177e:2234 reads it unsigned */
    menu_expect("Aim Turn Guard Quick@Delay View Speed End");
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 0, 0);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 3, 3);
    menu_expect("Aim Turn Guard Quick@Delay View Speed End");
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 3, 2); /* class 3 needs above 2 */
    menu_expect("Aim Guard Quick@Delay View Speed End");
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 3, 0);
    /* Yell: a kender (+0x58 5, and +0x59 0 for the word) while no one has yelled. */
    cok_field_set8(L, r, COK_FIELD_RACE, 5);
    menu_expect("Aim Guard Quick@Delay Yell View Speed End");
    r[0x59] = 1;
    menu_expect("Aim Guard Quick@Delay View Speed End");
    r[0x59] = 0;
    uint8_t yelled = 0;
    menu_game.combat.yelled = &yelled;
    menu_expect("Aim Guard Quick@Delay View Speed End");
    menu_game.combat.yelled = NULL;
    cok_field_set8(L, r, COK_FIELD_RACE, 0);
    /* Bandage: a party member dying (status 5, not hostile). */
    cok_field_set8(L, r, COK_FIELD_STATUS, 5);
    menu_expect("Aim Guard Quick@Delay Bandage View Speed End");
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    /* Guard: a bow (missile, not thrown) gives none; a thrown weapon, a sword, one. The type is
     * the readied item's at +0x28 (Dark Queen's item_record.type), not Champions' +0x2e. */
    cok_item_types *types = &menu_game.item_types;
    free(menu_c->items); /* the saved record's items: this one replaces them */
    menu_c->items = calloc(1, COK_ITEM_SIZE);
    CHECK(menu_c->items != NULL);
    menu_c->item_count = 1;
    menu_c->slots[0] = 1;
    uint8_t bow = 5;
    menu_c->items[0][0x28] = bow;
    types->type[bow][12] = 2; /* range above 1: a missile weapon */
    types->type[bow][14] = 0; /* not thrown */
    menu_expect("Aim Quick@Delay View Speed End");
    types->type[bow][14] = 0x14;
    menu_expect("Aim Guard Quick@Delay View Speed End");
    types->type[bow][14] = 0;
    menu_c->items[0][0x2e] = 0x43; /* Champions' field, a hoopak: not read here */
    menu_expect("Aim Quick@Delay View Speed End");
    types->type[bow][12] = 0; /* a sword: not a missile weapon */
    menu_expect("Aim Guard Quick@Delay View Speed End");
    menu_c->items[0][0x2e] = 0;
    menu_close();
}

/* The built text with every item shown, and the split at Quick (the '@'). */
static void test_command_menu_text(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the command menu's text not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    menu_open();
    uint8_t *r = menu_c->record;
    cok_field_set8(L, r, COK_FIELD_ITEM_COUNT, 1);
    menu_c->combat->may_cast = 1;
    r[0x150] = 0x03;
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 0, 1);
    cok_field_set8(L, r, COK_FIELD_RACE, 5);
    cok_field_set8(L, r, COK_FIELD_STATUS, 5);
    menu_expect("Aim Use Cast Turn Guard Quick@Delay Bandage Yell View Speed End");
    menu_close();
}

/* Turn (dqk 08cf's 0x9c7, 52db:1117, 0b29): a cleric with fewer turns than undead turns, the
 * search finds none here (CINDER alone), so "Nothing Happens..." and the turn is over (done, the
 * turn counted, the attack-over flag set); with as many turns as undead the item is not built and
 * T does nothing (the menu again, the turn kept). */
static void test_command_turn(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the command Turn not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    menu_open();
    cok_field_set8_at(L, menu_c->record, COK_FIELD_CLASS_LEVEL, 0, 3);
    menu_game.undead = 1;
    CHECK(menu_run("T") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->combat->turns == 1 && menu_c->combat->initiative == 0 && menu_game.combat.attack_over);
    CHECK(strstr(script.prints, "turns undead...") != NULL);
    CHECK(strcmp(script.messages, "Nothing Happens...;") == 0);
    menu_open();
    cok_field_set8_at(L, menu_c->record, COK_FIELD_CLASS_LEVEL, 0, 3);
    menu_game.undead = 1;
    menu_c->combat->turns = 1; /* as many as undead: Turn is not built */
    CHECK(menu_run("T") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->combat->turns == 1 && menu_c->combat->initiative == 5 && script.prints[0] == '\0');
    CHECK(strcmp(script.menu, "Aim Guard Quick@Delay View Speed End") == 0);
    menu_close();
}

/* End, Guard, Delay and the keys: Escape does nothing, the keys running out end the run with the
 * turn kept. */
static void test_command_menu_keys(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the command menu's keys not checked");
        return;
    }
    menu_open();
    cok_combat_record *cr = menu_c->combat;
    /* Use (part 50b: the Items menu, 86b8:0f41, in the battle): one readied item with no spell (nothing happens), and the keys
     * running out in the menu: the turn is not ended, nothing is used up. */
    uint8_t spellless[COK_ITEM_SIZE] = {0};
    spellless[0x28] = 0x40;
    spellless[0x32] = 1;
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    CHECK(cok_character_insert_item(menu_c, 0, spellless));
    cok_field_set8(R->character, menu_c->record, COK_FIELD_ITEM_COUNT, 1);
    CHECK(menu_run("U") && menu_game.vm.status == COK_ECL_OK && menu_game.vm.abort);
    CHECK(menu_c->item_count == 1 && menu_c->combat->initiative == 5);
    menu_game.vm.abort = false;
    cok_field_set8(R->character, menu_c->record, COK_FIELD_ITEM_COUNT, 0);
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    script.rows[0] = '\0'; /* the Items list's rows, drawn here, are not the next test's */
    /* Escape gives nothing: the menu shown again, then End. */
    menu_game.vm.status = COK_ECL_OK;
    CHECK(menu_run("\x1b" "E") && menu_game.vm.status == COK_ECL_OK);
    CHECK(script.menus == 1 && script.at == 2);
    CHECK(cr->initiative == 0 && cr->movement == 0 && cr->guarding == 0);
    /* Guard: guarding, the message, and one draw (the message's wait). */
    menu_open();
    cr = menu_c->combat;
    uint32_t before = menu_game.vm.seed, drawn = before;
    cok_tp_random(&drawn, 1000);
    CHECK(menu_run("G") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cr->initiative == 0 && cr->guarding == 1);
    CHECK(strcmp(script.messages, "Guarding;") == 0);
    CHECK(menu_game.vm.seed == drawn);
    /* Guard while forced: no guard, no message, and no draw. */
    menu_open();
    cr = menu_c->combat;
    cr->forced = 1;
    before = menu_game.vm.seed;
    CHECK(menu_run("G") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cr->initiative == 0 && cr->guarding == 0 && script.messages[0] == '\0');
    CHECK(menu_game.vm.seed == before);
    /* Delay: initiative 1, the turn list shifted (c to the end), the index put back one. */
    menu_open();
    cr = menu_c->combat;
    before = menu_game.vm.seed;
    menu_game.combat.turn_index = 1;
    menu_game.combat.turn[1] = menu_c;
    menu_game.combat.turn[2] = &dummy_turn;
    menu_game.combat.turn[3] = NULL;
    CHECK(menu_run("D") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cr->initiative == 1 && menu_game.combat.turn[1] == &dummy_turn);
    CHECK(menu_game.combat.turn[2] == menu_c && menu_game.combat.turn_index == 0);
    CHECK(menu_game.vm.seed == before);
    /* No keys: the run ends with the turn kept (initiative 5). */
    menu_open();
    CHECK(menu_run("") && menu_game.vm.status == COK_ECL_OK && menu_c->combat->initiative == 5);
    menu_close();
}

/* queen_combat_menu's mouse areas (dqk 1bdb:1595 15de-1828, scope section 5): with the mouse on, a
 * click in each of the eight areas round the cell at 3, 4 (and 0, 0) gives its code (0x81-0x88), the
 * cell's edges as the rects have them (the cell's own columns above and below it are in no area: the
 * menu waits on, -1); with the mouse off there are none. A first-row button over area 3 gives the
 * button. Space is 0x20 with the mouse on and off: the bar's filter (space = true) stands for the
 * type-7 control at 1810, which 1595 adds to a fresh list with or without the mouse. */
static int combat_bar(bool mouse, int p, int q, size_t count, int split, int16_t x, int16_t y,
                      const char *keys)
{
    static const char *const bar[] = {"Quick", "Speed", "Delay", "Move"};
    menu_open();
    menu_game.mouse.on = mouse;
    click_x = x;
    click_y = y;
    script.keys = keys;
    script.at = 0;
    menu_game.vm.abort = false;
    return queen_combat_menu(&menu_game, "", bar, count, split, p, q, 0);
}

static void battle_map(void);

static void test_combat_menu_areas(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the command menu's mouse areas not checked");
        return;
    }
    static const struct { int16_t x, y; int code; } at_3_4[] = {
        {50, 90, 0x86}, {110, 30, 0x88}, {150, 90, 0x82}, {110, 130, 0x84},
        {50, 40, 0x87}, {150, 40, 0x81}, {150, 150, 0x83}, {50, 150, 0x85},
        {126, 90, 0x82}, /* the cell's last four columns: area 2 */
        {101, 112, 0x84}, /* over area 7's columns: area 3 is first */
    };
    static const struct { int16_t x, y; int code; } at_0_0[] = {
        {4, 20, 0x86}, {20, 2, 0x88}, {100, 20, 0x82}, {10, 100, 0x84},
        {2, 2, 0x87}, {100, 2, 0x81}, {100, 100, 0x83}, {2, 100, 0x85},
    };
    for (size_t i = 0; i < sizeof at_3_4 / sizeof at_3_4[0]; ++i)
        CHECK(combat_bar(true, 3, 4, 0, -1, at_3_4[i].x, at_3_4[i].y, "\x01") == at_3_4[i].code);
    for (size_t i = 0; i < sizeof at_0_0 / sizeof at_0_0[0]; ++i)
        CHECK(combat_bar(true, 0, 0, 0, -1, at_0_0[i].x, at_0_0[i].y, "\x01") == at_0_0[i].code);
    /* No area: the cell (110, 90), the cell's columns above it (110, 78) and below it (110, 105),
     * and the cell at 0, 0 (20, 20): the keys run out, the menu waits on. */
    CHECK(combat_bar(true, 3, 4, 0, -1, 110, 78, "\x01") == -1);
    CHECK(combat_bar(true, 3, 4, 0, -1, 110, 90, "\x01") == -1);
    CHECK(combat_bar(true, 3, 4, 0, -1, 110, 105, "\x01") == -1);
    CHECK(combat_bar(true, 0, 0, 0, -1, 20, 20, "\x01") == -1);
    /* The mouse off: the same clicks give nothing. */
    CHECK(combat_bar(false, 3, 4, 0, -1, 50, 90, "\x01") == -1);
    CHECK(combat_bar(false, 3, 4, 0, -1, 101, 112, "\x01") == -1);
    /* The first row's button "Delay" (cols 100-148, rows 176-188) over area 3 (rows 108-188). */
    CHECK(combat_bar(true, 3, 4, 4, 3, 110, 180, "\x01") == 2);
    CHECK(combat_bar(false, 3, 4, 4, 3, 110, 180, "\x01") == 2);
    /* Space is 0x20 with the mouse on and off (the filter; the control, see combat_bar). */
    CHECK(combat_bar(true, 3, 4, 4, 3, 0, 0, " ") == 0x20);
    CHECK(combat_bar(false, 3, 4, 4, 3, 0, 0, " ") == 0x20);
    /* queen_commands passes the combatant's cell: CINDER at 5, 5 (her cell 3, 3 on the view, the view
     * at 2, 2), so a click at 90, 20 is area 1 (code 0x88: Move, up) with the mouse on. She steps to
     * 5, 4 and the Move menu waits on (the keys run out: the turn kept). Her cell at 0, 0 would have
     * no area there, and the run would wait on (the mouse off gives nothing). */
    menu_open();
    battle_map();
    menu_game.mouse.on = true;
    cok_combat *k = &menu_game.combat;
    k->view_x = 2;
    k->view_y = 2;
    click_x = 90;
    click_y = 20;
    CHECK(menu_run("\x01") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.codes, "0x88;") == 0);
    CHECK(cok_combat_x(k, menu_c->record) == 5 && cok_combat_y(k, menu_c->record) == 4);
    CHECK(menu_c->combat->initiative == 5);
    /* 20, 90 is area 0 (code 0x86, left) for the cell at 3, 3: from 5, 5 she steps to 4, 5. */
    menu_open();
    battle_map();
    menu_game.mouse.on = true;
    k->view_x = 2;
    k->view_y = 2;
    click_x = 20;
    click_y = 90;
    CHECK(menu_run("\x01") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.codes, "0x86;") == 0);
    CHECK(cok_combat_x(k, menu_c->record) == 4 && cok_combat_y(k, menu_c->record) == 5);
    menu_open();
    menu_game.mouse.on = false;
    CHECK(menu_run("\x01") && menu_game.vm.status == COK_ECL_OK);
    menu_close();
}

/* Move (dqk 5045:1099, 15a3, 2aef) from the command menu, through queen_commands: "~M" (Right,
 * 0x82) takes one step; the Move menu's Undo ("U") and Escape put her back, its Done ("D") keeps the
 * step and shows the command menu again. A cost above the movement says "can't go there", and Done
 * under 2 movement leaves 0. A combatant in the cell is melee by the step: the ally question first
 * for one on her side (No: no attack; Yes: var 0x36 set, the attack), a foe attacked; a missile
 * weapon not thrown is "Not with that weapon". A wall in the cell asks "flee ? ". An enemy beside
 * the square left takes its attack of opportunity before the step; a step onto a cloud's square
 * (0x1d) stops at the unported square test; a helpless mover's turn ends after its step. The keys
 * running out at the Move menu end the run with the turn kept. The Move menu's prompt is drawn by
 * queen_combat_menu (dark_queen.c), not checked here: no test reads its text, and the DOSBox move
 * flow compares no Move-menu screen (only the mouse flow's "MOVE LEFT = 10" is compared). */
/* The foes the move test makes (WALKERKE's record, a foe or an ally by its +0x66): kept to be freed
 * after the test's last menu. */
static cok_character *foes[8];
static size_t foe_count;

static cok_character *foe_of(void)
{
    assert(foe_count < sizeof foes / sizeof foes[0]);
    foes[foe_count] = dqk_member(&menu_game, "WALKERKE");
    return foes[foe_count++];
}

static void test_command_move(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Move not checked");
        return;
    }
    cok_combat *k = &menu_game.combat;
    cok_combat_record *cr;
    const uint8_t floor_cost = cok_combat_terrain(R, COK_COMBAT_FLOOR).cost;
    /* Right and Done: one square right (floor, right is even: twice its cost), the command menu
     * again (two builds). */
    menu_open();
    battle_map();
    cr = menu_c->combat;
    uint8_t m0 = cr->movement, f0 = cr->facing;
    CHECK(menu_run("~MD") && menu_game.vm.status == COK_ECL_OK);
    CHECK(script.menus == 2);
    CHECK(cok_combat_x(k, menu_c->record) == 6 && cok_combat_y(k, menu_c->record) == 5);
    CHECK(cr->movement == (uint8_t)(m0 - 2 * floor_cost) && cr->facing == 2);
    /* Undo puts her back: square, movement and facing as they were. Escape does the same. */
    menu_open();
    battle_map();
    cr = menu_c->combat;
    CHECK(menu_run("~MU") && menu_game.vm.status == COK_ECL_OK && script.menus == 2);
    CHECK(cok_combat_x(k, menu_c->record) == 5 && cok_combat_y(k, menu_c->record) == 5);
    CHECK(cr->movement == m0 && cr->facing == f0);
    menu_open();
    battle_map();
    cr = menu_c->combat;
    CHECK(menu_run("~M\x1b") && menu_game.vm.status == COK_ECL_OK && script.menus == 2);
    CHECK(cok_combat_x(k, menu_c->record) == 5 && cok_combat_y(k, menu_c->record) == 5);
    CHECK(cr->movement == m0 && cr->facing == f0);
    menu_open();
    battle_map();
    cr = menu_c->combat;
    CHECK(menu_run("~ID") && menu_game.vm.status == COK_ECL_OK && script.menus == 2);
    CHECK(cok_combat_x(k, menu_c->record) == 6 && cok_combat_y(k, menu_c->record) == 4);
    CHECK(cr->movement == (uint8_t)(m0 - 3 * floor_cost) && cr->facing == 1);
    /* The gate: with two floor squares of movement, a diagonal (three) says "can't go there" and
     * a straight step (two) is taken, leaving none. */
    menu_open();
    battle_map();
    menu_c->combat->movement = (uint8_t)(2 * floor_cost);
    CHECK(menu_run("~ID") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.messages, "can't go there;") == 0 && cok_combat_x(k, menu_c->record) == 5);
    menu_open();
    battle_map();
    menu_c->combat->movement = (uint8_t)(2 * floor_cost);
    CHECK(menu_run("~MD") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cok_combat_x(k, menu_c->record) == 6 && menu_c->combat->movement == 0);
    menu_open();
    battle_map();
    cr = menu_c->combat;
    CHECK(cok_character_add_effect(menu_c, 0xd5, 0, 0, false) != NULL);
    CHECK(menu_run("~MU") && menu_game.vm.status == COK_ECL_OK && script.menus == 2);
    CHECK(cok_combat_x(k, menu_c->record) == 5 && cr->facing == 2);
    /* A cost above the movement: "can't go there" (one message, one wait), no step, and Done with
     * under 2 movement leaves 0. */
    menu_open();
    battle_map();
    cr = menu_c->combat;
    cr->movement = 1;
    CHECK(menu_run("~MD") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.messages, "can't go there;") == 0 && script.delays == 1);
    CHECK(cok_combat_x(k, menu_c->record) == 5 && cr->movement == 0);
    /* A wall (terrain 0) to her right: "flee ? ", No keeps the turn (the Move menu again), Yes
     * flees (the turn ends: no more menu). */
    menu_open();
    battle_map();
    k->cells[5][6] = 0;
    CHECK(menu_run("~MN") && menu_game.vm.status == COK_ECL_OK && script.menus == 1);
    CHECK(cok_combat_x(k, menu_c->record) == 5 && menu_c->combat->initiative == 5);
    menu_open();
    battle_map();
    k->cells[5][6] = 0;
    CHECK(menu_run("~MY") && menu_game.vm.status == COK_ECL_OK && script.menus == 1);
    /* She fled (52db:0e26: no enemy, so away) and her turn ended: not the Move menu's keys out. */
    CHECK(cok_field_u8(R->character, menu_c->record, COK_FIELD_ACTIVE) == 0 &&
          menu_c->combat->initiative == 0 && !menu_game.vm.abort);
    /* A foe (+0x66 1) in the square to her right: melee by the step. The attack runs (the seed
     * moves), the target kept, and the turn goes on with the Move menu. */
    menu_open();
    battle_map();
    cok_character *foe = foe_of();
    foe->combat = calloc(1, sizeof *foe->combat);
    CHECK(foe->combat != NULL);
    cok_field_set8(R->character, foe->record, COK_FIELD_HOSTILE, 1);
    place(&menu_game, foe, 6, 5);
    CHECK(queen_added_icons(&menu_game, foe->record)); /* the foe's body icon (its slot) */
    uint32_t seed = menu_game.vm.seed;
    CHECK(menu_run("~M") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->combat->target == foe->record && menu_game.vm.seed != seed);
    CHECK(cok_combat_x(k, menu_c->record) == 5 && cok_combat_y(k, menu_c->record) == 5);
    /* An ally (+0x66 0) on her side: "attack ally? ", No attacks nobody and asks nothing more;
     * Yes sets var 0x36 and attacks. */
    menu_open();
    battle_map();
    foe = foe_of();
    foe->combat = calloc(1, sizeof *foe->combat);
    cok_field_set8(R->character, foe->record, COK_FIELD_HOSTILE, 0);
    place(&menu_game, foe, 6, 5);
    CHECK(queen_added_icons(&menu_game, foe->record)); /* the foe's body icon (its slot) */
    seed = menu_game.vm.seed;
    CHECK(menu_run("~MN") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->combat->target == NULL && menu_game.vm.seed == seed);
    CHECK(cok_ecl_var(&menu_game.vm, COK_VAR_FLED) == 0);
    menu_open();
    battle_map();
    foe = foe_of();
    foe->combat = calloc(1, sizeof *foe->combat);
    cok_field_set8(R->character, foe->record, COK_FIELD_HOSTILE, 0);
    place(&menu_game, foe, 6, 5);
    CHECK(queen_added_icons(&menu_game, foe->record)); /* the foe's body icon (its slot) */
    k->sides[0] = k->sides[1] = 0xee;
    CHECK(menu_run("~MY") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cok_ecl_var(&menu_game.vm, COK_VAR_FLED) == 1 && menu_c->combat->target == foe->record);
    CHECK(k->sides[0] != 0xee && k->sides[1] != 0xee); /* 51c2:0920: the sides counted */
    /* queen_attack_ally itself (no keys: a question asked would be a no): the computer's record
     * goes without asking; and the sides are words (51c2:08fd): one with +0x67 set is no ally. */
    script.keys = "";
    script.at = 0;
    menu_game.vm.abort = false;
    bool go = false;
    cok_field_set8(R->character, menu_c->record, COK_FIELD_COMPUTER, 1);
    CHECK(queen_attack_ally(&menu_game, menu_c, foe, &go) && go);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_COMPUTER, 0);
    menu_game.vm.abort = false;
    CHECK(queen_attack_ally(&menu_game, menu_c, foe, &go) && !go);
    menu_game.vm.abort = false;
    foe->record[cok_field_offset(R->character, COK_FIELD_HOSTILE) + 1] = 1;
    CHECK(queen_attack_ally(&menu_game, menu_c, foe, &go) && go);
    foe->record[cok_field_offset(R->character, COK_FIELD_HOSTILE) + 1] = 0;
    /* A missile weapon not thrown (a bow, as the Guard test's): "Not with that weapon" and no
     * attack; with var 0x3c (underwater) set, "Can't use that underwater" first. */
    menu_open();
    battle_map();
    cok_item_types *types = &menu_game.item_types;
    free(menu_c->items);
    menu_c->items = calloc(1, COK_ITEM_SIZE);
    CHECK(menu_c->items != NULL);
    menu_c->item_count = 1;
    menu_c->slots[0] = 1;
    uint8_t bow = 5;
    menu_c->items[0][0x28] = bow;
    types->type[bow][12] = 2;
    types->type[bow][14] = 0;
    foe = foe_of();
    foe->combat = calloc(1, sizeof *foe->combat);
    cok_field_set8(R->character, foe->record, COK_FIELD_HOSTILE, 1);
    place(&menu_game, foe, 6, 5);
    CHECK(queen_added_icons(&menu_game, foe->record)); /* the foe's body icon (its slot) */
    CHECK(menu_run("~M") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.messages, "Not with that weapon;") == 0 && menu_c->combat->target == NULL);
    menu_open();
    battle_map();
    types = &menu_game.item_types;
    free(menu_c->items);
    menu_c->items = calloc(1, COK_ITEM_SIZE);
    menu_c->item_count = 1;
    menu_c->slots[0] = 1;
    menu_c->items[0][0x28] = bow;
    types->type[bow][12] = 2;
    types->type[bow][14] = 0;
    foe = foe_of();
    foe->combat = calloc(1, sizeof *foe->combat);
    cok_field_set8(R->character, foe->record, COK_FIELD_HOSTILE, 1);
    place(&menu_game, foe, 6, 5);
    CHECK(queen_added_icons(&menu_game, foe->record)); /* the foe's body icon (its slot) */
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 1);
    CHECK(menu_run("~M") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.messages, "Can't use that underwater;Not with that weapon;") == 0);
    /* An enemy beside the square she leaves (4, 5) and none beside the square she steps to (6, 5):
     * its attack of opportunity (attack_slot set) runs before the step, which is then taken. */
    menu_open();
    battle_map();
    foe = foe_of();
    foe->combat = calloc(1, sizeof *foe->combat);
    CHECK(foe->combat != NULL);
    cok_field_set8(R->character, foe->record, COK_FIELD_HOSTILE, 1);
    place(&menu_game, foe, 4, 5);
    CHECK(queen_added_icons(&menu_game, foe->record)); /* the foe's body icon (its slot) */
    CHECK(menu_run("~M") && menu_game.vm.status == COK_ECL_OK);
    CHECK(foe->combat->attack_slot != 0 && cok_combat_x(k, menu_c->record) == 6);
    /* A step onto a cloud's square (terrain 0x1d): the step is taken, then the square's stinking branch (148f:12ab, part 39e: a
     * save, the cough or the nausea) and the command menu again, where the keys run out. */
    menu_open();
    battle_map();
    k->cells[5][6] = 0x1d;
    CHECK(menu_run("~MD") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cok_combat_x(k, menu_c->record) == 6);
    CHECK(cok_character_find_effect(menu_c, 0x1e) != NULL || cok_character_find_effect(menu_c, 0x1f) != NULL);
    /* A helpless mover (its effect, which ends the turn when it is put on, so the movement and
     * initiative are set back after it): the step is taken, then the turn ends (one menu, the Move
     * menu not shown again; initiative 0). */
    menu_open();
    battle_map();
    cr = menu_c->combat;
    uint8_t movement_before = cr->movement;
    CHECK(cok_character_add_effect(menu_c, cok_data_u8_at(R->data, COK_DATA_HELPLESS, 0), 0, 0, false) !=
          NULL);
    CHECK(cok_combat_helpless(menu_c, R));
    cr->movement = movement_before;
    cr->initiative = 5;
    CHECK(menu_run("~MD") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cok_combat_x(k, menu_c->record) == 6 && cr->initiative == 0 && script.menus == 1);
    /* No movement: the cost check refuses the step (every terrain's cost is 2 or more), so no step. */
    menu_open();
    battle_map();
    menu_c->combat->movement = 0;
    CHECK(menu_run("~MD") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.messages, "can't go there;") == 0 && cok_combat_x(k, menu_c->record) == 5);
    menu_close();
    for (size_t i = 0; i < foe_count; ++i) {
        cok_character_free(foes[i]);
        free(foes[i]);
    }
    foe_count = 0;
}

/* Aim (dqk 52db:37dd, 36c6, 3465, 2b60; queen_aim.c) from the command menu, through queen_commands:
 * the targets are self, then the enemies she can attack within sight (a party member is not listed);
 * Next and Prev step through them, a step passing the party's side while an enemy is listed, and
 * wrap; the target she kept (combat record +0x0b) is the one shown first. Each menu shows "Next Prev
 * Manual Target Center Exit" with Target only where the range reaches the one shown (the readied
 * weapon's range, 1 for none) and it is not self; a missile weapon needs ammunition (a thrown one, or
 * none beside her). Target when attacking is the strike (52db:2d46); Manual is test_command_aim_manual's;
 * Escape and Exit leave the menu
 * (the command menu again); Center centres and shows the menu again. The range line is drawn on row
 * 23 (1a62:01d0). Skipped without DQKAssets/. */

/* Whether the view's corner is the one Center gives for the cell x, y (cok_arena_centre, margin 0). */
static bool centred_on(int x, int y)
{
    cok_combat *k = &menu_game.combat;
    return k->view_x == x - 3 && k->view_y == y - 3;
}

/* Whether a pixel of colour lies in columns x0 to x1 and rows y0 to y1 (ends excluded). */
static bool pixel_in(int x0, int y0, int x1, int y1, uint8_t colour)
{
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (menu_game.screen.pixels[y * 320 + x] == colour) return true;
    return false;
}

/* A foe (+0x66 1) or an ally (0) at x, y, in the party's records after the members (monsters are
 * there, as member_of finds them); its record is kept in foes until aim_open. */
static cok_character *aim_foe(int8_t x, int8_t y, uint8_t hostile)
{
    cok_character *foe = foe_of();
    foe->combat = calloc(1, sizeof *foe->combat);
    CHECK(foe->combat != NULL);
    CHECK(cok_party_add(&menu_game.party, R, foe));
    cok_field_set8(R->character, foe->record, COK_FIELD_HOSTILE, hostile);
    place(&menu_game, foe, x, y);
    CHECK(queen_added_icons(&menu_game, foe->record));
    return foe;
}

/* The menu's battle, fresh: the last one closed (its party's records, the foes among them, freed by
 * the close), CINDER at 5, 5 in the battle. */
static void aim_open(void)
{
    menu_close();
    foe_count = 0;
    menu_open();
    battle_map();
    menu_game.combat.show_actions = true; /* the arena's turns centre the view (cok_arena_turn) */
}

/* CINDER's readied weapon: an item whose type 0 has range and flags (its type's bytes 12 and 14),
 * held in her slot 0. */
static void aim_weapon(uint8_t range, uint8_t flags)
{
    cok_item_types *types = &menu_game.item_types;
    types->type[0][12] = range;
    types->type[0][14] = flags;
    free(menu_c->items);
    menu_c->items = calloc(1, sizeof *menu_c->items);
    CHECK(menu_c->items != NULL);
    menu_c->items[0][types->record_type_at != 0 ? types->record_type_at : 0x2e] = 0;
    menu_c->item_count = 1;
    menu_c->slots[0] = 1;
}

/* queen_aim with keys (the script's), from CINDER with the arguments given. */
static bool aim_direct(const char *keys, uint8_t range, uint8_t attack, uint8_t empty,
                       uint8_t creatures, bool *done, cok_combat_aimed *res)
{
    script.keys = keys;
    script.at = 0;
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    return queen_aim(&menu_game, menu_c, range, attack, empty, creatures, done, res);
}

static void test_command_aim(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Aim not checked");
        return;
    }
    cok_combat *k = &menu_game.combat;
    /* Self only: "AE" shows the menu without Target, Exit leaves it (the command menu again: three
     * menus) and the view stays. "A" alone leaves the menu waiting, with its range line on row 23:
     * "Aim: range = 0 " from cell 1 at pixel row 178 (1a62:01d0), its grey line on row 177. */
    aim_open();
    int vx = k->view_x, vy = k->view_y;
    CHECK(menu_run("AE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.all, "Next Prev Manual Center Exit;") != NULL);
    CHECK(strstr(script.all, "Target") == NULL && script.menus == 3);
    CHECK(strncmp(script.menu, "Aim ", 4) == 0); /* the command menu again, not Aim's */
    CHECK(k->view_x == vx && k->view_y == vy);
    /* One the setup found no cell for (size 0): no one is listed, herself neither, a foe two squares off or not (the original
     * quits to DOS: 52db:34ae). She is shown, no Target, through Next, Prev and Center, and Exit leaves with her turn kept. */
    for (int near = 0; near < 2; ++near) {
        aim_open();
        if (near) aim_foe(7, 5, 1);
        k->combatant[cok_combat_index(k, menu_c->record)].size = 0;
        CHECK(menu_run("ANPCTE") && menu_game.vm.status == COK_ECL_OK);
        CHECK(strstr(script.all, "Next Prev Manual Center Exit;") != NULL && strstr(script.all, "Target") == NULL);
        CHECK(strncmp(script.menu, "Aim ", 4) == 0 && menu_c->combat->initiative == 5);
    }
    aim_open();
    CHECK(menu_run("A") && menu_game.vm.status == COK_ECL_OK && menu_c->combat->initiative == 5);
    CHECK(pixel_in(8, 178, 128, 186, 15) && pixel_in(8, 177, 128, 178, 0x17));
    /* Two enemies, south (5, 20) and east (20, 5), and an ally to the west (2, 5), not listed.
     * Each step shows the next target (the wrap never shows self; Prev from self goes to the last),
     * which Center then centres: the view's corner is the cell less 3. The runs share one battle:
     * each starts from the command menu and sets no target. */
    aim_open();
    aim_foe(5, 20, 1);
    aim_foe(20, 5, 1);
    aim_foe(2, 5, 0);
    CHECK(menu_run("ANC") && menu_game.vm.status == COK_ECL_OK);
    CHECK(centred_on(20, 5) != centred_on(5, 20));
    bool first_east = centred_on(20, 5);
    CHECK(first_east || centred_on(5, 20));
    CHECK(menu_run("ANNC") && centred_on(first_east ? 5 : 20, first_east ? 20 : 5));
    CHECK(menu_run("ANNNC") && centred_on(first_east ? 20 : 5, first_east ? 5 : 20));
    CHECK(menu_run("ANNPC") && centred_on(first_east ? 20 : 5, first_east ? 5 : 20));
    CHECK(menu_run("APC") && centred_on(first_east ? 5 : 20, first_east ? 20 : 5));
    /* The target she kept (+0x0b) is the one shown at the start: east, centred with C. */
    aim_open();
    cok_character *east = aim_foe(20, 5, 1);
    aim_foe(5, 20, 1);
    menu_c->combat->target = east->record;
    CHECK(menu_run("AC") && centred_on(20, 5));
    /* The keypad's 5 (0x80) is Center too: Aim's menu again, the view on her. */
    aim_open();
    east = aim_foe(20, 5, 1);
    menu_c->combat->target = east->record;
    CHECK(menu_run("A~L") && centred_on(20, 5) && script.menus == 3);
    CHECK(strcmp(script.menu, "Next Prev Manual Center Exit") == 0);
    /* Target: a foe beside her (range 1, distance 1) is listed with it, one three squares off is
     * not, self never is. Target when attacking is the strike (52db:2d46, checked below). */
    aim_open();
    aim_foe(6, 5, 1);
    CHECK(menu_run("AN") && strstr(script.all, "Next Prev Manual Target Center Exit;") != NULL);
    /* Target at a foe beside her, bare-handed (range 1, no missile): the strike (52db:2d46) runs. The
     * book (the foe's hits) and the attack (the seed moves), and the turn ended: Target leaves with
     * no command menu after it. The strike's centre (5837:0846 at the view's own centre, margin 3)
     * never scrolls, so the view is the one Aim's menu left (compared with the same centring made
     * directly: it guards against a centre on another cell); it only redraws that cell. */
    aim_open();
    aim_foe(6, 5, 1);
    CHECK(menu_run("AN") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cok_arena_centre(&menu_game, (int8_t)(k->view_x + 3), (int8_t)(k->view_y + 3), 3, 8));
    int8_t cx = k->view_x, cy = k->view_y;
    aim_open();
    cok_character *beside = aim_foe(6, 5, 1);
    uint32_t seed = menu_game.vm.seed;
    CHECK(menu_run("ANT") && menu_game.vm.status == COK_ECL_OK && script.menus == 3);
    CHECK(beside->combat->hits == 1 && menu_game.vm.seed != seed && menu_c->combat->initiative == 0);
    CHECK(k->view_x == cx && k->view_y == cy && k->cursor == 0);
    /* The target down with attacks left: the attack (52db:18d6) leaves done clear, so Target's
     * not-done path (37dd 3b5e) runs: the cell centred at margin 0 (the view's corner the cell less
     * 3; Aim's turn at margin 3 had not moved the view to it), Target leaves, and the command menu
     * comes again for the attacks left (four menus), her turn not ended. A second foe keeps the
     * battle going; the foe beside her has 1 hit point and armour class 0. */
    aim_open();
    beside = aim_foe(6, 5, 1);
    aim_foe(20, 20, 1);
    cok_field_set8(R->character, beside->record, COK_FIELD_HIT_POINTS, 1);
    cok_field_set8(R->character, beside->record, COK_FIELD_AC, 0);
    cok_field_set8_at(R->character, menu_c->record, COK_FIELD_ATTACKS_LEFT, 1, 10);
    CHECK(menu_run("AN") && !centred_on(6, 5));
    CHECK(menu_run("ANT") && menu_game.vm.status == COK_ECL_OK && script.menus == 4);
    CHECK(strncmp(script.menu, "Aim ", 4) == 0 && beside->combat->hits == 1);
    CHECK(cok_field_u8(R->character, beside->record, COK_FIELD_ACTIVE) == 0);
    uint8_t left = cok_field_u8_at(R->character, menu_c->record, COK_FIELD_ATTACKS_LEFT, 1);
    CHECK(left > 0 && left < 10 && menu_c->combat->initiative != 0);
    CHECK(centred_on(6, 5) && k->cursor == 0);
    aim_open();
    aim_foe(8, 5, 1);
    CHECK(menu_run("AN") && strstr(script.all, "Next Prev Manual Center Exit;") != NULL);
    CHECK(strstr(script.all, "Target") == NULL);
    /* A weapon of range 0 reaches as 1 (37dd's a938: 0 or 0xff is 1). */
    aim_open();
    aim_weapon(0, 0x00);
    aim_foe(6, 5, 1);
    CHECK(menu_run("AN") && strstr(script.all, "Next Prev Manual Target Center Exit;") != NULL);
    aim_open();
    CHECK(menu_run("AT") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.all, "Target") == NULL);
    /* A readied missile weapon of range 3: one that is its own ammunition (flags 0x10, not thrown)
     * reaches the foe three squares off with no foe beside her (Target listed, then its strike),
     * one with no ammunition does not. */
    aim_open();
    aim_weapon(3, 0x10);
    aim_foe(8, 5, 1);
    CHECK(menu_run("AN") && strstr(script.all, "Next Prev Manual Target Center Exit;") != NULL);
    /* The strike's item (52db:2d46): a missile weapon with its own ammunition, not thrown, at three squares
     * is the attack's item, so the weapon is used (its count one less); a thrown one at one square has
     * no item (the attack is bare, the count kept), at three it is the item. */
    aim_open();
    aim_weapon(3, 0x10);
    menu_c->items[0][R->item_record.count] = 3;
    cok_character *three = aim_foe(8, 5, 1);
    CHECK(menu_run("ANT") && menu_game.vm.status == COK_ECL_OK && script.menus == 3);
    CHECK(three->combat->hits == 1 && menu_c->items[0][R->item_record.count] == 2);
    aim_open();
    aim_weapon(3, 0x14);
    menu_c->items[0][R->item_record.count] = 3;
    cok_character *beside_thrown = aim_foe(6, 5, 1);
    CHECK(menu_run("ANT") && beside_thrown->combat->hits == 1 && menu_c->items[0][R->item_record.count] == 3);
    aim_open();
    aim_weapon(3, 0x14);
    menu_c->items[0][R->item_record.count] = 3;
    cok_character *thrown_three = aim_foe(8, 5, 1);
    CHECK(menu_run("ANT") && thrown_three->combat->hits == 1 && menu_c->items[0][R->item_record.count] == 2);
    aim_open();
    aim_weapon(3, 0x00);
    aim_foe(8, 5, 1);
    CHECK(menu_run("AN") && strstr(script.all, "Target") == NULL);
    /* With a foe beside her: a missile weapon with its ammunition (flags 0x0a) but not thrown has no
     * Target (2b60's 51c2:0980), a thrown one (0x14: itself the ammunition) has. */
    aim_open();
    aim_weapon(3, 0x0a);
    aim_foe(6, 5, 1);
    CHECK(menu_run("AN") && strstr(script.all, "Target") == NULL);
    aim_open();
    aim_weapon(3, 0x14);
    aim_foe(6, 5, 1);
    CHECK(menu_run("AN") && strstr(script.all, "Next Prev Manual Target Center Exit;") != NULL);
    /* The party's side is not listed (52db:1030 refuses the attacker's side): an ally kept as the
     * target is not shown first, she is. */
    aim_open();
    cok_character *ally = aim_foe(2, 5, 0);
    aim_foe(20, 5, 1);
    menu_c->combat->target = ally->record;
    CHECK(menu_run("AC") && centred_on(5, 5));
    aim_open();
    CHECK(menu_run("A\x1b") && menu_game.vm.status == COK_ECL_OK && script.menus == 3);
    CHECK(menu_c->combat->initiative == 5 && strncmp(script.menu, "Aim ", 4) == 0);
    aim_open();
    CHECK(menu_run("AC") && menu_game.vm.status == COK_ECL_OK && script.menus == 3);
    CHECK(k->cursor == 0 && strcmp(script.menu, "Next Prev Manual Center Exit") == 0);
    /* queen_aim with a spell's attack (0): with creatures, the foe three squares off is the
     * Target: done, its record and cell, no strike and no stop. */
    aim_open();
    cok_character *foe = aim_foe(8, 5, 1);
    bool done = false;
    cok_combat_aimed res = {NULL, 0, 0};
    CHECK(aim_direct("NT", 4, 0, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(done && res.target == foe->record && res.x == 8 && res.y == 5);
    CHECK(script.menus == 2); /* Target leaves: no menu after it */
    /* Exit when attacking clears the range line (1bdb:03a4): rows 176-185 are FRAME 6's again. */
    aim_open();
    CHECK(aim_direct("E", 0xff, 1, 0, 1, &done, &res) && !done);
    static uint8_t line[10 * 320];
    memcpy(line, menu_game.screen.pixels + 176 * 320, sizeof line);
    queen_range_line_clear(&menu_game);
    CHECK(memcmp(line, menu_game.screen.pixels + 176 * 320, sizeof line) == 0);
    /* The keys running out at the menu: true, nothing picked. */
    aim_open();
    done = false;
    res = (cok_combat_aimed){NULL, 0, 0};
    CHECK(aim_direct("", 1, 1, 0, 1, &done, &res) && !done && res.target == NULL);
    CHECK(menu_game.vm.status == COK_ECL_OK);
    /* The battle's row 23 text (1a62:01d0) on a screen of 0xfe: the grey line on row 177 and the
     * 15 cells from column 8 to 127 on rows 178-185, nothing else. Then 1bdb:03a4 redraws rows
     * 176-185 from FRAME 6, rows 175 and 186 kept. */
    aim_open();
    uint8_t *px = menu_game.screen.pixels;
    memset(px, 0xfe, 320 * 200);
    CHECK(cok_arena_text(&menu_game, 0, 0x17, "Aim: range = 0 ", 7, 0));
    CHECK(menu_game.vm.status == COK_ECL_OK && pixel_in(8, 178, 128, 186, 15));
    for (int y = 175; y < 188; ++y)
        for (int x = 0; x < 320; ++x) {
            bool cell = x >= 8 && x < 128 && y >= 177 && y < 186;
            if ((px[y * 320 + x] != 0xfe) != cell || (y == 177 && cell && px[y * 320 + x] != 0x17)) {
                fprintf(stderr, "row 23's text: pixel %d, %d is %#x\n", x, y, px[y * 320 + x]);
                exit(1);
            }
        }
    queen_range_line_clear(&menu_game);
    for (int x = 0; x < 320; ++x)
        CHECK(px[175 * 320 + x] == 0xfe && px[186 * 320 + x] == 0xfe);
    CHECK(!pixel_in(0, 176, 320, 186, 0xfe));
    aim_open();
    menu_close();
}

/* Aim's Manual (dqk 52db:2e9c, queen_aim.c's manual; part 25): the cursor from the target's cell, stepped by
 * the direction keys (the mouse's map areas: test_command_aim_manual_mouse), Center centres it at
 * margin 0, Target picks (the strike, as Aim's), Exit and Escape leave to Aim. The party's side is picked
 * here (Aim lists none): Target asks "attack ally? " (queen_attack_ally): No leaves the turn kept, Yes attacks.
 * Skipped without DQKAssets/. */
static void test_command_aim_manual(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Aim's Manual not checked");
        return;
    }
    cok_combat *k = &menu_game.combat;
    /* From self: the menu is "Center Exit" (self is invalid with attack 1). Exit leaves to Aim, Exit again
     * to the command menu; the cursor is off and no draw is made (the RandSeed holds). */
    aim_open();
    uint32_t seed = menu_game.vm.seed;
    CHECK(menu_run("AMEE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(script.menus == 5 && strstr(script.all, "Next Prev Manual Center Exit;Center Exit;Next Prev Manual "
                                                  "Center Exit;") != NULL);
    CHECK(strncmp(script.menu, "Aim ", 4) == 0 && k->cursor == 0 && menu_game.vm.seed == seed);
    /* Escape is Exit too: Aim again, then Exit. */
    aim_open();
    CHECK(menu_run("AM\x1b" "E") && menu_game.vm.status == COK_ECL_OK && script.menus == 5);
    CHECK(strncmp(script.menu, "Aim ", 4) == 0);
    /* Right from Manual's menu: the next pass steps the cursor one cell east (6, 5), its menu again, and a
     * second Right to (7, 5). Center there, and the cursor stays on: the keys run out at Manual's menu. */
    aim_open();
    CHECK(menu_run("AM~M~MC") && menu_game.vm.status == COK_ECL_OK && script.menus == 6);
    CHECK(centred_on(7, 5) && k->cursor == 1 && k->cursor_size == 1 && strncmp(script.menu, "Center Exit", 11) == 0);
    /* Each pass centres at margin 3 (5837:0846(x, y, 3, dir)): two Rights scroll the view by four only. */
    aim_open();
    CHECK(menu_run("AM~M~M") && k->view_x == 4 && k->view_y == 0);
    /* The keypad's 5 (0x80) centres there at margin 0 and shows the menu again, the cursor on (3360). */
    aim_open();
    CHECK(menu_run("AM~M~M~L") && centred_on(7, 5) && k->cursor == 1 && strcmp(script.menu, "Center Exit") == 0);
    /* Aim's direction key (Right at the Aim menu): Manual starts with that step (its first pass has none), so
     * the cursor is on (6, 5) at its menu; Center centres there. */
    aim_open();
    CHECK(menu_run("A~MC") && menu_game.vm.status == COK_ECL_OK && script.menus == 4);
    CHECK(centred_on(6, 5) && k->cursor == 1 && strcmp(script.menu, "Center Exit") == 0);
    aim_open();
    CHECK(menu_run("A~MCEE") && menu_game.vm.status == COK_ECL_OK && script.menus == 6);
    CHECK(strncmp(script.menu, "Aim ", 4) == 0 && k->cursor == 0);
    /* A foe beside her (range 1, distance 1) is "Target Center Exit" from its cell; Target strikes it as Aim's
     * does (the turn ended: no command menu after it). Aim's N reaches the foe, then Manual on it. */
    aim_open();
    cok_character *beside = aim_foe(6, 5, 1);
    uint32_t before = menu_game.vm.seed;
    CHECK(menu_run("ANMT") && menu_game.vm.status == COK_ECL_OK && script.menus == 4);
    CHECK(strstr(script.all, "Next Prev Manual Target Center Exit;Target Center Exit;") != NULL);
    CHECK(beside->combat->hits == 1 && menu_game.vm.seed != before && menu_c->combat->initiative == 0);
    /* A thrown missile weapon (flags 0x14) at one square is pickable from Manual with no ammunition held (2e9c's
     * thrown test at one square comes before the ammunition's; Aim's Target offer needs the ammunition, so none
     * is listed there). */
    aim_open();
    aim_weapon(3, 0x1d); /* thrown (0x14); its ammunition is the slot 11 item (0x08, 0x01), none held (round.c) */
    menu_c->slots[11] = 0;
    aim_foe(6, 5, 1);
    CHECK(menu_run("ANM") && menu_game.vm.status == COK_ECL_OK && script.menus == 4);
    CHECK(strstr(script.all, "Target Center Exit;") != NULL && strstr(script.all, "Next Prev Manual Target") == NULL);
    /* Out of range: a foe three squares off has no Target from Manual either. */
    aim_open();
    aim_foe(8, 5, 1);
    CHECK(menu_run("ANM") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.all, "Next Prev Manual Center Exit;Next Prev Manual Center Exit;Center Exit;") != NULL);
    CHECK(strstr(script.all, "Target") == NULL);
    /* A body on a cell (terrain 0x1f, no occupant) is not pickable with attack 1: the cell east of her holds a
     * body of the foe, its occupant gone. Manual's menu there is "Center Exit". */
    aim_open();
    beside = aim_foe(6, 5, 1);
    k->occupant[5][6] = 0;
    k->cells[5][6] = COK_COMBAT_BODY;
    k->body[0] = (cok_combat_body){beside, 6, 5, COK_COMBAT_FLOOR};
    k->bodies = 1;
    CHECK(menu_run("AM~M") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.all, "Target") == NULL && strstr(script.all, "Center Exit;Center Exit;") != NULL);
    k->bodies = 0;
    k->cells[5][6] = COK_COMBAT_FLOOR;
    /* The carry-over (dqk-aim-b's F3): Manual's pick of an ally, Target, asks "attack ally? ". Manual's
     * cursor is on (6, 5) at its menu with "Target Center Exit". No: not done, the turn kept, the command
     * menu again, no attack (the cursor off, the cell centred at margin 0). */
    aim_open();
    cok_character *ally = aim_foe(6, 5, 0);
    CHECK(menu_run("AM~MTN") && menu_game.vm.status == COK_ECL_OK && script.menus == 5);
    CHECK(strstr(script.all, "Target Center Exit;") != NULL && strncmp(script.menu, "Aim ", 4) == 0);
    CHECK(ally->combat->hits == 0 && cok_ecl_var(&menu_game.vm, COK_VAR_FLED) == 0);
    CHECK(k->cursor == 0 && centred_on(6, 5) && menu_c->combat->initiative == 5);
    /* The same by queen_aim: No clears res (NULL, 0, 0) and done. */
    aim_open();
    ally = aim_foe(6, 5, 0);
    bool done = true;
    cok_combat_aimed res = {NULL, 3, 3};
    CHECK(aim_direct("M~MTN", 1, 1, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(!done && res.target == NULL && res.x == 0 && res.y == 0);
    CHECK(ally->combat->hits == 0);
    /* Yes: var 0x36 (FLED) set, the book and the attack run on the ally (hits), and the turn ends. The same
     * by queen_aim: done, res the ally's record and cell. */
    aim_open();
    ally = aim_foe(6, 5, 0);
    CHECK(menu_run("AM~MTY") && menu_game.vm.status == COK_ECL_OK && script.menus == 4);
    CHECK(cok_ecl_var(&menu_game.vm, COK_VAR_FLED) == 1 && ally->combat->hits == 1);
    CHECK(menu_c->combat->initiative == 0);
    aim_open();
    ally = aim_foe(6, 5, 0);
    done = false;
    res = (cok_combat_aimed){NULL, 0, 0};
    CHECK(aim_direct("M~MTY", 1, 1, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(done && res.target == ally->record && res.x == 6 && res.y == 5);
    /* A spell's attack (0, creatures): Manual's Target on the foe east of her picks it with no strike, the
     * cursor off (2e9c's Target), done set and the record and cell returned. */
    aim_open();
    cok_character *foe = aim_foe(6, 5, 1);
    done = false;
    res = (cok_combat_aimed){NULL, 0, 0};
    CHECK(aim_direct("M~MT", 4, 0, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(done && res.target == foe->record && res.x == 6 && res.y == 5 && k->cursor == 0);
    /* The map's edges (2e9c 2f41-2f69: 0..0x31, 0..0x18). A spell's Target picks the cursor's cell, so res is
     * where it stopped: from her own cell at the corner 0x31, 0x18, Right, PgDn and Down stay on it; from 0, 0
     * Home, Up and Left stay there (empty 0: a cell off hers has no Target, the keys run out, done clear). */
    aim_open();
    k->combatant[1].x = 0x31;
    k->combatant[1].y = 0x18;
    CHECK(cok_combat_occupy(k, R));
    done = false;
    res = (cok_combat_aimed){NULL, 0, 0};
    CHECK(aim_direct("M~M~Q~PT", 0xfe, 0, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(done && res.target == menu_c->record && res.x == 0x31 && res.y == 0x18);
    aim_open();
    k->combatant[1].x = 0;
    k->combatant[1].y = 0;
    CHECK(cok_combat_occupy(k, R));
    done = false;
    res = (cok_combat_aimed){NULL, 0, 0};
    CHECK(aim_direct("M~G~H~KT", 0xfe, 0, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(done && res.target == menu_c->record && res.x == 0 && res.y == 0);
    /* Up is 0x88, direction 0 (y - 1); Center leaves no step pending (3360 -> 3444: direction 8): Up, Center, Up
     * reach the foe two cells north. */
    aim_open();
    foe = aim_foe(5, 3, 1);
    done = false;
    res = (cok_combat_aimed){NULL, 0, 0};
    CHECK(aim_direct("M~HC~HT", 0xfe, 0, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(done && res.target == foe->record && res.x == 5 && res.y == 3);
    /* A cell not seen may not be picked, and its occupant is not looked up (2fe8, 3049: valid only from the
     * sight): a foe behind a wall (terrain 1: cost 0xff, block 2) has no Target and no panel (the cells cleared:
     * no "Hitpoints" in grey on row 3); seen, its panel shows. A cell of cost 0xff may not be picked though seen
     * (3126: terrain 0x37, cost 0xff, block 0), with empty set. */
    aim_open();
    k->cells[5][6] = 1;
    aim_foe(7, 5, 1);
    CHECK(aim_direct("M~M~M", 0xfe, 0, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.menu, "Center Exit") == 0 && !pixel_in(184, 24, 312, 32, 7));
    k->cells[5][6] = COK_COMBAT_FLOOR;
    CHECK(aim_direct("M~M~M", 0xfe, 0, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.menu, "Target Center Exit") == 0 && pixel_in(184, 24, 312, 32, 7));
    aim_open();
    k->cells[5][6] = 0x37;
    CHECK(aim_direct("M~M", 0xfe, 0, 1, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.menu, "Center Exit") == 0);
    k->cells[5][6] = COK_COMBAT_FLOOR;
    CHECK(aim_direct("M~M", 0xfe, 0, 1, 1, &done, &res) && strcmp(script.menu, "Target Center Exit") == 0);
    /* A creature with creatures 0 may not be picked (3169), empty or not. */
    aim_open();
    aim_foe(6, 5, 1);
    CHECK(aim_direct("M~M", 0xfe, 0, 1, 0, &done, &res) && strcmp(script.menu, "Center Exit") == 0);
    /* A missile weapon not thrown (31c9-3209): with no ammunition no Target; with it (flags 0x0a) Target, unless
     * an enemy is beside her. */
    aim_open();
    aim_weapon(3, 0x09); /* its ammunition is the slot 11 item, none held */
    menu_c->slots[11] = 0;
    aim_foe(7, 5, 1);
    CHECK(menu_run("AM~M~M") && strcmp(script.menu, "Center Exit") == 0);
    aim_open();
    aim_weapon(3, 0x0a);
    aim_foe(7, 5, 1);
    CHECK(menu_run("AM~M~M") && strcmp(script.menu, "Target Center Exit") == 0);
    aim_open();
    aim_weapon(3, 0x0a);
    aim_foe(7, 5, 1);
    aim_foe(4, 5, 1);
    CHECK(menu_run("AM~M~M") && strcmp(script.menu, "Center Exit") == 0);
    /* A stone body (terrain 0x1e, no occupant) is a body cell as 0x1f is (3073-307d), but only 0x1f's is barred
     * with attack 1 (3198): Target is listed on it. */
    aim_open();
    beside = aim_foe(6, 5, 1);
    k->occupant[5][6] = 0;
    k->cells[5][6] = 0x1e;
    k->body[0] = (cok_combat_body){beside, 6, 5, COK_COMBAT_FLOOR};
    k->bodies = 1;
    CHECK(menu_run("AM~M") && strcmp(script.menu, "Target Center Exit") == 0);
    k->bodies = 0;
    k->cells[5][6] = COK_COMBAT_FLOOR;
    /* After a direction key's Manual, its Exit shows no panel of hers (37dd 3c6c), after the menu's it does
     * (3ad7). Her panel would stop here: inactive, with a status past the panel's table (177e:085f). Aim's
     * target is the foe she kept (+0x0b), whose panel the Aim menu shows. */
    aim_open();
    foe = aim_foe(7, 5, 1);
    menu_c->combat->target = foe->record;
    cok_field_set8(R->character, menu_c->record, COK_FIELD_ACTIVE, 0);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_STATUS, 10);
    CHECK(aim_direct("~ME", 1, 1, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.all, "Next Prev Manual Center Exit;Center Exit;Next Prev Manual Center Exit;") == 0);
    script.all[0] = '\0';
    CHECK(!aim_direct("ME", 1, 1, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(menu_game.error, "dqk 177e:085f") != NULL);
}

/* Manual's bar with the mouse on (dqk 1bdb:1862's map areas, 1bdb:12f1's mode 5 and 52db:40d6's walk; queen_aim.c's
 * manual_walk, dark_queen.c's queen_manual_menu). Her cell is at offset 3, 3 in the view after Manual's first pass
 * (the centre at margin 3), so the 7 by 7 map's cells are read from there. A click gives the cell's cursor as the walk
 * leaves it; Center (margin 0) then centres on the cursor, which is how these tests read the cursor. The view's
 * corner before a click is read after the keys that lead to it. Skipped without DQKAssets/. */

/* The pixel at the middle of a map cell (col, row) of the 7 by 7 shown (cells of 24 pixels from 8, 8). */
static void cell_pixel(int col, int row, int16_t *x, int16_t *y)
{
    *x = (int16_t)(8 + 24 * col + 12);
    *y = (int16_t)(8 + 24 * row + 12);
}

/* Her at 12, 12 with the battle fresh: the view's middle, so the 7 by 7 map is round her (Manual's first pass centres
 * her at margin 3, the view at 9, 9). */
static void aim_centre(void)
{
    aim_open();
    menu_game.combat.combatant[1].x = 12;
    menu_game.combat.combatant[1].y = 12;
    CHECK(cok_combat_occupy(&menu_game.combat, R));
}

/* Aim's Manual from her cell (keys "AM", the mouse on): the view's corner, her cell and the seed it stands at. */
static void manual_at(int *vx, int *vy, int *cx, int *cy, uint32_t *seed)
{
    cok_combat *k = &menu_game.combat;
    aim_centre();
    menu_game.mouse.on = true;
    CHECK(menu_run("AM") && menu_game.vm.status == COK_ECL_OK);
    *vx = k->view_x;
    *vy = k->view_y;
    *cx = cok_combat_x(k, menu_c->record);
    *cy = cok_combat_y(k, menu_c->record);
    *seed = menu_game.vm.seed;
}

/* The view a click at x, y in Manual leaves (her at 12, 12) is the view the keys of its steps leave: 52db:40a7's
 * step is a pass's centre (margin 3, in dir) and step (2f11-2f3e), one key each. No draw either way. */
static void walk_view(int16_t x, int16_t y, const char *keys)
{
    cok_combat *k = &menu_game.combat;
    aim_centre();
    CHECK(menu_run(keys) && menu_game.vm.status == COK_ECL_OK);
    int vx = k->view_x, vy = k->view_y;
    aim_centre();
    menu_game.mouse.on = true;
    click_x = x;
    click_y = y;
    uint32_t seed = menu_game.vm.seed;
    CHECK(menu_run("AM\x01") && menu_game.vm.status == COK_ECL_OK && strcmp(script.menu, "Center Exit") == 0);
    CHECK(k->view_x == vx && k->view_y == vy && menu_game.vm.seed == seed);
}

/* A click on a strip with her at x, y, near the map's edge: Target (a spell's, any cell) then gives the cursor. */
static void strip_edge(int x, int y, int16_t px, int16_t py, int want_x, int want_y)
{
    cok_combat *k = &menu_game.combat;
    aim_open();
    k->combatant[1].x = (int8_t)x;
    k->combatant[1].y = (int8_t)y;
    CHECK(cok_combat_occupy(k, R));
    menu_game.mouse.on = true;
    click_x = px;
    click_y = py;
    bool done = false;
    cok_combat_aimed res = {NULL, 0, 0};
    CHECK(aim_direct("M\x01T", 0xfe, 0, 1, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(done && res.x == want_x && res.y == want_y);
}

static void test_command_aim_manual_mouse(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Aim's Manual with the mouse not checked");
        return;
    }
    cok_combat *k = &menu_game.combat;
    int vx, vy, cx, cy;
    uint32_t seed;
    int16_t px, py;
    /* Keys only: the same menus, log, view and seed with the mouse on as off (the bar's areas are no key). */
    aim_centre();
    menu_game.mouse.on = false;
    CHECK(menu_run("AM~M~MC") && menu_game.vm.status == COK_ECL_OK);
    static char all_off[sizeof script.all], menu_off[sizeof script.menu];
    memcpy(all_off, script.all, sizeof all_off);
    memcpy(menu_off, script.menu, sizeof menu_off);
    int menus_off = script.menus;
    uint32_t seed_off = menu_game.vm.seed;
    int vx_off = k->view_x, vy_off = k->view_y;
    aim_centre();
    menu_game.mouse.on = true;
    CHECK(menu_run("AM~M~MC") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(all_off, script.all) == 0 && strcmp(menu_off, script.menu) == 0 && menus_off == script.menus);
    CHECK(seed_off == menu_game.vm.seed && vx_off == k->view_x && vy_off == k->view_y);
    /* The eight neighbours of her cell and two uneven cells (dx 2, dy 1; dx 1, dy 3): one click each, from the same
     * start. The cursor lands on the cell clicked (Center then centres on it) and no draw is made (the seed holds). */
    static const struct { int dx, dy; } clicks[] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0},
                                                    {-1, 1}, {0, 1}, {1, 1}, {2, 1}, {1, 3}};
    for (size_t i = 0; i < sizeof clicks / sizeof clicks[0]; ++i) {
        manual_at(&vx, &vy, &cx, &cy, &seed);
        int col = cx - vx + clicks[i].dx, row = cy - vy + clicks[i].dy;
        cell_pixel(col, row, &px, &py);
        aim_centre();
        menu_game.mouse.on = true;
        click_x = px;
        click_y = py;
        CHECK(menu_run("AM\x01" "C") && menu_game.vm.status == COK_ECL_OK && menu_game.vm.seed == seed);
        CHECK(centred_on(vx + col, vy + row) && k->cursor == 1 && strncmp(script.menu, "Center Exit", 11) == 0);
    }
    /* The strips (1bdb:1206's areas; the walk's last step is one cell past the old view): left, x = view_x - 1 (y
     * kept); top, y = view_y - 1 (x kept); right, x = view_x + 8; bottom, y = view_y + 8. */
    manual_at(&vx, &vy, &cx, &cy, &seed);
    cell_pixel(3, 3, &px, &py);
    px = 4;
    aim_centre();
    menu_game.mouse.on = true;
    click_x = px;
    click_y = py;
    CHECK(menu_run("AM\x01" "C") && menu_game.vm.status == COK_ECL_OK && centred_on(vx - 1, cy));
    manual_at(&vx, &vy, &cx, &cy, &seed);
    aim_centre();
    menu_game.mouse.on = true;
    click_x = 92;
    click_y = 4;
    CHECK(menu_run("AM\x01" "C") && centred_on(cx, vy - 1));
    manual_at(&vx, &vy, &cx, &cy, &seed);
    aim_centre();
    menu_game.mouse.on = true;
    click_x = 184;
    click_y = 92;
    CHECK(menu_run("AM\x01" "C") && centred_on(vx + 8, cy));
    manual_at(&vx, &vy, &cx, &cy, &seed);
    aim_centre();
    menu_game.mouse.on = true;
    click_x = 92;
    click_y = 184;
    CHECK(menu_run("AM\x01" "C") && centred_on(cx, vy + 8));
    /* The view as after the same steps by keys (her cell is 3, 3 of the view, at pixel 80-104): the eight
     * directions, the two uneven cells (diagonal first), and the four strips. */
    walk_view(92, 68, "AM~H");
    walk_view(116, 68, "AM~I");
    walk_view(116, 92, "AM~M");
    walk_view(116, 116, "AM~Q");
    walk_view(92, 116, "AM~P");
    walk_view(68, 116, "AM~O");
    walk_view(68, 92, "AM~K");
    walk_view(68, 68, "AM~G");
    walk_view(140, 116, "AM~Q~M");
    walk_view(116, 164, "AM~Q~P~P");
    walk_view(4, 92, "AM~K~K~K~K");
    walk_view(92, 4, "AM~H~H~H~H");
    walk_view(184, 92, "AM~M~M~M~M~M");
    walk_view(92, 184, "AM~P~P~P~P~P");
    /* The areas' first and last pixels (1bdb:1895-1941: left 0-7, top 0-7, right 176-191, bottom 176-199). */
    walk_view(0, 8, "AM~K~K~K~K");
    walk_view(7, 175, "AM~K~K~K~K");
    walk_view(8, 0, "AM~H~H~H~H");
    walk_view(175, 7, "AM~H~H~H~H");
    walk_view(176, 8, "AM~M~M~M~M~M");
    walk_view(191, 175, "AM~M~M~M~M~M");
    walk_view(8, 176, "AM~P~P~P~P~P");
    walk_view(175, 199, "AM~P~P~P~P~P");
    walk_view(8, 8, "AM~G~G~G");
    walk_view(175, 175, "AM~Q~Q~Q");
    /* Each strip clamped at its edge of the map, the other coordinate kept (4294-42bb). */
    strip_edge(0, 12, 4, 92, 0, 12);
    strip_edge(12, 0, 92, 4, 12, 0);
    strip_edge(0x31, 12, 184, 92, 0x31, 12);
    strip_edge(12, 0x18, 92, 184, 12, 0x18);
    /* The strips at the map's corners: the walk's clamp (0..0x31 by 0..0x18) keeps the cursor on the map, so the view
     * stays on it. Her at 0, 0 (left, then top: the cursor's x and y at -1 clamp to 0) and at 0x31, 0x18 (right, then
     * bottom). The clamped cell itself is not read here (the view's own clamp hides it). */
    aim_open();
    k->combatant[1].x = 0;
    k->combatant[1].y = 0;
    CHECK(cok_combat_occupy(k, R));
    menu_game.mouse.on = true;
    click_x = 4;
    click_y = 92;
    CHECK(menu_run("AM\x01" "C") && menu_game.vm.status == COK_ECL_OK && k->view_x == 0 && k->view_y == 0);
    aim_open();
    k->combatant[1].x = 0;
    k->combatant[1].y = 0;
    CHECK(cok_combat_occupy(k, R));
    menu_game.mouse.on = true;
    click_x = 92;
    click_y = 4;
    CHECK(menu_run("AM\x01" "C") && menu_game.vm.status == COK_ECL_OK && k->view_x == 0 && k->view_y == 0);
    aim_open();
    k->combatant[1].x = 0x31;
    k->combatant[1].y = 0x18;
    CHECK(cok_combat_occupy(k, R));
    menu_game.mouse.on = true;
    click_x = 184;
    click_y = 92;
    CHECK(menu_run("AM\x01" "C") && menu_game.vm.status == COK_ECL_OK && k->view_x >= 0 && k->view_x <= 0x31);
    aim_open();
    k->combatant[1].x = 0x31;
    k->combatant[1].y = 0x18;
    CHECK(cok_combat_occupy(k, R));
    menu_game.mouse.on = true;
    click_x = 92;
    click_y = 184;
    CHECK(menu_run("AM\x01" "C") && menu_game.vm.status == COK_ECL_OK && k->view_y >= 0 && k->view_y <= 0x18);
    /* The button wins over the bottom strip where both hold the pixel (90, 190): Exit (the bar's, 64-96 by 188)
     * leaves to Aim's menu, and the view stays. */
    manual_at(&vx, &vy, &cx, &cy, &seed);
    aim_centre();
    menu_game.mouse.on = true;
    click_x = 90;
    click_y = 190;
    CHECK(menu_run("AM\x01") && menu_game.vm.status == COK_ECL_OK && strcmp(script.menu, "Next Prev Manual Center Exit") == 0);
    CHECK(k->view_x == vx && k->view_y == vy);
    /* Pad then click, and click then pad: one step each, no step twice. Right first (the cursor one cell east, the
     * view with it), then a click on the cell (2, 3) of that view: centred on it. */
    manual_at(&vx, &vy, &cx, &cy, &seed);
    aim_centre();
    menu_game.mouse.on = true;
    CHECK(menu_run("AM~M") && menu_game.vm.status == COK_ECL_OK);
    int vx1 = k->view_x, vy1 = k->view_y;
    cell_pixel(5, 3, &px, &py);
    aim_centre();
    menu_game.mouse.on = true;
    click_x = px;
    click_y = py;
    CHECK(menu_run("AM~M\x01" "C") && menu_game.vm.status == COK_ECL_OK && centred_on(vx1 + 5, vy1 + 3));
    /* A click on the cell east of her (4, 3 of the view at her start), then Right: the walk's cursor, then one step. */
    manual_at(&vx, &vy, &cx, &cy, &seed);
    cell_pixel(4, 3, &px, &py);
    aim_centre();
    menu_game.mouse.on = true;
    click_x = px;
    click_y = py;
    CHECK(menu_run("AM\x01~MC") && menu_game.vm.status == COK_ECL_OK && centred_on(vx + 5, vy + 3));
    /* A click outside every area (4, 4: the bar's corner) does nothing: the beep, the cursor where it was (Center
     * centres on her cell), no draw. */
    manual_at(&vx, &vy, &cx, &cy, &seed);
    aim_centre();
    menu_game.mouse.on = true;
    click_x = 4;
    click_y = 4;
    CHECK(menu_run("AM\x01" "C") && menu_game.vm.status == COK_ECL_OK && centred_on(cx, cy));
    CHECK(menu_game.vm.seed == seed);
    /* Her own cell with Target offered: the cursor starts on the foe, and a click on it is Target (picked, the strike
     * as "ANMT"). The foe's cell is read from the view after "ANM". */
    aim_open();
    cok_character *beside = aim_foe(6, 5, 1);
    CHECK(menu_run("ANM") && menu_game.vm.status == COK_ECL_OK);
    cell_pixel(6 - k->view_x, 5 - k->view_y, &px, &py);
    aim_open();
    beside = aim_foe(6, 5, 1);
    menu_game.mouse.on = true;
    click_x = px;
    click_y = py;
    uint32_t before = menu_game.vm.seed;
    CHECK(menu_run("ANM\x01") && menu_game.vm.status == COK_ECL_OK && script.menus == 4);
    CHECK(beside->combat->hits == 1 && menu_game.vm.seed != before && menu_c->combat->initiative == 0);
    /* Her own cell, Target not offered (self): the click is Target all the same, the turn is kept and Aim's menu
     * comes back. */
    manual_at(&vx, &vy, &cx, &cy, &seed);
    aim_centre();
    menu_game.mouse.on = true;
    cell_pixel(cx - vx, cy - vy, &px, &py);
    click_x = px;
    click_y = py;
    CHECK(menu_run("AM\x01") && menu_game.vm.status == COK_ECL_OK && strcmp(script.menu, "Next Prev Manual Center Exit") == 0);
    CHECK(menu_c->combat->initiative == 5 && k->cursor == 0);
    /* The own cell where Target is not offered, attacking (37dd 3a1d -> 3d05: picked with valid clear): no strike,
     * whatever the cell holds, and Aim's menu comes back. Measured (dqk_pointer own_away, own_foe). The empty cell
     * east of her: Center in Aim is on the clicked cell, the turn kept, res the cell with no record. */
    aim_centre();
    menu_game.mouse.on = true;
    cell_pixel(4, 3, &click_x, &click_y);
    seed = menu_game.vm.seed;
    CHECK(menu_run("AM~M\x01" "C") && menu_game.vm.status == COK_ECL_OK && menu_game.vm.seed == seed);
    CHECK(strcmp(script.menu, "Next Prev Manual Center Exit") == 0 && centred_on(13, 12));
    CHECK(menu_c->combat->initiative == 5 && k->cursor == 0);
    bool done = true;
    cok_combat_aimed res = {menu_c->record, 0, 0};
    aim_centre();
    menu_game.mouse.on = true;
    CHECK(aim_direct("M~M\x01" "E", 1, 1, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(!done && res.target == NULL && res.x == 13 && res.y == 12);
    /* A foe beside her (Target offered in Aim), then the click on an empty cell: Target is not offered until Next
     * (or Manual's Exit) sets valid again. */
    for (int i = 0; i < 2; ++i) {
        aim_centre();
        beside = aim_foe(13, 12, 1);
        menu_game.mouse.on = true;
        cell_pixel(3, 4, &click_x, &click_y);
        CHECK(menu_run("ANM~O\x01") && menu_game.vm.status == COK_ECL_OK);
        CHECK(strstr(script.all, "Next Prev Manual Target Center Exit;") != NULL);
        CHECK(strcmp(script.menu, "Next Prev Manual Center Exit") == 0 && beside->combat->hits == 0);
        aim_centre();
        beside = aim_foe(13, 12, 1);
        menu_game.mouse.on = true;
        CHECK(menu_run(i == 0 ? "ANM~O\x01" "C" : "ANM~O\x01M~O\x01" "C") && centred_on(12, 13));
        aim_centre();
        beside = aim_foe(13, 12, 1);
        menu_game.mouse.on = true;
        CHECK(menu_run(i == 0 ? "ANM~O\x01N" : "ANM~O\x01ME") && menu_game.vm.status == COK_ECL_OK);
        CHECK(strcmp(script.menu, "Next Prev Manual Target Center Exit") == 0);
    }
    /* Manual left by Exit on a cell that may not be picked: valid is set (3a19), Target offered as before. */
    aim_centre();
    beside = aim_foe(13, 12, 1);
    menu_game.mouse.on = true;
    CHECK(menu_run("ANM~OE") && strcmp(script.menu, "Next Prev Manual Target Center Exit") == 0);
    /* A foe out of reach under the cursor (and an ally: 0): res is its record and cell, no strike and no question.
     * Behind a wall it is not looked up (3049): no record. */
    for (int i = 0; i < 3; ++i) {
        aim_centre();
        if (i == 2) k->cells[12][13] = 1;
        beside = aim_foe(14, 12, i == 1 ? 0 : 1);
        menu_game.mouse.on = true;
        cell_pixel(5, 3, &click_x, &click_y);
        done = true;
        CHECK(aim_direct("M~M~M\x01" "E", 1, 1, 0, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
        CHECK(strcmp(script.menu, "Next Prev Manual Center Exit") == 0);
        CHECK(!done && res.target == (i == 2 ? NULL : beside->record) && res.x == 14 && res.y == 12);
        CHECK(beside->combat->hits == 0);
        k->cells[12][13] = COK_COMBAT_FLOOR;
    }
    /* The same after a direction key at Aim's menu (3c63 -> 3d05). */
    aim_centre();
    menu_game.mouse.on = true;
    cell_pixel(4, 3, &click_x, &click_y);
    CHECK(menu_run("A~M\x01" "C") && menu_game.vm.status == COK_ECL_OK && centred_on(13, 12));
    CHECK(strcmp(script.menu, "Next Prev Manual Center Exit") == 0);
    /* An empty cell that may be picked (empty 1, a spell's): picked with its cell. With attack 1 as well (no caller
     * gives both: Aim's empty is 0) the strike would read a NULL record: undefined (52db:2d46). */
    cell_pixel(4, 3, &px, &py);
    click_x = px;
    click_y = py;
    aim_centre();
    menu_game.mouse.on = true;
    cell_pixel(4, 3, &px, &py); /* the cell east of her: the cursor's, after Right (the view stays: 9, 9) */
    click_x = px;
    click_y = py;
    done = false;
    CHECK(!aim_direct("M~M\x01", 1, 1, 1, 1, &done, &res) && menu_game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(menu_game.error, "no creature") != NULL);
    menu_game.vm.status = COK_ECL_OK;
    aim_centre();
    menu_game.mouse.on = true;
    done = false;
    res = (cok_combat_aimed){NULL, 0, 0};
    CHECK(aim_direct("M~M\x01", 1, 0, 1, 1, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(res.target == NULL && res.x == cx + 1 && res.y == cy);
    menu_game.mouse.on = false;
    menu_close();
}

/* Manual's 77 areas do not fit the controls' list with 20 buttons (97 > CONTROLS): the overflow fails with a status,
 * and writes nothing (dark_queen.c's control_add_cursor). Skipped without DQKAssets/. */
static void test_manual_controls_full(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the controls' overflow not checked");
        return;
    }
    static const char *const items[20] = {"A", "B", "C", "D", "E", "F", "G", "H", "I", "J",
                                          "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T"};
    queen_rect areas[77];
    for (size_t i = 0; i < 77; ++i) areas[i] = (queen_rect){0, 0, 1, 1};
    aim_open();
    menu_game.mouse.on = true;
    script.keys = "";
    script.at = 0;
    menu_game.vm.status = COK_ECL_OK;
    (void)queen_bar_menu_areas(&menu_game, "", items, 20, true, areas, 77);
    CHECK(menu_game.vm.status == COK_ECL_UNPORTED);
    menu_game.vm.status = COK_ECL_OK;
    menu_game.mouse.on = false;
}

/* Quick, Alt-Q and Alt-M, Speed (dqk 5045:0a2c, 0c0f, 0bd7, 166c): the state each leaves, the
 * wait's one draw, and the keys (Alt-Q is a 0 and its scan code 0x10, Alt-M 0x32). */
static void test_command_menu_quick_speed(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Quick, Alt-M and Speed not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    /* Quick: the computer's, the target on her own side dropped, the wait's draw, then the
     * computer's turn for her (5bb8:0000) at once, no menu again: its draws go on, and its first
     * stop, the weapon choice (5bb8:1396, this test's state), is the one reached. */
    menu_open();
    cok_combat_record *cr = menu_c->combat;
    cr->target = menu_c->record;
    uint32_t drawn = menu_game.vm.seed;
    cok_tp_random(&drawn, 1000);
    CHECK(!menu_run("Q") && menu_game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(menu_game.error, "5bb8:1396") != NULL);
    CHECK(script.menus == 1);
    /* The wait's one draw came before its 200 ms (the first delay), and nothing else drew
     * before it. */
    CHECK(script.delays >= 1 && script.delay_ms == 200 && script.delay_seed == drawn);
    CHECK(cok_field_u8(L, menu_c->record, COK_FIELD_COMPUTER) == 1);
    CHECK(cr->target == NULL && cr->initiative == 5);
    /* Alt-Q: the turn index less one, initiative 0x14, every record of the combat list taken by
     * the computer (a second party member and a monster, appended as the battle's are), and the
     * turn ends (one draw). */
    menu_open();
    cr = menu_c->combat;
    cok_character *ally = placed(&menu_game, 0);
    cok_character *monster = placed(&menu_game, 1);
    CHECK(cok_field_u8(L, ally->record, COK_FIELD_COMPUTER) == 0);
    CHECK(cok_field_u8(L, monster->record, COK_FIELD_COMPUTER) == 0);
    menu_game.combat.turn_index = 1;
    menu_game.vm.status = COK_ECL_OK;
    drawn = menu_game.vm.seed;
    cok_tp_random(&drawn, 1000);
    CHECK(menu_run("~\x10") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_game.combat.turn_index == 0 && cr->initiative == 0x14);
    CHECK(cok_field_u8(L, menu_c->record, COK_FIELD_COMPUTER) == 1);
    CHECK(cok_field_u8(L, ally->record, COK_FIELD_COMPUTER) == 1);
    CHECK(cok_field_u8(L, monster->record, COK_FIELD_COMPUTER) == 1);
    CHECK(menu_game.vm.seed == drawn);
    /* Alt-M: the toggle and its message ("magic on"), then the turn goes on to the arena (c8c's
     * 5837:12f5, which needs the battle's map: not in this test, so its stop is the check). */
    menu_open();
    CHECK(!menu_game.combat.magic_on);
    CHECK(!menu_run("~\x32") && strstr(menu_game.error, "6beb:12ef") != NULL);
    CHECK(menu_game.combat.magic_on && strcmp(script.messages, "magic on;") == 0);
    CHECK(script.menus == 1 && menu_c->combat->initiative == 5);
    menu_game.vm.status = COK_ECL_OK;
    CHECK(!menu_run("~\x32") && !menu_game.combat.magic_on);
    CHECK(strcmp(script.messages, "magic off;") == 0);
    /* Speed: Slower then Exit; the variable 0x12 up by one, the menu shown again (the arena), then
     * the keys run out. Faster and Escape (1b) leave it as they are. */
    menu_open();
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 5);
    CHECK(!menu_run("SSE") && strstr(menu_game.error, "6beb:12ef") != NULL);
    CHECK(cok_ecl_var(&menu_game.vm, COK_VAR_SPEED) == 6);
    menu_open();
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 5);
    CHECK(!menu_run("SFE") && cok_ecl_var(&menu_game.vm, COK_VAR_SPEED) == 4);
    menu_open();
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 5);
    CHECK(!menu_run("S\x1b") && cok_ecl_var(&menu_game.vm, COK_VAR_SPEED) == 5);
    menu_close();
}

/* The state an Alt-Q turn leaves: the turn index, CINDER's initiative, and the COMPUTER flag of
 * CINDER, an ally and a monster. */
static void alt_q_state(const cok_character *ally, const cok_character *monster, int out[6])
{
    const cok_character_layout *L = R->character;
    out[0] = menu_game.combat.turn_index;
    out[1] = menu_c->combat->initiative;
    out[2] = cok_field_u8(L, menu_c->record, COK_FIELD_COMPUTER);
    out[3] = cok_field_u8(L, ally->record, COK_FIELD_COMPUTER);
    out[4] = cok_field_u8(L, monster->record, COK_FIELD_COMPUTER);
    out[5] = script.menus;
}

/* --combat auto's and --combat gods' first party turn (dqk 5045:08cf with the stub's key, round.c's
 * menu_first): the pressed scan code 0x10 (Alt-Q) is taken after the menu is drawn (1bdb:0d26 draws
 * before it reads), so the turn gives back at once: every record on Auto, the turn index less one,
 * then the same combatant's turn comes again as the computer's (cok_combat_act, 5bb8:1396's stop
 * here). The typed Alt-Q (~ then 0x10) leaves the same state, and so does the stub's call. Pressed
 * 0x2d (Alt-X) without the Helm says "That doesn't work" and shows the menu again (the arena's
 * stop, 6beb:12ef, in this test). Skipped without DQKAssets/. */
static void test_command_menu_auto(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; --combat auto's first turn not checked");
        return;
    }
    int typed[6], pressed[6], stub[6];
    menu_open();
    cok_character *ally = placed(&menu_game, 0), *monster = placed(&menu_game, 1);
    menu_game.combat.turn_index = 1;
    CHECK(menu_run("~\x10") && menu_game.vm.status == COK_ECL_OK);
    alt_q_state(ally, monster, typed);
    menu_open();
    ally = placed(&menu_game, 0), monster = placed(&menu_game, 1);
    menu_game.combat.turn_index = 1;
    CHECK(menu_run_pressed("", 0x10) && menu_game.vm.status == COK_ECL_OK);
    alt_q_state(ally, monster, pressed);
    CHECK(memcmp(typed, pressed, sizeof typed) == 0);
    CHECK(pressed[0] == 0 && pressed[1] == 0x14 && pressed[2] == 1 && pressed[3] == 1 &&
          pressed[4] == 1);
    /* The stub's call: cok_combat_act with --combat auto (round.c's menu_first branch) gives the
     * same state, and the same combatant's turn after it is the computer's (CINDER on Auto). */
    menu_open();
    ally = placed(&menu_game, 0), monster = placed(&menu_game, 1);
    menu_game.combat.turn_index = 1;
    menu_game.combat_stub = COK_COMBAT_AUTO;
    script.keys = "";
    script.at = 0;
    script.menus = 0;
    CHECK(cok_combat_act(&menu_game, menu_c, false) && menu_game.vm.status == COK_ECL_OK);
    alt_q_state(ally, monster, stub);
    CHECK(memcmp(pressed, stub, sizeof pressed) == 0);
    CHECK(!cok_combat_act(&menu_game, menu_c, true) && strstr(menu_game.error, "5bb8:1396") != NULL);
    /* Pressed Alt-X without the Helm: "That doesn't work" on the bar, the menu again (script.menus
     * the arena's turn stops at 6beb:12ef, as Alt-M's does). */
    menu_open();
    CHECK(!menu_run_pressed("", 0x2d) && strstr(menu_game.error, "6beb:12ef") != NULL);
    CHECK(strcmp(script.messages, "That doesn't work;") == 0 && script.menus == 1);
    menu_close();
}

/* The battle's ground for a menu's arena stops (cok_arena_turn needs the map: the tiles and
 * the battle's combat.active, as the arena's tests set them). */
static void battle_map(void)
{
    CHECK(cok_adventure_drawing(&menu_game)->arena_tiles(&menu_game, false, 4));
    menu_game.combat.active = true;
    menu_game.vm.mode = 5; /* the battle's mode: cok_combat_place puts a combatant only in it */
}

/* The battle's say (dqk 177e:156e in mode 5, cok_drawing.arena_say through cok_arena_say): c's
 * name on row 10, the text under it in grey on row 11, and with wait the speed's time (one draw)
 * then the rows 10-21 cleared; without wait the text stays and nothing is drawn. The texts are
 * logged as the say's are: the name, then the text. Skipped without DQKAssets/. */
static void test_arena_say(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the battle's say not checked");
        return;
    }
    menu_open();
    menu_game.vm.mode = 5;
    memset(menu_game.screen.pixels, 0x00, 320 * 200);
    char name[17];
    cok_field_name(R->character, menu_c->record, name);
    uint32_t want = menu_game.vm.seed;
    CHECK(cok_arena_say(&menu_game, menu_c, "HELLO", 10, false));
    CHECK(menu_game.vm.seed == want);
    CHECK(ink_row(&menu_game, 10) && row_has(&menu_game, 23, 38, 11, 0x07));
    CHECK(!ink_row(&menu_game, 12) && !ink_row(&menu_game, 21));
    char logged[160];
    snprintf(logged, sizeof logged, "%s;HELLO;", name);
    CHECK(strcmp(script.prints, logged) == 0);
    /* A second say without wait starts at cell 0x17 of row 11 (1a62:0311's clear homes the
     * cursor), not where the first one ended (cell 28). */
    CHECK(cok_arena_say(&menu_game, menu_c, "HI", 10, false));
    CHECK(row_has(&menu_game, 23, 24, 11, 0x07) && !row_has(&menu_game, 25, 38, 11, 0x07));
    want = menu_game.vm.seed;
    cok_tp_random(&want, 1000);
    memset(menu_game.screen.pixels, 0x00, 320 * 200);
    script.prints[0] = '\0';
    CHECK(cok_arena_say(&menu_game, menu_c, "HELLO", 10, true));
    CHECK(menu_game.vm.seed == want);
    for (int row = 10; row <= 21; ++row) CHECK(!ink_row(&menu_game, row));
    CHECK(strcmp(script.prints, logged) == 0);
    menu_close();
}

/* The camp's say of a member (member_say: 177e:156e's camp shape, the window cleared and the text
 * from row 19 by 1a62:0311 with its bp+0x12 1): the text starts at cell 1 of row 19 though the
 * cursor was left inside the window. Skipped without DQKAssets/. */
static void test_member_say(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's say not checked");
        return;
    }
    menu_open();
    memset(menu_game.screen.pixels, 0x00, 320 * 200);
    menu_game.vm.cursor = (cok_text_cursor){10, 0x14};
    cok_dark_queen_member_say_for_test(&menu_game, menu_c->record, "HI");
    CHECK(row_has(&menu_game, 1, 2, 19, 0x07) && !row_has(&menu_game, 10, 11, 20, 0x07));
    CHECK(menu_game.vm.cursor.x == 3 && menu_game.vm.cursor.y == 19);
    /* The text's delay (DS:ae65, clear here: the battle's setup) draws a letter's random(1000) in the
     * camp too while it is set (a start sets it): the original drew 17 for "has been selected". */
    CHECK(cok_adventure_drawing(&menu_game)->arena_tiles(&menu_game, false, 4));
    menu_game.vm.mode = 2;
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 4);
    uint32_t seed = menu_game.vm.seed;
    cok_dark_queen_member_say_for_test(&menu_game, menu_c->record, "has been selected");
    CHECK(menu_game.vm.seed == seed);
    menu_open();
    menu_game.vm.mode = 2;
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 4);
    uint32_t want = menu_game.vm.seed;
    for (int i = 0; i < 17; ++i) cok_tp_random(&want, 1000);
    cok_dark_queen_member_say_for_test(&menu_game, menu_c->record, "has been selected");
    CHECK(menu_game.vm.seed == want);
    menu_close();
}

/* Bandage (dqk 5045:0adb: 51c2:0d63(1), then 0b29 End): a dying member who is not hostile is
 * bandaged by the menu's Bandage: its status word 4 and its dying 0, "is bandaged" said (its name
 * and the text logged), one draw, and CINDER's turn ended. Skipped without DQKAssets/. */
static void test_bandage(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Bandage not checked");
        return;
    }
    menu_open();
    menu_game.vm.mode = 5;
    cok_character *ally = placed(&menu_game, 0);
    uint8_t *r = ally->record;
    cok_field_set8(R->character, r, COK_FIELD_STATUS, 5);
    ally->combat->dying = 3;
    menu_expect("Aim Guard Quick@Delay Bandage View Speed End");
    char name[17];
    cok_field_name(R->character, r, name);
    uint32_t drawn = menu_game.vm.seed;
    cok_tp_random(&drawn, 1000);
    CHECK(menu_run("B") && menu_game.vm.status == COK_ECL_OK);
    CHECK(r[0x64] == 4 && r[0x65] == 0 && ally->combat->dying == 0);
    CHECK(menu_game.vm.seed == drawn);
    char logged[160];
    snprintf(logged, sizeof logged, "%s;is bandaged;", name);
    CHECK(strcmp(script.prints, logged) == 0);
    CHECK(menu_c->combat->initiative == 0 && script.menus == 1);
    menu_close();
}

/* Alt-X (dqk 5045:0c5d, 52db:3feb). Without the Helm's password (game->helm false) "That doesn't
 * work" on the bar (one draw), the turn not ended: the menu built again. With the Helm the gods
 * (cok_combat_gods): the hostile monster (word +0x66 1) leaves the map (+0x18b 0, status word 6,
 * size 0) and every record's turn ends, "The Gods intervene!" on the bar, and the menu is not
 * built again. Skipped without DQKAssets/. */
static void test_alt_x(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Alt-X not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    menu_open();
    battle_map();
    uint32_t drawn = menu_game.vm.seed;
    cok_tp_random(&drawn, 1000);
    menu_game.helm = false;
    CHECK(menu_run("~\x2d") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.messages, "That doesn't work;") == 0);
    CHECK(script.menus == 2 && menu_game.vm.seed == drawn && menu_c->combat->initiative == 5);
    menu_close();

    menu_open();
    battle_map();
    cok_character *monster = placed(&menu_game, 1);
    place(&menu_game, monster, 9, 9);
    uint8_t *m = monster->record;
    uint8_t n = cok_combat_index(&menu_game.combat, m);
    CHECK(n == 2); /* CINDER is combatant 1 (menu_open) */
    m[0x64] = 1;   /* a status word of 1, not 6 */
    m[0x65] = 1;   /* its high byte, which the gods' word write clears */
    m[0x66] = 1;   /* the hostile word 1 */
    menu_game.helm = true;
    CHECK(menu_run("~\x2d") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, m, COK_FIELD_ACTIVE) == 0 && m[0x18b] == 0);
    CHECK(m[0x64] == 6 && m[0x65] == 0);
    CHECK(menu_game.combat.combatant[n].size == 0);
    CHECK(menu_c->combat->initiative == 0 && monster->combat->initiative == 0);
    CHECK(strcmp(script.messages, "The Gods intervene!;") == 0 && script.menus == 1);
    menu_close();
}

/* Alt's Icon (queen_pick_icon, part 51d) on CINDER: Right then Done ('~' the extended key's 0 and its
 * scan 'M', then 'd') moves the icon to 1 and keeps the rest of the record; Down ('~P') then Exit ('e')
 * and Escape put the record back whole; the keys run out in the picker: false. The picker's Done
 * and Exit both return true (its answer is the caller's). Skipped without DQKAssets/. */
static bool icon_run(const char *keys)
{
    script.keys = keys;
    script.at = 0;
    script.menus = 0;
    script.menu[0] = '\0';
    script.all[0] = '\0';
    script.messages[0] = '\0';
    script.prints[0] = '\0';
    script.codes[0] = '\0';
    script.delays = 0;
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    return queen_pick_icon(&menu_game, menu_c);
}

static void test_roster_icon(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Alt's Icon not checked");
        return;
    }
    menu_open();
    uint8_t *r = menu_c->record;
    uint8_t before[0x19e];
    r[0xc4] = 0;
    memcpy(before, r, sizeof before);
    CHECK(icon_run("~Md") && menu_game.vm.status == COK_ECL_OK);
    before[0xc4] = 1;
    CHECK(r[0xc4] == 1 && memcmp(r, before, sizeof before) == 0);
    /* The member's combat icon is the picked body's (604b:05d7), in her slot (+0xc5). */
    {
        static uint8_t old[4096];
        const uint8_t *bytes = NULL;
        size_t size = 0, old_size;
        CHECK(queen_icon(&menu_game, r[0xc5], 0, &bytes, &size) && size > 0 && size <= sizeof old);
        memcpy(old, bytes, old_size = size);
        r[0xc4] = 0;
        CHECK(queen_added_icons(&menu_game, r) && queen_icon(&menu_game, r[0xc5], 0, &bytes, &size));
        CHECK(size != old_size || memcmp(old, bytes, size) != 0);
        r[0xc4] = 1;
        CHECK(queen_added_icons(&menu_game, r) && queen_icon(&menu_game, r[0xc5], 0, &bytes, &size));
        CHECK(size == old_size && memcmp(old, bytes, size) == 0);
    }

    memcpy(before, r, sizeof before);
    CHECK(icon_run("~Pe") && menu_game.vm.status == COK_ECL_OK);
    CHECK(memcmp(r, before, sizeof before) == 0 && r[0xc4] == 1);

    CHECK(icon_run("\x1b") && memcmp(r, before, sizeof before) == 0);

    CHECK(!icon_run("")); /* the keys ran out: false, the record's colour is left as the picker set it (0x0f) */
    menu_close();
}

/* Yell (dqk 5045:0ae9, 148f:0005): CINDER as a kender (race 5, 0x59 0) with her menu's Yell. Each
 * hostile member of the other side (word +0x66 1) with status word 0, intelligence above 3 and not
 * helpless makes a save of kind 4 (its saving throw byte 4, 0x8f: one roll of 1d20, a roll of 1
 * fails); one that fails takes 0x8c (0 minutes, value 0xff) and its flash runs (dqk 51c2:0731).
 * The yelled record is CINDER, the damage type is cleared and her turn ends. The seed's first roll
 * is not 1 (checked), so a byte of 1 saves. Skipped without DQKAssets/. */
enum { YELL_SEED = 0x2468ACE1 };

static void yell_menu(void)
{
    menu_open();
    cok_field_set8(R->character, menu_c->record, COK_FIELD_RACE, 5);
    menu_c->record[0x59] = 0;
    menu_c->record[0x67] = 0; /* CINDER's side word 0 */
    menu_game.vm.seed = YELL_SEED;
}

/* A hostile member of the other side (word +0x66 1) with intelligence and saving throw 4. */
static cok_character *yelled_monster(uint8_t intelligence, uint8_t save)
{
    cok_character *m = placed(&menu_game, 1);
    cok_field_set8_at(R->character, m->record, COK_FIELD_SCORE, COK_SCORE_INTELLIGENCE,
                      intelligence);
    cok_field_set8_at(R->character, m->record, COK_FIELD_SAVING_THROW, 4, save);
    return m;
}

static void test_yell(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Yell not checked");
        return;
    }
    /* A monster that saves: one roll, nothing added or said, the damage type cleared, CINDER's turn
     * ended. */
    yell_menu();
    cok_character *m = yelled_monster(10, 1);
    uint32_t after = YELL_SEED;
    CHECK(cok_dice(&after, 1, 20) != 1);
    menu_game.effects.rolls.damage_type = 8;
    CHECK(menu_run("Y") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_game.combat.yelled == menu_c->record);
    CHECK(menu_game.vm.seed == after);
    CHECK(cok_character_find_named(m, R, COK_EFFECT_YELLED_AT) == NULL);
    CHECK(menu_game.effects.rolls.damage_type == 0);
    CHECK(menu_c->combat->initiative == 0 && script.menus == 1 && script.prints[0] == '\0');
    menu_close();

    /* Not tested: intelligence 3; status word 0x100 (its high byte 1, a byte test would roll). No
     * draw either way. */
    yell_menu();
    cok_character *weak = yelled_monster(3, 1);
    CHECK(menu_run("Y") && menu_game.vm.seed == YELL_SEED);
    CHECK(cok_character_find_named(weak, R, COK_EFFECT_YELLED_AT) == NULL);
    menu_close();

    yell_menu();
    cok_character *status = yelled_monster(10, 1);
    status->record[0x65] = 1;
    CHECK(menu_run("Y") && menu_game.vm.seed == YELL_SEED);
    menu_close();

    /* Tested: side word 0x100 against CINDER's 0 (its byte is 0, a byte test would skip it). One
     * draw. */
    yell_menu();
    cok_character *other = yelled_monster(10, 1);
    other->record[0x66] = 0;
    other->record[0x67] = 1;
    uint32_t tested = YELL_SEED;
    cok_dice(&tested, 1, 20);
    CHECK(menu_run("Y") && menu_game.vm.seed == tested);
    menu_close();

    /* A monster that fails (saving throw 0x7f): the add of 0x8c, then the flash (dqk 51c2:0731,
     * kind 1: four frames for each of var 0x12 + 1 passes, one random draw per frame's wait, and
     * no pause), and the turn ends. */
    yell_menu();
    menu_game.vm.mode = 5;
    /* The flash's frames (icon slots 0x17 and 0x19) are COMSPR 8 and 10, loaded at the battle's
     * start (arena_tiles, 59c7:0e80-0f06), which this fixture skips; the test loads CPIC 64 into each. */
    CHECK(cok_adventure_drawing(&menu_game)->arena_load_icon(&menu_game, "CPIC.TLB", 64, 0x17));
    CHECK(cok_adventure_drawing(&menu_game)->arena_load_icon(&menu_game, "CPIC.TLB", 64, 0x19));
    cok_character *failing = yelled_monster(10, 0x7f);
    place(&menu_game, failing, 2, 2); /* a combatant shown whole: the flash does not centre */
    uint32_t drawn = YELL_SEED;
    cok_dice(&drawn, 1, 20);
    unsigned passes = cok_ecl_var(&menu_game.vm, COK_VAR_SPEED);
    for (unsigned k = 0; k < 4 * (passes + 1); ++k) cok_tp_random(&drawn, 1000);
    CHECK(menu_run("Y") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_game.vm.seed == drawn && menu_c->combat->initiative == 0);
    cok_effect *e = cok_character_find_named(failing, R, COK_EFFECT_YELLED_AT);
    CHECK(e != NULL && e->id == 0x8c && e->duration == 0 && e->value == 0xff);
    menu_close();

    /* "is Unaffected" said through the battle's say (dqk 177e:156e): the branch of an effect that
     * a save of kind 1 saved against (cok_cast_add_effect's, as the yell's is kind 0; event 9's
     * cancel has no ported handler here). Nothing added, the name and the text logged, one draw. */
    yell_menu();
    menu_game.vm.mode = 5;
    memset(menu_game.screen.pixels, 0x00, 320 * 200);
    cok_character *saved = yelled_monster(10, 1);
    uint32_t said = YELL_SEED;
    cok_tp_random(&said, 1000);
    CHECK(cok_cast_add_effect(&menu_game, saved, 0x8c, 0, 0xff, false, 1, true, ""));
    CHECK(menu_game.vm.seed == said);
    CHECK(cok_character_find_named(saved, R, COK_EFFECT_YELLED_AT) == NULL);
    char name[17], logged[64];
    cok_field_name(R->character, saved->record, name);
    snprintf(logged, sizeof logged, "%s;is Unaffected;", name);
    CHECK(strcmp(script.prints, logged) == 0);
    menu_close();
}

/* The seed whose first d100 is value (cok_dice, as the effects roll). */
static uint32_t seed_rolling(uint8_t value)
{
    for (uint32_t seed = 1;; ++seed) {
        uint32_t trial = seed;
        if (cok_dice(&trial, 1, 100) == value) return seed;
    }
}

/* CINDER's file carries effects (0x5f and 0x5c, saved game A's): the tests add their own, so
 * these are freed first (cok_character_free's loop). */
static void forget_effects(cok_character *c)
{
    while (c->effects != NULL) {
        cok_effect *next = c->effects->next;
        free(c->effects);
        c->effects = next;
    }
}

/* The racial effects (dqk 78e4:13df, 1334, 1355), each on a holder, on the events they are on.
 * 0x5f on event 9 (an effect being added): a d100 of 90 or less cancels 0x0b and 0x35 ("is
 * Unaffected": the d100, then the say's pause, as test_yell's), a d100 of 91 adds them, and
 * another id is added after a d100 of 50. 0x5c on event 9: 0x6f is cancelled with no d100 (only
 * the say's pause), another id is added. 0x5e on event 0x0c: a save of type 4 or 2 gains 4 at
 * constitution 15, a save of type 1 nothing, and constitution 21 stops the run (an unset local is
 * added). Skipped without DQKAssets/. */
static void test_racial_effects(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the racial effects not checked");
        return;
    }
    menu_open();
    menu_game.vm.mode = 5;
    forget_effects(menu_c);
    CHECK(cok_character_add_effect(menu_c, 0x5f, 0, 0, false) != NULL);
    char name[17], logged[64];
    cok_field_name(R->character, menu_c->record, name);
    snprintf(logged, sizeof logged, "%s;is Unaffected;", name);
    static const uint8_t charm_sleep[] = {0x0b, 0x35};
    for (unsigned i = 0; i < 2; ++i) {
        script.prints[0] = '\0';
        menu_game.vm.seed = seed_rolling(90);
        uint32_t said = menu_game.vm.seed; /* the d100, then the "is Unaffected" say's pause */
        cok_dice(&said, 1, 100);
        cok_tp_random(&said, 1000);
        CHECK(cok_cast_add_effect(&menu_game, menu_c, charm_sleep[i], 0, 0, false, 0, false, ""));
        CHECK(menu_game.vm.seed == said &&
              cok_character_find_effect(menu_c, charm_sleep[i]) == NULL);
        CHECK(strcmp(script.prints, logged) == 0);
        menu_game.vm.seed = seed_rolling(91);
        uint32_t drawn = menu_game.vm.seed;
        cok_dice(&drawn, 1, 100);
        CHECK(cok_cast_add_effect(&menu_game, menu_c, charm_sleep[i], 0, 0, false, 0, false, ""));
        CHECK(menu_game.vm.seed == drawn &&
              cok_character_find_effect(menu_c, charm_sleep[i]) != NULL);
    }
    menu_game.vm.seed = seed_rolling(50);
    uint32_t drawn = menu_game.vm.seed;
    cok_dice(&drawn, 1, 100);
    CHECK(cok_cast_add_effect(&menu_game, menu_c, 0x05, 0, 0, false, 0, false, ""));
    CHECK(menu_game.vm.seed == drawn && cok_character_find_effect(menu_c, 0x05) != NULL);
    menu_close();

    menu_open();
    menu_game.vm.mode = 5;
    forget_effects(menu_c);
    CHECK(cok_character_add_effect(menu_c, 0x5c, 0, 0, false) != NULL);
    uint32_t said = menu_game.vm.seed; /* no d100: only the "is Unaffected" say's pause */
    cok_tp_random(&said, 1000);
    script.prints[0] = '\0';
    CHECK(cok_cast_add_effect(&menu_game, menu_c, 0x6f, 0, 0, false, 0, false, ""));
    CHECK(menu_game.vm.seed == said && cok_character_find_effect(menu_c, 0x6f) == NULL);
    cok_field_name(R->character, menu_c->record, name);
    snprintf(logged, sizeof logged, "%s;is Unaffected;", name);
    CHECK(strcmp(script.prints, logged) == 0);
    CHECK(cok_cast_add_effect(&menu_game, menu_c, 0x05, 0, 0, false, 0, false, ""));
    CHECK(cok_character_find_effect(menu_c, 0x05) != NULL);
    menu_close();

    menu_open();
    forget_effects(menu_c);
    CHECK(cok_character_add_effect(menu_c, 0x5e, 0, 0, false) != NULL);
    cok_field_set8_at(R->character, menu_c->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 15);
    cok_rolls *r = &menu_game.effects.rolls;
    r->save_type = 4;
    r->save_roll = 10;
    CHECK(cok_effects_dispatch(&menu_game.effects, menu_c, 0x0c) && r->save_roll == 14);
    r->save_type = 2;
    CHECK(cok_effects_dispatch(&menu_game.effects, menu_c, 0x0c) && r->save_roll == 18);
    r->save_type = 1;
    CHECK(cok_effects_dispatch(&menu_game.effects, menu_c, 0x0c) && r->save_roll == 18);
    r->save_type = 4;
    cok_field_set8_at(R->character, menu_c->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 21);
    CHECK(!cok_effects_dispatch(&menu_game.effects, menu_c, 0x0c) &&
          strstr(menu_game.effects.error, "uninitialized local") != NULL);
    menu_close();
}

/* View in a battle (dqk 5045:0af8, 86b8:0b0c, the mode 5 tail 86b8:0d8b-0d97): the sheet's bar is
 * "Items Drop Exit" for a member with items and coins (no Trade in combat); Escape leaves it, then
 * the weapon attacks (52db:0edf), the arena again (51c2:0c94, nothing drawn), the command menu built
 * again, the turn kept, and game->redraw set (177e:1ad1). The keys running out in the sheet end
 * the run with the tail not run. Skipped without DQKAssets/. */
static void view_member(void)
{
    menu_open();
    battle_map();
    menu_game.vm.mode = 5;
    free(menu_c->items); /* one item and coins: Items and Drop on the sheet, Use on the menu */
    menu_c->items = calloc(1, COK_ITEM_SIZE);
    CHECK(menu_c->items != NULL);
    menu_c->item_count = 1;
    cok_field_set8(R->character, menu_c->record, COK_FIELD_ITEM_COUNT, 1);
    menu_c->record[0x4c] = 5;
    menu_game.vm.character = menu_c->record; /* the turn's (round.c's cok_combat_turn) */
    menu_game.redraw = false;
}

static void test_view_combat(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; View in a battle not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    static const char *const sheet = "Aim Use Guard Quick@Delay View Speed End;Items Drop Exit;";
    char again[160];
    snprintf(again, sizeof again, "%sAim Use Guard Quick@Delay View Speed End;", sheet);
    view_member();
    uint8_t *r = menu_c->record;
    uint32_t before = menu_game.vm.seed;
    CHECK(menu_run("V\x1b") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.all, again) == 0);
    CHECK(menu_c->combat->initiative == 5 && menu_game.vm.seed == before);
    CHECK(menu_game.redraw);
    menu_close();

    /* The weapon attacks run after the sheet (52db:0edf): ATTACKS_LEFT index 1 (+0xb3) was 1 and
     * BASE_ATTACKS index 1 is 4, so it is 4 >> 1 (attacked 0) after. */
    view_member();
    r = menu_c->record; /* the last game's record: the previous one is closed */
    cok_field_set8_at(L, r, COK_FIELD_BASE_ATTACKS, 1, 4);
    cok_field_set8_at(L, r, COK_FIELD_ATTACKS_LEFT, 1, 1);
    CHECK(menu_run("V\x1b") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8_at(L, r, COK_FIELD_ATTACKS_LEFT, 1) == 2);
    menu_close();

    /* The keys run out at the sheet's bar: the run ends with the turn kept, no arena, no redraw. */
    view_member();
    before = menu_game.vm.seed;
    CHECK(menu_run("V") && menu_game.vm.status == COK_ECL_OK && menu_game.vm.abort);
    CHECK(strcmp(script.all, sheet) == 0);
    CHECK(menu_c->combat->initiative == 5 && menu_game.vm.seed == before);
    CHECK(!menu_game.redraw);
    menu_close();

    /* A former paladin (+0xaf) in a battle: View does not stop at the former paladin's rule
     * (177e:21bd), since 314e and 31af give Lay and Cure 0 in mode 5 whatever it says. */
    view_member();
    menu_c->record[0xaf] = 1;
    CHECK(menu_run("V\x1b") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strcmp(script.all, again) == 0);
    CHECK(menu_c->combat->initiative == 5);
    menu_close();

    /* The sheet's Spells is the list in mode 0 (86b8:0d24), with a memorised spell (+0xce): Bless,
     * which CINDER may cast. Escape leaves the list, the sheet is drawn again, and its menu's keys
     * run out. */
    menu_open();
    menu_game.vm.character = menu_c->record;
    menu_c->record[0x7d] = 9; /* wisdom 9 and a cleric's level 1: Bless is CINDER's to cast */
    menu_c->record[0xa5] = 1;
    memset(menu_c->record + 0xce, 0, 0x89);
    menu_c->record[0xce] = 0x01;
    CHECK(menu_run("VS\x1b") && menu_game.vm.status == COK_ECL_OK && menu_game.vm.abort);
    CHECK(strcmp(script.rows, "1st Level;\tBless;") == 0);
    menu_close();
}

/* View's Items in a battle (dqk 86b8:16bc): a readied item of type 0x8c (+0x37, +0x32 set) ends the
 * Items menu after any choice, Exit too, with done set (86b8:16d1): the turn is over, so the sheet
 * is not drawn again and the command menu is not built again; the weapon attacks still run
 * (5045:0af8's 52db:0edf). Not readied, or another type, Exit gives the sheet again, and Escape the
 * turn's tail with the menu built again. Skipped without DQKAssets/. */
static void test_view_items_combat(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; View's Items in a battle not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    static const char *const sheet = "Aim Use Guard Quick@Delay View Speed End;Items Drop Exit;";
    static const char *const items = "Rdy Use Drop Halve Join Exit;"; /* 86b8:0f41's mode 5 menu */
    static const char *const again = "Aim Use Guard Quick@Delay View Speed End;";
    char want[512];

    /* A readied 0x8c ends the turn: VIE (View, Items, Exit). The keys are all used, the turn kept
     * (initiative 5, no End), the weapon attacks run (ATTACKS_LEFT index 1, 1 to 2). */
    view_member();
    menu_c->items[0][0x37] = 0x8c;
    menu_c->items[0][0x32] = 1;
    uint8_t *r = menu_c->record;
    cok_field_set8_at(L, r, COK_FIELD_BASE_ATTACKS, 1, 4);
    cok_field_set8_at(L, r, COK_FIELD_ATTACKS_LEFT, 1, 1);
    CHECK(menu_run("VIE") && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort);
    snprintf(want, sizeof want, "%s%s", sheet, items);
    CHECK(strcmp(script.all, want) == 0);
    CHECK(menu_c->combat->initiative == 5);
    CHECK(cok_field_u8_at(L, r, COK_FIELD_ATTACKS_LEFT, 1) == 2);
    menu_close();

    /* Without it (0x8c not readied, then another readied type): Exit gives the sheet again, Escape
     * the tail and the command menu built again, where the keys run out. */
    for (int k = 0; k < 2; ++k) {
        view_member();
        menu_c->items[0][0x37] = k == 0 ? 0x8c : 0x10;
        menu_c->items[0][0x32] = k == 0 ? 0 : 1;
        CHECK(menu_run("VIE\x1b") && menu_game.vm.status == COK_ECL_OK);
        snprintf(want, sizeof want, "%s%sItems Drop Exit;%s", sheet, items, again);
        CHECK(strcmp(script.all, want) == 0);
        CHECK(menu_c->combat->initiative == 5);
        menu_close();
    }
}

/* The bar message as its wait shows it (hooks.delay): 177e:153c's 1a62:0046 at x 0 boxes it from
 * cell 1, the black edges at pixels 7 and 8 + 8 * 8 (the text's 8 characters), the text from 8
 * in white on grey; the bar's colours left of 7. dqk_bar checks the original's (the screen while
 * 177e:1560 spins). */
static uint8_t bar_shot[320 * 200];
static bool bar_shot_taken;

static void shoot_bar(cok_adventure *game, unsigned ms, void *context)
{
    (void)ms;
    (void)context;
    if (bar_shot_taken) return;
    memcpy(bar_shot, game->screen.pixels, sizeof bar_shot);
    bar_shot_taken = true;
}

static void test_bar_message_place(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the bar message's place not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    hooks.delay = shoot_bar;
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, &hooks));
    bar_shot_taken = false;
    queen_bar_message(&game, "Guarding");
    CHECK(bar_shot_taken);
    for (int y = 187; y < 198; ++y) {
        CHECK(bar_shot[y * 320 + 7] == 0 && bar_shot[y * 320 + 72] == 0);
        for (int x = 0; x < 7; ++x) CHECK(bar_shot[y * 320 + x] != 0);
    }
    for (int x = 7; x <= 72; ++x)
        CHECK(bar_shot[187 * 320 + x] == 0 && bar_shot[197 * 320 + x] == 0);
    CHECK(bar_shot[192 * 320 + 64] != 0);
    cok_adventure_close(&game);
}

/* The bar message's wait draws once (1df9:052a's random(1000) at 058a). */
static void test_pass_draw(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the wait's draw not checked");
        return;
    }
    menu_open();
    uint32_t want = menu_game.vm.seed;
    cok_tp_random(&want, 1000);
    queen_bar_message(&menu_game, "Guarding");
    CHECK(menu_game.vm.seed == want);
    /* ADD EP's wait (1a62:0949 -> 1df9:052a): one draw for a time, none for none. */
    want = menu_game.vm.seed;
    cok_tp_random(&want, 1000);
    cok_dark_queen_wait(&menu_game, 100);
    CHECK(menu_game.vm.seed == want);
    want = menu_game.vm.seed;
    cok_dark_queen_wait(&menu_game, 0);
    CHECK(menu_game.vm.seed == want);
    menu_close();
}

/* The count of pixels of colour in x1 <= x < x2, y1 <= y < y2. */
static int count_px(const cok_adventure *game, int x1, int y1, int x2, int y2, uint8_t colour)
{
    int n = 0;
    for (int y = y1; y < y2; ++y)
        for (int x = x1; x < x2; ++x)
            if (game->screen.pixels[y * 320 + x] == colour) ++n;
    return n;
}

/* The computer's row 24 line (ai.h's cok_ai_moves_left_text): the trailing space is left off from
 * ten up for Dark Queen's (5bb8:06b0's 5e0a), kept for Champions' (3afb:095a's "%u "). */
static void test_moves_left_text(void)
{
    char text[48];
    cok_ai_moves_left_text(&R->fight, 18, text, sizeof text);
    CHECK(strcmp(text, "Move/Attack, Move Left = 9 ") == 0);
    cok_ai_moves_left_text(&R->fight, 20, text, sizeof text);
    CHECK(strcmp(text, "Move/Attack, Move Left = 10") == 0);
    cok_ai_moves_left_text(&cok_rules_champions.fight, 20, text, sizeof text);
    CHECK(strcmp(text, "Move/Attack, Move Left = 10 ") == 0);
}

/* The battle's clear (dqk 177e:1665, cok_drawing.arena_clear_text): cells 0x17-0x26 by 0x0a-0x15
 * in the window's grey, the rest of the screen kept. Without the hook the shared clear would
 * black them. Skipped without DQKAssets/. */
static void test_battle_clear(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the battle's clear not checked");
        return;
    }
    menu_open();
    menu_game.vm.mode = 5;
    memset(menu_game.screen.pixels, 0x07, 320 * 200);
    cok_arena_clear_text(&menu_game);
    int bad = 0;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x) {
            bool inside = x >= 8 * 0x17 && x < 8 * 0x27 && y >= 8 * 0x0a && y < 8 * 0x16;
            if (menu_game.screen.pixels[y * 320 + x] != (inside ? 0x17 : 0x07)) ++bad;
        }
    CHECK(bad == 0);
    menu_close();
}

/* The battle's text (dqk 1a62:0046, cok_drawing.arena_text): on row 24 boxed in black from cell 1
 * (prompt_box), and a fg of 7 with a background of 0 on the bar is white (15) on the grey; above
 * it the text in its colours on the grey. Skipped without DQKAssets/. */
static void test_battle_text(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the battle's text not checked");
        return;
    }
    menu_open();
    menu_game.vm.mode = 5;
    memset(menu_game.screen.pixels, 0x05, 320 * 200);
    CHECK(cok_arena_text(&menu_game, 0, 0x18, "MOVE", 7, 0));
    const uint8_t *px = menu_game.screen.pixels;
    CHECK(px[187 * 320 + 7] == 0 && px[187 * 320 + 40] == 0 && px[187 * 320 + 41] == 0x05);
    CHECK(px[188 * 320 + 8] == 0x17 && px[188 * 320 + 39] == 0x17);
    CHECK(count_px(&menu_game, 8, 189, 40, 200, 0x0f) > 0);
    CHECK(count_px(&menu_game, 0, 187, 320, 200, 0x07) == 0);
    /* Above the bar, "HI" in 7 on the grey in cells 23 and 24 of row 12 (1a62:0046's attribute). */
    memset(menu_game.screen.pixels, 0x05, 320 * 200);
    CHECK(cok_arena_text(&menu_game, 0x17, 12, "HI", 7, 0));
    CHECK(count_px(&menu_game, 184, 96, 200, 104, 0x07) > 0);
    CHECK(count_px(&menu_game, 184, 96, 200, 104, 0x17) > 0);
    CHECK(count_px(&menu_game, 184, 96, 200, 104, 0x0f) == 0);
    CHECK(count_px(&menu_game, 184, 96, 200, 104, 0x05) == 0);
    menu_close();
}

/* The battle's bottom bar blanked at the computer's turn's start (dqk 1bdb:036c,
 * cok_drawing.clear_bar): rows 186-199 as the bar is drawn. Skipped without DQKAssets/. */
static void test_battle_bar(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the battle's bar not checked");
        return;
    }
    menu_open();
    static uint8_t drawn[14 * 320];
    memset(menu_game.screen.pixels, 0x05, 320 * 200);
    queen_bottom_bar(&menu_game);
    memcpy(drawn, menu_game.screen.pixels + 186 * 320, sizeof drawn);
    memset(menu_game.screen.pixels, 0x05, 320 * 200);
    cok_arena_clear_bar(&menu_game);
    CHECK(memcmp(drawn, menu_game.screen.pixels + 186 * 320, sizeof drawn) == 0);
    menu_close();
}

/* The battle's notice and waits (dqk 177e:153c, 1df9:052a, 1a62:0949): the notice draws once for
 * the speed's time; a wait draws once for a time and not for none; the pause draws once for
 * variable 0x12 times 100 ms and not for 0. Skipped without DQKAssets/. */
static void test_battle_waits(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the battle's waits not checked");
        return;
    }
    menu_open();
    menu_game.vm.mode = 5;
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 4);
    CHECK(cok_ecl_load_var(&menu_game.vm, 0x12) == 4);
    script.messages[0] = '\0';
    uint32_t want = menu_game.vm.seed;
    cok_tp_random(&want, 1000);
    cok_arena_notice(&menu_game, "Guarding");
    CHECK(menu_game.vm.seed == want && strcmp(script.messages, "Guarding;") == 0);
    want = menu_game.vm.seed;
    cok_tp_random(&want, 1000);
    cok_arena_wait(&menu_game, 100);
    CHECK(menu_game.vm.seed == want);
    want = menu_game.vm.seed;
    cok_arena_wait(&menu_game, 0);
    CHECK(menu_game.vm.seed == want);
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 0);
    want = menu_game.vm.seed;
    cok_arena_pause(&menu_game);
    CHECK(menu_game.vm.seed == want);
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 4);
    want = menu_game.vm.seed;
    cok_tp_random(&want, 1000);
    cok_arena_pause(&menu_game);
    CHECK(menu_game.vm.seed == want);
    menu_close();
}

/* A party record of its own (not a monster, not an NPC) for the computer's keys' test: appended to
 * the party with a combat record, its computer flag and status set. */
static cok_character *keys_member(uint8_t npc, uint8_t status, uint8_t computer)
{
    const cok_character_layout *L = R->character;
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL && cok_party_append(&menu_game.party, c));
    c->combat = calloc(1, sizeof *c->combat);
    CHECK(c->combat != NULL);
    cok_field_set8(L, c->record, COK_FIELD_NPC, npc);
    cok_field_set8(L, c->record, COK_FIELD_STATUS, status);
    cok_field_set8(L, c->record, COK_FIELD_COMPUTER, computer);
    return c;
}

/* The computer's keys (dqk 5bb8:1050, cok_ai_keys through the Dark Queen's reader,
 * queen_read_code): nothing is read with no key waiting, and a mouse button down is not a key (the
 * keyboard alone, 1df9:045b); Space gives the turn back (initiative 0x14) and clears the computer
 * flag of the party's records that are not NPCs and not status 1 (the status a word: a record
 * with +0x65 set and its low byte 1 is cleared); with Alt-M (scan 0x32, "~2") and Space both
 * waiting, the reader reads every key waiting and keeps the last, so Space alone acts: Magic is
 * not toggled, no notice, no draw; with the Space waiting only after Alt-M, Alt-M toggles Magic On
 * with its notice, after one draw for its wait, and nothing is flushed; Alt-X (scan 0x2d, "~-")
 * gives the gods only with the Helm (52db:3feb tests it itself). Skipped without DQKAssets/. */
static void test_computer_keys(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the computer's keys not checked");
        return;
    }
    menu_open();
    const cok_character_layout *L = R->character;
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 4);
    cok_character *plain = keys_member(0, 0, 1), *npc = keys_member(0x80, 0, 1);
    cok_character *fled = keys_member(0, 1, 1);
    cok_character *word1 = keys_member(0, 0, 1); /* status word 0x0101: its low byte 1, not 1 */
    cok_combat_set_field_word(R, word1->record, COK_FIELD_STATUS, 0x101);
    bool back = true;
    /* No key waiting: nothing read, nothing flushed. */
    script.pending = false;
    script.flushes = 0;
    script.keys = "";
    script.at = 0;
    CHECK(cok_ai_keys(&menu_game, menu_c, &back) && !back && script.at == 0 && script.flushes == 0);
    /* A mouse button down and no key: nothing is read, the button stays down (the keyboard alone
     * is tested). The Space in the queue is not waiting. */
    menu_game.mouse.on = true;
    menu_game.mouse.driver.buttons = 1;
    script.keys = " ";
    script.at = 0;
    menu_c->combat->initiative = 5;
    CHECK(cok_ai_keys(&menu_game, menu_c, &back) && !back && script.at == 0);
    CHECK(menu_c->combat->initiative == 5 && menu_game.mouse.driver.buttons == 1);
    menu_game.mouse.driver.buttons = 0;
    menu_game.mouse.on = false;
    /* Space: the party's computer flags cleared (not the NPC's nor the status 1 one's; the word-1
     * one's status word is 0x101, not 1, so it is cleared), and CINDER's turn given back. */
    script.keys = " ";
    script.at = 0;
    script.pending = true;
    CHECK(cok_ai_keys(&menu_game, menu_c, &back) && back && menu_c->combat->initiative == 0x14);
    CHECK(script.at == 1 && script.flushes == 0);
    CHECK(cok_field_u8(L, plain->record, COK_FIELD_COMPUTER) == 0);
    CHECK(cok_field_u8(L, npc->record, COK_FIELD_COMPUTER) == 1);
    CHECK(cok_field_u8(L, fled->record, COK_FIELD_COMPUTER) == 1);
    CHECK(cok_field_u8(L, word1->record, COK_FIELD_COMPUTER) == 0);
    /* Alt-M and Space both waiting: the reader reads both and keeps Space, so the turn is given
     * back, and Magic is not toggled (no notice, no draw, nothing left waiting). */
    menu_game.combat.magic_on = false;
    script.keys = "~2 ";
    script.at = 0;
    script.pending = true;
    script.messages[0] = '\0';
    uint32_t seed = menu_game.vm.seed;
    back = false;
    menu_c->combat->initiative = 5;
    CHECK(cok_ai_keys(&menu_game, menu_c, &back) && back && menu_c->combat->initiative == 0x14);
    CHECK(script.at == 3 && !menu_game.combat.magic_on && menu_game.vm.seed == seed);
    CHECK(script.messages[0] == '\0' && script.flushes == 0);
    /* Alt-M with the Space not waiting during the call (once: a read clears the wait, so the
     * Space starts waiting only after it): Magic On and its notice, one draw for the notice's wait,
     * and nothing is flushed. */
    menu_game.combat.magic_on = false;
    script.keys = "~2 ";
    script.at = 0;
    script.pending = true;
    script.once = true;
    script.messages[0] = '\0';
    uint32_t want = menu_game.vm.seed;
    cok_tp_random(&want, 1000);
    back = true;
    CHECK(cok_ai_keys(&menu_game, menu_c, &back) && !back && menu_game.combat.magic_on);
    CHECK(strcmp(script.messages, "Magic On;") == 0 && menu_game.vm.seed == want);
    CHECK(script.at == 2 && script.flushes == 0);
    /* The Space waits now: the next poll reads it and gives the turn back, Magic still on. */
    script.once = false;
    script.pending = true;
    back = false;
    CHECK(cok_ai_keys(&menu_game, menu_c, &back) && back && menu_c->combat->initiative == 0x14);
    CHECK(script.at == 3 && menu_game.combat.magic_on && script.flushes == 0);
    /* Alt-X without the Helm: nothing. With it: the gods (the notice, then the battle's end of the
     * turns; no value back). */
    script.keys = "~-";
    script.at = 0;
    script.messages[0] = '\0';
    menu_game.helm = false;
    CHECK(cok_ai_keys(&menu_game, menu_c, &back) && !back && script.at == 2);
    CHECK(strstr(script.messages, "Gods") == NULL && script.flushes == 0);
    script.at = 0;
    menu_game.helm = true;
    battle_map(); /* the battle's ground: the gods centre the arena (6beb:096b) */
    CHECK(cok_ai_keys(&menu_game, menu_c, &back) && !back);
    CHECK(strstr(script.messages, "The Gods intervene!") != NULL && script.flushes == 0);
    menu_game.combat.active = false;
    menu_game.helm = false;
    script.pending = false;
    menu_close();
}

/* The spell picker (src/queen_spells.c; 849a:2080 for Cast): the spells the class may cast by its
 * levels and abilities (849a:0031), the list of the memorised ones with headings and counts
 * (849a:0b39, 05cc), its keys and its screen. Skipped without DQKAssets/ (menu_open opens the
 * game). */

/* CINDER's intelligence, wisdom, race (a word) and class levels for the spell tests. */
static void spell_stats(uint8_t intelligence, uint8_t wisdom, uint16_t race,
                        const uint8_t levels[7])
{
    uint8_t *r = menu_c->record;
    r[0x7b] = intelligence;
    r[0x7d] = wisdom;
    r[0x58] = (uint8_t)race;
    r[0x59] = (uint8_t)(race >> 8);
    memcpy(r + 0xa5, levels, 7);
}

static bool spell_usable(uint8_t spell, bool scroll, uint8_t mode)
{
    menu_game.vm.mode = mode;
    return queen_spell_usable(&menu_game, menu_c, spell, scroll);
}

static void test_spell_usable(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the spells a class may cast not checked");
        return;
    }
    menu_open();
    uint8_t lv[7] = {0};
    /* Kind 0 (Bless 0x01, Cure Light Wounds 0x03): wisdom above 8, and class 0 above 0, class 1
     * above 5 or class 3 above 8. */
    lv[0] = 1;
    spell_stats(0, 8, 0, lv);
    CHECK(!spell_usable(0x03, false, 0));
    spell_stats(0, 9, 0, lv);
    CHECK(spell_usable(0x03, false, 0) && spell_usable(0x01, false, 0));
    CHECK(spell_usable(0x83, false, 0)); /* bit 7 is masked */
    memset(lv, 0, 7);
    lv[1] = 5;
    spell_stats(0, 9, 0, lv);
    CHECK(!spell_usable(0x03, false, 0));
    lv[1] = 6;
    spell_stats(0, 9, 0, lv);
    CHECK(spell_usable(0x03, false, 0));
    lv[1] = 0x80; /* a level byte from 0x80 is large (unsigned) */
    spell_stats(0, 9, 0, lv);
    CHECK(spell_usable(0x03, false, 0));
    lv[1] = 0;
    lv[3] = 8;
    spell_stats(0, 9, 0, lv);
    CHECK(!spell_usable(0x03, false, 0));
    lv[3] = 9;
    spell_stats(0, 9, 0, lv);
    CHECK(spell_usable(0x03, false, 0));
    /* Kind 1 (0x4d): wisdom above 8 and class 4 above 7. */
    memset(lv, 0, 7);
    lv[4] = 7;
    spell_stats(0, 9, 0, lv);
    CHECK(!spell_usable(0x4d, false, 0));
    lv[4] = 8;
    spell_stats(0, 9, 0, lv);
    CHECK(spell_usable(0x4d, false, 0));
    /* Kind 2 (Magic Missile 0x0f, Fireball 0x2f): intelligence above 8, then class 5 above 0
     * (not a human with armour in the battle at class 4 8 or less), or class 4 above 8; with the
     * scroll, class 6 above 10. */
    memset(lv, 0, 7);
    lv[4] = 9;
    spell_stats(8, 0, 0, lv);
    CHECK(!spell_usable(0x0f, false, 0));
    spell_stats(9, 0, 0, lv);
    CHECK(spell_usable(0x0f, false, 0) && spell_usable(0x2f, false, 0));
    lv[4] = 8;
    spell_stats(9, 0, 0, lv);
    CHECK(!spell_usable(0x0f, false, 0));
    lv[5] = 1;
    lv[4] = 0;
    spell_stats(9, 0, 0, lv);
    CHECK(spell_usable(0x0f, false, 0));
    lv[4] = 8;
    lv[5] = 1;
    spell_stats(9, 0, 6, lv);
    menu_c->slots[2] = 1; /* armour as readied (+0x14) */
    CHECK(!spell_usable(0x0f, false, 5)); /* the human's exception, in the battle */
    CHECK(spell_usable(0x0f, false, 0));
    menu_c->slots[2] = 0;
    CHECK(spell_usable(0x0f, false, 5)); /* no armour */
    menu_c->slots[2] = 1;
    spell_stats(9, 0, 3, lv);
    CHECK(spell_usable(0x0f, false, 5)); /* not a human */
    lv[4] = 9;
    spell_stats(9, 0, 6, lv);
    CHECK(spell_usable(0x0f, false, 5)); /* class 4 above 8 */
    menu_c->slots[2] = 0;
    memset(lv, 0, 7);
    lv[4] = 1;
    lv[6] = 10;
    spell_stats(9, 0, 0, lv);
    CHECK(!spell_usable(0x2f, false, 0) && !spell_usable(0x2f, true, 0));
    lv[6] = 11;
    spell_stats(9, 0, 0, lv);
    CHECK(!spell_usable(0x2f, false, 0) && spell_usable(0x2f, true, 0));
    /* Kind 3 (0x39) as kind 0; kind 4 (0x41) and above never. */
    memset(lv, 0, 7);
    lv[3] = 9;
    spell_stats(0, 9, 0, lv);
    CHECK(spell_usable(0x39, false, 0));
    memset(lv, 9, 7);
    spell_stats(9, 9, 0, lv);
    CHECK(!spell_usable(0x41, false, 0) && !spell_usable(0x02, false, 0));
    menu_close();
}

/* CINDER's spells in memory for the list: a level-1 cleric and a level-3 mage's, Magic Missile
 * twice (+0xce 0x0f, 0x0f) with a bit 7 byte that is no spell in the list (0x83). */
static const uint8_t listed[5] = {0x0f, 0x03, 0x2f, 0x0f, 0x83};

static void spell_list_set(void)
{
    static const uint8_t lv[7] = {1, 0, 0, 0, 9, 0, 0};
    spell_stats(9, 9, 0, lv);
    memcpy(menu_c->record + 0xce, listed, sizeof listed);
}

/* queen_spell_pick with keys (script.keys): the spell or the result, the rows logged. */
static int spell_pick_keys(const char *keys)
{
    script.keys = keys;
    script.at = 0;
    script.menus = 0;
    script.rows[0] = '\0';
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    return queen_spell_pick(&menu_game, menu_c, 1);
}

static void test_spell_list(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Cast's spell list not checked");
        return;
    }
    static uint8_t before[320 * 200], after[320 * 200];
    menu_open();
    menu_game.vm.mode = 0;
    spell_list_set();
    /* Headings are rows of their own: the first is a heading, so the first spell (Magic Missile)
     * is the current one; Cure Light Wounds is the second spell, Fireball the third. */
    CHECK(spell_pick_keys("C") == 0x0f);
    CHECK(strcmp(script.rows, "1st Level;\tMagic Missile (2);\tCure Light Wounds;3rd Level;"
                              "\tFireball;") == 0);
    CHECK(spell_pick_keys("\r") == 0x0f);
    CHECK(spell_pick_keys("~P" "C") == 0x03);     /* Down: Cure Light Wounds */
    CHECK(spell_pick_keys("~P~P\r") == 0x2f);     /* Down skips the heading to Fireball */
    CHECK(spell_pick_keys("~P~P~H\r") == 0x03);   /* Up skips it back */
    CHECK(spell_pick_keys("~H\r") == 0x2f);       /* Up wraps past the top heading */
    CHECK(spell_pick_keys("~Q\r") == 0x2f);       /* PgDn to the last spell */
    CHECK(spell_pick_keys("~Q~I\r") == 0x0f);     /* PgUp back to the first */
    CHECK(spell_pick_keys("E") == 0);             /* Exit */
    CHECK(spell_pick_keys("~P~P\x1b") == 0);      /* Escape */
    CHECK(spell_pick_keys("") == -1);             /* the keys run out */
    /* A click on a heading is none: Down to Cure Light Wounds, the click at the first row (the
     * heading "1st Level" at row 5), then Cast gives Cure Light Wounds still. */
    click_x = 16;
    click_y = 8 * 5 + 3;
    CHECK(spell_pick_keys("~P\x01" "C") == 0x03);

    /* The screen: the rows in their colours (the heading light red, the current row light cyan,
     * the others grey), and the title "NAME's" with "Spells in Memory" at strlen(name) + 4 on row
     * 1, in grey. */
    CHECK(spell_pick_keys("") == -1);
    CHECK(row_has(&menu_game, 1, 9, 5, 0x0c) && !row_has(&menu_game, 1, 9, 5, 0x0b));
    CHECK(row_has(&menu_game, 1, 12, 6, 0x0b) && !row_has(&menu_game, 1, 12, 6, 0x0c));
    CHECK(row_has(&menu_game, 1, 12, 7, 0x07) && !row_has(&menu_game, 1, 12, 7, 0x0b));
    CHECK(row_has(&menu_game, 1, 9, 8, 0x0c));
    char name[17];
    cok_field_name(R->character, menu_c->record, name);
    size_t len = strlen(name);
    CHECK(row_has(&menu_game, (int)len + 4, (int)len + 18, 1, 0x07));
    CHECK(!row_has(&menu_game, (int)len + 3, (int)len + 3, 1, 0x07)); /* the blank cell */
    CHECK(row_has(&menu_game, (int)len + 4, (int)len + 4, 1, 0x07)); /* the 'S' at len + 4 */
    CHECK(row_has(&menu_game, (int)len + 1, (int)len + 2, 1, 0x07)); /* the name's "'s" */

    /* Mode 5 (the battle) draws the full window; the title window (the other modes) has the frame
     * under row 2 as well: the screens differ there only. */
    menu_game.vm.mode = 5;
    CHECK(spell_pick_keys("") == -1);
    memcpy(before, menu_game.screen.pixels, sizeof before);
    menu_game.vm.mode = 0;
    CHECK(spell_pick_keys("") == -1);
    memcpy(after, menu_game.screen.pixels, sizeof after);
    CHECK(memcmp(before + 8 * 320, after + 8 * 320, 8 * 320) == 0);
    CHECK(memcmp(before + 16 * 320, after + 16 * 320, 8 * 320) != 0);
    /* Which is which: row 2 as queen_full_window and queen_title_window draw it. */
    static uint8_t full[8 * 320], title[8 * 320];
    queen_full_window(&menu_game);
    memcpy(full, menu_game.screen.pixels + 16 * 320, sizeof full);
    queen_title_window(&menu_game);
    memcpy(title, menu_game.screen.pixels + 16 * 320, sizeof title);
    CHECK(memcmp(before + 16 * 320, full, sizeof full) == 0);   /* mode 5 */
    CHECK(memcmp(after + 16 * 320, title, sizeof title) == 0);  /* mode 0 */

    /* The last memorised byte (+0x156, the scan's 0x88) is listed too: Bless, level 1. */
    memset(menu_c->record + 0xce, 0, 0x89);
    menu_c->record[0xce + 0x88] = 0x01;
    CHECK(spell_pick_keys("C") == 0x01 && strcmp(script.rows, "1st Level;\tBless;") == 0);

    /* Nothing memorised: 0, nothing drawn (no menu, no row, the screen as it was). */
    memset(menu_c->record + 0xce, 0, 0x89);
    menu_game.vm.mode = 0;
    CHECK(spell_pick_keys("C") == 0 && script.rows[0] == '\0');
    memcpy(before, menu_game.screen.pixels, sizeof before);
    CHECK(spell_pick_keys("C") == 0);
    memcpy(after, menu_game.screen.pixels, sizeof after);
    CHECK(memcmp(before, after, sizeof before) == 0);

    /* Mode 0 is View's Spells' list: with the keys out it ends there, the run going on. */
    menu_c->record[0xce] = 0x01;
    script.keys = "";
    script.at = 0;
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    CHECK(queen_spell_pick(&menu_game, menu_c, 0) == -1 && menu_game.vm.status == COK_ECL_OK);
    menu_close();
}

/* A list longer than the 17 rows shown: "Special" (0x39, level 0), "1st Level" with 13 spells
 * (rows 3-15), "2nd Level" at row 16 (the last row shown), 7 spells (rows 17-23). PgDn and PgUp
 * landing on a heading at the bottom or top row shown go one row past it, the list scrolling
 * (1b05:0ca2 through 079b and 0768). */
static void test_spell_list_long(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Cast's long spell list not checked");
        return;
    }
    static const uint8_t bytes[] = {0x39, 0x01, 0x03, 0x05, 0x06, 0x08, 0x09, 0x0a, 0x0b, 0x0c,
                                    0x0d, 0x0e, 0x0f, 0x10, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b,
                                    0x1c};
    static const uint8_t lv[7] = {1, 0, 0, 0, 9, 0, 0};
    menu_open();
    menu_game.vm.mode = 0;
    spell_stats(9, 9, 0, lv);
    memset(menu_c->record + 0xce, 0, 0x89);
    memcpy(menu_c->record + 0xce, bytes, sizeof bytes);
    CHECK(spell_pick_keys("C") == 0x39);
    CHECK(strncmp(script.rows, "Special;\tProt. From Evil, 10' Radius;1st Level;\tBless;", 54) == 0);
    /* PgDn from the first spell: the bottom row shown (16) is "2nd Level": row 17. */
    CHECK(spell_pick_keys("~Q\r") == 0x16);
    /* Down to row 18 (the top row shown is then "1st Level", row 2); PgUp: row 1, scrolling. */
    CHECK(spell_pick_keys("~P~P~P~P~P~P~P~P~P~P~P~P~P~P~P\r") == 0x17);
    CHECK(spell_pick_keys("~P~P~P~P~P~P~P~P~P~P~P~P~P~P~P~I\r") == 0x39);
    menu_close();
}

/* The scroll bar's column beside a list from row 5 (cell 37, and 38 past it): how many of its rows of
 * pixels from first to last are not the window's grey. */
static int bar_ink(int first, int last)
{
    int rows = 0;
    for (int y = first; y <= last; ++y)
        for (int x = 296; x < 312; ++x)
            if (menu_game.screen.pixels[y * 320 + x] != 0x17) {
                ++rows;
                break;
            }
    return rows;
}

/* The thumb's first row of pixels: where the column differs from before's, a screen with the thumb
 * at the track's start (row 50), below that thumb. */
static int bar_thumb(const uint8_t *before)
{
    for (int y = 58; y < 170; ++y)
        if (memcmp(menu_game.screen.pixels + y * 320 + 296, before + y * 320 + 296, 8) != 0) return y;
    return 50;
}

/* A list's scroll bar with the mouse (21e9:0a0f's zones): test_list_scroll's list, 24
 * items in 17 rows, the bar at column 296: its up arrow takes rows 38 to 49, the track 50 to 169 (the thumb 8
 * pixels at 50 + top * 110 / 7), the down arrow 170 to 179. A click on an arrow is a row, on the track above
 * the thumb a page (rows - 1) up, below it a page down, all kept to 0 to 7; the thumb, the pixels beside the
 * bar and past its arrows take nothing. The clicks are one call's keys: the list's top is kept only within a
 * call, so bar_look checks the thumb after each click, before the next key is read. */
static const struct { int x, y, thumb; } bar_steps[] = {
    {299, 172, 65},  /* the down arrow: top 1 */
    {299, 179, 81},  /* its last pixel: top 2 */
    {299, 180, 81},  /* past it: nothing */
    {299, 43, 65},   /* the up arrow: top 1 */
    {299, 37, 65},   /* the pixel above it: nothing */
    {299, 38, 50},   /* its first pixel: top 0 */
    {299, 49, 50},   /* its last pixel at the top: nothing */
    {299, 50, 50},   /* the track's first pixel: the thumb, nothing */
    {299, 50, 50},   /* the thumb's first pixel at the top: nothing */
    {299, 57, 50},   /* its last */
    {299, 58, 160},  /* the track below the thumb: a page down, kept to 7 */
    {299, 169, 160}, /* the track's last pixel, below the thumb: nothing more */
    {299, 165, 160}, /* the thumb (160 to 167) takes nothing */
    {299, 120, 50},  /* the track above the thumb: a page up, to 0 */
    {299, 43, 50},   /* the up arrow at the top: nothing */
    {299, 170, 65},  /* the down arrow's first pixel: top 1 */
    {299, 52, 50},   /* the track above the thumb (65): a page up */
    {304, 172, 50},  /* beside the bar: nothing */
    {303, 172, 65},  /* the bar's last column: the arrow, top 1 */
};
static size_t bar_clicks;
static bool bar_failed;
static uint8_t bar_top[320 * 200];

static void bar_look(void)
{
    size_t n = sizeof bar_steps / sizeof bar_steps[0];
    if (bar_clicks > 0 && bar_thumb(bar_top) != bar_steps[bar_clicks - 1].thumb) {
        fprintf(stderr, "click %zu at %d,%d: thumb %d, not %d\n", bar_clicks, bar_steps[bar_clicks - 1].x,
                bar_steps[bar_clicks - 1].y, bar_thumb(bar_top), bar_steps[bar_clicks - 1].thumb);
        bar_failed = true;
    }
    if (bar_clicks < n && script.keys[script.at] == '\x01') {
        click_x = (int16_t)bar_steps[bar_clicks].x;
        click_y = (int16_t)bar_steps[bar_clicks].y;
        ++bar_clicks;
    }
}

/* The button held: what the game's polls of it give, in order; after them it is up where the pointer
 * was last. The thumb and the pixel's rows of the up arrow seen at a delay (a poll with the button down)
 * are kept. */
typedef struct {
    int x, y, polls;
} hold_at;
static hold_at hold_script[4];
static size_t hold_count;
static int hold_thumbs[200], hold_polls;
static bool hold_down[200], hold_sword[200];
static uint8_t hold_arrows[2][64]; /* the down arrow drawn: up, pressed */

static void arrow_pixels(uint8_t out[64])
{
    for (int y = 0; y < 8; ++y) memcpy(out + 8 * y, menu_game.screen.pixels + (170 + y) * 320 + 296, 8);
}

static void hold_wait(cok_adventure *game, unsigned ms, void *context)
{
    (void)ms;
    (void)context;
    cok_mouse_driver *d = &game->mouse.driver;
    static size_t at;
    if (hold_polls == 0) at = 0;
    while (at < hold_count && hold_script[at].polls == 0) ++at;
    if (at == hold_count) {
        d->buttons = 0;
        return;
    }
    --hold_script[at].polls;
    d->x = hold_script[at].x * 2;
    d->y = hold_script[at].y;
    d->buttons = 1;
    ++hold_polls;
}

static void hold_probe(void)
{
    static uint8_t shown[320 * 200], arrow[64];
    if (hold_polls == 0 || hold_polls > 200) return;
    int n = hold_polls - 1;
    hold_thumbs[n] = bar_thumb(bar_top);
    arrow_pixels(arrow);
    hold_down[n] = memcmp(arrow, hold_arrows[1], sizeof arrow) == 0;
    if (!hold_down[n]) CHECK(memcmp(arrow, hold_arrows[0], sizeof arrow) == 0);
    memcpy(shown, menu_game.screen.pixels, sizeof shown);
    cok_adventure_cursor(&menu_game, shown);
    /* The shield, 16 wide, covers the pointer's own 7 left of it; the sword only 2. */
    int x = menu_game.mouse.driver.x / 2 - 5, y = menu_game.mouse.driver.y;
    hold_sword[n] = true;
    for (int k = -3; k < 8; ++k)
        if (y + k >= 0 && y + k < 200 && shown[(y + k) * 320 + x] != menu_game.screen.pixels[(y + k) * 320 + x])
            hold_sword[n] = false;
}

/* The list with keys, the last of them a click at x, y held as hold says (ended by polls 0); the thumb it leaves. */
static int hold_run(const char *keys, int x, int y, const hold_at *hold)
{
    hold_count = 0;
    while (hold_count < 4 && hold[hold_count].polls > 0) {
        hold_script[hold_count] = hold[hold_count];
        ++hold_count;
    }
    hold_polls = 0;
    click_x = (int16_t)x;
    click_y = (int16_t)y;
    CHECK(spell_pick_keys(keys) == -1 && menu_game.mouse.driver.buttons == 0);

    return bar_thumb(bar_top);
}

/* 21e9:02f3 and 0570: the button held on the list's scroll bar. */
static void test_list_scroll_held(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the lists' scroll bar held not checked");
        return;
    }
    static const uint8_t bytes[] = {0x39, 0x01, 0x03, 0x05, 0x06, 0x08, 0x09, 0x0a, 0x0b, 0x0c,
                                    0x0d, 0x0e, 0x0f, 0x10, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b,
                                    0x1c};
    static const uint8_t lv[7] = {1, 0, 0, 0, 9, 0, 0};
    menu_open();
    menu_game.vm.mode = 0;
    spell_stats(9, 9, 0, lv);
    memset(menu_c->record + 0xce, 0, 0x89);
    memcpy(menu_c->record + 0xce, bytes, sizeof bytes);
    menu_game.mouse.driver.installed = true;
    menu_game.hooks.device_wait = hold_wait;
    CHECK(spell_pick_keys("") == -1);
    memcpy(bar_top, menu_game.screen.pixels, sizeof bar_top);
    CHECK(bar_thumb(bar_top) == 50);
    arrow_pixels(hold_arrows[0]);
    /* The arrow pressed is ALWAYS 15. */
    uint8_t *data = NULL;
    size_t size;
    hlib_library always;
    const uint8_t *record;
    size_t length;
    CHECK(hlib_read_file("DQKAssets/DISK1/ALWAYS.TLB", &data, &size) == HLIB_OK &&
          hlib_parse(data, size, &always) == HLIB_OK && hlib_record(&always, 15, &record, &length) == HLIB_OK);
    static uint8_t kept[320 * 200];
    memcpy(kept, menu_game.screen.pixels, sizeof kept);
    cok_vga_draw_record(&menu_game.screen, &always, 15, 170, 296, NULL, NULL);
    arrow_pixels(hold_arrows[1]);
    memcpy(menu_game.screen.pixels, kept, sizeof kept);
    free(data);
    CHECK(memcmp(hold_arrows[0], hold_arrows[1], sizeof hold_arrows[0]) != 0);
    delay_probe = hold_probe;
    /* The down arrow for 35 polls of 10 ms: a row at once, then one each 7 ticks (96 ms); pressed all along. */
    CHECK(hold_run("\x01", 299, 172, (hold_at[4]){{299, 172, 35}}) == 50 + 4 * 110 / 7);
    CHECK(hold_polls == 35 && hold_thumbs[0] == 65 && hold_thumbs[8] == 65 && hold_thumbs[11] == 81);
    CHECK(hold_down[0] && hold_down[34]);
    /* Held on, it stops at the last row. */
    CHECK(hold_run("\x01", 299, 172, (hold_at[4]){{299, 172, 150}}) == 160);
    /* The pointer off the arrow (its gap below, 178, is no longer it): drawn as it was, no more rows; back on it,
     * pressed, and the row that is due. The bar's cursor stays the sword. */
    CHECK(hold_run("\x01", 299, 172, (hold_at[4]){{299, 172, 2}, {299, 178, 20}, {299, 172, 2}}) == 81);
    CHECK(hold_down[1] && !hold_down[3] && !hold_down[21] && hold_down[23]);
    CHECK(hold_thumbs[21] == 65 && hold_thumbs[23] == 81);
    CHECK(hold_run("\x01", 299, 172, (hold_at[4]){{250, 100, 20}}) == 65);
    CHECK(hold_sword[2] && hold_sword[19]);
    /* A press in the gap past the arrow: one row, whatever the time. */
    CHECK(hold_run("\x01", 299, 179, (hold_at[4]){{299, 179, 60}}) == 65);
    /* The track: a page at once (the list has only 7 rows more than it shows), then none, the thumb past the
     * pointer; the up arrow's row, held. */
    CHECK(hold_run("\x01", 299, 100, (hold_at[4]){{299, 100, 60}}) == 160);
    /* The thumb dragged from 52 to 106: 54 of 110 pixels, 7 rows, rounded to 3 (47); seen under the pointer. */
    CHECK(hold_run("\x01", 299, 52, (hold_at[4]){{299, 106, 5}}) == 50 + 3 * 110 / 7);
    CHECK(hold_thumbs[1] == 104);
    CHECK(hold_run("\x01", 299, 52, (hold_at[4]){{299, 108, 5}}) == 50 + 4 * 110 / 7);
    /* Past the track's end, kept on it; 12 pixels left of the bar still a drag, 13 back where it was; so
     * 40 rows past the end, and one more. */
    CHECK(hold_run("\x01", 299, 52, (hold_at[4]){{299, 190, 5}}) == 160);
    CHECK(hold_run("\x01", 299, 52, (hold_at[4]){{284, 150, 5}}) == 50 + 6 * 110 / 7);
    CHECK(hold_run("\x01", 299, 52, (hold_at[4]){{299, 150, 5}, {283, 150, 5}}) == 50);
    CHECK(hold_thumbs[4] == 148 && hold_thumbs[9] == 50);
    CHECK(hold_run("\x01", 299, 52, (hold_at[4]){{315, 150, 5}}) == 50 + 6 * 110 / 7);
    CHECK(hold_run("\x01", 299, 52, (hold_at[4]){{316, 150, 5}}) == 50);
    CHECK(hold_run("\x01", 299, 52, (hold_at[4]){{299, 199, 5}}) == 160);
    delay_probe = NULL;
    /* One row more than fit (18): the thumb at one end or the other. */
    memset(menu_c->record + 0xce + 15, 0, sizeof bytes - 15);
    menu_game.hooks.device_wait = NULL;
    CHECK(hold_run("", 0, 0, (hold_at[4]){{0, 0, 0}}) == 50);
    CHECK(hold_run("\x01", 299, 172, (hold_at[4]){{0, 0, 0}}) == 160);
    CHECK(hold_run("\x01\x01", 299, 100, (hold_at[4]){{0, 0, 0}}) == 50);
    menu_close();
    /* 300 items in 10 rows (the track 52 pixels, a page 9 rows): the pages of a held track end once the thumb is
     * past the pointer, 74 from above (row 135), 79 from the list's end (Up from its first row; row 164). */
    menu_open();
    menu_game.mouse.driver.installed = true;
    static const char *const bar[] = {"Select"};
    static const char *items[300];
    for (size_t i = 0; i < 300; ++i) items[i] = "x";
    for (int up = 0; up < 2; ++up) {
        size_t at = 0;
        menu_game.hooks.device_wait = NULL;
        script.keys = "";
        script.at = 0;
        CHECK(queen_list_menu(&menu_game, "", bar, 1, items, 300, &at, 1, 5, 15, 0x26) == -1);
        memcpy(bar_top, menu_game.screen.pixels, sizeof bar_top);
        menu_game.hooks.device_wait = hold_wait;
        hold_script[0] = (hold_at){299, 80, 500};
        hold_count = 1;
        hold_polls = 0;
        click_x = 299;
        click_y = 80;
        script.keys = up ? "~H\x01" : "\x01";
        script.at = 0;
        menu_game.vm.abort = false;
        at = 0;
        CHECK(queen_list_menu(&menu_game, "", bar, 1, items, 300, &at, 1, 5, 15, 0x26) == -1);
        CHECK(bar_thumb(bar_top) == (up ? 79 : 74) && at == (up ? 299 : 0));
    }
    menu_close();
}

/* 2aa6:15e3 reads the mouse and the keyboard apart: a key typed as a click comes waits for the next read
 * (the earlier games' 1614:025b reads it in the click's place). */
static int click_then_key[2], click_key_at;

static int click_key_read(void *context)
{
    (void)context;
    return click_key_at < 2 ? click_then_key[click_key_at++] : -1;
}

static bool click_key_pending(cok_adventure *game, void *context)
{
    (void)game;
    (void)context;
    return click_key_at == 1;
}

static void test_click_then_key(void)
{
    if (!have_assets()) return;
    menu_open();
    menu_game.mouse.driver.installed = menu_game.mouse.on = true;
    menu_game.keys.read = click_key_read;
    menu_game.hooks.key_pending = click_key_pending;
    click_then_key[0] = COK_KEY_DEVICE;
    click_then_key[1] = 'x';
    click_key_at = 0;
    menu_game.mouse.driver.buttons = 1;
    cok_keyboard k = cok_adventure_keyboard(&menu_game);
    CHECK(k.read(k.context) == 13 && menu_game.pointer.clicked);
    CHECK(k.read(k.context) == 'x' && !menu_game.pointer.clicked);
    menu_close();
}

static void test_list_scroll_mouse(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the lists' scroll bar with the mouse not checked");
        return;
    }
    static const uint8_t bytes[] = {0x39, 0x01, 0x03, 0x05, 0x06, 0x08, 0x09, 0x0a, 0x0b, 0x0c,
                                    0x0d, 0x0e, 0x0f, 0x10, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b,
                                    0x1c};
    static const uint8_t lv[7] = {1, 0, 0, 0, 9, 0, 0};
    static char keys[sizeof bar_steps / sizeof bar_steps[0] + 1];
    menu_open();
    menu_game.vm.mode = 0;
    spell_stats(9, 9, 0, lv);
    memset(menu_c->record + 0xce, 0, 0x89);
    memcpy(menu_c->record + 0xce, bytes, sizeof bytes);
    CHECK(spell_pick_keys("") == -1);
    memcpy(bar_top, menu_game.screen.pixels, sizeof bar_top);
    CHECK(bar_thumb(bar_top) == 50);
    size_t n = sizeof bar_steps / sizeof bar_steps[0];
    memset(keys, '\x01', n);
    keys[n] = '\0';
    bar_clicks = 0;
    bar_failed = false;
    script.look = bar_look;
    CHECK(spell_pick_keys(keys) == -1);
    script.look = NULL;
    CHECK(bar_clicks == n);
    CHECK(!bar_failed);
    /* A list too short to scroll has no bar: the list's rows run to the bar's column, so a click there is a
     * row's (the list is as wide as with a bar), and the screen gets no bar. */
    menu_close();
    menu_open();
    menu_game.vm.mode = 0;
    spell_list_set();
    CHECK(spell_pick_keys("") == -1 && bar_ink(40, 175) == 0);
    click_x = 299;
    click_y = 172;
    CHECK(spell_pick_keys("\x01") == -1 && bar_ink(40, 175) == 0);
    menu_close();
}

/* A list longer than its rows (1bdb:1f25, 1b05:0055, 0b03, 0ca2): the scroll bar (21e9:082d) beside
 * it, the rows where the keys left them, and a list that comes back at a row kept as it was. The
 * list is test_spell_list_long's: 24 rows in 17, headings at 0, 2 and 16. */
static void test_list_scroll(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the lists' scroll bar not checked");
        return;
    }
    static const uint8_t bytes[] = {0x39, 0x01, 0x03, 0x05, 0x06, 0x08, 0x09, 0x0a, 0x0b, 0x0c,
                                    0x0d, 0x0e, 0x0f, 0x10, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b,
                                    0x1c};
    static const uint8_t lv[7] = {1, 0, 0, 0, 9, 0, 0};
    static uint8_t top[320 * 200];
    menu_open();
    menu_game.vm.mode = 0;
    spell_list_set();
    CHECK(spell_pick_keys("") == -1 && bar_ink(40, 175) == 0); /* five rows: no bar */
    spell_stats(9, 9, 0, lv);
    memset(menu_c->record + 0xce, 0, 0x89);
    memcpy(menu_c->record + 0xce, bytes, sizeof bytes);
    CHECK(spell_pick_keys("") == -1);
    memcpy(top, menu_game.screen.pixels, sizeof top);
    CHECK(bar_ink(40, 47) > 0 && bar_ink(50, 57) > 0 && bar_ink(58, 160) > 0 && bar_ink(170, 177) > 0);
    CHECK(row_has(&menu_game, 1, 9, 5, 0x0c));
    /* Up from the first spell: the last, the seven rows scrolled off, the thumb 110 pixels down. */
    CHECK(spell_pick_keys("~H") == -1 && bar_thumb(top) == 160);
    CHECK(row_has(&menu_game, 1, 15, 21, 0x0b));
    /* PgDn: row 17, one row scrolled: 110 / 7 pixels down. */
    CHECK(spell_pick_keys("~Q") == -1 && bar_thumb(top) == 50 + 110 / 7);
    /* Down from the last: the first spell with its heading, the list as it began. */
    CHECK(spell_pick_keys("~H~P") == -1 && memcmp(top, menu_game.screen.pixels, sizeof top) == 0);
    /* PgUp to the first spell from a scrolled list: its heading too. */
    CHECK(spell_pick_keys("~H~I~I") == -1 && memcmp(top, menu_game.screen.pixels, sizeof top) == 0);
    /* The last spell, then Up row by row to the first (the headings at 16 and 2 passed): it is at the
     * top, its heading hidden; Up shows the heading and keeps the spell; Up again wraps. */
#define UPS "~H~H~H~H~H~H~H~H~H~H~H~H~H~H~H~H~H~H~H~H"
    CHECK(spell_pick_keys("~H" UPS) == -1);
    CHECK(row_has(&menu_game, 1, 15, 5, 0x0b) && !row_has(&menu_game, 1, 15, 5, 0x0c));
    CHECK(spell_pick_keys("~H" UPS "~H") == -1);
    CHECK(memcmp(top, menu_game.screen.pixels, sizeof top) == 0);
    CHECK(spell_pick_keys("~H" UPS "~H\r") == 0x39);
    CHECK(spell_pick_keys("~H" UPS "~H~H\r") == 0x1c);
#undef UPS

    /* A row kept (Memorize's list, mode 2, ten rows): Down past the last row, two Ups, taken; the
     * list comes back with the same rows, not with the row kept at the bottom (DS:1d14). */
    static uint8_t left[320 * 80], back[320 * 80];
    int index = -1;
    bool nonempty = false;
    menu_game.vm.abort = false;
    script.keys = "~P~P~P~P~P~P~P~P~P~P~P~P~H~H";
    script.at = 0;
    CHECK(queen_spell_list(&menu_game, menu_c, 0, 2, &index, &nonempty) == -1 && index == 12);
    memcpy(left, menu_game.screen.pixels + 40 * 320, sizeof left);
    menu_game.vm.abort = false;
    script.keys = "\r";
    script.at = 0;
    CHECK(queen_spell_list(&menu_game, menu_c, 0, 2, &index, &nonempty) == bytes[10] && index == 12);
    menu_game.vm.abort = false;
    script.keys = "";
    script.at = 0;
    CHECK(queen_spell_list(&menu_game, menu_c, 0, 2, &index, &nonempty) == -1 && index == 12);
    memcpy(back, menu_game.screen.pixels + 40 * 320, sizeof back);
    CHECK(memcmp(left, back, sizeof left) == 0);
    /* PgDn from the bottom row shown (9) goes on by the rows less one: 18. */
    index = -1;
    menu_game.vm.abort = false;
    script.keys = "~Q~Q";
    script.at = 0;
    CHECK(queen_spell_list(&menu_game, menu_c, 0, 2, &index, &nonempty) == -1 && index == 18);
    /* A row kept past the list's end is its last (1b05:0055), not its first. */
    index = 100;
    menu_game.vm.abort = false;
    script.keys = "\r";
    script.at = 0;
    CHECK(queen_spell_list(&menu_game, menu_c, 0, 2, &index, &nonempty) == 0x1c && index == 23);
    /* The same after the list grew shorter: still a full window, the last row at its bottom. */
    memset(menu_c->record + 0xce + 12, 0, 0x89 - 12);
    for (int pass = 0; pass < 2; ++pass) {
        index = pass == 0 ? 100 : -1;
        menu_game.vm.abort = false;
        script.keys = pass == 0 ? "" : "~H";
        script.at = 0;
        CHECK(queen_spell_list(&menu_game, menu_c, 0, 2, &index, &nonempty) == -1);
        memcpy(pass == 0 ? left : back, menu_game.screen.pixels + 40 * 320, sizeof left);
    }
    CHECK(memcmp(left, back, sizeof left) == 0);
    menu_close();
}

/* Cast (dqk 52db:2543, 849a:145b, 52db:1f78, 52db:1e78, 849a:21b5; queen_cast.c): the command, the
 * cast at once and by its time, the targets by kind, the abort, the dispatch's stop. Each runs on
 * CINDER in the battle (aim_open) with the keys set by cast_keys; the caster is the selected member. */
static void cast_keys(const char *keys)
{
    script.keys = keys;
    script.at = 0;
    script.menus = 0;
    script.messages[0] = '\0';
    script.all[0] = '\0';
    script.sounds[0] = '\0';
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    menu_game.vm.character = menu_c->record;
}

static bool cast_said(const char *text)
{
    return strstr(script.messages, text) != NULL;
}

/* A battle for Cast: CINDER with her memorised spells (the list's: MM 0x0f, CLW 0x03, 0x2f, 0x83) and
 * a readied cast, a foe beside her (6, 5) unless no_foe. */
static cok_character *cast_open(bool foe)
{
    aim_open();
    spell_list_set();
    menu_c->combat->may_cast = 1;
    cok_character *beside = foe ? aim_foe(6, 5, 1) : NULL;
    cast_keys("");
    return beside;
}

/* CLW's Cast (time 1) from the battle with a foe of initiative init at the turn after the caster's
 * (turn 4): whether the caster moved past it, and the seed after. */
static uint32_t cast_clw_order(uint8_t init, bool *moved)
{
    cok_combat *k = &menu_game.combat;
    cast_open(false);
    cok_character *foe = aim_foe(7, 5, 1);
    foe->combat->initiative = (int8_t)init;
    k->turn_index = 3;
    k->turn[3] = menu_c;
    k->turn[4] = foe;
    k->turn[5] = NULL;
    cast_keys("");
    bool done = false;
    CHECK(queen_cast_command(&menu_game, menu_c, 3, false, &done) && done);
    CHECK(menu_c->combat->spell == 3 && menu_c->combat->initiative == 4);
    *moved = k->turn[3] == foe;
    return menu_game.vm.seed;
}

static void test_cast_command(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the Cast command not checked");
        return;
    }
    cok_combat *k = &menu_game.combat;
    bool done = true;
    /* C, then Escape at the list: the arena and the command menu again (no draw, the turn kept). */
    cast_open(false);
    uint32_t seed = menu_game.vm.seed;
    CHECK(menu_run("C\x1b") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->combat->initiative == 5 && menu_game.vm.seed == seed && script.menus >= 2);
    CHECK(strstr(script.all, "Cast") != NULL);
    /* A camp-only spell (Read Magic 0x12, the word at +0x0f 0): "Camp Only Spell" on the bar, no turn
     * ended. */
    cast_open(false);
    cast_keys("");
    CHECK(queen_cast_command(&menu_game, menu_c, 0x12, true, &done) && !done);
    CHECK(cast_said("Camp Only Spell") && menu_c->combat->initiative == 5);
    /* Underwater (var 0x3c) with 0x2f: "That has no effect underwater!". */
    cast_keys("");
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 1);
    CHECK(queen_cast_command(&menu_game, menu_c, 0x2f, true, &done) && !done);
    CHECK(cast_said("That has no effect underwater!"));
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 0);
    /* CLW (time 5 / 3 = 1): "Begins Casting", the spell kept, the initiative less 1, the caster moved
     * past a higher initiative (the list's next), the turn ended for the cast, turn_index less one. */
    cast_open(false);
    cok_character *foe = aim_foe(7, 5, 1);
    foe->combat->initiative = 6;
    k->turn_index = 3;
    k->turn[3] = menu_c;
    k->turn[4] = foe;
    k->turn[5] = NULL;
    CHECK(queen_cast_command(&menu_game, menu_c, 3, false, &done) && done);
    CHECK(menu_c->combat->spell == 3 && menu_c->combat->initiative == 4);
    CHECK(k->turn[3] == foe && k->turn[4] == menu_c && k->turn_index == 2);
    /* Floor 1: an initiative of 1 stays 1. */
    menu_c->combat->initiative = 1;
    k->turn_index = 3;
    k->turn[3] = menu_c;
    k->turn[4] = NULL;
    CHECK(queen_cast_command(&menu_game, menu_c, 3, false, &done) && done);
    CHECK(menu_c->combat->initiative == 1 && k->turn[3] == menu_c && k->turn_index == 2);
    /* A tie with the foe's initiative is the 1d2's (60f4:1216): the die is the cast's last draw, so
     * a foe of 4 (a tie) leaves the seed one die further on than a foe of 6 (no die), and a foe of 3
     * (below) leaves it where the foe of 6 does; the die decides the order. */
    bool moved6, moved4, moved3;
    uint32_t s6 = cast_clw_order(6, &moved6);
    uint32_t s4 = cast_clw_order(4, &moved4);
    uint32_t s3 = cast_clw_order(3, &moved3);
    CHECK(moved6 && !moved3 && s3 == s6);
    uint32_t die_seed = s6;
    uint8_t die = cok_dice(&die_seed, 1, 2);
    CHECK(s4 == die_seed && moved4 == (die == 1));
    /* MM at once (time 0): the Aim gives the foe (N, then T), the cast runs, the turn ends, the spell is
     * forgotten (its byte marked 0x80), the foe is hurt. */
    foe = cast_open(true);
    cast_keys("NT");
    uint8_t hp_before = cok_field_u8(R->character, foe->record, COK_FIELD_HIT_POINTS);
    CHECK(queen_cast_command(&menu_game, menu_c, 0x0f, false, &done) && done);
    CHECK(menu_c->combat->initiative == 0 && (menu_c->record[0xce] & 0x80) != 0); /* MM is first in the list */
    CHECK(cok_field_u8(R->character, foe->record, COK_FIELD_HIT_POINTS) < hp_before);
    menu_close();
}

/* The targets (52db:1f78) by kind, the abort (52db:2543's Abort Spell) and the dispatch (849a:21b5). */
static void test_cast_targets(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the cast's targets not checked");
        return;
    }
    cok_combat *k = &menu_game.combat;
    bool done = false;
    cok_character *beside = cast_open(true);
    /* Kind 0 (Shield 0x13: the caster alone, no Aim): entry 1 is herself, one target. */
    cast_keys("");
    CHECK(queen_targets(&menu_game, menu_c, 0x13, false, &done) && done);
    CHECK(menu_game.spell_targets[1] == menu_c && menu_game.spell_target_count == 1);
    /* Kind 4 (CLW): Target on herself, one pick; Exit with no pick: done clear, the cell unchanged. */
    cast_keys("T");
    CHECK(queen_targets(&menu_game, menu_c, 3, false, &done) && done);
    CHECK(menu_game.spell_targets[1] == menu_c && menu_game.spell_target_count == 1);
    cast_keys("E");
    CHECK(queen_targets(&menu_game, menu_c, 3, false, &done) && !done);
    /* The cell is the caster's (set at the start, as 1f78 does; picks 0 leaves it). */
    CHECK(menu_game.spell_target_count == 0 && menu_game.spell_x == 5 && menu_game.spell_y == 5);
    /* Entry 0 is cleared, a stale entry past the count is kept. */
    CHECK(menu_game.spell_targets[0] == NULL);
    /* Kind 6 (0x17, three picks): herself refused ("Cannot target yourself"), then the foe, then the
     * foe again ("Already been targeted"), then Exit: one target, the foe, the cell her foe's. */
    cast_keys("TNTTE");
    done = true;
    CHECK(queen_targets(&menu_game, menu_c, 0x17, false, &done) && done);
    CHECK(cast_said("Cannot target yourself") && cast_said("Already been targeted"));
    CHECK(menu_game.spell_target_count == 1 && menu_game.spell_targets[1] == beside);
    CHECK(menu_game.spell_x == 6 && menu_game.spell_y == 5 && menu_game.effects.rolls.images == 0);
    /* An area (0x2f with var 0x22 0: radius 2) around herself, Target: both sides listed, images 1. */
    cast_keys("T");
    done = true;
    aim_foe(4, 5, 0);
    CHECK(queen_targets(&menu_game, menu_c, 0x2f, false, &done) && done);
    CHECK(menu_game.effects.rolls.images == 1 && menu_game.spell_target_count >= 3);
    bool foe_listed = false, ally_listed = false;
    for (unsigned i = 1; i <= menu_game.spell_target_count; ++i) {
        if (menu_game.spell_targets[i] == beside) foe_listed = true;
        if (menu_game.spell_targets[i] != NULL &&
            cok_field_u8(R->character, menu_game.spell_targets[i]->record, COK_FIELD_HOSTILE) == 0)
            ally_listed = true;
    }
    CHECK(foe_listed && ally_listed && k->listed_count >= 2);
    /* Only entry 0 is cleared: a one-target cast after the area keeps the area's stale entry 2. */
    cok_character *stale = menu_game.spell_targets[2];
    cast_keys("T");
    CHECK(queen_targets(&menu_game, menu_c, 3, false, &done) && done && menu_game.spell_target_count == 1);
    CHECK(stale != NULL && menu_game.spell_targets[2] == stale);
    /* Abort: Exit at the Aim, then Yes: "Spell Aborted", the spell marked, not done, the turn kept. */
    cast_open(false);
    cast_keys("EY");
    done = true;
    CHECK(queen_cast(&menu_game, 3, false, true, &done) && !done);
    CHECK(cast_said("Spell Aborted") && menu_c->record[0xce + 1] == 0x83);
    /* No: the Aim again, then Exit and Yes: the keys all read. */
    cast_open(false);
    cast_keys("ENEY");
    CHECK(queen_cast(&menu_game, 3, false, true, &done) && !done && script.at == 4);
    CHECK(cast_said("Spell Aborted"));
    /* The dispatch: an unported spell (0x5f, no routine in the original: the stop cites DS:af45; no Aim; Shield is a plain apply now)
     * runs its flight and forgets it, then stops at its cited routine (DS:af45 + 0x17c). The byte is marked (0xdf). */
    cast_open(false);
    menu_c->record[0xce] = 0x5f;
    cast_keys("");
    CHECK(!queen_cast(&menu_game, 0x5f, false, true, &done));
    CHECK(menu_game.vm.status == COK_ECL_UNPORTED && strstr(menu_game.error, "af45 + 0x17c") != NULL);
    CHECK(menu_c->record[0xce] == 0xdf);
    /* A ported handler runs: CLW on herself (the Aim's T), the spell marked, the cast over. */
    cast_open(false);
    cast_keys("T");
    done = true;
    CHECK(queen_cast(&menu_game, 3, false, true, &done) && done && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_game.effects.rolls.spell == 0 && menu_game.effects.rolls.images == 0);
    menu_close();
}

/* Part 53a: a whole cast of Bestow Curse (0x2c) or Cause Disease (0x28) by a cleric on herself, seen, and with an invisibility
 * (0x19) the cast ends (148f:1b2a): the level left on the stack is then another (queen_cast.c's stale levels). */
static uint8_t stale_cast_level(uint8_t spell, uint8_t id, bool invisible)
{
    const cok_character_layout *L = R->character;
    for (uint32_t seed = 1; seed < 400; ++seed) {
        cast_open(false);
        cok_field_set8_at(L, menu_c->record, COK_FIELD_CLASS_LEVEL, 0, 12);
        for (unsigned k = 0; k < 5; ++k) cok_field_set8_at(L, menu_c->record, COK_FIELD_SAVING_THROW, k, 21);
        if (invisible) CHECK(cok_character_add_effect(menu_c, 0x19, 9, 0, false) != NULL);
        cast_keys("T");
        menu_game.vm.seed = seed;
        bool done = false;
        CHECK(queen_cast(&menu_game, spell, false, true, &done) && done && menu_game.vm.status == COK_ECL_OK);
        CHECK(cok_character_find_effect(menu_c, 0x19) == NULL);
        const cok_effect *e = cok_character_find_effect(menu_c, id);
        if (e != NULL) return e->value;
    }
    return 0;
}

static void test_stale_revealed(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the stale levels of a cast not checked");
        return;
    }
    CHECK(stale_cast_level(0x2c, 0x24, true) == 0x87);
    CHECK(stale_cast_level(0x2c, 0x24, false) == 31);
    CHECK(stale_cast_level(0x28, 0x22, true) == 0x8b);
    CHECK(stale_cast_level(0x28, 0x22, false) == 10);
    menu_close();
}

/* The forget's place (dqk 849a:145b): a spell is forgotten after its flight and its burst, before its handler
 * (the handler's stop leaves the byte marked), and an item's cast forgets nothing and says no "Casts a Spell"
 * (the announce is the spell's own, 7fd8:45d7). */
static void test_cast_forget(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the cast's forget and announce not checked");
        return;
    }
    bool done = false;
    /* A Delayed Blast Fireball (0x73): its flight (the Fireball family's picture, one frame) and its burst
     * run, the byte is forgotten (0xf3), then the handler (queen_area.c, band b2) runs to its end. */
    cast_open(true);
    menu_c->record[0xce] = 0x73;
    cast_keys("T");
    CHECK(queen_cast(&menu_game, 0x73, false, true, &done) && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->record[0xce] == 0xf3);
    /* A ported spell (CLW 0x03) cast from the list: the announce, then the byte marked. */
    cast_open(true);
    menu_c->record[0xce] = 0x03;
    cast_keys("T");
    CHECK(queen_cast(&menu_game, 3, false, true, &done) && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.prints, "Casts a Spell") != NULL && menu_c->record[0xce] == 0x83);
    /* An item's cast (rolls.item set): no announce, the byte kept. */
    cast_open(true);
    menu_c->record[0xce] = 0x03;
    cast_keys("T");
    menu_game.effects.rolls.item = 1;
    CHECK(queen_cast(&menu_game, 3, false, true, &done) && menu_game.vm.status == COK_ECL_OK);
    menu_game.effects.rolls.item = 0;
    CHECK(strstr(script.prints, "Casts a Spell") == NULL && menu_c->record[0xce] == 0x03);
    menu_close();
}

/* The screen's bytes (the whole VGA screen) and a burst's spark: frame drawn at (9, 9) over base, the screen then
 * copied to out. */
static size_t screen_bytes(void)
{
    return (size_t)menu_game.screen.units * 8 * menu_game.screen.height;
}

static uint8_t picture_base[64000], picture_got[64000], picture_want[64000];

static void spark_over(const uint8_t *base, unsigned frame, uint8_t *out)
{
    CHECK(screen_bytes() <= sizeof picture_base);
    memcpy(menu_game.screen.pixels, base, screen_bytes());
    CHECK(cok_dark_queen_burst_spark(&menu_game, (uint8_t)frame, 9, 9));
    memcpy(out, menu_game.screen.pixels, screen_bytes());
}

/* The Fireball family's picture by facing (dqk 51c2:0fc8): for each facing 0-7 and slot 0x20 or 0x14, the frame is
 * the one cok_arena_missile_frame builds from the slot, image and mirror the original gives it (odd: slot + 1, image
 * for 3 and 5, mirror for 5 and 7; even: slot + dir % 4, image dir / 4; slot 0x14 kept). The images and mirrors
 * differ on the ground, so the pictures are told apart. */
static void test_direction_picture(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the Fireball family's picture not checked");
        return;
    }
    aim_open();
    memcpy(picture_base, menu_game.screen.pixels, screen_bytes());
    /* The pictures told apart: the icon's two images and its mirror differ (else the checks below prove nothing). */
    static uint8_t other[64000];
    CHECK(cok_arena_missile_frame(&menu_game, 0x20, 0, 0, false));
    spark_over(picture_base, 0, picture_want);
    CHECK(cok_arena_missile_frame(&menu_game, 0x20, 1, 0, false));
    spark_over(picture_base, 0, other);
    CHECK(memcmp(picture_want, other, screen_bytes()) != 0);
    CHECK(cok_arena_missile_frame(&menu_game, 0x20, 0, 0, true));
    spark_over(picture_base, 0, other);
    CHECK(memcmp(picture_want, other, screen_bytes()) != 0);
    static const uint8_t slots[2] = {0x20, 0x14};
    for (unsigned dir = 0; dir < 8; ++dir)
        for (unsigned k = 0; k < 2; ++k) {
            uint8_t slot = slots[k], image = (uint8_t)(dir / 4), want_slot = slot;
            bool mirror = false;
            if (dir & 1) {
                image = dir == 3 || dir == 5;
                mirror = dir == 5 || dir == 7;
                if (slot != 0x14) want_slot = (uint8_t)(slot + 1);
            } else if (slot != 0x14) {
                want_slot = (uint8_t)(slot + dir % 4);
            }
            CHECK(queen_direction_picture(&menu_game, (uint8_t)dir, slot) && menu_game.vm.status == COK_ECL_OK);
            spark_over(picture_base, 0, picture_got);
            CHECK(cok_arena_missile_frame(&menu_game, want_slot, image, 0, mirror));
            spark_over(picture_base, 0, picture_want);
            CHECK(memcmp(picture_got, picture_want, screen_bytes()) == 0);
        }
    menu_close();
}

/* The rings from first to last at offset 0 (ox = oy = 0): the draws of queen_burst's rings, as the test writes them. */
static uint32_t rings_model(uint32_t seed, unsigned first, unsigned last)
{
    for (unsigned i = first; i <= last; ++i)
        for (unsigned j = 0; j < 2 * i - 1; ++j) {
            unsigned a = cok_tp_random(&seed, 180);
            int tx = (int8_t)cok_data_held(R->data, 0x5976 + (a + 45) % 180);
            int ty = (int8_t)cok_data_held(R->data, 0x5976 + a);
            int px = ((int)tx * (int)i + 50) / 100, py = ((int)ty * (int)i + 50) / 100;
            if (px >= -9 && px <= 9 && py >= -9 && py <= 9) cok_tp_random(&seed, 4);
        }
    return seed;
}

/* The seed at a burst at the caster's own cell: the flight's draws (the pose's, none for the missile: no missile to the
 * own cell), read where the spell 0x5f (no routine: its stop is DS:af45 + 0x17c, after the flight, no burst) stops. Lightning
 * (0x33) is ported (band b3): it runs its handler at the own cell, so it no longer stops before its draws. */
static uint32_t own_cell_flight(uint32_t start)
{
    cast_open(false);
    menu_c->record[0xce] = 0x5f;
    cok_ecl_set_var(&menu_game.vm, COK_VAR_3D, 0);
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 0);
    cast_keys("T");
    menu_game.vm.seed = start;
    bool done = false;
    CHECK(!queen_cast(&menu_game, 0x5f, false, true, &done));
    CHECK(menu_game.vm.status == COK_ECL_UNPORTED && strstr(menu_game.error, "af45 + 0x17c") != NULL);
    uint32_t entry = menu_game.vm.seed;
    menu_close();
    return entry;
}

/* The same at a foe's cell (9, 5), the caster's aim by N then T: the missile to the foe draws (its flight is not the own
 * cell's), so a foe's burst base is read the same way, where Potion of Speed stops. */
static uint32_t foe_flight(uint32_t start)
{
    cast_open(false);
    aim_foe(9, 5, 1);
    menu_c->record[0xce] = 0x5f;
    cok_ecl_set_var(&menu_game.vm, COK_VAR_3D, 0);
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 0);
    cast_keys("NT");
    menu_game.vm.seed = start;
    bool done = false;
    CHECK(!queen_cast(&menu_game, 0x5f, false, true, &done));
    CHECK(menu_game.vm.status == COK_ECL_UNPORTED && strstr(menu_game.error, "af45 + 0x17c") != NULL);
    uint32_t entry = menu_game.vm.seed;
    menu_close();
    return entry;
}

/* The draws of the handler alone for spell from seed (queen_spell_handler, on the caster and targets the cast left
 * in place): the seed after it. The cast's draws after the burst are these, so a burst's draws are checked by them. */
static uint32_t handler_draws(uint8_t spell, uint32_t seed)
{
    menu_game.effects.rolls.spell = spell;
    menu_game.vm.seed = seed;
    queen_spell_fn *handler = queen_spell_handler(spell);
    CHECK(handler != NULL && handler(&menu_game) && menu_game.vm.status == COK_ECL_OK);
    menu_game.effects.rolls.spell = 0;
    return menu_game.vm.seed;
}

/* The Delayed Blast Fireball's flight (queen_cast.c's switch): its burst's radius is 2 with var 0x22 0 and 3 with 1
 * (on the open ground 2). The cast is at the caster's own cell (CINDER at 5, 5: no missile, the offset 0), from the
 * same seed, so the radius 3 run's draws are the radius 2 run's (rings 1-7) and rings 8-10 after them, as rings_model
 * draws. The handler (queen_area.c, band b2) runs after the burst: the seed it leaves is the handler's draws from the
 * burst's seed (handler_draws). */
static uint32_t own_cell_dbf(uint16_t var, uint32_t seed, uint32_t *expect)
{
    uint32_t entry = own_cell_flight(seed);
    cast_open(false);
    menu_c->record[0xce] = 0x73;
    cok_ecl_set_var(&menu_game.vm, COK_VAR_3D, var);
    /* Hit points high enough that the damage (2d6 and the level) leaves the caster up: the handler's draws, run again
     * below from the same caster, are then the same as the cast's (a death would change them). */
    cok_field_set8(R->character, menu_c->record, COK_FIELD_HIT_POINTS, 0xf0);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_MAX_HIT_POINTS, 0xf0);
    cast_keys("T");
    menu_game.vm.seed = seed;
    bool done = false;
    CHECK(queen_cast(&menu_game, 0x73, false, true, &done) && menu_game.vm.status == COK_ECL_OK);
    uint32_t after = menu_game.vm.seed;
    /* The handler's draws from the burst's seed: radius 2 (7 rings) with var 0x22 0, radius 3 (10 rings) with 1. */
    *expect = handler_draws(0x73, rings_model(entry, 1, var == 0 ? 7 : 10));
    menu_close();
    return after;
}

/* A burst's draws from seed (radius, at sx, sy): the offset of 3 cells off an edge of the view ((s - 3) * 3 below
 * 3, (s - 0x2e) * 3 or (s - 0x15) * 3 above), then rings_model's rings with it. */
static uint32_t burst_model(uint32_t seed, unsigned radius, int sx, int sy)
{
    int ox = sx < 3 ? (sx - 3) * 3 : sx > 0x2e ? (sx - 0x2e) * 3 : 0;
    int oy = sy < 3 ? (sy - 3) * 3 : sy > 0x15 ? (sy - 0x15) * 3 : 0;
    for (int i = 1; i <= (int)(3 * radius + 1); ++i)
        for (int j = 0; j < 2 * i - 1; ++j) {
            unsigned a = cok_tp_random(&seed, 180);
            int tx = (int8_t)cok_data_held(R->data, 0x5976 + (a + 45) % 180);
            int ty = (int8_t)cok_data_held(R->data, 0x5976 + a);
            int px = (tx * i + 50) / 100 + ox, py = (ty * i + 50) / 100 + oy;
            if (px >= -9 && px <= 9 && py >= -9 && py <= 9) cok_tp_random(&seed, 4);
        }
    return seed;
}

/* Whether missile frame 0, drawn again at some sub-cell place of the view, leaves the screen as it is (the
 * frame on the screen there now is frame 0): at each delay while delay_probe is set, the first 12 delays' (the
 * flight's 12 draws) counted in probe_flight0. */
static unsigned probe_delays, probe_frame0, probe_flight0;
static uint8_t probe_screen[64000];
/* At the first delay (the flight's): whether missile frame 0 is then the picture of probe_slot (image, mirror). */
static uint8_t probe_slot, probe_image;
static bool probe_mirror, probe_picture;

static void frame0_probe(void)
{
    size_t n = screen_bytes();
    memcpy(probe_screen, menu_game.screen.pixels, n);
    if (probe_delays == 0) {
        static uint8_t got[64000], want[64000];
        spark_over(probe_screen, 0, got);
        CHECK(cok_arena_missile_frame(&menu_game, probe_slot, probe_image, 0, probe_mirror));
        spark_over(probe_screen, 0, want);
        probe_picture = memcmp(got, want, n) == 0;
    }
    bool found = false;
    for (int y = -3; y <= 21 && !found; ++y)
        for (int x = -3; x <= 21 && !found; ++x) {
            memcpy(menu_game.screen.pixels, probe_screen, n);
            found = cok_dark_queen_burst_spark(&menu_game, 0, x, y) &&
                    memcmp(menu_game.screen.pixels, probe_screen, n) == 0;
        }
    memcpy(menu_game.screen.pixels, probe_screen, n);
    if (probe_delays++ < 12) probe_flight0 += found;
    probe_frame0 += found;
}

/* A spell from CINDER (5, 5) at a foe at fx, fy (N, T; no announce, so the flight's are the only delays), on to its
 * handler's end or stop; whether missile frame 0 is slot's (image, mirror) at the flight's first delay. */
static bool flight_at(uint8_t spell, int8_t fx, int8_t fy, const char *stop, uint8_t slot, uint8_t image,
                      bool mirror)
{
    cast_open(false);
    aim_foe(fx, fy, 1);
    menu_c->record[0xce] = spell;
    cast_keys("NT");
    probe_delays = probe_frame0 = probe_flight0 = 0;
    probe_slot = slot;
    probe_image = image;
    probe_mirror = mirror;
    probe_picture = false;
    delay_probe = frame0_probe;
    bool done = false;
    bool ran = queen_cast(&menu_game, spell, false, false, &done);
    delay_probe = NULL;
    CHECK(menu_game.spell_x == fx && menu_game.spell_y == fy);
    CHECK(stop == NULL ? ran && menu_game.vm.status == COK_ECL_OK
                       : !ran && menu_game.vm.status == COK_ECL_UNPORTED && strstr(menu_game.error, stop) != NULL);
    menu_close();
    return probe_picture;
}

/* The flight's frames (849a:1656): the Fireball family flies one frame, its picture by the facing (51c2:0fc8), so
 * at every delay of Flame Strike's flight (0x4a: no burst after it) the missile shown is frame 0, and frame 0 is the
 * facing's picture: east (2) slot 0x22 image 0, south-east (3) slot 0x21 image 1 (0053's frame 0 is slot 0x20 image
 * 0). Magic Missile flies 4 frames (0053's of slot 0x13): frames 1-3 are shown too. */
static void test_flight_frames(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the flight's frames not checked");
        return;
    }
    /* The first 12 delays are the flight's (the handler's come after them, probe_flight0 counts only the first 12). */
    CHECK(flight_at(0x4a, 9, 5, NULL, 0x22, 0, false));
    CHECK(probe_delays >= 12 && probe_flight0 == 12);
    CHECK(flight_at(0x4a, 9, 9, NULL, 0x21, 1, false));
    CHECK(probe_delays >= 12 && probe_flight0 == 12);
    flight_at(0x0f, 9, 5, NULL, 0x13, 0, false);
    CHECK(probe_delays >= 12 && probe_flight0 == 3); /* frame 0 at the 1st, 5th and 9th draws */
}

/* Meteor Swarm's frames (7fd8:3b99: no flight for 0x7c; each meteor's 0053(0x20), 0fc8(dir, 0x20) and one frame): from
 * CINDER (5, 5) at a foe at 9, 6 (N, T), the first meteor falls at 8, 5, east (2): at each of its missile's 10 delays the
 * frame shown is frame 0 (one frame: 4 would show it at the 1st, 5th and 9th only), and frame 0 is slot 0x22's image 0 (as
 * Flame Strike's east flight). */
static void test_meteor_frames(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Meteor Swarm's frames not checked");
        return;
    }
    cast_open(false);
    aim_foe(9, 6, 1);
    menu_c->record[0xce] = 0x7c;
    cast_keys("NT");
    probe_delays = probe_frame0 = probe_flight0 = 0;
    probe_slot = 0x22;
    probe_image = 0;
    probe_mirror = false;
    probe_picture = false;
    delay_probe = frame0_probe;
    bool done = false;
    bool ran = queen_cast(&menu_game, 0x7c, false, false, &done);
    delay_probe = NULL;
    CHECK(ran && done && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_game.spell_x == 10 && menu_game.spell_y == 7); /* the fourth meteor's cell */
    CHECK(probe_picture && probe_delays >= 12 && probe_flight0 == 10); /* the first meteor's 10 delays, then its burst's */
    menu_close();
}

/* The bursts by spell (849a:16f9's table), each cast at CINDER's own cell (no missile, the offset 0) from the same
 * seed: the draws past the flight are rings_model's rings 1 to 3r + 1 (none for Flame Strike, no burst), then the
 * handler's (handler_draws: band b2's ported spells run to their end; the rest stop at their citation, and their
 * missile frame 0 is the burst's slot's, image 0). The sounds are the flight's then the burst's. */
static void test_flight_bursts(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the bursts by spell not checked");
        return;
    }
    static const struct {
        uint8_t spell, var3d, wet, rings, slot;
        const char *sounds, *stop; /* stop NULL: the handler is ported (band b2) and runs to its end */
        bool foe;                  /* cast at a foe's cell (9, 5), not the caster's own: the aim's N then T */
        bool square;               /* a cloud: the caster's square (148f:12ab, part 39e) runs after the lay and draws its save */
    } runs[] = {
        {0x4a, 0, 0, 0, 0, "3;", NULL, false, false},
        {0x73, 0, 0, 7, 0x19, "3;12;", NULL, false, false},
        {0x73, 1, 0, 10, 0x19, "3;12;", NULL, false, false},
        {0x2f, 1, 0, 10, 0x19, "12;12;", NULL, false, false},
        {0x85, 1, 0, 7, 0x19, "3;12;", NULL, false, false},
        {0x85, 0, 1, 7, 0x19, "3;12;", NULL, false, false}, /* underwater: the handler's bar (one draw), the burst's frames kept */
        {0x57, 0, 0, 7, 0x1a, "3;12;", NULL, false, false},
        {0x57, 0, 1, 10, 0x1a, "3;12;", NULL, false, false},
        {0x33, 0, 0, 0, 0, "9;", NULL, true, false}, /* band b3: Lightning at a foe (the own cell's, below) */
        {0x33, 0, 1, 7, 0x14, "9;9;", NULL, false, false}, /* underwater: queen_fireball's area, the spell kept */
        /* the clouds (part 39d's lay, 7fd8:09c4) lay their cells, then the caster's square (on the centre) runs (part 39e) */
        {0x22, 0, 0, 4, 0x1b, "3;12;", NULL, false, true},
        {0x5b, 0, 0, 4, 0x1c, "3;12;", NULL, false, true},
    };
    const uint32_t start = 0x2468ace1u;
    const uint32_t base = own_cell_flight(start); /* the flight's draws at the own cell, the same for each spell */
    const uint32_t base_foe = foe_flight(start);  /* and at the foe's cell (its missile draws) */
    static uint8_t got[64000], want[64000];
    for (size_t k = 0; k < sizeof runs / sizeof runs[0]; ++k) {
        cast_open(false);
        menu_c->record[0xce] = runs[k].spell;
        cok_ecl_set_var(&menu_game.vm, COK_VAR_3D, runs[k].var3d);
        cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, runs[k].wet);
        if (runs[k].foe) {
            aim_foe(9, 5, 1);
            cast_keys("NT");
        } else {
            cast_keys("T");
        }
        menu_game.vm.seed = start;
        bool done = false;
        bool ran = queen_cast(&menu_game, runs[k].spell, false, true, &done);
        uint32_t burst = runs[k].rings == 0 ? (runs[k].foe ? base_foe : base) : rings_model(base, 1, runs[k].rings);
        if (runs[k].stop != NULL) {
            CHECK(!ran && menu_game.vm.status == COK_ECL_UNPORTED && strstr(menu_game.error, runs[k].stop) != NULL);
            CHECK(menu_game.vm.seed == burst);
            if (runs[k].rings != 0) {
                memcpy(picture_base, menu_game.screen.pixels, screen_bytes());
                spark_over(picture_base, 0, got);
                CHECK(cok_arena_missile_frame(&menu_game, runs[k].slot, 0, 0, false));
                spark_over(picture_base, 0, want);
                CHECK(memcmp(got, want, screen_bytes()) == 0);
            }
        } else {
            CHECK(ran && menu_game.vm.status == COK_ECL_OK);
            if (runs[k].square) {
                /* the square's save and its draws (part 39e) are not modelled here: the cast runs to its end */
            } else if (runs[k].foe) {
                /* Lightning at a foe: its bolt's missiles draw by the view, which handler_draws (run again on the view the
                 * cast left) does not repeat, so only the draws are checked here (the flow band_b3 checks RandSeed). */
                CHECK(menu_game.vm.seed != burst);
            } else {
                CHECK(menu_game.vm.seed == handler_draws(runs[k].spell, burst));
            }
            if (runs[k].wet && runs[k].spell == 0x85) { /* the bar only: no flash reloaded the frames */
                uint32_t bar = burst;
                cok_tp_random(&bar, 1000);
                CHECK(menu_game.vm.seed == bar);
                memcpy(picture_base, menu_game.screen.pixels, screen_bytes());
                spark_over(picture_base, 0, got);
                CHECK(cok_arena_missile_frame(&menu_game, runs[k].slot, 0, 0, false));
                spark_over(picture_base, 0, want);
                CHECK(memcmp(got, want, screen_bytes()) == 0);
            }
        }
        /* The flight's and the burst's sounds first; a ported handler's (its damage's) come after them. */
        CHECK(runs[k].stop != NULL ? strcmp(script.sounds, runs[k].sounds) == 0
                                   : strncmp(script.sounds, runs[k].sounds, strlen(runs[k].sounds)) == 0);
        menu_close();
    }
    /* Lightning at the caster's own cell (band b3), dry: no burst, so the handler's draws start at the own-cell flight's
     * base: the level's d6, the bolt's hit on the caster, its zero-length line's second hit (no missile draws), no stop.
     * Hit points high enough that the cast's and handler_draws' hits leave the caster up (the draws stay the same). */
    cast_open(false);
    menu_c->record[0xce] = 0x33;
    cok_field_set8(R->character, menu_c->record, COK_FIELD_HIT_POINTS, 0xf0);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_MAX_HIT_POINTS, 0xf0);
    cok_ecl_set_var(&menu_game.vm, COK_VAR_3D, 0);
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 0);
    cast_keys("T");
    menu_game.vm.seed = start;
    bool done = false;
    CHECK(queen_cast(&menu_game, 0x33, false, true, &done) && menu_game.vm.status == COK_ECL_OK);
    CHECK(strncmp(script.sounds, "9;", 2) == 0);
    CHECK(menu_game.vm.seed == handler_draws(0x33, base));
    menu_close();
}

static void test_flight_burst(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the flight's burst radius not checked");
        return;
    }
    const uint32_t start = 0x2468ace1u;
    uint32_t expect2 = 0, expect3 = 0;
    uint32_t radius2 = own_cell_dbf(0, start, &expect2), radius3 = own_cell_dbf(1, start, &expect3);
    CHECK(radius2 == expect2 && radius3 == expect3 && radius2 != radius3);
}

/* The burst (dqk 51c2:0def, queen_burst): radius 2 at (32, 18) is 3 * 2 + 1 = 7 rings, 49 sparks, all in view
 * (the sine's offsets are 0 there): 98 draws, the angle then the frame of each, from the seed. Radius 1 at (0, 0)
 * has 4 rings (16 sparks) and some out of view (the offset of -9 on each axis): the draws are the table's, computed
 * here with the same formula. The four frames the burst builds are the ready (0, 0), the ready mirrored (0, 1), the
 * attacking (1, 0) and the attacking mirrored (1, 1): the mirrors are 0005's calls, not 0053's. */
static void test_burst(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the burst (51c2:0def) not checked");
        return;
    }
    aim_open();
    memcpy(picture_base, menu_game.screen.pixels, screen_bytes());
    menu_game.spell_x = 32;
    menu_game.spell_y = 18;
    uint32_t want = menu_game.vm.seed;
    for (unsigned i = 0; i < 49; ++i) {
        cok_tp_random(&want, 180);
        cok_tp_random(&want, 4);
    }
    CHECK(queen_burst(&menu_game, 2, 0x19, 0x0c) && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_game.vm.seed == want);
    /* The final centre (5837:0846 again) redrew the view over the sparks: centring once more changes nothing. */
    static uint8_t after_burst[64000];
    memcpy(after_burst, menu_game.screen.pixels, screen_bytes());
    CHECK(cok_arena_centre(&menu_game, 32, 18, 0xff, 8));
    CHECK(memcmp(after_burst, menu_game.screen.pixels, screen_bytes()) == 0);
    /* Radius 3 near each edge (the offsets of 3 cells: below 3 and above 0x2e across, above 0x15 down), from a
     * pinned seed: the draws are burst_model's. */
    static const int8_t edges[][2] = {{2, 2}, {1, 22}, {46, 21}, {47, 22}, {49, 24}, {48, 1}};
    for (size_t k = 0; k < sizeof edges / sizeof edges[0]; ++k) {
        menu_game.spell_x = edges[k][0];
        menu_game.spell_y = edges[k][1];
        menu_game.vm.seed = 0x13579bdfu + (uint32_t)k;
        want = burst_model(menu_game.vm.seed, 3, edges[k][0], edges[k][1]);
        CHECK(queen_burst(&menu_game, 3, 0x19, 0x0c) && menu_game.vm.status == COK_ECL_OK);
        CHECK(menu_game.vm.seed == want);
    }
    /* Radius 1 at (0, 0): the offset (sx - 3) * 3 = -9 on both axes; 16 sparks, and those past the view's edge
     * (-9 to 9) draw no frame. */
    menu_game.spell_x = 0;
    menu_game.spell_y = 0;
    /* A pinned seed where the rounding of a negative quotient (truncated, as idiv) moves sparks into view:
     * 9 sparks in view (floor would give 5). */
    menu_game.vm.seed = 2;
    want = menu_game.vm.seed;
    unsigned in_view = 0;
    for (int i = 1; i <= 4; ++i)
        for (int j = 0; j < 2 * i - 1; ++j) {
            unsigned a = cok_tp_random(&want, 180);
            int tx = (int8_t)cok_data_held(R->data, 0x5976 + (a + 45) % 180);
            int ty = (int8_t)cok_data_held(R->data, 0x5976 + a);
            int px = (tx * i + 50) / 100 - 9, py = (ty * i + 50) / 100 - 9;
            if (px >= -9 && px <= 9 && py >= -9 && py <= 9) {
                cok_tp_random(&want, 4);
                ++in_view;
            }
        }
    CHECK(queen_burst(&menu_game, 1, 0x1b, 0x0c) && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_game.vm.seed == want);
    CHECK(in_view == 9);
    /* The four frames, as the last burst built them (the radius 1 burst above): each one's picture. */
    static const uint8_t images[4] = {0, 0, 1, 1}, mirrors[4] = {0, 1, 0, 1};
    for (unsigned k = 0; k < 4; ++k) {
        spark_over(picture_base, k, picture_got);
        CHECK(cok_arena_missile_frame(&menu_game, 0x1b, images[k], (uint8_t)k, mirrors[k] != 0));
        spark_over(picture_base, k, picture_want);
        CHECK(memcmp(picture_got, picture_want, screen_bytes()) == 0);
    }
    menu_close();
}

/* queen_commands' pending cast (5045:08e3): a spell pending is cast first (its Aim's T), the spell
 * cleared, the turn ended, and no menu is built (no "menu" log). Called directly. */
static void test_pending_cast(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the pending cast not checked");
        return;
    }
    cast_open(false);
    menu_c->combat->spell = 3;
    menu_c->combat->may_cast = 1;
    CHECK(menu_run("T") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->combat->spell == 0 && menu_c->combat->initiative == 0);
    CHECK(strstr(script.all, "Next Prev Manual") != NULL && strstr(script.all, "Guard") == NULL);
    menu_close();
}

/* The battle's dispatch of a pending spell (cok_combat_act, 5045:078b): no stop (the descriptor's
 * spell_unported is NULL), the cast's Aim reads "T", the spell cleared and the turn ended. */
static void test_pending_act(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the pending spell's dispatch not checked");
        return;
    }
    cast_open(false);
    menu_c->combat->spell = 3;
    cast_keys("T");
    CHECK(cok_combat_act(&menu_game, menu_c, false) && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->combat->spell == 0 && menu_c->combat->initiative == 0);
    CHECK(strstr(script.all, "Guard") == NULL);
    menu_close();
}

/* 1f78's kind 5 (Faerie Fire 0x4f, Charm Monsters 0x51) with two foes (6, 5) and (7, 5) of the
 * levels (+0x91) or sizes (+0x8a) given: queen_targets with keys, the keys read and the count. */
static unsigned cast_several(uint8_t spell, uint8_t field_at, uint8_t a, uint8_t b, const char *keys,
                             size_t *read, bool *done)
{
    cast_open(false);
    cok_character *f1 = aim_foe(6, 5, 1), *f2 = aim_foe(7, 5, 1);
    f1->record[field_at] = a;
    f2->record[field_at] = b;
    cast_keys(keys);
    *done = false;
    CHECK(queen_targets(&menu_game, menu_c, spell, false, done) && menu_game.vm.status == COK_ECL_OK);
    *read = script.at;
    return menu_game.spell_target_count;
}

/* The kinds the cast tests above leave out (dqk 52db:1f78, 1e78; 849a:145b's flight sound; 2543's
 * underwater 0x7c and the time-0 abort; the pending cast's clear before the cast). */
static void test_cast_kinds(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the cast's kinds not checked");
        return;
    }
    bool done = false;
    size_t read = 0;
    /* Charm Monsters (0x51): 2d4 allowance, the weight by the highest level (+0x91). Two foes of level
     * 4 weigh 8 each: the second pick passes any allowance and ends the picks (the Exit unread). */
    CHECK(cast_several(0x51, 0x91, 4, 4, "NTNTE", &read, &done) == 2 && done && read == 4);
    /* Level 1 weighs 1: two picks never pass the 2d4 (at least 2), the Exit ends them. */
    CHECK(cast_several(0x51, 0x91, 1, 1, "NTNTE", &read, &done) == 2 && done && read == 5);
    /* One pick never stops by weight (picks > 1): level 4 then the Exit. */
    CHECK(cast_several(0x51, 0x91, 4, 4, "NTE", &read, &done) == 1 && done && read == 3);
    /* The same foe again: "Already been targeted", one target. Exit at once: done stays set (1f78's
     * kind 5 never clears it), no target. */
    CHECK(cast_several(0x51, 0x91, 1, 1, "NTTE", &read, &done) == 1 && done && read == 4);
    CHECK(cast_said("Already been targeted"));
    CHECK(cast_several(0x51, 0x91, 1, 1, "E", &read, &done) == 0 && done && read == 1);
    /* Faerie Fire (0x4f): the allowance is the caster level (177e:1900 kind 1: ranger 9 - 7 = 2, no
     * die), the weight by the size less one (+0x8a 3: 2). Two of size 3 weigh 4 > 2: the picks end. */
    CHECK(cast_several(0x4f, 0x8a, 3, 3, "NTNTE", &read, &done) == 2 && read == 4);
    /* Size 0 (less one: 0xff) weighs nothing, size 1 weighs 1 (total 1 <= 2): the Exit ends them. */
    CHECK(cast_several(0x4f, 0x8a, 0, 1, "NTNTE", &read, &done) == 2 && read == 5);
    /* The areas (kinds 8-0x0e, picked as cells too): 0x57 is radius 3 underwater, else +7 & 7 (2);
     * a foe 3 east of CINDER is listed only underwater. 0x33 is radius 2 underwater, else 0 (only the
     * picked cell). */
    cast_open(false);
    cok_character *near = aim_foe(6, 5, 1), *far = aim_foe(8, 5, 1);
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 1);
    cast_keys("T");
    CHECK(queen_targets(&menu_game, menu_c, 0x57, false, &done) && done);
    bool far_listed = false, near_listed = false;
    for (unsigned i = 1; i <= menu_game.spell_target_count; ++i) {
        far_listed |= menu_game.spell_targets[i] == far;
        near_listed |= menu_game.spell_targets[i] == near;
    }
    CHECK(far_listed && near_listed && menu_game.effects.rolls.images == 1);
    cast_keys("T");
    CHECK(queen_targets(&menu_game, menu_c, 0x33, false, &done) && done);
    near_listed = false;
    for (unsigned i = 1; i <= menu_game.spell_target_count; ++i)
        near_listed |= menu_game.spell_targets[i] == near;
    CHECK(near_listed);
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 0);
    cast_keys("T");
    CHECK(queen_targets(&menu_game, menu_c, 0x57, false, &done) && done);
    far_listed = near_listed = false;
    for (unsigned i = 1; i <= menu_game.spell_target_count; ++i) {
        far_listed |= menu_game.spell_targets[i] == far;
        near_listed |= menu_game.spell_targets[i] == near;
    }
    CHECK(!far_listed && near_listed);
    cast_keys("T");
    CHECK(queen_targets(&menu_game, menu_c, 0x33, false, &done) && done);
    CHECK(menu_game.spell_target_count == 1 && menu_game.spell_targets[1] == menu_c);
    /* Silence (0x19, kind 0x0f) on a foe: that one alone, no image (1f78's start clears the area's). */
    cast_keys("NT");
    CHECK(queen_targets(&menu_game, menu_c, 0x19, false, &done) && done);
    CHECK(menu_game.spell_target_count == 1 && menu_game.spell_targets[1] == near);
    CHECK(menu_game.effects.rolls.images == 0);
    /* An area left with Exit: not done, the count 0 (1f78's start), the caster's target cleared (1e78
     * writes Aim's, NULL, always). */
    cast_keys("T");
    CHECK(queen_targets(&menu_game, menu_c, 0x57, false, &done) && done);
    menu_c->combat->target = near->record;
    cast_keys("E");
    CHECK(queen_targets(&menu_game, menu_c, 0x57, false, &done) && !done);
    CHECK(menu_game.spell_target_count == 0 && menu_c->combat->target == NULL);
    /* Herself twice with 0x6c (kind 7, four picks; not 0x17 or 0x31): the second is refused with
     * "Cannot target yourself" (the text is by the record, whatever the spell). */
    cast_keys("TTE");
    CHECK(queen_targets(&menu_game, menu_c, 0x6c, false, &done) && done);
    CHECK(cast_said("Cannot target yourself") && !cast_said("Already been targeted"));
    CHECK(menu_game.spell_target_count == 1);
    /* 0x6c with two foes: the near one, the far one, the near one again (refused: 1e78 set the cell
     * to its), then Exit: the cell is the last target's again, the far one's. */
    cast_open(false);
    near = aim_foe(6, 5, 1);
    far = aim_foe(8, 5, 1);
    cast_keys("NTNTNTE");
    CHECK(queen_targets(&menu_game, menu_c, 0x6c, false, &done) && done);
    CHECK(menu_game.spell_target_count == 2 && menu_game.spell_targets[1] == near);
    CHECK(menu_game.spell_targets[2] == far && cast_said("Already been targeted"));
    CHECK(menu_game.spell_x == 8 && menu_game.spell_y == 5);
    /* Underwater, 0x7c is refused too (the sixth id). */
    cast_keys("");
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 1);
    CHECK(queen_cast_command(&menu_game, menu_c, 0x7c, true, &done) && !done);
    CHECK(cast_said("That has no effect underwater!"));
    cok_ecl_set_var(&menu_game.vm, COK_VAR_RECORD_EFFECT, 0);
    /* MM at once, aborted (Exit, Yes): the turn still ends (2543 ends it whatever 145b gave), the
     * spell is marked. */
    cast_open(true);
    cast_keys("EY");
    CHECK(queen_cast_command(&menu_game, menu_c, 0x0f, false, &done) && done);
    CHECK(cast_said("Spell Aborted") && menu_c->combat->initiative == 0 && menu_c->record[0xce] == 0x8f);
    /* MM's flight sounds 3 (2023:0006), before the damage's flash (4). */
    cast_open(true);
    cast_keys("NT");
    CHECK(queen_cast_command(&menu_game, menu_c, 0x0f, false, &done) && done);
    CHECK(strncmp(script.sounds, "3;", 2) == 0);
    /* CLW on herself: the flight's arc search from facing 0 finds 0 (her own cell), and the pose
     * (5837:09ab) writes it, whatever she faced. */
    cast_open(false);
    menu_c->combat->facing = 2;
    cast_keys("T");
    CHECK(queen_cast(&menu_game, 3, false, true, &done) && done && menu_c->combat->facing == 0);
    /* A pending spell is cleared before its cast: one that stops (spell 0x5f: no routine)
     * leaves none pending. */
    cast_open(false);
    menu_c->record[0xce] = 0x5f;
    menu_c->combat->spell = 0x5f;
    CHECK(!menu_run("") && strstr(menu_game.error, "af45 + 0x17c") != NULL);
    CHECK(menu_c->combat->spell == 0);
    menu_close();
}

/* Aim's Manual on an empty cell with empty set (C1): Target picks the cell, res is (NULL, cell); the
 * tail redraws the cell queen_cell_of gives (no record is read). */
static void test_command_aim_empty(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Aim's Manual on an empty cell not checked");
        return;
    }
    aim_open();
    bool done = true;
    cok_combat_aimed res;
    CHECK(aim_direct("M~MT", 0xfe, 0, 1, 0, &done, &res) && menu_game.vm.status == COK_ECL_OK);
    CHECK(done && res.target == NULL && res.x == 6 && res.y == 5);
    menu_close();
}

/* Part 45a: the camp's rest (queen_camp.c) in the menu harness, with CINDER as the one member (the
 * camp's mode 2). The rest's own draws are checked with the RandSeed, as the other tests do. */

/* Whether rows y1 to y2 of the window (cells 1-38) are all the window's grey (0x17). */
static bool rest_window_blank(const cok_adventure *game, int y1, int y2)
{
    for (int y = 8 * y1; y < 8 * (y2 + 1); ++y)
        for (int x = 8; x < 8 * 39; ++x)
            if (game->screen.pixels[y * 320 + x] != 0x17) return false;
    return true;
}

static void rest_open(void)
{
    menu_open();
    menu_game.vm.mode = 2;
    memset(menu_game.rest, 0, sizeof menu_game.rest);
    menu_game.heal_ticks = 0;
    menu_game.rest_ticks = 0;
    menu_game.resting = false;
    cok_ecl_store(&menu_game.vm, 0x2b, 0);
    cok_ecl_store(&menu_game.vm, 0x2c, 0);
}

/* 1396:041c and 04de against Champions' cok_camp_subtract, every unit and a few hundred rests. */
static void test_rest_subtract(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's subtract not checked");
        return;
    }
    rest_open();
    uint32_t seed = 12345;
    for (unsigned trial = 0; trial < 300; ++trial) {
        uint16_t start[7] = {0};
        for (unsigned u = 0; u < 5; ++u) {
            seed = seed * 1103515245u + 12345u;
            start[u] = (uint16_t)((seed >> 16) % (u == 3 ? 24 : u == 4 ? 30 : u == 2 ? 6 : 10));
        }
        if (trial % 3 == 0) start[0] = start[1] = start[2] = start[3] = 0;
        for (unsigned unit = 1; unit <= 4; ++unit) {
            for (unsigned amount = 0; amount <= 70; amount += 7) {
                memcpy(menu_game.rest, start, sizeof start);
                cok_camp_subtract(&menu_game, (uint8_t)amount, unit);
                uint16_t champions[7];
                memcpy(champions, menu_game.rest, sizeof champions);
                memcpy(menu_game.rest, start, sizeof start);
                queen_camp_subtract(&menu_game, amount, unit);
                if (memcmp(champions, menu_game.rest, sizeof champions) != 0) {
                    fprintf(stderr, "subtract %u from unit %u of %u:%u:%u:%u differs\n", amount,
                            unit, start[4], start[3], start[2], start[1]);
                    exit(1);
                }
            }
        }
    }
    /* Two specific borrows: 5 minutes from an hour and a day with no more time. */
    menu_game.rest[3] = 1;
    queen_camp_subtract(&menu_game, 5, 1);
    CHECK(menu_game.rest[3] == 0 && menu_game.rest[2] == 5 && menu_game.rest[1] == 5);
    memset(menu_game.rest, 0, sizeof menu_game.rest);
    menu_game.rest[1] = 3;
    queen_camp_subtract(&menu_game, 5, 1);
    CHECK(memcmp(menu_game.rest, (uint16_t[7]){0}, sizeof menu_game.rest) == 0);
    menu_close();
}

/* 7070:0001: nothing marked; three first-level spells; a third-level one; a special spell 0x39 (its
 * table level, else 4); an inactive member (memorised ignored, the scroll's counted). */
static void test_rest_minutes(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's minutes not checked");
        return;
    }
    rest_open();
    uint8_t *c = menu_c->record;
    const cok_character_layout *L = R->character;
    unsigned minutes = 99;
    memset(c + 0xce, 0, 0x89);
    CHECK(queen_camp_minutes(&menu_game, menu_c, &minutes) && minutes == 0);
    CHECK(cok_field_u8(L, c, COK_FIELD_STUDY_HOURS) == 0);

    /* The first spell of table level 1 and the first of level 3 (the table's level byte at +2). */
    unsigned one = 0, three = 0;
    for (unsigned id = 1; id < 0x8c && (one == 0 || three == 0); ++id) {
        unsigned level = cok_data_held(R->data, 0x27e9 + (long)id * 0x16 + 2);
        if (level == 1 && one == 0) one = id;
        if (level == 3 && three == 0) three = id;
    }
    CHECK(one != 0 && three != 0);
    c[0xce] = (uint8_t)(0x80 | one);
    c[0xcf] = (uint8_t)(0x80 | one);
    c[0xd0] = (uint8_t)(0x80 | one);
    CHECK(queen_camp_minutes(&menu_game, menu_c, &minutes) && minutes == 4 * 60 + 45);
    CHECK(cok_field_u8(L, c, COK_FIELD_STUDY_HOURS) == 4);

    memset(c + 0xce, 0, 0x89);
    c[0xce] = (uint8_t)(0x80 | three);
    CHECK(queen_camp_minutes(&menu_game, menu_c, &minutes) && minutes == 6 * 60 + 15 * 3);
    CHECK(cok_field_u8(L, c, COK_FIELD_STUDY_HOURS) == 6);

    /* The special spell 0x39: its table level when the table has one, else 4 (1396:0f69). */
    unsigned table39 = cok_data_held(R->data, 0x27e9 + 0x39L * 0x16 + 2);
    memset(c + 0xce, 0, 0x89);
    c[0xce] = 0x80 | 0x39;
    unsigned want39 = table39 != 0 ? table39 : 4;
    unsigned hours39 = want39 > 2 ? 6 : 4;
    CHECK(queen_camp_minutes(&menu_game, menu_c, &minutes) &&
          minutes == hours39 * 60 + 15 * want39);

    /* An inactive member: the memorised one is not counted; a scroll's spell (kind 0x27) is. */
    memset(c + 0xce, 0, 0x89);
    c[0xce] = (uint8_t)(0x80 | one);
    cok_field_set8(L, c, COK_FIELD_ACTIVE, 0);
    uint8_t items[1][COK_ITEM_SIZE];
    memset(items, 0, sizeof items);
    items[0][0x28] = 0x27;
    items[0][0x36] = (uint8_t)(0x80 | one);
    uint8_t (*saved)[COK_ITEM_SIZE] = menu_c->items;
    size_t saved_count = menu_c->item_count;
    menu_c->items = items;
    menu_c->item_count = 1;
    CHECK(queen_camp_minutes(&menu_game, menu_c, &minutes) && minutes == 4 * 60 + 15);
    /* A bundle (0x49) holding scrolls stops, cited; an empty one is passed over. */
    items[0][0x28] = 0x49;
    items[0][0x35] = 0;
    CHECK(queen_camp_minutes(&menu_game, menu_c, &minutes) && minutes == 0);
    items[0][0x35] = 1;
    CHECK(!queen_camp_minutes(&menu_game, menu_c, &minutes));
    CHECK(menu_game.vm.status == COK_ECL_UNPORTED && strstr(menu_game.error, "7070:0001") != NULL);
    menu_c->items = saved;
    menu_c->item_count = saved_count;
    cok_field_set8(L, c, COK_FIELD_ACTIVE, 1);
    /* 1396:0f69. */
    CHECK(queen_camp_special_level(0x39) == 4 && queen_camp_special_level(0x3d) == 3 &&
          queen_camp_special_level(0x3b) == 2 && queen_camp_special_level(0x3c) == 1);
    menu_close();
}

/* The rest's menu: Mins adds 5 a press and carries at 60 minutes into hours; Hours and Days; Subtract
 * borrows; Left does nothing; Escape and Exit leave with the time as it is. */
static void test_rest_menu(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's rest menu not checked");
        return;
    }
    rest_open();
    bool interrupted = true;
    /* Mins: twelve adds of 5 are an hour. */
    script.keys = "MAAAAAAAAAAAAE";
    script.at = 0;
    script.once = false;
    script.pending = false;
    CHECK(queen_rest(&menu_game, true, &interrupted, true) && !interrupted);
    CHECK(menu_game.rest[3] == 1 && menu_game.rest[2] == 0 && menu_game.rest[1] == 0);
    /* Hours: add 24 and the day is carried (the moons turn, which the rest does not check). */
    char hours[64];
    snprintf(hours, sizeof hours, "H%sE", "AAAAAAAAAAAAAAAAAAAAAAAA"); /* 24 adds */
    script.keys = hours;
    script.at = 0;
    CHECK(queen_rest(&menu_game, true, &interrupted, true) && !interrupted);
    CHECK(menu_game.rest[4] == 1 && menu_game.rest[3] == 1);
    /* Days: Subtract takes a day; Left (~K) and Escape do nothing; Up (~H) adds a minute. */
    script.keys = "DS~K\x1b";
    script.at = 0;
    CHECK(queen_rest(&menu_game, true, &interrupted, true) && !interrupted);
    CHECK(menu_game.rest[4] == 0 && menu_game.rest[3] == 1);
    /* Up (~H) is Add: two of them are ten minutes, which carry to one tens of minutes. */
    script.keys = "M~H~HE";
    script.at = 0;
    CHECK(queen_rest(&menu_game, true, &interrupted, true) && !interrupted);
    CHECK(menu_game.rest[3] == 1 && menu_game.rest[2] == 1 && menu_game.rest[1] == 0);
    /* Down (~P) is Subtract: five minutes borrow the tens. */
    script.keys = "M~PE";
    script.at = 0;
    CHECK(queen_rest(&menu_game, true, &interrupted, true) && !interrupted);
    CHECK(menu_game.rest[3] == 1 && menu_game.rest[2] == 0 && menu_game.rest[1] == 5);
    menu_close();
}

/* A month of rest (rest[5] of 1) with a minute left: subtracting that minute leaves the month, which
 * 041c carries into the days as 30 (the days are not 29). A rest with only a month left has no time
 * for 04de to take from (its all-zero check looks at the units below months). */
static void test_rest_month_carry(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's month carry not checked");
        return;
    }
    rest_open();
    menu_game.rest[5] = 1;
    menu_game.rest[1] = 1;
    queen_camp_subtract(&menu_game, 1, 1);
    CHECK(menu_game.rest[5] == 0 && menu_game.rest[4] == 30);
    CHECK(menu_game.rest[3] == 0 && menu_game.rest[2] == 0 && menu_game.rest[1] == 0);
    menu_close();
}

/* A rest of five minutes, no menu: the clock passes five minutes (var 6 3 to 8), one tick of the
 * healing count and of the interruption count, and no draw of RandSeed (var 0x2b is 16 here, so no
 * encounter roll is due). */
static void test_rest_five_minutes(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's five minutes not checked");
        return;
    }
    rest_open();
    cok_ecl_store(&menu_game.vm, 6, 3);
    cok_ecl_store(&menu_game.vm, 0x2b, 16);
    menu_game.rest[1] = 5;
    uint32_t seed = menu_game.vm.seed;
    bool interrupted = true;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(cok_ecl_load_var(&menu_game.vm, 6) == 8);
    CHECK(menu_game.heal_ticks == 1 && menu_game.rest_ticks == 1);
    CHECK(menu_game.vm.seed == seed);
    CHECK(!menu_game.resting);
    CHECK(memcmp(menu_game.rest, (uint16_t[7]){0}, sizeof menu_game.rest) == 0);
    menu_close();
}

/* A day of rest (288 five-minute ticks) heals each member a point (CINDER from 1 to 2) and draws
 * RandSeed once: the speed's wait, with no encounter roll (var 0x2b is 0). */
static void test_rest_day(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's day not checked");
        return;
    }
    rest_open();
    cok_field_set8(R->character, menu_c->record, COK_FIELD_HIT_POINTS, 1);
    menu_game.rest[4] = 1;
    uint32_t seed = menu_game.vm.seed, want = seed;
    cok_tp_random(&want, 1000);
    bool interrupted = true;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(cok_field_u8(R->character, menu_c->record, COK_FIELD_HIT_POINTS) == 2);
    CHECK(menu_game.heal_ticks == 0);
    CHECK(menu_game.vm.seed == want);
    menu_close();
}

/* An encounter: var 0x2b 1 and 0x2c 100 end the rest at its first tick, interrupted, with resting
 * clear and the time left; 0x2c 0 never interrupts. */
static void test_rest_interrupted(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's interruption not checked");
        return;
    }
    rest_open();
    cok_ecl_store(&menu_game.vm, 0x2b, 1);
    cok_ecl_store(&menu_game.vm, 0x2c, 100);
    menu_game.rest[1] = 10;
    uint32_t seed = menu_game.vm.seed, want = seed;
    cok_tp_random(&want, 100);   /* the encounter's d100 */
    cok_tp_random(&want, 1000);  /* the speed's wait */
    bool interrupted = false;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && interrupted);
    CHECK(!menu_game.resting);
    CHECK(menu_game.rest[1] == 5);
    CHECK(menu_game.vm.seed == want);

    /* A roll equal to the chance is an encounter: the check is d100 > chance to go on. */
    rest_open();
    uint32_t roll_seed = menu_game.vm.seed;
    unsigned roll = (unsigned)cok_dice(&roll_seed, 1, 100);
    cok_ecl_store(&menu_game.vm, 0x2b, 1);
    cok_ecl_store(&menu_game.vm, 0x2c, (uint16_t)roll);
    menu_game.rest[1] = 10;
    interrupted = false;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && interrupted);
    CHECK(menu_game.rest[1] == 5 && !menu_game.resting);

    rest_open();
    cok_ecl_store(&menu_game.vm, 0x2b, 1);
    cok_ecl_store(&menu_game.vm, 0x2c, 0);
    menu_game.rest[1] = 10;
    interrupted = true;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted); /* two ticks, no roll */
    CHECK(memcmp(menu_game.rest, (uint16_t[7]){0}, sizeof menu_game.rest) == 0 && !menu_game.resting);
    menu_close();
}

/* "Stop Resting?" during an interactive rest: No goes on (the bar cleared) to the end of the time;
 * Yes ends it with the time left in the rest (queen_camp_rest throws the time away after). */
static void test_rest_stop(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's question not checked");
        return;
    }
    rest_open();
    bool interrupted = true;
    /* R is the menu's; x is the key that asks (waiting only while it is next), n answers No. */
    script.keys = "Rxn";
    script.at = 0;
    script.pending = true;
    script.wait_at = 1;
    menu_game.rest[1] = 10;
    CHECK(queen_rest(&menu_game, true, &interrupted, true) && !interrupted);
    CHECK(memcmp(menu_game.rest, (uint16_t[7]){0}, sizeof menu_game.rest) == 0);
    CHECK(!menu_game.resting);

    rest_open();
    script.keys = "Rxy";
    script.at = 0;
    script.pending = true;
    script.wait_at = 1;
    menu_game.rest[1] = 10;
    CHECK(queen_rest(&menu_game, true, &interrupted, true) && !interrupted);
    CHECK(menu_game.rest[1] == 10 && !menu_game.resting);
    script.once = false;
    script.pending = false;
    script.wait_at = 0;
    menu_close();
}

/* The rest's two messages at their wait, both from cell 1 of row 19: the healing's in colour 7
 * (1396:0859), the interruption's in 0x0b (0ef5). */
static bool rest_seen_healed, rest_seen_interrupted;
static void rest_message_probe(void)
{
    if (!rest_window_blank(&menu_game, 18, 18) || !rest_window_blank(&menu_game, 20, 22)) return;
    if (row_has(&menu_game, 1, 25, 19, 0x07) && !row_has(&menu_game, 26, 38, 19, 0x07))
        rest_seen_healed = true;
    if (row_has(&menu_game, 1, 36, 19, 0x0b)) rest_seen_interrupted = true;
}

static void test_rest_messages(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's messages not checked");
        return;
    }
    rest_open();
    cok_ecl_set_var(&menu_game.vm, COK_VAR_SPEED, 4);
    rest_seen_healed = rest_seen_interrupted = false;
    delay_probe = rest_message_probe;
    bool interrupted = false;
    menu_game.heal_ticks = 0x11f;
    menu_game.rest[1] = 5;
    queen_camp_clear(&menu_game, 1, 0x11, 0x26, 0x16);
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(rest_seen_healed && !rest_seen_interrupted && menu_game.heal_ticks == 0);
    cok_ecl_store(&menu_game.vm, 0x2b, 1);
    cok_ecl_store(&menu_game.vm, 0x2c, 100);
    rest_seen_healed = false;
    menu_game.rest[1] = 5;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && interrupted);
    CHECK(rest_seen_interrupted && !rest_seen_healed);
    delay_probe = NULL;
    menu_close();
}

/* 1396:0368 carries the rest's time as it does the clock's: the 24th hour added in the menu turns the
 * moons (measured: 0x1fa-0x1ff 2 2 2 65 66 76 become 3 3 3 0 0 0), the 23rd does not. */
static void test_rest_moons(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's moons not checked");
        return;
    }
    static const uint8_t before[6] = {2, 2, 2, 65, 66, 76}, after[6] = {3, 3, 3, 0, 0, 0};
    for (int hours = 23; hours <= 24; ++hours) {
        rest_open();
        for (unsigned i = 0; i < 6; ++i)
            cok_ecl_store(&menu_game.vm, (uint16_t)(0x1fa + i), before[i]);
        char keys[32] = "H";
        for (int i = 0; i < hours; ++i) keys[1 + i] = 'A';
        keys[1 + hours] = 'E';
        keys[2 + hours] = '\0';
        script.keys = keys;
        script.at = 0;
        bool interrupted;
        CHECK(queen_rest(&menu_game, true, &interrupted, true));
        for (unsigned i = 0; i < 6; ++i)
            CHECK(cok_ecl_load_var(&menu_game.vm, (uint16_t)(0x1fa + i)) ==
                  (hours == 24 ? after : before)[i]);
    }
    script.keys = "";
    menu_close();
}

/* The rest clears every member's learning timer, the first's (learn_ticks[0]) too, and no other. */
static void test_rest_learn_ticks(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's learning timers not checked");
        return;
    }
    rest_open();
    memset(menu_game.learn_ticks, 9, sizeof menu_game.learn_ticks);
    bool interrupted;
    CHECK(queen_rest(&menu_game, false, &interrupted, true));
    CHECK(menu_game.learn_ticks[0] == 0 && menu_game.learn_ticks[1] == 9);
    menu_close();
}

/* Part 45b: learning at rest (queen_camp.c's study routines: 1396:0c2c, 0cda, 089b, 0995, 442e, 0f69) in the
 * menu harness, CINDER the member (the camp's mode 2). Every learning message is a speed wait, so the probe
 * (delay_probe) records the tick the rest is at (heal_ticks counts the five-minute ticks), the memorised marks
 * and the scroll marks still on the party when the message is said. */
struct study_seen {
    unsigned tick, memorised, scroll;
};
static struct study_seen study_log[8];
static unsigned study_logged;

static void study_probe(void)
{
    if (study_logged >= 8) return;
    struct study_seen *s = &study_log[study_logged++];
    s->tick = menu_game.heal_ticks;
    s->memorised = s->scroll = 0;
    for (size_t i = 0; i < menu_game.party.count; ++i) {
        cok_character *m = menu_game.party.members[i];
        for (size_t k = 0; k < 0x89; ++k)
            if ((m->record[0xce + k] & 0x80) != 0) ++s->memorised;
        for (size_t n = 0; n < m->item_count; ++n)
            for (size_t j = 0x36; j <= 0x38; ++j)
                if (m->items[n][j] > 0x80) ++s->scroll;
    }
}

static void study_begin(void)
{
    study_logged = 0;
    memset(study_log, 0, sizeof study_log);
    delay_probe = study_probe;
}

/* The rest's state as rest_open leaves it, without reopening the game (which would free the items a test
 * has set). */
static void study_reset(void)
{
    memset(menu_game.rest, 0, sizeof menu_game.rest);
    menu_game.heal_ticks = 0;
    menu_game.rest_ticks = 0;
    menu_game.resting = false;
    memset(menu_game.learn_ticks, 0, sizeof menu_game.learn_ticks);
    cok_ecl_store(&menu_game.vm, 0x2b, 0);
    cok_ecl_store(&menu_game.vm, 0x2c, 0);
}

/* The first spell of a table level (the spell table's byte at +2, as test_rest_minutes reads it). */
static unsigned study_spell_of_level(unsigned level)
{
    for (unsigned id = 1; id < 0x8c; ++id)
        if (cok_data_held(R->data, 0x27e9 + (long)id * 0x16 + 2) == level) return id;
    return 0;
}

/* A scroll item (kind 0x27) with count 0x64 + left and its three spell bytes. */
static void study_scroll(uint8_t item[COK_ITEM_SIZE], unsigned left, uint8_t a, uint8_t b, uint8_t c)
{
    memset(item, 0, COK_ITEM_SIZE);
    item[0x28] = 0x27;
    item[0x29] = (uint8_t)(0x64 + left);
    item[0x36] = a;
    item[0x37] = b;
    item[0x38] = c;
}

/* Learning with the table's levels: a member with two first-level marks and four study hours: nothing until
 * tick 48 (the fourth hour ends and the timer starts at 3), the first learned at 51, the second at 54, the
 * timer then 0 and nothing more (the rest's 57 ticks). */
static void test_study_timer(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; learning at rest not checked");
        return;
    }
    rest_open();
    uint8_t (*saved)[COK_ITEM_SIZE] = menu_c->items;
    size_t saved_count = menu_c->item_count;
    menu_c->items = NULL; /* no scrolls: the memorised spells only */
    menu_c->item_count = 0;
    uint8_t *c = menu_c->record;
    unsigned one = study_spell_of_level(1);
    CHECK(one != 0);
    memset(c + 0xce, 0, 0x89);
    c[0xce] = c[0xcf] = (uint8_t)(0x80 | one);
    c[0x86] = 4;
    menu_game.rest[3] = 4;
    menu_game.rest[2] = 4;
    menu_game.rest[1] = 5; /* 4:45, 57 ticks */
    study_begin();
    bool interrupted = true;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(study_logged == 2);
    CHECK(study_log[0].tick == 51 && study_log[0].memorised == 1);
    CHECK(study_log[1].tick == 54 && study_log[1].memorised == 0);
    CHECK(c[0x86] == 0 && menu_game.learn_ticks[0] == 0 && menu_game.heal_ticks == 57);
    CHECK(c[0xce] == one && c[0xcf] == one);
    delay_probe = NULL;
    menu_c->items = saved;
    menu_c->item_count = saved_count;
    menu_close();
}

/* A special spell (0x39: the table's level, else 4 by 1396:0f69) learned 3 ticks a level after tick 48: 60 with
 * level 4. A third-level spell with six hours: tick 72 + 9 = 81. */
static void test_study_levels(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; learning at rest's levels not checked");
        return;
    }
    rest_open();
    uint8_t *c = menu_c->record;
    unsigned table39 = cok_data_held(R->data, 0x27e9 + 0x39L * 0x16 + 2);
    unsigned want39 = table39 != 0 ? table39 : 4;
    memset(c + 0xce, 0, 0x89);
    c[0xce] = 0x80 | 0x39;
    c[0x86] = 4;
    menu_game.rest[3] = 6; /* 72 ticks */
    study_begin();
    bool interrupted = true;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(study_logged == 1 && study_log[0].tick == 48 + 3 * want39 && study_log[0].memorised == 0);
    CHECK(c[0xce] == 0x39);
    delay_probe = NULL;

    rest_open();
    c = menu_c->record;
    unsigned three = study_spell_of_level(3);
    CHECK(three != 0);
    memset(c + 0xce, 0, 0x89);
    c[0xce] = 0x80 | (uint8_t)three;
    c[0x86] = 6;
    menu_game.rest[3] = 6;
    menu_game.rest[2] = 4;
    menu_game.rest[1] = 5; /* 6:45, 81 ticks */
    study_begin();
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(study_logged == 1 && study_log[0].tick == 81 && study_log[0].memorised == 0);
    CHECK(c[0xce] == three);
    delay_probe = NULL;
    menu_close();
}

/* A scroll's spell and a memorised one, both first level, four hours: the scroll first (tick 51, its spell
 * scribed and its known bit set; the scroll's count 0x65 goes to 0x64 and the item stays), then the memorised
 * one (tick 54, "has memorized"). */
static void test_study_scroll_first(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; learning from a scroll not checked");
        return;
    }
    rest_open();
    uint8_t *c = menu_c->record;
    const cok_character_layout *L = R->character;
    unsigned one = study_spell_of_level(1);
    uint8_t items[1][COK_ITEM_SIZE];
    study_scroll(items[0], 1, (uint8_t)(0x80 | one), 0, 0);
    uint8_t (*saved)[COK_ITEM_SIZE] = menu_c->items;
    size_t saved_count = menu_c->item_count;
    menu_c->items = items;
    menu_c->item_count = 1;
    memset(c + 0xce, 0, 0x89);
    c[0xce] = (uint8_t)(0x80 | one);
    c[0x86] = 4;
    menu_game.rest[3] = 4;
    menu_game.rest[2] = 4;
    menu_game.rest[1] = 5; /* 57 ticks */
    study_begin();
    bool interrupted = true;
    size_t known = cok_field_offset(L, COK_FIELD_KNOWN_SPELL_BITS) + (one - 1) / 8;
    CHECK(cok_field_offset(L, COK_FIELD_KNOWN_SPELL_BITS) == 0x157);
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(study_logged == 2);
    CHECK(study_log[0].tick == 51 && study_log[0].memorised == 1 && study_log[0].scroll == 0);
    CHECK(study_log[1].tick == 54 && study_log[1].memorised == 0 && study_log[1].scroll == 0);
    CHECK((c[known] & (1u << ((one - 1) % 8))) != 0);
    CHECK(menu_c->item_count == 1 && items[0][0x29] == 0x64 && items[0][0x36] == 0);
    delay_probe = NULL;
    menu_c->items = saved;
    menu_c->item_count = saved_count;
    menu_close();
}

/* The measured scribing (the original, DOSBox-X): a scroll with spell 30 marked in its third byte and
 * 31 in the known bits (+0x15a) becomes 63 at tick 54 (48 + 2 * 3: the spell's level 2), with one draw of
 * RandSeed (the message's wait); the rest is 4:30. The scroll's count 0x66 goes to 0x65 and the item stays. */
static void test_study_scribe_measured(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the measured scribing not checked");
        return;
    }
    rest_open();
    uint8_t *c = menu_c->record;
    static const uint8_t snippet[17] = {0x27, 0x66, 0x27, 0x89, 0x01, 0x00, 0xb8, 0x0b, 0x01,
                                        0x00, 0x00, 0x20, 0x00, 0x00, 0x0b, 0x9e, 0x20};
    uint8_t items[1][COK_ITEM_SIZE];
    memset(items, 0, sizeof items);
    memcpy(items[0] + 0x28, snippet, sizeof snippet); /* the item's +0x28 on */
    uint8_t (*saved)[COK_ITEM_SIZE] = menu_c->items;
    size_t saved_count = menu_c->item_count;
    menu_c->items = items;
    menu_c->item_count = 1;
    memset(c + 0xce, 0, 0x89);
    c[0x86] = 4;
    c[0x15a] = 31;
    menu_game.rest[3] = 4;
    menu_game.rest[2] = 3; /* 4:30, 54 ticks */
    study_begin();
    uint32_t want = menu_game.vm.seed;
    cok_tp_random(&want, 1000);
    bool interrupted = true;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(study_logged == 1 && study_log[0].tick == 54 && study_log[0].scroll == 0);
    CHECK(c[0x15a] == 63);
    CHECK(items[0][0x37] == 0 && items[0][0x29] == 0x65 && menu_c->item_count == 1);
    CHECK(menu_game.vm.seed == want);
    delay_probe = NULL;
    menu_c->items = saved;
    menu_c->item_count = saved_count;
    menu_close();
}

/* An inactive member (+0x18b 0) learns nothing from memory (089b) but scribes from a scroll (0995 does not
 * test it): the scroll's spell at 51, the memorised mark left, and no timer after. */
static void test_study_inactive(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the inactive member's learning not checked");
        return;
    }
    rest_open();
    uint8_t *c = menu_c->record;
    unsigned one = study_spell_of_level(1);
    uint8_t items[1][COK_ITEM_SIZE];
    study_scroll(items[0], 1, (uint8_t)(0x80 | one), 0, 0);
    uint8_t (*saved)[COK_ITEM_SIZE] = menu_c->items;
    size_t saved_count = menu_c->item_count;
    menu_c->items = items;
    menu_c->item_count = 1;
    memset(c + 0xce, 0, 0x89);
    c[0xce] = (uint8_t)(0x80 | one);
    cok_field_set8(R->character, c, COK_FIELD_ACTIVE, 0);
    c[0x86] = 4;
    menu_game.rest[3] = 4;
    menu_game.rest[2] = 4;
    menu_game.rest[1] = 5;
    study_begin();
    bool interrupted = true;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(study_logged == 1 && study_log[0].tick == 51 && study_log[0].memorised == 1 &&
          study_log[0].scroll == 0);
    CHECK(c[0xce] == (0x80 | one) && menu_game.learn_ticks[0] == 0);
    delay_probe = NULL;
    cok_field_set8(R->character, c, COK_FIELD_ACTIVE, 1);
    menu_c->items = saved;
    menu_c->item_count = saved_count;
    menu_close();
}

/* The walk: a scroll used up (count 0x64, one spell: 0x63, removed) and a second marked scroll: the walk ends
 * with the removed one (its next pointer is nil, 177e:148c), so the second is not found and the timer stays 0.
 * A bit 7 alone (0x80) in a scroll is no spell. A bundle with count 0 is passed over; with contents it stops
 * (1396:09e2). */
static void test_study_walk(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the study walk not checked");
        return;
    }
    rest_open();
    uint8_t *c = menu_c->record;
    unsigned one = study_spell_of_level(1), two = study_spell_of_level(2);
    CHECK(one != 0 && two != 0);
    uint8_t items[2][COK_ITEM_SIZE];
    study_scroll(items[0], 0, (uint8_t)(0x80 | one), 0, 0);
    study_scroll(items[1], 1, (uint8_t)(0x80 | two), 0, 0);
    uint8_t (*saved)[COK_ITEM_SIZE] = menu_c->items;
    size_t saved_count = menu_c->item_count;
    menu_c->items = items;
    menu_c->item_count = 2;
    memset(c + 0xce, 0, 0x89);
    menu_game.rest[1] = 5; /* one tick: the study hours are 0, so the walk runs at once */
    study_begin();
    bool interrupted = true;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(study_logged == 1 && study_log[0].tick == 1 && study_log[0].scroll == 1);
    CHECK(menu_c->item_count == 1 && items[0][0x36] == (0x80 | two));
    CHECK(menu_game.learn_ticks[0] == 0);
    delay_probe = NULL;

    /* A bit 7 alone: no spell, nothing scribed, the item kept. */
    study_reset();
    study_scroll(items[0], 1, 0x80, 0, 0);
    menu_c->items = items;
    menu_c->item_count = 1;
    menu_game.rest[1] = 5;
    study_begin();
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(study_logged == 0 && items[0][0x36] == 0x80 && menu_c->item_count == 1);
    CHECK(menu_game.learn_ticks[0] == 0);
    delay_probe = NULL;

    /* A bundle with no contents is passed over; with contents it stops (09e2). */
    uint8_t bundle[1][COK_ITEM_SIZE];
    memset(bundle, 0, sizeof bundle);
    bundle[0][0x28] = 0x49;
    menu_c->items = bundle;
    menu_c->item_count = 1;
    study_reset();
    bundle[0][0x35] = 0;
    menu_game.rest[1] = 5;
    CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    study_reset();
    bundle[0][0x35] = 1;
    menu_game.rest[1] = 5;
    CHECK(!queen_rest(&menu_game, false, &interrupted, true));
    CHECK(menu_game.vm.status == COK_ECL_UNPORTED && strstr(menu_game.error, "09e2") != NULL);
    CHECK(!menu_game.resting);
    menu_c->items = saved;
    menu_c->item_count = saved_count;
    menu_close();
}

/* Scrolls and the walk after a use-up, each case as measured in the original (DOSBox-X, the marks written into
 * the items while the camp's menu waited, variable 0x2b 0): 0x0b and 0x81 are of level 1, 0x9e and 0x96 of
 * level 2. The ticks are the ones each spell is said at. */
static void test_study_scrolls_measured(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the measured scrolls not checked");
        return;
    }
    static const struct {
        uint8_t kind;         /* +0x28: 0x27 or 0x28 */
        uint8_t scroll[2][4]; /* the count (+0x29) and the three spells; a count of 0: no such scroll */
        uint8_t memorised;
        unsigned said, tick[3];
        size_t left;       /* the scrolls left */
        uint8_t last[4];   /* the last of them after the rest */
    } cases[] = {
        /* Two equal marks on a scroll that stays: the last goes, and nothing more is found on it. */
        {0x27, {{0x65, 0x8b, 0x8b, 0}}, 0, 2, {51, 52}, 0, {0}},
        /* A scroll removed, then a marked one: scribed a tick later, not 3 ticks a level. */
        {0x27, {{0x64, 0x8b, 0, 0}, {0x65, 0x9e, 0, 0}}, 0, 2, {51, 52}, 1, {0x64, 0, 0, 0}},
        /* The same with a memorised mark: its level sets the timer, but the scroll goes first. */
        {0x27, {{0x64, 0x8b, 0, 0}, {0x65, 0x9e, 0, 0}}, 0x81, 3, {51, 54, 57}, 1, {0x64, 0, 0, 0}},
        /* Two equal marks on a scroll that goes: the used byte is 0 in the freed record too. */
        {0x27, {{0x64, 0x8b, 0x8b, 0}}, 0x96, 2, {51, 57}, 0, {0}},
        /* Two marks on an item of kind 0x28 and a memorised one: the scroll's level sets the timer. */
        {0x28, {{0x65, 0x8b, 0x9e, 0}}, 0x81, 3, {51, 57, 60}, 0, {0}},
    };
    for (size_t n = 0; n < sizeof cases / sizeof *cases; ++n) {
        rest_open();
        uint8_t *c = menu_c->record;
        uint8_t items[2][COK_ITEM_SIZE];
        size_t held = 0;
        for (size_t k = 0; k < 2; ++k) {
            const uint8_t *s = cases[n].scroll[k];
            if (s[0] == 0) continue;
            study_scroll(items[held], (unsigned)(s[0] - 0x64), s[1], s[2], s[3]);
            items[held++][0x28] = cases[n].kind;
        }
        uint8_t (*saved)[COK_ITEM_SIZE] = menu_c->items;
        size_t saved_count = menu_c->item_count;
        menu_c->items = items;
        menu_c->item_count = held;
        memset(c + 0xce, 0, 0x89);
        c[0xce] = cases[n].memorised;
        c[0x86] = 4;
        menu_game.rest[3] = 5; /* 60 ticks */
        study_begin();
        bool interrupted = true;
        CHECK(queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
        CHECK(study_logged == cases[n].said);
        for (unsigned k = 0; k < study_logged && k < 3; ++k) CHECK(study_log[k].tick == cases[n].tick[k]);
        CHECK(menu_c->item_count == cases[n].left);
        if (menu_c->item_count != 0) {
            const uint8_t *item = items[menu_c->item_count - 1];
            CHECK(item[0x29] == cases[n].last[0] && memcmp(item + 0x36, cases[n].last + 1, 3) == 0);
        }
        CHECK(c[0xce] == (cases[n].memorised & 0x7f));
        delay_probe = NULL;
        menu_c->items = saved;
        menu_c->item_count = saved_count;
        menu_close();
    }
}

/* A mark with no spell (0x80) in the memorised bytes: 089b takes it (it tests bit 7 alone) and would read
 * the name of spell 0, which has none: the run stops as undefined, and reads nothing outside a table. */
static void test_study_mark_alone(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the mark alone not checked");
        return;
    }
    rest_open();
    uint8_t *c = menu_c->record;
    memset(c + 0xce, 0, 0x89);
    c[0xce] = 0x80;
    c[0x86] = 0;
    menu_game.rest[1] = 5;
    bool interrupted = true;
    CHECK(!queen_rest(&menu_game, false, &interrupted, true) && !interrupted);
    CHECK(menu_game.vm.status == COK_ECL_UNDEFINED && strstr(menu_game.error, "7fd8:45d7") != NULL);
    CHECK(!menu_game.resting);
    menu_close();
}

/* 442e: a scroll's last matching spell byte goes; the count goes down; below 0x64 the item is removed. Three
 * spells with count 0x66: the second (6) goes at 0x65, the first (5) at 0x64, the third (7) at 0x63 and the item
 * is removed. Two equal spells: the last goes. */
static void test_study_use_up(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the scroll use-up not checked");
        return;
    }
    rest_open();
    uint8_t items[2][COK_ITEM_SIZE];
    study_scroll(items[0], 2, 5, 6, 7);
    study_scroll(items[1], 1, 4, 4, 0);
    uint8_t (*saved)[COK_ITEM_SIZE] = menu_c->items;
    size_t saved_count = menu_c->item_count;
    menu_c->items = items;
    menu_c->item_count = 2;
    bool removed = true;
    CHECK(queen_scroll_use_up(&menu_game, menu_c, 0, 6, &removed) && !removed);
    CHECK(items[0][0x37] == 0 && items[0][0x36] == 5 && items[0][0x38] == 7 && items[0][0x29] == 0x65);
    CHECK(queen_scroll_use_up(&menu_game, menu_c, 0, 5, &removed) && !removed);
    CHECK(items[0][0x36] == 0 && items[0][0x29] == 0x64);
    CHECK(queen_scroll_use_up(&menu_game, menu_c, 0, 7, &removed) && removed);
    CHECK(menu_c->item_count == 1);
    /* Now the second scroll, 4, 4, 0 with count 0x65: the last of the two 4s goes, the count 0x64, kept. */
    CHECK(queen_scroll_use_up(&menu_game, menu_c, 0, 4, &removed) && !removed);
    CHECK(items[0][0x36] == 4 && items[0][0x37] == 0 && items[0][0x29] == 0x64);
    menu_c->items = saved;
    menu_c->item_count = saved_count;
    menu_close();
}

/* b7fb (a Fix rest, learn false): nothing is learned, the marks stay, and the timers are 0 after. */
static void test_study_no_learning(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest with no learning not checked");
        return;
    }
    rest_open();
    uint8_t *c = menu_c->record;
    unsigned one = study_spell_of_level(1);
    uint8_t items[1][COK_ITEM_SIZE];
    study_scroll(items[0], 1, (uint8_t)(0x80 | one), 0, 0);
    uint8_t (*saved)[COK_ITEM_SIZE] = menu_c->items;
    size_t saved_count = menu_c->item_count;
    menu_c->items = items;
    menu_c->item_count = 1;
    memset(c + 0xce, 0, 0x89);
    c[0xce] = (uint8_t)(0x80 | one);
    c[0x86] = 4;
    memset(menu_game.learn_ticks, 9, sizeof menu_game.learn_ticks);
    menu_game.rest[3] = 4;
    menu_game.rest[2] = 4;
    menu_game.rest[1] = 5;
    study_begin();
    bool interrupted = true;
    CHECK(queen_rest(&menu_game, false, &interrupted, false) && !interrupted);
    CHECK(study_logged == 0 && c[0xce] == (0x80 | one) && items[0][0x36] == (0x80 | one));
    CHECK(menu_game.learn_ticks[0] == 0);
    delay_probe = NULL;
    menu_c->items = saved;
    menu_c->item_count = saved_count;
    menu_close();
}

/* The camp's rest runs as long as the longest member's study (queen_camp_rest): CINDER with a first-level
 * mark (4:15) and a second member with a third-level one (6:45): 81 ticks. Her mark goes at 51, the second's
 * at 81. */
static void test_study_longest(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the longest study not checked");
        return;
    }
    rest_open();
    cok_character *second = calloc(1, sizeof *second);
    CHECK(second != NULL);
    memcpy(second->record, menu_c->record, sizeof second->record);
    second->combat = NULL;
    CHECK(cok_party_add(&menu_game.party, R, second));
    CHECK(menu_game.party.count == 2);
    uint8_t *a = menu_c->record, *b = second->record;
    unsigned one = study_spell_of_level(1), three = study_spell_of_level(3);
    memset(a + 0xce, 0, 0x89);
    memset(b + 0xce, 0, 0x89);
    a[0xce] = (uint8_t)(0x80 | one);
    b[0xce] = (uint8_t)(0x80 | three);
    script.keys = "R";
    script.at = 0;
    script.pending = false;
    study_begin();
    bool interrupted = true;
    CHECK(queen_camp_rest(&menu_game, &interrupted) && !interrupted);
    CHECK(study_logged == 2 && study_log[0].tick == 51 && study_log[0].memorised == 1);
    CHECK(study_log[1].tick == 81 && study_log[1].memorised == 0);
    CHECK(menu_game.heal_ticks == 81);
    delay_probe = NULL;
    script.keys = "";
    menu_close();
}

/* The camping picture stands still in the rest's menu (1396:0701: 1bdb:1e29's last argument 0) and in
 * "Stop Resting?" (DS:ae64, picture_shown), and animates in the camp's bars (1a1b with 1). */
static unsigned rest_reads, rest_animated;
static void rest_picture_probe(void)
{
    ++rest_reads;
    if (cok_dark_queen_picture_animating(&menu_game)) ++rest_animated;
}

static void test_rest_picture(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's picture not checked");
        return;
    }
    rest_open();
    menu_game.picture_shown = false; /* DS:ae64 at the commands (5f07:1304), which Encamp leaves */
    CHECK(queen_screen_as_it_was(&menu_game)); /* the camp's screen, with its picture */
    CHECK(!menu_game.picture_shown);
    script.look = rest_picture_probe;
    static const char *const items[] = {"Rest"};
    script.keys = "R";
    script.at = 0;
    rest_reads = rest_animated = 0;
    CHECK(queen_camp_bar_menu(&menu_game, "", items, 1) == 0);
    CHECK(rest_reads == 1 && rest_animated == 1);
    script.keys = "Rxy";
    script.at = 0;
    script.pending = true;
    script.wait_at = 1;
    menu_game.rest[1] = 10;
    rest_reads = rest_animated = 0;
    bool interrupted;
    CHECK(queen_rest(&menu_game, true, &interrupted, true));
    CHECK(rest_reads == 3 && rest_animated == 0);
    script.look = NULL;
    script.pending = false;
    script.wait_at = 0;
    menu_close();
}

/* The camp's entry (2d42-2d5c) zeroes the healing count and the rest's times, not the rest ticks:
 * PROGRAM 9 (Encamp) run as the script's code, its camp menu left by Escape. */
static void test_rest_encamp_entry(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's entry not checked");
        return;
    }
    rest_open();
    menu_game.heal_ticks = 0x11f;
    menu_game.rest_ticks = 7;
    menu_game.rest[1] = 10;
    /* PROGRAM 9, EXIT; at 0x8004 the camp vector, a bare EXIT (the Dark Queen's bytes). */
    static const uint8_t code[] = {0x38, 0, 9, 0x00, 0x00};
    memset(menu_game.vm.code, 0, sizeof menu_game.vm.code);
    memcpy(menu_game.vm.code, code, sizeof code);
    menu_game.vm.vectors[2] = COK_ECL_BASE + 4;
    script.keys = "\x1b";
    script.at = 0;
    CHECK(cok_ecl_run(&menu_game.vm, COK_ECL_BASE) == COK_ECL_OK);
    CHECK(menu_game.heal_ticks == 0 && menu_game.rest[1] == 0 && menu_game.rest_ticks == 7);
    script.keys = "";
    menu_close();
}

/* The keys running out at "Stop Resting?" end the rest: not interrupted, and resting cleared. */
static void test_rest_keys_out(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the rest's keys running out not checked");
        return;
    }
    rest_open();
    /* R is the menu's; x asks the question, and no key is left for its answer. */
    script.keys = "Rx";
    script.at = 0;
    script.pending = true;
    script.wait_at = 1;
    menu_game.rest[1] = 10;
    bool interrupted = true;
    CHECK(!queen_rest(&menu_game, true, &interrupted, true) && !interrupted);
    CHECK(!menu_game.resting);
    script.pending = false;
    script.wait_at = 0;
    menu_close();
}

/* The member keys (5e22:067c): Down picks the next member and Up the previous, the head after the
 * last. Two members: CINDER and a copy of her. */
static void test_member_keys(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the member keys not checked");
        return;
    }
    menu_open();
    cok_character *second = calloc(1, sizeof *second);
    CHECK(second != NULL);
    memcpy(second->record, menu_c->record, sizeof second->record);
    second->combat = NULL;
    CHECK(cok_party_add(&menu_game.party, R, second));
    CHECK(menu_game.party.count == 2);
    menu_game.vm.character = menu_game.party.members[0]->record;
    queen_member_key(&menu_game, 0x84);
    CHECK(menu_game.vm.character == menu_game.party.members[1]->record);
    queen_member_key(&menu_game, 0x84);
    CHECK(menu_game.vm.character == menu_game.party.members[0]->record);
    queen_member_key(&menu_game, 0x88);
    CHECK(menu_game.vm.character == menu_game.party.members[1]->record);
    menu_close();
}

/* The seam (cok_arena_say and cok_arena_clear_text outside a battle): Dark Queen's camp say, with the
 * text on row 19 (the name on 18) and, waited, the speed's draw and the clear of rows 18-22. */
static void test_camp_seam(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's seam not checked");
        return;
    }
    rest_open();
    CHECK(cok_adventure_drawing(&menu_game)->arena_tiles(&menu_game, false, 4)); /* no text's delay */
    memset(menu_game.screen.pixels, 0x00, 320 * 200);
    uint32_t seed = menu_game.vm.seed, want = seed;
    cok_tp_random(&want, 1000);
    CHECK(cok_arena_say(&menu_game, menu_c, "HELLO", 10, true));
    CHECK(menu_game.vm.seed == want);
    CHECK(rest_window_blank(&menu_game, 18, 22));
    menu_game.resting = true;
    memset(menu_game.screen.pixels, 0x00, 320 * 200);
    cok_arena_say(&menu_game, menu_c, "HI", 10, false);
    CHECK(row_has(&menu_game, 1, 2, 20, 0x07) && !row_has(&menu_game, 1, 2, 18, 0x07));
    cok_arena_clear_text(&menu_game);
    CHECK(rest_window_blank(&menu_game, 18, 22));
    menu_close();
}

/* At the speed's wait of the spell text: the text on row 19 (after the name) and the spell's name on
 * row 20, in colour 7 (the camp's text is cleared after the wait, so they are looked at here). */
static bool spell_seen_text, spell_seen_name;
static void spell_text_probe(void)
{
    spell_seen_text = spell_seen_text || row_has(&menu_game, 1, 38, 19, 0x07);
    spell_seen_name = spell_seen_name || row_has(&menu_game, 1, 38, 20, 0x07);
}

/* The spell text of 7fd8:45d7 in the camp: the spell's name on row 20, one draw, the text after the
 * name on row 19. */
static void test_camp_spell_text(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's spell text not checked");
        return;
    }
    rest_open();
    memset(menu_game.screen.pixels, 0x00, 320 * 200);
    uint32_t seed = menu_game.vm.seed, want = seed;
    cok_tp_random(&want, 1000);
    /* The text is on the screen at the speed's wait (the call clears it after). */
    spell_seen_text = spell_seen_name = false;
    delay_probe = spell_text_probe;
    queen_camp_spell_text(&menu_game, menu_c->record, "has memorized", 1);
    delay_probe = NULL;
    CHECK(menu_game.vm.seed == want);
    CHECK(spell_seen_text && spell_seen_name);
    CHECK(rest_window_blank(&menu_game, 18, 22));
    menu_close();
}


/* Part 47a: the camp's Fix (queen_camp.c's queen_camp_fix, 7070:2ad0), in the rest's harness. CINDER is the party's
 * first member (rest_open); the others are clones of her record (fix_second). fix_member sets a member's state: active,
 * status 0, hit points and most (the base most too), the scores (wisdom 9, constitution 14), the class levels with no
 * drain, the spells a day and the known spells and the memorised ones cleared, no effects (menu_open made a new game). */
static void fix_member(cok_character *m, unsigned hp, unsigned most)
{
    const cok_character_layout *L = R->character;
    uint8_t *r = m->record;
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_combat_set_field_word(R, r, COK_FIELD_STATUS, 0);
    cok_combat_set_field_word(R, r, COK_FIELD_RACE, 0);
    cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, (uint8_t)most);
    cok_field_set8(L, r, COK_FIELD_BASE_HIT_POINTS, (uint8_t)most);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, (uint8_t)hp);
    cok_field_set8_at(L, r, COK_FIELD_SCORE, COK_SCORE_WISDOM, 9);
    cok_field_set8_at(L, r, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 14);
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, 14);
    for (size_t k = 0; k < 7; ++k) {
        cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, k, 0);
        cok_field_set8_at(L, r, COK_FIELD_UNDRAINED_LEVEL, k, 0);
    }
    memset(r + 0x166, 0, 0x24);
    memset(r + 0x157, 0, 0x10);
    memset(r + 0xce, 0, 0x89);
    m->item_count = 0;
}

static cok_character *fix_second(void)
{
    cok_character *second = calloc(1, sizeof *second);
    CHECK(second != NULL);
    memcpy(second->record, menu_c->record, sizeof second->record);
    second->combat = NULL;
    CHECK(cok_party_add(&menu_game.party, R, second));
    return second;
}

static void fix_spell_day(cok_character *m, unsigned row, unsigned level, unsigned n)
{
    cok_field_set8_at2(R->character, m->record, COK_FIELD_SPELLS_A_DAY, row, level, (uint8_t)n);
}

static void fix_know_spell(cok_character *m, unsigned spell)
{
    size_t at = cok_field_offset(R->character, COK_FIELD_KNOWN_SPELL_BITS) + (spell - 1) / 8;
    m->record[at] |= (uint8_t)(1u << ((spell - 1) % 8));
}

static void fix_level(cok_character *m, unsigned k, unsigned level)
{
    cok_field_set8_at(R->character, m->record, COK_FIELD_CLASS_LEVEL, k, (uint8_t)level);
    cok_field_set8_at(R->character, m->record, COK_FIELD_UNDRAINED_LEVEL, k, (uint8_t)level);
}

static bool fix_holds(cok_character *m, uint8_t id)
{
    return cok_character_find_effect(m, id) != NULL;
}

static unsigned fix_hp(cok_character *m)
{
    return cok_field_u8(R->character, m->record, COK_FIELD_HIT_POINTS);
}

static unsigned fix_con(cok_character *m)
{
    return cok_field_u8_at(R->character, m->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION);
}

/* Fix as the camp runs it (no interruption expected): true where it went on and was not interrupted. */
static bool fix_run(void)
{
    bool interrupted = true;
    bool ok = queen_camp_fix(&menu_game, &interrupted);
    CHECK(!queen_camp_fix_resting() && !menu_game.resting);
    return ok && !interrupted;
}

/* Nothing to do: var 2 set (no draw, no rest), or no hit points missing (no draw, no rest). */
static void test_fix_nothing(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's nothing not checked");
        return;
    }
    rest_open();
    fix_member(menu_c, 0, 20);
    fix_spell_day(menu_c, 0, 1, 2);
    menu_game.rest[1] = 10;
    uint32_t seed = menu_game.vm.seed;
    cok_ecl_store(&menu_game.vm, 2, 1);
    CHECK(fix_run());
    CHECK(menu_game.vm.seed == seed && menu_game.rest[1] == 10 && menu_game.heal_ticks == 0);
    cok_ecl_store(&menu_game.vm, 2, 0);
    fix_member(menu_c, 20, 20);
    CHECK(fix_run());
    CHECK(menu_game.vm.seed == seed && menu_game.rest[1] == 10 && menu_game.heal_ticks == 0);
    menu_close();
}

/* The first rest's minutes: two cleric 1 spells a day are 30 minutes (6 ticks of five); knowing Cure Light Wounds
 * (9 a day to the pool) shortens them by pool / missing (6 missing, pool 18: 30 / 3 = 10 minutes); the pool under
 * the missing does not; wisdom 3 is left out, 4 in; a member of status 4 is left out. */
static void test_fix_minutes(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's first rest not checked");
        return;
    }
    rest_open();
    fix_member(menu_c, 0, 40);
    fix_spell_day(menu_c, 0, 1, 2);
    CHECK(fix_run() && menu_game.heal_ticks == 6);

    rest_open();
    fix_member(menu_c, 34, 40);
    fix_spell_day(menu_c, 0, 1, 2);
    fix_know_spell(menu_c, 0x03);
    CHECK(fix_run() && menu_game.heal_ticks == 2 && fix_hp(menu_c) == 40);

    rest_open();
    fix_member(menu_c, 10, 40);
    fix_spell_day(menu_c, 0, 1, 2);
    fix_know_spell(menu_c, 0x03);
    CHECK(fix_run() && menu_game.heal_ticks == 6);

    rest_open();
    fix_member(menu_c, 0, 40);
    fix_spell_day(menu_c, 0, 1, 2);
    cok_field_set8_at(R->character, menu_c->record, COK_FIELD_SCORE, COK_SCORE_WISDOM, 3);
    CHECK(fix_run() && menu_game.heal_ticks == 0);
    cok_field_set8_at(R->character, menu_c->record, COK_FIELD_SCORE, COK_SCORE_WISDOM, 4);
    CHECK(fix_run() && menu_game.heal_ticks == 6);

    rest_open();
    fix_member(menu_c, 0, 40);
    fix_spell_day(menu_c, 0, 1, 2);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_STATUS, 4);
    CHECK(fix_run() && menu_game.heal_ticks == 0);
    menu_close();
}

/* The dice and the pool: CINDER knows Cure Light Wounds (2 a day of cleric 1: 18) and Cure Serious (1 of cleric 4: 17),
 * so the pool is 35 and the rolls are two 1d8 (cleric 1 and druid 2) and one 2d8 + 1 (cleric 4). Her hit points are
 * healed by the pool (none is missing beyond it): the draws are counted from the seed. */
static void test_fix_dice_pool(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's dice and pool not checked");
        return;
    }
    rest_open();
    fix_member(menu_c, 0, 255);
    fix_spell_day(menu_c, 0, 1, 2);
    fix_know_spell(menu_c, 0x03);
    fix_spell_day(menu_c, 0, 4, 1);
    fix_know_spell(menu_c, 0x3a);
    uint32_t want = menu_game.vm.seed;
    unsigned a = cok_dice(&want, 1, 8), b = cok_dice(&want, 1, 8), c = cok_dice(&want, 2, 8) + 1;
    unsigned pool = 35 + a + b + c;
    CHECK(fix_run());
    CHECK(menu_game.vm.seed == want);
    CHECK(fix_hp(menu_c) == pool);
    menu_close();

    /* The pool short and shared: CINDER (most 20) takes 20, the dead and the 0xd7 holder take nothing, the next
     * member takes what is left. */
    rest_open();
    cok_character *dead = fix_second();
    cok_character *guarded = fix_second();
    cok_character *last = fix_second();
    fix_member(menu_c, 0, 20);
    fix_spell_day(menu_c, 0, 1, 2);
    fix_know_spell(menu_c, 0x03);
    fix_member(dead, 0, 40);
    cok_combat_set_field_word(R, dead->record, COK_FIELD_STATUS, 6);
    fix_member(guarded, 0, 40);
    CHECK(queen_add_raw(&menu_game, guarded, 0xd7, 5000, 0, true));
    fix_member(last, 0, 40);
    want = menu_game.vm.seed;
    a = cok_dice(&want, 1, 8);
    b = cok_dice(&want, 1, 8);
    pool = 18 + a + b;
    CHECK(fix_run());
    CHECK(fix_hp(menu_c) == 20 && fix_hp(dead) == 0 && fix_hp(guarded) == 0);
    CHECK(fix_hp(last) == pool - 20);
    menu_close();
}

/* Heal (the mind 0x44): a Heal that is known to a cleric 6 (the pool and the count 1): the mind and the blindness go,
 * and the hit points are healed by the pool. Without the spell the mind stays. */
static void test_fix_heal(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's Heal not checked");
        return;
    }
    rest_open();
    fix_member(menu_c, 0, 20);
    fix_spell_day(menu_c, 0, 6, 1);
    fix_know_spell(menu_c, 0x24);
    CHECK(queen_add_raw(&menu_game, menu_c, 0x44, 5000, 8, true));
    CHECK(queen_add_raw(&menu_game, menu_c, 0x21, 5000, 8, true));
    CHECK(fix_run());
    CHECK(!fix_holds(menu_c, 0x44) && !fix_holds(menu_c, 0x21));
    CHECK(fix_hp(menu_c) == 20);
    menu_close();

    /* Without a cleric 6 slot nothing counts for the mind: the second pass needs the slot too (Heal's count is not
     * tested against what is known). */
    rest_open();
    fix_member(menu_c, 0, 20);
    CHECK(queen_add_raw(&menu_game, menu_c, 0x44, 5000, 8, true));
    CHECK(fix_run());
    CHECK(fix_holds(menu_c, 0x44) && fix_hp(menu_c) == 0);
    menu_close();
}

/* Stone to Flesh: a stoned CINDER (status 7) is cured by a healer's mage 6 spell known: the status 0, the hit points 1,
 * active. Its rest is the second one (90 minutes for the one stone: 18 ticks, nothing in the first). A readied 0x8c item
 * keeps her stone and her rest out (no need). */
static void test_fix_stone(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's stone not checked");
        return;
    }
    /* The healer's mage 6 slot but no Stone to Flesh known: no first-pass cure, so the stone is the second pass's need
     * (90 minutes: 18 ticks) and is cured there. */
    rest_open();
    cok_character *healer = fix_second();
    fix_member(menu_c, 5, 20);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_STATUS, 7);
    fix_member(healer, 20, 20);
    fix_spell_day(healer, 2, 6, 1);
    CHECK(fix_run());
    CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 0);
    CHECK(fix_hp(menu_c) == 1 && cok_field_u8(R->character, menu_c->record, COK_FIELD_ACTIVE) == 1);
    CHECK(menu_game.heal_ticks == 18);
    menu_close();

    /* Known: cured in the first pass, so the second pass needs nothing and its rest is none. */
    rest_open();
    healer = fix_second();
    fix_member(menu_c, 5, 20);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_STATUS, 7);
    fix_member(healer, 20, 20);
    fix_spell_day(healer, 2, 6, 1);
    fix_know_spell(healer, 0x71);
    CHECK(fix_run());
    CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 0 && fix_hp(menu_c) == 1);
    CHECK(menu_game.heal_ticks == 0);
    menu_close();

    rest_open();
    healer = fix_second();
    fix_member(menu_c, 5, 20);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_STATUS, 7);
    fix_member(healer, 20, 20);
    fix_spell_day(healer, 2, 6, 1);
    fix_know_spell(healer, 0x71);
    menu_c->item_count = 1;
    menu_c->items[0][0x37] = 0x8c;
    menu_c->items[0][0x32] = 1;
    CHECK(fix_run());
    CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 7 && fix_hp(menu_c) == 5);
    CHECK(menu_game.heal_ticks == 0);
    menu_c->item_count = 0;
    menu_close();

    rest_open();
    fix_member(menu_c, 5, 20);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_STATUS, 7);
    CHECK(fix_run());
    CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 7);
    menu_close();
}

/* Neutralize, Raise Dead and Resurrection (the dead are CINDER, a holder of race 2 unless a case says otherwise; the
 * healer is the second member, whose spells the counts take). Poisoned: detoxified, the hit points 1; a dead poisoned
 * one is detoxified and not raised (status 0). Dead: race 2 raised, race 0 and 1 left dead. Resurrection: the hit points
 * 1, the constitution kept. Two dead with one of each spell: the first resurrected, the second left (the raise dropped). */
static void fix_raise_case(unsigned race, bool poison, bool raise_spell, bool resurrect_spell)
{
    rest_open();
    cok_character *healer = fix_second();
    /* Most 1: the hit points the cure gives (1) are all there is, so the rolls the healer's slots make heal nothing. */
    fix_member(menu_c, 0, 1);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_STATUS, 6);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_RACE, race);
    fix_member(healer, 20, 20);
    if (poison) {
        CHECK(queen_add_raw(&menu_game, menu_c, 0x37, 5000, 0xff, true));
        fix_spell_day(healer, 0, 4, 1);
        fix_know_spell(healer, 0x43);
    }
    if (raise_spell) {
        fix_spell_day(healer, 0, 5, 1);
        fix_know_spell(healer, 0x4b);
    }
    if (resurrect_spell) {
        fix_spell_day(healer, 0, 6, 1);
        fix_know_spell(healer, 0x69);
    }
}

static void test_fix_poison_raise(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's poison and raise not checked");
        return;
    }
    fix_raise_case(0, true, false, false);
    CHECK(fix_run());
    CHECK(!fix_holds(menu_c, 0x37) && cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 0);
    CHECK(fix_hp(menu_c) == 1);
    menu_close();

    /* Poisoned and dead, with a Raise Dead to hand too: detoxified first (status 0), so not raised (con kept). */
    fix_raise_case(2, true, true, false);
    CHECK(fix_run());
    CHECK(!fix_holds(menu_c, 0x37) && cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 0);
    CHECK(fix_hp(menu_c) == 1 && fix_con(menu_c) == 14);
    menu_close();

    fix_raise_case(1, false, true, false);
    CHECK(fix_run());
    CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 6 && fix_hp(menu_c) == 0);
    menu_close();

    fix_raise_case(0, false, true, false);
    CHECK(fix_run());
    CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 6);
    menu_close();

    fix_raise_case(2, false, true, false);
    CHECK(fix_run());
    CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 0 && fix_hp(menu_c) == 1);
    menu_close();

    fix_raise_case(2, false, false, true);
    CHECK(fix_run());
    CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 0 && fix_hp(menu_c) == 1);
    CHECK(fix_con(menu_c) == 14);
    menu_close();

    /* Two dead, both race 2: CINDER is resurrected (first in order), the second stays dead (the raise was dropped). */
    rest_open();
    cok_character *second = fix_second();
    cok_character *healer = fix_second();
    fix_member(menu_c, 0, 20);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_STATUS, 6);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_RACE, 2);
    fix_member(second, 0, 20);
    cok_combat_set_field_word(R, second->record, COK_FIELD_STATUS, 6);
    cok_combat_set_field_word(R, second->record, COK_FIELD_RACE, 2);
    fix_member(healer, 20, 20);
    fix_spell_day(healer, 0, 5, 1);
    fix_know_spell(healer, 0x4b);
    fix_spell_day(healer, 0, 6, 1);
    fix_know_spell(healer, 0x69);
    CHECK(fix_run());
    CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_combat_field_word(R, second->record, COK_FIELD_STATUS) == 6 && fix_hp(second) == 0);
    menu_close();
}

/* Raised (7070:28cf): the constitution one less where above 0; with 14 or more, the most drops by the loss (most over
 * base) divided by the classes' share. Cases (the constitution after the one less): a cleric 8 at 15 (share 8, loss 10
 * gives 1: most 39); a fighter 8 alone at 14 (share 0: the whole loss, most 30); 12 (under 14: unchanged); a cleric 8 at
 * 18 with a loss of 48 (share 16, the most kept, 80); a fighter 8 at 17 with the same loss (share 24: 2, most 78). */
static void fix_raise_shares(unsigned con_before, unsigned cls, unsigned level, unsigned most,
                             unsigned base, unsigned want_con, unsigned want_most)
{
    rest_open();
    cok_character *healer = fix_second();
    fix_member(menu_c, 0, most);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_BASE_HIT_POINTS, (uint8_t)base);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_STATUS, 6);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_RACE, 2);
    cok_field_set8_at(R->character, menu_c->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, (uint8_t)con_before);
    fix_level(menu_c, cls, level);
    fix_member(healer, 20, 20);
    fix_spell_day(healer, 0, 5, 1);
    fix_know_spell(healer, 0x4b);
    CHECK(fix_run());
    CHECK(fix_con(menu_c) == want_con);
    CHECK(cok_field_u8(R->character, menu_c->record, COK_FIELD_MAX_HIT_POINTS) == want_most);
    menu_close();
}

static void test_fix_raise_shares(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's raised constitution not checked");
        return;
    }
    fix_raise_shares(16, 0, 8, 40, 30, 15, 39);
    fix_raise_shares(15, 2, 8, 40, 30, 14, 30);
    fix_raise_shares(13, 0, 8, 40, 30, 12, 40);
    fix_raise_shares(19, 0, 8, 80, 32, 18, 80);
    fix_raise_shares(18, 2, 8, 80, 32, 17, 78);
    /* Levels 1 and 4 have no share at 14 (the whole loss), 5 has; level 3 lowers the most at 17, level 4 does not. */
    fix_raise_shares(15, 1, 8, 40, 30, 14, 30);
    fix_raise_shares(15, 4, 8, 40, 30, 14, 30);
    fix_raise_shares(15, 5, 8, 40, 30, 14, 39);
    fix_raise_shares(18, 3, 8, 80, 32, 17, 78);
    fix_raise_shares(18, 4, 8, 80, 32, 17, 80);
}

/* Restoration (7fd8:2ccc through the walk): the drained CINDER (level 8, undrained 12) and the walk over the counts.
 * With a stoned member after her in the order, the walk takes RESTORE, NEED_STONE and STONE (each 1): three levels. With
 * the stoned one first, her stone is cured first (STONE spent): two levels. */
static void fix_restore_case(bool stoned_first, unsigned want_level)
{
    rest_open();
    cok_character *other = fix_second();
    cok_character *drained = stoned_first ? other : menu_c;
    cok_character *stoned = stoned_first ? menu_c : other;
    fix_member(stoned, 5, 20);
    cok_combat_set_field_word(R, stoned->record, COK_FIELD_STATUS, 7);
    fix_member(drained, 19, 20);
    fix_level(drained, 0, 8);
    cok_field_set8_at(R->character, drained->record, COK_FIELD_UNDRAINED_LEVEL, 0, 12);
    fix_spell_day(drained, 0, 7, 1);
    fix_spell_day(drained, 2, 6, 1); /* the mage 6 slot, not known: no first-pass cure of the stone */
    CHECK(fix_run());
    CHECK(cok_field_u8_at(R->character, drained->record, COK_FIELD_CLASS_LEVEL, 0) == want_level);
    CHECK(cok_combat_field_word(R, stoned->record, COK_FIELD_STATUS) == 0);
    menu_close();
}

static void test_fix_restoration(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's Restoration not checked");
        return;
    }
    fix_restore_case(false, 11);
    fix_restore_case(true, 10);
}

/* Remove Curse (0x2b, cleric 3 with the count 1) and Cure Blindness (0x25): Bestow Curse (0x24) stays on the member it is
 * removed from; sight goes to the SELECTED member, the blind one that is not selected stays blind; no one selected is a
 * stop (undefined, 7070:2a92). CINDER is the healer (her cleric 3 and the spells are hers). */
static void test_fix_curse_sight(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's curse and sight not checked");
        return;
    }
    rest_open();
    cok_character *other = fix_second();
    fix_member(menu_c, 19, 20);
    fix_spell_day(menu_c, 0, 3, 1);
    fix_know_spell(menu_c, 0x2b);
    fix_know_spell(menu_c, 0x25);
    CHECK(queen_add_raw(&menu_game, menu_c, 0x24, 5000, 0xff, true));
    CHECK(queen_add_raw(&menu_game, menu_c, 0x21, 5000, 0xff, true));
    fix_member(other, 19, 20);
    CHECK(queen_add_raw(&menu_game, other, 0x21, 5000, 0xff, true));
    menu_game.vm.character = menu_c->record;
    CHECK(fix_run());
    CHECK(fix_holds(menu_c, 0x24) && !fix_holds(menu_c, 0x21));
    CHECK(fix_holds(other, 0x21));
    menu_close();

    rest_open();
    fix_member(menu_c, 19, 20);
    fix_spell_day(menu_c, 0, 3, 1);
    fix_know_spell(menu_c, 0x25);
    CHECK(queen_add_raw(&menu_game, menu_c, 0x21, 5000, 0xff, true));
    menu_game.vm.character = NULL;
    bool interrupted = false;
    CHECK(!queen_camp_fix(&menu_game, &interrupted) && menu_game.vm.status == COK_ECL_UNDEFINED);
    CHECK(!queen_camp_fix_resting());
    menu_close();
}

/* Interrupted: an encounter in the first rest (var 0x2b 1, 0x2c 100) heals nothing; the second rest's (the first rest's
 * five-minute ticks plus one, so the second's first tick is one) keeps the first pass: the hit points healed by the
 * first pass stay, and the blindness the second pass would have cured is not. *interrupted is set and the rest flags
 * are clear after each. */
static void test_fix_interrupted(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's interruption not checked");
        return;
    }
    rest_open();
    fix_member(menu_c, 0, 20);
    fix_spell_day(menu_c, 0, 1, 2);
    fix_know_spell(menu_c, 0x03);
    cok_ecl_store(&menu_game.vm, 0x2b, 1);
    cok_ecl_store(&menu_game.vm, 0x2c, 100);
    bool interrupted = false;
    CHECK(queen_camp_fix(&menu_game, &interrupted) && interrupted);
    CHECK(fix_hp(menu_c) == 0 && !menu_game.resting && !queen_camp_fix_resting());
    menu_close();

    rest_open();
    fix_member(menu_c, 0, 20);
    fix_spell_day(menu_c, 0, 1, 2);
    fix_know_spell(menu_c, 0x03);
    fix_spell_day(menu_c, 0, 3, 1);
    CHECK(queen_add_raw(&menu_game, menu_c, 0x21, 5000, 0xff, true));
    cok_ecl_store(&menu_game.vm, 0x2b, 7);
    cok_ecl_store(&menu_game.vm, 0x2c, 100);
    interrupted = false;
    CHECK(queen_camp_fix(&menu_game, &interrupted) && interrupted);
    CHECK(fix_hp(menu_c) == 20 && fix_holds(menu_c, 0x21));
    CHECK(menu_game.rest_ticks == 0 && !menu_game.resting && !queen_camp_fix_resting());
    menu_close();
}

/* A memorised mark stays through Fix's rests (they do not learn). The green fire (0xc4) is not burnt in Fix's rest
 * (no damage, no damage type, no draw), and is added again; the same rest through queen_rest with learning off burns
 * (the control). */
static void test_fix_green_fire(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's green fire not checked");
        return;
    }
    rest_open();
    fix_member(menu_c, 10, 20);
    fix_spell_day(menu_c, 0, 1, 1);
    menu_c->record[0xce] = 0x80 | 0x03;
    CHECK(queen_add_raw(&menu_game, menu_c, 0xc4, 5, 0, true));
    /* Fix rolls the one cleric 1 slot's 1d8 into the pool, which heals the 10 missing (the pool is that roll): the only
     * draw. The burn would have drawn 1d8 more and taken hit points; neither happens. */
    uint32_t want = menu_game.vm.seed;
    unsigned roll = cok_dice(&want, 1, 8);
    CHECK(fix_run());
    CHECK(menu_game.vm.seed == want && fix_hp(menu_c) == 10 + roll && fix_holds(menu_c, 0xc4));
    CHECK(menu_c->record[0xce] == (0x80 | 0x03));
    menu_close();

    rest_open();
    fix_member(menu_c, 10, 20);
    CHECK(queen_add_raw(&menu_game, menu_c, 0xc4, 5, 0, true));
    menu_game.rest[1] = 5;
    bool interrupted = false;
    CHECK(queen_rest(&menu_game, false, &interrupted, false) && !interrupted);
    CHECK(fix_hp(menu_c) < 10);
    menu_close();
}

/* The druid 2 slot is in the first die with cleric 1 (dice[0]): with the druid's slot alone the pool is its one 1d8,
 * which heals the 20 missing (hit points = the roll). */
static void test_fix_druid_dice(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's druid dice not checked");
        return;
    }
    rest_open();
    fix_member(menu_c, 0, 20);
    fix_spell_day(menu_c, 1, 2, 1);
    uint32_t want = menu_game.vm.seed;
    unsigned roll = cok_dice(&want, 1, 8);
    CHECK(fix_run());
    CHECK(menu_game.vm.seed == want && fix_hp(menu_c) == roll);
    menu_close();
}

/* Remove Curse as the mage has it (0x59): its count is the mage's level 3 (+0x17b). With mage 3 held and no mage 4, the
 * cursed readied item of a member holding Bestow Curse is unreadied (13ef); a mage 4 slot alone would not count it. */
static void test_fix_remove_curse_mage(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's mage Remove Curse not checked");
        return;
    }
    rest_open();
    fix_member(menu_c, 19, 20);
    fix_spell_day(menu_c, 2, 3, 1);
    fix_know_spell(menu_c, 0x59);
    CHECK(queen_add_raw(&menu_game, menu_c, 0x24, 5000, 0xff, true));
    menu_c->item_count = 1;
    menu_c->items[0][0x32] = 1; /* readied */
    menu_c->items[0][0x34] = 1; /* cursed */
    CHECK(fix_run());
    CHECK(menu_c->items[0][0x32] == 0 && fix_holds(menu_c, 0x24));
    menu_c->item_count = 0;
    menu_close();
}

/* The walk's pointer belongs to Fix, not to each member: two drained members with a cleric 7 slot each (RESTORE 2) give
 * the first member a level back and the second none (the walk ends at NEED_STONE, 0). */
static void test_fix_walk_members(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's walk over the members not checked");
        return;
    }
    rest_open();
    cok_character *other = fix_second();
    fix_member(menu_c, 19, 20);
    fix_level(menu_c, 0, 8);
    cok_field_set8_at(R->character, menu_c->record, COK_FIELD_UNDRAINED_LEVEL, 0, 12);
    fix_spell_day(menu_c, 0, 7, 1);
    fix_member(other, 19, 20);
    fix_level(other, 0, 8);
    cok_field_set8_at(R->character, other->record, COK_FIELD_UNDRAINED_LEVEL, 0, 12);
    fix_spell_day(other, 0, 7, 1);
    CHECK(fix_run());
    CHECK(cok_field_u8_at(R->character, menu_c->record, COK_FIELD_CLASS_LEVEL, 0) == 9);
    CHECK(cok_field_u8_at(R->character, other->record, COK_FIELD_CLASS_LEVEL, 0) == 8);
    menu_close();
}

/* The texts Fix said (cok_arena_say's "print" lines), then forgotten. */
static bool fix_said(const char *want)
{
    bool same = strcmp(script.prints, want) == 0;
    if (!same) fprintf(stderr, "said \"%s\", expected \"%s\"\n", script.prints, want);
    script.prints[0] = '\0';
    return same;
}

static void fix_status(cok_character *m, unsigned status)
{
    cok_combat_set_field_word(R, m->record, COK_FIELD_STATUS, (uint16_t)status);
    cok_field_set8(R->character, m->record, COK_FIELD_ACTIVE, status == 0);
}

/* rest_open with CINDER one hit point short (Fix has something to do) and a healer, her clone, who needs nothing. */
static cok_character *fix_open(void)
{
    rest_open();
    script.prints[0] = '\0';
    cok_character *healer = fix_second();
    fix_member(menu_c, 19, 20);
    fix_member(healer, 20, 20);
    menu_game.vm.character = menu_c->record;
    return healer;
}

/* The first rest's time for each kind of slot (2202: 30 minutes a druid 2, 60, 75 and 90 a cleric 4, 5 and 6), and the
 * longest of the members' times, not their sum or the last one. */
static void test_fix_first_times(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's first times not checked");
        return;
    }
    static const struct { unsigned row, level; int ticks; } slots[] = {{1, 2, 6}, {0, 4, 12}, {0, 5, 15}, {0, 6, 18}};
    for (size_t i = 0; i < sizeof slots / sizeof *slots; ++i) {
        cok_character *healer = fix_open();
        fix_spell_day(menu_c, slots[i].row, slots[i].level, 1);
        fix_spell_day(healer, 0, 1, 1);
        CHECK(fix_run() && menu_game.heal_ticks == slots[i].ticks);
        menu_close();
    }
}

/* The estimates and the dice of cleric 5 (27, 3d8 + 3) and cleric 6 (50, 4d8 + 3), known and not known. */
static void test_fix_high_dice(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's high dice not checked");
        return;
    }
    static const struct { unsigned level, spell, estimate, dice; } kinds[] = {{5, 0x47, 27, 3}, {6, 0x24, 50, 4}};
    for (size_t i = 0; i < 4; ++i) {
        bool known = i >= 2;
        rest_open();
        fix_member(menu_c, 0, 255);
        fix_spell_day(menu_c, 0, kinds[i % 2].level, 1);
        if (known) fix_know_spell(menu_c, kinds[i % 2].spell);
        uint32_t want = menu_game.vm.seed;
        unsigned pool = cok_dice(&want, (uint8_t)kinds[i % 2].dice, 8) + 3u + (known ? kinds[i % 2].estimate : 0);
        CHECK(fix_run());
        CHECK(menu_game.vm.seed == want && fix_hp(menu_c) == pool);
        menu_close();
    }
}

/* The second rest's time (239c), each need alone with a slot nobody knows a cure for (nothing in the first pass), two in
 * need of the one slot, and a mind and blindness together (one need, the mind's). A cleric 4 or 6 slot lengthens the first
 * rest too (12 and 18 ticks). A mage 4 slot counts for the curse, a mage 3 one does not. */
static void fix_second_case(uint8_t effect, uint8_t also, bool two, unsigned row, unsigned level, int ticks,
                            const char *said)
{
    cok_character *healer = fix_open();
    CHECK(queen_add_raw(&menu_game, menu_c, effect, 5000, 0xff, true));
    if (also != 0) CHECK(queen_add_raw(&menu_game, menu_c, also, 5000, 0xff, true));
    if (two) {
        cok_character *other = fix_second();
        fix_member(other, 20, 20);
        CHECK(queen_add_raw(&menu_game, other, effect, 5000, 0xff, true));
    }
    fix_spell_day(healer, row, level, 1);
    if (also != 0) fix_spell_day(healer, 0, 3, 1);
    CHECK(fix_run());
    CHECK(menu_game.heal_ticks == ticks && fix_said(said));
    menu_close();
}

static void test_fix_second_times(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's second times not checked");
        return;
    }
    fix_second_case(0x44, 0, false, 0, 6, 18 + 18, "is healed;");
    fix_second_case(0x44, 0, true, 0, 6, 18 + 18, "is healed;");
    fix_second_case(0x44, 0x21, false, 0, 6, 18 + 18, "is healed;");
    fix_second_case(0x37, 0, false, 0, 4, 12 + 12, "is detoxified;");
    fix_second_case(0x37, 0, true, 0, 4, 12 + 12, "is detoxified;");
    fix_second_case(0x21, 0, false, 0, 3, 9, "regains sight;");
    fix_second_case(0x21, 0, true, 0, 3, 9, "regains sight;regains sight;");
    fix_second_case(0x24, 0, false, 0, 3, 9, "is relieved of a curse;");
    fix_second_case(0x24, 0, true, 0, 3, 9, "is relieved of a curse;");
    fix_second_case(0x24, 0, false, 2, 4, 9, "is relieved of a curse;");
    fix_second_case(0x24, 0, false, 2, 3, 0, "");
    /* Two stones and one mage 6 slot: 90 minutes, and the first is flesh. A healer of status 4 counts for nothing. */
    for (unsigned status = 0; status <= 4; status += 4) {
        cok_character *healer = fix_open();
        cok_character *other = fix_second();
        fix_member(other, 20, 20);
        fix_status(menu_c, 7);
        fix_status(other, 7);
        fix_spell_day(healer, 2, 6, 1);
        fix_status(healer, status);
        CHECK(fix_run());
        CHECK(menu_game.heal_ticks == (status == 0 ? 18 : 0));
        CHECK(fix_said(status == 0 ? "is changed back to flesh;" : ""));
        CHECK(cok_field_u8(R->character, menu_c->record, COK_FIELD_ACTIVE) == (status == 0));
        CHECK(cok_combat_field_word(R, other->record, COK_FIELD_STATUS) == 7);
        menu_close();
    }
}

/* Each cure uses its spell up: three in need and one slot a day of a known spell cure one member in each pass, in the
 * party's order, and the third stays. The curse stays held, so the first member has both. */
static void test_fix_used_up(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's spells used up not checked");
        return;
    }
    static const struct { uint8_t effect; unsigned level, spell; const char *said; } cures[] = {
        {0x44, 6, 0x24, "is healed;is healed;"},
        {0x37, 4, 0x43, "is detoxified;is detoxified;"},
        {0x24, 3, 0x2b, "is relieved of a curse;is relieved of a curse;"},
    };
    for (size_t i = 0; i < sizeof cures / sizeof *cures; ++i) {
        cok_character *healer = fix_open();
        cok_character *second = fix_second(), *third = fix_second();
        fix_member(second, 20, 20);
        fix_member(third, 20, 20);
        CHECK(queen_add_raw(&menu_game, menu_c, cures[i].effect, 5000, 0xff, true));
        CHECK(queen_add_raw(&menu_game, second, cures[i].effect, 5000, 0xff, true));
        CHECK(queen_add_raw(&menu_game, third, cures[i].effect, 5000, 0xff, true));
        fix_spell_day(healer, 0, cures[i].level, 1);
        fix_know_spell(healer, cures[i].spell);
        CHECK(fix_run() && fix_said(cures[i].said));
        bool stays = cures[i].effect == 0x24;
        CHECK(fix_holds(menu_c, cures[i].effect) == stays && fix_holds(second, cures[i].effect) == stays);
        CHECK(fix_holds(third, cures[i].effect));
        menu_close();
    }
    /* Two dead, one Raise Dead: the first is raised, and healed after it by the pool (3d8 + 3); the second pass has no
     * Resurrection, so no raise. */
    cok_character *healer = fix_open();
    cok_character *second = fix_second();
    fix_member(menu_c, 0, 40);
    fix_member(second, 0, 40);
    fix_status(menu_c, 6);
    fix_status(second, 6);
    cok_combat_set_field_word(R, menu_c->record, COK_FIELD_RACE, 2);
    cok_combat_set_field_word(R, second->record, COK_FIELD_RACE, 2);
    fix_spell_day(healer, 0, 5, 1);
    fix_know_spell(healer, 0x4b);
    uint32_t want = menu_game.vm.seed;
    unsigned pool = cok_dice(&want, 3, 8) + 3u;
    CHECK(fix_run() && fix_said("has been raised from the dead;"));
    CHECK(fix_hp(menu_c) == 1 + pool && cok_field_u8(R->character, menu_c->record, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_combat_field_word(R, second->record, COK_FIELD_STATUS) == 6);
    menu_close();
    /* Nobody knows a cure, one cleric 7 slot: resurrected in the second pass. A race below 0 (a signed word) is not. */
    for (unsigned k = 0; k < 2; ++k) {
        healer = fix_open();
        fix_member(menu_c, 0, 40);
        fix_status(menu_c, 6);
        cok_combat_set_field_word(R, menu_c->record, COK_FIELD_RACE, k == 0 ? 2 : 0xffff);
        fix_spell_day(healer, 0, 7, 1);
        CHECK(fix_run() && fix_said(k == 0 ? "has been resurrected;" : ""));
        CHECK(fix_hp(menu_c) == (k == 0 ? 1 : 0) && fix_con(menu_c) == 14);
        menu_close();
    }
}

/* What each cure leaves: detoxified takes 0x16 and 0x0f too (0x0f's end would add 0x1a without the curing flag), makes
 * the member active and keeps hit points above 0 (a holder of 0xd7 is not healed after it); Heal recomputes the
 * intelligence and the wisdom from their bases; Remove Curse says its own texts first. */
static void test_fix_cure_ends(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's cures' ends not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    for (unsigned k = 0; k < 2; ++k) {
        cok_character *healer = fix_open();
        fix_member(menu_c, 7, 20);
        fix_status(menu_c, 4);
        CHECK(queen_add_raw(&menu_game, menu_c, 0xd7, 5000, 0, false));
        CHECK(queen_add_raw(&menu_game, menu_c, 0x37, 5000, 0xff, true));
        if (k == 1) CHECK(queen_add_raw(&menu_game, menu_c, 0x16, 5000, 0xff, true));
        CHECK(queen_add_raw(&menu_game, menu_c, 0x0f, 5000, 0xff, true));
        fix_spell_day(healer, 0, 4, 1);
        fix_know_spell(healer, 0x43);
        CHECK(fix_run() && fix_said("is detoxified;"));
        CHECK(!fix_holds(menu_c, 0x37) && !fix_holds(menu_c, 0x16) && !fix_holds(menu_c, 0x0f));
        CHECK(!fix_holds(menu_c, 0x1a));
        CHECK(fix_hp(menu_c) == 7 && cok_field_u8(L, menu_c->record, COK_FIELD_ACTIVE) == 1);
        CHECK(cok_combat_field_word(R, menu_c->record, COK_FIELD_STATUS) == 0);
        menu_close();
    }

    cok_character *healer = fix_open();
    cok_field_set8_at(L, menu_c->record, COK_FIELD_SCORE_BASE, COK_SCORE_INTELLIGENCE, 15);
    cok_field_set8_at(L, menu_c->record, COK_FIELD_SCORE_BASE, COK_SCORE_WISDOM, 16);
    cok_field_set8_at(L, menu_c->record, COK_FIELD_SCORE, COK_SCORE_INTELLIGENCE, 3);
    cok_field_set8_at(L, menu_c->record, COK_FIELD_SCORE, COK_SCORE_WISDOM, 3);
    CHECK(queen_add_raw(&menu_game, menu_c, 0x44, 5000, 8, false));
    fix_spell_day(healer, 0, 6, 1);
    fix_know_spell(healer, 0x24);
    CHECK(fix_run());
    CHECK(cok_field_u8_at(L, menu_c->record, COK_FIELD_SCORE, COK_SCORE_INTELLIGENCE) == 15);
    CHECK(cok_field_u8_at(L, menu_c->record, COK_FIELD_SCORE, COK_SCORE_WISDOM) == 16);
    menu_close();

    /* 13ef before Fix's text, in the first pass only (the drain 0x2b is gone in the second). */
    healer = fix_open();
    CHECK(queen_add_raw(&menu_game, menu_c, 0x24, 5000, 0xff, true));
    CHECK(queen_add_raw(&menu_game, menu_c, 0x2b, 5000, 0xff, false));
    fix_spell_day(healer, 0, 3, 1);
    fix_know_spell(healer, 0x2b);
    CHECK(fix_run() && fix_said("is Cured;is un-cursed;is relieved of a curse;is relieved of a curse;"));
    CHECK(!fix_holds(menu_c, 0x2b));
    menu_close();
}

/* The sight is not given to a member healed in the same pass (2a5a): Heal takes one 0x21, and a member blinded for good
 * more than once holds more (148f:252c takes an older node off only where it has minutes, 2594). Three here: Heal takes
 * one in the first pass, the sight one in the second, and one stays. */
static void test_fix_healed_no_sight(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix's healed and blind not checked");
        return;
    }
    cok_character *healer = fix_open();
    CHECK(queen_add_raw(&menu_game, menu_c, 0x44, 0, 0, false));
    for (unsigned k = 0; k < 3; ++k) CHECK(queen_add_raw(&menu_game, menu_c, 0x21, 0, 0, false));
    fix_spell_day(healer, 0, 6, 1);
    fix_know_spell(healer, 0x24);
    fix_spell_day(healer, 0, 3, 1);
    fix_know_spell(healer, 0x25);
    CHECK(fix_run() && fix_said("is healed;regains sight;"));
    CHECK(fix_holds(menu_c, 0x21));
    menu_close();
}

/* The green fire through Fix's second rest (45 minutes for the healer's blindness, the first rest none): not burnt either, no die,
 * and added again for 10 minutes. The rest's time is put back after it. */
static void test_fix_second_green_fire(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the green fire in Fix's second rest not checked");
        return;
    }
    cok_character *healer = fix_open();
    fix_member(menu_c, 10, 20);
    CHECK(queen_add_raw(&menu_game, menu_c, 0xc4, 5, 0xff, true));
    CHECK(queen_add_raw(&menu_game, healer, 0x21, 5000, 0xff, true));
    fix_spell_day(healer, 0, 3, 1);
    menu_game.rest[1] = 7;
    CHECK(fix_run() && menu_game.heal_ticks == 9 && fix_said("regains sight;"));
    CHECK(fix_hp(menu_c) == 10 && menu_game.rest[1] == 7);
    cok_effect *fire = cok_character_find_effect(menu_c, 0xc4);
    CHECK(fire != NULL && fire->duration == 10);
    menu_close();
}

/* The camp's menu: "f" (Fix) runs the rest (three ticks for one cleric 1 spell's 15 minutes), then Escape leaves it. */
static void test_fix_encamp_key(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Fix from the camp's menu not checked");
        return;
    }
    rest_open();
    fix_member(menu_c, 0, 20);
    fix_spell_day(menu_c, 0, 1, 1);
    static const uint8_t code[] = {0x38, 0, 9, 0x00, 0x00};
    memset(menu_game.vm.code, 0, sizeof menu_game.vm.code);
    memcpy(menu_game.vm.code, code, sizeof code);
    menu_game.vm.vectors[2] = COK_ECL_BASE + 4;
    script.keys = "f\x1b";
    script.at = 0;
    CHECK(cok_ecl_run(&menu_game.vm, COK_ECL_BASE) == COK_ECL_OK);
    CHECK(menu_game.heal_ticks == 3 && menu_game.rest[1] == 0 && !queen_camp_fix_resting());
    script.keys = "";
    menu_close();
}

/* Memorize (7070:0c33 and queen_magic.c's routines): the list's spells (CINDER, a cleric of level 1 with two
 * spells a day of level 1, knowing Cure Light Wounds, id 3, level 1; the scripted keys are the list's). */
static unsigned memo_find(unsigned kind, unsigned level)
{
    for (unsigned id = 1; id <= 0x7e; ++id)
        if (queen_spell_byte(&menu_game, id, 0) == kind && queen_spell_byte(&menu_game, id, 2) == level)
            return id;
    return 0;
}

static void memo_open(void)
{
    menu_open();
    menu_game.vm.mode = 2;
    menu_game.vm.character = menu_c->record;
    static const uint8_t lv[7] = {1, 0, 0, 0, 0, 0, 0};
    spell_stats(9, 9, 0, lv);
    uint8_t *r = menu_c->record;
    memset(r + 0xce, 0, 0x89);
    memset(r + 0x166, 0, 0x24);
    r[0x166 + 1] = 2; /* the cleric's level 1: two a day */
    memset(r + 0x157, 0, 0x0f);
    r[0x157] |= 1 << 2; /* Cure Light Wounds (id 3) known, and no other */
    r[0x18b] = 1;
    r[0x64] = 0;
    r[0x65] = 0;
    r[0x86] = 5;
    cok_ecl_store(&menu_game.vm, 0x2b, 0);
    cok_ecl_store(&menu_game.vm, 0x2c, 0);
}

/* 7070:0328: the limits by int and wis at each edge, and the special count by the deity. */
static void test_memo_left(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Memorize's left count not checked");
        return;
    }
    memo_open();
    uint8_t *r = menu_c->record;
    int left = -1;
    memset(r + 0xce, 0, 0x89);
    memset(r + 0x166, 0, 0x24);
    /* The mage (class 2): int 11 and 12 at level 7 (2 a day), 13 and 14 at level 8, 15 and 16 at level 9. */
    r[0x166 + 9 * 2 + 7] = 2;
    r[0x166 + 9 * 2 + 8] = 2;
    r[0x166 + 9 * 2 + 9] = 2;
    r[0x7b] = 11;
    CHECK(queen_magic_left(&menu_game, menu_c, 7, 2, &left) && left == 0);
    r[0x7b] = 12;
    CHECK(queen_magic_left(&menu_game, menu_c, 7, 2, &left) && left == 2);
    r[0x7b] = 13;
    CHECK(queen_magic_left(&menu_game, menu_c, 8, 2, &left) && left == 0);
    r[0x7b] = 14;
    CHECK(queen_magic_left(&menu_game, menu_c, 8, 2, &left) && left == 2);
    r[0x7b] = 15;
    CHECK(queen_magic_left(&menu_game, menu_c, 9, 2, &left) && left == 0);
    r[0x7b] = 16;
    CHECK(queen_magic_left(&menu_game, menu_c, 9, 2, &left) && left == 2);
    /* The cleric (class 0): wis 16 and 17 at level 7, 17 and 18 at level 8. */
    r[0x166 + 7] = 2;
    r[0x166 + 8] = 2;
    r[0x7d] = 16;
    CHECK(queen_magic_left(&menu_game, menu_c, 7, 0, &left) && left == 0);
    r[0x7d] = 17;
    CHECK(queen_magic_left(&menu_game, menu_c, 7, 0, &left) && left == 2);
    CHECK(queen_magic_left(&menu_game, menu_c, 8, 0, &left) && left == 0);
    r[0x7d] = 18;
    CHECK(queen_magic_left(&menu_game, menu_c, 8, 0, &left) && left == 2);
    /* One memorised spell of level 1 (Cure Light Wounds) takes one off the day's two. */
    r[0x7d] = 9;
    r[0x166 + 1] = 2;
    r[0xce] = 0x83;
    CHECK(queen_magic_left(&menu_game, menu_c, 1, 0, &left) && left == 1);
    memset(r + 0xce, 0, 0x89);
    /* The special (class 3): with a cleric level, deity 3 gives 1, 4 gives 3, 6 gives 0; each memorised
     * 0x39 or 0x3b-0x40 takes one off. */
    r[0xa5] = 1;
    r[0x19b] = 3;
    CHECK(queen_magic_left(&menu_game, menu_c, 0, 3, &left) && left == 1);
    r[0x19b] = 4;
    CHECK(queen_magic_left(&menu_game, menu_c, 0, 3, &left) && left == 3);
    r[0x19b] = 6;
    CHECK(queen_magic_left(&menu_game, menu_c, 0, 3, &left) && left == 0);
    r[0x19b] = 4;
    r[0xce] = 0x39;
    r[0xcf] = 0x3c;
    CHECK(queen_magic_left(&menu_game, menu_c, 0, 3, &left) && left == 1);
    memset(r + 0xce, 0, 0x89);
    /* Without a cleric level the original reads an uninitialised count: a stop. */
    r[0xa5] = 0;
    menu_game.vm.status = COK_ECL_OK;
    CHECK(!queen_magic_left(&menu_game, menu_c, 0, 3, &left) && menu_game.vm.status != COK_ECL_OK);
    menu_game.vm.status = COK_ECL_OK;
    menu_close();
}

/* 7070:0b64: the sort of the memorised bytes, the zeros last, and equal ids in the order the swaps leave. */
static void test_memo_sort(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Memorize's sort not checked");
        return;
    }
    memo_open();
    uint8_t *b = menu_c->record + 0xce;
    memset(b, 0, 0x89);
    b[0] = 0x03; b[2] = 0x01;
    queen_magic_sort(&menu_game, menu_c);
    CHECK(b[0] == 0x01 && b[1] == 0x03 && b[2] == 0);
    memset(b, 0, 0x89);
    b[0] = 0x05; b[1] = 0x81; b[2] = 0x02;
    queen_magic_sort(&menu_game, menu_c);
    CHECK(b[0] == 0x81 && b[1] == 0x02 && b[2] == 0x05 && b[3] == 0);
    /* Equal ids: with and without the mark, the order stays. */
    memset(b, 0, 0x89);
    b[0] = 0x81; b[1] = 0x01;
    queen_magic_sort(&menu_game, menu_c);
    CHECK(b[0] == 0x81 && b[1] == 0x01);
    memset(b, 0, 0x89);
    b[0] = 0x01; b[1] = 0x81;
    queen_magic_sort(&menu_game, menu_c);
    CHECK(b[0] == 0x01 && b[1] == 0x81);
    /* A full array: the nonzero bytes first, by id, the zeros after. */
    for (unsigned k = 0; k < 0x89; ++k) b[k] = (uint8_t)((((k * 37) % 0x7e) + 1) | ((k % 3 == 0) ? 0x80 : 0));
    for (unsigned k = 0; k < 0x89; k += 5) b[k] = 0;
    queen_magic_sort(&menu_game, menu_c);
    unsigned nz = 0;
    while (nz < 0x89 && b[nz] != 0) ++nz;
    for (unsigned k = nz; k < 0x89; ++k) CHECK(b[k] == 0);
    for (unsigned k = 1; k < nz; ++k) CHECK((b[k - 1] & 0x7f) <= (b[k] & 0x7f));
    menu_close();
}

/* 7070:073b: the mage's bonus by the moon (variable 0x1f9 + order) and what is overspent; the table's rows
 * are shown only where there is something to show. */
static void test_memo_table(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Memorize's table not checked");
        return;
    }
    memo_open();
    uint8_t *r = menu_c->record;
    memset(r + 0xce, 0, 0x89);
    memset(r + 0x166, 0, 0x24);
    r[0xa5] = 0;
    r[0xaa] = 0;
    r[0x19b] = 3;
    int bonus = -1;
    CHECK(!queen_magic_table(&menu_game, menu_c, &bonus) && bonus == 0);
    /* A cleric's day: the table shows; the special row too with a cleric level and deity 3. */
    r[0x166 + 1] = 2;
    CHECK(queen_magic_table(&menu_game, menu_c, &bonus) && bonus == 0);
    r[0x166 + 1] = 0;
    r[0xa5] = 1;
    CHECK(queen_magic_table(&menu_game, menu_c, &bonus) && bonus == 0);
    /* The bonus: a mage (level 3) of order 1 with the moon 1 gives 1, moon 2 gives 2, else 0. */
    r[0xa5] = 0;
    r[0xaa] = 3;
    r[0x19d] = 1;
    cok_ecl_store(&menu_game.vm, 0x1fa, 1);
    CHECK(queen_magic_bonus(&menu_game, menu_c) == 1);
    cok_ecl_store(&menu_game.vm, 0x1fa, 2);
    CHECK(queen_magic_bonus(&menu_game, menu_c) == 2);
    cok_ecl_store(&menu_game.vm, 0x1fa, 0);
    CHECK(queen_magic_bonus(&menu_game, menu_c) == 0);
    /* Overspent (unmeasured in the original): two first-level mage spells memorised, one a day: the
     * bonus is 1 less one, and 0 below. */
    unsigned mage1 = memo_find(2, 1);
    CHECK(mage1 != 0);
    r[0x166 + 9 * 2 + 1] = 1;
    r[0xce] = (uint8_t)mage1;
    r[0xcf] = (uint8_t)mage1;
    cok_ecl_store(&menu_game.vm, 0x1fa, 2);
    CHECK(queen_magic_bonus(&menu_game, menu_c) == 1);
    cok_ecl_store(&menu_game.vm, 0x1fa, 1);
    CHECK(queen_magic_bonus(&menu_game, menu_c) == 0);
    menu_close();
}

/* Memorize with the list's keys: three Cure Light Wounds chosen (the third is ignored, the level used up),
 * the marks sorted, then Keep at "spells OK?" (the marks stay); the same with Exit (all gone, the study hours
 * 0); coming back with marks, "spells OK?" comes first; an inactive member is refused and said so. */
static void test_memo_memorize(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Memorize not checked");
        return;
    }
    uint8_t *r;
    memo_open();
    r = menu_c->record;
    script.keys = "\r\r\rE\r";
    script.at = 0;
    CHECK(queen_magic_memorize(&menu_game) && !menu_game.vm.abort);
    CHECK(r[0xce] == 0x83 && r[0xcf] == 0x83 && r[0xd0] == 0);
    CHECK(script.at == 5);
    CHECK(r[0x86] == 5);
    /* Coming back with marks: "spells OK?" first; Keep. */
    script.keys = "\r";
    script.at = 0;
    CHECK(queen_magic_memorize(&menu_game) && !menu_game.vm.abort);
    CHECK(r[0xce] == 0x83 && r[0xcf] == 0x83 && script.at == 1);
    menu_close();

    /* Coming back with marks, Exit at "spells OK?" drops them: nothing is left to ask after the list. */
    memo_open();
    r = menu_c->record;
    r[0xce] = 0x83;
    r[0x86] = 5;
    script.keys = "EE";
    script.at = 0;
    CHECK(queen_magic_memorize(&menu_game) && !menu_game.vm.abort && script.at == 2);
    CHECK(r[0xce] == 0 && r[0x86] == 0);
    menu_close();

    memo_open();
    r = menu_c->record;
    script.keys = "\r\r\rEE";
    script.at = 0;
    CHECK(queen_magic_memorize(&menu_game) && !menu_game.vm.abort);
    CHECK(r[0xce] == 0 && r[0xcf] == 0 && r[0x86] == 0);
    menu_close();

    /* Marks dropped between learned spells leave a 0 there (01d4 does not sort): the next mark takes
     * that place and is sorted with them, the zeros last. */
    memo_open();
    r = menu_c->record;
    static const uint8_t holed[5] = {0x01, 0x83, 0x05, 0x81, 0x09}, marked[4] = {0x01, 0x83, 0x05, 0x09};
    memcpy(r + 0xce, holed, sizeof holed);
    r[0x166 + 1] = 9;
    script.keys = "E\rE\r";
    script.at = 0;
    CHECK(queen_magic_memorize(&menu_game) && !menu_game.vm.abort && script.at == 4);
    CHECK(memcmp(r + 0xce, marked, sizeof marked) == 0 && r[0xce + 4] == 0);
    menu_close();

    /* The moon's bonus (0dab: 1 here) lets a mage mark a spell of a level with none left, once; not a
     * cleric's spell. */
    memo_open();
    r = menu_c->record;
    unsigned mage = memo_find(2, 1);
    r[0xaa] = 3;
    r[0x19d] = 1;
    r[0x7b] = 18;
    memset(r + 0x166, 0, 0x24);
    cok_ecl_store(&menu_game.vm, 0x1fa, 1);
    script.keys = "\rE";
    script.at = 0;
    CHECK(queen_magic_memorize(&menu_game) && !menu_game.vm.abort && r[0xce] == 0);
    memset(r + 0x157, 0, 0x10);
    r[0x157 + (mage - 1) / 8] = (uint8_t)(1u << ((mage - 1) % 8));
    script.keys = "\r\rE\r";
    script.at = 0;
    CHECK(queen_magic_memorize(&menu_game) && !menu_game.vm.abort);
    CHECK(r[0xce] == (mage | 0x80) && r[0xcf] == 0);
    cok_ecl_store(&menu_game.vm, 0x1fa, 0);
    menu_close();

    /* All 0x89 bytes taken: the original's search runs on into the known spells (0db6): a stop. */
    memo_open();
    r = menu_c->record;
    memset(r + 0xce, 0x0f, 0x89);
    script.keys = "\r";
    script.at = 0;
    CHECK(!queen_magic_memorize(&menu_game) && strstr(menu_game.error, "7070:0db6") != NULL);
    CHECK(r[0xce + 0x88] == 0x0f && r[0x157] == 1 << 2);
    menu_game.vm.status = COK_ECL_OK;
    menu_close();

    /* Variable 2 above 0 (no casting in this area) refuses Cast alone (05bb: kind 1): Memorize runs. */
    memo_open();
    cok_ecl_store(&menu_game.vm, 2, 1);
    script.keys = "\rE\r";
    script.at = 0;
    CHECK(queen_magic_memorize(&menu_game) && !menu_game.vm.abort && menu_c->record[0xce] == 0x83);
    cok_ecl_store(&menu_game.vm, 2, 0);
    menu_close();

    /* An inactive member: refused, said, nothing changed. */
    memo_open();
    r = menu_c->record;
    r[0x18b] = 0;
    script.keys = "";
    script.at = 0;
    script.prints[0] = '\0';
    CHECK(queen_magic_memorize(&menu_game) && r[0xce] == 0);
    CHECK(strstr(script.prints, "is in no condition to memorize spells") != NULL);
    /* Status 1 (active): refused the same way, and "cannot memorize any spells" said after it. */
    memo_open();
    r = menu_c->record;
    r[0x64] = 1;
    script.keys = "";
    script.at = 0;
    script.prints[0] = '\0';
    CHECK(queen_magic_memorize(&menu_game) && r[0xce] == 0);
    CHECK(strstr(script.prints, "is in no condition to memorize spells") != NULL);
    CHECK(strstr(script.prints, "cannot memorize any spells") != NULL);
    menu_close();
}

/* The Magic menu: the bar of Cast, Memorize, Scribe, Display, Rest and Exit (Rest left out with var 0x2b 1
 * and 0x2c 100), Exit leaves it, and Cast is the camp's (7070:0688). */
static void test_memo_menu(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the Magic menu not checked");
        return;
    }
    memo_open();
    bool interrupted = true;
    script.keys = "E";
    script.at = 0;
    CHECK(queen_magic_menu(&menu_game, &interrupted) && !interrupted);
    CHECK(strcmp(script.menu, "Cast Memorize Scribe Display Rest Exit") == 0);
    cok_ecl_store(&menu_game.vm, 0x2b, 1);
    cok_ecl_store(&menu_game.vm, 0x2c, 100);
    script.keys = "E";
    script.at = 0;
    CHECK(queen_magic_menu(&menu_game, &interrupted));
    CHECK(strcmp(script.menu, "Cast Memorize Scribe Display Exit") == 0);
    cok_ecl_store(&menu_game.vm, 0x2b, 0);
    cok_ecl_store(&menu_game.vm, 0x2c, 0);
    /* Rest with time added, an encounter all but certain (0x2c 99): the interrupted rest ends the menu. */
    cok_ecl_store(&menu_game.vm, 0x2b, 1);
    cok_ecl_store(&menu_game.vm, 0x2c, 99);
    script.keys = "RARE";
    script.at = 0;
    interrupted = false;
    CHECK(queen_magic_menu(&menu_game, &interrupted) && interrupted && script.at == 3);
    cok_ecl_store(&menu_game.vm, 0x2b, 0);
    cok_ecl_store(&menu_game.vm, 0x2c, 0);
    /* Cast with nothing memorised says so (46c: 7070:0688), and the menu goes on: Exit leaves it. */
    script.keys = "CE";
    script.at = 0;
    script.prints[0] = '\0';
    CHECK(queen_magic_menu(&menu_game, &interrupted) && !interrupted);
    CHECK(strstr(script.prints, "has no spells memorized") != NULL && menu_game.vm.status == COK_ECL_OK);
    menu_close();
}

/* Part 46c: the cast in camp (7070:0688 as queen_cast_menu, 849a:145b's camp branch and 135e, the last pick the picker
 * keeps, Heal and the touch of 0x50 outside a battle). CINDER is the member (memo_open): cleric level 1, two a day,
 * Cure Light Wounds known, nothing memorised unless a test puts a spell in the byte at +0xce. */
static void campcast_memorise(uint8_t id)
{
    uint8_t *r = menu_c->record;
    memset(r + 0xce, 0, 0x89);
    if (id != 0) r[0xce] = id;
}

static void campcast_clear_said(void)
{
    script.prints[0] = '\0';
    script.all[0] = '\0';
    script.menus = 0;
    script.at = 0;
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    menu_game.error[0] = '\0';
}

/* The list (7070:0688): nothing memorised says "has no spells memorized"; var 2 above 0 refuses first, and an inactive or
 * status-1 member is refused by the condition, with no list and nothing after it; a memorised spell Exit keeps it; Cast
 * casts it at the picker's target (the last pick is set), and after the cast nothing is left. */
static void test_campcast_list(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's cast list not checked");
        return;
    }
    memo_open();
    queen_view_forget_last();
    campcast_clear_said();
    script.keys = "";
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strstr(script.prints, "has no spells memorized") != NULL && script.menus == 0);

    cok_ecl_store(&menu_game.vm, 2, 1);
    campcast_clear_said();
    campcast_memorise(3);
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strstr(script.prints, "cannot cast spells in this area") != NULL);
    CHECK(script.menus == 0 && menu_game.vm.status == COK_ECL_OK);
    /* var 2 comes before the condition: an inactive or status-1 member is said "cannot cast" only. */
    cok_ecl_store(&menu_game.vm, 2, 1);
    menu_c->record[0x18b] = 0;
    campcast_clear_said();
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strstr(script.prints, "cannot cast spells in this area") != NULL &&
          strstr(script.prints, "no condition") == NULL && script.menus == 0);
    menu_c->record[0x18b] = 1;
    menu_c->record[0x64] = 1;
    campcast_clear_said();
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strstr(script.prints, "cannot cast spells in this area") != NULL &&
          strstr(script.prints, "no condition") == NULL && script.menus == 0);
    menu_c->record[0x64] = 0;
    cok_ecl_store(&menu_game.vm, 2, 0);

    menu_c->record[0x18b] = 0;
    campcast_clear_said();
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strstr(script.prints, "is in no condition to cast any spells") != NULL && script.menus == 0);
    menu_c->record[0x18b] = 1;
    menu_c->record[0x64] = 1;
    campcast_clear_said();
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strstr(script.prints, "is in no condition to cast any spells") != NULL && script.menus == 0);
    menu_c->record[0x64] = 0;

    /* Exit at the list keeps the spell: the list's screen again, nothing cast. */
    campcast_clear_said();
    script.keys = "E";
    CHECK(queen_cast_menu(&menu_game));
    CHECK(menu_c->record[0xce] == 3 && menu_game.vm.status == COK_ECL_OK);

    /* Cast at the picker: CLW (the caster's fully healed says so) on CINDER (the picker's Select), the list then has nothing (the spell's mark): "has
     * no spells memorized", and the last pick is CINDER. */
    queen_view_forget_last();
    campcast_clear_said();
    script.keys = "css";
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strstr(script.prints, "is fully healed") != NULL && strstr(script.prints, "has no spells memorized") != NULL);
    CHECK(menu_game.vm.status == COK_ECL_OK && (menu_c->record[0xce] & 0x80) != 0);
    CHECK(queen_view_last() == menu_c);
}

/* The last pick (View's and Trade's, Cast's picker): kept between casts, NULL after Exit at the picker, a new game
 * clears it (queen_view_forget_last), and View sets it (queen_view_start). A spell kept by Exit goes back to the list. */
static void test_campcast_last_pick(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's last pick not checked");
        return;
    }
    memo_open();
    queen_view_forget_last();
    campcast_memorise(3);
    campcast_clear_said();
    bool done = false;
    script.keys = "s";
    CHECK(queen_cast(&menu_game, 3, false, false, &done) && done);
    CHECK(queen_view_last() == menu_c);

    campcast_memorise(3);
    campcast_clear_said();
    script.keys = "e";
    CHECK(queen_cast(&menu_game, 3, false, false, &done) && !done);
    CHECK(queen_view_last() == NULL && menu_c->record[0xce] == 3);
    CHECK(menu_game.vm.status == COK_ECL_OK);

    queen_view_start(menu_c);
    CHECK(queen_view_last() == menu_c);
    queen_view_forget_last();
    CHECK(queen_view_last() == NULL);
}

/* Lose it? (849a:145b's camp refusal): a spell with no word +8 (Burning Hands, 0x09, a battle's spell) is said not
 * castable here under its name, and "Lose it? " asks: No keeps it, Yes forgets it (its byte gets bit 7). */
static void test_campcast_lose(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's refusal not checked");
        return;
    }
    memo_open();
    CHECK(queen_spell_word(&menu_game, 9, 8) == 0);
    campcast_memorise(9);
    campcast_clear_said();
    script.keys = "n";
    bool done = true;
    uint32_t seed = menu_game.vm.seed;
    CHECK(queen_cast(&menu_game, 9, false, true, &done) && !done);
    CHECK(menu_c->record[0xce] == 9 && menu_game.vm.seed == seed && menu_game.vm.status == COK_ECL_OK);

    campcast_memorise(9);
    campcast_clear_said();
    script.keys = "y";
    CHECK(queen_cast(&menu_game, 9, false, true, &done) && !done);
    CHECK(menu_c->record[0xce] == (9 | 0x80) && menu_game.vm.seed == seed);
}

/* The refusal of 05b1 comes first (part 46c's review): "cannot cast spells in this area" (var 2 above 0) is the only text
 * said, for an active member, an inactive one and a status-1 one, from the Magic menu (queen_cast_menu) and from the
 * adventure's Cast command (cok_dark_queen_command_cast_for_test). The command tests the status word first (6fea:0490):
 * a status-1 member gets nothing from it. Nothing follows the text: no list, no menu, no other print (the prints are
 * compared whole). */
static void test_campcast_refusal(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's refusal not checked");
        return;
    }
    memo_open();
    campcast_memorise(3);
    cok_ecl_store(&menu_game.vm, 2, 1);
    script.keys = "";

    campcast_clear_said();
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strcmp(script.prints, "cannot cast spells in this area;") == 0 && script.menus == 0 &&
          menu_game.vm.status == COK_ECL_OK);
    menu_c->record[0x18b] = 0;
    campcast_clear_said();
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strcmp(script.prints, "cannot cast spells in this area;") == 0 && script.menus == 0);
    menu_c->record[0x18b] = 1;
    menu_c->record[0x64] = 1;
    campcast_clear_said();
    CHECK(queen_cast_menu(&menu_game));
    CHECK(strcmp(script.prints, "cannot cast spells in this area;") == 0 && script.menus == 0);
    menu_c->record[0x64] = 0;

    campcast_clear_said();
    CHECK(cok_dark_queen_command_cast_for_test(&menu_game));
    CHECK(strcmp(script.prints, "cannot cast spells in this area;") == 0 && script.menus == 0 &&
          menu_game.vm.status == COK_ECL_OK);
    menu_c->record[0x18b] = 0;
    campcast_clear_said();
    CHECK(cok_dark_queen_command_cast_for_test(&menu_game));
    CHECK(strcmp(script.prints, "cannot cast spells in this area;") == 0 && script.menus == 0);
    menu_c->record[0x18b] = 1;
    /* a status-1 member: the command's status test ends it first, nothing is said or listed */
    menu_c->record[0x64] = 1;
    campcast_clear_said();
    CHECK(cok_dark_queen_command_cast_for_test(&menu_game));
    CHECK(script.prints[0] == '\0' && script.menus == 0 && menu_game.vm.status == COK_ECL_OK);
    menu_c->record[0x64] = 0;
    cok_ecl_store(&menu_game.vm, 2, 0);
}

/* The touch of 0x50 outside a battle has its attacker: a hit and a miss by the seed (the caster's party member is the
 * attacker, the cok_combat_hit roll). */
static void test_campcast_touch(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's touch not checked");
        return;
    }
    memo_open();
    /* Outside a battle the caster is no combatant (combat.count 0): the attacker is her party member. */
    uint8_t combatants = menu_game.combat.count;
    menu_game.combat.count = 0;
    bool hit_seen = false, miss_seen = false;
    for (uint32_t s = 1; s < 400 && !(hit_seen && miss_seen); ++s) {
        cok_character *slot = menu_c;
        bool hit = false;
        menu_game.vm.seed = s * 2654435761u;
        campcast_clear_said();
        menu_game.spell_targets[1] = menu_c;
        menu_game.spell_target_count = 1;
        menu_game.effects.rolls.spell = 0x50;
        CHECK(queen_touch(&menu_game, &slot, &hit) && menu_game.vm.status == COK_ECL_OK);
        if (hit) hit_seen = true;
        else miss_seen = true;
    }
    CHECK(hit_seen && miss_seen);
    menu_game.combat.count = combatants;
    menu_game.effects.rolls.spell = 0;
}

/* A second and a third member after CINDER, for the targets. */
static cok_character *campcast_join(const char *base)
{
    cok_character *m = dqk_member(&menu_game, base);
    CHECK(cok_party_add(&menu_game.party, R, m));
    return m;
}

/* 135e's targets and what 145b leaves, in a party of three with its last member the caster: the picker starts on the caster
 * with no last pick, else on the last pick; one removed since (Drop) gives the first member; a party's spell takes every member; the
 * caster is revealed; an item's cast says no "casts" and keeps the memorised spell; the spell's globals are cleared. */
static void test_campcast_targets(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's targets not checked");
        return;
    }
    memo_open();
    cok_character *second = campcast_join("ROLANDOF"), *third = campcast_join("TIMASALI");
    uint8_t *r = third->record;
    menu_game.vm.character = r;
    memset(r + 0xce, 0, 0x89);
    bool done = false;

    queen_view_forget_last();
    campcast_clear_said();
    script.keys = "s";
    CHECK(queen_cast(&menu_game, 6, false, true, &done) && done && queen_view_last() == third);
    CHECK(cok_character_find_effect(third, 8) != NULL && cok_character_find_effect(menu_c, 8) == NULL);
    queen_view_set_last(second);
    campcast_clear_said();
    CHECK(queen_cast(&menu_game, 6, false, true, &done) && done && cok_character_find_effect(second, 8) != NULL);

    /* Bless takes all three. */
    campcast_clear_said();
    script.keys = "";
    CHECK(queen_cast(&menu_game, 1, false, true, &done) && done);
    for (size_t i = 0; i < 3; ++i) CHECK(cok_character_find_effect(menu_game.party.members[i], 1) != NULL);
    CHECK(menu_game.spell_target_count == 3);
    CHECK(menu_game.effects.rolls.spell == 0 && menu_game.effects.rolls.images == 0);

    /* Detect Magic on oneself: revealed first (0x19 gone), its byte marked, "casts" one draw. From an item: no "casts",
     * so one draw less from the same seed, and the byte kept. */
    CHECK(cok_character_add_effect(third, 0x19, 0, 0, false) != NULL);
    r[0xce] = 5;
    campcast_clear_said();
    menu_game.vm.seed = 0x12345678;
    CHECK(queen_cast(&menu_game, 5, false, true, &done) && done && r[0xce] == (5 | 0x80));
    CHECK(cok_character_find_effect(third, 0x19) == NULL);
    uint32_t said = menu_game.vm.seed;
    r[0xce] = 5;
    menu_game.effects.rolls.item = 1;
    menu_game.vm.seed = 0x12345678;
    CHECK(queen_cast(&menu_game, 5, false, true, &done) && done && r[0xce] == 5);
    CHECK(menu_game.vm.seed != said);
    cok_tp_random(&menu_game.vm.seed, 2);
    CHECK(menu_game.vm.seed == said);
    menu_game.effects.rolls.item = 0;

    /* The last pick dropped from the party (its record freed): the picker starts on the first member. */
    queen_view_set_last(second);
    cok_party_remove(&menu_game.party, 1);
    campcast_clear_said();
    script.keys = "s";
    CHECK(queen_cast(&menu_game, 8, false, true, &done) && done && queen_view_last() == menu_c);

    /* The keys run out at Fire Shield's "Flame type: ": the cast stops there, no list after it. */
    campcast_clear_said();
    script.keys = "";
    CHECK(!queen_cast(&menu_game, 0x55, false, true, &done) && menu_game.vm.abort && menu_game.vm.status == COK_ECL_OK);
    menu_game.vm.abort = false;

    /* The command's status is a word: its high byte too ends it. */
    r[0x65] = 1;
    campcast_clear_said();
    CHECK(cok_dark_queen_command_cast_for_test(&menu_game) && script.menus == 0 && script.prints[0] == '\0');
    r[0x65] = 0;
}

/* The list comes back on the row it was left on: Bless, Cure Light Wounds and Detect Magic, the second cast (Down), then
 * Cast again takes the row's new spell, Detect Magic. */
static void test_campcast_index(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's list's row not checked");
        return;
    }
    memo_open();
    queen_view_forget_last();
    campcast_memorise(1);
    menu_c->record[0xcf] = 3;
    menu_c->record[0xd0] = 5;
    campcast_clear_said();
    script.keys = "~PcsceE";
    CHECK(queen_cast_menu(&menu_game) && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->record[0xce] == 1 && menu_c->record[0xcf] == (3 | 0x80) && menu_c->record[0xd0] == (5 | 0x80));
}

/* 7fd8:1044, Cure Disease (0x27, 0x6a): a held disease is "is Cured" and then "is cured" (no wait: no draw); none held says
 * nothing. */
static void test_campcast_disease(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's Cure Disease not checked");
        return;
    }
    static const uint8_t ids[2] = {0x27, 0x6a};
    for (size_t k = 0; k < 2; ++k) {
        memo_open();
        bool done = false;
        CHECK(cok_character_add_effect(menu_c, 0x22, 500, 8, true) != NULL);
        campcast_clear_said();
        script.keys = "s";
        CHECK(queen_cast(&menu_game, ids[k], false, true, &done) && done);
        CHECK(strcmp(script.prints, "is Cured;is cured;") == 0 && cok_character_find_effect(menu_c, 0x22) == NULL);
        CHECK(menu_game.effects.rolls.curing == 0);
        campcast_clear_said();
        CHECK(queen_cast(&menu_game, ids[k], false, true, &done) && done && script.prints[0] == '\0');
    }
}

/* Every castable id (a word +8 not 0, but 0x5f, 0x61 and 0x63, which have no handler; the kinds 4 and above are the items')
 * cast in camp on CINDER at mode 2, with the picker's Select: no stop, and no camp text of the port's own ("cok_camp_").
 * Every member's spell has a handler (part 46d: the camp's seven that had none). */
static void test_campcast_every_id(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's spells not checked");
        return;
    }
    memo_open();
    unsigned checked = 0;
    for (unsigned id = 1; id <= 0x8c; ++id) {
        if (id == 0x5f || id == 0x61 || id == 0x63) continue;
        if (queen_spell_word(&menu_game, id, 8) == 0) continue;
        if (queen_spell_byte(&menu_game, id, 0) > 3) continue; /* kind 4 and above: no member's, only an item's */
        campcast_memorise(0);
        campcast_clear_said();
        script.keys = id == 0x55 ? "h" : "ssssssssssssssssssss"; /* Fire Shield's Hot; else the picker's Select */
        bool done = false;
        menu_game.vm.seed = 0x12345678;
        bool ok = queen_cast(&menu_game, (uint8_t)id, false, true, &done);
        if (!ok || menu_game.vm.status != COK_ECL_OK) {
            fprintf(stderr, "camp spell 0x%02x: status %d: %s\n", id, (int)menu_game.vm.status,
                    menu_game.error);
        }
        CHECK(ok && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort);
        CHECK(strstr(menu_game.error, "cok_camp_") == NULL && strstr(script.all, "cok_camp_") == NULL &&
              strstr(script.prints, "cok_camp_") == NULL);
        menu_game.vm.abort = false;
        ++checked;
    }
    CHECK(checked > 40);
}

/* The list's kinds: 5 has " *" before each marked spell's name, 1 leaves out a special spell already
 * memorised (marked or not), and the list starts at a given row. */
static void test_memo_list(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the marks' list not checked");
        return;
    }
    memo_open();
    uint8_t *r = menu_c->record;
    r[0xce] = 0x83;
    r[0xcf] = 0x83;
    int index = -1;
    bool nonempty = false;
    script.keys = "E";
    script.at = 0;
    script.rows[0] = '\0';
    CHECK(queen_spell_list(&menu_game, menu_c, 5, 8, &index, &nonempty) == 0 && nonempty);
    CHECK(strcmp(script.rows, "1st Level; *Cure Light Wounds (2);") == 0);
    /* The known spells: a special spell known, not memorised, is listed; memorised (marked or not), it is
     * not. */
    r[0x157 + 7] |= 1; /* id 0x39 */
    memset(r + 0xce, 0, 0x89);
    script.keys = "";
    script.at = 0;
    script.rows[0] = '\0';
    queen_spell_list(&menu_game, menu_c, 1, 0, &index, &nonempty);
    CHECK(strstr(script.rows, "Special;") != NULL);
    r[0xce] = 0xb9; /* 0x39 marked */
    script.keys = "";
    script.at = 0;
    script.rows[0] = '\0';
    queen_spell_list(&menu_game, menu_c, 1, 0, &index, &nonempty);
    CHECK(strstr(script.rows, "Special") == NULL && strstr(script.rows, "1st Level;") != NULL);
    /* A list starts at the row kept: index 1 (Cure Light Wounds) and Return gives it, the index kept. */
    memset(r + 0xce, 0, 0x89);
    r[0x157 + 7] &= (uint8_t)~1;
    index = 1;
    script.keys = "\r";
    script.at = 0;
    CHECK(queen_spell_list(&menu_game, menu_c, 1, 2, &index, &nonempty) == 3 && index == 1);
    menu_close();
}

/* Scribe and Display (part 46b; queen_spells.c's scroll rows, queen_magic.c's 7070:0e63 and 7070:12b6). The
 * scrolls are the member's items; scribe_add makes one (kind, +0x33 flags, the three spell bytes +0x36 to +0x38). */
static size_t scribe_add(uint8_t kind, uint8_t flags, uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x28] = kind;
    item[0x33] = flags;
    item[0x36] = a;
    item[0x37] = b;
    item[0x38] = c;
    size_t at = menu_c->item_count;
    CHECK(cok_character_insert_item(menu_c, at, item));
    return at;
}

static void scribe_clear_items(void)
{
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
}

/* The scroll rows (kinds 3 and 6): by order (0 none; 1 needs +0x33's 0x20; 2 needs 0x10; any other none), the read
 * scrolls (effect 0x10 clears the low bits) and the hidden ones, the cleric's scrolls, the marked bytes (kind 3 lists
 * them with " *"). */
static void test_scribe_rows(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Scribe's rows not checked");
        return;
    }
    memo_open();
    uint8_t *r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 0;
    scribe_add(0x27, 0x20, 0x03, 0, 0);
    CHECK(!queen_spell_listed(&menu_game, menu_c, 3)); /* order 0: no rows */
    r[0x19d] = 1;
    CHECK(queen_spell_listed(&menu_game, menu_c, 3)); /* order 1 with 0x20 */
    CHECK(!queen_spell_listed(&menu_game, menu_c, 6)); /* no mark to scribe */
    scribe_clear_items();
    scribe_add(0x27, 0x10, 0x03, 0, 0); /* order 1 needs 0x20: none */
    CHECK(!queen_spell_listed(&menu_game, menu_c, 3));
    r[0x19d] = 2;
    CHECK(queen_spell_listed(&menu_game, menu_c, 3)); /* order 2 with 0x10 */
    scribe_clear_items();
    r[0x19d] = 3;
    scribe_add(0x27, 0x30, 0x03, 0, 0); /* any other order: none */
    CHECK(!queen_spell_listed(&menu_game, menu_c, 3));
    /* A hidden scroll (bits 0-2 set) shows after Read Magic (effect 0x10), and its bits are cleared for good. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    size_t hidden = scribe_add(0x27, 0x21, 0x03, 0, 0);
    CHECK(!queen_spell_listed(&menu_game, menu_c, 3));
    CHECK(cok_character_add_effect(menu_c, 0x10, 0, 0x10, false) != NULL);
    CHECK(queen_spell_listed(&menu_game, menu_c, 3));
    CHECK((menu_c->items[hidden][0x33] & 0x07) == 0);
    /* A cleric's scroll (slot 0x0c of the item type table) is skipped. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    scribe_add(0x27, 0x20, 0x03, 0, 0);
    uint8_t slot = menu_game.item_types.type[0x27][0];
    menu_game.item_types.type[0x27][0] = 0x0c;
    CHECK(!queen_spell_listed(&menu_game, menu_c, 3));
    menu_game.item_types.type[0x27][0] = slot;
    /* A marked byte is listed by kind 3 with its low bits and " *", and by kind 6 only where marked. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    scribe_add(0x27, 0x20, 0x83, 0, 0);
    int index = -1;
    bool nonempty = false;
    script.keys = "";
    script.at = 0;
    script.rows[0] = '\0';
    queen_spell_list(&menu_game, menu_c, 3, 3, &index, &nonempty);
    CHECK(strcmp(script.rows, "1st Level; *Cure Light Wounds;") == 0);
    CHECK(queen_spell_listed(&menu_game, menu_c, 6));
    scribe_clear_items();
    scribe_add(0x27, 0x20, 0x03, 0, 0);
    CHECK(!queen_spell_listed(&menu_game, menu_c, 6));
    menu_close();
}

/* Scribe (7070:0e63) for TIMASALIN's fixture of memo_open (cleric level 1, two spells a day of level 1, Cure Light
 * Wounds known). Keys: Return takes the row, E is Exit, Return at "scribe these spells? " is Keep. */
static void test_scribe_scribe(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Scribe not checked");
        return;
    }
    uint8_t *r = NULL;
    /* Bless (id 1, level 1) is marked and kept by Keep: the byte 0x81. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    size_t at = scribe_add(0x27, 0x20, 0x01, 0, 0);
    script.keys = "\rE\r";
    script.at = 0;
    CHECK(queen_magic_scribe(&menu_game) && menu_c->items[at][0x36] == 0x81);
    /* Exit at "scribe these spells? " clears the marks. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    at = scribe_add(0x27, 0x20, 0x01, 0, 0);
    script.keys = "\rEE";
    script.at = 0;
    CHECK(queen_magic_scribe(&menu_game) && menu_c->items[at][0x36] == 0x01);
    /* Marks made before (Bless, 0x81): the list "scribe these spells? " comes first; Exit clears them, and the
     * list of the rest then has Bless again, unmarked. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    at = scribe_add(0x27, 0x20, 0x81, 0, 0);
    script.keys = "EE";
    script.at = 0;
    CHECK(queen_magic_scribe(&menu_game) && menu_c->items[at][0x36] == 0x01);
    /* Two Blesses in one scroll: the first is marked; the choice again is "already scribing", once for the scroll;
     * Exit at the list and then at "scribe these spells? " clears the mark. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    at = scribe_add(0x27, 0x20, 0x01, 0x01, 0);
    script.keys = "\r\rEE";
    script.at = 0;
    script.messages[0] = '\0';
    CHECK(queen_magic_scribe(&menu_game));
    CHECK(strstr(script.messages, "You are already scribing that spell;") != NULL);
    CHECK(menu_c->items[at][0x36] == 0x01 && menu_c->items[at][0x37] == 0x01);
    /* A known spell (Cure Light Wounds, id 3) is refused with its message, and nothing is marked. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    at = scribe_add(0x27, 0x20, 0x03, 0, 0);
    script.keys = "\rE";
    script.at = 0;
    script.messages[0] = '\0';
    CHECK(queen_magic_scribe(&menu_game));
    CHECK(strstr(script.messages, "You already know that spell;") != NULL);
    CHECK(menu_c->items[at][0x36] == 0x03);
    /* A spell with no spell a day at its level (a cleric's level 2, with level 1 only) is refused. */
    unsigned level2 = memo_find(0, 2);
    CHECK(level2 != 0);
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    at = scribe_add(0x27, 0x20, (uint8_t)level2, 0, 0);
    script.keys = "\rE";
    script.at = 0;
    script.messages[0] = '\0';
    CHECK(queen_magic_scribe(&menu_game));
    CHECK(strstr(script.messages, "You can not scribe that spell.;") != NULL);
    CHECK(menu_c->items[at][0x36] == (uint8_t)level2);
    /* The mark goes on the first item of any type that holds the number: a ring (type 0x10) before the scroll gets it. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 1;
    size_t ring = scribe_add(0x10, 0x00, 0x01, 0, 0);
    at = scribe_add(0x27, 0x20, 0x01, 0, 0);
    script.keys = "\rEE";
    script.at = 0;
    CHECK(queen_magic_scribe(&menu_game));
    CHECK(menu_c->items[ring][0x36] == 0x81 && menu_c->items[at][0x36] == 0x01);
    /* An order 3 mage: "has no copyable scrolls" (said), with no list key read. */
    memo_open();
    r = menu_c->record;
    scribe_clear_items();
    r[0x19d] = 3;
    scribe_add(0x27, 0x30, 0x01, 0, 0);
    script.keys = "";
    script.at = 0;
    script.prints[0] = '\0';
    CHECK(queen_magic_scribe(&menu_game));
    CHECK(strstr(script.prints, "has no copyable scrolls;") != NULL);
    menu_close();
}

/* A member's Scribe set up: no items, order, the keys. */
static void scribe_begin(uint8_t order, const char *keys)
{
    memo_open();
    scribe_clear_items();
    menu_c->record[0x19d] = order;
    script.keys = keys;
    script.at = 0;
    script.delays = 0;
    script.rows[0] = script.messages[0] = script.prints[0] = '\0';
}

/* The rows' order and what 08cb asks of a spell, the walks of 0e63 and what each way out leaves. */
static void test_scribe_walks(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Scribe's walks not checked");
        return;
    }
    int index = -1;
    bool nonempty = false;
    /* 03e6: the scroll's order, a heading wherever the level differs from the row before, up or down, and the
     * same spell twice is two rows with no count. */
    unsigned level2 = memo_find(0, 2);
    scribe_begin(1, "");
    scribe_add(0x27, 0x20, (uint8_t)level2, 0x03, 0x03);
    queen_spell_list(&menu_game, menu_c, 3, 3, &index, &nonempty);
    CHECK(strncmp(script.rows, "2nd Level;\t", 11) == 0);
    CHECK(strstr(script.rows, ";1st Level;\tCure Light Wounds;\tCure Light Wounds;") != NULL);
    /* The level before the first row counts as 0 (0422): a level 0 spell first has no heading. */
    index = -1;
    scribe_begin(1, "");
    scribe_add(0x27, 0x20, 0x39, 0, 0);
    queen_spell_list(&menu_game, menu_c, 3, 3, &index, &nonempty);
    CHECK(script.rows[0] == '\t');
    /* 0031 with the scroll flag: a mage's spell is no cleric's, but is a thief's above level 10. */
    scribe_begin(1, "");
    scribe_add(0x27, 0x20, (uint8_t)memo_find(2, 1), 0, 0);
    CHECK(!queen_spell_listed(&menu_game, menu_c, 3));
    menu_c->record[0xa5 + 6] = 11;
    CHECK(queen_spell_listed(&menu_game, menu_c, 3));
    menu_c->record[0xa5 + 6] = 0;
    /* 43f7: a 0x28 is read as a 0x27 is (the game's own 0x28s are the cleric's, slot 0x0c, skipped). */
    uint8_t slot = menu_game.item_types.type[0x28][0];
    scribe_begin(1, "");
    scribe_add(0x28, 0x20, 0x01, 0, 0);
    menu_game.item_types.type[0x28][0] = 0x0c;
    CHECK(!queen_spell_listed(&menu_game, menu_c, 3));
    menu_game.item_types.type[0x28][0] = 0x0b;
    CHECK(queen_spell_listed(&menu_game, menu_c, 3));
    menu_game.item_types.type[0x28][0] = slot;
    /* Two of one spell on a scroll: the first alone is marked, and the second time is "already". */
    scribe_begin(1, "\r\rE\r");
    size_t at = scribe_add(0x27, 0x20, 0x01, 0x01, 0);
    CHECK(queen_magic_scribe(&menu_game) && script.at == 4);
    CHECK(strcmp(script.messages, "You are already scribing that spell;") == 0);
    CHECK(menu_c->items[at][0x36] == 0x81 && menu_c->items[at][0x37] == 0x01);
    /* "Already" looks at scrolls alone (0f87): after the ring took the first mark, the scroll takes the second. */
    scribe_begin(1, "\r\rE\r");
    size_t ring = scribe_add(0x10, 0x00, 0x01, 0, 0);
    at = scribe_add(0x27, 0x20, 0x01, 0, 0);
    CHECK(queen_magic_scribe(&menu_game) && script.at == 4 && script.messages[0] == '\0');
    CHECK(menu_c->items[ring][0x36] == 0x81 && menu_c->items[at][0x36] == 0x81);
    /* Marks made before, and Keep: that is all (0ec8), no list and no second question. */
    scribe_begin(1, "\r");
    at = scribe_add(0x27, 0x20, 0x81, 0, 0);
    CHECK(queen_magic_scribe(&menu_game) && script.at == 1 && menu_c->items[at][0x36] == 0x81);
    CHECK(strcmp(script.rows, "1st Level; *Bless;") == 0);
    /* 0218 clears the marks of a 0x28 too. */
    scribe_begin(1, "EE");
    size_t other = scribe_add(0x28, 0x20, 0x83, 0, 0x85);
    at = scribe_add(0x27, 0x20, 0x81, 0, 0);
    CHECK(queen_magic_scribe(&menu_game) && script.at == 2);
    CHECK(menu_c->items[other][0x36] == 0x03 && menu_c->items[other][0x38] == 0x05);
    /* Refused (05b1, kind 3): said with its own words, nothing listed. */
    scribe_begin(1, "");
    scribe_add(0x27, 0x20, 0x01, 0, 0);
    menu_c->record[0x18b] = 0;
    CHECK(queen_magic_scribe(&menu_game) && script.rows[0] == '\0');
    CHECK(strcmp(script.prints, "is in no condition to scribe any scrolls;") == 0);
    /* No rows (order 3): said, with its wait (0f05), and no list. */
    scribe_begin(3, "");
    scribe_add(0x27, 0x30, 0x01, 0, 0);
    CHECK(queen_magic_scribe(&menu_game) && script.rows[0] == '\0' && script.delays > 0);
    CHECK(strcmp(script.prints, "has no copyable scrolls;") == 0);
    /* A bundle: with contents each walk stops at its own cite; an empty one is passed over. */
    static const struct {
        uint8_t count, flags, mark; /* the bundle's count and +0x33; the scroll's spell byte */
        const char *keys, *stop;
    } bundles[] = {
        {0, 0x20, 0x01, "\rE\r", NULL},         {1, 0x20, 0x01, "", "849a:0a4a"},
        {1, 0x00, 0x01, "\r", "7070:0e63"},      {1, 0x00, 0x81, "E", "7070:0218"},
        {1, 0x00, 0x03, "\rE", "7070:0218"}, /* 1229: cleared though nothing is marked */
    };
    for (size_t i = 0; i < sizeof bundles / sizeof *bundles; ++i) {
        scribe_begin(1, bundles[i].keys);
        at = scribe_add(0x49, bundles[i].flags, 0, 0, 0);
        menu_c->items[at][0x35] = bundles[i].count;
        at = scribe_add(0x27, 0x20, bundles[i].mark, 0, 0);
        bool ran = queen_magic_scribe(&menu_game);
        CHECK(ran == (bundles[i].stop == NULL));
        CHECK(script.at == strlen(bundles[i].keys));
        if (bundles[i].stop != NULL) {
            CHECK(menu_game.vm.status == COK_ECL_UNPORTED);
            CHECK(strstr(menu_game.error, bundles[i].stop) != NULL);
            menu_game.vm.status = COK_ECL_OK;
            menu_game.vm.abort = false;
        }
    }
    menu_close();
}

/* Display (7070:12b6): each member's name, its listed effects (" <name>", a nameless one a blank row), " <No Spell
 * Effects>" where none is listed, a blank row; Escape leaves. CINDER has Immune to Fear (0x5c) and a nameless effect
 * (0x20) added here (the fixture's party has CINDER alone). */
static void test_scribe_display(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Display not checked");
        return;
    }
    memo_open();
    CHECK(cok_character_add_effect(menu_c, 0x5c, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(menu_c, 0x20, 0, 0, false) != NULL);
    script.keys = "\x1b";
    script.at = 0;
    script.rows[0] = '\0';
    CHECK(queen_magic_display(&menu_game));
    /* The name (heading), Immune to Fear, the nameless effect's blank row, then the blank row after the member. */
    CHECK(strcmp(script.rows, "'CINDER'; Immune to Fear; ;;") == 0);
    /* A nameless effect alone counts (1583), so nothing is said of none; an effect not listed does not, though
     * the table has a name for it (0x1b, "Befuddled"). Return leaves too. */
    static const struct { uint8_t id; const char *rows; } alone[] = {
        {0x3e, "'CINDER'; ;;"}, {0x1b, "'CINDER'; <No Spell Effects>;;"},
    };
    for (size_t i = 0; i < sizeof alone / sizeof *alone; ++i) {
        memo_open();
        CHECK(cok_character_add_effect(menu_c, alone[i].id, 0, 0, false) != NULL);
        script.keys = "\r";
        script.at = 0;
        script.rows[0] = '\0';
        CHECK(queen_magic_display(&menu_game) && script.at == 1);
        CHECK(strcmp(script.rows, alone[i].rows) == 0);
    }
    menu_close();
}

/* The pixels of the cell at column x, row row. */
static void tails_cell(const cok_adventure *game, int x, int row, uint8_t out[64])
{
    for (size_t y = 0; y < 8; ++y)
        memcpy(out + 8 * y, game->screen.pixels + (8 * (size_t)row + y) * 320 + 8 * (size_t)x, 8);
}

/* 5e22:0065: a member's row drawn again is not cleared first, so hit points that lose a digit leave the old first digit
 * standing until the whole list is drawn (measured: 10 to 9 shows "19"); its name is light cyan only where the call says
 * selected: a poison's point (78e4:0920) and a heal (177e:187a) say so for the selected member, 0xc4's (1396:02ff) never
 * does (measured: the selected member's name goes grey). A list key (5e22:067c) draws the two members' rows the same way. */
static void test_tails_party_row(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the party's rows not checked");
        return;
    }
    static cok_adventure game;
    cok_keyboard keys = {no_keys, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, &hooks));
    const cok_character_layout *L = R->character;
    cok_character *c[2];
    for (unsigned k = 0; k < 2; ++k) {
        c[k] = calloc(1, sizeof *c[k]);
        CHECK(c[k] != NULL && cok_party_add(&game.party, R, c[k]));
        memcpy(c[k]->record + 0x68, "MEMBER", 6);
        cok_field_set8(L, c[k]->record, COK_FIELD_MAX_HIT_POINTS, 50);
        cok_field_set8(L, c[k]->record, COK_FIELD_HIT_POINTS, 10);
        cok_field_set8(L, c[k]->record, COK_FIELD_ACTIVE, 1);
    }
    game.vm.mode = 2;
    game.vm.character = c[0]->record;
    cok_adventure_party(&game);
    CHECK(row_has(&game, 0x11, 0x16, 4, 0x0b) && row_has(&game, 0x11, 0x16, 5, 0x07));
    CHECK(row_has(&game, 0x25, 0x25, 4, 0x0b) && row_has(&game, 0x26, 0x26, 4, 0x0b));
    /* The wasting's point (0x2c): 10 to 9, the tens' digit left, the selected member's name still light cyan. */
    uint8_t zero[64], unit[64];
    tails_cell(&game, 0x26, 4, zero);
    cok_character_add_effect(c[0], 0x2c, 1, 0x05, true);
    queen_camp_timers_on(&game);
    CHECK(queen_pass_time(&game, 1, 1) && cok_field_u8(L, c[0]->record, COK_FIELD_HIT_POINTS) == 9);
    CHECK(row_has(&game, 0x25, 0x25, 4, 0x0b) && row_has(&game, 0x11, 0x16, 4, 0x0b));
    tails_cell(&game, 0x26, 4, unit);
    CHECK(memcmp(zero, unit, sizeof unit) != 0); /* the 9 over the 0 */
    /* Down: both rows, the digit left still; the list drawn whole clears it. */
    queen_member_key(&game, 0x84);
    CHECK(game.vm.character == c[1]->record);
    CHECK(row_has(&game, 0x11, 0x16, 4, 0x07) && !row_has(&game, 0x11, 0x16, 4, 0x0b));
    CHECK(row_has(&game, 0x11, 0x16, 5, 0x0b) && row_has(&game, 0x25, 0x25, 4, 0x0b));
    cok_adventure_party(&game);
    CHECK(!row_has(&game, 0x25, 0x25, 4, 0x0b) && row_has(&game, 0x26, 0x26, 4, 0x0b));
    /* The green fire (0xc4) on the selected member: its name in its own colour. */
    CHECK(cok_effects_remove(&game.effects, c[0], NULL, 0x2c));
    cok_field_set8(L, c[1]->record, COK_FIELD_HIT_POINTS, 40);
    cok_character_add_effect(c[1], 0xc4, 1, 0xff, true);
    queen_camp_timers_on(&game);
    CHECK(queen_pass_time(&game, 1, 1) && cok_field_u8(L, c[1]->record, COK_FIELD_HIT_POINTS) < 40);
    CHECK(row_has(&game, 0x11, 0x16, 5, 0x07) && !row_has(&game, 0x11, 0x16, 5, 0x0b));
    /* A heal on the selected member (177e:187a): light cyan again. */
    CHECK(queen_healed(&game, c[1]) && row_has(&game, 0x11, 0x16, 5, 0x0b));
    /* "Goes Down" is cleared after its wait (148f:2523's 177e:1665). */
    CHECK(queen_cast_damage(&game, c[1], 45, 0, false) && cok_field_u8(L, c[1]->record, COK_FIELD_ACTIVE) == 0);
    CHECK(rest_window_blank(&game, 18, 22));
    cok_adventure_close(&game);
}

/* Part 50a: Use an item (86b8:1274-12ea and 86b8:2175, 849a:2080 kind 2, 849a:1509). The potions' handlers (7fd8:1bf9, 1c9a,
 * 1d57, 1d97, 1e05, 2c6e) are run directly; the Use goes through queen_view_items in camp with the keys U (Use on the first
 * item) and E (Exit). CINDER is the member (menu_open); use_add appends an item (readied as given). Skipped without DQKAssets/. */
static void use_setup(void)
{
    menu_open();
    menu_game.vm.mode = 2;
    menu_game.vm.character = menu_c->record;
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
}

static size_t use_add(uint8_t spell, uint8_t charges, uint8_t count, uint8_t readied)
{
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x28] = 0x40; /* not a scroll (0x27, 0x28, 0x49) */
    item[0x32] = readied;
    item[0x35] = count;
    item[0x36] = charges;
    item[0x37] = spell;
    size_t at = menu_c->item_count;
    CHECK(cok_character_insert_item(menu_c, at, item));
    return at;
}

/* The Items menu in camp (queen_view_items with done NULL) on keys; what was said is cleared first. */
static bool use_run(const char *keys)
{
    campcast_clear_said();
    script.rows[0] = '\0';
    script.messages[0] = '\0';
    script.keys = keys;
    return queen_view_items(&menu_game, menu_c, NULL);
}

/* The potions' handlers run directly on the first target (CINDER): Speed (7fd8:1bf9), Giant Strength (1c9a), Healing (1d57),
 * Youth (1d97). Speed applies 0x27 for 5d4 minutes unless 0x2a is held (cured, nothing else). */
static void test_use_potions(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the items' potions not checked");
        return;
    }
    use_setup();
    const cok_character_layout *L = R->character;
    uint8_t *r = menu_c->record;
    menu_game.spell_targets[1] = menu_c;
    menu_game.spell_target_count = 1;

    forget_effects(menu_c);
    menu_game.effects.rolls.spell = 0x7f;
    campcast_clear_said();
    CHECK(queen_spell_handler(0x7f) != NULL && queen_spell_handler(0x7f)(&menu_game));
    cok_effect *e = cok_character_find_effect(menu_c, 0x27);
    CHECK(e != NULL && e->duration >= 5 && e->duration <= 20 && !e->on_remove);
    CHECK(strstr(script.prints, "is Speedy") != NULL);
    forget_effects(menu_c);
    CHECK(cok_character_add_effect(menu_c, 0x2a, 0, 0, false) != NULL);
    campcast_clear_said();
    CHECK(queen_spell_handler(0x7f)(&menu_game) && cok_character_find_effect(menu_c, 0x2a) == NULL);
    CHECK(cok_character_find_effect(menu_c, 0x27) == NULL && strstr(script.prints, "is Cured") != NULL);

    /* Giant Strength (0x80): a base of 20 is raised: "is stronger", effect 0x71 for 50 to 80 minutes with value 121 (on
     * remove), the strength 21. A base of 21 or 23 (not raised, the original's value never set: 7fd8:1cdd) says nothing,
     * adds the same effect and keeps its strength. */
    forget_effects(menu_c);
    menu_game.effects.rolls.spell = 0x80;
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH, 20);
    campcast_clear_said();
    CHECK(queen_spell_handler(0x80) != NULL && queen_spell_handler(0x80)(&menu_game));
    e = cok_character_find_effect(menu_c, 0x71);
    CHECK(e != NULL && e->duration >= 50 && e->duration <= 80 && e->duration % 10 == 0 && e->value == 121 && e->on_remove);
    CHECK(cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == 21 && strstr(script.prints, "is stronger") != NULL);
    forget_effects(menu_c);
    for (uint8_t base = 21; base <= 23; base += 2) {
        forget_effects(menu_c);
        cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH, base);
        campcast_clear_said();
        CHECK(queen_spell_handler(0x80)(&menu_game) && menu_game.vm.status == COK_ECL_OK);
        e = cok_character_find_effect(menu_c, 0x71);
        CHECK(e != NULL && e->duration >= 50 && e->duration <= 80 && e->value == 121 && e->on_remove);
        CHECK(cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == base && strstr(script.prints, "is stronger") == NULL);
    }
    forget_effects(menu_c);

    /* Healing (0x83): 2d4 + 2 hit points back (4 to 10 more here), and "is Healed" where it heals; at full hit points nothing. */
    menu_game.effects.rolls.spell = 0x83;
    cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, 30);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 10);
    menu_game.vm.seed = 1;
    uint32_t heal_seed = 1; /* 2d4 + 2 from the same seed */
    unsigned want = (unsigned)cok_dice(&heal_seed, 2, 4) + 2;
    campcast_clear_said();
    CHECK(queen_spell_handler(0x83)(&menu_game));
    CHECK(cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == 10 + want && want >= 4 && want <= 10);
    CHECK(strstr(script.prints, "is Healed") != NULL);
    /* At full hit points the hit points stay at the maximum and "is Healed" is still said: 148f:25f7 with flag 0 sets its
     * result on every path that is not guarded or status-blocked (the cap is the only limit), as the disassembly shows. */
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 30);
    campcast_clear_said();
    CHECK(queen_spell_handler(0x83)(&menu_game) && cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == 30);
    CHECK(strstr(script.prints, "is Healed") != NULL);

    /* Youth (0x84): the selected member's age less 1d4 + 1 (the die read from the seed, found below). 19 gives 18 with any die
     * ("is now 18 years old"); 23 with a die of 4 is 18, not below 18, so "becomes younger" at 18. */
    menu_game.effects.rolls.spell = 0x84;
    cok_field_set16(L, r, COK_FIELD_AGE, 19);
    campcast_clear_said();
    CHECK(queen_spell_handler(0x84)(&menu_game) && cok_field_u16(L, r, COK_FIELD_AGE) == 18);
    CHECK(strstr(script.prints, "is now 18 years old") != NULL);
    menu_game.vm.seed = 1;
    while (true) {
        uint32_t probe = menu_game.vm.seed;
        if (cok_dice(&probe, 1, 4) == 4) break;
        ++menu_game.vm.seed;
    }
    cok_field_set16(L, r, COK_FIELD_AGE, 23);
    campcast_clear_said();
    CHECK(queen_spell_handler(0x84)(&menu_game) && cok_field_u16(L, r, COK_FIELD_AGE) == 18);
    CHECK(strstr(script.prints, "becomes younger") != NULL);
    /* The floor is 18, not 17: with a die of 1 (the seed found the same way), 19 less 2 is 17, below 18: 18 and its text. */
    menu_game.vm.seed = 1;
    while (true) {
        uint32_t probe = menu_game.vm.seed;
        if (cok_dice(&probe, 1, 4) == 1) break;
        ++menu_game.vm.seed;
    }
    cok_field_set16(L, r, COK_FIELD_AGE, 19);
    campcast_clear_said();
    CHECK(queen_spell_handler(0x84)(&menu_game) && cok_field_u16(L, r, COK_FIELD_AGE) == 18);
    CHECK(strstr(script.prints, "is now 18 years old") != NULL);
    menu_close();
}

/* The charges (+0x35 count, +0x36 charges) of a potion used on Speed (its spell 0x39 is mapped to 0x7f), the item first in
 * the list: count 2 with 1 charge gives 1 and 1; 1 and 3 give 1 and 2; 1 and 1 remove it; 0 charges keep it for ever. The
 * item after it keeps its place and its readied slot. */
static void test_use_charges(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the items' charges not checked");
        return;
    }
    static const struct { uint8_t count, charges, after_count, after_charges; bool kept; } cases[] = {
        {2, 1, 1, 1, true}, {1, 3, 1, 2, true}, {1, 1, 0, 0, false}, {1, 0, 1, 0, true},
    };
    for (size_t n = 0; n < sizeof cases / sizeof cases[0]; ++n) {
        use_setup();
        use_add(0x39, cases[n].charges, cases[n].count, 1);
        use_add(0x12, 0, 1, 1);
        CHECK(menu_c->item_count == 2);
        CHECK(use_run("UE") && menu_game.vm.status == COK_ECL_OK);
        if (cases[n].kept) {
            CHECK(menu_c->item_count == 2 && menu_c->items[0][0x35] == cases[n].after_count);
            CHECK(menu_c->items[0][0x36] == cases[n].after_charges && menu_c->items[0][0x32] == 1);
        } else {
            CHECK(menu_c->item_count == 1);
        }
        size_t last = menu_c->item_count - 1;
        CHECK(menu_c->items[last][0x37] == 0x12 && menu_c->items[last][0x32] == 1);
        CHECK(strstr(script.messages, "Must be readied") == NULL);
    }
    menu_close();
}

/* The map (86b8:2175's 23a3): item +0x37 0x39 casts Speed (effect 0x27); 0x3b Giant Strength (effect 0x71, value 121). */
static void test_use_map(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the items' spell map not checked");
        return;
    }
    use_setup();
    use_add(0x39, 0, 1, 1);
    CHECK(use_run("UE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(cok_character_find_effect(menu_c, 0x27) != NULL && strstr(script.prints, "uses an item") != NULL);
    use_setup();
    use_add(0x3b, 0, 1, 1);
    CHECK(use_run("UE") && menu_game.vm.status == COK_ECL_OK);
    cok_effect *e = cok_character_find_effect(menu_c, 0x71);
    CHECK(e != NULL && e->value == 121);
    menu_close();
}

/* "Nothing Happens" (0x40 with variable 0x3c set): one draw, rolls.item stays 1, the item kept. With 0x3c 0 the Necklace (0x40
 * mapped to 0x85, combat-only in camp) goes on to its question: Yes uses one charge (2 to 1), its spell does nothing else. */
static void test_use_nothing(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the items' Nothing Happens not checked");
        return;
    }
    use_setup();
    use_add(0x40, 2, 1, 1);
    cok_ecl_store(&menu_game.vm, 0x3c, 1);
    CHECK(use_run("UE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.messages, "Nothing Happens") != NULL && menu_game.effects.rolls.item == 1);
    CHECK(menu_c->item_count == 1 && menu_c->items[0][0x36] == 2);
    cok_ecl_store(&menu_game.vm, 0x3c, 0);
    menu_game.effects.rolls.item = 0;
    CHECK(use_run("UyE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->item_count == 1 && menu_c->items[0][0x36] == 1 && menu_game.effects.rolls.item == 0);
    menu_close();
}

/* Combat-only in camp (the Necklace, 0x85): Yes uses one charge up (1 charge: the item gone); No keeps it (3 charges stay 3). */
static void test_use_combat_only(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the combat-only item not checked");
        return;
    }
    cok_ecl_store(&menu_game.vm, 0x3c, 0);
    use_setup();
    use_add(0x40, 1, 1, 1);
    CHECK(use_run("Uy") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->item_count == 0);
    use_setup();
    use_add(0x40, 3, 1, 1);
    CHECK(use_run("UnE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->item_count == 1 && menu_c->items[0][0x36] == 3);
    CHECK(use_run("UyE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->item_count == 1 && menu_c->items[0][0x36] == 2);
    menu_close();
}

/* Not readied: "Must be readied" (one draw), the item kept. No spell (+0x37 0), or a power worn (+0x38 0x80): nothing at all, no
 * draw and no use. */
static void test_use_refused(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the items' refusals not checked");
        return;
    }
    use_setup();
    use_add(0x39, 1, 1, 0);
    CHECK(use_run("UE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.messages, "Must be readied") != NULL && menu_c->item_count == 1);
    use_setup();
    use_add(0x00, 1, 1, 1);
    CHECK(use_run("UE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(script.messages[0] == '\0' && menu_c->item_count == 1 && menu_c->items[0][0x36] == 1);
    use_setup();
    size_t at = use_add(0x39, 1, 1, 1);
    menu_c->items[at][0x38] = 0x80;
    CHECK(use_run("UE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(script.messages[0] == '\0' && menu_c->item_count == 1 && cok_character_find_effect(menu_c, 0x27) == NULL);
    menu_close();
}

/* A scroll (type 0x27, read: +0x33 0) by a cleric (CINDER: memo_open's cleric 1): Use lists its spells; Cast and Select on the
 * picked member cast Cure Light Wounds, the byte (+0x36) cleared, the count +0x29 one less (0x80 to 0x7f), the scroll kept. */
static void test_use_scroll(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the scroll's Use not checked");
        return;
    }
    memo_open();
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    uint8_t scroll[COK_ITEM_SIZE] = {0};
    scroll[0x28] = 0x27;
    scroll[0x29] = 0x80;
    scroll[0x32] = 1;
    scroll[0x36] = 3; /* Cure Light Wounds */
    CHECK(cok_character_insert_item(menu_c, 0, scroll));
    campcast_clear_said();
    script.keys = "UcsE";
    CHECK(queen_view_items(&menu_game, menu_c, NULL) && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.rows, "Cure Light Wounds") != NULL);
    CHECK(menu_c->item_count == 1 && menu_c->items[0][0x36] == 0 && menu_c->items[0][0x29] == 0x7f);
    menu_close();
}

/* An unread scroll (+0x33 1) lists nothing: no spell is drawn or named. */
static void test_use_scroll_unread(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the unread scroll not checked");
        return;
    }
    memo_open();
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    uint8_t scroll[COK_ITEM_SIZE] = {0};
    scroll[0x28] = 0x27;
    scroll[0x29] = 0x80;
    scroll[0x32] = 1;
    scroll[0x33] = 1;
    scroll[0x36] = 3;
    CHECK(cok_character_insert_item(menu_c, 0, scroll));
    CHECK(use_run("UE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.rows, "Cure Light Wounds") == NULL && menu_c->items[0][0x36] == 3 && menu_c->item_count == 1);
    menu_close();
}

/* "oops!" (a scroll with no mage or cleric level, a thief above 9 reads on d100 of 75 or less): a thief of 11 with a spell of
 * a mage's list (the first spell the thief may read) reads on seed 0x10657 (d100 75) and says "oops!" on 0x710b (76), with the
 * scroll kept and nothing spent. A mage of 1 says nothing. */
static void test_use_scroll_oops(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the scroll's oops not checked");
        return;
    }
    memo_open();
    menu_c->record[0xa5] = 0;
    menu_c->record[0xaa] = 0;
    menu_c->record[0xab] = 11;
    uint8_t spell = 0;
    for (unsigned id = 1; id <= 0x7f && spell == 0; ++id)
        if (queen_spell_usable(&menu_game, menu_c, (uint8_t)id, true) && queen_spell_word(&menu_game, (uint8_t)id, 8) != 0)
            spell = (uint8_t)id; /* castable in camp: word +8 set */
    CHECK(spell != 0);
    /* Word +8 of 2 is the picker ("Cast Spell on whom", Select); 1 casts at once. */
    const char *reads = queen_spell_word(&menu_game, spell, 8) == 2 ? "UcsE" : "UcE";
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    uint8_t scroll[COK_ITEM_SIZE] = {0};
    scroll[0x28] = 0x27;
    scroll[0x29] = 0x80;
    scroll[0x32] = 1;
    scroll[0x36] = spell;
    CHECK(cok_character_insert_item(menu_c, 0, scroll));
    menu_game.vm.seed = 0x710b; /* d100 76: over 75, "oops!" (no picker: the spell is refused before a cast) */
    CHECK(use_run("UcE") && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.prints, "oops!") != NULL && menu_c->items[0][0x36] == spell && menu_c->item_count == 1);
    CHECK(menu_game.effects.rolls.item == 0);
    menu_game.vm.seed = 0x10657; /* d100 75: reads */
    CHECK(use_run(reads) && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.prints, "oops!") == NULL && menu_c->items[0][0x36] == 0 && menu_c->item_count == 1);
    /* A mage of 1 has a mage level, so no "oops!" and no d100 is drawn for it: the spell is read (the byte cleared). */
    menu_c->record[0xaa] = 1;
    menu_c->record[0xab] = 0;
    menu_c->items[0][0x36] = spell;
    menu_c->items[0][0x29] = 0x80;
    menu_game.vm.seed = 0x710b;
    CHECK(use_run(reads) && menu_game.vm.status == COK_ECL_OK);
    CHECK(strstr(script.prints, "oops!") == NULL && menu_c->items[0][0x36] == 0);
    menu_close();
}

/* 86b8:23a3's map, each of its eleven ids: an item with +0x37 used in a battle leaves what queen_cast leaves for the id it is mapped
 * to, after the item's one draw (the pause), from the same seed and with the same keys: RandSeed, the user's record and effects, the
 * foe's hit points and the sounds. No two of the ids leave the same but 0x83 and 0x89 (one routine), so a wrong id shows. */
static uint32_t use_mix(uint32_t h, const void *bytes, size_t n)
{
    const uint8_t *b = bytes;
    for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}

static uint32_t use_outcome(uint8_t spell, bool item)
{
    cok_character *foe = cast_open(true);
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    cok_ecl_store(&menu_game.vm, 0x3c, 0);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_MAX_HIT_POINTS, 200);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_HIT_POINTS, 150);
    cok_field_set8(R->character, foe->record, COK_FIELD_MAX_HIT_POINTS, 200);
    cok_field_set8(R->character, foe->record, COK_FIELD_HIT_POINTS, 200);
    cok_field_set8_at(R->character, menu_c->record, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH, 15);
    use_add(item ? spell : 0x12, 0, 1, 1); /* charges 0: kept, so that the records are the same */
    menu_game.vm.seed = 0x2468;
    /* The foe; Escape ends the youth's picks (0x84 takes up to four). The keys no aim reads are left in the queue. */
    bool four = spell == 0x3f || spell == 0x84;
    cast_keys(item ? (four ? "UNT\x1b" : "UNT") : four ? "NT\x1b" : "NT");
    script.prints[0] = '\0';
    bool done = false;
    if (item) {
        CHECK(queen_view_items(&menu_game, menu_c, &done));
    } else {
        menu_game.effects.rolls.item = 1;
        cok_arena_pause(&menu_game);
        CHECK(queen_cast(&menu_game, spell, false, false, &done));
        menu_game.effects.rolls.item = 0;
        cok_combat_end_turn(menu_c);
        CHECK(queen_sheet_derived(&menu_game, menu_c));
    }
    CHECK(done && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort && menu_c->combat->initiative == 0);
    uint32_t h = use_mix(2166136261u, &menu_game.vm.seed, sizeof menu_game.vm.seed);
    h = use_mix(h, &menu_c->record[0x52], 2);
    h = use_mix(h, &menu_c->record[0x64], 1);
    h = use_mix(h, &menu_c->record[0x198], 2);
    h = use_mix(h, &foe->record[0x198], 2);
    for (const cok_effect *e = menu_c->effects; e != NULL; e = e->next) {
        h = use_mix(h, &e->id, sizeof e->id);
        h = use_mix(h, &e->duration, sizeof e->duration);
    }
    for (const cok_effect *e = foe->effects; e != NULL; e = e->next) h = use_mix(h, &e->id, sizeof e->id);
    return use_mix(h, script.sounds, strlen(script.sounds));
}

static void test_use_map_all(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the items' whole spell map not checked");
        return;
    }
    static const uint8_t map[11][2] = {{0x39, 0x7f}, {0x3b, 0x80}, {0x3c, 0x81}, {0x3d, 0x82}, {0x3e, 0x83}, {0x3f, 0x84},
                                       {0x40, 0x85}, {0x41, 0x86}, {0x5f, 0x87}, {0x61, 0x88}, {0x63, 0x89}};
    uint32_t want[11];
    for (size_t i = 0; i < 11; ++i) {
        want[i] = use_outcome(map[i][1], false);
        for (size_t k = 0; k < i; ++k) CHECK(want[k] != want[i] || (map[k][1] == 0x83 && map[i][1] == 0x89));
    }
    for (size_t i = 0; i < 11; ++i) CHECK(use_outcome(map[i][0], true) == want[i]);
    menu_close();
}

/* A battle's Use, through View (V, I, U: queen_view_combat) on CINDER's one item. */
static void use_battle(uint8_t spell, uint8_t charges, bool scroll)
{
    cast_open(true);
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    cok_ecl_store(&menu_game.vm, 0x12, 1); /* the speed: at 0 the item's pause draws nothing */
    size_t at = use_add(spell, charges, 1, 1);
    if (scroll) {
        uint8_t *item = menu_c->items[at];
        item[0x28] = 0x27;
        item[0x29] = 0x66; /* two spells left */
        item[0x35] = 0;
        item[0x36] = spell;
        item[0x37] = 0;
        item[0x38] = 3;
    }
    cok_field_set8(R->character, menu_c->record, COK_FIELD_ITEM_COUNT, 1);
    CHECK(menu_c->combat->may_use != 0 && menu_c->combat->initiative == 5);
}

static uint32_t use_draws(uint32_t seed, unsigned n)
{
    while (n-- > 0) cok_tp_random(&seed, 1000);
    return seed;
}

/* The ways out of a battle's Use (86b8:2175's tail and 0f41's 16bc and 16db). The aim left by Escape and "Abort Spell" Yes: the charge
 * goes all the same and the turn ends (initiative 0, no menu again): one draw for the item's pause, one for "Spell Aborted". No: the
 * aim again, and where the keys run out there or at the first aim, nothing is used up and the turn is not ended. */
static void test_use_battle_abort(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the battle's Use left at its aim not checked");
        return;
    }
    static const char *const left[] = {"VIU", "VIU\x1b", "VIU\x1bN"};
    for (uint8_t charges = 1; charges <= 2; ++charges) {
        use_battle(0x41, charges, false);
        uint32_t seed = menu_game.vm.seed;
        CHECK(menu_run("VIU\x1bY") && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort);
        CHECK(strstr(script.messages, "Spell Aborted") != NULL && strstr(script.prints, "uses an item") != NULL);
        CHECK(menu_game.vm.seed == use_draws(seed, 2) && menu_c->combat->initiative == 0);
        CHECK(menu_c->item_count == charges - 1u && (charges == 1 || menu_c->items[0][0x36] == 1));
        CHECK(menu_game.effects.rolls.item == 0);
    }
    for (size_t i = 0; i < sizeof left / sizeof left[0]; ++i) {
        use_battle(0x41, 1, false);
        CHECK(menu_run(left[i]) && menu_game.vm.status == COK_ECL_OK && menu_game.vm.abort);
        CHECK(menu_c->item_count == 1 && menu_c->items[0][0x36] == 1 && menu_c->combat->initiative == 5);
    }
    /* The scroll's list with no key: the scroll is kept. */
    use_battle(3, 0, true);
    CHECK(menu_run("VIU") && menu_game.vm.abort && menu_c->items[0][0x36] == 3 && menu_c->combat->initiative == 5);
    /* The last item gone and a readied 0x8c left: the menu ends either way, with done. */
    for (int gaze = 0; gaze < 2; ++gaze) {
        use_battle(0x39, 1, false);
        if (gaze) {
            use_add(0x8c, 0, 1, 1);
            menu_c->items[1][0x38] = 0x80;
        }
        cast_keys("U");
        bool done = false;
        CHECK(queen_view_items(&menu_game, menu_c, &done) && done && !menu_game.vm.abort);
        CHECK(menu_c->item_count == (size_t)gaze && menu_c->combat->initiative == 0);
    }
    menu_close();
}

/* A scroll in a battle. "oops!" (a thief of 11, d100 of 76): the spell is used up all the same and the turn ends, two draws (the d100,
 * the text's wait), no cast. Restoration (0x66, a camp spell: word +0xf 0) is cast, the spell used up and the menu ended, with the
 * initiative kept (2443: 51c2:0c11 is not called). Exit from the list keeps the scroll, and the Items menu goes on. */
static void test_use_battle_scroll(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the battle's scrolls not checked");
        return;
    }
    use_battle(0x0f, 0, true); /* Magic Missile */
    memset(menu_c->record + 0xa5, 0, 7);
    menu_c->record[0xab] = 11;
    menu_c->record[0x7b] = 18;
    menu_game.vm.seed = 0x710b;
    CHECK(menu_run("VIUC") && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort);
    CHECK(strstr(script.prints, "oops!") != NULL && menu_game.vm.seed == use_draws(0x710b, 2));
    CHECK(menu_c->item_count == 1 && menu_c->items[0][0x36] == 0 && menu_c->items[0][0x38] == 3 && menu_c->items[0][0x29] == 0x65);
    CHECK(menu_c->combat->initiative == 0 && menu_game.effects.rolls.item == 0);

    use_battle(0x66, 0, true);
    cok_field_set16(R->character, menu_c->record, COK_FIELD_AGE, 30);
    menu_c->record[0xa5] = 14; /* a cleric who may read a seventh-level spell */
    menu_c->record[0x7d] = 18;
    bool done = false;
    cast_keys("UC");
    CHECK(queen_view_items(&menu_game, menu_c, &done) && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort);
    CHECK(done && menu_c->combat->initiative == 5);
    CHECK(menu_c->items[0][0x36] == 0 && menu_c->items[0][0x38] == 3 && menu_c->items[0][0x29] == 0x65);

    use_battle(3, 0, true);
    done = false;
    cast_keys("UEE");
    CHECK(queen_view_items(&menu_game, menu_c, &done) && !done && script.at == 3 && menu_c->combat->initiative == 5);
    CHECK(menu_c->items[0][0x36] == 3 && menu_c->items[0][0x29] == 0x66 && menu_game.effects.rolls.item == 0);
    menu_close();
}

/* The item used is the one used up, whatever its own cast did to the list (the original holds it by its pointer): Spiritual Hammer
 * (0x1c) appends a hammer, and Dispel Magic (0x2e, as ITEM.DAT's entry 253 has) ending it takes the hammer away from before the scroll. */
static void use_scroll_item(uint8_t kind, uint8_t flags, uint8_t a, uint8_t b, uint8_t c);

static void use_hammer_open(void)
{
    memo_open();
    menu_c->record[0xa5] = 14;
    menu_c->record[0x7d] = 18;
    use_scroll_item(0x27, 0, 0x1c, 0x1c, 0);
}

static void test_use_list_changed(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; an item list changed by its own cast not checked");
        return;
    }
    for (size_t i = 0; i < 12; ++i) { /* several sizes: the grown list may move in memory at any of them */
        use_hammer_open();
        for (size_t k = 0; k < i; ++k) use_add(0x12, 1, 2, 0);
        cok_field_set8(R->character, menu_c->record, COK_FIELD_ITEM_COUNT, (uint8_t)(i + 1));
        CHECK(use_run("UCE") && menu_game.vm.status == COK_ECL_OK && menu_c->item_count == i + 2);
        CHECK(menu_c->items[i + 1][0x2b] == 0x79 && menu_c->items[0][0x29] == 0x64);
        CHECK(menu_c->items[0][0x36] == 0x1c && menu_c->items[0][0x37] == 0 && menu_c->held == 0);
    }
    unsigned ended = 0;
    for (uint32_t seed = 1; seed <= 20; ++seed) {
        use_hammer_open();
        CHECK(use_run("UCE") && menu_c->item_count == 2);
        cok_character_remove_item(menu_c, 0); /* the hammer first, then two scrolls of Dispel Magic */
        for (int k = 0; k < 2; ++k) {
            size_t at = use_add(0x2e, 0x2e, 0, 1);
            uint8_t *item = menu_c->items[at];
            item[0x28] = 0x27;
            item[0x29] = 0x65;
        }
        menu_c->record[0xaa] = 14; /* a mage's spell */
        menu_c->record[0x7b] = 18;
        menu_game.vm.seed = seed * 0x10001;
        CHECK(use_run("~PUCSE") && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort);
        bool gone = menu_c->item_count == 2;
        ended += gone;
        const uint8_t *used = menu_c->items[gone ? 0 : 1], *next = menu_c->items[gone ? 1 : 2];
        CHECK(used[0x37] == 0 && used[0x29] == 0x64 && next[0x37] == 0x2e && next[0x29] == 0x65);
    }
    CHECK(ended > 0);
}

/* The screen at the first delay (the item's pause; with the speed 0 the first is in the cast, its sparkle), and the item taken away then. */
static uint8_t use_shot[320 * 200];
static bool use_shot_taken, use_shot_removes;

static void use_probe(void)
{
    if (use_shot_taken) return;
    use_shot_taken = true;
    memcpy(use_shot, menu_game.screen.pixels, sizeof use_shot);
    if (use_shot_removes) cok_character_remove_item(menu_c, 0);
}

/* 224e: in a battle a member with +0x18c 0 has the arena drawn again before "uses an item"; the computer's (+0x18c 1) has not, so the
 * item list stays under it. The item gone from the list by its own cast is the stop at 86b8:2492 (undefined). */
static void test_use_battle_redraw(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the arena under a battle's Use not checked");
        return;
    }
    for (uint8_t computer = 0; computer < 2; ++computer) {
        use_battle(0x39, 2, false);
        static uint8_t arena[320 * 200];
        CHECK(cok_arena_redraw(&menu_game));
        memcpy(arena, menu_game.screen.pixels, sizeof arena);
        menu_c->record[0x18c] = computer;
        cast_keys("U");
        bool done = false;
        use_shot_taken = use_shot_removes = false;
        delay_probe = use_probe;
        bool ok = queen_view_items(&menu_game, menu_c, &done);
        delay_probe = NULL;
        CHECK(ok && done && use_shot_taken);
        bool same = true;
        for (size_t y = 8; y < 176; ++y) same = same && memcmp(use_shot + y * 320 + 8, arena + y * 320 + 8, 168) == 0;
        CHECK(same == (computer == 0));
    }
    use_battle(0x39, 2, false);
    cok_ecl_store(&menu_game.vm, 0x12, 0);
    use_add(0x12, 0, 1, 1);
    cast_keys("U");
    bool done = false;
    use_shot_taken = false;
    use_shot_removes = true;
    delay_probe = use_probe;
    bool ok = queen_view_items(&menu_game, menu_c, &done);
    delay_probe = NULL;
    use_shot_removes = false;
    CHECK(!ok && menu_game.vm.status == COK_ECL_UNDEFINED && strstr(menu_game.error, "86b8:2492") != NULL);
    CHECK(menu_c->item_count == 1 && menu_c->items[0][0x37] == 0x12 && menu_c->items[0][0x35] == 1);
    menu_close();
}

/* The title row (the name, "Items") at the Items menu's first key and at its last look: 130e has the heading drawn again after a Use,
 * so "Spells on Scroll" does not stay over the items. */
static uint8_t use_title[2][320 * 8];
static size_t use_title_at;

static void use_look(void)
{
    if (script.at == 0) memcpy(use_title[0], menu_game.screen.pixels + 8 * 320, sizeof use_title[0]);
    if (script.at == use_title_at) memcpy(use_title[1], menu_game.screen.pixels + 8 * 320, sizeof use_title[1]);
}

static void use_scroll_item(uint8_t kind, uint8_t flags, uint8_t a, uint8_t b, uint8_t c)
{
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    size_t at = use_add(b, a, 0, 1);
    uint8_t *item = menu_c->items[at];
    item[0x28] = kind;
    item[0x29] = (uint8_t)(0x64 + (a != 0) + (b != 0) + (c != 0) - 1);
    item[0x33] = flags;
    item[0x38] = c;
}

static void test_use_heading(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the heading after a Use not checked");
        return;
    }
    static const struct { uint8_t mode; const char *keys; } cases[] = {{2, "UEE"}, {2, "UCSE"}, {5, "UEE"}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        memo_open();
        if (cases[i].mode == 5) battle_map();
        use_scroll_item(0x27, 0, 3, 3, 0);
        use_title_at = strlen(cases[i].keys) - 1;
        cast_keys(cases[i].keys);
        script.look = use_look;
        bool done = false;
        bool ok = queen_view_items(&menu_game, menu_c, cases[i].mode == 5 ? &done : NULL);
        script.look = NULL;
        CHECK(ok && !done && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort && script.keys[script.at] == '\0');
        CHECK(memcmp(use_title[0], use_title[1], sizeof use_title[0]) == 0);
    }
    menu_close();
}

/* 849a:08cb by scroll 0: a cleric's scroll (0x28) is listed for one scroll, and read by a cleric (+0x33's bits 0 to 2 cleared, the others
 * kept), not by a mage; with Read Magic (0x10) a mage's is read too. Each of the three spells is used up alone, a marked one too, and
 * with the last the scroll goes. An unread one draws nothing and says nothing. */
static void test_use_scroll_spells(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; one scroll's spells not checked");
        return;
    }
    memo_open();
    use_scroll_item(0x28, 0x23, 3, 0, 0);
    CHECK(use_run("UEE") && menu_c->items[0][0x33] == 0x20 && strstr(script.rows, "Cure Light Wounds") != NULL);
    menu_c->record[0xa5] = 0; /* no cleric now: a paladin's level 9 reads the spell, not the scroll */
    menu_c->record[0xa8] = 9;
    use_scroll_item(0x28, 0x23, 3, 0, 0);
    uint32_t seed = menu_game.vm.seed;
    CHECK(use_run("UE") && menu_c->items[0][0x33] == 0x23 && strstr(script.rows, "Cure Light Wounds") == NULL);
    CHECK(menu_game.vm.seed == seed && script.messages[0] == '\0' && script.prints[0] == '\0');
    memo_open();
    CHECK(cok_character_add_effect(menu_c, 0x10, 0, 0, false) != NULL);
    use_scroll_item(0x27, 7, 3, 0, 0);
    CHECK(use_run("UEE") && menu_c->items[0][0x33] == 0 && strstr(script.rows, "Cure Light Wounds") != NULL);

    static const char *const picks[3] = {"UCSE", "U~PCSE", "U~P~PCSE"}; /* Down */
    static const uint8_t spells[3] = {1, 0x83, 5}; /* Bless, Cure Light Wounds marked, Detect Magic: one level, the scroll's order */
    for (size_t i = 0; i < 3; ++i) {
        memo_open();
        use_scroll_item(0x27, 0, spells[0], spells[1], spells[2]);
        CHECK(use_run(i == 1 ? picks[i] : i == 0 ? "UCE" : "U~P~PCE") && menu_game.vm.status == COK_ECL_OK);
        CHECK(strstr(script.rows, "	Bless; *Cure Light Wounds;	Detect Magic;") != NULL);
        for (size_t k = 0; k < 3; ++k) CHECK(menu_c->items[0][0x36 + k] == (k == i ? 0 : spells[k]));
        CHECK(menu_c->items[0][0x29] == 0x65);
    }
    memo_open();
    use_scroll_item(0x27, 0, 0, 3, 0);
    menu_c->record[0xce] = 3; /* the same spell memorised: kept, and "casts" is not said (DS:b7fc 1) */
    CHECK(use_run("UCS") && menu_game.vm.status == COK_ECL_OK && menu_c->item_count == 0);
    CHECK(menu_c->record[0xce] == 3 && strstr(script.prints, "casts") == NULL);
    menu_close();
}

/* What the camp's Use draws and leaves. "Nothing Happens" (one draw) leaves DS:b7fc 1, so the next memorised spell is cast as an
 * item's: not said, and kept. A combat-only item, Yes: the text's and the pause's draws only, no effect. Youth is the selected member's, not the target's. */
static void test_use_slips(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the Use's slips not checked");
        return;
    }
    memo_open();
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    use_add(0x40, 2, 1, 1);
    cok_ecl_store(&menu_game.vm, 0x3c, 1);
    uint32_t seed = menu_game.vm.seed;
    CHECK(use_run("UE") && menu_game.vm.seed == use_draws(seed, 1) && menu_game.effects.rolls.item == 1);
    CHECK(strstr(script.prints, "uses an item") == NULL);
    menu_c->record[0xce] = 3;
    campcast_clear_said();
    script.keys = "S";
    bool done = false;
    CHECK(queen_cast(&menu_game, 3, false, true, &done) && done);
    CHECK(menu_c->record[0xce] == 3 && strstr(script.prints, "casts") == NULL);

    memo_open();
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    use_add(0x41, 2, 1, 1);
    cok_ecl_store(&menu_game.vm, 0x12, 1); /* the speed: at 0 the item's pause draws nothing */
    seed = menu_game.vm.seed;
    uint8_t hp = menu_c->record[0x198];
    CHECK(use_run("UYE") && menu_game.vm.seed == use_draws(seed, 13) && menu_c->record[0x198] == hp); /* 12 letters, the pause */
    CHECK(menu_c->items[0][0x36] == 1);
    menu_c->items[0][0x32] = 0;
    CHECK(use_run("UE") && menu_game.vm.seed == use_draws(seed, 14) && strstr(script.messages, "Must be readied") != NULL);

    cok_character *other = campcast_join("WALKERKE");
    cok_field_set16(R->character, other->record, COK_FIELD_AGE, 60);
    cok_field_set16(R->character, menu_c->record, COK_FIELD_AGE, 50);
    menu_game.spell_targets[1] = other;
    menu_game.spell_target_count = 1;
    CHECK(queen_spell_handler(0x84)(&menu_game));
    unsigned age = cok_field_u16(R->character, menu_c->record, COK_FIELD_AGE);
    CHECK(age >= 45 && age <= 48 && cok_field_u16(R->character, other->record, COK_FIELD_AGE) == 60);
    menu_close();
}

/* Part 50b: the items' powers put on and taken off (86b8:16f7 through 1965's ready and unready, and the levels' put-by 8bcc:0a0b).
 * The member is CINDER (use_setup: menu_c, mode 2 camp), the items are made here with the bytes the routine reads (type, readied,
 * power at +0x38, effect at +0x37). Each is skipped without DQKAssets/. */
static size_t power_add(uint8_t type, uint8_t readied, uint8_t power, uint8_t effect)
{
    /* Free hands and every class may use it (ready's "Your hands are full!" and "Wrong Class" are not the point here). */
    cok_field_set8(R->character, menu_c->record, COK_FIELD_HANDS, 0);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_USABLE_CLASSES, 0xff);
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x28] = type;
    item[0x32] = readied;
    item[0x37] = effect;
    item[0x38] = power;
    size_t at = menu_c->item_count;
    CHECK(cok_character_insert_item(menu_c, at, item));
    return at;
}

/* Power 1 (the mage's fifth-level spells, 86b8:16f7 at 181b): a White mage (order 1, +0x19d 1, table 5) of level 0, 8, 9, 12, 15,
 * 25, 27 and 30 has +0x17d n = 0, 0, 1, 4, 5, 5, 6, 6 for the level-5 spells a day; put on (readying) 2n, put off n. An order 2
 * mage (table 6) of level 25 has 6. Mutants: 2n as n, the clamp (the level past 0x1d), the table's order test turned round. */
static void test_power_mage_levels(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the mage's fifth-level power not checked");
        return;
    }
    use_setup();
    uint8_t *r = menu_c->record;
    static const uint8_t level[8] = {0, 8, 9, 12, 15, 25, 27, 30}, n[8] = {0, 0, 1, 4, 5, 5, 6, 6};
    size_t at = power_add(0x40, 1, 0x81, 0);
    for (size_t i = 0; i < 8; ++i) {
        r[0x19d] = 1;
        r[0xaa] = level[i];
        r[0x17d] = 0xee;
        CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[at]) && menu_c->items[at][0x32] == 0);
        CHECK(r[0x17d] == n[i]);
        menu_c->items[at][0x32] = 0;
        r[0x17d] = 0xee;
        CHECK(queen_item_ready(&menu_game, menu_c, at) && menu_c->items[at][0x32] == 1 && menu_game.vm.status == COK_ECL_OK);
        CHECK(r[0x17d] == (uint8_t)(2 * n[i]));
    }
    r[0x19d] = 2;
    r[0xaa] = 25;
    CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[at]));
    CHECK(r[0x17d] == 6);
    menu_c->items[at][0x32] = 0;
    CHECK(queen_item_ready(&menu_game, menu_c, at) && r[0x17d] == 12);
    menu_c->items[at][0x32] = 0;
    menu_close();
}

/* Power 1 off (86b8:16f7 at 1897): a White mage of level 12 (n 4) with the spells 5b 5c dd 5e 76 77 2e memorised (+0xce, in order):
 * the level-5 kind-2 spells 5b, 5c, 5e, 76 and 77 are counted, the fifth (77) is taken off; dd (marked, bit 7) and 2e (not a level-5
 * spell) stay, and the bytes before the fifth stay in place. */
static void test_power_mage_off(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the mage's fifth-level power's removal not checked");
        return;
    }
    use_setup();
    uint8_t *r = menu_c->record;
    static const uint8_t known[7] = {0x5b, 0x5c, 0xdd, 0x5e, 0x76, 0x77, 0x2e};
    r[0x19d] = 1;
    r[0xaa] = 12;
    memcpy(r + 0xce, known, sizeof known);
    size_t at = power_add(0x40, 1, 0x81, 0);
    CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[at]));
    CHECK(r[0x17d] == 4);
    CHECK(memcmp(r + 0xce, (uint8_t[7]){0x5b, 0x5c, 0xdd, 0x5e, 0x76, 0, 0x2e}, 7) == 0);
    /* The same with a level 15 (n 5): nothing is taken away (the fifth is kept). */
    memcpy(r + 0xce, known, sizeof known);
    r[0xaa] = 15;
    menu_c->items[at][0x32] = 1;
    CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[at]) && r[0x17d] == 5);
    CHECK(memcmp(r + 0xce, known, sizeof known) == 0);
    /* A cleric's spell of the fifth level (47) is not counted, and the last of the 0x89 bytes is. */
    static const uint8_t mixed[5] = {0x47, 0x5b, 0x5c, 0x5e, 0x76};
    memset(r + 0xce, 0, 0x89);
    memcpy(r + 0xce, mixed, sizeof mixed);
    r[0x156] = 0x77;
    r[0xaa] = 12;
    menu_c->items[at][0x32] = 1;
    CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[at]) && r[0x17d] == 4);
    CHECK(memcmp(r + 0xce, mixed, sizeof mixed) == 0 && r[0x156] == 0);
    menu_close();
}

/* Power 3 (ITEM.DAT 202: the strength of 18/100) and power 5 (204: 18 plus the item's kind, here 5: 23): readied, the strength is the
 * item's; put off, it is the base again. The strength base is 18/99 (exceptional). Mutants: the recompute left out on the way off,
 * power 5 read as 18/100. */
static void test_power_strength(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the strength powers not checked");
        return;
    }
    use_setup();
    uint8_t *r = menu_c->record;
    const cok_character_layout *L = R->character;
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH, 18);
    cok_field_set8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, 99);
    size_t gauntlets = power_add(0x40, 0, 0x83, 0), girdle = power_add(0x41, 0, 0x85, 5);
    CHECK(queen_item_ready(&menu_game, menu_c, gauntlets) && menu_c->items[gauntlets][0x32] == 1);
    CHECK(cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == 18 && cok_field_u8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL) == 100);
    CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[gauntlets]));
    CHECK(cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == 18 && cok_field_u8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL) == 99);
    CHECK(queen_item_ready(&menu_game, menu_c, girdle) && cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == 23);
    CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[girdle]));
    CHECK(cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == 18 && cok_field_u8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL) == 99);
    CHECK(menu_game.vm.status == COK_ECL_OK);
    menu_close();
}

/* The powers that do nothing here (2, 4, 6, 7, 8, 10): the record and the effects are the same on and off. Power 9 is the one that is
 * taken off only: readied, nothing; put off, effect 0x17 is removed and nothing else. */
static void test_power_none(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the powers that do nothing not checked");
        return;
    }
    static const uint8_t none[6] = {2, 4, 6, 7, 8, 10};
    for (size_t i = 0; i < 6; ++i) {
        use_setup();
        forget_effects(menu_c);
        size_t at = power_add(0x40, 0, (uint8_t)(0x80 | none[i]), 0x12);
        uint8_t saved[0x19e];
        memcpy(saved, menu_c->record, sizeof saved);
        CHECK(queen_item_ready(&menu_game, menu_c, at) && menu_c->items[at][0x32] == 1);
        CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[at]) && menu_c->items[at][0x32] == 0);
        CHECK(memcmp(saved, menu_c->record, sizeof saved) == 0 && menu_c->effects == NULL && menu_game.vm.status == COK_ECL_OK);
        menu_close();
    }
    use_setup();
    forget_effects(menu_c);
    size_t at = power_add(0x40, 0, 0x89, 0x17);
    CHECK(cok_character_add_effect(menu_c, 0x17, 0, 0xff, true) != NULL);
    CHECK(queen_item_ready(&menu_game, menu_c, at) && menu_c->items[at][0x32] == 1);
    CHECK(cok_character_find_effect(menu_c, 0x17) != NULL); /* readying takes nothing off */
    CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[at]) && cok_character_find_effect(menu_c, 0x17) == NULL);
    menu_close();
}

/* The cursed Eyes (+0x37 0x8c, power 0 with 0x80) readied in the camp: the gaze's cast on readying (queen_cast 0x8c) stones its holder
 * (status 7, hit points 0), with one draw and no arena text (mode 2: the stone, no "Item:"). The member is CINDER. */
static void test_power_camp_gaze(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the cursed Eyes' gaze in the camp not checked");
        return;
    }
    use_setup();
    forget_effects(menu_c);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_HIT_POINTS, 30);
    size_t at = power_add(0x40, 0, 0x80, 0x8c);
    script.rows[0] = '\0';
    campcast_clear_said();
    cok_ecl_store(&menu_game.vm, 0x12, 1); /* the speed: at 0 the pause draws nothing */
    uint32_t seed = menu_game.vm.seed;
    menu_game.vm.character = NULL; /* the holder is put in for the cast and put back after: the selected member is none again */
    CHECK(queen_item_ready(&menu_game, menu_c, at) && menu_game.vm.status == COK_ECL_OK && menu_c->items[at][0x32] == 1);
    CHECK(menu_game.vm.seed == use_draws(seed, 3)); /* as measured in the original: the item's pause, and the cast's two */
    CHECK(menu_game.vm.character == NULL);
    menu_game.vm.character = menu_c->record;
    CHECK(cok_field_s8(R->character, menu_c->record, COK_FIELD_STATUS) == 7 && cok_field_u8(R->character, menu_c->record, COK_FIELD_HIT_POINTS) == 0);
    CHECK(strstr(script.prints, "Item:") == NULL && menu_game.effects.rolls.item == 0);
    /* Taken off, they cast nothing (1746). */
    cok_field_set8(R->character, menu_c->record, COK_FIELD_STATUS, 0);
    seed = menu_game.vm.seed;
    CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[at]) && menu_c->items[at][0x32] == 0);
    CHECK(cok_field_s8(R->character, menu_c->record, COK_FIELD_STATUS) == 0 && menu_game.vm.seed == seed);
    menu_close();
}

/* 86b8:1965's readied branch with the holder named: a cursed item ("It's Cursed!") stays readied; a Girdle of Giant Strength (power 5 at
 * the strength 23) readied gives 23 and put by (Modify's loop, the battle's and the levels') gives the base strength again. Modify
 * (queen_modify, its bar left by Exit) puts the readied Girdle by too. */
static void test_power_put_by(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the put-by of a cursed item and Modify's readied Girdle not checked");
        return;
    }
    use_setup();
    forget_effects(menu_c);
    uint8_t *r = menu_c->record;
    const cok_character_layout *L = R->character;
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH, 18);
    cok_field_set8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, 99);
    size_t cursed = power_add(0x40, 1, 0x80, 0);
    menu_c->items[cursed][0x34] = 1;
    script.messages[0] = '\0';
    CHECK(queen_item_put_by(&menu_game, menu_c, menu_c->items[cursed]) && menu_c->items[cursed][0x32] == 1);
    CHECK(strstr(script.messages, "It's Cursed!") != NULL);
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    size_t girdle = power_add(0x41, 0, 0x85, 5);
    CHECK(queen_item_ready(&menu_game, menu_c, girdle) && cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == 23);
    menu_game.vm.character = r;
    script.keys = "E"; /* Exit (the bar's "Next Previous Add Sub Keep Exit") */
    script.at = 0;
    CHECK(queen_modify(&menu_game, menu_c, false) && menu_game.vm.status == COK_ECL_OK);
    CHECK(menu_c->items[girdle][0x32] == 0 && cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) == 18);
    CHECK(cok_field_u8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL) == 99);
    menu_close();
}

/* The levels' put-by (8bcc:0a0b): a readied ring of a class mask 01 (no class of the member has it: every class level 0) with power 1
 * is put by with the member as its holder: unreadied, +0x17d 0 (the level's count), the marked and level-5 spells gone; the selected
 * member is as it was. Through cok_queen_levels (no game) the same item stops the run with error set. */
static void test_power_levels_put_by(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the levels' put-by of a power not checked");
        return;
    }
    use_setup();
    forget_effects(menu_c);
    uint8_t *r = menu_c->record;
    const cok_character_layout *L = R->character;
    unsigned ring = 0;
    for (unsigned t = 0; t < COK_ITEM_TYPES; ++t)
        if (menu_game.item_types.type[t][0xd] == 0x01) {
            ring = t;
            break;
        }
    CHECK(ring != 0);
    for (unsigned k = 0; k < 7; ++k) cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, k, 0);
    r[0xaa] = 0;
    size_t at = power_add((uint8_t)ring, 1, 0x81, 0);
    uint8_t *ringed = menu_c->items[at];
    uint8_t slot = menu_game.item_types.type[ring][0]; /* worn: the levels read the readied items of the slots */
    CHECK(slot < COK_ITEM_SLOTS);
    menu_c->slots[slot] = (uint8_t)(at + 1);
    r[0x17d] = 9;
    r[0xce] = 0x5b;
    menu_game.vm.character = r;
    CHECK(queen_levels(&menu_game, menu_c) && ringed[0x32] == 0 && r[0x17d] == 0 && r[0xce] == 0);
    CHECK(menu_game.vm.character == r && menu_game.vm.status == COK_ECL_OK);
    /* A cursed one is passed over (8bcc:09f7): still readied, nothing said, its power's work left. */
    ringed[0x32] = ringed[0x34] = 1;
    r[0xce] = 0x5b;
    script.messages[0] = '\0';
    CHECK(queen_levels(&menu_game, menu_c) && ringed[0x32] == 1 && r[0xce] == 0x5b && script.messages[0] == '\0');
    ringed[0x34] = 0;
    /* Through cok_queen_levels, no game: a readied item with a power that the class mask puts by is the stop. */
    ringed[0x32] = 1;
    char error[300] = "";
    CHECK(!cok_queen_levels(menu_c, R, &menu_game.item_types, error, sizeof error));
    CHECK(strstr(error, "power the class cannot use") != NULL);
    menu_close();
}

/* Part 41a: Sell and Id in the Items menu of the shop (queen_view.c's B_SELL and B_ID, queen_shop.c's queen_sell and queen_identify): mode 1
 * with var 0x14 0. The member is CINDER with the items sale_add makes, the first of them the one sold or identified; the pool empty. */
static void sale_setup(void)
{
    menu_open();
    menu_game.vm.mode = 1;
    cok_ecl_store(&menu_game.vm, 0x14, 0);
    menu_game.vm.character = menu_c->record;
    while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 0);
    memset(menu_game.pool.coins, 0, sizeof menu_game.pool.coins);
}

/* An item (type, value, count, readied, unknown bits +0x33) at the end of CINDER's items, weight 1 as its +0x2c word. */
static size_t sale_add(uint8_t type, uint16_t value, uint8_t count, uint8_t readied, uint8_t unknown)
{
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x28] = type;
    item[0x2c] = 1;
    item[0x2e] = (uint8_t)value;
    item[0x2f] = (uint8_t)(value >> 8);
    item[0x32] = readied;
    item[0x33] = unknown;
    item[0x35] = count;
    size_t at = menu_c->item_count;
    CHECK(cok_character_insert_item(menu_c, at, item));
    return at;
}

static uint16_t sale_steel(void)
{
    return cok_field_u16_at(R->character, menu_c->record, COK_FIELD_COINS, 4);
}

/* The weight the member may carry at most (cok_character_allowance + 1500, as 86b8:2fbf). */
static uint16_t sale_cap(void)
{
    int16_t allowance;
    char error[300];
    CHECK(cok_character_allowance(menu_c->record, R, &allowance, error, sizeof error));
    return (uint16_t)((uint16_t)allowance + 0x5dc);
}

/* Sell's prices: the value's half, times the count of a counted item (not a bundle), the word kept; a price 0 is worthless. */
static void test_sell_prices(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the shop's Sell prices not checked");
        return;
    }
    static const struct { uint8_t type, count; uint16_t value; uint16_t steel; } cases[] = {
        {0x40, 1, 7, 3},          /* 7 >> 1 */
        {0x40, 10, 100, 500},     /* 50 times 10 */
        {0x40, 88, 1500, 464},    /* 750 times 88, the word: 66000 - 65536 */
        {0x49, 3, 100, 50},       /* a bundle is not multiplied */
        {0x40, 1, 1, 0},          /* worthless: nothing is given */
        {0x40, 10, 1, 0},         /* worthless, several */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        sale_setup();
        sale_add(cases[i].type, cases[i].value, cases[i].count, 0, 0);
        script.messages[0] = '\0';
        bool ok = use_run("sy");
        CHECK(ok && menu_game.vm.status == COK_ECL_OK);
        CHECK(sale_steel() == cases[i].steel && menu_c->item_count == 0);
    }
    /* No: nothing moves, no draw of the message */
    sale_setup();
    sale_add(0x40, 100, 1, 0, 0);
    CHECK(use_run("sne") && sale_steel() == 0 && menu_c->item_count == 1);
    /* Escape at the question is No */
    sale_setup();
    sale_add(0x40, 100, 1, 0, 0);
    CHECK(use_run("s\x1b" "e") && sale_steel() == 0 && menu_c->item_count == 1);
    /* Sell is not used on a readied item: "Must be unreadied", the item kept */
    sale_setup();
    sale_add(0x40, 100, 1, 1, 0);
    CHECK(use_run("se") && sale_steel() == 0 && menu_c->item_count == 1);
    CHECK(strstr(script.messages, "Must be unreadied") != NULL);
}

/* The overload: the room is the amount that fits (steel and weight), the rest to the pool; the weight counts the item still. */
static void test_sell_overload(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the shop's Sell overload not checked");
        return;
    }
    /* Room for 10 of 250 (value 500): 10 to the member, 240 to the pool */
    sale_setup();
    sale_add(0x40, 500, 1, 0, 0);
    cok_field_set16(R->character, menu_c->record, COK_FIELD_WEIGHT, (uint16_t)(sale_cap() - 10));
    script.messages[0] = '\0';
    CHECK(use_run("sy"));
    CHECK(sale_steel() == 10 && menu_game.pool.coins[4] == 240);
    CHECK(strstr(script.messages, "Money will be put in pool.") != NULL);
    /* No room at all: the whole price to the pool */
    sale_setup();
    sale_add(0x40, 500, 1, 0, 0);
    cok_field_set16(R->character, menu_c->record, COK_FIELD_WEIGHT, sale_cap());
    CHECK(use_run("sy") && sale_steel() == 0 && menu_game.pool.coins[4] == 250);
    /* The weight counts the item still: an item of weight 100 leaves 100 less room than the recomputed weight (cap - 220) would.
     * The weight given is cap - 120 with the item: the room is 120 (steel 120, pool 130), not 220 (steel 220, pool 30). */
    sale_setup();
    size_t at = sale_add(0x40, 500, 1, 0, 0);
    menu_c->items[at][0x2c] = 100;
    cok_field_set16(R->character, menu_c->record, COK_FIELD_WEIGHT, (uint16_t)(sale_cap() - 120));
    CHECK(use_run("sy") && sale_steel() == 120 && menu_game.pool.coins[4] == 130);
}

/* The last item sold ends the menu; Sell is not on the bar when Var 0x14 is 1 (the temple's) and not for an NPC who is able (Id is). */
static void test_sell_last_and_bar(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the shop's Sell's last item and bar not checked");
        return;
    }
    sale_setup();
    sale_add(0x40, 100, 1, 0, 0);
    CHECK(use_run("sy") && menu_c->item_count == 0 && sale_steel() == 50);
    /* Var 0x14 1: no Sell and no Id */
    sale_setup();
    cok_ecl_store(&menu_game.vm, 0x14, 1);
    sale_add(0x40, 100, 1, 0, 0);
    CHECK(use_run("sye") && menu_c->item_count == 1 && sale_steel() == 0);
    /* An NPC who is able: Id but not Sell */
    sale_setup();
    cok_field_set8(R->character, menu_c->record, COK_FIELD_NPC, 0x80);
    sale_add(0x40, 100, 1, 0, 0);
    CHECK(use_run("sye") && menu_c->item_count == 1 && sale_steel() == 0);
    CHECK(strstr(script.all, "Sell") == NULL && strstr(script.all, " Id ") != NULL);
    cok_field_set8(R->character, menu_c->record, COK_FIELD_NPC, 0);
}

/* A marked scroll (a spell to scribe, +0x36-+0x38 0x80): "is it Okay to lose it?" first, No keeps it and asks no more; Yes goes on to the price. */
static void test_sell_marked_scroll(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the shop's Sell of a marked scroll not checked");
        return;
    }
    sale_setup();
    size_t at = sale_add(0x27, 100, 1, 0, 0);
    menu_c->items[at][0x36] = 0x80;
    CHECK(use_run("sne") && menu_c->item_count == 1 && sale_steel() == 0);
    sale_setup();
    at = sale_add(0x27, 100, 1, 0, 0);
    menu_c->items[at][0x36] = 0x80;
    CHECK(use_run("syy") && menu_c->item_count == 0 && sale_steel() == 50);
}

/* Id: 20 steel (the member's, then the pool's), the unknown bits (+0x33 bits 0-2) cleared when set; with none the money is gone all the same. */
static void test_identify_money(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the shop's Id not checked");
        return;
    }
    /* 20 steel: all of it */
    sale_setup();
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 20);
    sale_add(0x40, 100, 1, 0, 0x16);
    CHECK(use_run("iye") && sale_steel() == 0 && menu_c->items[0][0x33] == 0x10);
    /* 19 and 1 in the pool: both 0 */
    sale_setup();
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 19);
    menu_game.pool.coins[4] = 1;
    sale_add(0x40, 100, 1, 0, 0x16);
    CHECK(use_run("iye") && sale_steel() == 0 && menu_game.pool.coins[4] == 0 && menu_c->items[0][0x33] == 0x10);
    /* 19 and an empty pool: refused, the money and the byte kept */
    sale_setup();
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 19);
    sale_add(0x40, 100, 1, 0, 0x16);
    CHECK(use_run("iye") && sale_steel() == 19 && menu_c->items[0][0x33] == 0x16);
    CHECK(strstr(script.messages, "Not Enough Money") != NULL);
    /* Nothing new (the bits clear): 20 taken, the byte kept */
    sale_setup();
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 20);
    sale_add(0x40, 100, 1, 0, 0x10);
    CHECK(use_run("iye") && sale_steel() == 0 && menu_c->items[0][0x33] == 0x10);
    /* A readied item is identified too */
    sale_setup();
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 20);
    sale_add(0x40, 100, 1, 1, 0x16);
    CHECK(use_run("iye") && sale_steel() == 0 && menu_c->items[0][0x33] == 0x10);
    /* No: nothing moves */
    sale_setup();
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 20);
    sale_add(0x40, 100, 1, 0, 0x16);
    CHECK(use_run("ine") && sale_steel() == 20 && menu_c->items[0][0x33] == 0x16);
    /* A bundle: "Fool!", nothing taken */
    sale_setup();
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 20);
    sale_add(0x49, 3, 3, 0, 0x16);
    CHECK(use_run("ie") && sale_steel() == 20 && menu_c->items[0][0x33] == 0x16);
}

/* Part 41a's texts: whether the text shown now is s as the shop says it (1a62:0311 in cells 1-38 by 21-22, colour 0x0b) and whether
 * the bar's prompt is prompt: drawn again over the screen, nothing changes left of x_end (the prompt's: the first button's edge). The screen and the cursor are put back. */
static const char *sale_text, *sale_prompt;
static int sale_text_seen, sale_prompt_seen;
static bool sale_same(void (*drawn)(void), int x_end)
{
    static uint8_t before[320 * 200];
    memcpy(before, menu_game.screen.pixels, sizeof before);
    cok_text_cursor cursor = menu_game.vm.cursor;
    drawn();
    bool same = true;
    for (int y = 0; y < 200; ++y)
        if (memcmp(before + y * 320, menu_game.screen.pixels + y * 320, (size_t)x_end) != 0) same = false;
    memcpy(menu_game.screen.pixels, before, sizeof before);
    menu_game.vm.cursor = cursor;
    return same;
}

static void sale_draw_text(void)
{
    queen_print_window(&menu_game, sale_text, 1, 0x15, 0x26, 0x16, 0x0b, true);
}

static void sale_draw_prompt(void)
{
    queen_prompt_box(&menu_game, 0, sale_prompt, 0, 7);
}

static void sale_look(void)
{
    if (sale_text != NULL && sale_same(sale_draw_text, 320)) ++sale_text_seen;
    if (sale_prompt != NULL && sale_same(sale_draw_prompt, 8 * ((int)strlen(sale_prompt) + 1) - 4)) ++sale_prompt_seen;
}

/* The Items menu on keys, looking for text and prompt at each key read, or at each wait where at_wait. */
static bool sale_run(const char *keys, const char *text, const char *prompt, bool at_wait)
{
    sale_text = text;
    sale_prompt = prompt;
    sale_text_seen = sale_prompt_seen = 0;
    if (at_wait) delay_probe = sale_look;
    else script.look = sale_look;
    bool ok = use_run(keys);
    delay_probe = NULL;
    script.look = NULL;
    return ok;
}

/* The speed 4 (at 0 Id's wait is none and draws nothing), the text printed at once (arena_tiles clears its delay, as PRINT does
 * before a shop). */
static void sale_speed(void)
{
    cok_ecl_store(&menu_game.vm, 0x12, 4);
    CHECK(cok_adventure_drawing(&menu_game)->arena_tiles(&menu_game, false, 4));
}

/* seed after n waits of the speed (each one draw). */
static uint32_t sale_draws(uint32_t seed, int n)
{
    while (n-- > 0) cok_tp_random(&seed, 1000);
    return seed;
}

/* Sell's five offers and three messages (771f:0c48-0dd8): the text, the question and the message by the price, the count and the
 * bundle; one draw. The item between two others goes, and they stay in their order. */
static void test_sell_texts(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the shop's Sell texts not checked");
        return;
    }
    static const struct { uint8_t type, count; uint16_t value; const char *text, *prompt, *message; } cases[] = {
        {0x40, 1, 7, "I'll give you 3 steel pieces for your %s", "Will you sell it? ", "Sold!;"},
        {0x40, 2, 100, "I'll give you 100 steel pieces for your %s", "Will you sell them? ", "Sold!;"},
        {0x49, 3, 100, "I'll give you 50 steel pieces for your %s", "Will you sell it? ", "Sold!;"},
        {0x40, 1, 1, "Your %s is worthless to me.", "Shall I dispose of it for you? ", "I will give it to one of my sons.;"},
        {0x40, 2, 1, "Your %s are worthless.", "Would you like to discard them? ", "Very well.\tI'll take them.;"},
        {0x49, 2, 0, "Your %s are worthless.", "Would you like to discard them? ", "Very well.\tI'll take them.;"},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        sale_setup();
        sale_add(0x41, 11, 1, 0, 0);
        size_t at = sale_add(cases[i].type, cases[i].value, cases[i].count, 0, 0);
        sale_add(0x42, 13, 1, 0, 0);
        menu_c->items[at][0x2b] = 0x35; /* a word in its name */
        char name[96], text[200];
        queen_item_name(&menu_game.party, menu_c->items[at], false, name, sizeof name);
        CHECK(name[0] != '\0' && name[strlen(name) - 1] == ' ');
        snprintf(text, sizeof text, cases[i].text, name);
        uint32_t seed = menu_game.vm.seed;
        CHECK(sale_run("~Psye", text, cases[i].prompt, false));
        CHECK(sale_text_seen == 1 && sale_prompt_seen == 1);
        CHECK(strcmp(script.messages, cases[i].message) == 0 && menu_game.vm.seed == sale_draws(seed, 1));
        CHECK(menu_c->item_count == 2 && menu_c->items[0][0x28] == 0x41 && menu_c->items[1][0x28] == 0x42);
    }
    /* No: no draw. Overloaded: its own text (with the tab), the second draw. */
    sale_setup();
    sale_add(0x40, 100, 1, 0, 0);
    uint32_t seed = menu_game.vm.seed;
    CHECK(use_run("sne") && menu_game.vm.seed == seed && script.messages[0] == '\0');
    sale_setup();
    sale_add(0x40, 100, 1, 0, 0);
    cok_field_set16(R->character, menu_c->record, COK_FIELD_WEIGHT, sale_cap());
    seed = menu_game.vm.seed;
    CHECK(use_run("sy") && menu_game.vm.seed == sale_draws(seed, 2));
    CHECK(strcmp(script.messages, "Sold!;Overloaded.\tMoney will be put in pool.;") == 0);
}

/* Id's texts: the offer, and at its wait what was found (771f:0f93-1034): the unknown bits set, the new name; none, "nothing new".
 * One draw, two where the money is refused. */
static void test_identify_texts(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the shop's Id texts not checked");
        return;
    }
    for (int known = 0; known <= 1; ++known) {
        char before[96], after[96], offer[200], found[200], other[200];
        for (int pass = 0; pass < 3; ++pass) {
            sale_setup();
            sale_speed();
            cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 20);
            size_t at = sale_add(0x2f, 250, 1, 0, known != 0 ? 0x10 : 0x16);
            uint8_t *item = menu_c->items[at];
            item[0x29] = 0x5c; /* a potion of Speed's words */
            item[0x2a] = 0x5a;
            item[0x2b] = 0x35;
            queen_item_name(&menu_game.party, item, false, before, sizeof before);
            uint8_t copy[COK_ITEM_SIZE];
            memcpy(copy, item, sizeof copy);
            copy[0x33] &= 0xf8;
            queen_item_name(&menu_game.party, copy, false, after, sizeof after);
            CHECK((strcmp(before, after) == 0) == (known != 0));
            snprintf(offer, sizeof offer, "For 20 steel pieces I'll identify your %s", before);
            snprintf(found, sizeof found, known != 0 ? "I can't tell anything new about your %s"
                                                     : "It looks like some sort of %s", after);
            snprintf(other, sizeof other, known != 0 ? "It looks like some sort of %s"
                                                     : "I can't tell anything new about your %s", after);
            uint32_t seed = menu_game.vm.seed;
            if (pass == 0) {
                CHECK(sale_run("iye", offer, "Is It a Deal? ", false));
                CHECK(sale_text_seen == 1 && sale_prompt_seen == 1);
            } else {
                CHECK(sale_run("iye", pass == 1 ? found : other, NULL, true));
                CHECK((sale_text_seen > 0) == (pass == 1));
            }
            CHECK(menu_game.vm.seed == sale_draws(seed, 1) && sale_steel() == 0);
        }
    }
    sale_setup();
    sale_speed();
    sale_add(0x40, 100, 1, 0, 0x16);
    uint32_t seed = menu_game.vm.seed;
    CHECK(use_run("iye") && menu_game.vm.seed == sale_draws(seed, 2));
    CHECK(strcmp(script.messages, "Not Enough Money;") == 0);
}

/* The sheet's coins and encumbrance and the coins' list (86b8:060f, 076a, 2cf3: 2093:01c3, "%d") are signed words: 32767 is itself,
 * 63000 is -2536 (dqk_stock's sell). Drawn again over the screen, the text changes nothing. */
static int sheet_x, sheet_y;
static unsigned sheet_fg;
static const char *sheet_text;
static void sheet_draw(void)
{
    queen_say(&menu_game, sheet_x, sheet_y, sheet_text, sheet_fg);
}

static bool sheet_reads(int x, int y, const char *text)
{
    sheet_x = x;
    sheet_y = y;
    sheet_text = text;
    sheet_fg = 7;
    return sale_same(sheet_draw, 320);
}

/* The mages' spells to learn (part 48a, 849a:2080's kind 4 and mode 4, queen_spells.c's memo_rows): the list of a member
 * with no class level, wisdom and intelligence 3 (nothing of those is tested): the order's list (2 for order 1, else 3),
 * the levels with a spell a day in list 2 (level bits), the spells not known. */
static void learn_member(uint8_t order, unsigned level_bits)
{
    memo_open();
    uint8_t *r = menu_c->record;
    static const uint8_t none[7] = {0};
    spell_stats(3, 3, 0, none);
    r[0x19d] = order;
    memset(r + 0x166, 0, 0x24);
    for (unsigned l = 1; l <= 9; ++l)
        if ((level_bits >> (l - 1)) & 1) r[0x166 + 2 * 9 + l] = 1;
    memset(r + 0x157, 0, 0x10);
}

/* The learn list with keys: its result, index and nonempty, the rows logged (script.rows) and the bar (script.menu). */
static int learn_keys(const char *keys, int *index, bool *nonempty)
{
    script.keys = keys;
    script.at = 0;
    script.menus = 0;
    script.rows[0] = '\0';
    script.menu[0] = '\0';
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    return queen_spell_list(&menu_game, menu_c, QUEEN_LIST_TO_CHOOSE, QUEEN_MODE_LEARN, index, nonempty);
}

/* Whether the bar is "Choose Spell:" with first and Exit: the menu drawn again with these words leaves the bar's rows as they are. */
static bool learn_bar_reads(const char *first)
{
    enum { BAR = 184 * 320, SIZE = 16 * 320 };
    static uint8_t bar[SIZE];
    memcpy(bar, menu_game.screen.pixels + BAR, SIZE);
    const char *const words[] = {first, "Exit"}, *const items[] = {"\tKnock"};
    size_t at = 0;
    script.keys = "";
    script.at = 0;
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    CHECK(queen_list_menu_rows(&menu_game, "Choose Spell:", words, 2, items, NULL, 1, &at, 1, 5, 0x16, 0x26) == -1);
    return memcmp(bar, menu_game.screen.pixels + BAR, SIZE) == 0;
}

static void test_memo_learn(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the mages' spells to learn not checked");
        return;
    }
    int index = -1;
    bool nonempty = false;
    /* Order 1 (list 2), one spell a day at level 2 only: the heading and the three, in table order, and the bar. */
    learn_member(1, 1u << 1);
    CHECK(learn_keys("", &index, &nonempty) == -1 && nonempty);
    CHECK(strcmp(script.rows, "2nd Level;\tDetect Invisibility;\tStinking Cloud;\tRay of Enfeeblement;") == 0);
    {
        char name[17];
        cok_field_name(R->character, menu_c->record, name);
        CHECK(sheet_reads((int)strlen(name) + 4, 1, "Spells to Choose"));
    }
    CHECK(learn_bar_reads("Learn") && !learn_bar_reads("Scribe"));
    /* Orders 2, 3 and 0 (list 3) the same level: six. */
    static const uint8_t others[] = {2, 3, 0};
    for (size_t i = 0; i < sizeof others; ++i) {
        index = -1;
        learn_member(others[i], 1u << 1);
        CHECK(learn_keys("", &index, &nonempty) == -1 && nonempty);
        CHECK(strcmp(script.rows, "2nd Level;\tDetect Invisibility;\tInvisibility;\tKnock;\tMirror Image;"
                                  "\tStinking Cloud;\tStrength;") == 0);
    }
    /* Level 5: order 1 and order 2 (Fire Touch, Iron Skin, Cone of Cold: the table's order). */
    index = -1;
    learn_member(1, 1u << 4);
    CHECK(learn_keys("", &index, &nonempty) == -1);
    CHECK(strcmp(script.rows, "5th Level;\tCloud Kill;\tCone of Cold;\tFeeblemind;\tHold Monsters;") == 0);
    index = -1;
    learn_member(2, 1u << 4);
    CHECK(learn_keys("", &index, &nonempty) == -1);
    CHECK(strcmp(script.rows, "5th Level;\tFire Touch;\tIron Skin;\tCone of Cold;") == 0);
    /* Level 1 alone: eight; level 9 (order 1): 124, 126, 125. All nine levels: 40 spells, nine headings. */
    learn_member(1, 1u << 0);
    CHECK(learn_keys("", &index, &nonempty) == -1);
    CHECK(strcmp(script.rows, "1st Level;\tCharm Person;\tDetect Magic;\tFriends;\tMagic Missile;\tProtection From Evil;"
                              "\tRead Magic;\tShield;\tSleep;") == 0);
    learn_member(1, 1u << 8);
    CHECK(learn_keys("", &index, &nonempty) == -1);
    CHECK(strcmp(script.rows, "9th Level;\tMeteor Swarm;\tMonster Summoning;\tPower Word Kill;") == 0);
    learn_member(1, 0x1ff);
    CHECK(learn_keys("", &index, &nonempty) == -1);
    unsigned tabs = 0, headings = 0;
    for (const char *at = script.rows; *at; ++at) {
        if (*at == '\t') ++tabs;
        if (strncmp(at, "Level;", 6) == 0) ++headings;
    }
    CHECK(tabs == 40 && headings == 9);
    /* Known spells are left out; all known, nothing drawn (0, not nonempty); a memorised one not known is listed. */
    learn_member(1, 1u << 1);
    menu_c->record[0x157 + 3] |= 1 << 4; /* id 0x1d known */
    CHECK(learn_keys("", &index, &nonempty) == -1);
    CHECK(strstr(script.rows, "Detect Invisibility") == NULL && strstr(script.rows, "Stinking Cloud") != NULL);
    learn_member(1, 1u << 1);
    memset(menu_c->record + 0x157, 0xff, 0x10);
    index = -1;
    nonempty = true;
    CHECK(learn_keys("", &index, &nonempty) == 0 && !nonempty && script.rows[0] == '\0');
    learn_member(1, 1u << 1);
    menu_c->record[0xce] = 0x1d;
    CHECK(learn_keys("", &index, &nonempty) == -1 && strstr(script.rows, "Detect Invisibility") != NULL);
    /* Spells a day in list 0 or 1 alone: an empty list. */
    learn_member(1, 0);
    menu_c->record[0x166 + 1] = 2;
    menu_c->record[0x166 + 9 + 1] = 2;
    CHECK(learn_keys("", &index, &nonempty) == 0 && !nonempty);
    /* Escape and E give 0 and keep the row; Return gives the row's spell (row 1 is the first spell after the heading). */
    learn_member(1, 1u << 1);
    index = -1;
    CHECK(learn_keys("\x1b", &index, &nonempty) == 0 && index == 1 && nonempty); /* the heading skipped: row 1 */
    CHECK(learn_keys("E", &index, &nonempty) == 0 && index == 1);
    CHECK(learn_keys("~P\x1b", &index, &nonempty) == 0 && index == 2);
    CHECK(learn_keys("~PE", &index, &nonempty) == 0 && index == 3);
    CHECK(learn_keys("\r", &index, &nonempty) == 0x21 && index == 3); /* Ray of Enfeeblement */
    index = 1;
    CHECK(learn_keys("\r", &index, &nonempty) == 0x1d);
    CHECK(learn_keys("L", &index, &nonempty) == 0x1d);
    /* Kind 7 and mode 6 still stop. */
    menu_game.vm.status = COK_ECL_OK;
    CHECK(queen_spell_list(&menu_game, menu_c, 7, QUEEN_MODE_LEARN, &index, &nonempty) == -1 &&
          menu_game.vm.status == COK_ECL_UNPORTED && strstr(menu_game.error, "849a:2080") != NULL);
    menu_game.vm.status = COK_ECL_OK;
    CHECK(queen_spell_list(&menu_game, menu_c, QUEEN_LIST_TO_CHOOSE, 6, &index, &nonempty) == -1 &&
          menu_game.vm.status == COK_ECL_UNPORTED);
    menu_close();
}

static bool coins_signed;
static void coins_look(void)
{
    sheet_x = 0x14;
    sheet_y = 9;
    sheet_text = "Steel        -2536";
    sheet_fg = 0x0b;
    if (sale_same(sheet_draw, 320)) coins_signed = true;
}

static void test_sheet_signed_words(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the sheet's signed words not checked");
        return;
    }
    sale_setup();
    for (int k = 4; k <= 6; ++k) cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, k, 0);
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 32767);
    CHECK(queen_sheet(&menu_game, menu_c));
    CHECK(sheet_reads(0x20, 9, " 32767") && sheet_reads(0x20, 0x11, " 32767"));
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 63000);
    CHECK(queen_sheet(&menu_game, menu_c));
    CHECK(sheet_reads(0x20, 9, " -2536") && sheet_reads(0x20, 0x11, " -2536"));
    coins_signed = false;
    script.look = coins_look;
    script.keys = "\x1b";
    script.at = 0;
    CHECK(queen_view_drop(&menu_game, menu_c) && coins_signed);
    script.look = NULL;
    /* gems and jewelry alike, the weight their sum */
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 4, 0);
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 5, 1);
    cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, 6, 32768);
    CHECK(queen_sheet(&menu_game, menu_c));
    CHECK(sheet_reads(0x24, 9, " 1") && sheet_reads(0x1f, 10, " -32768"));
    CHECK(sheet_reads(0x21, 0x11, "-32767"));
    menu_close();
}

/* Use from the battle's command bar (5045:09a7): "U" opens the Items menu; a used item ends the turn (initiative 0, the command menu not
 * shown again); Exit from the Items menu gives the arena again (its redraw is test_use_command_redraw's) and the command menu
 * again (three menus drawn in all). */
static void test_use_command_bar(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the battle's command Use not checked");
        return;
    }
    use_battle(0x39, 1, false);
    CHECK(menu_run("UU") && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort);
    CHECK(menu_c->combat->initiative == 0 && script.menus == 2 && menu_c->item_count == 0);
    use_battle(0x41, 2, false);
    CHECK(menu_run("UE") && menu_game.vm.status == COK_ECL_OK && script.menus == 3);
    CHECK(menu_c->combat->initiative == 5 && menu_c->item_count == 1);
    menu_close();
}

/* A screen to compare with, and whether another's rows y0 to y1 are the same from x 8 to x1. */
static uint8_t power_arena[320 * 200];

static bool power_arena_same(const uint8_t *screen, size_t y0, size_t y1, size_t x1)
{
    for (size_t y = y0; y < y1; ++y)
        if (memcmp(screen + y * 320 + 8, power_arena + y * 320 + 8, x1 - 8) != 0) return false;
    return true;
}

/* The cursed Eyes readied in a battle (86b8:175c-17e9), by the Items menu's Rdy: at the item's pause "Item:" and the name are on row 23,
 * over the arena drawn again for a member with +0x18c 0, over the item list still for the computer's (+0x18c 1); then the holder is
 * stone, the menu is ended with done, and rolls.item is 0. The row is cleared with the cast. */
static void test_power_battle_gaze(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the cursed Eyes' gaze in a battle not checked");
        return;
    }
    for (uint8_t computer = 0; computer < 2; ++computer) {
        use_battle(0x39, 2, false);
        while (menu_c->item_count > 0) cok_character_remove_item(menu_c, 0);
        forget_effects(menu_c);
        size_t at = power_add(0x40, 0, 0x80, 0x8c);
        menu_c->items[at][0x29] = 0x79; /* a name word */
        char name[96];
        queen_item_name(&menu_game.party, menu_c->items[at], false, name, sizeof name);
        CHECK(name[0] != '\0');
        CHECK(cok_arena_redraw(&menu_game) && cok_arena_text(&menu_game, 0, 0x17, "Item:", 7, 0) &&
              cok_arena_text(&menu_game, 5, 0x17, name, 7, 0));
        memcpy(power_arena, menu_game.screen.pixels, sizeof power_arena);
        menu_c->record[0x18c] = computer;
        cast_keys("R");
        script.prints[0] = '\0';
        uint32_t seed = menu_game.vm.seed;
        bool done = false;
        use_shot_taken = use_shot_removes = false;
        delay_probe = use_probe;
        bool ok = queen_view_items(&menu_game, menu_c, &done);
        delay_probe = NULL;
        CHECK(ok && done && use_shot_taken && menu_game.vm.status == COK_ECL_OK && !menu_game.vm.abort);
        CHECK(power_arena_same(use_shot, 8, 176, 176) == (computer == 0));
        CHECK(power_arena_same(use_shot, 178, 186, 8 + (5 + strlen(name)) * 8)); /* row 23's text, from x 8 */
        CHECK(cok_field_s8(R->character, menu_c->record, COK_FIELD_STATUS) == 7 && menu_game.effects.rolls.item == 0);
        CHECK(strstr(script.prints, "is turned to stone") != NULL && menu_game.vm.seed == use_draws(seed, 12)); /* 12, as measured */
        CHECK(!power_arena_same(menu_game.screen.pixels, 178, 186, 48));
    }
    menu_close();
}

/* The screen at the last key read of the command bar's Use. */
static uint8_t use_bar_shot[320 * 200];

static void use_bar_look(void)
{
    if (script.keys[script.at] == '\0') memcpy(use_bar_shot, menu_game.screen.pixels, sizeof use_bar_shot);
}

/* 0b1a: Exit from the command bar's Use has the arena drawn again (51c2:0c94) under the command menu, the frame too: nothing of the item list is left. */
static void test_use_command_redraw(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the arena after the battle's command Use not checked");
        return;
    }
    use_battle(0x41, 2, false);
    CHECK(cok_arena_redraw(&menu_game));
    script.look = use_bar_look;
    CHECK(menu_run("SE") && script.menus == 2); /* Speed left: the menu again through the same 0c8c, on the arena as it was */
    memcpy(power_arena, use_bar_shot, sizeof power_arena);
    bool ok = menu_run("UE");
    script.look = NULL;
    CHECK(ok && menu_game.vm.status == COK_ECL_OK && script.menus == 3);
    /* All but the panel's rows above 64, where Use's 0edf has worked the weapon out again. */
    CHECK(power_arena_same(use_bar_shot, 0, 200, 184) && power_arena_same(use_bar_shot, 64, 200, 312));
    menu_close();
}

/* The levels' put-by has the member as the selected one (8bcc:0a15-0a26), whoever is (here none): the Dragon Slayer's 0xd6
 * (7e76:0e24) taken off in a battle with a dragon for her target takes the holder's branch, 3d12 drawn (three draws). With no target
 * that branch stops, and queen_levels keeps the stop's own words. */
static void test_power_levels_selected(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the levels' put-by's selected member not checked");
        return;
    }
    unsigned ring = 0;
    for (int target = 1; target >= 0; --target) {
        use_setup();
        forget_effects(menu_c);
        uint8_t *r = menu_c->record;
        while (ring < COK_ITEM_TYPES && menu_game.item_types.type[ring][0xd] != 0x01) ++ring;
        CHECK(ring < COK_ITEM_TYPES);
        for (unsigned k = 0; k < 7; ++k) cok_field_set8_at(R->character, r, COK_FIELD_CLASS_LEVEL, k, 0);
        size_t at = power_add((uint8_t)ring, 1, 0x80, 0xd6);
        menu_c->slots[menu_game.item_types.type[ring][0]] = (uint8_t)(at + 1);
        CHECK(cok_character_add_effect(menu_c, 0xd6, 0, 0xff, true) != NULL);
        menu_game.vm.mode = 5;
        r[0xc8] |= 0x80; /* a dragon, and her own target */
        menu_c->combat->target = target ? r : NULL;
        menu_game.vm.character = NULL;
        menu_game.vm.status = COK_ECL_OK;
        menu_game.vm.seed = 1;
        uint32_t want = 1;
        for (int k = 0; k < 3; ++k) (void)cok_tp_random(&want, 12);
        bool ok = queen_levels(&menu_game, menu_c);
        CHECK(menu_game.vm.character == NULL && menu_c->items[at][0x32] == 0);
        if (target) {
            CHECK(ok && menu_game.vm.status == COK_ECL_OK && menu_game.vm.seed == want);
            CHECK(cok_character_find_effect(menu_c, 0xd6) == NULL);
        } else {
            CHECK(!ok && menu_game.vm.status == COK_ECL_UNDEFINED && strstr(menu_game.error, "7e76:0e57") != NULL);
        }
    }
    menu_close();
}

/* Modify's walk (66e5:4d43-4d61) reads the next item from the one put by: the Spiritual Hammer is freed by its power's removal (0x17),
 * its next pointer cleared (177e:148f), so the walk ends there: the readied item before it is put by, the one after it is not. */
static void test_power_modify_hammer(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Modify's readied hammer not checked");
        return;
    }
    use_setup();
    forget_effects(menu_c);
    power_add(0x40, 1, 0, 0);
    size_t hammer = power_add(6, 1, 0x80, 0x17);
    menu_c->items[hammer][0x2b] = 0x79;
    power_add(0x41, 1, 0, 0);
    power_add(0x2e, 1, 0, 0);
    CHECK(cok_character_add_effect(menu_c, 0x17, 0, 0xff, true) != NULL);
    script.keys = "E";
    script.at = 0;
    CHECK(queen_modify(&menu_game, menu_c, false) && menu_game.vm.status == COK_ECL_OK && menu_c->item_count == 3);
    CHECK(menu_c->items[0][0x32] == 0 && menu_c->items[1][0x32] == 1 && menu_c->items[2][0x32] == 1);
    menu_close();
}

/* Part 43a: the vault's Items' Deposit and the coins of mode 10 (queen_view.c's vault_deposit and
 * vault_coins, queen_vault.c's count). The vault is mode 10 with the member CINDER, the pool empty
 * and the count (queen_vault_count) as the test sets it; the speed 0, so no wait draws. */
static void vault_setup(void)
{
    sale_setup();
    menu_game.vm.mode = 10;
    cok_ecl_store(&menu_game.vm, 0x12, 0);
    cok_pool_free_items(&menu_game.pool);
    *queen_vault_count(&menu_game) = 0;
}

/* Deposit (d) puts the item in the pool's end, the same bytes, and takes it from the member; the
 * count is one more. Exit (e) leaves the menu. */
static void test_vault_deposit(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the vault's Deposit not checked");
        return;
    }
    vault_setup();
    size_t at = sale_add(0x40, 100, 1, 0, 0);
    uint8_t copy[COK_ITEM_SIZE];
    memcpy(copy, menu_c->items[at], COK_ITEM_SIZE);
    CHECK(use_run("de"));
    CHECK(menu_c->item_count == 0 && menu_game.pool.item_count == 1);
    CHECK(memcmp(menu_game.pool.items[0], copy, COK_ITEM_SIZE) == 0);
    CHECK(*queen_vault_count(&menu_game) == 1);
    /* Two items: the first goes, the second follows; the member's others keep their order. */
    vault_setup();
    sale_add(0x40, 100, 1, 0, 0);
    size_t second = sale_add(0x41, 200, 1, 0, 0);
    (void)second;
    uint8_t other[COK_ITEM_SIZE];
    memcpy(other, menu_c->items[1], COK_ITEM_SIZE);
    CHECK(use_run("dde"));
    CHECK(menu_c->item_count == 0 && menu_game.pool.item_count == 2);
    CHECK(memcmp(menu_game.pool.items[1], other, COK_ITEM_SIZE) == 0);
    CHECK(*queen_vault_count(&menu_game) == 2);
    /* The text on the window while the wait runs: "Your ... will be left in the vault" (speed 4). */
    vault_setup();
    cok_pool_free_items(&menu_game.pool);
    sale_add(0x40, 100, 1, 0, 0);
    char name[96], text[160];
    queen_item_name(&menu_game.party, menu_c->items[0], false, name, sizeof name);
    snprintf(text, sizeof text, "Your %swill be left in the vault", name);
    sale_speed();
    cok_ecl_store(&menu_game.vm, 0x12, 4);
    CHECK(sale_run("de", text, NULL, true) && sale_text_seen > 0);
}

/* A readied item is "Must be unreadied" and stays; the bar's message is the only change. */
static void test_vault_deposit_readied(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the vault's Deposit of a readied item not checked");
        return;
    }
    vault_setup();
    sale_add(0x40, 100, 1, 1, 0);
    CHECK(use_run("de") && menu_c->item_count == 1 && menu_game.pool.item_count == 0);
    CHECK(*queen_vault_count(&menu_game) == 0);
    CHECK(strstr(script.messages, "Must be unreadied;") != NULL);
}

/* 50 in the vault: "Vault is full!" on the window, the item stays, nothing moves. 49: one goes in,
 * the next is refused. */
static void test_vault_deposit_full(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the vault's full count not checked");
        return;
    }
    vault_setup();
    sale_add(0x40, 100, 1, 0, 0);
    *queen_vault_count(&menu_game) = 50;
    CHECK(use_run("de") && menu_c->item_count == 1 && menu_game.pool.item_count == 0);
    CHECK(*queen_vault_count(&menu_game) == 50);
    /* The text is on row 21 at the keys after the refusal, and stays through Down (the list is not
     * drawn whole again). */
    CHECK(sale_run("d~Pe", "Vault is full!", NULL, false) && sale_text_seen > 0);

    vault_setup();
    sale_add(0x40, 100, 1, 0, 0);
    sale_add(0x40, 100, 1, 0, 0);
    *queen_vault_count(&menu_game) = 49;
    CHECK(use_run("dde") && menu_c->item_count == 1 && menu_game.pool.item_count == 1);
    CHECK(*queen_vault_count(&menu_game) == 50);
}

/* "Vault is full!" on row 21 at each key read after the refusal, until the list is drawn whole again (86b8:16ad: the item count is
 * another) or may_lose clears the rows (0f26). Down (~P) is two reads. */
static void test_vault_full_text(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the vault's full text not checked");
        return;
    }
    static const struct { const char *keys; int seen; } cases[] = {
        {"de", 1},          /* e */
        {"d~Pe", 3},        /* Down keeps it */
        {"d~Phe", 4},       /* the second item is one piece: "Can't halve that", and it stays */
        {"dhe", 1},         /* the first's 10 halved: gone */
        {"d~P~Pde", 5},     /* the third is readied: "Must be unreadied", and it is gone */
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        vault_setup();
        sale_add(0x40, 100, 10, 0, 0);
        sale_add(0x41, 100, 1, 0, 0);
        sale_add(0x42, 100, 1, 1, 0);
        *queen_vault_count(&menu_game) = 50;
        CHECK(sale_run(cases[i].keys, "Vault is full!", NULL, false));
        CHECK(sale_text_seen == cases[i].seen && menu_game.pool.item_count == 0);
    }
}

/* A marked scroll is asked about first: No keeps it with no draw, Yes puts it in with its marks. */
static void test_vault_deposit_marked(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the vault's Deposit of a marked scroll not checked");
        return;
    }
    vault_setup();
    size_t at = sale_add(0x27, 100, 1, 0, 0);
    menu_c->items[at][0x36] = 0x85;
    uint32_t seed = menu_game.vm.seed;
    CHECK(use_run("dne") && menu_c->item_count == 1 && menu_game.pool.item_count == 0 && menu_game.vm.seed == seed);
    CHECK(use_run("dy") && menu_c->item_count == 0 && menu_game.pool.item_count == 1);
    CHECK(menu_game.pool.items[0][0x36] == 0x85 && menu_game.pool.items[0][0x28] == 0x27);
}

/* The question on the bar as the amount's input draws it (86b8:2586: white on grey). */
static const char *vault_question;
static int vault_question_seen;
static void vault_draw_question(void)
{
    queen_prompt_box(&menu_game, 0, vault_question, 0x0f, 8);
}

static void vault_question_look(void)
{
    if (sale_same(vault_draw_question, 8 * (int)strlen(vault_question))) ++vault_question_seen;
}

/* The questions of the coins (86b8:2e8d-2f35): the vault's three, by Money and by View's Deposit, and Drop's. */
static void test_vault_prompts(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the vault's questions not checked");
        return;
    }
    static const struct { uint8_t mode; int coin; const char *prompt; } cases[] = {
        {10, 4, "How much Steel will you deposit? "}, {10, 5, "How many Gems will you deposit? "},
        {10, 6, "How much Jewelry do you deposit? "}, {2, 5, "How much Gems will you drop? "},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        for (int money = 0; money <= (cases[i].mode == 10 ? 1 : 0); ++money) {
            vault_setup();
            menu_game.vm.mode = cases[i].mode;
            for (int k = 4; k < 7; ++k)
                cok_field_set16_at(R->character, menu_c->record, COK_FIELD_COINS, k, k == cases[i].coin ? 9 : 0);
            script.keys = "\r3\r\x1b";
            script.at = 0;
            vault_question = cases[i].prompt;
            vault_question_seen = 0;
            script.look = vault_question_look;
            CHECK(money ? queen_vault_money(&menu_game, menu_c) : queen_view_drop(&menu_game, menu_c));
            script.look = NULL;
            CHECK(vault_question_seen == 2); /* at the 3 and at the Return */
            CHECK(menu_game.pool.coins[cases[i].coin] == (cases[i].mode == 10 ? 3u : 0u));
        }
}

/* The vault's Money (queen_vault_money): Return takes the first coin, Steel; 400 of 1000 go to the
 * pool and the member's weight goes down by as much. Escape at the amount is nothing. */
static void test_vault_money(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the vault's Money not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    vault_setup();
    cok_field_set16_at(L, menu_c->record, COK_FIELD_COINS, 4, 1000);
    cok_field_set16(L, menu_c->record, COK_FIELD_WEIGHT, 2000);
    script.keys = "\r400\r\x1b\x1b";
    script.at = 0;
    CHECK(queen_vault_money(&menu_game, menu_c));
    CHECK(menu_game.pool.coins[4] == 400);
    CHECK(cok_field_u16_at(L, menu_c->record, COK_FIELD_COINS, 4) == 600);
    CHECK(cok_field_u16(L, menu_c->record, COK_FIELD_WEIGHT) == 1600);
    /* Escape at the amount: nothing. */
    vault_setup();
    cok_field_set16_at(L, menu_c->record, COK_FIELD_COINS, 4, 1000);
    script.keys = "\r\x1b\x1b";
    script.at = 0;
    CHECK(queen_vault_money(&menu_game, menu_c));
    CHECK(menu_game.pool.coins[4] == 0 && cok_field_u16_at(L, menu_c->record, COK_FIELD_COINS, 4) == 1000);
}

/* Mode 10's Deposit of coins (View's Deposit) takes the coins into the pool like Money; mode 2's
 * Drop does not: the camp loses them (as now). */
static void test_vault_drop_modes(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the coins' Drop by mode not checked");
        return;
    }
    const cok_character_layout *L = R->character;
    static const uint8_t modes[] = {1, 6, 2};
    for (size_t m = 0; m < sizeof modes / sizeof modes[0]; ++m) {
        sale_setup();
        menu_game.vm.mode = modes[m];
        cok_ecl_store(&menu_game.vm, 0x12, 0);
        cok_pool_free_items(&menu_game.pool);
        cok_field_set16_at(L, menu_c->record, COK_FIELD_COINS, 4, 1000);
        cok_field_set16(L, menu_c->record, COK_FIELD_WEIGHT, 2000);
        script.keys = "\r300\r\x1b\x1b";
        script.at = 0;
        CHECK(queen_view_drop(&menu_game, menu_c));
        CHECK(menu_game.pool.coins[4] == (modes[m] == 2 ? 0u : 300u));
        CHECK(cok_field_u16_at(L, menu_c->record, COK_FIELD_COINS, 4) == 700);
    }
}

/* ---- Part 52a: the overland (6fea:0605): its menu (any_commands, overland_commands), the view
 * again (5e22:0000), PROGRAM 9 on the overland (5f07:01ae). The game is CINDER's menu game
 * (menu_open) in mode 3 with variables 0x22 0, 0x24 1 and the party at 12, 8. ---- */

/* The overland's state: mode 3, variables 0x22 0 and 0x24 1, the party at 12, 8, the mouse off. */
static void overland_open(void)
{
    menu_open();
    menu_game.vm.mode = 3;
    cok_ecl_store(&menu_game.vm, 0x22, 0);
    cok_ecl_store(&menu_game.vm, 0x24, 1);
    cok_ecl_store(&menu_game.vm, 0x25, 12);
    cok_ecl_store(&menu_game.vm, 0x26, 8);
    cok_ecl_store(&menu_game.vm, 0x3e, 0xf0);
    menu_game.mouse.on = false;
    menu_game.text_shown = false;
    menu_game.redraw = false;
}

/* The adventure's command with keys (any_commands, mode 3): the command's code, -1 where the keys run out. */
static int overland_run(const char *keys)
{
    script.keys = keys;
    script.at = 0;
    script.menus = 0;
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    int key = cok_dark_queen_any_commands_for_test(&menu_game);
    script.keys = "";
    return key;
}

/* One click at x, y (the pointer read with the '\x01' key), then the keys. */
static int overland_click(int x, int y, const char *keys)
{
    click_x = (int16_t)x;
    click_y = (int16_t)y;
    return overland_run(keys);
}

/* The eight pad keys give their codes 0x81-0x88 (the facing code & 7 into the direction) and e gives
 * 4; Escape and Alt+J stay in the menu, and the next key, e, ends it; no key left: -1. */
static void test_overland_keys(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the overland's keys not checked");
        return;
    }
    static const struct { const char *keys; int code; } pad[] = {
        {"~H", 0x88}, {"~I", 0x81}, {"~M", 0x82}, {"~Q", 0x83},
        {"~P", 0x84}, {"~O", 0x85}, {"~K", 0x86}, {"~G", 0x87},
    };
    overland_open();
    for (size_t i = 0; i < sizeof pad / sizeof pad[0]; ++i) {
        menu_game.vm.direction = 5;
        cok_ecl_store(&menu_game.vm, 3, 5); /* cleared at the start (036f) */
        CHECK(overland_run(pad[i].keys) == pad[i].code);
        CHECK(menu_game.vm.direction == (pad[i].code & 7));
        CHECK(cok_ecl_load_var(&menu_game.vm, 3) == 0);
    }
    menu_game.vm.direction = 5;
    CHECK(overland_run("e") == 4 && menu_game.vm.direction == 5);
    CHECK(overland_run("\x1b" "e") == 4);
    CHECK(overland_run("~\x24" "e") == 4);
    CHECK(overland_run("") == -1);
    CHECK(overland_run("\x1b") == -1);
    /* The text window is cleared on the way out where text was shown (0726), else left. */
    for (int shown = 0; shown < 2; ++shown) {
        menu_game.text_shown = shown != 0;
        menu_game.screen.pixels[150 * 320 + 100] = 0x77;
        CHECK(overland_run("~H") == 0x88 && !menu_game.text_shown);
        CHECK(menu_game.screen.pixels[150 * 320 + 100] == (shown ? 0x17 : 0x77));
    }
    menu_close();
}

/* The nine areas with the mouse on (the table of dark_queen.c's overland_commands): one click in each
 * gives its code; the pixels on each side of x+4 (100), x+16 (112), y+4 (68) and y+16 (80): left and
 * top belong to the area, right and bottom do not. The centre (0x20) waits on, so e gives 4 there. The
 * bar's Encamp gives 4 (its button, 4-60 by 186-198, before the areas); with the mouse off nothing. */
static void test_overland_areas(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the overland's mouse areas not checked");
        return;
    }
    static const struct { int16_t x, y; int code; } at[] = {
        {50, 74, 0x86}, {106, 30, 0x88}, {200, 74, 0x82}, {106, 150, 0x84}, {50, 30, 0x87},
        {250, 20, 0x81}, {250, 150, 0x83}, {20, 150, 0x85},
        {99, 67, 0x87}, {100, 67, 0x88}, {111, 67, 0x88}, {112, 67, 0x81},
        {99, 74, 0x86}, {99, 79, 0x86}, {99, 80, 0x85}, {100, 80, 0x84}, {111, 80, 0x84},
        {112, 80, 0x83}, {112, 79, 0x82},
        {3, 190, 0x85}, {30, 185, 0x85},
    };
    overland_open();
    menu_game.mouse.on = true;
    for (size_t i = 0; i < sizeof at / sizeof at[0]; ++i)
        CHECK(overland_click(at[i].x, at[i].y, "\x01") == at[i].code);
    /* The centre (100-111, 68-79): the menu waits on (shown again: two menu lines), so e gives 4 there. */
    CHECK(overland_click(100, 74, "\x01" "e") == 4 && script.menus == 2);
    CHECK(overland_click(111, 74, "\x01" "e") == 4 && script.menus == 2);
    CHECK(overland_click(106, 68, "\x01" "e") == 4 && script.menus == 2);
    CHECK(overland_click(106, 79, "\x01" "e") == 4 && script.menus == 2);
    CHECK(overland_click(106, 74, "\x01") == -1 && script.menus == 2);
    CHECK(overland_click(112, 74, "\x01") == 0x82 && script.menus == 1);
    /* The bar's Encamp: its button at 4-60, 186-198 (the centre of the button, and its edges). */
    CHECK(overland_click(30, 190, "\x01") == 4);
    CHECK(overland_click(4, 186, "\x01") == 4);
    CHECK(overland_click(59, 197, "\x01") == 4);
    CHECK(overland_click(60, 190, "\x01") == 0x85);
    /* The mouse off: no area answers, and the clicks give nothing. */
    menu_game.mouse.on = false;
    CHECK(overland_click(106, 30, "\x01") == -1);
    CHECK(overland_click(50, 74, "\x01") == -1);
    CHECK(overland_click(30, 190, "\x01") == 4);
    menu_close();
}

/* Mode 0 and mode 2: any_commands returns 0, reads no key, and variable 3 is 0; with text shown
 * the window is cleared (its flag). */
static void test_overland_modes(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the overland's other modes not checked");
        return;
    }
    overland_open();
    static const uint8_t modes[] = {0, 2};
    for (size_t i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
        menu_game.vm.mode = modes[i];
        cok_ecl_store(&menu_game.vm, 3, 5);
        script.keys = "e";
        script.at = 0;
        menu_game.vm.status = COK_ECL_OK;
        CHECK(cok_dark_queen_any_commands_for_test(&menu_game) == 0);
        CHECK(script.at == 0 && cok_ecl_load_var(&menu_game.vm, 3) == 0 && menu_game.vm.status == COK_ECL_OK);
        menu_game.text_shown = true;
        memset(menu_game.screen.pixels, 0x77, 320 * 200);
        CHECK(cok_dark_queen_any_commands_for_test(&menu_game) == 0);
        CHECK(!menu_game.text_shown && script.at == 0);
        /* Cells 1-38 by 17-22 and no more (0726: 1a62:09a1). */
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 320; ++x) {
                bool in = x >= 8 && x < 312 && y >= 136 && y < 184;
                CHECK(menu_game.screen.pixels[y * 320 + x] == (in ? 0x17 : 0x77)); /* the window's grey */
            }
    }
    menu_game.vm.mode = 3;
    script.keys = "";
    menu_close();
}

/* Mode 3 with variable 0x24 0 (6fea:0613): the cited stop, no menu. */
static void test_overland_unset(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the overland's unset variable not checked");
        return;
    }
    overland_open();
    cok_ecl_store(&menu_game.vm, 0x24, 0);
    CHECK(overland_run("e") == -1 && menu_game.vm.status == COK_ECL_UNPORTED);
    CHECK(strstr(cok_adventure_why(&menu_game, menu_game.vm.status), "dqk 6fea:0613") != NULL);
    CHECK(script.at == 0);
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    menu_close();
}

/* The view again (5e22:0000): with DS:ae27 (redraw) false on the overland the big picture is not drawn
 * (the pixel put under it stays); with it true the picture is drawn and redraw is false after. Mode 1
 * with variable 0x24 0 draws nothing and keeps redraw true. */
static void test_overland_redraw(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the overland's view not checked");
        return;
    }
    overland_open();
    menu_game.screen.pixels[100 * 320 + 100] = 0x77;
    menu_game.redraw = false;
    cok_dark_queen_view_for_test(&menu_game);
    CHECK(menu_game.screen.pixels[100 * 320 + 100] == 0x77 && !menu_game.redraw);
    menu_game.redraw = true;
    cok_dark_queen_view_for_test(&menu_game);
    CHECK(menu_game.vm.status == COK_ECL_OK && !menu_game.redraw);
    CHECK(menu_game.screen.pixels[100 * 320 + 100] != 0x77);
    /* Mode 1 with variable 0x24 0: nothing drawn, redraw kept. */
    menu_game.vm.mode = 1;
    cok_ecl_store(&menu_game.vm, 0x24, 0);
    memset(menu_game.screen.pixels, 0x77, 320 * 200);
    menu_game.redraw = true;
    cok_dark_queen_view_for_test(&menu_game);
    CHECK(menu_game.screen.pixels[100 * 320 + 100] == 0x77 && menu_game.redraw);
    menu_game.redraw = false;
    menu_close();
}

/* PICTURE on the overland (5f07:04a0) and DS:ae27: a big picture (0xf0) clears it once it is shown
 * (04df), on both ways, in mode 3 with the party's mark and in another without; 255 sets it before its
 * view (0532), so that the overland's picture comes back over a small one though it was clear. */
static void test_overland_picture(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the overland's PICTURE not checked");
        return;
    }
    static const uint8_t modes[] = {3, 4};
    for (size_t i = 0; i < sizeof modes / sizeof modes[0]; ++i) {
        overland_open();
        menu_game.vm.mode = modes[i];
        static const uint8_t code[] = {0x0e, 0, 0xf0, 0x00}; /* PICTURE 240; EXIT */
        memset(menu_game.vm.code, 0, sizeof menu_game.vm.code);
        memcpy(menu_game.vm.code, code, sizeof code);
        menu_game.redraw = true;
        CHECK(cok_ecl_run(&menu_game.vm, COK_ECL_BASE) == COK_ECL_OK && !menu_game.redraw);
        int col, row;
        CHECK(cok_dark_queen_marked_for_test(&menu_game, &col, &row) == (modes[i] == 3));
    }
    overland_open();
    static const uint8_t code[] = {0x0e, 0, 0xf0, 0x0e, 0, 131, 0x0e, 0, 0xff, 0x00};
    memset(menu_game.vm.code, 0, sizeof menu_game.vm.code);
    memcpy(menu_game.vm.code, code, sizeof code);
    static uint8_t big[320 * 200];
    static const uint8_t first[] = {0x0e, 0, 0xf0, 0x00};
    memcpy(menu_game.vm.code + 16, first, sizeof first);
    CHECK(cok_ecl_run(&menu_game.vm, COK_ECL_BASE + 16) == COK_ECL_OK);
    memcpy(big, menu_game.screen.pixels, sizeof big);
    /* The small picture and 255: the overland's again, but for the mark (12, 8: 104-111 by 72-79). */
    CHECK(cok_ecl_run(&menu_game.vm, COK_ECL_BASE) == COK_ECL_OK && !menu_game.redraw);
    for (int y = 8; y < 128; ++y)
        for (int x = 8; x < 312; ++x)
            if (x < 104 || x >= 112 || y < 72 || y >= 80)
                CHECK(menu_game.screen.pixels[y * 320 + x] == big[y * 320 + x]);
    menu_close();
}

/* The instruction addresses a run passes (its trace hook; the last run's list). */
static uint16_t passed[16];
static size_t passed_count;

static void record_passed(cok_ecl *vm, void *context)
{
    (void)context;
    if (passed_count < sizeof passed / sizeof passed[0]) passed[passed_count++] = vm->ip;
}

/* PROGRAM 9 on the overland (5f07:01ae): Encamp, then the script's run ends there (what follows
 * PROGRAM 9 is not run: the SAVE at +3 is not passed), status OK, the picture flags false. With
 * variable 0x24 0 the script passes the SAVE on and ends at its EXIT. (A variable set before an EXIT
 * is read back from the EXIT's reset of the locals, so the passes are what the test reads.) */
static void test_overland_program9(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; PROGRAM 9 on the overland not checked");
        return;
    }
    rest_open();
    menu_game.vm.mode = 3;
    cok_ecl_store(&menu_game.vm, 0x22, 0);
    cok_ecl_store(&menu_game.vm, 0x3e, 0xf0);
    /* PROGRAM 9; SAVE 5 to var 0x30 (type 1 and its address, two bytes); EXIT; at +10 the camp
     * vector: a bare EXIT. */
    static const uint8_t code[] = {0x38, 0, 9, 0x09, 0, 5, 1, 0x30, 0, 0x00, 0x00};
    memset(menu_game.vm.code, 0, sizeof menu_game.vm.code);
    memcpy(menu_game.vm.code, code, sizeof code);
    menu_game.vm.vectors[2] = COK_ECL_BASE + 10;
    cok_ecl_store(&menu_game.vm, 0x24, 1);
    menu_game.picture_shown = true;
    menu_game.sprite_loaded = true;
    menu_game.closeup_shown = true;
    script.keys = "\x1b";
    script.at = 0;
    passed_count = 0;
    menu_game.vm.hooks.trace = record_passed;
    CHECK(cok_ecl_run(&menu_game.vm, COK_ECL_BASE) == COK_ECL_OK);
    menu_game.vm.hooks.trace = NULL;
    /* PROGRAM 9, then the camp vector's EXIT (+10); the run ends there: no SAVE (+3) passed. */
    CHECK(passed_count == 2 && passed[0] == COK_ECL_BASE && passed[1] == COK_ECL_BASE + 10);
    CHECK(!menu_game.picture_shown && !menu_game.sprite_loaded && !menu_game.closeup_shown);
    /* With variable 0x24 0 the script runs on: the SAVE is passed, and the run ends at its EXIT. */
    menu_game.vm.mode = 3;
    cok_ecl_store(&menu_game.vm, 0x24, 0);
    script.keys = "\x1b";
    script.at = 0;
    passed_count = 0;
    menu_game.vm.hooks.trace = record_passed;
    CHECK(cok_ecl_run(&menu_game.vm, COK_ECL_BASE) == COK_ECL_OK);
    menu_game.vm.hooks.trace = NULL;
    CHECK(passed_count == 4 && passed[2] == COK_ECL_BASE + 3 && passed[3] == COK_ECL_BASE + 9);
    script.keys = "";
    menu_close();
}

/* Part 52c: the script's DAMAGE, SPELL and ADD NPC (queen_script.c, the shared add_npc) on the menu's party: count
 * copies of CINDER, each active with hit points hp of 60 most, the first selected, variable 0x20 the count. The seeds
 * are k * 0x9e3779b1 (the first die of d10 from them is small, so the draws vary): script_seed(7) gives 7 from
 * d10, with one of CINDER's saves failed and four made. */
static uint32_t script_seed(uint32_t k)
{
    return k * 0x9e3779b1u;
}

static void script_party(unsigned hp, size_t count)
{
    menu_open();
    while (menu_game.party.count < count) fix_second();
    for (size_t i = 0; i < menu_game.party.count; ++i) fix_member(menu_game.party.members[i], hp, 60);
    menu_game.vm.character = menu_game.party.members[0]->record;
    menu_game.vm.cursor = (cok_text_cursor){1, 0x11};
    menu_game.vm.abort = menu_game.vm.halt = false;
    queen_set_lost(&menu_game, false);
    cok_ecl_store(&menu_game.vm, 0x20, (uint16_t)count);
    script.prints[0] = '\0';
    script.all[0] = '\0';
}

static unsigned script_hp(size_t i)
{
    return cok_field_u8(R->character, menu_game.party.members[i]->record, COK_FIELD_HIT_POINTS);
}

/* Hit points lost by each member of a party of six from 60. */
static void script_lost(unsigned lost[6])
{
    for (size_t i = 0; i < 6; ++i) lost[i] = 60 - script_hp(i);
}

/* Enough Returns for the continue prompts of a run that hurts a party of six. */
static const char script_returns[] = "\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r\r";

/* Runs the ECL code of size bytes from COK_ECL_BASE with the keys given (EXIT ends it). */
static cok_ecl_status script_run(const uint8_t *code, size_t size, const char *keys)
{
    cok_ecl *vm = &menu_game.vm;
    memset(vm->code, 0, sizeof vm->code);
    memcpy(vm->code, code, size);
    script.keys = keys;
    script.at = 0;
    cok_ecl_status status = cok_ecl_run(vm, COK_ECL_BASE);
    script.keys = "";
    return status;
}

/* DAMAGE with its five operands as immediates (type 0, a byte each), the keys given. */
static void script_damage_keys(const char *keys, uint8_t flags, uint8_t dice, uint8_t sides, uint8_t plus,
                               uint8_t op5)
{
    const uint8_t code[] = {0x2e, 0, flags, 0, dice, 0, sides, 0, plus, 0, op5, 0x00};
    script_run(code, sizeof code, keys);
}

static void script_damage(uint8_t flags, uint8_t dice, uint8_t sides, uint8_t plus, uint8_t op5)
{
    script_damage_keys(script_returns, flags, dice, sides, plus, op5);
}

/* The draw of one die of sides from seed, as the script takes it (148f:1968 with count 1). */
static unsigned script_draw(uint32_t *seed, unsigned sides)
{
    return cok_tp_random(seed, (uint16_t)sides) + 1;
}

/* The save a member makes of type and bonus on the menu's game, in its state now (queen_save). */
static bool script_made(cok_character *m, uint8_t type, uint8_t bonus)
{
    bool made = false;
    CHECK(queen_save(&menu_game, m, type, bonus, &made));
    return made;
}

static void test_script_damage_all(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's DAMAGE to all not checked");
        return;
    }
    /* 0xe0: every member, no save and no target draw: one die of 10 to all six. */
    uint32_t seed = script_seed(7), s = seed;
    unsigned amount = script_draw(&s, 10);
    script_party(60, 6);
    menu_game.vm.seed = seed;
    script_damage(0xe0, 1, 10, 0, 0);
    unsigned lost[6];
    script_lost(lost);
    for (size_t i = 0; i < 6; ++i) CHECK(lost[i] == amount);
    CHECK(menu_game.vm.seed == s);
    /* 0xc0: a save each; a failed one takes half (7 gives 3), a made one nothing. Seed 7's saves: members 1 and 4
     * fail. */
    script_party(60, 6);
    menu_game.vm.seed = seed;
    script_damage(0xc0, 1, 10, 0, 0);
    script_lost(lost);
    static const unsigned half[6] = {0, 3, 0, 0, 3, 0};
    for (size_t i = 0; i < 6; ++i) CHECK(lost[i] == half[i]);
    /* 0xd0: the made save takes all (7), the failed one half (3). */
    script_party(60, 6);
    menu_game.vm.seed = seed;
    script_damage(0xd0, 1, 10, 0, 0);
    script_lost(lost);
    static const unsigned all[6] = {7, 3, 7, 7, 3, 7};
    for (size_t i = 0; i < 6; ++i) CHECK(lost[i] == all[i]);
}

/* A save of the selected member: the first draw is the amount, the second the member the d(6) would pick (unused where
 * 0x80 of op5 selects the member), then the save of type op5 & 7 - 1 for op5 0x80 with type 1 and up, else the type,
 * with bonus; the halves of the script's form (6c70:23d4-2460). */
static void test_script_damage_selected(void)
{
    /* The saving throws (+0x8b) by type: type 1, op5 0x82's, is hard and its neighbours easy. */
    static const uint8_t throws[5] = {2, 18, 2, 18, 2};
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's DAMAGE to the selected member not checked");
        return;
    }
    static const struct {
        uint8_t flags, op5;
    } cases[] = {{0x80, 0x80}, {0x80, 0x82}, {0x90, 0x82}, {0x8f, 0x82}};
    unsigned seen[4][2] = {{0}}; /* the failed and the made saves of each case, over the seeds */
    for (size_t n = 0; n < 4 * 80; ++n) {
        size_t c = n % 4;
        const uint32_t seed = script_seed((uint32_t)(7 + n / 4));
        uint8_t flags = cases[c].flags, op5 = cases[c].op5;
        uint8_t bonus = flags & 15, type = op5 & 7;
        bool always = flags & 0x10;
        /* The expected loss from a replay on a fresh party: the draws (amount, the unused target) and then the save. */
        script_party(60, 6);
        cok_character *sel = menu_game.party.members[2];
        memcpy(sel->record + 0x8b, throws, sizeof throws);
        menu_game.vm.character = sel->record;
        menu_game.vm.seed = seed;
        uint32_t s = seed;
        unsigned amount = script_draw(&s, 10);
        (void)script_draw(&s, 6);
        unsigned expect = 0;
        if ((op5 & 0x80) && type == 0) {
            expect = amount;
        } else {
            menu_game.vm.seed = s;
            bool made = script_made(sel, (uint8_t)(type - 1), bonus);
            expect = !made ? amount : always ? amount >> 1 : 0;
            ++seen[c][made];
        }
        script_party(60, 6);
        menu_game.vm.character = menu_game.party.members[2]->record;
        memcpy(menu_game.vm.character + 0x8b, throws, sizeof throws);
        menu_game.vm.seed = seed;
        script_damage(flags, 1, 10, 0, op5);
        unsigned lost[6];
        script_lost(lost);
        for (size_t i = 0; i < 6; ++i) CHECK(lost[i] == (i == 2 ? expect : 0));
        CHECK(menu_game.vm.character == menu_game.party.members[2]->record);
    }
    for (size_t c = 1; c < 4; ++c) CHECK(seen[c][0] != 0 && seen[c][1] != 0);
}

static void test_script_damage_random(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's DAMAGE to a random member not checked");
        return;
    }
    unsigned seen[2][2] = {{0}}; /* without and with 0x10: the failed and the made saves, over the seeds */
    for (uint32_t n = 0; n < 2 * 24; ++n) {
        const uint32_t seed = script_seed(7 + n / 2);
        const uint8_t flags = n % 2 != 0 ? 0x90 : 0x80;
        uint32_t s = seed;
        unsigned amount = script_draw(&s, 10);
        unsigned target = script_draw(&s, 6);
        script_party(60, 6);
        cok_character *m = menu_game.party.members[target - 1];
        menu_game.vm.seed = s;
        bool made = script_made(m, 0, flags & 15);
        unsigned expect = !made ? amount >> 1 : flags & 0x10 ? amount : 0;
        ++seen[n % 2][made];
        script_party(60, 6);
        menu_game.vm.seed = seed;
        script_damage(flags, 1, 10, 0, 0);
        unsigned lost[6];
        script_lost(lost);
        for (size_t i = 0; i < 6; ++i) CHECK(lost[i] == (i == target - 1 ? expect : 0));
    }
    for (size_t c = 0; c < 2; ++c) CHECK(seen[c][0] != 0 && seen[c][1] != 0);
}

static void test_script_damage_blows(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's DAMAGE blows not checked");
        return;
    }
    const uint32_t seed = script_seed(7);
    /* op1 0: no blow; the dice and the unused target are drawn, and the run goes on to the continue prompt. */
    script_party(60, 6);
    menu_game.vm.seed = seed;
    uint32_t s = seed;
    (void)script_draw(&s, 10);
    (void)script_draw(&s, 6);
    script_damage(0x00, 1, 10, 0, 0);
    CHECK(menu_game.vm.seed == s);
    unsigned lost[6];
    script_lost(lost);
    for (size_t i = 0; i < 6; ++i) CHECK(lost[i] == 0);
    /* op1 6 with a to-hit bonus of 30: the dice, the unused target, then for each blow the target, the attack and, on
     * a hit, the damage, the dice again after each. The hits come from a replay on a fresh party; the first seed (from
     * 7 on) whose six blows hit twice or more is used, so that a later blow's dice count. */
    unsigned found = 0;
    for (uint32_t k = 7; k < 80 && found == 0; ++k) {
        uint32_t start = script_seed(k);
        script_party(60, 6);
        menu_game.vm.seed = start;
        unsigned expect[6] = {0}, hits = 0;
        s = start;
        unsigned amount = script_draw(&s, 10);
        (void)script_draw(&s, 6);
        menu_game.vm.seed = s;
        for (unsigned blow = 0; blow < 6; ++blow) {
            cok_character *m = menu_game.party.members[script_draw(&menu_game.vm.seed, 6) - 1];
            bool hit = false;
            CHECK(cok_effects_attack(&menu_game.effects, m, 30, &hit));
            if (hit) {
                expect[cok_party_index(&menu_game.party, m->record)] += amount;
                ++hits;
            }
            amount = script_draw(&menu_game.vm.seed, 10);
        }
        if (hits < 2) continue;
        s = menu_game.vm.seed; /* the dice after the last blow too */
        found = (unsigned)k;
        script_party(60, 6);
        menu_game.vm.seed = start;
        script_damage(0x06, 1, 10, 0, 30);
        unsigned got[6];
        script_lost(got);
        for (size_t i = 0; i < 6; ++i) CHECK(got[i] == expect[i]);
        CHECK(menu_game.vm.seed == s);
    }
    CHECK(found != 0);
}

/* How many times needle occurs in text. */
static size_t count_of(const char *text, const char *needle)
{
    size_t n = 0, len = strlen(needle);
    for (const char *p = strstr(text, needle); p != NULL; p = strstr(p + len, needle)) ++n;
    return n;
}

static void test_script_hurt(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's hurt not checked");
        return;
    }
    /* Hit points 20 and 30 damage: "is hit FOR 30"; 31: "dies." Name cut at 15 (its 16th byte is no character). */
    script_party(20, 6);
    cok_character *m = menu_game.party.members[0];
    memcpy(m->record + 0x68, "ABCDEFGHIJKLMNOP", 16);
    script_damage(0xe0, 0, 0, 30, 0);
    CHECK(strstr(script.prints, "  ABCDEFGHIJKLMNO is hit FOR 30 points of Damage.;") != NULL);
    CHECK(strstr(script.prints, "ABCDEFGHIJKLMNOP") == NULL);
    CHECK(script_hp(0) == 0 && script_hp(1) == 0);
    script_party(20, 6);
    script_damage(0xe0, 0, 0, 31, 0);
    CHECK(strstr(script.prints, "  'CINDER' dies. ") != NULL);
    CHECK(script_hp(0) == 0);
    /* The amount is a word, compared and printed signed ("%d", 1df9:0057), and the damage takes it unsigned: from 0x8000
     * up the text is "is hit FOR -n", and the member dies (254 dice of 255 reach it from about half the seeds). */
    uint32_t big = 1, after;
    unsigned sum;
    do {
        after = script_seed(++big);
        sum = 0;
        for (unsigned i = 0; i < 254; ++i) sum += script_draw(&after, 255);
    } while (sum < 0x8000 && big < 200);
    CHECK(sum >= 0x8000);
    script_party(60, 1);
    menu_game.vm.seed = script_seed(big);
    script_damage(0xe0, 254, 255, 0, 0);
    char negative[64];
    snprintf(negative, sizeof negative, "'CINDER' is hit FOR %d points of Damage.;", (int)sum - 0x10000);
    CHECK(strstr(script.prints, negative) != NULL);
    CHECK(script_hp(0) == 0 && queen_lost(&menu_game));
    /* An inactive member: no text and no change; status 5 becomes 4. */
    script_party(60, 6);
    cok_field_set8(R->character, menu_game.party.members[1]->record, COK_FIELD_ACTIVE, 0);
    cok_field_set8(R->character, menu_game.party.members[0]->record, COK_FIELD_STATUS, 5);
    script_damage(0xe0, 0, 0, 30, 0);
    CHECK(strstr(script.prints, "'CINDER' is hit FOR 30") != NULL);
    CHECK(script_hp(1) == 60 && script_hp(2) == 30);
    CHECK(cok_field_s8(R->character, menu_game.party.members[0]->record, COK_FIELD_STATUS) == 4);
    /* The continue prompt is logged ("~Press button or enter to continue"): the tail's only at row 0x16 (the hurt's
     * window is not cleared there), and the hurt's before its window at row 0x17 too (the window cleared from 0x11). */
    script_party(60, 6);
    menu_game.vm.cursor = (cok_text_cursor){1, 0x16};
    script_damage(0xe0, 0, 0, 30, 0);
    CHECK(count_of(script.all, "~Press") == 1);
    script_party(60, 6);
    menu_game.vm.cursor = (cok_text_cursor){1, 0x17};
    script_damage(0xe0, 0, 0, 30, 0);
    CHECK(count_of(script.all, "~Press") == 2 && strncmp(script.all, "~Press", 6) == 0);
}

static void test_script_lost(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's lost party not checked");
        return;
    }
    /* All six dead: the three lines, DS:b7a7 set (queen_lost) and the run halted, the selection as it was. */
    script_party(2, 6);
    cok_character *sel = menu_game.party.members[3];
    menu_game.vm.character = sel->record;
    script_damage(0xe0, 0, 0, 30, 0);
    CHECK(strstr(script.prints, "The Dark Queen sneers with pleasure;") != NULL);
    CHECK(strstr(script.prints, "at your meaningless demise.;") != NULL);
    CHECK(strstr(script.prints, "Nothing can stop her now... NOTHING!;") != NULL);
    CHECK(queen_lost(&menu_game) && menu_game.vm.halt);
    CHECK(menu_game.vm.character == sel->record);
    /* One left standing: none of it, DS:b7a7 cleared. */
    script_party(2, 6);
    menu_game.vm.halt = false;
    cok_field_set8(R->character, menu_game.party.members[3]->record, COK_FIELD_HIT_POINTS, 60);
    script_damage(0xe0, 0, 0, 30, 0);
    CHECK(strstr(script.prints, "sneers") == NULL);
    CHECK(!queen_lost(&menu_game) && !menu_game.vm.halt);
    /* Lost in a GOSUB: neither its SAVE after the DAMAGE nor the script's after the GOSUB is run (5f07:0fc4). */
    script_party(2, 6);
    const uint16_t sub = COK_ECL_BASE + 11;
    const uint8_t code[] = {0x02, 2, (uint8_t)(sub & 0xff), (uint8_t)(sub >> 8), 0x09, 0, 9, 1, 0x00, 0x01, 0x00,
                            0x2e, 0, 0xe0, 0, 0, 0, 0, 0, 30, 0, 0, 0x09, 0, 9, 1, 0x01, 0x01, 0x13};
    cok_ecl_store(&menu_game.vm, 0x100, 5);
    cok_ecl_store(&menu_game.vm, 0x101, 5);
    CHECK(script_run(code, sizeof code, script_returns) == COK_ECL_OK && queen_lost(&menu_game));
    CHECK(cok_ecl_load_var(&menu_game.vm, 0x100) == 5 && cok_ecl_load_var(&menu_game.vm, 0x101) == 5);
    script_party(60, 6);
    CHECK(script_run(code, sizeof code, script_returns) == COK_ECL_OK && !queen_lost(&menu_game));
    CHECK(cok_ecl_load_var(&menu_game.vm, 0x100) == 9 && cok_ecl_load_var(&menu_game.vm, 0x101) == 9);
}

static void test_script_keys_out(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's keys out not checked");
        return;
    }
    /* The hurt's prompt with no key: the run ends, no text, no damage. */
    script_party(60, 6);
    menu_game.vm.cursor = (cok_text_cursor){1, 0x17};
    script_damage_keys("", 0xe0, 0, 0, 30, 0);
    CHECK(menu_game.vm.abort && script.prints[0] == '\0');
    unsigned lost[6];
    script_lost(lost);
    for (size_t i = 0; i < 6; ++i) CHECK(lost[i] == 0);
    /* The lost party's last prompt with no key: one member, whose hurt needs no key; the three lines wait for none,
     * and the run ends at the continue prompt, no crash. */
    script_party(2, 1);
    script_damage_keys("", 0xe0, 0, 0, 30, 0);
    CHECK(menu_game.vm.abort && queen_lost(&menu_game) && script.prints[0] != '\0');
}

static void test_script_spell(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's SPELL not checked");
        return;
    }
    /* SPELL with op1 the wanted byte, its index stored in var 0x100 and its position in var 0x101. */
    static const struct {
        unsigned wanted;
        size_t holder, at;
        uint8_t value;
        unsigned index, position;
    } cases[] = {
        {0x21, 0, 0, 0x21, 0, 0},   /* index 0 of member 0 */
        {0x77, 0, 0x88, 0x77, 0x88, 0}, /* index 0x88 */
        {0x55, 0, 0x89, 0x55, 0xff, 5}, /* past 0x88 (at +0x157): not found, the last member's position */
        {0x99, 1, 5, 0x99, 5, 1},   /* a marked byte, found by its value */
        {0x19, 1, 5, 0x99, 0xff, 5}, /* and 0x19 is not 0x99 */
        {0x21, 1, 2, 0x21, 2, 1},   /* the first holder is member 1 (member 0 has none) */
        {0x30, 2, 7, 0x30, 7, 2},   /* two holders (2 and 4): the first */
    };
    for (size_t c = 0; c < sizeof cases / sizeof cases[0]; ++c) {
        script_party(60, 6);
        menu_game.party.members[cases[c].holder]->record[0xce + cases[c].at] = cases[c].value;
        if (c == 6) menu_game.party.members[4]->record[0xce + 1] = 0x30;
        uint8_t code[] = {0x3b, 0, (uint8_t)cases[c].wanted, 1, 0x00, 0x01, 1, 0x01, 0x01, 0x00};
        CHECK(script_run(code, sizeof code, "") == COK_ECL_OK);
        CHECK(cok_ecl_load_var(&menu_game.vm, 0x100) == cases[c].index);
        CHECK(cok_ecl_load_var(&menu_game.vm, 0x101) == cases[c].position);
    }
}

static void test_script_spell_inactive(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's SPELL inactive holder not checked");
        return;
    }
    /* An inactive holder is passed over, its position counted: member 0 (inactive) holds 0x21, member 1 holds it at 2. */
    script_party(60, 6);
    cok_field_set8(R->character, menu_game.party.members[0]->record, COK_FIELD_ACTIVE, 0);
    menu_game.party.members[0]->record[0xce] = 0x21;
    menu_game.party.members[1]->record[0xce + 2] = 0x21;
    uint8_t code[] = {0x3b, 0, 0x21, 1, 0x00, 0x01, 1, 0x01, 0x01, 0x00};
    CHECK(script_run(code, sizeof code, "") == COK_ECL_OK);
    CHECK(cok_ecl_load_var(&menu_game.vm, 0x100) == 2 && cok_ecl_load_var(&menu_game.vm, 0x101) == 1);
    /* Not found: 0xff and the last member's position (5). */
    script_party(60, 6);
    uint8_t none[] = {0x3b, 0, 0x55, 1, 0x00, 0x01, 1, 0x01, 0x01, 0x00};
    CHECK(script_run(none, sizeof none, "") == COK_ECL_OK);
    CHECK(cok_ecl_load_var(&menu_game.vm, 0x100) == 0xff && cok_ecl_load_var(&menu_game.vm, 0x101) == 5);
}

/* ADD NPC (the shared add_npc): 112 with 100 joins slot 6 (+0xbd 112, +0xc5 6, +0x9b 0xb2: half of it, with 0x80),
 * 113 with 100 slot 7 (0xb2 too); with 8 in the party 114 is not added, but +0x9b is written all the same, to the
 * selected member (6c70:30c4): 113's becomes 0xaa with 85. */
static void test_script_add_npc(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the script's ADD NPC not checked");
        return;
    }
    script_party(60, 6);
    uint8_t add112[] = {0x36, 0, 112, 0, 100, 0x00};
    CHECK(script_run(add112, sizeof add112, "") == COK_ECL_OK);
    CHECK(menu_game.party.count == 7);
    const uint8_t *n = menu_game.party.members[6]->record;
    CHECK(n[0xbd] == 112 && n[0xc5] == 6 && n[0x9b] == 0xb2);
    uint8_t add113[] = {0x36, 0, 113, 0, 100, 0x00};
    CHECK(script_run(add113, sizeof add113, "") == COK_ECL_OK);
    CHECK(menu_game.party.count == 8);
    n = menu_game.party.members[7]->record;
    CHECK(n[0xbd] == 113 && n[0xc5] == 7 && n[0x9b] == 0xb2);
    uint8_t add114[] = {0x36, 0, 114, 0, 85, 0x00};
    CHECK(script_run(add114, sizeof add114, "") == COK_ECL_OK);
    CHECK(menu_game.party.count == 8 && menu_game.party.members[7]->record == n && n[0xbd] == 113 && n[0x9b] == 0xaa);
    /* An id missing from MONCHA (140): the shared add_npc's join stops the run with the missing record (the
     * original's NPC 140 is C as far as read: see part 52's scope), the party unchanged. */
    script_party(60, 6);
    uint8_t add140[] = {0x36, 0, 140, 0, 100, 0x00};
    CHECK(script_run(add140, sizeof add140, "") != COK_ECL_OK);
    CHECK(menu_game.party.count == 6 && menu_game.vm.abort);
    CHECK(strstr(menu_game.error, "has no record 140") != NULL);
}

/* ---- Part 52b: the adventure's menu (Area, Inv, the view of a loaded game, the menu after a lost party),
 * and PRINT of a number. The menu is mode 4's command (any_commands). ---- */

/* The adventure's command in mode 4 with keys: its code, -1 where the keys run out. The menu's logged
 * lines are kept in script.all (script.menus counts them). */
static int menu52_run(const char *keys)
{
    script.messages[0] = '\0';
    script.keys = keys;
    script.at = 0;
    script.menus = 0;
    menu_game.vm.status = COK_ECL_OK;
    menu_game.vm.abort = false;
    int key = cok_dark_queen_any_commands_for_test(&menu_game);
    script.keys = "";
    return key;
}

/* Mode 4, variables 0x1a 0, 0x22 0 and 0x24 1, the mouse off, Area off, no Helm. */
static void menu52_open(void)
{
    menu_open();
    menu_game.vm.mode = 4;
    cok_ecl_store(&menu_game.vm, 0x1a, 0);
    cok_ecl_store(&menu_game.vm, 0x22, 0);
    cok_ecl_store(&menu_game.vm, 0x24, 1);
    menu_game.mouse.on = false;
    menu_game.text_shown = false;
    menu_game.redraw = false;
    menu_game.overhead = false;
    menu_game.helm = false;
    script.all[0] = '\0';
}

/* A map of its own size (the GEO record: height, width, 6 bytes, four planes of width * height bytes), all
 * squares without walls; the planes are written by the caller into record_bytes before menu52_map_set. */
static uint8_t menu52_record[16 * 16 * 4 + 8];

static void menu52_map(unsigned height, unsigned width)
{
    memset(menu52_record, 0, sizeof menu52_record);
    menu52_record[0] = (uint8_t)height;
    menu52_record[1] = (uint8_t)width;
    CHECK(cok_view_set_geo(&menu_game.view, menu52_record, (size_t)height * width * 4 + 8));
}

/* Area (6fea:0427): on, off, on with variable 0x1a 0; with 0x1a set and no Helm "not here" and the flag kept; with
 * the Helm on. The overhead map's origin (8a8b:000d) on a 16 by 16 map, the party's record by facing, and each
 * square's record for each wall side alone (one bit at a time). The one draw of "not here" is one random step. */
static void test_menu52_area(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Area not checked");
        return;
    }
    menu52_open();
    CHECK(menu52_run("a") == -1 && menu_game.overhead);
    CHECK(menu52_run("a") == -1 && !menu_game.overhead);
    CHECK(menu52_run("a") == -1 && menu_game.overhead);
    /* Variable 0x1a 1 with no Helm: "not here", one draw, the flag unchanged. */
    cok_ecl_store(&menu_game.vm, 0x1a, 1);
    menu_game.overhead = true;
    uint32_t seed = menu_game.vm.seed;
    CHECK(menu52_run("a") == -1 && menu_game.overhead);
    CHECK(menu_game.vm.seed == (uint32_t)(seed * 0x6d25u + 1u));
    CHECK(script.menus == 2); /* the bar again after the message */
    CHECK(strcmp(script.messages, "not here;") == 0);
    /* With the Helm, Area goes on. */
    menu_game.overhead = false;
    menu_game.helm = true;
    CHECK(menu52_run("a") == -1 && menu_game.overhead);
    CHECK(script.messages[0] == '\0');
    menu_game.helm = false;
    cok_ecl_store(&menu_game.vm, 0x1a, 0);
    CHECK(menu_game.overhead); /* a store of 0 keeps the map (6c70:074a) */

    /* The map goes off with a store to 0x1a that is not 0 (6c70:0758) and with one that changes 0x22
     * (6c70:07cd); a store of 0x22's own value keeps it. */
    cok_ecl_store(&menu_game.vm, 0x1a, 1);
    CHECK(!menu_game.overhead);
    cok_ecl_store(&menu_game.vm, 0x1a, 0);
    CHECK(menu52_run("a") == -1 && menu_game.overhead);
    cok_ecl_store(&menu_game.vm, 0x22, 0);
    CHECK(menu_game.overhead);
    cok_ecl_store(&menu_game.vm, 0x22, 1);
    CHECK(!menu_game.overhead);
    CHECK(menu52_run("a") == -1 && menu_game.overhead);
    cok_ecl_store(&menu_game.vm, 0x22, 1);
    CHECK(menu_game.overhead);
    cok_ecl_store(&menu_game.vm, 0x22, 0);
    CHECK(!menu_game.overhead);

    /* The origin on a 16 by 16 map, the party's y 8: x 0, 5, 6, 10, 15 give x0 0, 0, 1, 5, 5 (y0 3). */
    menu52_map(16, 16);
    static const struct { int x, x0; } origin[] = {{0, 0}, {5, 0}, {6, 1}, {10, 5}, {15, 5}};
    for (size_t i = 0; i < sizeof origin / sizeof origin[0]; ++i) {
        menu_game.vm.map_x = (int8_t)origin[i].x;
        menu_game.vm.map_y = 8;
        int x0 = -1, y0 = -1;
        unsigned party = 0;
        cok_dark_queen_area_origin_for_test(&menu_game, &x0, &y0, &party);
        CHECK(x0 == origin[i].x0 && y0 == 3);
        /* The same down the map, the party's x 8. */
        menu_game.vm.map_x = 8;
        menu_game.vm.map_y = (int8_t)origin[i].x;
        cok_dark_queen_area_origin_for_test(&menu_game, &x0, &y0, &party);
        CHECK(x0 == 3 && y0 == origin[i].x0);
    }
    /* On a map 11 wide and 11 high every origin is 0. */
    menu52_map(11, 11);
    for (size_t i = 0; i < sizeof origin / sizeof origin[0]; ++i) {
        menu_game.vm.map_x = (int8_t)origin[i].x;
        menu_game.vm.map_y = (int8_t)origin[i].x;
        int x0 = -1, y0 = -1;
        unsigned party = 0;
        cok_dark_queen_area_origin_for_test(&menu_game, &x0, &y0, &party);
        CHECK(x0 == 0 && y0 == 0);
    }
    /* The party's record: 0x11, 0x12, 0x13, 0x14 for facings 0, 2, 4, 6. */
    menu52_map(16, 16);
    menu_game.vm.map_x = 6;
    menu_game.vm.map_y = 8;
    for (unsigned facing = 0; facing < 8; facing += 2) {
        menu_game.vm.direction = (uint8_t)facing;
        int x0, y0;
        unsigned party = 0;
        cok_dark_queen_area_origin_for_test(&menu_game, &x0, &y0, &party);
        CHECK(party == 0x11u + facing / 2);
    }
    /* Each wall side alone at square (5, 5): the record 1 + (1 << d) for side d (north 2, south 3 (dir 2),
     * east 5 (dir 4), west 9 (dir 6)), the square's neighbour (5, 6) left at 1. The walls' planes: 0 and 1, the
     * north and south nibbles of plane 0 and the east and west nibbles of plane 1. */
    static const struct { unsigned plane; uint8_t value; unsigned id; } walls[] = {
        {0, 0x10, 2}, {0, 0x01, 3}, {1, 0x10, 5}, {1, 0x01, 9},
    };
    for (size_t i = 0; i < sizeof walls / sizeof walls[0]; ++i) {
        menu52_map(16, 16);
        menu52_record[8 + walls[i].plane * 16 * 16 + 5 * 16 + 5] = walls[i].value;
        CHECK(cok_view_set_geo(&menu_game.view, menu52_record, 16 * 16 * 4 + 8));
        CHECK(cok_dark_queen_area_id_for_test(&menu_game, 5, 5) == walls[i].id);
        CHECK(cok_dark_queen_area_id_for_test(&menu_game, 5, 6) == 1);
    }
    menu52_map(16, 16);
    CHECK(cok_dark_queen_area_id_for_test(&menu_game, 5, 5) == 1);
    menu_close();
}

/* Inv (6fea:0241): "Empty!" with no item, the menu waiting on after it (e gives 4); the list of the items whose
 * variable is not 0, in order (0x6f: Crylokon, 0x71: Rusty Key, 0x8d: Item 30, 0x96: Item 39), with Escape out of
 * it; each of 0x6e and 0x97 alone gives "Empty!"; all 40: the list's last is "Item 39"; with keys out in the list
 * the run is not resumed (the list gives false: the menu logs once more only if it went on). */
static void test_menu52_inv(void)
{
    static const char *const names[40] = {
        "Crylokon", "Golden Key", "Rusty Key", "Ring of Deception", "Iron Dragon Scale", "Book of Amrocar",
        "A Piece of the Oracle", "Two pieces of the Oracle", "Three pieces of the Oracle",
        "Four pieces of the Oracle", "The Oracle of Tengur", "Circlet of Gold", "Heart Shaped Key",
        "Clay Pass", "Keyhole Pass", "Lantern Pass", "Sword Pass", "Quill Pass", "Swamp Pass", "Baton Pass",
        "Incense Pass", "Ziggurat Pass", "Davik Release", "Prison Keys", "Signet Ring", "Odd Contraption",
        "Thenol Army Uniforms", "Thenol Palace Uniforms", "Big Grey Cat", "Mislaxa Talisman", "Item 30",
        "Item 31", "Item 32", "Item 33", "Item 34", "Item 35", "Item 36", "Item 37", "Item 38", "Item 39",
    };
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; Inv not checked");
        return;
    }
    menu52_open();
    CHECK(menu52_run("ie") == 4 && strcmp(script.messages, "Empty!;") == 0 && script.menus == 2);
    cok_ecl_store(&menu_game.vm, 0x6e, 1);
    CHECK(menu52_run("ie") == 4 && strcmp(script.messages, "Empty!;") == 0);
    cok_ecl_store(&menu_game.vm, 0x6e, 0);
    cok_ecl_store(&menu_game.vm, 0x97, 1);
    CHECK(menu52_run("ie") == 4 && strcmp(script.messages, "Empty!;") == 0);
    cok_ecl_store(&menu_game.vm, 0x97, 0);
    cok_ecl_store(&menu_game.vm, 0x6f, 1);
    cok_ecl_store(&menu_game.vm, 0x71, 1);
    cok_ecl_store(&menu_game.vm, 0x8d, 1);
    cok_ecl_store(&menu_game.vm, 0x96, 1);
    script.all[0] = '\0';
    CHECK(menu52_run("i\x1b" "e") == 4 && script.messages[0] == '\0');
    const char *shown[40];
    CHECK(cok_dark_queen_inventory_items_for_test(&menu_game, shown) == 4);
    CHECK(strcmp(shown[0], "Crylokon") == 0 && strcmp(shown[1], "Rusty Key") == 0);
    CHECK(strcmp(shown[2], "Item 30") == 0 && strcmp(shown[3], "Item 39") == 0);
    /* With keys out in the list the run stops (-1): the menu is not logged again. */
    script.all[0] = '\0';
    CHECK(menu52_run("i") == -1 && script.menus == 1);
    /* All 40: the list's last is "Item 39", and Item 30 before it. */
    for (unsigned i = 0; i < 40; ++i) cok_ecl_store(&menu_game.vm, (uint16_t)(0x6f + i), 1);
    script.all[0] = '\0';
    CHECK(menu52_run("i\x1b" "e") == 4);
    CHECK(cok_dark_queen_inventory_items_for_test(&menu_game, shown) == 40);
    for (unsigned i = 0; i < 40; ++i) CHECK(strcmp(shown[i], names[i]) == 0); /* DS:78c8's */
    menu_close();
}

/* PRINT and PRINTCLEAR of a word (6c70:1d18: "%d", signed): 32767 is "32767", 32768 "-32768", 65535 "-1". The
 * code is PRINT (or PRINTCLEAR) of the word, then EXIT. */
static int menu52_opcode(unsigned meaning)
{
    for (unsigned op = 0; op < 256; ++op)
        if (cok_ecl_meaning_of(R, op) == meaning) return (int)op;
    return -1;
}

static void test_menu52_print(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; PRINT of a number not checked");
        return;
    }
    menu52_open();
    int print = menu52_opcode(COK_ECL_PRINT), clear = menu52_opcode(COK_ECL_PRINTCLEAR);
    CHECK(print >= 0 && clear >= 0);
    static const struct { uint16_t value; const char *text; } cases[] = {
        {32767, "32767"}, {32768, "-32768"}, {65535, "-1"},
    };
    for (int k = 0; k < 2; ++k)
        for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
            /* The operand is a word (type 2, low byte first). */
            uint8_t code[] = {(uint8_t)(k == 0 ? print : clear), 2, (uint8_t)(cases[i].value & 0xff),
                              (uint8_t)(cases[i].value >> 8), 0x00};
            memset(menu_game.vm.code, 0, sizeof menu_game.vm.code);
            memcpy(menu_game.vm.code, code, sizeof code);
            script.keys = "\x1b";
            script.at = 0;
            CHECK(cok_ecl_run(&menu_game.vm, COK_ECL_BASE) == COK_ECL_OK);
            CHECK(strcmp(menu_game.vm.string[0], cases[i].text) == 0);
        }
    script.keys = "";
    menu_close();
}

/* The menu after a lost battle (5f07:11f3) has nobody selected: Cast does nothing (6fea:0490) and the menu waits on;
 * in mode 0 no key is read (6fea:0365: the overland and 3D menus only). The adventure's run after the menu is checked
 * in test_dark_queen.py (test_menu52_lost_battle) and, against the original, by dqk_area's battle. */
static void test_menu52_lost(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the menu after a lost party not checked");
        return;
    }
    menu52_open();
    menu_game.vm.mode = 0;
    CHECK(menu52_run("ie") == 0 && script.at == 0 && script.menus == 0);
    CHECK(!cok_dark_queen_again_for_test(&menu_game));
    menu_game.vm.mode = 4;
    uint8_t *selected = menu_game.vm.character;
    menu_game.vm.character = NULL;
    CHECK(menu52_run("ce") == 4 && script.menus == 2 && script.prints[0] == '\0' && script.messages[0] == '\0');
    menu_game.vm.character = selected;
    menu_close();
}

/* ---- Part 52e: the party's list as a mouse area of a bar (1bdb:0c00), the camp's list, and WHO's Escape and
 * mouse (6c70:2fe0). The list kinds are cok_dark_queen_bar_list_for_test's: 1 LIST_PICK, 2 LIST_MOVE, 3 LIST_END. ---- */

enum { LIST52_PICK = 1, LIST52_MOVE = 2, LIST52_END = 3 };

/* The party of count members (script_party's six, then fix_second's, or the last ones removed). */
static void list52_party(size_t count)
{
    script_party(60, 6);
    while (menu_game.party.count < count) fix_second();
    while (menu_game.party.count > count) cok_party_remove(&menu_game.party, menu_game.party.count - 1);
    CHECK(menu_game.party.count == count);
}

/* A bar of Select and Exit with the party's list (list), the mouse on, the member first selected, and the keys
 * given: the click at x, y among them ("\x01": the click is read there). Returns the bar's result; *picked is
 * the selected member's index afterwards (the party's count if none). */
static int list52_bar(int list, size_t first, int16_t x, int16_t y, const char *keys, size_t *picked)
{
    static const char *const items[] = {"Select", "Exit"};
    menu_game.mouse.on = true;
    menu_game.vm.character = first < menu_game.party.count ? menu_game.party.members[first]->record : NULL;
    click_x = x;
    click_y = y;
    script.keys = keys;
    script.at = 0;
    menu_game.vm.abort = false;
    int result = cok_dark_queen_bar_list_for_test(&menu_game, items, 2, list);
    script.keys = "";
    menu_game.mouse.on = false;
    *picked = cok_party_index(&menu_game.party, menu_game.vm.character);
    return result;
}

/* The rectangle (1bdb:0c00): top 32, bottom 32 + 8 * min(members, 9), left 136, right 320, the ends excluded.
 * Six members: the first row takes at 136 and 319, the sixth at 136 and 79; outside it nothing (the bar
 * waits on, beeps). Ten members: the ninth's row takes, the tenth's does not. */
static void test_list_area_edges(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the party's list's edges not checked");
        return;
    }
    size_t picked;
    list52_party(6);
    CHECK(list52_bar(LIST52_PICK, 3, 136, 32, "\x01\x1b", &picked) == 0x1b && picked == 0);
    CHECK(list52_bar(LIST52_PICK, 3, 319, 32, "\x01\x1b", &picked) == 0x1b && picked == 0);
    CHECK(list52_bar(LIST52_PICK, 3, 136, 79, "\x01\x1b", &picked) == 0x1b && picked == 5);
    static const struct { int x, y; } outside[] = {{135, 40}, {320, 40}, {200, 31}, {200, 80}};
    for (size_t i = 0; i < sizeof outside / sizeof outside[0]; ++i)
        CHECK(list52_bar(LIST52_PICK, 3, (int16_t)outside[i].x, (int16_t)outside[i].y, "\x01\x1b", &picked) == 0x1b &&
              picked == 3);
    list52_party(10);
    CHECK(list52_bar(LIST52_PICK, 3, 200, 32 + 8 * 8 + 3, "\x01\x1b", &picked) == 0x1b && picked == 8);
    CHECK(list52_bar(LIST52_PICK, 3, 200, 32 + 8 * 9 + 3, "\x01\x1b", &picked) == 0x1b && picked == 3);
    /* No member: no area at all (the party lost, 5f07:11f3): a click on the list does nothing. */
    list52_party(0);
    CHECK(list52_bar(LIST52_PICK, 0, 200, 35, "\x01\x1b", &picked) == 0x1b && picked == 0);
    menu_game.vm.character = NULL;
    menu_game.mouse.on = false;
}

/* The bars alone (dark_queen.c's bar_menu_party; the menus themselves are test_list_area_tables'): one click on member 3 selects it and the bar waits; a click
 * on the member already selected changes nothing. The commands in 3D take the same click. Yes No takes none. */
static void test_list_area_menus(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the list's menus not checked");
        return;
    }
    size_t picked;
    list52_party(6);
    CHECK(list52_bar(LIST52_PICK, 0, 200, 58, "\x01\x1b", &picked) == 0x1b && picked == 3); /* Encamp, Alt, ... */
    CHECK(list52_bar(LIST52_PICK, 3, 200, 58, "\x01\x1b", &picked) == 0x1b && picked == 3); /* the same: nothing */
    /* The treasure's (LIST_END): a click on a member's row ends the bar with LIST_PICKED (0x200), on the member
     * selected already too (1bdb:0afd, 11f5). */
    CHECK(list52_bar(LIST52_END, 0, 200, 58, "\x01\x1b", &picked) == 0x200 && picked == 3);
    CHECK(list52_bar(LIST52_END, 3, 200, 58, "\x01\x1b", &picked) == 0x200 && picked == 3);
    /* Magic (queen_camp_bar_menu's bar with the list). */
    menu_game.mouse.on = true;
    menu_game.vm.character = menu_game.party.members[0]->record;
    click_x = 200;
    click_y = 58;
    script.keys = "\x01\x1b";
    script.at = 0;
    static const char *const magic[] = {"Cast", "Memo"};
    CHECK(queen_camp_bar_menu(&menu_game, "", magic, 2) == 0x1b);
    CHECK(cok_party_index(&menu_game.party, menu_game.vm.character) == 3);
    script.keys = "";
    menu_game.mouse.on = false;
    /* The commands in 3D (any_commands): a click on member 3's row, then Escape. menu52_open would reopen the game,
     * so mode 4 and the variables it sets are set here. */
    list52_party(6);
    menu_game.vm.mode = 4;
    cok_ecl_store(&menu_game.vm, 0x1a, 0);
    cok_ecl_store(&menu_game.vm, 0x22, 0);
    cok_ecl_store(&menu_game.vm, 0x24, 1);
    menu_game.overhead = menu_game.helm = menu_game.text_shown = menu_game.redraw = false;
    menu_game.mouse.on = true;
    menu_game.vm.character = menu_game.party.members[0]->record;
    click_x = 200;
    click_y = 58;
    CHECK(menu52_run("\x01\x1b") == -1 && cok_party_index(&menu_game.party, menu_game.vm.character) == 3);
    menu_game.mouse.on = false;
    /* Yes No's bar (no list): one click on a row changes nothing. */
    list52_party(6);
    static const char *const yn[] = {"Yes", "No"};
    menu_game.mouse.on = true;
    menu_game.vm.character = menu_game.party.members[0]->record;
    click_x = 200;
    click_y = 58;
    script.keys = "\x01\x1b";
    script.at = 0;
    CHECK(queen_bar_menu(&menu_game, "", yn, 2, true) == 0x1b);
    CHECK(cok_party_index(&menu_game.party, menu_game.vm.character) == 0);
    script.keys = "";
    menu_game.mouse.on = false;
}

/* The menus with the list and those without it (1bdb:1a1b's and 1aef's callers against 1e29's), each run as the game
 * runs it: member 0 selected, one click on member 3's row at its bar, then the keys that leave it. picked: the member
 * selected after; menu, lines: a "menu" line and how often it is logged (the bar waits on after a click: once; the
 * treasure's comes again: twice). */
enum { LIST52_CAMP, LIST52_TREASURE, LIST52_SHOP, LIST52_VAULT, LIST52_TEMPLE, LIST52_ROAD };

static unsigned list52_lines(const char *line)
{
    unsigned n = 0;
    size_t length = strlen(line);
    for (const char *at = script.all; *at != '\0'; at += strcspn(at, ";") + 1)
        if (strncmp(at, line, length) == 0 && at[length] == ';') ++n;
    return n;
}

/* The party of six for a menu, in 3D: member 0 with an item, a gem and no other coin, the others with nothing. */
static void list52_ready(void)
{
    list52_party(6);
    for (size_t i = 0; i < 6; ++i) {
        cok_character *m = menu_game.party.members[i];
        while (m->item_count > 0) cok_character_remove_item(m, 0);
        for (int k = 4; k < 7; ++k) cok_field_set16_at(R->character, m->record, COK_FIELD_COINS, k, 0);
    }
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x28] = 0x40;
    item[0x2c] = item[0x2e] = item[0x35] = 1;
    cok_character *first = menu_game.party.members[0];
    CHECK(cok_character_insert_item(first, 0, item));
    cok_field_set16_at(R->character, first->record, COK_FIELD_COINS, 5, 1);
    cok_pool_free_items(&menu_game.pool);
    memset(menu_game.pool.coins, 0, sizeof menu_game.pool.coins);
    menu_game.vm.mode = 4;
    cok_ecl_store(&menu_game.vm, 0x12, 0);
    cok_ecl_store(&menu_game.vm, 0x14, 0);
    cok_ecl_store(&menu_game.vm, 0x1a, 0);
    cok_ecl_store(&menu_game.vm, 0x22, 0);
    cok_ecl_store(&menu_game.vm, 0x24, 0);
    cok_ecl_store(&menu_game.vm, 0x31, 0);
    script.all[0] = '\0';
    script.menus = 0;
    click_x = 200;
    click_y = 58;
    menu_game.mouse.on = true;
}

static void test_list_area_tables(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the menus with the party's list not checked");
        return;
    }
    static const struct {
        int where;
        const char *keys;
        size_t picked;
        const char *menu;
        unsigned lines;
    } rows[] = {
        {LIST52_CAMP, "\x01\x1b", 3, "View Magic Rest Alt Fix Load Save Exit", 1},
        {LIST52_CAMP, "m\x01\x1b\x1b", 3, "Cast Memorize Scribe Display Rest Exit", 1},
        {LIST52_CAMP, "a\x01\x1b\x1b", 3, "~Order ~Drop ~Speed ~Icon ~Level ~Exit", 1},
        {LIST52_CAMP, "ao\x01\x1b\x1b\x1b", 3, "~Select ~Exit", 1},
        {LIST52_TREASURE, "\r\x01\x1bn", 3, "~View ~Take ~Pool ~Share ~Exit", 2},
        {LIST52_TREASURE, "\rt\x01\x1b\x1bn", 3, "~Money ~Items ~Exit", 1},
        {LIST52_SHOP, "\x01\x1b", 3, "~Buy ~View ~Pool ~Appraise ~Exit", 1},
        {LIST52_VAULT, "\x01\x1b", 3, "~View ~Pool ~Money ~Items ~Exit", 1},
        {LIST52_TEMPLE, "\x01\x1b", 3, "~Heal ~View ~Repair ~Exit", 1},
        /* No list: 1e29's bars, and the overland's Encamp. */
        {LIST52_CAMP, "as\x01\x1b\x1b\x1b", 0, "~Order ~Drop ~Speed ~Icon ~Level ~Exit", 2},
        {LIST52_CAMP, "al\x01\x1b\x1b\x1b", 0, "~Order ~Drop ~Speed ~Icon ~Level ~Exit", 2},
        {LIST52_CAMP, "r\x01\x1b\x1b", 0, "View Magic Rest Alt Fix Load Save Exit", 2},
        {LIST52_SHOP, "a\x01\x1b\x1b", 0, "~Gems ~Exit", 1},
        {LIST52_ROAD, "\x01", 0, "Encamp", 1},
    };
    char folder[300];
    CHECK(test_temp_dir(folder, sizeof folder, "cok_dqk_list") != NULL);
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
        list52_ready();
        snprintf(menu_game.save_dir, sizeof menu_game.save_dir, "%s", folder);
        static const uint8_t camp[] = {0x38, 0, 9, 0x00, 0x00}; /* PROGRAM 9, EXIT; at +4 the camp vector's EXIT */
        static const uint8_t combat[] = {0x24, 0x00};           /* COMBAT with no monsters, EXIT */
        menu_game.vm.vectors[2] = COK_ECL_BASE + 4;
        uint8_t item[COK_ITEM_SIZE] = {0};
        item[0x28] = 0x40;
        item[0x2c] = item[0x2e] = item[0x35] = 1;
        switch (rows[i].where) {
        case LIST52_CAMP: CHECK(script_run(camp, sizeof camp, rows[i].keys) == COK_ECL_OK); break;
        case LIST52_TREASURE:
            menu_game.pool.coins[4] = 10;
            CHECK(cok_adventure_pool_insert(&menu_game, 0, item));
            CHECK(script_run(combat, sizeof combat, rows[i].keys) == COK_ECL_OK);
            break;
        case LIST52_SHOP:
            script.keys = rows[i].keys;
            script.at = 0;
            CHECK(queen_shop_for_test(&menu_game));
            break;
        case LIST52_VAULT:
            menu_game.vault_letter = 'Z';
            cok_ecl_store(&menu_game.vm, 0x31, 1);
            CHECK(script_run(combat, sizeof combat, rows[i].keys) == COK_ECL_OK);
            break;
        case LIST52_TEMPLE:
            cok_ecl_store(&menu_game.vm, 0x14, 1);
            CHECK(script_run(combat, sizeof combat, rows[i].keys) == COK_ECL_OK);
            break;
        default:
            menu_game.vm.mode = 3;
            cok_ecl_store(&menu_game.vm, 0x24, 1);
            CHECK(menu52_run(rows[i].keys) >= 0x81); /* the overland's own area: a step */
            break;
        }
        size_t picked = cok_party_index(&menu_game.party, menu_game.vm.character);
        if (picked != rows[i].picked || list52_lines(rows[i].menu) != rows[i].lines) {
            fprintf(stderr, "list menu %zu: member %zu, lines %s\n", i, picked, script.all);
            exit(1);
        }
    }
    /* The vault's bar stays as it was for member 0 when a click picks member 3, who has neither coins nor items: Money
     * and Items are 3's then (86b8:2c32, 0f41 read DS:ad67) and give nothing up; the bar comes again without them. */
    static const char *const vault_keys[] = {"\x01m\x1b", "\x01i\x1b"};
    for (size_t i = 0; i < 2; ++i) {
        list52_ready();
        snprintf(menu_game.save_dir, sizeof menu_game.save_dir, "%s", folder);
        menu_game.vault_letter = 'Z';
        cok_ecl_store(&menu_game.vm, 0x31, 1);
        static const uint8_t combat[] = {0x24, 0x00};
        CHECK(script_run(combat, sizeof combat, vault_keys[i]) == COK_ECL_OK);
        cok_character *first = menu_game.party.members[0];
        CHECK(first->item_count == 1 && cok_field_u16_at(R->character, first->record, COK_FIELD_COINS, 5) == 1);
        CHECK(list52_lines("~View ~Pool ~Money ~Items ~Exit") == 1 && list52_lines("~View ~Pool ~Exit") == 1);
        CHECK(list52_lines("Select Exit") == 0);
    }
    menu_game.mouse.on = false;
    char path[400];
    snprintf(path, sizeof path, "%s/VAULTT.DAT", folder);
    remove(path);
    CHECK(rmdir(folder) == 0);
    menu_close();
}

/* A click draws the whole list, each row cleared first (1bdb:0b14: 5e22:023b, not the list keys' 5e22:0065): the digit
 * a list key leaves of a longer number (100 to 99: "199") goes, with a click on the member selected already too. */
static void test_list_area_redraw(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the list's drawing after a click not checked");
        return;
    }
    size_t picked;
    for (size_t row = 0; row < 2; ++row) {
        list52_party(6);
        menu_game.vm.mode = 4;
        cok_character *first = menu_game.party.members[0];
        cok_field_set8(R->character, first->record, COK_FIELD_HIT_POINTS, 99);
        queen_camp_party_list(&menu_game);
        CHECK(list52_bar(LIST52_PICK, 0, 200, (int16_t)(36 + 8 * row), "\x01\x1b", &picked) == 0x1b && picked == row);
        static uint8_t want[320 * 200];
        memcpy(want, menu_game.screen.pixels, sizeof want);
        /* The list with 100, then the row alone with 99: its old 1 stands. Then the click. */
        menu_game.vm.character = first->record;
        cok_field_set8(R->character, first->record, COK_FIELD_HIT_POINTS, 100);
        queen_camp_party_list(&menu_game);
        cok_field_set8(R->character, first->record, COK_FIELD_HIT_POINTS, 99);
        queen_party_row(&menu_game, first->record, true);
        bool left = false;
        for (size_t y = 32; y < 40; ++y)
            for (size_t x = 136; x < 320; ++x)
                left = left || menu_game.screen.pixels[320 * y + x] != want[320 * y + x];
        CHECK(left || row == 1);
        CHECK(list52_bar(LIST52_PICK, 0, 200, (int16_t)(36 + 8 * row), "\x01\x1b", &picked) == 0x1b && picked == row);
        for (size_t y = 16; y < 88; ++y)
            for (size_t x = 136; x < 320; ++x)
                CHECK(menu_game.screen.pixels[320 * y + x] == want[320 * y + x]);
    }
    menu_close();
}

/* Alt's Order (1bdb:21ce): Select, then a click on row 4 from row 1: the order 0 2 3 4 1 5. From row 4 to row 1
 * the moved member goes down, wrapping, as three Downs do (the expected order is cok_party_move's). Place ends the
 * moving; a click then only selects. */
static void test_list_area_order(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the list's order not checked");
        return;
    }
    size_t picked;
    list52_party(6);
    cok_party start = menu_game.party;
    CHECK(list52_bar(LIST52_MOVE, 1, 200, 32 + 8 * 4 + 3, "\x01\x1b", &picked) == 0x1b && picked == 4);
    static const size_t want[] = {0, 2, 3, 4, 1, 5};
    for (size_t i = 0; i < 6; ++i) CHECK(menu_game.party.members[i] == start.members[want[i]]);
    /* From row 4 to row 1. */
    list52_party(6);
    start = menu_game.party;
    cok_party expect = start;
    size_t at = 4;
    for (int k = 0; k < 3; ++k, at = (at + 1) % 6) cok_party_move(&expect, at, true);
    CHECK(list52_bar(LIST52_MOVE, 4, 200, 32 + 8 * 1 + 3, "\x01\x1b", &picked) == 0x1b && picked == 1);
    for (size_t i = 0; i < 6; ++i) CHECK(menu_game.party.members[i] == expect.members[i]);
    /* From row 2 to row 0: four Downs, the last wrapping (2 0 1 3 4 5). The others keep their order whichever way
     * a move goes, so the order is that of the row alone. */
    list52_party(6);
    start = menu_game.party;
    expect = start;
    at = 2;
    for (int k = 0; k < 4; ++k, at = (at + 1) % 6) cok_party_move(&expect, at, true);
    CHECK(list52_bar(LIST52_MOVE, 2, 200, 32 + 8 * 0 + 3, "\x01\x1b", &picked) == 0x1b && picked == 0);
    for (size_t i = 0; i < 6; ++i) CHECK(menu_game.party.members[i] == expect.members[i]);
    /* Place (the bar's Exit is not clicked here): a pick then only selects, the order kept. */
    cok_party after = menu_game.party;
    CHECK(list52_bar(LIST52_PICK, 1, 200, 32 + 8 * 0 + 3, "\x01\x1b", &picked) == 0x1b && picked == 0);
    for (size_t i = 0; i < 6; ++i) CHECK(menu_game.party.members[i] == after.members[i]);
    menu_game.mouse.on = false;
}

/* The camp from main (camp_menu, 7368:03e4): the list's rectangle at left 8, every member, after the first
 * button. A click on another member selects it (CAMP_SELECTED, as Up and Down do); on the one selected it is
 * View Character (CAMP_VIEW, 5). With none in the party there is no area. */
static void test_list_area_camp(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the camp's list not checked");
        return;
    }
    enum { CAMP_SELECTED = 0x10, CAMP_VIEW = 5 };
    list52_party(6);
    menu_game.mouse.on = true;
    /* Left 7: no area (a click there waits on, the keys run out). */
    menu_game.vm.character = menu_game.party.members[0]->record;
    click_x = 7;
    click_y = 40;
    script.keys = "\x01";
    script.at = 0;
    CHECK(cok_dark_queen_camp_for_test(&menu_game) == -1);
    CHECK(cok_party_index(&menu_game.party, menu_game.vm.character) == 0);
    /* Left 8, row 1: selected. */
    click_x = 8;
    click_y = 40;
    script.keys = "\x01";
    script.at = 0;
    CHECK(cok_dark_queen_camp_for_test(&menu_game) == CAMP_SELECTED);
    CHECK(cok_party_index(&menu_game.party, menu_game.vm.character) == 1);
    /* Row 1 again, the one selected: View Character. */
    script.keys = "\x01";
    script.at = 0;
    CHECK(cok_dark_queen_camp_for_test(&menu_game) == CAMP_VIEW);
    /* Nine rows at most (1bdb:0c38): of ten members the ninth's takes a click, the tenth's does not. */
    list52_party(10);
    menu_game.mouse.on = true;
    for (int row = 8; row < 10; ++row) {
        menu_game.vm.character = menu_game.party.members[0]->record;
        click_x = 8;
        click_y = (int16_t)(36 + 8 * row);
        script.keys = "\x01";
        script.at = 0;
        CHECK(cok_dark_queen_camp_for_test(&menu_game) == (row == 8 ? CAMP_SELECTED : -1));
        CHECK(cok_party_index(&menu_game.party, menu_game.vm.character) == (row == 8 ? 8u : 0u));
    }
    list52_party(6);
    menu_game.mouse.on = true;
    click_x = 8;
    click_y = 40;
    /* No member selected but the party's: the list is still an area (the click selects). */
    menu_game.vm.character = NULL;
    script.keys = "\x01";
    script.at = 0;
    CHECK(cok_dark_queen_camp_for_test(&menu_game) == CAMP_SELECTED);
    /* The party empty: no area. */
    list52_party(0);
    menu_game.vm.character = NULL;
    click_x = 8;
    click_y = 40;
    script.keys = "\x01";
    script.at = 0;
    CHECK(cok_dark_queen_camp_for_test(&menu_game) == -1);
    menu_game.mouse.on = false;
    script.keys = "";
}

/* WHO (6c70:2fe0; queen_pick_member with Select alone): Escape takes the member shown, Select (its S) and the
 * clicks and the list keys pick, the "who" line gives the name, moving is kept, and the run's keys out stop it.
 * The ECL run is the opcode's, its operand the prompt given (packed, dqk 6c70:1f13) or an empty one. Down is "~P" and Up "~H" (the extended key's 0 and
 * its scan code). */
static cok_ecl_status who52_prompt(size_t first, const char *keys, const uint8_t *prompt, uint8_t length);

static cok_ecl_status who52_run(size_t first, const char *keys)
{
    return who52_prompt(first, keys, NULL, 0);
}

static cok_ecl_status who52_prompt(size_t first, const char *keys, const uint8_t *prompt, uint8_t length)
{
    uint8_t code[32] = {COK_ECL_WHO, COK_ECL_STRING, length};
    if (length > 0) memcpy(code + 3, prompt, length);
    menu_game.vm.character = menu_game.party.members[first]->record;
    script.whos[0] = '\0';
    script.keys = keys;
    script.at = 0;
    menu_game.vm.abort = menu_game.vm.halt = false;
    cok_ecl *vm = &menu_game.vm;
    memset(vm->code, 0, sizeof vm->code);
    memcpy(vm->code, code, sizeof code);
    cok_ecl_status status = cok_ecl_run(vm, COK_ECL_BASE);
    script.keys = "";
    return status;
}

static void test_list_area_who(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; WHO's Escape and the mouse not checked");
        return;
    }
    list52_party(6);
    menu_game.mouse.on = true;
    char name[16];
    /* Escape takes the member shown (2), its name logged, moving kept. */
    menu_game.moving = true;
    CHECK(who52_run(2, "\x1b") == COK_ECL_OK);
    cok_field_name(R->character, menu_game.party.members[2]->record, name);
    CHECK(menu_game.vm.character == menu_game.party.members[2]->record && menu_game.moving);
    char said[24];
    snprintf(said, sizeof said, "%s;", name);
    CHECK(strcmp(script.whos, said) == 0);
    /* Down (member 3) and Select: 's'. */
    CHECK(who52_run(2, "~Ps") == COK_ECL_OK && menu_game.vm.character == menu_game.party.members[3]->record);
    /* Up from 2 to 1, then Select. */
    CHECK(who52_run(2, "~Hs") == COK_ECL_OK && menu_game.vm.character == menu_game.party.members[1]->record);
    /* A click on row 4 (y 35 + 8 * 4), then Select. */
    click_x = 200;
    click_y = 32 + 8 * 4 + 3;
    CHECK(who52_run(2, "\x01s") == COK_ECL_OK && menu_game.vm.character == menu_game.party.members[4]->record);
    /* The rows' left edge (1bdb:1997): 136, and 8 in mode 0 (a pixel left of it: Select keeps member 2). */
    uint8_t mode = menu_game.vm.mode;
    for (int from_main = 0; from_main < 2; ++from_main)
        for (int in = 0; in < 2; ++in) {
            menu_game.vm.mode = from_main ? 0 : 4;
            click_x = (int16_t)((from_main ? 7 : 135) + in);
            CHECK(who52_run(2, "\x01s") == COK_ECL_OK);
            CHECK(menu_game.vm.character == menu_game.party.members[in ? 4 : 2]->record);
        }
    menu_game.vm.mode = mode;
    /* A prompt ("HI") is on the bar before Select, which starts at column 1 + the prompt with its blank: a click at
     * x 72 is on Select after "HI " (32-80) and past it after the empty one's blank (16-64), at x 20 the other way
     * round; what is not Select picks nothing and the keys run out. */
    static const uint8_t hi[] = {0x20, 0x90, 0x00};
    click_y = 190;
    for (int given = 0; given < 2; ++given)
        for (int right = 0; right < 2; ++right) {
            click_x = right ? 72 : 20;
            script.prints[0] = '\0';
            CHECK(who52_prompt(2, "~P\x01", hi, given ? sizeof hi : 0) == COK_ECL_OK);
            bool taken = given == right;
            CHECK(menu_game.vm.abort == !taken && (script.whos[0] != '\0') == taken);
            /* Down has moved the selected member itself (6c70:304d), taken or not. */
            CHECK(menu_game.vm.character == menu_game.party.members[3]->record);
        }
    /* The keys out: the run stops there, the member selected and moving as they were, no "who" line. */
    menu_game.moving = true;
    who52_run(2, "");
    CHECK(menu_game.vm.abort && menu_game.moving && script.whos[0] == '\0');
    CHECK(menu_game.vm.character == menu_game.party.members[2]->record);
    menu_game.moving = false;
    menu_game.mouse.on = false;
    script.keys = "";
    script.at = 0;
}

/* The sound's calls of test_sound_calls: the hook writes them into es.calls. */
static void sound_hook(cok_adventure *game, cok_sound_call call, unsigned value, void *context)
{
    (void)game;
    end_script *e = context;
    size_t used = strlen(e->calls);
    snprintf(e->calls + used, sizeof e->calls - used, "%u:%u;", (unsigned)call, value);
}

/* The sound calls of the game's keys and its sounds (54a1): the number of effect 0x0b by variable
 * 0x3a (2023:0030-0050), the log of a sound, the beep (2102:0193) and the two toggles (Alt-S,
 * Alt-T: 0x152, 0x153, the extended key 0xff + the letter) in the demonstration's key test, in
 * queen_read_code, in queen_sound_toggle and with no sound hook. The logs are in es.log, the
 * calls in es.calls. */
static void test_sound_calls(void)
{
    if (!have_assets()) {
        puts("dark queen: DQKAssets not found; the sound calls not checked");
        return;
    }
    static cok_rules rules;
    rules = *R;
    static cok_adventure game;
    cok_keyboard keys = {demo_read, &es, NULL, NULL};
    cok_adventure_hooks hooks = {.sound = sound_hook, .log = end_log, .context = &es,
                                 .key_pending = demo_pending};
    CHECK(cok_adventure_open(&game, &rules, "DQKAssets", &keys, &hooks));
    const cok_drawing *D = cok_adventure_drawing(&game);
    CHECK(D != NULL && D->sound_number != NULL);
    /* 0x0b becomes 0x0e under variable 0x3a 3 and 0x0f under 6; other numbers and looks keep. */
    static const struct { unsigned look, n, want; } numbers[] = {
        {0, 0x0b, 0x0b}, {3, 0x0b, 0x0e}, {6, 0x0b, 0x0f}, {2, 0x0b, 0x0b}, {7, 0x0b, 0x0b},
        {3, 0x0a, 0x0a}};
    for (size_t i = 0; i < sizeof numbers / sizeof numbers[0]; ++i) {
        cok_ecl_store(&game.vm, 0x3a, (uint16_t)numbers[i].look);
        CHECK(D->sound_number(&game, numbers[i].n) == numbers[i].want);
    }
    /* The log keeps the number as it came; the call sends 0x0e. */
    es.log[0] = es.calls[0] = '\0';
    cok_ecl_store(&game.vm, 0x3a, 3);
    cok_arena_sound(&game, 0x0b);
    CHECK(strcmp(es.log, "sound: 11;") == 0 && strcmp(es.calls, "0:14;") == 0);
    /* The beep. */
    es.calls[0] = '\0';
    queen_beep(&game);
    CHECK(strcmp(es.calls, "10:0;") == 0);
    /* The demonstration's key test: Alt-S and Alt-T are sent; another key is not. */
    game.demo = true;
    es.calls[0] = '\0';
    demo_keys("~\x1f");
    game.vm.halt = false;
    D->demo_key(&game);
    CHECK(strcmp(es.calls, "11:0;") == 0 && !game.vm.halt);
    es.calls[0] = '\0';
    demo_keys("~\x14");
    D->demo_key(&game);
    CHECK(strcmp(es.calls, "12:0;") == 0 && !game.vm.halt);
    es.calls[0] = '\0';
    demo_keys("x");
    D->demo_key(&game);
    CHECK(es.calls[0] == '\0' && !game.vm.halt);
    /* queen_read_code: Alt-S first, then 'x' and Alt-T waiting; the code is the last key's, Alt-T
     * (0xc0 + 'T' - 'A'). An empty script reads nothing: below 0, no call. */
    game.demo = false;
    es.calls[0] = '\0';
    demo_keys("~\x1fx~\x14");
    CHECK(queen_read_code(&game) == 0xd3);
    CHECK(strcmp(es.calls, "11:0;12:0;") == 0);
    es.calls[0] = '\0';
    demo_keys("");
    CHECK(queen_read_code(&game) < 0 && es.calls[0] == '\0');
    /* queen_sound_toggle: a click is no toggle; 's' is none; Alt-S is one. */
    queen_input click = {0xff + 'S', true, 0, 0};
    es.calls[0] = '\0';
    CHECK(!queen_sound_toggle(&game, &click) && es.calls[0] == '\0');
    queen_input s = {'s', false, 0, 0};
    CHECK(!queen_sound_toggle(&game, &s) && es.calls[0] == '\0');
    queen_input alt = {0xff + 'S', false, 0, 0};
    CHECK(queen_sound_toggle(&game, &alt) && strcmp(es.calls, "11:0;") == 0);
    cok_adventure_close(&game);
    /* A game with no sound hook: the beep does nothing and does not stop. */
    static cok_adventure quiet;
    cok_adventure_hooks none = {0};
    CHECK(cok_adventure_open(&quiet, &rules, "DQKAssets", &keys, &none));
    queen_beep(&quiet);
    cok_adventure_close(&quiet);
}

int main(void)
{
    test_wilderness();
    test_layout_distance();
    test_relayout_side();
    test_fallen_bodies();
    test_fallen_again();
    test_fallen_nine();
    test_tables();
    test_combat_tables();
    test_magic_ids();
    test_hit_points();
    test_experience();
    test_party_again();
    test_added();
    test_loaded_icons();
    test_join_icons();
    test_battle_icons();
    test_loaded_slots();
    test_combat_frame();
    test_combat_panel();
    test_round_start_queen();
    test_turn_dispatch();
    test_round_end();
    test_demo_key();
    test_sound_calls();
    test_demo_battle();
    test_auto_seed_line();
    test_timer_walk();
    test_tails_timers_camp();
    test_timers_past_fifty_three();
    test_tails_party_row();
    test_command_menu_items();
    test_command_turn();
    test_command_menu_text();
    test_command_menu_keys();
    test_combat_menu_areas();
    test_command_move();
    test_command_aim();
    test_command_aim_manual();
    test_command_aim_manual_mouse();
    test_manual_controls_full();
    test_command_menu_quick_speed();
    test_command_menu_auto();
    test_arena_say();
    test_member_say();
    test_bandage();
    test_alt_x();
    test_roster_icon();
    test_yell();
    test_racial_effects();
    test_view_combat();
    test_view_items_combat();
    test_spell_usable();
    test_spell_list();
    test_spell_list_long();
    test_list_scroll();
    test_list_scroll_mouse();
    test_list_scroll_held();
    test_click_then_key();
    test_memo_left();
    test_memo_sort();
    test_memo_table();
    test_memo_memorize();
    test_memo_menu();
    test_campcast_list();
    test_campcast_last_pick();
    test_campcast_lose();
    test_campcast_refusal();
    test_campcast_touch();
    test_campcast_targets();
    test_campcast_index();
    test_campcast_disease();
    test_campcast_every_id();
    test_memo_list();
    test_memo_learn();
    /* part 50a: Use an item (the potions, the charges, the map, Nothing Happens, the combat-only item, the refusals, the scrolls) */
    test_use_potions();
    test_use_charges();
    test_use_map();
    test_use_nothing();
    test_use_combat_only();
    test_use_refused();
    test_use_scroll();
    test_use_scroll_unread();
    test_use_scroll_oops();
    test_use_map_all();
    test_use_battle_abort();
    test_use_battle_scroll();
    test_use_list_changed();
    test_use_battle_redraw();
    test_use_heading();
    test_use_scroll_spells();
    test_use_slips();
    /* part 41a: Sell and Id in the shop's Items */
    test_sell_prices();
    test_sell_overload();
    test_sell_last_and_bar();
    test_vault_deposit();
    test_vault_deposit_readied();
    test_vault_deposit_full();
    test_vault_full_text();
    test_vault_deposit_marked();
    test_vault_prompts();
    test_vault_money();
    test_vault_drop_modes();
    test_sell_marked_scroll();
    test_identify_money();
    test_sell_texts();
    test_identify_texts();
    test_sheet_signed_words();
    /* part 50b: the items' powers (86b8:16f7) */
    test_power_mage_levels();
    test_power_mage_off();
    test_power_strength();
    test_power_none();
    test_power_camp_gaze();
    test_power_put_by();
    test_power_levels_put_by();
    test_use_command_bar();
    test_power_battle_gaze();
    test_use_command_redraw();
    test_power_levels_selected();
    test_power_modify_hammer();
    /* part 46b: Scribe and Display */
    test_scribe_rows();
    test_scribe_scribe();
    test_scribe_walks();
    test_scribe_display();
    test_cast_command();
    test_cast_targets();
    test_command_aim_empty();
    test_stale_revealed();
    test_cast_forget();
    test_direction_picture();
    test_burst();
    test_flight_burst();
    test_flight_frames();
    test_meteor_frames();
    test_flight_bursts();
    test_pending_cast();
    test_pending_act();
    test_cast_kinds();
    test_pass_draw();
    test_bar_message_place();
    test_text_delay_state();
    test_moves_left_text();
    test_battle_clear();
    test_battle_text();
    test_battle_bar();
    test_battle_waits();
    test_computer_keys();
    test_rest_subtract();
    test_rest_minutes();
    test_rest_menu();
    test_rest_five_minutes();
    test_rest_month_carry();
    test_rest_day();
    test_rest_interrupted();
    test_rest_stop();
    test_rest_messages();
    test_rest_moons();
    test_rest_learn_ticks();
    /* Part 45b: learning at rest. */
    test_study_timer();
    test_study_levels();
    test_study_scroll_first();
    test_study_scribe_measured();
    test_study_inactive();
    test_study_walk();
    test_study_scrolls_measured();
    test_study_mark_alone();
    test_study_use_up();
    test_study_no_learning();
    test_study_longest();
    test_rest_picture();
    test_rest_encamp_entry();
    test_rest_keys_out();
    test_member_keys();
    test_camp_seam();
    test_camp_spell_text();
    /* Part 47a: the camp's Fix (queen_camp.c). */
    test_fix_nothing();
    test_fix_minutes();
    test_fix_dice_pool();
    test_fix_heal();
    test_fix_stone();
    test_fix_poison_raise();
    test_fix_raise_shares();
    test_fix_restoration();
    test_fix_curse_sight();
    test_fix_interrupted();
    test_fix_green_fire();
    test_fix_druid_dice();
    test_fix_remove_curse_mage();
    test_fix_walk_members();
    test_fix_first_times();
    test_fix_high_dice();
    test_fix_second_times();
    test_fix_used_up();
    test_fix_cure_ends();
    test_fix_healed_no_sight();
    test_fix_second_green_fire();
    test_fix_encamp_key();
    test_overland_keys();
    test_overland_areas();
    test_overland_modes();
    test_overland_unset();
    test_overland_redraw();
    test_overland_picture();
    test_overland_program9();
    test_script_damage_all();
    test_script_damage_selected();
    test_script_damage_random();
    test_script_damage_blows();
    test_script_hurt();
    test_script_lost();
    test_script_keys_out();
    test_script_spell();
    test_script_spell_inactive();
    test_script_add_npc();
    /* Part 52b. */
    test_menu52_area();
    test_list_area_edges();
    test_list_area_menus();
    test_list_area_tables();
    test_list_area_redraw();
    test_list_area_order();
    test_list_area_camp();
    test_list_area_who();
    test_menu52_inv();
    test_menu52_print();
    test_menu52_lost();
    puts("dark queen tests passed");
    return 0;
}
