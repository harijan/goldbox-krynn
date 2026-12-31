#define _POSIX_C_SOURCE 200809L /* mkdtemp, rmdir */

#include "treasure.h"
#include "arena.h"

#include "camp.h"
#include "items.h"
#include "monster.h"
#include "train.h"
#include "test_temp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

/* Keys from a string; \x01 stands for the 0 that starts an extended key. */
typedef struct {
    const char *keys;
    size_t at, length;
    char log[16384];
} script;

static int scripted(void *context)
{
    script *s = context;
    if (s->at == s->length) return -1;
    char c = s->keys[s->at++];
    return c == 1 ? 0 : (unsigned char)c;
}

static void log_line(cok_adventure *game, const char *kind, const char *text, void *context)
{
    (void)game;
    script *s = context;
    size_t used = strlen(s->log);
    snprintf(s->log + used, sizeof s->log - used, "%s: %s;", kind, text);
}

static void unported(cok_adventure *game, void *context)
{
    script *s = context;
    size_t used = strlen(s->log);
    snprintf(s->log + used, sizeof s->log - used, "[%s];", cok_ecl_opcode_name(game->vm.rules, game->vm.opcode));
}

static void say(cok_effects *fx, cok_character *c, const char *text, bool wait, void *context)
{
    (void)fx;
    (void)c;
    (void)wait;
    log_line(NULL, "say", text, context);
}

static script s;
static cok_adventure game;

/* The missile the battle recovers (DS:60a2), as 1 + its index in the
 * pool, which combat setup clears (3cb2:1c58); 0 for none. */
static size_t battle_missile;

/* The text delay as the battle was set up. */
static bool delay_at_setup;
/* A member whose combat record may use items once the battle is set up
 * (+0x02, which the rounds set). */
static cok_character *may_use;

static void battlefield(cok_adventure *g, void *context)
{
    (void)context;
    g->pool.missile = battle_missile;
    delay_at_setup = g->text_delay;
    if (may_use != NULL && may_use->combat != NULL) may_use->combat->may_use = 1;
}

/* The keyboard's flushes (1614:045c). */
static unsigned flushes;

static void counted(cok_adventure *g, void *context)
{
    (void)g;
    (void)context;
    ++flushes;
}

/* The delays of the speed times 3 ms, a typed character's (1521:042e). */
static unsigned typed;

static void delayed(cok_adventure *g, unsigned ms, void *context)
{
    (void)context;
    if (ms == g->speed * 3u) ++typed;
}

/* The adventure's own say for effects, which prints (6346:1883). */
static void (*adventure_say)(cok_effects *, cok_character *, const char *, bool, void *);

static void open_game(void)
{
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .unported = unported,
                                 .battlefield = battlefield, .flush = counted,
                                 .delay = delayed, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_champions, "COKAssets", &keys, &hooks));
    adventure_say = game.effects.say;
    game.effects.say = say;
    game.effects.context = &s;
}

static void reset(const char *k)
{
    cok_party_free(&game.party);
    cok_pool_free(&game.pool);
    game.vm.character = game.vm.saved_character = NULL;
    game.vm.restore_character = false;
    game.combat_stub = COK_COMBAT_UNPORTED;
    memset(game.vm.mem4b00, 0, sizeof game.vm.mem4b00);
    memset(game.vm.mem7c00, 0, sizeof game.vm.mem7c00);
    game.vm.mode = 4;
    game.vm.mem4b00[0xe6] = 1;
    game.vm.file = 1;
    game.monsters = game.undead = 0;
    game.monsters_loaded = false;
    game.icon_slot = 8;
    game.quit = game.party_killed = false;
    game.experience = 0;
    game.experience_known = false;
    game.selected = 1;
    s.keys = k;
    s.at = 0;
    s.length = strlen(k);
    s.log[0] = '\0';
    game.input_ended = false;
    game.vm.abort = false;
    game.vm.status = COK_ECL_OK;
}

static cok_ecl_status run(const uint8_t *code, size_t length)
{
    memset(game.vm.code, 0, sizeof game.vm.code);
    memcpy(game.vm.code, code, length);
    game.vm.size = length + 1;
    game.vm.depth = 0;
    return cok_ecl_run(&game.vm, COK_ECL_BASE);
}

#define RUN(...) run((const uint8_t[]){__VA_ARGS__}, sizeof (const uint8_t[]){__VA_ARGS__})
#define LOGGED(text) (strstr(s.log, text) != NULL)

