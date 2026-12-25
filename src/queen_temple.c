/* The temple's cures of The Dark Queen of Krynn (dqk 7825:0001-0614: the list's ten cures and Stone to
 * Flesh) and Repair (7825:08fa). Each cure's text, effect and draws are the original's; the effects
 * go through cok_effects_* (148f), the spells through queen_spell_dispatch (849a:21b5) or Remove
 * Curse's own routine (7fd8:13ef). The temple takes no money. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "adventure.h"
#include "dark_queen.h"
#include "ecl.h"
#include "effect.h"
#include "field.h"
#include "party.h"
#include "queen.h"
#include "queen_camp.h"
#include "queen_view.h"
#include "round.h"
#include "rules.h"

enum {
    TEMPLE_BLINDNESS = 0x25,         /* Cure Blindness (0045) */
    TEMPLE_DISEASE_CURE = 0x27,      /* Cure Disease (00b8) */
    TEMPLE_CURE_LIGHT = 0x03,        /* the wounds (0193) */
    TEMPLE_CURE_SERIOUS = 0x3a,
    TEMPLE_CURE_CRITICAL = 0x47,
    TEMPLE_HEAL = 0x24,              /* Heal (0193 kind 4) */
    TEMPLE_NEUTRALIZE = 0x43,        /* Neutralize Poison (0394) */
    TEMPLE_RAISE_DEAD = 0x4b,        /* Raise Dead (02c0) */
    TEMPLE_REMOVE_CURSE = 0x2b,      /* Remove Curse (0479) */
    TEMPLE_STONE_TO_FLESH = 0x71,    /* Stone to Flesh (0524) */
    TEMPLE_RESTORATION = 0x66,       /* Restoration (059e) */
    TEMPLE_RESURRECTION = 0x69,      /* Repair's Resurrection */
    TEMPLE_EFFECT_BLIND = 0x21,
    TEMPLE_EFFECT_MIND = 0x44,
    TEMPLE_EFFECT_POISON = 0x37,
    TEMPLE_EFFECT_POISON_DEATH = 0x16,
    TEMPLE_EFFECT_POISON_DAMAGE = 0x0f,
    TEMPLE_EFFECT_CURSE = 0x24,      /* Bestow Curse: Remove Curse does not lift it */
    TEMPLE_ITEM_CURSED = 0x34,       /* the item's cursed byte */
    TEMPLE_STATUS_DEAD = 6,
    TEMPLE_STATUS_GONE = 8,
    TEMPLE_STATUS_STONE = 7,
    TEMPLE_STATUS_DYING = 4,
    TEMPLE_STATUS_ANIMATED = 1,
    TEMPLE_RACE_ELF_BELOW = 2,       /* the races below 2 are the elves: no raise, no Resurrection */
};

/* The seven effects Cure Disease removes, in the original's order (0x22, 0x2b, 0xac, 0xd7, 0xb9, 0x2c, 0x03). */
static const uint8_t temple_diseases[7] = {0x22, 0x2b, 0xac, 0xd7, 0xb9, 0x2c, 0x03};

/* cok_effects_remove with no node (148f:017d): a removal that fails ends the run. */
static bool temple_remove(cok_adventure *game, cok_character *m, uint8_t id)
{
    return cok_effects_remove(&game->effects, m, NULL, id) || cok_adventure_effect_failed(game);
}

/* A removal of each of the listed effects, in order, as the original's CURING block. */
static bool temple_remove_each(cok_adventure *game, cok_character *m, const uint8_t *ids, size_t count)
{
    for (size_t k = 0; k < count; ++k)
        if (!temple_remove(game, m, ids[k])) return false;
    return true;
}

/* An ability's recompute (148f:1dfc) for the stat, or a failed effect. */
static bool temple_ability(cok_adventure *game, cok_character *m, unsigned stat)
{
    return cok_effects_ability(&game->effects, m, stat) || cok_adventure_effect_failed(game);
}

/* Say text about m on the camp's rows (177e:156e, no wait); with wait, the speed's wait and the clear. */
static void temple_say(cok_adventure *game, cok_character *m, const char *text, bool wait)
{
    cok_dark_queen_camp_say(game, m->record, text, wait);
}

