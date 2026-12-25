#include "queen.h"
#include "queen_levels.h"
#include "queen_view.h"

#include "arena.h"
#include "attack.h"
#include "cast.h"
#include "combat.h"
#include "ecl.h"
#include "data.h"
#include "effect.h"
#include "field.h"
#include "queen_levels.h"
#include "party.h"
#include "round.h"

/* The Dark Queen of Krynn's band c spells (part 32): the 7fd8 handlers with code of their own, the holds and charms
 * (c1), then the rest of 7fd8 below 2cae as the briefs add them. Each handler reads the spell's record and the
 * targets as queen_cast.c does, and shares the spell engine's routines (queen_save, queen_spell_apply, the add of an
 * effect, the run of an effect's handler). queen_band_c_handler is the table: a spell with no handler here is NULL, and
 * queen_spell_handler then takes the plain table or stops at the descriptor's citation. */

/* The spell record's offsets (DS:27e9 + 0x16 * id): the save kind word, the saving throw's type word and the effect byte.
 * The effects the holds and charms add or test: the charm (0x0b, 7e76:007a), held (0x33, 78e4:010d) and 0x96 (a holder
 * is saved against the holds, 849a:1e0d). The target list has room for 0x44 targets (DS:c5df to c6f2): past that undefined. */
enum {
    SPELL_SAVE_KIND = 0x0a,
    SPELL_TYPE = 0x0c,
    SPELL_EFFECT = 0x0e,
    EFFECT_CHARMED = 0x0b,
    EFFECT_HELD = 0x33,
    EFFECT_96 = 0x96,
    SNAKE_TARGETS_LIMIT = 0x44,
};

/* An undefined stop (the original reads unset memory, a NULL or a freed record): cok_adventure_fail. */
static bool undefined(cok_adventure *game, const char *what)
{
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", what);
    return false;
}

/* c1: the holds and charms (849a:1e0d; 7fd8:06e9, 2fd4, 2396, 23c5, 022a, 2b3a, 0813) */

/* 849a:1e0d (bonus, text): the holds and charms of the battle's spells over the targets from the count down to 1 (the
 * count read once, its targets read at each pass). Every target but the first one handled (i below the count) takes a
 * missile from the caster (sound 3, the flight's frames 0x13 and 4 frames at delay 0x1e). Then a saving throw of the
 * spell's type with bonus (148f:1886) is made, except that the first handled one of 0x4f (Faerie Fire) and 0x51
 * (Charm Monsters) is saved without a roll, kind 1 ("is Unaffected"). A save is forced for a race 7 under Hold
 * Person (0x17, 0x31), for Hold Animal (0x6c) on a creature without flag 0x40, and for Hold Person, Hold Monsters
 * (0x5e), on a holder of effect 0x96. The value is the caster level (capped), and
 * Charm Monsters' is with the caster's side in bit 7 and on remove. The effect (the spell's byte +0xe) is added for the
 * spell's duration with text (148f:252c). Returns false where the run stopped. */
static bool holds(cok_adventure *game, uint8_t bonus, const char *text)
{
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    cok_combat *combat = &game->combat;
    uint8_t spell = game->effects.rolls.spell;
    uint8_t count = game->spell_target_count;
    bool on_remove = false;
    for (unsigned i = count; i >= 1; --i) {
        cok_character *t = game->spell_targets[i];
        if (t == NULL) continue;
        if (i < count) {
            uint8_t *caster = game->vm.character;
            if (caster == NULL)
                return undefined(game, "the caster is read through NULL with no character selected (DS:ad67, 849a:1e0d)");
            cok_arena_sound(game, 3);
            if (!cok_arena_missile_frames(game, 0x13)) return false;
            if (!cok_arena_missile(game, cok_combat_x(combat, caster), cok_combat_y(combat, caster),
                                   cok_combat_x(combat, t->record), cok_combat_y(combat, t->record), 4, 0x1e))
                return false;
        }
        bool saved = false;
        uint8_t kind = 0;
        if ((spell == 0x4f || spell == 0x51) && i == count) {
            saved = true;
            kind = 1;
        } else {
            if (!queen_save(game, t, (uint8_t)queen_spell_word(game, spell, SPELL_TYPE), bonus, &saved))
                return false;
            kind = (uint8_t)queen_spell_word(game, spell, SPELL_SAVE_KIND);
        }
        if ((int16_t)cok_combat_field_word(R, t->record, COK_FIELD_RACE) == 7 && (spell == 0x17 || spell == 0x31))
            saved = true;
        if ((cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 0) & 0x40) == 0 && spell == 0x6c)
            saved = true;
        if (cok_character_find_effect(t, EFFECT_96) != NULL && (spell == 0x31 || spell == 0x17 || spell == 0x5e))
            saved = true;
        uint8_t lv = 0, value;
        if (!queen_spell_level(game, spell, true, &lv)) return false;
        if (spell == 0x51) {
            value = (uint8_t)(lv + (uint8_t)(cok_field_u8(L, game->vm.character, COK_FIELD_HOSTILE) << 7));
            on_remove = true;
        } else {
            value = lv;
        }
        uint16_t minutes = 0;
        if (!queen_spell_duration(game, spell, &minutes)) return false;
        if (!cok_cast_add_effect(game, t, queen_spell_byte(game, spell, SPELL_EFFECT), minutes, value, on_remove,
                                 kind, saved, text))
            return false;
    }
    return true;
}

/* The run of the charm on t (cast.c's charm_person's shape): the effect 0x0b's handler on the holder's node, if t holds
 * it. */
static bool run_charmed(cok_adventure *game, cok_character *t)
{
    cok_effect *node = cok_character_find_effect(t, EFFECT_CHARMED);
    if (node == NULL) return true;
    return cok_effects_run(&game->effects, t, EFFECT_CHARMED, node) || cok_adventure_effect_failed(game);
}

/* The charm's apply of spell to t (queen_spell_apply, value the caster level (capped) with the caster's side in bit 7,
 * on remove, kind 1 and the record's type), with text, then the run of 0x0b. */
static bool charm_apply(cok_adventure *game, cok_character *t, const char *text)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t lv = 0;
    if (!queen_spell_level(game, game->effects.rolls.spell, true, &lv)) return false;
    uint8_t value = (uint8_t)(lv + (uint8_t)(cok_field_u8(L, game->vm.character, COK_FIELD_HOSTILE) << 7));
    if (!queen_spell_apply(game, game->effects.rolls.spell, value, true, 0, 0, text)) return false;
    return run_charmed(game, t);
}

/* 7fd8:06e9, Hold Person (0x17, 0x31) and Hold Monsters (0x5e): the bonus by the count (1: 0xfe for 0x17, else 0xfd; 2:
 * 0xff; 3 and 4: 0), "is held". No target: nothing. Five or more leave the bonus unset (a local never written, 06e9's
 * bp-1): undefined. */
static bool hold(cok_adventure *game)
{
    uint8_t bonus = 0;
    switch (game->spell_target_count) {
    case 0: return true;
    case 1: bonus = game->effects.rolls.spell == 0x17 ? 0xfe : 0xfd; break;
    case 2: bonus = 0xff; break;
    case 3:
    case 4: bonus = 0; break;
    default: return undefined(game, "dqk 7fd8:06e9's bonus for 5 or more targets is a local never written (bp-1)");
    }
    return holds(game, bonus, "is held");
}

/* 7fd8:2fd4, Hold Animal (0x6c): the bonus by the count (1: 0xfc, 2: 0xfe, 3: 0xff, else 0), "is held". */
static bool hold_animal(cok_adventure *game)
{
    uint8_t bonus = 0;
    switch (game->spell_target_count) {
    case 1: bonus = 0xfc; break;
    case 2: bonus = 0xfe; break;
    case 3: bonus = 0xff; break;
    default: bonus = 0; break;
    }
    return holds(game, bonus, "is held");
}

/* 7fd8:2396, Faerie Fire (0x4f): no bonus, "is highlighted" (the AC effect 0x47 is the descriptor's row). */
static bool faerie_fire(cok_adventure *game)
{
    return holds(game, 0, "is highlighted");
}

/* 7fd8:23c5, Charm Monsters (0x51): no bonus, "is charmed" (the holds' value and side), then the run of 0x0b on each
 * target that holds it (the count re-read at each pass; a NULL target is read through NULL: undefined). */
static bool charm_monsters(cok_adventure *game)
{
    if (!holds(game, 0, "is charmed")) return false;
    for (unsigned k = 1; k <= game->spell_target_count; ++k) {
        cok_character *t = game->spell_targets[k];
        if (t == NULL) return undefined(game, "dqk 7fd8:23fc reads a NULL target's effects (DS:c5df)");
        cok_effect *node = cok_character_find_effect(t, EFFECT_CHARMED);
        if (node != NULL && !cok_effects_run(&game->effects, t, EFFECT_CHARMED, node))
            return cok_adventure_effect_failed(game);
    }
    return true;
}

/* 7fd8:022a, Charm Person (0x0a, 0x3f): the first target (NULL: nothing). A race 7 with no flag 2, or a size above 1,
 * is "is unaffected" on row 10 with a wait (lower case: DS:87e8); else the charm of 0x0b, "is charmed". */