static uint16_t word(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

static void put_word(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static uint32_t experience_of(const uint8_t *r)
{
    return (uint32_t)r[0x116] | (uint32_t)r[0x117] << 8 | (uint32_t)r[0x118] << 16 |
           (uint32_t)r[0x119] << 24;
}

/* A character of class 7 (a knight, no bonus) with strength 18 that can
 * act, added to the party. */
static cok_character *member(const char *name)
{
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    uint8_t *r = c->record;
    r[0] = (uint8_t)strlen(name);
    memcpy(r + 1, name, strlen(name));
    r[0x189] = 1;
    r[0x5b] = 7;
    for (int i = 0; i < 6; ++i) r[0x10 + 2 * i] = r[0x11 + 2 * i] = 10;
    r[0x10] = r[0x11] = 18;
    CHECK(cok_party_add(&game.party, &cok_rules_champions, c));
    ++game.vm.mem7c00[0x33e];
    return c;
}

/* A monster against the party: +0x130 + +0x132 * +0x11b experience. */
static cok_character *monster(const char *name, uint16_t base, uint8_t per, uint8_t hp)
{
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    uint8_t *r = c->record;
    r[0] = (uint8_t)strlen(name);
    memcpy(r + 1, name, strlen(name));
    r[0x189] = 1;
    r[0x18a] = 1;
    r[0xe7] = 0x80;
    put_word(r + 0x130, base);
    r[0x132] = per;
    r[0x11b] = hp;
    r[0x137] = 8;
    CHECK(cok_party_append(&game.party, c));
    game.monsters_loaded = true;
    return c;
}

static uint8_t *item(cok_character *c, uint8_t type, int8_t bonus, uint16_t weight)
{
    uint8_t it[COK_ITEM_SIZE] = {0};
    it[0x2e] = type;
    it[0x31] = type;
    it[0x32] = (uint8_t)bonus;
    put_word(it + 0x37, weight);
    CHECK(cok_character_insert_item(c, c->item_count, it));
    return c->items[c->item_count - 1];
}

/* A seed whose next d<sides> is roll. */
static uint32_t seed_for(uint8_t sides, uint8_t roll)
{
    for (uint32_t start = 1;; ++start) {
        uint32_t seed = start;
        if (cok_dice(&seed, 1, sides) == roll) return start;
    }
}

static void test_tables(void)
{
    FILE *f = fopen("build/START_FULL.EXE", "rb");
    if (f == NULL) {
        puts("treasure: build/START_FULL.EXE not built; templates not checked");
        return;
    }
    static uint8_t exe[1 << 20];
    size_t size = fread(exe, 1, sizeof exe, f);
    fclose(f);
    CHECK(size > 0x20 && exe[0] == 'M' && exe[1] == 'Z');
    size_t ds = (size_t)(exe[8] | exe[9] << 8) * 16 + 0xbc6 * 16;
    /* The scrolls' spells (DS:423b-42ac), every byte the dice reach. */
    for (uint16_t at = 0x423b; at <= 0x42ac; ++at) {
        uint8_t byte;
        CHECK(cok_data_byte(cok_rules_champions.data, at, &byte) && byte == exe[ds + at]);
    }
}

static void test_generator(void)
{
    uint8_t it[COK_ITEM_SIZE];
    /* A long sword +1 on a d10 below 10, +2 on 10; the value 1000 a plus. */
    uint32_t seed = seed_for(10, 10);
    cok_treasure_item(&cok_rules_champions, &seed, 0x12, it);
    CHECK(it[0x2e] == 0x12 && it[0x32] == 2 && it[0x31] == 0x12 && it[0x30] == 0x70);
    CHECK(it[0x35] == 6 && word(it + 0x3a) == 2000 && word(it + 0x37) == 60 && it[0x39] == 0);
    seed = seed_for(10, 9);
    cok_treasure_item(&cok_rules_champions, &seed, 0x12, it);
    CHECK(it[0x32] == 1 && it[0x30] == 0x6f && word(it + 0x3a) == 1000);
    /* Bracers are AC 6 whatever the roll: a bonus of 4, worth 6000. */
    cok_treasure_item(&cok_rules_champions, &seed, 0x32, it);
    CHECK(it[0x32] == 4 && word(it + 0x3a) == 6000 && it[0x31] == 0x32 && it[0x30] == 0x5a &&
          it[0x2f] == 0x6b && word(it + 0x37) == 10);
    /* Armour shows only its plus hidden; leather is "Armor", the rest
     * "Mail". */
    cok_treasure_item(&cok_rules_champions, &seed, 0x1f, it);
    CHECK(it[0x30] == 0x30 && it[0x35] == 4 && word(it + 0x37) == 150);
    cok_treasure_item(&cok_rules_champions, &seed, 0x24, it);
    CHECK(it[0x30] == 0x2f && it[0x31] == 0x24 && word(it + 0x37) == 450 &&
          word(it + 0x3a) == 2500 * it[0x32]);
    /* Arrows, quarrels and darts come twenty to the item. */
    cok_treasure_item(&cok_rules_champions, &seed, 0x1e, it);
    CHECK(it[0x39] == 20 && word(it + 0x37) == 4 && word(it + 0x3a) == 75 * it[0x32]);
    cok_treasure_item(&cok_rules_champions, &seed, 5, it);
    CHECK(it[0x39] == 20 && word(it + 0x37) == 5);
    cok_treasure_item(&cok_rules_champions, &seed, 0x3b, it);
    CHECK(it[0x31] == 0x2e && it[0x30] == 0x31 && word(it + 0x37) == 1);
    /* A javelin is of lightning on a d5 of 5, after its bonus: the
     * template's parts, weight and value, its type kept, every part
     * but +0x31 hidden. */
    for (uint32_t start = 1;; ++start) {
        seed = start;
        cok_dice(&seed, 1, 10);
        if (cok_dice(&seed, 1, 5) != 5) continue;
        seed = start;
        break;
    }
    cok_treasure_item(&cok_rules_champions, &seed, 7, it);
    CHECK(it[0x2e] == 7 && it[0x2f] == 0x58 && it[0x30] == 0x5a && it[0x31] == 0x07);
    CHECK(word(it + 0x37) == 20 && word(it + 0x3a) == 1500 && it[0x3c] == 1 && it[0x3d] == 0x33);
    CHECK(it[0x32] == 1 && it[0x33] == 1 && it[0x39] == 0 && it[0x35] == 6);
    /* A healing potion on a d8 up to 5, else extra healing: type 0x30
     * kept, not the shipped potions' 0x2f. */
    seed = seed_for(8, 6);
    cok_treasure_item(&cok_rules_champions, &seed, 0x30, it);
    CHECK(it[0x2e] == 0x30 && it[0x3c] == 3 && it[0x3d] == 0x63 && word(it + 0x3a) == 400);
    seed = seed_for(8, 5);
    cok_treasure_item(&cok_rules_champions, &seed, 0x30, it);
    CHECK(it[0x3c] == 1 && it[0x3d] == 3 && word(it + 0x3a) == 200);
    cok_treasure_item(&cok_rules_champions, &seed, 0x34, it);
    CHECK(it[0x3c] == 0x1e && it[0x3d] == 0x41 && word(it + 0x3a) == 5500);
    cok_treasure_item(&cok_rules_champions, &seed, 0x35, it);
    CHECK(it[0x3d] == 0x3b && word(it + 0x3a) == 550);
    /* Scrolls: d3 spells, each a d4 level worth 150 a level; a mage's
     * order by a d2, Red (bit 0x10) on 1. "3 Spell" lacks its s. */
    for (int k = 0; k < 40; ++k) {
        cok_treasure_item(&cok_rules_champions, &seed, (uint8_t)(k & 1 ? 0x27 : 0x28), it);
        unsigned spells = (unsigned)(it[0x2f] - 0x63);
        CHECK(spells >= 1 && spells <= 3 && it[0x32] == 1 && word(it + 0x37) == 25);
        CHECK(word(it + 0x3a) % 150 == 0 && word(it + 0x3a) >= 150 * spells &&
              word(it + 0x3a) <= 600 * spells);
        for (unsigned i = 1; i <= 3; ++i) CHECK((it[0x3b + i] != 0) == (i <= spells));
        if (k & 1)
            CHECK((it[0x31] == 0x78 && it[0x35] == 0x14) || (it[0x31] == 0x77 && it[0x35] == 0x24));
        else
            CHECK(it[0x31] == 0x26 && it[0x35] == 0);
    }
    /* Seed 34: a White scroll of 0x0e and 0x0a (level 1) and 0x36 (level
     * 3), worth 150 + 150 + 450. */
    seed = 34;
    cok_treasure_item(&cok_rules_champions, &seed, 0x27, it);
    CHECK(it[0x31] == 0x77 && it[0x35] == 0x24 && it[0x3c] == 0x0e && it[0x3d] == 0x0a &&
          it[0x3e] == 0x36 && word(it + 0x3a) == 750);
    seed = seed_for(3, 3);
    cok_treasure_item(&cok_rules_champions, &seed, 0x28, it);
    char name[256];
    CHECK(it[0x2f] == 0x66 && cok_data_string(cok_rules_champions.data, 0x1390 + 21 * 0x66, name) &&
          strcmp(name, "3 Spell") == 0);
    /* Other types are blank but for the type. */
    seed = 7;
    cok_treasure_item(&cok_rules_champions, &seed, 0x40, it);
    CHECK(seed == 7 && it[0x2e] == 0x40 && it[0x35] == 6 && it[0x32] == 0);
}

static void test_treasure_opcode(void)
{
    /* TREASURE 1 2 3 4 500 6 7 34: the coins replace the pool's; ITEM1
     * record 34's two items go first, in the reverse order. */
    reset("");
    game.pool.coins[0] = 99;
    uint8_t old[COK_ITEM_SIZE] = {0};
    CHECK(cok_pool_insert(&game.pool, 0, old));
    CHECK(RUN(COK_ECL_TREASURE, 0, 1, 0, 2, 0, 3, 0, 4, 2, 0xf4, 1, 0, 6, 0, 7, 0, 34) ==
          COK_ECL_OK);
    CHECK(game.pool.coins[0] == 1 && game.pool.coins[4] == 500 && game.pool.coins[6] == 7);
    CHECK(game.pool.item_count == 3);
    CHECK(game.pool.items[0][0x2e] == 0x1e && game.pool.items[1][0x2e] == 0x2f);
    CHECK(LOGGED("treasure: 1 Silver, 2 Copper, 3 Bronze, 4 Platinum, 500 Steel, 6 Gems, 7 "
                 "Jewelry;treasure: item 10 Arrow;treasure: item Potion;"));
    /* Loaded items keep their names: the old blank one is not named. */
    CHECK(game.pool.items[2][0] == 0);
    /* 0x80 adds none and 0xff none; the coins are still replaced. */
    CHECK(RUN(COK_ECL_TREASURE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 0, 0, 0, 0, 0, 0x80) == COK_ECL_OK);
    CHECK(game.pool.item_count == 3 && game.pool.coins[0] == 0 && game.pool.coins[4] == 9);
    CHECK(RUN(COK_ECL_TREASURE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff) == COK_ECL_OK);
    CHECK(game.pool.item_count == 3 && game.pool.coins[4] == 0);
    /* 0x82, two random items: then every item in the pool is named, the
     * old ones too. */
    game.pool.items[2][0x31] = 0x12; /* "Long Sword" */
    game.pool.items[2][0x35] = 0;
    uint32_t seed = game.vm.seed = 1234;
    uint8_t first[COK_ITEM_SIZE], second[COK_ITEM_SIZE];
    (void)first;
    CHECK(RUN(COK_ECL_TREASURE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x82) == COK_ECL_OK);
    CHECK(game.pool.item_count == 5 && game.pool.items[4][0] == 11 &&
          memcmp(game.pool.items[4] + 1, "Long Sword ", 11) == 0);
    CHECK(game.vm.seed != seed);
    /* The second item made is first. */
    memcpy(second, game.pool.items[0], sizeof second);
    CHECK(second[0] > 0);
    /* TREASURE's own dice pick the types: 126 items from seed 99, in the
     * order made (the last first in the pool), as the original makes
     * them. */
    reset("");
    game.vm.seed = 99;
    CHECK(RUN(COK_ECL_TREASURE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xfe) == COK_ECL_OK);
    static const char types[] =
        "233427272727272724251f2711272727232727272714272727220827252708282524252713271e272713"
        "271104322725271227142507202712253b27080f272535272727270f2427202828342734253b28273b27"
        "2727122704272727122512241f27273025272527271e2712273247282727272727302727281112272746";
    CHECK(game.pool.item_count == 126 && game.vm.seed == 0x154b49ff);
    for (size_t i = 0; i < 126; ++i) {
        char hex[3];
        snprintf(hex, sizeof hex, "%02x", game.pool.items[125 - i][0x2e]);
        CHECK(memcmp(types + 2 * i, hex, 2) == 0);
    }
    /* A record that is not there: "Unable to find item file", and the
     * game quits to DOS. */
    reset("\r");
    CHECK(RUN(COK_ECL_TREASURE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 99) == COK_ECL_OK);
    CHECK(game.quit && LOGGED("print: Unable to find item file;quit: to DOS;"));
}

/* The seed whose first d100 is first and, unless 0, whose second is
 * second and third d4 is third. */
static uint32_t seed_for_tree(uint8_t first, uint8_t second, uint8_t third)
{
    for (uint32_t start = 1;; ++start) {
        uint32_t seed = start;
        if (cok_dice(&seed, 1, 100) != first) continue;
        if (second != 0 && cok_dice(&seed, 1, 100) != second) continue;
        if (third != 0 && cok_dice(&seed, 1, 4) != third) continue;
        return start;
    }
}

/* The type of the item TREASURE 0x81 makes from seed. */
static uint8_t tree_type(uint32_t seed)
{
    reset("");
    game.vm.seed = seed;
    CHECK(RUN(COK_ECL_TREASURE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x81) == COK_ECL_OK);
    CHECK(game.pool.item_count == 1);
    return game.pool.items[0][0x2e];
}

static bool one_of(uint8_t type, const char *types)
{
    return type != 0 && strchr(types, type) != NULL;
}

/* The edges of TREASURE's tree of dice. */
static void test_tree(void)
{
    static const struct { uint8_t roll, type; } plain[] = {
        {21, 0x27}, {65, 0x27}, {66, 0x28}, {70, 0x28},
        {71, 0x25}, {80, 0x25}, {81, 0x3b}, {85, 0x3b},
    };
    for (size_t i = 0; i < sizeof plain / sizeof *plain; ++i)
        CHECK(tree_type(seed_for_tree(plain[i].roll, 0, 0)) == plain[i].type);
    static const char armour[] = "\x1f\x20\x21\x22\x23\x24", misc[] = "\x32\x30\x34\x35";
    static const char blunt[] = "\x06\x08\x46\x0f\x1d";
    static const char missile[] = "\x05\x07\x18\x16\x19\x17\x1c\x1d\x1e";
    static const char sword[] = "\x12\x11\x0d\x10\x13\x14", other[] = "\x01\x04\x08\x0a\x0e\x47";
    CHECK(one_of(tree_type(seed_for_tree(86, 0, 0)), armour));
    CHECK(one_of(tree_type(seed_for_tree(95, 0, 0)), armour));
    CHECK(one_of(tree_type(seed_for_tree(96, 0, 0)), misc));
    CHECK(one_of(tree_type(seed_for_tree(20, 10, 0)), blunt));
    CHECK(one_of(tree_type(seed_for_tree(1, 11, 0)), missile));
    CHECK(one_of(tree_type(seed_for_tree(20, 25, 0)), missile));
    CHECK(one_of(tree_type(seed_for_tree(20, 26, 3)), sword));
    CHECK(one_of(tree_type(seed_for_tree(20, 100, 4)), other));
}

/* Pool takes every kind of coin, gems and jewelry too, and their weight. */
static void test_gather(void)
{
    reset("");
    cok_character *a = member("A");
    put_word(a->record + 0xeb + 10, 2);
    put_word(a->record + 0xeb + 12, 4);
    put_word(a->record + 0x17d, 10);
    cok_pool_gather(&game);
    CHECK(game.pool.coins[5] == 2 && game.pool.coins[6] == 4 && word(a->record + 0x17d) == 4);
    CHECK(word(a->record + 0xeb + 10) == 0 && word(a->record + 0xeb + 12) == 0);
}

/* The pool's money (58e7). */
static void test_pool(void)
{
    reset("");
    cok_character *a = member("A"), *b = member("B"), *npc = member("C"), *turned = member("D");
    npc->record[0xe7] = 0x80;
    turned->record[0xe7] = 0xb3;
    put_word(a->record + 0xeb + 8, 100);
    put_word(a->record + 0x17d, 150);
    put_word(npc->record + 0xeb + 8, 50);
    put_word(turned->record + 0xeb + 2, 7);
    /* Pool: player characters' money, turned ones' too; NPCs keep theirs. */
    cok_pool_gather(&game);
    CHECK(game.pool.coins[4] == 100 && game.pool.coins[1] == 7 && word(a->record + 0xeb + 8) == 0);
    CHECK(word(a->record + 0x17d) == 50 && word(npc->record + 0xeb + 8) == 50);
    /* Share: three counted (A, B and the turned D), so 33 each and one
     * over, steel; the turned character's share is lost, the NPC gets
     * none. The coin over goes to the first. Copper 7: 2 each, 1 over. */
    CHECK(cok_pool_share(&game));
    CHECK(word(a->record + 0xeb + 8) == 34 && word(b->record + 0xeb + 8) == 33);
    CHECK(word(turned->record + 0xeb + 8) == 0 && word(npc->record + 0xeb + 8) == 50);
    CHECK(word(a->record + 0xeb + 2) == 3 && word(b->record + 0xeb + 2) == 2);
    CHECK(game.pool.coins[4] == 0 && game.pool.coins[1] == 0);
    CHECK(word(a->record + 0x17d) == 50 + 34 + 3);
    /* A remainder of two goes a coin each to the first two. */
    reset("");
    a = member("A");
    b = member("B");
    cok_character *c = member("C");
    game.pool.coins[4] = 101;
    CHECK(cok_pool_share(&game));
    CHECK(word(a->record + 0xeb + 8) == 34 && word(b->record + 0xeb + 8) == 34 &&
          word(c->record + 0xeb + 8) == 33);
    /* A record below 0x80 that is not 0 takes a share without being
     * counted: money is made. */
    reset("");
    a = member("A");
    b = member("B");
    b->record[0xe7] = 0x10;
    game.pool.coins[6] = 10;
    CHECK(cok_pool_share(&game));
    CHECK(word(a->record + 0xeb + 12) == 10 && word(b->record + 0xeb + 12) == 10);
    /* What one cannot carry goes back to the rest, then to anyone with
     * room, NPCs too; one past its allowance wraps and takes it all. */
    reset("");
    a = member("A");
    npc = member("C");
    npc->record[0xe7] = 0x80;
    int16_t allowance;
    char error[300];
    CHECK(cok_character_allowance(a->record, &cok_rules_champions, &allowance, error,
                                  sizeof error));
    uint16_t cap = (uint16_t)(allowance + 1500);
    put_word(a->record + 0x17d, (uint16_t)(cap - 10));
    game.pool.coins[4] = 25;
    CHECK(cok_pool_share(&game));
    CHECK(word(a->record + 0xeb + 8) == 10 && word(npc->record + 0xeb + 8) == 15);
    CHECK(game.pool.coins[4] == 0);
    put_word(a->record + 0x17d, (uint16_t)(cap + 1));
    put_word(npc->record + 0x17d, (uint16_t)(cap + 1));
    game.pool.coins[4] = 25;
    CHECK(cok_pool_share(&game));
    CHECK(word(a->record + 0xeb + 8) == 10 + 25 && game.pool.coins[4] == 0);
    /* With money and no one to count, Share divides by zero. */
    reset("");
    member("C")->record[0xe7] = 0x80;
    game.pool.coins[0] = 1;
    CHECK(!cok_pool_share(&game) && game.vm.status == COK_ECL_DIVIDE_BY_ZERO);
    /* No money, no division. */
    reset("");
    member("C")->record[0xe7] = 0x80;
    CHECK(cok_pool_share(&game));
    /* Take: overloaded by the amount asked, nothing; else at most the
     * pool's. */
    reset("");
    a = member("A");
    put_word(a->record + 0x17d, (uint16_t)(cap - 10));
    game.pool.coins[3] = 5;
    flushes = 0;
    CHECK(cok_pool_take(&game, a->record, 11, 3));
    CHECK(game.pool.coins[3] == 5 && LOGGED("print: Overloaded;"));
    CHECK(flushes == 1); /* 58e7:0229 */
    CHECK(cok_pool_take(&game, a->record, 10, 3) && flushes == 1);
    CHECK(game.pool.coins[3] == 0 && word(a->record + 0xeb + 6) == 5);
    CHECK(word(a->record + 0x17d) == cap - 5);
    /* Drop into the pool in treasure and shops only. */
    game.vm.mode = 6;
    cok_pool_drop(&game, a->record, 2, 3);
    CHECK(game.pool.coins[3] == 2 && word(a->record + 0xeb + 6) == 3);
    game.vm.mode = 4;
    cok_pool_drop(&game, a->record, 2, 3);
    CHECK(game.pool.coins[3] == 2 && word(a->record + 0xeb + 6) == 1);
    /* Value in steel: coins 0-4 at 1, 5, 10, 25 and 50, over 50. */
    uint32_t coins[7] = {50, 10, 5, 2, 1, 1000, 1000};
    CHECK(cok_pool_value(coins) == (50 + 50 + 50 + 50 + 50) / 50);
    coins[0] = 0x80000000u;
    CHECK(cok_pool_value(coins) < 0);
    cok_pool_set_steel(&game.pool, 77);
    CHECK(game.pool.coins[3] == 0 && game.pool.coins[4] == 77);
    put_word(a->record + 0xeb, 9);
    cok_pool_pay(a->record, &cok_rules_champions, 66);
    CHECK(word(a->record + 0xeb) == 0 && word(a->record + 0xeb + 8) == 66);
    /* Steel given beyond what one can carry goes to the pool. */
    s.log[0] = '\0';
    put_word(a->record + 0x17d, (uint16_t)(cap - 4));
    flushes = 0;
    CHECK(cok_pool_give_steel(&game, a->record, 10, "Overloaded.  Money will be put in Pool.") &&
          flushes == 1); /* 58e7:0ab6 */
    CHECK(word(a->record + 0xeb + 8) == 70 && game.pool.coins[4] == 77 + 6);
    CHECK(LOGGED("print: Overloaded.  Money will be put in Pool.;"));
}

/* A COMBAT with the battle resolved by stub, or with no monsters loaded,
 * the treasure alone. */
static cok_ecl_status combat(cok_combat_stub stub)
{
    game.combat_stub = stub;
    cok_ecl_status status = RUN(COK_ECL_COMBAT);
    game.combat_stub = COK_COMBAT_UNPORTED;
    return status;
}

/* 351b:0037 and 0379: the experience. */
static void test_experience(void)
{
    /* Two knights and a monster worth 100 + 2 * 10, with 10 steel (worth
     * 2 each), and the pool's 250 silver (1 a hundred): 142 / 2 each. */
    reset("\rEN");
    cok_character *a = member("A"), *b = member("B");
    cok_character *m = monster("GOBLIN", 100, 2, 10);
    put_word(m->record + 0xeb + 8, 10);
    game.pool.coins[0] = 250;
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_OK);
    CHECK(LOGGED("print: The party has won.;print: Each character receives 71;"));
    CHECK(experience_of(a->record) == 71 && experience_of(b->record) == 71);
    CHECK(game.pool.coins[4] == 10 && game.pool.coins[0] == 250);
    CHECK(game.experience == 71 && game.experience_known);
    /* The monster's product is a signed word: 200 * 200 counts as
     * -25536. */
    reset("\r");
    a = member("A");
    monster("DRAGON", 0, 200, 200);
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_OK);
    CHECK(LOGGED("print: Each character receives -25536;"));
    CHECK(experience_of(a->record) == (uint32_t)-25536);
    /* The divisor is the party's size less those who cannot act or are
     * animated, a word: none left divides by zero. */
    reset("\r");
    a = member("A");
    a->record[0x188] = 1; /* animated: stands, but counts out */
    monster("GOBLIN", 100, 0, 0);
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_DIVIDE_BY_ZERO);
    /* More out than the party's size wraps the divisor: nearly nothing. */
    reset("\rEN");
    a = member("A");
    member("B")->record[0x189] = 0;
    member("C")->record[0x189] = 0;
    game.vm.mem7c00[0x33e] = 1;
    game.pool.coins[3] = 5000;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("print: Each character receives 0;"));
    /* Coins count by the pool's signed LongInts. */
    reset("\rEN");
    a = member("A");
    game.pool.coins[1] = 0xffffffecu; /* -20 copper: -1 */
    game.pool.coins[3] = 11;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("print: The party has found Treasure!;print: Each character receives 10;"));
}

