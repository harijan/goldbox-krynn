#include "queen.h"

#include "arena.h"
#include "cast.h"
#include "combat.h"
#include "ecl.h"
#include "effect.h"
#include "field.h"
#include "round.h"

#include <string.h>

/* The Dark Queen of Krynn's pending lists of the exploding dead (part 39a). Three lists, each with a count and a running
 * flag: 0 BOZAK (148f:2ab8, filled by 0x9a at 78e4:2b1e; DS:c282 + 4j, count DS:bd4c, flag DS:b257), 1 ENCHANTED BOZAK
 * (148f:2c4f, 0xbc at 78e4:4147; DS:ad70 + 4j, DS:ad6e, DS:c6f2) and 2 ENCHANTED SIVAK (148f:2d9b, 0xbd at 78e4:41a7;
 * DS:adc4 + 4j, DS:ad6f, DS:c6f3). The guard 849a:000c runs each whose flag is clear, in that order, and the callers
 * are the turn's tail, a strike after each slot (52db:17a5), a spell's handler and a cast (849a), 0xa6 and 0xb6. Each
 * runner sets its flag and the damage type word (DS:bebd) to 0, walks its list 1..count (the count read again each
 * pass: a holder added in the pass runs in it), empties the list, runs the guard (its own flag keeps it out) and clears
 * its flag. Each holder explodes (its say, the blast or the spell, its status 10 skipped as a victim), then dies: active
 * 0, status 6, and its body laid (5837:0d55, cok_arena_kill). The original's undefined reads are cited stops. */

enum {
    THROES_BOZAK = 0,
    THROES_ENCHANTED_BOZAK = 1,
    THROES_ENCHANTED_SIVAK = 2,
    THROES_LIST_ENTRIES = 20,        /* entries 1 to 20 (a count above 20 is held at 20) */
    THROES_FRAME_LISTED = 8,         /* 148f:2ab8's frame holds 8 listed indices; a ninth zeroes its loop bound */
    THROES_STATUS_EXPLODING = 10,
    THROES_STATUS_DEAD = 6,
    THROES_ID_BOZAK = 0x9a,
    THROES_ID_ENCHANTED_BOZAK = 0xbc,
    THROES_ID_ENCHANTED_SIVAK = 0xbd,
    THROES_ICE_STORM = 0x57,         /* 2c4f: Ice Storm's area (DS:2f6a & 7) and handler (7fd8:28fb) */
    THROES_METEOR_SWARM = 0x7c,      /* 2d9b: Meteor Swarm's area (DS:3298 & 7) through the dispatch (849a:21b5) */
};

static bool throes_undefined(cok_adventure *game, const char *what)
{
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", what);
    return false;
}

/* The record of combatant index n (listed or copied), NULL where it has none. */
static cok_character *throes_combatant(const cok_combat *combat, uint8_t n)
{
    return n <= COK_COMBATANTS ? combat->combatant[n].character : NULL;
}

/* The death of e at the end of its entry (2ab8's 2bf8, 2c4f's and 2d9b's 2d44 and 2ea4): active 0, status 6, and the
 * body laid (5837:0d55 is cok_arena_kill, as cok_combat_kill's kill runs it; no berserk, so the stale byte is 0). */
static bool throes_lay(cok_adventure *game, cok_character *e)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_field_set8(L, e->record, COK_FIELD_ACTIVE, 0);
    cok_combat_set_field_word(cok_game_rules(game), e->record, COK_FIELD_STATUS, THROES_STATUS_DEAD);
    cok_arena_reachable also = cok_cast_reachable(game);
    return cok_arena_kill(game, e, 0, &also);
}

/* The list's holder at k: NULL is written through by the original (5837:0d55 at 0000:..), a stop. */
static cok_character *throes_holder(cok_adventure *game, unsigned list, unsigned k, const char *routine)
{
    cok_character *e = game->combat.throes[list][k];
    if (e == NULL) {
        throes_undefined(game, routine);
    } else if (e == &cok_arena_freed) {
        /* A holder whose list no guard ran before its record was freed (a death at the round's end, the battle then
         * over: cok_cast_forget): the original reads the freed far pointer. */
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%.13s: a listed holder's record was freed since (a list kept past "
                           "the battle that filled it)", routine);
        e = NULL;
    }
    return e;
}

/* Empty the list when its count is not 0 (the runners' end; 10d7:27a6 is a memset of the whole array). */
static void throes_empty(cok_combat *combat, unsigned list)
{
    if (combat->throes_count[list] == 0) return;
    combat->throes_count[list] = 0;
    memset(combat->throes[list], 0, sizeof combat->throes[list]);
}

/* 148f:2ab8, the BOZAK: "explodes." (row 10, waited), 1d6 of no-save damage to each other listed holder that is not
 * exploding (status 10), from the first listed (2..count, the copies kept in the frame) to the last. */
