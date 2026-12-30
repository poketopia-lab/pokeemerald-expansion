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
#include "custom/move_editor.h"
#include "custom/move_editor_ui.h"
#include "custom/passive.h"
#include "custom/pokedex_ui.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#include "custom/species_rank.h"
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
    /* Default gimmick axis is NONE: Mega/Primal/Ultra/G-Max/Eternamax/Tera-only forms are hidden. */
    EXPECT_GT(pkt.totalListCount, 1050u);
    EXPECT_LT(pkt.totalListCount, 1200u);
    EXPECT_EQ(pkt.listVisibleCount, CUSTOM_MGBA_POKEDEX_LIST_VISIBLE);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_BULBASAUR);
    EXPECT_EQ(pkt.natDexNum, 1u);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_NONE);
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

    /* Virtual [Y] cycles rule axis (ANCHOR -> SINGLES) and [ZL] cycles gimmick axis (NONE -> ALL -> MEGA). */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_Y), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankRuleAxis, CUSTOM_POKEDEX_RULE_SINGLES);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_NONE);
    {
        u16 noneCount = pkt.totalListCount;
        u16 allCount;

        EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
        EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
        CustomPokedexUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_ALL);
        allCount = pkt.totalListCount;
        EXPECT_GT(allCount, noneCount);

        EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
        EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
        CustomPokedexUi_BuildPacket(&pkt);
        EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_MEGA);
        EXPECT_GT(pkt.totalListCount, noneCount);
        EXPECT_LT(pkt.totalListCount, allCount);
    }

    // Pressing A on Tab 0 (Stats/Abilities) stays on Tab 0 and focuses Ability 1 (never jumps to Tab 1).
    EXPECT_EQ(CustomPokedexUi_StepInput(A_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeTab, CUSTOM_POKEDEX_TAB_STATS_ABILITIES);
    EXPECT_EQ(pkt.focusPane, CUSTOM_POKEDEX_FOCUS_DETAIL);
    EXPECT_EQ(pkt.abilityCursor, 0u);
    EXPECT_EQ(pkt.abilityDetailOpen, 0u);

    // Pressing B returns focus cleanly to left list before switching tabs.
    EXPECT_EQ(CustomPokedexUi_StepInput(B_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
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
    /* Under default GIMMICK_NONE, Charizard hides Mega X/Y and G-Max (1 form only). */
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_NONE);
    EXPECT_EQ(pkt.formCount, 1u);

    /* Switching [ZL] to GIMMICK_ALL exposes base + Mega X + Mega Y + G-Max. */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_ALL);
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
                EXPECT_NE(pkt.tab.moves.visibleMoves[rel].modFlags & CUSTOM_POKEDEX_MMOD_CHAMPIONS, 0u);
                EXPECT_EQ(pkt.tab.moves.detailTransformMove, MOVE_BEHEMOTH_BLADE);
                EXPECT_EQ(pkt.tab.moves.detailTransformItem, ITEM_RUSTED_SWORD);
                EXPECT_EQ(pkt.tab.moves.detailTransformSpecies, SPECIES_ZACIAN_CROWNED);
                break;
            }
            if (rel < pkt.tab.moves.moveVisibleCount
             && pkt.tab.moves.visibleMoves[rel].move == MOVE_IRON_TAIL)
            {
                // Ordinary PP-scaled moves MUST NOT get noisy MMOD_CHAMPIONS badges.
                EXPECT_EQ(pkt.tab.moves.visibleMoves[rel].modFlags & CUSTOM_POKEDEX_MMOD_CHAMPIONS, 0u);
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

TEST("CustomPokedexUi: distinct battle forms are listed individually while cosmetic/plate clones stay collapsed")
{
    struct CustomMgbaPokedexPacket pkt;
    u16 bloodmoonCursor = 0xFFFFu;
    u16 ursalunaCursor = 0xFFFFu;
    u16 megaMewtwoYCursor = 0xFFFFu;
    u16 baseMewtwoCursor = 0xFFFFu;

    ResetPokedexTestEnv();

    // Opening directly on Ursaluna-Bloodmoon in TRAINING_JUMP selects Bloodmoon's own row and pins origin there.
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_TRAINING_JUMP, SPECIES_URSALUNA_BLOODMOON, FALSE, TRUE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_URSALUNA_BLOODMOON);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_NONE);
    EXPECT_EQ(pkt.listRows[pkt.listCursor - pkt.listScroll].species, SPECIES_URSALUNA_BLOODMOON);
    EXPECT_NE(pkt.listRows[pkt.listCursor - pkt.listScroll].rowFlags & CUSTOM_POKEDEX_ROW_ORIGIN_MON, 0u);
    CustomPokedexUi_CloseImmediate();

    // Verify key distinct battle forms appear under their matching gimmick axis while Unown-B and Arceus-Fairy stay collapsed.
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_MEWTWO_MEGA_Y, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_MEGA);
    EXPECT_EQ(pkt.listRows[pkt.listCursor - pkt.listScroll].species, SPECIES_MEWTWO_MEGA_Y);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_MEWTWO_MEGA_Y);
    EXPECT_EQ(pkt.costQuarter, 35u);

    // Mega Mewtwo Y ranks EX (35) on GIMMICK_MEGA while base Mewtwo ranks SS- (27) on GIMMICK_NONE.
    EXPECT_EQ(CustomPokedexUi_StepInput(SELECT_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sortMode, CUSTOM_POKEDEX_SORT_RANK_DESC);
    megaMewtwoYCursor = pkt.listCursor;
    CustomPokedexUi_CloseImmediate();

    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_MEWTWO, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_NONE);
    EXPECT_EQ(pkt.costQuarter, 27u);
    EXPECT_EQ(CustomPokedexUi_StepInput(SELECT_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    baseMewtwoCursor = pkt.listCursor;
    EXPECT_LT(megaMewtwoYCursor, baseMewtwoCursor);
    CustomPokedexUi_CloseImmediate();

    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_URSALUNA_BLOODMOON, FALSE, FALSE, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(SELECT_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    bloodmoonCursor = pkt.listCursor;
    CustomPokedexUi_CloseImmediate();

    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_URSALUNA, FALSE, FALSE, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(SELECT_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    ursalunaCursor = pkt.listCursor;
    EXPECT_LT(bloodmoonCursor, ursalunaCursor);
    CustomPokedexUi_CloseImmediate();

    // Pure cosmetic / plate forms fall back to canonical display row (Unown-F, Vivillon-Meadow, Arceus).
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_UNOWN_B, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.listRows[pkt.listCursor - pkt.listScroll].species, SPECIES_UNOWN_F);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_UNOWN_B);
    CustomPokedexUi_CloseImmediate();

    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_UNOWN_F, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.listRows[pkt.listCursor - pkt.listScroll].species, SPECIES_UNOWN_F);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_UNOWN_F);
    EXPECT_EQ(pkt.formIndex, 5u);
    EXPECT_EQ(pkt.formKind, CUSTOM_POKEDEX_FORM_BASE);
    EXPECT_NE(pkt.rankFlags & CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE, 0u);
    CustomPokedexUi_CloseImmediate();

    // Vivillon defaults visually to index-6 Meadow (pink), retains Scout eligibility, 3-stage evo chain, and all 20 patterns.
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_VIVILLON_MEADOW, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.listRows[pkt.listCursor - pkt.listScroll].species, SPECIES_VIVILLON_MEADOW);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_VIVILLON_MEADOW);
    EXPECT_EQ(pkt.formIndex, 6u);
    EXPECT_EQ(pkt.formCount, 20u);
    EXPECT_EQ(pkt.formKind, CUSTOM_POKEDEX_FORM_BASE);
    EXPECT_NE(pkt.rankFlags & CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE, 0u);
    EXPECT_EQ(CustomPokedexUi_StepInput(L_BUTTON, 0), TRUE); /* Tab 2: Evo/Forms */
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.tab.evoForms.evoCount, 3u); /* Scatterbug -> Spewpa -> Vivillon(Meadow) */
    EXPECT_EQ(pkt.tab.evoForms.evos[2].species, SPECIES_VIVILLON_MEADOW);
    EXPECT_EQ(pkt.tab.evoForms.formListTotal, 20u);
    EXPECT_EQ(pkt.tab.evoForms.formListCount, 8u);
    EXPECT_EQ(pkt.tab.evoForms.formListScroll, 0u);
    CustomPokedexUi_CloseImmediate();

    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_ARCEUS_FAIRY, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.listRows[pkt.listCursor - pkt.listScroll].species, SPECIES_ARCEUS_NORMAL);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_ARCEUS_FAIRY);
    CustomPokedexUi_CloseImmediate();
}

