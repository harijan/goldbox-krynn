#ifndef COK_AILFX_H
#define COK_AILFX_H

/* The Dark Queen's effects on the Sound Blaster (SBDIG.ADV, SFXDQ.VOC):
 * the file's 13 effects, 4-bit ADPCM decoded, played by DMA at the card's
 * own rate. Here: what the original's driver writes, when, and the samples
 * the DAC makes of them. The PWM effects on the speaker are not here. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct cok_sound;

typedef enum { COK_AILFX_NONE, COK_AILFX_BLASTER, COK_AILFX_PWM } cok_ailfx_kind;

enum {
    COK_AILFX_EFFECTS = 13,
    /* The most decoded samples of one effect (a block of 8,192 bytes). */
    COK_AILFX_SAMPLES = 16384,
    /* One sample of the 8-bit DAC, as the mix's level: the Sound Blaster's
     * DAC step (256 of 32,768) against the port's OPL voice (see
     * docs/sound.md). */
    COK_AILFX_DAC_STEP = 171,
};

typedef struct {
    cok_ailfx_kind kind;
    /* The file's bytes of each effect: its data (the reference byte
     * first), its size in bytes, where the data sits in the file (`at`)
     * and its time constant. size 0: none. */
    struct {
        const uint8_t *data;
        uint32_t size, at;
        uint8_t constant;
    } effect[COK_AILFX_EFFECTS];
    bool playing, used; /* used: an effect was played since the open (1e56:01df: the file is loaded) */
    uint64_t start, end; /* crystal clocks */
    uint32_t count, num, den; /* samples, and one sample's length: num / den crystal clocks */
    uint8_t samples[COK_AILFX_SAMPLES];
} cok_ailfx;

/* Opens the file (kind BLASTER: SFXDQ.VOC) and writes the card's start-up.
 * false, with kind NONE and no write, when the file is not one this port
 * reads. The file must stay as it is until cok_ailfx_close. */
bool cok_ailfx_open(struct cok_sound *s, cok_ailfx *f, cok_ailfx_kind kind, const uint8_t *file,
                    size_t size);
/* Ends the effects: the card's shut-down writes (kind BLASTER), then kind NONE. */
void cok_ailfx_close(struct cok_sound *s, cok_ailfx *f);
/* Plays effect n (0-12) from now; a playing one is cut. The volume is only
 * stored by the driver (0a01), so it is not used here. */
bool cok_ailfx_play(struct cok_sound *s, cok_ailfx *f, unsigned n, unsigned volume);
bool cok_ailfx_playing(const cok_ailfx *f);
/* Until the effect ends, rounded up in milliseconds; 0 when none plays. */
unsigned cok_ailfx_left_ms(const struct cok_sound *s, const cok_ailfx *f);
/* The next event (the end of the effect) in crystal clocks; UINT64_MAX
 * when none plays. */
uint64_t cok_ailfx_next(const cok_ailfx *f);
/* Carry out the event due: the end, which writes 0x22c 0xd0 (the IRQ handler). */
void cok_ailfx_step(struct cok_sound *s, cok_ailfx *f);
/* The DAC's part of the mix at a time (crystal clocks). */
int32_t cok_ailfx_dac(const cok_ailfx *f, uint64_t at);
/* 4-bit ADPCM with a reference byte: data[0] is the reference, each byte
 * after it two samples, high nibble first. Writes at most room samples and
 * returns how many it wrote. */
size_t cok_ailfx_adpcm(const uint8_t *data, size_t size, uint8_t *out, size_t room);

#endif