/* The question after a text (177e:156e, then 1bdb:0424 with "cast cure anyway? "): the rows 18 to 22 cleared
 * after it. *yes is the answer. False where the keys ran out. */
static bool temple_ask(cok_adventure *game, cok_character *m, const char *text, bool *yes)
{
    temple_say(game, m, text, false);
    int answer = queen_camp_yes_no(game, "cast cure anyway? ", false);
    if (answer < 0) return false;
    queen_camp_clear(game, 1, 0x12, 0x26, 0x16);
    *yes = answer == 1;
    return true;
}

/* Whether m holds the effect id. */
static bool temple_holds(const cok_character *m, uint8_t id)
{
    return cok_character_find_effect(m, id) != NULL;
}

/* Heal (148f:25f7) by amount, or a failed effect. */
static bool temple_heal(cok_adventure *game, cok_character *m, unsigned amount)
{
    bool healed = false;
    return cok_effects_heal(&game->effects, m, (uint8_t)amount, false, &healed) ||
           cok_adventure_effect_failed(game);
}

/* The poison's cure (the Neutralize and Repair block): the hit points at least 1, the three
 * effects removed with the curing flag set, active, status 0 (a word). */
static bool temple_detoxify(cok_adventure *game, cok_character *m)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *c = m->record;
    if (cok_field_u8(L, c, COK_FIELD_HIT_POINTS) == 0) cok_field_set8(L, c, COK_FIELD_HIT_POINTS, 1);
    static const uint8_t ids[3] = {TEMPLE_EFFECT_POISON, TEMPLE_EFFECT_POISON_DEATH, TEMPLE_EFFECT_POISON_DAMAGE};
    game->effects.rolls.curing = true;
    bool ok = temple_remove_each(game, m, ids, 3);
    game->effects.rolls.curing = false;
    if (!ok) return false;
    cok_field_set8(L, c, COK_FIELD_ACTIVE, 1);
    cok_combat_set_field_word(cok_game_rules(game), c, COK_FIELD_STATUS, 0);
    return true;
}

/* The drained levels (7070:1dd9's sum): over the seven classes, the undrained level less the level, where
 * that is above 0. Zero when nothing is drained. */
static unsigned temple_drained(const cok_character_layout *L, const cok_character *m)
{
    unsigned total = 0;
    for (size_t k = 0; k < 7; ++k) {
        unsigned undrained = cok_field_u8_at(L, m->record, COK_FIELD_UNDRAINED_LEVEL, k);
        unsigned level = cok_field_u8_at(L, m->record, COK_FIELD_CLASS_LEVEL, k);
        if (undrained > level) total += undrained - level;
    }
    return total;
}

/* A spell's dispatch on m (the target and the spell set, 849a:21b5 with the camp's mode). */
static bool temple_dispatch(cok_adventure *game, cok_character *m, uint8_t spell)
{
    game->spell_targets[1] = m;
    game->effects.rolls.spell = spell;
    return queen_spell_dispatch(game, spell);
}

/* Stone to Flesh (7825:0524, moved from dark_queen.c unchanged): a member not stoned (status not 7) is
 * asked after "is not stoned." and nothing changes whatever the answer. A stoned member with a readied item
 * of type 0x8c (+0x37, 0x32 set; queen_readied_8c) is told "spell dosn't work!" and stays stoned. Otherwise
 * its status is 0, it is active and has 1 hit point. No money is taken. False where the keys ran out. */
static bool temple_stone_to_flesh(cok_adventure *game, cok_character *m)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *c = m->record;
    if (cok_field_u8(L, c, COK_FIELD_STATUS) != TEMPLE_STATUS_STONE) {
        bool yes = true;
        return temple_ask(game, m, "is not stoned.", &yes);
    }
    if (queen_readied_8c(m)) {
        cok_dark_queen_camp_say(game, NULL, "spell dosn't work!", false);
        return true;
    }
    cok_field_set8(L, c, COK_FIELD_STATUS, 0);
    c[0x65] = 0; /* 7825:0588's movw: the status is a word, +0x64 and +0x65 */
    cok_field_set8(L, c, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, c, COK_FIELD_HIT_POINTS, 1);
    return true;
}

