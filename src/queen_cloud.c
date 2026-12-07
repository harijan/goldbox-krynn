#include "queen.h"

#include "cloud.h"
#include "combat.h"
#include "ecl.h"
#include "field.h"
#include "round.h"

/* The Dark Queen of Krynn's clouds (part 39): the round's clouds (148f:2817, the drawing's round_clouds) and the square
 * test (148f:12ab, the drawing's square). Part 39a moves round.c's stops here unchanged: a cloud or a pool at the round's
 * end stops, and the square's cloud kinds 0x1b and 0x1c, the kind 0x1d at a step, and acid stop. Part 39d fills in the
 * clouds (the cloud spells, the list's aging) and part 39e the square's branches; keep each body short for their diffs. */

/* 148f:2817, the round's clouds: none (combat->clouds NULL) runs cok_cloud_round; a cloud stops, cited. */
bool queen_round_clouds(cok_adventure *game)
{
    if (game->combat.clouds != NULL)
        return cok_adventure_not_yet(game, "round's end", "dqk 148f:2817 (the round's clouds, part 39)");
    return cok_cloud_round(game);
}

/* 148f:12ab (rec, save, round_end): a record that can act (+0x18b) reads its footprint's marks (cok_combat_marks, probe 8:
 * 5837:0bd1). save is not read yet (part 39e's cough). */
bool queen_square(cok_adventure *game, cok_character *c, bool save, bool round_end)
{
    (void)save;
    const cok_rules *rules = cok_game_rules(game);
    const cok_character_layout *L = rules->character;
    if (cok_field_u8(L, c->record, COK_FIELD_ACTIVE) == 0) return true;
    uint8_t kind;
    bool acid;
    if (!cok_combat_marks(&game->combat, rules, c->record, 8, &kind, &acid)) {
        cok_adventure_fail(game, COK_ECL_UNDEFINED, "%s",
                           "a size past the footprints is read after them (6beb:0c9d)");
        return false;
    }
    if (kind == 0x1b || kind == 0x1c || (kind == 0x1d && !round_end) || acid)
        return cok_adventure_not_yet(game, round_end ? "round's end" : "the step's square",
                                     "dqk 148f:12ab (a cloud or a pool's terrain at the square, part 39)");
    return true;
}
