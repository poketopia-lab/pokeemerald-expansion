#include <stddef.h>
#include <string.h>
#include "global.h"
#include "battle.h"
#include "battle_ai_record.h"
#include "battle_gimmick.h"
#include "battle_main.h"
#include "battle_util.h"
#include "constants/battle_script_commands.h"
#include "item.h"
#include "main.h"
#include "malloc.h"
#include "menu.h"
#include "move.h"
#include "party_menu.h"
#include "pokemon.h"
#include "pokemon_summary_screen.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/party_menu.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/balance.h"
#include "custom/battle_hud.h"
#include "custom/battle_ui.h"
#include "custom/mgba_ext.h"
#include "custom/party_ui.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/state_editor_ui.h"
#include "custom/summary_ui.h"
#include "custom/team_preview.h"
#include "test/battle.h"
#include "test/test.h"

/*
 * Saved global battle snapshot used by synthetic unit tests so state mutations
 * never leak into sibling test cases while adding 0 B static EWRAM.
 */
struct PassiveBattleFixture
{
    struct CustomSaveData savedCustom;
    struct BattleStruct *savedBattleStruct;
    u32 savedBattleTypeFlags;
    u8 savedBattlersCount;
    u8 savedAbsentFlags;
    bool8 savedInBattle;
    enum BattlerId savedBattlerAttacker;
    u32 savedFieldStatuses;
    struct PartyMenu savedPartyMenu;
    u8 savedPositions[MAX_BATTLERS_COUNT];
    enum PartySlot savedPartyIndexes[MAX_BATTLERS_COUNT];
    struct BattlePokemon savedBattleMons[MAX_BATTLERS_COUNT];
    struct SpecialStatus savedSpecialStatuses[MAX_BATTLERS_COUNT];
    struct Pokemon savedPlayerParty[PARTY_SIZE];
    struct Pokemon savedEnemyParty[PARTY_SIZE];
};

static void DummyPassiveSummaryCallback(void)
{
}

static enum BattlerId BattlerIdFromMon(const struct BattlePokemon *mon)
{
    return (enum BattlerId)(mon - gBattleMons);
}

static void BeginPassiveBattleFixture(struct PassiveBattleFixture *fx, bool32 isDoubles)
{
    u32 i;

    fx->savedCustom = gSaveBlock3Ptr->custom;
    fx->savedBattleStruct = gBattleStruct;
    fx->savedBattleTypeFlags = gBattleTypeFlags;
    fx->savedBattlersCount = gBattlersCount;
    fx->savedAbsentFlags = gAbsentBattlerFlags;
    fx->savedInBattle = gMain.inBattle;
    fx->savedBattlerAttacker = gBattlerAttacker;
    fx->savedFieldStatuses = gFieldStatuses;
    fx->savedPartyMenu = gPartyMenu;
    memcpy(fx->savedPositions, gBattlerPositions, sizeof(fx->savedPositions));
    memcpy(fx->savedPartyIndexes, gBattlerPartyIndexes, sizeof(fx->savedPartyIndexes));
    memcpy(fx->savedBattleMons, gBattleMons, sizeof(fx->savedBattleMons));
    memcpy(fx->savedSpecialStatuses, gSpecialStatuses, sizeof(fx->savedSpecialStatuses));
    memcpy(fx->savedPlayerParty, gParties[B_TRAINER_PLAYER], sizeof(fx->savedPlayerParty));
    memcpy(fx->savedEnemyParty, gParties[B_TRAINER_OPPONENT_A], sizeof(fx->savedEnemyParty));

    gBattleStruct = AllocZeroed(sizeof(*gBattleStruct));
    EXPECT(gBattleStruct != NULL);

    gMain.inBattle = TRUE;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | (isDoubles ? BATTLE_TYPE_DOUBLE : 0u);
    gBattlersCount = isDoubles ? 4u : 2u;
    gAbsentBattlerFlags = 0;
    gBattlerAttacker = B_BATTLER_0;
    gFieldStatuses = STATUS_FIELD_NONE;
    memset(&gPartyMenu, 0, sizeof(gPartyMenu));
    gPartyMenu.menuType = PARTY_MENU_TYPE_IN_BATTLE;
    gPartyMenu.layout = isDoubles ? PARTY_LAYOUT_DOUBLE : PARTY_LAYOUT_SINGLE;
    gPartyMenu.action = PARTY_ACTION_CHOOSE_MON;
    memset(gBattleMons, 0, sizeof(gBattleMons));
    memset(gSpecialStatuses, 0, sizeof(gSpecialStatuses));
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();

    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPositions[B_BATTLER_2] = B_POSITION_PLAYER_RIGHT;
    gBattlerPositions[B_BATTLER_3] = B_POSITION_OPPONENT_RIGHT;
    for (i = 0; i < MAX_BATTLERS_COUNT; i++)
        gBattlerPartyIndexes[i] = (enum PartySlot)(i / 2u);

    CustomSave_InitDefaults();
    CustomPassive_ResetBattleState();
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
    CustomBattleHud_Reset();
#endif
#if CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI
    CustomPartyUi_ResetBattleTracker();
#endif
}

static void EndPassiveBattleFixture(struct PassiveBattleFixture *fx)
{
    CustomPassive_ResetBattleState();
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
    CustomBattleHud_Reset();
#endif
#if CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI
    CustomPartyUi_ResetBattleTracker();
#endif
    CustomTeamPreview_RestorePartyAfterBattle();

    Free(gBattleStruct);
    gBattleStruct = fx->savedBattleStruct;
    gBattleTypeFlags = fx->savedBattleTypeFlags;
    gBattlersCount = fx->savedBattlersCount;
    gAbsentBattlerFlags = fx->savedAbsentFlags;
    gMain.inBattle = fx->savedInBattle;
    gBattlerAttacker = fx->savedBattlerAttacker;
    gFieldStatuses = fx->savedFieldStatuses;
    gPartyMenu = fx->savedPartyMenu;
    memcpy(gBattlerPositions, fx->savedPositions, sizeof(fx->savedPositions));
    memcpy(gBattlerPartyIndexes, fx->savedPartyIndexes, sizeof(fx->savedPartyIndexes));
    memcpy(gBattleMons, fx->savedBattleMons, sizeof(fx->savedBattleMons));
    memcpy(gSpecialStatuses, fx->savedSpecialStatuses, sizeof(fx->savedSpecialStatuses));
    memcpy(gParties[B_TRAINER_PLAYER], fx->savedPlayerParty, sizeof(fx->savedPlayerParty));
    memcpy(gParties[B_TRAINER_OPPONENT_A], fx->savedEnemyParty, sizeof(fx->savedEnemyParty));
    gSaveBlock3Ptr->custom = fx->savedCustom;
}

static void SeedPartyAndBattleMon(enum BattleTrainer trainer,
                                  enum PartySlot partySlot,
                                  enum BattlerId battler,
                                  enum Species species,
                                  u32 pid,
                                  enum Item item,
                                  enum Ability ability)
{
    struct Pokemon *mon = &gParties[trainer][partySlot];
    u16 move0 = MOVE_THUNDERBOLT;
    u8 pp0 = 15;

    ZeroMonData(mon);
    CreateMonWithIVs(mon, species, 50, pid, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    SetMonData(mon, MON_DATA_MOVE1, &move0);
    SetMonData(mon, MON_DATA_PP1, &pp0);
    CalculateMonStats(mon);

    if (battler < MAX_BATTLERS_COUNT)
    {
        gBattlerPartyIndexes[battler] = partySlot;
        PokemonToBattleMon(mon, &gBattleMons[battler]);
        gBattleMons[battler].ability = ability;
        gBattleMons[battler].types[0] = GetSpeciesType(species, 0);
        gBattleMons[battler].types[1] = GetSpeciesType(species, 1);
        gBattleMons[battler].types[2] = TYPE_MYSTERY;
    }
}

TEST("CustomPassive table lookup covers F..EX curated species, bounds, and zero ability overlap")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u32 sp;
    u32 activeCount = 0;

