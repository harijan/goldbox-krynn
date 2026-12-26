#define _POSIX_C_SOURCE 200809L /* mkdtemp, symlink */
#include "dark_queen.h"
#include "hlib.h"
#include "arena.h"
#include "monster.h"
#include "queen.h"
#include "queen_shop.h"
#include "queen_vault.h"
#include "queen_view.h"
#include "effect.h"

#include "camp.h"
#include "shop.h"
#include "treasure.h"
#include "round.h"
#include "ecl.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test_temp.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

/* Keys from a string; \x01 stands for the 0 that starts an extended key. */
typedef struct {
    const char *keys;
    size_t at, length;
    char log[8192];
} script;

/* The screen when the last key was read. */
static uint8_t shown[40 * 4 * 200];
static const cok_picture *watched;

/* Whether the menu reading the last key animates the small picture. */
static bool read_animating;
static const cok_adventure *reading;

static int scripted(void *context)
{
    script *s = context;
    if (watched != NULL) memcpy(shown, watched->pixels, sizeof shown);
    if (reading != NULL) read_animating = reading->menu_animates;
    if (s->at == s->length) return -1;
    char c = s->keys[s->at++];
    return c == 1 ? 0 : (unsigned char)c;
}

static void log_line(cok_adventure *game, const char *kind, const char *text, void *context)
{
    (void)game;
    script *s = context;
    size_t used = strlen(s->log);
    snprintf(s->log + used, sizeof s->log - used, "%s: %s;", kind, text);
}

static void unported(cok_adventure *game, void *context)
{
    script *s = context;
    size_t used = strlen(s->log);
    snprintf(s->log + used, sizeof s->log - used, "[%s];", cok_ecl_opcode_name(game->vm.rules, game->vm.opcode));
}

static script s;
static cok_adventure game;

/* The delays of the speed times 3 ms, a typed character's (1521:042e). */
static unsigned typed;

static void delayed(cok_adventure *g, unsigned ms, void *context)
{
    (void)context;
    if (ms == g->speed * 3u) ++typed;
}

static void open_game(void)
{
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .unported = unported, .delay = delayed,
                                 .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    watched = &game.screen;
}

static void reset(const char *k)
{
    cok_party_free(&game.party);
    cok_pool_free(&game.pool);
    game.vm.character = game.vm.saved_character = NULL;
    game.vm.restore_character = false;
    game.combat_stub = COK_COMBAT_UNPORTED;
    memset(game.vm.mem4b00, 0, sizeof game.vm.mem4b00);
    memset(game.vm.mem7c00, 0, sizeof game.vm.mem7c00);
    game.vm.mode = 4;
    game.vm.mem4b00[0xe6] = 1;
    game.vm.mem7c00[0x2e1] = 0xff; /* no portrait */
    /* Records 0 held with no pictures: the 3D shops here, in ECL1, which
     * has no HEAD1.DAX, show the portrait last shown, 0 and 0, as
     * nothing. */
    cok_adventure_forget_portrait(&game);
    game.head_id = game.body_id = game.portrait_head = game.portrait_body = 0;
    game.vm.file = 1;
    game.monsters = game.undead = 0;
    game.monsters_loaded = false;
    game.icon_slot = 8;
    game.sprite_loaded = game.closeup_shown = game.sprite_shown = false;
    game.picture_shown = false;
    game.quit = false;
    s.keys = k;
    s.at = 0;
    s.length = strlen(k);
    s.log[0] = '\0';
    game.input_ended = false;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
}

/* Run one instruction: code bytes, then EXIT. */
static cok_ecl_status run(const uint8_t *code, size_t length)
{
    memset(game.vm.code, 0, sizeof game.vm.code);
    memcpy(game.vm.code, code, length);
    game.vm.size = length + 1;
    game.vm.depth = 0;
    return cok_ecl_run(&game.vm, COK_ECL_BASE);
}

#define RUN(...) run((const uint8_t[]){__VA_ARGS__}, sizeof (const uint8_t[]){__VA_ARGS__})

static cok_character *member(const char *name, uint8_t movement)
{
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    c->record[0] = (uint8_t)strlen(name);
    memcpy(c->record + 1, name, strlen(name));
    c->record[0x198] = movement;
    c->record[0x189] = 1;
    CHECK(cok_party_add(&game.party, &cok_rules_champions, c));
    ++game.vm.mem7c00[0x33e];
    return c;
}

/* Monster id of MON1CHA as cok_monster_read reads it: the record's first
 * 409 bytes, but for the far pointers to the effects, the items, the next
 * record and the combat record, which are cleared; the readied items'
 * slots (+0x147) are kept. Returns the record's bytes (free them). */
static uint8_t *check_read(uint8_t id)
{
    size_t size = 0;
    bool no_file;
    uint8_t *data = cok_adventure_find_record(&game, "MON1CHA", id, &size, &no_file);
    CHECK(data != NULL && size >= 409);
    cok_character read;
    CHECK(cok_monster_read(&game, id, &read));
    for (size_t i = 0; i < 409; ++i) {
        bool pointer = (i >= 0xe3 && i < 0xe7) || (i >= 0x143 && i < 0x147) ||
                       (i >= 0x17f && i < 0x187);
        CHECK(read.record[i] == (pointer ? 0 : data[i]));
    }
    cok_character_free(&read);
    return data;
}

static void test_load_monster(void)
{
    reset("");
    member("KAL", 12);
    /* LOAD MONSTER 9 3 12: three goblins with the hobgoblins' icons. */
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 9, 0, 3, 0, 12) == COK_ECL_OK);
    CHECK(strstr(s.log, "monster: 3 GOBLIN, icon 12 in slot 8;") != NULL);
    CHECK(game.party.count == 4 && game.vm.mem7c00[0x33e] == 1);
    CHECK(game.monsters == 3 && game.icon_slot == 9 && game.monsters_loaded);
    CHECK(game.icons[8][0].pixels != NULL && game.icons[8][1].pixels != NULL);
    cok_character *first = game.party.members[1], *copy = game.party.members[3];
    CHECK(first->record[0x137] == 8 && copy->record[0x137] == 8);
    /* The record read (check_read); the skeleton's has an effects pointer. */
    uint8_t *data = check_read(26);
    CHECK(data[0xe3] != 0);
    free(data);
    CHECK(first->record[0x197] == 4 && first->record[0x62] == 4);
    /* The copies hold the first one's items in the reverse order. */
    CHECK(first->item_count == 2 && copy->item_count == 2);
    CHECK(memcmp(first->items[0], copy->items[1], COK_ITEM_SIZE) == 0);
    CHECK(memcmp(first->items[1], copy->items[0], COK_ITEM_SIZE) == 0);
    CHECK(first->items[0][0x2e] != first->items[1][0x2e]);
    /* So do its effects: the skeleton's are 0x60 0x61 0x62 0x64 0x65. */
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 26, 0, 2, 0, 26) == COK_ECL_OK);
    CHECK(game.undead == 1 && game.icon_slot == 10 && game.party.count == 6);
    const cok_effect *e = game.party.members[4]->effects, *f = game.party.members[5]->effects;
    CHECK(e != NULL && e->id == 0x60 && f != NULL && f->id == 0x65);
    while (e->next != NULL) e = e->next;
    CHECK(e->id == 0x65);
    /* A count of 0 loads one; 63 records are the most between
     * CLEARMONSTERS. */
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 8, 0, 0, 0, 8) == COK_ECL_OK);
    CHECK(game.party.count == 7 && game.monsters == 6);
    game.monsters = 62;
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 8, 0, 5, 0, 8) == COK_ECL_OK);
    CHECK(game.party.count == 8 && game.monsters == 63 && game.icon_slot == 12);
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 8, 0, 5, 0, 8) == COK_ECL_OK);
    CHECK(game.party.count == 8 && game.icon_slot == 12);
    CHECK(strstr(s.log, "monster: none, 63 are loaded;") != NULL);
    /* CLEARMONSTERS forgets them but leaves them in the list. */
    game.pool.coins[3] = 7;
    CHECK(RUN(COK_ECL_CLEARMONSTERS) == COK_ECL_OK);
    CHECK(game.monsters == 0 && game.undead == 0 && !game.monsters_loaded);
    CHECK(game.icon_slot == 8 && game.pool.coins[3] == 0 && game.party.count == 8);
}

static void test_difficulty(void)
{
    /* Hit points scale by (d + 1) / 4 as bytes, either at 0 making both 1;
     * a monster on the party's side (KILDIRF, +0x18a 0) is not scaled. */
    static const struct { uint16_t level; uint8_t id, hp; } cases[] = {
        {1, 21, 16}, {2, 21, 24}, {3, 21, 33}, {4, 21, 41}, {5, 21, 49}, {6, 21, 33},
        {0, 21, 33}, {1, 8, 1}, {5, 15, 12},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        reset("");
        member("KAL", 12);
        game.vm.mem4b00[0x1f4] = cases[i].level;
        CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, cases[i].id, 0, 1, 0, 1) == COK_ECL_OK);
        const uint8_t *r = game.party.members[1]->record;
        CHECK(r[0x197] == cases[i].hp && r[0x62] == cases[i].hp);
    }
}

static void test_missing_monster(void)
{
    reset("\r");
    member("KAL", 12);
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 2, 0, 1, 0, 1) == COK_ECL_OK);
    CHECK(game.quit && game.vm.abort && game.party.count == 1);
    CHECK(strstr(s.log, "print: Unable to load monster;quit: to DOS;") != NULL);
    /* An icon slot past the table stops the port. */
    reset("");
    member("KAL", 12);
    game.icon_slot = (uint8_t)cok_icon_slots(&game);
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 8, 0, 1, 0, 8) == COK_ECL_UNDEFINED);
}

/* A copy of COKAssets in a temporary directory, its files linked, but
 * file, which links to another of them, from: an archive whose records
 * are not what the game reads there. game.assets points at it until
 * undamaged. */
static char damaged_dir[256];

static void damage(const char *file, const char *from)
{
    char cwd[1024];
    CHECK(getcwd(cwd, sizeof cwd) != NULL);
    const char *temp = getenv("TMPDIR");
    snprintf(damaged_dir, sizeof damaged_dir, "%s/test_monster-XXXXXX",
             temp != NULL && temp[0] != '\0' ? temp : "/tmp");
    CHECK(mkdtemp(damaged_dir) != NULL);
    DIR *dir = opendir("COKAssets");
    CHECK(dir != NULL);
    for (struct dirent *e; (e = readdir(dir)) != NULL;) {
        if (e->d_name[0] == '.') continue;
        char target[2048], link[512];
        bool replaced = strcmp(e->d_name, file) == 0;
        snprintf(target, sizeof target, "%s/COKAssets/%s", cwd, replaced ? from : e->d_name);
        snprintf(link, sizeof link, "%s/%s", damaged_dir, e->d_name);
        CHECK(symlink(target, link) == 0);
    }
    closedir(dir);
    snprintf(game.assets, sizeof game.assets, "%s", damaged_dir);
}

static void undamage(void)
{
    DIR *dir = opendir(damaged_dir);
    CHECK(dir != NULL);
    for (struct dirent *e; (e = readdir(dir)) != NULL;) {
        if (e->d_name[0] == '.') continue;
        char link[512];
        snprintf(link, sizeof link, "%s/%s", damaged_dir, e->d_name);
        CHECK(unlink(link) == 0);
    }
    closedir(dir);
    CHECK(rmdir(damaged_dir) == 0);
    snprintf(game.assets, sizeof game.assets, "COKAssets");
}

/* The names in the messages of files whose records are not what the game
 * reads there: the archive with another's records, MON1CHA.DAX's of 409
 * bytes, or MON1SPC.DAX's of 9. */
static void test_damaged_files(void)
{
    uint8_t *data;
    /* MON1SPC with whole records: an effect is 9 bytes. */
    reset("");
    member("KAL", 12);
    damage("MON1SPC.DAX", "MON1CHA.DAX");
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 9, 0, 1, 0, 9) == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "MON1SPC record 9 is not whole effects; 4b6d:161b reads past it") !=
          NULL);
    undamage();
    reset("");
    member("KAL", 12);
    damage("MON1ITM.DAX", "MON1CHA.DAX");
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 9, 0, 1, 0, 9) == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "MON1ITM record 9 is not whole items; 4b6d:161b reads past it") !=
          NULL);
    undamage();
    reset("");
    member("KAL", 12);
    damage("MON1CHA.DAX", "MON1SPC.DAX");
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 1, 0, 1, 0, 1) == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "MON1CHA record 1 has 9 bytes; 4b6d:161b copies 409, past it") !=
          NULL);
    undamage();
    /* A longer record (a map of GEO1 as MON1CHA): its first 409 bytes, the
     * combat record's pointer and the movement (+0x198) included, which no
     * monster of the game's sets. */
    reset("");
    damage("MON1CHA.DAX", "GEO1.DAX");
    data = check_read(32);
    CHECK((data[0x183] | data[0x184] | data[0x185] | data[0x186]) != 0 && data[0x198] != 0 &&
          (data[0x17f] | data[0x180] | data[0x181] | data[0x182]) != 0);
    free(data);
    undamage();
    /* LOAD FILES and LOAD PIECES: a map is 1026 bytes; a wall set's
     * record holds whole sets. */
    reset("");
    damage("GEO1.DAX", "MON1CHA.DAX");
    CHECK(RUN(COK_ECL_LOAD_FILES, 0, 9, 0, 0xff, 0, 0xff) == COK_ECL_LOAD_FAILED);
    CHECK(strstr(s.log, "error: GEO1.DAX record 9 is not a map;") != NULL);
    undamage();
    reset("");
    damage("WALLDEF1.DAX", "MON1SPC.DAX");
    CHECK(RUN(COK_ECL_LOAD_PIECES, 0, 1, 0, 0xff, 0, 0xff) == COK_ECL_LOAD_FAILED);
    CHECK(strstr(s.log, "error: WALLDEF1.DAX record 1 does not fit from wall set 1;") != NULL);
    undamage();
    /* A sprite's record that is not one. */
    reset("");
    damage("SPRIT1.DAX", "MON1SPC.DAX");
    cok_adventure_load_sprite(&game, 1);
    CHECK(strstr(s.log, "error: SPRIT1.DAX record 1: ") != NULL);
    undamage();
    reset("");
}

static void test_open_squares(void)
{
    reset("");
    uint8_t map[0x402] = {0};
    CHECK(cok_view_set_map(&game.view, map, sizeof map));
    game.view.wrap = true;
    CHECK(cok_monster_open_squares(&game, 7, 7, 0) == 2);
    /* A wall on the north side of the square ahead stops it at one. */
    map[2 + 6 * 16 + 7] = 0x10;
    CHECK(cok_view_set_map(&game.view, map, sizeof map));
    CHECK(cok_monster_open_squares(&game, 7, 7, 0) == 1);
    /* Any wall stops it, doors too: an east side. */
    map[2 + 7 * 16 + 7] = 0x03;
    CHECK(cok_view_set_map(&game.view, map, sizeof map));
    CHECK(cok_monster_open_squares(&game, 7, 7, 2) == 0);
    /* Outside 3D areas it is 2, stored in 0x7ec1 too. */
    game.vm.mem4b00[0xe6] = 0;
    CHECK(cok_monster_open_squares(&game, 7, 7, 0) == 2 && game.vm.mem7c00[0x2c1] == 2);
}

static void test_movement(void)
{
    reset("");
    uint8_t fast, slow;
    CHECK(!cok_monster_movement(&game.party, &cok_rules_champions, &fast, &slow));
    cok_character *a = member("A", 6), *b = member("B", 12), *c = member("C", 9);
    (void)b;
    CHECK(cok_monster_movement(&game.party, &cok_rules_champions, &fast, &slow) && fast == 12 && slow == 6);
    /* Haste doubles, slow halves, from the first's own movement. */
    CHECK(cok_character_add_effect(a, 0x27, 0, 0, false) != NULL);
    CHECK(cok_character_add_effect(c, 0x2a, 0, 0, false) != NULL);
    CHECK(cok_monster_movement(&game.party, &cok_rules_champions, &fast, &slow) && fast == 12 && slow == 4);
    a->record[0x198] = 200;
    CHECK(cok_monster_movement(&game.party, &cok_rules_champions, &fast, &slow) && fast == 200 && slow == 4);
}

static void test_sprite(void)
{
    reset("");
    member("KAL", 12);
    uint8_t map[0x402] = {0};
    CHECK(cok_view_set_map(&game.view, map, sizeof map));
    game.view.wrap = true;
    game.vm.map_x = game.vm.map_y = 7;
    /* SETUP MONSTER 35 2 41, APPROACH, APPROACH, APPROACH in one run. */
    CHECK(RUN(COK_ECL_SETUP_MONSTER, 0, 35, 0, 2, 0, 41, COK_ECL_APPROACH, COK_ECL_APPROACH,
              COK_ECL_APPROACH) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x2c1] == 0 && game.picture_id == 41 && !game.picture_sprite);
    CHECK(strcmp(s.log, "monster: sprite 35 at 2;monster: sprite 35 at 1;"
                        "monster: sprite 35 at 0;monster: picture 41;") == 0);
    /* EXIT forgets the sprite and the close-up (DS:8830, 8831). */
    CHECK(!game.sprite_loaded && !game.closeup_shown && game.sprite_shown);
    /* A wall ahead keeps it at the distance it can be; the sprite loads
     * once, then each move redraws the view first. */
    reset("");
    map[2 + 6 * 16 + 7] = 0x10;
    CHECK(cok_view_set_map(&game.view, map, sizeof map));
    CHECK(RUN(COK_ECL_SETUP_MONSTER, 0, 35, 0, 2, 0, 41) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x2c1] == 1 && game.vm.mem7c00[0x2c0] == 2);
    CHECK(game.picture_sprite && game.picture_id == 35 && game.frame_count == 3);
    /* SPRITE OFF erases it, and so does PICTURE 255. */
    CHECK(RUN(COK_ECL_SPRITE_OFF) == COK_ECL_OK && !game.sprite_shown);
    CHECK(RUN(COK_ECL_SETUP_MONSTER, 0, 35, 0, 2, 0, 41) == COK_ECL_OK && game.sprite_shown);
    game.vm.last_mode = 4;
    CHECK(RUN(COK_ECL_PICTURE, 0, 0xff) == COK_ECL_OK && !game.sprite_shown);
    /* Outside 3D mode nothing shows; with no 3D view nothing loads. */
    reset("");
    game.vm.mode = 3;
    game.vm.mem4b00[0xe6] = 0;
    CHECK(RUN(COK_ECL_SETUP_MONSTER, 0, 35, 0, 0, 0, 41) == COK_ECL_OK);
    CHECK(s.log[0] == '\0' && !game.sprite_loaded && game.vm.mem7c00[0x2c1] == 0);
    /* The first sprite turns the overhead map off and shows the view, in
     * any area (3775:0575); once the sprite is loaded, the redraw that
     * erases it shows the map. */
    reset("");
    game.overhead = true;
    game.vm.map_x = game.vm.map_y = 7;
    CHECK(RUN(COK_ECL_SETUP_MONSTER, 0, 35, 0, 2, 0, 41) == COK_ECL_OK && !game.overhead);
    CHECK(strcmp(s.log, "area: off;monster: sprite 35 at 1;") == 0);
    reset("");
    game.overhead = true;
    game.sprite_loaded = true;
    CHECK(RUN(COK_ECL_SETUP_MONSTER, 0, 35, 0, 2, 0, 41) == COK_ECL_OK && game.overhead);
    reset("");
    game.overhead = true;
    game.vm.mode = 3;
    game.vm.mem4b00[0xe6] = 0;
    CHECK(RUN(COK_ECL_SETUP_MONSTER, 0, 35, 0, 0, 0, 41) == COK_ECL_OK && !game.overhead);
    CHECK(strcmp(s.log, "area: off;") == 0 && !game.sprite_loaded);
    /* A distance past 2 quits to DOS (6961:072e). */
    reset("");
    game.vm.mem7c00[0x2c1] = 4;
    CHECK(RUN(COK_ECL_APPROACH) == COK_ECL_OK && game.quit);
    CHECK(strcmp(s.log, "print: Illegal range in Show3DSprite.;quit: to DOS;") == 0);
    /* With 0x7ee1 set, the close-up is a portrait (3775:0538): that head
     * over the close-up's body, HEAD2 record 69 and BODY2 record 68 at
     * cells 3, 3 and 3, 8, and the view is not replaced. */
    reset("");
    game.vm.file = 2;
    game.vm.mem7c00[0x2e1] = 69;
    game.view_replaced = true;
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 0);
    CHECK(RUN(COK_ECL_SETUP_MONSTER, 0, 35, 0, 0, 0, 68) == COK_ECL_OK);
    CHECK(strstr(s.log, "monster: portrait 69 and 68;") != NULL && !game.view_replaced);
    CHECK(game.head_id == 69 && game.body_id == 68 && game.portrait_body == 68);
    /* A close-up shown stays until 0x7ee1 changes (DS:8854): here to a
     * head HEAD1.DAX, which ECL1 lacks, would have, where the original
     * asks for its disk. */
    reset("");
    cok_adventure_forget_portrait(&game);
    CHECK(RUN(COK_ECL_SETUP_MONSTER, 0, 35, 0, 0, 0, 41, COK_ECL_SETUP_MONSTER, 0, 35, 0, 0, 0, 41,
              COK_ECL_SAVE, 0, 3, 1, 0xe1, 0x7e, COK_ECL_SETUP_MONSTER, 0, 35, 0, 0, 0,
              41) == COK_ECL_LOAD_FAILED);
    CHECK(strncmp(s.log, "monster: sprite 35 at 0;monster: picture 41;error: ", 51) == 0);
    CHECK(strstr(game.error, "HEAD1.DAX") != NULL);
}

/* ENCOUNTER MENU 35 2 41 [7f79] c0 c1 c2 c3 c4 "NEAR" "MID" "FAR" flee speed,
 * with the keys given, from a square open two ahead. */
static bool flat = false; /* outside 3D areas */
static bool replaced = false; /* a picture replaced the view (DS:884a, 884b) */

static uint16_t encounter(const char *keys, const uint8_t reaction[5], uint8_t flee,
                          uint8_t speed, const char *texts[3])
{
    reset(keys);
    if (flat) {
        game.vm.mem4b00[0xe6] = 0;
        game.vm.mode = 3;
    }
    cok_picture_fill(&game.screen, 1, 21 * 8, 1, 8, 4); /* a mark in the text window */
    member("KAL", 12);
    member("ANN", 6);
    uint8_t map[0x402] = {0};
    CHECK(cok_view_set_map(&game.view, map, sizeof map));
    game.view.wrap = true;
    game.vm.map_x = game.vm.map_y = 7;
    game.vm.mem7c00[0x379] = 0x55;
    game.picture_shown = game.view_replaced = replaced;
    uint8_t code[128] = {COK_ECL_ENCOUNTER_MENU, 0, 35, 0, 2, 0, 41, 1, 0x79, 0x7f};
    size_t n = 10;
    for (size_t i = 0; i < 5; ++i) {
        code[n++] = 0;
        code[n++] = reaction[i];
    }
    for (size_t t = 0; t < 3; ++t) {
        /* Packed text, six bits a character. */
        size_t length = strlen(texts[t]), bytes = (length * 6 + 7) / 8;
        code[n++] = 0x80;
        code[n++] = (uint8_t)bytes;
        unsigned bits = 0, acc = 0;
        for (size_t i = 0; i < length; ++i) {
            acc = acc << 6 | ((unsigned)texts[t][i] & 0x3f);
            bits += 6;
            while (bits >= 8) {
                code[n++] = (uint8_t)(acc >> (bits - 8));
                bits -= 8;
            }
        }
        if (bits > 0) code[n++] = (uint8_t)(acc << (8 - bits));
    }
    code[n++] = 0;
    code[n++] = flee;
    code[n++] = 0;
    code[n++] = speed;
    CHECK(run(code, n) == COK_ECL_OK);
    CHECK(!game.in_encounter);
    return game.vm.mem7c00[0x379];
}

static void test_encounter_menu(void)
{
    const char *texts[3] = {"NEAR", "MID", "FAR"};
    /* 2fd3:23e5 animates the small picture while it waits over a picture
     * that replaced the view, in a 3D area, unless it is PIC 9. */
    {
        static const uint8_t hold[5] = {1, 1, 1, 1, 1};
        reading = &game;
        for (int r = 0; r < 2; ++r) {
            for (int f = 0; f < 2; ++f) {
                replaced = r;
                flat = f;
                read_animating = !replaced;
                encounter("\x1b", hold, 0, 0, texts);
                CHECK(read_animating == (replaced && !flat) && !game.menu_animates);
            }
        }
        replaced = flat = false;
        reading = NULL;
    }
    /* Monsters that attack: Combat, Wait and Advance fight. */
    static const uint8_t attack[5] = {0, 0, 0, 0, 0};
    static const uint8_t hold[5] = {1, 1, 1, 1, 1};
    CHECK(encounter("C", attack, 12, 12, texts) == 1);
    CHECK(strstr(s.log, "monster: sprite 35 at 2;print: FAR;menu: ~COMBAT ~WAIT ~FLEE ~ADVANCE;"
                        "choice: 0;") != NULL);
    CHECK(encounter("W", attack, 12, 12, texts) == 1);
    /* Its texts are typed, the text delay on from its start (2fd3:23f6)
     * whatever it was, and off once it ends (2aae). */
    for (int on = 0; on < 2; ++on) {
        game.text_delay = on;
        typed = 0;
        CHECK(encounter("WC", hold, 12, 12, texts) == 1);
        CHECK(typed == strlen("FAR") + strlen("Both sides wait.") + strlen("FAR"));
        CHECK(!game.text_delay);
    }
    /* Fleeing needs the slowest member, 6, to reach the threshold. */
    CHECK(encounter("F", attack, 7, 12, texts) == 1);
    CHECK(encounter("F", attack, 6, 12, texts) == 2);
    /* Holding monsters: waiting waits; advancing approaches, and at 0
     * the menu offers Parlay, which talks. */
    CHECK(encounter("WAAP", hold, 12, 12, texts) == 3);
    CHECK(strstr(s.log, "choice: 1;print: Both sides wait.;print: FAR;") != NULL);
    CHECK(strstr(s.log, "monster: sprite 35 at 0;print: NEAR;menu: ~COMBAT ~WAIT ~FLEE ~PARLAY;"
                        "choice: 3;") != NULL);
    /* No close-up inside the menu. */
    CHECK(strstr(s.log, "picture") == NULL);
    /* Timid monsters flee unless speed beats the fastest, 12. */
    static const uint8_t timid[5] = {2, 2, 2, 2, 2};
    CHECK(encounter("C", timid, 12, 12, texts) == 1);
    CHECK(encounter("C", timid, 12, 13, texts) == 0);
    CHECK(strstr(s.log, "print: The monsters flee.;") != NULL);
    CHECK(encounter("W", timid, 12, 12, texts) == 0);
    /* Monsters that talk: waiting approaches, then talks. */
    static const uint8_t talk[5] = {4, 4, 4, 4, 4};
    CHECK(encounter("WWW", talk, 12, 12, texts) == 3);
    /* A code of 5 or more stores nothing. */
    static const uint8_t none[5] = {5, 5, 5, 5, 5};
    CHECK(encounter("C", none, 12, 12, texts) == 0x55);
    /* The text window is cleared first in 3D areas only; outside them the
     * menu offers Parlay, and at distance 2 Parlay approaches. */
    CHECK(game.screen.pixels[21 * 8 * 160 + 4] == 0);
    flat = true;
    CHECK(encounter("PPP", hold, 12, 12, texts) == 3);
    flat = false;
    CHECK(game.screen.pixels[21 * 8 * 160 + 4] == 0x44);
    int parlays = 0;
    for (const char *p = s.log; (p = strstr(p, "~PARLAY;choice: 3;")) != NULL; ++p) ++parlays;
    CHECK(parlays == 3 && strstr(s.log, "ADVANCE") == NULL);
    CHECK(strstr(s.log, "monster: sprite") == NULL);
    /* The description is the first text not empty, from the distance's. */
    const char *some[3] = {"NEAR", "", ""};
    CHECK(encounter("C", attack, 12, 12, some) == 1);
    CHECK(strstr(s.log, "print: NEAR;") != NULL);
}

static void test_parlay(void)
{
    reset("S");
    game.vm.mem7c00[0x379] = 0x55;
    /* PARLAY 0 2 1 1 0 [7f79], Sly. */
    CHECK(RUN(COK_ECL_PARLAY, 0, 0, 0, 2, 0, 1, 0, 1, 0, 0, 1, 0x79, 0x7f) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x379] == 2);
    CHECK(strstr(s.log, "menu: ~HAUGHTY ~SLY ~NICE ~MEEK ~ABUSIVE;choice: 1;") != NULL);
}

static void test_check_party(void)
{
    reset("");
    cok_character *a = member("A", 12), *b = member("B", 6);
    a->record[0x1b] = 10;
    b->record[0x1b] = 17;
    a->record[0xdc] = 40;
    b->record[0xdc] = 25;
    for (size_t i = 0; i < 4; ++i) game.vm.mem7c00[0x379 + i] = 0x55;
    /* CHECKPARTY [7c19] 0 [7f79] [7f7a] [7f7b] [7f7c]: charisma. */
    CHECK(RUN(COK_ECL_CHECKPARTY, 1, 0x19, 0x7c, 0, 0, 1, 0x79, 0x7f, 1, 0x7a, 0x7f, 1, 0x7b, 0x7f,
              1, 0x7c, 0x7f) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x379] == 10 && game.vm.mem7c00[0x37a] == 17);
    CHECK(game.vm.mem7c00[0x37b] == 13 && game.vm.mem7c00[0x37c] == 0);
    /* The second thief skill, given as a word. */
    CHECK(RUN(COK_ECL_CHECKPARTY, 2, 0xa6, 0x7c, 0, 0, 1, 0x79, 0x7f, 1, 0x7a, 0x7f, 1, 0x7b, 0x7f,
              1, 0x7c, 0x7f) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x379] == 25 && game.vm.mem7c00[0x37a] == 40);
    /* Field 0: whether a record has the effect. */
    CHECK(cok_character_add_effect(b, 0x10, 0, 0, false) != NULL);
    CHECK(RUN(COK_ECL_CHECKPARTY, 0, 0, 0, 0x10, 1, 0x79, 0x7f, 1, 0x7a, 0x7f, 1, 0x7b, 0x7f,
              1, 0x7c, 0x7f) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x379] == 0 && game.vm.mem7c00[0x37c] == 1);
    /* [7d1b], movement as other code reads it, is not a field it knows:
     * nothing is stored (the minotaurs of block 80). */
    for (size_t i = 0; i < 4; ++i) game.vm.mem7c00[0x379 + i] = 0x55;
    CHECK(RUN(COK_ECL_CHECKPARTY, 1, 0x1b, 0x7d, 0, 0, 1, 0x79, 0x7f, 1, 0x7a, 0x7f, 1, 0x7b, 0x7f,
              1, 0x7c, 0x7f) == COK_ECL_OK);
    for (size_t i = 0; i < 4; ++i) CHECK(game.vm.mem7c00[0x379 + i] == 0x55);
    /* Monsters loaded count: a goblin's movement (0, not yet computed). */
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 9, 0, 1, 0, 9) == COK_ECL_OK);
    CHECK(RUN(COK_ECL_CHECKPARTY, 1, 0x9f, 0x7c, 0, 0, 1, 0x79, 0x7f, 1, 0x7a, 0x7f, 1, 0x7b, 0x7f,
              1, 0x7c, 0x7f) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x379] == 0 && game.vm.mem7c00[0x37a] == 12);
    CHECK(game.vm.mem7c00[0x37b] == 6);
    /* An empty party divides by zero. */
    reset("");
    CHECK(RUN(COK_ECL_CHECKPARTY, 1, 0x9f, 0x7c, 0, 0, 1, 0x79, 0x7f, 1, 0x7a, 0x7f, 1, 0x7b, 0x7f,
              1, 0x7c, 0x7f) == COK_ECL_DIVIDE_BY_ZERO);
}

static void test_party_strength(void)
{
    reset("");
    cok_character *a = member("A", 12), *b = member("B", 6);
    /* A level 3 mage with 9 hit points, AC -2 and THAC0 19: (24 + 10 + 10
     * + 9) / 10 = 5. A level 2 cleric with 255 hit points: 263 / 10 = 26. */
    a->record[0xfe] = 3;
    a->record[0x197] = 9;
    a->record[0x18d] = 62;
    a->record[0x18c] = 41;
    b->record[0xf9] = 2;
    b->record[0x197] = 255;
    b->record[0x18d] = 60;
    b->record[0x18c] = 39;
    CHECK(RUN(COK_ECL_PARTYSTRENGTH, 1, 0x79, 0x7f) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x379] == 31);
    /* A human fighter of 5 who was a cleric of 4 and a mage of 7 before it
     * changed class at 3 may use them: (4 * 4 + 7 * 8) / 10 = 7 more. */
    cok_character *c = member("C", 6);
    c->record[0x5a] = 6;
    c->record[0xfb] = 5;
    c->record[0xd7] = 3;
    c->record[0x101] = 4;
    c->record[0x106] = 7;
    CHECK(RUN(COK_ECL_PARTYSTRENGTH, 1, 0x79, 0x7f) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x379] == 38);
    /* PARTY SURPRISE: a ranger (class 4) or cleric/ranger (10). */
    game.vm.mem7c00[0x37a] = 0x55;
    CHECK(RUN(COK_ECL_PARTY_SURPRISE, 1, 0x79, 0x7f, 1, 0x7a, 0x7f) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x379] == 0 && game.vm.mem7c00[0x37a] == 0);
    b->record[0x5b] = 10;
    CHECK(RUN(COK_ECL_PARTY_SURPRISE, 1, 0x79, 0x7f, 1, 0x7a, 0x7f) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x379] == 1);
}

static void test_surprise(void)
{
    /* Two d6 are rolled and nothing is kept: 0x7ecb is unchanged. */
    reset("");
    game.vm.seed = 1234;
    uint32_t seed = 1234;
    cok_dice(&seed, 2, 6);
    game.vm.mem7c00[0x2cb] = 0x55;
    CHECK(RUN(COK_ECL_SURPRISE, 0, 1, 0, 2, 0, 3, 0, 4) == COK_ECL_OK);
    CHECK(game.vm.seed == seed && game.vm.mem7c00[0x2cb] == 0x55);
}

static void test_call(void)
{
    reset("");
    member("KAL", 12);
    uint8_t map[0x402] = {0};
    map[2 + 3 * 16 + 4] = 0x20; /* a north wall at 4, 3 */
    map[2 + 0x200 + 3 * 16 + 4] = 0x85;
    CHECK(cok_view_set_map(&game.view, map, sizeof map));
    game.vm.map_x = 4;
    game.vm.map_y = 3;
    /* CALL [2e10]: the square always; with nothing changed, nothing else. */
    CHECK(RUN(COK_ECL_CALL, 1, 0x10, 0x2e) == COK_ECL_OK);
    CHECK(game.vm.square == 0x85 && game.vm.ahead == 0);
    game.sprite_shown = game.sprite_loaded = true;
    CHECK(RUN(COK_ECL_CALL, 1, 0x10, 0x2e) == COK_ECL_OK);
    CHECK(!game.sprite_shown && !game.sprite_loaded && game.vm.ahead == 2);
    /* The address is the operand's, whatever its type: 0xb203 a sound. */
    CHECK(RUN(COK_ECL_CALL, 1, 0x03, 0xb2) == COK_ECL_OK);
    CHECK(strcmp(s.log, "sound: 10;") == 0);
}

static cok_real real(const char *hex)
{
    cok_real r;
    for (size_t i = 0; i < 6; ++i) {
        unsigned byte;
        CHECK(sscanf(hex + 2 * i, "%2x", &byte) == 1);
        r.b[i] = (uint8_t)byte;
    }
    return r;
}

static bool same(cok_real a, const char *hex)
{
    return memcmp(a.b, real(hex).b, 6) == 0;
}

static void test_real(void)
{
    cok_real r, ninety;
    CHECK(same(cok_real_from_long(100), "870000000048"));
    CHECK(same(cok_real_from_long(-1), "8100000000" "80"));
    CHECK(same(cok_real_from_long(0), "000000000000"));
    CHECK(same(cok_real_from_long(INT32_MIN), "a000000000" "80"));
    /* ROB's factors, (100 - percent) / 100. */
    CHECK(cok_real_divide(cok_real_from_long(90), cok_real_from_long(100), &ninety));
    CHECK(same(ninety, "806666666666"));
    CHECK(cok_real_divide(cok_real_from_long(75), cok_real_from_long(100), &r) &&
          same(r, "800000000040"));
    CHECK(cok_real_divide(cok_real_from_long(-155), cok_real_from_long(100), &r) &&
          same(r, "81666666" "66c6"));
    CHECK(cok_real_divide(cok_real_from_long(0), cok_real_from_long(100), &r) &&
          same(r, "000000000000"));
    /* 530 * 0.9 is 476.99..., where an exact product gives 477: the
     * multiply's short way, for a mantissa whose low 24 bits are 0, drops
     * part of the low product. */
    int32_t v;
    CHECK(cok_real_multiply(cok_real_from_long(530), ninety, &r) && cok_real_trunc(r, &v) &&
          v == 476);
    CHECK(cok_real_multiply(ninety, cok_real_from_long(530), &r) && cok_real_trunc(r, &v) &&
          v == 476);
    /* With neither short, the product is exact to 48 bits: 0.9 * 0.9. */
    CHECK(cok_real_multiply(ninety, ninety, &r) && same(r, "80c2f5285c4f"));
    CHECK(!cok_real_divide(ninety, cok_real_from_long(0), &r)); /* runtime error 200 */
    CHECK(!cok_real_multiply(real("ff0000000000"), real("ff0000000000"), &r)); /* 205 */
    CHECK(cok_real_multiply(real("010000000000"), real("010000000000"), &r) &&
          same(r, "000000000000"));
    /* Trunc goes toward 0 and fails at 2^31 and past (207). */
    CHECK(cok_real_trunc(real("810000000080"), &v) && v == -1);
    CHECK(cok_real_trunc(real("7f0000000000"), &v) && v == 0);
    CHECK(cok_real_trunc(cok_real_from_long(INT32_MAX), &v) && v == INT32_MAX);
    CHECK(!cok_real_trunc(cok_real_from_long(INT32_MIN), &v));
}

