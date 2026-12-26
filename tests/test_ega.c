#define _POSIX_C_SOURCE 200809L /* mkdtemp */
/* The installer's art converter (ega.h): the VGA libraries of test_ega_data.h
 * (made by the installer's own routine: each converts to its EGA bytes),
 * the refusals and limits of the port, the converter twice, and the
 * Dark Queen's libraries where DQKAssets/ holds them (every .TLB converts,
 * at the installer's sizes). With an argument, --convert IN OUT writes a
 * converted library (part 55a3's check uses it). */
#include "ega.h"
#include "hlib.h"
#include "test_temp.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
    exit(EXIT_FAILURE); \
} } while (0)

#include "test_ega_data.h"

static void put16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, size_t v)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}

/* A library of one record of the given type (its 24 bytes of header and
 * offsets, then the record); returns its size. */
static size_t one_record(uint8_t *lib, const char *type, const uint8_t *record, size_t n)
{
    memcpy(lib, "HLIB", 4);
    put32(lib + 4, 24 + n);
    put16(lib + 8, 1);
    put16(lib + 10, 0);
    memcpy(lib + 12, type, 4);
    put32(lib + 16, 24);
    put32(lib + 20, 24 + n);
    if (n > 0) memcpy(lib + 24, record, n);
    return 24 + n;
}

/* A picture record: u16 height, i16 0, i16 0, u8 r[6], u8 format, then the
 * data bytes and zeros zero bytes; returns its size. */
static size_t picture(uint8_t *out, unsigned height, unsigned r6, unsigned format,
                      const uint8_t *data, size_t n, size_t zeros)
{
    put16(out, height);
    put16(out + 2, 0);
    put16(out + 4, 0);
    out[6] = (uint8_t)r6;
    out[7] = (uint8_t)format;
    if (n > 0) memcpy(out + 8, data, n);
    memset(out + 8 + n, 0, zeros);
    return 8 + n + zeros;
}

/* A palette record (format 0x18): type, first, count and cycles 0, then n bytes. */
static size_t palette_record(uint8_t *out, unsigned type, unsigned first, unsigned count, size_t n)
{
    put16(out, type);
    put16(out + 2, first);
    put16(out + 4, count);
    out[6] = 0;
    out[7] = 0x18;
    memset(out + 8, 0, n);
    return 8 + n;
}

/* Converts library: the status wanted; on OK the size wanted and the bytes
 * (when want is not NULL). After INVALID, *out and *out_size are NULL and 0. */
static void expect_ok(const uint8_t *library, size_t size, const uint8_t *want, size_t want_size)
{
    uint8_t *out = NULL;
    size_t out_size = 0;
    CHECK(cok_ega_convert(library, size, &out, &out_size) == COK_EGA_OK);
    CHECK(out != NULL && out_size == want_size);
    CHECK(want == NULL || memcmp(out, want, want_size) == 0);
    free(out);
}

static void expect_invalid(const uint8_t *library, size_t size)
{
    static uint8_t marker;
    uint8_t *out = &marker;
    size_t out_size = 99;
    CHECK(cok_ega_convert(library, size, &out, &out_size) == COK_EGA_INVALID);
    CHECK(out == NULL && out_size == 0);
}

static void test_cases(void)
{
    for (size_t i = 0; i < sizeof ega_cases / sizeof *ega_cases; ++i) {
        uint8_t *out = NULL;
        size_t out_size = 0;
        CHECK(cok_ega_convert(ega_cases[i].vga, ega_cases[i].vga_size, &out, &out_size) ==
              COK_EGA_OK);
        CHECK(out_size == ega_cases[i].ega_size);
        CHECK(memcmp(out, ega_cases[i].ega, out_size) == 0);
        free(out);
    }
}

/* Each case's EGA and Tandy bytes convert to themselves: nothing is left to do. */
static void test_twice(void)
{
    for (size_t i = 0; i < sizeof ega_cases / sizeof *ega_cases; ++i) {
        expect_ok(ega_cases[i].ega, ega_cases[i].ega_size, ega_cases[i].ega, ega_cases[i].ega_size);
        expect_ok(ega_cases[i].tandy, ega_cases[i].tandy_size, ega_cases[i].tandy,
                  ega_cases[i].tandy_size);
    }
}

