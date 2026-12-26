#include "arena.h"

#include "camp.h"
#include "cloud.h"
#include "items.h"
#include "round.h"
#include "screen.h"
#include "step.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    BUFFER_UNITS = 21, /* DS:4b78: 7 cells of 3 units, 168 rows. */
    BUFFER_ROWS = 168,
    LAST_SHOWN = 0x12, /* The last unit or cell row a 24 by 24 picture starts at whole. */
    SLOT_HEAD = 11,    /* 4b6d:0817 builds a head here. */
    SLOT_SKULL = 24,   /* COMSPR id 11: the death's skull. */
};

/* A recolouring of the game's data segment, 16 colours: every colour as
 * itself (DS:1e26), or colour 8 drawn black, outside CGA mode (DS:1e36; in
 * CGA mode it is the record's CGA colour). */
static void colour_table(const cok_data_segment *D, cok_data t, uint8_t out[16])
{
    for (unsigned k = 0; k < 16; ++k) out[k] = cok_data_u8_at(D, t, k);
}

static int8_t s8(int value)
{
    return (int8_t)(uint8_t)value;
}

/* 6b30:0005. */
static int sign(int value)
{
    return value < 0 ? -1 : value > 0;
}

static bool fail(cok_adventure *game, const char *format, ...)
{
    char text[300];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", text);
    return false;
}

/* The game that draws its own battle ground (adventure.h's arena_cell:
 * Dark Queen's), or NULL. Its cells and view come from its hooks, and the
 * 4-bit buffer is neither drawn into for its ground nor shown. */
static const cok_drawing *own_ground(const cok_adventure *game)
{
    const cok_drawing *d = cok_adventure_drawing(game);
    return d != NULL && d->arena_cell != NULL ? d : NULL;
}

/* A game's own ground hook failed: it names its failure in game->error only, so the stop is
 * made here, with the status (as the set's loader does in combat.c's build). */
static bool own_failed(cok_adventure *game)
{
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", game->error);
    return false;
}

void cok_arena_sound(cok_adventure *game, unsigned n)
{
    char text[16];
    snprintf(text, sizeof text, "%u", n);
    cok_adventure_log(game, "sound", text);
    const cok_drawing *d = cok_adventure_drawing(game);
    if (d != NULL && d->sound_number != NULL) n = d->sound_number(game, n);
    cok_adventure_sound(game, COK_SOUND_COMMAND, n);
}

static void sound(cok_adventure *game, unsigned n)
{
    cok_arena_sound(game, n);
}

/* Clear cells x1-x2 of rows y1-y2 (1128:07e6). */
static void clear_cells(cok_adventure *game, int x1, int y1, int x2, int y2)
{
    if (x2 < x1 || y2 < y1) return;
    cok_picture_fill(&game->screen, x1, y1 * 8, (size_t)(x2 - x1 + 1), (size_t)(y2 - y1 + 1) * 8,
                     0);
}

/* The screen's pictures, made as the original makes them: the buffer and
 * the save at startup (3e99:005b), the missile's at setup (3cb2:1c58). */
static bool pictures(cok_adventure *game)
{
    cok_combat *c = &game->combat;
    if ((c->buffer.pixels == NULL &&
         cok_adventure_create_picture(game, &c->buffer, BUFFER_UNITS, BUFFER_ROWS, 1, 0) !=
             COK_PICTURE_OK) ||
        (c->under.pixels == NULL &&
         cok_adventure_create_picture(game, &c->under, 3, 24, 1, 0) != COK_PICTURE_OK) ||
        (c->flash.pixels == NULL &&
         cok_adventure_create_picture(game, &c->flash, 3, 24, 4, 1) != COK_PICTURE_OK)) {
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
        return false;
    }
    return true;
}

/* The map is there (DS:6a2e), which the drawing reads without a check. */
static bool map_there(cok_adventure *game, const char *where)
{
    if (game->combat.active) return pictures(game);
    return fail(game, "%s reads the combat map, which is not there (DS:6a2e)", where);
}

/* The byte the drawing takes for cell x, y: the map's +7 + y * 50 + x,
 * read without a check, so that past a side it is the row before or
 * after, and before the cells the map's own bytes (+2 to +6). Further off
 * the original reads the heap around the map. */
static bool map_byte(cok_adventure *game, int x, int y, uint8_t *value, const char *where)
{
    const cok_combat *c = &game->combat;
    long at = 7L + (long)y * COK_COMBAT_WIDTH + x;
    if (at >= 7 && at < 7L + COK_COMBAT_WIDTH * COK_COMBAT_HEIGHT) {
        *value = c->cells[(at - 7) / COK_COMBAT_WIDTH][(at - 7) % COK_COMBAT_WIDTH];
        return true;
    }
    const uint8_t header[5] = {(uint8_t)c->view_x, (uint8_t)c->view_y, c->cursor, c->cursor_size,
                               c->see_all};
    if (at >= 2 && at <= 6) {
        *value = header[at - 2];
        return true;
    }
    return fail(game, "cell %d,%d is drawn from the heap around the combat map (%s)", x, y, where);
}

/* Draw the terrain of map cell x, y at unit xu and cell row yc of the
 * buffer (6d21:00f7): the tile of its value (DS:1ee7), opaque. */
static bool buffer_draw(cok_adventure *game, const cok_picture *src, size_t frame, int x, int y,
                        const char *where);

static bool terrain(cok_adventure *game, int xu, int yc, int x, int y, const char *where)
{
    cok_combat *c = &game->combat;
    uint8_t value = 0;
    if (!map_byte(game, x, y, &value, where)) return false;
    /* The one cell draw, for the erase, the cursor and the scroll: a game
     * that draws its own ground draws the cell at its place in the view
     * (dqk 5837:172c, from 04d4, 00f4 and 06e6). */
    const cok_drawing *own = own_ground(game);
    if (own != NULL) return own->arena_cell(game, x, y) || own_failed(game);
    if (value >= cok_data_count(cok_game_rules(game)->data, COK_DATA_TERRAIN, 0))
        return fail(game, "terrain value 0x%02x is past the table (DS:1ee4, %s)", value, where);
    uint8_t tile = cok_combat_terrain(cok_game_rules(game), value).tile;
    /* dkk 6f03:010d: a cell of the set at CS:00ed (0x1c-0x1f: Cloud Kill's,
     * Stinking Cloud's, 0x1e and a body's) shows the cell under it
     * (6f03:152e: the terrain the last cloud covering it kept, or the last
     * body's cell there), and under that again where it is one too, then
     * an icon over it, of the slot body_icon past the cell's own tile
     * (0x1b, 0x1a, 0x21, 0x22). */
    uint8_t over = 0xff;
    uint8_t body_icon = cok_game_rules(game)->casting.body_icon;
    if (body_icon != 0 && value >= 0x1c && value <= 0x1f) {
        over = (uint8_t)(tile + body_icon);
        int8_t cx = s8(x), cy = s8(y);
        uint8_t under = cok_cloud_under(game, cx, cy, cok_cloud_under(game, cx, cy, value));
        if (under > 0x45 || under == 0) under = 0x15;
        if (under >= cok_data_count(cok_game_rules(game)->data, COK_DATA_TERRAIN, 0))
            return fail(game, "terrain value 0x%02x is past the table (dkk 6f03:010d)", under);
        tile = cok_combat_terrain(cok_game_rules(game), under).tile;
    }
    if (tile >= COK_COMBAT_TILES || !(c->tiles_loaded >> tile & 1))
        return fail(game, "tile 0x%02x of the combat tile set was never loaded (DS:616a, %s)", tile,
                    where);
    cok_picture_draw(&c->buffer, &c->tiles, tile, s8(xu), s8(yc), 0, NULL); /* 127f:08d7 */
    ++c->tiles_drawn;
    /* The bytes it covers are known again. */
    for (int row = yc * 8; row < yc * 8 + 24; ++row)
        for (int b = xu * 4; b < xu * 4 + 12; ++b)
            if (row >= 0 && row < BUFFER_ROWS && b >= 0 && b < BUFFER_UNITS * 4)
                c->unknown[row * BUFFER_UNITS * 4 + b] = 0;
    if (over == 0xff) return true;
    if (over >= cok_icon_slots(game) || game->icons[over][0].pixels == NULL)
        return fail(game, "a body's icon slot %u is not loaded (dkk 6f03:010d)", over);
    return buffer_draw(game, &game->icons[over][0], 0, xu, yc, where);
}