static bool charm_person(cok_adventure *game)
{
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    cok_character *t = game->spell_targets[1];
    if (t == NULL) return true;
    bool race7 = (int16_t)cok_combat_field_word(R, t->record, COK_FIELD_RACE) == 7 &&
                 (cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 0) & 2) == 0;
    if (race7 || cok_field_u8(L, t->record, COK_FIELD_SIZE) > 1)
        return cok_arena_say(game, t, "is unaffected", 10, true);
    return charm_apply(game, t, "is charmed");
}

/* 7fd8:2b3a, Charm Person or Mammal (0x60): the first target (NULL: nothing). A race of 7 or more with no flag 2 (not
 * 0x10: that is Death Knights') is "is not Charmed" on row 10 with a wait; else the charm, "is Charmed". */
static bool charm_mammal(cok_adventure *game)
{
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    cok_character *t = game->spell_targets[1];
    if (t == NULL) return true;
    if ((int16_t)cok_combat_field_word(R, t->record, COK_FIELD_RACE) >= 7 &&
        (cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 0) & 2) == 0)
        return cok_arena_say(game, t, "is not Charmed", 10, true);
    return charm_apply(game, t, "is Charmed");
}

/* 7fd8:0813, Snake Charm (0x1b): the targets are every party member (the monsters after the party) with the snake flag
 * 0x10 that is active, not held (effect 0x33) and whose hit points are within what is left of the caster's, taken in
 * list order (the caster's hit points, read once, are the allowance; each target takes its hit points off it). The apply
 * of the spell with no save and text "is Charmed"; no target: nothing. */
static bool snake_charm(cok_adventure *game)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *caster = game->vm.character;
    if (caster == NULL)
        return undefined(game, "the caster is read through NULL with no character selected (DS:ad67, 0813)");
    uint8_t left = cok_field_u8(L, caster, COK_FIELD_HIT_POINTS);
    game->spell_target_count = 0;
    for (size_t i = 0; i < game->party.count; ++i) {
        cok_character *m = game->party.members[i];
        const uint8_t *r = m->record;
        if ((cok_field_u8_at(L, r, COK_FIELD_CREATURE_FLAGS, 0) & 0x10) == 0 ||
            cok_field_u8(L, r, COK_FIELD_ACTIVE) == 0 || cok_character_find_effect(m, EFFECT_HELD) != NULL)
            continue;
        uint8_t hp = cok_field_u8(L, r, COK_FIELD_HIT_POINTS);
        if (hp > left) continue;
        if (game->spell_target_count == SNAKE_TARGETS_LIMIT)
            return undefined(game, "dqk 7fd8:0813 lists a target past DS:c6f2 (the 0x44 targets' room)");
        left = (uint8_t)(left - hp);
        game->spell_targets[++game->spell_target_count] = m;
    }
    return queen_spell_apply(game, game->effects.rolls.spell, 0, false, 0, 0, "is Charmed");
}

/* c3: Fumble 0x56 (7fd8:27ef), Feeblemind 0x5d (2a48) */

/* c3's spell and effect ids: Fumble's held (0x1b) or slowed (0x2a) effect, Feeblemind's effect 0x44. */
enum {
    SPELL_FUMBLE = 0x56,
    SPELL_FEEBLEMIND = 0x5d,
    EFFECT_FUMBLE_HELD = 0x1b,
    EFFECT_SLOW = 0x2a,
    EFFECT_FEEBLEMIND = 0x44,
    SAVE_TYPE_FUMBLE = 4,
};

/* 7fd8:27ef, Fumble (0x56): the first target (queen_first_target's stop). A target with effect 0x96 (177e:1734) is passed
 * over, with nothing said and no draw. Else the damage type is 0x40 for the save's events (it stays set, as the original
 * leaves it), and a saving throw of type 4 (bonus 0) is made: failed, 0x1b ("is clumsy", held) is added for the spell's
 * duration and run; saved, 0x2a ("is slowed") likewise. Both with value 0, on remove 0, kind 0, saved 0. There is no apply
 * after the save (Death Knights' cast.c has one). */
static bool fumble(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    if (cok_character_find_effect(t, EFFECT_96) != NULL) return true;
    game->effects.rolls.damage_type = 0x40;
    bool made = false;
    if (!queen_save(game, t, SAVE_TYPE_FUMBLE, 0, &made)) return false;
    uint16_t minutes = 0;
    if (!queen_spell_duration(game, SPELL_FUMBLE, &minutes)) return false;
    uint8_t id = made ? EFFECT_SLOW : EFFECT_FUMBLE_HELD;
    if (!cok_cast_add_effect(game, t, id, minutes, 0, false, 0, false, made ? "is slowed" : "is clumsy"))
        return false;
    if (cok_character_find_effect(t, id) != NULL && !cok_effects_run(&game->effects, t, id, NULL))
        return cok_adventure_effect_failed(game);
    return true;
}

/* 7fd8:2a48, Feeblemind (0x5d): the first target (queen_first_target's stop). Its saving throw of type 4 (+0x8f) is shifted
 * by its class (the word at +0x5a) for the apply: class 0 takes 1 off, class 5 adds 4, any other adds 2 (byte arithmetic). The apply
 * of 0x5d (value 0, no damage, no text) makes the save with the shifted byte and the spell's effect 0x44 for its duration.
 * Then a holder of 0x44 has its memorised cast bits cleared and its effect run (node NULL). The byte is put back always. */
static bool feeblemind(cok_adventure *game)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    uint8_t was = cok_field_u8_at(L, t->record, COK_FIELD_SAVING_THROW, 4);
    uint8_t shifted;
    size_t klass = cok_field_offset(L, COK_FIELD_CLASS);
    switch (t->record[klass] | t->record[klass + 1] << 8) { /* 2a60: the class as a word */
    case 0: shifted = (uint8_t)(was - 1); break;
    case 5: shifted = (uint8_t)(was + 4); break;
    default: shifted = (uint8_t)(was + 2); break;
    }
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, 4, shifted);
    bool ok = queen_spell_apply(game, SPELL_FEEBLEMIND, 0, false, 0, 0, "");
    if (ok && cok_character_find_effect(t, EFFECT_FEEBLEMIND) != NULL) {
        queen_clear_cast_spells(L, t->record);
        ok = cok_effects_run(&game->effects, t, EFFECT_FEEBLEMIND, NULL) || cok_adventure_effect_failed(game);
    }
    cok_field_set8_at(L, t->record, COK_FIELD_SAVING_THROW, 4, was);
    return ok;
}

/* c4: Haste 0x30 (175a), Slow 0x37 (1b11) and 163f; Enlarge 0x0c (02e8); Reduce 0x0d (0438) */

/* The caster's record (DS:ad67): none is read through NULL, undefined. */
static uint8_t *caster_record(cok_adventure *game, const char *what)
{
    if (game->vm.character == NULL) undefined(game, what);
    return game->vm.character;
}

/* The event's run on target slot i (148f:0512 on &targets[i]: the handlers may change the slot). */
static bool dispatch_slot(cok_adventure *game, unsigned i, uint8_t event)
{
    return cok_effects_dispatch_at(&game->effects, &game->spell_targets[i], event) || cok_adventure_effect_failed(game);
}

/* 7fd8:163f (id, side, text): the Haste and Slow helper. Each target on side (its word +0x66) gets the opposite effect id
 * while the caster's level (uncapped, n) lasts: event 9 with id pending and the magic type 8 first, then, if no handler
 * cancelled id, the cure of id (queen_cure) and one n spent; a holder of id is dropped, and so is any target not on side.
 * A target a handler cancelled (a globe 0x39 on a magic spell) keeps its slot and spends no n. Then the spell's apply
 * with text, and event 0x12 on each target left. The count is read again at every pass; a NULL target is read through
 * NULL: undefined (7fd8:1671). */
static bool hasten(cok_adventure *game, uint8_t id, unsigned side, const char *text)
{
    const cok_rules *R = cok_game_rules(game);
    cok_rolls *r = &game->effects.rolls;
    uint8_t spell = r->spell;
    uint8_t n = 0;
    if (!queen_spell_level(game, spell, false, &n)) return false;
    r->images = 1;
    for (unsigned i = 1; i <= game->spell_target_count; ++i) {
        cok_character *t = game->spell_targets[i];
        if (t == NULL) return undefined(game, "dqk 7fd8:1671 reads a NULL target's side through NULL (DS:c5df)");
        if (cok_combat_field_word(R, t->record, COK_FIELD_HOSTILE) != side || n == 0) {
            game->spell_targets[i] = NULL;
            continue;
        }
        r->pending = id;
        r->damage_type = 8;
        if (!dispatch_slot(game, i, 9)) return false;
        if (r->pending != id) continue;
        --n;
        t = game->spell_targets[i];
        if (t == NULL) return undefined(game, "dqk 7fd8:16be reads the cure's target through NULL (DS:c5df)");
        bool cured = false;
        if (!queen_cure(game, t, id, &cured)) return false;
        if (cured) game->spell_targets[i] = NULL;
    }
    if (!queen_spell_apply(game, spell, 0, false, 0, 0, text)) return false;
    for (unsigned i = 1; i <= game->spell_target_count; ++i)
        if (game->spell_targets[i] != NULL && !dispatch_slot(game, i, 0x12)) return false;
    return true;
}

