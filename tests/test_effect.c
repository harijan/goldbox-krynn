#include "effect.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static cok_ecl vm;
static cok_party party;
static cok_item_types types;
static cok_effects fx;

/* A party member with strength 12/0 who can act, AC 5 and throws of 15. */
static cok_character *member(void)
{
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    for (size_t i = 0; i < 6; ++i) c->record[0x10 + 2 * i] = c->record[0x11 + 2 * i] = 12;
    c->record[0x189] = 1;
    c->record[0x18d] = 55;
    memset(c->record + 0xd0, 15, 5);
    CHECK(cok_party_add(&party, &cok_rules_champions, c));
    return c;
}

/* A fresh game with an empty party, mode 4. */
static void reset(void)
{
    cok_party_free(&party);
    cok_effects_free(&fx);
    memset(&vm, 0, sizeof vm);
    vm.rules = &cok_rules_champions;
    vm.mode = 4;
    cok_effects_init(&fx, &cok_rules_champions, &vm, &party, &types);
}

static cok_effect *add(cok_character *c, uint8_t id, uint16_t duration, uint8_t value, bool on_remove)
{
    cok_effect *e = cok_character_add_effect(c, id, duration, value, on_remove);
    CHECK(e != NULL);
    return e;
}

static size_t count(const cok_character *c)
{
    size_t n = 0;
    for (const cok_effect *e = c->effects; e != NULL; e = e->next) ++n;
    return n;
}

/* What the say hook was given, each ended by ";". */
static char said_text[256];

/* Whether each say waited (6346:1883's flag), "1" or "0" a say. */
static char said_waits[64];

static void said(cok_effects *effects, cok_character *c, const char *text, bool wait,
                 void *context)
{
    (void)effects, (void)c, (void)context;
    size_t used = strlen(said_text);
    snprintf(said_text + used, sizeof said_text - used, "%s;", text);
    used = strlen(said_waits);
    if (used + 1 < sizeof said_waits) {
        said_waits[used] = wait ? '1' : '0';
        said_waits[used + 1] = '\0';
    }
}

/* The ids of c's effects, as a string of hex pairs. */
static const char *ids(const cok_character *c)
{
    static char out[128];
    out[0] = '\0';
    for (const cok_effect *e = c->effects; e != NULL; e = e->next)
        snprintf(out + strlen(out), sizeof out - strlen(out), "%02x", e->id);
    return out;
}

/* A seed whose first d20 is roll. */
static uint32_t seed_for(uint8_t roll)
{
    for (uint32_t s = 1;; ++s) {
        uint32_t t = s;
        if (cok_tp_random(&t, 20) + 1 == roll) return s;
    }
}

static void test_list(void)
{
    reset();
    cok_character *c = member();
    cok_effect *a = add(c, 0x05, 0, 1, false), *b = add(c, 0x13, 0, 2, false);
    add(c, 0x05, 0, 3, false);
    CHECK(strcmp(ids(c), "051305") == 0 && cok_character_find_effect(c, 0x05) == a);
    /* By pointer, then the first with an id; an id it lacks is no change. */
    CHECK(cok_effects_remove(&fx, c, b, 0x13));
    CHECK(cok_effects_remove(&fx, c, NULL, 0x05) && strcmp(ids(c), "05") == 0);
    CHECK(c->effects->value == 3 && cok_character_find_effect(c, 0x13) == NULL);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x40) && count(c) == 1);
    /* Removing an effect from a list it is not in writes through NULL. */
    cok_character *other = member();
    cok_effect *stray = add(other, 0x05, 0, 0, false);
    CHECK(!cok_effects_remove(&fx, c, stray, 0x05) && strstr(fx.error, "0000:0005") != NULL);
    /* Handlers run on removal only when the effect asks. 0x3a, death
     * throes, then adds 0x3b and 0x3c and removes the first 0x39. */
    add(c, 0x39, 0, 0, false);
    add(c, 0x3a, 6, 0, false);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x3a) && strcmp(ids(c), "0539") == 0);
    add(c, 0x3a, 6, 0, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x3a) && strcmp(ids(c), "053b3c") == 0);
    CHECK(c->effects->next->next->duration == 3 && c->effects->next->next->on_remove);
    /* Effect 0 has no handler: the original calls 0000:0000. Effect 4's
     * is a monster's attack, which 5b04:58ed installs at startup, and
     * which breathes only in combat. */
    add(c, 0x00, 0, 0, true);
    CHECK(!cok_effects_remove(&fx, c, NULL, 0x00) && strstr(fx.error, "0000:0000") != NULL);
    add(c, 0x04, 0, 0, true);
    CHECK(!cok_effects_remove(&fx, c, NULL, 0x04) && strstr(fx.error, "5b04:4ab8") != NULL);
    /* A handler that writes a combat record fails on one with none. */
    add(c, 0x1a, 0, 0, true);
    CHECK(!cok_effects_remove(&fx, c, NULL, 0x1a) && strstr(fx.error, "3f44:09e8") != NULL);
    /* 0x72's (a slayer's) only reads it, for an attack's amount: outside
     * combat nothing. */
    add(c, 0x72, 0, 0, true);
    uint8_t amount = fx.rolls.amount;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x72) && fx.rolls.amount == amount);
    /* 0x78's handler is the item routine, which reads an item's +0x3d
     * past the effect's 9 bytes. */
    add(c, 0x78, 0, 0, true);
    CHECK(!cok_effects_remove(&fx, c, NULL, 0x78) && strstr(fx.error, "3f44:3888") != NULL);
    CHECK(strstr(fx.error, "+0x3d") != NULL);
}

/* Removing an effect that changes strength or charisma recomputes the
 * score from the base, the readied items and the remaining effects. */
static void test_abilities(void)
{
    reset();
    cok_character *c = member();
    uint8_t *r = c->record;
    r[0x1d] = 40;
    /* 0x0c with value 51 made strength 18/50; without it, 12/40. */
    r[0x11] = 18;
    r[0x1c] = 50;
    add(c, 0x0c, 10, 51, false);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0c) && r[0x11] == 12 && r[0x1c] == 40);
    /* A second one stays: its value 0x70 gives 12 (112 - 100), no better. */
    add(c, 0x0c, 10, 51, false);
    add(c, 0x0c, 10, 0x70, false);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0c) && r[0x11] == 12 && r[0x1c] == 40);
    /* 0x26 adds its value (here 1, as 18/0) to strength below 19 for a
     * fighter: 12 + 18 is past 18, so 18 with (30 - 18) * 10, past 100. */
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0c));
    r[0xfb] = 1;
    add(c, 0x26, 0, 1, false);
    add(c, 0x26, 10, 1, false);
    CHECK(cok_effects_remove(&fx, c, c->effects->next, 0x26) && r[0x11] == 18 && r[0x1c] == 100);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x26));
    /* A former ranger (+0x105) counts as a fighter too. */
    r[0xfb] = 0;
    r[0x105] = 1;
    add(c, 0x26, 0, 1, false);
    add(c, 0x26, 10, 1, false);
    CHECK(cok_effects_remove(&fx, c, c->effects->next, 0x26) && r[0x11] == 18 && r[0x1c] == 100);
    r[0x105] = 0;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x26) && r[0x11] == 12 && r[0x1c] == 40);
    /* Values up to 0x65 give 18 with the value - 1, so 0x65 is 18/100. */
    add(c, 0x0c, 0, 0x65, false);
    add(c, 0x0c, 0, 0x65, false);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0c) && r[0x11] == 18 && r[0x1c] == 100);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0c));
    /* An 18 with more exceptional strength beats 19 (60f4:15db). */
    r[0x10] = 19;
    add(c, 0x0c, 0, 51, false);
    add(c, 0x0c, 0, 51, false);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0c) && r[0x11] == 18 && r[0x1c] == 50);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0c) && r[0x11] == 19 && r[0x1c] == 40);
    r[0x10] = 12;
    /* Items: power 3 (18/100) and 0x0d (strength 3) readied. */
    c->items = calloc(2, COK_ITEM_SIZE);
    c->item_count = 1;
    c->items[0][0x3e] = 0x83;
    c->items[0][0x34] = 1;
    add(c, 0x26, 0, 0, false);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x26) && r[0x11] == 18 && r[0x1c] == 100);
    c->items[0][0x3e] = 0x8d;
    add(c, 0x0c, 0, 0, false);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0c) && r[0x11] == 3 && r[0x1c] == 0);
    /* Charisma: base 12, another 0x0e adding 2, an item of power 6 less 1. */
    c->items[0][0x3e] = 0x86;
    add(c, 0x0e, 5, 4, false);
    add(c, 0x0e, 5, 2, false);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0e) && r[0x1b] == 13);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0e) && r[0x1b] == 11);
}

/* Spiritual hammer: when it ends the hammer goes and the stats are
 * recomputed. */
static void test_hammer(void)
{
    reset();
    cok_character *c = member();
    c->record[0x10f] = 2; /* base dice: 1d2 */
    c->items = calloc(2, COK_ITEM_SIZE);
    c->item_count = 2;
    c->items[0][0x2e] = 0x10;
    c->items[1][0x2e] = 6;
    c->items[1][0x31] = 0x79;
    c->items[1][0x34] = 1;
    char error[200];
    CHECK(cok_character_stats(c, &cok_rules_champions, &types, error, sizeof error));
    CHECK(c->slots[0] == 2 && c->record[0x193] == 4 && c->record[0x142] == 2);
    add(c, 0x17, 0, 0, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x17));
    CHECK(c->item_count == 1 && c->items[0][0x2e] == 0x10 && c->slots[0] == 0);
    CHECK(c->record[0x193] == 2 && c->record[0x142] == 1);
    /* With a hammer, or 16 items as last counted (+0x142), it only
     * recomputes the stats. */
    add(c, 0x17, 0, 0, false);
    c->record[0x142] = 16;
    c->record[0x193] = 99;
    CHECK(cok_effects_dispatch(&fx, c, 0x13) && c->record[0x193] == 2 && c->record[0x142] == 1);
    c->items[0][0x2e] = 6;
    c->items[0][0x31] = 0x79;
    c->record[0x193] = 99;
    CHECK(cok_effects_dispatch(&fx, c, 0x13) && c->record[0x193] == 2 && c->item_count == 1);
    /* Without one it adds a hammer at the end, unreadied, and says so; it
     * cannot without a way to print. */
    c->items[0][0x31] = 0;
    CHECK(!cok_effects_dispatch(&fx, c, 0x13) && strstr(fx.error, "3f44:07b5") != NULL);
    CHECK(c->item_count == 2);
    c->item_count = 1;
    fx.say = said;
    said_text[0] = '\0';
    CHECK(cok_effects_dispatch(&fx, c, 0x13) && strcmp(said_text, "Gains an item;") == 0);
    const uint8_t *h = c->items[1];
    CHECK(c->item_count == 2 && h[0x2e] == 6 && h[0x30] == 6 && h[0x31] == 0x79 && h[0x32] == 1);
    CHECK(h[0x3d] == 0x17 && h[0x3e] == 0x80 && h[0x34] == 0 && h[0x39] == 0 && h[0x2f] == 0);
    CHECK(c->slots[0] == 0 && c->record[0x142] == 2);
    fx.say = NULL;
}

/* A readied item of type for c, with bonus. */
static void ready(cok_character *c, uint8_t type, int bonus)
{
    uint8_t (*items)[COK_ITEM_SIZE] = realloc(c->items, (c->item_count + 1) * COK_ITEM_SIZE);
    CHECK(items != NULL);
    c->items = items;
    uint8_t *item = c->items[c->item_count++];
    memset(item, 0, COK_ITEM_SIZE);
    item[0x2e] = type;
    item[0x34] = 1;
    item[0x32] = (uint8_t)bonus;
    char error[200];
    CHECK(cok_character_stats(c, &cok_rules_champions, &types, error, sizeof error));
}

static void unready_all(cok_character *c)
{
    c->item_count = 0;
    char error[200];
    CHECK(cok_character_stats(c, &cok_rules_champions, &types, error, sizeof error));
}

/* Damage to c (event 5) from the selected character's weapon. */
static uint8_t damage_from(cok_character *c, uint8_t amount)
{
    fx.rolls.amount = amount;
    CHECK(cok_effects_dispatch(&fx, c, 5));
    return fx.rolls.amount;
}

/* Effects on damage by what the attacker strikes with (3f44:13a9): mace
 * 8 (blunt), sword 0x11 (edged), bow 0x16 (piercing, shooting arrows
 * 0x1e), holy water 0x36. */
static void test_weapons(void)
{
    reset();
    cok_character *c = member(), *attacker = member();
    vm.character = attacker->record;
    cok_effect *e = add(c, 0x5d, 0, 0, false);
    CHECK(damage_from(c, 10) == 10);
    ready(attacker, 0x08, 0);
    CHECK(damage_from(c, 10) == 5);
    unready_all(attacker);
    ready(attacker, 0x11, 0);
    CHECK(damage_from(c, 10) == 10);
    e->id = 0x64;
    CHECK(damage_from(c, 10) == 5);
    unready_all(attacker);
    ready(attacker, 0x08, 0);
    CHECK(damage_from(c, 10) == 10);
    unready_all(attacker);
    ready(attacker, 0x16, 0);
    CHECK(damage_from(c, 10) == 5);
    /* 0x67: only an item with a bonus hurts, from a player race or below
     * level 4; for a bow, the arrows'. */
    e->id = 0x67;
    CHECK(damage_from(c, 10) == 0);
    ready(attacker, 0x1e, 1);
    CHECK(damage_from(c, 10) == 10);
    unready_all(attacker);
    ready(attacker, 0x16, 1);
    CHECK(damage_from(c, 10) == 10); /* no arrows: the bow */
    ready(attacker, 0x1e, 0);
    CHECK(damage_from(c, 10) == 0);
    unready_all(attacker);
    ready(attacker, 0x11, 1);
    CHECK(damage_from(c, 10) == 10);
    unready_all(attacker);
    CHECK(damage_from(c, 10) == 0);
    attacker->record[0x5a] = 7;
    attacker->record[0xd6] = 4;
    CHECK(damage_from(c, 10) == 10);
    /* 0x65: holy water as the weapon deals 1d6 + 1. */
    e->id = 0x65;
    CHECK(damage_from(c, 10) == 10);
    ready(attacker, 0x36, 0);
    uint32_t seed = vm.seed;
    uint8_t expected = (uint8_t)(cok_tp_random(&seed, 6) + 2);
    CHECK(damage_from(c, 10) == expected && fx.rolls.dice == 1 && vm.seed == seed);
    /* No character selected: the original reads through NULL. */
    vm.character = NULL;
    fx.rolls.amount = 10;
    CHECK(!cok_effects_dispatch(&fx, c, 5) && strstr(fx.error, "none is selected") != NULL);
}