    EXPECT_EQ(CUSTOM_PASSIVE_ABILITY, TRUE);
    EXPECT_EQ(CUSTOM_SAVE_VERSION, 6u);
    EXPECT_EQ(sizeof(struct SaveBlock3), 532u);

    // Out-of-range and sentinel species must return ABILITY_NONE cleanly.
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_NONE), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_EGG), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive((enum Species)NUM_SPECIES), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive((enum Species)(NUM_SPECIES + 7u)), ABILITY_NONE);

    // Curated species spanning all 9 rank tiers (F..EX) return expected non-zero passives even when OFF.
    CustomSave_InitDefaults();
    EXPECT_EQ(CustomPassive_IsEnabled(), FALSE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_MAGIKARP), ABILITY_HUGE_POWER);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_BUTTERFREE), ABILITY_MAGIC_GUARD);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_MAGCARGO), ABILITY_WATER_ABSORB);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_PIKACHU), ABILITY_ELECTRIC_SURGE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_RAICHU), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_CHARIZARD), ABILITY_WIND_RIDER);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_GARCHOMP), ABILITY_SAND_FORCE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_FLUTTER_MANE), ABILITY_FOREWARN);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_KYOGRE), ABILITY_RAIN_DISH);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_ARCEUS_NORMAL), ABILITY_INNER_FOCUS);

    // Sweep every species slot verifying valid ability ID and zero overlap with vanilla or Balance abilities.
    CustomBalance_SetBalanceModeEnabled(TRUE);
    for (sp = 1; sp < NUM_SPECIES; sp++)
    {
        enum Ability passive = CustomPassive_GetSpeciesPassive((enum Species)sp);
        u32 slot;

        if (passive == ABILITY_NONE)
            continue;

        activeCount++;
        EXPECT_LT((u32)passive, (u32)ABILITIES_COUNT_GEN9);
        for (slot = 0; slot < NUM_ABILITY_SLOTS; slot++)
        {
            EXPECT_NE(passive, gSpeciesInfo[sp].abilities[slot]);
            EXPECT_NE(passive, GetSpeciesAbility((enum Species)sp, slot));
        }
    }
    EXPECT_EQ(activeCount, 1571u);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomPassive toggle bit 29, balanceModeMask bit 5, and duplicate suppression")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();

    // Default OFF: fast-path, getter, mode mask bit 5, and effective lookup are all OFF/NONE.
    EXPECT_EQ(CustomPassive_IsEnabled(), FALSE);
    EXPECT_EQ(CUSTOM_PASSIVE_IS_MAYBE_ON(), FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0u);
    EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_RAICHU, ABILITY_STATIC), ABILITY_NONE);

    // Enabling sets only bit 29 (CUSTOM_BALANCE_MODE_MASK_PASSIVE) without mutating bits 24..28.
    CustomPassive_SetEnabled(TRUE);
    EXPECT_EQ(CustomPassive_IsEnabled(), TRUE);
    EXPECT_NE(CUSTOM_PASSIVE_IS_MAYBE_ON(), 0);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON), TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_PASSIVE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);

    // Effective species lookup returns passive when distinct and suppresses duplicates.
    EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_RAICHU, ABILITY_STATIC), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_RAICHU, ABILITY_LEVITATE), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_NONE, ABILITY_NONE), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_EGG, ABILITY_NONE), ABILITY_NONE);

    // Invalid SaveBlock3 header fails closed even while bit 29 is physically set.
    gSaveBlock3Ptr->custom.magic = 0;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    EXPECT_EQ(CustomPassive_IsEnabled(), FALSE);
    EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_RAICHU, ABILITY_STATIC), ABILITY_NONE);

    // SetEnabled(TRUE) repairs uninitialized SaveBlock3 cleanly and disables cleanly back to 0.
    CustomPassive_SetEnabled(TRUE);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomPassive_IsEnabled(), TRUE);
    CustomPassive_SetEnabled(FALSE);
    EXPECT_EQ(CustomPassive_IsEnabled(), FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0u);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomPassive battle suppression, Mold Breaker, Ability Shield, and duplicate rules")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    // Seed Player Raichu (Static + passive Levitate) vs Opponent Weezing (Neutralizing Gas + passive Magic Guard).
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_RAICHU, 0x1111u, ITEM_NONE, ABILITY_STATIC);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_WEEZING, 0x2222u, ITEM_NONE, ABILITY_NEUTRALIZING_GAS);

    // Toggle OFF suppresses battle queries completely.
    CustomPassive_SetEnabled(FALSE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_LEVITATE), FALSE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_STATIC), TRUE);

    // Toggle ON + sync activates Raichu's passive Levitate alongside Static.
    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_STATIC), TRUE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_LEVITATE), TRUE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_NONE), FALSE);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(MAX_BATTLERS_COUNT), ABILITY_NONE);

    // Off-field / attackerInParty guards return ABILITY_NONE.
    gBattleStruct->battlerState[B_BATTLER_0].notOnField = TRUE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    gBattleStruct->battlerState[B_BATTLER_0].notOnField = FALSE;
    gSpecialStatuses[B_BATTLER_0].attackerInParty = TRUE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    gSpecialStatuses[B_BATTLER_0].attackerInParty = FALSE;

    // Runtime duplicate (e.g. Skill Swap grants Levitate) suppresses the passive slot while HasBattlerAbility stays TRUE.
    gBattleMons[B_BATTLER_0].ability = ABILITY_LEVITATE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_LEVITATE), TRUE);
    gBattleMons[B_BATTLER_0].ability = ABILITY_STATIC;

    // Gastro Acid suppresses passive.
    gBattleMons[B_BATTLER_0].volatiles.gastroAcid = TRUE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetBattlerPassiveInternal(B_BATTLER_0, TRUE, FALSE), ABILITY_NONE);
    gBattleMons[B_BATTLER_0].volatiles.gastroAcid = FALSE;

    // Neutralizing Gas suppresses passive unless protected by Ability Shield (and noAbilityShield bypasses shield).
    gBattleMons[B_BATTLER_1].volatiles.neutralizingGas = TRUE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    gBattleMons[B_BATTLER_0].item = ITEM_ABILITY_SHIELD;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_GetBattlerPassiveInternal(B_BATTLER_0, FALSE, TRUE), ABILITY_NONE);
    gBattleMons[B_BATTLER_0].item = ITEM_NONE;
    gBattleMons[B_BATTLER_1].volatiles.neutralizingGas = FALSE;

    // Mold Breaker breaks breakable passive (Levitate), while ignoreMoldBreaker and Ability Shield preserve it.
    gBattlerAttacker = B_BATTLER_1;
    gBattleStruct->moldBreakerActive = TRUE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_LEVITATE), FALSE);
    EXPECT_EQ(CustomPassive_GetBattlerPassiveInternal(B_BATTLER_0, TRUE, FALSE), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_HasBattlerAbilityIgnoreMoldBreaker(B_BATTLER_0, ABILITY_LEVITATE), TRUE);
    gBattleMons[B_BATTLER_0].item = ITEM_ABILITY_SHIELD;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_LEVITATE);
    gBattleMons[B_BATTLER_0].item = ITEM_NONE;
    gBattleStruct->moldBreakerActive = FALSE;

    // Verify NULL gBattleStruct safety for unit callers without full battle allocation.
    {
        struct BattleStruct *tmp = gBattleStruct;
        gBattleStruct = NULL;
        EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_LEVITATE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_0), ABILITY_LEVITATE);
        gBattleStruct = tmp;
    }

    EndPassiveBattleFixture(fx);
    Free(fx);
}

