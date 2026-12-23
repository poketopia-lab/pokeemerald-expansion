#include "global.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/team_preview.h"
#include "test/test.h"

static void PutPreviewBoxMon(u8 boxId, u8 boxPos, enum Species species, u8 level, enum Item heldItem, enum Move m0, enum Move m1, enum Type teraType)
{
    struct Pokemon mon;
    u8 tera = (u8)teraType;

    CreateMon(&mon, species, level, 31, OTID_STRUCT_PLAYER_ID);
    SetMonData(&mon, MON_DATA_HELD_ITEM, &heldItem);
    SetMonData(&mon, MON_DATA_TERA_TYPE, &tera);
    SetMonMoveSlot(&mon, m0, 0);
    SetMonMoveSlot(&mon, m1, 1);
    SetMonMoveSlot(&mon, MOVE_NONE, 2);
    SetMonMoveSlot(&mon, MOVE_NONE, 3);
    CalculateMonStats(&mon);
    gPokemonStoragePtr->boxes[boxId][boxPos] = mon.box;
}

static void CreateOpponentMon(struct Pokemon *outMon, enum Species species, enum Item item)
{
    CreateMon(outMon, species, 50, 31, OTID_STRUCT_PLAYER_ID);
    SetMonData(outMon, MON_DATA_HELD_ITEM, &item);
    CalculateMonStats(outMon);
}

TEST("CustomTeamPreview serializes real Pokemon into HPT1 v1 packet with disclosure policy")
{
    struct Pokemon player[6];
    struct Pokemon opp[6];
    u8 order[6] = { 1, 0, 2, 0, 0, 0 };
    const struct CustomMgbaExtPacket *pkt;
    u8 tera = TYPE_FIRE;
    enum Item item = ITEM_CLEAR_AMULET;

    memset(player, 0, sizeof(player));
    memset(opp, 0, sizeof(opp));

    CreateMon(&player[0], SPECIES_KORAIDON, 50, 31, OTID_STRUCT_PLAYER_ID);
    SetMonData(&player[0], MON_DATA_HELD_ITEM, &item);
    SetMonData(&player[0], MON_DATA_TERA_TYPE, &tera);
    SetMonMoveSlot(&player[0], MOVE_COLLISION_COURSE, 0);
    SetMonMoveSlot(&player[0], MOVE_PROTECT, 1);
    CalculateMonStats(&player[0]);

    CreateOpponentMon(&opp[0], SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE);
    CreateOpponentMon(&opp[1], SPECIES_SILVALLY_FAIRY, ITEM_FAIRY_MEMORY);
    CreateOpponentMon(&opp[2], SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_BAND);

    CustomMgbaExt_PublishTeamPreviewFromParties(
        player, 1, opp, 3, order, 1, 0, CUSTOM_MGBA_TAB_STATS, 4, NULL);

    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->magic, CUSTOM_MGBA_EXT_PKT_MAGIC);
    EXPECT_EQ(pkt->version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt->screenId, CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4);
    EXPECT_EQ(pkt->focusSide, 1);
    EXPECT_EQ(pkt->focusSlot, 0);
    EXPECT_EQ(pkt->detailTab, CUSTOM_MGBA_TAB_STATS);
    EXPECT_EQ(pkt->pickCount, 4);

    EXPECT_EQ(pkt->playerParty[0].species, SPECIES_KORAIDON);
    EXPECT_EQ(pkt->playerParty[0].item, ITEM_CLEAR_AMULET);
    EXPECT_EQ(pkt->playerParty[0].moves[0], MOVE_COLLISION_COURSE);
    EXPECT_EQ(pkt->playerParty[0].moves[1], MOVE_PROTECT);
    EXPECT_EQ(pkt->playerParty[0].level, 50);
    EXPECT_EQ(pkt->playerParty[0].teraType, TYPE_FIRE);
    EXPECT_EQ(pkt->playerParty[0].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt->playerParty[0].selectionOrder, 1);
    EXPECT_GT(pkt->playerParty[0].stats[0], 0);
    EXPECT_EQ(pkt->playerParty[1].species, SPECIES_NONE);

    EXPECT_EQ(pkt->opponentParty[0].species, SPECIES_ARCEUS_FAIRY);
    EXPECT_EQ(pkt->opponentParty[0].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(pkt->opponentParty[1].species, SPECIES_SILVALLY_FAIRY);
    EXPECT_EQ(pkt->opponentParty[1].typeDisplayPolicy, TYPE_DISPLAY_BASE_ONLY);
    EXPECT_EQ(pkt->opponentParty[2].species, SPECIES_URSHIFU_RAPID_STRIKE);
    EXPECT_EQ(pkt->opponentParty[2].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt->opponentParty[3].species, SPECIES_NONE);

    CustomMgbaExt_HideOverlay();
}