/* 7fd8:175a, Haste (0x30): the caster's side (word +0x66), "is Hasted"; Slow's effect 0x2a is cured. */
static bool haste(cok_adventure *game)
{
    const cok_rules *R = cok_game_rules(game);
    uint8_t *caster = caster_record(game, "the caster is read through NULL with no character selected (DS:ad67, 175a)");
    if (caster == NULL) return false;
    return hasten(game, 0x2a, cok_combat_field_word(R, caster, COK_FIELD_HOSTILE), "is Hasted");
}

/* 7fd8:1b11, Slow (0x37): the first target, kept whatever the count, holding effect 0x96 is left alone (no draws). Else
 * the other side (51c2:08fd: 1 where the caster's word +0x66 is 0, else 0), "is Slowed"; Haste's effect 0x27 is cured.
 * The first target NULL or freed stops (queen_first_target, cited 7fd8:1b2d). */
static bool slow(cok_adventure *game)
{
    const cok_rules *R = cok_game_rules(game);
    cok_character *t1 = queen_first_target(game);
    if (t1 == NULL) return false;
    if (cok_character_find_effect(t1, EFFECT_96) != NULL) return true;
    uint8_t *caster = caster_record(game, "the caster is read through NULL with no character selected (DS:ad67, 1b11)");
    if (caster == NULL) return false;
    unsigned other = cok_combat_field_word(R, caster, COK_FIELD_HOSTILE) == 0 ? 1 : 0;
    return hasten(game, 0x27, other, "is Slowed");
}

/* 148f:1c87 and 1c24 (rec, str, exc): rec's base strength (+0x78) below str, or str 18 with its base exceptional (+0x85)
 * below exc, is raised: out is 18 with exc + 1 (str 18), else str + 100 (a byte). False where it is not raised. */
static bool enlarges(cok_adventure *game, const cok_character *c, uint8_t str, uint8_t exc, uint8_t *out)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t base = cok_field_u8_at(L, c->record, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH);
    if (base >= str && !(str == 0x12 && cok_field_u8(L, c->record, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE) < exc))
        return false;
    *out = str == 0x12 ? (uint8_t)(exc + 1) : (uint8_t)(str + 100);
    return true;
}

/* 7fd8:02e8, Enlarge (0x0c): the first target (queen_first_target), with the strength and exceptional strength by the
 * caster's level (uncapped): 1 to 6 keep 18 with exceptional 0, 1, 0x33, 0x4c, 0x5b and 0x64; 7 to 9 are 19 to 21; 0 and
 * 10 and up are 22. A target not raised, or holding a globe (0x39 or 0x3f), is "is unaffected" (row 10, waited). Else
 * "is stronger", then effect 0x0c added raw (148f:19c2: no event 9, a second node if one is held) for the spell's
 * duration, its value the raised strength, on remove, and the strength recomputed (1dfc). */
static bool enlarge(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    uint8_t spell = game->effects.rolls.spell, lv = 0;
    uint8_t str = 0x12, exc = 0;
    if (!queen_spell_level(game, spell, false, &lv)) return false;
    static const uint8_t exceptional[6] = {0, 1, 0x33, 0x4c, 0x5b, 0x64};
    if (lv >= 1 && lv <= 6) exc = exceptional[lv - 1];
    else if (lv >= 7 && lv <= 9) str = (uint8_t)(0x13 + lv - 7);
    else str = 0x16;
    uint8_t value = 0;
    if (!enlarges(game, t, str, exc, &value) || cok_character_find_effect(t, 0x39) != NULL ||
        cok_character_find_effect(t, 0x3f) != NULL)
        return cok_arena_say(game, t, "is unaffected", 10, true);
    if (!cok_arena_say(game, t, "is stronger", 10, true)) return false;
    uint16_t minutes = 0;
    if (!queen_spell_duration(game, spell, &minutes)) return false;
    if (!queen_add_raw(game, t, 0x0c, minutes, value, true)) return false;
    return cok_effects_ability(&game->effects, t, 0) || cok_adventure_effect_failed(game);
}

/* 7fd8:0438, Reduce (0x0d): the first target (none, or a NULL one: nothing). A save of type 4 (bonus 0) is silent, and so
 * is a target without effect 0x0c. Else the first 0x0c removed (cok_effects_remove with NULL, its handler run), the
 * strength recomputed (1dfc), and "has been reduced" (row 10, waited). */
static bool reduce(cok_adventure *game)
{
    cok_character *t = game->spell_targets[1];
    if (t == NULL || game->spell_target_count == 0) return true;
    bool saved = false;
    if (!queen_save(game, t, 4, 0, &saved)) return false;
    if (saved || cok_character_find_effect(t, 0x0c) == NULL) return true;
    if (!cok_effects_remove(&game->effects, t, NULL, 0x0c)) return cok_adventure_effect_failed(game);
    if (!cok_effects_ability(&game->effects, t, 0)) return cok_adventure_effect_failed(game);
    return cok_arena_say(game, t, "has been reduced", 10, true);
}

/* c5: Spiritual Hammer 0x1c (08e3); Remove Curse 0x2b 0x3d 0x59 (13ef) */

/* The item offsets Remove Curse reads (the readied and cursed flags, the power) and the effect it cures, the strength drain
 * 0x2b (Bestow Curse's 0x24 is Death Knights' cure). */
enum {
    ITEM_READIED = 0x32,
    ITEM_CURSED = 0x34,
    ITEM_POWER = 0x38,
    EFFECT_HAMMER = 0x17,
    EFFECT_DRAIN = 0x2b,
};

/* 7fd8:08e3, Spiritual Hammer (0x1c): the first target (the caster, kind 0), the apply of the spell with no save, damage or
 * text and its effect for its duration (on remove 1), then the run of 0x17 on the caster (78e4:0397: the hammer made, or
 * kept). The target is read again after the apply, as the original pushes it again. */
static bool spiritual_hammer(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    if (!queen_spell_apply(game, game->effects.rolls.spell, 0, true, 0, 0, "")) return false;
    t = queen_first_target(game);
    if (t == NULL) return false;
    return cok_effects_run(&game->effects, t, EFFECT_HAMMER, NULL) || cok_adventure_effect_failed(game);
}

/* 7fd8:13ef, Remove Curse (0x2b, 0x3d, 0x59): the first target. Its strength drain (0x2b) is cured ("is Cured", then "is
 * un-cursed" with kind 1), and nothing else is done. Else the first item both cursed (+0x34) and readied (+0x32) is
 * unreadied (+0x32 0: still cursed) and, with a power (+0x38 0x80), the power is taken off (queen_item_power, removing) and
 * the stats 0 to 5 recomputed (cok_effects_ability); "has an item un-cursed" (kind 1) is flashed for it. Silent otherwise. */
static bool remove_curse(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    bool cured = false;
    if (!queen_cure(game, t, EFFECT_DRAIN, &cured)) return false;
    if (cured) return cok_arena_flash(game, t, 1, "is un-cursed");
    bool found = false;
    for (size_t i = 0; i < t->item_count && !found; ++i) {
        uint8_t *item = t->items[i];
        if (item[ITEM_CURSED] == 0 || item[ITEM_READIED] == 0) continue;
        found = true;
        item[ITEM_READIED] = 0;
        if ((item[ITEM_POWER] & 0x80) == 0) continue;
        if (!queen_item_power(game, t, item, true)) return false;
        for (unsigned k = 0; k <= 5; ++k)
            if (!cok_effects_ability(&game->effects, t, k)) return cok_adventure_effect_failed(game);
    }
    if (found) return cok_arena_flash(game, t, 1, "has an item un-cursed");
    return true;
}

enum {
    EFFECT_SNAKES = 0x03,  /* Sticks to Snakes (7e76:0009, the descriptor's row) */
    EFFECT_DISEASE = 0x22, /* Cause Disease and Harm (78e4:0696, applied only) */
    EFFECT_POISON = 0x40,  /* Poison's (78e4:0e7d, the bite of 7e76:05b9: part 37b) */
};

/* c6: the cures and the four computer-only spells (part 32f). Heal (7fd8:0e9f, with the cure of disease 0dc0), Sticks to
 * Snakes (1fcb, its effect 0x03 is the descriptor's row), Cause Disease (1068), Poison (1f41), Harm (1b5c), Slay Living
 * (223e). Their effects: disease 0x22, the drain 0x2b and the wasting 0x2c (with 0x1f and 0xac removed), the cures 0xb9 and
 * 0xd7, blindness 0x21, the mind 0x44, the snakes 0x03 and Poison's 0x40 (78e4:0e7d, the bite: part 37b). */

/* 148f:017d (c, id, NULL): the first node of id removed, with its handler if its flag asks for one. */
static bool remove_first(cok_adventure *game, cok_character *c, uint8_t id)
{
    return cok_effects_remove(&game->effects, c, NULL, id) || cok_adventure_effect_failed(game);
}

