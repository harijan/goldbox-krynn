#define _POSIX_C_SOURCE 200809L /* mkdtemp */

/* The panel beside the screen (companion.h) and the explored squares it
 * maps (explored.h), without a window. With a folder as its argument it
 * also saves each panel it draws there as a BMP, to look at. The parties
 * are the shipped games' saved ones; a game whose files are not there is
 * skipped, saying so. */
#include "arena.h"
#include "camp.h"
#include "companion.h"
#include "test_temp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

enum { W = COK_COMPANION_WIDTH, H = COK_COMPANION_HEIGHT };

static const char *pictures;

static void save_picture(const cok_companion *c, const char *name)
{
    if (pictures == NULL) return;
    static uint8_t packed[W * H / 2];
    for (size_t i = 0; i < sizeof packed; ++i)
        packed[i] = (uint8_t)(c->pixels[2 * i] << 4 | c->pixels[2 * i + 1]);
    cok_image image = {.width = W, .height = H, .pixels = packed};
    char path[600];
    snprintf(path, sizeof path, "%s/%s.bmp", pictures, name);
    CHECK(cok_image_bmp(&image, path) == COK_IMAGE_OK);
}

static int no_key(void *context)
{
    (void)context;
    return -1;
}

static size_t coloured(const cok_companion *c, uint8_t colour)
{
    size_t n = 0;
    for (size_t i = 0; i < sizeof c->pixels; ++i) n += c->pixels[i] == colour;
    return n;
}

static const cok_companion_hit *find_hit(const cok_companion *c, cok_companion_action action, int a,
                                         int b)
{
    for (size_t i = 0; i < c->hit_count; ++i)
        if (c->hits[i].action == action && c->hits[i].a == a && c->hits[i].b == b)
            return &c->hits[i];
    return NULL;
}

/* Draw, then click the middle of the part that does action a, b. */
static bool click(cok_companion *c, cok_companion_action action, int a, int b, bool many)
{
    cok_companion_draw(c);
    const cok_companion_hit *h = find_hit(c, action, a, b);
    return h != NULL && cok_companion_click(c, h->x + h->w / 2, h->y + h->h / 2, many);
}

/* A map of 16 by 16 squares, no walls but those set. */
static void wall(cok_view *view, unsigned dir, int x, int y, uint8_t type, uint8_t way)
{
    size_t at = (size_t)y * 16 + (size_t)x;
    uint8_t *b = &view->map[(dir == 0 || dir == 2 ? 0 : 0x100) + at];
    *b = (uint8_t)(dir == 0 || dir == 4 ? (*b & 0x0f) | type << 4 : (*b & 0xf0) | type);
    unsigned shift = dir; /* two bits a side, west highest */
    view->map[0x300 + at] =
        (uint8_t)((view->map[0x300 + at] & ~(3u << shift)) | (unsigned)way << shift);
}