/* The handlers of the saving throw (event 0x0c) and of attack rolls on the
 * character (0x10), each alone. */
static void test_dispatch(void)
{
    reset();
    cok_character *c = member(), *other = member();
    uint8_t *r = c->record;
    vm.character = other->record;
    cok_rolls *k = &fx.rolls;
    static const struct {
        uint8_t id, value, damage_type, save_type, alignment;
        uint8_t save, attack, amount;
        uint8_t con, made, saved; /* constitution 0 for 12 */
    } cases[] = {
        {0x5e, 0, 0, 0, 0, 50 + 3, 50, 10, 0, 0, 0},    /* constitution 12: +3 */
        {0x5e, 0, 0, 1, 0, 50, 50, 10, 0, 0, 0},        /* but not for type 1 */
        {0x5e, 0, 0, 2, 0, 50 + 4, 50, 10, 17, 0, 0},   /* 14-17: +4 */
        {0x5e, 0, 0, 4, 0, 50 + 5, 50, 10, 18, 0, 0},   /* 18-20: +5 */
        {0x08, 0, 0, 0, 5, 52, 48, 10, 0, 0, 0},        /* protection from evil */
        {0x08, 0, 0, 0, 8, 52, 48, 10, 0, 0, 0},
        {0x08, 0, 0, 0, 7, 50, 50, 10, 0, 0, 0},
        {0x08, 0, 0, 0, 4, 50, 50, 10, 0, 0, 0},
        {0x09, 0, 0, 0, 6, 52, 48, 10, 0, 0, 0},        /* from good */
        {0x0a, 0, 2, 0, 0, 53, 50, 5, 0, 0, 0},         /* resist cold */
        {0x14, 0, 1, 0, 0, 53, 50, 5, 0, 0, 0},         /* resist fire */
        {0x14, 0, 2, 0, 0, 50, 50, 10, 0, 0, 0},
        {0x11, 0, 0, 0, 0, 51, 50, 10, 0, 0, 0},        /* shield */
        {0x21, 0, 0, 0, 0, 46, 46, 10, 0, 0, 0},        /* blindness */
        {0x24, 0, 0, 0, 0, 46, 46, 10, 0, 0, 0},
        {0x31, 0x00, 0, 0, 0, 51, 51, 10, 0, 0, 0},     /* prayer, same side */
        {0x31, 0x10, 0, 0, 0, 49, 49, 10, 0, 0, 0},
        {0x3d, 0, 1, 0, 0, 54, 50, 0, 0, 0, 0},         /* fire resistance, not magical */
        {0x3d, 0, 9, 0, 0, 54, 50, 6, 0, 0, 0},         /* magical: 2 less a die */
        {0x63, 0, 0, 0, 0, 100, 50, 10, 0, 0, 0},       /* type 0 always made */
        {0x63, 0, 0, 3, 0, 50, 50, 10, 0, 0, 0},
        {0x32, 0, 2, 0, 0, 52, 50, 10, 0, 0, 0},        /* cold resistant */
        {0x32, 0, 1, 0, 0, 50, 50, 20, 0, 0, 0},        /* fire vulnerable after a failed save */
        {0x32, 0, 1, 0, 0, 50, 50, 10, 0, 1, 0},        /* not after a save made */
        {0x36, 0, 1, 0, 0, 52, 50, 10, 0, 0, 0},
        {0x36, 0, 2, 0, 0, 50, 50, 20, 0, 1, 0},        /* cold vulnerable, whatever the save, */
        {0x36, 0, 2, 0, 0, 50, 50, 10, 0, 0, 1},        /* unless saved in this camp */
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        while (c->effects != NULL) CHECK(cok_effects_remove(&fx, c, c->effects, c->effects->id));
        add(c, cases[i].id, 0, cases[i].value, false);
        other->record[0x10a] = cases[i].alignment;
        r[0x18d] = 55;
        r[0x19] = cases[i].con != 0 ? cases[i].con : 12;
        *k = (cok_rolls){.save_roll = 50, .attack_roll = 50, .amount = 10, .dice = 2,
                         .damage_type = cases[i].damage_type, .save_type = cases[i].save_type,
                         .save_made = cases[i].made, .saved = cases[i].saved};
        CHECK(cok_effects_dispatch(&fx, c, 0x0c));
        CHECK(k->save_roll == cases[i].save && k->attack_roll == cases[i].attack);
        CHECK(k->amount == cases[i].amount);
    }
    CHECK(r[0x18d] == 55); /* the last case; shield and blindness change it */
    /* Shield and blindness change the AC in place each time. */
    add(c, 0x11, 0, 0, false);
    r[0x18d] = 50;
    CHECK(cok_effects_dispatch(&fx, c, 0x0c) && r[0x18d] == 0x39);
    add(c, 0x21, 0, 0, false);
    CHECK(cok_effects_dispatch(&fx, c, 0x0c) && r[0x18d] == 0x39 - 4);
    CHECK(cok_effects_dispatch(&fx, c, 0x0c) && r[0x18d] == 0x39 - 4);

    /* Attack rolls on c: invisibility (unless the attacker has 0x18),
     * 0x2f against an attacker with bit 2 of +0x13f, displacement. */
    while (c->effects != NULL) CHECK(cok_effects_remove(&fx, c, c->effects, c->effects->id));
    add(c, 0x19, 0, 0, false);
    k->attack_roll = 10;
    CHECK(cok_effects_dispatch(&fx, c, 0x10) && k->attack_roll == 6 && k->untargetable == 1);
    add(other, 0x18, 0, 0, false);
    CHECK(cok_effects_dispatch(&fx, c, 0x10) && k->attack_roll == 6);
    add(c, 0x2f, 0, 0, false);
    other->record[0x13f] = 4;
    CHECK(cok_effects_dispatch(&fx, c, 0x10) && k->attack_roll == 2);
    cok_effect *d = add(c, 0x59, 0, 0, false);
    CHECK(cok_effects_dispatch(&fx, c, 0x10) && k->attack_roll == 0xff && d->value == 0x10);
    k->attack_roll = 10;
    CHECK(cok_effects_dispatch(&fx, c, 0x10) && k->attack_roll == 6);
    /* A roll of 0 after round 0 leaves it used. As combat starts (round 0,
     * roll 0) it is ready again. */
    k->attack_roll = 4;
    k->round = 1;
    CHECK(cok_effects_dispatch(&fx, c, 0x10) && k->attack_roll == 0 && d->value == 0x10);
    k->attack_roll = 4;
    k->round = 0;
    CHECK(cok_effects_dispatch(&fx, c, 0x10) && k->attack_roll == 0 && d->value == 0);
    /* With no character selected, 0x2f reads through NULL. */
    vm.character = NULL;
    CHECK(!cok_effects_dispatch(&fx, c, 0x10) && strstr(fx.error, "none is selected") != NULL);

    /* Prayer, protection and the like are shared by the party; not in
     * combat, where only members in range count. */
    reset();
    c = member();
    other = member();
    add(other, 0x31, 0, 0, false);
    k = &fx.rolls;
    k->save_roll = 10;
    CHECK(cok_effects_dispatch(&fx, c, 0x0c) && k->save_roll == 11);
    vm.mode = 5;
    CHECK(!cok_effects_dispatch(&fx, c, 0x0c) && strstr(fx.error, "combat map") != NULL);
    /* Silence (0x15) is shared too; its handler needs combat. Others are not. */
    vm.mode = 4;
    add(other, 0x15, 0, 0, false);
    CHECK(!cok_effects_dispatch(&fx, c, 0x0f) && strstr(fx.error, "3f44:06b2") != NULL);
    add(other, 0x21, 0, 0, false);
    k->save_roll = 10;
    CHECK(cok_effects_dispatch(&fx, c, 0x0c) && k->save_roll == 11);
    /* Minor globe: a spell of a level below 4, signed, does nothing. */
    add(c, 0x3f, 0, 0, false);
    static const struct {
        uint8_t spell, amount;
    } globe[] = {{1, 0}, {36, 9}, {58, 9}, {174, 0}}; /* levels 1, 7, 4 and 0xff */
    for (size_t i = 0; i < sizeof globe / sizeof *globe; ++i) {
        k->spell = globe[i].spell;
        k->amount = 9;
        CHECK(cok_effects_dispatch(&fx, c, 9) && k->amount == globe[i].amount);
    }
    k->spell = 0;

    /* The other events: bless and curse on morale (0x11), the rate (0x12),
     * resisting what a spell adds (9), cancelling damage (5, 6). */
    reset();
    c = member();
    k = &fx.rolls;
    add(c, 0x01, 0, 0, false);
    add(c, 0x02, 0, 0, false);
    k->morale = 3;
    k->attack_roll = 7;
    CHECK(cok_effects_dispatch(&fx, c, 0x11) && k->morale == 3 && k->attack_roll == 7);
    k->morale = 2;
    CHECK(cok_effects_dispatch(&fx, c, 0x11) && k->morale == 2);
    add(c, 0x2a, 0, 0, false);
    k->rate = 12;
    CHECK(cok_effects_dispatch(&fx, c, 0x12) && k->rate == 6);
    add(c, 0x60, 0, 0, false);
    add(c, 0x61, 0, 0, false);
    k->pending = 0x34;
    k->amount = 9;
    CHECK(cok_effects_dispatch(&fx, c, 9) && k->pending == 0 && k->amount == 0);
    k->pending = 0x35;
    k->amount = 9;
    CHECK(cok_effects_dispatch(&fx, c, 9) && k->pending == 0);
    add(c, 0x3b, 0, 0, false);
    k->amount = 9;
    CHECK(cok_effects_dispatch(&fx, c, 5) && k->amount == 0);
    /* Magic resistance against a pending spell needs the caster's level,
     * from the selected character. */
    reset();
    c = member();
    c->record[0x187] = 10;
    k->pending = 0x34;
    k->amount = 0;
    vm.character = NULL;
    CHECK(!cok_effects_dispatch(&fx, c, 6) && strstr(fx.error, "6346:29fe") != NULL);
    /* At level 6 (no cleric or mage level), 10 + 5 * 5 = 35: a d100 up to
     * 35 resists; magic damage too; other damage is not checked. */
    vm.character = c->record;
    k->spell = 0x34;
    bool resisted = false, kept = false;
    for (int i = 0; i < 40; ++i) {
        uint32_t seed = vm.seed;
        uint8_t d100 = (uint8_t)(cok_tp_random(&seed, 100) + 1);
        k->pending = 0x34;
        k->amount = 0;
        CHECK(cok_effects_dispatch(&fx, c, 9));
        CHECK((k->pending == 0) == (d100 <= 35));
        if (d100 <= 35) resisted = true; else kept = true;
    }
    CHECK(resisted && kept);
    k->pending = 0x34;
    k->amount = 5;
    k->damage_type = 1;
    uint32_t before = vm.seed;
    CHECK(cok_effects_dispatch(&fx, c, 9) && k->pending == 0x34 && vm.seed == before);
    /* Level 12 takes 5 off: a resistance of 3 never resists, one of 8 on a
     * d100 up to 3; at level 1, 230 + 50 always does. The original's chance
     * is a byte: 254 always resists, 280 is 24. */
    for (int bugs = 0; bugs < 2; ++bugs) {
        fx.original_bugs = bugs != 0;
        static const struct { uint8_t resistance, level; int mended, original; } wraps[] = {
            {3, 12, -2, 254}, {8, 12, 3, 3}, {230, 1, 280, 24}, {10, 20, -35, 221}};
        for (size_t w = 0; w < sizeof wraps / sizeof *wraps; ++w)
            for (int i = 0; i < 60; ++i) {
                c->record[0x187] = wraps[w].resistance;
                c->record[0xfe] = wraps[w].level;
                k->pending = 0x34;
                k->amount = 0;
                uint32_t seed = vm.seed;
                int d100 = (int)cok_tp_random(&seed, 100) + 1;
                CHECK(cok_effects_dispatch(&fx, c, 9) && vm.seed == seed);
                CHECK((k->pending == 0) == (d100 <= (bugs ? wraps[w].original : wraps[w].mended)));
            }
    }
    fx.original_bugs = false;
    k->amount = 5;
    /* 0x5b and 0x52 lose only the damage. */
    c->record[0x187] = 200;
    c->record[0xfe] = 12;
    k->damage_type = 8;
    k->pending = 0x5b;
    CHECK(cok_effects_dispatch(&fx, c, 9) && k->pending == 0x5b && k->amount == 0);
    k->pending = 0x52;
    k->amount = 5;
    CHECK(cok_effects_dispatch(&fx, c, 9) && k->pending == 0x52 && k->amount == 0);
    c->record[0xfe] = 0;
    c->record[0x187] = 0;
    k->spell = 0;
    /* The handlers of event 0x0e are monsters' attacks in combat. */
    add(c, 0x55, 0, 0, false);
    CHECK(!cok_effects_dispatch(&fx, c, 0x0e) && strstr(fx.error, "5b04:50cf") != NULL);
}

/* What the handlers do when their effect ends, for those that look at it
 * or change the record. */