static bool throes_bozak_blast(cok_adventure *game, cok_character *e)
{
    cok_combat *combat = &game->combat;
    const cok_rules *rules = cok_game_rules(game);
    if (!cok_arena_say(game, e, "explodes.", 10, true)) return false;
    if (!cok_combat_list(combat, rules, cok_combat_x(combat, e->record), cok_combat_y(combat, e->record), 1, 0xff,
                         cok_combat_size(combat, e->record)))
        return throes_undefined(game, "the list of combatants around one (6b30:08d8) reads past its tables");
    if (combat->listed_count <= 1) return true;
    unsigned m = combat->listed_count - 1u;
    /* The copies are words from [bp-0x12]: a ninth lands on [bp-0x2] and its high byte (0) on the loop bound [bp-0x1],
     * so no one is hurt (2bf0: 1 > 0); a tenth overwrites the saved bp, an eleventh the return address. */
    if (m > THROES_FRAME_LISTED + 1)
        return throes_undefined(game, "dqk 148f:2ab8: a tenth listed around a BOZAK overwrites its saved bp (frame of 8)");
    if (m == THROES_FRAME_LISTED + 1) return true;
    uint8_t near[THROES_FRAME_LISTED + 1];
    for (unsigned j = 2; j <= combat->listed_count; ++j) near[j - 1] = combat->listed[j].index;
    for (unsigned k = 1; k <= m; ++k) {
        cok_character *t = throes_combatant(combat, near[k]);
        if (t == NULL) return throes_undefined(game, "a listed combatant has no record (148f:2ab8)");
        if (cok_combat_field_word(rules, t->record, COK_FIELD_STATUS) == THROES_STATUS_EXPLODING) continue;
        uint8_t d = cok_dice_count(&game->vm.seed, 1, 6, &game->effects.rolls.dice);
        if (!queen_cast_damage(game, t, d, 0, false)) return false;
    }
    return true;
}

/* 148f:2ab8: the BOZAK list, the blast of each holder, its death, the list emptied and the guard after it. */
static bool throes_bozak(cok_adventure *game)
{
    cok_combat *combat = &game->combat;
    combat->throes_running[THROES_BOZAK] = true;
    game->effects.rolls.damage_type = 0;
    for (unsigned k = 1; k <= combat->throes_count[THROES_BOZAK]; ++k) {
        cok_character *e = throes_holder(game, THROES_BOZAK, k, "dqk 148f:2ab8: a BOZAK in the list is NULL (5837:0d55)");
        if (e == NULL) return false;
        if (!throes_bozak_blast(game, e) || !throes_lay(game, e)) return false;
    }
    throes_empty(combat, THROES_BOZAK);
    if (!queen_pending_lists(game)) return false;
    combat->throes_running[THROES_BOZAK] = false;
    return true;
}

/* 148f:2c4f and 2d9b's targets (DS:c5df): every listed holder 1..count, the holder itself among them (listed 1). */
static bool throes_targets(cok_adventure *game)
{
    cok_combat *combat = &game->combat;
    for (unsigned j = 1; j <= combat->listed_count; ++j) {
        cok_character *t = throes_combatant(combat, combat->listed[j].index);
        if (t == NULL) return throes_undefined(game, "a listed combatant has no record (148f:2c4f's targets)");
        game->spell_targets[j] = t;
    }
    game->spell_target_count = combat->listed_count;
    return true;
}

/* The holder's cell is the spell's (DS:bd2c, bd49: spell_x, spell_y). */
static void throes_cell(cok_adventure *game, const cok_character *e)
{
    game->spell_x = cok_combat_x(&game->combat, e->record);
    game->spell_y = cok_combat_y(&game->combat, e->record);
}

/* The combatants round the spell's cell (5d71:07d7, size 1), the radius the spell's table gives (2c4f's Ice Storm
 * DS:2f6a & 7, 2d9b's Meteor Swarm DS:3298 & 7). */
static bool throes_listed(cok_adventure *game, unsigned spell)
{
    if (!cok_combat_list(&game->combat, cok_game_rules(game), game->spell_x, game->spell_y,
                         queen_spell_byte(game, spell, 7) & 7, 0xff, 1))
        return throes_undefined(game, "the list of combatants round the spell's cell (5d71:07d7) reads past its tables");
    return true;
}

/* 148f:2c4f, the ENCHANTED BOZAK: "explodes" (row 10, waited), the spell's cell is its cell, the targets listed round
 * it, the burst (queen_burst radius 2, slot 0x1a, sound 0x0c) and Ice Storm's handler called directly (not the
 * dispatch, so no guard after it but the runner's own). */
