#include "vga.h"

#include <stdlib.h>
#include <string.h>

static uint16_t u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

/* The EGA display's picture formats, and the Tandy's (format & 0xf0 == 0xb0; 0xd2 is EGA's). */
static bool ega_format(uint8_t f)
{
    return f == COK_VGA_EGA_RAW || f == COK_VGA_EGA_MASKED || f == COK_VGA_EGA_PACKED ||
           f == COK_VGA_EGA_RUNS;
}

static bool tandy_format(uint8_t f)
{
    return f == COK_VGA_TANDY_RAW || f == COK_VGA_TANDY_MASKED || f == COK_VGA_TANDY_PACKED ||
           f == COK_VGA_TANDY_RUNS;
}

static bool sixteen_format(uint8_t f) { return ega_format(f) || tandy_format(f); }

static bool is_composed(uint8_t f) { return f == COK_VGA_COMPOSED || f == COK_VGA_TANDY_COMPOSED; }

bool cok_vga_is_picture(const uint8_t *record, size_t size)
{
    if (size < COK_VGA_HEADER) return false;
    uint8_t f = record[7];
    return f == COK_VGA_RAW || f == COK_VGA_MASKED || f == COK_VGA_PACKED ||
           f == COK_VGA_CLEAR || f == COK_VGA_RUNS || is_composed(f) || sixteen_format(f);
}

bool cok_vga_is_palette(const uint8_t *record, size_t size)
{
    /* The game tests format & 0xf == 8 (2796:0565): 0x18, and 0x08 and 0xb8. */
    return size >= COK_VGA_HEADER && (record[7] & 0xfu) == (COK_VGA_PALETTE & 0xfu);
}

/* The pixels a unit of a picture's width byte (record[6]) holds: 8 for EGA's
 * formats, 2 for the Tandy's, 1 for 0xb9 (0x19's byte times 4), 4 for VGA's and 0x19. */
static size_t pixels_a_unit(uint8_t f)
{
    if (ega_format(f)) return 8;
    if (tandy_format(f)) return 2;
    if (f == COK_VGA_TANDY_COMPOSED) return 1;
    return 4;
}

/* The colours a palette sets when its type's bit 0 is clear (2796:059e-05b7):
 * 256 for VGA's 0x18, 16 for the 16-colour displays' 0x08 and 0xb8. */
static unsigned palette_colours(uint8_t f) { return f == COK_VGA_PALETTE ? COK_VGA_COLOURS : 16; }

void cok_vga_free(cok_vga_image *image)
{
    free(image->pixels);
    free(image->mask);
    *image = (cok_vga_image){0};
}

/* Reverse each row of w bytes in a rows-row array (the mirror of a plane-row). */
static void flip(uint8_t *a, size_t w, size_t rows)
{
    for (size_t j = 0; j < rows; ++j)
        for (size_t i = 0, k = w; i < k / 2; ++i) {
            uint8_t t = a[j * w + i];
            a[j * w + i] = a[j * w + (w - 1 - i)];
            a[j * w + (w - 1 - i)] = t;
        }
}

/* Swap the two pixels of each byte pair in each row of w bytes (x and x + 1 for x = 0, 2, ...;
 * an odd row's last byte stays). */
static void swap_pairs(uint8_t *a, size_t w, size_t rows)
{
    for (size_t j = 0; j < rows; ++j)
        for (size_t x = 0; x + 1 < w; x += 2) {
            uint8_t t = a[j * w + x];
            a[j * w + x] = a[j * w + x + 1];
            a[j * w + x + 1] = t;
        }
}

bool cok_vga_mirror(cok_vga_image *image, bool pairs)
{
    uint8_t f = image->format & 0xf;
    if (f != 0 && f != 1 && f != 5) return false;
    size_t w = image->width, rows = image->height;
    flip(image->pixels, w, rows);
    if (image->mask != NULL) flip(image->mask, w, rows);
    if (pairs) {
        swap_pairs(image->pixels, w, rows);
        if (image->mask != NULL) swap_pairs(image->mask, w, rows);
    }
    return true;
}

/* Pixel (c, j) of a picture stored plane by plane: plane c % 4's rows in
 * turn, a quarter row each. */
static size_t planar(size_t c, size_t j, size_t width, size_t height)
{
    size_t w4 = width / 4;
    return (c % 4) * w4 * height + j * w4 + c / 4;
}

