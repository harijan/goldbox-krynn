#include "explored.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char magic[8] = {'C', 'O', 'K', 'M', 'A', 'P', '1', '\n'};

void cok_explored_clear(cok_explored *e)
{
    for (size_t i = 0; i < e->count; ++i) free(e->areas[i].squares);
    free(e->areas);
    *e = (cok_explored){0};
}

unsigned cok_explored_width(const cok_view *view)
{
    return view->geo != NULL ? view->width : COK_VIEW_SIZE;
}

unsigned cok_explored_height(const cok_view *view)
{
    return view->geo != NULL ? view->height : COK_VIEW_SIZE;
}

static cok_explored_area *find(const cok_explored *e, uint8_t file, uint8_t map)
{
    for (size_t i = 0; i < e->count; ++i)
        if (e->areas[i].file == file && e->areas[i].map == map) return &e->areas[i];
    return NULL;
}

/* A new map's squares, none seen; NULL where memory runs out. */
static cok_explored_area *add(cok_explored *e, uint8_t file, uint8_t map, unsigned width,
                              unsigned height)
{
    uint8_t *squares = calloc((size_t)width * height, 1);
    if (squares == NULL) return NULL;
    cok_explored_area *areas = realloc(e->areas, (e->count + 1) * sizeof *areas);
    if (areas == NULL) {
        free(squares);
        return NULL;
    }
    e->areas = areas;
    areas[e->count] = (cok_explored_area){file, map, (uint8_t)width, (uint8_t)height, squares};
    return &areas[e->count++];
}

static void mark(cok_explored_area *a, int x, int y, uint8_t flags)
{
    if (x >= 0 && y >= 0 && x < a->width && y < a->height)
        a->squares[(size_t)y * a->width + (size_t)x] |= flags;
}

void cok_explored_see(cok_explored *e, const cok_view *view, uint8_t file, uint8_t map, int x,
                      int y, unsigned dir)
{
    unsigned width = cok_explored_width(view), height = cok_explored_height(view);
    if (width == 0 || height == 0 || !cok_view_inside(view, x, y)) return;
    cok_explored_area *a = find(e, file, map);
    if (a != NULL && (a->width != width || a->height != height)) {
        /* Another game's file, or a map changed: its squares are not these. */
        uint8_t *squares = calloc((size_t)width * height, 1);
        if (squares == NULL) return;
        free(a->squares);
        *a = (cok_explored_area){file, map, (uint8_t)width, (uint8_t)height, squares};
    }
    if (a == NULL) a = add(e, file, map, width, height);
    if (a == NULL) return;
    mark(a, x, y, COK_EXPLORED_SEEN | COK_EXPLORED_VISITED);
    if (dir > 6 || dir % 2 != 0) return;
    for (unsigned depth = 0;; ++depth) {
        for (unsigned turn = 2; turn <= 6; turn += 4) {
            unsigned side = (dir + turn) % 8;
            if (cok_view_wall(view, side, x, y) != 0) continue;
            int sx = x, sy = y;
            cok_view_step(side, &sx, &sy);
            mark(a, sx, sy, COK_EXPLORED_SEEN);
        }
        if (depth == 3 || cok_view_wall(view, dir, x, y) != 0) return;
        cok_view_step(dir, &x, &y);
        if (!cok_view_inside(view, x, y)) return;
        mark(a, x, y, COK_EXPLORED_SEEN);
    }
}

uint8_t cok_explored_at(const cok_explored *e, uint8_t file, uint8_t map, int x, int y)
{
    const cok_explored_area *a = find(e, file, map);
    if (a == NULL || x < 0 || y < 0 || x >= a->width || y >= a->height) return 0;
    return a->squares[(size_t)y * a->width + (size_t)x];
}

void cok_explored_path(const char *path, char *out, size_t size)
{
    snprintf(out, size, "%s.map", path);
}

bool cok_explored_write(const cok_explored *e, const char *path)
{
    char name[4096];
    cok_explored_path(path, name, sizeof name);
    FILE *f = fopen(name, "wb");
    if (f == NULL) return false;
    bool ok = fwrite(magic, 1, sizeof magic, f) == sizeof magic;
    for (size_t i = 0; i < e->count && ok; ++i) {
        const cok_explored_area *a = &e->areas[i];
        uint8_t head[4] = {a->file, a->map, a->width, a->height};
        size_t size = (size_t)a->width * a->height;
        ok = fwrite(head, 1, sizeof head, f) == sizeof head &&
             fwrite(a->squares, 1, size, f) == size;
    }
    return fclose(f) == 0 && ok;
}

bool cok_explored_read(cok_explored *e, const char *path)
{
    cok_explored_clear(e);
    char name[4096];
    cok_explored_path(path, name, sizeof name);
    FILE *f = fopen(name, "rb");
    if (f == NULL) return false;
    char start[sizeof magic];
    bool ok = fread(start, 1, sizeof start, f) == sizeof start &&
              memcmp(start, magic, sizeof magic) == 0;
    while (ok) {
        uint8_t head[4];
        size_t got = fread(head, 1, sizeof head, f);
        if (got == 0 && feof(f)) break;
        ok = got == sizeof head && head[2] != 0 && head[3] != 0 &&
             find(e, head[0], head[1]) == NULL;
        if (!ok) break;
        cok_explored_area *a = add(e, head[0], head[1], head[2], head[3]);
        size_t size = (size_t)head[2] * head[3];
        ok = a != NULL && fread(a->squares, 1, size, f) == size;
    }
    fclose(f);
    if (!ok) cok_explored_clear(e);
    return ok;
}
