#include "global.h"
#include "item.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "pokemon_summary_screen.h"
#include "string_util.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/mgba_ext.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/summary_ui.h"
#include "test/test.h"

#if CUSTOM_MGBA_EXT && CUSTOM_SUMMARY_HD_UI

static void DummySummaryCallback(void)
{
}

static void SetupSummaryMon(struct Pokemon *mon, enum Species species, u8 level,
                            enum Item heldItem, u8 birthNature, u8 mintNature,
                            enum Move m0, enum Move m1, enum Move m2, enum Move m3)
{
    static const u8 sEvFields[6] = {
        MON_DATA_HP_EV, MON_DATA_ATK_EV, MON_DATA_DEF_EV,
        MON_DATA_SPATK_EV, MON_DATA_SPDEF_EV, MON_DATA_SPEED_EV,
    };
    u8 tera = TYPE_FLYING;
    u8 pts[6] = { 2, 0, 0, 32, 0, 32 };
    u8 iv = MAX_PER_STAT_IVS;
    u32 pid = 2500u + (u32)(birthNature % NUM_NATURES);
    u32 s;

    CreateMonWithIVs(mon, species, level, pid, OTID_STRUCT_PLAYER_ID, iv);
    SetMonData(mon, MON_DATA_HELD_ITEM, &heldItem);
    SetMonData(mon, MON_DATA_HIDDEN_NATURE, &mintNature);
    SetMonData(mon, MON_DATA_TERA_TYPE, &tera);
    for (s = 0; s < NUM_STATS; s++)
        SetMonData(mon, sEvFields[s], &pts[s]);
    SetMonMoveSlot(mon, m0, 0);
    SetMonMoveSlot(mon, m1, 1);
    SetMonMoveSlot(mon, m2, 2);
    SetMonMoveSlot(mon, m3, 3);
    CalculateMonStats(mon);
}

TEST("CustomSummaryUi: IsSupportedMode filters player summary modes and TryStart bypasses stock mGBA")
{
    struct Pokemon party[2];

    CustomSave_InitDefaults();
    memset(party, 0, sizeof(party));
    SetupSummaryMon(&party[0], SPECIES_RAICHU, 50, ITEM_AIR_BALLOON, NATURE_BRAVE, NATURE_TIMID,
                    MOVE_FAKE_OUT, MOVE_THUNDERBOLT, MOVE_VOLT_SWITCH, MOVE_ENCORE);

    EXPECT_EQ(CustomSummaryUi_IsSupportedMode(SUMMARY_MODE_NORMAL), TRUE);
    EXPECT_EQ(CustomSummaryUi_IsSupportedMode(SUMMARY_MODE_LOCK_MOVES), TRUE);
    EXPECT_EQ(CustomSummaryUi_IsSupportedMode(SUMMARY_MODE_BOX), TRUE);
    EXPECT_EQ(CustomSummaryUi_IsSupportedMode(SUMMARY_MODE_BOX_CURSOR), TRUE);
    EXPECT_EQ(CustomSummaryUi_IsSupportedMode(SUMMARY_MODE_SELECT_MOVE), FALSE);
    EXPECT_EQ(CustomSummaryUi_IsSupportedMode(SUMMARY_MODE_RELEARNER_BATTLE), FALSE);
    EXPECT_EQ(CustomSummaryUi_IsSupportedMode(SUMMARY_MODE_RELEARNER_CONTEST), FALSE);

    /* Under stock mGBA test runner (Probe() == FALSE), TryStart always yields to vanilla. */
    EXPECT_EQ(CustomMgbaExt_Probe(), FALSE);
    EXPECT_EQ(CustomSummaryUi_TryStart(SUMMARY_MODE_NORMAL, party, 0, 0, DummySummaryCallback), FALSE);
}

