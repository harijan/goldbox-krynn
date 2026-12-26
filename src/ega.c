#include "ega.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* The installer's converter (INSTALL.EXE 0899:1616, under the library walk
 * 129e:0ba4). Each address below is the routine that makes the rule. The
 * refusals are the port's own: on a broken library the original hangs or
 * reads on into the next record. */

enum { COK_EGA_MAX_WIDTH = 40 }; /* bytes a row of one plane (320 pixels, VGA's 80 bytes a plane) */

typedef struct {
    uint8_t *p;
    size_t n, cap;
} cok_ega_buf;

typedef struct {
    cok_ega_buf out;
    cok_ega_status status; /* the first error; OK until then */
    /* VGA colour to EGA colour (the palettes' nibbles, 0217). */
    uint8_t table[256];
} cok_ega_conv;

static uint16_t u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void fail(cok_ega_conv *c, cok_ega_status status)
{
    if (c->status == COK_EGA_OK) c->status = status;
}

/* Room for n more bytes at the end of b (doubling its capacity): false when
 * the memory is not there. */
static bool grow(cok_ega_buf *b, size_t n)
{
    if (n > SIZE_MAX - b->n) return false;
    size_t need = b->n + n;
    if (need <= b->cap) return true;
    size_t cap = b->cap == 0 ? 64 : b->cap;
    while (cap < need) {
        if (cap > SIZE_MAX / 2) return false;
        cap *= 2;
    }
    uint8_t *p = realloc(b->p, cap);
    if (p == NULL) return false;
    b->p = p;
    b->cap = cap;
    return true;
}

/* n bytes at the end of the output (sets the status when the memory is not
 * there): a pointer valid until the next reservation, NULL on failure. */
static uint8_t *reserve(cok_ega_conv *c, cok_ega_buf *b, size_t n)
{
    if (c->status != COK_EGA_OK) return NULL;
    if (!grow(b, n)) {
        fail(c, COK_EGA_MEMORY);
        return NULL;
    }
    uint8_t *at = b->p + b->n;
    b->n += n;
    return at;
}

static void put(cok_ega_conv *c, uint8_t v)
{
    uint8_t *o = reserve(c, &c->out, 1);
    if (o != NULL) *o = v;
}

static void copy(cok_ega_conv *c, const uint8_t *p, size_t n)
{
    uint8_t *o = reserve(c, &c->out, n);
    if (o != NULL) memcpy(o, p, n);
}

/* eight(px[8], out, stride) (000c:112f): for plane p in 0..3, out[p * stride]
 * is the 8 pixels' bit p, px[0] in bit 7. */
static void eight(const uint8_t px[8], uint8_t *out, size_t stride)
{
    for (unsigned p = 0; p < 4; ++p) {
        uint8_t v = 0;
        for (unsigned k = 0; k < 8; ++k) v |= (uint8_t)(((px[k] >> p) & 1) << (7 - k));
        out[p * stride] = v;
    }
}

/* Raw pixels (051e, 0496, 03e3): VGA holds plane by plane; plane k has pixels
 * k, k + 4, ... and its rows are 2 * width bytes, n = height * width. The
 * colours go through the table; 0x15's 0xff is transparent (mask bit 1
 * here) and becomes 0 before it (051e:0552), so entry 0's colour lies under
 * the mask; 0x11's mask byte's bit 7 is the mask. A mask bit
 * of 1 is TRANSPARENT in EGA's raw formats. Output: the masks (0x11, 0x15),
 * then plane 0's n bytes, 1's, 2's, 3's. */
static void raw(cok_ega_conv *c, const uint8_t *d, size_t size, uint8_t vga, size_t n)
{
    size_t need = vga == 0x11 ? 16 * n : 8 * n;
    if (size < need) {
        fail(c, COK_EGA_INVALID);
        return;
    }
    const uint8_t *mask = d;
    const uint8_t *pixels = vga == 0x11 ? d + 8 * n : d;
    size_t masks = vga == 0x10 ? 0 : n;
    uint8_t *o = reserve(c, &c->out, masks + 4 * n);
    if (o == NULL) return;
    for (size_t i = 0; i < n; ++i) {
        uint8_t px[8], bits = 0;
        for (unsigned k = 0; k < 8; ++k) {
            size_t at = (k & 3) * 2 * n + 2 * i + (k >> 2);
            uint8_t v = pixels[at];
            uint8_t bit = 0;
            if (vga == 0x15) {
                bit = v == 0xff;
                px[k] = c->table[bit ? 0 : v];
            } else {
                if (vga == 0x11) bit = mask[at] >> 7;
                px[k] = c->table[v];
            }
            bits |= (uint8_t)(bit << (7 - k));
        }
        if (masks != 0) o[i] = bits;
        eight(px, o + masks + i, n);
    }
}

