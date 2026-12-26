/* Dark Queen's sound layer (src/queen_sound.c, part 54a2), alone: the game's
 * sound call with its numbers, the toggles, what plays, stops and waits on
 * each device, the beep's notes and times, and the quit. The drivers are
 * stand-ins that append a word to a text for each call the layer makes:
 * `stop;`, `vol 0;`, `play 1/3 v100;` (the file's index, the sequence, the
 * volume), `fx 5;`, `fxclose;`, `close;`, `out c0 c9;` (a port write). What
 * is playing and how many ms are left are the variables set below. The
 * expected numbers are worked by hand: 983,040 clocks / 14,318.18 Hz = 68.66
 * ms, rounded up to 69; (1,179,648 - 987,650) / 14,318.18 = 13.41, 14; and
 * (983,040 - 196,607) / 14,318.18 = 54.93, 55. */

#include "queen_sound.h"
#include "sound.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static cok_sound s;
static char text[1024];
static uint8_t files[COK_QUEEN_SONG_FILES][4];

/* What the stand-ins answer. */
static bool song_on_now, fx_on_now, ail_ok = true, fx_ok = true;
static unsigned fx_left;
static uint8_t last61 = 0x30;

static void put(const char *fmt, ...)
{
    va_list ap;
    size_t used = strlen(text);
    va_start(ap, fmt);
    vsnprintf(text + used, sizeof text - used, fmt, ap);
    va_end(ap);
}

static void expect_text(const char *want, int line)
{
    if (strcmp(text, want) != 0) {
        fprintf(stderr, "%s:%d: wrote \"%s\", want \"%s\"\n", __FILE__, line, text, want);
        exit(1);
    }
    text[0] = '\0';
}

#define EXPECT(want) expect_text((want), __LINE__)

void cok_ail_stop(struct cok_sound *c, cok_ail *a)
{
    (void)c; (void)a;
    put("stop;");
    song_on_now = false;
}

void cok_ail_volume(struct cok_sound *c, cok_ail *a, unsigned percent)
{
    (void)c; (void)a;
    put("vol %u;", percent);
}

void cok_ail_close(struct cok_sound *c, cok_ail *a)
{
    (void)c; (void)a;
    put("close;");
}

bool cok_ail_play(struct cok_sound *c, cok_ail *a, const uint8_t *xmi, size_t size, unsigned seq,
                  unsigned volume)
{
    int i;
    (void)c; (void)a; (void)size;
    if (!ail_ok) return false;
    for (i = 0; i < COK_QUEEN_SONG_FILES; i++) {
        if (xmi == files[i]) {
            put("play %d/%u v%u;", i, seq, volume);
            song_on_now = true;
            return true;
        }
    }
    CHECK(!"a file the test does not know");
    return false;
}

bool cok_ail_playing(const cok_ail *a)
{
    (void)a;
    return song_on_now;
}

void cok_ailfx_close(struct cok_sound *c, cok_ailfx *f)
{
    (void)c; (void)f;
    put("fxclose;");
}

bool cok_ailfx_play(struct cok_sound *c, cok_ailfx *f, unsigned n, unsigned volume)
{
    (void)c; (void)f; (void)volume;
    if (!fx_ok) return false;
    put("fx %u;", n);
    fx_on_now = true;
    return true;
}

bool cok_ailfx_playing(const cok_ailfx *f)
{
    (void)f;
    return fx_on_now;
}

unsigned cok_ailfx_left_ms(const struct cok_sound *c, const cok_ailfx *f)
{
    (void)c; (void)f;
    return fx_on_now ? fx_left : 0;
}

void cok_sound_out(cok_sound *c, uint16_t port, uint8_t value)
{
    (void)c;
    put("out %x %02x;", port, value);
    if (port == 0x61) last61 = value;
}

uint8_t cok_sound_in(const cok_sound *c, uint16_t port)
{
    (void)c;
    return port == 0x61 ? last61 : 0xff;
}

/* A game with the Sound Blaster's row (3): every device there, the file of
 * each song; nothing playing. */
static void reset(void)
{
    int i;
    memset(&s, 0, sizeof s);
    cok_queen_sound_init(&s.queen);
    s.queen.open = true;
    s.queen.has_music = true;
    s.queen.has_effects = true;
    s.queen.digital = true;
    for (i = 0; i < COK_QUEEN_SONG_FILES; i++) {
        s.queen.xmi[i].bytes = files[i];
        s.queen.xmi[i].size = sizeof files[i];
    }
    song_on_now = fx_on_now = false;
    ail_ok = fx_ok = true;
    fx_left = 0;
    last61 = 0x30;
    text[0] = '\0';
}

