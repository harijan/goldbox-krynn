#define _POSIX_C_SOURCE 200809L /* mkdtemp */

#include "adventure.h"
#include "arena.h"
#include "queen_levels.h"
#include "test_temp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

/* Colour of the top-left pixel of cell x, y. */
static unsigned cell(const cok_picture *p, int x, int y)
{
    return p->pixels[(size_t)y * 8 * p->units * 4 + (size_t)x * 4] >> 4;
}

/* A game with a screen and a frame tile set whose tile t is colour t % 16,
 * without the assets cok_adventure_open loads. */
static cok_adventure *game_with_tiles(void)
{
    static cok_adventure game;
    memset(&game, 0, sizeof game);
    game.rules = game.vm.rules = &cok_rules_champions;
    game.view.shape = &cok_rules_champions.view;
    cok_effects_init(&game.effects, &cok_rules_champions, &game.vm, &game.party, &game.item_types);
    CHECK(cok_picture_create(&game.screen, 40, 200, 1, 0) == COK_PICTURE_OK);
    cok_picture *tiles = &game.view.tiles[4];
    CHECK(cok_picture_create(tiles, 1, 8, 0x28, 0) == COK_PICTURE_OK);
    for (size_t t = 0; t < 0x28; ++t)
        memset(tiles->pixels + t * tiles->frame_size, (int)(t % 16 * 0x11), tiles->frame_size);
    return &game;
}

static void free_game(cok_adventure *game)
{
    cok_party_free(&game->party);
    cok_effects_free(&game->effects);
    cok_picture_free(&game->screen);
    cok_view_free(&game->view);
}

/* Keys from a string; \x01 stands for the 0 that starts an extended key. */
typedef struct {
    const char *keys;
    size_t at, length;
    char log[4096];
    unsigned waited;      /* The last delay, in ms. */
    unsigned yellow;      /* Yellow pixels on row 24 during it. */
} script;

static int scripted(void *context)
{
    script *s = context;
    if (s->at == s->length) return -1;
    char c = s->keys[s->at++];
    return c == 1 ? 0 : (unsigned char)c;
}

/* Log lines other than the menus, as "kind: text;". */
static void log_line(cok_adventure *game, const char *kind, const char *text, void *context)
{
    (void)game;
    script *s = context;
    if (strcmp(kind, "menu") == 0 && (strcmp(text, "Exit") == 0 ||
                                      strncmp(text, "Move ", 5) == 0))
        return;
    size_t used = strlen(s->log);
    snprintf(s->log + used, sizeof s->log - used, "%s: %s;", kind, text);
}

/* A block whose vectors exit, except that the after-move vector saves
 * after_move to 0x7ec9, the location vector copies 0x7eca to 0x4c01, and
 * the camp vector saves 1 to 0x4c02. */
static void load_block(cok_adventure *game, uint8_t after_move)
{
    static const uint8_t vectors[] = {
        0, 0, /* Skipped. */
        1, 2, 0x15, 0x80, 1, 2, 0x1d, 0x80, 1, 2, 0x25, 0x80, 1, 2, 0x2c, 0x80, 1, 2, 0x14, 0x80,
        COK_ECL_EXIT,
    };
    uint8_t record[64] = {0};
    memcpy(record, vectors, sizeof vectors);
    const uint8_t code[] = {
        COK_ECL_SAVE, 0, after_move, 1, 0xc9, 0x7e, COK_ECL_EXIT, COK_ECL_EXIT,
        COK_ECL_SAVE, 1, 0xca, 0x7e, 1, 0x01, 0x4c, COK_ECL_EXIT,
        COK_ECL_SAVE, 0, 1, 1, 0x02, 0x4c, COK_ECL_EXIT,
        COK_ECL_EXIT,
    };
    memcpy(record + 2 + 0x15, code, sizeof code);
    CHECK(cok_ecl_load(&game->vm, record, sizeof record) == COK_ECL_OK);
    CHECK(cok_ecl_start(&game->vm, true) == COK_ECL_OK);
}

/* A block whose after-move vector moves the party off the map, to square
 * 16, and stops the step; the other vectors exit. */
static void load_block_off_map(cok_adventure *game)
{
    static const uint8_t record[] = {
        0, 0, /* Skipped. */
        1, 2, 0x15, 0x80, 1, 2, 0x14, 0x80, 1, 2, 0x14, 0x80, 1, 2, 0x14, 0x80, 1, 2, 0x14, 0x80,
        COK_ECL_EXIT,
        COK_ECL_SAVE, 0, 0xff, 1, 0xc9, 0x7e, COK_ECL_SAVE, 0, 16, 1, 0x4b, 0xc0, COK_ECL_EXIT,
    };
    CHECK(cok_ecl_load(&game->vm, record, sizeof record) == COK_ECL_OK);
    CHECK(cok_ecl_start(&game->vm, true) == COK_ECL_OK);
}

/* A block whose location vector sets the sky, 0x4bfd, to 8 (black), as
 * ECL2 block 48's does at 15:00 without showing the view again; the other
 * vectors exit. */
static void load_block_dusk(cok_adventure *game)
{
    static const uint8_t record[] = {
        0, 0, /* Skipped. */
        1, 2, 0x14, 0x80, 1, 2, 0x15, 0x80, 1, 2, 0x14, 0x80, 1, 2, 0x14, 0x80, 1, 2, 0x14, 0x80,
        COK_ECL_EXIT, COK_ECL_SAVE, 0, 8, 1, 0xfd, 0x4b, COK_ECL_EXIT,
    };
    CHECK(cok_ecl_load(&game->vm, record, sizeof record) == COK_ECL_OK);
    CHECK(cok_ecl_start(&game->vm, true) == COK_ECL_OK);
}

/* Play the test block from x, y facing north with keys, in a 3D area whose
 * map has walls only where the test sets them; return how it ended. */
static cok_ecl_status play_to(cok_adventure *game, script *s, const uint8_t *map, int x, int y,
                              const char *keys)
{
    s->keys = keys;
    s->at = 0;
    s->length = strlen(keys);
    s->log[0] = '\0';
    game->input_ended = false;
    game->vm.abort = false;
    game->vm.mode = game->vm.last_mode = 4;
    game->vm.mem4b00[0xe6] = 1;
    game->vm.map_x = (int8_t)x;
    game->vm.map_y = (int8_t)y;
    game->vm.direction = 0;
    game->view.wrap = true;
    CHECK(cok_view_set_map(&game->view, map, 0x402));
    return cok_adventure_play(game);
}

static void play(cok_adventure *game, script *s, const uint8_t *map, int x, int y,
                 const char *keys)
{
    CHECK(play_to(game, s, map, x, y, keys) == COK_ECL_OK);
    CHECK(game->input_ended);
}

/* The battle stack pointers (cok_adventure.battle_sp) the scripts ran
 * with: bit 0 COK_BATTLE_SP, bit 1 6 less, bit 2 8 less, bit 3 0x128 less
 * (PROGRAM 9's camp), bit 4 others. */
static unsigned battle_sps;

/* As a removal in a block's vectors leaves it (the end of combat, the
 * start menu's Remove): DS:43bf names a record freed. */
static void mark_freed(cok_adventure *game, void *context)
{
    (void)context;
    game->vm.saved_freed = true;
}

static void trace_sp(cok_adventure *game, void *context)
{
    (void)context;
    uint16_t sp = game->battle_sp;
    battle_sps |= sp == COK_BATTLE_SP                ? 1u
                  : sp == COK_BATTLE_SP - 6          ? 2u
                  : sp == COK_BATTLE_SP - 8          ? 4u
                  : sp == COK_BATTLE_SP - 0x128      ? 8u
                                                     : 16u;
}

static void test_play(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    CHECK(game.text_delay); /* DS:4b59 from startup (3e99:0560) */
    load_block(&game, 0);
    uint8_t map[0x402] = {0};
    /* Square 5, 4: a solid wall north, a locked door east. */
    map[2 + 4 * 16 + 5] = 0x11;
    map[2 + 0x300 + 4 * 16 + 5] = 0x08;

    /* Move: a step, a bump into the wall, a turn, and two tries at the
     * door: Bash fails, and Exit leaves it. The step passed a minute. */
    play(&game, &s, map, 5, 5, "m\x01H\x01H\x01M\x01H" "b\x01He");
    CHECK(strcmp(s.log, "at: 5,4,0;at: 5,4,2;menu: Bash Exit;menu: Bash Exit;") == 0);
    CHECK(game.vm.mem4b00[0xc7] == 1 && game.vm.mem4b00[0xf0] == 5 &&
          game.vm.mem4b00[0xf1] == 4);
    /* The door is offered again only after another step; until then, and
     * from the start, " Exit" alone shows no menu. */
    game.door_tries[0] = false;
    play(&game, &s, map, 5, 5, "m\x01H\x01M\x01H");
    CHECK(strcmp(s.log, "at: 5,4,0;at: 5,4,2;menu: Bash Exit;") == 0);
    game.door_tries[0] = false;
    play(&game, &s, map, 5, 4, "m\x01M\x01H\x01P\x01K");
    CHECK(strcmp(s.log, "at: 5,4,2;at: 5,4,6;at: 5,4,4;") == 0);

    /* Searching makes a step take ten minutes; off the north edge the map
     * wraps, and 0x7ed5 marks the step. */
    game.vm.mem4b00[0xc7] = game.vm.mem4b00[0xc8] = 0;
    play(&game, &s, map, 5, 0, "sm\x01H");
    CHECK(game.vm.mem7c00[0x2ca] == 1);
    CHECK(strcmp(s.log, "at: 5,15,0;") == 0);
    CHECK(game.vm.mem7c00[0x2d5] == 1 && game.vm.mem4b00[0xc7] == 0 &&
          game.vm.mem4b00[0xc8] == 1);
    /* Look runs the location vector as if searching, takes ten minutes,
     * and leaves Search as it was. */
    game.vm.mem4b00[0xc8] = 0;
    play(&game, &s, map, 5, 5, "l");
    CHECK(game.vm.mem4b00[0x101] == 1 && game.vm.mem7c00[0x2ca] == 1 &&
          game.vm.mem4b00[0xc8] == 1);
    play(&game, &s, map, 5, 5, "sl");
    CHECK(game.vm.mem4b00[0x101] == 1 && game.vm.mem7c00[0x2ca] == 0);
    play(&game, &s, map, 5, 5, "m\x01H");
    CHECK(game.vm.mem4b00[0x101] == 0);
    /* Encamp runs the camp vector, then the camp menu until Exit (see
     * test_camp.c). The vectors the loop runs run at the battle stack
     * pointer measured, the camp vector 8 bytes deeper (through 3403). */
    game.effects.rolls.saved = 1;
    game.hooks.trace = trace_sp;
    battle_sps = 0;
    play(&game, &s, map, 5, 5, "m\x01H");
    CHECK(battle_sps == 1);
    battle_sps = 0;
    play(&game, &s, map, 5, 5, "eea");
    CHECK(battle_sps == 4 && game.battle_sp == COK_BATTLE_SP);
    game.hooks.trace = NULL;
    /* The game counts as saved only in the camp it was saved in (DS:5885,
     * cleared at 2fd3:344d). */
    CHECK(game.effects.rolls.saved == 0);
    CHECK(strcmp(s.log, "print: The party makes camp...;menu: Save View Magic Rest Alter Fix Exit;"
                        "area: on;") == 0);
    game.overhead = false;
    CHECK(game.vm.mem4b00[0x102] == 1 && game.vm.mode == 4);

    /* Cast from the commands: a knight's Strength adds the low byte of
     * 5b04:1415's BP there, 0x74, so the effect's value is 0x74 + 100
     * (see test_cast.c). */
    cok_character *knight = calloc(1, sizeof *knight);
    CHECK(knight != NULL);
    memcpy(knight->record, "\x03SIR", 4);
    for (size_t i = 0; i < 6; ++i) knight->record[0x10 + 2 * i] = knight->record[0x11 + 2 * i] = 12;
    knight->record[0x10] = knight->record[0x11] = 3;
    knight->record[0x197] = knight->record[0x62] = 9;
    knight->record[0x189] = 1;
    knight->record[0x5a] = 6;
    knight->record[0x100] = 9;
    knight->record[0x1e] = 0x23;
    CHECK(cok_party_add(&game.party, &cok_rules_champions, knight));
    game.vm.mem7c00[0x33e] = 1;
    game.vm.character = knight->record;
    play(&game, &s, map, 5, 5, "c\rS");
    const cok_effect *strength = cok_character_find_effect(knight, 0x26);
    CHECK(strength != NULL && strength->value == 0xd8);
    cok_party_free(&game.party);
    game.vm.character = NULL;
    game.vm.mem7c00[0x33e] = 0;

    /* An after-move vector that sets 0x7ec9 to 0xff stops the step, and
     * 0x7ec9 is cleared. */
    load_block(&game, 0xff);
    play(&game, &s, map, 5, 5, "m\x01H");
    CHECK(strcmp(s.log, "") == 0 && game.vm.map_y == 5 && game.vm.mem7c00[0x2c9] == 0);

    /* Outside 3D areas without the overland menu (0x4cf7), and in any
     * other mode, the original's command is a byte it never set: the run
     * stops. */
    s.log[0] = '\0';
    game.vm.mode = 3;
    CHECK(cok_adventure_play(&game) == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "475c:09ec") != NULL && strstr(game.error, "0x4cf7") != NULL);
    game.vm.mode = 1;
    CHECK(cok_adventure_play(&game) == COK_ECL_UNDEFINED);
    /* A block entered after NEWECL (here ECL1's block 16, from an
     * after-move vector) runs its vectors through 3b47, 6 bytes deeper. */
    {
        static const uint8_t record[] = {
            0, 0, /* Skipped. */
            1, 2, 0x15, 0x80, 1, 2, 0x14, 0x80, 1, 2, 0x14, 0x80, 1, 2, 0x14, 0x80, 1, 2, 0x14,
            0x80, COK_ECL_EXIT, COK_ECL_NEWECL, 0, 16, COK_ECL_EXIT,
        };
        CHECK(cok_ecl_load(&game.vm, record, sizeof record) == COK_ECL_OK);
        CHECK(cok_ecl_start(&game.vm, true) == COK_ECL_OK);
        game.vm.file = 1;
        game.hooks.trace = trace_sp;
        battle_sps = 0;
        play_to(&game, &s, map, 5, 5, "m\x01H");
        CHECK(game.vm.block == 16 && battle_sps == 3 && game.battle_sp == COK_BATTLE_SP);
        game.hooks.trace = NULL;
    }
    cok_adventure_close(&game);
}

/* A delay: how long, and the yellow pixels on row 24 meanwhile. */
static void delayed(cok_adventure *game, unsigned ms, void *context)
{
    script *s = context;
    s->waited = ms;
    s->yellow = 0;
    for (int x = 0; x < 320; ++x)
        for (int y = 24 * 8; y < 200; ++y) {
            uint8_t byte = game->screen.pixels[(size_t)y * 160 + (size_t)x / 2];
            if ((x % 2 == 0 ? byte >> 4 : byte & 15) == 14) ++s->yellow;
        }
}

static unsigned pixel_at(const cok_picture *p, int x, int y)
{
    uint8_t byte = p->pixels[(size_t)y * p->units * 4 + (size_t)x / 2];
    return x % 2 == 0 ? byte >> 4 : byte & 15u;
}

/* In the frame's tiles, the overhead map's party facing north has black at
 * pixel 4, 0 of its cell and facing east at 0, 2; a square is dark grey
 * there, light grey along a side with a wall. */
static bool arrow(const cok_picture *p, int x, int y, unsigned dir)
{
    return dir == 0 ? pixel_at(p, x * 8 + 4, y * 8) == 0 && pixel_at(p, x * 8, y * 8 + 2) == 8
                    : pixel_at(p, x * 8 + 4, y * 8) == 8 && pixel_at(p, x * 8, y * 8 + 2) == 0;
}

static void test_area(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .delay = delayed, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    load_block(&game, 0);
    uint8_t map[0x402] = {0};
    /* Square 5, 4 has a wall north. */
    map[2 + 4 * 16 + 5] = 0x10;

    /* Area turns the overhead map on in the view's place, the window from
     * square 0, 0 and the party at cell 8, 8; the status line is not
     * redrawn, so it keeps the time it showed. */
    game.vm.mode = 4;
    game.vm.map_x = game.vm.map_y = 5;
    cok_adventure_status(&game);
    uint8_t status[8 * 160];
    memcpy(status, game.screen.pixels + 15 * 8 * 160, sizeof status);
    game.vm.mem4b00[0xc8] = 3;
    play(&game, &s, map, 5, 5, "a");
    game.vm.mem4b00[0xc8] = 0;
    CHECK(strcmp(s.log, "area: on;") == 0 && game.overhead);
    CHECK(arrow(&game.screen, 8, 8, 0) && pixel_at(&game.screen, 8 * 8, 7 * 8) == 7 &&
          pixel_at(&game.screen, 8 * 8, 7 * 8 + 1) == 8 && pixel_at(&game.screen, 24, 24) == 8);
    CHECK(memcmp(status, game.screen.pixels + 15 * 8 * 160, sizeof status) == 0);
    /* It stays on through steps and turns. */
    play(&game, &s, map, 5, 5, "m\x01H\x01M");
    CHECK(strcmp(s.log, "at: 5,4,0;at: 5,4,2;") == 0);
    CHECK(arrow(&game.screen, 8, 7, 2) && !arrow(&game.screen, 8, 8, 0));
    /* Area again shows the view: the sky (0x4bfd 0, black) at cell 3, 3. */
    play(&game, &s, map, 5, 5, "a");
    CHECK(strcmp(s.log, "area: off;") == 0 && !game.overhead);
    CHECK(pixel_at(&game.screen, 24, 24) == 0);

    /* Where the area hides the square (0x4bfb), Area says "Not Here" in
     * yellow on row 24 for speed * 100 ms, then clears the row. */
    game.vm.mem4b00[0xfb] = 1;
    play(&game, &s, map, 5, 5, "a");
    CHECK(strcmp(s.log, "print: Not Here;") == 0 && !game.overhead);
    CHECK(s.waited == game.speed * 100u && s.yellow > 0);
    delayed(&game, 0, &s);
    CHECK(s.yellow == 0 && pixel_at(&game.screen, 24, 24) == 0);
    /* Started with Helm, it goes on there all the same, and a turn keeps it,
     * but the next step's view (6945:00ba) turns it off. */
    game.helm = true;
    play(&game, &s, map, 5, 5, "am\x01M");
    CHECK(strcmp(s.log, "area: on;at: 5,5,2;") == 0 && arrow(&game.screen, 8, 8, 2));
    play(&game, &s, map, 5, 5, "m\x01H");
    CHECK(strcmp(s.log, "at: 5,4,0;area: off;") == 0 && !game.overhead);
    CHECK(pixel_at(&game.screen, 24, 24) == 0);
    /* Without Helm, a map turned on before the square was hidden stays on:
     * Area says "Not Here" and a turn keeps it. */
    game.vm.mem4b00[0xfb] = 0;
    play(&game, &s, map, 5, 5, "a");
    game.helm = false;
    game.vm.mem4b00[0xfb] = 1;
    play(&game, &s, map, 5, 5, "am\x01M");
    CHECK(strcmp(s.log, "print: Not Here;at: 5,5,2;") == 0 && game.overhead);
    CHECK(arrow(&game.screen, 8, 8, 2));
    game.vm.mem4b00[0xfb] = 0;

    /* The first sprite of an encounter turns it off (3775:0575) and shows
     * the view again; a map already off draws nothing. */
    cok_adventure_overhead_off(&game);
    CHECK(strcmp(s.log, "print: Not Here;at: 5,5,2;area: off;") == 0 && !game.overhead);
    CHECK(pixel_at(&game.screen, 24, 24) == 0);
    cok_picture_fill(&game.screen, 3, 24, 11, 88, 5);
    cok_adventure_overhead_off(&game);
    CHECK(pixel_at(&game.screen, 24, 24) == 5);
    /* Outside 3D areas, with DS:713a set, the big picture's frame shows. */
    game.overhead = true;
    game.vm.mem4b00[0xe6] = 0;
    cok_adventure_overhead_off(&game);
    CHECK(!game.overhead && pixel_at(&game.screen, 24, 24) != 5 && !game.redraw);
    game.vm.mem4b00[0xe6] = 1;

    /* A turn and Area keep the sky the step's view picked (DS:6d80), with
     * the sun of a sky of colour 11 (at cell 10, 5 facing east at 3:00),
     * though the location vector then set 0x4bfd to 8, black. */
    game.overhead = false;
    load_block_dusk(&game);
    game.vm.mem4b00[0xc9] = 3;
    game.vm.mem4b00[0xfd] = 11;
    play(&game, &s, map, 5, 5, "m\x01H\x01M");
    CHECK(strcmp(s.log, "at: 5,4,0;at: 5,4,2;") == 0 && game.vm.mem4b00[0xfd] == 8);
    CHECK(game.sky == 11 && pixel_at(&game.screen, 24, 24) == 11);
    unsigned sun = 0;
    for (int y = 40; y < 48; ++y)
        for (int x = 80; x < 88; ++x) sun += pixel_at(&game.screen, x, y) != 11;
    CHECK(sun > 0);
    /* The step's view picks the sky with the map on too. */
    game.vm.mem4b00[0xfd] = 8;
    cok_adventure_view(&game);
    CHECK(game.sky == 0);
    game.vm.mem4b00[0xfd] = 11;
    play(&game, &s, map, 5, 5, "am\x01He" "a");
    CHECK(strcmp(s.log, "area: on;at: 5,4,0;area: off;") == 0 && game.vm.mem4b00[0xfd] == 8);
    CHECK(game.sky == 11 && pixel_at(&game.screen, 24, 24) == 11);
    /* The next view takes the new sky. */
    game.vm.mem4b00[0xfd] = 8;
    cok_adventure_view(&game);
    CHECK(game.sky == 0 && pixel_at(&game.screen, 24, 24) == 0);
    game.vm.mem4b00[0xc9] = 0;
    game.vm.mem4b00[0xfd] = 0;
    load_block(&game, 0);

    /* For a square off the map, the original draws the party outside the
     * map's window; the run stops, there at a turn, or after a step that
     * the after-move vector stopped. */
    game.overhead = true;
    game.vm.map_x = 16;
    cok_adventure_view(&game);
    CHECK(game.vm.status == COK_ECL_UNDEFINED && game.vm.abort &&
          strstr(game.error, "69ea:000f") != NULL);
    CHECK(play_to(&game, &s, map, 16, 5, "m\x01M\x01H") == COK_ECL_UNDEFINED && s.at == 3);
    load_block_off_map(&game);
    CHECK(play_to(&game, &s, map, 5, 5, "m\x01Hm") == COK_ECL_UNDEFINED && s.at == 3);
    CHECK(game.vm.map_x == 16 && game.vm.map_y == 5);
    /* A later play starts with no failure left over: on the overland map
     * it waits for a command. */
    game.vm.abort = false;
    game.vm.mode = 3;
    game.vm.mem4b00[0x1f7] = 1;
    s.at = s.length = 0;
    CHECK(cok_adventure_play(&game) == COK_ECL_OK && game.input_ended);
    cok_adventure_close(&game);
}

