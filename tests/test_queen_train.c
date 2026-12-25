/* The Dark Queen of Krynn's silent training (66e5:1a90, over 6be8:0022:
 * src/queen_train.h's queen_train_silently) on characters of the shipped
 * saved game, the game opened on DQKAssets/ (skipped without): it trains
 * every class that can, whatever the hall, and puts the hall's variable
 * (0x30) and the debug state back. The camp's Train and Knight new Order are
 * checked against the original by tools/dosbox/checks/dqk_train.py and
 * tests/test_dark_queen.py. */
#include "adventure.h"
#include "queen.h"
#include "queen_levels.h"
#include "queen_train.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static const cok_rules *const R = &cok_rules_dark_queen;
static cok_adventure game;

static int32_t experience(const uint8_t *c)
{
    return (int32_t)((uint32_t)c[0x44] | (uint32_t)c[0x45] << 8 | (uint32_t)c[0x46] << 16 |
                     (uint32_t)c[0x47] << 24);
}

/* The character of the saved game at index, with this experience. */
static void saved(size_t index, int32_t xp, cok_character *c)
{
    static uint8_t data[8192];
    FILE *f = fopen("DQKAssets/SAVE/SAVGAMA.QSV", "rb");
    CHECK(f != NULL);
    size_t n = fread(data, 1, sizeof data, f);
    fclose(f);
    size_t at = 0x40f, used = 0;
    char error[300];
    for (size_t i = 0; i <= index; ++i) {
        at += used;
        CHECK(cok_character_from_bytes(c, R, data + at, n - at, 0, &used, error, sizeof error));
        if (i < index) cok_character_free(c);
    }
    for (int k = 0; k < 4; ++k) c->record[0x44 + k] = (uint8_t)((uint32_t)xp >> (8 * k));
}

/* No class of c is left that its experience takes up a level in. */
static void nothing_left(const cok_character *c)
{
    const uint8_t *r = c->record;
    char error[300];
    for (unsigned k = 0; k < 7; ++k) {
        unsigned level = r[0xa5 + k];
        if (level == 0) continue;
        bool top;
        if (k == 1 && r[0x19a] == 3)
            top = level >= 0x28;
        else if (k == 1 && (r[0x19a] == 2 || r[0x19a] == 4))
            top = level >= 0x12;
        else
            top = cok_data_held(R->data, 0x17dc + (long)(r[0x58] | r[0x59] << 8) * 7 + (long)k) <= level;
        int32_t need;
        CHECK(cok_queen_experience(R, r, level + 1, k, &need, error, sizeof error));
        CHECK(top || need <= 0 || need > experience(r));
    }
}

static void test_silent(void)
{
    /* Roark 'Croaker' (a dwarf fighter and thief, index 4) with a million
     * and one: both classes train in the hall of knights alone (0x40),
     * which is put back, with the debug state (anywhere) as it was; the
     * experience is not held below the level after's. */
    cok_character roark;
    saved(4, 1000001, &roark);
    uint8_t before[7];
    memcpy(before, roark.record + 0xa5, 7);
    cok_ecl_store(&game.vm, 0x30, 0x40);
    queen_set_train_anywhere(&game, true);
    CHECK(queen_train_silently(&game, &roark));
    CHECK(cok_ecl_load_var(&game.vm, 0x30) == 0x40 && queen_train_anywhere(&game));
    CHECK(experience(roark.record) == 1000001);
    unsigned grew = 0;
    for (unsigned k = 0; k < 7; ++k) {
        CHECK(roark.record[0xa5 + k] >= before[k]);
        grew += roark.record[0xa5 + k] > before[k];
    }
    CHECK(grew >= 1);
    nothing_left(&roark);
    CHECK(roark.record[0xcd] == 0);
    /* Again: nothing more, nothing changed. */
    uint8_t levels[7];
    memcpy(levels, roark.record + 0xa5, 7);
    queen_set_train_anywhere(&game, false);
    CHECK(queen_train_silently(&game, &roark));
    CHECK(memcmp(levels, roark.record + 0xa5, 7) == 0 && !queen_train_anywhere(&game));
    cok_character_free(&roark);
}

