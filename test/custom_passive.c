#include <stddef.h>
#include <string.h>
#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "battle_ai_record.h"
#include "battle_ai_util.h"
#include "battle_gimmick.h"
#include "battle_main.h"
#include "battle_script_commands.h"
#include "battle_scripts.h"
#include "battle_stat_change.h"
#include "battle_util.h"
#include "config_changes.h"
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
    EXPECT_EQ(CUSTOM_SAVE_VERSION, 9u);
    EXPECT_EQ(sizeof(struct SaveBlock3), 1548u);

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
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_MAGCARGO), ABILITY_STEAM_ENGINE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_PIKACHU), ABILITY_ELECTRIC_SURGE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_PIKACHU_STARTER), ABILITY_WONDER_SKIN);
#if CUSTOM_ABILITIES
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_PIKACHU_ORIGINAL), ABILITY_CUSTOM_LAST_SPARK);
#endif
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_RAICHU), ABILITY_MOTOR_DRIVE);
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
        EXPECT_LT((u32)passive, (u32)ABILITIES_COUNT);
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

    // Default OFF: fast-path, getter, mode mask bit 5, and effective lookup are all OFF/NONE
    // while Champions Mode (bit 6) stays default ON.
    EXPECT_EQ(CustomPassive_IsEnabled(), FALSE);
    EXPECT_EQ(CUSTOM_PASSIVE_IS_MAYBE_ON(), FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_RAICHU, ABILITY_STATIC), ABILITY_NONE);

    // Enabling sets only bit 29 (CUSTOM_BALANCE_MODE_MASK_PASSIVE) without mutating bits 24..28 or 31.
    CustomPassive_SetEnabled(TRUE);
    EXPECT_EQ(CustomPassive_IsEnabled(), TRUE);
    EXPECT_NE(CUSTOM_PASSIVE_IS_MAYBE_ON(), 0);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON), TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_PASSIVE | CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);

    // Effective species lookup returns passive when distinct and suppresses duplicates.
    EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_RAICHU, ABILITY_STATIC), ABILITY_MOTOR_DRIVE);
    EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_RAICHU, ABILITY_MOTOR_DRIVE), ABILITY_NONE);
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
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);

    gSaveBlock3Ptr->custom = savedCustom;
}

/* Engine mechanics tests below exercise active 2-ability behavior directly; unlock tests follow after #undef. */
static void PassiveTest_SetEnabledAndAllUnlocked(bool32 enabled)
{
    CustomPassive_SetEnabled(enabled);
    CustomPassive_SetAllUnlockedMode(enabled);
}
#define CustomPassive_SetEnabled(on) PassiveTest_SetEnabledAndAllUnlocked(on)

TEST("CustomPassive battle suppression, Mold Breaker, Ability Shield, and duplicate rules")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    // Seed Player Raichu (Static + passive Motor Drive) vs Opponent Weezing (Neutralizing Gas + passive Magic Guard).
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_RAICHU, 0x1111u, ITEM_NONE, ABILITY_STATIC);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_WEEZING, 0x2222u, ITEM_NONE, ABILITY_NEUTRALIZING_GAS);

    // Toggle OFF suppresses battle queries completely.
    CustomPassive_SetEnabled(FALSE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_MOTOR_DRIVE), FALSE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_STATIC), TRUE);

    // Toggle ON + sync activates Raichu's passive Motor Drive alongside Static.
    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_MOTOR_DRIVE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_STATIC), TRUE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_MOTOR_DRIVE), TRUE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_NONE), FALSE);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(MAX_BATTLERS_COUNT), ABILITY_NONE);

    // Off-field / attackerInParty guards return ABILITY_NONE.
    gBattleStruct->battlerState[B_BATTLER_0].notOnField = TRUE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    gBattleStruct->battlerState[B_BATTLER_0].notOnField = FALSE;
    gSpecialStatuses[B_BATTLER_0].attackerInParty = TRUE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    gSpecialStatuses[B_BATTLER_0].attackerInParty = FALSE;

    // Runtime duplicate (e.g. Skill Swap grants Motor Drive) suppresses the passive slot while HasBattlerAbility stays TRUE.
    gBattleMons[B_BATTLER_0].ability = ABILITY_MOTOR_DRIVE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_MOTOR_DRIVE), TRUE);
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
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_MOTOR_DRIVE);
    EXPECT_EQ(CustomPassive_GetBattlerPassiveInternal(B_BATTLER_0, FALSE, TRUE), ABILITY_NONE);
    gBattleMons[B_BATTLER_0].item = ITEM_NONE;
    gBattleMons[B_BATTLER_1].volatiles.neutralizingGas = FALSE;

    // Mold Breaker breaks breakable passive (Motor Drive), while ignoreMoldBreaker and Ability Shield preserve it.
    gBattlerAttacker = B_BATTLER_1;
    gBattleStruct->moldBreakerActive = TRUE;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_HasBattlerAbility(B_BATTLER_0, ABILITY_MOTOR_DRIVE), FALSE);
    EXPECT_EQ(CustomPassive_GetBattlerPassiveInternal(B_BATTLER_0, TRUE, FALSE), ABILITY_MOTOR_DRIVE);
    EXPECT_EQ(CustomPassive_HasBattlerAbilityIgnoreMoldBreaker(B_BATTLER_0, ABILITY_MOTOR_DRIVE), TRUE);
    gBattleMons[B_BATTLER_0].item = ITEM_ABILITY_SHIELD;
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_MOTOR_DRIVE);
    gBattleMons[B_BATTLER_0].item = ITEM_NONE;
    gBattleStruct->moldBreakerActive = FALSE;

    // Verify NULL gBattleStruct safety for unit callers without full battle allocation.
    {
        struct BattleStruct *tmp = gBattleStruct;
        gBattleStruct = NULL;
        EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_MOTOR_DRIVE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_0), ABILITY_MOTOR_DRIVE);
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
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_0), ABILITY_MOTOR_DRIVE);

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
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_1), ABILITY_MOTOR_DRIVE);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    CustomPassive_MarkBattlerRevealed(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_MOTOR_DRIVE);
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
#if CUSTOM_BALANCE
    CustomBalance_SetChampionsModeEnabled(FALSE);
#endif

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
        EXPECT_EQ(pkt3.passiveAbility, ABILITY_MOTOR_DRIVE);
    }
#endif

    // 2. HPTI (Summary Screen): OFF -> 0, ON -> Raichu passive Motor Drive + bit 5; Egg -> 0.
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
        EXPECT_EQ(pktI.passiveAbility, ABILITY_MOTOR_DRIVE);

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
        EXPECT_EQ(pkt5.battlerPassiveAbilities[0], ABILITY_MOTOR_DRIVE);
        EXPECT_EQ(pkt5.battlerPassiveAbilities[2], ABILITY_NONE); /* unrevealed opponent */
    }
#endif
#if CUSTOM_BATTLE_HD_UI
    {
        struct CustomMgbaBattleUiPacket pkt8;
        CustomBattleUi_BuildPacket(&pkt8, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
        EXPECT_EQ(pkt8.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_PASSIVE);
        EXPECT_EQ(pkt8.actingPassiveAbility, ABILITY_MOTOR_DRIVE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[0], ABILITY_MOTOR_DRIVE);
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
        EXPECT_EQ(pkt8.actingPassiveAbility, ABILITY_MOTOR_DRIVE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[2], ABILITY_INFILTRATOR);

        // LIVE phase clears actingPassiveAbility while keeping public battler passives.
        CustomBattleUi_BuildPacket(&pkt8, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE);
        EXPECT_EQ(pkt8.actingPassiveAbility, ABILITY_NONE);
        EXPECT_EQ(pkt8.battlerPassiveAbilities[0], ABILITY_MOTOR_DRIVE);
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
        EXPECT_EQ(pkt9.partyPassiveAbilities[0], ABILITY_MOTOR_DRIVE);
        EXPECT_EQ(pkt9.partyPassiveAbilities[1], ABILITY_WIND_RIDER);
        EXPECT_EQ(pkt9.focus.passiveAbility, ABILITY_MOTOR_DRIVE);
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
            EXPECT_EQ(pkt9.partyPassiveAbilities[1], ABILITY_MOTOR_DRIVE); /* benched slot 1 keeps species passive */

            // Fainted lead (hp == 0 / absent / cleared active passive) falls back to species passive.
            gBattleMons[B_BATTLER_0].volatiles.gastroAcid = FALSE;
            gBattleMons[B_BATTLER_0].hp = 0;
            gAbsentBattlerFlags |= (1u << B_BATTLER_0);
            CustomPassive_ClearBattler(B_BATTLER_0);

            CustomPartyUi_BuildPacket(&pkt9, &snap);
            EXPECT_EQ(pkt9.partyPassiveAbilities[0], ABILITY_WIND_RIDER);
            EXPECT_EQ(pkt9.focus.passiveAbility, ABILITY_WIND_RIDER);
            EXPECT_EQ(pkt9.partyPassiveAbilities[1], ABILITY_MOTOR_DRIVE);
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
            EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_MOTOR_DRIVE);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_INFILTRATOR);
            EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(playerId), ABILITY_MOTOR_DRIVE);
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
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_MOTOR_DRIVE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(playerId), ABILITY_MOTOR_DRIVE);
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
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_STAMINA);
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
        EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_MOTOR_DRIVE);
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
            EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_MOTOR_DRIVE);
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

    // 2-ability inline helpers and AI-calc short-circuit (Jirachi: Serene Grace + curated passive Levitate).
    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_JIRACHI, 0x5101u, ITEM_NONE, ABILITY_SERENE_GRACE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    EXPECT_EQ(CustomPassive_HasAbility(B_BATTLER_0, ABILITY_SERENE_GRACE, ABILITY_SERENE_GRACE), TRUE);
    EXPECT_EQ(CustomPassive_HasAbility(B_BATTLER_0, ABILITY_SERENE_GRACE, ABILITY_LEVITATE), TRUE);
    EXPECT_EQ(CustomPassive_HasAbility(B_BATTLER_0, ABILITY_SERENE_GRACE, ABILITY_NONE), FALSE);
    EXPECT_EQ(CustomPassive_GetSecondAbility(B_BATTLER_0, ABILITY_SERENE_GRACE), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_GetSecondAbility(B_BATTLER_0, ABILITY_LEVITATE), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetSecondAbilityForCalc(B_BATTLER_0, ABILITY_SERENE_GRACE, FALSE), ABILITY_LEVITATE);
    EXPECT_EQ(CustomPassive_GetSecondAbilityForCalc(B_BATTLER_0, ABILITY_SERENE_GRACE, TRUE), ABILITY_NONE);

    // Mold Breaker breaks HasAbility while HasAbilityIgnoreMoldBreaker retains passive.
    gBattlerAttacker = B_BATTLER_1;
    gBattleStruct->moldBreakerActive = TRUE;
    EXPECT_EQ(CustomPassive_HasAbility(B_BATTLER_0, ABILITY_SERENE_GRACE, ABILITY_LEVITATE), FALSE);
    EXPECT_EQ(CustomPassive_HasAbilityIgnoreMoldBreaker(B_BATTLER_0, ABILITY_SERENE_GRACE, ABILITY_LEVITATE), TRUE);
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
    EXPECT_EQ(IsBattlerGrounded(B_BATTLER_0, ABILITY_SERENE_GRACE, HOLD_EFFECT_NONE), FALSE);
    EXPECT_EQ(IsBattlerGroundedInternal(B_BATTLER_0, ABILITY_SERENE_GRACE, HOLD_EFFECT_NONE, FALSE), TRUE);
    EXPECT_EQ(IsBattlerTerrainAffected(B_BATTLER_0, ABILITY_SERENE_GRACE, HOLD_EFFECT_NONE, B_TERRAIN_MISTY, B_TERRAIN_MISTY), FALSE);
    EXPECT_EQ(IsBattlerTerrainAffectedInternal(B_BATTLER_0, ABILITY_SERENE_GRACE, HOLD_EFFECT_NONE, B_TERRAIN_MISTY, B_TERRAIN_MISTY, FALSE), TRUE);
    EXPECT_EQ(IsAnyTerrainAffected(B_BATTLER_0, ABILITY_SERENE_GRACE, HOLD_EFFECT_NONE, B_TERRAIN_MISTY), FALSE);
    EXPECT_EQ(IsAnyTerrainAffectedInternal(B_BATTLER_0, ABILITY_SERENE_GRACE, HOLD_EFFECT_NONE, B_TERRAIN_MISTY, FALSE), TRUE);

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

    // Mega Evolution to Charizard-Mega-X changes passive to ABILITY_STAMINA and MUST strictly re-redact.
    gBattleMons[B_BATTLER_1].species = SPECIES_CHARIZARD_MEGA_X;
    gBattleMons[B_BATTLER_1].ability = ABILITY_TOUGH_CLAWS;
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_1), ABILITY_STAMINA);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_CHARIZARD_MEGA_X, ABILITY_TOUGH_CLAWS), ABILITY_NONE);

    // Observing ABILITY_STAMINA discloses the Mega form's passive across both field and party APIs.
    CustomPassive_MarkBattlerRevealed(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), TRUE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_STAMINA);
    EXPECT_EQ(CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, 0, SPECIES_CHARIZARD_MEGA_X, ABILITY_TOUGH_CLAWS), ABILITY_STAMINA);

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
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_SUNKERN, 0x5302u, ITEM_NONE, ABILITY_FLAME_BODY);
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
        EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_STAMINA);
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
        PLAYER(SPECIES_AMPHAROS) { Ability(ABILITY_INTIMIDATE); Speed(100); }
        OPPONENT(SPECIES_SUNKERN) { Ability(ABILITY_FLAME_BODY); Speed(50); }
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

    // 1. Plain attacker blocked by Jirachi's passive Levitate.
    PARAMETRIZE { atkSpecies = SPECIES_WOBBUFFET; atkAbility = ABILITY_SHADOW_TAG; defSpecies = SPECIES_JIRACHI; defAbility = ABILITY_SERENE_GRACE; defItem = ITEM_NONE; shouldHit = FALSE; }
    // 2. Normal Mold Breaker breaks Jirachi's passive Levitate.
    PARAMETRIZE { atkSpecies = SPECIES_PINSIR; atkAbility = ABILITY_MOLD_BREAKER; defSpecies = SPECIES_JIRACHI; defAbility = ABILITY_SERENE_GRACE; defItem = ITEM_NONE; shouldHit = TRUE; }
    // 3. Passive Mold Breaker (Primeape) breaks Jirachi's passive Levitate.
    PARAMETRIZE { atkSpecies = SPECIES_PRIMEAPE; atkAbility = ABILITY_VITAL_SPIRIT; defSpecies = SPECIES_JIRACHI; defAbility = ABILITY_SERENE_GRACE; defItem = ITEM_NONE; shouldHit = TRUE; }
    // 4. Ability Shield protects Jirachi's passive Levitate from Passive Mold Breaker.
    PARAMETRIZE { atkSpecies = SPECIES_PRIMEAPE; atkAbility = ABILITY_VITAL_SPIRIT; defSpecies = SPECIES_JIRACHI; defAbility = ABILITY_SERENE_GRACE; defItem = ITEM_ABILITY_SHIELD; shouldHit = FALSE; }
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
        OPPONENT(SPECIES_JIRACHI) { Ability(ABILITY_SERENE_GRACE); Item(defItem); }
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
        PLAYER(SPECIES_SUNKERN) { Ability(ABILITY_FLAME_BODY); }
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
        PLAYER(SPECIES_KOMMO_O) { Ability(ABILITY_STURDY); Speed(100); }
        OPPONENT(SPECIES_CORVIKNIGHT) { Ability(ABILITY_SHELL_ARMOR); Speed(50); }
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
        OPPONENT(SPECIES_SUNKERN) { Ability(ABILITY_FLAME_BODY); }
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
        PLAYER(SPECIES_AMPHAROS) { Ability(ABILITY_INTIMIDATE); Speed(50); }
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
        ABILITY_POPUP(player, ABILITY_UNNERVE);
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
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_IMMUNITY);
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
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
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
        OPPONENT(SPECIES_SUNKERN) { Ability(ABILITY_FLAME_BODY); }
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
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_OBLIVIOUS);
        PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); Gender(MON_FEMALE); Speed(100); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Gender(MON_FEMALE); Speed(100); }
        OPPONENT(SPECIES_SWAMPERT) { Ability(ABILITY_SWIFT_SWIM); Gender(MON_MALE); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_ATTRACT); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_TAUNT); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_TACKLE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_NEUTRALIZING_GAS);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_ATTRACT, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TAUNT, player);
        SWITCH_OUT_MESSAGE("Weezing");
        ABILITY_POPUP(opponent, ABILITY_OBLIVIOUS);
        ABILITY_POPUP(opponent, ABILITY_OBLIVIOUS);
        NOT ABILITY_POPUP(opponent, ABILITY_SWIFT_SWIM);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ((u32)opponent->volatiles.infatuation, 0u);
        EXPECT_EQ((u32)opponent->volatiles.tauntTimer, 0u);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_OBLIVIOUS);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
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
        gLastUsedAbility = ABILITY_MOTOR_DRIVE;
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
        gBattleScripting.abilityPopupOverwrite = ABILITY_MOTOR_DRIVE;
        gBattlescriptCurrInstr = sRecordTargetScript;
        RunBattleScriptCommands();
        gBattleScripting.abilityPopupOverwrite = ABILITY_NONE;
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_MOTOR_DRIVE);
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
        OPPONENT(SPECIES_AMPHAROS) { Ability(ABILITY_NEUTRALIZING_GAS); }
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