TEST("CustomPokedexUi: [ZL] gimmick filtering hides ineligible forms and Unown paginates all 28 forms across 4 pages")
{
    struct CustomMgbaPokedexPacket pkt;

    ResetPokedexTestEnv();

    /* 1. Terapagos under GIMMICK_NONE shows Normal + Terastal (2 forms, hiding Stellar). */
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_TERAPAGOS_NORMAL, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_NONE);
    EXPECT_EQ(pkt.formCount, 2u);
    EXPECT_EQ(pkt.costQuarter, 24u);

    /* Advance [ZL] NONE -> ALL -> MEGA -> ZMOVE -> DYNAMAX -> TERA: Stellar appears and cost jumps to EX (36). */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE); /* ALL */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.formCount, 3u);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE); /* MEGA */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.formCount, 2u);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE); /* ZMOVE */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE); /* DYNAMAX */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE); /* TERA */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_TERA);
    EXPECT_EQ(pkt.formCount, 3u);
    EXPECT_EQ(pkt.costQuarter, 36u);

    /* Select Terapagos-Stellar, then press [ZL] -> NONE: smoothly falls back to base Terapagos-Normal. */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_TERAPAGOS_STELLAR);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZL), TRUE); /* TERA -> NONE */
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.rankGimmickAxis, CUSTOM_POKEDEX_GIMMICK_NONE);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_TERAPAGOS_NORMAL);
    EXPECT_EQ(pkt.formCount, 2u);
    CustomPokedexUi_CloseImmediate();

    /* 2. Unown exposes all 28 forms on Tab 2 with 8-row pagination (1/4..4/4) and selects Unown-? via [A]. */
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_UNOWN, FALSE, FALSE, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(L_BUTTON, 0), TRUE); /* Wrap to Tab 2: Evo/Forms */
    EXPECT_EQ(CustomPokedexUi_StepInput(A_BUTTON, 0), TRUE); /* Focus Tab 2 detail */
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.formCount, 28u);
    EXPECT_EQ(pkt.tab.evoForms.formListTotal, 28u);
    EXPECT_EQ(pkt.tab.evoForms.formListCount, 8u);
    EXPECT_EQ(pkt.tab.evoForms.formListScroll, 0u);

    /* DPAD_RIGHT flips page 1->2->3->4 (scroll 0 -> 8 -> 16 -> 24, last page has 4 entries Y/Z/!/?). */
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.tab.evoForms.formListScroll, 8u);
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.tab.evoForms.formListScroll, 16u);
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_RIGHT, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.tab.evoForms.formListScroll, 24u);
    EXPECT_EQ(pkt.tab.evoForms.formListCount, 4u);
    EXPECT_EQ(pkt.tab.evoForms.forms[3].species, SPECIES_UNOWN_QUESTION);

    /* Move down 3 rows on page 4 (Y -> Z -> ! -> ?) and press [A] to select Unown-?. */
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_DOWN, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(A_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.currentSpecies, SPECIES_UNOWN_QUESTION);
    EXPECT_EQ(pkt.formIndex, 27u);
    CustomPokedexUi_CloseImmediate();
}