TEST("CustomSummaryUi: BuildPacket serializes HPTI 464B with Mint nature, stats, moves, and BoxMon support")
{
    struct Pokemon party[2];
    struct BoxPokemon boxMons[3];
    struct CustomMgbaSummaryPacket pkt;
    const struct CustomMgbaSummaryPacket *published;
    static const u8 sNick[] = _("SPARKY");

    CustomSave_InitDefaults();
    memset(party, 0, sizeof(party));
    SetupSummaryMon(&party[0], SPECIES_RAICHU, 50, ITEM_AIR_BALLOON, NATURE_BRAVE, NATURE_TIMID,
                    MOVE_FAKE_OUT, MOVE_THUNDERBOLT, MOVE_VOLT_SWITCH, MOVE_ENCORE);
    SetMonData(&party[0], MON_DATA_NICKNAME, sNick);
    SetupSummaryMon(&party[1], SPECIES_CHARIZARD, 50, ITEM_NONE, NATURE_TIMID, NATURE_TIMID,
                    MOVE_HEAT_WAVE, MOVE_AIR_SLASH, MOVE_NONE, MOVE_NONE);

    EXPECT_EQ(CustomSummaryUi_InitState(SUMMARY_MODE_NORMAL, party, 0, 1, DummySummaryCallback), TRUE);
    CustomSummaryUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_SUMMARY_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_SUMMARY_UI_V1);
    EXPECT_EQ(pkt.page, CUSTOM_MGBA_SUMMARY_PAGE_INFO);
    EXPECT_EQ(pkt.monIndex, 0u);
    EXPECT_EQ(pkt.monCount, 2u);
    EXPECT_EQ(pkt.monOrdinal, 1u);
    EXPECT_EQ(pkt.species, SPECIES_RAICHU);
    EXPECT_EQ(pkt.heldItem, ITEM_AIR_BALLOON);
    EXPECT_EQ(pkt.birthNature, NATURE_BRAVE);
    EXPECT_EQ(pkt.effectiveNature, NATURE_TIMID);
    EXPECT_EQ(pkt.teraType, TYPE_FLYING);
    EXPECT_EQ(pkt.moveCount, 4u);
    EXPECT_EQ(pkt.moves[0].moveId, MOVE_FAKE_OUT);
    EXPECT_EQ(pkt.moves[1].moveId, MOVE_THUNDERBOLT);
    EXPECT_EQ(pkt.evs[3], 32u);
    EXPECT_EQ(pkt.evs[5], 32u);
    EXPECT_EQ(pkt.evTotal, 66u);
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_SUMMARY_FLAG_CAN_REORDER, 0u);
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_SUMMARY_FLAG_CHAMPIONS_EV, 0u);
    EXPECT_EQ(pkt.nicknameUtf8[0], 'S');
    EXPECT_EQ(pkt.nicknameUtf8[5], 'Y');
    EXPECT_EQ(pkt.nicknameUtf8[6], 0);

    CustomMgbaExt_PublishSummaryUi(&pkt);
    published = CustomMgbaExt_GetLastSummaryPacket();
    EXPECT_EQ(published->magic, CUSTOM_MGBA_EXT_SUMMARY_MAGIC);
    EXPECT_EQ(published->species, SPECIES_RAICHU);

    /* BoxMon mode skips empty slots (slot 1 empty, slots 0 and 2 valid) and locks move reorder. */
    memset(boxMons, 0, sizeof(boxMons));
    boxMons[0] = party[0].box;
    boxMons[2] = party[1].box;
    EXPECT_EQ(CustomSummaryUi_InitState(SUMMARY_MODE_BOX, boxMons, 0, 2, DummySummaryCallback), TRUE);
    CustomSummaryUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.monCount, 2u);
    EXPECT_EQ(pkt.monIndex, 0u);
    EXPECT_NE(pkt.flags & CUSTOM_MGBA_SUMMARY_FLAG_IS_BOX_MON, 0u);
    EXPECT_EQ(pkt.flags & CUSTOM_MGBA_SUMMARY_FLAG_CAN_REORDER, 0u);

    /* DPAD_DOWN skips empty slot 1 straight to Charizard at slot 2. */
    EXPECT_EQ(CustomSummaryUi_StepInput(DPAD_DOWN), TRUE);
    EXPECT_EQ(CustomSummaryUi_GetState()->monIndex, 2u);
    CustomSummaryUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.species, SPECIES_CHARIZARD);
    EXPECT_EQ(pkt.monOrdinal, 2u);
}

