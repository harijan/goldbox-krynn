/* The sound (src/sound.c): the effects driver's commands, the music
 * drivers and Ctrl-S against the port writes of the original's code
 * recorded in an 8086 emulator (tests/test_sound_data.h, and
 * tests/test_sound_adlib.h for the AdLib's driver), the driver's data
 * against build/START_FULL.EXE, and the synthesis on known inputs: the
 * chip's square waves and noise, its volumes, the speaker's square wave,
 * the AdLib's tone and title, and rendering split anyhow giving the same
 * samples (the AdLib's chip itself: tests/test_opl2.c). */

#define _POSIX_C_SOURCE 200809L /* mkdtemp, rmdir, unlink */
#include "sound.h"
#include "test_temp.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

typedef struct {
    char op;
    uint16_t a, b;
} sound_step;

typedef struct {
    const char *name;
    uint8_t device;
    const sound_step *steps;
    size_t count;
    const uint8_t *score;
    size_t score_size;
    uint32_t digest;
    unsigned writes;
    enum { END_NONE, END_DIVIDE, END_BOMB } end; /* how the original's run ended */
} sound_scenario;

#include "test_sound_data.h"
#include "test_sound_adlib.h"

static cok_sound s;

/* The writes traced: an FNV-1a digest and a count, or a copy. */
typedef struct {
    uint32_t digest;
    unsigned writes;
    uint8_t copy[4096];
    size_t copied;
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
    ++t->writes;
    if (t->copied + 2 <= sizeof t->copy) {
        t->copy[t->copied++] = (uint8_t)port;
        t->copy[t->copied++] = value;
    }
}

static const char *assets = "COKAssets";

static void setup(cok_sound_device device, trace *t)
{
    cok_sound_free(&s);
    cok_sound_init(&s, device == COK_SOUND_SPEAKER || device == COK_SOUND_ADLIB ? device
                                                                                : COK_SOUND_TANDY);
    s.device = (uint8_t)device; /* 0 and 1 too: effects on the speaker */
    CHECK(cok_sound_load(&s, &cok_rules_champions, assets) || device < COK_SOUND_ADLIB);
    s.score_segment = 0xc000; /* where the emulator put the score */
    *t = (trace){0x811c9dc5u, 0, {0}, 0};
    s.trace = traced;
    s.trace_context = t;
}

/* Returns false once the run has ended: the music driver's divide
 * overflow, or the copy protection's runtime error. */
static bool run_step(const sound_step *step, trace *t)
{
    unsigned reps = step->op == 't' ? (step->a > 0 ? step->a : 1) : 1;
    for (unsigned r = 0; r < reps; ++r) {
        switch (step->op) {
        case 'p': s.fx[step->a] = (uint8_t)step->b; continue;
        case 'P': s.music_seg[step->a] = (uint8_t)step->b; continue;
        case 'c': cok_sound_call_at(&s, COK_SOUND_COMMAND, step->a); break;
        case 'i': cok_sound_call_at(&s, COK_SOUND_INSTALL, 0); break;
        case 'o': cok_sound_call_at(&s, COK_SOUND_OVERLAY, 0); break;
        case 'O': cok_sound_call_at(&s, COK_SOUND_OVERLAY_END, 0); break;
        case 'r': cok_sound_call_at(&s, COK_SOUND_RECORD, 0); break;
        case 'k':
            if (step->a == 0x13) cok_sound_call_at(&s, COK_SOUND_CTRL_S, 0x13);
            break;
        case 'm': cok_sound_call_at(&s, COK_SOUND_MUSIC, 0); break;
        case 'M': cok_sound_call_at(&s, COK_SOUND_MUSIC_END, 0); break;
        case 'q': cok_sound_call_at(&s, COK_SOUND_QUIT, 0); break;
        case 't': cok_sound_tick(&s); break;
        default: CHECK(!"unknown step");
        }
        feed(t, 0xee);
        if (s.divide_error || s.bomb) return false;
    }
    return true;
}

/* Every scenario's writes, as the original made them. */
static void run_scenarios(const sound_scenario *list, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        const sound_scenario *sc = &list[i];
        trace t;
        setup((cok_sound_device)sc->device, &t);
        if (sc->score != NULL) {
            free(s.score);
            s.score = malloc(sc->score_size);
            CHECK(s.score != NULL);
            memcpy(s.score, sc->score, sc->score_size);
            s.score_size = sc->score_size;
        }
        for (size_t k = 0; k < sc->count && run_step(&sc->steps[k], &t); ++k) continue;
        if (t.digest != sc->digest || t.writes != sc->writes) {
            fprintf(stderr, "%s: digest %08x, %u writes; the original's %08x, %u\n", sc->name,
                    (unsigned)t.digest, t.writes, (unsigned)sc->digest, sc->writes);
            CHECK(!"a scenario's writes differ from the original's");
        }
        CHECK(s.divide_error == (sc->end == END_DIVIDE) && s.bomb == (sc->end == END_BOMB));
    }
}

static void test_scenarios(void)
{
    run_scenarios(scenarios, sizeof scenarios / sizeof *scenarios);
    run_scenarios(adlib_scenarios, sizeof adlib_scenarios / sizeof *adlib_scenarios);
}

static void check_ticks(cok_sound_device device, const sound_step *steps, size_t count,
                        const uint8_t *expected, size_t size)
{
    trace t;
    setup(device, &t);
    for (size_t k = 0; k < count; ++k) run_step(&steps[k], &t);
    size_t at = 0;
    for (int tick = 0; tick < 4; ++tick) {
        t.copied = 0;
        cok_sound_tick(&s);
        CHECK(at + t.copied + 2 <= size);
        CHECK(memcmp(expected + at, t.copy, t.copied) == 0);
        at += t.copied;
        CHECK(expected[at] == 0 && expected[at + 1] == 0);
        at += 2;
    }
    CHECK(at == size);
}