static void test_clock(void)
{
    cok_adventure *game = game_with_tiles();
    uint16_t *clock = &game->vm.mem4b00[0xc6];
    cok_adventure_pass_time(game, 1, 3);
    CHECK(clock[1] == 3 && clock[0] == 0 && clock[2] == 0);
    /* 23:59 and a minute is a new day; each moon counts the day. */
    clock[1] = 9;
    clock[2] = 5;
    clock[3] = 23;
    cok_adventure_pass_time(game, 1, 1);
    CHECK(clock[1] == 0 && clock[2] == 0 && clock[3] == 0 && clock[4] == 1);
    const uint16_t *moons = &game->vm.mem4b00[0x1f9];
    CHECK(moons[0] == 0 && moons[1] == 0 && moons[2] == 0);
    CHECK(moons[3] == 1 && moons[4] == 1 && moons[5] == 1);
    CHECK(cell(&game->screen, 19, 0) == 0);
    /* The second moon changes phase after a day, and is redrawn with tile
     * 0x14 + 6 + its phase. */
    cok_adventure_pass_time(game, 3, 24);
    CHECK(clock[3] == 0 && clock[4] == 2);
    CHECK(moons[1] == 1 && moons[4] == 0 && moons[3] == 2);
    CHECK(cell(&game->screen, 19, 0) == (0x14 + 6 + 1) % 16);
    CHECK(cell(&game->screen, 8, 0) == 0);
    /* Phases run 0-3. */
    game->vm.mem4b00[0x1fb] = 3;
    game->vm.mem4b00[0x1fe] = 6;
    cok_adventure_pass_time(game, 4, 0);
    CHECK(moons[2] == 3);
    cok_adventure_pass_time(game, 3, 24);
    CHECK(moons[2] == 0 && moons[5] == 0 && cell(&game->screen, 30, 0) == (0x14 + 14) % 16);
    /* Each step carries once: a unit far over its limit stays over it. */
    clock[0] = 25;
    cok_adventure_pass_time(game, 0, 1);
    CHECK(clock[0] == 16 && clock[1] == 1);
    /* A full last unit stays full. */
    clock[5] = 11;
    clock[6] = 255;
    CHECK(cok_adventure_pass_time(game, 5, 1));
    CHECK(clock[5] == 0 && clock[6] == 256);
    /* With 256 years, each unit that passes ages the party a year (+0x60);
     * the year before did not. */
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL && cok_party_add(&game->party, &cok_rules_champions, c));
    c->record[0x60] = 0xff;
    CHECK(cok_adventure_pass_time(game, 1, 2) && c->record[0x60] == 1 && c->record[0x61] == 1);
    clock[6] = 0;
    /* The party's spell effects lose the time that passes, and end. */
    cok_effect *e = cok_character_add_effect(c, 0x13, 15, 0, false);
    CHECK(e != NULL && cok_adventure_pass_time(game, 1, 5) && e->duration == 10);
    CHECK(cok_adventure_pass_time(game, 2, 1) && c->effects == NULL);
    /* One whose end the original mishandles (0x1a writes through the
     * combat record of one with none) stops the game. */
    CHECK(cok_character_add_effect(c, 0x1a, 1, 0xff, true) != NULL);
    CHECK(!cok_adventure_pass_time(game, 1, 1) && game->vm.status == COK_ECL_EFFECT_FAILED);
    CHECK(strstr(game->error, "3f44:09e8") != NULL && game->vm.abort);
    free_game(game);
}

/* A character who can act, with hit points hp, AC 5 and a level in
 * class. */
static cok_character *member(const char *name, uint8_t hp, size_t class)
{
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    c->record[0] = (uint8_t)strlen(name);
    memcpy(c->record + 1, name, strlen(name));
    c->record[0x197] = c->record[0x62] = hp;
    c->record[0x18d] = 55;
    c->record[0x189] = 1;
    c->record[0xf9 + class] = 1;
    return c;
}

/* Run code from 0x8000 with keys, as a vector runs, keeping the selection
 * for EXIT to restore. */
static cok_ecl_status run_code(cok_adventure *game, script *s, const uint8_t *code, size_t size,
                               const char *keys)
{
    s->keys = keys;
    s->at = 0;
    s->length = strlen(keys);
    s->log[0] = '\0';
    game->input_ended = false;
    game->vm.abort = false;
    memset(game->vm.code, 0, sizeof game->vm.code);
    memcpy(game->vm.code, code, size);
    game->vm.saved_character = game->vm.character;
    return cok_ecl_run(&game->vm, COK_ECL_BASE);
}

/* A seed whose second Random number makes a d20 of roll. */
static uint32_t second_d20(unsigned roll)
{
    for (uint32_t seed = 1;; ++seed) {
        uint32_t t = seed;
        cok_tp_random(&t, 20);
        if (cok_tp_random(&t, 20) + 1u == roll) return seed;
    }
}

static uint32_t experience(const uint8_t *c)
{
    return (uint32_t)c[0x116] | (uint32_t)c[0x117] << 8 | (uint32_t)c[0x118] << 16 | (uint32_t)c[0x119] << 24;
}

/* The colour of a cell's set pixels, or 0 if none are set. */
static unsigned ink(const cok_picture *p, int x, int y)
{
    for (size_t i = 0; i < 8 * 4; ++i) {
        uint8_t pair = p->pixels[((size_t)y * 8 + i / 4) * p->units * 4 + (size_t)x * 4 + i % 4];
        if (pair >> 4) return pair >> 4;
        if (pair & 15) return pair & 15;
    }
    return 0;
}

static void test_party(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    cok_ecl *vm = &game.vm;
    vm->mode = vm->last_mode = 4;
    vm->mem4b00[0xe6] = 1;
    cok_character *a = member("AL", 20, 2), *b = member("BO", 20, 5), *c = member("CY", 20, 6);
    b->record[0xf9] = 3; /* two classes */
    c->record[0x189] = 0;
    CHECK(cok_party_add(&game.party, &cok_rules_champions, a) && cok_party_add(&game.party,
                                                                               &cok_rules_champions, b) &&
          cok_party_add(&game.party, &cok_rules_champions, c));
    vm->mem7c00[0x33e] = 3;
    vm->character = a->record;

    /* LOAD CHARACTER selects by position until EXIT; past the end the
     * selection stays and 0x7d00 reads 0. */
    const uint8_t load[] = {
        COK_ECL_LOAD_CHARACTER, 0, 1,
        COK_ECL_SAVE, 1, 0xb1, 0x7e, 2, 0x00, 0x4c,
        COK_ECL_LOAD_CHARACTER, 0, 7,
        COK_ECL_SAVE, 1, 0x00, 0x7d, 2, 0x01, 0x4c,
        COK_ECL_SAVE, 1, 0xb4, 0x7e, 2, 0x02, 0x4c,
        COK_ECL_EXIT,
    };
    vm->mem4b00[0x101] = 9;
    CHECK(run_code(&game, &s, load, sizeof load, "") == COK_ECL_OK);
    CHECK(vm->mem4b00[0x100] == 1 && vm->mem4b00[0x101] == 0 && vm->mem4b00[0x102] == 1);
    CHECK(vm->character == a->record);

    /* ADD EP: the selected character's points are shared among its
     * classes; for the party, only members who can act gain them. */
    const uint8_t add[] = {
        COK_ECL_LOAD_CHARACTER, 0, 1,
        COK_ECL_ADD_EP, 0, 0, 2, 0xb8, 0x0b,
        COK_ECL_ADD_EP, 0, 1, 2, 0xe8, 0x03,
        COK_ECL_EXIT,
    };
    CHECK(run_code(&game, &s, add, sizeof add, "") == COK_ECL_OK);
    CHECK(experience(a->record) == 1000 && experience(b->record) == 1500 + 500 &&
          experience(c->record) == 0);
    CHECK(strcmp(s.log, "print: Congratulations BO gains experience!;"
                        "print: Congratulations the party gains experience!;") == 0);
    /* The experience is a double word: the points carry into its top byte. */
    const uint8_t carry[] = {COK_ECL_LOAD_CHARACTER, 0, 0, COK_ECL_ADD_EP, 0, 0, 2, 0x00, 0x01,
                             COK_ECL_EXIT};
    a->record[0x116] = 0;
    a->record[0x117] = a->record[0x118] = 0xff;
    CHECK(run_code(&game, &s, carry, sizeof carry, "") == COK_ECL_OK);
    CHECK(experience(a->record) == 0x01000000);
    /* A character with no class divides by zero. */
    a->record[0xfb] = 0;
    const uint8_t none[] = {COK_ECL_ADD_EP, 0, 0, 0, 10, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, none, sizeof none, "") == COK_ECL_DIVIDE_BY_ZERO);
    a->record[0xfb] = 1;
    /* So does one that cannot act: the division comes first (2fd3:378a). */
    c->record[0xff] = 0;
    const uint8_t all[] = {COK_ECL_ADD_EP, 0, 1, 0, 10, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, all, sizeof all, "") == COK_ECL_DIVIDE_BY_ZERO);
    c->record[0xff] = 1;

    /* WHO: down twice wraps to the first, up to the last; S picks. The
     * picked character stays selected, drawn white in the list. */
    const uint8_t who[] = {COK_ECL_WHO, 0x80, 0, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, who, sizeof who, "\x01P\x01P\x01P\x01H\x01Hs") == COK_ECL_OK);
    CHECK(vm->character == b->record);
    CHECK(strcmp(s.log, "menu: Select;menu: Select;menu: Select;menu: Select;menu: Select;"
                        "menu: Select;who: BO;") == 0);
    CHECK(ink(&game.screen, 0x11, 5) == 15 && ink(&game.screen, 0x11, 4) == 0x0b &&
          ink(&game.screen, 0x11, 6) == 0x0c);
    /* Escape does not leave it. */
    CHECK(run_code(&game, &s, who, sizeof who, "\x1b\x01Hs") == COK_ECL_OK);
    CHECK(vm->character == a->record);

    /* A saving throw against DAMAGE runs the character's effects: 0x63
     * makes throws of type 0 (fifth operand 0x81: the selected character,
     * throw 1 - 1). A d20 of 1 fails before them, so the seed gives 10,
     * after the roll for a target. */
    a->record[0xd0] = 20;
    cok_effect *immune = cok_character_add_effect(a, 0x63, 0, 0xff, false);
    CHECK(immune != NULL);
    const uint8_t save[] = {COK_ECL_DAMAGE, 0, 0x80, 0, 0, 0, 0, 0, 4, 0, 0x81, COK_ECL_EXIT};
    vm->seed = second_d20(10);
    CHECK(run_code(&game, &s, save, sizeof save, "\r") == COK_ECL_OK && a->record[0x197] == 20);
    CHECK(game.effects.rolls.save_roll == 100 && game.effects.rolls.save_type == 0);
    /* An effect that is not ported stops the run: constitution 2 makes
     * 0x5e add an uninitialized local. */
    CHECK(cok_effects_remove(&game.effects, a, immune, 0x63));
    CHECK(cok_character_add_effect(a, 0x5e, 0, 0xff, false) != NULL);
    a->record[0x19] = 2;
    vm->seed = second_d20(10);
    CHECK(run_code(&game, &s, save, sizeof save, "\r") == COK_ECL_EFFECT_FAILED);
    CHECK(strstr(s.log, "error: effect 0x5e (3f44:32a8)") != NULL && a->record[0x197] == 20);
    CHECK(cok_effects_remove(&game.effects, a, NULL, 0x5e));
    a->record[0xd0] = 0;
    vm->abort = false;

    /* DAMAGE without dice: to the whole party with no save, then to the
     * selected character with throw type 0, which is no save. The list
     * shows the hit points. */
    const uint8_t hurt[] = {
        COK_ECL_DAMAGE, 0, 0xe0, 0, 0, 0, 0, 0, 5, 0, 0,
        COK_ECL_DAMAGE, 0, 0x80, 0, 0, 0, 0, 0, 3, 0, 0x80,
        COK_ECL_EXIT,
    };
    CHECK(run_code(&game, &s, hurt, sizeof hurt, "\r\r") == COK_ECL_OK);
    CHECK(a->record[0x197] == 12 && b->record[0x197] == 15 && c->record[0x197] == 15);
    CHECK(strcmp(s.log, "print:   AL is hit FOR 5 points of Damage.;"
                        "print:   BO is hit FOR 5 points of Damage.;"
                        "print:   CY is hit FOR 5 points of Damage.;"
                        "print:   AL is hit FOR 3 points of Damage.;") == 0);
    CHECK(ink(&game.screen, 0x25, 4) == 0x0e && s.at == 2);
    /* Whether the party lives goes by who can act (+0x189), not by the
     * status: with none able to act it is killed, every status still 0. */
    a->record[0x189] = b->record[0x189] = 0;
    const uint8_t graze[] = {COK_ECL_DAMAGE, 0, 0xe0, 0, 0, 0, 0, 0, 1, 0, 0, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, graze, sizeof graze, "\r\r") == COK_ECL_OK);
    CHECK(game.party_killed && vm->abort && a->record[0x188] == 0 && c->record[0x188] == 0);
    a->record[0x189] = b->record[0x189] = 1;
    game.party_killed = vm->abort = false;
    /* The dead take no more; when no member can act, the party is killed
     * and the run ends. */
    const uint8_t kill[] = {COK_ECL_DAMAGE, 0, 0xe0, 0, 0, 0, 0, 0, 40, 0, 0,
                            COK_ECL_DAMAGE, 0, 0xe0, 0, 0, 0, 0, 0, 40, 0, 0, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, kill, sizeof kill, "\r\r") == COK_ECL_OK);
    CHECK(game.party_killed && vm->abort && vm->ip == 0x800b);
    CHECK(a->record[0x188] == 6 && a->record[0x197] == 0 && a->record[0x189] == 0);
    CHECK(strstr(s.log, "AL dies.") != NULL);
    CHECK(strstr(s.log, "print: The entire party is killed!;") != NULL);

    cok_adventure_close(&game);
}

static void test_doors(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    load_block(&game, 0);
    uint8_t map[0x402] = {0};
    /* Square 5, 4: a locked door east. */
    map[2 + 4 * 16 + 5] = 0x01;
    map[2 + 0x300 + 4 * 16 + 5] = 0x08;
    cok_character *strong = member("STRONG", 10, 2), *thief = member("THIEF", 10, 6);
    strong->record[0x11] = 25;
    thief->record[0xdc] = 100;
    thief->record[0x20] = 0x1f; /* Knock memorized */
    CHECK(cok_party_add(&game.party, &cok_rules_champions, strong) && cok_party_add(&game.party,
                                                                                    &cok_rules_champions, thief));
    game.vm.character = strong->record;

    /* A strength of 25 bashes the door open, on both of its sides. */
    play(&game, &s, map, 5, 5, "m\x01H\x01M\x01H" "b");
    CHECK(strcmp(s.log, "at: 5,4,0;at: 5,4,2;menu: Bash Pick Knock Exit;at: 6,4,2;") == 0);
    CHECK(game.view.map[0x300 + 4 * 16 + 5] == 0x04 && game.view.map[0x300 + 4 * 16 + 6] == 0x40);
    /* A thief with 100% picks it. */
    strong->record[0x11] = 3;
    play(&game, &s, map, 5, 5, "m\x01H\x01M\x01H" "p");
    CHECK(strcmp(s.log, "at: 5,4,0;at: 5,4,2;menu: Bash Pick Knock Exit;at: 6,4,2;") == 0);
    /* Knock takes the party through once and is marked to be memorized
     * again (as shipped: forgotten); the door stays locked. */
    play(&game, &s, map, 5, 5, "m\x01H\x01M\x01H" "k");
    CHECK(strcmp(s.log, "at: 5,4,0;at: 5,4,2;menu: Bash Pick Knock Exit;at: 6,4,2;") == 0);
    CHECK(thief->record[0x20] == 0x9f && game.view.map[0x300 + 4 * 16 + 5] == 0x08);
    play(&game, &s, map, 5, 5, "m\x01H\x01M\x01H" "\x1b"); /* used: not offered */
    CHECK(strstr(s.log, "menu: Bash Pick Exit;") != NULL);
    thief->record[0x20] = 0x1f;
    game.effects.original_bugs = true;
    play(&game, &s, map, 5, 5, "m\x01H\x01M\x01H" "k");
    CHECK(thief->record[0x20] == 0);
    game.effects.original_bugs = false;
    /* A door that cannot be picked does not offer Pick again after it is
     * chosen. */
    map[2 + 0x300 + 4 * 16 + 5] = 0x0c;
    play(&game, &s, map, 5, 5, "m\x01H\x01M\x01H" "p\x01H");
    CHECK(strcmp(s.log, "at: 5,4,0;at: 5,4,2;menu: Bash Pick Exit;menu: Bash Exit;") == 0);
    /* A human who was a thief (+0x107) and may use it, now a fighter of 5
     * past the level it changed at (+0xd7 3), is offered Pick; at +0xd7 5
     * it may not, and is not. */
    map[2 + 0x300 + 4 * 16 + 5] = 0x08;
    thief->record[0xff] = 0;
    thief->record[0x107] = 3;
    thief->record[0xfb] = 5;
    thief->record[0x5a] = 6;
    thief->record[0xd7] = 3;
    play(&game, &s, map, 5, 5, "m\x01H\x01M\x01H" "p");
    CHECK(strcmp(s.log, "at: 5,4,0;at: 5,4,2;menu: Bash Pick Exit;at: 6,4,2;") == 0);
    thief->record[0xd7] = 5;
    play(&game, &s, map, 5, 5, "m\x01H\x01M\x01H" "e");
    CHECK(strncmp(s.log, "at: 5,4,0;at: 5,4,2;menu: Bash Exit;", 36) == 0);
    cok_adventure_close(&game);
}

/* Whether cell x, y has a pixel that is not colour 0. */
static bool inked(const cok_picture *p, int x, int y)
{
    for (int row = 0; row < 8; ++row)
        for (int b = 0; b < 4; ++b)
            if (p->pixels[((size_t)y * 8 + (size_t)row) * p->units * 4 + (size_t)x * 4 +
                          (size_t)b] != 0)
                return true;
    return false;
}

