#include "attack.h"

#include "arena.h"
#include "camp.h"
#include "cast.h"
#include "items.h"
#include "round.h"
#include "step.h"
#include "treasure.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* The sound driver's commands for a thrown missile, a miss and an arrow: the words at DS:1e54-1e61
 * (a step's and a strike's hit and miss are the descriptor's). */
enum {
    SOUND_THROWN = 6,  /* DS:1e54 */
    SOUND_MISS = 9,    /* DS:1e5a */
    SOUND_ARROW = 0x0c /* DS:1e60 */
};

static int8_t s8(int value)
{
    return (int8_t)(uint8_t)value;
}

/* The item type an item record keeps at the game's item_record.type (types->record_type_at: 0x2e
 * for Champions and Death Knights, 0x28 for Dark Queen's, 177e:0be2). */
static uint8_t item_type_of(const cok_adventure *game, const uint8_t *item)
{
    const cok_item_types *types = &game->item_types;
    return item[types->record_type_at != 0 ? types->record_type_at : 0x2e];
}

/* Whether value is in the 0-ended list (NULL none). */
static bool listed(const uint8_t *list, uint8_t value)
{
    for (; list != NULL && *list != 0; ++list)
        if (*list == value) return true;
    return false;
}

static bool undefined(cok_adventure *game, const char *format, ...)
{
    char text[300];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s", text);
    return false;
}

static void name_of(const cok_character_layout *L, const uint8_t *r, char out[16])
{
    cok_field_name(L, r, out);
}

/* Run c's effects for event, ending the run where that fails. */
static bool event(cok_adventure *game, cok_character *c, uint8_t ev)
{
    if (cok_effects_dispatch(&game->effects, c, ev)) return true;
    return cok_adventure_effect_failed(game);
}

/* The dice (60f4:1216). */
static uint8_t roll(cok_adventure *game, uint8_t count, uint8_t sides)
{
    return cok_dice(&game->vm.seed, count, sides);
}

/* A record's combat record, which every record has in a battle; the
 * original reads through NULL for one without. */
static cok_combat_record *record_of(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (c->combat == NULL) {
        char name[16];
        name_of(L, c->record, name);
        undefined(game, "%s has no combat record, read through NULL in combat", name);
    }
    return c->combat;
}

/* The member whose record is record. */
static cok_character *member_of(cok_adventure *game, const uint8_t *record)
{
    size_t i = cok_party_index(&game->party, record);
    return i < game->party.count ? game->party.members[i] : NULL;
}

/* The record of combatant n, as DS:68d1 + 4n holds it. */
static cok_character *combatant(cok_adventure *game, uint8_t n, const char *where)
{
    cok_character *c = n <= COK_COMBATANTS ? game->combat.combatant[n].character : NULL;
    if (c == NULL) undefined(game, "combatant %u has no record (%s)", n, where);
    return c;
}

/* c's combatant, which the original reads or writes as entry 0, the count,
 * for a record that is not one. */
static bool index_of(cok_adventure *game, const cok_character *c, uint8_t *n, const char *where)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    *n = cok_combat_index(&game->combat, c->record);
    if (*n != 0) return true;
    char name[16];
    name_of(L, c->record, name);
    return undefined(game, "%s is not a combatant: its entry is the count (6beb:0c43, %s)", name,
                     where);
}

static bool stats(cok_adventure *game, cok_character *c)
{
    char error[300];
    if (cok_character_stats(c, cok_game_rules(game), &game->item_types, error, sizeof error))
        return true;
    return undefined(game, "%s", error);
}

static bool direction(cok_adventure *game, const cok_character *a, const cok_character *b,
                      uint8_t *d)
{
    if (cok_combat_direction(&game->combat, a, b, d)) return true;
    return undefined(game, "no direction's wedge holds the other (6346:34e9), where the original "
                           "loops for ever");
}

static bool distance(cok_adventure *game, const cok_character *origin, const cok_character *target,
                     uint8_t *d)
{
    if (cok_combat_distance(&game->combat, cok_game_rules(game), origin->record, target->record, d))
        return true;
    return undefined(game, "the distance (6346:2888) lists the combatants around one "
                           "(6b30:08d8) past its tables");
}

static bool visible(cok_adventure *game, const cok_character *c, bool all, bool *shown)
{
    if (cok_combat_visible(&game->combat, cok_game_rules(game), c->record, all, shown)) return true;
    return undefined(game, "a size past the footprints is read after them (6beb:06ef)");
}

/* The readied weapon's item type (slot 0, +0x147), or NULL for none. */
static bool weapon_type(cok_adventure *game, const cok_character *c, const uint8_t **type)
{
    *type = NULL;
    size_t weapon = c->slots[0];
    if (weapon == 0 || weapon > c->item_count) return true;
    uint8_t t = item_type_of(game, c->items[weapon - 1]);
    if (t >= COK_ITEM_TYPES)
        return undefined(game, "an item type past ITEMS reads past the table (DS:5886)");
    *type = game->item_types.type[t];
    return true;
}

static bool missile_weapon(cok_adventure *game, const cok_character *c, bool *missile)
{
    if (cok_combat_missile_weapon(&game->item_types, c, missile)) return true;
    return undefined(game, "an item type past ITEMS reads past the table (DS:5886)");
}

/* 60f4:1440 for c, and the byte it leaves at [bp-3], which its callers'
 * 6beb:0e08 then reads (see arena.h): the low byte of the segment of the
 * effect 0x4d node 6346:2447 found, NULL when none, which depends on the
 * heap. */
static bool battle_only(cok_adventure *game, cok_character *c, int *stale)
{
    if (!cok_combat_battle_only(game, c)) return false;
    *stale = cok_character_find_named(c, cok_game_rules(game), COK_EFFECT_BERSERK) != NULL
                 ? COK_ARENA_STALE_UNKNOWN
                 : 0;
    return true;
}

static bool kill(cok_adventure *game, cok_character *c, int stale)
{
    cok_arena_reachable also = cok_cast_reachable(game); /* see arena.h */
    return cok_arena_kill(game, c, stale, &also);
}

static void wait_speed(cok_adventure *game)
{
    cok_arena_pause(game); /* 1521:0b4b; dqk 1a62:0949 */
}

void cok_combat_forget(const cok_adventure *game, uint8_t *c, uint8_t spell)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    const cok_rules_fight *F = &rules->fight;
    uint8_t mark = cok_game_forget_mark(game);
    /* From the memorized field's first byte, for the field's count or the descriptor's (Dark
     * Queen's 0x89 bytes, past the field's 0x4a: 177e:1346). */
    size_t at = cok_field_offset(L, COK_FIELD_MEMORIZED);
    size_t count =
        F->forget_bytes != 0 ? F->forget_bytes : cok_field_count(L, COK_FIELD_MEMORIZED);
    for (size_t i = 0; i < count; ++i)
        if (c[at + i] == spell) {
            c[at + i] = mark != 0 ? (uint8_t)(spell | mark) : 0;
            return;
        }
}

/* The roll and its helpers. */

bool cok_combat_reveal(cok_adventure *game, cok_character *c)
{
    uint8_t invisible = cok_game_effect(game, COK_EFFECT_INVISIBLE);
    for (cok_effect *e; (e = cok_character_find_effect(c, invisible)) != NULL;)
        if (!cok_effects_remove(&game->effects, c, e, invisible))
            return cok_adventure_effect_failed(game);
    return true;
}

/* The to-hit bonus of a roll by a party member (party) or a monster (cok_hit_bonus). Champions':
 * var 0x7f71 for the party's side, else 0x7f70, as a signed byte; the party's then meets a case on
 * the constant 500 (60f4:10c8) that never matches. Dark Queen's (148f:1771): the party's var 0x2f
 * plus the difficulty's (1 +2, 2 +1, 3 0, 4 -1, 5 -2, else 0), as a byte; a monster's var 0x01. */
static int8_t hit_bonus(cok_adventure *game, bool party)
{
    const cok_rules_fight *F = &cok_game_rules(game)->fight;
    if (F->hit_bonus == COK_HIT_BONUS_PAIR)
        return s8(cok_ecl_var_at(&game->vm, COK_VAR_HIT_BONUS, party ? 1 : 0));
    if (!party) return s8(cok_ecl_var(&game->vm, COK_VAR_HIT_MONSTERS));
    uint16_t difficulty = cok_ecl_var(&game->vm, COK_VAR_DIFFICULTY);
    int adjust = difficulty == 1 ? 2 : difficulty == 2 ? 1 : difficulty == 4 ? -1
                 : difficulty == 5 ? -2 : 0;
    return s8(cok_ecl_var(&game->vm, COK_VAR_HIT_PARTY) + adjust);
}

