#ifndef COK_EFFECT_H
#define COK_EFFECT_H

#include "ecl.h"
#include "party.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Spell effects, from overlays 60f4 (the rolls and the dispatch), 3f44
 * (the handlers) and 57e4 (their timers). A character's effects are a list
 * of cok_effect (party.h). Rolls and other events run the handlers of the
 * effects their target holds (60f4:057c), which change the roll in
 * progress through the working bytes in cok_rolls; removing an effect runs
 * its handler with flag 1 if the effect asks for it (60f4:01e9).
 *
 * Every handler is ported; those that act on the battle, deal damage,
 * kill, heal, speak or cast work through the hooks below. A call fails,
 * with the handler's address in the error, where the original
 * mishandles it, such as an effect with no handler (the original calls
 * 0000:0000), or a handler that writes the combat record of one with
 * none or reads the map combat has freed. */

/* The working bytes of the rolls in the original's data segment, which the
 * handlers read and change. They keep their values between calls, as in
 * the original. */
typedef struct {
    uint8_t save_roll;    /* DS:6b2e: the saving throw, d20 plus bonuses. */
    uint8_t pending;      /* DS:6b2f: the effect a spell is about to add. */
    uint8_t amount;       /* DS:6b30: damage being dealt. */
    uint8_t damage_type;  /* DS:6b31: 1 fire, 2 cold, 4 electricity, 8 magic, 0x10 acid. */
    uint8_t rate;         /* DS:6b32: movement or attacks this round. */
    uint8_t spell;        /* DS:6b33: the spell being cast. */
    uint8_t dice;         /* DS:6b34: dice of the damage. */
    uint8_t untargetable; /* DS:6b37: set when the target cannot be attacked. */
    uint8_t curing;       /* DS:6b38: set while cures remove effects, so that recurring
                           * ones are not added again. */
    uint8_t attack_roll;  /* DS:6b3b: the attack roll, d20 (20 as 100) plus bonuses. */
    uint8_t morale;       /* DS:6b3e. */
    uint8_t save_type;    /* DS:6b43: the saving throw's type. */
    uint8_t save_made;    /* DS:6b44. */
    uint8_t saved;        /* DS:5885: set when the game is saved in camp (4b6d:22de)
                           * until the camp menu returns. */
    uint8_t round;        /* DS:714b: the combat round, 0 outside combat. */
    uint8_t movement;     /* dkk DS:be6f: the movement a round, which 0x27 doubles (65cd:1241
                           * sets it again after the events). */
    uint8_t item;         /* DS:711d: set while an item's spell is used (546c:24d7), which
                           * casts it at level 6 (6346:29fe); cleared at startup and by
                           * the next use. */
    uint8_t images;       /* DS:6b39: the spell being cast takes no mirror image, read
                           * (3f44:0a57) whenever a spell (DS:6b33) is cast, in camp
                           * too. */
    uint8_t hits[2];      /* DS:6b3c, 6b3d: the attack's hits with its two slots. */
    uint8_t *target;      /* DS:6b3f: the record a handler takes as the attacker's target. */
    /* Dark Queen's damage (DS:ae55, 52db:01dd): the amount as a signed word, which the strike deals
     * and reports. Its byte (amount) is the low byte, which the shared handlers still read. The
     * other readers of DS:ae55: 148f:2214 (queen_cast_damage), Dark Queen's own effect routines
     * (queen_effect.c: 78e4:01f4, 0313, 0654, 0a22, 0a7e, and part 35c's 0e98, 0d35, 35ca, 35e8, through
     * set_damage), and 0d99, 0eeb and 11d1, the later effect parts'. */
    int16_t amount16;
    /* Dark Queen's critical (DS:c6b9, 148f:1771): a natural 17-20 that hits, read by 148f:16e0
     * (an effect's handler, part 27). */
    bool critical;
} cok_rolls;

enum {
    COK_EFFECT_TIMED = 0x48, /* DS:46b4. */
};

typedef struct cok_effects cok_effects;