TEST("CustomPassive fair-play disclosure redacts unrevealed, Illusion, and transformed opponents")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_RAICHU, 0x1001u, ITEM_NONE, ABILITY_STATIC);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_ZOROARK, 0x2001u, ITEM_NONE, ABILITY_ILLUSION);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_1, MAX_BATTLERS_COUNT, SPECIES_GENGAR, 0x2002u, ITEM_NONE, ABILITY_CURSED_BODY);

    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    // Player passive is always publicly disclosed when ON.
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_0), TRUE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_0), ABILITY_LEVITATE);

    // Unrevealed opponent passive is strictly concealed.
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_ZOROARK, ABILITY_ILLUSION), ABILITY_NONE);

    // Under active Illusion, even calling MarkBattlerRevealed must NOT disclose passive or taint partyRevealedMask.
    gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_ON;
    gBattleStruct->illusion[B_BATTLER_1].mon = &gParties[B_TRAINER_OPPONENT_A][PARTY_SLOT_1];
    CustomPassive_MarkBattlerRevealed(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_ZOROARK, ABILITY_ILLUSION), ABILITY_NONE);

    // After Illusion clears, re-syncing still keeps Zoroark hidden until revealed without Illusion.
    gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_OFF;
    gBattleStruct->illusion[B_BATTLER_1].mon = NULL;
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);

    // Revealing without Illusion discloses active passive and records party slot memory across switch-out/in.
    CustomPassive_MarkBattlerRevealed(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), TRUE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_COMPETITIVE);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_ZOROARK, ABILITY_ILLUSION), ABILITY_COMPETITIVE);

    // ClearBattler clears active slot without wiping partyRevealedMask; re-entering remembers revealed slot.
    CustomPassive_ClearBattler(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_ZOROARK, ABILITY_ILLUSION), ABILITY_COMPETITIVE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), TRUE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_COMPETITIVE);

    // Re-entering under Illusion MUST re-conceal passive even though party slot 0 was previously revealed.
    gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_ON;
    gBattleStruct->illusion[B_BATTLER_1].mon = &gParties[B_TRAINER_OPPONENT_A][PARTY_SLOT_1];
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_OFF;
    gBattleStruct->illusion[B_BATTLER_1].mon = NULL;

    // CopyBattler (Transform) copies passive and clears activeRevealedMask; marking transformed does not taint party slot.
    CustomPassive_ResetBattleState();
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_DITTO, 0x2009u, ITEM_NONE, ABILITY_LIMBER);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    gBattleMons[B_BATTLER_1].volatiles.transformed = TRUE;
    CustomPassive_CopyBattler(B_BATTLER_1, B_BATTLER_0);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_1), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    CustomPassive_MarkBattlerRevealed(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_DITTO, ABILITY_LIMBER), ABILITY_NONE);

    EndPassiveBattleFixture(fx);
    Free(fx);
}

#if CUSTOM_MGBA_EXT
TEST("CustomPassive 464B packet sync covers HPT3, HPT5, HPT8, HPT9, and HPTI with fair-play redaction")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    // Compile-time / runtime ABI checks for exact 464 B sizes and new field offsets.
    EXPECT_EQ(sizeof(struct CustomMgbaStatusEditorPacket), 464u);
    EXPECT_EQ(offsetof(struct CustomMgbaStatusEditorPacket, passiveAbility), 0x0C2u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleHudPacket), 464u);
    EXPECT_EQ(offsetof(struct CustomMgbaBattleHudPacket, battlerPassiveAbilities), 0x14Eu);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleUiPacket), 464u);
    EXPECT_EQ(offsetof(struct CustomMgbaBattleUiPacket, actingPassiveAbility), 0x16Eu);
    EXPECT_EQ(offsetof(struct CustomMgbaBattleUiPacket, battlerPassiveAbilities), 0x170u);
    EXPECT_EQ(sizeof(struct CustomMgbaPartyFocusDetail), 96u);
    EXPECT_EQ(offsetof(struct CustomMgbaPartyFocusDetail, passiveAbility), 0x48u);
    EXPECT_EQ(sizeof(struct CustomMgbaPartyOppSlot), 12u);
    EXPECT_EQ(offsetof(struct CustomMgbaPartyOppSlot, passiveAbility), 0x0Au);
    EXPECT_EQ(sizeof(struct CustomMgbaPartyUiPacket), 464u);
    EXPECT_EQ(offsetof(struct CustomMgbaPartyUiPacket, balanceModeMask), 0x15Cu);
    EXPECT_EQ(offsetof(struct CustomMgbaPartyUiPacket, partyPassiveAbilities), 0x15Eu);
    EXPECT_EQ(sizeof(struct CustomMgbaSummaryPacket), 464u);
    EXPECT_EQ(offsetof(struct CustomMgbaSummaryPacket, balanceModeMask), 0x0E9u);
    EXPECT_EQ(offsetof(struct CustomMgbaSummaryPacket, passiveAbility), 0x0EAu);

    // Seed Player[0]=Raichu, Player[1]=Charizard, Opp[0]=Gengar, Opp[1]=Pikachu.
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_RAICHU, 0x3001u, ITEM_NONE, ABILITY_STATIC);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_1, MAX_BATTLERS_COUNT, SPECIES_CHARIZARD, 0x3002u, ITEM_NONE, ABILITY_BLAZE);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_GENGAR, 0x4001u, ITEM_NONE, ABILITY_CURSED_BODY);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_1, MAX_BATTLERS_COUNT, SPECIES_PIKACHU, 0x4002u, ITEM_NONE, ABILITY_STATIC);
    CalculatePlayerPartyCount();

    // 1. HPT3 (Status Editor): OFF -> 0, ON -> Raichu passive Levitate + bit 5.
#if CUSTOM_STATE_EDITOR
    {
        struct CustomMgbaStatusEditorPacket pkt3;
        CustomPassive_SetEnabled(FALSE);
        EXPECT_EQ(CustomStateEditorUi_InitForParty(0), TRUE);
        CustomStateEditorUi_BuildPacket(&pkt3);
        EXPECT_EQ(pkt3.balanceModeMask, 0u);
        EXPECT_EQ(pkt3.passiveAbility, ABILITY_NONE);

        CustomPassive_SetEnabled(TRUE);
        CustomStateEditorUi_BuildPacket(&pkt3);
        EXPECT_EQ(pkt3.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_PASSIVE);
        EXPECT_EQ(pkt3.passiveAbility, ABILITY_LEVITATE);
    }
#endif

    // 2. HPTI (Summary Screen): OFF -> 0, ON -> Raichu passive Levitate + bit 5; Egg -> 0.
#if CUSTOM_SUMMARY_HD_UI
    {
        struct CustomMgbaSummaryPacket pktI;
        struct Pokemon eggMon;
        u8 isEgg = 1;

        CustomPassive_SetEnabled(FALSE);
        EXPECT_EQ(CustomSummaryUi_InitState(SUMMARY_MODE_NORMAL, gParties[B_TRAINER_PLAYER], 0, 1, DummyPassiveSummaryCallback), TRUE);
        CustomSummaryUi_BuildPacket(&pktI);
        EXPECT_EQ(pktI.balanceModeMask, 0u);
        EXPECT_EQ(pktI.passiveAbility, ABILITY_NONE);

        CustomPassive_SetEnabled(TRUE);
        CustomSummaryUi_BuildPacket(&pktI);
        EXPECT_EQ(pktI.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_PASSIVE);
        EXPECT_EQ(pktI.passiveAbility, ABILITY_LEVITATE);

        CreateMon(&eggMon, SPECIES_RAICHU, 1, 0x9999u, OTID_STRUCT_PLAYER_ID);
        SetMonData(&eggMon, MON_DATA_IS_EGG, &isEgg);
        EXPECT_EQ(CustomSummaryUi_InitState(SUMMARY_MODE_NORMAL, &eggMon, 0, 0, DummyPassiveSummaryCallback), TRUE);
        CustomSummaryUi_BuildPacket(&pktI);
        EXPECT_EQ(pktI.passiveAbility, ABILITY_NONE);
    }
