#ifndef COK_QUEEN_SOUND_H
#define COK_QUEEN_SOUND_H

/* Dark Queen's sound layer: what the game's sound call (2023:0006) and its
 * toggles (2023:0247, 0272) do with the devices of DQK.CFG: which song and
 * which effect play, what stops what, and what the game waits for (1fd3:0176,
 * 2102:0193, 25ff:0079 and 005b). It keeps one song and one effect, and
 * calls the drivers (ail.h, ailfx.h) and the ports (cok_sound_out). The
 * call itself, cok_queen_sound_call, is declared in sound.h, after the
 * call's enum. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct cok_sound;

enum { COK_QUEEN_SONG_FILES = 3, COK_QUEEN_TICK = 196608 }; /* the game's tick, 251e:00c6: 16384 PIT clocks = 196,608 crystal clocks, 13.73 ms */

typedef struct {
    bool open;            /* DS:acd8 is not 6 */
    bool has_music;       /* DS:1e5c: a music driver is there (also the MT-32, which is not ported: silent) */
    bool has_effects;     /* DS:1e5d */
    bool digital;         /* DS:1f01 == 0: effects by the Sound Blaster; else by the speaker's PWM */
    bool speaker_music;   /* DS:1eff == 3: the music on the PC speaker */
    bool tandy;           /* DS:cdc2: a Tandy, whose chip the beep uses too */
    bool on;              /* DS:cdc1: Alt-S */
    bool effects_on;      /* DS:24af */
    bool music_on;        /* DS:24b0: the music, as the last 0x28 or 0x29 left it */
    bool music_key;       /* DS:a847: Alt-T's own flag, which flips and sends 0x28 or 0x29 */
    int song;             /* DS:1f1f: the song's sequence, below 0 none */
    int effect;           /* DS:1f10: the effect last played, below 0 none */
    unsigned phase;       /* a call that waits after it began: 0 none */
    uint64_t start;       /* the beep's first tick */
    struct { uint8_t *bytes; size_t size; } xmi[COK_QUEEN_SONG_FILES], timbres, effects;   /* the files (54a3 loads and frees them) */
} cok_queen_sound;

void cok_queen_sound_init(cok_queen_sound *q);

#endif