static void money(cok_character *c, uint16_t amount)
{
    for (size_t i = 0; i < COK_COINS; ++i) {
        c->record[0xeb + 2 * i] = (uint8_t)amount;
        c->record[0xec + 2 * i] = (uint8_t)(amount >> 8);
    }
}

static void item(cok_character *c, uint16_t weight, bool readied, bool cursed)
{
    uint8_t it[COK_ITEM_SIZE] = {0};
    it[0x2e] = 1;
    it[0x37] = (uint8_t)weight;
    it[0x38] = (uint8_t)(weight >> 8);
    it[0x34] = readied;
    it[0x36] = cursed;
    CHECK(cok_character_insert_item(c, c->item_count, it));
}

static void test_rob(void)
{
    reset("");
    cok_character *a = member("A", 12), *b = member("B", 12);
    money(a, 530);
    money(b, 1000);
    game.vm.character = a->record;
    /* ROB 1 10 0: every record keeps 90% of its money, Trunc(530 * 0.9)
     * 476, and the d100 is rolled for each item even at a chance of 0. */
    item(a, 10, false, false);
    item(b, 10, false, false);
    game.vm.seed = 99;
    uint32_t seed = 99;
    cok_dice(&seed, 2, 100);
    CHECK(RUN(COK_ECL_ROB, 0, 1, 0, 10, 0, 0) == COK_ECL_OK);
    CHECK(a->record[0xeb] == (476 & 0xff) && a->record[0xec] == 476 >> 8);
    CHECK(a->record[0xf7] == (476 & 0xff) && b->record[0xeb] == (900 & 0xff));
    CHECK(game.vm.seed == seed && a->item_count == 1 && b->item_count == 1);
    /* Each kind of coin keeps its own share: 100, 200, ... 700 halve. */
    for (unsigned k = 0; k < 7; ++k) {
        a->record[0xeb + 2 * k] = (uint8_t)(100 * (k + 1));
        a->record[0xec + 2 * k] = (uint8_t)(100 * (k + 1) >> 8);
    }
    CHECK(RUN(COK_ECL_ROB, 0, 0, 0, 50, 0, 0) == COK_ECL_OK);
    for (unsigned k = 0; k < 7; ++k)
        CHECK((a->record[0xeb + 2 * k] | a->record[0xec + 2 * k] << 8) == (int)(50 * (k + 1)));
    /* A percent past 100 leaves a negative factor: 1 becomes 65535. */
    money(b, 1);
    game.vm.character = b->record;
    CHECK(RUN(COK_ECL_ROB, 0, 0, 0, 255, 0, 0) == COK_ECL_OK);
    CHECK(b->record[0xeb] == 0xff && b->record[0xec] == 0xff);
    /* A heavy item lowers the chance for itself and those after it: 100
     * less 50 for 25 or more, so the second, light, goes on a d100 up to
     * 50. A cursed readied item says so and is taken all the same. */
    reset("");
    cok_character *c = member("C", 12);
    game.vm.character = c->record;
    item(c, 25, false, false);
    item(c, 1, false, false);
    for (uint32_t start = 1; start < 40; ++start) {
        seed = start;
        uint8_t first = cok_dice(&seed, 1, 100), second = cok_dice(&seed, 1, 100);
        if (first <= 50 && second > 50 && second <= 100) {
            game.vm.seed = start;
            break;
        }
    }
    CHECK(RUN(COK_ECL_ROB, 0, 0, 0, 0, 0, 100) == COK_ECL_OK);
    CHECK(c->item_count == 1 && c->items[0][0x37] == 1);
    /* An item of 255 lowers it by 50, one of 256 by 90: with 95, a roll
     * from 6 to 45 takes the first and not the second. */
    reset("");
    c = member("C", 12);
    game.vm.character = c->record;
    for (uint32_t start = 1;; ++start) {
        seed = start;
        uint8_t roll = cok_dice(&seed, 1, 100);
        if (roll > 5 && roll <= 45) {
            game.vm.seed = start;
            break;
        }
    }
    item(c, 255, false, false);
    CHECK(RUN(COK_ECL_ROB, 0, 0, 0, 0, 0, 95) == COK_ECL_OK && c->item_count == 0);
    item(c, 256, false, false);
    for (uint32_t start = 1;; ++start) {
        seed = start;
        uint8_t roll = cok_dice(&seed, 1, 100);
        if (roll > 5 && roll <= 45) {
            game.vm.seed = start;
            break;
        }
    }
    CHECK(RUN(COK_ECL_ROB, 0, 0, 0, 0, 0, 95) == COK_ECL_OK && c->item_count == 1);
    cok_character_remove_item(c, 0);
    /* 255 takes these, 50 and 90 off included; a cursed readied
     * item says so and goes all the same. */
    item(c, 25, true, true);
    item(c, 300, true, false);
    CHECK(RUN(COK_ECL_ROB, 0, 0, 0, 0, 0, 255) == COK_ECL_OK && c->item_count == 0);
    CHECK(strstr(s.log, "print: It's Cursed;") != NULL);
    /* Molly's readied Hoopak (power 0, effect 0x07) robbed outside combat:
     * its handler sets the THAC0 by a distance read through no combat
     * record, and no recompute (6346:0d20) follows: the run stops. */
    item(c, 25, true, false);
    c->items[0][0x3d] = 0x07;
    c->items[0][0x3e] = 0x80;
    c->slots[0] = 1;
    CHECK(cok_character_add_effect(c, 0x07, 0, 0xff, true) != NULL);
    CHECK(RUN(COK_ECL_ROB, 0, 0, 0, 0, 0, 255) != COK_ECL_OK);
    CHECK(strstr(game.effects.error, "3775:1da9") != NULL);
    game.effects.failed = false;
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    /* With none selected the original reads through NULL. */
    reset("");
    c = member("C", 12);
    game.vm.character = NULL;
    item(c, 25, false, false);
    CHECK(RUN(COK_ECL_ROB, 0, 0, 0, 0, 0, 255) == COK_ECL_UNDEFINED);
}

/* A party of two, A unable to act, with goblins and an ally loaded, then
 * COMBAT resolved by stub, with keys. */
static cok_ecl_status fight(cok_combat_stub stub, const char *keys)
{
    reset(keys);
    cok_character *a = member("A", 12);
    member("B", 12);
    a->record[0x189] = 0;
    a->record[0x188] = 5;
    /* A wall a square ahead: the monsters stand one square off. */
    uint8_t map[0x402] = {0};
    map[2 + 6 * 16 + 7] = 0x10;
    CHECK(cok_view_set_map(&game.view, map, sizeof map));
    game.vm.map_x = game.vm.map_y = 7;
    game.combat_stub = stub;
    game.vm.mem7c00[0x2c1] = 2;
    game.vm.mem7c00[0x2ca] = 3;
    game.vm.mem7c00[0x370] = 4;
    game.vm.mem7c00[0x2e3] = 1;
    game.vm.mem4b00[0x1f5] = 1;
    game.vm.mem4b00[0x1f8] = 0;
    /* CLEARMONSTERS, LOAD MONSTER 9 3 9 (goblins), 15 1 15 (KILDIRF, on
     * the party's side), COMBAT. */
    cok_ecl_status status = RUN(COK_ECL_CLEARMONSTERS, COK_ECL_LOAD_MONSTER, 0, 9, 0, 3, 0, 9,
                                COK_ECL_LOAD_MONSTER, 0, 15, 0, 1, 0, 15, COK_ECL_COMBAT);
    game.combat_stub = COK_COMBAT_UNPORTED;
    return status;
}

static void test_combat(void)
{
    /* Unresolved, the battle runs its rounds, the player's turns passing:
     * with the party off the map the goblins find no one and guard, and
     * KILDIRF, an ally of no morale, flees in panic and gets away, which
     * counts as one dropped (351b:1493). */
    CHECK(fight(COK_COMBAT_UNPORTED, "\rE") == COK_ECL_OK);
    CHECK(strstr(s.log, "round: 15:") != NULL && strstr(s.log, "round: 16:") == NULL);
    CHECK(strstr(s.log, "turn: GOBLIN (initiative 5);print: Guarding;") != NULL);
    CHECK(strstr(s.log, "print: KILDIRF;print: flees in panic;") != NULL);
    CHECK(strstr(s.log, "print: KILDIRF;print: Got Away;") != NULL);
    CHECK(strstr(s.log, "combat: removed 3 GOBLIN, 1 KILDIRF; 1 dropped;") != NULL);
    CHECK(game.vm.mem7c00[0x2c7] == 1 && game.vm.mem7c00[0x2c8] == 1);
    /* With pass every turn passes until the limit, and the monsters are
     * removed as the end of combat removes them: the goblins (against the
     * party) and KILDIRF (past the party's size). */
    CHECK(fight(COK_COMBAT_PASS, "\rE") == COK_ECL_OK);
    CHECK(strstr(s.log, "[COMBAT]") == NULL && strstr(s.log, "round: 15:") != NULL &&
          strstr(s.log, "round: 16:") == NULL);
    CHECK(strstr(s.log, "combat: removed 3 GOBLIN, 1 KILDIRF; 0 dropped;") != NULL);
    CHECK(game.party.count == 2 && game.vm.mem7c00[0x33e] == 2);
    CHECK(game.party.members[0]->combat == NULL && game.party.members[1]->combat == NULL);
    CHECK(game.vm.mem7c00[0x2c7] == 0 && game.vm.mem7c00[0x2c8] == 0);
    CHECK(game.vm.mode == 4 && game.vm.mem7c00[0x2ca] == 1 && game.vm.mem7c00[0x370] == 0);
    CHECK(game.vm.mem7c00[0x2e3] == 0);
    CHECK(game.vm.mem4b00[0x1f5] == 0 && game.vm.mem7c00[0x2c1] == 1);
    CHECK(game.icons[8][0].pixels == NULL && game.vm.character == game.party.members[0]->record);
    /* Won: the goblins drop, the first enemy among them (0x4cf8); KILDIRF,
     * on the party's side, does not, though it goes. */
    CHECK(fight(COK_COMBAT_WON, "\rE") == COK_ECL_OK);
    CHECK(strstr(s.log, "combat: won;") != NULL && game.party.count == 2);
    CHECK(game.vm.mem7c00[0x2c7] == 0 && game.vm.mem7c00[0x2c8] == 3 && game.vm.mem4b00[0x1f8] == 1);
    /* So do the Gods, at B's first turn; then the battle may go on, but
     * does not. */
    game.helm = true;
    CHECK(fight(COK_COMBAT_GODS, "\r\rE") == COK_ECL_OK);
    game.helm = false;
    CHECK(strstr(s.log, "turn: B (initiative ") != NULL);
    CHECK(strstr(s.log, "print: The Gods intervene!;") != NULL);
    CHECK(strstr(s.log, "menu: Continue Battle:;choice: N;") != NULL);
    CHECK(game.vm.mem7c00[0x2c8] == 3);
    /* Fled: B comes back; A, who could not run, is left behind. */
    CHECK(fight(COK_COMBAT_FLED, "\rE") == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x2c7] == 0x81 && game.party.count == 1);
    CHECK(game.vm.mem7c00[0x33e] == 1 && game.party.members[0]->record[0x188] == 0 &&
          game.party.members[0]->record[0x189] == 1);
    /* Lost: the party is removed and the run ends. */
    CHECK(fight(COK_COMBAT_LOST, "\rE") == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x2c7] == 0x80 && game.party.count == 0 && game.vm.mem7c00[0x33e] == 0);
    CHECK(game.party_killed && game.vm.abort);
    CHECK(strstr(s.log, "print: The monsters rejoice for the party has been destroyed;") != NULL);
    /* In cells 2-37 from row 5, cleared first (351b:1aab), as the key is
     * awaited. */
    bool ink = false, above = false;
    for (size_t row = 0; row < 8; ++row)
        for (size_t x = 0; x < 4; ++x) {
            if (shown[(5 * 8 + row) * 160 + 2 * 4 + x] != 0) ink = true;
            if (shown[(4 * 8 + row) * 160 + 2 * 4 + x] != 0) above = true;
        }
    CHECK(ink && !above);
    game.party_killed = false;
    /* The run ends before the selection kept in DS:43bf is restored, so a
     * party member selected there may go. */
    reset("\r\r");
    game.vm.character = game.vm.saved_character = member("A", 12)->record;
    game.combat_stub = COK_COMBAT_LOST;
    CHECK(RUN(COK_ECL_LOAD_CHARACTER, 0, 0, COK_ECL_LOAD_MONSTER, 0, 9, 0, 1, 0, 9,
              COK_ECL_COMBAT) == COK_ECL_OK && game.party_killed);
    game.party_killed = false;
    /* Fled, with the selection that EXIT restores after LOAD CHARACTER
     * left behind, the original selects a record it freed: nobody is then
     * selected for the party list and the pick keys, and what reads its
     * bytes stops the run. */
    reset("\rE");
    cok_character *left = member("A", 12);
    left->record[0x189] = 0;
    left->record[0x188] = 5;
    member("B", 12);
    game.vm.character = game.vm.saved_character = left->record;
    game.combat_stub = COK_COMBAT_FLED;
    CHECK(RUN(COK_ECL_LOAD_CHARACTER, 0, 0, COK_ECL_LOAD_MONSTER, 0, 9, 0, 1, 0, 9,
              COK_ECL_COMBAT) == COK_ECL_OK);
    CHECK(s.at == s.length && cok_ecl_selection_freed(&game.vm));
    /* Kept again, it stays the freed record's. */
    cok_ecl_keep_selection(&game.vm);
    CHECK(game.vm.saved_freed && game.vm.saved_character == NULL);
    /* A script's read of its fields stops. */
    (void)cok_ecl_load_var(&game.vm, 0x7c72); /* the race */
    CHECK(game.vm.status == COK_ECL_UNDEFINED && strstr(game.vm.why, "4def:3b0a") != NULL);
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    game.vm.why = NULL;
    /* Down reads its next field: stops; Up finds none before it: nil. */
    CHECK(cok_adventure_special(&game, 0x50) == NULL && game.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "546c:3334") != NULL);
    game.vm.status = COK_ECL_OK;
    game.vm.abort = false;
    game.error[0] = '\0';
    CHECK(cok_adventure_special(&game, 0x48) == NULL && !game.vm.selection_freed);
    CHECK(game.vm.status == COK_ECL_OK);
    game.vm.saved_freed = false;
    /* Kept again before an EXIT, by a command or a block's entry, it is
     * never restored: the run goes on. */
    reset("\rE");
    left = member("A", 12);
    left->record[0x189] = 0;
    left->record[0x188] = 5;
    member("B", 12);
    game.vm.character = game.vm.saved_character = left->record;
    game.combat_stub = COK_COMBAT_FLED;
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 9, 0, 1, 0, 9, COK_ECL_COMBAT) == COK_ECL_OK);
    CHECK(game.vm.saved_freed && game.vm.saved_character == NULL);
    cok_ecl_keep_selection(&game.vm);
    CHECK(!game.vm.saved_freed && game.vm.saved_character == game.vm.character);
    /* A party member against the party (charmed), here dead, does not stop
     * the walk of those who fled, which ends at the first record past the
     * party's size; it goes with the enemies, counted out of 0x7f3e as A,
     * left behind, is. */
    reset("\rE");
    cok_character *dying = member("A", 12);
    dying->record[0x189] = 0;
    dying->record[0x188] = 5;
    cok_character *charmed = member("B", 12);
    charmed->record[0x18a] = 1;
    charmed->record[0x188] = 6;
    cok_character *c = member("C", 12);
    game.combat_stub = COK_COMBAT_FLED;
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 9, 0, 1, 0, 9, COK_ECL_COMBAT) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x2c7] == 0x81 && game.party.count == 1);
    CHECK(game.party.members[0] == c && c->record[0x188] == 0 && c->record[0x189] == 1);
    CHECK(game.vm.mem7c00[0x33e] == 1);
    /* An enemy that fled (status 3) sets 0x7ec7 to 1 when it is 0
     * (351b:1493). */
    reset("\rE");
    member("A", 12);
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 9, 0, 2, 0, 9) == COK_ECL_OK);
    game.party.members[2]->record[0x188] = 3;
    CHECK(RUN(COK_ECL_COMBAT) == COK_ECL_OK && game.vm.mem7c00[0x2c7] == 1);
    /* The second module has no overland map: nothing is shown, and
     * nothing is said. */
    reset("\rE");
    member("A", 12);
    game.vm.file = 2;
    game.vm.mem4b00[0xe6] = 0;
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 8, 0, 1, 0, 8, COK_ECL_COMBAT) == COK_ECL_OK);
    CHECK(game.big_id == 0x79 && game.big.pixels == NULL && strstr(s.log, "error") == NULL);
    game.vm.file = 1;
    /* Outside 3D areas the monsters stand two squares off, and the
     * overland map is shown afterwards, the party marked on it at 0x4bc3
     * + 1, 0x4bc4 + 1 (4877:0005): the cursor's yellow in its middle. */
    reset("\rE");
    member("A", 12);
    game.vm.mem4b00[0xe6] = 0;
    game.vm.mem7c00[0x2c1] = 0;
    game.vm.mem4b00[0xc3] = game.vm.mem4b00[0xc4] = 1;
    CHECK(RUN(COK_ECL_LOAD_MONSTER, 0, 9, 0, 1, 0, 9, COK_ECL_COMBAT) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x2c1] == 2 && game.vm.mode == 3 && game.big_id == 0x79);
    CHECK(strstr(s.log, "4877") == NULL);
    CHECK(game.screen.pixels[(2 * 8 + 4) * 160 + 2 * 4 + 1] == 0xee);
    CHECK(game.screen.pixels[(1 * 8 + 4) * 160 + 1 * 4 + 1] != 0xee);
    /* With no monsters loaded: treasure, whose items go; a shop; the
     * temple. */
    reset("\rEN");
    member("A", 12);
    game.pool.coins[0] = 50;
    game.pool.items = calloc(1, COK_ITEM_SIZE);
    game.pool.item_count = 1;
    CHECK(RUN(COK_ECL_COMBAT) == COK_ECL_OK);
    CHECK(game.pool.items == NULL && game.pool.coins[0] == 50);
    CHECK(strstr(s.log, "[COMBAT]") == NULL &&
          strstr(s.log, "print: The party has found Treasure!;") != NULL);
    reset("EE");
    member("A", 12);
    game.vm.mem7c00[0x36c] = 1;
    CHECK(RUN(COK_ECL_COMBAT) == COK_ECL_OK && game.vm.mem7c00[0x36c] == 0);
    CHECK(strstr(s.log, "shop: prices at 0;menu: Buy View Pool Appraise Exit;") != NULL);
    CHECK(game.vm.mode == 4);
    game.vm.mem7c00[0x2e2] = 1;
    CHECK(RUN(COK_ECL_COMBAT) == COK_ECL_OK && game.vm.mem7c00[0x2e2] == 0);
    CHECK(strstr(s.log, "menu: Heal View Pool Appraise Exit;") != NULL && s.at == s.length);
}

/* Walks of the party list that hold eight entries stop where nine records
 * would overrun them. */
static void test_full_list(void)
{
    reset("");
    for (int i = 0; i < 9; ++i) member("A", 12);
    snprintf(game.save_dir, sizeof game.save_dir, "/nonexistent");
    CHECK(!cok_camp_save_game(&game, 'A') && game.vm.status == COK_ECL_UNDEFINED);
    game.save_dir[0] = '\0';
    /* The party list draws a row for every record, from row 4. */
    game.vm.character = NULL;
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 0);
    cok_adventure_party(&game);
    const cok_picture *p = &game.screen;
    bool drawn = false;
    for (size_t row = 12 * 8; row < 13 * 8; ++row)
        for (size_t x = 0x11 * 4; x < 0x13 * 4; ++x)
            if (p->pixels[row * p->units * 4 + x] != 0) drawn = true;
    CHECK(drawn);
}

/* Death Knights' monsters (dkk 46b2:19a2): every record of MON1CHA, its
 * 216 bytes but the far pointers; the spells' block from MON1WIZ's record
 * of its id where there is one (none for the others); its effects (SPC)
 * and items (ITM). Skipped without DKKAssets. */
static void test_death_knights_monsters(void)
{
    static cok_adventure dkk;
    script quiet = {"", 0, 0, ""};
    cok_keyboard keys = {scripted, &quiet, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &quiet};
    FILE *f = fopen("DKKAssets/MON1WIZ.DAX", "rb");
    if (f == NULL) {
        puts("monster: DKKAssets not found; Death Knights' monsters not read");
        return;
    }
    fclose(f);
    CHECK(cok_adventure_open(&dkk, &cok_rules_death_knights, "DKKAssets", &keys, &hooks));
    const cok_character_layout *L = cok_rules_death_knights.character;
    size_t read_count = 0, blocks = 0, items = 0, effects = 0;
    for (unsigned id = 0; id < 256; ++id) {
        size_t size = 0, wiz_size = 0, spc = 0, itm = 0;
        bool no_file;
        uint8_t *data = cok_adventure_find_record(&dkk, "MON1CHA", (uint8_t)id, &size, &no_file);
        if (data == NULL) continue;
        CHECK(size == 0xd8);
        uint8_t *wiz = cok_adventure_find_record(&dkk, "MON1WIZ", (uint8_t)id, &wiz_size, &no_file);
        free(cok_adventure_find_record(&dkk, "MON1SPC", (uint8_t)id, &spc, &no_file));
        free(cok_adventure_find_record(&dkk, "MON1ITM", (uint8_t)id, &itm, &no_file));
        cok_character m;
        CHECK(cok_monster_read(&dkk, (uint8_t)id, &m));
        for (size_t i = 0; i < 0xd8; ++i)
            CHECK(m.record[i] == (cok_field_pointer_at(L, (long)i) ? (i == 0xc2 && wiz != NULL)
                                                                   : data[i]));
        CHECK(cok_field_has_spells(L, m.record) == (wiz != NULL));
        for (size_t i = 0; i < 0xdc; ++i) CHECK(m.record[0xd8 + i] == (wiz != NULL ? wiz[i] : 0));
        size_t n = 0;
        for (const cok_effect *e = m.effects; e != NULL; e = e->next) ++n;
        CHECK(n == spc / COK_EFFECT_SIZE && m.item_count == itm / COK_ITEM_SIZE);
        ++read_count;
        blocks += wiz != NULL;
        items += m.item_count;
        effects += n;
        cok_character_free(&m);
        free(data);
        free(wiz);
    }
    /* MON1CHA's 64 records, 14 with a block of MON1WIZ's, 56 items and
     * 198 effects. */
    CHECK(read_count == 64 && blocks == 14 && items == 56 && effects == 198);
    cok_adventure_close(&dkk);
}

/* Dark Queen's monsters (dqk 604b:257c): every record of MONCHA.GLB, a
 * big-endian size and PackBits of the record (0x19e bytes, its pointers
 * cleared, its usable classes from its levels), its effects of 5 bytes and
 * its items of 17. Skipped without DQKAssets. */
static void test_dark_queen_monsters(void)
{
    static cok_adventure dqk;
    script quiet = {"", 0, 0, ""};
    cok_keyboard keys = {scripted, &quiet, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &quiet};
    FILE *f = fopen("DQKAssets/DISK2/MONCHA.GLB", "rb");
    if (f == NULL) {
        puts("monster: DQKAssets not found; Dark Queen's monsters not read");
        return;
    }
    fclose(f);
    CHECK(cok_adventure_open(&dqk, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    /* Its item types, ITEMS.DAT from its first byte (dqk 64b2:0006), read
     * at startup as the other games' are. */
    size_t set = 0;
    for (size_t t = 0; t < 128; ++t)
        for (size_t b = 0; b < 16; ++b) set += dqk.item_types.type[t][b] != 0;
    CHECK(set > 0);
    {
        uint8_t first[16];
        FILE *items = fopen("DQKAssets/DISK1/ITEMS.DAT", "rb");
        CHECK(items != NULL && fread(first, 1, 16, items) == 16);
        fclose(items);
        CHECK(memcmp(dqk.item_types.type[0], first, 16) == 0);
    }
    const cok_character_layout *L = cok_rules_dark_queen.character;
    size_t read_count = 0, items = 0, effects = 0;
    for (unsigned id = 0; id < 256; ++id) {
        size_t size = 0;
        bool no_file;
        uint8_t *data = cok_adventure_find_record(&dqk, "MONCHA.GLB", (uint8_t)id, &size, &no_file);
        if (data == NULL) continue;
        cok_character m;
        CHECK(cok_monster_read(&dqk, (uint8_t)id, &m));
        free(data);
        char name[16];
        CHECK(cok_field_name(L, m.record, name) > 0);
        for (size_t i = 0; i < 0x44; ++i)
            if (cok_field_pointer_at(L, (long)i)) CHECK(m.record[i] == 0);
        uint8_t usable = 0;
        static const uint8_t bits[7] = {0x02, 0x10, 0x08, 0x40, 0x80, 0x01, 0x04};
        for (int k = 0; k < 7; ++k)
            if (cok_field_u8_at(L, m.record, COK_FIELD_CLASS_LEVEL, k) > 0) usable += bits[k];
        CHECK(cok_field_u8(L, m.record, COK_FIELD_USABLE_CLASSES) == usable);
        CHECK(cok_field_u8(L, m.record, COK_FIELD_ITEM_COUNT) == m.item_count);
        size_t n = 0;
        for (const cok_effect *e = m.effects; e != NULL; e = e->next) ++n;
        if (id == 1) {
            /* The black pudding: four effects, 0x62, 0x06, 0xc1, 0xba. */
            CHECK(strcmp(name, "BLACK PUDDING") == 0 && n == 4 && m.item_count == 0);
            CHECK(m.effects->id == 0x62 && m.effects->value == 0xff &&
                  m.effects->next->id == 0x06);
        }
        if (id == 50) {
            CHECK(strcmp(name, "DARK WIZARD") == 0 && n == 10 && m.item_count == 2);
            CHECK(m.items[0][0x28] == 0x0f && m.items[0][0x28 + 3] == 0x0f && m.items[1][0x35] == 0x1e);
        }
        ++read_count;
        items += m.item_count;
        effects += n;
        cok_character_free(&m);
    }
    /* MONCHA's 98, with 106 items and 285 effects. */
    CHECK(read_count == 98 && items == 106 && effects == 285);
    cok_adventure_close(&dqk);
}

/* Dark Queen's blocks (6c70:29a3's LOAD MONSTER registers, 5f07:081b's
 * COMBAT appends and stops at the battle's placement (59c7:1864, after the open ground
 * (59c7:0e3b) or the dungeon is built, 3D or not); 5f07:07fe's CLEARMONSTERS (75cc:151b,
 * 63ee:0002) forgets the slots). Each test opens its own adventure from DQKAssets, and
 * skips without it. */
#define DQK_LOAD_MONSTER 0x0b
#define DQK_CLEARMONSTERS 0x1c
#define DQK_COMBAT 0x24

/* dq_open's keys: none unless a test types some (dq_keys). */
static script dq_quiet = {"", 0, 0, ""};

/* Types keys for the next COMBAT run of dq_open's adventure: "\r" ends the results' bar (the
 * wait after 075cc:091f) and the lost party's continue prompt (1bdb:0495). */
static void dq_keys(const char *keys)
{
    dq_quiet.keys = keys;
    dq_quiet.at = 0;
    dq_quiet.length = strlen(keys);
}

/* The Dark Queen screen (320 by 200 pixels), the mode and variable 0x14 when the last key was read,
 * for the results' lines and COMBAT's menus: dq_read copies dq_watch's at each read, as scripted does
 * for watched. */
static uint8_t dq_shown[320 * 200];
static uint8_t dq_wait_mode;
static uint16_t dq_wait_temple;
static cok_adventure *dq_watch;

/* The picture checks' keys: \x02 lets the front end's idle work run (the small picture's next
 * frame, when the menu waiting animates it: dq_frames), \x03 records whether the menu waiting
 * now animates the picture (dq_animating). Neither is a key the menu reads. */
static cok_adventure *dq_frames;
static bool dq_animating;

/* The seed set when the key dq_seed_key is read (once; 0 for none), and the seed at each read after it
 * (dq_seeds): the Detect test's casts start from the probe's seed this way, after the results' Return. */
static int dq_seed_key;
static uint32_t *dq_seed_slot;
static uint32_t dq_seed_value;
static uint32_t dq_seeds[8];
static size_t dq_seeds_count;

static int dq_read(void *context)
{
    if (dq_watch != NULL) {
        memcpy(dq_shown, dq_watch->screen.pixels, sizeof dq_shown);
        dq_wait_mode = dq_watch->vm.mode;
        dq_wait_temple = cok_ecl_load_var(&dq_watch->vm, 0x14);
    }
    int key = scripted(context);
    if (dq_seed_key != 0 && key == dq_seed_key) {
        *dq_seed_slot = dq_seed_value;
        dq_seed_key = 0;
        dq_seeds_count = 0;
    } else if (dq_seed_slot != NULL && dq_seed_key == 0 && dq_seeds_count < 8) {
        dq_seeds[dq_seeds_count++] = *dq_seed_slot;
    }
    while (key == 2 || key == 3) {
        if (key == 3 && dq_frames != NULL) {
            dq_animating = cok_dark_queen_picture_animating(dq_frames);
        } else if (key == 2 && dq_frames != NULL) {
            unsigned before = cok_dark_queen_picture_frame(dq_frames);
            uint32_t ms;
            for (int i = 0; i < 10 && cok_dark_queen_picture_frame(dq_frames) == before; ++i)
                if (cok_adventure_menu_animates(dq_frames, &ms)) cok_adventure_menu_frame(dq_frames);
        }
        key = scripted(context);
    }
    return key;
}

static bool dq_open(cok_adventure *adv)
{
    static cok_keyboard keys;
    static cok_adventure_hooks hooks;
    dq_keys("");
    keys = (cok_keyboard){dq_read, &dq_quiet, NULL, NULL};
    hooks = (cok_adventure_hooks){.log = log_line, .context = &dq_quiet};
    FILE *f = fopen("DQKAssets/DISK2/MONCHA.GLB", "rb");
    if (f == NULL) return false;
    fclose(f);
    CHECK(cok_adventure_open(adv, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    adv->vm.file = 1;
    adv->vm.status = COK_ECL_OK;
    /* The battle's tile set is the wall set LOAD FILES names (DS:ca03; the
     * fixtures' LOAD FILES 4 4 is DUNGCOM 4): set as the block would. */
    adv->wall_ids[0] = 4;
    return true;
}

/* Runs the opcode bytes code (size of them) as a block of Dark Queen's. */
static cok_ecl_status dq_run(cok_adventure *adv, const uint8_t *code, size_t size)
{
    adv->vm.status = COK_ECL_OK;
    adv->vm.abort = false;
    adv->vm.halt = false; /* a lost battle's (5f07:0fcb) */
    memset(adv->vm.code, 0, sizeof adv->vm.code);
    memcpy(adv->vm.code, code, size);
    adv->vm.size = size + 1;
    adv->vm.depth = 0;
    adv->vm.status = cok_ecl_run(&adv->vm, COK_ECL_BASE);
    return adv->vm.status;
}
#define DQK_RUN(adv, ...) \
    dq_run(adv, (const uint8_t[]){__VA_ARGS__}, sizeof (const uint8_t[]){__VA_ARGS__})

/* COMBAT with the treasure's keys: "\r" ends the results' bar and the lost party's continue
 * prompt (the second, if unread, is none). */
static cok_ecl_status dq_combat(cok_adventure *adv)
{
    dq_keys("\r\r");
    return DQK_RUN(adv, DQK_COMBAT);
}

/* COMBAT to the treasure menu's Exit (e) and the claim question's No (n): the results' bar
 * ("\r"), the menu's Return (it beeps), then the run goes on past the treasure. */
static cok_ecl_status dq_combat_leave(cok_adventure *adv)
{
    dq_keys("\r\ren");
    return DQK_RUN(adv, DQK_COMBAT);
}

/* COMBAT with no monsters (dqk 5f07:081b's branches, in its order): the vault (var 0x31 1)
 * stops with no save folder (queen_vault.c: test_dark_queen_vault has the rest); the temple (var 0x14 1) runs its menu, with no key the run goes on
 * (the variable cleared, the mode 4 with no 3D area and variable 0x24 not 1, 3 where it is 1);
 * with none wanted the treasure's start runs (75cc:135c's 1297, var 0x2e, the flags) and 0593
 * (the party's after combat) stops at its call of the experience or its rest (test_dark_queen_
 * after_combat). */
static void test_dark_queen_no_monsters(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's no-monster COMBAT not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_ecl_set_var(&dqk.vm, COK_VAR_VAULT, 1);
    cok_ecl_set_var(&dqk.vm, COK_VAR_TEMPLE, 1);
    dq_combat(&dqk); /* no save folder (--saves): the vault stops at once (part 43a) */
    CHECK(dqk.vm.status == COK_ECL_LOAD_FAILED && cok_ecl_var(&dqk.vm, COK_VAR_VAULT) == 0);
    CHECK(strstr(cok_adventure_why(&dqk, dqk.vm.status), "no directory for the vault's files") != NULL);
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_TEMPLE) == 1);

    /* The temple: no key, so its menu runs out and the branch ends with status OK. */
    cok_ecl_set_var(&dqk.vm, COK_VAR_VAULT, 0);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && cok_ecl_var(&dqk.vm, COK_VAR_TEMPLE) == 0);
    CHECK(dqk.vm.mode == 4); /* no 3D area (0x22 0) and variable 0x24 not 1 */
    cok_ecl_set_var(&dqk.vm, COK_VAR_TEMPLE, 1);
    cok_ecl_store(&dqk.vm, 0x24, 1);
    /* While its menu waits the mode is 1 and variable 0x14 still 1 (dqk_road.py's event, whose state
     * is read after the run's end, does not compare them). */
    dq_watch = &dqk;
    dq_combat(&dqk);
    dq_watch = NULL;
    CHECK(dq_wait_mode == 1 && dq_wait_temple == 1 && cok_ecl_var(&dqk.vm, COK_VAR_TEMPLE) == 0);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.mode == 3); /* the overland */
    cok_ecl_set_var(&dqk.vm, COK_VAR_TEMPLE, 1);
    cok_ecl_store(&dqk.vm, 0x22, 1); /* a 3D area: fought (the redraw), mode 4 */
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.mode == 4);
    cok_ecl_store(&dqk.vm, 0x22, 0);
    cok_ecl_store(&dqk.vm, 0x24, 0);

    /* The treasure: nothing wanted. 75cc:135c's start gives back the weapons lost in combat
     * (1297, none here), clears the surprise byte (var 0x2e), then 0593 runs over the party
     * (none here) and stops at its rest, cited. */
    /* On the overland (variable 0x24 1) the lost party asks a load (b7a7): the mark is not made. */
    cok_ecl_store(&dqk.vm, 0x24, 1);
    cok_ecl_set_var(&dqk.vm, COK_VAR_SURPRISE, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && cok_ecl_var(&dqk.vm, COK_VAR_SURPRISE) == 0);
    CHECK(cok_dark_queen_end_state_of(&dqk).b7a7); /* no party: lost, the continue prompt answered */
    int mark_col = 0, mark_row = 0;
    CHECK(!cok_dark_queen_marked_for_test(&dqk, &mark_col, &mark_row));
    cok_ecl_store(&dqk.vm, 0x24, 0);
    /* A weapon whose owner is no record of the party is undefined (1297's record that is gone):
     * the list stays and var 0x2e is not cleared. */
    dqk.lost_weapons = calloc(1, sizeof *dqk.lost_weapons);
    dqk.lost_weapon_count = 1;
    cok_ecl_set_var(&dqk.vm, COK_VAR_SURPRISE, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_UNDEFINED && cok_ecl_var(&dqk.vm, COK_VAR_SURPRISE) == 1);
    CHECK(strstr(cok_adventure_why(&dqk, dqk.vm.status), "dqk 75cc:1297 gives a weapon to a record that is gone") != NULL);
    free(dqk.lost_weapons);
    dqk.lost_weapons = NULL;
    dqk.lost_weapon_count = 0;
    dqk.vm.status = COK_ECL_OK;
}

/* Adds a party member with status and active, as the temple's test does. */
static cok_character *dq_member(cok_adventure *adv, uint8_t status, uint8_t active)
{
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *m = calloc(1, sizeof *m);
    CHECK(m != NULL && cok_party_add(&adv->party, &cok_rules_dark_queen, m));
    cok_field_set8(L, m->record, COK_FIELD_STATUS, status);
    cok_field_set8(L, m->record, COK_FIELD_ACTIVE, active);
    return m;
}

/* The overland's mark after a fought end (dqk 5f07:0974-0982, 7065:0011; combat's tail): the treasure's end
 * with a party leaves the party's mark at column 8 * (var 0x25 + 1), row 8 * (var 0x26 + 1) on the overland. None
 * after an abort (the keys run out), none with a load asked (the lost party), none in a 3D area. */