TEST("CustomPassive Task 2 AI-isolated Internal helpers ignore live passives when checkPassive is FALSE")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    struct BattleCalcValues cv = {0};
    struct DamageContext ctx = {0};
    u32 savedWeather = gBattleWeather;

    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_SWAMPERT, 0x6101u, ITEM_NONE, ABILITY_TORRENT);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_GENGAR, 0x6102u, ITEM_NONE, ABILITY_CURSED_BODY);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    // 1. Speed (passive Swift Swim on Swampert in Rain).
    gBattleWeather = B_WEATHER_RAIN;
    gBattleMons[B_BATTLER_0].speed = 100;
    EXPECT_EQ(GetBattlerTotalSpeedStatInternal(B_BATTLER_0, ABILITY_TORRENT, HOLD_EFFECT_NONE, FALSE), 100u);
    EXPECT_EQ(GetBattlerTotalSpeedStat(B_BATTLER_0, ABILITY_TORRENT, HOLD_EFFECT_NONE), 200u);

    // 2. Priority (passive Prankster / Gale Wings / Triage) & Stall.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_PRANKSTER);
    EXPECT_EQ(GetBattleMovePriorityInternal(B_BATTLER_0, ABILITY_TORRENT, MOVE_WILL_O_WISP, FALSE), 0);
    EXPECT_EQ(GetBattleMovePriority(B_BATTLER_0, ABILITY_TORRENT, MOVE_WILL_O_WISP), 1);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_TRIAGE);
    EXPECT_EQ(GetBattleMovePriorityInternal(B_BATTLER_0, ABILITY_TORRENT, MOVE_GIGA_DRAIN, FALSE), 0);
    EXPECT_EQ(GetBattleMovePriority(B_BATTLER_0, ABILITY_TORRENT, MOVE_GIGA_DRAIN), 3);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_STALL);
    cv.battlerAtk = B_BATTLER_0;
    cv.battlerDef = B_BATTLER_1;
    cv.abilities[B_BATTLER_0] = ABILITY_TORRENT;
    cv.abilities[B_BATTLER_1] = ABILITY_CURSED_BODY;
    EXPECT_EQ(GetWhichBattlerFasterArgsInternal(&cv, TRUE, 200, 100, 0, 0, FALSE), 1);
    EXPECT_EQ(GetWhichBattlerFasterArgs(&cv, TRUE, 200, 100, 0, 0), -1);

    // 3. Dynamic move type (passive Pixilate / Liquid Voice).
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_PIXILATE);
    EXPECT_EQ(GetDynamicMoveTypeInternal(&gParties[B_TRAINER_PLAYER][0], MOVE_TACKLE, B_BATTLER_0, ABILITY_TORRENT, HOLD_EFFECT_NONE, MON_IN_BATTLE, FALSE), TYPE_NONE);
    EXPECT_EQ(GetDynamicMoveType(&gParties[B_TRAINER_PLAYER][0], MOVE_TACKLE, B_BATTLER_0, ABILITY_TORRENT, HOLD_EFFECT_NONE, MON_IN_BATTLE), TYPE_FAIRY);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_LIQUID_VOICE);
    EXPECT_EQ(GetDynamicMoveTypeInternal(&gParties[B_TRAINER_PLAYER][0], MOVE_HYPER_VOICE, B_BATTLER_0, ABILITY_TORRENT, HOLD_EFFECT_NONE, MON_IN_BATTLE, FALSE), TYPE_NONE);
    EXPECT_EQ(GetDynamicMoveType(&gParties[B_TRAINER_PLAYER][0], MOVE_HYPER_VOICE, B_BATTLER_0, ABILITY_TORRENT, HOLD_EFFECT_NONE, MON_IN_BATTLE), TYPE_WATER);

    // 4. Accuracy (Compound Eyes), No Guard (AI_CHECK vs RUN_SCRIPT), Semi-Invulnerability, Weight, Contact, Substitute, Powder.
    gBattleWeather = B_WEATHER_NONE;
    cv.move = MOVE_DYNAMIC_PUNCH;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_COMPOUND_EYES);
    EXPECT_EQ(GetTotalAccuracyInternal(&cv, B_WEATHER_NONE, FALSE), 50u);
    EXPECT_EQ(GetTotalAccuracy(&cv, B_WEATHER_NONE), 65u);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_NO_GUARD);
    EXPECT_EQ(CanMoveSkipAccuracyCalc(&cv, B_WEATHER_NONE, AI_CHECK), FALSE);
    EXPECT_EQ(CanMoveSkipAccuracyCalc(&cv, B_WEATHER_NONE, RUN_SCRIPT), TRUE);
    EXPECT_EQ(CanBreakThroughSemiInvulnerablityInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_TORRENT, ABILITY_CURSED_BODY, MOVE_TACKLE, STATE_ON_AIR, FALSE), FALSE);
    EXPECT_EQ(BreaksThroughSemiInvulnerableState(B_BATTLER_0, B_BATTLER_1, ABILITY_TORRENT, ABILITY_CURSED_BODY, MOVE_TACKLE, STATE_ON_AIR), TRUE);

    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_HEAVY_METAL);
    EXPECT_EQ(GetBattlerWeightInternal(B_BATTLER_0, ABILITY_TORRENT, HOLD_EFFECT_NONE, FALSE), GetSpeciesWeight(SPECIES_SWAMPERT));
    EXPECT_EQ(GetBattlerWeight(B_BATTLER_0, ABILITY_TORRENT, HOLD_EFFECT_NONE), GetSpeciesWeight(SPECIES_SWAMPERT) * 2u);

    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_LONG_REACH);
    EXPECT_EQ(IsMoveMakingContactInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_TORRENT, HOLD_EFFECT_NONE, MOVE_TACKLE, FALSE), TRUE);
    EXPECT_EQ(IsMoveMakingContact(B_BATTLER_0, B_BATTLER_1, ABILITY_TORRENT, HOLD_EFFECT_NONE, MOVE_TACKLE), FALSE);

    gBattleMons[B_BATTLER_1].volatiles.substitute = TRUE;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_INFILTRATOR);
    EXPECT_EQ(IsSubstituteProtectedInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_TORRENT, MOVE_TACKLE, FALSE), TRUE);
    EXPECT_EQ(IsSubstituteProtected(B_BATTLER_0, B_BATTLER_1, ABILITY_TORRENT, MOVE_TACKLE), FALSE);
    gBattleMons[B_BATTLER_1].volatiles.substitute = FALSE;

    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_OVERCOAT);
    EXPECT_EQ(IsAffectedByPowderMoveInternal(B_BATTLER_1, ABILITY_CURSED_BODY, HOLD_EFFECT_NONE, FALSE), TRUE);
    EXPECT_EQ(IsAffectedByPowderMove(B_BATTLER_1, ABILITY_CURSED_BODY, HOLD_EFFECT_NONE), FALSE);

    // 5. DamageContext aiCalc == TRUE skips passive Scrappy, Water Absorb, and Battle Armor.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_SCRAPPY);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_WATER_ABSORB);
    ctx.battlerAtk = B_BATTLER_0;
    ctx.battlerDef = B_BATTLER_1;
    ctx.abilities[B_BATTLER_0] = ABILITY_TORRENT;
    ctx.abilities[B_BATTLER_1] = ABILITY_CURSED_BODY;
    ctx.move = ctx.chosenMove = ctx.baseMove = MOVE_TACKLE;
    ctx.moveType = TYPE_NORMAL;
    ctx.aiCalc = TRUE;
    EXPECT_EQ(CalcTypeEffectivenessMultiplier(&ctx), UQ_4_12(0.0));
    ctx.aiCalc = FALSE;
    EXPECT_EQ(CalcTypeEffectivenessMultiplier(&ctx), UQ_4_12(1.0));

    ctx.move = ctx.chosenMove = ctx.baseMove = MOVE_WATER_GUN;
    ctx.moveType = TYPE_WATER;
    ctx.aiCalc = TRUE;
    EXPECT_EQ(CanAbilityAbsorbMove(&ctx), FALSE);
    ctx.aiCalc = FALSE;
    EXPECT_EQ(CanAbilityAbsorbMove(&ctx), TRUE);

    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_BATTLE_ARMOR);
    ctx.move = ctx.chosenMove = ctx.baseMove = MOVE_FROST_BREATH;
    ctx.moveType = TYPE_ICE;
    ctx.aiCalc = TRUE;
    EXPECT_EQ(CalcCritChanceStage(&ctx), CRITICAL_HIT_ALWAYS);
    ctx.aiCalc = FALSE;
    EXPECT_EQ(CalcCritChanceStage(&ctx), CRITICAL_HIT_BLOCKED);

    gBattleWeather = savedWeather;
    EndPassiveBattleFixture(fx);
    Free(fx);
}

