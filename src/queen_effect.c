#include "dark_queen.h"

#include "queen.h"
#include "queen_view.h"
#include "arena.h"
#include "attack.h"
#include "cast.h"
#include "combat.h"
#include "effect.h"
#include "field.h"
#include "items.h"
#include "party.h"
#include "queen_items.h"
#include "queen_camp.h"
#include "queen_levels.h"
#include "round.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* The Dark Queen of Krynn's own effect routines (dqk 78e4 and 7e76), the handlers the descriptor's
 * table maps to the kinds of spells.h's COK_FX_QUEEN_*: effect.c has no handler for them, so it runs
 * them through the game's own hook (effect.h's own), which is cok_dark_queen_effect here. Each case is
 * one routine, cited by its address in the descriptor's row (rules_dark_queen_magic.c), with the
 * original's behaviour read from its disassembly. The damage is the word rolls.amount16 (DS:ae55), with
 * its byte rolls.amount kept as the handlers read it (set_damage). */

/* 78e4:00a1 (id): the cancel. Id 0, or the pending effect is id: the damage (the word and its byte) and
 * the pending effect are cleared. */
static void cancel(cok_adventure *game, uint8_t id)
{
    cok_rolls *r = &game->effects.rolls;
    if (id == 0 || r->pending == id) {
        r->amount16 = 0;
        r->amount = 0;
        r->pending = 0;
    }
}

/* The damage word and its byte together (the writes of DS:ae55 and of the byte the handlers read). */
static void set_damage(cok_adventure *game, int16_t v)
{
    game->effects.rolls.amount16 = v;
    game->effects.rolls.amount = (uint8_t)v;
}

/* The level of the spell being cast (DS:27e9 + 0x16 * spell + 2). */
static uint8_t spell_level(cok_adventure *game)
{
    return queen_spell_byte(game, game->effects.rolls.spell, 2);
}

/* The effects' pool's count (19c2's): the nodes linked in the party's records (effect.c's pooled). */
static unsigned pooled(cok_adventure *game)
{
    unsigned n = 0;
    for (size_t i = 0; i < game->party.count; ++i)
        for (const cok_effect *e = game->party.members[i]->effects; e != NULL; e = e->next) ++n;
    return n;
}

/* 148f:19c2 (c, id, minutes, value, flag): the effect added. An id of 0 adds nothing. A full pool stops,
 * cited as effect.c's add does (the rules' pool_size nodes, pool_unported); out of memory fails. */
static bool add_raw(cok_adventure *game, cok_character *c, uint8_t id, uint16_t minutes, uint8_t value,
                    bool on_remove)
{
    const cok_rules_effects *E = &cok_game_rules(game)->effects;
    if (id == 0) return true;
    if (E->pool_size != 0 && pooled(game) >= E->pool_size) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "effect 0x%02x: the effects' pool is full (%u nodes; %s)",
                           id, E->pool_size, E->pool_unported);
        return false;
    }
    if (cok_character_add_effect(c, id, minutes, value, on_remove) != NULL) return true;
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory adding effect 0x%02x", id);
    return false;
}

/* 148f:19c2 for band c's Enlarge (queen_band_c.c): add_raw. */
bool queen_add_raw(cok_adventure *game, cok_character *c, uint8_t id, uint16_t minutes, uint8_t value, bool on_remove)
{
    return add_raw(game, c, id, minutes, value, on_remove);
}

/* 78e4:00bf (c, id, value, minutes), "again": while the curing flag (DS:b184) is set, nothing is added
 * (*added false); otherwise the effect is added with flag 1 (add_raw). */
static bool again(cok_adventure *game, cok_character *c, uint8_t id,
                                          uint8_t value, uint16_t minutes, bool *added)
{
    *added = false;
    if (game->effects.rolls.curing != 0) return true;
    if (!add_raw(game, c, id, minutes, value, true)) return false;
    *added = true;
    return true;
}

/* c's combat record: NULL outside a battle, where the 7e76 routines return at once (c->combat NULL). */
static cok_combat_record *block(cok_character *c)
{
    return c->combat;
}

/* effects-3: images, haste, slow, prayer, missiles, 0x38 */

/* A handler that reads its node, run with none (cok_effects_run's NULL): the port stops, cited. */
static bool no_node(cok_adventure *game, uint8_t id, unsigned cite)
{
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "effect 0x%02x (dqk 78e4:%04x) is run with no effect", id, cite);
    return false;
}

/* The selected member (vm.character, DS:ad67), NULL with none. */
static cok_character *selected_member(cok_adventure *game)
{
    if (game->vm.character == NULL) return NULL;
    size_t i = cok_party_index(&game->party, game->vm.character);
    return i < game->party.count ? game->party.members[i] : NULL;
}

/* 78e4:0580 (0x1c, Mirror Image; ev 5, 6, 9; applied_only). In mode 5 a d(value >> 5 + 1) (one draw, always) above
 * 1 takes an image, unless the images flag (rolls.images) is set and the spell being cast is none or its
 * SPELL_ALLIES word is not 0. The damage and the pending effect are cancelled, "lost an image" (row 10, waited),
 * and the value's high nibble counts down: the first 0x1c goes at 0, else the nibble is the new count. */
static bool images(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    enum { SPELL_ALLIES = 0x13 }; /* queen_cast.c's SPELL_ALLIES: a word, 0 for the caster's own side */
    cok_rolls *r = &game->effects.rolls;
    if (effect == NULL) return no_node(game, 0x1c, 0x0580);
    if (game->vm.mode != 5) return true;
    uint8_t d = cok_dice(&game->vm.seed, 1, (uint8_t)((effect->value >> 5) + 1));
    if (d <= 1) return true;
    if (r->images != 0 && (r->spell == 0 || queen_spell_word(game, r->spell, SPELL_ALLIES) != 0)) return true;
    cancel(game, 0);
    if (!cok_arena_say(game, c, "lost an image", 10, true)) return false;
    uint8_t n = (uint8_t)((effect->value >> 5) - 1);
    if (n == 0) return cok_effects_remove(&game->effects, c, NULL, 0x1c) || cok_adventure_effect_failed(game);
    effect->value = (uint8_t)((n << 5) | (effect->value & 0x1f));
    return true;
}

/* 78e4:06e8 (0x27, haste; ev 0x12; applied_only). The first time (bit 5 of the value clear) the value gains 0x20,
 * the holder "ages" (row 10, waited), its age (+0x52 word) goes up a year and the battle's aging is asked for.
 * Every time, the movement and the rate are doubled. */
static bool haste(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *r = &game->effects.rolls;
    if (effect == NULL) return no_node(game, 0x27, 0x06e8);
    if ((effect->value & 0x20) == 0) {
        effect->value = (uint8_t)(effect->value + 0x20);
        if (!cok_arena_say(game, c, "ages", 10, true)) return false;
        cok_field_set16(L, c->record, COK_FIELD_AGE, (uint16_t)(cok_field_u16(L, c->record, COK_FIELD_AGE) + 1));
        game->effects.aging = true;
    }
    r->movement = (uint8_t)(r->movement << 1);
    r->rate = (uint8_t)(r->rate << 1);
    return true;
}

/* 78e4:0877 (0x2a, slow; ev 0x12; applied_only). Unless the holder holds effect 0x96 (177e:1734), the movement and the
 * rate are halved. */
static void slow(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    if (cok_character_find_effect(c, 0x96) != NULL) return;
    r->movement = (uint8_t)(r->movement >> 1);
    r->rate = (uint8_t)(r->rate >> 1);
}

/* 78e4:09d3 (0x31, prayer; ev 0x0a, 0x0c, shared within 6; applied_only). The side in bit 7 of the value (0 or 1)
 * against the holder's side word (+0x66): equal, the save and the attack roll 1 better (011f); else both 1 worse. */
static bool prayer(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    cok_rolls *r = &game->effects.rolls;
    if (effect == NULL) return no_node(game, 0x31, 0x09d3);
    unsigned side = (unsigned)(effect->value & 0x80) >> 7;
    if (cok_combat_field_word(cok_game_rules(game), c->record, COK_FIELD_HOSTILE) == side) {
        r->save_roll = (uint8_t)(r->save_roll + 1);
        r->attack_roll = (uint8_t)(r->attack_roll + 1);
    } else {
        r->attack_roll = (uint8_t)(r->attack_roll - 1);
        r->save_roll = (uint8_t)(r->save_roll - 1);
    }
    return true;
}

/* 78e4:07d4 (a): the item the selected member a strikes with against a missile: NULL with no readied weapon (slot 0),
 * else the ammunition (51c2:10c3, cok_combat_ammunition) when it has one, else the weapon. The original calls it
 * twice (the NULL test and the bonus); the lookup draws nothing, so once is the same. */
static bool missile_item(cok_adventure *game, cok_character *a, const uint8_t **m)
{
    *m = NULL;
    size_t weapon = a->slots[0];
    if (weapon == 0 || weapon > a->item_count) return true;
    size_t item = 0;
    bool has = false;
    if (!cok_combat_ammunition(game, a, &item, &has)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "an item type past ITEMS reads past the table "
                                                    "(dqk 51c2:10c3, 78e4:07d4)");
        return false;
    }
    *m = a->items[(item != 0 ? item : weapon) - 1];
    return true;
}

/* 78e4:076e (a, c, 100): the attacker's readied weapon, and a distance (51c2:0b26, the hook) above 1, then one d100
 * (drawn; a chance of 100 is never exceeded): "Avoids it" (row 10, waited), the damage 0, the attack roll 0xff and
 * one hit less (rolls.hits[0]). */
static bool avoid(cok_adventure *game, cok_character *a, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    if (a->slots[0] == 0) return true;
    char why[200] = "";
    uint8_t d;
    if (!game->effects.distance(&game->effects, a->record, c->record, &d, why, sizeof why, game)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    if (d <= 1) return true;
    (void)cok_dice(&game->vm.seed, 1, 100);
    if (!cok_arena_say(game, c, "Avoids it", 10, true)) return false;
    set_damage(game, 0);
    r->attack_roll = 0xff;
    --r->hits[0];
    return true;
}

/* 78e4:0832 (0x29, Protection from Normal Missiles; ev 5; applied_only). The selected member's missile item (07d4)
 * with no bonus (+0x30 byte 0) avoids the blow from a square more than 1 away (076e). No selected member is read
 * through NULL in the original: the port stops, cited. */
static bool missiles(cok_adventure *game, cok_character *c)
{
    cok_character *a = selected_member(game);
    if (a == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:0832 reads the selected character (DS:ad67) "
                                                    "with none");
        return false;
    }
    const uint8_t *m;
    if (!missile_item(game, a, &m)) return false;
    if (m == NULL || m[cok_game_rules(game)->item_record.bonus] != 0) return true;
    return avoid(game, a, c);
}

/* 78e4:0acf (0x38, add invisibility; ev 8; not applied_only). Removed: in battle (mode 5) the first 0x19 goes. Not
 * removed: 0x19 for a minute, value 0x0c, flag 0 (148f:19c2). */
static bool add_invisible(cok_adventure *game, cok_character *c, bool removing)
{
    if (removing) {
        if (game->vm.mode != 5) return true;
        return cok_effects_remove(&game->effects, c, NULL, 0x19) || cok_adventure_effect_failed(game);
    }
    return add_raw(game, c, 0x19, 1, 0x0c, false);
}

/* effects-4: the 7e76 four */

/* 51c2:0920 (cok_combat_count_sides): a record on another side fails the run (dqk queen_ai.c's stop). */
static bool count_sides(cok_adventure *game)
{
    if (cok_combat_count_sides(&game->combat, &game->party, cok_game_rules(game), game->ambush))
        return true;
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "a record on a side other than 0 or 1 (+0x18a) counts "
                                                "past DS:6b2d (dqk 51c2:0920)");
    return false;
}

/* 7e76:007a (0x0b, charm; ev 0x0f, 0x11, 0x13, not applied_only). Removing puts c back on the side in
 * bit 6 of the value (the side word +0x66), and an NPC the charm made (+0x9b 0xb3) back to a player
 * (computer 0). Not removing, the first time (bit 5 of the value clear) takes hold: the value gains
 * c's side in bit 6 and 0x20 (a byte sum), the side becomes the value's bit 7, c is computer
 * controlled, an NPC (+0x9b bit 0x80 clear) becomes 0xb3, its block's target is NULL and the sides
 * are counted. Either way but removing, the morale is 100. With no block, nothing. */
static bool charm(cok_adventure *game, bool removing, cok_effect *effect, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_combat_record *cr = block(c);
    if (cr == NULL) return true;
    if (removing) {
        cok_combat_set_field_word(rules, c->record, COK_FIELD_HOSTILE, (unsigned)(effect->value & 0x40) >> 6);
        if (cok_field_u8(L, c->record, COK_FIELD_NPC) == 0xb3) {
            cok_field_set8(L, c->record, COK_FIELD_NPC, 0);
            cok_field_set8(L, c->record, COK_FIELD_COMPUTER, 0);
        }
        return true;
    }
    if ((effect->value & 0x20) == 0) {
        effect->value = (uint8_t)(effect->value +
                                  (uint8_t)(cok_field_u8(L, c->record, COK_FIELD_HOSTILE) << 6) + 0x20);
        cok_combat_set_field_word(rules, c->record, COK_FIELD_HOSTILE, effect->value >> 7);
        cok_field_set8(L, c->record, COK_FIELD_COMPUTER, 1);
        if ((cok_field_u8(L, c->record, COK_FIELD_NPC) & 0x80) == 0)
            cok_field_set8(L, c->record, COK_FIELD_NPC, 0xb3);
        cr->target = NULL;
        if (!count_sides(game)) return false;
    }
    game->effects.rolls.morale = 100;
    return true;
}

/* 7e76:012c (0x15, silence; ev 0x0f, applied_only; shared with the party within 1 by the holder's node).
 * A block that may use items is said "is Silenced" (row 10, waited, "is %s" DS:8674 with DS:6a42);
 * a pending spell is forgotten (cok_combat_forget, 177e:1346); the spell, may_use and may_cast are 0.
 * No turn ends and no spell is "lost". */
static bool silence(cok_adventure *game, cok_character *c)
{
    cok_combat_record *cr = block(c);
    if (cr == NULL) return true;
    if (cr->may_use != 0 && !cok_arena_say(game, c, "is Silenced", 10, true)) return false;
    if (cr->spell > 0) cok_combat_forget(cok_game_rules(game), c->record, cr->spell);
    cr->spell = 0;
    cr->may_use = 0;
    cr->may_cast = 0;
    return true;
}

/* 7e76:033f (0x23, confusion; ev 0x15, applied_only). One d100 by 7e76:0385's table: 1-10 runs away (the
 * effect 0x23 removed, the block forced and computer controlled, its target NULL, and 0x6f added for
 * ten minutes, "runs away"); 11-60 "is confused" and the turn ends; 61-80 berserk: 0x4d added, "goes
 * berserk", and 0x4d run (7e76:081f, berserk); 81-100 "is enraged". Then the save (type 4,
 * bonus -2) made removes the 0x23. */
static bool confused(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat_record *cr = block(c);
    if (cr == NULL) return true;
    uint8_t d = cok_dice(&game->vm.seed, 1, 100);
    if (d <= 10) {
        if (!cok_effects_remove(&game->effects, c, NULL, 0x23)) return cok_adventure_effect_failed(game);
        cr->forced = 1;
        cok_field_set8(L, c->record, COK_FIELD_COMPUTER, 1);
        if ((cok_field_u8(L, c->record, COK_FIELD_NPC) & 0x80) == 0)
            cok_field_set8(L, c->record, COK_FIELD_NPC, 0xb3);
        cr->target = NULL;
        if (!cok_cast_add_effect(game, c, 0x6f, 10, 0, true, 1, false, "runs away")) return false;
    } else if (d <= 60) {
        if (!cok_arena_flash(game, c, 1, "is confused")) return false;
        cok_arena_clear_text(game);
        cok_combat_end_turn(c);
    } else if (d <= 80) {
        if (!cok_cast_add_effect(game, c, 0x4d, 1, cok_field_u8(L, c->record, COK_FIELD_HOSTILE), true,
                                 1, false, "goes berserk"))
            return false;
        if (!cok_effects_run(&game->effects, c, 0x4d, NULL)) return cok_adventure_effect_failed(game);
    } else {
        if (!cok_arena_flash(game, c, 1, "is enraged")) return false;
        cok_arena_clear_text(game);
    }
    bool made;
    if (!queen_save(game, c, 4, 0xfe, &made)) return false;
    if (!made) return true;
    return cok_effects_remove(&game->effects, c, NULL, 0x23) || cok_adventure_effect_failed(game);
}

/* 7e76:0b3c (0x6f, terror; no event, applied_only is not its): only removing does anything: an NPC
 * the charm made (+0x9b 0xb3) goes back to a player (computer 0), and the block's forced is 0. With no
 * block, nothing (h_terror fails there). */
static bool terror(cok_adventure *game, cok_character *c, bool removing)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat_record *cr = block(c);
    if (cr == NULL || !removing) return true;
    if (cok_field_u8(L, c->record, COK_FIELD_NPC) == 0xb3) {
        cok_field_set8(L, c->record, COK_FIELD_NPC, 0);
        cok_field_set8(L, c->record, COK_FIELD_COMPUTER, 0);
    }
    cr->forced = 0;
    return true;
}

/* effects-5: timers. These run when their node is removed (its count-down) with flag 1, or when
 * called (0x22 by its spell); they read the node's value, so a run with no
 * node (cok_effects_run's NULL) is a stop: the original reads 0000:0003. */
static bool no_timer_node(cok_adventure *game, const char *routine)
{
    return cok_adventure_not_yet(game, "a timer run with no effect (its value is read at 0000:0003)",
                                 routine);
}

/* The timers' point of damage (poison 023d and wasting 0920): 1 of type 0, not saved, through
 * queen_cast_damage (148f:2214); then outside a battle the member's row of the party's list is drawn again
 * (5e22:0065). The caller has checked that the character has more than one hit point (+0x198). */
static bool ticking_damage(cok_adventure *game, cok_character *c)
{
    game->effects.rolls.damage_type = 0;
    if (!queen_cast_damage(game, c, 1, 0, false)) return false;
    if (game->vm.mode != 5) queen_party_row(game, c->record, c->record == game->vm.character);
    return true;
}

/* 78e4:023d (0x0f, poison; either flag): again(c, 0x1a, value, 10) (the original re-adds 0x1a, ROARK's
 * +1-to-hit id, not 0x0f; reproduced); added, and a character with more than one hit point takes the
 * ticking damage. */
static bool poison(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    if (effect == NULL) return no_timer_node(game, "dqk 78e4:023d");
    const cok_character_layout *L = cok_game_rules(game)->character;
    bool added;
    if (!again(game, c, 0x1a, effect->value, 10, &added)) return false;
    if (!added || cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) <= 1) return true;
    return ticking_damage(game, c);
}

/* 78e4:0696 (0x22, cause disease; applied_only): the handlers of 0x2b and 0x2c run with flag 0 and this
 * node (58e5, cok_effects_run), 0x2b first. */
static bool disease(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    if (!cok_effects_run(&game->effects, c, 0x2b, effect)) return cok_adventure_effect_failed(game);
    if (!cok_effects_run(&game->effects, c, 0x2c, effect)) return cok_adventure_effect_failed(game);
    return true;
}

/* 78e4:08ba (0x2b, strength drain; either flag): again(c, 0x2b, value, 60); added, a strength (+0x79)
 * above 3 "is weakened" (row 10, waited) and loses a point; else 0x1f for good (148f:19c2, with flag 0
 * and no test for the character holding it: COK's h_drain tests it). */
static bool drain(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    if (effect == NULL) return no_timer_node(game, "dqk 78e4:08ba");
    const cok_character_layout *L = cok_game_rules(game)->character;
    bool added;
    if (!again(game, c, 0x2b, effect->value, 60, &added)) return false;
    if (!added) return true;
    if (cok_field_u8_at(L, c->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH) > 3) {
        /* Outside a battle (a 0x2b counted down while walking or resting) 177e:156e says it in the camp's shape
         * (cok_arena_say's camp say: dark_queen.c's member_say, colour 7, with its wait). */
        if (!cok_arena_say(game, c, "is weakened", 10, true)) return false;
        cok_field_add8_at(L, c->record, COK_FIELD_SCORE, COK_SCORE_STRENGTH, -1);
        return true;
    }
    return add_raw(game, c, 0x1f, 0, 0xff, false);
}

/* 78e4:0920 (0x2c, wasting; either flag): again(c, 0x2c, value, 10); added, a character with more than
 * one hit point takes the ticking damage, one with a hit point or none gets 0x1f (no test for holding
 * it). */
static bool wasting(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    if (effect == NULL) return no_timer_node(game, "dqk 78e4:0920");
    const cok_character_layout *L = cok_game_rules(game)->character;
    bool added;
    if (!again(game, c, 0x2c, effect->value, 10, &added)) return false;
    if (!added) return true;
    if (cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) > 1) return ticking_damage(game, c);
    return add_raw(game, c, 0x1f, 0, 0xff, false);
}

/* part 32 (band c): feeblemind 0x44, berserk 0x4d */

/* The memorised spells' bytes (+0xce to +0x156: 0x89 of them, past the field's 0x4a) with bit 7 (cast) cleared:
 * 7e76:06f6's loop, also run by 7fd8:2a48 (queen_band_c.c). */
void queen_clear_cast_spells(const cok_character_layout *L, uint8_t *record)
{
    enum { MEMORIZED_BYTES = 0x89 };
    size_t at = cok_field_offset(L, COK_FIELD_MEMORIZED);
    for (unsigned i = 0; i < MEMORIZED_BYTES; ++i)
        if ((record[at + i] & 0x80) != 0) record[at + i] = 0;
}

/* 7e76:06f6 (0x44, feeblemind; applied_only, so a removal never reaches it: its own test is the same). With no block,
 * nothing. Else intelligence and wisdom are 3 (scores 1 and 2, the bytes at +0x7b and +0x7d), "loses intellect" (row
 * 10, waited). In a battle the block's may cast is 0 and a pending spell is forgotten, "lost a spell" (row 12, waited;
 * cok_combat_forget, as silence's), and the spell is 0. The memorised bytes' cast bits are cleared (outside a battle too). */
static bool feeblemind(cok_adventure *game, cok_character *c, bool removing)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat_record *cr = block(c);
    if (cr == NULL || removing) return true;
    cok_field_set8_at(L, c->record, COK_FIELD_SCORE, COK_SCORE_INTELLIGENCE, 3);
    cok_field_set8_at(L, c->record, COK_FIELD_SCORE, COK_SCORE_WISDOM, 3);
    if (!cok_arena_say(game, c, "loses intellect", 10, true)) return false;
    if (game->vm.mode == 5) {
        cr->may_cast = 0;
        if (cr->spell > 0) {
            if (!cok_arena_say(game, c, "lost a spell", 12, true)) return false;
            cok_combat_forget(cok_game_rules(game), c->record, cr->spell);
            cr->spell = 0;
        }
    }
    queen_clear_cast_spells(L, c->record);
    return true;
}

/* 7e76:081f (0x4d, berserk; not applied_only). With no block, nothing, removing or not (the block test is first). A
 * removal: an NPC 0xb3 goes back to a player (computer 0, NPC 0) and the side word (+0x66) is 0. Else the holder is
 * computer controlled (+0x18c 1) and its NPC is 0xb3 (0xb2 when bit 7 is set and it is not 0xb3); outside a battle that
 * is all. In a battle its target is NULL, the combatants are listed around it (cok_combat_list at range and direction
 * 0xff, its size), and its target is listed[2] (the nearest other: the list's stale entry when fewer are listed; past
 * the combatants, or with no character there, undefined). Its may cast is 0, its side word the target's side ^ 1, and
 * "goes berserk" (row 10, waited). */
static bool berserk(cok_adventure *game, cok_character *c, bool removing)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_combat_record *cr = block(c);
    if (cr == NULL) return true;
    if (removing) {
        if (cok_field_u8(L, c->record, COK_FIELD_NPC) == 0xb3) {
            cok_field_set8(L, c->record, COK_FIELD_NPC, 0);
            cok_field_set8(L, c->record, COK_FIELD_COMPUTER, 0);
        }
        cok_combat_set_field_word(rules, c->record, COK_FIELD_HOSTILE, 0);
        return true;
    }
    cok_field_set8(L, c->record, COK_FIELD_COMPUTER, 1);
    uint8_t npc = cok_field_u8(L, c->record, COK_FIELD_NPC);
    cok_field_set8(L, c->record, COK_FIELD_NPC, (npc & 0x80) == 0 || npc == 0xb3 ? 0xb3 : 0xb2);
    if (game->vm.mode != 5) return true;
    cok_combat *combat = &game->combat;
    cr->target = NULL;
    if (!cok_combat_list(combat, rules, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 0xff, 0xff,
                         cok_combat_size(combat, c->record))) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list of combatants around a berserk one (dqk 7e76:081f) "
                                                    "reads past its tables");
        return false;
    }
    uint8_t n = combat->listed[2].index;
    if (n > COK_COMBATANTS || combat->combatant[n].character == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "a berserk one's target is listed[2] (DS:c2f9), past the "
                                                    "combatants or with no record (dqk 7e76:08c5)");
        return false;
    }
    cok_character *tgt = combat->combatant[n].character;
    cr->target = tgt->record;
    cr->may_cast = 0;
    cok_combat_set_field_word(rules, c->record, COK_FIELD_HOSTILE,
                              cok_combat_field_word(rules, tgt->record, COK_FIELD_HOSTILE) ^ 1);
    return cok_arena_say(game, c, "goes berserk", 10, true);
}

/* 177e:0be2 on c (cok_character_stats); its error ends the run as undefined. */
static bool hammer_stats(cok_adventure *game, cok_character *c)
{
    char error[300];
    if (cok_character_stats(c, cok_game_rules(game), &game->item_types, error, sizeof error)) return true;
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", error);
    return false;
}

/* 78e4:0397 (0x17, the spiritual hammer; not applied_only: its removal runs it too). The hammer is the first item of type 6
 * named 0x79 (+0x28 6, +0x2b 0x79). Removing frees it (cok_character_remove_item: not unreadied first). Else, with none held
 * and fewer than 16 items (the record's count +0xc9, as last counted), a hammer is made: 0x3d bytes zeroed, +0x28 6, +0x2a 6,
 * +0x2b 0x79, +0x30 1, +0x37 0x17, +0x38 0x80, appended at the end. With the first hand empty (slots[0]) it is readied
 * through queen_item_ready (the selected member set to c around it) and its +0x32 is then 1 whatever the ready said. "Gains
 * an item" (row 10, waited). Every path ends in the stats (0be2). */
static bool hammer(cok_adventure *game, cok_character *c, bool removing)
{
    enum { ITEM_HAMMER_TYPE = 0x28, ITEM_HAMMER_HAND = 0x2a, ITEM_HAMMER_NAME = 0x2b, ITEM_HAMMER_BONUS = 0x30,
           ITEM_HAMMER_READIED = 0x32, ITEM_HAMMER_EFFECT = 0x37, ITEM_HAMMER_POWER = 0x38 };
    const cok_character_layout *L = cok_game_rules(game)->character;
    size_t at = c->item_count;
    for (size_t i = 0; i < c->item_count && at == c->item_count; ++i) {
        const uint8_t *it = c->items[i];
        if (it[ITEM_HAMMER_TYPE] == 6 && it[ITEM_HAMMER_NAME] == 0x79) at = i;
    }
    if (removing) {
        if (at < c->item_count) cok_character_remove_item(c, at);
        return hammer_stats(game, c);
    }
    if (at < c->item_count || cok_field_u8(L, c->record, COK_FIELD_ITEM_COUNT) >= 0x10) return hammer_stats(game, c);
    uint8_t item[COK_ITEM_SIZE];
    memset(item, 0, sizeof item);
    item[ITEM_HAMMER_TYPE] = 6;
    item[ITEM_HAMMER_HAND] = 6;
    item[ITEM_HAMMER_NAME] = 0x79;
    item[ITEM_HAMMER_BONUS] = 1;
    item[ITEM_HAMMER_EFFECT] = 0x17;
    item[ITEM_HAMMER_POWER] = 0x80;
    if (!cok_character_insert_item(c, c->item_count, item)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory making the spiritual hammer (dqk 78e4:0397)");
        return false;
    }
    size_t made = c->item_count - 1;
    if (c->slots[0] == 0) {
        uint8_t *caster = game->vm.character;
        game->vm.character = c->record;
        bool readied = queen_item_ready(game, c, made);
        game->vm.character = caster;
        if (!readied) return false;
        c->items[made][ITEM_HAMMER_READIED] = 1;
    }
    if (!cok_arena_say(game, c, "Gains an item", 10, true)) return false;
    return hammer_stats(game, c);
}

/* part 33 (band d): 0x77 fire absorb, 0x16 slow poison */

/* 78e4:2039 (0x77, Prot. from Fire; either flag, not applied_only: event 6's list, so any damage to the holder runs it).
 * Type 0 or any damage without the fire bit (type & 1) returns at once. Fire: the absorb is the value times 12 (a word).
 * Above the damage (signed), the absorb is taken from the damage, which is then 0, and the value becomes the rest / 12;
 * a value left above 0 keeps the effect. Else the damage is less the absorb. The first 0x77 goes (cok_effects_remove,
 * not necessarily this node). */
