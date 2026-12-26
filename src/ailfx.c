#include "ailfx.h"

#include "hlib.h"
#include "sound.h"

#include <stdint.h>
#include <string.h>

/* The Sound Blaster's effects: SBDIG.ADV's commands as the original sends
 * them (0a38 open, 0b6e init, 0dd4 play, 0e83 start, 0ed4 stop, 099f
 * shut-down, IRQ 044a), read in its code and measured in an 8086 emulator
 * against SFXDQ.VOC (tests/test_ailfx.c). The DMA address is 0x40000 plus
 * the data's place in the file: the original's heap put the file somewhere
 * else, and 0x40000 is where the measured writes were taken. */

enum {
    COK_AILFX_DMA_BASE = 0x40000,
    COK_AILFX_RATE_NUM = 315,   /* 157.5 / 11 crystal clocks a microsecond: 315 / 22 */
    COK_AILFX_RATE_DEN = 22,
    COK_AILFX_SILENCE = 0xd0,   /* DSP: the 8-bit DMA halted (029e); the speaker's off is 0xd3 */
    COK_AILFX_PIT_HZ = 1193181, /* the PIT's clock: 28fc:0016's count is this over the rate */
    COK_AILFX_PWM_CLOCKS = 12,  /* crystal clocks a PIT clock (the PIT's 1/12 of the crystal) */
};

static void drive(cok_sound *s, uint16_t port, uint8_t value)
{
    cok_sound_drive(s, port, value);
}

/* The state back to nothing: no effect, kind NONE, no writes. */
static void reset(cok_ailfx *f)
{
    memset(f->effect, 0, sizeof f->effect);
    f->kind = COK_AILFX_NONE;
    f->playing = false;
    f->used = false;
    f->start = f->end = 0;
    f->count = f->num = 0;
    f->den = COK_AILFX_RATE_DEN;
}

static uint32_t le16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint32_t le24(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16;
}

/* SOUNDS.GLB (28fc:0016, dqk LBLoad): an HLIB of 13 DIG4 records, the id
 * the index. A record: the rate (u16, high byte first), the length (u32,
 * high byte first) and the samples, length bytes of two 4-bit values each
 * (the low nibble first). The rate's PIT count is (1,193,181 + rate / 2) /
 * rate; a count over 255 is refused, for only its low byte is sent
 * (10d7:10df): no shipped record has one. */
static bool parse_pwm(cok_ailfx *f, const uint8_t *file, size_t size)
{
    hlib_library library;
    if (hlib_parse(file, size, &library) != HLIB_OK) return false;
    for (unsigned n = 0; n < COK_AILFX_EFFECTS; ++n) {
        const uint8_t *record;
        size_t rsize;
        if (hlib_record(&library, n, &record, &rsize) != HLIB_OK || rsize < 6) return false;
        uint32_t rate = (uint32_t)record[0] << 8 | record[1];
        uint32_t length = (uint32_t)record[2] << 24 | (uint32_t)record[3] << 16 |
                          (uint32_t)record[4] << 8 | record[5];
        if (rate == 0 || length < 2 || length > rsize - 6) return false;
        if (2 * (uint64_t)length - 2 > COK_AILFX_SAMPLES) return false;
        uint32_t count = (COK_AILFX_PIT_HZ + rate / 2) / rate;
        if (count > 255) return false;
        f->effect[n].data = record + 6;
        f->effect[n].size = length;
        f->effect[n].at = 0;
        f->effect[n].constant = (uint8_t)count;
    }
    return true;
}

/* The file's blocks, from the offset at 0x14 on: marker blocks (type 4) and effect blocks
 * (type 1) in pairs, then the end (type 0). A rule broken: false. The
 * driver refuses nothing (dqk SBDIG.ADV:06f2 also takes the types 2, 3, 6
 * and 7, and skips others); the shipped file has only these. */
static bool parse(cok_ailfx *f, const uint8_t *file, size_t size)
{
    static const char signature[] = "Creative Voice File";
    if (size < 26 || memcmp(file, signature, sizeof signature - 1) != 0 || file[19] != 0x1a)
        return false;
    size_t p = le16(file + 20);
    int marker = -1;
    bool seen[COK_AILFX_EFFECTS] = {false};
    for (;;) {
        if (p >= size) return false;
        uint8_t type = file[p];
        if (type == 0) break;
        if (size - p < 4) return false;
        uint32_t length = le24(file + p + 1);
        if (length > size - p - 4) return false;
        const uint8_t *block = file + p + 4;
        if (type == 4) {
            if (length != 2) return false;
            marker = (int)le16(block);
        } else if (type == 1) {
            if (marker < 0 || marker >= COK_AILFX_EFFECTS || seen[marker]) return false;
            if (length < 4 || block[1] != 1) return false;
            if (((uint64_t)length - 3) * 2 > COK_AILFX_SAMPLES) return false;
            seen[marker] = true;
            f->effect[marker].data = block + 2;
            f->effect[marker].size = length - 2;
            f->effect[marker].at = (uint32_t)(p + 6);
            f->effect[marker].constant = block[0];
            marker = -1;
        } else {
            return false;
        }
        p += 4 + length;
    }
    for (unsigned n = 0; n < COK_AILFX_EFFECTS; ++n)
        if (!seen[n]) return false;
    return true;
}