SINGLE_BATTLE_TEST("CustomPassive stacked Huge Power + Hustle multiplies damage cleanly beyond single ability", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        if (passiveOn)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_HUSTLE);
        PLAYER(SPECIES_AZUMARILL) { Ability(ABILITY_HUGE_POWER); Attack(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Defense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.5), results[1].damage);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive stacked Iron Fist + Technician multiplies Mach Punch cleanly", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(passiveOn);
        PLAYER(SPECIES_HITMONLEE) { Ability(ABILITY_IRON_FIST); Attack(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Defense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_MACH_PUNCH); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_MACH_PUNCH, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.5), results[1].damage);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive defensive passive Multiscale halves full-HP damage and auto-reveals cleanly", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(passiveOn);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(100); }
        OPPONENT(SPECIES_REGIGIGAS) { Ability(ABILITY_KEEN_EYE); Defense(100); HP(400); MaxHP(400); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        if (passiveOn)
        {
            enum BattlerId oppId = BattlerIdFromMon(opponent);
            EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
            EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_MULTISCALE);
            EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
            EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        }
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(0.5), results[1].damage);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive defensive passive Filter and Fur Coat reduce incoming damage", s16 damage)
{
    enum Species defSpecies;
    enum Ability defAbility;
    enum Move move;
    bool32 passiveOn;

    PARAMETRIZE { defSpecies = SPECIES_BLASTOISE; defAbility = ABILITY_TORRENT; move = MOVE_THUNDERBOLT; passiveOn = FALSE; }
    PARAMETRIZE { defSpecies = SPECIES_BLASTOISE; defAbility = ABILITY_TORRENT; move = MOVE_THUNDERBOLT; passiveOn = TRUE; }
    PARAMETRIZE { defSpecies = SPECIES_HAPPINY; defAbility = ABILITY_NATURAL_CURE; move = MOVE_TACKLE; passiveOn = FALSE; }
    PARAMETRIZE { defSpecies = SPECIES_HAPPINY; defAbility = ABILITY_NATURAL_CURE; move = MOVE_TACKLE; passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        if (passiveOn && defSpecies == SPECIES_HAPPINY)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_FUR_COAT);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(100); SpAttack(100); }
        OPPONENT(defSpecies) { Ability(defAbility); Defense(100); SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(0.75), results[1].damage);
        EXPECT_MUL_EQ(results[2].damage, Q_4_12(0.5), results[3].damage);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive offensive passive Tinted Lens and Adaptability boost damage", s16 damage)
{
    enum Species atkSpecies;
    enum Ability atkAbility;
    enum Species defSpecies;
    enum Move move;
    bool32 passiveOn;

    PARAMETRIZE { atkSpecies = SPECIES_FLYGON; atkAbility = ABILITY_LEVITATE; defSpecies = SPECIES_MAGNEMITE; move = MOVE_DRAGON_CLAW; passiveOn = FALSE; }
    PARAMETRIZE { atkSpecies = SPECIES_FLYGON; atkAbility = ABILITY_LEVITATE; defSpecies = SPECIES_MAGNEMITE; move = MOVE_DRAGON_CLAW; passiveOn = TRUE; }
    PARAMETRIZE { atkSpecies = SPECIES_BEEDRILL; atkAbility = ABILITY_SWARM; defSpecies = SPECIES_WOBBUFFET; move = MOVE_POISON_JAB; passiveOn = FALSE; }
    PARAMETRIZE { atkSpecies = SPECIES_BEEDRILL; atkAbility = ABILITY_SWARM; defSpecies = SPECIES_WOBBUFFET; move = MOVE_POISON_JAB; passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(passiveOn);
        PLAYER(atkSpecies) { Ability(atkAbility); Attack(100); }
        OPPONENT(defSpecies) { Ability(ABILITY_STURDY); Defense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
        EXPECT_MUL_EQ(results[2].damage, Q_4_12(2.0 / 1.5), results[3].damage);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Water Absorb heals opponent, shows popup, and auto-reveals without ledger corruption")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WAILORD) { Ability(ABILITY_WATER_VEIL); MaxHP(400); HP(200); }
    } WHEN {
        TURN { MOVE(player, MOVE_WATER_GUN); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_WATER_ABSORB);
        HP_BAR(opponent, damage: -100);
        NOT ABILITY_POPUP(opponent, ABILITY_WATER_VEIL);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->hp, 300u);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_WATER_ABSORB);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Flash Fire absorbs Fire move with popup and boosts subsequent Fire attack", s16 damage)
{
    bool32 absorbed;

    PARAMETRIZE { absorbed = FALSE; }
    PARAMETRIZE { absorbed = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_FLASH_FIRE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); SpDefense(100); HP(500); MaxHP(500); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); SpAttack(100); Speed(50); }
    } WHEN {
        if (absorbed)
            TURN { MOVE(player, MOVE_EMBER); MOVE(opponent, MOVE_EMBER); }
        else
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_EMBER); }
    } SCENE {
        if (absorbed)
        {
            ABILITY_POPUP(opponent, ABILITY_FLASH_FIRE);
            NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
        }
        ANIMATION(ANIM_TYPE_MOVE, MOVE_EMBER, opponent);
        HP_BAR(player, captureDamage: &results[i].damage);
    } THEN {
        if (absorbed)
        {
            enum BattlerId oppId = BattlerIdFromMon(opponent);
            EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
            EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
            EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_FLASH_FIRE);
            EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        }
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.5), results[1].damage);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Soundproof, Bulletproof, Good as Gold, Overcoat, Dazzling, and Wonder Guard block moves with passive popups")
{
    enum Species defSpecies;
    enum Ability defAbility;
    enum Ability passiveOverride;
    enum Ability expectedPassive;
    enum Move move;

    PARAMETRIZE { defSpecies = SPECIES_STARMIE; defAbility = ABILITY_NATURAL_CURE; passiveOverride = ABILITY_SOUNDPROOF; expectedPassive = ABILITY_SOUNDPROOF; move = MOVE_HYPER_VOICE; }
    PARAMETRIZE { defSpecies = SPECIES_GRAVELER; defAbility = ABILITY_ROCK_HEAD; passiveOverride = ABILITY_NONE; expectedPassive = ABILITY_BULLETPROOF; move = MOVE_SHADOW_BALL; }
    PARAMETRIZE { defSpecies = SPECIES_WOBBUFFET; defAbility = ABILITY_SHADOW_TAG; passiveOverride = ABILITY_GOOD_AS_GOLD; expectedPassive = ABILITY_GOOD_AS_GOLD; move = MOVE_WILL_O_WISP; }
    PARAMETRIZE { defSpecies = SPECIES_CHANSEY; defAbility = ABILITY_NATURAL_CURE; passiveOverride = ABILITY_NONE; expectedPassive = ABILITY_OVERCOAT; move = MOVE_SPORE; }
    PARAMETRIZE { defSpecies = SPECIES_GARDEVOIR; defAbility = ABILITY_SYNCHRONIZE; passiveOverride = ABILITY_NONE; expectedPassive = ABILITY_DAZZLING; move = MOVE_QUICK_ATTACK; }
    PARAMETRIZE { defSpecies = SPECIES_WOBBUFFET; defAbility = ABILITY_SHADOW_TAG; passiveOverride = ABILITY_WONDER_GUARD; expectedPassive = ABILITY_WONDER_GUARD; move = MOVE_TACKLE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        if (passiveOverride != ABILITY_NONE)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveOverride);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(defSpecies) { Ability(defAbility); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, expectedPassive);
        NONE_OF {
            ANIMATION(ANIM_TYPE_MOVE, move, player);
            HP_BAR(opponent);
        }
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->hp, opponent->maxHP);
        EXPECT_EQ(opponent->status1, STATUS1_NONE);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), expectedPassive);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Grass-type with passive Overcoat blocking Spore does not leak abilityPopupOverwrite")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_OVERCOAT);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_ODDISH) { Ability(ABILITY_CHLOROPHYLL); }
    } WHEN {
        TURN { MOVE(player, MOVE_SPORE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        NONE_OF {
            ABILITY_POPUP(opponent, ABILITY_OVERCOAT);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SPORE, player);
        }
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Swift Swim and Sand Rush double speed in weather")
{
    enum Species atkSpecies;
    enum Ability atkAbility;
    enum Ability passiveOverride;
    enum Move weatherMove;

    PARAMETRIZE { atkSpecies = SPECIES_SWAMPERT; atkAbility = ABILITY_TORRENT; passiveOverride = ABILITY_NONE; weatherMove = MOVE_RAIN_DANCE; }
    PARAMETRIZE { atkSpecies = SPECIES_RHYPERIOR; atkAbility = ABILITY_SOLID_ROCK; passiveOverride = ABILITY_SAND_RUSH; weatherMove = MOVE_SANDSTORM; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        if (passiveOverride != ABILITY_NONE)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, passiveOverride);
        PLAYER(atkSpecies) { Ability(atkAbility); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(150); }
    } WHEN {
        TURN { MOVE(player, weatherMove); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, weatherMove, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Prankster, Gale Wings, and Triage elevate move priority")
{
    enum Species atkSpecies;
    enum Ability atkAbility;
    enum Ability passiveOverride;
    enum Move move;

    PARAMETRIZE { atkSpecies = SPECIES_ARIADOS; atkAbility = ABILITY_SWARM; passiveOverride = ABILITY_NONE; move = MOVE_WILL_O_WISP; }
    PARAMETRIZE { atkSpecies = SPECIES_WOBBUFFET; atkAbility = ABILITY_SHADOW_TAG; passiveOverride = ABILITY_GALE_WINGS; move = MOVE_WING_ATTACK; }
    PARAMETRIZE { atkSpecies = SPECIES_BAYLEEF; atkAbility = ABILITY_OVERGROW; passiveOverride = ABILITY_NONE; move = MOVE_GIGA_DRAIN; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        if (passiveOverride != ABILITY_NONE)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, passiveOverride);
        PLAYER(atkSpecies) { Ability(atkAbility); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(200); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Pixilate and Aerilate convert Normal moves with -ate boost", s16 damage)
{
    enum Species atkSpecies;
    enum Ability atkAbility;
    enum Species defSpecies;
    enum Move move;
    bool32 passiveOn;

    PARAMETRIZE { atkSpecies = SPECIES_MIME_JR; atkAbility = ABILITY_FILTER; defSpecies = SPECIES_DRATINI; move = MOVE_TACKLE; passiveOn = FALSE; }
    PARAMETRIZE { atkSpecies = SPECIES_MIME_JR; atkAbility = ABILITY_FILTER; defSpecies = SPECIES_DRATINI; move = MOVE_TACKLE; passiveOn = TRUE; }
    PARAMETRIZE { atkSpecies = SPECIES_FEAROW; atkAbility = ABILITY_KEEN_EYE; defSpecies = SPECIES_MACHOP; move = MOVE_QUICK_ATTACK; passiveOn = FALSE; }
    PARAMETRIZE { atkSpecies = SPECIES_FEAROW; atkAbility = ABILITY_KEEN_EYE; defSpecies = SPECIES_MACHOP; move = MOVE_QUICK_ATTACK; passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(passiveOn);
        PLAYER(atkSpecies) { Ability(atkAbility); Attack(100); }
        OPPONENT(defSpecies) { Ability(ABILITY_SHED_SKIN); Defense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
        if (passiveOn)
            MESSAGE("It's super effective!");
    } FINALLY {
        // Mime Jr. (Psychic/Fairy): Normal -> Fairy gives 1.5x STAB * 2.0x SE * 1.2x Pixilate = 3.6x vs neutral non-STAB.
        EXPECT_GT(results[1].damage, results[0].damage * 3);
        // Fearow (Normal/Flying): Normal STAB -> Flying STAB gives 2.0x SE * 1.2x Aerilate = 2.4x.
        EXPECT_MUL_EQ(results[2].damage, Q_4_12(2.4), results[3].damage);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Sturdy blocks OHKO moves and survives full-HP lethal hits at 1 HP with Sturdy popup")
{
    enum Move move;

    PARAMETRIZE { move = MOVE_FISSURE; }
    PARAMETRIZE { move = MOVE_SEISMIC_TOSS; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_STURDY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Level(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Level(100); MaxHP(50); HP(50); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (move == MOVE_FISSURE)
        {
            ABILITY_POPUP(opponent, ABILITY_STURDY);
            NONE_OF {
                HP_BAR(opponent);
                ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
            }
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SEISMIC_TOSS, player);
            HP_BAR(opponent, hp: 1);
            ABILITY_POPUP(opponent, ABILITY_STURDY);
            MESSAGE("The opposing Wobbuffet endured the hit!");
            NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
        }
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->hp, move == MOVE_FISSURE ? 50u : 1u);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_STURDY);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Scrappy hits Ghost types with Normal and Fighting moves")
{
    enum Move move;

    PARAMETRIZE { move = MOVE_TACKLE; }
    PARAMETRIZE { move = MOVE_BRICK_BREAK; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_SCRAPPY);
        PLAYER(SPECIES_SNORLAX) { Ability(ABILITY_IMMUNITY); }
        OPPONENT(SPECIES_GENGAR) { Ability(ABILITY_CURSED_BODY); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent);
    } THEN {
        EXPECT_LT(opponent->hp, opponent->maxHP);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive No Guard guarantees hits on low-accuracy moves and semi-invulnerable targets")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_GEODUDE) { Ability(ABILITY_ROCK_HEAD); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_FLY); MOVE(player, MOVE_DYNAMIC_PUNCH, hit: FALSE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_FLY, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_DYNAMIC_PUNCH, player);
        HP_BAR(opponent);
    } THEN {
        EXPECT_LT(opponent->hp, opponent->maxHP);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Infiltrator bypasses Reflect", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(passiveOn);
        PLAYER(SPECIES_TYPHLOSION) { Ability(ABILITY_FLASH_FIRE); Attack(100); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Defense(100); HP(500); MaxHP(500); Speed(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_REFLECT); MOVE(player, MOVE_TACKLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_REFLECT, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Infiltrator bypasses Substitute")
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(passiveOn);
        PLAYER(SPECIES_TYPHLOSION) { Ability(ABILITY_FLASH_FIRE); Attack(100); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Defense(100); HP(500); MaxHP(500); Speed(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SUBSTITUTE); MOVE(player, MOVE_TACKLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SUBSTITUTE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        if (passiveOn)
        {
            NOT SUB_HIT(opponent);
            HP_BAR(opponent);
        }
        else
        {
            SUB_HIT(opponent);
            NOT HP_BAR(opponent);
        }
    } THEN {
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Unaware ignores foe Defense and Attack boosts", s16 damage)
{
    bool32 passiveOn;
    bool32 testDefenderUnaware;

    PARAMETRIZE { testDefenderUnaware = FALSE; passiveOn = FALSE; }
    PARAMETRIZE { testDefenderUnaware = FALSE; passiveOn = TRUE; }
    PARAMETRIZE { testDefenderUnaware = TRUE; passiveOn = FALSE; }
    PARAMETRIZE { testDefenderUnaware = TRUE; passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        if (passiveOn)
            CustomPassive_SetBattleStartPassiveOverrideForTest(testDefenderUnaware ? B_BATTLER_1 : B_BATTLER_0, ABILITY_UNAWARE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(100); Defense(100); HP(500); MaxHP(500); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(100); Defense(100); HP(500); MaxHP(500); Speed(100); }
    } WHEN {
        if (!testDefenderUnaware)
        {
            TURN { MOVE(opponent, MOVE_IRON_DEFENSE); MOVE(player, MOVE_TACKLE); }
        }
        else
        {
            TURN { MOVE(opponent, MOVE_CELEBRATE); MOVE(player, MOVE_SWORDS_DANCE); }
            TURN { MOVE(opponent, MOVE_CELEBRATE); MOVE(player, MOVE_TACKLE); }
        }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        // Attacker Unaware ignores +2 Defense (2x damage vs boosted defender).
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(2.0), results[1].damage);
        // Defender Unaware ignores +2 Attack (0.5x damage vs boosted attacker).
        EXPECT_MUL_EQ(results[2].damage, Q_4_12(0.5), results[3].damage);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Battle Armor blocks guaranteed crits and passive Merciless crits poisoned foes")
{
    bool32 testMerciless;

    PARAMETRIZE { testMerciless = FALSE; }
    PARAMETRIZE { testMerciless = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(TRUE);
        if (!testMerciless)
        {
            PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
            OPPONENT(SPECIES_NECROZMA_DUSK_MANE) { Ability(ABILITY_PRISM_ARMOR); MaxHP(200); HP(100); }
        }
        else
        {
            PLAYER(SPECIES_OKIDOGI) { Ability(ABILITY_GUARD_DOG); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Status1(STATUS1_POISON); }
        }
    } WHEN {
        TURN { MOVE(player, testMerciless ? MOVE_TACKLE : MOVE_FROST_BREATH); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, testMerciless ? MOVE_TACKLE : MOVE_FROST_BREATH, player);
        if (testMerciless)
            MESSAGE("A critical hit!");
        else
            NOT MESSAGE("A critical hit!");
    } THEN {
        if (!testMerciless)
        {
            enum BattlerId oppId = BattlerIdFromMon(opponent);
            EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
            EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_BATTLE_ARMOR);
            EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        }
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Unseen Fist bypasses Protect on contact moves")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_UNSEEN_FIST);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_PROTECT); MOVE(player, MOVE_TACKLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_PROTECT, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent);
    } THEN {
        EXPECT_LT(opponent->hp, opponent->maxHP);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive passive Tera Shell distorts type matchups with Tera Shell popup without ledger corruption")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TERA_SHELL);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(100); }
        OPPONENT(SPECIES_TERAPAGOS_TERASTAL) { Ability(ABILITY_SHELL_ARMOR); Defense(100); MaxHP(300); HP(300); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_TERA_SHELL);
        NOT ABILITY_POPUP(opponent, ABILITY_SHELL_ARMOR);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent);
        MESSAGE("It's not very effective…");
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_TERA_SHELL);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Normal Levitate takes precedence over passive Wonder Guard against Earthquake")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_WONDER_GUARD);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WEEZING) { Ability(ABILITY_LEVITATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_EARTHQUAKE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_LEVITATE);
        NONE_OF {
            ABILITY_POPUP(opponent, ABILITY_WONDER_GUARD);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, player);
            HP_BAR(opponent);
        }
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->hp, opponent->maxHP);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), ABILITY_NONE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_LEVITATE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

TEST("CustomPassive Quick Feet + passive Protosynthesis Booster Energy stacks Speed and speculative Sturdy does not leak reveal")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    struct DamageContext ctx = {0};
    u32 savedWeather = gBattleWeather;

    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_WOBBUFFET, 0x6201u, ITEM_NONE, ABILITY_QUICK_FEET);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_WOBBUFFET, 0x6202u, ITEM_NONE, ABILITY_SHADOW_TAG);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    // 1. Quick Feet (statused) + passive Protosynthesis with Booster Energy (no Sun) stacks both 1.5x Speed boosts cleanly.
    gBattleWeather = B_WEATHER_NONE;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_PROTOSYNTHESIS);
    gBattleMons[B_BATTLER_0].attack = 50;
    gBattleMons[B_BATTLER_0].defense = 50;
    gBattleMons[B_BATTLER_0].spAttack = 50;
    gBattleMons[B_BATTLER_0].spDefense = 50;
    gBattleMons[B_BATTLER_0].speed = 100;
    gBattleMons[B_BATTLER_0].status1 = STATUS1_BURN;
    gBattleMons[B_BATTLER_0].volatiles.paradoxBoostedStat = 0;
    gBattleMons[B_BATTLER_0].volatiles.boosterEnergyActivated = TRUE;
    EXPECT_EQ(GetBattlerTotalSpeedStat(B_BATTLER_0, ABILITY_QUICK_FEET, HOLD_EFFECT_NONE), 225u);
    gBattleMons[B_BATTLER_0].volatiles.boosterEnergyActivated = FALSE;
    gBattleWeather = B_WEATHER_SUN;
    EXPECT_EQ(GetBattlerTotalSpeedStat(B_BATTLER_0, ABILITY_QUICK_FEET, HOLD_EFFECT_NONE), 225u);
    EXPECT_EQ(GetBattlerTotalSpeedStatInternal(B_BATTLER_0, ABILITY_QUICK_FEET, HOLD_EFFECT_NONE, FALSE), 150u);

    // 2. Speculative CalculateMoveDamage with updateFlags=FALSE must not reveal passive Sturdy or set MOVE_RESULT_STURDIED.
    gBattleWeather = B_WEATHER_NONE;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_STURDY);
    gBattleMons[B_BATTLER_0].level = 100;
    gBattleMons[B_BATTLER_1].maxHP = 50;
    gBattleMons[B_BATTLER_1].hp = 50;
    gBattleStruct->moveResultFlags[B_BATTLER_1] = 0;
    gLastUsedAbility = ABILITY_NONE;

    ctx.battlerAtk = B_BATTLER_0;
    ctx.battlerDef = B_BATTLER_1;
    ctx.move = ctx.chosenMove = ctx.baseMove = MOVE_SEISMIC_TOSS;
    ctx.moveType = TYPE_FIGHTING;
    ctx.updateFlags = FALSE;
    ctx.aiCalc = FALSE;
    ctx.abilities[B_BATTLER_0] = ABILITY_QUICK_FEET;
    ctx.abilities[B_BATTLER_1] = ABILITY_SHADOW_TAG;
    EXPECT_EQ(CalculateMoveDamage(&ctx), 49);
    EXPECT_EQ(gLastUsedAbility, ABILITY_NONE);
    EXPECT_EQ(IsBattlerMoveResultSet(B_BATTLER_1, MOVE_RESULT_STURDIED), FALSE);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(B_BATTLER_1), ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
    EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(B_BATTLER_1), ABILITY_NONE);
#endif

    gBattleWeather = savedWeather;
    EndPassiveBattleFixture(fx);
    Free(fx);
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive status immunities block status with passive popup and zero normal leak")
{
    enum Ability passiveAbility;
    enum Move move;

    PARAMETRIZE { passiveAbility = ABILITY_IMMUNITY; move = MOVE_TOXIC; }
    PARAMETRIZE { passiveAbility = ABILITY_LIMBER; move = MOVE_THUNDER_WAVE; }
    PARAMETRIZE { passiveAbility = ABILITY_WATER_VEIL; move = MOVE_WILL_O_WISP; }
    PARAMETRIZE { passiveAbility = ABILITY_INSOMNIA; move = MOVE_SPORE; }
    PARAMETRIZE { passiveAbility = ABILITY_OWN_TEMPO; move = MOVE_CONFUSE_RAY; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAbility);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, passiveAbility);
        NONE_OF {
            ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
            STATUS_ICON(opponent, badPoison: TRUE);
            STATUS_ICON(opponent, paralysis: TRUE);
            STATUS_ICON(opponent, burn: TRUE);
            STATUS_ICON(opponent, sleep: TRUE);
            ANIMATION(ANIM_TYPE_STATUS, B_ANIM_STATUS_CONFUSION, opponent);
        }
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->status1, STATUS1_NONE);
        EXPECT_EQ((u32)opponent->volatiles.confusionTimer, 0u);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(CustomPassive_GetPublicBattlerPassive(oppId), passiveAbility);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
        EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(oppId), ABILITY_NONE);
#endif
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Own Tempo blocks Swagger confusion with Own Tempo popup after Attack raise")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_OWN_TEMPO);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_SWAGGER); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SWAGGER, player);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, opponent);
        ABILITY_POPUP(opponent, ABILITY_OWN_TEMPO);
        NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 2);
        EXPECT_EQ((u32)opponent->volatiles.confusionTimer, 0u);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Corrosion poisons Steel type and passive Infiltrator bypasses Safeguard")
{
    bool32 testCorrosion;

    PARAMETRIZE { testCorrosion = TRUE; }
    PARAMETRIZE { testCorrosion = FALSE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, testCorrosion ? ABILITY_CORROSION : ABILITY_INFILTRATOR);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(50); }
        OPPONENT(testCorrosion ? SPECIES_REGISTEEL : SPECIES_WOBBUFFET) { Ability(testCorrosion ? ABILITY_CLEAR_BODY : ABILITY_SHADOW_TAG); Speed(100); }
    } WHEN {
        if (testCorrosion)
        {
            TURN { MOVE(opponent, MOVE_CELEBRATE); MOVE(player, MOVE_TOXIC); }
        }
        else
        {
            TURN { MOVE(opponent, MOVE_SAFEGUARD); MOVE(player, MOVE_WILL_O_WISP); }
        }
    } SCENE {
        if (testCorrosion)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_TOXIC, player);
            STATUS_ICON(opponent, badPoison: TRUE);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SAFEGUARD, opponent);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_WILL_O_WISP, player);
            STATUS_ICON(opponent, burn: TRUE);
        }
    } THEN {
        if (testCorrosion)
            EXPECT_NE(opponent->status1 & STATUS1_TOXIC_POISON, 0u);
        else
            EXPECT_NE(opponent->status1 & STATUS1_BURN, 0u);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 Normal Comatose takes precedence over passive Immunity against Toxic")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_IMMUNITY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_KOMALA) { Ability(ABILITY_COMATOSE); }
    } WHEN {
        TURN { MOVE(player, MOVE_TOXIC); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_COMATOSE);
        NOT ABILITY_POPUP(opponent, ABILITY_IMMUNITY);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->status1, STATUS1_NONE);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_COMATOSE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Contrary, passive Simple, and dual Contrary + Simple stat stage scaling")
{
    enum Ability normalAb;
    enum Ability passiveAb;
    enum Move move;
    s32 expectedDelta;

    PARAMETRIZE { normalAb = ABILITY_SHADOW_TAG; passiveAb = ABILITY_CONTRARY; move = MOVE_GROWL; expectedDelta = 1; }
    PARAMETRIZE { normalAb = ABILITY_SHADOW_TAG; passiveAb = ABILITY_SIMPLE; move = MOVE_SWORDS_DANCE; expectedDelta = 4; }
    PARAMETRIZE { normalAb = ABILITY_CONTRARY; passiveAb = ABILITY_SIMPLE; move = MOVE_GROWL; expectedDelta = 2; }
    PARAMETRIZE { normalAb = ABILITY_CONTRARY; passiveAb = ABILITY_SIMPLE; move = MOVE_SWORDS_DANCE; expectedDelta = -4; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(normalAb); }
    } WHEN {
        if (move == MOVE_GROWL)
        {
            TURN { MOVE(player, MOVE_GROWL); MOVE(opponent, MOVE_CELEBRATE); }
        }
        else
        {
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_SWORDS_DANCE); }
        }
    } SCENE {
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, opponent);
    } THEN {
        EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + expectedDelta);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Clear Body, Defiant, Competitive, Mirror Armor, and Opportunist")
{
    enum Ability passiveAb;

    PARAMETRIZE { passiveAb = ABILITY_CLEAR_BODY; }
    PARAMETRIZE { passiveAb = ABILITY_DEFIANT; }
    PARAMETRIZE { passiveAb = ABILITY_COMPETITIVE; }
    PARAMETRIZE { passiveAb = ABILITY_MIRROR_ARMOR; }
    PARAMETRIZE { passiveAb = ABILITY_OPPORTUNIST; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        if (passiveAb == ABILITY_OPPORTUNIST)
        {
            TURN { MOVE(player, MOVE_SWORDS_DANCE); MOVE(opponent, MOVE_CELEBRATE); }
        }
        else
        {
            TURN { MOVE(player, MOVE_GROWL); MOVE(opponent, MOVE_CELEBRATE); }
        }
    } SCENE {
        ABILITY_POPUP(opponent, passiveAb);
        NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        if (passiveAb == ABILITY_CLEAR_BODY)
        {
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE);
        }
        else if (passiveAb == ABILITY_DEFIANT)
        {
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 1);
        }
        else if (passiveAb == ABILITY_COMPETITIVE)
        {
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE - 1);
            EXPECT_EQ(opponent->statStages[STAT_SPATK], DEFAULT_STAT_STAGE + 2);
        }
        else if (passiveAb == ABILITY_MIRROR_ARMOR)
        {
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE);
            EXPECT_EQ(player->statStages[STAT_ATK], DEFAULT_STAT_STAGE - 1);
        }
        else if (passiveAb == ABILITY_OPPORTUNIST)
        {
            EXPECT_EQ(player->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 2);
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 2);
        }
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Inner Focus and passive Guard Dog react to Intimidate")
{
    enum Ability passiveAb;

    PARAMETRIZE { passiveAb = ABILITY_INNER_FOCUS; }
    PARAMETRIZE { passiveAb = ABILITY_GUARD_DOG; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_ARCANINE) { Ability(ABILITY_INTIMIDATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_INTIMIDATE);
        ABILITY_POPUP(opponent, passiveAb);
        NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + (passiveAb == ABILITY_GUARD_DOG ? 1 : 0));
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Magic Bounce reflects Stealth Rock and Toxic with Magic Bounce popup")
{
    enum Move move;

    PARAMETRIZE { move = MOVE_STEALTH_ROCK; }
    PARAMETRIZE { move = MOVE_TOXIC; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_MAGIC_BOUNCE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_MAGIC_BOUNCE);
        NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
        if (move == MOVE_TOXIC)
            STATUS_ICON(player, badPoison: TRUE);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        if (move == MOVE_STEALTH_ROCK)
        {
            EXPECT(IsHazardOnSide(B_SIDE_PLAYER, HAZARDS_STEALTH_ROCK));
            EXPECT(!IsHazardOnSide(B_SIDE_OPPONENT, HAZARDS_STEALTH_ROCK));
        }
        else
        {
            EXPECT_NE(player->status1 & STATUS1_TOXIC_POISON, 0u);
            EXPECT_EQ(opponent->status1, STATUS1_NONE);
        }
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Inner Focus and Shield Dust block secondary flinch and status")
{
    enum Ability passiveAb;
    enum Move move;

    PARAMETRIZE { passiveAb = ABILITY_INNER_FOCUS; move = MOVE_FAKE_OUT; }
    PARAMETRIZE { passiveAb = ABILITY_SHIELD_DUST; move = MOVE_FAKE_OUT; }
    PARAMETRIZE { passiveAb = ABILITY_SHIELD_DUST; move = MOVE_NUZZLE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        NONE_OF {
            MESSAGE("The opposing Wobbuffet flinched and couldn't move!");
            STATUS_ICON(opponent, paralysis: TRUE);
        }
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->status1, STATUS1_NONE);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Sheer Force boosts power 1.3x and suppresses secondary effect", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        if (passiveOn)
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_SHEER_FORCE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Attack(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Defense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_NUZZLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_NUZZLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
        if (passiveOn)
            NOT STATUS_ICON(opponent, paralysis: TRUE);
        else
            STATUS_ICON(opponent, paralysis: TRUE);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, UQ_4_12(1.3), results[1].damage);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Serene Grace guarantees Charge Beam SpA raise and passive Skill Link hits 5 times")
{
    bool32 testSkillLink;

    PARAMETRIZE { testSkillLink = FALSE; }
    PARAMETRIZE { testSkillLink = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, testSkillLink ? ABILITY_SKILL_LINK : ABILITY_SERENE_GRACE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, testSkillLink ? MOVE_BULLET_SEED : MOVE_CHARGE_BEAM); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (testSkillLink)
        {
            MESSAGE("The Pokémon was hit 5 times!");
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CHARGE_BEAM, player);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, player);
        }
    } THEN {
        if (!testSkillLink)
            EXPECT_EQ(player->statStages[STAT_SPATK], DEFAULT_STAT_STAGE + 1);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Protean, Liquid Ooze, Sticky Hold, Suction Cups, Steadfast, and Pickpocket")
{
    enum Ability passiveAb;

    PARAMETRIZE { passiveAb = ABILITY_PROTEAN; }
    PARAMETRIZE { passiveAb = ABILITY_LIQUID_OOZE; }
    PARAMETRIZE { passiveAb = ABILITY_STICKY_HOLD; }
    PARAMETRIZE { passiveAb = ABILITY_SUCTION_CUPS; }
    PARAMETRIZE { passiveAb = ABILITY_STEADFAST; }
    PARAMETRIZE { passiveAb = ABILITY_PICKPOCKET; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Item(passiveAb == ABILITY_PICKPOCKET ? ITEM_LEFTOVERS : ITEM_NONE); HP(200); MaxHP(400); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Item(passiveAb == ABILITY_STICKY_HOLD ? ITEM_LEFTOVERS : ITEM_NONE); HP(400); MaxHP(400); Speed(50); }
        OPPONENT(SPECIES_WYNAUT) { Ability(ABILITY_SHADOW_TAG); Speed(40); }
    } WHEN {
        if (passiveAb == ABILITY_PROTEAN)
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_EMBER); }
        else if (passiveAb == ABILITY_LIQUID_OOZE)
            TURN { MOVE(player, MOVE_GIGA_DRAIN); MOVE(opponent, MOVE_CELEBRATE); }
        else if (passiveAb == ABILITY_STICKY_HOLD)
            TURN { MOVE(player, MOVE_KNOCK_OFF); MOVE(opponent, MOVE_CELEBRATE); }
        else if (passiveAb == ABILITY_SUCTION_CUPS)
            TURN { MOVE(player, MOVE_ROAR); MOVE(opponent, MOVE_CELEBRATE); }
        else if (passiveAb == ABILITY_STEADFAST)
            TURN { MOVE(player, MOVE_FAKE_OUT); MOVE(opponent, MOVE_CELEBRATE); }
        else
            TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, passiveAb);
        NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        if (passiveAb == ABILITY_PROTEAN)
            EXPECT_EQ(opponent->types[0], TYPE_FIRE);
        else if (passiveAb == ABILITY_LIQUID_OOZE)
            EXPECT_LT(player->hp, 200u);
        else if (passiveAb == ABILITY_STICKY_HOLD)
            EXPECT_EQ(opponent->item, ITEM_LEFTOVERS);
        else if (passiveAb == ABILITY_SUCTION_CUPS)
            EXPECT_EQ(opponent->species, SPECIES_WOBBUFFET);
        else if (passiveAb == ABILITY_STEADFAST)
            EXPECT_EQ(opponent->statStages[STAT_SPEED], DEFAULT_STAT_STAGE + 1);
        else if (passiveAb == ABILITY_PICKPOCKET)
        {
            EXPECT_EQ(player->item, ITEM_NONE);
            EXPECT_EQ(opponent->item, ITEM_LEFTOVERS);
        }
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Pickpocket vs passive Sticky Hold shows both passive popups cleanly")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_STICKY_HOLD);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_PICKPOCKET);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Item(ITEM_LEFTOVERS); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Item(ITEM_NONE); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        ABILITY_POPUP(opponent, ABILITY_PICKPOCKET);
        ABILITY_POPUP(player, ABILITY_STICKY_HOLD);
        NONE_OF {
            ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
            ABILITY_POPUP(player, ABILITY_SHADOW_TAG);
        }
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(player->item, ITEM_LEFTOVERS);
        EXPECT_EQ(opponent->item, ITEM_NONE);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Pressure deducts 2 PP on targeted move")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_PRESSURE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); MovesWithPP({MOVE_TACKLE, 35}); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
    } THEN {
        EXPECT_EQ(player->pp[0], 33u);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Cheek Pouch, Ripen, Gluttony, Unburden, and Cud Chew berry mechanics")
{
    enum Ability passiveAb;

    PARAMETRIZE { passiveAb = ABILITY_CHEEK_POUCH; }
    PARAMETRIZE { passiveAb = ABILITY_RIPEN; }
    PARAMETRIZE { passiveAb = ABILITY_GLUTTONY; }
    PARAMETRIZE { passiveAb = ABILITY_UNBURDEN; }
    PARAMETRIZE { passiveAb = ABILITY_CUD_CHEW; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Level(100); Speed(100); }
        if (passiveAb == ABILITY_GLUTTONY)
        {
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Level(100); MaxHP(400); HP(250); Item(ITEM_LIECHI_BERRY); Speed(60); }
        }
        else
        {
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Level(100); MaxHP(400); HP(250); Item(ITEM_SITRUS_BERRY); Speed(60); }
        }
    } WHEN {
        TURN { MOVE(player, MOVE_SEISMIC_TOSS); MOVE(opponent, MOVE_CELEBRATE); }
        if (passiveAb == ABILITY_UNBURDEN || passiveAb == ABILITY_CUD_CHEW)
        {
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_TACKLE); }
        }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SEISMIC_TOSS, player);
        if (passiveAb == ABILITY_CHEEK_POUCH)
        {
            ABILITY_POPUP(opponent, ABILITY_CHEEK_POUCH);
            NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
        }
        else if (passiveAb == ABILITY_RIPEN)
        {
            ABILITY_POPUP(opponent, ABILITY_RIPEN);
            NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
        }
        else if (passiveAb == ABILITY_UNBURDEN)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        }
        else if (passiveAb == ABILITY_CUD_CHEW)
        {
            ABILITY_POPUP(opponent, ABILITY_CUD_CHEW);
            NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
        }
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        // 250 - 100 = 150 HP after Seismic Toss.
        if (passiveAb == ABILITY_CHEEK_POUCH)
            EXPECT_EQ(opponent->hp, 150u + 100u + 133u); // Sitrus 25% (100) + Cheek Pouch 1/3 (133)
        else if (passiveAb == ABILITY_RIPEN)
            EXPECT_EQ(opponent->hp, 150u + 200u); // Ripen doubles Sitrus 25% -> 50% (200)
        else if (passiveAb == ABILITY_GLUTTONY)
        {
            EXPECT_EQ(opponent->item, ITEM_NONE);
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 1);
        }
        else if (passiveAb == ABILITY_UNBURDEN)
            EXPECT_EQ((bool32)opponent->volatiles.unburdenActive, TRUE);
        else if (passiveAb == ABILITY_CUD_CHEW)
            EXPECT_EQ(opponent->hp, 150u + 100u + 100u); // Sitrus twice!

        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 passive Soundproof blocks Perish Song with Soundproof popup")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_SOUNDPROOF);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
    } WHEN {
        TURN { MOVE(player, MOVE_PERISH_SONG); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_SOUNDPROOF);
        NOT ABILITY_POPUP(opponent, ABILITY_SHADOW_TAG);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_PERISH_SONG, player);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ((bool32)opponent->volatiles.perishSong, FALSE);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 normal-only overwrite moves and Trace leave passive untouched and suppress duplicate Simple")
{
    enum Move overwriteMove;

    PARAMETRIZE { overwriteMove = MOVE_SKILL_SWAP; }
    PARAMETRIZE { overwriteMove = MOVE_WORRY_SEED; }
    PARAMETRIZE { overwriteMove = MOVE_SIMPLE_BEAM; }
    PARAMETRIZE { overwriteMove = MOVE_ENTRAINMENT; }
    PARAMETRIZE { overwriteMove = MOVE_NONE; } // Trace on switch-in

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_SIMPLE);
        if (overwriteMove == MOVE_NONE)
        {
            PLAYER(SPECIES_GARDEVOIR) { Ability(ABILITY_TRACE); Speed(100); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_STATIC); Speed(50); }
        }
        else if (overwriteMove == MOVE_SKILL_SWAP)
        {
            PLAYER(SPECIES_BIDOOF) { Ability(ABILITY_SIMPLE); Speed(100); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_STATIC); Speed(50); }
        }
        else
        {
            PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_STATIC); Speed(100); }
            OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(50); }
        }
    } WHEN {
        if (overwriteMove == MOVE_NONE)
        {
            TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_SWORDS_DANCE); }
        }
        else
        {
            TURN { MOVE(player, overwriteMove); MOVE(opponent, MOVE_SWORDS_DANCE); }
        }
    } SCENE {
        if (overwriteMove == MOVE_NONE)
            ABILITY_POPUP(player, ABILITY_TRACE);
        else
            ANIMATION(ANIM_TYPE_MOVE, overwriteMove, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SWORDS_DANCE, opponent);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        if (overwriteMove == MOVE_SKILL_SWAP || overwriteMove == MOVE_SIMPLE_BEAM)
        {
            // Normal became SIMPLE matching passive SIMPLE -> duplicate suppressed (active passive == NONE, +4 not +8!).
            EXPECT_EQ(opponent->ability, ABILITY_SIMPLE);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_NONE);
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 4);
        }
        else if (overwriteMove == MOVE_WORRY_SEED)
        {
            EXPECT_EQ(opponent->ability, ABILITY_INSOMNIA);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_SIMPLE);
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 4);
        }
        else if (overwriteMove == MOVE_ENTRAINMENT)
        {
            EXPECT_EQ(opponent->ability, ABILITY_STATIC);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_SIMPLE);
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 4);
        }
        else
        {
            // Trace copied opponent's normal Static (not passive Simple) and left opponent's passive Simple untouched!
            EXPECT_EQ(player->ability, ABILITY_STATIC);
            EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_SIMPLE);
            EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE + 4);
        }
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

