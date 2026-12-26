/* Run an ECL block on the adventure screen without a display: keys come
 * from the command line, text and menus go to standard output, and the
 * screen can be saved as a BMP whenever the game waits for a key. */
#include "adventure.h"
#include "arena.h"
#include "config.h"
#include "dark_queen.h"
#include "queen.h"
#include "crt.h"
#include "keyscript.h"
#include "setup.h"
#include "sound.h"
#include "start.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct {
    cok_key_script keys;
    /* Keys typed ahead (\[...\]), waiting in the keyboard's buffer, and the
     * scan code owed after one of them read as 0, or -1. */
    cok_keystroke buffer[COK_KEYS_BUFFERED];
    size_t buffered;
    int owed;
    const char *shots;    /* Directory for BMPs, or NULL. */
    unsigned shot;
    const char *map;      /* File for each battle's map, or NULL. */
    bool trace;
    cok_adventure *game;
    /* --wav: the sound rendered as the game's time passes (its delays and
     * the script's \pN. pauses; key reads take none), to a WAV file. */
    cok_sound *sound;
    FILE *wav;
    const char *wav_path;
    uint64_t ms, frames;
    bool calls; /* --sound-calls */
    /* The text screen while startup shows it (11c7:031a), or NULL. */
    cok_crt *crt;
    /* The machine's mouse driver and joystick (--mouse, --joystick), which
     * the keys' \m and \j move: the stick's counts and buttons; a click's
     * buttons, which come up once the game has read it (tapped). */
    bool mouse, stick;
    uint16_t stick_x, stick_y;
    uint8_t stick_buttons;
    bool tap, tapped;
    bool fresh;           /* moved in a wait of the game's: its next read may take it */
    bool ended;           /* The keys ran out where the game polls them. */
    cok_game_port port;
    /* --battle-polls' file, and --escape-at's round and turn. */
    FILE *polls;
    /* --reads' folder and the reads made so far. */
    const char *reads;
    unsigned read;
    enum { ESCAPE_NONE, ESCAPE_GIVEN, ESCAPE_WAITS, ESCAPE_READ } escape;
    unsigned escape_round, escape_turn;
} player;

/* --vars: the variable area's cells (0x4b00-0x4eff; Dark Queen's
 * 0x0001-0x0400), each the game's variable_bytes, little-endian. */
static void save_vars(const cok_adventure *game, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        perror(path);
        return;
    }
    size_t width = cok_game_rules(game)->ecl.variable_bytes;
    for (size_t i = 0; i < 0x400; ++i) {
        uint8_t b[2] = {(uint8_t)game->vm.mem4b00[i], (uint8_t)(game->vm.mem4b00[i] >> 8)};
        fwrite(b, 1, width, f);
    }
    fclose(f);
}

/* --icons: the combat icons' table (Dark Queen's DS:b17d), one line per slot 0-0x25 and image
 * 0-1: "slot image hex" (the record, header included), "-" for an empty slot. */
static void save_icons(const cok_adventure *game, const char *path)
{
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        perror(path);
        return;
    }
    for (unsigned slot = 0; slot < 0x26; ++slot)
        for (unsigned image = 0; image < 2; ++image) {
            const uint8_t *record;
            size_t size;
            if (!queen_icon(game, slot, image, &record, &size)) {
                fprintf(stderr, "--icons: %s has no combat icons' table\n",
                        cok_game_rules(game)->text.name);
                fclose(f);
                return;
            }
            fprintf(f, "%u %u ", slot, image);
            if (record == NULL) fputs("-", f);
            for (size_t i = 0; record != NULL && i < size; ++i) fprintf(f, "%02x", record[i]);
            fputc('\n', f);
        }
    fclose(f);
}

/* --records: the party list's records, each as the file holds it (the
 * character's size, in list order: the party, then the monsters COMBAT
 * appended), then the monsters' count, the next icon slot and the undead
 * count (Dark Queen's DS:c6f1, DS:ad6b and DS:c2ed, a byte each). */
static void save_records(const cok_adventure *game, const char *path)
{
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        perror(path);
        return;
    }
    size_t size = cok_game_rules(game)->character->size;
    for (size_t i = 0; i < game->party.count; ++i)
        fwrite(cok_party_record(&game->party, i), 1, size, f);
    uint8_t trailer[3] = {game->monsters, game->icon_slot, game->undead};
    fwrite(trailer, 1, sizeof trailer, f);
    fclose(f);
}

/* --effects: each record's effect chain in list order (the party, then the monsters), one line a
 * record: its index, then each node in chain order as id,minutes,value,flag in hex (the flag is
 * the node's on-remove byte, 0 or 1); a record with none is its index alone. */
static void save_effects(const cok_adventure *game, const char *path)
{
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        perror(path);
        return;
    }
    for (size_t i = 0; i < game->party.count; ++i) {
        fprintf(f, "%zu", i);
        for (const cok_effect *e = game->party.members[i]->effects; e != NULL; e = e->next)
            fprintf(f, " %02x,%x,%x,%x", e->id, e->duration, e->value, e->on_remove ? 1 : 0);
        fputc('\n', f);
    }
    fclose(f);
}

/* --blocks: each party record's combat block (cok_combat_record, read in the game's
 * layout: the block's 0x18 bytes, the named ones at their offsets and the rest 0), in
 * list order, as --records lists the records. Only a game with a combat block
 * (rules.h's cok_combat_block: Dark Queen's, 59c7:0f7b) has one. */
static void save_blocks(const cok_adventure *game, const char *path)
{
    const cok_combat_block *B = cok_game_rules(game)->combat.combat_block;
    if (B == NULL) {
        fprintf(stderr, "--blocks: %s has no combat block\n", cok_game_rules(game)->text.name);
        return;
    }
    FILE *f = fopen(path, "wb");
    if (f == NULL) {
        perror(path);
        return;
    }
    for (size_t i = 0; i < game->party.count; ++i) {
        const cok_combat_record *cr = game->party.members[i]->combat;
        uint8_t block[0x18] = {0};
        if (cr != NULL) {
            block[B->spell] = cr->spell;
            block[B->facing] = cr->facing;
            block[B->not_party] = cr->not_party;
            block[B->in_battle] = cr->in_battle;
            block[B->may_cast] = cr->may_cast;
            block[B->may_use] = cr->may_use;
            block[B->initiative] = (uint8_t)cr->initiative;
            block[B->initiative_high] = cr->initiative < 0 ? 0xff : 0;
            block[B->attack_slot] = cr->attack_slot;
            block[B->movement] = cr->movement;
            block[B->attacked] = cr->attacked;
            block[B->guarding] = cr->guarding;
            block[B->dying] = cr->dying;
            block[B->hits] = cr->hits;
            block[B->forced] = cr->forced;
            block[B->turns] = cr->turns;
            block[B->turning] = cr->turning;
            block[B->pattern] = cr->pattern;
            block[B->fleeing] = cr->fleeing;
            /* The target (a pointer in the original): its party index plus 1, 0 for none, 0xff for
             * one that is not in the party (dqk_fight's normal_block says the same of the original's). */
            const uint8_t *t = cr->target;
            size_t at = t == NULL ? 0 : cok_party_index(&game->party, t);
            block[B->target] = t == NULL ? 0 : at < game->party.count ? (uint8_t)(at + 1) : 0xff;
        }
        fwrite(block, 1, sizeof block, f);
    }
    fclose(f);
}

/* --turns: the turn list as the round's start left it (Dark Queen's DS:bd99 + 4n, 5045:0447):
 * a line "n index initiative" for each entry n (1 to 0x48) that is not empty, index the
 * record's place in the party list (--records' order) and initiative the combat record's
 * (cok_combat_record, signed), or "n index" with no initiative where the record is gone (after a
 * battle); the port's turn array, whichever game's battle ran. */
static void save_turns(const cok_adventure *game, const char *path)
{
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        perror(path);
        return;
    }
    for (unsigned n = 1; n <= COK_COMBATANTS; ++n) {
        const cok_character *c = game->combat.turn[n];
        if (c == NULL) continue;
        size_t index = 0;
        while (index < game->party.count && game->party.members[index] != c) ++index;
        /* After a battle (dark_queen.c's enemies_removed and 5922's frees), a monster removed from the
         * party is freed: not in the list, so its record is not read. A party member's combat block
         * is freed (NULL). Neither has an initiative: the line has none, and turns_agree says so. */
        if (index == game->party.count || c->combat == NULL) {
            fprintf(f, "%u %zu\n", n, index);
            continue;
        }
        fprintf(f, "%u %zu %d\n", n, index, (int)c->combat->initiative);
    }
    fclose(f);
}

/* --field: the battlefield as the run left it: RandSeed, the view's origin, the
 * header's cursor, cursor size and see-all (the map's +6, +7, +8) and the cells (50 by 25,
 * row by row, in hex). Where the battle stops before its placement, the origin is what
 * the setup left (zero until placement sets it). Then the occupants (50 by 25, row by row,
 * in hex, dqk 59c7:0330's table at DS:b7fd), and the combatants: a line "combatants N" and
 * N lines "n x y size" (the combatants 1 to N - 1: Dark Queen's DS:c3f1 + 6n, n below its
 * count DS:c3ef), then the bodies (a count, then a line each: see below). */
