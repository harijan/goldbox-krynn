#ifndef COK_QUEEN_VAULT_H
#define COK_QUEEN_VAULT_H

#include "adventure.h"

/* The vault of The Dark Queen of Krynn (dqk 771f:09a0, part 43a): the menu that COMBAT opens
 * where var 0x31 is 1 (block 38's bank). Mode 10 and the adventure's screen with the party's list
 * (177e:1ad1); the pool's items freed and its coins cleared, the letter's file read into the pool
 * (604b:35bc, vault_read in queen_vault.c); then the menu "View Take Pool Money Items Exit"
 * (Take with money or items, Money with coins, Items with items) until Exit, when the visit is
 * written as VAULTT.DAT (604b:3600), the letter 'T', and the pool is cleared (75cc:151b). Every
 * stop in a callee returns at once, nothing written. Monsters' COMBAT calls it (monster.c, through
 * cok_treasure_vault). The vault's count of items is queen_vault_count. */
void queen_vault(cok_adventure *game);

/* The count of items in the vault (DS:acd4, dark_queen.c's queen struct): set when the letter's
 * file is read (vault_read) and by save_game where it reads the vault it copies; Deposit adds one
 * and Take takes one off. A new game, a load and an empty or missing vault leave it: a stale number
 * refuses early (measured). It is not the pool's count. */
int *queen_vault_count(cok_adventure *game);

/* The save folder's file named name, in any case (dark_queen.c: save_path and find_file): out
 * is its path. False if there is none. */
bool queen_find_save(cok_adventure *game, const char *name, char *out, size_t size);

#endif