static void test_dark_queen_overland_mark(void)
{
    static cok_adventure fought, aborted, lost, area;
    if (!dq_open(&fought)) {
        puts("monster: DQKAssets not found; Dark Queen's overland mark not run");
        return;
    }
    cok_adventure *all[] = {&fought, &aborted, &lost, &area};
    int col = -1, row = -1;
    for (size_t i = 0; i < sizeof all / sizeof all[0]; ++i) {
        cok_adventure *adv = all[i];
        if (i > 0) CHECK(dq_open(adv));
        DQK_RUN(adv, DQK_CLEARMONSTERS);
        cok_ecl_store(&adv->vm, 0x25, 12);
        cok_ecl_store(&adv->vm, 0x26, 8);
        cok_ecl_store(&adv->vm, 0x20, 0);
        cok_ecl_store(&adv->vm, 0x22, i == 3 ? 1 : 0);
        cok_ecl_store(&adv->vm, 0x24, 1);
        cok_ecl_store(&adv->vm, 0x3e, 0xf0);
        DQK_RUN(adv, 0x0e, 0, 0xf0); /* PICTURE 0xf0: the overland's big picture (its libraries) */
        if (i != 2) {
            dq_member(adv, 0, 1);
            dq_member(adv, 0, 1);
            cok_ecl_store(&adv->vm, 0x20, 2);
        }
        if (i == 1) {
            dq_keys(""); /* the treasure's keys run out: an abort */
            dq_watch = adv;
            DQK_RUN(adv, DQK_COMBAT);
            dq_watch = NULL;
            /* The mode 6 while its menu waits, 3 once COMBAT has gone through its ending: what
             * dqk_road.py's treas reads after the run. */
            CHECK(adv->vm.abort && dq_wait_mode == 6 && adv->vm.mode == 3);
        } else {
            dq_combat_leave(adv);
            CHECK(adv->vm.status == COK_ECL_OK);
        }
        bool marked = cok_dark_queen_marked_for_test(adv, &col, &row);
        if (i == 0) {
            CHECK(adv->vm.mode == 3 && marked && col == 104 && row == 72);
        } else {
            CHECK(!marked);
        }
        if (i == 2) CHECK(cok_dark_queen_end_state_of(adv).b7a7);
        if (i == 3) CHECK(adv->vm.mode == 4);
        adv->vm.abort = false;
        adv->vm.status = COK_ECL_OK;
    }
}

/* 75cc:01fb and 0427 (part 19b), with nothing past the party: the share is the pool's coins
 * (steel 2, gems 250, jewelry 2200) over the party less those out (var 0x20 less DS:b1da, which
 * 01fb decrements where var 0x20 is no more), and the award goes to each standing member by its
 * class (10% more above the prime requisites, half or a third for the classes 8-16), unless the
 * bank pays out (var 0x1f). The pool's items and the records past the party are in
 * test_dark_queen_pool_and_past_party. */
static void test_dark_queen_experience(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's experience not run");
        return;
    }
    const cok_character_layout *L = cok_rules_dark_queen.character;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1);
    /* 2452 (1 steel, 1 gems, 1 jewelry) over two members: 1226 each. */
    dqk.pool.coins[4] = dqk.pool.coins[5] = dqk.pool.coins[6] = 1;
    cok_ecl_store(&dqk.vm, 0x20, 2);
    dq_combat_leave(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4);
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == 1226);
    CHECK(cok_field_u32(L, b->record, COK_FIELD_EXPERIENCE) == 1226);
    CHECK(cok_dark_queen_end_state_of(&dqk).out == 0);

    /* A fighter (class 2, strength 16) gets 10% more: 122 + 1226; a class 8 gets half: 613. */
    cok_field_set32(L, a->record, COK_FIELD_EXPERIENCE, 0);
    cok_field_set32(L, b->record, COK_FIELD_EXPERIENCE, 0);
    cok_field_set8(L, a->record, COK_FIELD_CLASS, 2);
    cok_field_set8_at(L, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 16);
    cok_field_set8(L, b->record, COK_FIELD_CLASS, 8);
    dqk.pool.coins[4] = dqk.pool.coins[5] = dqk.pool.coins[6] = 1; /* the pool is freed at Exit */
    dq_combat_leave(&dqk);
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == 1348);
    CHECK(cok_field_u32(L, b->record, COK_FIELD_EXPERIENCE) == 613);

    /* The bank pays out (var 0x1f): 0427 gives nothing. */
    cok_field_set32(L, a->record, COK_FIELD_EXPERIENCE, 0);
    cok_field_set32(L, b->record, COK_FIELD_EXPERIENCE, 0);
    cok_ecl_store(&dqk.vm, 0x1f, 1);
    dqk.pool.coins[4] = dqk.pool.coins[5] = dqk.pool.coins[6] = 1; /* the pool is freed at Exit */
    dq_combat_leave(&dqk);
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == 0);
    cok_ecl_store(&dqk.vm, 0x1f, 0);

    /* A member out (status 1 counts it out, and it is standing too) and var 0x20 at 0: 0593's
     * out is 1, 01fb takes it down to 0 (var 0x20 is no more), and the divisor is 0. LDIV@ gives
     * 0xffffffff for the pool's 2452 (2a72: no error). a (class 2, str 16) gets LDIV(-1, 10) + -1
     * = -1, so 0xffffffff; b, out, is not awarded. The stop is at 0736. */
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 1);
    cok_ecl_store(&dqk.vm, 0x20, 0);
    cok_field_set32(L, a->record, COK_FIELD_EXPERIENCE, 0);
    cok_field_set32(L, b->record, COK_FIELD_EXPERIENCE, 0);
    dqk.pool.coins[4] = dqk.pool.coins[5] = dqk.pool.coins[6] = 1;
    dq_combat_leave(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == 0xffffffffu);
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == 0xffffffffu);
    CHECK(cok_field_u32(L, b->record, COK_FIELD_EXPERIENCE) == 0);
    CHECK(cok_dark_queen_end_state_of(&dqk).out == 0);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 0);
    cok_ecl_store(&dqk.vm, 0x20, 2);
    cok_field_set8(L, a->record, COK_FIELD_CLASS, 0);
    cok_field_set8(L, b->record, COK_FIELD_CLASS, 0);
    cok_field_set8_at(L, a->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 0);
    dqk.pool.coins[6] = 0;
}

/* Adds a record past the party (not_party 1, a combat record) with hostile 1, the status given,
 * its coins (steel 5, gems 7, jewelry 11) and its experience (+0x54, 100). */
static cok_character *dq_past_party(cok_adventure *adv, uint8_t status)
{
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *p = dq_member(adv, status, 1);
    p->combat = calloc(1, sizeof *p->combat);
    CHECK(p->combat != NULL);
    p->combat->not_party = 1;
    cok_field_set8(L, p->record, COK_FIELD_HOSTILE, 1);
    cok_field_set16_at(L, p->record, COK_FIELD_COINS, 4, 5);
    cok_field_set16_at(L, p->record, COK_FIELD_COINS, 5, 7);
    cok_field_set16_at(L, p->record, COK_FIELD_COINS, 6, 11);
    cok_field_set16(L, p->record, COK_FIELD_MONSTER_EXPERIENCE, 100);
    return p;
}

/* Empties the pool (its coins and its items). */
static void dq_clear_pool(cok_adventure *adv)
{
    cok_pool_free_items(&adv->pool);
    for (int k = 0; k < COK_COINS; ++k) adv->pool.coins[k] = 0;
}

/* Puts an item of type 0x27 with the bonus at the head of the pool. */
static void dq_pool_item(cok_adventure *adv, uint8_t bonus)
{
    const cok_rules_item_record *ir = &cok_rules_dark_queen.item_record;
    uint8_t it[COK_ITEM_SIZE] = {0};
    it[ir->type] = 0x27;
    it[ir->bonus] = bonus;
    CHECK(cok_adventure_pool_insert(adv, 0, it));
}

/* 75cc:01fb's pool items, the division and the records past the party (part 19b). An item
 * with a bonus above 0 adds 400 times it (a signed word: 82 is -32736), one with 0 or below
 * adds nothing; the last missile recovered (pool.missile, 1 + its index) stops the walk before
 * its item. The share is LDIV@ (2a72): a divisor of 0 gives 0xffffffff, a negative dividend 1.
 * A record past the party (not_party 1, hostile 1, status not 0, 3 or 9) sets DS:c7df, adds its
 * coins to the pool's 4-6 and its +0x54 to the sum, unless var 0x1e keeps its items (2a5); an
 * item whose +0x28 is not 0x69 moves to the pool first, in list order (02cb, part 21c), unless
 * a counted item merges (000b: a cited stop). */
static void test_dark_queen_pool_and_past_party(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's pool items and past party not run");
        return;
    }
    const cok_character_layout *L = cok_rules_dark_queen.character;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1);
    cok_ecl_store(&dqk.vm, 0x20, 1);

    /* Pool items over a and b, both standing (out 0), var 0x20 1: the divisor is 1. */
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dq_combat_leave(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == 1200); /* 3 * 400 */
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 82);
    dq_combat(&dqk);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == (uint32_t)-32736); /* 32800 as a word */
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 0xff); /* -1: nothing */
    dq_combat(&dqk);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == 0);
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 0); /* 0: nothing */
    dq_combat(&dqk);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == 0);

    /* The missile: 1 + its index. Missile 1 stops before the first item; with two items and
     * missile 2 the first counts and the second is stopped before. */
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dqk.pool.missile = 1;
    dq_combat(&dqk);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == 0);
    dq_pool_item(&dqk, 3); /* now two items; the missile's index moves on with the insert */
    dqk.pool.missile = 2;
    dq_combat(&dqk);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == 1200);

    /* Division by LDIV@ (no error): one out (b) and var 0x20 0 is a divisor of 0 (01fb's
     * decrement, 0 - 0). The pool's nothing is 0xffffffff; a negative dividend over 0 is 1;
     * over 2, the signed quotient. (With nobody out, the decrement wraps 0 to 255: -255.) */
    dq_clear_pool(&dqk);
    cok_ecl_store(&dqk.vm, 0x20, 0);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(cok_dark_queen_end_state_of(&dqk).share == 0xffffffffu);
    dq_pool_item(&dqk, 82); /* -32736 over 0 */
    dq_combat(&dqk);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == 1);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 0);
    cok_ecl_store(&dqk.vm, 0x20, 2);
    dq_combat(&dqk);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == (uint32_t)-16368);

    /* A divisor of -1: var 0x20 0 with two out (b and a third, c) is 0 - 1 after 01fb's
     * decrement, and the pool's 1226 steel is 2452 over -1. */
    dq_clear_pool(&dqk);
    cok_ecl_store(&dqk.vm, 0x20, 0);
    dqk.pool.coins[4] = 1226;
    cok_character *c = dq_member(&dqk, 1, 1);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 1);
    cok_field_set8(L, a->record, COK_FIELD_CLASS, 8); /* half: LDIV@ of the negative share */
    cok_field_set32(L, a->record, COK_FIELD_EXPERIENCE, 0);
    dq_combat(&dqk);
    CHECK(cok_dark_queen_end_state_of(&dqk).share == (uint32_t)-2452);
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == (uint32_t)-1226);
    cok_field_set8(L, a->record, COK_FIELD_CLASS, 0);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 0);
    cok_party_remove(&dqk.party, dqk.party.count - 1); /* c */
    CHECK(c != NULL && dqk.party.count == 2);

    /* A record past the party: not hostile, or status 0, 3 or 9, adds no coins and no sum (01fb).
     * 11b0 still removes it (its not_party 1, part 19d) and sets DS:c7df. a and b stand, so the
     * experience runs and its share is 0 with nothing in the pool. */
    cok_ecl_store(&dqk.vm, 0x20, 2);
    static const uint8_t quiet[] = {0, 3, 9, 2};
    for (size_t k = 0; k < sizeof quiet; ++k) {
        dq_clear_pool(&dqk);
        cok_dark_queen_set_monsters_present_for_test(&dqk, false);
        cok_character *p = dq_past_party(&dqk, quiet[k]);
        if (k == sizeof quiet - 1) cok_field_set8(L, p->record, COK_FIELD_HOSTILE, 0);
        dq_combat(&dqk);
        CHECK(dqk.pool.coins[4] == 0 && cok_dark_queen_end_state_of(&dqk).monsters_present);
        CHECK(dqk.party.count == 2); /* 11b0 removed p */
    }

    /* A record past the party, hostile with status 2: its coins (5, 7, 11) go to the pool's 4-6
     * and its +0x54 (100) joins the sum: 100 + 5 * 2 + 7 * 250 + 11 * 2200 over var 0x20 2. The
     * party's out is 0 (the loops stop at it), and DS:c7df is set. */
    dq_clear_pool(&dqk);
    cok_dark_queen_set_monsters_present_for_test(&dqk, false);
    cok_character *p = dq_past_party(&dqk, 2);
    dq_combat(&dqk); /* the menu's keys run out: the pool is kept for the checks below */
    CHECK(dqk.pool.coins[4] == 5 && dqk.pool.coins[5] == 7 && dqk.pool.coins[6] == 11);
    CHECK(cok_dark_queen_end_state_of(&dqk).monsters_present);
    CHECK(cok_dark_queen_end_state_of(&dqk).share ==
          (uint32_t)((100 + 5 * 2 + 7 * 250 + 11 * 2200) / 2));

    /* Its items (75cc:02cb, part 21c). var 0x1e keeps them (2a5): no move, the record goes. */
    const cok_rules_item_record *ir = &cok_rules_dark_queen.item_record;
    uint8_t it[COK_ITEM_SIZE] = {0};
    it[ir->type] = 0x27;
    dq_clear_pool(&dqk);
    p = dq_past_party(&dqk, 2);
    CHECK(cok_character_insert_item(p, p->item_count, it));
    cok_ecl_store(&dqk.vm, 0x1e, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.pool.item_count == 0);
    cok_ecl_store(&dqk.vm, 0x1e, 0);

    /* A first item of 0x69 keeps its items: 'i' is no move. */
    dq_clear_pool(&dqk);
    p = dq_past_party(&dqk, 2);
    it[ir->type] = 0x69;
    CHECK(cok_character_insert_item(p, p->item_count, it));
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.pool.item_count == 0);

    /* Two items, the first a 0x27 readied with a weight and name words, the second ITEM.DAT 1's
     * bytes, also readied: both go first in the pool, in list order, unreadied, with their weight
     * and words (the game's insert keeps +0x2a-+0x2d). An item already in the pool stays behind. */
    uint8_t one[COK_ITEM_SIZE] = {0}, two[COK_ITEM_SIZE] = {0}, before[COK_ITEM_SIZE] = {0};
    one[ir->type] = 0x27;
    one[ir->readied] = 1;
    one[ir->weight] = 0x34;
    one[ir->weight + 1] = 0x12;
    one[0x29] = 'A';
    one[0x2a] = 'B';
    one[0x2b] = 'C';
    memcpy(two + ir->file_at, dqk.item_table[1], COK_ITEM_ENTRY);
    two[ir->readied] = 1;
    before[ir->type] = 0x27;
    before[ir->bonus] = 3;
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    p = dq_past_party(&dqk, 2);
    CHECK(cok_character_insert_item(p, p->item_count, one));
    CHECK(cok_character_insert_item(p, p->item_count, two));
    one[ir->readied] = 0;
    two[ir->readied] = 0;
    dq_combat(&dqk);
    CHECK(dqk.pool.item_count == 3);
    CHECK(dqk.pool.item_count == 3 && memcmp(dqk.pool.items[0], one, COK_ITEM_SIZE) == 0);
    CHECK(dqk.pool.item_count == 3 && memcmp(dqk.pool.items[1], two, COK_ITEM_SIZE) == 0);
    CHECK(dqk.pool.item_count == 3 && memcmp(dqk.pool.items[2], before, COK_ITEM_SIZE) == 0);

    /* Two records past the party: the second's items come first (each record's go to index 0
     * on): with X (bonus 1) in the first and Y (bonus 2) in the second, the pool is Y, X. */
    uint8_t x[COK_ITEM_SIZE] = {0}, y[COK_ITEM_SIZE] = {0};
    x[ir->type] = 0x27;
    x[ir->bonus] = 1;
    y[ir->type] = 0x27;
    y[ir->bonus] = 2;
    dq_clear_pool(&dqk);
    cok_character *first = dq_past_party(&dqk, 2), *second = dq_past_party(&dqk, 2);
    CHECK(cok_character_insert_item(first, first->item_count, x));
    CHECK(cok_character_insert_item(second, second->item_count, y));
    dq_combat(&dqk);
    CHECK(dqk.pool.item_count == 2 && memcmp(dqk.pool.items[0], y, COK_ITEM_SIZE) == 0);
    CHECK(dqk.pool.item_count == 2 && memcmp(dqk.pool.items[1], x, COK_ITEM_SIZE) == 0);

    /* A first item with a count (+0x35) above 0, and a later item with +0x33 set, and a counted
     * item of the first's kind (count above 0, +0x36 below 2, the same bytes): 75cc:000b, cited,
     * stops before any item moves. The same list with the twin's weight (+0x2c) different moves,
     * in list order. */
    uint8_t f[COK_ITEM_SIZE] = {0}, g[COK_ITEM_SIZE] = {0}, h[COK_ITEM_SIZE] = {0};
    f[ir->type] = 0x27;
    f[ir->count] = 2;
    f[ir->weight] = 5;
    g[ir->type] = 0x29;
    g[0x33] = 1;
    memcpy(h, f, COK_ITEM_SIZE);
    h[ir->count] = 1;
    dq_clear_pool(&dqk);
    p = dq_past_party(&dqk, 2);
    CHECK(cok_character_insert_item(p, p->item_count, f));
    CHECK(cok_character_insert_item(p, p->item_count, g));
    CHECK(cok_character_insert_item(p, p->item_count, h));
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_UNPORTED &&
          strstr(cok_adventure_why(&dqk, dqk.vm.status), "dqk 75cc:000b") != NULL);
    CHECK(dqk.pool.item_count == 0);
    while (p->item_count != 0) cok_character_remove_item(p, 0);
    uint8_t h2[COK_ITEM_SIZE];
    memcpy(h2, h, COK_ITEM_SIZE);
    h2[ir->weight] = 6;
    CHECK(cok_character_insert_item(p, p->item_count, f));
    CHECK(cok_character_insert_item(p, p->item_count, g));
    CHECK(cok_character_insert_item(p, p->item_count, h2));
    dq_clear_pool(&dqk);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.pool.item_count == 3);
    CHECK(dqk.pool.item_count == 3 && memcmp(dqk.pool.items[0], f, COK_ITEM_SIZE) == 0);
    CHECK(dqk.pool.item_count == 3 && memcmp(dqk.pool.items[1], g, COK_ITEM_SIZE) == 0);
    CHECK(dqk.pool.item_count == 3 && memcmp(dqk.pool.items[2], h2, COK_ITEM_SIZE) == 0);
    dq_clear_pool(&dqk);
}

/* Whether item's file bytes (the item record's file_size at file_at) are the hex string. */
static bool dq_file_is(const uint8_t *item, const char *hex)
{
    const cok_rules_item_record *ir = &cok_rules_dark_queen.item_record;
    for (size_t k = 0; k < ir->file_size; ++k) {
        unsigned byte;
        if (sscanf(hex + 2 * k, "%2x", &byte) != 1 || item[ir->file_at + k] != byte) return false;
    }
    return hex[2 * ir->file_size] == '\0';
}

/* TREASURE ITEMS (6c70:2127, dark_queen.c's treasure_items): the header's three words (word 1000,
 * then imm 3 and 1: steel, gems, jewelry) add to the pool's coins 4-6; the fourth (n) is the list's
 * count. The items (218f-22a3): id 80 and 1 from the table, 0xff the random scroll (1a83: a
 * White Mage's and a Red Mage's, drawn from RandSeed), 0 and an id whose entry starts 0xff none;
 * each goes first in the pool, its bytes at +0x28 as the table has them, its weight (+0x2c) and
 * words 2-3 kept (the game's insert keeps them: Dark Queen's item has no link). */
static void test_dark_queen_treasure_items(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's TREASURE ITEMS not run");
        return;
    }
    dq_clear_pool(&dqk);
    DQK_RUN(&dqk, 0x27, 2, 0xe8, 0x03, 0, 3, 0, 1, 0, 0);
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(dqk.pool.coins[4] == 1000 && dqk.pool.coins[5] == 3 && dqk.pool.coins[6] == 1);
    CHECK(dqk.pool.item_count == 0);

    /* TREASURE ITEMS 0 0 0 5 : 1 0 255 255 80 from RandSeed 12345: the pool, head first, is id 80,
     * the Red Mage's scroll (the second 0xff), the White Mage's (the first), id 1; 16 draws. */
    dq_clear_pool(&dqk);
    dqk.vm.seed = 12345;
    DQK_RUN(&dqk, 0x27, 0, 0, 0, 0, 0, 0, 0, 5, 0, 1, 0, 0, 0, 255, 0, 255, 0, 80);
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(dqk.pool.item_count == 4);
    CHECK(dq_file_is(dqk.pool.items[0], "1e00701e0200dc0502000006000a000000"));
    CHECK(dq_file_is(dqk.pool.items[1], "276627880100b80b0100001000002e5b0f"));
    CHECK(dq_file_is(dqk.pool.items[2], "276627890100b80b0100002000005c540a"));
    CHECK(dq_file_is(dqk.pool.items[3], "1e00001e0100000000000000000a000000"));
    CHECK(dqk.vm.seed == 0x476726e9);
    CHECK(dqk.pool.coins[4] == 0 && dqk.pool.coins[5] == 0 && dqk.pool.coins[6] == 0);

    /* The weight of id 80 (+0x2c) is 2, kept after the insert (Dark Queen's item has no link). */
    CHECK(dqk.pool.items[0][0x2c] == 2);

    /* An id whose table entry starts 0xff adds nothing; the coins still add. */
    dq_clear_pool(&dqk);
    dqk.item_table[7][0] = 0xff;
    DQK_RUN(&dqk, 0x27, 0, 1, 0, 0, 0, 0, 0, 1, 0, 7);
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(dqk.pool.item_count == 0 && dqk.pool.coins[4] == 1);
    dq_clear_pool(&dqk);
}

/* The random scroll (6c70:1a83, 1a4e) from RandSeed 12345: a White Mage's scroll (r 1) with the
 * spells 0x5c, 0x54 and 0x0a, 9 draws; then a Red Mage's (r 2, 7 draws) and RandSeed 0x476726e9. */
static void test_dark_queen_random_scroll(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's random scroll not run");
        return;
    }
    uint8_t entry[COK_ITEM_ENTRY];
    uint32_t seed = 12345;
    cok_dark_queen_random_scroll(cok_game_rules(&dqk), &seed, entry);
    CHECK(seed == 0x44bac876);
    CHECK(memcmp(entry, "\x27\x66\x27\x89\x01\x00\xb8\x0b\x01\x00\x00\x20\x00\x00\x5c\x54\x0a",
                 COK_ITEM_ENTRY) == 0);
    cok_dark_queen_random_scroll(cok_game_rules(&dqk), &seed, entry);
    CHECK(seed == 0x476726e9);
    CHECK(memcmp(entry, "\x27\x66\x27\x88\x01\x00\xb8\x0b\x01\x00\x00\x10\x00\x00\x2e\x5b\x0f",
                 COK_ITEM_ENTRY) == 0);
}

/* 75cc:135c's treasure branch with no monsters, through 0593 (the party's after combat). The
 * flags = <> < > are cleared and <= >= kept (2093:0015 with DS:b2f5 and 4), var 0x2e is cleared;
 * 0593 sets b7a7, c7de, af3f and b1da from the records (its loops 1 to 3), removes the effects that
 * end with the battle (DS:631e; a record holding one stops, cited, part 27); when a member stands
 * it runs 01fb and 0427 (the experience and the award), then stops at its rest (75cc:0736). The
 * demonstration (DS:ae59) skips 0593 (1390 on, cited). */
static void test_dark_queen_after_combat(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's after combat not run");
        return;
    }
    const cok_character_layout *L = cok_rules_dark_queen.character;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1);
    cok_dark_queen_end_state st;

    /* Standing (status 0): 01fb and 0427, then 0736; the flags: four cleared, [4] and [5] kept.
     * DS:c7df is cleared by 1380 (set before; 11b0 would set it, part 19c). The party is a and
     * b, both standing: nothing is in the pool, so the share is 0 and the award adds nothing. */
    cok_dark_queen_set_monsters_present_for_test(&dqk, true);
    for (int k = 0; k < 6; ++k) dqk.vm.flags[k] = true;
    cok_ecl_set_var(&dqk.vm, COK_VAR_SURPRISE, 1);
    cok_ecl_store(&dqk.vm, 0x20, 2);
    cok_field_set8(L, a->record, COK_FIELD_AC, 99); /* 177e:0be2 recomputes the record's AC */
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(cok_field_u8(L, a->record, COK_FIELD_AC) != 99);
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == 0);
    CHECK(dqk.vm.flags[0] && !dqk.vm.flags[1] && !dqk.vm.flags[2] && !dqk.vm.flags[3]); /* 1427 */
    CHECK(dqk.vm.flags[4] && dqk.vm.flags[5]);
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_SURPRISE) == 0);
    st = cok_dark_queen_end_state_of(&dqk);
    CHECK(st.standing && !st.fled && st.out == 0 && !st.b7a7 && !st.monsters_present);
    CHECK(dqk.vm.mode == 4); /* COMBAT's ending after 135c: no 3D area, var 0x24 not 1 */

    /* Fled (status 3): 0736; c7de from loop 1, b7a7 cleared by loop 3 (67d-68f). */
    cok_field_set8(L, a->record, COK_FIELD_STATUS, 3);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 3);
    dq_pool_item(&dqk, 3); /* 135c's fled: the pool's items are freed (13e7), the flags 0 kept, 1 set */
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(dqk.pool.items == NULL && dqk.pool.item_count == 0);
    CHECK(!dqk.vm.flags[0] && dqk.vm.flags[1]); /* 13ae sets flag 1; 1427 is not run */
    st = cok_dark_queen_end_state_of(&dqk);
    CHECK(!st.standing && st.fled && st.out == 0 && !st.b7a7);
    dq_clear_pool(&dqk);

    /* Lost (status 2, inactive): nobody found, b7a7 stays set, both count out. The load is
     * asked, so 0736 removes the party (818-86e: 1e31 each, the count to 0) and the members
     * are made again for the rest of the test (a and b are freed). */
    cok_field_set8(L, a->record, COK_FIELD_STATUS, 2);
    cok_field_set8(L, a->record, COK_FIELD_ACTIVE, 0);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 2);
    cok_field_set8(L, b->record, COK_FIELD_ACTIVE, 0);
    /* The selection a block's entry keeps (DS:acc0) names a record removed here: the port selects none
     * after it, not the freed record. */
    dqk.vm.character = b->record;
    cok_ecl_keep_selection(&dqk.vm);
    dq_combat(&dqk);
    st = cok_dark_queen_end_state_of(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the continue prompt's key */
    CHECK(!st.standing && !st.fled && st.out == 2 && st.b7a7);
    CHECK(dqk.party.count == 0 && cok_ecl_var(&dqk.vm, COK_VAR_PARTY_SIZE) == 0);
    cok_ecl_restore_selection(&dqk.vm);
    CHECK(dqk.vm.character == NULL && !cok_ecl_selection_freed(&dqk.vm));

    /* Fled with b left behind: kept, b is a freed record after it (none selected, and a script that
     * reads it stops); a, who fled, stays selected. */
    for (int kept = 0; kept < 2; ++kept) {
        a = dq_member(&dqk, 3, 1);
        b = dq_member(&dqk, 2, 0);
        dqk.vm.character = kept == 0 ? b->record : a->record;
        cok_ecl_keep_selection(&dqk.vm);
        dq_combat(&dqk);
        CHECK(dqk.vm.status == COK_ECL_OK && dqk.party.count == 1);
        cok_ecl_restore_selection(&dqk.vm);
        CHECK(dqk.vm.character == (kept == 0 ? NULL : a->record));
        CHECK(cok_ecl_selection_freed(&dqk.vm) == (kept == 0));
        cok_party_free(&dqk.party);
    }
    dqk.vm.character = NULL;
    dqk.vm.selection_freed = dqk.vm.saved_freed = false;
    a = dq_member(&dqk, 2, 0);
    b = dq_member(&dqk, 2, 0);

    /* The gentle variable (0x1d) clears b7a7 when a member is found (active, status 2). A
     * b7a7 that stays set removes the party (818), so the members are made again for each run. */
    cok_field_set8(L, a->record, COK_FIELD_ACTIVE, 1);
    dq_combat(&dqk);
    st = cok_dark_queen_end_state_of(&dqk);
    CHECK(st.b7a7 && st.out == 1 && dqk.party.count == 0);
    a = dq_member(&dqk, 2, 1);
    b = dq_member(&dqk, 2, 0);
    cok_ecl_store(&dqk.vm, 0x1d, 1);
    dq_combat(&dqk);
    st = cok_dark_queen_end_state_of(&dqk);
    CHECK(!st.b7a7 && st.out == 1 && dqk.party.count == 2);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    cok_ecl_store(&dqk.vm, 0x1d, 0);

    /* The status and hostile are words (0593's cmpw, 5b7 and 680): a high byte of 1 makes
     * a's status 0x0100, not standing, and its hostile 0x0100, not 0, so loop 3 does not
     * clear b7a7 for it. Read as bytes, a would stand and b7a7 would clear. */
    cok_party_free(&dqk.party);
    a = dq_member(&dqk, 0, 1);
    b = dq_member(&dqk, 2, 0);
    cok_field_set8(L, a->record, COK_FIELD_STATUS, 0);
    cok_field_set8(L, a->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 2);
    cok_field_set8(L, b->record, COK_FIELD_ACTIVE, 0);
    a->record[0x65] = 1;
    a->record[0x67] = 1;
    dq_combat(&dqk);
    st = cok_dark_queen_end_state_of(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the continue prompt's key */
    CHECK(!st.standing && st.b7a7 && st.out == 1); /* b is inactive: out; a is not */

    /* An effect that ends with the battle (0x03, the first of DS:631e) on a record is removed
     * (017d, no flag: no handler); one that does not (0x01) stays. */
    cok_party_free(&dqk.party);
    a = dq_member(&dqk, 0, 1);
    b = dq_member(&dqk, 0, 1);
    cok_field_set8(L, a->record, COK_FIELD_STATUS, 0);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 0);
    cok_field_set8(L, b->record, COK_FIELD_ACTIVE, 1);
    CHECK(cok_character_add_effect(b, 0x01, 0, 0, false) != NULL);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(cok_character_add_effect(a, 0x03, 0, 0, false) != NULL);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && cok_character_find_effect(a, 0x03) == NULL);
    CHECK(cok_character_find_effect(b, 0x01) != NULL);

    /* The demonstration skips 0593 (1385): the mode is 6 (1390) and 11b0 removes the enemies, and 0593's
     * state stays (test_dark_queen_demo_treasure checks the mode 6 itself). */
    st = cok_dark_queen_end_state_of(&dqk);
    dqk.demo = true;
    for (int k = 0; k < 6; ++k) dqk.vm.flags[k] = true;
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.mode == 4); /* the COMBAT's ending sets the mode after 1390 (monster.c's battle) */
    CHECK(!dqk.vm.flags[0] && !dqk.vm.flags[3] && dqk.vm.flags[4] && dqk.vm.flags[5]);
    CHECK(cok_dark_queen_end_state_of(&dqk).b7a7 == st.b7a7 &&
          cok_dark_queen_end_state_of(&dqk).out == st.out);
    dqk.demo = false;
    cok_party_free(&dqk.party);
}

/* 75cc:11b0, after 0593 (135c, part 19d): a record past the party (its combat record's not_party
 * 1) is removed without the party's size (177e:1e31's first argument 1), and a hostile record in
 * the party (hostile word 1, inactive) is removed with it one less (its variable 0x20 counts 3
 * down to 2 once; the record past the party leaves it at 2). DS:c7df is set by either, variable
 * 0x15 counts the inactive one, the selection ends on the first record (1287), and a record that
 * stays loses its combat block (123b-126a). The stop is at 135c's 13a4. */
static void test_dark_queen_enemies(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's enemies not run");
        return;
    }
    const cok_character_layout *L = cok_rules_dark_queen.character;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_party_free(&dqk.party);
    cok_character *a = dq_member(&dqk, 0, 1);
    cok_character *h = dq_member(&dqk, 2, 0);
    cok_field_set8(L, h->record, COK_FIELD_HOSTILE, 1);
    cok_character *b = dq_member(&dqk, 0, 1);
    dq_past_party(&dqk, 0); /* m: a monster past the party, active */
    a->combat = calloc(1, sizeof *a->combat);
    CHECK(a->combat != NULL);
    cok_ecl_store(&dqk.vm, 0x20, 3);
    cok_dark_queen_set_monsters_present_for_test(&dqk, false);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(dqk.party.count == 2 && dqk.party.members[0] == a && dqk.party.members[1] == b);
    CHECK(cok_ecl_load_var(&dqk.vm, 0x15) == 1); /* h, inactive; m is active */
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_PARTY_SIZE) == 2); /* h counted, m not */
    CHECK(cok_dark_queen_end_state_of(&dqk).monsters_present);
    CHECK(dqk.vm.character == a->record); /* 1287, after b's selection (1f07) */
    CHECK(a->combat == NULL);
    cok_party_free(&dqk.party);

    /* REVIEW: var 0x15 cleared first (11ba) and counted for the inactive alone (11f4); the
     * hostile test a word (11dd: 0x0101 stays); loop 2 walks past the party (5e5, no bound). */
    a = dq_member(&dqk, 0, 1);
    cok_character *hw = dq_member(&dqk, 0, 1);
    hw->record[0x66] = 1;
    hw->record[0x67] = 1;
    cok_character *p1 = dq_past_party(&dqk, 0);
    cok_field_set8(L, p1->record, COK_FIELD_ACTIVE, 0);
    cok_character *p2 = dq_past_party(&dqk, 0);
    cok_field_set8(L, p2->record, COK_FIELD_ACTIVE, 0);
    dq_past_party(&dqk, 0); /* active */
    cok_ecl_store(&dqk.vm, 0x15, 7);
    cok_ecl_store(&dqk.vm, 0x20, 2);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(cok_ecl_load_var(&dqk.vm, 0x15) == 2);
    CHECK(dqk.party.count == 2 && dqk.party.members[1] == hw);
    cok_party_free(&dqk.party);
    dq_past_party(&dqk, 0);
    cok_ecl_store(&dqk.vm, 0x1d, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(!cok_dark_queen_end_state_of(&dqk).b7a7 && dqk.party.count == 0);
    cok_ecl_store(&dqk.vm, 0x1d, 0);
}

/* Whether cells x1-x2 of the text row of the snapshot hold ink: a pixel other than the window's
 * grey (0x17), which full_window clears the cells to before a line is drawn on it. */
static bool dq_ink(const uint8_t *snap, int row, int x1, int x2)
{
    for (int y = 8 * row; y < 8 * row + 8; ++y)
        for (int x = 8 * x1; x < 8 * (x2 + 1); ++x)
            if (snap[y * 320 + x] != 0x17) return true;
    return false;
}

/* Whether the text row is the same pixel for pixel in two snapshots. */
static bool dq_same_line(const uint8_t *a, const uint8_t *b, int row)
{
    for (int y = 8 * row; y < 8 * row + 8; ++y)
        for (int x = 8; x < 8 * 39; ++x)
            if (a[y * 320 + x] != b[y * 320 + x]) return false;
    return true;
}

/* One results scene in adv (a new adventure: the screen keeps its lines): a member of status and
 * active, a monster past the party (with the experience) when monster is set, the vars 0x1d and
 * 0x1f, then COMBAT with keys. The screen when the last key is read is snap: the results' bar
 * (or the lost party's continue prompt) waits for the first key, which keys does not give. */
static void dq_results_scene(cok_adventure *adv, uint8_t status, uint8_t active, bool monster,
                             uint16_t experience, uint16_t var1d, uint16_t var1f, uint8_t *snap)
{
    DQK_RUN(adv, DQK_CLEARMONSTERS);
    cok_party_free(&adv->party);
    dq_member(adv, status, active);
    if (monster) {
        cok_character *m = dq_past_party(adv, 0);
        cok_field_set16(cok_rules_dark_queen.character, m->record, COK_FIELD_MONSTER_EXPERIENCE,
                        experience);
    }
    cok_ecl_store(&adv->vm, 0x1d, var1d);
    cok_ecl_store(&adv->vm, 0x1f, var1f);
    cok_ecl_store(&adv->vm, 0x20, 2);
    dq_keys("");
    memset(dq_shown, 0, sizeof dq_shown);
    dq_watch = adv;
    DQK_RUN(adv, DQK_COMBAT);
    dq_watch = NULL;
    memcpy(snap, dq_shown, sizeof dq_shown);
}

/* A fled party (a status 3 member, nobody standing: a standing one would clear the fled flag,
 * 694-6aa) with a killed monster of the given experience: the share is the experience over the
 * party's count (var 0x20), which the results print. */
static void share_scene(cok_adventure *adv, uint16_t experience, uint8_t *snap)
{
    DQK_RUN(adv, DQK_CLEARMONSTERS);
    cok_party_free(&adv->party);
    dq_member(adv, 3, 1);
    cok_character *m = dq_past_party(adv, 2); /* a killed monster: its experience counts */
    cok_field_set16(cok_rules_dark_queen.character, m->record, COK_FIELD_MONSTER_EXPERIENCE,
                    experience);
    cok_ecl_store(&adv->vm, 0x1d, 0);
    cok_ecl_store(&adv->vm, 0x1f, 0);
    cok_ecl_store(&adv->vm, 0x20, 1);
    dq_keys("");
    memset(dq_shown, 0, sizeof dq_shown);
    dq_watch = adv;
    DQK_RUN(adv, DQK_COMBAT);
    dq_watch = NULL;
    memcpy(snap, dq_shown, sizeof dq_shown);
}