static void write_file(const char *path, const uint8_t *data, size_t size)
{
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    CHECK(fwrite(data, 1, size, f) == size);
    fclose(f);
}

/* Loading a saved game recomputes each character's derived fields from its
 * items (6346:0d20, 66c2:0433), so the party list shows the armour class
 * the items give, not the one saved, and DAMAGE's attacks roll against it.
 * An NPC is recomputed again as it joins (4b6d:1989). */
static void test_load_stats(void)
{
    char dir[512];
    CHECK(test_temp_dir(dir, sizeof dir, "cok_adventure") != NULL);
    char path[600];
    static uint8_t save[COK_SAVED_GAME_SIZE];
    save[0x1414] = 1;
    memcpy(save + 0x1415, "\x03" "NPC", 4);
    snprintf(path, sizeof path, "%s/SAVGAMC.DAT", dir);
    write_file(path, save, sizeof save);
    uint8_t record[COK_CHARACTER_SIZE] = {3, 'N', 'P', 'C'};
    record[0xe7] = 0x80;
    record[0x113] = 50;   /* AC 10 */
    record[0x18d] = 50;   /* saved as AC 10 */
    record[0x17] = 15;    /* dexterity: 1 better */
    record[0x11] = 12;
    record[0x197] = record[0x62] = 9;
    record[0x189] = 1;
    snprintf(path, sizeof path, "%s/NPC.SAV", dir);
    write_file(path, record, sizeof record);
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x2e] = 0x24; /* armour of 0x80 + 57 */
    item[0x34] = 1;
    item[0x37] = 200;
    snprintf(path, sizeof path, "%s/NPC.STF", dir);
    write_file(path, item, sizeof item);

    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    snprintf(path, sizeof path, "%s/SAVGAMC.DAT", dir);
    CHECK(cok_adventure_load_party(&game, path));
    CHECK(game.party.count == 1);
    const uint8_t *c = game.party.members[0]->record;
    CHECK(c[0x18d] == 58 && c[0x18e] == 55 && c[0x198] == 9);
    CHECK(game.party.members[0]->slots[2] == 1);
    /* The party list shows AC 2 in column 34; the saved 10 would also
     * fill column 33. */
    game.vm.mode = game.vm.last_mode = 4;
    game.vm.mem4b00[0xe6] = 1;
    cok_adventure_party(&game);
    CHECK(inked(&game.screen, 0x22, 4) && !inked(&game.screen, 0x21, 4));
    /* Slow Poison's 0x0f, ending, puts itself back and takes a hit point
     * "from Magic"; the party list is drawn again (6346:07ba) with the
     * hit points left. */
    cok_character *npc = game.party.members[0];
    npc->record[0x197] = 5;
    cok_adventure_party(&game);
    size_t rows = (size_t)game.screen.units * 4 * 8 * 16;
    uint8_t *before = malloc(rows), *after = malloc(rows);
    CHECK(before != NULL && after != NULL);
    memcpy(before, game.screen.pixels, rows);
    CHECK(cok_character_add_effect(npc, 0x0f, 1, 0, true) != NULL);
    CHECK(cok_adventure_pass_time(&game, 1, 1) && npc->record[0x197] == 4);
    CHECK(npc->effects != NULL && npc->effects->id == 0x0f && npc->effects->duration == 10);
    memcpy(after, game.screen.pixels, rows);
    CHECK(memcmp(before, after, rows) != 0);
    cok_adventure_party(&game);
    CHECK(memcmp(after, game.screen.pixels, rows) == 0);
    free(before);
    free(after);
    cok_adventure_close(&game);

    /* A readied item of a type past ITEMS's buffer stops the load. */
    item[0x2e] = 0x90;
    snprintf(path, sizeof path, "%s/NPC.STF", dir);
    write_file(path, item, sizeof item);
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    snprintf(path, sizeof path, "%s/SAVGAMC.DAT", dir);
    CHECK(!cok_adventure_load_party(&game, path));
    CHECK(strstr(game.error, "NPC.SAV") != NULL && strstr(game.error, "item type 144") != NULL);
    cok_adventure_close(&game);

    /* A level 1 mage with a readied item of power 1 that mages cannot use
     * (type 0x44, knights only): loading doubles its first level spells,
     * then unreadies the item. Joining as an NPC recomputes the levels
     * without the item, as 4b6d:1989 does; a PC keeps the doubled spells. */
    memset(save + 0x1415, 0, 41);
    save[0x1414] = 2;
    memcpy(save + 0x1415, "\x03" "WIZ", 4);
    memcpy(save + 0x1415 + 41, "\x05" "WIZPC", 6);
    snprintf(path, sizeof path, "%s/SAVGAMD.DAT", dir);
    write_file(path, save, sizeof save);
    memset(record, 0, sizeof record);
    memcpy(record, "\x03" "WIZ", 4);
    record[0xfe] = 1;
    record[0xe7] = 0x80;
    record[0x197] = record[0x62] = 4;
    record[0x189] = 1;
    snprintf(path, sizeof path, "%s/WIZ.SAV", dir);
    write_file(path, record, sizeof record);
    record[0xe7] = 0;
    snprintf(path, sizeof path, "%s/WIZPC.SAV", dir);
    write_file(path, record, sizeof record);
    item[0x2e] = 0x44;
    item[0x3e] = 0x81;
    snprintf(path, sizeof path, "%s/WIZ.STF", dir);
    write_file(path, item, sizeof item);
    snprintf(path, sizeof path, "%s/WIZPC.STF", dir);
    write_file(path, item, sizeof item);
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    snprintf(path, sizeof path, "%s/SAVGAMD.DAT", dir);
    CHECK(cok_adventure_load_party(&game, path));
    CHECK(game.party.count == 2);
    CHECK(game.party.members[0]->record[0x12b] == 1 && game.party.members[0]->items[0][0x34] == 0);
    CHECK(game.party.members[1]->record[0x12b] == 2 && game.party.members[1]->items[0][0x34] == 0);
    cok_adventure_close(&game);

    const char *files[] = {"SAVGAMC.DAT", "NPC.SAV", "NPC.STF", "SAVGAMD.DAT",
                           "WIZ.SAV", "WIZ.STF", "WIZPC.SAV", "WIZPC.STF"};
    for (size_t i = 0; i < sizeof files / sizeof *files; ++i) {
        snprintf(path, sizeof path, "%s/%s", dir, files[i]);
        CHECK(remove(path) == 0);
    }
    CHECK(rmdir(dir) == 0);
}

/* A block for the overland map whose after-move vector saves after_move
 * to 0x7ec9, whose location vector copies 0x7ec9 to 0x4c01, and whose camp
 * vector saves 1 to 0x4c02; then from 0x8030 a script that runs PROGRAM
 * program, saves 1 to 0x4c03 and the selected character's position
 * (0x7eb1) to 0x4c04, and exits. */
static void load_overland_block(cok_adventure *game, uint8_t after_move, uint8_t program)
{
    static const uint8_t vectors[] = {
        0, 0, /* Skipped. */
        1, 2, 0x15, 0x80, 1, 2, 0x1d, 0x80, 1, 2, 0x25, 0x80, 1, 2, 0x2c, 0x80, 1, 2, 0x14, 0x80,
        COK_ECL_EXIT,
    };
    uint8_t record[0x50] = {0};
    memcpy(record, vectors, sizeof vectors);
    const uint8_t code[] = {
        COK_ECL_SAVE, 0, after_move, 1, 0xc9, 0x7e, COK_ECL_EXIT, COK_ECL_EXIT,
        COK_ECL_SAVE, 1, 0xc9, 0x7e, 1, 0x01, 0x4c, COK_ECL_EXIT,
        COK_ECL_SAVE, 0, 1, 1, 0x02, 0x4c, COK_ECL_EXIT,
        COK_ECL_EXIT,
    };
    memcpy(record + 2 + 0x15, code, sizeof code);
    const uint8_t program_code[] = {
        COK_ECL_PROGRAM, 0, program, COK_ECL_SAVE, 0, 1, 1, 0x03, 0x4c,
        COK_ECL_SAVE, 1, 0xb1, 0x7e, 1, 0x04, 0x4c, COK_ECL_EXIT,
    };
    memcpy(record + 2 + 0x30, program_code, sizeof program_code);
    CHECK(cok_ecl_load(&game->vm, record, sizeof record) == COK_ECL_OK);
    CHECK(cok_ecl_start(&game->vm, true) == COK_ECL_OK);
}

/* Travel from x, y on the overland map facing dir with keys. */
static cok_ecl_status travel_to(cok_adventure *game, script *s, uint16_t x, uint16_t y,
                                uint8_t dir, const char *keys)
{
    s->keys = keys;
    s->at = 0;
    s->length = strlen(keys);
    s->log[0] = '\0';
    game->input_ended = false;
    game->vm.abort = false;
    game->vm.mode = game->vm.last_mode = 3;
    game->vm.mem4b00[0xe6] = 0;
    game->vm.mem4b00[0x1f7] = 1;
    game->vm.mem4b00[0xc3] = x;
    game->vm.mem4b00[0xc4] = y;
    game->vm.direction = dir;
    return cok_adventure_play(game);
}

static void travel(cok_adventure *game, script *s, uint16_t x, uint16_t y, uint8_t dir,
                   const char *keys)
{
    CHECK(travel_to(game, s, x, y, dir, keys) == COK_ECL_OK);
    CHECK(game->input_ended);
}

/* Whether cell x, y shows the overland cursor: white around a black ring
 * around yellow. */
static bool cursor_at(const cok_picture *p, int x, int y)
{
    return pixel_at(p, x * 8, y * 8) == 15 && pixel_at(p, x * 8 + 7, y * 8 + 7) == 15 &&
           pixel_at(p, x * 8 + 1, y * 8 + 1) == 0 && pixel_at(p, x * 8 + 3, y * 8 + 4) == 14;
}

/* Whether every pixel of cell x, y is colour. */
static bool cell_is(const cok_picture *p, int x, int y, unsigned colour)
{
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col)
            if (pixel_at(p, x * 8 + col, y * 8 + row) != colour) return false;
    return true;
}

static unsigned unported_count;

static void count_unported(cok_adventure *game, void *context)
{
    (void)game;
    (void)context;
    ++unported_count;
}