static void test_removal(void)
{
    reset();
    cok_character *c = member();
    uint8_t *r = c->record;
    /* Charm: back to the side in bit 6, and a player character again. */
    r[0xe7] = 0xb3;
    r[0x18b] = 1;
    r[0x18a] = 1;
    add(c, 0x0b, 5, 0x60, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0b) && r[0x18a] == 1 && r[0xe7] == 0 && r[0x18b] == 0);
    /* Berserk: likewise, and to the party's side; applied, an NPC. */
    add(c, 0x4d, 0, 0, false);
    r[0xe7] = 0x90;
    CHECK(cok_effects_dispatch(&fx, c, 0x0f) && r[0x18b] == 1 && r[0xe7] == 0xb2);
    r[0xe7] = 0x10;
    CHECK(cok_effects_dispatch(&fx, c, 0x0f) && r[0xe7] == 0xb3);
    CHECK(cok_effects_dispatch(&fx, c, 0x0f) && r[0xe7] == 0xb3);
    c->effects->on_remove = true;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x4d) && r[0xe7] == 0 && r[0x18b] == 0 && r[0x18a] == 0);
    /* 0x6b: the side from its value. */
    r[0xe7] = 0xb3;
    add(c, 0x6b, 5, 1, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x6b) && r[0x18a] == 1 && r[0xe7] == 0);
    r[0xe7] = 0x85; /* a monster stays the computer's */
    add(c, 0x6b, 5, 0, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x6b) && r[0x18a] == 0 && r[0xe7] == 0x85);
    /* 0x6e: +0x5f from the knight level; 0 overflows the division. */
    r[0x100] = 11;
    add(c, 0x6e, 5, 0, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x6e) && r[0x5f] == 3);
    r[0x100] = 0;
    add(c, 0x6e, 5, 0, true);
    CHECK(!cok_effects_remove(&fx, c, NULL, 0x6e) && strstr(fx.error, "200") != NULL);
    /* A human's former knight levels count once its class passes the
     * level it changed at (66c2:0efb): former 6 + knight 8 - 1 = 13. */
    memset(r + 0xf9, 0, 16);
    r[0x5a] = 6;
    r[0xd7] = 5;
    r[0x100] = 8;
    r[0x108] = 6;
    add(c, 0x6e, 5, 0, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x6e) && r[0x5f] == 13 / 5 + 1);
    /* 0x38 and 0x6c add invisibility, for a minute or 255. */
    reset();
    c = member();
    add(c, 0x6c, 5, 0, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x6c) && strcmp(ids(c), "19") == 0);
    CHECK(c->effects->duration == 255 && c->effects->value == 0xff && !c->effects->on_remove);
    add(c, 0x38, 0, 0, false);
    CHECK(cok_effects_dispatch(&fx, c, 0x08) && strcmp(ids(c), "193819") == 0);
    /* 0x27, haste, doubles the rate; the first time it ages the character
     * a year and says so, which needs a way to print. */
    cok_effect *haste = add(c, 0x27, 0, 0x0f, false);
    fx.rolls.rate = 6;
    CHECK(!cok_effects_dispatch(&fx, c, 0x12) && strstr(fx.error, "3f44:0f78") != NULL);
    haste->value = 0x0f;
    c->record[0x60] = 0xff;
    c->record[0x61] = 0;
    fx.say = said;
    said_text[0] = '\0';
    CHECK(cok_effects_dispatch(&fx, c, 0x12) && fx.rolls.rate == 12 && haste->value == 0x1f);
    CHECK(c->record[0x60] == 0 && c->record[0x61] == 1 && strcmp(said_text, "ages;") == 0);
    CHECK(cok_effects_dispatch(&fx, c, 0x12) && fx.rolls.rate == 24 && c->record[0x60] == 0);
    fx.say = NULL;
    /* 0x2b, strength drain, comes back each hour; above 3 it weakens, with a
     * message; at 3 or less it brings 0x1f; while curing nothing. */
    reset();
    c = member();
    cok_character *mute = member();
    add(mute, 0x2b, 60, 7, true);
    mute->record[0x11] = 4;
    CHECK(!cok_effects_remove(&fx, mute, NULL, 0x2b) && strstr(fx.error, "3f44:1469") != NULL);
    CHECK(mute->record[0x11] == 4 && strcmp(ids(mute), "2b2b") == 0);
    add(c, 0x2b, 60, 7, true);
    c->record[0x11] = 4;
    fx.say = said;
    said_text[0] = '\0';
    said_waits[0] = '\0';
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2b) && strcmp(ids(c), "2b") == 0);
    CHECK(c->record[0x11] == 3 && strcmp(said_text, "is weakened;") == 0);
    CHECK(strcmp(said_waits, "1") == 0); /* row 10, with a pause */
    fx.say = NULL;
    CHECK(c->effects->duration == 60 && c->effects->value == 7 && c->effects->on_remove);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2b) && strcmp(ids(c), "2b1f") == 0);
    CHECK(c->effects->next->duration == 0 && c->effects->next->value == 0xff);
    CHECK(!c->effects->next->on_remove);
    CHECK(c->record[0x11] == 3);
    CHECK(c->effects->duration == 60 && c->effects->value == 7 && c->effects->on_remove);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2b) && strcmp(ids(c), "1f2b") == 0);
    fx.rolls.curing = 1;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2b) && strcmp(ids(c), "1f") == 0);
    fx.rolls.curing = 0;
    /* 0x39: +2 to hit and AC 2 better, each time. */
    add(c, 0x39, 0, 0, false);
    c->record[0x18d] = 50;
    fx.rolls.attack_roll = 5;
    CHECK(cok_effects_dispatch(&fx, c, 0x0a) && c->record[0x18d] == 52 && fx.rolls.attack_roll == 7);
}

/* The battle's side of the timers' and 0x4a's handlers, logged into
 * said_text with the says. */
static uint8_t *second_record;

static void log_hook(const char *format, unsigned a, unsigned b, const char *text)
{
    size_t used = strlen(said_text);
    snprintf(said_text + used, sizeof said_text - used, format, a, b, text);
}

static bool hook_damage(cok_effects *effects, cok_character *c, uint8_t amount, uint8_t kind,
                        bool saved, void *context)
{
    (void)context;
    log_hook("damage %u type %u", amount, effects->rolls.damage_type, "");
    log_hook(" kind %u saved %u;", kind, saved, "");
    c->record[0x197] = (uint8_t)(c->record[0x197] - amount);
    return true;
}

static bool hook_kill(cok_effects *effects, cok_character *c, uint8_t status, const char *text,
                      void *context)
{
    (void)effects, (void)context;
    log_hook("kill %u%.0u %s;", status, 0, text);
    c->record[0x188] = status;
    c->record[0x189] = 0;
    return true;
}

static void hook_party(cok_effects *effects, void *context)
{
    (void)effects, (void)context;
    log_hook("party;%.0u%.0u%s", 0, 0, "");
}

static bool hook_dispel(cok_effects *effects, void *context)
{
    (void)effects, (void)context;
    log_hook("dispel;%.0u%.0u%s", 0, 0, "");
    return true;
}

static bool hook_second(cok_effects *effects, cok_character *c, uint8_t **record, void *context)
{
    (void)effects, (void)c, (void)context;
    *record = second_record;
    return true;
}

/* A damage hook that also takes c's last effect and its first, and makes
 * another (as nested public calls may). */
static bool hook_damage_shuffle(cok_effects *effects, cok_character *c, uint8_t amount,
                                uint8_t kind, bool saved, void *context)
{
    cok_effect *last = c->effects;
    while (last->next != NULL) last = last->next;
    last->on_remove = false;
    CHECK(cok_effects_remove(effects, c, last, last->id));
    CHECK(cok_effects_remove(effects, c, c->effects, c->effects->id));
    add(c, 0x13, 0, 0, false);
    return hook_damage(effects, c, amount, kind, saved, context);
}

/* A damage hook that, the first time, takes c's first 0x13 and makes a
 * 0x1f for good. */
static bool shuffled_once;

static bool hook_damage_last(cok_effects *effects, cok_character *c, uint8_t amount,
                             uint8_t kind, bool saved, void *context)
{
    if (!shuffled_once) {
        shuffled_once = true;
        CHECK(cok_effects_remove(effects, c, NULL, 0x13));
        add(c, 0x1f, 0, 0xff, false);
    }
    return hook_damage(effects, c, amount, kind, saved, context);
}

static void hooks(void)
{
    fx.say = said;
    fx.damage = hook_damage;
    fx.kill = hook_kill;
    fx.party_list = hook_party;
    fx.dispel = hook_dispel;
    fx.second = hook_second;
    said_text[0] = '\0';
    said_waits[0] = '\0';
}

/* The timers' handlers, run when their effects end (3f44:05c3, 0725, 0d19,
 * 1469, 1504, 1acd), and 0x4a (26a5) and 0x6b applied (34f9). */
static void test_timer_handlers(void)
{
    reset();
    hooks();
    cok_character *c = member();
    uint8_t *r = c->record;
    r[0x197] = 5;
    r[0x62] = 10;
    /* 0x0f, poison: again for ten minutes with its value, then 1 point of
     * type 0, and the party list outside combat. */
    add(c, 0x05, 0, 0, false);
    add(c, 0x0f, 10, 0x23, true);
    fx.rolls.damage_type = 9;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0f) && strcmp(ids(c), "050f") == 0);
    CHECK(c->effects->next->duration == 10 && c->effects->next->value == 0x23);
    CHECK(c->effects->next->on_remove && r[0x197] == 4 && fx.rolls.damage_type == 0);
    CHECK(strcmp(said_text, "damage 1 type 0 kind 0 saved 0;party;") == 0);
    /* At 2 hit points still; at 1 none, nor the list; in combat no list. */
    r[0x197] = 2;
    said_text[0] = '\0';
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0f) && r[0x197] == 1);
    CHECK(strcmp(said_text, "damage 1 type 0 kind 0 saved 0;party;") == 0);
    said_text[0] = '\0';
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0f) && r[0x197] == 1 && said_text[0] == '\0');
    CHECK(strcmp(ids(c), "050f") == 0);
    vm.mode = 5;
    r[0x197] = 3;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0f) && r[0x197] == 2);
    CHECK(strcmp(said_text, "damage 1 type 0 kind 0 saved 0;") == 0);
    vm.mode = 4;
    /* While curing it neither comes back nor hurts. */
    fx.rolls.curing = 1;
    said_text[0] = '\0';
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0f) && strcmp(ids(c), "05") == 0);
    CHECK(r[0x197] == 2 && said_text[0] == '\0');
    fx.rolls.curing = 0;
    /* Run with no effect, it reads the value through NULL. */
    CHECK(!cok_effects_run(&fx, c, 0x0f, NULL) && strstr(fx.error, "3f44:05c3") != NULL);
    CHECK(!cok_effects_run(&fx, c, 0x2c, NULL) && strstr(fx.error, "3f44:1504") != NULL);
    CHECK(!cok_effects_run(&fx, c, 0x3e, NULL) && strstr(fx.error, "3f44:1acd") != NULL);
    CHECK(!cok_effects_run(&fx, c, 0x2b, NULL) && strstr(fx.error, "3f44:1469") != NULL);
    /* While curing the value read is never used: nothing happens. */
    fx.rolls.curing = 1;
    CHECK(cok_effects_run(&fx, c, 0x0f, NULL) && cok_effects_run(&fx, c, 0x3e, NULL));
    fx.rolls.curing = 0;
    /* Without the damage hook it fails. */
    fx.damage = NULL;
    add(c, 0x0f, 10, 0, true);
    CHECK(!cok_effects_remove(&fx, c, NULL, 0x0f) && strstr(fx.error, "60f4:1db7") != NULL);
    fx.damage = hook_damage;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x0f));
    /* 0x2c, wasting: the same, and at a hit point or none 0x1f, once. */
    reset();
    hooks();
    c = member();
    r = c->record;
    r[0x197] = 2;
    add(c, 0x2c, 0, 0x31, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2c) && strcmp(ids(c), "2c") == 0 && r[0x197] == 1);
    CHECK(c->effects->duration == 10 && c->effects->value == 0x31 && c->effects->on_remove);
    CHECK(strcmp(said_text, "damage 1 type 0 kind 0 saved 0;party;") == 0);
    said_text[0] = '\0';
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2c) && strcmp(ids(c), "2c1f") == 0);
    CHECK(c->effects->next->duration == 0 && c->effects->next->value == 0xff);
    CHECK(!c->effects->next->on_remove && said_text[0] == '\0');
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2c) && strcmp(ids(c), "1f2c") == 0);
    r[0x197] = 0;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2c) && strcmp(ids(c), "1f2c") == 0);
    /* 0x22, disease, runs 0x2b's and 0x2c's handlers with its value. */
    reset();
    hooks();
    c = member();
    r = c->record;
    r[0x197] = 6;
    add(c, 0x22, 0, 0x42, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x22) && strcmp(ids(c), "2b2c") == 0);
    CHECK(c->effects->duration == 60 && c->effects->value == 0x42);
    CHECK(c->effects->next->duration == 10 && c->effects->next->value == 0x42);
    CHECK(r[0x11] == 11 && r[0x197] == 5);
    CHECK(strcmp(said_text, "is weakened;damage 1 type 0 kind 0 saved 0;party;") == 0);
    /* Applied (flag 0, as nothing does) the same. */
    cok_effect *disease = add(c, 0x22, 0, 0x43, true);
    CHECK(cok_effects_run(&fx, c, 0x22, disease) && strcmp(ids(c), "2b2c222b2c") == 0);
    /* 0x16, Slow Poison's: the poisoned die, losing 0x37; 0x0f goes as
     * when curing, and curing is clear after. */
    reset();
    hooks();
    c = member();
    r = c->record;
    r[0x197] = 7;
    add(c, 0x37, 0, 0xff, false);
    add(c, 0x16, 0, 0, true);
    add(c, 0x0f, 10, 0, true);
    add(c, 0x0f, 10, 0, true);
    fx.rolls.curing = 1;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x16) && strcmp(ids(c), "0f") == 0);
    CHECK(strcmp(said_text, "kill 6 dies from poison;") == 0 && fx.rolls.curing == 0);
    CHECK(r[0x188] == 6 && r[0x197] == 7);
    said_text[0] = '\0';
    add(c, 0x16, 0, 0, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x16) && c->effects == NULL && said_text[0] == '\0');
    fx.kill = NULL;
    add(c, 0x37, 0, 0xff, false);
    add(c, 0x16, 0, 0, true);
    CHECK(!cok_effects_remove(&fx, c, NULL, 0x16) && strstr(fx.error, "60f4:00eb") != NULL);
    fx.kill = hook_kill;
    /* 0x3e, a high constitution's: again for an hour, then a hit point
     * healed below the most, "is partially healed" or "is fully healed",
     * and the list; none for one at its most or of another status. */
    reset();
    hooks();
    c = member();
    r = c->record;
    r[0x197] = 8;
    r[0x62] = 10;
    add(c, 0x3e, 0, 0x55, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x3e) && strcmp(ids(c), "3e") == 0 && r[0x197] == 9);
    CHECK(c->effects->duration == 60 && c->effects->value == 0x55 && c->effects->on_remove);
    CHECK(strcmp(said_text, "is partially healed;party;") == 0 && strcmp(said_waits, "1") == 0);
    said_text[0] = '\0';
    CHECK(cok_effects_remove(&fx, c, NULL, 0x3e) && r[0x197] == 10);
    CHECK(strcmp(said_text, "is fully healed;party;") == 0);
    said_text[0] = '\0';
    CHECK(cok_effects_remove(&fx, c, NULL, 0x3e) && r[0x197] == 10 && said_text[0] == '\0');
    r[0x197] = 2;
    r[0x188] = 2;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x3e) && r[0x197] == 2 && said_text[0] == '\0');
    /* Dying (5) and down, it heals to unconscious (4); out of combat to
     * okay. */
    r[0x188] = 5;
    r[0x189] = 0;
    r[0x197] = 0;
    vm.mode = 5;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x3e) && r[0x188] == 4 && r[0x197] == 1);
    CHECK(strcmp(said_text, "is partially healed;") == 0);
    vm.mode = 4;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x3e) && r[0x188] == 0 && r[0x189] == 1);
    fx.rolls.curing = 1;
    CHECK(cok_effects_remove(&fx, c, NULL, 0x3e) && c->effects == NULL);
    fx.rolls.curing = 0;
    /* 0x4a at event 0x0e: Dispel Magic on a d20 of 1. */
    reset();
    hooks();
    c = member();
    add(c, 0x4a, 0, 0xff, false);
    vm.seed = seed_for(2);
    CHECK(cok_effects_dispatch(&fx, c, 0x0e) && said_text[0] == '\0');
    uint32_t after = vm.seed;
    vm.seed = seed_for(2);
    cok_dice(&vm.seed, 1, 20);
    CHECK(vm.seed == after);
    vm.seed = seed_for(11); /* a d10 of 1 */
    CHECK(cok_effects_dispatch(&fx, c, 0x0e) && said_text[0] == '\0');
    vm.seed = seed_for(1);
    CHECK(cok_effects_dispatch(&fx, c, 0x0e) && strcmp(said_text, "dispel;") == 0);
    fx.dispel = NULL;
    vm.seed = seed_for(1);
    CHECK(!cok_effects_dispatch(&fx, c, 0x0e) && strstr(fx.error, "5b04:320f") != NULL);
    /* 0x6b applied: the computer controls it, made an NPC, and it turns on
     * the second listed around it; outside a battle it fails, as without
     * a combat record. */
    reset();
    hooks();
    c = member();
    r = c->record;
    cok_character *other = member();
    other->record[0x18a] = 1;
    second_record = other->record;
    cok_effect *turned = add(c, 0x6b, 0, 0, false);
    r[0xe7] = 0x85;
    CHECK(!cok_effects_run(&fx, c, 0x6b, turned) && strstr(fx.error, "3f44:34f9") != NULL);
    CHECK(r[0x18b] == 1 && r[0xe7] == 0xb2);
    cok_combat_record cr = {0};
    c->combat = &cr;
    CHECK(!cok_effects_run(&fx, c, 0x6b, turned) && strstr(fx.error, "6b30:08d8") != NULL);
    fx.in_battle = true;
    r[0xe7] = 0x10;
    r[0x18a] = 1;
    CHECK(cok_effects_run(&fx, c, 0x6b, turned) && r[0xe7] == 0xb3 && r[0x18a] == 0);
    CHECK(cr.target == other->record && said_text[0] == '\0');
    CHECK(cok_effects_run(&fx, c, 0x6b, turned) && r[0xe7] == 0xb3);
    second_record = NULL;
    CHECK(!cok_effects_run(&fx, c, 0x6b, turned) && strstr(fx.error, "0000:018a") != NULL);
    CHECK(cr.target == NULL);
    fx.in_battle = false;
    c->combat = NULL;
    /* A handler removes the walk's last effect (0x16's, 0x0f) and another
     * makes one later (0x2c again): the original's walk takes that for the
     * last if the heap put it where the last was; the port stops. */
    reset();
    hooks();
    c = member();
    c->record[0x197] = 5;
    add(c, 0x16, 10, 0, true);
    add(c, 0x2c, 10, 0, true);
    add(c, 0x05, 0, 0, false);
    add(c, 0x0f, 20, 0, true);
    CHECK(!cok_effects_pass_time(&fx, 1, 10) && strstr(fx.error, "heap put it") != NULL);
    CHECK(strstr(fx.error, "0x0f, the last") != NULL);
    /* Without the later one it goes on. */
    reset();
    hooks();
    c = member();
    c->record[0x197] = 5;
    add(c, 0x16, 10, 0, true);
    add(c, 0x05, 0, 0, false);
    add(c, 0x0f, 20, 0, true);
    CHECK(cok_effects_pass_time(&fx, 1, 10) && strcmp(ids(c), "05") == 0);
    /* An effect that ends second in the list starts the walk again from
     * the first. Here 0x0f does, putting itself back, then 0x16 does,
     * taking the last (another 0x0f); the copy, ten minutes passing, ends
     * at once and puts back another, made after the last went, which the
     * walk meets after starting again: the original's walk would end there
     * only if the heap put it in the last's block, and otherwise go on
     * the same way, perhaps for ever. */
    reset();
    hooks();
    c = member();
    c->record[0x197] = 9;
    add(c, 0x05, 0, 0, false);
    add(c, 0x0f, 10, 0, true);
    add(c, 0x16, 10, 0, true);
    add(c, 0x0f, 20, 0, true);
    CHECK(!cok_effects_pass_time(&fx, 2, 1) && strstr(fx.error, "0x0f, the last") != NULL);
    CHECK(c->record[0x197] == 7);
    /* The same when the effect made since is for good (0x1f): the
     * original's walk would end at it too if it took the last's block. */
    reset();
    hooks();
    fx.damage = hook_damage_last;
    shuffled_once = false;
    c = member();
    c->record[0x197] = 9;
    add(c, 0x05, 0, 0, false);
    add(c, 0x0f, 10, 0, true);
    add(c, 0x13, 20, 0, false);
    CHECK(!cok_effects_pass_time(&fx, 2, 1) && strstr(fx.error, "0x13, the last") != NULL);
    CHECK(strstr(fx.error, "effect 0x1f made since") != NULL);
    /* Slow Poison's 0x16, the last, ending after 0x0f (second) put itself
     * back: the walk is done, and the rest of the list it then looks at
     * (for time left) starts at the copy 0x16's handler freed. */
    reset();
    hooks();
    c = member();
    c->record[0x197] = 9;
    add(c, 0x37, 0, 0xff, false);
    add(c, 0x0f, 10, 0, true);
    add(c, 0x16, 10, 0, true);
    CHECK(!cok_effects_pass_time(&fx, 2, 1) && strstr(fx.error, "as it was counted down") != NULL);
    CHECK(strstr(fx.error, "0x0f") != NULL);
    /* Second and last, it ends the walk: the copy is not counted. */
    reset();
    hooks();
    c = member();
    c->record[0x197] = 9;
    add(c, 0x05, 0, 0, false);
    add(c, 0x0f, 10, 0, true);
    CHECK(cok_effects_pass_time(&fx, 2, 1) && strcmp(ids(c), "050f") == 0);
    CHECK(c->effects->next->duration == 10 && c->record[0x197] == 8);
    /* The one before the effect that ends removed, and the first made
     * since: the original compares them too. */
    reset();
    hooks();
    fx.damage = hook_damage_shuffle;
    c = member();
    c->record[0x197] = 5;
    add(c, 0x05, 0, 0, false);
    add(c, 0x0f, 10, 0, true);
    CHECK(!cok_effects_pass_time(&fx, 1, 10) && strstr(fx.error, "before the one") != NULL);
    CHECK(strstr(fx.error, "0x13 made since") != NULL);
    /* 0x47 turning a spell back outside a battle stops. */
    reset();
    c = member();
    add(c, 0x47, 0, 0xff, false);
    fx.rolls.spell = 0x0f;
    for (vm.seed = 1;; ++vm.seed) {
        uint32_t t = vm.seed;
        if (cok_tp_random(&t, 10) == 0) break;
    }
    CHECK(!cok_effects_dispatch(&fx, c, 6) && strstr(fx.error, "3f44:23a4") != NULL);
    CHECK(strstr(fx.error, "6346:1ba6") != NULL);
}