/* COMBAT's results and the lost party's lines (75cc:091f, 1460), on the screen when the bar or
 * the continue prompt waits for its key (dq_read). The rows: 3 the result, 5 and 7 "each
 * character receives" and "experience points." (unless var 0x1f), 10 the treasure. The fled
 * share is 0 whatever the monster's experience; the fled coins are cleared before the treasure
 * menu. The vars and the monsters are cleared at the end (14eb-151b). */
static void test_dark_queen_results(void)
{
    static cok_adventure won, won_1f, lost_fight, lost_party, all, share_a, share_b, coins;
    static uint8_t snap[7][320 * 200];
    cok_adventure *every[] = {&won, &won_1f, &lost_fight, &lost_party, &all, &share_a, &share_b,
                              &coins};
    for (size_t k = 0; k < sizeof every / sizeof every[0]; ++k)
        if (!dq_open(every[k])) {
            puts("monster: DQKAssets not found; Dark Queen's results not run");
            return;
        }

    /* The won result: a standing member and a monster past the party (var 0x1d set: the member
     * is standing, so the result is won). Rows 3, 5, 7 and 10. */
    dq_results_scene(&won, 0, 1, true, 100, 1, 0, snap[0]);
    CHECK(dq_ink(snap[0], 3, 1, 16) && dq_ink(snap[0], 5, 1, 16) && dq_ink(snap[0], 7, 1, 16));
    CHECK(dq_ink(snap[0], 10, 1, 16));
    /* Var 0x1f set: rows 5 and 7 are not printed, the result still is. */
    dq_results_scene(&won_1f, 0, 1, true, 100, 1, 1, snap[1]);
    CHECK(dq_ink(snap[1], 3, 1, 16) && !dq_ink(snap[1], 5, 1, 16) && !dq_ink(snap[1], 7, 1, 16));
    CHECK(dq_same_line(snap[0], snap[1], 3));

    /* The lost result: nobody standing (a status 2 and found by var 0x1d, so b7a7 is clear) and
     * a monster past the party: "you have lost the fight." on row 3. */
    dq_results_scene(&lost_fight, 2, 1, true, 100, 1, 0, snap[2]);
    CHECK(dq_ink(snap[2], 3, 1, 16) && !cok_dark_queen_end_state_of(&lost_fight).b7a7);

    /* The lost party (b7a7: the member out, no monster): the three words on rows 5 to 7, then
     * the continue prompt, which waits. */
    cok_ecl_store(&lost_party.vm, 0x12, 4); /* the text's speed: 12 ms a character */
    lost_party.vm.seed = 12345;
    dq_results_scene(&lost_party, 2, 0, false, 0, 0, 0, snap[3]);
    /* DS:ae65 is set (14eb, the start): each of the 98 characters draws random(1000) (1a62:0311's
     * 1df9:052a), the original's RandSeed at 5f07:0987 in dqk_treasure's lost flow. */
    CHECK(lost_party.vm.seed == 0xfc7bdf17u);
    CHECK(dq_ink(snap[3], 5, 2, 16) && dq_ink(snap[3], 6, 2, 16) && dq_ink(snap[3], 7, 2, 16));
    CHECK(cok_dark_queen_end_state_of(&lost_party).b7a7);

    /* The end of the results with the key: vars 0x01, 0x2f, 0x1c, 0x1e, 0x1d and 0x1f are
     * cleared (14eb-150d), and 151b clears the monsters: the undead, the loaded flag and count,
     * and the next icon slot (8). */
    static const uint16_t vars[] = {0x01, 0x2f, 0x1c, 0x1e, 0x1d, 0x1f};
    DQK_RUN(&all, DQK_CLEARMONSTERS);
    cok_party_free(&all.party);
    dq_member(&all, 0, 1);
    dq_past_party(&all, 0);
    for (size_t k = 0; k < sizeof vars / sizeof vars[0]; ++k) cok_ecl_store(&all.vm, vars[k], 1);
    all.undead = 3;
    all.icon_slot = 12;
    cok_ecl_store(&all.vm, 0x20, 2);
    dq_combat(&all);
    CHECK(all.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the result's key, no more */
    for (size_t k = 0; k < sizeof vars / sizeof vars[0]; ++k)
        CHECK(cok_ecl_load_var(&all.vm, vars[k]) == 0);
    CHECK(all.undead == 0 && all.icon_slot == 8);

    /* The fled party with a monster's experience (100) and with none: the line "each character
     * receives" is the same pixel for pixel, the share is 0 when fled. */
    /* DS:ae4f is written by 01fb alone (75cc:0716: a member standing), so a fled COMBAT after a
     * won one keeps the won share (here it stops at the treasure menu, its share made): 091f's
     * 957-95c prints 0 all the same. */
    DQK_RUN(&share_a, DQK_CLEARMONSTERS);
    cok_party_free(&share_a.party);
    dq_member(&share_a, 0, 1);
    cok_field_set16(cok_rules_dark_queen.character, dq_past_party(&share_a, 2)->record,
                    COK_FIELD_MONSTER_EXPERIENCE, 100);
    cok_ecl_store(&share_a.vm, 0x1d, 0);
    cok_ecl_store(&share_a.vm, 0x1f, 0);
    cok_ecl_store(&share_a.vm, 0x20, 2);
    dq_combat(&share_a);
    uint32_t won_share = cok_dark_queen_end_state_of(&share_a).share;
    CHECK(won_share != 0);
    share_scene(&share_a, 100, snap[4]);
    CHECK(cok_dark_queen_end_state_of(&share_a).share == won_share);
    share_scene(&share_b, 0, snap[5]);
    CHECK(dq_ink(snap[4], 5, 1, 16) && dq_ink(snap[5], 5, 1, 16));
    CHECK(dq_same_line(snap[4], snap[5], 5));

    /* The lost fight after a won one in the same adventure: 9d7-9dc sets the share 0 (the line
     * "each character receives 0", rows 5 and 7), though DS:ae4f keeps the won share (01fb alone
     * writes it). */
    DQK_RUN(&lost_fight, DQK_CLEARMONSTERS);
    cok_party_free(&lost_fight.party);
    dq_member(&lost_fight, 0, 1);
    cok_field_set16(cok_rules_dark_queen.character, dq_past_party(&lost_fight, 2)->record,
                    COK_FIELD_MONSTER_EXPERIENCE, 100);
    cok_ecl_store(&lost_fight.vm, 0x1d, 0);
    cok_ecl_store(&lost_fight.vm, 0x1f, 0);
    cok_ecl_store(&lost_fight.vm, 0x20, 2);
    dq_combat(&lost_fight);
    CHECK(cok_dark_queen_end_state_of(&lost_fight).share != 0);
    dq_results_scene(&lost_fight, 2, 1, true, 100, 1, 0, snap[6]);
    CHECK(dq_same_line(snap[2], snap[6], 5) && dq_same_line(snap[2], snap[6], 7));

    /* The fled coins (4-6) and items go before the treasure menu (091f's 934 and 13e7): with
     * the key, the run goes on past the results (no 0e93 stop), and the coins are 0 at the end. */
    DQK_RUN(&coins, DQK_CLEARMONSTERS);
    cok_party_free(&coins.party);
    dq_member(&coins, 3, 1);
    dq_past_party(&coins, 2);
    coins.pool.coins[4] = 5;
    coins.pool.coins[6] = 7;
    dq_combat(&coins);
    CHECK(coins.vm.status == COK_ECL_OK && dq_quiet.at == 1);
    CHECK(coins.pool.coins[4] == 0 && coins.pool.coins[5] == 0 && coins.pool.coins[6] == 0);
    CHECK(coins.pool.items == NULL);

    for (size_t k = 0; k < sizeof every / sizeof every[0]; ++k) cok_adventure_close(every[k]);
}

/* 75cc:0736's loop A with no load asked (DS:b7a7 clear), as 0593 leaves the party: a standing
 * member (a) keeps b7a7 clear, so the loop walks the party. Status 4 is revived (7bb) when its hit
 * points (+0x198) are above 0, or with var 0x1d (777: hit points 1), else it stays 4; status 5
 * is revived with var 0x1d and becomes 4 without it (76c, 78e). Fled (DS:c7de, from a status 3
 * member) removes each member not status 3 (7d8, with the count, var 0x20, one less). */
static void test_dark_queen_rest(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's rest after combat not run");
        return;
    }
    const cok_character_layout *L = cok_rules_dark_queen.character;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 4, 0);
    cok_dark_queen_end_state st;
    cok_field_set8(L, b->record, COK_FIELD_HIT_POINTS, 0);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 4);
    cok_ecl_store(&dqk.vm, 0x20, 2);

    /* Status 4, no hit points, var 0x1d clear: stays 4 (7a4, 7ca). */
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(cok_field_u8(L, b->record, COK_FIELD_STATUS) == 4);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_ACTIVE) == 0);

    /* Status 4 with var 0x1d set: revived (777): status 0, active, hit points 1. */
    cok_ecl_store(&dqk.vm, 0x1d, 1);
    dq_combat(&dqk);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_HIT_POINTS) == 1);
    cok_ecl_store(&dqk.vm, 0x1d, 0);

    /* Status 4 with hit points: revived (7bb), the hit points kept. */
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 4);
    cok_field_set8(L, b->record, COK_FIELD_ACTIVE, 0);
    cok_field_set8(L, b->record, COK_FIELD_HIT_POINTS, 3);
    dq_combat(&dqk);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_HIT_POINTS) == 3);

    /* Status 5 without var 0x1d becomes 4 (78e); with it, revived with 1 hit point. */
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 5);
    dq_combat(&dqk);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_STATUS) == 4);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 5);
    cok_ecl_store(&dqk.vm, 0x1d, 1);
    dq_combat(&dqk);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_HIT_POINTS) == 1);
    cok_ecl_store(&dqk.vm, 0x1d, 0);

    /* Fled: a status 2 member (c, active) is removed, the count one less (7d8, 1e31 with 0, 1);
     * the status 3 member is revived (7bb). b7a7 stays clear: the status 3 member is not hostile
     * with status 3 (loop 3). */
    cok_character *c = dq_member(&dqk, 2, 1);
    cok_field_set8(L, a->record, COK_FIELD_STATUS, 3);
    cok_field_set8(L, b->record, COK_FIELD_STATUS, 3);
    cok_ecl_store(&dqk.vm, 0x20, 3);
    size_t before = dqk.party.count;
    dqk.vm.character = c->record; /* the selection on the member removed (7d8) */
    dq_combat(&dqk);
    st = cok_dark_queen_end_state_of(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(st.fled && !st.b7a7 && dqk.party.count == before - 1);
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_PARTY_SIZE) == 2);
    CHECK(cok_field_u8(L, a->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_STATUS) == 0);
    /* 1f07-1f31 leave the selection on b (the one before c), but 11b0 then sets the first
     * record (1287: a), which the stop shows. */
    CHECK(dqk.vm.character == a->record);
    cok_party_free(&dqk.party);

    /* m1: a lost party (818-86e) leaves var 0x20 at 0 whatever it was: 9 less two removals
     * would be 7. Both are out (status 2, inactive) and b7a7 stays set. */
    a = dq_member(&dqk, 2, 0);
    b = dq_member(&dqk, 2, 0);
    cok_ecl_store(&dqk.vm, 0x20, 9);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the continue prompt's key */
    CHECK(dqk.party.count == 0 && cok_ecl_var(&dqk.vm, COK_VAR_PARTY_SIZE) == 0);
    CHECK(cok_dark_queen_end_state_of(&dqk).b7a7);
    cok_party_free(&dqk.party);

    /* m2: a standing member (a) clears the fled flag (694-6aa), so the status 3 member (b)
     * is revived (7bb) and kept, not removed. */
    a = dq_member(&dqk, 0, 1);
    b = dq_member(&dqk, 3, 0);
    cok_ecl_store(&dqk.vm, 0x20, 2);
    dq_combat(&dqk);
    st = cok_dark_queen_end_state_of(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the results' key, no more */
    CHECK(!st.fled && !st.b7a7 && dqk.party.count == 2);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, b->record, COK_FIELD_ACTIVE) == 1);
    cok_party_free(&dqk.party);

    /* m4: loop A stops at a record past the party (804-810): a status 4 member with hit points
     * after it is not revived. The record past the party is removed by 11b0 (part 19d), so the
     * member after it, c, shows the stop: c keeps status 4. */
    a = dq_member(&dqk, 0, 1);
    dq_past_party(&dqk, 4);
    cok_character *k4 = dq_member(&dqk, 4, 1);
    cok_field_set8(L, k4->record, COK_FIELD_HIT_POINTS, 5);
    dq_combat_leave(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4);
    CHECK(dqk.party.count == 2 && dqk.party.members[1] == k4);
    CHECK(cok_field_u8(L, k4->record, COK_FIELD_STATUS) == 4);
    cok_party_free(&dqk.party);

    /* A knight of no order (+0xa6 1, order +0x19a 0): the award's may-train (177e:1fe5) stops
     * at its row, 177e:1f39, cited (part 19c). */
    a = dq_member(&dqk, 0, 1);
    a->record[0xa6] = 1; /* the knight's level (LEVEL(c, 1)) */
    cok_field_set8(L, a->record, COK_FIELD_KNIGHT_ORDER, 0);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_UNPORTED &&
          strstr(cok_adventure_why(&dqk, dqk.vm.status), "dqk 177e:1f39") != NULL);
    cok_party_free(&dqk.party);
}

/* The party at the battle's set-up (the battlefield hook, 3cb2:1c58, after the appends): the
 * battle's end (5045:0001, then 135c's 11b0) removes the monsters, so the checks read this copy. */
static struct {
    size_t count;
    char names[16][16];
    uint8_t icon[16], hp[16], hp89[16], hostile[16], status[16], npc[16];
    unsigned monsters, icon_slot, undead;
    bool cpic8; /* slot 8 holds CPIC 64 and 64 + 0x80 */
} at_setup;

static bool cpic_holds(const cok_adventure *adv, unsigned slot, unsigned image, unsigned id);

static void battlefield_copy(cok_adventure *adv, void *context)
{
    (void)context;
    const cok_character_layout *L = cok_rules_dark_queen.character;
    at_setup.count = adv->party.count;
    at_setup.monsters = adv->monsters;
    at_setup.icon_slot = adv->icon_slot;
    at_setup.undead = adv->undead;
    at_setup.cpic8 = cpic_holds(adv, 8, 0, 64) && cpic_holds(adv, 8, 1, 64 + 0x80);
    for (size_t i = 0; i < adv->party.count && i < 16; ++i) {
        const uint8_t *r = adv->party.members[i]->record;
        cok_field_name(L, r, at_setup.names[i]);
        at_setup.icon[i] = cok_field_u8(L, r, COK_FIELD_ICON);
        at_setup.hp[i] = r[0x198];
        at_setup.hp89[i] = r[0x89];
        at_setup.hostile[i] = r[0x66];
        at_setup.status[i] = r[0x64];
        at_setup.npc[i] = r[0x9b];
    }
}

/* LOAD MONSTER 64 x2 and 49 x1 register, COMBAT appends the SHARKMEN and the MINOTAUR, then
 * 170e's ten GORGONs (the icon in slot 10). The battle is over before any round (no party), so
 * 5045:0001 runs and 135c's treasure branch (11b0 removes the monsters) finishes it; the checks
 * read the party at the set-up. CLEARMONSTERS resets the slots and the undead count, as
 * 75cc:151b does (DS:ad6b to 8, DS:c2ed to 0). */
static bool r9b_bits(size_t i)
{
    return (at_setup.npc[i] & 0x32) == 0x32;
}

static void test_dark_queen_appends(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's appends not run");
        return;
    }
    /* Registered only: no record yet, the flag set, the slots taken. */
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.party.count == 0);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 64, 0, 2, 0, 64);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 49, 0, 1, 0, 49);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.party.count == 0 && dqk.monsters_loaded);
    CHECK(dqk.icon_slot == 10 && dqk.monsters == 0);
    CHECK(dqk.monster_slots[8].id == 64 && dqk.monster_slots[8].count == 2 &&
          dqk.monster_slots[8].icon == 64);
    CHECK(dqk.monster_slots[9].id == 49 && dqk.monster_slots[9].count == 1);

    /* COMBAT appends them (the setup's event 8 runs the SHARKMEN's 0x64 and the GORGONS' 0xc3,
     * 78e4:14d1 and 4949), the battle's end runs, and the run goes on to its end. */
    memset(&at_setup, 0, sizeof at_setup);
    dqk.hooks.battlefield = battlefield_copy;
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.party.count == 0 && !dqk.monsters_loaded);
    CHECK(at_setup.count == 13 && at_setup.monsters == 13 && at_setup.icon_slot == 11);
    CHECK(at_setup.undead == 0);
    static const char *names[] = {"SHARKMAN", "SHARKMAN", "MINOTAUR"};
    for (size_t i = 0; i < 13; ++i) {
        if (i < 3) CHECK(strcmp(at_setup.names[i], names[i]) == 0);
        else CHECK(strcmp(at_setup.names[i], "GORGON") == 0);
        /* The icon slots: 8 for the SHARKMEN, 9 for the MINOTAUR, 10 for 170e's. */
        CHECK(at_setup.icon[i] == (i < 2 ? 8 : i == 2 ? 9 : 10));
        if (i >= 3) { /* 170e's: status 9, the NPC bits, hostile 0 (var 0x3a is 0). */
            CHECK(at_setup.status[i] == 9 && at_setup.hostile[i] == 0 && r9b_bits(i));
        }
    }

    /* CLEARMONSTERS (75cc:151b): the flag and the count, the undead count, and the next icon slot
     * back to 8 (the block's start, 6c70:0001, does the same). The next COMBAT with none loaded
     * and no vault or temple wanted: the treasure runs and the run goes on (5f07:081b's last
     * branch, 75cc:135c). */
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    CHECK(dqk.vm.status == COK_ECL_OK && !dqk.monsters_loaded && dqk.monsters == 0);
    CHECK(dqk.icon_slot == 8 && dqk.undead == 0 && dqk.party.count == 0);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 1); /* the lost party's continue prompt */

    /* A new block's LOAD MONSTER takes slot 8 again, one SHARKMAN and 170e's ten GORGONs: the
     * difficulty scales the hostile SHARKMAN's hit points by (d + 1) / 4 (6c70:29fc), at least
     * 1; var 0x27 is the difficulty. */
    cok_character base;
    CHECK(cok_monster_read(&dqk, 64, &base));
    uint8_t hp = base.record[0x198], hostile = base.record[0x66];
    cok_character_free(&base);
    CHECK(hostile == 1 && hp > 1);
    cok_ecl_set_var(&dqk.vm, COK_VAR_DIFFICULTY, 1);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 64, 0, 1, 0, 64);
    memset(&at_setup, 0, sizeof at_setup);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && at_setup.count == 11);
    CHECK(at_setup.hp[0] == (uint8_t)(2 * hp / 4) && at_setup.hp89[0] == (uint8_t)(2 * hp / 4));
    cok_ecl_set_var(&dqk.vm, COK_VAR_DIFFICULTY, 3);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 64, 0, 1, 0, 64);
    memset(&at_setup, 0, sizeof at_setup);
    dq_combat(&dqk);
    CHECK(at_setup.hp[0] == hp);
    dqk.hooks.battlefield = NULL;
    cok_adventure_close(&dqk);
}

/* Whether queen_icon's slot and image hold record id of the CPIC file, byte for byte. */
static bool cpic_holds(const cok_adventure *adv, unsigned slot, unsigned image, unsigned id)
{
    uint8_t *bytes = NULL;
    size_t n = 0;
    hlib_library lib;
    const uint8_t *want = NULL, *got = NULL;
    size_t want_size = 0, got_size = 0;
    bool ok = hlib_read_file("DQKAssets/DISK2/CPIC.TLB", &bytes, &n) == HLIB_OK &&
              hlib_parse(bytes, n, &lib) == HLIB_OK &&
              hlib_record(&lib, id, &want, &want_size) == HLIB_OK &&
              queen_icon(adv, slot, image, &got, &got_size) && got_size == want_size &&
              memcmp(got, want, want_size) == 0;
    free(bytes);
    return ok;
}

/* The block of the load check (dqk_fight.py's flow clear): LOAD MONSTER 49 x1,
 * CLEARMONSTERS, LOAD MONSTER 64 x1, COMBAT. The first monster's slot and record
 * are forgotten, so the SHARKMAN takes slot 8, and 170e's icon takes slot 9 (the
 * original's 17 records, c6f1 11, ad6b 10). */
static void test_dark_queen_clear_between(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) return;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 49, 0, 1, 0, 49);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.icon_slot == 8 && !dqk.monsters_loaded);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 64, 0, 1, 0, 64);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.icon_slot == 9);
    CHECK(dqk.monster_slots[8].id == 64 && dqk.monster_slots[8].count == 1);
    memset(&at_setup, 0, sizeof at_setup);
    dqk.hooks.battlefield = battlefield_copy;
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(at_setup.count == 11 && at_setup.monsters == 11 && at_setup.icon_slot == 10);
    /* LOAD MONSTER 64 loaded its icon into slot 8 (29fc:2b0b): CPIC 64 and 64 + 0x80, at the
     * set-up (11b0 removes the monsters' icons after it). */
    CHECK(at_setup.cpic8);
    CHECK(strcmp(at_setup.names[0], "SHARKMAN") == 0);
    cok_adventure_close(&dqk);
}

/* Six LOAD MONSTERs (slots 8 to 13), then COMBAT: 170e's icon takes slot 14, so
 * the icon slots are 15 (the original's 22 records, c6f1 16, ad6b 15). The
 * monsters' icons load as they register (204c:00df, CPIC): no icon slot error. The ZOMBIE
 * and the WRAITH are undead, one count each (29fc's 2ad6, once per slot). */
static void test_dark_queen_six_loads(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) return;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    static const uint8_t ids[6] = {64, 49, 41, 37, 36, 64};
    for (size_t i = 0; i < 6; ++i)
        DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, ids[i], 0, 1, 0, ids[i]);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.icon_slot == 14);
    memset(&at_setup, 0, sizeof at_setup);
    dqk.hooks.battlefield = battlefield_copy;
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(at_setup.count == 16 && at_setup.monsters == 16 && at_setup.icon_slot == 15);
    CHECK(at_setup.undead == 2);
    cok_adventure_close(&dqk);
}

/* One ZOMBIE (undead) fought, then CLEARMONSTERS: the undead count goes to 0
 * (75cc:151b's movb 0 to DS:c2ed); the records stay. */
static void test_dark_queen_undead_clear(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) return;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 37, 0, 1, 0, 37);
    memset(&at_setup, 0, sizeof at_setup);
    dqk.hooks.battlefield = battlefield_copy;
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && at_setup.undead == 1);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.undead == 0 && dqk.icon_slot == 8);
    CHECK(dqk.party.count == 0); /* the battle's end removed the ZOMBIE and 170e's ten GORGONs */
    cok_adventure_close(&dqk);
}
/* One battle outside 3D from a fresh adventure's block: CLEARMONSTERS, LOAD MONSTER 64, with
 * var 0x1a2 (the Abyss's state, the open ground's flags index) TERRAIN, then COMBAT. Returns the
 * status. */
static cok_ecl_status open_ground_fight(cok_adventure *adv, uint16_t terrain)
{
    DQK_RUN(adv, DQK_CLEARMONSTERS);
    DQK_RUN(adv, DQK_LOAD_MONSTER, 0, 64, 0, 1, 0, 64);
    cok_ecl_set_var(&adv->vm, COK_VAR_ABYSS, terrain);
    DQK_RUN(adv, DQK_COMBAT);
    return adv->vm.status;
}

/* The open ground's flags index (combat.c build(): var 0x1a2 indexes DS:5d7b, 32 entries,
 * 59c7:0783).
 * Var 0 (flags 0x00) and 1 (0x18, a value blocks 64 and 66 store) give different cells from the
 * same seed; 32 is past the table, so the battle stops with COK_ECL_UNDEFINED. A build() that used
 * type 15 for every index would fail the first check (the same cells) and the last (no stop). */
static void test_dark_queen_open_ground_flags(void)
{
    static cok_adventure a, b, c;
    if (!dq_open(&a)) return;
    CHECK(dq_open(&b) && dq_open(&c));
    CHECK(open_ground_fight(&a, 0) == COK_ECL_OK);
    CHECK(open_ground_fight(&b, 1) == COK_ECL_OK);
    CHECK(memcmp(a.combat.cells, b.combat.cells, sizeof a.combat.cells) != 0);
    CHECK(open_ground_fight(&c, 32) == COK_ECL_UNDEFINED);
    CHECK(strstr(cok_adventure_why(&c, c.vm.status), "var 0x1a2 is 32, past its flags") != NULL);
    cok_adventure_close(&a);
    cok_adventure_close(&b);
    cok_adventure_close(&c);
}

/* The encounter (dqk_fight.py's flow encounter): SETUP MONSTERS (sprite, distance
 * wanted, close-up, ambush) puts the distance wanted in var 0x38 and the distance in
 * 0x37, the open squares ahead (6c70:01c3) or the wanted, whichever is less; a wanted
 * 16 is 2 in both (2db1's 2e1c); with no 3D area the open squares set 0x38 to 2
 * (01d9-01e4). APPROACH steps one square nearer, not past 0. COMBAT lowers 0x37 to the
 * open squares before its text (5f07:088f-08ba). The sprite and close-up flags are the
 * drawing's (dark_queen.c's encounter). Skipped without DQKAssets. */
#define DQK_SETUP 0x0c
#define DQK_APPROACH 0x0d
static void test_dark_queen_encounter(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) return;
    static uint8_t map[0x402];
    memset(map, 0, sizeof map);
    CHECK(cok_view_set_map(&dqk.view, map, sizeof map));
    dqk.view.wrap = true;
    dqk.vm.map_x = 7;
    dqk.vm.map_y = 7;
    dqk.vm.direction = 0;
    cok_ecl_set_var(&dqk.vm, COK_VAR_3D, 1);
    cok_ecl_set_var(&dqk.vm, COK_VAR_DISTANCE, 9);
    /* Sprite 82, a distance wanted of 5 (the open squares are 2), no close-up. */
    DQK_RUN(&dqk, DQK_SETUP, 0, 82, 0, 5, 0, 0xff, 0, 0);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.sprite_id == 82 && dqk.closeup_id == 0xff);
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_DISTANCE_WANTED) == 5);
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_DISTANCE) == 2);
    /* A wanted 16 is 2 squares, in both vars. */
    DQK_RUN(&dqk, DQK_SETUP, 0, 82, 0, 16, 0, 0xff, 0, 0);
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_DISTANCE_WANTED) == 2 &&
          cok_ecl_var(&dqk.vm, COK_VAR_DISTANCE) == 2);
    /* No 3D area: the open squares set the distance wanted to 2, as they set 0x38 in
     * the original, whatever the wanted was. */
    cok_ecl_set_var(&dqk.vm, COK_VAR_3D, 0);
    cok_ecl_set_var(&dqk.vm, COK_VAR_DISTANCE, 9);
    DQK_RUN(&dqk, DQK_SETUP, 0, 82, 0, 9, 0, 0xff, 0, 0);
    CHECK(dqk.vm.status == COK_ECL_OK && cok_ecl_var(&dqk.vm, COK_VAR_DISTANCE_WANTED) == 2 &&
          cok_ecl_var(&dqk.vm, COK_VAR_DISTANCE) == 2);
    cok_ecl_set_var(&dqk.vm, COK_VAR_3D, 1);
    /* APPROACH steps one square at a time, and stops at 0. */
    DQK_RUN(&dqk, DQK_APPROACH);
    CHECK(dqk.vm.status == COK_ECL_OK && cok_ecl_var(&dqk.vm, COK_VAR_DISTANCE) == 1);
    DQK_RUN(&dqk, DQK_APPROACH);
    DQK_RUN(&dqk, DQK_APPROACH);
    CHECK(dqk.vm.status == COK_ECL_OK && cok_ecl_var(&dqk.vm, COK_VAR_DISTANCE) == 0);
    /* In mode 4 the sprite is loaded and drawn at distance 0, with its close-up (PICTURE
     * 14, PICA's record 14), which comes at 0 only. The block's end (EXIT, which dq_run
     * adds) clears the sprite's and close-up's flags as the original's EXIT does, so
     * the sprite shown (DS:884d, which EXIT keeps) is what is checked. */
    dqk.vm.mode = 4;
    DQK_RUN(&dqk, DQK_SETUP, 0, 82, 0, 0, 0, 14, 0, 0);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.sprite_shown && dqk.closeup_id == 14);
    CHECK(dqk.error[0] == '\0');
    /* COMBAT lowers the distance to the open squares (2) before its text, and the
     * battle's records are made (59c7:0f7b), and the battle stops at its placement (1864). */
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 64, 0, 1, 0, 64);
    cok_ecl_set_var(&dqk.vm, COK_VAR_DISTANCE, 5);
    dq_combat(&dqk);
    /* The fixture has no party, so the view's origin is the sharkman's (x - 3, y - 3) and y 2
     * gives -1: the arena's redraw draws the view past the map's top edge, which the port
     * refuses (queen_arena.c), so the battle stops there (UNDEFINED, not 5045:078b). */
    CHECK(dqk.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(dqk.error, "past the map") != NULL);
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_DISTANCE) == 2);
    cok_adventure_close(&dqk);
}
/* PICTURE 0xff (5f07:0511-054b) draws the view again where a sprite or a picture covers
 * it (DS:b419, ae64), then forgets the sprite and close-up (DS:c6f6), so a SETUP after it
 * loads its own sprite (SPRIT 5 is missing: the load fails). PICTURE n sets the close-up
 * (DS:c6f7, 5f07:04ae), so a SETUP after it draws no sprite (6c70:0255). Each block ends
 * with EXIT, which forgets DS:c6f6 and ae64 but keeps DS:b419, so the checks read what
 * the block left. */
#define DQK_PICTURE 0x0e
static void test_dark_queen_picture_flags(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) return;
    static uint8_t map[0x402];
    memset(map, 0, sizeof map);
    CHECK(cok_view_set_map(&dqk.view, map, sizeof map));
    dqk.view.wrap = true;
    dqk.vm.map_x = 7;
    dqk.vm.map_y = 7;
    dqk.vm.direction = 0;
    cok_ecl_set_var(&dqk.vm, COK_VAR_3D, 1);
    dqk.vm.mode = 4;
    /* A sprite, PICTURE 0xff (the sprite forgotten, the view drawn again), then a
     * SETUP with a sprite that is not in SPRIT.TLB: it is loaded (and fails), not skipped. */
    DQK_RUN(&dqk, DQK_SETUP, 0, 82, 0, 16, 0, 0xff, 0, 0,
            DQK_PICTURE, 0, 0xff, DQK_SETUP, 0, 5, 0, 16, 0, 0xff, 0, 0);
    CHECK(dqk.vm.status == COK_ECL_LOAD_FAILED);
    /* The same sprite forgotten by PICTURE 0xff, shown again by a second sprite; the last
     * PICTURE 0xff takes it off the view (DS:b419 clear). */
    DQK_RUN(&dqk, DQK_SETUP, 0, 82, 0, 16, 0, 0xff, 0, 0,
            DQK_PICTURE, 0, 0xff, DQK_SETUP, 0, 2, 0, 16, 0, 0xff, 0, 0,
            DQK_PICTURE, 0, 0xff);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.sprite_id == 2 && !dqk.sprite_shown);
    /* PICTURE 21 (a small picture, one frame) sets the close-up flag: the SETUP after it
     * draws no sprite (the block's EXIT forgets the picture and close-up flags). */
    DQK_RUN(&dqk, DQK_PICTURE, 0, 21, DQK_SETUP, 0, 82, 0, 16, 0, 0xff, 0, 0);
    CHECK(dqk.vm.status == COK_ECL_OK && !dqk.sprite_shown);
    /* A close-up at distance 0 (the sprite and its close-up shown), then PICTURE 0xff
     * forgets the close-up: the next SETUP loads its sprite (missing: the load fails). */
    DQK_RUN(&dqk, DQK_SETUP, 0, 82, 0, 0, 0, 21, 0, 0);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.sprite_shown && dqk.closeup_id == 21);
    DQK_RUN(&dqk, DQK_SETUP, 0, 82, 0, 0, 0, 21, 0, 0,
            DQK_PICTURE, 0, 0xff, DQK_SETUP, 0, 5, 0, 16, 0, 0xff, 0, 0);
    CHECK(dqk.vm.status == COK_ECL_LOAD_FAILED);
    cok_adventure_close(&dqk);
}
/* The scripted keys for a temple test: s is read from the start. */
static void keys_to(const char *keys)
{
    s.keys = keys;
    s.at = 0;
    s.length = strlen(keys);
    s.log[0] = '\0';
}

/* The temple's keys: the bar's Heal, the list's Down (an extended key: 1 then 'P') down times,
 * then end (Enter, Escape, No ...), in buf. */
static void temple_keys(char *buf, size_t size, unsigned down, const char *end)
{
    size_t at = 0;
    buf[at++] = 'h';
    for (unsigned d = 0; d < down && at + 3 < size; ++d) {
        buf[at++] = 1;
        buf[at++] = 'P';
    }
    snprintf(buf + at, size - at, "%s", end);
}

/* dq_open with the scripted keys s: the adventure opened for a test that types the temple's keys. */
static bool dq_open_keys(cok_adventure *adv)
{
    static cok_keyboard keys;
    static cok_adventure_hooks hooks;
    keys = (cok_keyboard){scripted, &s, NULL, NULL};
    hooks = (cok_adventure_hooks){.log = log_line, .context = &s};
    FILE *f = fopen("DQKAssets/DISK2/MONCHA.GLB", "rb");
    if (f == NULL) return false;
    fclose(f);
    CHECK(cok_adventure_open(adv, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    adv->vm.file = 1;
    adv->vm.status = COK_ECL_OK;
    adv->wall_ids[0] = 4;
    return true;
}

/* The temple's Heal (dqk 7825:0615): the list for a wounded member, and Stone to Flesh from it (the other
 * cures are test_temple_*'s). Stone to Flesh
 * (0524): a member not stoned is asked and, for No, nothing changes and the list comes back; a
 * stoned one is cured (status 0, active, 1 hit point); with a readied item of type 0x8c it stays
 * stoned. */
/* Whether an 8 by 8 cell of the adventure's screen (pixels at x, y) holds colour c. */
static bool cell_holds(const cok_adventure *adv, int x, int y, uint8_t c)
{
    const cok_picture *pic = &adv->screen;
    size_t stride = (size_t)pic->units * 8;
    for (int dy = 0; dy < 8; ++dy)
        for (int dx = 0; dx < 8; ++dx)
            if (pic->pixels[((size_t)y + (size_t)dy) * stride + (size_t)x + (size_t)dx] == c)
                return true;
    return false;
}

static void test_dark_queen_heal(void)
{
    static cok_adventure dqk;
    static const char *const escape = "\x1b\x1b\x1b\x1b";
    char keys[32];
    if (!dq_open_keys(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's Heal not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_game_rules(&dqk)->character;
    cok_character *m = calloc(1, sizeof *m);
    CHECK(m != NULL);
    cok_field_set8(L, m->record, COK_FIELD_MAX_HIT_POINTS, 9);
    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, 3);
    cok_field_set8(L, m->record, COK_FIELD_ACTIVE, 1);
    CHECK(cok_party_add(&dqk.party, &cok_rules_dark_queen, m));
    dqk.vm.character = m->record; /* the member the temple's Heal works on (the selection) */
    /* The list on the wounded member with no key after the bar's Heal: the hit points are drawn in black
     * (0x00) on the window's grey (7825:0737-074b), the digit's cell holds the grey. */
    temple_keys(keys, sizeof keys, 0, "");
    keys_to(keys);
    cok_ecl_set_var(&dqk.vm, COK_VAR_TEMPLE, 1);
    dq_combat(&dqk);
    CHECK(cell_holds(&dqk, 8 * 0x12, 8 * 0x13, 0x17));

    /* Stone to Flesh, not stoned: the question, No, then Escape leaves the list and the temple. */
    temple_keys(keys, sizeof keys, 9, "\r");
    snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "n%s", escape);
    keys_to(keys);
    cok_field_set8(L, m->record, COK_FIELD_STATUS, 0);
    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, 3);
    cok_ecl_set_var(&dqk.vm, COK_VAR_TEMPLE, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.mode == 4);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 3);

    /* Stoned: cured, and the list comes back (Escape ends it, then the temple). */
    temple_keys(keys, sizeof keys, 9, "\r");
    snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%s", escape);
    keys_to(keys);
    cok_field_set8(L, m->record, COK_FIELD_STATUS, 7);
    m->record[0x65] = 1; /* the status word's high byte: 7825:0588 writes it too */
    cok_field_set8(L, m->record, COK_FIELD_ACTIVE, 0);
    cok_ecl_set_var(&dqk.vm, COK_VAR_TEMPLE, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_STATUS) == 0);
    CHECK(m->record[0x65] == 0);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 1);

    /* Stoned with a readied item of type 0x8c (+0x37, readied +0x32): "spell dosn't work!",
     * and the member stays stoned with its hit points. */
    static uint8_t item[1][COK_ITEM_SIZE];
    uint8_t (*saved)[COK_ITEM_SIZE] = m->items;
    size_t saved_count = m->item_count;
    memset(item, 0, sizeof item);
    item[0][0x37] = 0x8c;
    item[0][0x32] = 1;
    m->items = item;
    m->item_count = 1;
    temple_keys(keys, sizeof keys, 9, "\r");
    snprintf(keys + strlen(keys), sizeof keys - strlen(keys), "%s", escape);
    keys_to(keys);
    cok_field_set8(L, m->record, COK_FIELD_STATUS, 7);
    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, 3);
    cok_ecl_set_var(&dqk.vm, COK_VAR_TEMPLE, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_STATUS) == 7);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 3);

    /* The same item not readied (+0x32 0): it does not stop the cure. */
    item[0][0x32] = 0;
    keys_to(keys);
    cok_field_set8(L, m->record, COK_FIELD_STATUS, 7);
    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, 3);
    cok_field_set8(L, m->record, COK_FIELD_ACTIVE, 0);
    cok_ecl_set_var(&dqk.vm, COK_VAR_TEMPLE, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && cok_field_u8(L, m->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 1);
    m->items = saved;
    m->item_count = saved_count;
    cok_adventure_close(&dqk);
}

