#include "cast.h"

#include "ai.h"
#include "arena.h"
#include "attack.h"
#include "camp.h"
#include "cloud.h"
#include "command.h"
#include "magic.h"
#include "round.h"
#include "step.h"
#include "train.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* A cast in progress: the caster (DS:6096), the spell, whether the
 * computer picks its targets (5b04:1415's flag), and the target list the
 * target routine fills (game->spell_targets from 1, DS:6fe7 + 4i, and its
 * count, DS:6fea), whose entries handlers may clear. */
typedef struct {
    cok_adventure *game;
    cok_character *caster;
    uint8_t spell;
    uint8_t frame; /* The low byte of 5b04:1415's BP. */
    bool ai;
    /* The caster was shown when its flight ended (6beb:06ef): the stack
     * then holds what drawing it back left, which the cone reads. */
    bool shown;
    /* A monster breathes (cok_cast_breath) rather than casts. */
    bool breath;
    cok_character **targets;
    /* The spell's entry in the game's handler table, for the constants
     * its handler takes (NULL for a breath). */
    const cok_rules_cast *entry;
} cast;

/* A named spell's or effect's id in the game (spells.h), for code that has
 * the game. */
#define SPELL(name) cok_spell_id(cok_game_rules(game), COK_SPELL_##name)
#define EFFECT(name) cok_effect_id(cok_game_rules(game), COK_EFFECT_##name)
#define IS_SPELL(id, name) cok_spell_is(cok_game_rules(game), id, COK_SPELL_##name)
#define IS_EFFECT(id, name) cok_effect_is(cok_game_rules(game), id, COK_EFFECT_##name)
#define FIND_EFFECT(c, name) cok_character_find_named(c, cok_game_rules(game), COK_EFFECT_##name)

/* Byte column of the spell table (DS:31b3, 16 bytes an id): 2 range, 4 and
 * 5 the duration, 7 how it is targeted outside combat, 8 and 9 the saving
 * throw, 10 the effect it adds. */
static uint8_t spell_byte(const cok_adventure *game, uint8_t spell, unsigned column)
{
    const cok_data_segment *D = cok_game_rules(game)->data;
    uint8_t byte = 0;
    cok_data_byte(D, (uint16_t)cok_data_offset2(D, COK_DATA_SPELLS, spell, column), &byte);
    return byte;
}

static cok_character *member_of(cok_adventure *game, const uint8_t *record)
{
    size_t i = cok_party_index(&game->party, record);
    return i < game->party.count ? game->party.members[i] : NULL;
}

/* A spell effect could not be carried out: say why and end the run. */
static bool effect_failed(cok_adventure *game)
{
    return cok_adventure_effect_failed(game);
}

static bool undefined(cok_adventure *game, const char *what)
{
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", what);
    return false;
}

/* What the port does not know, though the original does it the same way
 * each time. */
static bool unported(cok_adventure *game, const char *what)
{
    cok_adventure_fail(game, COK_ECL_EFFECT_FAILED, "%s", what);
    return false;
}

/* The dice (60f4:1216). */
static uint8_t roll(cok_adventure *game, uint8_t count, uint8_t sides)
{
    return cok_dice(&game->vm.seed, count, sides);
}

/* 6346:0d20 on c, ending the run where it fails. */
static bool recompute(cok_adventure *game, cok_character *c)
{
    char error[300];
    if (cok_character_stats(c, cok_game_rules(game), &game->item_types, error, sizeof error))
        return true;
    return undefined(game, error);
}

static bool level_of(cok_adventure *game, uint8_t spell, uint8_t *level)
{
    return cok_effects_caster_level(&game->effects, spell, level) || effect_failed(game);
}

bool cok_cast_duration(cok_adventure *game, uint8_t spell, uint16_t *minutes)
{
    const cok_rules_spells *S = &cok_game_rules(game)->spells;
    for (unsigned i = 0; i < S->duration_count; ++i) {
        const cok_rules_duration *d = &S->durations[i];
        if (d->spell != spell) continue;
        switch (d->rule) {
        case COK_DURATION_FIXED: *minutes = d->minutes; return true;
        case COK_DURATION_D6_TENS: *minutes = (uint16_t)(roll(game, 1, 6) * 10); return true;
        case COK_DURATION_5D4: *minutes = roll(game, 5, 4); return true;
        case COK_DURATION_D4_TENS_40:
            *minutes = (uint16_t)(roll(game, 1, 4) * 10 + 40);
            return true;
        case COK_DURATION_INVISIBLE:
            if (game->vm.mode == 5)
                *minutes = (uint16_t)(roll(game, 2, 10) * 10);
            else
                *minutes = (uint16_t)((roll(game, 1, 10) + 10) * 10);
            return true;
        default: break;
        }
    }
    uint8_t level;
    if (!level_of(game, spell, &level)) return false;
    *minutes = (uint16_t)(level * spell_byte(game, spell, 5) + spell_byte(game, spell, 4));
    return true;
}

/* Say text about c and wait (6346:1883 on row 10): in combat in the side
 * panel, cleared after. */
static void say(cok_adventure *game, cok_character *c, const char *text)
{
    cok_arena_say(game, c, text, 10, true);
}

/* Say text about c with a flash on it (6346:228c, kind 1), not cleared;
 * outside combat as say. */
static bool flash(cok_adventure *game, cok_character *c, const char *text)
{
    return cok_arena_flash(game, c, 1, text);
}

/* The rolls and effects of effect.h, ending the run when they fail. */

static bool save(cok_adventure *game, cok_character *c, uint8_t type, bool *made)
{
    return cok_effects_save(&game->effects, c, type, 0, made) || effect_failed(game);
}

static bool dispatch(cok_adventure *game, cok_character *c, uint8_t event)
{
    return cok_effects_dispatch(&game->effects, c, event) || effect_failed(game);
}

static bool remove_effect(cok_adventure *game, cok_character *c, cok_effect *effect, uint8_t id)
{
    return cok_effects_remove(&game->effects, c, effect, id) || effect_failed(game);
}

static bool ability(cok_adventure *game, cok_character *c, unsigned stat)
{
    return cok_effects_ability(&game->effects, c, stat) || effect_failed(game);
}

static bool add_raw(cok_adventure *game, cok_character *c, uint8_t id, uint16_t minutes,
                    uint8_t value, bool on_remove)
{
    if (cok_character_add_effect(c, id, minutes, value, on_remove) != NULL) return true;
    return undefined(game, "out of memory adding a spell's effect");
}

/* 60f4:14b7: if c has effect id, say it "is Cured" and remove it. */
static bool cure(cok_adventure *game, cok_character *c, uint8_t id, bool *cured)
{
    cok_effect *effect = cok_character_find_effect(c, id);
    *cured = effect != NULL;
    if (effect == NULL) return true;
    say(game, c, cok_game_rules(game)->casting.cured);
    return remove_effect(game, c, effect, id);
}

/* 6346:25f9: say how far c was healed, and redraw the party list. */
static void healed(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    const uint8_t *r = c->record;
    say(game, c,
        cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS)
            ? "is fully healed"
            : "is partially healed");
    if (game->vm.mode != 5) cok_adventure_party(game);
}

/* 60f4:20f7: add effect id to c unless its effects or magic resistance,
 * on event 9, cancel the effect pending (DS:6b2f), or c saved against one
 * with a save of kind 1; then it "is Unaffected". An effect of the id with
 * time left is removed first; permanent ones stay, and the new one is
 * added after them. Then text, if any, is said. */
bool cok_cast_add_effect(cok_adventure *game, cok_character *c, uint8_t id, uint16_t minutes,
                         uint8_t value, bool on_remove, uint8_t save_kind, bool saved,
                         const char *text)
{
    cok_rolls *r = &game->effects.rolls;
    r->pending = id;
    /* Event 9 can turn the effect on another (0x47). */
    if (!cok_effects_dispatch_at(&game->effects, &c, 9)) return effect_failed(game);
    if (r->pending == 0 || (saved && save_kind == 1)) {
        say(game, c, cok_game_rules(game)->effects.unaffected); /* dkk 638c:1f86: DS:1d0f */
        return true;
    }
    cok_effect *old = cok_character_find_effect(c, id);
    if (old != NULL && old->duration > 0 && !remove_effect(game, c, old, id)) return false;
    if (!add_raw(game, c, id, minutes, value, on_remove)) return false;
    if (text[0] == '\0') return true;
    /* 6346:228c, kind 1, then 6346:196a: in combat a flash on c, the view
     * centred on it unless shown whole; outside it said with a pause. */
    if (!cok_arena_flash(game, c, 1, text)) return false;
    cok_arena_clear_text(game);
    return true;
}

void cok_cast_forget(cok_adventure *game, const cok_character *gone)
{
    for (size_t i = 1; i <= COK_PARTY_RECORDS; ++i)
        if (game->spell_targets[i] == gone) game->spell_targets[i] = &cok_arena_freed;
    for (size_t i = 1; i <= 20; ++i)
        if (game->combat.exploding[i] == gone) game->combat.exploding[i] = &cok_arena_freed;
    /* Dark Queen's pending lists (queen_lists.c, part 39a; Champions and Death Knights leave them NULL). */
    for (size_t l = 0; l < 3; ++l)
        for (size_t k = 1; k <= 20; ++k)
            if (game->combat.throes[l][k] == gone) game->combat.throes[l][k] = &cok_arena_freed;
}

cok_arena_reachable cok_cast_reachable(const cok_adventure *game)
{
    const cok_combat *k = &game->combat;
    cok_arena_reachable also = {{k->exploding[1], k->exploding[8], k->exploding[15]}, {NULL}};
    for (unsigned j = 0; j < 10; ++j) also.targets[j] = game->spell_targets[1 + 7 * j];
    return also;
}

bool cok_cast_lose_spell(cok_adventure *game, cok_character *c)
{
    if (c->combat == NULL)
        return undefined(game, "a record with no combat record loses its spell through NULL "
                               "(6346:161b)");
    if (!cok_arena_say(game, c, cok_game_rules(game)->casting.lost_spell, 12, true)) return false;
    cok_combat_forget(cok_game_rules(game), c->record, c->combat->spell);
    cok_combat_end_turn(c);
    return true;
}

bool cok_cast_damage(cok_adventure *game, cok_character *c, uint8_t amount, uint8_t save_kind,
                     bool saved)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *r = &game->effects.rolls;
    bool combat = game->vm.mode == 5;
    r->amount = amount;
    /* Event 6 can turn the damage on another (0x47). */
    if (!cok_effects_dispatch_at(&game->effects, &c, 6)) return effect_failed(game);
    uint8_t *record = c->record;
    if (saved) {
        if (save_kind == 1) r->amount = 0;
        else if (save_kind == 2) r->amount = (uint8_t)(r->amount >> 1);
    } else if (!dispatch(game, c, 0x14)) {
        return false;
    }
    if (r->amount == 0 || cok_field_u8(L, record, COK_FIELD_ACTIVE) == 0) return true;
    const cok_rules_casting *K = &cok_game_rules(game)->casting;
    char text[256];
    if (r->amount == 1)
        snprintf(text, sizeof text, "%s", K->point);
    else
        snprintf(text, sizeof text, "%s%u%s", K->takes, r->amount, K->points);
    static const uint8_t from[] = {1, 2, 4, 0x10};
    for (size_t i = 0; i < sizeof from; ++i)
        if ((r->damage_type & 0xf7) == from[i]) strcat(text, K->from[i]);
    if ((r->damage_type & 8) == r->damage_type) strcat(text, K->from[4]);
    if (!combat) {
        say(game, c, text);
        cok_character_damage(record, cok_game_rules(game), r->amount);
    } else {
        /* 6346:228c kind 0, a burst, then 6346:24d7 in combat; one casting
         * that is hurt "lost a spell" and its turn. */
        if (!cok_arena_flash(game, c, 0, text)) return false;
        if (c->combat == NULL)
            return undefined(game, "a record with no combat record is read through NULL in "
                                   "combat (60f4:1f95)");
        if (!cok_combat_damage(&game->combat, c, cok_game_rules(game), r->amount, 5))
            return undefined(game, "a record on a side other than 0 or 1 (+0x18a) is counted past "
                                   "DS:6b2d (6346:24d7)");
        c->combat->may_cast = 0;
        if (c->combat->spell > 0 && !cok_cast_lose_spell(game, c)) return false;
    }
    if (cok_field_u8(L, record, COK_FIELD_ACTIVE) == 0) {
        /* dkk 638c:1c52: one whose creature flags hold the quiet bit only
         * goes down. */
        /* Dark Queen's spell report's quiet test is unverified (the spell parts, 28-29). */
        bool quiet = (cok_field_u8_at(L, record, COK_FIELD_CREATURE_FLAGS, 1) &
                      cok_game_rules(game)->fight.quiet_flag) != 0;
        snprintf(text, sizeof text, "%s%s", K->goes_down,
                 !quiet && cok_field_u8(L, record, COK_FIELD_STATUS) == 5 ? K->dying : "");
        if (!quiet && cok_field_u8(L, record, COK_FIELD_STATUS) >= 6 &&
            cok_field_u8(L, record, COK_FIELD_STATUS) <= 8)
            snprintf(text, sizeof text, "%s", K->killed);
        if (!combat) {
            say(game, c, text);
        } else {
            /* From the row after the text, then the battle's effects go
             * (60f4:1440), event 0x0d, and unless exploding the death
             * (6beb:0e08), whose stale byte is 1440's (see arena.h). */
            if (!cok_arena_say(game, c, text, (uint8_t)(game->vm.cursor.y + 1), false) ||
                !cok_combat_battle_only(game, c))
                return false;
            int stale =
                FIND_EFFECT(c, BERSERK) != NULL ? COK_ARENA_STALE_UNKNOWN : 0;
            if (!dispatch(game, c, 0x0d)) return false;
            if (cok_field_u8(L, record, COK_FIELD_ACTIVE) == 0 &&
                cok_field_u8(L, record, COK_FIELD_STATUS) != 10) {
                cok_arena_reachable also = cok_cast_reachable(game);
                if (!cok_arena_kill(game, c, stale, &also)) return false;
            } else {
                cok_adventure_wait(game, game->speed * 100u); /* 1521:0b4b */
            }
        }
    }
    if (combat)
        cok_arena_clear_text(game);
    else
        cok_camp_clear_text(game);
    return true;
}

/* The cell of record (6beb:0bcb, 0bf3), none's as command.h has it. */
static bool cell(cok_adventure *game, const cok_character *c, int8_t *x, int8_t *y)
{
    return cok_combat_cell_of(game, c != NULL ? c->record : NULL, x, y);
}

/* The listed combatants (6b30:08d8 around the spell's cell, any
 * direction, a footprint of 1) as the targets. */
static bool area(cast *cx, uint8_t radius)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    if (!cok_combat_list(combat, cok_game_rules(game), game->spell_x, game->spell_y, radius, 0xff,
                         1))
        return undefined(game, "the list of combatants around one (6b30:08d8) reads past its "
                               "tables");
    uint8_t n = combat->listed_count;
    for (uint8_t i = 1; i <= n; ++i)
        cx->targets[i] = combat->combatant[combat->listed[i].index].character;
    game->spell_target_count = n;
    game->effects.rolls.images = 1;
    return true;
}

/* 5b04:1071: for each target left in the list, a saving throw if the spell
 * has one (byte 8, of type byte 9); for a spell cast by touch (byte 2 of
 * DS:6b33 0xff) the target's stats, its event 0x0b and the caster's
 * attack roll (60f4:1062) against its armour class, a miss counting as
 * saved and leaving no damage, for this target and the next; damage of
 * type if any, and the spell's effect (byte 10) for its duration, with
 * value, or the caster level if value is 0, saying text. Each step reads
 * the target from the list again, where an effect may have turned it. */
static bool apply(cast *cx, uint8_t value, bool on_remove, uint8_t amount, uint8_t type,
                  const char *text)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_rolls *r = &game->effects.rolls;
    cok_character **t = cx->targets;
    r->damage_type = amount != 0 ? type : 0;
    uint8_t n = game->spell_target_count;
    if (n == 0) return true;
    if (value == 0 && !level_of(game, cx->spell, &value)) return false;
    uint8_t save_kind = spell_byte(game, cx->spell, 8), effect = spell_byte(game, cx->spell, 10);
    for (uint8_t i = 1; i <= n && !game->vm.abort; ++i) {
        if (t[i] == NULL) continue;
        bool saved = false;
        if (save_kind != 0 && !save(game, t[i], spell_byte(game, cx->spell, 9), &saved))
            return false;
        if (spell_byte(game, r->spell, 2) == 0xff) {
            bool hit;
            if (!recompute(game, t[i]) || !dispatch(game, t[i], 0x0b) ||
                !cok_combat_hit(game, cx->caster, t[i], cok_field_u8(L, t[i]->record, COK_FIELD_AC),
                                &hit))
                return false;
            if (!hit) {
                amount = 0;
                saved = true;
            }
        }
        if (amount != 0 && !cok_cast_damage(game, t[i], amount, save_kind, saved)) return false;
        if (effect == 0) continue;
        uint16_t minutes;
        if (!cok_cast_duration(game, cx->spell, &minutes) ||
            !cok_cast_add_effect(game, t[i], effect, minutes, value, on_remove, save_kind, saved,
                                 text))
            return false;
    }
    r->damage_type = 0;
    return true;
}

/* The first target (DS:6feb), which most handlers read through; for
 * none (in combat, a pick of no creature: Target after Manual's Exit) the
 * original reads the interrupt table at 0000:0000, and the run stops. */
static cok_character *first(cast *cx)
{
    cok_character *t = cx->targets[1];
    if (t == NULL) {
        undefined(cx->game, "the first target is read through NULL (DS:6feb)");
    } else if (t == &cok_arena_freed) {
        /* Only a list an earlier cast left (effect 0x4a's Dispel Magic). */
        undefined(cx->game, "the first target is a record freed since, read where the heap "
                            "may have put another (DS:6feb)");
        t = NULL;
    }
    return t;
}

/* 60f4:1592: whether strength and exceptional strength beat c's base ones
 * (+0x10, +0x1d), and the effect value that gives them (60f4:151a): the
 * exceptional strength + 1 at 18, else the strength + 100. */
static bool stronger(const cok_character_layout *L, const uint8_t *c, uint8_t strength,
                     uint8_t exceptional, uint8_t *value)
{
    if (!(strength > cok_field_u8_at(L, c, COK_FIELD_SCORE_BASE, COK_SCORE_STRENGTH) ||
          (strength == 18 &&
           exceptional > cok_field_u8(L, c, COK_FIELD_STRENGTH_EXCEPTIONAL_BASE))))
        return false;
    *value = (uint8_t)(strength == 18 ? exceptional + 1 : strength + 100);
    return true;
}

/* The handlers, by their address in overlay 5b04. */

typedef bool handler_fn(cast *cx);

/* What the handler says: the entry's text where the game's words are not
 * Champions' (cok_rules_cast), else own. */
static const char *words(const cast *cx, const char *own)
{
    return cx->entry != NULL && cx->entry->text != NULL ? cx->entry->text : own;
}

/* The entry's value, the constant a handler takes where the games differ
 * (cok_rules_cast), 0 with none. */
static uint8_t entry_value(const cast *cx)
{
    return cx->entry != NULL ? cx->entry->value : 0;
}

/* 1e34: keep the targets on side, then apply with text. */
static bool sided(cast *cx, uint8_t side, const char *text)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character **t = cx->targets;
    game->effects.rolls.images = 1;
    uint8_t n = game->spell_target_count;
    for (uint8_t i = 1; i <= n; ++i) {
        if (t[i] == NULL)
            return undefined(game, "a target taken off the list is read through NULL "
                                   "(5b04:1e72)");
        if (cok_field_u8(L, t[i]->record, COK_FIELD_HOSTILE) == side) {
            /* In combat Bless (dkk 5dc5:1cc6: any) leaves out an ally with
             * an enemy beside it. */
            uint8_t spell = game->effects.rolls.spell;
            if (!((cok_game_rules(game)->casting.sided_all || IS_SPELL(spell, BLESS) ||
                   IS_SPELL(spell, BLESS_POWER)) &&
                  game->vm.mode == 5))
                continue;
            uint8_t enemies;
            if (!cok_combat_enemies(game, t[i], 1, &enemies)) return false;
            if (enemies == 0) continue;
        }
        t[i] = NULL;
    }
    return apply(cx, 0, false, 0, 0, text);
}

/* 1efb, Bless: the party on the caster's side. */
static bool bless(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    return sided(cx, cok_field_u8(L, cx->caster->record, COK_FIELD_HOSTILE), "is Blessed");
}

/* 1f57, 3ddc: heal the target count d8 + bonus, and a d8 more for a
 * caster of deity 4, rolled first; with early (dkk 5dc5:4037) that d8 is
 * rolled before the targets are counted, with none too. */
static bool heal_by(cast *cx, uint8_t count, uint8_t bonus, bool early)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    bool deity = cok_field_u8(L, cx->caster->record, COK_FIELD_DEITY) == 4;
    uint8_t extra = early && deity ? roll(game, 1, 8) : 0;
    if (game->spell_target_count == 0) return true;
    if (!early && deity) extra = roll(game, 1, 8);
    uint8_t amount = (uint8_t)(roll(game, count, 8) + bonus + extra);
    cok_character *c = first(cx);
    if (c == NULL) return false;
    if (cok_character_heal(c->record, cok_game_rules(game), amount, false, game->vm.mode))
        healed(game, c);
    return true;
}

static bool heal(cast *cx, uint8_t count, uint8_t bonus)
{
    return heal_by(cx, count, bonus, false);
}