/* Where 127f:09c3 (127f:226c, 24fd or 27af by the mode, which share this
 * arithmetic and their copy loops, 2927 and 2986) draws src on the map's
 * buffer at unit x, cell row y, in its own arithmetic: the units clipped on
 * the left and right, the rows to draw, and the offsets it starts from, in
 * units (src_off, from the picture's first row drawn) and bytes (dst_off,
 * the buffer's first row). */
typedef struct {
    uint16_t left, right, skip, x_off, rows;
    long src_off, dst_off;
} span;

/* 0: nothing is drawn; 1: the span; -1: the original's count of rows, or
 * for a masked draw of bytes in a row, is 0, which its loops take as
 * 65536, copying over memory. */
static int span_of(const cok_picture *src, int x, int y, bool masked, span *p)
{
    uint16_t units = src->units, height = src->height;
    p->left = x < 0 ? (uint16_t)-x : 0;
    p->x_off = x < 0 ? 0 : (uint16_t)x;
    uint16_t end = (uint16_t)(x + units);
    if (BUFFER_UNITS >= end) {
        p->right = 0;
        p->skip = (uint16_t)(BUFFER_UNITS - x - units);
    } else {
        p->right = (uint16_t)(end - BUFFER_UNITS);
        p->skip = 0;
    }
    uint16_t dst_row = 0;
    if (y < 0) {
        uint16_t top = (uint16_t)(-y * 8);
        p->rows = (uint16_t)(height - top);
        p->src_off = (long)top * units;
    } else {
        dst_row = (uint16_t)(y * 8);
        p->src_off = 0;
        p->rows = (uint16_t)(dst_row + height) > BUFFER_ROWS ? (uint16_t)(BUFFER_ROWS - dst_row)
                                                             : height;
    }
    p->dst_off = (long)dst_row * BUFFER_UNITS * 4;
    if (units < p->left || units < p->right || p->src_off > (long)src->frame_size ||
        p->dst_off / 4 > BUFFER_UNITS * 4L * BUFFER_ROWS || p->rows > height)
        return 0;
    if (p->rows == 0 || (masked && units == p->left + p->right)) return -1;
    return 1;
}

static bool disaster(cok_adventure *game, int x, int y, const char *where)
{
    return fail(game, "a picture drawn at %d,%d, just outside the map's buffer, copies 65536 "
                      "rows or bytes (127f:27af, %s)", x, y, where);
}

/* The buffer's bytes a masked draw spanning p of frame of src writes
 * whole (its mask 0 there) are known again; under the rest they stay as
 * they were. */
static void known_under(cok_combat *c, const span *p, const cok_picture *src, size_t frame)
{
    size_t width = (size_t)(src->units - p->left - p->right) * 4;
    size_t from = (size_t)p->src_off * 4 + frame * src->frame_size, to = (size_t)p->dst_off;
    for (uint16_t row = 0; row < p->rows; ++row) {
        from += (size_t)p->left * 4;
        to += (size_t)p->x_off * 4;
        for (size_t b = 0; b < width; ++b, ++from, ++to)
            if (src->mask[from] == 0) c->unknown[to] = 0;
        to += (size_t)p->skip * 4;
        from += (size_t)p->right * 4;
    }
}

/* Draw frame of src masked at unit x, cell row y of the map's buffer
 * (127f:09c3), clipped. */
static bool buffer_draw(cok_adventure *game, const cok_picture *src, size_t frame, int x, int y,
                        const char *where)
{
    span p;
    int r = span_of(src, x, y, true, &p);
    if (r < 0) return disaster(game, x, y, where);
    if (r == 0) return true;
    cok_picture_draw(&game->combat.buffer, src, frame, x, y, COK_DRAW_MASKED, NULL);
    known_under(&game->combat, &p, src, frame);
    return true;
}

/* Draw frame of src masked at unit x, cell row y, saving what it covers
 * in DS:4b7c (127f:09c3 with flags 5), byte by byte as the original: its
 * save runs on in a row by the units clipped on the right but not on the
 * left. */
static bool save_draw(cok_adventure *game, const cok_picture *src, size_t frame, int x, int y,
                      const char *where)
{
    cok_combat *c = &game->combat;
    span p;
    int r = span_of(src, x, y, true, &p);
    if (r < 0) return disaster(game, x, y, where);
    if (r == 0) return true;
    if (src->mask == NULL || frame >= src->frames || src->frame_size != c->under.frame_size)
        return fail(game, "a picture saved over is not 24 by 24 (127f:27af, %s)", where);
    size_t width = (size_t)(src->units - p.left - p.right) * 4;
    size_t from = (size_t)p.src_off * 4 + frame * src->frame_size, save = (size_t)p.src_off * 4;
    size_t to = (size_t)p.dst_off;
    for (uint16_t row = 0; row < p.rows; ++row) {
        from += (size_t)p.left * 4;
        to += (size_t)p.x_off * 4;
        for (size_t b = 0; b < width; ++b, ++from, ++save, ++to) {
            if (save >= c->under.frame_size)
                return fail(game, "a save runs past its picture (127f:27af, %s)", where);
            c->under.pixels[save] = c->buffer.pixels[to];
            c->under_set[save] = c->unknown[to] == 0;
            c->buffer.pixels[to] =
                (uint8_t)((c->buffer.pixels[to] & src->mask[from]) | src->pixels[from]);
            if (src->mask[from] == 0) c->unknown[to] = 0;
        }
        to += (size_t)p.skip * 4;
        from += (size_t)p.right * 4;
        save += (size_t)p.right * 4;
    }
    return true;
}

/* Draw what the last save covered back, opaque, at unit x, cell row y
 * (127f:09c3 of DS:4b7c): its rows read as long as the bytes drawn in a
 * row, so that clipped on the right it shears, from bytes of earlier
 * saves. Missiles are clipped only at the step that leaves the view; the
 * map is redrawn whole before it is shown unless that step was the last,
 * when the target's drawing shows the shear (6346:1ba6 jumps from 1f6a to
 * 21a2). Bytes no save has written, which would be the heap's, are marked
 * unknown in the buffer until something covers them. */
static bool restore(cok_adventure *game, int x, int y, const char *where)
{
    cok_combat *c = &game->combat;
    span p;
    int r = span_of(&c->under, x, y, false, &p);
    if (r < 0) return disaster(game, x, y, where);
    if (r == 0) return true;
    size_t width = (size_t)(c->under.units - p.left - p.right) * 4;
    size_t from = (size_t)p.src_off * 4, to = (size_t)p.dst_off;
    for (uint16_t row = 0; row < p.rows; ++row) {
        to += (size_t)p.x_off * 4;
        for (size_t b = 0; b < width; ++b, ++from, ++to) {
            if (from >= c->under.frame_size)
                return fail(game, "a restore runs past its save (127f:27af, %s)", where);
            c->buffer.pixels[to] = c->under.pixels[from];
            c->unknown[to] = c->under_set[from] ? 0 : 1;
        }
        to += (size_t)p.skip * 4;
    }
    return true;
}

bool cok_arena_show(cok_adventure *game)
{
    /* The game's own ground went to the screen as it was drawn (arena_cell,
     * arena_view): the 4-bit buffer is not shown for it. */
    if (own_ground(game) != NULL) return true;
    const cok_combat *c = &game->combat;
    for (size_t i = 0; i < sizeof c->unknown; ++i)
        if (c->unknown[i] != 0)
            return fail(game, "a byte of DS:4b7c no save has written, drawn back sheared, is "
                              "shown (127f:27af, 127f:12e8)");
    cok_picture_draw(&game->screen, &game->combat.buffer, 0, 1, 1, 0, NULL);
    return true;
}