TEST("CustomPassive Task 3 AI-isolated Internal helpers ignore unrevealed live passives when checkPassive is FALSE")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    struct BattleCalcValues cv = {0};
    struct StatChange st = {0};
    const struct AdditionalEffect *chargeBeamEff = GetMoveAdditionalEffectById(MOVE_CHARGE_BEAM, 0);
    u32 savedWeather = gBattleWeather;

    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_WOBBUFFET, 0x7301u, ITEM_ORAN_BERRY, ABILITY_SHADOW_TAG);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_WOBBUFFET, 0x7302u, ITEM_LIECHI_BERRY, ABILITY_SHADOW_TAG);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    // 1. Passive Immunity: live check blocks Poison, AI checkPassive=FALSE allows Poison.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_IMMUNITY);
    EXPECT_EQ(CanBePoisonedInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_SHADOW_TAG, ABILITY_SHADOW_TAG, TRUE), FALSE);
    EXPECT_EQ(CanBePoisonedInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_SHADOW_TAG, ABILITY_SHADOW_TAG, FALSE), TRUE);

    // 2. Passive Insomnia: live check blocks Sleep, AI checkPassive=FALSE allows Sleep.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_INSOMNIA);
    EXPECT_EQ(CanBeSleptInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_SHADOW_TAG, NOT_BLOCKED_BY_SLEEP_CLAUSE, TRUE), FALSE);
    EXPECT_EQ(CanBeSleptInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_SHADOW_TAG, NOT_BLOCKED_BY_SLEEP_CLAUSE, FALSE), TRUE);

    // 3. Passive Infiltrator vs Safeguard: live bypasses Safeguard, AI checkPassive=FALSE treats Safeguard as active.
    gSideStatuses[B_SIDE_OPPONENT] |= SIDE_STATUS_SAFEGUARD;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_INFILTRATOR);
    EXPECT_EQ(IsSafeguardProtectedInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_SHADOW_TAG, TRUE), FALSE);
    EXPECT_EQ(IsSafeguardProtectedInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_SHADOW_TAG, FALSE), TRUE);
    gSideStatuses[B_SIDE_OPPONENT] &= ~SIDE_STATUS_SAFEGUARD;

    // 4. Passive Comatose: live reports asleep/comatose, AI checkPassive=FALSE reports FALSE.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_COMATOSE);
    EXPECT_EQ(IsAsleepOrComatoseInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, TRUE), TRUE);
    EXPECT_EQ(IsAsleepOrComatoseInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, FALSE), FALSE);

    // 5. Passive Gluttony: at 50% HP, live eats 1/4-threshold berry, AI checkPassive=FALSE does not (and does not reveal!).
    gBattleMons[B_BATTLER_1].maxHP = 200;
    gBattleMons[B_BATTLER_1].hp = 100;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_GLUTTONY);
    EXPECT_EQ(HasEnoughHpToEatBerryInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, 4, ITEM_LIECHI_BERRY, FALSE), FALSE);
    EXPECT_EQ(CustomPassive_IsBattlerRevealed(B_BATTLER_1), FALSE);
    EXPECT_EQ(HasEnoughHpToEatBerryInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, 4, ITEM_LIECHI_BERRY, TRUE), TRUE);

    // 6. Passive Klutz + Fling: live blocks Fling, AI checkPassive=FALSE allows Fling.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_KLUTZ);
    EXPECT_EQ(CanFlingInternal(B_BATTLER_0, ABILITY_SHADOW_TAG, TRUE), FALSE);
    EXPECT_EQ(CanFlingInternal(B_BATTLER_0, ABILITY_SHADOW_TAG, FALSE), TRUE);

    // 7. Passive Serene Grace: live Charge Beam guaranteed (140%), AI checkPassive=FALSE not guaranteed (70%).
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_SERENE_GRACE);
    EXPECT_EQ(MoveEffectIsGuaranteedInternal(B_BATTLER_0, ABILITY_SHADOW_TAG, chargeBeamEff, MOVE_CHARGE_BEAM, TRUE), TRUE);
    EXPECT_EQ(MoveEffectIsGuaranteedInternal(B_BATTLER_0, ABILITY_SHADOW_TAG, chargeBeamEff, MOVE_CHARGE_BEAM, FALSE), FALSE);

    // 8. Passive Leaf Guard under Sun: live protected, AI checkPassive=FALSE not protected.
    gBattleWeather = B_WEATHER_SUN;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_LEAF_GUARD);
    EXPECT_EQ(IsLeafGuardProtectedInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, TRUE), TRUE);
    EXPECT_EQ(IsLeafGuardProtectedInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, FALSE), FALSE);

    // 9. Passive Unnerve: live blocks opponent's berry, AI checkPassive=FALSE does not.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_UNNERVE);
    EXPECT_EQ(IsUnnerveBlockedInternal(B_BATTLER_1, ITEM_LIECHI_BERRY, TRUE), TRUE);
    EXPECT_EQ(IsUnnerveBlockedInternal(B_BATTLER_1, ITEM_LIECHI_BERRY, FALSE), FALSE);

    // 10. AI CanStatChange ignores unrevealed passive Clear Body on target.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_CLEAR_BODY);
    cv.battlerAtk = B_BATTLER_0;
    cv.battlerDef = B_BATTLER_1;
    cv.move = MOVE_GROWL;
    cv.abilities[B_BATTLER_0] = ABILITY_SHADOW_TAG;
    cv.abilities[B_BATTLER_1] = ABILITY_SHADOW_TAG;
    st.stat = STAT_ATK;
    st.stage = -1;
    st.onlyChecking = TRUE;
    EXPECT_EQ(CanStatChange(&cv, &st), TRUE);

    gBattleWeather = savedWeather;
    EndPassiveBattleFixture(fx);
    Free(fx);
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 C1 silent stat-drop failure leaves abilityPopupOverwrite clean")
{
    enum Ability passiveAb;
    enum Species oppSpecies;
    PARAMETRIZE { passiveAb = ABILITY_CLEAR_BODY; oppSpecies = SPECIES_WOBBUFFET; }
    PARAMETRIZE { passiveAb = ABILITY_FLOWER_VEIL; oppSpecies = SPECIES_BULBASAUR; }
    GIVEN {
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(100); }
        OPPONENT(oppSpecies) { Ability(ABILITY_OWN_TEMPO); Speed(50); HP(400); MaxHP(400); }
    } WHEN {
        TURN { MOVE(player, MOVE_ACID_SPRAY); MOVE(opponent, MOVE_SPLASH); }
        TURN { MOVE(player, MOVE_CONFUSE_RAY); MOVE(opponent, MOVE_SPLASH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_ACID_SPRAY, player);
        NOT ABILITY_POPUP(opponent, passiveAb);
        ABILITY_POPUP(opponent, ABILITY_OWN_TEMPO);
        NOT ABILITY_POPUP(opponent, passiveAb);
    } THEN {
        EXPECT_EQ(opponent->statStages[STAT_SPDEF], DEFAULT_STAT_STAGE);
        EXPECT_EQ((u32)opponent->volatiles.confusionTimer, 0u);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

extern const u8 *AbsorbedByStatIncreaseAbility(struct DamageContext *ctx, enum Stat statId, u32 statAmount);

TEST("CustomPassive Task 3 C2 AI isolation for CompareStat, Klutz hold effects, and Uproar Soundproof")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    struct DamageContext ctx = {0};
    u32 savedWeather = gBattleWeather;

    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_WOBBUFFET, 0x7311u, ITEM_NONE, ABILITY_SHADOW_TAG);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_WOBBUFFET, 0x7312u, ITEM_NONE, ABILITY_LIGHTNING_ROD);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    // 1. Passive Contrary: AbsorbedByStatIncreaseAbility with aiCalc=TRUE ignores unrevealed passive Contrary.
    gBattleMons[B_BATTLER_1].statStages[STAT_SPATK] = MAX_STAT_STAGE;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_CONTRARY);
    ctx.battlerAtk = B_BATTLER_0;
    ctx.battlerDef = B_BATTLER_1;
    ctx.move = MOVE_THUNDERBOLT;
    ctx.moveType = TYPE_ELECTRIC;
    ctx.abilities[B_BATTLER_0] = ABILITY_SHADOW_TAG;
    ctx.abilities[B_BATTLER_1] = ABILITY_LIGHTNING_ROD;
    ctx.runScript = FALSE;
    ctx.aiCalc = TRUE;
    EXPECT_EQ(CompareStatInternal(B_BATTLER_1, STAT_SPATK, MAX_STAT_STAGE, CMP_LESS_THAN, ABILITY_LIGHTNING_ROD, FALSE), FALSE);
    EXPECT_EQ(AbsorbedByStatIncreaseAbility(&ctx, STAT_SPATK, 1), BattleScript_AbilityProtectedTarget);
    ctx.aiCalc = FALSE;
    EXPECT_EQ(CompareStatInternal(B_BATTLER_1, STAT_SPATK, MAX_STAT_STAGE, CMP_LESS_THAN, ABILITY_LIGHTNING_ROD, TRUE), TRUE);
    EXPECT_EQ(AbsorbedByStatIncreaseAbility(&ctx, STAT_SPATK, 1), BattleScript_MoveStatDrain);

    // 2. Passive Klutz + Utility Umbrella in Sun: AI ignores passive Klutz so Utility Umbrella negates Leaf Guard.
    gBattleWeather = B_WEATHER_SUN;
    gBattleMons[B_BATTLER_1].ability = ABILITY_LEAF_GUARD;
    gBattleMons[B_BATTLER_1].item = ITEM_UTILITY_UMBRELLA;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_KLUTZ);
    EXPECT_EQ(IsLeafGuardProtectedInternal(B_BATTLER_1, ABILITY_LEAF_GUARD, FALSE), 0u);
    EXPECT_EQ(IsLeafGuardProtectedInternal(B_BATTLER_1, ABILITY_LEAF_GUARD, TRUE) != 0u, TRUE);
    EXPECT_EQ(CanBeSleptInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_LEAF_GUARD, NOT_BLOCKED_BY_SLEEP_CLAUSE, FALSE), TRUE);
    EXPECT_EQ(CanBeSleptInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_LEAF_GUARD, NOT_BLOCKED_BY_SLEEP_CLAUSE, TRUE), FALSE);

    // 3. Passive Klutz + Covert Cloak: AI ignores passive Klutz so Covert Cloak still blocks secondary effects.
    gBattleWeather = 0;
    gBattleMons[B_BATTLER_1].ability = ABILITY_SHADOW_TAG;
    gBattleMons[B_BATTLER_1].item = ITEM_COVERT_CLOAK;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_KLUTZ);
    EXPECT_EQ(IsMoveEffectBlockedByTargetInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, FALSE), TRUE);
    EXPECT_EQ(IsMoveEffectBlockedByTargetInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, TRUE), FALSE);

    // 4. Passive Soundproof + Uproar (pre-Gen 5 rule): AI ignores passive Soundproof so Uproar blocks Sleep.
    SetConfig(CONFIG_B_UPROAR_IGNORE_SOUNDPROOF, GEN_4);
    gBattleMons[B_BATTLER_1].item = ITEM_NONE;
    gBattleMons[B_BATTLER_0].volatiles.uproarTurns = 2;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_SOUNDPROOF);
    EXPECT_EQ(UproarWakeUpCheckInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, FALSE), TRUE);
    EXPECT_EQ(CanBeSleptInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_SHADOW_TAG, NOT_BLOCKED_BY_SLEEP_CLAUSE, FALSE), FALSE);
    EXPECT_EQ(UproarWakeUpCheckInternal(B_BATTLER_1, ABILITY_SHADOW_TAG, TRUE), FALSE);
    EXPECT_EQ(CanBeSleptInternal(B_BATTLER_0, B_BATTLER_1, ABILITY_SHADOW_TAG, NOT_BLOCKED_BY_SLEEP_CLAUSE, TRUE), TRUE);
    gBattleMons[B_BATTLER_0].volatiles.uproarTurns = 0;

    gBattleWeather = savedWeather;
    EndPassiveBattleFixture(fx);
    Free(fx);
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 C3 BS_SwitchinAbilities runs Normal Protosynthesis before Passive Immunity")
{
    GIVEN {
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_IMMUNITY);
        PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); Speed(100); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_PROTOSYNTHESIS); Status1(STATUS1_POISON); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_SUNNY_DAY); MOVE(opponent, MOVE_SPLASH); }
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_SPLASH); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_NEUTRALIZING_GAS);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SUNNY_DAY, player);
        ABILITY_POPUP(opponent, ABILITY_PROTOSYNTHESIS);
        ABILITY_POPUP(opponent, ABILITY_IMMUNITY);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->status1, STATUS1_NONE);
        EXPECT_NE((u32)opponent->volatiles.paradoxBoostedStat, 0u);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 C3 switch-in activates both Passive Immunity and Normal Protosynthesis")
{
    GIVEN {
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_TORKOAL) { Ability(ABILITY_DROUGHT); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(50); }
        OPPONENT(SPECIES_FARIGIRAF) { Ability(ABILITY_PROTOSYNTHESIS); Status1(STATUS1_POISON); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); SWITCH(opponent, 1); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_DROUGHT);
        ABILITY_POPUP(opponent, ABILITY_IMMUNITY);
        ABILITY_POPUP(opponent, ABILITY_PROTOSYNTHESIS);
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        EXPECT_EQ(opponent->status1, STATUS1_NONE);
        EXPECT_NE((u32)opponent->volatiles.paradoxBoostedStat, 0u);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), TRUE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 I1 Normal Mirror Armor takes precedence over Passive Clear Body")
{
    GIVEN {
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_CLEAR_BODY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_MIRROR_ARMOR); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_GROWL); MOVE(opponent, MOVE_SPLASH); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_MIRROR_ARMOR);
        NOT ABILITY_POPUP(opponent, ABILITY_CLEAR_BODY);
    } THEN {
        EXPECT_EQ(player->statStages[STAT_ATK], DEFAULT_STAT_STAGE - 1);
        EXPECT_EQ(opponent->statStages[STAT_ATK], DEFAULT_STAT_STAGE);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Task 3 I1 Normal Oblivious beats Passive Aroma Veil on Attract and Taunt")
{
    enum Move move;
    PARAMETRIZE { move = MOVE_ATTRACT; }
    PARAMETRIZE { move = MOVE_TAUNT; }
    GIVEN {
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_AROMA_VEIL);
        PLAYER(SPECIES_WOBBUFFET) { Gender(MON_FEMALE); Ability(ABILITY_SHADOW_TAG); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Gender(MON_MALE); Ability(ABILITY_OBLIVIOUS); Speed(50); }
    } WHEN {
        TURN { MOVE(player, move); MOVE(opponent, MOVE_SPLASH); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_OBLIVIOUS);
        NOT ABILITY_POPUP(opponent, ABILITY_AROMA_VEIL);
    } THEN {
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

DOUBLE_BATTLE_TEST("CustomPassive Task 3 I2 doubles spread move Jaboca Berry with Passive Ripen pops up cleanly")
{
    GIVEN {
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_3, ABILITY_RIPEN);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(100); HP(400); MaxHP(400); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(80); HP(400); MaxHP(400); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(ITEM_LEFTOVERS); Speed(50); HP(400); MaxHP(400); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(ITEM_JABOCA_BERRY); Speed(40); HP(400); MaxHP(400); }
    } WHEN {
        TURN {
            MOVE(playerLeft, MOVE_EARTHQUAKE);
            MOVE(playerRight, MOVE_SPLASH);
            MOVE(opponentLeft, MOVE_SPLASH);
            MOVE(opponentRight, MOVE_SPLASH);
        }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, playerLeft);
        ABILITY_POPUP(opponentRight, ABILITY_RIPEN);
        NOT ABILITY_POPUP(opponentRight, ABILITY_TELEPATHY);
    } THEN {
        enum BattlerId oppRightId = BattlerIdFromMon(opponentRight);
        EXPECT_EQ(playerLeft->hp, 400u - 100u); // 2x Jaboca Berry (1/4 MaxHP) via passive Ripen
        EXPECT_EQ(opponentRight->item, ITEM_NONE);
        EXPECT_EQ(opponentLeft->item, ITEM_LEFTOVERS);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppRightId), TRUE);
        EXPECT_EQ(gBattleHistory->abilities[oppRightId], ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

TEST("CustomPassive Final Review AI isolation for IsAbilityPreventingEscapeInternal")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));

    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_WOBBUFFET, 0x7401u, ITEM_NONE, ABILITY_TELEPATHY);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_WOBBUFFET, 0x7402u, ITEM_NONE, ABILITY_TELEPATHY);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);

    // 1. Passive Shadow Tag: AI checkPassive=FALSE ignores passive; live TRUE traps B_BATTLER_0.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_NONE);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_SHADOW_TAG);
    EXPECT_EQ(IsAbilityPreventingEscapeInternal(B_BATTLER_0, FALSE), 0u);
    EXPECT_EQ(IsAbilityPreventingEscapeInternal(B_BATTLER_0, TRUE), (u32)(B_BATTLER_1 + 1));

    // 2. Passive Arena Trap: AI checkPassive=FALSE ignores passive; live TRUE traps grounded B_BATTLER_0.
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_ARENA_TRAP);
    EXPECT_EQ(IsAbilityPreventingEscapeInternal(B_BATTLER_0, FALSE), 0u);
    EXPECT_EQ(IsAbilityPreventingEscapeInternal(B_BATTLER_0, TRUE), (u32)(B_BATTLER_1 + 1));

    // 2b. Normal Arena Trap vs passive Levitate on B_BATTLER_0: AI checkPassive=FALSE does not peek passive Levitate.
    gBattleMons[B_BATTLER_1].ability = ABILITY_ARENA_TRAP;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_NONE);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_LEVITATE);
    EXPECT_EQ(IsAbilityPreventingEscapeInternal(B_BATTLER_0, FALSE), (u32)(B_BATTLER_1 + 1));
    EXPECT_EQ(IsAbilityPreventingEscapeInternal(B_BATTLER_0, TRUE), 0u);
    gBattleMons[B_BATTLER_1].ability = ABILITY_TELEPATHY;
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_NONE);

    // 3. Passive Magnet Pull vs Steel-type B_BATTLER_0: AI checkPassive=FALSE ignores passive; live TRUE traps.
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_REGISTEEL, 0x7403u, ITEM_NONE, ABILITY_LIGHT_METAL);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_NONE);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_1, ABILITY_MAGNET_PULL);
    EXPECT_EQ(IsAbilityPreventingEscapeInternal(B_BATTLER_0, FALSE), 0u);
    EXPECT_EQ(IsAbilityPreventingEscapeInternal(B_BATTLER_0, TRUE), (u32)(B_BATTLER_1 + 1));

    CustomPassive_SetEnabled(FALSE);
    EndPassiveBattleFixture(fx);
    Free(fx);
}