TEST("CustomPokedexUi: Balance Abilities marks Standard/Zen Darmanitan modified without flagging Galarian")
{
    struct CustomMgbaPokedexPacket pkt;
    u32 i;
    bool32 seenStd = FALSE;
    bool32 seenZen = FALSE;
    bool32 seenGalarStd = FALSE;
    bool32 seenGalarZen = FALSE;

    ResetPokedexTestEnv();
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_DARMANITAN_STANDARD, FALSE, FALSE, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(L_BUTTON, 0), TRUE); /* Tab 2: Evo/Forms */

    /* Balance Abilities OFF: none of the 4 Darmanitan forms carry the Balance badge. */
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.tab.evoForms.formListTotal, 4u);
    for (i = 0; i < pkt.tab.evoForms.formListCount; i++)
        EXPECT_EQ(pkt.tab.evoForms.forms[i].formFlags & CUSTOM_POKEDEX_FORM_FLAG_BALANCE_MOD, 0u);

    /* Balance Abilities ON: only Standard and Zen carry CUSTOM_POKEDEX_FORM_FLAG_BALANCE_MOD. */
    CustomBalance_SetAbilitiesEnabled(TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    for (i = 0; i < pkt.tab.evoForms.formListCount; i++)
    {
        const struct CustomMgbaPokedexFormEntry *ent = &pkt.tab.evoForms.forms[i];
        if (ent->species == SPECIES_DARMANITAN_STANDARD)
        {
            seenStd = TRUE;
            EXPECT_NE(ent->formFlags & CUSTOM_POKEDEX_FORM_FLAG_BALANCE_MOD, 0u);
        }
        else if (ent->species == SPECIES_DARMANITAN_ZEN)
        {
            seenZen = TRUE;
            EXPECT_EQ(ent->formKind, CUSTOM_POKEDEX_FORM_BATTLE);
            EXPECT_NE(ent->formFlags & CUSTOM_POKEDEX_FORM_FLAG_BALANCE_MOD, 0u);
        }
        else if (ent->species == SPECIES_DARMANITAN_GALAR_STANDARD)
        {
            seenGalarStd = TRUE;
            EXPECT_EQ(ent->formFlags & CUSTOM_POKEDEX_FORM_FLAG_BALANCE_MOD, 0u);
        }
        else if (ent->species == SPECIES_DARMANITAN_GALAR_ZEN)
        {
            seenGalarZen = TRUE;
            EXPECT_EQ(ent->formFlags & CUSTOM_POKEDEX_FORM_FLAG_BALANCE_MOD, 0u);
        }
    }
    EXPECT_EQ(seenStd, TRUE);
    EXPECT_EQ(seenZen, TRUE);
    EXPECT_EQ(seenGalarStd, TRUE);
    EXPECT_EQ(seenGalarZen, TRUE);

    CustomBalance_SetAbilitiesEnabled(FALSE);
    CustomPokedexUi_CloseImmediate();
}

