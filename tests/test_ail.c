/* The AdLib music driver's voices (src/ail.c, ADLIB.ADV's lower half): its
 * port writes against the original's, recorded in an 8086 emulator
 * (tests/test_ail_data.h: the scenarios of made-up and shipped runs, and the
 * digests of the original's writes), and the Tandy's and the speaker's
 * (src/ail.c, 54c3: their tables, their messages, their volume, and how they
 * sound); the instruments of INSTR.AD, every one played; the opening and closing (START, FNUM, 502 and 490 writes, the
 * rate); the notes' writes; the songs (their ends, play, volume, stop, the
 * sound they render); and the cited stops. Skipped, saying so, without
 * DQKAssets/. `build/test_ail TITLE` prints one scenario's writes, to diff
 * against the original's (docs/sound.md, Dark Queen's music). */

#include "ail.h"
#include "sound.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

typedef struct {
    char op;
    uint16_t a, b, c;
} ail_step;

typedef struct {
    const char *name;
    cok_ail_driver driver;
    bool songs;
    const ail_step *steps;
    size_t count;
    uint32_t digest;
    unsigned writes;
} ail_scenario;

#include "test_ail_data.h"

static const char *const instruments = "DQKAssets/DISK1/INSTR.AD";
static uint8_t *timbres;
static size_t timbres_size;

/* ADDQ1-3.XMI (0-2), TYDQ1-3.XMI (3-5), PCDQ1-3.XMI (6-8), read once: the
 * scenario of a driver takes its base (0, 3, 6) and its file's number. */
static const char *const songs_path[9] = {
    "DQKAssets/DISK1/ADDQ1.XMI", "DQKAssets/DISK1/ADDQ2.XMI", "DQKAssets/DISK1/ADDQ3.XMI",
    "DQKAssets/DISK1/TYDQ1.XMI", "DQKAssets/DISK1/TYDQ2.XMI", "DQKAssets/DISK1/TYDQ3.XMI",
    "DQKAssets/DISK1/PCDQ1.XMI", "DQKAssets/DISK1/PCDQ2.XMI", "DQKAssets/DISK1/PCDQ3.XMI"};
static uint8_t *songs_file[9];
static size_t songs_size[9];
static unsigned songs_base;
/* The file an 'L' step named, the next 'P' plays. */
static const uint8_t *pending_xmi;
static size_t pending_size;

static cok_sound sound;
static cok_ail ail;

static void traced(void *context, uint16_t port, uint8_t value);

/* The sound for a driver's hardware, reset (cok_sound_init clears the trace). */
static cok_sound_device hardware_of(cok_ail_driver driver)
{
    switch (driver) {
    case COK_AIL_TANDY: return COK_SOUND_TANDY;
    case COK_AIL_SPEAKER: return COK_SOUND_SPEAKER;
    case COK_AIL_ADLIB: return COK_SOUND_ADLIB;
    }
    CHECK(!"no driver");
    return COK_SOUND_NONE;
}

static void setup(cok_sound_device hardware)
{
    cok_sound_init(&sound, hardware);
    sound.trace = traced;
    sound.trace_context = NULL;
}

/* Every write of the run: its digest (FNV-1a, with the 0xee marks), the
 * count, and the first ones, for the checks of one step. */
#define CAPTURE 4096
static uint32_t digest;
static unsigned writes;
static uint16_t captured_port[CAPTURE];
static uint8_t captured_value[CAPTURE];
static unsigned captured;
static bool printing;
static int print_step;
static char print_op;
static unsigned print_tick;

static void feed(uint8_t b)
{
    digest = (digest ^ b) * 0x01000193u;
}

static void traced(void *context, uint16_t port, uint8_t value)
{
    (void)context;
    feed((uint8_t)port);
    feed((uint8_t)(port >> 8));
    feed(value);
    if (captured < CAPTURE) {
        captured_port[captured] = port;
        captured_value[captured] = value;
        ++captured;
    }
    if (printing) printf("%d %c %u %x %02x\n", print_step, print_op, print_tick, (unsigned)port, value);
    ++writes;
}

static void reset_run(void)
{
    digest = 0x811c9dc5u;
    writes = 0;
    captured = 0;
}

/* The mark after each service or step (0xee). */
static void mark(void)
{
    feed(0xee);
}

static void clear_captured(void)
{
    captured = 0;
}

/* A step: L names the file the next P takes (0-2 ADDQ1-3.XMI, 3 and up the
 * made-up ones); P plays (sequence a, volume b); T serves a times (each
 * with its mark); V volume(a); X stop; I, M, C as before. */
static void run_step(const ail_step *st)
{
    switch (st->op) {
    case 'L':
        if (st->a < 3) {
            pending_xmi = songs_file[songs_base + st->a];
            pending_size = songs_size[songs_base + st->a];
        } else {
            pending_xmi = ail_made[st->a - 3];
            pending_size = ail_made_size[st->a - 3];
        }
        break;
    case 'I': cok_ail_install(&ail, st->a, st->b); break;
    case 'M': cok_ail_message(&sound, &ail, st->a, st->b, st->c); break;
    case 'P': cok_ail_play(&sound, &ail, pending_xmi, pending_size, st->a, st->b); break;
    case 'T':
        for (unsigned n = 0; n < st->a; ++n) {
            print_tick = n;
            cok_ail_service(&sound, &ail);
            mark();
        }
        break;
    case 'V': cok_ail_volume(&sound, &ail, st->a); break;
    case 'X': cok_ail_stop(&sound, &ail); break;
    case 'C': cok_ail_close(&sound, &ail); break;
    default: CHECK(!"a step not known");
    }
}

/* A scenario: the open, then its steps; each has its mark, but L and T
 * (each service its own). */