static bool fire_absorb(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    cok_rolls *r = &game->effects.rolls;
    if (effect == NULL) return no_node(game, 0x77, 0x2039);
    if ((r->damage_type & 1) == 0) return true;
    int16_t cap = (int16_t)(effect->value * 12);
    if (cap > (int16_t)r->amount16) {
        cap = (int16_t)(cap - (int16_t)r->amount16);
        set_damage(game, 0);
        effect->value = (uint8_t)((unsigned)cap / 12);
        if (effect->value != 0) return true;
    } else {
        set_damage(game, (int16_t)(r->amount16 - cap));
    }
    return cok_effects_remove(&game->effects, c, NULL, 0x77) || cok_adventure_effect_failed(game);
}

/* 78e4:0337 (0x16, Slow Poison; applied_only). A holder of 0x37 (poison) "dies from poison" (cok_combat_kill, status 6),
 * and keeps its 0x37 (COK's h_poisoned removes it). Then the curing flag is set while the first 0x0f goes (its timer adds
 * nothing), and cleared. */
static bool slow_poison(cok_adventure *game, cok_character *c)
{
    if (cok_character_find_effect(c, 0x37) != NULL && !cok_combat_kill(game, c, 6, "dies from poison")) return false;
    game->effects.rolls.curing = 1;
    bool ok = cok_effects_remove(&game->effects, c, NULL, 0x0f) || cok_adventure_effect_failed(game);
    game->effects.rolls.curing = 0;
    return ok;
}

/* part 35b (the undead's hits): the level drain 0x65 and 0x66, the paralysis 0x84 (0x9b) and 0x58, the mummy's 0xaa */

/* The holder's combat record, which these routines read the target from (+0x0b) with no test: none is read through NULL
 * (0000:000b), a stop cited by the routine. */
static cok_combat_record *hit_block(cok_adventure *game, cok_character *c, const char *routine)
{
    if (c->combat != NULL) return c->combat;
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s reads the combat record's target at 0000:000b with none", routine);
    return NULL;
}

/* The character of the record a combat record's target names: *t NULL for none. A record in no list (one freed since,
 * as &cok_arena_freed's for Energy Drain's freed first target) is read by the routine as it stands: undefined, cited. */
static bool hit_target(cok_adventure *game, const uint8_t *record, const char *routine, cok_character **t)
{
    *t = NULL;
    if (record == NULL) return true;
    size_t i = cok_party_index(&game->party, record);
    if (i < game->party.count) {
        *t = game->party.members[i];
        return true;
    }
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s reads a target record that is in no list (freed since)", routine);
    return false;
}

/* part 38i: the side changes, 7e76:09e8 (0x6b, turncoat) and 78e4:227f (0x88, the berserk side). Both turn the holder to
 * the other side: the colour (+0x9b: 0xb3, or 0xb2 for bit 7 set and not 0xb3; the same test in both). In a battle the
 * target is NULL, the combatants are listed around the holder (cok_combat_list at range and direction 0xff, its cell and
 * its size: 5837:0aea, 0b19 and 0b49), and the target is the list's pick, DS:b2f8[DS:c2f9] (listed[2]); the side word is
 * the target's ^ 1. The pick reads the listed[2] record, stale past the list's end: undefined past the combatants or with
 * no record, and undefined with an empty list (sides_turn). */
static void sides_colour(const cok_character_layout *L, cok_character *c)
{
    uint8_t npc = cok_field_u8(L, c->record, COK_FIELD_NPC);
    cok_field_set8(L, c->record, COK_FIELD_NPC, (npc & 0x80) == 0 || npc == 0xb3 ? 0xb3 : 0xb2);
}

static bool sides_turn(cok_adventure *game, cok_character *c, cok_combat_record *cr, const char *routine,
                       const char *pick)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    cr->target = NULL;
    if (!cok_combat_list(combat, rules, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 0xff, 0xff,
                         cok_combat_size(combat, c->record))) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list of combatants around a turned one (%s) reads past its "
                                                    "tables", routine);
        return false;
    }
    if (combat->listed_count == 0) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list around a turned one is empty: its pick (DS:c2f9, %s) "
                                                    "reads DS:b2f8 stale", pick);
        return false;
    }
    uint8_t n = combat->listed[2].index;
    if (n > COK_COMBATANTS || combat->combatant[n].character == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "a turned one's target (DS:b2f8[DS:c2f9], %s) is past the "
                                                    "combatants or has no record", pick);
        return false;
    }
    cok_character *tgt = combat->combatant[n].character;
    cr->target = tgt->record;
    cok_combat_set_field_word(rules, c->record, COK_FIELD_HOSTILE,
                              cok_combat_field_word(rules, tgt->record, COK_FIELD_HOSTILE) ^ 1);
    return true;
}

/* 7e76:09e8 (0x6b, turncoat; not applied_only). With no block nothing, removing or not (the block test is first). A
 * removal: an NPC 0xb3 goes back to 0, and the side word is the node's value (its byte, 0 extended); the computer flag is
 * kept. Else the holder is computer controlled, its colour set, and (the block being the battle's) the turn: its target
 * NULL, the list's pick the target, the side the target's ^ 1. No mode test, and no text. */
static bool sides_turncoat(cok_adventure *game, cok_character *c, cok_effect *effect, bool removing)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_combat_record *cr = block(c);
    if (cr == NULL) return true;
    if (removing) {
        if (cok_field_u8(L, c->record, COK_FIELD_NPC) == 0xb3) cok_field_set8(L, c->record, COK_FIELD_NPC, 0);
        cok_combat_set_field_word(rules, c->record, COK_FIELD_HOSTILE, effect->value);
        return true;
    }
    cok_field_set8(L, c->record, COK_FIELD_COMPUTER, 1);
    sides_colour(L, c);
    return sides_turn(game, c, cr, "dqk 7e76:09e8", "dqk 7e76:0a79");
}

/* 78e4:227f (0x88, the berserk side; not applied_only). Not removing: the holder is computer controlled and its colour set,
 * outside a battle (DS:ae57 not 5) that is all; in a battle the turn (sides_turn, on the block: hit_block stops where
 * there is none), its may cast 0 (+0x01) and "goes berserk" (row 10, waited). A removal, with no block test: an
 * NPC 0xb3 goes back to 0 with computer 0 (a colour 0xb2 keeps the computer flag), and the side word is 0. */
static bool sides_berserk(cok_adventure *game, cok_character *c, bool removing)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    if (removing) {
        if (cok_field_u8(L, c->record, COK_FIELD_NPC) == 0xb3) {
            cok_field_set8(L, c->record, COK_FIELD_NPC, 0);
            cok_field_set8(L, c->record, COK_FIELD_COMPUTER, 0);
        }
        cok_combat_set_field_word(rules, c->record, COK_FIELD_HOSTILE, 0);
        return true;
    }
    cok_field_set8(L, c->record, COK_FIELD_COMPUTER, 1);
    sides_colour(L, c);
    if (game->vm.mode != 5) return true;
    cok_combat_record *cr = hit_block(game, c, "dqk 78e4:22c2");
    if (cr == NULL) return false;
    if (!sides_turn(game, c, cr, "dqk 78e4:227f", "dqk 78e4:230d")) return false;
    cr->may_cast = 0;
    return cok_arena_say(game, c, "goes berserk", 10, true);
}

/* 8bcc:0e9c for the drain: the experience level asks of class k (the level a byte); a class with no row (a knight of no
 * order) is 177e:1f39's unset row, undefined. */
static bool drain_experience(cok_adventure *game, const uint8_t *r, unsigned level, unsigned k, int32_t *xp)
{
    char error[200];
    if (cok_queen_experience(cok_game_rules(game), r, level, k, xp, error, sizeof error)) return true;
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s (dqk 78e4:17dd, 8bcc:0e9c)", error);
    return false;
}

/* 78e4:158d (t): the memorised spells the spells a day no longer hold are forgotten. A mage (class 5 above 0) keeps one
 * more of list 2 by its order's moon (var 0x1f9 + order: 1 for 1, 2 for 2, else 0). The 0x89 bytes from +0xce, twice:
 * first those memorised (not 0, bit 7 clear), then those to memorise (bit 7 set). Each is counted at list * 9 + level - 1
 * (the spell table's word at +0 and byte at +2) in 36 words zeroed (2093:0015), against the spells a day of that list and
 * level (+0x166 + list * 9 + level): while short, counted; else, in the first pass, cleared unless the spells a day are not
 * 0, the moon's extra is not 0 and the list is 2, when the extra goes down; in the second pass cleared. The moon is read
 * only for a mage: one without a mage level over the count of list 2 reads the unset extra (undefined; off list 2 the byte
 * is cleared whatever the extra), as a count outside the 36 words does (a list past 3, or level 0). An order of 0 or past 6
 * reads the variable 0x1f9 + order past the named moons (part 48a; measured with 0 and 7). */
static bool drain_forget(cok_adventure *game, cok_character *t)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *r = t->record;
    int extra = -1; /* [bp-1], never set for one without a mage level */
    if (cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, 5) > 0) {
        uint8_t order = cok_field_u8(L, r, COK_FIELD_MAGIC_ORDER);
        /* var 0x1f9 + order for any order: the moons' phases (1-3), their days (4-6), and past them the variables after (78e4:15bc). */
        uint8_t moon = (uint8_t)cok_ecl_load_var(&game->vm, (uint16_t)(0x1f9 + order));
        extra = moon == 1 ? 1 : moon == 2 ? 2 : 0;
    }
    enum { MEMORIZED_BYTES = 0x89, LIST = 0, LEVEL = 2 };
    int16_t counts[36] = {0};
    size_t at = cok_field_offset(L, COK_FIELD_MEMORIZED);
    for (int pass = 0; pass < 2; ++pass)
        for (unsigned i = 0; i < MEMORIZED_BYTES; ++i) {
            uint8_t s = r[at + i];
            if (pass == 0 ? s == 0 || (s & 0x80) != 0 : (s & 0x80) == 0) continue;
            uint8_t id = s & 0x7f;
            uint16_t list = queen_spell_word(game, id, LIST);
            uint8_t level = queen_spell_byte(game, id, LEVEL);
            long index = (long)list * 9 + level - 1;
            if (index < 0 || index >= 36) {
                cok_adventure_fail(game, COK_ECL_UNDEFINED, "memorised spell 0x%02x (list %u, level %u) is counted "
                                   "outside the 36 words (dqk 78e4:158d)", id, list, level);
                return false;
            }
            /* +0x166 + list * 9 + level: the spells a day's first byte (+0x167) plus the count's index. */
            uint8_t a_day = r[cok_field_offset(L, COK_FIELD_SPELLS_A_DAY) + (size_t)index];
            if (counts[index] < a_day) {
                ++counts[index];
            } else if (pass == 1 || a_day == 0 || extra == 0 || list != 2) {
                r[at + i] = 0; /* an unset extra decides nothing off list 2: 0 or not, the byte is cleared */
            } else if (extra < 0) {
                cok_adventure_fail(game, COK_ECL_UNDEFINED, "a list 2 spell over the count of one without a mage level "
                                   "reads the unset moon's extra (dqk 78e4:158d, [bp-1] at 16b0)");
                return false;
            } else {
                --extra;
            }
        }
    return true;
}

/* 78e4:17dd (t, levels): the level drain. NULL t: nothing. Else "gets drained" (177e:156e, row 10, no wait) and the speed's
 * pause (1a62:0949); then for each level: over the seven classes, the count of those with a level or a level before a
 * drain (+0xa5, +0x9e: unsigned), and the class k of the highest level (a higher one takes it; an equal one above 0 takes
 * it when k's level asks more experience than its own: 8bcc:0e9c, signed); k is kept from one level to the next (an
 * unset k, no class with a level, is undefined). The level before a drain (+0x9e + k), the experience before (+0x48,
 * signed) and the most hit points before (+0xbe) keep the larger of their own and the present. The experience becomes
 * halfway into the level below (the level below's need plus half the difference, LDIV signed: 0 for level 1, from 0 for 2);
 * the level, above 0, goes down one; a level now at least the level changed class at (+0x92) loses its hit points
 * (86b8:380e: k's class bit, divided by the count, taken away), the levels are recomputed (8bcc:07f1) and the spells over
 * the spells a day forgotten (158d). At the end, no level left or no most hit points: "dies from draining" (148f:00d4,
 * status 8); else no hit points: "collapses from draining" (status 4). A drain by a script (PROGRAM 3, part 48a) runs it
 * too. */
bool queen_level_drain(cok_adventure *game, cok_character *t, uint8_t levels)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    if (t == NULL) return true;
    uint8_t *r = t->record;
    if (!cok_arena_say(game, t, "gets drained", 10, false)) return false;
    cok_arena_pause(game);
    int k = -1; /* [bp-0xe], set by the first walk with a level and kept */
    for (unsigned n = 1; n <= levels; ++n) {
        uint8_t count = 0, best = 0;
        for (unsigned i = 0; i < 7; ++i) {
            uint8_t level = cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, i);
            if (level > 0 || cok_field_u8_at(L, r, COK_FIELD_UNDRAINED_LEVEL, i) > 0) ++count;
            if (level > best) {
                best = level;
                k = (int)i;
            } else if (level == best && best != 0) {
                int32_t xp_k, xp_i;
                if (!drain_experience(game, r, level, (unsigned)k, &xp_k) ||
                    !drain_experience(game, r, best, i, &xp_i))
                    return false;
                if (xp_k > xp_i) k = (int)i;
            }
        }
        if (k < 0) {
            /* No class has a level. In a battle the original's class of a local never set is a stop. Outside one, k is 0:
             * the original's stale class (139 measured) reads and writes memorised bytes that are 0 by then, and with
             * every level 0 no class's experience or dice are used but row 0's need of level 0, which is 0. The arithmetic
             * below gives the original's result: best - 1 is 0xff, whose need is 0x7fffffff, so the experience is 0x40000000. */
            if (game->vm.mode == 5) {
                cok_adventure_fail(game, COK_ECL_UNDEFINED, "a drained record with no level drains the class of a local "
                                   "never set (dqk 78e4:18ac, [bp-0xe])");
                return false;
            }
            k = 0;
        }
        size_t ck = (size_t)k;
        uint8_t now = cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, ck);
        if (cok_field_u8_at(L, r, COK_FIELD_UNDRAINED_LEVEL, ck) <= now)
            cok_field_set8_at(L, r, COK_FIELD_UNDRAINED_LEVEL, ck, now);
        uint32_t xp = cok_field_u32(L, r, COK_FIELD_EXPERIENCE);
        if ((int32_t)cok_field_u32(L, r, COK_FIELD_UNDRAINED_EXPERIENCE) <= (int32_t)xp)
            cok_field_set32(L, r, COK_FIELD_UNDRAINED_EXPERIENCE, xp);
        uint8_t most = cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS);
        if (cok_field_u8(L, r, COK_FIELD_UNDRAINED_MAX_HIT_POINTS) <= most)
            cok_field_set8(L, r, COK_FIELD_UNDRAINED_MAX_HIT_POINTS, most);
        int32_t low = 0, high = 0;
        if (best == 2) {
            if (!drain_experience(game, r, best, (unsigned)k, &high)) return false;
        } else if (best != 1) {
            if (!drain_experience(game, r, (uint8_t)(best - 1), (unsigned)k, &low) ||
                !drain_experience(game, r, best, (unsigned)k, &high))
                return false;
        }
        int32_t half = (int32_t)((uint32_t)high - (uint32_t)low) / 2; /* 10d7:2a72, LDIV@ (signed) */
        cok_field_set32(L, r, COK_FIELD_EXPERIENCE, (uint32_t)half + (uint32_t)low);
        if (cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, ck) > 0) cok_field_add8_at(L, r, COK_FIELD_CLASS_LEVEL, ck, -1);
        if (cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, ck) >= cok_field_u8(L, r, COK_FIELD_CHANGE_LEVEL))
            cok_queen_hit_points(t, rules, &game->vm.seed, cok_data_held(rules->data, 0x63fa + (long)ck), count, false);
        if (!queen_levels(game, t)) return false;
        if (!drain_forget(game, t)) return false;
    }
    bool any = false;
    for (unsigned i = 0; i < 7; ++i)
        if (cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, i) > 0) any = true;
    if (!any || cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS) == 0) return cok_combat_kill(game, t, 8, "dies from draining");
    if (cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == 0) return cok_combat_kill(game, t, 4, "collapses from draining");
    return true;
}

/* 7e76:093b (0x65, the WRAITH's and Energy Drain's; ev 2, 3) and 0960 (0x66, the SPECTRE's and the VAMPIREs'): no flag
 * test (not applied_only). In a battle (mode 5) the target of the holder's combat record is drained of the row's levels
 * (1 or 2: 17dd). The node is not read, so a run with none (Energy Drain's) is the same. */
static bool drain_hit(cok_adventure *game, cok_character *c, uint8_t levels, const char *routine)
{
    if (game->vm.mode != 5) return true;
    cok_combat_record *cr = hit_block(game, c, routine);
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, routine, &t)) return false;
    return queen_level_drain(game, t, levels);
}

/* 78e4:0000 (c, 100, 0): the paralysis of c's combat record's target (kept in DS:bce3, rolls.target): its saving throw of
 * type 0, bonus 0 (148f:1886; the 100 is never read), then effect 0x34 (held) for ten minutes, value 0x0c, flag 0, kind
 * 1 with the save's result (148f:252c: a save made is "is Unaffected"), said "paralyzed" when c holds 0x58 (the LICH),
 * else "paralyzed by poison". A NULL target is read by the save (undefined). */
static bool paralyze(cok_adventure *game, cok_character *c, const char *routine)
{
    cok_combat_record *cr = hit_block(game, c, routine);
    if (cr == NULL) return false;
    game->effects.rolls.target = cr->target;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 78e4:0000", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:0024 (148f:1886) reads a NULL target's saving throw");
        return false;
    }
    bool made;
    if (!queen_save(game, t, 0, 0, &made)) return false;
    const char *text = cok_character_find_effect(c, 0x58) != NULL ? "paralyzed" : "paralyzed by poison";
    return cok_cast_add_effect(game, t, 0x34, 10, 0x0c, false, 1, made, text);
}

/* 78e4:12b5 (0x58, the LICH's; ev 2, 0x0e; applied_only). The distance from the holder to its combat record's target
 * (51c2:0b26, a NULL target too: the listing's last), and below 2 the paralysis (0000). */
static bool touch_paralyze(cok_adventure *game, cok_character *c)
{
    cok_combat_record *cr = hit_block(game, c, "dqk 78e4:12b5 (effect 0x58)");
    if (cr == NULL) return false;
    char why[200] = "";
    uint8_t d;
    if (!game->effects.distance(&game->effects, c->record, cr->target, &d, why, sizeof why, game)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    if (d >= 2) return true;
    return paralyze(game, c, "dqk 78e4:12b5 (effect 0x58)");
}

/* 78e4:3620 (0xaa, the MUMMY's; ev 2, 3; no flag test). The target of the holder's combat record (DS:bce3) holding 0x32 or
 * 0xd7 is left. Else 0xd7 for 0x3840 minutes, value 0xff, and 0xac for 0xa8c0 minutes, value 1d6 << 5 + 0x1f (a byte),
 * both flag 1 and with no event (148f:19c2), then "is Diseased" (177e:156e, row 10, waited). A NULL target's effects are
 * read through NULL (177e:1734): undefined. */
static bool mummy_rot(cok_adventure *game, cok_character *c)
{
    cok_combat_record *cr = hit_block(game, c, "dqk 78e4:3620 (effect 0xaa)");
    if (cr == NULL) return false;
    game->effects.rolls.target = cr->target;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 78e4:3620 (effect 0xaa)", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:3646 (177e:1734) reads a NULL target's effects");
        return false;
    }
    if (cok_character_find_effect(t, 0x32) != NULL || cok_character_find_effect(t, 0xd7) != NULL) return true;
    if (!add_raw(game, t, 0xd7, 0x3840, 0xff, true)) return false;
    uint8_t d = cok_dice(&game->vm.seed, 1, 6);
    if (!add_raw(game, t, 0xac, 0xa8c0, (uint8_t)((d << 5) + 0x1f), true)) return false;
    return cok_arena_say(game, t, "is Diseased", 10, true);
}

/* part 35c: hits on the undead (0x42, 0x67, 0xa8, 0xa9). None of the four tests the removing flag (none reads
 * [bp+0xe]), so none is applied_only: a removal runs them as a run does. */

/* 78e4:07d4 on the selected member (DS:ad67), the item the blow is struck with (missile_item): NULL where none is
 * readied. With no selected member 07d4 reads 0000:000c: the port stops, cited by the routine. */
static bool struck_item(cok_adventure *game, unsigned cite, cok_character **a, const uint8_t **m)
{
    *a = selected_member(game);
    *m = NULL;
    if (*a == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:%04x reads the selected character's weapon (DS:ad67, "
                                                    "78e4:07d4) with none selected", cite);
        return false;
    }
    return missile_item(game, *a, m);
}

/* 78e4:0e98 (0x42, SKEL WARRIOR's; ev 5; not applied_only). The item struck with (07d4) whose type's byte 7
 * (DS:ae3e + 16 * the item's type, unsigned) is 1 or below halves the damage word (idiv: signed). No item, nothing.
 * ITEMS' byte 7 is 0, 1 or 0x80; 0x43 (78e4:0eeb, part 38g's guard_type80) halves for bit 0x80 instead. A type past
 * ITEMS reads past
 * the table: the port stops, as queen_ai.c's type_of. */
static bool type7_half(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    cok_character *a;
    const uint8_t *m;
    if (!struck_item(game, 0x0e98, &a, &m)) return false;
    if (m == NULL) return true;
    uint8_t kind = m[cok_game_rules(game)->item_record.type];
    if (kind >= COK_ITEM_TYPES) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "an item type past ITEMS reads past the table (DS:ae3e, "
                                                    "dqk 78e4:0e98)");
        return false;
    }
    if (game->item_types.type[kind][7] <= 1) set_damage(game, (int16_t)(r->amount16 / 2));
    return true;
}

/* 78e4:0d35 (need), which 78e4:1a95 (0x67; ev 5; not applied_only) runs with 1: the damage word is 0 unless the item
 * struck with (07d4) has a bonus (+0x30) of need or more, compared unsigned (jae: a cursed bonus, 0xff, passes), or,
 * with no item, the selected member's race word (+0x58) is 7 and its highest level (+0x91, unsigned) is at least
 * (need - 1) * 2 + 5 as a byte (5 for 1). The row's value is the need (0d8c, 0x3c's, passes 3: part 37). */
static bool needs_bonus(cok_adventure *game, uint8_t need)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_character *a;
    const uint8_t *m;
    if (!struck_item(game, 0x0d35, &a, &m)) return false;
    if (m != NULL) {
        if (m[rules->item_record.bonus] >= need) return true;
    } else if (cok_combat_field_word(rules, a->record, COK_FIELD_RACE) == 7 &&
               cok_field_u8(rules->character, a->record, COK_FIELD_HIGHEST_LEVEL) >= (uint8_t)((need - 1) * 2 + 5)) {
        return true;
    }
    set_damage(game, 0);
    return true;
}

/* 78e4:35ca (0xa8, MUMMY's; ev 5, 6; not applied_only). A damage type (DS:bebd) with both fire (1) and magic (8) adds
 * the dice count of the last roll (DS:b7f4, rolls.dice, zero-extended) to the damage word. At event 5 the type is the
 * last one left: 52db:01dd clears it after the events (attack.c's order). */
static void fire_dice(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    if ((r->damage_type & 1) != 0 && (r->damage_type & 8) != 0) set_damage(game, (int16_t)(r->amount16 + r->dice));
}

/* 78e4:35e8 (0xa9, MUMMY's; ev 5; not applied_only). The item struck with (07d4) whose bonus (+0x30) is above 0,
 * signed (jle: a cursed 0xff does not), halves the damage word (idiv: signed). No item, nothing. */
static bool bonus_half(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    cok_character *a;
    const uint8_t *m;
    if (!struck_item(game, 0x35e8, &a, &m)) return false;
    if (m != NULL && (int8_t)m[cok_game_rules(game)->item_record.bonus] > 0)
        set_damage(game, (int16_t)(r->amount16 / 2));
    return true;
}

/* part 35d: the larger three of the undead (0x89 the GHAST's, 0xab the MUMMY's, 0x7c the VAMPIREs'), and 0x94,
 * which only 0x89 adds. None of the four reads its removing flag or its node: each runs alike either way. */

/* The combatant listed at k (DS:c2f3 + 3k, its index into DS:b2f8): NULL, after a stop, where the index is past the
 * combatants or names no record (the original reads +0x66 through the NULL far pointer). */
static cok_character *listed_record(cok_adventure *game, unsigned k, const char *routine)
{
    const cok_combat *combat = &game->combat;
    uint8_t n = k <= COK_COMBATANTS ? combat->listed[k].index : 0xff;
    cok_character *t = n <= COK_COMBATANTS ? combat->combatant[n].character : NULL;
    if (t == NULL)
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "a combatant listed (DS:c2f3 + 3 * %u) is past the combatants "
                                                    "or has no record, read through NULL (%s)", k, routine);
    return t;
}

/* 78e4:2391 (0x89, the GHAST's stench; ev 0x0f, the start of a turn). "emits an evil stench" (row 10, not waited, the
 * text through DS:3ad2), then the combatants around it are listed (5d71:07d7 at its cell, range 1, any direction, its
 * size). Each listed from the second to the count (DS:ae26 from 2 while not above DS:c2dd, both read again each time:
 * a save's shared effect lists again, 0369, and leaves its count) on another side (the words +0x66) makes a save of
 * type 4, bonus 0 (148f:1886); one failed by a target without 0x76 (177e:1734) flashes "Affected" on it (51c2:0731,
 * kind 1, through DS:3ace; no clear after) and adds 0x94 to the GHAST, not the target (148f:19c2: 0 minutes, value
 * 0xff, flag 0; one node for each failed save, reproduced). Outside a battle the say is the camp's (177e:156e) and the
 * list reads the battle's freed tables: a stop. */
static bool stench(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the GHAST's stench outside a battle (the camp's text, then the battle's "
                                           "list)", "dqk 78e4:2391 outside combat (177e:156e, 5d71:07d7)");
    if (!cok_arena_say(game, c, "emits an evil stench", 10, false)) return false;
    if (!cok_combat_list(combat, rules, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 1, 0xff,
                         cok_combat_size(combat, c->record))) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list of combatants around the GHAST (dqk 78e4:2391, "
                                                    "5d71:07d7) reads past its tables");
        return false;
    }
    for (uint8_t k = 2; k <= combat->listed_count; ++k) {
        cok_character *t = listed_record(game, k, "dqk 78e4:23f4");
        if (t == NULL) return false;
        if (cok_combat_field_word(rules, t->record, COK_FIELD_HOSTILE) ==
            cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE))
            continue;
        bool made;
        if (!queen_save(game, t, 4, 0, &made)) return false;
        if (made || cok_character_find_effect(t, 0x76) != NULL) continue;
        if (!cok_arena_flash(game, t, 1, "Affected")) return false;
        if (!add_raw(game, c, 0x94, 0, 0xff, false)) return false;
    }
    return true;
}

/* 78e4:250b (0x94, 0x89's on the GHAST; ev 0x0a): the attack roll (DS:bec5) 2 worse. */
static void nauseated(cok_adventure *game)
{
    game->effects.rolls.attack_roll = (uint8_t)(game->effects.rolls.attack_roll - 2);
}

/* 78e4:36db (0xab, the MUMMY's fear; ev 8, the battle's set-up). For each record of the whole list (DS:c6e5, in its
 * order) 0xab is removed first (017d, no node: the first; the holder's own too, so a second MUMMY's event 8 finds
 * none), then one that can act (+0x18b) on the side 51c2:08fd gives (1 where the holder's word +0x66 is 0, else 0)
 * makes a save of type 0 (148f:1886) with bonus 1 where its side counts 6 or more (DS:b7f2 by its word +0x66, the
 * sides as last counted, at the placement here) and 2 more for the race word (+0x58) 6. Then 1d4 (148f:1968) minutes
 * of 0x34 (paralysis), value 0x0c, flag 0, its save of kind 1 with the save's result (148f:252c, the cast's add: a
 * made save "is Unaffected"), "is paralyzed with fear" (DS:84b9). */
static bool mummy_fear(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    for (size_t i = 0; i < game->party.count; ++i) {
        cok_character *r = game->party.members[i];
        if (!cok_effects_remove(&game->effects, r, NULL, 0xab)) return cok_adventure_effect_failed(game);
        if (cok_field_u8(L, r->record, COK_FIELD_ACTIVE) == 0) continue;
        unsigned other = cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE) == 0 ? 1 : 0;
        unsigned side = cok_combat_field_word(rules, r->record, COK_FIELD_HOSTILE);
        if (side != other) continue;
        uint8_t bonus = game->combat.sides[side] >= 6 ? 1 : 0;
        if (cok_combat_field_word(rules, r->record, COK_FIELD_RACE) == 6) bonus = (uint8_t)(bonus + 2);
        bool made;
        if (!queen_save(game, r, 0, bonus, &made)) return false;
        uint8_t minutes = cok_dice(&game->vm.seed, 1, 4);
        if (!cok_cast_add_effect(game, r, 0x34, minutes, 0x0c, false, 1, made, "is paralyzed with fear"))
            return false;
    }
    return true;
}