bool cok_combat_hit(cok_adventure *game, cok_character *attacker, cok_character *target,
                    uint8_t ac, bool *hit)
{
    const cok_rules *rules = cok_game_rules(game);
    cok_rolls *rolls = &game->effects.rolls;
    *hit = false;
    if (!cok_combat_reveal(game, attacker)) return false;
    rolls->attack_roll = roll(game, 1, 20);
    if ((int8_t)rolls->attack_roll <= 1) return true;
    /* A natural 17-20 is critical (DS:c6b9, for 148f:16e0), when it hits: 20 is read as 100. */
    rolls->critical = (int8_t)rolls->attack_roll > 16;
    if (rolls->attack_roll == 20) rolls->attack_roll = 100;
    if (!event(game, attacker, 0x0a) || !event(game, target, 0x10)) return false;
    bool party = cok_combat_field_word(rules, attacker->record, COK_FIELD_HOSTILE) == 0;
    int8_t bonus = hit_bonus(game, party);
    if ((int8_t)rolls->attack_roll >= 0)
        *hit = (int8_t)rolls->attack_roll + cok_field_u8(rules->character, attacker->record,
                                                       COK_FIELD_THAC0) +
                   bonus >= ac;
    rolls->critical = rolls->critical && *hit;
    return true;
}

bool cok_combat_book(cok_adventure *game, cok_character *attacker, cok_character *defender)
{
    cok_combat_record *cr = record_of(game, defender);
    if (cr == NULL) return false;
    ++cr->hits;
    uint8_t d;
    if (!direction(game, defender, attacker, &d)) return false;
    /* An idiv: the remainder is negative for a facing past 8. */
    uint8_t turn = (uint8_t)(((int)d - cr->facing + 8) % 8);
    if (turn > 4) turn = (uint8_t)(8 - turn);
    cr->turning = (uint8_t)((cr->turning + turn) % 8);
    return true;
}

bool cok_combat_backstab(cok_adventure *game, cok_character *attacker, cok_character *target,
                         bool *backstab)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_rules_fight *F = &rules->fight;
    const cok_character_layout *L = rules->character;
    const uint8_t *a = attacker->record;
    *backstab = false;
    bool thief;
    if (F->backstab == COK_BACKSTAB_DARK_QUEEN)
        /* 52db:278f: any non-zero level (unsigned) is a thief. */
        thief = cok_field_u8_at(L, a, COK_FIELD_CLASS_LEVEL, 6) != 0 ||
                (F->backstab_effect != 0 &&
                 cok_character_find_effect(attacker, F->backstab_effect) != NULL);
    else
        thief = cok_field_s8_at(L, a, COK_FIELD_CLASS_LEVEL, 6) > 0 ||
                (cok_character_former_level(rules, a, 6) > 0 &&
                 cok_character_former_class(a, rules));
    if (!thief) return true;
    size_t weapon = attacker->slots[0];
    if (weapon != 0 &&
        !listed(F->backstab_weapons, item_type_of(game, attacker->items[weapon - 1])))
        return true;
    cok_combat_record *cr = record_of(game, target);
    if (cr == NULL) return false;
    if (cr->hits <= 1) return true;
    uint8_t d;
    if (!distance(game, attacker, target, &d)) return false;
    if (d >= 2 || (cok_field_u8(L, target->record, COK_FIELD_SIZE) & 0x7f) > 1) return true;
    if (!direction(game, attacker, target, &d)) return false;
    *backstab = d == cr->facing;
    return true;
}

bool cok_combat_range(cok_adventure *game, cok_character *attacker, cok_character *target,
                      uint8_t *ac)
{
    uint8_t d, step;
    bool missile;
    if (!distance(game, attacker, target, &d) || !missile_weapon(game, attacker, &missile))
        return false;
    if (missile) {
        const uint8_t *type;
        if (!weapon_type(game, attacker, &type)) return false;
        step = (uint8_t)((type[12] - 1) / 3);
    } else {
        step = d;
    }
    /* Medium range takes 2, long range 3 more, as signed bytes. */
    if ((int8_t)d - (int8_t)step > 0) {
        d = (uint8_t)((int8_t)d - (int8_t)step);
        *ac = (uint8_t)(*ac + 2);
    }
    if ((int8_t)d - (int8_t)step > 0) *ac = (uint8_t)(*ac + 3);
    return true;
}

bool cok_combat_damage_roll(cok_adventure *game, cok_character *attacker, cok_character *target,
                            uint8_t slot)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_rolls *rolls = &game->effects.rolls;
    const uint8_t *a = attacker->record;
    if (slot > 2) return undefined(game, "attack slot %u reads past the two (432f:01ba)", slot);
    /* The original's +0x190 + slot, +0x192 + slot and +0x194 + slot: slot 0,
     * which the guard lets by, reads the byte before each (attacks left 2,
     * dice 2, sides 2), within the record. */
    long dice = cok_field_offset_unchecked(L, COK_FIELD_DICE, 0, slot),
         sides = cok_field_offset_unchecked(L, COK_FIELD_DICE_SIDES, 0, slot),
         bonus = cok_field_offset_unchecked(L, COK_FIELD_DAMAGE_BONUS, 0, slot);
    uint8_t n = cok_dice_count(&game->vm.seed, a[dice], a[sides], &rolls->dice);
    /* Champions' and Death Knights' total is a byte (its test for a negative one compares unsigned
     * and never holds); Dark Queen's is a word, not below 0 (52db:01dd's jge). */
    int total = n + (int8_t)a[bonus];
    rolls->amount16 = (int16_t)(total < 0 ? 0 : total);
    rolls->amount = (uint8_t)(cok_game_rules(game)->fight.damage_word ? rolls->amount16 : total);
    if (!event(game, attacker, 4) || !event(game, target, 5)) return false;
    bool backstab;
    if (!cok_combat_backstab(game, attacker, target, &backstab)) return false;
    if (backstab && cok_game_rules(game)->fight.backstab == COK_BACKSTAB_DARK_QUEEN) {
        /* 52db:01dd: 5 for a thief of level 0 (by its effect), else (level - 1) / 4 + 2, at most
         * 5, times the word. */
        int level = cok_field_u8_at(L, a, COK_FIELD_CLASS_LEVEL, 6);
        int times = level == 0 ? 5 : (level - 1) / 4 + 2;
        if (times > 5) times = 5;
        rolls->amount16 = (int16_t)(rolls->amount16 * times);
        rolls->amount = (uint8_t)rolls->amount16;
    } else if (backstab) {
        /* 2 + (thief levels - 1) / 4 as words, the former ones counted when
         * a human may use them (66c2:0efb); the product a byte. */
        uint16_t former = cok_character_former_class(a, cok_game_rules(game)) ? 1 : 0;
        uint16_t levels = (uint16_t)(
            (uint16_t)(int16_t)cok_character_former_level(cok_game_rules(game), a, 6) * former +
            (uint16_t)(int16_t)cok_field_s8_at(L, a, COK_FIELD_CLASS_LEVEL, 6));
        uint16_t times = (uint16_t)((uint16_t)(levels - 1) >> 2) + 2u;
        rolls->amount = (uint8_t)(rolls->amount * times);
    }
    rolls->damage_type = 0;
    return true;
}

/* 432f:033e: say attacker's attack on target: its name and "Attacks",
 * "-Backstabs-" (mode 2) or "slays helpless" (mode 3) from row 10, the
 * target's name on row 12 and below it "(from behind) " (mode 1) and
 * "Hitting for N points of damage", dealt to it (6346:24d7), "with one
 * cruel blow" (mode 3) or "and Misses", unless it is gone (status 8); a
 * target dealt any damage may not cast, and one casting "lost a spell"
 * and its turn; after a pause, one that dropped "goes down", "and is
 * Dying" or "is killed", loses its battle's effects (60f4:1440), runs
 * event 0x0d and, unless exploding (10), dies on the screen
 * (6beb:0e08). */
