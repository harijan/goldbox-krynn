#include "companion.h"

#include "camp.h"
#include "dark_queen.h"
#include "magic.h"
#include "queen_camp.h"
#include "queen_levels.h"
#include "train.h"
#include "treasure.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum {
    W = COK_COMPANION_WIDTH,
    H = COK_COMPANION_HEIGHT,
    CELL = 6,       /* A character's cell across, */
    LINE = 9,       /* and a line of text down. */
    LEFT = 1,       /* The text's left edge. */
    COLUMNS = 33,
    SPELL_ROWS = 27,
    BAR = 40,              /* A member's hit points' bar across. */
    STATUS = 2 * LINE + 3, /* The status lines under the map. */
};

enum {
    BLACK, BLUE, GREEN, CYAN, RED, MAGENTA, BROWN, GREY, DARK, BRIGHT_BLUE, BRIGHT_GREEN,
    BRIGHT_CYAN, BRIGHT_RED, BRIGHT_MAGENTA, YELLOW, WHITE,
};

/* 5 by 7 characters 0x20-0x7e: five columns each, the top row in bit 0. */
static const uint8_t font[95][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5f, 0x00, 0x00}, {0x00, 0x07, 0x00, 0x07, 0x00},
    {0x14, 0x7f, 0x14, 0x7f, 0x14}, {0x24, 0x2a, 0x7f, 0x2a, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62},
    {0x36, 0x49, 0x55, 0x22, 0x50}, {0x00, 0x05, 0x03, 0x00, 0x00}, {0x00, 0x1c, 0x22, 0x41, 0x00},
    {0x00, 0x41, 0x22, 0x1c, 0x00}, {0x14, 0x08, 0x3e, 0x08, 0x14}, {0x08, 0x08, 0x3e, 0x08, 0x08},
    {0x00, 0x50, 0x30, 0x00, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08}, {0x00, 0x60, 0x60, 0x00, 0x00},
    {0x20, 0x10, 0x08, 0x04, 0x02}, {0x3e, 0x51, 0x49, 0x45, 0x3e}, {0x00, 0x42, 0x7f, 0x40, 0x00},
    {0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4b, 0x31}, {0x18, 0x14, 0x12, 0x7f, 0x10},
    {0x27, 0x45, 0x45, 0x45, 0x39}, {0x3c, 0x4a, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03},
    {0x36, 0x49, 0x49, 0x49, 0x36}, {0x06, 0x49, 0x49, 0x29, 0x1e}, {0x00, 0x36, 0x36, 0x00, 0x00},
    {0x00, 0x56, 0x36, 0x00, 0x00}, {0x08, 0x14, 0x22, 0x41, 0x00}, {0x14, 0x14, 0x14, 0x14, 0x14},
    {0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x51, 0x09, 0x06}, {0x32, 0x49, 0x79, 0x41, 0x3e},
    {0x7e, 0x11, 0x11, 0x11, 0x7e}, {0x7f, 0x49, 0x49, 0x49, 0x36}, {0x3e, 0x41, 0x41, 0x41, 0x22},
    {0x7f, 0x41, 0x41, 0x22, 0x1c}, {0x7f, 0x49, 0x49, 0x49, 0x41}, {0x7f, 0x09, 0x09, 0x09, 0x01},
    {0x3e, 0x41, 0x49, 0x49, 0x7a}, {0x7f, 0x08, 0x08, 0x08, 0x7f}, {0x00, 0x41, 0x7f, 0x41, 0x00},
    {0x20, 0x40, 0x41, 0x3f, 0x01}, {0x7f, 0x08, 0x14, 0x22, 0x41}, {0x7f, 0x40, 0x40, 0x40, 0x40},
    {0x7f, 0x02, 0x0c, 0x02, 0x7f}, {0x7f, 0x04, 0x08, 0x10, 0x7f}, {0x3e, 0x41, 0x41, 0x41, 0x3e},
    {0x7f, 0x09, 0x09, 0x09, 0x06}, {0x3e, 0x41, 0x51, 0x21, 0x5e}, {0x7f, 0x09, 0x19, 0x29, 0x46},
    {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7f, 0x01, 0x01}, {0x3f, 0x40, 0x40, 0x40, 0x3f},
    {0x1f, 0x20, 0x40, 0x20, 0x1f}, {0x3f, 0x40, 0x38, 0x40, 0x3f}, {0x63, 0x14, 0x08, 0x14, 0x63},
    {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43}, {0x00, 0x7f, 0x41, 0x41, 0x00},
    {0x02, 0x04, 0x08, 0x10, 0x20}, {0x00, 0x41, 0x41, 0x7f, 0x00}, {0x04, 0x02, 0x01, 0x02, 0x04},
    {0x40, 0x40, 0x40, 0x40, 0x40}, {0x00, 0x01, 0x02, 0x04, 0x00}, {0x20, 0x54, 0x54, 0x54, 0x78},
    {0x7f, 0x48, 0x44, 0x44, 0x38}, {0x38, 0x44, 0x44, 0x44, 0x20}, {0x38, 0x44, 0x44, 0x48, 0x7f},
    {0x38, 0x54, 0x54, 0x54, 0x18}, {0x08, 0x7e, 0x09, 0x01, 0x02}, {0x0c, 0x52, 0x52, 0x52, 0x3e},
    {0x7f, 0x08, 0x04, 0x04, 0x78}, {0x00, 0x44, 0x7d, 0x40, 0x00}, {0x20, 0x40, 0x44, 0x3d, 0x00},
    {0x7f, 0x10, 0x28, 0x44, 0x00}, {0x00, 0x41, 0x7f, 0x40, 0x00}, {0x7c, 0x04, 0x18, 0x04, 0x78},
    {0x7c, 0x08, 0x04, 0x04, 0x78}, {0x38, 0x44, 0x44, 0x44, 0x38}, {0x7c, 0x14, 0x14, 0x14, 0x08},
    {0x08, 0x14, 0x14, 0x18, 0x7c}, {0x7c, 0x08, 0x04, 0x04, 0x08}, {0x48, 0x54, 0x54, 0x54, 0x20},
    {0x04, 0x3f, 0x44, 0x40, 0x20}, {0x3c, 0x40, 0x40, 0x20, 0x7c}, {0x1c, 0x20, 0x40, 0x20, 0x1c},
    {0x3c, 0x40, 0x30, 0x40, 0x3c}, {0x44, 0x28, 0x10, 0x28, 0x44}, {0x0c, 0x50, 0x50, 0x50, 0x3c},
    {0x44, 0x64, 0x54, 0x4c, 0x44}, {0x00, 0x08, 0x36, 0x41, 0x00}, {0x00, 0x00, 0x7f, 0x00, 0x00},
    {0x00, 0x41, 0x36, 0x08, 0x00}, {0x08, 0x04, 0x08, 0x10, 0x08},
};

/* Drawing. */

static void fill(cok_companion *c, int x, int y, int w, int h, uint8_t colour)
{
    for (int j = y < 0 ? 0 : y; j < y + h && j < H; ++j)
        for (int i = x < 0 ? 0 : x; i < x + w && i < W; ++i) c->pixels[j * W + i] = colour;
}

