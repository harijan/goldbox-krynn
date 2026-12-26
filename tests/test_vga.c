/* Dark Queen's libraries (hlib.h) and pictures and palettes (vga.h), on
 * made-up records; and where DQKAssets/ holds the game, every picture of
 * its libraries (1,827, nested ones' too) decoded, skipped saying so
 * otherwise. tests/test_dark_queen.py runs eclplay on its files. */
#include "ega.h"
#include "hlib.h"
#include "vga.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "test_ega_data.h"

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
    exit(EXIT_FAILURE); \
} } while (0)

static void put16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}

/* A library of records (sizes[i] bytes of records[i]) into out; returns its size. */
static size_t library(uint8_t *out, const char *type, unsigned flags,
                      const uint8_t *const *records, const size_t *sizes, size_t count)
{
    size_t at = 16 + 4 * (count + 1);
    memcpy(out, "HLIB", 4);
    put16(out + 8, (unsigned)count);
    put16(out + 10, flags);
    memcpy(out + 12, type, 4);
    for (size_t i = 0; i < count; ++i) {
        put32(out + 16 + 4 * i, (uint32_t)at);
        memcpy(out + at, records[i], sizes[i]);
        at += sizes[i];
    }
    put32(out + 16 + 4 * count, (uint32_t)at);
    put32(out + 4, (uint32_t)at);
    return at;
}

static void test_library(void)
{
    /* An id map: ids 7 and 9 to records 2 and 1. */
    const uint8_t map[] = {2, 0, 7, 0, 2, 0, 9, 0, 1, 0};
    const uint8_t a[] = {'a', 'b'}, b[] = {'c', 'd', 'e'};
    const uint8_t *records[] = {map, a, b};
    size_t sizes[] = {sizeof map, sizeof a, sizeof b};
    uint8_t bytes[256];
    size_t size = library(bytes, "DATA", HLIB_ID_MAP, records, sizes, 3);
    hlib_library lib;
    CHECK(hlib_parse(bytes, size, &lib) == HLIB_OK);
    CHECK(lib.count == 3 && lib.ids == 2 && strcmp(lib.type, "DATA") == 0);
    const uint8_t *r;
    size_t n;
    CHECK(hlib_record(&lib, 7, &r, &n) == HLIB_OK && n == 3 && memcmp(r, "cde", 3) == 0);
    CHECK(hlib_record(&lib, 9, &r, &n) == HLIB_OK && n == 2 && memcmp(r, "ab", 2) == 0);
    CHECK(hlib_record(&lib, 1, &r, &n) == HLIB_NO_RECORD);
    unsigned id;
    size_t index;
    CHECK(hlib_id_at(&lib, 1, &id, &index) == HLIB_OK && id == 9 && index == 1);
    CHECK(hlib_id_at(&lib, 2, &id, &index) == HLIB_NO_RECORD);
    /* Without a map, ids are indexes. */
    size = library(bytes, "DATA", 0, records + 1, sizes + 1, 2);
    CHECK(hlib_parse(bytes, size, &lib) == HLIB_OK && lib.ids == 0);
    CHECK(hlib_record(&lib, 1, &r, &n) == HLIB_OK && n == 3);
    CHECK(hlib_record(&lib, 2, &r, &n) == HLIB_NO_RECORD);
    /* Nested. */
    const uint8_t *outer[] = {bytes};
    size_t outer_sizes[] = {size};
    uint8_t nest[512];
    size_t nest_size = library(nest, "HLIB", 0, outer, outer_sizes, 1);
    CHECK(hlib_parse(nest, nest_size, &lib) == HLIB_OK);
    CHECK(hlib_record(&lib, 0, &r, &n) == HLIB_OK && hlib_is_library(r, n));
    hlib_library inner;
    CHECK(hlib_parse(r, n, &inner) == HLIB_OK && inner.count == 2);
    /* Broken ones. */
    CHECK(hlib_parse(bytes, 15, &lib) == HLIB_BAD_HEADER);
    bytes[0] = 'X';
    CHECK(hlib_parse(bytes, size, &lib) == HLIB_BAD_HEADER);
    bytes[0] = 'H';
    put32(bytes + 16 + 4 * 2, (uint32_t)size + 1); /* past the end */
    CHECK(hlib_parse(bytes, size, &lib) == HLIB_BAD_RECORD);
    put32(bytes + 16 + 4 * 2, (uint32_t)size);
    put32(bytes + 16, (uint32_t)size); /* out of order */
    CHECK(hlib_parse(bytes, size, &lib) == HLIB_BAD_RECORD);
    /* An id map naming a record past the count. */
    const uint8_t bad_map[] = {1, 0, 7, 0, 5, 0};
    const uint8_t *bad[] = {bad_map, a};
    size_t bad_sizes[] = {sizeof bad_map, sizeof a};
    size = library(bytes, "DATA", HLIB_ID_MAP, bad, bad_sizes, 2);
    CHECK(hlib_parse(bytes, size, &lib) == HLIB_BAD_RECORD);
}

/* A picture record's header. */
static size_t header(uint8_t *p, unsigned width, unsigned height, int x, int y, uint8_t format)
{
    put16(p, height);
    put16(p + 2, (unsigned)x & 0xffff);
    put16(p + 4, (unsigned)y & 0xffff);
    p[6] = (uint8_t)(width / 4);
    p[7] = format;
    return COK_VGA_HEADER;
}