/* Entry 0's colour lies under a 0x15's transparent pixels (0899:051e turns 0xff
 * into 0, then every colour through the table): a palette that makes 0 the EGA
 * colour 5, then ff 00 01 ff 03 ff 02 04. The bytes are INSTALL.EXE's own. */
static void test_hidden_colour(void)
{
    uint8_t rec[2][64], lib[200], want[200];
    static const uint8_t nibbles[8] = {0x51, 0x23, 0x45, 0x67, 0x89, 0xab, 0xcd, 0xef};
    static const uint8_t pixels[8] = {0xff, 0x03, 0x00, 0xff, 0x01, 0x02, 0xff, 0x04};
    static const uint8_t ega[14] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01,
                                    0x94, 0xfc, 0x0a, 0xd5, 0x00, 0x00};
    CHECK(palette_record(rec[0], 5, 0, 16, 56) == 64);
    memcpy(rec[0] + 56, nibbles, 8);
    CHECK(picture(rec[1], 1, 2, 0x15, pixels, 8, 0) == 16);
    one_record(lib, "TILE", NULL, 0);
    put16(lib + 8, 2);
    put32(lib + 16, 28);
    put32(lib + 20, 92);
    put32(lib + 24, 108);
    put32(lib + 4, 108);
    memcpy(lib + 28, rec[0], 64);
    memcpy(lib + 92, rec[1], 16);
    memcpy(want, lib, 84); /* the palette's header and 48 bytes */
    put32(want + 4, 98);
    put32(want + 20, 84);
    put32(want + 24, 98);
    put16(want + 28, 0);
    want[35] = 0x08;
    memcpy(want + 84, ega, sizeof ega);
    expect_ok(lib, 108, want, 98);
}

static void test_palette_limits(void)
{
    uint8_t rec[1024], lib[1100];
    /* type, first, count, then the bytes after the header: 8 + n in all. */
    size_t n = palette_record(rec, 5, 250, 7, 60);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = palette_record(rec, 5, 240, 16, 56);
    expect_ok(lib, one_record(lib, "TILE", rec, n), NULL, 80);
    n = palette_record(rec, 5, 32, 32, 111);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = palette_record(rec, 5, 32, 4, 14);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    /* 17 colours have 9 bytes of nibbles. */
    n = palette_record(rec, 5, 32, 17, 59);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = palette_record(rec, 5, 32, 17, 60);
    expect_ok(lib, one_record(lib, "TILE", rec, n), NULL, 80);
    n = palette_record(rec, 4, 0, 0, 895);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = palette_record(rec, 4, 9, 9, 896);
    expect_ok(lib, one_record(lib, "TILE", rec, n), NULL, 80);
}

/* The four runs of rows with 2 * n bytes each: a fixed row of 0x17 at each
 * height, as the limits of R and D need (rows of 02 05 05 00). */
static void test_runs_limits(void)
{
    static const unsigned heights[] = {2000, 32767, 32768};
    static const size_t sizes[] = {12036, 196638};
    for (unsigned t = 0; t < 3; ++t) {
        size_t h = heights[t];
        size_t n = 8 + 16 * h;
        uint8_t *rec = malloc(n), *lib = malloc(24 + n);
        CHECK(rec != NULL && lib != NULL);
        picture(rec, (unsigned)h, 2, 0x17, NULL, 0, 0);
        for (size_t r = 0; r < 4 * h; ++r) memcpy(rec + 8 + 4 * r, "\x02\x05\x05\x00", 4);
        size_t size = one_record(lib, "TILE", rec, n);
        if (t < 2)
            expect_ok(lib, size, NULL, sizes[t]);
        else
            expect_invalid(lib, size);
        free(rec);
        free(lib);
    }
}

/* The refusals and limits of the port, one CHECK each (its own table, test 2
 * of ega.h's notes): each library is a single TILE record unless said. */