TEST("CustomPokedexUi: per-category modMask separates stats, types, abilities, bonus moves, and form changes")
{
    struct CustomMgbaPokedexPacket pkt;
    u16 rel;

    ResetPokedexTestEnv();
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);

    // 1. Arbok has stats + types + bonus moves when enabled, and zero mask when all toggles are OFF.
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_ARBOK, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    rel = (u16)(pkt.listCursor - pkt.listScroll);
    EXPECT_EQ(pkt.currentModMask, 0u);
    EXPECT_EQ(pkt.listRows[rel].modMask, 0u);
    EXPECT_EQ(pkt.listRows[rel].rowFlags & CUSTOM_POKEDEX_ROW_BALANCE_MOD, 0u);

    // Enable Stats/Types only -> STATS and TYPES bits set, BONUS_MOVES still clear.
    CustomBalance_SetStatsTypesEnabled(TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.currentModMask & CUSTOM_POKEDEX_MOD_STATS, 0u);
    EXPECT_NE(pkt.currentModMask & CUSTOM_POKEDEX_MOD_TYPES, 0u);
    EXPECT_EQ(pkt.currentModMask & CUSTOM_POKEDEX_MOD_BONUS_MOVES, 0u);
    EXPECT_EQ(pkt.listRows[rel].modMask, pkt.currentModMask);
    EXPECT_NE(pkt.listRows[rel].rowFlags & CUSTOM_POKEDEX_ROW_BALANCE_MOD, 0u);

    // Enable Bonus Moves -> BONUS_MOVES bit joins without clobbering STATS/TYPES.
    CustomBalance_SetBonusMovesEnabled(TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.currentModMask & CUSTOM_POKEDEX_MOD_BONUS_MOVES, 0u);
    EXPECT_EQ(pkt.listRows[rel].modMask, pkt.currentModMask);
    CustomPokedexUi_CloseImmediate();

    // 2. Standard Darmanitan with Balance Abilities ON sets FORM_CHANGE bit (not STATS/TYPES),
    //    and packs the same bit into Tab 2 formFlags while leaving Galarian unflagged.
    CustomBalance_SetStatsTypesEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    CustomBalance_SetAbilitiesEnabled(TRUE);
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_DARMANITAN_STANDARD, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.currentModMask & CUSTOM_POKEDEX_MOD_FORM_CHANGE, 0u);
    EXPECT_EQ(pkt.currentModMask & CUSTOM_POKEDEX_MOD_STATS, 0u);
    EXPECT_NE(pkt.abilitySpecModMask & CUSTOM_POKEDEX_ABSPEC_HIDDEN, 0u);

    EXPECT_EQ(CustomPokedexUi_StepInput(L_BUTTON, 0), TRUE); /* Tab 2: Evo/Forms */
    CustomPokedexUi_BuildPacket(&pkt);
    {
        u32 i;
        bool32 checkedStd = FALSE;
        for (i = 0; i < pkt.tab.evoForms.formListCount; i++)
        {
            const struct CustomMgbaPokedexFormEntry *ent = &pkt.tab.evoForms.forms[i];
            if (ent->species == SPECIES_DARMANITAN_STANDARD)
            {
                u8 packedMask = (u8)(ent->formFlags >> CUSTOM_POKEDEX_FORM_MOD_SHIFT);
                checkedStd = TRUE;
                EXPECT_NE(packedMask & CUSTOM_POKEDEX_MOD_FORM_CHANGE, 0u);
            }
        }
        EXPECT_EQ(checkedStd, TRUE);
    }
    CustomPokedexUi_CloseImmediate();

    // 3. Linoone with Balance Abilities ON swaps ability slots -> ABILITIES bit set.
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_LINOONE, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.currentModMask & CUSTOM_POKEDEX_MOD_ABILITIES, 0u);
    CustomPokedexUi_CloseImmediate();
}