static void test_pictures(void)
{
    /* 8x2 raw: plane p's rows (two of two pixels), so pixel x of row j is
     * at (x % 4) * 4 + j * 2 + x / 4. */
    uint8_t record[64];
    size_t n = header(record, 8, 2, -3, 5, COK_VGA_RAW);
    for (unsigned i = 0; i < 16; ++i) record[n + i] = (uint8_t)(0x10 + i);
    cok_vga_image image = {0};
    CHECK(cok_vga_decode(record, n + 16, NULL, &image) == COK_VGA_OK);
    CHECK(image.width == 8 && image.height == 2 && image.x == -3 && image.y == 5);
    CHECK(image.mask == NULL);
    for (unsigned j = 0; j < 2; ++j)
        for (unsigned x = 0; x < 8; ++x)
            CHECK(image.pixels[j * 8 + x] == 0x10 + (x % 4) * 4 + j * 2 + x / 4);
    cok_vga_free(&image);
    CHECK(cok_vga_decode(record, n + 15, NULL, &image) == COK_VGA_INVALID);
    /* 0x15: 0xff clear. */
    record[7] = COK_VGA_CLEAR;
    record[n] = 0xff;
    CHECK(cok_vga_decode(record, n + 16, NULL, &image) == COK_VGA_OK);
    CHECK(image.mask != NULL && image.mask[0] && !image.mask[1]);
    cok_vga_free(&image);
    /* 0x12: PackBits of the rows, each row its four plane-rows (w/4 each). */
    n = header(record, 4, 2, 0, 0, COK_VGA_PACKED);
    const uint8_t packed[] = {0xfd, 7, 1, 8, 9}; /* 7 7 7 7, then 8 9 */
    memcpy(record + n, packed, sizeof packed);
    CHECK(cok_vga_decode(record, n + 3, NULL, &image) == COK_VGA_INVALID);
    /* 0x80 does nothing (dqk 10d7:0a1c), where PackBits elsewhere
     * repeats 129 times. */
    const uint8_t packed2[] = {0xfd, 7, 0x80, 3, 1, 2, 3, 4};
    memcpy(record + n, packed2, sizeof packed2);
    CHECK(cok_vga_decode(record, n + sizeof packed2, NULL, &image) == COK_VGA_OK);
    CHECK(memcmp(image.pixels, "\7\7\7\7\1\2\3\4", 8) == 0);
    cok_vga_free(&image);
    /* 0x17: runs of each plane-row: skip 2, copy 1, end. Width 8: two a
     * plane-row. */
    n = header(record, 8, 1, 0, 0, COK_VGA_RUNS);
    const uint8_t runs[] = {1, 5, 0, 0xff, 1, 6, 0, 0, 0};
    memcpy(record + n, runs, sizeof runs);
    CHECK(cok_vga_decode(record, n + sizeof runs, NULL, &image) == COK_VGA_OK);
    /* Plane 0's first pixel (x 0) 5; plane 1 skips one, its second (x 5) 6. */
    CHECK(image.pixels[0] == 5 && !image.mask[0]);
    CHECK(image.pixels[5] == 6 && !image.mask[5]);
    for (unsigned x = 1; x < 8; ++x)
        if (x != 5) CHECK(image.mask[x]);
    cok_vga_free(&image);
    CHECK(cok_vga_decode(record, n + 4, NULL, &image) == COK_VGA_INVALID);
    /* 0x11: a mask (0xff clear), then the pixels. */
    n = header(record, 4, 1, 0, 0, COK_VGA_MASKED);
    const uint8_t masked[] = {0, 0xff, 0, 0xff, 1, 2, 3, 4};
    memcpy(record + n, masked, sizeof masked);
    CHECK(cok_vga_decode(record, n + sizeof masked, NULL, &image) == COK_VGA_OK);
    CHECK(image.pixels[0] == 1 && !image.mask[0] && image.mask[1] && image.pixels[2] == 3);
    cok_vga_free(&image);
    /* Not a picture. */
    record[7] = COK_VGA_PALETTE;
    CHECK(cok_vga_decode(record, 16, NULL, &image) == COK_VGA_INVALID);
}

static void test_composed(void)
{
    /* Record 0 a 4x1 raw picture, record 1 an 8x2 one drawn of it at
     * (y 1, x 4). */
    uint8_t part[16], whole[32];
    size_t n = header(part, 4, 1, 0, 0, COK_VGA_RAW);
    memcpy(part + n, "\1\2\3\4", 4);
    size_t m = header(whole, 8, 2, 0, 0, COK_VGA_COMPOSED);
    const uint8_t entry[] = {0, 1, 1, 0, 4, 0};
    memcpy(whole + m, entry, sizeof entry);
    const uint8_t *records[] = {part, whole};
    size_t sizes[] = {n + 4, m + sizeof entry};
    uint8_t bytes[128];
    size_t size = library(bytes, "TILE", 0, records, sizes, 2);
    hlib_library lib;
    CHECK(hlib_parse(bytes, size, &lib) == HLIB_OK);
    cok_vga_image image = {0};
    CHECK(cok_vga_decode(whole, sizes[1], &lib, &image) == COK_VGA_OK);
    for (unsigned i = 0; i < 16; ++i) {
        bool drawn = i >= 12;
        CHECK(!image.mask[i] == drawn);
        if (drawn) CHECK(image.pixels[i] == i - 11);
    }
    cok_vga_free(&image);
    CHECK(cok_vga_decode(whole, sizes[1], NULL, &image) == COK_VGA_INVALID);
    /* Decoded as drawn: an entry at column 3 lands at 0 (FRAME.TLB 21's). */
    whole[m + 4] = 3;
    CHECK(cok_vga_decode(whole, sizes[1], &lib, &image) == COK_VGA_OK);
    CHECK(memcmp(image.pixels + 8, "\1\2\3\4", 4) == 0 && !image.mask[8] && image.mask[12]);
    cok_vga_free(&image);
    whole[m + 4] = 4;
    /* Drawn, the parts at their places from the record's, the column taken
     * down to a multiple of 4 (unchained VGA's bytes): at row 10, column
     * 7, record 0 lands at 11, 4 + 4. */
    static const uint8_t colours[256][3];
    cok_picture screen = {0};
    CHECK(cok_picture_create_vga(&screen, 40, 200, 1, colours) == COK_PICTURE_OK);
    CHECK(cok_vga_draw_record(&screen, &lib, 1, 10, 7, NULL, NULL));
    CHECK(memcmp(screen.pixels + 11 * 320 + 8, "\1\2\3\4", 4) == 0);
    CHECK(screen.pixels[11 * 320 + 7] == 0 && screen.pixels[11 * 320 + 12] == 0);
    CHECK(screen.pixels[10 * 320 + 8] == 0);
    /* Clipped. */
    memset(screen.pixels, 0, screen.frame_size);
    const cok_vga_clip clip = {0, 0, 200, 10};
    CHECK(cok_vga_draw_record(&screen, &lib, 1, 10, 7, &clip, NULL));
    CHECK(memcmp(screen.pixels + 11 * 320 + 8, "\1\2\0\0", 4) == 0);
    CHECK(!cok_vga_draw_record(&screen, &lib, 5, 0, 0, NULL, NULL));
    /* From left of the clip, (left - x) / 4 byte columns are left out and the rest starts at its
     * edge (269b:0906-0971): from 5 all four at 8, from 4 none. */
    const cok_vga_clip from8 = {0, 8, 200, 320};
    memset(screen.pixels, 0, screen.frame_size);
    CHECK(cok_vga_draw_record(&screen, &lib, 0, 10, 4, &from8, NULL));
    CHECK(screen.pixels[10 * 320 + 8] == 0);
    CHECK(cok_vga_draw_record(&screen, &lib, 0, 10, 5, &from8, NULL));
    CHECK(memcmp(screen.pixels + 10 * 320 + 4, "\0\0\0\0\1\2\3\4\0", 9) == 0);
    cok_picture_free(&screen);
}

/* Row 0's first and last columns that hold colour v (-1 if none). */
static void span(const cok_picture *screen, uint8_t v, int *first, int *last)
{
    *first = *last = -1;
    for (int x = 0; x < COK_VGA_WIDTH; ++x)
        if (screen->pixels[x] == v) {
            if (*first < 0) *first = x;
            *last = x;
        }
}

/* The byte column of a screen (picture.h: 0 is 4, VGA's; 8 EGA's, 2 the Tandy's): a 32 by 1
 * picture drawn at columns 299, 297, 15 (clip left 24), -3 and 3, and a glyph at 13. */