static void save_field(const cok_adventure *game, const char *path)
{
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        perror(path);
        return;
    }
    fprintf(f, "seed %08lx\n", (unsigned long)game->vm.seed);
    fprintf(f, "view %d %d\n", game->combat.view_x, game->combat.view_y);
    fprintf(f, "header %u %u %u\n", game->combat.cursor, game->combat.cursor_size,
            game->combat.see_all);
    for (int y = 0; y < COK_COMBAT_HEIGHT; ++y) {
        for (int x = 0; x < COK_COMBAT_WIDTH; ++x) fprintf(f, "%02x", game->combat.cells[y][x]);
        fputc('\n', f);
    }
    for (int y = 0; y < COK_COMBAT_HEIGHT; ++y) {
        for (int x = 0; x < COK_COMBAT_WIDTH; ++x)
            fprintf(f, "%02x", game->combat.occupant[y][x]);
        fputc('\n', f);
    }
    fprintf(f, "combatants %u\n", game->combat.count - 1u);
    for (unsigned n = 1; n < game->combat.count; ++n) {
        const cok_combatant *e = &game->combat.combatant[n];
        fprintf(f, "%u %d %d %u\n", n, e->x, e->y, e->size);
    }
    /* The bodies: a count, then k party index x y cell a line each (k from 1; the index is the
     * member's place in the party, -1 for none). */
    fprintf(f, "bodies %u\n", game->combat.bodies);
    for (unsigned k = 0; k < game->combat.bodies && k < COK_COMBAT_BODIES; ++k) {
        const cok_combat_body *b = &game->combat.body[k];
        int index = -1;
        for (size_t i = 0; i < game->party.count; ++i)
            if (game->party.members[i] == b->character) index = (int)i;
        fprintf(f, "%u %d %d %d %u\n", k + 1, index, b->x, b->y, b->cell);
    }
    fclose(f);
}

/* --state: the end of combat's flags the Dark Queen's checks read (DS:af3f, c7de, c7df, b1da,
 * b7a7), the experience's share (DS:ae4f), the pool's coins 4-6, the mode (DS:ae57), the flags
 * of the last COMPARE (vm->flags: =, <>, <, >, <=, >=), RandSeed and the selected member's
 * place (DS:ad67). One "name value" line each. */
static void save_state(cok_adventure *game, const char *path)
{
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        perror(path);
        return;
    }
    cok_dark_queen_end_state s = cok_dark_queen_end_state_of(game);
    fprintf(f, "mode %u\nseed %08lx\nflags", game->vm.mode, (unsigned long)game->vm.seed);
    for (int k = 0; k < 6; ++k) fprintf(f, " %d", game->vm.flags[k] ? 1 : 0);
    fprintf(f, "\nstanding %d\nfled %d\nmonsters %d\nout %u\nb7a7 %d\nshare %lu\n",
            s.standing, s.fled, s.monsters_present, s.out, s.b7a7, (unsigned long)s.share);
    /* The pool's steel, gems and jewelry (DS:b1db, b1df, b1e3: the coins 4-6). */
    fprintf(f, "pool %lu %lu %lu\n", (unsigned long)game->pool.coins[4],
            (unsigned long)game->pool.coins[5], (unsigned long)game->pool.coins[6]);
    /* The selected member's place in the party (DS:ad67), -1 for none. */
    size_t at = cok_party_index(&game->party, game->vm.character);
    fprintf(f, "selected %d\n", at < game->party.count ? (int)at : -1);
    fclose(f);
}

/* --facing: the party's facing (DS:c9f2) as the run left it, a digit (a new game's too, which no line of the log has). */
static void save_facing(const cok_adventure *game, const char *path)
{
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        perror(path);
        return;
    }
    fprintf(f, "%u\n", game->vm.direction);
    fclose(f);
}

/* --items: the pool's items, then each party record's, as their file bytes (the item record's
 * file_size bytes at file_at) in hex, an item a token of hex digits: a line "pool" with the pool's
 * items in order, then a line a record: its index, then its items in order. */
static void put_item(FILE *f, const uint8_t *item, size_t size)
{
    fputc(' ', f);
    for (size_t k = 0; k < size; ++k) fprintf(f, "%02x", item[k]);
}

static void save_items(const cok_adventure *game, const char *path)
{
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        perror(path);
        return;
    }
    const cok_rules_item_record *I = &cok_game_rules(game)->item_record;
    fputs("pool", f);
    for (size_t i = 0; i < game->pool.item_count; ++i)
        put_item(f, game->pool.items[i] + I->file_at, I->file_size);
    fputc('\n', f);
    for (size_t i = 0; i < game->party.count; ++i) {
        const cok_character *c = game->party.members[i];
        fprintf(f, "%zu", i);
        for (size_t k = 0; k < c->item_count; ++k)
            put_item(f, c->items[k] + I->file_at, I->file_size);
        fputc('\n', f);
    }
    fclose(f);
}

static void usage(const char *program)
{
    fprintf(stderr,
            "Usage: %s [options] ASSETS BLOCK\n"
            "       %s [options] --load SAVE ASSETS [BLOCK]\n"
            "       %s [options] --start-menu ASSETS\n"
            "Run ECL block BLOCK (as the game does on entering it) from the DAX files in\n"
            "ASSETS, printing its text, menus and choices.\n"
            "  --game NAME     the game whose files ASSETS holds: champions (the default)\n"
            "  --keys KEYS     keys to type; \\r Enter, \\e Escape, \\b Backspace,\n"
            "                  \\< \\> \\^ \\v the arrows, \\@X Alt and letter X, \\#HH the\n"
            "                  scan code HH (hex), \\\\ a backslash; \\k presses the next\n"
            "                  key while the party rests or the title waits; \\t lets\n"
            "                  the title's menu time out; \\[KEYS\\] types KEYS ahead,\n"
            "                  at once at the game's next wait (a delay or a poll) or key\n"
            "                  read, into the buffer, where a flush drops them (logged as\n"
            "                  flush:); \\wN. holds what follows back for N of the game's\n"
            "                  waits; \\mX,Y,B. clicks the mouse's buttons B at pixel X, Y\n"
            "                  (B left out: a move), \\hX,Y,N. then holds them there for N\n"
            "                  polls of the game's, \\jX,Y,B. puts the stick at counts X, Y\n"
            "                  with buttons B. In a battle the player's turns read them\n"
            "                  (3995:0573) unless --combat says otherwise\n"
            "  --start-menu    play the game from startup: the title, its menu, the start\n"
            "                  menu and the adventure, game after game\n"
            "  --woof          play as if started with Woof: Ctrl-D, Ctrl-Z and Ctrl-C\n"
            "                  work (the debug mode, DEBUG.TXT in --saves DIR); with\n"
            "                  --start-menu, start without the title\n"
            "  --play          then take adventure commands until the keys run out\n"
            "  --test-party N  add N (1-8) characters made up for testing, without saved\n"
            "                  games: fighters, clerics, mages and thieves of level 1\n"
            "  --party SAVE    add the characters of saved game SAVE (SAVGAMA.DAT) to the\n"
            "                  party, from the files beside it\n"
            "  --load SAVE     load saved game SAVE first; without BLOCK resume it where\n"
            "                  it was saved, only that block's load vector run at first\n"
            "                  (with BLOCK, the block is entered at once, all vectors)\n"
            "  --saves DIR     write saved games (camp's Save) to DIR; KRYNN.CFG there\n"
            "                  comes before the assets' and is where the setup writes\n"
            "  --import DIR    where a game that imports another's characters finds\n"
            "                  them (Death Knights' Champions party; default --saves)\n"
            "  --config FILE   KRYNN.CFG: read FILE, or with --start-menu write it there\n"
            "                  from the setup if it is missing\n"
            "  --combat HOW    without it, COMBAT's rounds have the computer play its\n"
            "                  turns (the monsters') while the player's read the keys,\n"
            "                  or with no --keys pass, which the party seldom survives;\n"
            "                  HOW decides the battle in place of its rounds: won (every\n"
            "                  monster against the party drops), fled (the party flees)\n"
            "                  or lost (the party dies); or play the rounds with gods,\n"
            "                  the original's Helm cheat (Alt-X) at each player's turn;\n"
            "                  melee, every turn attacking the nearest enemy it can\n"
            "                  reach; auto, the player's first turn pressing Alt-Q, which\n"
            "                  puts the whole party on Auto; or pass, every turn\n"
            "                  passing, the computer's too\n"
            "  --helm          play as if started with Helm, which lifts Area's Not Here\n"
            "                  and enables the Gods cheat (implied by --combat gods)\n"
            "  --combat-map FILE  write each battle's map and combatants to FILE as text\n"
            "  --ground FILE   draw the battle's ground from FILE (a line \"view X Y\", then 25\n"
            "                  lines of 50 terrain values in hex) with --ground-set NAME\n"
            "                  (dungcom1-6 or wildcom1, 2, 4, 5), as the combat screen is drawn\n"
            "  --seed N        start Turbo Pascal's Random from N (default 0)\n"
            "  --shots DIR     save DIR/NNN.bmp each time the game waits for a key, and\n"
            "                  when a battle has been set up\n"
            "  --screen FILE   save the final screen as FILE (BMP)\n",
            program, program, program);
    fputs("  --file N        ECL file 1-3 (default: the first holding BLOCK)\n"
          "  --vars FILE     save the variables 0x4b00-0x4eff (Dark Queen's\n"
          "                  0x0001-0x0400), a byte or word each, as FILE at the end\n"
          "  --icons FILE    save the combat icons' table (Dark Queen's), one line per slot\n"
          "                  (0-0x25) and image (0-1): \"slot image hex\" (\"-\" when empty)\n"
          "  --records FILE  save the party list's records (the character's size each,\n"
          "                  the monsters after the party), then the monsters' count, the\n"
          "                  next icon slot and the undead count, a byte each, as FILE\n"
          "                  at the end\n"
          "  --blocks FILE   save each party record's combat block (Dark Queen's 0x18\n"
          "                  bytes, the named ones at their offsets, the rest 0), in list order\n"
          "  --effects FILE  save each record's effect chain in list order: a line a record,\n"
          "                  its index, then each node as id,minutes,value,flag in hex\n"
          "  --turns FILE    save the turn list (Dark Queen's: n, the record's place in the\n"
          "                  list, its initiative) as the round's start left it\n"
          "  --state FILE    save the end of combat's flags (Dark Queen's DS:af3f, c7de, c7df,\n"
          "                  b1da, b7a7, the share DS:ae4f), the pool's coins 4-6, the mode,\n"
          "                  the COMPARE flags, RandSeed and the selected member's place\n"
          "  --facing FILE   save the party's facing\n"
          "  --items FILE    save the pool's items, then each party record's, as their file\n"
          "                  bytes in hex: a line \"pool\", then a line a record (its index,\n"
          "                  its items), an item a token of hex digits\n"
          "  --field FILE    save the battlefield as the run left it: RandSeed, the view's\n"
          "                  origin, the 50 by 25 cells and occupants in hex, the combatants\n"
          "  --battle-polls FILE  write a line at each poll for a key in a battle: the round\n"
          "                  (from 0), the turn (from 1) and RandSeed; Dark Queen's\n"
          "                  demonstration polls after each turn too\n"
          "  --reads DIR     write the state at each key read to DIR, not as the run left it: a\n"
          "                  line a read in reads.txt, and N.vars, N.records, N.state, N.effects\n"
          "                  and N.items (in a battle N.blocks and N.field) as the options have them\n"
          "  --escape-at R,T Escape typed in the battle's round R, turn T (as --battle-polls\n"
          "                  counts them; T 0 the first battle's setup), read at the next poll\n"
          "  --vector N      run only vector N (0-4) instead of entering the block\n"
          "  --start ADDR    run only from code address ADDR (hex)\n"
          "  --at X,Y,DIR    party position and facing (0, 2, 4 or 6)\n"
          "  --character FILE  add the character in FILE (CHRDATA1.SAV, BOB.WHO; Death\n"
          "                  Knights' CHRDATA1.GAM, BOB.PC; Dark Queen's ROLANDOF.QCH) to\n"
          "                  the party, with its other files beside it; up to 8, after\n"
          "                  --party's\n"
          "  --set ADDR=VAL  set a variable before running, in hex (repeatable)\n"
          "  --effect M,ID,MINUTES,VALUE  give party member M (1 the first) effect ID\n"
          "                  for MINUTES (0 for good) with VALUE, its handler run when\n"
          "                  it is removed, in hex, as a saved game's .SFX holds it\n"
          "                  (repeatable)\n",
          stderr);
    fputs("  --still         load only the first frame of each picture; Dark Queen's colours do not\n"
          "                  cycle in its waits either\n"
          "  --wav FILE      render the sound to FILE (16-bit mono WAV, 44,100 Hz) as\n"
          "                  the game's time passes: its delays and \\pN. in the keys\n"
          "                  (N hundredths of a second); key reads take none; a second\n"
          "                  more at the end\n"
          "  --display MODE  ega, tandy or cga, in place of KRYNN.CFG's (its first\n"
          "                  line; with --start-menu the setup asks without one, else\n"
          "                  the Tandy); --shots and --screen\n"
          "                  show CGA in its four colours\n"
          "  --sound DEVICE  with --wav, the sound device: tandy, adlib, speaker, off or\n"
          "                  blaster (the Sound Blaster's effects and the AdLib's music,\n"
          "                  Dark Queen only), in place of KRYNN.CFG's (the setup's, or\n"
          "                  the Tandy without one; for Dark Queen DQK.CFG's, or the Sound\n"
          "                  Blaster without one); without the title (a block, --load) the\n"
          "                  driver is installed first, as main does\n"
          "  --sound-calls   print the game's calls to the sound driver as call: lines\n"
          "                  (17e8's commands, its installs, the overlays' uninstalls,\n"
          "                  DAX reads, Ctrl-S, the title's music, quitting)\n"
          "  --trace         print each instruction's address and name\n"
          "  --mouse         the machine has a mouse driver, which \\m in the keys\n"
          "                  moves and clicks\n"
          "  --joystick      the machine has a joystick, which \\j in the keys moves\n"
          "  --input DEVICE  mouse, joystick or none, in place of KRYNN.CFG's (its\n"
          "                  third line: M, J, N)\n",
          stderr);
}