/* The first ticks written out: sound 10 on the Tandy (its noise voice at
 * tone 2's rate, every voice written each tick), sound 6 on the speaker,
 * the title's music on the three (the AdLib's ports as their low byte). */
static void test_first_ticks(void)
{
    const sound_step tandy[] = {{'i', 0, 0}, {'c', 11, 0}}, speaker[] = {{'i', 0, 0}, {'c', 7, 0}};
    const sound_step music[] = {{'m', 0, 0}};
    check_ticks(COK_SOUND_TANDY, tandy, 2, sound_10_tandy, sizeof sound_10_tandy);
    check_ticks(COK_SOUND_SPEAKER, speaker, 2, sound_6_speaker, sizeof sound_6_speaker);
    check_ticks(COK_SOUND_TANDY, music, 1, music_tandy, sizeof music_tandy);
    check_ticks(COK_SOUND_SPEAKER, music, 1, music_speaker, sizeof music_speaker);
    check_ticks(COK_SOUND_ADLIB, music, 1, music_adlib, sizeof music_adlib);
}

/* The driver's data as START.EXE has it, the commands' set and Ctrl-S's. */
static void test_image(void)
{
    FILE *f = fopen("build/START_FULL.EXE", "rb");
    if (f == NULL) {
        puts("sound: build/START_FULL.EXE not built; the driver's data not checked");
        return;
    }
    static uint8_t exe[1 << 20];
    size_t size = fread(exe, 1, sizeof exe, f);
    fclose(f);
    CHECK(size > 0x20 && exe[0] == 'M' && exe[1] == 'Z');
    size_t header = (size_t)(exe[8] | exe[9] << 8) * 16;
    cok_sound_free(&s);
    cok_sound_init(&s, COK_SOUND_TANDY);
    for (size_t k = 0; k < COK_SOUND_FX_IMAGE; ++k)
        CHECK(s.fx[k] == exe[header + 0x7e8 * 16 + k]);
    /* 17e8:0000, the commands taken: 0-15 and 0xff. */
    CHECK(s.fx[0] == 0xff && s.fx[1] == 0xff && s.fx[0x1f] == 0x80);
    /* 1614:022c, the devices Ctrl-S turns back on: 3 and 4. */
    const uint8_t *set = exe + header + 0x614 * 16 + 0x22c;
    CHECK(set[0] == 0x18);
    for (int k = 1; k < 32; ++k) CHECK(set[k] == 0);
}

/* Ctrl-S, device by device: off, then on again only for the Tandy and the
 * speaker; ignored during the title's music; after an install while off
 * (the title after a demonstration) never on again. */
static void test_ctrl_s(void)
{
    trace t;
    for (int device = 0; device <= 5; ++device) {
        setup((cok_sound_device)device, &t);
        cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
        cok_sound_call_at(&s, COK_SOUND_CTRL_S, 0x13);
        CHECK(s.device == COK_SOUND_NONE && s.saved == device);
        cok_sound_call_at(&s, COK_SOUND_CTRL_S, 0x13);
        CHECK(s.device == (device == 3 || device == 4 ? device : COK_SOUND_NONE));
    }
    /* Off, then an overlay's pair: 0xff does nothing with the device off,
     * so DS:577c stays set and nothing installs again; Ctrl-S turns it
     * back on, still hooked (2fd3:1968-1984's tests of 577c). */
    setup(COK_SOUND_TANDY, &t);
    cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
    cok_sound_call_at(&s, COK_SOUND_CTRL_S, 0x13);
    cok_sound_call_at(&s, COK_SOUND_OVERLAY, 0);
    cok_sound_call_at(&s, COK_SOUND_OVERLAY_END, 0);
    CHECK(s.installed && s.saved == COK_SOUND_TANDY && s.isr == COK_SOUND_FX);
    cok_sound_call_at(&s, COK_SOUND_CTRL_S, 0x13);
    CHECK(s.device == COK_SOUND_TANDY && s.isr == COK_SOUND_FX);
    setup(COK_SOUND_TANDY, &t);
    cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
    cok_sound_call_at(&s, COK_SOUND_CTRL_S, 0x13);
    CHECK(s.device == COK_SOUND_TANDY && s.music && s.isr == COK_SOUND_TITLE);
    cok_sound_call_at(&s, COK_SOUND_MUSIC_END, 0);
    CHECK(!s.music && s.isr == COK_SOUND_BIOS);
    cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
    CHECK(s.isr == COK_SOUND_FX && s.installed);
    cok_sound_call_at(&s, COK_SOUND_CTRL_S, 0x13);
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 0xff); /* off: does nothing */
    CHECK(s.isr == COK_SOUND_FX && s.installed);
    cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
    CHECK(s.saved == COK_SOUND_NONE);
    cok_sound_call_at(&s, COK_SOUND_CTRL_S, 0x13);
    CHECK(s.device == COK_SOUND_NONE);
}

/* The timer: 0x13b1 for the effects (236.7 Hz), 0x5555 for the music
 * (54.6 Hz), counted in clocks of the 14,318,181.8 Hz crystal (12 a PIT
 * clock). */