/* PackBits (dqk 10d7:0a1c): a byte n below 0x80 copies n + 1 bytes, 0x80
 * does nothing, others repeat the next 257 - n times. Returns the bytes
 * written (need at most). */
static size_t unpack(const uint8_t *src, size_t size, uint8_t *out, size_t need)
{
    size_t i = 0, o = 0;
    while (o < need && i < size) {
        uint8_t n = src[i++];
        if (n == 0x80) continue; /* a no-op (dqk 10d7:0a1c) */
        if (n < 0x80) {
            for (size_t k = 0; k <= n && o < need && i < size; ++k) out[o++] = src[i++];
        } else {
            if (i >= size) break;
            uint8_t v = src[i++];
            for (size_t k = 0; k < 257u - n && o < need; ++k) out[o++] = v;
        }
    }
    return o;
}

static cok_vga_status decode(const uint8_t *record, size_t size, const hlib_library *library,
                             cok_vga_image *image, unsigned depth);

/* A colour of a row of a 16-colour picture, the pixel c (docs/games.md, "The art for EGA"):
 * Tandy: the nibble of row[c / 2], the high one for an even c; EGA: bit p is bit 7 - c % 8
 * of row[p * stride + c / 8], over the four planes. */
static uint8_t colour16(const uint8_t *row, size_t stride, size_t c, bool tandy)
{
    if (tandy) return c % 2 == 0 ? (uint8_t)(row[c / 2] >> 4) : (uint8_t)(row[c / 2] & 0xfu);
    unsigned v = 0;
    for (unsigned p = 0; p < 4; ++p)
        v |= ((unsigned)row[p * stride + c / 8] >> (7 - c % 8) & 1u) << p;
    return (uint8_t)v;
}

/* Pixel c's bit of a mask row: Tandy's nibble's bit 0; EGA's bit 7 - c % 8 of mask[c / 8]. */
static uint8_t bit16(const uint8_t *mask, size_t c, bool tandy)
{
    if (tandy) return (uint8_t)((c % 2 == 0 ? mask[c / 2] >> 4 : mask[c / 2]) & 1u);
    return (uint8_t)((unsigned)mask[c / 8] >> (7 - c % 8) & 1u);
}

/* Where pictures are placed: the screen's pixels, or a picture's being
 * composed, with where it is still transparent (mask non-zero). */
typedef struct {
    uint8_t *pixels, *mask;
    int width, height;
    int column; /* the pixels of a byte the drawing goes down to: 4, 8 or 2 */
} surface;

static bool draw_bytes(const surface *to, const hlib_library *library, const uint8_t *record,
                       size_t size, int row, int col, const cok_vga_clip *clip,
                       const uint8_t *remap, unsigned depth);

/* Format 0x19 as a picture of its own: drawn as on the screen (draw_bytes)
 * with the record at the picture's corner (its hotspot the place given);
 * what no entry draws stays transparent. */
static cok_vga_status composed(const uint8_t *record, size_t size, const hlib_library *library,
                               cok_vga_image *image, unsigned depth)
{
    if (library == NULL) return COK_VGA_INVALID;
    memset(image->pixels, 0, (size_t)image->width * image->height);
    memset(image->mask, 1, (size_t)image->width * image->height);
    const surface canvas = {image->pixels, image->mask, image->width, image->height, 4};
    return draw_bytes(&canvas, library, record, size, (int16_t)u16(record + 2),
                      (int16_t)u16(record + 4), NULL, NULL, depth)
               ? COK_VGA_OK
               : COK_VGA_INVALID;
}

/* The 16-colour formats (EGA's and the Tandy's) of a picture w bytes wide, height rows
 * (docs/games.md, "The art for EGA"; the formats there, and the tests): body is what follows
 * the header. The planes are w * height bytes each (one for the Tandy), a row's pixels
 * 8 (EGA) or 2 (Tandy) a byte. image's width, height, format and pixels (and mask, where
 * the format has one) are set. */