/* Packs s (left bytes) into PackBits (0b99): a run of 2 to 128 equal bytes
 * is a count and the byte; the rest are literals of 1 to 128 bytes, which a
 * pair does not end, only three equal bytes do. */
static void pack(cok_ega_conv *c, const uint8_t *s, size_t left)
{
    while (left > 0 && c->status == COK_EGA_OK) {
        if (left > 1 && s[0] == s[1]) {
            size_t n = 0;
            while (n + 1 < left && n < 0x7f && s[n + 1] == s[0]) ++n;
            put(c, (uint8_t)(256 - n));
            put(c, s[0]);
            s += n + 1;
            left -= n + 1;
        } else {
            size_t n = 0;
            while (n < left && n < 0x80 && !(n + 2 < left && s[n] == s[n + 1] && s[n + 1] == s[n + 2]))
                ++n;
            put(c, (uint8_t)(n - 1));
            copy(c, s, n);
            s += n;
            left -= n;
        }
    }
}

/* Packed pictures (0c7f): each row is unpacked from the input until 8 *
 * width bytes are there (the surplus of a row is dropped), its four planes'
 * rows turned into EGA's bytes and packed on their own: runs never cross a
 * row. */
static void packed(cok_ega_conv *c, const uint8_t *d, size_t size, size_t height, size_t width)
{
    uint8_t row[8 * COK_EGA_MAX_WIDTH], planes[4 * COK_EGA_MAX_WIDTH];
    size_t want = 8 * width, pos = 0;
    for (size_t j = 0; j < height; ++j) {
        size_t got = 0;
        while (got < want) {
            if (pos >= size) {
                fail(c, COK_EGA_INVALID);
                return;
            }
            uint8_t code = d[pos++];
            if (code == 0x80) continue;
            if (code < 0x80) {
                size_t count = (size_t)code + 1;
                if (count > size - pos) {
                    fail(c, COK_EGA_INVALID);
                    return;
                }
                for (size_t k = 0; k < count; ++k, ++pos)
                    if (got < want) row[got++] = d[pos];
            } else {
                if (pos >= size) {
                    fail(c, COK_EGA_INVALID);
                    return;
                }
                uint8_t v = d[pos++];
                for (size_t k = 0; k < 257u - code && got < want; ++k) row[got++] = v;
            }
        }
        for (size_t i = 0; i < width; ++i) {
            uint8_t px[8];
            for (unsigned k = 0; k < 8; ++k)
                px[k] = c->table[row[(k & 3) * 2 * width + 2 * i + (k >> 2)]];
            eight(px, planes + i, width);
        }
        pack(c, planes, 4 * width);
    }
}

/* Passes a row's codes of the masked runs' input (0e53's walk): false at the
 * input's end, or a literal past it. */
static bool skip_row(const uint8_t *d, size_t size, size_t *pos)
{
    for (;;) {
        if (*pos >= size) return false;
        uint8_t code = d[(*pos)++];
        if (code == 0) return true;
        if (code < 0x80) {
            if (code > size - *pos) return false;
            *pos += code;
        }
    }
}

/* alike(a) (0670): the bytes from a on that equal the one before them, all
 * four planes, with mask 0xff. */
static size_t alike(uint8_t rowpx[4][COK_EGA_MAX_WIDTH], const uint8_t *mask, size_t width,
                    size_t a)
{
    size_t n = 1;
    while (a + n < width && mask[a + n] == 0xff) {
        bool same = true;
        for (unsigned p = 0; p < 4 && same; ++p) same = rowpx[p][a + n] == rowpx[p][a + n - 1];
        if (!same) break;
        ++n;
    }
    return n;
}