TEST("CustomPassive Final Review AI isolation for Klutz in GetBattleMovePriorityInternal and CheckDynamicMoveTypeInternal")
{
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    u32 savedWeather = gBattleWeather;
    enum BattleTerrain savedTerrain = gFieldTimers.terrain;

    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    CustomPassive_SetEnabled(TRUE);
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_PIDGEY, 0x7411u, ITEM_IRON_BALL, ABILITY_KEEN_EYE);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_WOBBUFFET, 0x7412u, ITEM_NONE, ABILITY_TELEPATHY);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    CustomPassive_SetBattlerPassiveForTest(B_BATTLER_0, ABILITY_KLUTZ);

    // 1. Grassy Glide + Iron Ball + passive Klutz: AI ignores passive Klutz (Iron Ball grounds Pidgey -> +1),
    // while live checkPassive=TRUE suppresses Iron Ball via passive Klutz (ungrounded -> 0).
    gFieldTimers.terrain = B_TERRAIN_GRASSY;
    EXPECT_EQ(GetBattleMovePriorityInternal(B_BATTLER_0, ABILITY_KEEN_EYE, MOVE_GRASSY_GLIDE, FALSE), 1);
    EXPECT_EQ(GetBattleMovePriorityInternal(B_BATTLER_0, ABILITY_KEEN_EYE, MOVE_GRASSY_GLIDE, TRUE), 0);

    // 2. Weather Ball + Utility Umbrella + passive Klutz under Sun: AI ignores passive Klutz (Umbrella blocks Sun -> NORMAL),
    // while live checkPassive=TRUE suppresses Umbrella via passive Klutz (Sun applies -> FIRE).
    gFieldTimers.terrain = B_TERRAIN_NONE;
    gBattleWeather = B_WEATHER_SUN;
    gBattleMons[B_BATTLER_0].item = ITEM_UTILITY_UMBRELLA;
    EXPECT_EQ(CheckDynamicMoveTypeInternal(&gParties[B_TRAINER_PLAYER][PARTY_SLOT_0], MOVE_WEATHER_BALL, B_BATTLER_0, MON_IN_BATTLE, FALSE), TYPE_NORMAL);
    EXPECT_EQ(CheckDynamicMoveTypeInternal(&gParties[B_TRAINER_PLAYER][PARTY_SLOT_0], MOVE_WEATHER_BALL, B_BATTLER_0, MON_IN_BATTLE, TRUE), TYPE_FIRE);

    gBattleWeather = savedWeather;
    gFieldTimers.terrain = savedTerrain;
    CustomPassive_SetEnabled(FALSE);
    EndPassiveBattleFixture(fx);
    Free(fx);
}