static void test_column(void)
{
    uint8_t record[COK_VGA_HEADER + 32];
    size_t n = header(record, 32, 1, 0, 0, COK_VGA_RAW);
    memset(record + n, 1, 32);
    const uint8_t *records[] = {record};
    size_t sizes[] = {sizeof record};
    uint8_t bytes[256];
    size_t size = library(bytes, "TILE", 0, records, sizes, 1);
    hlib_library lib;
    CHECK(hlib_parse(bytes, size, &lib) == HLIB_OK);
    static const uint8_t colours[256][3];
    static uint8_t font[0x480];
    memset(font, 0xff, sizeof font);
    static const cok_vga_clip clip24 = {0, 24, 200, 320};
    static const int cols[5] = {299, 297, 15, -3, 3};
    static const struct {
        unsigned column;
        int first[5], last[5], glyph;
    } rows[] = {
        {0, {296, 296, 24, 0, 0}, {319, 319, 47, 31, 31}, 12},
        {4, {296, 296, 24, 0, 0}, {319, 319, 47, 31, 31}, 12},
        {8, {296, 296, 24, 0, 0}, {319, 319, 47, 31, 31}, 8},
        {2, {298, 296, 24, 0, 2}, {319, 319, 47, 29, 33}, 12},
    };
    for (unsigned r = 0; r < sizeof rows / sizeof *rows; ++r) {
        cok_picture screen = {0};
        CHECK(cok_picture_create_vga(&screen, 40, 200, 1, colours) == COK_PICTURE_OK);
        screen.column = (uint8_t)rows[r].column;
        for (unsigned k = 0; k < 5; ++k) {
            memset(screen.pixels, 0, screen.frame_size);
            CHECK(cok_vga_draw_record(&screen, &lib, 0, 0, cols[k], k == 2 ? &clip24 : NULL, NULL));
            int first, last;
            span(&screen, 1, &first, &last);
            CHECK(first == rows[r].first[k] && last == rows[r].last[k]);
        }
        memset(screen.pixels, 0, screen.frame_size);
        cok_vga_glyph(&screen, font, 0, 13, 'A', 1, 0);
        int first, last;
        span(&screen, 1, &first, &last);
        CHECK(first == rows[r].glyph);
        cok_picture_free(&screen);
    }
}

static void test_palette(void)
{
    uint8_t record[32];
    size_t n = header(record, 0, 0, 0, 0, COK_VGA_PALETTE);
    put16(record, 5);       /* partial */
    put16(record + 2, 254); /* first */
    put16(record + 4, 2);   /* count */
    const uint8_t rgb[] = {0xff, 0x80, 0x03, 0x04, 0x00, 0xfc};
    memcpy(record + n, rgb, sizeof rgb);
    cok_vga_palette palette = {0};
    CHECK(cok_vga_load_palette(&palette, record, n + sizeof rgb));
    CHECK(palette.dac[254][0] == 63 && palette.dac[254][1] == 32 && palette.dac[254][2] == 0);
    CHECK(palette.dac[255][0] == 1 && palette.dac[255][2] == 63);
    CHECK(palette.rgb[254][0] == cok_vga_shown(63) && palette.rgb[255][0] == cok_vga_shown(1));
    CHECK(!cok_vga_load_palette(&palette, record, n + sizeof rgb - 1));
    put16(record + 2, 255); /* past 255 */
    CHECK(!cok_vga_load_palette(&palette, record, n + sizeof rgb));
    CHECK(cok_vga_shown(0) == 0);
}

static unsigned fixed_random(void *context, unsigned range)
{
    (void)range;
    return *(const unsigned *)context;
}

/* 261b:00b1, 0455 and 05be: a record's cycles start at now + random(8) +
 * rate - 3, rotate their live colours up (or down) a step each rate,
 * catching up; the same palette again leaves them running, one changed
 * colour restarts them from the record's colours; the slots run out. */
static void test_cycles(void)
{
    uint8_t record[64];
    size_t n = header(record, 0, 0, 0, 3, COK_VGA_PALETTE);
    put16(record, 7); /* partial, with cycles */
    put16(record + 2, 0x10);
    put16(record + 4, 3);
    const uint8_t rgb[] = {4, 4, 4, 8, 8, 8, 12, 12, 12};
    memcpy(record + n, rgb, sizeof rgb);
    const uint8_t cycles[] = {0, 5, 0x10, 3};
    memcpy(record + n + sizeof rgb, cycles, sizeof cycles);
    record[6] = 1;
    size_t size = n + sizeof rgb + sizeof cycles;
    unsigned two = 2;
    cok_random random = {fixed_random, &two};
    cok_vga_palette palette = {0};
    CHECK(cok_vga_apply_palette(&palette, record, size, 0, 100, &random));
    uint32_t next = 0;
    CHECK(cok_vga_cycle_next(&palette, &next) && next == 100 + 2 + 5 - 3);
    CHECK(!cok_vga_cycle_colours(&palette, 103));
    CHECK(palette.dac[0x10][0] == 1 && palette.dac[0x12][0] == 3);
    CHECK(cok_vga_cycle_colours(&palette, 104)); /* up: each takes the one before */
    CHECK(palette.dac[0x10][0] == 3 && palette.dac[0x11][0] == 1 && palette.dac[0x12][0] == 2);
    CHECK(palette.rgb[0x10][0] == cok_vga_shown(3));
    CHECK(cok_vga_cycle_colours(&palette, 114)); /* two more steps, caught up */
    CHECK(palette.dac[0x10][0] == 1 && palette.cycles[0].time == 119);
    /* The same again: running on, unrotated colours not flushed. */
    CHECK(cok_vga_cycle_colours(&palette, 119));
    CHECK(cok_vga_apply_palette(&palette, record, size, 0, 120, &random));
    CHECK(palette.dac[0x10][0] == 3 && palette.cycles[0].time == 124);
    /* A colour changed: restarted from the record's colours. */
    record[n] = 40;
    CHECK(cok_vga_apply_palette(&palette, record, size, 0, 200, &random));
    CHECK(palette.dac[0x10][0] == 10 && palette.dac[0x11][0] == 2 && palette.cycles[0].time == 204);
    /* Down, moved 0x20 on with its colours. */
    record[n + sizeof rgb] = 1;
    record[n] = 4;
    cok_vga_palette moved = {0};
    CHECK(cok_vga_apply_palette(&moved, record, size, 0x20, 0, &random));
    CHECK(moved.cycles[0].first == 0x30 && moved.dac[0x30][0] == 1);
    CHECK(cok_vga_cycle_colours(&moved, 4));
    CHECK(moved.dac[0x30][0] == 2 && moved.dac[0x32][0] == 1);
    /* Black over the range stops it. */
    CHECK(cok_vga_set_colours(&moved, 0x30, 1, NULL, NULL, 0, 5, NULL));
    CHECK(!cok_vga_cycle_next(&moved, &next));
    CHECK(moved.dac[0x30][0] == 0 && moved.dac[0x31][0] == 2 && moved.dac[0x32][0] == 3);
    /* Twelve slots. */
    cok_vga_palette full = {0};
    uint8_t many[13 * 4];
    for (unsigned i = 0; i < 13; ++i) {
        many[4 * i] = 0;
        many[4 * i + 1] = 9;
        many[4 * i + 2] = (uint8_t)(0x40 + 2 * i);
        many[4 * i + 3] = 2;
    }
    CHECK(cok_vga_set_colours(&full, 0x40, 24, NULL, many, 12, 0, NULL));
    CHECK(!cok_vga_set_colours(&full, 0x80, 2, NULL, many, 13, 0, NULL));
}