/* 57e4:0171: effects lose the minutes that pass, ten at a time, and end. */
static void test_timers(void)
{
    reset();
    cok_character *c = member(), *d = member();
    add(c, 0x05, 0, 0, false);
    cok_effect *e = add(c, 0x13, 25, 0, false);
    add(d, 0x05, 3, 0, false);
    CHECK(cok_effects_pass_time(&fx, 1, 2) && e->duration == 23 && d->effects->duration == 1);
    CHECK(fx.timed[0] == 1 && fx.timed[1] == 1);
    /* Unit 2 is ten minutes; d's effect ends and d has none left. */
    CHECK(cok_effects_pass_time(&fx, 2, 1) && e->duration == 13 && d->effects == NULL);
    CHECK(fx.timed[1] == 0 && strcmp(ids(c), "0513") == 0);
    /* In camp nothing is counted while no member of the party's size
     * (0x7f3e) had time left. */
    vm.mode = 2;
    vm.mem7c00[0x33e] = 2;
    fx.timed[0] = 0;
    CHECK(cok_effects_pass_time(&fx, 2, 1) && e->duration == 13);
    /* The last member counts. */
    fx.timed[1] = 1;
    CHECK(cok_effects_pass_time(&fx, 1, 1) && e->duration == 13 && fx.timed[1] == 0);
    fx.timed[0] = 1;
    CHECK(cok_effects_pass_time(&fx, 1, 1) && e->duration == 12 && fx.timed[0] == 1);
    e->duration = 13;
    /* An hour: 13 minutes runs out in the second ten. */
    vm.mode = 4;
    CHECK(cok_effects_pass_time(&fx, 3, 1) && strcmp(ids(c), "05") == 0 && fx.timed[0] == 0);
    /* Unit 0 counts as minutes. */
    e = add(c, 0x13, 25, 0, false);
    CHECK(cok_effects_pass_time(&fx, 0, 4) && e->duration == 21);
    /* When the second effect ends after a first that is counted down, the
     * walk starts again from the first, which loses the time twice. */
    reset();
    c = member();
    cok_effect *first = add(c, 0x05, 30, 0, false);
    add(c, 0x13, 5, 0, false);
    cok_effect *third = add(c, 0x18, 40, 0, false);
    CHECK(cok_effects_pass_time(&fx, 2, 1) && strcmp(ids(c), "0518") == 0);
    CHECK(first->duration == 10 && third->duration == 30);
    /* When it was the last when the walk began, the walk has stopped. */
    reset();
    c = member();
    first = add(c, 0x05, 30, 0, false);
    add(c, 0x13, 5, 0, false);
    CHECK(cok_effects_pass_time(&fx, 2, 1) && strcmp(ids(c), "05") == 0 && first->duration == 20);
    /* Effects past the last one, added on the way, are not counted down
     * but keep the member counted: 0x6c adds 0x19 for 255 minutes. */
    reset();
    c = member();
    add(c, 0x6c, 5, 0, true);
    add(c, 0x13, 5, 0, false);
    CHECK(cok_effects_pass_time(&fx, 2, 1) && strcmp(ids(c), "19") == 0);
    CHECK(c->effects->duration == 255 && fx.timed[0] == 1);
    /* An ending effect's handler runs: death throes add 0x3b and 0x3c,
     * which are not counted down until the next time. */
    reset();
    c = member();
    add(c, 0x3a, 6, 0, true);
    CHECK(cok_effects_pass_time(&fx, 2, 1) && strcmp(ids(c), "3b3c") == 0);
    CHECK(c->effects->next->duration == 3);
    /* The explosion that 0x3c sets off when it ends lists those around on
     * the combat map, which outside a battle is gone. */
    CHECK(!cok_effects_pass_time(&fx, 2, 1) && strstr(fx.error, "6b30:08d8") != NULL);
    /* The stats an effect changed are restored when it ends. */
    reset();
    c = member();
    c->record[0x11] = 18;
    c->record[0x1c] = 75;
    add(c, 0x0c, 60, 76, false);
    CHECK(cok_effects_pass_time(&fx, 3, 1) && c->effects == NULL && c->record[0x11] == 12);
}

static void test_rolls(void)
{
    reset();
    cok_character *c = member();
    uint8_t *r = c->record;
    bool hit, made;
    /* A d20 of 10 with bonus 46 beats +0x18d, 55; with 45 it only meets it ... */
    vm.seed = seed_for(10);
    CHECK(cok_effects_attack(&fx, c, 46, &hit) && hit && fx.rolls.attack_roll == 10);
    vm.seed = seed_for(10);
    CHECK(cok_effects_attack(&fx, c, 45, &hit) && !hit);
    /* ... but not with invisibility's -4. */
    add(c, 0x19, 0, 0, false);
    vm.character = r;
    vm.seed = seed_for(10);
    CHECK(cok_effects_attack(&fx, c, 46, &hit) && !hit && fx.rolls.attack_roll == 6);
    /* A 20 counts as 100; displacement makes it -1, a miss. */
    add(c, 0x59, 0, 0, false);
    vm.seed = seed_for(20);
    CHECK(cok_effects_attack(&fx, c, 0, &hit) && !hit && fx.rolls.attack_roll == 0xff);
    /* A 1 misses before the effects run. */
    vm.seed = seed_for(1);
    CHECK(cok_effects_attack(&fx, c, 200, &hit) && !hit && fx.rolls.attack_roll == 1);

    /* Saving throw 2 is 15: a 10 with the +5 of constitution 19 makes it. */
    reset();
    c = member();
    r = c->record;
    r[0x19] = 19;
    vm.seed = seed_for(10);
    CHECK(cok_effects_save(&fx, c, 2, 0, &made) && !made && fx.rolls.save_roll == 10);
    add(c, 0x5e, 0, 0xff, false);
    vm.seed = seed_for(10);
    CHECK(cok_effects_save(&fx, c, 2, 0, &made) && made && fx.rolls.save_roll == 15);
    CHECK(fx.rolls.save_type == 2 && fx.rolls.save_made == 1);
    /* The bonus and +0x17c are signed; a 20 is made before the effects. */
    vm.seed = seed_for(10);
    r[0x17c] = 0xff;
    CHECK(cok_effects_save(&fx, c, 2, 0xff, &made) && !made && fx.rolls.save_roll == 13);
    vm.seed = seed_for(20);
    r[0x19] = 2; /* the uninitialized local is not reached */
    CHECK(cok_effects_save(&fx, c, 2, 0, &made) && made && fx.rolls.save_roll == 20);
    vm.seed = seed_for(10);
    CHECK(!cok_effects_save(&fx, c, 2, 0, &made) && strstr(fx.error, "uninitialized") != NULL);
}

/* The effects of the characters the original saved: racial ones, all
 * permanent. */
