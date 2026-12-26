/* The Sound Blaster's effects (src/ailfx.c): SFXDQ.VOC's opening, the
 * 13 effects' samples and the writes of each play, the ADPCM decoder on a
 * made-up block, the time and the end, the DAC's level, rendering split
 * anyhow, and the silence of a game with no effects. The writes are the
 * original's, measured in its driver's 8086 run; the samples those of a
 * decode that agrees with DOSBox-X's sound (docs/sound.md, "The Dark
 * Queen's effects"): a test that disagrees means the code is wrong. */

#include "sound.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static const char *sfx_path = "DQKAssets/DISK1/SFXDQ.VOC";

static cok_sound s;
static int16_t rendered[96000], again[96000];

typedef struct {
    uint64_t at; /* crystal clocks */
    uint16_t port;
    uint8_t value;
} write_t;

/* The writes traced: an FNV-1a digest of port low, port high, value, the
 * count, and the first 64 writes. */
typedef struct {
    uint32_t digest;
    unsigned writes;
    write_t list[64];
} trace;

static void feed(trace *t, uint8_t b)
{
    t->digest = (t->digest ^ b) * 0x01000193u;
}

static void traced(void *context, uint16_t port, uint8_t value)
{
    trace *t = context;
    feed(t, (uint8_t)port);
    feed(t, (uint8_t)(port >> 8));
    feed(t, value);
    if (t->writes < sizeof t->list / sizeof *t->list) {
        t->list[t->writes].at = s.now;
        t->list[t->writes].port = port;
        t->list[t->writes].value = value;
    }
    ++t->writes;
}

static void trace_reset(trace *t)
{
    t->digest = 0x811c9dc5u;
    t->writes = 0;
}

/* A fresh sound on the speaker (silent until an effect: its own output is
 * the DAC's alone), traced into t. */
static void setup(trace *t)
{
    cok_sound_init(&s, COK_SOUND_SPEAKER);
    s.trace = traced;
    s.trace_context = t;
    trace_reset(t);
}

static uint8_t *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) return NULL;
    uint8_t *data = NULL;
    size_t used = 0, cap = 0;
    for (;;) {
        if (used == cap) {
            size_t more = cap == 0 ? 65536 : cap;
            uint8_t *grown = realloc(data, cap + more);
            CHECK(grown != NULL);
            data = grown;
            cap += more;
        }
        size_t got = fread(data + used, 1, cap - used, f);
        used += got;
        if (got == 0) break;
    }
    fclose(f);
    *size = used;
    return data;
}

static uint32_t fnv_bytes(const uint8_t *p, size_t n)
{
    uint32_t h = 0x811c9dc5u;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x01000193u;
    return h;
}

/* The file's values: the samples' digest of the decode, and the original's
 * writes of one play. */
static const struct {
    uint8_t constant;
    uint32_t size, count;
    uint8_t last;
    uint32_t samples, writes;
} table[COK_AILFX_EFFECTS] = {
    {0x79, 4368, 8734, 135, 0xa07589c2u, 0xa4d3139cu},
    {0x79, 2439, 4876, 127, 0x0e213f8du, 0x80564f97u},
    {0x79, 4600, 9198, 128, 0xfe269dadu, 0xf27475f7u},
    {0xa6, 3392, 6782, 124, 0x932ec819u, 0x62f44a74u},
    {0x79, 3720, 7438, 128, 0x1e7e325fu, 0xc41bb565u},
    {0x79, 1040, 2078, 128, 0x909c0e51u, 0x163e112bu},
    {0xa6, 2872, 5742, 153, 0x44dd408bu, 0xc50cb974u},
    {0x79, 1036, 2070, 128, 0xf8e174bau, 0x9161b0f3u},
    {0x79, 161, 320, 134, 0xb60ed8f9u, 0xc79946edu},
    {0x4c, 5912, 11822, 135, 0x6db1613du, 0x3548a4efu},
    {0x79, 230, 458, 125, 0x4db2edceu, 0x9e64ba72u},
    {0x79, 474, 946, 129, 0xb83b2218u, 0xf459d8b6u},
    {0x79, 482, 962, 127, 0x87b76bcbu, 0xcb6424feu},
};