static void test_explored(void)
{
    cok_view view = {.shape = &cok_rules_champions.view};
    cok_explored e = {0};
    CHECK(cok_explored_at(&e, 1, 2, 5, 5) == 0);
    /* North from 5,8: three squares on, and those beside each. */
    wall(&view, 2, 5, 7, 3, 0); /* but the one behind a wall */
    cok_explored_see(&e, &view, 1, 2, 5, 8, 0);
    CHECK(e.count == 1);
    CHECK(cok_explored_at(&e, 1, 2, 5, 8) == (COK_EXPLORED_SEEN | COK_EXPLORED_VISITED));
    for (int y = 5; y <= 7; ++y) CHECK(cok_explored_at(&e, 1, 2, 5, y) == COK_EXPLORED_SEEN);
    CHECK(cok_explored_at(&e, 1, 2, 5, 4) == 0 && cok_explored_at(&e, 1, 2, 5, 9) == 0);
    CHECK(cok_explored_at(&e, 1, 2, 4, 7) == COK_EXPLORED_SEEN);
    CHECK(cok_explored_at(&e, 1, 2, 6, 7) == 0 && cok_explored_at(&e, 1, 2, 6, 6) != 0);
    CHECK(cok_explored_at(&e, 1, 3, 5, 8) == 0 && cok_explored_at(&e, 2, 2, 5, 8) == 0);
    /* A wall ahead hides what is past it, a door too; the edge ends it. */
    wall(&view, 2, 10, 10, 4, 1);
    cok_explored_see(&e, &view, 1, 3, 10, 10, 2);
    CHECK(cok_explored_at(&e, 1, 3, 11, 10) == 0 && cok_explored_at(&e, 1, 3, 10, 9) != 0);
    cok_explored_see(&e, &view, 1, 3, 15, 0, 2);
    cok_explored_see(&e, &view, 1, 3, 16, 3, 0); /* off the map: nothing */
    CHECK(cok_explored_at(&e, 1, 3, 15, 0) != 0 && cok_explored_at(&e, 1, 3, 0, 0) == 0);
    CHECK(cok_explored_at(&e, 1, 3, 16, 3) == 0 && cok_explored_at(&e, 1, 3, 15, 3) == 0);

    char dir[512], path[600], name[700];
    CHECK(test_temp_dir(dir, sizeof dir, "companion") != NULL);
    snprintf(path, sizeof path, "%s/SAVGAMA.DAT", dir);
    CHECK(cok_explored_write(&e, path));
    cok_explored back = {0};
    CHECK(cok_explored_read(&back, path) && back.count == 2);
    for (size_t i = 0; i < 2; ++i) {
        CHECK(back.areas[i].map == e.areas[i].map);
        CHECK(memcmp(back.areas[i].squares, e.areas[i].squares, 256) == 0);
    }
    /* A file cut short or none: no squares, rather than another game's. */
    cok_explored_path(path, name, sizeof name);
    CHECK(truncate(name, 300) == 0);
    CHECK(!cok_explored_read(&back, path) && back.count == 0);
    CHECK(unlink(name) == 0);
    cok_explored_see(&back, &view, 1, 2, 5, 8, 0);
    CHECK(!cok_explored_read(&back, path) && back.count == 0);
    CHECK(rmdir(dir) == 0);
    cok_explored_clear(&e);
}

typedef struct {
    const cok_rules *rules;
    const char *name, *assets, *saved;
    unsigned file, map;
    int x, y;
    /* The rest in the area as it starts: the squares where it is safe, and
     * those where it is interrupted at chance % each minutes. */
    unsigned safe, risk, chance, minutes;
} sample;

static bool present(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* The bytes of every member, summed up: what drawing must not change. */
static uint32_t party_sum(const cok_adventure *game)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < game->party.count; ++i)
        for (size_t k = 0; k < COK_CHARACTER_MAX; ++k)
            sum = sum * 31 + game->party.members[i]->record[k];
    return sum;
}

/* How safe a rest is, by the area's own script, which must change nothing;
 * and the spells to memorize. */