static void save(player *p, const char *path)
{
    size_t at;
    if (!cok_picture_cga_valid(&p->game->screen, &at)) {
        /* A port bug: a picture drawn on CGA mode's screen without its
         * colours. Stop rather than show it as one of the four. */
        fflush(stdout);
        fprintf(stderr, "%s: the screen holds a value above 3 at %zu,%zu in CGA mode\n", path,
                at % 320, at / 320);
        exit(1);
    }
    cok_image image = cok_picture_frame(&p->game->screen, 0);
    /* The mouse's cursor where its driver draws it. */
    static uint8_t pixels[320 * 200];
    if (image.width == 320 && image.height == 200 && !image.vga) {
        memcpy(pixels, image.pixels, 320 * 200 / 2);
        cok_mouse_draw(&p->game->mouse.driver, pixels, p->game->display == COK_DISPLAY_CGA);
        image.pixels = pixels;
    } else if (image.width == 320 && image.height == 200) {
        memcpy(pixels, image.pixels, sizeof pixels);
        cok_adventure_cursor(p->game, pixels); /* a game that draws its own */
        image.pixels = pixels;
    }
    cok_image_status status = cok_image_bmp(&image, path);
    if (status != COK_IMAGE_OK)
        fprintf(stderr, "%s: %s\n", path, cok_image_status_string(status));
}

/* The text screen, 640x200, as a BMP. */
static void save_crt(player *p, const char *path)
{
    static uint8_t pixels[COK_CRT_WIDTH * COK_CRT_HEIGHT / 2];
    cok_crt_render(p->crt, pixels);
    cok_image image = {.width = COK_CRT_WIDTH, .height = COK_CRT_HEIGHT, .pixels = pixels};
    cok_image_status status = cok_image_bmp(&image, path);
    if (status != COK_IMAGE_OK)
        fprintf(stderr, "%s: %s\n", path, cok_image_status_string(status));
}

/* The sound's time moves on by ms, the samples due written. */
static void advance(player *p, uint64_t ms)
{
    if (p->sound == NULL || p->wav_path == NULL) return;
    p->ms += ms;
    uint64_t due = p->ms * COK_SOUND_RATE / 1000;
    int16_t buffer[4096];
    uint8_t bytes[sizeof buffer];
    while (p->frames < due) {
        size_t n = due - p->frames < 4096 ? (size_t)(due - p->frames) : 4096;
        cok_sound_render(p->sound, buffer, n);
        for (size_t k = 0; k < n; ++k) {
            bytes[2 * k] = (uint8_t)buffer[k];
            bytes[2 * k + 1] = (uint8_t)((uint16_t)buffer[k] >> 8);
        }
        if (p->wav != NULL) fwrite(bytes, 2, n, p->wav);
        p->frames += n;
    }
}

static void put32(uint8_t *at, uint32_t v)
{
    for (int k = 0; k < 4; ++k) at[k] = (uint8_t)(v >> (8 * k));
}

