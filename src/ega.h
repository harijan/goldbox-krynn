#ifndef COK_EGA_H
#define COK_EGA_H

#include <stddef.h>
#include <stdint.h>

/* The art converter of the Dark Queen of Krynn's installer (INSTALL.EXE):
 * a library of VGA pictures (HLIB, nested ones too, hlib.h) as the
 * installer writes it for EGA. The port keeps the user's VGA files and
 * converts them in memory, whole libraries at a time, since a palette
 * holds for the records after it. The picture records' formats, and the
 * palette's colours, are in docs/games.md ("The art for EGA"). */

typedef enum {
    COK_EGA_OK,
    COK_EGA_INVALID, /* not a library the installer converts (the port's own refusals) */
    COK_EGA_MEMORY
} cok_ega_status;

/* A library of VGA pictures in *out (malloc'd; the caller frees it). Not OK:
 * *out is NULL and *out_size 0. Records already converted (EGA's and
 * Tandy's own formats, the composed ones) are kept as they are. */
cok_ega_status cok_ega_convert(const uint8_t *library, size_t size, uint8_t **out,
                               size_t *out_size);

#endif