static void run_scenario(const ail_scenario *sc)
{
    setup(hardware_of(sc->driver));
    songs_base = sc->driver == COK_AIL_ADLIB ? 0 : sc->driver == COK_AIL_TANDY ? 3 : 6;
    reset_run();
    print_step = -1;
    print_op = 'O';
    print_tick = 0;
    cok_ail_open(&sound, &ail, sc->driver, timbres, timbres_size);
    mark();
    for (size_t k = 0; k < sc->count; ++k) {
        print_step = (int)k;
        print_op = sc->steps[k].op;
        print_tick = 0;
        run_step(&sc->steps[k]);
        if (sc->steps[k].op != 'L' && sc->steps[k].op != 'T') mark();
    }
    printing = false;
}

static const ail_scenario *scenario(const char *name)
{
    for (size_t i = 0; i < sizeof ail_scenarios / sizeof *ail_scenarios; ++i) {
        if (strcmp(ail_scenarios[i].name, name) == 0) return &ail_scenarios[i];
    }
    CHECK(!"no such scenario");
    return NULL;
}

/* The writes since the last clear, against a spec of "reg<value" pairs in
 * hex (each one two port writes, 0x388 then 0x389); "" for none. */
static void expect(const char *what, const char *spec)
{
    enum { PAIRS = 64 };
    unsigned reg_of[PAIRS], value_of[PAIRS], n = 0;
    const char *p = spec;
    for (;;) {
        while (*p == ' ') ++p;
        if (*p == '\0') break;
        char *end;
        unsigned long r = strtoul(p, &end, 16);
        CHECK(*end == '<' && n < PAIRS);
        unsigned long v = strtoul(end + 1, &end, 16);
        reg_of[n] = (unsigned)r;
        value_of[n] = (unsigned)v;
        ++n;
        p = end;
    }
    bool same = captured == 2 * n;
    for (unsigned i = 0; same && i < n; ++i) {
        same = captured_port[2 * i] == 0x388 && captured_value[2 * i] == reg_of[i]
               && captured_port[2 * i + 1] == 0x389 && captured_value[2 * i + 1] == value_of[i];
    }
    if (!same) {
        fprintf(stderr, "%s: expected \"%s\", the port wrote", what, spec);
        for (unsigned i = 0; i + 1 < captured; i += 2) fprintf(stderr, " %x<%02x", captured_value[i], captured_value[i + 1]);
        fprintf(stderr, " (%u writes)\n", captured);
        exit(1);
    }
}

static void test_original(void)
{
    unsigned ran = 0;
    for (size_t i = 0; i < sizeof ail_scenarios / sizeof *ail_scenarios; ++i) {
        const ail_scenario *sc = &ail_scenarios[i];
        run_scenario(sc);
        if (digest != sc->digest || writes != sc->writes) {
            fprintf(stderr, "%s: digest %08x, %u writes; the original's %08x, %u\n", sc->name,
                    (unsigned)digest, writes, (unsigned)sc->digest, sc->writes);
            CHECK(!"a scenario's writes differ from the original's");
        }
        CHECK(ail.unported == NULL);
        ++ran;
    }
    CHECK(ran == sizeof ail_scenarios / sizeof *ail_scenarios);
}

/* The first 200 writes of a song after the open's (opened of them). */
static void first_after(const char *name, unsigned opened, const uint16_t (*first)[2])
{
    run_scenario(scenario(name));
    CHECK(captured >= opened + 200);
    for (unsigned i = 0; i < 200; ++i) {
        CHECK(captured_port[opened + i] == first[i][0] && captured_value[opened + i] == first[i][1]);
    }
}

/* ADDQ1 after its 502 opening writes, TYDQ1 after 4 and PCDQ1 after 1. */
static void test_first(void)
{
    first_after("ADDQ1", 502, ail_first_ad);
    first_after("TYDQ1", 4, ail_first_ty);
    first_after("PCDQ1", 1, ail_first_pc);
}

/* Each song's sequence, played until it is no longer playing: the services
 * it takes, its status, no slot active, no note held. */
static void test_ends(void)
{
    static const struct { unsigned file, seq, services; } ends[] = {
        {0, 0, 7510}, {1, 0, 1183}, {1, 1, 1597}, {1, 2, 1327}, {1, 3, 2090}, {1, 4, 1662}, {1, 5, 2176}, {2, 0, 5535},
    };
    for (size_t i = 0; i < sizeof ends / sizeof *ends; ++i) {
        reset_run();
        cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
        CHECK(cok_ail_play(&sound, &ail, songs_file[ends[i].file], songs_size[ends[i].file], ends[i].seq, 100));
        unsigned n = 0;
        while (cok_ail_playing(&ail) && n < 100000) {
            cok_ail_service(&sound, &ail);
            ++n;
        }
        CHECK(n == ends[i].services);
        CHECK(ail.status == COK_AIL_ENDED);
        for (unsigned v = 0; v < COK_AIL_SLOTS; ++v) CHECK(!ail.slot[v].active);
        for (unsigned h = 0; h < COK_AIL_HELD; ++h) CHECK(!ail.held[h].used);
        cok_ail_close(&sound, &ail);
    }
}

/* ADDQ3 at volume 0 and at volume 100: the same writes over 2,000 services;
 * the volume given does not last. Then the refusals. */