static bool cure_light(cast *cx)
{
    return heal(cx, 1, 0);
}

static bool cure_serious(cast *cx)
{
    return heal(cx, 2, 1);
}

/* dkk 4037, Cure Critical Wounds: 3d8 + 3, the deity's d8 first. */
static bool cure_critical(cast *cx)
{
    return heal_by(cx, 3, 3, true);
}

static bool affected(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is affected");
}

static bool protected(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is protected");
}

static bool cold_resistant(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is cold-resistant");
}

/* 20ab, Burning Hands: damage of the caster level, fire and magic. */
static bool burning_hands(cast *cx)
{
    uint8_t level;
    if (!level_of(cx->game, cx->game->effects.rolls.spell, &level)) return false;
    return apply(cx, 0, false, level, 9, "");
}

/* 21d7, Enlarge: a strength by the caster level (DS:4839, 483a), if better
 * than the target's base one, as effect 0x0c; 22 at levels 10 and 11, or
 * with the entry's value 1 at every level but 1-9 (dkk 5dc5:2100). */
static bool enlarge(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *c = first(cx);
    if (c == NULL) return false;
    uint8_t level, strength = 18, exceptional = 0, value;
    if (!level_of(game, game->effects.rolls.spell, &level)) return false;
    static const uint8_t by_level[7] = {0, 0, 1, 0x33, 0x4c, 0x5b, 0x64};
    if (level >= 1 && level <= 6) exceptional = by_level[level];
    else if (level >= 7 && level <= 9) strength = (uint8_t)(12 + level);
    else if (level == 10 || level == 11 || cx->entry->value == 1) strength = 0x16;
    if (!stronger(L, c->record, strength, exceptional, &value)) {
        say(game, c, "is unaffected");
        return true;
    }
    say(game, c, "is stronger");
    uint16_t minutes;
    return cok_cast_duration(game, game->effects.rolls.spell, &minutes) &&
           add_raw(game, c, EFFECT(ENLARGED), minutes, value, true) && ability(game, c, 0);
}

/* 230c, Reduce: unless the target saves (type 4), its first 0x0c goes. */
static bool reduce(cast *cx)
{
    cok_adventure *game = cx->game;
    cok_character *c = cx->targets[1];
    if (c == NULL || game->spell_target_count == 0) return true;
    bool made;
    if (!save(game, c, 4, &made)) return false;
    if (made || FIND_EFFECT(c, ENLARGED) == NULL) return true;
    if (!remove_effect(game, c, NULL, EFFECT(ENLARGED)) || !ability(game, c, 0)) return false;
    say(game, c, "has been reduced");
    return true;
}

/* 23ac, Friends: charisma 2d4 more, rolled first, then recomputed. */
static bool friends(cast *cx)
{
    uint8_t value = roll(cx->game, 2, 4);
    return apply(cx, value, true, 0, 0, "is friendly") && ability(cx->game, cx->caster, 5);
}

static bool shielded(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is shielded");
}

static bool fire_resistant(cast *cx)
{
    return apply(cx, 0, false, 0, 0, words(cx, "is fire resistant"));
}

/* 26eb, Slow Poison: a poisoned (0x37) target with status 1 is dropped
 * from the list; any other gets at least 1 hit point, status 0 and can act,
 * dead or not, then effects 0x16 for 3780 minutes and 0x0f for 10. */
static bool slow_poison(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *c = first(cx);
    if (c == NULL) return false;
    uint8_t *r = c->record;
    if (cok_field_u8(L, r, COK_FIELD_STATUS) == 1) {
        cx->targets[1] = NULL;
        return true;
    }
    if (FIND_EFFECT(c, POISONED) == NULL) return true;
    if (cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == 0)
        cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 1);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    return apply(cx, 0xff, true, 0, 0, "is affected") &&
           add_raw(game, c, EFFECT(POISON), 10, 0xff, true);
}

/* 2877, Spiritual Hammer: effect 0x17, then its handler, which gives the
 * caster a hammer. */
static bool hammer(cast *cx)
{
    cok_adventure *game = cx->game;
    if (!apply(cx, 0, true, 0, 0, "")) return false;
    cok_character *c = first(cx);
    return c != NULL &&
           (cok_effects_run(&game->effects, c, EFFECT(HAMMER), NULL) || effect_failed(game));
}

static bool invisible(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is invisible");
}

/* 293b, Mirror Image: 1d4 images in the value's high nibble. */
static bool mirror_image(cast *cx)
{
    uint8_t level, images = roll(cx->game, 1, 4);
    if (!level_of(cx->game, cx->spell, &level)) return false;
    return apply(cx, (uint8_t)((uint8_t)(images << 4) | level), false, 0, 0, "is duplicated");
}

/* 2e4e, Strength: the target's current strength plus 1d4 for a mage, 1d6
 * for a cleric or thief, 1d8 for a fighter (with the entry's value 1, dkk
 * 5dc5:2bc9, for one of any of the fighters' classes), each that applies
 * rolled, the last kept (former classes count above +0xd7), past 18 into
 * exceptional strength for one of the fighters' classes (a fighter,
 * knight or ranger; dkk a paladin too), as effect 0x26 if better than the
 * base. With none of those classes the roll is the local
 * [bp-6] it never set, [BP-0x36] of 5b04:1415: from memory, the BP that
 * 6346:161b saved there (called at 5b04:16fc), whose low byte the caller's
 * depth fixes; while an item is used (DS:711d), 161b is not called and
 * the byte is 60f4:1408's effect pointer's segment, NULL once it has
 * found no more 0x19, so 0. */
static bool strength(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *c = first(cx);
    if (c == NULL) return false;
    const uint8_t *r = c->record;
#define HAS(k)                                                                                     \
    (cok_field_s8_at(L, r, COK_FIELD_CLASS_LEVEL, k) > 0 ||                                        \
     cok_character_former_level(cok_game_rules(game), r, k) >                                      \
         cok_character_change_level(cok_game_rules(game), r))
    /* The fighters' classes (fighters, knights and rangers; dkk 5dc5:2bc9
     * paladins too): their exceptional strength, and with the entry's
     * value 1 their 1d8. */
    uint8_t fighters = cok_game_rules(game)->characters.fighter_classes;
    bool fighter = false;
    for (unsigned k = 0; k < 8; ++k)
        if ((fighters >> k & 1) != 0 && HAS(k)) fighter = true;
    int bonus = -1;
    if (HAS(5)) bonus = roll(game, 1, 4);
    if (HAS(0) || HAS(6)) bonus = roll(game, 1, 6);
    if (entry_value(cx) == 1 ? fighter : HAS(2)) bonus = roll(game, 1, 8);
    /* dkk: with an item (DS:c447), 5dc5:1298's last call before the
     * handler is 638c:13d4 (at 1557), whose [bp-2], the effect pointer's
     * segment 65cd:2687 leaves NULL when it finds no more 0x19, is the
     * handler's [bp-6]: 0, as Champions'. Without one it is 1298's BP. */
    if (bonus < 0 && entry_value(cx) == 1 && game->effects.rolls.item == 0)
        return undefined(game, "Strength on one of no class it rolls for adds a local never "
                               "set (dkk 5dc5:2bc9's [bp-6], read at 2c50: 5dc5:1298's saved BP, "
                               "called without an item), which the port does not know");
    if (bonus < 0) bonus = game->effects.rolls.item != 0 ? 0 : cx->frame;
    uint8_t value = (uint8_t)(cok_field_u8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH) + bonus);
    uint8_t exceptional = 0;
    if (value > 18) {
        if (fighter) {
            exceptional = (uint8_t)((value - 18) * 10 +
                                    cok_field_u8(L, r, COK_FIELD_STRENGTH_EXCEPTIONAL));
            if (exceptional > 100) exceptional = 100;
        }
        value = 18;
    }
#undef HAS
    uint8_t ignored;
    if (!stronger(L, r, value, exceptional, &ignored)) return true;
    uint16_t minutes;
    return cok_cast_duration(game, game->effects.rolls.spell, &minutes) &&
           add_raw(game, c, EFFECT(STRENGTH), minutes, (uint8_t)(bonus + 100), true) &&
           ability(game, c, 0);
}

/* 3000 (Animate Dead), 3d8c (Restoration), 42a7 (Cure Critical Wounds),
 * 42c0 (Raise Dead), 42e3 (Invisibility to Animals): nothing, though the
 * spell is used up. */
static bool nothing(cast *cx)
{
    (void)cx;
    return true;
}

/* 300d, Cure Blindness: 0x21 goes and the target "can see". */
static bool cure_blindness(cast *cx)
{
    bool cured;
    cok_character *c = first(cx);
    if (c == NULL || !cure(cx->game, c, 0x21, &cured)) return false;
    return !cured || flash(cx->game, c, "can see");
}

/* 3107 with 3080, Cure Disease: 0x22 goes; if 0x2b does, so do 0x2c and
 * 0x1f, and strength is recomputed; recurring effects are not added again
 * meanwhile (DS:6b38). */
static bool cure_disease(cast *cx)
{
    cok_adventure *game = cx->game;
    cok_character *c = first(cx);
    if (c == NULL) return false;
    game->effects.rolls.curing = 1;
    bool cured, ok = cure(game, c, EFFECT(DISEASE), &cured) &&
                     cure(game, c, EFFECT(STRENGTH_DRAIN), &cured);
    if (ok && cured)
        ok = remove_effect(game, c, NULL, EFFECT(WASTING)) &&
             remove_effect(game, c, NULL, EFFECT(HELPLESS)) && ability(game, c, 0);
    game->effects.rolls.curing = 0;
    return ok;
}

/* 320f, Dispel Magic: each effect of the target with a value other than
 * 0xff, taken as the level that cast it in its low nibble, goes on a d100
 * up to 50, plus 5 a level the caster is above it or less 2 a level it is
 * below, as a byte (DS:4839, 483a). Each pass of its loop over the targets
 * works on the first. Its second part tries the clouds around the spell's
 * cell (cok_cloud_dispel), given the last level tried (DS:483a; dkk
 * DS:8954, which its clouds' part reads stale), or -1 for none. */
static bool dispel_magic(cast *cx)
{
    cok_adventure *game = cx->game;
    game->effects.rolls.images = 1;
    uint8_t level;
    if (!level_of(game, game->effects.rolls.spell, &level)) return false;
    int tried = -1;
    for (uint8_t i = 1; i <= game->spell_target_count; ++i) {
        cok_character *c = first(cx);
        if (c == NULL) return false;
        bool dispelled = false;
        for (cok_effect *e = c->effects; e != NULL;) {
            cok_effect *next = e->next;
            if (e->value != 0xff) {
                uint8_t of = e->value & 0x0f, chance = 50;
                tried = of;
                if (level > of) chance = (uint8_t)(50 + 5 * (level - of));
                else if (level < of) chance = (uint8_t)(50 - 2 * (of - level));
                if (roll(game, 1, 100) <= chance) {
                    if (!remove_effect(game, c, e, e->id)) return false;
                    dispelled = true;
                    bool listed = next == NULL;
                    for (cok_effect *f = c->effects; f != NULL && !listed; f = f->next)
                        listed = f == next;
                    if (!listed)
                        return undefined(game, "dispelling an effect removed the next; the "
                                               "original reads it after freeing it");
                }
            }
            e = next;
        }
        if (dispelled && !flash(game, c, "is affected")) return false;
    }
    return cok_cloud_dispel(game, level, tried);
}

/* 358a, Prayer: the caster's side in the value's high nibble. */
static bool prayer(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    uint8_t level;
    if (!level_of(cx->game, cx->spell, &level)) return false;
    uint8_t value = (uint8_t)(level + cok_field_s8(L, cx->caster->record, COK_FIELD_HOSTILE) * 16);
    return apply(cx, value, false, 0, 0, "is praying");
}

/* 35f5, Remove Curse: Bestow Curse's 0x24 (the entry's value where it is
 * another: dkk 5dc5:311b's 0x2b) goes and the target "is un-cursed"; or
 * else its first cursed item (+0x36) is unreadied, though
 * still cursed and counted in the stats until they are next recomputed; an
 * item with a power loses the effect it gave (3f44:3888, the first of id
 * +0x3d) and the abilities are recomputed. */
static bool remove_curse(cast *cx)
{
    cok_adventure *game = cx->game;
    cok_character *c = first(cx);
    if (c == NULL) return false;
    bool cured;
    uint8_t id = entry_value(cx) != 0 ? entry_value(cx) : EFFECT(CURSED);
    if (!cure(game, c, id, &cured)) return false;
    if (cured) return flash(game, c, words(cx, "is un-cursed"));
    for (size_t i = 0; i < c->item_count; ++i) {
        uint8_t *item = c->items[i];
        if (item[0x36] == 0) continue;
        item[0x34] = 0;
        if (item[0x3e] > 0x7f) {
            if (!remove_effect(game, c, NULL, item[0x3d])) return false;
            for (unsigned stat = 0; stat <= 5; ++stat)
                if (!ability(game, c, stat)) return false;
        }
        return flash(game, c, "has an item un-cursed");
    }
    return true;
}

bool cok_cast_remove_curse(cok_adventure *game, cok_character *target)
{
    game->spell_targets[1] = target; /* DS:6feb alone; the count stays. */
    const cok_rules *rules = cok_game_rules(game);
    uint8_t spell = SPELL(REMOVE_CURSE);
    cast cx = {.game = game, .caster = target, .spell = spell, .targets = game->spell_targets,
               .entry = &rules->spells.cast[spell]};
    return remove_curse(&cx);
}

/* 3865: cure the first targets on side of id, up to the caster level of
 * them, dropping those cured and all others; apply; then event 0x12 on
 * those left. */
static bool hasten(cast *cx, uint8_t id, uint8_t side, const char *text)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    game->effects.rolls.images = 1;
    uint8_t left;
    if (!level_of(game, game->effects.rolls.spell, &left)) return false;
    cok_character **t = cx->targets;
    uint8_t n = game->spell_target_count;
    for (uint8_t i = 1; i <= n; ++i) {
        cok_character *c = t[i];
        if (c == NULL)
            return undefined(game, "a target taken off the list is read through NULL "
                                   "(5b04:38b6)");
        if (cok_field_u8(L, c->record, COK_FIELD_HOSTILE) == side && left > 0) {
            --left;
            bool cured;
            if (!cure(game, c, id, &cured)) return false;
            if (cured) t[i] = NULL;
        } else {
            t[i] = NULL;
        }
    }
    if (!apply(cx, 0, false, 0, 0, text)) return false;
    n = game->spell_target_count;
    for (uint8_t i = 1; i <= n && !game->vm.abort; ++i)
        if (t[i] != NULL && !dispatch(game, t[i], 0x12)) return false;
    return true;
}

static bool haste(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    return hasten(cx, 0x2a, cok_field_u8(L, cx->caster->record, COK_FIELD_HOSTILE),
                  words(cx, "is Hasted"));
}

/* 3d9b, 0x39: cure Slow, or else haste. */
static bool speedy(cast *cx)
{
    bool cured;
    cok_character *c = first(cx);
    if (c == NULL || !cure(cx->game, c, 0x2a, &cured)) return false;
    return cured || apply(cx, 0, false, 0, 0, words(cx, "is Speedy"));
}

/* 3e53, 0x3b: effect 0x71 for strength 21, saying "is stronger" if that
 * beats the base; if not, the effect's value is the local [bp-1] it never
 * set, [BP-0x31] of 5b04:1415: while an item is used (DS:711d), the high
 * byte of the return offset 0x16eb of the 60f4:1408 call at 5b04:16e6,
 * 0x16; from memory, the high byte of the return segment of the 6346:161b
 * call, wherever DOS loaded the overlay, which the port does not know. */
static bool giant_strength(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *c = first(cx);
    if (c == NULL) return false;
    uint8_t value;
    if (stronger(L, c->record, 0x15, 0, &value)) {
        say(game, c, "is stronger");
    } else if (game->effects.rolls.item != 0) {
        value = 0x16;
    } else {
        return undefined(game, "0x3b from memory on a base strength of 21 or more gives a value "
                               "of the overlay's segment (5b04:3eb8)");
    }
    uint16_t minutes;
    return cok_cast_duration(game, SPELL(GIANT_STRENGTH), &minutes) &&
           add_raw(game, c, EFFECT(GIANT_STRENGTH), minutes, value, true) &&
           ability(game, c, 0);
}

/* 3f63, 4a40: heal 2d4 + 2, saying so without redrawing the party list. */
static bool potion(cast *cx)
{
    cok_adventure *game = cx->game;
    cok_character *c = first(cx);
    if (c == NULL) return false;
    if (cok_character_heal(c->record, cok_game_rules(game), (uint8_t)(roll(game, 2, 4) + 2), false,
                           game->vm.mode))
        return flash(game, c, words(cx, "is Healed"));
    return true;
}

/* 4098, Neutralize Poison: a target with status 1 is dropped; one that is
 * poisoned (0x37) gets at least 1 hit point, loses 0x37, 0x16 and 0x0f
 * (while curing, DS:6b38), is "unpoisoned" and okay, whatever its status. */
static bool neutralize_poison(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *c = first(cx);
    if (c == NULL) return false;
    uint8_t *r = c->record;
    if (cok_field_u8(L, r, COK_FIELD_STATUS) == 1) {
        cx->targets[1] = NULL;
        return true;
    }
    if (FIND_EFFECT(c, POISONED) == NULL) {
        say(game, c, "is unaffected");
        return true;
    }
    if (cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == 0)
        cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 1);
    game->effects.rolls.curing = 1;
    bool ok = remove_effect(game, c, NULL, EFFECT(POISONED)) &&
              remove_effect(game, c, NULL, EFFECT(SLOW_POISON)) &&
              remove_effect(game, c, NULL, EFFECT(POISON));
    game->effects.rolls.curing = 0;
    if (!ok) return false;
    say(game, c, "is unpoisoned");
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    return true;
}

static int ask(cok_adventure *game, const char *prompt, uint8_t colour);

/* dkk 5dc5:468f's menu: casting's flame_type over "Hot Cold" by index
 * (6a69:00cb with 1, 6a69:0f1b), the selection as it was; the item's
 * index, a special key's scan code, or -1 if input ended. */
static int flame_menu(cok_adventure *game)
{
    static const char items_text[] = "Hot Cold"; /* DS:3218 */
    cok_adventure_log(game, "menu", items_text);
    cok_keyboard keys = cok_adventure_keyboard(game);
    cok_menu_items items;
    cok_menu_items_upto(&items, 1);
    bool special;
    return cok_menu_pick(&game->screen, &game->font, cok_game_rules(game)->casting.flame_type,
                         items_text, &items, 13, 15, 10, false, &game->selected, &keys, &special);
}

/* 464d, Fire Shield: "flame type: " Hot or Cold, chosen at random for a
 * character the computer controls; any other key asks "Abort spell? ",
 * and Yes ends it. The menus' special keys count by their scan codes. Hot
 * adds 0x32 and says so; Cold adds 0x36 silently; each also 0x70. With the
 * entry's value 1 (dkk 5dc5:468f) the flame is the menu's index (0 Hot, 1
 * Cold; flame_menu) or for the computer 1d2 less 1, each says the entry's
 * text, and the question is casting's abort, from Yes. */
static bool fire_shield(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *c = cx->caster;
    bool indexed = entry_value(cx) == 1;
    for (;;) {
        int key;
        bool special;
        if (cok_field_u8(L, c->record, COK_FIELD_COMPUTER) != 0) {
            if (indexed)
                key = roll(game, 1, 2) == 1 ? 'H' : 'C';
            else
                key = roll(game, 1, 10) > 5 ? 'H' : 'C';
        } else if (indexed) {
            int index = flame_menu(game);
            if (index < 0) return false;
            key = index == 0 ? 'H' : index == 1 ? 'C' : 0;
        } else {
            key = cok_camp_menu(game, "flame type: ", "Hot Cold", false, false, &special);
            if (key < 0) return false;
        }
        if (key == 'H' || key == 'C') {
            const char *said = key == 'H' ? words(cx, "is protected")
                               : indexed  ? words(cx, "")
                                          : "";
            uint16_t minutes;
            if (!cok_cast_duration(game, SPELL(FIRE_SHIELD), &minutes) ||
                !cok_cast_add_effect(game, c,
                                     key == 'H' ? EFFECT(HOT_FIRE_SHIELD)
                                                : EFFECT(COLD_FIRE_SHIELD),
                                     minutes, 0, false, 0, false, said) ||
                !cok_cast_duration(game, SPELL(FIRE_SHIELD), &minutes) ||
                !cok_cast_add_effect(game, c, EFFECT(FIRE_SHIELD), minutes, 0, false, 0, false, ""))
                return false;
            return true;
        }
        if (indexed) {
            key = ask(game, cok_game_rules(game)->casting.abort, 14);
        } else {
            key = cok_camp_menu(game, "Abort spell? ", "Yes No", false, false, &special);
        }
        if (key < 0) return false;
        if (key == 'Y') return true;
    }
}

static bool empty_text(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "");
}

/* dkk 5dc5:1daa (Barkskin), 4b7d (Fire Touch): the spell applied, saying
 * the entry's text. */
static bool saying(cast *cx)
{
    return apply(cx, 0, false, 0, 0, words(cx, ""));
}

/* The handlers of the spells cast only in combat. */

/* 60f4:1261: the dice of damage, count kept in DS:6b34. */
static uint8_t damage_roll(cok_adventure *game, uint8_t count, uint8_t sides)
{
    return cok_dice_count(&game->vm.seed, count, sides, &game->effects.rolls.dice);
}