/* Text from column (of COLUMNS) at pixel row y, cut at the panel's edge. */
static void put(cok_companion *c, int column, int y, uint8_t colour, const char *format, ...)
{
    char text[128];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    for (int i = 0; text[i] != '\0' && column + i < COLUMNS; ++i) {
        unsigned ch = (unsigned char)text[i];
        if (ch < 0x20 || ch > 0x7e) ch = '?';
        for (int x = 0; x < 5; ++x)
            for (int bit = 0; bit < 7; ++bit)
                if (font[ch - 0x20][x] >> bit & 1)
                    fill(c, LEFT + (column + i) * CELL + x, y + bit, 1, 1, colour);
    }
}

static void hit(cok_companion *c, int x, int y, int w, int h, cok_companion_action action, int a,
                int b)
{
    if (c->hit_count == COK_COMPANION_HITS) return;
    c->hits[c->hit_count++] = (cok_companion_hit){(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h,
                                                  action, (int16_t)a, (int16_t)b};
}

/* A button: its text on a lighter ground. */
static void button(cok_companion *c, int column, int y, const char *text, bool on,
                   cok_companion_action action, int a, int b)
{
    int w = (int)strlen(text) * CELL + 1;
    fill(c, LEFT + column * CELL - 1, y - 1, w, LINE, on ? BLUE : DARK);
    put(c, column, y, on ? WHITE : GREY, "%s", text);
    if (on) hit(c, LEFT + column * CELL - 1, y - 1, w, LINE, action, a, b);
}

/* The game. */

static bool dark_queen(const cok_rules *rules)
{
    return rules->drawing == COK_DRAWING_DARK_QUEEN;
}

static uint8_t byte_of(const cok_adventure *game, const uint8_t *r, cok_field f)
{
    return cok_field_u8(cok_game_rules(game)->character, r, f);
}

/* The party's members, without the monsters listed after them. */
static size_t party_size(const cok_adventure *game)
{
    size_t size = cok_ecl_var(&game->vm, COK_VAR_PARTY_SIZE);
    if (size > game->party.count) size = game->party.count;
    return size > COK_PARTY_MAX ? COK_PARTY_MAX : size;
}

static bool in_3d(const cok_adventure *game)
{
    const cok_ecl *vm = &game->vm;
    return vm->mode != 0 && vm->mode != 3 && cok_ecl_var(vm, COK_VAR_3D) != 0 &&
           (!dark_queen(cok_game_rules(game)) || game->view.geo != NULL);
}

static const char *effect_name(const cok_rules *rules, uint8_t id, char out[41])
{
    return dark_queen(rules) ? cok_dark_queen_effect_text(id)
                             : cok_magic_effect_text(rules, id, out);
}

/* The named effects of character in a line of size, each with the time it
 * has left (none for one that does not end), "..." where one does not fit;
 * empty for none. */
static void effects_line(const cok_adventure *game, const cok_character *character, char *line,
                         size_t size)
{
    size_t used = 0;
    line[0] = '\0';
    for (const cok_effect *e = character->effects; e != NULL; e = e->next) {
        char buffer[41], one[64], left[12] = "";
        const char *name = effect_name(cok_game_rules(game), e->id, buffer);
        if (name == NULL) continue;
        while (*name == ' ') ++name;
        if (e->duration >= 60) snprintf(left, sizeof left, " %uh", e->duration / 60u);
        else if (e->duration > 0) snprintf(left, sizeof left, " %um", (unsigned)e->duration);
        int n = snprintf(one, sizeof one, "%s%s%s", used > 0 ? ", " : "", name, left);
        if (used + (size_t)n + 4 > size) {
            /* The first is cut to fit; a later one is left out. */
            snprintf(line + used, size - used, "%.*s...", used == 0 ? (int)size - 4 : 0, one);
            return;
        }
        memcpy(line + used, one, (size_t)n + 1);
        used += (size_t)n;
    }
}

void cok_companion_experience(const cok_rules *rules, const uint8_t *c, int32_t *need, bool *may)
{
    const cok_character_layout *L = rules->character;
    int32_t xp = (int32_t)cok_field_u32(L, c, COK_FIELD_EXPERIENCE);
    *need = 0;
    *may = false;
    for (unsigned k = 0; k < cok_field_count(L, COK_FIELD_CLASS_LEVEL); ++k) {
        int level = cok_field_s8_at(L, c, COK_FIELD_CLASS_LEVEL, k);
        int32_t asks;
        if (level <= 0) continue;
        if (dark_queen(rules)) {
            /* As 177e:1fe5 (cok_queen_may_train) goes through them. */
            char error[200];
            if (level >= 0x28 ||
                !cok_queen_experience(rules, c, (unsigned)level + 1, k, &asks, error, sizeof error))
                continue;
            unsigned race = (unsigned)(c[0x58] | c[0x59] << 8);
            if (!(k == 1 && c[0x19a] == 3) &&
                cok_data_held(rules->data, 0x17dc + (long)race * 7 + k) <= level)
                continue;
        } else {
            uint8_t row;
            bool at = false;
            if (!cok_train_at_limit(rules, c, k, level, &at) || at || !cok_train_row(c, rules, k, &row) ||
                (rules->combat.may_train && level >= 0x12) ||
                !cok_train_experience(rules, row, level + 1, &asks))
                continue;
        }
        if (asks <= 0) continue;
        if (xp >= asks) *may = true;
        if (*need == 0 || asks < *need) *need = asks;
    }
}

/* The map. */

/* How a wall type looks: more of the map's sides of that type open than
 * not is a door or an arch; else an open one passes for the wall it looks
 * like, and is drawn as one until the party has been on both sides. */
static void door_types(const cok_view *view, bool door[16])
{
    int open[16] = {0}, shut[16] = {0};
    int width = (int)cok_explored_width(view), height = (int)cok_explored_height(view);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            for (unsigned dir = 0; dir < 8; dir += 2) {
                unsigned type = cok_view_wall(view, dir, x, y) & 15u;
                if (type == 0) continue;
                if (cok_view_passage(view, dir, x, y) != 0) ++open[type];
                else ++shut[type];
            }
    for (unsigned t = 0; t < 16; ++t) door[t] = open[t] > shut[t];
}

/* Where to start showing size squares of which room fit, about at. */
static int window_start(int at, int size, int room)
{
    int start = at - room / 2;
    if (start > size - room) start = size - room;
    return start < 0 ? 0 : start;
}

/* Resting. */

typedef struct {
    unsigned steps;
    bool strange;
} trial_run;

/* A script that goes on for ever is stopped. */
static void trial_step(cok_ecl *vm, void *context)
{
    trial_run *run = context;
    if (++run->steps <= 2000) return;
    run->strange = true;
    vm->abort = true;
}

static void trial_opcode(cok_ecl *vm, void *context)
{
    trial_run *run = context;
    switch (cok_ecl_meaning(vm)) {
    case COK_ECL_EXIT: case COK_ECL_RETURN: case COK_ECL_CLEAR_EXIT: case COK_ECL_PRINT:
    case COK_ECL_PRINTCLEAR: case COK_ECL_PRINT_RETURN: case COK_ECL_PICTURE: case COK_ECL_DELAY:
    case COK_ECL_CLEAR_BOX: case COK_ECL_NOTHING: return;
    default: /* a fight, a question, another block: only camping there tells */
        run->strange = true;
        vm->abort = true;
    }
}

static cok_companion_rest rest_of(const cok_ecl *vm)
{
    unsigned every = cok_ecl_var(vm, COK_VAR_REST_EVERY),
             chance = cok_ecl_var(vm, COK_VAR_REST_CHANCE);
    cok_companion_rest rest = {COK_COMPANION_REST_RISK, every * 5, chance};
    if (every == 0 || chance == 0) rest.kind = COK_COMPANION_REST_SAFE;
    else if (every == 1 && chance >= 100) rest.kind = COK_COMPANION_REST_NEVER;
    return rest;
}

cok_companion_rest cok_companion_rest_on(const cok_adventure *game, cok_ecl *trial, int x, int y)
{
    const cok_ecl *vm = &game->vm;
    const cok_companion_rest unknown = {COK_COMPANION_REST_UNKNOWN, 0, 0};
    /* In camp the script has run, and may have changed what it reads. */
    if (vm->mode == 2) return rest_of(vm);
    if (vm->size == 0) return unknown;
    *trial = *vm;
    trial_run run = {0, false};
    uint8_t record[COK_CHARACTER_MAX] = {0};
    if (vm->character != NULL) {
        memcpy(record, vm->character, vm->rules->character->size);
        trial->character = record;
    }
    trial->saved_character = NULL;
    trial->restore_character = false;
    trial->hooks = (cok_ecl_hooks){.opcode = trial_opcode, .trace = trial_step, .context = &run};
    trial->depth = 0;
    trial->abort = trial->halt = false;
    if (in_3d(game)) {
        trial->map_x = (int8_t)x;
        trial->map_y = (int8_t)y;
        trial->square = cok_view_square(&game->view, x, y);
        trial->ahead = cok_view_wall(&game->view, trial->direction, x, y);
    }
    cok_ecl_status status = cok_ecl_run(trial, trial->vectors[2]);
    trial->character = NULL;
    trial->hooks = (cok_ecl_hooks){0};
    return status != COK_ECL_OK || run.strange ? unknown : rest_of(trial);
}

/* Work out the rest at the squares visited, if what the script reads is not
 * as it was. */
static void map_rests(cok_companion *c)
{
    const cok_adventure *game = c->game;
    const cok_ecl *vm = &game->vm;
    cok_ecl *was = &c->state;
    uint8_t map = (uint8_t)cok_ecl_var(vm, COK_VAR_MAP);
    if (vm->mode == 2) return; /* as it was when the camp was made */
    if (c->rest_known && was->rules == vm->rules && was->file == vm->file &&
        was->block == vm->block && c->rest_map == map && was->map_x == vm->map_x &&
        was->map_y == vm->map_y && was->direction == vm->direction &&
        memcmp(was->mem4b00, vm->mem4b00, sizeof vm->mem4b00) == 0 &&
        memcmp(was->mem7a00, vm->mem7a00, sizeof vm->mem7a00) == 0 &&
        memcmp(was->mem7c00, vm->mem7c00, sizeof vm->mem7c00) == 0 &&
        memcmp(was->code, vm->code, sizeof vm->code) == 0)
        return;
    c->rest_known = true;
    c->rest_map = map;
    *was = *vm;
    memset(c->rest_at, COK_COMPANION_REST_UNKNOWN, sizeof c->rest_at);
    int width = (int)cok_explored_width(&game->view), height = (int)cok_explored_height(&game->view);
    if (game->explored == NULL || width * height > COK_COMPANION_SQUARES) return;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if ((cok_explored_at(game->explored, vm->file, map, x, y) & COK_EXPLORED_VISITED) != 0)
                c->rest_at[y * width + x] = (uint8_t)cok_companion_rest_on(game, &c->trial, x, y).kind;
}

void cok_companion_spells_of(const cok_adventure *game, const cok_character *character,
                             unsigned *ready, unsigned *waiting, unsigned *minutes)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    *ready = *waiting = *minutes = 0;
    if (!cok_field_has_spells(L, character->record)) return;
    const uint8_t *m = character->record + cok_field_offset(L, COK_FIELD_MEMORIZED);
    size_t bytes = dark_queen(rules) ? 0x89 : cok_field_count(L, COK_FIELD_MEMORIZED);
    unsigned most = 0, sum = 0;
    for (size_t i = 0; i < bytes; ++i) {
        if (m[i] == 0) continue;
        if (m[i] < 0x80) {
            ++*ready;
            continue;
        }
        ++*waiting;
        /* As cok_camp_preparation and queen_camp_minutes count them. */
        unsigned id = m[i] & 0x7fu;
        unsigned level = dark_queen(rules) ? queen_camp_spell_level(rules, id)
                                           : cok_spell_level(rules, (uint8_t)id);
        if (level == 0) level = dark_queen(rules) ? queen_camp_special_level(id) : 1;
        if (level > most) most = level;
        sum += level;
    }
    if (*waiting > 0) *minutes = (most > 2 ? 6u : 4u) * 60u + sum * 15;
}