bool cok_ailfx_open(cok_sound *s, cok_ailfx *f, cok_ailfx_kind kind, const uint8_t *file,
                    size_t size)
{
    reset(f);
    if (file == NULL) return false;
    if (kind == COK_AILFX_PWM) {
        /* The speaker's file: nothing is written (the speaker is off). */
        if (!parse_pwm(f, file, size)) {
            reset(f);
            return false;
        }
        f->kind = COK_AILFX_PWM;
        return true;
    }
    if (kind != COK_AILFX_BLASTER || !parse(f, file, size)) {
        reset(f);
        return false;
    }
    f->kind = COK_AILFX_BLASTER;
    /* The start-up, twice the same 15 writes, then the speaker on (22c d1). */
    static const uint16_t start[15][2] = {
        {0x22c, 0xd3}, {0x226, 0x01}, {0x226, 0x00}, {0x0a, 0x05}, {0x83, 0x00},
        {0x0c, 0x00},  {0x02, 0x00},  {0x02, 0x00},  {0x03, 0x00}, {0x03, 0x00},
        {0x0b, 0x49},  {0x0a, 0x01},  {0x22c, 0x14}, {0x22c, 0x00}, {0x22c, 0x00},
    };
    for (unsigned round = 0; round < 2; ++round)
        for (unsigned i = 0; i < 15; ++i) drive(s, start[i][0], (uint8_t)start[i][1]);
    drive(s, 0x22c, 0xd1);
    return true;
}

void cok_ailfx_close(cok_sound *s, cok_ailfx *f)
{
    if (f->kind == COK_AILFX_BLASTER) {
        if (f->used) drive(s, 0x22c, COK_AILFX_SILENCE);
        drive(s, 0x22c, 0xd3);
        drive(s, 0x22c, COK_AILFX_SILENCE);
        drive(s, 0x226, 0x01);
        drive(s, 0x226, 0x00);
    } else if (f->kind == COK_AILFX_PWM && f->playing) {
        cok_ailfx_step(s, f); /* the speaker's gate off; nothing else is written */
    }
    reset(f);
}

size_t cok_ailfx_adpcm(const uint8_t *data, size_t size, uint8_t *out, size_t room)
{
    if (size == 0) return 0;
    unsigned level = data[0], step = 1;
    size_t n = 0;
    for (size_t i = 1; i < size; ++i) {
        for (unsigned half = 0; half < 2; ++half) {
            if (n >= room) return n;
            unsigned nibble = half == 0 ? data[i] >> 4 : data[i] & 15u;
            unsigned m = nibble & 7u;
            unsigned d = step * m + step / 2;
            if ((nibble & 8u) != 0)
                level = level > d ? level - d : 0;
            else
                level = level + d > 255 ? 255 : level + d;
            out[n++] = (uint8_t)level;
            if (m >= 5)
                step = step * 2 > 8 ? 8 : step * 2;
            else if (m == 0)
                step = step / 2 < 1 ? 1 : step / 2;
        }
    }
    return n;
}

/* 10d7:10df: the speaker's sample n. Its writes: the gate, channel 2 (43 94:
 * its low byte only, mode 2), the count, the gate again. */
static bool play_pwm(cok_sound *s, cok_ailfx *f, unsigned n)
{
    if (n >= COK_AILFX_EFFECTS) return false;
    /* A playing one is stopped first: the original's play blocks until the
     * end, so this cannot happen there; it keeps the ports right. */
    if (f->playing) cok_ailfx_step(s, f);
    uint8_t old = cok_sound_in(s, 0x61);
    drive(s, 0x43, 0x94);
    drive(s, 0x61, (old & 0xfc) | 1);
    drive(s, 0x42, f->effect[n].constant);
    drive(s, 0x61, cok_sound_in(s, 0x61) | 1);

    /* Each byte's low nibble, then its high; the last byte's two never sound. */
    const uint8_t *data = f->effect[n].data;
    uint32_t bytes = f->effect[n].size;
    f->count = 0;
    for (uint32_t i = 0; i + 1 < bytes; ++i) {
        f->samples[f->count++] = data[i] & 15u;
        f->samples[f->count++] = data[i] >> 4;
    }
    /* One output sample is one PIT count of channel 2, in crystal clocks. */
    f->num = COK_AILFX_PWM_CLOCKS * (uint32_t)f->effect[n].constant;
    f->den = 1;
    f->start = s->now;
    f->end = f->start + (uint64_t)f->count * f->num;
    f->playing = true;
    f->used = true;
    return true;
}