static void test_draw(void)
{
    static const uint8_t colours[256][3];
    cok_picture screen = {0};
    CHECK(cok_picture_create_vga(&screen, 40, 200, 1, colours) == COK_PICTURE_OK);
    CHECK(screen.vga && screen.frame_size == 320 * 200 && screen.units == 40);
    uint8_t pixels[4] = {1, 2, 3, 4}, mask[4] = {0, 1, 0, 0};
    cok_vga_image image = {.width = 2, .height = 2, .pixels = pixels, .mask = mask};
    cok_vga_draw(&screen, &image, -1, 199, NULL, NULL);
    CHECK(screen.pixels[199 * 320] == 0 && screen.pixels[199 * 320 + 1] == 0);
    cok_vga_draw(&screen, &image, 318, 0, NULL, NULL);
    CHECK(screen.pixels[318] == 1 && screen.pixels[319] == 0 && screen.pixels[320 + 318] == 3);
    cok_vga_fill(&screen, 316, 198, 10, 10, 9);
    CHECK(screen.pixels[199 * 320 + 319] == 9 && screen.pixels[198 * 320 + 315] == 0);
    cok_image shown = cok_picture_frame(&screen, 0);
    CHECK(shown.vga && shown.palette == colours && shown.width == 320);
    /* The 4-bit routines leave a VGA picture alone. */
    cok_picture tile = {0};
    CHECK(cok_picture_create(&tile, 1, 8, 1, 0) == COK_PICTURE_OK);
    memset(tile.pixels, 0xff, tile.frame_size);
    cok_picture_draw(&screen, &tile, 0, 0, 0, 0, NULL);
    cok_picture_fill(&screen, 0, 0, 1, 1, 15);
    CHECK(screen.pixels[0] == 0);
    cok_picture_free(&tile);
    cok_picture_free(&screen);
}

/* Decode every picture of a library and the libraries nested in it;
 * returns how many, failing on one that does not decode. */
static size_t decode_all(const uint8_t *data, size_t size, const char *where)
{
    hlib_library lib;
    if (hlib_parse(data, size, &lib) != HLIB_OK) {
        fprintf(stderr, "%s: not a library\n", where);
        exit(EXIT_FAILURE);
    }
    size_t count = 0;
    for (size_t i = (lib.flags & HLIB_ID_MAP) ? 1 : 0; i < lib.count; ++i) {
        const uint8_t *record;
        size_t n;
        CHECK(hlib_record_at(&lib, i, &record, &n) == HLIB_OK);
        if (hlib_is_library(record, n)) {
            count += decode_all(record, n, where);
            continue;
        }
        if (strcmp(lib.type, "TILE") != 0 || !cok_vga_is_picture(record, n)) continue;
        cok_vga_image image = {0};
        if (cok_vga_decode(record, n, &lib, &image) != COK_VGA_OK) {
            fprintf(stderr, "%s: record %zu does not decode\n", where, i);
            exit(EXIT_FAILURE);
        }
        cok_vga_free(&image);
        ++count;
    }
    return count;
}

static void test_game(void)
{
    static const char *const files[] = {
        "DISK1/ALWAYS.TLB", "DISK1/TITLE.TLB", "DISK2/8X8DB.TLB", "DISK2/8X8DC.TLB",
        "DISK2/BACK.TLB",   "DISK2/BIGPIC.TLB", "DISK2/COMSPR.TLB", "DISK2/CPIC.TLB",
        "DISK2/DUNGCOM.TLB", "DISK2/PICA.TLB", "DISK2/PICB.TLB",   "DISK2/PICC.TLB",
        "DISK2/SPRIT.TLB",  "DISK2/TOPVIEW.TLB", "DISK2/WILDCOM.TLB", "DISK3/CBODY.TLB",
        "DISK3/FINAL.TLB",  "DISK3/FRAME.TLB",  "DISK3/GEN.TLB",
    };
    size_t total = 0;
    for (size_t f = 0; f < sizeof files / sizeof *files; ++f) {
        char path[64];
        snprintf(path, sizeof path, "DQKAssets/%s", files[f]);
        uint8_t *data;
        size_t size;
        hlib_status status = hlib_read_file(path, &data, &size);
        if (status == HLIB_IO_ERROR && f == 0) {
            puts("test_vga: no DQKAssets/: The Dark Queen of Krynn's pictures skipped");
            return;
        }
        CHECK(status == HLIB_OK);
        total += decode_all(data, size, path);
        free(data);
    }
    CHECK(total == 1827);
}

/* The combat libraries' pictures: DUNGCOM's and WILDCOM's 24 by 24 tiles
 * (format 0x10, their sets nested) and CPIC's icons (0x15). Each picture's
 * hash (its width and height, then each pixel, 256 where transparent) is
 * summed over the pictures, walked as tools/hlib.py walks them (index
 * records past an id map, nested libraries in turn), with their count. The
 * sums are tools/hlib.py's: with it, walk each library the same way and
 * hash each picture's rows (picture(), None as 256) as this does, with
 * FNV-1a's prime 1099511628211 and 64-bit wrap-around (DEVELOPERS.md). */
static uint64_t hash_picture(const cok_vga_image *image)
{
    uint64_t v = (uint64_t)image->width * 1000003u + image->height;
    for (size_t j = 0; j < image->height; ++j)
        for (size_t c = 0; c < image->width; ++c) {
            size_t k = j * image->width + c;
            unsigned p = image->mask != NULL && image->mask[k] != 0 ? 256u : image->pixels[k];
            v = v * 1099511628211u + p;
        }
    return v;
}

static void sum_pictures(const uint8_t *data, size_t size, uint64_t *sum, size_t *count)
{
    hlib_library lib;
    CHECK(hlib_parse(data, size, &lib) == HLIB_OK);
    for (size_t i = (lib.flags & HLIB_ID_MAP) ? 1 : 0; i < lib.count; ++i) {
        const uint8_t *record;
        size_t n;
        CHECK(hlib_record_at(&lib, i, &record, &n) == HLIB_OK);
        if (hlib_is_library(record, n)) {
            sum_pictures(record, n, sum, count);
            continue;
        }
        if (!cok_vga_is_picture(record, n)) continue;
        cok_vga_image image = {0};
        CHECK(cok_vga_decode(record, n, &lib, &image) == COK_VGA_OK);
        *sum += hash_picture(&image);
        ++*count;
        cok_vga_free(&image);
    }
}

static void test_combat(void)
{
    static const struct {
        const char *file;
        size_t count;
        uint64_t sum;
    } libs[] = {
        {"DISK2/DUNGCOM.TLB", 136, UINT64_C(0xcbaf1ae41cc79d8e)},
        {"DISK2/WILDCOM.TLB", 160, UINT64_C(0x69ca5d4bb0a1e798)},
        {"DISK2/CPIC.TLB", 190, UINT64_C(0x89684a0435cc6a15)},
    };
    for (size_t f = 0; f < sizeof libs / sizeof *libs; ++f) {
        char path[64];
        snprintf(path, sizeof path, "DQKAssets/%s", libs[f].file);
        uint8_t *data;
        size_t size;
        hlib_status status = hlib_read_file(path, &data, &size);
        if (status == HLIB_IO_ERROR && f == 0) {
            puts("test_vga: no DQKAssets/: the combat pictures skipped");
            return;
        }
        CHECK(status == HLIB_OK);
        uint64_t sum = 0;
        size_t count = 0;
        sum_pictures(data, size, &sum, &count);
        free(data);
        CHECK(count == libs[f].count && sum == libs[f].sum);
    }
}