bool cok_arena_icon(cok_adventure *game, int8_t x, int8_t y, uint8_t facing, uint8_t image,
                    uint8_t slot)
{
    const cok_drawing *own = own_ground(game);
    if (own != NULL) return own->arena_icon(game, x, y, facing, image, slot) || own_failed(game);
    if (slot >= cok_icon_slots(game) || image > 1)
        return fail(game, "icon %u of slot %u is past the icons (DS:%04x, 6d21:04b0)", image, slot,
                    cok_game_rules(game)->startup.icon_table);
    const cok_picture *icon = &game->icons[slot][image];
    if (icon->pixels == NULL) return true;
    if (icon->mask == NULL) return fail(game, "icon slot %u has no mask (6d21:04b0)", slot);
    if (!pictures(game)) return false;
    if (facing <= 3) return buffer_draw(game, icon, 0, x * 3, y * 3, "6d21:04b0");
    cok_picture mirrored = {0};
    if (cok_picture_create(&mirrored, icon->units, icon->height, 1, 1) != COK_PICTURE_OK ||
        cok_picture_mirror(&mirrored, icon) != COK_PICTURE_OK) { /* 127f:0b94 */
        cok_picture_free(&mirrored);
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
        return false;
    }
    /* What 127f:0b94 leaves on the stack (see cok_combat.mirrored). The
     * Tandy's swaps each byte (127f:0b63), the mask's after the pixels',
     * the last the first of the mask's last row, its locals that byte
     * twice; the EGA's reverses each plane byte (0a51), the last the
     * mask's of the last row's first unit, a bit set for each of its 8
     * pixels transparent, also twice; the CGA's moves each mirrored word
     * (0ad6, then Move), whose count, 2, lies there. */
    size_t last = (size_t)(icon->height - 1) * icon->units * 4;
    uint8_t byte = mirrored.mask[last + icon->units * 4 - 1];
    if (game->display == COK_DISPLAY_EGA) {
        byte = 0;
        for (unsigned i = 0; i < 8; ++i) {
            unsigned two = icon->mask[last + i / 2];
            if (((i & 1) ? two & 15u : two >> 4) != 0) byte = (uint8_t)(byte | 1u << i);
        }
    }
    game->combat.mirrored =
        (uint16_t)(game->display == COK_DISPLAY_CGA ? 2u : (unsigned)byte << 8 | byte);
    ++game->combat.mirrors;
    bool ok = buffer_draw(game, &mirrored, 0, x * 3, y * 3, "6d21:04b0");
    cok_picture_free(&mirrored);
    return ok;
}

/* Combatant n's facing (combat record +9). */
static uint8_t facing_of(const cok_character *c)
{
    return cok_character_combat(c)->facing;
}

/* Draw combatant n's icon, ready, at its screen position if it is partly
 * shown (6beb:00fc, 02aa). */
static bool draw_combatant(cok_adventure *game, uint8_t n, const char *where)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    const cok_combatant *e = &game->combat.combatant[n];
    if (n > COK_COMBATANTS || e->character == NULL)
        return fail(game, "combatant %u has no record (%s)", n, where);
    bool shown;
    if (!cok_combat_visible(&game->combat, cok_game_rules(game), e->character->record, false,
                            &shown))
        return fail(game, "combatant %u's footprint is past the table (6beb:06ef, %s)", n, where);
    if (!shown) return true;
    return cok_arena_icon(game, e->screen_x, e->screen_y, facing_of(e->character), 0,
                          cok_field_u8(L, e->character->record, COK_FIELD_ICON));
}

/* 6beb:07a9: scroll toward x, y (cok_combat_scroll), and if it does, draw
 * the 49 tiles shown. */
static bool scroll(cok_adventure *game, int8_t x, int8_t y, uint8_t margin, bool *redrew)
{
    cok_combat *c = &game->combat;
    *redrew = cok_combat_scroll(c, x, y, margin);
    if (!*redrew) return true;
    /* A game that draws its own ground (adventure.h's arena_view) draws the
     * view from the map at its corner, not the 4-bit tiles below. */
    const cok_drawing *drawing = cok_adventure_drawing(game);
    if (drawing != NULL && drawing->arena_view != NULL)
        return drawing->arena_view(game) || own_failed(game);
    for (int row = 0; row < 7; ++row)
        for (int column = 0; column < 7; ++column)
            if (!terrain(game, column * 3, row * 3, s8(c->view_x + column), s8(c->view_y + row),
                         "6beb:07a9"))
                return false;
    return true;
}

/* 6beb:00fc: the terrain of each cell of the cursor's footprint (map +5)
 * at x, y that is shown, with the cursor's box over it while it is on
 * (map +4); then the icon of the cell's combatant if it is partly shown. */
static bool cursor(cok_adventure *game, int8_t x, int8_t y)
{
    cok_combat *c = &game->combat;
    int8_t sx = s8(x - c->view_x), sy = s8(y - c->view_y);
    if (c->cursor_size >= cok_data_count(cok_game_rules(game)->data, COK_DATA_FOOTPRINTS, 0))
        return fail(game, "the cursor's footprint %u is past the table (6beb:00fc)",
                    c->cursor_size);
    size_t cells = cok_data_count(cok_game_rules(game)->data, COK_DATA_FOOTPRINTS, 1);
    for (unsigned k = 0; k < cells; ++k) {
        int8_t dx, dy;
        if (!cok_combat_footprint(cok_game_rules(game), c->cursor_size, k, &dx, &dy)) continue;
        if (!cok_combat_on_view(s8(sx + dx), s8(sy + dy))) continue;
        if (!terrain(game, (sx + dx) * 3, (sy + dy) * 3, x + dx, y + dy, "6beb:00fc")) return false;
        if (c->cursor != 0 && !cok_arena_icon(game, s8(sx + dx), s8(sy + dy), 0, 0,
                                              cok_game_rules(game)->commands.cursor_slot))
            return false;
    }
    uint8_t occupant, value;
    cok_combat_cell(c, x, y, &occupant, &value);
    return occupant == 0 || draw_combatant(game, occupant, "6beb:00fc");
}

bool cok_arena_erase(cok_adventure *game, int8_t xs, int8_t ys, uint8_t n)
{
    if (!map_there(game, "6beb:0500")) return false;
    cok_combat *c = &game->combat;
    int8_t mx = s8(c->view_x + xs), my = s8(c->view_y + ys);
    if (n == 0) {
        uint8_t value;
        cok_combat_cell(c, mx, my, &n, &value);
    }
    if (n == 0)
        return !cok_combat_on_view(xs, ys) || terrain(game, xs * 3, ys * 3, mx, my, "6beb:0500");
    if (n > COK_COMBATANTS) return fail(game, "combatant %u is past the table (6beb:0500)", n);
    const cok_combatant *e = &c->combatant[n];
    xs = e->screen_x;
    ys = e->screen_y;
    mx = s8(c->view_x + xs);
    my = s8(c->view_y + ys);
    if (e->size >= cok_data_count(cok_game_rules(game)->data, COK_DATA_FOOTPRINTS, 0))
        return fail(game, "combatant %u's footprint %u is past the table (6beb:0500)", n, e->size);
    size_t cells = cok_data_count(cok_game_rules(game)->data, COK_DATA_FOOTPRINTS, 1);
    for (unsigned k = 0; k < cells; ++k) {
        int8_t dx, dy;
        if (!cok_combat_footprint(cok_game_rules(game), e->size, k, &dx, &dy)) continue;
        if (!cok_combat_on_view(s8(xs + dx), s8(ys + dy))) continue;
        if (!terrain(game, (xs + dx) * 3, (ys + dy) * 3, mx + dx, my + dy, "6beb:0500"))
            return false;
    }
    return true;
}

bool cok_arena_redraw_cell(cok_adventure *game, int8_t x, int8_t y)
{
    if (!map_there(game, "6beb:02aa")) return false;
    cok_combat *c = &game->combat;
    if (!cok_arena_erase(game, s8(x - c->view_x), s8(y - c->view_y), 0)) return false;
    uint8_t occupant, value;
    cok_combat_cell(c, x, y, &occupant, &value);
    return occupant == 0 || draw_combatant(game, occupant, "6beb:02aa");
}

bool cok_arena_centre(cok_adventure *game, int8_t x, int8_t y, uint8_t margin, uint8_t dir)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (!map_there(game, "6beb:096b")) return false;
    if (dir > 8) return fail(game, "direction %u is past the steps (DS:1ed6, 6beb:096b)", dir);
    cok_combat *c = &game->combat;
    int8_t tx = s8(x + cok_step_x[dir]), ty = s8(y + cok_step_y[dir]);
    bool redrew;
    if (!scroll(game, tx, ty, margin, &redrew)) return false;
    /* Every combatant that can act or whose status is 10, from 1 to the
     * count; the original reads the empty entry's record before its size,
     * which is 0. */
    for (unsigned n = 1; redrew && n <= c->count && n <= COK_COMBATANTS; ++n) {
        const cok_combatant *e = &c->combatant[n];
        if (e->size == 0 || e->character == NULL) continue;
        const uint8_t *r = e->character->record;
        if (cok_field_u8(L, r, COK_FIELD_STATUS) != 10 && cok_field_u8(L, r, COK_FIELD_ACTIVE) == 0)
            continue;
        if (!draw_combatant(game, (uint8_t)n, "6beb:096b")) return false;
    }
    if (!cok_arena_redraw_cell(game, x, y)) return false;
    if (!cok_combat_on_view(s8(tx - c->view_x), s8(ty - c->view_y))) {
        if (tx > COK_COMBAT_WIDTH - 1) tx = COK_COMBAT_WIDTH - 1;
        if (tx < 0) tx = 0;
        if (ty > COK_COMBAT_HEIGHT - 1) ty = COK_COMBAT_HEIGHT - 1;
        if (ty < 0) ty = 0;
    }
    if (!cursor(game, tx, ty)) return false;
    return cok_arena_show(game);
}