static void test_timer(void)
{
    trace t;
    setup(COK_SOUND_TANDY, &t);
    CHECK(s.isr == COK_SOUND_BIOS && s.next_tick == 65536ull * 12);
    cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
    CHECK(s.isr == COK_SOUND_TITLE && s.pit0 == 0x5555 && s.next_tick == 0x5555ull * 12);
    cok_sound_tick(&s);
    CHECK(s.next_tick == 2 * 0x5555ull * 12);
    cok_sound_call_at(&s, COK_SOUND_MUSIC_END, 0);
    CHECK(s.pit0 == 0xffff && s.isr == COK_SOUND_BIOS);
    uint64_t pending = s.next_tick;
    cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
    CHECK(s.isr == COK_SOUND_FX && s.pit0 == 0x13b1);
    /* Written without channel 0's control word (0xb6 is channel 2's), the
     * count takes over after the interrupt pending. */
    CHECK(s.next_tick == pending);
    uint64_t at = s.next_tick;
    cok_sound_tick(&s);
    CHECK(s.now == at && s.next_tick == at + 0x13b1ull * 12);
    /* A second of samples runs 236 or 237 of its interrupts. */
    static int16_t samples[COK_SOUND_RATE];
    uint64_t from = s.next_tick;
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    uint64_t ticks = (s.next_tick - from) / (0x13b1ull * 12);
    CHECK(ticks == 236 || ticks == 237);
    /* A second of samples is 157,500,000 / 11 crystal clocks, to the clock:
     * 44,100 of 324 + 327,600 / 485,100 each. */
    cok_sound_free(&s);
    cok_sound_init(&s, COK_SOUND_TANDY);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    CHECK(s.now == 14318181);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    CHECK(s.now == 28636363);
}

/* The chip: tone N toggles its output every N steps of 3,579,545 / 16
 * Hz; 0 counts as 0x400. */
static void test_chip_tone(void)
{
    cok_sound_chip chip;
    cok_sound_chip_init(&chip);
    cok_sound_chip_write(&chip, 0x80 | 0x0e); /* tone 0 = 0x0fe (254) */
    cok_sound_chip_write(&chip, 0x0f);
    CHECK(chip.reg[0] == 0xfe && chip.period[0] == 254);
    cok_sound_chip_write(&chip, 0x90); /* volume 0, full */
    unsigned toggles = 0;
    uint8_t last = chip.output[0];
    for (int i = 0; i < 223722; ++i) { /* a second */
        cok_sound_chip_step(&chip);
        if (chip.output[0] != last) ++toggles;
        last = chip.output[0];
    }
    /* 3,579,545 / (32 * 254) = 440.4 Hz: 881 toggles. */
    CHECK(toggles == 880 || toggles == 881);
    cok_sound_chip_write(&chip, 0xa0); /* tone 1 = 0 */
    cok_sound_chip_write(&chip, 0x00);
    CHECK(chip.period[1] == 0x400);
    /* A data byte goes to the register latched last (tone 1's high bits). */
    cok_sound_chip_write(&chip, 0x3f);
    CHECK(chip.reg[2] == 0x3f0 && chip.period[1] == 0x3f0);
    /* Tone 2's change moves the noise when it runs at tone 2's rate. */
    cok_sound_chip_write(&chip, 0xe7);
    CHECK(chip.period[3] == 2 * chip.period[2]);
    cok_sound_chip_write(&chip, 0xc5);
    cok_sound_chip_write(&chip, 0x01);
    CHECK(chip.period[2] == 0x15 && chip.period[3] == 0x2a);
}

/* The noise: a 16-bit register fed back at bit 15 from bits 1 and 5
 * (XNOR for white noise, bit 1 alone for periodic), shifted every 32, 64
 * or 128 steps; reset to 0x8000 only when the white/periodic bit changes,
 * so that the effects driver's rewriting it each tick does not. */
static void test_chip_noise(void)
{
    cok_sound_chip chip;
    cok_sound_chip_init(&chip);
    CHECK(chip.rng == 0x8000);
    cok_sound_chip_write(&chip, 0xe4); /* white, N/512 */
    CHECK(chip.period[3] == 32 && chip.rng == 0x8000);
    uint16_t rng = 0x8000;
    for (int shift = 0; shift < 200; ++shift) {
        for (int k = 0; k < 32; ++k) cok_sound_chip_step(&chip);
        bool tap1 = rng & 2, tap2 = rng & 0x20;
        rng = (uint16_t)(rng >> 1 | (tap1 == tap2 ? 0x8000 : 0));
        CHECK(chip.rng == rng && chip.output[3] == (rng & 1));
    }
    cok_sound_chip_write(&chip, 0xe4); /* the same mode: no reset */
    CHECK(chip.rng == rng);
    cok_sound_chip_write(&chip, 0xe1); /* periodic, N/1024: reset */
    CHECK(chip.rng == 0x8000 && chip.period[3] == 64);
    rng = 0x8000;
    unsigned pulses = 0;
    for (int shift = 0; shift < 150; ++shift) {
        for (int k = 0; k < 64; ++k) cok_sound_chip_step(&chip);
        rng = (uint16_t)(rng >> 1 | (rng & 2 ? 0x8000 : 0));
        CHECK(chip.rng == rng && chip.output[3] == (rng & 1));
        pulses += rng & 1;
    }
    /* Periodic: the bit fed back from bit 1 comes round every 15 shifts. */
    CHECK(pulses == 10);
    cok_sound_chip_write(&chip, 0xe2);
    CHECK(chip.period[3] == 128);
}

/* Attenuation in 2 dB steps from 8191, 15 silent. */
static void test_volumes(void)
{
    for (unsigned k = 0; k < 15; ++k) {
        double expected = 8191.0 * pow(10.0, -(double)k / 10.0);
        CHECK(fabs(cok_sound_volume(k) - expected) <= 0.5);
    }
    CHECK(cok_sound_volume(15) == 0);
    cok_sound_chip chip;
    cok_sound_chip_init(&chip);
    CHECK(cok_sound_chip_level(&chip) == 0); /* every voice off at first */
    cok_sound_chip_write(&chip, 0x93);
    chip.output[0] = 1;
    CHECK(cok_sound_chip_level(&chip) == cok_sound_volume(3));
}

/* Rising crossings of zero in a run of samples. */
static unsigned crossings(const int16_t *samples, size_t n)
{
    unsigned count = 0;
    for (size_t i = 1; i < n; ++i)
        if (samples[i - 1] < 0 && samples[i] >= 0) ++count;
    return count;
}

