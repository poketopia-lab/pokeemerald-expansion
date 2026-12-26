#ifndef GUARD_CUSTOM_COLOSSEUM_BG_H
#define GUARD_CUSTOM_COLOSSEUM_BG_H

#include "global.h"
#include "custom/colosseum.h"

/*
 * Dedicated GBA battle background assets for a single Poketopia Colosseum
 * battle (normal round or Battle 7 Leader round).
 *
 * Asset invariants:
 *   - tileset : .4bpp.smol compressed tiles (uncompressed <= 511 tiles < 0x4000 B).
 *   - tilemap : .smolTM compressed 64x32 tilemap (4,096 B uncompressed, SB0 + SB1).
 *   - palette : .gbapal 48-color (3 x 16) palette loaded to BG_PLTT_ID(2..4);
 *               banks 2..3 render the arena while bank 4 serves BattleIntroSlide3.
 */
struct CustomColosseumBattleBg
{
    const u32 *tileset;
    const u32 *tilemap;
    const u16 *palette;
};

/*
 * Returns the battle background asset descriptor for a specific Colosseum cup
 * and round type (normal round vs Battle 7 Leader).
 *
 * Params:
 *   colosseumId - Target Colosseum cup in [0, CUSTOM_COLOSSEUM_COUNT).
 *   isLeader    - TRUE for Battle 7 Leader palette variant; FALSE for regular rounds.
 * Returns:
 *   Read-only pointer to static CustomColosseumBattleBg, or NULL if colosseumId
 *   is out of range (or CUSTOM_COLOSSEUM is FALSE).
 * Preconditions:
 *   None (pure static table lookup).
 * Postconditions:
 *   Returned normal and leader descriptors for the same cup share tileset/tilemap
 *   pointers and differ only in palette.
 */
const struct CustomColosseumBattleBg *CustomColosseumBg_GetForCup(
    enum CustomColosseumId colosseumId,
    bool32 isLeader);

/*
 * Resolves the active Colosseum battle background override for the current
 * battle, if any.
 *
 * Returns:
 *   Read-only pointer to the active cup's normal or leader CustomColosseumBattleBg
 *   when CustomColosseum_IsBattleActive() is TRUE and no test-runner environment
 *   override is active; NULL otherwise (caller falls back to vanilla battle_bg.c).
 * Preconditions:
 *   Safe to call from any battle setup, move-anim restore, terrain restore, or
 *   intro-slide hook; returns NULL outside Colosseum battles.
 * Postconditions:
 *   Does not mutate Colosseum run state or VRAM.
 */
const struct CustomColosseumBattleBg *CustomColosseumBg_GetActive(void);

#endif // GUARD_CUSTOM_COLOSSEUM_BG_H