static void test_play(void)
{
    uint32_t d[2];
    unsigned w[2];
    for (unsigned k = 0; k < 2; ++k) {
        reset_run();
        cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
        CHECK(cok_ail_play(&sound, &ail, songs_file[2], songs_size[2], 0, k == 0 ? 0 : 100));
        CHECK(cok_ail_playing(&ail));
        for (unsigned n = 0; n < 2000; ++n) {
            cok_ail_service(&sound, &ail);
            mark();
        }
        CHECK(ail.percent == 100);
        CHECK(writes - 502 == 4952);
        d[k] = digest;
        w[k] = writes;
        cok_ail_close(&sound, &ail);
    }
    CHECK(d[0] == d[1] && w[0] == w[1]);

    /* Seq 1 of ADDQ1 and seq 6 of ADDQ2 do not exist: false, no write. */
    reset_run();
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    CHECK(!cok_ail_play(&sound, &ail, songs_file[0], songs_size[0], 1, 100));
    CHECK(!cok_ail_playing(&ail) && writes == 502);
    CHECK(!cok_ail_play(&sound, &ail, songs_file[1], songs_size[1], 6, 100));
    CHECK(!cok_ail_playing(&ail) && writes == 502);

    /* Twenty zero bytes: no file. */
    static const uint8_t zeros[20];
    CHECK(!cok_ail_play(&sound, &ail, zeros, sizeof zeros, 0, 100));
    CHECK(!cok_ail_playing(&ail) && writes == 502);

    /* The same file, a sequence it has not: the one that plays is stopped
     * all the same (1fd3:0439). */
    CHECK(cok_ail_play(&sound, &ail, songs_file[1], songs_size[1], 0, 100));
    for (unsigned n = 0; n < 300; ++n) cok_ail_service(&sound, &ail);
    CHECK(cok_ail_playing(&ail));
    CHECK(!cok_ail_play(&sound, &ail, songs_file[1], songs_size[1], 6, 100));
    CHECK(!cok_ail_playing(&ail));
    for (unsigned i = 0; i < COK_AIL_SLOTS; ++i) CHECK(!ail.slot[i].active);

    /* ADDQ2 cut short, every size from 0 up, stepping 37: no crash. A copy
     * of just that size, so that make sanitize sees a read past it. */
    for (size_t n = 0; n < songs_size[1]; n += 37) {
        uint8_t *cut = malloc(n == 0 ? 1 : n);
        CHECK(cut != NULL);
        memcpy(cut, songs_file[1], n);
        if (cok_ail_play(&sound, &ail, cut, n, 0, 100)) {
            for (unsigned k = 0; k < 50 && cok_ail_playing(&ail); ++k) cok_ail_service(&sound, &ail);
        }
        cok_ail_stop(&sound, &ail);
        ail.xmi = NULL;
        free(cut);
    }
    cok_ail_close(&sound, &ail);
}

/* ADDQ3, 1,000 services, then volume(0): the levels go to 63, volume(100)
 * puts back the levels there were, volume(200) keeps the volumes at 127 or
 * below. */
static void test_volume_running(void)
{
    /* The carriers' register offsets of the nine voices (ail.c's CAR). */
    static const unsigned car[COK_AIL_VOICES] = {3, 4, 5, 11, 12, 13, 19, 20, 21};
    reset_run();
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    CHECK(cok_ail_play(&sound, &ail, songs_file[2], songs_size[2], 0, 100));
    for (unsigned n = 0; n < 1000; ++n) {
        cok_ail_service(&sound, &ail);
        mark();
    }
    uint8_t before[0x16];
    memcpy(before, &ail.shadow[0x40], sizeof before);

    clear_captured();
    cok_ail_volume(&sound, &ail, 0);
    CHECK(cok_ail_playing(&ail));
    CHECK(captured > 0);
    for (unsigned i = 0; i + 1 < captured; i += 2) {
        CHECK(captured_port[i] == 0x388 && captured_value[i] >= 0x40 && captured_value[i] <= 0x55);
        CHECK(captured_port[i + 1] == 0x389);
    }
    for (unsigned i = 0; i < COK_AIL_SLOTS; ++i) {
        if (ail.slot[i].active) CHECK((ail.shadow[0x40 + car[ail.slot[i].voice]] & 0x3f) == 63);
    }

    clear_captured();
    cok_ail_volume(&sound, &ail, 100);
    CHECK(memcmp(&ail.shadow[0x40], before, sizeof before) == 0);

    cok_ail_volume(&sound, &ail, 200);
    CHECK(cok_ail_playing(&ail));
    for (unsigned c = 0; c < COK_AIL_CHANNELS; ++c) CHECK(ail.volume[c] <= 127);

    /* Played again: until the song sets its volumes there are none to cut. */
    CHECK(cok_ail_play(&sound, &ail, songs_file[2], songs_size[2], 0, 100));
    uint8_t volume[COK_AIL_CHANNELS];
    memcpy(volume, ail.volume, sizeof volume);
    cok_ail_volume(&sound, &ail, 50);
    CHECK(memcmp(volume, ail.volume, sizeof volume) == 0);
    cok_ail_close(&sound, &ail);
}

/* ADDQ1, 1,000 services, then stop: nothing sounds, the song is stopped, and
 * a service or a second stop writes nothing. */
static void test_stop(void)
{
    reset_run();
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    CHECK(cok_ail_play(&sound, &ail, songs_file[0], songs_size[0], 0, 100));
    for (unsigned n = 0; n < 1000; ++n) {
        cok_ail_service(&sound, &ail);
        mark();
    }
    cok_ail_stop(&sound, &ail);
    for (unsigned v = 0; v < COK_AIL_SLOTS; ++v) CHECK(!ail.slot[v].active);
    for (unsigned h = 0; h < COK_AIL_HELD; ++h) CHECK(!ail.held[h].used);
    CHECK(!cok_ail_playing(&ail) && ail.status == COK_AIL_STOPPED);
    unsigned before = writes;
    cok_ail_service(&sound, &ail);
    CHECK(writes == before);
    cok_ail_stop(&sound, &ail);
    CHECK(writes == before);
    cok_ail_close(&sound, &ail);
}

/* ADDQ1 rendered: a service, then the tick's samples (367 or 368, the
 * fraction kept), the whole song. The peak stays below full scale and the
 * sound is not silent. */
static cok_sound render_sound;
static cok_ail render_ail;