/* A time as "8h", "45m" or "4h30". */
static const char *time_text(unsigned minutes, char out[16])
{
    if (minutes < 60) snprintf(out, 16, "%um", minutes);
    else if (minutes % 60 == 0) snprintf(out, 16, "%uh", minutes / 60);
    else snprintf(out, 16, "%uh%02u", minutes / 60, minutes % 60);
    return out;
}

/* A moon at pixel x, y by its phase: 0 new, 1 waxing, 2 full, 3 waning, and
 * the spells more it gives a mage of its order. */
static void draw_moon(cok_companion *c, int x, int y, unsigned phase, uint8_t colour)
{
    static const uint8_t disc[7] = {0x1c, 0x3e, 0x7f, 0x7f, 0x7f, 0x3e, 0x1c};
    for (int j = 0; j < 7; ++j)
        for (int i = 0; i < 7; ++i) {
            if ((disc[j] >> i & 1) == 0) continue;
            bool lit = phase == 2 || (phase == 1 && i > 3) || (phase == 3 && i < 3);
            fill(c, x + i, y + j, 1, 1, lit ? colour : DARK);
        }
}

/* The status lines: the day and the time, whether magic works, the moons;
 * then how safe a rest is where the party is, and the rest that memorizes
 * what is marked. */
static void draw_status(cok_companion *c, int y)
{
    const cok_adventure *game = c->game;
    const cok_ecl *vm = &game->vm;
    if (vm->mode == 0) return; /* the party's menu: no game going on */
    unsigned day = (cok_ecl_var_at(vm, COK_VAR_CLOCK, COK_CLOCK_YEARS) * 12u +
                    cok_ecl_var_at(vm, COK_VAR_CLOCK, COK_CLOCK_MONTHS)) * 30u +
                   cok_ecl_var_at(vm, COK_VAR_CLOCK, COK_CLOCK_DAYS) + 1u;
    put(c, 0, y, WHITE, "Day %u %u:%u%u", day, cok_ecl_var_at(vm, COK_VAR_CLOCK, COK_CLOCK_HOURS),
        cok_ecl_var_at(vm, COK_VAR_CLOCK, COK_CLOCK_TENS),
        cok_ecl_var_at(vm, COK_VAR_CLOCK, COK_CLOCK_MINUTES));
    if (cok_ecl_var(vm, COK_VAR_NO_MAGIC) != 0) put(c, 15, y, BRIGHT_RED, "No magic");
    static const uint8_t colours[3] = {WHITE, BRIGHT_RED, BRIGHT_BLUE}; /* the orders' */
    for (unsigned i = 0; i < 3; ++i) {
        unsigned phase = cok_ecl_var_at(vm, COK_VAR_MOONS, i);
        int column = 24 + 3 * (int)i;
        draw_moon(c, LEFT + column * CELL - 2, y, phase, colours[i]);
        if (phase == 1 || phase == 2) put(c, column + 1, y, colours[i], "%u", phase);
    }

    y += LINE;
    char text[16];
    cok_companion_rest rest = cok_companion_rest_on(game, &c->trial, vm->map_x, vm->map_y);
    switch (rest.kind) {
    case COK_COMPANION_REST_SAFE: put(c, 0, y, BRIGHT_GREEN, "Rest: safe"); break;
    case COK_COMPANION_REST_RISK:
        put(c, 0, y, rest.chance >= 50 ? BRIGHT_RED : YELLOW, "Rest: %u%% per %s", rest.chance,
            time_text(rest.minutes, text));
        break;
    case COK_COMPANION_REST_NEVER:
        put(c, 0, y, BRIGHT_RED, dark_queen(vm->rules) ? "Rest: not here" : "Rest: ambush");
        break;
    default: put(c, 0, y, GREY, "Rest: ?"); break;
    }
    unsigned longest = 0;
    for (size_t i = 0; i < party_size(game); ++i) {
        unsigned ready, waiting, minutes;
        cok_companion_spells_of(game, game->party.members[i], &ready, &waiting, &minutes);
        if (minutes > longest) longest = minutes;
    }
    if (longest > 0) {
        char line[32];
        int n = snprintf(line, sizeof line, "relearn %s", time_text(longest, text));
        put(c, COLUMNS - n, y, BRIGHT_CYAN, "%s", line);
    }
}