static cok_vga_status decode16(const uint8_t *body, size_t size, size_t height, size_t w,
                               cok_vga_image *image)
{
    uint8_t format = image->format;
    bool tandy = tandy_format(format);
    unsigned kind = format & 0xfu;
    size_t planes = tandy ? 1 : 4, per = tandy ? 2 : 8, width = image->width, n = height * w;
    if (kind == 0 || kind == 1) {
        /* Raw: each plane's rows (Tandy: the rows). Masked: a mask of n bytes first, bit 1
         * transparent; the pixels' data after it, the screen's kept under the mask. */
        if (size < n * (planes + kind)) return COK_VGA_INVALID;
        const uint8_t *pixels = body + (kind == 1 ? n : 0);
        for (size_t j = 0; j < height; ++j)
            for (size_t c = 0; c < width; ++c) {
                size_t at = j * width + c;
                uint8_t hidden = kind == 1 ? bit16(body + j * w, c, tandy) : 0;
                if (kind == 1) image->mask[at] = hidden;
                /* A pixel under the mask is 0: the data there is what the original XORs
                 * on the screen, and it is 0 in all 1,179 shipped ones. */
                image->pixels[at] = hidden ? 0 : colour16(pixels + j * w, n, c, tandy);
            }
        return COK_VGA_OK;
    }
    if (kind == 2) {
        /* PackBits, each row packed alone: its planes' w bytes each, then the next. */
        size_t need = n * planes;
        uint8_t *rows = malloc(need == 0 ? 1 : need);
        if (rows == NULL) return COK_VGA_MEMORY;
        cok_vga_status status = unpack(body, size, rows, need) < need ? COK_VGA_INVALID
                                                                      : COK_VGA_OK;
        for (size_t j = 0; status == COK_VGA_OK && j < height; ++j)
            for (size_t c = 0; c < width; ++c)
                image->pixels[j * width + c] = colour16(rows + j * w * planes, w, c, tandy);
        free(rows);
        return status;
    }
    /* Masked runs: R bytes of codes, D bytes of data a plane, then the data. The codes run
     * a row at a time, the data's position on over the rows (docs/games.md). */
    if (size < 4) return COK_VGA_INVALID;
    size_t runs = u16(body), data_size = u16(body + 2);
    if (size - 4 < runs + data_size * planes) return COK_VGA_INVALID;
    const uint8_t *codes = body + 4, *data = codes + runs;
    memset(image->pixels, 0, width * height);
    memset(image->mask, 1, width * height);
    size_t at = 0, i = 0;
    for (size_t j = 0; j < height; ++j) {
        size_t x = 0;
        for (;;) {
            if (i >= runs) return COK_VGA_INVALID;
            uint8_t code = codes[i++];
            if (code == 0) break;
            size_t k = code & 0x3fu, op = code >> 6;
            if (k > w - x) return COK_VGA_INVALID;
            if (op == 0) { /* a skip: transparent */
                x += k;
                continue;
            }
            /* op 1: k mask bytes follow (bit 1: opaque); op 2: one data byte of each plane,
             * repeated; op 3: k data bytes of each plane. */
            const uint8_t *mask = codes + i;
            if (op == 1) {
                if (runs - i < k) return COK_VGA_INVALID;
                i += k;
            }
            size_t need = op == 2 ? 1 : k;
            if (need > data_size - at) return COK_VGA_INVALID;
            for (size_t q = 0; q < k * per; ++q) {
                if (op == 1 && bit16(mask, q, tandy) == 0) continue;
                size_t p = j * width + x * per + q;
                image->pixels[p] = colour16(data + at, data_size, op == 2 ? q % per : q, tandy);
                image->mask[p] = 0;
            }
            at += need;
            x += k;
        }
    }
    return COK_VGA_OK;
}