/* The start-up's 31 writes (open) and the shut-down's (close). */
static const uint32_t open_digest = 0xa539f280u;

/* test_ailfx_open: the file opens with its 31 writes; each rule of the
 * opening, broken on a copy, refuses it with no write. */
static void refused(const char *what, const uint8_t *data, size_t size)
{
    trace t;
    setup(&t);
    if (cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, data, size)) {
        fprintf(stderr, "%s: the file opened\n", what);
        exit(1);
    }
    CHECK(s.ailfx.kind == COK_AILFX_NONE);
    CHECK(t.writes == 0);
}

static void test_ailfx_open(const uint8_t *file, size_t size)
{
    trace t;
    setup(&t);
    CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
    CHECK(s.ailfx.kind == COK_AILFX_BLASTER);
    CHECK(t.writes == 31);
    CHECK(t.digest == open_digest);

    /* The rules, each broken on a copy: the file's own bytes are these. */
    CHECK(file[0x1e] == 0 && file[0x20] == 1 && file[0x25] == 1);
    refused("size 25", file, 25);
    uint8_t *copy = malloc(size);
    CHECK(copy != NULL);
    memcpy(copy, file, size);
    copy[0] = 'X';
    refused("a wrong first letter", copy, size);
    memcpy(copy, file, size);
    copy[19] = 0;
    refused("no 0x1a after the name", copy, size);
    memcpy(copy, file, size);
    refused("cut at 30,000 bytes", file, 30000);
    copy[0x25] = 0;
    refused("block 1's pack byte 0", copy, size);
    memcpy(copy, file, size);
    copy[0x1e] = 13;
    refused("the first marker 13", copy, size);
    copy[0x1e] = 1;
    refused("the first marker 1, seen twice", copy, size);
    memcpy(copy, file, size);
    copy[0x20] = 3;
    refused("type 1 at 0x20 changed to 3", copy, size);
    free(copy);
    /* A marker repeated with all 13 still there: the first pair again, after
     * the first pair (4,380 bytes; the second pair starts at 4,406). Only
     * the "not seen before" rule refuses it. */
    CHECK(file[0x1a] == 4 && file[4406] == 4);
    size_t pair = 4406 - 0x1a;
    uint8_t *more = malloc(size + pair);
    CHECK(more != NULL);
    memcpy(more, file, 4406);
    memcpy(more + 4406, file + 0x1a, pair);
    memcpy(more + 4406 + pair, file + 4406, size - 4406);
    refused("the first pair repeated", more, size + pair);

    /* The file's end after 12 effects: one is missing (the last pair starts
     * where the walk finds it). */
    size_t p = 0x1a, last = 0;
    while (file[p] != 0) {
        if (file[p] == 4) last = p;
        p += 4 + ((size_t)file[p + 1] | (size_t)file[p + 2] << 8 | (size_t)file[p + 3] << 16);
    }
    memcpy(more, file, size);
    more[last] = 0;
    refused("effect 12 missing", more, size);
    /* The first marker's block taken away: a block 1 with no marker before it
     * (the header's offset now names it). */
    memcpy(more, file, size);
    more[20] = 0x20;
    refused("a block 1 with no marker", more, size);
    free(more);

    /* An effect too long for the samples: the first block 1 made 8,196 bytes
     * (8,193 after the reference: 16,386 samples) is refused, and 8,195
     * (16,384 samples) opens. */
    size_t next = 4406, room = size + 8192;
    for (size_t length = 8195; length <= 8196; ++length) {
        uint8_t *longer = calloc(1, room);
        CHECK(longer != NULL);
        memcpy(longer, file, 0x20 + 4 + 3);
        longer[0x21] = (uint8_t)length;
        longer[0x22] = (uint8_t)(length >> 8);
        longer[0x23] = 0;
        memcpy(longer + 0x24 + length, file + next, size - next);
        size_t whole = 0x24 + length + size - next;
        CHECK(whole <= room);
        if (length == 8196) {
            refused("8,193 bytes of samples", longer, whole);
        } else {
            setup(&t);
            CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, longer, whole));
            CHECK(cok_ailfx_play(&s, &s.ailfx, 0, 100));
            CHECK(s.ailfx.count == COK_AILFX_SAMPLES);
        }
        free(longer);
    }
}