/* 2796:000c: the picture flipped left to right (pixels and mask, the header kept) for the
 * formats 0x10, 0x11 and 0x15; another format is refused, and left as it is. */
static void test_mirror(void)
{
    /* 8 by 2 0x15: pixel x of row j is at (x % 4) * 4 + j * 2 + x / 4, holding 0x10 + that;
     * row 1, column 0 (plane-row index 2) is 0xff, clear. */
    uint8_t record[COK_VGA_HEADER + 16];
    size_t n = header(record, 8, 2, 3, 4, COK_VGA_CLEAR);
    for (unsigned i = 0; i < 16; ++i) record[n + i] = (uint8_t)(0x10 + i);
    record[n + 2] = 0xff;
    cok_vga_image image = {0};
    CHECK(cok_vga_decode(record, n + 16, NULL, &image) == COK_VGA_OK);
    uint8_t pixels[16], mask[16];
    memcpy(pixels, image.pixels, sizeof pixels);
    memcpy(mask, image.mask, sizeof mask);
    CHECK(mask[8] && !mask[0]);
    CHECK(cok_vga_mirror(&image, false));
    CHECK(image.width == 8 && image.height == 2 && image.x == 3 && image.y == 4 &&
          image.format == COK_VGA_CLEAR);
    for (unsigned j = 0; j < 2; ++j)
        for (unsigned x = 0; x < 8; ++x) {
            CHECK(image.pixels[j * 8 + x] == pixels[j * 8 + 7 - x]);
            CHECK(image.mask[j * 8 + x] == mask[j * 8 + 7 - x]);
        }
    CHECK(image.mask[15] && !image.mask[8]);
    cok_vga_free(&image);
    /* 4 by 1 0x11: its AND mask {0, 0xff, 0, 0xff} and pixels {1, 2, 3, 4} flip alike. */
    n = header(record, 4, 1, 0, 0, COK_VGA_MASKED);
    const uint8_t masked[] = {0, 0xff, 0, 0xff, 1, 2, 3, 4};
    memcpy(record + n, masked, sizeof masked);
    CHECK(cok_vga_decode(record, n + sizeof masked, NULL, &image) == COK_VGA_OK);
    CHECK(cok_vga_mirror(&image, false) && image.and_xor);
    CHECK(image.pixels[0] == 4 && image.mask[0] == 0xff && image.pixels[3] == 1 &&
          image.mask[3] == 0);
    CHECK(image.pixels[1] == 3 && image.mask[1] == 0 && image.pixels[2] == 2 &&
          image.mask[2] == 0xff);
    cok_vga_free(&image);
    /* 0x12 (packed) is refused, and its pixels are kept. */
    uint8_t packed[4] = {1, 2, 3, 4};
    cok_vga_image refused = {.width = 4, .height = 1, .format = COK_VGA_PACKED, .pixels = packed};
    CHECK(!cok_vga_mirror(&refused, false));
    CHECK(packed[0] == 1 && packed[3] == 4);
}

/* cok_vga_mirror with pairs (the Tandy's, 10d7:1fd8): each row's bytes turn, and the two pixels of
 * each byte pair are swapped back, so they stay in order; the mask alike; an odd row keeps its last
 * pixel; 0x12 is refused with pairs too, its pixels kept. */
static void test_tandy_mirror(void)
{
    /* 8 by 2 0x10: pixel x of row j holds 1 + 8 j + x, at the plane-row layout's place. */
    uint8_t record[COK_VGA_HEADER + 16];
    size_t n = header(record, 8, 2, 0, 0, COK_VGA_RAW);
    for (unsigned j = 0; j < 2; ++j)
        for (unsigned x = 0; x < 8; ++x)
            record[n + (x % 4) * 4 + j * 2 + x / 4] = (uint8_t)(1 + 8 * j + x);
    static const uint8_t with_pairs[16] = {7, 8, 5, 6, 3, 4, 1, 2, 15, 16, 13, 14, 11, 12, 9, 10};
    static const uint8_t without[16] = {8, 7, 6, 5, 4, 3, 2, 1, 16, 15, 14, 13, 12, 11, 10, 9};
    cok_vga_image image = {0};
    CHECK(cok_vga_decode(record, n + 16, NULL, &image) == COK_VGA_OK);
    for (unsigned j = 0; j < 2; ++j)
        for (unsigned x = 0; x < 8; ++x) CHECK(image.pixels[j * 8 + x] == 1 + 8 * j + x);
    CHECK(cok_vga_mirror(&image, true));
    CHECK(memcmp(image.pixels, with_pairs, sizeof with_pairs) == 0);
    cok_vga_free(&image);
    CHECK(cok_vga_decode(record, n + 16, NULL, &image) == COK_VGA_OK);
    CHECK(cok_vga_mirror(&image, false));
    CHECK(memcmp(image.pixels, without, sizeof without) == 0);
    cok_vga_free(&image);
    /* 4 by 1 0x11: mask 0 ff 0 ff, pixels 1 2 3 4: with pairs the pixels are 3 4 1 2 and the mask
     * 0 ff 0 ff (without, the flip's 4 3 2 1 and ff 0 ff 0). */
    n = header(record, 4, 1, 0, 0, COK_VGA_MASKED);
    const uint8_t masked[] = {0, 0xff, 0, 0xff, 1, 2, 3, 4};
    memcpy(record + n, masked, sizeof masked);
    CHECK(cok_vga_decode(record, n + sizeof masked, NULL, &image) == COK_VGA_OK);
    CHECK(cok_vga_mirror(&image, true) && image.and_xor);
    const uint8_t pairs_pixels[4] = {3, 4, 1, 2}, pairs_mask[4] = {0, 0xff, 0, 0xff};
    CHECK(memcmp(image.pixels, pairs_pixels, 4) == 0 && memcmp(image.mask, pairs_mask, 4) == 0);
    cok_vga_free(&image);
    CHECK(cok_vga_decode(record, n + sizeof masked, NULL, &image) == COK_VGA_OK);
    CHECK(cok_vga_mirror(&image, false) && image.and_xor);
    CHECK(image.pixels[0] == 4 && image.pixels[1] == 3 && image.pixels[2] == 2 &&
          image.pixels[3] == 1);
    CHECK(image.mask[0] == 0xff && image.mask[1] == 0 && image.mask[2] == 0xff &&
          image.mask[3] == 0);
    cok_vga_free(&image);
    /* An odd row (3 pixels) turns, its pair swapped, and its last pixel stays: 1 2 3 -> 2 3 1. */
    uint8_t odd[3] = {1, 2, 3};
    cok_vga_image three = {.width = 3, .height = 1, .format = COK_VGA_RAW, .pixels = odd};
    CHECK(cok_vga_mirror(&three, true));
    CHECK(odd[0] == 2 && odd[1] == 3 && odd[2] == 1);
    /* 0x12 (packed) is refused with pairs too, and its pixels are kept. */
    uint8_t packed[4] = {1, 2, 3, 4};
    cok_vga_image refused = {.width = 4, .height = 1, .format = COK_VGA_PACKED, .pixels = packed};
    CHECK(!cok_vga_mirror(&refused, true));
    CHECK(packed[0] == 1 && packed[1] == 2 && packed[2] == 3 && packed[3] == 4);
}