/* Rendered: a Tandy voice at 440 Hz, the speaker at 440 Hz (PIT channel 2
 * at 2712), silence with the voices off and the speaker's bit clear. */
static void test_render(void)
{
    static int16_t samples[COK_SOUND_RATE];
    trace t;
    setup(COK_SOUND_TANDY, &t);
    cok_sound_out(&s, 0xc0, 0x8e);
    cok_sound_out(&s, 0xc0, 0x0f);
    cok_sound_out(&s, 0xc0, 0x90);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    unsigned n = crossings(samples + 4410, COK_SOUND_RATE - 4410);
    CHECK(n >= 394 && n <= 398); /* 440.4 Hz over 0.9 s */
    int16_t peak = 0;
    for (size_t i = 4410; i < COK_SOUND_RATE; ++i) if (samples[i] > peak) peak = samples[i];
    CHECK(peak > 3000 && peak < 5000); /* half of 8191 each side once the DC is gone */
    cok_sound_out(&s, 0xc0, 0x9f);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    for (size_t i = 22050; i < COK_SOUND_RATE; ++i) CHECK(samples[i] == 0);

    setup(COK_SOUND_SPEAKER, &t);
    cok_sound_out(&s, 0x43, 0xb6);
    cok_sound_out(&s, 0x42, 2712 & 0xff);
    cok_sound_out(&s, 0x42, 2712 >> 8);
    cok_sound_out(&s, 0x61, 3);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    n = crossings(samples + 4410, COK_SOUND_RATE - 4410);
    CHECK(n >= 394 && n <= 398); /* 1,193,182 / 2712 = 440 Hz */
    /* A control word for channel 2 holds its output high until a count
     * comes, the old one forgotten. */
    cok_sound_out(&s, 0x43, 0xb6);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    CHECK(crossings(samples + 4410, COK_SOUND_RATE - 4410) == 0);
    /* An even count: as many PIT clocks high as low (1,193,182 / 400). */
    cok_sound_out(&s, 0x42, 400 & 0xff);
    cok_sound_out(&s, 0x42, 400 >> 8);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    n = crossings(samples + 4410, COK_SOUND_RATE - 4410);
    CHECK(n >= 2683 && n <= 2686); /* 2,983 Hz over 0.9 s */
    cok_sound_out(&s, 0x42, 2712 & 0xff);
    cok_sound_out(&s, 0x42, 2712 >> 8);
    /* The gate on, the speaker's bit off: silence. */
    cok_sound_out(&s, 0x61, 1);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    for (size_t i = 22050; i < COK_SOUND_RATE; ++i) CHECK(samples[i] == 0);
    cok_sound_out(&s, 0x61, 3);
    /* The speaker's sound only reaches a speaker; the chip's writes do not. */
    cok_sound_out(&s, 0x61, 0);
    cok_sound_out(&s, 0xc0, 0x8e);
    cok_sound_out(&s, 0xc0, 0x0f);
    cok_sound_out(&s, 0xc0, 0x90);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    for (size_t i = 22050; i < COK_SOUND_RATE; ++i) CHECK(samples[i] == 0);
    /* Gate low: the output held high, no wave. */
    cok_sound_out(&s, 0x61, 2);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    CHECK(crossings(samples + 4410, COK_SOUND_RATE - 4410) == 0);
    /* The volume scales the samples. */
    setup(COK_SOUND_TANDY, &t);
    s.volume = 128;
    cok_sound_out(&s, 0xc0, 0x8e);
    cok_sound_out(&s, 0xc0, 0x0f);
    cok_sound_out(&s, 0xc0, 0x90);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    int16_t half = 0;
    for (size_t i = 4410; i < COK_SOUND_RATE; ++i) if (samples[i] > half) half = samples[i];
    CHECK(abs(half - peak / 2) <= 2);
}

/* The title's music and a sound or two, rendered in one go or in pieces of
 * any size, give the same samples. */
static void test_split(void)
{
    enum { N = 3 * COK_SOUND_RATE };
    static int16_t whole[N], pieces[N];
    static const cok_sound_device devices[] = {COK_SOUND_TANDY, COK_SOUND_SPEAKER, COK_SOUND_ADLIB};
    for (int pass = 0; pass < 3; ++pass) {
        trace t;
        setup(devices[pass], &t);
        cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
        cok_sound_render(&s, whole, N / 2);
        cok_sound_call_at(&s, COK_SOUND_MUSIC_END, 0);
        cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
        cok_sound_call_at(&s, COK_SOUND_COMMAND, 6);
        cok_sound_render(&s, whole + N / 2, N - N / 2);
        bool sounding = false;
        for (size_t i = 0; i < N; ++i) sounding |= whole[i] != 0;
        CHECK(sounding);

        setup(devices[pass], &t);
        cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
        size_t at = 0, size = 1;
        while (at < N / 2) {
            size_t n = size < N / 2 - at ? size : N / 2 - at;
            cok_sound_render(&s, pieces + at, n);
            at += n;
            size = size * 7 % 1013 + 1;
        }
        cok_sound_call_at(&s, COK_SOUND_MUSIC_END, 0);
        cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
        cok_sound_call_at(&s, COK_SOUND_COMMAND, 6);
        while (at < N) {
            size_t n = size < N - at ? size : N - at;
            cok_sound_render(&s, pieces + at, n);
            at += n;
            size = size * 5 % 997 + 1;
        }
        CHECK(memcmp(whole, pieces, sizeof whole) == 0);
    }
}

/* The AdLib's chip through the render: a carrier at A (0x244, block 4:
 * 580 * 49,716 / 2^16 = 440.0 Hz, the chip's sample clock a quarter of the
 * crystal over 72) rising through zero 396 times in 0.9 s; and the title's
 * first 2 seconds, sample for sample (an FNV-1a digest). */