static bool throes_enchanted(cok_adventure *game)
{
    cok_combat *combat = &game->combat;
    combat->throes_running[THROES_ENCHANTED_BOZAK] = true;
    game->effects.rolls.damage_type = 0;
    for (unsigned k = 1; k <= combat->throes_count[THROES_ENCHANTED_BOZAK]; ++k) {
        cok_character *e = throes_holder(game, THROES_ENCHANTED_BOZAK, k,
                                         "dqk 148f:2c4f: an ENCHANTED BOZAK in the list is NULL (5837:0d55)");
        if (e == NULL) return false;
        throes_cell(game, e);
        if (!cok_arena_say(game, e, "explodes", 10, true) || !throes_listed(game, THROES_ICE_STORM)) return false;
        if (!throes_targets(game)) return false;
        game->effects.rolls.spell = THROES_ICE_STORM;
        if (!queen_burst(game, 2, 0x1a, 0x0c)) return false;
        queen_spell_fn *ice = queen_area_handler(THROES_ICE_STORM);
        if (ice == NULL) return throes_undefined(game, "dqk 148f:2c4f: Ice Storm has no handler (7fd8:28fb)");
        if (!ice(game) || !throes_lay(game, e)) return false;
    }
    throes_empty(combat, THROES_ENCHANTED_BOZAK);
    if (!queen_pending_lists(game)) return false;
    combat->throes_running[THROES_ENCHANTED_BOZAK] = false;
    return true;
}

/* 148f:2d9b, the ENCHANTED SIVAK: as 2c4f, but the selected record (DS:ad67, vm.character) is the holder for the spell
 * and is restored after it, and the spell is Meteor Swarm through the dispatch (849a:21b5: its handler and the guard). */
static bool throes_sivak(cok_adventure *game)
{
    cok_combat *combat = &game->combat;
    combat->throes_running[THROES_ENCHANTED_SIVAK] = true;
    game->effects.rolls.damage_type = 0;
    for (unsigned k = 1; k <= combat->throes_count[THROES_ENCHANTED_SIVAK]; ++k) {
        cok_character *e = throes_holder(game, THROES_ENCHANTED_SIVAK, k,
                                         "dqk 148f:2d9b: an ENCHANTED SIVAK in the list is NULL (5837:0d55)");
        if (e == NULL) return false;
        uint8_t *selected = game->vm.character;
        game->vm.character = e->record;
        throes_cell(game, e);
        if (!cok_arena_say(game, e, "explodes", 10, true) || !throes_listed(game, THROES_METEOR_SWARM)) return false;
        if (!throes_targets(game)) return false;
        game->effects.rolls.spell = THROES_METEOR_SWARM;
        if (!queen_spell_dispatch(game, THROES_METEOR_SWARM)) return false;
        game->vm.character = selected;
        if (!throes_lay(game, e)) return false;
    }
    throes_empty(combat, THROES_ENCHANTED_SIVAK);
    if (!queen_pending_lists(game)) return false;
    combat->throes_running[THROES_ENCHANTED_SIVAK] = false;
    return true;
}

bool queen_pending_lists(cok_adventure *game)
{
    cok_combat *combat = &game->combat;
    if (!combat->throes_running[THROES_BOZAK] && !throes_bozak(game)) return false;
    if (!combat->throes_running[THROES_ENCHANTED_BOZAK] && !throes_enchanted(game)) return false;
    if (!combat->throes_running[THROES_ENCHANTED_SIVAK] && !throes_sivak(game)) return false;
    return true;
}

/* The adders (78e4:2b1e for 0x9a, 4147 for 0xbc, 41a7 for 0xbd; event 0x0d, the holder's death). An active holder adds
 * nothing. Else its status is 10 (exploding, so a runner skips it as a victim) and it joins its list: the count up
 * (a wrap from 255 is 1), the holder stored while the count is at most 20, else the count held at 20 (the 21st stays at
 * status 10 and is not run). Then the holder's first node of its own id is removed (148f:017d, its handler only if the
 * node asks for one). */
bool queen_throes_add(cok_adventure *game, cok_character *holder, const cok_effect *effect)
{
    cok_combat *combat = &game->combat;
    const cok_character_layout *L = cok_game_rules(game)->character;
    unsigned list;
    switch (effect->id) {
    case THROES_ID_BOZAK: list = THROES_BOZAK; break;
    case THROES_ID_ENCHANTED_BOZAK: list = THROES_ENCHANTED_BOZAK; break;
    case THROES_ID_ENCHANTED_SIVAK: list = THROES_ENCHANTED_SIVAK; break;
    default: return throes_undefined(game, "a death handler on an id with no pending list (queen_lists.c)");
    }
    uint8_t *r = holder->record;
    if (cok_field_u8(L, r, COK_FIELD_ACTIVE) != 0) return true;
    cok_combat_set_field_word(cok_game_rules(game), r, COK_FIELD_STATUS, THROES_STATUS_EXPLODING);
    uint8_t count = (uint8_t)(combat->throes_count[list] + 1);
    if (count < 1) count = 1;
    if (count <= THROES_LIST_ENTRIES) {
        combat->throes[list][count] = holder;
        combat->throes_count[list] = count;
    } else {
        combat->throes_count[list] = THROES_LIST_ENTRIES;
    }
    return cok_effects_remove(&game->effects, holder, NULL, effect->id) || cok_adventure_effect_failed(game);
}