/* Say text about c in the panel (6346:1883, row 10) and wait. */
static bool say_waiting(cok_adventure *game, cok_character *c, const char *text)
{
    return cok_arena_say(game, c, text, 10, true);
}

/* 1cbd: from the last target to the first, a missile to each but the last
 * (sound 2, icon slot 0x12), a saving throw of the spell's type (byte 9)
 * with bonus, an elf (+0x5a 7) always saving against Hold Person, Faerie
 * Fire and Charm Monsters counting the last picked as saved against a
 * save of kind 1; then the spell's effect for its duration, valued at the
 * caster level (and for Charm Monsters in a game of casting's
 * missiles_charm_side the caster's side in bit 7), with text. */
static bool missiles(cast *cx, uint8_t bonus, const char *text)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    cok_character **t = cx->targets;
    uint8_t spell = game->effects.rolls.spell;
    for (uint8_t i = game->spell_target_count; i >= 1 && !game->vm.abort; --i) {
        cok_character *p = t[i];
        if (p == NULL) continue;
        if (i < game->spell_target_count) {
            int8_t x, y;
            cok_arena_sound(game, 2); /* DS:1e4c */
            if (!cok_arena_missile_frames(game, 0x12) || !cell(game, p, &x, &y) ||
                !cok_arena_missile(game, cok_combat_x(combat, cx->caster->record),
                                   cok_combat_y(combat, cx->caster->record), x, y, 4, 0x1e))
                return false;
        }
        bool saved;
        uint8_t kind;
        if ((IS_SPELL(spell, ENTANGLE) || IS_SPELL(spell, CHARM_MONSTERS)) &&
            i == game->spell_target_count) {
            saved = true;
            kind = 1;
        } else {
            if (!cok_effects_save(&game->effects, p, spell_byte(game, spell, 9), bonus, &saved))
                return effect_failed(game);
            kind = spell_byte(game, spell, 8);
        }
        if (cok_field_u8(L, p->record, COK_FIELD_RACE) == 7 &&
            (IS_SPELL(spell, HOLD_PERSON) || IS_SPELL(spell, HOLD_PERSON_MAGE)))
            saved = true;
        uint16_t minutes;
        uint8_t level;
        if (!cok_cast_duration(game, spell, &minutes) || !level_of(game, spell, &level))
            return false;
        /* dkk 5dc5:1b20: Charm Monsters' value holds the caster's side in
         * bit 7, as Charm Person's. */
        if (cok_game_rules(game)->casting.missiles_charm_side && IS_SPELL(spell, CHARM_MONSTERS))
            level = (uint8_t)(level + (cok_field_u8(L, cx->caster->record, COK_FIELD_HOSTILE) << 7));
        if (!cok_cast_add_effect(game, p, spell_byte(game, spell, 10), minutes, level, false, kind,
                                 saved, text))
            return false;
    }
    return true;
}

/* dkk 5dc5:4391, Faerie Fire: 1cbd with no bonus, saying the entry's
 * text. */
static bool missiles_saying(cast *cx)
{
    return missiles(cx, 0, words(cx, ""));
}

/* 1f2c, Curse: those on the side against the caster. */
static bool curse(cast *cx)
{
    return sided(cx, cok_combat_opposite(cx->caster, cok_game_rules(cx->game)), "is Cursed");
}

/* 1fc2, Cause Light Wounds (by touch): 1d8, magic. */
static bool cause_light(cast *cx)
{
    return apply(cx, 0, false, damage_roll(cx->game, 1, 8), 8, "");
}

/* 20f8, Charm Person: unless the first target is a monster of some kind
 * (+0x13f above 1; with the entry's value 1, dkk 5dc5:2044, an elf, +0x20
 * 7, without the creature flag 2) or larger than a man (+0xcf), effect
 * 0x0b valued at the
 * caster level and the caster's side in bit 7, run when removed, "is
 * charmed"; then 0x0b's handler takes hold (3f44:03cd). */
static bool charm_person(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = cx->targets[1];
    if (t == NULL) return true;
    uint8_t flags = cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 0);
    bool immune = entry_value(cx) == 1
                      ? cok_field_u8(L, t->record, COK_FIELD_RACE) == 7 && (flags & 2) == 0
                      : flags > 1;
    if (immune || cok_field_u8(L, t->record, COK_FIELD_SIZE) > 1)
        return say_waiting(game, t, "is unaffected");
    uint8_t level;
    if (!level_of(game, game->effects.rolls.spell, &level)) return false;
    uint8_t value =
        (uint8_t)(level + (uint8_t)(cok_field_u8(L, cx->caster->record, COK_FIELD_HOSTILE) << 7));
    if (!apply(cx, value, true, 0, 0, "is charmed")) return false;
    cok_effect *charm = FIND_EFFECT(t, CHARMED);
    return charm == NULL || cok_effects_run(&game->effects, t, EFFECT(CHARMED), charm) ||
           effect_failed(game);
}

/* 23f3, Magic Missile: (level + 1) / 2 missiles of 1d4 + 1, magic. */
static bool magic_missile(cast *cx)
{
    cok_adventure *game = cx->game;
    uint8_t level;
    if (!level_of(game, game->effects.rolls.spell, &level)) return false;
    uint8_t n = (uint8_t)((uint8_t)(level + 1) >> 1);
    return apply(cx, 0, false, (uint8_t)(damage_roll(game, n, 4) + n), 8, "");
}

/* 2484, Shocking Grasp (by touch): 1d8 + the caster level, electricity and
 * magic. */
static bool shocking_grasp(cast *cx)
{
    cok_adventure *game = cx->game;
    uint8_t level;
    if (!level_of(game, game->effects.rolls.spell, &level)) return false;
    return apply(cx, 0, false, (uint8_t)(damage_roll(game, 1, 8) + level), 0x0c, "");
}

/* 24d8, Sleep: of 4d4 hit dice (DS:4839), each target in turn by its own
 * (+0xd6, signed: up to 1 counts 1, 2 2, 3 4, 4 6, 5 10 for an elf and 20
 * for others, more or less than that 20, DS:483a) while they last; those
 * unconscious (status 1), asleep already (0x35) or past what is left are
 * taken off. The rest fall asleep, no saving throw. */
static bool sleep_spell(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character **t = cx->targets;
    game->effects.rolls.images = 1;
    uint8_t left = roll(game, 4, 4);
    uint8_t n = game->spell_target_count;
    for (uint8_t i = 1; i <= n; ++i) {
        if (t[i] == NULL)
            return undefined(game, "a target taken off the list is read through NULL "
                                   "(5b04:2514)");
        const uint8_t *r = t[i]->record;
        int8_t hd = cok_field_s8(L, r, COK_FIELD_HIGHEST_LEVEL);
        uint8_t weight = hd >= 0 && hd <= 1 ? 1 : hd == 2 ? 2 : hd == 3 ? 4 : hd == 4 ? 6
                         : hd == 5 && cok_field_u8(L, r, COK_FIELD_RACE) == 7 ? 10 : 20;
        if (cok_field_u8(L, r, COK_FIELD_STATUS) != 1 &&
            FIND_EFFECT(t[i], ASLEEP) == NULL && left >= weight)
            left = (uint8_t)(left - weight);
        else
            t[i] = NULL;
    }
    return apply(cx, 0, false, 0, 0, "falls asleep");
}

/* 2616, Hold Person and Hold Monsters: a save 2 easier for one target
 * (3 for 0x31 and 0x5e), 1 for two, none for three or four, through 1cbd:
 * "is held". The original's bonus for more, or none, is a local never
 * set: with none it is not read; more the targeting never gives. */
static bool hold(cast *cx)
{
    cok_adventure *game = cx->game;
    uint8_t n = game->spell_target_count, bonus;
    if (n == 1) bonus = IS_SPELL(game->effects.rolls.spell, HOLD_PERSON) ? 0xfe : 0xfd;
    else if (n == 2) bonus = 0xff;
    else if (n <= 4) bonus = 0; /* with none never set, and never read */
    else
        return undefined(game, "Hold's saving throw bonus for more than four targets is a local "
                               "never set (5b04:264c)");
    return missiles(cx, bonus, "is held");
}

static bool silence(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is silenced");
}

/* 279a, Snake Charm: its targets are every snake in the list (+0x13f &
 * 0x10), either side, that can act, is not charmed already (0x33) and
 * whose hit points are within what is left of the caster's: "is charmed". */
static bool snake_charm(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    uint8_t left = cok_field_u8(L, cx->caster->record, COK_FIELD_HIT_POINTS);
    game->spell_target_count = 0;
    for (size_t i = 0; i < game->party.count; ++i) {
        cok_character *m = game->party.members[i];
        const uint8_t *r = m->record;
        if ((cok_field_u8_at(L, r, COK_FIELD_CREATURE_FLAGS, 0) & 0x10) == 0 ||
            cok_field_u8(L, r, COK_FIELD_ACTIVE) == 0 ||
            FIND_EFFECT(m, HELD) != NULL ||
            left < cok_field_u8(L, r, COK_FIELD_HIT_POINTS))
            continue;
        left = (uint8_t)(left - cok_field_u8(L, r, COK_FIELD_HIT_POINTS));
        cx->targets[++game->spell_target_count] = m;
    }
    return apply(cx, 0, false, 0, 0, "is charmed");
}

/* 2900, Knock: no effect to add, its text unsaid. */
static bool knock(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "Knock-Knock");
}

static bool weakened(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is weakened");
}

static bool blinded(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is blind");
}

static bool diseased(cast *cx)
{
    return apply(cx, 0, true, 0, 0, "is diseased");
}

static bool bestow_curse(cast *cx)
{
    return apply(cx, 0, false, 0, 0, words(cx, "has been cursed!"));
}

static bool blink(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is blinking");
}

/* 376c, Fireball and 0x40: dice of the caster level, or 2 x 1d3 + 1 for
 * 0x40; outside a 3D area (var 0x4be6 0) the targets are those within 2 of
 * the spell's cell, not 3; the screen centred there (6beb:096b); Nd6 fire
 * and magic, plus the caster level with the entry's value 1 (dkk 5dc5:3241,
 * Delay Blast Fireball), as a byte, the spell's save of kind 2 halving
 * it. */
static bool fireball(cast *cx)
{
    cok_adventure *game = cx->game;
    game->effects.rolls.images = 1;
    uint8_t dice;
    if (IS_SPELL(game->effects.rolls.spell, FIREBALL_ITEM)) {
        dice = (uint8_t)(roll(game, 1, 3) * 2 + 1);
    } else if (!level_of(game, game->effects.rolls.spell, &dice)) {
        return false;
    }
    uint8_t extra = entry_value(cx) == 1 ? dice : 0; /* dkk [bp-2] */
    if (cok_ecl_var(&game->vm, COK_VAR_3D) == 0 && !area(cx, 2)) return false;
    return cok_arena_centre(game, game->spell_x, game->spell_y, 0, 8) &&
           apply(cx, 0, false, (uint8_t)(damage_roll(game, dice, 6) + extra), 9, "");
}

/* 39bb, a cell of a bolt: a wall (cost 0xff) in a 3D area (var 0x4be6 1)
 * sets *bounce if it was clear, any other cell clears it; a combatant there
 * other than previous throws (type, no bonus) and takes amount, half if
 * saved, and the bolt's pictures are built again (icon slot 0x13). */
static bool bolt_cell(cast *cx, int8_t x, int8_t y, uint8_t amount, uint8_t type,
                      uint8_t previous, bool *bounce)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    uint8_t occupant, terrain;
    cok_combat_cell(combat, x, y, &occupant, &terrain);
    if (terrain >= cok_data_count(cok_game_rules(game)->data, COK_DATA_TERRAIN, 0))
        return undefined(game, "terrain past the table is read (DS:1ee4, 5b04:39e9)");
    *bounce = terrain > 0 && cok_combat_terrain(cok_game_rules(game), terrain).cost == 0xff &&
              cok_ecl_var(&game->vm, COK_VAR_3D) == 1 && !*bounce;
    if (occupant == 0 || occupant == previous) return true;
    cok_character *o = combat->combatant[occupant].character;
    if (o == NULL) return undefined(game, "a cell's combatant has no record (5b04:3a23)");
    bool saved;
    if (!cok_effects_save(&game->effects, o, type, 0, &saved)) return effect_failed(game);
    return cok_cast_damage(game, o, amount, 2, saved) && cok_arena_missile_frames(game, 0x13);
}

/* 3a6f, the rest of a bolt: from the spell's cell on, away from the
 * caster, length cells (2 a step, 3 a diagonal one), in segments that end
 * at another combatant, off the map, at a cell costing more than 1, at the
 * line's end or the length; each flies the bolt (icon slot 0x13) and hits
 * its last cell (bolt_cell), not the combatant the last segment hit. A wall
 * that bounces makes it the spell's cell, turns the bolt back along the
 * line from it to the caster, charging 8 more for the first bounce of
 * Lightning Bolt (surcharge) where that line is 8 or shorter (doubling
 * the length walked in a game of casting's bolt_doubles), and lets anyone
 * be hit again. In a game of casting's bolt_least each line is charged
 * its length less the last's as a signed word, at least that much. The length of the line before a bounce is still
 * counted against the next line's first segment, as a byte: between two
 * walls as far apart as that line was long the bolt is charged nothing
 * and bounces for ever, as the original does; the run stops when a line
 * starts as one did since the bolt last hit anyone. */
static bool bolt(cast *cx, uint8_t length, uint8_t amount, uint8_t type, bool surcharge)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    const cok_rules_casting *K = &cok_game_rules(cx->game)->casting;
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    bool bounce = false;
    uint8_t previous, terrain, occupant = 0, last = 0;
    if (!cok_arena_missile_frames(game, 0x13)) return false;
    cok_combat_cell(combat, game->spell_x, game->spell_y, &previous, &terrain);
    int8_t sign = 1;
    const uint8_t *self = cx->caster->record;
    int8_t cx0 = cok_combat_x(combat, self), cy0 = cok_combat_y(combat, self);
    if (cx0 == game->spell_x && cy0 == game->spell_y) return true;
    uint8_t remaining = (uint8_t)(length * 2);
    game->effects.rolls.images = 1;
    cok_combat_line line;
    bool stepped = false;
    /* The state each line after a bounce starts from: the bolt's, the seed
     * and the combatants' hit points and conditions, on which the rest of
     * its way depends (a hit that kills frees the cell; one that does not
     * rolls a save). One met again goes round for ever. */
    typedef struct {
        int8_t x, y, sign;
        uint8_t remaining, last;
        bool surcharge;
        uint32_t seed, hash;
    } bolt_state;
    enum { BOLT_LINES = 4096 };
    static bolt_state seen[BOLT_LINES]; /* bolts do not nest */
    unsigned lines = 0;
    while (remaining > 0) {
        if (bounce) {
            bolt_state now = {game->spell_x, game->spell_y, sign, remaining, last, surcharge,
                              game->vm.seed, 2166136261u};
            for (unsigned n = 1; n <= combat->count && n <= COK_COMBATANTS; ++n) {
                const cok_character *o = combat->combatant[n].character;
                uint8_t bytes[3] = {combat->combatant[n].size, 0, 0};
                if (o != NULL)
                    bytes[1] = cok_field_u8(L, o->record, COK_FIELD_HIT_POINTS),
                    bytes[2] = cok_field_u8(L, o->record, COK_FIELD_ACTIVE);
                for (int k = 0; k < 3; ++k) now.hash = (now.hash ^ bytes[k]) * 16777619u;
            }
            for (unsigned k = 0; k < lines; ++k)
                if (seen[k].x == now.x && seen[k].y == now.y && seen[k].sign == now.sign &&
                    seen[k].remaining == now.remaining && seen[k].last == now.last &&
                    seen[k].surcharge == now.surcharge && seen[k].seed == now.seed &&
                    seen[k].hash == now.hash)
                    return undefined(game, "a bolt bounces between walls for ever, and the "
                                           "original with it (5b04:3aea)");
            if (lines == BOLT_LINES)
                return undefined(game, "a bolt bounces from 4096 walls (5b04:3aea)");
            seen[lines++] = now;
        }
        line = (cok_combat_line){0};
        line.x0 = game->spell_x;
        line.y0 = game->spell_y;
        /* Words: the low words of 16-bit products. */
        uint32_t way = (uint32_t)(uint16_t)sign, rem = remaining;
        uint32_t dx = (uint32_t)(uint16_t)(line.x0 - cx0), dy = (uint32_t)(uint16_t)(line.y0 - cy0);
        line.x1 = (int16_t)(uint16_t)((uint32_t)(uint16_t)line.x0 + dx * way * rem);
        line.y1 = (int16_t)(uint16_t)((uint32_t)(uint16_t)line.y0 + dy * way * rem);
        cok_combat_line_start(&line);
        do {
            int8_t sx = (int8_t)line.x, sy = (int8_t)line.y;
            if (!(line.x0 == line.x1 && line.y0 == line.y1)) {
                do {
                    stepped = cok_combat_line_step(&line, cok_game_rules(game));
                    cok_combat_cell(combat, (int8_t)line.x, (int8_t)line.y, &occupant, &terrain);
                    if (terrain >= cok_data_count(cok_game_rules(game)->data, COK_DATA_TERRAIN, 0))
                        return undefined(game, "terrain past the table is read (DS:1ee4, "
                                               "5b04:3bb0)");
                    uint8_t cost = cok_combat_terrain(cok_game_rules(game), terrain).cost;
                    if (cost == 1) bounce = false;
                    if (!stepped || (occupant != 0 && occupant != previous) || terrain == 0 ||
                        cost > 1)
                        break;
                } while (line.length < remaining);
            }
            if (terrain == 0) remaining = 0;
            if (!cok_arena_missile(game, sx, sy, line.x, line.y, 4, 0x32) ||
                !bolt_cell(cx, (int8_t)line.x, (int8_t)line.y, amount, type, previous, &bounce))
                return false;
            previous = occupant;
            if (bounce) {
                game->spell_x = (int8_t)line.x;
                game->spell_y = (int8_t)line.y;
                cok_combat_line back = {0};
                back.x0 = game->spell_x;
                back.y0 = game->spell_y;
                back.x1 = cx0;
                back.y1 = cy0;
                cok_combat_line_start(&back);
                while (cok_combat_line_step(&back, cok_game_rules(game))) {}
                if (surcharge && back.length <= 8)
                    line.length = K->bolt_doubles ? (uint8_t)(line.length * 2)
                                                  : (uint8_t)(line.length + 8);
                sign = (int8_t)-sign;
                surcharge = false;
                previous = 0;
            }
            uint8_t progress = (uint8_t)(line.length - last);
            if (K->bolt_least != 0) {
                /* dkk 5dc5:354a: a signed word, at least bolt_least. */
                int charged = (int)line.length - (int)last;
                if (charged < K->bolt_least) charged = K->bolt_least;
                progress = (uint8_t)charged;
                remaining = remaining > charged ? (uint8_t)(remaining - charged) : 0;
            } else {
                remaining = progress < remaining ? (uint8_t)(remaining - progress) : 0;
            }
            last = line.length;
            if (!bounce && remaining != 0 && !stepped && progress == 0)
                return undefined(game, "a bolt ends its line short of its length on a cell it "
                                       "does not bounce from, and the original passes there for "
                                       "ever (5b04:3ce7)");
        } while (!bounce && remaining != 0);
    }
    game->effects.rolls.images = 0;
    return true;
}

/* 3d04, Lightning Bolt: the caster level in d6 (60f4:1216), electricity and
 * magic, on the spell's cell, then a bolt of 7 with the surcharge. */
static bool lightning_bolt(cast *cx)
{
    cok_adventure *game = cx->game;
    uint8_t level;
    if (!level_of(game, game->effects.rolls.spell, &level)) return false;
    /* dkk 5dc5:37f8 (the entry's value 1) counts the dice (638c:1233). */
    uint8_t amount =
        cx->entry->value == 1 ? damage_roll(game, level, 6) : roll(game, level, 6);
    game->effects.rolls.damage_type = 0x0c;
    /* The original's flag is a local never set: 39bb reads it on a wall in
     * a 3D area, only to write it back to the same local, never read. */
    bool bounce = false;
    return bolt_cell(cx, game->spell_x, game->spell_y, amount, 4, 0, &bounce) &&
           bolt(cx, 7, amount, 4, true);
}

/* 3ed8, 0x3c: 1d6 + 20 of electricity on the spell's cell, then a bolt of 3
 * doing 20. */
static bool item_bolt(cast *cx)
{
    cok_adventure *game = cx->game;
    game->effects.rolls.damage_type = 4;
    uint8_t amount = (uint8_t)(roll(game, 1, 6) + 20);
    bool bounce = false;
    return bolt_cell(cx, game->spell_x, game->spell_y, amount, 4, 0, &bounce) &&
           bolt(cx, 3, 0x14, 4, false);
}

/* 3d5e, Slow: those against the caster, as many as its level, Haste cured
 * (0x27) in those that have it, the others slowed: "is Slowed". */
static bool slow(cast *cx)
{
    return hasten(cx, 0x27, cok_combat_opposite(cx->caster, cok_game_rules(cx->game)),
                  words(cx, "is Slowed"));
}

static bool paralyzed(cast *cx)
{
    return apply(cx, 0, false, 0, 0, "is paralyzed");
}

/* 3feb, 0x41: 2d4 + 2, magic. */
static bool item_damage(cast *cx)
{
    return apply(cx, 0, false, (uint8_t)(damage_roll(cx->game, 2, 4) + 2), 8, "");
}

/* 4026, Cause Serious Wounds (by touch): 2d8 + 1, or + 3 for a caster of
 * deity 4, magic. */