static void test_render(void)
{
    static int16_t buf[400];
    cok_sound_init(&render_sound, COK_SOUND_ADLIB);
    cok_ail_open(&render_sound, &render_ail, COK_AIL_ADLIB, timbres, timbres_size);
    CHECK(cok_ail_play(&render_sound, &render_ail, songs_file[0], songs_size[0], 0, 100));
    const double per_tick = 44100.0 * 9943 / 1193181.8;
    double due = 0;
    size_t emitted = 0;
    double sum = 0;
    int peak = 0;
    for (;;) {
        cok_ail_service(&render_sound, &render_ail);
        due += per_tick;
        size_t frames = (size_t)due - emitted;
        CHECK(frames == 367 || frames == 368);
        emitted += frames;
        cok_sound_render(&render_sound, buf, frames);
        for (size_t i = 0; i < frames; ++i) {
            int v = buf[i];
            sum += (double)v * v;
            if (v < 0) v = -v;
            if (v > peak) peak = v;
        }
        if (!cok_ail_playing(&render_ail)) break;
    }
    double rms = sqrt(sum / (double)emitted);
    CHECK(peak < 32767);
    CHECK(rms > 1000);
    cok_ail_close(&render_sound, &render_ail);
    cok_sound_free(&render_sound);
}

/* The first 192 instruments of INSTR.AD, each installed and then played,
 * in the file's order, against the original's writes (3,894). */
static void test_every(void)
{
    reset_run();
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    mark();
    enum { EVERY = 192 };
    for (unsigned e = 0; e < EVERY; ++e) {
        const uint8_t *p = timbres + 6 * e;
        cok_ail_install(&ail, p[1], p[0]);
        mark();
    }
    for (unsigned e = 0; e < EVERY; ++e) {
        const uint8_t *p = timbres + 6 * e;
        unsigned patch = p[0], bank = p[1];
        if (bank == 127) {
            cok_ail_message(&sound, &ail, 0x99, patch, 100);
            mark();
            cok_ail_message(&sound, &ail, 0x89, patch, 0);
            mark();
        } else {
            cok_ail_message(&sound, &ail, 0xb1, 114, bank);
            mark();
            cok_ail_message(&sound, &ail, 0xc1, patch, 0);
            mark();
            cok_ail_message(&sound, &ail, 0x91, 60, 100);
            mark();
            cok_ail_message(&sound, &ail, 0x81, 60, 0);
            mark();
        }
    }
    uint32_t want = (uint32_t)AIL_EVERY_DIGEST_HIGH << 16 | AIL_EVERY_DIGEST_LOW;
    if (digest != want || writes != AIL_EVERY_WRITES) {
        fprintf(stderr, "every instrument: digest %08x, %u writes; the original's %08x, %u\n", (unsigned)digest,
                writes, (unsigned)want, (unsigned)AIL_EVERY_WRITES);
        CHECK(!"the instruments' writes differ from the original's");
    }
    CHECK(ail.unported == NULL);
    cok_ail_close(&sound, &ail);
}

/* The START and FNUM tables' digests, the opening's and closing's writes,
 * and the rate. */
static uint32_t fnv_bytes(const uint8_t *p, size_t n, uint32_t d)
{
    for (size_t i = 0; i < n; ++i) d = (d ^ p[i]) * 0x01000193u;
    return d;
}

static void test_open(void)
{
    uint8_t fnum[24];
    for (unsigned n = 0; n < 12; ++n) {
        fnum[2 * n] = (uint8_t)(cok_ail_fnum_table[n] & 0xff);
        fnum[2 * n + 1] = (uint8_t)(cok_ail_fnum_table[n] >> 8);
    }
    CHECK(fnv_bytes(fnum, sizeof fnum, 0x811c9dc5u) == 0xefe107c4u);
    CHECK(fnv_bytes(&cok_ail_start_table[1], 245, 0x811c9dc5u) == 0x9b153e73u);

    reset_run();
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    CHECK(writes == 502 && captured == 502);
    CHECK(captured_port[0] == 0x388 && captured_value[0] == 0x04);
    CHECK(captured_port[1] == 0x389 && captured_value[1] == 0x60);
    CHECK(captured_port[500] == 0x388 && captured_value[500] == 0xf5);
    CHECK(captured_port[501] == 0x389 && captured_value[501] == 0x00);
    /* The start's writes: each register from 1 to 0xf5, its START value. */
    for (unsigned r = 1; r <= 0xf5; ++r) {
        CHECK(captured_port[12 + 2 * (r - 1)] == 0x388 && captured_value[12 + 2 * (r - 1)] == r);
        CHECK(captured_port[13 + 2 * (r - 1)] == 0x389 && captured_value[13 + 2 * (r - 1)] == cok_ail_start_table[r]);
    }
    CHECK(cok_ail_rate(&ail) == 120);
    CHECK(ail.unported == NULL);

    reset_run();
    cok_ail_close(&sound, &ail);
    CHECK(writes == 490 && captured == 490);
    CHECK(cok_ail_rate(&ail) == 0);

    /* A driver without a row (every one the game has has one now): nothing
     * written, the rate 0. */
    reset_run();
    cok_ail_open(&sound, &ail, (cok_ail_driver)3, timbres, timbres_size);
    CHECK(writes == 0 && cok_ail_rate(&ail) == 0);
}