static void test_refusals(void)
{
    uint8_t rec[1024], lib[1100], want[1100], flat[300];
    size_t n, size;

    /* Sizes and the header. */
    memset(lib, 0, sizeof lib);
    n = picture(rec, 1, 2, 0x0f, NULL, 0, 8);
    size = one_record(lib, "TILE", rec, n);
    expect_invalid(lib, 0);
    expect_invalid(lib, 15);
    expect_invalid(lib, 16);
    expect_invalid(lib, 23);
    memcpy(flat, lib, size);
    flat[3] = 'X';
    expect_invalid(flat, size); /* "HLIX" */
    /* The format 0x0f is copied (a 40-byte library, unchanged). */
    expect_ok(lib, size, lib, size);

    /* Offsets: record 0 at 23 lies in the table; 33 is past its end at 32. */
    memcpy(flat, lib, size);
    put32(flat + 16, 23);
    expect_invalid(flat, size);
    memcpy(flat, lib, size);
    put32(flat + 16, 33);
    put32(flat + 20, 32);
    expect_invalid(flat, 32);
    memcpy(flat, lib, size);
    put32(flat + 20, 33);
    expect_invalid(flat, 32);

    /* No records: 20 bytes, the offset of the end is 20. */
    memset(flat, 0, sizeof flat);
    memcpy(flat, "HLIB", 4);
    put32(flat + 4, 20);
    put16(flat + 8, 0);
    memcpy(flat + 12, "TILE", 4);
    put32(flat + 16, 20);
    expect_ok(flat, 20, flat, 20);

    /* A record of 7 bytes: refused as a picture, copied as DATA's. */
    static const uint8_t seven[7] = {1, 2, 3, 4, 5, 6, 7};
    size = one_record(lib, "TILE", seven, 7);
    expect_invalid(lib, size);
    size = one_record(lib, "DATA", seven, 7);
    expect_ok(lib, size, lib, 31);

    /* Formats 0x13, 0x16 and 0x80 are none of the installer's. */
    static const unsigned bad[] = {0x13, 0x16, 0x80};
    for (unsigned i = 0; i < 3; ++i) {
        n = picture(rec, 1, 2, bad[i], NULL, 0, 8);
        expect_invalid(lib, one_record(lib, "TILE", rec, n));
    }

    /* 0x10 with a height of 0: the record's offset is 24, its header
     * holds the new width (1) and format 0. */
    n = picture(rec, 0, 2, 0x10, NULL, 0, 0);
    size = one_record(lib, "TILE", rec, n);
    memcpy(want, lib, size);
    want[30] = 1;
    want[31] = 0;
    expect_ok(lib, size, want, size);

    /* 0x10 with an odd r[6] or a width over 40 (328 bytes) is refused; 40 is
     * the most (320 zero bytes of pixels). */
    n = picture(rec, 1, 3, 0x10, NULL, 0, 12);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = picture(rec, 1, 82, 0x10, NULL, 0, 328);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = picture(rec, 1, 80, 0x10, NULL, 0, 320);
    expect_ok(lib, one_record(lib, "TILE", rec, n), NULL, 192);

    /* Too few bytes: a plane's byte (8 pixels) needs 8 of 0x10 and 0x15, 16 of 0x11. */
    n = picture(rec, 1, 2, 0x10, NULL, 0, 7);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = picture(rec, 1, 2, 0x11, NULL, 0, 15);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = picture(rec, 1, 2, 0x15, NULL, 0, 7);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));

    /* PackBits: a row that stops short (4 of its 8 bytes), a literal past the
     * input's end, a run with no byte. */
    static const uint8_t p1[] = {0x03, 0x05, 0x05, 0x05, 0x05};
    static const uint8_t p2[] = {0x07, 0x05, 0x05};
    static const uint8_t p3[] = {0xf9};
    static const uint8_t p5[] = {0x07, 1, 2, 3, 4, 5, 6, 7}; /* one byte short */
    n = picture(rec, 1, 2, 0x12, p1, sizeof p1, 0);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = picture(rec, 1, 2, 0x12, p2, sizeof p2, 0);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = picture(rec, 1, 2, 0x12, p3, sizeof p3, 0);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = picture(rec, 1, 2, 0x12, p5, sizeof p5, 0);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    /* f9 05: eight 5s; the planes are ff 00 ff 00, one literal; the record's
     * 8 zero bytes and the pad. */
    static const uint8_t p4[] = {0xf9, 0x05};
    static const uint8_t p4_out[22] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0xd2,
                                       0x03, 0xff, 0x00, 0xff, 0x00};
    n = picture(rec, 1, 2, 0x12, p4, sizeof p4, 0);
    size = one_record(want, "TILE", p4_out, 22);
    expect_ok(lib, one_record(lib, "TILE", rec, n), want, size);

    /* Runs: the input ends before the fourth plane's row, or inside a literal. */
    static const uint8_t r1[] = {0x00, 0x00, 0x00};
    static const uint8_t r2[] = {0x05, 0x05, 0x00, 0x00, 0x00};
    n = picture(rec, 1, 2, 0x17, r1, sizeof r1, 0);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    n = picture(rec, 1, 2, 0x17, r2, sizeof r2, 0);
    expect_invalid(lib, one_record(lib, "TILE", rec, n));
    static const uint8_t r3[] = {0x00, 0x00, 0x00, 0x00};
    static const uint8_t r3_out[14] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x03,
                                       0x01, 0x00, 0x00, 0x00, 0x00, 0x00};
    n = picture(rec, 1, 2, 0x17, r3, sizeof r3, 0);
    size = one_record(want, "TILE", r3_out, 14);
    expect_ok(lib, one_record(lib, "TILE", rec, n), want, size);
    static const uint8_t r4[] = {0x04, 0x01, 0x02, 0x03, 0x04, 0x00, 0x02, 0x01, 0x02, 0x00,
                                 0x02, 0x01, 0x02, 0x00, 0x02, 0x01, 0x02, 0x00};
    static const uint8_t r4_out[18] = {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x03, 0x02,
                                       0x00, 0x01, 0x00, 0xc1, 0x00, 0xf0, 0x0f, 0x00, 0x00};
    n = picture(rec, 1, 2, 0x17, r4, sizeof r4, 0);
    size = one_record(want, "TILE", r4_out, 18);
    expect_ok(lib, one_record(lib, "TILE", rec, n), want, size);

    /* The widest row (80 pixels a plane), the last plane's literal one pixel
     * past it: the pixel is dropped. */
    memset(flat, 0, sizeof flat);
    flat[3] = 80;
    n = picture(rec, 1, 80, 0x17, flat, 85, 0);
    size = one_record(lib, "TILE", rec, n);
    uint8_t *whole = NULL;
    size_t whole_size = 0;
    CHECK(cok_ega_convert(lib, size, &whole, &whole_size) == COK_EGA_OK);
    flat[3] = 81;
    n = picture(rec, 1, 80, 0x17, flat, 86, 0);
    expect_ok(lib, one_record(lib, "TILE", rec, n), whole, whole_size);
    free(whole);

    /* A palette: the kinds and the limits (the record's size is its data's). */
    test_palette_limits();
    /* R and D over 0xffff. */
    test_runs_limits();

    /* A library of 0x10 with 8 zero bytes inside 1 to 5 HLIB libraries: 60,
     * 84, 108, 132 bytes, and the depth 5 refused (the depth is at most 4). */
    static uint8_t a[256], b[256];
    n = picture(rec, 1, 2, 0x10, NULL, 0, 8);
    size = one_record(a, "TILE", rec, n);
    uint8_t *inner = a, *outer = b;
    static const size_t nested[] = {60, 84, 108, 132};
    for (unsigned depth = 1; depth <= 5; ++depth) {
        size = one_record(outer, "HLIB", inner, size);
        if (depth < 5)
            expect_ok(outer, size, NULL, nested[depth - 1]);
        else
            expect_invalid(outer, size);
        uint8_t *swap = inner;
        inner = outer;
        outer = swap;
    }
}