/* The loot: monsters' items, unreadied and named, go first in the pool;
 * magic items count 400 a plus up to the missile recovered. */
static void test_loot(void)
{
    reset("\rT\033EN");
    cok_character *a = member("A");
    cok_character *m = monster("GOBLIN", 0, 0, 0);
    uint8_t *sword = item(m, 0x12, 3, 60);
    sword[0x34] = 1;
    item(m, 0x11, 100, 75);
    uint8_t kept[COK_ITEM_SIZE] = {0};
    kept[0x2e] = kept[0x31] = 0x13; /* "Short Sword" */
    kept[0x32] = 5;
    CHECK(cok_pool_insert(&game.pool, 0, kept));
    battle_missile = 1;
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_OK);
    battle_missile = 0;
    /* 3 * 400, and 100 * 400 as a signed word, -25536; the short sword is
     * the missile, where the count stops. */
    CHECK(LOGGED("print: Each character receives -24336;"));
    CHECK(experience_of(a->record) == (uint32_t)-24336);
    CHECK(LOGGED("item: Broad Sword ;item: Long Sword ;item: Short Sword ;"));
    CHECK(game.pool.item_count == 0 && game.pool.missile == 0);
    /* The copy is unreadied: taken, it is not readied. */
    reset("\rTT\033EN");
    a = member("A");
    game.vm.character = a->record;
    item(monster("GOBLIN", 0, 0, 0), 0x12, 0, 60)[0x34] = 1;
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_OK);
    CHECK(a->item_count == 1 && a->items[0][0x34] == 0);
    /* Monsters keep their items with 0x7ee3 1, not 2. */
    reset("\rEN");
    member("A");
    item(monster("GOBLIN", 0, 0, 0), 0x12, 1, 60);
    game.vm.mem7c00[0x2e3] = 1;
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_OK);
    CHECK(LOGGED("menu: View Pool Exit;") && LOGGED("receives 0;"));
    CHECK(game.vm.mem7c00[0x2e3] == 0);
    reset("\rT\033EN");
    member("A");
    item(monster("GOBLIN", 0, 0, 0), 0x12, 1, 60);
    game.vm.mem7c00[0x2e3] = 2;
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_OK);
    CHECK(LOGGED("menu: View Take Pool Exit;") && LOGGED("receives 400;"));
    /* A party member against the party, dropped, gives its items but not
     * its coins. */
    reset("\rT\033EN");
    a = member("A");
    cok_character *charmed = member("B");
    charmed->record[0x18a] = 1;
    charmed->record[0x188] = 6;
    put_word(charmed->record + 0xeb + 8, 500);
    item(charmed, 0x12, 0, 60);
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("item: Long Sword ;") && LOGGED("print: The party has won.;"));
    CHECK(game.pool.coins[4] == 0 && game.party.count == 1);
}

/* 351b:0379: the award by class. */
static void test_award(void)
{
    reset("\rEN");
    cok_character *cleric = member("C"), *fighter = member("F"), *weak = member("W");
    cok_character *two = member("T"), *three = member("H"), *out = member("O");
    cleric->record[0x5b] = 0;
    cleric->record[0x15] = 15;
    fighter->record[0x5b] = 2;
    fighter->record[0x11] = 16;
    weak->record[0x5b] = 2;
    weak->record[0x11] = 15;
    two->record[0x5b] = 8;
    three->record[0x5b] = 9;
    out->record[0x189] = 0;
    out->record[0x188] = 4;
    put_word(out->record + 0x197, 3);
    /* 5000 platinum among five who can act: 1000 each. */
    game.pool.coins[3] = 5000;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("receives 1000;"));
    CHECK(experience_of(cleric->record) == 1100 && experience_of(fighter->record) == 1100);
    CHECK(experience_of(weak->record) == 1000 && experience_of(two->record) == 500);
    CHECK(experience_of(three->record) == 333 && experience_of(out->record) == 0);
    /* The unconscious one with hit points comes round. */
    CHECK(out->record[0x188] == 0 && out->record[0x189] == 1);
    /* A cleric needs wisdom above 14, the others above 15. */
    reset("\rEN");
    cleric = member("C");
    cleric->record[0x5b] = 0;
    cleric->record[0x15] = 14;
    cok_character *ranger = member("R");
    ranger->record[0x5b] = 4;
    ranger->record[0x11] = ranger->record[0x13] = ranger->record[0x15] = 16;
    game.pool.coins[3] = 2000;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(experience_of(cleric->record) == 1000 && experience_of(ranger->record) == 1100);
    /* The bank pays no experience, and shows none. */
    reset("\rEN");
    cleric = member("C");
    game.pool.coins[4] = 100;
    game.vm.mem4b00[0x1f5] = 1;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(experience_of(cleric->record) == 0 && !LOGGED("receives"));
    CHECK(LOGGED("print: The party makes a withdrawl.  A small;print: fee has been assessed by "
                 "the bank.;"));
    CHECK(game.vm.mem4b00[0x1f5] == 0);
}