#endif

    // 3. HPT5 (Battle HUD) & HPT8 (Battle UI): player visible, unrevealed/Illusion opp redacted, revealed opp visible.
    CustomPassive_SetEnabled(FALSE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
#if CUSTOM_BATTLE_HUD
    {
        struct CustomMgbaBattleHudPacket pkt5;
        CustomBattleHud_BuildPacket(&pkt5);
        EXPECT_EQ(pkt5.balanceModeMask, 0u);
        EXPECT_EQ(pkt5.battlerPassiveAbilities[0], ABILITY_NONE);
        EXPECT_EQ(pkt5.battlerPassiveAbilities[2], ABILITY_NONE);
    }
#endif
#if CUSTOM_BATTLE_HD_UI
    {
        struct CustomMgbaBattleUiPacket pkt8;
        CustomBattleUi_BuildPacket(&pkt8, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
        EXPECT_EQ(pkt8.balanceModeMask, 0u);
        EXPECT_EQ(pkt8.actingPassiveAbility, ABILITY_NONE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[0], ABILITY_NONE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[2], ABILITY_NONE);
    }
#endif

    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
#if CUSTOM_BATTLE_HUD
    {
        struct CustomMgbaBattleHudPacket pkt5;
        CustomBattleHud_BuildPacket(&pkt5);
        EXPECT_EQ(pkt5.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_PASSIVE);
        EXPECT_EQ(pkt5.battlerPassiveAbilities[0], ABILITY_LEVITATE);
        EXPECT_EQ(pkt5.battlerPassiveAbilities[2], ABILITY_NONE); /* unrevealed opponent */
    }
#endif
#if CUSTOM_BATTLE_HD_UI
    {
        struct CustomMgbaBattleUiPacket pkt8;
        CustomBattleUi_BuildPacket(&pkt8, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
        EXPECT_EQ(pkt8.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_PASSIVE);
        EXPECT_EQ(pkt8.actingPassiveAbility, ABILITY_LEVITATE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[0], ABILITY_LEVITATE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[2], ABILITY_NONE); /* unrevealed opponent */
    }
#endif

    // Reveal opponent Gengar (passive Infiltrator) and verify HPT5/HPT8/HPT9 expose it, then redact under Illusion.
    CustomPassive_MarkBattlerRevealed(B_BATTLER_1);
#if CUSTOM_BATTLE_HUD
    {
        struct CustomMgbaBattleHudPacket pkt5;
        CustomBattleHud_BuildPacket(&pkt5);
        EXPECT_EQ(pkt5.battlerPassiveAbilities[2], ABILITY_INFILTRATOR);

        gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_ON;
        gBattleStruct->illusion[B_BATTLER_1].mon = &gParties[B_TRAINER_OPPONENT_A][PARTY_SLOT_1];
        CustomBattleHud_BuildPacket(&pkt5);
        EXPECT_EQ(pkt5.battlerPassiveAbilities[2], ABILITY_NONE);
        gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_OFF;
        gBattleStruct->illusion[B_BATTLER_1].mon = NULL;
    }
#endif
#if CUSTOM_BATTLE_HD_UI
    {
        struct CustomMgbaBattleUiPacket pkt8;
        CustomBattleUi_BuildPacket(&pkt8, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
        EXPECT_EQ(pkt8.actingPassiveAbility, ABILITY_LEVITATE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[2], ABILITY_INFILTRATOR);

        // LIVE phase clears actingPassiveAbility while keeping public battler passives.
        CustomBattleUi_BuildPacket(&pkt8, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE);
        EXPECT_EQ(pkt8.actingPassiveAbility, ABILITY_NONE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[0], ABILITY_LEVITATE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[2], ABILITY_INFILTRATOR);

        gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_ON;
        gBattleStruct->illusion[B_BATTLER_1].mon = &gParties[B_TRAINER_OPPONENT_A][PARTY_SLOT_1];
        CustomBattleUi_BuildPacket(&pkt8, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[2], ABILITY_NONE);
        gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_OFF;
        gBattleStruct->illusion[B_BATTLER_1].mon = NULL;
    }
#endif

    // 4. HPT9 (Party Screen): player passives + focus + active/benched/unseen/Illusion opponent tracker.
#if CUSTOM_PARTY_HD_UI
    {
        struct CustomMgbaPartyUiPacket pkt9;
        struct CustomPartyUiMenuSnapshot snap;

        memset(&snap, 0, sizeof(snap));
        snap.cursorSlot = 0;
        snap.reorderSrcSlot = -1;

        CustomPartyUi_ResetBattleTracker();
        CustomPartyUi_ObserveLiveBattle();
        CustomPartyUi_BuildPacket(&pkt9, &snap);
        EXPECT_EQ(pkt9.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_PASSIVE);
        EXPECT_EQ(pkt9.partyPassiveAbilities[0], ABILITY_LEVITATE);
        EXPECT_EQ(pkt9.partyPassiveAbilities[1], ABILITY_WIND_RIDER);
        EXPECT_EQ(pkt9.focus.passiveAbility, ABILITY_LEVITATE);
        EXPECT_EQ(pkt9.oppTracker[0].passiveAbility, ABILITY_INFILTRATOR);
        EXPECT_EQ(pkt9.oppTracker[1].passiveAbility, ABILITY_NONE); /* unseen blind slot */

        // Switch opponent to slot 1 (unrevealed Pikachu): slot 0 benched keeps revealed passive, slot 1 stays 0.
        SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_1, B_BATTLER_1, SPECIES_PIKACHU, 0x4002u, ITEM_NONE, ABILITY_STATIC);
        CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
        CustomPartyUi_ObserveLiveBattle();
        CustomPartyUi_BuildPacket(&pkt9, &snap);
        EXPECT_EQ(pkt9.oppTracker[0].passiveAbility, ABILITY_INFILTRATOR); /* revealed benched */
        EXPECT_EQ(pkt9.oppTracker[1].passiveAbility, ABILITY_NONE);        /* active but unrevealed */

        // Disguised opponent on field must strictly zero oppTracker passive.
        gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_ON;
        gBattleStruct->illusion[B_BATTLER_1].mon = &gParties[B_TRAINER_OPPONENT_A][PARTY_SLOT_0];
        CustomPartyUi_ObserveLiveBattle();
        CustomPartyUi_BuildPacket(&pkt9, &snap);
        EXPECT_EQ(pkt9.oppTracker[0].passiveAbility, ABILITY_NONE); /* active disguise overlays slot 0 */
        gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_OFF;
        gBattleStruct->illusion[B_BATTLER_1].mon = NULL;

        // Post-switch battle-ordered party: slot 0 holds active switched-in Charizard while
        // gBattlerPartyIndexes[B_BATTLER_0] == PARTY_SLOT_1, and slot 1 holds benched lead Raichu.
        {
            struct Pokemon tmp = gParties[B_TRAINER_PLAYER][PARTY_SLOT_0];
            gParties[B_TRAINER_PLAYER][PARTY_SLOT_0] = gParties[B_TRAINER_PLAYER][PARTY_SLOT_1];
            gParties[B_TRAINER_PLAYER][PARTY_SLOT_1] = tmp;

            gBattlerPartyIndexes[B_BATTLER_0] = PARTY_SLOT_1;
            PokemonToBattleMon(&gParties[B_TRAINER_PLAYER][PARTY_SLOT_0], &gBattleMons[B_BATTLER_0]);
            gBattleMons[B_BATTLER_0].ability = ABILITY_BLAZE;
            CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
            gBattleMons[B_BATTLER_0].volatiles.gastroAcid = TRUE;

            snap.cursorSlot = 0;
            CustomPartyUi_BuildPacket(&pkt9, &snap);
            EXPECT_EQ(pkt9.partyPassiveAbilities[0], ABILITY_NONE);     /* active slot 0 suppressed by Gastro Acid */
            EXPECT_EQ(pkt9.focus.passiveAbility, ABILITY_NONE);
            EXPECT_EQ(pkt9.partyPassiveAbilities[1], ABILITY_LEVITATE); /* benched slot 1 keeps species passive */

            // Fainted lead (hp == 0 / absent / cleared active passive) falls back to species passive.
            gBattleMons[B_BATTLER_0].volatiles.gastroAcid = FALSE;
            gBattleMons[B_BATTLER_0].hp = 0;
            gAbsentBattlerFlags |= (1u << B_BATTLER_0);
            CustomPassive_ClearBattler(B_BATTLER_0);

            CustomPartyUi_BuildPacket(&pkt9, &snap);
            EXPECT_EQ(pkt9.partyPassiveAbilities[0], ABILITY_WIND_RIDER);
            EXPECT_EQ(pkt9.focus.passiveAbility, ABILITY_WIND_RIDER);
            EXPECT_EQ(pkt9.partyPassiveAbilities[1], ABILITY_LEVITATE);
            gAbsentBattlerFlags = 0;
        }

        // Toggling PASSIVE OFF clears all HPT9 passive fields cleanly.
        CustomPassive_SetEnabled(FALSE);
        CustomPartyUi_BuildPacket(&pkt9, &snap);
        EXPECT_EQ(pkt9.balanceModeMask, 0u);
        EXPECT_EQ(pkt9.partyPassiveAbilities[0], ABILITY_NONE);
        EXPECT_EQ(pkt9.partyPassiveAbilities[1], ABILITY_NONE);
        EXPECT_EQ(pkt9.focus.passiveAbility, ABILITY_NONE);
        EXPECT_EQ(pkt9.oppTracker[0].passiveAbility, ABILITY_NONE);
    }
#endif

    EndPassiveBattleFixture(fx);
    Free(fx);
}
#endif // CUSTOM_MGBA_EXT

SINGLE_BATTLE_TEST("CustomPassive battle send-out syncs both sides when ON and yields NONE when OFF")
{
    bool32 enabled;
    PARAMETRIZE { enabled = FALSE; }
    PARAMETRIZE { enabled = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(enabled);
        PLAYER(SPECIES_RAICHU) { Ability(ABILITY_STATIC); }
        OPPONENT(SPECIES_GENGAR) { Ability(ABILITY_CURSED_BODY); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        if (enabled)
        {
            EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_LEVITATE);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_INFILTRATOR);
            EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(playerId), ABILITY_LEVITATE);
            EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_NONE);
        }
        else
        {
            EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_NONE);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_NONE);
        }
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive switch-in updates active passive cleanly after ClearBattler")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_PIKACHU) { Ability(ABILITY_STATIC); }
        PLAYER(SPECIES_RAICHU) { Ability(ABILITY_STATIC); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        SWITCH_OUT_MESSAGE("Pikachu");
        SEND_IN_MESSAGE("Raichu");
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_LEVITATE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(playerId), ABILITY_LEVITATE);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Mega Evolution form change updates active passive")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_CHARIZARD) { Ability(ABILITY_BLAZE); Item(ITEM_CHARIZARDITE_X); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, gimmick: GIMMICK_MEGA); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_MEGA_EVOLUTION, player);
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        EXPECT_EQ(player->species, SPECIES_CHARIZARD_MEGA_X);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_STALWART);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Transform copies target passive without prematurely revealing opponent")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_RAICHU) { Ability(ABILITY_STATIC); }
        OPPONENT(SPECIES_DITTO) { Ability(ABILITY_LIMBER); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_TRANSFORM); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TRANSFORM, opponent);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_LEVITATE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_NONE);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Gastro Acid suppresses passive unless protected by Ability Shield")
{
    enum Item heldItem;
    PARAMETRIZE { heldItem = ITEM_NONE; }
    PARAMETRIZE { heldItem = ITEM_ABILITY_SHIELD; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_RAICHU) { Ability(ABILITY_STATIC); Item(heldItem); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_GASTRO_ACID); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        if (heldItem == ITEM_ABILITY_SHIELD)
            EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_LEVITATE);
        else
            EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_NONE);
        CustomPassive_SetEnabled(FALSE);
    }
}

