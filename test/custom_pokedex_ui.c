#include "global.h"
#include "battle.h"
#include "event_data.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "task.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/balance.h"
#include "custom/box_ui.h"
#include "custom/editor_session.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor_ui.h"
#include "custom/passive.h"
#include "custom/pokedex_ui.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#include "custom/state_editor_ui.h"
#include "test/test.h"

#if CUSTOM_POKEDEX_HD_UI && CUSTOM_MGBA_EXT

static void ResetPokedexTestEnv(void)
{
    CustomPokedexUi_CloseImmediate();
    CustomEditorSession_End();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    memset(gPokemonStoragePtr, 0, sizeof(*gPokemonStoragePtr));
    ResetTasks();
}

static void SeedPartyMon(u8 slot, enum Species species, u8 level)
{
    CreateMon(&gParties[B_TRAINER_PLAYER][slot], species, level, 0, OTID_STRUCT_PLAYER_ID);
}

TEST("CustomPokedexUi: HPTK packet ABI, full NatDex catalog, sort, and rule-axis switch")
{
    struct CustomMgbaPokedexPacket pkt;
    u16 firstSpecies;

    ResetPokedexTestEnv();
    EXPECT_EQ(sizeof(pkt), 464u);

    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_NONE, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_POKEDEX_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_POKEDEX_V1);
    EXPECT_EQ(pkt.mode, CUSTOM_POKEDEX_MODE_FULL);
    EXPECT_GT(pkt.totalListCount, 900u);
    EXPECT_EQ(pkt.listVisibleCount, CUSTOM_MGBA_POKEDEX_LIST_VISIBLE);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_BULBASAUR);
    EXPECT_EQ(pkt.natDexNum, 1u);
    firstSpecies = pkt.currentSpecies;

    // RIGHT jumps 10 entries cleanly.
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.listCursor, 10u);

    // SELECT cycles sort mode (NATDEX -> RANK_DESC) while preserving selected species.
    firstSpecies = pkt.currentSpecies;
    EXPECT_EQ(CustomPokedexUi_StepInput(SELECT_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sortMode, CUSTOM_POKEDEX_SORT_RANK_DESC);
    EXPECT_EQ(pkt.currentSpecies, firstSpecies);

    // Virtual [Y] cycles rule axis (ANCHOR -> SINGLES) and [ZL] cycles gimmick axis (ALL -> MEGA).
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankRuleAxis, CUSTOM_POKEDEX_RULE_SINGLES);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_ALL);

    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_MEGA);

    // Pressing A on Tab 0 (Stats/Abilities) MUST NOT jump to Tab 1 (Moves).
    EXPECT_EQ(CustomPokedexUi_StepInput(A_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeTab, CUSTOM_POKEDEX_TAB_STATS_ABILITIES);
    EXPECT_EQ(pkt.focusPane, CUSTOM_POKEDEX_FOCUS_LIST);

    // Switch to Tab 1 (Moves): verify Type-sorted order (type asc) and [ZR] move filter vs [SELECT] list sort separation.
    EXPECT_EQ(CustomPokedexUi_StepInput(R_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeTab, CUSTOM_POKEDEX_TAB_MOVES);
    if (pkt.tab.moves.moveVisibleCount >= 2u)
        EXPECT_LE(pkt.tab.moves.visibleMoves[0].type, pkt.tab.moves.visibleMoves[1].type);

    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.tab.moves.moveFilter, CUSTOM_POKEDEX_MFILT_LEVEL);

    // B closes cleanly with EXIT_BACK.
    EXPECT_EQ(CustomPokedexUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomPokedexUi_GetExitResult(), CUSTOM_POKEDEX_EXIT_BACK);
}