struct cok_effects {
    /* The game: its mode (DS:4b49), selected character (DS:6096), moons
     * (0x4bf8 on), party size (0x7f3e) and Random seed. */
    const cok_rules *rules; /* The game's (cok_game_rules). */
    /* The original's bugs that the port mends, kept as they are: the checks
     * against the original set it (adventure.h's cok_original_bugs). See
     * docs/fixes.md. */
    bool original_bugs;
    cok_ecl *vm;
    cok_party *party; /* DS:609a. */
    const cok_item_types *types;
    cok_rolls rolls;
    /* dkk DS:c463: an effect aged someone in this battle (504d:0d88),
     * which the aging after it (3e05:0264) asks for and clears, as the
     * years' carry does (5b7d:042e); nothing sets it in a game whose
     * haste does not (cok_train_aging). */
    bool aging;
    /* DS:46b4: by party position, whether a member had an effect with time
     * left when they were last counted down. */
    uint8_t timed[COK_EFFECT_TIMED];
    /* Effects removed during a call, each with how many effects had been
     * made when it was (cok_effects_made). They are freed when it returns,
     * so that a handler that removes one the caller still holds is
     * caught. */
    struct cok_removed {
        cok_effect *effect;
        uint32_t made;
    } *removed;
    size_t removed_count, removed_capacity;
    bool failed;
    char error[300]; /* Why the last call failed. */
    /* Say text about character c (6346:1883, on row 10), with a pause
     * and the text cleared after if wait. The handlers that print fail
     * without it. */
    void (*say)(cok_effects *fx, cok_character *c, const char *text, bool wait, void *context);
    /* Set while a battle runs (3995:0172 to 3995:004b): effects that end
     * are then logged as "effect", and the handlers that act on the map
     * may. */
    bool in_battle;
    /* Set while an item is readied or unreadied by a caller that then
     * recomputes the stats (6346:0d20): the items menu (546c:1ea7's
     * callers there) and DESTROY ITEMS (2fd3:35a3); not ROB (3775:1da9). */
    bool stats_follow;
    /* The event whose handlers run, 0 while an effect is removed or a
     * handler is run directly. */
    uint8_t event;
    /* While an event's handlers run, the caller's pointer to the record
     * they run for (60f4:057c's argument), which 0x47 changes. */
    cok_character **target;
    /* The id whose handler was last called: the poisons' handlers (3f44:1c21
     * and the like) are told apart by it, not by the effect they are given,
     * which Poison (5b04:418e) never sets. */
    uint8_t running;
    /* Log text of kind (see cok_adventure_hooks.log); NULL logs nothing. */
    void (*log)(cok_effects *fx, const char *kind, const char *text, void *context);
    /* Whether target is within radius of holder on the combat map, for an
     * effect the party shares in combat (60f4:0352, 6b30:08d8). Returns
     * false with error set where that cannot be worked out; NULL fails. */
    bool (*in_range)(cok_effects *fx, cok_character *holder, cok_character *target,
                     uint8_t radius, bool *in, char *error, size_t error_size, void *context);
    /* The combatants listed within radius of c on the combat map
     * (6b30:08d8, the list kept as it leaves it), from listed[1] to
     * listed[*count]. Returns false with error set where the list cannot
     * be made; NULL fails. */
    bool (*around)(cok_effects *fx, cok_character *c, uint8_t radius, cok_character **listed,
                   uint8_t *count, char *error, size_t error_size, void *context);
    /* The combatants listed now (DS:6a30, count DS:6a32), as a listing and
     * what ran since (6346:2888 puts the entries back, not the count) left
     * them, without listing again. NULL fails. */
    bool (*listed)(cok_effects *fx, cok_character **listed, uint8_t *count, char *error,
                   size_t error_size, void *context);
    /* The distance in squares from origin to target on the combat map
     * (6346:2888). Returns false with error set where it cannot be worked
     * out; NULL fails. */
    bool (*distance)(cok_effects *fx, const uint8_t *origin, const uint8_t *target,
                     uint8_t *distance, char *error, size_t error_size, void *context);
    /* How many removals of effects whose handlers run (60f4:01e9) are
     * nested. */
    unsigned removing;
    /* Say text about c with a flash of kind on it (6346:228c), which in
     * combat draws, and outside combat says it as say does; then, if
     * clear, clear the text (6346:196a), as 60f4:20f7 does. Returns false,
     * which ends the call, where it cannot be drawn; it may then set
     * fx->failed and fx->error to say why. NULL says it with say. */
    bool (*flash)(cok_effects *fx, cok_character *c, uint8_t kind, const char *text, bool clear,
                  void *context);
    /* Draw the side panel for c (6346:0af6), which draws it only while
     * DS:71ac is set. Returns false, as flash does, where it cannot be
     * drawn. NULL draws nothing. */
    bool (*panel)(cok_effects *fx, cok_character *c, void *context);
    /* The battle's side of the handlers ported with the attacks (see
     * attack.h). Each returns false, as flash does, where it cannot be
     * carried out; NULL fails. A hook may call this module's public
     * functions again, which then neither reset fx->failed nor free the
     * effects removed until the outermost call returns. */
    /* 6346:268a: count the records on each side that can act. */
    bool (*count_sides)(cok_effects *fx, void *context);
    /* 60f4:1db7: amount of damage to c, with a save of save_kind made if
     * saved (cok_cast_damage). */
    bool (*damage)(cok_effects *fx, cok_character *c, uint8_t amount, uint8_t save_kind,
                   bool saved, void *context);
    /* 60f4:00eb: c is killed with text and status (cok_combat_kill). */
    bool (*kill)(cok_effects *fx, cok_character *c, uint8_t status, const char *text,
                 void *context);
    /* 60f4:22b7: c is put back on the map with hp hit points and text
     * (cok_combat_revive), *placed if it fits. */
    bool (*revive)(cok_effects *fx, cok_character *c, uint8_t hp, const char *text, bool *placed,
                   void *context);
    /* The dead that explode (DS:6b45 on, count DS:6b95): with c, c is
     * listed as effect 0x44 lists it (3f44:1f97: the count one more, a
     * byte, at least 1; past 20, it stays 20 and c is not listed); with c
     * NULL, *now says whether they explode now (DS:6b96). */
    bool (*exploding)(cok_effects *fx, cok_character *c, bool *now, void *context);
    /* Effect 0x43 (3f44:1dc5): killer loses item (1 + its index): it is
     * unreadied (546c:1ea7), kept with killer as its owner in the weapons
     * lost in combat (DS:609e), and removed (6346:1697); killer's weapon
     * slot (+0x147) is cleared and its panel drawn (6346:0af6). */
    bool (*lose_weapon)(cok_effects *fx, cok_character *killer, size_t item, void *context);
    /* 6b30:08d8 around c, with any range and direction: the record of the
     * second combatant listed (DS:6a36), stale when fewer are, NULL for
     * none. */
    bool (*second)(cok_effects *fx, cok_character *c, uint8_t **record, void *context);
    /* 0x47's turning (3f44:23a4) in combat: c "reflects the spell"
     * (6346:1883, row 10, no wait), the spell's cell becomes the
     * selected character's, which takes c's place in the spell's targets
     * (DS:6feb), and the spell's missile (icon slot 0x12) flies from c to
     * the first target; *caster is the selected character. */
    bool (*reflect)(cok_effects *fx, cok_character *c, cok_character **caster, char *error,
                    size_t error_size, void *context);
    /* 60f4:2375: the dead that explode go off (cok_combat_explode). */
    bool (*explode)(cok_effects *fx, void *context);
    /* Effect 0x4c's gating (3f44:272a, cok_combat_gate): those waiting
     * (status 9) are put on the map around c's enemies. */
    bool (*gate)(cok_effects *fx, cok_character *c, void *context);
    /* The clouds and pools of the combat map (cloud.h) for c holding
     * effect (NULL for 0x46): 0x28's cloud clears (3f44:0ff7,
     * cok_cloud_clear), 0x46 makes a pool (2037, cok_cloud_acid), 0x50's
     * pool drains (2cad, cok_cloud_drain). */
    bool (*clouds)(cok_effects *fx, uint8_t id, cok_effect *effect, cok_character *c,
                   void *context);
    /* A monster's breath or attack on event 0x0e (5b04:4ab8, 4dc2, 4eea,
     * 50cf, 5227, 546e; cok_cast_breath) for c holding effect. */
    bool (*breathe)(cok_effects *fx, cok_effect *effect, cok_character *c, void *context);
    /* Effect 0x4a's casting (3f44:26a5): the handler of spell 0x29, Dispel
     * Magic (5b04:320f, through DS:6ede), as if the selected character
     * cast it, on the targets, spell and cell the last cast left
     * (cok_cast_dispel). */
    bool (*dispel)(cok_effects *fx, void *context);
    /* Draw the party list again (6346:07ba), as the timers 0x0f, 0x2c and
     * 0x3e do outside combat. NULL draws nothing. */
    void (*party_list)(cok_effects *fx, void *context);
    /* Death Knights' level drain (dkk 504d:14c7, cok_train_drain): c
     * loses levels. NULL fails. */
    bool (*drain)(cok_effects *fx, cok_character *c, uint8_t levels, void *context);
    /* One casting in combat (its combat record's spell) "lost a spell"
     * (row 12), forgets it and its turn ends (dkk 65cd:1a21, 17c4, 2bac,
     * cok_cast_lose_spell), as Death Knights' silence (504d:05bf) does.
     * NULL fails. */
    bool (*lose_spell)(cok_effects *fx, cok_character *c, void *context);
    /* A pause of the speed (dkk 14e4:0b56). NULL pauses not. */
    void (*pause)(cok_effects *fx, void *context);
    /* The debug trace (6d7e:093e, cok_debug_trace), as effect 0x07's
     * handler calls it. NULL shows nothing. */
    void (*trace)(cok_effects *fx, const char *text, uint8_t a, uint8_t b, uint8_t c,
                  void *context);
    /* A game's own handler of kind (spells.h's COK_FX_QUEEN_*: Dark Queen's queen_effect.c), for an
     * effect whose handler table entry is that kind (run with flag removing as call_handler does).
     * Returns false with fx->error set. NULL fails. */
    bool (*own)(cok_effects *fx, uint8_t kind, bool removing, cok_effect *effect, cok_character *c,
                void *context);
    /* Dark Queen's 177e:1900 for the selected character (queen_spell_level, uncapped), the caster
     * level magic resistance (02ed, rules' resist_word) rolls at: *level is set, or the hook
     * fails with fx->error set. NULL uses the effects' own caster level (6346:29fe, caster_level).
     * Read only where resist_word is set. */
    bool (*spell_level)(cok_effects *fx, uint8_t spell, uint8_t *level, void *context);
    void *context;
    /* How deep the public calls are nested, a hook calling back in. */
    unsigned depth;
};

