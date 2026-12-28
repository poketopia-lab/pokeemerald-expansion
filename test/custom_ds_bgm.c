#include "global.h"
#include "gba/m4a_internal.h"
#include "constants/songs.h"
#include "test/test.h"

#if CUSTOM_DS_BGM

TEST("CustomDsBgm: all 142 imported DP/PL/HGSS tracks are registered in gSongTable")
{
    u32 songId;

    EXPECT_EQ(MUS_CUSTOM_DS_FIRST, PH_NURSE_SOLO + 1);
    EXPECT_EQ(MUS_CUSTOM_DS_COUNT, 142);
    EXPECT_EQ(MUS_CUSTOM_DS_LAST, MUS_CUSTOM_DS_FIRST + MUS_CUSTOM_DS_COUNT - 1);

    for (songId = MUS_CUSTOM_DS_FIRST; songId <= MUS_CUSTOM_DS_LAST; songId++)
    {
        const struct Song *entry = &gSongTable[songId];
        EXPECT(entry->header != NULL);
        EXPECT(entry->ms == 0 || entry->ms == 2);
        EXPECT_EQ(entry->ms, entry->me);
    }
}

TEST("CustomDsBgm: key DP/PL/HGSS battle and facility tracks resolve cleanly")
{
    static const u16 sSampleSongs[] = {
        MUS_DP_VS_CHAMPION,
        MUS_DP_VS_GYM_LEADER,
        MUS_DP_VS_ELITE_FOUR,
        MUS_DP_VS_ARCEUS,
        MUS_PL_VS_GIRATINA,
        MUS_PL_VS_REGI,
        MUS_HG_VS_CHAMPION,
        MUS_HG_VS_GYM_LEADER,
        MUS_HG_VS_GYM_LEADER_KANTO,
        MUS_HG_VS_FRONTIER_BRAIN,
        MUS_HG_VS_HO_OH,
        MUS_HG_VS_LUGIA,
        MUS_HG_B_TOWER,
        MUS_HG_B_FACTORY,
        MUS_DP_HEAL,
        MUS_HG_LEVEL_UP,
    };
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sSampleSongs); i++)
    {
        u16 id = sSampleSongs[i];
        EXPECT_GE(id, MUS_CUSTOM_DS_FIRST);
        EXPECT_LE(id, MUS_CUSTOM_DS_LAST);
        EXPECT(gSongTable[id].header != NULL);
    }

    EXPECT_EQ(gSongTable[MUS_HG_VS_CHAMPION].ms, 0);
    EXPECT_EQ(gSongTable[MUS_DP_HEAL].ms, 2);
    EXPECT_EQ(gSongTable[MUS_HG_LEVEL_UP].ms, 2);
}

#endif // CUSTOM_DS_BGM