bool cok_arena_redraw(cok_adventure *game)
{
    if (!map_there(game, "6346:300f")) return false;
    cok_adventure_screen(game, COK_SCREEN_COMBAT); /* 1128:04c1 */
    cok_combat *c = &game->combat;
    return cok_arena_centre(game, s8(c->view_x + 3), s8(c->view_y + 3), 0xff, 8);
}

/* c's combatant, or false (6beb:0c43 giving 0, whose entry the original
 * reads or writes as the count). */
static bool combatant_of(cok_adventure *game, const cok_character *c, uint8_t *n,
                         const char *where)
{
    *n = cok_combat_index(&game->combat, c->record);
    if (*n != 0 && c->combat != NULL) return true;
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t stored = cok_field_u8_at(L, c->record, COK_FIELD_NAME, 0);
    return fail(game, "%.*s is not a combatant (6beb:0c43, %s)", stored > 15 ? 15 : stored,
                (const char *)c->record + cok_field_offset_at(L, COK_FIELD_NAME, 1), where);
}

static bool shown_whole(cok_adventure *game, const cok_character *c, bool *whole,
                        const char *where)
{
    if (cok_combat_visible(&game->combat, cok_game_rules(game), c->record, true, whole))
        return true;
    return fail(game, "a footprint past the table (6beb:06ef, %s)", where);
}

bool cok_arena_pose(cok_adventure *game, cok_character *c, uint8_t pose, uint8_t image,
                    bool hide)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (!map_there(game, "6beb:0ad8")) return false;
    cok_combat *cb = &game->combat;
    uint8_t n;
    bool whole, shown;
    if (!combatant_of(game, c, &n, "6beb:0ad8") || !shown_whole(game, c, &whole, "6beb:0ad8"))
        return false;
    if (!whole && cb->show_actions &&
        !cok_arena_centre(game, cok_combat_x(cb, c->record), cok_combat_y(cb, c->record), 3, 8))
        return false;
    if (((pose >> 2) != (c->combat->facing >> 2) || image != 0 || hide) && cb->show_actions &&
        !cok_arena_erase(game, 0, 0, n))
        return false;
    /* A record with the battle's facing effect (dqk 5837:09ab:0a4b, 177e:1734 with 0xd5)
     * faces 2, and its pose is drawn as 2. The erase above has the given pose. */
    const cok_combat_block *B = cok_game_rules(game)->combat.combat_block;
    if (B != NULL && B->facing_effect != 0 &&
        cok_character_find_effect(c, B->facing_effect) != NULL)
        pose = 2;
    c->combat->facing = pose;
    if (hide) return true;
    if (!cok_combat_visible(cb, cok_game_rules(game), c->record, false, &shown))
        return fail(game, "a footprint past the table (6beb:06ef, 6beb:0ad8)");
    if (!shown || !cb->show_actions) return true;
    const cok_combatant *e = &cb->combatant[n];
    if (!cok_arena_icon(game, e->screen_x, e->screen_y, pose, image,
                        cok_field_u8(L, c->record, COK_FIELD_ICON)))
        return false;
    return cok_arena_show(game);
}

bool cok_arena_turn(cok_adventure *game, cok_character *c, uint8_t margin, bool cursor_on)
{
    if (!map_there(game, "6beb:12ef")) return false;
    cok_combat *cb = &game->combat;
    /* Only the centring needs c to be a combatant: the footprint of one
     * that is not is entry 0's size, which the count overlays, and is
     * put back at once. */
    uint8_t n = cok_combat_index(cb, c->record);
    if (cb->show_actions && !combatant_of(game, c, &n, "6beb:12ef")) return false;
    cb->cursor = cursor_on;
    cb->cursor_size = cok_combat_size(cb, c->record);
    bool ok = !cb->show_actions || cok_arena_centre(game, cok_combat_x(cb, c->record),
                                                    cok_combat_y(cb, c->record), margin, 8);
    cb->cursor = 0;
    cb->cursor_size = 1;
    return ok;
}

cok_character cok_arena_freed;

/* The record pointer entry b of the body table (DS:69ee + 7b) reads from
 * the lists of also: the exploding list's for 0x31, 0x35 and 0x39, the
 * spell targets' for 0xdb + 4j; NULL with *other set for any other b. */
static const cok_character *reached(const cok_arena_reachable *also, unsigned b, bool *other)
{
    *other = false;
    if (b == 0x31 || b == 0x35 || b == 0x39)
        return also != NULL ? also->exploding[(b - 0x31) / 4] : NULL;
    if (b >= 0xdb && b <= 0xff && (b - 0xdb) % 4 == 0)
        return also != NULL ? also->targets[(b - 0xdb) / 4] : NULL;
    *other = true;
    return NULL;
}

/* Whether entry b of the body table is c, for the bytes that read a
 * record pointer the port holds: false with *known clear for any other,
 * and for an entry of a record freed since (cok_arena_freed), whose
 * address c could have taken. */
static bool entry_is(const cok_combat *cb, const cok_arena_reachable *also, unsigned b,
                     const cok_character *c, bool *known)
{
    *known = true;
    if (b == 0 || b == 0x24) return false;
    if (b >= 1 && b <= COK_COMBAT_BODIES) return cb->body[b - 1].character == c;
    bool other;
    const cok_character *e = reached(also, b, &other);
    if (other || e == &cok_arena_freed) *known = false;
    return e == c;
}

/* Whether a body is not laid over cell: the cloud's and, where the game says, the pool's
 * (6beb:0e08; dkk 6f03:0fbd's set at CS:0f9d), or the game's own list (dqk 5837:0d55's 0x1d, 0x1c
 * and 0x46). */
static bool body_spared(const cok_rules_fight *F, uint8_t cell)
{
    if (F->body_spared != NULL) {
        for (const uint8_t *t = F->body_spared; *t != 0; ++t)
            if (*t == cell) return true;
        return false;
    }
    return cell == F->cloud_tile || (F->body_spares_pool && cell == F->pool_tile);
}