/* A mage of level 2 trained to 3 silently gets the spells its order has at
 * level 3 (6be8:06b3, 06db-06fb, 07ae-07bb): the bytes +0x15a and +0x15b of
 * the known spells' bits or'ed with DS:68bc's: the White Robes' 0x10 and 0x03,
 * the others' (Red and Black) 0xe0 and 0x02. */
static void test_mage_spells(void)
{
    static const struct { uint8_t order, a, b; } expected[] = {{1, 0x10, 0x03}, {2, 0xe0, 0x02}};
    for (size_t i = 0; i < sizeof expected / sizeof *expected; ++i) {
        cok_character mage;
        saved(1, 0, &mage);
        uint8_t *r = mage.record;
        memset(r + 0xa5, 0, 7);
        r[0xa5 + 5] = 2;
        r[0xaa] = 2;
        r[0x19d] = expected[i].order;
        r[0x15a] = r[0x15b] = 0;
        int32_t need;
        char error[300];
        CHECK(cok_queen_experience(R, r, 3, 5, &need, error, sizeof error));
        for (int k = 0; k < 4; ++k) r[0x44 + k] = (uint8_t)((uint32_t)need >> (8 * k));
        CHECK(queen_train_silently(&game, &mage));
        CHECK(r[0xaa] == 3);
        CHECK(r[0x15a] == expected[i].a && r[0x15b] == expected[i].b);
        cok_character_free(&mage);
    }
}

/* The scripted keys of the tests that ask (part 48a): "\x01" is the 0 of an extended key, so a down arrow is "\x01P";
 * the strings are split where an escape meets a hex digit. Keys past the end read -1 (the run stops where it asks). */
static const char *typed_keys;
static size_t typed_at;
static int typed(void *context)
{
    (void)context;
    if (typed_keys[typed_at] == '\0') return -1;
    char c = typed_keys[typed_at++];
    return c == 1 ? 0 : (unsigned char)c;
}

/* The log of the run (kind: text;): the list's headings and rows are logged (its prompt and title are not). */
static char logged[8192];
static void log_text(cok_adventure *g, const char *kind, const char *text, void *context)
{
    (void)g;
    (void)context;
    size_t used = strlen(logged);
    snprintf(logged + used, sizeof logged - used, "%s: %s;", kind, text);
}

/* The bits of the known spells (+0x157-+0x166) set in c. */
static unsigned known_bits(const cok_character *c)
{
    unsigned n = 0;
    for (unsigned i = 0; i < 16; ++i)
        for (unsigned b = 0; b < 8; ++b) n += (c->record[0x157 + i] >> b) & 1;
    return n;
}

/* One non-silent training (queen_train) of c with keys, from seed, in hall 0x7f; the run's result. */
static bool train_with(cok_character *c, const char *keys, uint32_t seed)
{
    typed_keys = keys;
    typed_at = 0;
    logged[0] = '\0';
    game.vm.seed = seed;
    cok_ecl_store(&game.vm, 0x30, 0x7f);
    bool nothing = false;
    return queen_train(&game, c, false, &nothing);
}

/* A mage's new spell in training (6be8:05fb-06a6, 849a:0cf9's list, part 48a). TIMASALIN (index 1, 400000): Escape asks
 * again, then a down arrow twice and Return picks the third row's spell (0xd3 to 0xf3 at +0x161; the hit points 61 to 62,
 * level 9, may train 0). CINDER (2, 350000): Return picks the first row (+0x15a 0xef to 0xff, 78 to 79). Every spell known:
 * nothing asked. BALTHIR, a ranger of 8 with no spell known: nothing asked (the ranger's list is empty). Keys running out
 * in the list stop with false and nothing set. */