static cok_vga_status decode(const uint8_t *record, size_t size, const hlib_library *library,
                             cok_vga_image *image, unsigned depth)
{
    *image = (cok_vga_image){0};
    if (!cok_vga_is_picture(record, size)) return COK_VGA_INVALID;
    size_t height = u16(record), w = record[6];
    uint8_t format = record[7];
    size_t width = w * pixels_a_unit(format);
    const uint8_t *body = record + COK_VGA_HEADER;
    size_t body_size = size - COK_VGA_HEADER, n = width * height;
    image->width = (uint16_t)width;
    image->height = (uint16_t)height;
    image->x = (int16_t)u16(record + 2);
    image->y = (int16_t)u16(record + 4);
    image->format = format;
    image->pixels = malloc(n == 0 ? 1 : n);
    /* A mask exists where the low 4 bits are neither 0 nor 2 (raw and packed). */
    bool masked = (format & 0xfu) != 0 && (format & 0xfu) != 2;
    if (masked) image->mask = calloc(n == 0 ? 1 : n, 1);
    if (image->pixels == NULL || (masked && image->mask == NULL)) {
        cok_vga_free(image);
        return COK_VGA_MEMORY;
    }
    cok_vga_status status = COK_VGA_OK;
    if (sixteen_format(format)) {
        status = decode16(body, body_size, height, w, image);
    } else if (is_composed(format)) {
        status = composed(record, size, library, image, depth);
    } else switch (format) {
    case COK_VGA_RAW:
    case COK_VGA_CLEAR:
        if (body_size < n) {
            status = COK_VGA_INVALID;
            break;
        }
        for (size_t j = 0; j < height; ++j)
            for (size_t c = 0; c < width; ++c) {
                uint8_t v = body[planar(c, j, width, height)];
                image->pixels[j * width + c] = v;
                if (format == COK_VGA_CLEAR) image->mask[j * width + c] = v == 0xff;
            }
        break;
    case COK_VGA_MASKED:
        if (body_size / 2 < n) {
            status = COK_VGA_INVALID;
            break;
        }
        for (size_t j = 0; j < height; ++j)
            for (size_t c = 0; c < width; ++c) {
                size_t at = planar(c, j, width, height);
                image->pixels[j * width + c] = body[n + at];
                image->mask[j * width + c] = body[at];
            }
        image->and_xor = true;
        break;
    case COK_VGA_PACKED: {
        uint8_t *rows = malloc(n == 0 ? 1 : n);
        if (rows == NULL) {
            status = COK_VGA_MEMORY;
            break;
        }
        if (unpack(body, body_size, rows, n) < n) status = COK_VGA_INVALID;
        /* Row j holds its four plane-rows in turn. */
        size_t w4 = width / 4;
        for (size_t j = 0; j < height && status == COK_VGA_OK; ++j)
            for (size_t c = 0; c < width; ++c)
                image->pixels[j * width + c] = rows[j * width + (c % 4) * w4 + c / 4];
        free(rows);
        break;
    }
    case COK_VGA_RUNS: {
        size_t w4 = width / 4, i = 0;
        memset(image->mask, 1, n);
        memset(image->pixels, 0, n);
        for (size_t row = 0; row < 4 * height && status == COK_VGA_OK; ++row) {
            size_t plane = row / height, j = row % height, at = 0;
            for (;;) {
                if (i >= body_size) {
                    status = COK_VGA_INVALID;
                    break;
                }
                uint8_t c = body[i++];
                if (c == 0) break;
                if (c >= 0x80) {
                    at += 256u - c;
                    continue;
                }
                if (body_size - i < c) {
                    status = COK_VGA_INVALID;
                    break;
                }
                for (size_t k = 0; k < c; ++k, ++at) {
                    size_t x = at * 4 + plane;
                    if (at < w4) {
                        image->pixels[j * width + x] = body[i + k];
                        image->mask[j * width + x] = 0;
                    }
                }
                i += c;
            }
        }
        break;
    }
    }
    if (status != COK_VGA_OK) cok_vga_free(image);
    return status;
}

cok_vga_status cok_vga_decode(const uint8_t *record, size_t size, const hlib_library *library,
                              cok_vga_image *image)
{
    return decode(record, size, library, image, 0);
}

uint8_t cok_vga_shown(uint8_t dac)
{
    dac &= 0x3f;
    return (uint8_t)(dac << 2 | dac >> 4);
}

void cok_vga_set(cok_vga_palette *palette, size_t i, uint8_t r, uint8_t g, uint8_t b)
{
    uint8_t v[3] = {r, g, b};
    for (size_t k = 0; k < 3; ++k) {
        palette->dac[i][k] = (uint8_t)(v[k] & 0x3f);
        palette->pending[i][k] = palette->dac[i][k];
        palette->rgb[i][k] = cok_vga_shown(v[k]);
    }
}

/* Live colour i as the DAC holds it, and as it shows. */
static void live(cok_vga_palette *palette, size_t i, const uint8_t dac[3])
{
    for (size_t k = 0; k < 3; ++k) {
        palette->dac[i][k] = dac[k];
        palette->rgb[i][k] = cok_vga_shown(dac[k]);
    }
}