static unsigned call(cok_sound_call c, unsigned value, bool wait)
{
    return cok_queen_sound_call(&s, c, value, wait);
}

static void test_queen_sound_init(void)
{
    cok_queen_sound q;
    cok_queen_sound_init(&q);
    CHECK(q.on && q.effects_on && q.music_on);
    CHECK(q.song == -1 && q.effect == -1);
    CHECK(!q.open && !q.has_music && !q.has_effects && !q.digital);
    CHECK(q.phase == 0 && q.start == 0);
}

static void test_queen_sound_numbers(void)
{
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x10, true) == 0); EXPECT("");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x1f, true) == 0); EXPECT("");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x2a, true) == 0); EXPECT("");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0xfe, true) == 0); EXPECT("");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 3, true) == 0); EXPECT("fx 0;");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x0f, true) == 0); EXPECT("fx 12;");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x20, true) == 0); EXPECT("play 0/0 v100;");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x26, true) == 0); EXPECT("play 1/5 v100;");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x27, true) == 0); EXPECT("play 2/0 v100;");
}

static void test_queen_sound_numbers_again(void)
{
    /* The numbers no caller of the game sends, which the original's table still
     * carries out: 0 and 1 toggle the sounds when the flag says so, 2 waits
     * for the song's end and then is silent, 0x28 and 0x29 are the music's. */
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0, true) == 0); EXPECT("out 61 30;");
    CHECK(!s.queen.on && !s.queen.effects_on);
    CHECK(call(COK_SOUND_COMMAND, 0, true) == 0); EXPECT("");
    CHECK(call(COK_SOUND_COMMAND, 1, true) == 0); EXPECT("");
    CHECK(s.queen.on && s.queen.effects_on);
    CHECK(call(COK_SOUND_COMMAND, 1, true) == 0); EXPECT("");

    reset();
    CHECK(call(COK_SOUND_COMMAND, 2, true) == 0); EXPECT("out 61 30;");
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_COMMAND, 2, true) == 1); EXPECT("");
    CHECK(s.queen.song == 0);
    song_on_now = false;
    CHECK(call(COK_SOUND_COMMAND, 2, true) == 0); EXPECT("out 61 30;");
    CHECK(s.queen.song == -1);

    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_COMMAND, 2, false) == 0); EXPECT("out 61 30;");
    CHECK(s.queen.song == 0);

    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_COMMAND, 0x29, true) == 0); EXPECT("vol 0;");
    CHECK(!s.queen.music_on && s.queen.song == 0);
    CHECK(call(COK_SOUND_COMMAND, 0x28, true) == 0); EXPECT("vol 100;");
    CHECK(s.queen.music_on);
    /* Alt-T goes by a flag of its own (DS:a847), which the numbers leave. */
    CHECK(call(COK_SOUND_COMMAND, 0x29, true) == 0); EXPECT("vol 0;");
    CHECK(call(COK_SOUND_MUSIC_TOGGLE, 0, true) == 0); EXPECT("vol 0;");
    CHECK(!s.queen.music_on);
    CHECK(call(COK_SOUND_MUSIC_TOGGLE, 0, true) == 0); EXPECT("vol 100;");

    reset();
    s.queen.speaker_music = true;
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_COMMAND, 0x29, true) == 0); EXPECT("vol 0;stop;");
    CHECK(s.queen.song == -1);
}

static void test_queen_sound_closed(void)
{
    reset();
    s.queen.open = false;
    CHECK(call(COK_SOUND_COMMAND, 3, true) == 0); EXPECT("");
    CHECK(call(COK_SOUND_COMMAND, 0x20, true) == 0); EXPECT("");

    reset();
    s.queen.has_effects = false;
    CHECK(call(COK_SOUND_COMMAND, 3, true) == 0); EXPECT("");
    CHECK(call(COK_SOUND_COMMAND, 0x20, true) == 0); EXPECT("play 0/0 v100;");

    reset();
    s.queen.has_music = false;
    CHECK(call(COK_SOUND_COMMAND, 0x20, true) == 0); EXPECT("");
    CHECK(s.queen.song == -1);
    CHECK(call(COK_SOUND_COMMAND, 3, true) == 0); EXPECT("fx 0;");

    reset();
    s.queen.xmi[0].bytes = NULL;
    CHECK(call(COK_SOUND_COMMAND, 0x20, true) == 0); EXPECT("");
    CHECK(s.queen.song == -1);
}