static void test_overland(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .unported = count_unported, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    uint16_t *mem = game.vm.mem4b00;
    load_overland_block(&game, 0, 0);
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 5);

    /* Before the party was ever marked, the cell put back where it stood is
     * the one saved at startup, zeroed (DS:6162): black. */
    travel(&game, &s, 2, 3, 2, "m\x01M");
    CHECK(strcmp(s.log, "overland: 3,3,2;") == 0);
    CHECK(cell_is(&game.screen, 3, 4, 0) && cursor_at(&game.screen, 4, 4));
    /* A step keeps the place it left in 0x4bf0 and 0x4bf1 and passes twelve
     * hours (57e4:0549, unit 3); the location vector runs after it. */
    CHECK(mem[0xf0] == 2 && mem[0xf1] == 3 && mem[0xc9] == 12 && mem[0xca] == 0);
    CHECK(mem[0x101] == 0);
    /* The menu stays on Exit, Move mode kept, until Exit; another step is
     * another half day. */
    travel(&game, &s, 3, 3, 2, "m\x01Me" "m\x01P");
    CHECK(strcmp(s.log, "overland: 4,3,2;overland: 4,4,4;") == 0);
    CHECK(mem[0xc9] == 12 && mem[0xca] == 1 && cell_is(&game.screen, 4, 4, 5));
    CHECK(cell_is(&game.screen, 5, 4, 5) && cursor_at(&game.screen, 5, 5) &&
          cell_is(&game.screen, 3, 4, 0));

    /* The arrows and keypad keys face the eight ways, and any other special
     * key steps the way the party faces. */
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 5);
    cok_adventure_mark(&game);
    travel(&game, &s, 10, 7, 0, "m89632147" "5\x01S");
    CHECK(strcmp(s.log, "overland: 10,6,0;overland: 11,5,1;overland: 12,5,2;overland: 13,6,3;"
                        "overland: 13,7,4;overland: 12,8,5;overland: 11,8,6;overland: 10,7,7;"
                        "overland: 9,6,7;overland: 8,5,7;") == 0);
    CHECK(cursor_at(&game.screen, 9, 6) && cell_is(&game.screen, 11, 8, 5));
    /* The way stays within 0-37 across and 0-14 down. */
    travel(&game, &s, 37, 14, 0, "m3\x01M");
    CHECK(strcmp(s.log, "overland: 37,14,3;overland: 37,14,2;") == 0);
    travel(&game, &s, 0, 0, 0, "m7");
    CHECK(strcmp(s.log, "overland: 0,0,7;") == 0);
    /* The step is added to the low byte of each word: 0x4002 is 2, and so
     * is the cell it marks, as the column is a word times four. 0xffff is
     * -1, marked in column 0, and a step west from it stops at 0. */
    cok_adventure_mark(&game);
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 5);
    mem[0xc3] = 0x4002;
    mem[0xc4] = 3;
    cok_adventure_mark(&game);
    CHECK(cursor_at(&game.screen, 3, 4));
    travel(&game, &s, 0x4002, 3, 0, "m\x01M");
    CHECK(strcmp(s.log, "overland: 3,3,2;") == 0 && mem[0xc3] == 3 && cell_is(&game.screen, 3, 4, 5));
    mem[0xc3] = 0xffff;
    cok_adventure_mark(&game);
    CHECK(cursor_at(&game.screen, 0, 4) && game.vm.status == COK_ECL_OK);
    travel(&game, &s, 0xffff, 3, 0, "m\x01K");
    CHECK(strcmp(s.log, "overland: 0,3,6;") == 0 && cursor_at(&game.screen, 1, 4));

    /* Facing 8 does not move; past 8 the step is read from the bytes after
     * the tables, the combat terrain table from DS:1ee4: 9 takes -1 and
     * terrain 1's cost, 0xff; 40 terrain 6's blocking height, 2, and
     * terrain 8's tile, 7. */
    const uint8_t facings[3] = {8, 9, 40};
    const uint16_t to[3][2] = {{5, 5}, {4, 4}, {7, 12}};
    for (size_t i = 0; i < 3; ++i) {
        mem[0xc3] = mem[0xc4] = 5;
        game.vm.direction = facings[i];
        cok_adventure_travel(&game);
        CHECK(game.vm.status == COK_ECL_OK && mem[0xc3] == to[i][0] && mem[0xc4] == to[i][1]);
    }
    /* 249 reads past DS:1ed6 + 0xff: terrain 58's tile (DS:1fcf) and
     * terrain 61's cost (DS:1fd8), 4. */
    mem[0xc3] = mem[0xc4] = 5;
    game.vm.direction = 249;
    cok_adventure_travel(&game);
    int sx = 5 + (int8_t)cok_combat_terrain(&cok_rules_champions, 58).tile,
        sy = 5 + (int8_t)cok_combat_terrain(&cok_rules_champions, 61).cost;
    CHECK(cok_combat_terrain(&cok_rules_champions, 61).cost == 4);
    CHECK(mem[0xc3] == (uint16_t)(sx < 0 ? 0 : sx > 37 ? 37 : sx) &&
          mem[0xc4] == (uint16_t)(sy < 0 ? 0 : sy > 14 ? 14 : sy));

    /* The cell put back is the one saved at the last mark, wherever the
     * party is now: a script that moves it leaves the old mark behind. */
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 5);
    cok_picture_fill(&game.screen, 3, 4 * 8, 1, 8, 9);
    mem[0xc3] = 2;
    mem[0xc4] = 3;
    cok_adventure_mark(&game);
    travel(&game, &s, 5, 3, 2, "m\x01M");
    CHECK(cursor_at(&game.screen, 3, 4) && cell_is(&game.screen, 6, 4, 9) &&
          cursor_at(&game.screen, 7, 4));
    /* A cell off the screen, which the original reads and writes outside
     * its rows, stops the run: here the mark at column 40, and the cell put
     * back at row 25 before the step. The last cell on the screen is
     * 39, 24. */
    mem[0xc3] = 38;
    mem[0xc4] = 23;
    cok_adventure_mark(&game);
    CHECK(game.vm.status == COK_ECL_OK && cursor_at(&game.screen, 39, 24));
    mem[0xc3] = 39;
    cok_adventure_mark(&game);
    CHECK(game.vm.status == COK_ECL_UNDEFINED && strstr(game.error, "4877:0005") != NULL);
    game.vm.status = COK_ECL_OK;
    /* The column is a word: 0xff is 0x400 bytes across, off the screen. */
    mem[0xc3] = 0xff;
    mem[0xc4] = 3;
    cok_adventure_mark(&game);
    CHECK(game.vm.status == COK_ECL_UNDEFINED);
    game.vm.status = COK_ECL_OK;
    uint16_t hours = mem[0xc9];
    CHECK(travel_to(&game, &s, 3, 24, 0, "m\x01H") == COK_ECL_UNDEFINED);
    CHECK(strncmp(s.log, "error: ", 7) == 0 && mem[0xc4] == 24 && mem[0xc9] == hours);

    /* An after-move vector that sets 0x7ec9 to 0xff stops the step; there
     * 0x7ec9 stays set through the location vector, and 0x4bf0 and 0x4bf1
     * hold the party's square in the 3D map, as the loop set them. */
    load_overland_block(&game, 0xff, 0);
    game.vm.map_x = 7;
    game.vm.map_y = 9;
    travel(&game, &s, 4, 4, 2, "m\x01M");
    CHECK(strcmp(s.log, "") == 0 && mem[0xc3] == 4 && mem[0x101] == 0xff);
    CHECK(mem[0xf0] == 7 && mem[0xf1] == 9);
    load_overland_block(&game, 0, 0);

    /* Encamp camps; so does Ctrl-F8 in Move mode, whose scan code 0x65 is
     * 'e', the way unchanged and no step taken. Then the overland map is shown
     * and the party marked. Special keys in the commands pick no one. */
    cok_character *a = member("ANN", 5, 2), *b = member("BOB", 5, 2);
    CHECK(cok_party_add(&game.party, &cok_rules_champions, a) && cok_party_add(&game.party,
                                                                               &cok_rules_champions, b));
    game.vm.character = a->record;
    game.vm.mem7c00[0x33e] = 2;
    mem[0x102] = 0;
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 5);
    travel(&game, &s, 6, 6, 2, "\x01P" "e" "e");
    CHECK(game.vm.character == a->record);
    CHECK(strcmp(s.log, "print: The party makes camp...;menu: Save View Magic Rest Alter Fix Exit;")
          == 0);
    CHECK(mem[0x102] == 1 && cursor_at(&game.screen, 7, 7) && game.vm.mode == 3);
    /* Encamp selects the first item for the camp menu, where Enter then
     * picks Save. */
    game.selected = 3;
    travel(&game, &s, 6, 6, 2, "e\r");
    CHECK(strstr(s.log, "menu: A B C D E F G H I J;") != NULL);
    mem[0x102] = 0;
    travel(&game, &s, 6, 6, 2, "m\x01" "ee");
    CHECK(strcmp(s.log, "print: The party makes camp...;menu: Save View Magic Rest Alter Fix Exit;")
          == 0);
    CHECK(mem[0x102] == 1 && mem[0xc3] == 6 && game.vm.direction == 2);

    /* In a 3D area the camp marks no one. */
    uint8_t map[0x402] = {0};
    load_block(&game, 0);
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 5);
    mem[0xc3] = mem[0xc4] = 1;
    play(&game, &s, map, 5, 5, "ee");
    CHECK(mem[0x102] == 1 && !cursor_at(&game.screen, 2, 2));
    game.vm.mem4b00[0xe6] = 0;
    game.vm.mode = 3;
    mem[0xc4] = 6;
    load_overland_block(&game, 0, 0);

    /* PICTURE 0x79, the overland map, marks the party on it and does not
     * count as a big picture shown (DS:4b4e); any other big picture does. */
    const uint8_t picture[] = {COK_ECL_PICTURE, 0, 0x79, COK_ECL_EXIT};
    mem[0xc3] = 2;
    CHECK(run_code(&game, &s, picture, sizeof picture, "") == COK_ECL_OK);
    CHECK(game.big_id == 0x79 && game.big.pixels != NULL && cursor_at(&game.screen, 3, 7));
    CHECK(!game.big_shown && !cursor_at(&game.screen, 7, 7));
    const uint8_t caravan[] = {COK_ECL_PICTURE, 0, 0x72, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, caravan, sizeof caravan, "") == COK_ECL_OK);
    CHECK(game.big_shown && !cursor_at(&game.screen, 3, 7));
    game.big_shown = false;

    /* PROGRAM 9 camps in the middle of a script, then exits unless 0x4c38
     * is set; PROGRAM 0, the training hall, is not ported; others do
     * nothing. Each first restores the selection LOAD CHARACTER changed. */
    load_overland_block(&game, 0, 9);
    mem[0x102] = mem[0x103] = 0;
    s.keys = "e";
    s.at = 0;
    s.length = 1;
    game.vm.mode = 3;
    game.vm.character = b->record;
    game.vm.saved_character = a->record;
    game.vm.restore_character = true;
    game.moving = false;
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 5);
    /* The camp vector runs 0x128 bytes deeper than the script (bit 3), as
     * the emulator measured 2fd3:3add's SP from PROGRAM 9 (3473 -> 3403). */
    game.hooks.trace = trace_sp;
    battle_sps = 0;
    CHECK(cok_ecl_run(&game.vm, 0x8030) == COK_ECL_OK);
    CHECK(battle_sps == 9 && game.battle_sp == COK_BATTLE_SP);
    game.hooks.trace = NULL;
    CHECK(mem[0x102] == 1 && mem[0x103] == 0 && game.vm.character == a->record);
    CHECK(!game.moving && cursor_at(&game.screen, 3, 7));
    mem[0x102] = 0;
    mem[0x138] = 1;
    s.at = 0;
    game.moving = true;
    CHECK(cok_ecl_run(&game.vm, 0x8030) == COK_ECL_OK);
    CHECK(mem[0x102] == 1 && mem[0x103] == 1 && game.moving);
    mem[0x138] = 0;
    /* PROGRAM 0 opens the start menu, with the mode 0 meanwhile; Begin
     * Adventuring, the eighth item with a character selected and no hall,
     * goes back to the script, the mode restored and var 0x7ea8 cleared. */
    load_overland_block(&game, 0, 0);
    mem[0x103] = 0;
    unported_count = 0;
    game.vm.mem7c00[0x2a8] = 0;
    s.keys = "\x01P\x01P\x01P\x01P\x01P\x01P\x01PS";
    s.at = 0;
    s.length = strlen(s.keys);
    s.log[0] = '\0';
    CHECK(cok_ecl_run(&game.vm, 0x8030) == COK_ECL_OK && unported_count == 0 && mem[0x103] == 1);
    CHECK(strstr(s.log, "choice: Begin Adventuring;") != NULL && game.vm.mode == 3);
    CHECK(game.vm.mem7c00[0x2a8] == 0 && s.at == s.length);
    /* In a 3D area the screen is not redrawn after it: Begin's frame
     * stays, with no status line. */
    mem[0xe6] = 1;
    game.vm.mode = 4;
    s.at = 0;
    CHECK(cok_ecl_run(&game.vm, 0x8030) == COK_ECL_OK && game.vm.mode == 4);
    CHECK(cell_is(&game.screen, 17, 15, 0) && cell_is(&game.screen, 20, 15, 0));
    mem[0xe6] = 0;
    game.vm.mode = 3;
    /* In the demonstration CLEAR BOX leaves out the small picture. */
    const uint8_t clear[] = {COK_ECL_CLEAR_BOX, COK_ECL_EXIT};
    cok_adventure_load_picture(&game, 0x3b);
    game.demo = true;
    CHECK(run_code(&game, &s, clear, sizeof clear, "") == COK_ECL_OK);
    CHECK(cell_is(&game.screen, 6, 6, 0) && cell_is(&game.screen, 10, 10, 0));
    game.demo = false;
    CHECK(run_code(&game, &s, clear, sizeof clear, "") == COK_ECL_OK);
    CHECK(!cell_is(&game.screen, 6, 6, 0) || !cell_is(&game.screen, 10, 10, 0));
    load_overland_block(&game, 0, 3);
    mem[0x103] = 0;
    game.vm.character = b->record;
    game.vm.restore_character = true;
    CHECK(cok_ecl_run(&game.vm, 0x8030) == COK_ECL_OK && unported_count == 0 && mem[0x103] == 1);
    CHECK(game.vm.character == a->record && mem[0x104] == 0);
    /* Where DS:43bf names a record removed since, PROGRAM's restore
     * selects it freed (nobody, until its bytes are read). */
    game.vm.character = b->record;
    game.vm.saved_character = NULL;
    game.vm.saved_freed = true;
    game.vm.restore_character = true;
    CHECK(cok_ecl_run(&game.vm, 0x8030) == COK_ECL_OK && cok_ecl_selection_freed(&game.vm));
    /* The start menu counts it as selected (DS:6096 not nil): Begin is
     * the eighth item, as above. */
    load_overland_block(&game, 0, 0);
    s.keys = "\x01P\x01P\x01P\x01P\x01P\x01P\x01PS";
    s.at = 0;
    s.length = strlen(s.keys);
    s.log[0] = '\0';
    CHECK(cok_ecl_run(&game.vm, 0x8030) == COK_ECL_OK);
    CHECK(strstr(s.log, "choice: Begin Adventuring;") != NULL && s.at == s.length);
    game.vm.saved_freed = game.vm.selection_freed = false;
    cok_adventure_close(&game);

    /* DESTROY ITEMS 63, which block 16's location vector runs on entering
     * it and after every step, takes the tomb's Long Sword +5 (type 63) from
     * every record, unreadied first, a cursed one after "It's Cursed", and
     * recomputes the stats; other items and the selection stay. */
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    cok_character *f = member("FIG", 9, 2), *g = member("GIL", 9, 2);
    for (size_t i = 0; i < 6; ++i)
        f->record[0x10 + 2 * i] = f->record[0x11 + 2 * i] = g->record[0x10 + 2 * i] =
            g->record[0x11 + 2 * i] = 12;
    uint8_t sword[COK_ITEM_SIZE] = {0}, other[COK_ITEM_SIZE] = {0};
    sword[0x2e] = 63;
    sword[0x34] = 1;
    sword[0x37] = 60;
    other[0x2e] = 0x12;
    other[0x37] = 60;
    CHECK(cok_character_insert_item(f, 0, sword) && cok_character_insert_item(f, 1, other) &&
          cok_character_insert_item(f, 2, sword));
    /* One with a power: its effect (0x13) goes from its owner, selected for
     * it, not from the character selected before. */
    uint8_t charm[COK_ITEM_SIZE];
    memcpy(charm, sword, sizeof charm);
    charm[0x3d] = 0x13;
    charm[0x3e] = 0x80;
    CHECK(cok_character_insert_item(f, 3, charm) &&
          cok_character_add_effect(f, 0x13, 0, 0xff, false) != NULL);
    sword[0x36] = 1;
    CHECK(cok_character_insert_item(g, 0, sword));
    CHECK(cok_party_add(&game.party, &cok_rules_champions, f) && cok_party_add(&game.party,
                                                                               &cok_rules_champions, g));
    CHECK(cok_character_add_effect(g, 0x13, 0, 0xff, false) != NULL);
    game.vm.mem7c00[0x33e] = 2;
    game.vm.character = f->record;
    game.vm.mem4b00[0xf2] = 0x11;
    game.vm.mem4b00[0xc3] = 1;
    game.vm.mem4b00[0xc4] = 3;
    game.vm.mem4b00[0x12d] = 1;
    s.keys = "n";
    s.at = 0;
    s.length = 1;
    s.log[0] = '\0';
    unported_count = 0;
    /* eclplay's block: its vectors at the depth of a vector 2fd3:3c28 runs
     * itself, as the first command's are. */
    game.hooks.trace = trace_sp;
    battle_sps = 0;
    CHECK(cok_adventure_enter_block(&game, 16) == COK_ECL_OK);
    CHECK(battle_sps == 1);
    game.hooks.trace = NULL;
    CHECK(f->item_count == 1 && f->items[0][0x2e] == 0x12 && g->item_count == 0);
    CHECK(f->record[0x142] == 1 && f->record[0x17d] == 60 && game.vm.character == f->record);
    CHECK(cok_character_find_effect(f, 0x13) == NULL && cok_character_find_effect(g, 0x13) != NULL);
    CHECK(strstr(s.log, "print: It's Cursed;") != NULL && unported_count == 0);
    /* After a step on the map. */
    sword[0x36] = 0;
    CHECK(cok_character_insert_item(g, 0, sword));
    s.keys = "m\x01M";
    s.at = 0;
    s.length = 3;
    CHECK(cok_adventure_play(&game) == COK_ECL_OK && game.vm.mem4b00[0xc3] == 2);
    CHECK(g->item_count == 0 && f->item_count == 1);
    /* The opcode alone: the effect of a power goes from the item's owner,
     * selected for it, and the selection is restored after, though the
     * last owner (here GIL) was selected last. */
    CHECK(cok_character_insert_item(f, 0, charm) && cok_character_insert_item(g, 0, sword));
    CHECK(cok_character_add_effect(f, 0x13, 0, 0xff, false) != NULL);
    const uint8_t destroy[] = {COK_ECL_DESTROY_ITEMS, 0, 63, COK_ECL_EXIT};
    game.vm.character = g->record;
    CHECK(run_code(&game, &s, destroy, sizeof destroy, "") == COK_ECL_OK);
    CHECK(cok_character_find_effect(f, 0x13) == NULL && cok_character_find_effect(g, 0x13) != NULL);
    CHECK(f->item_count == 1 && g->item_count == 0);
    CHECK(cok_character_insert_item(g, 0, sword));
    game.vm.character = f->record;
    CHECK(run_code(&game, &s, destroy, sizeof destroy, "") == COK_ECL_OK);
    CHECK(game.vm.character == f->record && g->item_count == 0);
    cok_adventure_close(&game);

    /* A saved game outside 3D areas loads the overland map, not drawn. */
    char dir[512];
    CHECK(test_temp_dir(dir, sizeof dir, "cok_overland") != NULL);
    char path[600];
    static uint8_t save[COK_SAVED_GAME_SIZE];
    save[1 + 0x400 * 2 + 0x312 * 2] = 1; /* 0x7f12, the ECL file */
    snprintf(path, sizeof path, "%s/SAVGAMA.DAT", dir);
    write_file(path, save, sizeof save);
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    CHECK(cok_adventure_restore(&game, path));
    CHECK(game.big_id == 0x79 && game.big.pixels != NULL && cell_is(&game.screen, 3, 3, 0));
    cok_adventure_close(&game);
    save[1 + 0xe6 * 2] = 1; /* 0x4be6 */
    write_file(path, save, sizeof save);
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    CHECK(cok_adventure_restore(&game, path) && game.big_id == COK_ADVENTURE_NO_PICTURE);
    cok_adventure_close(&game);
    CHECK(remove(path) == 0 && rmdir(dir) == 0);
}

/* The battle stack pointer each block's scripts last ran with. */
static uint16_t block_sp[256];

/* DS:8856 as block 0x24's load vector starts. */
static int pending_at_0x24;

static void trace_block_sp(cok_adventure *game, void *context)
{
    (void)context;
    block_sp[game->vm.block] = game->battle_sp;
    if (game->vm.block == 0x24 && pending_at_0x24 < 0) pending_at_0x24 = game->frame_pending;
}

/* A saved game's word for var at, in 0x4b00-0x4eff or 0x7c00-0x7fff. */
static void save_var(uint8_t *save, uint16_t at, uint16_t value)
{
    size_t i = at >= 0x7c00 ? 1 + 0x800 + 2 * (size_t)(at - 0x7c00) : 1 + 2 * (size_t)(at - 0x4b00);
    save[i] = (uint8_t)value;
    save[i + 1] = (uint8_t)(value >> 8);
}

/* Resuming a saved game (2fd3:3c28) runs only its block's load vector
 * before the first command (475c:09ec): no location vector, so no question
 * asked again, no step counted and no roll; the last mode (DS:4b4a) stays
 * the one loaded. The after-move and location vectors wait for a command
 * that returns to the loop: a step, not Encamp. eclplay's block
 * (cok_adventure_enter_block) runs them at once, as 3b47 does. */
static void test_resume(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .unported = count_unported, .context = &s};
    uint16_t *mem = game.vm.mem4b00;
    char dir[512];
    CHECK(test_temp_dir(dir, sizeof dir, "cok_resume") != NULL);
    char path[600];
    snprintf(path, sizeof path, "%s/SAVGAMA.DAT", dir);
    /* ECL1 block 16, the overland map at 2,2, the caravan met, the step
     * counter one short of a roll; saved in camp (mode 2, last mode 4). */
    static uint8_t save[COK_SAVED_GAME_SIZE];
    save[0] = 1;
    save_var(save, 0x7f12, 1);
    save_var(save, 0x4bf2, 16);
    save_var(save, 0x4bc3, 2);
    save_var(save, 0x4bc4, 2);
    save_var(save, 0x4c2d, 1);
    save_var(save, 0x4c06, 9);
    save[0x1406] = 4;
    save[0x1407] = 2;
    write_file(path, save, sizeof save);
    uint32_t rolled = 10;
    cok_tp_random(&rolled, 99);
    for (int first = 0; first < 3; ++first) {
        CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
        CHECK(cok_adventure_restore(&game, path));
        game.vm.seed = 10;
        s.keys = "";
        s.at = s.length = 0;
        s.log[0] = '\0';
        if (first < 2) {
            game.vm.reload = true; /* 3c28 clears DS:43b9 first. */
            CHECK(cok_adventure_enter(&game, 16) == COK_ECL_OK);
            CHECK(game.vm.seed == 10 && mem[0x106] == 9 && s.log[0] == '\0');
            CHECK(game.vm.mode == 3 && game.vm.last_mode == 2 && mem[0x1f7] == 1);
            /* Encamp: the camp vector, then the camp menu; Exit. */
            s.keys = first == 0 ? "m6" : "EE";
            s.length = 2;
            CHECK(cok_adventure_play(&game) == COK_ECL_OK && game.input_ended);
            if (first == 0)
                CHECK(game.vm.seed == rolled && mem[0x106] == 10 && mem[0xc3] == 3);
            else
                CHECK(game.vm.seed == 10 && mem[0x106] == 9 && mem[0xc3] == 2);
            CHECK(game.vm.last_mode == 2);
        } else {
            CHECK(cok_adventure_enter_block(&game, 16) == COK_ECL_OK);
            CHECK(game.vm.seed == rolled && mem[0x106] == 10 && game.vm.last_mode == 3);
        }
        cok_adventure_close(&game);
    }
    /* On Throtl's square the location vector asks whether to enter. */
    save_var(save, 0x4bc4, 1);
    write_file(path, save, sizeof save);
    for (int block = 0; block < 2; ++block) {
        CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
        CHECK(cok_adventure_restore(&game, path));
        s.keys = "";
        s.at = s.length = 0;
        s.log[0] = '\0';
        game.input_ended = false;
        if (block == 0)
            CHECK(cok_adventure_enter(&game, 16) == COK_ECL_OK && !game.input_ended);
        else
            cok_adventure_enter_block(&game, 16);
        CHECK((strstr(s.log, "print: YOU ARE NEAR ;") != NULL) == (block == 1));
        cok_adventure_close(&game);
    }
    /* Where the selection kept as the vectors began names a record removed
     * in them, their end restores it freed (2fd3:3b47): nobody selected,
     * the freed record's. */
    save_var(save, 0x4bc4, 2);
    write_file(path, save, sizeof save);
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    CHECK(cok_adventure_restore(&game, path));
    game.vm.seed = 10;
    s.keys = "nnnn";
    s.at = 0;
    s.length = 4;
    s.log[0] = '\0';
    game.hooks.trace = mark_freed;
    CHECK(cok_adventure_enter_block(&game, 16) == COK_ECL_OK);
    CHECK(cok_ecl_selection_freed(&game.vm));
    game.hooks.trace = NULL;
    cok_adventure_close(&game);
    CHECK(remove(path) == 0 && rmdir(dir) == 0);

    /* A new game: Solace's block (0x24) runs at 3c28's depth, its NEWECL
     * enters block 16 through 3b47, 6 below. */
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    s.keys = "\r\r";
    s.at = 0;
    s.length = 2;
    s.log[0] = '\0';
    memset(block_sp, 0, sizeof block_sp);
    pending_at_0x24 = -1;
    game.hooks.trace = trace_block_sp;
    cok_adventure_enter(&game, 0x24);
    game.hooks.trace = NULL;
    CHECK(block_sp[0x24] == COK_BATTLE_SP && block_sp[16] == COK_BATTLE_SP - 6);
    /* 0x4bf2 0: DS:8856 clear (3c28); block 16 entered by 3b47, on the
     * overland map, which keeps the mode as the last. */
    CHECK(pending_at_0x24 == 0);
    CHECK(game.vm.mode == 3 && game.vm.last_mode == 3);
    CHECK(strstr(s.log, "print: AT THE INN OF THE LAST HOME IN SOLACE, A BRAVE ;") != NULL);
    cok_adventure_close(&game);
}

/* Whether a cell holds any pixel of colour. */
static bool cell_has(const cok_picture *p, int x, int y, unsigned colour)
{
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col)
            if (pixel_at(p, x * 8 + col, y * 8 + row) == colour) return true;
    return false;
}

static bool flags_are(const cok_ecl *vm, const char *want)
{
    for (size_t i = 0; i < 6; ++i)
        if (vm->flags[i] != (want[i] == '1')) return false;
    return true;
}