static void draw_map(cok_companion *c, int top, int bottom)
{
    cok_adventure *game = c->game;
    const cok_ecl *vm = &game->vm;
    const cok_view *view = &game->view;
    static const char *const facing[4] = {"N", "E", "S", "W"};
    static const cok_explored none = {0};
    const cok_explored *e = game->explored != NULL ? game->explored : &none;
    uint8_t map = (uint8_t)cok_ecl_var(vm, COK_VAR_MAP);
    int width = (int)cok_explored_width(view), height = (int)cok_explored_height(view);

    put(c, 0, 1, YELLOW, "Map");
    if (!in_3d(game)) {
        put(c, 0, top + LINE, GREY, vm->mode == 3 ? "No map of the overland" : "No map here");
        return;
    }
    put(c, 5, 1, WHITE, "%d,%d %s", vm->map_x, vm->map_y, facing[vm->direction / 2 % 4]);
    if (c->cheats)
        put(c, 14, 1, game->at_commands ? BRIGHT_GREEN : DARK, "click to teleport");

    int pitch = (W - 1) / width, down = (bottom - top - 1) / height;
    if (down < pitch) pitch = down;
    if (pitch > 12) pitch = 12;
    if (pitch < 5) pitch = 5;
    int across = (W - 1) / pitch, rows = (bottom - top - 1) / pitch;
    if (across > width) across = width;
    if (rows > height) rows = height;
    if (across <= 0 || rows <= 0) return;
    int x0 = window_start(vm->map_x, width, across), y0 = window_start(vm->map_y, height, rows);
    int left = (W - 1 - across * pitch) / 2;
    bool door[16];
    door_types(view, door);
    map_rests(c);

    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < across; ++i) {
            uint8_t seen = cok_explored_at(e, vm->file, map, x0 + i, y0 + j);
            if (seen == 0) continue;
            bool visited = (seen & COK_EXPLORED_VISITED) != 0;
            size_t at = (size_t)((y0 + j) * width + x0 + i);
            bool safe = visited && at < COK_COMPANION_SQUARES &&
                        c->rest_at[at] == COK_COMPANION_REST_SAFE;
            fill(c, left + i * pitch, top + j * pitch, pitch + 1, pitch + 1,
                 safe ? GREEN : visited ? DARK : BLUE);
        }
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < across; ++i) {
            int x = x0 + i, y = y0 + j;
            uint8_t seen = cok_explored_at(e, vm->file, map, x, y);
            if (seen == 0) continue;
            for (unsigned dir = 0; dir < 8; dir += 2) {
                unsigned type = cok_view_wall(view, dir, x, y) & 15u;
                if (type == 0) continue;
                int nx = x, ny = y;
                cok_view_step(dir, &nx, &ny);
                bool walked = (seen & COK_EXPLORED_VISITED) != 0 &&
                              (cok_explored_at(e, vm->file, map, nx, ny) & COK_EXPLORED_VISITED) != 0;
                bool way = cok_view_passage(view, dir, x, y) != 0 && (door[type] || walked);
                int px = left + i * pitch + (dir == 2 ? pitch : 0);
                int py = top + j * pitch + (dir == 4 ? pitch : 0);
                bool level = dir == 0 || dir == 4;
                fill(c, px, py, level ? pitch + 1 : 1, level ? 1 : pitch + 1, WHITE);
                int gap = pitch / 4 + 1; /* a door: its middle in another colour */
                if (way)
                    fill(c, level ? px + gap : px, level ? py : py + gap,
                         level ? pitch + 1 - 2 * gap : 1, level ? 1 : pitch + 1 - 2 * gap, YELLOW);
            }
        }
    /* The party: an arrow the way it faces. */
    int px = vm->map_x - x0, py = vm->map_y - y0;
    if (px >= 0 && py >= 0 && px < across && py < rows) {
        int n = (pitch - 1) / 2, ax = left + px * pitch + 1, ay = top + py * pitch + 1;
        int size = pitch - 1;
        for (int k = 0; k <= n; ++k) {
            int half = k, along = (size - n) / 2 + k; /* row along from the tip, half wide */
            for (int s = -half; s <= half; ++s) {
                int mid = size / 2 + s;
                if (mid < 0 || mid >= size || along >= size) continue;
                switch (vm->direction / 2 % 4) {
                case 0: fill(c, ax + mid, ay + along, 1, 1, BRIGHT_GREEN); break;
                case 1: fill(c, ax + size - 1 - along, ay + mid, 1, 1, BRIGHT_GREEN); break;
                case 2: fill(c, ax + mid, ay + size - 1 - along, 1, 1, BRIGHT_GREEN); break;
                default: fill(c, ax + along, ay + mid, 1, 1, BRIGHT_GREEN); break;
                }
            }
        }
    }
    c->map_left = x0;
    c->map_top = y0;
    c->map_pitch = pitch;
    if (c->cheats && game->at_commands)
        hit(c, left, top, across * pitch, rows * pitch, COK_COMPANION_TELEPORT, 0, 0);
}

/* The combatants. */

static const char *status_word(uint8_t status)
{
    static const char *const words[9] = {"", "Animat", "Gone", "Fled", "Uncons", "Dying", "Dead",
                                         "Stoned", "Gone"};
    return status < 9 ? words[status] : "?";
}

static uint8_t health_colour(unsigned hp, unsigned most)
{
    return hp * 2 > most ? BRIGHT_GREEN : hp * 4 > most ? YELLOW : BRIGHT_RED;
}