static bool report(cok_adventure *game, cok_character *attacker, cok_character *target,
                   uint8_t mode, uint16_t dealt, uint16_t shown, bool hit)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    const cok_rules_fight *F = &rules->fight;
    const cok_rules_fight_words *W = &F->words;
    uint8_t *t = target->record;
    const char *header = mode == 2 ? W->backstabs : mode == 3 ? W->slays : W->attacks;
    if (!cok_arena_say(game, attacker, header, 10, false)) return false;
    uint8_t row = 12;
    cok_arena_name(game, target, 0x17, row); /* 6346:199d; dqk 177e:1697 */
    ++row;
    char text[96];
    snprintf(text, sizeof text, "%s", mode == 1 ? W->behind : "");
    if (hit) {
        size_t used = strlen(text);
        if (mode == 3)
            snprintf(text, sizeof text, "%s", W->cruel);
        else
            snprintf(text + used, sizeof text - used, "%s%u%s%s", W->hitting, shown,
                     shown == 1 ? W->point : W->points, W->damage);
        if (!cok_combat_damage(&game->combat, target, cok_game_rules(game), dealt, 5))
            return undefined(game, "a record on a side other than 0 or 1 (+0x18a) is counted "
                                   "past DS:6b2d (6346:24d7)");
    } else {
        strncat(text, W->misses, sizeof text - strlen(text) - 1);
    }
    if (cok_combat_field_word(rules, t, COK_FIELD_STATUS) != 8) {
        char name[16], line[128];
        name_of(L, t, name);
        snprintf(line, sizeof line, "%s %s", name, text);
        cok_adventure_log(game, "attack", line);
        if (!cok_arena_report(game, text, (cok_text_window){0x17, row, 0x26, row + 3}))
            return false;
    }
    row = (uint8_t)(game->vm.cursor.y + 1); /* DS:6135 */
    cok_combat_record *cr = record_of(game, target);
    if (cr == NULL) return false;
    if (dealt > 0) {
        cr->may_cast = 0;
        wait_speed(game);
        if (cr->spell > 0) {
            if (!cok_arena_say(game, target, W->lost_spell, 12, true)) return false;
            cok_combat_forget(game, t, cr->spell);
            cok_combat_end_turn(target);
        }
    } else {
        wait_speed(game);
    }
    if (cok_field_u8(L, t, COK_FIELD_ACTIVE) == 0) {
        if (!cok_arena_say(game, target, W->goes_down, row, false)) return false;
        /* dkk 5340:0230: none of the rest for one whose creature flags
         * hold the quiet bit. */
        bool quiet = (cok_field_u8_at(L, t, COK_FIELD_CREATURE_FLAGS, 1) & F->quiet_flag) != 0;
        if (!quiet) {
            row = (uint8_t)(row + 2);
            if (cok_combat_field_word(rules, t, COK_FIELD_STATUS) == 5) {
                cok_adventure_log(game, "attack", W->dying);
                if (!cok_arena_text(game, 0x17, row, W->dying, F->dying_colour, 0)) return false;
            }
            if (cok_combat_field_word(rules, t, COK_FIELD_STATUS) >= 6 &&
                cok_combat_field_word(rules, t, COK_FIELD_STATUS) <= 8 &&
                !cok_arena_say(game, target, W->killed, row, false))
                return false;
        }
        int stale;
        if (!battle_only(game, target, &stale) || !event(game, target, 0x0d)) return false;
        if (cok_field_u8(L, t, COK_FIELD_ACTIVE) == 0 &&
            cok_combat_field_word(rules, t, COK_FIELD_STATUS) != 10) {
            if (!kill(game, target, stale)) return false;
        } else {
            wait_speed(game);
        }
    }
    cok_arena_clear_text(game);
    return true;
}

/* An attack. */

/* The damage the strike deals and reports: Dark Queen's word (DS:ae55), else the byte of Champions'
 * and Death Knights' (DS:6b30), which the events may change. */
static int16_t damage_of(cok_adventure *game)
{
    const cok_rolls *rolls = &game->effects.rolls;
    return cok_game_rules(game)->fight.damage_word ? rolls->amount16 : rolls->amount;
}

bool cok_combat_strike(cok_adventure *game, cok_character *attacker, cok_character *target,
                       bool behind, bool item, bool *over)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_rules_fight *F = &rules->fight;
    const cok_character_layout *L = rules->character;
    cok_combat *combat = &game->combat;
    cok_rolls *rolls = &game->effects.rolls;
    uint8_t *a = attacker->record, *t = target->record;
    cok_combat_record *ca = record_of(game, attacker);
    if (ca == NULL) return false;
    *over = false;
    rolls->hits[0] = rolls->hits[1] = 0;
    combat->swings[1] = combat->swings[2] = 0;
    bool any = false, down = false;
    rolls->amount = 0;
    rolls->amount16 = 0;
    ca->attacked = 1;
    if (cok_combat_helpless(target, rules)) {
        cok_arena_sound(game, F->hit_sound);
        /* From the slot in progress down to one with attacks left, past
         * slot 1 to 0, +0x18e, the armour class from behind. */
        for (;;) {
            long at = cok_field_offset_unchecked(L, COK_FIELD_ATTACKS_LEFT, 0, ca->attack_slot);
            if (at >= L->size)
                return undefined(game, "a helpless target's blow reads attacks past the record "
                                       "(432f:15d5)");
            if (a[at] != 0) break;
            --ca->attack_slot;
        }
        if (ca->attack_slot > 2)
            return undefined(game, "attack slot %u counts its attacks past DS:7196 (432f:160e)",
                             ca->attack_slot);
        ++combat->swings[ca->attack_slot];
        /* hp + 5: a word in Dark Queen's, a byte in the others'. */
        unsigned hp = cok_field_u8(L, t, COK_FIELD_HIT_POINTS) + 5u;
        uint16_t dealt = F->damage_word ? (uint16_t)hp : (uint8_t)hp;
        if (!report(game, attacker, target, 3, dealt, 1, true) ||
            !cok_combat_reveal(game, attacker))
            return false;
        cok_field_set8_at(L, a, COK_FIELD_ATTACKS_LEFT, 1, 0);
        cok_field_set8_at(L, a, COK_FIELD_ATTACKS_LEFT, 2, 0);
        *over = true;
    } else {
        size_t weapon = attacker->slots[0];
        if (weapon != 0 &&
            (cok_field_u8(L, t, COK_FIELD_SIZE) > 0x80 ||
             (cok_field_u8(L, t, COK_FIELD_SIZE) & 7) > 1)) {
            /* Against a large target the weapon's dice for large ones
             * (bytes 2-4) replace slot 1's, the small ones' bonus (byte 11)
             * taken off. */
            const uint8_t *type;
            if (!weapon_type(game, attacker, &type)) return false;
            cok_field_set8_at(L, a, COK_FIELD_DICE, 1, type[2]);
            cok_field_set8_at(L, a, COK_FIELD_DICE_SIDES, 1, type[3]);
            cok_field_set8_at(L, a, COK_FIELD_DAMAGE_BONUS, 1,
                              (uint8_t)(cok_field_s8_at(L, a, COK_FIELD_DAMAGE_BONUS, 1) -
                                        (int8_t)type[11] + (int8_t)type[4]));
        }
        if (!stats(game, target) || !event(game, target, 0x0b)) return false;
        bool backstab;
        uint8_t ac;
        if (!cok_combat_backstab(game, attacker, target, &backstab)) return false;
        if (backstab) {
            ac = (uint8_t)(cok_field_u8(L, t, COK_FIELD_AC_BEHIND) - 4);
        } else {
            cok_combat_record *ct = record_of(game, target);
            if (ct == NULL) return false;
            if (ct->hits > 1) {
                uint8_t d;
                if (!direction(game, attacker, target, &d)) return false;
                if (d == ct->facing && ct->turning > 4) behind = true;
            }
            ac = behind ? cok_field_u8(L, t, COK_FIELD_AC_BEHIND)
                        : cok_field_u8(L, t, COK_FIELD_AC);
        }
        if (!cok_combat_range(game, attacker, target, &ac)) return false;
        uint8_t mode = behind ? 1 : 0;
        if (!cok_combat_backstab(game, attacker, target, &backstab)) return false;
        if (backstab) mode = 2;
        uint8_t slot = ca->attack_slot;
        for (; slot >= 1; --slot) {
            if (slot > 2)
                return undefined(game, "attack slot %u reads past the two (432f:17f2)", slot);
            while (cok_field_u8_at(L, a, COK_FIELD_ATTACKS_LEFT, slot) > 0 && !down) {
                cok_field_add8_at(L, a, COK_FIELD_ATTACKS_LEFT, slot, -1);
                ca->attack_slot = slot;
                ++combat->swings[slot];
                bool hit;
                if (!cok_combat_hit(game, attacker, target, ac, &hit)) return false;
                if (hit || cok_combat_helpless(target, rules)) {
                    ++rolls->hits[slot - 1]; /* DS:6b3b + slot */
                    cok_arena_sound(game, F->hit_sound);
                    any = true;
                    if (!cok_combat_damage_roll(game, attacker, target, slot)) return false;
                    int16_t amount = damage_of(game);
                    if (cok_field_u8(L, t, COK_FIELD_ACTIVE) != 0 &&
                        !report(game, attacker, target, mode, (uint16_t)amount, (uint16_t)amount,
                                true))
                        return false;
                    /* The next blow's event on a target still up, when the blow did damage or the
                     * attacker holds the hit event's effect (52db:1417's 0xb8 test). */
                    bool event_hit =
                        damage_of(game) > 0 ||
                        (F->hit_event_effect != 0 &&
                         cok_character_find_effect(attacker, F->hit_event_effect) != NULL);
                    if (cok_field_u8(L, t, COK_FIELD_ACTIVE) != 0 && event_hit &&
                        !event(game, attacker, (uint8_t)(slot + 1)))
                        return false;
                    /* Only after a hit: a target that dropped otherwise
                     * (an explosion, an effect at the roll) is swung at
                     * until one lands. An attacker that drops loses this
                     * slot's attacks, not the next one's. */
                    if (cok_field_u8(L, t, COK_FIELD_ACTIVE) == 0) down = true;
                    if (cok_field_u8(L, a, COK_FIELD_ACTIVE) == 0)
                        cok_field_set8_at(L, a, COK_FIELD_ATTACKS_LEFT, slot, 0);
                }
                if (rules->combat.explode && !cok_combat_explode(game)) return false;
            }
            /* After each slot's attacks, the pending lists (52db:1417's 148f:2ab8, 2c4f and
             * 2d9b): Dark Queen's stop here when one is not empty. */
            if (!cok_combat_pending_lists(game, "a strike's pending lists")) return false;
        }
        if (!any) {
            /* 52db:1417: the miss's sound only with no item, for Dark Queen's. */
            if (!F->miss_sound_no_item || !item) cok_arena_sound(game, F->miss_sound);
            if (!report(game, attacker, target, mode, 0, 0, false)) return false;
        }
        *over = cok_field_u8_at(L, a, COK_FIELD_ATTACKS_LEFT, 1) == 0 &&
                cok_field_u8_at(L, a, COK_FIELD_ATTACKS_LEFT, 2) == 0;
        /* Dark Queen's strike keeps the sweeps (52db:1417 writes none). */
        if (!F->strike_keeps_sweeps) ca->sweeps = 0;
    }
    if (cok_field_u8(L, a, COK_FIELD_ACTIVE) == 0) *over = true;
    if (*over) cok_combat_end_turn(attacker);
    return true;
}