static void test_opcodes(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .delay = delayed, .unported = count_unported,
                                 .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    cok_ecl *vm = &game.vm;
    uint16_t *mem = vm->mem4b00;
    cok_character *a = member("ALDA", 9, 0), *b = member("BRAM", 9, 2), *c = member("CERA", 9, 3);
    CHECK(cok_party_add(&game.party, &cok_rules_champions, a) && cok_party_add(&game.party,
                                                                               &cok_rules_champions, b) &&
          cok_party_add(&game.party, &cok_rules_champions, c));
    vm->mem7c00[0x33e] = 3;

    /* FIND ITEM type: = if any record in the list has an item of that type
     * (+0x2e), else <>; every other flag false, whatever it was. */
    uint8_t sword[COK_ITEM_SIZE] = {0};
    sword[0x2e] = 63;
    CHECK(cok_character_insert_item(c, 0, sword));
    const uint8_t find[] = {COK_ECL_COMPARE, 0, 1, 0, 2, COK_ECL_FIND_ITEM, 0, 63, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, find, sizeof find, "") == COK_ECL_OK && flags_are(vm, "100000"));
    const uint8_t miss[] = {COK_ECL_COMPARE, 0, 1, 0, 2, COK_ECL_FIND_ITEM, 0, 62, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, miss, sizeof miss, "") == COK_ECL_OK && flags_are(vm, "010000"));

    /* FIND SPECIAL id: the selected character's effects (6346:2447); with
     * none selected the original reads through NULL. */
    CHECK(cok_character_add_effect(b, 0x13, 0, 0xff, false) != NULL);
    const uint8_t special[] = {COK_ECL_COMPARE, 0, 2, 0, 1, COK_ECL_FIND_SPECIAL, 0, 0x13,
                               COK_ECL_EXIT};
    vm->character = b->record;
    CHECK(run_code(&game, &s, special, sizeof special, "") == COK_ECL_OK && flags_are(vm, "100000"));
    vm->character = a->record;
    CHECK(run_code(&game, &s, special, sizeof special, "") == COK_ECL_OK && flags_are(vm, "010000"));
    vm->character = NULL;
    CHECK(run_code(&game, &s, special, sizeof special, "") == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "6346:2447") != NULL);

    /* SPELL spell where who: the first record holding spell among its 58
     * spell bytes gives the byte's index and its position; else 0xff and
     * the last record's position. ECL1 block 32 then forgets the spell. */
    b->record[0x1e + 0x39] = 22;
    c->record[0x1e + 2] = 22;
    const uint8_t spell[] = {COK_ECL_SPELL, 0, 22, 2, 0x79, 0x7f, 2, 0x7b, 0x7f, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, spell, sizeof spell, "") == COK_ECL_OK);
    CHECK(vm->mem7c00[0x379] == 0x39 && vm->mem7c00[0x37b] == 1);
    const uint8_t none[] = {COK_ECL_SPELL, 0, 23, 2, 0x79, 0x7f, 2, 0x7b, 0x7f, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, none, sizeof none, "") == COK_ECL_OK);
    CHECK(vm->mem7c00[0x379] == 0xff && vm->mem7c00[0x37b] == 2);
    /* To one variable, the position is stored last. */
    const uint8_t both[] = {COK_ECL_SPELL, 0, 22, 2, 0x79, 0x7f, 2, 0x79, 0x7f, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, both, sizeof both, "") == COK_ECL_OK && vm->mem7c00[0x379] == 1);
    b->record[0x1e + 0x39] = 0;

    /* ECL CLOCK count unit passes the time: count first. */
    memset(mem + 0xc6, 0, 7 * sizeof *mem);
    const uint8_t clock[] = {COK_ECL_ECL_CLOCK, 0, 12, 0, 3, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, clock, sizeof clock, "") == COK_ECL_OK);
    CHECK(mem[0xc9] == 12 && mem[0xc7] == 0 && mem[0xca] == 0);

    /* CALL [b203] plays sound 11 if 0x3de holds 10, else sound 10. */
    const uint8_t sound[] = {COK_ECL_SAVE, 0, 10, 2, 0xde, 0x03, COK_ECL_CALL, 2, 0x03, 0xb2,
                             COK_ECL_SAVE, 0, 8, 2, 0xde, 0x03, COK_ECL_CALL, 2, 0x03, 0xb2,
                             COK_ECL_EXIT};
    CHECK(run_code(&game, &s, sound, sizeof sound, "") == COK_ECL_OK);
    CHECK(strcmp(s.log, "sound: 11;sound: 10;") == 0);

    /* CALL [c01e] steps forward, wrapping within 0-15, and marks the view
     * as changed; a facing that is not a side does not move, and the wall
     * ahead is then 0x40, from the stack (69ea:06a2). */
    static uint8_t map[0x402];
    map[2 + 15 * 16 + 5] = 0x30;  /* the north side of 5, 15: wall type 3 */
    map[2 + 0x200 + 15 * 16 + 5] = 0x81;
    CHECK(cok_view_set_map(&game.view, map, sizeof map));
    game.view.wrap = true;
    const uint8_t step[] = {COK_ECL_CALL, 2, 0x1e, 0xc0, COK_ECL_EXIT};
    vm->map_x = 5;
    vm->map_y = 0;
    vm->direction = 0;
    vm->view_changed = false;
    CHECK(run_code(&game, &s, step, sizeof step, "") == COK_ECL_OK);
    CHECK(vm->map_x == 5 && vm->map_y == 15 && vm->ahead == 3 && vm->square == 0x81);
    CHECK(vm->view_changed);
    CHECK(run_code(&game, &s, step, sizeof step, "") == COK_ECL_OK && vm->map_y == 14);
    vm->map_y = 1;
    CHECK(run_code(&game, &s, step, sizeof step, "") == COK_ECL_OK && vm->map_y == 0);
    vm->map_x = 20;
    vm->direction = 2;
    CHECK(run_code(&game, &s, step, sizeof step, "") == COK_ECL_OK && vm->map_x == 0);
    vm->map_x = -3;
    vm->direction = 6;
    CHECK(run_code(&game, &s, step, sizeof step, "") == COK_ECL_OK && vm->map_x == 15);
    vm->map_y = 15;
    vm->direction = 4;
    CHECK(run_code(&game, &s, step, sizeof step, "") == COK_ECL_OK && vm->map_y == 0);
    vm->map_x = vm->map_y = 5;
    vm->direction = 3;
    CHECK(run_code(&game, &s, step, sizeof step, "") == COK_ECL_OK);
    CHECK(vm->map_x == 5 && vm->map_y == 5 && vm->ahead == 0x40);
    /* Off the map with no squares there, 0 first. */
    game.view.wrap = false;
    vm->map_x = 20;
    CHECK(run_code(&game, &s, step, sizeof step, "") == COK_ECL_OK && vm->ahead == 0);
    game.view.wrap = true;
    /* On a map of its own size (Dark Queen's: dqk 6c70:1186), at its own
     * edges: 5 across, 3 down. */
    uint8_t geo[8 + 4 * 15] = {3, 5, 1, 0xff, 0xff, 0, 0, 0};
    CHECK(cok_view_set_geo(&game.view, geo, sizeof geo));
    static const struct { int x, y; uint8_t dir; int to_x, to_y; } edges[] = {
        {2, 0, 0, 2, 2}, {2, 1, 0, 2, 0}, {2, 2, 4, 2, 0}, {2, 1, 4, 2, 2},
        {4, 1, 2, 0, 1}, {3, 1, 2, 4, 1}, {0, 1, 6, 4, 1}, {1, 1, 6, 0, 1},
    };
    for (size_t i = 0; i < sizeof edges / sizeof *edges; ++i) {
        vm->map_x = (int8_t)edges[i].x;
        vm->map_y = (int8_t)edges[i].y;
        vm->direction = edges[i].dir;
        CHECK(run_code(&game, &s, step, sizeof step, "") == COK_ECL_OK);
        CHECK(vm->map_x == edges[i].to_x && vm->map_y == edges[i].to_y);
    }
    free(game.view.geo);
    game.view.geo = NULL;

    /* CALL [c018] recomputes the wall ahead outside 3D areas only; with a
     * facing that is not a side it is a byte of the stack the opcodes
     * before left. */
    const uint8_t ahead[] = {COK_ECL_CALL, 2, 0x18, 0xc0, COK_ECL_EXIT};
    vm->map_x = 5;
    vm->map_y = 15;
    vm->direction = 0;
    vm->ahead = 9;
    mem[0xe6] = 1;
    CHECK(run_code(&game, &s, ahead, sizeof ahead, "") == COK_ECL_OK && vm->ahead == 9);
    mem[0xe6] = 0;
    CHECK(run_code(&game, &s, ahead, sizeof ahead, "") == COK_ECL_OK && vm->ahead == 3);
    vm->direction = 1;
    CHECK(run_code(&game, &s, ahead, sizeof ahead, "") == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "c018") != NULL);
    mem[0xe6] = 1;
    /* Other addresses do nothing. */
    const uint8_t other[] = {COK_ECL_CALL, 2, 0x11, 0x2e, COK_ECL_EXIT};
    unported_count = 0;
    CHECK(run_code(&game, &s, other, sizeof other, "") == COK_ECL_OK && s.log[0] == '\0');
    CHECK(unported_count == 0);

    /* CALL [6803] draws the small picture's current frame at cell 3, 3,
     * moves to the next, back to the first after the last, and waits
     * speed * 100 ms. PIC1 record 23 has frames. */
    vm->file = 1;
    game.animate = true;
    cok_adventure_load_picture(&game, 23);
    CHECK(game.frame_count > 2);
    const uint8_t frame[] = {COK_ECL_CALL, 2, 0x03, 0x68, COK_ECL_EXIT};
    game.frame = game.frame_count - 1;
    game.speed = 3;
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 0);
    CHECK(run_code(&game, &s, frame, sizeof frame, "") == COK_ECL_OK);
    CHECK(game.frame == 0 && s.waited == 300 && !cell_is(&game.screen, 3, 3, 0));
    CHECK(run_code(&game, &s, frame, sizeof frame, "") == COK_ECL_OK && game.frame == 1);
    /* PICTURE of the picture loaded draws its first frame but keeps the
     * current one (6961:00e4 returns at once); a new one starts over. */
    const uint8_t again[] = {COK_ECL_PICTURE, 0, 23, COK_ECL_EXIT};
    vm->mem7c00[0x2e1] = 0xff; /* no portrait */
    CHECK(run_code(&game, &s, again, sizeof again, "") == COK_ECL_OK && game.frame == 1);
    /* It goes by the name and record (DS:6dee, 6e00), not the file: after
     * ECL2 is picked (0x7f12), ECL1's picture and frame stay, even one
     * PIC2.DAX does not have (57). */
    vm->file = 2;
    CHECK(run_code(&game, &s, again, sizeof again, "") == COK_ECL_OK && game.frame == 1);
    vm->file = 1;
    const uint8_t only_ecl1[] = {COK_ECL_PICTURE, 0, 57, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, only_ecl1, sizeof only_ecl1, "") == COK_ECL_OK);
    vm->file = 2;
    CHECK(run_code(&game, &s, only_ecl1, sizeof only_ecl1, "") == COK_ECL_OK);
    CHECK(game.picture_id == 57 && game.frame_count > 0 && s.log[0] == '\0');
    vm->file = 1;
    CHECK(run_code(&game, &s, again, sizeof again, "") == COK_ECL_OK);
    const uint8_t other_picture[] = {COK_ECL_PICTURE, 0, 25, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, other_picture, sizeof other_picture, "") == COK_ECL_OK);
    CHECK(game.frame == 0);
    CHECK(run_code(&game, &s, again, sizeof again, "") == COK_ECL_OK && game.frame == 0);
    /* With the slot freed (6961:0537) and nothing loaded since, or a
     * record not there, DS:6da3 is 0 and the original draws entry 0, a
     * far pointer into low memory. */
    cok_adventure_free_picture(&game);
    CHECK(run_code(&game, &s, frame, sizeof frame, "") == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "6803") != NULL);
    cok_adventure_load_picture(&game, 99);
    CHECK(run_code(&game, &s, frame, sizeof frame, "") == COK_ECL_UNDEFINED);
    vm->status = COK_ECL_OK;

    /* ADD NPC id morale with seven in the party or fewer: monster id joins
     * after every record, in the lowest icon slot free (KILDIRF's file
     * says 0, BRAM's is free), selected and counted; then the selected
     * character gets +0xe7 0x80 + morale / 2 and its stats. */
    a->record[0x137] = 0;
    b->record[0x137] = 2;
    c->record[0x137] = 1;
    vm->character = a->record;
    vm->mem7c00[0x33e] = 7;
    const uint8_t npc[] = {COK_ECL_ADD_NPC, 0, 15, 0, 101, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, npc, sizeof npc, "") == COK_ECL_OK);
    CHECK(game.party.count == 4 && vm->mem7c00[0x33e] == 8);
    uint8_t *k = game.party.members[3]->record;
    CHECK(memcmp(k, "\x07KILDIRF", 8) == 0 && k[0x115] == 15 && k[0x137] == 3 && k[0xe7] == 0xb2);
    /* His levels are recomputed (66c2:0433): his thief skills, 0 in the
     * file. */
    CHECK(k[0xdb] == 0x2a && k[0xdc] == 0x28);
    CHECK(strcmp(s.log, "party: KILDIRF joins, icon 15 in slot 3;") == 0);
    CHECK(game.icons[3][0].pixels != NULL && game.icons[3][1].pixels != NULL);
    CHECK(k[0x17d] != 0 || game.party.members[3]->item_count == 0);
    /* EXIT restores the selection LOAD CHARACTER changed, not this one. */
    CHECK(vm->character == k);
    /* With eight, no one joins, and the character selected becomes an NPC. */
    CHECK(run_code(&game, &s, npc, sizeof npc, "") == COK_ECL_OK && game.party.count == 4);
    vm->character = b->record;
    b->record[0xe7] = 0;
    CHECK(run_code(&game, &s, npc, sizeof npc, "") == COK_ECL_OK && b->record[0xe7] == 0xb2);
    CHECK(game.party.count == 4 && s.log[0] == '\0');
    vm->character = NULL;
    CHECK(run_code(&game, &s, npc, sizeof npc, "") == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "2fd3:311c") != NULL);

    /* DUMP removes the selected character, its icons freed, counted out,
     * and selects the record before it, which EXIT keeps (DS:43bf). */
    const uint8_t dump[] = {COK_ECL_LOAD_CHARACTER, 0, 1, COK_ECL_DUMP, COK_ECL_EXIT};
    vm->character = c->record;
    CHECK(run_code(&game, &s, dump, sizeof dump, "") == COK_ECL_OK);
    CHECK(game.party.count == 3 && vm->character == a->record && vm->mem7c00[0x33e] == 7);
    CHECK(cok_party_index(&game.party, k) == 2 && strcmp(s.log, "party: BRAM leaves;") == 0);
    /* The first gone selects the next; with none selected the first is. */
    const uint8_t dump_first[] = {COK_ECL_LOAD_CHARACTER, 0, 0, COK_ECL_DUMP, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, dump_first, sizeof dump_first, "") == COK_ECL_OK);
    CHECK(game.party.count == 2 && vm->character == c->record);
    CHECK(game.icons[3][0].pixels != NULL);
    const uint8_t dump_none[] = {COK_ECL_DUMP, COK_ECL_EXIT};
    vm->character = NULL;
    CHECK(run_code(&game, &s, dump_none, sizeof dump_none, "") == COK_ECL_OK);
    CHECK(game.party.count == 2 && vm->character == c->record);
    vm->character = k;
    CHECK(run_code(&game, &s, dump_none, sizeof dump_none, "") == COK_ECL_OK);
    CHECK(game.icons[3][0].pixels == NULL && vm->character == c->record);

    /* The party menu's redraw (mode 0) is the frame of 1128:0000, cleared. */
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 5);
    vm->mode = 0;
    cok_adventure_redraw(&game);
    CHECK(cell_is(&game.screen, 5, 5, 0) && !cell_is(&game.screen, 0, 5, 5));
    cok_adventure_close(&game);
}

/* The portrait (3775:0538, 6961:05b9, 06bd). */
static void test_portrait(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .delay = delayed, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    cok_ecl *vm = &game.vm;
    vm->file = 2;
    vm->mode = 4;
    vm->mem4b00[0xe6] = 1;
    /* PICTURE with 0x7ee1 set: the head 0x7ee1 at cell 3, 3 over the body
     * of the picture's number at 3, 8, from HEAD2 and BODY2; the view is
     * not replaced. */
    const uint8_t show[] = {COK_ECL_SAVE, 0, 69, 1, 0xe1, 0x7e, COK_ECL_PICTURE, 0, 68,
                            COK_ECL_EXIT};
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 0);
    game.view_replaced = true;
    CHECK(run_code(&game, &s, show, sizeof show, "") == COK_ECL_OK);
    CHECK(game.head_id == 69 && game.body_id == 68 && game.portrait_head == 69);
    CHECK(game.portrait_body == 68 && !game.view_replaced);
    CHECK(!cell_is(&game.screen, 8, 5, 0) && !cell_is(&game.screen, 8, 10, 0));
    CHECK(game.head.height == 40 && game.body.height == 48);
    /* The head fills cells 3-7 down, the body 8-13. */
    CHECK(!cell_is(&game.screen, 8, 7, 0) && !cell_is(&game.screen, 8, 8, 0));
    CHECK(cell_is(&game.screen, 8, 2, 0) && cell_is(&game.screen, 8, 14, 0));
    CHECK(cell_is(&game.screen, 2, 5, 0) && cell_is(&game.screen, 14, 5, 0));
    /* Loaded pictures stay, whatever the file: from ECL1, which has no
     * HEAD1.DAX, the same portrait shows again. */
    vm->file = 1;
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 0);
    CHECK(run_code(&game, &s, show, sizeof show, "") == COK_ECL_OK);
    CHECK(!cell_is(&game.screen, 8, 5, 0) && s.log[0] == '\0');
    /* A step frees them (475c:0e77); then the missing file, where the
     * original asks for its disk, ends the run. */
    cok_adventure_forget_portrait(&game);
    CHECK(game.head_id == 0xff && game.body_id == 0xff && game.head.pixels == NULL);
    CHECK(run_code(&game, &s, show, sizeof show, "") == COK_ECL_LOAD_FAILED);
    CHECK(strstr(game.error, "HEAD1.DAX") != NULL);
    /* A record not there says "head not found" in yellow on row 24 and
     * waits for a key, for the body too, and the record is taken as
     * loaded. 0xff loads nothing. */
    vm->file = 2;
    vm->status = COK_ECL_OK;
    const uint8_t missing[] = {COK_ECL_SAVE, 0, 3, 1, 0xe1, 0x7e, COK_ECL_PICTURE, 0, 41,
                               COK_ECL_EXIT};
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 0);
    CHECK(run_code(&game, &s, missing, sizeof missing, "xy") == COK_ECL_OK && s.at == 2);
    CHECK(strcmp(s.log, "print: head not found;print: head not found;") == 0);
    CHECK(cell_has(&game.screen, 0, 24, 14) && cell_is(&game.screen, 8, 5, 0));
    CHECK(game.head_id == 3 && game.body_id == 41 && game.head.pixels == NULL);
    CHECK(run_code(&game, &s, missing, sizeof missing, "") == COK_ECL_OK && s.log[0] == '\0');
    s.log[0] = '\0';
    s.length = s.at = 0;
    cok_adventure_portrait(&game, 0xff, 0xff);
    CHECK(vm->status == COK_ECL_OK && game.head_id == 3 && game.body_id == 41 && s.log[0] == '\0');
    CHECK(game.portrait_head == 0xff);
    /* At startup none is held (3e99:0477), and the portrait last shown is
     * head 0 over body 0 (DS:4b55, 4b56): a shop's redraw in a 3D area
     * before any portrait says "head not found" for both. */
    cok_adventure_close(&game);
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    CHECK(game.head_id == 0xff && game.body_id == 0xff);
    vm->file = 2;
    vm->mode = 1;
    vm->mem4b00[0xe6] = 1;
    game.shop_frame = false;
    s.keys = "xy";
    s.at = 0;
    s.length = 2;
    s.log[0] = '\0';
    cok_adventure_redraw(&game);
    CHECK(strncmp(s.log, "print: head not found;print: head not found;", 44) == 0 && s.at == 2);
    CHECK(game.head_id == 0 && game.body_id == 0 && game.head.pixels == NULL);
    vm->mode = 4;
    /* The shop's redraw in a 3D area shows the portrait last shown. */
    CHECK(run_code(&game, &s, show, sizeof show, "") == COK_ECL_OK);
    cok_picture_fill(&game.screen, 0, 0, 40, 200, 0);
    vm->mode = 1;
    vm->mem4b00[0xe6] = 1;
    game.shop_frame = false;
    cok_adventure_redraw(&game);
    CHECK(!cell_is(&game.screen, 8, 5, 0) && !cell_is(&game.screen, 8, 10, 0));
    /* Combat setup frees them (3cb2:1c58). */
    static uint8_t open_map[0x402];
    CHECK(cok_view_set_map(&game.view, open_map, sizeof open_map));
    for (uint8_t side = 0; side < 2; ++side) {
        cok_character *m = member(side == 0 ? "A" : "B", 10, 0);
        m->record[0xcf] = 1;
        m->record[0x18a] = side;
        m->record[0x137] = 8;
        CHECK(cok_party_append(&game.party, m));
    }
    vm->mem7c00[0x33e] = 1;
    vm->character = cok_party_record(&game.party, 0);
    vm->map_x = vm->map_y = 7;
    vm->direction = 0;
    CHECK(cok_combat_setup(&game) && game.head_id == 0xff && game.body.pixels == NULL);
    cok_party_free(&game.party);
    vm->character = NULL;
    /* And so does a step (475c:0e77). */
    CHECK(run_code(&game, &s, show, sizeof show, "") == COK_ECL_OK && game.head_id == 69);
    load_block(&game, 0);
    CHECK(play_to(&game, &s, open_map, 7, 7, "m\x01H") == COK_ECL_OK);
    CHECK(vm->map_y == 6 && game.head_id == 0xff && game.head.pixels == NULL);
    cok_adventure_close(&game);
}

/* The sound driver's commands, as "n " each. */
static void sounded(cok_adventure *game, cok_sound_call call, unsigned value, void *context)
{
    (void)game;
    script *s = context;
    if (call != COK_SOUND_COMMAND) return;
    size_t used = strlen(s->log);
    snprintf(s->log + used, sizeof s->log - used, "sound %u;", value);
}

/* Sound 10 (17e8:0020 with DS:1e5c) where the party moves: a step forward
 * plays it as it starts (475c:081a) and again once the view shows the
 * square changed (2fd3:3eb9); a turn plays it (475c:0c58, 0ca6); a bump
 * into a wall plays nothing. Only CALL [b203]'s are logged as "sound". */
static void test_step_sounds(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .sound = sounded, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    load_block(&game, 0);
    uint8_t map[0x402] = {0};
    map[2 + 4 * 16 + 5] = 0x11; /* a wall north of square 5, 4 */
    play(&game, &s, map, 5, 5, "m\x01H\x01H\x01M\x01K");
    CHECK(strcmp(s.log, "sound 10;at: 5,4,0;sound 10;sound 10;at: 5,4,2;sound 10;at: 5,4,0;") ==
          0);
    /* A square below 0 (a script's doing) counts as moved, the byte
     * sign-extended against the word (2fd3:3eb9): a step that cannot be
     * taken there plays sound 10 all the same. */
    s.keys = "m\x01H";
    s.at = 0;
    s.length = strlen(s.keys);
    s.log[0] = '\0';
    game.input_ended = game.vm.abort = false;
    game.vm.map_x = 5;
    game.vm.map_y = -3;
    game.vm.direction = 0;
    game.view.wrap = false; /* off the map: no passage, so no step */
    CHECK(cok_adventure_play(&game) == COK_ECL_OK && game.input_ended);
    CHECK(game.vm.map_y == -3 && strcmp(s.log, "sound 10;") == 0);
    cok_adventure_close(&game);
}