static void test_queen_sound_digital(void)
{
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 0); EXPECT("fx 3;");
    CHECK(s.queen.song == 0 && s.queen.effect == 3);
    fx_left = 611;
    CHECK(call(COK_SOUND_COMMAND, 4, true) == 611); EXPECT("");
    fx_left = 0;
    CHECK(call(COK_SOUND_COMMAND, 4, true) == 1); EXPECT("");
    fx_on_now = false;
    CHECK(call(COK_SOUND_COMMAND, 4, true) == 0); EXPECT("fx 1;");
    fx_left = 300;
    CHECK(call(COK_SOUND_COMMAND, 4, false) == 0); EXPECT("fx 1;");
    CHECK(s.queen.effect == 1);
}

static void test_queen_sound_digital_off(void)
{
    reset();
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 0); EXPECT("fx 3;");
    fx_left = 400;
    CHECK(call(COK_SOUND_TOGGLE, 0, true) == 0); EXPECT("out 61 30;");
    CHECK(!s.queen.effects_on);
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 0); EXPECT("");
    CHECK(call(COK_SOUND_TOGGLE, 0, true) == 0); EXPECT("");
    CHECK(s.queen.effects_on);
    fx_on_now = false;
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 0); EXPECT("fx 3;");
}

static void test_queen_sound_pwm(void)
{
    reset();
    s.queen.digital = false;
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    fx_left = 635;
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 635); EXPECT("stop;fx 3;");
    CHECK(s.queen.song == -1 && s.queen.phase == 1);
    fx_left = 400;
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 400); EXPECT("");
    fx_on_now = false;
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 0); EXPECT("");
    CHECK(s.queen.phase == 0);

    /* A wait given up in the middle (an effect's, a beep's) leaves nothing to the next call. */
    reset();
    s.queen.digital = false;
    fx_left = 635;
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 635); EXPECT("fx 3;");
    CHECK(call(COK_SOUND_COMMAND, 7, false) == 0); EXPECT("fx 4;");
    CHECK(s.queen.phase == 0);
    CHECK(call(COK_SOUND_BEEP, 0, true) == 69);
    EXPECT("out 43 b6;out 42 12;out 42 07;out 61 33;");
    CHECK(call(COK_SOUND_BEEP, 0, false) == 0);
    EXPECT("out 43 b6;out 42 12;out 42 07;out 61 33;out 61 30;");
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 635); EXPECT("fx 3;");

    reset();
    s.queen.digital = false;
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    s.queen.on = false;
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 0); EXPECT("stop;");
    CHECK(s.queen.song == -1 && s.queen.phase == 0);
    s.queen.on = true;

    reset();
    s.queen.digital = false;
    s.queen.effect = 2;
    fx_on_now = true;
    CHECK(call(COK_SOUND_COMMAND, 0xff, true) == 0); EXPECT("");
    CHECK(s.queen.effect == 2);
}

static void test_queen_sound_songs(void)
{
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_COMMAND, 0x22, true) == 0); EXPECT("stop;play 1/1 v100;");
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("stop;play 1/0 v100;");

    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_COMMAND, 3, true) == 0); EXPECT("fx 0;");
    fx_left = 500;
    CHECK(call(COK_SOUND_COMMAND, 0x22, true) == 500); EXPECT("stop;");
    CHECK(s.queen.song == -1);
    fx_on_now = false;
    CHECK(call(COK_SOUND_COMMAND, 0x22, true) == 0); EXPECT("play 1/1 v100;");
}

static void test_queen_sound_stop(void)
{
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_COMMAND, 3, true) == 0); EXPECT("fx 0;");
    fx_left = 300;
    CHECK(call(COK_SOUND_COMMAND, 0xff, true) == 300); EXPECT("stop;");
    CHECK(s.queen.song == -1 && s.queen.effect == 0);
    fx_on_now = false;
    CHECK(call(COK_SOUND_COMMAND, 0xff, true) == 0); EXPECT("");
    CHECK(s.queen.effect == -1);

    reset();
    CHECK(call(COK_SOUND_COMMAND, 0xff, true) == 0); EXPECT("");
}

static void test_queen_sound_music_toggle(void)
{
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_MUSIC_TOGGLE, 0, true) == 0); EXPECT("vol 0;");
    CHECK(!s.queen.music_on);
    CHECK(call(COK_SOUND_MUSIC_TOGGLE, 0, true) == 0); EXPECT("vol 100;");
    CHECK(s.queen.music_on);

    reset();
    CHECK(call(COK_SOUND_MUSIC_TOGGLE, 0, true) == 0); EXPECT("");

    reset();
    s.queen.speaker_music = true;
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    CHECK(call(COK_SOUND_MUSIC_TOGGLE, 0, true) == 0); EXPECT("vol 0;stop;");
    CHECK(s.queen.song == -1);
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("");
    CHECK(call(COK_SOUND_MUSIC_TOGGLE, 0, true) == 0); EXPECT("");
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");

    reset();
    CHECK(call(COK_SOUND_MUSIC_TOGGLE, 0, true) == 0); EXPECT("");
    CHECK(!s.queen.music_on);
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v0;");
}