/* A line for a character: its name, armour class (or what became of it)
 * and hit points. */
static void character_line(cok_companion *c, const cok_character *character, int y, uint8_t colour,
                           bool turn)
{
    const cok_adventure *game = c->game;
    const uint8_t *r = character->record;
    char name[16], points[16];
    cok_field_name(cok_game_rules(game)->character, r, name);
    if (turn) fill(c, 0, y - 1, W, LINE, BLUE);
    put(c, 0, y, colour, "%.15s", name);
    uint8_t status = byte_of(game, r, COK_FIELD_STATUS);
    if (status != 0) put(c, 16, y, BRIGHT_RED, "%s", status_word(status));
    else put(c, 16, y, GREY, "AC %d", 60 - byte_of(game, r, COK_FIELD_AC));
    unsigned hp = byte_of(game, r, COK_FIELD_HIT_POINTS);
    unsigned most = byte_of(game, r, COK_FIELD_MAX_HIT_POINTS);
    int n = snprintf(points, sizeof points, "%u/%u", hp, most);
    put(c, COLUMNS - n, y, health_colour(hp, most), "%s", points);
}

/* Whose turn it is in the battle, and with next whose is after: the next
 * in the round's order that can act; NULL for none. */
static const cok_character *turn_of(const cok_adventure *game, bool next)
{
    const cok_combat *combat = &game->combat;
    unsigned i = combat->turn_index;
    if (!combat->active || i < 1 || i > COK_COMBATANTS) return NULL;
    if (!next) return combat->turn[i];
    while (++i <= COK_COMBATANTS && combat->turn[i] != NULL)
        if (byte_of(game, combat->turn[i]->record, COK_FIELD_ACTIVE) != 0) return combat->turn[i];
    return NULL;
}

/* The battle's heading: the enemies standing, and the button to its other
 * view. */
static void battle_heading(cok_companion *c)
{
    const cok_adventure *game = c->game;
    const cok_combat *combat = &game->combat;
    unsigned standing = 0;
    for (unsigned n = 1; n < combat->count && n <= COK_COMBATANTS; ++n) {
        const cok_combatant *who = &combat->combatant[n];
        if (who->character != NULL && who->size != 0 &&
            byte_of(game, who->character->record, COK_FIELD_ACTIVE) != 0 &&
            byte_of(game, who->character->record, COK_FIELD_HOSTILE) != 0)
            ++standing;
    }
    put(c, 0, 1, YELLOW, "Battle");
    put(c, 8, 1, WHITE, "%u %s standing", standing, standing == 1 ? "enemy" : "enemies");
    button(c, c->battle_table ? 30 : 28, 1, c->battle_table ? "Map" : "Table", true,
           COK_COMPANION_BATTLE, !c->battle_table, 0);
}

/* What a cell of the battlefield is, by its terrain value: the walls and
 * floors are DUNGCOM's in every game, the open ground's values the game's
 * own WILDCOM's (see combat.c's builders). */
static uint8_t ground_colour(const cok_rules *rules, uint8_t value)
{
    if (value == 0 || value >= cok_data_count(rules->data, COK_DATA_TERRAIN, 0)) return BLACK;
    if (value == rules->fight.cloud_tile || value == rules->fight.pool_tile) return MAGENTA;
    for (const uint8_t *t = rules->fight.under_tiles; t != NULL && *t != 0; ++t)
        if (value == *t) return MAGENTA;
    if (value >= 0x20 && value <= 0x2b) return GREEN; /* trees, their trunks and logs */
    bool champions = rules->combat.wilderness == COK_WILDERNESS_CHAMPIONS;
    if (champions ? value >= 0x3d && value <= 0x41 : value >= 0x35 && value <= 0x3c)
        return !champions && value >= 0x3a ? BLUE : BRIGHT_BLUE; /* a ford, or the river */
    uint8_t cost = cok_combat_terrain(rules, value).cost;
    return cost == 0xff ? GREY : cost > 1 ? BROWN : DARK;
}

enum { FIELD = 4 }; /* The battlefield's pixels a cell: its 50 are the panel's width. */

/* fill, kept to the battlefield drawn from row top. */
static void field_fill(cok_companion *c, int top, int x, int y, int w, int h, uint8_t colour)
{
    int right = x + w, down = y + h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (right > COK_COMBAT_WIDTH * FIELD) right = COK_COMBAT_WIDTH * FIELD;
    if (down > COK_COMBAT_HEIGHT * FIELD) down = COK_COMBAT_HEIGHT * FIELD;
    if (right > x && down > y) fill(c, x, top + y, right - x, down - y, colour);
}

/* The battlefield whole: its ground, those on it, and round the 7 by 7
 * cells the game's screen shows a frame. */
static void draw_field(cok_companion *c, int top, int bottom)
{
    const cok_adventure *game = c->game;
    const cok_combat *combat = &game->combat;
    const cok_rules *rules = cok_game_rules(game);
    const cok_character *now = turn_of(game, false);
    battle_heading(c);
    for (int y = 0; y < COK_COMBAT_HEIGHT; ++y)
        for (int x = 0; x < COK_COMBAT_WIDTH; ++x)
            field_fill(c, top, x * FIELD, y * FIELD, FIELD, FIELD,
                       ground_colour(rules, combat->cells[y][x]));
    for (unsigned k = 0; k < COK_COMBAT_BODIES; ++k) {
        const cok_combat_body *b = &combat->body[k];
        if (b->character != NULL && b->x >= 0 && b->y >= 0 && b->x < COK_COMBAT_WIDTH &&
            b->y < COK_COMBAT_HEIGHT && combat->cells[b->y][b->x] == COK_COMBAT_BODY)
            field_fill(c, top, b->x * FIELD, b->y * FIELD + 1, FIELD - 1, 1, BRIGHT_CYAN);
    }
    /* A pixel is left right of and under each combatant, whatever its size,
     * so that neighbours stay apart and the frame covers none. */
    for (unsigned n = 1; n < combat->count && n <= COK_COMBATANTS; ++n) {
        const cok_combatant *who = &combat->combatant[n];
        if (who->character == NULL || who->size == 0) continue;
        const uint8_t *r = who->character->record;
        bool enemy = byte_of(game, r, COK_FIELD_HOSTILE) != 0;
        bool able = byte_of(game, r, COK_FIELD_ACTIVE) != 0;
        uint8_t colour = who->character == now ? WHITE
                         : enemy               ? (able ? BRIGHT_RED : RED)
                                               : (able ? BRIGHT_CYAN : CYAN);
        int8_t dx[COK_COMBAT_FOOTPRINT_CELLS], dy[COK_COMBAT_FOOTPRINT_CELLS];
        unsigned cells = 0;
        for (unsigned k = 0; k < COK_COMBAT_FOOTPRINT_CELLS; ++k)
            if (cok_combat_footprint(rules, who->size, k, &dx[cells], &dy[cells])) ++cells;
        for (unsigned k = 0; k < cells; ++k) {
            int w = FIELD - 1, h = FIELD - 1;
            for (unsigned j = 0; j < cells; ++j) {
                if (dx[j] == dx[k] + 1 && dy[j] == dy[k]) w = FIELD;
                if (dy[j] == dy[k] + 1 && dx[j] == dx[k]) h = FIELD;
            }
            field_fill(c, top, (who->x + dx[k]) * FIELD, (who->y + dy[k]) * FIELD, w, h, colour);
        }
    }
    int x = combat->view_x * FIELD - 1, y = combat->view_y * FIELD - 1, size = 7 * FIELD + 1;
    field_fill(c, top, x, y, size, 1, YELLOW);
    field_fill(c, top, x, y + size - 1, size, 1, YELLOW);
    field_fill(c, top, x, y, 1, size, YELLOW);
    field_fill(c, top, x + size - 1, y, 1, size, YELLOW);

    /* What the colours are, where there is room. */
    static const struct { uint8_t column, line, colour; const char *text; } key[] = {
        {0, 0, WHITE, "Turn"},   {6, 0, BRIGHT_CYAN, "Party"}, {13, 0, BRIGHT_RED, "Enemy"},
        {20, 0, YELLOW, "On screen"},
        {0, 1, GREY, "Wall"},    {6, 1, GREEN, "Trees"},       {13, 1, BROWN, "Rough"},
        {20, 1, BRIGHT_BLUE, "Water"}, {27, 1, MAGENTA, "Cloud"},
    };
    int row = top + COK_COMBAT_HEIGHT * FIELD + 4;
    if (row + 2 * LINE > bottom) return;
    for (size_t k = 0; k < sizeof key / sizeof *key; ++k)
        put(c, key[k].column, row + key[k].line * LINE, key[k].colour, "%s", key[k].text);
}