SINGLE_BATTLE_TEST("CustomPassive Final Review single Booster Energy with Protosynthesis and Quark Drive boosts Attack once", s16 damage)
{
    enum Item item;
    enum Ability passiveAb;

    PARAMETRIZE { item = ITEM_NONE; passiveAb = ABILITY_TELEPATHY; }
    PARAMETRIZE { item = ITEM_BOOSTER_ENERGY; passiveAb = ABILITY_TELEPATHY; }
    PARAMETRIZE { item = ITEM_BOOSTER_ENERGY; passiveAb = ABILITY_QUARK_DRIVE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, passiveAb);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_PROTOSYNTHESIS); Item(item); Attack(200); Defense(80); SpAttack(80); SpDefense(80); Speed(80); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Defense(100); HP(500); MaxHP(500); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (item == ITEM_BOOSTER_ENERGY)
            ABILITY_POPUP(player, ABILITY_PROTOSYNTHESIS);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        if (item == ITEM_BOOSTER_ENERGY)
            EXPECT_EQ((bool32)player->volatiles.boosterEnergyActivated, TRUE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.3), results[1].damage);
        EXPECT_EQ(results[2].damage, results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Final Review single Booster Energy with Protosynthesis and Quark Drive boosts Defense once", s16 damage)
{
    enum Item item;
    enum Ability passiveAb;

    PARAMETRIZE { item = ITEM_NONE; passiveAb = ABILITY_TELEPATHY; }
    PARAMETRIZE { item = ITEM_BOOSTER_ENERGY; passiveAb = ABILITY_TELEPATHY; }
    PARAMETRIZE { item = ITEM_BOOSTER_ENERGY; passiveAb = ABILITY_QUARK_DRIVE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, passiveAb);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(200); Speed(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_PROTOSYNTHESIS); Item(item); Attack(80); Defense(200); SpAttack(80); SpDefense(80); Speed(80); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (item == ITEM_BOOSTER_ENERGY)
            ABILITY_POPUP(opponent, ABILITY_PROTOSYNTHESIS);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        if (item == ITEM_BOOSTER_ENERGY)
            EXPECT_EQ((bool32)opponent->volatiles.boosterEnergyActivated, TRUE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_LT(results[1].damage, results[0].damage);
        EXPECT_EQ(results[2].damage, results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Final Review Normal Corrosion with Passive Poison Touch poisons Steel target")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_POISON_TOUCH);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CORROSION); Speed(100); }
        OPPONENT(SPECIES_REGISTEEL) { Ability(ABILITY_LIGHT_METAL); HP(400); MaxHP(400); Speed(50); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE, WITH_RNG(RNG_POISON_TOUCH, TRUE)); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        ABILITY_POPUP(player, ABILITY_POISON_TOUCH);
        NOT ABILITY_POPUP(player, ABILITY_CORROSION);
        STATUS_ICON(opponent, poison: TRUE);
    } THEN {
        EXPECT_EQ(opponent->status1, STATUS1_POISON);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive Final Review passive Truant updates truantToggle via BS_TryActivateAbilityWithAbilityShield")
{
    GIVEN {
        WITH_CONFIG(B_TRUANT, GEN_5);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TRUANT);
        PLAYER(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); Item(ITEM_ABILITY_SHIELD); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(ITEM_NONE); Speed(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_CELEBRATE); MOVE(player, MOVE_TRICK); }
        TURN { MOVE(opponent, MOVE_SCRATCH); MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_NEUTRALIZING_GAS);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TRICK, player);
        MESSAGE("The opposing Wobbuffet is loafing around!");
        NOT ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
    } THEN {
        EXPECT_EQ(opponent->item, ITEM_ABILITY_SHIELD);
        EXPECT_EQ((bool32)opponent->volatiles.truantToggle, FALSE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 fair-play hides unrevealed player passives until observed without mutating battle state")
{
    enum Ability playerPassive;

    PARAMETRIZE { playerPassive = ABILITY_LEVITATE; }
    PARAMETRIZE { playerPassive = ABILITY_WATER_ABSORB; }
    PARAMETRIZE { playerPassive = ABILITY_HUGE_POWER; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, playerPassive);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(100); Defense(100); SpDefense(100); HP(500); MaxHP(500); Speed(50); Moves(MOVE_CELEBRATE, MOVE_TACKLE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(100); SpAttack(100); Defense(100); SpDefense(100); HP(500); MaxHP(500); Speed(100); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct BattleHistory savedHistory = *gBattleHistory;
        struct AiCalcValues cv = { .weather = B_WEATHER_NONE, .terrain = B_TERRAIN_NONE };
        s32 unrevealedDmg = 0;

        // Before observation, AI fair-play queries must conceal player's passive.
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_GetObservedBattlerPassive(playerId), ABILITY_NONE);
        EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, gAiLogicData->abilities[playerId]), ABILITY_NONE);
        EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_NONE);

        if (playerPassive == ABILITY_LEVITATE)
        {
            cv.move = MOVE_EARTHQUAKE;
            EXPECT_EQ(AI_IsBattlerGrounded(playerId), TRUE);
            EXPECT_EQ(AI_GetMoveEffectiveness(MOVE_EARTHQUAKE, oppId, playerId), UQ_4_12(1.0));
            unrevealedDmg = AI_CalcDamage(&cv, oppId, playerId).median;
            EXPECT_GT(unrevealedDmg, 0);
        }
        else if (playerPassive == ABILITY_WATER_ABSORB)
        {
            cv.move = MOVE_SURF;
            unrevealedDmg = AI_CalcDamage(&cv, oppId, playerId).median;
            EXPECT_GT(unrevealedDmg, 0);
        }
        else
        {
            cv.move = MOVE_TACKLE;
            unrevealedDmg = AI_CalcDamage(&cv, playerId, oppId).median;
            EXPECT_GT(unrevealedDmg, 0);
        }

        // Speculative AI queries must never leak or mutate live passive/popup/history state.
        EXPECT_EQ(CustomPassive_GetObservedBattlerPassive(playerId), ABILITY_NONE);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(memcmp(gBattleHistory, &savedHistory, sizeof(savedHistory)), 0);

        // Once publicly observed, SetAiLogicDataForTurn immediately exposes the passive to AI calcs.
        CustomPassive_MarkBattlerRevealed(playerId);
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_GetObservedBattlerPassive(playerId), playerPassive);
        EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, gAiLogicData->abilities[playerId]), playerPassive);
        EXPECT_EQ(CustomPassive_AiGetPassive(playerId), playerPassive);

        if (playerPassive == ABILITY_LEVITATE)
        {
            EXPECT_EQ(AI_IsBattlerGrounded(playerId), FALSE);
            EXPECT_EQ(AI_GetMoveEffectiveness(MOVE_EARTHQUAKE, oppId, playerId), UQ_4_12(0.0));
            EXPECT_EQ(AI_CalcDamage(&cv, oppId, playerId).median, 0);
        }
        else if (playerPassive == ABILITY_WATER_ABSORB)
        {
            EXPECT_EQ(AI_CalcDamage(&cv, oppId, playerId).median, 0);
        }
        else
        {
            s32 revealedDmg = AI_CalcDamage(&cv, playerId, oppId).median;
            EXPECT_GT(revealedDmg, (unrevealedDmg * 3) / 2);
        }

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 fair-play conceals Illusion-disguised Zoroark passive")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_ZOROARK) { Ability(ABILITY_ILLUSION); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_RAICHU) { Ability(ABILITY_STATIC); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);

        // Live Zoroark has Competitive passive, but Illusion conceals it from non-omniscient AI.
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_COMPETITIVE);
        CustomPassive_MarkBattlerRevealed(playerId);
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_GetObservedBattlerPassive(playerId), ABILITY_NONE);
        EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, gAiLogicData->abilities[playerId]), ABILITY_NONE);
        EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_NONE);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 fair-play re-redacts post-Mega Evolution passive until revealed")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        PLAYER(SPECIES_CHARIZARD) { Ability(ABILITY_BLAZE); Item(ITEM_CHARIZARDITE_X); Moves(MOVE_TAILWIND, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_TAILWIND); }
        TURN { MOVE(player, MOVE_CELEBRATE, gimmick: GIMMICK_MEGA); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_WIND_RIDER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_MEGA_EVOLUTION, player);
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);

        // Pre-Mega Wind Rider was revealed on Turn 1, but post-Mega Stamina must stay hidden from AI.
        EXPECT_EQ(player->species, SPECIES_CHARIZARD_MEGA_X);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), ABILITY_STAMINA);
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_GetObservedBattlerPassive(playerId), ABILITY_NONE);
        EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, gAiLogicData->abilities[playerId]), ABILITY_NONE);
        EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_NONE);

        // Revealing the new post-Mega passive exposes it on the next AI refresh.
        CustomPassive_MarkBattlerRevealed(playerId);
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_STAMINA);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 evaluates own passive Huge Power and Pixilate damage and type conversion", s32 damage, uq4_12_t eff)
{
    enum Ability oppPassive;

    PARAMETRIZE { oppPassive = ABILITY_TELEPATHY; }
    PARAMETRIZE { oppPassive = ABILITY_HUGE_POWER; }
    PARAMETRIZE { oppPassive = ABILITY_PIXILATE; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, oppPassive);
        PLAYER(SPECIES_DRAGONITE) { Ability(ABILITY_INNER_FOCUS); Defense(100); HP(500); MaxHP(500); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(120); Defense(100); HP(500); MaxHP(500); Speed(100); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct AiCalcValues cv = { .move = MOVE_BODY_SLAM, .weather = B_WEATHER_NONE, .terrain = B_TERRAIN_NONE };

        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), (oppPassive == ABILITY_TELEPATHY) ? ABILITY_NONE : oppPassive);
        results[i].eff = AI_GetMoveEffectiveness(MOVE_BODY_SLAM, oppId, playerId);
        results[i].damage = AI_CalcDamage(&cv, oppId, playerId).median;

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_EQ(results[0].eff, UQ_4_12(1.0));
        EXPECT_EQ(results[1].eff, UQ_4_12(1.0));
        EXPECT_EQ(results[2].eff, UQ_4_12(2.0));
        EXPECT_GT(results[1].damage, (results[0].damage * 3) / 2);
        EXPECT_GT(results[2].damage, results[0].damage * 2);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 evaluates own passive Chlorophyll speed, Prankster priority, and Compound Eyes accuracy", u32 speed, s32 priority, s32 strikeOrder, u32 acc)
{
    enum Ability oppPassive;

    PARAMETRIZE { oppPassive = ABILITY_TELEPATHY; }
    PARAMETRIZE { oppPassive = ABILITY_CHLOROPHYLL; }
    PARAMETRIZE { oppPassive = ABILITY_PRANKSTER; }
    PARAMETRIZE { oppPassive = ABILITY_COMPOUND_EYES; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, oppPassive);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_VITAL_SPIRIT); Speed(150); Moves(MOVE_SUNNY_DAY, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(100); Moves(MOVE_HYPNOSIS, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_SUNNY_DAY); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct BattleHistory savedHistory = *gBattleHistory;

        SetAiLogicDataForTurn(gAiLogicData);
        results[i].speed = gAiLogicData->speedStats[oppId];
        results[i].priority = GetBattleMovePriorityInternal(oppId, gAiLogicData->abilities[oppId], MOVE_WILL_O_WISP, PASSIVE_QUERY_AI);
        results[i].strikeOrder = AI_WhoStrikesFirst(oppId, playerId, MOVE_WILL_O_WISP, MOVE_TACKLE, CONSIDER_PRIORITY);
        results[i].acc = gAiLogicData->moveAccuracy[oppId][playerId][0];

        // AI priority / accuracy / speed lookups must never record into gBattleHistory.
        EXPECT_EQ(memcmp(gBattleHistory, &savedHistory, sizeof(savedHistory)), 0);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        // Baseline (Telepathy): 100 speed, 0 priority, slower than 150-speed player, 60% Hypnosis accuracy.
        EXPECT_EQ(results[0].speed, 100u);
        EXPECT_EQ(results[0].priority, 0);
        EXPECT_EQ(results[0].strikeOrder, AI_IS_SLOWER);
        EXPECT_EQ(results[0].acc, 60u);

        // Passive Chlorophyll in Sun doubles speed to 200 and outspeeds 150-speed player.
        EXPECT_EQ(results[1].speed, 200u);
        EXPECT_EQ(results[1].strikeOrder, AI_IS_FASTER);

        // Passive Prankster raises status move priority to +1 and outspeeds 150-speed player.
        EXPECT_EQ(results[2].priority, 1);
        EXPECT_EQ(results[2].strikeOrder, AI_IS_FASTER);

        // Passive Compound Eyes boosts Hypnosis accuracy from 60% to 78%.
        EXPECT_EQ(results[3].acc, 78u);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 normal and passive Mold Breaker bypass revealed passive Levitate and Sturdy unless Ability Shield")
{
    enum Ability oppNormal;
    enum Ability oppPassive;
    enum Item playerItem;
    bool32 expectBypass;

    PARAMETRIZE { oppNormal = ABILITY_TELEPATHY;    oppPassive = ABILITY_TELEPATHY;    playerItem = ITEM_NONE;           expectBypass = FALSE; }
    PARAMETRIZE { oppNormal = ABILITY_MOLD_BREAKER; oppPassive = ABILITY_TELEPATHY;    playerItem = ITEM_NONE;           expectBypass = TRUE; }
    PARAMETRIZE { oppNormal = ABILITY_TELEPATHY;    oppPassive = ABILITY_MOLD_BREAKER; playerItem = ITEM_NONE;           expectBypass = TRUE; }
    PARAMETRIZE { oppNormal = ABILITY_TELEPATHY;    oppPassive = ABILITY_MOLD_BREAKER; playerItem = ITEM_ABILITY_SHIELD; expectBypass = FALSE; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_LEVITATE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, oppPassive);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(playerItem); Defense(100); HP(500); MaxHP(500); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(oppNormal); Attack(120); Defense(100); HP(500); MaxHP(500); Speed(100); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct AiCalcValues cv = { .move = MOVE_EARTHQUAKE, .weather = B_WEATHER_NONE, .terrain = B_TERRAIN_NONE };
        uq4_12_t eff;
        s32 dmg;

        // Reveal player's passive Levitate (and Ability Shield when held) and verify Ground effectiveness/damage + ability sanitization.
        CustomPassive_MarkBattlerRevealed(playerId);
        if (playerItem == ITEM_ABILITY_SHIELD)
            RecordItemEffectBattle(playerId, HOLD_EFFECT_ABILITY_SHIELD);
        SetAiLogicDataForTurn(gAiLogicData);
        eff = AI_GetMoveEffectiveness(MOVE_EARTHQUAKE, oppId, playerId);
        dmg = AI_CalcDamage(&cv, oppId, playerId).median;

        if (expectBypass)
        {
            EXPECT_EQ(AI_GetMoldBreakerSanitizedAbility(oppId, gAiLogicData->abilities[oppId], ABILITY_LEVITATE, gAiLogicData->holdEffects[playerId], MOVE_EARTHQUAKE), ABILITY_NONE);
            EXPECT_EQ(eff, UQ_4_12(1.0));
            EXPECT_GT(dmg, 0);
        }
        else
        {
            EXPECT_EQ(AI_GetMoldBreakerSanitizedAbility(oppId, gAiLogicData->abilities[oppId], ABILITY_LEVITATE, gAiLogicData->holdEffects[playerId], MOVE_EARTHQUAKE), ABILITY_LEVITATE);
            EXPECT_EQ(eff, UQ_4_12(0.0));
            EXPECT_EQ(dmg, 0);
        }

        // Swap player's revealed passive to Sturdy at full HP and verify CanEndureHit().
        CustomPassive_SetBattlerPassiveForTest(playerId, ABILITY_STURDY);
        CustomPassive_MarkBattlerRevealed(playerId);
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CanEndureHit(oppId, playerId, MOVE_EARTHQUAKE), !expectBypass);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 simulated switch-in resolves benched Sunkern Drought and Pikachu Electric Surge without mutating live state")
{
    enum Ability playerAbility;

    PARAMETRIZE { playerAbility = ABILITY_TELEPATHY; }
    PARAMETRIZE { playerAbility = ABILITY_NEUTRALIZING_GAS; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_LEVITATE);
        PLAYER(SPECIES_WEEZING) { Ability(playerAbility); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SUNKERN) { Ability(ABILITY_CHLOROPHYLL); Item(ITEM_NONE); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_PIKACHU) { Ability(ABILITY_STATIC); Item(ITEM_ABILITY_SHIELD); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        enum Ability expectedLeadPassive = (playerAbility == ABILITY_NEUTRALIZING_GAS) ? ABILITY_NONE : ABILITY_LEVITATE;
        struct BattlePokemon savedMon = gBattleMons[oppId];

        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), expectedLeadPassive);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), expectedLeadPassive);

        // Save lead state and enter simulated switch-in mode for opponent slot.
        SaveBattlerData(oppId);
        CustomPassive_AiSetSimulatedMode(oppId, TRUE);

        // Candidate 1: benched Sunkern (passive Drought, no Ability Shield -> suppressed by NGas).
        PokemonToBattleMon(&gParties[B_TRAINER_OPPONENT_A][1], &gBattleMons[oppId]);
        SetBattlerAiData(oppId, gAiLogicData);
        if (playerAbility == ABILITY_NEUTRALIZING_GAS)
        {
            EXPECT_EQ(CustomPassive_AiGetPassive(oppId), ABILITY_NONE);
            EXPECT_EQ(AI_GetSwitchinWeather(oppId), B_WEATHER_NONE);
        }
        else
        {
            EXPECT_EQ(CustomPassive_AiGetPassive(oppId), ABILITY_DROUGHT);
            EXPECT_EQ(AI_GetSwitchinWeather(oppId), B_WEATHER_SUN_NORMAL);
        }

        // Candidate 2: benched Pikachu (passive Electric Surge + Ability Shield -> active even under NGas).
        PokemonToBattleMon(&gParties[B_TRAINER_OPPONENT_A][2], &gBattleMons[oppId]);
        SetBattlerAiData(oppId, gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), ABILITY_ELECTRIC_SURGE);
        EXPECT_EQ(AI_GetSwitchinTerrain(oppId), B_TERRAIN_ELECTRIC);

        // Exit simulated mode and restore lead battler; live passive state must remain untouched.
        CustomPassive_AiSetSimulatedMode(oppId, FALSE);
        gBattleMons[oppId] = savedMon;
        RestoreBattlerData(oppId);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), expectedLeadPassive);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), expectedLeadPassive);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomPassive C-2 follow-up Normal Corrosion with Passive Poison Point poisons Steel contact attacker")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_POISON_POINT);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CORROSION); Speed(50); }
        OPPONENT(SPECIES_REGISTEEL) { Ability(ABILITY_LIGHT_METAL); HP(400); MaxHP(400); Speed(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_TACKLE, WITH_RNG(RNG_POISON_POINT, TRUE)); MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        ABILITY_POPUP(player, ABILITY_POISON_POINT);
        NOT ABILITY_POPUP(player, ABILITY_CORROSION);
        STATUS_ICON(opponent, poison: TRUE);
    } THEN {
        EXPECT_EQ(opponent->status1, STATUS1_POISON);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 Fix 1 Mold Breaker and Mycelium Might AI queries never reveal passive or mutate gBattleHistory")
{
    enum Ability oppPassive;
    enum Move testMove;

    PARAMETRIZE { oppPassive = ABILITY_MOLD_BREAKER; testMove = MOVE_EARTHQUAKE; }
    PARAMETRIZE { oppPassive = ABILITY_MYCELIUM_MIGHT; testMove = MOVE_WILL_O_WISP; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_LEVITATE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Defense(100); HP(500); MaxHP(500); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(120); Defense(100); HP(500); MaxHP(500); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_RATTATA) { Ability(ABILITY_RUN_AWAY); Moves(MOVE_EARTHQUAKE, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct BattlePokemon savedMon = gBattleMons[oppId];
        struct AiCalcValues cv = { .move = testMove, .weather = B_WEATHER_NONE, .terrain = B_TERRAIN_NONE };

        // Live-slot unrevealed Mold Breaker / Mycelium Might passive on opponent.
        CustomPassive_MarkBattlerRevealed(playerId);
        CustomPassive_SetBattlerPassiveForTest(oppId, oppPassive);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);

        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), oppPassive);
        EXPECT_EQ(DoesBattlerIgnoreAbilityChecks(oppId, gAiLogicData->abilities[oppId], testMove), TRUE);
        EXPECT_EQ(AI_GetMoldBreakerSanitizedAbility(oppId, gAiLogicData->abilities[oppId], ABILITY_LEVITATE, gAiLogicData->holdEffects[playerId], testMove), ABILITY_NONE);
        (void)Ai_IsPriorityBlocked(oppId, playerId, MOVE_QUICK_ATTACK, gAiLogicData);
        (void)AI_GetMoveEffectiveness(testMove, oppId, playerId);
        (void)AI_CalcDamage(&cv, oppId, playerId);

        // Neither opponent reveal bit nor gBattleHistory->abilities[oppId] may be mutated.
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);

        // Simulated switch-in with benched Rattata (curated passive Mold Breaker) must also never record.
        SaveBattlerData(oppId);
        CustomPassive_AiSetSimulatedMode(oppId, TRUE);
        PokemonToBattleMon(&gParties[B_TRAINER_OPPONENT_A][1], &gBattleMons[oppId]);
        SetBattlerAiData(oppId, gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), ABILITY_MOLD_BREAKER);
        EXPECT_EQ(DoesBattlerIgnoreAbilityChecks(oppId, gAiLogicData->abilities[oppId], MOVE_EARTHQUAKE), TRUE);
        EXPECT_EQ(AI_GetMoldBreakerSanitizedAbility(oppId, gAiLogicData->abilities[oppId], ABILITY_LEVITATE, gAiLogicData->holdEffects[playerId], MOVE_EARTHQUAKE), ABILITY_NONE);
        (void)AI_CalcDamage(&cv, oppId, playerId);
        EXPECT_EQ(CustomPassive_IsBattlerRevealed(oppId), FALSE);
        EXPECT_EQ(gBattleHistory->abilities[oppId], ABILITY_NONE);

        CustomPassive_AiSetSimulatedMode(oppId, FALSE);
        gBattleMons[oppId] = savedMon;
        RestoreBattlerData(oppId);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 Fix 2 AI Prankster queries never mutate pranksterElevated and Dark target blocks in CanTargetBlockPranksterMove")
{
    enum Ability oppNormal;
    enum Ability oppPassive;
    bool32 expectPranksterBlock;

    PARAMETRIZE { oppNormal = ABILITY_TELEPATHY; oppPassive = ABILITY_TELEPATHY; expectPranksterBlock = FALSE; }
    PARAMETRIZE { oppNormal = ABILITY_PRANKSTER; oppPassive = ABILITY_TELEPATHY; expectPranksterBlock = TRUE; }
    PARAMETRIZE { oppNormal = ABILITY_TELEPATHY; oppPassive = ABILITY_PRANKSTER; expectPranksterBlock = TRUE; }

    GIVEN {
        WITH_CONFIG(B_PRANKSTER_DARK_TYPES, GEN_7);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, oppPassive);
        PLAYER(SPECIES_UMBREON) { Ability(ABILITY_SYNCHRONIZE); Speed(150); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(oppNormal); Speed(100); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct DamageContext ctx = {0};

        SetAiLogicDataForTurn(gAiLogicData);
        gProtectStructs[oppId].pranksterElevated = 0;

        // AI priority queries in both PASSIVE_QUERY_NONE and PASSIVE_QUERY_AI must not set pranksterElevated.
        (void)GetBattleMovePriorityInternal(oppId, gAiLogicData->abilities[oppId], MOVE_WILL_O_WISP, PASSIVE_QUERY_NONE);
        EXPECT_EQ((u32)gProtectStructs[oppId].pranksterElevated, 0u);
        (void)GetBattleMovePriorityInternal(oppId, gAiLogicData->abilities[oppId], MOVE_WILL_O_WISP, PASSIVE_QUERY_AI);
        EXPECT_EQ((u32)gProtectStructs[oppId].pranksterElevated, 0u);
        (void)AI_WhoStrikesFirst(oppId, playerId, MOVE_WILL_O_WISP, MOVE_TACKLE, CONSIDER_PRIORITY);
        EXPECT_EQ((u32)gProtectStructs[oppId].pranksterElevated, 0u);

        // Dark-type Prankster immunity in AI DamageContext must work with pranksterElevated == 0.
        ctx.aiCalc = TRUE;
        ctx.battlerAtk = oppId;
        ctx.battlerDef = playerId;
        ctx.move = ctx.chosenMove = ctx.baseMove = MOVE_WILL_O_WISP;
        ctx.moveType = TYPE_FIRE;
        ctx.abilities[oppId] = gAiLogicData->abilities[oppId];
        ctx.abilities[playerId] = gAiLogicData->abilities[playerId];
        ctx.holdEffects[oppId] = gAiLogicData->holdEffects[oppId];
        ctx.holdEffects[playerId] = gAiLogicData->holdEffects[playerId];
        AI_PopulateDamageContextPassives(&ctx, gAiLogicData, oppId, MOVE_WILL_O_WISP);

        EXPECT_EQ(CanTargetBlockPranksterMove(&ctx, 1), expectPranksterBlock);
        EXPECT_EQ(AI_CanMoveBeBlockedByTarget(&ctx), expectPranksterBlock);
        EXPECT_EQ((u32)gProtectStructs[oppId].pranksterElevated, 0u);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 Fix 3 ABILITY_OMNISCIENCE sees unrevealed passives while fair-play GetQueryHoldEffect hides unrevealed player items without mutating globals")
{
    u64 aiFlags;
    enum Item playerItem;
    enum HoldEffect expectedHoldEffect;

    PARAMETRIZE { aiFlags = AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT; playerItem = ITEM_AIR_BALLOON; expectedHoldEffect = HOLD_EFFECT_AIR_BALLOON; }
    PARAMETRIZE { aiFlags = AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT; playerItem = ITEM_IRON_BALL; expectedHoldEffect = HOLD_EFFECT_IRON_BALL; }
    PARAMETRIZE { aiFlags = AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT; playerItem = ITEM_UTILITY_UMBRELLA; expectedHoldEffect = HOLD_EFFECT_UTILITY_UMBRELLA; }
    PARAMETRIZE { aiFlags = AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_ABILITY_OMNISCIENCE; playerItem = ITEM_IRON_BALL; expectedHoldEffect = HOLD_EFFECT_IRON_BALL; }

    GIVEN {
        AI_FLAGS(aiFlags);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_LEVITATE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(playerItem); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_PIKACHU) { Ability(ABILITY_STATIC); Item(ITEM_ABILITY_SHIELD); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct BattlePokemon savedMon = gBattleMons[oppId];

        // Ensure item is unrecorded when verifying unrevealed fair-play concealment (Air Balloon announces on switch-in).
        gAiPartyData->mons[GetBattlerSide(playerId)][gBattlerPartyIndexes[playerId]].holdEffect = HOLD_EFFECT_NONE;
        SetAiLogicDataForTurn(gAiLogicData);

        // AI_FLAG_ABILITY_OMNISCIENCE sees unrevealed player passive; non-omniscient AI conceals it.
        if (aiFlags & AI_FLAG_ABILITY_OMNISCIENCE)
        {
            EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, gAiLogicData->abilities[playerId]), ABILITY_LEVITATE);
            EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_LEVITATE);
        }
        else
        {
            EXPECT_EQ(AI_DecideKnownPassiveForTurn(playerId, gAiLogicData->abilities[playerId]), ABILITY_NONE);
            EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_NONE);
        }

        // Unrevealed player items stay hidden in PASSIVE_QUERY_AI and never mutate gPotentialItemEffectBattler.
        gPotentialItemEffectBattler = B_BATTLER_3;
        EXPECT_EQ(CustomPassive_GetQueryHoldEffect(playerId, gAiLogicData->abilities[playerId], PASSIVE_QUERY_AI), HOLD_EFFECT_NONE);
        EXPECT_EQ(gPotentialItemEffectBattler, B_BATTLER_3);

        // Once observed, PASSIVE_QUERY_AI returns it cleanly without mutating gPotentialItemEffectBattler.
        RecordItemEffectBattle(playerId, expectedHoldEffect);
        SetAiLogicDataForTurn(gAiLogicData);
        gPotentialItemEffectBattler = B_BATTLER_3;
        EXPECT_EQ(CustomPassive_GetQueryHoldEffect(playerId, gAiLogicData->abilities[playerId], PASSIVE_QUERY_AI), expectedHoldEffect);
        EXPECT_EQ(gPotentialItemEffectBattler, B_BATTLER_3);

        // Simulated switch-in resolves Ability Shield cleanly even when notOnField == TRUE and never mutates gPotentialItemEffectBattler.
        SaveBattlerData(oppId);
        CustomPassive_AiSetSimulatedMode(oppId, TRUE);
        PokemonToBattleMon(&gParties[B_TRAINER_OPPONENT_A][1], &gBattleMons[oppId]);
        gBattleStruct->battlerState[oppId].notOnField = TRUE;
        gBattleMons[playerId].ability = ABILITY_NEUTRALIZING_GAS;
        gPotentialItemEffectBattler = B_BATTLER_3;
        EXPECT_EQ(AI_DecideKnownPassiveForTurn(oppId, ABILITY_STATIC), ABILITY_ELECTRIC_SURGE);
        EXPECT_EQ(gPotentialItemEffectBattler, B_BATTLER_3);
        gBattleStruct->battlerState[oppId].notOnField = FALSE;
        CustomPassive_AiSetSimulatedMode(oppId, FALSE);
        gBattleMons[oppId] = savedMon;
        RestoreBattlerData(oppId);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 Fix 4 nested SaveBattlerData and RestoreBattlerData during simulated switch-in preserve simulated passive and outer restore")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_LEVITATE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Defense(100); HP(500); MaxHP(500); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SUNKERN) { Ability(ABILITY_CHLOROPHYLL); Moves(MOVE_EMBER, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct BattlePokemon savedMon = gBattleMons[oppId];
        uq4_12_t eff = UQ_4_12(1.0);

        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), ABILITY_LEVITATE);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_LEVITATE);

        // Outer switch-in saves lead state, enters simulated mode, and populates benched Sunkern (passive Drought).
        SaveBattlerData(oppId);
        CustomPassive_AiSetSimulatedMode(oppId, TRUE);
        PokemonToBattleMon(&gParties[B_TRAINER_OPPONENT_A][1], &gBattleMons[oppId]);
        SetBattlerAiData(oppId, gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), ABILITY_DROUGHT);

        // Inner helpers invoking nested SaveBattlerData / RestoreBattlerData must NOT clobber simulated passive or outer snapshot.
        (void)AI_GetMoveEffectiveness(MOVE_EMBER, oppId, playerId);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), ABILITY_DROUGHT);
        (void)AI_CalcDamageSaveBattlers(MOVE_EMBER, oppId, playerId, &eff, GIMMICK_NONE, GIMMICK_NONE);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), ABILITY_DROUGHT);

        // Outer exit & restore cleanly restores lead Wobbuffet's passive without mutating live battle state.
        CustomPassive_AiSetSimulatedMode(oppId, FALSE);
        gBattleMons[oppId] = savedMon;
        RestoreBattlerData(oppId);
        EXPECT_EQ(CustomPassive_AiGetPassive(oppId), ABILITY_LEVITATE);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(oppId), ABILITY_LEVITATE);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassive AI C-3 Fix 5 CanSetNonVolatileStatusInternal sanitizes passive Immunity, Sweet Veil, and Flower Veil under Mold Breaker without mutating globals")
{
    enum Ability oppPassive;
    enum Item playerItem;
    bool32 expectStatusAllowed;

    PARAMETRIZE { oppPassive = ABILITY_TELEPATHY;    playerItem = ITEM_NONE;           expectStatusAllowed = FALSE; }
    PARAMETRIZE { oppPassive = ABILITY_MOLD_BREAKER; playerItem = ITEM_NONE;           expectStatusAllowed = TRUE; }
    PARAMETRIZE { oppPassive = ABILITY_MOLD_BREAKER; playerItem = ITEM_ABILITY_SHIELD; expectStatusAllowed = FALSE; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_IMMUNITY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_SWEET_VEIL);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_3, ABILITY_TELEPATHY);
        PLAYER(SPECIES_CHIKORITA) { Ability(ABILITY_OVERGROW); Item(playerItem); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(playerItem); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_CELEBRATE); MOVE(playerRight, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId pLeft = BattlerIdFromMon(playerLeft);
        enum BattlerId pRight = BattlerIdFromMon(playerRight);
        enum BattlerId oLeft = BattlerIdFromMon(opponentLeft);
        struct BattleHistory savedHistory;

        // Setup: reveal player passives (and Ability Shield if held) and assign opponent's passive.
        CustomPassive_MarkBattlerRevealed(pLeft);
        CustomPassive_MarkBattlerRevealed(pRight);
        if (playerItem == ITEM_ABILITY_SHIELD)
        {
            RecordItemEffectBattle(pLeft, HOLD_EFFECT_ABILITY_SHIELD);
            RecordItemEffectBattle(pRight, HOLD_EFFECT_ABILITY_SHIELD);
        }
        CustomPassive_SetBattlerPassiveForTest(oLeft, oppPassive);
        SetAiLogicDataForTurn(gAiLogicData);
        savedHistory = *gBattleHistory;

        // 1. Target passive Immunity vs Poison on pure-Grass Chikorita.
        gBattlerAbility = B_BATTLER_3;
        EXPECT_EQ(CanSetNonVolatileStatusInternal(oLeft, pLeft, gAiLogicData->abilities[oLeft], gAiLogicData->abilities[pLeft], MOVE_EFFECT_POISON, RUN_SCRIPT, PASSIVE_QUERY_AI), expectStatusAllowed);
        EXPECT_EQ(gBattlerAbility, B_BATTLER_3);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(memcmp(gBattleHistory, &savedHistory, sizeof(savedHistory)), 0);

        // 2. Partner passive Sweet Veil vs Sleep.
        gBattlerAbility = B_BATTLER_3;
        EXPECT_EQ(CanSetNonVolatileStatusInternal(oLeft, pLeft, gAiLogicData->abilities[oLeft], gAiLogicData->abilities[pLeft], MOVE_EFFECT_SLEEP, RUN_SCRIPT, PASSIVE_QUERY_AI), expectStatusAllowed);
        EXPECT_EQ(gBattlerAbility, B_BATTLER_3);

        // 3. Partner passive Flower Veil vs Burn on Grass target.
        CustomPassive_SetBattlerPassiveForTest(pRight, ABILITY_FLOWER_VEIL);
        CustomPassive_MarkBattlerRevealed(pRight);
        SetAiLogicDataForTurn(gAiLogicData);
        gBattlerAbility = B_BATTLER_3;
        EXPECT_EQ(CanSetNonVolatileStatusInternal(oLeft, pLeft, gAiLogicData->abilities[oLeft], gAiLogicData->abilities[pLeft], MOVE_EFFECT_BURN, RUN_SCRIPT, PASSIVE_QUERY_AI), expectStatusAllowed);
        EXPECT_EQ(gBattlerAbility, B_BATTLER_3);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(memcmp(gBattleHistory, &savedHistory, sizeof(savedHistory)), 0);

        // 4. PASSIVE_QUERY_NONE must also be strictly read-only across status, contact, Shield Dust, and Uproar checks.
        gBattlerAbility = B_BATTLER_3;
        gBattleScripting.battler = B_BATTLER_3;
        (void)CanSetNonVolatileStatusInternal(oLeft, pLeft, ABILITY_TELEPATHY, ABILITY_IMMUNITY, MOVE_EFFECT_POISON, RUN_SCRIPT, PASSIVE_QUERY_NONE);
        (void)IsMoveMakingContactInternal(oLeft, pLeft, ABILITY_LONG_REACH, HOLD_EFFECT_PUNCHING_GLOVE, MOVE_MACH_PUNCH, PASSIVE_QUERY_NONE);
        (void)IsMoveEffectBlockedByTargetInternal(pLeft, ABILITY_SHIELD_DUST, PASSIVE_QUERY_NONE);
        gBattleMons[oLeft].volatiles.uproarTurns = 2;
        (void)UproarWakeUpCheckInternal(pLeft, ABILITY_TELEPATHY, PASSIVE_QUERY_NONE);
        gBattleMons[oLeft].volatiles.uproarTurns = 0;
        EXPECT_EQ(gBattlerAbility, B_BATTLER_3);
        EXPECT_EQ(gBattleScripting.battler, B_BATTLER_3);
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        EXPECT_EQ(memcmp(gBattleHistory, &savedHistory, sizeof(savedHistory)), 0);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 Final Fix 1 Ability Shield blocks Sunsteel Strike against normal and revealed passive abilities")
{
    enum Item playerItem;
    bool32 expectProtected;

    PARAMETRIZE { playerItem = ITEM_ABILITY_SHIELD; expectProtected = TRUE; }
    PARAMETRIZE { playerItem = ITEM_NONE;           expectProtected = FALSE; }

    GIVEN {
        ASSUME(MoveIgnoresTargetAbility(MOVE_SUNSTEEL_STRIKE));
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_WATER_ABSORB);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_LEVITATE); Item(playerItem); Defense(100); HP(500); MaxHP(500); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(100); Defense(100); HP(500); MaxHP(500); Moves(MOVE_SUNSTEEL_STRIKE, MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);
        struct AiCalcValues cv = { .move = MOVE_SUNSTEEL_STRIKE, .weather = B_WEATHER_NONE, .terrain = B_TERRAIN_NONE };
        struct SimulatedDamage dmg;

        RecordAbilityBattle(playerId, ABILITY_LEVITATE);
        CustomPassive_MarkBattlerRevealed(playerId);
        if (playerItem == ITEM_ABILITY_SHIELD)
            RecordItemEffectBattle(playerId, HOLD_EFFECT_ABILITY_SHIELD);
        SetAiLogicDataForTurn(gAiLogicData);

        // Ability Shield must protect both normal Levitate and revealed passive Water Absorb from Sunsteel Strike.
        EXPECT_EQ(AI_GetMoldBreakerSanitizedAbility(oppId, gAiLogicData->abilities[oppId], ABILITY_LEVITATE, gAiLogicData->holdEffects[playerId], MOVE_SUNSTEEL_STRIKE),
                  expectProtected ? ABILITY_LEVITATE : ABILITY_NONE);
        EXPECT_EQ(AI_HasSanitizedAbility(oppId, playerId, MOVE_SUNSTEEL_STRIKE, ABILITY_LEVITATE), expectProtected);
        EXPECT_EQ(AI_HasSanitizedAbility(oppId, playerId, MOVE_SUNSTEEL_STRIKE, ABILITY_WATER_ABSORB), expectProtected);

        // AI_CalcDamage must honor Ability Shield over Sunsteel Strike for both normal and passive Wonder Guard.
        gAiLogicData->abilities[playerId] = ABILITY_WONDER_GUARD;
        CustomPassive_AiSetBattlerPassive(playerId, ABILITY_NONE);
        dmg = AI_CalcDamage(&cv, oppId, playerId);
        if (expectProtected)
            EXPECT_EQ(dmg.median, 0);
        else
            EXPECT_GT(dmg.median, 0);

        gAiLogicData->abilities[playerId] = ABILITY_TELEPATHY;
        CustomPassive_AiSetBattlerPassive(playerId, ABILITY_WONDER_GUARD);
        dmg = AI_CalcDamage(&cv, oppId, playerId);
        if (expectProtected)
            EXPECT_EQ(dmg.median, 0);
        else
            EXPECT_GT(dmg.median, 0);

        SetAiLogicDataForTurn(gAiLogicData);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomPassive AI C-3 Final Fix 2 AiResolveSimulatedPassive does not leak unrevealed live Neutralizing Gas during active AI turn")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_SUNKERN) { Ability(ABILITY_CHLOROPHYLL); Item(ITEM_NONE); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        enum BattlerId oppId = BattlerIdFromMon(opponent);

        // Inject unrevealed live passive Neutralizing Gas on player; gAiLogicData conceals it.
        CustomPassive_SetBattlerPassiveForTest(playerId, ABILITY_NEUTRALIZING_GAS);
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT(gAiLogicData != NULL);
        EXPECT_EQ(CustomPassive_GetObservedBattlerPassive(playerId), ABILITY_NONE);
        EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_NONE);
        EXPECT_EQ(CustomPassive_GetBattlerPassiveInternal(playerId, TRUE, FALSE), ABILITY_NEUTRALIZING_GAS);

        // Simulated switch-in must NOT fall through to live sPassiveBattle and suppress Sunkern's Drought.
        EXPECT_EQ(CustomPassive_AiResolveSimulatedPassive(oppId, SPECIES_SUNKERN, ABILITY_CHLOROPHYLL, HOLD_EFFECT_NONE), ABILITY_DROUGHT);

        // Once publicly revealed into AI state, Neutralizing Gas suppresses Sunkern's simulated Drought.
        CustomPassive_MarkBattlerRevealed(playerId);
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_NEUTRALIZING_GAS);
        EXPECT_EQ(CustomPassive_AiResolveSimulatedPassive(oppId, SPECIES_SUNKERN, ABILITY_CHLOROPHYLL, HOLD_EFFECT_NONE), ABILITY_NONE);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_DOUBLE_BATTLE_TEST("CustomPassive AI C-3 Final Fix 3 IsUnnerveBlockedInternal PASSIVE_QUERY_AI ignores fainted foe with passive Unnerve in Doubles")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_UNNERVE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_2, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_3, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); HP(100); MaxHP(100); Moves(MOVE_CELEBRATE); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); HP(100); MaxHP(100); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(ITEM_SITRUS_BERRY); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_CELEBRATE); MOVE(playerRight, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId pLeft = BattlerIdFromMon(playerLeft);
        enum BattlerId oLeft = BattlerIdFromMon(opponentLeft);
        u16 savedHp = gBattleMons[pLeft].hp;

        CustomPassive_MarkBattlerRevealed(pLeft);
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(pLeft), ABILITY_UNNERVE);
        EXPECT_EQ(IsUnnerveBlockedInternal(oLeft, ITEM_SITRUS_BERRY, PASSIVE_QUERY_AI), TRUE);

        // Fainted foe must not block AI Berry checks even if cached turn AI data still holds passive or normal Unnerve.
        gBattleMons[pLeft].hp = 0;
        EXPECT_EQ(IsBattlerAlive(pLeft), FALSE);
        EXPECT_EQ(IsUnnerveBlockedInternal(oLeft, ITEM_SITRUS_BERRY, PASSIVE_QUERY_AI), FALSE);
        gAiLogicData->abilities[pLeft] = ABILITY_UNNERVE;
        EXPECT_EQ(IsUnnerveBlockedInternal(oLeft, ITEM_SITRUS_BERRY, PASSIVE_QUERY_AI), FALSE);

        gBattleMons[pLeft].hp = savedHp;
        SetAiLogicDataForTurn(gAiLogicData);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