TEST("CustomPassive 2-ability helpers, SafeUq412Multiply clamping, passState, and test override")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    // Exact rounding parity with uq4_12_multiply and uq4_12_multiply_half_down.
    EXPECT_EQ(CustomPassive_SafeUq412Multiply(0, 0), uq4_12_multiply(0, 0));
    EXPECT_EQ(CustomPassive_SafeUq412MultiplyHalfDown(0, 0), uq4_12_multiply_half_down(0, 0));
    EXPECT_EQ(CustomPassive_SafeUq412Multiply(UQ_4_12(1.5), UQ_4_12(1.5)), uq4_12_multiply(UQ_4_12(1.5), UQ_4_12(1.5)));
    EXPECT_EQ(CustomPassive_SafeUq412MultiplyHalfDown(UQ_4_12(1.5), UQ_4_12(1.5)), uq4_12_multiply_half_down(UQ_4_12(1.5), UQ_4_12(1.5)));
    EXPECT_EQ(CustomPassive_SafeUq412Multiply(UQ_4_12(1.3), UQ_4_12(1.5)), uq4_12_multiply(UQ_4_12(1.3), UQ_4_12(1.5)));
    EXPECT_EQ(CustomPassive_SafeUq412MultiplyHalfDown(UQ_4_12(1.3), UQ_4_12(1.5)), uq4_12_multiply_half_down(UQ_4_12(1.3), UQ_4_12(1.5)));
    // Exact half-way point (0.5 * 1 = 2048/4096): half-up rounds to 1, half-down rounds to 0.
    EXPECT_EQ(CustomPassive_SafeUq412Multiply(UQ_4_12(0.5), 1u), 1u);
    EXPECT_EQ(CustomPassive_SafeUq412MultiplyHalfDown(UQ_4_12(0.5), 1u), 0u);
    // Overflow clamping at 0xFFFFu without wrap-around.
    EXPECT_EQ(CustomPassive_SafeUq412Multiply(UQ_4_12(8.0), UQ_4_12(4.0)), 0xFFFFu);
    EXPECT_EQ(CustomPassive_SafeUq412MultiplyHalfDown(UQ_4_12(8.0), UQ_4_12(4.0)), 0xFFFFu);
    EXPECT_EQ(CustomPassive_SafeUq412Multiply(0xFFFFu, 0xFFFFu), 0xFFFFu);
    EXPECT_EQ(CustomPassive_SafeUq412MultiplyHalfDown(0xFFFFu, 0xFFFFu), 0xFFFFu);

    // 2-ability inline helpers and AI-calc short-circuit.
    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_RAICHU, 0x5101u, ITEM_NONE, ABILITY_STATIC);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    EXPECT_EQ(CustomPassive_HasAbility(B_BATTLER_0, ABILITY_STATIC, ABILITY_STATIC), TRUE);
    EXPECT_EQ(CustomPassive_HasAbility(B_BATTLER_0, ABILITY_STATIC, ABILITY_LEVITATE), TRUE);
    EXPECT_EQ(CustomPassive_HasAbility(B_BATTLER_0, ABILITY_STATIC, ABILITY_NONE), FALSE);
    EXPECT_EQ(CustomPassive_GetSecondAbility(B_BATTLER_0, ABILITY_STATIC), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_GetSecondAbility(B_BATTLER_0, ABILITY_LEVITATE), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetSecondAbilityForCalc(B_BATTLER_0, ABILITY_STATIC, FALSE), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_GetSecondAbilityForCalc(B_BATTLER_0, ABILITY_STATIC, TRUE), ABILITY_NONE);

    // Mold Breaker breaks HasAbility while HasAbilityIgnoreMoldBreaker retains passive.
    gBattlerAttacker = B_BATTLER_1;
    gBattleStruct->moldBreakerActive = TRUE;
    EXPECT_EQ(CustomPassive_HasAbility(B_BATTLER_0, ABILITY_STATIC, ABILITY_LEVITATE), FALSE);
    EXPECT_EQ(CustomPassive_HasAbilityIgnoreMoldBreaker(B_BATTLER_0, ABILITY_STATIC, ABILITY_LEVITATE), TRUE);
    gBattleStruct->moldBreakerActive = FALSE;

    // Pass state accessors, clear, bounds, and TESTING override helper.
    CustomPassive_SetPassState(CUSTOM_PASSIVE_PASS_SWITCHIN, 1);
    CustomPassive_SetPassState(CUSTOM_PASSIVE_PASS_SCRIPT, 0x15u);
    CustomPassive_SetPassState(CUSTOM_PASSIVE_PASS_COUNT, 0xFFu);
    EXPECT_EQ(CustomPassive_GetPassState(CUSTOM_PASSIVE_PASS_SWITCHIN), 1u);
    EXPECT_EQ(CustomPassive_GetPassState(CUSTOM_PASSIVE_PASS_SCRIPT), 0x15u);
    EXPECT_EQ(CustomPassive_GetPassState(CUSTOM_PASSIVE_PASS_COUNT), 0u);
    CustomPassive_ClearPassStates();
    EXPECT_EQ(CustomPassive_GetPassState(CUSTOM_PASSIVE_PASS_SWITCHIN), 0u);
    EXPECT_EQ(CustomPassive_GetPassState(CUSTOM_PASSIVE_PASS_SCRIPT), 0u);

    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_SPEED_BOOST);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_SPEED_BOOST);

    // Per-battler script pass masks isolate sibling battlers and clear cleanly.
    CustomPassive_SetSwitchInPassPending(B_BATTLER_0, TRUE);
    CustomPassive_SetWeatherPassPending(B_BATTLER_1, TRUE);
    CustomPassive_SetTerrainPassPending(B_BATTLER_0, TRUE);
    EXPECT_EQ(CustomPassive_IsSwitchInPassPending(B_BATTLER_0), TRUE);
    EXPECT_EQ(CustomPassive_IsSwitchInPassPending(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_IsWeatherPassPending(B_BATTLER_0), FALSE);
    EXPECT_EQ(CustomPassive_IsWeatherPassPending(B_BATTLER_1), TRUE);
    EXPECT_EQ(CustomPassive_IsTerrainPassPending(B_BATTLER_0), TRUE);
    CustomPassive_ClearBattler(B_BATTLER_0);
    EXPECT_EQ(CustomPassive_IsSwitchInPassPending(B_BATTLER_0), FALSE);
    EXPECT_EQ(CustomPassive_IsTerrainPassPending(B_BATTLER_0), FALSE);
    EXPECT_EQ(CustomPassive_IsWeatherPassPending(B_BATTLER_1), TRUE);
    CustomPassive_ClearPassStates();
    EXPECT_EQ(CustomPassive_IsWeatherPassPending(B_BATTLER_1), FALSE);

    // Grounded AI isolation: checkPassive=FALSE ignores passive Levitate while live checkPassive=TRUE honors it.
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    EXPECT_EQ(IsBattlerGrounded(B_BATTLER_0, ABILITY_STATIC, HOLD_EFFECT_NONE), FALSE);
    EXPECT_EQ(IsBattlerGroundedInternal(B_BATTLER_0, ABILITY_STATIC, HOLD_EFFECT_NONE, FALSE), TRUE);
    EXPECT_EQ(IsBattlerTerrainAffected(B_BATTLER_0, ABILITY_STATIC, HOLD_EFFECT_NONE, B_TERRAIN_MISTY, B_TERRAIN_MISTY), FALSE);
    EXPECT_EQ(IsBattlerTerrainAffectedInternal(B_BATTLER_0, ABILITY_STATIC, HOLD_EFFECT_NONE, B_TERRAIN_MISTY, B_TERRAIN_MISTY, FALSE), TRUE);
    EXPECT_EQ(IsAnyTerrainAffected(B_BATTLER_0, ABILITY_STATIC, HOLD_EFFECT_NONE, B_TERRAIN_MISTY), FALSE);
    EXPECT_EQ(IsAnyTerrainAffectedInternal(B_BATTLER_0, ABILITY_STATIC, HOLD_EFFECT_NONE, B_TERRAIN_MISTY, FALSE), TRUE);

    EndPassiveBattleFixture(fx);
    Free(fx);
}