/* The pictures of a missile of item type type flying in direction d (dqk 52db:2888; cok 432f:2beb).
 * An arrow (the rules' arrows) is one picture of its slot's by the direction: the even directions
 * use slot + d % 4, image d / 4; the odd ones slot + 1, with image 1 for 3 and 5 and mirrored for 5
 * and 7 (dqk 51c2:0fc8). Hand axes, clubs and hammers (2, 3, 6) spin: four pictures (51c2:0053; the
 * 6346:1b5b ones), 50 ms apart; a thrown weapon (0x36, 0x37, where the rules have a thrown slot)
 * the same. A sling stone (0x1c, 0x1d, 0x43) or another is two pictures, 10 ms or 20 ms apart. One
 * flight frame, 10 ms, for an arrow. */
void cok_combat_missile_pictures(const cok_rules *rules, uint8_t d, uint8_t type,
                                 cok_missile_pictures *out)
{
    const cok_rules_fight *F = &rules->fight;
    const cok_rules_missile *M = &F->missile;
    /* 6346:1b5b's four: ready, ready mirrored, attacking mirrored, attacking. */
    static const uint8_t images[4] = {0, 0, 1, 1}, mirrors[4] = {0, 1, 1, 0};
    memset(out, 0, sizeof *out);
    out->count = 1;
    out->flight_frames = 1;
    out->delay = 10;
    if (listed(F->arrows, type)) {
        cok_missile_picture *p = &out->pictures[0];
        if ((d & 1) != 0) {
            p->slot = (uint8_t)(M->arrow.slot + 1);
            p->image = d == 3 || d == 5 ? 1 : 0;
            p->mirror = d == 5 || d == 7;
        } else {
            p->slot = (uint8_t)(M->arrow.slot + d % 4);
            p->image = (uint8_t)(d >> 2);
        }
        out->sound = M->arrow.sound;
    } else if (type == 2 || type == 3 || type == 6 ||
               ((type == 0x36 || type == 0x37) && M->thrown.slot != 0)) {
        const cok_missile_kind *kind = type == 2 || type == 3 || type == 6 ? &M->spin : &M->thrown;
        for (uint8_t k = 0; k < 4; ++k)
            out->pictures[k] = (cok_missile_picture){kind->slot, images[k], k, mirrors[k] != 0};
        out->count = 4;
        out->flight_frames = 4;
        out->delay = 0x32;
        out->sound = kind->sound;
    } else {
        bool stone = type == 0x1c || type == 0x1d || type == 0x43;
        const cok_missile_kind *kind = stone ? &M->stone : &M->other;
        out->pictures[0] = (cok_missile_picture){kind->slot, 0, 0, false};
        out->pictures[1] = (cok_missile_picture){kind->slot, 1, 1, false};
        out->count = 2;
        out->flight_frames = 2;
        out->delay = stone ? 10 : 0x14;
        out->sound = kind->sound;
    }
}

/* 432f:2beb: item flies from attacker to target (6346:1ba6). Its pictures are drawn into the
 * flash, then the sound, then the flight, a step at a time. */
static bool missile(cok_adventure *game, cok_character *attacker, cok_character *target,
                    const uint8_t *item)
{
    const cok_rules *rules = cok_game_rules(game);
    if (rules->fight.missile.lead_sound) cok_arena_sound(game, SOUND_ARROW);
    uint8_t d;
    if (!direction(game, attacker, target, &d)) return false;
    cok_missile_pictures p;
    cok_combat_missile_pictures(rules, d, item_type_of(game, item), &p);
    bool ok = true;
    for (uint8_t k = 0; ok && k < p.count; ++k) {
        const cok_missile_picture *m = &p.pictures[k];
        ok = cok_arena_missile_frame(game, m->slot, m->image, m->frame, m->mirror);
    }
    cok_arena_sound(game, p.sound);
    if (!ok) return false;
    const cok_combat *combat = &game->combat;
    return cok_arena_missile(game, cok_combat_x(combat, attacker->record),
                             cok_combat_y(combat, attacker->record),
                             cok_combat_x(combat, target->record),
                             cok_combat_y(combat, target->record), p.flight_frames, p.delay);
}

/* The end of 432f:1a45 for the item it was given (1 + its index, the attacker's): unless the
 * weapon is a hoopak, its count less the attacks made with slot 1, a byte; at 0 it goes, a thrown
 * weapon (but a spiritual hammer, effect 0x17) into the pool after the missile recovered or at the
 * end, unreadied, as the new missile. Dark Queen's (52db:18d6's 1ad2-1c0d) reads the count at
 * item_record.count and the effect at item_record.effect. */
bool cok_combat_use_up(cok_adventure *game, cok_character *attacker, size_t item)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_rules_item_record *I = &rules->item_record;
    if (cok_combat_hoopak(&game->item_types, attacker)) return true;
    uint8_t *it = attacker->items[item - 1];
    if (it[I->count] > 0) it[I->count] = (uint8_t)(it[I->count] - game->combat.swings[1]);
    if (it[I->count] != 0) return true;
    bool thrown;
    if (!cok_combat_thrown(&game->item_types, attacker, &thrown))
        return undefined(game, "an item type past ITEMS reads past the table (DS:5886)");
    if (thrown && !cok_effect_is(rules, it[I->effect], COK_EFFECT_HAMMER)) {
        cok_pool *pool = &game->pool;
        size_t at = 0;
        if (pool->item_count > 0) {
            /* From the head, until the last or the missile recovered. */
            size_t i = 0;
            while (i + 1 < pool->item_count && i + 1 != pool->missile) ++i;
            at = i + 1;
        }
        uint8_t copy[COK_ITEM_SIZE];
        memcpy(copy, it, sizeof copy);
        copy[I->readied] = 0;
        if (!cok_adventure_pool_insert(game, at, copy)) return undefined(game, "out of memory");
        pool->missile = at + 1;
    }
    cok_character_remove_item(attacker, item - 1); /* 6346:1697 */
    return true;
}

/* The same end for an item an effect took during the strike (0x43 takes
 * the striking item, 3f44:1dc5), which the original has unlinked and freed
 * (6346:1697) and goes on using: its bytes stay as they were, but the
 * first eight, which the heap's free list takes, and nothing is allocated
 * meanwhile. Its count less the attacks made with slot 1; at 0 6346:1697,
 * not finding it among the attacker's items, says "Tried to Lose item &
 * couldn't find it!" (6346:1670, 1521:096c: row 24, yellow, a key). The
 * tests of a hoopak (6346:3086) and a thrown weapon (30bd) read the
 * readied weapon, which 0x43 has just cleared (3f44:1f7a): neither holds,
 * so the copy of the freed node into the pool (refused, its first eight
 * bytes the heap's) is never reached. */
static bool use_up_freed(cok_adventure *game, cok_character *attacker, uint8_t *it)
{
    const cok_rules *rules = cok_game_rules(game);
    const cok_rules_item_record *I = &rules->item_record;
    if (cok_combat_hoopak(&game->item_types, attacker)) return true;
    if (it[I->count] > 0) it[I->count] = (uint8_t)(it[I->count] - game->combat.swings[1]);
    if (it[I->count] != 0) return true;
    bool thrown;
    if (!cok_combat_thrown(&game->item_types, attacker, &thrown))
        return undefined(game, "an item type past ITEMS reads past the table (DS:5886)");
    if (thrown && !cok_effect_is(rules, it[I->effect], COK_EFFECT_HAMMER))
        return undefined(game, "a freed item's copy goes into the pool with the heap's free list "
                               "in its first bytes (432f:1c8e; dqk 52db:1b30-1b56, 177e:13d2)");
    if (rules->fight.freed_remove_unported != NULL)
        return cok_adventure_not_yet(game, "a strike's item removed",
                                     rules->fight.freed_remove_unported);
    cok_adventure_alert(game, "Tried to Lose item & couldn't find it!", 14);
    return true;
}