/* build/test_ega --convert IN OUT: IN's library converted and written to OUT,
 * 0 (nothing written otherwise, and why said on stderr, 1). */
static int convert_file(const char *in, const char *out)
{
    uint8_t *data;
    size_t size;
    hlib_status status_read = hlib_read_file(in, &data, &size);
    if (status_read != HLIB_OK) {
        fprintf(stderr, "test_ega: cannot read %s: %s\n", in, hlib_status_string(status_read));
        return 1;
    }
    uint8_t *bytes = NULL;
    size_t n = 0;
    cok_ega_status status = cok_ega_convert(data, size, &bytes, &n);
    free(data);
    if (status != COK_EGA_OK) {
        fprintf(stderr, "test_ega: %s: %s\n", in,
                status == COK_EGA_MEMORY ? "not enough memory" : "not a library the installer converts");
        return 1;
    }
    FILE *file = fopen(out, "wb");
    bool written = file != NULL && fwrite(bytes, 1, n, file) == n;
    if (file != NULL && fclose(file) != 0) written = false;
    free(bytes);
    if (!written) {
        fprintf(stderr, "test_ega: cannot write %s\n", out);
        if (file != NULL) remove(out);
        return 1;
    }
    return 0;
}

/* --convert (the same program, one file in and out): the converted bytes of
 * a made-up library are written; a broken one is said so, exits 1 and writes
 * nothing. The test's folder and its files are removed. */