static void test_learn(void)
{
    cok_character tim, cinder, all, balthir, short_keys;
    saved(1, 400000, &tim);
    uint8_t before[0x19e];
    memcpy(before, tim.record, sizeof before);
    unsigned bits_before = known_bits(&tim);
    CHECK(tim.record[0x89] == 61);
    CHECK(train_with(&tim, "y\x1b" "e\x01P\x01P\r", 0x3039));
    CHECK(tim.record[0x89] == 62);
    CHECK(tim.record[0x161] == 0xf3);
    for (unsigned i = 0; i < 16; ++i) if (0x157 + i != 0x161) CHECK(tim.record[0x157 + i] == before[0x157 + i]);
    CHECK(known_bits(&tim) == bits_before + 1);
    CHECK(tim.record[0xaa] == 9 && tim.record[0xcd] == 0 && game.vm.seed == 0x5c0869b4);
    CHECK(strstr(logged, "heading: 3rd Level") != NULL && strstr(logged, "item: \tFumble") != NULL);
    cok_character_free(&tim);
    /* Asked again on the same row: Down, Escape, then Down and Return is Fumble too. */
    saved(1, 400000, &tim);
    CHECK(train_with(&tim, "y\x01P\x1b\x01P\r", 0x3039));
    CHECK(tim.record[0x161] == 0xf3 && known_bits(&tim) == bits_before + 1 && game.vm.seed == 0x5c0869b4);
    cok_character_free(&tim);
    saved(2, 350000, &cinder);
    CHECK(cinder.record[0x89] == 78);
    CHECK(train_with(&cinder, "y\r", 0x5c0869b4));
    CHECK(cinder.record[0x15a] == 0xff && cinder.record[0x89] == 79 && game.vm.seed == 0x6a61c4e3);
    CHECK(strstr(logged, "item: \t") != NULL);
    cok_character_free(&cinder);
    /* Every spell of the lists known: nothing is asked. */
    saved(2, 350000, &all);
    memset(all.record + 0x157, 0xff, 16);
    uint8_t known[16];
    memcpy(known, all.record + 0x157, 16);
    CHECK(train_with(&all, "y", 0x3039));
    CHECK(memcmp(known, all.record + 0x157, 16) == 0 && strstr(logged, "heading:") == NULL);
    cok_character_free(&all);
    /* A ranger of 8 to 9 with no spell known (BALTHIR, 225001): one 'y' and nothing more. */
    saved(3, 225001, &balthir);
    balthir.record[0xa9] = 8;
    memset(balthir.record + 0x157, 0, 16);
    CHECK(balthir.record[0x89] == 106);
    CHECK(train_with(&balthir, "y", 0x6a61c4e3));
    CHECK(balthir.record[0xa9] == 9 && balthir.record[0x89] == 111 && game.vm.seed == 0x44bac876);
    CHECK(strstr(logged, "heading:") == NULL);
    cok_character_free(&balthir);
    /* A fighter's training (Roark, a fighter and thief, 1000001) asks nothing but the 'y'. */
    cok_character roark;
    saved(4, 1000001, &roark);
    CHECK(train_with(&roark, "y", 0x3039) && typed_at == 1 && strstr(logged, "heading:") == NULL);
    cok_character_free(&roark);
    /* A mage whose other classes go up alone (TIMASALIN, the mage's level made 12, 800000: cleric and fighter 9 to 10) is asked nothing. */
    cok_character other;
    saved(1, 800000, &other);
    other.record[0xaa] = 12;
    CHECK(train_with(&other, "y", 0x3039) && strstr(logged, "heading:") == NULL);
    CHECK(other.record[0xa5] == 10 && other.record[0xa7] == 10 && other.record[0xaa] == 12);
    cok_character_free(&other);
    /* The keys run out in the list: false, no bit set, the hit points as they were. */
    saved(1, 400000, &short_keys);
    uint8_t hit_before = short_keys.record[0x89];
    unsigned bits_short = known_bits(&short_keys);
    CHECK(train_with(&short_keys, "y", 0x3039) == false);
    CHECK(short_keys.record[0x89] == hit_before && known_bits(&short_keys) == bits_short);
    cok_character_free(&short_keys);
}

int main(void)
{
    struct stat st;
    if (stat("DQKAssets/SAVE/SAVGAMA.QSV", &st) != 0) {
        puts("queen train: no DQKAssets/SAVE/SAVGAMA.QSV; silent training not checked");
        return 0;
    }
    cok_keyboard keys = {typed, NULL, NULL, NULL};
    cok_adventure_hooks hooks = {.log = log_text, .context = NULL};
    CHECK(cok_adventure_open(&game, R, "DQKAssets", &keys, &hooks));
    test_silent();
    test_mage_spells();
    test_learn();
    cok_adventure_close(&game);
    puts("queen train tests passed");
    return 0;
}