TEST("CustomPassive Prerequisite #4 re-redacts opponent passive after Mega Evolution form change")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_RAICHU, 0x5201u, ITEM_NONE, ABILITY_STATIC);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_CHARIZARD, 0x5202u, ITEM_CHARIZARDITE_X, ABILITY_BLAZE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    // Base Charizard passive starts concealed, then becomes public when observed.
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    CustomPassive_MarkBattlerRevealed(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), TRUE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_WIND_RIDER);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_CHARIZARD, ABILITY_BLAZE), ABILITY_WIND_RIDER);

    // Mega Evolution to Charizard-Mega-X changes passive to ABILITY_STALWART and MUST strictly re-redact.
    gBattleMons[B_BATTLER_1].species = SPECIES_CHARIZARD_MEGA_X;
    gBattleMons[B_BATTLER_1].ability = ABILITY_TOUGH_CLAWS;
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_1), ABILITY_STALWART);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_CHARIZARD_MEGA_X, ABILITY_TOUGH_CLAWS), ABILITY_NONE);

    // Observing ABILITY_STALWART discloses the Mega form's passive across both field and party APIs.
    CustomPassive_MarkBattlerRevealed(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), TRUE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_STALWART);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_CHARIZARD_MEGA_X, ABILITY_TOUGH_CLAWS), ABILITY_STALWART);

    EndPassiveBattleFixture(fx);
    Free(fx);
}

TEST("CustomPassive auto-reveal records passive without corrupting sPublicLedger even under Ability Shield + Neutralizing Gas")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_WEEZING, 0x5301u, ITEM_NONE, ABILITY_NEUTRALIZING_GAS);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_MAGMAR, 0x5302u, ITEM_NONE, ABILITY_FLAME_BODY);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    // Recording opponent's passive Drought reveals passive without touching normal-ability sPublicLedger.
    EXPECT_EQ(CustomPassive_IsPassiveTrigger(B_BATTLER_1, ABILITY_DROUGHT), TRUE);
    EXPECT_EQ(CustomPassive_IsPassiveTrigger(B_BATTLER_1, ABILITY_FLAME_BODY), FALSE);
    RecordAbilityBattle(B_BATTLER_1, ABILITY_DROUGHT);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), TRUE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_DROUGHT);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
    EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(B_BATTLER_1), ABILITY_NONE);
#endif

    // Under Neutralizing Gas + Ability Shield, passive still counts as a passive trigger and auto-reveals cleanly.
    CustomPassive_ResetBattleState();
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    gBattleMons[B_BATTLER_0].volatiles.neutralizingGas = TRUE;
    gBattleMons[B_BATTLER_1].item = ITEM_ABILITY_SHIELD;
    EXPECT_EQ(CustomPassive_IsPassiveTrigger(B_BATTLER_1, ABILITY_DROUGHT), TRUE);
    RecordAbilityBattle(B_BATTLER_1, ABILITY_DROUGHT);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_DROUGHT);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
    EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(B_BATTLER_1), ABILITY_NONE);
