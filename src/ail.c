#include "ail.h"

#include "sound.h"

#include <string.h>

/* ADLIB.ADV's voices (docs/sound.md, Dark Queen's music): the opening
 * (101 114b, 102 2d00), the start (122b), the instruments (138d, 14ae), the
 * voices (161f, 166b, 1a4d), the notes (1c24, 1c89), the channel messages
 * (1dbc) and what a voice writes (16b2-1a4c). The Tandy's and the speaker's
 * rows (TANDY.ADV 0479, PCSPKR.ADV 03b0) are below the AdLib's: the same
 * sequencer and allocator, their own voices and shut. The file's addresses
 * are as the briefs give them; the constants below are the file's values. */

enum {
    COK_AIL_DRUM_CHANNEL = 9,  /* MIDI channel 10: the drums, with bank 127 */
    COK_AIL_PORT_ADDRESS = 0x388,
    COK_AIL_PORT_DATA = 0x389,
    COK_AIL_ENTRY_SIZE = 6,    /* INSTR.AD: patch, bank, 32-bit offset */
    COK_AIL_TIMBRE_SIZE = 14,  /* the instrument's bytes at its offset */
    COK_AIL_ENTRIES = 256,     /* installed[]: the entries a file can hold */
};

/* The register values the start writes, 1-245 (file offset 0x334 + r). */
const uint8_t cok_ail_start_table[246] = {
    0x00, 0x20, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f,
    0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x3f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f,
    0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x0f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xc0, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

/* FNUM (0xf5 + 32 * n): the F-number of each note in an octave, C to B. */
const uint16_t cok_ail_fnum_table[12] = {
    0x02b2, 0x02db, 0x0306, 0x0334, 0x0365, 0x0399, 0x03cf, 0xfe05, 0xfe23, 0xfe44, 0xfe67, 0xfe8b,
};

/* TANDY.ADV 0xf0: the Tandy's divisor, its low 4 bits (entry = note - 12 folded into 0-95) */
const uint8_t cok_ail_tandy_low[96] = {
    0x07, 0x07, 0x09, 0x0e, 0x06, 0x00, 0x0c, 0x0a, 0x0a, 0x08, 0x00, 0x09, 0x07, 0x07, 0x09, 0x0e,
    0x06, 0x00, 0x0c, 0x0a, 0x0a, 0x08, 0x00, 0x09, 0x07, 0x07, 0x09, 0x0e, 0x06, 0x00, 0x0c, 0x0a,
    0x0a, 0x08, 0x00, 0x09, 0x07, 0x07, 0x09, 0x0e, 0x06, 0x00, 0x0c, 0x0a, 0x0a, 0x0c, 0x0f, 0x05,
    0x0b, 0x03, 0x0c, 0x07, 0x03, 0x00, 0x0e, 0x0d, 0x0d, 0x0e, 0x0f, 0x02, 0x05, 0x09, 0x0e, 0x03,
    0x09, 0x00, 0x07, 0x0e, 0x06, 0x0f, 0x07, 0x01, 0x0a, 0x04, 0x0f, 0x09, 0x04, 0x00, 0x0b, 0x07,
    0x03, 0x0f, 0x0b, 0x08, 0x05, 0x02, 0x0f, 0x0c, 0x0a, 0x08, 0x05, 0x03, 0x01, 0x0f, 0x0d, 0x0c,
};

/* TANDY.ADV 0x150: the divisor's upper 6 bits */
const uint8_t cok_ail_tandy_high[96] = {
    0x35, 0x32, 0x2f, 0x2c, 0x2a, 0x28, 0x25, 0x23, 0x21, 0x3f, 0x3c, 0x38, 0x35, 0x32, 0x2f, 0x2c,
    0x2a, 0x28, 0x25, 0x23, 0x21, 0x3f, 0x3c, 0x38, 0x35, 0x32, 0x2f, 0x2c, 0x2a, 0x28, 0x25, 0x23,
    0x21, 0x3f, 0x3c, 0x38, 0x35, 0x32, 0x2f, 0x2c, 0x2a, 0x28, 0x25, 0x23, 0x21, 0x1f, 0x1d, 0x1c,
    0x1a, 0x19, 0x17, 0x16, 0x15, 0x14, 0x12, 0x11, 0x10, 0x0f, 0x0e, 0x0e, 0x0d, 0x0c, 0x0b, 0x0b,
    0x0a, 0x0a, 0x09, 0x08, 0x08, 0x07, 0x07, 0x07, 0x06, 0x06, 0x05, 0x05, 0x05, 0x05, 0x04, 0x04,
    0x04, 0x03, 0x03, 0x03, 0x03, 0x03, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x01, 0x01, 0x01,
};

/* TANDY.ADV 0x1b0: the level (0 loudest, 15 quietest) of attenuation 0-127 */
const uint8_t cok_ail_tandy_attenuation[128] = {
    0x0f, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0e, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d, 0x0d,
    0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b, 0x0b,
    0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x0a, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09, 0x09,
    0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x08, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07, 0x07,
    0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x06, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05, 0x05,
    0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03, 0x03,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

/* PCSPKR.ADV 0xf9: the PIT count's low byte */
const uint8_t cok_ail_speaker_low[96] = {
    0x32, 0x6a, 0x4e, 0x40, 0x41, 0xcd, 0xc4, 0x3d, 0x43, 0x7c, 0x2a, 0xd6, 0x88, 0xb5, 0xff, 0xd1,
    0x20, 0xa7, 0xe2, 0x1e, 0xce, 0xbe, 0xf2, 0x8a, 0x44, 0x41, 0x7f, 0xe8, 0x90, 0x63, 0x63, 0x8f,
    0xe7, 0x5f, 0x01, 0xbd, 0xa2, 0xa0, 0xbf, 0xf4, 0x48, 0xb1, 0x31, 0xc7, 0x70, 0x2f, 0xfe, 0xe0,
    0xd1, 0xd0, 0xde, 0xfb, 0x24, 0x58, 0x98, 0xe3, 0x39, 0x97, 0xff, 0x6f, 0xe8, 0x68, 0xef, 0x7d,
    0x11, 0xac, 0x4c, 0xf1, 0x9c, 0x4b, 0xff, 0xb7, 0x74, 0x34, 0xf7, 0xbe, 0x88, 0x56, 0x26, 0xf8,
    0xce, 0xa5, 0x7f, 0x5b, 0x3a, 0x1a, 0xfb, 0xdf, 0xc4, 0xab, 0x93, 0x7c, 0x67, 0x52, 0x3f, 0x2d,
};

/* PCSPKR.ADV 0x159: the PIT count's high byte */
const uint8_t cok_ail_speaker_high[96] = {
    0x1c, 0x0d, 0xfd, 0xf0, 0xe2, 0xd5, 0xc9, 0xbe, 0xb3, 0xa9, 0xa0, 0x96, 0x8e, 0x86, 0x7e, 0x77,
    0x71, 0x6a, 0x64, 0x5f, 0x59, 0x54, 0x4f, 0x4b, 0x47, 0x43, 0x3f, 0x3b, 0x38, 0x35, 0x32, 0x2f,
    0x2c, 0x2a, 0x28, 0x25, 0x23, 0x21, 0x1f, 0x1d, 0x1c, 0x1a, 0x19, 0x17, 0x16, 0x15, 0x13, 0x12,
    0x11, 0x10, 0x0f, 0x0e, 0x0e, 0x0d, 0x0c, 0x0b, 0x0b, 0x0a, 0x09, 0x09, 0x08, 0x08, 0x07, 0x07,
    0x07, 0x06, 0x06, 0x05, 0x05, 0x05, 0x04, 0x04, 0x04, 0x04, 0x03, 0x03, 0x03, 0x03, 0x03, 0x02,
    0x02, 0x02, 0x02, 0x02, 0x02, 0x02, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
};

/* VELOCITY (0x42a): a note's velocity over 8 as the level's. 16 values; a
 * damaged song's velocity past 127 reads the bytes after them (0x43a), as
 * ADLIB.ADV does (the other two drivers have other bytes there). */
const uint8_t cok_ail_velocity_table[32] = {
    0x52, 0x55, 0x58, 0x5b, 0x5e, 0x61, 0x64, 0x67, 0x6a, 0x6d, 0x70, 0x73, 0x76, 0x79, 0x7c, 0x7f,
    0x00, 0x01, 0x02, 0x06, 0x07, 0x08, 0x0c, 0x0d, 0x0e, 0x03, 0x04, 0x05, 0x09, 0x0a, 0x0b, 0x0f,
};

/* MOD and CAR (0x44c, 0x43a and 0x443): a voice's modulator and carrier,
 * as offsets from each register group's base. */
static const uint8_t modulator_offset[COK_AIL_VOICES] = {0, 1, 2, 8, 9, 10, 16, 17, 18};
static const uint8_t carrier_offset[COK_AIL_VOICES] = {3, 4, 5, 11, 12, 13, 19, 20, 21};

/* The default programs of channels 1-8 (0x1fb1). */
static const uint8_t default_patch[8] = {0x44, 0x30, 0x5f, 0x4e, 0x29, 0x03, 0x6e, 0x7a};

struct cok_ail_device {
    unsigned slots, voices, last; /* last: the highest MIDI channel it plays */
    uint8_t fresh;                /* the flags a new note's voice is written with */
    bool instruments;             /* the AdLib's: INSTR.AD's timbres, the detection at open */
    void (*start)(struct cok_sound *s, cok_ail *a);   /* the shut: at open and at close */
    void (*update)(struct cok_sound *s, cok_ail *a, cok_ail_slot *slot);
};

static void adlib_start(struct cok_sound *s, cok_ail *a);
static void adlib_update(struct cok_sound *s, cok_ail *a, cok_ail_slot *slot);
static void tandy_start(struct cok_sound *s, cok_ail *a);
static void tandy_update(struct cok_sound *s, cok_ail *a, cok_ail_slot *slot);
static void speaker_start(struct cok_sound *s, cok_ail *a);
static void speaker_update(struct cok_sound *s, cok_ail *a, cok_ail_slot *slot);

/* The AdLib: 16 notes, 9 voices, channels 1-9. */
static const cok_ail_device adlib_device = {16, 9, 9, 0xf9, true, adlib_start, adlib_update};
/* The Tandy: 4 notes, 3 voices, channels 1-3, no timbres. */
static const cok_ail_device tandy_device = {4, 3, 3, 0x41, false, tandy_start, tandy_update};
/* The PC speaker: 2 notes, 1 voice, channel 1, no timbres, no volume. */
static const cok_ail_device speaker_device = {2, 1, 1, 0x41, false, speaker_start, speaker_update};

static const cok_ail_device *device_for(cok_ail_driver driver)
{
    switch (driver) {
    case COK_AIL_ADLIB: return &adlib_device;
    case COK_AIL_TANDY: return &tandy_device;
    case COK_AIL_SPEAKER: return &speaker_device;
    }
    return NULL;
}

/* One register written (put, 1094) and one only when it changes (reg, 107f). */
static void port_write(struct cok_sound *s, unsigned r, unsigned v)
{
    cok_sound_out(s, COK_AIL_PORT_ADDRESS, (uint8_t)r);
    cok_sound_out(s, COK_AIL_PORT_DATA, (uint8_t)v);
}

static void put(struct cok_sound *s, cok_ail *a, unsigned r, unsigned v)
{
    a->shadow[r] = (uint8_t)v;
    port_write(s, r, v);
}

static void reg(struct cok_sound *s, cok_ail *a, unsigned r, unsigned v)
{
    if (a->shadow[r] != v) put(s, a, r, v);
}

/* The start (122b): every register from 1 to 0xf5. */
static void adlib_start(struct cok_sound *s, cok_ail *a)
{
    for (unsigned r = 1; r <= 0xf5; ++r) put(s, a, r, cok_ail_start_table[r]);
}

/* scale (1 + x * y * 2 / 256, 0 for 0). */
static unsigned scale(unsigned x, unsigned y)
{
    unsigned r = x * y * 2 >> 8;
    return r != 0 ? r + 1 : 0;
}

/* The note, brought into 12-95 by octaves (194f, 050b, 0401): the entry of
 * the drivers' tables for it, the F-number's or the divisor's. */
static unsigned pitch_of(unsigned note)
{
    int n = (int)note - 12;
    while (n < 0) n += 12;
    while (n > 95) n -= 12;
    return (unsigned)n;
}

/* What a voice writes (16b2). The slot's dirty flags say what changed:
 * 0x80 the operators' flags (0x20), 0x40 the levels (0x40), 0x20 the
 * envelopes (0x60, 0x80), 0x10 the waveforms (0xe0), 0x08 the feedback
 * (0xc0), 0x01 the key and the pitch (0xa0, 0xb0). */
static void adlib_update(struct cok_sound *s, cok_ail *a, cok_ail_slot *slot)
{
    unsigned v = (unsigned)slot->voice;
    const uint8_t *t = slot->timbre;
    unsigned m = modulator_offset[v], c = carrier_offset[v];
    if (slot->dirty & 0x80) {
        reg(s, a, 0x20 + m, t[3]);
        reg(s, a, 0x20 + c, t[9]);
    }
    if (slot->dirty & 0x40) {
        unsigned vol = scale(scale(a->volume[slot->channel], 127), slot->velocity);
        unsigned x = 63 - (t[4] & 63);
        if (t[8] & 1) x = x * vol / 127; /* the modulator only when both operators are heard */
        reg(s, a, 0x40 + m, (63 - x) | (t[4] & 0xc0));
        x = (63 - (t[10] & 63)) * vol / 127;
        reg(s, a, 0x40 + c, (63 - x) | (t[10] & 0xc0));
    }
    if (slot->dirty & 0x20) {
        reg(s, a, 0x60 + m, t[5]);
        reg(s, a, 0x60 + c, t[11]);
        reg(s, a, 0x80 + m, t[6]);
        reg(s, a, 0x80 + c, t[12]);
    }
    if (slot->dirty & 0x10) {
        reg(s, a, 0xe0 + c, t[13]);
        reg(s, a, 0xe0 + m, t[7]);
    }
    if (slot->dirty & 8) reg(s, a, 0xc0 + v, t[8] & 15);
    if (slot->dirty & 1) {
        if (!slot->on) {
            reg(s, a, 0xb0 + v, slot->high & 0xdf);
        } else {
            int n = (int)pitch_of(slot->note);
            unsigned f = cok_ail_fnum_table[(unsigned)n % 12];
            int block = n / 12 - 1;
            if (f & 0x8000) ++block;
            if (block < 0) {
                /* Below the octave 0: the number halved, the block 0. */
                block = 0;
                f = (f >> 1) | (f & 0x8000);
            }
            reg(s, a, 0xa0 + v, f & 0xff);
            slot->high = (uint8_t)(0x20 | ((unsigned)block << 2) | ((f >> 8) & 3));
            reg(s, a, 0xb0 + v, slot->high);
        }
    }
    slot->dirty = 0;
}

/* The Tandy's shut (032f, at open and at close): the three voices silenced, port 0x61 at 0x68. */
static void tandy_start(struct cok_sound *s, cok_ail *a)
{
    (void)a;
    cok_sound_out(s, 0xc0, 0x9f);
    cok_sound_out(s, 0xc0, 0xbf);
    cok_sound_out(s, 0xc0, 0xdf);
    cok_sound_out(s, 0x61, 0x68);
}

/* What a Tandy voice writes (16b2's counterpart, TANDY.ADV 0479): the level
 * from the volume and velocity (0x40), then the divisor and the level. */
static void tandy_update(struct cok_sound *s, cok_ail *a, cok_ail_slot *slot)
{
    unsigned h = (unsigned)slot->voice;
    if (slot->dirty & 0x40) {
        unsigned x = scale(scale(a->volume[slot->channel], 127), slot->velocity);
        slot->level = cok_ail_tandy_attenuation[x];
        slot->dirty |= 1;
    }
    if (slot->dirty & 1) {
        if (!slot->on) {
            cok_sound_out(s, 0xc0, (uint8_t)((0x90 + 0x20 * h) | 15));
        } else {
            unsigned n = pitch_of(slot->note);
            cok_sound_out(s, 0xc0, (uint8_t)((0x80 + 0x20 * h) | cok_ail_tandy_low[n]));
            cok_sound_out(s, 0xc0, cok_ail_tandy_high[n]);
            cok_sound_out(s, 0xc0, (uint8_t)((0x90 + 0x20 * h) | slot->level));
        }
    }
    slot->dirty = 0;
}

/* The speaker's shut (0270, at open and at close): port 0x61 keeps its
 * other bits, the gate off. */
static void speaker_start(struct cok_sound *s, cok_ail *a)
{
    (void)a;
    cok_sound_out(s, 0x61, (uint8_t)(cok_sound_in(s, 0x61) & 0xfc));
}

/* What a speaker voice writes (PCSPKR.ADV 03b0): a note's count on PIT
 * channel 2, the gate on; off, the gate off. A volume change writes nothing. */
static void speaker_update(struct cok_sound *s, cok_ail *a, cok_ail_slot *slot)
{
    (void)a;
    if (slot->dirty & 1) {
        if (!slot->on) {
            cok_sound_out(s, 0x61, (uint8_t)(cok_sound_in(s, 0x61) & 0xfc));
        } else {
            unsigned n = pitch_of(slot->note);
            cok_sound_out(s, 0x43, 0xb6);
            cok_sound_out(s, 0x42, cok_ail_speaker_low[n]);
            cok_sound_out(s, 0x42, cok_ail_speaker_high[n]);
            cok_sound_out(s, 0x61, (uint8_t)(cok_sound_in(s, 0x61) | 3));
        }
    }
    slot->dirty = 0;
}

static void touch(struct cok_sound *s, cok_ail *a, unsigned c, uint8_t bit)
{
    const cok_ail_device *d = a->device;
    for (unsigned i = 0; i < d->slots; ++i) {
        cok_ail_slot *x = &a->slot[i];
        if (x->active && x->channel == c) {
            x->dirty = (uint8_t)(x->dirty | bit);
            d->update(s, a, x);
        }
    }
}

/* The instrument in INSTR.AD's entry e: its offset, and the 14 bytes there
 * (checked by entry_of). */
static const uint8_t *timbre_at(const cok_ail *a, size_t e)
{
    const uint8_t *p = a->timbres + e * COK_AIL_ENTRY_SIZE;
    size_t offset = (size_t)p[2] | (size_t)p[3] << 8 | (size_t)p[4] << 16 | (size_t)p[5] << 24;
    return a->timbres + offset;
}

/* The entry of INSTR.AD for (bank, patch): its index, or -1 for none. An
 * entry whose instrument does not lie in the file is as if it were not
 * there. The file ends at an entry with patch 0xff and bank 0xff. */
static int entry_of(const cok_ail *a, unsigned bank, unsigned patch)
{
    for (size_t e = 0; e < COK_AIL_ENTRIES; ++e) {
        size_t o = e * COK_AIL_ENTRY_SIZE;
        if (o + COK_AIL_ENTRY_SIZE > a->timbres_size) break;
        const uint8_t *p = a->timbres + o;
        if (p[0] == 0xff && p[1] == 0xff) break;
        if (p[1] != bank || p[0] != patch) continue;
        size_t offset = (size_t)p[2] | (size_t)p[3] << 8 | (size_t)p[4] << 16 | (size_t)p[5] << 24;
        if (offset > a->timbres_size || a->timbres_size - offset < COK_AIL_TIMBRE_SIZE) return -1;
        return (int)e;
    }
    return -1;
}

/* The instrument for (bank, patch) if it is installed, else NULL. */
static const uint8_t *installed_timbre(const cok_ail *a, unsigned bank, unsigned patch)
{
    int e = entry_of(a, bank, patch);
    if (e < 0 || a->installed[e] == 0) return NULL;
    return timbre_at(a, (size_t)e);
}

void cok_ail_install(cok_ail *a, unsigned bank, unsigned patch)
{
    if (a->device == NULL || !a->device->instruments) return; /* no timbres: none wanted */
    int e = entry_of(a, bank, patch);
    if (e < 0) return;
    a->installed[e] = 1;
    for (unsigned c = 0; c < COK_AIL_CHANNELS; ++c) {
        if (a->bank[c] == bank && a->patch[c] == patch) a->timbre[c] = timbre_at(a, (size_t)e);
    }
}

/* Program change (1dbc, c0). */
static void program(cok_ail *a, unsigned c, unsigned p)
{
    a->patch[c] = (uint8_t)p;
    a->timbre[c] = installed_timbre(a, a->bank[c], p);
}

/* The cited stops: the first is kept. */
static void stop_at(cok_ail *a, const char *text)
{
    if (a->unported == NULL) a->unported = text;
}

static const char *controller_stop(unsigned n)
{
    switch (n) {
    case 1: return "ADLIB.ADV 1dbc: controller 1";
    case 11: return "ADLIB.ADV 1dbc: controller 11";
    case 64: return "ADLIB.ADV 1dbc: controller 64";
    case 112: return "ADLIB.ADV 1dbc: controller 112";
    case 113: return "ADLIB.ADV 1dbc: controller 113";
    case 121: return "ADLIB.ADV 1dbc: controller 121";
    case 123: return "ADLIB.ADV 1dbc: controller 123";
    default: return "ADLIB.ADV 1dbc: controller";
    }
}

/* Control change (1dbc, b0). */
static void control(struct cok_sound *s, cok_ail *a, unsigned c, unsigned n, unsigned v)
{
    switch (n) {
    case 7:
        a->volume[c] = (uint8_t)v;
        touch(s, a, c, 0x40);
        return;
    case 114: a->bank[c] = (uint8_t)v; return;
    case 1: case 11: case 64: case 112: case 113: case 121: case 123:
        stop_at(a, controller_stop(n));
        return;
    default: return;
    }
}

/* The voice's note off: its key up, the slot freed (166b). */
static void release(struct cok_sound *s, cok_ail *a, cok_ail_slot *x)
{
    const cok_ail_device *d = a->device;
    x->on = false;
    x->dirty = (uint8_t)(x->dirty | 1);
    d->update(s, a, x);
    --a->count[x->channel];
    a->owner[x->voice] = -1;
    x->active = false;
}

static void note_off(struct cok_sound *s, cok_ail *a, unsigned c, unsigned key)
{
    const cok_ail_device *d = a->device;
    for (unsigned i = 0; i < d->slots; ++i) {
        cok_ail_slot *x = &a->slot[i];
        if (x->active && x->key == key && x->channel == c) release(s, a, x);
    }
}

/* A note on (1c89). */
static void note_on(struct cok_sound *s, cok_ail *a, unsigned c, unsigned key, unsigned vel)
{
    const cok_ail_device *d = a->device;
    const uint8_t *t = NULL;
    if (d->instruments) {
        t = c == COK_AIL_DRUM_CHANNEL ? installed_timbre(a, 127, key) : a->timbre[c];
        if (t == NULL) return; /* no instrument: silent, nothing written */
    }
    /* The first slot free: voices are fewer than slots, so there is one. */
    cok_ail_slot *n = NULL;
    for (unsigned i = 0; i < d->slots && n == NULL; ++i) {
        if (!a->slot[i].active) n = &a->slot[i];
    }
    n->channel = (uint8_t)c;
    n->key = (uint8_t)key;
    n->note = (uint8_t)(t != NULL && c == COK_AIL_DRUM_CHANNEL ? t[2] : key);
    n->timbre = t;
    n->velocity = cok_ail_velocity_table[(vel & 0xff) >> 3];
    n->on = true;
    /* The first voice free; else the sounding note of the channel with the
     * most voices, the last of equals, gives its voice up (1a4d). */
    int v = -1;
    for (unsigned i = 0; i < d->voices && v < 0; ++i) {
        if (a->owner[i] < 0) v = (int)i;
    }
    if (v < 0) {
        cok_ail_slot *b = NULL;
        for (unsigned i = 0; i < d->slots; ++i) {
            cok_ail_slot *x = &a->slot[i];
            if (x->active && (b == NULL || a->count[x->channel] >= a->count[b->channel])) b = x;
        }
        v = b->voice;
        release(s, a, b);
    }
    n->active = true;
    n->voice = (int8_t)v;
    a->owner[v] = (int8_t)c;
    ++a->count[c];
    n->dirty = d->fresh;
    d->update(s, a, n);
}

void cok_ail_message(struct cok_sound *s, cok_ail *a, unsigned status, unsigned data1, unsigned data2)
{
    if (!a->open) return;
    unsigned c = status & 15, kind = status & 0xf0;
    switch (kind) {
    case 0x90:
        if (c < 1 || c > a->device->last) return;
        if (data2 == 0) {
            note_off(s, a, c, data1);
        } else {
            note_on(s, a, c, data1, data2);
        }
        return;
    case 0x80: note_off(s, a, c, data1); return;
    case 0xc0: program(a, c, data1); return;
    case 0xb0: control(s, a, c, data1, data2); return;
    case 0xe0: stop_at(a, "ADLIB.ADV 1dbc: bend"); return;
    default: return;
    }
}

/* The sequencer (21c6-365e, docs/sound.md, Dark Queen's music): one XMI
 * file in memory at a time, one of its sequences playing. Its events go
 * out as channel messages; the notes it holds are counted down at each
 * service. */

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint32_t le16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

/* The chunk at p, inside limit: its data starts at *d and ends at *e.
 * false: no room for its header, or its length runs past limit. */
static bool chunk_at(const uint8_t *x, size_t p, size_t limit, size_t *d, size_t *e)
{
    if (p > limit || limit - p < 8) return false;
    uint32_t n = be32(x + p + 4);
    if (n > limit - p - 8) return false;
    *d = p + 8;
    *e = p + 8 + n;
    return true;
}

/* The cited stops of the sequencer. */
static const char *sequence_controller_stop(unsigned n)
{
    switch (n) {
    case 110: return "ADLIB.ADV 265f: controller 110";
    case 111: return "ADLIB.ADV 265f: controller 111";
    case 115: return "ADLIB.ADV 265f: controller 115";
    case 116: return "ADLIB.ADV 265f: controller 116";
    case 117: return "ADLIB.ADV 265f: controller 117";
    case 118: return "ADLIB.ADV 265f: controller 118";
    case 119: return "ADLIB.ADV 265f: controller 119";
    case 120: return "ADLIB.ADV 265f: controller 120";
    default: return NULL;
    }
}

/* The file's sequences: its XDIR's chunks up to the CAT, then the CAT's
 * FORMs (XMID), six at most, each with its TIMB and EVNT. A file that breaks
 * the form has none. Installs every TIMB pair once the file is read (1e56:1511). */
static void load_file(cok_ail *a, const uint8_t *x, size_t size)
{
    size_t d, e, p, cat_end;
    a->sequences = 0;
    if (size < 12 || memcmp(x, "FORM", 4) != 0 || memcmp(x + 8, "XDIR", 4) != 0) return;
    /* FORM XDIR (its INFO), then the CAT after it. */
    if (!chunk_at(x, 0, size, &d, &e)) return;
    p = e;
    if (!chunk_at(x, p, size, &d, &e) || memcmp(x + p, "CAT ", 4) != 0) return;
    if (e - d < 4 || memcmp(x + d, "XMID", 4) != 0) return;
    cat_end = e;
    p = d + 4;
    unsigned n = 0;
    size_t events[COK_AIL_SEQUENCES], ends[COK_AIL_SEQUENCES];
    size_t timb[COK_AIL_SEQUENCES];
    unsigned timb_count[COK_AIL_SEQUENCES];
    while (p < cat_end && n < COK_AIL_SEQUENCES) {
        if (!chunk_at(x, p, cat_end, &d, &e) || memcmp(x + p, "FORM", 4) != 0) return;
        if (e - d < 4 || memcmp(x + d, "XMID", 4) != 0) return;
        bool has_events = false;
        timb[n] = 0;
        timb_count[n] = 0;
        size_t q = d + 4;
        while (q < e) {
            size_t qd, qe;
            if (!chunk_at(x, q, e, &qd, &qe)) return;
            if (memcmp(x + q, "TIMB", 4) == 0) {
                if (qe - qd < 2 || (size_t)le16(x + qd) * 2 > qe - qd - 2) return;
                timb[n] = qd;
                timb_count[n] = (unsigned)le16(x + qd);
            } else if (memcmp(x + q, "EVNT", 4) == 0) {
                events[n] = qd;
                ends[n] = qe;
                has_events = true;
            }
            q = qe;
        }
        if (!has_events) return;
        ++n;
        p = e;
    }
    /* The file read whole: its sequences are kept, and every instrument they name installed. */
    a->sequences = n;
    for (unsigned k = 0; k < n; ++k) {
        a->events[k] = events[k];
        a->end[k] = ends[k];
        for (unsigned j = 0; j < timb_count[k]; ++j) {
            /* A TIMB pair is patch, then bank. */
            const uint8_t *pair = x + timb[k] + 2 + 2 * j;
            cok_ail_install(a, pair[1], pair[0]);
        }
    }
}

/* Stop the song (1fd3:0439's stop, 3119): the notes it holds are released. */
void cok_ail_stop(cok_sound *s, cok_ail *a)
{
    if (a->status != COK_AIL_PLAYING) return;
    for (unsigned i = 0; i < COK_AIL_HELD; ++i) {
        cok_ail_held *h = &a->held[i];
        if (h->used) {
            h->used = false;
            cok_ail_message(s, a, 0x80u | h->channel, h->key, 0);
        }
    }
    a->status = COK_AIL_STOPPED;
}

bool cok_ail_playing(const cok_ail *a)
{
    return a->status == COK_AIL_PLAYING;
}

/* The next byte of the sequence; past its end the song has ended. */
static unsigned next_byte(cok_ail *a)
{
    if (a->at >= a->end[a->current]) {
        a->status = COK_AIL_ENDED;
        return 0;
    }
    return a->xmi[a->at++];
}

/* A variable-length quantity (7 bits a byte, the high bit: more). */
static uint32_t read_vlq(cok_ail *a)
{
    uint32_t v = 0;
    unsigned b;
    do {
        b = next_byte(a);
        v = v << 7 | (b & 0x7f);
    } while (b & 0x80);
    return v;
}

/* n bytes skipped; past the end, the song has ended. */
static void skip_bytes(cok_ail *a, uint32_t n)
{
    size_t left = a->end[a->current] - a->at;
    if (n > left) {
        a->at = a->end[a->current];
        a->status = COK_AIL_ENDED;
    } else {
        a->at += n;
    }
}

/* A controller's value as the song sets it: cut to the volume in percent. */
static unsigned cut(const cok_ail *a, unsigned v)
{
    unsigned r = v * a->percent / 100;
    return r < 127 ? r : 127;
}

/* The volume given to play (1e56:0265): percent = p, and each channel the
 * song set a volume on gets it at once. Nothing before any file was played. */
void cok_ail_volume(cok_sound *s, cok_ail *a, unsigned percent)
{
    if (a->xmi == NULL) return;
    a->percent = percent;
    for (unsigned c = 0; c < COK_AIL_CHANNELS; ++c) {
        uint8_t v = a->seven[a->current][c];
        if (v != 0xff) cok_ail_message(s, a, 0xb0 | c, 7, cut(a, v));
    }
}

bool cok_ail_play(cok_sound *s, cok_ail *a, const uint8_t *xmi, size_t size, unsigned seq, unsigned volume)
{
    if (!a->open) return false;
    cok_ail_stop(s, a); /* 1fd3:0439: before anything can refuse the new one */
    if (xmi != a->xmi || size != a->size) {
        a->xmi = xmi;
        a->size = size;
        memset(a->seven, 0xff, sizeof a->seven);
        load_file(a, xmi, size);
    }
    if (seq >= a->sequences) return false;
    a->current = seq;
    cok_ail_volume(s, a, volume);
    memset(a->seven[seq], 0xff, sizeof a->seven[seq]);
    memset(a->held, 0, sizeof a->held);
    a->wait = 0;
    a->percent = 100;
    a->at = a->events[seq];
    a->status = COK_AIL_PLAYING;
    return true;
}

/* A note on the sequencer (2835): its key, velocity and duration are read.
 * The original has 32 places, but once the last is taken its end (2b3c,
 * the scan at 2b25 run out) empties the count of held notes, and the others
 * are never released. So the note that would take it is a cited stop, and
 * is dropped. */
static void sequence_note(cok_sound *s, cok_ail *a, unsigned b, unsigned c)
{
    unsigned key = next_byte(a);
    unsigned vel = next_byte(a);
    uint32_t n = read_vlq(a);
    if (a->status != COK_AIL_PLAYING) return;
    cok_ail_held *h = NULL;
    for (unsigned i = 0; i < COK_AIL_HELD && h == NULL; ++i) {
        if (!a->held[i].used) h = &a->held[i];
    }
    if (h == NULL) {
        stop_at(a, "ADLIB.ADV 2835: 32 notes held");
        return;
    }
    h->used = true;
    h->channel = (uint8_t)c;
    h->key = (uint8_t)key;
    /* n - 1 is kept: a note of duration n sounds n ticks. */
    h->left = (n > 0x7fffffffu ? 0x7fffffff : (int32_t)n) - 1;
    cok_ail_message(s, a, b, key, vel);
}

/* One service (2a46, function 103): the held notes, then the song's events
 * up to its next wait. */
void cok_ail_service(cok_sound *s, cok_ail *a)
{
    if (a->status != COK_AIL_PLAYING) return;
    for (unsigned i = 0; i < COK_AIL_HELD; ++i) {
        cok_ail_held *h = &a->held[i];
        if (h->used && --h->left < 0) {
            h->used = false;
            cok_ail_message(s, a, 0x80u | h->channel, h->key, 0);
        }
    }
    if (--a->wait > 0) return;
    while (a->status == COK_AIL_PLAYING) {
        unsigned b = next_byte(a);
        if (a->status != COK_AIL_PLAYING) return;
        if (b < 0x80) {
            a->wait = (int32_t)b;
            return;
        }
        unsigned c = b & 15;
        switch (b >> 4) {
        case 0x8: /* read as a note with a duration: not ported */
            next_byte(a);
            next_byte(a);
            read_vlq(a);
            stop_at(a, "ADLIB.ADV 2a46: note off");
            break;
        case 0x9:
            sequence_note(s, a, b, c);
            break;
        case 0xa:
            next_byte(a);
            next_byte(a);
            break;
        case 0xb: {
            unsigned n = next_byte(a);
            unsigned v = next_byte(a);
            if (a->status != COK_AIL_PLAYING) return;
            if (n == 7) {
                a->seven[a->current][c] = (uint8_t)v;
                v = cut(a, v);
            }
            const char *text = sequence_controller_stop(n);
            if (text != NULL) {
                stop_at(a, text);
                break;
            }
            cok_ail_message(s, a, b, n, v);
            break;
        }
        case 0xc: {
            unsigned p = next_byte(a);
            if (a->status != COK_AIL_PLAYING) return;
            cok_ail_message(s, a, b, p, 0);
            break;
        }
        case 0xd:
            next_byte(a);
            break;
        case 0xe:
            next_byte(a);
            next_byte(a);
            stop_at(a, "ADLIB.ADV 2a46: bend");
            break;
        case 0xf:
            if (b == 0xff) {
                unsigned type = next_byte(a);
                uint32_t n = read_vlq(a);
                skip_bytes(a, n);
                if (type == 0x2f) a->status = COK_AIL_ENDED;
            } else {
                uint32_t n = read_vlq(a);
                skip_bytes(a, n);
            }
            break;
        default:
            break;
        }
    }
}

void cok_ail_open(struct cok_sound *s, cok_ail *a, cok_ail_driver driver, const uint8_t *timbres, size_t timbres_size)
{
    memset(a, 0, sizeof *a);
    a->timbres = timbres;
    a->timbres_size = timbres_size;
    memset(a->owner, 0xff, sizeof a->owner);
    memset(a->patch, 0xff, sizeof a->patch);
    a->device = device_for(driver);
    if (a->device == NULL) return;
    if (a->device->instruments) {
        /* The detection (114b): the AdLib's six, without the shadow. */
        static const uint8_t detect[6][2] = {{4, 0x60}, {4, 0x80}, {2, 0xff}, {4, 0x21}, {4, 0x60}, {4, 0x80}};
        for (unsigned i = 0; i < 6; ++i) port_write(s, detect[i][0], detect[i][1]);
    }
    a->open = true;
    a->device->start(s, a);
    for (unsigned c = 1; c <= a->device->last; ++c) a->volume[c] = 127;
    if (a->device->instruments) {
        for (unsigned c = 1; c <= 8; ++c) a->patch[c] = default_patch[c - 1];
    }
}

void cok_ail_close(struct cok_sound *s, cok_ail *a)
{
    if (!a->open) return;
    cok_ail_stop(s, a);
    a->device->start(s, a);
    a->open = false;
}

unsigned cok_ail_rate(const cok_ail *a)
{
    return a->open ? COK_AIL_RATE : 0;
}