/* 7fd8:0dc0, the cure of disease, with the curing flag set (rolls.curing: the drain and the wasting add nothing while it
 * is). Each of 0x22, 0x2b, 0xb9 and 0xd7 is cured if held ("is Cured", queen_cure); the drain's cure also removes its 0x2c
 * and 0x1f and recomputes the strength (1dfc, stat 0), and 0xd7's removes 0xac. cured is whether any was held. False where
 * the run stopped. */
static bool cure_disease(cok_adventure *game, bool *cured)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    bool any = false, found = false;
    game->effects.rolls.curing = 1;
    if (!queen_cure(game, t, 0x22, &found)) return false;
    any = any || found;
    if (!queen_cure(game, t, 0x2b, &found)) return false;
    if (found) {
        any = true;
        if (!remove_first(game, t, 0x2c) || !remove_first(game, t, 0x1f)) return false;
        if (!cok_effects_ability(&game->effects, t, 0)) return cok_adventure_effect_failed(game);
    }
    if (!queen_cure(game, t, 0xb9, &found)) return false;
    any = any || found;
    if (!queen_cure(game, t, 0xd7, &found)) return false;
    if (found) {
        any = true;
        if (!remove_first(game, t, 0xac)) return false;
    }
    game->effects.rolls.curing = 0;
    *cured = any;
    return true;
}

/* 7fd8:1044, Cure Disease (0x27, 0x6a; part 46c): 7fd8:0dc0 (cure_disease) on the first target, then "is cured" said with no
 * wait where any was held. Out of combat too (the camp's say is the say's own). */
static bool cure_disease_spell(cok_adventure *game)
{
    bool cured = false;
    if (!cure_disease(game, &cured)) return false;
    if (!cured) return true;
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    return cok_arena_say(game, t, "is cured", 10, false);
}

/* 7fd8:0e9f, Heal (0x24). Out of combat the code is the same (part 46c: the camp's text and the party list are the
 * say's and the row's own). The first target's cures in order, each with its text: 0xb9 ("is no longer diseased" after its "is Cured"), the cure of
 * disease ("is cured" if any was held), blindness 0x21 ("is no longer blind"), the mind 0x44 ("regains intellect", and the
 * mind scores 1 and 2 recomputed). Then d4 is always drawn, and the hit points are healed to the maximum less d4: nothing
 * when the hit points with d4 already reach it (the sum a word; a target one below its maximum gets 0). "is Healed" whenever
 * 25f7 (148f:25f7, flag 0) reports the heal, even for 0. */
static bool heal(cok_adventure *game)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    bool found = false, cured = false;
    if (!queen_cure(game, t, 0xb9, &found)) return false;
    if (found && !cok_arena_say(game, t, "is no longer diseased", 10, false)) return false;
    if (!cure_disease(game, &cured)) return false;
    if (cured && !cok_arena_say(game, t, "is cured", 10, false)) return false;
    if (!queen_cure(game, t, 0x21, &found)) return false;
    if (found && !cok_arena_say(game, t, "is no longer blind", 10, false)) return false;
    if (!queen_cure(game, t, 0x44, &found)) return false;
    if (found) {
        if (!cok_arena_say(game, t, "regains intellect", 10, false)) return false;
        if (!cok_effects_ability(&game->effects, t, 1)) return cok_adventure_effect_failed(game);
        if (!cok_effects_ability(&game->effects, t, 2)) return cok_adventure_effect_failed(game);
    }
    uint8_t d = cok_dice(&game->vm.seed, 1, 4);
    unsigned hp = cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS);
    unsigned max = cok_field_u8(L, t->record, COK_FIELD_MAX_HIT_POINTS);
    uint8_t amount = hp + d > max ? 0 : (uint8_t)(max - hp - d);
    bool healed = false;
    if (!cok_effects_heal(&game->effects, t, amount, false, &healed)) return cok_adventure_effect_failed(game);
    return !healed || cok_arena_say(game, t, "is Healed", 10, false);
}

/* The character whose combat record (+0x40 of the record) is the caster's: the combatant of the record, NULL outside
 * combat. */
static cok_character *caster_combatant(cok_adventure *game, const uint8_t *record)
{
    if (record == NULL) return NULL;
    uint8_t n = cok_combat_index(&game->combat, record);
    return n == 0 ? NULL : game->combat.combatant[n].character;
}

/* 7fd8:1fcb, Sticks to Snakes (0x46). The first target's highest level, read as an unsigned byte: 6 or more "smashes them
 * flat" (row 10, waited), and a helpless target (cok_combat_helpless) gets nothing at all. Else the spell's apply with the
 * caster's level (capped, 1900), no save and no touch, then effect 0x03 run on the first target's node if it holds one: the
 * snakes' counting down (7e76:0009, the descriptor's row). */
static bool sticks(cok_adventure *game)
{
    const cok_rules *R = cok_game_rules(game);
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    if (cok_field_u8(R->character, t->record, COK_FIELD_HIGHEST_LEVEL) >= 6) {
        if (cok_combat_helpless(t, R)) return true;
        return cok_arena_say(game, t, "smashes them flat", 10, true);
    }
    uint8_t spell = game->effects.rolls.spell, lv = 0;
    if (!queen_spell_level(game, spell, true, &lv)) return false;
    if (!queen_spell_apply(game, spell, lv, false, 0, 8, "")) return false;
    t = queen_first_target(game);
    if (t == NULL) return false;
    cok_effect *node = cok_character_find_effect(t, EFFECT_SNAKES);
    return node == NULL || cok_effects_run(&game->effects, t, EFFECT_SNAKES, node) ||
           cok_adventure_effect_failed(game);
}

/* 7fd8:1068, Cause Disease (0x28; computer only: no member's picker lists it). The spell's apply with value 0 (the level),
 * on remove, "is Diseased"; then the first target's disease node, if it holds one (the old one too, a target that saved or
 * was refused: 1734 finds it), runs with flag 0: the handler of 0x22 (applied only: the drain and the wasting). */
static bool cause_disease(cok_adventure *game)
{
    if (!queen_spell_apply(game, game->effects.rolls.spell, 0, true, 0, 0, "is Diseased")) return false;
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    cok_effect *node = cok_character_find_effect(t, EFFECT_DISEASE);
    return node == NULL || cok_effects_run(&game->effects, t, EFFECT_DISEASE, node) ||
           cok_adventure_effect_failed(game);
}

/* 7fd8:1f41, Poison (0x44; computer only). The caster's combat record NULL (outside combat): nothing at all. Else the spell's
 * apply (no value, type 8: the saves of its targets, no damage), then event 9 on the caster's target (its combat record's
 * target, not the first target) with pending 0x40, and if no handler cancelled 0x40, its handler runs on the caster with no
 * node: effect 0x40 is 78e4:0e7d (the bite, part 37b), on the caster's target. A NULL target is read through NULL: undefined (1f92). */
static bool poison(cok_adventure *game)
{
    uint8_t *caster = caster_record(game, "the caster is read through NULL with no character selected (DS:ad67, 1f41)");
    if (caster == NULL) return false;
    cok_character *c = caster_combatant(game, caster);
    if (c == NULL || c->combat == NULL) return true;
    if (!queen_spell_apply(game, game->effects.rolls.spell, 0, false, 0, 8, "")) return false;
    c = caster_combatant(game, game->vm.character);
    if (c == NULL || c->combat == NULL)
        return undefined(game, "dqk 7fd8:1f41 reads the caster's combat record through NULL (DS:ad67, 1f85)");
    cok_character *x = caster_combatant(game, c->combat->target);
    if (x == NULL) return undefined(game, "dqk 7fd8:1f92 reads the caster's target through NULL (block +0x0b)");
    game->effects.rolls.pending = EFFECT_POISON;
    if (!cok_effects_dispatch_at(&game->effects, &x, 9)) return cok_adventure_effect_failed(game);
    if (game->effects.rolls.pending != EFFECT_POISON) return true;
    c = caster_combatant(game, game->vm.character);
    if (c == NULL) return undefined(game, "dqk 7fd8:1f41 runs 0x40 on the caster through NULL (DS:ad67)");
    return cok_effects_run(&game->effects, c, EFFECT_POISON, NULL) || cok_adventure_effect_failed(game);
}

/* 7fd8:1b5c, Harm (0x38). Never cast in a battle (its priority is 0 and no picker lists it: repo tests only). The damage type
 * 8, the disease 0x22 added for good with no text (its refusal and its event 9 as cok_cast_add_effect gives), then "is
 * Diseased" said (row 10, waited) whether it was added or not. Above 4 hit points: d4 is drawn, and the hit points left
 * are d4 taken off them, the damage from magic (no save). */
static bool harm(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    const cok_character_layout *L = cok_game_rules(game)->character;
    game->effects.rolls.damage_type = 8;
    if (!cok_cast_add_effect(game, t, EFFECT_DISEASE, 0, 0, false, 0, false, "")) return false;
    if (!cok_arena_say(game, t, "is Diseased", 10, true)) return false;
    unsigned hp = cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS);
    if (hp <= 4) return true;
    uint8_t d = cok_dice(&game->vm.seed, 1, 4);
    return queen_cast_damage(game, t, (uint8_t)(hp - d), 0, false);
}