/* The temple's cures (queen_temple.c, dqk 7825:0001-0614 and 08fa), called one at a time: RandSeed set to
 * 0x3039, the keys typed at the cure's question (a bar's answer; "" for none), the seed after and the log's
 * lines (dq_quiet.log: "kind: text;") given back. */
static uint32_t temple_after(uint32_t seed, unsigned draws)
{
    for (unsigned k = 0; k < draws; ++k) seed = seed * 0x6D25u + 1u;
    return seed;
}

static bool temple_cure(cok_adventure *adv, cok_character *m, uint8_t id, const char *keys, uint32_t *seed)
{
    dq_keys(keys);
    dq_quiet.log[0] = '\0';
    cok_ecl_store(&adv->vm, 0x12, 4); /* the text's speed: at 0 a letter waits for nothing and draws nothing */
    adv->vm.seed = 0x3039;
    adv->vm.abort = false;
    bool ok = queen_temple_cure(adv, m, id);
    *seed = adv->vm.seed;
    return ok;
}

/* The draws from 0x3039 of a question after text, whatever the answer: a letter each (1a62:0311), and one more
 * for the wait where it is said with one. */
static bool temple_drew(uint32_t seed, const char *text, unsigned more)
{
    return seed == temple_after(0x3039, (unsigned)strlen(text) + more);
}

/* A member of the temple's tests: its status and hit points, its most; active where its status is 0. */
static cok_character *temple_member(cok_adventure *adv, uint8_t status, uint8_t hp, uint8_t most)
{
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *m = dq_member(adv, status, status == 0);
    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, hp);
    cok_field_set8(L, m->record, COK_FIELD_MAX_HIT_POINTS, most);
    /* a cleric of 1 with constitution 10: the abilities recompute (a constitution needs a class level), and
     * a raise needs a base constitution above 0 (raise_may_restore) */
    cok_field_set8_at(L, m->record, COK_FIELD_CLASS_LEVEL, 0, 1);
    cok_field_set8(L, m->record, COK_FIELD_BASE_HIT_POINTS, 30); /* the most is this plus the levels' (148f:1dfc) */
    cok_field_set8_at(L, m->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, 10);
    cok_field_set8_at(L, m->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION, 10);
    return m;
}

static void temple_effect(cok_character *m, uint8_t id)
{
    CHECK(cok_character_add_effect(m, id, 0, 0, false) != NULL);
}

static bool temple_logged(const char *text)
{
    return strstr(dq_quiet.log, text) != NULL;
}

/* 1: Cure Blindness: held (gone, the empty text and one draw); not held and No (the text, the empty text,
 * the record whole as it was); not held and Yes (gone never; the record as it was). */
static void test_temple_blindness(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's Cure Blindness not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    cok_character *m = temple_member(&adv, 0, 30, 30);
    uint8_t before[sizeof m->record];
    uint32_t seed;
    temple_effect(m, 0x21);
    CHECK(temple_cure(&adv, m, 0x25, "", &seed));
    CHECK(cok_character_find_effect(m, 0x21) == NULL);
    CHECK(seed == temple_after(0x3039, 1));
    CHECK(strcmp(dq_quiet.log, "print: ;") == 0);

    memcpy(before, m->record, sizeof before);
    CHECK(temple_cure(&adv, m, 0x25, "n", &seed));
    CHECK(memcmp(before, m->record, sizeof before) == 0);
    CHECK(temple_drew(seed, "is not blind.", 1) && strcmp(dq_quiet.log + strlen(dq_quiet.log) - 8, "print: ;") == 0);
    CHECK(temple_logged("print: is not blind.;"));

    CHECK(temple_cure(&adv, m, 0x25, "y", &seed));
    CHECK(memcmp(before, m->record, sizeof before) == 0);
    CHECK(temple_drew(seed, "is not blind.", 1));
    CHECK(temple_logged("print: is not blind.;") && temple_logged("print: ;"));
    cok_adventure_close(&adv);
}

/* 2: Cure Disease: none held (the text, the record as it was, curing off); each of the seven removed alone,
 * 0x24 and 0x5f kept; "is cured" said. */
static void test_temple_disease(void)
{
    static cok_adventure adv;
    static const uint8_t ids[7] = {0x22, 0x2b, 0xac, 0xd7, 0xb9, 0x2c, 0x03};
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's Cure Disease not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    cok_character *m = temple_member(&adv, 0, 30, 30);
    uint8_t before[sizeof m->record];
    uint32_t seed;
    memcpy(before, m->record, sizeof before);
    CHECK(temple_cure(&adv, m, 0x27, "", &seed));
    CHECK(memcmp(before, m->record, sizeof before) == 0 && !adv.effects.rolls.curing);
    CHECK(temple_logged("print: is not Diseased;") && temple_drew(seed, "is not Diseased", 1));
    for (size_t k = 0; k < 7; ++k) {
        temple_effect(m, ids[k]);
        temple_effect(m, 0x24);
        temple_effect(m, 0x5f);
        CHECK(temple_cure(&adv, m, 0x27, "", &seed));
        CHECK(cok_character_find_effect(m, ids[k]) == NULL);
        CHECK(cok_character_find_effect(m, 0x24) != NULL && cok_character_find_effect(m, 0x5f) != NULL);
        CHECK(temple_logged("print: is cured;") && !adv.effects.rolls.curing);
        CHECK(temple_drew(seed, "is cured", 1));
        CHECK(cok_effects_remove(&adv.effects, m, NULL, 0x24) && cok_effects_remove(&adv.effects, m, NULL, 0x5f));
    }
    cok_adventure_close(&adv);
}

/* 3: the wounds: the amount is that of 1d8, 2d8+1 and 3d8+3 from RandSeed 0x3039 (one, two and three draws),
 * no text, and at one below the most the most. */
static void test_temple_wounds(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's wounds not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    static const uint8_t ids[3] = {0x03, 0x3a, 0x47};
    static const unsigned counts[3] = {1, 2, 3};
    for (size_t k = 0; k < 3; ++k) {
        cok_character *m = temple_member(&adv, 0, 0, 200);
        uint32_t seed = 0x3039, want_seed;
        unsigned amount = cok_dice(&seed, (uint8_t)counts[k], 8) + (k == 0 ? 0u : k == 1 ? 1u : 3u);
        want_seed = temple_after(0x3039, counts[k]);
        CHECK(seed == want_seed);
        uint32_t got;
        CHECK(temple_cure(&adv, m, ids[k], "", &got));
        CHECK(got == want_seed && dq_quiet.log[0] == '\0');
        CHECK(cok_field_u8(cok_rules_dark_queen.character, m->record, COK_FIELD_HIT_POINTS) == amount);
        cok_field_set8(cok_rules_dark_queen.character, m->record, COK_FIELD_HIT_POINTS, 199);
        CHECK(temple_cure(&adv, m, ids[k], "", &got));
        CHECK(cok_field_u8(cok_rules_dark_queen.character, m->record, COK_FIELD_HIT_POINTS) == 200);
    }
    cok_adventure_close(&adv);
}

/* 4: Heal: the most less the hit points and the roll (1d4, always drawn): above the roll it heals to the most
 * less the roll; equal to the roll (hit points + roll == most) and above, nothing; at full hit points one draw;
 * 0x21 and 0x44 gone, the record's other bytes as the abilities recompute them. */
static void test_temple_heal_formula(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's Heal not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    uint32_t probe = 0x3039;
    unsigned roll = cok_dice(&probe, 1, 4);
    static const unsigned most = 30;
    /* above: hit points well below the most */
    cok_character *m = temple_member(&adv, 0, 10, (uint8_t)most);
    temple_effect(m, 0x21);
    temple_effect(m, 0x44);
    uint32_t seed;
    CHECK(temple_cure(&adv, m, 0x24, "", &seed));
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == most - roll);
    CHECK(seed == temple_after(0x3039, 1));
    CHECK(cok_character_find_effect(m, 0x21) == NULL && cok_character_find_effect(m, 0x44) == NULL);
    /* equal: hit points + roll == most heals nothing */
    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, (uint8_t)(most - roll));
    CHECK(temple_cure(&adv, m, 0x24, "", &seed));
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == most - roll);
    /* above: hit points + roll past the most heals nothing either */
    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, (uint8_t)(most - roll + 1));
    CHECK(temple_cure(&adv, m, 0x24, "", &seed));
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == most - roll + 1);
    /* at full hit points: one draw, no change */
    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, (uint8_t)most);
    CHECK(temple_cure(&adv, m, 0x24, "", &seed));
    CHECK(seed == temple_after(0x3039, 1) && cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == most);
    cok_adventure_close(&adv);
}

/* 5: Neutralize Poison: not poisoned asks and nothing changes whatever the answer (Yes: the record as it was);
 * held at 0 hit points, status 4: hit points 1, status 0 (a word), active, the three nodes gone; held at 5: 5. */
static void test_temple_poison(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's Neutralize Poison not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *m = temple_member(&adv, 0, 30, 30);
    uint8_t before[sizeof m->record];
    uint32_t seed;
    memcpy(before, m->record, sizeof before);
    CHECK(temple_cure(&adv, m, 0x43, "y", &seed));
    CHECK(memcmp(before, m->record, sizeof before) == 0 && temple_logged("print: is not poisoned.;"));
    CHECK(temple_drew(seed, "is not poisoned.", 0));
    CHECK(temple_cure(&adv, m, 0x43, "n", &seed));
    CHECK(temple_drew(seed, "is not poisoned.", 0));
    CHECK(memcmp(before, m->record, sizeof before) == 0);

    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, 0);
    cok_field_set8(L, m->record, COK_FIELD_STATUS, 4);
    m->record[0x65] = 1; /* the status word's high byte: 7825:046f writes it too */
    cok_field_set8(L, m->record, COK_FIELD_ACTIVE, 0);
    temple_effect(m, 0x37);
    temple_effect(m, 0x16);
    temple_effect(m, 0x0f);
    CHECK(temple_cure(&adv, m, 0x43, "", &seed));
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 1);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_STATUS) == 0 && m->record[0x65] == 0);
    CHECK(cok_field_u8(L, m->record, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_character_find_effect(m, 0x37) == NULL && cok_character_find_effect(m, 0x16) == NULL &&
          cok_character_find_effect(m, 0x0f) == NULL);
    CHECK(dq_quiet.log[0] == '\0' && !adv.effects.rolls.curing && seed == 0x3039);

    cok_field_set8(L, m->record, COK_FIELD_HIT_POINTS, 5);
    temple_effect(m, 0x37);
    temple_effect(m, 0x16);
    temple_effect(m, 0x0f);
    CHECK(temple_cure(&adv, m, 0x43, "", &seed));
    CHECK(cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 5);
    cok_adventure_close(&adv);
}

/* 6: Raise Dead: status 6 and 1 with race 2 are raised (the status is no longer dead); race 0 and 1 dead,
 * Yes: "cannot be raised." and nothing; status 8 (gone), Yes: "is beyond our help" and nothing; status 0, Yes:
 * "is not dead." and nothing. */
static void test_temple_raise(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's Raise Dead not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    const cok_rules *R = &cok_rules_dark_queen;
    uint32_t seed;
    static const uint8_t statuses[2] = {6, 1};
    for (size_t k = 0; k < 2; ++k) {
        cok_character *m = temple_member(&adv, statuses[k], 0, 30);
        cok_combat_set_field_word(R, m->record, COK_FIELD_RACE, 2);
        CHECK(temple_cure(&adv, m, 0x4b, "", &seed));
        CHECK(cok_combat_field_word(R, m->record, COK_FIELD_STATUS) == 0);
        CHECK(cok_field_u8(L, m->record, COK_FIELD_ACTIVE) == 1 && cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS) == 1);
        CHECK(cok_field_u8_at(L, m->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION) == 9);
        CHECK(temple_logged("print: is raised;") && temple_drew(seed, "is raised", 1));
    }
    cok_character *r0 = temple_member(&adv, 6, 0, 30);
    cok_combat_set_field_word(R, r0->record, COK_FIELD_RACE, 0);
    uint8_t before0[sizeof r0->record];
    memcpy(before0, r0->record, sizeof before0);
    CHECK(temple_cure(&adv, r0, 0x4b, "y", &seed));
    CHECK(memcmp(before0, r0->record, sizeof before0) == 0 && temple_logged("print: cannot be raised.;"));
    CHECK(temple_drew(seed, "cannot be raised.", 0));
    cok_combat_set_field_word(R, r0->record, COK_FIELD_RACE, 1);
    memcpy(before0, r0->record, sizeof before0);
    CHECK(temple_cure(&adv, r0, 0x4b, "y", &seed));
    CHECK(memcmp(before0, r0->record, sizeof before0) == 0 && temple_logged("print: cannot be raised.;"));

    cok_character *g = temple_member(&adv, 8, 0, 30);
    cok_combat_set_field_word(R, g->record, COK_FIELD_RACE, 2);
    uint8_t beforeg[sizeof g->record];
    memcpy(beforeg, g->record, sizeof beforeg);
    CHECK(temple_cure(&adv, g, 0x4b, "y", &seed));
    CHECK(memcmp(beforeg, g->record, sizeof beforeg) == 0 && temple_logged("print: is beyond our help;"));
    CHECK(temple_drew(seed, "is beyond our help", 0));

    cok_character *a = temple_member(&adv, 0, 30, 30);
    cok_combat_set_field_word(R, a->record, COK_FIELD_RACE, 2);
    uint8_t beforea[sizeof a->record];
    memcpy(beforea, a->record, sizeof beforea);
    CHECK(temple_cure(&adv, a, 0x4b, "y", &seed));
    CHECK(memcmp(beforea, a->record, sizeof beforea) == 0 && temple_logged("print: is not dead.;"));
    CHECK(temple_drew(seed, "is not dead.", 0));
    cok_adventure_close(&adv);
}

/* 7: Remove Curse: a cursed item (+0x34) or Bestow Curse (0x24) runs the handler with no question (a cursed
 * readied item is unreadied; 0x24 is kept); neither, No: the question, and the handler not run (the record as
 * it was). */
static void test_temple_curse(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's Remove Curse not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    uint32_t seed;
    static uint8_t item[1][COK_ITEM_SIZE];
    cok_character *c = temple_member(&adv, 0, 30, 30);
    uint8_t (*saved)[COK_ITEM_SIZE] = c->items;
    size_t saved_count = c->item_count;
    memset(item, 0, sizeof item);
    item[0][0x34] = 1;
    item[0][0x32] = 1;
    c->items = item;
    c->item_count = 1;
    CHECK(temple_cure(&adv, c, 0x2b, "", &seed));
    CHECK(item[0][0x32] == 0 && temple_logged("has an item un-cursed"));
    c->items = saved;
    c->item_count = saved_count;

    cok_character *k = temple_member(&adv, 0, 30, 30);
    temple_effect(k, 0x24);
    CHECK(temple_cure(&adv, k, 0x2b, "", &seed));
    CHECK(cok_character_find_effect(k, 0x24) != NULL && dq_quiet.log[0] == '\0');

    cok_character *n = temple_member(&adv, 0, 30, 30);
    uint8_t beforen[sizeof n->record];
    memcpy(beforen, n->record, sizeof beforen);
    adv.spell_targets[1] = NULL;
    CHECK(temple_cure(&adv, n, 0x2b, "n", &seed));
    CHECK(adv.spell_targets[1] == NULL); /* 7825:050f: the handler's target is set on Yes alone */
    CHECK(memcmp(beforen, n->record, sizeof beforen) == 0 && temple_logged("print: is not cursed.;"));
    CHECK(temple_drew(seed, "is not cursed.", 0));
    CHECK(temple_cure(&adv, n, 0x2b, "y", &seed));
    CHECK(adv.spell_targets[1] == n && memcmp(beforen, n->record, sizeof beforen) == 0);
    cok_adventure_close(&adv);
}

/* 8: Restoration: undrained with Yes (the text, then the spell, nothing drained after) and No (the record as
 * it was); drained by one in class 6 (the last class, undrained one more than its level): the spell runs
 * and nothing stays drained. */
static void test_temple_restoration(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's Restoration not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    uint32_t seed;
    cok_character *u = temple_member(&adv, 0, 30, 30);
    uint8_t before[sizeof u->record];
    memcpy(before, u->record, sizeof before);
    CHECK(temple_cure(&adv, u, 0x66, "y", &seed));
    CHECK(temple_logged("print: has no lost levels.;") && temple_drew(seed, "has no lost levels.", 0));
    CHECK(memcmp(before, u->record, sizeof before) == 0);
    /* Yes runs the spell, which sets the may-train byte again whatever was lost (7fd8:2ea3); No does not. */
    cok_field_set8(L, u->record, COK_FIELD_MAY_TRAIN, 1);
    memcpy(before, u->record, sizeof before);
    CHECK(temple_cure(&adv, u, 0x66, "n", &seed));
    CHECK(memcmp(before, u->record, sizeof before) == 0);
    CHECK(temple_cure(&adv, u, 0x66, "y", &seed));
    CHECK(cok_field_u8(L, u->record, COK_FIELD_MAY_TRAIN) == 0);

    cok_character *d = temple_member(&adv, 0, 30, 30);
    uint8_t level = cok_field_u8_at(L, d->record, COK_FIELD_CLASS_LEVEL, 6);
    cok_field_set8_at(L, d->record, COK_FIELD_UNDRAINED_LEVEL, 6, (uint8_t)(level + 1));
    CHECK(temple_cure(&adv, d, 0x66, "", &seed));
    CHECK(cok_field_u8_at(L, d->record, COK_FIELD_UNDRAINED_LEVEL, 6) <= cok_field_u8_at(L, d->record, COK_FIELD_CLASS_LEVEL, 6) &&
          dq_quiet.log[0] == '\0');
    cok_adventure_close(&adv);
}

/* 9: the keys run out in each question: false, and vm.abort. */
static void test_temple_keys_out(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's keys run out not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    uint32_t seed;
    cok_character *m = temple_member(&adv, 0, 30, 30);
    CHECK(!temple_cure(&adv, m, 0x25, "", &seed) && adv.vm.abort); /* Blindness: not blind */
    CHECK(!temple_cure(&adv, m, 0x43, "", &seed) && adv.vm.abort); /* Neutralize: not poisoned */
    CHECK(!temple_cure(&adv, m, 0x4b, "", &seed) && adv.vm.abort); /* Raise: not dead */
    CHECK(!temple_cure(&adv, m, 0x2b, "", &seed) && adv.vm.abort); /* Remove Curse: not cursed */
    CHECK(!temple_cure(&adv, m, 0x66, "", &seed) && adv.vm.abort); /* Restoration: no lost levels */
    CHECK(!temple_cure(&adv, m, 0x71, "", &seed) && adv.vm.abort); /* Stone to Flesh: not stoned */
    cok_adventure_close(&adv);
}

/* 10: Repair, a party of eight: dead race 2 (raised), dead race 1 (not), stoned (cured), gone (kept gone,
 * hit points not set), dying (4: status 0, active), poisoned at 0 (1, then the most), blind and diseased (the
 * two gone, 0x24 kept on one), drained by two (restored). A second Repair changes nothing and draws nothing. */
static void test_temple_repair(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's Repair not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    const cok_rules *R = &cok_rules_dark_queen;
    cok_character *dead2 = temple_member(&adv, 6, 0, 40);
    cok_combat_set_field_word(R, dead2->record, COK_FIELD_RACE, 2);
    cok_character *dead1 = temple_member(&adv, 6, 0, 40);
    cok_combat_set_field_word(R, dead1->record, COK_FIELD_RACE, 1);
    cok_character *stone = temple_member(&adv, 7, 0, 40);
    cok_character *gone = temple_member(&adv, 8, 0, 40);
    cok_character *dying = temple_member(&adv, 4, 0, 40);
    cok_character *poison = temple_member(&adv, 0, 0, 40);
    temple_effect(poison, 0x37);
    temple_effect(poison, 0x16);
    temple_effect(poison, 0x0f);
    temple_effect(poison, 0x24);
    cok_character *cured = temple_member(&adv, 0, 12, 40);
    temple_effect(cured, 0x21);
    temple_effect(cured, 0x22);
    temple_effect(cured, 0x24);
    cok_character *drained = temple_member(&adv, 0, 12, 40);
    cok_field_set8_at(L, drained->record, COK_FIELD_UNDRAINED_LEVEL, 0,
                      (uint8_t)(cok_field_u8_at(L, drained->record, COK_FIELD_CLASS_LEVEL, 0) + 2));
    CHECK(queen_temple_repair(&adv));
    CHECK(adv.vm.status == COK_ECL_OK && !adv.vm.abort);
    CHECK(cok_combat_field_word(R, dead2->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, dead2->record, COK_FIELD_HIT_POINTS) == cok_field_u8(L, dead2->record, COK_FIELD_MAX_HIT_POINTS));
    CHECK(cok_combat_field_word(R, dead1->record, COK_FIELD_STATUS) == 6);
    CHECK(cok_field_u8(L, dead1->record, COK_FIELD_HIT_POINTS) == 0);
    CHECK(cok_combat_field_word(R, stone->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, stone->record, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_combat_field_word(R, gone->record, COK_FIELD_STATUS) == 8);
    CHECK(cok_field_u8(L, gone->record, COK_FIELD_HIT_POINTS) == 0);
    CHECK(cok_combat_field_word(R, dying->record, COK_FIELD_STATUS) == 0);
    CHECK(cok_field_u8(L, dying->record, COK_FIELD_ACTIVE) == 1);
    CHECK(cok_field_u8(L, dying->record, COK_FIELD_HIT_POINTS) == cok_field_u8(L, dying->record, COK_FIELD_MAX_HIT_POINTS));
    CHECK(cok_character_find_effect(poison, 0x37) == NULL && cok_character_find_effect(poison, 0x24) != NULL);
    CHECK(cok_field_u8(L, poison->record, COK_FIELD_HIT_POINTS) == cok_field_u8(L, poison->record, COK_FIELD_MAX_HIT_POINTS));
    CHECK(cok_character_find_effect(cured, 0x21) == NULL && cok_character_find_effect(cured, 0x22) == NULL);
    CHECK(cok_character_find_effect(cured, 0x24) != NULL);
    CHECK(cok_character_find_effect(drained, 0x21) == NULL);
    CHECK(cok_field_u8_at(L, drained->record, COK_FIELD_UNDRAINED_LEVEL, 0) <=
          cok_field_u8_at(L, drained->record, COK_FIELD_CLASS_LEVEL, 0));
    CHECK(!adv.effects.rolls.curing);

    cok_character *m[8];
    size_t count = adv.party.count;
    static uint8_t snapshot[8][sizeof dead2->record];
    for (size_t i = 0; i < count && i < 8; ++i) {
        m[i] = adv.party.members[i];
        memcpy(snapshot[i], m[i]->record, sizeof snapshot[i]);
    }
    uint32_t seed = 0x3039;
    adv.vm.seed = seed;
    CHECK(queen_temple_repair(&adv));
    CHECK(adv.vm.seed == seed);
    for (size_t i = 0; i < count && i < 8; ++i) CHECK(memcmp(snapshot[i], m[i]->record, sizeof snapshot[i]) == 0);
    cok_adventure_close(&adv);
}

/* Repair's order, each member after what the step before left: dead and poisoned (the poison's cure leaves status 0:
 * healed, and no Resurrection), animated (status 1: no Resurrection either, still 1, the hit points the most), gone
 * and poisoned (the cure makes it whole, 7825:09ea). One "is resurrected" (the dead one's) and its draws are all
 * there is. The abilities bring the most down from the 99 it was, and the hit points follow it. */
static void test_temple_repair_order(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the order of the temple's Repair not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    const cok_rules *R = &cok_rules_dark_queen;
    static const uint8_t statuses[4] = {6, 1, 8, 6};
    static const uint16_t after[4] = {0, 1, 0, 0};
    cok_character *m[4];
    for (size_t i = 0; i < 4; ++i) {
        m[i] = temple_member(&adv, statuses[i], 0, 99);
        cok_combat_set_field_word(R, m[i]->record, COK_FIELD_RACE, 2);
    }
    temple_effect(m[0], 0x37);
    temple_effect(m[2], 0x37);
    dq_keys("");
    dq_quiet.log[0] = '\0';
    cok_ecl_store(&adv.vm, 0x12, 4);
    adv.vm.seed = 0x3039;
    CHECK(queen_temple_repair(&adv));
    for (size_t i = 0; i < 4; ++i) {
        uint8_t most = cok_field_u8(L, m[i]->record, COK_FIELD_MAX_HIT_POINTS);
        CHECK(cok_combat_field_word(R, m[i]->record, COK_FIELD_STATUS) == after[i]);
        CHECK(cok_field_u8(L, m[i]->record, COK_FIELD_ACTIVE) == (after[i] == 0));
        CHECK(most != 99 && cok_field_u8(L, m[i]->record, COK_FIELD_HIT_POINTS) == most);
    }
    CHECK(strcmp(dq_quiet.log, "print: is resurrected;") == 0);
    CHECK(temple_drew(adv.vm.seed, "is resurrected", 1));
    cok_adventure_close(&adv);
}

/* Repair's stop where a Restoration leaves the lost levels as many as they were: the original's loop (7825:0a34-0a87)
 * never ends then. No record gets there: 7fd8:2ccc raises a level whenever one is lost (2e4c), whatever the class, the
 * experience, the race or the status. So the class levels are laid here over the undrained ones, a byte on: the level
 * given back is itself an undrained level, and the next class is as far behind. */
static void test_temple_repair_stuck(void)
{
    static cok_adventure adv;
    if (!dq_open(&adv)) {
        puts("monster: DQKAssets not found; the temple's Repair without an end not run");
        return;
    }
    DQK_RUN(&adv, DQK_CLEARMONSTERS);
    cok_character *m = temple_member(&adv, 0, 30, 30);
    static cok_character_layout layout;
    static cok_rules rules;
    layout = *cok_rules_dark_queen.character;
    layout.field[COK_FIELD_CLASS_LEVEL].offset = (uint16_t)(layout.field[COK_FIELD_UNDRAINED_LEVEL].offset + 1);
    rules = cok_rules_dark_queen;
    rules.character = &layout;
    cok_field_set8_at(cok_rules_dark_queen.character, m->record, COK_FIELD_UNDRAINED_LEVEL, 0, 1);
    adv.rules = &rules;
    CHECK(!queen_temple_repair(&adv));
    CHECK(adv.vm.status == COK_ECL_UNDEFINED);
    CHECK(strstr(cok_adventure_why(&adv, adv.vm.status), "dqk 7825:08fa") != NULL);
    adv.rules = &cok_rules_dark_queen;
    cok_adventure_close(&adv);
}

/* 11: the list's position: Heal's Down to Disease, Enter, then Enter again: the same cure (Disease) runs twice. */
static void test_temple_list_position(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; the temple's list position not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *m = temple_member(&dqk, 0, 30, 30);
    dqk.vm.character = m->record;
    dq_keys("h\x01P\r\r\x1b\x1b\x1b\x1b");
    dq_quiet.log[0] = '\0';
    cok_dark_queen_temple(&dqk);
    const char *said = "print: is not Diseased;";
    size_t times = 0;
    for (const char *p = dq_quiet.log; (p = strstr(p, said)) != NULL; p += strlen(said)) ++times;
    CHECK(times == 2);
    cok_adventure_close(&dqk);
}

/* The placement's jump table (dqk 59c7:1abf): with SETUP MONSTERS' ambush DS:c2e7 at 0x20,
 * each hostile record of the first six takes its case's position (1abf's cases 0-5, 1acb to
 * 1b8e), and the battle, with no party, is over before any round (5045:0001). Six
 * SHARKMEN are hostile and come first in the list; 170e's GORGONs (hostile 0) come after and
 * are placed by the search. */
/* The jump table's checks at the battle's set-up (the battlefield hook, after 1abf's placement). */
static void jump_checks(cok_adventure *dqk, void *context)
{
    (void)context;
    static const int8_t at[6][2] = {{0x1e, 0x10}, {0x1d, 0x10}, {0x1e, 0x0e},
                                    {0x1f, 0x0e}, {0x21, 0x0f}, {0x20, 0x0e}};
    for (unsigned n = 1; n <= 6; ++n) {
        CHECK(dqk->combat.combatant[n].x == at[n - 1][0]);
        CHECK(dqk->combat.combatant[n].y == at[n - 1][1]);
    }
    /* 51c2:0920's 0x20 quirk (dqk's sides_ambush_0x20) takes one from side 1 on every count
     * with the ambush byte at 0x20, and no other: Champions' count ignores the byte. */
    uint8_t plain[2];
    CHECK(cok_combat_count_sides(&dqk->combat, &dqk->party, &cok_rules_dark_queen, 0));
    plain[0] = dqk->combat.sides[0];
    plain[1] = dqk->combat.sides[1];
    CHECK(plain[1] >= 1);
    CHECK(cok_combat_count_sides(&dqk->combat, &dqk->party, &cok_rules_dark_queen, 0x20));
    CHECK(dqk->combat.sides[0] == plain[0] && dqk->combat.sides[1] == plain[1] - 1);
    uint8_t champions[2];
    CHECK(cok_combat_count_sides(&game.combat, &game.party, &cok_rules_champions, 0));
    champions[0] = game.combat.sides[0];
    champions[1] = game.combat.sides[1];
    CHECK(cok_combat_count_sides(&game.combat, &game.party, &cok_rules_champions, 0x20));
    CHECK(game.combat.sides[0] == champions[0] && game.combat.sides[1] == champions[1]);
}

static void test_dark_queen_jump_table(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) return;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 64, 0, 6, 0, 64);
    dqk.ambush = 0x20;
    dqk.hooks.battlefield = jump_checks;
    CHECK(dq_combat(&dqk) == COK_ECL_OK); /* the battle's end runs after the set-up's checks */
}

/* The GORGONS' cells at the battle's set-up (the battlefield hook): each consecutive pair differs. */
static void gorgon_checks(cok_adventure *adv, void *context)
{
    (void)context;
    const cok_character_layout *L = cok_rules_dark_queen.character;
    /* The party's records are the combatants 1 on (the placement's d, from 1), none removed. */
    unsigned gorgons = 0, previous = 0;
    for (size_t i = 0; i < adv->party.count; ++i) {
        char name[16];
        CHECK(cok_field_name(L, adv->party.members[i]->record, name) > 0);
        if (strcmp(name, "GORGON") != 0) continue;
        ++gorgons;
        unsigned n = (unsigned)i + 1;
        if (previous != 0) {
            const cok_combatant *a = &adv->combat.combatant[previous], *b = &adv->combat.combatant[n];
            CHECK(a->x != b->x || a->y != b->y);
        }
        previous = n;
    }
    CHECK(gorgons == 10);
}

/* 170e's ten GORGONs (status 9, hostile 0, so all on the party's facing) are placed one after
 * another with the ambush directions 0xf: each lays out its formations again only when its facing
 * changes (16b3), so the cells a GORGON takes are not free for the next (59c7:16b3, 16e1). The
 * consecutive GORGONs' cells differ. */
static void test_dark_queen_ambush_gorgons(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) return;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    DQK_RUN(&dqk, DQK_LOAD_MONSTER, 0, 64, 0, 6, 0, 64);
    dqk.ambush = 0x0f;
    dqk.hooks.battlefield = gorgon_checks;
    CHECK(dq_combat(&dqk) == COK_ECL_OK);
    cok_adventure_close(&dqk);
}

/* How many times needle is in hay. */
static int dq_count(const char *hay, const char *needle)
{
    int n = 0;
    for (const char *p = hay; (p = strstr(p, needle)) != NULL; p += strlen(needle)) ++n;
    return n;
}

/* The treasure menu (75cc:0e93, treasure_menu) from COMBAT: the results' Return, then the keys
 * at the menu. The log is dq_quiet.log. */
static cok_ecl_status dq_menu(cok_adventure *adv, const char *keys)
{
    static char menu_keys[32];
    snprintf(menu_keys, sizeof menu_keys, "\r%s", keys);
    dq_keys(menu_keys);
    dq_quiet.log[0] = '\0';
    return DQK_RUN(adv, DQK_COMBAT);
}

/* The member's effects of id 5 (Detect Magic's) with duration minutes, value 9 and no on-remove. */
static int dq_detect_effects(const cok_character *m, uint16_t minutes)
{
    int n = 0;
    for (const cok_effect *e = m->effects; e != NULL; e = e->next)
        if (e->id == 5 && e->duration == minutes && e->value == 9 && !e->on_remove) ++n;
    return n;
}

/* The treasure menu's items by the pool (View; Take with money or items; Pool; Share with
 * money; Detect with a spell found; Exit), Exit's question with Yes and No, Escape,
 * Take's items, Detect's casts (part 51d), and the member keys (Down and Up wrap,
 * 5e22:067c). Take's money, Pool and Share are test_dark_queen_treasure_take and its neighbours. */