static void draw_battle(cok_companion *c, int top, int bottom)
{
    const cok_adventure *game = c->game;
    const cok_combat *combat = &game->combat;
    const cok_character_layout *L = cok_game_rules(game)->character;
    const cok_character *now = turn_of(game, false), *next = turn_of(game, true);
    char name[16];
    battle_heading(c);
    if (now != NULL) {
        cok_field_name(L, now->record, name);
        put(c, 0, top, WHITE, "Turn: %s", name);
    }
    if (next != NULL) cok_field_name(L, next->record, name);
    put(c, 0, top + LINE, GREY, "Next: %s", next != NULL ? name : "a new round");
    int y = top + 2 * LINE + 3;
    size_t own = party_size(game);
    unsigned left_out = 0;
    for (unsigned n = 1; n < combat->count && n <= COK_COMBATANTS; ++n) {
        const cok_character *who = combat->combatant[n].character;
        if (who == NULL || combat->combatant[n].size == 0 ||
            byte_of(game, who->record, COK_FIELD_ACTIVE) == 0)
            continue;
        bool enemy = byte_of(game, who->record, COK_FIELD_HOSTILE) != 0;
        bool member = false;
        for (size_t i = 0; i < own && !member; ++i) member = game->party.members[i] == who;
        if (member) continue; /* shown with the party */
        char line[COLUMNS];
        effects_line(game, who, line, sizeof line);
        int need = line[0] != '\0' ? 2 * LINE : LINE;
        if (left_out > 0 || y + need > bottom - LINE) {
            ++left_out;
            continue;
        }
        character_line(c, who, y, enemy ? BRIGHT_RED : BRIGHT_CYAN, who == now);
        if (line[0] != '\0') put(c, 1, y + LINE, BRIGHT_MAGENTA, "%s", line);
        y += need;
    }
    if (left_out > 0) put(c, 0, y, GREY, "and %u more", left_out);
}

/* The party. */

static void draw_member(cok_companion *c, size_t i, int y, bool brief)
{
    const cok_adventure *game = c->game;
    const cok_character *character = game->party.members[i];
    const uint8_t *r = character->record;
    bool turn = game->combat.active && turn_of(game, false) == character;
    uint8_t colour = byte_of(game, r, COK_FIELD_ACTIVE) == 0 ? BRIGHT_RED
                     : r == game->vm.character               ? WHITE
                                                             : BRIGHT_CYAN;
    character_line(c, character, y, colour, turn);
    if (brief) return;
    unsigned hp = byte_of(game, r, COK_FIELD_HIT_POINTS);
    unsigned most = byte_of(game, r, COK_FIELD_MAX_HIT_POINTS);
    int bar = most == 0 ? 0 : hp >= most ? BAR : (int)(hp * BAR / most);
    if (hp > 0 && bar == 0) bar = 1;
    fill(c, LEFT, y + LINE + 1, BAR, 4, DARK);
    fill(c, LEFT, y + LINE + 1, bar, 4, health_colour(hp, most));
    unsigned ready, waiting, minutes;
    cok_companion_spells_of(game, character, &ready, &waiting, &minutes);
    if (ready + waiting > 0) {
        char left[8];
        int n = snprintf(left, sizeof left, "Sp%u", ready % 1000);
        put(c, 7, y + LINE, BRIGHT_CYAN, "%s", left);
        if (waiting > 0) put(c, 7 + n, y + LINE, YELLOW, "+%u", waiting);
    }
    if (byte_of(game, r, COK_FIELD_NPC) >= 0x80) return; /* one the player does not train */
    int32_t need;
    bool may;
    char text[COLUMNS];
    cok_companion_experience(cok_game_rules(game), r, &need, &may);
    long xp = (long)(int32_t)cok_field_u32(cok_game_rules(game)->character, r,
                                           COK_FIELD_EXPERIENCE);
    int n = may         ? snprintf(text, sizeof text, "XP %ld TRAIN", xp)
            : need == 0 ? snprintf(text, sizeof text, "XP %ld top", xp)
                        : snprintf(text, sizeof text, "XP %ld/%ld", xp, (long)need);
    put(c, COLUMNS - n, y + LINE, may ? YELLOW : GREY, "%s", text);
}

static void draw_main(cok_companion *c)
{
    const cok_adventure *game = c->game;
    bool battle = game->combat.active;
    size_t size = party_size(game);
    if (game->title || game->demo || size == 0) {
        put(c, 0, 1, GREY, "No party yet");
        return;
    }
    int lines = battle ? 1 : 2, height = (int)size * (lines * LINE + 1);
    /* The battle's map at least 110 rows; the map's 16 squares by 5, and the
     * status under them. */
    int most = H - 11 - (battle ? 110 : 16 * 5 + 5 + STATUS);
    char effects[COK_PARTY_MAX][COLUMNS];
    for (size_t i = 0; i < size; ++i) {
        effects_line(game, game->party.members[i], effects[i], sizeof effects[i]);
        if (effects[i][0] == '\0') continue;
        if (height + LINE > most) effects[i][0] = '\0';
        else height += LINE;
    }
    int y = H - height;
    if (battle && c->battle_table) draw_battle(c, 11, y - 3);
    else if (battle) draw_field(c, 11, y - 3);
    else {
        draw_map(c, 11, y - 3 - STATUS);
        draw_status(c, y - 2 - STATUS);
    }
    if (size > 0) fill(c, 0, y - 3, W, 1, GREY);
    for (size_t i = 0; i < size; ++i) {
        int from = y;
        draw_member(c, i, y, battle);
        y += lines * LINE;
        if (effects[i][0] != '\0') {
            put(c, 1, y, BRIGHT_MAGENTA, "%s", effects[i]);
            y += LINE;
        }
        ++y;
        if (c->cheats && !battle) hit(c, 0, from, W, y - from, COK_COMPANION_OPEN, (int)i, 0);
    }
}

/* The editor. */