/* 7fd8:223e, Slay Living (0x4c; computer only). The damage type 0x40 and the word 0x43 (rolls.amount16 and its byte), event 9
 * on the first target with the pending effect as it stands (no pending set here: the stale value of rolls.pending). A cancel
 * left the amount 0: "is unaffected" (row 10, waited). Else a save of type 4: a failed one, unless the target's creature
 * flags' second byte has the quiet bit (8: +0xc8), is killed (cok_combat_kill, status 6, "is slain"). Otherwise the damage
 * from magic (type 8) is 2d8 + 1, no save. */
static bool slay_living(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    cok_rolls *r = &game->effects.rolls;
    r->damage_type = 0x40;
    r->amount16 = 0x43;
    r->amount = 0x43;
    if (!cok_effects_dispatch_at(&game->effects, &t, 9)) return cok_adventure_effect_failed(game);
    if (t == NULL) return undefined(game, "dqk 7fd8:223e's target is NULL after event 9 (DS:c5e3)");
    if (r->amount16 == 0) return cok_arena_say(game, t, "is unaffected", 10, true);
    bool saved = false;
    if (!queen_save(game, t, 4, 0, &saved)) return false;
    if (!saved && (cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1) & R->fight.quiet_flag) == 0)
        return cok_combat_kill(game, t, 6, "is slain");
    r->damage_type = 8;
    uint8_t amount = (uint8_t)(cok_dice_count(&game->vm.seed, 2, 8, &r->dice) + 1);
    return queen_cast_damage(game, t, amount, 0, false);
}

/* c7: Dispel Magic 0x29 0x2e (114e, 10d9); Dimension Door 0x53 (24f0); Fire Shield 0x55 (26b4) */

/* The caster as a party member (queen_area.c's and queen_cast.c's caster_member), NULL with none. */
static cok_character *caster_member(cok_adventure *game)
{
    if (game->vm.character == NULL) return NULL;
    size_t i = cok_party_index(&game->party, game->vm.character);
    return i < game->party.count ? game->party.members[i] : NULL;
}

/* The chance of 114e's removal (lv the caster's level, lev the node's value & 0x1f): 5 a level above lev with 50 over,
 * 2 a level below with 50 under, a byte (the subtraction wraps past 25 below: 0xfe or more, always taken); 50 level. */
static uint8_t dispel_chance(uint8_t lv, uint8_t lev)
{
    if (lv > lev) return (uint8_t)((lv - lev) * 5 + 50);
    if (lv < lev) return (uint8_t)(50 - (uint8_t)((lev - lv) << 1));
    return 50;
}

/* Whether node is still on t's list (the removal of a node may free another: cast.c's guard). */
static bool listed_effect(const cok_character *t, const cok_effect *node)
{
    if (node == NULL) return true;
    for (const cok_effect *f = t->effects; f != NULL; f = f->next)
        if (f == node) return true;
    return false;
}

/* 7fd8:10d9 as the cloud walk calls it (part 39f): whether Dispel Magic of the caster level lv takes away a cloud of the level of.
 * The chance is 50; 5 a level above (lv over of) with 50 more; below, 2 a level that DS:c7e5 is above lv, a byte (the subtraction
 * wraps: the int formula cast to a byte is the same). DS:c7e5 is read only below, and it is the stale byte: the last effect level
 * this cast tried (stale), or, when it tried none, a byte an earlier spell left, which the port does not keep: a cited stop
 * (undefined, as Death Knights' dk_dispelled; user decision 4). The roll: a d100 at or under the chance takes the cloud. */
static bool dispelc_taken(cok_adventure *game, uint8_t lv, uint8_t of, int stale, bool *taken)
{
    uint8_t chance = 50;
    if (lv > of) {
        chance = (uint8_t)((lv - of) * 5 + 50);
    } else if (lv < of) {
        if (stale < 0)
            return undefined(game, "dqk 7fd8:10d9 reads DS:c7e5, which an earlier spell left (Enlarge 02fd, Sleep 061c, "
                                   "Death Spell 3140): Dispel Magic tries a cloud above its caster's level with no effect tried");
        chance = (uint8_t)(50 - 2 * (stale - lv));
    }
    *taken = cok_dice(&game->vm.seed, 1, 100) <= chance;
    return true;
}

/* The cell k (1-9) of a cloud node p (DS:6341 and the steps; the cell's x or y). */
static int dispelc_cell_x(const cok_data_segment *D, const cok_combat_cloud *p, unsigned k)
{
    return p->x + cok_data_s8_at(D, COK_DATA_STEP_X, cok_data_u8_at(D, COK_DATA_CLOUD_CELLS, k));
}

static int dispelc_cell_y(const cok_data_segment *D, const cok_combat_cloud *p, unsigned k)
{
    return p->y + cok_data_s8_at(D, COK_DATA_STEP_Y, cok_data_u8_at(D, COK_DATA_CLOUD_CELLS, k));
}

/* 7fd8:1271-13b2, the clouds (mode 5, after the targets; part 39f): for the spell's cell and its eight neighbours by the steps (k
 * 0-8, the spell's own last), on a cell of terrain 0x1d (Stinking Cloud: four cells) or 0x1c (Cloud Kill: nine), each cloud node
 * with one of its cells 1 to that many (covered or not, DS:6341) on that cell is tried (7fd8:10d9): taken, its rounds are 0xff (a
 * node matched by two cells is tried twice). The screen is centred on the spell's cell (margin 3, dir 8) after each such cell. Then
 * queen_clouds_age(game, true) takes the marked ones away. A Blade Barrier (0x1b) and a pool (0x46) are not these terrains: never
 * dispelled. The chance uses the cell's kind by its terrain, never the node's. */
static bool dispel_clouds(cok_adventure *game, uint8_t lv, int stale)
{
    const cok_data_segment *D = cok_game_rules(game)->data;
    cok_combat *combat = &game->combat;
    for (unsigned k = 0; k <= 8; ++k) {
        int8_t x = (int8_t)(game->spell_x + cok_data_s8_at(D, COK_DATA_STEP_X, k)),
               y = (int8_t)(game->spell_y + cok_data_s8_at(D, COK_DATA_STEP_Y, k));
        uint8_t occupant, terrain;
        cok_combat_cell(combat, x, y, &occupant, &terrain);
        if (terrain != 0x1d && terrain != 0x1c) continue;
        unsigned cells = terrain == 0x1d ? 4 : 9;
        for (cok_combat_cloud *p = combat->clouds; p != NULL; p = p->next)
            for (unsigned i = 1; i <= cells; ++i) {
                if (dispelc_cell_x(D, p, i) != x || dispelc_cell_y(D, p, i) != y) continue;
                bool taken = false;
                if (!dispelc_taken(game, lv, p->level, stale, &taken)) return false;
                if (taken) p->age = 0xff;
            }
        if (!cok_arena_centre(game, game->spell_x, game->spell_y, 3, 8)) return false;
    }
    return queen_clouds_age(game, true);
}

/* The effects whose value may be QUEEN_STALE_LEVEL: blindness (0x21), the disease and its drain and wasting, which take the
 * disease's value (0x22, 0x2b, 0x2c), and Bestow Curse's (0x24). */
static bool stale_level_effect(uint8_t id)
{
    return id == 0x21 || id == EFFECT_DISEASE || id == 0x24 || id == 0x2b || id == 0x2c;
}

/* 7fd8:114e, Dispel Magic (0x29, 0x2e): the images flag set and the caster level (uncapped) lv. Per target t[i] (1 to the
 * count, read again at each pass; NULL: undefined), each effect node (the next one read first) whose value is not 0xff:
 * lev = value & 0x1f (kept in stale, the last one tried: the cloud walk's 10d9 reads it, DS:c7e5), a d100 at or under dispel_chance
 * removes the node (cok_effects_remove, its handler run; a removal that frees the next node is undefined). A node of the
 * computer's Cause Blindness or Bestow Curse whose level the port cannot have (QUEEN_STALE_LEVEL) stops here. A target with
 * any removed is "is affected" (kind 1, a flash). No draw for 0xff: the racial effects skip. Then in mode 5 the clouds'
 * cells (dispel_clouds, part 39f). Racial effects with 0xff, or none, draw nothing. */