static void test_dark_queen_treasure_menu(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's treasure menu not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1);
    dq_member(&dqk, 0, 1);
    const char *money_menu = "menu: ~View ~Take ~Pool ~Share ~Exit;";
    const char *items_menu = "menu: ~View ~Take ~Pool ~Exit;";

    /* Money: Exit asks, No leaves, and the pool is freed (63ee:0002). */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dq_menu(&dqk, "en");
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 3);
    CHECK(dq_count(dq_quiet.log, money_menu) == 1 && dq_count(dq_quiet.log, "choice: 5;") == 1);
    CHECK(dqk.pool.coins[4] == 0);
    CHECK(dq_count(dq_quiet.log, "music: 255;") == 1); /* the song's stop as it ends (75cc:11a6) */

    /* Escape is Exit. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dq_menu(&dqk, "\x1b" "n");
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 3);
    CHECK(dq_count(dq_quiet.log, "choice: 5;") == 1);

    /* Yes clears the question and the menu comes again: Exit, Yes, Exit, No. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dq_menu(&dqk, "eyen");
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 5);
    CHECK(dq_count(dq_quiet.log, money_menu) == 2 && dq_count(dq_quiet.log, "choice: 5;") == 2);
    CHECK(dqk.pool.coins[4] == 0);
    CHECK(dq_count(dq_quiet.log, "music: 255;") == 1); /* once: not where Yes goes back */

    /* Nothing left (the one coin taken): Exit ends it with no question, the song's stop sent too. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1;
    dq_menu(&dqk, "t\r" "1\r" "e"); /* the list ends with its last coin */
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 6);
    CHECK(strstr(dq_quiet.log, "there is still treasure left") == NULL);
    CHECK(dq_count(dq_quiet.log, "music: 255;") == 1);

    /* Items with no money: no Share; Exit asks as well. */
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dq_menu(&dqk, "en");
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 3);
    CHECK(dq_count(dq_quiet.log, items_menu) == 1);

    /* Take with items and no money is the list (75cc:0bbe, part 21b): Escape leaves it, then
     * Exit asks (the item is still there). */
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dq_menu(&dqk, "t\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK && dq_count(dq_quiet.log, "item: ") == 1);

    /* Detect is listed with an item and a spell found: each of the bytes 5, 0x0b, 0x4d and 0x3c at
     * +0xce+i with +0x18b set (part 51d), as the fifth item before Exit. A marked byte (0x85) is not
     * found, nor is an inactive member, and the bytes out of the list are not. */
    static const char detect_menu[] = "menu: ~View ~Take ~Pool ~Detect ~Exit;";
    static const uint8_t found[4] = {5, 0x0b, 0x4d, 0x3c};
    for (size_t k = 0; k < 4; ++k) {
        a->record[0xce + 0x10] = found[k];
        a->record[0x18b] = 1;
        dq_clear_pool(&dqk);
        dq_pool_item(&dqk, 3);
        dq_menu(&dqk, "en");
        CHECK(dqk.vm.status == COK_ECL_OK && dq_count(dq_quiet.log, detect_menu) == 1);
    }
    a->record[0xce + 0x10] = 0x85;
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dq_menu(&dqk, "en");
    CHECK(dqk.vm.status == COK_ECL_OK && dq_count(dq_quiet.log, items_menu) == 1);
    a->record[0xce + 0x10] = 0x05;
    a->record[0x18b] = 0;
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dq_menu(&dqk, "en");
    CHECK(dqk.vm.status == COK_ECL_OK && dq_count(dq_quiet.log, items_menu) == 1);
    a->record[0x18b] = 1;
    a->record[0xce + 0x10] = 0x67;
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dq_menu(&dqk, "en");
    CHECK(dqk.vm.status == COK_ECL_OK && dq_count(dq_quiet.log, items_menu) == 1);

    /* Detect casts the first byte found (queen_cast, done not looked at), then the menu comes again: bytes
     * 03, 85, 05, 0b give 05 marked first (0x85, an effect of 10 minutes, value 9), then 0b (0x8b, 18
     * minutes: the one effect left), and Detect is gone from the menu. The caster's levels give 9 (cleric 9
     * for 05, mage 9 for 0b). From the seed at the menu (44bac876), at the speed 4 and with an elf's effect
     * 0x5f as TIMASALIN's, each cast draws 13 (0x5f's d100, "is affected"'s 11 characters, the wait) and
     * Exit's question 66: the probe's seeds (det1.log). */
    {
        static const uint8_t spells[4] = {0x03, 0x85, 0x05, 0x0b};
        for (size_t k = 0; k <= 0x88; ++k) a->record[0xce + k] = k < 4 ? spells[k] : 0;
        a->record[0x18b] = 1;
        cok_field_set8_at(cok_rules_dark_queen.character, a->record, COK_FIELD_CLASS_LEVEL, 0, 9);
        cok_field_set8_at(cok_rules_dark_queen.character, a->record, COK_FIELD_CLASS_LEVEL, 5, 9);
        CHECK(cok_character_add_effect(a, 0x5f, 0, 255, false) != NULL);
        cok_ecl_store(&dqk.vm, 0x12, 4);
        dq_seed_slot = &dqk.vm.seed;
        dq_seed_value = 0x44bac876u;
        /* The first cast alone. */
        dq_seed_key = 'd';
        dq_clear_pool(&dqk);
        dq_pool_item(&dqk, 3);
        dq_menu(&dqk, "den");
        CHECK(dqk.vm.status == COK_ECL_OK && dq_count(dq_quiet.log, detect_menu) == 2);
        CHECK(a->record[0xce + 1] == 0x85 && a->record[0xce + 2] == 0x85 && a->record[0xce + 3] == 0x0b);
        CHECK(dq_detect_effects(a, 10) == 1 && dq_seeds_count == 2 && dq_seeds[0] == 0x7bb19513u);
        /* The menu comes at once after the cast's text: no list of the party, no redraw logged. */
        CHECK(strstr(dq_quiet.log, "choice: 4;print: is affected;menu: ~View ~Take ~Pool ~Detect ~Exit;") != NULL);
        /* Both casts in one menu, from the start again. */
        a->record[0xce + 2] = 0x05;
        dq_seed_key = 'd';
        dq_clear_pool(&dqk);
        dq_pool_item(&dqk, 3);
        dq_menu(&dqk, "dden");
        CHECK(dqk.vm.status == COK_ECL_OK && dq_count(dq_quiet.log, detect_menu) == 2);
        CHECK(dq_count(dq_quiet.log, items_menu) == 1);
        CHECK(a->record[0xce + 2] == 0x85 && a->record[0xce + 3] == 0x8b);
        CHECK(dq_detect_effects(a, 18) == 1 && dq_detect_effects(a, 10) == 0);
        CHECK(dq_seeds_count == 3 && dq_seeds[0] == 0x7bb19513u && dq_seeds[1] == 0xe7dcb994u &&
              dq_seeds[2] == 0x1fd2f75au);
        dq_seed_slot = NULL;
        /* Each of the four bytes is cast, by an NPC too (no test of +0x9b), and marked; the menu goes on. */
        for (size_t k = 0; k < 4; ++k) {
            for (size_t i = 0; i < 4; ++i) a->record[0xce + i] = 0;
            a->record[0xce + 0x88] = found[k]; /* the last byte looked at */
            a->record[0x9b] = 0x80;
            dq_clear_pool(&dqk);
            dq_pool_item(&dqk, 3);
            dq_menu(&dqk, "den");
            CHECK(dqk.vm.status == COK_ECL_OK && a->record[0xce + 0x88] == (found[k] | 0x80));
            CHECK(dq_count(dq_quiet.log, detect_menu) == 1 && dq_count(dq_quiet.log, items_menu) == 1);
        }
        a->record[0xce + 0x88] = a->record[0x9b] = 0;
        cok_ecl_store(&dqk.vm, 0x12, 0);
        for (size_t k = 0; k < 4; ++k) a->record[0xce + k] = 0;
    }
    a->record[0xce + 0x10] = 0;
    a->record[0x18b] = 0;

    /* The member keys: Up from the first member picks the last, Down from the last the first. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    cok_character *first = dqk.party.members[0];
    cok_character *last = dqk.party.members[dqk.party.count - 1];
    dqk.vm.character = first->record;
    dq_menu(&dqk, "\x01H" "en");
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.character == last->record);
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dq_menu(&dqk, "\x01P\x01P" "en"); /* COMBAT leaves the first member selected: Down, Down wraps */
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.party.count == 2 && dqk.vm.character == first->record);

    /* End and Home do nothing (75cc:1034-103c): the first member stays selected. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dqk.vm.character = first->record;
    dq_menu(&dqk, "\x01O" "en");
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.character == first->record);
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dqk.vm.character = first->record;
    dq_menu(&dqk, "\x01G" "en");
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.character == first->record);
}

/* The treasure menu's Take with money (part 20b, 75cc:0d01 and 74b9:0683): the coin list (Jewelry
 * first), Return takes the first row, an amount past the count takes the count, and the list
 * ends on Escape. Then the overload: 1600 more than a weight of 64000 is 65600, past 0xffff (the
 * 16-bit sum would be 64 and let it through), so "Overloaded" and nothing is taken. Take's bar
 * with money and items: Items stops (part 21), Money takes, Escape leaves it. */
static void test_dark_queen_treasure_take(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's treasure take not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *a = dq_member(&dqk, 0, 1);
    dq_member(&dqk, 0, 1);

    /* Jewelry by Return; the amount 5 is past the count 1 and takes 1. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dqk.pool.coins[6] = 1;
    dqk.vm.character = a->record;
    dq_menu(&dqk, "t\r" "5\r" "\x1b" "en");
    /* No is the claim's answer: the pool is freed on leaving (treasure_end), so its counts are
     * not looked at after the menu; the member's jewelry is. */
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 6) == 1);

    /* Steel (the last row, Down twice) taken whole leaves the cursor past the list's end:
     * 1b05:0055 keeps it on the last row (Gems), so Return asks for Gems. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dqk.pool.coins[5] = 3;
    dqk.pool.coins[6] = 1;
    dqk.vm.character = a->record;
    dq_menu(&dqk, "t\x01P\x01P\r" "1000\r" "\r" "3\r" "\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 5) == 3);
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 6) == 1);

    /* Overloaded: nothing is taken and the list comes again (Escape ends it). */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 2000;
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 4, 64000);
    dqk.vm.character = a->record;
    dq_menu(&dqk, "t\r" "1600\r" "\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 4) == 64000);

    /* With items too, Take asks Money or Items: Money takes (the list, Escape, then Take's bar,
     * Escape), Items takes (test_dark_queen_take_items). */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dq_pool_item(&dqk, 3);
    dq_menu(&dqk, "tm\x1b\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dq_pool_item(&dqk, 3);
    /* End in Take's bar picks the next member (75cc:0e15 -> 5e22:067c); with the money gone the
     * bar is "Items Exit" (0d61-0dd2: DS:7fda, index + 1), logged; its Items' list is left by
     * Escape (the bar again) and Escape ends Take. */
    cok_character *b = dqk.party.count > 1 ? dqk.party.members[1] : NULL;
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 10;
    dq_pool_item(&dqk, 3);
    dqk.vm.character = a->record;
    dq_menu(&dqk, "t\x01O" "m\r" "10\r" "i\x1b\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(b != NULL && dqk.vm.character == b->record);
    CHECK(cok_field_u16_at(L, b->record, COK_FIELD_COINS, 4) == 10);
    CHECK(strstr(dq_quiet.log, "menu: ~Money ~Items ~Exit;menu: ~Items ~Exit;") != NULL);
}

/* A pool item of type 0x27 with a count and a weight, at index (the count is what Take's items
 * joins and the bundles count: 771f:0295). */
static void dq_pool_counted(cok_adventure *adv, size_t index, uint8_t count, uint8_t weight)
{
    const cok_rules_item_record *ir = &cok_rules_dark_queen.item_record;
    uint8_t it[COK_ITEM_SIZE] = {0};
    it[ir->type] = 0x27;
    it[ir->bonus] = 5;
    it[ir->count] = count;
    it[ir->weight] = weight;
    CHECK(cok_adventure_pool_insert(adv, index, it));
}

/* A scroll bundle (type 0x49) with its count, at the head of the pool. */
static void dq_pool_bundle(cok_adventure *adv, uint8_t count)
{
    const cok_rules_item_record *ir = &cok_rules_dark_queen.item_record;
    uint8_t it[COK_ITEM_SIZE] = {0};
    it[ir->type] = 0x49;
    it[ir->count] = count;
    CHECK(cok_adventure_pool_insert(adv, 0, it));
}

/* An item's 17 bytes (the file's, at +0x28) from hex: the joins' items of 771f:0295's tests. */
static void dq_item_hex(uint8_t *item, const char *hex)
{
    memset(item, 0, COK_ITEM_SIZE);
    for (size_t k = 0; k < 17; ++k) {
        unsigned byte;
        CHECK(sscanf(hex + 2 * k, "%2x", &byte) == 1);
        item[0x28 + k] = (uint8_t)byte;
    }
}

/* A pool item (its 17 bytes as the file's, from item) at index, through the game's insert, as
 * TREASURE ITEMS puts it. */
static void dq_pool_put(cok_adventure *adv, size_t index, const uint8_t *item)
{
    CHECK(cok_adventure_pool_insert(adv, index, item));
}

/* Gives member m an item (a copy of item) last. */
static void dq_hold(cok_character *m, const uint8_t *item)
{
    CHECK(cok_character_insert_item(m, m->item_count, item));
}

/* Take's items (part 21b, 75cc:0bbe and 771f:0295, dark_queen.c's treasure_take_items and
 * queen_view.c's queen_take_item) with no money: the list's Take gives the row to the selected
 * member, last of its items, joined with the others of its kind (1fda) when it has a count, and
 * its stats are recomputed; a refused item (a bundle with the party's bundles, or the 16th item
 * that does not join, or the weight) stays with "OverLoaded" or "Too many Bundles!" on the bar.
 * The list comes back with the rows left, the cursor kept (clamped to the last row) and ends on
 * Escape or when no item is left. A member with no items taking a counted item is a cited stop
 * (771f:03b4). */
static void test_dark_queen_take_items(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's Take's items not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    const cok_rules_item_record *ir = &cok_rules_dark_queen.item_record;
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1);
    uint8_t item[COK_ITEM_SIZE];

    /* The head (uncounted, weight 10) goes to a, last; the list comes back with one row, the
     * second (a counted item) is left; Escape leaves, then Exit asks. The member's weight is up
     * by the head's weight (10, one of it). */
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dqk.pool.items[0][ir->weight] = 10;
    dq_pool_counted(&dqk, 1, 4, 5);
    dqk.vm.character = a->record;
    uint16_t before = cok_field_u16(L, a->record, COK_FIELD_WEIGHT);
    dq_menu(&dqk, "t\r" "\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == 1 && a->items[0][ir->bonus] == 3);
    CHECK(cok_field_u16(L, a->record, COK_FIELD_WEIGHT) == before + 10);
    CHECK(dq_count(dq_quiet.log, "item: ") == 3); /* two rows, then the one left */

    /* Down, then Return takes the second row: a counted one, to b, which holds a plain item
     * (so no stop). The pool keeps the head. */
    uint8_t plain[COK_ITEM_SIZE] = {0};
    plain[ir->type] = 0x27;
    plain[ir->bonus] = 9;
    dq_hold(b, plain);
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dq_pool_counted(&dqk, 1, 4, 5);
    dq_menu(&dqk, "\x01P" "t\x01P\r" "\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(b->item_count == 2 && b->items[1][ir->count] == 4);
    CHECK(dq_count(dq_quiet.log, "item: ") == 3);
    dq_clear_pool(&dqk);

    /* Return on the last row, taken, leaves the cursor on the new last row (the clamp, 1b05:0055,
     * where the list would reset it to the first): the pool is 5, 4, 3 (head first); Down twice
     * and Return takes 3, then Return takes 4 (the clamp to the last row), and Escape leaves 5. */
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dq_pool_item(&dqk, 4);
    dq_pool_item(&dqk, 5);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    dqk.vm.character = a->record;
    dq_menu(&dqk, "t\x01P\x01P\r\r" "\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == 2 && a->items[0][ir->bonus] == 3 && a->items[1][ir->bonus] == 4);
    CHECK(dq_count(dq_quiet.log, "item: ") == 3 + 2 + 1); /* rows: 3, then 2, then 1 */

    /* OverLoaded: a's steel 64000 (its weight over the allowance and 1,500 with the item): the
     * bar says so and nothing moves; Escape leaves. */
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 4, 64000);
    dqk.vm.character = a->record;
    size_t held = a->item_count;
    dq_menu(&dqk, "t\r" "\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == held && dq_count(dq_quiet.log, "item: ") == 2);
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 4, 0);

    /* Too many Bundles!: a scroll bundle with a count and none held by the party. Nothing moves;
     * a bundle with no count (0) is taken as any item. */
    dq_clear_pool(&dqk);
    dq_pool_bundle(&dqk, 1);
    dqk.vm.character = a->record;
    held = a->item_count;
    dq_menu(&dqk, "t\r" "\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == held && dq_count(dq_quiet.log, "item: ") == 2);
    dq_clear_pool(&dqk);
    dq_pool_bundle(&dqk, 0);
    dq_menu(&dqk, "t\r" "e");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == held + 1);

    /* Joining (86b8:2fbf with stack, 1fda): a holds the joiner (count 40, +0x33 0) and the pool
     * has ITEM.DAT 80 (count 10, +0x33 6): the 2fbf test joins them, the 1fda test (+0x33
     * compared) does not, so two items. */
    dq_item_hex(item, "1e00701e0200dc05020001000028000000");
    dq_hold(a, item);
    dq_item_hex(item, "1e00701e0200dc0502000006000a000000");
    dq_clear_pool(&dqk);
    dq_pool_put(&dqk, 0, item);
    held = a->item_count;
    dq_menu(&dqk, "t\r" "e");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == held + 1 && a->items[held][ir->count] == 10);
    CHECK(a->items[held - 1][ir->count] == 40);
    dq_clear_pool(&dqk);

    /* With +0x33 equal, 1fda joins them: the count 40 + 10 is one item of 50. */
    dq_clear_pool(&dqk);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    dq_item_hex(item, "1e00701e0200dc05020001000028000000");
    item[0x33] = 6;
    dq_hold(a, item);
    dq_item_hex(item, "1e00701e0200dc0502000006000a000000");
    dq_pool_put(&dqk, 0, item);
    dq_menu(&dqk, "t\r" "e");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == 1 && a->items[0][ir->count] == 50);

    /* The sixteenth item: a holds 15 plain ones and the joiner (16). The pool's head (not joined)
     * is OverLoaded; ITEM.DAT 80 joins the joiner (+0x33 equal) and is taken: the member keeps
     * sixteen, the joiner's count 50, and the head stays in the pool. */
    dq_clear_pool(&dqk);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    for (int k = 0; k < 15; ++k) {
        dq_pool_item(&dqk, 9);
        CHECK(dqk.pool.item_count == 1);
        dq_hold(a, dqk.pool.items[0]);
        dq_clear_pool(&dqk);
    }
    dq_item_hex(item, "1e00701e0200dc05020001000028000000");
    item[0x33] = 6;
    dq_hold(a, item);
    dq_pool_item(&dqk, 3);
    dq_item_hex(item, "1e00701e0200dc0502000006000a000000");
    dq_pool_put(&dqk, 1, item);
    dqk.vm.character = a->record;
    dq_menu(&dqk, "t\r" "\x01P\r" "\x1b" "en");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == 16 && a->items[15][ir->count] == 50);
    CHECK(dq_count(dq_quiet.log, "item: ") == 5); /* 2 rows, 2 rows, then the head's 1 */
    dq_clear_pool(&dqk);

    /* With money too, Items takes the last item and Take ends at once (done when no items is
     * left: pool_flags reads the count, so the Take bar is not drawn again); the menu's Exit then
     * asks, the money being left. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 10;
    dq_pool_item(&dqk, 3);
    dq_menu(&dqk, "\x01P" "ti\r" "e" "n");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(dq_count(dq_quiet.log, "menu: ~Money ~Items ~Exit;") == 1);
    /* the item's list (one row, taken), then the menu at once: the Take bar is not drawn again */
    CHECK(strstr(dq_quiet.log, "menu: ~Take ~Exit;menu: ~View ~Take ~Pool ~Share ~Exit;choice: 5;")
          != NULL);

    /* Escape in the list is the Take bar again; its Exit leaves Take with the item still there. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 10;
    dq_pool_item(&dqk, 3);
    dq_menu(&dqk, "\x01P" "ti\x1b" "ee" "n");
    CHECK(dqk.vm.status == COK_ECL_OK && dq_count(dq_quiet.log, "item: ") == 1);
    CHECK(dq_count(dq_quiet.log, "menu: ~Money ~Items ~Exit;") == 2);
    dq_clear_pool(&dqk);

    /* A member with no items takes a counted item as any other (771f:03b4: nothing to join, part
     * 40a): the item is added with its count, and the pool is empty. */
    dq_clear_pool(&dqk);
    dq_pool_counted(&dqk, 0, 2, 5);
    while (b->item_count > 0) cok_character_remove_item(b, 0);
    dq_menu(&dqk, "\x01P" "t\re");
    CHECK(dqk.vm.status == COK_ECL_OK && b->item_count == 1);
    CHECK(b->items[0][ir->count] == 2 && dqk.pool.item_count == 0);
    dq_clear_pool(&dqk);
}

/* The entry of ITEM.DAT (17 bytes, id) as the pool's item at index holds it, +0x33 with its low
 * three bits cleared (STOCK's item is known). */
static bool dq_pool_is(const cok_adventure *adv, size_t index, unsigned id)
{
    const uint8_t *item = adv->pool.items[index], *e = adv->item_table[id];
    for (size_t k = 0; k < COK_ITEM_ENTRY; ++k) {
        uint8_t want = k == 0x33 - 0x28 ? (uint8_t)(e[k] & 0xf8) : e[k];
        if (item[0x28 + k] != want) return false;
    }
    return true;
}

/* STOCK TREASURE (6c70:335e, part 40a) with no keys: the shop's menu ends the run at once, so
 * the pool is read as the stock left it. */
static cok_ecl_status dq_stock(cok_adventure *adv, unsigned n)
{
    dq_keys("");
    return DQK_RUN(adv, 0x3c, 0x00, (uint8_t)n);
}

/* The shop alone (queen_shop_for_test) with keys: the pool and the members as the test set them. */
static bool dq_shop(cok_adventure *adv, const char *keys)
{
    dq_keys(keys);
    return queen_shop_for_test(adv);
}

/* The shop's money (part 40a): the selected member a is an NPC, so Pool (the key p) does not take
 * its steel; a has steel, and the pool gets the steel of b and c when p is pressed (Pool empties
 * the coins of the party's members, and the shop empties the pool's at its start). pool up to
 * 120000 (60000 from b and the rest from c). */
static void dq_shop_setup(cok_adventure *adv, cok_character *a, cok_character *b, cok_character *c,
                          uint16_t steel, uint32_t pool)
{
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_field_set8(L, a->record, COK_FIELD_NPC, 1);
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 4, steel);
    cok_field_set16_at(L, b->record, COK_FIELD_COINS, 4, (uint16_t)(pool > 60000 ? 60000 : pool));
    cok_field_set16_at(L, c->record, COK_FIELD_COINS, 4, (uint16_t)(pool > 60000 ? pool - 60000 : 0));
    adv->vm.character = a->record;
    cok_ecl_store(&adv->vm, 0x28, 0x10);
}

static uint16_t dq_steel(cok_character *m)
{
    return cok_field_u16_at(cok_rules_dark_queen.character, m->record, COK_FIELD_COINS, 4);
}

/* Items as the ITEM.DAT entries (the hex of its 17 bytes): the Wand (f0: value 15000, weight 60),
 * the Two-Handed Sword (1e: value 15, weight 250), the Trident (1f: value 2), Bolts (14: value 0,
 * count 20) and 3d (Bolts +1: value 100, count 10). */
static const char *const dq_wand_hex = "33585a333c00983a010000060000143300";
static const char *const dq_sword_hex = "14000014fa000f00000000000000000000";
static const char *const dq_trident_hex = "1500001532000200000000000000000000";
static const char *const dq_bolts_hex = "0c00000c01000000000000000014000000";
static const char *const dq_bolts1_hex = "0c006f0c0100640001000006000a000000";

/* STOCK TREASURE (part 40a): the pool gets each stock's items at its head, last id first; an id
 * 0xff is a random scroll; the shop's menu then ends the run: the counts and the first and last
 * ids of stocks 1 to 9, and 0, 10 and 255 as 1. */
static void test_dark_queen_stock(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's STOCK not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    /* the head (the last id listed) and the tail (the first) of each stock 1 to 9 */
    static const size_t counts[10] = {0, 31, 6, 8, 8, 8, 5, 5, 5, 45};
    static const unsigned heads[10] = {0, 0x1f, 0xdf, 0x2b, 0x56, 0x50, 0xf7, 0xff, 0xf1, 0x2b};
    static const unsigned tails[10] = {0, 0x01, 0x20, 0x24, 0x05, 0x16, 0xf3, 0xfa, 0x2f, 0x01};
    for (unsigned n = 1; n <= 9; ++n) {
        dq_clear_pool(&dqk);
        CHECK(dq_stock(&dqk, n) == COK_ECL_OK);
        CHECK(dqk.pool.item_count == counts[n]);
        if (n == 7) {
            /* three random scrolls first (type 0x27), then the two of id 0xfa */
            CHECK(dqk.pool.items[0][0x28] == 0x27 && dqk.pool.items[1][0x28] == 0x27 &&
                  dqk.pool.items[2][0x28] == 0x27);
            CHECK(dq_pool_is(&dqk, 3, 0xfa) && dq_pool_is(&dqk, 4, 0xfa));
        } else {
            CHECK(dq_pool_is(&dqk, 0, heads[n]) && dq_pool_is(&dqk, dqk.pool.item_count - 1, tails[n]));
        }
    }
    /* 0, 10 and 255 are stock 1 */
    static const unsigned odd[3] = {0, 10, 255};
    for (size_t k = 0; k < 3; ++k) {
        dq_clear_pool(&dqk);
        CHECK(dq_stock(&dqk, odd[k]) == COK_ECL_OK && dqk.pool.item_count == 31);
    }
    /* f3 (stock 6's tail) has +0x33 6 in its entry: the pool's item has 0 there */
    dq_clear_pool(&dqk);
    CHECK(dq_stock(&dqk, 6) == COK_ECL_OK && dq_pool_is(&dqk, 4, 0xf3));
    CHECK(dqk.pool.items[4][0x33] == 0);
    dq_clear_pool(&dqk);
}

/* STOCK's pool and the shop's Exit (part 40a): the coins and the items put in before STOCK are
 * gone (75cc:151b); the shop's Exit with no money leaves the mode as it was (3 or 4) and keeps the
 * variables 0x14 and 0x28; with money (Pool takes the others' steel into the pool) Exit asks: No
 * leaves, Escape too, Yes goes back to the menu and keeps the money; the stock's end clears the
 * pool, so the money and the items are gone after Exit. */
static void test_dark_queen_stock_exit(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's STOCK exit not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1);
    cok_field_set8(L, a->record, COK_FIELD_NPC, 1);
    dqk.vm.character = a->record;
    dq_clear_pool(&dqk);
    dq_pool_item(&dqk, 3);
    dqk.pool.coins[4] = 10;
    cok_ecl_store(&dqk.vm, 0x14, 7);
    cok_ecl_store(&dqk.vm, 0x28, 16);
    dqk.vm.mode = 3;
    dq_keys("e");
    DQK_RUN(&dqk, 0x3c, 0x00, 1);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.mode == 3);
    CHECK(dqk.pool.coins[4] == 0 && dqk.pool.item_count == 0);
    CHECK(cok_ecl_load_var(&dqk.vm, 0x14) == 7 && cok_ecl_load_var(&dqk.vm, 0x28) == 16);

    /* Pool (p) takes b's steel; Exit asks: No leaves and the money is gone after the stock's clear */
    dqk.vm.mode = 4;
    cok_field_set16_at(L, b->record, COK_FIELD_COINS, 4, 500);
    dq_keys("pen");
    DQK_RUN(&dqk, 0x3c, 0x00, 1);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.mode == 4);
    CHECK(dqk.pool.coins[4] == 0 && dq_steel(b) == 0 && dqk.pool.item_count == 0);
    /* Escape at the question is No */
    cok_field_set16_at(L, b->record, COK_FIELD_COINS, 4, 500);
    dq_keys("pe\x1b");
    DQK_RUN(&dqk, 0x3c, 0x00, 1);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.mode == 4 && dqk.pool.coins[4] == 0);
    /* Yes goes back to the menu with the money; the next Exit's No leaves */
    cok_field_set16_at(L, b->record, COK_FIELD_COINS, 4, 500);
    dq_keys("peyen");
    DQK_RUN(&dqk, 0x3c, 0x00, 1);
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.vm.mode == 4 && dqk.pool.coins[4] == 0);
    CHECK(dqk.pool.item_count == 0);
    dq_clear_pool(&dqk);
}

/* The shop's menu (part 40a, queen_shop.c): without money "Buy View Pool Appraise Exit" (no Take,
 * no Share); with money (after Pool) "Buy View Take Pool Share Appraise Exit"; Appraise (part 41a); Down, End, Home and Up pick a member (six members: from 0, Up gives 5, End gives 1); Escape
 * leaves. */
static void test_dark_queen_shop_menu(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's shop menu not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *m[6], *a = NULL;
    for (size_t k = 0; k < 6; ++k) m[k] = dq_member(&dqk, 0, 1);
    a = m[0];
    dqk.vm.character = a->record;

    dq_quiet.log[0] = '\0';
    CHECK(dq_shop(&dqk, "\x1b") && dqk.vm.status == COK_ECL_OK);
    CHECK(strstr(dq_quiet.log, "menu: ~Buy ~View ~Pool ~Appraise ~Exit;") != NULL);
    CHECK(strstr(dq_quiet.log, "~Take") == NULL && strstr(dq_quiet.log, "~Share") == NULL);

    /* b's steel is gathered by Pool: the menu then has Take and Share */
    cok_field_set16_at(cok_rules_dark_queen.character, m[1]->record, COK_FIELD_COINS, 4, 1);
    dq_quiet.log[0] = '\0';
    CHECK(dq_shop(&dqk, "p" "en") && dqk.vm.status == COK_ECL_OK);
    CHECK(strstr(dq_quiet.log, "menu: ~Buy ~View ~Pool ~Appraise ~Exit;") != NULL);
    CHECK(strstr(dq_quiet.log, "menu: ~Buy ~View ~Take ~Pool ~Share ~Appraise ~Exit;") != NULL);
    CHECK(dqk.pool.coins[4] == 1 && dq_steel(m[1]) == 0); /* the shop does not clear the pool on leaving */
    dq_clear_pool(&dqk);

    /* Up from member 0 is member 5; End is the next (1), Home the one before (0) */
    dqk.vm.character = m[0]->record;
    CHECK(dq_shop(&dqk, "\x01H\x1b") && dqk.vm.character == m[5]->record);
    dqk.vm.character = m[0]->record;
    CHECK(dq_shop(&dqk, "\x01O\x1b") && dqk.vm.character == m[1]->record);
    dqk.vm.character = m[0]->record;
    CHECK(dq_shop(&dqk, "\x01G\x1b") && dqk.vm.character == m[5]->record);
    dqk.vm.character = m[0]->record;
    CHECK(dq_shop(&dqk, "\x01P\x1b") && dqk.vm.character == m[1]->record);

    /* Appraise (41a) with no gems or jewelry: the message, the shop's menu again, Escape leaves */
    dqk.vm.character = m[0]->record;
    dq_quiet.log[0] = '\0';
    CHECK(dq_shop(&dqk, "a\x1b") && dqk.vm.status == COK_ECL_OK);
    CHECK(strstr(dq_quiet.log, "No Gems or Jewelry") != NULL);
    dq_clear_pool(&dqk);
}

/* The member's stats recomputed after items were given (the item count +0xc9 is the stats' own, as the menus' recompute keeps it). */
static void appraise_count(cok_adventure *dqk, cok_character *a)
{
    char error[300];
    CHECK(cok_character_stats(a, &cok_rules_dark_queen, &dqk->item_types, error, sizeof error));
}

/* Appraise (part 41a, queen_shop.c's appraise, from the shop's menu): the selected member's gems (coin 5) and jewelry (coin 6), each
 * valued by its draws (one for a gem; a d100 and a random for a jewel), then Sell (the steel to the member, the overload's rest to the
 * pool) or Keep (a new item after the member's items; a jewel is lost by a member with none). Keys: a is Appraise, g Gems, j Jewelry, s
 * Sell, k Keep, e Exit; Escape is Exit at Appraise and Sell at the piece. The seed is set before the run: the shop draws nothing before
 * Appraise. */
static void appraise_setup(cok_adventure *dqk, cok_character *a, uint16_t gems, uint16_t jewelry)
{
    const cok_character_layout *L = cok_rules_dark_queen.character;
    dq_clear_pool(dqk);
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 4, 0);
    cok_field_set16(L, a->record, COK_FIELD_WEIGHT, 0); /* the coins weigh: the sales before are not kept in it */
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 5, gems);
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 6, jewelry);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    dqk->vm.character = a->record;
}

static void test_dark_queen_appraise(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's Appraise not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *a = dq_member(&dqk, 0, 1);
    /* One gem's value by its roll (one draw): 25 and 5 at roll 25, 26, 50, 51, 70, 71, 90, 91, 99, 100 */
    static const struct { uint32_t seed; uint16_t value; } gems[] = {
        {0x213f6d69, 5}, {0xc82a00df, 25}, {0xd526523e, 25}, {0x8538107d, 50}, {0x1ccb2e7f, 50},
        {0x34d24c28, 250}, {0xbb1ef327, 250}, {0x46f14170, 500}, {0xfd31ad7d, 500}, {0xce493d9a, 2500},
    };
    for (size_t i = 0; i < sizeof gems / sizeof gems[0]; ++i) {
        appraise_setup(&dqk, a, 1, 0);
        dqk.vm.seed = gems[i].seed;
        CHECK(dq_shop(&dqk, "ags\x1b\x1b") && dqk.vm.status == COK_ECL_OK);
        /* a member with no allowance carries 1500: past that the rest is the pool's (2500: 1500 and 1000) */
        CHECK(dq_steel(a) + dqk.pool.coins[4] == gems[i].value && cok_field_u16_at(L, a->record, COK_FIELD_COINS, 5) == 0);
        CHECK((gems[i].value <= 1500) == (dqk.pool.coins[4] == 0) && a->item_count == 0);
    }
    /* One jewel's value: a d100, then a random within its range on its base (two draws) */
    static const struct { uint32_t seed; uint16_t value; } jewels[] = {
        {0x8709fec0, 147}, {0x3c790949, 402}, {0x0d9cf6da, 237}, {0x2d328ad5, 582}, {0x2bb99c2f, 898},
        {0x20dd02f4, 1070}, {0x0c90939d, 1691}, {0x8538107d, 1499}, {0x1ccb2e7f, 2282}, {0x34d24c28, 2899},
        {0xbb1ef327, 1689}, {0x46f14170, 1537},
    };
    for (size_t i = 0; i < sizeof jewels / sizeof jewels[0]; ++i) {
        appraise_setup(&dqk, a, 0, 1);
        dqk.vm.seed = jewels[i].seed;
        CHECK(dq_shop(&dqk, "ajs\x1b\x1b") && dqk.vm.status == COK_ECL_OK);
        CHECK(dq_steel(a) + dqk.pool.coins[4] == jewels[i].value && cok_field_u16_at(L, a->record, COK_FIELD_COINS, 6) == 0);
        CHECK((jewels[i].value <= 1500) == (dqk.pool.coins[4] == 0));
    }
    /* Keep a gem: a new item last, 2f 00 00 7a 01 00 and twice the value (25 at roll 26 gives 50) */
    appraise_setup(&dqk, a, 1, 0);
    uint8_t filler[COK_ITEM_SIZE] = {0};
    filler[0x28] = 0x40;
    for (int k = 0; k < 3; ++k) dq_hold(a, filler);
    appraise_count(&dqk, a);
    dqk.vm.seed = 0xc82a00df;
    CHECK(dq_shop(&dqk, "agk\x1b\x1b") && dqk.vm.status == COK_ECL_OK);
    static const uint8_t kept[8] = {0x2f, 0x00, 0x00, 0x7a, 0x01, 0x00, 0x32, 0x00};
    CHECK(a->item_count == 4 && memcmp(a->items[3] + 0x28, kept, sizeof kept) == 0);
    CHECK(a->items[3][0x2e] == 0x32 && a->items[3][0x2f] == 0 && dq_steel(a) == 0);
    for (size_t k = 8; k < 17; ++k) CHECK(a->items[3][0x28 + k] == 0);
    /* Keep a jewel by a member with items keeps it too: 0x7b */
    appraise_setup(&dqk, a, 0, 1);
    dq_hold(a, filler);
    appraise_count(&dqk, a);
    dqk.vm.seed = 0x0c90939d;
    CHECK(dq_shop(&dqk, "ajk\x1b\x1b") && a->item_count == 2 && a->items[1][0x2b] == 0x7b);
    /* A member with no items: a gem is kept, a jewel is lost (both counts one less) */
    appraise_setup(&dqk, a, 1, 0);
    dqk.vm.seed = 0xc82a00df;
    CHECK(dq_shop(&dqk, "agk\x1b\x1b") && a->item_count == 1 && a->items[0][0x2b] == 0x7a);
    appraise_setup(&dqk, a, 0, 1);
    dqk.vm.seed = 0x0c90939d;
    CHECK(dq_shop(&dqk, "ajk\x1b\x1b") && a->item_count == 0 && cok_field_u16_at(L, a->record, COK_FIELD_COINS, 6) == 0);
    /* Overload: the room (1 here) is taken for the steel and the rest goes to the pool (25 - 1 = 24) */
    appraise_setup(&dqk, a, 1, 0);
    int16_t allowance;
    char error[300];
    CHECK(cok_character_allowance(a->record, &cok_rules_dark_queen, &allowance, error, sizeof error));
    cok_field_set16(L, a->record, COK_FIELD_WEIGHT, (uint16_t)((uint16_t)allowance + 0x5dc - 1));
    dqk.vm.seed = 0xc82a00df;
    CHECK(dq_shop(&dqk, "ags\x1b\x1b") && dq_steel(a) == 1 && dqk.pool.coins[4] == 24);
    /* Sixteen items: no Keep on the bar, and k keeps nothing; fifteen: Keep is there */
    appraise_setup(&dqk, a, 1, 0);
    for (int k = 0; k < 16; ++k) dq_hold(a, filler);
    appraise_count(&dqk, a);
    dqk.vm.seed = 0xc82a00df;
    dq_quiet.log[0] = '\0';
    CHECK(dq_shop(&dqk, "agk\x1b\x1b") && a->item_count == 16 && dq_steel(a) == 25);
    CHECK(strstr(dq_quiet.log, "menu: ~Sell;") != NULL && strstr(dq_quiet.log, "~Keep") == NULL);
    appraise_setup(&dqk, a, 1, 0);
    for (int k = 0; k < 15; ++k) dq_hold(a, filler);
    appraise_count(&dqk, a);
    dqk.vm.seed = 0xc82a00df;
    CHECK(dq_shop(&dqk, "agk\x1b\x1b") && a->item_count == 16);
    /* The room for one more (the weight as it stands, the piece still in it): at the limit "Sell" alone, one below it Keep */
    for (int below = 0; below <= 1; ++below) {
        appraise_setup(&dqk, a, 1, 0);
        cok_field_set16(L, a->record, COK_FIELD_WEIGHT, (uint16_t)((uint16_t)allowance + 0x5dc - below));
        dqk.vm.seed = 0xc82a00df;
        uint32_t want = dqk.vm.seed;
        cok_dice(&want, 1, 100);
        if (below == 0) cok_tp_random(&want, 1000); /* "Overloaded": its wait */
        dq_quiet.log[0] = '\0';
        CHECK(dq_shop(&dqk, "agk\x1b\x1b\x1b") && a->item_count == (size_t)below);
        CHECK((strstr(dq_quiet.log, "~Keep") != NULL) == (below == 1));
        CHECK(dqk.pool.coins[4] == (below == 1 ? 0u : 25u) && dqk.vm.seed == want);
        CHECK((strstr(dq_quiet.log, "Overloaded. Money will be put in Pool.") != NULL) == (below == 0));
    }
    /* Escape at Appraise leaves with the gem still there; Escape at the piece sells it */
    appraise_setup(&dqk, a, 1, 0);
    dqk.vm.seed = 0xc82a00df;
    CHECK(dq_shop(&dqk, "a\x1b\x1b") && cok_field_u16_at(L, a->record, COK_FIELD_COINS, 5) == 1 && dq_steel(a) == 0);
    appraise_setup(&dqk, a, 1, 0);
    dqk.vm.seed = 0xc82a00df;
    CHECK(dq_shop(&dqk, "ag\x1b\x1b") && dq_steel(a) == 25 && cok_field_u16_at(L, a->record, COK_FIELD_COINS, 5) == 0);
    /* Nothing to appraise: the message and the shop's menu again */
    appraise_setup(&dqk, a, 0, 0);
    dq_quiet.log[0] = '\0';
    CHECK(dq_shop(&dqk, "a\x1b") && dqk.vm.status == COK_ECL_OK);
    CHECK(strstr(dq_quiet.log, "No Gems or Jewelry") != NULL);
    dq_clear_pool(&dqk);
}