/* 7e76:11d6 (0x7c, the VAMPIREs' gaze; on no event list). It is reached only through 78e4:58e5 with an id not fixed in
 * the code: 148f:017d's removal of a node with flag 1, or an item power (86b8:17f1, and 78e4:4f34's add on ready) with
 * +0x37 0x7c; the VAMPIREs' own nodes (MONCHA 32-35) have flag 0 and 0 minutes, so none of their records ever runs it.
 * The targets of Charm Person (0x0a) by the computer's aim (DS:c6ed: 52db:1f78 in a battle, its caster the selected
 * character, DS:ad67); done, the images flag (DS:c280) is set, the damage type is 0x10, "gazes" (row 10, waited),
 * the holder turns to the first target (5837:16dd, 09ab with image 1) and the missile (slot 0x13, 4 frames, delay
 * 0x32) flies from its cell to the spell's (DS:bd2c, bd49); the spell is 0x0a (DS:b2ea, left set) and its handler
 * runs (849a:21b5), then the flag is cleared. Outside a battle DS:c6ed is the camp's picker (2d99:0fd1): a stop. */
static bool gaze(cok_adventure *game, cok_character *c)
{
    enum { CHARM_PERSON = 0x0a };
    cok_combat *combat = &game->combat;
    cok_rolls *r = &game->effects.rolls;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the VAMPIREs' gaze outside a battle (DS:c6ed, the camp's targets)",
                                     "dqk 2d99:0fd1");
    cok_character *caster = selected_member(game);
    if (caster == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:1f78 reads the caster (DS:ad67) with none selected "
                                                    "(7e76:11d6)");
        return false;
    }
    bool done;
    if (!queen_targets(game, caster, CHARM_PERSON, true, &done)) return false;
    if (game->vm.abort || !done) return true;
    r->images = 1;
    r->damage_type = 0x10;
    if (!cok_arena_say(game, c, "gazes", 10, true)) return false;
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    uint8_t dir;
    if (!cok_combat_direction(combat, c, t, &dir)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no direction's wedge holds the gaze's target (5837:16dd, "
                                                    "7e76:11d6), where the original loops for ever");
        return false;
    }
    if (!cok_arena_pose(game, c, dir, 1, false)) return false;
    if (!cok_arena_missile_frames(game, 0x13)) return false;
    if (!cok_arena_missile(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), game->spell_x,
                           game->spell_y, 4, 0x32))
        return false;
    r->spell = CHARM_PERSON;
    if (!queen_spell_dispatch(game, CHARM_PERSON)) return false;
    r->images = 0;
    return true;
}

/* part 36c: the mages' fire touch (0x79, 0x6c) and the BAKALI's cold (0xc0), and the mages' mind guard (0x7b). The fire touch's
 * statics are mage_ named (sibling sub-parts). */

/* 7e76:0ad9 (0x79, and 0x6c, which shares it; ev 2 and 3: the attacker after its hit). In a battle the target of the holder's
 * combat record (+0x40, then +0x0b) takes 2d6 of fire and magic (damage type 9, DS:bebd) after a saving throw of type 4 and
 * bonus 0 (148f:1886: the save is drawn first). A made save halves the damage (148f:2214's kind 2); the dice count is kept
 * (DS:b7f4). Outside a battle nothing, and no draw. A NULL target does nothing. A NULL combat record is read through NULL
 * (undefined). Not effect.c's h_fire_touch: that draws before its save and saves type 0. */
static bool mage_fire_touch(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    if (game->vm.mode != 5) return true;
    if (c->combat == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:0ad9 reads the holder's combat block (+0x40) through NULL");
        return false;
    }
    cok_character *t;
    if (!hit_target(game, c->combat->target, "dqk 7e76:0ad9", &t)) return false;
    if (t == NULL) return true;
    r->damage_type = 9;
    bool made;
    if (!queen_save(game, t, 4, 0, &made)) return false;
    uint8_t total = cok_dice_count(&game->vm.seed, 2, 6, &r->dice);
    return queen_cast_damage(game, t, total, 2, made);
}

/* part 36d (the draconians' living powers): the BAAZ's grip 0xbb (78e4:3f58, event 5) and the KAPAK's venom 0xc7
 * (78e4:4830, events 2 and 3). Neither tests its removing flag, so neither is applied_only. */

/* 78e4:4050 (through 4111, 4127, 4137): the item a strike took from the member a (the grip's struck item, 07d4) is
 * unreadied (86b8:1965, the readied branch: cok_item_unready_routine), copied with its owner (+0x3d, the record) to the
 * end of the lost weapons (DS:b415: game->lost_weapons, the list freed at a battle's set-up), removed from the member
 * (177e:13d2: cok_character_remove_item, as the View's Drop does), the weapon slot 0 cleared and the panel drawn. The
 * stats are not recomputed here, as COK's effect_lose_weapon does not. */
static bool draconian_lose(cok_adventure *game, cok_character *a, const uint8_t *struck)
{
    size_t index = a->item_count;
    for (size_t i = 0; i < a->item_count && index == a->item_count; ++i)
        if (a->items[i] == struck) index = i;
    if (index == a->item_count) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:4050 loses an item the member does not hold");
        return false;
    }
    uint8_t *it = a->items[index];
    if (!cok_item_unready_routine(game, it)) return false;
    cok_lost_weapon *more = realloc(game->lost_weapons, (game->lost_weapon_count + 1) * sizeof *more);
    if (more == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "out of memory");
        return false;
    }
    game->lost_weapons = more;
    cok_lost_weapon *lost = &more[game->lost_weapon_count++];
    memcpy(lost->item, it, sizeof lost->item);
    lost->owner = a->record;
    cok_character_remove_item(a, index);
    a->slots[0] = 0;
    return cok_arena_panel(game, a);
}

/* 78e4:3f58 (0xbb, the BAAZ's grip; ev 5: the holder took damage, the attacker is the selected member, DS:ad67). In order:
 * the distance from the holder to the selected member (51c2:0b26) above 1 returns; a damage word of 0 returns; so does a
 * word the signed remainder of 3 (idiv) leaves non-zero. The struck item (07d4, struck_item: a stop with no selected
 * member) is looked up; then one d20 is drawn (the only draw here, and always after the three tests above) and the
 * selected member's dexterity byte less 3 (signed) above it returns. A spell being cast (rolls.spell) returns; no item
 * returns; a cursed item (+0x34) returns. A pending list running (DS:b257, DS:c6f2, DS:c6f3) is always empty in the
 * port, so it is not tested. Then "loses his weapon" (row 10, waited) on the member, and a spiritual hammer (type 6,
 * named 0x79: +0x28, +0x2b) returns after the words. Else draconian_lose. The distance with no selected member is the
 * listing's last entry (as touch_paralyze's NULL target). */
static bool draconian_grip(cok_adventure *game, cok_character *c)
{
    enum { ITEM_TYPE = 0x28, ITEM_NAME = 0x2b, ITEM_FLAG = 0x34 };
    cok_rolls *r = &game->effects.rolls;
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_character *a = selected_member(game);
    char why[200] = "";
    uint8_t d = 0;
    if (!game->effects.distance(&game->effects, c->record, a != NULL ? a->record : NULL, &d, why, sizeof why, game)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    if (d > 1) return true;
    if (r->amount16 == 0) return true;
    if (r->amount16 % 3 != 0) return true;
    cok_character *s;
    const uint8_t *m;
    if (!struck_item(game, 0x3f58, &s, &m)) return false;
    uint8_t roll = cok_dice(&game->vm.seed, 1, 20);
    if ((int)roll < (int)cok_field_u8_at(L, s->record, COK_FIELD_SCORE, COK_SCORE_DEXTERITY) - 3) return true;
    if (r->spell != 0) return true;
    if (m == NULL) return true;
    if (m[ITEM_FLAG] != 0) return true;
    if (!cok_arena_say(game, s, "loses his weapon", 10, true)) return false;
    if (m[ITEM_TYPE] == 6 && m[ITEM_NAME] == 0x79) return true;
    return draconian_lose(game, s, m);
}

/* 78e4:4830 (0xc7, the KAPAK's venom; ev 2, 3: the holder hit someone). The holder's combat target saves (148f:1886,
 * type 4, bonus -4); made, nothing. Else 3d6 are drawn and never read (148f:1968, the 3d6 passed to 0000 unused, as 0x84's
 * 100 is), and the holder's paralysis (paralyze: the target's save of type 0 and 0x34 for ten minutes, "paralyzed by
 * poison"). A NULL target is read by the save: a stop, cited. */
static bool draconian_venom(cok_adventure *game, cok_character *c)
{
    cok_combat_record *cr = hit_block(game, c, "dqk 78e4:4830 (effect 0xc7)");
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 78e4:4830 (effect 0xc7)", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:4849 (148f:1886) reads a NULL target's saving throw");
        return false;
    }
    bool made;
    if (!queen_save(game, t, 4, 0xfc, &made)) return false;
    if (made) return true;
    (void)cok_dice(&game->vm.seed, 3, 6);
    return paralyze(game, c, "dqk 78e4:4830 (effect 0xc7)");
}

/* part 36a: the dragons' cone breath (dqk 7e76:12a1, on event 0x0e; the ids 0x53 0x54 0x55 0x60 0xb4 and 0xca, each
 * row's own). The holder's node is the breath's count: its value is the breaths left. In round 0 (or above 3) it
 * is set to 3 first, and each breath takes one. The aim is the computer's Hold Person (0x17, queen_targets) by the
 * selected member, and the cone runs from the holder's cell to the spell's cell (queen_cone). Every target must be on
 * the other side from the holder (51c2:08fd, 1 where the holder's side word is 0), else the breath is cancelled: no
 * words, no damage, no turn end, and the value kept. */

enum { BREATH_CONE_HOLD_PERSON = 0x17 };

/* The breath's damage type (DS:bebd, not written by 0xca's paralysis, which leaves the stale type), its cone's width
 * and length, and the word it says. Only the six ids point here (7e76:12a1's table); any other stops. */
static bool breath_cone_shape(cok_adventure *game, uint8_t id, uint8_t *width, uint8_t *length, const char **word)
{
    cok_rolls *r = &game->effects.rolls;
    switch (id) {
    case 0x53:
    case 0x54:
        r->damage_type = 0x21;
        *width = 3;
        *length = 9;
        *word = "Fire";
        return true;
    case 0x55:
    case 0xca:
        /* 0xca draws a d2 (1df9:044d); on a 1 it paralyses in a wider, shorter cone (the stale type kept). */
        if (id == 0xca && cok_tp_random(&game->vm.seed, 2) == 1) {
            *width = 4;
            *length = 5;
            *word = "paralysis";
            return true;
        }
        r->damage_type = 0x22;
        *width = 3;
        *length = 7;
        *word = "cold";
        return true;
    case 0x60:
        r->damage_type = 0x20;
        *width = 1;
        *length = 6;
        *word = "acid";
        return true;
    case 0xb4:
        r->damage_type = 0x60;
        *width = 1;
        *length = 8;
        *word = "death";
        return true;
    default:
        return false;
    }
}

/* The breath after its count is set (the rest of 7e76:12a1 from 12c8 on). */
static bool breath_cone_fire(cok_adventure *game, cok_effect *node, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_combat *combat = &game->combat;
    cok_rolls *r = &game->effects.rolls;
    uint8_t width, length;
    const char *word;
    if (!breath_cone_shape(game, node->id, &width, &length, &word)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "effect 0x%02x is not a dragon's breath (dqk 7e76:12a1)", node->id);
        return false;
    }
    /* The damage is the holder's maximum hit points (+0x89), except 0x53's 24d10 + 12 (the dice count kept). */
    uint16_t damage = cok_field_u8(L, c->record, COK_FIELD_MAX_HIT_POINTS);
    if (node->id == 0x53) damage = (uint16_t)(cok_dice_count(&game->vm.seed, 0x18, 10, &r->dice) + 12);
    int8_t x = cok_combat_x(combat, c->record), y = cok_combat_y(combat, c->record);
    /* The aim: DS:c6ed (queen_targets) outside a battle is the camp's picker, a stop. */
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the dragons' cone breath outside a battle (DS:c6ed, the camp's targets)",
                                     "dqk 2d99:0fd1");
    cok_character *caster = selected_member(game);
    if (caster == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:1f78 reads the caster (DS:ad67) with none selected "
                                                    "(7e76:12a1)");
        return false;
    }
    bool done;
    if (!queen_targets(game, caster, BREATH_CONE_HOLD_PERSON, true, &done)) return false;
    if (game->vm.abort || !done) return true;
    if (!queen_cone(game, x, y, game->spell_x, game->spell_y, width, length)) return false;
    /* The side test (1447): a target on the holder's own side cancels the breath. */
    unsigned other = cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE) == 0 ? 1 : 0;
    bool on_side = true;
    for (unsigned i = 1; i <= game->spell_target_count; ++i) {
        cok_character *t = game->spell_targets[i];
        if (t == NULL) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "the breath's target is read through NULL (dqk 7e76:1447)");
            return false;
        }
        if (cok_combat_field_word(rules, t->record, COK_FIELD_HOSTILE) != other) on_side = false;
    }
    if (game->spell_target_count == 0 || !on_side) return true;
    char text[32];
    snprintf(text, sizeof text, "breathes %s", word);
    if (!cok_arena_say(game, c, text, 10, true)) return false;
    cok_character *t1 = queen_first_target(game);
    if (t1 == NULL) return false;
    uint8_t dir;
    if (!cok_combat_direction(combat, c, t1, &dir)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no direction's wedge holds the breath's first target (dqk "
                                                    "5837:16dd, 7e76:12a1), where the original loops for ever");
        return false;
    }
    if (!cok_arena_panel(game, c)) return false;
    if (!cok_arena_pose(game, c, dir, 1, false)) return false;
    if (!cok_arena_missile_frames(game, 0x13)) return false;
    /* The missile goes to the first target's cell (not the spell's). */
    if (!cok_arena_missile(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record),
                           cok_combat_x(combat, t1->record), cok_combat_y(combat, t1->record), 1, 0x1e))
        return false;
    for (unsigned i = 1; i <= game->spell_target_count; ++i) {
        cok_character *t = game->spell_targets[i];
        bool made;
        if (!queen_save(game, t, 3, 0, &made)) return false;
        if (node->id == 0xca) {
            /* 0xca's loop paralyses on either branch, the cold one too (the original's quirk, kept). */
            if (!cok_cast_add_effect(game, t, 0x34, 10, 0x0c, false, 1, made, "paralyzed")) return false;
        } else if (!queen_cast_damage(game, t, damage, 2, made)) {
            return false;
        }
    }
    node->value = (uint8_t)(node->value - 1);
    cok_combat_end_turn(c);
    return true;
}

/* 7e76:12a1 (0x53 0x54 0x55 0x60 0xb4 0xca; ev 0x0e). The images flag (DS:c280) is set for the run and cleared at its
 * end (the aim clears it too). A value of 0 breathes nothing (no draw); 0 or above 3 in round 0 is set to 3. */
static bool breath_cone_run(cok_adventure *game, cok_effect *node, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    if (node == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "a dragon's cone breath (dqk 7e76:12a1) is run with no effect");
        return false;
    }
    r->images = 1;
    if (r->round == 0 || node->value > 3) node->value = 3;
    bool ok = node->value == 0 || breath_cone_fire(game, node, c);
    r->images = 0;
    return ok;
}

/* part 36b: the dragons' steam, poison and lightning breath (dqk 7e76:0ebf and 10ab, the events 0x0e of 0xcc and 0x5a,
 * and of 0x5b). Each keeps its node's value as the original does: 0ebf sets it to 3 only in round 0 (no cap: a value of
 * 0xff stays 0xff, 0xfe after a breath), 10ab sets it to 3 in round 0 or above 3. */

/* The breath's caster: the selected member (DS:ad67, the aim's caster). Outside a battle the camp's targets (2d99:0fd1)
 * are a stop; with no one selected the caster is read through NULL (52db:1f78): a stop. cite is the routine's address. */
static cok_character *breath_caster(cok_adventure *game, unsigned cite)
{
    if (game->vm.mode != 5) {
        cok_adventure_not_yet(game, "a dragon's breath outside a battle (DS:c6ed, the camp's targets)",
                              "dqk 2d99:0fd1");
        return NULL;
    }
    cok_character *caster = selected_member(game);
    if (caster == NULL)
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:1f78 reads the caster (DS:ad67) with none selected "
                                                    "(dqk 7e76:%04x)", cite);
    return caster;
}

/* 7e76:0ebf, the steam (0xcc, "breathes steam", DS:871b) and the poison (0x5a, "breathes poison", DS:872a): the flag
 * 1 (images) is set first, then at round 0 the value is 3, and at 0 nothing happens. The computer's aim (spell 0x82)
 * and the cone of width 0xff and length 3 (849a:19ff) from the dragon's cell to the spell's, with no side test: no
 * target, no words, no turn end. Else the breath is said (row 10, waited), the dragon turns to the first target and
 * the missile (slot 0x13, 1 frame, delay 0x1e) flies to its cell; each target saves by type 3 and takes the dragon's
 * maximum hit points (+0x89) or half (save kind 2). Then the value drops and the turn ends. Every exit clears the flag. */
static bool breath_wide_body(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    enum { SPELL_CONE_AIM = 0x82 };
    cok_combat *combat = &game->combat;
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *r = &game->effects.rolls;
    if (effect == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "effect 0x5a or 0xcc (dqk 7e76:0ebf) is run with no effect");
        return false;
    }
    r->images = 1;
    if (r->round == 0) effect->value = 3;
    if (effect->value == 0) return true;
    cok_character *caster = breath_caster(game, 0x0ebf);
    if (caster == NULL) return false;
    int8_t x = cok_combat_x(combat, c->record), y = cok_combat_y(combat, c->record);
    bool done;
    if (!queen_targets(game, caster, SPELL_CONE_AIM, true, &done)) return false;
    if (game->vm.abort || !done) return true;
    if (!queen_cone(game, x, y, game->spell_x, game->spell_y, 0xff, 3)) return false;
    if (game->spell_target_count == 0) return true;
    r->damage_type = 0x20;
    bool steam = effect->id == 0xcc;
    if (!cok_arena_say(game, c, steam ? "breathes steam" : "breathes poison", 10, true)) return false;
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    uint8_t dir;
    if (!cok_combat_direction(combat, c, t, &dir)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no direction's wedge holds the breath's first target (5837:16dd, "
                                                    "7e76:0ebf), where the original loops for ever");
        return false;
    }
    if (!cok_arena_panel(game, c)) return false;
    if (!cok_arena_pose(game, c, dir, 1, false)) return false;
    if (!cok_arena_missile_frames(game, 0x13)) return false;
    if (!cok_arena_missile(game, x, y, cok_combat_x(combat, t->record), cok_combat_y(combat, t->record), 1, 0x1e))
        return false;
    uint8_t amount = cok_field_u8(L, c->record, COK_FIELD_MAX_HIT_POINTS);
    for (unsigned i = 1; i <= game->spell_target_count; ++i) {
        cok_character *u = game->spell_targets[i];
        if (u == NULL) continue;
        bool made;
        if (!queen_save(game, u, 3, 0, &made)) return false;
        if (!queen_cast_damage(game, u, amount, 2, made)) return false;
    }
    effect->value = (uint8_t)(effect->value - 1);
    cok_combat_end_turn(c);
    return true;
}

static bool breath_wide_run(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    bool ok = breath_wide_body(game, c, effect);
    game->effects.rolls.images = 0; /* 0ebf's end: every exit clears the flag */
    return ok;
}

/* 7e76:10ab, the lightning (0x5b, "breathes lightning", DS:873a; ev 0x0e). The value is 3 in round 0 or above 3; at 0
 * nothing happens, and the flag is not touched. Else the damage type is 0x24 and Lightning Bolt's aim (spell 0x33, the
 * computer's, an area kind picked "as empty too") runs: no target is no words and no turn end. Else the breath is said
 * (row 10, waited) and the dragon turns to the first target (spell_targets[1], NULL a stop: 5837:16dd reads it), sound
 * 9, the missile (slot 0x14, 4 frames, delay 0x32) flies from its cell to the spell's, then queen_bolt (9, the
 * dragon's maximum hit points, the walk and each hit's save are queen_bolt's). The value drops, the turn ends. */
static bool breath_bolt_run(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    enum { SPELL_LIGHTNING_BOLT = 0x33 };
    cok_combat *combat = &game->combat;
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *r = &game->effects.rolls;
    if (effect == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "effect 0x5b (dqk 7e76:10ab) is run with no effect");
        return false;
    }
    if (r->round == 0 || effect->value > 3) effect->value = 3;
    if (effect->value == 0) return true;
    cok_character *caster = breath_caster(game, 0x10ab);
    if (caster == NULL) return false;
    r->damage_type = 0x24;
    bool done;
    if (!queen_targets(game, caster, SPELL_LIGHTNING_BOLT, true, &done)) return false;
    if (game->vm.abort || !done) return true;
    if (!cok_arena_say(game, c, "breathes lightning", 10, true)) return false;
    cok_character *t = game->spell_targets[1];
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 5837:16dd reads the lightning's first target through NULL "
                                                    "(7e76:10ab)");
        return false;
    }
    uint8_t dir;
    if (!cok_combat_direction(combat, c, t, &dir)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no direction's wedge holds the lightning's first target (5837:16dd, "
                                                    "7e76:10ab), where the original loops for ever");
        return false;
    }
    if (!cok_arena_panel(game, c)) return false;
    if (!cok_arena_pose(game, c, dir, 1, false)) return false;
    cok_arena_sound(game, 9);
    if (!cok_arena_missile_frames(game, 0x14)) return false;
    if (!cok_arena_missile(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), game->spell_x,
                           game->spell_y, 4, 0x32))
        return false;
    uint8_t amount = cok_field_u8(L, c->record, COK_FIELD_MAX_HIT_POINTS);
    if (!queen_bolt(game, 9, amount, false)) return false;
    effect->value = (uint8_t)(effect->value - 1);
    cok_combat_end_turn(c);
    return true;
}

/* part 36f: the AURAKs' breath and energy bolt (0x97). 78e4:259d is on no event list and no code pushes 0x97 as an id
 * (the scan of every segment finds the constant only in 0xa0's and 0xa3's removals, 148f:017d(c, 0x97, NULL)), and 017d
 * runs a handler only for a node of flag 1 (the AURAKs' MONCHA nodes are flag 0). So only a flag-1 removal reaches it,
 * and no ported path makes one: ported for completeness, with repo tests (as 0x7c). The breath and the bolts are read
 * from the disassembly. */

/* The combatants around c (5d71:07d7 at its cell, range 1, any direction, size 1): the last listed (from 2) on another
 * side (the words +0x66 unequal) is *found, NULL for none. Outside a battle the list reads the battle's freed tables:
 * a stop. */
static bool aurak_find(cok_adventure *game, cok_character *c, cok_character **found)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    *found = NULL;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the AURAKs' breath outside a battle (the battle's list)",
                                     "dqk 78e4:259d outside combat (5d71:07d7)");
    if (!cok_combat_list(combat, rules, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 1, 0xff, 1)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list of combatants around the AURAKs (dqk 78e4:259d, "
                                                    "5d71:07d7) reads past its tables");
        return false;
    }
    for (uint8_t k = 2; k <= combat->listed_count; ++k) {
        cok_character *t = listed_record(game, k, "dqk 78e4:2635");
        if (t == NULL) return false;
        if (cok_combat_field_word(rules, t->record, COK_FIELD_HOSTILE) !=
            cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE))
            *found = t;
    }
    return true;
}

/* The breath on found (26a1..273c): "Breathes!" (row 10, waited), a type-3 save (148f:1886, bonus 0). Made: 10 damage
 * (queen_cast_damage's save kind 0 changes nothing when saved). Failed: 20 damage, then 0x21 "is blinded" (0 minutes,
 * value 0, flag 0, save kind 0 and not saved), then the holder's turn ends (51c2:0c11: only a failed save ends it
 * here). */
static bool aurak_breathe(cok_adventure *game, cok_character *c, cok_character *found)
{
    bool made;
    if (!cok_arena_say(game, c, "Breathes!", 10, true)) return false;
    if (!queen_save(game, found, 3, 0, &made)) return false;
    if (made) return queen_cast_damage(game, found, 10, 0, true);
    if (!queen_cast_damage(game, found, 20, 0, false)) return false;
    if (!cok_cast_add_effect(game, found, 0x21, 0, 0, false, 0, false, "is blinded")) return false;
    cok_combat_end_turn(c);
    return true;
}

/* One energy bolt at t (2802..280d, and 2827..284a for the second): 1d8 + 2 of damage (148f:199e's dice count stored in
 * rolls.dice; the byte of cok_dice_count is zero-extended, and 1d8 + 2 never passes 10), kind 0, not saved. */
static bool aurak_bolt(cok_adventure *game, cok_character *t)
{
    uint16_t amount = (uint16_t)(cok_dice_count(&game->vm.seed, 1, 8, &game->effects.rolls.dice) + 2);
    return queen_cast_damage(game, t, amount, 0, false);
}

/* The energy bolts (2754..285a): the computer's aim (queen_targets, spell 0x82, the selected member casting) until two
 * bolts are fired or no target is picked (targets[1] NULL, or not done: no read of it). Each fires "Fires An Energy
 * Bolt!" (row 10, waited), the missile (slot 0x13, one frame, delay 0x1e) from the holder's cell to the target's, and a
 * bolt. A target still active after the first gets a second bolt at once, without a new missile, and the loop ends.
 * The holder's turn ends once any bolt is fired. Outside a battle the aim is the camp's picker (2d99:0fd1): a stop. */
static bool aurak_bolts(cok_adventure *game, cok_character *c)
{
    cok_combat *combat = &game->combat;
    const cok_character_layout *L = cok_game_rules(game)->character;
    enum { AURAK_AIM = 0x82 }; /* the spell the computer aims (DS:c6ed's 0x82) */
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the AURAKs' energy bolts outside a battle (DS:c6ed, the camp's targets)",
                                     "dqk 2d99:0fd1");
    cok_character *caster = selected_member(game);
    if (caster == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:1f78 reads the caster (DS:ad67) with none selected "
                                                    "(78e4:259d)");
        return false;
    }
    bool ended = false;
    unsigned n = 0;
    while (n < 2) {
        bool done;
        if (!queen_targets(game, caster, AURAK_AIM, true, &done)) return false;
        if (game->vm.abort) return true;
        if (game->spell_targets[1] == NULL || !done) break;
        cok_character *t = queen_first_target(game);
        if (t == NULL) return false;
        ++n;
        if (!cok_arena_say(game, c, "Fires An Energy Bolt!", 10, true)) return false;
        if (!cok_arena_missile_frames(game, 0x13)) return false;
        if (!cok_arena_missile(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record),
                               cok_combat_x(combat, t->record), cok_combat_y(combat, t->record), 1, 0x1e))
            return false;
        if (!aurak_bolt(game, t)) return false;
        if (cok_field_u8(L, t->record, COK_FIELD_ACTIVE) != 0 && n == 1) {
            if (!aurak_bolt(game, t)) return false;
            ++n;
        }
        ended = true;
    }
    if (ended) cok_combat_end_turn(c);
    return true;
}

/* 78e4:259d (0x97; no flag test). The node's value is 3 in round 0 (no cap). A first d100 above 75 does nothing. Else,
 * with a value, a second d100 at or under 25 breathes on the last combatant around c on another side, if one is
 * listed: the value counts down. Otherwise (value 0, the second draw above 25, or none listed) the bolts. */
static bool aurak_run(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    cok_rolls *r = &game->effects.rolls;
    if (effect == NULL) return no_node(game, 0x97, 0x259d);
    if (r->round == 0) effect->value = 3;
    if (cok_dice(&game->vm.seed, 1, 100) > 75) return true;
    if (effect->value != 0 && cok_dice(&game->vm.seed, 1, 100) <= 25) {
        cok_character *found;
        if (!aurak_find(game, c, &found)) return false;
        if (found != NULL) {
            if (!aurak_breathe(game, c, found)) return false;
            effect->value = (uint8_t)(effect->value - 1);
            return true;
        }
    }
    return aurak_bolts(game, c);
}

/* part 37a: the IRON GOLEM and the fire monsters (dqk 78e4). Their statics are golem_ named (sibling sub-parts). */

/* The acting record (DS:ad67, vm.character) as its combatant's character, a monster's too (selected_member reads the
 * party only). NULL after a stop, where the battle lists none: the original reads the record through the pointer. */
static cok_character *golem_attacker(cok_adventure *game, unsigned cite)
{
    uint8_t k = game->vm.character != NULL ? cok_combat_index(&game->combat, game->vm.character) : 0;
    cok_character *a = k != 0 ? game->combat.combatant[k].character : NULL;
    if (a == NULL)
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk %04x reads the selected character (DS:ad67) with none "
                                                    "in the battle", cite);
    return a;
}