static bool dispel_magic(cok_adventure *game)
{
    game->effects.rolls.images = 1;
    uint8_t lv = 0;
    if (!queen_spell_level(game, game->effects.rolls.spell, false, &lv)) return false;
    int stale = -1;
    for (unsigned i = 1; i <= game->spell_target_count; ++i) {
        cok_character *t = game->spell_targets[i];
        if (t == NULL) return undefined(game, "dqk 7fd8:114e reads a NULL target's effects (DS:c5df)");
        bool removed = false;
        for (cok_effect *node = t->effects; node != NULL;) {
            cok_effect *next = node->next;
            if (node->value != 0xff) {
                if (node->value == QUEEN_STALE_LEVEL && stale_level_effect(node->id))
                    return undefined(game, "dqk 7fd8:114e reads the level of an effect the computer's Cause Blindness, "
                                           "Cause Disease or Bestow Curse left, which 177e:1900 took from the address the "
                                           "game was loaded at");
                uint8_t lev = node->value & 0x1f;
                stale = lev;
                if (cok_dice(&game->vm.seed, 1, 100) <= dispel_chance(lv, lev)) {
                    if (!cok_effects_remove(&game->effects, t, node, node->id)) return cok_adventure_effect_failed(game);
                    removed = true;
                    if (!listed_effect(t, next))
                        return undefined(game, "dqk 7fd8:1232 reads the next effect from the one a removal freed");
                }
            }
            node = next;
        }
        if (removed && !cok_arena_flash(game, t, 1, "is affected")) return false;
    }
    return game->vm.mode != 5 || dispel_clouds(game, lv, stale);
}

/* 7fd8:24f0, Dimension Door (0x53): the caster is erased from its cell and placed at the aimed cell (spell_x, spell_y).
 * The placement's result is ignored, as the original's: where another stands there the caster is left off the map
 * (queen_commands' undo does the same). A placement that reads or writes outside its tables (cok_combat_place false:
 * the footprints or the terrain past their tables) is undefined, as queen_commands' undo stops there. The screen is
 * centred on the caster's cell (margin 0, dir 8), and "teleports" is said on row 10, waited (one draw). No effect, no save. */
static bool dimension_door(cok_adventure *game)
{
    cok_combat *combat = &game->combat;
    cok_character *c = caster_member(game);
    if (c == NULL) return undefined(game, "the caster is read through NULL with no character selected (DS:ad67, 24f0)");
    if (!cok_arena_erase(game, 0, 0, cok_combat_index(combat, c->record))) return false;
    bool placed = false;
    if (!cok_combat_place(combat, game->vm.mode, c, cok_game_rules(game), (uint8_t)game->spell_x, (uint8_t)game->spell_y,
                          false, &placed))
        return undefined(game, "a combatant put at the spell's cell reads or writes outside its tables (dqk 5837:10bd, 24f0)");
    if (!cok_arena_centre(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record), 0, 8)) return false;
    return cok_arena_say(game, c, "teleports", 10, true);
}

/* The effect of a flame: 0x32 (Hot) or 0x36 (Cold) "is Protected" (kind 0, unsaved), then 0x70 (the gets-zapped effect)
 * silently, each for the spell's duration (101b before each add). */
static bool flame(cok_adventure *game, uint8_t id)
{
    cok_character *c = caster_member(game);
    if (c == NULL) return undefined(game, "the caster is read through NULL with no character selected (DS:ad67, 26b4)");
    uint16_t minutes = 0;
    if (!queen_spell_duration(game, 0x55, &minutes)) return false;
    if (!cok_cast_add_effect(game, c, id, minutes, 0, false, 0, false, "is Protected")) return false;
    if (!queen_spell_duration(game, 0x55, &minutes)) return false;
    return cok_cast_add_effect(game, c, 0x70, minutes, 0, false, 0, false, "");
}

/* 7fd8:26b4, Fire Shield (0x55): in mode 5 a computer member (+0x18c) takes its flame by a d2 (one draw, 0 Hot, 1 Cold);
 * else "Flame type: " on the bar, Hot or Cold (Escape, or any other key, asks "Abort Spell": Yes ends the spell silently,
 * No asks the flame again). Keys running out ends the run (the next read). Hot underwater (var 0x3c) is refused with
 * "That has no effect underwater!" (row 10 of the bar) and the spell is gone. Else flame. The gets-zapped effect 0x70's
 * handler (78e4:1b39, a melee hit on the holder) is queen_effect.c's fire shield (part 37a). */
static bool fire_shield(cok_adventure *game)
{
    static const char *const flames[] = {"Hot", "Cold"};
    for (;;) {
        uint8_t *caster = NULL;
        if (game->vm.mode == 5) {
            caster = caster_record(game, "the caster is read through NULL with no character selected (DS:ad67, 26b4)");
            if (caster == NULL) return false;
        }
        int choice;
        if (caster != NULL && caster[0x18c] != 0) {
            choice = (int)cok_dice(&game->vm.seed, 1, 2) - 1;
        } else {
            choice = queen_bar_menu(game, "Flame type: ", flames, 2, false);
            if (choice < 0) return true; /* the keys ran out: the turn not ended */
        }
        if (choice == 0 || choice == 1) {
            if (choice == 0 && cok_ecl_var(&game->vm, COK_VAR_RECORD_EFFECT) != 0) {
                queen_bar_message(game, "That has no effect underwater!");
                return true;
            }
            return flame(game, choice == 0 ? 0x32 : 0x36);
        }
        int answer = queen_yes_no(game, "Abort Spell");
        if (answer < 0) return true; /* the keys ran out: the turn not ended */
        if (answer == 1) return true;
    }
}

/* 46d: the camp's spells with no handler before this part (Friends 7fd8:04cd, Slow Poison 0778, Strength 0c83, Neutralize
 * Poison 1e5d, Raise Dead 219f, Restoration 2ccc, Resurrection 2f60). Each is cast in camp or by the adventure's Cast; no
 * routine tests the mode. t is the first target (queen_first_target) where one is read. The status is the word +0x64, the
 * record's active byte +0x18b, hit points +0x198 and the maximum +0x89. */
enum {
    RAISE_EFFECT_POISON = 0x37,        /* the poison's mark: cured by Neutralize, removed by a raise */
    RAISE_EFFECT_POISON_DEATH = 0x16,  /* "dies from poison"; its routine removes the first 0x0f */
    RAISE_EFFECT_POISON_DAMAGE = 0x0f, /* a point of damage every ten minutes */
    RAISE_EFFECT_STRENGTH = 0x26,      /* Strength's raised strength, its value r + 100 */
    RAISE_STATUS_OK = 0,
    RAISE_STATUS_ANIMATED = 1,
    RAISE_STATUS_DEAD = 6,
    RAISE_RACE_SILVANESTI = 0,         /* the two elves; 2 is the half-elf, 6 the human */
    RAISE_RACE_QUALINESTI = 1,
    RAISE_SPELL_FRIENDS = 0x0e,
    RAISE_SPELL_SLOW_POISON = 0x1a,
    RAISE_SPELL_STRENGTH = 0x23,
};

/* A raise (Raise Dead, Resurrection): the base constitution above 0 and a race that is no elf (the word +0x58: 0 Silvanesti,
 * 1 Qualinesti; the half-elf, 2, and all the others are raised). */
static bool raise_may_restore(cok_adventure *game, const cok_character *t)
{
    const cok_rules *R = cok_game_rules(game);
    if (cok_field_u8_at(R->character, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION) == 0) return false;
    unsigned race = cok_combat_field_word(R, t->record, COK_FIELD_RACE);
    return race != RAISE_RACE_SILVANESTI && race != RAISE_RACE_QUALINESTI;
}

/* 8bcc:0e9c for Restoration: the experience class k needs at level (a byte); a class with no row is undefined. */
static bool raise_experience(cok_adventure *game, const uint8_t *r, unsigned level, unsigned k, int32_t *xp)
{
    char error[200];
    if (cok_queen_experience(cok_game_rules(game), r, level, k, xp, error, sizeof error)) return true;
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s (dqk 7fd8:2d6a, 8bcc:0e9c)", error);
    return false;
}

/* 7fd8:04cd, Friends (0x0e; mage 1, self): the dice first, 2d4 (148f:1968), then the effect with that value for its
 * duration, on remove, "is friendly" (the spell's apply). The selected member's charisma is then recomputed (stat 5,
 * 148f:1dfc). The end of the effect recomputes it again (queen_effect.c's remove). */
static bool raise_friends(cok_adventure *game)
{
    uint8_t value = cok_dice(&game->vm.seed, 2, 4);
    if (!queen_spell_apply(game, RAISE_SPELL_FRIENDS, value, true, 0, 0, "is friendly")) return false;
    cok_character *c = caster_member(game);
    if (c == NULL) return undefined(game, "the selected member is read through NULL (DS:ad67, 04cd)");
    return cok_effects_ability(&game->effects, c, COK_SCORE_CHARISMA) || cok_adventure_effect_failed(game);
}

/* 7fd8:0778, Slow Poison (0x1a; cleric 2, one). An animated target (status 1) is dropped from the targets: nothing said. A
 * target without the poison (0x37) is left alone. Else the hit points of 0 become 1, the status is 0 and the target active,
 * whatever it was (dead too); the spell's apply with value 0xff and on remove ("is affected": 0x16 for 3780
 * minutes; its run-out in camp kills nobody, as its routine 78e4:0337 does nothing on a removal), then the poison's damage 0x0f for ten minutes, added raw, last in the chain (no event 9). */