/* The n data bytes from a (8 pixels each), of each plane (into the planes). */
static void emit(uint8_t *plane[4], size_t *data, uint8_t rowpx[4][COK_EGA_MAX_WIDTH], size_t a,
                 size_t n)
{
    for (unsigned p = 0; p < 4; ++p)
        for (size_t i = 0; i < n; ++i) plane[p][*data + i] = rowpx[p][a + i];
    *data += n;
}

/* The rows of the masked runs' output (0db6, 06db): the codes go to the
 * output after its 4 bytes of R and D, the data to the planes. */
static void runs_rows(cok_ega_conv *c, const uint8_t *d, const size_t *start, size_t height,
                      size_t width, uint8_t *plane[4], size_t *data)
{
    uint8_t row[4][2 * COK_EGA_MAX_WIDTH], rowpx[4][COK_EGA_MAX_WIDTH], mask[COK_EGA_MAX_WIDTH];
    size_t cur[4];
    memcpy(cur, start, sizeof cur);
    for (size_t j = 0; j < height; ++j) {
        for (unsigned k = 0; k < 4; ++k) {
            /* The input's walk checked these rows: their bytes are there. */
            memset(row[k], 0xff, 2 * width);
            size_t x = 0;
            for (;;) {
                uint8_t code = d[cur[k]++];
                if (code == 0) break;
                if (code < 0x80) {
                    for (unsigned m = 0; m < code; ++m, ++x) {
                        uint8_t v = d[cur[k]++];
                        if (x < 2 * width) row[k][x] = v;
                    }
                } else {
                    x += 256u - code;
                }
            }
        }
        for (size_t x = 0; x < width; ++x) {
            uint8_t px[8], m = 0;
            for (unsigned k = 0; k < 8; ++k) {
                uint8_t v = row[k & 3][2 * x + (k >> 2)];
                if (v != 0xff) m |= (uint8_t)(1 << (7 - k));
                px[k] = c->table[v];
            }
            mask[x] = m;
            uint8_t bytes[4];
            eight(px, bytes, 1);
            for (unsigned p = 0; p < 4; ++p) rowpx[p][x] = bytes[p];
        }
        size_t a = 0;
        while (a < width) {
            size_t left = width - a, n = 1;
            if (mask[a] == 0) {
                while (a + n < width && mask[a + n] == 0) ++n;
                if (n < left) put(c, (uint8_t)n);
            } else if (mask[a] != 0xff) {
                while (a + n < width && mask[a + n] != 0 && mask[a + n] != 0xff) ++n;
                put(c, (uint8_t)(0x40 | n));
                for (size_t i = 0; i < n; ++i) put(c, mask[a + i]);
                emit(plane, data, rowpx, a, n);
            } else {
                n = alike(rowpx, mask, width, a);
                if (n >= 2) {
                    put(c, (uint8_t)(0x80 | n));
                    emit(plane, data, rowpx, a, 1);
                } else {
                    n = 1;
                    while (n < left && mask[a + n] == 0xff && alike(rowpx, mask, width, a + n - 1) < 2)
                        ++n;
                    put(c, (uint8_t)(0xc0 | n));
                    emit(plane, data, rowpx, a, n);
                }
            }
            a += n;
        }
        put(c, 0);
    }
}

/* Masked runs (0e53, reading 0db6, writing 06db and 0670): the input's four
 * planes each have their rows of codes, one after the other (walked first,
 * which finds where each plane starts). The output is R (the code bytes),
 * D (the data bytes of each plane), the codes, then the four planes' data. */