/* 78e4:1115 (0x4f, the IRON GOLEM; ev 6 and 9; no flag test). With fire (1) and magic (8): "Is Healed." (row 10, waited),
 * and the hit points (a byte) take the sum of them and the damage word, added as a word (no wrap): the maximum (a byte) if
 * that is below the sum, else the sum's low byte. Else, with electricity (4): 0x2a (Slow) added raw (148f:19c2: 3 minutes,
 * value 0xff, flag 0; no event 9, no save), "is Slowed" (row 10, waited). The damage and the pending effect cancelled
 * after either (00a1(0), always). */
static bool golem_iron(cok_adventure *game, cok_character *c)
{
    enum { SLOW = 0x2a };
    cok_rolls *r = &game->effects.rolls;
    const cok_character_layout *L = cok_game_rules(game)->character;
    if ((r->damage_type & 1) != 0 && (r->damage_type & 8) != 0) {
        if (!cok_arena_say(game, c, "Is Healed.", 10, true)) return false;
        uint16_t sum = (uint16_t)(cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) + (uint16_t)r->amount16);
        uint16_t max = cok_field_u8(L, c->record, COK_FIELD_MAX_HIT_POINTS);
        uint8_t hp = max < sum ? (uint8_t)max : (uint8_t)sum;
        cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, hp);
    } else if ((r->damage_type & 4) != 0) {
        if (!add_raw(game, c, SLOW, 3, 0xff, false)) return false;
        if (!cok_arena_say(game, c, "is Slowed", 10, true)) return false;
    }
    cancel(game, 0);
    return true;
}

/* 78e4:2214 (0x86, the FIRE MINION's cold; ev 6; no flag test): with cold (2) the damage word doubles (shl, a word). */
static void golem_cold_double(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    if ((r->damage_type & 2) != 0) set_damage(game, (int16_t)(r->amount16 * 2));
}

/* 78e4:2228 (0x87, the FIRE MINION's fire; ev 6; no flag test). With fire (1): with magic (8) too, "is healed" (row 10,
 * waited) and the hit points take the damage's low byte added as a byte (a sum past 255 wraps), capped at the maximum
 * (unsigned bytes). Then any fire is cancelled (00a1(0)), and only with fire. */
static bool golem_fire_fed(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    const cok_character_layout *L = cok_game_rules(game)->character;
    if ((r->damage_type & 1) == 0) return true;
    if ((r->damage_type & 8) != 0) {
        if (!cok_arena_say(game, c, "is healed", 10, true)) return false;
        uint8_t hp = (uint8_t)(cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) + (uint8_t)r->amount16);
        uint8_t max = cok_field_u8(L, c->record, COK_FIELD_MAX_HIT_POINTS);
        if (hp > max) hp = max;
        cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, hp);
    }
    cancel(game, 0);
    return true;
}

/* 78e4:1b39 (0x70, the fire shield; ev 5: the holder's damage roll; applied_only). The attacker (the acting record) at a
 * distance of 2 or more (51c2:0b26, from the attacker) does nothing. Else the damage word doubles, and stays doubled: above
 * 0 (signed), the attacker takes it as magic (damage type 8, spell 0x55, Fire Shield's), "gets zapped" (row 10, waited),
 * as 148f:2214 with kind 0 and not saved. Then the damage type, the spell and the holder's own damage (the old word) are
 * restored, whatever the cast did. A removal does nothing (its test). */
static bool golem_fire_shield(cok_adventure *game, cok_character *c, bool removing)
{
    enum { FIRE_SHIELD_SPELL = 0x55 };
    cok_rolls *r = &game->effects.rolls;
    if (removing) return true;
    cok_character *a = golem_attacker(game, 0x1b39);
    if (a == NULL) return false;
    char why[200] = "";
    uint8_t d;
    if (!game->effects.distance(&game->effects, a->record, c->record, &d, why, sizeof why, game)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    if (d >= 2) return true;
    int16_t old = r->amount16;
    set_damage(game, (int16_t)(old * 2));
    if (r->amount16 <= 0) return true; /* the doubled damage is left as it is (the original's quirk) */
    uint8_t type = r->damage_type, spell = r->spell;
    r->damage_type = 8;
    r->spell = FIRE_SHIELD_SPELL;
    bool ok = cok_arena_say(game, a, "gets zapped", 10, true) &&
              queen_cast_damage(game, a, (uint16_t)r->amount16, 0, false);
    r->damage_type = type;
    r->spell = spell;
    set_damage(game, old);
    return ok;
}

/* 78e4:2152 (0x85, the FIRE MINION's burst; on no event list: reached only by a repo test's cok_effects_run or a flag-1
 * removal). The holder's cell is the spell's (DS:bd2c, bd49); queen_burst (radius 1, slot 0x19, sound 0x0c), then the
 * combatants round the cell (5d71:07d7: range 1, any direction, the holder's size). From the second listed to the count
 * (read again each time) each takes 1d6 of fire (damage type 1, the dice count kept) as 148f:2214, kind 0, not saved. */
static bool golem_minion_burst(cok_adventure *game, cok_character *c)
{
    cok_combat *combat = &game->combat;
    const cok_rules *rules = cok_game_rules(game);
    cok_rolls *r = &game->effects.rolls;
    game->spell_x = cok_combat_x(combat, c->record);
    game->spell_y = cok_combat_y(combat, c->record);
    if (!queen_burst(game, 1, 0x19, 0x0c)) return false;
    if (!cok_combat_list(combat, rules, game->spell_x, game->spell_y, 1, 0xff, cok_combat_size(combat, c->record))) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list of combatants round the FIRE MINION (dqk 78e4:2152, "
                                                    "5d71:07d7) reads past its tables");
        return false;
    }
    for (uint8_t k = 2; k <= combat->listed_count; ++k) {
        cok_character *t = listed_record(game, k, "dqk 78e4:2152");
        if (t == NULL) return false;
        r->damage_type = 1;
        uint16_t amount = cok_dice_count(&game->vm.seed, 1, 6, &r->dice);
        if (!queen_cast_damage(game, t, amount, 0, false)) return false;
    }
    return true;
}

/* part 37b: the spiders' poison (0x40, 0x56) and the UMBER HULK's gaze (0x46). The statics are spider_ named (sibling
 * sub-parts). */

/* 7e76:05b9 (holder, bonus: a signed byte): the poisonous bite. The holder's combat record (+0x40) NULL returns at once.
 * Else its target (+0x0b) is kept in DS:bce3 and read by 177e:1734 for 0x92: a target holding it takes its value on the
 * bonus (a negative bonus becomes 0 instead). The target saves of type 0 with that bonus (148f:1886), then 0x37 is added
 * with value 0xff and no minutes, "is POISONED" (kind 1: "is Unaffected" for a made save, 148f:252c), the pause
 * (1a62:0949), and a target holding 0x37 is killed (148f:00d4: status 6, "is killed"). A target read through NULL is
 * undefined. 0x37 itself does nothing (COK_FX_NOTHING). */
static bool spider_poison(cok_adventure *game, cok_character *c, int8_t bonus)
{
    cok_combat_record *cr = c->combat;
    if (cr == NULL) return true;
    cok_rolls *r = &game->effects.rolls;
    r->target = cr->target;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:05b9", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:05b9 reads the target through NULL (177e:1734)");
        return false;
    }
    cok_effect *node = cok_character_find_effect(t, 0x92);
    if (node != NULL) {
        if (bonus < 0) bonus = 0;
        else bonus = (int8_t)((uint8_t)bonus + node->value);
    }
    bool made;
    if (!queen_save(game, t, 0, (uint8_t)bonus, &made)) return false;
    if (!cok_cast_add_effect(game, t, 0x37, 0, 0xff, false, 1, made, "is POISONED")) return false;
    cok_arena_pause(game);
    if (cok_character_find_effect(t, 0x37) != NULL && !cok_combat_kill(game, t, 6, "is killed")) return false;
    return true;
}

/* 78e4:0f6b (0x46; ev 0x0e: the computer's fight turn; applied_only): the UMBER HULK's gaze. The computer's targets for
 * Poison (queen_targets, DS:c6ed; the caster is the selected member, DS:ad67, as the gaze's) are picked; the first target
 * (DS:c5e3, kept in DS:bce3 before the done test) is gazed at only when it is at distance 1 (51c2:0b26, below 2). The damage
 * type 0x10 is left in DS:bebd (0x7e's save reads it, 35a), "gazes..." is said with no wait (row 10), the missile (slot 0x14,
 * 4 frames, delay 0x2d) flies from the holder's cell to the target's. A save of type 4 (bonus 0) made ends it, and a target
 * holding 0x7e (immune) too. Else 1d10 + 2 minutes of 0x23 (confusion) with the value the holder's byte at +0x66 and flag 1
 * (on removal), "stares blankly". The turn is not ended here. */
static bool spider_gaze(cok_adventure *game, cok_character *c)
{
    enum { POISON = 0x44 };
    cok_rolls *r = &game->effects.rolls;
    cok_combat *combat = &game->combat;
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the UMBER HULK's gaze outside a battle (DS:c6ed, the camp's targets)",
                                     "dqk 2d99:0fd1");
    cok_character *caster = selected_member(game);
    if (caster == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:1f78 reads the caster (DS:ad67) with none selected "
                                                    "(78e4:0f6b)");
        return false;
    }
    bool done;
    if (!queen_targets(game, caster, POISON, true, &done)) return false;
    cok_character *first = game->spell_targets[1];
    r->target = first != NULL && first != &cok_arena_freed ? first->record : NULL;
    if (game->vm.abort || !done) return true;
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    char why[200] = "";
    uint8_t d;
    if (!game->effects.distance(&game->effects, c->record, t->record, &d, why, sizeof why, game)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    if (d >= 2) return true;
    r->damage_type = 0x10;
    if (!cok_arena_say(game, c, "gazes...", 10, false)) return false;
    if (!cok_arena_missile_frames(game, 0x14)) return false;
    if (!cok_arena_missile(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record),
                           cok_combat_x(combat, t->record), cok_combat_y(combat, t->record), 4, 0x2d))
        return false;
    bool made;
    if (!queen_save(game, t, 4, 0, &made)) return false;
    if (made || cok_character_find_effect(t, 0x7e) != NULL) return true;
    uint8_t dice = cok_dice(&game->vm.seed, 1, 10);
    uint16_t minutes = (uint16_t)(dice + 2);
    uint8_t value = cok_field_u8(L, c->record, COK_FIELD_HOSTILE);
    return cok_cast_add_effect(game, t, 0x23, minutes, value, true, 1, false, "stares blankly");
}

/* part 38e: the stoning and paralysing gazes (0x3a, 0x72). The statics are gazes_ named (sibling sub-parts). */

/* 78e4:0b50 and 78e4:1c12's shared look (0x3a with spell 0x82, 0x72 with spell 0x0a, Charm Person): the computer's aim
 * (queen_targets, DS:c6ed; the caster the selected member, DS:ad67), then the side test on target 1 (DS:c5e3), which
 * the original reads whether or not the aim found one: a NULL or freed target 1 is read through NULL (a stop, cited
 * `side`). The target must be on the other side from the holder (51c2:08fd: 1 where the holder's side word is 0), else
 * the aim is not done. Done: 0x72 sets the damage type 0x10 (DS:bebd, 1c59), "gazes..." is said by the holder with no
 * wait (row 10), and the missile (slot 0x14, 4 frames, delay 0x2d) flies from the holder's cell to the target's. Then,
 * if the holder has 0x3b and the victim 0x48, "reflects it!" (row 0x0c, said by the victim), the missile flies back, and
 * the victim is the holder. *victim is the target the end works on; *go is false where the routine ends. */
static bool gazes_look(cok_adventure *game, cok_character *c, uint8_t spell, bool type10, const char *routine,
                       const char *side, cok_character **victim, bool *go)
{
    cok_combat *combat = &game->combat;
    cok_rolls *r = &game->effects.rolls;
    const cok_rules *rules = cok_game_rules(game);
    *go = false;
    *victim = NULL;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "a stoning or paralysing gaze outside a battle (DS:c6ed, the camp's targets)",
                                     "dqk 2d99:0fd1");
    cok_character *caster = selected_member(game);
    if (caster == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:1f78 reads the caster (DS:ad67) with none selected (%s)",
                           routine);
        return false;
    }
    bool done;
    if (!queen_targets(game, caster, spell, true, &done)) return false;
    if (game->vm.abort) return true;
    cok_character *t = game->spell_targets[1];
    if (t == NULL || t == &cok_arena_freed) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s reads target 1 %s (DS:c5e3)", side,
                           t == NULL ? "through NULL" : "freed since");
        return false;
    }
    unsigned other = cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE) == 0 ? 1 : 0;
    if (cok_combat_field_word(rules, t->record, COK_FIELD_HOSTILE) != other) done = false;
    if (!done) return true;
    r->target = t->record;
    if (type10) r->damage_type = 0x10;
    if (!cok_arena_say(game, c, "gazes...", 10, false)) return false;
    if (!cok_arena_missile_frames(game, 0x14)) return false;
    if (!cok_arena_missile(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record),
                           cok_combat_x(combat, t->record), cok_combat_y(combat, t->record), 4, 0x2d))
        return false;
    if (cok_character_find_effect(c, 0x3b) != NULL && cok_character_find_effect(t, 0x48) != NULL) {
        if (!cok_arena_say(game, t, "reflects it!", 0x0c, false)) return false;
        if (!cok_arena_missile(game, cok_combat_x(combat, t->record), cok_combat_y(combat, t->record),
                               cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 4, 0x2d))
            return false;
        t = c;
        r->target = c->record;
    }
    *victim = t;
    *go = true;
    return true;
}

/* 78e4:0cc0-0d2c (0x3a's end): the victim's save of type 1 (bonus 0, 148f:1886); made, nothing. Else a victim holding 0x7e
 * or 0x4f is immune, nothing; else status 7 with "is turned to stone" (148f:00d4: the say, the status, event 0x0d). */
static bool gazes_stone(cok_adventure *game, cok_character *t)
{
    bool made;
    if (!queen_save(game, t, 1, 0, &made)) return false;
    if (made) return true;
    if (cok_character_find_effect(t, 0x7e) != NULL || cok_character_find_effect(t, 0x4f) != NULL) return true;
    return cok_combat_kill(game, t, 7, "is turned to stone");
}

/* 78e4:1d88-1df2 (0x72's end): the victim's save of type 1 with bonus 3 (148f:1886). Saved: made, or the victim holding 0x7e
 * (read after a failed save only). Then 0x34 for 10 minutes, value 0x0c, flag 0, kind 1 (a saved victim "is Unaffected",
 * 148f:252c), "paralyzed". */
static bool gazes_paralyse(cok_adventure *game, cok_character *t)
{
    bool made;
    if (!queen_save(game, t, 1, 3, &made)) return false;
    bool saved = made || cok_character_find_effect(t, 0x7e) != NULL;
    return cok_cast_add_effect(game, t, 0x34, 10, 0x0c, false, 1, saved, "paralyzed");
}

/* 78e4:0b50 (0x3a; ev 0x0e, applied_only): the stoning gaze, its aim by spell 0x82 (Wand Of Paralyzation's, gazes_look). */
static bool gazes_stone_gaze(cok_adventure *game, cok_character *c)
{
    cok_character *t;
    bool go;
    if (!gazes_look(game, c, 0x82, false, "dqk 78e4:0b50", "dqk 78e4:0b77", &t, &go)) return false;
    return !go || gazes_stone(game, t);
}

/* 78e4:1c12 (0x72; ev 0x0e, applied_only): the paralysing gaze, its aim by Charm Person (0x0a, gazes_look). */
static bool gazes_paralyse_gaze(cok_adventure *game, cok_character *c)
{
    cok_character *t;
    bool go;
    if (!gazes_look(game, c, 0x0a, true, "dqk 78e4:1c12", "dqk 78e4:1c39", &t, &go)) return false;
    return !go || gazes_paralyse(game, t);
}

/* part 37c: the SHAMBLING MOUND's and the GIANT SQUID's engulf (0xb0, 0xd0), the mound's damage (0xad, 0xae, 0xaf), the
 * smother (0xb1), held fast (0xb2) and the squeeze (0xb3). The engulf's three added effects are the target's 0xb2 (run at
 * once), 0xb1 and the holder's 0xb3; the squeeze releases the target through 0xb2's and 0xb1's removals. */

/* 148f:017d (id, no node): the first effect of id on c removed, its handler run first when the node asks for it. A failure
 * ends the run, as the effects' own do (cok_adventure_effect_failed). */
static bool engulf_remove(cok_adventure *game, cok_character *c, uint8_t id, cok_effect *node)
{
    return cok_effects_remove(&game->effects, c, node, id) || cok_adventure_effect_failed(game);
}

/* 78e4:58e5 (id, c, no node): the handler of id run for c with flag 0 (cok_effects_run). */
static bool engulf_run_id(cok_adventure *game, cok_character *c, uint8_t id)
{
    return cok_effects_run(&game->effects, c, id, NULL) || cok_adventure_effect_failed(game);
}

/* Whether c can act (+0x18b, COK_FIELD_ACTIVE). */
static bool engulf_active(cok_adventure *game, const cok_character *c)
{
    return cok_field_u8(cok_game_rules(game)->character, c->record, COK_FIELD_ACTIVE) != 0;
}

/* 78e4:3842 (0xad, the mound fed by lightning; ev 6; no flag test): with bit 2 of the damage type (DS:bebd: lightning) the
 * damage and the pending effect are cancelled (00a1(0)), a d8 is drawn and not used (148f:1968(1, 8)), and the holder's hit
 * points gain 8 (a byte add, no cap against its maximum). */
static bool engulf_shock(cok_adventure *game, cok_character *c)
{
    if ((game->effects.rolls.damage_type & 4) == 0) return true;
    cancel(game, 0);
    (void)cok_dice(&game->vm.seed, 1, 8);
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, (uint8_t)(cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) + 8));
    return true;
}

/* 78e4:386c (0xae, the mound's save; ev 5, 6; no flag test): with fire or cold (bits 0 and 1 of the damage type) the holder
 * makes a save of type 4, bonus 0 (148f:1886). A made save takes the damage to 0 where the spell's save kind (its word at
 * +0x0a, queen_spell_word) is not 0, as read: a kind of 1 and of 2 alike. Else the damage word is halved, signed (idiv). At
 * event 5 the spell is whatever the last cast left. */
static bool engulf_save(cok_adventure *game, cok_character *c)
{
    enum { SPELL_SAVE_KIND = 0x0a };
    cok_rolls *r = &game->effects.rolls;
    if ((r->damage_type & 3) == 0) return true;
    bool made;
    if (!queen_save(game, c, 4, 0, &made)) return false;
    if (made && queen_spell_word(game, r->spell, SPELL_SAVE_KIND) != 0) {
        set_damage(game, 0);
        return true;
    }
    set_damage(game, (int16_t)(r->amount16 / 2));
    return true;
}

/* 78e4:3842's neighbour 78e4:38c4 (0xaf, the mound's slam; ev 5; no flag test): the damage word halved, signed (idiv). */
static bool engulf_half(cok_adventure *game)
{
    set_damage(game, (int16_t)(game->effects.rolls.amount16 / 2));
    return true;
}

/* 78e4:38d5 (0xb0, the SHAMBLING MOUND; value 0) and 78e4:4a8d (0xd0, the GIANT SQUID; value 1, which first draws a d10 and
 * goes on at 5 or more, 40% of the time: 148f:1968(1, 10) > 4 returns). Events 2 and 3; no flag test. The blow that hit in
 * slot 1 this attack (rolls.hits[0]) must be 2; then the holder's combat target t must be active and hold neither 0xb2,
 * 0xb1 nor 0x96 (the do-nothing effect). Then the holder says "engulfs NAME" (squid: "constricts NAME", row 12, waited), 0xb2
 * is added to t with value t's combatant index (5837:0b79, flag 0) and its handler run at once (78e4:58e5), 0xb1 is added to
 * t with 2d4 (flag 0) and 0xb3 to the holder with t's index (flag 1). The target and the block are read through NULL by the
 * original when the test passes: a stop, cited. The hits test comes before any read of them, as the original's reads of
 * the pointers do not matter until it passes. */
static bool engulf_run(cok_adventure *game, cok_character *c, bool squid)
{
    cok_rolls *r = &game->effects.rolls;
    const cok_character_layout *L = cok_game_rules(game)->character;
    const char *cite = squid ? "dqk 78e4:4a8d (effect 0xd0)" : "dqk 78e4:38d5 (effect 0xb0)";
    if (squid && cok_dice(&game->vm.seed, 1, 10) > 4) return true;
    if (r->hits[0] != 2) return true;
    cok_combat_record *cr = hit_block(game, c, cite);
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, cite, &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s reads the target's record through NULL", cite);
        return false;
    }
    if (!engulf_active(game, t)) return true;
    if (cok_character_find_effect(t, 0xb2) != NULL) return true;
    if (cok_character_find_effect(t, 0xb1) != NULL) return true;
    if (cok_character_find_effect(t, 0x96) != NULL) return true;
    char name[16], text[64];
    cok_field_name(L, t->record, name);
    snprintf(text, sizeof text, squid ? "constricts %s" : "engulfs %s", name);
    if (!cok_arena_say(game, c, text, 12, true)) return false;
    uint8_t slot = cok_combat_index(&game->combat, t->record);
    if (!add_raw(game, t, 0xb2, 0, slot, false)) return false;
    if (!engulf_run_id(game, t, 0xb2)) return false;
    if (!add_raw(game, t, 0xb1, 0, cok_dice(&game->vm.seed, 2, 4), false)) return false;
    return add_raw(game, c, 0xb3, 0, slot, true);
}

/* 78e4:3a1f (0xb1, the smother; ev 0x0f; no flag test; the holder is the victim): its value is the turns left; at 0 the
 * holder "Suffocates" (status 6, 148f:00d4), else the value counts down. */
static bool engulf_smother(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    if (effect == NULL) return no_node(game, 0xb1, 0x3a1f);
    if (effect->value == 0) return cok_combat_kill(game, c, 6, "Suffocates");
    --effect->value;
    return true;
}

/* 7e76:0dc6 (0xb2, held fast; ev 0x12, the round's start, per record; no flag test): the holder's combat block's movement
 * left is 0 (the block's byte 7; with no block, nothing). The original's DS:b7f5 test (the rate's clear, 0dd9-0de6) never
 * runs: b7f5 is only written 0 (52db:0edf, 5045:2a5e, 38c3), so rolls.rate is left as it is. */
static void engulf_held(cok_character *c)
{
    if (c->combat != NULL) c->combat->movement = 0;
}

/* 78e4:3a4d (0xb3, the squeeze; value: the target's combatant index; events 0x0d (a death, anyone's) and 0x0e (the holder's
 * fight turn), and its flag-1 removal). The target t is the combatant at the index (DS:b2f8, 1-based); with none, the
 * removal (148f:017d, the node still linked) runs this again: undefined where the node's flag is 1 (stopped, cited), else
 * the node is removed. The squeeze (not removing, both active): the holder's two attack slots (attacks left 2 and 0, slot 1's
 * dice 2d8: 2 dice of 8 sides), one attack on t from behind (52db:18d6, no item) and the turn ended (51c2:0c11); then if t
 * is down: 0xb3 off the holder (the release below runs first), 0xb2 and 0xb1 off t. The release: 0xb2 off t, t's movement
 * again (177e:0a5f, the battle's variables), 0xb1 off t; then, while the holder is active and this is a removal, nothing
 * more; else the node's flag is cleared and 0xb3 removed. A removal with the holder down, or a removal of a node held
 * by its own handler, is the original's list walk past the node (0000:0005): the port's remove fails there, as usual. */
static bool engulf_squeeze(cok_adventure *game, cok_character *c, bool removing, cok_effect *effect)
{
    cok_rolls *r = &game->effects.rolls;
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (effect == NULL) return no_node(game, 0xb3, 0x3a4d);
    cok_character *t = effect->value <= COK_COMBATANTS ? game->combat.combatant[effect->value].character : NULL;
    r->target = t != NULL ? t->record : NULL;
    if (t == NULL) {
        if (!effect->on_remove) return engulf_remove(game, c, 0xb3, effect);
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:3af9: the squeeze's target is no combatant, so the removal "
                                                    "(148f:017d) runs this again with its node still linked: undefined");
        return false;
    }
    if (!removing && engulf_active(game, c) && engulf_active(game, t)) {
        cok_field_set8_at(L, c->record, COK_FIELD_ATTACKS_LEFT, 1, 2);
        cok_field_set8_at(L, c->record, COK_FIELD_ATTACKS_LEFT, 2, 0);
        cok_field_set8_at(L, c->record, COK_FIELD_DICE, 1, 2);
        cok_field_set8_at(L, c->record, COK_FIELD_DICE_SIDES, 1, 8);
        bool over = false;
        if (!cok_combat_attack(game, c, t, true, 0, &over)) return false;
        cok_combat_end_turn(c);
        if (engulf_active(game, t)) return true;
        return engulf_remove(game, c, 0xb3, NULL) && engulf_remove(game, t, 0xb2, NULL) &&
               engulf_remove(game, t, 0xb1, NULL);
    }
    /* The release: 0xb2 off t, t's movement again (3ab4: its block through NULL is undefined), 0xb1 off t. */
    if (!engulf_remove(game, t, 0xb2, NULL)) return false;
    if (t->combat == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:3ab4 writes the movement through the target's NULL block");
        return false;
    }
    uint8_t movement = 0;
    if (!cok_combat_movement(game, t, &movement)) return false;
    t->combat->movement = movement;
    if (!engulf_remove(game, t, 0xb1, NULL)) return false;
    if (removing && engulf_active(game, c)) return true;
    effect->on_remove = false;
    return engulf_remove(game, c, 0xb3, effect);
}

/* part 37f: the GAS SPORE's burst 0xb6, touch 0xb8 and disease 0xb9 (dqk 78e4:3bda, 3d76, 3e15). The statics are spore_ named
 * (sibling sub-parts). */

/* The combatant of index n (the combat's table, DS:b2f8 + 4 * n): NULL with a stop for an index past the table or a
 * combatant with no record, read through NULL by the original. */
static cok_character *spore_combatant(cok_adventure *game, uint8_t n, const char *routine)
{
    cok_character *t = n <= COK_COMBATANTS ? game->combat.combatant[n].character : NULL;
    if (t == NULL)
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "a combatant (index %u) is past the combatants or has no record, read "
                                                    "through NULL (%s)", n, routine);
    return t;
}

/* 78e4:3bda, the explosion (the holder is not marked by a touch: no 0xc2). "explodes." (row 10, waited), then the combatants
 * within 2 of the holder's cell (5d71:07d7, any direction, its size) are listed. Their indices from the second on are copied
 * to a frame of eight words first (the saves below may list again; [bp-0x16], with 177e:1734's node pointer at [bp-6] right
 * after it), so more than 9 listed is undefined: the ninth and tenth words copied are the node pointer, which each 0xb7 test
 * overwrites before they are read. Each of them makes a save of type 2 (148f:1886, bonus 0; the other spores' too), and one
 * without 0xb7 (the spore's mark) takes 6d6 (148f:199e, 148f:2214's kind 2: a made save halves it). The holder is then inactive
 * with status 6 (00d4 has set both before the event; the same values) and its body is drawn (5837:0d55, the port's
 * cok_arena_kill). The kill draws it again after the event (148f:00d4 at 0141-0154, attack.c's report): with kill_finds_body
 * that second draw is a no-op only where a body was laid (a party member's); a monster's (combat +0x14 set) is drawn twice, in
 * the original as here. The holder's list is not saved (the list starts at the second). Outside a battle the list reads the
 * battle's freed tables: a stop. */
static bool spore_explode(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    cok_rolls *r = &game->effects.rolls;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the GAS SPORE's burst outside a battle (the battle's list)",
                                     "dqk 78e4:3bda outside combat (5d71:07d7)");
    if (!cok_arena_say(game, c, "explodes.", 10, true)) return false;
    if (!cok_combat_list(combat, rules, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 2, 0xff,
                         cok_combat_size(combat, c->record))) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list of combatants around the GAS SPORE (dqk 78e4:3bda, "
                                                    "5d71:07d7) reads past its tables");
        return false;
    }
    unsigned count = combat->listed_count;
    if (count > 9) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:3bda copies more than 8 listed records into its frame (the "
                                                    "rest overlay 177e:1734's node pointer)");
        return false;
    }
    if (count > 1) {
        uint8_t frame[8];
        for (unsigned k = 2; k <= count; ++k) frame[k - 2] = combat->listed[k].index;
        for (unsigned k = 1; k < count; ++k) {
            cok_character *t = spore_combatant(game, frame[k - 1], "dqk 78e4:3bda");
            if (t == NULL) return false;
            bool made;
            if (!queen_save(game, t, 2, 0, &made)) return false;
            if (cok_character_find_effect(t, 0xb7) != NULL) continue;
            uint8_t total = cok_dice_count(&game->vm.seed, 6, 6, &r->dice);
            if (!queen_cast_damage(game, t, total, 2, made)) return false;
        }
    }
    cok_field_set8(rules->character, c->record, COK_FIELD_ACTIVE, 0);
    cok_combat_set_field_word(rules, c->record, COK_FIELD_STATUS, 6);
    cok_arena_reachable also = cok_cast_reachable(game);
    return cok_arena_kill(game, c, COK_ARENA_STALE_UNKNOWN, &also);
}

/* 78e4:3bda (0xb6; ev 0x0d, the holder's death inside cok_combat_kill). A holder with 0xc2 (it has touched: 0xb8) does
 * nothing here; the pending lists run either way (849a:000c). */