/* A WAV header for frames 16-bit mono samples at COK_SOUND_RATE. */
static void wav_header(uint8_t header[44], uint64_t frames)
{
    uint32_t data = (uint32_t)(frames * 2);
    memcpy(header, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0", 24);
    put32(header + 4, 36 + data);
    put32(header + 24, COK_SOUND_RATE);
    put32(header + 28, COK_SOUND_RATE * 2);
    memcpy(header + 32, "\x02\0\x10\0data", 8);
    put32(header + 40, data);
}

/* The game's call to the sound driver. Dark Queen's calls wait where sound is
 * rendered (--wav): the sound's time moves on by each wait (54a3). */
static void sound(cok_adventure *game, cok_sound_call call, unsigned value, void *context)
{
    player *p = context;
    if (p->calls) {
        static const char *const names[] = {"command", "install", "overlay", "overlay end",
                                            "record", "ctrl-s", "music", "music end", "quit",
                                            "ctrl-u", "beep", "toggle", "music toggle"};
        if (call == COK_SOUND_COMMAND || (call == COK_SOUND_MUSIC && value != 0))
            printf("call: %s %u\n", names[call], value);
        else
            printf("call: %s\n", names[call]);
    }
    if (p->sound == NULL) return;
    if (p->wav_path != NULL && p->sound->queen_game) {
        unsigned ms;
        while ((ms = cok_sound_call_wait(p->sound, call, value)) > 0) advance(p, ms);
    } else {
        cok_sound_call_at(p->sound, call, value);
    }
    char text[100];
    if (call == COK_SOUND_MUSIC && (p->wav_path != NULL || p->calls) &&
        cok_sound_music_unported(p->sound, cok_game_rules(game), text, sizeof text))
        cok_adventure_log(game, "unported", text);
}

static unsigned clock_speed(cok_adventure *game, void *context)
{
    (void)game;
    player *p = context;
    return p->sound != NULL ? cok_sound_clock_speed(p->sound) : 1;
}

/* The run is over: the tail rendered, the header written. */
static int finish_wav(player *p)
{
    if (p->sound == NULL) return 0;
    advance(p, COK_SOUND_TAIL_MS);
    int result = 0;
    if (p->wav != NULL) {
        uint8_t header[44];
        wav_header(header, p->frames);
        if (fseek(p->wav, 0, SEEK_SET) != 0 || fwrite(header, 1, sizeof header, p->wav) != 44 ||
            fclose(p->wav) != 0) {
            perror(p->wav_path);
            result = 1;
        }
        p->wav = NULL;
    }
    if (p->sound->divide_error)
        fprintf(stderr, "sound: the music driver divided by too little (runtime error 200)\n");
    cok_sound_free(p->sound);
    free(p->sound);
    p->sound = NULL;
    return result;
}

/* Put a group of keys typed ahead in the buffer, if the script has one
 * due (now: at a key read). */
static void type_ahead(player *p, bool now)
{
    p->buffered += cok_key_script_ahead(&p->keys, now, p->buffer + p->buffered,
                                        COK_KEYS_BUFFERED - p->buffered);
}

/* A click's buttons up, once the game has read it. */
static void release(player *p)
{
    if (!p->tapped) return;
    p->tap = p->tapped = false;
    if (p->game != NULL) p->game->mouse.driver.buttons = 0;
}

/* \m or \j: the pointer to the pixel given, its buttons down; the stick's
 * counts and buttons. */
static void apply(player *p, const cok_device_event *e)
{
    if (e->kind == 'm' && p->game != NULL && p->mouse) {
        cok_mouse_driver *driver = &p->game->mouse.driver;
        driver->x = e->x > 319 ? 638 : e->x * 2;
        driver->y = e->y > 199 ? 199 : e->y;
        driver->buttons = e->buttons;
        p->tap = e->buttons != 0;
    } else if (e->kind == 'j' && p->stick) {
        p->stick_x = (uint16_t)e->x;
        p->stick_y = (uint16_t)e->y;
        p->stick_buttons = (uint8_t)e->buttons;
    }
}

/* The game port: the stick's counts, as \j left them. */
static bool stick_read(void *context, unsigned stick, uint16_t *x, uint16_t *y,
                       uint8_t *buttons)
{
    player *p = context;
    if (!p->stick || stick != 1) return false;
    *x = p->stick_x;
    *y = p->stick_y;
    *buttons = p->stick_buttons;
    return true;
}

/* --reads: the state as the game waits for its next key (not as the run left it): in reads.txt a line
 * a read (its number, the shot of it, the block, its address, the facing, the square and the round
 * and turn of a battle, 0 0 outside one), and beside it NUMBER.vars, .records,
 * .state, .effects and .items, and in a battle .blocks and .field, as the options of those names have them. */
static void save_read(player *p)
{
    const cok_adventure *game = p->game;
    if (p->reads == NULL || game == NULL) return;
    char path[4096];
    snprintf(path, sizeof path, "%s/reads.txt", p->reads);
    FILE *f = fopen(path, "a");
    if (f == NULL) {
        perror(path);
        return;
    }
    bool battle = game->combat_targets;
    fprintf(f, "%u %u %u %04x %u %d %d %u %u\n", p->read, p->shot, game->vm.block, game->vm.ip,
            game->vm.direction, game->vm.map_x, game->vm.map_y, battle ? game->effects.rolls.round : 0,
            battle ? game->combat.turn_index : 0);
    fclose(f);
    snprintf(path, sizeof path, "%s/%u.vars", p->reads, p->read);
    save_vars(game, path);
    snprintf(path, sizeof path, "%s/%u.records", p->reads, p->read);
    save_records(game, path);
    snprintf(path, sizeof path, "%s/%u.state", p->reads, p->read);
    save_state(p->game, path);
    snprintf(path, sizeof path, "%s/%u.effects", p->reads, p->read);
    save_effects(game, path);
    snprintf(path, sizeof path, "%s/%u.items", p->reads, p->read);
    save_items(game, path);
    if (battle) {
        snprintf(path, sizeof path, "%s/%u.blocks", p->reads, p->read);
        save_blocks(p->game, path);
        snprintf(path, sizeof path, "%s/%u.field", p->reads, p->read);
        save_field(game, path);
    }
    ++p->read;
}

/* The game polls the mouse or the stick in a loop: a click's buttons come
 * up (or stay down where a \h next in the keys holds them), and a \m or \j
 * next in the keys comes; the keys' end ends the run. */
static void stick_wait(void *context, unsigned ms)
{
    (void)ms;
    player *p = context;
    if (p->tapped && p->game != NULL && cok_key_script_hold(&p->keys)) {
        cok_device_event e = p->keys.event;
        e.kind = 'm';
        e.buttons = p->game->mouse.driver.buttons;
        apply(p, &e);
        return;
    }
    bool released = p->tapped;
    release(p);
    if (cok_key_script_device(&p->keys)) {
        apply(p, &p->keys.event);
        p->fresh = true;
    } else if (p->stick_buttons != 0) {
        p->stick_buttons = 0; /* let go, unless the keys say otherwise */
    } else if (!released && cok_key_script_done(&p->keys)) {
        p->ended = true;
        if (p->game != NULL) {
            p->game->input_ended = true;
            p->game->vm.abort = true;
        }
    }
}

static void device_wait(cok_adventure *game, unsigned ms, void *context)
{
    (void)game;
    stick_wait(context, ms);
}

static int next_key(void *context)
{
    player *p = context;
    if (p->owed >= 0) {
        int scan = p->owed;
        p->owed = -1;
        return scan;
    }
    if (p->escape == ESCAPE_WAITS) {
        p->escape = ESCAPE_READ;
        return 0x1b;
    }
    release(p);
    if (!cok_key_script_owed(&p->keys)) save_read(p);
    if (!cok_key_script_owed(&p->keys) && p->shots != NULL) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%03u.bmp", p->shots, p->shot++);
        if (p->crt != NULL)
            save_crt(p, path);
        else
            save(p, path);
    }
    if (!cok_key_script_owed(&p->keys) && p->buffered == 0) type_ahead(p, true);
    if (p->buffered > 0 && !cok_key_script_owed(&p->keys)) {
        cok_keystroke k = p->buffer[0];
        memmove(p->buffer, p->buffer + 1, --p->buffered * sizeof *p->buffer);
        p->owed = k.scan;
        return k.code;
    }
    unsigned long pause;
    for (;;) {
        bool device = p->fresh;
        p->fresh = false;
        /* \m, \j: given to the game when it waits on them and they give a
         * key; else on to the next key. */
        if (device && p->game != NULL && p->game->device_wait != COK_WAIT_KEYS &&
            cok_adventure_device_ready(p->game)) {
            p->tapped = p->tap;
            return COK_KEY_DEVICE;
        }
        while (cok_key_script_pause(&p->keys, &pause)) advance(p, pause * 10u);
        int key = cok_key_script_read(&p->keys);
        if (key != COK_KEY_DEVICE) return key;
        apply(p, &p->keys.event);
        p->fresh = true;
    }
}

/* --battle-polls and --escape-at, at a poll in a battle: the poll's line; whether the Escape waits,
 * from the first poll of its turn (turn 0: of the battle's setup) until it is read. */
static bool battle_poll(player *p, const cok_adventure *game)
{
    if (!game->combat_targets) return false;
    unsigned round = game->effects.rolls.round, turn = game->combat.turn_index;
    if (p->polls != NULL) fprintf(p->polls, "%u %u %08lx\n", round, turn, (unsigned long)game->vm.seed);
    if (p->escape == ESCAPE_GIVEN && round == p->escape_round && turn == p->escape_turn)
        p->escape = ESCAPE_WAITS;
    return p->escape == ESCAPE_WAITS;
}

/* KeyPressed: a key typed ahead waits, or \k in the keys (which the rest
 * loop polls). */
static bool key_pending(cok_adventure *game, void *context)
{
    player *p = context;
    if (battle_poll(p, game)) return true;
    cok_key_script_tick(&p->keys);
    type_ahead(p, false);
    if (p->buffered > 0 || p->owed >= 0) return true;
    return cok_key_script_poll(&p->keys);
}

/* Crt.Delay: no waiting here, but keys typed ahead may arrive, and the
 * sound's time moves on. */
static void delay(cok_adventure *game, unsigned ms, void *context)
{
    (void)game;
    player *p = context;
    advance(p, ms);
    cok_key_script_tick(&p->keys);
    type_ahead(p, false);
}

/* 1614:045c: the keys typed ahead are lost (the script's own, typed as the
 * game reads them, are not), and logged as "flush". */
static void flush(cok_adventure *game, void *context)
{
    (void)game;
    player *p = context;
    if (p->buffered == 0 && p->owed < 0) return;
    char text[64];
    snprintf(text, sizeof text, "%zu keys typed ahead dropped", p->buffered + (p->owed >= 0));
    printf("flush: %s\n", text);
    p->buffered = 0;
    p->owed = -1;
}

/* Startup's Crt.Delay: keys typed ahead may arrive; the sound's time
 * starts with the game's, after the text screens. */
static void crt_delay(unsigned ms, void *context)
{
    (void)ms;
    player *p = context;
    cok_key_script_tick(&p->keys);
    type_ahead(p, false);
}

/* A row of the text screen, as the cursor leaves it. */
static void crt_log(const char *row, void *context)
{
    (void)context;
    printf("crt: %s\n", row);
}

static void log_line(cok_adventure *game, const char *kind, const char *text, void *context)
{
    (void)game;
    (void)context;
    printf("%s: %s\n", kind, text);
}

/* A combatant's mark on the map: 1-9, then a-z and A-Z, else *. */
static char mark(unsigned n)
{
    static const char marks[] = "123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    return n - 1 < sizeof marks - 1 ? marks[n - 1] : '*';
}

/* Append the battle's map to the file of --combat-map: a picture of it,
 * each cell a combatant's mark, or for its terrain . for plain floor, #
 * where none can walk, T a table, h a chair, _ a body, : rough ground
 * (cost 2), ~ water (cost 4) and , anything else; then each cell's
 * value in hex; then the combatants. */
static void battlefield(cok_adventure *game, void *context)
{
    player *p = context;
    if (p->shots != NULL) {
        char path[4096];
        snprintf(path, sizeof path, "%s/%03u.bmp", p->shots, p->shot++);
        save(p, path);
    }
    if (p->map == NULL) return;
    FILE *f = fopen(p->map, "a");
    if (f == NULL) {
        perror(p->map);
        return;
    }
    const cok_combat *c = &game->combat;
    const cok_rules *rules = cok_game_rules(game);
    fprintf(f, "battle in block %u: view %d,%d, %u combatants\n", game->vm.block, c->view_x,
            c->view_y, c->count - 1u);
    for (int y = 0; y < COK_COMBAT_HEIGHT; ++y) {
        for (int x = 0; x < COK_COMBAT_WIDTH; ++x) {
            uint8_t v = c->cells[y][x], who = c->occupant[y][x];
            const cok_terrain t = cok_combat_terrain(
                rules, v < cok_data_count(rules->data, COK_DATA_TERRAIN, 0) ? v : 0);
            char ch = who != 0 ? mark(who) : v == COK_COMBAT_FLOOR || v == 0x36 ? '.'
                    : t.cost == 0xff ? '#' : v == 0x1a ? 'T' : v == 0x1b ? 'h'
                    : v == COK_COMBAT_BODY ? '_' : t.cost == 2 ? ':' : t.cost == 4 ? '~' : ',';
            fputc(ch, f);
        }
        fputc('\n', f);
    }
    for (int y = 0; y < COK_COMBAT_HEIGHT; ++y) {
        for (int x = 0; x < COK_COMBAT_WIDTH; ++x) fprintf(f, "%02x", c->cells[y][x]);
        fputc('\n', f);
    }
    const cok_character_layout *L = cok_game_rules(game)->character;
    for (unsigned n = 1; n < c->count; ++n) {
        const cok_combatant *e = &c->combatant[n];
        const uint8_t *r = e->character->record;
        uint8_t length = cok_field_u8_at(L, r, COK_FIELD_NAME, 0);
        fprintf(f, "%c %u %.*s: at %d,%d size %u side %u facing %u\n", mark(n), n,
                length > 15 ? 15 : length,
                (const char *)r + cok_field_offset_at(L, COK_FIELD_NAME, 1), e->x, e->y, e->size,
                cok_field_u8(L, r, COK_FIELD_HOSTILE), e->character->combat->facing);
    }
    for (unsigned k = 0; k < c->bodies; ++k)
        fprintf(f, "body at %d,%d on %02x\n", c->body[k].x, c->body[k].y, c->body[k].cell);
    fputc('\n', f);
    fclose(f);
}