TEST("CustomPokedexUi: option-aware stat/type/ability deltas and passive inspectability while OFF")
{
    struct CustomMgbaPokedexPacket pkt;
    s32 totalDeltaOn = 0;
    s32 totalDeltaOff = 0;
    u32 i;

    ResetPokedexTestEnv();

    // All balance/passive flags OFF: zero deltas, vanilla types/abilities, yet static passive still visible.
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    CustomPassive_SetEnabled(FALSE);

    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_ARBOK, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_ARBOK);
    for (i = 0; i < 6u; i++)
        totalDeltaOff += (pkt.statDeltas[i] >= 0) ? pkt.statDeltas[i] : -pkt.statDeltas[i];
    EXPECT_EQ(totalDeltaOff, 0);
    EXPECT_EQ(pkt.effTypes[0], pkt.vanillaTypes[0]);
    EXPECT_EQ(pkt.effTypes[1], pkt.vanillaTypes[1]);
    EXPECT_EQ(pkt.flags & CUSTOM_POKEDEX_FLAG_PASSIVE_TOGGLE_ON, 0u);
    EXPECT_EQ(pkt.flags & CUSTOM_POKEDEX_FLAG_PASSIVE_UNLOCKED, 0u);
    EXPECT_NE(pkt.passiveAbility, ABILITY_NONE);

    // Enable Stats/Types + Abilities + Passive (per-species default): locked with real EXP progress until earned.
    CustomBalance_SetStatsTypesEnabled(TRUE);
    CustomBalance_SetAbilitiesEnabled(TRUE);
    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SetAllUnlockedMode(FALSE);

    CustomPokedexUi_BuildPacket(&pkt);
    for (i = 0; i < 6u; i++)
        totalDeltaOn += (pkt.statDeltas[i] >= 0) ? pkt.statDeltas[i] : -pkt.statDeltas[i];
    EXPECT_GT(totalDeltaOn, 0);
    EXPECT_EQ(pkt.effTypes[0], TYPE_POISON);
    EXPECT_EQ(pkt.effTypes[1], TYPE_DARK);
    EXPECT_NE(pkt.effTypes[1], pkt.vanillaTypes[1]);
    EXPECT_NE(pkt.flags & CUSTOM_POKEDEX_FLAG_PASSIVE_TOGGLE_ON, 0u);
    EXPECT_EQ(pkt.flags & CUSTOM_POKEDEX_FLAG_PASSIVE_UNLOCKED, 0u);
    EXPECT_EQ(pkt.passiveUnlockCur, 0u);
    EXPECT_EQ(pkt.passiveUnlockReq, CustomPassive_GetRequiredExp(SPECIES_ARBOK));
    EXPECT_NE(pkt.passiveAbility, ABILITY_NONE);

    // Unlock Arbok via EXP: HPTK now marks CUSTOM_POKEDEX_FLAG_PASSIVE_UNLOCKED and reports earned EXP.
    CustomPassive_AddSpeciesExp(SPECIES_ARBOK, pkt.passiveUnlockReq, NULL, NULL, NULL);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.flags & CUSTOM_POKEDEX_FLAG_PASSIVE_UNLOCKED, 0u);
    EXPECT_EQ(pkt.passiveUnlockCur, pkt.passiveUnlockReq);

    CustomPokedexUi_CloseImmediate();
}

TEST("CustomPokedexUi: Charizard forms include Mega X/Y and G-Max with weight 0 and G-Max Wildfire")
{
    struct CustomMgbaPokedexPacket pkt;
    bool32 sawMegaX = FALSE;
    bool32 sawMegaY = FALSE;
    bool32 sawGMax = FALSE;
    u32 step;

    ResetPokedexTestEnv();
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_CHARIZARD, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_GE(pkt.formCount, 4u);

    for (step = 0; step < pkt.formCount; step++)
    {
        CustomPokedexUi_BuildPacket(&pkt);
        if (pkt.currentSpecies == SPECIES_CHARIZARD_MEGA_X)
        {
            sawMegaX = TRUE;
            EXPECT_EQ(pkt.formKind, CUSTOM_POKEDEX_FORM_MEGA);
            EXPECT_EQ(pkt.formTriggerItem, ITEM_CHARIZARDITE_X);
        }
        else if (pkt.currentSpecies == SPECIES_CHARIZARD_MEGA_Y)
        {
            sawMegaY = TRUE;
            EXPECT_EQ(pkt.formKind, CUSTOM_POKEDEX_FORM_MEGA);
            EXPECT_EQ(pkt.formTriggerItem, ITEM_CHARIZARDITE_Y);
        }
        else if (pkt.currentSpecies == SPECIES_CHARIZARD_GMAX)
        {
            sawGMax = TRUE;
            EXPECT_EQ(pkt.formKind, CUSTOM_POKEDEX_FORM_GMAX);
            EXPECT_EQ(pkt.weight, 0u);
            EXPECT_EQ(pkt.height, 280u);
            EXPECT_EQ(pkt.gmaxMoveId, MOVE_G_MAX_WILDFIRE);
        }
        CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_X);
        CustomPokedexUi_StepInput(0, 0); /* Release edge */
    }

    EXPECT_EQ(sawMegaX, TRUE);
    EXPECT_EQ(sawMegaY, TRUE);
    EXPECT_EQ(sawGMax, TRUE);
    CustomPokedexUi_CloseImmediate();
}