/* The shop's Buy price (part 40a, 771f:0490's price): from the pool (the steel of b and c by Pool),
 * the wand (value 15000) at each factor (var 0x28) costs 937 1875 3750 7500 15000 15000 30000 60000
 * 54464 (wrapped); a trident (value 2) at factor 1 is 0, so 1; Bolts (value 0, count 20) cost 20 at
 * 0x10 and 40 at 0x20, and the pool's item then has value 1; 3d (value 100, count 10) costs 1000 at
 * 0x10 and 8000 at 0x80. The pool keeps its item. */
static void test_dark_queen_shop_price(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's shop price not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1), *c = dq_member(&dqk, 0, 1);
    uint8_t item[COK_ITEM_SIZE];
    static const struct {
        unsigned factor;
        uint32_t price;
    } cases[] = {{1, 937}, {2, 1875}, {4, 3750}, {8, 7500}, {0x10, 15000}, {0x18, 15000},
                 {0x20, 30000}, {0x40, 60000}, {0x80, 54464}};
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; ++k) {
        dq_clear_pool(&dqk);
        dq_item_hex(item, dq_wand_hex);
        dq_pool_put(&dqk, 0, item);
        dq_shop_setup(&dqk, a, b, c, 0, 70000);
        cok_ecl_store(&dqk.vm, 0x28, (uint16_t)cases[k].factor);
        dq_keys("pb\r\x1b" "en");
        CHECK(queen_shop_for_test(&dqk) && dqk.vm.status == COK_ECL_OK);
        CHECK(70000u - dqk.pool.coins[4] == cases[k].price);
        CHECK(a->item_count == 1 && dqk.pool.item_count == 1); /* the pool keeps it */
        while (a->item_count > 0) cok_character_remove_item(a, 0);
    }
    /* value 2 at factor 1: 0, so 1 */
    dq_clear_pool(&dqk);
    dq_item_hex(item, dq_trident_hex);
    dq_pool_put(&dqk, 0, item);
    dq_shop_setup(&dqk, a, b, c, 0, 1000);
    cok_ecl_store(&dqk.vm, 0x28, 1);
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dqk.pool.coins[4] == 999);
    while (a->item_count > 0) cok_character_remove_item(a, 0);

    /* Bolts: value 0 made 1 for good, count 20: 20 at 0x10, 40 at 0x20 */
    dq_clear_pool(&dqk);
    dq_item_hex(item, dq_bolts_hex);
    dq_pool_put(&dqk, 0, item);
    dq_shop_setup(&dqk, a, b, c, 0, 1000);
    cok_ecl_store(&dqk.vm, 0x28, 0x10);
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dqk.pool.coins[4] == 980);
    CHECK(dqk.pool.items[0][0x2e] == 1 && dqk.pool.items[0][0x2f] == 0);
    CHECK(a->item_count == 1 && a->items[0][cok_rules_dark_queen.item_record.count] == 20);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    dq_clear_pool(&dqk);
    dq_item_hex(item, dq_bolts_hex);
    dq_pool_put(&dqk, 0, item);
    dq_shop_setup(&dqk, a, b, c, 0, 1000);
    cok_ecl_store(&dqk.vm, 0x28, 0x20);
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dqk.pool.coins[4] == 960);
    while (a->item_count > 0) cok_character_remove_item(a, 0);

    /* 3d: 1000 at 0x10 and 8000 at 0x80 */
    dq_clear_pool(&dqk);
    dq_item_hex(item, dq_bolts1_hex);
    dq_pool_put(&dqk, 0, item);
    dq_shop_setup(&dqk, a, b, c, 0, 70000);
    cok_ecl_store(&dqk.vm, 0x28, 0x10);
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dqk.pool.coins[4] == 69000);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    dq_shop_setup(&dqk, a, b, c, 0, 70000);
    cok_ecl_store(&dqk.vm, 0x28, 0x80);
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dqk.pool.coins[4] == 62000);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    dq_clear_pool(&dqk);
}

/* Buy's money (part 40a, 771f:0490): the price (a sword, 15 at factor 0x10) is paid from the
 * member's steel and then the pool's; not enough (both together) is "not enough money." and nothing
 * moves. Exactly the price leaves 0; steel 5 and pool 10 leave both 0; pool 9 is refused. A pool of
 * 70000 pays (32 bits). The weight after a purchase still has the price in it (the money leaves
 * after the recompute). A member with no items takes a counted item (Bolts twice: one item, count
 * 40, the pool's keeps 960 of 1000). */
static void test_dark_queen_shop_steel(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's shop steel not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1), *c = dq_member(&dqk, 0, 1);
    uint8_t item[COK_ITEM_SIZE];
    dq_item_hex(item, dq_sword_hex);

    /* price - 1 with an empty pool: refused, nothing moves */
    dq_clear_pool(&dqk);
    dq_pool_put(&dqk, 0, item);
    dq_shop_setup(&dqk, a, b, c, 14, 0);
    dq_keys("b\r\x1b" "e");
    CHECK(queen_shop_for_test(&dqk) && dqk.vm.status == COK_ECL_OK);
    CHECK(dq_steel(a) == 14 && dqk.pool.item_count == 1 && a->item_count == 0);
    CHECK(strstr(dq_quiet.log, "not enough money.") != NULL);

    /* exactly the price: 0 left */
    dq_shop_setup(&dqk, a, b, c, 15, 0);
    dq_keys("b\r\x1b" "e");
    CHECK(queen_shop_for_test(&dqk) && dq_steel(a) == 0 && a->item_count == 1);
    while (a->item_count > 0) cok_character_remove_item(a, 0);

    /* steel 5 and pool 10 (from b by Pool): both 0 */
    dq_shop_setup(&dqk, a, b, c, 5, 10);
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dq_steel(a) == 0 && dqk.pool.coins[4] == 0);
    CHECK(a->item_count == 1);
    while (a->item_count > 0) cok_character_remove_item(a, 0);

    /* steel 5 and pool 9: refused, nothing moves */
    dq_shop_setup(&dqk, a, b, c, 5, 9);
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dq_steel(a) == 5 && dqk.pool.coins[4] == 9);
    CHECK(a->item_count == 0);

    /* a pool of 70000 (60000 from b, 10000 from c) pays 15: 69985 left, the steel 0 */
    dq_shop_setup(&dqk, a, b, c, 0, 70000);
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dqk.pool.coins[4] == 69985 && a->item_count == 1);
    while (a->item_count > 0) cok_character_remove_item(a, 0);

    /* the weight keeps the price: after the purchase it is the weight with the steel before
     * (1000) plus the item's 250, not recomputed with the steel after (985) */
    dq_clear_pool(&dqk);
    dq_pool_put(&dqk, 0, item);
    dq_shop_setup(&dqk, a, b, c, 1000, 0);
    char error[300];
    CHECK(cok_character_stats(a, cok_game_rules(&dqk), &dqk.item_types, error, sizeof error));
    uint16_t before = cok_field_u16(cok_rules_dark_queen.character, a->record, COK_FIELD_WEIGHT);
    dq_keys("b\r\x1b" "e");
    CHECK(queen_shop_for_test(&dqk) && dq_steel(a) == 985 && a->item_count == 1);
    CHECK(cok_field_u16(cok_rules_dark_queen.character, a->record, COK_FIELD_WEIGHT) == before + 250);
    while (a->item_count > 0) cok_character_remove_item(a, 0);

    /* a member with no items: Bolts twice, one item of 40; the pool keeps 960 of 1000 */
    dq_clear_pool(&dqk);
    dq_item_hex(item, dq_bolts_hex);
    dq_pool_put(&dqk, 0, item);
    dq_shop_setup(&dqk, a, b, c, 0, 1000);
    cok_ecl_store(&dqk.vm, 0x28, 0x10);
    dq_keys("pb\r\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dqk.pool.coins[4] == 960 && a->item_count == 1);
    CHECK(a->items[0][cok_rules_dark_queen.item_record.count] == 40);
    CHECK(dqk.pool.items[0][0x2e] == 1 && dqk.pool.item_count == 1);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    dq_clear_pool(&dqk);
}

/* The pixels lit in the view's cells 3-13. */
static size_t dq_view_lit(const cok_adventure *adv)
{
    size_t lit = 0;
    for (int y = 24; y < 96; ++y)
        for (int x = 24; x < 112; ++x) lit += adv->screen.pixels[y * 320 + x] != 0;
    return lit;
}

/* The temple's and the shop's screen in mode 1 (177e:1b08, part 40a): with a small picture
 * loaded (PICTURE 130) the picture's record 1 is drawn at 3, 3 (the shop's screen after its
 * start, and the temple's after View); without one the view is not drawn. */
static void test_dark_queen_shop_picture(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's shop picture not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1);
    dqk.vm.character = a->record;
    /* the view's cells 3-13 (pixels 24-112 across, 24-96 down) of the shop's screen */
    dq_quiet.log[0] = '\0';
    dq_keys("\x1b");
    CHECK(queen_shop_for_test(&dqk) && dqk.vm.status == COK_ECL_OK);
    size_t blank = 0;
    for (int y = 24; y < 96; ++y)
        for (int x = 24; x < 112; ++x) blank += dqk.screen.pixels[y * 320 + x] == 0;
    CHECK(blank == 88 * 72);
    dq_keys("");
    CHECK(DQK_RUN(&dqk, 0x0e, 0x00, 130) == COK_ECL_OK); /* PICTURE 130: the small picture */
    for (int y = 24; y < 96; ++y)
        for (int x = 24; x < 112; ++x) dqk.screen.pixels[y * 320 + x] = 0; /* the shop must draw it again */
    dq_keys("\x1b");
    CHECK(queen_shop_for_test(&dqk) && dqk.vm.status == COK_ECL_OK);
    size_t lit = 0;
    for (int y = 24; y < 96; ++y)
        for (int x = 24; x < 112; ++x) lit += dqk.screen.pixels[y * 320 + x] != 0;
    CHECK(lit > 0);
    /* The mode the shop leaves: the one before it, kept in last_mode (771f:06fd, 0996). */
    dqk.vm.mode = 3;
    dqk.vm.last_mode = 0;
    dq_keys("\x1b");
    CHECK(queen_shop_for_test(&dqk) && dqk.vm.mode == 3 && dqk.vm.last_mode == 3);
    dqk.vm.mode = 4;

    /* Trade's picker for coins stands on the screen as it was (86b8:287b), the picture with it,
     * not on an empty window: the keys end there. */
    cok_field_set16_at(cok_rules_dark_queen.character, a->record, COK_FIELD_COINS, 4, 50);
    dq_keys("vt");
    CHECK(!queen_shop_for_test(&dqk) && dqk.vm.mode == 1 && dq_view_lit(&dqk) == lit);
    /* Items' Trade too (86b8:1c68) */
    uint8_t item[COK_ITEM_SIZE];
    dq_item_hex(item, dq_sword_hex);
    dq_hold(a, item);
    dqk.vm.mode = 4;
    dq_keys("vit");
    CHECK(!queen_shop_for_test(&dqk) && dq_view_lit(&dqk) == lit);
    while (a->item_count > 0) cok_character_remove_item(a, 0);

    /* The temple's View and Heal leave the screen as it was, the picture with it (86b8:0d97,
     * 7825:08e2). */
    dqk.vm.mode = 4;
    dq_keys("v\x1b");
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_view_lit(&dqk) == lit);
    dqk.vm.mode = 4;
    dq_keys("h");
    cok_dark_queen_temple(&dqk);
    CHECK(dq_view_lit(&dqk) != lit); /* Heal's own screen covers it */
    dqk.vm.mode = 4;
    dq_keys("h\x1b");
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_view_lit(&dqk) == lit);

    /* The view frees the small picture (8a8b:0862, 63ae:02b0), and so does a battle (5f07:088a):
     * the shop after one leaves the view's cells as they are. */
    for (int k = 0; k < 2; ++k) {
        dqk.vm.mode = 4;
        if (k == 0) /* PICTURE 130, then 255: the view */
            CHECK(DQK_RUN(&dqk, 0x0e, 0x00, 130, 0x0e, 0x00, 0xff) == COK_ECL_OK);
        else
            CHECK(DQK_RUN(&dqk, 0x0e, 0x00, 130) == COK_ECL_OK &&
                  cok_adventure_drawing(&dqk)->arena_tiles(&dqk, false, 4));
        for (int y = 24; y < 96; ++y)
            for (int x = 24; x < 112; ++x) dqk.screen.pixels[y * 320 + x] = 0;
        dq_keys("\x1b");
        CHECK(queen_shop_for_test(&dqk) && dq_view_lit(&dqk) == 0);
    }
    dq_clear_pool(&dqk);
}

/* Buy refused (queen_take_item's "OverLoaded"): by the sixteenth item, and by the weight (steel
 * 60000 with a sword): the steel, the pool and the items as before (part 40a). */
static void test_dark_queen_shop_overloaded(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's shop overloaded not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1), *c = dq_member(&dqk, 0, 1);
    uint8_t item[COK_ITEM_SIZE];
    dq_item_hex(item, dq_sword_hex);

    /* sixteen items held: a sword is refused and the money kept */
    for (int k = 0; k < 16; ++k) dq_hold(a, item);
    dq_clear_pool(&dqk);
    dq_pool_put(&dqk, 0, item);
    dq_shop_setup(&dqk, a, b, c, 100, 1000);
    dq_quiet.log[0] = '\0';
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == 16 && dq_steel(a) == 100 && dqk.pool.coins[4] == 1000);
    CHECK(strstr(dq_quiet.log, "OverLoaded") != NULL);
    CHECK(dqk.pool.item_count == 1);
    while (a->item_count > 0) cok_character_remove_item(a, 0);

    /* steel 60000 (weight over the allowance): a sword is refused */
    dq_shop_setup(&dqk, a, b, c, 60000, 0);
    dq_quiet.log[0] = '\0';
    dq_keys("b\r\x1b" "e");
    CHECK(queen_shop_for_test(&dqk) && dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == 0 && dq_steel(a) == 60000 && dqk.pool.item_count == 1);
    CHECK(strstr(dq_quiet.log, "OverLoaded") != NULL); /* the price is met: 60000, not -5536 */
    CHECK(strstr(dq_quiet.log, "not enough money.") == NULL);

    /* the same with 5600 gems: the weight's 16 bits wrap (65600 is 64), the sword is taken and
     * the steel, unsigned, pays alone: the pool keeps its 1000 */
    dq_shop_setup(&dqk, a, b, c, 60000, 1000);
    cok_field_set16_at(cok_rules_dark_queen.character, a->record, COK_FIELD_COINS, 5, 5600);
    char error[300];
    CHECK(cok_character_stats(a, cok_game_rules(&dqk), &dqk.item_types, error, sizeof error));
    dq_keys("pb\r\x1b" "en");
    CHECK(queen_shop_for_test(&dqk) && dqk.vm.status == COK_ECL_OK);
    CHECK(a->item_count == 1 && dq_steel(a) == 59985 && dqk.pool.coins[4] == 1000);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    dq_clear_pool(&dqk);
}

/* Share (part 20b, 74b9:01ee) over six standing members with 200 steel each, the pool 1000 steel,
 * 3 gems, 1 jewelry: the probe's shares (steel 367 four times, 366 twice; gems 1 for the first
 * three; jewelry 1 for the first), the pool empty. */
static void test_dark_queen_treasure_share(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's treasure share not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *m[6];
    for (int i = 0; i < 6; ++i) {
        m[i] = dq_member(&dqk, 0, 1);
        cok_field_set16_at(L, m[i]->record, COK_FIELD_COINS, 4, 200);
    }
    CHECK(dqk.party.count == 6);
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dqk.pool.coins[5] = 3;
    dqk.pool.coins[6] = 1;
    dqk.vm.character = m[0]->record;
    dq_menu(&dqk, "se");
    CHECK(dqk.vm.status == COK_ECL_OK);
    for (int i = 0; i < 6; ++i) {
        CHECK(cok_field_u16_at(L, m[i]->record, COK_FIELD_COINS, 4) == (i < 4 ? 367 : 366));
        CHECK(cok_field_u16_at(L, m[i]->record, COK_FIELD_COINS, 5) == (i < 3 ? 1 : 0));
        CHECK(cok_field_u16_at(L, m[i]->record, COK_FIELD_COINS, 6) == (i == 0 ? 1 : 0));
    }
    CHECK(dqk.pool.coins[4] == 0 && dqk.pool.coins[5] == 0 && dqk.pool.coins[6] == 0);
}

/* Share with no counted member (NPC 0x01: it takes a share but is not counted, so n is 0): each
 * share is 0xffff, and each record over the cap takes the fit (the cap 1500 less its weight, which
 * holds its 200 steel: 1300), not a divide by zero. The rest is not given (no room is left) and the
 * pool is lost on leaving (treasure_end's free). */
static void test_dark_queen_treasure_share_none_counted(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's share with none counted not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *m[2];
    for (int i = 0; i < 2; ++i) {
        m[i] = dq_member(&dqk, 0, 1);
        cok_field_set8(L, m[i]->record, COK_FIELD_NPC, 0x01);
        cok_field_set16_at(L, m[i]->record, COK_FIELD_COINS, 4, 200);
    }
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dqk.vm.character = m[0]->record;
    dq_menu(&dqk, "sen");
    CHECK(dqk.vm.status == COK_ECL_OK && dqk.party.count == 2);
    CHECK(cok_field_u16_at(L, m[0]->record, COK_FIELD_COINS, 4) == 1500);
    CHECK(cok_field_u16_at(L, m[1]->record, COK_FIELD_COINS, 4) == 1500);
}

/* A 0xb3 member is counted in the shares but takes none: six members, five normal and one 0xb3,
 * 1000 steel: the five take 166 each (the first four one more), the 0xb3 keeps its 200. Then Pool
 * and Share: the pool gathers the members' steel, and the 1201 over six is 200 each and 1 more for
 * the first. */
static void test_dark_queen_treasure_pool_and_share(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's pool and share not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *m[6];
    for (int i = 0; i < 6; ++i) {
        m[i] = dq_member(&dqk, 0, 1);
        cok_field_set16_at(L, m[i]->record, COK_FIELD_COINS, 4, 200);
    }
    cok_field_set8(L, m[5]->record, COK_FIELD_NPC, 0xb3);
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dqk.vm.character = m[0]->record;
    dq_menu(&dqk, "se");
    CHECK(dqk.vm.status == COK_ECL_OK);
    for (int i = 0; i < 5; ++i)
        CHECK(cok_field_u16_at(L, m[i]->record, COK_FIELD_COINS, 4) == (i < 4 ? 367 : 366));
    CHECK(cok_field_u16_at(L, m[5]->record, COK_FIELD_COINS, 4) == 200);
    CHECK(dqk.pool.coins[4] == 0);

    /* Pool then Share: the pool holds 1 steel to start (money, so the menu offers Share), the
     * members' 1200 come in with it: 1201 over six is 200 each and 1 more for the first. Share
     * again after the pool, Exit with no money leaves without a question. */
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1;
    for (int i = 0; i < 6; ++i) cok_field_set16_at(L, m[i]->record, COK_FIELD_COINS, 4, 200);
    cok_field_set8(L, m[5]->record, COK_FIELD_NPC, 0);
    dqk.vm.character = m[0]->record;
    dq_menu(&dqk, "pse");
    CHECK(dqk.vm.status == COK_ECL_OK);
    CHECK(cok_field_u16_at(L, m[0]->record, COK_FIELD_COINS, 4) == 201);
    for (int i = 1; i < 6; ++i) CHECK(cok_field_u16_at(L, m[i]->record, COK_FIELD_COINS, 4) == 200);
    CHECK(dqk.pool.coins[4] == 0);
}

/* The claim question's Yes/No bar animates the small picture by DS:ae64 (1bdb:0424 passes it):
 * with a picture shown before COMBAT the question's wait animates it, with none it does not. */
static void test_dark_queen_claim_animation(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's claim animation not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    dq_member(&dqk, 0, 1);
    dq_member(&dqk, 0, 1);
    dq_frames = &dqk;
    for (int flag = 0; flag < 2; ++flag) {
        dq_clear_pool(&dqk);
        dqk.pool.coins[4] = 1000;
        dqk.picture_shown = flag;
        dq_animating = true;
        dq_menu(&dqk, "e\x03n"); /* Exit, the question's wait, No */
        CHECK(dqk.vm.status == COK_ECL_OK && dq_animating == (bool)flag);
    }
    dq_frames = NULL;
}

/* The mode-6 redraw keeps the small picture's frame (63ae:00c4-00d9 skips the load and the
 * reset of DS:b20e): the menu's wait advances to frame 1, View and Escape show the menu again,
 * and it still has frame 1. */
static void test_dark_queen_picture_frame_kept(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's picture frame not checked");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    dq_member(&dqk, 0, 1);
    dq_member(&dqk, 0, 1);
    dq_clear_pool(&dqk);
    dqk.pool.coins[4] = 1000;
    dq_frames = &dqk;
    dq_menu(&dqk, "\x02v\x1b");
    CHECK(cok_dark_queen_picture_frame(&dqk) == 1);
    dq_frames = NULL;
}

/* The temple's Down picks the next member (7825:0af6 calls 5e22:067c): the Dark Queen temple's
 * menu from the first member, Down, Exit. */
static void test_dark_queen_temple_member_keys(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's temple member keys not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    dq_member(&dqk, 0, 1);
    cok_character *b = dq_member(&dqk, 0, 1);
    dqk.vm.character = dqk.party.members[0]->record;
    dq_keys("\x01P" "e");
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.character == b->record);
}

/* The temple's bar does not animate the small picture (7825:0b43 pushes 0 for the anim): with
 * picture 0x81 loaded, the temple's wait is not animating. */
static void test_dark_queen_temple_no_animation(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's temple animation not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    dq_member(&dqk, 0, 1);
    DQK_RUN(&dqk, DQK_PICTURE, 0, 0x81);
    CHECK(dqk.vm.status == COK_ECL_OK);
    dq_frames = &dqk;
    dq_animating = true;
    dq_keys("\x03" "e");
    cok_dark_queen_temple(&dqk);
    CHECK(!dq_animating);
    dq_frames = NULL;
}

/* View's Lay, Cure and the former paladin (part 51c: 86b8:314e, 31af, 3200, 3319, 177e:21bd). */

/* 177e:21bd: a former paladin is human (+0x58 6) with a level (the first class slot of +0xa5-+0xaa that
 * is not 0, else +0xab) above +0x92. */
static void test_lay_former_paladin(void)
{
    uint8_t c[0x100];
    memset(c, 0, sizeof c);
    c[0x58] = 6;
    c[0xa5 + 2] = 5;
    c[0x92] = 4;
    CHECK(queen_former_paladin(c));
    c[0x92] = 5;
    CHECK(!queen_former_paladin(c));
    c[0x92] = 6;
    CHECK(!queen_former_paladin(c));
    /* The first class held, not the highest. */
    c[0xa5 + 3] = 9;
    c[0xab] = 9;
    CHECK(!queen_former_paladin(c));
    memset(c, 0, sizeof c);
    c[0x58] = 6;
    c[0xab] = 7;
    c[0x92] = 4;
    CHECK(queen_former_paladin(c));
    c[0x58] = 5;
    CHECK(!queen_former_paladin(c));
}

/* A party of one (or of the given members): a paladin of 11 with 2 cures left and 50 steel, holding a sword
 * (Items on View's bar). The member is the one viewed. */
static cok_character *lay_alone(cok_adventure *dqk, uint8_t status)
{
    const cok_character_layout *L = cok_rules_dark_queen.character;
    while (dqk->party.count > 0) cok_party_remove(&dqk->party, 0);
    cok_character *m = dq_member(dqk, status, 1);
    m->record[0x5a] = 3;
    m->record[0xa8] = 11;
    m->record[0x88] = 2;
    cok_field_set16_at(L, m->record, COK_FIELD_COINS, 4, 50);
    uint8_t item[COK_ITEM_SIZE];
    dq_item_hex(item, dq_sword_hex);
    dq_hold(m, item);
    dqk->vm.character = m->record;
    return m;
}

/* The View menu's line for the member (Escape leaves it), as logged. */
static void lay_view(cok_adventure *dqk, cok_character *m, const char *keys)
{
    dqk->vm.mode = 4;
    dqk->vm.character = m->record;
    dq_keys(keys);
    dq_quiet.log[0] = '\0';
}

/* The pixel column where the picker's Select starts on the bar last shown (dq_shown): its white S. */
static int lay_select_column(void)
{
    for (int x = 96; x < 200; ++x)
        for (int y = 189; y < 197; ++y)
            if (dq_shown[y * 320 + x] == 15) return x & ~7;
    return -1;
}

/* Lay on hands, and the cures (86b8:3200, 3319): the words on View's bar, the heals, the effects, the
 * picker's first member and the keys running out. */
static void test_lay_view(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's Lay and Cure not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;

    /* The bar's words: a paladin with cures left has Lay and Cure; a former paladin (human, a level
     * 5 over +0x92 4, +0xaf 9) has them too; status 1, an 0x8c, no cures left, mode 10 and mode 5 do not. */
    cok_character *m = lay_alone(&dqk, 0);
    lay_view(&dqk, m, "\x1b");
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "Lay Cure Exit") != NULL);
    m->record[0x88] = 0;
    lay_view(&dqk, m, "\x1b");
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "Lay Exit") != NULL);
    m->record[0x88] = 2;
    m->record[0x5a] = 0;
    m->record[0x58] = 6;
    m->record[0xa5 + 2] = 5;
    m->record[0x92] = 4;
    m->record[0xaf] = 9;
    lay_view(&dqk, m, "\x1b");
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "Lay Cure Exit") != NULL);
    m->record[0xaf] = 0; /* never a paladin */
    lay_view(&dqk, m, "\x1b");
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "Lay") == NULL && strstr(dq_quiet.log, "Cure") == NULL);
    m->record[0x58] = 0;
    m->record[0x5a] = 3;
    m->record[0xaf] = 0;
    CHECK(queen_add_raw(&dqk, m, 0x8c, 1440, 0, false));
    lay_view(&dqk, m, "\x1b");
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "Lay") == NULL && strstr(dq_quiet.log, "Cure Exit") != NULL);
    cok_effects_remove(&dqk.effects, m, NULL, 0x8c);
    cok_character *s1 = lay_alone(&dqk, 1);
    lay_view(&dqk, s1, "\x1b");
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "Lay") == NULL && strstr(dq_quiet.log, "Cure") == NULL);
    cok_character *v = lay_alone(&dqk, 0);
    lay_view(&dqk, v, "\x1b");
    dqk.vm.mode = 10;
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "Lay") == NULL && strstr(dq_quiet.log, "Cure") == NULL);
    lay_view(&dqk, v, "\x1b");
    dqk.vm.mode = 5;
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "Lay") == NULL && strstr(dq_quiet.log, "Cure") == NULL);
    dqk.vm.mode = 4;

    /* Lay at 30 of 61 with +0xa8 11: 2 times 11 more, 52, "feels better", and 0x8c (1440 minutes, value 0,
     * flag 0) on the paladin. */
    cok_character *p = lay_alone(&dqk, 0);
    cok_field_set8(L, p->record, COK_FIELD_MAX_HIT_POINTS, 61);
    cok_field_set8(L, p->record, COK_FIELD_HIT_POINTS, 30);
    lay_view(&dqk, p, "lse");
    CHECK(queen_view_member(&dqk) && dq_quiet.at == 3);
    CHECK(cok_field_u8(L, p->record, COK_FIELD_HIT_POINTS) == 52);
    CHECK(strstr(dq_quiet.log, "feels better") != NULL);
    cok_effect *e = cok_character_find_effect(p, 0x8c);
    CHECK(e != NULL && e->duration == 1440 && e->value == 0 && !e->on_remove);

    /* The picker's bar: the prompt has two blanks, its own (DS:909d, 90c8) and the picker's (8d8a), so Select
     * starts at pixel 104. */
    cok_effects_remove(&dqk.effects, p, NULL, 0x8c);
    dq_watch = &dqk;
    lay_view(&dqk, p, "l");
    CHECK(!queen_view_member(&dqk) && lay_select_column() == 104);
    lay_view(&dqk, p, "c");
    CHECK(!queen_view_member(&dqk) && lay_select_column() == 104);
    dq_watch = NULL;

    /* The amount is a byte (86b8:324d): twice 130 is 4. The message is one draw. */
    p->record[0xa8] = 130;
    cok_field_set8(L, p->record, COK_FIELD_HIT_POINTS, 30);
    uint32_t before = dqk.vm.seed;
    lay_view(&dqk, p, "lse");
    CHECK(queen_view_member(&dqk) && cok_field_u8(L, p->record, COK_FIELD_HIT_POINTS) == 34);
    CHECK(dqk.vm.seed == before * 0x6d25 + 1);
    p->record[0xa8] = 11;

    /* At the most: "feels better", nothing gained, 0x8c still added. */
    cok_field_set8(L, p->record, COK_FIELD_HIT_POINTS, 61);
    cok_effects_remove(&dqk.effects, p, NULL, 0x8c);
    lay_view(&dqk, p, "lse");
    CHECK(queen_view_member(&dqk) && cok_field_u8(L, p->record, COK_FIELD_HIT_POINTS) == 61);
    CHECK(strstr(dq_quiet.log, "feels better") != NULL && cok_character_find_effect(p, 0x8c) != NULL);

    /* The picker starts on the first member whoever is viewed: the first (30 of 61) is healed, the paladin
     * viewed (10 of 61) is not, and gets 0x8c. */
    cok_character *first = lay_alone(&dqk, 0);
    cok_field_set8(L, first->record, COK_FIELD_MAX_HIT_POINTS, 61);
    cok_field_set8(L, first->record, COK_FIELD_HIT_POINTS, 30);
    cok_character *viewed = dq_member(&dqk, 0, 1);
    viewed->record[0x5a] = 3;
    viewed->record[0xa8] = 11;
    viewed->record[0x88] = 2;
    cok_field_set8(L, viewed->record, COK_FIELD_MAX_HIT_POINTS, 61);
    cok_field_set8(L, viewed->record, COK_FIELD_HIT_POINTS, 10);
    lay_view(&dqk, viewed, "lse");
    CHECK(queen_view_member(&dqk));
    CHECK(cok_field_u8(L, first->record, COK_FIELD_HIT_POINTS) == 52);
    CHECK(cok_field_u8(L, viewed->record, COK_FIELD_HIT_POINTS) == 10);
    CHECK(cok_character_find_effect(viewed, 0x8c) != NULL);
    CHECK(cok_character_find_effect(first, 0x8c) == NULL);

    /* A dead member (status 6, first): "is unaffected", and 0x8c still added on the paladin. With 0xb9 held
     * (the heal guard): "feels better" and 0xb9 gone. */
    while (dqk.party.count > 0) cok_party_remove(&dqk.party, 0);
    cok_character *dead = dq_member(&dqk, 6, 1);
    cok_character *paladin = dq_member(&dqk, 0, 1);
    paladin->record[0x5a] = 3;
    paladin->record[0x88] = 2;
    lay_view(&dqk, paladin, "lse");
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "is unaffected") != NULL);
    CHECK(cok_character_find_effect(paladin, 0x8c) != NULL);
    CHECK(queen_add_raw(&dqk, dead, 0xb9, 10, 255, false));
    cok_effects_remove(&dqk.effects, paladin, NULL, 0x8c);
    lay_view(&dqk, paladin, "lse");
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "feels better") != NULL);
    CHECK(cok_character_find_effect(dead, 0xb9) == NULL);

    /* A former paladin gains 0 (its +0xa8 is 0) and "feels better". */
    cok_character *former = lay_alone(&dqk, 0);
    former->record[0x5a] = 0;
    former->record[0xa8] = 0;
    former->record[0x58] = 6;
    former->record[0xa5 + 2] = 5;
    former->record[0x92] = 4;
    former->record[0xaf] = 9;
    cok_field_set8(L, former->record, COK_FIELD_MAX_HIT_POINTS, 61);
    cok_field_set8(L, former->record, COK_FIELD_HIT_POINTS, 30);
    lay_view(&dqk, former, "lse");
    CHECK(queen_view_member(&dqk) && cok_field_u8(L, former->record, COK_FIELD_HIT_POINTS) == 30);
    CHECK(strstr(dq_quiet.log, "feels better") != NULL && cok_character_find_effect(former, 0x8c) != NULL);

    /* Escape at the picker: no 0x8c, no heal, and no draw (the seed kept). */
    cok_character *esc = lay_alone(&dqk, 0);
    cok_field_set8(L, esc->record, COK_FIELD_MAX_HIT_POINTS, 61);
    cok_field_set8(L, esc->record, COK_FIELD_HIT_POINTS, 30);
    uint32_t seed = dqk.vm.seed;
    lay_view(&dqk, esc, "l\x1b" "e");
    CHECK(queen_view_member(&dqk) && dq_quiet.at == 3);
    CHECK(cok_field_u8(L, esc->record, COK_FIELD_HIT_POINTS) == 30 && cok_character_find_effect(esc, 0x8c) == NULL);
    CHECK(dqk.vm.seed == seed);

    /* Cure: No changes nothing; Yes takes +0x88 from 2 to 1 and gives 0x6e (10080 minutes, value 0, flag 1)
     * and the paladin's name on the bar; with 0x6e held there is still one. The keys running out at the
     * picker or at the question end it with nothing changed. */
    cok_character *c = lay_alone(&dqk, 0);
    char name[17];
    cok_field_name(L, c->record, name);
    char said[64];
    snprintf(said, sizeof said, "%s cures the healthy", name);
    lay_view(&dqk, c, "csne");
    CHECK(queen_view_member(&dqk) && c->record[0x88] == 2 && cok_character_find_effect(c, 0x6e) == NULL);
    CHECK(strstr(dq_quiet.log, "is not diseased") != NULL && strstr(dq_quiet.log, "cures the healthy") == NULL);
    lay_view(&dqk, c, "csye");
    CHECK(queen_view_member(&dqk) && c->record[0x88] == 1);
    cok_effect *cure = cok_character_find_effect(c, 0x6e);
    CHECK(cure != NULL && cure->duration == 10080 && cure->value == 0 && cure->on_remove);
    CHECK(strstr(dq_quiet.log, said) != NULL);
    lay_view(&dqk, c, "csye");
    CHECK(queen_view_member(&dqk) && c->record[0x88] == 0);
    int held = 0;
    for (cok_effect *f = c->effects; f != NULL; f = f->next) held += f->id == 0x6e;
    CHECK(held == 1);
    /* The one picked is not diseased, the paladin cures: two members with names of their own. */
    cok_character *sick = lay_alone(&dqk, 0);
    memcpy(sick->record + 0x68, "SICK", 5);
    cok_character *healer = dq_member(&dqk, 0, 1);
    healer->record[0x5a] = 3;
    healer->record[0x88] = 1;
    memcpy(healer->record + 0x68, "HEALER", 7);
    lay_view(&dqk, healer, "csye");
    CHECK(queen_view_member(&dqk) && strstr(dq_quiet.log, "HEALER cures the healthy") != NULL);
    CHECK(healer->record[0x88] == 0 && sick->record[0x88] == 2 && cok_character_find_effect(sick, 0x6e) == NULL);
    CHECK(cok_character_find_effect(healer, 0x6e) != NULL);
    /* The keys run out at Lay's picker (nothing healed, no 0x8c), at Cure's and at its question (+0x88 kept). */
    cok_character *k = lay_alone(&dqk, 0);
    cok_field_set8(L, k->record, COK_FIELD_MAX_HIT_POINTS, 61);
    cok_field_set8(L, k->record, COK_FIELD_HIT_POINTS, 30);
    lay_view(&dqk, k, "l");
    CHECK(!queen_view_member(&dqk) && cok_field_u8(L, k->record, COK_FIELD_HIT_POINTS) == 30);
    CHECK(cok_character_find_effect(k, 0x8c) == NULL);
    lay_view(&dqk, k, "c");
    CHECK(!queen_view_member(&dqk) && k->record[0x88] == 2);
    lay_view(&dqk, k, "cs");
    CHECK(!queen_view_member(&dqk) && k->record[0x88] == 2 && cok_character_find_effect(k, 0x6e) == NULL);
    dqk.vm.mode = 4;
}

/* The temple's View ends on a filtered key (7825:0bb5, DS:c2f5): Escape at Items, Trade's picker, Lay's
 * picker and Drop's coins ends View and the temple's menu is the temple's (the Repair count: its menu drawn
 * again); a pad key at View's bar is not filtered (its bar's flags are 0), so View keeps waiting; the
 * adventure's View (mode 4) comes back to the sheet after Items' Escape. */