/* FNV-1a, 32 bits, over n bytes. */
static uint32_t fnv1a(const uint8_t *p, size_t n)
{
    uint32_t h = 0x811c9dc5u;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x01000193u;
    return h;
}

/* A picture's digest: FNV-1a over its pixels row by row, 16 where transparent. */
static uint32_t picture_digest(const cok_vga_image *image)
{
    uint32_t h = 0x811c9dc5u;
    size_t n = (size_t)image->width * image->height;
    for (size_t k = 0; k < n; ++k) {
        uint8_t v = image->mask != NULL && image->mask[k] != 0 ? 16 : image->pixels[k];
        h = (h ^ v) * 0x01000193u;
    }
    return h;
}

/* Whether a library holds pictures and palettes (TILE; its other records are data). */
static bool is_tile(const hlib_library *library) { return strcmp(library->type, "TILE") == 0; }

/* Visits each record of a library, nested libraries too (id maps skipped): path is the
 * record's index, then its nested library's, as "3" or "1/1". */
typedef void (*record_visitor)(void *context, const char *path, const hlib_library *library,
                               const uint8_t *record, size_t size);

static void visit_records(const uint8_t *data, size_t size, const char *path,
                          record_visitor visit, void *context)
{
    hlib_library lib;
    CHECK(hlib_parse(data, size, &lib) == HLIB_OK);
    for (size_t i = (lib.flags & HLIB_ID_MAP) ? 1 : 0; i < lib.count; ++i) {
        const uint8_t *record;
        size_t n;
        CHECK(hlib_record_at(&lib, i, &record, &n) == HLIB_OK);
        char sub[128];
        snprintf(sub, sizeof sub, "%s%s%zu", path, path[0] != '\0' ? "/" : "", i);
        if (hlib_is_library(record, n))
            visit_records(record, n, sub, visit, context);
        else
            visit(context, sub, &lib, record, n);
    }
}

/* --pictures: one line a record, of a picture "PATH picture WxH X,Y KIND DIGEST" (KIND the
 * format's low 4 bits), of a palette "PATH palette DIGEST" (the 48 DAC bytes of entries
 * 0-15), "PATH refused" for one that does not decode or load. Other records print nothing. */
static void list_line(void *context, const char *path, const hlib_library *library,
                      const uint8_t *record, size_t size)
{
    (void)context;
    if (!is_tile(library)) return;
    if (cok_vga_is_palette(record, size)) {
        cok_vga_palette palette;
        memset(&palette, 0, sizeof palette);
        if (!cok_vga_load_palette(&palette, record, size)) {
            printf("%s refused\n", path);
            return;
        }
        uint8_t dac[48];
        for (size_t i = 0; i < 16; ++i) memcpy(dac + 3 * i, palette.dac[i], 3);
        printf("%s palette %08x\n", path, fnv1a(dac, sizeof dac));
        return;
    }
    if (!cok_vga_is_picture(record, size)) return;
    cok_vga_image image = {0};
    if (cok_vga_decode(record, size, library, &image) != COK_VGA_OK) {
        printf("%s refused\n", path);
        return;
    }
    printf("%s picture %ux%u %d,%d %u %08x\n", path, image.width, image.height, image.x, image.y,
           image.format & 0xfu, picture_digest(&image));
    cok_vga_free(&image);
}

static void list_pictures(const char *file)
{
    uint8_t *data;
    size_t size;
    CHECK(hlib_read_file(file, &data, &size) == HLIB_OK);
    visit_records(data, size, "", list_line, NULL);
    free(data);
}

/* A picture header of a made-up EGA or Tandy picture: its height, x and y 0, width in bytes. */
static size_t ega_header(uint8_t *p, unsigned height, unsigned width_bytes, uint8_t format)
{
    put16(p, height);
    put16(p + 2, 0);
    put16(p + 4, 0);
    p[6] = (uint8_t)width_bytes;
    p[7] = format;
    return COK_VGA_HEADER;
}

/* The EGA and Tandy pictures (docs/games.md, "The art for EGA"), on the made-up libraries of
 * test_ega_data.h: each library's EGA and its Tandy form, every picture walked (nested ones
 * too) and each one's path, size and digest, as the brief's table gives them. */
struct text {
    char buf[1024];
    size_t len;
};

static void digest_line(void *context, const char *path, const hlib_library *library,
                        const uint8_t *record, size_t size)
{
    struct text *t = context;
    if (!is_tile(library) || !cok_vga_is_picture(record, size)) return;
    cok_vga_image image = {0};
    CHECK(cok_vga_decode(record, size, library, &image) == COK_VGA_OK);
    t->len += (size_t)snprintf(t->buf + t->len, sizeof t->buf - t->len, "%s %ux%u %08x\n", path,
                               (unsigned)image.width, (unsigned)image.height,
                               picture_digest(&image));
    cok_vga_free(&image);
}

static const struct {
    const char *name;
    const char *pictures;
} picture_digests[] = {
    {"raw", "1 16x3 b1501341\n2 8x2 c8fff215\n3 8x1 837b0ca1\n"},
    {"masked", "1 16x2 6127b3ea\n2 8x1 85ca4965\n"},
    {"clear", "1 16x2 a5bfe935\n2 8x1 013ac6e5\n"},
    {"packed", "1 320x3 4256435e\n2 80x2 2b2a6ad5\n3 8x1 bc06a03d\n4 8x1 bd9d714d\n5 8x1 e9dc98bd\n"},
    {"runs", "1 48x10 12f23ad1\n2 8x5 6b4158dc\n3 320x6 b17f02bd\n4 40x1 9ac378bc\n5 48x2 364436bb\n"},
    {"palettes", "2 128x2 c0d72942\n4 128x2 6dcb17ca\n6 128x2 543034c5\n8 128x2 414805c5\n"
                 "10 128x2 7a787080\n12 128x2 fb816580\n14 128x2 1adc29c5\n"},
    {"empty", "1 8x4 b2f8fa65\n2 24x12 3e011f65\n3 24x12 3e011f65\n4 24x12 3e011f65\n"},
    {"kept", "1 24x9 513a75b5\n2 8x2 fc8c0efd\n3 8x1 ec94e4d5\n4 8x1 5ba6e6f4\n5 8x1 f0555e7d\n"},
    {"nested", "1/1 16x1 9d8e6672\n2/1 16x1 c9bfd1e4\n4/0 16x1 b26c48d0\n"},
    {"before", "0 8x1 6949fbd0\n"},
};