static void test_notes(void)
{
    reset_run();
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    clear_captured();

    cok_ail_install(&ail, 0, 0);
    cok_ail_message(&sound, &ail, 0xb1, 114, 0);
    cok_ail_message(&sound, &ail, 0xc1, 0, 0);
    expect("install and program", "");
    clear_captured();

    cok_ail_message(&sound, &ail, 0x91, 60, 100);
    expect("note 60", "23<11 40<4b 43<05 60<f1 63<f1 80<53 83<74 c0<06 a0<b2 b0<2e");
    clear_captured();

    cok_ail_message(&sound, &ail, 0xb1, 7, 64);
    expect("volume 64", "43<22");
    clear_captured();

    cok_ail_message(&sound, &ail, 0xb1, 7, 0);
    expect("volume 0", "43<3f");
    clear_captured();

    cok_ail_message(&sound, &ail, 0x81, 60, 0);
    expect("note 60 off", "b0<0e");
    clear_captured();

    /* Below the octave 0: the number halved. */
    cok_ail_message(&sound, &ail, 0x91, 5, 100);
    expect("note 5", "a0<cc b0<21");
    clear_captured();
    cok_ail_message(&sound, &ail, 0x81, 5, 0);
    expect("note 5 off", "b0<01");
    clear_captured();

    /* Below note 12: an octave up. */
    cok_ail_message(&sound, &ail, 0x91, 11, 100);
    expect("note 11", "a0<8b b0<22");
    clear_captured();
    cok_ail_message(&sound, &ail, 0x81, 11, 0);
    expect("note 11 off", "b0<02");
    clear_captured();

    cok_ail_message(&sound, &ail, 0x91, 12, 100);
    expect("note 12", "a0<59 b0<21");
    clear_captured();
    cok_ail_message(&sound, &ail, 0x81, 12, 0);
    expect("note 12 off", "b0<01");
    clear_captured();

    /* Above 107: down. */
    cok_ail_message(&sound, &ail, 0x91, 127, 100);
    expect("note 127", "a0<05 b0<3e");
    clear_captured();
    cok_ail_message(&sound, &ail, 0x81, 127, 0);
    expect("note 127 off", "b0<1e");
    clear_captured();

    /* The drum with no timbre installed: nothing. */
    cok_ail_message(&sound, &ail, 0x99, 35, 100);
    expect("drum not installed", "");
    clear_captured();

    cok_ail_install(&ail, 127, 35);
    expect("install the drum", "");
    cok_ail_message(&sound, &ail, 0x99, 35, 100);
    expect("drum 35", "20<11 40<46 43<05 60<f8 63<f3 80<b7 83<06 e0<02 c0<08 a0<8b b0<26");
    clear_captured();
    cok_ail_message(&sound, &ail, 0x89, 35, 0);
    expect("drum 35 off", "b0<06");
    clear_captured();

    /* Nine voices on channel 1, then one more: the last of the fullest gives way. */
    cok_ail_message(&sound, &ail, 0xb1, 7, 127);
    expect("volume 127", "");
    clear_captured();
    for (unsigned k = 60; k <= 68; ++k) cok_ail_message(&sound, &ail, 0x91, k, 100);
    for (unsigned v = 0; v < COK_AIL_VOICES; ++v) CHECK(ail.owner[v] == 1);
    CHECK(ail.count[1] == 9);
    CHECK(captured == 180); /* the original's nine notes: 90 register writes, 180 port writes */
    clear_captured();
    cok_ail_message(&sound, &ail, 0x91, 70, 100);
    expect("tenth note", "b8<12 a8<67 b8<32");
    clear_captured();

    /* Channels 0 and 10 are not played. */
    cok_ail_message(&sound, &ail, 0x90, 60, 100);
    expect("channel 0", "");
    cok_ail_message(&sound, &ail, 0x9a, 60, 100);
    expect("channel 10", "");
    CHECK(ail.unported == NULL);
    cok_ail_close(&sound, &ail);
}

static void test_unported(void)
{
    reset_run();
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    clear_captured();
    CHECK(ail.unported == NULL);
    cok_ail_message(&sound, &ail, 0xb1, 64, 127);
    expect("controller 64", "");
    CHECK(ail.unported != NULL && strcmp(ail.unported, "ADLIB.ADV 1dbc: controller 64") == 0);
    cok_ail_message(&sound, &ail, 0xe1, 0, 64);
    expect("bend", "");
    CHECK(strcmp(ail.unported, "ADLIB.ADV 1dbc: controller 64") == 0);
    cok_ail_close(&sound, &ail);
}

/* The Tandy's and the speaker's tables, read from the files: their digests,
 * and the divisors of note 69 (entry 57). */
static void test_small_tables(void)
{
    CHECK(fnv_bytes(cok_ail_tandy_low, 96, 0x811c9dc5u) == 0x77981155u);
    CHECK(fnv_bytes(cok_ail_tandy_high, 96, 0x811c9dc5u) == 0x511afca2u);
    CHECK(fnv_bytes(cok_ail_tandy_attenuation, 128, 0x811c9dc5u) == 0xe44c006cu);
    CHECK(fnv_bytes(cok_ail_velocity_table, 16, 0x811c9dc5u) == 0xac7e0d35u);
    CHECK(fnv_bytes(cok_ail_speaker_low, 96, 0x811c9dc5u) == 0x28dc1512u);
    CHECK(fnv_bytes(cok_ail_speaker_high, 96, 0x811c9dc5u) == 0x0d45246eu);
    CHECK((cok_ail_tandy_low[57] | cok_ail_tandy_high[57] << 4) == 254);
    CHECK((cok_ail_speaker_low[57] | cok_ail_speaker_high[57] << 8) == 2711);
}

/* The messages of test_small_messages: a small generator (gen_x its state,
 * gen_r a number below n), and each message from it: held holds the notes
 * not yet off (nh of them). */
static uint32_t gen_x;
static unsigned gen_r(unsigned n)
{
    gen_x = (gen_x * 1103515245u + 12345u) & 0x7fffffffu;
    return (gen_x >> 16) % n;
}