TEST("CustomPokedexUi: Tab 0 ability focus, detail modal, and vanilla-only abilitySpecModMask")
{
    struct CustomMgbaPokedexPacket pkt;

    ResetPokedexTestEnv();
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomPassive_SetEnabled(FALSE);

    // 1. Zangoose: Ability 1 = Immunity, Ability 2 = NONE (skipped), Hidden = Toxic Boost.
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_ZANGOOSE, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.abilitySpecModMask, 0u);

    // Champions Mode ON -> Toxic Boost (slot 2 / Hidden) is flagged as vanilla spec-modified.
    CustomBalance_SetChampionsModeEnabled(TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.abilitySpecModMask & CUSTOM_POKEDEX_ABSPEC_SLOT0, 0u);
    EXPECT_NE(pkt.abilitySpecModMask & CUSTOM_POKEDEX_ABSPEC_HIDDEN, 0u);

    // Enter Tab 0 detail via [A] -> focuses slot 0 (Ability 1).
    EXPECT_EQ(CustomPokedexUi_StepInput(A_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.focusPane, CUSTOM_POKEDEX_FOCUS_DETAIL);
    EXPECT_EQ(pkt.abilityCursor, 0u);

    // DPAD_DOWN skips empty Ability 2 and lands directly on Hidden (slot 2); passive is OFF so another DOWN wraps to 0.
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_DOWN, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.abilityCursor, 2u);

    // [X] while focused in Tab 0 opens Ability Detail modal (without cycling forms); [B] closes modal.
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_X), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.abilityDetailOpen, 1u);

    // DPAD_UP inside open modal moves directly to slot 0 while keeping modal open.
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_UP, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.abilityDetailOpen, 1u);
    EXPECT_EQ(pkt.abilityCursor, 0u);

    // Dismiss modal via [B], then re-open via [A], then dismiss via [A].
    EXPECT_EQ(CustomPokedexUi_StepInput(B_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.abilityDetailOpen, 0u);
    EXPECT_EQ(pkt.focusPane, CUSTOM_POKEDEX_FOCUS_DETAIL);

    EXPECT_EQ(CustomPokedexUi_StepInput(A_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.abilityDetailOpen, 1u);
    EXPECT_EQ(CustomPokedexUi_StepInput(A_BUTTON, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.abilityDetailOpen, 0u);

    // Enabling Passive exposes slot 3 in DPAD_DOWN cycling.
    CustomPassive_SetEnabled(TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_DOWN, 0), TRUE); /* 0 -> 2 */
    EXPECT_EQ(CustomPokedexUi_StepInput(DPAD_DOWN, 0), TRUE); /* 2 -> 3 (Passive) */
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.abilityCursor, 3u);
    CustomPokedexUi_CloseImmediate();

    // 2. Balance Abilities ON flags Forecast (Castform) and Victory Star (Victini) spec-modified.
    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomBalance_SetAbilitiesEnabled(TRUE);
    CustomPassive_SetEnabled(FALSE);

    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_CASTFORM, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.abilitySpecModMask & CUSTOM_POKEDEX_ABSPEC_SLOT0, 0u);
    CustomPokedexUi_CloseImmediate();

    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_VICTINI, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.abilitySpecModMask & CUSTOM_POKEDEX_ABSPEC_SLOT0, 0u);
    CustomPokedexUi_CloseImmediate();

    // 3. Newly added custom abilities (e.g. Simisage ABILITY_CUSTOM_FAST_EATER) set MOD_ABILITIES
    //    for the slot swap, but MUST NOT set abilitySpecModMask (no vanilla baseline to modify).
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_SIMISAGE, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.currentModMask & CUSTOM_POKEDEX_MOD_ABILITIES, 0u);
    EXPECT_EQ(pkt.abilitySpecModMask, 0u);
    CustomPokedexUi_CloseImmediate();
}