static bool raise_slow_poison(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    if (cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == RAISE_STATUS_ANIMATED) {
        game->spell_targets[1] = NULL;
        return true;
    }
    if (cok_character_find_effect(t, RAISE_EFFECT_POISON) == NULL) return true;
    if (cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 0) cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 1);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, RAISE_STATUS_OK);
    cok_field_set8(L, t->record, COK_FIELD_ACTIVE, 1);
    if (!queen_spell_apply(game, RAISE_SPELL_SLOW_POISON, 0xff, true, 0, 0, "is affected")) return false;
    return queen_add_raw(game, t, RAISE_EFFECT_POISON_DAMAGE, 10, 0xff, true);
}

/* 7fd8:0c83, Strength (0x23; mage 2, one). The die by the classes (level bytes +0xa5 + class: 0 cleric, 1 knight, 2 fighter,
 * 3 paladin, 4 ranger, 5 mage, 6 thief): a mage rolls 1d4, a cleric or thief 1d6, a knight, fighter, paladin or ranger 1d8,
 * each that applies in that order, the last one rolled counting. No class at all: the die is never set (undefined).
 * Strength is the current one plus the die; above 18, a fighter-type (levels 1 to 4) gets the exceptional strength
 * (current +0x84 plus 10 a point over 18, at most 100) and the strength is 18. The base strength is raised by enlarges
 * (148f:1c87), else nothing is said and nothing changes. Then the effect 0x26 is added for 60 minutes at a caster's level,
 * value die + 100 (the original's: a value of 101 reads back as 18/100, effect.c's strength), on remove, and the strength
 * recomputed (stat 0). Nothing is said. */
static bool raise_strength(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    uint8_t *r = t->record;
    unsigned level[7];
    for (unsigned k = 0; k < 7; ++k) level[k] = cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, k);
    bool fighter = level[1] > 0 || level[2] > 0 || level[3] > 0 || level[4] > 0;
    bool set = false;
    uint8_t die = 0;
    if (level[5] > 0) {
        die = cok_dice(&game->vm.seed, 1, 4);
        set = true;
    }
    if (level[0] > 0 || level[6] > 0) {
        die = cok_dice(&game->vm.seed, 1, 6);
        set = true;
    }
    if (fighter) {
        die = cok_dice(&game->vm.seed, 1, 8);
        set = true;
    }
    if (!set) return undefined(game, "dqk 7fd8:0c83, [bp-3]: the strength's die is never set (no class level)");
    unsigned str = cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) + die;
    unsigned exc = 0;
    if (str > 18) {
        if (fighter) {
            unsigned e = cok_field_u8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL) + (str - 18) * 10;
            exc = e > 100 ? 100 : e;
        }
        str = 18;
    }
    uint8_t value = 0;
    if (!enlarges(game, t, (uint8_t)str, (uint8_t)exc, &value)) return true;
    uint16_t minutes = 0;
    if (!queen_spell_duration(game, RAISE_SPELL_STRENGTH, &minutes)) return false;
    if (!queen_add_raw(game, t, RAISE_EFFECT_STRENGTH, minutes, (uint8_t)(die + 100), true)) return false;
    return cok_effects_ability(&game->effects, t, COK_SCORE_STRENGTH) || cok_adventure_effect_failed(game);
}

/* 7fd8:1e5d, Neutralize Poison (0x43 and 0x6b; cleric 4, druid 3, one). An animated target is dropped from the targets
 * (nothing said). A target without the poison (0x37) is "is unaffected" (one draw). Else the hit points of 0 become 1; the
 * curing flag is set while the poison's effects 0x37, 0x16 and 0x0f are removed in that order (0x16's own routine removes
 * the first 0x0f and leaves the flag clear), then "is unpoisoned"; the target active, status 0. */
static bool raise_neutralize(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    if (cok_combat_field_word(R, t->record, COK_FIELD_STATUS) == RAISE_STATUS_ANIMATED) {
        game->spell_targets[1] = NULL;
        return true;
    }
    if (cok_character_find_effect(t, RAISE_EFFECT_POISON) == NULL) return cok_arena_say(game, t, "is unaffected", 10, true);
    if (cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) == 0) cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 1);
    game->effects.rolls.curing = 1;
    if (!remove_first(game, t, RAISE_EFFECT_POISON) || !remove_first(game, t, RAISE_EFFECT_POISON_DEATH) ||
        !remove_first(game, t, RAISE_EFFECT_POISON_DAMAGE))
        return false;
    game->effects.rolls.curing = 0;
    if (!cok_arena_say(game, t, "is unpoisoned", 10, true)) return false;
    cok_field_set8(L, t->record, COK_FIELD_ACTIVE, 1);
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, RAISE_STATUS_OK);
    return true;
}

/* 7fd8:219f, Raise Dead (0x4b; cleric 5, one). Only a dead (6) or animated (1) target with the raise's constitution and race
 * (raise_may_restore) is raised; any other is left as it is, nothing said and no draw. Else the poison (0x37) is removed
 * under the curing flag, the status is 0 and the target active, the base constitution is one less, the hit points are
 * recomputed for it (stat 4: the most falls with it), and the hit points are 1 (after the recompute), "is raised". */
static bool raise_dead(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    unsigned status = cok_combat_field_word(R, t->record, COK_FIELD_STATUS);
    if ((status != RAISE_STATUS_DEAD && status != RAISE_STATUS_ANIMATED) || !raise_may_restore(game, t)) return true;
    game->effects.rolls.curing = 1;
    if (!remove_first(game, t, RAISE_EFFECT_POISON)) return false;
    game->effects.rolls.curing = 0;
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, RAISE_STATUS_OK);
    cok_field_set8(L, t->record, COK_FIELD_ACTIVE, 1);
    uint8_t con = cok_field_u8_at(L, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION);
    cok_field_set8_at(L, t->record, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, (uint8_t)(con - 1));
    if (!cok_effects_ability(&game->effects, t, COK_SCORE_CONSTITUTION)) return cok_adventure_effect_failed(game);
    cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, 1);
    return cok_arena_say(game, t, "is raised", 10, true);
}

/* 7fd8:2f60, Resurrection (0x69; cleric 7, one). Only a dead (6) target with the raise's constitution and race is raised:
 * the poison (0x37) removed (no curing flag: its routine is empty), status 0, active, hit points the most (+0x89), "is
 * resurrected". The constitution keeps its value. */
static bool raise_resurrection(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    if (cok_combat_field_word(R, t->record, COK_FIELD_STATUS) != RAISE_STATUS_DEAD || !raise_may_restore(game, t)) return true;
    if (!remove_first(game, t, RAISE_EFFECT_POISON)) return false;
    cok_combat_set_field_word(R, t->record, COK_FIELD_STATUS, RAISE_STATUS_OK);
    cok_field_set8(L, t->record, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, t->record, COK_FIELD_HIT_POINTS, cok_field_u8(L, t->record, COK_FIELD_MAX_HIT_POINTS));
    return cok_arena_say(game, t, "is resurrected", 10, true);
}

/* 7fd8:2ccc, Restoration (0x66; cleric 7, one). A drained level back, with no status test (the dead get it too) and nothing
 * said. classes is the count of the classes with a level before a drain (+0x9e + k); lost sums the levels still missing (a
 * byte). For each class with a level under its undrained one, the experience of its next level (8bcc:0e9c) is compared
 * signed: the least, the later class on a tie, is best. Of best: where the maximum is under the undrained maximum (+0xbe),
 * gain = (undrained - maximum) / lost (a byte; 0 lost is a divide error, undefined), and the constitution's hit points (the
 * class's, 177e:20ce, divided by classes, signed, 0 at the table's top 640a) are taken off the base (a constitution
 * under 3 or over 19 leaves 20ce's local unset, undefined: the original took 7 from the stack, measured): hit points and maximum
 * gain, base hit points gain less the constitution. Then best's level goes up (8bcc:07f1), and the experience is the
 * undrained one when one level was lost and the experience is below it, else least. The may-train state (177e:1fe5) is set
 * whatever was lost. Mutants: the classes count's test, need's tie, the lost == 1 test. */