#undef CustomPassive_SetEnabled

TEST("CustomPassive 6-bit National Dex EXP packing, 80:20 effective cost, and EXP table invariants")
{
    struct CustomSaveData *savedCustom = Alloc(sizeof(*savedCustom));
    struct Pokemon partyA[PARTY_SIZE];
    struct Pokemon partyB[PARTY_SIZE];
    u32 i;
    bool32 unlockedNow = FALSE;

    EXPECT(savedCustom != NULL);
    *savedCustom = gSaveBlock3Ptr->custom;
    CustomSave_InitDefaults();
    EXPECT_EQ(CustomPassive_IsAllUnlockedMode(), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ALL_UNLOCKED), FALSE);

    // 6-bit EXP packing at boundaries (Bulbasaur dex=1, Ivysaur dex=2, Terapagos dex=1024, Pecharunt dex=1025) without neighbor bleed.
    {
        u8 prevExp = 0u;
        u8 newExp = 0u;
        u8 req = CustomPassive_GetRequiredExp(SPECIES_BULBASAUR);

        EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_BULBASAUR), 0u);
        EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_IVYSAUR), 0u);
        EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_PECHARUNT), 0u);

        EXPECT_EQ(CustomPassive_AddSpeciesExp(SPECIES_BULBASAUR, 3u, &prevExp, &newExp, &unlockedNow), TRUE);
        EXPECT_EQ(prevExp, 0u);
        EXPECT_EQ(newExp, 3u);
        EXPECT_EQ(unlockedNow, FALSE);
        EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_IVYSAUR), 0u);

        // Crossing tier threshold triggers unlockedNow once; further EXP saturates cleanly at 63.
        EXPECT(req >= 4u && req <= 60u);
        EXPECT_EQ(CustomPassive_IsSpeciesUnlocked(SPECIES_BULBASAUR), FALSE);
        EXPECT_EQ(CustomPassive_AddSpeciesExp(SPECIES_BULBASAUR, req, &prevExp, &newExp, &unlockedNow), TRUE);
        EXPECT_EQ(unlockedNow, TRUE);
        EXPECT_EQ(CustomPassive_IsSpeciesUnlocked(SPECIES_BULBASAUR), TRUE);
        EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_IVYSAUR), 0u);

        // Second gain after already unlocked never re-fires unlockedNow and clamps at 63.
        EXPECT_EQ(CustomPassive_AddSpeciesExp(SPECIES_BULBASAUR, 63u, &prevExp, &newExp, &unlockedNow), TRUE);
        EXPECT_EQ(newExp, 63u);
        EXPECT_EQ(unlockedNow, FALSE);
        EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_IVYSAUR), 0u);
    }

    // Upper National Dex boundary (1024 & 1025) packs independently without corruption.
    CustomPassive_SetSpeciesExp(SPECIES_TERAPAGOS_NORMAL, 41u);
    CustomPassive_SetSpeciesExp(SPECIES_PECHARUNT, 55u);
    EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_TERAPAGOS_NORMAL), 41u);
    EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_PECHARUNT), 55u);
    EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_BULBASAUR), 63u);

    // Out-of-range/Egg species fail closed cleanly.
    EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_NONE), 0u);
    EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_EGG), 0u);
    EXPECT_EQ(CustomPassive_IsSpeciesUnlocked(SPECIES_NONE), FALSE);

    // 80:20 effective party cost: 5x F (cost 1.0 = 4q) + 1x EX (cost 10.0 = 40q) vs 6x F.
    memset(partyA, 0, sizeof(partyA));
    memset(partyB, 0, sizeof(partyB));
    for (i = 0; i < PARTY_SIZE; i++)
    {
        CreateMon(&partyA[i], SPECIES_MAGIKARP, 50, 0x100u + i, OTID_STRUCT_PLAYER_ID);
        CreateMon(&partyB[i], (i == 5u) ? SPECIES_ARCEUS_NORMAL : SPECIES_MAGIKARP, 50, 0x200u + i, OTID_STRUCT_PLAYER_ID);
    }
    EXPECT_GT(CustomPassive_CalcPartyEffCostX5(partyB, PARTY_SIZE),
              CustomPassive_CalcPartyEffCostX5(partyA, PARTY_SIZE));

    // EXP formula: anti-farm (diff <= -60 -> 0), even match Cauldron Lv.0..4 multQ {4, 5, 6, 8, 10} -> {2, 2, 3, 4, 5}.
    EXPECT_EQ(CustomPassive_CalcExpGain(200, 140, 4), 0u);
    EXPECT_EQ(CustomPassive_CalcExpGain(200, 140, 10), 0u);
    EXPECT_EQ(CustomPassive_CalcExpGain(100, 100, 4), 2u);
    EXPECT_EQ(CustomPassive_CalcExpGain(100, 100, 6), 3u);
    EXPECT_EQ(CustomPassive_CalcExpGain(100, 100, 8), 4u);
    EXPECT_EQ(CustomPassive_CalcExpGain(100, 100, 10), 5u);
    EXPECT_EQ(CustomPassive_CalcExpGain(100, 180, 4), 6u);
    EXPECT_EQ(CustomPassive_CalcExpGain(100, 180, 10), 15u);

    // Option All-Unlocked (bit 32) and Sandbox (bit 11) unlock every species without mutating stored EXP.
    EXPECT_EQ(CustomPassive_IsSpeciesUnlocked(SPECIES_RAICHU), FALSE);
    CustomPassive_SetAllUnlockedMode(TRUE);
    EXPECT_EQ(CustomPassive_IsSpeciesUnlocked(SPECIES_RAICHU), TRUE);
    EXPECT_EQ(CustomPassive_GetSpeciesExp(SPECIES_RAICHU), 0u);
    CustomPassive_SetAllUnlockedMode(FALSE);
    EXPECT_EQ(CustomPassive_IsSpeciesUnlocked(SPECIES_RAICHU), FALSE);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    EXPECT_EQ(CustomPassive_IsAllUnlockedMode(), TRUE);
    EXPECT_EQ(CustomPassive_IsSpeciesUnlocked(SPECIES_RAICHU), TRUE);

    gSaveBlock3Ptr->custom = *savedCustom;
    Free(savedCustom);
}