/* test_ailfx_samples: the 13 effects after play, each with its samples and
 * the writes of its play (15). */
static void test_ailfx_samples(const uint8_t *file, size_t size)
{
    for (unsigned n = 0; n < COK_AILFX_EFFECTS; ++n) {
        trace t;
        setup(&t);
        CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
        trace_reset(&t);
        CHECK(cok_ailfx_play(&s, &s.ailfx, n, 100));
        const cok_ailfx *f = &s.ailfx;
        CHECK(f->effect[n].constant == table[n].constant);
        CHECK(f->effect[n].size == table[n].size);
        CHECK(f->count == table[n].count);
        CHECK(f->samples[f->count - 1] == table[n].last);
        CHECK(fnv_bytes(f->samples, f->count) == table[n].samples);
        CHECK(t.writes == 15);
        CHECK(t.digest == table[n].writes);
        if (n == 0) {
            static const uint8_t first[8] = {118, 123, 128, 133, 140, 143, 144, 143};
            CHECK(memcmp(f->samples, first, sizeof first) == 0);
        }
        if (n == 10) {
            static const uint8_t first[8] = {128, 127, 124, 117, 102, 108, 114, 120};
            CHECK(memcmp(f->samples, first, sizeof first) == 0);
        }
    }
}

/* test_ailfx_adpcm: a made-up block that reaches both clamps and every step,
 * then the same with room for 10 samples. */
static void test_ailfx_adpcm(void)
{
    static const uint8_t block[23] = {0x80, 0x77, 0x77, 0x77, 0x00, 0x00, 0xff, 0xff,
                                      0xff, 0xff, 0x88, 0x88, 0x71, 0x12, 0x23, 0x34,
                                      0x45, 0x56, 0x67, 0x9a, 0xbc, 0xde, 0xf0};
    static const uint8_t want[44] = {135, 150, 180, 240, 255, 255, 255, 255, 255, 255, 248,
                                     233, 203, 143, 83,  23,  0,   0,   0,   0,   0,   0,
                                     7,   10,  13,  18,  23,  30,  37,  46,  55,  66,  88,
                                     140, 192, 252, 240, 220, 192, 156, 112, 60,  0,   4};
    uint8_t out[64];
    memset(out, 0xaa, sizeof out);
    CHECK(cok_ailfx_adpcm(block, sizeof block, out, sizeof out) == 44);
    CHECK(memcmp(out, want, sizeof want) == 0);
    memset(out, 0xaa, sizeof out);
    CHECK(cok_ailfx_adpcm(block, sizeof block, out, 10) == 10);
    CHECK(memcmp(out, want, 10) == 0);
    CHECK(out[10] == 0xaa);
}

static void expect_write(const trace *t, unsigned i, uint16_t port, uint8_t value)
{
    CHECK(i < t->writes && i < sizeof t->list / sizeof *t->list);
    CHECK(t->list[i].port == port && t->list[i].value == value);
}

/* test_ailfx_time: effect 3's length, its end and the end's write; a play
 * refused for 13; a play in the middle of effect 9; the close. */