/* Whether slot s's colours meet first to first + count. */
static bool overlaps(const cok_vga_cycle *s, unsigned first, unsigned count)
{
    return s->used && s->first < first + count && first < (unsigned)s->first + s->count;
}

bool cok_vga_set_colours(cok_vga_palette *palette, unsigned first, unsigned count,
                         const uint8_t *rgb, const uint8_t *cycles, unsigned cycle_count,
                         uint32_t now, const cok_random *random)
{
    if (first >= COK_VGA_COLOURS) return true;
    if (count > COK_VGA_COLOURS - first) count = COK_VGA_COLOURS - first;
    /* 00b1:014f-01e0: the cycles over the range against the given. */
    bool changed = false;
    unsigned given = 0;
    for (size_t s = 0; s < COK_VGA_CYCLES && !changed; ++s) {
        const cok_vga_cycle *c = &palette->cycles[s];
        if (!overlaps(c, first, count)) continue;
        if (given < cycle_count) {
            const uint8_t *n = cycles + 4 * given;
            if (c->flags != n[0] && c->rate != n[1] && c->first != n[2] && c->count != n[3])
                changed = true;
        }
        ++given;
    }
    if (given != cycle_count) changed = true;
    for (unsigned i = 0; i < count; ++i) {
        uint8_t v[3] = {0, 0, 0};
        if (rgb != NULL)
            for (size_t k = 0; k < 3; ++k) v[k] = (uint8_t)(rgb[3 * i + k] >> 2);
        if (memcmp(palette->pending[first + i], v, 3) != 0) {
            changed = true;
            palette->dirty[first + i] = true;
            memcpy(palette->pending[first + i], v, 3);
        }
    }
    bool room = true;
    if (changed) {
        for (size_t s = 0; s < COK_VGA_CYCLES; ++s) {
            cok_vga_cycle *c = &palette->cycles[s];
            if (!overlaps(c, first, count)) continue;
            for (unsigned i = c->first; i < (unsigned)c->first + c->count && i < COK_VGA_COLOURS;
                 ++i)
                palette->dirty[i] = true;
            c->used = false;
        }
        /* 03d0-0416: each in the next free slot, the search going on. */
        size_t s = 0;
        for (unsigned j = 0; j < cycle_count; ++j) {
            while (s < COK_VGA_CYCLES && palette->cycles[s].used) ++s;
            if (s == COK_VGA_CYCLES) {
                room = false;
                break;
            }
            const uint8_t *n = cycles + 4 * j;
            unsigned r = random != NULL ? random->next(random->context, 8) : 0;
            palette->cycles[s] = (cok_vga_cycle){
                .used = true,
                .time = (uint32_t)(now + r + n[1] - 3),
                .flags = n[0],
                .rate = n[1],
                .first = n[2],
                .count = n[3],
            };
        }
    }
    /* 261b:0455: the dirty colours to the live ones. */
    for (size_t i = 0; i < COK_VGA_COLOURS; ++i)
        if (palette->dirty[i]) {
            live(palette, i, palette->pending[i]);
            palette->dirty[i] = false;
        }
    return room;
}

bool cok_vga_apply_palette(cok_vga_palette *palette, const uint8_t *record, size_t size,
                           unsigned shift, uint32_t now, const cok_random *random)
{
    if (!cok_vga_is_palette(record, size)) return false;
    unsigned type = u16(record), first = u16(record + 2), count = u16(record + 4);
    if (!(type & 1)) first = 0, count = palette_colours(record[7]); /* 2796:0536 */
    unsigned cycle_count = type & 2 ? record[6] : 0;
    if (first + count > COK_VGA_COLOURS ||
        (size - COK_VGA_HEADER) < 3u * count + 4u * cycle_count)
        return false;
    uint8_t cycles[4 * 255];
    memcpy(cycles, record + COK_VGA_HEADER + 3 * count, 4u * cycle_count);
    for (unsigned j = 0; j < cycle_count; ++j) cycles[4 * j + 2] = (uint8_t)(cycles[4 * j + 2] + shift);
    return cok_vga_set_colours(palette, first + shift, count, record + COK_VGA_HEADER, cycles,
                               cycle_count, now, random);
}