static void test_rest(cok_adventure *game, cok_companion *c, const sample *s)
{
    static cok_ecl kept, trial, was;
    cok_ecl *vm = &game->vm;
    kept = *vm;
    CHECK(cok_companion_rest_on(game, &trial, s->x, s->y).kind == COK_COMPANION_REST_UNKNOWN);
    size_t size;
    uint8_t *data = cok_adventure_record(game, s->rules->archives.ecl, s->file, (uint8_t)s->map, &size);
    CHECK(data != NULL && cok_ecl_load(vm, data, size) == COK_ECL_OK);
    free(data);
    CHECK(cok_ecl_start(vm, true) == COK_ECL_OK);
    unsigned safe = 0, risk = 0;
    int width = (int)cok_explored_width(&game->view), height = (int)cok_explored_height(&game->view);
    was = *vm;
    uint32_t sum = party_sum(game);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            cok_companion_rest r = cok_companion_rest_on(game, &trial, x, y);
            if (r.kind == COK_COMPANION_REST_SAFE && safe == 0) /* one of them visited */
                cok_explored_see(game->explored, &game->view, (uint8_t)s->file, (uint8_t)s->map, x, y, 0);
            safe += r.kind == COK_COMPANION_REST_SAFE;
            if (r.kind == COK_COMPANION_REST_RISK && r.chance == s->chance && r.minutes == s->minutes)
                ++risk;
        }
    CHECK(safe == s->safe && risk == s->risk);
    cok_companion_draw(c);
    CHECK(memcmp(&was, vm, sizeof was) == 0 && party_sum(game) == sum);
    /* The squares visited that are safe, and only they, are green. */
    unsigned green = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            green += (cok_explored_at(game->explored, (uint8_t)s->file, (uint8_t)s->map, x, y) &
                      COK_EXPLORED_VISITED) != 0 &&
                     cok_companion_rest_on(game, &trial, x, y).kind == COK_COMPANION_REST_SAFE;
    CHECK((coloured(c, 2) > 0) == (green > 0) && (green > 0) == (s->safe > 0));
    /* In camp, what the script set; it is not run again. */
    vm->mode = 2;
    cok_ecl_set_var(vm, COK_VAR_REST_EVERY, 1);
    cok_ecl_set_var(vm, COK_VAR_REST_CHANCE, 100);
    CHECK(cok_companion_rest_on(game, &trial, 0, 0).kind == COK_COMPANION_REST_NEVER);
    vm->mode = 4;
    /* A script that never ends, and one that does more than set variables. */
    vm->vectors[2] = 0x8014;
    const uint8_t loop[] = {COK_ECL_GOTO, COK_ECL_WORD, 0x14, 0x80};
    memcpy(vm->code + 0x14, loop, sizeof loop);
    CHECK(cok_companion_rest_on(game, &trial, 0, 0).kind == COK_COMPANION_REST_UNKNOWN);
    vm->code[0x14] = COK_ECL_COMBAT;
    CHECK(cok_companion_rest_on(game, &trial, 0, 0).kind == COK_COMPANION_REST_UNKNOWN);
    vm->code[0x14] = COK_ECL_EXIT;
    CHECK(cok_companion_rest_on(game, &trial, 0, 0).kind == COK_COMPANION_REST_NEVER);

    /* A spell marked to memorize, and the time as the camp has it. */
    const cok_character_layout *L = s->rules->character;
    cok_character *mage = NULL;
    unsigned ready, waiting, minutes, more;
    for (size_t i = 0; i < game->party.count && mage == NULL; ++i) {
        cok_companion_spells_of(game, game->party.members[i], &ready, &waiting, &minutes);
        if (ready > 1) mage = game->party.members[i];
    }
    if (s->rules != &cok_rules_dark_queen) CHECK(mage != NULL); /* hers have none */
    if (mage != NULL) {
        CHECK(waiting == 0 && minutes == 0);
        uint8_t *m = mage->record + cok_field_offset(L, COK_FIELD_MEMORIZED);
        for (size_t i = 0; i < cok_field_count(L, COK_FIELD_MEMORIZED); ++i)
            if (m[i] != 0) m[i] |= 0x80;
        cok_companion_spells_of(game, mage, &more, &waiting, &minutes);
        CHECK(more == 0 && waiting == ready && minutes == cok_camp_preparation(mage, s->rules));
        cok_ecl_set_var(vm, COK_VAR_NO_MAGIC, 1);
        cok_ecl_set_var_at(vm, COK_VAR_MOONS, 0, 1);
        cok_ecl_set_var_at(vm, COK_VAR_MOONS, 1, 3);
        cok_ecl_set_var_at(vm, COK_VAR_MOONS, 2, 0);
        cok_companion_draw(c);
        char name[64];
        snprintf(name, sizeof name, "%s-status", s->name);
        save_picture(c, name);
        for (size_t i = 0; i < cok_field_count(L, COK_FIELD_MEMORIZED); ++i) m[i] &= 0x7f;
    }
    *vm = kept;
}

