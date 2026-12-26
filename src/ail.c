#include "ail.h"

#include "sound.h"

#include <string.h>

/* ADLIB.ADV's voices (docs/sound.md, Dark Queen's music): the opening
 * (101 114b, 102 2d00), the start (122b), the instruments (138d, 14ae), the
 * voices (161f, 166b, 1a4d), the notes (1f2a-2060), the channel messages
 * (1dbc) and what a voice writes (16b2-1a4c). The file's addresses are
 * as the brief gives them; the constants below are the file's values. */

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

/* VELOCITY (0x42a): a note's velocity (its 0-127 over 8) as the level's. */
static const uint8_t velocity_table[16] = {
    0x52, 0x55, 0x58, 0x5b, 0x5e, 0x61, 0x64, 0x67, 0x6a, 0x6d, 0x70, 0x73, 0x76, 0x79, 0x7c, 0x7f,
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
    void (*start)(struct cok_sound *s, cok_ail *a);
    void (*update)(struct cok_sound *s, cok_ail *a, cok_ail_slot *slot);
};

static void adlib_start(struct cok_sound *s, cok_ail *a);
static void adlib_update(struct cok_sound *s, cok_ail *a, cok_ail_slot *slot);

/* The AdLib: 16 notes, 9 voices, channels 1-9. */
static const cok_ail_device adlib_device = {16, 9, 9, 0xf9, adlib_start, adlib_update};

static const cok_ail_device *device_for(cok_ail_driver driver)
{
    return driver == COK_AIL_ADLIB ? &adlib_device : NULL;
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
            /* The note, brought into 12-95 by octaves (194f). */
            int n = (int)slot->note - 12;
            while (n < 0) n += 12;
            while (n > 95) n -= 12;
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

/* A note on (1f2a-2060). The velocity is a data byte, below 128. */
static void note_on(struct cok_sound *s, cok_ail *a, unsigned c, unsigned key, unsigned vel)
{
    const cok_ail_device *d = a->device;
    const uint8_t *t = c == COK_AIL_DRUM_CHANNEL ? installed_timbre(a, 127, key) : a->timbre[c];
    if (t == NULL) return;
    /* The first slot free: voices are fewer than slots, so there is one. */
    cok_ail_slot *n = NULL;
    for (unsigned i = 0; i < d->slots && n == NULL; ++i) {
        if (!a->slot[i].active) n = &a->slot[i];
    }
    n->channel = (uint8_t)c;
    n->key = (uint8_t)key;
    n->note = (uint8_t)(c == COK_AIL_DRUM_CHANNEL ? t[2] : key);
    n->timbre = t;
    n->velocity = velocity_table[vel >> 3];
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

void cok_ail_open(struct cok_sound *s, cok_ail *a, cok_ail_driver driver, const uint8_t *timbres, size_t timbres_size)
{
    memset(a, 0, sizeof *a);
    a->timbres = timbres;
    a->timbres_size = timbres_size;
    memset(a->owner, 0xff, sizeof a->owner);
    memset(a->patch, 0xff, sizeof a->patch);
    a->device = device_for(driver);
    if (a->device == NULL) return;
    /* The detection (114b): the AdLib's six, without the shadow. */
    static const uint8_t detect[6][2] = {{4, 0x60}, {4, 0x80}, {2, 0xff}, {4, 0x21}, {4, 0x60}, {4, 0x80}};
    for (unsigned i = 0; i < 6; ++i) port_write(s, detect[i][0], detect[i][1]);
    a->open = true;
    a->device->start(s, a);
    for (unsigned c = 1; c <= a->device->last; ++c) a->volume[c] = 127;
    for (unsigned c = 1; c <= 8; ++c) a->patch[c] = default_patch[c - 1];
}

void cok_ail_close(struct cok_sound *s, cok_ail *a)
{
    if (!a->open) return;
    a->device->start(s, a);
    a->open = false;
}

unsigned cok_ail_rate(const cok_ail *a)
{
    return a->open ? COK_AIL_RATE : 0;
}