/* 351b:0574: the party after combat. */
static void test_after_combat(void)
{
    /* Without a battle: running comes back, unconscious with hit points
     * comes round, without stays, dying becomes unconscious. */
    reset("\rE");
    cok_character *a = member("A"), *b = member("B"), *c = member("C"), *d = member("D");
    cok_character *e = member("E");
    b->record[0x188] = 3;
    b->record[0x189] = 0;
    c->record[0x188] = 4;
    c->record[0x189] = 0;
    put_word(c->record + 0x197, 2);
    d->record[0x188] = 4;
    d->record[0x189] = 0;
    e->record[0x188] = 5;
    e->record[0x189] = 0;
    /* Only the first effect of each combat-only id goes. */
    CHECK(cok_character_add_effect(a, 0x0b, 5, 0, false) != NULL);
    CHECK(cok_character_add_effect(a, 0x0b, 6, 0, false) != NULL);
    CHECK(cok_character_add_effect(a, 0x05, 7, 0, false) != NULL);
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(b->record[0x188] == 0 && b->record[0x189] == 1);
    CHECK(c->record[0x188] == 0 && c->record[0x189] == 1);
    CHECK(d->record[0x188] == 4 && d->record[0x189] == 0);
    CHECK(e->record[0x188] == 4 && e->record[0x189] == 0);
    CHECK(a->effects->id == 0x0b && a->effects->duration == 6 && a->effects->next->id == 0x05);
    /* A fight that cannot kill (0x7ee6) brings them round with a hit
     * point. */
    reset("\rE");
    member("A");
    d = member("D");
    e = member("E");
    d->record[0x188] = 4;
    d->record[0x189] = 0;
    e->record[0x188] = 5;
    e->record[0x189] = 0;
    game.vm.mem7c00[0x2e6] = 1;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(d->record[0x188] == 0 && d->record[0x189] == 1 && d->record[0x197] == 1);
    CHECK(e->record[0x188] == 0 && e->record[0x197] == 1 && game.vm.mem7c00[0x2e6] == 0);
    /* With none standing, it is lost, and no experience was worked out:
     * the results would show DS:8840 from before, here unset. */
    reset("\rE");
    d = member("D");
    d->record[0x188] = 4;
    d->record[0x189] = 0;
    game.vm.mem7c00[0x2e6] = 1;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_UNDEFINED);
    reset("\rE");
    d = member("D");
    d->record[0x188] = 4;
    d->record[0x189] = 0;
    game.vm.mem7c00[0x2e6] = 1;
    game.experience_known = true;
    game.experience = 42;
    monster("GOBLIN", 0, 0, 0);
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("print: You have lost the fight.;print: Each character receives 0;"));
    CHECK(game.vm.mem7c00[0x2c7] == 0x80 && d->record[0x188] == 0);
    /* The party survives only with a player character on its side
     * standing or running: NPCs alone are destroyed, standing or not. */
    reset("\r");
    member("N")->record[0xe7] = 0x80;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(game.party_killed && game.party.count == 0 && game.vm.mem7c00[0x33e] == 0);
    CHECK(LOGGED("print: The monsters rejoice for the party has been destroyed;"));
    CHECK(game.vm.mem7c00[0x2c7] == 0x80);
    reset("\r");
    member("A")->record[0x18a] = 1;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK && game.party_killed);
    game.party_killed = false;
    /* Fled: those who ran come back, the rest are left behind; nothing is
     * won and the pool is emptied. */
    reset("\rE");
    a = member("A");
    b = member("B");
    b->record[0x188] = 5;
    b->record[0x189] = 0;
    monster("GOBLIN", 1000, 0, 0);
    game.pool.coins[4] = 500;
    uint8_t loot[COK_ITEM_SIZE] = {0};
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    game.spell_targets[1] = b; /* marked when it goes */
    CHECK(combat(COK_COMBAT_FLED) == COK_ECL_OK);
    CHECK(game.vm.mem7c00[0x2c7] == 0x81 && game.party.count == 1 && game.party.members[0] == a);
    CHECK(game.spell_targets[1] == &cok_arena_freed);
    game.spell_targets[1] = NULL;
    CHECK(a->record[0x188] == 0 && a->record[0x189] == 1 && game.vm.mem7c00[0x33e] == 1);
    CHECK(LOGGED("print: The party has fled.;print: Each character receives 0;"));
    CHECK(LOGGED("menu: View Pool Exit;") && game.pool.coins[4] == 0);
    /* An enemy that fled makes 0x7ec7 1. */
    reset("\rE");
    member("A");
    monster("GOBLIN", 0, 0, 0)->record[0x188] = 3;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK && game.vm.mem7c00[0x2c7] == 1);
    /* It was removed, so the party has won, though none dropped; and the
     * treasure's picture (PIC record 0x3c) was shown. */
    CHECK(LOGGED("print: The party has won.;") && game.picture_id == 0x3c);
}

/* 351b:1618: the NPCs' shares. */
static void test_shares(void)
{
    reset("\r\rEN");
    member("A");
    cok_character *n1 = member("N"), *n2 = member("M"), *n3 = member("O");
    n1->record[0xe7] = n2->record[0xe7] = n3->record[0xe7] = 0x80;
    n1->record[0xe8] = 2;
    n2->record[0xe8] = 8; /* no share, but it speaks */
    n2->record[0x109] = 1;
    n3->record[0xe8] = 3;
    n3->record[0x188] = 6; /* counts one, takes none */
    n3->record[0x189] = 0;
    /* An okay NPC with no shares (+0xe8 0, as every monster's) takes none,
     * counts none and says nothing. */
    member("P")->record[0xe7] = 0x80;
    /* Four shares: steel 1000, 250 a share, two taken; gems 2000, 500 a
     * share cut to a byte, 244. */
    game.pool.coins[4] = 1000;
    game.pool.coins[5] = 2000;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("print: N takes and hides his share.;print: M takes and hides her share.;"
                 "menu: press <enter>/<return> to continue;print: The party has found Treasure!;"));
    CHECK(!LOGGED("O takes") && !LOGGED("P takes"));
    CHECK(game.pool.coins[4] == 500 && game.pool.coins[5] == 2000 - 488);
    /* No NPC shares: nothing taken, nothing said. */
    reset("\rEN");
    member("A");
    member("M")->record[0xe7] = 0x80;
    game.pool.coins[4] = 1000;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK && game.pool.coins[4] == 1000);
    CHECK(!LOGGED("takes and hides"));
    /* Shares that wrap to 0 as a byte divide by zero. */
    reset("\r");
    for (int i = 0; i < 4; ++i) member("A");
    for (int i = 0; i < 36; ++i) {
        cok_character *n = calloc(1, sizeof *n);
        CHECK(n != NULL);
        n->record[0xe7] = 0x80;
        n->record[0xe8] = 7;
        n->record[0x189] = 1;
        CHECK(cok_party_append(&game.party, n));
    }
    game.pool.coins[4] = 1;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_DIVIDE_BY_ZERO);
}

/* The text delay (DS:4b59, see adventure.h), the speed times 3 ms after
 * each character (1521:042e): PRINT types its text
 * whatever it was and leaves it off (2fd3:0ae3, 0b62); a battle's setup
 * turns it off (3cb2:1c5e) and its end on (3995:0297), so the texts after
 * it are typed: the NPCs' shares (351b:17b2), the treasure left
 * (351b:13f3, 141d), the party destroyed's (351b:1ae1). Without a battle the end of combat keeps it as it was
 * until it sets it (351b:1b00). */
static void test_text_delay(void)
{
    for (int on = 0; on < 2; ++on) {
        reset("");
        game.text_delay = on;
        typed = 0;
        CHECK(RUN(COK_ECL_PRINT, 0, 42) == COK_ECL_OK && LOGGED("print: 42;"));
        CHECK(typed == 2 && !game.text_delay);
    }
    /* The delay is the speed's, 3 ms each: 27 at the demonstration's 9. */
    reset("");
    game.speed = 9;
    typed = 0;
    CHECK(RUN(COK_ECL_PRINT, 0, 42) == COK_ECL_OK && typed == 2);
    game.speed = 4;
    /* ADD EP's text (2fd3:3738, 380a), DAMAGE's "is hit FOR" (3775:21bd)
     * and "dies" and its "The entire party is killed!" (2fd3:2fa8) follow
     * the flag, which none of them changes. DAMAGE 0xe0: every member
     * takes 100, always. */
    static const char *const killed = "The entire party is killed!";
    for (int on = 0; on < 2; ++on) {
        reset("");
        member("A")->record[0xf9] = 1;
        game.text_delay = on;
        typed = 0;
        CHECK(RUN(COK_ECL_ADD_EP, 0, 1, 0, 10) == COK_ECL_OK &&
              LOGGED("print: Congratulations the party gains experience!;"));
        CHECK(typed == (on ? strlen("Congratulations the party gains experience!") : 0u));
        CHECK(game.text_delay == on);
        reset("\r");
        member("A")->record[0x197] = 200;
        game.text_delay = on;
        typed = 0;
        CHECK(RUN(COK_ECL_DAMAGE, 0, 0xe0, 0, 0, 0, 0, 0, 100, 0, 0) == COK_ECL_OK);
        CHECK(LOGGED("print:   A is hit FOR 100 points of Damage.;") && !game.party_killed);
        /* From column 0x26: the first space goes there, the second is
         * dropped at the next line's start (1521:0458). */
        CHECK(typed == (on ? 1 + strlen("A is hit FOR 100 points of Damage.") : 0u));
        CHECK(game.text_delay == on);
        reset("\r");
        member("A");
        game.text_delay = on;
        typed = 0;
        CHECK(RUN(COK_ECL_DAMAGE, 0, 0xe0, 0, 0, 0, 0, 0, 100, 0, 0) == COK_ECL_OK);
        CHECK(game.party_killed && LOGGED("print:   A dies. ;") && LOGGED(killed));
        CHECK(typed == (on ? 1 + strlen("A dies. ") + strlen(killed) : 0u));
        CHECK(game.text_delay == on);
        game.party_killed = false;
    }
    /* VERTICAL MENU's prompt (2fd3:1047) is typed only while it is on,
     * which it leaves as it was. */
    for (int on = 0; on < 2; ++on) {
        reset("\r");
        game.text_delay = on;
        typed = 0;
        CHECK(RUN(COK_ECL_VERTICAL_MENU, COK_ECL_VAR, 0x01, 0x4b, COK_ECL_STRING, 2, 0x04, 0x20,
                  COK_ECL_BYTE, 1, COK_ECL_STRING, 1, 0x0c) == COK_ECL_OK);
        CHECK(LOGGED("list: AB;item: C;"));
        CHECK(typed == (on ? 2u : 0u) && game.text_delay == on);
    }
    static const char *const destroyed = "The monsters rejoice for the party has been destroyed";
    for (int fight = 0; fight < 2; ++fight) {
        reset("\r");
        member(fight ? "A" : "N")->record[0xe7] = fight ? 0 : 0x80;
        if (fight) monster("GOBLIN", 0, 0, 0);
        game.text_delay = false;
        delay_at_setup = true;
        typed = 0;
        CHECK(combat(fight ? COK_COMBAT_LOST : COK_COMBAT_UNPORTED) == COK_ECL_OK);
        if (!fight) CHECK(delay_at_setup); /* no battle set up */
        CHECK(game.party_killed && LOGGED(destroyed));
        CHECK(typed == (fight ? strlen(destroyed) : 0) && game.text_delay);
        game.party_killed = false;
    }
    reset("\r\rEN");
    member("A");
    member("N")->record[0xe7] = 0x80;
    game.party.members[1]->record[0xe8] = 2;
    monster("GOBLIN", 0, 0, 0);
    game.pool.coins[4] = 1000;
    game.text_delay = true;
    typed = 0;
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_OK && LOGGED("print: N takes and hides his share.;"));
    CHECK(!delay_at_setup && game.text_delay);
    CHECK(typed == strlen("N takes and hides his share.") +
                       strlen("There is still treasure left.  ") +
                       strlen("Do you want to go back and claim your treasure?"));
    /* The battle's end (3995:004b) runs before the flag is set (0297): a
     * silence (0x15) lost there, its handler run, says "is silenced" at
     * once (6346:1883 in the panel). */
    reset("\rE");
    cok_character *a = member("A");
    CHECK(cok_character_add_effect(a, 0x15, 0, 0, true) != NULL);
    monster("GOBLIN", 0, 0, 0);
    game.effects.say = adventure_say;
    game.effects.context = &game;
    game.text_delay = false;
    typed = 0;
    may_use = a;
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_OK);
    may_use = NULL;
    game.effects.say = say;
    game.effects.context = &s;
    CHECK(LOGGED("print: is silenced;") && typed == 0 && game.text_delay);
    /* In the demonstration the end of combat stops before 351b:1b00: with
     * no battle, the flag stays as it was. */
    reset("");
    member("A");
    game.demo = true;
    game.text_delay = false;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK && !game.text_delay);
    game.demo = false;
}