TEST("CustomTeamPreview InitFromBattleTeam enforces BattleTeams rules without mutating Box")
{
    struct Pokemon opp[6];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult result;
    const struct CustomTeamPreviewState *st;

    CustomSave_InitDefaults();
    ResetPokemonStorageSystem();
    memset(opp, 0, sizeof(opp));
    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = FALSE;
    rules.allowDuplicateSpecies = FALSE;
    rules.allowEggs = FALSE;
    rules.minPartySize = 4;
    rules.maxPartySize = 6;
    rules.normalizeLevel = 50;

    PutPreviewBoxMon(0, 0, SPECIES_KORAIDON, 72, ITEM_CLEAR_AMULET, MOVE_COLLISION_COURSE, MOVE_PROTECT, TYPE_FIRE);
    PutPreviewBoxMon(0, 1, SPECIES_FLUTTER_MANE, 60, ITEM_FOCUS_SASH, MOVE_MOONBLAST, MOVE_PROTECT, TYPE_FAIRY);
    PutPreviewBoxMon(0, 2, SPECIES_INCINEROAR, 65, ITEM_SITRUS_BERRY, MOVE_FAKE_OUT, MOVE_PROTECT, TYPE_GRASS);
    PutPreviewBoxMon(0, 3, SPECIES_RILLABOOM, 58, ITEM_ASSAULT_VEST, MOVE_FAKE_OUT, MOVE_CLOSE_COMBAT, TYPE_FIRE);

    CustomOwnedItems_GrantItem(ITEM_CLEAR_AMULET);
    CustomOwnedItems_GrantItem(ITEM_FOCUS_SASH);
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);
    CustomOwnedItems_GrantItem(ITEM_ASSAULT_VEST);

    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 0, 0, 0), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 1, 0, 1), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 2, 0, 2), TRUE);
    EXPECT_EQ(CustomBattleTeams_TryRegister(0, 3, 0, 3), TRUE);

    /* Duplicate item override on slot 1 must fail entry validation */
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 1, ITEM_CLEAR_AMULET), TRUE);
    EXPECT_EQ(CustomTeamPreview_InitFromBattleTeam(0, &rules, opp, 0, 4, &result), FALSE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_ERR_DUPLICATE_ITEM);
    EXPECT_EQ(result.dupItem, ITEM_CLEAR_AMULET);

    /* Restore unique item override -> Init succeeds with Lv50 copies; Box stays Lv72 */
    EXPECT_EQ(CustomBattleTeams_TrySetHeldItemOverride(0, 1, ITEM_FOCUS_SASH), TRUE);
    EXPECT_EQ(CustomTeamPreview_InitFromBattleTeam(0, &rules, opp, 0, 4, &result), TRUE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_OK);

    st = CustomTeamPreview_GetState();
    EXPECT_EQ(st->active, TRUE);
    EXPECT_EQ(st->teamId, 0);
    EXPECT_EQ(st->playerCount, 4);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->playerParty[0], MON_DATA_LEVEL), 50);
    EXPECT_EQ(GetLevelFromBoxMonExp(&gPokemonStoragePtr->boxes[0][0]), 72);
}

