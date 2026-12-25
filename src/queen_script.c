/* The script's DAMAGE (6c70:22ac-260e) and SPELL (6c70:260f-2718), and the hurt of one member (6c70:1550-1684)
 * they share. Operands: op1 flags or a count, op2 dice, op3 sides, op4 added, op5 the save or the to-hit bonus; each
 * is taken as a byte. The draws are in the original's order (the tests pin them). */
#include "adventure.h"
#include "dark_queen.h"
#include "ecl.h"
#include "effect.h"
#include "field.h"
#include "party.h"
#include "queen.h"
#include "queen_view.h"
#include "round.h"
#include "rules.h"
#include <stdio.h>
#include <string.h>

/* 148f:1968: count draws of random(sides) + 1, summed as a word (count 0: none; each draw is one). */
static uint16_t dice_sum(cok_adventure *game, unsigned count, unsigned sides)
{
    uint16_t sum = 0;
    for (unsigned i = 0; i < count; ++i)
        sum = (uint16_t)(sum + cok_tp_random(&game->vm.seed, (uint16_t)sides) + 1);
    return sum;
}

/* One die of sides, as 148f:1968 draws it with count 1 (a member's number, or a blow's target). */
static unsigned draw(cok_adventure *game, unsigned sides)
{
    return dice_sum(game, 1, sides);
}

/* roll_amount: the sum of op2 draws of d(op3), plus op4. */
static uint16_t roll_amount(cok_adventure *game, const uint8_t *op)
{
    return (uint16_t)(dice_sum(game, op[1], op[2]) + op[3]);
}

/* One member hurt (6c70:1550): nothing where the member is not active (+0x18b 0). Else the text, "dies." where hit
 * points + 10 are below the damage, else "is hit FOR n points of Damage."; where the cursor is past row 0x16 the
 * continue prompt comes first, the cursor goes to row 0x11 and the window is cleared; the text is printed in the
 * window from cell 1 to 38 by rows 0x11-0x16; the damage (cok_combat_damage); status 5 becomes 4; the party's list is
 * drawn again. False where the run stopped. */
static bool hurt(cok_adventure *game, cok_character *m, uint16_t amount)
{
    cok_ecl *vm = &game->vm;
    const cok_character_layout *L = cok_game_rules(game)->character;
    if (cok_field_u8(L, m->record, COK_FIELD_ACTIVE) == 0) return true;
    char name[16], line[96];
    cok_field_name(L, m->record, name);
    int hit_points = cok_field_u8(L, m->record, COK_FIELD_HIT_POINTS);
    if ((int16_t)(hit_points + 10) < (int16_t)amount)
        snprintf(line, sizeof line, "  %s dies. ", name);
    else
        snprintf(line, sizeof line, "  %s is hit FOR %d points of Damage.", name, (int16_t)amount); /* 1df9:0057: "%d" */
    bool clear = vm->cursor.y > 0x16;
    if (clear) {
        vm->cursor.y = 0x11;
        cok_adventure_log(game, "menu", "~Press button or enter to continue");
        if (!queen_continue(game)) return false;
    }
    vm->cursor.x = 0x26;
    cok_adventure_log(game, "print", line);
    if (!queen_print_window(game, line, 1, 0x11, 0x26, 0x16, 11, clear)) return false;
    if (!cok_combat_damage(&game->combat, m, cok_game_rules(game), amount, vm->mode)) return false;
    if (cok_field_s8(L, m->record, COK_FIELD_STATUS) == 5) cok_field_set8(L, m->record, COK_FIELD_STATUS, 4);
    queen_party_redraw(game);
    return true;
}

/* A blow's attack (148f:16e0, cok_effects_attack): false where an effect failed, which ends the run. */
static bool blow(cok_adventure *game, cok_character *m, uint8_t bonus, bool *hit)
{
    if (cok_effects_attack(&game->effects, m, bonus, hit)) return true;
    cok_adventure_effect_failed(game);
    return false;
}

static bool any_active(cok_adventure *game)
{
    const cok_character_layout *L = cok_game_rules(game)->character;
    for (size_t i = 0; i < game->party.count; ++i)
        if (cok_field_u8(L, game->party.members[i]->record, COK_FIELD_ACTIVE) != 0) return true;
    return false;
}

/* DAMAGE (6c70:22ac-260e). The amount is rolled first (op2 dice of op3 sides, plus op4), then the target is drawn
 * (one draw, though it is unused where op1 has 0x40). With op1 0x80:
 *   op1 0x40: every member in the party's order. 0x20: each is hurt whole, no save. Else each saves (type op5 & 7,
 *     bonus op1 & 15): a failed save takes half, a made one nothing, or all with 0x10 (always).
 *   op1 without 0x40, op5 0x80: the selected member. Type 0 is no save: hurt whole. Else it saves as type - 1: failed,
 *     whole; made, nothing, or half with 0x10 (the original's way round for this form).
 *   otherwise the target's member (1 the first): saves as type op5 & 7 as every member does: failed, half; made,
 *     nothing, or all with 0x10.
 * Without 0x80, op1 is the number of blows: each draws a target, attacks it (op5 the bonus) and hurts it whole on a hit;
 * the amount is rolled again after every blow, the last too. Last, if no member is active, DS:b7a7 (queen_set_lost) is
 * set and the run halted, and the three lines (6c70:256b) with their 3 s wait are shown. The selected member is restored. */