static bool cause_serious(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    uint8_t bonus = cok_field_u8(L, cx->caster->record, COK_FIELD_DEITY) == 4 ? 3 : 1;
    return apply(cx, 0, false, (uint8_t)(damage_roll(cx->game, 2, 8) + bonus), 8, "");
}

/* 418e, Poison: apply (a save with no effect: 0x44's byte 10 is 0); then
 * the caster's target (+0x0a) runs event 9 for effect 0x40 pending, and
 * unless that cancels it, 0x40's handler poisons the caster's target
 * (3f44:1b55: a save of type 0, or "is Poisoned" and killed), whatever the
 * first save made. */
static bool poison_spell(cast *cx)
{
    cok_adventure *game = cx->game;
    if (!apply(cx, 0, false, 0, 8, "")) return false;
    uint8_t *record = cok_character_combat(cx->caster)->target;
    cok_character *t = record != NULL ? member_of(game, record) : NULL;
    if (t == NULL)
        return undefined(game, "Poison's target is read through NULL or a record not in the "
                               "list (5b04:41c0)");
    game->effects.rolls.pending = EFFECT(POISON_TOUCH);
    if (!dispatch(game, t, 9)) return false;
    if (!IS_EFFECT(game->effects.rolls.pending, POISON_TOUCH)) return true;
    return cok_effects_run(&game->effects, cx->caster, EFFECT(POISON_TOUCH), NULL) ||
           effect_failed(game);
}

/* 4214, Sticks to Snakes: on a first target of fewer than 6 hit dice
 * (+0xd6, signed), effect 3 valued at the caster level, then its handler;
 * else it "smashes them flat". */
static bool sticks_to_snakes(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = cx->targets[1];
    if (t == NULL)
        return undefined(game, "the first target is read through NULL (5b04:421a)");
    if (cok_field_s8(L, t->record, COK_FIELD_HIGHEST_LEVEL) >= 6)
        return say_waiting(game, t, "smashes them flat");
    uint8_t level;
    if (!level_of(game, game->effects.rolls.spell, &level) ||
        !apply(cx, level, false, 0, 8, ""))
        return false;
    t = cx->targets[1];
    cok_effect *snakes = t != NULL ? FIND_EFFECT(t, SNAKES) : NULL;
    return snakes == NULL || cok_effects_run(&game->effects, t, EFFECT(SNAKES), snakes) ||
           effect_failed(game);
}

/* 42f3, Charm Monsters: through 1cbd with no bonus, "is charmed"; then
 * each target that has 0x0b, its handler. */
static bool charm_monsters(cast *cx)
{
    cok_adventure *game = cx->game;
    if (!missiles(cx, 0, "is charmed")) return false;
    uint8_t n = game->spell_target_count;
    for (uint8_t i = 1; i <= n && !game->vm.abort; ++i) {
        cok_character *t = cx->targets[i];
        if (t == NULL)
            return undefined(game, "a target taken off the list is read through NULL "
                                   "(5b04:4337)");
        cok_effect *charm = FIND_EFFECT(t, CHARMED);
        if (charm != NULL && !cok_effects_run(&game->effects, t, EFFECT(CHARMED), charm))
            return effect_failed(game);
    }
    return true;
}

/* 4382, Confusion: at most 2d8 of the targets, each throwing (type 4) or
 * getting 0x23 for the spell's duration, "is confused". */
static bool confusion(cast *cx)
{
    cok_adventure *game = cx->game;
    uint8_t most = roll(game, 2, 8);
    if (game->spell_target_count > most) game->spell_target_count = most;
    uint8_t n = game->spell_target_count;
    for (uint8_t i = 1; i <= n && !game->vm.abort; ++i) {
        cok_character *t = cx->targets[i];
        if (t == NULL) continue;
        bool saved;
        uint16_t minutes;
        if (!cok_effects_save(&game->effects, t, 4, 0, &saved)) return effect_failed(game);
        if (!cok_cast_duration(game, SPELL(CONFUSION), &minutes) ||
            !cok_cast_add_effect(game, t, EFFECT(CONFUSED), minutes, 0, false, 1, saved,
                                 "is confused"))
            return false;
    }
    return true;
}

/* 4446, Dimension Door: the caster is erased and put at the spell's cell
 * (6beb:10f3), which leaves it off the map where another stands; the screen
 * centred on it; "teleports". */
static bool dimension_door(cast *cx)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    cok_character *c = cx->caster;
    bool placed;
    if (!cok_arena_erase(game, 0, 0, cok_combat_index(combat, c->record))) return false;
    if (!cok_combat_place(combat, game->vm.mode, c, cok_game_rules(game), (uint8_t)game->spell_x,
                          (uint8_t)game->spell_y, false, &placed))
        return undefined(game, "a combatant put at the spell's cell reads or writes outside its "
                               "tables (6beb:10f3)");
    return cok_arena_centre(game, cok_combat_x(combat, c->record),
                            cok_combat_y(combat, c->record), 0, 8) &&
           say_waiting(game, c, "teleports");
}

/* 4801, Fumble: the first target throws (type 4) after the damage type
 * becomes 0x40; failing, it gets 0x1b for the spell's duration, "is
 * clumsy", and 0x1b's handler runs with no effect; else 0x2a, "is
 * slowed", and its handler. Then the spell is applied all the same: a
 * second save, and 0x1b run when removed, "is clumsy". */
static bool fumble(cast *cx)
{
    cok_adventure *game = cx->game;
    cok_character *t = cx->targets[1];
    if (t == NULL) return undefined(game, "the first target is read through NULL (5b04:481f)");
    game->effects.rolls.damage_type = 0x40;
    bool saved;
    if (!cok_effects_save(&game->effects, t, 4, 0, &saved)) return effect_failed(game);
    uint8_t id = saved ? 0x2a : 0x1b;
    uint16_t minutes;
    if (!cok_cast_duration(game, SPELL(FUMBLE), &minutes) ||
        !cok_cast_add_effect(game, t, id, minutes, 0, false, 0, false,
                             saved ? "is slowed" : "is clumsy"))
        return false;
    if (cok_character_find_effect(t, id) != NULL &&
        !cok_effects_run(&game->effects, t, id, NULL))
        return effect_failed(game);
    return apply(cx, 0, true, 0, 0, "is clumsy");
}

/* 4914, Ice Storm: 3d10 of cold. */
static bool ice_storm(cast *cx)
{
    return apply(cx, 0, false, damage_roll(cx->game, 3, 10), 0x0a, "");
}

/* dkk 5dc5:4160 (Flame Strike), 48ef (Ice Storm): the entry's dice of its
 * type, as 1fc2 and 4914. */
static bool dice(cast *cx)
{
    const cok_rules_cast *e = cx->entry;
    return apply(cx, 0, false, damage_roll(cx->game, e->count, e->sides), e->type, "");
}

/* 17eb: x and y kept on the map. */
static void clamp(int8_t *x, int8_t *y)
{
    if (*x > 0x31) *x = 0x31;
    else if (*x < 0) *x = 0;
    if (*y > 0x18) *y = 0x18;
    else if (*y < 0) *y = 0;
}

/* 1836: the combatants on the line's cells after its start, each added to
 * list where it is not yet; false where the list would run past 30 into
 * the cone's directions (5b04:18e7). */
static bool add_line(const cok_combat *combat, const cok_rules *rules, cok_combat_line *line,
                     uint8_t list[32])
{
    while (cok_combat_line_step(line, rules)) {
        uint8_t occupant, terrain;
        cok_combat_cell(combat, (int8_t)line->x, (int8_t)line->y, &occupant, &terrain);
        if (occupant == 0) continue;
        unsigned i = 1;
        while (list[i] != occupant && list[i] != 0)
            if (++i > 30) return false;
        list[i] = occupant;
    }
    return true;
}

/* The cone's side lines from x0, y0 for width 2 or more, by side, the
 * direction of the centre line's last step that met a combatant, any byte:
 * to the end's right neighbour (DS:0da4 + side, 0dac + side), and for 3 or
 * more its left (DS:0d94 + side, 0d9c + side), each kept on the map;
 * their combatants added to list. False as add_line. */
/* The cone's step of part (0-3: left x, left y, right x, right y) for
 * side, any byte: DS:0d94 + 8 * part + side, which the port holds. */
static int8_t cone_side(const cok_data_segment *D, unsigned part, uint8_t side)
{
    long at = cok_data_offset2(D, COK_DATA_CONE_SIDES, part, side);
    assert(cok_data_holds(D, COK_DATA_CONE_SIDES, at));
    return (int8_t)cok_data_held(D, at);
}

static bool side_lines(const cok_combat *combat, const cok_rules *rules, int8_t x0, int8_t y0,
                       int8_t tx, int8_t ty, uint8_t width, uint8_t side, uint8_t list[32])
{
    const cok_data_segment *D = rules->data;
    int8_t left_x = (int8_t)(tx + cone_side(D, 0, side));
    int8_t left_y = (int8_t)(ty + cone_side(D, 1, side));
    int8_t right_x = (int8_t)(tx + cone_side(D, 2, side));
    int8_t right_y = (int8_t)(ty + cone_side(D, 3, side));
    clamp(&left_x, &left_y);
    clamp(&right_x, &right_y);
    cok_combat_line line = {.x0 = x0, .y0 = y0, .x1 = right_x, .y1 = right_y};
    cok_combat_line_start(&line);
    if (!add_line(combat, rules, &line, list)) return false;
    if (width <= 2) return true;
    line = (cok_combat_line){.x0 = x0, .y0 = y0, .x1 = left_x, .y1 = left_y};
    cok_combat_line_start(&line);
    return add_line(combat, rules, &line, list);
}

/* The data segment's bytes from DS:1ed6 to 1fec, which a cone's step of
 * any byte reads as a direction (5b04:19e7): the steps' tables and the
 * terrain table after them (which share DS:1ee4-1ee7). */
int8_t cok_cast_step_byte(const cok_data_segment *D, uint16_t at)
{
    return (int8_t)cok_data_held(D, at);
}

/* The directions a cone aimed at its caster's own cell reads (dirs[0],
 * on), never written by 1903: for Fear, the locals that drawing the
 * caster's icon at 1415's end (6beb:0ad8, 6d21:04b0, the clipped blit's,
 * 127f:27af, 24fd or 226c by the display mode) left at that depth: the
 * screen offsets of its cell, sx and sy from the view's corner (an
 * emulator probe of 78 casts, every cell it reached, agrees; 6d21:04b0
 * computes them; the three blits' locals were compared in the emulator).
 * Only bytes 0-12 are read before Fear's length (6) is reached. A
 * footprint other than one cell is not known, nor what breath, which
 * never aims at its own cell, would leave: the run stops. */
static bool drawing_locals(cast *cx, int8_t x0, int8_t y0, uint8_t dirs[50])
{
    cok_combat *combat = &cx->game->combat;
    if (cok_game_rules(cx->game)->casting.cone_stack_unknown)
        return undefined(cx->game, "a cone aimed at its caster's own cell reads directions its "
                                   "caster's flight left on the stack, which the port does not "
                                   "know for this game (dkk 5dc5:175d)");
    if (cx->breath)
        return undefined(cx->game, "a monster's breath aimed at its own cell reads directions "
                                   "432f:2337 left (5b04:19a5)");
    if (cok_combat_size(combat, cx->caster->record) != 1)
        return undefined(cx->game, "a cone aimed at the cell of a caster larger than one reads "
                                   "what drawing its icon left, which the port knows only for "
                                   "one cell (5b04:19a5)");
    int sx = x0 - combat->view_x, sy = y0 - combat->view_y;
    /* Byte counts: a unit is 4 bytes, 2 in CGA mode (127f:226c); the EGA's
     * blit (24fd) differs only in bytes 13-14, the unit x unscaled, which
     * no cone reads. */
    int unit = cx->game->display == COK_DISPLAY_CGA ? 2 : 4;
    uint16_t skip = (uint16_t)(3 * unit * (6 - sx)), width = (uint16_t)(3 * unit);
    uint16_t frame = (uint16_t)(24 * width);
    uint16_t offset = (uint16_t)(24 * 21 * unit * (sy + 1)); /* a cell row */
    uint8_t x_bytes = (uint8_t)(cx->game->display == COK_DISPLAY_EGA ? 3 * sx : 3 * unit * sx);
    const uint8_t left[16] = {0,    (uint8_t)skip, (uint8_t)(skip >> 8), (uint8_t)width, 0,
                              (uint8_t)frame, (uint8_t)(frame >> 8),
                              (uint8_t)offset, (uint8_t)(offset >> 8), 24, 0,
                              (uint8_t)(24 * sy), 0, x_bytes, 0, 0};
    memset(dirs, 0, 50);
    memcpy(dirs, left, sizeof left);
    return true;
}

/* 1903: the combatants in a cone from x0, y0 toward tx, ty, as the
 * targets, the selected character (the caster) left out. The aim is
 * pushed on, repeating the line's own steps, until the length walked (2 a
 * step, 3 a diagonal one) reaches len cells or it reaches the map's edge,
 * then kept on the map and pulled back to the first cell that blocks
 * sight (6b30:03f1) within range cells. The line to it gives the
 * combatants on its cells, nearest first, each once, though none after
 * one met a second time; for width 2 or more a line to the end's
 * neighbour on the right, by the direction of the last step that met one,
 * and for 3 or more the left, add theirs (side_lines); width 0xff those
 * within 3 of the end (6b30:08d8) instead.
 *
 * Bytes come from the stack, never set: the sight's range, and the side
 * where no one is on the line, which the caller gives (side -1 for one
 * not known: the run stops if the targets differ for any of its 256
 * values). For Fear (fear) they are what its flight left; for breath see
 * cok_cast_breath. Aimed at the caster's own cell, the directions are
 * what drawing its icon left (drawing_locals). */
static bool cone(cast *cx, int8_t x0, int8_t y0, int8_t tx, int8_t ty, uint8_t width,
                 uint8_t len, uint16_t range, int side)
{
    cok_adventure *game = cx->game;
    const cok_data_segment *D = cok_game_rules(game)->data;
    cok_combat *combat = &game->combat;
    cok_combat_line line = {.x0 = x0, .y0 = y0, .x1 = tx, .y1 = ty};
    cok_combat_line_start(&line);
    uint8_t dirs[50], k = 0;
    while (cok_combat_line_step(&line, cok_game_rules(game))) {
        if (k == 50)
            return undefined(game, "a cone's line of more than 50 steps runs past its "
                                   "directions (5b04:193a)");
        dirs[k++] = line.direction;
    }
    uint8_t last = (uint8_t)(k - 1), dist = line.length;
    if (k == 0 && !drawing_locals(cx, x0, y0, dirs)) return false;
    k = 0;
    while (dist < (uint8_t)(len * 2) && tx < 0x31 && tx > 0 && ty < 0x18 && ty > 0) {
        uint8_t d = dirs[k];
        if (d <= 7) dist = (uint8_t)(dist + ((d & 1) != 0 ? 3 : 2));
        tx = (int8_t)(tx + cok_cast_step_byte(D, (uint16_t)cok_data_offset(D, COK_DATA_STEP_X, d)));
        ty = (int8_t)(ty + cok_cast_step_byte(D, (uint16_t)cok_data_offset(D, COK_DATA_STEP_Y, d)));
        k = k == last ? 0 : (uint8_t)(k + 1);
    }
    clamp(&tx, &ty);
    /* dkk 5dc5:175d sets the sight's range to the length it walks to, the
     * doubled len as a byte ([bp+6], [bp-0x78]). */
    if (cok_game_rules(game)->casting.cone_range_length) range = (uint8_t)(len * 2);
    bool seen;
    if (!cok_combat_sight(combat, cok_game_rules(game), x0, y0, &tx, &ty, &range, &seen))
        return undefined(game, "terrain past the table is read (DS:1ee4, 6b30:03f1)");
    uint8_t list[32] = {0}, n = 1;
    bool again = false;
    line = (cok_combat_line){.x0 = x0, .y0 = y0, .x1 = tx, .y1 = ty};
    cok_combat_line_start(&line);
    while (cok_combat_line_step(&line, cok_game_rules(game))) {
        uint8_t occupant, terrain;
        cok_combat_cell(combat, (int8_t)line.x, (int8_t)line.y, &occupant, &terrain);
        if (occupant == 0) continue;
        if (n > 1) {
            for (uint8_t i = 1; i < n; ++i)
                if (list[i] == occupant) again = true;
        } else {
            again = false;
        }
        if (!again) {
            if (n > 30)
                return undefined(game, "a cone's list of more than 30 runs into its directions "
                                       "(5b04:1af3)");
            list[n++] = occupant;
        }
        side = line.direction;
    }
    if (width > 1 && width != 0xff) {
        static const char overrun[] = "a cone's list of more than 30 runs into its directions "
                                      "(5b04:18e7)";
        if (side >= 0) {
            if (!side_lines(combat, cok_game_rules(game), x0, y0, tx, ty, width, (uint8_t)side,
                            list))
                return undefined(game, overrun);
        } else {
            /* No one met, the byte not known: the same targets for every
             * byte, or a stop. */
            uint8_t first[32];
            for (unsigned d = 0; d <= 0xff; ++d) {
                uint8_t each[32];
                memcpy(each, list, sizeof each);
                if (!side_lines(combat, cok_game_rules(game), x0, y0, tx, ty, width, (uint8_t)d,
                                each))
                    return undefined(game, overrun);
                if (d == 0) memcpy(first, each, sizeof first);
                if (memcmp(first, each, sizeof first) != 0) {
                    const char *why = cok_game_rules(game)->casting.cone_side_unknown;
                    return unported(game, why != NULL
                                              ? why
                                              : "a cone's side lines come from the low byte of "
                                                "the heap offset of the CGA mirror's mask, which "
                                                "its last Move took (127f:0b94), not known to the "
                                                "port, and which changes its targets "
                                                "(5b04:1b2a)");
                }
            }
            memcpy(list, first, sizeof first);
        }
    }
    if (width == 0xff) {
        if (!cok_combat_list(combat, cok_game_rules(game), tx, ty, 3, 0xff, 1))
            return undefined(game, "the list of combatants around one (6b30:08d8) reads past "
                                   "its tables");
        if (combat->listed_count > 30)
            return undefined(game, "a cone's list of more than 30 runs into its directions "
                                   "(5b04:1c19)");
        for (uint8_t i = 1; i <= combat->listed_count; ++i) list[i] = combat->listed[i].index;
    }
    uint8_t m = 0;
    for (n = 1; list[n] != 0; ++n) {
        if (n > 30)
            return undefined(game, "a cone's list of 30 is read on into its directions "
                                   "(5b04:1cb1)");
        cok_character *p = combat->combatant[list[n]].character;
        if (p == cx->caster) continue;
        cx->targets[++m] = p;
    }
    game->spell_target_count = m;
    return true;
}

/* 44ed, Fear: a cone of width 3 and length 6 toward the spell's cell; each
 * in it, either side, throws (type 4); failing, effect 0x6f for the spell's
 * duration, run when removed, "runs in terror", and whatever became of the
 * effect it flees (+0x10) (with the entry's value 1, dkk 5dc5:4566, only
 * while it holds 0x6f after: 65cd:2687), the computer controls it
 * (+0x18b), a player's character turned (+0xe7 0xb3), and it forgets its
 * target; else it "is unaffected". */
static bool fear(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    const uint8_t *self = cx->caster->record;
    /* The cone's range and side, where no one is on its line: the return
     * offset 127f:2678's blit pushed there when the caster's terrain was
     * drawn back in its flight (0x2705, Tandy; 0x21d0 or 0x2458 in the
     * other modes: no limit in any), and the low byte of the data segment
     * that blit pushed, which depends on where DOS loaded the game (PSP +
     * 0x10 + 0x0bc6): 0xc6 for a PSP of 0xnnf0, as the emulator's (its load
     * segment 0x1000), assumed here, whose entries of the tables of
     * neighbours are the screen frame's bytes: the right 4 cells east of
     * the end, the left the end. (A probe of 88 Fear casts with no one on
     * the line found the same targets for all 256 bytes.) A caster not
     * shown after its flight leaves other bytes: the run stops. Where the
     * game's flight's bytes are not known (dkk, whose cone sets its range),
     * the side is tried at each of its values. */
    bool unknown = cok_game_rules(game)->casting.cone_stack_unknown;
    if (!cx->shown && !unknown)
        return undefined(game, "a cone's range and side come from the stack its caster's flight "
                               "left, the caster not shown (5b04:1a2c)");
    if (!cone(cx, cok_combat_x(combat, self), cok_combat_y(combat, self), game->spell_x,
              game->spell_y, 3, 6, 0x2705, unknown ? -1 : 0xc6))
        return false;
    uint8_t n = game->spell_target_count;
    for (uint8_t i = 1; i <= n && !game->vm.abort; ++i) {
        cok_character *t = cx->targets[i];
        bool saved;
        if (!cok_effects_save(&game->effects, t, 4, 0, &saved)) return effect_failed(game);
        if (saved) {
            if (!say_waiting(game, t, "is unaffected")) return false;
            continue;
        }
        uint16_t minutes;
        if (!cok_cast_duration(game, SPELL(FEAR), &minutes) ||
            !cok_cast_add_effect(game, t, EFFECT(TERROR), minutes, 0, true, 1, false,
                                 words(cx, "runs in terror")))
            return false;
        if (entry_value(cx) == 1 && FIND_EFFECT(t, TERROR) == NULL) continue;
        if (t->combat == NULL)
            return undefined(game, "a record with no combat record is written through NULL "
                                   "(5b04:45a7)");
        t->combat->forced = 1;
        cok_field_set8(L, t->record, COK_FIELD_COMPUTER, 1);
        if (cok_field_u8(L, t->record, COK_FIELD_NPC) <= 0x7f)
            cok_field_set8(L, t->record, COK_FIELD_NPC, 0xb3);
        t->combat->target = NULL;
    }
    return true;
}