static bool raise_restoration(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    const cok_rules *R = cok_game_rules(game);
    const cok_character_layout *L = R->character;
    uint8_t *r = t->record;
    unsigned classes = 0;
    for (unsigned k = 0; k < 7; ++k)
        if (cok_field_u8_at(L, r, COK_FIELD_UNDRAINED_LEVEL, k) > 0) ++classes;
    uint8_t lost = 0;
    int best = -1;
    int32_t least = 0x7fffffff;
    for (unsigned k = 0; k < 7; ++k) {
        uint8_t level = cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, k);
        uint8_t undrained = cok_field_u8_at(L, r, COK_FIELD_UNDRAINED_LEVEL, k);
        if (level >= undrained) continue;
        lost = (uint8_t)(lost + (uint8_t)(undrained - level));
        int32_t need = 0;
        if (!raise_experience(game, r, (uint8_t)(level + 1), k, &need)) return false;
        if (need <= least) {
            least = need;
            best = (int)k;
        }
    }
    if (best >= 0) {
        unsigned b = (unsigned)best;
        uint8_t level = cok_field_u8_at(L, r, COK_FIELD_CLASS_LEVEL, b);
        uint8_t most = cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS);
        uint8_t undrained_most = cok_field_u8(L, r, COK_FIELD_UNDRAINED_MAX_HIT_POINTS);
        if (most < undrained_most) {
            if (lost == 0) return undefined(game, "dqk 7fd8:2de5: the levels lost wrap to 0 (256), a divide error");
            uint8_t gain = (uint8_t)((uint8_t)(undrained_most - most) / lost);
            int con = 0;
            if (level + 1 < cok_data_held(R->data, 0x640a + (long)b)) {
                uint8_t score = cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_CONSTITUTION);
                if (score < 3 || score > 19)
                    return undefined(game, "dqk 7fd8:2e0c, 177e:20ce [bp-1]: a constitution under 3 or over 19 sets no hit points");
                int8_t c = cok_queen_constitution(R, r, b);
                con = (int)c / (int)classes;
            }
            uint8_t hp = cok_field_u8(L, r, COK_FIELD_HIT_POINTS);
            uint8_t base = cok_field_u8(L, r, COK_FIELD_BASE_HIT_POINTS);
            cok_field_set8(L, r, COK_FIELD_HIT_POINTS, (uint8_t)(hp + gain));
            cok_field_set8(L, r, COK_FIELD_BASE_HIT_POINTS, (uint8_t)(base + gain - con));
            cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, (uint8_t)(most + gain));
        }
        cok_field_add8_at(L, r, COK_FIELD_CLASS_LEVEL, b, 1);
        if (!queen_levels(game, t)) return false;
        int32_t experience = (int32_t)cok_field_u32(L, r, COK_FIELD_EXPERIENCE);
        int32_t undrained_experience = (int32_t)cok_field_u32(L, r, COK_FIELD_UNDRAINED_EXPERIENCE);
        bool back = lost == 1 && experience < undrained_experience;
        cok_field_set32(L, r, COK_FIELD_EXPERIENCE, (uint32_t)(back ? undrained_experience : least));
    }
    bool may = false;
    char error[300];
    if (!cok_queen_may_train(R, r, &may, error, sizeof error)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s (dqk 7fd8:2ea9, 177e:1fe5)", error);
        return false;
    }
    cok_field_set8(L, r, COK_FIELD_MAY_TRAIN, may);
    return true;
}

/* part 50a, the items' spells (Use an item, 86b8:2175; the handlers 7fd8:1bf9, 1c9a, 1d57, 1d97, 1e05 and 2c6e): the potions
 * Speed (0x7f), Giant Strength (0x80), Healing (0x83), Youth (0x84), the Wand of Magic Missiles (0x86) and Extra Healing (0x89).
 * queen_view.c maps an item's spell 0x39 to 0x63 onto these ids. Dice are cok_dice unless said. */

/* 7fd8:1bf9, Speed (0x7f): the first target's effect 0x2a is cured ("is Cured"); with none, the spell's apply "is Speedy". */
static bool use_speed(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    bool cured = false;
    if (!queen_cure(game, t, 0x2a, &cured)) return false;
    if (cured) return true;
    return queen_spell_apply(game, 0x7f, 0, false, 0, 0, "is Speedy");
}

/* 7fd8:1c9a, Giant Strength (0x80): the first target's strength raised to 21 (enlarges with 0x15, base below it): "is
 * stronger" (row 10, waited), then effect 0x71 for 1d4 * 10 + 40 minutes with the value 121 (queen_add_raw, on remove) and
 * the strength recomputed. Not raised: undefined, the value an unset local (7fd8:1cdd). */
static bool use_giant_strength(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    uint8_t value = 0;
    if (!enlarges(game, t, 0x15, 0, &value))
        return undefined(game, "dqk 7fd8:1cdd (a strength not raised: the value is an unset local)");
    if (!cok_arena_say(game, t, "is stronger", 10, true)) return false;
    uint16_t minutes = (uint16_t)(cok_dice(&game->vm.seed, 1, 4) * 10 + 40);
    if (!queen_add_raw(game, t, 0x71, minutes, value, true)) return false;
    return cok_effects_ability(&game->effects, t, 0) || cok_adventure_effect_failed(game);
}

/* 7fd8:1d57 and 2c6e, Healing (0x83) and Extra Healing (0x89): 2d4 + 2 hit points to the first target (cok_effects_heal,
 * not only the hurt); "is Healed" (cok_arena_flash) where the heal reports one, which is also at full hit points (148f:25f7). */
static bool use_heal(cok_adventure *game)
{
    cok_character *t = queen_first_target(game);
    if (t == NULL) return false;
    uint8_t amount = (uint8_t)(cok_dice(&game->vm.seed, 2, 4) + 2);
    bool healed = false;
    if (!cok_effects_heal(&game->effects, t, amount, false, &healed)) return cok_adventure_effect_failed(game);
    return !healed || cok_arena_flash(game, t, 1, "is Healed");
}

/* 7fd8:1d97, Elixir of Youth (0x84): the SELECTED member's age (+0x52 word) less 1d4 + 1 (the target picked is not the one
 * made younger). Below 18 (unsigned) it is 18, "is now 18 years old"; else "becomes younger" (row 10, waited). */
static bool use_youth(cok_adventure *game)
{
    cok_character *c = caster_member(game);
    if (c == NULL) return undefined(game, "the selected member is read through NULL (DS:ad67, 1d97)");
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *r = c->record;
    uint16_t age = (uint16_t)(cok_field_u16(L, r, COK_FIELD_AGE) - (cok_dice(&game->vm.seed, 1, 4) + 1));
    if (age < 18) {
        cok_field_set16(L, r, COK_FIELD_AGE, 18);
        return cok_arena_say(game, c, "is now 18 years old", 10, true);
    }
    cok_field_set16(L, r, COK_FIELD_AGE, age);
    return cok_arena_say(game, c, "becomes younger", 10, true);
}

/* 7fd8:1e05, the Wand of Magic Missiles (0x86): the apply with no text, 2d4 + 2 of type 8 (the dice kept in rolls.dice). */
static bool use_wand(cok_adventure *game)
{
    uint8_t amount = (uint8_t)(cok_dice_count(&game->vm.seed, 2, 4, &game->effects.rolls.dice) + 2);
    return queen_spell_apply(game, 0x86, 0, false, amount, 8, "");
}

queen_spell_fn *queen_band_c_handler(uint8_t id)
{
    switch (id) {
    /* c1: the holds and charms (849a:1e0d; 7fd8:06e9, 2fd4, 2396, 23c5, 022a, 2b3a, 0813) */
    case 0x17:
    case 0x31:
    case 0x5e: return hold;
    case 0x6c: return hold_animal;
    case 0x4f: return faerie_fire;
    case 0x51: return charm_monsters;
    case 0x0a:
    case 0x3f: return charm_person;
    case 0x60: return charm_mammal;
    case 0x1b: return snake_charm;

    /* c3: Fumble 0x56 (7fd8:27ef), Feeblemind 0x5d (2a48) */
    case 0x56: return fumble;
    case 0x5d: return feeblemind;

    /* c4: Haste 0x30 (175a), Slow 0x37 (1b11) and 163f; Enlarge 0x0c (02e8); Reduce 0x0d (0438) */
    case 0x30: return haste;
    case 0x37: return slow;
    case 0x0c: return enlarge;
    case 0x0d: return reduce;

    /* c5: Spiritual Hammer 0x1c (08e3); Remove Curse 0x2b 0x3d 0x59 (13ef) */
    case 0x1c: return spiritual_hammer;
    case 0x2b:
    case 0x3d:
    case 0x59: return remove_curse;

    /* c6: the cures and the computer-only spells (queen_band_c.c's c6 section) */
    case 0x24: return heal;
    case 0x27:
    case 0x6a: return cure_disease_spell;
    case 0x46: return sticks;
    case 0x28: return cause_disease;
    case 0x44: return poison;
    case 0x38: return harm;
    case 0x4c: return slay_living;

    /* c7: Dispel Magic 0x29 0x2e (114e, 10d9); Dimension Door 0x53 (24f0); Fire Shield 0x55 (26b4) */
    case 0x29:
    case 0x2e: return dispel_magic;
    case 0x53: return dimension_door;
    case 0x55: return fire_shield;

    /* 46d: the camp's spells with no handler before (the block above): Friends, Slow Poison, Strength, Neutralize Poison,
     * Raise Dead, Resurrection, Restoration */
    case 0x0e: return raise_friends;
    case 0x1a: return raise_slow_poison;
    case 0x23: return raise_strength;
    case 0x43:
    case 0x6b: return raise_neutralize;
    case 0x4b: return raise_dead;
    case 0x69: return raise_resurrection;
    case 0x66: return raise_restoration;

    /* part 50a: the items' spells (Use an item): Speed 0x7f, Giant Strength 0x80, Healing 0x83, Youth 0x84, the Wand 0x86,
     * Extra Healing 0x89 */
    case 0x7f: return use_speed;
    case 0x80: return use_giant_strength;
    case 0x83:
    case 0x89: return use_heal;
    case 0x84: return use_youth;
    case 0x86: return use_wand;

    default: return NULL;
    }
}