void queen_script_damage(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    uint8_t op[5];
    for (size_t i = 0; i < 5; ++i) op[i] = (uint8_t)cok_ecl_value(vm, i);
    uint8_t *saved = vm->character;
    uint16_t amount = roll_amount(game, op);
    bool all = op[0] & 0x40, always = op[0] & 0x10, made = false, hit = false;
    unsigned count = (uint8_t)cok_ecl_load_var(vm, 0x20), target = 0;
    /* One draw even where the target is not used (6c70:233a, 24b3 only with no 0x40). */
    if (!all) target = draw(game, count);
    if (op[0] & 0x80) {
        uint8_t bonus = op[0] & 15, type = op[4] & 7;
        if (all) {
            for (size_t i = 0; i < game->party.count; ++i) {
                cok_character *m = game->party.members[i];
                if (op[0] & 0x20) {
                    if (!hurt(game, m, amount)) return;
                    continue;
                }
                if (!queen_save(game, m, type, bonus, &made)) return;
                if (!made) {
                    if (!hurt(game, m, amount >> 1)) return;
                } else if (always && !hurt(game, m, amount)) {
                    return;
                }
            }
        } else if (op[4] & 0x80) {
            size_t k = cok_party_index(&game->party, saved);
            if (k < game->party.count) {
                cok_character *m = game->party.members[k];
                made = false;
                if (type != 0 && !queen_save(game, m, (uint8_t)(type - 1), bonus, &made)) return;
                if (!made) {
                    if (!hurt(game, m, amount)) return;
                } else if (always && !hurt(game, m, amount >> 1)) {
                    return;
                }
            }
        } else if (target >= 1 && target <= game->party.count) {
            cok_character *m = game->party.members[target - 1];
            if (!queen_save(game, m, type, bonus, &made)) return;
            if (!made) {
                if (!hurt(game, m, amount >> 1)) return;
            } else if (always && !hurt(game, m, amount)) {
                return;
            }
        }
    } else {
        for (unsigned n = 1; n <= op[0]; ++n) {
            target = draw(game, count);
            if (target >= 1 && target <= game->party.count) {
                cok_character *m = game->party.members[target - 1];
                if (!blow(game, m, op[4], &hit)) return;
                if (hit && !hurt(game, m, amount)) return;
            }
            amount = roll_amount(game, op);
        }
    }
    /* 6c70:252c: DS:b7a7 is set (1) and cleared by any active member. */
    bool alive = any_active(game);
    queen_set_lost(game, !alive);
    if (!alive) {
        vm->halt = true; /* 5f07:0fc4 halts the run while b7a7 is set */
        queen_full_window(game);
        static const char *const lines[3] = {"The Dark Queen sneers with pleasure", "at your meaningless demise.",
                                             "Nothing can stop her now... NOTHING!"};
        vm->cursor = (cok_text_cursor){2, 2};
        for (unsigned row = 0; row < 3; ++row) {
            cok_adventure_log(game, "print", lines[row]);
            if (!queen_print_window(game, lines[row], 2, (int)(5 + row), 0x25, 0x16, 7, true)) return;
        }
        cok_dark_queen_wait(game, 3000);
    }
    vm->character = saved;
    cok_adventure_log(game, "menu", "~Press button or enter to continue");
    queen_continue(game);
}

/* SPELL (6c70:260f): the first active member holding op1's byte among its memorized spells (+0xce + i, i 0 to 0x88,
 * compared raw: a marked spell is another value), in party order. op2 gets the index i (0xff when none); op3 the
 * position of that member (the members passed over counted; the last member's when none). No draw and no text. */
void queen_script_spell(cok_adventure *game)
{
    cok_ecl *vm = &game->vm;
    const cok_character_layout *L = cok_game_rules(game)->character;
    uint8_t wanted = (uint8_t)cok_ecl_value(vm, 0), index = 0xff, position = 0;
    bool found = false;
    for (size_t k = 0; k < game->party.count && !found; ++k) {
        const uint8_t *r = game->party.members[k]->record;
        if (cok_field_u8(L, r, COK_FIELD_ACTIVE) != 0)
            for (unsigned i = 0; i <= 0x88 && !found; ++i)
                if (r[0xce + i] == wanted) {
                    index = (uint8_t)i;
                    found = true;
                }
        if (!found && k + 1 < game->party.count) ++position;
    }
    cok_ecl_store_to(vm, 1, index);
    cok_ecl_store_to(vm, 2, position);
}