/* Set up fx for the game's VM, party and item types. */
void cok_effects_init(cok_effects *fx, const cok_rules *rules, cok_ecl *vm, cok_party *party,
                      const cok_item_types *types);
void cok_effects_free(cok_effects *fx);

/* Run the handlers of target's effects for event 1-0x18 (60f4:057c), each
 * with flag 0: the event's effect ids in order, each for target's first
 * effect with the id, or for ids 0x15, 0x2d, 0x2e and 0x31 the first
 * record's in the list, a monster's too, that has one when target has
 * none; in combat (mode 5) the first whose holder has target within 6
 * cells (0x31) or 1 (the others) on the map (fx->in_range). Returns
 * false with fx->error set where a hook fails or the original would
 * misbehave. */
bool cok_effects_dispatch(cok_effects *fx, cok_character *target, uint8_t event);

/* cok_effects_dispatch, given the caller's pointer to target, which a
 * handler may change (0x47 turning a spell back on its caster): the
 * handlers after it run for the new one, which the caller then holds. */
bool cok_effects_dispatch_at(cok_effects *fx, cok_character **target, uint8_t event);

/* Remove effect from character, or if it is NULL the first effect with id
 * (60f4:01e9), first running the handler of id with flag 1 if the effect
 * asks for it. Removing id 0x0e then recomputes charisma and 0x0c or 0x26
 * strength from the base scores, items and effects (60f4:1743). The effect
 * is freed. Returns false with fx->error set as cok_effects_dispatch does,
 * or if effect is not in the list, where the original writes to 0000:0005. */