static void test_queen_sound_beep(void)
{
    reset();
    s.now = 0;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 69);
    EXPECT("out 43 b6;out 42 12;out 42 07;out 61 33;");
    CHECK(s.queen.phase == 1);
    s.now = 987650;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 14); EXPECT("out 61 30;");
    CHECK(s.queen.phase == 2);
    s.now = 1179648;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 0); EXPECT("");
    CHECK(s.queen.phase == 0);

    reset();
    s.now = 196607;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 55);
    EXPECT("out 43 b6;out 42 12;out 42 07;out 61 33;");

    reset();
    s.queen.tandy = true;
    s.now = 0;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 69);
    EXPECT("out c0 c9;out c0 0a;out c0 d0;out 43 b6;out 42 12;out 42 07;out 61 33;");
    s.now = 987650;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 14);
    EXPECT("out c0 c0;out c0 00;out c0 df;out 61 30;");
    s.now = 1179648;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 0);
    EXPECT("");

    reset();
    s.queen.on = false;
    s.now = 0;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 69); EXPECT("");
    s.now = 987650;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 14); EXPECT("");
    s.now = 1179648;
    CHECK(call(COK_SOUND_BEEP, 0, true) == 0); EXPECT("");

    reset();
    s.now = 0;
    CHECK(call(COK_SOUND_BEEP, 0, false) == 0);
    EXPECT("out 43 b6;out 42 12;out 42 07;out 61 33;out 61 30;");
    CHECK(s.queen.phase == 0);
}

static void test_queen_sound_toggle(void)
{
    reset();
    CHECK(call(COK_SOUND_TOGGLE, 0, true) == 0); EXPECT("out 61 30;");
    CHECK(!s.queen.on && !s.queen.effects_on);
    CHECK(call(COK_SOUND_TOGGLE, 0, true) == 0); EXPECT("");
    CHECK(s.queen.on && s.queen.effects_on);

    reset();
    s.queen.tandy = true;
    CHECK(call(COK_SOUND_TOGGLE, 0, true) == 0);
    EXPECT("out 61 30;out c0 9f;out c0 bf;out c0 df;out c0 ff;");
    CHECK(call(COK_SOUND_TOGGLE, 0, true) == 0); EXPECT("");
}

static void test_queen_sound_quit(void)
{
    reset();
    CHECK(call(COK_SOUND_COMMAND, 0x21, true) == 0); EXPECT("play 1/0 v100;");
    song_on_now = false;
    CHECK(call(COK_SOUND_QUIT, 0, true) == 0); EXPECT("close;fxclose;out 61 30;");
    CHECK(!s.queen.has_music && !s.queen.has_effects);
    CHECK(s.queen.song == -1 && s.queen.effect == -1);
    CHECK(call(COK_SOUND_COMMAND, 6, true) == 0); EXPECT("");
    CHECK(call(COK_SOUND_COMMAND, 0x20, true) == 0); EXPECT("");
}

static void test_queen_sound_others(void)
{
    static const cok_sound_call calls[] = {
        COK_SOUND_INSTALL, COK_SOUND_OVERLAY, COK_SOUND_OVERLAY_END, COK_SOUND_RECORD,
        COK_SOUND_CTRL_S, COK_SOUND_CTRL_U, COK_SOUND_MUSIC, COK_SOUND_MUSIC_END,
    };
    size_t i;
    for (i = 0; i < sizeof calls / sizeof calls[0]; i++) {
        reset();
        CHECK(call(calls[i], 5, true) == 0);
        EXPECT("");
    }
}

int main(void)
{
    test_queen_sound_init();
    test_queen_sound_numbers();
    test_queen_sound_numbers_again();
    test_queen_sound_closed();
    test_queen_sound_digital();
    test_queen_sound_digital_off();
    test_queen_sound_pwm();
    test_queen_sound_songs();
    test_queen_sound_stop();
    test_queen_sound_music_toggle();
    test_queen_sound_beep();
    test_queen_sound_toggle();
    test_queen_sound_quit();
    test_queen_sound_others();
    printf("test_queen_sound: all passed\n");
    return 0;
}