static void test_lay_temple_view(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's temple View ends not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    lay_alone(&dqk, 0);
    /* v i Escape: Items ends with the temple's View, the temple's menu again, then Exit. */
    dq_keys("vi\x1b" "e");
    dq_quiet.log[0] = '\0';
    dqk.vm.mode = 4;
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4 && dq_count(dq_quiet.log, "Repair") == 2);
    CHECK(dq_count(dq_quiet.log, "Lay") == 1);

    /* v i e e e: Items' Exit gives View's menu again (Lay twice), then View's Exit, the temple's Exit. */
    lay_alone(&dqk, 0);
    dq_keys("vieee");
    dq_quiet.log[0] = '\0';
    dqk.vm.mode = 4;
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 5 && dq_count(dq_quiet.log, "Lay") == 2);
    CHECK(dq_count(dq_quiet.log, "Repair") == 2);

    /* v, a pad key (Down: 0 then P) at View's bar is not a filtered key: nothing happens, then Exit, the temple's Exit. */
    lay_alone(&dqk, 0);
    dq_keys("v\x01Pee");
    dq_quiet.log[0] = '\0';
    dqk.vm.mode = 4;
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 5 && dq_count(dq_quiet.log, "Repair") == 2);

    /* v t Escape: Trade's picker ends View; the temple's Exit after it. */
    lay_alone(&dqk, 0);
    dq_keys("vt\x1b" "e");
    dq_quiet.log[0] = '\0';
    dqk.vm.mode = 4;
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4 && dq_count(dq_quiet.log, "Repair") == 2);

    /* v l Escape: Lay's picker ends View: no 0x8c. */
    cok_character *l = lay_alone(&dqk, 0);
    dq_keys("vl\x1b" "e");
    dq_quiet.log[0] = '\0';
    dqk.vm.mode = 4;
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4 && dq_count(dq_quiet.log, "Repair") == 2);
    CHECK(cok_character_find_effect(l, 0x8c) == NULL);

    /* v d Escape: the coins' list's Escape ends View. */
    lay_alone(&dqk, 0);
    dq_keys("vd\x1b" "e");
    dq_quiet.log[0] = '\0';
    dqk.vm.mode = 4;
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4 && dq_count(dq_quiet.log, "Repair") == 2);

    /* v d s Escape: an amount (86b8:2586) is no bar, so its Escape is 0 and Drop's coins are listed again
     * (nothing dropped); Escape there ends View. */
    cok_character *d = lay_alone(&dqk, 0);
    dq_keys("vds\x1b\x1b" "e");
    dq_quiet.log[0] = '\0';
    dqk.vm.mode = 4;
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 6 && dq_count(dq_quiet.log, "Repair") == 2);
    CHECK(dq_count(dq_quiet.log, "Select Exit") == 2 && dq_count(dq_quiet.log, "Lay") == 1);
    CHECK(cok_field_u16_at(cok_rules_dark_queen.character, d->record, COK_FIELD_COINS, 4) == 50);

    /* v t s s Escape: Trade's amount likewise: the coins again, Escape the picker again, Escape ends View. */
    lay_alone(&dqk, 0);
    dq_keys("vtss\x1b\x1b\x1b" "e");
    dq_quiet.log[0] = '\0';
    dqk.vm.mode = 4;
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 8 && dq_count(dq_quiet.log, "Repair") == 2);
    CHECK(dq_count(dq_quiet.log, "Select Exit") == 4 && dq_count(dq_quiet.log, "Lay") == 1);

    /* The questions are bars: Escape at Cure's (No) and at Items' "Lose it?" (No) ends View; n does not. */
    cok_character *q = lay_alone(&dqk, 0);
    dq_keys("vcs\x1b" "e");
    dq_quiet.log[0] = '\0';
    dqk.vm.mode = 4;
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 5 && dq_count(dq_quiet.log, "Repair") == 2);
    CHECK(q->record[0x88] == 2 && dq_count(dq_quiet.log, "Lay") == 1);
    dq_keys("vcsnee");
    dq_quiet.log[0] = '\0';
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 6 && dq_count(dq_quiet.log, "Lay") == 2);
    q = lay_alone(&dqk, 0);
    dq_keys("vid\x1b" "e");
    dq_quiet.log[0] = '\0';
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 5 && dq_count(dq_quiet.log, "Repair") == 2);
    CHECK(q->item_count == 1);

    /* Spells' list: Escape ends View. */
    cok_character *priest = lay_alone(&dqk, 0);
    priest->record[0xa5] = 9;
    priest->record[0x7d] = 9; /* wisdom */
    priest->record[0xce] = 3;
    dq_keys("vs\x1b" "e");
    dq_quiet.log[0] = '\0';
    cok_dark_queen_temple(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4 && dq_count(dq_quiet.log, "Repair") == 2);
    CHECK(dq_count(dq_quiet.log, "Items Spells") == 1 && strstr(dq_quiet.log, "Cure Light Wounds") != NULL);

    /* The adventure's View (mode 4): Items' Escape is the sheet again, View's menu (Lay twice), then Exit. */
    lay_alone(&dqk, 0);
    lay_view(&dqk, dqk.party.members[0], "i\x1b" "e");
    CHECK(queen_view_member(&dqk) && dq_quiet.at == 3 && dq_count(dq_quiet.log, "Lay") == 2);
}

#undef DQK_PICTURE
#undef DQK_SETUP
#undef DQK_APPROACH

#undef DQK_LOAD_MONSTER
#undef DQK_CLEARMONSTERS
#undef DQK_COMBAT

#define DQK_CLEARMONSTERS 0x1c
#define DQK_COMBAT 0x24

/* Part 43a: the vault (queen_vault.c, 771f:09a0) through COMBAT with no monsters and var 0x31 1,
 * on a temp save folder. Each visit ends with Exit (or the keys running out) and then the rest of
 * COMBAT, which may stop later (the party's after-combat); the checks are the menu's bar, the
 * folder's files, the pool and the members. */
static char vault_dir[256];

/* A fresh folder, and the adventure's save folder set to it. */
static void vault_folder(cok_adventure *adv)
{
    CHECK(test_temp_dir(vault_dir, sizeof vault_dir, "cok_dqk_vault") != NULL);
    snprintf(adv->save_dir, sizeof adv->save_dir, "%s", vault_dir);
}

/* The adventure closed and its folder removed, with the vault's files in it. */
static void vault_close(cok_adventure *adv)
{
    for (char letter = 'A'; letter <= 'Z'; ++letter) {
        char path[400];
        snprintf(path, sizeof path, "%s/VAULT%c.DAT", vault_dir, letter);
        remove(path);
    }
    CHECK(rmdir(vault_dir) == 0);
    cok_adventure_close(adv);
}

/* The bytes of a file of the folder (name), its size in *size; false where it is not there. */
static bool vault_file(const char *name, uint8_t *data, size_t cap, size_t *size)
{
    char path[400];
    snprintf(path, sizeof path, "%s/%s", vault_dir, name);
    FILE *f = fopen(path, "rb");
    if (f == NULL) return false;
    *size = fread(data, 1, cap, f);
    fclose(f);
    return true;
}

/* A vault file of the folder (VAULT<letter>.DAT) made by the writer (cok_vault_write_game), with
 * the given coins and items (each a 63-byte item, its 17 bytes written). */
static void vault_fixture(char letter, uint32_t steel, uint32_t gems, uint32_t jewelry,
                          uint8_t (*items)[COK_ITEM_SIZE], size_t count)
{
    cok_vault v = {0};
    uint32_t coins[3] = {steel, gems, jewelry};
    for (int k = 0; k < 3; ++k)
        for (int b = 0; b < 4; ++b) v.coins[4 * k + b] = (uint8_t)(coins[k] >> (8 * b));
    v.items = (uint8_t *)items;
    v.item_count = count;
    char path[400], error[300];
    snprintf(path, sizeof path, "%s/VAULT%c.DAT", vault_dir, letter);
    CHECK(cok_vault_write_game(path, &cok_rules_dark_queen, &v, NULL, 0, error, sizeof error));
}

/* An item of type (0x40 a weapon's kind: the Items list names it) with count 1, weight 1, value 7,
 * for the vault's file or the member. */
static void vault_item_bytes(uint8_t item[COK_ITEM_SIZE], uint8_t type, uint8_t count)
{
    memset(item, 0, COK_ITEM_SIZE);
    item[0x28] = type;
    item[0x2c] = 1;
    item[0x2e] = 7;
    item[0x35] = count;
}

/* The member's steel, gems and jewelry set (coins 4-6 as words). */
static void vault_coins(cok_character *c, uint16_t steel, uint16_t gems, uint16_t jewelry)
{
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_field_set16_at(L, c->record, COK_FIELD_COINS, 4, steel);
    cok_field_set16_at(L, c->record, COK_FIELD_COINS, 5, gems);
    cok_field_set16_at(L, c->record, COK_FIELD_COINS, 6, jewelry);
}

/* One visit: the keys at the vault's menu (and after it, the continue prompt's Return), the
 * log cleared. */
static cok_ecl_status vault_visit(cok_adventure *adv, const char *keys)
{
    static char typed_keys[64];
    snprintf(typed_keys, sizeof typed_keys, "%s", keys);
    dq_keys(typed_keys);
    dq_quiet.log[0] = '\0';
    cok_ecl_set_var(&adv->vm, COK_VAR_VAULT, 1);
    return DQK_RUN(adv, DQK_COMBAT);
}

/* The vault's pool and members' coins and items, as the test set them, by a visit of keys. */
static void test_dark_queen_vault_bar(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1);
    dqk.vm.character = a->record;
    dqk.vault_letter = 'Z';
    /* Nothing anywhere: "View Pool Exit". */
    vault_visit(&dqk, "\x1b");
    CHECK(strstr(dq_quiet.log, "menu: ~View ~Pool ~Exit;") != NULL);
    /* Coins on the member: Money. */
    vault_coins(a, 1000, 0, 0);
    vault_visit(&dqk, "\x1b");
    CHECK(strstr(dq_quiet.log, "menu: ~View ~Pool ~Money ~Exit;") != NULL);
    vault_coins(a, 0, 0, 0);
    /* An item on the member: Items. */
    uint8_t item[COK_ITEM_SIZE];
    vault_item_bytes(item, 0x40, 1);
    CHECK(cok_character_insert_item(a, a->item_count, item));
    vault_visit(&dqk, "\x1b");
    CHECK(strstr(dq_quiet.log, "menu: ~View ~Pool ~Items ~Exit;") != NULL);
    cok_character_remove_item(a, 0);
    /* A vault of one steel: Take. */
    vault_fixture('A', 1, 0, 0, NULL, 0);
    dqk.vault_letter = 'A';
    vault_visit(&dqk, "\x1b");
    CHECK(strstr(dq_quiet.log, "menu: ~View ~Take ~Pool ~Exit;") != NULL);
    /* A vault of one item: Take too. */
    uint8_t one[COK_ITEM_SIZE];
    vault_item_bytes(one, 0x40, 1);
    vault_fixture('A', 0, 0, 0, (uint8_t (*)[COK_ITEM_SIZE])one, 1);
    vault_visit(&dqk, "\x1b");
    CHECK(strstr(dq_quiet.log, "menu: ~View ~Take ~Pool ~Exit;") != NULL);
    /* Forty thousand gems on the member alone still give Money (the coin is a word). */
    dqk.vault_letter = 'Z';
    vault_coins(a, 0, 40000, 0);
    vault_visit(&dqk, "\x1b");
    CHECK(strstr(dq_quiet.log, "menu: ~View ~Pool ~Money ~Exit;") != NULL);
    vault_close(&dqk);
}

/* Exit with nothing done: VAULTT.DAT is there, 866 bytes, the coins 0, ff ff, the count 0, then the
 * item table's bytes; the letter 'T'; the pool freed. */
static void test_dark_queen_vault_exit(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault exit not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    dq_member(&dqk, 0, 1);
    dqk.vault_letter = 'Z';
    vault_visit(&dqk, "\x1b");
    CHECK(dqk.vault_letter == 'T' && dqk.pool.item_count == 0 && dqk.pool.coins[4] == 0);
    uint8_t data[1024];
    size_t size = 0;
    CHECK(vault_file("VAULTT.DAT", data, sizeof data, &size));
    CHECK(size == 866);
    for (int i = 0; i < 12; ++i) CHECK(data[i] == 0);
    CHECK(data[12] == 0xff && data[13] == 0xff && data[14] == 0 && data[15] == 0);
    CHECK(memcmp(data + 16, &dqk.item_table[0][0], 850) == 0);
    vault_close(&dqk);
}

/* Money: 400 of 1000 steel (m, Return, 400, Return, Escape, Escape): the file's steel 400, the
 * member's 600; 9999 typed takes all 1000; the second visit's pool is the file's. */
static void test_dark_queen_vault_money(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault money not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *a = dq_member(&dqk, 0, 1);
    dqk.vm.character = a->record;
    dqk.vault_letter = 'Z';
    vault_coins(a, 1000, 2, 3);
    vault_visit(&dqk, "m\r400\r\x1b\x1b");
    uint8_t data[1024];
    size_t size = 0;
    CHECK(vault_file("VAULTT.DAT", data, sizeof data, &size) && size == 866);
    CHECK(data[0] == 0x90 && data[1] == 0x01 && data[2] == 0 && data[3] == 0);
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 4) == 600);
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 5) == 2);
    /* 9999 typed: all the steel that is left, 600, is the most; the file's steel is then 1000. */
    vault_coins(a, 1000, 0, 0);
    vault_fixture('Q', 0, 0, 0, NULL, 0);
    dqk.vault_letter = 'Q';
    vault_visit(&dqk, "m\r9999\r\x1b\x1b");
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 4) == 0);
    CHECK(vault_file("VAULTT.DAT", data, sizeof data, &size) && data[0] == 0xe8 && data[1] == 0x03);
    /* The second visit: the pool is the file's steel (1000), so Take is on the bar. */
    vault_visit(&dqk, "\x1b");
    CHECK(strstr(dq_quiet.log, "menu: ~View ~Take ~Pool ~Exit;") != NULL);
    vault_close(&dqk);
}

/* A steel of 0xffffff00 in the file and 1000 more to the pool: 744 (32 bits, it wraps). */
static void test_dark_queen_vault_wrap(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault wrap not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1);
    dqk.vm.character = a->record;
    vault_coins(a, 1000, 0, 0);
    vault_fixture('B', 0xffffff00u, 0, 0, NULL, 0);
    dqk.vault_letter = 'B';
    vault_visit(&dqk, "m\r1000\r\x1b\x1b");
    uint8_t data[1024];
    size_t size = 0;
    CHECK(vault_file("VAULTT.DAT", data, sizeof data, &size) && size == 866);
    CHECK(data[0] == 744 % 256 && data[1] == 744 / 256 && data[2] == 0 && data[3] == 0);
    vault_close(&dqk);
}

/* The file's items in order: the first taken (Take, Return, Escape), the other one left; the count
 * is then 1. Keys run out in the menu: no file, the letter kept, the pool kept. */
static void test_dark_queen_vault_items(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault items not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1);
    dqk.vm.character = a->record;
    uint8_t two[2][COK_ITEM_SIZE];
    vault_item_bytes(two[0], 0x40, 1);
    vault_item_bytes(two[1], 0x41, 1);
    vault_fixture('C', 0, 0, 0, two, 2);
    dqk.vault_letter = 'C';
    vault_visit(&dqk, "t\r\x1b\x1b");
    uint8_t data[1024];
    size_t size = 0;
    CHECK(vault_file("VAULTT.DAT", data, sizeof data, &size) && size == 866);
    CHECK(data[14] == 1 && data[15] == 0); /* the count: one left */
    CHECK(data[16] == 0x41); /* the second item's type (the file's 17 bytes at 16) */
    CHECK(a->item_count == 1 && a->items[0][0x28] == 0x40);
    CHECK(*queen_vault_count(&dqk) == 1);
    vault_close(&dqk);
}

/* Keys run out in the vault's menu: no file, the letter kept, the pool still full. */
static void test_dark_queen_vault_keys_out(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault keys not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    dq_member(&dqk, 0, 1);
    vault_fixture('D', 5, 0, 0, NULL, 0);
    dqk.vault_letter = 'D';
    vault_visit(&dqk, "");
    uint8_t data[1024];
    size_t size = 0;
    CHECK(!vault_file("VAULTT.DAT", data, sizeof data, &size));
    CHECK(dqk.vault_letter == 'D' && dqk.pool.coins[4] == 5);
    vault_close(&dqk);
}

/* The visit starts with an empty pool, leaves the last mode alone, and Exit empties the pool again (75cc:151b): what was in
 * it is the file's. */
static void test_dark_queen_vault_pool(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault pool not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    dq_member(&dqk, 0, 1);
    uint8_t item[COK_ITEM_SIZE];
    vault_item_bytes(item, 0x40, 1);
    CHECK(cok_adventure_pool_insert(&dqk, 0, item));
    dqk.pool.coins[4] = 9;
    dqk.vault_letter = 'Z';
    dqk.vm.last_mode = 3;
    vault_visit(&dqk, "\x1b");
    CHECK(strstr(dq_quiet.log, "menu: ~View ~Pool ~Exit;") != NULL);
    CHECK(dqk.vm.last_mode == 3 && dqk.vm.mode == 4);
    vault_fixture('B', 5, 6, 7, (uint8_t (*)[COK_ITEM_SIZE])item, 1);
    dqk.vault_letter = 'B';
    vault_visit(&dqk, "\x1b");
    CHECK(strstr(dq_quiet.log, "menu: ~View ~Take ~Pool ~Exit;") != NULL);
    CHECK(dqk.pool.item_count == 0 && dqk.pool.coins[4] == 0 && dqk.pool.coins[5] == 0 && dqk.pool.coins[6] == 0);
    uint8_t data[1024];
    size_t size = 0;
    CHECK(vault_file("VAULTT.DAT", data, sizeof data, &size) && size == 866);
    CHECK(data[0] == 5 && data[4] == 6 && data[8] == 7 && data[14] == 1);
    vault_close(&dqk);
}

/* Letter 'Z' is no vault, its file or not; a letter with no file is an empty vault. Neither touches the count (DS:acd4, the
 * last vault's: measured), so with 48 in it two items go in and the third is refused. */
static void test_dark_queen_vault_stale_count(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault count not run");
        return;
    }
    static const char letters[] = "ZB";
    for (size_t k = 0; k < 2; ++k) {
        if (k > 0) CHECK(dq_open(&dqk));
        vault_folder(&dqk);
        DQK_RUN(&dqk, DQK_CLEARMONSTERS);
        cok_character *a = dq_member(&dqk, 0, 1);
        dqk.vm.character = a->record;
        uint8_t item[COK_ITEM_SIZE];
        vault_item_bytes(item, 0x40, 1);
        for (int i = 0; i < 3; ++i) CHECK(cok_character_insert_item(a, a->item_count, item));
        vault_fixture('Z', 5, 0, 0, NULL, 0);
        dqk.vault_letter = letters[k];
        *queen_vault_count(&dqk) = 48;
        vault_visit(&dqk, "iddd\x1b\x1b");
        CHECK(strstr(dq_quiet.log, "menu: ~View ~Pool ~Items ~Exit;") != NULL); /* no Take: nothing was read */
        CHECK(dqk.vm.status == COK_ECL_OK && a->item_count == 1 && *queen_vault_count(&dqk) == 50);
        uint8_t data[1024];
        size_t size = 0;
        CHECK(vault_file("VAULTT.DAT", data, sizeof data, &size) && data[0] == 0 && data[14] == 2);
        vault_close(&dqk);
    }
}

/* A file cut short stops the run and nothing is written; a VAULTT.DAT that cannot be written stops it too. */
static void test_dark_queen_vault_errors(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault errors not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    dq_member(&dqk, 0, 1);
    uint8_t three[3][COK_ITEM_SIZE], data[1024];
    size_t size = 0;
    for (int i = 0; i < 3; ++i) vault_item_bytes(three[i], 0x40, 1);
    vault_fixture('C', 1, 2, 3, three, 3);
    CHECK(vault_file("VAULTC.DAT", data, sizeof data, &size) && size == 866);
    char path[400];
    snprintf(path, sizeof path, "%s/VAULTC.DAT", vault_dir);
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL && fwrite(data, 1, 40, f) == 40 && fclose(f) == 0);
    dqk.vault_letter = 'C';
    CHECK(vault_visit(&dqk, "\x1b") == COK_ECL_LOAD_FAILED && dq_quiet.at == 0);
    CHECK(!vault_file("VAULTT.DAT", data, sizeof data, &size) && dqk.vault_letter == 'C');
    snprintf(path, sizeof path, "%s/VAULTT.DAT", vault_dir);
    CHECK(mkdir(path, 0700) == 0);
    dqk.vault_letter = 'Z';
    CHECK(vault_visit(&dqk, "\x1b") == COK_ECL_LOAD_FAILED);
    CHECK(rmdir(path) == 0);
    vault_close(&dqk);
}

/* Down, End, Home and Up pick a member (771f:0b81-0b97: all four). */
static void test_dark_queen_vault_members(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault members not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *m[3];
    for (int i = 0; i < 3; ++i) m[i] = dq_member(&dqk, 0, 1);
    static const struct { const char *keys; int from, to; } cases[] = {
        {"\x01P\x1b", 0, 1}, {"\x01H\x1b", 1, 0}, {"\x01O\x1b", 1, 2}, {"\x01G\x1b", 2, 1},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        dqk.vault_letter = 'Z';
        dqk.vm.character = m[cases[i].from]->record;
        vault_visit(&dqk, cases[i].keys);
        CHECK(dqk.vm.character == m[cases[i].to]->record);
    }
    vault_close(&dqk);
}

/* A refused item leaves the vault's count: the member has sixteen already. */
static void test_dark_queen_vault_take_refused(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault Take not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1);
    dqk.vm.character = a->record;
    uint8_t two[2][COK_ITEM_SIZE];
    vault_item_bytes(two[0], 0x40, 0); /* no count: it joins nothing */
    vault_item_bytes(two[1], 0x41, 0);
    for (int i = 0; i < 16; ++i) CHECK(cok_character_insert_item(a, a->item_count, two[0]));
    cok_field_set8(cok_rules_dark_queen.character, a->record, COK_FIELD_ITEM_COUNT, 16);
    vault_fixture('C', 0, 0, 0, two, 2);
    dqk.vault_letter = 'C';
    vault_visit(&dqk, "t\r\x1b\x1b");
    CHECK(strstr(dq_quiet.log, "OverLoaded") != NULL && a->item_count == 16 && *queen_vault_count(&dqk) == 2);
    vault_close(&dqk);
}

/* The camp's Save to another letter (PROGRAM 0, CAMP_SAVE, save_game) reads the vault of the game's
 * own letter and sets the count from it (dark_queen.c's save_game, DS:acd4): the count was 0 here,
 * the file VAULTA.DAT has three items. */
static void test_dark_queen_vault_save_count(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault save count not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    dqk.vm.character = dq_member(&dqk, 0, 1)->record;
    uint8_t three[3][COK_ITEM_SIZE];
    for (int i = 0; i < 3; ++i) vault_item_bytes(three[i], 0x40, 1);
    vault_fixture('A', 0, 0, 0, three, 3);
    dqk.vault_letter = 'A';
    *queen_vault_count(&dqk) = 0;
    dq_keys("S" "B" "\x1b\x1b\x1b");
    DQK_RUN(&dqk, COK_ECL_PROGRAM, 0);
    CHECK(dqk.vault_letter == 'B' && *queen_vault_count(&dqk) == 3);
    char path[400];
    snprintf(path, sizeof path, "%s/SAVGAMB.QSV", vault_dir);
    CHECK(remove(path) == 0);
    vault_close(&dqk);
}

/* Whether the cells x1-x2 by y1-y2 of the screen at the last key are all the window's grey (colour 23), nothing on them. */
static bool vault_blank(int x1, int y1, int x2, int y2)
{
    for (int y = 8 * y1; y < 8 * (y2 + 1); ++y)
        for (int x = 8 * x1; x < 8 * (x2 + 1); ++x)
            if (dq_shown[320 * y + x] != 23) return false;
    return true;
}

/* The screen: mode 10 draws the adventure's (177e:1b08) over what was there; Money's list is in cells 1-38 by 17-22, and they
 * are cleared after it (771f:0b4c). */
static void test_dark_queen_vault_screen(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's vault screen not run");
        return;
    }
    vault_folder(&dqk);
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1);
    dqk.vm.character = a->record;
    vault_coins(a, 1000, 0, 0);
    dqk.vault_letter = 'Z';
    dq_watch = &dqk;
    memset(dqk.screen.pixels, 0xee, 320 * 200);
    vault_visit(&dqk, "\x1b");
    CHECK(memchr(dq_shown, 0xee, 320 * 8 * 0x17) == NULL);
    vault_visit(&dqk, "m\x1b\x1b");
    CHECK(vault_blank(1, 0x11, 0x26, 0x16));
    vault_visit(&dqk, "m"); /* the keys run out in the list: the screen is the list's */
    CHECK(!vault_blank(1, 0x11, 0x26, 0x11) && vault_blank(1, 0x12, 0x26, 0x16));
    dq_watch = NULL;
    vault_close(&dqk);
}

/* 75cc:0427's award to a monster standing at the results: a record past the party (status 0,
 * active 1) of race 7 with class 2 at level 12. Its may-train (177e:1fe5) reads DS:17dc + race * 7
 * + class, the eighth row of the race table (bytes 49-55, read from the executable); before that
 * row was in the port's table the award ended the program (signal 6). The party's experience is
 * the same as with no such monster (the first run has none). */
static void test_dark_queen_standing_race7(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's standing race 7 monster not run");
        return;
    }
    const cok_character_layout *L = cok_rules_dark_queen.character;
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1);
    dqk.pool.coins[4] = dqk.pool.coins[5] = dqk.pool.coins[6] = 1;
    cok_ecl_store(&dqk.vm, 0x20, 2);
    dq_combat_leave(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4);
    uint32_t base_a = cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE);
    uint32_t base_b = cok_field_u32(L, b->record, COK_FIELD_EXPERIENCE);
    CHECK(base_a == 1226 && base_b == 1226);

    /* The standing monster: race 7, class 2 at level 12, no coins (so the share is the same). */
    cok_character *m = dq_past_party(&dqk, 0);
    cok_field_set8(L, m->record, COK_FIELD_RACE, 7);
    cok_field_set8(L, m->record, COK_FIELD_CLASS, 2);
    cok_field_set8_at(L, m->record, COK_FIELD_CLASS_LEVEL, 2, 12);
    for (int k = 4; k < 7; ++k) cok_field_set16_at(L, m->record, COK_FIELD_COINS, k, 0);
    cok_field_set32(L, a->record, COK_FIELD_EXPERIENCE, 0);
    cok_field_set32(L, b->record, COK_FIELD_EXPERIENCE, 0);
    dqk.pool.coins[4] = dqk.pool.coins[5] = dqk.pool.coins[6] = 1;
    cok_ecl_store(&dqk.vm, 0x20, 2);
    dq_combat_leave(&dqk);
    CHECK(dqk.vm.status == COK_ECL_OK && dq_quiet.at == 4);
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == base_a);
    CHECK(cok_field_u32(L, b->record, COK_FIELD_EXPERIENCE) == base_b);
}

/* The demonstration's treasure (75cc:135c's 1385, dark_queen.c's cok_dark_queen_no_monsters_treasure):
 * the weapons lost in combat come back first (1297, the demonstration's too), var 0x2e and the
 * flags are cleared, then the mode is 6 and 11b0 removes the enemies, and nothing else: no
 * experience, no statuses (0593 is skipped), no results, no key read, no treasure_end (its
 * variables stay). The key test is not run here (the battle's turn tail has it). */
static void test_dark_queen_demo_treasure(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's demonstration treasure not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1);
    /* Two enemies, one of them down; the member dying (status 5), with experience. */
    const cok_character_layout *L = cok_rules_dark_queen.character;
    for (uint8_t active = 0; active < 2; ++active) {
        cok_character *m = dq_member(&dqk, 0, active);
        cok_field_set8(L, m->record, COK_FIELD_HOSTILE, 1);
        m->combat = calloc(1, sizeof *m->combat);
        CHECK(m->combat != NULL);
        dqk.combat.throes[1][1] = m; /* the last one also waits in a pending list no guard ran */
    }
    cok_field_set8(L, a->record, COK_FIELD_STATUS, 5);
    cok_field_set32(L, a->record, COK_FIELD_EXPERIENCE, 77);
    uint8_t sword[COK_ITEM_SIZE];
    dq_item_hex(sword, dq_sword_hex);
    cok_lost_weapon *lost = calloc(1, sizeof *lost);
    CHECK(lost != NULL);
    memcpy(lost[0].item, sword, COK_ITEM_SIZE);
    lost[0].owner = a->record;
    dqk.lost_weapons = lost;
    dqk.lost_weapon_count = 1;
    dqk.demo = true;
    dqk.vm.mode = 5;
    dqk.vm.status = COK_ECL_OK;
    dqk.vm.abort = false;
    dqk.vm.halt = false;
    dqk.vm.seed = 1;
    cok_ecl_set_var(&dqk.vm, COK_VAR_SURPRISE, 1);
    for (int k = 0; k < 4; ++k) dqk.vm.flags[k] = true;
    cok_dark_queen_end_state st = cok_dark_queen_end_state_of(&dqk);
    int32_t experience = dqk.experience;
    uint32_t seed = dqk.vm.seed;

    cok_dark_queen_no_monsters_treasure(&dqk);
    /* 1297 first: the weapon is back in the owner's items (last, as the lost list has it), the list emptied. */
    CHECK(dqk.lost_weapons == NULL && dqk.lost_weapon_count == 0);
    CHECK(a->item_count == 1 && memcmp(a->items[0], sword, COK_ITEM_SIZE) == 0);
    /* Then the rest: 1385's clears and the mode 6, with 11b0 run (the enemies removed; the status OK). */
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_SURPRISE) == 0);
    CHECK(!dqk.vm.flags[0] && !dqk.vm.flags[1] && !dqk.vm.flags[2] && !dqk.vm.flags[3]);
    CHECK(dqk.vm.status == COK_ECL_OK && !dqk.vm.abort && dqk.vm.mode == 6);
    /* 11b0: the enemies are gone, the one down counted in variable 0x15; the member is selected. */
    CHECK(dqk.party.count == 1 && dqk.party.members[0] == a && dqk.vm.character == a->record);
    CHECK(cok_ecl_load_var(&dqk.vm, 0x15) == 1);
    CHECK(dqk.combat.throes[1][1] == &cok_arena_freed); /* part 53a: the list keeps no freed record */
    CHECK(cok_field_u8(L, a->record, COK_FIELD_STATUS) == 5);
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == 77);
    /* No experience, no statuses, no DS:b7a7: the end state and the experience are as they were. */
    cok_dark_queen_end_state after = cok_dark_queen_end_state_of(&dqk);
    CHECK(after.b7a7 == st.b7a7 && after.out == st.out && dqk.experience == experience);
    CHECK(dqk.vm.seed == seed);
    dqk.demo = false;
    dqk.combat.throes[1][1] = NULL;
    cok_party_free(&dqk.party);
}

/* 75cc:1297 (dark_queen.c's spoils_weapons_back): each weapon lost in combat goes last to its
 * owner, selected for it, and the list is emptied; an owner over his load has "OverLoaded" on the
 * bar and the weapon is lost, and the run goes on. Var 0x2e is cleared after them. */
static void test_dark_queen_spoils_weapons(void)
{
    static cok_adventure dqk;
    if (!dq_open(&dqk)) {
        puts("monster: DQKAssets not found; Dark Queen's lost weapons not run");
        return;
    }
    DQK_RUN(&dqk, DQK_CLEARMONSTERS);
    cok_character *a = dq_member(&dqk, 0, 1), *b = dq_member(&dqk, 0, 1);
    uint8_t wand[COK_ITEM_SIZE], sword[COK_ITEM_SIZE], trident[COK_ITEM_SIZE];
    dq_item_hex(wand, dq_wand_hex);
    dq_item_hex(sword, dq_sword_hex);
    dq_item_hex(trident, dq_trident_hex);
    dq_hold(a, wand);

    /* Two weapons of two owners: each goes last in its owner's items, the second owner is the
     * selected member, and the list is emptied. */
    cok_lost_weapon *lost = calloc(2, sizeof *lost);
    CHECK(lost != NULL);
    memcpy(lost[0].item, sword, COK_ITEM_SIZE);
    lost[0].owner = a->record;
    memcpy(lost[1].item, trident, COK_ITEM_SIZE);
    lost[1].owner = b->record;
    dqk.lost_weapons = lost;
    dqk.lost_weapon_count = 2;
    cok_ecl_set_var(&dqk.vm, COK_VAR_SURPRISE, 1);
    dq_combat(&dqk);
    CHECK(dqk.lost_weapons == NULL && dqk.lost_weapon_count == 0);
    CHECK(a->item_count == 2 && memcmp(a->items[0], wand, COK_ITEM_SIZE) == 0);
    CHECK(memcmp(a->items[1], sword, COK_ITEM_SIZE) == 0);
    CHECK(b->item_count == 1 && memcmp(b->items[0], trident, COK_ITEM_SIZE) == 0);
    /* The run went on past 11b0, which selects the first record (75cc:1287), not the last owner. */
    CHECK(dqk.vm.character == a->record);
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_SURPRISE) == 0);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    while (b->item_count > 0) cok_character_remove_item(b, 0);

    /* The second owner is gone: the first one's weapon is back and he is the selected member, then
     * the run stops (undefined) with var 0x2e as it was. */
    lost = calloc(2, sizeof *lost);
    CHECK(lost != NULL);
    memcpy(lost[0].item, trident, COK_ITEM_SIZE);
    lost[0].owner = b->record;
    dqk.lost_weapons = lost;
    dqk.lost_weapon_count = 2;
    dqk.vm.character = a->record;
    cok_ecl_set_var(&dqk.vm, COK_VAR_SURPRISE, 1);
    dq_combat(&dqk);
    CHECK(dqk.vm.status == COK_ECL_UNDEFINED && cok_ecl_var(&dqk.vm, COK_VAR_SURPRISE) == 1);
    CHECK(dqk.vm.character == b->record && a->item_count == 0);
    CHECK(b->item_count == 1 && memcmp(b->items[0], trident, COK_ITEM_SIZE) == 0);
    free(dqk.lost_weapons);
    dqk.lost_weapons = NULL;
    dqk.lost_weapon_count = 0;
    while (b->item_count > 0) cok_character_remove_item(b, 0);

    /* An owner over his load (sixteen items): OverLoaded on the bar, the sword is lost, and the
     * trident still goes back to its owner. */
    while (a->item_count < 16) dq_hold(a, wand);
    lost = calloc(2, sizeof *lost);
    CHECK(lost != NULL);
    memcpy(lost[0].item, sword, COK_ITEM_SIZE);
    lost[0].owner = a->record;
    memcpy(lost[1].item, trident, COK_ITEM_SIZE);
    lost[1].owner = b->record;
    dqk.lost_weapons = lost;
    dqk.lost_weapon_count = 2;
    dq_quiet.log[0] = '\0';
    cok_ecl_set_var(&dqk.vm, COK_VAR_SURPRISE, 1);
    dq_combat(&dqk);
    CHECK(strstr(dq_quiet.log, "OverLoaded") != NULL);
    CHECK(dqk.lost_weapons == NULL && dqk.lost_weapon_count == 0);
    CHECK(a->item_count == 16);
    CHECK(b->item_count == 1 && memcmp(b->items[0], trident, COK_ITEM_SIZE) == 0);
    CHECK(cok_ecl_var(&dqk.vm, COK_VAR_SURPRISE) == 0);
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    while (b->item_count > 0) cok_character_remove_item(b, 0);
}

#undef DQK_CLEARMONSTERS
#undef DQK_COMBAT

int main(void)
{
    open_game();
    test_load_monster();
    test_difficulty();
    test_missing_monster();
    test_damaged_files();
    test_open_squares();
    test_movement();
    test_sprite();
    test_encounter_menu();
    test_parlay();
    test_check_party();
    test_party_strength();
    test_surprise();
    test_call();
    test_real();
    test_rob();
    test_combat();
    test_full_list();
    test_death_knights_monsters();
    test_dark_queen_monsters();
    test_dark_queen_appends();
    test_dark_queen_no_monsters();
    test_dark_queen_overland_mark();
    test_dark_queen_after_combat();
    test_dark_queen_enemies();
    test_dark_queen_results();
    test_dark_queen_rest();
    test_dark_queen_experience();
    test_dark_queen_standing_race7();
    test_dark_queen_spoils_weapons();
    test_dark_queen_demo_treasure();
    test_dark_queen_pool_and_past_party();
    test_dark_queen_treasure_menu();
    test_dark_queen_vault_bar();
    test_dark_queen_vault_exit();
    test_dark_queen_vault_money();
    test_dark_queen_vault_wrap();
    test_dark_queen_vault_items();
    test_dark_queen_vault_keys_out();
    test_dark_queen_vault_pool();
    test_dark_queen_vault_stale_count();
    test_dark_queen_vault_errors();
    test_dark_queen_vault_members();
    test_dark_queen_vault_take_refused();
    test_dark_queen_vault_save_count();
    test_dark_queen_vault_screen();
    test_dark_queen_treasure_take();
    test_dark_queen_take_items();
    test_dark_queen_stock();
    test_dark_queen_stock_exit();
    test_dark_queen_shop_menu();
    test_dark_queen_appraise();
    test_dark_queen_shop_price();
    test_dark_queen_shop_steel();
    test_dark_queen_shop_overloaded();
    test_dark_queen_shop_picture();
    test_dark_queen_treasure_share();
    test_dark_queen_treasure_share_none_counted();
    test_dark_queen_treasure_pool_and_share();
    test_dark_queen_claim_animation();
    test_dark_queen_picture_frame_kept();
    test_dark_queen_temple_member_keys();
    test_dark_queen_temple_no_animation();
    test_lay_former_paladin();
    test_lay_view();
    test_lay_temple_view();
    test_dark_queen_treasure_items();
    test_dark_queen_random_scroll();
    test_dark_queen_heal();
    test_temple_blindness();
    test_temple_disease();
    test_temple_wounds();
    test_temple_heal_formula();
    test_temple_poison();
    test_temple_raise();
    test_temple_curse();
    test_temple_restoration();
    test_temple_keys_out();
    test_temple_repair();
    test_temple_repair_order();
    test_temple_repair_stuck();
    test_temple_list_position();
    test_dark_queen_jump_table();
    test_dark_queen_ambush_gorgons();
    test_dark_queen_clear_between();
    test_dark_queen_six_loads();
    test_dark_queen_undead_clear();
    test_dark_queen_open_ground_flags();
    test_dark_queen_encounter();
    test_dark_queen_picture_flags();
    cok_adventure_close(&game);
    puts("monster tests passed");
    return 0;
}
