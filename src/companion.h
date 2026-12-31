#ifndef COK_COMPANION_H
#define COK_COMPANION_H

#include "adventure.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The panel krynn shows beside the game's screen (Ctrl-Tab), in the manner
 * of the Gold Box Companion: a map of what the party has explored, the
 * party's hit points, experience and spell effects, in a battle its map or
 * a table of the combatants, and with cheats a character editor and a teleport. None of
 * it is the originals': it only reads the game, draws in a picture of its
 * own with its own font, and draws no random number, so that a game goes
 * the same with it or without it unless a cheat is clicked. It needs no
 * window, so that the tests draw and click it without one. */

enum {
    COK_COMPANION_WIDTH = 200,
    COK_COMPANION_HEIGHT = 300,
    COK_COMPANION_HITS = 160,
};

typedef enum { COK_COMPANION_MAIN, COK_COMPANION_EDIT, COK_COMPANION_SPELLS } cok_companion_page;

/* What a click on a part of the panel does. */
typedef enum {
    COK_COMPANION_OPEN,     /* A member (a): its editor. */
    COK_COMPANION_TELEPORT, /* The map: the square clicked. */
    COK_COMPANION_CHANGE,   /* The editor's row a, b up or down. */
    COK_COMPANION_SPELL,    /* Spell a, one memorized more or less (b). */
    COK_COMPANION_TURN_TO,  /* Page a. */
    COK_COMPANION_SCROLL,   /* The spells' list from row a. */
    COK_COMPANION_BATTLE,   /* A battle's table (a 1) or its map (0). */
} cok_companion_action;

typedef struct {
    int16_t x, y, w, h;
    cok_companion_action action;
    int16_t a, b;
} cok_companion_hit;

/* Initialize to {0}, then set game (NULL draws an empty panel) and cheats. */
typedef struct {
    cok_adventure *game;
    bool cheats;
    /* The panel as last drawn: a colour of the EGA's 16 a pixel. */
    uint8_t pixels[COK_COMPANION_WIDTH * COK_COMPANION_HEIGHT];
    cok_companion_page page;
    bool battle_table;  /* A battle as the table of combatants, not the map. */
    size_t member;      /* The editor's, by its place in the party. */
    int spell_top;
    /* Where the panel as last drawn takes clicks. */
    cok_companion_hit hits[COK_COMPANION_HITS];
    size_t hit_count;
    int map_left, map_top; /* The map's square shown at the top left, */
    int map_pitch;         /* and the pixels from one square to the next. */
} cok_companion;

/* Draw the panel as the game now is. */
void cok_companion_draw(cok_companion *c);

/* A click at pixel x, y of the panel as last drawn; many (Shift held)
 * changes by ten steps. Returns whether it did anything. The editor and
 * the teleport work only while the adventure's menu waits for a key
 * (game->at_commands), where nothing holds what they change. */
bool cok_companion_click(cok_companion *c, int x, int y, bool many);

/* The party on square x, y of the map, facing as it was, the view and the
 * status drawn again; the square's own event does not run, as it was not
 * walked onto. False, with nothing changed, off the map, outside a 3D area
 * or while the adventure's menu does not wait. */
bool cok_companion_teleport(cok_adventure *game, int x, int y);

/* The experience of record c towards its next level: of its classes that
 * can still rise, the least that one needs (*need), and whether some class
 * already has enough (*may). *need 0 where none can rise. */
void cok_companion_experience(const cok_rules *rules, const uint8_t *c, int32_t *need, bool *may);

#endif