/* The facing a target turns to on a blow from d (52db:18d6): 2 for a record with the battle's
 * facing effect (0xd5, 177e:1734), else (d + 4) % 8. */
static uint8_t turned(cok_adventure *game, const cok_character *target, uint8_t d)
{
    const cok_combat_block *B = cok_game_rules(game)->combat.combat_block;
    if (B != NULL && B->facing_effect != 0 &&
        cok_character_find_effect(target, B->facing_effect) != NULL)
        return 2;
    return (uint8_t)((d + 4) % 8);
}

bool cok_combat_attack(cok_adventure *game, cok_character *attacker, cok_character *target,
                       bool behind, size_t item, bool *over)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    uint8_t *a = attacker->record;
    cok_combat_record *ca = record_of(game, attacker), *ct = record_of(game, target);
    if (ca == NULL || ct == NULL) return false;
    if (item > attacker->item_count)
        return undefined(game, "the attack's item is not the attacker's (432f:1a45)");
    combat->show_actions = true;
    combat->panel = true;
    combat->round_limit = (uint8_t)(game->effects.rolls.round + 15);
    /* The target turns away from the attacker, or, if shown, faces it as
     * it is drawn; if shown and already hit twice, it flips and is drawn
     * back. */
    uint8_t d = 0;
    bool shown;
    if (ct->hits < 2 && !behind) {
        if (!direction(game, target, attacker, &d)) return false;
        ct->facing = turned(game, target, d);
    } else {
        if (!visible(game, target, false, &shown)) return false;
        if (shown) {
            d = ct->facing;
            if (!behind) ct->facing = turned(game, target, d);
        }
    }
    if (!visible(game, target, false, &shown)) return false;
    if (shown && !cok_arena_pose(game, target, d, 0, false)) return false;
    if (!direction(game, attacker, target, &d) || !cok_arena_panel(game, attacker) ||
        !cok_arena_pose(game, attacker, d, 1, false))
        return false;
    ca->target = target->record;
    cok_arena_wait(game, 100); /* 1962:029c; dqk 1df9:052a */
    /* The item is held across the strike: one that goes meanwhile, as an
     * effect can take it, the original goes on using freed, as its bytes
     * were. */
    size_t held = attacker->held;
    attacker->held = item;
    uint8_t freed[COK_ITEM_SIZE] = {0};
    if (item != 0) memcpy(freed, attacker->items[item - 1], sizeof freed);
    bool ok = item == 0 || missile(game, attacker, target, attacker->items[item - 1]);
    size_t weapon = attacker->slots[0];
    /* Dark Queen's sling test (52db:18d6's 1a47) reads the readied weapon through NULL when there
     * is none (the IVT, taken as none): the port takes it as none (weapon != 0). */
    if (ok && weapon != 0 &&
        (item_type_of(game, attacker->items[weapon - 1]) == 0x1c ||
         item_type_of(game, attacker->items[weapon - 1]) == 0x1d))
        ok = missile(game, attacker, target, attacker->items[weapon - 1]);
    *over = true;
    if (ok &&
        (cok_field_u8_at(L, a, COK_FIELD_ATTACKS_LEFT, 1) > 0 ||
         cok_field_u8_at(L, a, COK_FIELD_ATTACKS_LEFT, 2) > 0)) {
        uint8_t *selected = game->vm.character;
        game->vm.character = a;
        ok = cok_combat_strike(game, attacker, target, behind, item != 0, over);
        if (ok && item != 0) {
            if (attacker->held == 0)
                ok = use_up_freed(game, attacker, freed);
            else
                ok = cok_combat_use_up(game, attacker, attacker->held);
        }
        ok = ok && stats(game, attacker);
        if (ok) game->vm.character = selected;
    }
    attacker->held = held;
    if (!ok) return false;
    if (*over) cok_combat_end_turn(attacker);
    if (!visible(game, attacker, false, &shown)) return false;
    return !shown || (cok_arena_pose(game, attacker, ca->facing, 1, true) &&
                      cok_arena_pose(game, attacker, ca->facing, 0, false));
}

bool cok_combat_sweep(cok_adventure *game, cok_character *attacker, cok_character *target,
                      bool *swept)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    const cok_rules_fight *F = &cok_game_rules(game)->fight;
    cok_combat *combat = &game->combat;
    uint8_t *a = attacker->record;
    *swept = false;
    cok_combat_record *ca = record_of(game, attacker);
    if (ca == NULL) return false;
    if (cok_field_u8_at(L, a, COK_FIELD_ATTACKS_LEFT, 1) >= ca->sweeps ||
        cok_field_u8(L, target->record, COK_FIELD_HIGHEST_LEVEL) != 0)
        return true;
    uint8_t d, n;
    if (!distance(game, attacker, target, &d)) return false;
    if (d != 1) return true;
    if (!cok_combat_side_list(game, attacker, 1, false, !F->sweep_no_yell, &n)) return false;
    uint8_t count = 0;
    unsigned at = 0;
    for (unsigned i = 1; i <= n; ++i) {
        cok_character *e = combatant(game, combat->enemies[i], "432f:0fce");
        if (e == NULL) return false;
        if (e == target) at = i;
        if (cok_field_u8(L, e->record, COK_FIELD_HIGHEST_LEVEL) == 0) ++count;
    }
    if (count <= cok_field_u8_at(L, a, COK_FIELD_ATTACKS_LEFT, 1)) return true;
    if (count > ca->sweeps) count = ca->sweeps;
    if (!cok_arena_say(game, attacker, "sweeps", 10, true)) return false;
    /* The target goes first, where it was listed; one not listed takes
     * the place a byte the original never set says. */
    if (combat->combatant[combat->enemies[1]].character != target) {
        if (at == 0)
            return undefined(game, "the swept target is not among those listed, whose place is "
                                   "a byte never set (432f:110b; dkk 5340:0eaf's [bp-5], read at "
                                   "0fe3)");
        combat->enemies[at] = combat->enemies[1];
        combat->enemies[1] = cok_combat_index(combat, target->record);
    }
    for (unsigned i = 1; i <= n; ++i) {
        cok_character *e = combatant(game, combat->enemies[i], "432f:0fce");
        if (e == NULL) return false;
        if (count == 0 || cok_field_u8(L, e->record, COK_FIELD_HIGHEST_LEVEL) != 0) continue;
        if (!cok_combat_book(game, attacker, e)) return false;
        cok_field_set8_at(L, a, COK_FIELD_ATTACKS_LEFT, 1, 1);
        /* DS:7199 (52e4 passes DS:bd2e, the over flag, combat->attack_over). */
        if (!cok_combat_attack(game, attacker, e, false, 0, &combat->attack_over)) return false;
        --count;
    }
    *swept = true;
    return true;
}

bool cok_combat_can_attack(cok_adventure *game, cok_character *attacker,
                           const uint8_t *target, bool *can)
{
    return cok_combat_can_attack_allies(game, attacker, target, false, can);
}

bool cok_combat_can_attack_allies(cok_adventure *game, cok_character *attacker,
                                  const uint8_t *target, bool allies, bool *can)
{
    cok_rolls *rolls = &game->effects.rolls;
    *can = false;
    if (target == NULL) return true;
    if (target == attacker->record) {
        *can = true;
        return true;
    }
    cok_character *t = member_of(game, target);
    if (t == NULL) return undefined(game, "the target is not in the list (432f:11d4)");
    rolls->untargetable = 0;
    /* dkk 5340:10ab runs the target's event 1 with the attacker selected
     * (DS:a2c2), and refuses one of the attacker's own side. */
    bool sides = cok_game_rules(game)->fight.attack_sides;
    uint8_t *selected = game->vm.character;
    if (sides) game->vm.character = attacker->record;
    bool shown = event(game, t, 1);
    if (sides) game->vm.character = selected;
    if (!shown) return false;
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (rolls->untargetable == 0 && sides && !allies &&
        cok_field_u8(L, target, COK_FIELD_HOSTILE) ==
            cok_field_u8(L, attacker->record, COK_FIELD_HOSTILE)) {
        rolls->untargetable = 1;
    } else if (rolls->untargetable == 0) {
        /* Event 0 runs no handler, with the attacker aiming at it. */
        cok_combat_record *ca = record_of(game, attacker);
        if (ca == NULL) return false;
        uint8_t *aimed = ca->target;
        ca->target = (uint8_t *)target;
        bool ok = event(game, attacker, 0);
        ca->target = aimed;
        if (!ok) return false;
    }
    *can = rolls->untargetable == 0;
    return true;
}

bool cok_combat_pick_target(cok_adventure *game, cok_character *c, uint8_t range, bool flag,
                            bool force, bool *found)
{
    return cok_combat_pick_target_side(game, c, range, flag, force, false, found);
}