static bool spore_burst(cok_adventure *game, cok_character *c)
{
    if (cok_character_find_effect(c, 0xc2) == NULL && !spore_explode(game, c)) return false;
    return cok_combat_pending_lists(game, "dqk 78e4:3bda");
}

/* 78e4:3d76 (0xb8; ev 2 and 3: the attacker after its blow, from attack.c's event_hit). The target t is the holder's combat
 * record's target (+0x40, then +0x0b), kept in DS:bce3 (rolls.target); a NULL combat record or target is read through NULL
 * (undefined, cited). Unless t holds 0x4c (the OTYUGH, immune), t gets disease 0xb9 (0x5a0 minutes, value 0xff, flag 1: a
 * day, added raw) and "is Diseased" (row 10, waited). Then the holder gets 0xc2 (no minutes, value 0xff, flag 1: the spore
 * marked, so its death makes no burst) and dies (148f:00d4 with the empty text, status 6). */
static bool spore_touch(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    if (c->combat == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:3d76 reads the holder's combat block (+0x40) through NULL");
        return false;
    }
    cok_character *t;
    if (!hit_target(game, c->combat->target, "dqk 78e4:3d76", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:3d76 reads the blow's target (+0x0b) through NULL");
        return false;
    }
    r->target = t->record;
    if (cok_character_find_effect(t, 0x4c) == NULL) {
        if (!add_raw(game, t, 0xb9, 0x5a0, 0xff, true)) return false;
        if (!cok_arena_say(game, t, "is Diseased", 10, true)) return false;
    }
    if (!add_raw(game, c, 0xc2, 0, 0xff, true)) return false;
    return cok_combat_kill(game, c, 6, "");
}

/* 78e4:3e15 (0xb9; on no event list: the flag-1 removal only, by the timer's end or Cure Disease and Heal, which remove it
 * with 148f:017d after "is Cured", and the removal runs this). Removing, the holder dies: 148f:00d4 with "dies from disease"
 * (status 6). Not removing, nothing. A cure kills the holder too, as the original does (measured). */
static bool spore_disease(cok_adventure *game, cok_character *c, bool removing)
{
    if (!removing) return true;
    return cok_combat_kill(game, c, 6, "dies from disease");
}

/* part 37d: the FIRESHADOW's immolation (0xa1, 78e4:2f61; ev 0x0f) and its ray (0xc6, 78e4:45e2; ev 0x0e). The
 * statics are shadow_ named (sibling sub-parts). */

/* The record of a combatant (DS:b2f8 + 4 * n, its character), NULL after a stop where n names none. */
static cok_character *shadow_record(cok_adventure *game, uint8_t n)
{
    cok_character *t = n <= COK_COMBATANTS ? game->combat.combatant[n].character : NULL;
    if (t == NULL)
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "a combatant copied into the FIRESHADOW's frame (dqk 78e4:2f61) "
                                                    "has no record, read through NULL");
    return t;
}

/* 78e4:2f61 (0xa1, the FIRESHADOW's immolation; ev 0x0f, the start of the holder's turn, no flag test). The list round
 * the holder (5d71:07d7 at its cell, range 1, any direction, its size) is made first; "immolates" (row 10, waited) is
 * said always, nobody near or not. Then its entries from the second are copied into an 8-word frame. A ninth goes over the
 * saved BP and a tenth, the most that fit round its two cells, over the return address; both are read back from there: the
 * original burns them like the others and only then hangs, as it returns (measured with a ninth). The port burns them all and goes on (the user's decision,
 * 2026-12-27; dqk_demo's flow `fire` plays it against the original with a longer frame). Each copied record that can act (+0x18b) takes DS:bebd 1
 * (fire) and, on the other side from the holder (51c2:08fd, the words +0x66), 1d6 of damage, kind 0 and no save
 * (148f:2214). Magic resistance is the party's business at event 6 (36e), not this routine's. Outside a battle the
 * say is the camp's and the list reads the freed tables: a stop. */
static bool shadow_immolate(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_combat *combat = &game->combat;
    cok_rolls *r = &game->effects.rolls;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the FIRESHADOW's immolation outside a battle (the camp's text, then the "
                                           "battle's list)", "dqk 78e4:2f61 outside combat (177e:156e, 5d71:07d7)");
    if (!cok_combat_list(combat, rules, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 1, 0xff,
                         cok_combat_size(combat, c->record))) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list of combatants around the FIRESHADOW (dqk 78e4:2f61, "
                                                    "5d71:07d7) reads past its tables");
        return false;
    }
    if (!cok_arena_say(game, c, "immolates", 10, true)) return false;
    /* The count is read once, after the say (2fba: SI = DS:c2dd - 1 bounds the second loop). The damage's events (event
     * 6, a death's 0x0d) may list again and change DS:c2dd and the list: the original's loop does not see that. */
    unsigned count = combat->listed_count;
    uint8_t frame[COK_COMBATANTS];
    for (unsigned k = 2; k <= count; ++k) frame[k - 2] = combat->listed[k].index;
    unsigned other = cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE) == 0 ? 1 : 0;
    for (unsigned k = 1; k < count; ++k) {
        cok_character *t = shadow_record(game, frame[k - 1]);
        if (t == NULL) return false;
        if (cok_field_u8(L, t->record, COK_FIELD_ACTIVE) == 0) continue;
        r->damage_type = 1;
        if (cok_combat_field_word(rules, t->record, COK_FIELD_HOSTILE) != other) continue;
        uint16_t amount = cok_dice_count(&game->vm.seed, 1, 6, &r->dice);
        if (!queen_cast_damage(game, t, amount, 0, false)) return false;
    }
    return true;
}

/* The ray after its value is set (the rest of 78e4:45e2 from 4616 on). The aim is the computer's Hold Person (0x17,
 * queen_targets) by the selected member (DS:ad67, as the dragons' breath does), and the line runs from the holder's
 * cell to the spell's (queen_cone, width 1 and length 13: the locals at [bp-0x3] and [bp-0x2]). Every target must be
 * on the other side from the holder (the words +0x66): one on the holder's side cancels the ray (no words, no damage,
 * no turn end, the value kept). Else "flashes ray" (row 10, waited), the holder turns to the first target (5837:16dd),
 * the panel, the pose (image 1), the missile (slot 0x13, 1 frame, delay 0x1e) from the holder's cell to the first
 * target's. Each target (a NULL one skipped) makes a save of type 3 (bonus 0, 148f:1886), takes 4d4 (drawn per target)
 * of damage, kind 0 (a made save does not halve, 148f:2214), and one at 0 hit points "is disintegrated" (status 8, no
 * body). The value drops by one and the turn ends. */
static bool shadow_ray_fire(cok_adventure *game, cok_effect *node, cok_character *c)
{
    enum { SHADOW_RAY_HOLD_PERSON = 0x17 };
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_combat *combat = &game->combat;
    cok_rolls *r = &game->effects.rolls;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the FIRESHADOW's ray outside a battle (DS:c6ed, the camp's targets)",
                                     "dqk 2d99:0fd1");
    int8_t x = cok_combat_x(combat, c->record), y = cok_combat_y(combat, c->record);
    cok_character *caster = selected_member(game);
    if (caster == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:1f78 reads the caster (DS:ad67) with none selected "
                                                    "(78e4:45e2)");
        return false;
    }
    r->damage_type = 0;
    bool done;
    if (!queen_targets(game, caster, SHADOW_RAY_HOLD_PERSON, true, &done)) return false;
    if (game->vm.abort || !done) return true;
    if (!queen_cone(game, x, y, game->spell_x, game->spell_y, 1, 13)) return false;
    unsigned other = cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE) == 0 ? 1 : 0;
    bool on_side = true;
    for (unsigned k = 1; k <= game->spell_target_count; ++k) {
        cok_character *t = game->spell_targets[k];
        if (t == NULL) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "the ray's target is read through NULL (dqk 78e4:4681)");
            return false;
        }
        if (cok_combat_field_word(rules, t->record, COK_FIELD_HOSTILE) != other) on_side = false;
    }
    if (game->spell_target_count == 0 || !on_side) return true;
    if (!cok_arena_say(game, c, "flashes ray", 10, true)) return false;
    cok_character *t1 = queen_first_target(game);
    if (t1 == NULL) return false;
    uint8_t dir;
    if (!cok_combat_direction(combat, c, t1, &dir)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no direction's wedge holds the ray's first target (dqk 5837:16dd, "
                                                    "78e4:45e2), where the original loops for ever");
        return false;
    }
    if (!cok_arena_panel(game, c)) return false;
    if (!cok_arena_pose(game, c, dir, 1, false)) return false;
    if (!cok_arena_missile_frames(game, 0x13)) return false;
    if (!cok_arena_missile(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record),
                           cok_combat_x(combat, t1->record), cok_combat_y(combat, t1->record), 1, 0x1e))
        return false;
    for (unsigned k = 1; k <= game->spell_target_count; ++k) {
        cok_character *t = game->spell_targets[k];
        if (t == NULL) continue;
        bool made;
        if (!queen_save(game, t, 3, 0, &made)) return false;
        uint16_t amount = cok_dice_count(&game->vm.seed, 4, 4, &r->dice);
        if (!queen_cast_damage(game, t, amount, 0, made)) return false;
        if (cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 0 &&
            !cok_combat_kill(game, t, 8, "is disintegrated"))
            return false;
    }
    node->value = (uint8_t)(node->value - 1);
    cok_combat_end_turn(c);
    return true;
}

/* 78e4:45e2 (0xc6, the FIRESHADOW's ray; ev 0x0e, the computer's fight turn, no flag test). In a round that is a
 * multiple of 6 (rolls.round % 6 == 0), or where the value is above 1, the value is set to 1. A value of 0 does
 * nothing (no draw, no aim). Otherwise the images flag is set for the run and cleared at its end (the aim clears it
 * too). */
static bool shadow_ray_run(cok_adventure *game, cok_effect *node, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    if (node == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the FIRESHADOW's ray (dqk 78e4:45e2) is run with no effect");
        return false;
    }
    if (r->round % 6 == 0 || node->value > 1) node->value = 1;
    if (node->value == 0) return true;
    r->images = 1;
    bool ok = shadow_ray_fire(game, node, c);
    r->images = 0;
    return ok;
}

/* part 37e: the FIRESHADOW's skin (0xc5), its green touch (0xc9) and the green fire (0xc4). The statics are greenfire_ named
 * (sibling sub-parts). */

/* 78e4:4596 (0xc5, the shadow's skin; ev 5: the target's damage roll; no flag test). The holder is the struck FIRESHADOW and the
 * attacker the selected member (DS:ad67): from a distance above 1 (51c2:0b26, the hook) the damage is kept. Else the item the
 * blow is struck with (07d4, struck_item: the weapon, or its ammunition) with no bonus (+0x30 0) does no damage, or no item is
 * readied. A cursed bonus (0xff) is not 0, so it passes. No selected member with the distance read: a stop (07d4). */
static bool greenfire_skin(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_character *a = selected_member(game);
    char why[200] = "";
    uint8_t d = 0;
    if (!game->effects.distance(&game->effects, c->record, a != NULL ? a->record : NULL, &d, why, sizeof why, game)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    if (d > 1) return true;
    cok_character *s;
    const uint8_t *m;
    if (!struck_item(game, 0x4596, &s, &m)) return false;
    if (m == NULL || m[rules->item_record.bonus] == 0) set_damage(game, 0);
    return true;
}

/* 78e4:4873 (0xc9, the green touch; ev 4: the attacker's damage roll, before the damage is taken; no flag test). The holder's
 * combat target (+0x40, then +0x0b, NULL read through: a stop) makes a save of type 4, bonus 0 (148f:1886): made, nothing. Else
 * 0xc4 is added for one minute, value 0, flag 1 (148f:19c2), unless the target has one (177e:1734). With damage (DS:ae55 not 0)
 * the target says "is engulfed in green fire!" when its hit points are 0 (already down), else "is turning to green fire!"
 * (row 10, waited). */
static bool greenfire_touch(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat_record *cr = hit_block(game, c, "dqk 78e4:4873 (effect 0xc9)");
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 78e4:4873 (effect 0xc9)", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:4879 reads the holder's target (+0x0b) through NULL "
                                                    "(78e4:4873)");
        return false;
    }
    bool made;
    if (!queen_save(game, t, 4, 0, &made)) return false;
    if (made) return true;
    if (cok_character_find_effect(t, 0xc4) == NULL && !add_raw(game, t, 0xc4, 1, 0, true)) return false;
    if (r->amount16 == 0) return true;
    const char *text = cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 0 ? "is engulfed in green fire!"
                                                                              : "is turning to green fire!";
    return cok_arena_say(game, t, text, 10, true);
}

/* 78e4:445c (0xc4, the green fire; flag 1, no flag test): run when its node's minutes run out (dark_queen.c's pass_time,
 * through cok_effects_remove; 0xc9 adds it, and it re-adds itself). A holder of status 4 or 5 becomes 6 first. At 0 hit
 * points, or at or above its maximum (+0x89, unsigned), nothing more: no burn, no re-add. The minutes are 1 in a battle
 * (vm.mode 5), else 10. A cure in progress (rolls.curing, DS:b184): nothing, no re-add. The original skips the
 * burn, not the re-add, while DS:b7fb is set (44b4: around Fix's rests, 7070:2b88 and 2cc0, part 47a: queen_camp_fix
 * sets it, queen_camp_fix_resting reads it); it is 0 everywhere else, the camp's own rests too. The burn: the damage type fire (DS:bebd 1), 1d8 counted (148f:199e) as damage of
 * kind 0, not saved (148f:2214). With damage left and status not 3: a holder at 0 hit points gets status 6 where it is 4
 * or 5, and says "is engulfed by green fire!" in a battle (row 10, waited), else is killed with it (148f:00d4, status 6);
 * one with hit points says "is turning to green fire!". Then, with hit points, the re-add (again, 78e4:00bf: value 0xff,
 * flag 1, unless curing). */
static bool greenfire_burn(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t status = cok_field_u8(L, c->record, COK_FIELD_STATUS);
    if (status == 4 || status == 5) cok_field_set8(L, c->record, COK_FIELD_STATUS, 6);
    uint8_t hp = cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS);
    if (hp == 0 || hp >= cok_field_u8(L, c->record, COK_FIELD_MAX_HIT_POINTS)) return true;
    uint16_t minutes = game->vm.mode == 5 ? 1 : 10;
    if (r->curing != 0) return true;
    /* Fix's rests (part 47a): no burn, no damage type, no die and no text; the re-add below runs as it does. */
    if (!queen_camp_fix_resting()) {
        r->damage_type = 1;
        uint8_t total = cok_dice_count(&game->vm.seed, 1, 8, &r->dice);
        if (!queen_cast_damage(game, c, total, 0, false)) return false;
        status = cok_field_u8(L, c->record, COK_FIELD_STATUS);
        if (r->amount16 != 0 && status != 3) {
            if (cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 0) {
                if (status == 4 || status == 5) cok_field_set8(L, c->record, COK_FIELD_STATUS, 6);
                if (game->vm.mode == 5) {
                    if (!cok_arena_say(game, c, "is engulfed by green fire!", 10, true)) return false;
                } else if (!cok_combat_kill(game, c, 6, "is engulfed by green fire!")) {
                    return false;
                }
            } else if (!cok_arena_say(game, c, "is turning to green fire!", 10, true)) {
                return false;
            }
        }
        if (cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 0) return true;
    }
    bool added;
    return again(game, c, 0xc4, 0xff, minutes, &added);
}

/* part 37g (the BLACK PUDDING, the DISIR and the NPCs' save): the dissolving touch 0xba, the skin 0xc1, the DISIR's hide 0xcd
 * and venom 0xce, the crippled 0xcf, and the hardy save 0x61 (TASSLEHOFF, DAWNSHINE). Helpers named pudding_. */

/* The name a character's record holds, as the original's sprintf reads it (t + 0x68, a C string in the Dark Queen's records:
 * cok_field_name, not the stored-length form, which would drop the first letter). */
static void pudding_name(cok_adventure *game, const cok_character *c, char name[16])
{
    cok_field_name(cok_game_rules(game)->character, c->record, name);
}

/* 78e4:3e36 (0xba, the BLACK PUDDING's dissolving touch; ev 4; no flag test). The holder's combat target t (+0x0b of its
 * record, neither pointer tested in the original: a stop here). Its items are walked in order: each readied armour (an
 * item whose type's first byte is 2) sets found. An item whose bonus (signed) is above the threshold (-1 for the types
 * 0x23, 0x24 and 0x26, else 0) loses one bonus: "is Disolving" (row 10, waited). Else the item is "Dissolves" (said) and
 * removed (177e:13d2), and the walk ends there: the freed item's link reads 0 (78e4:3f30). Found: the damage is 0. */
static bool pudding_dissolve(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const char *routine = "dqk 78e4:3e36 (effect 0xba)";
    cok_combat_record *cr = hit_block(game, c, routine);
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, routine, &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:3e36 reads a NULL target's item list (+0x08)");
        return false;
    }
    bool found = false;
    for (size_t i = 0; i < t->item_count; ++i) {
        uint8_t *it = t->items[i];
        if (it[rules->item_record.readied] == 0) continue;
        uint8_t kind = it[rules->item_record.type];
        if (kind >= COK_ITEM_TYPES) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "an item type past ITEMS reads past the table (DS:ae3e, "
                                                        "dqk 78e4:3e36)");
            return false;
        }
        if (game->item_types.type[kind][0] != 2) continue;
        found = true;
        int threshold = (kind == 0x23 || kind == 0x24 || kind == 0x26) ? -1 : 0;
        char name[16], text[80];
        pudding_name(game, t, name);
        if ((int8_t)it[rules->item_record.bonus] > threshold) {
            it[rules->item_record.bonus] = (uint8_t)(it[rules->item_record.bonus] - 1);
            snprintf(text, sizeof text, "is Disolving %s's armor!", name);
            if (!cok_arena_say(game, c, text, 10, true)) return false;
            continue;
        }
        snprintf(text, sizeof text, "Dissolves %s's armor!", name);
        if (!cok_arena_say(game, c, text, 10, true)) return false;
        cok_character_remove_item(t, i);
        /* 177e:13d2 writes 0 in the freed item's link (1489-1495), so 78e4:3f30's walk reads 0 and
         * ends here: a readied armour after it is not touched. */
        break;
    }
    if (found) set_damage(game, 0);
    return true;
}

/* 78e4:4223 (0xc1, the BLACK PUDDING's skin; ev 5; no flag test). needs_bonus (0d35) with need 0xff first: a weapon of
 * bonus 0xff passes, else the damage is 0, and with no weapon the race and level clause passes (needs_bonus's). Then the
 * struck item (07d4) is looked up again: none, and no magic (damage type bit 8), makes the damage 0. */
static bool pudding_skin(cok_adventure *game)
{
    if (!needs_bonus(game, 0xff)) return false;
    cok_character *a;
    const uint8_t *m;
    if (!struck_item(game, 0x4223, &a, &m)) return false;
    if (m == NULL && (game->effects.rolls.damage_type & 8) == 0) set_damage(game, 0);
    return true;
}

/* 78e4:49c2 (0xcd, the DISIR's hide; ev 6 and 0x0c; no flag test). Fire (damage type bit 1): the damage word is a fifth
 * less (signed idiv by 5, then times 4, the shifts) and the save is 4 better. At 0x0c the damage may be stale: as read. */
static void pudding_hide(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    if ((r->damage_type & 1) == 0) return;
    int16_t fifth = (int16_t)(r->amount16 / 5);
    set_damage(game, (int16_t)(uint16_t)((uint16_t)fifth << 2));
    r->save_roll = (uint8_t)(r->save_roll + 4);
}

/* 78e4:49e4 (0xce, the DISIR's venom; ev 2 and 3; no flag test). The holder's combat target t saves (type 0, bonus 0);
 * made, nothing. Else "is crippled by venom." (said to t, row 10, waited), any 0xcf on t removed (the first, flag 0), and a
 * new 0xcf on t for 1d4 minutes, value 0xff, flag 0. A NULL target is read by the save: a stop, cited. */
static bool pudding_venom(cok_adventure *game, cok_character *c)
{
    const char *routine = "dqk 78e4:49e4 (effect 0xce)";
    cok_combat_record *cr = hit_block(game, c, routine);
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, routine, &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:4a05 (148f:1886) reads a NULL target's saving throw");
        return false;
    }
    bool made;
    if (!queen_save(game, t, 0, 0, &made)) return false;
    if (made) return true;
    if (!cok_arena_say(game, t, "is crippled by venom.", 10, true)) return false;
    if (!(cok_effects_remove(&game->effects, t, NULL, 0xcf) || cok_adventure_effect_failed(game))) return false;
    uint8_t minutes = cok_dice(&game->vm.seed, 1, 4);
    return add_raw(game, t, 0xcf, minutes, 0xff, false);
}

/* 78e4:4a68 (0xcf, crippled; ev 0x10; the removing flag is tested inside, so not applied_only). Not removing: the holder's
 * attack roll is one less (a byte, dec). Removing: the first 0xcf on the holder is removed (148f:017d, no handler run for a
 * flag-0 node). */
static bool pudding_crippled(cok_adventure *game, cok_character *c, bool removing)
{
    if (!removing) {
        cok_rolls *r = &game->effects.rolls;
        r->attack_roll = (uint8_t)(r->attack_roll - 1);
        return true;
    }
    return cok_effects_remove(&game->effects, c, NULL, 0xcf) || cok_adventure_effect_failed(game);
}

/* 78e4:140c (0x61, TASSLEHOFF's and DAWNSHINE's hardy save; ev 0x0c; applied_only, so a removal does nothing). Types 4 and 2
 * only. The holder's constitution gives the bonus the bands of effect.c's h_constitution_save (0x5e) give: 1 for 4-6, 2 for
 * 7-10, 3 for 11-13, 4 for 14-17, 5 for 18-20. Outside those the original adds an uninitialized local: the port stops, as
 * h_constitution_save does. */
static bool pudding_hardy(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    if (r->save_type != 4 && r->save_type != 2) return true;
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t con = cok_field_u8_at(L, c->record, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION), bonus;
    if (con >= 4 && con <= 6)
        bonus = 1;
    else if (con >= 7 && con <= 10)
        bonus = 2;
    else if (con >= 11 && con <= 13)
        bonus = 3;
    else if (con >= 14 && con <= 17)
        bonus = 4;
    else if (con >= 18 && con <= 20)
        bonus = 5;
    else {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:140c adds an uninitialized local for constitution %u "
                                                    "(its [bp-1], read at 1485)", con);
        return false;
    }
    r->save_roll = (uint8_t)(r->save_roll + bonus);
    return true;
}

/* part 37h: the EYE OF THE DEEP's blinding ray (0xd1), the GIANT ANEMONE's sting (0xd3) and acid (0xd4), and the
 * troll's regeneration (0xb5). The statics are sea_ named (sibling sub-parts). */

/* 78e4:4bec (0xd1, the EYE OF THE DEEP's ray; ev 0x0e: the computer's fight turn, no flag test; the node is not used).
 * The aim is the computer's Hold Person (0x17, queen_targets) by the selected member; not done, nothing. The cone of
 * width 2 and length 3 (queen_cone) from the EYE's cell to the spell's. Each target must be on the other side (the
 * breath's side test): one of the EYE's side, or no target, leaves the turn as it is, with no words. Else "gazes"
 * (row 10, waited), the EYE turns to the first target, the panel, the pose, and the missile (slot 0x13, 1 frame, delay
 * 0x1e) flies from the EYE's cell to the first target's. Each target saves by type 0 (no bonus); then 0x34 for 2d4
 * minutes, value 0xff, flag 0, its save of kind 1 with the result: "is stunned by the Eye of the Deep's Blinding Ray"
 * (a made save: "is Unaffected"). The turn ends. The images flag (DS:c280) is set for the run and cleared at its end,
 * and the damage type is 0 (DS:bebd). A NULL target in the side test is read through NULL: a stop, cited. */
static bool sea_eye_fire(cok_adventure *game, cok_character *c)
{
    enum { HOLD_PERSON = 0x17, STUN = 0x34 };
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the EYE OF THE DEEP's ray outside a battle (DS:c6ed, the camp's targets)",
                                     "dqk 2d99:0fd1");
    cok_character *caster = selected_member(game);
    if (caster == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:1f78 reads the caster (DS:ad67) with none selected "
                                                    "(dqk 78e4:4c30)");
        return false;
    }
    bool done;
    if (!queen_targets(game, caster, HOLD_PERSON, true, &done)) return false;
    if (game->vm.abort || !done) return true;
    int8_t x = cok_combat_x(combat, c->record), y = cok_combat_y(combat, c->record);
    if (!queen_cone(game, x, y, game->spell_x, game->spell_y, 2, 3)) return false;
    /* The side test (78e4:4c96): every target on the other side from the EYE (51c2:08fd, 1 where its side word is 0). */
    unsigned other = cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE) == 0 ? 1 : 0;
    for (unsigned i = 1; i <= game->spell_target_count; ++i) {
        cok_character *t = game->spell_targets[i];
        if (t == NULL) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "the ray's target is read through NULL (dqk 78e4:4c9b)");
            return false;
        }
        if (cok_combat_field_word(rules, t->record, COK_FIELD_HOSTILE) != other) done = false;
    }
    if (game->spell_target_count == 0 || !done) return true;
    if (!cok_arena_say(game, c, "gazes", 10, true)) return false;
    cok_character *t1 = queen_first_target(game);
    if (t1 == NULL) return false;
    uint8_t dir;
    if (!cok_combat_direction(combat, c, t1, &dir)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no direction's wedge holds the ray's first target (dqk 5837:16dd, "
                                                    "78e4:4bec), where the original loops for ever");
        return false;
    }
    if (!cok_arena_panel(game, c)) return false;
    if (!cok_arena_pose(game, c, dir, 1, false)) return false;
    if (!cok_arena_missile_frames(game, 0x13)) return false;
    if (!cok_arena_missile(game, x, y, cok_combat_x(combat, t1->record), cok_combat_y(combat, t1->record), 1, 0x1e))
        return false;
    for (unsigned i = 1; i <= game->spell_target_count; ++i) {
        cok_character *t = game->spell_targets[i];
        if (t == NULL) continue;
        bool made;
        if (!queen_save(game, t, 0, 0, &made)) return false;
        uint16_t minutes = cok_dice(&game->vm.seed, 2, 4);
        if (!cok_cast_add_effect(game, t, STUN, minutes, 0xff, false, 1, made,
                                 "is stunned by the Eye of the Deep's Blinding Ray"))
            return false;
    }
    cok_combat_end_turn(c);
    return true;
}

/* 78e4:4bec's flags around sea_eye_fire: the images flag (DS:c280) set, the damage type 0 (DS:bebd), and the images
 * flag cleared at every exit. */
static bool sea_eye_ray(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    r->images = 1;
    r->damage_type = 0;
    bool ok = sea_eye_fire(game, c);
    r->images = 0;
    return ok;
}

/* 78e4:4def (0xd3, the GIANT ANEMONE's sting; ev 2 and 3: the attacker after its blow, no flag test). The holder's
 * combat target (+0x40, then +0x0b: the one its blow struck), kept in DS:bce3 (rolls.target), saves by type 0 (no
 * bonus): made, nothing, and no draw. Else 1d6 is drawn and added to the damage word (DS:ae55; the blow is dealt and
 * reported before these events, so nothing reads the sum), then 0x34 for 3d6 minutes, value 0x0c, flag 0, its save of
 * kind 1 not made: "paralyzed by poison". No combat record, or no target (the save reads it): a stop, cited. */
static bool sea_sting(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    cok_combat_record *cr = hit_block(game, c, "dqk 78e4:4df5");
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 78e4:4def", &t)) return false;
    r->target = cr->target;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:4e10 (148f:1886) reads a NULL target's saving throw");
        return false;
    }
    bool made;
    if (!queen_save(game, t, 0, 0, &made)) return false;
    if (made) return true;
    set_damage(game, (int16_t)(r->amount16 + (int16_t)cok_dice(&game->vm.seed, 1, 6)));
    uint16_t minutes = cok_dice(&game->vm.seed, 3, 6);
    return cok_cast_add_effect(game, t, 0x34, minutes, 0x0c, false, 1, false, "paralyzed by poison");
}

/* 78e4:4e63 (0xd4, the GIANT ANEMONE's acid; ev 2 and 3, no flag test). The event finds the node on the attacker's
 * combat target (0512's 0xd4, effect.c's acting_holder), so it runs when a blow strikes an ANEMONE, and 0369 passes
 * the selected record: the attacker (52db:18d6 selects it for the strike), measured (BALTHIR's strike at an ANEMONE,
 * flow sea). The selected member (DS:ad67) is the target (DS:bce3). Its combat record's target (+0x0b, through +0x40) must
 * be within 1 (51c2:0b26, the distance in squares: 2 a straight step, 3 a diagonal, halved by the hook), else nothing.
 * A damage word above 15 (signed) is nothing. Else "is squirted by anemone's acid!" (row 10, waited) and 3d4 (counted)
 * on the selected member with the damage type as the word 0x100 (acid; the byte is 0 here, DS:bebd restored after).
 * Stops, cited: no selected member, its combat record or its target read through NULL. */