static void runs(cok_ega_conv *c, const uint8_t *d, size_t size, size_t height, size_t width)
{
    size_t start[4], pos = 0;
    for (unsigned k = 0; k < 4; ++k) {
        start[k] = pos;
        for (size_t j = 0; j < height; ++j)
            if (!skip_row(d, size, &pos)) {
                fail(c, COK_EGA_INVALID);
                return;
            }
    }
    size_t cells = height * width;
    uint8_t *plane[4] = {NULL, NULL, NULL, NULL};
    for (unsigned p = 0; p < 4; ++p) {
        plane[p] = malloc(cells == 0 ? 1 : cells);
        if (plane[p] == NULL) {
            fail(c, COK_EGA_MEMORY);
            break;
        }
    }
    uint8_t *header = reserve(c, &c->out, 4);
    size_t data = 0;
    if (c->status == COK_EGA_OK) {
        size_t at = (size_t)(header - c->out.p);
        runs_rows(c, d, start, height, width, plane, &data);
        size_t codes = c->out.n - at - 4;
        if (c->status == COK_EGA_OK && (codes > 0xffff || data > 0xffff)) fail(c, COK_EGA_INVALID);
        if (c->status == COK_EGA_OK) {
            c->out.p[at] = (uint8_t)codes;
            c->out.p[at + 1] = (uint8_t)(codes >> 8);
            c->out.p[at + 2] = (uint8_t)data;
            c->out.p[at + 3] = (uint8_t)(data >> 8);
            for (unsigned p = 0; p < 4; ++p) copy(c, plane[p], data);
        }
    }
    for (unsigned p = 0; p < 4; ++p) free(plane[p]);
}

/* The palette's colours (0217 and 02c1): type u16 (bit 0: count colours from
 * first, else all 256; bit 1: 4 * cycles bytes of cycles between; bit 2
 * clear: the 16 standard colours, as TOPVIEW's), first, count, cycles. The
 * nibbles are the table's entries, the high one first; the 48 bytes at 8 go
 * to the output. */
static void palette(cok_ega_conv *c, const uint8_t *r, size_t size)
{
    unsigned type = u16(r), first = u16(r + 2), count = u16(r + 4), cycles = r[6];
    uint8_t rgb[48];
    /* 0..15 are themselves at each palette, then its nibbles set the rest. */
    for (unsigned i = 0; i < 16; ++i) c->table[i] = (uint8_t)i;
    if ((type & 4) == 0) {
        for (unsigned i = 0; i < 16; ++i) {
            uint8_t bright = (i & 8) ? 0x55 : 0;
            rgb[3 * i] = (uint8_t)((i & 4 ? 0xaa : 0) + bright);
            rgb[3 * i + 1] = (uint8_t)((i & 2 ? 0xaa : 0) + bright);
            rgb[3 * i + 2] = (uint8_t)((i & 1 ? 0xaa : 0) + bright);
        }
        rgb[3 * 6 + 1] = 0x55; /* brown is aa 55 00 */
    } else {
        size_t colours = (type & 1) ? count : 256;
        if ((type & 1) == 0) {
            first = 0;
            count = 256;
        }
        size_t at = 8 + 3 * colours + ((type & 2) ? 4 * (size_t)cycles : 0);
        if (first + count > 256 || size < at + (count + 1) / 2 || size < 56) {
            fail(c, COK_EGA_INVALID);
            return;
        }
        for (unsigned i = 0; i < count; ++i) {
            uint8_t b = r[at + i / 2];
            c->table[first + i] = (i & 1) ? (uint8_t)(b & 0xf) : (uint8_t)(b >> 4);
        }
        memcpy(rgb, r + 8, sizeof rgb);
    }
    copy(c, rgb, sizeof rgb);
}

/* A picture record (0899:14f8, 1165): by its format (jump table 1228). */
static void record(cok_ega_conv *c, const uint8_t *r, size_t size)
{
    if (size < 8) {
        fail(c, COK_EGA_INVALID);
        return;
    }
    uint8_t f = r[7];
    if (f < 0x10 || f == 0x19 || f >= 0xb0) {
        copy(c, r, size);
        return;
    }
    uint8_t format;
    switch (f) {
    case 0x10: format = 0x00; break;
    case 0x11:
    case 0x15: format = 0x01; break;
    case 0x12: format = 0xd2; break;
    case 0x17: format = 0x03; break;
    case 0x18: format = 0x08; break;
    default:
        fail(c, COK_EGA_INVALID);
        return;
    }
    size_t width = r[6] / 2;
    if (f != 0x18 && ((r[6] & 1) || width > COK_EGA_MAX_WIDTH)) {
        fail(c, COK_EGA_INVALID);
        return;
    }
    size_t start = c->out.n, height = u16(r);
    uint8_t *h = reserve(c, &c->out, 8);
    if (h == NULL) return;
    memcpy(h, r, 8);
    h[7] = format;
    if (f == 0x18) {
        h[0] = 0; /* the type, 0 in EGA */
        h[1] = 0;
        palette(c, r, size);
        return;
    }
    size_t data = size - 8;
    if (f == 0x12) {
        packed(c, r + 8, data, height, width);
    } else if (f == 0x17) {
        runs(c, r + 8, data, height, width);
    } else {
        raw(c, r + 8, data, f, height * width);
    }
    if (c->status != COK_EGA_OK) return;
    c->out.p[start + 6] = (uint8_t)width;
    if ((c->out.n - start) & 1) put(c, 0);
    if (f == 0x12)
        for (unsigned i = 0; i < 8; ++i) put(c, 0); /* the original's 8 bytes: nothing reads them */
}