/* 29de, Stinking Cloud: a cloud at the spell's cell (cok_cloud_stinking);
 * an entry of value 1 (dkk 5dc5:2934 for 0x5b) lays Cloud Kill's. */
static bool stinking_cloud(cast *cx)
{
    return cok_cloud_stinking(cx->game, cx->entry != NULL && cx->entry->value == 1);
}

/* Death Knights' band C spells (dkk 5dc5), each its routine. */

/* 1cbd's and 20f8's end: effect 0x0b (charmed) taken hold of, if t holds
 * it (60f4:01a8, 3f44:03cd). */
static bool charm_holds(cast *cx, cok_character *t)
{
    cok_adventure *game = cx->game;
    cok_effect *charm = FIND_EFFECT(t, CHARMED);
    return charm == NULL || cok_effects_run(&game->effects, t, EFFECT(CHARMED), charm) ||
           effect_failed(game);
}

/* The caster level and the caster's side in bit 7, Charm's value. */
static bool charm_value(cast *cx, uint8_t *value)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    uint8_t level;
    if (!level_of(cx->game, cx->game->effects.rolls.spell, &level)) return false;
    *value = (uint8_t)(level + (uint8_t)(cok_field_u8(L, cx->caster->record, COK_FIELD_HOSTILE) << 7));
    return true;
}

/* Say text about c and go on (65cd:1a21 with no wait). */
static bool say_now(cok_adventure *game, cok_character *c, const char *text)
{
    return cok_arena_say(game, c, text, 10, false);
}

/* dkk 1e4d, Charm Person/Mammal: the first target (none, nothing) of a
 * race below 7 (+0x20, signed) or with the creature flag 0x10, as Charm
 * Person but for any size: 0x0b valued as Charm's, run when removed, "is
 * Charmed" (DS:4570 + 4731), then taking hold; any other "is not
 * Charmed". */
static bool charm_mammal(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = cx->targets[1];
    if (t == NULL) return true;
    if (cok_field_s8(L, t->record, COK_FIELD_RACE) >= 7 &&
        (cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 0) & 0x10) == 0)
        return say_waiting(game, t, "is not Charmed");
    uint8_t value;
    return charm_value(cx, &value) && apply(cx, value, true, 0, 0, "is Charmed") &&
           charm_holds(cx, t);
}

/* dkk 1f70, Ressurection: the first target, dead (status 6), with a base
 * constitution (+0x18) above 0 and of a race above 1 (+0x20, signed),
 * loses its first poison (0x37), is okay and can act with its most hit
 * points (+0x28): "is ressurected" (DS:1f8f). */
static bool resurrection(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = first(cx);
    if (t == NULL) return false;
    uint8_t *r = t->record;
    if (cok_field_u8(L, r, COK_FIELD_STATUS) != 6 ||
        cok_field_u8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION) == 0 ||
        cok_field_s8(L, r, COK_FIELD_RACE) <= 1)
        return true;
    if (!remove_effect(game, t, NULL, EFFECT(POISONED))) return false;
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS));
    return say_waiting(game, t, "is ressurected");
}

/* dkk 4196, Raise Dead: the first target, dead or animated (status 6 or
 * 1), with a base constitution above 0 and of a race other than 0 and 1,
 * loses its first poison (effects being cured, DS:be75), is okay and can
 * act, a point of base constitution less (its constitution recomputed,
 * 638c:16d8 with 4) and 1 hit point: "is raised" (DS:2219). */
static bool raise_dead(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = first(cx);
    if (t == NULL) return false;
    uint8_t *r = t->record, status = cok_field_u8(L, r, COK_FIELD_STATUS);
    uint8_t con = cok_field_u8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION);
    uint8_t race = cok_field_u8(L, r, COK_FIELD_RACE);
    if ((status != 6 && status != 1) || con == 0 || race == 0 || race == 1) return true;
    game->effects.rolls.curing = 1;
    bool ok = remove_effect(game, t, NULL, EFFECT(POISONED));
    game->effects.rolls.curing = 0;
    if (!ok) return false;
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, COK_SCORE_CONSTITUTION, (uint8_t)(con - 1));
    if (!ability(game, t, COK_SCORE_CONSTITUTION)) return false;
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 1);
    return say_waiting(game, t, "is raised");
}

/* dkk 2326, Restoration: a drained level back (cok_train_restore) to the
 * first target. */
static bool restoration(cast *cx)
{
    cok_character *t = first(cx);
    return t != NULL && cok_train_restore(cx->game, t);
}

/* dkk 2d8e, Harm: the first target takes its hit points less 1d4 (a
 * byte), magic, with no saving throw (638c:1c52). */
static bool harm(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = first(cx);
    if (t == NULL) return false;
    game->effects.rolls.damage_type = 8;
    uint8_t d = roll(game, 1, 4);
    return cok_cast_damage(game, t,
                           (uint8_t)(cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS) - d), 0,
                           false);
}

/* dkk 3848, Heal: the first target (5dc5:2d6c, a cure that always fails:
 * "is cured." never said) cured (638c:1479) of blindness, "can see", and of
 * the entry's effect (0x3d), "regains intellect", its intelligence and
 * wisdom recomputed; then healed (638c:206f) to its most hit points less
 * 1d4, by none where that is not above what it has, "is healed" (the
 * three with no wait). */
static bool heal_spell(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = first(cx);
    if (t == NULL) return false;
    bool cured;
    if (!cure(game, t, EFFECT(BLIND), &cured) || (cured && !say_now(game, t, "can see")))
        return false;
    if (!cure(game, t, entry_value(cx), &cured)) return false;
    if (cured && (!say_now(game, t, "regains intellect") ||
                  !ability(game, t, COK_SCORE_INTELLIGENCE) || !ability(game, t, COK_SCORE_WISDOM)))
        return false;
    uint8_t *r = t->record, d = roll(game, 1, 4);
    unsigned hp = cok_field_u8(L, r, COK_FIELD_HIT_POINTS);
    unsigned most = cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS);
    uint8_t amount = hp + d > most ? 0 : (uint8_t)(most - hp - d);
    if (!cok_character_heal(r, cok_game_rules(game), amount, false, game->vm.mode)) return true;
    return say_now(game, t, "is healed");
}

/* dkk 398d, Death Spell: of 2 x 4d20 (a byte, DS:8953), each target in
 * turn by its hit dice (+0x30, signed: 0 counts 1, 1 2, 2-3 8, 4-5 16, 6
 * 16 up to 51 most hit points and 20 above, 7-8 20, any other 162,
 * DS:8954) while they last "drops dead" (DS:2191; 638c:00c8, status 6),
 * but those of creature flag 0x08 (+0x7b); those not slain are taken off
 * the list. Magic of type 0x40, no saving throw, no mirror image. */
static bool death_spell(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character **t = cx->targets;
    game->effects.rolls.images = 1;
    game->effects.rolls.damage_type = 0x40;
    uint8_t left = (uint8_t)(roll(game, 4, 20) * 2);
    uint8_t n = game->spell_target_count;
    for (uint8_t i = 1; i <= n && !game->vm.abort; ++i) {
        if (t[i] == NULL)
            return undefined(game, "a target taken off the list is read through NULL "
                                   "(dkk 5dc5:39e0)");
        const uint8_t *r = t[i]->record;
        int8_t hd = cok_field_s8(L, r, COK_FIELD_HIGHEST_LEVEL);
        uint8_t weight = hd == 0 ? 1 : hd == 1 ? 2 : hd >= 2 && hd <= 3 ? 8
                         : hd >= 4 && hd <= 5 ? 0x10
                         : hd == 6 ? (cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS) <= 0x33 ? 0x10 : 0x14)
                         : hd >= 7 && hd <= 8 ? 0x14 : 0xa2;
        if ((cok_field_u8_at(L, r, COK_FIELD_CREATURE_FLAGS, 1) & 8) == 0 && left >= weight) {
            left = (uint8_t)(left - weight);
            if (!cok_combat_kill(game, t[i], 6, "drops dead")) return false;
        } else {
            t[i] = NULL;
        }
    }
    return true;
}

/* The first target's magic resistance and effects on event 9 against
 * magic of type 0x40, with *amount (DS:be6c) as the sign: *t is the target
 * after (0x47 can turn it), false, ending the run, where it cannot be
 * carried out. */
static bool resisted(cast *cx, uint8_t amount, cok_character **t, bool *through)
{
    cok_adventure *game = cx->game;
    cok_rolls *r = &game->effects.rolls;
    r->damage_type = 0x40;
    if ((*t = first(cx)) == NULL) return false;
    r->amount = amount;
    if (!cok_effects_dispatch_at(&game->effects, t, 9)) return effect_failed(game);
    *through = r->amount != 0;
    return true;
}

/* dkk 3bb9, Disintegrate, and 40a6, Flesh to Stone: unless it resists
 * (event 9) or makes a saving throw of type 4, the first target is killed
 * (638c:00c8) with the entry's status (6, 7) and text ("disentegrates",
 * DS:21a6; "is turned to stone", 2204). */
static bool destroy(cast *cx)
{
    cok_adventure *game = cx->game;
    cok_character *t;
    bool through = false, made;
    if (!resisted(cx, 0xff, &t, &through)) return false;
    if (!through) return true;
    if (!save(game, t, 4, &made)) return false;
    return made || cok_combat_kill(game, t, entry_value(cx), words(cx, ""));
}

/* dkk 4248, Slay Living: unless it resists (event 9: "is unaffected"),
 * the first target, unless it makes a saving throw of type 4 or has the
 * creature flag 0x08 (+0x7b), "is slain" (DS:2224; status 6); else it takes
 * 2d8 + 1, magic. */
static bool slay_living(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t;
    bool through = false, made;
    if (!resisted(cx, 0x43, &t, &through)) return false;
    if (!through) return say_waiting(game, t, "is unaffected");
    if (!save(game, t, 4, &made)) return false;
    if (!made && (cok_field_u8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 1) & 8) == 0)
        return cok_combat_kill(game, t, 6, "is slain");
    game->effects.rolls.damage_type = 8;
    return cok_cast_damage(game, t, (uint8_t)(damage_roll(game, 2, 8) + 1), 0, false);
}

/* dkk 3cd1, Stone to Flesh: the first target, if stoned (status 7), is okay
 * and can act with 1 hit point, "is no longer a status" (DS:21bb, no
 * wait); in combat its body is taken back: the first entry from 1 that
 * holds it (the count not looked at) puts back the cell it covered, the
 * entries after it to the count move down one and the count is one less;
 * it is put back on the map (6f03:12a9, 6beb:10f3), and placed, the screen
 * centred on the spell's cell. Then the spell applied. */
static bool stone_to_flesh(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    cok_character *t = first(cx);
    if (t == NULL) return false;
    uint8_t *r = t->record;
    if (cok_field_u8(L, r, COK_FIELD_STATUS) == 7) {
        cok_field_set8(L, r, COK_FIELD_STATUS, 0);
        cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
        cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 1);
        if (!say_now(game, t, "is no longer a status")) return false;
        if (game->vm.mode == 5) {
            unsigned k = 0;
            while (k < COK_COMBAT_BODIES && combat->body[k].character != t) ++k;
            if (k == COK_COMBAT_BODIES)
                return undefined(game, "a body searched for past the bodies' table is matched "
                                       "against whatever follows it (dkk 5dc5:3d31)");
            if (combat->bodies == 0)
                return undefined(game, "a body taken back with none counted moves the 255 "
                                       "entries after it (dkk 5dc5:3d99)");
            cok_combat_body *b = &combat->body[k];
            if (b->x < 0 || b->x >= COK_COMBAT_WIDTH || b->y < 0 || b->y >= COK_COMBAT_HEIGHT)
                return undefined(game, "a body's cell is off the map (dkk 5dc5:3d95)");
            combat->cells[b->y][b->x] = b->cell;
            for (unsigned j = k; j + 1 < combat->bodies && j + 1 < COK_COMBAT_BODIES; ++j)
                combat->body[j] = combat->body[j + 1];
            --combat->bodies;
            bool placed;
            if (!cok_combat_place(combat, game->vm.mode, t, cok_game_rules(game),
                                  (uint8_t)cok_combat_x(combat, r), (uint8_t)cok_combat_y(combat, r),
                                  true, &placed))
                return undefined(game, "a record is placed outside the map's tables (6beb:10f3)");
            if (placed && !cok_arena_centre(game, game->spell_x, game->spell_y, 0, 8))
                return false;
        }
    }
    return apply(cx, 0, false, 0, 0, "");
}

/* dkk 4109, Dispel Evil: the caster gets the entry's effect (0x04) for the
 * spell's duration (638c:1f86, nothing said), then the spell applied, "is
 * affected" (its own, 0x22, on the caster). */
static bool dispel_evil(cast *cx)
{
    cok_adventure *game = cx->game;
    uint16_t minutes;
    return cok_cast_duration(game, cx->spell, &minutes) &&
           cok_cast_add_effect(game, cx->caster, entry_value(cx), minutes, 0, false, 0, false,
                               "") &&
           apply(cx, 0, false, 0, 0, "is affected");
}

/* dkk 42f1, Entangle: nothing in a 3D area (var 0x4be6); else each target
 * left in the list throws (type 4) and, as a save of kind 1 allows, gets
 * the entry's effect (6, held) for the spell's duration, "is entangled"
 * (DS:222f). */
static bool entangle(cast *cx)
{
    cok_adventure *game = cx->game;
    if (cok_ecl_var(&game->vm, COK_VAR_3D) != 0) return true;
    uint8_t n = game->spell_target_count;
    for (uint8_t i = 1; i <= n && !game->vm.abort; ++i) {
        cok_character *t = cx->targets[i];
        if (t == NULL) continue;
        bool made;
        uint16_t minutes;
        if (!save(game, t, 4, &made) || !cok_cast_duration(game, cx->spell, &minutes) ||
            !cok_cast_add_effect(game, t, entry_value(cx), minutes, 0, false, 1, made,
                                 "is entangled"))
            return false;
    }
    return true;
}

/* dkk 4962, Cone of Cold: a cone (5dc5:175d) of width 2 and the caster
 * level + 1 halved (at least 1) long toward the spell's cell, its side
 * where no one is on the line not known (as Fear's); level d4 + the level,
 * cold and magic, through the spell's apply. */
static bool cone_of_cold(cast *cx)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    const uint8_t *self = cx->caster->record;
    uint8_t level, len;
    if (!level_of(game, game->effects.rolls.spell, &level) ||
        !level_of(game, game->effects.rolls.spell, &len))
        return false;
    len = (uint8_t)((len + 1u) >> 1);
    if (len < 1) len = 1;
    if (!cone(cx, cok_combat_x(combat, self), cok_combat_y(combat, self), game->spell_x,
              game->spell_y, 2, len, 0, -1))
        return false;
    return apply(cx, 0, false, (uint8_t)(damage_roll(game, level, 4) + level), 0x0a, "");
}

/* dkk 4a04, Feeblemind: the first target's saving throw of type 4 (+0x2e)
 * a cleric's (+0x21 0) 1 easier, a mage's (5) 4 and anyone else's 2 harder
 * while the spell is applied (its effect, 0x44, nothing said); then if it
 * holds the entry's effect (0x44) that handler runs (638c:0185, with no
 * effect), and the saving throw is put back. */
static bool feeblemind(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = first(cx);
    if (t == NULL) return false;
    uint8_t *r = t->record, was = cok_field_u8_at(L, r, COK_FIELD_SAVING_THROW, 4);
    uint8_t klass = cok_field_u8(L, r, COK_FIELD_CLASS);
    cok_field_set8_at(L, r, COK_FIELD_SAVING_THROW, 4,
                      (uint8_t)(was + (klass == 0 ? 0xff : klass == 5 ? 4 : 2)));
    bool ok = apply(cx, 0, false, 0, 0, "");
    if (ok && cok_character_find_effect(t, entry_value(cx)) != NULL &&
        !cok_effects_run(&game->effects, t, entry_value(cx), NULL))
        ok = effect_failed(game);
    cok_field_set8_at(L, r, COK_FIELD_SAVING_THROW, 4, was);
    return ok;
}

/* dkk 4ad7, 0x60 (the Elixir of Youth's): the caster's age (+0x26, a word)
 * 1d4 + 1 less; below 18 it is 18, "is now 18 years old" (DS:226f), else
 * it "becomes younger" (2284). */
static bool youth(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    uint8_t *r = cx->caster->record;
    uint16_t age = (uint16_t)(cok_field_u16(L, r, COK_FIELD_AGE) - (roll(game, 1, 4) + 1u));
    if (age >= 18) {
        cok_field_set16(L, r, COK_FIELD_AGE, age);
        return say_waiting(game, cx->caster, "becomes younger");
    }
    cok_field_set16(L, r, COK_FIELD_AGE, 18);
    return say_waiting(game, cx->caster, "is now 18 years old");
}

/* dkk 4bd9, Power Word Stun: the first target, by its hit points, 1-30
 * for 4d4 minutes, 31-60 2d4, 61-90 1d4, else none, gets the spell's
 * effect (column 10, 6) at the caster level, as its save kind (column 8)
 * allows, with no throw: "is stunned" (DS:1d82). */
static bool power_word_stun(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = first(cx);
    if (t == NULL) return false;
    uint8_t hp = cok_field_u8(L, t->record, COK_FIELD_HIT_POINTS), minutes = 0, level;
    if (hp >= 1 && hp <= 30) minutes = roll(game, 4, 4);
    else if (hp >= 31 && hp <= 60) minutes = roll(game, 2, 4);
    else if (hp >= 61 && hp <= 90) minutes = roll(game, 1, 4);
    uint8_t spell = game->effects.rolls.spell;
    return level_of(game, spell, &level) &&
           cok_cast_add_effect(game, t, spell_byte(game, spell, 10), minutes, level, false,
                               spell_byte(game, spell, 8), false, "is stunned");
}

/* dkk 4c8a, Mass Charm: of twice the caster level in hit dice, the targets
 * in turn: one without the creature flag 2 (+0x7a) or larger than a man
 * (+0x29) "is unaffected"; one whose hit dice (+0x30) fit in what is left
 * throws (type 4) and as a save of kind 1 allows gets 0x0b (charmed) for
 * the spell's duration, valued as Charm's, run when removed, "is charmed",
 * then taking hold; until they are used up exactly. */
static bool mass_charm(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    uint8_t level;
    if (!level_of(game, game->effects.rolls.spell, &level)) return false;
    uint8_t most = (uint8_t)(level * 2), used = 0;
    bool done = false;
    for (uint8_t i = 1; i <= game->spell_target_count && !done && !game->vm.abort; ++i) {
        cok_character *t = cx->targets[i];
        if (t == NULL) continue;
        const uint8_t *r = t->record;
        if ((cok_field_u8_at(L, r, COK_FIELD_CREATURE_FLAGS, 0) & 2) == 0 ||
            cok_field_u8(L, r, COK_FIELD_SIZE) > 1) {
            if (!say_waiting(game, t, "is unaffected")) return false;
            continue;
        }
        uint8_t hd = cok_field_u8(L, r, COK_FIELD_HIGHEST_LEVEL);
        if (used + hd > most) continue;
        used = (uint8_t)(used + hd);
        done = used == most;
        uint16_t minutes;
        uint8_t value;
        bool made;
        if (!cok_cast_duration(game, game->effects.rolls.spell, &minutes) ||
            !charm_value(cx, &value) || !save(game, t, 4, &made) ||
            !cok_cast_add_effect(game, t, EFFECT(CHARMED), minutes, value, true, 1, made,
                                 "is charmed") ||
            !charm_holds(cx, t))
            return false;
    }
    return true;
}

/* dkk 4dd8, Otto's Irresitable Dance (by touch): the first target's stats
 * recomputed and its event 0x0b, then the caster's attack roll (638c:1010)
 * against its armour class; hit, it gets the entry's effects for the
 * spell's duration at the caster level, held (value, 6) and the armour 4
 * worse (count, 0x39), "begins to dance wildly" (DS:22ae). */
static bool dance(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_character *t = first(cx);
    if (t == NULL || !recompute(game, t)) return false;
    if (!cok_effects_dispatch_at(&game->effects, &t, 0x0b)) return effect_failed(game);
    bool hit;
    if (!cok_combat_hit(game, cx->caster, t, cok_field_u8(L, t->record, COK_FIELD_AC), &hit))
        return false;
    if (!hit) return true;
    const uint8_t ids[2] = {entry_value(cx), cx->entry != NULL ? cx->entry->count : 0};
    const char *texts[2] = {"", "begins to dance wildly"};
    for (int i = 0; i < 2; ++i) {
        uint16_t minutes;
        uint8_t level;
        if (!cok_cast_duration(game, cx->spell, &minutes) || !level_of(game, cx->spell, &level) ||
            !cok_cast_add_effect(game, t, ids[i], minutes, level, false, 0, false, texts[i]))
            return false;
    }
    return true;
}

/* dkk 4e81, Power Word Blind: the targets in turn, while those counted have
 * no more than 100 most hit points (+0x28) in all, each that fits is
 * blinded (0x21) for the spell's duration, "is blind" (DS:20b5); a 1d4 + 1
 * of minutes, ten times that below 51 counted, is rolled between the two
 * counts and not used. */