static void test_game(const sample *s)
{
    if (!present(s->assets) || !present(s->saved)) {
        printf("companion: %s or %s not found; %s not checked\n", s->assets, s->saved, s->name);
        return;
    }
    static cok_adventure game;
    memset(&game, 0, sizeof game);
    cok_keyboard keys = {no_key, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    CHECK(cok_adventure_open(&game, s->rules, s->assets, &keys, &hooks));
    cok_explored explored = {0};
    game.explored = &explored;
    static cok_companion c;
    memset(&c, 0, sizeof c);
    cok_companion_draw(&c); /* no game yet */
    CHECK(coloured(&c, 0) == sizeof c.pixels);
    c.game = &game;
    cok_companion_draw(&c); /* no party: a word, and no map or arrow */
    CHECK(coloured(&c, 7) > 0 && coloured(&c, 10) == 0 && coloured(&c, 15) == 0);
    CHECK(cok_adventure_load_file(&game, s->saved));
    CHECK(game.party.count > 0);
    const cok_character_layout *L = s->rules->character;
    cok_ecl *vm = &game.vm;
    char name[64];

    /* In a 3D area. */
    size_t size;
    vm->file = (uint8_t)s->file;
    uint8_t *data = cok_adventure_record(&game, s->rules->archives.geo, s->file, (uint8_t)s->map, &size);
    CHECK(data != NULL);
    CHECK(s->rules->drawing == COK_DRAWING_DARK_QUEEN ? cok_view_set_geo(&game.view, data, size)
                                                      : cok_view_set_map(&game.view, data, size));
    free(data);
    cok_ecl_set_var(vm, COK_VAR_MAP, (uint16_t)s->map);
    cok_ecl_set_var(vm, COK_VAR_3D, 1);
    vm->mode = 4;
    vm->map_x = (int8_t)s->x;
    vm->map_y = (int8_t)s->y;
    vm->direction = 0;
    /* A walk: on where the way is open, else turning right. */
    for (int step = 0; step < 400; ++step) {
        cok_adventure_explore(&game);
        int x = vm->map_x, y = vm->map_y;
        cok_view_step(vm->direction, &x, &y);
        if (step % 7 == 6 || cok_view_passage(&game.view, vm->direction, vm->map_x, vm->map_y) == 0 ||
            !cok_view_inside(&game.view, x, y)) {
            vm->direction = (uint8_t)((vm->direction + 2) % 8);
        } else {
            vm->map_x = (int8_t)x;
            vm->map_y = (int8_t)y;
        }
    }
    CHECK(explored.count == 1);
    uint8_t *r = game.party.members[0]->record;
    cok_effect *effect = calloc(1, sizeof *effect);
    CHECK(effect != NULL);
    *effect = (cok_effect){.id = 1, .duration = 75, .next = game.party.members[0]->effects};
    game.party.members[0]->effects = effect;
    uint32_t seed = vm->seed, sum = party_sum(&game);
    cok_companion_draw(&c);
    snprintf(name, sizeof name, "%s-map", s->name);
    save_picture(&c, name);
    CHECK(vm->seed == seed && party_sum(&game) == sum);
    CHECK(coloured(&c, 15) > 100 && coloured(&c, 8) > 100); /* walls and squares walked */
    CHECK(coloured(&c, 13) > 20);                           /* the effect */
    CHECK(c.hit_count == 0);                                /* no cheats: nothing to click */

    test_rest(&game, &c, s);

    int32_t need;
    bool may;
    cok_field_set32(L, r, COK_FIELD_EXPERIENCE, 1);
    cok_companion_experience(s->rules, r, &need, &may);
    CHECK(need > 1 && !may);
    cok_field_set32(L, r, COK_FIELD_EXPERIENCE, (uint32_t)need - 1);
    cok_companion_experience(s->rules, r, &need, &may);
    CHECK(!may);
    cok_field_set32(L, r, COK_FIELD_EXPERIENCE, (uint32_t)need);
    cok_companion_experience(s->rules, r, &need, &may);
    CHECK(may);

    /* Cheats: only at the adventure's menu. */
    c.cheats = true;
    int x = vm->map_x, y = vm->map_y;
    CHECK(!click(&c, COK_COMPANION_TELEPORT, 0, 0, false) && !cok_companion_teleport(&game, 1, 2));
    CHECK(vm->map_x == x && vm->map_y == y);
    game.at_commands = true;
    cok_companion_draw(&c);
    const cok_companion_hit *map = find_hit(&c, COK_COMPANION_TELEPORT, 0, 0);
    CHECK(map != NULL && c.map_pitch >= 5);
    CHECK(cok_companion_click(&c, map->x + 2 * c.map_pitch + 1, map->y + 3 * c.map_pitch + 1, false));
    CHECK(vm->map_x == c.map_left + 2 && vm->map_y == c.map_top + 3);
    CHECK(vm->square == cok_view_square(&game.view, vm->map_x, vm->map_y));
    CHECK(vm->ahead == cok_view_wall(&game.view, vm->direction, vm->map_x, vm->map_y));
    CHECK(cok_explored_at(&explored, (uint8_t)s->file, (uint8_t)s->map, vm->map_x, vm->map_y) != 0);
    CHECK(!cok_companion_teleport(&game, -1, 0) && !cok_companion_teleport(&game, 0, 99));
    CHECK(vm->status == COK_ECL_OK);

    /* The editor. */
    CHECK(click(&c, COK_COMPANION_OPEN, 0, 0, false) && c.page == COK_COMPANION_EDIT);
    cok_companion_draw(&c);
    snprintf(name, sizeof name, "%s-edit", s->name);
    save_picture(&c, name);
    uint8_t dexterity = cok_field_u8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_DEXTERITY);
    CHECK(dexterity > 3 && dexterity <= 25);
    CHECK(click(&c, COK_COMPANION_CHANGE, COK_SCORE_DEXTERITY, -1, false));
    CHECK(cok_field_u8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_DEXTERITY) == dexterity - 1);
    for (int i = 0; i < 9; ++i) click(&c, COK_COMPANION_CHANGE, COK_SCORE_DEXTERITY, 1, true);
    CHECK(cok_field_u8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_DEXTERITY) == 25);
    CHECK(!click(&c, COK_COMPANION_CHANGE, COK_SCORE_DEXTERITY, 1, false));
    uint8_t most = cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS),
            base = cok_field_u8(L, r, COK_FIELD_BASE_HIT_POINTS);
    CHECK(click(&c, COK_COMPANION_CHANGE, 8, 1, false)); /* the most hit points */
    CHECK(cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS) == most + 1);
    CHECK(cok_field_u8(L, r, COK_FIELD_BASE_HIT_POINTS) == base + 1);
    click(&c, COK_COMPANION_CHANGE, 7, 1, true); /* the hit points up to them */
    CHECK(cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == most + 1);
    for (int i = 0; i < 30; ++i) click(&c, COK_COMPANION_CHANGE, 8, -1, true);
    CHECK(cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS) == 1);
    CHECK(cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == 1);
    for (int i = 0; i < 5; ++i) click(&c, COK_COMPANION_CHANGE, 8, 1, true);
    CHECK(cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS) == 51);
    uint32_t xp = cok_field_u32(L, r, COK_FIELD_EXPERIENCE);
    CHECK(click(&c, COK_COMPANION_CHANGE, 9, 1, true));
    CHECK(cok_field_u32(L, r, COK_FIELD_EXPERIENCE) == xp + 10000);
    uint16_t gems = cok_field_u16_at(L, r, COK_FIELD_COINS, 5);
    CHECK(click(&c, COK_COMPANION_CHANGE, 15, 1, false));
    CHECK(cok_field_u16_at(L, r, COK_FIELD_COINS, 5) == gems + 10);
    CHECK((find_hit(&c, COK_COMPANION_CHANGE, 10, 1) != NULL) ==
          (s->rules == &cok_rules_champions)); /* silver */
    /* The dead are not raised by their hit points. */
    cok_field_set8(L, r, COK_FIELD_STATUS, 6);
    CHECK(!click(&c, COK_COMPANION_CHANGE, 7, -1, false));
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    CHECK(click(&c, COK_COMPANION_TURN_TO, COK_COMPANION_MAIN, 0, false));

    /* The spells of the first who knows some. */
    bool cast = false;
    for (size_t i = 0; i < game.party.count && i < COK_PARTY_MAX && !cast; ++i) {
        c.page = COK_COMPANION_MAIN;
        CHECK(click(&c, COK_COMPANION_OPEN, (int)i, 0, false));
        if (!click(&c, COK_COMPANION_TURN_TO, COK_COMPANION_SPELLS, 0, false)) continue;
        cast = true;
        cok_companion_draw(&c);
        snprintf(name, sizeof name, "%s-spells", s->name);
        save_picture(&c, name);
        int spell = -1;
        for (size_t k = 0; k < c.hit_count && spell < 0; ++k)
            if (c.hits[k].action == COK_COMPANION_SPELL && c.hits[k].b == 1) spell = c.hits[k].a;
        CHECK(spell > 0);
        const uint8_t *m = game.party.members[i]->record + cok_field_offset(L, COK_FIELD_MEMORIZED);
        size_t bytes = cok_field_count(L, COK_FIELD_MEMORIZED);
        size_t before = 0, after = 0;
        for (size_t k = 0; k < bytes; ++k) before += m[k] == spell;
        CHECK(click(&c, COK_COMPANION_SPELL, spell, 1, false));
        for (size_t k = 0; k < bytes; ++k) after += m[k] == spell;
        CHECK(after == before + 1);
        for (size_t k = 0; k <= before; ++k) CHECK(click(&c, COK_COMPANION_SPELL, spell, -1, false));
        CHECK(!click(&c, COK_COMPANION_SPELL, spell, -1, false));
        for (int k = 0; k < 200; ++k) click(&c, COK_COMPANION_SPELL, spell, 1, false); /* full */
    }
    CHECK(cast);
    c.page = COK_COMPANION_MAIN;

    /* A battle: the last member against the party, the others with it. */
    cok_combat *combat = &game.combat;
    combat->active = true;
    size_t own = game.party.count;
    CHECK(own >= 2 && own <= COK_PARTY_MAX);
    combat->count = 1;
    for (size_t i = 0; i < own; ++i) {
        combat->combatant[i + 1] = (cok_combatant){.size = 1, .character = game.party.members[i]};
        combat->turn[i + 1] = game.party.members[i];
        ++combat->count;
    }
    for (int i = 0; i < 30; ++i) { /* more than fit */
        cok_character *foe = calloc(1, sizeof *foe);
        CHECK(foe != NULL);
        memcpy(foe->record, game.party.members[1]->record, L->size);
        cok_field_set8(L, foe->record, COK_FIELD_HOSTILE, 1);
        cok_field_set8(L, foe->record, COK_FIELD_ACTIVE, i != 3);
        cok_field_set_name(L, foe->record, "Hobgoblin", 9);
        combat->combatant[combat->count++] = (cok_combatant){.size = 1, .character = foe};
    }
    combat->turn_index = 2;
    combat->turn[own + 1] = NULL;
    /* Its map first: the field whole, from the panel's row 11, 4 pixels a
     * cell. Indoors, then on open ground. */
    uint32_t dice = 1;
    CHECK(cok_combat_dungeon(combat, s->rules, &game.view, (int8_t)s->x, (int8_t)s->y, &dice));
    for (unsigned n = 1; n < combat->count; ++n) {
        combat->combatant[n].x = (int8_t)(20 + n % 10);
        combat->combatant[n].y = (int8_t)(8 + n / 10 * 2);
    }
    cok_combatant *big = &combat->combatant[own + 1], *edge = &combat->combatant[own + 2];
    big->size = 4; /* 2 by 2 */
    big->x = 3;
    big->y = 20;
    edge->size = 4; /* past the corner */
    edge->x = COK_COMBAT_WIDTH - 1;
    edge->y = COK_COMBAT_HEIGHT - 1;
    combat->combatant[own + 3].size = 0; /* fallen: not on the map */
    combat->combatant[own + 3].x = 40;
    combat->combatant[own + 3].y = 3;
    combat->cells[3][40] = COK_COMBAT_FLOOR;
    combat->view_x = 22;
    combat->view_y = 6;
    sum = party_sum(&game);
    cok_companion_draw(&c);
    CHECK(party_sum(&game) == sum);
    snprintf(name, sizeof name, "%s-field", s->name);
    save_picture(&c, name);