static void put_u32_at(cok_ega_conv *c, size_t at, size_t v)
{
    for (unsigned i = 0; i < 4; ++i) c->out.p[at + i] = (uint8_t)(v >> (8 * i));
}

/* A library (0ba4): its records in order, the offsets rewritten, the
 * library's own type deciding each one (HLIB: a nested library; TILE: a
 * picture; other: copied). Its offsets are from its own start. */
static void library(cok_ega_conv *c, const uint8_t *b, size_t size, unsigned depth)
{
    if (c->status != COK_EGA_OK) return;
    if (size < 16 || memcmp(b, "HLIB", 4) != 0 || depth > 4) {
        fail(c, COK_EGA_INVALID);
        return;
    }
    size_t count = u16(b + 8), head = 16 + 4 * (count + 1);
    if (size < head) {
        fail(c, COK_EGA_INVALID);
        return;
    }
    size_t base = c->out.n;
    copy(c, b, head);
    if (c->status != COK_EGA_OK) return;
    /* Byte 11 is the flags' high byte: an id map, which record 0 is. */
    bool id_map = b[11] != 0;
    bool nested = memcmp(b + 12, "HLIB", 4) == 0;
    bool tile = memcmp(b + 12, "TILE", 4) == 0;
    for (size_t i = 0; i < count; ++i) {
        size_t a = u32(b + 16 + 4 * i), z = u32(b + 20 + 4 * i);
        if (a < head || z < a || z > size) {
            fail(c, COK_EGA_INVALID);
            return;
        }
        put_u32_at(c, base + 16 + 4 * i, c->out.n - base);
        const uint8_t *record_bytes = b + a;
        size_t n = z - a;
        if (i == 0 && id_map)
            copy(c, record_bytes, n);
        else if (nested)
            library(c, record_bytes, n, depth + 1);
        else if (tile)
            record(c, record_bytes, n);
        else
            copy(c, record_bytes, n);
        if (c->status != COK_EGA_OK) return;
    }
    put_u32_at(c, base + 16 + 4 * count, c->out.n - base);
    put_u32_at(c, base + 4, c->out.n - base);
}

cok_ega_status cok_ega_convert(const uint8_t *library_bytes, size_t size, uint8_t **out,
                               size_t *out_size)
{
    *out = NULL;
    *out_size = 0;
    cok_ega_conv c = {0};
    /* The colours: all 0 but 0..15 (the original starts with all 0 until its
     * first palette; that is only the first file's first records). 0x56 is 6
     * as the original keeps it from the file before: only CPIC.TLB's colour
     * 0x56 (288 pixels) and CBODY.TLB's 0x92 (4 pixels) can be seen to use
     * it, and with 0x56 at 6 and the rest 0, a file converted alone gives
     * what the original gives over all the files in name order. */
    for (unsigned i = 0; i < 16; ++i) c.table[i] = (uint8_t)i;
    c.table[0x56] = 6;
    c.out.cap = size + 64;
    c.out.p = malloc(c.out.cap);
    if (c.out.p == NULL) return COK_EGA_MEMORY;
    library(&c, library_bytes, size, 0);
    if (c.status != COK_EGA_OK) {
        free(c.out.p);
        return c.status;
    }
    *out = c.out.p;
    *out_size = c.out.n;
    return COK_EGA_OK;
}