static void test_adlib_render(void)
{
    static int16_t samples[2 * COK_SOUND_RATE];
    static const uint8_t voice[][2] = {{0x20, 0x20}, {0x40, 0x3f}, {0x23, 0x21}, {0x43, 0x00},
                                       {0x63, 0xf0}, {0x83, 0x00}, {0xc0, 0x01}, {0xa0, 0x44},
                                       {0xb0, 0x32}};
    trace t;
    setup(COK_SOUND_ADLIB, &t);
    for (size_t i = 0; i < sizeof voice / sizeof *voice; ++i) {
        cok_sound_out(&s, 0x388, voice[i][0]);
        cok_sound_out(&s, 0x389, voice[i][1]);
    }
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    unsigned n = crossings(samples + 4410, COK_SOUND_RATE - 4410);
    CHECK(n >= 395 && n <= 397);
    setup(COK_SOUND_ADLIB, &t);
    cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
    cok_sound_render(&s, samples, 2 * COK_SOUND_RATE);
    uint32_t digest = 0x811c9dc5u;
    int16_t peak = 0;
    for (size_t i = 0; i < 2 * COK_SOUND_RATE; ++i) {
        digest = (digest ^ (uint8_t)samples[i]) * 0x01000193u;
        digest = (digest ^ (uint8_t)((uint16_t)samples[i] >> 8)) * 0x01000193u;
        if (samples[i] > peak) peak = samples[i];
    }
    CHECK(peak > 1000 && digest == 0xafb9a118u);
}

/* The title on the AdLib: about as loud as on the Tandy (the RMS of its
 * first 10 seconds within a quarter), never clipped. */
static void test_adlib_level(void)
{
    enum { N = 10 * COK_SOUND_RATE };
    static int16_t samples[N];
    double rms[2];
    for (int pass = 0; pass < 2; ++pass) {
        trace t;
        setup(pass == 0 ? COK_SOUND_TANDY : COK_SOUND_ADLIB, &t);
        cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
        cok_sound_render(&s, samples, N);
        double sum = 0;
        for (size_t i = 0; i < N; ++i) {
            sum += (double)samples[i] * samples[i];
            CHECK(samples[i] > -32768 && samples[i] < 32767);
        }
        rms[pass] = sqrt(sum / N);
    }
    CHECK(rms[1] > 500 && rms[1] / rms[0] > 0.75 && rms[1] / rms[0] < 1.33);
}

/* Without MIDI.DAX or SOUND.DAX: no music, the effects all the same. */
static void test_missing_files(void)
{
    cok_sound_free(&s);
    cok_sound_free(&s);
    cok_sound_init(&s, COK_SOUND_TANDY);
    CHECK(!cok_sound_load(&s, &cok_rules_champions, "no-such-directory"));
    CHECK(strstr(s.music_error, "MIDI.DAX") != NULL);
    CHECK(!s.songs_game);
    /* A game with songs, without MUSIC.DAX: no song, its effects. */
    cok_sound_free(&s);
    cok_sound_init(&s, COK_SOUND_TANDY);
    CHECK(!cok_sound_load(&s, &cok_rules_death_knights, "no-such-directory"));
    CHECK(s.songs_game && strstr(s.music_error, "MUSIC.DAX") != NULL);
    cok_sound_call_at(&s, COK_SOUND_MUSIC, 1);
    CHECK(!s.songs.playing && s.isr == COK_SOUND_BIOS);
    cok_sound_call_at(&s, COK_SOUND_MUSIC_END, 0);
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 6);
    CHECK(s.installed && s.isr == COK_SOUND_FX);
    static int16_t samples[COK_SOUND_RATE / 2];
    cok_sound_render(&s, samples, COK_SOUND_RATE / 2);
    bool sounding = false;
    for (size_t i = 0; i < COK_SOUND_RATE / 2; ++i) sounding |= samples[i] != 0;
    CHECK(sounding);
    cok_sound_free(&s);
}

/* The devices KRYNN.CFG names that are not ported (tests/test_config.c
 * reads the file): CMS and MT-32; the AdLib's music, but not Death
 * Knights'. */