bool cok_effects_remove(cok_effects *fx, cok_character *character, cok_effect *effect,
                        uint8_t id);

/* Run the handler of id for character with flag 0 and effect, which may
 * be NULL (60f4:01a8), as Spiritual Hammer does for 0x17 when cast. Fails
 * as cok_effects_dispatch does. */
bool cok_effects_run(cok_effects *fx, cok_character *character, uint8_t id, cok_effect *effect);

/* An attack on target with bonus (60f4:0ffb): a d20, 20 counting as 100,
 * that is not 1 and, after target's effects for event 0x10, is not negative
 * and beats target's AC (+0x18d, as 60 - AC) with bonus. */
bool cok_effects_attack(cok_effects *fx, cok_character *target, uint8_t bonus, bool *hit);

/* Target's saving throw type with bonus (60f4:113a): a d20 that is 20, or
 * not 1 and, plus its bonus (+0x17c), bonus and the moon's -1 or +1 for a
 * mage of an order (+0x5e), after its effects for event 0x0c, reaches the
 * throw at +0xd0 + type. */
bool cok_effects_save(cok_effects *fx, cok_character *target, uint8_t type, uint8_t bonus,
                      bool *made);

/* Count down the party's effects as count units of the clock pass
 * (57e4:0171): unit 1 is minutes, 2 tens of minutes, 3 hours and so on up
 * to 6, years; unit 0 counts as minutes. Ten minutes at a time, each
 * effect with time left loses them, and one with no more than that left is
 * removed as cok_effects_remove does. In camp (mode 2) nothing is counted
 * unless a member had an effect with time left at the last count. */
