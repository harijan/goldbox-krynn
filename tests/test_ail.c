/* The AdLib music driver's voices (src/ail.c, ADLIB.ADV's lower half): its
 * port writes against the original's, recorded in an 8086 emulator
 * (tests/test_ail_data.h: the scenarios of made-up and shipped runs, and the
 * digests of the original's writes); the instruments of INSTR.AD, every
 * one played; the opening and closing (START, FNUM, 502 and 490 writes, the
 * rate); the notes' writes; and the cited stops. Skipped, saying so,
 * without DQKAssets/. `build/test_ail TITLE` prints one scenario's writes,
 * to diff against the original's (docs/sound.md, Dark Queen's music). */

#include "ail.h"
#include "sound.h"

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

static cok_sound sound;
static cok_ail ail;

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
    if (printing) printf("%d %c %u %x %02x\n", print_step, print_op, 0u, (unsigned)port, value);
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

static void run_step(const ail_step *st)
{
    switch (st->op) {
    case 'I': cok_ail_install(&ail, st->a, st->b); break;
    case 'M': cok_ail_message(&sound, &ail, st->a, st->b, st->c); break;
    case 'C': cok_ail_close(&sound, &ail); break;
    default: CHECK(!"a step of a driver not ported yet");
    }
}

/* A scenario: the open, then its steps, each with its mark. */
static void run_scenario(const ail_scenario *sc)
{
    reset_run();
    print_step = -1;
    print_op = 'O';
    cok_ail_open(&sound, &ail, COK_AIL_ADLIB, timbres, timbres_size);
    mark();
    for (size_t k = 0; k < sc->count; ++k) {
        print_step = (int)k;
        print_op = sc->steps[k].op;
        run_step(&sc->steps[k]);
        mark();
    }
    printing = false;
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
        if (sc->driver != COK_AIL_ADLIB || sc->songs) continue;
        run_scenario(sc);
        if (digest != sc->digest || writes != sc->writes) {
            fprintf(stderr, "%s: digest %08x, %u writes; the original's %08x, %u\n", sc->name,
                    (unsigned)digest, writes, (unsigned)sc->digest, sc->writes);
            CHECK(!"a scenario's writes differ from the original's");
        }
        CHECK(ail.unported == NULL);
        ++ran;
    }
    CHECK(ran == 4);
    /* The tables the songs' scenarios and the others use, not yet. */
    (void)ail_first_ad;
    (void)ail_first_ty;
    (void)ail_first_pc;
    (void)ail_made;
    (void)ail_made_size;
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

    /* A driver without a row: nothing written, the rate 0. */
    reset_run();
    cok_ail_open(&sound, &ail, COK_AIL_TANDY, timbres, timbres_size);
    CHECK(writes == 0 && cok_ail_rate(&ail) == 0);
    cok_ail_open(&sound, &ail, COK_AIL_SPEAKER, timbres, timbres_size);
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

/* build/test_ail TITLE: the scenario's writes, one a line. */
static int print_scenario(const char *title)
{
    for (size_t i = 0; i < sizeof ail_scenarios / sizeof *ail_scenarios; ++i) {
        const ail_scenario *sc = &ail_scenarios[i];
        if (strcmp(sc->name, title) != 0) continue;
        if (sc->driver != COK_AIL_ADLIB || sc->songs) {
            fprintf(stderr, "%s: the sequencer and the other drivers are not ported yet\n", title);
            return 1;
        }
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
    cok_sound_init(&sound, COK_SOUND_ADLIB);
    sound.trace = traced;
    sound.trace_context = NULL;

    if (argc == 2) {
        int rc = print_scenario(argv[1]);
        cok_sound_free(&sound);
        free(timbres);
        return rc;
    }
    test_original();
    test_every();
    test_open();
    test_notes();
    test_unported();
    cok_sound_free(&sound);
    free(timbres);
    puts("ail: ok");
    return 0;
}