bool queen_temple_cure(cok_adventure *game, cok_character *m, uint8_t id)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    const cok_rules *R = cok_game_rules(game);
    uint8_t *c = m->record;
    bool yes = true;
    switch (id) {
    case TEMPLE_BLINDNESS: /* 0045: not blind asks; the text is said always (an uninitialised buffer: empty) */
        if (!temple_holds(m, TEMPLE_EFFECT_BLIND) && !temple_ask(game, m, "is not blind.", &yes)) return false;
        if (yes && !temple_remove(game, m, TEMPLE_EFFECT_BLIND)) return false;
        temple_say(game, m, "", true);
        return true;
    case TEMPLE_DISEASE_CURE: /* 00b8 */
        {
            bool held = false;
            for (size_t k = 0; k < 7; ++k)
                if (temple_holds(m, temple_diseases[k])) held = true;
            if (!held) {
                temple_say(game, m, "is not Diseased", true);
                return true;
            }
            game->effects.rolls.curing = true;
            bool ok = temple_remove_each(game, m, temple_diseases, 7) && temple_ability(game, m, 0);
            game->effects.rolls.curing = false;
            if (!ok) return false;
            temple_say(game, m, "is cured", true);
            return true;
        }
    case TEMPLE_CURE_LIGHT: /* 0193: 1d8, 2d8+1, 3d8+3, no text */
    case TEMPLE_CURE_SERIOUS:
    case TEMPLE_CURE_CRITICAL:
        {
            unsigned n;
            if (id == TEMPLE_CURE_LIGHT) n = cok_dice(&game->vm.seed, 1, 8);
            else if (id == TEMPLE_CURE_SERIOUS) n = cok_dice(&game->vm.seed, 2, 8) + 1u;
            else n = cok_dice(&game->vm.seed, 3, 8) + 3u;
            return temple_heal(game, m, n);
        }
    case TEMPLE_HEAL: /* 0193 kind 4: 1d4 always drawn; the most less the hit points and the roll, or 0 past the most */
        {
            unsigned roll = cok_dice(&game->vm.seed, 1, 4);
            unsigned hp = cok_field_u8(L, c, COK_FIELD_HIT_POINTS);
            unsigned most = cok_field_u8(L, c, COK_FIELD_MAX_HIT_POINTS);
            unsigned amount = hp + roll > most ? 0 : most - hp - roll;
            if (!temple_heal(game, m, amount)) return false;
            if (!temple_remove(game, m, TEMPLE_EFFECT_BLIND) || !temple_remove(game, m, TEMPLE_EFFECT_MIND)) return false;
            return temple_ability(game, m, 1) && temple_ability(game, m, 2);
        }
    case TEMPLE_NEUTRALIZE: /* 0394: not poisoned asks; nothing changes whatever the answer */
        if (!temple_holds(m, TEMPLE_EFFECT_POISON)) return temple_ask(game, m, "is not poisoned.", &yes);
        return temple_detoxify(game, m);
    case TEMPLE_RAISE_DEAD: /* 02c0 */
        {
            unsigned status = cok_combat_field_word(R, c, COK_FIELD_STATUS);
            bool dead = status == TEMPLE_STATUS_DEAD || status == TEMPLE_STATUS_ANIMATED;
            bool gone = status == TEMPLE_STATUS_GONE;
            bool elf = (int16_t)cok_combat_field_word(R, c, COK_FIELD_RACE) < TEMPLE_RACE_ELF_BELOW;
            if (elf) {
                if (!temple_ask(game, m, "cannot be raised.", &yes)) return false;
            } else if (gone) {
                if (!temple_ask(game, m, "is beyond our help", &yes)) return false;
            } else if (!dead) {
                if (!temple_ask(game, m, "is not dead.", &yes)) return false;
            }
            if (yes && dead && !elf && !gone) return temple_dispatch(game, m, TEMPLE_RAISE_DEAD);
            return true;
        }
    case TEMPLE_REMOVE_CURSE: /* 0479: a cursed item or Bestow Curse asks not; its routine is run straight */
        {
            bool cursed = temple_holds(m, TEMPLE_EFFECT_CURSE);
            for (size_t i = 0; i < m->item_count; ++i)
                if (m->items[i][TEMPLE_ITEM_CURSED] != 0) cursed = true;
            if (!cursed && !temple_ask(game, m, "is not cursed.", &yes)) return false;
            if (!yes) return true;
            game->spell_targets[1] = m;
            queen_spell_fn *handler = queen_band_c_handler(TEMPLE_REMOVE_CURSE);
            return handler(game);
        }
    case TEMPLE_STONE_TO_FLESH:
        return temple_stone_to_flesh(game, m);
    case TEMPLE_RESTORATION: /* 059e */
        if (temple_drained(L, m) == 0 && !temple_ask(game, m, "has no lost levels.", &yes)) return false;
        if (yes) return temple_dispatch(game, m, TEMPLE_RESTORATION);
        return true;
    default:
        return true;
    }
}