bool cok_arena_kill(cok_adventure *game, cok_character *c, int stale,
                    const cok_arena_reachable *also)
{
    const cok_rules_fight *F = &cok_game_rules(game)->fight;
    if (game->vm.mode != 5) {
        sound(game, F->kill_sound); /* DS:1e52; dqk 1a62:0949 for the pause */
        cok_arena_pause(game);
        return true;
    }
    if (!map_there(game, "6beb:0e08")) return false;
    cok_combat *cb = &game->combat;
    /* The search for a body of c by the stale byte (see arena.h), or (dkk
     * 6f03:0fbd) among the bodies 1-8. */
    bool known;
    if (F->kill_finds_body) {
        for (unsigned b = 0; b < COK_COMBAT_BODIES; ++b)
            if (cb->body[b].character == c) return true;
    } else if (stale == COK_ARENA_STALE_UNKNOWN) {
        for (unsigned b = 0; b < 256; ++b) {
            bool other;
            if (entry_is(cb, also, b, c, &known) || reached(also, b, &other) == &cok_arena_freed)
                return fail(game, "whether a body is found depends on a byte the stack holds "
                                  "(6beb:0e08)");
        }
    } else {
        if (entry_is(cb, also, (unsigned)stale & 0xffu, c, &known)) return true;
        if (!known || stale < 0 || stale > 0xff)
            return fail(game, "the body table's entry %d is past it (6beb:0e08)", stale);
    }
    uint8_t n;
    bool whole;
    if (!combatant_of(game, c, &n, "6beb:0e08") || !shown_whole(game, c, &whole, "6beb:0e08"))
        return false;
    int8_t x = cok_combat_x(cb, c->record), y = cok_combat_y(cb, c->record);
    if (!whole && !cok_arena_centre(game, x, y, 3, 8)) return false;
    if (!cok_arena_erase(game, 0, 0, n)) return false;
    sound(game, F->kill_sound);
    const cok_combatant *e = &cb->combatant[n];
    if (e->size >= cok_data_count(cok_game_rules(game)->data, COK_DATA_FOOTPRINTS, 0))
        return fail(game, "combatant %u's footprint %u is past the table (6beb:0e08)", n, e->size);
    /* The skull flashes over each cell of the footprint that is shown: through the game's icon
     * hook where it draws its own ground (dqk 204c:030f, icon slot 0x18, facing 3), else on the
     * 4-bit buffer (arena.c's saved picture). */
    const cok_drawing *own = own_ground(game);
    size_t cells = cok_data_count(cok_game_rules(game)->data, COK_DATA_FOOTPRINTS, 1);
    for (unsigned k = 0; k < 9; ++k) {
        const cok_picture *skull = &game->icons[SLOT_SKULL][k % 2];
        if (own == NULL && skull->pixels == NULL)
            return fail(game, "the skull's icon is not loaded (6beb:0e08)");
        for (unsigned j = 0; j < cells; ++j) {
            int8_t dx, dy;
            if (!cok_combat_footprint(cok_game_rules(game), e->size, j, &dx, &dy)) continue;
            int ex = e->screen_x + dx, ey = e->screen_y + dy;
            if (!cok_combat_on_view(s8(ex), s8(ey))) continue;
            if (own != NULL) {
                if (!cok_arena_icon(game, s8(ex), s8(ey), 3, k % 2, SLOT_SKULL)) return false;
            } else if (!save_draw(game, skull, 0, ex * 3, ey * 3, "6beb:0e08")) {
                return false;
            }
        }
        if (!cok_arena_show(game)) return false;
        cok_arena_wait(game, 10);
    }
    /* A party member (combat +0x13 clear) leaves a body, unless its status is the game's no-body
     * status (dqk 5837:0d55's 8: then no body and no cell changes). */
    const cok_rules *rules = cok_game_rules(game);
    unsigned status = cok_combat_field_word(rules, c->record, COK_FIELD_STATUS);
    bool laid = c->combat->not_party == 0 &&
                (F->kill_no_body_status == 0 || status != F->kill_no_body_status);
    if (laid) {
        if (cb->bodies >= COK_COMBAT_BODIES)
            return fail(game, "a ninth body overruns the table (DS:69ee, 6beb:0e08)");
        if (x < 0 || x >= COK_COMBAT_WIDTH || y < 0 || y >= COK_COMBAT_HEIGHT)
            return fail(game, "a body off the map is written outside it (6beb:0e08)");
        uint8_t cell = cb->cells[y][x], under = cell;
        /* dkk 6f03:152e: under a cloud there, the terrain it kept; under a
         * body, the last one's cell. */
        if (F->kill_finds_body) under = cok_cloud_under(game, x, y, cell);
        cok_combat_body *b = &cb->body[cb->bodies++];
        b->character = c;
        b->x = x;
        b->y = y;
        b->cell = under;
        /* Dark Queen's status 7 leaves a stone (0x1e) where the body lies. */
        uint8_t tile = F->kill_stone_status != 0 && status == F->kill_stone_status
                           ? F->kill_stone_tile
                           : COK_COMBAT_BODY;
        if (!body_spared(F, cell)) cb->cells[y][x] = tile;
    }
    cok_arena_pause(game); /* 1521:0b4b; dqk 1a62:0949 */
    if (!cok_arena_erase(game, 0, 0, n)) return false;
    cb->combatant[n].size = 0;
    if (!cok_combat_occupy(cb, cok_game_rules(game)))
        return fail(game, "a footprint is written outside the occupants (6beb:0375)");
    if (!cok_arena_centre(game, s8(cb->view_x + 3), s8(cb->view_y + 3), 3, 8)) return false;
    c->combat->initiative = 0;
    c->combat->movement = 0;
    if (F->kill_clears_spell) c->combat->spell = 0;
    c->combat->guarding = 0;
    return true;
}

/* Icons. */

/* 6d21:01d0 on the length characters of name, which may hold a NUL, with
 * file the digit's ECL file (DS:5782). */
static bool load_icon(cok_adventure *game, const char *name, size_t length, uint8_t id,
                      uint8_t slot, uint8_t file)
{
    if (slot >= cok_icon_slots(game))
        return fail(game, "icon slot %u is past the icon table (DS:%04x + 8 * slot)", slot,
                    cok_game_rules(game)->startup.icon_table);
    char path[32];
    bool cpic = false;
    /* The names 6d21:01d0 knows (the rules' icon_head, icon_body and
     * missiles; and ICON, which names no file of Champions'). */
    const cok_rules_archives *a = &cok_game_rules(game)->archives;
    size_t head = strlen(a->icon_head), body = strlen(a->icon_body);
    size_t missiles = strlen(a->missiles);
    if ((length >= head && memcmp(name, a->icon_head, head) == 0) ||
        (length >= body && memcmp(name, a->icon_body, body) == 0)) {
        if (toupper((unsigned char)name[length - 1]) == 'T') id = (uint8_t)(id + 0x40);
        /* The last character dropped: the letter, or "D" of a bare name. */
        snprintf(path, sizeof path, "%.*s", (int)(length - 1 < 16 ? length - 1 : 16), name);
    } else if ((length == missiles && memcmp(name, a->missiles, missiles) == 0) ||
               (length == 4 && memcmp(name, "ICON", 4) == 0)) {
        snprintf(path, sizeof path, "%.*s", (int)length, name);
    } else {
        /* Str into a string of 1: the first digit of the file's number
         * (the rules' file_digit), or none where it is 0 (Dark Queen's
         * CPIC.TLB, CBODY.TLB and COMSPR.TLB have no digit). */
        char digit = a->file_digit(file);
        int n = snprintf(path, sizeof path, "%.*s", (int)(length < 16 ? length : 16), name);
        if (digit != 0) snprintf(path + n, sizeof path - (size_t)n, "%c", digit);
        cpic = true;
    }
    for (unsigned image = 0; image < 2; ++image) {
        uint8_t record = (uint8_t)(id + 0x80 * image);
        cok_picture *icon = &game->icons[slot][image];
        if (cok_adventure_load_image(game, path, record, 0, icon)) { /* 127f:0111 */
            bool missile = !cpic && length == missiles && memcmp(name, a->missiles, missiles) == 0;
            const cok_rules_startup *S = &cok_game_rules(game)->startup;
            if (((cpic && !S->icons_unrecoloured) || (missile && S->missiles_recoloured)) &&
                game->display != COK_DISPLAY_CGA) { /* 6d21:0408, 0478; dkk 7090:016f */
                uint8_t same[16], black[16];
                colour_table(cok_game_rules(game)->data, COK_DATA_SAME_COLOURS, same);
                colour_table(cok_game_rules(game)->data, COK_DATA_BLACK_COLOURS, black);
                if (cok_picture_recolor(icon, same, black, 0, NULL) != COK_PICTURE_OK) {
                    cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
                    return false;
                }
            }
            continue;
        }
        bool no_file;
        size_t size;
        uint8_t *data = cok_adventure_find_record(game, path, record, &size, &no_file);
        free(data);
        if (no_file) {
            cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "%s", game->error);
            return false;
        }
        cok_adventure_log(game, "error", game->error);
    }
    cok_adventure_flush(game); /* 1614:045c */
    return true;
}

bool cok_arena_load_icon(cok_adventure *game, const char *name, uint8_t id, uint8_t slot)
{
    const cok_drawing *d = cok_adventure_drawing(game);
    if (d != NULL && d->arena_load_icon != NULL)
        return d->arena_load_icon(game, name, id, slot) || own_failed(game);
    return load_icon(game, name, strlen(name), id, slot, game->vm.file);
}

void cok_arena_free_icon(cok_adventure *game, uint8_t slot)
{
    if (slot >= cok_icon_slots(game)) return;
    for (size_t image = 0; image < 2; ++image) cok_picture_free(&game->icons[slot][image]);
}

bool cok_arena_compose(const cok_picture *head, cok_picture *body)
{
    if (head->pixels == NULL || head->mask == NULL || body->pixels == NULL || body->mask == NULL ||
        head->frame_size > body->frame_size)
        return false;
    for (size_t i = 0; i < head->frame_size; ++i) {
        body->pixels[i] |= head->pixels[i];
        body->mask[i] &= head->mask[i];
    }
    return true;
}