TEST("CustomPokedexUi: move details resolve Zacian Behemoth Blade and Alolan Raichu Signature Z-Move")
{
    struct CustomMgbaPokedexPacket pkt;
    bool32 foundIronHead = FALSE;
    bool32 foundThunderbolt = FALSE;
    u32 guard;

    ResetPokedexTestEnv();

    // 1. Zacian: Iron Head transforms into Behemoth Blade when holding Rusted Sword.
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_ZACIAN, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_StepInput(R_BUTTON, 0); /* Tab 1: Moves */
    CustomPokedexUi_StepInput(A_BUTTON, 0); /* Focus Moves list */

    for (guard = 0; guard < 200u; guard++)
    {
        CustomPokedexUi_BuildPacket(&pkt);
        if (pkt.tab.moves.moveVisibleCount > 0u)
        {
            u16 rel = (u16)(pkt.tab.moves.moveCursor - pkt.tab.moves.moveScroll);
            if (rel < pkt.tab.moves.moveVisibleCount
             && pkt.tab.moves.visibleMoves[rel].move == MOVE_IRON_HEAD)
            {
                foundIronHead = TRUE;
                EXPECT_EQ(pkt.tab.moves.visibleMoves[rel].category, 0u); /* Physical */
                EXPECT_NE(pkt.tab.moves.visibleMoves[rel].modFlags & CUSTOM_POKEDEX_MMOD_HAS_TRANSFORM, 0u);
                EXPECT_EQ(pkt.tab.moves.detailTransformMove, MOVE_BEHEMOTH_BLADE);
                EXPECT_EQ(pkt.tab.moves.detailTransformItem, ITEM_RUSTED_SWORD);
                EXPECT_EQ(pkt.tab.moves.detailTransformSpecies, SPECIES_ZACIAN_CROWNED);
                break;
            }
        }
        if (pkt.tab.moves.moveCursor + 1u >= pkt.tab.moves.totalMoves)
            break;
        CustomPokedexUi_StepInput(DPAD_DOWN, 0);
    }
    EXPECT_EQ(foundIronHead, TRUE);
    CustomPokedexUi_CloseImmediate();

    // 2. Alolan Raichu: Thunderbolt resolves Signature Z-Move Stoked Sparksurfer + Aloraichium Z.
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_RAICHU_ALOLA, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_RAICHU_ALOLA);
    CustomPokedexUi_StepInput(R_BUTTON, 0); /* Tab 1: Moves */
    CustomPokedexUi_StepInput(A_BUTTON, 0); /* Focus Moves list */

    for (guard = 0; guard < 300u; guard++)
    {
        CustomPokedexUi_BuildPacket(&pkt);
        if (pkt.tab.moves.moveVisibleCount > 0u)
        {
            u16 rel = (u16)(pkt.tab.moves.moveCursor - pkt.tab.moves.moveScroll);
            if (rel < pkt.tab.moves.moveVisibleCount
             && pkt.tab.moves.visibleMoves[rel].move == MOVE_THUNDERBOLT)
            {
                foundThunderbolt = TRUE;
                EXPECT_EQ(pkt.tab.moves.visibleMoves[rel].category, 1u); /* Special */
                EXPECT_EQ(pkt.tab.moves.detailSigZMove, MOVE_STOKED_SPARKSURFER);
                EXPECT_EQ(pkt.tab.moves.detailSigZItem, ITEM_ALORAICHIUM_Z);
                EXPECT_GT(pkt.tab.moves.detailSigZPower, 0u);
                EXPECT_GT(pkt.tab.moves.visibleMoves[rel].zPower, 0u);
                EXPECT_NE(pkt.tab.moves.visibleMoves[rel].maxMoveId, MOVE_NONE);
                break;
            }
        }
        if (pkt.tab.moves.moveCursor + 1u >= pkt.tab.moves.totalMoves)
            break;
        CustomPokedexUi_StepInput(DPAD_DOWN, 0);
    }
    EXPECT_EQ(foundThunderbolt, TRUE);
    CustomPokedexUi_CloseImmediate();
}