static void counted(cok_adventure *game, cok_sound_call call, unsigned value, void *context)
{
    (void)game;
    (void)value;
    script *s = context;
    size_t used = strlen(s->log);
    if (call == COK_SOUND_CTRL_S) snprintf(s->log + used, sizeof s->log - used, "ctrl-s;");
    if (call == COK_SOUND_COMMAND)
        snprintf(s->log + used, sizeof s->log - used, "command %u;", value);
}

/* CALL [b203]'s command for the driver; INPUT STRING reads Crt's ReadKey
 * (1521:0739), where Ctrl-S is a key like any other, not 1614:025b. */
static void test_opcode_sounds(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .sound = counted, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    const uint8_t sound[] = {COK_ECL_SAVE, 0, 10, 2, 0xde, 0x03, COK_ECL_CALL, 2, 0x03, 0xb2,
                             COK_ECL_SAVE, 0, 8, 2, 0xde, 0x03, COK_ECL_CALL, 2, 0x03, 0xb2,
                             COK_ECL_EXIT};
    CHECK(run_code(&game, &s, sound, sizeof sound, "") == COK_ECL_OK);
    CHECK(strcmp(s.log, "sound: 11;command 11;sound: 10;command 10;") == 0);
    const uint8_t input[] = {COK_ECL_INPUT_STRING, 0, 0, 2, 0x50, 0x4c, COK_ECL_EXIT};
    CHECK(run_code(&game, &s, input, sizeof input, "\x13" "A\r") == COK_ECL_OK);
    CHECK(strcmp(s.log, "input: A;") == 0);
    cok_adventure_close(&game);
}

/* The display mode (DS:4b76): CGA mode's screen and pictures hold CGA
 * colours, startup loads no sky (3e99:0731), sprites keep colour 13
 * (6961:0497), and 6945:00ba sets the backdrop's line, horizon and ground
 * from 0xc05f and 0xc059 when they change (6945:0014, 0048, 007c); the
 * others load the sky and keep the ground 8. */
static void test_display(void)
{
    static cok_adventure game;
    for (int mode = 0; mode < 3; ++mode) {
        bool cga = mode == COK_DISPLAY_CGA;
        CHECK(cok_adventure_open_display(&game, &cok_rules_champions, "COKAssets",
                                         (cok_display)mode, NULL, NULL));
        CHECK(game.display == (cok_display)mode && game.screen.cga == cga);
        CHECK((game.view.sky[2].pixels == NULL) == cga);
        CHECK(game.view.tiles[4].cga == cga && game.cursor.cga == cga);
        cok_adventure_load_sprite(&game, 1);
        CHECK(game.frame_count == 3 && game.frames[0].cga == cga);
        bool high = false, thirteen = false;
        for (size_t i = 0; i < game.frames[0].frame_size; ++i) {
            uint8_t b = game.frames[0].pixels[i];
            high |= (b >> 4) > 3 || (b & 15) > 3;
            thirteen |= (b >> 4) == 13 || (b & 15) == 13;
        }
        CHECK(high == !cga && !thirteen);
        /* A small picture's frames (6961:00e4, PIC1 record 23, eight). */
        cok_adventure_load_picture(&game, 23);
        CHECK(game.frame_count == 8);
        for (size_t f = 0; f < game.frame_count; ++f) {
            size_t at;
            CHECK(game.frames[f].cga == cga && cok_picture_cga_valid(&game.frames[f], &at));
            cok_picture_draw(&game.screen, &game.frames[f], 0, 3, 3, 0, NULL);
            CHECK(cok_picture_cga_valid(&game.screen, &at));
        }
        /* CPIC1 record 1, which has colour 8: drawn black outside CGA
         * mode (6d21:0408); in CGA mode its CGA colour, 0, where black's is
         * 1, so a recolour would turn its CGA 0s. */
        cok_picture plain = {0};
        CHECK(cok_arena_load_icon(&game, "CPIC", 1, 8));
        CHECK(cok_adventure_load_image(&game, "CPIC1", 1, 0, &plain));
        CHECK((memcmp(plain.pixels, game.icons[8][0].pixels, plain.frame_size) == 0) == cga);
        cok_picture_free(&plain);
        game.vm.mem4b00[0xe6] = 1;
        static const struct { uint8_t c05f, c059, want[3]; } cases[] = {
            {8, 0x0b, {0, 8, 8}}, {0x41, 6, {0, 7, 1}}, {9, 0x41, {15, 7, 6}}, {0xe8, 0xdb, {15, 7, 6}},
        };
        for (size_t k = 0; k < 4; ++k) {
            game.vm.c05f = cases[k].c05f;
            game.vm.c059 = cases[k].c059;
            game.vm.c059_changed = true;
            cok_adventure_view(&game);
            if (cga) CHECK(memcmp(game.backdrop, cases[k].want, 3) == 0);
            else CHECK(game.backdrop[0] == 0 && game.backdrop[1] == 0 && game.backdrop[2] == 8);
        }
        game.vm.c05f = 8;
        game.vm.c059_changed = false;
        cok_adventure_view(&game);
        if (cga) CHECK(memcmp(game.backdrop, cases[3].want, 3) == 0); /* kept */
        cok_adventure_close(&game);
    }
}

/* Whether any pixel of the 3D view's cells (3-13) is not black. */
static bool view_drawn(const cok_picture *screen)
{
    for (int y = 3 * 8; y < 14 * 8; ++y)
        for (int x = 3 * 4; x < 14 * 4; ++x)
            if (screen->pixels[(size_t)y * screen->units * 4 + (size_t)x] != 0) return true;
    return false;
}

/* A redraw in a 3D area (mode 4): Champions' leaves the view alone with
 * 0x4c38 set (6346:2c17); Death Knights' draws it whatever 0x4cf7 holds
 * (dkk 65cd:2db0), its off-map flag notwithstanding. */
static void test_view_redraw(void)
{
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .delay = delayed, .context = &s};
    const cok_rules *games[] = {&cok_rules_champions, &cok_rules_death_knights};
    for (size_t g = 0; g < 2; ++g) {
        if (access(games[g]->assets, F_OK) != 0) {
            printf("adventure: %s not found; its view redraw not checked\n", games[g]->assets);
            continue;
        }
        CHECK(cok_adventure_open(&game, games[g], games[g]->assets, &keys, &hooks));
        cok_ecl *vm = &game.vm;
        vm->file = 1;
        vm->mode = 4;
        cok_ecl_set_var(vm, COK_VAR_3D, 1);
        for (uint16_t set = 0; set < 2; ++set) {
            if (g == 0) vm->mem4b00[0x138] = set; /* 0x4c38 */
            vm->mem4b00[0x1f7] = 0;               /* 0x4cf7: Death Knights' off the map */
            cok_picture_fill(&game.screen, 0, 0, 40, 200, 0);
            cok_adventure_redraw(&game);
            CHECK(view_drawn(&game.screen) == (g == 1 || set == 0));
        }
        cok_adventure_close(&game);
    }
}

/* The colours the Dark Queen's window shows text in: used[c] for each VGA
 * colour c in cells 1-38 by 17-22 (a byte a pixel, 320 to a row), the
 * window's grey (the last cell's pixel) left out. */
static void window_colours(const cok_picture *p, bool used[256])
{
    memset(used, 0, 256 * sizeof used[0]);
    for (int y = 17 * 8; y < 23 * 8; ++y)
        for (int x = 8; x < 39 * 8; ++x) used[p->pixels[(size_t)y * 320 + (size_t)x]] = true;
    used[p->pixels[(size_t)(23 * 8 - 1) * 320 + (size_t)(39 * 8 - 1)]] = false;
}

/* The Dark Queen's opcode bytes (rules_dark_queen.c's dark_queen_opcodes), which
 * are not the COK_ECL_ meanings' values. */
enum {
    DQK_EXIT = 0x00,
    DQK_SAVE = 0x09,
    DQK_PRINT = 0x11,
    DQK_PRINTCLEAR = 0x12,
    DQK_JOURNAL = 0x1f,
    DQK_ASK_MENU = 0x31,
    DQK_LOAD_FILES = 0x21,
    DQK_PICTURE = 0x0e,
    DQK_ECL_CLOCK = 0x34,
    DQK_PROGRAM = 0x38,
    DQK_DUMP = 0x3e,
    DQK_FIND_SPECIAL = 0x3f,
};

/* dqk 6c70:32b2: JOURNAL's text is in colour 7 whatever variable 0x39 says
 * (PRINT's 3, 6c70:1cd3): the window's colours for PRINT 7 with 0x39 clear
 * and for JOURNAL 9 with it set. Skipped without DQKAssets. */
static void test_dark_queen_journal(void)
{
    FILE *f = fopen("DQKAssets/DISK3/ECL.GLB", "rb");
    if (f == NULL) {
        puts("adventure: DQKAssets not found; Dark Queen's journal colour not checked");
        return;
    }
    fclose(f);
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    const uint8_t dark[] = {DQK_SAVE, 0, 0, COK_ECL_VAR, 0x39, 0, DQK_EXIT};
    const uint8_t light[] = {DQK_SAVE, 0, 1, COK_ECL_VAR, 0x39, 0, DQK_EXIT};
    const uint8_t print[] = {DQK_PRINTCLEAR, 0, 7, DQK_EXIT};
    const uint8_t journal[] = {DQK_JOURNAL, 0, 9, DQK_EXIT};
    bool plain[256], noted[256];
    CHECK(run_code(&game, &s, dark, sizeof dark, "") == COK_ECL_OK);
    CHECK(run_code(&game, &s, print, sizeof print, "") == COK_ECL_OK);
    window_colours(&game.screen, plain);
    size_t used = 0;
    for (size_t c = 0; c < 256; ++c) used += plain[c];
    CHECK(used > 0);
    CHECK(run_code(&game, &s, light, sizeof light, "") == COK_ECL_OK);
    CHECK(run_code(&game, &s, journal, sizeof journal, "\r") == COK_ECL_OK);
    window_colours(&game.screen, noted);
    CHECK(memcmp(plain, noted, sizeof plain) == 0);
    cok_adventure_close(&game);
}

/* dqk 6c70:200e: ASK MENU's "what do you do?" is in colour 7 whatever variable 0x39
 * says, as JOURNAL's is: the window's colours after PRINT 7 with 0x39 clear are those
 * after ASK MENU (one item, ONE) with it set. Skipped without DQKAssets. */
static void test_dark_queen_ask(void)
{
    FILE *f = fopen("DQKAssets/DISK3/ECL.GLB", "rb");
    if (f == NULL) {
        puts("adventure: DQKAssets not found; Dark Queen's ASK MENU colour not checked");
        return;
    }
    fclose(f);
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    const uint8_t dark[] = {DQK_SAVE, 0, 0, COK_ECL_VAR, 0x39, 0, DQK_EXIT};
    const uint8_t light[] = {DQK_SAVE, 0, 1, COK_ECL_VAR, 0x39, 0, DQK_EXIT};
    const uint8_t print[] = {DQK_PRINTCLEAR, 0, 7, DQK_EXIT};
    /* The result in 0x40, one item: its packed text ("ONE", codes 15, 14, 5). */
    const uint8_t ask[] = {DQK_ASK_MENU, COK_ECL_VAR, 0x40, 0, 0, 1, 0x80, 3, 0x3c, 0xe1, 0x40,
                           DQK_EXIT};
    bool plain[256], noted[256];
    CHECK(run_code(&game, &s, dark, sizeof dark, "") == COK_ECL_OK);
    CHECK(run_code(&game, &s, print, sizeof print, "") == COK_ECL_OK);
    window_colours(&game.screen, plain);
    CHECK(run_code(&game, &s, light, sizeof light, "") == COK_ECL_OK);
    CHECK(run_code(&game, &s, ask, sizeof ask, "\r") == COK_ECL_OK);
    window_colours(&game.screen, noted);
    CHECK(memcmp(plain, noted, sizeof plain) == 0);
    cok_adventure_close(&game);
}

/* The screen after PICTURE 0xff (the view again, 5e22:0000), the screen filled with colour
 * 5 first: out receives its pixels (a byte a pixel, 320 a row). */
static void view_screen(cok_adventure *game, script *s, uint8_t *out)
{
    static const uint8_t code[] = {DQK_PICTURE, 0, 0xff, DQK_EXIT};
    memset(game->screen.pixels, 5, 320 * 200);
    game->picture_shown = true;
    CHECK(run_code(game, s, code, sizeof code, "") == COK_ECL_OK);
    memcpy(out, game->screen.pixels, 320 * 200);
}

/* Whether the view was drawn: some pixel of its box (24-111 across and down; the status
 * line and the bar are left out) changed from the fill. */
static bool view_drawn_in(cok_adventure *game, script *s, uint8_t mode, uint16_t v22,
                          uint16_t v24)
{
    static uint8_t after[320 * 200];
    /* Variable 0x22 is the 3D flag, and a store to it switches the mode (6c70:0728):
     * the mode is set after the stores. */
    cok_ecl_store(&game->vm, 0x22, v22);
    cok_ecl_store(&game->vm, 0x24, v24);
    game->vm.mode = game->vm.last_mode = mode;
    view_screen(game, s, after);
    for (size_t y = 24; y < 112; ++y)
        for (size_t x = 24; x < 112; ++x)
            if (after[y * 320 + x] != 5) return true;
    return false;
}

/* dqk 5e22:0000: the view is drawn in mode 4, or in mode 3 with variable 0x24 not 1, and in
 * no other mode (the mode test at 5e22:0032-0049). Skipped without DQKAssets. */
static void test_dark_queen_view_modes(void)
{
    FILE *f = fopen("DQKAssets/DISK3/ECL.GLB", "rb");
    if (f == NULL) {
        puts("adventure: DQKAssets not found; Dark Queen's view modes not checked");
        return;
    }
    fclose(f);
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    const uint8_t load[] = {DQK_LOAD_FILES, 0, 2, 0, 1, DQK_EXIT};
    CHECK(run_code(&game, &s, load, sizeof load, "") == COK_ECL_OK);
    game.vm.map_x = 3;
    game.vm.map_y = 3;
    CHECK(view_drawn_in(&game, &s, 4, 0, 2));
    CHECK(view_drawn_in(&game, &s, 4, 1, 1));
    CHECK(view_drawn_in(&game, &s, 3, 0, 2));
    CHECK(!view_drawn_in(&game, &s, 3, 1, 1));
    CHECK(view_drawn_in(&game, &s, 3, 1, 2));
    CHECK(!view_drawn_in(&game, &s, 2, 1, 2));
    cok_adventure_close(&game);
}

/* dqk 5e22:0000's backdrop is chosen by the saved square's byte (DS:c9f4, 8a8b:0290), not the
 * party's square: the same place drawn with the byte's 0x80 clear and set differs. Skipped
 * without DQKAssets. */
static void test_dark_queen_view_square(void)
{
    FILE *f = fopen("DQKAssets/DISK3/ECL.GLB", "rb");
    if (f == NULL) {
        puts("adventure: DQKAssets not found; Dark Queen's backdrop square not checked");
        return;
    }
    fclose(f);
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    const uint8_t load[] = {DQK_LOAD_FILES, 0, 2, 0, 1, DQK_EXIT};
    CHECK(run_code(&game, &s, load, sizeof load, "") == COK_ECL_OK);
    game.vm.map_x = 3;
    game.vm.map_y = 3;
    cok_ecl_store(&game.vm, 0x22, 1);
    cok_ecl_store(&game.vm, 0x24, 2);
    game.vm.mode = game.vm.last_mode = 4;
    static uint8_t clear[320 * 200], set[320 * 200];
    game.vm.square = 0x00;
    view_screen(&game, &s, clear);
    game.vm.square = 0x80;
    view_screen(&game, &s, set);
    CHECK(memcmp(clear, set, sizeof clear) != 0);
    cok_adventure_close(&game);
}

/* The Dark Queen's party and opcode tests need its saved characters (DQKAssets/SAVE). */
static bool have_dqk_assets(void)
{
    FILE *f = fopen("DQKAssets/DISK3/ECL.GLB", "rb");
    if (f == NULL) return false;
    fclose(f);
    return true;
}

/* A Dark Queen character as its .QCH holds it (with its effects): the file the
 * saved games and eclplay's --character read. */
static cok_character *dqk_member(const cok_adventure *game, const char *base)
{
    char error[300];
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    CHECK(cok_character_read_file(c, &cok_rules_dark_queen, "DQKAssets/SAVE", base, "QCH",
                                  &game->item_types, error, sizeof error));
    return c;
}

/* Dark Queen's clock (dqk 5f07:0a35, 1396:044d, 0368 and 00f8): the years at
 * 199 and one more make 100, which come off (Champions' 256 stay full), age the
 * member a year at +0x52 and ask for the aging (DS:bce7); a day's 24 hours turn
 * the moons' days (8, 1 and 6 days, variables 0x1fd-0x1ff, the phases 0x1fa-0x1fc). */
static void test_dark_queen_clock(void)
{
    if (!have_dqk_assets()) {
        puts("adventure: DQKAssets not found; Dark Queen's clock not checked");
        return;
    }
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    cok_ecl *vm = &game.vm;
    const cok_character_layout *L = cok_rules_dark_queen.character;
    cok_character *c = dqk_member(&game, "ROLANDOF");
    CHECK(cok_party_add(&game.party, &cok_rules_dark_queen, c));
    const uint8_t year[] = {DQK_ECL_CLOCK, 0, 1, 0, 6, DQK_EXIT};
    cok_ecl_store(vm, 0x0b, 199);
    uint16_t age = cok_field_u16(L, c->record, COK_FIELD_AGE);
    CHECK(run_code(&game, &s, year, sizeof year, "") == COK_ECL_OK);
    CHECK(cok_ecl_load_var(vm, 0x0b) == 100 && game.effects.aging);
    CHECK(cok_field_u16(L, c->record, COK_FIELD_AGE) == age + 1);
    /* Another year makes 101, and 100 come off: 1 (1396:044d counts first). */
    game.effects.aging = false;
    CHECK(run_code(&game, &s, year, sizeof year, "") == COK_ECL_OK);
    CHECK(cok_ecl_load_var(vm, 0x0b) == 1 && game.effects.aging);
    CHECK(cok_field_u16(L, c->record, COK_FIELD_AGE) == age + 2);
    /* A day: 24 hours make a day, so unit 4 is 1 and each moon has a day (its
     * days 8, 1 and 6): Lunitari (1 day) turns on the second. */
    const uint8_t day[] = {DQK_ECL_CLOCK, 0, 24, 0, 3, DQK_EXIT};
    CHECK(run_code(&game, &s, day, sizeof day, "") == COK_ECL_OK);
    CHECK(cok_ecl_load_var(vm, 0x09) == 1 && cok_ecl_load_var(vm, 0x1fd) == 1 &&
          cok_ecl_load_var(vm, 0x1fe) == 1 && cok_ecl_load_var(vm, 0x1ff) == 1);
    CHECK(cok_ecl_load_var(vm, 0x1fa) == 0 && cok_ecl_load_var(vm, 0x1fb) == 0 &&
          cok_ecl_load_var(vm, 0x1fc) == 0);
    CHECK(run_code(&game, &s, day, sizeof day, "") == COK_ECL_OK);
    CHECK(cok_ecl_load_var(vm, 0x1fb) == 1 && cok_ecl_load_var(vm, 0x1fe) == 0 &&
          cok_ecl_load_var(vm, 0x1fd) == 2 && cok_ecl_load_var(vm, 0x1fa) == 0);
    /* Five more days: Nuitari (6 days) turns on the fifth, Lunitari to phase 3. */
    const uint8_t five[] = {DQK_ECL_CLOCK, 0, 120, 0, 3, DQK_EXIT};
    CHECK(run_code(&game, &s, five, sizeof five, "") == COK_ECL_OK);
    CHECK(cok_ecl_load_var(vm, 0x1fc) == 1 && cok_ecl_load_var(vm, 0x1ff) == 0 &&
          cok_ecl_load_var(vm, 0x1fd) == 7 && cok_ecl_load_var(vm, 0x1fb) == 3);
    cok_adventure_close(&game);
}

/* The clock's stops (dqk 1396:044d, 0368, 019f): an effect that runs out is removed (017d)
 * and a stat recompute (148f:1dfc) runs, 255 units never end, and a unit past 6 writes the
 * original's locals;
 * with no unit passed the clock does nothing. */