static void unported(cok_adventure *game, void *context)
{
    (void)context;
    const char *name = cok_ecl_opcode_name(game->vm.rules, game->vm.opcode);
    printf("[%s", name != NULL ? name : "?");
    for (size_t i = 0; i < game->vm.operands; ++i) printf(" %u", cok_ecl_value(&game->vm, i));
    printf("]\n");
}

static void trace(cok_adventure *game, void *context)
{
    player *p = context;
    if (!p->trace) return;
    const cok_ecl *vm = &game->vm;
    uint8_t opcode = vm->code[vm->ip - COK_ECL_BASE];
    const char *name = cok_ecl_opcode_name(vm->rules, opcode);
    printf("  %04x %s\n", vm->ip, name != NULL ? name : "?");
}

/* An item of type with name part `part`, weight and readied. */
static void give_item(cok_character *c, uint8_t type, uint8_t part, uint8_t armour, uint16_t weight)
{
    uint8_t item[COK_ITEM_SIZE] = {0};
    item[0x2e] = type;
    item[0x31] = part;
    item[0x30] = armour;
    item[0x34] = 1;
    item[0x37] = (uint8_t)weight;
    item[0x38] = (uint8_t)(weight >> 8);
    cok_character_insert_item(c, c->item_count, item);
}

/* Add count characters made up for testing, as a saved game's would be
 * (4b6d:1b34): a fighter, a cleric of Mishakal, a White mage and a thief
 * in turn (the eighth a mage), human, of level 1, with their weapons and
 * armour readied, a little steel, the cleric's Cure Light Wounds and the
 * mage's Detect Magic memorized (the seventh also Charm Monsters, with a
 * wand; the eighth Stinking Cloud instead); their stats
 * computed as a character's are when it loads (6346:0d20, 66c2:0433),
 * each counted in 0x7f3e and the first selected. */
static bool test_party(cok_adventure *game, unsigned long count)
{
    static const char *const names[8] = {"ALDA", "BRAM", "CERA", "DUNN",
                                         "ELIN", "FARO", "GWEN", "HOLT"};
    /* Class (+0x5b), the level's byte (+0xf9 on), prime requisite, hit
     * points and the spell memorized. */
    static const struct { uint8_t class_, level, prime, hp, spell; } kinds[4] = {
        {2, 2, 0, 10, 0}, {0, 0, 2, 7, 3}, {5, 5, 1, 4, 0x0b}, {6, 6, 3, 5, 0},
    };
    const cok_character_layout *L = cok_game_rules(game)->character;
    for (unsigned long i = 0; i < count; ++i) {
        cok_character *c = calloc(1, sizeof *c);
        if (c == NULL) {
            snprintf(game->error, sizeof game->error, "out of memory");
            return false;
        }
        uint8_t *r = c->record;
        cok_field_set8_at(L, r, COK_FIELD_NAME, 0, (uint8_t)strlen(names[i]));
        memcpy(r + cok_field_offset_at(L, COK_FIELD_NAME, 1), names[i], strlen(names[i]));
        const uint8_t *kind = &kinds[i == 7 ? 2 : i % 4].class_; /* HOLT a mage */
        static const uint8_t scores[6] = {15, 13, 13, 14, 15, 12};
        for (int k = 0; k < 6; ++k) {
            uint8_t score = k == kind[2] ? 17 : scores[k];
            cok_field_set8_at(L, r, COK_FIELD_SCORE_BASE, k, score);
            cok_field_set8_at(L, r, COK_FIELD_SCORE, k, score);
        }
        cok_field_set8(L, r, COK_FIELD_RACE, 6); /* human */
        cok_field_set8(L, r, COK_FIELD_CLASS, kind[0]);
        cok_field_set8(L, r, COK_FIELD_DEITY, kind[0] == 0 ? 4 : 0);       /* Mishakal */
        cok_field_set8(L, r, COK_FIELD_MAGIC_ORDER, kind[0] == 5 ? 1 : 0); /* White */
        cok_field_set16(L, r, COK_FIELD_AGE, 20); /* years (its high byte stays 0) */
        cok_field_set8(L, r, COK_FIELD_MAX_HIT_POINTS, kind[3]);
        cok_field_set8(L, r, COK_FIELD_HIT_POINTS, kind[3]);
        cok_field_set8(L, r, COK_FIELD_BASE_HIT_POINTS, kind[3]);
        cok_field_set8(L, r, COK_FIELD_BASE_MOVEMENT, 12);
        cok_field_set8_at(L, r, COK_FIELD_CLASS_LEVEL, kind[1], 1);
        cok_field_set8(L, r, COK_FIELD_GENDER, (uint8_t)(i & 1));
        cok_field_set8(L, r, COK_FIELD_ALIGNMENT, 0);
        cok_field_set8_at(L, r, COK_FIELD_BASE_ATTACKS, 1, 2); /* one a round, doubled */
        cok_field_set8_at(L, r, COK_FIELD_BASE_DICE, 1, 1);
        cok_field_set8_at(L, r, COK_FIELD_BASE_DICE_SIDES, 1, 2);
        cok_field_set8(L, r, COK_FIELD_BASE_AC, 50); /* armour class 10 */
        cok_field_set8(L, r, COK_FIELD_SIZE, 1);     /* one cell in combat */
        /* The icon a new character gets (4def:06dd, 4def:3c61): large for a
         * human, a head by gender, a body by class, the template's colours. */
        cok_field_set8(L, r, COK_FIELD_ICON_SIZE, 2);
        cok_field_set8(L, r, COK_FIELD_ICON_HEAD,
                       cok_field_u8(L, r, COK_FIELD_GENDER) == 1 ? 9 : 5);
        cok_field_set8(L, r, COK_FIELD_ICON_BODY,
                       kind[0] == 0 ? 0x17 : kind[0] == 2 ? 0x18 : kind[0] == 5 ? 0x1d : 5);
        static const uint8_t colours[6] = {0x91, 0xa2, 0xb3, 0xc4, 0xe6, 0xf7};
        memcpy(r + cok_field_offset(L, COK_FIELD_ICON_COLOURS), colours, sizeof colours);
        cok_field_set16_at(L, r, COK_FIELD_COINS, 4, 20); /* steel (the high byte stays 0) */
        cok_field_set8(L, r, COK_FIELD_ACTIVE, 1);
        if (kind[4] != 0) {
            cok_field_set8_at(L, r, COK_FIELD_KNOWN_SPELL, kind[4], 1);
            cok_field_set8_at(L, r, COK_FIELD_MEMORIZED, 0, kind[4]);
        }
        if (kind[0] == 2) {
            give_item(c, 0x12, 0x12, 0, 60);     /* Long Sword */
            give_item(c, 0x22, 0x22, 0x2f, 300); /* Chain Mail */
        } else if (kind[0] == 0) {
            give_item(c, 0x08, 0x08, 0, 100);    /* Mace */
            give_item(c, 0x25, 0x25, 0, 50);     /* Shield */
        } else if (kind[0] == 5) {
            give_item(c, 0x0f, 0x0f, 0, 50);     /* Quarter Staff */
        } else {
            give_item(c, 0x13, 0x13, 0, 35);     /* Short Sword */
            give_item(c, 0x1f, 0x1f, 0x30, 150); /* Leather Armor */
        }
        if (i == 6) {
            /* The seventh, a mage, also has Charm Monsters memorized and a
             * Wand of Magic Missiles readied with 5 charges, for casts of
             * weighed picks and from an item. */
            cok_field_set8_at(L, r, COK_FIELD_KNOWN_SPELL, 0x51, 1);
            cok_field_set8_at(L, r, COK_FIELD_MEMORIZED, 1, 0x51);
            give_item(c, 0x34, 0x33, 0, 10);
            c->items[c->item_count - 1][0x3c] = 5;
            c->items[c->item_count - 1][0x3d] = 0x0f;
        }
        if (i == 7) {
            /* The eighth, a mage too, has Stinking Cloud memorized. */
            cok_field_set8_at(L, r, COK_FIELD_KNOWN_SPELL, 0x22, 1);
            cok_field_set8_at(L, r, COK_FIELD_MEMORIZED, 0, 0x22);
        }
        bool ok = cok_character_stats(c, cok_game_rules(game), &game->item_types, game->error,
                                      sizeof game->error) &&
                  cok_character_levels(c, cok_game_rules(game), &game->item_types, game->error,
                                       sizeof game->error);
        if (ok && !cok_party_add(&game->party, cok_game_rules(game), c)) {
            snprintf(game->error, sizeof game->error, "the party is full");
            ok = false;
        }
        if (!ok) {
            cok_character_free(c);
            free(c);
            return false;
        }
        cok_ecl_add_var(&game->vm, COK_VAR_PARTY_SIZE, 1);
    }
    if (!cok_arena_join(game, game->vm.file)) return false;
    game->vm.character = cok_party_record(&game->party, 0);
    return true;
}