static void test_devices(void)
{
    /* CMS and MT-32: the effects on the speaker, no music. */
    for (int d = COK_SOUND_CMS; d <= COK_SOUND_ROLAND; ++d) {
        cok_sound_free(&s);
        cok_sound_init(&s, (cok_sound_device)d);
        CHECK(s.hardware == COK_SOUND_SPEAKER && s.device == d);
        CHECK(!cok_sound_load(&s, &cok_rules_champions, assets) && strstr(s.music_error,
                              "not ported") != NULL);
        char text[100];
        CHECK(!cok_sound_music_unported(&s, &cok_rules_champions, text, sizeof text));
        cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
        CHECK(cok_sound_music_unported(&s, &cok_rules_champions, text, sizeof text));
        CHECK(strstr(text, cok_sound_device_name((cok_sound_device)d)) != NULL);
        CHECK(s.isr == COK_SOUND_BIOS);
        cok_sound_call_at(&s, COK_SOUND_MUSIC_END, 0);
        cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
        cok_sound_call_at(&s, COK_SOUND_COMMAND, 7);
        static int16_t samples[COK_SOUND_RATE / 2];
        cok_sound_render(&s, samples, COK_SOUND_RATE / 2);
        bool sounding = false;
        for (size_t i = 0; i < COK_SOUND_RATE / 2; ++i) sounding |= samples[i] != 0;
        CHECK(sounding); /* the speaker's sound 6 */
    }
    cok_sound_free(&s);
    cok_sound_init(&s, COK_SOUND_TANDY);
    CHECK(cok_sound_load(&s, &cok_rules_champions, assets));
    cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
    char text[100];
    CHECK(!cok_sound_music_unported(&s, &cok_rules_champions, text, sizeof text));
    /* The AdLib: record 3, its music ported; the effects on the speaker. */
    cok_sound_free(&s);
    cok_sound_init(&s, COK_SOUND_ADLIB);
    CHECK(s.hardware == COK_SOUND_ADLIB && s.device == COK_SOUND_ADLIB);
    CHECK(cok_sound_load(&s, &cok_rules_champions, assets) && s.driver_size == 2151);
    cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
    CHECK(!cok_sound_music_unported(&s, &cok_rules_champions, text, sizeof text));
    CHECK(s.isr == COK_SOUND_TITLE);
    cok_sound_call_at(&s, COK_SOUND_MUSIC_END, 0);
    cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 7);
    CHECK(s.isr == COK_SOUND_FX && s.fx[0x156] == 1);
    /* The DOS clock: as fast as real time with Champions' drivers. */
    CHECK(cok_sound_clock_speed(&s) == 1);
    cok_sound_call_at(&s, COK_SOUND_MUSIC, 0);
    CHECK(s.isr == COK_SOUND_TITLE && cok_sound_clock_speed(&s) == 1);
    /* Death Knights' songs: tests/test_songs.c. */
    cok_sound_free(&s);
    cok_sound_init(&s, COK_SOUND_NONE);
    CHECK(s.hardware == COK_SOUND_TANDY);
    CHECK(strcmp(cok_sound_device_name(COK_SOUND_SPEAKER), "PC") == 0);
    CHECK(strcmp(cok_sound_device_name(COK_SOUND_BLASTER), "Sound Blaster") == 0);
    CHECK(strcmp(cok_sound_device_name(COK_SOUND_ROLAND_BLASTER), "MT-32 and Sound Blaster") == 0);
}

/* Dark Queen's sound (54a3). Its files are DQKAssets's: each test that needs them
 * is skipped, with a line, where they are not there. */

#define DQK_DISK1 "DQKAssets/DISK1"

typedef struct {
    uint16_t port;
    uint8_t value;
} port_write;

typedef struct {
    port_write w[8192];
    size_t n;
} port_trace;

static void port_traced(void *context, uint16_t port, uint8_t value)
{
    port_trace *t = context;
    if (t->n < sizeof t->w / sizeof *t->w) {
        t->w[t->n].port = port;
        t->w[t->n].value = value;
        ++t->n;
    }
}

static bool queen_have_files(const char *test)
{
    struct stat st;
    if (stat(DQK_DISK1 "/ADDQ1.XMI", &st) == 0) return true;
    printf("sound: %s skipped (no DQKAssets)\n", test);
    return false;
}

/* The sound of a device, loaded for Dark Queen, its writes traced into t. */
static bool queen_load_device(cok_sound_device device, port_trace *t)
{
    cok_sound_free(&s);
    cok_sound_init(&s, device);
    memset(t, 0, sizeof *t);
    s.trace = port_traced;
    s.trace_context = t;
    return cok_sound_load(&s, &cok_rules_dark_queen, "DQKAssets");
}

static bool all_zero(const int16_t *samples, size_t n)
{
    for (size_t i = 0; i < n; ++i)
        if (samples[i] != 0) return false;
    return true;
}

/* Rows of 54a3's table: the hardware, the digital effects, the speaker's music,
 * the Tandy, the driver open, and the music's file. */
static void test_queen_devices(void)
{
    if (!queen_have_files("test_queen_devices")) return;
    static const struct {
        cok_sound_device device, hardware;
        bool digital, speaker_music, tandy, open, music;
    } rows[] = {
        {COK_SOUND_CMS, COK_SOUND_SPEAKER, false, false, false, false, false},
        {COK_SOUND_SPEAKER, COK_SOUND_SPEAKER, false, true, false, true, true},
        {COK_SOUND_TANDY, COK_SOUND_TANDY, false, false, true, true, true},
        {COK_SOUND_ADLIB, COK_SOUND_ADLIB, false, false, false, true, true},
        {COK_SOUND_BLASTER, COK_SOUND_ADLIB, true, false, false, true, true},
        {COK_SOUND_ROLAND, COK_SOUND_SPEAKER, false, false, false, true, false},
        {COK_SOUND_ROLAND_BLASTER, COK_SOUND_SPEAKER, true, false, false, true, false},
        {COK_SOUND_NONE, COK_SOUND_SPEAKER, false, false, false, false, false},
    };
    static port_trace t;
    for (size_t i = 0; i < sizeof rows / sizeof *rows; ++i) {
        bool ok = queen_load_device(rows[i].device, &t);
        CHECK(s.hardware == rows[i].hardware);
        CHECK(s.queen.digital == rows[i].digital);
        CHECK(s.queen.speaker_music == rows[i].speaker_music);
        CHECK(s.queen.tandy == rows[i].tandy);
        CHECK(s.queen.open == rows[i].open && s.ail.open == rows[i].music);
        /* The MT-32 rows have has_music too: a song waits for an effect there. */
        CHECK(s.queen.has_music == rows[i].open);
        if (rows[i].device == COK_SOUND_NONE || rows[i].device == COK_SOUND_CMS) {
            /* Nothing to say, nothing written, no effects. */
            CHECK(ok && t.n == 0 && s.music_error[0] == '\0' && !s.queen.has_effects);
        } else if (!rows[i].music) {
            /* The MT-32 is not ported: its effects are, its music is not. */
            CHECK(!ok && strstr(s.music_error, "MT-32") != NULL && s.queen.has_effects);
        } else {
            CHECK(ok && s.music_error[0] == '\0' && s.queen.has_effects);
        }
    }
    cok_sound_free(&s);
}