static void test_saved(void)
{
    reset();
    static const struct {
        const char *base, *ids;
    } saved[] = {
        {"CHRDATA2", "1269"}, {"CHRDATA4", "5c5e07"}, {"CHRDATB5", "5e1a2f"}, {"CHRDATB6", "5c5e"},
    };
    char error[300];
    cok_character *chars[4];
    for (size_t i = 0; i < 4; ++i) {
        chars[i] = calloc(1, sizeof *chars[i]);
        CHECK(chars[i] != NULL);
        if (!cok_character_read(chars[i], &cok_rules_champions, "SAVE", saved[i].base, &types,
                                error, sizeof error)) {
            puts("effect: SAVE/ not present; saved characters not checked");
            free(chars[i]);
            for (size_t k = 0; k < i; ++k) {
                cok_character_free(chars[k]);
                free(chars[k]);
            }
            return;
        }
        CHECK(strcmp(ids(chars[i]), saved[i].ids) == 0);
        CHECK(cok_party_add(&party, &cok_rules_champions, chars[i]));
    }
    cok_character *molly = chars[1], *roark = chars[2];
    for (const cok_effect *e = molly->effects; e != NULL; e = e->next)
        CHECK(e->duration == 0 && e->value == 0xff && e->on_remove == (e->id == 0x07));
    /* A day passes and nothing ends. */
    CHECK(cok_effects_pass_time(&fx, 4, 1) && strcmp(ids(molly), "5c5e07") == 0);
    CHECK(fx.timed[0] == 0 && fx.timed[1] == 0);
    /* Roark, a dwarf of constitution 19, saves at +5 against spells. */
    CHECK(roark->record[0x19] == 19);
    bool made;
    vm.seed = seed_for(7);
    CHECK(cok_effects_save(&fx, roark, 4, 0, &made));
    CHECK(fx.rolls.save_roll == (uint8_t)(7 + (int8_t)roark->record[0x17c] + 5));
    /* Molly's 0x07 runs its handler when removed: outside combat it reads
     * its target through a combat record nil or freed, rolls its die (one
     * Random) and keeps nothing else, the THAC0 recomputed after. */
    uint32_t seed = vm.seed;
    uint8_t thac0 = molly->record[0x18c], amount = fx.rolls.amount;
    /* With no recompute after (ROB), the THAC0 it leaves is unknown. */
    CHECK(!cok_effects_remove(&fx, molly, NULL, 0x07) && strstr(fx.error, "3775:1da9") != NULL);
    CHECK(vm.seed == seed);
    CHECK(strcmp(ids(molly), "5c5e07") == 0);
    fx.failed = false;
    fx.stats_follow = true;
    CHECK(cok_effects_remove(&fx, molly, NULL, 0x07) && strcmp(ids(molly), "5c5e") == 0);
    fx.stats_follow = false;
    CHECK(vm.seed == seed * 0x08088405u + 1 && molly->record[0x18c] == thac0 &&
          fx.rolls.amount == amount);
}

/* 60f4:1743 for the other abilities: dexterity from items of power 2, 8
 * and 10; constitution with the maximum hit points; intelligence and
 * wisdom are not stored. */
static void test_more_abilities(void)
{
    reset();
    cok_character *c = member();
    uint8_t *r = c->record;
    c->items = calloc(3, COK_ITEM_SIZE);
    c->item_count = 3;
    for (size_t i = 0; i < 3; ++i) c->items[i][0x34] = 1;
    /* Power 2 adds 4 below dexterity 7, 2 up to 13 and 1 above. */
    c->items[0][0x3e] = 0x82;
    uint8_t dex[] = {6, 7, 13, 14};
    uint8_t want[] = {10, 9, 15, 15};
    for (size_t i = 0; i < 4; ++i) {
        r[0x16] = dex[i];
        CHECK(cok_effects_ability(&fx, c, 3) && r[0x17] == want[i]);
    }
    /* Power 8 of kind 3 adds 1 below 18, power 10 takes 2; power 0 and
     * unreadied items count for nothing. */
    c->items[1][0x3e] = 0x88;
    c->items[1][0x3d] = 3;
    c->items[2][0x3e] = 0x8a;
    r[0x16] = 17;
    CHECK(cok_effects_ability(&fx, c, 3) && r[0x17] == 17);
    c->items[2][0x34] = 0;
    CHECK(cok_effects_ability(&fx, c, 3) && r[0x17] == 19);
    c->items[0][0x3e] = 0x80;
    c->items[1][0x3e] = 0x80;
    CHECK(cok_effects_ability(&fx, c, 3) && r[0x17] == 17);
    /* Intelligence: nothing changes. */
    r[0x13] = 7;
    c->items[0][0x3e] = 0x8c;
    CHECK(cok_effects_ability(&fx, c, 1) && r[0x13] == 7);
    memset(c->items, 0, 3 * COK_ITEM_SIZE);
    /* Constitution: a level 3 fighter of constitution 17 with 30 of 40
     * hit points and 10 for its first level gets 3 a level above level 0,
     * 10 + 9 = 19; it loses 21, as many as it lacks, so 9 are left. A
     * ranger gets one more level; a mage 2 a level above 15. */
    r[0x18] = 17;
    r[0x62] = 40;
    r[0x197] = 30;
    r[0x11b] = 10;
    r[0xfb] = 3;
    CHECK(cok_effects_ability(&fx, c, 4) && r[0x19] == 17 && r[0x62] == 19 && r[0x197] == 9);
    r[0x197] = 30;
    r[0x62] = 19;
    r[0xfb] = 0;
    r[0xfd] = 3;
    CHECK(cok_effects_ability(&fx, c, 4) && r[0x62] == 22 && r[0x197] == 33);
    /* Two classes divide; a level at its class's top (DS:3903) or above
     * counts as one less, and constitution 15 gives 1 a level: the ranger
     * 4 (3, and one more), the mage 11 (20 capped at 12). */
    r[0xfe] = 20;
    r[0x18] = 15;
    CHECK(cok_effects_ability(&fx, c, 4) && r[0x62] == 10 + (4 + 11) / 2);
    /* A human that changed class at ranger level 5 (+0xd7) and is now a
     * fighter of 7: the former ranger levels get the extra level as the
     * ranger's own did (5 + 1 at 1 a level), the fighter's 2 above +0xd7;
     * with a former ranger level other than +0xd7, no extra level. */
    uint8_t before_change[COK_CHARACTER_MAX];
    memcpy(before_change, r, sizeof before_change);
    memset(r + 0xf9, 0, 16);
    r[0xd7] = 5;
    r[0x105] = 5;
    r[0xfb] = 7;
    r[0x62] = r[0x197] = 18;
    CHECK(cok_effects_ability(&fx, c, 4) && r[0x62] == 10 + 6 + 2);
    r[0x105] = 4;
    CHECK(cok_effects_ability(&fx, c, 4) && r[0x62] == 10 + 4 + 2);
    memcpy(r, before_change, sizeof before_change);
    /* 20 and up brings effect 0x3e; below, it goes, with its handler, which
     * adds it again and heals a point. */
    r[0x18] = 20;
    CHECK(cok_effects_ability(&fx, c, 4) && strcmp(ids(c), "3e") == 0);
    CHECK(c->effects->duration == 0x3c && c->effects->value == 0xff && c->effects->on_remove);
    cok_effect *kept = c->effects;
    kept->duration = 7;
    CHECK(cok_effects_ability(&fx, c, 4) && c->effects == kept && kept->duration == 7);
    r[0x18] = 19;
    r[0x197] = 3;
    fx.say = said;
    said_text[0] = '\0';
    CHECK(cok_effects_ability(&fx, c, 4) && strcmp(ids(c), "3e") == 0 && c->effects != kept);
    CHECK(c->effects->duration == 0x3c && c->effects->value == 0xff && c->effects->on_remove);
    CHECK(r[0x197] == 4 && strcmp(said_text, "is partially healed;") == 0);
    fx.say = NULL;
    /* With no class level the original divides by zero. */
    memset(r + 0xf9, 0, 8);
    CHECK(!cok_effects_ability(&fx, c, 4) && strstr(fx.error, "200") != NULL);
}

/* 6346:29fe: the selected character's caster level by the spell's class. */
static void test_caster_level(void)
{
    reset();
    cok_character *c = member();
    uint8_t *r = c->record;
    uint8_t level = 0;
    CHECK(!cok_effects_caster_level(&fx, 1, &level) && strstr(fx.error, "6346:29fe") != NULL);
    vm.character = r;
    /* No cleric or mage level, a knight below 9 and a ranger below 8: 6. */
    r[0x100] = 8;
    r[0xfd] = 7;
    CHECK(cok_effects_caster_level(&fx, 1, &level) && level == 6);
    /* Cleric spells: the cleric level or the knight level - 8. */
    r[0xf9] = 3;
    r[0x100] = 12;
    CHECK(cok_effects_caster_level(&fx, 1, &level) && level == 4);
    CHECK(cok_effects_caster_level(&fx, 0x65, &level) && level == 4); /* class 2 */
    /* Druid spells: the ranger level - 7, at least 0. */
    CHECK(cok_effects_caster_level(&fx, 0x4d, &level) && level == 0);
    r[0xfd] = 9;
    CHECK(cok_effects_caster_level(&fx, 0x4d, &level) && level == 2);
    /* Magic-user spells: the mage level, one less under moon phase 0 of
     * its order, one more at 2 above level 5, or the ranger level - 8. */
    r[0xfe] = 6;
    r[0x5e] = 2;
    vm.mem4b00[0x1fa] = 0;
    CHECK(cok_effects_caster_level(&fx, 0x0f, &level) && level == 5);
    vm.mem4b00[0x1fa] = 2;
    CHECK(cok_effects_caster_level(&fx, 0x0f, &level) && level == 7);
    r[0xfe] = 5;
    CHECK(cok_effects_caster_level(&fx, 0x0f, &level) && level == 5);
    vm.mem4b00[0x1fa] = 1;
    r[0xfe] = 0;
    r[0xfd] = 10;
    CHECK(cok_effects_caster_level(&fx, 0x0f, &level) && level == 2);
    /* Items' powers (class 4): 12; any other spell of an item: 6. */
    CHECK(cok_effects_caster_level(&fx, 0x39, &level) && level == 12);
    fx.rolls.item = 1;
    CHECK(cok_effects_caster_level(&fx, 0x39, &level) && level == 12);
    CHECK(cok_effects_caster_level(&fx, 1, &level) && level == 6);
    fx.rolls.item = 0;
    /* A human's former cleric level counts while it may use it. */
    r[0x5a] = 6;
    r[0xf9] = 0;
    r[0x101] = 7;
    r[0xd7] = 3;
    r[0xfb] = 4;
    r[0x100] = 0;
    CHECK(cok_effects_caster_level(&fx, 1, &level) && level == 7);
    vm.character = NULL;
}

/* Champions' saving throw reads a mage's moon at 0x4bf8 + its order (the
 * byte sum wraps, 60f4:113a), not the moon's phase at 0x4cf8 + order. */
static void test_save_moon(void)
{
    reset();
    const cok_character_layout *L = cok_rules_champions.character;
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    cok_field_set8_at(L, c->record, COK_FIELD_SAVING_THROW, 0, 2);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 5, 3);
    cok_field_set8(L, c->record, COK_FIELD_MAGIC_ORDER, 1);
    cok_ecl_set_var_at(&vm, COK_VAR_AREA, 0xf9, 0);
    cok_ecl_set_var_at(&vm, COK_VAR_ORDER_MOON, 1, 2);
    uint32_t seed = 1000, copy;
    uint8_t d20;
    do {
        copy = ++seed;
        d20 = cok_dice(&copy, 1, 20);
    } while (d20 == 1 || d20 == 20);
    vm.seed = seed;
    bool made;
    CHECK(cok_effects_save(&fx, c, 0, 0, &made) && fx.rolls.save_roll == d20 - 1);
    cok_character_free(c);
    free(c);
    reset();
}

/* Another game's effects section: Death Knights' effect 2 (dkk 504d:0124)
 * does nothing outside a battle, 0x7a is past its table, 5 runs Champions' (none),
 * its caster level (65cd:2c33) Champions' but for the knights' and rangers'
 * levels and Fireball's 15; its saving throw (638c:10f8) is
 * Champions' but that a holder of effect 0x39 rolls 1 and a mage's moon
 * is var 0x4cf8 + its order of magic. */
static void test_other_game(void)
{
    reset();
    cok_effects_free(&fx);
    vm.rules = &cok_rules_death_knights;
    cok_effects_init(&fx, &cok_rules_death_knights, &vm, &party, &types);
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    CHECK(cok_effects_run(&fx, c, 2, NULL));
    CHECK(!cok_effects_run(&fx, c, 0x7a, NULL) && strstr(fx.error, "past") != NULL);
    CHECK(cok_effects_run(&fx, c, 5, NULL));
    vm.character = c->record;
    uint8_t level;
    const cok_character_layout *L = cok_rules_death_knights.character;
    /* Its caster level (65cd:2c33): 6 with no levels; a knight's cleric
     * spells (Bless, 1) at its knight level whole (Champions' less 8); a
     * mage's Fireball (0x2f) at 15 for one holding 0x4e. */
    CHECK(cok_effects_caster_level(&fx, 1, &level) && level == 6);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 7, 12);
    CHECK(cok_effects_caster_level(&fx, 1, &level) && level == 12);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 7, 0);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 5, 5);
    CHECK(cok_effects_caster_level(&fx, 0x2f, &level) && level == 5);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 4, 9);
    CHECK(cok_effects_caster_level(&fx, 0x2f, &level) && level == 9);
    CHECK(cok_party_append(&party, c) && cok_character_add_effect(c, 0x4e, 0, 0, false) != NULL);
    CHECK(cok_effects_caster_level(&fx, 0x2f, &level) && level == 15);
    party.count = 0;
    cok_character_free(c);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 4, 0);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 5, 0);
    bool made;
    cok_field_set8_at(L, c->record, COK_FIELD_SAVING_THROW, 0, 2);
    for (unsigned k = 0; k < 40; ++k) {
        vm.seed = 1000 + k;
        uint32_t copy = vm.seed;
        uint8_t d20 = cok_dice(&copy, 1, 20);
        CHECK(cok_effects_save(&fx, c, 0, 0, &made) && made == (d20 != 1) &&
              fx.rolls.save_roll == d20);
    }
    /* A mage (+0x4a) of order 1 (+0x24) under moon 0 (var 0x4cf9) saves 1
     * worse; holding 0x39 it rolls 1 and fails. */
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 5, 3);
    cok_field_set8(L, c->record, COK_FIELD_MAGIC_ORDER, 1);
    cok_ecl_set_var_at(&vm, COK_VAR_ORDER_MOON, 1, 0);
    uint32_t seed = 1000, copy;
    uint8_t d20;
    do {
        copy = ++seed;
        d20 = cok_dice(&copy, 1, 20);
    } while (d20 == 1 || d20 == 20);
    vm.seed = seed;
    CHECK(cok_effects_save(&fx, c, 0, 0, &made) && fx.rolls.save_roll == d20 - 1);
    CHECK(cok_character_add_effect(c, 0x39, 0, 0, false) != NULL);
    vm.seed = seed;
    CHECK(cok_effects_save(&fx, c, 0, 0, &made) && !made && fx.rolls.save_roll == 1);
    vm.character = NULL;
    cok_character_free(c);
    free(c);
    reset();
}

/* Death Knights' effect 0x27 (dkk 504d:0d88): haste, and the first time
 * the character ages a year (+0x26) and the battle asks for the aging after
 * it (DS:c463); the movement (DS:be6f) doubles too; removed, it does
 * nothing. Champions' haste asks for none. */