bool cok_ailfx_play(cok_sound *s, cok_ailfx *f, unsigned n, unsigned volume)
{
    (void)volume;
    if (f->kind == COK_AILFX_PWM) return play_pwm(s, f, n);
    if (f->kind != COK_AILFX_BLASTER || n >= COK_AILFX_EFFECTS) return false;
    /* Always first: a playing effect is cut here (0ed4). */
    drive(s, 0x22c, COK_AILFX_SILENCE);
    const uint8_t *data = f->effect[n].data;
    uint32_t size = f->effect[n].size, at = f->effect[n].at;
    uint8_t constant = f->effect[n].constant;
    f->count = (uint32_t)cok_ailfx_adpcm(data, size, f->samples, COK_AILFX_SAMPLES);
    f->num = (256u - constant) * COK_AILFX_RATE_NUM;
    f->den = COK_AILFX_RATE_DEN;
    f->start = s->now;
    f->end = f->start + ((uint64_t)f->count * f->num + f->den - 1) / f->den;
    f->playing = true;
    f->used = true;

    uint32_t address = COK_AILFX_DMA_BASE + at;
    uint32_t last = size - 1; /* the DMA count and the DSP's length: bytes - 1 */
    drive(s, 0x22c, 0x40);
    drive(s, 0x22c, constant);
    drive(s, 0x0a, 0x05);
    drive(s, 0x83, (uint8_t)(address >> 16));
    drive(s, 0x0c, 0x00);
    drive(s, 0x02, (uint8_t)address);
    drive(s, 0x02, (uint8_t)(address >> 8));
    drive(s, 0x03, (uint8_t)last);
    drive(s, 0x03, (uint8_t)(last >> 8));
    drive(s, 0x0b, 0x49);
    drive(s, 0x0a, 0x01);
    drive(s, 0x22c, 0x75);
    drive(s, 0x22c, (uint8_t)last);
    drive(s, 0x22c, (uint8_t)(last >> 8));
    return true;
}

bool cok_ailfx_playing(const cok_ailfx *f)
{
    return f->playing;
}

unsigned cok_ailfx_left_ms(const cok_sound *s, const cok_ailfx *f)
{
    if (!f->playing) return 0;
    uint64_t left = f->end > s->now ? f->end - s->now : 0;
    return (unsigned)((left * 11 + 157499) / 157500);
}

uint64_t cok_ailfx_next(const cok_ailfx *f)
{
    return f->playing ? f->end : UINT64_MAX;
}

void cok_ailfx_step(cok_sound *s, cok_ailfx *f)
{
    if (!f->playing) return;
    f->playing = false;
    if (f->kind == COK_AILFX_PWM)
        drive(s, 0x61, cok_sound_in(s, 0x61) & 0xfc); /* the gate off (10d7:1fd8) */
    else
        drive(s, 0x22c, COK_AILFX_SILENCE);
}

unsigned cok_ailfx_pwm(const cok_ailfx *f, uint64_t at)
{
    /* Not `playing`: the end's event comes before the levels of its own output sample. */
    if (f->kind != COK_AILFX_PWM || at < f->start || at >= f->end) return 0;
    return f->samples[(at - f->start) / f->num];
}

int32_t cok_ailfx_dac(const cok_ailfx *f, uint64_t at)
{
    if (f->kind != COK_AILFX_BLASTER || !f->playing || at < f->start || at >= f->end) return 0;
    /* A straight line from each sample to the next (ours: DOSBox-X's
     * output runs so, to within what docs/sound.md measured). */
    uint64_t x = (at - f->start) * f->den;
    uint64_t k = x / f->num, r = x % f->num;
    int64_t a = (int64_t)f->samples[k] - 128;
    int64_t b = (int64_t)(k + 1 < f->count ? f->samples[k + 1] : f->samples[k]) - 128;
    return (int32_t)(COK_AILFX_DAC_STEP * (a * (int64_t)f->num + (b - a) * (int64_t)r) /
                     (int64_t)f->num);
}