#define FIELD_AT(cx, cy, i, j) c.pixels[(11 + (cy) * 4 + (j)) * COK_COMPANION_WIDTH + (cx) * 4 + (i)]
    CHECK(FIELD_AT(21, 8, 0, 0) == 11 && FIELD_AT(22, 8, 1, 1) == 15); /* a member; whose turn */
    CHECK(FIELD_AT(3, 20, 0, 0) == 12 && FIELD_AT(4, 21, 2, 2) == 12 &&
          FIELD_AT(3, 20, 3, 3) == 12 && FIELD_AT(4, 21, 3, 3) != 12); /* 2 by 2, in one piece */
    CHECK(FIELD_AT(49, 24, 0, 0) == 12 && FIELD_AT(0, 25, 0, 0) != 12); /* cut at the edge */
    CHECK(FIELD_AT(40, 3, 1, 1) == 8);
    CHECK(FIELD_AT(21, 5, 3, 3) == 14 && FIELD_AT(28, 12, 3, 3) == 14); /* the screen's frame */
    CHECK(coloured(&c, 7) > 1000);                                     /* walls */
    CHECK(c.hit_count == 1); /* its table; no editing in a battle */
    combat->view_x = combat->view_y = -3; /* the frame partly off the map */
    cok_combat_wilderness(combat, s->rules, 4, true, &dice);
    combat->cells[2][2] = s->rules->fight.under_tiles != NULL ? s->rules->fight.under_tiles[0]
                                                              : s->rules->fight.cloud_tile;
    combat->cells[24][0] = 0xff; /* no terrain value */
    cok_companion_draw(&c);
    snprintf(name, sizeof name, "%s-ground", s->name);
    save_picture(&c, name);
    CHECK(coloured(&c, 2) > 200 && FIELD_AT(2, 2, 1, 1) == 5 && FIELD_AT(0, 24, 1, 1) == 0);
    size_t water = 0;
    for (int i = 0; i < 100 * COK_COMPANION_WIDTH; ++i)
        water += c.pixels[11 * COK_COMPANION_WIDTH + i] == 9;
    CHECK((water > 500) == (s->rules != &cok_rules_champions)); /* the river */