/* 351b:118c: the treasure menu, Take, Pool, Share and Detect. */
static void test_treasure_menu(void)
{
    /* Items and money: Take offers both; Money lists jewelry first and
     * asks how much, at most the pool's. */
    reset("\rTM\r5\r\033ITEN");
    cok_character *a = member("A");
    game.vm.character = a->record;
    item(a, 0x12, 0, 60);
    game.pool.coins[5] = 3;
    game.pool.coins[6] = 4;
    uint8_t loot[COK_ITEM_SIZE] = {0};
    loot[0x2e] = loot[0x31] = 0x11;
    put_word(loot + 0x37, 75);
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: View Take Pool Share Exit;menu: Money Items Exit;item: Jewelry 4;"
                 "item: Gems 3;choice: J;menu: How much Jewelry  will you take? ;input: 4;"
                 "item: Gems 3;"));
    CHECK(word(a->record + 0xeb + 12) == 4 && word(a->record + 0xeb + 10) == 0);
    /* Items, then: the pick goes to the end of the selected character's. */
    CHECK(LOGGED("item: Broad Sword ;choice: Broad Sword ;"));
    CHECK(a->item_count == 2 && a->items[1][0x2e] == 0x11 && a->record[0x142] == 2);
    /* Exit with gems left: asked, and No leaves. */
    CHECK(LOGGED("print: There is still treasure left.  ;print: Do you want to go back and "
                 "claim your treasure?;menu: ~Yes ~No;"));
    CHECK(game.pool.item_count == 0);
    /* Yes goes back to the menu; Pool and Share empty the pool. */
    reset("\rEYPSE");
    a = member("A");
    cok_character *b = member("B");
    game.pool.coins[5] = 3;
    put_word(a->record + 0xeb + 10, 2);
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: ~Yes ~No;menu: View Take Pool Share Exit;menu: View Take Pool Share "
                 "Exit;menu: View Pool Exit;"));
    CHECK(word(a->record + 0xeb + 10) == 3 && word(b->record + 0xeb + 10) == 2);
    /* Gems alone: Take goes straight to them, "How Many". */
    reset("\rT\r2\rE");
    a = member("A");
    game.vm.character = a->record;
    game.pool.coins[5] = 2;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: How Many Gems  will you take? ;input: 2;"));
    /* At most the pool's low word. */
    reset("\rT\r9\r\033EN");
    a = member("A");
    game.vm.character = a->record;
    game.pool.coins[5] = 0x10003;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("item: Gems 65539;choice: G;menu: How Many Gems  will you take? ;input: 3;"));
    CHECK(game.pool.coins[5] == 0x10000 && word(a->record + 0xeb + 10) == 3);
    /* Items alone: Take lists them; one that would overload stays, said
     * so. */
    reset("\rTT\033EN");
    a = member("A");
    game.vm.character = a->record;
    loot[0x37] = 0xff;
    loot[0x38] = 0x7f;
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: View Take Pool Exit;item: Broad Sword ;choice: Broad Sword ;print: "
                 "OverLoaded;item: Broad Sword ;"));
    CHECK(a->item_count == 0);
    /* Detect, with items and a Detect Magic memorized by one who can act. */
    reset("\rDTEN");
    a = member("A");
    game.vm.character = a->record;
    a->record[0x1e + 3] = 5;
    loot[0x37] = 1;
    loot[0x38] = 0;
    loot[0x32] = 1;
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: View Take Pool Detect Exit;"));
    CHECK(LOGGED("item: * Broad Sword ;"));
    CHECK(a->record[0x1e + 3] == 0x85 && !LOGGED("casts"));
    /* Not without items. */
    reset("\rEN");
    a = member("A");
    game.vm.character = a->record;
    a->record[0x1e] = 5;
    game.pool.coins[0] = 1;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: View Take Pool Share Exit;"));
    reset("\rEN");
    a = member("A");
    game.vm.character = a->record;
    a->record[0x1e] = 0x4d;
    a->record[0x189] = 0;
    member("B");
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: View Take Pool Exit;"));
    /* View in treasure: Drop puts the money in the pool. */
    reset("\rVd\r9\r\033\033EN");
    a = member("A");
    game.vm.character = a->record;
    put_word(a->record + 0xeb + 2, 20);
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(game.pool.coins[1] == 9 && word(a->record + 0xeb + 2) == 11);
}

/* Count the times text appears in the log. */
static int logged_times(const char *text)
{
    int n = 0;
    for (const char *p = strstr(s.log, text); p != NULL; p = strstr(p + 1, text)) ++n;
    return n;
}

/* A pool of more items than a list shows: each is named, 255 rows. */
static void test_long_list(void)
{
    reset("\rTT\033EN");
    cok_character *a = member("A");
    game.vm.character = a->record;
    uint8_t loot[COK_ITEM_SIZE] = {0};
    loot[0x2e] = loot[0x31] = 0x11;
    put_word(loot + 0x37, 1);
    for (int i = 0; i < 300; ++i) CHECK(cok_pool_insert(&game.pool, 0, loot));
    game.pool.items[299][0x31] = 0x12;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(a->item_count == 1 && logged_times("item: Broad Sword ;") == 2 * 255);
    CHECK(!LOGGED("item: Long Sword ;"));
}

/* 351b:185f, 36d0:034c: weapons lost in combat go back to their owners. */
static void test_weapons_back(void)
{
    reset("\rE");
    cok_character *a = member("A"), *full = member("F");
    for (int i = 0; i < 16; ++i) item(full, 0x12, 0, 1);
    CHECK(cok_character_stats(full, &cok_rules_champions, &game.item_types, s.log, sizeof s.log));
    s.log[0] = '\0';
    game.lost_weapons = calloc(2, sizeof *game.lost_weapons);
    CHECK(game.lost_weapons != NULL);
    game.lost_weapon_count = 2;
    game.lost_weapons[0].item[0x2e] = game.lost_weapons[0].item[0x31] = 0x11;
    game.lost_weapons[0].owner = a->record;
    game.lost_weapons[1].item[0x2e] = 0x12;
    game.lost_weapons[1].owner = full->record;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(a->item_count == 1 && a->items[0][0x2e] == 0x11 && a->record[0x142] == 1);
    CHECK(full->item_count == 16 && LOGGED("print: OverLoaded;"));
    CHECK(game.lost_weapons == NULL && game.lost_weapon_count == 0);
    /* A weapon whose owner is gone cannot go back. */
    reset("\rE");
    member("A");
    game.lost_weapons = calloc(1, sizeof *game.lost_weapons);
    CHECK(game.lost_weapons != NULL);
    game.lost_weapon_count = 1;
    game.lost_weapons[0].owner = (uint8_t *)&game;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_UNDEFINED);
    CHECK(game.lost_weapons == NULL);
}

/* View's Trade from the treasure menu: Escape at the first coin list tests
 * a byte of the stack (see sheet.h), which loading the treasure's picture
 * zero-fills; a View, Yes or Take leaves it set. */
static void test_trade_byte(void)
{
    static const struct {
        const char *keys;
        bool battle, loaded;
        int picks;               /* "Trade to?" asked, 0 for a stop */
    } cases[] = {
        /* After a battle, which frees the picture: zero, so Escape asks
         * for another partner, Exit leaves. */
        {"\rVTS\033EEEN", true, false, 2},
        {"\rVTS\033EEEN", true, true, 2},
        /* Without one, the picture loaded: zero too. */
        {"\rVTS\033EEEN", false, false, 2},
        /* With the treasure's picture already loaded: zero, as DOSBox-X
         * showed a camp's kept picture. */
        {"\rVTS\033EEEN", false, true, 2},
        /* A View before: set, Escape leaves Trade. */
        {"\rVEVTS\033EEN", true, false, 1},
        /* Pool, Share and a pick leave it as it was. */
        {"\rPS\001PVTS\033EEEN", true, false, 2},
        /* Yes to go back: set. */
        {"\rEYVTS\033EEN", true, false, 1},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        reset(cases[i].keys);
        cok_character *a = member("A");
        member("B");
        put_word(a->record + 0xeb + 8, 5);
        game.vm.character = a->record;
        if (cases[i].battle) monster("GOBLIN", 0, 0, 0);
        if (cases[i].loaded) cok_adventure_load_picture(&game, 0x3c);
        else cok_adventure_free_picture(&game);
        uint8_t loot[COK_ITEM_SIZE] = {0};
        loot[0x2e] = loot[0x31] = 0x11;
        CHECK(cok_pool_insert(&game.pool, 0, loot));
        cok_ecl_status status = combat(cases[i].battle ? COK_COMBAT_WON : COK_COMBAT_UNPORTED);
        CHECK(LOGGED("print: Knight;item: Steel "));
        if (cases[i].picks == 0) {
            CHECK(status == COK_ECL_UNDEFINED && logged_times("menu: Select Exit;") == 1);
            continue;
        }
        CHECK(status == COK_ECL_OK && s.at == s.length && game.pool.item_count == 0);
        CHECK(logged_times("menu: Select Exit;") == cases[i].picks);
    }
    /* Take, after the items: set (the low byte of the data segment), so
     * Escape leaves Trade. */
    reset("\rTTVTS\033EE");
    cok_character *a = member("A");
    put_word(a->record + 0xeb + 8, 5);
    game.vm.character = a->record;
    monster("GOBLIN", 0, 0, 0);
    uint8_t loot[COK_ITEM_SIZE] = {0};
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(combat(COK_COMBAT_WON) == COK_ECL_OK && LOGGED("item: Steel "));
    CHECK(s.at == s.length && logged_times("menu: Select Exit;") == 1);
}

/* Death Knights' may-train (dkk 65cd:38c7): a class of level 1-17 with
 * the experience its row needs for the next level, below its race's
 * highest level (DS:82d4); the first class that may decides; a paladin's
 * row 10 (65cd:382c); a knight of no order and a race past the table read
 * what the port does not hold. */