static void gen_message(int tandy, uint8_t held[][2], unsigned *nh, uint8_t m[3])
{
    unsigned c = tandy ? 1 + gen_r(3) : 1, st;
    if (gen_r(12) == 0) c = gen_r(16);
    unsigned k = gen_r(20), a = gen_r(128), b = gen_r(128);
    if (k < 8) {
        st = 0x90;
        if (b <= 9) b = 0;
        held[*nh][0] = (uint8_t)c;
        held[(*nh)++][1] = (uint8_t)a;
    } else if (k < 16) {
        st = 0x80;
        if (*nh != 0) {
            unsigned i = gen_r(*nh);
            c = held[i][0];
            a = held[i][1];
            for (--*nh; i < *nh; ++i) memcpy(held[i], held[i + 1], 2);
        }
    } else {
        st = 0xb0;
        a = 7;
    }
    m[0] = (uint8_t)(st | c);
    m[1] = (uint8_t)a;
    m[2] = (uint8_t)b;
}

/* Six runs of 600 messages a device, straight to its voices: the writes
 * after the open's, by digest and count, and the generator's own digest
 * (checked for runs 0 and 1); run 0 starts with the writes given. */
static void test_small_messages(void)
{
    static const uint32_t tandy_digest[6] = {0x4816d5fdu, 0xebbcfde2u, 0x55999dc7u, 0xcf085ea8u, 0x322b50e8u, 0xc0494b40u};
    static const unsigned tandy_writes[6] = {1179, 1113, 1020, 1068, 1053, 1081};
    static const uint32_t speaker_digest[6] = {0x184d6624u, 0x49419277u, 0x342dfd8au, 0xb4aed12cu, 0xd93192cfu, 0xb5a58538u};
    static const unsigned speaker_writes[6] = {1095, 954, 984, 964, 935, 954};
    static const uint8_t tandy_first[6][2] = {{0x86, 0}, {0x2a, 0}, {0x90, 0}, {0xa7, 0}, {0x32, 0}, {0xb1, 0}};
    static const uint8_t speaker_first[5][2] = {{0x43, 0xb6}, {0x42, 0xfb}, {0x42, 0x01}, {0x61, 0x03}, {0x61, 0x00}};
    for (int tandy = 0; tandy < 2; ++tandy) {
        cok_ail_driver driver = tandy ? COK_AIL_TANDY : COK_AIL_SPEAKER;
        const uint32_t *digests = tandy ? tandy_digest : speaker_digest;
        const unsigned *counts = tandy ? tandy_writes : speaker_writes;
        for (unsigned run = 0; run < 6; ++run) {
            setup(hardware_of(driver));
            cok_ail_open(&sound, &ail, driver, timbres, timbres_size);
            reset_run();
            static uint8_t held[600][2];
            unsigned nh = 0;
            gen_x = run + 1;
            uint32_t generated = 0x811c9dc5u;
            for (unsigned k = 0; k < 600; ++k) {
                uint8_t m[3];
                gen_message(tandy, held, &nh, m);
                for (unsigned i = 0; i < 3; ++i) generated = (generated ^ m[i]) * 0x01000193u;
                cok_ail_message(&sound, &ail, m[0], m[1], m[2]);
            }
            if (run < 2) {
                uint32_t want = tandy ? (run == 0 ? 0xcfed72d0u : 0x3851a7a8u) : (run == 0 ? 0x9ee732cbu : 0x050277c2u);
                if (generated != want) {
                    fprintf(stderr, "generator run %u: digest %08x, want %08x\n", run, (unsigned)generated, (unsigned)want);
                    CHECK(!"the generator differs");
                }
            }
            if (digest != digests[run] || writes != counts[run]) {
                fprintf(stderr, "%s run %u: digest %08x, %u writes; the original's %08x, %u\n",
                        tandy ? "Tandy" : "speaker", run, (unsigned)digest, writes, (unsigned)digests[run], counts[run]);
                CHECK(!"the messages' writes differ from the original's");
            }
            if (run == 0) {
                if (tandy) {
                    for (unsigned i = 0; i < 6; ++i) CHECK(captured_port[i] == 0xc0 && captured_value[i] == tandy_first[i][0]);
                } else {
                    static const uint16_t speaker_ports[5] = {0x43, 0x42, 0x42, 0x61, 0x61};
                    for (unsigned i = 0; i < 5; ++i) CHECK(captured_port[i] == speaker_ports[i] && captured_value[i] == speaker_first[i][1]);
                }
            }
            CHECK(ail.unported == NULL);
        }
    }
}

/* A note held on the Tandy, then volume 0: the divisor twice, then the
 * attenuation 15. On the speaker, the same volume writes nothing. */
static void test_small_volume(void)
{
    setup(COK_SOUND_TANDY);
    cok_ail_open(&sound, &ail, COK_AIL_TANDY, timbres, timbres_size);
    cok_ail_message(&sound, &ail, 0x91, 69, 127);
    clear_captured();
    cok_ail_message(&sound, &ail, 0xb1, 7, 0);
    CHECK(captured == 3);
    CHECK(captured_port[0] == 0xc0 && captured_value[0] == (0x80 | cok_ail_tandy_low[57]));
    CHECK(captured_port[1] == 0xc0 && captured_value[1] == cok_ail_tandy_high[57]);
    CHECK(captured_port[2] == 0xc0 && captured_value[2] == 0x9f);
    cok_ail_close(&sound, &ail);

    setup(COK_SOUND_SPEAKER);
    cok_ail_open(&sound, &ail, COK_AIL_SPEAKER, timbres, timbres_size);
    cok_ail_message(&sound, &ail, 0x91, 69, 127);
    clear_captured();
    cok_ail_message(&sound, &ail, 0xb1, 7, 0);
    CHECK(captured == 0);
    cok_ail_close(&sound, &ail);
}

/* Note 69 at full velocity and volume, a second rendered: 440 rising zero
 * crossings, +- 2, on each device. */