bool cok_effects_pass_time(cok_effects *fx, unsigned unit, unsigned count);

/* The caster level of spell for the selected character (6346:29fe): 6
 * for one with no cleric or mage level, knight level below 9 and ranger
 * level below 8; otherwise by the spell's class, the best of the cleric
 * level and the knight level - 8 (classes 0 and 2), the ranger level - 7
 * (1), the best of the mage level, changed by the moon of its order, and
 * the ranger level - 8 (3), or 12 (4); former levels count for a human
 * who may use them. While an item is used (rolls.item), it is 6 unless
 * the class is 4. Fails with none selected, where the original reads
 * through NULL, and for a class past 4, where it returns an uninitialized
 * byte. */
bool cok_effects_caster_level(cok_effects *fx, uint8_t spell, uint8_t *level);

/* Recompute ability stat (0 strength ... 5 charisma) of character from its
 * base score, readied items and effects (60f4:1743, or Dark Queen's 148f:1dfc
 * where the descriptor's ability_routine says so): strength and charisma as
 * removing an effect does, dexterity with items of power 2, 8 and 10, and
 * constitution with the maximum hit points it gives by level and effect 0x3e
 * at 20 and up. Champions' intelligence and wisdom are computed and not
 * stored, as in the original; Dark Queen's are stored. Fails where the
 * original divides by zero (a constitution recomputed with no class level)
 * or an effect's handler fails. */
bool cok_effects_ability(cok_effects *fx, cok_character *character, unsigned stat);

/* Heal character by amount (60f4:21ea; Dark Queen's 148f:25f7): cok_character_heal, and without
 * only_hurt, a holder of the descriptor's heal_guard_id is not healed. *healed is whether it
 * was. Returns false with fx->error set as the other public calls do. */
bool cok_effects_heal(cok_effects *fx, cok_character *character, uint8_t amount, bool only_hurt,
                      bool *healed);

/* How many of each clock unit make the next (DS:3874), 0x4bc6 on. */
extern const uint16_t cok_clock_units[7];

#endif
