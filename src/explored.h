#ifndef COK_EXPLORED_H
#define COK_EXPLORED_H

#include "view.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The squares of each 3D map the party has been on or seen, for the front
 * end's automap (companion.h). The originals keep nothing of the kind: it
 * is the port's own, kept in a file of its own beside each saved game
 * (cok_explored_path), and the saved game's files are as the originals
 * write them. A game keeps none unless game->explored is set. */

enum {
    COK_EXPLORED_SEEN = 1,    /* In the view from a square the party was on. */
    COK_EXPLORED_VISITED = 2, /* The party was on it. */
};

typedef struct {
    uint8_t file, map;     /* The ECL file and the GEO record: which map. */
    uint8_t width, height;
    uint8_t *squares;      /* width * height of the flags above, row by row. */
} cok_explored_area;

/* Initialize to {0}; free with cok_explored_clear. */
typedef struct {
    cok_explored_area *areas;
    size_t count;
} cok_explored;

void cok_explored_clear(cok_explored *e);

/* The squares across and down of the view's map. */
unsigned cok_explored_width(const cok_view *view);
unsigned cok_explored_height(const cok_view *view);

/* The party stands on square x, y of map (of ECL file file) facing dir:
 * the square is visited, and seen are those three squares ahead, and the
 * ones beside each of them, that no wall hides. A square off the map, or
 * a facing between two sides, marks nothing more. */
void cok_explored_see(cok_explored *e, const cok_view *view, uint8_t file, uint8_t map, int x,
                      int y, unsigned dir);

/* The flags of square x, y of a map, 0 for one never seen. */
uint8_t cok_explored_at(const cok_explored *e, uint8_t file, uint8_t map, int x, int y);

/* The file kept beside saved game path: path and ".map". */
void cok_explored_path(const char *path, char *out, size_t size);
/* Write the squares beside saved game path; false where it cannot be
 * written. */
bool cok_explored_write(const cok_explored *e, const char *path);
/* Take the squares kept beside saved game path in place of e's: none, and
 * false, where there is no such file or it is not whole. */
bool cok_explored_read(cok_explored *e, const char *path);

#endif