static void test_ega_pictures(void)
{
    for (size_t i = 0; i < sizeof ega_cases / sizeof *ega_cases; ++i) {
        CHECK(strcmp(ega_cases[i].name, picture_digests[i].name) == 0);
        struct text ega = {{0}, 0}, tandy = {{0}, 0};
        visit_records(ega_cases[i].ega, ega_cases[i].ega_size, "", digest_line, &ega);
        visit_records(ega_cases[i].tandy, ega_cases[i].tandy_size, "", digest_line, &tandy);
        if (strcmp(ega.buf, picture_digests[i].pictures) != 0 ||
            strcmp(tandy.buf, picture_digests[i].pictures) != 0) {
            fprintf(stderr, "%s: EGA\n%sTandy\n%s", picture_digests[i].name, ega.buf, tandy.buf);
            exit(EXIT_FAILURE);
        }
    }
}

/* Every transparent pixel of every picture is 0 (the digests do not see one). */
static void zero_hidden(void *context, const char *path, const hlib_library *library,
                        const uint8_t *record, size_t size)
{
    (void)context;
    if (!is_tile(library) || !cok_vga_is_picture(record, size)) return;
    cok_vga_image image = {0};
    CHECK(cok_vga_decode(record, size, library, &image) == COK_VGA_OK);
    for (size_t k = 0; image.mask != NULL && k < (size_t)image.width * image.height; ++k)
        if (image.mask[k] != 0) CHECK(image.pixels[k] == 0);
    (void)path;
    cok_vga_free(&image);
}

static void test_ega_hidden(void)
{
    for (size_t i = 0; i < sizeof ega_cases / sizeof *ega_cases; ++i) {
        visit_records(ega_cases[i].ega, ega_cases[i].ega_size, "", zero_hidden, NULL);
        visit_records(ega_cases[i].tandy, ega_cases[i].tandy_size, "", zero_hidden, NULL);
    }
}

/* Record index of library data (its top level), as a record and its size. */
static void record_at(const uint8_t *data, size_t size, size_t index, const uint8_t **record,
                      size_t *n)
{
    hlib_library lib;
    CHECK(hlib_parse(data, size, &lib) == HLIB_OK);
    CHECK(hlib_record_at(&lib, index, record, n) == HLIB_OK);
}

/* Raw's first picture is at x -7, y 300; its palette (record 0, 16 colours with type 0)
 * loads: entry 0 is bytes 8-10 of the record >> 2, entry 15 bytes 53-55, entry 16 untouched. */
static void test_ega_palette(void)
{
    const uint8_t *libs[] = {raw_ega, raw_tandy};
    const size_t sizes[] = {sizeof raw_ega, sizeof raw_tandy};
    for (size_t k = 0; k < 2; ++k) {
        const uint8_t *picture, *palette;
        size_t picture_size, palette_size;
        record_at(libs[k], sizes[k], 1, &picture, &picture_size);
        cok_vga_image image = {0};
        CHECK(cok_vga_decode(picture, picture_size, NULL, &image) == COK_VGA_OK);
        CHECK(image.x == -7 && image.y == 300 && image.width == 16 && image.height == 3);
        cok_vga_free(&image);
        record_at(libs[k], sizes[k], 0, &palette, &palette_size);
        cok_vga_palette pal;
        memset(&pal, 0, sizeof pal);
        cok_vga_set(&pal, 16, 1, 2, 3);
        CHECK(cok_vga_load_palette(&pal, palette, palette_size));
        for (size_t c = 0; c < 3; ++c) {
            CHECK(pal.dac[0][c] == palette[8 + c] >> 2);
            CHECK(pal.dac[15][c] == palette[53 + c] >> 2);
        }
        CHECK(pal.dac[16][0] == 1 && pal.dac[16][1] == 2 && pal.dac[16][2] == 3);
    }
    /* A 0x08 record of 47 bytes of colours is short of its 16 (refused); 48 is whole. */
    uint8_t record[COK_VGA_HEADER + 48] = {0};
    record[7] = COK_VGA_EGA_PALETTE;
    cok_vga_palette pal;
    memset(&pal, 0, sizeof pal);
    CHECK(!cok_vga_load_palette(&pal, record, COK_VGA_HEADER + 47));
    CHECK(cok_vga_load_palette(&pal, record, sizeof record));
    /* As a screen sets it: 16 colours too, moved shift entries on. */
    record[COK_VGA_HEADER + 45] = 0xfc;
    CHECK(!cok_vga_apply_palette(&pal, record, COK_VGA_HEADER + 47, 0, 0, NULL));
    CHECK(cok_vga_apply_palette(&pal, record, sizeof record, 32, 0, NULL));
    CHECK(pal.dac[47][0] == 0x3f && pal.dac[15][0] == 0 && pal.dac[48][0] == 0);
}

/* The pictures that are cut short are INVALID: the masked, packed and runs 1 of each display
 * at 8, 9 and 20 bytes (their headers and the start of their bodies). */
static void test_ega_refusals(void)
{
    const uint8_t *libs[] = {masked_ega, masked_tandy, packed_ega, packed_tandy, runs_ega, runs_tandy};
    const size_t sizes[] = {sizeof masked_ega, sizeof masked_tandy, sizeof packed_ega,
                            sizeof packed_tandy, sizeof runs_ega, sizeof runs_tandy};
    static const size_t cuts[] = {8, 9, 20};
    for (size_t k = 0; k < 6; ++k) {
        const uint8_t *picture;
        size_t picture_size;
        record_at(libs[k], sizes[k], 1, &picture, &picture_size);
        for (size_t c = 0; c < 3; ++c) {
            CHECK(cuts[c] < picture_size);
            cok_vga_image image = {0};
            CHECK(cok_vga_decode(picture, cuts[c], NULL, &image) == COK_VGA_INVALID);
        }
    }
    /* Runs of one EGA byte: R D codes data, the codes that are refused and the one that is not. */
    static const struct {
        uint8_t body[8];
        size_t size;
        cok_vga_status want;
    } runs[] = {
        {{1, 0, 0, 0, 0x01}, 5, COK_VGA_INVALID},          /* skip, no 0 after it */
        {{2, 0, 0, 0, 0x02, 0x00}, 6, COK_VGA_INVALID},    /* past the row */
        {{1, 0, 0, 0, 0x41}, 5, COK_VGA_INVALID},          /* no mask byte */
        {{2, 0, 0, 0, 0xc1, 0x00}, 6, COK_VGA_INVALID},    /* a data byte, D 0 */
        {{2, 0, 0, 0, 0x81, 0x00}, 6, COK_VGA_INVALID},    /* a repeat, D 0 */
        {{2, 0, 1, 0, 0xc1, 0x00, 0xff}, 7, COK_VGA_INVALID}, /* one plane's data of four */
        {{2, 0, 0, 0, 0x01, 0x00}, 6, COK_VGA_OK},        /* a skip, all transparent */
    };
    for (size_t i = 0; i < sizeof runs / sizeof *runs; ++i) {
        uint8_t record[COK_VGA_HEADER + 8];
        size_t n = ega_header(record, 1, 1, COK_VGA_EGA_RUNS);
        memcpy(record + n, runs[i].body, runs[i].size);
        cok_vga_image image = {0};
        cok_vga_status got = cok_vga_decode(record, n + runs[i].size, NULL, &image);
        CHECK(got == runs[i].want);
        if (got == COK_VGA_OK) {
            CHECK(image.width == 8 && image.height == 1 && image.mask != NULL);
            for (unsigned x = 0; x < 8; ++x) CHECK(image.mask[x] == 1);
        }
        cok_vga_free(&image);
    }
}

