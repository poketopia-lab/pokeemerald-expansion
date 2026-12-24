#include "global.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/mgba_ext.h"
#include "test/test.h"

#if CUSTOM_MGBA_EXT

TEST("Custom mGBA ext resolves 3-value TypeDisplayPolicy per species")
{
    // Arceus hides type to protect Plate mindgames.
    EXPECT_EQ(CustomMgbaExt_GetTypeDisplayPolicy(SPECIES_ARCEUS_NORMAL), TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(CustomMgbaExt_GetTypeDisplayPolicy(SPECIES_ARCEUS_FAIRY), TYPE_DISPLAY_HIDDEN);

    // Silvally discloses base Normal type only.
    EXPECT_EQ(CustomMgbaExt_GetTypeDisplayPolicy(SPECIES_SILVALLY_NORMAL), TYPE_DISPLAY_BASE_ONLY);
    EXPECT_EQ(CustomMgbaExt_GetTypeDisplayPolicy(SPECIES_SILVALLY_FAIRY), TYPE_DISPLAY_BASE_ONLY);

    // Urshifu styles and standard species remain public.
    EXPECT_EQ(CustomMgbaExt_GetTypeDisplayPolicy(SPECIES_URSHIFU_SINGLE_STRIKE), TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(CustomMgbaExt_GetTypeDisplayPolicy(SPECIES_URSHIFU_RAPID_STRIKE), TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(CustomMgbaExt_GetTypeDisplayPolicy(SPECIES_KORAIDON), TYPE_DISPLAY_PUBLIC);
}

TEST("Custom mGBA ext probe returns FALSE safely on stock mGBA")
{
    // Headless mgba-rom-test does not implement Poketopia I/O registers.
    EXPECT_EQ(CustomMgbaExt_Probe(), FALSE);
}

TEST("Custom mGBA ext publishes valid HPT1 v4 Team Preview packet and hides cleanly")
{
    const struct CustomMgbaExtPacket *pkt;
    u32 seqBefore;

    CustomMgbaExt_PublishTeamPreviewDemo(0, 0, CUSTOM_MGBA_TAB_MOVES);
    pkt = CustomMgbaExt_GetLastPacket();
    seqBefore = pkt->sequence;

    EXPECT_EQ(pkt->magic, CUSTOM_MGBA_EXT_PKT_MAGIC);
    EXPECT_EQ(pkt->version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt->screenId, CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4);
    EXPECT_EQ(pkt->focusSide, 0);
    EXPECT_EQ(pkt->focusSlot, 0);
    EXPECT_EQ(pkt->detailTab, CUSTOM_MGBA_TAB_MOVES);
    EXPECT_EQ(pkt->pickCount, 4);
    // First byte of UTF-8 'ポ' is 0xE3.
    EXPECT_EQ(pkt->titleUtf8[0], 0xE3);

    // Verify opponent disclosure policies match species rules.
    EXPECT_EQ(pkt->opponentParty[0].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);    // Arceus Fairy
    EXPECT_EQ(pkt->opponentParty[1].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);    // Urshifu Rapid
    EXPECT_EQ(pkt->opponentParty[2].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);    // Urshifu Single
    EXPECT_EQ(pkt->opponentParty[4].typeDisplayPolicy, TYPE_DISPLAY_BASE_ONLY); // Silvally Fairy

    // Demo opponents are redacted exactly like live opponents.
    EXPECT_EQ(pkt->opponentParty[0].species, SPECIES_ARCEUS_NORMAL);
    EXPECT_EQ(pkt->opponentParty[0].type1, TYPE_MYSTERY);
    EXPECT_EQ(pkt->opponentParty[0].item, ITEM_NONE);
    EXPECT_EQ(pkt->opponentParty[4].species, SPECIES_SILVALLY_NORMAL);
    EXPECT_EQ(pkt->opponentParty[4].type1, TYPE_NORMAL);
    EXPECT_EQ(pkt->opponentParty[1].moves[0], MOVE_NONE);

    CustomMgbaExt_HideOverlay();
    EXPECT_EQ(pkt->screenId, CUSTOM_MGBA_CMD_HIDE);
    EXPECT_EQ(pkt->sequence, seqBefore + 1);
}

#endif // CUSTOM_MGBA_EXT