#undef FIELD_AT
    /* The table, and back. */
    CHECK(click(&c, COK_COMPANION_BATTLE, 1, 0, false));
    cok_companion_draw(&c);
    snprintf(name, sizeof name, "%s-battle", s->name);
    save_picture(&c, name);
    CHECK(coloured(&c, 12) > 500 && coloured(&c, 2) == 0);
    CHECK(c.hit_count == 1);
    CHECK(click(&c, COK_COMPANION_BATTLE, 0, 0, false) && !c.battle_table);
    for (unsigned n = (unsigned)own + 1; n < combat->count; ++n) {
        free(combat->combatant[n].character);
        combat->combatant[n].character = NULL;
    }
    memset(combat->turn, 0, sizeof combat->turn);
    combat->active = false;
    combat->count = 0;

    cok_adventure_close(&game);
    cok_explored_clear(&explored);
}

/* The squares go with a saved game: written with it, taken back when it is
 * loaded, forgotten where it has none. */
static void test_saved(void)
{
    if (!present("SAVE/SAVGAMA.DAT")) {
        puts("companion: SAVE/SAVGAMA.DAT not found; its explored squares not checked");
        return;
    }
    static cok_adventure game;
    memset(&game, 0, sizeof game);
    cok_keyboard keys = {no_key, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {0};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    CHECK(cok_adventure_load_file(&game, "SAVE/SAVGAMA.DAT"));
    char path[600], name[700];
    CHECK(test_temp_dir(game.save_dir, sizeof game.save_dir, "companion") != NULL);
    snprintf(path, sizeof path, "%s/SAVGAMC.DAT", game.save_dir);
    cok_explored_path(path, name, sizeof name);
    CHECK(cok_camp_save_game(&game, 'C'));
    CHECK(present(path) && !present(name)); /* none kept: no file more */
    cok_explored explored = {0};
    game.explored = &explored;
    CHECK(cok_camp_save_game(&game, 'C') && present(name));
    cok_explored_see(&explored, &game.view, 1, 9, 4, 4, 0);
    CHECK(cok_camp_save_game(&game, 'C'));
    cok_explored_clear(&explored);
    cok_party_free(&game.party);
    CHECK(cok_adventure_load_file(&game, path));
    CHECK(cok_explored_at(&explored, 1, 9, 4, 4) != 0);
    cok_party_free(&game.party);
    CHECK(unlink(name) == 0);
    CHECK(cok_adventure_load_file(&game, path));
    CHECK(explored.count == 0);
    char command[700];
    snprintf(command, sizeof command, "rm -r '%s'", game.save_dir);
    CHECK(system(command) == 0);
    cok_adventure_close(&game);
    cok_explored_clear(&explored);
}

int main(int argc, char **argv)
{
    if (argc > 1) pictures = argv[1];
    test_explored();
    static const sample samples[] = {
        {&cok_rules_champions, "champions", "COKAssets", "SAVE/SAVGAMA.DAT", 1, 32, 8, 8,
         4, 252, 15, 480},
        {&cok_rules_death_knights, "death-knights", "DKKAssets", "DKKAssets/SAVE/SAVGAMA.PTY", 1, 32,
         7, 7, 55, 201, 40, 25},
        {&cok_rules_dark_queen, "dark-queen", "DQKAssets", "DQKAssets/SAVE/SAVGAMA.QSV", 1, 10, 7, 7,
         0, 784, 1, 1270},
    };
    for (size_t i = 0; i < sizeof samples / sizeof *samples; ++i) test_game(&samples[i]);
    test_saved();
    puts("companion: ok");
    return 0;
}