bool cok_arena_party_icon(cok_adventure *game, cok_character *c, bool colours)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    const cok_data_segment *D = cok_game_rules(game)->data;
    uint8_t same[16], black[16];
    colour_table(D, COK_DATA_SAME_COLOURS, same);
    colour_table(D, COK_DATA_BLACK_COLOURS, black);
    const uint8_t *r = c->record;
    uint8_t size = cok_field_u8(L, r, COK_FIELD_ICON_SIZE);
    uint8_t slot = cok_field_u8(L, r, COK_FIELD_ICON);
    if (size > 2)
        return fail(game, "icon size %u reads its letter from the strings after DS:0877 "
                          "(4b6d:0817)", size);
    static const char letters[3] = {'\0', 'S', 'T'}; /* DS:0875 */
    /* "CHEAD" and "CBODY" (the rules' icon_head and icon_body) and the
     * letter, a NUL for none, which load_icon is given too. */
    const cok_rules_archives *a = &cok_game_rules(game)->archives;
    char head[16], body[16];
    snprintf(head, sizeof head - 1, "%s", a->icon_head);
    snprintf(body, sizeof body - 1, "%s", a->icon_body);
    size_t head_length = strlen(head), body_length = strlen(body);
    head[head_length++] = letters[size];
    body[body_length++] = letters[size];
    if (!load_icon(game, head, head_length, cok_field_u8(L, r, COK_FIELD_ICON_HEAD), SLOT_HEAD,
                   1) ||
        !load_icon(game, body, body_length, cok_field_u8(L, r, COK_FIELD_ICON_BODY), slot, 1))
        return false;
    bool ok = true;
    for (unsigned image = 0; image < 2 && ok; ++image) {
        cok_picture *icon = &game->icons[slot][image];
        if (!cok_arena_compose(&game->icons[SLOT_HEAD][image], icon)) {
            ok = fail(game, "a character's head or body (+0x135, +0x136: %u, %u) is not there to "
                            "compose (4b6d:0784)", cok_field_u8(L, r, COK_FIELD_ICON_HEAD),
                            cok_field_u8(L, r, COK_FIELD_ICON_BODY));
            break;
        }
        if (game->display != COK_DISPLAY_CGA) /* 4b6d:08e0, 0938 */
            ok = cok_picture_recolor(icon, same, black, 0, NULL) == COK_PICTURE_OK;
    }
    if (ok && colours) {
        uint8_t to[16];
        memcpy(to, same, sizeof to);
        for (unsigned k = 0; k < 6; ++k) {
            uint8_t colour = cok_data_u8_at(D, COK_DATA_ICON_COLOURS, k + 1);
            to[colour] = cok_field_u8_at(L, r, COK_FIELD_ICON_COLOURS, k + 1) & 15;
            to[colour + 8] = cok_field_u8_at(L, r, COK_FIELD_ICON_COLOURS, k + 1) >> 4;
        }
        for (unsigned image = 0; image < 2 && ok; ++image)
            ok = cok_picture_recolor(&game->icons[slot][image], same, to, 0, NULL) ==
                 COK_PICTURE_OK;
    }
    cok_arena_free_icon(game, SLOT_HEAD); /* 6d21:0156 */
    if (!ok && game->vm.status == COK_ECL_OK)
        cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
    if (ok) cok_adventure_flush(game); /* 4b6d:0a66 */
    return ok;
}

bool cok_arena_join(cok_adventure *game, uint8_t file)
{
    /* A game whose party's combat icons the game loads itself (Dark Queen's:
     * dark_queen.c's member_icon, with no CHEAD) loads none here. */
    if (!cok_game_rules(game)->startup.party_icons) return true;
    const cok_character_layout *L = cok_game_rules(game)->character;
    for (size_t i = 0; i < game->party.count; ++i) {
        cok_character *c = game->party.members[i];
        const uint8_t *r = c->record;
        const char *icons = cok_game_rules(game)->archives.icons;
        bool ok = cok_field_u8(L, r, COK_FIELD_NPC) < 0x80
                      ? cok_arena_party_icon(game, c, true)
                      : load_icon(game, icons, strlen(icons),
                                  cok_field_u8(L, r, COK_FIELD_MONSTER_ID),
                                  cok_field_u8(L, r, COK_FIELD_ICON), file);
        if (!ok) return false;
    }
    return true;
}

/* The panel and messages. */

/* The window is full: wait for a key (1614:025b), as PRINT pages. */
static void page(void *context)
{
    cok_adventure_wait_key(context);
}

/* Print text wrapped in window from the cursor, clearing it first, without
 * logging it (1521:04ac). */
static void wrap(cok_adventure *game, const char *text, cok_text_window window)
{
    cok_adventure_wrap(game, &game->vm.cursor, text, window, 10, true, page);
}

static void text_at(cok_adventure *game, const char *text, int x, int y, uint8_t fg)
{
    cok_text_string(&game->screen, &game->font, text, x, y, fg, 0); /* 1521:0353 */
}

/* 6346:1883, logging the name and text if log. */
static void say(cok_adventure *game, cok_character *c, const char *text, uint8_t row, bool wait,
                bool log)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (game->vm.mode != 5) {
        const cok_drawing *own = cok_adventure_drawing(game);
        if (own != NULL && own->camp_say != NULL) own->camp_say(game, c->record, text, wait);
        else cok_camp_say(game, c->record, text, wait);
        return;
    }
    clear_cells(game, 0x17, row, 0x26, 0x15);
    cok_item_draw_name(game, c->record, 0x17, row, false); /* 6346:199d */
    if (log) {
        char name[16];
        uint8_t stored = cok_field_u8_at(L, c->record, COK_FIELD_NAME, 0);
        snprintf(name, sizeof name, "%.*s", stored > 15 ? 15 : stored,
                 (const char *)c->record + cok_field_offset_at(L, COK_FIELD_NAME, 1));
        cok_adventure_log(game, "print", name);
        cok_adventure_print(game, text, (cok_text_window){0x17, row + 1, 0x26, 0x15}, 10, true);
    } else {
        wrap(game, text, (cok_text_window){0x17, row + 1, 0x26, 0x15});
    }
    if (!wait || game->vm.abort) return;
    cok_adventure_wait(game, game->speed * 100u);
    cok_arena_clear_text(game);
}

bool cok_arena_say(cok_adventure *game, cok_character *c, const char *text, uint8_t row,
                   bool wait)
{
    /* Below row 20 the text's window ends above where it starts: the
     * original prints it over the frame's row 22 and below, which the
     * port's text routines do not. */
    if (game->vm.mode == 5 && row > 20)
        return fail(game, "text said from row %u runs below the side panel over the frame "
                          "(6346:1883)", row);
    const cok_drawing *own = own_ground(game);
    if (game->vm.mode == 5 && own != NULL) {
        if (own->arena_say == NULL)
            return fail(game, "text in the battle is not drawn on this game's screen yet "
                              "(parts 11-12)");
        if (own->arena_say(game, c, text, row, wait)) return true;
        /* As cok_arena_panel: a failure that left the error text alone is reported here. */
        if (!game->vm.abort) own_failed(game);
        return false;
    }
    say(game, c, text, row, wait, true);
    return true;
}

void cok_arena_name(cok_adventure *game, cok_character *c, int x, int y)
{
    const cok_drawing *own = cok_adventure_drawing(game);
    if (own != NULL && own->arena_name != NULL)
        own->arena_name(game, c, x, y); /* dqk 177e:1697 */
    else
        cok_item_draw_name(game, c->record, x, y, false); /* 6346:199d */
}

bool cok_arena_report(cok_adventure *game, const char *text, cok_text_window window)
{
    const cok_drawing *own = cok_adventure_drawing(game);
    if (own == NULL || own->arena_report == NULL) {
        wrap(game, text, window);
        return true;
    }
    if (own->arena_report(game, text, window)) return true;
    /* As cok_arena_say: a failure that left the error text alone is reported here. */
    if (!game->vm.abort) own_failed(game);
    return false;
}

void cok_arena_clear_text(cok_adventure *game)
{
    if (game->vm.mode == 5) {
        const cok_drawing *own = cok_adventure_drawing(game);
        if (own != NULL && own->arena_clear_text != NULL)
            own->arena_clear_text(game); /* dqk 177e:1665 */
        else
            clear_cells(game, 0x17, 0x0a, 0x26, 0x15);
    } else {
        const cok_drawing *own = cok_adventure_drawing(game);
        if (own != NULL && own->camp_clear_text != NULL) own->camp_clear_text(game);
        else cok_camp_clear_text(game);
    }
}

bool cok_arena_text(cok_adventure *game, int x, int y, const char *text, uint8_t fg, uint8_t bg)
{
    const cok_drawing *own = cok_adventure_drawing(game);
    if (own != NULL && own->arena_text != NULL) {
        if (own->arena_text(game, x, y, text, fg, bg)) return true;
        /* As cok_arena_say: a failure that left the error text alone is reported here. */
        if (!game->vm.abort) own_failed(game);
        return false;
    }
    cok_text_string(&game->screen, &game->font, text, x, y, fg, bg);
    return true;
}

void cok_arena_wait(cok_adventure *game, unsigned ms)
{
    const cok_drawing *own = cok_adventure_drawing(game);
    if (own != NULL && own->wait != NULL)
        own->wait(game, ms); /* dqk 1df9:052a */
    else
        cok_adventure_wait(game, ms);
}