static void test_haste_aging(void)
{
    reset();
    cok_effects_free(&fx);
    vm.rules = &cok_rules_death_knights;
    cok_effects_init(&fx, &cok_rules_death_knights, &vm, &party, &types);
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    cok_effect *haste = add(c, 0x27, 0, 0x0f, false);
    c->record[0x26] = 0xff;
    c->record[0x27] = 0;
    fx.say = said;
    said_text[0] = '\0';
    fx.rolls.rate = 6;
    fx.rolls.movement = 5;
    CHECK(cok_effects_dispatch(&fx, c, 0x12) && fx.rolls.rate == 12 && fx.rolls.movement == 10 &&
          haste->value == 0x1f && fx.aging);
    CHECK(c->record[0x26] == 0 && c->record[0x27] == 1 && strcmp(said_text, "ages;") == 0);
    fx.aging = false;
    CHECK(cok_effects_dispatch(&fx, c, 0x12) && fx.rolls.rate == 24 && fx.rolls.movement == 20 &&
          !fx.aging && c->record[0x26] == 0);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x27) && fx.rolls.rate == 24 && c->effects == NULL);
    fx.say = NULL;
    cok_character_free(c);
    free(c);
    reset();
    c = member();
    haste = add(c, 0x27, 0, 0x0f, false);
    fx.say = said;
    CHECK(cok_effects_dispatch(&fx, c, 0x12) && haste->value == 0x1f && !fx.aging);
    fx.say = NULL;
    reset();
}

/* Hooks for the Death Knights handlers' test: what was killed, drained and
 * breathed. */
static char hooked[256];

static bool dkk_kill(cok_effects *effects, cok_character *c, uint8_t status, const char *text,
                      void *context)
{
    (void)effects, (void)context;
    snprintf(hooked + strlen(hooked), sizeof hooked - strlen(hooked), "kill %u %s;", status, text);
    c->record[0xc7] = status;
    return true;
}

static bool hook_drain(cok_effects *effects, cok_character *c, uint8_t levels, void *context)
{
    (void)effects, (void)context;
    snprintf(hooked + strlen(hooked), sizeof hooked - strlen(hooked), "drain %s %u;",
             c->record[0] == 1 ? "a" : "b", levels);
    return true;
}

static bool hook_breathe(cok_effects *effects, cok_effect *effect, cok_character *c,
                         void *context)
{
    (void)effects, (void)c, (void)context;
    snprintf(hooked + strlen(hooked), sizeof hooked - strlen(hooked), "breathe %02x;",
             effect->id);
    return true;
}

static bool dkk_damage(cok_effects *effects, cok_character *c, uint8_t amount, uint8_t save_kind,
                        bool saved, void *context)
{
    (void)effects, (void)c, (void)context;
    snprintf(hooked + strlen(hooked), sizeof hooked - strlen(hooked), "damage %u %u %d;", amount,
             save_kind, saved);
    return true;
}

/* Death Knights' own handlers (dkk 504d, 5dc5; the effects part): each
 * kind with its entry's constant, the battle-only entries, and the hooks
 * the drain and the monsters' attacks go through. */
static void test_dkk_handlers(void)
{
    reset();
    cok_effects_free(&fx);
    vm.rules = &cok_rules_death_knights;
    cok_effects_init(&fx, &cok_rules_death_knights, &vm, &party, &types);
    const cok_character_layout *L = cok_rules_death_knights.character;
    cok_character *c = calloc(1, sizeof *c), *t = calloc(1, sizeof *t);
    CHECK(c != NULL && t != NULL && cok_party_append(&party, c) && cok_party_append(&party, t));
    c->record[0] = 1;
    t->record[0] = 2;
    static cok_combat_record cr;
    memset(&cr, 0, sizeof cr);
    fx.say = said;
    fx.kill = dkk_kill;
    fx.drain = hook_drain;
    fx.breathe = hook_breathe;
    fx.damage = dkk_damage;
    /* The armour: 0x0d 2 worse, 0x39 4 worse, 0x3c 4 better, front and
     * back. */
    cok_field_set8(L, c->record, COK_FIELD_AC, 50);
    cok_field_set8(L, c->record, COK_FIELD_AC_BEHIND, 40);
    CHECK(cok_effects_run(&fx, c, 0x0d, NULL) && cok_field_u8(L, c->record, COK_FIELD_AC) == 48 &&
          cok_field_u8(L, c->record, COK_FIELD_AC_BEHIND) == 38);
    CHECK(cok_effects_run(&fx, c, 0x39, NULL) && cok_field_u8(L, c->record, COK_FIELD_AC) == 44);
    CHECK(cok_effects_run(&fx, c, 0x3c, NULL) && cok_field_u8(L, c->record, COK_FIELD_AC) == 48 &&
          cok_field_u8(L, c->record, COK_FIELD_AC_BEHIND) == 38);
    /* The damage types: electricity (4) halved by 0x53, none by 0x41; cold
     * (2) doubled by 0x4b; fire (1) by none of them. */
    fx.rolls.damage_type = 4;
    fx.rolls.amount = 10;
    fx.rolls.pending = 0x21;
    CHECK(cok_effects_run(&fx, c, 0x53, NULL) && fx.rolls.amount == 5);
    CHECK(cok_effects_run(&fx, c, 0x4b, NULL) && fx.rolls.amount == 5);
    CHECK(cok_effects_run(&fx, c, 0x41, NULL) && fx.rolls.amount == 0 && fx.rolls.pending == 0x21);
    fx.rolls.damage_type = 2;
    fx.rolls.amount = 10;
    CHECK(cok_effects_run(&fx, c, 0x4b, NULL) && fx.rolls.amount == 20);
    CHECK(cok_effects_run(&fx, c, 0x53, NULL) && fx.rolls.amount == 10);
    fx.rolls.damage_type = 1;
    CHECK(cok_effects_run(&fx, c, 0x53, NULL) && cok_effects_run(&fx, c, 0x41, NULL) &&
          cok_effects_run(&fx, c, 0x4b, NULL) && fx.rolls.amount == 10);
    /* Slow, with flag 0: the rate and the movement halved; removed,
     * nothing. */
    fx.rolls.rate = 8;
    fx.rolls.movement = 6;
    CHECK(cok_effects_run(&fx, c, 0x2a, NULL) && fx.rolls.rate == 4 && fx.rolls.movement == 3);
    add(c, 0x2a, 5, 0, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2a) && fx.rolls.rate == 4 && c->effects == NULL);
    /* Regeneration: 3 hit points up to the most. */
    cok_field_set8(L, c->record, COK_FIELD_MAX_HIT_POINTS, 12);
    cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, 5);
    CHECK(cok_effects_run(&fx, c, 0x54, NULL) && cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 8);
    CHECK(cok_effects_run(&fx, c, 0x54, NULL) && cok_effects_run(&fx, c, 0x54, NULL) &&
          cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 12);
    /* The golems and the fire minion: magical fire heals 0x57 and 0x4c by
     * the damage, magical electricity 0x65 by the dice; electricity slows
     * 0x57 for 3 minutes; and nothing takes hold. */
    cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, 2);
    said_text[0] = '\0';
    fx.rolls.damage_type = 9;
    fx.rolls.amount = 4;
    fx.rolls.pending = 0x21;
    CHECK(cok_effects_run(&fx, c, 0x57, NULL) && cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 6 &&
          fx.rolls.amount == 0 && fx.rolls.pending == 0 && strcmp(said_text, "is healed;") == 0);
    fx.rolls.amount = 4;
    CHECK(cok_effects_run(&fx, c, 0x4c, NULL) && cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 10);
    fx.rolls.damage_type = 1;
    fx.rolls.amount = 4;
    CHECK(cok_effects_run(&fx, c, 0x4c, NULL) && fx.rolls.amount == 0 &&
          cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 10);
    fx.rolls.damage_type = 0x0c;
    fx.rolls.dice = 2;
    CHECK(cok_effects_run(&fx, c, 0x65, NULL) && cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 12);
    said_text[0] = '\0';
    fx.rolls.damage_type = 4;
    fx.rolls.amount = 7;
    CHECK(cok_effects_run(&fx, c, 0x57, NULL) && fx.rolls.amount == 0 &&
          strcmp(ids(c), "2a") == 0 && c->effects->duration == 3 &&
          strcmp(said_text, "is Slowed;") == 0);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x2a));
    /* Fire not magical neither heals the iron golem nor slows it, and takes
     * no hold; magical fire or cold slows the flesh golem for 2d6 minutes;
     * electricity not magical does nothing to it but cancel. */
    cok_field_set8(L, c->record, COK_FIELD_HIT_POINTS, 2);
    said_text[0] = '\0';
    fx.rolls.damage_type = 1;
    fx.rolls.amount = 4;
    fx.rolls.pending = 0x21;
    CHECK(cok_effects_run(&fx, c, 0x57, NULL) && fx.rolls.amount == 0 && fx.rolls.pending == 0 &&
          cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 2 && c->effects == NULL &&
          said_text[0] == '\0');
    for (uint8_t type = 9; type <= 10; ++type) {
        fx.rolls.damage_type = type;
        fx.rolls.amount = 4;
        vm.seed = 11;
        uint32_t seed = vm.seed;
        uint8_t minutes = cok_dice(&seed, 2, 6);
        said_text[0] = '\0';
        CHECK(cok_effects_run(&fx, c, 0x65, NULL) && fx.rolls.amount == 0 &&
              strcmp(ids(c), "2a") == 0 && c->effects->duration == minutes &&
              strcmp(said_text, "is Slowed;") == 0 &&
              cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 2);
        CHECK(cok_effects_remove(&fx, c, NULL, 0x2a));
    }
    fx.rolls.damage_type = 4;
    fx.rolls.amount = 4;
    CHECK(cok_effects_run(&fx, c, 0x65, NULL) && fx.rolls.amount == 0 && c->effects == NULL &&
          cok_field_u8(L, c->record, COK_FIELD_HIT_POINTS) == 2);
    /* The globe 0x3b keeps out spells below level 5 (DS:6a81), 0x3f below
     * 4: the first spell of level 4. */
    uint8_t spell = 1, level = 0;
    for (; spell < 0x73; ++spell) {
        CHECK(cok_data_byte(cok_rules_death_knights.data,
                            (uint16_t)cok_data_offset2(cok_rules_death_knights.data,
                                                       COK_DATA_SPELLS, spell, 1),
                            &level));
        if (level == 4) break;
    }
    fx.rolls.spell = spell;
    fx.rolls.amount = 5;
    CHECK(cok_effects_run(&fx, c, 0x3f, NULL) && fx.rolls.amount == 5);
    CHECK(cok_effects_run(&fx, c, 0x3b, NULL) && fx.rolls.amount == 0);
    fx.rolls.spell = 0;
    /* The tier when 0x6e ends: the paladin's level (class 3) / 5 + 1. */
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 3, 11);
    add(c, 0x6e, 5, 0, true);
    CHECK(cok_effects_remove(&fx, c, NULL, 0x6e) &&
          cok_field_u8(L, c->record, COK_FIELD_KNIGHT_TIER) == 3);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 3, 0xff);
    add(c, 0x6e, 5, 0, true);
    CHECK(!cok_effects_remove(&fx, c, NULL, 0x6e) && strstr(fx.error, "runtime error 200") != NULL);
    cok_field_set8_at(L, c->record, COK_FIELD_CLASS_LEVEL, 3, 0);
    cok_character_free(c);
    c->effects = NULL;
    /* 0x20: one whose creature flags hold bit 6 cannot be targeted, unless
     * it has 0x18 itself. */
    fx.rolls.untargetable = 0;
    fx.rolls.attack_roll = 10;
    CHECK(cok_effects_run(&fx, c, 0x20, NULL) && fx.rolls.untargetable == 0);
    cok_field_set8_at(L, c->record, COK_FIELD_CREATURE_FLAGS, 0, 0x40);
    CHECK(cok_effects_run(&fx, c, 0x20, NULL) && fx.rolls.untargetable == 1 &&
          fx.rolls.attack_roll == 6);
    add(c, 0x18, 0, 0, false);
    fx.rolls.untargetable = 0;
    CHECK(cok_effects_run(&fx, c, 0x20, NULL) && fx.rolls.untargetable == 0);
    cok_character_free(c);
    c->effects = NULL;
    /* Slow Poison's 0x16: a poisoned one collapses (status 4) keeping its
     * 0x37; its 0x0f goes. */
    hooked[0] = '\0';
    add(c, 0x37, 0, 0xff, false);
    add(c, 0x0f, 10, 0, true);
    CHECK(cok_effects_run(&fx, c, 0x16, NULL) &&
          strcmp(hooked, "kill 4 collapses from poison;") == 0 && strcmp(ids(c), "37") == 0 &&
          fx.rolls.curing == 0);
    cok_character_free(c);
    c->effects = NULL;
    /* 0x6b applied outside a battle does what its removal does: the side
     * its value, a player character made an NPC given back. */
    vm.mode = 4;
    cok_effect *turned = add(c, 0x6b, 0, 1, true);
    cok_field_set8(L, c->record, COK_FIELD_NPC, 0xb3);
    CHECK(cok_effects_run(&fx, c, 0x6b, turned) && cok_field_u8(L, c->record, COK_FIELD_HOSTILE) == 1 &&
          cok_field_u8(L, c->record, COK_FIELD_NPC) == 0);
    cok_field_set8(L, c->record, COK_FIELD_HOSTILE, 0);
    cok_character_free(c);
    c->effects = NULL;
    /* The battle-only entries (DS:8c4e 5): blink (0x25) outside a battle
     * does nothing, even with no combat record; in one it reads it. */
    vm.mode = 4;
    fx.rolls.untargetable = 0;
    CHECK(cok_effects_run(&fx, c, 0x25, NULL) && fx.rolls.untargetable == 0);
    vm.mode = 5;
    CHECK(!cok_effects_run(&fx, c, 0x25, NULL) && strstr(fx.error, "combat record") != NULL);
    c->combat = &cr;
    CHECK(cok_effects_run(&fx, c, 0x25, NULL) && fx.rolls.untargetable == 1 &&
          fx.rolls.attack_roll == 0xff);
    /* The drains: the target of c's attack loses 1 (0x43) or 2 (0x44);
     * none, nothing. */
    hooked[0] = '\0';
    CHECK(cok_effects_run(&fx, c, 0x43, NULL) && hooked[0] == '\0');
    cr.target = t->record;
    CHECK(cok_effects_run(&fx, c, 0x43, NULL) && cok_effects_run(&fx, c, 0x44, NULL) &&
          strcmp(hooked, "drain b 1;drain b 2;") == 0);
    /* The fire touch: 2d6 of type 0 to the target, its save of type 4. */
    hooked[0] = '\0';
    vm.seed = 7;
    uint32_t copy = vm.seed;
    unsigned d = cok_dice(&copy, 2, 6);
    CHECK(cok_effects_run(&fx, c, 0x4a, NULL) && fx.rolls.damage_type == 0 && fx.rolls.dice == 2);
    char expect[40];
    snprintf(expect, sizeof expect, "damage %u 2 ", d);
    CHECK(strncmp(hooked, expect, strlen(expect)) == 0);
    /* 0x75 against undead: doubled for the flagged, else disrupted. */
    hooked[0] = '\0';
    fx.rolls.amount = 6;
    cok_field_set8(L, t->record, COK_FIELD_UNDEAD, 1);
    CHECK(cok_effects_run(&fx, c, 0x75, NULL) && strcmp(hooked, "kill 8 is disrupted;") == 0);
    cok_field_set8_at(L, t->record, COK_FIELD_CREATURE_FLAGS, 0, 2);
    CHECK(cok_effects_run(&fx, c, 0x75, NULL) && fx.rolls.amount == 12);
    /* The monsters' attacks go to the breathe hook in a battle only. */
    hooked[0] = '\0';
    cok_effect *breath = add(c, 0x68, 0, 3, false);
    fx.in_battle = true;
    CHECK(cok_effects_dispatch(&fx, c, 0x0e) && strcmp(hooked, "breathe 68;") == 0);
    fx.in_battle = false;
    CHECK(!cok_effects_run(&fx, c, 0x68, breath) && strstr(fx.error, "outside combat") != NULL);
    c->combat = NULL;
    fx.say = NULL;
    fx.kill = NULL;
    fx.drain = NULL;
    fx.breathe = NULL;
    fx.damage = NULL;
    party.count = 0;
    cok_character_free(c);
    cok_character_free(t);
    free(c);
    free(t);
    reset();
}