TEST("CustomPokedexUi: evolution A-jump history stack pops cleanly before exiting")
{
    struct CustomMgbaPokedexPacket pkt;
    u8 raichuIdx = 0xFF;
    u8 i;

    ResetPokedexTestEnv();
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_PIKACHU, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_StepInput(L_BUTTON, 0); /* Wrap to Tab 2: Evo/Forms */
    CustomPokedexUi_StepInput(A_BUTTON, 0); /* Focus Evo/Forms */
    CustomPokedexUi_BuildPacket(&pkt);

    for (i = 0; i < pkt.tab.evoForms.evoCount; i++)
    {
        if (pkt.tab.evoForms.evos[i].species == SPECIES_RAICHU)
        {
            raichuIdx = i;
            break;
        }
    }
    EXPECT_NE(raichuIdx, 0xFFu);

    for (i = 0; i < raichuIdx; i++)
        CustomPokedexUi_StepInput(DPAD_DOWN, 0);

    // Jump from Pikachu -> Raichu.
    EXPECT_EQ(CustomPokedexUi_StepInput(A_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_RAICHU);
    EXPECT_NE(pkt.flags & CUSTOM_POKEDEX_FLAG_HAS_EVO_HISTORY, 0u);

    // First B pops history back to Pikachu; second B exits Pokedex.
    EXPECT_EQ(CustomPokedexUi_StepInput(B_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_PIKACHU);
    EXPECT_EQ(pkt.flags & CUSTOM_POKEDEX_FLAG_HAS_EVO_HISTORY, 0u);

    EXPECT_EQ(CustomPokedexUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomPokedexUi_GetExitResult(), CUSTOM_POKEDEX_EXIT_BACK);
}

TEST("CustomPokedexUi: TRAINING_JUMP preserves dirty HPT3 draft on B and confirms discard on START->Home")
{
    struct CustomMgbaPokedexPacket dexPkt;
    struct CustomMgbaStatusEditorPacket stPkt;

    ResetPokedexTestEnv();
    SeedPartyMon(0, SPECIES_RAICHU, 50);

    EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
    // Mutate HP stat points so CustomEditorSession becomes dirty.
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomEditorSession_IsDirty(), TRUE);

    // Press [START] to jump from HPT3 into HPTK (TRAINING_JUMP) focused on Raichu.
    EXPECT_EQ(CustomStateEditorUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_IsOpen(), TRUE);
    CustomPokedexUi_BuildPacket(&dexPkt);
    EXPECT_EQ(dexPkt.mode, CUSTOM_POKEDEX_MODE_TRAINING_JUMP);
    EXPECT_EQ(dexPkt.currentSpecies, SPECIES_RAICHU);
    EXPECT_EQ(dexPkt.originSpecies, SPECIES_RAICHU);
    EXPECT_NE(dexPkt.flags & CUSTOM_POKEDEX_FLAG_DRAFT_DIRTY, 0u);
    EXPECT_NE(dexPkt.flags & CUSTOM_POKEDEX_FLAG_CAN_RETURN_HOME, 0u);

    // Scroll to another species, then press B -> returns directly to Raichu in HPT3 with draft preserved.
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_DOWN, 0), TRUE);
    CustomPokedexUi_BuildPacket(&dexPkt);
    EXPECT_NE(dexPkt.currentSpecies, SPECIES_RAICHU);

    EXPECT_EQ(CustomStateEditorUi_StepInput(B_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_IsOpen(), FALSE);
    EXPECT_EQ(CustomEditorSession_IsDirty(), TRUE);
    CustomStateEditorUi_BuildPacket(&stPkt);
    EXPECT_EQ(stPkt.species, SPECIES_RAICHU);
    EXPECT_EQ(stPkt.draftDirty, 1u);

    // Re-enter HPTK via [START], press START -> opens discard confirmation modal defaulting to safe NO.
    EXPECT_EQ(CustomStateEditorUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(START_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&dexPkt);
    EXPECT_NE(dexPkt.flags & CUSTOM_POKEDEX_FLAG_CONFIRM_HOME_OPEN, 0u);
    EXPECT_EQ(dexPkt.flags & CUSTOM_POKEDEX_FLAG_CONFIRM_HOME_YES, 0u);

    // Pressing A on NO closes modal and keeps draft alive.
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_IsOpen(), TRUE);
    EXPECT_EQ(CustomEditorSession_IsDirty(), TRUE);

    // Press START again, switch to YES, confirm A -> ends session and unwinds HPT3 with DidRequestHome().
    EXPECT_EQ(CustomStateEditorUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(DPAD_RIGHT, 0), TRUE);
    EXPECT_EQ(CustomStateEditorUi_StepInput(A_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomPokedexUi_IsOpen(), FALSE);
    EXPECT_EQ(CustomEditorSession_IsActive(), FALSE);
    EXPECT_EQ(CustomStateEditorUi_DidRequestHome(), TRUE);
}

TEST("CustomPokedexUi: BATTLE_RESTRICTED locks roster, blocks opponent form spoilers, and disables Home/evo jump")
{
    struct CustomPokedexBattleEntry entries[2] = {
        { SPECIES_PIKACHU, FALSE, TRUE },
        { SPECIES_CHARIZARD, TRUE, FALSE },
    };
    struct CustomMgbaPokedexPacket pkt;

    ResetPokedexTestEnv();
    gBattleTypeFlags = BATTLE_TYPE_DOUBLE;
    FlagSet(B_FLAG_INVERSE_BATTLE);
    EXPECT_EQ(CustomPokedexUi_OpenBattleRestricted(entries, 2, 0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);

    EXPECT_EQ(pkt.mode, CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED);
    EXPECT_EQ(pkt.rankRuleAxis, CUSTOM_POKEDEX_RULE_D_INVERSE);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_ALL);
    EXPECT_EQ(pkt.totalListCount, 2u);
    EXPECT_EQ(pkt.listVisibleCount, 2u);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_PIKACHU);
    EXPECT_EQ(pkt.flags & CUSTOM_POKEDEX_FLAG_CAN_RETURN_HOME, 0u);

    // [Y] and [ZL] are locked to active match regulation during BATTLE_RESTRICTED.
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankRuleAxis, CUSTOM_POKEDEX_RULE_D_INVERSE);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_ALL);

    FlagClear(B_FLAG_INVERSE_BATTLE);
    gBattleTypeFlags = 0;

    // Move to opponent Charizard: formCount MUST stay 1 (no Mega/G-Max spoiler).
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_DOWN, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_CHARIZARD);
    EXPECT_EQ(pkt.formCount, 1u);
    EXPECT_NE(pkt.listRows[1].rowFlags & CUSTOM_POKEDEX_ROW_OPPONENT_SIDE, 0u);

    // START cannot exit to Home during battle; SELECT cannot re-sort.
    EXPECT_EQ(CustomPokedexUi_StepInput(START_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(SELECT_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sortMode, CUSTOM_POKEDEX_SORT_NATDEX);

    // Evo entries are non-jumpable in BATTLE_RESTRICTED.
    CustomPokedexUi_StepInput(L_BUTTON, 0); /* Tab 2: Evo/Forms */
    CustomPokedexUi_BuildPacket(&pkt);
    if (pkt.tab.evoForms.evoCount > 0u)
        EXPECT_EQ(pkt.tab.evoForms.evos[0].evoFlags & CUSTOM_POKEDEX_EVO_FLAG_JUMPABLE, 0u);

    EXPECT_EQ(CustomPokedexUi_StepInput(B_BUTTON, 0), FALSE);
    EXPECT_EQ(CustomPokedexUi_GetExitResult(), CUSTOM_POKEDEX_EXIT_BACK);
}

TEST("CustomPokedexUi: Home Hub PREP slot 5 and [R3/G] shortcut both queue CUSTOM_HOME_ACTION_POKEDEX")
{
    ResetPokedexTestEnv();
    CustomHome_Init();

    // Direct [ZR] shortcut from TOP page.
    EXPECT_EQ(CustomHome_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomHome_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_POKEDEX);

    // Navigate TOP -> PREP -> row 5 (Pokedex) -> A.
    CustomHome_StepInput(DPAD_RIGHT, 0);
    CustomHome_StepInput(A_BUTTON, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    CustomHome_StepInput(DPAD_DOWN, 0);
    EXPECT_EQ(CustomHome_GetState()->subCursor, CUSTOM_HOME_PREP_POKEDEX);
    CustomHome_StepInput(A_BUTTON, 0);
    EXPECT_EQ(CustomHome_ConsumePendingAction(), CUSTOM_HOME_ACTION_POKEDEX);
}

#endif // CUSTOM_POKEDEX_HD_UI && CUSTOM_MGBA_EXT