static void test_convert_cli(void)
{
    char dir[512], in[600], out[600], bad[600], out_bad[600];
    CHECK(test_temp_dir(dir, sizeof dir, "test_ega") != NULL);
    snprintf(in, sizeof in, "%s/in.tlb", dir);
    snprintf(out, sizeof out, "%s/out.tlb", dir);
    snprintf(bad, sizeof bad, "%s/bad.tlb", dir);
    snprintf(out_bad, sizeof out_bad, "%s/out_bad.tlb", dir);
    FILE *f = fopen(in, "wb");
    CHECK(f != NULL);
    CHECK(fwrite(raw_vga, 1, sizeof raw_vga, f) == sizeof raw_vga);
    CHECK(fclose(f) == 0);
    f = fopen(bad, "wb");
    CHECK(f != NULL);
    CHECK(fwrite("HLIB", 1, 4, f) == 4);
    CHECK(fclose(f) == 0);
    CHECK(convert_file(in, out) == 0);
    uint8_t *written;
    size_t size;
    CHECK(hlib_read_file(out, &written, &size) == HLIB_OK);
    CHECK(size == sizeof raw_ega && memcmp(written, raw_ega, size) == 0);
    free(written);
    CHECK(convert_file(bad, out_bad) == 1);
    CHECK(access(out_bad, F_OK) != 0);
    CHECK(convert_file(in, dir) == 1); /* a folder is not a file to write */
    unlink(in);
    unlink(out);
    unlink(bad);
    rmdir(dir);
}

/* Where DQKAssets/ holds the game: its 19 libraries convert, each to the
 * installer's size (the bytes are part 55a3's check). Skipped, saying so, otherwise. */
static void test_game(void)
{
    static const struct {
        const char *file;
        size_t size;
    } libs[] = {
        {"DISK1/ALWAYS.TLB", 3698},     {"DISK1/TITLE.TLB", 117538},
        {"DISK2/8X8DB.TLB", 170868},    {"DISK2/8X8DC.TLB", 162994},
        {"DISK2/BACK.TLB", 79466},      {"DISK2/BIGPIC.TLB", 44796},
        {"DISK2/COMSPR.TLB", 16950},    {"DISK2/CPIC.TLB", 136308},
        {"DISK2/DUNGCOM.TLB", 41270},   {"DISK2/PICA.TLB", 122640},
        {"DISK2/PICB.TLB", 106600},     {"DISK2/PICC.TLB", 95170},
        {"DISK2/SPRIT.TLB", 101902},    {"DISK2/TOPVIEW.TLB", 992},
        {"DISK2/WILDCOM.TLB", 48378},   {"DISK3/CBODY.TLB", 36934},
        {"DISK3/FINAL.TLB", 109120},    {"DISK3/FRAME.TLB", 21834},
        {"DISK3/GEN.TLB", 13614},
    };
    for (size_t f = 0; f < sizeof libs / sizeof *libs; ++f) {
        char path[64];
        snprintf(path, sizeof path, "DQKAssets/%s", libs[f].file);
        uint8_t *data;
        size_t size;
        hlib_status status = hlib_read_file(path, &data, &size);
        if (status == HLIB_IO_ERROR && f == 0) {
            fputs("test_ega: no DQKAssets/: the installer's art converter skipped\n", stderr);
            return;
        }
        CHECK(status == HLIB_OK);
        uint8_t *out = NULL;
        size_t out_size = 0;
        CHECK(cok_ega_convert(data, size, &out, &out_size) == COK_EGA_OK);
        CHECK(out_size == libs[f].size);
        free(out);
        free(data);
    }
}

int main(int argc, char **argv)
{
    if (argc == 4 && strcmp(argv[1], "--convert") == 0) return convert_file(argv[2], argv[3]);
    if (argc != 1) {
        fputs("usage: test_ega [--convert IN OUT]\n", stderr);
        return 1;
    }
    test_cases();
    test_twice();
    test_hidden_colour();
    test_refusals();
    test_convert_cli();
    test_game();
    puts("test_ega: ok");
    return 0;
}