TEST("CustomSummaryUi: StepInput switches pages, swaps moves with PP bonuses, respects LOCK_MOVES, and sets gLastViewedMonIndex")
{
    struct Pokemon party[2];
    u8 ppBonus;
    u8 pp0Before;
    u8 pp1Before;

    CustomSave_InitDefaults();
    memset(party, 0, sizeof(party));
    SetupSummaryMon(&party[0], SPECIES_RAICHU, 50, ITEM_NONE, NATURE_TIMID, NATURE_TIMID,
                    MOVE_FAKE_OUT, MOVE_THUNDERBOLT, MOVE_VOLT_SWITCH, MOVE_ENCORE);
    SetupSummaryMon(&party[1], SPECIES_CHARIZARD, 50, ITEM_NONE, NATURE_TIMID, NATURE_TIMID,
                    MOVE_HEAT_WAVE, MOVE_AIR_SLASH, MOVE_TAILWIND, MOVE_PROTECT);

    /* Give slot 0 PP Up bonus = 3 (0x03) and slot 1 bonus = 1 (0x04 -> combined 0x07), distinct current PP. */
    ppBonus = 0x07u;
    pp0Before = 11u;
    pp1Before = 19u;
    SetMonData(&party[0], MON_DATA_PP_BONUSES, &ppBonus);
    SetMonData(&party[0], MON_DATA_PP1, &pp0Before);
    SetMonData(&party[0], MON_DATA_PP2, &pp1Before);

    EXPECT_EQ(CustomSummaryUi_InitState(SUMMARY_MODE_NORMAL, party, 0, 1, DummySummaryCallback), TRUE);

    /* Switch to Page 1 (Moves), start swap on slot 0, move to slot 1, confirm swap. */
    EXPECT_EQ(CustomSummaryUi_StepInput(R_BUTTON), TRUE);
    EXPECT_EQ(CustomSummaryUi_GetState()->page, CUSTOM_MGBA_SUMMARY_PAGE_MOVES);
    EXPECT_EQ(CustomSummaryUi_StepInput(A_BUTTON), TRUE);
    EXPECT_EQ(CustomSummaryUi_GetState()->swapSrcSlot, 0u);
    EXPECT_EQ(CustomSummaryUi_StepInput(DPAD_DOWN), TRUE);
    EXPECT_EQ(CustomSummaryUi_GetState()->moveCursor, 1u);
    EXPECT_EQ(CustomSummaryUi_StepInput(A_BUTTON), TRUE);
    EXPECT_EQ(CustomSummaryUi_GetState()->swapSrcSlot, 0xFFu);

    /* Verify move IDs, current PPs, and 2-bit PP bonus nibbles swapped cleanly (0x07 -> 0x0D). */
    EXPECT_EQ(GetMonData(&party[0], MON_DATA_MOVE1), MOVE_THUNDERBOLT);
    EXPECT_EQ(GetMonData(&party[0], MON_DATA_MOVE2), MOVE_FAKE_OUT);
    EXPECT_EQ(GetMonData(&party[0], MON_DATA_PP1), 19u);
    EXPECT_EQ(GetMonData(&party[0], MON_DATA_PP2), 11u);
    EXPECT_EQ(GetMonData(&party[0], MON_DATA_PP_BONUSES), 0x0Du);

    /* Starting a swap then pressing B cancels swap without exiting. */
    EXPECT_EQ(CustomSummaryUi_StepInput(A_BUTTON), TRUE);
    EXPECT_EQ(CustomSummaryUi_GetState()->swapSrcSlot, 1u);
    EXPECT_EQ(CustomSummaryUi_StepInput(B_BUTTON), TRUE);
    EXPECT_EQ(CustomSummaryUi_GetState()->swapSrcSlot, 0xFFu);

    /* Back to Page 0, move to Charizard (slot 1), press B -> exits and records gLastViewedMonIndex = 1. */
    EXPECT_EQ(CustomSummaryUi_StepInput(L_BUTTON), TRUE);
    EXPECT_EQ(CustomSummaryUi_StepInput(DPAD_DOWN), TRUE);
    EXPECT_EQ(CustomSummaryUi_StepInput(B_BUTTON), FALSE);
    EXPECT_EQ(gLastViewedMonIndex, 1u);

    /* LOCK_MOVES forbids swap on Page 1 cleanly. */
    EXPECT_EQ(CustomSummaryUi_InitState(SUMMARY_MODE_LOCK_MOVES, party, 0, 1, DummySummaryCallback), TRUE);
    EXPECT_EQ(CustomSummaryUi_StepInput(R_BUTTON), TRUE);
    EXPECT_EQ(CustomSummaryUi_StepInput(A_BUTTON), TRUE);
    EXPECT_EQ(CustomSummaryUi_GetState()->swapSrcSlot, 0xFFu);
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_SUMMARY_HD_UI