static void test_may_train(void)
{
    const cok_rules *R = &cok_rules_death_knights;
    const cok_character_layout *L = R->character;
    uint8_t c[COK_CHARACTER_MAX] = {0};
    bool may = true;
    int32_t need;
    cok_field_set8(L, c, COK_FIELD_RACE, 6);
    cok_field_set8(L, c, COK_FIELD_KNIGHT_ORDER, 1);
    cok_field_set8_at(L, c, COK_FIELD_CLASS_LEVEL, 7, 5);
    CHECK(cok_train_experience(R, 3, 6, &need) && need > 0);
    cok_field_set32(L, c, COK_FIELD_EXPERIENCE, (uint32_t)need - 1);
    CHECK(cok_treasure_may_train(R, c, &may) && !may);
    cok_field_set32(L, c, COK_FIELD_EXPERIENCE, (uint32_t)need);
    CHECK(cok_treasure_may_train(R, c, &may) && may);
    /* Race 6's highest knight level is 14: a knight of 14 may not. */
    CHECK(cok_data_u8_at2(R->data, COK_DATA_LEVEL_LIMITS, 6, 7) == 14);
    cok_field_set8_at(L, c, COK_FIELD_CLASS_LEVEL, 7, 14);
    cok_field_set32(L, c, COK_FIELD_EXPERIENCE, 0x7fffffff);
    CHECK(cok_treasure_may_train(R, c, &may) && !may);
    /* Race 0's highest knight level is 0. */
    cok_field_set8_at(L, c, COK_FIELD_CLASS_LEVEL, 7, 5);
    cok_field_set8(L, c, COK_FIELD_RACE, 0);
    CHECK(cok_treasure_may_train(R, c, &may) && !may);
    /* A paladin (class 3) by row 10. */
    memset(c, 0, sizeof c);
    cok_field_set8(L, c, COK_FIELD_RACE, 6);
    cok_field_set8_at(L, c, COK_FIELD_CLASS_LEVEL, 3, 2);
    CHECK(cok_train_experience(R, 10, 3, &need) && need > 0);
    cok_field_set32(L, c, COK_FIELD_EXPERIENCE, (uint32_t)need);
    CHECK(cok_treasure_may_train(R, c, &may) && may);
    cok_field_set32(L, c, COK_FIELD_EXPERIENCE, (uint32_t)need - 1);
    CHECK(cok_treasure_may_train(R, c, &may) && !may);
    /* Level 18 and up never; a knight of no order, a monster's race 7: not
     * held. */
    cok_field_set8_at(L, c, COK_FIELD_CLASS_LEVEL, 3, 18);
    cok_field_set32(L, c, COK_FIELD_EXPERIENCE, 0x7fffffff);
    CHECK(cok_treasure_may_train(R, c, &may) && !may);
    memset(c, 0, sizeof c);
    cok_field_set8(L, c, COK_FIELD_RACE, 6);
    cok_field_set8_at(L, c, COK_FIELD_CLASS_LEVEL, 7, 12);
    CHECK(!cok_treasure_may_train(R, c, &may));
    cok_field_set8(L, c, COK_FIELD_KNIGHT_ORDER, 2);
    cok_field_set8(L, c, COK_FIELD_RACE, 7);
    CHECK(!cok_treasure_may_train(R, c, &may));
    /* A knight of no order after a class with a row: 382c's [bp-2] keeps
     * the cleric's row (0, deity 0), as nothing else is called in 38c7's
     * loop; a druid alone (class 1) has none before it: not held. */
    memset(c, 0, sizeof c);
    cok_field_set8(L, c, COK_FIELD_RACE, 6);
    uint8_t top = cok_data_u8_at2(R->data, COK_DATA_LEVEL_LIMITS, 6, 0);
    CHECK(top > 0 && top < 0x12);
    cok_field_set8_at(L, c, COK_FIELD_CLASS_LEVEL, 0, top); /* at its limit: may not */
    cok_field_set8_at(L, c, COK_FIELD_CLASS_LEVEL, 7, 5);
    CHECK(cok_train_experience(R, 0, 6, &need) && need > 0);
    cok_field_set32(L, c, COK_FIELD_EXPERIENCE, (uint32_t)need);
    CHECK(cok_treasure_may_train(R, c, &may) && may);
    cok_field_set32(L, c, COK_FIELD_EXPERIENCE, (uint32_t)need - 1);
    CHECK(cok_treasure_may_train(R, c, &may) && !may);
    memset(c, 0, sizeof c);
    cok_field_set8(L, c, COK_FIELD_RACE, 6);
    cok_field_set8_at(L, c, COK_FIELD_CLASS_LEVEL, 1, 5);
    CHECK(!cok_treasure_may_train(R, c, &may));
}

/* Death Knights' treasure (the treasure section; dkk 3632:1933, 28d2,
 * 3a37:0eed, 3948:000e, 3b89:033b), on a game of its own. */

/* A party member of Death Knights' layout: a fighter of level 1 that can
 * act, strength 18, its race 6 (a human). */
static cok_character *dk_member(const char *name)
{
    const cok_character_layout *L = cok_rules_death_knights.character;
    cok_character *c = calloc(1, sizeof *c);
    CHECK(c != NULL);
    uint8_t *r = c->record;
    r[0] = (uint8_t)strlen(name);
    memcpy(r + 1, name, strlen(name));
    cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
    cok_field_set8(L, r, COK_FIELD_CLASS, 2);
    cok_field_set8(L, r, COK_FIELD_RACE, 6);
    cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, 2, 1);
    for (int i = 0; i < 6; ++i) cok_field_set8_at(L, r, COK_FIELD_SCORE, i, 10);
    cok_field_set8_at(L, r, COK_FIELD_SCORE, COK_SCORE_STRENGTH, 18);
    CHECK(cok_party_add(&game.party, &cok_rules_death_knights, c));
    cok_ecl_add_var(&game.vm, COK_VAR_PARTY_SIZE, 1);
    return c;
}

/* An item with a count: type, name part, count, weight. */
static void counted_item(uint8_t it[COK_ITEM_SIZE], uint8_t type, uint8_t count, uint16_t weight)
{
    memset(it, 0, COK_ITEM_SIZE);
    it[0x2e] = it[0x31] = type;
    it[0x39] = count;
    put_word(it + 0x37, weight);
}

static void test_dk_table(void)
{
    /* ITEM0 record 1 at startup: entry 76 (a Ring of Protection +1), 1-96
     * from the record, the rest and 0 none. */
    static const uint8_t ring[COK_ITEM_ENTRY] = {0x3b, 0x6f, 0x31, 0x2e, 0x01, 0x01, 0x00, 0x06, 0x00,
                                                 0x01, 0x00, 0x00, 0x88, 0x13, 0x00, 0x00, 0x00};
    CHECK(memcmp(game.item_table[76], ring, sizeof ring) == 0);
    CHECK(game.item_table[1][0] == 0x05 && game.item_table[96][0] != 0xff);
    for (size_t id = 97; id < COK_ITEM_ENTRIES; ++id) CHECK(game.item_table[id][0] == 0xff);
    CHECK(game.item_table[0][0] == 0xff);
}

static void test_dk_treasure_items(void)
{
    /* TREASURE ITEMS 500 2 3 : 1 76 200: the coins added to the pool's
     * steel, gems and jewelry; the items of 1 and 76 first, the last
     * first; 200 (0xff) none. */
    reset("");
    game.pool.coins[4] = 10;
    uint8_t old[COK_ITEM_SIZE] = {0};
    CHECK(cok_pool_insert(&game.pool, 0, old));
    CHECK(RUN(0x27, 2, 0xf4, 1, 0, 2, 0, 3, 0, 3, 0, 1, 0, 76, 0, 200) == COK_ECL_OK);
    CHECK(game.pool.coins[4] == 510 && game.pool.coins[5] == 2 && game.pool.coins[6] == 3);
    CHECK(game.pool.coins[0] == 0 && game.pool.item_count == 3);
    CHECK(memcmp(game.pool.items[0] + 0x2e, game.item_table[76], COK_ITEM_ENTRY) == 0 &&
          memcmp(game.pool.items[1] + 0x2e, game.item_table[1], COK_ITEM_ENTRY) == 0);
    for (size_t i = 0; i < 0x2e; ++i) CHECK(game.pool.items[0][i] == 0);
    CHECK(LOGGED("treasure: 510 Steel, 2 Gems, 3 Jewelry;treasure: item Ring ;"));
    /* The variables' header: a word over two bytes. */
    reset("");
    game.vm.mem7c00[0x379] = 0x34;
    game.vm.mem7c00[0x37a] = 0x12;
    CHECK(RUN(0x27, 3, 0x79, 0x7f, 0, 0, 0, 0, 0, 0) == COK_ECL_OK);
    CHECK(game.pool.coins[4] == 0x1234 && game.pool.item_count == 0);
    /* Id 0 reads before the table. */
    reset("");
    CHECK(RUN(0x27, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0) == COK_ECL_UNDEFINED);
}

static void test_dk_stock(void)
{
    /* STOCK 9: shop 1 (DS:0008's 1, DS:0010's 15): the pool's items gone,
     * then ids DS:0018-0026, the last first, shown (+0x35 & 0xf8); then the
     * shop (3b89:06f3), which Escape leaves, putting the mode back. */
    reset("\x1b");
    uint8_t old[COK_ITEM_SIZE] = {0};
    CHECK(cok_pool_insert(&game.pool, 0, old));
    CHECK(RUN(0x3c, 0, 9) == COK_ECL_OK && game.vm.mode == 4 && s.at == s.length);
    CHECK(LOGGED("shop: prices at 0;menu: Buy View Pool Appraise Exit;"));
    CHECK(game.pool.item_count == 15);
    uint8_t expect[COK_ITEM_ENTRY];
    memcpy(expect, game.item_table[0x29], sizeof expect);
    expect[0x35 - 0x2e] &= 0xf8;
    CHECK(memcmp(game.pool.items[0] + 0x2e, expect, sizeof expect) == 0);
    CHECK(memcmp(game.pool.items[14] + 0x2e, game.item_table[1], 7) == 0);
    for (size_t i = 0; i < game.pool.item_count; ++i) CHECK((game.pool.items[i][0x35] & 7) == 0);
    /* Shop 8: 30 items from DS:003f. */
    reset("\x1b");
    CHECK(RUN(0x3c, 0, 8) == COK_ECL_OK && game.pool.item_count == 30);
    for (size_t i = 0; i < game.pool.item_count; ++i) CHECK((game.pool.items[i][0x35] & 7) == 0);
    CHECK(game.pool.items[29][0x2e] == game.item_table[3][0]);
}

static void test_dk_take(void)
{
    /* An item with a count joins those of its kind once taken (580d:1be6),
     * and with 16 items one that would join is taken (580d:2a0a). */
    reset("");
    cok_character *a = dk_member("A");
    game.vm.character = a->record;
    uint8_t arrows[COK_ITEM_SIZE], other[COK_ITEM_SIZE];
    counted_item(arrows, 0x1e, 10, 1);
    CHECK(cok_character_insert_item(a, 0, arrows));
    for (int i = 0; i < 15; ++i) {
        counted_item(other, 0x12, 0, 1);
        other[0x32] = (uint8_t)i;
        CHECK(cok_character_insert_item(a, a->item_count, other));
    }
    bool failed = true;
    counted_item(arrows, 0x1e, 5, 1);
    CHECK(cok_treasure_take_item(&game, arrows, &failed) && !failed);
    /* The one taken, last, holds the others it joined. */
    CHECK(a->item_count == 16 && a->items[15][0x2e] == 0x1e && a->items[15][0x39] == 15 &&
          a->items[0][0x2e] == 0x12);
    counted_item(other, 0x0c, 5, 1);
    CHECK(cok_treasure_take_item(&game, other, &failed) && failed && a->item_count == 16);
    CHECK(LOGGED("print: Overloaded;"));
    /* Too heavy, joining or not. */
    counted_item(arrows, 0x1e, 5, 0x7fff);
    CHECK(cok_treasure_take_item(&game, arrows, &failed) && failed);
    /* With no items, the join's pointer is the stack's. */
    reset("");
    cok_character *b = dk_member("B");
    game.vm.character = b->record;
    counted_item(arrows, 0x1e, 5, 1);
    CHECK(!cok_treasure_take_item(&game, arrows, &failed) &&
          game.vm.status == COK_ECL_UNDEFINED);
    reset("");
    b = dk_member("B");
    game.vm.character = b->record;
    counted_item(other, 0x12, 0, 1);
    CHECK(cok_treasure_take_item(&game, other, &failed) && !failed && b->item_count == 1);
}

