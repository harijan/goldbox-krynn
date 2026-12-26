#ifndef COK_AIL_H
#define COK_AIL_H

/* The AdLib music driver's voices: Miles' AIL v2 driver ADLIB.ADV, its
 * lower half as Dark Queen of Krynn calls it. Opening and closing the chip,
 * the instruments of INSTR.AD, and the MIDI channel messages turned into
 * notes on the OPL2 (opl2.h, written through cok_sound_out); then its upper
 * half, the sequencer that plays the songs. Every write is the original's,
 * in its order (docs/sound.md, Dark Queen's music). */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The drivers the game has: PCSPKR.ADV, TANDY.ADV, ADLIB.ADV. */
typedef enum { COK_AIL_SPEAKER, COK_AIL_TANDY, COK_AIL_ADLIB } cok_ail_driver;

struct cok_sound;
struct cok_ail;
typedef struct cok_ail_device cok_ail_device;

enum {
    COK_AIL_SLOTS = 16,      /* notes held at once */
    COK_AIL_VOICES = 9,      /* the AdLib's voices */
    COK_AIL_CHANNELS = 16,   /* MIDI channels */
    COK_AIL_RATE = 120,      /* services a second, open (0 closed) */
    COK_AIL_PIT_COUNT = 9943, /* PIT count for 120 services a second (8,333 us), set by the sequencer */
    COK_AIL_SEQUENCES = 6,   /* a song's sequences, at most */
    COK_AIL_HELD = 31,       /* notes the sequencer holds at once (a 32nd: ail.c, sequence_note) */
};

/* A song's status. */
enum { COK_AIL_STOPPED, COK_AIL_PLAYING, COK_AIL_ENDED };

/* A note the sequencer holds: its note off is sent when `left` falls below 0. */
typedef struct {
    bool used;
    uint8_t channel, key;
    int32_t left;
} cok_ail_held;

/* A note held: its slot is active from its key-on to its release. */
typedef struct {
    bool active;              /* in use */
    bool on;                  /* its key is down */
    int8_t voice;             /* the voice it sounds on, -1 none */
    uint8_t channel, key, note, velocity, dirty;
    uint8_t high;             /* the 0xB0 value its own key-on wrote (its key-off writes it less bit 5) */
    uint8_t level;            /* the Tandy's attenuation for its volume and velocity (0-15) */
    const uint8_t *timbre;    /* its instrument: 14 bytes in the INSTR.AD given */
} cok_ail_slot;

typedef struct cok_ail {
    bool open;
    const cok_ail_device *device;  /* the driver's row (ail.c); NULL when the driver has none */
    const uint8_t *timbres;        /* INSTR.AD as given (kept, not copied) */
    size_t timbres_size;
    uint8_t installed[256];        /* one byte an entry of INSTR.AD: 1 installed */
    uint8_t shadow[256];           /* the last value written to each register */
    cok_ail_slot slot[COK_AIL_SLOTS];
    int8_t owner[COK_AIL_VOICES];  /* the channel a voice sounds for, -1 free */
    /* By MIDI channel. */
    uint8_t volume[COK_AIL_CHANNELS];
    uint8_t count[COK_AIL_CHANNELS];   /* the voices it holds */
    uint8_t patch[COK_AIL_CHANNELS];
    uint8_t bank[COK_AIL_CHANNELS];
    const uint8_t *timbre[COK_AIL_CHANNELS]; /* its instrument, NULL: silent */
    /* The song: the file (kept, not copied), its sequences, for each the
     * start and end of its EVNT data, and the last controller 7 of each
     * channel as the song gave it (0xff none). */
    const uint8_t *xmi;
    size_t size;
    unsigned sequences;
    size_t events[COK_AIL_SEQUENCES], end[COK_AIL_SEQUENCES];
    uint8_t seven[COK_AIL_SEQUENCES][COK_AIL_CHANNELS];
    /* The song playing: its status, its sequence, the next byte, the
     * services until its next events, the volume in percent, its notes. */
    unsigned status, current;
    size_t at;
    int32_t wait;
    unsigned percent;
    cok_ail_held held[COK_AIL_HELD];
    /* The first thing the port does not carry out (section 6 of the brief):
     * NULL until one is asked. */
    const char *unported;
} cok_ail;

/* Open the driver on timbres (INSTR.AD, timbres_size bytes; the Tandy and the
 * speaker take none): the chip is reset and set up as the original's open
 * does. A driver without a row leaves the struct closed and writes nothing. */
void cok_ail_open(struct cok_sound *s, cok_ail *a, cok_ail_driver driver, const uint8_t *timbres, size_t timbres_size);
/* Close: the chip is reset (the start's writes again). */
void cok_ail_close(struct cok_sound *s, cok_ail *a);
/* The services a second the driver asks for: 120 when open, 0 when closed. */
unsigned cok_ail_rate(const cok_ail *a);
/* The instrument (bank, patch) installed: the channels set to it take it (the
 * AdLib's; the Tandy and the speaker have none, so nothing). */
void cok_ail_install(cok_ail *a, unsigned bank, unsigned patch);
/* A channel message (status, data1, data2) on an open driver. */
void cok_ail_message(struct cok_sound *s, cok_ail *a, unsigned status, unsigned data1, unsigned data2);

/* Play sequence seq of the XMI file (xmi, size bytes: kept until another is
 * played or the driver closed; the same pointer and size as last time are
 * not read again). The song that plays is stopped first. The volume is
 * given to the channels as that sequence last had them, and the start puts
 * 100 back. false: nothing plays (closed, or no such sequence). */
bool cok_ail_play(struct cok_sound *s, cok_ail *a, const uint8_t *xmi, size_t size, unsigned seq, unsigned volume);
/* The volume of the song, in percent (the channels' controller 7 at once). */
void cok_ail_volume(struct cok_sound *s, cok_ail *a, unsigned percent);
/* Stop the song: its notes are released. */
void cok_ail_stop(struct cok_sound *s, cok_ail *a);
/* Whether the song is playing (not ended, not stopped). */
bool cok_ail_playing(const cok_ail *a);
/* One service: one tick of the song, 120 a second (the driver's timer). */
void cok_ail_service(struct cok_sound *s, cok_ail *a);

/* The driver's tables, for tests: START (the registers' values at the
 * start, index 1-245; [0] unused) and FNUM (the 12 notes' F-numbers). */
extern const uint8_t cok_ail_start_table[246];
extern const uint16_t cok_ail_fnum_table[12];
/* VELOCITY (0x42a, both the AdLib's and the Tandy's), the Tandy's and the
 * speaker's divisors (their notes' entries, 0-95), and the Tandy's
 * attenuation (0-127), from the files (docs/sound.md). */
extern const uint8_t cok_ail_velocity_table[32];
extern const uint8_t cok_ail_tandy_low[96], cok_ail_tandy_high[96], cok_ail_tandy_attenuation[128];
extern const uint8_t cok_ail_speaker_low[96], cok_ail_speaker_high[96];

#endif
