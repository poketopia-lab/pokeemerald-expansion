#include "global.h"
#include "decompress.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/species.h"
#include "custom/colosseum.h"
#include "custom/colosseum_bg.h"
#include "custom/save_data.h"
#include "test/test.h"

#if CUSTOM_COLOSSEUM

static void ResetColosseumBgTestEnv(void)
{
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    CustomColosseum_SetSandboxUnlocked(TRUE);
}

TEST("CustomColosseumBg: all 8 cups expose valid normal and leader assets within GBA limits")
{
    u32 cup;
    u32 other;

    for (cup = 0; cup < CUSTOM_COLOSSEUM_COUNT; cup++)
    {
        const struct CustomColosseumBattleBg *normalBg = CustomColosseumBg_GetForCup((enum CustomColosseumId)cup, FALSE);
        const struct CustomColosseumBattleBg *leaderBg = CustomColosseumBg_GetForCup((enum CustomColosseumId)cup, TRUE);
        u32 tilesUncompressedSize;
        u32 mapUncompressedSize;

        EXPECT_NE(normalBg, NULL);
        EXPECT_NE(leaderBg, NULL);
        EXPECT_NE(normalBg->tileset, NULL);
        EXPECT_NE(normalBg->tilemap, NULL);
        EXPECT_NE(normalBg->palette, NULL);
        EXPECT_NE(leaderBg->palette, NULL);

        // Normal and Leader share compressed tileset + tilemap and swap only palette.
        EXPECT_EQ(normalBg->tileset, leaderBg->tileset);
        EXPECT_EQ(normalBg->tilemap, leaderBg->tilemap);
        EXPECT_NE(normalBg->palette, leaderBg->palette);

        // Verify GBA VRAM/decompression size contracts directly from compressed headers.
        tilesUncompressedSize = GetDecompressedDataSize(normalBg->tileset);
        mapUncompressedSize = GetDecompressedDataSize(normalBg->tilemap);
        EXPECT_GT(tilesUncompressedSize, 0u);
        EXPECT_LT(tilesUncompressedSize, MAX_DECOMPRESSION_BUFFER_SIZE);
        EXPECT_EQ(mapUncompressedSize, 0x1000u);

        // Each cup must have distinct artwork and palettes from every other cup.
        for (other = cup + 1; other < CUSTOM_COLOSSEUM_COUNT; other++)
        {
            const struct CustomColosseumBattleBg *otherNormal = CustomColosseumBg_GetForCup((enum CustomColosseumId)other, FALSE);
            const struct CustomColosseumBattleBg *otherLeader = CustomColosseumBg_GetForCup((enum CustomColosseumId)other, TRUE);
            EXPECT_NE(normalBg->tileset, otherNormal->tileset);
            EXPECT_NE(normalBg->tilemap, otherNormal->tilemap);
            EXPECT_NE(normalBg->palette, otherNormal->palette);
            EXPECT_NE(leaderBg->palette, otherLeader->palette);
        }
    }

    // Out-of-range guards must return NULL.
    EXPECT_EQ(CustomColosseumBg_GetForCup(CUSTOM_COLOSSEUM_COUNT, FALSE), NULL);
    EXPECT_EQ(CustomColosseumBg_GetForCup((enum CustomColosseumId)0xFF, TRUE), NULL);
}

TEST("CustomColosseumBg: active hook switches cleanly between idle, regular rounds, and Battle 7 Leader")
{
    u32 cup;
    u32 round;
    enum CustomColosseumResult res;

    ResetColosseumBgTestEnv();

    // Idle outside a Colosseum run must return NULL.
    EXPECT_EQ(CustomColosseumBg_GetActive(), NULL);

    CustomColosseum_BuildRentalTeam(0, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY, gParties[B_TRAINER_PLAYER]);
    CalculatePlayerPartyCount();

    for (cup = 0; cup < CUSTOM_COLOSSEUM_COUNT; cup++)
    {
        enum CustomColosseumEntrySource src = (cup == CUSTOM_COLOSSEUM_FACTORY)
            ? CUSTOM_COLOSSEUM_ENTRY_RENTAL
            : CUSTOM_COLOSSEUM_ENTRY_PARTY;
        res = CustomColosseum_StartRun(
            (enum CustomColosseumId)cup,
            CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD,
            src,
            0,
            NULL);
        EXPECT_EQ(res, CUSTOM_COLOSSEUM_OK);

        // Before BeginBattleContext(), override must remain inactive.
        EXPECT_EQ(CustomColosseumBg_GetActive(), NULL);

        for (round = 0; round < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; round++)
        {
            const struct CustomColosseumBattleBg *expected = CustomColosseumBg_GetForCup(
                (enum CustomColosseumId)cup,
                round == CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX);

            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            CustomColosseum_BeginBattleContext();
            EXPECT_EQ(CustomColosseumBg_GetActive(), expected);
            CustomColosseum_EndBattleContext();
            EXPECT_EQ(CustomColosseumBg_GetActive(), NULL);

            res = CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON);
            EXPECT_EQ(res, CUSTOM_COLOSSEUM_OK);
        }
    }

    CustomColosseum_AbortRun();
    EXPECT_EQ(CustomColosseumBg_GetActive(), NULL);
}

#endif // CUSTOM_COLOSSEUM