static void test_dk_menu(void)
{
    /* The treasure menu from its first item: Enter is View; its words, the
     * Yes/No from No; PgUp in Take does nothing (Champions' takes items);
     * Escape leaves Take. */
    reset("\rT\x01I\033\033\r");
    cok_character *a = dk_member("A");
    game.vm.character = a->record;
    game.selected = 3;
    game.pool.coins[4] = 7;
    uint8_t loot[COK_ITEM_SIZE];
    counted_item(loot, 0x12, 0, 1);
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: View Take Pool Share Exit;menu: Money Items Exit;menu: Money Items "
                 "Exit;menu: View Take Pool Share Exit;print: there is still treasure left. ;"
                 "print: do you want to go back and claim your treasure?;menu: ;choice: N;"));
    /* Enter on the Yes/No's No left: the pool's items freed after. */
    CHECK(a->item_count == 0 && !LOGGED("choice: Long Sword") && game.pool.item_count == 0 &&
          !game.input_ended);
    /* The treasure menu's own selection, Take, again after Take's menu
     * (which starts at Money). */
    reset("\r\x01M\r\033\r\033\033\r");
    a = dk_member("A");
    game.vm.character = a->record;
    game.pool.coins[4] = 7;
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: View Take Pool Share Exit;menu: Money Items Exit;menu: View Take Pool "
                 "Share Exit;menu: Money Items Exit;menu: View Take Pool Share Exit;print: there "
                 "is still"));
    /* Take's menu from Money: Enter takes money. */
    reset("\rT\r\r7\r\033\033");
    a = dk_member("A");
    game.vm.character = a->record;
    game.selected = 3;
    game.pool.coins[4] = 7;
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("menu: Money Items Exit;item: Steel 7;choice: S;menu: How much Steel  will "
                 "you take? ;input: 7;"));
    CHECK(cok_field_u16_at(cok_rules_death_knights.character, a->record, COK_FIELD_COINS, 4) == 7);
}

/* The treasure's menus and lists by index (dkk 6a69:0f1b, 1b82). */
/* Whether row 24 shows anything. */
static bool row24_drawn(void)
{
    const cok_picture *p = &game.screen;
    size_t row = (size_t)p->units * 4;
    for (size_t i = 192 * row; i < 200 * row; ++i)
        if (p->pixels[i] != 0) return true;
    return false;
}

static void test_dk_results_key(void)
{
    /* The results' key (3a37:09b7's end: one 6a69:0f1b over DS:c120 as the
     * menu before left it): Space and letters but its P are read past,
     * Enter ends it; before any menu (the image's zeros) the line shows. */
    reset(" b\r");
    cok_character *a = dk_member("A");
    game.vm.character = a->record;
    game.pointer.items_known = false;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK && s.at == s.length && !game.input_ended);
    CHECK(LOGGED("menu: Press button or enter to continue;") && row24_drawn());
    /* After a menu whose items start past 0 (a combat menu with no Move)
     * it shows nothing; Enter (0x0d, no item's) still ends it. */
    reset("\r");
    a = dk_member("A");
    game.vm.character = a->record;
    game.pointer.items_known = true;
    game.pointer.item_count = 2;
    game.pointer.items[0] = 1;
    game.pointer.items[1] = 2;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK && s.at == s.length && !game.input_ended);
    CHECK(!row24_drawn());
    /* A menu by index records its items there. */
    reset("\r");
    game.pointer.items_known = false;
    CHECK(cok_camp_ask(&game, "", 13, true) == 'Y' && game.pointer.items_known &&
          game.pointer.item_count == 2 && game.pointer.items[0] == 0 && game.pointer.items[1] == 1);
}

static void test_dk_indexed(void)
{
    /* Take's items (3a37:0c26): a space is read past (Champions' list
     * leaves on it), Enter takes the row. */
    reset("\rT \r");
    cok_character *a = dk_member("A");
    game.vm.character = a->record;
    uint8_t loot[COK_ITEM_SIZE];
    counted_item(loot, 0x12, 0, 1);
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(a->item_count == 1 && game.pool.item_count == 0 && LOGGED("choice: Long Sword"));
    /* Its money (5c72:0ac4): a space is read past (Champions' takes it as
     * Select), Escape picks none and leaves the list, DS:c0f8 set. */
    reset("\rT \033");
    a = dk_member("A");
    game.vm.character = a->record;
    game.pool.coins[4] = 7;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("item: Steel 7;") && !LOGGED("How much") && game.pool.coins[4] == 7 &&
          game.menu_special);
    /* Exit, the second item (index 1, the list's own past last 1), picks
     * none: Right and Enter. */
    reset("\rT\x01\x4d\r");
    a = dk_member("A");
    game.vm.character = a->record;
    game.pool.coins[4] = 7;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("item: Steel 7;") && !LOGGED("How much") && !game.menu_special);
    /* The treasure menu: a space is read past (Champions' returns it), so
     * the Enter after it is View on the first item; Take's Escape and the
     * menu's leave as Exit. */
    reset(" \033\033\r");
    a = dk_member("A");
    game.vm.character = a->record;
    game.pool.coins[4] = 7;
    CHECK(combat(COK_COMBAT_UNPORTED) == COK_ECL_OK);
    CHECK(LOGGED("print: there is still treasure left. ;"));
}

/* The ECL's menus where the menus go by index (dkk 3632:1068, 11fd, 1b5f,
 * 1b9e), on the game opened here: the result stored in 0x4b01. */
#define DK_VERTICAL(...)                                                                           \
    RUN(COK_ECL_VERTICAL_MENU, COK_ECL_VAR, 0x01, 0x4b, COK_ECL_STRING, 1, 0x40, COK_ECL_BYTE, 6,  \
        COK_ECL_STRING, 1, 0x04, COK_ECL_STRING, 1, 0x08, COK_ECL_STRING, 1, 0x0c,                 \
        COK_ECL_STRING, 1, 0x10, COK_ECL_STRING, 1, 0x14, COK_ECL_STRING, 1, 0x18)
#define DK_HORIZONTAL()                                                                            \
    RUN(COK_ECL_HORIZONTAL_MENU, COK_ECL_VAR, 0x01, 0x4b, COK_ECL_BYTE, 2, COK_ECL_STRING, 1,      \
        0x04, COK_ECL_STRING, 1, 0x08)

static void test_dk_ecl_menus(void)
{
    uint16_t *result = &game.vm.mem4b00[0x01];
    /* VERTICAL MENU: 6 rows, 5 shown from row 0x12: "Select Next", Down
     * moves, Enter or S picks; Escape picks none, and the row it was on is
     * stored all the same; Next is index 1 (00cb(1), last 1), which picks
     * as Select does, while PgDn pages. */
    static const struct {
        const char *keys;
        uint8_t stored;
    } vertical[] = {
        {"\r", 0}, {"\x01\x50s", 1}, {"\x1b", 0}, {"\x01\x50\x1b", 1}, {"N", 0},
        {"\x01\x51\r", 1}, {"\x01\x50\x01\x51\r", 2}, {" \x01\x45", 0},
    };
    for (size_t i = 0; i < sizeof vertical / sizeof vertical[0]; ++i) {
        reset(vertical[i].keys);
        game.selected = 2; /* DS:c0f7 1 first */
        *result = 0xee;
        CHECK(DK_VERTICAL() == COK_ECL_OK && s.at == s.length && !game.input_ended);
        CHECK((*result & 0xff) == vertical[i].stored && LOGGED("list: P;item: A;"));
    }
    /* HORIZONTAL MENU: Escape reads on (where it picks no one too); a
     * special key picks a character only off mode 3 with 0x4cf7 at 1
     * (Down: the next member), and reads on; Space is read past; B by its
     * letter. */
    reset("\x1b \x01\x50\r");
    cok_character *a = dk_member("A"), *b = dk_member("B");
    game.vm.character = a->record;
    *result = 0xee;
    cok_ecl_set_var(&game.vm, COK_VAR_OVERLAND, 1);
    CHECK(DK_HORIZONTAL() == COK_ECL_OK && s.at == s.length && (*result & 0xff) == 0);
    CHECK(game.vm.character == b->record && LOGGED("menu: ~A ~B;choice: 0;"));
    for (int mode = 3; mode <= 4; ++mode) {
        reset("\x1b\x01\x50" "b");
        a = dk_member("A");
        dk_member("B");
        game.vm.character = a->record;
        game.vm.mode = (uint8_t)mode;
        cok_ecl_set_var(&game.vm, COK_VAR_OVERLAND, mode == 3 ? 1 : 0);
        CHECK(DK_HORIZONTAL() == COK_ECL_OK && s.at == s.length && (*result & 0xff) == 1);
        CHECK(game.vm.character == a->record);
    }
    /* PRESS KEY: Escape takes it, but where a special key picks, which
     * reads on. */
    reset("\x1b");
    CHECK(RUN(0x1d) == COK_ECL_OK && s.at == 1 && !game.input_ended);
    reset("\x1b");
    cok_ecl_set_var(&game.vm, COK_VAR_OVERLAND, 1);
    RUN(0x1d);
    CHECK(game.input_ended);
    /* YES NO: no keypad: 6 moves to No (4 back), 2 and special keys are read
     * past; = for Yes. */
    static const struct {
        const char *keys;
        bool yes;
    } yes_no[] = {{"6\r", false}, {"64\r", true}, {"2\x01\x50\x1b\r", true}, {"n", false}};
    for (size_t i = 0; i < sizeof yes_no / sizeof yes_no[0]; ++i) {
        reset(yes_no[i].keys);
        CHECK(RUN(0x22) == COK_ECL_OK && s.at == s.length && !game.input_ended);
        CHECK(game.vm.flags[0] == yes_no[i].yes && game.vm.flags[1] == !yes_no[i].yes);
    }
}