static unsigned heard(cok_sound_device hardware, cok_ail_driver driver)
{
    static int16_t wave[COK_SOUND_RATE];
    cok_sound_init(&render_sound, hardware);
    cok_ail_open(&render_sound, &render_ail, driver, timbres, timbres_size);
    cok_ail_message(&render_sound, &render_ail, 0xb1, 7, 127);
    cok_ail_message(&render_sound, &render_ail, 0x91, 69, 127);
    cok_sound_render(&render_sound, wave, COK_SOUND_RATE);
    unsigned crossings = 0;
    for (size_t i = 1; i < COK_SOUND_RATE; ++i) {
        if (wave[i - 1] < 0 && wave[i] >= 0) ++crossings;
    }
    cok_ail_close(&render_sound, &render_ail);
    cok_sound_free(&render_sound);
    return crossings;
}

static void test_small_heard(void)
{
    unsigned tandy = heard(COK_SOUND_TANDY, COK_AIL_TANDY);
    unsigned speaker = heard(COK_SOUND_SPEAKER, COK_AIL_SPEAKER);
    if (tandy < 438 || tandy > 442 || speaker < 438 || speaker > 442) {
        fprintf(stderr, "note 69 heard: %u on the Tandy, %u on the speaker crossings; want 440 +- 2\n", tandy, speaker);
        CHECK(!"the note is not 440");
    }
}

/* A made-up XMI of one sequence, its TIMB (0, 0) alone, with these events. */
static size_t made_song(uint8_t *out, const uint8_t *events, size_t count)
{
    static const uint8_t head[] = {
        'F', 'O', 'R', 'M', 0, 0, 0, 14, 'X', 'D', 'I', 'R', 'I', 'N', 'F', 'O', 0, 0, 0, 2, 1, 0,
        'C', 'A', 'T', ' ', 0, 0, 0, 0,  'X', 'M', 'I', 'D',
        'F', 'O', 'R', 'M', 0, 0, 0, 0,  'X', 'M', 'I', 'D',
        'T', 'I', 'M', 'B', 0, 0, 0, 4,  1,   0,   0,   0,
        'E', 'V', 'N', 'T', 0, 0, 0, 0};
    memcpy(out, head, sizeof head);
    memcpy(out + sizeof head, events, count);
    static const size_t length_at[3] = {26, 38, 62};
    for (unsigned i = 0; i < 3; ++i) {
        size_t n = sizeof head + count - length_at[i] - 4;
        out[length_at[i] + 2] = (uint8_t)(n >> 8);
        out[length_at[i] + 3] = (uint8_t)n;
    }
    return sizeof head + count;
}

/* The cited stops of the sequencer: each skips its event whole, so the note
 * after it sounds; the 32nd note held; and a velocity past 127, which reads
 * the bytes after the driver's table (ADLIB.ADV run on the same song: the
 * levels are its). */
static void test_sequence_stops(void)
{
    static const struct {
        const char *text;
        uint8_t event[5];
        size_t size;
    } stops[] = {
        {"ADLIB.ADV 2a46: bend", {0xe1, 1, 64}, 3},
        {"ADLIB.ADV 2a46: note off", {0x81, 60, 0, 0x81, 0x00}, 5},
        {"ADLIB.ADV 265f: controller 110", {0xb1, 110, 127}, 3},
        {"ADLIB.ADV 265f: controller 111", {0xb1, 111, 127}, 3},
        {"ADLIB.ADV 265f: controller 115", {0xb1, 115, 0}, 3},
        {"ADLIB.ADV 265f: controller 116", {0xb1, 116, 2}, 3},
        {"ADLIB.ADV 265f: controller 117", {0xb1, 117, 127}, 3},
        {"ADLIB.ADV 265f: controller 118", {0xb1, 118, 0}, 3},
        {"ADLIB.ADV 265f: controller 119", {0xb1, 119, 0}, 3},
        {"ADLIB.ADV 265f: controller 120", {0xb1, 120, 0}, 3},
        {NULL, {0xb1, 91, 0}, 3},
    };
    static const uint8_t setup[] = {0xb1, 114, 0, 0xc1, 0};
    uint8_t events[512], file[600];
    for (size_t i = 0; i < sizeof stops / sizeof *stops; ++i) {
        size_t n = 0;
        memcpy(events, setup, sizeof setup);
        n = sizeof setup;
        memcpy(events + n, stops[i].event, stops[i].size);
        n += stops[i].size;
        static const uint8_t rest[] = {0x91, 60, 100, 5, 10, 0xff, 0x2f, 0};
        memcpy(events + n, rest, sizeof rest);
        size_t size = made_song(file, events, n + sizeof rest);
        reset_run();
        cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
        CHECK(cok_ail_play(&sound, &ail, file, size, 0, 100));
        clear_captured();
        cok_ail_service(&sound, &ail);
        expect("the note after the stop", "23<11 40<4b 43<05 60<f1 63<f1 80<53 83<74 c0<06 a0<b2 b0<2e");
        if (stops[i].text == NULL) {
            CHECK(ail.unported == NULL);
        } else {
            CHECK(ail.unported != NULL && strcmp(ail.unported, stops[i].text) == 0);
        }
        cok_ail_close(&sound, &ail);
    }

    /* 31 notes held, then 32: the last is dropped, and the stop kept. */
    for (unsigned notes = 31; notes <= 32; ++notes) {
        size_t n = sizeof setup;
        memcpy(events, setup, sizeof setup);
        for (unsigned k = 0; k < notes; ++k) {
            events[n++] = 0x91;
            events[n++] = (uint8_t)(40 + k);
            events[n++] = 100;
            events[n++] = 50;
        }
        events[n++] = 100;
        events[n++] = 0xff;
        events[n++] = 0x2f;
        events[n++] = 0;
        size_t size = made_song(file, events, n);
        cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
        CHECK(cok_ail_play(&sound, &ail, file, size, 0, 100));
        cok_ail_service(&sound, &ail);
        if (notes == 31) {
            CHECK(ail.unported == NULL);
        } else {
            CHECK(ail.unported != NULL && strcmp(ail.unported, "ADLIB.ADV 2835: 32 notes held") == 0);
        }
        for (unsigned k = 0; k < 50; ++k) cok_ail_service(&sound, &ail);
        for (unsigned i = 0; i < COK_AIL_SLOTS; ++i) CHECK(!ail.slot[i].active);
        cok_ail_close(&sound, &ail);
    }

    /* A TIMB that names more pairs than it holds: no sequence. A meta longer
     * than the song: it has ended. Copies of just the size, as above. */
    static const uint8_t long_meta[] = {0xff, 1, 0x87, 0x7f, 0};
    size_t made = made_song(file, long_meta, sizeof long_meta);
    uint8_t *exact = malloc(made);
    CHECK(exact != NULL);
    memcpy(exact, file, made);
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    CHECK(cok_ail_play(&sound, &ail, exact, made, 0, 100));
    cok_ail_service(&sound, &ail);
    CHECK(!cok_ail_playing(&ail) && ail.status == COK_AIL_ENDED);
    cok_ail_close(&sound, &ail);
    CHECK(exact[54] == 1 && exact[46] == 'T');
    exact[54] = 2;
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    CHECK(!cok_ail_play(&sound, &ail, exact, made, 0, 100));
    cok_ail_close(&sound, &ail);
    free(exact);

    static const struct {
        uint8_t velocity;
        const char *writes;
    } loud[] = {
        {0x80, "23<11 40<4b 60<f1 63<f1 80<53 83<74 c0<06 a0<b2 b0<2e"},
        {0xff, "23<11 40<4b 43<38 60<f1 63<f1 80<53 83<74 c0<06 a0<b2 b0<2e"},
    };
    for (size_t i = 0; i < sizeof loud / sizeof *loud; ++i) {
        const uint8_t note[] = {0xb1, 114, 0, 0xc1, 0, 0x91, 60, loud[i].velocity, 5, 10, 0xff, 0x2f, 0};
        size_t size = made_song(file, note, sizeof note);
        cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
        CHECK(cok_ail_play(&sound, &ail, file, size, 0, 100));
        clear_captured();
        cok_ail_service(&sound, &ail);
        expect("a velocity past 127", loud[i].writes);
        cok_ail_close(&sound, &ail);
    }
}