/* Dark Queen's stat recompute (148f:1dfc, cok_effects_ability with the descriptor's routine) and
 * the heal (148f:25f7): strength from the base, the items' 18/xx and the effect 0x26's exceptional
 * strength for a fighter; intelligence and wisdom stored, 3 under 0x44 (and back on its removal);
 * charisma from Friends (0x0e); constitution's hit points by class, and the effect 0x3e at 20 and
 * up (its removal stops at its handler, cited); the heal's guard 0xd7 and the status. */
static void test_dark_queen_stats(void)
{
    const cok_rules *R = &cok_rules_dark_queen;
    const cok_character_layout *L = R->character;
    cok_ecl dvm;
    cok_item_types item_types = {0};
    cok_party dq_party = {0};
    cok_effects dfx;
    memset(&dvm, 0, sizeof dvm);
    dvm.rules = R;
    dvm.mode = 5;
    cok_effects_init(&dfx, R, &dvm, &dq_party, &item_types);
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    dq_party.members[0] = c;
    dq_party.count = 1;
    uint8_t *r = c->record;
    /* Strength: base 15, effect 0x26 of 105 (5 more, 20): not a fighter, so 18 with no
     * exceptional strength; a fighter (class 1 at a level) gets (20 - 18) * 10 = 20. */
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 0, 15);
    cok_character_add_effect(c, 0x26, 0, 105, false);
    CHECK(cok_effects_ability(&dfx, c, 0) && r[0x79] == 18 && r[0x84] == 0);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 1, 3);
    r[0x84] = 0;
    CHECK(cok_effects_ability(&dfx, c, 0) && r[0x79] == 18 && r[0x84] == 20);
    /* The stored exceptional strength is added to again at each recompute (1f4b reads +0x84):
     * 2 * 10 + 20. */
    CHECK(cok_effects_ability(&dfx, c, 0) && r[0x79] == 18 && r[0x84] == 40);
    /* 0x71 merges by the same helpers: 18/00 on a record with nothing else, and its removal
     * recomputes the strength. */
    CHECK(cok_effects_remove(&dfx, c, NULL, 0x26) && r[0x79] == 15 && r[0x84] == 0);
    cok_effect *gone = cok_character_add_effect(c, 0x71, 0, 118, false);
    CHECK(gone != NULL && cok_effects_ability(&dfx, c, 0) && r[0x79] == 18 && r[0x84] == 0);
    /* 017d recomputes for 0x0e, 0x0c, 0x26 and 0x44 only, so 0x71's removal leaves 18 until the
     * next recompute. */
    CHECK(cok_effects_remove(&dfx, c, gone, 0x71) && r[0x79] == 18);
    CHECK(cok_effects_ability(&dfx, c, 0) && r[0x79] == 15);
    /* Intelligence and wisdom are stored; 0x44 makes both 3, and its removal recomputes them. */
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 1, 12);
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 2, 9);
    CHECK(cok_effects_ability(&dfx, c, 1) && r[0x7b] == 12);
    CHECK(cok_effects_ability(&dfx, c, 2) && r[0x7d] == 9);
    cok_character_add_effect(c, 0x44, 0, 0, false);
    CHECK(cok_effects_ability(&dfx, c, 1) && r[0x7b] == 3 && cok_effects_ability(&dfx, c, 2) &&
          r[0x7d] == 3);
    CHECK(cok_effects_remove(&dfx, c, NULL, 0x44) && r[0x7b] == 12 && r[0x7d] == 9);
    /* Charisma: base 8 and Friends (0x0e) of 2 stored at +0x83; its removal recomputes it. */
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 5, 8);
    cok_character_add_effect(c, 0x0e, 0, 2, false);
    CHECK(cok_effects_ability(&dfx, c, 5) && r[0x83] == 10);
    CHECK(cok_effects_remove(&dfx, c, NULL, 0x0e) && r[0x83] == 8);
    /* Constitution 16 and a class 0 level of 1: 2 hit points (a non-fighter's 2 a level above
     * 14), and the maximum with them; no effect 0x3e below 20. */
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 16);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 1, 0);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 0, 1);
    cok_field_set8(L, r, COK_FIELD_BASE_HIT_POINTS, 4);
    cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, 4);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 5);
    CHECK(cok_effects_ability(&dfx, c, 4) && r[0x89] == 6 && r[0x198] == 5 + 2 && r[0x81] == 16);
    CHECK(cok_character_find_effect(c, 0x3e) == NULL);
    /* Constitution 20 adds 0x3e (60 minutes, value 0xff, flag 1); dropping to 19 runs its handler (78e4:0df6, the mending,
     * queen_effect.c). This harness has no game, so no hook: the stop names the own routine, and the effect is still there.
     * The ported mending (the re-add, the heal) is checked in test_queen_fight.c (test_timers_mending). */
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 20);
    CHECK(cok_effects_ability(&dfx, c, 4) && cok_character_find_effect(c, 0x3e) != NULL);
    cok_effect *endurance = cok_character_find_effect(c, 0x3e);
    CHECK(endurance->duration == 60 && endurance->value == 0xff && endurance->on_remove);
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 19);
    CHECK(!cok_effects_ability(&dfx, c, 4) && strstr(dfx.error, "0df6") != NULL && strstr(dfx.error, "no hook") != NULL);
    CHECK(cok_character_find_effect(c, 0x3e) != NULL);
    /* Without its flag the node goes with no handler (the cited stop is not in its way). */
    cok_character_find_effect(c, 0x3e)->on_remove = false;
    /* A fighter (class 1 at 2 levels, one more: 3) at 16 gets 2 a level: 6 hit points on 4. */
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 16);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 0, 0);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 1, 2);
    cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, 4);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 0);
    CHECK(cok_effects_ability(&dfx, c, 4) && r[0x89] == 10 && r[0x198] == 6);
    /* No class level at all: the divide error, cited. */
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 1, 0);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 0, 0);
    CHECK(!cok_effects_ability(&dfx, c, 4) && strstr(dfx.error, "divide") != NULL);
    /* Heal (25f7): a status 0 member below the maximum, healed without the flag unless 0xd7;
     * with the flag only below the maximum. */
    cok_field_set8(L, r, COK_FIELD_STATUS, 0);
    cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, 10);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 4);
    bool healed = false;
    CHECK(cok_effects_heal(&dfx, c, 3, false, &healed) && healed &&
          cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == 7);
    cok_character_add_effect(c, 0xd7, 0, 0, false);
    CHECK(cok_effects_heal(&dfx, c, 3, false, &healed) && !healed &&
          cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == 7);
    CHECK(cok_effects_heal(&dfx, c, 3, true, &healed) && healed &&
          cok_field_u8(L, r, COK_FIELD_HIT_POINTS) == 10);
    CHECK(cok_effects_heal(&dfx, c, 3, true, &healed) && !healed);
    /* Status 4 out of combat is healed to status 0, active. */
    cok_field_set8(L, r, COK_FIELD_STATUS, 4);
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 0);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 0);
    dvm.mode = 0;
    CHECK(cok_effects_heal(&dfx, c, 1, true, &healed) && healed &&
          cok_field_u8(L, r, COK_FIELD_STATUS) == 0 && cok_field_u8(L, r, COK_FIELD_ACTIVE) == 1);
    dvm.mode = 5;
    cok_character_free(c);
    free(c);
    cok_effects_free(&dfx);
}

/* A one-member party for the Dark Queen's stat tests: the member is freed by dq_member_free. */
static cok_character *dq_member(cok_party *dq)
{
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    dq->members[0] = c;
    dq->count = 1;
    return c;
}

static void dq_member_free(cok_party *dq, cok_character *c)
{
    dq->count = 0;
    dq->members[0] = NULL;
    cok_character_free(c);
    free(c);
}

/* A readied (or not) item of Dark Queen's layout: power (+0x38, 0x80 and up) and kind (+0x37). */
static void dq_item(cok_character *c, const cok_rules *R, uint8_t power, uint8_t kind, uint8_t readied)
{
    uint8_t (*items)[COK_ITEM_SIZE] = realloc(c->items, (c->item_count + 1) * COK_ITEM_SIZE);
    CHECK(items != NULL);
    c->items = items;
    uint8_t *item = c->items[c->item_count++];
    memset(item, 0, COK_ITEM_SIZE);
    item[R->item_record.readied] = readied;
    item[0x38] = power;
    item[0x37] = kind;
}

/* 148f:1dfc with strength (stat 0): the readied items' 18/xx (1e37-1ea2: a power above 0x80
 * counts, an unreadied item or a power of exactly 0x80 does not) and Enlarge (0x0c, merged by
 * the same helpers as the effects). The base strength is 15. */
static void test_dark_queen_strength_items(void)
{
    const cok_rules *R = &cok_rules_dark_queen;
    const cok_character_layout *L = R->character;
    cok_ecl dvm;
    cok_item_types item_types = {0};
    cok_party dq_party = {0};
    cok_effects dfx;
    memset(&dvm, 0, sizeof dvm);
    dvm.rules = R;
    dvm.mode = 5;
    cok_effects_init(&dfx, R, &dvm, &dq_party, &item_types);

    /* Power 3 is 18/100; power 5 is 18 + its kind (20 for kind 2) and 18/100 for kind 0; a
     * power of exactly 0x80 and an unreadied item count for nothing. */
    static const struct { uint8_t power, kind, readied, strength, exceptional; } cases[] = {
        {0x83, 0, 1, 18, 100},
        {0x85, 2, 1, 20, 0},
        {0x85, 0, 1, 18, 100},
        {0x80, 0, 1, 15, 0},
        {0x83, 0, 0, 15, 0},
    };
    cok_character *c = dq_member(&dq_party);
    uint8_t *r = c->record;
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        c->item_count = 0;
        cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 0, 15);
        dq_item(c, R, cases[i].power, cases[i].kind, cases[i].readied);
        CHECK(cok_effects_ability(&dfx, c, 0) && r[0x79] == cases[i].strength &&
              r[0x84] == cases[i].exceptional);
    }
    dq_member_free(&dq_party, c);

    /* Enlarge (0x0c): value 0x40 is 18 with exceptional 63 (cok_effect_strength), 120 is 20. */
    c = dq_member(&dq_party);
    r = c->record;
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 0, 15);
    add(c, 0x0c, 0, 0x40, false);
    CHECK(cok_effects_ability(&dfx, c, 0) && r[0x79] == 18 && r[0x84] == 63);
    dq_member_free(&dq_party, c);
    c = dq_member(&dq_party);
    r = c->record;
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 0, 15);
    add(c, 0x0c, 0, 120, false);
    CHECK(cok_effects_ability(&dfx, c, 0) && r[0x79] == 20 && r[0x84] == 0);
    dq_member_free(&dq_party, c);
    cok_effects_free(&dfx);
}

/* 148f:1dfc with constitution (stat 4, 203f-21ae): the former levels (+0xac) count, the current
 * levels count above the change level (+0x92) and are capped at the top (DS:640a, 20a5-20b2),
 * and a maximum that drops takes the hit points down by the drop, or to 0. */
static void test_dark_queen_constitution(void)
{
    const cok_rules *R = &cok_rules_dark_queen;
    const cok_character_layout *L = R->character;
    cok_ecl dvm;
    cok_item_types item_types = {0};
    cok_party dq_party = {0};
    cok_effects dfx;
    memset(&dvm, 0, sizeof dvm);
    dvm.rules = R;
    dvm.mode = 5;
    cok_effects_init(&dfx, R, &dvm, &dq_party, &item_types);

    /* Former levels: class 0's former 3 is 6 hit points at 16 (2 a level), class 1's current 2
     * is 3 levels (a fighter) at 2 = 6: 12 on the one class. */
    cok_character *c = dq_member(&dq_party);
    uint8_t *r = c->record;
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 16);
    cok_field_set8_at(L, r, COK_FIELD_FORMER_LEVEL, 0, 3);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 1, 2);
    CHECK(cok_effects_ability(&dfx, c, 4) && r[0x89] == 12 && r[0x198] == 12 && r[0x81] == 16);
    dq_member_free(&dq_party, c);

    /* Change level: class 1's current 2 less 1 is 1 level, 3 levels at 16 (2 a level): 4. */
    c = dq_member(&dq_party);
    r = c->record;
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 16);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 1, 2);
    cok_field_set8(L, r, COK_FIELD_CHANGE_LEVEL, 1);
    CHECK(cok_effects_ability(&dfx, c, 4) && r[0x89] == 4 && r[0x198] == 4);
    dq_member_free(&dq_party, c);

    /* Top cap: class 0 at 12 counts its top, 10, and less the change level 5 is 5 levels: 10
     * (uncapped, 7 levels would be 14). */
    c = dq_member(&dq_party);
    r = c->record;
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 16);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 0, 12);
    cok_field_set8(L, r, COK_FIELD_CHANGE_LEVEL, 5);
    CHECK(cok_effects_ability(&dfx, c, 4) && r[0x89] == 10);
    dq_member_free(&dq_party, c);

    /* Drop: 6 hit points at 16, then 3 at 15 (1 a level: 3 levels), so the hit points fall by
     * 3 (6 to 3); at 14 the maximum is 0 and the hit points, 2, fall to 0 (not below). */
    c = dq_member(&dq_party);
    r = c->record;
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 16);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 1, 2);
    CHECK(cok_effects_ability(&dfx, c, 4) && r[0x89] == 6 && r[0x198] == 6);
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 15);
    CHECK(cok_effects_ability(&dfx, c, 4) && r[0x89] == 3 && r[0x198] == 3);
    cok_field_set8(L, r, COK_FIELD_HIT_POINTS, 2);
    cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, 4, 14);
    CHECK(cok_effects_ability(&dfx, c, 4) && r[0x89] == 0 && r[0x198] == 0);
    dq_member_free(&dq_party, c);
    cok_effects_free(&dfx);
}