static void test_dk_vault(const char *dir)
{
    /* COMBAT with var 0x4d00 1: the vault of the game loaded last (VAULTQ)
     * into the pool, its items after; Pool, then Exit writes the pool to
     * TMPVAULT.DAT. */
    const cok_character_layout *L = cok_rules_death_knights.character;
    reset("PE");
    snprintf(game.save_dir, sizeof game.save_dir, "%s", dir);
    game.vault_letter = 'Q';
    game.vault_temp = false;
    char path[600];
    snprintf(path, sizeof path, "%s/VAULTQ.DAT", dir);
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    uint8_t file[12 + COK_ITEM_SIZE] = {100, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0};
    file[12 + 0x2e] = file[12 + 0x31] = 0x12;
    file[12 + 0x2a] = 0x55; /* a pointer, cleared */
    CHECK(fwrite(file, 1, sizeof file, f) == sizeof file);
    fclose(f);
    cok_character *a = dk_member("A");
    game.vm.character = a->record;
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 6, 4);
    uint8_t loot[COK_ITEM_SIZE];
    counted_item(loot, 0x11, 0, 1);
    CHECK(cok_pool_insert(&game.pool, 0, loot));
    CHECK(cok_character_insert_item(a, 0, loot)); /* Items offered */
    cok_ecl_set_var(&game.vm, COK_VAR_VAULT, 1);
    game.selected = 2;
    CHECK(RUN(COK_ECL_COMBAT) == COK_ECL_OK);
    /* Its own selection, the one before kept. */
    CHECK(cok_ecl_var(&game.vm, COK_VAR_VAULT) == 0 && game.vault_temp && game.selected == 2);
    CHECK(LOGGED("print: bank of gargath;menu: View Take Pool Money Items Exit;menu: View Take "
                 "Pool Items Exit;"));
    snprintf(path, sizeof path, "%s/TMPVAULT.DAT", dir);
    f = fopen(path, "rb");
    CHECK(f != NULL);
    uint8_t back[sizeof file + 1];
    CHECK(fread(back, 1, sizeof back, f) == sizeof file);
    fclose(f);
    file[12 + 0x2a] = 0;
    file[8] = 4; /* the jewelry pooled */
    CHECK(memcmp(back, file, sizeof file) == 0);
    /* The temporary vault next time; Money deposits the selected's coins,
     * steel first, at most what it has; Take takes them back. */
    reset("M\r3\r\033E");
    snprintf(game.save_dir, sizeof game.save_dir, "%s", dir);
    a = dk_member("A");
    game.vm.character = a->record;
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 4, 5);
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 5, 1);
    cok_ecl_set_var(&game.vm, COK_VAR_VAULT, 1);
    CHECK(RUN(COK_ECL_COMBAT) == COK_ECL_OK);
    CHECK(LOGGED("item: Steel            5;item: Gems             1;choice: S;menu: How much "
                 "Steel will you deposit? ;input: 3;"));
    CHECK(game.pool.coins[4] == 103 && game.pool.coins[6] == 4 && game.pool.item_count == 1);
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 4) == 2);
    /* Without a vault: steel a hundred times the savings (0x4c33). View
     * (580d:0c66 in mode 7): Deposit for the money; Escape back. */
    reset("V\033E");
    snprintf(game.save_dir, sizeof game.save_dir, "%s", dir);
    game.vault_temp = false;
    game.vault_letter = 'Z';
    a = dk_member("A");
    game.vm.character = a->record;
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 4, 5);
    cok_ecl_set_var(&game.vm, COK_VAR_SAVINGS, 7);
    cok_ecl_set_var(&game.vm, COK_VAR_VAULT, 1);
    CHECK(RUN(COK_ECL_COMBAT) == COK_ECL_OK);
    CHECK(game.pool.coins[4] == 700 && LOGGED("menu: Trade Deposit Exit;"));
    /* Escape is Exit, DS:c0f8 cleared (3948:0182); Money's list
     * (580d:26d0): Escape deposits nothing. */
    reset("M\033\033");
    snprintf(game.save_dir, sizeof game.save_dir, "%s", dir);
    a = dk_member("A");
    game.vm.character = a->record;
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 4, 5);
    cok_ecl_set_var(&game.vm, COK_VAR_VAULT, 1);
    game.menu_special = true;
    CHECK(RUN(COK_ECL_COMBAT) == COK_ECL_OK);
    CHECK(!game.menu_special && game.vault_temp && !LOGGED("How much") &&
          cok_field_u16_at(L, a->record, COK_FIELD_COINS, 4) == 5 && s.at == s.length);
    game.save_dir[0] = '\0';
}

static void test_dk_add_ep(void)
{
    /* ADD EP 0 1000: "congratulations..." and the name; may-train set. */
    const cok_rules *R = &cok_rules_death_knights;
    const cok_character_layout *L = R->character;
    reset("");
    cok_character *a = dk_member("A");
    game.vm.character = a->record;
    int32_t need;
    CHECK(cok_train_experience(R, 2, 2, &need) && need > 0 && need <= 0xffff);
    CHECK(RUN(COK_ECL_ADD_EP, 0, 0, 2, (uint8_t)need, (uint8_t)(need >> 8)) == COK_ECL_OK);
    CHECK(LOGGED("print: congratulations...A gains experience!;"));
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == (uint32_t)need &&
          cok_field_u8(L, a->record, COK_FIELD_MAY_TRAIN) == 1);
    /* One who cannot act: no words, nothing. */
    reset("");
    a = dk_member("A");
    game.vm.character = a->record;
    cok_field_set8(L, a->record, COK_FIELD_ACTIVE, 0);
    CHECK(RUN(COK_ECL_ADD_EP, 0, 0, 0, 100) == COK_ECL_OK && s.log[0] == '\0');
    /* The party: its words cut to 40; one with no class that cannot act is
     * passed over before the division (Champions' divides by zero). */
    reset("");
    a = dk_member("A");
    cok_character *b = dk_member("B");
    cok_field_set8(L, b->record, COK_FIELD_ACTIVE, 0);
    cok_field_set8_at(L, b->record, COK_FIELD_CLASS_LEVEL, 2, 0);
    CHECK(RUN(COK_ECL_ADD_EP, 0, 1, 0, 100) == COK_ECL_OK);
    CHECK(LOGGED("print: Congratulations the party gains experien;"));
    CHECK(cok_field_u32(L, a->record, COK_FIELD_EXPERIENCE) == 100 &&
          cok_field_u32(L, b->record, COK_FIELD_EXPERIENCE) == 0 &&
          cok_field_u8(L, a->record, COK_FIELD_MAY_TRAIN) == 0);
}

/* Pool, Share and ROB over Death Knights' three kinds of coin (dkk
 * 5c72:03b9, 04dc; 3c1e:1a00). */
static void test_dk_coins(void)
{
    const cok_character_layout *L = cok_rules_death_knights.character;
    reset("");
    cok_character *a = dk_member("A"), *b = dk_member("B"), *c = dk_member("C");
    cok_field_set8(L, c->record, COK_FIELD_NPC, 0x80);
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 4, 10);
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 5, 3);
    cok_field_set16_at(L, b->record, COK_FIELD_COINS, 6, 4);
    cok_field_set16_at(L, c->record, COK_FIELD_COINS, 4, 9);
    cok_field_set16(L, a->record, COK_FIELD_WEIGHT, 20);
    cok_field_set16(L, b->record, COK_FIELD_WEIGHT, 4);
    cok_field_set16(L, c->record, COK_FIELD_WEIGHT, 9);
    /* Pool: A's and B's, not the NPC's; the weight lightened. */
    cok_pool_gather(&game);
    CHECK(game.pool.coins[4] == 10 && game.pool.coins[5] == 3 && game.pool.coins[6] == 4 &&
          game.pool.coins[0] == 0 && cok_field_u16(L, a->record, COK_FIELD_WEIGHT) == 7);
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 4) == 0 &&
          cok_field_u16_at(L, c->record, COK_FIELD_COINS, 4) == 9);
    /* Share: two counted, jewelry first; the coin over to the first. */
    CHECK(cok_pool_share(&game));
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 4) == 5 &&
          cok_field_u16_at(L, b->record, COK_FIELD_COINS, 4) == 5 &&
          cok_field_u16_at(L, a->record, COK_FIELD_COINS, 5) == 2 &&
          cok_field_u16_at(L, b->record, COK_FIELD_COINS, 5) == 1 &&
          cok_field_u16_at(L, a->record, COK_FIELD_COINS, 6) == 2 &&
          cok_field_u16_at(L, b->record, COK_FIELD_COINS, 6) == 2);
    CHECK(game.pool.coins[4] == 0 && game.pool.coins[5] == 0 && game.pool.coins[6] == 0 &&
          cok_field_u16_at(L, c->record, COK_FIELD_COINS, 4) == 9);
    /* ROB 0 50 0 (ECL1 block 34's dragon): half of the selected's coins,
     * truncated. */
    game.vm.character = a->record;
    cok_field_set16_at(L, a->record, COK_FIELD_COINS, 5, 7);
    CHECK(RUN(COK_ECL_ROB, 0, 0, 0, 50, 0, 0) == COK_ECL_OK);
    CHECK(cok_field_u16_at(L, a->record, COK_FIELD_COINS, 4) == 2 &&
          cok_field_u16_at(L, a->record, COK_FIELD_COINS, 5) == 3 &&
          cok_field_u16_at(L, a->record, COK_FIELD_COINS, 6) == 1 &&
          cok_field_u16_at(L, b->record, COK_FIELD_COINS, 4) == 5);
}

/* DAMAGE's rules on a copy of Champions' descriptor (Death Knights' saving
 * throw is not ported yet): bit 4 not in the bonus (0x0f), and a save made
 * halves the damage. */
static cok_rules damage_rules;

static unsigned damaged(uint8_t mask, bool halves, uint32_t seed, uint8_t *taken)
{
    damage_rules = cok_rules_champions;
    damage_rules.treasure.damage_bonus = mask;
    damage_rules.treasure.damage_halves = halves;
    damage_rules.treasure.damage_key = "key";
    game.rules = &damage_rules;
    game.vm.rules = &damage_rules;
    game.effects.rules = &damage_rules;
    reset("\r\r");
    cok_character *a = member("A");
    a->record[0x197] = 100;
    a->record[0x188] = 0;
    a->record[0xd0] = 18; /* the first saving throw's number */
    game.vm.character = a->record;
    game.vm.seed = seed;
    /* DAMAGE 0x90 0 0 20 0x81: the selected character, throw type 0, bit 4. */
    cok_ecl_status status = RUN(COK_ECL_DAMAGE, 0, 0x90, 0, 0, 0, 0, 0, 20, 0, 0x81);
    *taken = (uint8_t)(100 - a->record[0x197]);
    game.rules = &cok_rules_champions;
    game.vm.rules = &cok_rules_champions;
    game.effects.rules = &cok_rules_champions;
    return status;
}

static void test_dk_damage(void)
{
    unsigned full_dk = 0, half = 0, full_cok = 0;
    for (uint32_t seed = 1; seed <= 200; ++seed) {
        uint8_t taken;
        CHECK(damaged(0x0f, true, seed, &taken) == COK_ECL_OK && (taken == 20 || taken == 10));
        if (taken == 20) ++full_dk; else ++half;
        CHECK(damaged(0x1f, false, seed, &taken) == COK_ECL_OK && taken == 20);
        CHECK(damaged(0x1f, true, seed, &taken) == COK_ECL_OK && (taken == 20 || taken == 10));
        if (taken == 20) ++full_cok;
    }
    /* Without bit 4's 16 in the bonus the save fails far more often. */
    CHECK(half > 0 && full_dk > 2 * full_cok + 10);
}

static void test_death_knights(void)
{
    struct stat st;
    if (stat("DKKAssets/ITEM0.DAX", &st) != 0) {
        puts("treasure: DKKAssets not found; Death Knights' tests skipped");
        return;
    }
    test_dk_damage();
    cok_adventure_close(&game);
    cok_keyboard keys = {scripted, &s, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_line, .unported = unported,
                                 .battlefield = battlefield, .flush = counted,
                                 .delay = delayed, .context = &s};
    CHECK(cok_adventure_open(&game, &cok_rules_death_knights, "DKKAssets", &keys, &hooks));
    test_dk_table();
    test_dk_coins();
    test_dk_treasure_items();
    test_dk_stock();
    test_dk_take();
    test_dk_menu();
    test_dk_indexed();
    test_dk_results_key();
    test_dk_ecl_menus();
    char dir[512];
    CHECK(test_temp_dir(dir, sizeof dir, "treasure") != NULL);
    test_dk_vault(dir);
    char path[600];
    snprintf(path, sizeof path, "%s/VAULTQ.DAT", dir);
    remove(path);
    snprintf(path, sizeof path, "%s/TMPVAULT.DAT", dir);
    remove(path);
    rmdir(dir);
    test_dk_add_ep();
}

int main(void)
{
    test_may_train();
    open_game();
    test_tables();
    test_generator();
    test_treasure_opcode();
    test_tree();
    test_gather();
    test_pool();
    test_experience();
    test_loot();
    test_award();
    test_after_combat();
    test_shares();
    test_text_delay();
    test_treasure_menu();
    test_long_list();
    test_weapons_back();
    test_trade_byte();
    test_death_knights();
    cok_adventure_close(&game);
    puts("treasure tests passed");
    return 0;
}