static bool sea_acid(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    cok_character *s = selected_member(game);
    if (s == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:4e67 reads the selected member (DS:ad67) with none");
        return false;
    }
    r->target = s->record;
    if (s->combat == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:4e84 reads the selected's combat record (+0x40) through NULL");
        return false;
    }
    if (s->combat->target == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:4e84 reads the selected's target (+0x0b) through NULL");
        return false;
    }
    char why[200] = "";
    uint8_t d = 0;
    if (!game->effects.distance(&game->effects, s->combat->target, s->record, &d, why, sizeof why, game)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    if (d > 1) return true;
    if ((int16_t)r->amount16 > 15) return true;
    if (!cok_arena_say(game, s, "is squirted by anemone's acid!", 10, true)) return false;
    uint8_t old = r->damage_type;
    r->damage_type = 0; /* the word 0x100's low byte: no handler tests a bit above 0xff, so 0 reads as 0x100 does */
    uint16_t amount = cok_dice_count(&game->vm.seed, 3, 4, &r->dice);
    bool ok = queen_cast_damage_typed(game, s, amount, 0, false, 0x100);
    r->damage_type = old;
    return ok;
}

/* 78e4:3baa (0xb5, the troll's regeneration; ev 0x13: the round's end, per record, no flag test). With enemies still up
 * (combat.sides[1], DS:b7f3, above 0), the holder is healed by 1 if hurt (148f:25f7, only_hurt), and a healed holder
 * says "is fully healed" or "is partially healed" (177e:187a). */
static bool sea_regenerate(cok_adventure *game, cok_character *c)
{
    if (game->combat.sides[1] == 0) return true;
    bool healed = false;
    if (!cok_effects_heal(&game->effects, c, 1, true, &healed)) return cok_adventure_effect_failed(game);
    return !healed || queen_healed(game, c);
}

/* part 37i: the BEHOLDER's rays and spells (dqk 52db:4fd1, the event 0x0e of 0x75; the handler table's stub 2d99:10a3
 * jumps to it). The turn's prologue of its fight (queen_fight runs the event first, then goes on: the rays do not end the
 * turn). Each of up to four acts (count 4) reads the target, its distance (51c2:0b26, the hook, a NULL target too), and
 * does the first of: the disintegrate ray (2 or less), the flesh to stone (3), the death ray (4) and Cause Serious Wounds
 * (5), each once a turn, each a missile and a save (a failed save kills, the words of 148f:00d4), then a repick; else the
 * spells Fear, Slow and Sleep, each once, in that order, as the computer's casts (queen_cast, ai and announce); else
 * nothing. The loop ends at count 0 or with no target. */

/* 52db:4edb (the ray's missile, the slot 0x13): the holder's cell to the target's, one frame, delay 0x1e. */
static bool beholder_missile(cok_adventure *game, cok_character *c, cok_character *t)
{
    enum { BEHOLDER_SLOT = 0x13, BEHOLDER_DELAY = 0x1e };
    cok_combat *combat = &game->combat;
    if (!cok_arena_missile_frames(game, BEHOLDER_SLOT)) return false;
    return cok_arena_missile(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record),
                             cok_combat_x(combat, t->record), cok_combat_y(combat, t->record), 1, BEHOLDER_DELAY);
}

/* 52db:4f32 (flag, range, holder, done): done is set (true), then the pick (3d9e pushed as (holder, 0xff, 0, flag, 0):
 * cok_combat_pick_target with range 0xff, its flag 0, no allies, and 4f32's flag as 3d9e's force). A target found is
 * sighted from the holder's cell (5d71:0328, the range its limit): seen clears done. The range is the act's distance at
 * a repick; the first pick of the turn passes the original's [bp-8], not yet set there, which the port takes as 0. done
 * only matters to queen_cast, which sets it again (queen_targets), so the value is never read by the turn. */
static bool beholder_pick(cok_adventure *game, cok_character *c, bool flag, uint16_t range, bool *done)
{
    cok_combat *combat = &game->combat;
    const cok_rules *rules = cok_game_rules(game);
    *done = true;
    bool found;
    if (!cok_combat_pick_target(game, c, 0xff, false, flag, &found)) return false;
    if (!found) return true;
    cok_character *t = NULL;
    if (!hit_target(game, block(c)->target, "dqk 52db:4f32 (effect 0x75)", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:4f32 (effect 0x75) picks a target with none held");
        return false;
    }
    int8_t x0 = cok_combat_x(combat, c->record), y0 = cok_combat_y(combat, c->record);
    int8_t x1 = cok_combat_x(combat, t->record), y1 = cok_combat_y(combat, t->record);
    bool seen = false;
    if (!cok_combat_sight(combat, rules, x0, y0, &x1, &y1, &range, &seen)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "sight (5d71:0328) reads a cell past the terrain table "
                                                    "(dqk 52db:4f32, effect 0x75)");
        return false;
    }
    if (seen) *done = false;
    return true;
}

/* One act (52db:504c..52c4) at t, the target the turn's loop read, at distance dist. used is the turn's bits of the rays
 * and spells already done; a ray's act repicks (flag 0) after its kill; a spell's act does not. */
static bool beholder_act(cok_adventure *game, cok_character *c, cok_character *t, uint8_t dist, uint8_t *used,
                         bool *done)
{
    enum {
        BEHOLDER_DISINTEGRATE = 1, BEHOLDER_STONE = 2, BEHOLDER_DEATH = 4, BEHOLDER_WOUNDS = 8,
    };
    cok_rolls *r = &game->effects.rolls;
    bool made;
    if (dist <= 2 && (*used & BEHOLDER_DISINTEGRATE) == 0) {
        *used |= BEHOLDER_DISINTEGRATE;
        if (!cok_arena_say(game, c, "fires a disintegrate ray", 10, true)) return false;
        if (!beholder_missile(game, c, t)) return false;
        if (!queen_save(game, t, 3, 0, &made)) return false;
        if (!made && !cok_combat_kill(game, t, 8, "is disintegrated")) return false;
        return beholder_pick(game, c, false, dist, done);
    }
    if (dist <= 3 && (*used & BEHOLDER_STONE) == 0) {
        *used |= BEHOLDER_STONE;
        if (!cok_arena_say(game, c, "fires a flesh to stone ray", 10, true)) return false;
        if (!beholder_missile(game, c, t)) return false;
        if (!queen_save(game, t, 1, 0, &made)) return false;
        if (!made && !cok_combat_kill(game, t, 7, "is Stoned")) return false;
        return beholder_pick(game, c, false, dist, done);
    }
    if (dist <= 4 && (*used & BEHOLDER_DEATH) == 0) {
        r->damage_type = 0x48; /* DS:bebd = 0x48 (0x40 | 8): the death ray's type, set before its save */
        *used |= BEHOLDER_DEATH;
        if (!cok_arena_say(game, c, "fires a death ray", 10, true)) return false;
        if (!beholder_missile(game, c, t)) return false;
        if (!queen_save(game, t, 0, 0, &made)) return false;
        if (!made && !cok_combat_kill(game, t, 6, "is killed")) return false;
        return beholder_pick(game, c, false, dist, done);
    }
    if (dist <= 5 && (*used & BEHOLDER_WOUNDS) == 0) {
        *used |= BEHOLDER_WOUNDS;
        if (!cok_arena_say(game, c, "Causes Serious Wounds", 10, true)) return false;
        if (!beholder_missile(game, c, t)) return false;
        r->spell = 0x42; /* DS:b2ea: the spell whose caster level and text the damage takes */
        uint16_t amount = (uint16_t)(cok_dice_count(&game->vm.seed, 2, 8, &r->dice) + 1);
        if (!queen_cast_damage(game, t, amount, 0, false)) return false;
        return beholder_pick(game, c, false, dist, done);
    }
    /* Fear (0x54), Slow (0x37), Sleep (0x15): each once, in this order, the bits 0x10, 0x20, 0x40. */
    static const struct {
        uint8_t bit, spell;
    } spells[] = {{0x10, 0x54}, {0x20, 0x37}, {0x40, 0x15}};
    for (unsigned k = 0; k < sizeof spells / sizeof spells[0]; ++k) {
        if ((*used & spells[k].bit) != 0) continue;
        r->spell = spells[k].spell; /* DS:b2ea before 849a:145b */
        if (!queen_cast(game, spells[k].spell, true, true, done)) return false;
        *used |= spells[k].bit;
        return true;
    }
    return true;
}

/* 52db:4fd1 (0x75; no flag test): the turn's prologue on the holder c (its combat record: the block's target is
 * cleared, then the pick with flag 1), and the acts of the loop (count 4, DS:bebd 8 at each act's top). */
static bool beholder_run(cok_adventure *game, cok_character *c)
{
    enum { BEHOLDER_ACTS = 4 };
    cok_rolls *r = &game->effects.rolls;
    cok_combat_record *cr = hit_block(game, c, "dqk 52db:4fd1 (effect 0x75)");
    if (cr == NULL) return false;
    uint8_t used = 0, count = BEHOLDER_ACTS;
    bool done = true;
    cr->target = NULL;
    if (!beholder_pick(game, c, true, 0, &done)) return false;
    for (;;) {
        r->damage_type = 8; /* DS:bebd = 8 */
        cok_character *t = NULL;
        if (!hit_target(game, cr->target, "dqk 52db:4fd1 (effect 0x75)", &t)) return false;
        char why[200] = "";
        uint8_t dist = 0;
        if (!game->effects.distance(&game->effects, c->record, cr->target, &dist, why, sizeof why, game)) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
            return false;
        }
        --count;
        if (t == NULL) break;
        if (!beholder_act(game, c, t, dist, &used, &done)) return false;
        if (count == 0 || cr->target == NULL) break;
    }
    return true;
}

/* part 38b: the worn items' and the spells' guards (dqk 78e4:0d99, 12f3, 10e0, 1106, 0f33, 20ab, 0e3e, 7e76:058c, 028c). */

/* 78e4:0d99 (0x3d, fire resistance; ev 6 and 0x0c; applied_only). A fire damage (type bit 1) above 0 is worn down: for each
 * of the dice (DS:b7f4, a byte) the word is 2 less, and floored at the dice count (as a signed word). The save roll gets 4
 * more (DS:b2e7 is a byte). A damage with no magic bit (type 8) is then cancelled (78e4:00a1(0)), so a fire attack without
 * it does nothing to the holder: that is what the original does, kept. The byte counter wraps at 255 and never ends there
 * (the dice come from 199e: at most the dice asked for, so no stop); at event 0x0c the damage may be stale, both run it. */
static bool worn_fire(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    if ((r->damage_type & 1) == 0 || (int16_t)r->amount16 <= 0) return true;
    for (uint8_t i = 1; i <= r->dice; ++i) {
        int16_t v = (int16_t)(r->amount16 - 2);
        if ((int16_t)r->dice > v) v = (int16_t)r->dice;
        set_damage(game, v);
    }
    r->save_roll = (uint8_t)(r->save_roll + 4);
    if ((r->damage_type & 8) == 0) cancel(game, 0);
    return true;
}

/* 78e4:12f3 (0x59, displacement; ev 8 and 0x10; applied_only). Round 0 with no attack roll yet (the battle's set-up): the
 * node's high nibble (value bit 0x10, "has missed") clears. Else, while the node lacks 0x10, the attack roll is 0xff (the
 * first attack in a battle misses) and 0x10 is set. The node is the real one (its value, +3): none is a stop. */
static bool worn_displaced(cok_adventure *game, cok_effect *effect)
{
    cok_rolls *r = &game->effects.rolls;
    if (effect == NULL) return no_node(game, 0x59, 0x12f3);
    if (r->round == 0 && r->attack_roll == 0) {
        effect->value &= 0x0f;
    } else if ((effect->value & 0x10) == 0) {
        r->attack_roll = 0xff;
        effect->value |= 0x10;
    }
    return true;
}

/* 78e4:10e0 (0x4a, speed; ev 0x12; applied_only). The movement byte (DS:b1c6, rolls.movement) doubled. Nothing reads it after:
 * every event 0x12 (52db:010b, the round's start) is followed by 177e:0a5f (52db:01c7), which computes DS:b1c6 afresh (its own
 * 0x4a test doubles the record's movement, dark_queen_movement) and stores it in the block's movement. So the write is lost
 * in the original too; ported as read. */
static bool worn_speed(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    r->movement = (uint8_t)(r->movement * 2u);
    return true;
}

/* 78e4:1106 (0x4e, luck; no list holds it, applied_only). The save roll one more (DS:b2e7 a byte). Reached only by a direct run:
 * nothing runs it, and its removal is a no-op (applied_only). */
static bool worn_luck(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    r->save_roll = (uint8_t)(r->save_roll + 1);
    return true;
}

/* 78e4:0f33 (0x45, invisible to animals; ev 1 and 0x10; applied_only). The test is on the HOLDER's creature flags (+0xc7, the
 * hook's [bp+6]), not the attacker's, as the original reads it: a party member's +0xc7 is 0, so for one holding 0x45 nothing
 * happens; a monster with 0x45 in its flags does. Unless the holder has 0x18 (cok_character_find_effect, 177e:1734), the attack
 * roll is 4 less. */
static bool worn_animal(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *r = &game->effects.rolls;
    if ((cok_field_u8_at(L, c->record, COK_FIELD_CREATURE_FLAGS, 0) & 0x45) == 0) return true;
    if (cok_character_find_effect(c, 0x18) == NULL) r->attack_roll = (uint8_t)(r->attack_roll - 4);
    return true;
}

/* 7e76:058c (0x25, blink; ev 1 and 0x10; applied_only). The holder's combat block (+0x40; none is nothing) whose word at +3
 * is 0 makes the holder untargetable (rolls.untargetable, DS:ae66 = 1) and its attack roll 0xff (a miss). Dark Queen's block
 * word +3 is the initiative (52db:0156 writes it as a word; +4 is its high byte, 0 or 0xff by its sign: rules_dark_queen.c's
 * initiative_high), so the word is 0 when the port's initiative is 0: a holder that has had its turn (or cannot act). The
 * attack slot is +5 there (52db:00e1 sets it to 2 at every round's start), not part of the word. */
static bool worn_blink(cok_adventure *game, cok_character *c)
{
    cok_combat_record *cr = block(c);
    cok_rolls *r = &game->effects.rolls;
    if (cr == NULL) return true;
    if (cr->initiative != 0) return true;
    r->untargetable = 1;
    r->attack_roll = 0xff;
    return true;
}

/* 78e4:0e3e (0x3f, minor globe; ev 6 and 9; applied_only). A spell being cast (DS:b2ea) of level 3 or below (the level byte,
 * unsigned) with the magic bit (type 8) is cancelled (78e4:00a1(0)); no spell, or a higher level, nothing. */
static bool worn_globe(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    if (r->spell == 0 || spell_level(game) > 3) return true;
    if ((r->damage_type & 8) != 0) cancel(game, 0);
    return true;
}

/* 78e4:20ab (0x78, terrified; ev 4 and 0x0a; no flag test: a removal runs it too, as the original does). The damage word is 2
 * less (floored at 0: a word at 2 or below becomes 0), and the attack roll 2 less. */
static bool worn_terrified(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    if ((int16_t)r->amount16 > 2) set_damage(game, (int16_t)(r->amount16 - 2));
    else set_damage(game, 0);
    r->attack_roll = (uint8_t)(r->attack_roll - 2);
    return true;
}

/* 7e76:028c (0x20, dispel evil; ev 2, on the attacker after its blow, and ev 3, on the target; applied_only). The holder's
 * combat block (none is nothing); its target (+0x0b, kept in rolls.target) is the one to dispel: a NULL target reads the
 * target's creature flags at 0000:00c7, undefined, a stop. The target is evil by its flags' bit 1 (read before the save). It
 * saves by type 4 with no bonus, and is always saved for (the save is rolled whatever it is). An evil target that failed
 * the save is "dispelled" (cok_combat_kill, status 8), and the holder loses effects 4 and 0x20 (this one: nothing after the
 * removal); any other target, evil or not, "resists dispel evil" (row 10, waited). */
static bool worn_dispel(cok_adventure *game, cok_character *c)
{
    enum { DISPEL = 0x20 };
    cok_rolls *r = &game->effects.rolls;
    cok_combat_record *cr = block(c);
    if (cr == NULL) return true;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:028c", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:02b8 reads the target's creature flags (+0xc7) at 0000:00c7 "
                                                    "with no target");
        return false;
    }
    r->target = cr->target;
    bool evil = (cok_field_u8_at(cok_game_rules(game)->character, t->record, COK_FIELD_CREATURE_FLAGS, 0) & 1) != 0;
    bool made;
    if (!queen_save(game, t, 4, 0, &made)) return false;
    if (evil && !made) {
        if (!cok_combat_kill(game, t, 8, "is dispelled")) return false;
        if (!cok_effects_remove(&game->effects, c, NULL, 4)) return cok_adventure_effect_failed(game);
        /* This node is freed by the removal: nothing after it. */
        return cok_effects_remove(&game->effects, c, NULL, DISPEL) || cok_adventure_effect_failed(game);
    }
    return cok_arena_say(game, t, "resists dispel evil", 10, true);
}

/* part 38a: the power-0 weapons: the Hoopak (0x83), the Mace of Disruption (0x93), the Footman's Dragonlance (0xc8), the
 * Long Sword +3 Dragon Slayer (0xd6) and the vorpal Long Sword (0x73). The statics are weapons_ named (sibling sub-parts).
 * Each is an item's effect (+0x37) with power 0 (queen_view.c's queen_item_power): the item adds it when readied. */

/* The holder's readied weapon (+0x0c, the slot 0 item, not its ammunition): NULL where none is readied. */
static const uint8_t *weapons_readied(const cok_character *c)
{
    size_t weapon = c->slots[0];
    if (weapon == 0 || weapon > c->item_count) return NULL;
    return c->items[weapon - 1];
}

/* 7e76:0c28 (0x83, the Hoopak; ev 4 and 0x0a: the attacker's damage roll and its attack roll; no flag test). In a battle the
 * holder's target is measured (51c2:0b26, from the holder) and the holder's THAC0 (+0x18d) is set to its base (+0x87). Within
 * 1 square: 1d6 (counted) plus the strength damage bonus, the readied weapon's bonus (+0x30, unsigned: a cursed 0xff adds
 * 255) and 2 go into the damage word, and the strength hit bonus is added to the THAC0; else 1d4 plus the bonus and 1, and
 * the dexterity missile bonus is added to the THAC0. No readied weapon: the bonus is the routine's uninitialised local
 * ([bp-1], read at both branches), undefined: a stop, cited. A NULL target goes to the measure as it is (the hook takes it). */
static bool weapons_hoopak(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_rolls *r = &game->effects.rolls;
    if (game->vm.mode != 5) return true;
    cok_combat_record *cr = hit_block(game, c, "dqk 7e76:0c28");
    if (cr == NULL) return false;
    char why[200] = "";
    uint8_t d = 0;
    if (!game->effects.distance(&game->effects, c->record, cr->target, &d, why, sizeof why, game)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    cok_field_set8(L, c->record, COK_FIELD_THAC0, cok_field_u8(L, c->record, COK_FIELD_BASE_THAC0));
    const uint8_t *weapon = weapons_readied(c);
    if (weapon == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:0c28 adds the readied weapon's bonus, an uninitialised "
                                                    "local, with none readied");
        return false;
    }
    int bonus = weapon[rules->item_record.bonus];
    int8_t strength = 0, hit = 0;
    if (d < 2) {
        if (!cok_character_strength_bonus(c->record, rules, true, &strength, why, sizeof why)) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
            return false;
        }
        int dice = cok_dice_count(&game->vm.seed, 1, 6, &r->dice);
        set_damage(game, (int16_t)(uint16_t)(dice + strength + bonus + 2));
        if (!cok_character_strength_bonus(c->record, rules, false, &hit, why, sizeof why)) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
            return false;
        }
        cok_field_add8(L, c->record, COK_FIELD_THAC0, hit);
    } else {
        int dice = cok_dice_count(&game->vm.seed, 1, 4, &r->dice);
        set_damage(game, (int16_t)(uint16_t)(dice + bonus + 1));
        cok_field_add8(L, c->record, COK_FIELD_THAC0, cok_character_dexterity_missile(c->record, rules));
    }
    return true;
}

/* 7e76:0d36 (0x93, the Mace of Disruption; ev 4; applied_only). In a battle, the target (the holder's combat record's, read
 * with no test). An undead target (+0xc7 & 0x20) takes the damage word doubled, no draw. Else the kill (148f:00d4, status 8,
 * "is disrupted") when its +0x5c word is not 0, or when the target holds 0xc6 (the FIRESHADOW's ray) and a d2 (drawn only
 * then) comes up 1; a 2 leaves the word test. No kill, no word. The NULL target is read through NULL: a stop. */
static bool weapons_disrupt(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_rolls *r = &game->effects.rolls;
    if (game->vm.mode != 5) return true;
    cok_combat_record *cr = hit_block(game, c, "dqk 7e76:0d36");
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:0d4f", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:0d60 reads the target's creature flags through NULL");
        return false;
    }
    if ((cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 0) & 0x20) != 0) {
        set_damage(game, (int16_t)(uint16_t)((uint16_t)r->amount16 << 1));
        return true;
    }
    /* The +0x5c word (COK_FIELD_UNDEAD, an int in Dark Queen's records). */
    bool kill = cok_combat_field_word(rules, t->record, COK_FIELD_UNDEAD) != 0;
    if (cok_character_find_effect(t, 0xc6) != NULL) {
        uint8_t d = cok_dice(&game->vm.seed, 1, 2);
        kill = d == 1 || kill;
    }
    if (!kill) return true;
    return cok_combat_kill(game, t, 8, "is disrupted");
}

/* 7e76:0ded (0xc8, the Footman's Dragonlance; ev 4; no flag test). In a battle, a target with the dragon flag (+0xc8 & 0x80)
 * takes the holder's hit points (+0x198, a byte) as the damage word. A NULL target is read through NULL: a stop. */
static bool weapons_lance(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (game->vm.mode != 5) return true;
    cok_combat_record *cr = hit_block(game, c, "dqk 7e76:0df0");
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:0df0", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:0df9 reads the target's creature flags through NULL");
        return false;
    }
    if ((cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1) & 0x80) != 0)
        set_damage(game, (int16_t)cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS));
    return true;
}

/* 7e76:0e24 (0xd6, the Long Sword +3 Dragon Slayer; events 4 and 0x0b; no flag test). In a battle. If the holder is the
 * selected member (DS:ad67: the attacker at event 4) and its target is a dragon (+0xc8 & 0x80): a target holding 0x54 (the RED
 * DRAGON's breath) takes 6 more on the damage word, and any other takes 3d12 (counted) plus the holder's strength damage
 * bonus plus 6 in place of it. Else, the selected member (the attacker, at event 0x0b) being a dragon adds 3 to the attack
 * roll (DS:bec5). That write has no effect: every caller of event 0x0b (52db:1588, 7fd8:38cc, 849a:123f; attack.c's
 * event 0x0b before cok_combat_hit) then calls 148f:1771, whose d20 overwrites DS:bec5 (148f:1799). Ported as read. With the
 * holder selected, a NULL target is read through NULL; with none selected the other branch reads 0000:00c8. */
static bool weapons_slayer(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_rolls *r = &game->effects.rolls;
    if (game->vm.mode != 5) return true;
    cok_character *sel = selected_member(game);
    if (sel == c) {
        cok_combat_record *cr = hit_block(game, c, "dqk 7e76:0e31");
        if (cr == NULL) return false;
        cok_character *t;
        if (!hit_target(game, cr->target, "dqk 7e76:0e31", &t)) return false;
        if (t == NULL) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:0e57 reads the target's creature flags through NULL");
            return false;
        }
        if ((cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1) & 0x80) == 0) return true;
        if (cok_character_find_effect(t, 0x54) != NULL) {
            set_damage(game, (int16_t)(r->amount16 + 6));
            return true;
        }
        int dice = cok_dice_count(&game->vm.seed, 3, 12, &r->dice);
        int8_t strength = 0;
        char why[200] = "";
        if (!cok_character_strength_bonus(c->record, rules, true, &strength, why, sizeof why)) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
            return false;
        }
        set_damage(game, (int16_t)(uint16_t)(dice + strength + 6));
        return true;
    }
    if (sel == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:0eaa reads the selected member's creature flags (DS:ad67) "
                                                    "with none selected (0000:00c8)");
        return false;
    }
    if ((cok_field_u8_at(L, sel->record, COK_FIELD_CREATURE_FLAGS, 1) & 0x80) != 0)
        r->attack_roll = (uint8_t)(r->attack_roll + 3);
    return true;
}

/* 7e76:0b74 (0x73, the vorpal Long Sword; ev 2: the attacker after its blow; applied_only). In a battle, on a critical
 * (rolls.critical, DS:c6b9), a target without +0xc8 & 0x20 is beheaded: "is beheaded", status 6 (148f:00d4). A NULL target
 * is read through NULL: a stop. */
static bool weapons_vorpal(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (game->vm.mode != 5 || !game->effects.rolls.critical) return true;
    cok_combat_record *cr = hit_block(game, c, "dqk 7e76:0b8e");
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:0b8e", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:0b9f reads the target's creature flags through NULL");
        return false;
    }
    if ((cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1) & 0x20) != 0) return true;
    return cok_combat_kill(game, t, 6, "is beheaded");
}

/* part 38d: the timers and the water. The four timers run when their node (flag 1) is removed: by the timer walk when its
 * minutes run out (1396:019f, dark_queen.c's pass_time), by a cure, or by the battle's end. A removal by a cure sets the
 * curing flag (DS:b184), so again adds nothing then. */

/* 78e4:0df6 (0x3e, the constitution's effect) and 78e4:4ee7 (0xd7, the MUMMY's disease): the mending, no flag test. The node
 * is re-added with its own id and value (again, flag 1) for its minutes: 60 for 0x3e, 0x3840 for 0xd7. The minutes are
 * picked here by the id, not passed as the row's value (a uint8_t, where 0x3840 does not fit). Then one hit point is
 * healed (148f:25f7 with flag 1: only below the maximum) and "is fully/partially healed" said (177e:187a) if it was.
 * Outside a battle queen_healed draws the member's row again after its text (177e:187a's 5e22:0065), so a hurt holder whose node
 * runs out in camp is healed and said there too.
 * Any other id is not this routine's: a stop. No node: a stop. */
static bool timers_mending(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    uint16_t minutes;
    if (effect == NULL) return no_node(game, 0x3e, 0x0df6);
    if (effect->id == 0x3e) minutes = 60;
    else if (effect->id == 0xd7) minutes = 0x3840;
    else {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "effect 0x%02x runs the mending (dqk 78e4:0df6, 78e4:4ee7) "
                                                    "with no minutes", effect->id);
        return false;
    }
    bool added;
    if (!again(game, c, effect->id, effect->value, minutes, &added)) return false;
    if (!added) return true;
    bool healed = false;
    if (!cok_effects_heal(&game->effects, c, 1, true, &healed)) return cok_adventure_effect_failed(game);
    return !healed || queen_healed(game, c);
}

/* 78e4:37aa (0xac, the MUMMY's rot; no flag test). While curing (DS:b184) nothing. Else "Rots..." (row 10, waited), the
 * charisma (+0x83, unsigned) down by 2 above 3, then at least 3. Then the node's value (the rot's rounds: 0x20 a round)
 * above 1 in rounds (unsigned idiv: value / 0x20 > 1) takes 0x20 off the node and re-adds it for 30 days (0xa8c0) with that
 * value, else the holder dies: "Dies rots away" (148f:00d4, status 8; cok_combat_kill in a battle and outside one). The
 * node is the one being removed (017d runs its handler first), so its value written here is what again passes on. No
 * node: a stop. */
static bool timers_rot(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    enum { ROT_MINUTES = 0xa8c0, ROT_ROUND = 0x20, ROT_STATUS_DEAD = 8 };
    if (effect == NULL) return no_node(game, 0xac, 0x37aa);
    if (game->effects.rolls.curing != 0) return true;
    /* 177e:156e: cok_arena_say, which in a battle is the arena's say and outside one (the usual case: the node lasts
     * 30 days) the camp's shape, whose text and wait draw (one per character while the text is slow, one for the wait:
     * 8 for "Rots...", measured by the flow timers). */
    if (!cok_arena_say(game, c, "Rots...", 10, true)) return false;
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t charisma = cok_field_u8_at(L, c->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA);
    if (charisma > 3) charisma = (uint8_t)(charisma - 2);
    if (charisma < 3) charisma = 3;
    cok_field_set8_at(L, c->record, COK_FIELD_SCORE, COK_SCORE_CHARISMA, charisma);
    if (effect->value / ROT_ROUND > 1) {
        effect->value = (uint8_t)(effect->value - ROT_ROUND);
        bool added;
        return again(game, c, 0xac, effect->value, ROT_MINUTES, &added);
    }
    /* 148f:00d4, in a battle and outside one alike (the say is the camp's shape outside, with no wait; the kill's pause,
     * the speed's wait, the clear, then the party list). */
    return cok_combat_kill(game, c, ROT_STATUS_DEAD, "Dies rots away");
}