/* 2023:0006's start-up timer (1fd3:000b): 36 00 00, 36 01 40, then the driver's
 * 36 d7 26 (9943, 120 services a second); the game's clock 1e56:0006. */
static void test_queen_timer(void)
{
    if (!queen_have_files("test_queen_timer")) return;
    static port_trace t;
    CHECK(queen_load_device(COK_SOUND_BLASTER, &t));
    static const uint8_t timer[9] = {0x36, 0x00, 0x00, 0x36, 0x01, 0x40, 0x36, 0xd7, 0x26};
    size_t k = 0;
    for (size_t i = 0; i < t.n; ++i)
        if (t.w[i].port == 0x43 || t.w[i].port == 0x40) {
            CHECK(k < 9 && t.w[i].value == timer[k]);
            ++k;
        }
    CHECK(k == 9);
    /* The drivers' order (1e56:0006): the timer, the music's (the AdLib's ports),
     * its rate, the effects' (the Sound Blaster's). */
    size_t adlib = t.n, rate = 0, blaster = t.n;
    for (size_t i = t.n; i-- > 0;) {
        if (t.w[i].port == 0x388) adlib = i;
        if (t.w[i].port == 0x22c) blaster = i;
        if (t.w[i].port == 0x40 && rate == 0) rate = i;
    }
    CHECK(5 < adlib && adlib < rate && rate < blaster && blaster < t.n);
    CHECK(s.pit0 == 9943 && cok_sound_clock_speed(&s) == 1);
    /* A second of samples: 120 ticks of 119,316 clocks each. */
    static int16_t samples[COK_SOUND_RATE];
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 0x20);
    uint64_t before = s.next_tick;
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    CHECK((s.next_tick - before) / 119316 == 120);
    cok_sound_free(&s);
}

/* The songs: 0x20 plays, 0xff stops, 0x22 is the second file's second sequence. */
static void test_queen_song(void)
{
    if (!queen_have_files("test_queen_song")) return;
    static port_trace t;
    static int16_t samples[COK_SOUND_RATE];
    CHECK(queen_load_device(COK_SOUND_BLASTER, &t));
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 0x20);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    CHECK(!all_zero(samples, COK_SOUND_RATE) && cok_ail_playing(&s.ail));
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 0xff);
    cok_sound_render(&s, samples, COK_SOUND_RATE);
    CHECK(!cok_ail_playing(&s.ail) && all_zero(samples + COK_SOUND_RATE / 2, COK_SOUND_RATE / 2));
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 0x22);
    CHECK(s.queen.song == 1 && cok_ail_playing(&s.ail));
    cok_sound_free(&s);
}

/* The effect 6 (effect 3, 0.6104 s) on the Sound Blaster waits for the one
 * playing; a call not waiting cuts it and starts again. */
static void test_queen_waits(void)
{
    if (!queen_have_files("test_queen_waits")) return;
    static port_trace t;
    static int16_t samples[COK_SOUND_RATE];
    CHECK(queen_load_device(COK_SOUND_BLASTER, &t));
    CHECK(cok_sound_call_wait(&s, COK_SOUND_COMMAND, 6) == 0);
    CHECK(cok_sound_call_wait(&s, COK_SOUND_COMMAND, 6) == 611);
    cok_sound_render(&s, samples, 26945); /* 611 ms */
    CHECK(cok_sound_call_wait(&s, COK_SOUND_COMMAND, 6) == 0);
    CHECK(cok_ailfx_playing(&s.ailfx) && cok_ailfx_left_ms(&s, &s.ailfx) == 611);
    cok_sound_render(&s, samples, 10000);
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 6);
    CHECK(cok_ailfx_left_ms(&s, &s.ailfx) == 611);
    cok_sound_free(&s);
    /* The speaker's effects: the song's driver stands still while one plays (10d7:10f6). */
    CHECK(queen_load_device(COK_SOUND_ADLIB, &t));
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 6);
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 0x20);
    size_t at = s.ail.at;
    cok_sound_render(&s, samples, 26000);
    CHECK(cok_ailfx_playing(&s.ailfx) && s.ail.at == at);
    cok_sound_render(&s, samples, 4410);
    CHECK(!cok_ailfx_playing(&s.ailfx) && s.ail.at > at);
    cok_sound_free(&s);
}

/* The beep holds 69 ms: 5 ticks of two notes, then their end to the 6th tick. */
static void test_queen_beep(void)
{
    if (!queen_have_files("test_queen_beep")) return;
    static const cok_sound_device devices[] = {
        COK_SOUND_CMS,     COK_SOUND_SPEAKER, COK_SOUND_TANDY, COK_SOUND_ADLIB,
        COK_SOUND_BLASTER, COK_SOUND_ROLAND,  COK_SOUND_ROLAND_BLASTER, COK_SOUND_NONE,
    };
    static port_trace t;
    static int16_t samples[COK_SOUND_RATE];
    for (size_t i = 0; i < sizeof devices / sizeof *devices; ++i) {
        queen_load_device(devices[i], &t);
        CHECK(cok_sound_call_wait(&s, COK_SOUND_BEEP, 0) == 69);
        cok_sound_render(&s, samples, 3042);
        CHECK(cok_sound_call_wait(&s, COK_SOUND_BEEP, 0) == 14);
        cok_sound_render(&s, samples, 618);
        CHECK(cok_sound_call_wait(&s, COK_SOUND_BEEP, 0) == 0);
        /* The speaker's note 0x712 (its count 12 07) is written, the Tandy's
         * channel 2 is not a 0x42 write. */
        size_t k = 0;
        bool high = false;
        for (size_t j = 0; j < t.n; ++j)
            if (t.w[j].port == 0x42) {
                CHECK(k < 2 && t.w[j].value == (k == 0 ? 0x12 : 0x07));
                ++k;
                high = high || k == 2;
            }
        CHECK(k == 2 && high);
        cok_sound_free(&s);
    }
}