static bool power_word_blind(cast *cx)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    for (int pass = 0; pass < 2; ++pass) {
        uint8_t counted = 0;
        for (uint8_t i = 1; i <= game->spell_target_count && counted <= 100 && !game->vm.abort;
             ++i) {
            cok_character *t = cx->targets[i];
            if (t == NULL)
                return undefined(game, "a target taken off the list is read through NULL "
                                       "(dkk 5dc5:4eb7)");
            uint8_t most = cok_field_u8(L, t->record, COK_FIELD_MAX_HIT_POINTS);
            if (most > 100 || counted + most > 100) continue;
            counted = (uint8_t)(counted + most);
            uint16_t minutes;
            if (pass == 1 && (!cok_cast_duration(game, game->effects.rolls.spell, &minutes) ||
                              !cok_cast_add_effect(game, t, EFFECT(BLIND), minutes, 0, false, 0,
                                                   false, "is blind")))
                return false;
        }
        if (pass == 0) (void)roll(game, 1, 4); /* [bp-9], never read */
    }
    return true;
}

/* The port's handler of each kind (spells.h), which the game's table maps
 * its spell ids to (its spells section; Champions' DS:6e3a + 4 * spell, as
 * 5b04:58ed fills it). */
static handler_fn *const handlers[COK_CAST_HANDLERS] = {
    [COK_CAST_BLESS] = bless,
    [COK_CAST_CURSE] = curse,
    [COK_CAST_CURE_LIGHT] = cure_light,
    [COK_CAST_CAUSE_LIGHT] = cause_light,
    [COK_CAST_AFFECTED] = affected,
    [COK_CAST_PROTECTED] = protected,
    [COK_CAST_COLD_RESISTANT] = cold_resistant,
    [COK_CAST_BURNING_HANDS] = burning_hands,
    [COK_CAST_CHARM_PERSON] = charm_person,
    [COK_CAST_ENLARGE] = enlarge,
    [COK_CAST_REDUCE] = reduce,
    [COK_CAST_FRIENDS] = friends,
    [COK_CAST_MAGIC_MISSILE] = magic_missile,
    [COK_CAST_SHIELDED] = shielded,
    [COK_CAST_SHOCKING_GRASP] = shocking_grasp,
    [COK_CAST_SLEEP] = sleep_spell,
    [COK_CAST_HOLD] = hold,
    [COK_CAST_FIRE_RESISTANT] = fire_resistant,
    [COK_CAST_SILENCE] = silence,
    [COK_CAST_SLOW_POISON] = slow_poison,
    [COK_CAST_SNAKE_CHARM] = snake_charm,
    [COK_CAST_HAMMER] = hammer,
    [COK_CAST_INVISIBLE] = invisible,
    [COK_CAST_KNOCK] = knock,
    [COK_CAST_MIRROR_IMAGE] = mirror_image,
    [COK_CAST_WEAKENED] = weakened,
    [COK_CAST_STINKING_CLOUD] = stinking_cloud,
    [COK_CAST_STRENGTH] = strength,
    [COK_CAST_NOTHING] = nothing,
    [COK_CAST_CURE_BLINDNESS] = cure_blindness,
    [COK_CAST_BLINDED] = blinded,
    [COK_CAST_CURE_DISEASE] = cure_disease,
    [COK_CAST_DISEASED] = diseased,
    [COK_CAST_DISPEL_MAGIC] = dispel_magic,
    [COK_CAST_PRAYER] = prayer,
    [COK_CAST_REMOVE_CURSE] = remove_curse,
    [COK_CAST_BESTOW_CURSE] = bestow_curse,
    [COK_CAST_BLINK] = blink,
    [COK_CAST_FIREBALL] = fireball,
    [COK_CAST_HASTE] = haste,
    [COK_CAST_LIGHTNING_BOLT] = lightning_bolt,
    [COK_CAST_SLOW] = slow,
    [COK_CAST_SPEEDY] = speedy,
    [COK_CAST_CURE_SERIOUS] = cure_serious,
    [COK_CAST_GIANT_STRENGTH] = giant_strength,
    [COK_CAST_ITEM_BOLT] = item_bolt,
    [COK_CAST_PARALYZED] = paralyzed,
    [COK_CAST_POTION] = potion,
    [COK_CAST_ITEM_DAMAGE] = item_damage,
    [COK_CAST_CAUSE_SERIOUS] = cause_serious,
    [COK_CAST_NEUTRALIZE_POISON] = neutralize_poison,
    [COK_CAST_POISON] = poison_spell,
    [COK_CAST_STICKS_TO_SNAKES] = sticks_to_snakes,
    [COK_CAST_CHARM_MONSTERS] = charm_monsters,
    [COK_CAST_CONFUSION] = confusion,
    [COK_CAST_DIMENSION_DOOR] = dimension_door,
    [COK_CAST_FEAR] = fear,
    [COK_CAST_FIRE_SHIELD] = fire_shield,
    [COK_CAST_FUMBLE] = fumble,
    [COK_CAST_ICE_STORM] = ice_storm,
    [COK_CAST_EMPTY_TEXT] = empty_text,
    [COK_CAST_DICE] = dice,
    [COK_CAST_SAYING] = saying,
    [COK_CAST_MISSILES] = missiles_saying,
    [COK_CAST_CURE_CRITICAL] = cure_critical,
    [COK_CAST_CHARM_MAMMAL] = charm_mammal,
    [COK_CAST_RESURRECTION] = resurrection,
    [COK_CAST_RESTORATION] = restoration,
    [COK_CAST_HARM] = harm,
    [COK_CAST_HEAL] = heal_spell,
    [COK_CAST_DEATH_SPELL] = death_spell,
    [COK_CAST_DESTROY] = destroy,
    [COK_CAST_STONE_TO_FLESH] = stone_to_flesh,
    [COK_CAST_DISPEL_EVIL] = dispel_evil,
    [COK_CAST_RAISE_DEAD] = raise_dead,
    [COK_CAST_SLAY_LIVING] = slay_living,
    [COK_CAST_ENTANGLE] = entangle,
    [COK_CAST_CONE_OF_COLD] = cone_of_cold,
    [COK_CAST_FEEBLEMIND] = feeblemind,
    [COK_CAST_YOUTH] = youth,
    [COK_CAST_POWER_WORD_STUN] = power_word_stun,
    [COK_CAST_MASS_CHARM] = mass_charm,
    [COK_CAST_DANCE] = dance,
    [COK_CAST_POWER_WORD_BLIND] = power_word_blind,
};

/* 5b04:127e: the targets outside combat, by byte 7 (the game's values, its
 * spells section's target_*): 1 the caster; 2 one picked ("Cast Spell on
 * whom"), starting from the last target (DS:710b, the caster if none); 4
 * the whole party. Returns whether there are any;
 * false with game->vm.abort set when input ended. */
static bool target(cast *cx)
{
    cok_adventure *game = cx->game;
    if (game->spell_target == NULL) game->spell_target = cx->caster->record;
    cx->targets[1] = cx->caster;
    game->spell_target_count = 1;
    const cok_rules_spells *S = &cok_game_rules(game)->spells;
    uint8_t kind = spell_byte(game, cx->spell, 7);
    if (kind == S->target_caster) return true;
    if (kind == S->target_one) {
        cok_adventure_redraw(game);
        bool ended;
        uint8_t *picked = cok_adventure_pick(game, cok_game_rules(game)->casting.on_whom,
                                             game->spell_target, true, &ended);
        if (ended) return false;
        game->spell_target = picked;
        cx->targets[1] = member_of(game, picked);
        if (cx->targets[1] == NULL) {
            game->spell_target_count = 0;
            return false;
        }
        return true;
    }
    if (kind == S->target_party) {
        /* The whole list from DS:609a, monsters loaded too. */
        for (size_t i = 0; i < game->party.count; ++i) cx->targets[i + 1] = game->party.members[i];
        game->spell_target_count = (uint8_t)game->party.count;
        return true;
    }
    return false;
}

/* Combat: the targets (432f:2337 with 210b and 1eed) and the cast's
 * flight (5b04:1415). */

bool cok_cast_range(cok_adventure *game, uint8_t spell, uint8_t *range)
{
    uint8_t base = spell_byte(game, spell, 2), per = spell_byte(game, spell, 3), level = 6;
    if (game->effects.rolls.item == 0 && !level_of(game, spell, &level)) return false;
    uint8_t r = (uint8_t)(base + per * level);
    if (r == 0 && spell_byte(game, spell, 6) != 0) r = 1;
    if (r == 0xff) r = 1;
    *range = r;
    return true;
}

bool cok_cast_wounded_ally(cok_adventure *game, cok_character *c, cok_character **ally)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    cok_character *best = NULL;
    uint8_t lowest = 0xff, body = 0;
    for (unsigned d = 0; d <= 8; ++d) {
        int8_t x = (int8_t)(cok_combat_x(combat, c->record) + cok_step_x[d]);
        int8_t y = (int8_t)(cok_combat_y(combat, c->record) + cok_step_y[d]);
        uint8_t occupant, terrain;
        cok_combat_cell(combat, x, y, &occupant, &terrain);
        if (occupant > 0) {
            cok_character *o = combat->combatant[occupant].character;
            if (o == NULL)
                return undefined(game, "a cell's combatant has no record (432f:1f8d)");
            const uint8_t *r = o->record;
            if (cok_field_u8(L, r, COK_FIELD_HOSTILE) !=
                    cok_field_u8(L, c->record, COK_FIELD_HOSTILE) ||
                cok_field_u8(L, r, COK_FIELD_HIT_POINTS) >=
                    cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS))
                continue;
            if (cok_field_u8(L, r, COK_FIELD_HIT_POINTS) < lowest ||
                (o == c && cok_field_u8(L, r, COK_FIELD_HIT_POINTS) <
                               cok_field_u8(L, r, COK_FIELD_MAX_HIT_POINTS) >> 1)) {
                best = o;
                lowest = cok_field_u8(L, r, COK_FIELD_HIT_POINTS);
            }
        } else if (terrain == COK_COMBAT_BODY) {
            for (uint8_t b = 1; b <= combat->bodies; ++b) {
                if (b > COK_COMBAT_BODIES)
                    return undefined(game, "a body past the table's eighth is read (432f:2043)");
                const cok_combat_body *e = &combat->body[b - 1];
                if (e->character == NULL) continue;
                uint8_t status = cok_field_u8(L, e->character->record, COK_FIELD_STATUS);
                if (status >= 6 && status <= 8) continue; /* 432f:1ecd */
                if (e->x == x && e->y == y) body = b;
            }
        }
    }
    *ally = lowest >= 8 && body != 0 ? combat->body[body - 1].character : best;
    return true;
}

bool cok_cast_reflect(cok_adventure *game, cok_character *c, cok_character **caster)
{
    cok_combat *combat = &game->combat;
    cok_character *selected = member_of(game, game->vm.character);
    if (selected == NULL)
        return undefined(game, "a spell is turned back on no selected character (3f44:2404)");
    if (!cok_arena_say(game, c, "reflects the spell", 10, false)) return false;
    game->spell_x = cok_combat_x(combat, selected->record);
    game->spell_y = cok_combat_y(combat, selected->record);
    cok_character **t = game->spell_targets;
    for (uint8_t i = 1; i <= game->spell_target_count; ++i)
        if (t[i] == c) t[i] = selected;
    if (t[1] == &cok_arena_freed)
        return undefined(game, "a spell is turned back toward a first target freed since, whose "
                               "cell is read where the heap may have put another (3f44:24af)");
    int8_t x, y;
    if (!cok_arena_missile_frames(game, 0x12) || !cell(game, t[1], &x, &y) ||
        !cok_arena_missile(game, cok_combat_x(combat, c->record), cok_combat_y(combat, c->record),
                           x, y, 1, 0x1e))
        return false;
    *caster = selected;
    return true;
}

/* 432f:210b: one target for the cast, picked for the selected character
 * (the caster). The player aims (432f:3b80) within the spell's range
 * (5b04:0ecb), not attacking, at an empty cell too where square, at a
 * creature unless the spell is Dimension Door (0x53); the pick, or none,
 * becomes the caster's target (+0x0a). The computer takes itself for a
 * spell not hostile (byte 14), or for Cure Light Wounds (3) the ally
 * cok_cast_wounded_ally finds; else a target within the range that
 * 432f:3f9f picks afresh, unless that one is helpless (6346:0cdb) and the
 * spell's effect (byte 10) is one of those that make it so (DS:200c);
 * in a game of COK_CAST_PICK_DEATH_KNIGHTS, pick_one or pick_area. With
 * a pick, the target's cell becomes the spell's (DS:710f, 7110); with
 * none, *res is cleared. */
/* dkk 5340:1da5: one within the spell's range that 5340:3cac picks afresh
 * among c's own side for a spell not hostile (column 14 0), else among the
 * other, if the spell would do it some good (5340:3fd5). */
static bool pick_one(cast *cx, bool *found, cok_combat_aimed *res)
{
    cok_adventure *game = cx->game;
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_character *c = cx->caster;
    bool allies = spell_byte(game, cx->spell, 14) == 0, picked;
    uint8_t range;
    if (!cok_cast_range(game, cx->spell, &range) ||
        !cok_combat_pick_target_side(game, c, range, false, true, allies, &picked))
        return false;
    if (!picked) return true;
    uint8_t *record = cok_character_combat(c)->target;
    cok_character *t = record != NULL ? member_of(game, record) : NULL;
    if (t == NULL)
        return undefined(game, "the computer's target is not in the list (dkk 5340:1da5)");
    uint8_t side = allies ? cok_field_u8(L, c->record, COK_FIELD_HOSTILE)
                          : cok_combat_opposite(c, cok_game_rules(game));
    int8_t good;
    if (!cok_ai_worth(game, side, cx->spell, t, &good)) return false;
    if (good <= 0) return true;
    res->target = record;
    *found = true;
    return cell(game, t, &res->x, &res->y);
}

/* dkk 5340:44f8: for an area spell the computer aims at the cell whose
 * area (radius column 6 - 8, one less for Fireball 0x2f and Delay Blast
 * Fireball 0x6c where var COK_VAR_3D is 0) does the most good (5340:3fd5's
 * sums over each combatant that can act in it, on the side the spell is
 * for), among the cells around c within its range (at most 9 with the
 * radius; past that around c's target) that can see c within it; a tie
 * with some good is taken on a d100 below 25 (65cd:0000). None does any
 * good: none. */
static bool pick_area(cast *cx, bool *found, cok_combat_aimed *res)
{
    cok_adventure *game = cx->game;
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    const cok_data_segment *D = rules->data;
    cok_combat *combat = &game->combat;
    cok_character *c = cx->caster;
    uint8_t spell = cx->spell;
    uint8_t side = spell_byte(game, spell, 14) == 0 ? cok_field_u8(L, c->record, COK_FIELD_HOSTILE)
                                                    : cok_combat_opposite(c, rules);
    uint8_t radius = (uint8_t)(spell_byte(game, spell, 6) - 8);
    if ((spell == 0x2f || spell == 0x6c) && cok_ecl_var(&game->vm, COK_VAR_3D) == 0) --radius;
    uint8_t range;
    if (!cok_cast_range(game, spell, &range)) return false;
    const uint8_t *centre = NULL;
    uint8_t reach = (uint8_t)(radius + range);
    if (reach > 9) {
        reach = 9;
        centre = cok_character_combat(c)->target;
    }
    uint8_t inner = (uint8_t)(reach - radius);
    if (centre == NULL) centre = c->record;
    int8_t x0 = cok_combat_x(combat, centre), y0 = cok_combat_y(combat, centre);
    int8_t left = (int8_t)(x0 - reach), right = (int8_t)(x0 + reach);
    int8_t top = (int8_t)(y0 - reach), bottom = (int8_t)(y0 + reach);
    int8_t in_left = (int8_t)(x0 - inner), in_right = (int8_t)(x0 + inner);
    int8_t in_top = (int8_t)(y0 - inner), in_bottom = (int8_t)(y0 + inner);
    /* 19 by 19 sums, by x then y around the centre (GetMem(0x169)). */
    uint8_t sums[0x169] = {0};
    for (size_t n = 0; n < game->party.count; ++n) {
        cok_character *e = game->party.members[n];
        int8_t ex = cok_combat_x(combat, e->record), ey = cok_combat_y(combat, e->record);
        if (cok_field_u8(L, e->record, COK_FIELD_ACTIVE) == 0 || ex < left || ex > right ||
            ey < top || ey > bottom)
            continue;
        int8_t good;
        if (!cok_ai_worth(game, side, spell, e, &good)) return false;
        int8_t first = (int8_t)-radius, last = (int8_t)radius;
        if (first + ey < in_top) first = (int8_t)(in_top - ey);
        if (in_bottom < (int8_t)radius + ey) last = (int8_t)(in_bottom - ey);
        for (int dy = first; dy <= last; ++dy) {
            uint8_t half_byte;
            if (!cok_data_byte(D,
                               (uint16_t)cok_data_offset2(D, COK_DATA_AREA_ROWS, dy, radius),
                               &half_byte))
                return undefined(game, "an area's row past its table is read (dkk DS:0648, "
                                       "5340:44f8)");
            int8_t half = (int8_t)half_byte;
            int8_t from = (int8_t)(ex - half), to = (int8_t)(ex + half);
            if (from < in_left) from = in_left;
            if (to > in_right) to = in_right;
            for (int x = from; x <= to; ++x) {
                int at = (x - x0) * 0x13 + (dy + ey - y0) + 0xb4;
                sums[at] = (uint8_t)(sums[at] + (uint8_t)good);
            }
        }
    }
    int8_t px = cok_combat_x(combat, c->record), py = cok_combat_y(combat, c->record);
    int8_t best = 0, bx = 0, by = 0;
    for (int dx = -(int)inner; dx <= (int)inner; ++dx)
        for (int dy = -(int)inner; dy <= (int)inner; ++dy) {
            int8_t v = (int8_t)sums[dx * 0x13 + dy + 0xb4];
            if (!(v > best || (v == best && v > 0 && cok_tp_random(&game->vm.seed, 100) < 0x19)))
                continue;
            int tx = x0 + dx, ty = y0 + dy;
            if (tx < 0 || tx > 0x31 || ty < 0 || ty >= 0x18) continue;
            int8_t sx = px, sy = py;
            uint16_t sight = range;
            bool seen;
            if (!cok_combat_sight(combat, rules, (int8_t)tx, (int8_t)ty, &sx, &sy, &sight, &seen))
                return undefined(game, "terrain past the table is read (dkk 6e48:03ec, "
                                       "5340:44f8)");
            if (!seen) continue;
            bx = (int8_t)dx;
            by = (int8_t)dy;
            best = v;
        }
    res->target = NULL;
    if (best <= 0) return true;
    *found = true;
    res->x = (int8_t)(x0 + bx);
    res->y = (int8_t)(y0 + by);
    return true;
}

static bool pick(cast *cx, bool square, bool *found, cok_combat_aimed *res)
{
    cok_adventure *game = cx->game;
    cok_character *c = cx->caster;
    *found = false;
    uint8_t range;
    if (!cx->ai) {
        if (!cok_cast_range(game, cx->spell, &range) ||
            !cok_combat_aim(game, c, range, 0, square, !IS_SPELL(cx->spell, DIMENSION_DOOR), found,
                            res))
            return false;
        if (game->vm.abort) return true;
        cok_combat_record *cr = c->combat;
        if (cr == NULL)
            return undefined(game, "a caster with no combat record is written through NULL "
                                   "(432f:2165)");
        cr->target = res->target;
    } else if (cok_game_rules(game)->casting.computer_pick == COK_CAST_PICK_DEATH_KNIGHTS) {
        /* dkk 5340:1eeb: one target, also for a line (column 6 of 8); else
         * the best cell for the area. */
        if (!square || spell_byte(game, cx->spell, 6) == 8) {
            if (!pick_one(cx, found, res)) return false;
        } else if (!pick_area(cx, found, res)) {
            return false;
        }
    } else if (spell_byte(game, cx->spell, 14) == 0) {
        cok_character *t = c;
        if (IS_SPELL(cx->spell, CURE_LIGHT_WOUNDS) && !cok_cast_wounded_ally(game, c, &t))
            return false;
        if (t != NULL) {
            res->target = t->record;
            if (!cell(game, t, &res->x, &res->y)) return false;
            *found = true;
        }
    } else {
        if (!cok_cast_range(game, cx->spell, &range)) return false;
        bool picked;
        if (!cok_combat_pick_target(game, c, range, false, true, &picked)) return false;
        if (picked) {
            uint8_t *record = cok_character_combat(c)->target;
            cok_character *t = record != NULL ? member_of(game, record) : NULL;
            if (t == NULL)
                return undefined(game, "the computer's target is not in the list (432f:2235)");
            bool keep = true;
            if (cok_combat_helpless(t, cok_game_rules(game))) {
                const cok_data_segment *D = cok_game_rules(game)->data;
                for (unsigned k = 0; k < cok_data_count(D, COK_DATA_HELPLESS, 0); ++k)
                    if (cok_data_u8_at(D, COK_DATA_HELPLESS, k) == spell_byte(game, cx->spell, 10))
                        keep = false;
            }
            if (keep) {
                res->target = record;
                if (!cell(game, t, &res->x, &res->y)) return false;
                *found = true;
            }
        }
    }
    if (*found) {
        game->spell_x = res->x;
        game->spell_y = res->y;
    } else {
        *res = (cok_combat_aimed){NULL, 0, 0};
    }
    return true;
}

/* A pick already in the list (entries 1 to n). */
static bool listed_already(const cast *cx, uint8_t n, const uint8_t *record)
{
    for (uint8_t i = 1; i <= n; ++i)
        if ((cx->targets[i] != NULL ? cx->targets[i]->record : NULL) == record) return true;
    return false;
}