bool cok_vga_cycle_colours(cok_vga_palette *palette, uint32_t now)
{
    bool changed = false;
    for (size_t s = 0; s < COK_VGA_CYCLES; ++s) {
        cok_vga_cycle *c = &palette->cycles[s];
        if (!c->used || (int32_t)c->time > (int32_t)now || c->count == 0 || c->rate == 0) continue;
        unsigned f = c->first, last = (unsigned)c->count - 1;
        if (f + last >= COK_VGA_COLOURS) continue;
        do {
            uint8_t t[3];
            if (c->flags & 1) {
                memcpy(t, palette->dac[f], 3);
                memmove(palette->dac[f], palette->dac[f + 1], 3 * last);
                memcpy(palette->dac[f + last], t, 3);
            } else {
                memcpy(t, palette->dac[f + last], 3);
                memmove(palette->dac[f + 1], palette->dac[f], 3 * last);
                memcpy(palette->dac[f], t, 3);
            }
            c->time += c->rate;
        } while ((int32_t)c->time <= (int32_t)now);
        for (unsigned i = f; i <= f + last; ++i) live(palette, i, palette->dac[i]);
        changed = true;
    }
    return changed;
}

bool cok_vga_cycle_next(const cok_vga_palette *palette, uint32_t *time)
{
    bool any = false;
    for (size_t s = 0; s < COK_VGA_CYCLES; ++s) {
        const cok_vga_cycle *c = &palette->cycles[s];
        if (!c->used || c->rate == 0) continue;
        if (!any || (int32_t)c->time < (int32_t)*time) *time = c->time;
        any = true;
    }
    return any;
}

bool cok_vga_load_palette(cok_vga_palette *palette, const uint8_t *record, size_t size)
{
    if (!cok_vga_is_palette(record, size)) return false;
    size_t first = u16(record + 2), count = u16(record + 4);
    if (!(u16(record) & 1)) first = 0, count = palette_colours(record[7]); /* 2796:0536 */
    if (first + count > COK_VGA_COLOURS || (size - COK_VGA_HEADER) / 3 < count) return false;
    for (size_t i = 0; i < count; ++i) {
        const uint8_t *p = record + COK_VGA_HEADER + 3 * i;
        cok_vga_set(palette, first + i, p[0] >> 2, p[1] >> 2, p[2] >> 2);
    }
    return true;
}

void cok_vga_library_palette(cok_vga_palette *palette, const hlib_library *library)
{
    for (size_t i = 0; i < library->count; ++i) {
        const uint8_t *record;
        size_t size;
        if (hlib_record_at(library, i, &record, &size) == HLIB_OK &&
            !(i == 0 && (library->flags & HLIB_ID_MAP)) && strcmp(library->type, "TILE") == 0)
            cok_vga_load_palette(palette, record, size);
    }
}

const cok_vga_clip cok_vga_screen = {0, 0, COK_VGA_HEIGHT, COK_VGA_WIDTH};

/* A screen's byte column: its column, or 4 where it is 0 (VGA). */
static int column_of(const cok_picture *screen)
{
    return screen->column != 0 ? screen->column : 4;
}

static surface screen_of(cok_picture *screen)
{
    return (surface){screen->pixels, NULL, screen->units * 8, screen->height, column_of(screen)};
}

static void place(const surface *to, const cok_vga_image *image, int x, int y,
                  const cok_vga_clip *clip, const uint8_t *remap)
{
    cok_vga_clip c0 = clip != NULL ? *clip : cok_vga_screen;
    if (c0.bottom > to->height) c0.bottom = to->height;
    if (c0.right > to->width) c0.right = to->width;
    if (c0.top < 0) c0.top = 0;
    if (c0.left < 0) c0.left = 0;
    for (int j = 0; j < image->height; ++j) {
        int dy = y + j;
        if (dy < c0.top || dy >= c0.bottom) continue;
        for (int c = 0; c < image->width; ++c) {
            int dx = x + c;
            size_t from = (size_t)j * image->width + (size_t)c;
            if (dx < c0.left || dx >= c0.right) continue;
            uint8_t v = image->pixels[from];
            if (remap != NULL) v = remap[v];
            size_t at = (size_t)dy * (size_t)to->width + (size_t)dx;
            if (image->and_xor) {
                to->pixels[at] = (uint8_t)((to->pixels[at] & image->mask[from]) ^ v);
                if (to->mask != NULL && image->mask[from] != 0xff) to->mask[at] = 0;
            } else if (image->mask == NULL || !image->mask[from]) {
                to->pixels[at] = v;
                if (to->mask != NULL) to->mask[at] = 0;
            }
        }
    }
}