bool cok_combat_pick_target_side(cok_adventure *game, cok_character *c, uint8_t range, bool flag,
                                 bool force, bool allies, bool *found)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    cok_combat_record *cr = record_of(game, c);
    if (cr == NULL) return false;
    *found = false;
    if (force) {
        cr->target = NULL;
    } else if (cr->target != NULL) {
        bool keep = false;
        const uint8_t *t = cr->target;
        if (cok_field_u8(L, t, COK_FIELD_HOSTILE) !=
                cok_field_u8(L, c->record, COK_FIELD_HOSTILE) &&
            cok_field_u8(L, t, COK_FIELD_ACTIVE) != 0 &&
            !cok_combat_can_attack_allies(game, c, t, allies, &keep))
            return false;
        if (!keep) cr->target = NULL;
    }
    if (cr->target != NULL) *found = true;
    bool pass = false, last = false;
    while (!*found && !last) {
        last = pass;
        if (pass && !force) combat->see_all = 1;
        uint8_t tries = 20, n;
        if (!cok_combat_side_list(game, c, range, allies, true, &n)) return false;
        if (cok_game_rules(game)->fight.pick_tries_listed && n > 0) {
            /* dqk 52db:3d9e: a draw first, its pick not used; then as many tries as listed. */
            roll(game, 1, n);
            tries = n;
        }
        while (tries > 0 && !*found && n > 0) {
            --tries;
            uint8_t pick;
            const cok_character *first = combat->combatant[combat->enemies[1]].character;
            if (cok_character_find_named(c, cok_game_rules(game), COK_EFFECT_YELLED_AT) != NULL &&
                (first != NULL ? first->record : NULL) == combat->yelled && tries == 19)
                pick = 1;
            else
                pick = roll(game, 1, n);
            if (combat->enemies[pick] == 0) continue;
            cok_character *t = combatant(game, combat->enemies[pick], "432f:3f9f");
            if (t == NULL) return false;
            bool can = flag && combat->see_all != 0;
            if (!can && !cok_combat_can_attack_allies(game, c, t->record, allies, &can)) return false;
            if (can) {
                *found = true;
                cr->target = t->record;
                continue;
            }
            combat->enemies[pick] = 0;
            bool left = false;
            for (unsigned i = 1; i <= n; ++i)
                if (combat->enemies[i] > 0) left = true;
            if (!left) n = 0;
        }
        pass = true;
    }
    combat->see_all = 0;
    return true;
}

/* Movement. */

/* Whether e holds one of the effects that bar a free attack (52db:08e6's tests, the descriptor's
 * free_attack_barred, 0-ended; none for Champions and Death Knights). */
static bool barred(const cok_character *e, const uint8_t *ids)
{
    if (ids == NULL) return false;
    for (; *ids != 0; ++ids)
        if (cok_character_find_effect(e, *ids) != NULL) return true;
    return false;
}

/* 432f:068f: each enemy beside c (6346:26e2) that guards and is not
 * helpless, while c can act, is shown, stops guarding and attacks it. */
static bool guards(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    uint8_t n;
    if (!cok_combat_enemies(game, c, 1, &n)) return false;
    for (unsigned i = 1; i <= n; ++i) {
        if (cok_field_u8(L, c->record, COK_FIELD_ACTIVE) == 0) continue;
        cok_character *e = combatant(game, combat->enemies[i], "432f:068f");
        if (e == NULL) return false;
        cok_combat_record *ce = record_of(game, e);
        if (ce == NULL) return false;
        if (ce->guarding == 0 || cok_combat_helpless(e, cok_game_rules(game))) continue;
        if (!cok_arena_centre(game, cok_combat_x(combat, c->record),
                              cok_combat_y(combat, c->record), 2, 8))
            return false;
        ce->guarding = 0;
        bool over;
        if (!cok_combat_book(game, e, c) || !cok_combat_attack(game, e, c, false, 0, &over))
            return false;
    }
    return true;
}

bool cok_combat_step(cok_adventure *game, cok_character *c, uint8_t dir)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    cok_combat_record *cr = record_of(game, c);
    uint8_t n;
    if (cr == NULL || !index_of(game, c, &n, "432f:077a")) return false;
    if (dir > 8) return undefined(game, "direction %u is past the steps (DS:1ed6, 432f:077a)", dir);
    int8_t x = combat->combatant[n].x, y = combat->combatant[n].y;
    int8_t nx = s8(x + cok_step_x[dir]), ny = s8(y + cok_step_y[dir]);
    /* The cell is read without a check: off the map, the heap around it. */
    int at = ny * COK_COMBAT_WIDTH + nx;
    if (at < 0 || at >= COK_COMBAT_WIDTH * COK_COMBAT_HEIGHT)
        return undefined(game, "a step off the map reads the heap around it (432f:07fe)");
    uint8_t value = combat->cells[at / COK_COMBAT_WIDTH][at % COK_COMBAT_WIDTH];
    if (value >= cok_data_count(cok_game_rules(game)->data, COK_DATA_TERRAIN, 0))
        return undefined(game, "terrain 0x%02x is past the table (DS:1ee4, 432f:077a)", value);
    uint8_t cost = (uint8_t)(cok_combat_terrain(cok_game_rules(game), value).cost *
                             ((dir & 1) != 0 ? 3 : 2));
    cr->movement = cost > cr->movement ? 0 : (uint8_t)(cr->movement - cost);
    uint8_t margin = 1;
    if (cok_field_u8(L, c->record, COK_FIELD_COMPUTER) != 0) {
        margin = 3;
        if (!cok_combat_on_view(s8(nx - combat->view_x), s8(ny - combat->view_y)) &&
            combat->show_actions && !cok_arena_centre(game, x, y, 2, 8))
            return false;
    }
    if (combat->show_actions && !cok_arena_erase(game, 0, 0, n)) return false;
    combat->combatant[n].x = nx;
    combat->combatant[n].y = ny;
    if (!cok_combat_occupy(combat, cok_game_rules(game)))
        return undefined(game, "a footprint is written outside the occupants (6beb:0375)");
    if (combat->show_actions && !cok_arena_centre(game, nx, ny, margin, 8)) return false;
    cr->hits = 0;
    cr->turning = 0;
    cok_arena_sound(game, cok_game_rules(game)->fight.step_sound);
    if (!guards(game, c)) return false;
    if (cok_field_u8(L, c->record, COK_FIELD_ACTIVE) == 0 ||
        cok_combat_helpless(c, cok_game_rules(game)))
        cr->movement = 0;
    return true;
}

bool cok_combat_opportunity(cok_adventure *game, cok_character *c, uint8_t dir)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    uint8_t n0, count;
    if (!index_of(game, c, &n0, "432f:0986")) return false;
    if (dir > 8) return undefined(game, "direction %u is past the steps (DS:1ed6, 432f:0986)", dir);
    if (!cok_combat_enemies(game, c, 1, &count)) return false;
    if (count == 0) return true;
    /* Those beside it, not helpless or made to flee (the original's twelve
     * bytes hold any footprint's neighbours)... */
    uint8_t left[13] = {0};
    unsigned m = 0;
    for (unsigned i = 1; i <= count; ++i) {
        cok_character *e = combatant(game, combat->enemies[i], "432f:0986");
        if (e == NULL) return false;
        cok_combat_record *ce = record_of(game, e);
        if (ce == NULL) return false;
        /* dkk 5340:0860: nor one holding the effect that denies them. */
        uint8_t denied = cok_game_rules(game)->fight.free_attack_effect;
        if (cok_combat_helpless(e, cok_game_rules(game)) || ce->forced != 0 ||
            (denied != 0 && cok_character_find_effect(e, denied) != NULL))
            continue;
        if (m == 12) return undefined(game, "more than twelve enemies beside one overrun the list "
                                            "(432f:0a3b)");
        left[++m] = combat->enemies[i];
    }
    /* ... that are not beside it after the step, its place moved for the
     * while. */
    cok_combatant *self = &combat->combatant[n0];
    self->x = s8(self->x + cok_step_x[dir]);
    self->y = s8(self->y + cok_step_y[dir]);
    uint8_t after;
    bool ok = cok_combat_enemies(game, c, 1, &after);
    self->x = s8(self->x - cok_step_x[dir]);
    self->y = s8(self->y - cok_step_y[dir]);
    if (!ok) return false;
    for (unsigned j = 1; j <= m; ++j)
        for (unsigned i = 1; i <= after; ++i)
            if (combat->enemies[i] == left[j]) left[j] = 0;
    for (unsigned j = 1; j <= m; ++j) {
        if (left[j] == 0 || cok_field_u8(L, c->record, COK_FIELD_ACTIVE) == 0) continue;
        combat->panel = true;
        combat->show_actions = true;
        cok_character *e = combatant(game, left[j], "432f:0986");
        if (e == NULL) return false;
        cok_combat_record *ce = record_of(game, e);
        bool can, missile, thrown;
        if (ce == NULL || !cok_combat_can_attack(game, e, c->record, &can)) return false;
        if (!can) continue;
        if (!missile_weapon(game, e, &missile)) return false;
        if (missile) {
            if (!cok_combat_thrown(&game->item_types, e, &thrown))
                return undefined(game, "an item type past ITEMS reads past the table (DS:5886)");
            if (!thrown) continue;
        }
        bool done = false;
        /* Five directions from its facing + 6, as bytes. */
        uint8_t first = (uint8_t)(ce->facing + 6), last = (uint8_t)(ce->facing + 10);
        for (unsigned d = first; d <= last; ++d) {
            if (done) continue;
            if (ce->initiative <= 0 && ce->hits != 0) {
                bool in;
                if (!cok_combat_in_arc(cok_combat_x(combat, e->record),
                                       cok_combat_y(combat, e->record),
                                       cok_combat_x(combat, c->record),
                                       cok_combat_y(combat, c->record), (uint8_t)(d % 8), &in))
                    return undefined(game, "6b30:054a returns an uninitialized byte");
                if (!in) continue;
            }
            /* The last slot of the two with attacks left, else 1 (2 with
             * no attacks a round in the first), given one attack if it has
             * none. */
            uint8_t slot = cok_field_u8_at(L, e->record, COK_FIELD_BASE_ATTACKS, 1) == 0 ? 2 : 1;
            for (uint8_t s = 1; s <= 2; ++s)
                if (cok_field_u8_at(L, e->record, COK_FIELD_ATTACKS_LEFT, s) > 0) slot = s;
            if (cok_field_u8_at(L, e->record, COK_FIELD_ATTACKS_LEFT, slot) == 0)
                cok_field_set8_at(L, e->record, COK_FIELD_ATTACKS_LEFT, slot, 1);
            ce->attack_slot = slot;
            uint8_t *aimed = ce->target;
            /* A barred blow is not made, but the turn's free attack is used up all the same
             * (dqk 52db:08e6: its tests end with done set and the target restored). */
            if (!barred(e, cok_game_rules(game)->fight.free_attack_barred) &&
                !cok_combat_attack(game, e, c, true, 0, &combat->attack_over)) /* DS:7199 */
                return false;
            done = true;
            ce->target = aimed;
            if (cok_field_u8(L, c->record, COK_FIELD_ACTIVE) != 0) {
                combat->panel = true;
                if (!cok_arena_panel(game, c)) return false;
            }
        }
    }
    return true;
}