/* The calls that do nothing in Dark Queen's game: no write at all. */
static void test_queen_other_calls(void)
{
    if (!queen_have_files("test_queen_other_calls")) return;
    static port_trace t;
    CHECK(queen_load_device(COK_SOUND_BLASTER, &t));
    static const cok_sound_call calls[] = {
        COK_SOUND_INSTALL, COK_SOUND_OVERLAY, COK_SOUND_OVERLAY_END, COK_SOUND_RECORD,
        COK_SOUND_CTRL_S,  COK_SOUND_CTRL_U,  COK_SOUND_MUSIC,       COK_SOUND_MUSIC_END,
    };
    t.n = 0;
    for (size_t i = 0; i < sizeof calls / sizeof *calls; ++i) {
        CHECK(cok_sound_call_wait(&s, calls[i], 0) == 0);
        cok_sound_call_at(&s, calls[i], 0);
    }
    CHECK(t.n == 0);
    cok_sound_free(&s);
}

/* A folder without the files: the load fails and names the song; every call is
 * carried out without a crash; with only SFXDQ.VOC in it the effects are loaded. */
static void test_queen_missing(void)
{
    if (!queen_have_files("test_queen_missing")) return;
    char dir[512], from[512], to[600];
    CHECK(test_temp_dir(dir, sizeof dir, "cok-sound-queen") != NULL);
    cok_sound_free(&s);
    cok_sound_init(&s, COK_SOUND_BLASTER);
    CHECK(!cok_sound_load(&s, &cok_rules_dark_queen, dir));
    CHECK(strstr(s.music_error, "ADDQ1.XMI") != NULL);
    CHECK(!s.queen.has_music && !s.queen.has_effects);
    static int16_t samples[4410];
    for (unsigned n = 0; n <= 0x29; ++n) {
        cok_sound_call_wait(&s, COK_SOUND_COMMAND, n);
        cok_sound_call_at(&s, COK_SOUND_COMMAND, n);
    }
    for (unsigned n = 0x20; n <= 0x27; ++n) cok_sound_call_at(&s, COK_SOUND_COMMAND, n);
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 0xff);
    cok_sound_render(&s, samples, 4410);
    cok_sound_free(&s);
    /* SFXDQ.VOC alone: its copy in the folder. */
    snprintf(from, sizeof from, "%s/SFXDQ.VOC", DQK_DISK1);
    snprintf(to, sizeof to, "%s/SFXDQ.VOC", dir);
    FILE *in = fopen(from, "rb"), *out = fopen(to, "wb");
    CHECK(in != NULL && out != NULL);
    char buffer[4096];
    size_t got;
    while ((got = fread(buffer, 1, sizeof buffer, in)) > 0)
        CHECK(fwrite(buffer, 1, got, out) == got);
    fclose(in);
    fclose(out);
    cok_sound_init(&s, COK_SOUND_BLASTER);
    CHECK(!cok_sound_load(&s, &cok_rules_dark_queen, dir));
    CHECK(s.queen.has_effects && !s.queen.has_music && s.queen.digital);
    cok_sound_free(&s);
    CHECK(unlink(to) == 0);
    CHECK(rmdir(dir) == 0);
}

/* QUIT: the song and the effect are silent after; a second free is harmless. */
static void test_queen_quit(void)
{
    if (!queen_have_files("test_queen_quit")) return;
    static port_trace t;
    static int16_t samples[COK_SOUND_RATE];
    CHECK(queen_load_device(COK_SOUND_BLASTER, &t));
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 0x20);
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 6);
    cok_sound_render(&s, samples, 10000);
    CHECK(cok_ail_playing(&s.ail) && cok_ailfx_playing(&s.ailfx));
    cok_sound_call_at(&s, COK_SOUND_QUIT, 0);
    /* The output's coupling capacitor settles the cut sound in its first few
     * samples (at most 21 of 32,767, measured); after 10 ms it is silent. */
    cok_sound_render(&s, samples, 4410);
    CHECK(all_zero(samples + 441, 4410 - 441) && !cok_ail_playing(&s.ail));
    cok_sound_free(&s);
    /* Freed: the drivers keep no pointer into the files (a load after it reads new ones). */
    CHECK(s.ail.xmi == NULL && s.ail.timbres == NULL && !s.ail.open && !s.ailfx.used);
    cok_sound_free(&s);
}

/* The other games' waits: none, and the call is carried out as cok_sound_call_at
 * carries it out. */
static void test_other_games_wait(void)
{
    trace at, wait;
    setup(COK_SOUND_TANDY, &at);
    cok_sound_call_at(&s, COK_SOUND_INSTALL, 0);
    cok_sound_call_at(&s, COK_SOUND_COMMAND, 6);
    CHECK(at.writes > 0);
    setup(COK_SOUND_TANDY, &wait);
    CHECK(cok_sound_call_wait(&s, COK_SOUND_INSTALL, 0) == 0);
    CHECK(cok_sound_call_wait(&s, COK_SOUND_COMMAND, 6) == 0);
    CHECK(wait.digest == at.digest && wait.writes == at.writes);
    cok_sound_free(&s);
}

int main(void)
{
    test_devices();
    test_image();
    test_scenarios();
    test_first_ticks();
    test_ctrl_s();
    test_timer();
    test_chip_tone();
    test_chip_noise();
    test_volumes();
    test_render();
    test_split();
    test_adlib_render();
    test_adlib_level();
    test_missing_files();
    test_queen_devices();
    test_queen_timer();
    test_queen_song();
    test_queen_waits();
    test_queen_beep();
    test_queen_other_calls();
    test_queen_missing();
    test_queen_quit();
    test_other_games_wait();
    cok_sound_free(&s);
    puts("sound: ok");
    return 0;
}