static void test_dark_queen_clock_stops(void)
{
    if (!have_dqk_assets()) {
        puts("adventure: DQKAssets not found; Dark Queen's clock stops not checked");
        return;
    }
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    cok_character *c = dqk_member(&game, "ROLANDOF");
    CHECK(cok_party_add(&game.party, &cok_rules_dark_queen, c));
    /* An effect that runs out with no flag is removed (017d, no handler); Enlarge's (0x0c)
     * is removed too, its strength recomputed by 148f:1dfc. */
    CHECK(cok_character_add_effect(c, 0x20, 5, 0, false) != NULL);
    const uint8_t five[] = {DQK_ECL_CLOCK, 0, 5, 0, 0, DQK_EXIT};
    CHECK(run_code(&game, &s, five, sizeof five, "") == COK_ECL_OK);
    CHECK(cok_character_find_effect(c, 0x20) == NULL);
    CHECK(cok_character_add_effect(c, 0x0c, 5, 0, false) != NULL);
    CHECK(run_code(&game, &s, five, sizeof five, "") == COK_ECL_OK);
    CHECK(cok_character_find_effect(c, 0x0c) == NULL);
    cok_adventure_close(&game);

    /* A year is 518400 minutes, which 019f's word product keeps as 59648: an
     * effect of 60000 minutes is left with 352 by it, and does not end. */
    static cok_adventure other;
    CHECK(cok_adventure_open(&other, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    cok_character *d = dqk_member(&other, "ROLANDOF");
    CHECK(cok_party_add(&other.party, &cok_rules_dark_queen, d));
    CHECK(cok_character_add_effect(d, 0x21, 60000, 0, false) != NULL);
    const uint8_t year[] = {DQK_ECL_CLOCK, 0, 1, 0, 6, DQK_EXIT};
    CHECK(run_code(&other, &s, year, sizeof year, "") == COK_ECL_OK);
    CHECK(cok_character_find_effect(d, 0x21)->duration == 352);
    const uint8_t all[] = {DQK_ECL_CLOCK, 0, 255, 0, 0, DQK_EXIT};
    CHECK(run_code(&other, &s, all, sizeof all, "") == COK_ECL_UNDEFINED);
    CHECK(strstr(other.error, "loops for ever") != NULL);
    const uint8_t seven[] = {DQK_ECL_CLOCK, 0, 1, 0, 7, DQK_EXIT};
    CHECK(run_code(&other, &s, seven, sizeof seven, "") == COK_ECL_UNDEFINED);
    CHECK(strstr(other.error, "seven units") != NULL);
    const uint8_t none[] = {DQK_ECL_CLOCK, 0, 0, 0, 7, DQK_EXIT};
    CHECK(run_code(&other, &s, none, sizeof none, "") == COK_ECL_OK);
    cok_adventure_close(&other);
}

/* DUMP and FIND SPECIAL on Dark Queen's records (dqk 5f07:0c9b and 0cc5; 177e:1e31
 * and 1734): DUMP removes the selected member, selects the one before it (or the
 * second, when it was first), counts the party down (variable 0x20), and keeps a
 * selection that is not in the party; with none, it selects the first. FIND
 * SPECIAL's flags say whether the selected member has the effect; with none
 * selected the original reads 0000:0004, and the port stops. */
static void test_dark_queen_party_opcodes(void)
{
    if (!have_dqk_assets()) {
        puts("adventure: DQKAssets not found; Dark Queen's DUMP and FIND SPECIAL not checked");
        return;
    }
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    cok_ecl *vm = &game.vm;
    cok_character *a = dqk_member(&game, "ROLANDOF"), *b = dqk_member(&game, "TIMASALI"),
                  *c = dqk_member(&game, "'CINDER'");
    CHECK(cok_party_add(&game.party, &cok_rules_dark_queen, a) &&
          cok_party_add(&game.party, &cok_rules_dark_queen, b) &&
          cok_party_add(&game.party, &cok_rules_dark_queen, c));
    cok_ecl_store(vm, 0x20, 3);
    CHECK(cok_character_add_effect(a, 0x20, 5, 0, false) != NULL);

    /* FIND SPECIAL 0x20 with a's effect, and with b's none (0x21 neither). */
    const uint8_t find[] = {DQK_FIND_SPECIAL, 0, 0x20, DQK_EXIT};
    const uint8_t miss[] = {DQK_FIND_SPECIAL, 0, 0x21, DQK_EXIT};
    vm->character = a->record;
    CHECK(run_code(&game, &s, find, sizeof find, "") == COK_ECL_OK && vm->flags[0] &&
          !vm->flags[1]);
    CHECK(run_code(&game, &s, miss, sizeof miss, "") == COK_ECL_OK && !vm->flags[0] &&
          vm->flags[1]);
    vm->character = b->record;
    CHECK(run_code(&game, &s, find, sizeof find, "") == COK_ECL_OK && !vm->flags[0] &&
          vm->flags[1]);
    vm->character = NULL;
    CHECK(run_code(&game, &s, find, sizeof find, "") == COK_ECL_UNDEFINED);
    CHECK(strstr(game.error, "0000:0004") != NULL);

    /* DUMP the middle member: a is selected, the party a and c, counted to 2. */
    const uint8_t dump[] = {DQK_DUMP, DQK_EXIT};
    vm->character = b->record;
    CHECK(run_code(&game, &s, dump, sizeof dump, "") == COK_ECL_OK);
    CHECK(game.party.count == 2 && vm->character == a->record && cok_ecl_load_var(vm, 0x20) == 2);
    /* A selection not in the party is kept, as 177e:1e31 keeps it (no count out). */
    uint8_t *stale = calloc(1, 0x19e); /* a record of no party */
    CHECK(stale != NULL);
    vm->character = stale;
    CHECK(run_code(&game, &s, dump, sizeof dump, "") == COK_ECL_OK);
    CHECK(game.party.count == 2 && vm->character == stale && cok_ecl_load_var(vm, 0x20) == 2);
    /* None selected: the first member is. */
    vm->character = NULL;
    CHECK(run_code(&game, &s, dump, sizeof dump, "") == COK_ECL_OK);
    CHECK(game.party.count == 2 && vm->character == a->record);
    /* The first gone: c, the second, is selected, and the count is 1. */
    CHECK(run_code(&game, &s, dump, sizeof dump, "") == COK_ECL_OK);
    CHECK(game.party.count == 1 && vm->character == c->record && cok_ecl_load_var(vm, 0x20) == 1);
    free(stale);
    cok_adventure_close(&game);
}

/* Dark Queen's FIND ITEM (dqk 6c70:2f3b), DESTROY ITEMS (6c70:30ec) and ROB
 * (6c70:28f8) on saved game A's ROLANDOF, emptied first: the items' type is
 * at +0x28 (the record's, not Champions' +0x2e, which a decoy of another type
 * carries). DESTROY ITEMS' 0x80 takes the items with a bonus (+0x30) only; a
 * readied item is unreadied first (86b8:1965), a cursed one stays readied
 * ("It's Cursed!") and goes all the same, one with a power has the power taken
 * off first (86b8:16f7, part 50b: power 1 here, the mage's spells, which the
 * item leaves at the level's count of 0). ROB's coins are integers: 265 kept 20 of 100 is 53, where Reals
 * give 52 (6c70:124f); an item of weight 0x19 (+0x2c) lowers the chance to
 * none of 50. */
static void test_dark_queen_item_opcodes(void)
{
    if (!have_dqk_assets()) {
        puts("adventure: DQKAssets not found; Dark Queen's FIND ITEM, DESTROY ITEMS and ROB not "
             "checked");
        return;
    }
    enum { DQK_ROB = 0x28, DQK_FIND_ITEM = 0x32, DQK_DESTROY_ITEMS = 0x40 };
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    cok_ecl *vm = &game.vm;
    cok_character *a = dqk_member(&game, "ROLANDOF"), *b = dqk_member(&game, "TIMASALI");
    CHECK(cok_party_add(&game.party, &cok_rules_dark_queen, a) &&
          cok_party_add(&game.party, &cok_rules_dark_queen, b));
    /* Each item: its type at +0x28, its bonus at +0x30, readied at +0x32, cursed at +0x34,
     * a power at +0x38 (0x80), weight at +0x2c. */
    uint8_t item[COK_ITEM_SIZE];
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    while (b->item_count > 0) cok_character_remove_item(b, 0);
    memset(item, 0, sizeof item);
    item[0x28] = 0x12; /* a plain sword */
    CHECK(cok_character_insert_item(a, 0, item));
    item[0x30] = 2; /* a magic one */
    CHECK(cok_character_insert_item(a, 1, item));
    item[0x30] = 0;
    item[0x32] = 1; /* readied, uncursed, no power */
    CHECK(cok_character_insert_item(a, 2, item));
    item[0x32] = 0;
    memset(item, 0, sizeof item);
    item[0x28] = 0x14; /* a decoy: Champions' +0x2e reads 0x12 */
    item[0x2e] = 0x12;
    CHECK(cok_character_insert_item(a, 3, item));
    CHECK(a->item_count == 4);

    /* FIND ITEM 0x12 finds a's sword, and 0x14 the decoy by +0x28, not by +0x2e. */
    const uint8_t find[] = {DQK_FIND_ITEM, 0, 0x12, DQK_EXIT};
    const uint8_t decoy[] = {DQK_FIND_ITEM, 0, 0x14, DQK_EXIT};
    const uint8_t miss[] = {DQK_FIND_ITEM, 0, 0x13, DQK_EXIT};
    vm->character = a->record;
    CHECK(run_code(&game, &s, find, sizeof find, "") == COK_ECL_OK && vm->flags[0] &&
          !vm->flags[1]);
    CHECK(run_code(&game, &s, decoy, sizeof decoy, "") == COK_ECL_OK && vm->flags[0] &&
          !vm->flags[1]);
    CHECK(run_code(&game, &s, miss, sizeof miss, "") == COK_ECL_OK && !vm->flags[0] &&
          vm->flags[1]);

    /* DESTROY ITEMS 0x92: the magic sword only; b is selected and stays so. b
     * loses nothing, so its stats are not recomputed (AC, +0x18e, stays 77). */
    const uint8_t magic[] = {DQK_DESTROY_ITEMS, 0, 0x92, DQK_EXIT};
    vm->character = b->record;
    b->record[0x18e] = 77;
    CHECK(run_code(&game, &s, magic, sizeof magic, "") == COK_ECL_OK);
    CHECK(a->item_count == 3 && a->items[0][0x28] == 0x12 && a->items[2][0x28] == 0x14 &&
          vm->character == b->record && b->record[0x18e] == 77);

    /* DESTROY ITEMS 0x12: the plain sword, and the readied one (unreadied first,
     * no power), the decoy stays. */
    const uint8_t plain[] = {DQK_DESTROY_ITEMS, 0, 0x12, DQK_EXIT};
    CHECK(run_code(&game, &s, plain, sizeof plain, "") == COK_ECL_OK);
    CHECK(a->item_count == 1 && a->items[0][0x28] == 0x14 && a->items[0][0x32] == 0);
    CHECK(vm->character == b->record);

    /* A cursed readied item: "It's Cursed!", and it goes all the same, readied. */
    memset(item, 0, sizeof item);
    item[0x28] = 0x15;
    item[0x32] = 1;
    item[0x34] = 1;
    CHECK(cok_character_insert_item(a, 1, item));
    const uint8_t cursed[] = {DQK_DESTROY_ITEMS, 0, 0x15, DQK_EXIT};
    s.log[0] = '\0';
    CHECK(run_code(&game, &s, cursed, sizeof cursed, "") == COK_ECL_OK);
    CHECK(a->item_count == 1 && strstr(s.log, "It's Cursed!") != NULL);

    /* A readied item with a power (1, the mage's fifth-level spells): unreadied, its power taken off (86b8:16f7, part 50b): the
     * count (+0x17d) is the level's, 0 at ROLAND's level, and the item goes. */
    memset(item, 0, sizeof item);
    item[0x28] = 0x16;
    item[0x32] = 1;
    item[0x38] = 0x81;
    CHECK(cok_character_insert_item(a, 1, item));
    a->record[0x17d] = 7;
    const uint8_t powered[] = {DQK_DESTROY_ITEMS, 0, 0x16, DQK_EXIT};
    CHECK(run_code(&game, &s, powered, sizeof powered, "") == COK_ECL_OK);
    CHECK(game.error[0] == '\0' && a->item_count == 1 && a->record[0x17d] == 0 && vm->character == b->record);
    while (a->item_count > 0) cok_character_remove_item(a, 0);

    /* ROB on the selected member (all 0): money 265 kept 20 of 100 is 53 (the
     * other two coins 0), and the chance 0 keeps an item of weight 0x19 (+0x2c),
     * whose chance 50 lowers to 0. */
    memset(item, 0, sizeof item);
    item[0x28] = 0x17;
    item[0x2c] = 0x19;
    CHECK(cok_character_insert_item(a, 0, item));
    a->record[0x4c] = 265 & 0xff;
    a->record[0x4d] = 265 >> 8;
    a->record[0x4e] = a->record[0x4f] = a->record[0x50] = a->record[0x51] = 0;
    const uint8_t rob[] = {DQK_ROB, 0, 0, 0, 80, 0, 50, DQK_EXIT};
    vm->character = a->record;
    CHECK(run_code(&game, &s, rob, sizeof rob, "") == COK_ECL_OK);
    CHECK(a->record[0x4c] == 53 && a->record[0x4d] == 0 && a->item_count == 1);
    /* A readied item of power 1, alone: the chance 100 takes it, and its power goes off (part 50b:
     * the count 0 at the level, the item gone, no stop). */
    while (a->item_count > 0) cok_character_remove_item(a, 0);
    memset(item, 0, sizeof item);
    item[0x28] = 0x18;
    item[0x32] = 1;
    item[0x38] = 0x81;
    CHECK(cok_character_insert_item(a, 0, item));
    const uint8_t rob_all[] = {DQK_ROB, 0, 0, 0, 0, 0, 100, DQK_EXIT};
    a->record[0x17d] = 7;
    CHECK(run_code(&game, &s, rob_all, sizeof rob_all, "") == COK_ECL_OK);
    CHECK(game.error[0] == '\0' && a->item_count == 0 && a->record[0x17d] == 0);
    cok_adventure_close(&game);
}

/* PROGRAM (dqk 5f07:0baf, 0c8c, 2093:002d): 2 quits (as the camp's Exit does,
 * without its questions); 4-255 leave the view to be redrawn at the next CALL 1
 * (DS:b7f8) and Move mode as it was; 0 is the camp; 3 is
 * test_dark_queen_program_drain's. */
static void test_dark_queen_program(void)
{
    if (!have_dqk_assets()) {
        puts("adventure: DQKAssets not found; Dark Queen's PROGRAM not checked");
        return;
    }
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    cok_ecl *vm = &game.vm;
    const uint8_t view[] = {DQK_PROGRAM, 0, 4, DQK_EXIT};
    game.moving = true;
    vm->view_changed = false;
    CHECK(run_code(&game, &s, view, sizeof view, "") == COK_ECL_OK);
    CHECK(vm->view_changed && game.moving && !game.quit);
    const uint8_t high[] = {DQK_PROGRAM, 0, 255, DQK_EXIT};
    CHECK(run_code(&game, &s, high, sizeof high, "") == COK_ECL_OK && game.moving);
    /* 0 is the camp from the adventure (dqk_program0): with no party its
     * Exit From Game asks, Yes quits. */
    const uint8_t start[] = {DQK_PROGRAM, 0, 0, DQK_EXIT};
    CHECK(run_code(&game, &s, start, sizeof start, "EY") == COK_ECL_OK && game.quit);
    game.quit = false;
    const uint8_t quit[] = {DQK_PROGRAM, 0, 2, DQK_EXIT};
    CHECK(run_code(&game, &s, quit, sizeof quit, "") == COK_ECL_OK && game.quit);
    cok_adventure_close(&game);
}

/* FNV-1a over the screen's pixels: the overland checks compare whole screens. */
static uint32_t screen_digest(const cok_adventure *game)
{
    size_t n = (size_t)game->screen.units * 8 * (size_t)game->screen.height;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ game->screen.pixels[i]) * 16777619u;
    return h;
}

/* PROGRAM 0 from the overland, with Roland in the party: variables 0x22 0 and
 * 0x24 1 (the store to 0x22 makes mode 3, as eclplay's --set does), the big
 * picture 0xf0 (variable 0x3e) and the party's place at 5, 5. Begin, then the
 * screen after it: the camp's Begin draws the overland's frame, and 177e:1ad1
 * the screen as it was in mode 3 (the overland map again) and the place. With
 * 0x24 0 the place is not drawn and the map not again (the adventure's screen
 * stays). Each screen's digest is what dqk_program0.py's overland block shows
 * the original at its PRESS KEY (the second flow). Skipped without DQKAssets. */
static void test_dark_queen_program_overland(void)
{
    if (!have_dqk_assets()) {
        puts("adventure: DQKAssets not found; Dark Queen's PROGRAM 0 on the overland not checked");
        return;
    }
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    const uint8_t program[] = {DQK_PROGRAM, 0, 0, DQK_EXIT};
    const uint32_t expected[2] = {0x9117a627u, 0x93a29860u};
    for (unsigned i = 0; i < 2; ++i) {
        CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
        cok_ecl *vm = &game.vm;
        cok_character *a = dqk_member(&game, "ROLANDOF");
        CHECK(cok_party_add(&game.party, &cok_rules_dark_queen, a));
        vm->character = a->record;
        cok_ecl_store(vm, 0x22, 1);
        cok_ecl_store(vm, 0x22, 0);
        cok_ecl_store(vm, 0x24, i == 0 ? 1 : 0);
        cok_ecl_store(vm, 0x3e, 0xf0);
        cok_ecl_store(vm, 0x25, 5);
        cok_ecl_store(vm, 0x26, 5);
        CHECK(run_code(&game, &s, program, sizeof program, "B") == COK_ECL_OK);
        CHECK(screen_digest(&game) == expected[i]);
        cok_adventure_close(&game);
    }
}

/* LOAD FILES' wall set (6c70:1e30, DS:ca03; saved as the header's +9 by the save,
 * 604b:31a7): 1 is kept after a 0xff (none), 0 and 1 are stored as given. Skipped
 * without DQKAssets. */
static void test_dark_queen_wall_set(void)
{
    FILE *f = fopen("DQKAssets/DISK3/ECL.GLB", "rb");
    if (f == NULL) {
        puts("adventure: DQKAssets not found; Dark Queen's wall set not checked");
        return;
    }
    fclose(f);
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    const uint8_t one[] = {DQK_LOAD_FILES, 0, 2, 0, 1, DQK_EXIT};
    const uint8_t none[] = {DQK_LOAD_FILES, 0, 2, 0, 0xff, DQK_EXIT};
    const uint8_t zero[] = {DQK_LOAD_FILES, 0, 2, 0, 0, DQK_EXIT};
    CHECK(run_code(&game, &s, one, sizeof one, "") == COK_ECL_OK);
    CHECK(game.wall_ids[0] == 1);
    CHECK(run_code(&game, &s, none, sizeof none, "") == COK_ECL_OK);
    CHECK(game.wall_ids[0] == 1);
    CHECK(run_code(&game, &s, one, sizeof one, "") == COK_ECL_OK);
    CHECK(game.wall_ids[0] == 1);
    CHECK(run_code(&game, &s, zero, sizeof zero, "") == COK_ECL_OK);
    CHECK(game.wall_ids[0] == 0);
    cok_adventure_close(&game);
}

/* The Dark Queen's ECL bytes for the party opcodes (rules_dark_queen.c's table: each
 * byte its own meaning): LOAD CHARACTER 0x0a, FIND NPC 0x37, WHO 0x39, ADD EP 0x41. */
enum {
    DQK_LOAD_CHARACTER = 0x0a,
    DQK_FIND_NPC = 0x37,
    DQK_WHO = 0x39,
    DQK_ADD_EP = 0x41,
};

/* A Dark Queen character for the party: its name (+0x68), whether it can act
 * (+0x18b) and its seven class levels (+0xa5). */
static cok_character *queen_member(const char *name, uint8_t active, const uint8_t levels[7])
{
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    memcpy(c->record + 0x68, name, strlen(name) + 1);
    c->record[0x18b] = active;
    memcpy(c->record + 0xa5, levels, 7);
    return c;
}

static uint32_t queen_experience(const uint8_t *c)
{
    return (uint32_t)c[0x44] | (uint32_t)c[0x45] << 8 | (uint32_t)c[0x46] << 16 |
           (uint32_t)c[0x47] << 24;
}

static void set_queen_experience(uint8_t *c, uint32_t experience)
{
    for (int i = 0; i < 4; ++i) c[0x44 + i] = (uint8_t)(experience >> (8 * i));
}

/* How many times text appears in log (the script's log: "kind: text;" per line). */
static unsigned count_text(const char *log, const char *text)
{
    unsigned n = 0;
    for (const char *at = log; (at = strstr(at, text)) != NULL; at += strlen(text)) ++n;
    return n;
}

/* PROGRAM 3 (dqk 5f07:0c58, 78e4:17dd, part 48a): one level drained of the selected member, then the tail (view_changed,
 * Move mode as it was). Nobody selected does the tail alone; LOAD CHARACTER's change is undone before PROGRAM, so the
 * member selected before it is drained, not the one LOAD CHARACTER chose; a fighter of level 1 with 100 experience and
 * 5 hit points dies at once, base hit points down one each drain; 1 hit point at level 5 collapses each time. */
static void test_dark_queen_program_drain(void)
{
    if (!have_dqk_assets()) {
        puts("adventure: DQKAssets not found; Dark Queen's PROGRAM 3 not checked");
        return;
    }
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    cok_ecl *vm = &game.vm;
    const uint8_t fighter5[7] = {0, 0, 5, 0, 0, 0, 0}, fighter1[7] = {0, 0, 1, 0, 0, 0, 0};
    cok_character *f = queen_member("Fi", 1, fighter5), *g = queen_member("Gu", 1, fighter1),
                  *h = queen_member("Ha", 1, fighter1), *k = queen_member("Ka", 1, fighter5);
    CHECK(cok_party_add(&game.party, &cok_rules_dark_queen, f) &&
          cok_party_add(&game.party, &cok_rules_dark_queen, g) &&
          cok_party_add(&game.party, &cok_rules_dark_queen, h) &&
          cok_party_add(&game.party, &cok_rules_dark_queen, k));
    /* Constitution 14 (+0x81, 0 a bonus) and most hit points 40 (+0x89): the drain keeps the member alive while it has some. */
    f->record[0x81] = g->record[0x81] = h->record[0x81] = k->record[0x81] = 14;
    f->record[0x89] = g->record[0x89] = h->record[0x89] = k->record[0x89] = 40;
    f->record[0x198] = 40;
    const uint8_t drain[] = {DQK_PROGRAM, 0, 3, DQK_EXIT};
    uint8_t copy[sizeof f->record];
    vm->mode = 4;
    /* Nobody selected: the tail only. */
    vm->character = NULL;
    game.moving = true;
    vm->view_changed = false;
    memcpy(copy, f->record, sizeof copy);
    CHECK(run_code(&game, &s, drain, sizeof drain, "") == COK_ECL_OK);
    CHECK(vm->view_changed && game.moving && memcmp(copy, f->record, sizeof copy) == 0);
    CHECK(count_text(s.log, "gets drained") == 0);
    /* A fighter of level 5 selected: drained to 4, the level it was before in +0x9e + 2 (0xa0). */
    vm->character = f->record;
    game.moving = true;
    vm->view_changed = false;
    CHECK(run_code(&game, &s, drain, sizeof drain, "") == COK_ECL_OK);
    CHECK(f->record[0xa7] == 4 && f->record[0xa0] == 5 && f->record[0x64] == 0);
    CHECK(count_text(s.log, "gets drained") == 1 && vm->view_changed && game.moving);
    /* LOAD CHARACTER 1 (g) and PROGRAM 3: the restored selection (f) is drained, not g. */
    uint8_t g_before[sizeof g->record];
    memcpy(g_before, g->record, sizeof g_before);
    const uint8_t pick[] = {DQK_LOAD_CHARACTER, 0, 1, DQK_PROGRAM, 0, 3, DQK_EXIT};
    CHECK(run_code(&game, &s, pick, sizeof pick, "") == COK_ECL_OK);
    CHECK(f->record[0xa7] == 3 && memcmp(g_before, g->record, sizeof g_before) == 0);
    CHECK(count_text(s.log, "gets drained") == 1);
    /* A fighter of level 1 with 100 experience and 5 hit points, base 5: dies at the first drain (none left) and says so
     * at each PROGRAM 3; the base hit points come down a point a drain (4 after the first, 3 after the second). With no level
     * left the experience is 0x40000000 (half of level 0xff's need); the level and the experience before stay. */
    for (int i = 0; i < 2; ++i) {
        cok_character *m = i == 0 ? g : h;
        set_queen_experience(m->record, 100);
        m->record[0x198] = m->record[0x89] = m->record[0xc0] = 5;
    }
    vm->character = g->record;
    CHECK(run_code(&game, &s, drain, sizeof drain, "") == COK_ECL_OK);
    CHECK(g->record[0x64] == 8 && g->record[0xa7] == 0 && queen_experience(g->record) == 0 && g->record[0xc0] == 4);
    CHECK(g->record[0xa0] == 1 && g->record[0x48] == 100 && g->record[0xbe] == 5 && g->record[0x198] == 0);
    CHECK(count_text(s.log, "gets drained") == 1 && count_text(s.log, "dies from draining") == 1);
    vm->character = h->record;
    const uint8_t twice[] = {DQK_PROGRAM, 0, 3, DQK_PROGRAM, 0, 3, DQK_EXIT};
    CHECK(run_code(&game, &s, twice, sizeof twice, "") == COK_ECL_OK);
    CHECK(h->record[0x64] == 8 && h->record[0xa7] == 0 && queen_experience(h->record) == 0x40000000);
    CHECK(h->record[0x48] == 100 && h->record[0x49] == 0 && h->record[0x4a] == 0 && h->record[0x4b] == 0);
    CHECK(h->record[0xc0] == 3 && h->record[0xa0] == 1 && h->record[0xbe] == 5 && h->record[0x198] == 0);
    CHECK(count_text(s.log, "gets drained") == 2 && count_text(s.log, "dies from draining") == 2);
    CHECK(vm->view_changed && game.moving);
    /* One hit point at level 5: collapses (status 4), and the second PROGRAM 3 says so again. */
    k->record[0x198] = 1;
    vm->character = k->record;
    CHECK(run_code(&game, &s, twice, sizeof twice, "") == COK_ECL_OK);
    CHECK(k->record[0x64] == 4 && k->record[0xa7] == 3 && count_text(s.log, "collapses from draining") == 2);
    cok_adventure_close(&game);
}

/* The milliseconds of each delay (the game's delay hook). */
static unsigned last_delay;

static void record_delay(cok_adventure *game, unsigned ms, void *context)
{
    (void)game;
    (void)context;
    last_delay = ms;
}

/* The party list's pixels (the Dark Queen's screen, rows 8-103 and columns 136-311),
 * copied out, or blanked. */
enum { LIST_ROW = 8, LIST_COL = 136, LIST_ROWS = 96, LIST_COLS = 176 };

static void party_list_pixels(const cok_picture *p, uint8_t *out)
{
    for (int y = 0; y < LIST_ROWS; ++y)
        memcpy(out + (size_t)y * LIST_COLS, p->pixels + (size_t)(LIST_ROW + y) * 320 + LIST_COL,
               LIST_COLS);
}

static void blank_party_list(cok_picture *p)
{
    for (int y = 0; y < LIST_ROWS; ++y)
        memset(p->pixels + (size_t)(LIST_ROW + y) * 320 + LIST_COL, 0, LIST_COLS);
}

/* The ECL's text window (cells 1-38 by 17-22), its pixels copied out, or blanked. */
enum { WINDOW_BYTES = 6 * 8 * 38 * 8 };

static void window_pixels(const cok_picture *p, uint8_t *out)
{
    for (int y = 0; y < 6 * 8; ++y)
        memcpy(out + (size_t)y * 38 * 8, p->pixels + (size_t)(17 * 8 + y) * 320 + 8, 38 * 8);
}

static void clear_window(cok_picture *p)
{
    for (int y = 17 * 8; y < 23 * 8; ++y) memset(p->pixels + (size_t)y * 320 + 8, 0, 38 * 8);
}

/* Whether any pixel of the bottom bar (rows 186-199) is set. */
static bool bar_drawn(const cok_picture *p)
{
    for (int y = 186; y < 200; ++y)
        for (int x = 0; x < 320; ++x)
            if (p->pixels[(size_t)y * 320 + (size_t)x] != 0) return true;
    return false;
}

/* dqk 6c70:2719 (ADD EP), 6c70:2fe0 (WHO) and 6c70:31e8 (FIND NPC) on a party of
 * four: AB and CD with two class levels each, EF which cannot act, GH with none.
 * ADD EP gives the points times 100 divided among the classes, to the selected
 * member or each that can act, in colour 7; with no class, the division leaves
 * 0xffffffff. WHO's prompt is the game's replacement for one of its own. FIND NPC
 * finds a member by name with the NPC bit (+0x9b), its position, 0x80 more when it
 * cannot act, 0xff for none. Skipped without DQKAssets. */
static void test_dark_queen_party(void)
{
    FILE *f = fopen("DQKAssets/DISK3/ECL.GLB", "rb");
    if (f == NULL) {
        puts("adventure: DQKAssets not found; Dark Queen's party opcodes not checked");
        return;
    }
    fclose(f);
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    cok_ecl *vm = &game.vm;
    const uint8_t two[7] = {2, 0, 1, 0, 0, 0, 0}, none[7] = {0};
    const uint8_t one[7] = {1, 0, 1, 0, 0, 0, 0};
    cok_character *a = queen_member("Ab", 1, two), *b = queen_member("CD", 1, one),
                  *c = queen_member("EF", 0, one), *d = queen_member("GH", 1, none);
    CHECK(cok_party_add(&game.party, &cok_rules_dark_queen, a) &&
          cok_party_add(&game.party, &cok_rules_dark_queen, b) &&
          cok_party_add(&game.party, &cok_rules_dark_queen, c) &&
          cok_party_add(&game.party, &cok_rules_dark_queen, d));
    /* ADD EP 0 (selected: AB) with 3 points: 300 over two classes. The text is in
     * colour 7, not Champions' 10 (the window's colours). */
    const uint8_t one_ep[] = {DQK_LOAD_CHARACTER, 0, 0, DQK_ADD_EP, 0, 0, 2, 0x03, 0x00,
                              DQK_EXIT};
    CHECK(run_code(&game, &s, one_ep, sizeof one_ep, "") == COK_ECL_OK);
    CHECK(queen_experience(a->record) == 150 && queen_experience(b->record) == 0);
    CHECK(strcmp(s.log, "print: Congratulations Ab gains experience!;") == 0);
    bool used[256];
    window_colours(&game.screen, used);
    CHECK(used[7] && !used[10]);
    /* ADD EP 1 (the party) with 257 points: each that can act gains 12850 (two
     * classes), EF cannot and is passed over, and GH can act but has no class:
     * its division leaves 0xffffffff. The party's list is drawn again after it
     * (6c70:2828): blanked before, it is the list drawn fresh after. */
    a->record[0x44] = b->record[0x44] = 0;
    const uint8_t all_ep[] = {DQK_ADD_EP, 0, 1, 2, 0x01, 0x01, DQK_EXIT};
    static uint8_t drawn[LIST_ROWS * LIST_COLS], fresh[LIST_ROWS * LIST_COLS];
    blank_party_list(&game.screen);
    CHECK(run_code(&game, &s, all_ep, sizeof all_ep, "") == COK_ECL_OK);
    CHECK(queen_experience(a->record) == 12850 && queen_experience(b->record) == 12850 &&
          queen_experience(c->record) == 0 && queen_experience(d->record) == 0xffffffffu);
    CHECK(strcmp(s.log, "print: Congratulations the party gains experience!;") == 0);
    party_list_pixels(&game.screen, drawn);
    blank_party_list(&game.screen);
    cok_adventure_party(&game);
    party_list_pixels(&game.screen, fresh);
    CHECK(memcmp(drawn, fresh, sizeof drawn) == 0);
    bool listed = false;
    for (size_t i = 0; i < sizeof drawn; ++i) listed = listed || drawn[i] != 0;
    CHECK(listed);
    /* The selected member with no class divides by zero: the software division
     * leaves 0xffffffff, which the experience adds (a drop of one, no error). */
    d->record[0x18b] = 1;
    const uint8_t zero_ep[] = {DQK_LOAD_CHARACTER, 0, 3, DQK_ADD_EP, 0, 0, 2, 10, 0,
                               DQK_EXIT};
    d->record[0x44] = d->record[0x45] = d->record[0x46] = d->record[0x47] = 0;
    CHECK(run_code(&game, &s, zero_ep, sizeof zero_ep, "") == COK_ECL_OK);
    CHECK(queen_experience(d->record) == 0xffffffffu);
    /* WHO: down to CD and select it. */
    const uint8_t who[] = {DQK_WHO, 0x80, 0, DQK_EXIT};
    CHECK(run_code(&game, &s, who, sizeof who, "\x01Ps") == COK_ECL_OK);
    CHECK(vm->character == b->record);
    /* WHO's pick draws its bottom bar (dqk 1bdb:1997): the bar cleared, it is drawn
     * again by the pick, before its keys. */
    for (int y = 186; y < 200; ++y)
        memset(game.screen.pixels + (size_t)y * 320, 0, 320);
    CHECK(run_code(&game, &s, who, sizeof who, "\x01Ps") == COK_ECL_OK);
    CHECK(bar_drawn(&game.screen));
    /* End and Home move the pick too (its table at 76b8:3c12): from AB, End to CD and
     * to EF, Home back to CD, then S picks CD (the log's name: the run's LOAD CHARACTER
     * is undone at its exit, as the selection is). */
    const uint8_t who_here[] = {DQK_LOAD_CHARACTER, 0, 0, DQK_WHO, 0x80, 0, DQK_EXIT};
    CHECK(run_code(&game, &s, who_here, sizeof who_here, "\x01O\x01O\x01Gs") == COK_ECL_OK);
    CHECK(strstr(s.log, "who: CD;") != NULL);
    const char *prompt = "who will attempt to disarm the trap?";
    CHECK(strcmp(cok_rules_who_prompt(&cok_rules_dark_queen, prompt),
                 "Who will try to disarm?") == 0);
    CHECK(cok_rules_who_prompt(&cok_rules_champions, prompt) == prompt);
    /* FIND NPC: the name "AB" (case-blind) with bit 7 of +0x9b, into variable 0x100
     * (ECL address 0x0100). None has it yet. The variable's own type is a byte's (1), but the
     * name's type is the store's width (6c70:329a, DS:b216): 0x101 is set to 0 with it. */
    const uint8_t find[] = {DQK_FIND_NPC, 0x80, 3, 0x04, 0x20, 0x00, 1, 0x00, 0x01, DQK_EXIT};
    cok_ecl_store(vm, 0x101, 7);
    CHECK(run_code(&game, &s, find, sizeof find, "") == COK_ECL_OK &&
          cok_ecl_load_var(vm, 0x100) == 0xff && cok_ecl_load_var(vm, 0x101) == 0);
    a->record[0x9b] = 0x80;
    CHECK(run_code(&game, &s, find, sizeof find, "") == COK_ECL_OK &&
          cok_ecl_load_var(vm, 0x100) == 0);
    /* EF is found at 2 with bit 7, and it cannot act: 0x82. */
    c->record[0x9b] = 0x80;
    const uint8_t find_ef[] = {DQK_FIND_NPC, 0x80, 3, 0x14, 0x60, 0x00, 2, 0x00, 0x01,
                               DQK_EXIT}; /* "EF": codes 5 and 6 */
    CHECK(run_code(&game, &s, find_ef, sizeof find_ef, "") == COK_ECL_OK &&
          cok_ecl_load_var(vm, 0x100) == 0x82);
    /* A selected member that cannot act (EF) gains nothing and says nothing, but the
     * cursor is set first (6c70:2755, before its test at 2844). A PRINT before it leaves
     * the cursor at cell 2; the PRINT after it (no clear) then lands on cell 1 only if
     * ADD EP set the cursor back to (1, 0x11). So the window matches a lone PRINT 9. */
    const uint8_t lone[] = {DQK_PRINT, 0, 9, DQK_EXIT};
    const uint8_t around[] = {DQK_PRINT, 0, 7, DQK_LOAD_CHARACTER, 0, 2, DQK_ADD_EP, 0, 0, 2,
                              10, 0, DQK_PRINT, 0, 9, DQK_EXIT};
    static uint8_t alone_window[WINDOW_BYTES], around_window[WINDOW_BYTES];
    clear_window(&game.screen);
    CHECK(run_code(&game, &s, lone, sizeof lone, "") == COK_ECL_OK);
    window_pixels(&game.screen, alone_window);
    clear_window(&game.screen);
    CHECK(run_code(&game, &s, around, sizeof around, "") == COK_ECL_OK &&
          queen_experience(c->record) == 0 && strcmp(s.log, "print: 7;print: 9;") == 0);
    window_pixels(&game.screen, around_window);
    CHECK(memcmp(alone_window, around_window, sizeof alone_window) == 0);
    /* May-train (+0xcd, 177e:1fe5): Ab's class 2 is at level 1, its need for 2 is 2001
     * (class 0's, for 3, is 7500, further off). One short of it, Ab may not train; with
     * a share of 50 (one point, two classes) it may. */
    char error[300];
    int32_t need;
    CHECK(cok_queen_experience(&cok_rules_dark_queen, a->record, 2, 2, &need, error,
                               sizeof error));
    set_queen_experience(a->record, (uint32_t)need - 1);
    a->record[0xcd] = 1;
    const uint8_t no_share[] = {DQK_LOAD_CHARACTER, 0, 0, DQK_ADD_EP, 0, 0, 2, 0, 0, DQK_EXIT};
    CHECK(run_code(&game, &s, no_share, sizeof no_share, "") == COK_ECL_OK &&
          a->record[0xcd] == 0);
    const uint8_t one_point[] = {DQK_LOAD_CHARACTER, 0, 0, DQK_ADD_EP, 0, 0, 2, 1, 0,
                                 DQK_EXIT};
    CHECK(run_code(&game, &s, one_point, sizeof one_point, "") == COK_ECL_OK &&
          queen_experience(a->record) >= (uint32_t)need && a->record[0xcd] == 1);
    /* ADD EP's pause is variable 0x12 as it is now, 100 ms times (1a62:0949), not the
     * speed the game loaded (4 here): 2 is 200 ms. */
    game.hooks.delay = record_delay;
    cok_ecl_store(vm, 0x12, 2);
    CHECK(run_code(&game, &s, one_point, sizeof one_point, "") == COK_ECL_OK && last_delay == 200);
    cok_adventure_close(&game);
}

/* A Dark Queen saved game's variable 0x12 (the speed) is the game's speed once it
 * is loaded (load_saved: the mirror set_speed keeps, which the shared waits read).
 * Skipped without DQKAssets. */
static void test_dark_queen_load_speed(void)
{
    static uint8_t save[1 << 16];
    FILE *f = fopen("DQKAssets/SAVE/SAVGAMA.QSV", "rb");
    if (f == NULL) {
        puts("adventure: DQKAssets not found; Dark Queen's load speed not checked");
        return;
    }
    size_t size = fread(save, 1, sizeof save, f);
    fclose(f);
    save[0x11] = 0; /* variable 0x12: the variables' byte n - 1 is variable n */
    char dir[512];
    CHECK(test_temp_dir(dir, sizeof dir, "cok_dq_speed") != NULL);
    char path[600];
    snprintf(path, sizeof path, "%s/SAVGAMA.QSV", dir);
    write_file(path, save, size);
    static cok_adventure game;
    script s = {0};
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_dark_queen, "DQKAssets", &keys, &hooks));
    game.speed = 4;
    CHECK(cok_adventure_load_file(&game, path));
    CHECK(cok_ecl_load_var(&game.vm, 0x12) == 0 && game.speed == 0);
    cok_adventure_close(&game);
    CHECK(remove(path) == 0 && rmdir(dir) == 0);
}

int main(void)
{
    test_clock();
    test_dark_queen_clock();
    test_dark_queen_clock_stops();
    test_dark_queen_party_opcodes();
    test_dark_queen_item_opcodes();
    test_dark_queen_program();
    test_dark_queen_program_drain();
    test_dark_queen_program_overland();
    test_play();
    test_step_sounds();
    test_opcode_sounds();
    test_area();
    test_party();
    test_doors();
    test_load_stats();
    test_overland();
    test_resume();
    test_opcodes();
    test_portrait();
    test_display();
    test_view_redraw();
    test_dark_queen_journal();
    test_dark_queen_ask();
    test_dark_queen_view_modes();
    test_dark_queen_view_square();
    test_dark_queen_wall_set();
    test_dark_queen_party();
    test_dark_queen_load_speed();
    puts("adventure tests passed");
    return 0;
}