bool queen_temple_repair(cok_adventure *game)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    const cok_rules *R = cok_game_rules(game);
    static const uint8_t mind_and_blind[2] = {TEMPLE_EFFECT_MIND, TEMPLE_EFFECT_BLIND};
    for (size_t i = 0; i < game->party.count; ++i) {
        cok_character *m = game->party.members[i];
        uint8_t *c = m->record;
        /* CURING(the mind, the blindness and the seven diseases) */
        game->effects.rolls.curing = true;
        bool ok = temple_remove_each(game, m, mind_and_blind, 2) &&
                  temple_remove_each(game, m, temple_diseases, 7);
        game->effects.rolls.curing = false;
        if (!ok) return false;
        if (temple_holds(m, TEMPLE_EFFECT_POISON)) {
            if (!temple_detoxify(game, m)) return false;
        }
        unsigned status = cok_combat_field_word(R, c, COK_FIELD_STATUS);
        if (status == TEMPLE_STATUS_DEAD && (int16_t)cok_combat_field_word(R, c, COK_FIELD_RACE) >= TEMPLE_RACE_ELF_BELOW) {
            if (!temple_dispatch(game, m, TEMPLE_RESURRECTION)) return false;
        }
        if (cok_combat_field_word(R, c, COK_FIELD_STATUS) == TEMPLE_STATUS_STONE) {
            cok_combat_set_field_word(R, c, COK_FIELD_STATUS, 0);
            cok_field_set8(L, c, COK_FIELD_ACTIVE, 1);
        }
        /* Restoration while any level is drained; a dispatch that leaves the drain as it was never ends in the
         * original (a stop, undefined). No record gets there: 7fd8:2ccc raises a level whenever one is lost (2e4c);
         * its own undefined cases (a knight of no order, a constitution under 3 or over 19) stop in the dispatch. */
        for (unsigned before = temple_drained(L, m); before > 0; before = temple_drained(L, m)) {
            if (!temple_dispatch(game, m, TEMPLE_RESTORATION)) return false;
            if (temple_drained(L, m) == before) {
                cok_adventure_fail(game, COK_ECL_UNDEFINED,
                                   "the temple's Repair leaves a drained level as it was (dqk 7825:08fa)");
                return false;
            }
        }
        for (unsigned stat = 0; stat <= 5; ++stat)
            if (!temple_ability(game, m, stat)) return false;
        status = cok_combat_field_word(R, c, COK_FIELD_STATUS);
        if (status != TEMPLE_STATUS_GONE && status != TEMPLE_STATUS_DEAD)
            cok_field_set8(L, c, COK_FIELD_HIT_POINTS, cok_field_u8(L, c, COK_FIELD_MAX_HIT_POINTS));
        if (status == TEMPLE_STATUS_DYING) {
            cok_combat_set_field_word(R, c, COK_FIELD_STATUS, 0);
            cok_field_set8(L, c, COK_FIELD_ACTIVE, 1);
        }
    }
    return true;
}