enum {
    ROW_SCORE = 0,        /* and the five after it */
    ROW_EXCEPTIONAL = 6,
    ROW_HIT_POINTS,
    ROW_MAX_HIT_POINTS,
    ROW_EXPERIENCE,
    ROW_COINS,            /* and the six after it, by kind */
    ROWS = ROW_COINS + 7,
};

static const char *const row_names[ROWS] = {
    "Strength", "Intelligence", "Wisdom", "Dexterity", "Constitution", "Charisma",
    "Strength 18/", "Hit points", "Most hit pts", "Experience",
    "Silver", "Copper", "Bronze", "Platinum", "Steel", "Gems", "Jewelry",
};

/* A row's value, the least and the most it may be set to and what a click
 * changes it by; false where the character has none. */
static bool row_value(const cok_adventure *game, const uint8_t *r, int row, long *value, long *least,
                      long *most, long *step)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    *least = 0;
    *step = 1;
    if (row < ROW_EXCEPTIONAL) {
        *value = cok_field_u8_at(L, r, COK_FIELD_SCORE_BASE, row);
        *least = 3;
        *most = row == COK_SCORE_CONSTITUTION ? 19 : 25; /* the tables Modify has end at 19 */
        return true;
    }
    if (row >= ROW_COINS) {
        long kind = row - ROW_COINS, first = (long)cok_field_first(L, COK_FIELD_COINS);
        if (kind < first || kind >= first + (long)cok_field_count(L, COK_FIELD_COINS)) return false;
        *value = cok_field_u16_at(L, r, COK_FIELD_COINS, kind);
        *most = 30000;
        *step = 10;
        return true;
    }
    switch (row) {
    case ROW_EXCEPTIONAL:
        *value = cok_field_u8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE);
        *most = 100;
        return cok_field_u8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH) == 18;
    case ROW_HIT_POINTS:
        *value = cok_field_u8(L, r, COK_FIELD_HIT_POINTS);
        *least = 1;
        *most = cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS);
        return cok_field_u8(L, r, COK_FIELD_STATUS) == 0; /* no raising the dead by it */
    case ROW_MAX_HIT_POINTS:
        *value = cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS);
        *least = 1;
        *most = dark_queen(cok_game_rules(game)) ? 255 : 127;
        return true;
    default:
        *value = (long)(int32_t)cok_field_u32(L, r, COK_FIELD_EXPERIENCE);
        *most = 99999999;
        *step = 1000;
        return true;
    }
}

static uint8_t clamp_byte(long value, long most)
{
    return (uint8_t)(value < 0 ? 0 : value > most ? most : value);
}

/* The character as the game works it out from what was changed, and the
 * party's list and status drawn again. */
static void recompute(cok_adventure *game, cok_character *character)
{
    const cok_rules *rules = cok_game_rules(game);
    char error[300];
    bool ok = cok_character_stats(character, rules, &game->item_types, error, sizeof error) &&
              cok_character_levels(character, rules, &game->item_types, error, sizeof error);
    if (!ok) cok_adventure_log(game, "error", error);
    bool may;
    if (rules->combat.may_train && !dark_queen(rules) &&
        cok_treasure_may_train(rules, character->record, &may))
        cok_field_set8(rules->character, character->record, COK_FIELD_MAY_TRAIN, may);
    if (game->vm.mode == 4) {
        cok_adventure_party(game);
        cok_adventure_status(game);
    }
    game->effects.rolls.saved = 0;
}

static bool change(cok_adventure *game, cok_character *character, int row, long by)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *r = character->record;
    long value, least, most, step;
    if (!row_value(game, r, row, &value, &least, &most, &step)) return false;
    /* A value already past what may be set moves only back. */
    long to = value + by * step;
    if (to > most) to = value > most ? value : most;
    if (to < least) to = value < least ? value : least;
    if (to == value) return false;
    long delta = to - value;
    if (row < ROW_EXCEPTIONAL) {
        /* An effect's or an item's change to the score now stays. */
        cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, row, (uint8_t)to);
        cok_field_set8_at(L, r, COK_FIELD_SCORE, row,
                          clamp_byte(cok_field_u8_at(L, r, COK_FIELD_SCORE, row) + delta, 25));
        if (row == COK_SCORE_STRENGTH && to != 18) {
            cok_field_set8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, 0);
            cok_field_set8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL, 0);
        }
    } else if (row == ROW_EXCEPTIONAL) {
        cok_field_set8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE, (uint8_t)to);
        cok_field_set8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL,
                       clamp_byte(cok_field_u8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL) + delta, 100));
    } else if (row == ROW_HIT_POINTS) {
        cok_field_set8(L, r, COK_FIELD_HIT_POINTS, (uint8_t)to);
    } else if (row == ROW_MAX_HIT_POINTS) {
        cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, (uint8_t)to);
        cok_field_set8(L, r, COK_FIELD_BASE_HIT_POINTS,
                       clamp_byte(cok_field_u8(L, r, COK_FIELD_BASE_HIT_POINTS) + delta, 255));
        if (cok_field_u8(L, r, COK_FIELD_HIT_POINTS) > to)
            cok_field_set8(L, r, COK_FIELD_HIT_POINTS, (uint8_t)to);
    } else if (row == ROW_EXPERIENCE) {
        cok_field_set32(L, r, COK_FIELD_EXPERIENCE, (uint32_t)to);
    } else {
        cok_field_set16_at(L, r, COK_FIELD_COINS, row - ROW_COINS, (uint16_t)to);
    }
    recompute(game, character);
    return true;
}

/* The bytes a character's memorized spells take, from COK_FIELD_MEMORIZED
 * (Dark Queen's 0x89, more than its layout's field). */
static size_t memorized_bytes(const cok_rules *rules)
{
    return dark_queen(rules) ? 0x89 : cok_field_count(rules->character, COK_FIELD_MEMORIZED);
}

/* Whether the character knows spell id (1 up), and its name. */
static const char *known_spell(const cok_rules *rules, const uint8_t *r, unsigned id)
{
    const cok_character_layout *L = rules->character;
    if (dark_queen(rules)) {
        if (id > 0x7e) return NULL;
        size_t at = cok_field_offset(L, COK_FIELD_KNOWN_SPELL_BITS) + (id - 1) / 8;
        if ((r[at] >> (id - 1) % 8 & 1) == 0) return NULL;
    } else if (id > cok_field_count(L, COK_FIELD_KNOWN_SPELL) ||
               cok_field_u8_at(L, r, COK_FIELD_KNOWN_SPELL, id) == 0) {
        return NULL;
    }
    return id < rules->spells.count ? cok_spell_name(rules, (uint8_t)id) : NULL;
}

static bool knows_spells(const cok_rules *rules, const uint8_t *r)
{
    if (!cok_field_has_spells(rules->character, r)) return false;
    for (unsigned id = 1; id < rules->spells.count && id < 0x80; ++id)
        if (known_spell(rules, r, id) != NULL) return true;
    return false;
}

static unsigned memorized(const cok_rules *rules, const uint8_t *r, unsigned id)
{
    size_t at = cok_field_offset(rules->character, COK_FIELD_MEMORIZED);
    unsigned count = 0;
    for (size_t i = 0; i < memorized_bytes(rules); ++i) count += r[at + i] == id;
    return count;
}