void cok_arena_pause(cok_adventure *game)
{
    const cok_drawing *own = cok_adventure_drawing(game);
    if (own != NULL && own->pause != NULL)
        own->pause(game); /* dqk 1a62:0949 */
    else
        cok_adventure_wait(game, game->speed * 100u); /* 1521:0b4b */
}

void cok_arena_clear_bar(cok_adventure *game)
{
    const cok_drawing *own = cok_adventure_drawing(game);
    if (own != NULL && own->clear_bar != NULL)
        own->clear_bar(game); /* dqk 1bdb:036c */
    else
        cok_text_clear(&game->screen, &game->font, 40, 0, 24, 0); /* 67b5:0c7b */
}

void cok_arena_notice(cok_adventure *game, const char *text)
{
    const cok_drawing *own = cok_adventure_drawing(game);
    if (own != NULL && own->notice != NULL)
        own->notice(game, text); /* dqk 177e:153c */
    else
        cok_camp_notice(game, text); /* 6346:1827 */
}

bool cok_arena_panel(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    const cok_rules_fight_words *W = &cok_game_rules(game)->fight.words;
    cok_combat *cb = &game->combat;
    if (!cb->panel) return true;
    const cok_drawing *own = cok_adventure_drawing(game);
    if (own != NULL && own->arena_panel != NULL) {
        cb->panel = false;
        if (own->arena_panel(game, c)) return true;
        /* A hook that failed through cok_adventure_fail (its own status, e.g. not yet ported)
         * has reported itself; only a failure that left the error text alone is reported here. */
        if (!game->vm.abort) own_failed(game);
        return false;
    }
    if (own_ground(game) != NULL)
        return fail(game, "the side panel is not drawn on this game's screen yet (parts 11-12)");
    cb->panel = false;
    const uint8_t *r = c->record;
    clear_cells(game, 0x17, 1, 0x26, 0x15);
    say(game, c, " ", 1, false, false);
    char text[48];
    text_at(game, W->hit_points, 0x17, 3, 10);
    snprintf(text, sizeof text, "%u", cok_field_u8(L, r, COK_FIELD_HIT_POINTS)); /* 6346:0a0d */
    text_at(game, text, 0x21, 3,
            cok_field_u8(L, r, COK_FIELD_HIT_POINTS) < cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS)
                ? 14
                : 10);
    text_at(game, "AC", 0x17, 5, 10);
    uint8_t ac = cok_field_u8(L, r, COK_FIELD_AC); /* 6346:0984 */
    snprintf(text, sizeof text, "%s%u", ac > 60 ? "-" : "", (unsigned)abs(ac - 60) & 0xffu);
    text_at(game, text, 0x1a, 5, 10);
    game->vm.cursor.y = 5;
    if (c->slots[0] != 0) {
        char name[41];
        if (!cok_item_name(game, c->items[c->slots[0] - 1], false, name)) return false;
        wrap(game, name, (cok_text_window){0x17, 7, 0x26, 9});
    }
    int row = game->vm.cursor.y + 2;
    if (cok_field_u8(L, r, COK_FIELD_ACTIVE) == 0) {
        char status[256];
        const cok_data_segment *D = cok_game_rules(game)->data;
        if (!cok_data_string(D,
                             (uint16_t)cok_data_offset(D, COK_DATA_STATUS_NAMES,
                                                       cok_field_s8(L, r, COK_FIELD_STATUS)),
                             status))
            return fail(game, "status %u has no name the original can show (DS:1330, 6346:0af6)",
                        cok_field_u8(L, r, COK_FIELD_STATUS));
        text_at(game, status, 0x17, row, 15);
    } else if (cok_combat_helpless(c, cok_game_rules(game))) { /* 6346:0cdb */
        text_at(game, W->helpless, 0x17, row, 15);
    } else if (cok_character_combat(c)->spell > 0) {
        text_at(game, W->casting, 0x17, row, 15);
    }
    return true;
}

/* Missiles and flashes. */

/* The game's own missile hooks (adventure.h's arena_missile_*), or a stop where it has none. */
static bool own_missile_hooks(cok_adventure *game, const cok_drawing *own)
{
    if (own->arena_missile_frame != NULL && own->arena_missile_draw != NULL &&
        own->arena_missile_restore != NULL)
        return true;
    return fail(game, "a missile is not drawn on this game's ground yet (parts 11-12)");
}

bool cok_arena_missile_frame(cok_adventure *game, uint8_t slot, uint8_t image, uint8_t frame,
                             bool mirror)
{
    const cok_drawing *own = own_ground(game);
    if (own != NULL) {
        if (!own_missile_hooks(game, own)) return false;
        return own->arena_missile_frame(game, slot, image, frame, mirror) || own_failed(game);
    }
    if (!pictures(game)) return false;
    if (slot >= cok_icon_slots(game) || image > 1)
        return fail(game, "icon slot %u's picture %u is past the icon table (6346:1a26)", slot,
                    image);
    cok_picture *flash = &game->combat.flash;
    if (frame >= flash->frames)
        return fail(game, "the missile's picture %u is past its four (DS:719e, 6346:1a26)", frame);
    const cok_picture *icon = &game->icons[slot][image];
    if (icon->pixels == NULL || icon->mask == NULL || icon->units != flash->units ||
        icon->height != flash->height)
        return fail(game, "icon slot %u is not a picture of 24 by 24 (6346:1a26)", slot);
    cok_picture copy = {0};
    const cok_picture *from = icon;
    if (mirror) {
        if (cok_picture_create(&copy, 3, 24, 1, 1) != COK_PICTURE_OK ||
            cok_picture_mirror(&copy, icon) != COK_PICTURE_OK) {
            cok_picture_free(&copy);
            cok_adventure_fail(game, COK_ECL_LOAD_FAILED, "out of memory");
            return false;
        }
        from = &copy;
    }
    memcpy(flash->pixels + frame * flash->frame_size, from->pixels, flash->frame_size);
    memcpy(flash->mask + frame * flash->frame_size, from->mask, flash->frame_size);
    cok_picture_free(&copy);
    return true;
}

bool cok_arena_missile_frames(cok_adventure *game, uint8_t slot)
{
    /* 6346:1b5b: ready, ready mirrored, attacking mirrored, attacking. */
    static const uint8_t images[4] = {0, 0, 1, 1}, mirrors[4] = {0, 1, 1, 0};
    for (uint8_t frame = 0; frame < 4; ++frame)
        if (!cok_arena_missile_frame(game, slot, images[frame], frame, mirrors[frame] != 0))
            return false;
    return true;
}

bool cok_arena_missile_draw(cok_adventure *game, uint8_t frame, int x, int y)
{
    cok_combat *c = &game->combat;
    if (!map_there(game, "dkk 65cd:39bd")) return false;
    if (frame >= c->flash.frames)
        return fail(game, "the missile's picture %u is past its four (dkk 65cd:39bd)", frame);
    return buffer_draw(game, &c->flash, frame, x, y, "dkk 65cd:39bd");
}

/* Draw the missile's picture frame at unit x, cell row y of the buffer,
 * masked, saving what it covers (127f:09c3 with 5). */
static bool draw_missile(cok_adventure *game, uint8_t frame, int x, int y)
{
    const cok_drawing *own = own_ground(game);
    if (own != NULL) {
        if (!own_missile_hooks(game, own)) return false;
        return own->arena_missile_draw(game, frame, x, y) || own_failed(game);
    }
    cok_combat *c = &game->combat;
    if (frame >= c->flash.frames)
        return fail(game, "the missile's picture %u is past its four (DS:719e, 6346:1ba6)", frame);
    return save_draw(game, &c->flash, frame, x, y, "6346:1ba6");
}

/* The frame drawn by draw_missile put back (restore's place for a game with its own ground). */
static bool restore_missile(cok_adventure *game, int x, int y, const char *where)
{
    const cok_drawing *own = own_ground(game);
    if (own != NULL) {
        if (!own_missile_hooks(game, own)) return false;
        return own->arena_missile_restore(game, x, y) || own_failed(game);
    }
    return restore(game, x, y, where);
}

/* A flight's wait for one frame: delay ms (1962:029c), or 2 * delay for Dark Queen (51c2:00df's
 * 1df9:052a(delay * 2)). */
static void missile_wait(cok_adventure *game, unsigned delay)
{
    cok_arena_wait(game, cok_game_rules(game)->fight.missile_wait_twice ? 2 * delay : delay);
}