static bool number(const char *text, int base, unsigned long max, unsigned long *value)
{
    char *end;
    errno = 0;
    *value = strtoul(text, &end, base);
    return errno == 0 && end != text && *end == '\0' && *value <= max;
}

static player p;

/* The address a store to sets what, where the game has one; else 0. */
static uint16_t special_store(const cok_rules *rules, cok_ecl_special what)
{
    for (unsigned k = 0; k < rules->ecl.store_count; ++k)
        if (rules->ecl.stores[k].what == what) return rules->ecl.stores[k].address;
    return 0;
}

/* --ground: the battle's ground drawn as its first turn shows it (the arena
 * hooks, queen_arena.c): the map of FILE (a line "view X Y", then 25 lines
 * of 50 terrain values in hex) and its set NAME (dungcom1-6, wildcom1, 2, 4, 5)
 * applied; the screen saved as --screen. */
static int draw_ground(player *who, cok_adventure *game, const char *path, const char *name,
                       const char *screen)
{
    unsigned set = 0;
    bool wild = strncmp(name != NULL ? name : "", "wildcom", 7) == 0;
    if (name == NULL || sscanf(name, wild ? "wildcom%u" : "dungcom%u", &set) != 1 ||
        set == 0 || set > (wild ? 5u : 6u) || (wild && set == 3)) {
        fprintf(stderr, "--ground-set: dungcom1-6 or wildcom1, 2, 4, 5, not %s\n",
                name != NULL ? name : "(none)");
        cok_adventure_close(game);
        return 2;
    }
    FILE *file = fopen(path, "r");
    int view_x = 0, view_y = 0;
    bool read = file != NULL && fscanf(file, " view %d %d", &view_x, &view_y) == 2;
    cok_combat *c = &game->combat;
    for (int y = 0; read && y < COK_COMBAT_HEIGHT; ++y)
        for (int x = 0; read && x < COK_COMBAT_WIDTH; ++x) {
            unsigned value;
            read = fscanf(file, "%2x", &value) == 1 && value < 256;
            if (read) c->cells[y][x] = (uint8_t)value;
        }
    if (file != NULL) fclose(file);
    if (!read) {
        fprintf(stderr, "%s: not a battle's ground (view X Y, then 25 lines of 50 hex values)\n",
                path);
        cok_adventure_close(game);
        return 1;
    }
    c->active = true;
    c->view_x = (int8_t)view_x;
    c->view_y = (int8_t)view_y;
    const cok_drawing *d = cok_adventure_drawing(game);
    if (d == NULL || d->arena_tiles == NULL) {
        fprintf(stderr, "--ground: this game draws no battle's ground (try --game dark-queen)\n");
        cok_adventure_close(game);
        return 2;
    }
    if (!d->arena_tiles(game, wild, set) || !d->arena_view(game)) {
        fprintf(stderr, "%s\n", game->error);
        cok_adventure_close(game);
        return 1;
    }
    if (screen != NULL) save(who, screen);
    cok_adventure_close(game);
    return 0;
}