/* 02ed's caster level (effect.h's spell_level): a stub's level, or a failure with its error. */
static uint8_t resist_level_value;
static bool resist_level_fail;
static unsigned resist_level_calls;
static uint8_t resist_level_spell;

static bool resist_level_hook(cok_effects *e, uint8_t spell, uint8_t *level, void *context)
{
    (void)context;
    ++resist_level_calls;
    resist_level_spell = spell;
    if (resist_level_fail) {
        snprintf(e->error, sizeof e->error, "stub caster level stop");
        e->failed = true;
        return false;
    }
    *level = resist_level_value;
    return true;
}

/* A seed whose d100 (the one roll of 02ed's, by cok_dice) is want. */
static uint32_t seed_d100(uint8_t want)
{
    for (uint32_t s = 1;; ++s) {
        uint32_t t = s;
        if (cok_dice(&t, 1, 100) == want) return s;
    }
}

/* The seed after one d100 from seed. */
static uint32_t seed_after(uint32_t seed)
{
    cok_dice(&seed, 1, 100);
    return seed;
}

/* Run event 6 for c with its magic resistance, the pending effect, the damage type and the
 * seed; the damage word and byte are 7 before. */
static bool resist_run(cok_effects *e, cok_character *c, uint8_t resistance, uint8_t pending,
                       uint8_t damage_type, uint32_t seed)
{
    c->record[0xcc] = resistance;
    e->rolls.pending = pending;
    e->rolls.damage_type = damage_type;
    e->rolls.amount = 7;
    e->rolls.amount16 = 7;
    e->vm->seed = seed;
    return cok_effects_dispatch(e, c, 6);
}

/* 02ed (dqk 148f:02ed, part 36e): a holder's magic resistance (+0xcc) rolls one d100 against
 * MR + 5 * (11 - level), a signed word, whenever an effect is pending or the damage is magic, with
 * no test of the amount. At or below the chance resists: the damage word and byte 0, and the
 * pending effect cleared unless 0x5b or 0x52. The level is the hook's, uncapped. */
static void test_dark_queen_resist(void)
{
    cok_ecl dvm;
    cok_item_types item_types = {0};
    cok_party dq_party = {0};
    cok_effects dfx;
    memset(&dvm, 0, sizeof dvm);
    dvm.rules = &cok_rules_dark_queen;
    dvm.mode = 5;
    cok_effects_init(&dfx, &cok_rules_dark_queen, &dvm, &dq_party, &item_types);
    dfx.spell_level = resist_level_hook;
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    dq_party.members[0] = c;
    dq_party.count = 1;
    resist_level_value = 1;
    resist_level_fail = false;
    resist_level_calls = 0;

    /* MR 0: no roll, the seed unmoved, no level asked. */
    CHECK(resist_run(&dfx, c, 0, 0x33, 0, 1) && dvm.seed == 1 && resist_level_calls == 0);
    CHECK(dfx.rolls.pending == 0x33 && dfx.rolls.amount == 7 && dfx.rolls.amount16 == 7);
    /* MR 5 at level 1: the chance is 55. A roll of 55 (at the chance) resists: the damage 0 and
     * the pending effect cleared; 56 is above it and keeps both. One d100 each. */
    uint32_t s = seed_d100(55);
    CHECK(resist_run(&dfx, c, 5, 0x33, 0, s) && dvm.seed == seed_after(s) && resist_level_calls == 1);
    CHECK(dfx.rolls.amount == 0 && dfx.rolls.amount16 == 0 && dfx.rolls.pending == 0);
    s = seed_d100(56);
    CHECK(resist_run(&dfx, c, 5, 0x33, 0, s) && dvm.seed == seed_after(s) && resist_level_calls == 2);
    CHECK(dfx.rolls.amount == 7 && dfx.rolls.amount16 == 7 && dfx.rolls.pending == 0x33);
    /* The level asked is the spell's (DS:b2ea pushed to 177e:1900), and event 9 rolls as event 6 does. */
    dfx.rolls.spell = 0x2a;
    resist_level_spell = 0;
    s = seed_d100(55);
    c->record[0xcc] = 5;
    dfx.rolls.pending = 0x33;
    dfx.rolls.damage_type = 0;
    dfx.rolls.amount = 7;
    dfx.rolls.amount16 = 7;
    dvm.seed = s;
    CHECK(cok_effects_dispatch(&dfx, c, 9) && dvm.seed == seed_after(s) && resist_level_spell == 0x2a);
    CHECK(dfx.rolls.amount == 0 && dfx.rolls.amount16 == 0 && dfx.rolls.pending == 0);
    dfx.rolls.spell = 0;
    /* Magic damage with no effect pending rolls too (the damage is 0; the pending stays 0). */
    CHECK(resist_run(&dfx, c, 5, 0, 8, seed_d100(55)) && dfx.rolls.amount == 0 &&
          dfx.rolls.amount16 == 0 && dfx.rolls.pending == 0);
    CHECK(resist_run(&dfx, c, 5, 0, 8, seed_d100(56)) && dfx.rolls.amount == 7 &&
          dfx.rolls.amount16 == 7);
    /* No pending and no magic damage: no roll. */
    CHECK(resist_run(&dfx, c, 5, 0, 0, 1) && dvm.seed == 1 && dfx.rolls.amount == 7);
    /* The resisted effects 0x5b and 0x52 stay pending (the damage still 0). */
    CHECK(resist_run(&dfx, c, 5, 0x5b, 0, seed_d100(55)) && dfx.rolls.amount == 0 &&
          dfx.rolls.pending == 0x5b);
    CHECK(resist_run(&dfx, c, 5, 0x52, 0, seed_d100(55)) && dfx.rolls.amount == 0 &&
          dfx.rolls.pending == 0x52);
    /* MR 255 at level 1: the chance is 305, always (a byte would wrap it to 49, and a roll of 50 would
     * not resist). */
    CHECK(resist_run(&dfx, c, 255, 0x33, 0, seed_d100(50)) && dfx.rolls.amount == 0 &&
          dfx.rolls.pending == 0);
    CHECK(resist_run(&dfx, c, 255, 0x33, 0, seed_d100(100)) && dfx.rolls.amount == 0 &&
          dfx.rolls.pending == 0);
    /* Level 15 with MR 10: the chance is -10, never (unsigned, a roll of 1 would resist). */
    resist_level_value = 15;
    CHECK(resist_run(&dfx, c, 10, 0x33, 0, seed_d100(1)) && dfx.rolls.amount == 7 &&
          dfx.rolls.pending == 0x33);
    resist_level_value = 1;
    /* The hook fails: the stop passes through, with no roll drawn. */
    resist_level_fail = true;
    s = seed_d100(1);
    CHECK(!resist_run(&dfx, c, 5, 0x33, 0, s) && strstr(dfx.error, "stub caster level stop") != NULL &&
          dvm.seed == s && dfx.rolls.amount == 7);
    resist_level_fail = false;
    /* With no hook the effects' own caster level (6346:29fe) is read: no selected character stops. */
    dfx.spell_level = NULL;
    CHECK(!resist_run(&dfx, c, 5, 0x33, 0, 1) && strstr(dfx.error, "6346:29fe") != NULL);
    dfx.spell_level = resist_level_hook;
    cok_character_free(c);
    free(c);
    cok_effects_free(&dfx);
}

/* Dark Queen's effects section (dqk 148f): the event lists (148f:0512's cases, a0512.txt), 2a6d's
 * immunity after event 6, and 017d's removal with no handler (02ed's roll: test_dark_queen_resist). */
static void test_dark_queen(void)
{
    static const uint8_t ev2[] = {0x56, 0x65, 0x66, 0x79, 0x41, 0x73, 0x20, 0x58, 0xaa, 0xb0,
                                  0x84, 0x81, 0x8b, 0xb8, 0xce, 0xd0, 0xd3, 0xd4, 0xc7, 0};
    static const uint8_t ev4[] = {0x1d, 0x69, 0x78, 0x4b, 0x74, 0x95, 0x83, 0x93, 0xba, 0xc8,
                                  0xc9, 0xd6, 0};
    static const uint8_t shared[] = {0x15, 0x2d, 0x2e, 0x31, 0};
    const cok_rules_effects *E = &cok_rules_dark_queen.effects;
    CHECK(E->event_count == 0x19 && E->events[1] != NULL && E->events[0x16] == NULL);
    CHECK(E->events[2] != NULL && memcmp(E->events[2], ev2, sizeof ev2) == 0);
    CHECK(E->events[4] != NULL && memcmp(E->events[4], ev4, sizeof ev4) == 0);
    CHECK(E->events[0x18] != NULL && E->events[0x18][0] == 0x64 && E->events[0x18][1] == 0);
    CHECK(memcmp(E->shared, shared, sizeof shared) == 0 && E->shared_far_id == 0x31 &&
          E->shared_far == 6);
    CHECK(E->damage_flags_at == 0xc8 && E->acting_id == 0xd4 && E->pool_size == 400);

    cok_ecl dvm;
    cok_item_types item_types = {0};
    cok_party dq_party = {0};
    cok_effects dfx;
    memset(&dvm, 0, sizeof dvm);
    dvm.rules = &cok_rules_dark_queen;
    dvm.mode = 5;
    cok_effects_init(&dfx, &cok_rules_dark_queen, &dvm, &dq_party, &item_types);
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    dq_party.members[0] = c;
    dq_party.count = 1;
    /* 2a6d: the damage type 0x80 with the record's +0xc8 0x10 clears the damage and the effect. */
    c->record[0xc8] = 0x10;
    dfx.rolls.damage_type = 0x80;
    dfx.rolls.pending = 0x33;
    CHECK(cok_effects_dispatch(&dfx, c, 6) && dfx.rolls.amount == 0 && dfx.rolls.pending == 0);
    dfx.rolls.amount = 7;
    dfx.rolls.pending = 0x33;
    c->record[0xc8] = 0x08;
    CHECK(cok_effects_dispatch(&dfx, c, 6) && dfx.rolls.amount == 7 && dfx.rolls.pending == 0x33);
    /* 017d: Enlarge (0x0c) recomputes the strength (148f:1dfc, test_dark_queen_stats); a
     * removal with no flag of an id with no handler (0x03) ends. */
    cok_effect *enlarged = add(c, 0x0c, 0, 0, false);
    CHECK(cok_effects_remove(&dfx, c, enlarged, 0x0c) && cok_character_find_effect(c, 0x0c) == NULL);
    add(c, 0x03, 0, 0, false);
    CHECK(cok_effects_remove(&dfx, c, NULL, 0x03) && cok_character_find_effect(c, 0x03) == NULL);
    cok_character_free(c);
    free(c);

    /* 0x64 (78e4:14d1) at event 8: each record of the list on the other side (+0x66, a word) of
     * status 0 (+0x64, a word) below level 7 (+0x91) without 0x78 or 0x5c "is terrified" and gets
     * 0x78 (0 minutes, value 0, flag 1); 0xc3 (4949) gives its holder one 0xcb (255 minutes,
     * value 4, flag 0). */
    cok_character *m[6];
    for (unsigned i = 0; i < 6; ++i) {
        m[i] = calloc(1, sizeof *m[i]);
        CHECK(m[i] != NULL);
        dq_party.members[i] = m[i];
        m[i]->record[0x91] = 6;
    }
    dq_party.count = 6;
    m[0]->record[0x66] = 1;    /* the holder */
    m[1]->record[0x91] = 7;    /* level 7 */
    add(m[2], 0x5c, 0, 0, false);
    m[3]->record[0x65] = 1;    /* status 0x100 */
    m[4]->record[0x67] = 1;    /* side 0x100: another side */
    add(m[0], 0x64, 0, 0, false);
    said_text[0] = '\0';
    dfx.say = said;
    dfx.rolls.pending = 0;
    dfx.rolls.damage_type = 0;
    CHECK(cok_effects_dispatch(&dfx, m[0], 8));
    const cok_effect *t = cok_character_find_effect(m[4], 0x78);
    CHECK(t != NULL && t->duration == 0 && t->value == 0 && t->on_remove);
    t = cok_character_find_effect(m[5], 0x78);
    CHECK(t != NULL && t->duration == 0 && t->value == 0 && t->on_remove);
    for (unsigned i = 0; i < 4; ++i) CHECK(cok_character_find_effect(m[i], 0x78) == NULL);
    CHECK(strcmp(said_text, "is terrified;is terrified;") == 0);
    add(m[1], 0xc3, 0, 0, false);
    CHECK(cok_effects_dispatch(&dfx, m[1], 8) && cok_effects_dispatch(&dfx, m[1], 8));
    t = cok_character_find_effect(m[1], 0xcb);
    CHECK(t != NULL && t->duration == 0xff && t->value == 4 && !t->on_remove && t->next == NULL);
    dfx.say = NULL;
    for (unsigned i = 0; i < 6; ++i) {
        cok_character_free(m[i]);
        free(m[i]);
    }
    cok_effects_free(&dfx);
}

int main(void)
{
    char error[300];
    if (!cok_item_types_read("COKAssets/ITEMS", &types, error, sizeof error)) {
        fprintf(stderr, "%s\n", error);
        return 1;
    }
    test_list();
    test_save_moon();
    test_abilities();
    test_more_abilities();
    test_caster_level();
    test_hammer();
    test_weapons();
    test_dispatch();
    test_removal();
    test_timers();
    test_timer_handlers();
    test_rolls();
    test_saved();
    test_other_game();
    test_haste_aging();
    test_dkk_handlers();
    test_dark_queen();
    test_dark_queen_resist();
    test_dark_queen_stats();
    test_dark_queen_strength_items();
    test_dark_queen_constitution();
    reset();
    cok_party_free(&party);
    cok_effects_free(&fx);
    puts("effect tests passed");
    return 0;
}