/* The record a pick names, a member of the list, or NULL for none. */
static bool picked_member(cast *cx, const cok_combat_aimed *res, cok_character **t)
{
    *t = NULL;
    if (res->target == NULL) return true;
    *t = member_of(cx->game, res->target);
    if (*t == NULL) return undefined(cx->game, "a spell's target is not in the list (432f:2337)");
    return true;
}

/* Redraw the cell of a pick (6beb:02aa). */
static bool redraw_pick(cast *cx, cok_character *t)
{
    int8_t x, y;
    return cell(cx->game, t, &x, &y) && cok_arena_redraw_cell(cx->game, x, y);
}

/* 432f:2337, the targets in combat (DS:6e3a in a battle), by the low
 * nibble k of byte 6 of the spell table: 0 the caster; 5 picks (Faerie
 * Fire, Charm Monsters) while their weight is within an allowance, the
 * caster level for Faerie Fire, else 2d4; 0x0f (Silence) one pick, its
 * target alone, or with none those at the cell (radius (k >> 4), 0; dkk
 * byte 6 >> 4); 8 to 0x0e a cell and everyone within byte 6 & 7 of it,
 * either side; else up to (byte 6 & 3) + 1 separate picks, Hold Person
 * refusing the caster. *done is cleared where none was picked, but never
 * for k 5. Death Knights' (5340:1ff7) clears the list first. */
static bool combat_targets(cast *cx, bool *done)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_rolls *r = &game->effects.rolls;
    cok_character **t = cx->targets;
    *done = true;
    /* dkk 5340:1ff7 clears the list first (1a07:1ad4). */
    if (cok_game_rules(game)->casting.targets_cleared)
        for (size_t i = 1; i <= COK_PARTY_RECORDS; ++i) t[i] = NULL;
    game->spell_target_count = 0;
    r->images = 0;
    if (!cell(game, cx->caster, &game->spell_x, &game->spell_y)) return false;
    uint8_t kind = spell_byte(game, cx->spell, 6) & 0x0f;
    cok_combat_aimed res = {NULL, 0, 0};
    bool found;
    cok_character *p;
    if (kind == 0) {
        t[1] = cx->caster;
        game->spell_target_count = 1;
        return true;
    }
    if (kind == 5) {
        uint8_t total = 0, picks = 0, allowance;
        if (IS_SPELL(cx->spell, ENTANGLE)) {
            if (!level_of(game, 0x4f, &allowance)) return false;
        } else {
            allowance = roll(game, 2, 4);
        }
        bool stop = false;
        do {
            if (!pick(cx, false, &found, &res)) return false;
            if (game->vm.abort) return true;
            if (!found) {
                stop = true;
                continue;
            }
            if (!picked_member(cx, &res, &p)) return false;
            if (!listed_already(cx, picks, res.target)) {
                t[++picks] = p;
                if (!cell(game, p, &game->spell_x, &game->spell_y)) return false;
                ++game->spell_target_count;
                if (p == NULL)
                    return undefined(game, "a pick of no creature is weighed through NULL "
                                           "(432f:2484)");
                if (!IS_SPELL(cx->spell, ENTANGLE)) {
                    int8_t hd = cok_field_s8(L, p->record, COK_FIELD_HIGHEST_LEVEL);
                    total = (uint8_t)(total + (hd == 0 || hd == 1 ? 1
                                               : hd == 2             ? 2
                                               : hd == 3             ? 4
                                                                     : 8));
                } else {
                    uint8_t size = cok_field_u8(L, p->record, COK_FIELD_SIZE);
                    total = (uint8_t)(total + (size == 1                 ? 1
                                               : size == 2 || size == 3 ? 2
                                               : size == 4              ? 4
                                                                        : 0));
                }
                if (picks > 1 && total > allowance) stop = true;
            } else if (cx->ai) {
                --allowance;
            } else {
                cok_camp_notice(game, "Already been targeted"); /* 6346:1827 */
            }
            if (!redraw_pick(cx, p)) return false;
        } while (!stop && allowance != 0);
        return true;
    }
    if (kind == 0x0f) {
        if (!pick(cx, false, &found, &res)) return false;
        if (game->vm.abort) return true;
        if (!found) {
            *done = false;
            return true;
        }
        uint8_t *aimed = cok_character_combat(cx->caster)->target;
        if (aimed != NULL) {
            t[1] = member_of(game, aimed);
            if (t[1] == NULL)
                return undefined(game, "a spell's target is not in the list (432f:2580)");
            game->spell_target_count = 1;
            return true;
        }
        /* Champions' radius is the low nibble shifted, 0; dkk's the high
         * nibble. */
        uint8_t byte6 = spell_byte(game, cx->spell, 6);
        return area(cx, cok_game_rules(game)->casting.silence_radius ? (uint8_t)(byte6 >> 4)
                                                                     : (uint8_t)((byte6 & 0x0f) >> 4));
    }
    if (kind >= 8 && kind <= 0x0e) {
        if (!pick(cx, true, &found, &res)) return false;
        if (game->vm.abort) return true;
        if (!found) {
            *done = false;
            return true;
        }
        return area(cx, spell_byte(game, cx->spell, 6) & 7);
    }
    uint8_t left = (uint8_t)((spell_byte(game, cx->spell, 6) & 3) + 1), picks = 0;
    while (left > 0) {
        if (!pick(cx, false, &found, &res)) return false;
        if (game->vm.abort) return true;
        if (!found) {
            left = 0;
            continue;
        }
        if (!picked_member(cx, &res, &p)) return false;
        const uint8_t *self = cx->caster->record;
        bool again = listed_already(cx, picks, res.target) ||
                     ((IS_SPELL(cx->spell, HOLD_PERSON) || IS_SPELL(cx->spell, HOLD_PERSON_MAGE)) &&
                      res.target == self);
        if (!again) {
            t[++picks] = p;
            --left;
            if (!cell(game, p, &game->spell_x, &game->spell_y)) return false;
        } else if (!cx->ai) {
            cok_camp_notice(game, res.target == self ? "Cannot target yourself"
                                                     : "Already been targeted"); /* 6346:1827 */
        } else {
            --left;
        }
        if (!redraw_pick(cx, p)) return false;
    }
    game->spell_target_count = picks;
    if (picks == 0) {
        /* Entry 0 (DS:6fe7) is the handler table's last pointer's bytes
         * and the count: a pointer to no record, whose cell is entry 0's
         * of DS:623f, which nothing reads before the next cast sets it. */
        *done = false;
        game->spell_x = game->combat.combatant[0].x;
        game->spell_y = game->combat.combatant[0].y;
        return true;
    }
    return cell(game, t[picks], &game->spell_x, &game->spell_y);
}

/* Turbo Pascal's Random as a real (1a07:1602): the seed advanced, over
 * 2^32. */
static double random_real(cok_adventure *game)
{
    cok_tp_random(&game->vm.seed, 0);
    return (double)game->vm.seed / 4294967296.0;
}

/* dkk 65cd:39bd: the burst of a spell that has one (casting's bursts) on
 * its cell after its flight: the screen centred there (6f03:0b0e), the
 * burst's sound, its pictures from icon slot slot (65cd:1bd5: ready,
 * ready mirrored, attacking, attacking mirrored); then for rings k = 1 to
 * 3 * n + 1, 2k - 1 sparks each at an angle of Random * 2 * pi, Trunc of
 * its cosine and sine times k units from the cell's (kept 3 units a cell
 * past the view's centring at the map's edges), each within 9 units drawn
 * (frame Random(4)), each ring shown; then the screen centred again. The
 * reals are doubles here (the original's Real48 Cos and Sin): a spark
 * would land elsewhere only within about 1e-10 of a unit's edge. */
static bool burst_of(cok_adventure *game, uint8_t slot, uint8_t n);

static bool burst(cast *cx)
{
    cok_adventure *game = cx->game;
    const cok_rules_casting *K = &cok_game_rules(game)->casting;
    const cok_rules_burst *b = NULL;
    for (unsigned i = 0; i < K->burst_count; ++i)
        if (K->bursts[i].spell == cx->spell) b = &K->bursts[i];
    if (b == NULL) return true;
    return burst_of(game, b->slot, cok_ecl_var(&game->vm, COK_VAR_3D) != 0 ? b->n_3d : b->n);
}

/* 65cd:39bd itself: n and the icon slot given. */
static bool burst_of(cok_adventure *game, uint8_t slot, uint8_t n)
{
    const cok_rules_casting *K = &cok_game_rules(game)->casting;
    int8_t x = game->spell_x, y = game->spell_y;
    if (!cok_arena_centre(game, x, y, 0xff, 8)) return false;
    cok_arena_sound(game, K->burst_sound);
    static const uint8_t images[4] = {0, 0, 1, 1}, mirrors[4] = {0, 1, 0, 1};
    for (uint8_t frame = 0; frame < 4; ++frame)
        if (!cok_arena_missile_frame(game, slot, images[frame], frame, mirrors[frame] != 0))
            return false;
    int8_t ox = x < 3 ? (int8_t)((x - 3) * 3) : x > 0x2e ? (int8_t)((x - 0x2e) * 3) : 0;
    int8_t oy = y < 3 ? (int8_t)((y - 3) * 3) : y > 0x15 ? (int8_t)((y - 0x15) * 3) : 0;
    const double pi = 3.14159265358979323846;
    uint8_t rings = (uint8_t)(n * 3 + 1);
    for (unsigned k = 1; k <= rings; ++k) {
        for (unsigned j = 0; j < 2 * k - 1; ++j) {
            double angle = random_real(game) * 2.0 * pi;
            int8_t sx = (int8_t)((long)(cos(angle) * k) + ox);
            int8_t sy = (int8_t)((long)(sin(angle) * k) + oy);
            if (sx < -9 || sx > 9 || sy < -9 || sy > 9) continue;
            uint8_t frame = (uint8_t)cok_tp_random(&game->vm.seed, 4);
            if (!cok_arena_missile_draw(game, frame, sx + 9, sy + 9)) return false;
        }
        if (!cok_arena_show(game)) return false;
    }
    return cok_arena_centre(game, x, y, 0xff, 8);
}

/* A yes or no (67b5:177f from No, in colour; dkk 6a69:2048 from Yes, in
 * 13). */
static int ask(cok_adventure *game, const char *prompt, uint8_t colour)
{
    if (cok_game_rules(game)->casting.ask_yes) return cok_camp_ask(game, prompt, 13, true);
    return cok_camp_yes_no(game, prompt, colour);
}

/* 5b04:1415's flight in combat: the spell's missile (icon slot 0x12), the
 * caster turned toward the spell's cell in its casting pose, sound 0x0b
 * for Fireball, 8 for Lightning Bolt, else 2 (DS:1e5e, 1e58, 1e4c), the
 * missile flown, the burst of one that has one (dkk), and the caster, if
 * shown, drawn back ready. */
static bool fly(cast *cx)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    cok_character *c = cx->caster;
    if (!cok_arena_missile_frames(game, 0x12)) return false;
    int8_t x = cok_combat_x(combat, c->record), y = cok_combat_y(combat, c->record);
    uint8_t dir = 0;
    for (;;) {
        bool in;
        if (!cok_combat_in_arc(x, y, game->spell_x, game->spell_y, dir, &in))
            return undefined(game, "no direction holds the spell's cell (6b30:054a)");
        if (in) break;
        ++dir;
    }
    combat->show_actions = true;
    if (!cok_arena_pose(game, c, dir, 1, false)) return false;
    cok_arena_sound(game, IS_SPELL(cx->spell, FIREBALL)         ? 0x0b
                          : IS_SPELL(cx->spell, LIGHTNING_BOLT) ? 8
                                                               : 2);
    if (!cok_arena_missile(game, x, y, game->spell_x, game->spell_y, 4, 0x1e) || !burst(cx))
        return false;
    bool shown;
    if (!cok_combat_visible(combat, cok_game_rules(game), c->record, false, &shown))
        return undefined(game, "a size past the footprints is read after them (6beb:06ef)");
    cx->shown = shown;
    if (!shown) return true;
    uint8_t facing = cok_character_combat(c)->facing;
    return cok_arena_pose(game, c, facing, 1, true) && cok_arena_pose(game, c, facing, 0, false);
}

/* 5b04:57eb: c "casts" or "miscasts" spell; in combat it "Casts a Spell"
 * (casting's casts_a_spell) whatever the verb (row 10, a pause), and
 * "Spell:" and the spell's name go on row 23. */
static bool announce_spell(cok_adventure *game, cok_character *c, const char *verb, uint8_t spell)
{
    if (game->vm.mode != 5) return cok_camp_spell_message(game, c->record, verb, spell);
    const char *name = cok_spell_name(cok_game_rules(game), spell);
    if (name == NULL)
        return undefined(game, "a spell with no name; 5b04:57eb would print the data after the "
                               "names");
    if (!cok_arena_say(game, c, cok_game_rules(game)->casting.casts_a_spell, 10, true))
        return false;
    cok_picture_fill(&game->screen, 0, 0x17 * 8, 40, 8, 0); /* 1128:07e6 */
    char text[64];
    snprintf(text, sizeof text, "Spell:%s", name);
    cok_adventure_log(game, "print", text);
    cok_text_string(&game->screen, &game->font, text, 0, 0x17, 10, 0); /* 1521:0353 */
    return true;
}

bool cok_cast_on(cok_adventure *game, uint8_t spell, cok_character *target, bool set_spell)
{
    const cok_rules_spells *S = &cok_game_rules(game)->spells;
    if (spell == 0 || spell >= S->count)
        return undefined(game, "a spell past the handler table is run");
    const cok_rules_cast *handler = &S->cast[spell];
    if (handler->unported != NULL) {
        cok_adventure_fail(game, COK_ECL_UNPORTED, "not yet ported: %s's spell %u, %s (%s)",
                           cok_game_rules(game)->text.name, spell, S->names[spell - 1],
                           handler->unported);
        return false;
    }
    if (handler->handler == COK_CAST_NONE)
        return undefined(game, "a spell cast only in combat is run outside it");
    game->spell_targets[1] = target; /* the first target alone; the count stays */
    cast cx = {.game = game, .caster = target, .spell = spell, .entry = handler,
               .targets = game->spell_targets};
    /* The temple sets the spell (dkk 3999:0293) and leaves it set after,
     * where a cast clears it. */
    if (set_spell) game->effects.rolls.spell = spell;
    bool ok = handlers[handler->handler](&cx);
    return ok && !game->vm.abort;
}

void cok_cast_spell(cok_adventure *game, uint8_t spell, bool ai, bool announce, uint8_t frame,
                    bool *done)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *r = &game->effects.rolls;
    cast cx = {.game = game, .caster = member_of(game, game->vm.character), .spell = spell,
               .frame = frame, .ai = ai, .targets = game->spell_targets};
    if (cx.caster == NULL) {
        undefined(game, "casting with no character selected reads through NULL (5b04:1415)");
        return;
    }
    const cok_rules_spells *S = &cok_game_rules(game)->spells;
    if (spell == 0 || spell >= S->count) {
        char text[96];
        snprintf(text, sizeof text, "spell %u is past the handler table (DS:6e3a)", spell);
        undefined(game, text);
        return;
    }
    const cok_rules_cast *handler = &S->cast[spell];
    const cok_rules_casting *K = &cok_game_rules(game)->casting;
    cx.entry = handler;
    if (handler->unported != NULL) {
        cok_adventure_fail(game, COK_ECL_UNPORTED, "not yet ported: %s's spell %u, %s (%s)",
                           cok_game_rules(game)->text.name, spell, S->names[spell - 1],
                           handler->unported);
        return;
    }
    bool combat = game->vm.mode == 5;
    uint8_t *c = cx.caster->record;
    if (combat) {
        const char *name = cok_spell_name(cok_game_rules(game), spell);
        char text[80];
        uint8_t stored = cok_field_u8_at(L, c, COK_FIELD_NAME, 0);
        snprintf(text, sizeof text, "%.*s: %s", stored > 15 ? 15 : stored,
                 (const char *)c + cok_field_offset_at(L, COK_FIELD_NAME, 1),
                 name != NULL ? name : "");
        cok_adventure_log(game, "cast", text);
    }
    bool go = true;
    if (!combat && spell_byte(game, spell, 7) == 0) {
        bool lose;
        if (r->item == 0) {
            const char *name = cok_spell_name(cok_game_rules(game), spell);
            cok_adventure_log(game, "print", name);
            cok_text_string(&game->screen, &game->font, name, 1, 0x13, 10, 0);
            cok_adventure_log(game, "print", K->cast_here);
            cok_text_string(&game->screen, &game->font, K->cast_here, 1, 0x14, 10, 0);
            int answer = ask(game, K->lose_it, 13);
            if (answer < 0) return;
            lose = answer == 'Y';
            if (lose) cok_combat_forget(cok_game_rules(game), c, spell);
        } else {
            cok_adventure_log(game, "print", K->that_item);
            cok_text_string(&game->screen, &game->font, K->that_item, 1, 0x13, 10, 0);
            cok_adventure_log(game, "print", K->combat_only);
            cok_text_string(&game->screen, &game->font, K->combat_only, 1, 0x14, 10, 0);
            int answer = ask(game, K->use_it, 13);
            if (answer < 0) return;
            if (answer == 'Y') *done = true;
        }
        announce = false;
        go = false;
    }
    if (K->miscast && FIND_EFFECT(cx.caster, DISPELLING) != NULL && roll(game, 1, 2) == 1) {
        if (!announce_spell(game, cx.caster, "miscasts", spell)) return;
        announce = false;
        go = false;
    }
    if (announce && r->item == 0 && !announce_spell(game, cx.caster, "casts", spell)) return;
    while (go) {
        bool targeted;
        if (game->combat_targets) {
            if (!combat_targets(&cx, &targeted)) return;
            *done = targeted;
        } else {
            targeted = target(&cx);
            if (targeted) *done = true;
        }
        if (game->vm.abort) return;
        if (targeted) {
            go = false;
            if (combat && !fly(&cx)) return;
            /* 60f4:1408: casting ends the caster's invisibility. */
            cok_effect *invisible;
            while ((invisible = FIND_EFFECT(cx.caster, INVISIBLE)) != NULL)
                if (!remove_effect(game, cx.caster, invisible, EFFECT(INVISIBLE))) return;
            if (r->item == 0) cok_combat_forget(cok_game_rules(game), c, spell);
            if (handler->handler == COK_CAST_NONE) {
                char text[96];
                snprintf(text, sizeof text, "spell %u (5b04:%04x) is cast only in combat", spell,
                         handler->address);
                undefined(game, text);
                return;
            }
            r->spell = spell;
            handlers[handler->handler](&cx);
            r->spell = 0;
            r->images = 0;
        } else if (!combat) {
            go = false;
        } else {
            if (!ai) {
                int answer = ask(game, K->abort, 14); /* 67b5:177f */
                if (answer < 0) return;
                if (answer != 'Y') continue;
            }
            cok_camp_notice(game, K->aborted); /* 6346:1827 */
            if (r->item == 0) cok_combat_forget(cok_game_rules(game), c, spell);
            go = false;
        }
    }
    if (game->vm.abort) return;
    cok_arena_clear_text(game); /* 6346:196a */
    if (combat) cok_picture_fill(&game->screen, 0, 0x17 * 8, 40, 8, 0); /* 1128:07e6 */
}

/* The breath and attacks of monsters (5b04:4ab8 to 546e), the effect
 * handlers of event 0x0e. */

/* The targets as the computer's cast of spell picks them (432f:2337, AI
 * 1), for c's breath; *done whether there are any. */
static bool breath_targets(cast *cx, uint8_t spell, bool *done)
{
    cx->spell = spell;
    return combat_targets(cx, done);
}

/* The breath's uses, the effect's value, become 3 at the first round
 * (DS:714b 0). */
static void uses(cok_adventure *game, cok_effect *effect)
{
    if (game->effects.rolls.round == 0) effect->value = 3;
}

/* c turned toward the first target and drawn attacking, its panel drawn
 * and the missile (icon slot 0x12, one picture, 30 ms) flown to the first
 * target (6346:34e9, 0af6, 6beb:0ad8, 6346:1b5b, 1ba6), after text is said
 * about c (row 10, a pause). */
static bool breathe_at(cast *cx, cok_character *c, const char *text)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    cok_character *t = cx->targets[1];
    uint8_t dir;
    int8_t x, y;
    if (!say_waiting(game, c, text)) return false;
    if (t == NULL || !cok_combat_direction(combat, c, t, &dir))
        return undefined(game, "no direction holds the breath's first target, and the original "
                               "looks for ever (6346:34e9)");
    return cok_arena_panel(game, c) && cok_arena_pose(game, c, dir, 1, false) &&
           cok_arena_missile_frames(game, 0x12) && cell(game, t, &x, &y) &&
           cok_arena_missile(game, cok_combat_x(combat, c->record),
                             cok_combat_y(combat, c->record), x, y, 1, 0x1e);
}

/* Each target throws (type 3) and takes c's most hit points (+0x62), half
 * if saved; then c's uses count down and its turn ends. */
static bool breath_damage(cast *cx, cok_character *c, cok_effect *effect)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    uint8_t n = game->spell_target_count;
    for (uint8_t i = 1; i <= n && !game->vm.abort; ++i) {
        cok_character *t = cx->targets[i];
        if (t == NULL) continue;
        bool made;
        if (!cok_effects_save(&game->effects, t, 3, 0, &made)) return effect_failed(game);
        if (!cok_cast_damage(game, t, cok_field_u8(L, c->record, COK_FIELD_MAX_HIT_POINTS), 2,
                             made))
            return false;
    }
    --effect->value;
    cok_combat_end_turn(c);
    return true;
}