#endif

    EndPassiveBattleFixture(fx);
    Free(fx);
}

SINGLE_BATTLE_TEST("CustomPassive Prerequisite #4 live Mega Evolution re-redacts opponent passive after Wind Rider reveal")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_CHARIZARD) { Ability(ABILITY_BLAZE); Item(ITEM_CHARIZARDITE_X); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_TAILWIND); }
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE, gimmick: GIMMICK_MEGA); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TAILWIND, opponent);
        ABILITY_POPUP(opponent, ABILITY_WIND_RIDER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_MEGA_EVOLUTION, opponent);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->species, SPECIES_CHARIZARD_MEGA_X);
        EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 1);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_STALWART);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_NONE);
        EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_CHARIZARD_MEGA_X, ABILITY_TOUGH_CLAWS), ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive 2-pass switch-in runs Normal then Passive and auto-reveals opponent passive without ledger corruption")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_MASQUERAIN) { Ability(ABILITY_INTIMIDATE); Speed(100); }
        OPPONENT(SPECIES_MAGMAR) { Ability(ABILITY_FLAME_BODY); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_INTIMIDATE);
        ABILITY_POPUP(player, ABILITY_DOWNLOAD);
        ABILITY_POPUP(opponent, ABILITY_DROUGHT);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE - 1);
        EXPECT(player->statStages[STAT_ATK] == DEFAULT_STAT_STAGE + 1
            || player->statStages[STAT_SPATK] == DEFAULT_STAT_STAGE + 1);
        EXPECT_NE(gBattleWeather & B_WEATHER_SUN, 0u);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_DROUGHT);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive end-of-turn passive triggers Speed Boost cleanly")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_KRICKETUNE) { Ability(ABILITY_SWARM); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        ABILITY_POPUP(player, ABILITY_SPEED_BOOST);
    } THEN {
        EXPECT_EQ(player->statStages[STAT_SPEED], DEFAULT_STAT_STAGE + 1);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive switch-out runs both Regenerator and Natural Cure cleanly")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_TANGELA) { Ability(ABILITY_REGENERATOR); MaxHP(300); HP(100); Status1(STATUS1_BURN); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        SWITCH_OUT_MESSAGE("Tangela");
        SEND_IN_MESSAGE("Wobbuffet");
    } THEN {
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), SPECIES_TANGELA);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP), 200u);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_STATUS), STATUS1_NONE);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Mold Breaker and Passive Mold Breaker break passive and normal Levitate unless Ability Shield held")
{
    enum Species atkSpecies;
    enum Ability atkAbility;
    enum Species defSpecies;
    enum Ability defAbility;
    enum Item defItem;
    bool32 shouldHit;

    // 1. Plain attacker blocked by Raichu's passive Levitate.
    PARAMETRIZE { atkSpecies = SPECIES_WOBBUFFET; atkAbility = ABILITY_SHADOW_TAG; defSpecies = SPECIES_RAICHU; defAbility = ABILITY_STATIC; defItem = ITEM_NONE; shouldHit = FALSE; }
    // 2. Normal Mold Breaker breaks Raichu's passive Levitate.
    PARAMETRIZE { atkSpecies = SPECIES_PINSIR; atkAbility = ABILITY_MOLD_BREAKER; defSpecies = SPECIES_RAICHU; defAbility = ABILITY_STATIC; defItem = ITEM_NONE; shouldHit = TRUE; }
    // 3. Passive Mold Breaker (Primeape) breaks Raichu's passive Levitate.
    PARAMETRIZE { atkSpecies = SPECIES_PRIMEAPE; atkAbility = ABILITY_VITAL_SPIRIT; defSpecies = SPECIES_RAICHU; defAbility = ABILITY_STATIC; defItem = ITEM_NONE; shouldHit = TRUE; }
    // 4. Ability Shield protects Raichu's passive Levitate from Passive Mold Breaker.
    PARAMETRIZE { atkSpecies = SPECIES_PRIMEAPE; atkAbility = ABILITY_VITAL_SPIRIT; defSpecies = SPECIES_RAICHU; defAbility = ABILITY_STATIC; defItem = ITEM_ABILITY_SHIELD; shouldHit = FALSE; }
    // 5. Passive Mold Breaker (Primeape) breaks Weezing's normal Levitate.
    PARAMETRIZE { atkSpecies = SPECIES_PRIMEAPE; atkAbility = ABILITY_VITAL_SPIRIT; defSpecies = SPECIES_WEEZING; defAbility = ABILITY_LEVITATE; defItem = ITEM_NONE; shouldHit = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(atkSpecies) { Ability(atkAbility); }
        OPPONENT(defSpecies) { Ability(defAbility); Item(defItem); }
    } WHEN {
        TURN { MOVE(player, MOVE_EARTHQUAKE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (shouldHit)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
            HP_BAR(opponent);
        }
        else
        {
            NONE_OF {
                ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
                HP_BAR(opponent);
            }
        }
    } THEN {
        if (shouldHit)
            EXPECT_LT(opponent->hp, opponent->maxHP);
        else
            EXPECT_EQ(opponent->hp, opponent->maxHP);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Neutralizing Gas suppresses passive Levitate unless shielded by Ability Shield")
{
    enum Item defItem;
    PARAMETRIZE { defItem = ITEM_NONE; }
    PARAMETRIZE { defItem = ITEM_ABILITY_SHIELD; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); }
        OPPONENT(SPECIES_RAICHU) { Ability(ABILITY_STATIC); Item(defItem); }
    } WHEN {
        TURN { MOVE(player, MOVE_EARTHQUAKE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (defItem == ITEM_NONE)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
            HP_BAR(opponent);
        }
        else
        {
            NONE_OF {
                ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
                HP_BAR(opponent);
            }
        }
    } THEN {
        if (defItem == ITEM_NONE)
            EXPECT_LT(opponent->hp, opponent->maxHP);
        else
            EXPECT_EQ(opponent->hp, opponent->maxHP);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Skill Swap swaps normal abilities only without stealing or re-triggering passive")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_MAGMAR) { Ability(ABILITY_FLAME_BODY); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_RAIN_DANCE); }
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_SKILL_SWAP); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_DROUGHT);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_RAIN_DANCE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SKILL_SWAP, opponent);
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(player->ability, ABILITY_SHADOW_TAG);
        EXPECT_EQ(opponent->ability, ABILITY_FLAME_BODY);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_DROUGHT);
        EXPECT_NE(CustomPassive_GetBattlerPassive(oppId), ABILITY_DROUGHT);
        EXPECT_NE(gBattleWeather & B_WEATHER_RAIN, 0u);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive MoveEnd 2-pass triggers passive Stamina and Rough Skin cleanly")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_DONPHAN) { Ability(ABILITY_STURDY); }
        OPPONENT(SPECIES_LAPRAS) { Ability(ABILITY_SHELL_ARMOR); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_TACKLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        ABILITY_POPUP(opponent, ABILITY_STAMINA);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        ABILITY_POPUP(player, ABILITY_ROUGH_SKIN);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->statStages[STAT_DEF], DEFAULT_STAT_STAGE + 1);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_STAMINA);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Overcoat passive blocks Sandstorm end-of-turn damage")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_CHANSEY) { Ability(ABILITY_NATURAL_CURE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_SANDSTORM); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SANDSTORM, player);
        NOT HP_BAR(player);
        HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->hp, player->maxHP);
        EXPECT_LT(opponent->hp, opponent->maxHP);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Neutralizing Gas exit reactivates passive Drought via BS_SwitchinAbilities")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_MAGMAR) { Ability(ABILITY_FLAME_BODY); }
    } WHEN {
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_NEUTRALIZING_GAS);
        SWITCH_OUT_MESSAGE("Weezing");
        ABILITY_POPUP(opponent, ABILITY_DROUGHT);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_NE(gBattleWeather & B_WEATHER_SUN, 0u);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_DROUGHT);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive healthy Pastel Veil passive does not leak popup overwrite or reveal itself")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_MASQUERAIN) { Ability(ABILITY_INTIMIDATE); Speed(50); }
        OPPONENT(SPECIES_CLEFAIRY) { Ability(ABILITY_CUTE_CHARM); Speed(100); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        NOT ABILITY_POPUP(opponent, ABILITY_PASTEL_VEIL);
        ABILITY_POPUP(player, ABILITY_INTIMIDATE);
        ABILITY_POPUP(player, ABILITY_DOWNLOAD);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_NONE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive nested BS_SwitchinAbilities with Mega Charizard Y Drought and Castform Forecast runs both passes cleanly")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_CHARIZARD) { Ability(ABILITY_BLAZE); Item(ITEM_CHARIZARDITE_Y); }
        OPPONENT(SPECIES_CASTFORM_NORMAL) { Ability(ABILITY_FORECAST); Item(ITEM_ORAN_BERRY); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, gimmick: GIMMICK_MEGA); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_MEGA_EVOLUTION, player);
        ABILITY_POPUP(player, ABILITY_DROUGHT);
        ABILITY_POPUP(opponent, ABILITY_FORECAST);
        ABILITY_POPUP(player, ABILITY_FRISK);
        NOT ABILITY_POPUP(player, ABILITY_DROUGHT);
    } THEN {
        EXPECT_EQ(player->species, SPECIES_CHARIZARD_MEGA_Y);
        EXPECT_EQ(opponent->species, SPECIES_CASTFORM_SUNNY);
        EXPECT_NE(gBattleWeather & B_WEATHER_SUN, 0u);
        EXPECT_EQ(CustomPassive_IsSwitchInPassPending(BattlerIdFromMon(player)), FALSE);
        EXPECT_EQ(CustomPassive_IsSwitchInPassPending(BattlerIdFromMon(opponent)), FALSE);
        EXPECT_EQ(CustomPassive_IsWeatherPassPending(BattlerIdFromMon(opponent)), FALSE);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Neutralizing Gas exit reactivates passive Immunity on cantBeSuppressed RKS System Silvally")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_SILVALLY_NORMAL) { Ability(ABILITY_RKS_SYSTEM); Status1(STATUS1_POISON); }
    } WHEN {
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_NEUTRALIZING_GAS);
        SWITCH_OUT_MESSAGE("Weezing");
        ABILITY_POPUP(opponent, ABILITY_IMMUNITY);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->status1, STATUS1_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_IMMUNITY);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Neutralizing Gas exit on non-reactivatable Cloud Nine Magmar fires passive Drought without re-firing Cloud Nine")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_GOLDUCK) { Ability(ABILITY_CLOUD_NINE); }
        PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_MAGMAR) { Ability(ABILITY_FLAME_BODY); }
    } WHEN {
        TURN { MOVE(player, MOVE_SKILL_SWAP); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_RAIN_DANCE); }
        TURN { SWITCH(player, 2); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CLOUD_NINE);
        ABILITY_POPUP(opponent, ABILITY_DROUGHT);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SKILL_SWAP, player);
        ABILITY_POPUP(player, ABILITY_NEUTRALIZING_GAS);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_RAIN_DANCE, opponent);
        SWITCH_OUT_MESSAGE("Weezing");
        ABILITY_POPUP(opponent, ABILITY_DROUGHT);
        NOT ABILITY_POPUP(opponent, ABILITY_CLOUD_NINE);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->ability, ABILITY_CLOUD_NINE);
        EXPECT_NE(gBattleWeather & B_WEATHER_SUN, 0u);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_DROUGHT);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Oblivious cures both Infatuation and Taunt without leaking normal ability")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Gender(MON_FEMALE); Speed(100); }
        OPPONENT(SPECIES_SWAMPERT) { Ability(ABILITY_TORRENT); Gender(MON_MALE); Item(ITEM_SWAMPERTITE); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_ATTRACT); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_TAUNT); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_TACKLE, gimmick: GIMMICK_MEGA); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_ATTRACT, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TAUNT, player);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_MEGA_EVOLUTION, opponent);
        ABILITY_POPUP(opponent, ABILITY_OBLIVIOUS);
        ABILITY_POPUP(opponent, ABILITY_OBLIVIOUS);
        NOT ABILITY_POPUP(opponent, ABILITY_SWIFT_SWIM);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->species, SPECIES_SWAMPERT_MEGA);
        EXPECT_EQ((u32)opponent->volatiles.infatuation, 0u);
        EXPECT_EQ((u32)opponent->volatiles.tauntTimer, 0u);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_OBLIVIOUS);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Cmd_recordability ignores stale gLastUsedAbility and records normal ability without false passive reveal")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_RAICHU) { Ability(ABILITY_STATIC); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
    } THEN {
        static const u8 sRecordTargetScript[] = { B_SCR_OP_RECORDABILITY, BS_TARGET };
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        const u8 *savedInstr = gBattlescriptCurrInstr;
        enum BattlerId savedTarget = gBattlerTarget;

        // Stale gLastUsedAbility matching opponent's unrevealed passive must NOT falsely reveal passive or drop normal ability.
        gBattlerTarget = oppId;
        gLastUsedAbility = ABILITY_LEVITATE;
        gBattleScripting.abilityPopupOverwrite = ABILITY_NONE;
        gBattlescriptCurrInstr = sRecordTargetScript;
        RunBattleScriptCommands();
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_STATIC);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_STATIC);
#endif
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_NONE);

        // Explicit passive abilityPopupOverwrite records passive reveal without clobbering recorded normal ability.
        gBattleScripting.abilityPopupOverwrite = ABILITY_LEVITATE;
        gBattlescriptCurrInstr = sRecordTargetScript;
        RunBattleScriptCommands();
        gBattleScripting.abilityPopupOverwrite = ABILITY_NONE;
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_LEVITATE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_STATIC);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_STATIC);
#endif

        gBattlerTarget = savedTarget;
        gBattlescriptCurrInstr = savedInstr;
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Worry Seed, Simple Beam, and Entrainment on Neutralizing Gas holder trigger passive Download once")
{
    enum Move move;
    enum Ability expectedAbility;

    PARAMETRIZE { move = MOVE_WORRY_SEED; expectedAbility = ABILITY_INSOMNIA; }
    PARAMETRIZE { move = MOVE_SIMPLE_BEAM; expectedAbility = ABILITY_SIMPLE; }
    PARAMETRIZE { move = MOVE_ENTRAINMENT; expectedAbility = ABILITY_TELEPATHY; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Defense(100); SpDefense(200); }
        OPPONENT(SPECIES_MASQUERAIN) { Ability(ABILITY_NEUTRALIZING_GAS); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_NEUTRALIZING_GAS);
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        ABILITY_POPUP(opponent, ABILITY_DOWNLOAD);
        NOT ABILITY_POPUP(opponent, ABILITY_DOWNLOAD);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->ability, expectedAbility);
        EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 1);
        EXPECT_EQ(opponent->statStages[STAT_SPATK], DEFAULT_STAT_STAGE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_DOWNLOAD);
        EXPECT_EQ(CustomPassive_ConsumeNormalOnlySwitchIn(oppId), FALSE);
        CustomPassive_SetEnabled(FALSE);
    }
}