/* 78e4:1b0b (0x6e, the paladin's cures back; no flag test but its own): runs only when the node is removed (flag 1, the
 * removing flag [bp+0xe] nonzero). The class 3 (paladin) level (177e:2234: the byte, unsigned) divided by 5, plus 1,
 * is the holder's cures (+0x88, COK_FIELD_KNIGHT_TIER: the field that names the byte, field.h). */
static bool timers_cures(cok_adventure *game, cok_character *c, bool removing)
{
    if (!removing) return true;
    const cok_character_layout *L = cok_game_rules(game)->character;
    unsigned level = cok_field_u8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 3);
    cok_field_set8(L, c->record, COK_FIELD_KNIGHT_TIER, (uint8_t)(level / 5 + 1));
    return true;
}

/* 78e4:2515 (0x95, underwater; event 4, the attacker's damage roll; no flag test). With the 0x96 effect on the holder (free
 * action: 177e:1734), nothing. The item struck with (07d4, the selected member's weapon or ammunition) is NULL: nothing. A
 * missile weapon of the holder (51c2:0cbf, its readied weapon's range above 1) makes the damage word 0. Else, an item whose
 * type's byte 7 is not 0 (1 or 0x80: slashing and blunt) caps the damage word at the holder's damage bonus (+0x196, signed)
 * plus 1, by the signed minimum (10d7:263c). The piercing type (byte 7 0) is untouched. A type past ITEMS reads past the
 * table: a stop, cited, as type7_half does. */
static bool timers_water(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (cok_character_find_effect(c, 0x96) != NULL) return true;
    cok_character *a;
    const uint8_t *m;
    if (!struck_item(game, 0x2515, &a, &m)) return false;
    if (m == NULL) return true;
    bool missile;
    if (!cok_combat_missile_weapon(&game->item_types, c, &missile)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "an item type past ITEMS reads past the table (dqk 51c2:0cbf, "
                                                    "78e4:2515)");
        return false;
    }
    if (missile) {
        set_damage(game, 0);
        return true;
    }
    uint8_t kind = m[cok_game_rules(game)->item_record.type];
    if (kind >= COK_ITEM_TYPES) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "an item type past ITEMS reads past the table (DS:ae3e, "
                                                    "dqk 78e4:2515)");
        return false;
    }
    if (game->item_types.type[kind][7] == 0) return true;
    int16_t cap = (int16_t)(cok_field_s8_at(L, c->record, COK_FIELD_DAMAGE_BONUS, 1) + 1);
    if (game->effects.rolls.amount16 > cap) set_damage(game, cap);
    return true;
}

/* 78e4:425b after the value is spent: the aim is the computer's Hold Person (queen_targets, as the EYE's): outside a
 * battle the camp's targets are a stop (2d99:0fd1); with no one selected the caster is read through NULL: a stop. Not
 * done, nothing more. The cone of width 2 and length 6 (queen_cone) from the GORGON's cell to the spell's. Each target
 * must be on the other side (the breath's side test; a NULL target there is read through NULL, a stop, cited), else the
 * turn is kept with no words. Else "breathes" (row 10, waited), the GORGON turns to the first target, the panel, the
 * pose, and the missile (slot 0x13, 1 frame, delay 0x1e) flies from its cell to the first target's. Each target (a NULL
 * one is skipped) saves by type 1 (no bonus); a failed save kills it with status 7 (cok_combat_kill: "is petrified by the
 * gorgon's breath", then event 0x0d, before the next target). The turn ends. */
static bool gorgon_fire(cok_adventure *game, cok_effect *node, cok_character *c)
{
    enum { HOLD_PERSON = 0x17, STONE = 7 };
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    (void)node;
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the GORGON's stone breath outside a battle (DS:c6ed, the camp's targets)",
                                     "dqk 2d99:0fd1");
    cok_character *caster = selected_member(game);
    if (caster == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 52db:1f78 reads the caster (DS:ad67) with none selected "
                                                    "(dqk 78e4:425b)");
        return false;
    }
    bool done;
    if (!queen_targets(game, caster, HOLD_PERSON, true, &done)) return false;
    if (game->vm.abort || !done) return true;
    int8_t x = cok_combat_x(combat, c->record), y = cok_combat_y(combat, c->record);
    if (!queen_cone(game, x, y, game->spell_x, game->spell_y, 2, 6)) return false;
    /* The side test (78e4:42dd): every target on the other side from the GORGON (as the EYE's). */
    unsigned other = cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE) == 0 ? 1 : 0;
    for (unsigned i = 1; i <= game->spell_target_count; ++i) {
        cok_character *t = game->spell_targets[i];
        if (t == NULL) {
            cok_adventure_fail(game, COK_ECL_UNDEFINED, "the breath's target is read through NULL (dqk 78e4:42e3)");
            return false;
        }
        if (cok_combat_field_word(rules, t->record, COK_FIELD_HOSTILE) != other) done = false;
    }
    if (game->spell_target_count == 0 || !done) return true;
    if (!cok_arena_say(game, c, "breathes", 10, true)) return false;
    cok_character *t1 = queen_first_target(game);
    if (t1 == NULL) return false;
    uint8_t dir;
    if (!cok_combat_direction(combat, c, t1, &dir)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "no direction's wedge holds the breath's first target (dqk "
                                                    "5837:16dd, 78e4:425b), where the original loops for ever");
        return false;
    }
    if (!cok_arena_panel(game, c)) return false;
    if (!cok_arena_pose(game, c, dir, 1, false)) return false;
    if (!cok_arena_missile_frames(game, 0x13)) return false;
    if (!cok_arena_missile(game, x, y, cok_combat_x(combat, t1->record), cok_combat_y(combat, t1->record), 1, 0x1e))
        return false;
    for (unsigned i = 1; i <= game->spell_target_count; ++i) {
        cok_character *t = game->spell_targets[i];
        if (t == NULL) continue;
        bool made;
        if (!queen_save(game, t, 1, 0, &made)) return false;
        if (!made && !cok_combat_kill(game, t, STONE, "is petrified by the gorgon's breath")) return false;
    }
    cok_combat_end_turn(c);
    return true;
}

/* part 38c: the GORGON's stone breath (dqk 78e4:425b, 0xcb; ev 0x0e: the computer's fight turn, no flag test). A value
 * of 0 does nothing (no draw, the flag never set). Else the value is spent (node->value - 1) before the aim, whether or not
 * the breath fires. The damage type is 0 (DS:bebd) and the images flag (DS:c280) is set for the run, cleared at its end. */
static bool gorgon_breath(cok_adventure *game, cok_effect *node, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    if (node == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the GORGON's stone breath (dqk 78e4:425b) is run with no effect");
        return false;
    }
    if (node->value == 0) return true;
    node->value = (uint8_t)(node->value - 1);
    r->images = 1;
    r->damage_type = 0;
    bool ok = gorgon_fire(game, node, c);
    r->images = 0;
    return ok;
}

/* part 38f: the touches and blows (dqk 7e76 and 78e4): the stone touch 0x41, the stun touch 0x81, stunned 0x82, the shock
 * 0x68, the giant bane 0x4b and plus three 0x91. The statics are touch_ named (sibling sub-parts); touch_paralyze (35b) is the
 * LICH's. The 0x8b bite is spider_poison's (COK_FX_QUEEN_POISON_BITE, its row's value 0xfe). */

/* The creature flags' second byte (+0xc8) of t: the flags of a monster (a giant: bit 1, a reptile: bit 4). */
static uint8_t touch_flags(cok_adventure *game, cok_character *t)
{
    return cok_field_u8_at(cok_game_rules(game)->character, t->record, COK_FIELD_CREATURE_FLAGS, 1);
}

/* 7e76:069f (0x41, the stone touch; ev 2, 3; applied_only). The holder's combat record (+0x40) NULL returns; else its target
 * (+0x0b, DS:bce3, read with no test) saves of type 1 with no bonus: made, nothing; else "is turned to stone" (status 7,
 * 148f:00d4). A NULL target is read through NULL by the save: a stop, cited. */
static bool touch_stone(cok_adventure *game, cok_character *c)
{
    cok_combat_record *cr = block(c);
    if (cr == NULL) return true;
    game->effects.rolls.target = cr->target;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:06b9", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:06d1 (148f:1886) reads a NULL target's saving throw");
        return false;
    }
    bool made;
    if (!queen_save(game, t, 1, 0, &made)) return false;
    if (made) return true;
    return cok_combat_kill(game, t, 7, "is turned to stone");
}

/* 7e76:0bc0 (0x81, the stunning touch; ev 2; applied_only). In a battle (DS:ae57 5) the holder's combat record (+0x40, read
 * with no test) gives its target (+0x0b, DS:bce3); a type 1 save with no bonus made ends it; else 0x82 is added for 3
 * minutes, value 0, flag 0, kind 0, not saved, "is stunned" (148f:252c). A NULL record or target is read through NULL: a
 * stop, cited. */
static bool touch_stun(cok_adventure *game, cok_character *c)
{
    if (game->vm.mode != 5) return true;
    cok_combat_record *cr = hit_block(game, c, "dqk 7e76:0bd6 (effect 0x81)");
    if (cr == NULL) return false;
    game->effects.rolls.target = cr->target;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:0bda (effect 0x81)", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:0bef (148f:1886) reads a NULL target's saving throw");
        return false;
    }
    bool made;
    if (!queen_save(game, t, 1, 0, &made)) return false;
    if (made) return true;
    return cok_cast_add_effect(game, t, 0x82, 3, 0, false, 0, false, "is stunned");
}

/* 78e4:2128 (0x82, stunned; ev 7, the holder's turn at the menu or the computer's; no flag test): 51c2:0c11 ends the holder's
 * turn (initiative, spell, guard and movement cleared, cok_combat_end_turn, which a NULL record leaves alone). */
static bool touch_stunned(cok_character *c)
{
    cok_combat_end_turn(c);
    return true;
}

/* 7e76:0985 (0x68, the shock; ev 3; no flag test). In a battle (DS:ae57 5) the holder's combat record (+0x40) and its target
 * (+0x0b) are read with no test: a NULL record is read through NULL (a stop), a NULL target is nothing. Else the damage type
 * is 9 (fire and magic; DS:bebd, left so), a type 4 save with no bonus (148f:1886) is made, then 148f:199e counts 4d6 and
 * 148f:2214 does the damage, halved by a made save (kind 2). */
static bool touch_shock(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    if (game->vm.mode != 5) return true;
    cok_combat_record *cr = hit_block(game, c, "dqk 7e76:0995 (effect 0x68)");
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:0999 (effect 0x68)", &t)) return false;
    if (t == NULL) return true;
    r->damage_type = 9;
    bool made;
    if (!queen_save(game, t, 4, 0, &made)) return false;
    uint16_t amount = cok_dice_count(&game->vm.seed, 4, 6, &r->dice);
    return queen_cast_damage(game, t, amount, 2, made);
}

/* 7e76:07c8 (0x4b, the giant bane; ev 4; applied_only). The holder's combat record (+0x40) NULL returns; else its target
 * (+0x0b, DS:bce3, read with no test) must be a giant (creature flags bit 1, +0xc8; a NULL target is read through NULL, a
 * stop). A giant takes the damage word 6d6 counted (148f:199e) plus the holder's strength damage bonus (177e:11f9, signed),
 * and the attack roll goes up by one. */
static bool touch_giant(cok_adventure *game, cok_character *c)
{
    cok_rolls *r = &game->effects.rolls;
    cok_combat_record *cr = block(c);
    if (cr == NULL) return true;
    r->target = cr->target;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:07e2 (effect 0x4b)", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:07ee reads a NULL target's creature flags (+0xc8)");
        return false;
    }
    if ((touch_flags(game, t) & 1) == 0) return true;
    uint8_t sum = cok_dice_count(&game->vm.seed, 6, 6, &r->dice);
    int8_t bonus = 0;
    char why[200] = "";
    if (!cok_character_strength_bonus(c->record, cok_game_rules(game), true, &bonus, why, sizeof why)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    set_damage(game, (int16_t)(sum + bonus));
    r->attack_roll = (uint8_t)(r->attack_roll + 1);
    return true;
}

/* 7e76:0d07 (0x91, plus three; ev 4; no flag test). In a battle (DS:ae57 5) the holder's combat record (+0x40) and its target
 * (+0x0b) are read with no test: a NULL one is read through NULL (a stop). A target whose creature flags have bit 4 (a
 * reptile) takes +3 on the damage word. */
static bool touch_plus3(cok_adventure *game, cok_character *c)
{
    if (game->vm.mode != 5) return true;
    cok_combat_record *cr = hit_block(game, c, "dqk 7e76:0d17 (effect 0x91)");
    if (cr == NULL) return false;
    cok_character *t;
    if (!hit_target(game, cr->target, "dqk 7e76:0d1b (effect 0x91)", &t)) return false;
    if (t == NULL) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 7e76:0d25 reads a NULL target's creature flags (+0xc8)");
        return false;
    }
    if ((touch_flags(game, t) & 4) != 0) set_damage(game, (int16_t)(game->effects.rolls.amount16 + 3));
    return true;
}

/* part 38g: the struck defences (0x43, 0x50, 0x51, 0x52), the second slot's attacks (0x63), the gains (0x71) and effect
 * 0x7f's node read as an item. The statics are guard_ named (sibling sub-parts). */

/* 78e4:0eeb (0x43; ev 5; not applied_only). The item struck with (07d4) whose type's byte 7 has 0x80 halves the damage word
 * (idiv: signed; type7_half's shape, with the bit test in place of 1 or below). No item, nothing. A type past ITEMS stops, as
 * type7_half does. */
static bool guard_type80(cok_adventure *game)
{
    cok_rolls *r = &game->effects.rolls;
    cok_character *a;
    const uint8_t *m;
    if (!struck_item(game, 0x0eeb, &a, &m)) return false;
    if (m == NULL) return true;
    uint8_t kind = m[cok_game_rules(game)->item_record.type];
    if (kind >= COK_ITEM_TYPES) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "an item type past ITEMS reads past the table (DS:ae3e, "
                                                    "dqk 78e4:0eeb)");
        return false;
    }
    if ((game->item_types.type[kind][7] & 0x80) != 0) set_damage(game, (int16_t)(r->amount16 / 2));
    return true;
}

/* 78e4:11d1 (0x50, need 3) and 78e4:1214 (0x51, need 4); ev 5; not applied_only. The item struck with (07d4) whose bonus (+0x30)
 * is below need, signed (jnl: a cursed 0xff is -1, below, and halves), halves the damage word (idiv). No item, nothing. The
 * unsigned test of 0d35 (needs_bonus) is not this one. cite is the routine's offset (h->address, 78e4). */
static bool guard_bonus(cok_adventure *game, int8_t need, unsigned cite)
{
    cok_rolls *r = &game->effects.rolls;
    cok_character *a;
    const uint8_t *m;
    if (!struck_item(game, cite, &a, &m)) return false;
    if (m != NULL && (int8_t)m[cok_game_rules(game)->item_record.bonus] < need)
        set_damage(game, (int16_t)(r->amount16 / 2));
    return true;
}

/* 78e4:1257 (0x52; ev 5 and 0x0f; not applied_only). The item struck with (07d4) whose type (+0x28) is 0x4a, the quarrels'
 * second type (rules.characters.quarrels_also, rules_dark_queen.c's 177e:0be2), kills its holder: "is slain" (148f:00d4 with
 * status 6). No item, or another type, nothing. At event 0x0f (the start of the holder's turn, 148f:1112) the selected member is
 * the holder itself, so its own weapon or ammunition of that type slays it. */
static bool guard_slain(cok_adventure *game, cok_character *c)
{
    cok_character *a;
    const uint8_t *m;
    if (!struck_item(game, 0x1257, &a, &m)) return false;
    if (m == NULL || m[cok_game_rules(game)->item_record.type] != 0x4a) return true;
    return cok_combat_kill(game, c, 6, "is slain");
}

/* 78e4:14a6 (0x63; ev 0x12, the round's start, per record; no flag test): a d4 each round (148f:1968 (1, 4)); a 1 gives the
 * holder's second slot 8 attacks, else 4. The slot's byte is the holder's +0x191, which COK_FIELD_ATTACKS_LEFT names at index 2
 * (its first index is 1, at +0x190, so index 2 is +0x191). */
static void guard_attacks(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t d = cok_dice(&game->vm.seed, 1, 4);
    cok_field_set8_at(L, c->record, COK_FIELD_ATTACKS_LEFT, 2, d == 1 ? 8 : 4);
}

/* 78e4:1bd5 (0x71; applied_only: the routine tests the removing flag first, [bp+0xe]): "gains Giant Strength" (row 10, waited).
 * The routine sprintf's "%s%s" of "gains " (DS:3c3a) and the far pointer at DS:66e8, which is 322e:6d11, "Giant Strength"
 * (1df9:04f3); nothing in the disassembly writes DS:66e8, so the text is fixed. */
static bool guard_gains(cok_adventure *game, cok_character *c)
{
    return cok_arena_say(game, c, "gains Giant Strength", 10, true);
}

/* 78e4:4f34 (effect 0x7f; the item power 0's routine, which the runner 78e4:58e5 calls for any id while DS:bd91 is set, and
 * which queen_item_power ports for the items). The row runs only for a node of id 0x7f, which no shipped data or code adds: a
 * flag-1 node being removed (017d runs the handler only for flag 1, so a flag-0 removal does not get here), or a run of the
 * node. Both read the node's +0x37 past its five bytes (undefined): the port stops, cited. */
static bool guard_power_node(cok_adventure *game)
{
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "effect 0x7f's node is read as an item (dqk 78e4:4f34, the item power 0, "
                                                "ported as queen_item_power)");
    return false;
}

/* part 38h: the blade by form (78e4:1df6, 0x74; ev 4, the attacker's damage roll; no flag test). The form is DS:b2ef,
 * the swings made with attack slot 1 in this strike (DS:b2ee + slot: 52db:1417 clears it at 1434 and adds one per swing
 * of slot 1 at 1694's inc byte [bx+b2ee], before the hit roll and the damage roll's event 4; the port's
 * combat.swings[1], attack.c's ++combat->swings[slot]). It is 0 for a swing of slot 2 (made first). Forms 1-6 (the
 * case is form - 1) draw their dice (count, sides): Two-Handed Sword 1d10, Bastard Sword 2d4, Long Sword 1d8, Scimitar
 * 1d8, Dagger 1d4, Spear 1d6. The damage word is the dice plus the holder's strength damage bonus (177e:11f9) plus 4,
 * and the text "<name>+4" (the name's words, DS:3fa5 and the rest, which are item words 20, 16, 18, 13, 4 and 14) is
 * in the battle's window (1a62:0311 from cells 0x17-0x26, rows 7-9: arguments 0x17, 7, 0x26, 9, grey, bg 0, clear 1,
 * the text). Any other form (0, 7 and up) prints the empty text, the window cleared. */
static bool claws_blade(cok_adventure *game, cok_character *c, unsigned form, char text[41])
{
    enum { CLAWS_NAMES = 6 };
    static const struct { uint8_t count, sides, name; } blades[CLAWS_NAMES] = {
        {1, 10, 20}, /* 1: Two-Handed Sword, DS:3fa5 */
        {2, 4, 16},  /* 2: Bastard Sword, DS:3f95 */
        {1, 8, 18},  /* 3: Long Sword, DS:3f9d */
        {1, 8, 13},  /* 4: Scimitar, DS:3f89 */
        {1, 4, 4},   /* 5: Dagger, DS:3f65 */
        {1, 6, 14},  /* 6: Spear, DS:3f8d */
    };
    char why[200] = "";
    int8_t bonus;
    text[0] = '\0';
    if (!cok_character_strength_bonus(c->record, cok_game_rules(game), true, &bonus, why, sizeof why)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s (dqk 78e4:1df6, 177e:11f9)", why);
        return false;
    }
    if (form >= 1 && form <= CLAWS_NAMES) {
        const unsigned k = form - 1;
        uint8_t d = cok_dice(&game->vm.seed, blades[k].count, blades[k].sides);
        set_damage(game, (int16_t)(d + bonus + 4));
        snprintf(text, 41, "%s+4", queen_item_word(blades[k].name));
    }
    return cok_arena_report(game, text, (cok_text_window){0x17, 7, 0x26, 9});
}

/* part 39b: the AURAK's revivals (78e4:287d, 2e60, 30a9, 30c2). A node's removal (148f:017d) runs its handler first when the
 * node's flag is 1, and unlinks it after; a NULL node is the holder's first effect of the id. */
static bool aurak_add(cok_adventure *game, cok_character *c, uint8_t id, uint16_t minutes, bool on_remove)
{
    return add_raw(game, c, id, minutes, 0xff, on_remove);
}

static bool aurak_remove(cok_adventure *game, cok_character *c, cok_effect *node, uint8_t id)
{
    return cok_effects_remove(&game->effects, c, node, id) || cok_adventure_effect_failed(game);
}

/* 78e4:287d (0x98, ev 0x0d and 0x0e) and 78e4:2e60 (0xa0, ev 0x0d): the AURAK put back, one routine for both. A holder whose
 * status is 0 is left alone; at 0x0e any other status revives it (a quirk, kept). The status becomes 0 and the active byte 1,
 * before the placement (148f:26c1, which places the record at its cell and, if placed, sets the hit points to 20). Not placed,
 * that is all (status 0, active 1, the hit points as they were). Placed, 0x98 adds 0xa0, 0xa1 and 0xa2 (0 minutes, flag 0)
 * and 0xa3 (6 minutes, flag 1), removes its own node (flag 0: no handler) and clears the memorised spells (+0xce, 0x89 bytes);
 * the text is "goes mad!". 0xa0 adds 0xa5, 0xd2, 0xa6 (3 minutes, flag 0) and 0xa7, then removes 0xa0, 0x97, 0xa1, 0xa2 and
 * 0xa3 (NULL nodes, in that order; 0xa3's flag-1 handler runs at its removal), and clears nothing; the text is "rises in a
 * new form". The revived holder's own 0xa0 finds status 0 on the same walk, so it does not run again. */
static bool aurak_rises(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *r = c->record;
    if (cok_field_u8(L, r, COK_FIELD_STATUS) == 0) return true;
    bool form = effect->id == 0xa0;
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    bool placed;
    if (!cok_combat_revive(game, c, 0x14, form ? "rises in a new form" : "goes mad!", &placed)) return false;
    if (!placed) return true;
    if (!form) {
        if (!aurak_add(game, c, 0xa0, 0, false) || !aurak_add(game, c, 0xa1, 0, false) ||
            !aurak_add(game, c, 0xa2, 0, false) || !aurak_add(game, c, 0xa3, 6, true) ||
            !aurak_remove(game, c, effect, 0x98))
            return false;
        enum { AURAK_MEMORIZED_BYTES = 0x89 };
        memset(r + cok_field_offset(L, COK_FIELD_MEMORIZED), 0, AURAK_MEMORIZED_BYTES);
        return true;
    }
    if (!aurak_add(game, c, 0xa5, 0, false) || !aurak_add(game, c, 0xd2, 0, false) ||
        !aurak_add(game, c, 0xa6, 3, false) || !aurak_add(game, c, 0xa7, 0, false))
        return false;
    return aurak_remove(game, c, NULL, 0xa0) && aurak_remove(game, c, NULL, 0x97) &&
           aurak_remove(game, c, NULL, 0xa1) && aurak_remove(game, c, NULL, 0xa2) &&
           aurak_remove(game, c, NULL, 0xa3);
}

/* 78e4:30a9 (0xa2, ev 0x0a; no flag test): the attack roll (DS:bec5) 2 more, and the holder's armour bytes (+0x18e, +0x18f)
 * 2 more each, at every attack roll: they grow for as long as the node lasts. */
static bool aurak_rage(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *r = &game->effects.rolls;
    r->attack_roll = (uint8_t)(r->attack_roll + 2);
    uint8_t ac = cok_field_u8(L, c->record, COK_FIELD_AC), behind = cok_field_u8(L, c->record, COK_FIELD_AC_BEHIND);
    cok_field_set8(L, c->record, COK_FIELD_AC, (uint8_t)(ac + 2));
    cok_field_set8(L, c->record, COK_FIELD_AC_BEHIND, (uint8_t)(behind + 2));
    return true;
}

/* 78e4:30c2 (0xa3; runs only when removing): the spent AURAK's adds (0xa5, 0xa6 for 3 minutes with flag 1, 0xd5) and removals
 * (0x97, 0xa0, 0xa1 and 0xa2, NULL nodes). */
static bool aurak_spent(cok_adventure *game, cok_character *c, bool removing)
{
    if (!removing) return true;
    if (!aurak_add(game, c, 0xa5, 0, false) || !aurak_add(game, c, 0xa6, 3, true) ||
        !aurak_add(game, c, 0xd5, 0, false))
        return false;
    return aurak_remove(game, c, NULL, 0x97) && aurak_remove(game, c, NULL, 0xa0) &&
           aurak_remove(game, c, NULL, 0xa1) && aurak_remove(game, c, NULL, 0xa2);
}

/* The tests' entry to claws_blade (dark_queen.h): the form given, and the text out. */
bool cok_dark_queen_claws_for_test(cok_adventure *game, cok_character *c, unsigned form, char text[41])
{
    return claws_blade(game, c, form, text);
}

/* part 39c: the AURAK's blast (0xa6) and zap (0xa7). The statics are blast_ named (sibling sub-parts). */

/* The combatant of index n (the combat's table, DS:b2f8 + 4 * n). A NULL entry is skipped by both routines (they test the
 * pointer before the record is read). */
static cok_character *blast_combatant(cok_adventure *game, uint8_t n)
{
    return n <= COK_COMBATANTS ? game->combat.combatant[n].character : NULL;
}

/* 78e4:317f (0xa6, the AURAK's blast; no event list holds it: it runs on a flag-1 removal of its node (148f:017d), and a
 * flag-0 node (0xa0's) never runs it). The holder's area (5d71:07d7, range 1, any direction, its size) is listed first; the
 * holder is killed with status 8 and "explodes!" (cok_combat_kill, event 0x0d) and the listed records from the second on are
 * copied into an 8-word frame after it, so the count is read after the kill. More than 9 listed is undefined: the frame is
 * full at 8 and the ninth word is 177e:1734's node pointer (stopped, cited; the original's flag overwrite starts later: see the
 * commit). Each copied record that is a combatant and active (+0x18b) takes 16d8 (held: the 0xbf strong blast, 177e:1734) or
 * 3d6 (kind 0, no save first, 148f:2214), then a save of type 4 (148f:1886, bonus 0): a made save stops there; a record
 * holding 0x98, 0xa0 or 0xa6 (the AURAKs, the blast) is immune; else "is stunned" (row 10, waited) and 0x35 (stunned,
 * 0 minutes, value 0xff, flag 0) unless it holds 0x35 already. The pending lists run last (849a:000c, "dqk 78e4:3436").
 * Outside a battle the list reads the battle's freed tables: a stop, cited. */
static bool blast_explode(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_combat *combat = &game->combat;
    cok_rolls *r = &game->effects.rolls;
    enum { BLAST_FRAME = 8, BLAST_STRONG = 0xbf, BLAST_STUNNED = 0x35 };
    bool held = cok_character_find_effect(c, BLAST_STRONG) != NULL; /* 177e:1734 before anything else (no draws) */
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the AURAK's blast outside a battle (the battle's list)",
                                     "dqk 78e4:317f outside combat (5d71:07d7)");
    if (!cok_combat_list(combat, rules, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 1, 0xff,
                         cok_combat_size(combat, c->record))) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list of combatants around the AURAK (dqk 78e4:317f, 5d71:07d7) "
                                                    "reads past its tables");
        return false;
    }
    if (!cok_combat_kill(game, c, 8, "explodes!")) return false;
    /* The count is read after the kill (its event 0x0d may list again: the original reads DS:c2dd at 31f9, after 00d4). */
    unsigned count = combat->listed_count;
    if (count > BLAST_FRAME + 1) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "dqk 78e4:3203 copies more than 8 listed records into its frame (the "
                                                    "ninth word is 177e:1734's node pointer)");
        return false;
    }
    uint8_t frame[BLAST_FRAME];
    for (unsigned k = 2; k <= count; ++k) frame[k - 2] = combat->listed[k].index;
    for (unsigned k = 1; k < count; ++k) {
        cok_character *t = blast_combatant(game, frame[k - 1]);
        if (t == NULL || cok_field_u8(L, t->record, COK_FIELD_ACTIVE) == 0) continue;
        uint8_t dice = held ? cok_dice_count(&game->vm.seed, 16, 8, &r->dice)
                            : cok_dice_count(&game->vm.seed, 3, 6, &r->dice);
        if (!queen_cast_damage(game, t, dice, 0, false)) return false;
        bool made;
        if (!queen_save(game, t, 4, 0, &made)) return false;
        if (made) continue;
        if (cok_character_find_effect(t, 0x98) != NULL || cok_character_find_effect(t, 0xa0) != NULL ||
            cok_character_find_effect(t, 0xa6) != NULL)
            continue;
        if (!cok_arena_say(game, t, "is stunned", 10, true)) return false;
        if (cok_character_find_effect(t, BLAST_STUNNED) == NULL &&
            !queen_add_raw(game, t, BLAST_STUNNED, 0, 0xff, false))
            return false;
    }
    return cok_combat_pending_lists(game, "dqk 78e4:3436");
}