/* INSTR.AD cut short at each size (a copy of just that size, for make
 * sanitize): the entries whose instrument is gone are as if not there. */
static void test_instruments_cut(void)
{
    for (size_t n = 0; n < timbres_size; n += 13) {
        uint8_t *cut = malloc(n == 0 ? 1 : n);
        CHECK(cut != NULL);
        memcpy(cut, timbres, n);
        cok_ail_open(&sound, &ail, COK_AIL_ADLIB, cut, n);
        for (unsigned p = 0; p < 128; ++p) {
            cok_ail_install(&ail, 0, p);
            cok_ail_install(&ail, 127, p);
            cok_ail_message(&sound, &ail, 0xc1, p, 0);
            const uint8_t *t = ail.timbre[1];
            CHECK(t == NULL || (t >= cut && (size_t)(t - cut) + 14 <= n));
            cok_ail_message(&sound, &ail, 0x91, 60, 100);
            cok_ail_message(&sound, &ail, 0x99, p, 100);
            cok_ail_message(&sound, &ail, 0x81, 60, 0);
            cok_ail_message(&sound, &ail, 0x89, p, 0);
        }
        cok_ail_close(&sound, &ail);
        free(cut);
    }
}

/* build/test_ail TITLE: the scenario's writes, one a line. */
static int print_scenario(const char *title)
{
    for (size_t i = 0; i < sizeof ail_scenarios / sizeof *ail_scenarios; ++i) {
        const ail_scenario *sc = &ail_scenarios[i];
        if (strcmp(sc->name, title) != 0) continue;
        printing = true;
        run_scenario(sc);
        return 0;
    }
    fprintf(stderr, "%s: no such scenario\n", title);
    return 1;
}

int main(int argc, char **argv)
{
    struct stat st;
    if (stat(instruments, &st) != 0) {
        puts("ail: DQKAssets/DISK1/INSTR.AD not found; the driver's checks skipped");
        return 0;
    }
    FILE *f = fopen(instruments, "rb");
    CHECK(f != NULL);
    timbres_size = (size_t)st.st_size;
    timbres = malloc(timbres_size);
    CHECK(timbres != NULL && fread(timbres, 1, timbres_size, f) == timbres_size);
    fclose(f);
    for (unsigned k = 0; k < 9; ++k) {
        FILE *g = fopen(songs_path[k], "rb");
        CHECK(g != NULL);
        CHECK(fseek(g, 0, SEEK_END) == 0);
        long len = ftell(g);
        CHECK(len > 0 && fseek(g, 0, SEEK_SET) == 0);
        songs_size[k] = (size_t)len;
        songs_file[k] = malloc(songs_size[k]);
        CHECK(songs_file[k] != NULL && fread(songs_file[k], 1, songs_size[k], g) == songs_size[k]);
        fclose(g);
    }
    setup(COK_SOUND_ADLIB);

    if (argc == 2) {
        int rc = print_scenario(argv[1]);
        cok_sound_free(&sound);
        free(timbres);
        for (unsigned k = 0; k < 9; ++k) free(songs_file[k]);
        return rc;
    }
    test_original();
    test_first();
    test_ends();
    test_play();
    test_volume_running();
    test_stop();
    test_render();
    test_every();
    test_open();
    test_notes();
    test_unported();
    test_small_tables();
    test_small_messages();
    test_small_volume();
    test_small_heard();
    test_sequence_stops();
    test_instruments_cut();
    cok_sound_free(&sound);
    free(timbres);
    for (unsigned k = 0; k < 9; ++k) free(songs_file[k]);
    puts("ail: ok");
    return 0;
}