static void test_ailfx_time(const uint8_t *file, size_t size)
{
    trace t;
    setup(&t);
    CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
    trace_reset(&t);
    CHECK(cok_ailfx_play(&s, &s.ailfx, 3, 100));
    CHECK(cok_ailfx_left_ms(&s, &s.ailfx) == 611);
    CHECK(cok_ailfx_next(&s.ailfx) == 8739532u);
    /* 26,900 samples is short of the end, 26,950 past it. */
    cok_sound_render(&s, rendered, 26900);
    CHECK(cok_ailfx_playing(&s.ailfx));
    CHECK(t.writes == 15);
    cok_sound_render(&s, rendered, 50);
    CHECK(!cok_ailfx_playing(&s.ailfx));
    CHECK(t.writes == 16);
    expect_write(&t, 15, 0x22c, 0xd0);
    CHECK(cok_ailfx_left_ms(&s, &s.ailfx) == 0);

    CHECK(!cok_ailfx_play(&s, &s.ailfx, 13, 100));
    CHECK(t.writes == 16);

    /* A play in the middle of effect 9 cuts it: d0 first, then the 14. */
    trace_reset(&t);
    CHECK(cok_ailfx_play(&s, &s.ailfx, 9, 100));
    cok_sound_render(&s, rendered, 13000);
    CHECK(cok_ailfx_playing(&s.ailfx));
    trace_reset(&t);
    CHECK(cok_ailfx_play(&s, &s.ailfx, 0, 100));
    CHECK(t.writes == 15);
    expect_write(&t, 0, 0x22c, 0xd0);
    CHECK(cok_ailfx_left_ms(&s, &s.ailfx) == 1180);

    /* The close after an effect: d0, d3, d0, 226=01, 226=00. */
    trace_reset(&t);
    cok_ailfx_close(&s, &s.ailfx);
    CHECK(t.writes == 5);
    expect_write(&t, 0, 0x22c, 0xd0);
    expect_write(&t, 1, 0x22c, 0xd3);
    expect_write(&t, 2, 0x22c, 0xd0);
    expect_write(&t, 3, 0x226, 0x01);
    expect_write(&t, 4, 0x226, 0x00);
    CHECK(s.ailfx.kind == COK_AILFX_NONE);

    /* Opened again after that and never played: the last four only. */
    CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
    trace_reset(&t);
    cok_ailfx_close(&s, &s.ailfx);
    CHECK(t.writes == 4);
    expect_write(&t, 0, 0x22c, 0xd3);
    expect_write(&t, 1, 0x22c, 0xd0);
    expect_write(&t, 2, 0x226, 0x01);
    expect_write(&t, 3, 0x226, 0x00);
}

/* test_ailfx_order: the effect's end against a timer interrupt that writes
 * (Champions' speaker effect 3), 1 clock before it, at the same clock and 1
 * after: each write at its own time, the end first when they are equal. */
static void test_ailfx_order(const uint8_t *file, size_t size)
{
    for (int d = -1; d <= 1; ++d) {
        trace t;
        setup(&t);
        CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
        cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
        cok_sound_call_at(&s, COK_SOUND_COMMAND, 3);
        CHECK(cok_ailfx_play(&s, &s.ailfx, 8, 100));
        uint64_t end = s.ailfx.end, tick = end + (uint64_t)(int64_t)d;
        s.next_tick = tick;
        trace_reset(&t);
        while (s.now <= end + 1) cok_sound_render(&s, rendered, 1);
        CHECK(!cok_ailfx_playing(&s.ailfx));
        CHECK(t.writes >= 2 && t.writes <= sizeof t.list / sizeof *t.list);
        unsigned dsp = t.writes, timer = t.writes;
        for (unsigned i = t.writes; i-- > 0;) {
            if (t.list[i].port == 0x22c)
                dsp = i;
            else
                timer = i;
        }
        CHECK(dsp < t.writes && timer < t.writes);
        CHECK(t.list[dsp].value == 0xd0 && t.list[dsp].at == end);
        CHECK(t.list[timer].at == tick);
        CHECK((dsp < timer) == (d >= 0));
    }
}

/* test_ailfx_level: the DAC's level at the clocks of effect 0, its end, and
 * the loudest sample of effects 9 and 0 rendered alone. */
