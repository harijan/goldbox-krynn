/* Dark Queen's sound layer (part 54a2): the game's one sound call, 2023:0006,
 * with its number table; the toggles Alt-S (2023:0247) and Alt-T (2023:0272);
 * the play routine 1fd3:0176 (songs 1fd3:03d1, effects 1fd3:0306 and
 * 1fd3:034e, the stops and the waits between them); the beep 2102:0193 with
 * the speaker's and the Tandy's note writes (25ff:0079); and the silence
 * (25ff:005b). What is written, and when, is the original's; a wait is
 * returned in milliseconds for the caller to carry out, and the call comes
 * again with the same arguments after it. */

#include "queen_sound.h"
#include "ail.h"
#include "ailfx.h"
#include "sound.h"

#include <stdint.h>

void cok_queen_sound_init(cok_queen_sound *q)
{
    *q = (cok_queen_sound){0};
    q->on = q->effects_on = q->music_on = q->music_key = true;
    q->song = q->effect = -1;
}

/* Milliseconds for a count of crystal clocks, rounded up: the crystal is
 * 157,500,000 / 11 Hz (14,318,181.8). */
static unsigned clocks_to_ms(uint64_t clocks)
{
    return (unsigned)((clocks * 11000 + 157499999) / 157500000);
}

static void out(cok_sound *s, uint16_t port, uint8_t value)
{
    cok_sound_out(s, port, value);
}

/* 25ff:005b: the speaker's gate off, and on a Tandy the chip's volumes off. */
static void silence(cok_sound *s)
{
    out(s, 0x61, cok_sound_in(s, 0x61) & 0xfc);
    if (s->queen.tandy) {
        out(s, 0xc0, 0x9f);
        out(s, 0xc0, 0xbf);
        out(s, 0xc0, 0xdf);
        out(s, 0xc0, 0xff);
    }
}

/* At least 1 ms while an effect plays: its left time can be 0 for the
 * moment a sample ends (cok_ailfx_playing still true). */
static unsigned effect_wait(cok_sound *s)
{
    unsigned ms = cok_ailfx_left_ms(s, &s->ailfx);
    return ms > 0 ? ms : 1;
}

/* 2023:0247: Alt-S. The flag flips; off silences; the effects follow it. */
static void toggle_sound(cok_sound *s)
{
    cok_queen_sound *q = &s->queen;
    q->on = !q->on;
    if (!q->on) silence(s);
    q->effects_on = q->on;
}

/* 1fd3:01c3, 0216: number 0x28 (music on) and 0x29 (music off), which Alt-T
 * (2023:0272) sends by a flag of its own (DS:a847). */
static void music_set(cok_sound *s, bool on)
{
    cok_queen_sound *q = &s->queen;
    q->music_on = on;
    if (q->song >= 0) {
        cok_ail_volume(s, &s->ail, on ? 100 : 0);
        if (!on && q->speaker_music) {
            cok_ail_stop(s, &s->ail);
            q->song = -1;
        }
    }
}

/* 1fd3:027d, 0306 and 043f: the song stops and its slot is released. */
static void stop_song(cok_sound *s)
{
    if (s->queen.song >= 0) {
        cok_ail_stop(s, &s->ail);
        s->queen.song = -1;
    }
}

/* 1fd3:0358 (a digital effect's wait) and 1fd3:0467 (a song's): the digital
 * effect that plays ends before the next call; on the PWM row nothing. */
static unsigned end_effect(cok_sound *s, bool wait)
{
    cok_queen_sound *q = &s->queen;
    if (!q->digital || q->effect < 0) return 0;
    if (wait && cok_ailfx_playing(&s->ailfx)) return effect_wait(s);
    q->effect = -1;
    return 0;
}

/* 1fd3:034e (digital: the Sound Blaster's effects) and 1fd3:0306 (PWM: the
 * speaker's, which holds the machine for its whole length). */
static unsigned effect(cok_sound *s, unsigned n, bool wait)
{
    cok_queen_sound *q = &s->queen;
    if (q->digital) {
        unsigned ms;
        if (!q->effects_on) return 0;
        ms = end_effect(s, wait);
        if (ms > 0) return ms;
        if (cok_ailfx_play(s, &s->ailfx, n, 100)) q->effect = (int)n;
        return 0;
    }
    if (q->phase == 0) {
        stop_song(s); /* also with the sounds off */
        if (!q->on || !cok_ailfx_play(s, &s->ailfx, n, 100)) return 0;
        if (!wait) return 0;
        q->phase = 1;
    }
    if (cok_ailfx_playing(&s->ailfx)) return effect_wait(s);
    q->phase = 0;
    return 0;
}

/* 1fd3:03d1: songs 0x20-0x27 (file and sequence by the tables of 1f21 and
 * 1f31), n being the number less 0x20. */