/* Records one byte short, and whole: a masked EGA byte is its mask and four planes; a run of two
 * masked bytes has both masks among the codes (the data after them is not one). */
static void test_ega_limits(void)
{
    uint8_t record[COK_VGA_HEADER + 16] = {0};
    cok_vga_image image = {0};
    size_t n = ega_header(record, 1, 1, COK_VGA_EGA_MASKED);
    CHECK(cok_vga_decode(record, n + 4, NULL, &image) == COK_VGA_INVALID);
    CHECK(cok_vga_decode(record, n + 5, NULL, &image) == COK_VGA_OK);
    cok_vga_free(&image);
    static const uint8_t short_masks[] = {2, 0, 2, 0, 0x42, 0xff, 0xff, 0xff, 0, 0, 0, 0, 0, 0};
    static const uint8_t masks[] = {4, 0, 2, 0, 0x42, 0xff, 0xff, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    n = ega_header(record, 1, 2, COK_VGA_EGA_RUNS);
    memcpy(record + n, short_masks, sizeof short_masks);
    CHECK(cok_vga_decode(record, n + sizeof short_masks, NULL, &image) == COK_VGA_INVALID);
    memcpy(record + n, masks, sizeof masks);
    CHECK(cok_vga_decode(record, n + sizeof masks, NULL, &image) == COK_VGA_OK);
    cok_vga_free(&image);
}

/* cok_vga_mirror: masked 1 turns in each display (the pixels and the mask of each row
 * reversed); packed 1 and runs 1 are refused, their pixels kept. */
static void test_ega_mirror(void)
{
    const uint8_t *libs[] = {masked_ega, masked_tandy};
    const size_t sizes[] = {sizeof masked_ega, sizeof masked_tandy};
    for (size_t k = 0; k < 2; ++k) {
        const uint8_t *picture;
        size_t picture_size;
        record_at(libs[k], sizes[k], 1, &picture, &picture_size);
        cok_vga_image image = {0};
        CHECK(cok_vga_decode(picture, picture_size, NULL, &image) == COK_VGA_OK);
        size_t w = image.width, count = w * image.height;
        uint8_t *pixels = malloc(count), *mask = malloc(count);
        CHECK(pixels != NULL && mask != NULL);
        memcpy(pixels, image.pixels, count);
        memcpy(mask, image.mask, count);
        CHECK(cok_vga_mirror(&image, false));
        for (size_t j = 0; j < image.height; ++j)
            for (size_t c = 0; c < w; ++c) {
                CHECK(image.pixels[j * w + c] == pixels[j * w + w - 1 - c]);
                CHECK(image.mask[j * w + c] == mask[j * w + w - 1 - c]);
            }
        free(pixels);
        free(mask);
        cok_vga_free(&image);
    }
    const uint8_t *refused[] = {packed_ega, packed_tandy, runs_ega, runs_tandy};
    const size_t refused_sizes[] = {sizeof packed_ega, sizeof packed_tandy, sizeof runs_ega,
                                    sizeof runs_tandy};
    for (size_t k = 0; k < 4; ++k) {
        const uint8_t *picture;
        size_t picture_size;
        record_at(refused[k], refused_sizes[k], 1, &picture, &picture_size);
        cok_vga_image image = {0};
        CHECK(cok_vga_decode(picture, picture_size, NULL, &image) == COK_VGA_OK);
        size_t count = (size_t)image.width * image.height;
        uint8_t *kept = malloc(count);
        CHECK(kept != NULL);
        memcpy(kept, image.pixels, count);
        CHECK(!cok_vga_mirror(&image, false));
        CHECK(memcmp(kept, image.pixels, count) == 0);
        free(kept);
        cok_vga_free(&image);
    }
}

struct tally {
    size_t pictures, composed;
};

/* Decodes each picture of a TILE library, each pixel below 16, and counts them. */
static void tally_picture(void *context, const char *path, const hlib_library *library,
                          const uint8_t *record, size_t size)
{
    struct tally *t = context;
    (void)path;
    if (!is_tile(library) || !cok_vga_is_picture(record, size)) return;
    cok_vga_image image = {0};
    CHECK(cok_vga_decode(record, size, library, &image) == COK_VGA_OK);
    for (size_t k = 0; k < (size_t)image.width * image.height; ++k) CHECK(image.pixels[k] < 16);
    ++t->pictures;
    if (image.format == COK_VGA_COMPOSED || image.format == COK_VGA_TANDY_COMPOSED) ++t->composed;
    cok_vga_free(&image);
}

/* Where DQKAssets/ holds the game: its 19 libraries converted for EGA (cok_ega_convert),
 * every picture decoded: 1,827 (7 composed), none refused, each pixel below 16. */
static void test_game_ega(void)
{
    static const char *const files[] = {
        "DISK1/ALWAYS.TLB", "DISK1/TITLE.TLB", "DISK2/8X8DB.TLB", "DISK2/8X8DC.TLB",
        "DISK2/BACK.TLB",   "DISK2/BIGPIC.TLB", "DISK2/COMSPR.TLB", "DISK2/CPIC.TLB",
        "DISK2/DUNGCOM.TLB", "DISK2/PICA.TLB", "DISK2/PICB.TLB",   "DISK2/PICC.TLB",
        "DISK2/SPRIT.TLB",  "DISK2/TOPVIEW.TLB", "DISK2/WILDCOM.TLB", "DISK3/CBODY.TLB",
        "DISK3/FINAL.TLB",  "DISK3/FRAME.TLB",  "DISK3/GEN.TLB",
    };
    size_t total = 0, composed = 0;
    for (size_t f = 0; f < sizeof files / sizeof *files; ++f) {
        char path[64];
        snprintf(path, sizeof path, "DQKAssets/%s", files[f]);
        uint8_t *data;
        size_t size;
        hlib_status status = hlib_read_file(path, &data, &size);
        if (status == HLIB_IO_ERROR && f == 0) {
            puts("test_vga: no DQKAssets/: the EGA pictures skipped");
            return;
        }
        CHECK(status == HLIB_OK);
        uint8_t *ega;
        size_t ega_size;
        CHECK(cok_ega_convert(data, size, &ega, &ega_size) == COK_EGA_OK);
        free(data);
        struct tally t = {0, 0};
        visit_records(ega, ega_size, "", tally_picture, &t);
        total += t.pictures;
        composed += t.composed;
        free(ega);
    }
    CHECK(total == 1827 && composed == 7);
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--pictures") == 0) {
        list_pictures(argv[2]);
        return 0;
    }
    test_library();
    test_pictures();
    test_mirror();
    test_tandy_mirror();
    test_composed();
    test_column();
    test_palette();
    test_cycles();
    test_draw();
    test_game();
    test_combat();
    test_ega_pictures();
    test_ega_hidden();
    test_ega_palette();
    test_ega_refusals();
    test_ega_limits();
    test_ega_mirror();
    test_game_ega();
    puts("test_vga: ok");
    return 0;
}