bool cok_combat_flee(cok_adventure *game, cok_character *c)
{
    const cok_rules_fight *F = &cok_game_rules(game)->fight;
    bool away = false;
    /* 52db:0e26: with the ambush byte at 0x20 (DS:c2e7) no flight is made, and nothing is listed. */
    if (!F->flee_blocked_by_ambush || game->ambush != 0x20) {
        uint8_t n;
        if (!cok_combat_enemies(game, c, 0xff, &n)) return false;
        away = n == 0;
        if (!away) {
            uint8_t mine, theirs;
            if (!cok_combat_movement(game, c, &mine) || !cok_combat_fastest_enemy(game, c, &theirs))
                return false;
            mine = (uint8_t)(mine >> 1);
            away = theirs < mine || (theirs == mine && roll(game, 1, 2) == 1);
        }
    }
    const cok_rules_fight_words *W = &cok_game_rules(game)->fight.words;
    if (away) {
        if (!cok_combat_leave(game, c, 3, W->got_away)) return false;
    } else {
        cok_arena_notice(game, W->blocked); /* 6346:1827 */
    }
    cok_combat_end_turn(c);
    return true;
}

/* 3f44:272a's gating. */
bool cok_combat_gate(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    const cok_party *party = &game->party;
    size_t n = party->count, q = 0, p = 0;
    uint8_t side = cok_field_u8(L, c->record, COK_FIELD_HOSTILE);
    /* q: the first record of the party list (DS:609a, +0x17f) on another
     * side, n for none; p: the first waiting (status 9). */
    while (q < n && cok_field_u8(L, party->members[q]->record, COK_FIELD_HOSTILE) == side) ++q;
    while (p < n && cok_field_u8(L, party->members[p]->record, COK_FIELD_STATUS) != 9) ++p;
    bool done = false, around_c = false;
    int8_t k = 0;
    for (;;) {
        if (k > 7) {
            if (!around_c && q == n) {
                around_c = done = true;
            } else if (!around_c) {
                ++q;
                if (q == n)
                    return undefined(game, "gating reads the side of the record after the last, "
                                           "at 0000:018a (3f44:2807)");
                if (cok_field_u8(L, party->members[q]->record, COK_FIELD_HOSTILE) == side)
                    around_c = done = true;
            }
            k = 0;
        }
        if (p == n) break;
        /* With none on another side, NULL's place: entry 0's, 0, 0. */
        const uint8_t *qr = around_c ? c->record : q < n ? party->members[q]->record : NULL;
        int8_t x = qr != NULL ? cok_combat_x(combat, qr) : 0;
        int8_t y = qr != NULL ? cok_combat_y(combat, qr) : 0;
        bool placed = false;
        do {
            int8_t nx = (int8_t)(x + cok_step_x[k]), ny = (int8_t)(y + cok_step_y[k]);
            if (nx > 0x31 || nx < 0 || ny > 0x18 || ny < 0)
                return undefined(game, "gating tries a cell off the map, and never the next "
                                       "(3f44:2895): the game hangs");
            uint8_t occupant, terrain;
            cok_combat_cell(combat, nx, ny, &occupant, &terrain);
            if (occupant == 0 && terrain == 0x17) {
                /* One not put back moves on all the same: past the last, the
                 * next free cell places NULL's record. */
                if (p == n)
                    return undefined(game, "gating places the record after the last, through "
                                           "NULL (3f44:28e2)");
                cok_character *w = party->members[p];
                uint8_t i = cok_combat_index(combat, w->record);
                if (i == 0)
                    return undefined(game, "a waiting record that is not a combatant is placed "
                                           "through entry 0, over the count (3f44:2901)");
                combat->combatant[i].size = cok_field_u8(L, w->record, COK_FIELD_SIZE) & 7;
                combat->combatant[i].x = nx;
                combat->combatant[i].y = ny;
                if (!cok_combat_revive(game, w,
                                       cok_field_u8(L, w->record, COK_FIELD_MAX_HIT_POINTS),
                                       "gates in", &placed))
                    return false;
                ++p;
                if (p == n || cok_field_u8(L, party->members[p]->record, COK_FIELD_STATUS) != 9)
                    done = true;
            }
            ++k;
        } while (!placed && k <= 7);
        if (done || around_c) break;
    }
    return true;
}

/* Deaths. */

bool cok_combat_kill(cok_adventure *game, cok_character *c, uint8_t status, const char *text)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t *r = c->record;
    if (!cok_arena_say(game, c, text, 10, false)) return false;
    if (cok_field_u8(L, r, COK_FIELD_STATUS) >= 6 && cok_field_u8(L, r, COK_FIELD_STATUS) <= 8)
        return true;
    cok_field_set8(L, r, COK_FIELD_STATUS, status);
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 0);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 0);
    int stale;
    if (!battle_only(game, c, &stale) || !event(game, c, 0x0d)) return false;
    if (cok_field_u8(L, r, COK_FIELD_ACTIVE) == 0 && cok_field_u8(L, r, COK_FIELD_STATUS) != 10 &&
        !kill(game, c, stale))
        return false;
    wait_speed(game);
    cok_arena_clear_text(game);
    if (game->vm.mode != 5) cok_adventure_party(game); /* 6346:07ba */
    return true;
}

bool cok_combat_revive(cok_adventure *game, cok_character *c, uint8_t hp, const char *text,
                       bool *placed)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    uint8_t *r = c->record;
    if (!cok_combat_place(combat, game->vm.mode, c, cok_game_rules(game),
                          (uint8_t)cok_combat_x(combat, r),
                          (uint8_t)cok_combat_y(combat, r), true, placed))
        return undefined(game, "a record is placed outside the map's tables (6beb:10f3)");
    if (!*placed) return true;
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, hp);
    if (game->vm.mode == 5) {
        bool shown = combat->show_actions;
        combat->show_actions = true;
        bool ok = cok_arena_turn(game, c, 3, false);
        combat->show_actions = shown;
        if (!ok) return false;
    }
    if (!cok_arena_flash(game, c, 1, text)) return false;
    if (!cok_combat_count_sides(combat, &game->party, cok_game_rules(game), game->ambush))
        return undefined(game, "a record on a side other than 0 or 1 (+0x18a) counts past "
                               "DS:6b2d (6346:268a)");
    return true;
}

/* Turning undead. */