static unsigned song(cok_sound *s, unsigned n, bool wait)
{
    static const uint8_t file[8] = {0, 1, 1, 1, 1, 1, 1, 2};
    static const uint8_t sequence[8] = {0, 0, 1, 2, 3, 4, 5, 0};
    cok_queen_sound *q = &s->queen;
    unsigned ms;
    stop_song(s);
    ms = end_effect(s, wait);
    if (ms > 0) return ms;
    if (!q->music_on && q->speaker_music) return 0;
    if (q->xmi[file[n]].bytes != NULL &&
        cok_ail_play(s, &s->ail, q->xmi[file[n]].bytes, q->xmi[file[n]].size, sequence[n],
                     q->music_on ? 100 : 0))
        q->song = sequence[n];
    return 0;
}

/* 2023:0006's number table, as its jump table has it: 0 and 1 toggle Alt-S
 * when the flag says so; 2 waits for the song's end, then silence; 0x28 and
 * 0x29 are the music on and off; 3-0x0f the effect n - 3 (when open and
 * with effects); 0x20-0x27 the song (open and with music); 0xff stops.
 * Anything else is refused. */
static unsigned number(cok_sound *s, unsigned n, bool wait)
{
    cok_queen_sound *q = &s->queen;
    if (n > 0x29 && n != 0xff) return 0;
    if (n == 0) {
        if (q->on) toggle_sound(s);
        return 0;
    }
    if (n == 1) {
        if (!q->on) toggle_sound(s);
        return 0;
    }
    if (n == 2) {
        if (q->song >= 0) {
            if (cok_ail_playing(&s->ail)) {
                if (wait) return 1;
            } else {
                q->song = -1;
            }
        }
        silence(s);
        return 0;
    }
    if (n == 0x28) {
        music_set(s, true);
        return 0;
    }
    if (n == 0x29) {
        music_set(s, false);
        return 0;
    }
    if (n == 0xff) {
        stop_song(s);
        return end_effect(s, wait);
    }
    if (n >= 3 && n <= 0x0f) return q->open && q->has_effects ? effect(s, n - 3, wait) : 0;
    if (n >= 0x20 && n <= 0x27) return q->open && q->has_music ? song(s, n - 0x20, wait) : 0;
    return 0; /* 0x10-0x1f: nothing in the table */
}

/* 2102:0193 and 25ff:0079: a note on channel 0-3 (the Tandy's chip, only on
 * a Tandy) or channel 4 (the speaker's gate and count). Nothing while the
 * sounds are off. */
static void note(cok_sound *s, unsigned channel, unsigned count, unsigned volume)
{
    if (!s->queen.on) return;
    if (channel < 4) {
        if (!s->queen.tandy) return;
        out(s, 0xc0, (uint8_t)(0x80 | channel << 5 | (count & 0x0f)));
        out(s, 0xc0, (uint8_t)((count >> 4) & 0x3f));
        out(s, 0xc0, (uint8_t)(0x90 | channel << 5 | (15 - (volume >> 3))));
        return;
    }
    if (count == 0) {
        out(s, 0x61, cok_sound_in(s, 0x61) & 0xfc);
        return;
    }
    out(s, 0x43, 0xb6);
    out(s, 0x42, (uint8_t)(count & 0xff));
    out(s, 0x42, (uint8_t)(count >> 8));
    out(s, 0x61, cok_sound_in(s, 0x61) | 3);
}

/* 2102:0193: two notes for 5 ticks, then their end and the holding to the
 * 6th tick. The notes are left out with the sounds off; the time is not. */
static unsigned beep(cok_sound *s, bool wait)
{
    cok_queen_sound *q = &s->queen;
    uint64_t end;
    if (q->phase == 0) {
        note(s, 2, 0xa9, 0x7f);
        note(s, 4, 0x712, 0x7f);
        q->start = s->now / COK_QUEEN_TICK;
        if (!wait) {
            note(s, 2, 0, 0);
            note(s, 4, 0, 0);
            return 0;
        }
        q->phase = 1;
    }
    if (q->phase == 1) {
        end = (q->start + 5) * COK_QUEEN_TICK;
        if (s->now < end) return clocks_to_ms(end - s->now);
        note(s, 2, 0, 0);
        note(s, 4, 0, 0);
        q->phase = 2;
    }
    end = (q->start + 6) * COK_QUEEN_TICK;
    if (s->now < end) return clocks_to_ms(end - s->now);
    q->phase = 0;
    return 0;
}

unsigned cok_queen_sound_call(cok_sound *s, cok_sound_call call, unsigned value, bool wait)
{
    cok_queen_sound *q = &s->queen;
    unsigned ms = 0;
    if (!wait) q->phase = 0;
    switch (call) {
    case COK_SOUND_COMMAND:
        ms = number(s, value, wait);
        break;
    case COK_SOUND_TOGGLE:
        toggle_sound(s);
        break;
    case COK_SOUND_MUSIC_TOGGLE:
        q->music_key = !q->music_key;
        music_set(s, q->music_key);
        break;
    case COK_SOUND_BEEP:
        ms = beep(s, wait);
        break;
    case COK_SOUND_QUIT:
        cok_ail_close(s, &s->ail);
        cok_ailfx_close(s, &s->ailfx);
        silence(s);
        q->has_music = q->has_effects = false;
        q->song = q->effect = -1;
        break;
    default:
        /* Champions' and Death Knights' calls: nothing here. */
        break;
    }
    return ms;
}