/* 78e4:3441 (0xa7, the AURAK's zap; ev 0x0f, the start of the holder's turn, no flag test). The area round the holder
 * (5d71:07d7, range 1, any direction, its size) is listed; the victim is the first listed record from the second on (nearest
 * first) that is on the other side from the holder (the words +0x66). With no victim nothing happens and the turn goes on.
 * Else "gets zapped!" (row 10, waited), 8d8 (held: 0xbf) or 2d6 (kind 0, no save) on the victim, and the holder's turn ends
 * (cok_combat_end_turn, 51c2:0c11). A NULL entry is skipped (the original tests the pointer). Outside a battle: a stop. */
static bool blast_zap(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_combat *combat = &game->combat;
    cok_rolls *r = &game->effects.rolls;
    enum { BLAST_STRONG = 0xbf };
    if (game->vm.mode != 5)
        return cok_adventure_not_yet(game, "the AURAK's zap outside a battle (the battle's list)",
                                     "dqk 78e4:3441 outside combat (5d71:07d7)");
    if (!cok_combat_list(combat, rules, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 1, 0xff,
                         cok_combat_size(combat, c->record))) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "the list of combatants around the AURAK (dqk 78e4:3441, 5d71:07d7) "
                                                    "reads past its tables");
        return false;
    }
    unsigned count = combat->listed_count;
    unsigned other = cok_combat_field_word(rules, c->record, COK_FIELD_HOSTILE);
    cok_character *victim = NULL;
    for (unsigned k = 2; victim == NULL && k <= count; ++k) {
        cok_character *t = blast_combatant(game, combat->listed[k].index);
        if (t == NULL) continue;
        if (cok_combat_field_word(rules, t->record, COK_FIELD_HOSTILE) != other) victim = t;
    }
    if (victim == NULL) return true;
    if (!cok_arena_say(game, victim, "gets zapped!", 10, true)) return false;
    bool held = cok_character_find_effect(c, BLAST_STRONG) != NULL;
    uint8_t dice = held ? cok_dice_count(&game->vm.seed, 8, 8, &r->dice)
                        : cok_dice_count(&game->vm.seed, 2, 6, &r->dice);
    if (!queen_cast_damage(game, victim, dice, 0, false)) return false;
    cok_combat_end_turn(c);
    return true;
}

/* part 39e: the cough (0x1e, 7e76:01fb; events 0x0b and 0x0f; no flag test). 177e:0be2 on c (cok_character_stats), its error
 * ends the run as undefined. */
static bool qsquare_recompute(cok_adventure *game, cok_character *c)
{
    char error[300];
    if (cok_character_stats(c, cok_game_rules(game), &game->item_types, error, sizeof error)) return true;
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", error);
    return false;
}

/* 7e76:01fb: with no combat record (outside a battle's block) or outside a battle (mode 5), nothing. "is coughing" (row 10,
 * waited) if the holder may use items; then it may neither use items nor cast; the recompute, and its armour class and the
 * behind armour (+0x18e, +0x18f, bytes) 2 less; the panel when the holder is the selected member (177e:085f). */
static bool qsquare_cough(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat_record *cr = c->combat;
    if (cr == NULL || game->vm.mode != 5) return true;
    if (cr->may_use != 0 && !cok_arena_say(game, c, "is coughing", 10, true)) return false;
    cr->may_use = 0;
    cr->may_cast = 0;
    if (!qsquare_recompute(game, c)) return false;
    cok_field_set8(L, c->record, COK_FIELD_AC, (uint8_t)(cok_field_u8(L, c->record, COK_FIELD_AC) - 2));
    cok_field_set8(L, c->record, COK_FIELD_AC_BEHIND,
                   (uint8_t)(cok_field_u8(L, c->record, COK_FIELD_AC_BEHIND) - 2));
    if (selected_member(game) == c) return cok_arena_panel(game, c);
    return true;
}

/* part 39g: the KAPAK's acid pools (0x9c, 78e4:2d38) and the lost weapon (0x99, 78e4:2949, the disarm). Neither tests its
 * removing flag. Their stops are cited by the rows. */

/* 78e4:2d38 (0x9c, the KAPAK's acid; ev 0x0d, a death): a holder at 0 hit points (+0x198) or inactive (+0x18b) lays acid pools
 * round its square. For dx from -1 to 1 (outer), dy from -1 to 1, each cell draws 1d2 (1df9:044d, always, the centre too) and
 * takes a pool where the draw is 1 or the cell is the centre, on the map (x 0-49, y 0-24), on open ground (the map byte's
 * terrain costs 1). Then "dissolves into acid!" on row 10, not waited. The pools are queen_cloud.c's queen_acid_pool. */
static bool acid_pools(cok_adventure *game, cok_character *c)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    cok_combat *combat = &game->combat;
    if (cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) != 0 && cok_field_u8(L, c->record, COK_FIELD_ACTIVE) != 0)
        return true;
    int x = cok_combat_x(combat, c->record), y = cok_combat_y(combat, c->record);
    for (int dx = -1; dx <= 1; ++dx)
        for (int dy = -1; dy <= 1; ++dy) {
            uint16_t draw = cok_tp_random(&game->vm.seed, 2);
            if (draw != 1 && !(dx == 0 && dy == 0)) continue;
            int nx = x + dx, ny = y + dy;
            if (nx < 0 || nx >= COK_COMBAT_WIDTH || ny < 0 || ny >= COK_COMBAT_HEIGHT) continue;
            uint8_t tile = combat->cells[ny][nx];
            if (tile >= cok_data_count(rules->data, COK_DATA_TERRAIN, 0)) {
                cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", "terrain past the table is read (78e4:2d38's 6197 table)");
                return false;
            }
            if (cok_combat_terrain(rules, tile).cost != 1) continue;
            if (!queen_acid_pool(game, c, nx, ny)) return false;
        }
    return cok_arena_say(game, c, "dissolves into acid!", 10, false);
}

/* 78e4:2949 (0x99, the disarm; ev 0x0d, a death): the struck item (07d4, the selected member k, the killer) is looked up and one
 * d20 drawn (always). The killer's dexterity (+0x7f) less 3 (signed) above the roll returns; a spell being cast returns; no
 * item returns; a cursed item (+0x34) returns; a pending list running (DS:b257, DS:c6f2, DS:c6f3: the throes' flags) returns.
 * The distance from the killer to the holder (51c2:0b26) must be exactly 1, else returns. "loses his weapon" (row 10, waited),
 * then a spiritual hammer (type 6, named 0x79) returns; else draconian_lose (78e4:4050's, which 0xbb shares). The weapon goes to
 * the lost weapons, which the treasure gives back at its start (75cc:1297, dark_queen.c's
 * spoils_weapons_back, part 51a). */
static bool acid_disarm(cok_adventure *game, cok_character *c)
{
    enum { ACID_ITEM_TYPE = 0x28, ACID_ITEM_NAME = 0x2b, ACID_ITEM_FLAG = 0x34 };
    cok_rolls *r = &game->effects.rolls;
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    cok_character *k;
    const uint8_t *m;
    if (!struck_item(game, 0x2949, &k, &m)) return false;
    uint8_t roll = cok_dice(&game->vm.seed, 1, 20);
    if ((int)roll < (int)cok_field_u8_at(L, k->record, COK_FIELD_SCORE, COK_SCORE_DEXTERITY) - 3) return true;
    if (r->spell != 0) return true;
    if (m == NULL) return true;
    if (m[ACID_ITEM_FLAG] != 0) return true;
    for (unsigned j = 0; j < 3; ++j)
        if (combat->throes_running[j]) return true;
    char why[200] = "";
    uint8_t d = 0;
    if (!game->effects.distance(&game->effects, k->record, c->record, &d, why, sizeof why, game)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", why);
        return false;
    }
    if (d != 1) return true;
    if (!cok_arena_say(game, k, "loses his weapon", 10, true)) return false;
    if (m[ACID_ITEM_TYPE] == 6 && m[ACID_ITEM_NAME] == 0x79) return true;
    return draconian_lose(game, k, m);
}

bool cok_dark_queen_effect(cok_adventure *game, uint8_t kind, bool removing, cok_effect *effect,
                           cok_character *c)
{
    cok_effects *fx = &game->effects;
    const cok_rules_effect *h = &cok_game_rules(game)->effects.handlers[fx->running];
    cok_rolls *r = &fx->rolls;
    const cok_character_layout *L = cok_game_rules(game)->character;
    (void)removing;
    switch (kind) {
    /* effects-2: damage and rolls */
    case COK_FX_QUEEN_TYPE_CANCEL:
        /* 78e4:0184 -> 00f7(4): the damage of the entry's type (DS:bebd & the value) cancelled; 148c (0x62) is 00f7(2)
         * inline. */
        if ((r->damage_type & h->value) != 0) cancel(game, 0);
        return true;
    case COK_FX_QUEEN_RESIST: {
        /* 78e4:01f4 (0x0a, value 2, cold) and 0313 (0x14, value 1, fire): the damage of the type
         * halved as a signed word (idiv), and the save 3 better. */
        if ((r->damage_type & h->value) != 0) {
            set_damage(game, (int16_t)(r->amount16 / 2));
            r->save_roll = (uint8_t)(r->save_roll + 3);
        }
        return true;
    }
    case COK_FX_QUEEN_BARKSKIN:
        /* 78e4:021d (0x0d): the save 1 better unless the damage is magic (type 8); the attack roll
         * 1 worse, always. */
        if ((r->damage_type & 8) == 0) r->save_roll = (uint8_t)(r->save_roll + 1);
        r->attack_roll = (uint8_t)(r->attack_roll - 1);
        return true;
    case COK_FX_QUEEN_SHIELD:
        /* 78e4:02b9 (0x11): the holder's AC raised to at least 0x39 (+0x18e, unsigned), the save 1
         * better, and Magic Missile's (spell 0x0f) damage word zeroed (the pending effect kept). */
        if (cok_field_u8(L, c->record, COK_FIELD_AC) < 0x39) cok_field_set8(L, c->record, COK_FIELD_AC, 0x39);
        r->save_roll = (uint8_t)(r->save_roll + 1);
        if (r->spell == 0x0f) set_damage(game, 0);
        return true;
    case COK_FX_QUEEN_QUARTER_LESS:
        /* 78e4:0654 (0x1d): the damage a quarter less (the quarter as a signed word: idiv). */
        set_damage(game, (int16_t)(r->amount16 - r->amount16 / 4));
        return true;
    case COK_FX_QUEEN_GLOBE:
        /* 78e4:073b (0x28): a spell of level below 8 (the byte, unsigned) cancelled, if one is cast. */
        if (r->spell != 0 && spell_level(game) < 8) cancel(game, 0);
        return true;
    case COK_FX_QUEEN_GLOBE_MAGIC:
        /* 78e4:0b11 (0x39): a spell of level 4 or below (the byte, zero-extended and compared as
         * a signed word: 0 to 4) with the magic bit (type 8) cancelled. */
        if (r->spell > 0 && spell_level(game) <= 4 && (r->damage_type & 8) != 0) cancel(game, 0);
        return true;
    case COK_FX_QUEEN_RESISTANT: {
        /* 78e4:0a22 (0x32, value 2: the damage of cold is saved; fire, the other, doubled when not
         * saved) and 0a7e (0x36, value 1: the mirror). A saved type adds 2 to the save roll (a higher
         * roll saves), and its damage is zeroed when the save was made, else halved. */
        unsigned other = 3 - (unsigned)h->value;
        if ((r->damage_type & h->value) != 0) {
            r->save_roll = (uint8_t)(r->save_roll + 2);
            if (r->save_made != 0) set_damage(game, 0);
            else set_damage(game, (int16_t)(r->amount16 / 2));
        } else if ((r->damage_type & other) != 0 && r->save_made == 0) {
            set_damage(game, (int16_t)(r->amount16 * 2));
        }
        return true;
    }
    /* effects-3: images, haste, slow, prayer, missiles, 0x38 */
    case COK_FX_QUEEN_IMAGES:
        return images(game, c, effect);
    case COK_FX_QUEEN_HASTE:
        return haste(game, c, effect);
    case COK_FX_QUEEN_SLOW:
        slow(game, c);
        return true;
    case COK_FX_QUEEN_PRAYER:
        return prayer(game, c, effect);
    case COK_FX_QUEEN_MISSILES:
        return missiles(game, c);
    case COK_FX_QUEEN_ADD_INVISIBLE:
        return add_invisible(game, c, removing);
    /* effects-4: the 7e76 four */
    case COK_FX_QUEEN_CHARM:
        return charm(game, removing, effect, c);
    case COK_FX_QUEEN_SILENCE:
        return silence(game, c);
    case COK_FX_QUEEN_CONFUSED:
        return confused(game, c);
    case COK_FX_QUEEN_TERROR:
        return terror(game, c, removing);
    /* effects-5: timers */
    case COK_FX_QUEEN_POISON:
        return poison(game, c, effect);
    case COK_FX_QUEEN_DISEASE:
        return disease(game, c, effect);
    case COK_FX_QUEEN_DRAIN:
        return drain(game, c, effect);
    case COK_FX_QUEEN_WASTING:
        return wasting(game, c, effect);
    /* part 32 (band c): feeblemind 0x44, berserk 0x4d */
    case COK_FX_QUEEN_FEEBLEMIND:
        return feeblemind(game, c, removing);
    case COK_FX_QUEEN_BERSERK:
        return berserk(game, c, removing);
    /* c5: the spiritual hammer (78e4:0397) */
    case COK_FX_QUEEN_HAMMER:
        return hammer(game, c, removing);
    /* part 33 (band d): fire absorb 0x77, slow poison 0x16 */
    case COK_FX_QUEEN_FIRE_ABSORB:
        return fire_absorb(game, c, effect);
    case COK_FX_QUEEN_SLOW_POISON:
        return slow_poison(game, c);
    /* part 35a: the undead against spells and saves (0x8d, 0x8f, 0x7e; 0x62, 0x8a, 0x8e and 0x9e are rows of shared
     * kinds). None tests its removing flag ([bp+0xe]), so none is applied_only. */
    case COK_FX_QUEEN_UNDEAD_MIND:
        /* 78e4:24c8 (0x8d; ev 9): 00a1(0x0b), then 00a1(0x35): a charm or a sleep being added is cancelled. */
        cancel(game, 0x0b);
        cancel(game, 0x35);
        return true;
    case COK_FX_QUEEN_UNDEAD_POISON:
        /* 78e4:24ea (0x8f; ev 9, 0x0c): 00a1(0x37), 00a1(0x34), then while the save's type word (DS:c2eb, written by
         * 148f:1886 before event 0x0c and stale at any other event) is 0, the save roll (DS:b2e7) is 0x64. */
        cancel(game, 0x37);
        cancel(game, 0x34);
        if (r->save_type == 0) r->save_roll = 0x64;
        return true;
    case COK_FX_QUEEN_SAVE_20:
        /* 78e4:2117 (0x7e; ev 0x0c): damage with bit 0x10 of its type (DS:bebd, the byte) makes the save roll 0x14. */
        if ((r->damage_type & 0x10) != 0) r->save_roll = 0x14;
        return true;
    /* part 35b (the undead's hits): 0x65 0x66, 0x84 0x9b, 0x58, 0xaa */
    case COK_FX_QUEEN_LEVEL_DRAIN:
        return drain_hit(game, c, h->value, h->value == 1 ? "dqk 7e76:093b (effect 0x65)" : "dqk 7e76:0960 (effect 0x66)");
    case COK_FX_QUEEN_PARALYZE:
        return paralyze(game, c, "dqk 78e4:213a");
    case COK_FX_QUEEN_TOUCH_PARALYZE:
        return touch_paralyze(game, c);
    case COK_FX_QUEEN_MUMMY_ROT:
        return mummy_rot(game, c);
    /* part 35c: hits on the undead */
    case COK_FX_QUEEN_TYPE7_HALF:
        return type7_half(game);
    case COK_FX_QUEEN_NEEDS_BONUS:
        return needs_bonus(game, h->value);
    case COK_FX_QUEEN_FIRE_DICE:
        fire_dice(game);
        return true;
    case COK_FX_QUEEN_BONUS_HALF:
        return bonus_half(game);
    /* part 35d: the GHAST's stench 0x89 and its 0x94, the MUMMY's fear 0xab, the VAMPIREs' gaze 0x7c */
    case COK_FX_QUEEN_STENCH:
        return stench(game, c);
    case COK_FX_QUEEN_NAUSEATED:
        nauseated(game);
        return true;
    case COK_FX_QUEEN_MUMMY_FEAR:
        return mummy_fear(game, c);
    case COK_FX_QUEEN_GAZE:
        return gaze(game, c);
    /* part 36c: the mages' fire touch 0x79 and 0x6c, the mind guard 0x7b, the BAKALI's cold 0xc0 */
    case COK_FX_QUEEN_FIRE_TOUCH:
        return mage_fire_touch(game, c);
    case COK_FX_QUEEN_MIND_GUARD:
        /* 78e4:20dd (0x7b; ev 9): 00a1(0x0b), 00a1(0x23), 00a1(0x34), 00a1(0x44), 00a1(0x6f): an effect being added is cancelled. */
        cancel(game, 0x0b);
        cancel(game, 0x23);
        cancel(game, 0x34);
        cancel(game, 0x44);
        cancel(game, 0x6f);
        return true;
    case COK_FX_QUEEN_COLD_WEAK:
        /* 78e4:4207 (0xc0; ev 6): with bit 2 of the damage type (DS:bebd, cold) the damage word grows by a fifth of itself (the
         * fifth a signed word: idiv, so -7 is -8). */
        if ((r->damage_type & 2) != 0) set_damage(game, (int16_t)(r->amount16 + (int16_t)r->amount16 / 5));
        return true;
    /* part 36d: the draconians' living powers 0xbb (the grip) and 0xc7 (the venom) */
    case COK_FX_QUEEN_BAAZ_GRIP:
        return draconian_grip(game, c);
    case COK_FX_QUEEN_KAPAK_VENOM:
        return draconian_venom(game, c);
    /* part 36a: the dragons' cone breath, 0x53 0x54 0x55 0x60 0xb4 0xca (7e76:12a1) */
    case COK_FX_QUEEN_BREATH_CONE:
        return breath_cone_run(game, effect, c);
    /* part 36b: the dragons' breath (7e76:0ebf, 10ab) */
    case COK_FX_QUEEN_BREATH_WIDE:
        return breath_wide_run(game, c, effect);
    case COK_FX_QUEEN_BREATH_BOLT:
        return breath_bolt_run(game, c, effect);
    /* part 36f: the AURAKs' breath and energy bolt (0x97, a flag-1 removal only; no flag test) */
    case COK_FX_QUEEN_AURAK:
        return aurak_run(game, c, effect);
    /* part 37a: the IRON GOLEM 0x4f, the FIRE MINION's cold 0x86, fire 0x87, the fire shield 0x70 and the burst 0x85 */
    case COK_FX_QUEEN_GOLEM:
        return golem_iron(game, c);
    case COK_FX_QUEEN_COLD_DOUBLE:
        golem_cold_double(game);
        return true;
    case COK_FX_QUEEN_FIRE_FED:
        return golem_fire_fed(game, c);
    case COK_FX_QUEEN_FIRE_SHIELD:
        return golem_fire_shield(game, c, removing);
    case COK_FX_QUEEN_MINION_BURST:
        return golem_minion_burst(game, c);
    /* part 37b: the spiders' poison (0x40, 0x56: 7e76:05b9, the value the bonus) and the UMBER HULK's gaze (0x46) */
    case COK_FX_QUEEN_POISON_BITE:
        return spider_poison(game, c, (int8_t)h->value);
    case COK_FX_QUEEN_HULK_GAZE:
        return spider_gaze(game, c);
    /* part 37c: the SHAMBLING MOUND's and the GIANT SQUID's engulf, the mound's damage, the smother, held fast and the
     * squeeze (0xad, 0xae, 0xaf, 0xb0, 0xd0, 0xb1, 0xb2, 0xb3) */
    case COK_FX_QUEEN_MOUND_SHOCK:
        return engulf_shock(game, c);
    case COK_FX_QUEEN_MOUND_SAVE:
        return engulf_save(game, c);
    case COK_FX_QUEEN_HALF:
        return engulf_half(game);
    case COK_FX_QUEEN_ENGULF:
        return engulf_run(game, c, h->value != 0);
    case COK_FX_QUEEN_SMOTHER:
        return engulf_smother(game, c, effect);
    case COK_FX_QUEEN_HELD_FAST:
        engulf_held(c);
        return true;
    case COK_FX_QUEEN_SQUEEZE:
        return engulf_squeeze(game, c, removing, effect);
    /* part 37f: the GAS SPORE's burst 0xb6, touch 0xb8, and disease 0xb9 (a flag-1 removal) */
    case COK_FX_QUEEN_SPORE_BURST:
        return spore_burst(game, c);
    case COK_FX_QUEEN_SPORE_TOUCH:
        return spore_touch(game, c);
    case COK_FX_QUEEN_SPORE_DISEASE:
        return spore_disease(game, c, removing);
    /* part 37d: the FIRESHADOW's immolation 0xa1 (78e4:2f61) and its ray 0xc6 (78e4:45e2) */
    case COK_FX_QUEEN_IMMOLATE:
        return shadow_immolate(game, c);
    case COK_FX_QUEEN_SHADOW_RAY:
        return shadow_ray_run(game, effect, c);
    /* part 37e: the FIRESHADOW's skin 0xc5, green touch 0xc9 and green fire 0xc4 */
    case COK_FX_QUEEN_SHADOW_SKIN:
        return greenfire_skin(game, c);
    case COK_FX_QUEEN_GREEN_TOUCH:
        return greenfire_touch(game, c);
    case COK_FX_QUEEN_GREEN_FIRE:
        return greenfire_burn(game, c);
    /* part 37g: the BLACK PUDDING's touch 0xba and skin 0xc1, the DISIR's hide 0xcd and venom 0xce, crippled 0xcf, the hardy save 0x61 */
    case COK_FX_QUEEN_DISSOLVE:
        return pudding_dissolve(game, c);
    case COK_FX_QUEEN_PUDDING_SKIN:
        return pudding_skin(game);
    case COK_FX_QUEEN_DISIR_HIDE:
        pudding_hide(game);
        return true;
    case COK_FX_QUEEN_DISIR_VENOM:
        return pudding_venom(game, c);
    case COK_FX_QUEEN_CRIPPLED:
        return pudding_crippled(game, c, removing);
    case COK_FX_QUEEN_HARDY_SAVE:
        return pudding_hardy(game, c);
    /* part 37h: the EYE OF THE DEEP's ray 0xd1, the GIANT ANEMONE's sting 0xd3 and acid 0xd4, the troll's regeneration 0xb5 */
    case COK_FX_QUEEN_EYE_RAY:
        return sea_eye_ray(game, c);
    case COK_FX_QUEEN_ANEMONE_STING:
        return sea_sting(game, c);
    case COK_FX_QUEEN_ANEMONE_ACID:
        return sea_acid(game);
    case COK_FX_QUEEN_REGENERATE:
        return sea_regenerate(game, c);
    /* part 37i: the BEHOLDER's rays and spells (0x75, 52db:4fd1; event 0x0e) */
    case COK_FX_QUEEN_BEHOLDER:
        return beholder_run(game, c);
    /* part 38b: the worn items 0x3d, 0x59, 0x4a, 0x4e, 0x45 and the spells' guards 0x25, 0x3f, 0x78, 0x20 */
    case COK_FX_QUEEN_FIRE_RESIST:
        return worn_fire(game);
    case COK_FX_QUEEN_DISPLACED:
        return worn_displaced(game, effect);
    case COK_FX_QUEEN_SPEED:
        return worn_speed(game);
    case COK_FX_QUEEN_LUCK:
        return worn_luck(game);
    case COK_FX_QUEEN_ANIMAL_HIDE:
        return worn_animal(game, c);
    case COK_FX_QUEEN_BLINK:
        return worn_blink(game, c);
    case COK_FX_QUEEN_MINOR_GLOBE:
        return worn_globe(game);
    case COK_FX_QUEEN_TERRIFIED:
        return worn_terrified(game);
    case COK_FX_QUEEN_DISPEL_EVIL:
        return worn_dispel(game, c);
    /* part 38a: the power-0 weapons: the Hoopak 0x83, the Mace of Disruption 0x93, the Footman's Dragonlance 0xc8, the
     * Long Sword +3 Dragon Slayer 0xd6 and the vorpal Long Sword 0x73 */
    case COK_FX_QUEEN_HOOPAK:
        return weapons_hoopak(game, c);
    case COK_FX_QUEEN_DISRUPT:
        return weapons_disrupt(game, c);
    case COK_FX_QUEEN_DRAGONLANCE:
        return weapons_lance(game, c);
    case COK_FX_QUEEN_DRAGON_SLAYER:
        return weapons_slayer(game, c);
    case COK_FX_QUEEN_VORPAL:
        return weapons_vorpal(game, c);
    /* part 38d: the mending 0x3e and 0xd7, the rot 0xac, the cures back 0x6e, the water 0x95 */
    case COK_FX_QUEEN_MENDING:
        return timers_mending(game, c, effect);
    case COK_FX_QUEEN_ROT:
        return timers_rot(game, c, effect);
    case COK_FX_QUEEN_CURES_BACK:
        return timers_cures(game, c, removing);
    case COK_FX_QUEEN_UNDERWATER:
        return timers_water(game, c);
    /* part 38c: the GORGON's stone breath (0xcb, 78e4:425b; event 0x0e) */
    case COK_FX_QUEEN_GORGON_BREATH:
        return gorgon_breath(game, effect, c);
    /* part 38e: the stoning and paralysing gazes (0x3a, 0x72; repo tests only) */
    case COK_FX_QUEEN_STONE_GAZE:
        return gazes_stone_gaze(game, c);
    case COK_FX_QUEEN_PARALYSE_GAZE:
        return gazes_paralyse_gaze(game, c);
    /* part 38f: the stone touch 0x41, the stun touch 0x81, stunned 0x82, the shock 0x68, the giant bane 0x4b, plus three 0x91 */
    case COK_FX_QUEEN_STONE_TOUCH:
        return touch_stone(game, c);
    case COK_FX_QUEEN_STUN_TOUCH:
        return touch_stun(game, c);
    case COK_FX_QUEEN_STUNNED:
        return touch_stunned(c);
    case COK_FX_QUEEN_SHOCK_TOUCH:
        return touch_shock(game, c);
    case COK_FX_QUEEN_GIANT_BANE:
        return touch_giant(game, c);
    case COK_FX_QUEEN_BANE_PLUS3:
        return touch_plus3(game, c);
    /* part 38g: the struck defences 0x43, 0x50 and 0x51, 0x52, the second slot's attacks 0x63, the gains 0x71, and 0x7f's node */
    case COK_FX_QUEEN_HALF_TYPE80:
        return guard_type80(game);
    case COK_FX_QUEEN_HALF_BONUS:
        return guard_bonus(game, (int8_t)h->value, h->address);
    case COK_FX_QUEEN_SLAIN_BY_TYPE:
        return guard_slain(game, c);
    case COK_FX_QUEEN_SECOND_ATTACKS:
        guard_attacks(game, c);
        return true;
    case COK_FX_QUEEN_GAINS:
        return removing || guard_gains(game, c);
    case COK_FX_QUEEN_POWER_NODE:
        return guard_power_node(game);
    /* part 38h: the natural attacks by form (0x74, 78e4:1df6; ev 4) */
    case COK_FX_QUEEN_FORM_BLADE: {
        char text[41];
        return claws_blade(game, c, game->combat.swings[1], text); /* DS:b2ef */
    }
    /* part 38i: the side changes (7e76:09e8 and 78e4:227f) */
    case COK_FX_QUEEN_TURNCOAT:
        return sides_turncoat(game, c, effect, removing);
    case COK_FX_QUEEN_BERSERK_SIDE:
        return sides_berserk(game, c, removing);
    /* part 39a: the death throes (queen_lists.c) */
    case COK_FX_QUEEN_THROES:
        return queen_throes_add(game, c, effect);
    /* part 39b: the AURAK's revivals (0x98 and 0xa0, the rising; 0xa2, the rage; 0xa3, the spent) */
    case COK_FX_QUEEN_AURAK_RISES:
        return aurak_rises(game, c, effect);
    case COK_FX_QUEEN_AURAK_RAGE:
        return aurak_rage(game, c);
    case COK_FX_QUEEN_AURAK_SPENT:
        return aurak_spent(game, c, removing);
    /* part 39c: the AURAK's blast 0xa6 (a flag-1 removal only) and zap 0xa7 (the start of the holder's turn) */
    case COK_FX_QUEEN_AURAK_BLAST:
        return !removing || blast_explode(game, c);
    case COK_FX_QUEEN_AURAK_ZAP:
        return blast_zap(game, c);
    /* part 39e: the cough (0x1e, the stinking cloud's save failed; events 0x0b and 0x0f) */
    case COK_FX_QUEEN_COUGH:
        return qsquare_cough(game, c);
    /* part 39g: the KAPAK's acid pools (0x9c) and the disarm (0x99) */
    case COK_FX_QUEEN_ACID_POOLS:
        return acid_pools(game, c);
    case COK_FX_QUEEN_DISARM:
        return acid_disarm(game, c);
    default:
        cok_adventure_fail(game, COK_ECL_UNDEFINED,
                           "effect kind %u (dqk %04x) has no Dark Queen routine", kind, h->address);
        return false;
    }
}