bool cok_combat_undead(cok_adventure *game, cok_character *c, cok_character **undead,
                       uint8_t *limit, bool *found)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    uint8_t best = 0, n;
    *undead = NULL;
    *found = false;
    if (!cok_combat_enemies(game, c, 0xff, &n)) return false;
    for (unsigned i = 1; i <= n; ++i) {
        cok_character *e = combatant(game, combat->enemies[i], "432f:14f8");
        if (e == NULL) return false;
        cok_combat_record *ce = record_of(game, e);
        if (ce == NULL) return false;
        int8_t kind = cok_field_s8(L, e->record, COK_FIELD_UNDEAD);
        if (ce->forced != 0 || kind <= 0 || kind <= (int8_t)best || kind > (int8_t)*limit)
            continue;
        best = (uint8_t)kind;
        *undead = e;
        *found = true;
    }
    *limit = best;
    return true;
}

bool cok_combat_turn_undead(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    const cok_data_segment *D = cok_game_rules(game)->data;
    cok_combat *combat = &game->combat;
    const cok_rules_fight *F = &cok_game_rules(game)->fight;
    uint8_t *r = c->record;
    cok_combat_record *cr = record_of(game, c);
    if (cr == NULL || !cok_arena_say(game, c, "turns undead...", 10, false)) return false;
    cok_text_clear(&game->screen, &game->font, 40, 0, 24, 0); /* 67b5:0c7b */
    wait_speed(game);
    bool any = false;
    ++cr->turns;
    uint8_t limit = 13, extra = 6, count, d20;
    uint8_t level;
    if (F->turning == COK_TURNING_DEATH_KNIGHTS) {
        /* dkk 5340:119b: the d20 first, the count at the first undead (a
         * byte at -1 till then); the better of the cleric's level and the
         * paladin's less 2, signed bytes, compared as words. */
        d20 = roll(game, 1, 20);
        count = 0xff;
        int8_t lv = cok_field_s8_at(L, r, COK_FIELD_CLASS_LEVEL, 0);
        int paladin = cok_field_s8_at(L, r, COK_FIELD_CLASS_LEVEL, 3) - 2;
        if (lv < paladin) lv = (int8_t)paladin;
        if (cok_field_u8(L, r, COK_FIELD_DEITY) == 2) lv = (int8_t)(lv + 2);
        if (lv > 8) lv = lv < 14 ? 9 : 10;
        uint8_t less = (uint8_t)cok_ecl_var(&game->vm, COK_VAR_TURNING);
        level = lv < (int)less ? 0 : (uint8_t)(lv - less);
    } else {
        count = roll(game, 1, 12);
        d20 = roll(game, 1, 20);
        /* The words' product and sum, as a byte. */
        int former = cok_character_former_class(r, cok_game_rules(game)) ? 1 : 0;
        level = (uint8_t)(former * cok_character_former_level(cok_game_rules(game), r, 0) +
                          cok_field_s8_at(L, r, COK_FIELD_CLASS_LEVEL, 0));
        if (cok_field_u8(L, r, COK_FIELD_DEITY) == 2) level = (uint8_t)(level + 2);
    }
    for (;;) {
        cok_character *u;
        bool found;
        if (!cok_combat_undead(game, c, &u, &limit, &found)) return false;
        if (!found || count == 0) break;
        long at = cok_data_offset2(D, COK_DATA_TURNING,
                                   cok_field_s8(L, u->record, COK_FIELD_UNDEAD),
                                   (int8_t)level);
        if (!cok_data_holds(D, COK_DATA_TURNING, at))
            return undefined(game, "turning undead of kind %d at level %d reads DS:%04x, which the "
                                   "port does not hold (432f:1397)",
                             cok_field_s8(L, u->record, COK_FIELD_UNDEAD), (int8_t)level,
                             (int)(at & 0xffff));
        int8_t v = (int8_t)cok_data_held(D, at);
        if (count == 0xff && F->turning == COK_TURNING_DEATH_KNIGHTS)
            count = v < 0 ? (uint8_t)(roll(game, 1, 6) + 6) : roll(game, 1, 12);
        if (d20 < (v < 0 ? -v : v)) {
            --limit;
            continue;
        }
        any = true;
        if (!cok_arena_turn(game, u, 3, false)) return false;
        combat->panel = true;
        if (!cok_arena_panel(game, u)) return false;
        if (v > 0) {
            if (!cok_combat_leave(game, u, 3, "is turned")) return false;
        } else {
            /* 6beb:0e08's stale byte follows 6346:1883 (432f:1425). */
            if (!cok_arena_say(game, u, F->words.destroyed, 10, false) ||
                !kill(game, u, COK_ARENA_STALE_UNKNOWN))
                return false;
            cok_field_set8(L, u->record, COK_FIELD_STATUS, 8);
            cok_field_set8(L, u->record, COK_FIELD_ACTIVE, 0);
        }
        if (extra > 0) --extra;
        --count;
        if (count == 0 && extra > 0 && v < 0) ++count;
        cok_arena_clear_text(game);
    }
    if (!any) cok_camp_notice(game, F->words.nothing); /* 6346:1827 */
    if (!cok_combat_count_sides(combat, &game->party, cok_game_rules(game), game->ambush))
        return undefined(game, "a record on a side other than 0 or 1 (+0x18a) counts past "
                               "DS:6b2d (6346:268a)");
    cok_combat_end_turn(c);
    cok_arena_clear_text(game);
    return true;
}

bool cok_combat_hoopak(const cok_item_types *types, const cok_character *c)
{
    size_t weapon = c->slots[0];
    size_t at = types->record_type_at != 0 ? types->record_type_at : 0x2e;
    return weapon != 0 && weapon <= c->item_count && c->items[weapon - 1][at] == 0x43;
}

bool cok_combat_thrown(const cok_item_types *types, const cok_character *c, bool *thrown)
{
    bool missile;
    *thrown = false;
    if (!cok_combat_missile_weapon(types, c, &missile)) return false;
    if (!missile) return true;
    /* The readied weapon's type at the game's item_record.type (0x2e Champions', Death Knights';
     * 0x28 Dark Queen's), as weapon_type reads it (round.c). */
    size_t at = types->record_type_at != 0 ? types->record_type_at : 0x2e;
    uint8_t type = c->items[c->slots[0] - 1][at];
    *thrown = (types->type[type][14] & 0x14) == 0x14 || type == 0x43;
    return true;
}

/* eclplay's --combat melee. */

/* 432f:3219 in attack mode, on an enemy (432f:2f12 asks only about an
 * ally): the cursor off, the view's centre redrawn, a sweep, or the
 * target booked and attacked with the ammunition, but none for a thrown
 * weapon a square away. */
static bool aimed(cok_adventure *game, cok_character *attacker, cok_character *target, bool *over)
{
    cok_combat *combat = &game->combat;
    combat->cursor = 0;
    if (!cok_arena_centre(game, s8(combat->view_x + 3), s8(combat->view_y + 3), 3, 8)) return false;
    bool swept;
    if (!cok_combat_sweep(game, attacker, target, &swept)) return false;
    if (swept) {
        cok_combat_end_turn(attacker);
        *over = true;
        return true;
    }
    if (!cok_combat_book(game, attacker, target)) return false;
    size_t item = 0;
    bool missile, has, thrown;
    if (!missile_weapon(game, attacker, &missile)) return false;
    if (missile) {
        if (!cok_combat_ammunition(game, attacker, &item, &has) ||
            !cok_combat_thrown(&game->item_types, attacker, &thrown))
            return undefined(game, "an item type past ITEMS reads past the table (DS:5886)");
        if (has && thrown) {
            uint8_t d;
            if (!distance(game, attacker, target, &d)) return false;
            if (d == 1) item = 0;
        }
    }
    return cok_combat_attack(game, attacker, target, false, item, over);
}

bool cok_combat_melee(cok_adventure *game, cok_character *c)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    cok_combat *combat = &game->combat;
    /* An attack that leaves the turn going has felled its target with
     * attacks left; each such fells one, so the list runs out. */
    for (unsigned attacks = 0; attacks < COK_COMBATANTS; ++attacks) {
        if (cok_field_u8(L, c->record, COK_FIELD_ACTIVE) == 0) break;
        bool missile, has = false;
        size_t ammunition = 0;
        uint8_t n, range = 1;
        if (!missile_weapon(game, c, &missile)) return false;
        if (missile && !cok_combat_ammunition(game, c, &ammunition, &has))
            return undefined(game, "an item type past ITEMS reads past the table (DS:5886)");
        if (!cok_combat_enemies(game, c, 1, &n)) return false;
        if (n == 0 && missile && has) {
            const uint8_t *type;
            if (!weapon_type(game, c, &type)) return false;
            range = type[12] > 2 ? (uint8_t)(type[12] - 1) : 1;
            if (!cok_combat_enemies(game, c, range, &n)) return false;
        }
        cok_character *target = NULL;
        for (unsigned i = 1; i <= n && target == NULL; ++i) {
            cok_character *e = combatant(game, combat->enemies[i], "the melee rule");
            bool can;
            if (e == NULL || !cok_combat_can_attack(game, c, e->record, &can)) return false;
            if (can) target = e;
        }
        if (target == NULL) break;
        bool over;
        if (!aimed(game, c, target, &over)) return false;
        if (over) return true;
    }
    cok_combat_end_turn(c);
    return true;
}