void cok_vga_draw(cok_picture *screen, const cok_vga_image *image, int x, int y,
                  const cok_vga_clip *clip, const uint8_t *remap)
{
    if (!screen->vga) return;
    const surface to = screen_of(screen);
    place(&to, image, x, y, clip, remap);
}

/* x taken down to a multiple of c, the byte's column (VGA's unchained byte is
 * 4 pixels; 8 on EGA, 2 on the Tandy): a floor, for negative x too. */
static int snap(int x, int c)
{
    return x & ~(c - 1);
}

static bool draw_bytes(const surface *to, const hlib_library *library, const uint8_t *record,
                       size_t size, int row, int col, const cok_vga_clip *clip,
                       const uint8_t *remap, unsigned depth)
{
    if (depth > 4 || !cok_vga_is_picture(record, size)) return false;
    row -= (int16_t)u16(record + 2);
    col -= (int16_t)u16(record + 4);
    if (is_composed(record[7])) {
        /* 269b:0aec: each entry a record of the library where it says from
         * this one's place, the count re-read from each. */
        size_t n = 1;
        for (size_t i = 0, k = COK_VGA_HEADER; i < n && k + 6 <= size; ++i, k += 6) {
            const uint8_t *part;
            size_t part_size;
            n = record[k + 1];
            if (hlib_record(library, record[k], &part, &part_size) != HLIB_OK ||
                !draw_bytes(to, library, part, part_size, row + (int16_t)u16(record + k + 2),
                            col + (int16_t)u16(record + k + 4), clip, remap, depth + 1))
                return false;
        }
        return true;
    }
    cok_vga_image image;
    if (decode(record, size, library, &image, depth + 1) != COK_VGA_OK) return false;
    /* 269b:0901-0971: from left of the clip, (left - x) / 4 byte columns are left out and the
     * rest starts at the clip's edge: x goes up to its column there, not down. */
    int left = clip != NULL && clip->left > 0 ? clip->left : 0;
    int x = col < left ? left - ((left - col) & ~(to->column - 1)) : snap(col, to->column);
    place(to, &image, x, row, clip, remap);
    cok_vga_free(&image);
    return true;
}

bool cok_vga_draw_record(cok_picture *screen, const hlib_library *library, unsigned id,
                         int row, int col, const cok_vga_clip *clip, const uint8_t *remap)
{
    const uint8_t *record;
    size_t size;
    if (!screen->vga || hlib_record(library, id, &record, &size) != HLIB_OK) return false;
    const surface to = screen_of(screen);
    return draw_bytes(&to, library, record, size, row, col, clip, remap, 0);
}

void cok_vga_glyph(cok_picture *screen, const uint8_t *font, int row, int col, char ch,
                   uint8_t fg, uint8_t bg)
{
    if (!screen->vga || row < 0 || col < 0 || row + 8 > COK_VGA_HEIGHT ||
        col + 8 > COK_VGA_WIDTH)
        return;
    static const uint8_t rows[8] = {0, 1, 3, 4, 6, 8, 9, 10};
    unsigned c = (unsigned char)ch & 0x7fu;
    const uint8_t *glyph = font + (c < 0x20 ? 0 : (c - 0x20) * 12u);
    int x = snap(col, column_of(screen));
    int sw = screen->units * 8;
    for (int j = 0; j < 8; ++j)
        for (int i = 0; i < 8; ++i)
            screen->pixels[(size_t)(row + j) * (size_t)sw + (size_t)(x + i)] =
                glyph[rows[j]] & (0x80 >> i) ? fg : bg;
}

void cok_vga_fill(cok_picture *screen, int x, int y, int width, int height, uint8_t colour)
{
    if (!screen->vga) return;
    int sw = screen->units * 8, sh = screen->height;
    for (int dy = y < 0 ? 0 : y; dy < y + height && dy < sh; ++dy)
        for (int dx = x < 0 ? 0 : x; dx < x + width && dx < sw; ++dx)
            screen->pixels[(size_t)dy * (size_t)sw + (size_t)dx] = colour;
}

size_t cok_vga_unpack(const uint8_t *src, size_t size, uint8_t *out, size_t need)
{
    return unpack(src, size, out, need);
}