TEST("CustomTeamPreview interactive StepInput handles cursor, virtual X/Y, B undo/cancel, and START confirm")
{
    struct Pokemon player[6];
    struct Pokemon opp[6];
    const struct CustomTeamPreviewState *st;
    const struct CustomMgbaExtPacket *pkt;
    static const enum Species sPlayerSpecies[6] = {
        SPECIES_KORAIDON, SPECIES_FLUTTER_MANE, SPECIES_INCINEROAR,
        SPECIES_RILLABOOM, SPECIES_URSHIFU_RAPID_STRIKE, SPECIES_AMOONGUSS
    };
    static const enum Item sPlayerItems[6] = {
        ITEM_CLEAR_AMULET, ITEM_FOCUS_SASH, ITEM_SITRUS_BERRY,
        ITEM_ASSAULT_VEST, ITEM_CHOICE_SCARF, ITEM_ROCKY_HELMET
    };
    u32 i;

    for (i = 0; i < 6; i++)
    {
        CreateMon(&player[i], sPlayerSpecies[i], 50, 31, OTID_STRUCT_PLAYER_ID);
        SetMonData(&player[i], MON_DATA_HELD_ITEM, &sPlayerItems[i]);
        CalculateMonStats(&player[i]);
        CreateOpponentMon(&opp[i], SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE);
    }

    EXPECT_EQ(CustomTeamPreview_InitFromParties(player, 6, opp, 6, 4, NULL), TRUE);
    CustomTeamPreview_Publish();
    st = CustomTeamPreview_GetState();

    /* Virtual [X] rising edge toggles detail tab MOVES -> STATS; holding X does not re-toggle */
    EXPECT_EQ(CustomTeamPreview_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(st->detailTab, CUSTOM_MGBA_TAB_STATS);
    EXPECT_EQ(CustomTeamPreview_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(st->detailTab, CUSTOM_MGBA_TAB_STATS);
    EXPECT_EQ(CustomTeamPreview_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(st->detailTab, CUSTOM_MGBA_TAB_MOVES);
    EXPECT_EQ(CustomTeamPreview_StepInput(0, 0), TRUE);

    /* Pick slots 0, 2, 4, 5 via D-Pad + A */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 0 (#1) */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 1 */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 2 */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 2 (#2) */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 3 */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 4 */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 4 (#3) */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 5 */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 5 (#4) */
    EXPECT_EQ(st->selectedCount, 4);

    /* Virtual [Y] on focused slot 5 (#4) promotes it ahead of slot 4 (#3) */
    EXPECT_EQ(CustomTeamPreview_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(st->selectedSlots[0], 0);
    EXPECT_EQ(st->selectedSlots[1], 2);
    EXPECT_EQ(st->selectedSlots[2], 5);
    EXPECT_EQ(st->selectedSlots[3], 4);
    EXPECT_EQ(st->selectionOrder[5], 3);
    EXPECT_EQ(st->selectionOrder[4], 4);

    /* B pops last pick (slot 4), then re-pick slot 1 instead */
    EXPECT_EQ(CustomTeamPreview_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(st->selectedCount, 3);
    EXPECT_EQ(st->selectionOrder[4], 0);
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* wrap -> slot 0 */
    EXPECT_EQ(CustomTeamPreview_StepInput(DPAD_DOWN, 0), TRUE);             /* slot 1 */
    EXPECT_EQ(CustomTeamPreview_StepInput(A_BUTTON, 0), TRUE);              /* pick slot 1 (#4) */
    EXPECT_EQ(st->selectedCount, 4);

    /* START confirms and builds ordered Lv50 entry party [slot0, slot2, slot5, slot1] */
    EXPECT_EQ(CustomTeamPreview_StepInput(START_BUTTON, 0), FALSE);
    EXPECT_EQ(st->active, FALSE);
    EXPECT_EQ(st->confirmed, TRUE);
    EXPECT_EQ(st->builtEntryCount, 4);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->builtEntryParty[0], MON_DATA_SPECIES), SPECIES_KORAIDON);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->builtEntryParty[1], MON_DATA_SPECIES), SPECIES_INCINEROAR);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->builtEntryParty[2], MON_DATA_SPECIES), SPECIES_AMOONGUSS);
    EXPECT_EQ(GetMonData((struct Pokemon *)&st->builtEntryParty[3], MON_DATA_SPECIES), SPECIES_FLUTTER_MANE);

    pkt = CustomMgbaExt_GetLastPacket();
    EXPECT_EQ(pkt->screenId, CUSTOM_MGBA_CMD_HIDE);

    /* Fresh session: pressing B with 0 picks cancels and hides overlay */
    EXPECT_EQ(CustomTeamPreview_InitFromParties(player, 6, opp, 6, 4, NULL), TRUE);
    EXPECT_EQ(CustomTeamPreview_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(st->cancelled, TRUE);
    EXPECT_EQ(st->confirmed, FALSE);
}