TEST("CustomPassive opponent Cauldron/Leader/Starview masks and locked vs unlocked battle gating")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct PassiveBattleFixture *fx = AllocZeroed(sizeof(*fx));
    struct Pokemon oppParty[PARTY_SIZE];
    u8 mask;

    EXPECT(fx != NULL);
    BeginPassiveBattleFixture(fx, FALSE);

    // Build heterogeneous opponent party: slot 0 = Magikarp (cheapest F), slots 1..4 = mid, slot 5 = Arceus (EX).
    memset(oppParty, 0, sizeof(oppParty));
    CreateMon(&oppParty[0], SPECIES_MAGIKARP, 50, 1, OTID_STRUCT_PLAYER_ID);
    CreateMon(&oppParty[1], SPECIES_BUTTERFREE, 50, 2, OTID_STRUCT_PLAYER_ID);
    CreateMon(&oppParty[2], SPECIES_RAICHU, 50, 3, OTID_STRUCT_PLAYER_ID);
    CreateMon(&oppParty[3], SPECIES_CHARIZARD, 50, 4, OTID_STRUCT_PLAYER_ID);
    CreateMon(&oppParty[4], SPECIES_GARCHOMP, 50, 5, OTID_STRUCT_PLAYER_ID);
    CreateMon(&oppParty[5], SPECIES_ARCEUS_NORMAL, 50, 6, OTID_STRUCT_PLAYER_ID);

    // Bit 29 OFF forces 0/6 everywhere, even Starview Master Leader at 350% (step 14).
    CustomPassive_SetEnabled(FALSE);
    EXPECT_EQ(CustomPassive_ComputeOppEligibleMask(oppParty, PARTY_SIZE, 14, TRUE, TRUE, TRUE), 0u);

    // Bit 29 ON (individual mode):
    CustomPassive_SetEnabled(TRUE);
    // Normal battle at <= 100% (step 0..4) -> 0/6.
    EXPECT_EQ(CustomPassive_ComputeOppEligibleMask(oppParty, PARTY_SIZE, 0, FALSE, FALSE, FALSE), 0u);
    EXPECT_EQ(CustomPassive_ComputeOppEligibleMask(oppParty, PARTY_SIZE, 4, FALSE, FALSE, FALSE), 0u);
    // Standard Leader at <= 100% -> cheapest 1 slot (Magikarp = bit 0).
    EXPECT_EQ(CustomPassive_ComputeOppEligibleMask(oppParty, PARTY_SIZE, 4, TRUE, FALSE, FALSE), (1u << 0));
    // Normal battle at 125% (step 5) -> min 1 cheapest guaranteed (bit 0 set, EX slot 5 excluded).
    mask = CustomPassive_ComputeOppEligibleMask(oppParty, PARTY_SIZE, 5, FALSE, FALSE, FALSE);
    EXPECT_NE(mask & (1u << 0), 0u);
    EXPECT_EQ(mask & (1u << 5), 0u);
    // 275%+ (step 11..14) -> all 6 ON.
    EXPECT_EQ(CustomPassive_ComputeOppEligibleMask(oppParty, PARTY_SIZE, 11, FALSE, FALSE, FALSE), 0x3Fu);
    // Starview Master Leader -> ALL 6 ON even at 0%!
    EXPECT_EQ(CustomPassive_ComputeOppEligibleMask(oppParty, PARTY_SIZE, 0, TRUE, TRUE, TRUE), 0x3Fu);

    // Locked player Raichu gets NO passive in battle; after unlocking Raichu by EXP, passive activates!
    SeedPartyAndBattleMon(B_TRAINER_PLAYER, PARTY_SLOT_0, B_BATTLER_0, SPECIES_RAICHU, 0x3333u, ITEM_NONE, ABILITY_STATIC);
    SeedPartyAndBattleMon(B_TRAINER_OPPONENT_A, PARTY_SLOT_0, B_BATTLER_1, SPECIES_GENGAR, 0x4444u, ITEM_NONE, ABILITY_CURSED_BODY);
    CustomPassive_SetBattleOppEligibleMask(0x00u, TRUE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_IsBattlerPassiveEligible(B_BATTLER_0), FALSE);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_1), ABILITY_NONE);
    EXPECT_EQ(CustomPassive_IsBattlerPassiveEligible(B_BATTLER_1), FALSE);

    // Unlock Raichu + enable enemy slot 0 in Colosseum mask -> both activate cleanly.
    CustomPassive_SetSpeciesExp(SPECIES_RAICHU, CustomPassive_GetRequiredExp(SPECIES_RAICHU));
    CustomPassive_SetBattleOppEligibleMask(0x01u, TRUE);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_0);
    CustomPassive_SyncBattlerFromBattleMon(B_BATTLER_1);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_0), ABILITY_MOTOR_DRIVE);
    EXPECT_EQ(CustomPassive_IsBattlerPassiveEligible(B_BATTLER_0), TRUE);
    EXPECT_EQ(CustomPassive_GetBattlerPassive(B_BATTLER_1), CustomPassive_GetSpeciesPassive(SPECIES_GENGAR));
    EXPECT_EQ(CustomPassive_IsBattlerPassiveEligible(B_BATTLER_1), TRUE);

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD && CUSTOM_BATTLE_HD_UI
    {
        struct CustomMgbaBattleHudPacket pkt5;
        struct CustomMgbaBattleUiPacket pkt8;
        CustomBattleHud_BuildPacket(&pkt5);
        CustomBattleUi_BuildPacket(&pkt8, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION);
        EXPECT_EQ(pkt5.passiveEligibleMask, (u8)(CUSTOM_MGBA_PASSIVE_ELIG_VALID | (1u << 0) | (1u << 2)));
        EXPECT_EQ(pkt8.passiveEligibleMask, (u8)(CUSTOM_MGBA_PASSIVE_ELIG_VALID | (1u << 0) | (1u << 2)));
    }
#endif

    CustomPassive_ClearBattleOppEligibleMask();
    EndPassiveBattleFixture(fx);
    Free(fx);
    gSaveBlock3Ptr->custom = savedCustom;
}

SINGLE_BATTLE_TEST("CustomPassive Partner Pikachu Wonder Skin caps status move accuracy at 50% when ON")
{
    bool32 enabled;
    u32 expectedAcc;
    PARAMETRIZE { enabled = FALSE; expectedAcc = 85; }
    PARAMETRIZE { enabled = TRUE;  expectedAcc = 50; }
    PASSES_RANDOMLY(expectedAcc, 100, RNG_ACCURACY);
    GIVEN {
        ASSUME(GetMoveAccuracy(MOVE_WILL_O_WISP) == 85);
        CustomSave_InitDefaults();
        CustomPassive_SetEnabled(enabled);
        CustomPassive_SetAllUnlockedMode(enabled);
        PLAYER(SPECIES_PIKACHU_STARTER) { Ability(ABILITY_STATIC); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Moves(MOVE_WILL_O_WISP); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_WILL_O_WISP); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_WILL_O_WISP, opponent);
        STATUS_ICON(player, burn: TRUE);
    } THEN {
        enum BattlerId playerId = BattlerIdFromMon(player);
        EXPECT_EQ(CustomPassive_GetBattlerPassive(playerId), enabled ? ABILITY_WONDER_SKIN : ABILITY_NONE);
        CustomPassive_SetAllUnlockedMode(FALSE);
        CustomPassive_SetEnabled(FALSE);
    }
}