bool cok_arena_flash(cok_adventure *game, cok_character *c, uint8_t kind, const char *text)
{
    if (game->vm.mode != 5) {
        say(game, c, text, 10, true, true);
        return true;
    }
    const cok_drawing *own = own_ground(game);
    if (own != NULL && own->arena_flash != NULL) {
        if (own->arena_flash(game, c, kind, text)) return true;
        /* As cok_arena_say: a failure that left the error text alone is reported here. */
        if (!game->vm.abort) own_failed(game);
        return false;
    }
    /* Kind 1's flash, kind 0's burst (the descriptor's slot). */
    uint8_t slot = kind != 0 ? 0x16 : cok_game_rules(game)->fight.burst_slot;
    if (!map_there(game, "6346:228c") || !cok_arena_missile_frames(game, slot))
        return false;
    cok_combat *cb = &game->combat;
    bool whole;
    uint8_t n;
    if (!combatant_of(game, c, &n, "6346:228c") || !shown_whole(game, c, &whole, "6346:228c"))
        return false;
    if (!whole &&
        !cok_arena_centre(game, cok_combat_x(cb, c->record), cok_combat_y(cb, c->record), 3, 8))
        return false;
    sound(game, kind != 0 ? 4 : 3); /* DS:1e50, 1e4e */
    say(game, c, text, 10, false, true);
    uint8_t passes = kind != 0 ? game->speed : 0;
    int8_t x = s8(cb->combatant[n].screen_x * 3), y = s8(cb->combatant[n].screen_y * 3);
    for (unsigned pass = 0; pass <= passes; ++pass) {
        for (uint8_t frame = 0; frame < 4; ++frame) {
            if (!draw_missile(game, frame, x, y)) return false;
            if (!cok_arena_show(game)) return false;
            cok_adventure_wait(game, 70);
            if (!restore(game, x, y, "6346:228c")) return false;
        }
    }
    if (!cok_arena_show(game)) return false;
    if (passes == 0) cok_adventure_wait(game, game->speed * 100u);
    return true;
}

/* Rounds of a missile leaving the view and coming back in: the second
 * comes in near the target, from which it cannot leave. */
enum { MISSILE_ROUNDS = 8 };

bool cok_arena_missile(cok_adventure *game, int x0, int y0, int x1, int y1, uint8_t frames,
                       uint8_t delay)
{
    if (!map_there(game, "6346:1ba6")) return false;
    cok_combat *c = &game->combat;
    /* dkk 65cd:1da5 keeps its ends on the battlefield first (65cd:1d56). */
    if (cok_game_rules(game)->fight.missile_clamped) {
        int *ends[4] = {&x0, &y0, &x1, &y1};
        for (unsigned k = 0; k < 4; ++k) {
            int most = k % 2 == 0 ? COK_COMBAT_WIDTH - 1 : COK_COMBAT_HEIGHT - 1;
            if (*ends[k] < 0) *ends[k] = 0;
            else if (*ends[k] > most) *ends[k] = most;
        }
    }
    /* The step's directions along the line, 148 bytes of 8 (none). */
    uint8_t dirs[148];
    memset(dirs, 8, sizeof dirs);
    cok_combat_line l = {.x0 = (int16_t)(x0 * 3), .y0 = (int16_t)(y0 * 3),
                         .x1 = (int16_t)(x1 * 3), .y1 = (int16_t)(y1 * 3)};
    cok_combat_line_start(&l); /* 6b30:01a5 */
    uint8_t n = 0;
    bool done;
    do {
        done = !cok_combat_line_step(&l, cok_game_rules(game)); /* 6b30:024c */
        if (n >= sizeof dirs)
            return fail(game, "a missile's line of more than 147 steps runs past its list "
                              "(6346:1ba6)");
        dirs[n++] = l.direction;
    } while (!done);
    uint8_t length = (uint8_t)(n - 2);
    if (length < 2 || n < 2) return true;
    int dx = x1 - x0, dy = y1 - y0;
    bool settled;
    int mid_x = c->view_x + 3, mid_y = c->view_y + 3;
    if (cok_combat_on_view(s8(x0 - c->view_x), s8(y0 - c->view_y)) &&
        cok_combat_on_view(s8(x1 - c->view_x), s8(y1 - c->view_y))) {
        settled = true;
    } else if (abs(dx) <= 6 && abs(dy) <= 6) {
        settled = true;
        mid_x = dx / 2 + x0;
        mid_y = dy / 2 + y0;
    } else {
        settled = false;
    }
    if (!cok_arena_centre(game, s8(mid_x), s8(mid_y), 0xff, 8)) return false;
    uint8_t shown = 0, i = 0;
    int ox = 0, oy = 0;
    for (unsigned round = 0;; ++round) {
        /* Every round after the first starts from the same walk back, so one that leaves again leaves for
         * ever. The original hangs there; Dark Queen's port shows it at its target instead (the user's
         * decision, part 53). */
        if (round == 2 && cok_game_rules(game)->fight.missile_lands) break;
        if (round == MISSILE_ROUNDS)
            return fail(game, "a missile that keeps leaving the view never lands (6346:1ba6)");
        /* Toward the target from the cell x0, y0 holds and the part of a
         * cell it has gone (the original moves its midpoint too, which it
         * does not read again). */
        int px = (x0 - c->view_x) * 3 + ox, py = (y0 - c->view_y) * 3 + oy;
        bool out;
        do {
            out = false;
            int sx = cok_step_x[dirs[i]], sy = cok_step_y[dirs[i]];
            px += sx;
            py += sy;
            if (delay > 0 || px % 3 == 0 || py % 3 == 0) {
                if (!draw_missile(game, shown, px, py)) return false;
                if (!cok_arena_show(game)) return false;
                missile_wait(game, delay);
                if (!restore_missile(game, px, py, "6346:1ba6")) return false;
                if (++shown >= frames) shown = 0;
            }
            ++i;
            if (px < 0 || px > LAST_SHOWN || py < 0 || py > LAST_SHOWN) out = true;
            if (!out && i < length) {
                ox += sx;
                oy += sy;
                if (abs(ox) == 3) {
                    x0 += sign(ox);
                    ox = 0;
                }
                if (abs(oy) == 3) {
                    y0 += sign(oy);
                    oy = 0;
                }
            }
        } while (i < length && !out);
        if (i >= length) break;
        /* It left the view: centre near the target, then walk back from it
         * to where it comes in. */
        ox = oy = 0;
        x0 = x1;
        y0 = y1;
        int ax = 0, ay = 0;
        if (x1 + 3 > COK_COMBAT_WIDTH - 1) ax = x1 - (COK_COMBAT_WIDTH - 1);
        else if (x1 < 3) ax = 3 - x1;
        if (y1 + 3 > COK_COMBAT_HEIGHT - 1) ay = y1 - (COK_COMBAT_HEIGHT - 1);
        else if (y1 < 3) ay = 3 - y1;
        if (!cok_arena_centre(game, s8(x1 + ax), s8(y1 + ay), 0xff, 8)) return false;
        px = (x1 - c->view_x) * 3;
        py = (y1 - c->view_y) * 3;
        i = length;
        do {
            out = false;
            int sx = -cok_step_x[dirs[i]], sy = -cok_step_y[dirs[i]];
            px += sx;
            py += sy;
            if (px > LAST_SHOWN) x0 = c->view_x + 6;
            else if (px < 0) x0 = c->view_x;
            if (py > LAST_SHOWN) y0 = c->view_y + 6;
            else if (py < 0) y0 = c->view_y;
            if (px < 0 || px > LAST_SHOWN || py < 0 || py > LAST_SHOWN) out = true;
            if (!out) {
                ox += sx;
                oy += sy;
                if (abs(ox) == 3) {
                    x0 += sign(ox);
                    ox = 0;
                }
                if (abs(oy) == 3) {
                    y0 += sign(oy);
                    oy = 0;
                }
                if (i == 0)
                    return fail(game, "a missile's walk back passes its line's start "
                                      "(6346:1ba6)");
                --i;
            }
        } while (!out);
        if (settled) return cok_arena_show(game);
    }
    /* At the target. */
    if (!cok_combat_on_view(s8(x1 - c->view_x), s8(y1 - c->view_y)) &&
        !cok_arena_centre(game, s8(x1), s8(y1), 3, 8))
        return false;
    int px = (x1 - c->view_x) * 3, py = (y1 - c->view_y) * 3;
    if (!draw_missile(game, shown, px, py)) return false;
    if (delay > 0) {
        if (!cok_arena_show(game)) return false;
        missile_wait(game, delay);
        if (!restore_missile(game, px, py, "6346:1ba6")) return false;
    }
    return cok_arena_show(game);
}