/* Whether every target is on the side against c (6346:2666); a target
 * taken off the list would be read through NULL. */
static bool no_friend(cast *cx, cok_character *c, bool *none)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    for (uint8_t i = 1; i <= cx->game->spell_target_count; ++i) {
        const cok_character *t = cx->targets[i];
        if (t == NULL)
            return undefined(cx->game, "a breath's target is read through NULL (5b04:52dc)");
        if (cok_field_u8(L, t->record, COK_FIELD_HOSTILE) !=
            cok_combat_opposite(c, cok_game_rules(cx->game)))
            *none = false;
    }
    return true;
}

/* What 432f:2337's pick left where the cone of 546e or 5227 reads its
 * range and side (the counts of mirrors and tiles from before it).
 *
 * The range: where its redraw of the pick (6beb:02aa) drew the icon
 * mirrored, the word the mirror left (cok_combat.mirrored: in the Tandy
 * and EGA modes the locals of 127f:0b63 or 0a51, a byte of the mask twice,
 * whose 0 cuts sight to one cell; in CGA mode the count 2); else the
 * segment 432f:11d4's far call pushed, which in DOS is where the overlay
 * manager loaded overlay 432f (GAME.OVR), or 0x005b of 6346:26e2's: either
 * far above any line's length, no limit.
 *
 * The side: where the redraw drew the cell's terrain (127f:08d7's flag of
 * a masked draw) and no mirror after, 0; where it mirrored, the low byte
 * of 127f:0b94's frame pointer (pushed by 0b63 or 0a51; in CGA mode the
 * low byte of the offset of the mirror's mask in the heap that its last
 * Move took, not known: -1), and where it drew
 * nothing, the low byte of an address of 432f:11d4's frame (pushed by
 * 124b). Those are offsets in the stack segment, the same wherever DOS
 * loads the game, and within a battle every breath is at the same depth
 * (546e at 0x16e below 3995:0172's SP): 0x16 and 0x0c above the battle's
 * stack pointer's low byte (sp), 0xea and 0xe0 for COK_BATTLE_SP. */
static void drawn_bytes(const cok_combat *combat, cok_display display, unsigned mirrors,
                        unsigned tiles, uint16_t sp, uint16_t *range, int *side)
{
    *range = 0x432f;
    *side = (uint8_t)(sp + 0x0c);
    if (combat->mirrors != mirrors) {
        *range = combat->mirrored;
        *side = display == COK_DISPLAY_CGA ? -1 : (uint8_t)(sp + 0x16);
    } else if (combat->tiles_drawn != tiles) {
        *side = 0;
    }
}

/* 4ab8, 4: d100 up to 75 to act. With uses and a d100 up to 25, the last
 * listed within a cell of c (6b30:08d8) on another side "Breathes!": it
 * throws (type 3) and takes 10, or 20 and is blinded for good (0x21, "is
 * blinded") and c's turn ends; a use goes. Else up to two energy bolts:
 * a target as the computer's spell 0x3d picks it, "Fires An Energy
 * Bolt!", the missile, 1d8 + 2, and while it can act a second 1d8 + 2;
 * one that drops gives a new pick the second; then the turn ends. The
 * damage type is what DS:6b31 holds. */
static bool attack_4(cast *cx, cok_character *c, cok_effect *effect)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    uint8_t *r = c->record;
    uses(game, effect);
    if (roll(game, 1, 100) > 75) return true;
    bool breathed = false;
    if (effect->value != 0 && roll(game, 1, 100) <= 25) {
        if (!cok_combat_list(combat, cok_game_rules(game), cok_combat_x(combat, r),
                             cok_combat_y(combat, r), 1, 0xff, 1))
            return undefined(game, "the list of combatants around one (6b30:08d8) reads past "
                                   "its tables");
        cok_character *target = NULL;
        for (unsigned i = 2; i <= combat->listed_count; ++i) {
            cok_character *o = combat->combatant[combat->listed[i].index].character;
            if (o == NULL) return undefined(game, "a listed combatant has no record (5b04:4b77)");
            if (cok_field_u8(L, o->record, COK_FIELD_HOSTILE) !=
                cok_field_u8(L, r, COK_FIELD_HOSTILE))
                target = o;
        }
        if (target != NULL) {
            if (!say_waiting(game, c, "Breathes!")) return false;
            breathed = true;
            bool made;
            if (!cok_effects_save(&game->effects, target, 3, 0, &made)) return effect_failed(game);
            if (made) {
                if (!cok_cast_damage(game, target, 10, 0, true)) return false;
            } else {
                if (!cok_cast_damage(game, target, 20, 0, false) ||
                    !cok_cast_add_effect(game, target, EFFECT(BLIND), 0, 0, false, 0, false,
                                         "is blinded"))
                    return false;
                cok_combat_end_turn(c);
            }
            --effect->value;
        }
    }
    if (breathed) return true;
    bool fired = false;
    uint8_t bolts = 0;
    do {
        bool done;
        if (!breath_targets(cx, SPELL(PARALYZE), &done)) return false;
        cok_character *t = cx->targets[1];
        if (t == NULL || !done) {
            bolts = 2;
            continue;
        }
        ++bolts;
        int8_t x, y, x0 = cok_combat_x(combat, r), y0 = cok_combat_y(combat, r);
        if (!say_waiting(game, c, "Fires An Energy Bolt!") ||
            !cok_arena_missile_frames(game, 0x12) || !cell(game, t, &x, &y) ||
            !cok_arena_missile(game, x0, y0, x, y, 1, 0x1e) ||
            !cok_cast_damage(game, t, (uint8_t)(damage_roll(game, 1, 8) + 2), 0, false))
            return false;
        t = cx->targets[1];
        if (t == NULL) return undefined(game, "the first target is read through NULL (5b04:4d46)");
        if (cok_field_u8(L, t->record, COK_FIELD_ACTIVE) != 0 && bolts == 1) {
            if (!cok_cast_damage(game, t, (uint8_t)(damage_roll(game, 1, 8) + 2), 0, false))
                return false;
            ++bolts;
        }
        fired = true;
    } while (bolts < 2 && !game->vm.abort);
    if (fired) cok_combat_end_turn(c);
    return true;
}

/* 4dc2, 0x4e: a target as the computer's Fireball picks it (everyone
 * within 3 of its cell): the spell becomes Fireball (DS:6b33, left so), the
 * screen centred on c, "throws a fireball", the missile, and Fireball's
 * effect applied (5b04:1071) with 15d6 of fire and magic; 0x4e goes. */
static bool attack_4e(cast *cx, cok_character *c)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    game->effects.rolls.images = 1; /* 4dc8; the pick clears it (432f:2349), its area sets it */
    bool done;
    if (!breath_targets(cx, SPELL(FIREBALL), &done)) return false;
    if (!done) return true;
    game->effects.rolls.spell = SPELL(FIREBALL);
    cok_character *t = cx->targets[1];
    int8_t x, y, x0 = cok_combat_x(combat, c->record), y0 = cok_combat_y(combat, c->record);
    if (!cok_arena_centre(game, x0, y0, 0, 8) || !say_waiting(game, c, "throws a fireball") ||
        !cok_arena_missile_frames(game, 0x12) || !cell(game, t, &x, &y) ||
        !cok_arena_missile(game, x0, y0, x, y, 1, 0x1e) ||
        !apply(cx, 0, false, damage_roll(game, 15, 6), 9, ""))
        return false;
    return remove_effect(game, c, NULL, EFFECT(FIREBALLS));
}

/* 4eea, 0x54: with uses, a target as the computer's spell 0x24 picks it,
 * then a cone from c, a burst of 3 at its end, length 3; with anyone in it
 * (either side), the damage type 0x20, "breathes poison", the targets
 * take c's most hit points (breath_damage). The cone's range is the bytes
 * of the line the target routine last looked along at the picked cell
 * (6b30:01a5, its y's high byte, 0, and its x step's low byte): one
 * looking up or down the column cuts sight to one cell. */
static bool attack_54(cast *cx, cok_character *c, cok_effect *effect)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    uses(game, effect);
    if (effect->value == 0) return true;
    int8_t x0 = cok_combat_x(combat, c->record), y0 = cok_combat_y(combat, c->record);
    bool done;
    if (!breath_targets(cx, SPELL(ANIMATE_DEAD), &done)) return false;
    if (!done) return true;
    uint16_t range = (uint16_t)((uint8_t)combat->sight_step << 8);
    if (!cone(cx, x0, y0, game->spell_x, game->spell_y, 0xff, 3, range, -1)) return false;
    if (game->spell_target_count == 0) return true;
    game->effects.rolls.damage_type = 0x20;
    return breathe_at(cx, c, "breathes poison") && breath_damage(cx, c, effect);
}

/* 50cf, 0x55: with uses, the damage type 0x24; a target as the computer's
 * Lightning Bolt picks it; "Breathes!", c turned and drawn, the bolt's
 * missile (icon slot 0x13, four pictures, 50 ms) from c to the spell's
 * cell, then a bolt of c's most hit points (type 3 saves): the cell (5b04:
 * 39bb) and the rest, length 10 (3a6f); a use goes, the turn ends. */
static bool attack_55(cast *cx, cok_character *c, cok_effect *effect)
{
    const cok_character_layout *L = cok_game_rules(cx->game)->character;
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    uses(game, effect);
    if (effect->value == 0) return true;
    game->effects.rolls.damage_type = 0x24;
    int8_t x0 = cok_combat_x(combat, c->record), y0 = cok_combat_y(combat, c->record);
    bool done;
    if (!breath_targets(cx, SPELL(LIGHTNING_BOLT), &done)) return false;
    if (!done) return true;
    cok_character *t = cx->targets[1];
    uint8_t dir;
    /* dkk 5dc5:508c "breathes " (DS:22d8): the entry's words. */
    if (!say_waiting(game, c, cok_game_rules(game)->effects.handlers[effect->id].text))
        return false;
    if (t == NULL || !cok_combat_direction(combat, c, t, &dir))
        return undefined(game, "no direction holds the breath's first target, and the original "
                               "looks for ever (6346:34e9)");
    uint8_t amount = cok_field_u8(L, c->record, COK_FIELD_MAX_HIT_POINTS);
    /* 39bb's flag is a local of 50cf never set: it reads it only on a wall
     * in a 3D area, to write it back to the same local, never read. */
    bool bounce = false;
    if (!cok_arena_panel(game, c) || !cok_arena_pose(game, c, dir, 1, false) ||
        !cok_arena_missile_frames(game, 0x13) ||
        !cok_arena_missile(game, x0, y0, game->spell_x, game->spell_y, 4, 0x32) ||
        !bolt_cell(cx, game->spell_x, game->spell_y, amount, 3, 0, &bounce) ||
        !bolt(cx, 10, amount, 3, false))
        return false;
    --effect->value;
    cok_combat_end_turn(c);
    return true;
}

/* 5227, 0x5a: with uses, the damage type 0x30; a target as the computer's
 * spell 0x3d picks it, then a cone from c, a line of 6; unless a target is
 * on c's side, "breathes acid" and the targets take c's most hit points
 * (breath_damage). */
static bool attack_5a(cast *cx, cok_character *c, cok_effect *effect)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    uses(game, effect);
    if (effect->value == 0) return true;
    game->effects.rolls.damage_type = 0x30;
    int8_t x0 = cok_combat_x(combat, c->record), y0 = cok_combat_y(combat, c->record);
    unsigned mirrors = combat->mirrors, tiles = combat->tiles_drawn;
    bool done;
    if (!breath_targets(cx, SPELL(PARALYZE), &done)) return false;
    uint16_t range;
    int side;
    drawn_bytes(combat, game->display, mirrors, tiles, game->battle_sp, &range, &side);
    if (done && !cone(cx, x0, y0, game->spell_x, game->spell_y, 1, 6, range, side)) return false;
    if (!no_friend(cx, c, &done)) return false;
    if (!done || game->spell_target_count == 0) return true;
    return breathe_at(cx, c, "breathes acid") && breath_damage(cx, c, effect);
}

/* 546e, 6, 0x53 and 0x68: the uses become 1 for 6, else 3, at the first
 * round or above 3; with uses, the damage type 0x22 and a cone of width 3
 * and length 8 (6) or 7 (0x53), "cold", or 0x21, 9, "Fire" (0x68); a
 * target as the computer's spell 0x3d picks it, then the cone from c;
 * unless a target is on c's side, "breathes cold" or "breathes Fire" and
 * the targets take c's most hit points (breath_damage). */
static bool attack_dragon(cast *cx, cok_character *c, cok_effect *effect)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    uint8_t id = effect->id;
    if (game->effects.rolls.round == 0 || effect->value > 3)
        effect->value = IS_EFFECT(id, FROST_BREATH) ? 1 : 3;
    if (effect->value == 0) return true;
    uint8_t len = 9;
    const char *what = "breathes Fire";
    if (IS_EFFECT(id, FROST_BREATH) || IS_EFFECT(id, COLD_BREATH)) {
        game->effects.rolls.damage_type = 0x22;
        len = IS_EFFECT(id, FROST_BREATH) ? 8 : 7;
        what = "breathes cold";
    } else {
        game->effects.rolls.damage_type = 0x21;
    }
    int8_t x0 = cok_combat_x(combat, c->record), y0 = cok_combat_y(combat, c->record);
    unsigned mirrors = combat->mirrors, tiles = combat->tiles_drawn;
    bool done;
    if (!breath_targets(cx, SPELL(PARALYZE), &done)) return false;
    if (!done) return true;
    uint16_t range;
    int side;
    drawn_bytes(combat, game->display, mirrors, tiles, game->battle_sp, &range, &side);
    if (!cone(cx, x0, y0, game->spell_x, game->spell_y, 3, len, range, side) ||
        !no_friend(cx, c, &done))
        return false;
    if (game->spell_target_count == 0 || !done) return true;
    return breathe_at(cx, c, what) && breath_damage(cx, c, effect);
}

/* dkk 5dc5:51cc, 0x5a, 0x64 and 0x68 (cok_rules_breath): the uses become
 * 3 at the first round; with uses, the breath's damage type, a target as
 * the computer's cast of its spell picks it, then a cone from c of its
 * width and length, the sight's range twice its length (5dc5:175d doubles
 * the length in place at 17be and copies it to the range at 1886, a byte)
 * and the side, where no one is on the line, a byte of the stack (not
 * known: -1); unless a target is on c's side, "breathes " and what, and the
 * targets take c's most hit points (breath_damage). */
static bool dragon_breath(cast *cx, cok_character *c, cok_effect *effect)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    const cok_rules_effects *E = &cok_game_rules(game)->effects;
    const cok_rules_breath *b = NULL;
    for (unsigned i = 0; i < E->breath_count; ++i)
        if (E->breaths[i].id == effect->id) b = &E->breaths[i];
    if (b == NULL)
        return undefined(game, "a breath of no kind reads its cone and words from locals never "
                               "set (dkk 5dc5:51cc)");
    if (game->effects.rolls.round == 0) effect->value = 3;
    if (effect->value == 0) return true;
    game->effects.rolls.damage_type = b->damage_type;
    int8_t x0 = cok_combat_x(combat, c->record), y0 = cok_combat_y(combat, c->record);
    bool done;
    if (!breath_targets(cx, b->spell, &done)) return false;
    if (!done) return true;
    if (!cone(cx, x0, y0, game->spell_x, game->spell_y, b->width, b->length,
              (uint8_t)(b->length * 2), -1) ||
        !no_friend(cx, c, &done))
        return false;
    if (game->spell_target_count == 0 || !done) return true;
    char what[40];
    snprintf(what, sizeof what, "breathes %s", b->what); /* DS:22d8 */
    return breathe_at(cx, c, what) && breath_damage(cx, c, effect);
}

/* dkk 5dc5:4fd3, 0x51 (a vampire's gaze): a target as the computer's cast
 * of the entry's spell picks it; c "gazes!", is turned toward the first
 * target and drawn attacking (no panel), the missile (icon slot 0x12, four
 * pictures, 50 ms) flies to the spell's cell, and that spell's handler
 * runs (DS:c150 + 4 * spell), the spell (DS:be70) left so. */
static bool gaze(cast *cx, cok_character *c, cok_effect *effect)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    const cok_rules *rules = cok_game_rules(game);
    const cok_rules_effect *e = &rules->effects.handlers[effect->id];
    bool done;
    if (!breath_targets(cx, e->value, &done)) return false;
    if (!done) return true;
    cok_character *t = cx->targets[1];
    uint8_t dir;
    if (!say_waiting(game, c, e->text)) return false;
    if (t == NULL || !cok_combat_direction(combat, c, t, &dir))
        return undefined(game, "no direction holds the gaze's first target, and the original "
                               "looks for ever (dkk 6f03:1687)");
    int8_t x0 = cok_combat_x(combat, c->record), y0 = cok_combat_y(combat, c->record);
    if (!cok_arena_pose(game, c, dir, 1, false) || !cok_arena_missile_frames(game, 0x12) ||
        !cok_arena_missile(game, x0, y0, game->spell_x, game->spell_y, 4, 0x32))
        return false;
    const cok_rules_cast *h = &rules->spells.cast[e->value];
    if (h->unported != NULL) {
        cok_adventure_fail(game, COK_ECL_UNPORTED, "not yet ported: %s's spell %u, %s (%s)",
                           rules->text.name, e->value, rules->spells.names[e->value - 1],
                           h->unported);
        return false;
    }
    if (h->handler == COK_CAST_NONE)
        return undefined(game, "a gaze's spell has no handler (DS:c150)");
    game->effects.rolls.spell = e->value;
    cx->entry = h;
    handlers[h->handler](cx);
    return game->vm.status == COK_ECL_OK;
}

/* dkk 5dc5:4f97, 0x4e: c casts the entry's spell (Fireball) as the
 * computer does (5dc5:1298 with 1, 1), and if it did, its first 0x4e
 * goes. */
static bool cast_effect(cast *cx, cok_character *c, cok_effect *effect)
{
    cok_adventure *game = cx->game;
    uint8_t id = effect->id;
    bool done = false;
    cok_cast_spell(game, cok_game_rules(game)->effects.handlers[id].value, true, true, 0, &done);
    if (game->vm.status != COK_ECL_OK) return false;
    return !done || remove_effect(game, c, NULL, id);
}

/* dkk 504d:186e, 0x46 (a fire minion's), at the start of its turn (event
 * 0x0f): the spell's cell becomes c's, a burst there (65cd:39bd, slot 0x18,
 * n 1), and each combatant listed within a cell of c (6e48:08d6, the list
 * read again for each), either side, from the second, takes 1d6
 * (638c:1233) of fire (type 1, 638c:1c52). */
static bool flames(cast *cx, cok_character *c)
{
    cok_adventure *game = cx->game;
    cok_combat *combat = &game->combat;
    uint8_t *r = c->record;
    if (!cell(game, c, &game->spell_x, &game->spell_y) || !burst_of(game, 0x18, 1)) return false;
    if (!cok_combat_list(combat, cok_game_rules(game), cok_combat_x(combat, r),
                         cok_combat_y(combat, r), 1, 0xff, cok_combat_size(combat, r)))
        return undefined(game, "the list of combatants around one (6e48:08d6) reads past its "
                               "tables");
    uint8_t n = combat->listed_count;
    for (unsigned i = 2; i <= n && !game->vm.abort; ++i) {
        cok_character *o = combat->combatant[combat->listed[i].index].character;
        if (o == NULL) return undefined(game, "a listed combatant has no record (dkk 504d:18d8)");
        game->effects.rolls.damage_type = 1;
        if (!cok_cast_damage(game, o, damage_roll(game, 1, 6), 0, false)) return false;
    }
    return true;
}

bool cok_cast_dispel(cok_adventure *game)
{
    cast cx = {.game = game, .caster = member_of(game, game->vm.character), .ai = true,
               .spell = game->effects.rolls.spell, .targets = game->spell_targets};
    return dispel_magic(&cx);
}

bool cok_cast_breath(cok_adventure *game, cok_character *c, cok_effect *effect)
{
    cast cx = {.game = game, .caster = member_of(game, game->vm.character), .ai = true,
               .breath = true, .targets = game->spell_targets};
    if (cx.caster == NULL)
        return undefined(game, "a monster breathes with no character selected, read through NULL "
                               "(432f:2337)");
    uint8_t id = effect->id;
    switch (cok_game_rules(game)->effects.handlers[id].handler) {
    case COK_FX_DRAGON_BREATH: return dragon_breath(&cx, c, effect);
    case COK_FX_GAZE: return gaze(&cx, c, effect);
    case COK_FX_CAST: return cast_effect(&cx, c, effect);
    case COK_FX_FLAMES: return flames(&cx, c);
    default: break;
    }
    if (IS_EFFECT(id, BOLTS)) return attack_4(&cx, c, effect);
    if (IS_EFFECT(id, FIREBALLS)) return attack_4e(&cx, c);
    if (IS_EFFECT(id, POISON_BREATH)) return attack_54(&cx, c, effect);
    if (IS_EFFECT(id, LIGHTNING_BREATH)) return attack_55(&cx, c, effect);
    if (IS_EFFECT(id, ACID_BREATH)) return attack_5a(&cx, c, effect);
    if (IS_EFFECT(id, FROST_BREATH) || IS_EFFECT(id, COLD_BREATH) || IS_EFFECT(id, FIRE_BREATH))
        return attack_dragon(&cx, c, effect);
    return undefined(game, "an effect with no breath runs a breath's handler");
}