static void test_ailfx_level(const uint8_t *file, size_t size)
{
    trace t;
    setup(&t);
    CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
    CHECK(cok_ailfx_play(&s, &s.ailfx, 0, 100));
    const cok_ailfx *f = &s.ailfx;
    CHECK(cok_ailfx_dac(f, 0) == -1710);
    CHECK(cok_ailfx_dac(f, 966) == -1282);
    CHECK(cok_ailfx_dac(f, 1932) == -855);
    CHECK(cok_ailfx_dac(f, f->end - 1) == 1197);
    CHECK(cok_ailfx_dac(f, f->end) == 0);
    /* The mix takes the level at the sample's end: 324 clocks, then 325. */
    cok_sound_render(&s, rendered, 1);
    CHECK(s.now == 324 && rendered[0] == cok_ailfx_dac(f, 324));
    CHECK(cok_ailfx_dac(f, 324) != cok_ailfx_dac(f, 323));

    /* Effect 9 alone, at full volume: the peak of the mix, the high-pass
     * included, is 8,717 in the model (allowed 2 either way). */
    setup(&t);
    CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
    CHECK(cok_ailfx_play(&s, &s.ailfx, 9, 100));
    cok_sound_render(&s, rendered, 96000);
    int peak = 0;
    for (size_t i = 0; i < 96000; ++i) {
        int v = rendered[i] < 0 ? -rendered[i] : rendered[i];
        if (v > peak) peak = v;
    }
    CHECK(peak >= 8717 - 2 && peak <= 8717 + 2);

    /* Effect 0 alone: 4,695 (its sound ends within the first 52,000 samples). */
    setup(&t);
    CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
    CHECK(cok_ailfx_play(&s, &s.ailfx, 0, 100));
    cok_sound_render(&s, rendered, 52500);
    peak = 0;
    for (size_t i = 0; i < 52500; ++i) {
        int v = rendered[i] < 0 ? -rendered[i] : rendered[i];
        if (v > peak) peak = v;
    }
    CHECK(peak >= 4695 - 2 && peak <= 4695 + 2);
}

/* test_ailfx_split: effect 9 rendered in one piece, and in pieces of 1, 7
 * and 500 samples: the same samples. */
static void test_ailfx_split(const uint8_t *file, size_t size)
{
    static const size_t pieces[3] = {1, 7, 500};
    trace t;
    setup(&t);
    CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
    CHECK(cok_ailfx_play(&s, &s.ailfx, 9, 100));
    cok_sound_render(&s, rendered, 96000);
    for (unsigned k = 0; k < 3; ++k) {
        setup(&t);
        CHECK(cok_ailfx_open(&s, &s.ailfx, COK_AILFX_BLASTER, file, size));
        CHECK(cok_ailfx_play(&s, &s.ailfx, 9, 100));
        for (size_t done = 0; done < 96000;) {
            size_t n = pieces[k] < 96000 - done ? pieces[k] : 96000 - done;
            cok_sound_render(&s, again + done, n);
            done += n;
        }
        CHECK(memcmp(rendered, again, sizeof rendered) == 0);
    }
}

/* test_ailfx_silent: kind NONE (no file, or a PWM kind): play refused,
 * nothing traced, nothing playing, and the sound renders no effect. */
static void test_ailfx_silent(void)
{
    trace t;
    setup(&t);
    CHECK(!cok_ailfx_open(&s, &s.ailfx, COK_AILFX_PWM, NULL, 0));
    CHECK(s.ailfx.kind == COK_AILFX_NONE);
    CHECK(!cok_ailfx_play(&s, &s.ailfx, 0, 100));
    CHECK(!cok_ailfx_play(&s, &s.ailfx, 13, 100));
    CHECK(!cok_ailfx_playing(&s.ailfx));
    CHECK(cok_ailfx_next(&s.ailfx) == UINT64_MAX);
    CHECK(cok_ailfx_dac(&s.ailfx, 0) == 0);
    CHECK(cok_ailfx_left_ms(&s, &s.ailfx) == 0);
    cok_ailfx_close(&s, &s.ailfx);
    cok_sound_render(&s, rendered, 4096);
    CHECK(t.writes == 0);
    for (unsigned i = 0; i < 4096; ++i) CHECK(rendered[i] == 0);
}

int main(void)
{
    test_ailfx_adpcm();
    test_ailfx_silent();
    size_t size = 0;
    uint8_t *file = read_file(sfx_path, &size);
    if (file == NULL) {
        fprintf(stderr, "test_ailfx: no %s; the effects' tests skipped\n", sfx_path);
        return 0;
    }
    test_ailfx_open(file, size);
    test_ailfx_samples(file, size);
    test_ailfx_time(file, size);
    test_ailfx_order(file, size);
    test_ailfx_level(file, size);
    test_ailfx_split(file, size);
    free(file);
    return 0;
}