TEST("CustomPokedexUi exposes inherited pre-evolution bonus moves and mod badge on own-0 evolutions")
{
    struct CustomMgbaPokedexPacket pkt;

    ResetPokedexTestEnv();
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);

    // OFF: Solgaleo (own=0, inherits Cosmog/Cosmoem bonus moves) has no BONUS_MOVES mod bit.
    EXPECT_EQ(CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL, SPECIES_SOLGALEO, FALSE, FALSE, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.currentModMask & CUSTOM_POKEDEX_MOD_BONUS_MOVES, 0u);

    // ON: BONUS_MOVES mod bit turns on and BONUS move filter exposes all 5 inherited moves.
    CustomBalance_SetBonusMovesEnabled(TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_NE(pkt.currentModMask & CUSTOM_POKEDEX_MOD_BONUS_MOVES, 0u);

    // Switch to Tab 1 (Moves) and cycle ZR 4 times (with release frames for edge detection) to BONUS.
    EXPECT_EQ(CustomPokedexUi_StepInput(R_BUTTON, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, CUSTOM_MGBA_VKEY_ZR), TRUE);
    EXPECT_EQ(CustomPokedexUi_StepInput(0, 0), TRUE);
    CustomPokedexUi_BuildPacket(&pkt);
    EXPECT_EQ(pkt.activeTab, CUSTOM_POKEDEX_TAB_MOVES);
    EXPECT_EQ(pkt.tab.moves.moveFilter, CUSTOM_POKEDEX_MFILT_BONUS);
    EXPECT_EQ(pkt.tab.moves.totalMoves, 5u);
    {
        u32 i;
        bool32 sawRecover = FALSE;
        for (i = 0; i < pkt.tab.moves.moveVisibleCount; i++)
        {
            if (pkt.tab.moves.visibleMoves[i].move == MOVE_RECOVER)
            {
                EXPECT_EQ(pkt.tab.moves.visibleMoves[i].sourceMask,
                          (u8)(CUSTOM_MOVE_SRC_BONUS | CUSTOM_MOVE_SRC_PRE_EVO));
                sawRecover = TRUE;
            }
        }
        EXPECT_EQ(sawRecover, TRUE);
    }
    CustomPokedexUi_CloseImmediate();
}

#endif // CUSTOM_POKEDEX_HD_UI && CUSTOM_MGBA_EXT