static int run(int argc, char **argv)
{
    p = (player){.keys = cok_key_script_start(NULL), .owed = -1};
    p.port = (cok_game_port){stick_read, stick_wait, &p};
    const char *input = NULL;
    cok_sound_device device = COK_SOUND_TANDY;
    bool sound_given = false;
    cok_display display = COK_DISPLAY_TANDY;
    bool display_given = false;
    const char *screen = NULL, *vars = NULL, *records = NULL, *field = NULL, *blocks = NULL;
    const char *effect_chains = NULL;
    const char *state = NULL, *facing = NULL;
    const char *items = NULL;
    const char *icons = NULL;
    const char *turns = NULL, *polls = NULL;
    const char *ground = NULL, *ground_set = NULL;
    unsigned long file = 0, vector = 5, start = 0, fixture = 0, seed = 0;
    bool seeded = false;
    bool still = false, placed = false, play = false, helm = false, front = false, woof = false;
    const char *party = NULL, *load = NULL, *saves = NULL, *config_option = NULL;
    const char *import = NULL;
    const char *characters[COK_PARTY_MAX];
    size_t character_count = 0;
    const cok_rules *rules = &cok_rules_champions;
    /* With no --combat the computer plays its turns, and the player's read
     * the keys (COK_COMBAT_PLAYER) or, with no --keys, pass
     * (COK_COMBAT_UNPORTED); COK_COMBAT_PASS here would have every turn
     * pass by default. */
    cok_combat_stub combat = COK_COMBAT_UNPORTED;
    bool keyed = false, chosen = false;
    long x = 0, y = 0, dir = 0;
    struct { uint16_t address, value; } sets[64];
    size_t set_count = 0;
    struct { unsigned member, id, minutes, value; } effects[64];
    size_t effect_count = 0;
    int i = 1;
    for (; i < argc && strncmp(argv[i], "--", 2) == 0; ++i) {
        const char *option = argv[i];
        bool has_value = i + 1 < argc;
        if (strcmp(option, "--game") == 0 && has_value) {
            rules = cok_rules_find(argv[++i]);
            if (rules == NULL) {
                fprintf(stderr, "--game: unknown game %s (games: %s)\n", argv[i],
                        cok_rules_names());
                return 2;
            }
        } else if (strcmp(option, "--trace") == 0) {
            p.trace = true;
        } else if (strcmp(option, "--mouse") == 0) {
            p.mouse = true;
        } else if (strcmp(option, "--joystick") == 0) {
            p.stick = true;
            p.stick_x = p.stick_y = 129; /* centred */
        } else if (strcmp(option, "--input") == 0 && has_value &&
                   (strcmp(argv[i + 1], "mouse") == 0 || strcmp(argv[i + 1], "joystick") == 0 ||
                    strcmp(argv[i + 1], "none") == 0)) {
            input = argv[++i];
        } else if (strcmp(option, "--still") == 0) {
            still = true;
        } else if (strcmp(option, "--play") == 0) {
            play = true;
        } else if (strcmp(option, "--helm") == 0) {
            helm = true;
        } else if (strcmp(option, "--start-menu") == 0) {
            front = true;
        } else if (strcmp(option, "--woof") == 0) {
            woof = true;
        } else if (strcmp(option, "--keys") == 0 && has_value) {
            p.keys = cok_key_script_start(argv[++i]);
            keyed = true;
        } else if (strcmp(option, "--test-party") == 0 && has_value &&
                   number(argv[i + 1], 10, 8, &fixture) && fixture >= 1) {
            ++i;
        } else if (strcmp(option, "--party") == 0 && has_value) {
            party = argv[++i];
        } else if (strcmp(option, "--character") == 0 && has_value &&
                   character_count < COK_PARTY_MAX) {
            characters[character_count++] = argv[++i];
        } else if (strcmp(option, "--load") == 0 && has_value) {
            load = argv[++i];
        } else if (strcmp(option, "--saves") == 0 && has_value) {
            saves = argv[++i];
        } else if (strcmp(option, "--import") == 0 && has_value) {
            import = argv[++i];
        } else if (strcmp(option, "--config") == 0 && has_value) {
            config_option = argv[++i];
        } else if (strcmp(option, "--combat") == 0 && has_value) {
            static const char *const outcomes[] = {"won",  "fled", "lost", "gods",
                                                   "melee", "auto", "pass"};
            const char *how = argv[++i];
            bool known = false;
            for (size_t k = 0; k < 7; ++k)
                if (strcmp(how, outcomes[k]) == 0) {
                    combat = (cok_combat_stub)(COK_COMBAT_WON + k);
                    known = true;
                }
            if (combat == COK_COMBAT_GODS) helm = true;
            chosen = known;
            if (!known) {
                usage(argv[0]);
                return 2;
            }
        } else if (strcmp(option, "--seed") == 0 && has_value &&
                   number(argv[i + 1], 10, 0xffffffffUL, &seed)) {
            seeded = true;
            ++i;
        } else if (strcmp(option, "--ground") == 0 && has_value) {
            ground = argv[++i];
        } else if (strcmp(option, "--ground-set") == 0 && has_value) {
            ground_set = argv[++i];
        } else if (strcmp(option, "--combat-map") == 0 && has_value) {
            p.map = argv[++i];
        } else if (strcmp(option, "--shots") == 0 && has_value) {
            p.shots = argv[++i];
        } else if (strcmp(option, "--sound-calls") == 0) {
            p.calls = true;
        } else if (strcmp(option, "--wav") == 0 && has_value) {
            p.wav_path = argv[++i];
        } else if (strcmp(option, "--sound") == 0 && has_value &&
                   cok_config_sound_option(argv[i + 1], &device)) {
            sound_given = true;
            ++i;
        } else if (strcmp(option, "--display") == 0 && has_value &&
                   cok_config_display_option(argv[i + 1], &display)) {
            display_given = true;
            ++i;
        } else if (strcmp(option, "--screen") == 0 && has_value) {
            screen = argv[++i];
        } else if (strcmp(option, "--vars") == 0 && has_value) {
            vars = argv[++i];
        } else if (strcmp(option, "--icons") == 0 && has_value) {
            icons = argv[++i];
        } else if (strcmp(option, "--records") == 0 && has_value) {
            records = argv[++i];
        } else if (strcmp(option, "--blocks") == 0 && has_value) {
            blocks = argv[++i];
        } else if (strcmp(option, "--effects") == 0 && has_value) {
            effect_chains = argv[++i];
        } else if (strcmp(option, "--turns") == 0 && has_value) {
            turns = argv[++i];
        } else if (strcmp(option, "--state") == 0 && has_value) {
            state = argv[++i];
        } else if (strcmp(option, "--facing") == 0 && has_value) {
            facing = argv[++i];
        } else if (strcmp(option, "--items") == 0 && has_value) {
            items = argv[++i];
        } else if (strcmp(option, "--field") == 0 && has_value) {
            field = argv[++i];
        } else if (strcmp(option, "--file") == 0 && has_value &&
                   number(argv[i + 1], 10, 3, &file) && file >= 1) {
            ++i;
        } else if (strcmp(option, "--vector") == 0 && has_value &&
                   number(argv[i + 1], 10, 4, &vector)) {
            ++i;
        } else if (strcmp(option, "--start") == 0 && has_value &&
                   number(argv[i + 1], 16, 0xffff, &start) && start >= COK_ECL_BASE) {
            ++i;
        } else if (strcmp(option, "--at") == 0 && has_value &&
                   sscanf(argv[i + 1], "%ld,%ld,%ld", &x, &y, &dir) == 3) {
            placed = true;
            ++i;
        } else if (strcmp(option, "--escape-at") == 0 && has_value &&
                   sscanf(argv[i + 1], "%u,%u", &p.escape_round, &p.escape_turn) == 2) {
            p.escape = ESCAPE_GIVEN;
            ++i;
        } else if (strcmp(option, "--reads") == 0 && has_value) {
            p.reads = argv[++i];
        } else if (strcmp(option, "--battle-polls") == 0 && has_value) {
            polls = argv[++i];
        } else if (strcmp(option, "--set") == 0 && has_value && set_count < 64) {
            unsigned address, value;
            if (sscanf(argv[++i], "%x=%x", &address, &value) != 2 || address > 0xffff ||
                value > 0xffff) {
                usage(argv[0]);
                return 2;
            }
            sets[set_count].address = (uint16_t)address;
            sets[set_count++].value = (uint16_t)value;
        } else if (strcmp(option, "--effect") == 0 && has_value && effect_count < 64) {
            unsigned m, id, minutes, value;
            if (sscanf(argv[++i], "%x,%x,%x,%x", &m, &id, &minutes, &value) != 4 || m < 1 ||
                id > 0xff || minutes > 0xffff || value > 0xff) {
                usage(argv[0]);
                return 2;
            }
            effects[effect_count].member = m;
            effects[effect_count].id = id;
            effects[effect_count].minutes = minutes;
            effects[effect_count++].value = value;
        } else {
            usage(argv[0]);
            return 2;
        }
    }
    /* Parties from other saved games, and the test parties, are a playable
     * game's (a game read headless only runs its blocks, with the characters
     * --character adds, and shows its title and its menu from --start-menu). */
    if ((party != NULL || fixture > 0) && rules->unplayable != NULL) {
        fprintf(stderr, "%s\n", rules->unplayable);
        return 2;
    }
    /* --start inside the game's ECL buffer (0x8000-0x9dff in Champions,
     * to 0xaee2 in Dark Queen). */
    if (start >= COK_ECL_BASE + (unsigned long)rules->ecl.code_size) {
        usage(argv[0]);
        return 2;
    }
    /* --at stores the square where the game's special addresses take it
     * (0xc04b and 0xc04c; Dark Queen's 0x34 and 0x35). */
    uint16_t at_x = special_store(rules, COK_ECL_SPECIAL_X),
             at_y = special_store(rules, COK_ECL_SPECIAL_Y);
    if (placed && (at_x == 0 || at_y == 0)) {
        fprintf(stderr, "--at: %s has no address the square is stored at\n", rules->text.name);
        return 2;
    }
    if (woof && rules->saves.debug == NULL) {
        /* A game with no debug mode reads no Woof (dkk's main reads no
         * argument). */
        fprintf(stderr, "--woof: %s has no Woof (its debug mode)\n", rules->text.name);
        return 2;
    }
    if (keyed && !chosen) combat = COK_COMBAT_PLAYER;
    unsigned long block = 256; /* none given */
    bool has_block = argc - i == 2;
    if (front && (argc - i != 1 || load != NULL || party != NULL || character_count != 0 ||
                  fixture != 0 || play ||
                  vector != 5 || start != 0)) {
        usage(argv[0]);
        return 2;
    }
    if (!front && ((argc - i != 2 && !(load != NULL && argc - i == 1)) ||
        (has_block && !number(argv[i + 1], 0, 255, &block)) ||
        (play && (vector != 5 || start != 0)))) {
        usage(argv[0]);
        return 2;
    }

    if (p.map != NULL) {
        FILE *f = fopen(p.map, "w");
        if (f == NULL) {
            perror(p.map);
            return 1;
        }
        fclose(f);
    }
    if (p.shots != NULL && mkdir(p.shots, 0755) != 0 && errno != EEXIST) {
        perror(p.shots);
        return 1;
    }
    /* The Dark Queen's displays are VGA (its default), EGA and the Tandy; the others' CGA, EGA and
     * the Tandy. */
    bool queen_display = rules->drawing == COK_DRAWING_DARK_QUEEN;
    if (display_given && display == (queen_display ? COK_DISPLAY_CGA : COK_DISPLAY_VGA)) {
        fprintf(stderr, "--display: not one of this game's displays\n");
        return 2;
    }
    if (sound_given && p.wav_path == NULL) {
        fprintf(stderr, "--sound needs --wav: eclplay renders sound only to a file\n");
        return 2;
    }
    if (sound_given && device == COK_SOUND_BLASTER && rules->drawing != COK_DRAWING_DARK_QUEEN) {
        fprintf(stderr, "--sound blaster: only for the Dark Queen of Krynn\n");
        return 2;
    }
    /* KRYNN.CFG, as startup reads it (11c7:031a): from the title, the
     * setup when there is none, and the note to Tandy users. */
    cok_config config = {.display = queen_display ? COK_DISPLAY_VGA : COK_DISPLAY_TANDY,
                         .sound = COK_SOUND_TANDY};
    char config_path[1024], config_write[1024];
    bool found = cok_config_find(rules, config_option, saves, argv[i], config_path, config_write,
                                 sizeof config_path);
    bool config_read;
    /* A game whose file is of bytes (Dark Queen's DQK.CFG) has no setup:
     * INSTALL.EXE writes it; without it, or short, the game says so and
     * ends (6478:0000, DS:60de), and it ends where it was installed for
     * another display (6478:00e2). */
    if (front && rules->files.config_bytes != 0) {
        if (!found || !cok_config_read_file_game(rules, config_path, &config, false)) {
            fprintf(stderr, "Error reading configuration file!\n%s: %s\n", config_path,
                    found ? "shorter than its 144 bytes" : "not found");
            return 1;
        }
        if (cok_config_installed_for(&config) != NULL) {
            fprintf(stderr, "%s\n", cok_config_installed_for(&config));
            return 1;
        }
        config_read = true;
    } else if (front && rules->setup.display == NULL) {
        config_read = false;
    } else if (front) {
        static cok_crt crt;
        crt.log = crt_log;
        crt.context = &p;
        cok_crt_init(&crt);
        p.crt = &crt;
        cok_keyboard crt_keys = {next_key, &p, NULL, NULL};
        cok_setup_hooks crt_hooks = {crt_delay, &p, &p.port, &p.ended,
                                     input != NULL && strcmp(input, "joystick") == 0};
        char error[1200];
        cok_setup_status status = cok_setup_startup(&crt, &crt_keys, &crt_hooks, rules,
                                                    config_path, found, &config, error,
                                                    sizeof error);
        p.crt = NULL;
        if (status == COK_SETUP_ENDED) {
            printf("(out of keys in the setup)\n");
            return 0;
        }
        if (status != COK_SETUP_OK) {
            fprintf(stderr, "%s\n", error);
            return 1;
        }
        if (!found && config_path[0] == '\0')
            fprintf(stderr, "setup: %s written nowhere (no --saves or --config)\n",
                    rules->files.config);
        config_read = true;
    } else {
        config_read = found && cok_config_read_file_game(rules, config_path, &config, p.stick);
        if (input != NULL && strcmp(input, "joystick") == 0 && !config.joystick) {
            /* --input joystick without the file's thresholds: calibrated
             * here, as at startup (cok_setup_calibrate). */
            static cok_crt crt;
            crt.log = crt_log;
            crt.context = &p;
            cok_crt_init(&crt);
            cok_setup_hooks crt_hooks = {crt_delay, &p, &p.port, &p.ended, true};
            if (!cok_setup_calibrate(&crt, &crt_hooks, rules, &config)) {
                printf("(out of keys in the calibration)\n");
                return 0;
            }
            cok_crt_log_rows(&crt);
        }
    }
    if (!display_given) display = config.display;
    /* A game drawn in VGA alone, with no setup ported, has no display to
     * ask for. */
    if (!display_given && !config_read && rules->setup.display != NULL)
        cok_config_missing(rules, "display", config_option, saves, argv[i]);
    /* The drivers take the game's calls whether or not they render (their
     * state, such as the DOS clock's speed, is the game's); only --wav
     * renders. */
    p.sound = malloc(sizeof *p.sound);
    if (p.sound == NULL) {
        perror("eclplay");
        return 1;
    }
    if (!sound_given && config_read) {
        device = config.sound;
    } else if (!sound_given && rules->files.config_bytes != 0) {
        /* Dark Queen's without its file: the device the shipped DQK.CFG names. */
        device = COK_SOUND_BLASTER;
    }
    cok_sound_init(p.sound, device);
    bool music = cok_sound_load(p.sound, rules, argv[i]);
    if (p.wav_path != NULL) {
        p.wav = fopen(p.wav_path, "wb");
        if (p.wav == NULL) {
            perror(p.wav_path);
            return 1;
        }
        uint8_t header[44];
        wav_header(header, 0);
        fwrite(header, 1, sizeof header, p.wav);
        if (!sound_given && !config_read)
            cok_config_missing(rules, "sound", config_option, saves, argv[i]);
        if (!music) fprintf(stderr, "sound: no music: %s\n", p.sound->music_error);
    }
    if (polls != NULL && (p.polls = fopen(polls, "w")) == NULL) {
        perror(polls);
        return 1;
    }
    static cok_adventure game;
    p.game = &game;
    cok_keyboard keys = {next_key, &p, NULL, NULL};
    cok_adventure_hooks hooks = {.unported = unported, .log = log_line, .trace = trace,
                                 .key_pending = key_pending, .battlefield = battlefield,
                                 .delay = delay, .flush = flush, .device_wait = device_wait,
                                 .sound = sound,
                                 .clock_speed = clock_speed, .context = &p};
    if (!cok_adventure_open_display(&game, rules, argv[i], display, &keys, &hooks)) {
        fprintf(stderr, "%s\n", game.error);
        cok_adventure_close(&game);
        return 1;
    }
    if (still && rules == &cok_rules_dark_queen) cok_dark_queen_still_cycles(&game);
    if (import == NULL) import = saves;
    if ((saves != NULL && strlen(saves) >= sizeof game.save_dir) ||
        (import != NULL && strlen(import) >= sizeof game.import_dir)) {
        fprintf(stderr, "%s: directory name too long\n",
                saves != NULL && strlen(saves) >= sizeof game.save_dir ? saves : import);
        cok_adventure_close(&game);
        return 1;
    }
    if (saves != NULL) snprintf(game.save_dir, sizeof game.save_dir, "%s", saves);
    if (import != NULL) snprintf(game.import_dir, sizeof game.import_dir, "%s", import);
    if (found || (front && config_write[0] != '\0'))
        snprintf(game.config_path, sizeof game.config_path, "%s", config_path);
    snprintf(game.config_write, sizeof game.config_write, "%s", config_write);
    /* The mouse and joystick: KRYNN.CFG's third line, or --input, on the
     * machine --mouse and --joystick give (none by default); found at
     * startup, or here past it. */
    if (input != NULL) {
        config.mouse = strcmp(input, "mouse") == 0;
        config.joystick = strcmp(input, "joystick") == 0;
    }
    game.mouse.driver.installed = p.mouse;
    game.port = p.port;
    cok_adventure_devices(&game, config.mouse, config.joystick, config.joystick_x,
                          config.joystick_y);
    if (!front) cok_adventure_mouse_startup(&game);
    /* Past main's install of the effects driver (1000:0160), unless the
     * run starts from the title. */
    if (!front) cok_adventure_sound(&game, COK_SOUND_INSTALL, 0);
    bool loaded = true;
    if (load != NULL) loaded = cok_adventure_load_file(&game, load);
    if (loaded && party != NULL) loaded = cok_adventure_load_party(&game, party);
    if (loaded && character_count > 0)
        loaded = cok_adventure_add_characters(&game, characters, character_count);
    if (loaded && fixture > 0) loaded = test_party(&game, fixture);
    for (size_t k = 0; loaded && k < effect_count; ++k) {
        if (effects[k].member > game.party.count) {
            snprintf(game.error, sizeof game.error, "--effect: no party member %u",
                     effects[k].member);
            loaded = false;
        } else if (cok_character_add_effect(game.party.members[effects[k].member - 1],
                                            (uint8_t)effects[k].id, (uint16_t)effects[k].minutes,
                                            (uint8_t)effects[k].value, true) == NULL) {
            snprintf(game.error, sizeof game.error, "out of memory");
            loaded = false;
        }
    }
    if (!loaded) {
        fprintf(stderr, "%s\n", game.error);
        cok_adventure_close(&game);
        return 1;
    }
    if (ground != NULL) return draw_ground(&p, &game, ground, ground_set, screen);
    if (still) game.animate = false;
    if (seeded) game.vm.seed = (uint32_t)seed;
    game.combat_stub = combat;
    game.helm = helm;
    game.woof = woof;
    if (front) {
        game.combat_stub = combat;
        game.helm = helm;
        if (seeded) game.vm.seed = (uint32_t)seed;
        cok_ecl_status status = cok_start_game(&game, woof);
        if (screen != NULL) save(&p, screen);
        if (vars != NULL) save_vars(&game, vars);
        if (records != NULL) save_records(&game, records);
        if (blocks != NULL) save_blocks(&game, blocks);
        if (effect_chains != NULL) save_effects(&game, effect_chains);
        if (icons != NULL) save_icons(&game, icons);
        if (turns != NULL) save_turns(&game, turns);
        if (state != NULL) save_state(&game, state);
        if (facing != NULL) save_facing(&game, facing);
        if (items != NULL) save_items(&game, items);
        int result = 0;
        if (status != COK_ECL_OK) {
            fprintf(stderr, "%s\n", cok_adventure_why(&game, status));
            result = 1;
        } else if (game.quit) {
            printf("(quit to DOS)\n");
        } else if (game.title) {
            printf("(out of keys at the title)\n");
        } else if (game.vm.mode == 0) {
            printf("(out of keys in the start menu)\n");
        } else {
            printf("(out of keys in block %u at %04x)\n", game.vm.block, game.vm.ip);
        }
        cok_adventure_close(&game);
        return result;
    }
    if (!has_block) {
        /* As 2fd3:3c28 resumes: the block saved in 0x4bf2, or a new game's
         * (0x24; dkk 0x10). */
        block = cok_ecl_var(&game.vm, COK_VAR_BLOCK) != 0 ? cok_ecl_var(&game.vm, COK_VAR_BLOCK)
                                                          : rules->start.first_block;
        if (file == 0) file = game.vm.file;
    }
    if (file == 0) {
        for (unsigned n = 1; n <= 3 && file == 0; ++n) {
            size_t size;
            uint8_t *data = cok_adventure_record(&game, rules->archives.ecl, n, (uint8_t)block,
                                                 &size);
            if (data != NULL) file = n;
            free(data);
        }
        if (file == 0) {
            fprintf(stderr, "no ECL file holds block %lu\n", block);
            cok_adventure_close(&game);
            return 1;
        }
    }
    game.vm.file = (uint8_t)file;
    if (placed) {
        cok_ecl_store(&game.vm, at_x, (uint16_t)x);
        cok_ecl_store(&game.vm, at_y, (uint16_t)y);
        game.vm.direction = (uint8_t)(dir & 6);
        /* The square's byte (DS:6d89) for a load vector run before any
         * step; a block entered recomputes it anyway. */
        game.vm.square = cok_view_square(&game.view, game.vm.map_x, game.vm.map_y);
    }
    /* A block entered takes its --set variables before the frame: Dark
     * Queen's frame draws the lamps under the view from them (dark_queen.c).
     * A loaded game's are set after its load, below. */
    bool entering = vector == 5 && start == 0;
    if (entering)
        for (size_t s = 0; s < set_count; ++s) cok_ecl_store(&game.vm, sets[s].address, sets[s].value);
    cok_adventure_frame(&game);

    cok_ecl_status status;
    if (entering) {
        /* A game drawn its own way plays its own adventure from the block
         * (cok_drawing.play: Begin Adventuring's entry, as after a Load). */
        const cok_drawing *own = cok_adventure_drawing(&game);
        if (play && own != NULL && own->play != NULL) {
            status = own->play(&game, (uint8_t)block);
        } else {
            /* A loaded game resumes where it was saved as 2fd3:3c28 starts
             * (its load vector alone); a block named is entered as 3b47 enters
             * one. */
            status = has_block ? cok_adventure_enter_block(&game, (uint8_t)block)
                               : cok_adventure_enter(&game, (uint8_t)block);
            if (play && status == COK_ECL_OK) status = cok_adventure_play(&game);
        }
    } else {
        status = cok_adventure_load(&game, (uint8_t)block);
        for (size_t s = 0; s < set_count; ++s) cok_ecl_store(&game.vm, sets[s].address, sets[s].value);
        uint16_t address = start != 0 ? (uint16_t)start : game.vm.vectors[vector];
        if (status == COK_ECL_OK) status = cok_ecl_run(&game.vm, address);
    }
    if (screen != NULL) save(&p, screen);
    if (vars != NULL) save_vars(&game, vars);
    if (records != NULL) save_records(&game, records);
    if (blocks != NULL) save_blocks(&game, blocks);
    if (effect_chains != NULL) save_effects(&game, effect_chains);
    if (icons != NULL) save_icons(&game, icons);
    if (field != NULL) save_field(&game, field);
    if (state != NULL) save_state(&game, state);
    if (facing != NULL) save_facing(&game, facing);
    if (items != NULL) save_items(&game, items);
    if (turns != NULL) save_turns(&game, turns);
    /* Keys the run never read (stderr, so the stdout's last line stays as it
     * is): a script that typed more than its block took. */
    if (status == COK_ECL_OK && (!cok_key_script_done(&p.keys) || p.buffered > 0))
        fprintf(stderr, "(keys left unread in block %u at %04x)\n", game.vm.block,
                game.vm.ip);
    int result = 0;
    if (status == COK_ECL_LOAD_FAILED || status == COK_ECL_EFFECT_FAILED ||
        status == COK_ECL_UNDEFINED || status == COK_ECL_UNPORTED) {
        fprintf(stderr, "%s\n", cok_adventure_why(&game, status));
        result = 1;
    } else if (status != COK_ECL_OK) {
        fprintf(stderr, "block %u at %04x: %s\n", game.vm.block, game.vm.ip,
                cok_ecl_status_string(status));
        result = 1;
    } else if (game.quit) {
        printf("(quit to DOS in block %u)\n", game.vm.block);
    } else if (game.party_killed) {
        printf("(the party was killed in block %u)\n", game.vm.block);
    } else if (game.input_ended) {
        printf("(out of keys in block %u at %04x)\n", game.vm.block, game.vm.ip);
    } else {
        printf("(done in block %u)\n", game.vm.block);
    }
    cok_adventure_close(&game);
    return result;
}

int main(int argc, char **argv)
{
    int result = run(argc, argv);
    if (p.escape == ESCAPE_GIVEN || p.escape == ESCAPE_WAITS)
        fprintf(stderr, "(--escape-at %u,%u: the Escape was not read)\n", p.escape_round, p.escape_turn);
    if (p.polls != NULL) fclose(p.polls);
    int written = finish_wav(&p);
    return result != 0 ? result : written;
}