static bool change_spell(cok_adventure *game, cok_character *character, unsigned id, int by)
{
    const cok_rules *rules = cok_game_rules(game);
    uint8_t *r = character->record;
    if (!cok_field_has_spells(rules->character, r) || known_spell(rules, r, id) == NULL)
        return false;
    uint8_t *m = r + cok_field_offset(rules->character, COK_FIELD_MEMORIZED);
    for (size_t i = 0; i < memorized_bytes(rules); ++i) {
        if (m[i] != (by > 0 ? 0 : id)) continue;
        m[i] = by > 0 ? (uint8_t)id : 0;
        if (!dark_queen(rules)) cok_magic_sort(r, rules);
        game->effects.rolls.saved = 0;
        return true;
    }
    return false; /* no room, or none memorized */
}

static void draw_heading(cok_companion *c, const cok_character *character, const char *what)
{
    char name[16];
    cok_field_name(cok_game_rules(c->game)->character, character->record, name);
    put(c, 0, 2, YELLOW, "%s", name);
    put(c, 17, 2, WHITE, "%s", what);
    if (!c->game->at_commands) {
        put(c, 0, H - 3 * LINE, GREY, "Changes work while the");
        put(c, 0, H - 2 * LINE, GREY, "adventure's menu waits.");
    }
}

static void draw_edit(cok_companion *c)
{
    const cok_adventure *game = c->game;
    const cok_character *character = game->party.members[c->member];
    const uint8_t *r = character->record;
    draw_heading(c, character, "Edit");
    button(c, 28, 2, "Back", true, COK_COMPANION_TURN_TO, COK_COMPANION_MAIN, 0);
    int y = 2 * LINE;
    for (int row = 0; row < ROWS; ++row) {
        /* 18/xx under the strength it belongs to. */
        int shown = row == 0 ? 0 : row == 1 ? ROW_EXCEPTIONAL : row <= ROW_EXCEPTIONAL ? row - 1 : row;
        long value, least, most, step;
        if (!row_value(game, r, shown, &value, &least, &most, &step)) continue;
        put(c, 0, y, BRIGHT_CYAN, "%s", row_names[shown]);
        put(c, 14, y, WHITE, "%ld", value);
        button(c, 25, y, " - ", game->at_commands && value > least, COK_COMPANION_CHANGE, shown, -1);
        button(c, 29, y, " + ", game->at_commands && value < most, COK_COMPANION_CHANGE, shown, 1);
        y += LINE + 2;
    }
    y += 4;
    if (knows_spells(cok_game_rules(game), r))
        button(c, 0, y, "Spells memorized", true, COK_COMPANION_TURN_TO, COK_COMPANION_SPELLS, 0);
    put(c, 0, y + 2 * LINE, GREY, "Shift and a click: ten steps");
}

static void draw_spells(cok_companion *c)
{
    const cok_adventure *game = c->game;
    const cok_rules *rules = cok_game_rules(game);
    const cok_character *character = game->party.members[c->member];
    const uint8_t *r = character->record;
    draw_heading(c, character, "Spells");
    button(c, 28, 2, "Back", true, COK_COMPANION_TURN_TO, COK_COMPANION_EDIT, 0);
    if (!cok_field_has_spells(rules->character, r)) return;
    int n = 0, y = 2 * LINE;
    for (unsigned id = 1; id < rules->spells.count && id < 0x80; ++id) {
        const char *name = known_spell(rules, r, id);
        if (name == NULL) continue;
        int at = n++ - c->spell_top;
        if (at < 0 || at >= SPELL_ROWS) continue;
        unsigned count = memorized(rules, r, id);
        while (*name == ' ') ++name;
        put(c, 0, y, count > 0 ? WHITE : GREY, "%.21s", name);
        put(c, 22, y, WHITE, "%u", count);
        button(c, 25, y, " - ", game->at_commands && count > 0, COK_COMPANION_SPELL, (int)id, -1);
        button(c, 29, y, " + ", game->at_commands, COK_COMPANION_SPELL, (int)id, 1);
        y += LINE;
    }
    if (c->spell_top > 0)
        button(c, 0, H - LINE, "Previous", true, COK_COMPANION_SCROLL, c->spell_top - SPELL_ROWS, 0);
    if (c->spell_top + SPELL_ROWS < n)
        button(c, 10, H - LINE, "Next", true, COK_COMPANION_SCROLL, c->spell_top + SPELL_ROWS, 0);
}

void cok_companion_draw(cok_companion *c)
{
    memset(c->pixels, BLACK, sizeof c->pixels);
    c->hit_count = 0;
    if (c->game == NULL || c->game->rules == NULL) return;
    /* A battle, or a member gone, closes the editor. */
    if (c->game->combat.active || c->member >= party_size(c->game) || !c->cheats)
        c->page = COK_COMPANION_MAIN;
    switch (c->page) {
    case COK_COMPANION_EDIT: draw_edit(c); break;
    case COK_COMPANION_SPELLS: draw_spells(c); break;
    default: draw_main(c); break;
    }
}

bool cok_companion_teleport(cok_adventure *game, int x, int y)
{
    cok_ecl *vm = &game->vm;
    if (!game->at_commands || vm->mode != 4 || !in_3d(game) || !cok_view_inside(&game->view, x, y))
        return false;
    vm->map_x = (int8_t)x;
    vm->map_y = (int8_t)y;
    vm->square = cok_view_square(&game->view, x, y);
    vm->ahead = cok_view_wall(&game->view, vm->direction, x, y);
    char text[32];
    snprintf(text, sizeof text, "%d,%d,%u", x, y, vm->direction);
    cok_adventure_log(game, "at", text);
    cok_adventure_view(game);
    cok_adventure_status(game);
    game->effects.rolls.saved = 0;
    return true;
}

bool cok_companion_click(cok_companion *c, int x, int y, bool many)
{
    cok_adventure *game = c->game;
    if (game == NULL) return false;
    for (size_t i = c->hit_count; i-- > 0;) {
        const cok_companion_hit h = c->hits[i];
        if (x < h.x || y < h.y || x >= h.x + h.w || y >= h.y + h.h) continue;
        cok_character *member = c->member < party_size(game) ? game->party.members[c->member] : NULL;
        bool may = c->cheats && game->at_commands && !game->combat.active;
        switch (h.action) {
        case COK_COMPANION_OPEN:
            c->member = (size_t)h.a;
            c->page = COK_COMPANION_EDIT;
            c->spell_top = 0;
            return true;
        case COK_COMPANION_TURN_TO:
            c->page = (cok_companion_page)h.a;
            c->spell_top = 0;
            return true;
        case COK_COMPANION_BATTLE: c->battle_table = h.a != 0; return true;
        case COK_COMPANION_SCROLL: c->spell_top = h.a < 0 ? 0 : h.a; return true;
        case COK_COMPANION_TELEPORT:
            return may && cok_companion_teleport(game, c->map_left + (x - h.x) / c->map_pitch,
                                                 c->map_top + (y - h.y) / c->map_pitch);
        case COK_COMPANION_CHANGE:
            return may && member != NULL && change(game, member, h.a, h.b * (many ? 10L : 1L));
        case COK_COMPANION_SPELL:
            return may && member != NULL && change_spell(game, member, (unsigned)h.a, h.b);
        }
    }
    return false;
}
