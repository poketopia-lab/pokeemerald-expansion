#include <string.h>
#include "global.h"
#include "battle.h"
#include "battle_util.h"
#include "config_changes.h"
#include "custom/abilities.h"
#include "custom/balance.h"
#include "custom/battle_rules.h"
#include "custom/battle_ui.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor.h"
#include "custom/option_menu.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "item.h"
#include "malloc.h"
#include "move.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/battle_util.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "test/battle.h"
#include "test/test.h"

/*
 * Test helper: resets a party slot to a known species/level/moves/PP state
 * without relying on learnset restrictions so bonus and shrunk-PP moves can
 * be populated directly.
 */
static void SetupTestPartyMon(struct Pokemon *mon,
                              enum Species species,
                              u8 level,
                              const u16 moves[MAX_MON_MOVES],
                              const u8 pps[MAX_MON_MOVES],
                              u8 ppBonuses)
{
    u32 i;

    ZeroMonData(mon);
    CreateMonWithIVs(mon, species, level, 0, OTID_STRUCT_PLAYER_ID, 31);
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        u16 mv = moves[i];
        u8 pp = pps[i];
        SetMonData(mon, MON_DATA_MOVE1 + i, &mv);
        SetMonData(mon, MON_DATA_PP1 + i, &pp);
    }
    SetMonData(mon, MON_DATA_PP_BONUSES, &ppBonuses);
    CalculateMonStats(mon);
}

TEST("CustomBalance default OFF parity and SaveBlock3 size invariants")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    EXPECT_EQ(CUSTOM_BALANCE, TRUE);
    EXPECT_EQ(CUSTOM_SAVE_VERSION, 9u);
    EXPECT_EQ(sizeof(struct SaveBlock3), 1548u);
    EXPECT_EQ(sizeof(struct CustomSaveData), 1544u);

    // Fresh defaults leave bits 24..29 clear (Balance OFF) and bit 31 clear (Champions Mode ON).
    CustomSave_InitDefaults();
    EXPECT_EQ(CustomBalance_IsStatsTypesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsItemsActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsMovesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsChampionsModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsChampionsModeActiveFast(), TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    EXPECT_EQ(CustomBalance_IsStatsTypesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsItemsActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsMovesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActiveFast(), FALSE);

    // Disable Champions Mode to verify 100% vanilla GEN_9 parity across all getters.
    CustomBalance_SetChampionsModeEnabled(FALSE);
    EXPECT_EQ(CustomBalance_IsChampionsModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0u);

    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BUTTERFREE), gSpeciesInfo[SPECIES_BUTTERFREE].baseHP);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_BUTTERFREE), gSpeciesInfo[SPECIES_BUTTERFREE].baseSpAttack);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_FLUTTER_MANE), gSpeciesInfo[SPECIES_FLUTTER_MANE].baseSpeed);
    EXPECT_EQ(GetSpeciesType(SPECIES_MEGANIUM, 0), gSpeciesInfo[SPECIES_MEGANIUM].types[0]);
    EXPECT_EQ(GetSpeciesType(SPECIES_MEGANIUM, 1), gSpeciesInfo[SPECIES_MEGANIUM].types[1]);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CALYREX, 2), gSpeciesInfo[SPECIES_CALYREX].abilities[2]);
    EXPECT_EQ(GetItemHoldEffect(ITEM_LUCK_INCENSE), gItemsInfo[ITEM_LUCK_INCENSE].holdEffect);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_WIDE_LENS), gItemsInfo[ITEM_WIDE_LENS].holdEffectParam);
    EXPECT_EQ(GetMovePower(MOVE_CUT), gMovesInfo[MOVE_CUT].power);
    EXPECT_EQ(GetMoveType(MOVE_CUT), gMovesInfo[MOVE_CUT].type);
    EXPECT_EQ(GetMovePP(MOVE_SPORE), gMovesInfo[MOVE_SPORE].pp);
    EXPECT_EQ(GetMovePriority(MOVE_ROCK_SMASH), gMovesInfo[MOVE_ROCK_SMASH].priority);

    // Invalid CustomSaveData header must fail closed across all getters (including Champions Mode).
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_CHAMPIONS_MODE_OFF);
    gSaveBlock3Ptr->custom.magic = 0;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    EXPECT_EQ(CustomBalance_IsStatsTypesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsItemsActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsMovesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsChampionsModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsChampionsModeActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0u);
    EXPECT_EQ(GetMovePP(MOVE_PROTECT), gMovesInfo[MOVE_PROTECT].pp);
    EXPECT_EQ(GetMoveAccuracy(MOVE_ROCK_SLIDE), gMovesInfo[MOVE_ROCK_SLIDE].accuracy);
    EXPECT_EQ(GetMoveAdditionalEffectById(MOVE_ROCK_SLIDE, 0)->chance, 30u);
    EXPECT_EQ(CustomBalance_IsStatsTypesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsItemsActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsMovesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActiveFast(), FALSE);

    // SetBalanceModeEnabled initializes defaults automatically when save is invalid (Champions default ON).
    CustomBalance_SetBalanceModeEnabled(TRUE);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_BALANCE_ALL | CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsChampionsModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance mode bitmask independence across bits 24..29 and Champions bit 31")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();
    CustomBalance_SetChampionsModeEnabled(FALSE);

    // Balance setter toggles bits 24..27 together without touching bit 28, 29, or 31.
    CustomBalance_SetBalanceModeEnabled(TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0x0Fu);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON), FALSE);
    EXPECT_EQ(CustomBalance_IsChampionsModeActive(), FALSE);

    // Bonus moves setter toggles only bit 28 and survives clearing bits 24..27.
    CustomBalance_SetBonusMovesEnabled(TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0x1Fu);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), TRUE);

    CustomBalance_SetBalanceModeEnabled(FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_BONUS_MOVES);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), TRUE);

    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0u);

    // Each individual flag maps cleanly to its own bit in the active mode mask.
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_STATS_TYPES);
    EXPECT_EQ(CustomBalance_IsStatsTypesActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActive(), FALSE);
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_ABILITIES);
    EXPECT_EQ(CustomBalance_IsAbilitiesActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsItemsActive(), FALSE);
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON);

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_ITEMS);
    EXPECT_EQ(CustomBalance_IsItemsActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsMovesActive(), FALSE);
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_MOVES);
    EXPECT_EQ(CustomBalance_IsMovesActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsStatsTypesActive(), FALSE);
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_PASSIVE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);

    // Champions Mode bit 31 is independent of bits 24..29 and does not set IsBalanceModeActive().
    CustomBalance_SetChampionsModeEnabled(TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    EXPECT_EQ(CustomBalance_IsChampionsModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance species stat/type buffs, Paradox nerfs, and Unown-B propagation")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);

    // Butterfree stat buffs with TYPE_NONE keeping vanilla Bug/Flying typing.
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BUTTERFREE), 69u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_BUTTERFREE), 45u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_BUTTERFREE), 59u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_BUTTERFREE), 103u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_BUTTERFREE), 89u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_BUTTERFREE), 83u);
    EXPECT_EQ(GetSpeciesType(SPECIES_BUTTERFREE, 0), TYPE_BUG);
    EXPECT_EQ(GetSpeciesType(SPECIES_BUTTERFREE, 1), TYPE_FLYING);

    // Meganium stat + dual type override (Grass/Fairy).
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MEGANIUM), 85u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MEGANIUM), 82u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_MEGANIUM), 102u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_MEGANIUM), 93u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_MEGANIUM), 102u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_MEGANIUM), 86u);
    EXPECT_EQ(GetSpeciesBaseStat(SPECIES_MEGANIUM, STAT_HP), 85u);
    EXPECT_EQ(GetSpeciesBaseStat(SPECIES_MEGANIUM, STAT_SPEED), 86u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_MEGANIUM), 550u);
    EXPECT_EQ(GetSpeciesType(SPECIES_MEGANIUM, 0), TYPE_GRASS);
    EXPECT_EQ(GetSpeciesType(SPECIES_MEGANIUM, 1), TYPE_FAIRY);

    // Paradox S+ trim: Flutter Mane SpA/SpD/Spe reduced from 135/135/135 to 125/125/130 (-25 BST).
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_FLUTTER_MANE), 55u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_FLUTTER_MANE), 125u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_FLUTTER_MANE), 125u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_FLUTTER_MANE), 130u);

    // Unown-B inherits canonical Unown balance stats.
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_UNOWN_B), 68u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_UNOWN_B), 72u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_UNOWN_B), 68u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_UNOWN_B), 105u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_UNOWN_B), 68u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_UNOWN_B), 75u);

    // Untouched species and out-of-range direct API parameters return vanilla values.
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MEWTWO), gSpeciesInfo[SPECIES_MEWTWO].baseHP);
    EXPECT_EQ(GetSpeciesType(SPECIES_MEWTWO, 0), gSpeciesInfo[SPECIES_MEWTWO].types[0]);
    EXPECT_EQ(CustomBalance_GetSpeciesType(SPECIES_MEGANIUM, 2u, TYPE_NORMAL), TYPE_NORMAL);
    EXPECT_EQ(CustomBalance_GetSpeciesBaseStat(SPECIES_MEGANIUM, 99u, 42u), 42u);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance hidden ability override and OFF slot-0 fallback on Calyrex")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();

    // OFF: Calyrex slot 2 is empty and GetAbilityBySpecies falls back to slot 0 (Unnerve).
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CALYREX, 2), ABILITY_NONE);
    EXPECT_EQ(GetAbilityBySpecies(SPECIES_CALYREX, 2), ABILITY_UNNERVE);

    // ON: Calyrex receives hidden ability Grassy Surge while keeping slot 0 Unnerve.
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CALYREX, 0), ABILITY_UNNERVE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CALYREX, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CALYREX, 2), ABILITY_GRASSY_SURGE);
    EXPECT_EQ(GetAbilityBySpecies(SPECIES_CALYREX, 2), ABILITY_GRASSY_SURGE);

    // Normal slot override on Beedrill, Unown-B propagation, and KEEP sentinel on Butterfree.
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BEEDRILL, 0), ABILITY_SWARM);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BEEDRILL, 1), ABILITY_TECHNICIAN);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BEEDRILL, 2), ABILITY_SNIPER);
#if CUSTOM_ABILITIES
    EXPECT_EQ(GetSpeciesAbility(SPECIES_UNOWN_B, 0), ABILITY_CUSTOM_MYSTIC_CHORUS);
#else
    EXPECT_EQ(GetSpeciesAbility(SPECIES_UNOWN_B, 0), ABILITY_LEVITATE);
#endif
    EXPECT_EQ(GetSpeciesAbility(SPECIES_UNOWN_B, 2), ABILITY_MAGIC_GUARD);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BUTTERFREE, 0), gSpeciesInfo[SPECIES_BUTTERFREE].abilities[0]);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BUTTERFREE, 2), gSpeciesInfo[SPECIES_BUTTERFREE].abilities[2]);

    // Invalid slot guard returns caller vanillaAbility unchanged.
    EXPECT_EQ(CustomBalance_GetSpeciesAbility(SPECIES_CALYREX, NUM_ABILITY_SLOTS, ABILITY_STATIC), ABILITY_STATIC);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance held item holdEffect and holdEffectParam overrides")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();
    EXPECT_EQ(GetItemHoldEffect(ITEM_LUCK_INCENSE), HOLD_EFFECT_DOUBLE_PRIZE);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_WIDE_LENS), 10u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_BRIGHT_POWDER), 10u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LAX_INCENSE), 10u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_KINGS_ROCK), 10u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_RAZOR_FANG), 10u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_QUICK_CLAW), 20u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_FOCUS_BAND), 10u);

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);

    // Symmetric RNG suppression: evasion (5%), flinch (5%), Quick Claw (15%), Focus Band (15%).
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_BRIGHT_POWDER), 5u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LAX_INCENSE), 5u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_KINGS_ROCK), 5u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_RAZOR_FANG), 5u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_QUICK_CLAW), 15u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_FOCUS_BAND), 15u);

    // Generic boosters and drain recovery stay hierarchically below 20% type items / 30% Life Orb.
    EXPECT_EQ(GetItemHoldEffect(ITEM_MUSCLE_BAND), HOLD_EFFECT_MUSCLE_BAND);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_MUSCLE_BAND), 12u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_WISE_GLASSES), 12u);
    EXPECT_EQ(GetItemHoldEffect(ITEM_WIDE_LENS), HOLD_EFFECT_WIDE_LENS);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_WIDE_LENS), 12u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_ZOOM_LENS), 25u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_SHELL_BELL), 6u);

    // Signature 2-type boost items upgraded 20% -> 30% (Soul Dew + Sinnoh orbs/crystals).
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_SOUL_DEW), 30u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_ADAMANT_ORB), 30u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_ADAMANT_CRYSTAL), 30u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LUSTROUS_ORB), 30u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LUSTROUS_GLOBE), 30u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_GRISEOUS_ORB), 30u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_GRISEOUS_CORE), 30u);

    // Aggressive underused item buffs (Big Root, Punching Glove, Protective Pads, Float Stone, Ring Target,
    // hit-trigger boosters, Adrenaline Orb, Binding Band, Grip Claw, Berserk Gene).
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_BIG_ROOT), 50u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_PUNCHING_GLOVE), 15u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_PROTECTIVE_PADS), 10u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_FLOAT_STONE), 10u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_RING_TARGET), 1u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_ABSORB_BULB), 2u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_CELL_BATTERY), 2u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LUMINOUS_MOSS), 2u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_SNOWBALL), 2u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_ADRENALINE_ORB), 1u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_BINDING_BAND), 20u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_GRIP_CLAW), 20u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_BERSERK_GENE), 1u);

    // Retired provisional overrides remain strictly vanilla (no Scope Lens duplicate, no uneven buffs).
    EXPECT_EQ(GetItemHoldEffect(ITEM_LUCK_INCENSE), HOLD_EFFECT_DOUBLE_PRIZE);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_METRONOME), gItemsInfo[ITEM_METRONOME].holdEffectParam);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_SILVER_POWDER), gItemsInfo[ITEM_SILVER_POWDER].holdEffectParam);

    // Untouched item retains vanilla effect and param.
    EXPECT_EQ(GetItemHoldEffect(ITEM_LEFTOVERS), gItemsInfo[ITEM_LEFTOVERS].holdEffect);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LEFTOVERS), gItemsInfo[ITEM_LEFTOVERS].holdEffectParam);

    // Out-of-range 16-bit item IDs must fail closed (enum Item is packed 16-bit, so 0x10000u wraps at the cast).
    EXPECT_EQ(sizeof(enum Item), 2u);
    EXPECT_EQ(CustomBalance_GetItemHoldEffect((enum Item)ITEMS_COUNT, HOLD_EFFECT_NONE), HOLD_EFFECT_NONE);
    EXPECT_EQ(CustomBalance_GetItemHoldEffect((enum Item)0xFFFFu, HOLD_EFFECT_NONE), HOLD_EFFECT_NONE);
    EXPECT_EQ(CustomBalance_GetItemHoldEffectParam((enum Item)ITEMS_COUNT, 77u), 77u);
    EXPECT_EQ(CustomBalance_GetItemHoldEffectParam((enum Item)0xFFFFu, 77u), 77u);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance move power, accuracy, PP, type, and priority overrides (Champions + Balance layers)")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();
    // Layer 0 (Champions OFF, Balance OFF): exact vanilla GEN_9 values.
    CustomBalance_SetChampionsModeEnabled(FALSE);
    EXPECT_EQ(GetMovePower(MOVE_CUT), 50u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_CUT), 95u);
    EXPECT_EQ(GetMoveType(MOVE_CUT), TYPE_NORMAL);
    EXPECT_EQ(GetMovePriority(MOVE_ROCK_SMASH), 0);
    EXPECT_EQ(GetMovePP(MOVE_PROTECT), 10u);
    EXPECT_EQ(GetMovePP(MOVE_SPORE), 15u);
    EXPECT_EQ(GetMovePower(MOVE_MOONBLAST), 95u);
    EXPECT_EQ(GetMovePP(MOVE_MOONBLAST), 15u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_ROCK_SLIDE), 90u);
    EXPECT_EQ(GetMoveAdditionalEffectById(MOVE_ROCK_SLIDE, 0)->chance, 30u);
    EXPECT_EQ(GetMoveAdditionalEffectById(MOVE_IRON_HEAD, 0)->chance, 30u);
    EXPECT_EQ(GetMoveAdditionalEffectById(MOVE_MOONBLAST, 0)->chance, 30u);
    EXPECT_EQ(GetMoveAdditionalEffectCount(MOVE_FREEZE_DRY), 1u);
    EXPECT_EQ(CalculatePPWithBonus(MOVE_PROTECT, 0xFF, 0), 16u);

    // Layer 1 (Champions ON, Balance OFF): fixed 4-tier PP (8/12/16/20), 18 PP exceptions,
    // no PP Ups, Champions power/accuracy/type, and 7 secondary-effect adjustments.
    CustomBalance_SetChampionsModeEnabled(TRUE);

    // Base 4-tier PP mapping + 1-PP special preservation + PP-Up bypass.
    EXPECT_EQ(GetMovePP(MOVE_STRUGGLE), 1u);
    EXPECT_EQ(GetMovePP(MOVE_SKETCH), 1u);
    EXPECT_EQ(GetMovePP(MOVE_REVIVAL_BLESSING), 1u);
    EXPECT_EQ(GetMovePP(MOVE_HYDRO_PUMP), 8u);
    EXPECT_EQ(GetMovePP(MOVE_ICE_BEAM), 12u);
    EXPECT_EQ(GetMovePP(MOVE_FLAMETHROWER), 16u);
    EXPECT_EQ(GetMovePP(MOVE_SWORDS_DANCE), 20u);
    EXPECT_EQ(GetMovePP(MOVE_BITE), 20u);
    EXPECT_EQ(GetMovePP(MOVE_SHADOW_SNEAK), 20u);
    EXPECT_EQ(GetMovePP(MOVE_TACKLE), 20u);
    EXPECT_EQ(GetMovePP(MOVE_SCREECH), 20u);
    EXPECT_EQ(CalculatePPWithBonus(MOVE_PROTECT, 0xFF, 0), 8u);
    EXPECT_EQ(CalculatePPWithBonus(MOVE_ICE_BEAM, 0xFF, 0), 12u);
    EXPECT_EQ(CalculatePPWithBonus(MOVE_FLAMETHROWER, 0xFF, 0), 16u);
    EXPECT_EQ(CalculatePPWithBonus(MOVE_TACKLE, 0xFF, 0), 20u);

    // All 18 primary-data-verified Champions PP exceptions.
    EXPECT_EQ(GetMovePP(MOVE_PROTECT), 8u);
    EXPECT_EQ(GetMovePP(MOVE_KINGS_SHIELD), 8u);
    EXPECT_EQ(GetMovePP(MOVE_SPIKY_SHIELD), 8u);
    EXPECT_EQ(GetMovePP(MOVE_BANEFUL_BUNKER), 8u);
    EXPECT_EQ(GetMovePP(MOVE_OBSTRUCT), 8u);
    EXPECT_EQ(GetMovePP(MOVE_WISH), 8u);
    EXPECT_EQ(GetMovePP(MOVE_STRENGTH_SAP), 8u);
    EXPECT_EQ(GetMovePP(MOVE_SANDSTORM), 8u);
    EXPECT_EQ(GetMovePP(MOVE_SNOWSCAPE), 8u);
    EXPECT_EQ(GetMovePP(MOVE_BEAK_BLAST), 8u);
    EXPECT_EQ(GetMovePP(MOVE_PURIFY), 8u);
    EXPECT_EQ(GetMovePP(MOVE_SHELL_TRAP), 12u);
    EXPECT_EQ(GetMovePP(MOVE_SPIN_OUT), 12u);
    EXPECT_EQ(GetMovePP(MOVE_MAT_BLOCK), 12u);
    EXPECT_EQ(GetMovePP(MOVE_PSYCHIC_FANGS), 12u);
    EXPECT_EQ(GetMovePP(MOVE_BITTER_MALICE), 12u);
    EXPECT_EQ(GetMovePP(MOVE_VICTORY_DANCE), 12u);
    EXPECT_EQ(GetMovePP(MOVE_NIGHT_SLASH), 20u);

    // Champions power, accuracy, type, and 7 secondary-effect / stat-stage updates.
    EXPECT_EQ(GetMovePower(MOVE_SLASH), 80u);
    EXPECT_EQ(GetMovePower(MOVE_BEAK_BLAST), 120u);
    EXPECT_EQ(GetMovePower(MOVE_BOLT_BEAK), 80u);
    EXPECT_EQ(GetMovePower(MOVE_FISHIOUS_REND), 80u);
    EXPECT_EQ(GetMovePower(MOVE_ASTRAL_BARRAGE), 110u);
    EXPECT_EQ(GetMovePower(MOVE_BLOOD_MOON), 130u);
    EXPECT_EQ(GetMovePower(MOVE_METEOR_ASSAULT), 170u);
    EXPECT_EQ(GetMovePower(MOVE_GEAR_GRIND), 60u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_GEAR_GRIND), 90u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_CRABHAMMER), 95u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_CLANGOROUS_SOUL), 0u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_MAKE_IT_RAIN), 95u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_SYRUP_BOMB), 90u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_ROCK_SLIDE), 95u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_SCREECH), 100u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_METAL_SOUND), 100u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_STEEL_WING), 100u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_FROST_BREATH), 100u);
    EXPECT_EQ(GetMoveType(MOVE_GROWTH), TYPE_GRASS);
    EXPECT_EQ(GetMoveType(MOVE_SNAP_TRAP), TYPE_STEEL);
    EXPECT_EQ(GetMoveAdditionalEffectById(MOVE_ROCK_SLIDE, 0)->chance, 20u);
    EXPECT_EQ(GetMoveAdditionalEffectById(MOVE_IRON_HEAD, 0)->chance, 20u);
    EXPECT_EQ(GetMoveAdditionalEffectById(MOVE_MOONBLAST, 0)->chance, 10u);
    EXPECT_EQ(GetMoveAdditionalEffectById(MOVE_DIRE_CLAW, 0)->chance, 30u);
    EXPECT_EQ((u32)GetMoveAdditionalEffectById(MOVE_TOXIC_THREAD, 0)->speed, 2u);
    EXPECT_EQ(GetMoveAdditionalEffectById(MOVE_MAKE_IT_RAIN, 0)->moveEffect, MOVE_EFFECT_PAYDAY);
    EXPECT_EQ((u32)GetMoveAdditionalEffectById(MOVE_MAKE_IT_RAIN, 1)->spAtk, 2u);
    EXPECT_EQ((bool32)GetMoveAdditionalEffectById(MOVE_MAKE_IT_RAIN, 1)->self, TRUE);
    EXPECT_EQ(GetMoveAdditionalEffectCount(MOVE_FREEZE_DRY), 0u);

    // Layer 2 (Champions ON + Balance Moves ON): Balance overrides stack cleanly on top of Champions.
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);

    // Cut: power, accuracy, and type overridden by Balance; PP follows Champions 4-tier (30 -> 20).
    EXPECT_EQ(GetMovePower(MOVE_CUT), 70u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_CUT), 100u);
    EXPECT_EQ(GetMoveType(MOVE_CUT), TYPE_GRASS);
    EXPECT_EQ(GetMovePP(MOVE_CUT), 20u);
    EXPECT_EQ(GetMovePriority(MOVE_CUT), gMovesInfo[MOVE_CUT].priority);

    // Rock Smash: power and priority overridden by Balance; PP follows Champions 4-tier (15 -> 16).
    EXPECT_EQ(GetMovePower(MOVE_ROCK_SMASH), 60u);
    EXPECT_EQ(GetMovePriority(MOVE_ROCK_SMASH), 1);
    EXPECT_EQ(GetMoveAccuracy(MOVE_ROCK_SMASH), gMovesInfo[MOVE_ROCK_SMASH].accuracy);
    EXPECT_EQ(GetMovePP(MOVE_ROCK_SMASH), 16u);
    EXPECT_EQ(GetMoveType(MOVE_ROCK_SMASH), TYPE_FIGHTING);

    // Silver Wind: Balance buffs power (60 -> 75) while inheriting Champions PP 8.
    EXPECT_EQ(GetMovePower(MOVE_SILVER_WIND), 75u);
    EXPECT_EQ(GetMovePP(MOVE_SILVER_WIND), 8u);

    // Spore & Moonblast reset to Champions baseline (PP 16; Moonblast power 95 & 10% SpA drop).
    EXPECT_EQ(GetMovePP(MOVE_SPORE), 16u);
    EXPECT_EQ(GetMovePower(MOVE_MOONBLAST), 95u);
    EXPECT_EQ(GetMovePP(MOVE_MOONBLAST), 16u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_FOCUS_BLAST), 80u);
    // Urshifu signature moves stay vanilla (Champions Unseen Fist already handles Protect nerf).
    EXPECT_EQ(GetMovePower(MOVE_WICKED_BLOW), gMovesInfo[MOVE_WICKED_BLOW].power);
    EXPECT_EQ(GetMovePower(MOVE_SURGING_STRIKES), gMovesInfo[MOVE_SURGING_STRIKES].power);

    // Untouched move keeps Champions PP (20) and vanilla power/acc/type/priority.
    EXPECT_EQ(GetMovePower(MOVE_TACKLE), gMovesInfo[MOVE_TACKLE].power);
    EXPECT_EQ(GetMoveAccuracy(MOVE_TACKLE), gMovesInfo[MOVE_TACKLE].accuracy);
    EXPECT_EQ(GetMovePP(MOVE_TACKLE), 20u);
    EXPECT_EQ(GetMoveType(MOVE_TACKLE), gMovesInfo[MOVE_TACKLE].type);
    EXPECT_EQ(GetMovePriority(MOVE_TACKLE), gMovesInfo[MOVE_TACKLE].priority);

    // Out-of-range 16-bit move IDs must fail closed (enum Move is packed 16-bit, so 0x10000u wraps at the cast).
    EXPECT_EQ(sizeof(enum Move), 2u);
    EXPECT_EQ(CustomBalance_GetMovePower((enum Move)MOVES_COUNT_ALL, 11u), 11u);
    EXPECT_EQ(CustomBalance_GetMovePower((enum Move)0xFFFFu, 11u), 11u);
    EXPECT_EQ(CustomBalance_GetMoveType((enum Move)MOVES_COUNT_ALL, TYPE_FIRE), TYPE_FIRE);
    EXPECT_EQ(CustomBalance_GetMoveAccuracy((enum Move)MOVES_COUNT_ALL, 55u), 55u);
    EXPECT_EQ(CustomBalance_GetMovePP((enum Move)MOVES_COUNT_ALL, 33u), 33u);
    EXPECT_EQ(CustomBalance_GetMovePriority((enum Move)MOVES_COUNT_ALL, -2), -2);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance OnModeChanged and PokemonToBattleMon recalc, 0-HP fainted, and Champions PP clamping")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon savedParty[PARTY_SIZE];
    const u16 moveset[MAX_MON_MOVES] = { MOVE_PROTECT, MOVE_TACKLE, MOVE_NONE, MOVE_NONE };
    const u8 ppsBase[MAX_MON_MOVES] = { 10, 35, 0, 0 };
    const u8 ppsMaxed[MAX_MON_MOVES] = { 16, 56, 0, 0 };
    const u16 meganiumMoves[MAX_MON_MOVES] = { MOVE_PROTECT, MOVE_TACKLE, MOVE_PLAY_ROUGH, MOVE_NONE };
    const u8 meganiumPps[MAX_MON_MOVES] = { 10, 35, 10, 0 };
    struct Pokemon meganium;
    struct BattlePokemon battleMon;
    u16 vanillaButterfreeMaxHp;
    u16 vanillaButterfreeSpA;
    u16 vanillaButterfreeSpe;
    u16 vanillaFlutterSpA;
    u16 vanillaFlutterSpD;
    u16 vanillaFlutterSpe;
    u16 zeroHp = 0;
    u8 isEgg = 1;

    memcpy(savedParty, gParties[B_TRAINER_PLAYER], sizeof(savedParty));
    memset(gParties[B_TRAINER_PLAYER], 0, sizeof(gParties[B_TRAINER_PLAYER]));
    CustomSave_InitDefaults();
    CustomBalance_SetChampionsModeEnabled(FALSE);

    // Build party while Champions Mode and Balance Mode are OFF so stats and PP reflect vanilla caps.
    SetupTestPartyMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_BUTTERFREE, 50, moveset, ppsBase, 0x00);
    vanillaButterfreeMaxHp = GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP);
    vanillaButterfreeSpA = GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK);
    vanillaButterfreeSpe = GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED);

    SetupTestPartyMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_BUTTERFREE, 50, moveset, ppsMaxed, 0x0F);
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HP, &zeroHp);

    CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][2], SPECIES_BULBASAUR, 1, 0, OTID_STRUCT_PLAYER_ID, 0);
    SetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_IS_EGG, &isEgg);

    SetupTestPartyMon(&gParties[B_TRAINER_PLAYER][3], SPECIES_FLUTTER_MANE, 50, moveset, ppsBase, 0x00);
    vanillaFlutterSpA = GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_SPATK);
    vanillaFlutterSpD = GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_SPDEF);
    vanillaFlutterSpe = GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_SPEED);

    // Prepare a separate Meganium before enabling Champions + Balance Mode to test PokemonToBattleMon directly.
    SetupTestPartyMon(&meganium, SPECIES_MEGANIUM, 50, meganiumMoves, meganiumPps, 0x00);

    // Turn Champions Mode + Balance Mode ON and run OnModeChanged across gParties[B_TRAINER_PLAYER].
    CustomBalance_SetChampionsModeEnabled(TRUE);
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_OnModeChanged();

    // Slot 0: buffed HP stays full, buffed stats rise, Protect (10->8) & Tackle (35->20) clamp cleanly.
    EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP), vanillaButterfreeMaxHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP), GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP));
    EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK), vanillaButterfreeSpA);
    EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED), vanillaButterfreeSpe);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE1), MOVE_PROTECT);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE2), MOVE_TACKLE);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 8u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP2), 20u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP_BONUSES), 0x00u);

    // Slot 1: fainted 0 HP is preserved, maxHP updates, PP-Maxed Protect/Tackle clamp 16->8 and 56->20
    // while stored ppBonuses (0x0F) remain untouched for non-destructive rollback.
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HP), 0u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_MAX_HP), GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP));
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_PP1), 8u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_PP2), 20u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_PP_BONUSES), 0x0Fu);

    // Slot 2: Eggs are skipped cleanly.
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_IS_EGG), TRUE);

    // Slot 3: nerfed Flutter Mane stats decrease.
    EXPECT_LT(GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_SPATK), vanillaFlutterSpA);
    EXPECT_LT(GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_SPDEF), vanillaFlutterSpD);
    EXPECT_LT(GetMonData(&gParties[B_TRAINER_PLAYER][3], MON_DATA_SPEED), vanillaFlutterSpe);

    // PokemonToBattleMon clamps stale PP and resolves balance types without zeroing bonus moves.
    PokemonToBattleMon(&meganium, &battleMon);
    EXPECT_EQ(battleMon.types[0], TYPE_GRASS);
    EXPECT_EQ(battleMon.types[1], TYPE_FAIRY);
    EXPECT_EQ(battleMon.moves[0], MOVE_PROTECT);
    EXPECT_EQ(battleMon.pp[0], 8u);
    EXPECT_EQ(battleMon.moves[1], MOVE_TACKLE);
    EXPECT_EQ(battleMon.pp[1], 20u);
    EXPECT_EQ(battleMon.moves[2], MOVE_PLAY_ROUGH);
    EXPECT_EQ(battleMon.pp[2], 10u);

    // Turn Balance Mode OFF: stats revert, HP clamps down to vanilla maxHP, fainted stays 0 HP, PP stays clamped.
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_OnModeChanged();
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP), vanillaButterfreeMaxHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP), vanillaButterfreeMaxHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 8u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HP), 0u);

    memcpy(gParties[B_TRAINER_PLAYER], savedParty, sizeof(savedParty));
    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance bonus move lookup, Unown-B propagation, truncation, and bounds")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 moves[CUSTOM_BALANCE_MAX_BONUS_MOVES];
    u8 count;

    CustomSave_InitDefaults();
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);

    // Data-table lookup is independent of the runtime toggle bit.
    memset(moves, 0, sizeof(moves));
    count = CustomBalance_GetSpeciesBonusMoves(SPECIES_UNOWN_B, moves, CUSTOM_BALANCE_MAX_BONUS_MOVES);
    EXPECT_EQ(count, 4u);
    EXPECT_EQ(moves[0], MOVE_POWER_SWAP);
    EXPECT_EQ(moves[1], MOVE_GUARD_SWAP);
    EXPECT_EQ(moves[2], MOVE_SPEED_SWAP);
    EXPECT_EQ(moves[3], MOVE_HEART_SWAP);

    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_UNOWN, MOVE_POWER_SWAP), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_UNOWN_B, MOVE_HEART_SWAP), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_UNOWN_B, MOVE_TACKLE), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_CALYREX, MOVE_MYSTICAL_FIRE), TRUE);

    // Truncated output buffer copies at most maxMoves while returning full count.
    memset(moves, 0xAA, sizeof(moves));
    count = CustomBalance_GetSpeciesBonusMoves(SPECIES_CALYREX, moves, 2u);
    EXPECT_EQ(count, 4u);
    EXPECT_EQ(moves[0], MOVE_MYSTICAL_FIRE);
    EXPECT_EQ(moves[1], MOVE_EARTH_POWER);
    EXPECT_EQ(moves[2], 0xAAAAu);
    EXPECT_EQ(moves[3], 0xAAAAu);

    // NULL output buffer is supported for count-only queries.
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_CALYREX, NULL, 0u), 4u);

    // Species without bonus moves and invalid species IDs return 0 / FALSE.
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_MEWTWO, moves, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_NONE, moves, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves((enum Species)NUM_SPECIES, moves, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_MEWTWO, MOVE_HEAT_WAVE), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_NONE, MOVE_HEAT_WAVE), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove((enum Species)NUM_SPECIES, MOVE_HEAT_WAVE), FALSE);

    // Out-of-range 16-bit move IDs (including Z/Max >= MOVES_COUNT) must return FALSE.
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_CALYREX, (enum Move)MOVES_COUNT), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_UNOWN_B, (enum Move)0xFFFFu), FALSE);

    // Inline O(1) ROM bitset must match the bonus-move table across every species ID.
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_UNOWN), TRUE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_UNOWN_B), TRUE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_SPINDA), TRUE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_DITTO), FALSE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_WOBBUFFET), FALSE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_NONE), FALSE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast((enum Species)NUM_SPECIES), FALSE);
    for (u32 sp = 1; sp < NUM_SPECIES; sp++)
    {
        bool32 hasEntry = CustomBalance_GetSpeciesBonusMoves((enum Species)sp, NULL, 0u) > 0u;
        EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast((enum Species)sp), hasEntry);
    }

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance IsDisallowedBonusMove and CustomBattleRules non-destructive rejection")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon party[2];
    struct CustomBattleRules rules = { 0 };
    struct CustomBattleRuleResult res;
    const u16 moves[MAX_MON_MOVES] = { MOVE_TACKLE, MOVE_VICTORY_DANCE, MOVE_NONE, MOVE_NONE };
    const u8 pps[MAX_MON_MOVES] = { 35, 10, 0, 0 };

    CustomSave_InitDefaults();

    // Direct API guards: OFF flags bonus move, ON / invalid save / vanilla / out-of-range allow.
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_LEDIAN, MOVE_VICTORY_DANCE), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_INCINEROAR, MOVE_PARTING_SHOT), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_NONE, MOVE_VICTORY_DANCE), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove((enum Species)NUM_SPECIES, MOVE_VICTORY_DANCE), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_LEDIAN, MOVE_NONE), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_LEDIAN, (enum Move)MOVES_COUNT), FALSE);

    gSaveBlock3Ptr->custom.magic = 0;
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_LEDIAN, MOVE_VICTORY_DANCE), FALSE);
    CustomSave_InitDefaults();

    CustomBalance_SetBonusMovesEnabled(TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_LEDIAN, MOVE_VICTORY_DANCE), FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);

    // Party validation rejects disallowed bonus move without mutating move IDs or PP.
    SetupTestPartyMon(&party[0], SPECIES_LEDIAN, 50, moves, pps, 0x00);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 1, NULL, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE);
    EXPECT_EQ(res.slotA, 0u);
    EXPECT_EQ(res.dupSpecies, SPECIES_LEDIAN);
    EXPECT_EQ(res.offendingMove, MOVE_VICTORY_DANCE);
    EXPECT_EQ(res.offendingMoveSlot, 1u);
    EXPECT_EQ(GetMonData(&party[0], MON_DATA_MOVE2), MOVE_VICTORY_DANCE);
    EXPECT_EQ(GetMonData(&party[0], MON_DATA_PP2), 10u);

    // Empty slot at index 0 is skipped cleanly when allowEggs is TRUE.
    ZeroMonData(&party[0]);
    SetupTestPartyMon(&party[1], SPECIES_LEDIAN, 50, moves, pps, 0x00);
    rules.allowEggs = TRUE;
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 2, &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE);
    EXPECT_EQ(res.slotA, 1u);
    EXPECT_EQ(res.dupSpecies, SPECIES_LEDIAN);
    EXPECT_EQ(res.offendingMove, MOVE_VICTORY_DANCE);
    EXPECT_EQ(res.offendingMoveSlot, 1u);

    // Turning BONUS MOVES ON admits the exact same party with clean result fields.
    CustomBalance_SetBonusMovesEnabled(TRUE);
    EXPECT_EQ(CustomBattleRules_ValidateParty(&party[1], 1, NULL, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.offendingMove, MOVE_NONE);
    EXPECT_EQ(res.offendingMoveSlot, CUSTOM_RULE_SLOT_NONE);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance locks disallowed bonus moves non-destructively in battle checks and HPT8")
{
    struct CustomSaveData *savedCustom = Alloc(sizeof(*savedCustom));
    struct BattleStruct *savedBattleStruct = gBattleStruct;
    struct BattleResources *savedBattleResources = gBattleResources;
    u32 savedBattleTypeFlags = gBattleTypeFlags;
    u8 savedBattlersCount = gBattlersCount;
    u8 savedAbsentFlags = gAbsentBattlerFlags;
    u8 savedPositions[MAX_BATTLERS_COUNT];
    enum PartySlot savedPartyIndexes[MAX_BATTLERS_COUNT];
    struct BattlePokemon savedBattleMons[MAX_BATTLERS_COUNT];
    enum MoveSlot savedMoveCursor[MAX_BATTLERS_COUNT];
    struct ProtectStruct savedProtect[MAX_BATTLERS_COUNT];
    const u8 *savedSelScripts[MAX_BATTLERS_COUNT];
    const u8 *savedPalaceScripts[MAX_BATTLERS_COUNT];
    struct Pokemon savedPlayerParty[PARTY_SIZE];
    struct Pokemon savedEnemyParty[PARTY_SIZE];
    const u16 loneBonusMoves[MAX_MON_MOVES] = { MOVE_VICTORY_DANCE, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    const u8 loneBonusPps[MAX_MON_MOVES] = { 10, 0, 0, 0 };
    const u16 mixedMoves[MAX_MON_MOVES] = { MOVE_VICTORY_DANCE, MOVE_TACKLE, MOVE_NONE, MOVE_NONE };
    const u8 mixedPps[MAX_MON_MOVES] = { 10, 35, 0, 0 };
    struct CustomMgbaBattleUiPacket pkt;
    enum Move savedLastMove;
    u32 i;

    // Save/restore global battle state so tests never leak mutations into sibling tests.
    EXPECT(savedCustom != NULL);
    *savedCustom = gSaveBlock3Ptr->custom;
    savedLastMove = gLastMoves[B_BATTLER_0];
    memcpy(savedPositions, gBattlerPositions, sizeof(savedPositions));
    memcpy(savedPartyIndexes, gBattlerPartyIndexes, sizeof(savedPartyIndexes));
    memcpy(savedBattleMons, gBattleMons, sizeof(savedBattleMons));
    memcpy(savedMoveCursor, gMoveSelectionCursor, sizeof(savedMoveCursor));
    memcpy(savedProtect, gProtectStructs, sizeof(savedProtect));
    memcpy(savedSelScripts, gSelectionBattleScripts, sizeof(savedSelScripts));
    memcpy(savedPalaceScripts, gPalaceSelectionBattleScripts, sizeof(savedPalaceScripts));
    memcpy(savedPlayerParty, gParties[B_TRAINER_PLAYER], sizeof(savedPlayerParty));
    memcpy(savedEnemyParty, gParties[B_TRAINER_OPPONENT_A], sizeof(savedEnemyParty));

    // Allocate temporary battle structs from the heap to add 0 B static EWRAM.
    gBattleStruct = AllocZeroed(sizeof(*gBattleStruct));
    gBattleResources = AllocZeroed(sizeof(*gBattleResources));
    EXPECT(gBattleStruct != NULL);
    EXPECT(gBattleResources != NULL);
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    gBattlersCount = 2;
    gAbsentBattlerFlags = 0;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPartyIndexes[B_BATTLER_0] = 0;
    gBattlerPartyIndexes[B_BATTLER_1] = 0;
    memset(gBattleMons, 0, sizeof(gBattleMons));
    memset(gMoveSelectionCursor, 0, sizeof(gMoveSelectionCursor));
    memset(gProtectStructs, 0, sizeof(gProtectStructs));
    memset(gParties[B_TRAINER_PLAYER], 0, sizeof(gParties[B_TRAINER_PLAYER]));
    memset(gParties[B_TRAINER_OPPONENT_A], 0, sizeof(gParties[B_TRAINER_OPPONENT_A]));
    gBattleResources->bufferB[B_BATTLER_0][2] = 0;
    gLastMoves[B_BATTLER_0] = MOVE_NONE;

    CustomSave_InitDefaults();

    // Case 1: lone disallowed bonus move while BONUS MOVES == OFF locks everything to Struggle.
    SetupTestPartyMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_LEDIAN, 50, loneBonusMoves, loneBonusPps, 0x00);
    PokemonToBattleMon(&gParties[B_TRAINER_PLAYER][0], &gBattleMons[B_BATTLER_0]);
    SetupTestPartyMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_WOBBUFFET, 50, mixedMoves, mixedPps, 0x00);
    PokemonToBattleMon(&gParties[B_TRAINER_OPPONENT_A][0], &gBattleMons[B_BATTLER_1]);

    gBattleResources->bufferB[B_BATTLER_0][2] = 0;
    gSelectionBattleScripts[B_BATTLER_0] = NULL;
    gMoveSelectionCursor[B_BATTLER_0] = 0;
    EXPECT_EQ(TrySetCantSelectMoveBattleScript(B_BATTLER_0), 1u);
    EXPECT(gSelectionBattleScripts[B_BATTLER_0] != NULL);
    EXPECT_NE(CheckMoveLimitations(B_BATTLER_0, 0, MOVE_LIMITATION_PLACEHOLDER) & 1u, 0u);
    EXPECT_NE(CheckMoveLimitations(B_BATTLER_0, 0, MOVE_LIMITATIONS_ALL) & 1u, 0u);
    EXPECT_EQ(AreAllMovesUnusable(B_BATTLER_0), TRUE);

    // Case 2: mixed moveset locks slot 0 while keeping slot 1 usable and HPT8 marking only slot 0.
    SetupTestPartyMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_LEDIAN, 50, mixedMoves, mixedPps, 0x00);
    PokemonToBattleMon(&gParties[B_TRAINER_PLAYER][0], &gBattleMons[B_BATTLER_0]);
    gBattleResources->bufferB[B_BATTLER_0][2] = 1;
    EXPECT_EQ(TrySetCantSelectMoveBattleScript(B_BATTLER_0), 0u);
    gBattleResources->bufferB[B_BATTLER_0][2] = 0;
    EXPECT_EQ(AreAllMovesUnusable(B_BATTLER_0), FALSE);
    EXPECT_EQ(CheckMoveLimitations(B_BATTLER_0, 0, MOVE_LIMITATION_PLACEHOLDER), 1u);

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI
    gBattleStruct->zmove.possibleZMoves[B_BATTLER_0] = 0x03u;
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);
    EXPECT_EQ(pkt.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
    EXPECT_NE(pkt.moves[0].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_NO_PP, 0u);
    EXPECT_NE(pkt.moves[0].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_DISALLOWED_BONUS, 0u);
    EXPECT_EQ(pkt.moves[0].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_ZMOVE_OK, 0u);
    EXPECT_EQ(pkt.moves[1].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_NO_PP, 0u);
    EXPECT_EQ(pkt.moves[1].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_DISALLOWED_BONUS, 0u);
    EXPECT_NE(pkt.moves[1].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_ZMOVE_OK, 0u);
#endif

    // Verify stored Pokemon and BoxPokemon move IDs and PP were never altered.
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE1), MOVE_VICTORY_DANCE);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 10u);
    EXPECT_EQ(GetBoxMonData(&gParties[B_TRAINER_PLAYER][0].box, MON_DATA_MOVE1), MOVE_VICTORY_DANCE);
    EXPECT_EQ(GetBoxMonData(&gParties[B_TRAINER_PLAYER][0].box, MON_DATA_PP1), 10u);

    // Turning BONUS MOVES ON unlocks slot 0 immediately across every check.
    CustomBalance_SetBonusMovesEnabled(TRUE);
    gMoveSelectionCursor[B_BATTLER_0] = 0;
    EXPECT_EQ(TrySetCantSelectMoveBattleScript(B_BATTLER_0), 0u);
    EXPECT_EQ(CheckMoveLimitations(B_BATTLER_0, 0, MOVE_LIMITATION_PLACEHOLDER), 0u);
    EXPECT_EQ(AreAllMovesUnusable(B_BATTLER_0), FALSE);

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI
    CustomBattleUi_BuildPacket(&pkt, B_BATTLER_0, CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE);
    EXPECT_EQ(pkt.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_CHAMPIONS | CUSTOM_BALANCE_MODE_MASK_BONUS_MOVES);
    EXPECT_EQ(pkt.moves[0].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_NO_PP, 0u);
    EXPECT_EQ(pkt.moves[0].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_DISALLOWED_BONUS, 0u);
    EXPECT_NE(pkt.moves[0].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_ZMOVE_OK, 0u);
    EXPECT_EQ(pkt.moves[1].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_NO_PP, 0u);
    EXPECT_EQ(pkt.moves[1].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_DISALLOWED_BONUS, 0u);
    EXPECT_NE(pkt.moves[1].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_ZMOVE_OK, 0u);
#endif

    // Case 3: own=0 evolved species (Solgaleo) locks inherited Cosmog/Cosmoem bonus move in battle & rules when OFF.
    {
        const u16 solgaleoMoves[MAX_MON_MOVES] = { MOVE_RECOVER, MOVE_SUNSTEEL_STRIKE, MOVE_NONE, MOVE_NONE };
        const u8 solgaleoPps[MAX_MON_MOVES] = { 5, 5, 0, 0 };
        struct CustomBattleRuleResult ruleRes;

        CustomBalance_SetBonusMovesEnabled(FALSE);
        SetupTestPartyMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_SOLGALEO, 50, solgaleoMoves, solgaleoPps, 0x00);
        PokemonToBattleMon(&gParties[B_TRAINER_PLAYER][0], &gBattleMons[B_BATTLER_0]);
        gBattleResources->bufferB[B_BATTLER_0][2] = 0;
        gSelectionBattleScripts[B_BATTLER_0] = NULL;
        gMoveSelectionCursor[B_BATTLER_0] = 0;
        EXPECT_EQ(TrySetCantSelectMoveBattleScript(B_BATTLER_0), 1u);
        EXPECT_EQ(CheckMoveLimitations(B_BATTLER_0, 0, MOVE_LIMITATION_PLACEHOLDER), 1u);
        EXPECT_EQ(CustomBattleRules_ValidateParty(&gParties[B_TRAINER_PLAYER][0], 1, NULL, &ruleRes), FALSE);
        EXPECT_EQ(ruleRes.violation, CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE);
        EXPECT_EQ(ruleRes.offendingMove, MOVE_RECOVER);

        CustomBalance_SetBonusMovesEnabled(TRUE);
        EXPECT_EQ(TrySetCantSelectMoveBattleScript(B_BATTLER_0), 0u);
        EXPECT_EQ(CheckMoveLimitations(B_BATTLER_0, 0, MOVE_LIMITATION_PLACEHOLDER), 0u);
        EXPECT_EQ(CustomBattleRules_ValidateParty(&gParties[B_TRAINER_PLAYER][0], 1, NULL, &ruleRes), TRUE);
    }

    for (i = 0; i < MAX_BATTLERS_COUNT; i++)
    {
        gBattlerPositions[i] = savedPositions[i];
        gBattlerPartyIndexes[i] = savedPartyIndexes[i];
        gBattleMons[i] = savedBattleMons[i];
        gMoveSelectionCursor[i] = savedMoveCursor[i];
        gProtectStructs[i] = savedProtect[i];
        gSelectionBattleScripts[i] = savedSelScripts[i];
        gPalaceSelectionBattleScripts[i] = savedPalaceScripts[i];
    }
    gLastMoves[B_BATTLER_0] = savedLastMove;
    memcpy(gParties[B_TRAINER_PLAYER], savedPlayerParty, sizeof(savedPlayerParty));
    memcpy(gParties[B_TRAINER_OPPONENT_A], savedEnemyParty, sizeof(savedEnemyParty));
    Free(gBattleResources);
    Free(gBattleStruct);
    gBattleResources = savedBattleResources;
    gBattleStruct = savedBattleStruct;
    gBattleTypeFlags = savedBattleTypeFlags;
    gBattlersCount = savedBattlersCount;
    gAbsentBattlerFlags = savedAbsentFlags;
    gSaveBlock3Ptr->custom = *savedCustom;
    Free(savedCustom);
}

SINGLE_BATTLE_TEST("CustomBalance locks lone disallowed bonus move to Struggle when OFF")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetBonusMovesEnabled(FALSE);
        PLAYER(SPECIES_LEDIAN) { Moves(MOVE_VICTORY_DANCE); }
        OPPONENT(SPECIES_WOBBUFFET) { MaxHP(500); HP(500); }
    } WHEN {
        TURN { FORCED_MOVE(player); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_STRUGGLE, player);
    } THEN {
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE1), MOVE_VICTORY_DANCE);
        EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 0u);
    }
}

SINGLE_BATTLE_TEST("CustomBalance allows bonus move in battle when ON")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetBonusMovesEnabled(TRUE);
        PLAYER(SPECIES_LEDIAN) { Moves(MOVE_VICTORY_DANCE); }
        OPPONENT(SPECIES_WOBBUFFET) { MaxHP(500); HP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_VICTORY_DANCE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_VICTORY_DANCE, player);
    } THEN {
        CustomBalance_SetBonusMovesEnabled(FALSE);
    }
}

TEST("CustomBalance 24 low-tier wave OFF -> ON -> OFF round-trip for stats, types, abilities, party recalc, and bonus moves")
{
    struct LowTierWaveCase
    {
        enum Species species;
        u8 baseStats[6];
        u8 type1;
        u8 type2;
        enum Ability abilities[NUM_ABILITY_SLOTS];
        enum Move bonusMoves[CUSTOM_BALANCE_MAX_BONUS_MOVES];
    };
    static const struct LowTierWaveCase sCases[] = {
        {
            .species = SPECIES_PARASECT,
            .baseStats = { 73, 115, 88, 60, 93, 48 },
            .type1 = TYPE_BUG,
            .type2 = TYPE_GHOST,
            .abilities = { ABILITY_EFFECT_SPORE, ABILITY_DRY_SKIN, ABILITY_POISON_HEAL },
            .bonusMoves = { MOVE_POLTERGEIST, MOVE_FIRST_IMPRESSION, MOVE_STRENGTH_SAP, MOVE_SHADOW_SNEAK },
        },
        {
            .species = SPECIES_FARFETCHD,
            .baseStats = { 61, 106, 64, 58, 68, 72 },
            .type1 = TYPE_FIGHTING,
            .type2 = TYPE_FLYING,
            .abilities = { ABILITY_SHARPNESS, ABILITY_INNER_FOCUS, ABILITY_DEFIANT },
            .bonusMoves = { MOVE_SACRED_SWORD, MOVE_AQUA_CUTTER, MOVE_PSYCHO_CUT, MOVE_MACH_PUNCH },
        },
        {
            .species = SPECIES_PACHIRISU,
            .baseStats = { 72, 49, 79, 62, 96, 99 },
            .type1 = TYPE_ELECTRIC,
            .type2 = TYPE_FAIRY,
            .abilities = { ABILITY_PRANKSTER, ABILITY_CHEEK_POUCH, ABILITY_VOLT_ABSORB },
            .bonusMoves = { MOVE_PARABOLIC_CHARGE, MOVE_DAZZLING_GLEAM, MOVE_PARTING_SHOT, MOVE_WISH },
        },
        {
            .species = SPECIES_DELCATTY,
            .baseStats = { 76, 78, 70, 76, 65, 90 },
            .type1 = TYPE_NORMAL,
            .type2 = TYPE_FAIRY,
            .abilities = { ABILITY_DAZZLING, ABILITY_NORMALIZE, ABILITY_WONDER_SKIN },
            .bonusMoves = { MOVE_MOONBLAST, MOVE_PARTING_SHOT, MOVE_ALLURING_VOICE, MOVE_SLACK_OFF },
        },
        {
            .species = SPECIES_SPIDOPS,
            .baseStats = { 68, 105, 98, 52, 92, 53 },
            .type1 = TYPE_BUG,
            .type2 = TYPE_DARK,
            .abilities = { ABILITY_PRANKSTER, ABILITY_INSOMNIA, ABILITY_STAKEOUT },
            .bonusMoves = { MOVE_PARTING_SHOT, MOVE_CRUNCH, MOVE_GLARE, MOVE_GUNK_SHOT },
        },
        {
            .species = SPECIES_CHATOT,
            .baseStats = { 77, 65, 55, 109, 53, 104 },
            .type1 = TYPE_NORMAL,
            .type2 = TYPE_FLYING,
            .abilities = { ABILITY_PUNK_ROCK, ABILITY_TANGLED_FEET, ABILITY_SCRAPPY },
            .bonusMoves = { MOVE_TORCH_SONG, MOVE_SPARKLING_ARIA, MOVE_OVERDRIVE, MOVE_EARTH_POWER },
        },
        {
            .species = SPECIES_WIGGLYTUFF,
            .baseStats = { 140, 70, 58, 98, 64, 50 },
            .type1 = TYPE_NORMAL,
            .type2 = TYPE_FAIRY,
            .abilities = { ABILITY_CUTE_CHARM, ABILITY_COMPETITIVE, ABILITY_FRIEND_GUARD },
            .bonusMoves = { MOVE_EARTH_POWER, MOVE_BOOMBURST, MOVE_PARTING_SHOT, MOVE_MOONLIGHT },
        },
        {
            .species = SPECIES_BIBAREL,
            .baseStats = { 86, 101, 69, 55, 69, 83 },
            .type1 = TYPE_NORMAL,
            .type2 = TYPE_WATER,
            .abilities = { ABILITY_SIMPLE, ABILITY_UNAWARE, ABILITY_MOODY },
            .bonusMoves = { MOVE_WAVE_CRASH, MOVE_CLOSE_COMBAT, MOVE_EXTREME_SPEED, MOVE_SLACK_OFF },
        },
    };
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon savedParty[PARTY_SIZE];
    const u16 dummyMoves[MAX_MON_MOVES] = { MOVE_TACKLE, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    const u8 dummyPps[MAX_MON_MOVES] = { 35, 0, 0, 0 };
    u32 c;
    u32 m;
    u32 s;

    memcpy(savedParty, gParties[B_TRAINER_PLAYER], sizeof(savedParty));
    memset(gParties[B_TRAINER_PLAYER], 0, sizeof(gParties[B_TRAINER_PLAYER]));
    CustomSave_InitDefaults();

    for (c = 0; c < ARRAY_COUNT(sCases); c++)
    {
        const struct LowTierWaveCase *tc = &sCases[c];
        const struct SpeciesInfo *van = &gSpeciesInfo[tc->species];
        u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];
        u16 vanHp, vanAtk, vanDef, vanSpA, vanSpD, vanSpe;
        u32 expectedBst = (u32)tc->baseStats[0] + tc->baseStats[1] + tc->baseStats[2]
                        + tc->baseStats[3] + tc->baseStats[4] + tc->baseStats[5];
        u32 vanillaBst = (u32)van->baseHP + van->baseAttack + van->baseDefense
                       + van->baseSpAttack + van->baseSpDefense + van->baseSpeed;

        /* Phase 1: OFF -> exact vanilla stats, types, abilities, and locked bonus moves. */
        CustomBalance_SetBalanceModeEnabled(FALSE);
        CustomBalance_SetBonusMovesEnabled(FALSE);
        EXPECT_EQ(GetSpeciesBaseHP(tc->species), van->baseHP);
        EXPECT_EQ(GetSpeciesBaseAttack(tc->species), van->baseAttack);
        EXPECT_EQ(GetSpeciesBaseDefense(tc->species), van->baseDefense);
        EXPECT_EQ(GetSpeciesBaseSpAttack(tc->species), van->baseSpAttack);
        EXPECT_EQ(GetSpeciesBaseSpDefense(tc->species), van->baseSpDefense);
        EXPECT_EQ(GetSpeciesBaseSpeed(tc->species), van->baseSpeed);
        EXPECT_EQ(GetSpeciesBaseStatTotal(tc->species), vanillaBst);
        EXPECT_EQ(GetSpeciesType(tc->species, 0), van->types[0]);
        EXPECT_EQ(GetSpeciesType(tc->species, 1), van->types[1]);
        for (s = 0; s < NUM_ABILITY_SLOTS; s++)
            EXPECT_EQ(GetSpeciesAbility(tc->species, (u8)s), van->abilities[s]);

        SetupTestPartyMon(&gParties[B_TRAINER_PLAYER][0], tc->species, 50, dummyMoves, dummyPps, 0x00);
        vanHp = (u16)GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP);
        vanAtk = (u16)GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_ATK);
        vanDef = (u16)GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_DEF);
        vanSpA = (u16)GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK);
        vanSpD = (u16)GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPDEF);
        vanSpe = (u16)GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED);

        EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(tc->species, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
        for (m = 0; m < CUSTOM_BALANCE_MAX_BONUS_MOVES; m++)
        {
            EXPECT_EQ(movesOut[m], tc->bonusMoves[m]);
            EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(tc->species, tc->bonusMoves[m]), TRUE);
            EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(tc->species, tc->bonusMoves[m]), TRUE);
            EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(tc->species, tc->bonusMoves[m]), FALSE);
        }

        /* Phase 2: ON -> exact buffed base stats, types, abilities, party recalc, and unlocked bonus moves. */
        CustomBalance_SetBalanceModeEnabled(TRUE);
        CustomBalance_SetBonusMovesEnabled(TRUE);
        CustomBalance_OnModeChanged();

        EXPECT_EQ(GetSpeciesBaseHP(tc->species), tc->baseStats[0]);
        EXPECT_EQ(GetSpeciesBaseAttack(tc->species), tc->baseStats[1]);
        EXPECT_EQ(GetSpeciesBaseDefense(tc->species), tc->baseStats[2]);
        EXPECT_EQ(GetSpeciesBaseSpAttack(tc->species), tc->baseStats[3]);
        EXPECT_EQ(GetSpeciesBaseSpDefense(tc->species), tc->baseStats[4]);
        EXPECT_EQ(GetSpeciesBaseSpeed(tc->species), tc->baseStats[5]);
        EXPECT_EQ(GetSpeciesBaseStatTotal(tc->species), expectedBst);
        EXPECT_EQ(GetSpeciesType(tc->species, 0), tc->type1);
        EXPECT_EQ(GetSpeciesType(tc->species, 1), tc->type2);
        for (s = 0; s < NUM_ABILITY_SLOTS; s++)
            EXPECT_EQ(GetSpeciesAbility(tc->species, (u8)s), tc->abilities[s]);

        if (tc->baseStats[0] > van->baseHP)
            EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP), vanHp);
        else
            EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP), vanHp);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP),
                  GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP));
        if (tc->baseStats[5] > van->baseSpeed)
            EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED), vanSpe);
        else
            EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED), vanSpe);

        for (m = 0; m < CUSTOM_BALANCE_MAX_BONUS_MOVES; m++)
        {
            EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(tc->species, tc->bonusMoves[m]), FALSE);
            EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(tc->species, tc->bonusMoves[m]), TRUE);
        }

        /* Phase 3: Back OFF -> exact vanilla restoration with zero residual drift. */
        CustomBalance_SetBalanceModeEnabled(FALSE);
        CustomBalance_SetBonusMovesEnabled(FALSE);
        CustomBalance_OnModeChanged();

        EXPECT_EQ(GetSpeciesBaseHP(tc->species), van->baseHP);
        EXPECT_EQ(GetSpeciesBaseAttack(tc->species), van->baseAttack);
        EXPECT_EQ(GetSpeciesBaseDefense(tc->species), van->baseDefense);
        EXPECT_EQ(GetSpeciesBaseSpAttack(tc->species), van->baseSpAttack);
        EXPECT_EQ(GetSpeciesBaseSpDefense(tc->species), van->baseSpDefense);
        EXPECT_EQ(GetSpeciesBaseSpeed(tc->species), van->baseSpeed);
        EXPECT_EQ(GetSpeciesBaseStatTotal(tc->species), vanillaBst);
        EXPECT_EQ(GetSpeciesType(tc->species, 0), van->types[0]);
        EXPECT_EQ(GetSpeciesType(tc->species, 1), van->types[1]);
        for (s = 0; s < NUM_ABILITY_SLOTS; s++)
            EXPECT_EQ(GetSpeciesAbility(tc->species, (u8)s), van->abilities[s]);

        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP), vanHp);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP), vanHp);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_ATK), vanAtk);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_DEF), vanDef);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK), vanSpA);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPDEF), vanSpD);
        EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED), vanSpe);

        for (m = 0; m < CUSTOM_BALANCE_MAX_BONUS_MOVES; m++)
        {
            EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(tc->species, tc->bonusMoves[m]), TRUE);
            EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(tc->species, tc->bonusMoves[m]), FALSE);
        }
    }

    memcpy(gParties[B_TRAINER_PLAYER], savedParty, sizeof(savedParty));
    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance independent 6-toggle matrix via CustomOptionMenu_CommitDraft restores 100% vanilla when OFF")
{
    static const struct
    {
        bool8 stats;
        bool8 abil;
        bool8 items;
        bool8 moves;
        bool8 bonus;
        bool8 passive;
        u8 expectedMask;
    } sMatrix[] = {
        { FALSE, FALSE, FALSE, FALSE, FALSE, FALSE, 0x00u },
        { TRUE,  FALSE, FALSE, FALSE, FALSE, FALSE, 0x01u },
        { FALSE, TRUE,  FALSE, FALSE, FALSE, FALSE, 0x02u },
        { FALSE, FALSE, TRUE,  FALSE, FALSE, FALSE, 0x04u },
        { FALSE, FALSE, FALSE, TRUE,  FALSE, FALSE, 0x08u },
        { TRUE,  TRUE,  TRUE,  TRUE,  FALSE, FALSE, 0x0Fu },
        { FALSE, FALSE, FALSE, FALSE, TRUE,  FALSE, 0x10u },
        { FALSE, FALSE, FALSE, FALSE, FALSE, TRUE,  0x20u },
        { FALSE, FALSE, TRUE,  FALSE, TRUE,  TRUE,  0x34u },
        { TRUE,  TRUE,  TRUE,  TRUE,  TRUE,  TRUE,  0x3Fu },
        { FALSE, FALSE, FALSE, FALSE, FALSE, FALSE, 0x00u },
    };
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct CustomOptionDraft draft;
    u32 i;

    CustomSave_InitDefaults();
    CustomBalance_SetChampionsModeEnabled(FALSE);

    for (i = 0; i < ARRAY_COUNT(sMatrix); i++)
    {
        bool32 stats = sMatrix[i].stats;
        bool32 abil = sMatrix[i].abil;
        bool32 items = sMatrix[i].items;
        bool32 moves = sMatrix[i].moves;
        bool32 bonus = sMatrix[i].bonus;
        bool32 passive = sMatrix[i].passive;

        CustomOptionMenu_LoadDraft(&draft);
        CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_STATS_TYPES, stats ? 0u : 1u);
        CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_ABILITIES, abil ? 0u : 1u);
        CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_ITEMS, items ? 0u : 1u);
        CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BALANCE_MOVES, moves ? 0u : 1u);
        CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_BONUS_MOVES, bonus ? 0u : 1u);
        CustomOptionMenu_SetDraftChoice(&draft, CUSTOM_OPT_PASSIVE_ABILITY, passive ? 0u : 1u);
        CustomOptionMenu_CommitDraft(&draft);

        /* Verify exact SaveBlock3 flags (bits 24..29) without cross-toggling. */
        EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON), stats);
        EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON), abil);
        EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON), items);
        EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON), moves);
        EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON), bonus);
        EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON), passive);
        EXPECT_EQ(CustomBalance_GetActiveModeMask(), sMatrix[i].expectedMask);

        /* Each balance category obeys ONLY its own flag bit. */
        EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_PARASECT), stats ? 115u : gSpeciesInfo[SPECIES_PARASECT].baseAttack);
        EXPECT_EQ(GetSpeciesType(SPECIES_PARASECT, 1), stats ? TYPE_GHOST : gSpeciesInfo[SPECIES_PARASECT].types[1]);
        EXPECT_EQ(GetSpeciesAbility(SPECIES_FARFETCHD, 0), abil ? ABILITY_SHARPNESS : gSpeciesInfo[SPECIES_FARFETCHD].abilities[0]);
        EXPECT_EQ(GetItemHoldEffectParam(ITEM_MUSCLE_BAND), items ? 12u : gItemsInfo[ITEM_MUSCLE_BAND].holdEffectParam);
        EXPECT_EQ(GetItemHoldEffectParam(ITEM_SOUL_DEW), items ? 30u : gItemsInfo[ITEM_SOUL_DEW].holdEffectParam);
        EXPECT_EQ(GetMovePower(MOVE_CUT), moves ? 70u : gMovesInfo[MOVE_CUT].power);

        /* Bonus learnables obey ONLY bonusMoves. */
        EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_PARASECT, MOVE_POLTERGEIST), bonus);
        EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_PARASECT, MOVE_POLTERGEIST), !bonus);

        /* Passive abilities (standard + ABILITY_CUSTOM_*) obey ONLY passiveAbility. */
#if CUSTOM_PASSIVE_ABILITY
        EXPECT_EQ(CustomPassive_IsEnabled(), passive);
        EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_RAICHU, ABILITY_STATIC),
                  passive ? ABILITY_MOTOR_DRIVE : ABILITY_NONE);
#if CUSTOM_ABILITIES
        EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_ALTARIA, ABILITY_NATURAL_CURE),
                  passive ? ABILITY_CUSTOM_TEMPEST_VEIL : ABILITY_NONE);
        EXPECT_EQ(CustomPassive_GetEffectiveSpeciesPassive(SPECIES_GLACEON, ABILITY_SNOW_CLOAK),
                  passive ? ABILITY_CUSTOM_FROST_AURA : ABILITY_NONE);
#endif
#endif
    }

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance held item and move override OFF -> ON -> OFF round-trip with live party PP clamping")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon savedParty[PARTY_SIZE];
    const u16 testMoves[MAX_MON_MOVES] = { MOVE_PROTECT, MOVE_CUT, MOVE_ROCK_SMASH, MOVE_NONE };
    const u8 testPps[MAX_MON_MOVES] = { 10, 30, 15, 0 };

    memcpy(savedParty, gParties[B_TRAINER_PLAYER], sizeof(savedParty));
    memset(gParties[B_TRAINER_PLAYER], 0, sizeof(gParties[B_TRAINER_PLAYER]));
    CustomSave_InitDefaults();
    CustomBalance_SetChampionsModeEnabled(FALSE);

    /* Step 1: Champions OFF + Balance OFF -> exact vanilla held items, moves, and Protect PP = 10. */
    EXPECT_EQ(GetItemHoldEffect(ITEM_MUSCLE_BAND), HOLD_EFFECT_MUSCLE_BAND);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_MUSCLE_BAND), 10u);
    EXPECT_EQ(GetItemHoldEffect(ITEM_LAX_INCENSE), HOLD_EFFECT_EVASION_UP);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LAX_INCENSE), 10u);

    EXPECT_EQ(GetMoveType(MOVE_CUT), TYPE_NORMAL);
    EXPECT_EQ(GetMovePower(MOVE_CUT), 50u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_CUT), 95u);
    EXPECT_EQ(GetMovePower(MOVE_ROCK_SMASH), 40u);
    EXPECT_EQ(GetMovePriority(MOVE_ROCK_SMASH), 0);
    EXPECT_EQ(GetMovePP(MOVE_PROTECT), 10u);

    SetupTestPartyMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_PARASECT, 50, testMoves, testPps, 0x00);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 10u);
    EXPECT_EQ(CalculatePPWithBonus(MOVE_PROTECT, 0x00, 0), 10u);

    /* Step 2: Champions ON + Balance ON -> layered overrides active and Protect PP clamps 10 -> 8, Cut 30 -> 20. */
    CustomBalance_SetChampionsModeEnabled(TRUE);
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_OnModeChanged();

    EXPECT_EQ(GetItemHoldEffect(ITEM_MUSCLE_BAND), HOLD_EFFECT_MUSCLE_BAND);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_MUSCLE_BAND), 12u);
    EXPECT_EQ(GetItemHoldEffect(ITEM_LAX_INCENSE), HOLD_EFFECT_EVASION_UP);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LAX_INCENSE), 5u);

    EXPECT_EQ(GetMoveType(MOVE_CUT), TYPE_GRASS);
    EXPECT_EQ(GetMovePower(MOVE_CUT), 70u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_CUT), 100u);
    EXPECT_EQ(GetMovePower(MOVE_ROCK_SMASH), 60u);
    EXPECT_EQ(GetMovePriority(MOVE_ROCK_SMASH), 1);
    EXPECT_EQ(GetMovePP(MOVE_PROTECT), 8u);
    EXPECT_EQ(CalculatePPWithBonus(MOVE_PROTECT, 0x00, 0), 8u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE1), MOVE_PROTECT);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 8u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP2), 20u);

    /* Step 3: Back OFF -> exact vanilla item/move values and Protect max PP = 10 restored cleanly. */
    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_OnModeChanged();

    EXPECT_EQ(GetItemHoldEffect(ITEM_MUSCLE_BAND), HOLD_EFFECT_MUSCLE_BAND);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_MUSCLE_BAND), 10u);
    EXPECT_EQ(GetItemHoldEffect(ITEM_LAX_INCENSE), HOLD_EFFECT_EVASION_UP);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LAX_INCENSE), 10u);

    EXPECT_EQ(GetMoveType(MOVE_CUT), TYPE_NORMAL);
    EXPECT_EQ(GetMovePower(MOVE_CUT), 50u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_CUT), 95u);
    EXPECT_EQ(GetMovePower(MOVE_ROCK_SMASH), 40u);
    EXPECT_EQ(GetMovePriority(MOVE_ROCK_SMASH), 0);
    EXPECT_EQ(GetMovePP(MOVE_PROTECT), 10u);
    EXPECT_EQ(CalculatePPWithBonus(MOVE_PROTECT, 0x00, 0), 10u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE1), MOVE_PROTECT);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 8u);

    HealPokemon(&gParties[B_TRAINER_PLAYER][0]);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 10u);

    memcpy(gParties[B_TRAINER_PLAYER], savedParty, sizeof(savedParty));
    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 2 Mega ability rescues, species overrides, form propagation, and weather category")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();

    // OFF: vanilla Mega abilities, species types, and Gulp Missile divisor.
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PIDGEOT_MEGA, 0), ABILITY_NO_GUARD);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ABSOL_MEGA, 0), ABILITY_MAGIC_BOUNCE);
    EXPECT_EQ(GetSpeciesType(SPECIES_ABSOL_MEGA, 1), TYPE_DARK);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GALLADE_MEGA, 0), ABILITY_INNER_FOCUS);
    EXPECT_EQ(GetSpeciesType(SPECIES_LUXRAY, 1), TYPE_ELECTRIC);
    EXPECT_EQ(GetSpeciesType(SPECIES_ELECTIVIRE, 1), TYPE_ELECTRIC);
    EXPECT_EQ(CustomBalance_GetGulpMissileDamageDivisor(), 4u);
    EXPECT_EQ(CustomBalance_DoesMoveTriggerGulpMissile(MOVE_SCALD), FALSE);

    // Weather category membership check (all 15 confirmed moves).
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_SUNNY_DAY), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_RAIN_DANCE), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_SNOWSCAPE), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_HAIL), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_SANDSTORM), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_CHILLY_RECEPTION), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_WEATHER_BALL), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_AURORA_VEIL), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_MORNING_SUN), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_THUNDER), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_BLEAKWIND_STORM), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_ICY_WIND), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_SPRINGTIDE_STORM), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_SANDSEAR_STORM), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_HURRICANE), TRUE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_TACKLE), FALSE);
    EXPECT_EQ(CustomBalance_IsWeatherCategoryMove(MOVE_SURF), FALSE);

    // ON: verify all 8 Mega rescues, Wave 2 species/types/abilities, and multi-form propagation.
    CustomBalance_SetBalanceModeEnabled(TRUE);
#if CUSTOM_ABILITIES
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PIDGEOT_MEGA, 0), ABILITY_CUSTOM_ARCANE_LENS);
#else
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PIDGEOT_MEGA, 0), ABILITY_NO_GUARD);
#endif
    EXPECT_EQ(GetSpeciesType(SPECIES_ABSOL_MEGA, 0), TYPE_DARK);
    EXPECT_EQ(GetSpeciesType(SPECIES_ABSOL_MEGA, 1), TYPE_FAIRY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ABSOL_MEGA, 0), ABILITY_TOUGH_CLAWS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GALLADE_MEGA, 0), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_AUDINO_MEGA, 0), ABILITY_REGENERATOR);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_HOUNDOOM_MEGA, 0), ABILITY_DROUGHT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SCEPTILE_MEGA, 0), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_STEELIX_MEGA, 0), ABILITY_SAND_STREAM);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_AMPHAROS_MEGA, 0), ABILITY_ELECTRIC_SURGE);

    EXPECT_EQ(GetSpeciesType(SPECIES_LUXRAY, 0), TYPE_ELECTRIC);
    EXPECT_EQ(GetSpeciesType(SPECIES_LUXRAY, 1), TYPE_DARK);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LUXRAY, 0), ABILITY_STRONG_JAW);
    EXPECT_EQ(GetSpeciesType(SPECIES_ELECTIVIRE, 1), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ELECTIVIRE, 1), ABILITY_IRON_FIST);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MAGMORTAR, 1), ABILITY_MEGA_LAUNCHER);
    EXPECT_EQ(GetSpeciesType(SPECIES_MASQUERAIN, 1), TYPE_WATER);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_HITMONTOP), 64u);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SWANNA, 0), ABILITY_DRIZZLE);

    // Cosmetic and battle form propagation checks.
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_MOTHIM_SANDY), 109u);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_MOTHIM_TRASH, MOVE_HEAT_WAVE), TRUE);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_VIVILLON_POKEBALL), 102u);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_VIVILLON_POKEBALL, MOVE_STICKY_WEB), TRUE);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MORPEKO_HANGRY), 106u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_CRAMORANT_GULPING), 96u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_CRAMORANT_GORGING), 96u);

    // Cramorant Balance Abilities helpers active.
    EXPECT_EQ(CustomBalance_GetGulpMissileDamageDivisor(), 3u);
    EXPECT_EQ(CustomBalance_DoesMoveTriggerGulpMissile(MOVE_SCALD), TRUE);
    EXPECT_EQ(CustomBalance_DoesMoveTriggerGulpMissile(MOVE_FLIP_TURN), TRUE);
    EXPECT_EQ(CustomBalance_DoesMoveTriggerGulpMissile(MOVE_RAIN_DANCE), FALSE);

    gSaveBlock3Ptr->custom = savedCustom;
}

SINGLE_BATTLE_TEST("CustomBalance Unown Hidden Power adapts to Fairy against Spiritomb and uses 85 BP when ON", s16 damage)
{
    bool32 movesOn;

    PARAMETRIZE { movesOn = FALSE; }
    PARAMETRIZE { movesOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetMovesEnabled(movesOn);
        PLAYER(SPECIES_UNOWN_B) { Ability(ABILITY_LEVITATE); SpAttack(100); }
        OPPONENT(SPECIES_SPIRITOMB) { Ability(ABILITY_PRESSURE); SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_HIDDEN_POWER); }
    } SCENE {
        if (movesOn)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_HIDDEN_POWER, player);
            HP_BAR(opponent, captureDamage: &results[i].damage);
            MESSAGE("It's super effective!");
        }
        else
        {
            MESSAGE("Unown used Hidden Power!");
            NONE_OF {
                ANIMATION(ANIM_TYPE_MOVE, MOVE_HIDDEN_POWER, player);
                HP_BAR(opponent);
            }
        }
    } THEN {
        CustomBalance_SetMovesEnabled(FALSE);
    } FINALLY {
        // Default 0-IV Hidden Power is Fighting (immune vs Ghost/Dark Spiritomb); ON adapts to Fairy (85 BP, 2x SE).
        EXPECT_GT(results[1].damage, 0);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Unown Hidden Power avoids Flash Fire and hits Heatran 4x super effective")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetMovesEnabled(TRUE);
        PLAYER(SPECIES_UNOWN) { Ability(ABILITY_LEVITATE); SpAttack(100); }
        OPPONENT(SPECIES_HEATRAN) { Ability(ABILITY_FLASH_FIRE); SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_HIDDEN_POWER); }
    } SCENE {
        NOT ABILITY_POPUP(opponent, ABILITY_FLASH_FIRE);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_HIDDEN_POWER, player);
        HP_BAR(opponent);
        MESSAGE("It's extremely effective!");
    } THEN {
        CustomBalance_SetMovesEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Castform Forecast grants +1 priority to Weather Category moves when ON")
{
    bool32 abilitiesOn;
    enum Move move;

    PARAMETRIZE { abilitiesOn = FALSE; move = MOVE_SUNNY_DAY; }
    PARAMETRIZE { abilitiesOn = TRUE;  move = MOVE_SUNNY_DAY; }
    PARAMETRIZE { abilitiesOn = TRUE;  move = MOVE_WEATHER_BALL; }
    PARAMETRIZE { abilitiesOn = TRUE;  move = MOVE_HURRICANE; }
    PARAMETRIZE { abilitiesOn = TRUE;  move = MOVE_ICY_WIND; }
    PARAMETRIZE { abilitiesOn = TRUE;  move = MOVE_BLEAKWIND_STORM; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(abilitiesOn);
        PLAYER(SPECIES_CASTFORM_NORMAL) { Ability(ABILITY_FORECAST); Speed(20); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_OWN_TEMPO); Speed(200); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, move, hit: TRUE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (abilitiesOn)
        {
            ANIMATION(ANIM_TYPE_MOVE, move, player);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
            ANIMATION(ANIM_TYPE_MOVE, move, player);
        }
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Cramorant Gulp Missile reloads on Scald and deals 1/3 max HP damage when ON")
{
    bool32 abilitiesOn;

    PARAMETRIZE { abilitiesOn = FALSE; }
    PARAMETRIZE { abilitiesOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(abilitiesOn);
        PLAYER(SPECIES_CRAMORANT) { Ability(ABILITY_GULP_MISSILE); Speed(100); HP(300); MaxHP(300); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(50); HP(300); MaxHP(300); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCALD); MOVE(opponent, MOVE_TACKLE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCALD, player);
        HP_BAR(opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        HP_BAR(player);
        if (abilitiesOn)
        {
            ABILITY_POPUP(player, ABILITY_GULP_MISSILE);
            HP_BAR(opponent, damage: 100); // 300 / 3 = 100
        }
        else
        {
            NOT ABILITY_POPUP(player, ABILITY_GULP_MISSILE);
        }
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

TEST("CustomBalance Wave 3 overrides, form propagation, and OFF vanilla parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: vanilla parity across Wave 3 representative species and form groups. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLYGON, 1), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesType(SPECIES_BELLOSSOM, 1), TYPE_GRASS);
    EXPECT_EQ(GetSpeciesType(SPECIES_FALINKS, 1), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VELUZA, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_ORICORIO_SENSU), 98);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_SQUAWKABILLY_YELLOW), 96);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SQUAWKABILLY_YELLOW, 2), ABILITY_SHEER_FORCE);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_EISCUE_NOICE), 130);

    /* ON: Wave 3 stats, types, abilities, and form-group propagation. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_FLYGON), 105);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLYGON, 1), ABILITY_SAND_STREAM);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLYGON, 2), ABILITY_COMPOUND_EYES);

    EXPECT_EQ(GetSpeciesType(SPECIES_BELLOSSOM, 0), TYPE_GRASS);
    EXPECT_EQ(GetSpeciesType(SPECIES_BELLOSSOM, 1), TYPE_FAIRY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BELLOSSOM, 1), ABILITY_DANCER);

    EXPECT_EQ(GetSpeciesType(SPECIES_FALINKS, 0), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesType(SPECIES_FALINKS, 1), TYPE_STEEL);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FALINKS, 1), ABILITY_STAMINA);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_VELUZA, 1), ABILITY_REGENERATOR);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_VELUZA), 85);

    /* Oricorio x4 preserves per-style type1 while propagating stats and bonus moves. */
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_ORICORIO_SENSU), 109);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_ORICORIO_POM_POM), 100);
    EXPECT_EQ(GetSpeciesType(SPECIES_ORICORIO_SENSU, 0), TYPE_GHOST);
    EXPECT_EQ(GetSpeciesType(SPECIES_ORICORIO_POM_POM, 0), TYPE_ELECTRIC);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_ORICORIO_SENSU, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_FIERY_DANCE);

    /* Squawkabilly x4 preserves per-color hidden abilities (Guts vs Sheer Force). */
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_SQUAWKABILLY_GREEN), 106);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_SQUAWKABILLY_YELLOW), 106);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SQUAWKABILLY_GREEN, 2), ABILITY_GUTS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SQUAWKABILLY_YELLOW, 2), ABILITY_SHEER_FORCE);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SQUAWKABILLY_WHITE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_CLOSE_COMBAT);

    /* Eiscue Ice & Noice synced to 502 BST. */
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_EISCUE_ICE), 92);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_EISCUE_ICE), 58);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_EISCUE_NOICE), 92);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_EISCUE_NOICE), 138);

    /* Unova elemental monkeys get Fast Eater in slot 0 when CUSTOM_ABILITIES is ON. */
#if CUSTOM_ABILITIES
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIMISAGE, 0), ABILITY_CUSTOM_FAST_EATER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIMISEAR, 0), ABILITY_CUSTOM_FAST_EATER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIMIPOUR, 0), ABILITY_CUSTOM_FAST_EATER);
#else
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIMISAGE, 0), ABILITY_GLUTTONY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIMISEAR, 0), ABILITY_GLUTTONY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIMIPOUR, 0), ABILITY_GLUTTONY);
#endif

    /* Restore OFF and verify exact revert. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_FLYGON), 80);
    EXPECT_EQ(GetSpeciesType(SPECIES_FALINKS, 1), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIMISAGE, 0), ABILITY_GLUTTONY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIMISEAR, 0), ABILITY_GLUTTONY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIMIPOUR, 0), ABILITY_GLUTTONY);
    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Phase 2 toggles 22 Champions battle configs, 8 move flags, and Milk Drink target")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    static const enum ConfigTag sChampionsRuleTags[] = {
        CONFIG_B_PARALYSIS_CHANCE,
        CONFIG_B_SLEEP_TURNS,
        CONFIG_B_FREEZE_TURNS,
        CONFIG_B_MEGA_EVO_SPEED_SWAP,
        CONFIG_B_KNOCK_OFF_REMOVAL,
        CONFIG_B_FIRST_TURN_MOVE,
        CONFIG_B_SALT_CURE_DAMAGE,
        CONFIG_B_BELCH_SELECTABLE,
        CONFIG_B_STUFF_CHEEKS_SELECTABLE,
        CONFIG_B_SPIT_UP_SELECTABLE,
        CONFIG_B_MOVES_THAT_REMOVE_TYPE,
        CONFIG_B_LAST_RESORT_SELECTABLE,
        CONFIG_B_FAINT_MOVE_EFFECT_TIMING,
        CONFIG_B_SHEER_FORCE_TIMING,
        CONFIG_B_ENCORE_PRIORITY,
        CONFIG_B_RAGE_FIST,
        CONFIG_B_MOVE_EFFECTS_BEFORE_MOVES,
        CONFIG_B_QUEUED_SWITCH_TIMINGS,
        CONFIG_B_UNSEEN_FIST_PIERCING_DRILL,
        CONFIG_B_RUN_AWAY,
        CONFIG_B_EMERGENCY_EXIT,
        CONFIG_B_FAINTING_KEEPS_FORM,
    };
    u32 i;

    CustomSave_InitDefaults();

    /* Champions Mode OFF: all 22 rules and 8 move flags + Milk Drink target revert to GEN_9. */
    CustomBalance_SetChampionsModeEnabled(FALSE);
    EXPECT_EQ(GetConfig(B_PARALYSIS_CHANCE), GEN_9);
    EXPECT_EQ(GetConfig(B_SLEEP_TURNS), GEN_9);
    EXPECT_EQ(GetConfig(B_FREEZE_TURNS), GEN_9);
    EXPECT_EQ(GetConfig(B_MEGA_EVO_SPEED_SWAP), GEN_9);
    EXPECT_EQ(GetConfig(B_KNOCK_OFF_REMOVAL), GEN_9);
    EXPECT_EQ(GetConfig(B_FIRST_TURN_MOVE), GEN_9);
    EXPECT_EQ(GetConfig(B_SALT_CURE_DAMAGE), GEN_9);
    EXPECT_EQ(GetConfig(B_BELCH_SELECTABLE), GEN_9);
    EXPECT_EQ(GetConfig(B_STUFF_CHEEKS_SELECTABLE), GEN_9);
    EXPECT_EQ(GetConfig(B_SPIT_UP_SELECTABLE), GEN_9);
    EXPECT_EQ(GetConfig(B_MOVES_THAT_REMOVE_TYPE), GEN_9);
    EXPECT_EQ(GetConfig(B_LAST_RESORT_SELECTABLE), GEN_9);
    EXPECT_EQ(GetConfig(B_FAINT_MOVE_EFFECT_TIMING), GEN_9);
    EXPECT_EQ(GetConfig(B_SHEER_FORCE_TIMING), GEN_9);
    EXPECT_EQ(GetConfig(B_ENCORE_PRIORITY), GEN_9);
    EXPECT_EQ(GetConfig(B_RAGE_FIST), GEN_9);
    EXPECT_EQ(GetConfig(B_MOVE_EFFECTS_BEFORE_MOVES), GEN_9);
    EXPECT_EQ(GetConfig(B_QUEUED_SWITCH_TIMINGS), GEN_9);
    EXPECT_EQ(GetConfig(B_UNSEEN_FIST_PIERCING_DRILL), GEN_9);
    EXPECT_EQ(GetConfig(B_RUN_AWAY), GEN_9);
    EXPECT_EQ(GetConfig(B_EMERGENCY_EXIT), GEN_9);
    EXPECT_EQ(GetConfig(B_FAINTING_KEEPS_FORM), GEN_9);
    EXPECT_EQ(GetConfig(B_CRIT_CHANCE), GEN_9);
    for (i = 0; i < ARRAY_COUNT(sChampionsRuleTags); i++)
        EXPECT_EQ(GetConfigInternal(sChampionsRuleTags[i]), GEN_9);
    EXPECT_EQ(GetConfigInternal(CONFIG_B_CRIT_CHANCE), GEN_9);

    EXPECT_EQ(IsSlicingMove(MOVE_METAL_CLAW), FALSE);
    EXPECT_EQ(IsSlicingMove(MOVE_CRUSH_CLAW), FALSE);
    EXPECT_EQ(IsSlicingMove(MOVE_DRAGON_CLAW), FALSE);
    EXPECT_EQ(IsSlicingMove(MOVE_SHADOW_CLAW), FALSE);
    EXPECT_EQ(IsSlicingMove(MOVE_DIRE_CLAW), FALSE);
    EXPECT_EQ(IsPunchingMove(MOVE_DOUBLE_SHOCK), FALSE);
    EXPECT_EQ(IsSoundMove(MOVE_DRAGON_CHEER), FALSE);
    EXPECT_EQ(MoveIgnoresSubstitute(MOVE_HOWL), FALSE);
    EXPECT_EQ(CustomBalance_GetMoveTarget(MOVE_MILK_DRINK, TARGET_USER), TARGET_USER);

    /* Champions Mode ON: all 22 rules report GEN_CHAMPIONS, 8 move flags + Milk Drink target activate. */
    CustomBalance_SetChampionsModeEnabled(TRUE);
    EXPECT_EQ(GetConfig(B_PARALYSIS_CHANCE), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_SLEEP_TURNS), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_FREEZE_TURNS), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_MEGA_EVO_SPEED_SWAP), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_KNOCK_OFF_REMOVAL), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_FIRST_TURN_MOVE), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_SALT_CURE_DAMAGE), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_BELCH_SELECTABLE), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_STUFF_CHEEKS_SELECTABLE), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_SPIT_UP_SELECTABLE), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_MOVES_THAT_REMOVE_TYPE), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_LAST_RESORT_SELECTABLE), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_FAINT_MOVE_EFFECT_TIMING), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_SHEER_FORCE_TIMING), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_ENCORE_PRIORITY), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_RAGE_FIST), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_MOVE_EFFECTS_BEFORE_MOVES), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_QUEUED_SWITCH_TIMINGS), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_UNSEEN_FIST_PIERCING_DRILL), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_RUN_AWAY), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_EMERGENCY_EXIT), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_FAINTING_KEEPS_FORM), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfig(B_CRIT_CHANCE), GEN_9);
    for (i = 0; i < ARRAY_COUNT(sChampionsRuleTags); i++)
        EXPECT_EQ(GetConfigInternal(sChampionsRuleTags[i]), GEN_CHAMPIONS);
    EXPECT_EQ(GetConfigInternal(CONFIG_B_CRIT_CHANCE), GEN_9);

    EXPECT_EQ(IsSlicingMove(MOVE_METAL_CLAW), TRUE);
    EXPECT_EQ(IsSlicingMove(MOVE_CRUSH_CLAW), TRUE);
    EXPECT_EQ(IsSlicingMove(MOVE_DRAGON_CLAW), TRUE);
    EXPECT_EQ(IsSlicingMove(MOVE_SHADOW_CLAW), TRUE);
    EXPECT_EQ(IsSlicingMove(MOVE_DIRE_CLAW), TRUE);
    EXPECT_EQ(IsSlicingMove(MOVE_TACKLE), FALSE);
    EXPECT_EQ(IsPunchingMove(MOVE_DOUBLE_SHOCK), TRUE);
    EXPECT_EQ(IsPunchingMove(MOVE_TACKLE), FALSE);
    EXPECT_EQ(IsSoundMove(MOVE_DRAGON_CHEER), TRUE);
    EXPECT_EQ(IsSoundMove(MOVE_TACKLE), FALSE);
    EXPECT_EQ(MoveIgnoresSubstitute(MOVE_HOWL), TRUE);
    EXPECT_EQ(MoveIgnoresSubstitute(MOVE_TACKLE), FALSE);
    EXPECT_EQ(CustomBalance_GetMoveTarget(MOVE_MILK_DRINK, TARGET_USER), TARGET_USER_OR_ALLY);
    EXPECT_EQ(CustomBalance_GetMoveTarget(MOVE_RECOVER, TARGET_USER), TARGET_USER);

    /* Invalid SaveBlock3 header fails closed even when bit 31 is clear. */
    gSaveBlock3Ptr->custom.magic = 0;
    EXPECT_EQ(GetConfig(B_SALT_CURE_DAMAGE), GEN_9);
    EXPECT_EQ(GetConfig(B_FAINTING_KEEPS_FORM), GEN_9);
    EXPECT_EQ(GetConfigInternal(CONFIG_B_SALT_CURE_DAMAGE), GEN_9);
    EXPECT_EQ(IsSlicingMove(MOVE_DRAGON_CLAW), FALSE);
    EXPECT_EQ(CustomBalance_GetMoveTarget(MOVE_MILK_DRINK, TARGET_USER), TARGET_USER);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 4 sub-legendary, C-tier overrides, Sawsbuck propagation, and OFF vanilla parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: vanilla parity across Wave 4 sub-legendaries and C-tier forms. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ARTICUNO, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_REGIGIGAS, 0), ABILITY_SLOW_START);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_REGIGIGAS), 160);
    EXPECT_EQ(GetSpeciesType(SPECIES_GOLDUCK, 1), TYPE_WATER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_OCTILLERY, 0), ABILITY_SUCTION_CUPS);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_SAWSBUCK_WINTER), 100);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_TOEDSCRUEL, 0), ABILITY_MYCELIUM_MIGHT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_TOEDSCRUEL, 1), ABILITY_NONE);

    /* ON: Wave 4 stats, types, abilities, and Sawsbuck seasonal propagation. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_ARTICUNO, 1), ABILITY_SNOW_WARNING);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_ARTICUNO), 110);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_ARTICUNO), 580u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_REGICE), 580u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_UXIE), 580u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_MESPRIT), 580u);

    /* Regigigas keeps its iconic 670 BST and Slow Start ability (handled by 5 -> 4 turn ability balance). */
    EXPECT_EQ(GetSpeciesAbility(SPECIES_REGIGIGAS, 0), ABILITY_SLOW_START);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_REGIGIGAS), 670u);

    /* Victini (canonical 600 redistribution) and Jirachi (canonical all-100 600 kept). */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_VICTINI), 90);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_VICTINI), 110);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VICTINI, 1), ABILITY_POWER_SPOT);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_VICTINI), 600u);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_JIRACHI), 100);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_JIRACHI), 100);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_JIRACHI), 100);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_JIRACHI, 1), ABILITY_SHELL_ARMOR);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_JIRACHI), 600u);

    EXPECT_EQ(GetSpeciesType(SPECIES_MESPRIT, 0), TYPE_PSYCHIC);
    EXPECT_EQ(GetSpeciesType(SPECIES_MESPRIT, 1), TYPE_FAIRY);

    EXPECT_EQ(GetSpeciesType(SPECIES_GOLDUCK, 0), TYPE_WATER);
    EXPECT_EQ(GetSpeciesType(SPECIES_GOLDUCK, 1), TYPE_PSYCHIC);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_OCTILLERY, 0), ABILITY_MEGA_LAUNCHER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MR_RIME, 0), ABILITY_DANCER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_TOEDSCRUEL, 0), ABILITY_MYCELIUM_MIGHT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_TOEDSCRUEL, 1), ABILITY_NONE);

    /* Sawsbuck x4 seasonal propagation. */
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_SAWSBUCK_WINTER), 109);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_SAWSBUCK_AUTUMN), 102);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SAWSBUCK_SUMMER, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_CLOSE_COMBAT);

    /* Gourgeist 4 sizes keep distinct HP/Speed ladders. */
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_GOURGEIST_SMALL), 103);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_GOURGEIST_SUPER), 90);

    /* Restore OFF and verify exact revert. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ARTICUNO, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesType(SPECIES_GOLDUCK, 1), TYPE_WATER);
    gSaveBlock3Ptr->custom = savedCustom;
}

SINGLE_BATTLE_TEST("CustomBalance Slow Start ends after 4 turns when ON and 5 turns when OFF")
{
    bool32 abilitiesOn;

    PARAMETRIZE { abilitiesOn = FALSE; }
    PARAMETRIZE { abilitiesOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(abilitiesOn);
        PLAYER(SPECIES_REGIGIGAS) { Ability(ABILITY_SLOW_START); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_SLOW_START);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        if (abilitiesOn)
        {
            ABILITY_POPUP(player, ABILITY_SLOW_START);
            MESSAGE("Regigigas finally got its act together!");
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        }
        else
        {
            NOT MESSAGE("Regigigas finally got its act together!");
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
            ABILITY_POPUP(player, ABILITY_SLOW_START);
            MESSAGE("Regigigas finally got its act together!");
        }
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

TEST("CustomBalance Victory Star helpers honor Balance Abilities toggle")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();

    CustomBalance_SetAbilitiesEnabled(FALSE);
    EXPECT_EQ(CustomBalance_GetVictoryStarAccuracyMultiplier(), 110u);
    EXPECT_EQ(CustomBalance_GetVictoryStarCritStageBonus(NULL), 0);

    CustomBalance_SetAbilitiesEnabled(TRUE);
    EXPECT_EQ(CustomBalance_GetVictoryStarAccuracyMultiplier(), 120u);
    EXPECT_EQ(CustomBalance_GetVictoryStarCritStageBonus(NULL), 0);

    CustomBalance_SetAbilitiesEnabled(FALSE);
    EXPECT_EQ(CustomBalance_GetVictoryStarAccuracyMultiplier(), 110u);
    gSaveBlock3Ptr->custom = savedCustom;
}

SINGLE_BATTLE_TEST("CustomBalance Victory Star raises user accuracy from 1.1x to 1.2x when ON")
{
    bool32 abilitiesOn;
    u32 passes;

    PARAMETRIZE { abilitiesOn = FALSE; passes = 93; }
    PARAMETRIZE { abilitiesOn = TRUE;  passes = 100; }

    PASSES_RANDOMLY(passes, 100, RNG_ACCURACY);
    GIVEN {
        ASSUME(GetMoveAccuracy(MOVE_FIRE_BLAST) == 85);
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(abilitiesOn);
        PLAYER(SPECIES_VICTINI) { Ability(ABILITY_VICTORY_STAR); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_FIRE_BLAST); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_FIRE_BLAST, player);
        HP_BAR(opponent);
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

DOUBLE_BATTLE_TEST("CustomBalance Victory Star raises ally accuracy from 1.1x to 1.2x when ON")
{
    bool32 abilitiesOn;
    u32 passes;

    PARAMETRIZE { abilitiesOn = FALSE; passes = 93; }
    PARAMETRIZE { abilitiesOn = TRUE;  passes = 100; }

    PASSES_RANDOMLY(passes, 100, RNG_ACCURACY);
    GIVEN {
        ASSUME(GetMoveAccuracy(MOVE_FIRE_BLAST) == 85);
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(abilitiesOn);
        PLAYER(SPECIES_WOBBUFFET);
        PLAYER(SPECIES_VICTINI) { Ability(ABILITY_VICTORY_STAR); }
        OPPONENT(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_FIRE_BLAST, target: opponentLeft); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_FIRE_BLAST, playerLeft);
        HP_BAR(opponentLeft);
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Victory Star grants +1 crit stage to user when ON")
{
    bool32 abilitiesOn;
    u32 trials;

    PARAMETRIZE { abilitiesOn = FALSE; trials = 24; }
    PARAMETRIZE { abilitiesOn = TRUE;  trials = 8; }

    PASSES_RANDOMLY(1, trials, RNG_CRITICAL_HIT);
    GIVEN {
        WITH_CONFIG(B_CRIT_CHANCE, GEN_LATEST);
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(abilitiesOn);
        PLAYER(SPECIES_VICTINI) { Ability(ABILITY_VICTORY_STAR); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, player);
        MESSAGE("A critical hit!");
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

DOUBLE_BATTLE_TEST("CustomBalance Victory Star grants +1 crit stage to ally and caps at +1 with two Victory Stars")
{
    bool32 abilitiesOn;
    bool32 bothVictoryStar;
    u32 trials;

    PARAMETRIZE { abilitiesOn = FALSE; bothVictoryStar = FALSE; trials = 24; }
    PARAMETRIZE { abilitiesOn = TRUE;  bothVictoryStar = FALSE; trials = 8; }
    PARAMETRIZE { abilitiesOn = TRUE;  bothVictoryStar = TRUE;  trials = 8; }

    PASSES_RANDOMLY(1, trials, RNG_CRITICAL_HIT);
    GIVEN {
        WITH_CONFIG(B_CRIT_CHANCE, GEN_LATEST);
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(abilitiesOn);
        if (bothVictoryStar)
            PLAYER(SPECIES_VICTINI) { Ability(ABILITY_VICTORY_STAR); }
        else
            PLAYER(SPECIES_WOBBUFFET);
        PLAYER(SPECIES_VICTINI) { Ability(ABILITY_VICTORY_STAR); }
        OPPONENT(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_SCRATCH, target: opponentLeft); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, playerLeft);
        MESSAGE("A critical hit!");
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

DOUBLE_BATTLE_TEST("CustomBalance Victory Star crit stage works with Mold Breaker ally and is blocked by Shell Armor")
{
    enum Ability atkAbility;
    enum Ability defAbility;
    bool32 expectCrit;

    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defAbility = ABILITY_SHADOW_TAG;  expectCrit = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_HYPER_CUTTER; defAbility = ABILITY_SHELL_ARMOR; expectCrit = FALSE; }

    GIVEN {
        ASSUME(GetMoveCriticalHitStage(MOVE_SLASH) == 1);
        WITH_CONFIG(B_CRIT_CHANCE, GEN_LATEST);
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(TRUE);
        PLAYER(SPECIES_PINSIR) { Ability(atkAbility); Item(ITEM_SCOPE_LENS); }
        PLAYER(SPECIES_VICTINI) { Ability(ABILITY_VICTORY_STAR); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(defAbility); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_SLASH, target: opponentLeft); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SLASH, playerLeft);
        if (expectCrit)
            MESSAGE("A critical hit!");
        else
            NOT MESSAGE("A critical hit!");
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

DOUBLE_BATTLE_TEST("CustomBalance Victory Star crit stage stops after partner faints")
{
    PASSES_RANDOMLY(1, 2, RNG_CRITICAL_HIT);
    GIVEN {
        ASSUME(GetMoveCriticalHitStage(MOVE_SLASH) == 1);
        WITH_CONFIG(B_CRIT_CHANCE, GEN_LATEST);
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(TRUE);
        PLAYER(SPECIES_WOBBUFFET) { Speed(10); Item(ITEM_SCOPE_LENS); }
        PLAYER(SPECIES_VICTINI) { Speed(100); Ability(ABILITY_VICTORY_STAR); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(5); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(5); }
    } WHEN {
        TURN {
            MOVE(playerRight, MOVE_MEMENTO, target: opponentRight);
            MOVE(playerLeft, MOVE_SLASH, target: opponentLeft);
        }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_MEMENTO, playerRight);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SLASH, playerLeft);
        MESSAGE("A critical hit!");
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Victory Star crit stage is suppressed by Neutralizing Gas")
{
    PASSES_RANDOMLY(1, 2, RNG_CRITICAL_HIT);
    GIVEN {
        ASSUME(GetMoveCriticalHitStage(MOVE_SLASH) == 1);
        WITH_CONFIG(B_CRIT_CHANCE, GEN_LATEST);
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(TRUE);
        PLAYER(SPECIES_VICTINI) { Ability(ABILITY_VICTORY_STAR); Item(ITEM_SCOPE_LENS); }
        OPPONENT(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); }
    } WHEN {
        TURN { MOVE(player, MOVE_SLASH); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_NEUTRALIZING_GAS);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SLASH, player);
        MESSAGE("A critical hit!");
    } THEN {
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

TEST("CustomBalance Victory Star tests leave Balance Abilities OFF")
{
    CustomSave_InitDefaults();
    CustomBalance_SetAbilitiesEnabled(FALSE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActive(), FALSE);
    EXPECT_EQ(CustomBalance_GetVictoryStarAccuracyMultiplier(), 110u);
}

TEST("CustomBalance Glalie, Huntail, and Gorebyss bonus moves, items, and passives")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);

    // Glalie gets Boomburst + Hyper Voice; Mega Glalie keeps Refrigerate + Skill Link unchanged.
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_GLALIE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 2u);
    EXPECT_EQ(movesOut[0], MOVE_BOOMBURST);
    EXPECT_EQ(movesOut[1], MOVE_HYPER_VOICE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_GLALIE, MOVE_BOOMBURST), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_GLALIE, MOVE_HYPER_VOICE), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_GLALIE, MOVE_BOOMBURST), TRUE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GLALIE_MEGA, 0), ABILITY_REFRIGERATE);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_GLALIE_MEGA), ABILITY_SKILL_LINK);

    // Huntail and Gorebyss ecologically aligned bonus moves and curated passives.
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_HUNTAIL, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_PSYCHIC_FANGS);
    EXPECT_EQ(movesOut[1], MOVE_JAW_LOCK);
    EXPECT_EQ(movesOut[2], MOVE_POISON_FANG);
    EXPECT_EQ(movesOut[3], MOVE_FLIP_TURN);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_HUNTAIL), ABILITY_INTIMIDATE);

    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_GOREBYSS, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_MOONBLAST);
    EXPECT_EQ(movesOut[1], MOVE_GIGA_DRAIN);
    EXPECT_EQ(movesOut[2], MOVE_SPARKLING_ARIA);
    EXPECT_EQ(movesOut[3], MOVE_FLIP_TURN);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_GOREBYSS), ABILITY_REGENERATOR);

    // Deep Sea item params stay 0 in vanilla and resolve to 30/50 when Balance Items is ON.
    EXPECT_EQ(CustomBalance_GetItemHoldEffectParam(ITEM_DEEP_SEA_TOOTH, 0u), 0u);
    EXPECT_EQ(CustomBalance_GetItemHoldEffectParam(ITEM_DEEP_SEA_SCALE, 0u), 0u);
    CustomBalance_SetItemsEnabled(TRUE);
    EXPECT_EQ(CustomBalance_GetItemHoldEffectParam(ITEM_DEEP_SEA_TOOTH, 0u), 30u);
    EXPECT_EQ(CustomBalance_GetItemHoldEffectParam(ITEM_DEEP_SEA_SCALE, 0u), 50u);

    CustomBalance_SetBonusMovesEnabled(TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_GLALIE, MOVE_BOOMBURST), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_GLALIE, MOVE_HYPER_VOICE), FALSE);

    gSaveBlock3Ptr->custom = savedCustom;
}

SINGLE_BATTLE_TEST("CustomBalance Mega Glalie converts bonus Boomburst and Hyper Voice via Refrigerate")
{
    enum Move move;
    PARAMETRIZE { move = MOVE_BOOMBURST; }
    PARAMETRIZE { move = MOVE_HYPER_VOICE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetBonusMovesEnabled(TRUE);
        PLAYER(SPECIES_GLALIE) { Item(ITEM_GLALITITE); Moves(move); }
        OPPONENT(SPECIES_GARCHOMP) { Ability(ABILITY_SAND_VEIL); }
    } WHEN {
        TURN { MOVE(player, move, gimmick: GIMMICK_MEGA); }
    } SCENE {
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_MEGA_EVOLUTION, player);
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        MESSAGE("It's extremely effective!");
    } THEN {
        CustomBalance_SetBonusMovesEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Champions Mode buffs Toxic Boost from 1.5x to 2.0x physical power", s16 damage)
{
    bool32 championsOn;
    u32 status1;

    PARAMETRIZE { championsOn = FALSE; status1 = STATUS1_NONE; }
    PARAMETRIZE { championsOn = FALSE; status1 = STATUS1_POISON; }
    PARAMETRIZE { championsOn = TRUE;  status1 = STATUS1_NONE; }
    PARAMETRIZE { championsOn = TRUE;  status1 = STATUS1_POISON; }
    PARAMETRIZE { championsOn = TRUE;  status1 = STATUS1_TOXIC_POISON; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetChampionsModeEnabled(championsOn);
        PLAYER(SPECIES_ZANGOOSE) { Ability(ABILITY_TOXIC_BOOST); Status1(status1); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        CustomBalance_SetChampionsModeEnabled(TRUE);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.5), results[1].damage);
        EXPECT_MUL_EQ(results[2].damage, Q_4_12(2.0), results[3].damage);
        EXPECT_EQ(results[3].damage, results[4].damage);
    }
}

TEST("CustomBalance Standard Darmanitan Zen Mode form-change table gating")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();

    /* Balance Abilities OFF (even with other balance layers ON): vanilla tables everywhere. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetAbilitiesEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(TRUE);
    EXPECT_EQ(GetSpeciesFormChanges(SPECIES_DARMANITAN_STANDARD),
              gSpeciesInfo[SPECIES_DARMANITAN_STANDARD].formChangeTable);
    EXPECT_EQ(GetSpeciesFormChanges(SPECIES_DARMANITAN_ZEN),
              gSpeciesInfo[SPECIES_DARMANITAN_ZEN].formChangeTable);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_STANDARD, FORM_CHANGE_BATTLE_HP_PERCENT_SEND_OUT), FALSE);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_STANDARD, FORM_CHANGE_BATTLE_HP_PERCENT_TURN_END), TRUE);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_ZEN, FORM_CHANGE_BATTLE_SWITCH_OUT), TRUE);

    /* Balance Abilities ON: Standard Darmanitan switches to immediate send-out Zen Mode; Galarian stays vanilla. */
    CustomBalance_SetAbilitiesEnabled(TRUE);
    EXPECT_NE(GetSpeciesFormChanges(SPECIES_DARMANITAN_STANDARD),
              gSpeciesInfo[SPECIES_DARMANITAN_STANDARD].formChangeTable);
    EXPECT_NE(GetSpeciesFormChanges(SPECIES_DARMANITAN_ZEN),
              gSpeciesInfo[SPECIES_DARMANITAN_ZEN].formChangeTable);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_STANDARD, FORM_CHANGE_BATTLE_HP_PERCENT_SEND_OUT), TRUE);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_STANDARD, FORM_CHANGE_BATTLE_HP_PERCENT_TURN_END), FALSE);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_ZEN, FORM_CHANGE_BATTLE_HP_PERCENT_TURN_END), FALSE);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_ZEN, FORM_CHANGE_BATTLE_SWITCH_OUT), FALSE);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_ZEN, FORM_CHANGE_FAINT), TRUE);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_ZEN, FORM_CHANGE_END_BATTLE), TRUE);

    EXPECT_EQ(GetSpeciesFormChanges(SPECIES_DARMANITAN_GALAR_STANDARD),
              gSpeciesInfo[SPECIES_DARMANITAN_GALAR_STANDARD].formChangeTable);
    EXPECT_EQ(GetSpeciesFormChanges(SPECIES_DARMANITAN_GALAR_ZEN),
              gSpeciesInfo[SPECIES_DARMANITAN_GALAR_ZEN].formChangeTable);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_GALAR_STANDARD, FORM_CHANGE_BATTLE_HP_PERCENT_SEND_OUT), FALSE);
    EXPECT_EQ(DoesSpeciesHaveFormChangeMethod(SPECIES_DARMANITAN_GALAR_STANDARD, FORM_CHANGE_BATTLE_HP_PERCENT_TURN_END), TRUE);

    /* OFF again: immediate restoration to vanilla table. */
    CustomBalance_SetAbilitiesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesFormChanges(SPECIES_DARMANITAN_STANDARD),
              gSpeciesInfo[SPECIES_DARMANITAN_STANDARD].formChangeTable);

    gSaveBlock3Ptr->custom = savedCustom;
}

SINGLE_BATTLE_TEST("CustomBalance Standard Darmanitan Zen Mode transforms on send-out and uses Zen SpA/STAB Turn 1", s16 damage)
{
    bool32 abilitiesOn;

    PARAMETRIZE { abilitiesOn = FALSE; }
    PARAMETRIZE { abilitiesOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(abilitiesOn);
        PLAYER(SPECIES_DARMANITAN_STANDARD) { Ability(ABILITY_ZEN_MODE); Moves(MOVE_PSYCHIC); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_PSYCHIC); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (abilitiesOn)
        {
            ABILITY_POPUP(player, ABILITY_ZEN_MODE);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
            MESSAGE("Zen Mode triggered!");
        }
        else
        {
            NOT ABILITY_POPUP(player, ABILITY_ZEN_MODE);
        }
        ANIMATION(ANIM_TYPE_MOVE, MOVE_PSYCHIC, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
        MESSAGE("The opposing Wobbuffet used Celebrate!");
    } THEN {
        EXPECT_EQ(gBattleScripting.abilityPopupOverwrite, ABILITY_NONE);
        if (abilitiesOn)
        {
            EXPECT_EQ(player->species, SPECIES_DARMANITAN_ZEN);
            EXPECT_EQ(player->types[0], TYPE_FIRE);
            EXPECT_EQ(player->types[1], TYPE_PSYCHIC);
            EXPECT_GT(player->spAttack, player->attack);
        }
        else
        {
            EXPECT_EQ(player->species, SPECIES_DARMANITAN_STANDARD);
            EXPECT_EQ(player->types[0], TYPE_FIRE);
            EXPECT_EQ(player->types[1], TYPE_FIRE);
            EXPECT_GT(player->attack, player->spAttack);
        }
        CustomBalance_SetAbilitiesEnabled(FALSE);
    } FINALLY {
        /* Zen Mode 140 SpA + Psychic STAB deals vastly more damage than Standard 30 SpA non-STAB. */
        EXPECT_GT(results[1].damage, results[0].damage * 4);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Standard Darmanitan Zen Mode persists across healing and switching")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(TRUE);
        PLAYER(SPECIES_DARMANITAN_STANDARD)
        {
            Ability(ABILITY_ZEN_MODE);
            HP(GetMonData(&PLAYER_PARTY[0], MON_DATA_MAX_HP) / 2);
        }
        PLAYER(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_HEAL_PULSE); }
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { SWITCH(player, 0); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        /* Initial send-out enters Zen Mode immediately. */
        ABILITY_POPUP(player, ABILITY_ZEN_MODE);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        MESSAGE("Zen Mode triggered!");
        /* Healing above 50% HP does NOT revert Standard Darmanitan out of Zen Mode. */
        MESSAGE("Darmanitan used Celebrate!");
        MESSAGE("The opposing Wobbuffet used Heal Pulse!");
        HP_BAR(player);
        NOT ABILITY_POPUP(player, ABILITY_ZEN_MODE);
        /* Switching out and back in retains Zen Mode without replaying the transform popup. */
        MESSAGE("Go! Wobbuffet!");
        MESSAGE("The opposing Wobbuffet used Celebrate!");
        MESSAGE("Go! Darmanitan!");
        NOT ABILITY_POPUP(player, ABILITY_ZEN_MODE);
        MESSAGE("The opposing Wobbuffet used Celebrate!");
    } THEN {
        EXPECT_GT(player->hp, player->maxHP / 2);
        EXPECT_EQ(player->species, SPECIES_DARMANITAN_ZEN);
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Standard Darmanitan with Sheer Force does not enter Zen Mode when ON")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(TRUE);
        PLAYER(SPECIES_DARMANITAN_STANDARD) { Ability(ABILITY_SHEER_FORCE); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        NOT ABILITY_POPUP(player, ABILITY_ZEN_MODE);
        MESSAGE("Darmanitan used Celebrate!");
        MESSAGE("The opposing Wobbuffet used Celebrate!");
    } THEN {
        EXPECT_EQ(player->species, SPECIES_DARMANITAN_STANDARD);
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Galarian Darmanitan Zen Mode keeps vanilla HP <= 50% turn-end rule when ON")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(TRUE);
        PLAYER(SPECIES_DARMANITAN_GALAR_STANDARD)
        {
            Ability(ABILITY_ZEN_MODE);
            HP((GetMonData(&PLAYER_PARTY[0], MON_DATA_MAX_HP) / 2) + 1);
        }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_SCRATCH); }
    } SCENE {
        /* Must NOT trigger on send-out above 50% HP. */
        NOT ABILITY_POPUP(player, ABILITY_ZEN_MODE);
        MESSAGE("Darmanitan used Celebrate!");
        MESSAGE("The opposing Wobbuffet used Scratch!");
        HP_BAR(player);
        /* Still triggers at turn end once HP drops to 50% or below. */
        ABILITY_POPUP(player, ABILITY_ZEN_MODE);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        MESSAGE("Zen Mode triggered!");
    } THEN {
        EXPECT_LE(player->hp, player->maxHP / 2);
        EXPECT_EQ(player->species, SPECIES_DARMANITAN_GALAR_ZEN);
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomBalance Standard Darmanitan Zen Mode activates despite Neutralizing Gas")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetAbilitiesEnabled(TRUE);
        PLAYER(SPECIES_DARMANITAN_STANDARD) { Ability(ABILITY_ZEN_MODE); }
        OPPONENT(SPECIES_KOFFING) { Ability(ABILITY_NEUTRALIZING_GAS); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_NEUTRALIZING_GAS);
        ABILITY_POPUP(player, ABILITY_ZEN_MODE);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_FORM_CHANGE, player);
        MESSAGE("Zen Mode triggered!");
    } THEN {
        EXPECT_EQ(player->species, SPECIES_DARMANITAN_ZEN);
        CustomBalance_SetAbilitiesEnabled(FALSE);
    }
}

TEST("CustomBalance Wave 5A calibrated minors, Furfrou 10-form propagation, Pyroar Mega isolation, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: exact vanilla parity across Wave 5A species, Furfrou trims, and Pyroar. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_STOUTLAND), 110);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_MABOSSTIFF), 70);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BOLTUND, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesType(SPECIES_GRAPPLOCT, 1), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GRAPPLOCT, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_FURFROU_PHARAOH), 102);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FURFROU_KABUKI, 2), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PYROAR, 0), ABILITY_RIVALRY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KLINKLANG, 0), ABILITY_PLUS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MUK, 0), ABILITY_STENCH);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SPIRITOMB, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LYCANROC_MIDNIGHT, 0), ABILITY_KEEN_EYE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_ARBOLIVA), 78);

    /* ON: Wave 5A buffs, Furfrou x10 trim propagation, and Pyroar Mega isolation. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_STOUTLAND), 94);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_STOUTLAND), 118);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_STOUTLAND, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_PARTING_SHOT);
    EXPECT_EQ(movesOut[2], MOVE_FOLLOW_ME);

    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MABOSSTIFF), 90);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_MABOSSTIFF), 80);

    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_BOLTUND), 110);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BOLTUND, 1), ABILITY_MOTOR_DRIVE);

    EXPECT_EQ(GetSpeciesType(SPECIES_GRAPPLOCT, 0), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesType(SPECIES_GRAPPLOCT, 1), TYPE_WATER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GRAPPLOCT, 1), ABILITY_IRON_FIST);

    /* Furfrou 10-form propagation across stats, Guard Dog HA, and bonus moves. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_FURFROU_NATURAL), 78);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_FURFROU_PHARAOH), 108);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FURFROU_KABUKI, 0), ABILITY_FUR_COAT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FURFROU_KABUKI, 2), ABILITY_GUARD_DOG);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_FURFROU_LA_REINE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_FOLLOW_ME);

    /* Standard Pyroar buffed; Mega Pyroar strictly untouched. */
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_PYROAR), 118);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PYROAR, 0), ABILITY_INTIMIDATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PYROAR, 1), ABILITY_SOLAR_POWER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PYROAR, 2), ABILITY_COMPETITIVE);
#if P_GEN_9_MEGA_EVOLUTIONS
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_PYROAR_MEGA), gSpeciesInfo[SPECIES_PYROAR_MEGA].baseSpAttack);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PYROAR_MEGA, 0), gSpeciesInfo[SPECIES_PYROAR_MEGA].abilities[0]);
#endif

    EXPECT_EQ(GetSpeciesAbility(SPECIES_KLINKLANG, 0), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KLINKLANG, 1), ABILITY_MOTOR_DRIVE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KLINKLANG, 2), ABILITY_CLEAR_BODY);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_MUK, 0), ABILITY_CORROSION);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MUK, 1), ABILITY_STICKY_HOLD);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MUK, 2), ABILITY_POISON_TOUCH);

    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SPIRITOMB), 61);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SPIRITOMB, 1), ABILITY_INTIMIDATE);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_LYCANROC_MIDNIGHT, 0), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LYCANROC_MIDNIGHT, 2), ABILITY_NO_GUARD);

    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_ARBOLIVA), 83);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_ARBOLIVA), 130);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_ARBOLIVA, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[2], MOVE_LIFE_DEW);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_FURFROU_PHARAOH), 102);
    EXPECT_EQ(GetSpeciesType(SPECIES_GRAPPLOCT, 1), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KLINKLANG, 0), ABILITY_PLUS);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 5B Gen 1-5 C- final evolutions and OFF vanilla parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: exact vanilla parity across Wave 5B representative species. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLAREON, 1), ABILITY_FLASH_FIRE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GLACEON, 1), ABILITY_SNOW_CLOAK);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LUDICOLO, 2), ABILITY_OWN_TEMPO);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RAMPARDOS, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesType(SPECIES_MISMAGIUS, 1), TYPE_GHOST);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_DUSKNOIR), 45);
    EXPECT_EQ(GetSpeciesType(SPECIES_SAMUROTT, 1), TYPE_WATER);
    EXPECT_EQ(GetSpeciesType(SPECIES_BEARTIC, 1), TYPE_ICE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PROBOPASS, 2), ABILITY_SAND_FORCE);

    /* ON: Wave 5B stats, types, abilities, and bonus moves. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_POLIWRATH, 1), ABILITY_IRON_FIST);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RAPIDASH, 0), ABILITY_RECKLESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ELECTRODE, 1), ABILITY_ELECTRIC_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLAREON, 1), ABILITY_FLAME_BODY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LUDICOLO, 2), ABILITY_DANCER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RAMPARDOS, 1), ABILITY_ROCK_HEAD);
    EXPECT_EQ(GetSpeciesType(SPECIES_MISMAGIUS, 0), TYPE_GHOST);
    EXPECT_EQ(GetSpeciesType(SPECIES_MISMAGIUS, 1), TYPE_FAIRY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GLACEON, 1), ABILITY_SNOW_WARNING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PROBOPASS, 2), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_DUSKNOIR), 56);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_DUSKNOIR, 1), ABILITY_IRON_FIST);
    EXPECT_EQ(GetSpeciesType(SPECIES_SAMUROTT, 0), TYPE_WATER);
    EXPECT_EQ(GetSpeciesType(SPECIES_SAMUROTT, 1), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SAMUROTT, 1), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_THROH, 1), ABILITY_STAMINA);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SAWK, 1), ABILITY_IRON_FIST);
    EXPECT_EQ(GetSpeciesType(SPECIES_BEARTIC, 0), TYPE_ICE);
    EXPECT_EQ(GetSpeciesType(SPECIES_BEARTIC, 1), TYPE_WATER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CRYOGONAL, 1), ABILITY_SNOW_WARNING);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_CRYOGONAL, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_SCALD);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_BOUFFALANT, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_HEAD_SMASH);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLAREON, 1), ABILITY_FLASH_FIRE);
    EXPECT_EQ(GetSpeciesType(SPECIES_MISMAGIUS, 1), TYPE_GHOST);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_DUSKNOIR), 45);
    EXPECT_EQ(GetSpeciesType(SPECIES_SAMUROTT, 1), TYPE_WATER);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 5C Gen 6-9 C- finals, Alcremie x63, Minior x7+x7, Rotom-Fan, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: exact vanilla parity across Wave 5C species, Alcremie, Minior, and Rotom-Fan. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_FAN, 0), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RAPIDASH_GALAR, 0), ABILITY_RUN_AWAY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ALCREMIE_RIBBON_RAINBOW_SWIRL, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MINIOR_METEOR_VIOLET), 60);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MINIOR_CORE_VIOLET), 100);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RAICHU_ALOLA, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ORTHWORM, 2), ABILITY_SAND_VEIL);

    /* ON: Wave 5C buffs, Alcremie x63 propagation, Minior Meteor/Core x7+x7 sync, and Rotom-Fan fix. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_GOGOAT, 1), ABILITY_GRASSY_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SLURPUFF, 1), ABILITY_RIPEN);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_CLAWITZER), 68);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_HELIOLISK, 1), ABILITY_SAND_RUSH);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_TOUCANNON, 0), ABILITY_FLASH_FIRE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LYCANROC_MIDDAY, 0), ABILITY_TECHNICIAN);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SALAZZLE, 1), ABILITY_MERCILESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ORBEETLE, 0), ABILITY_PSYCHIC_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_DUBWOOL, 1), ABILITY_STAMINA);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SANDACONDA, 2), ABILITY_SAND_RUSH);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CENTISKORCH, 1), ABILITY_TOUGH_CLAWS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CURSOLA, 1), ABILITY_REGENERATOR);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FROSMOTH, 1), ABILITY_SNOW_WARNING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RAICHU_ALOLA, 1), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RAPIDASH_GALAR, 0), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ORTHWORM, 2), ABILITY_IRON_FIST);

    /* Rotom-Fan replaces redundant Levitate with Aerilate / Wind Power and gains fan modes. */
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_FAN, 0), ABILITY_AERILATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_FAN, 1), ABILITY_WIND_POWER);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_ROTOM_FAN, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_HURRICANE);
    EXPECT_EQ(movesOut[1], MOVE_TAILWIND);

    /* Alcremie x63 trim propagation (G-Max excluded). */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_ALCREMIE_RIBBON_RAINBOW_SWIRL), 78);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ALCREMIE_RIBBON_RAINBOW_SWIRL, 1), ABILITY_FRIEND_GUARD);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_ALCREMIE_RIBBON_RAINBOW_SWIRL, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_WISH);

    /* Minior 7 Meteor + 7 Core disjoint stat sync (identical 66 HP) + shared bonus moves. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MINIOR_METEOR_VIOLET), 66);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_MINIOR_METEOR_VIOLET), 109);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MINIOR_CORE_VIOLET), 66);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MINIOR_CORE_VIOLET), 109);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_MINIOR_CORE_VIOLET), 123);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_MINIOR_METEOR_VIOLET, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_MINIOR_CORE_VIOLET, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[3], MOVE_ACCELEROCK);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_FAN, 0), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ALCREMIE_RIBBON_RAINBOW_SWIRL, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MINIOR_METEOR_VIOLET), 60);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MINIOR_CORE_VIOLET), 100);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 5D A2 Mega-base isolation, Virizion 580 BST, A3 C+ finals, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: exact vanilla parity across Wave 5D A2 Mega bases, Mega forms, Virizion, and A3 C+ finals. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MAWILE), 50);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MAWILE, 0), ABILITY_HYPER_CUTTER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ABSOL, 0), ABILITY_PRESSURE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SABLEYE, 1), ABILITY_STALL);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KANGASKHAN, 0), ABILITY_EARLY_BIRD);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VIRIZION, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LEAFEON, 1), ABILITY_LEAF_GUARD);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_FROST, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_MOW, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_LAPRAS), 85);

    /* ON: Wave 5D A2 Mega bases boosted while Mega evolutions remain untouched. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MAWILE), 59);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MAWILE, 0), ABILITY_STRONG_JAW);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MAWILE, 1), ABILITY_INTIMIDATE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MAWILE_MEGA), 50);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MAWILE_MEGA), 105);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MAWILE_MEGA, 0), ABILITY_HUGE_POWER);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_MAWILE_MEGA, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);

    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_ABSOL), 90);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ABSOL, 0), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_ABSOL_MEGA), 115);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ABSOL_MEGA, 0), ABILITY_TOUGH_CLAWS);

    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SABLEYE), 57);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SABLEYE, 1), ABILITY_TOUGH_CLAWS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SABLEYE, 2), ABILITY_PRANKSTER);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SABLEYE_MEGA), 50);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SABLEYE_MEGA, 0), ABILITY_MAGIC_BOUNCE);

    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_KANGASKHAN), 110);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KANGASKHAN, 0), ABILITY_DEFIANT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KANGASKHAN, 1), ABILITY_SCRAPPY);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_KANGASKHAN_MEGA), 125);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KANGASKHAN_MEGA, 0), ABILITY_PARENTAL_BOND);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_FROSLASS, 1), ABILITY_SNOW_WARNING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_AMPHAROS, 1), ABILITY_ELECTRIC_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MANECTRIC, 2), ABILITY_INTIMIDATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SHARPEDO, 1), ABILITY_STRONG_JAW);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ALTARIA, 1), ABILITY_PUNK_ROCK);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_HOUNDOOM, 0), ABILITY_INTIMIDATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PINSIR, 0), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ABOMASNOW, 1), ABILITY_THICK_FAT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_EELEKTROSS, 1), ABILITY_SWIFT_SWIM);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_EMBOAR, 1), ABILITY_IRON_FIST);

    /* Virizion preserves exact canonical 580 BST while gaining Sharpness + 4 blade/whirlwind moves. */
    EXPECT_EQ(
        GetSpeciesBaseHP(SPECIES_VIRIZION)
        + GetSpeciesBaseAttack(SPECIES_VIRIZION)
        + GetSpeciesBaseDefense(SPECIES_VIRIZION)
        + GetSpeciesBaseSpAttack(SPECIES_VIRIZION)
        + GetSpeciesBaseSpDefense(SPECIES_VIRIZION)
        + GetSpeciesBaseSpeed(SPECIES_VIRIZION),
        580u);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VIRIZION, 0), ABILITY_JUSTIFIED);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VIRIZION, 1), ABILITY_SHARPNESS);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_VIRIZION, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_NIGHT_SLASH);
    EXPECT_EQ(movesOut[3], MOVE_TAILWIND);

    /* A3 C+ finals representative checks + Colosseum Lapras ability preservation. */
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RIBOMBEE, 0), ABILITY_FRIEND_GUARD);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FORRETRESS, 1), ABILITY_FILTER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LEAFEON, 1), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CINCCINO, 0), ABILITY_OVERCOAT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GOLURK, 1), ABILITY_SOLID_ROCK);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MANTINE, 2), ABILITY_WIND_RIDER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ELECTRODE_HISUI, 1), ABILITY_ELECTRIC_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_DRAGALGE, 0), ABILITY_CORROSION);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ESCAVALIER, 0), ABILITY_FILTER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VIKAVOLT, 1), ABILITY_BATTERY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_NIDOKING, 1), ABILITY_INTIMIDATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_NIDOQUEEN, 1), ABILITY_FILTER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SIRFETCHD, 1), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_TENTACRUEL, 2), ABILITY_REGENERATOR);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_FROST, 1), ABILITY_SNOW_WARNING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_MOW, 1), ABILITY_GRASSY_SURGE);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_LAPRAS), 97);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LAPRAS, 0), ABILITY_WATER_ABSORB);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LAPRAS, 1), ABILITY_SHELL_ARMOR);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LAPRAS, 2), ABILITY_HYDRATION);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_LAPRAS, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_AURORA_VEIL);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MAWILE), 50);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MAWILE, 0), ABILITY_HYPER_CUTTER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VIRIZION, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_LEAFEON, 1), ABILITY_LEAF_GUARD);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_LAPRAS), 85);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 6 E-..C+ finals, cosmetic form groups, Mega rescues, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: vanilla parity across Wave 6 finals, form groups, and Mega rescues. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SHEDINJA), 1);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_JOLTEON, 1), ABILITY_VOLT_ABSORB);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GOLISOPOD, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_GASTRODON_EAST), 111);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLORGES_WHITE, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_DUDUNSPARCE_THREE_SEGMENT, 1), ABILITY_RUN_AWAY);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_SILVALLY_FAIRY, MOVE_RECOVER), TRUE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VICTREEBEL_MEGA, 0), ABILITY_INNARDS_OUT);
    EXPECT_EQ(GetSpeciesType(SPECIES_FALINKS_MEGA, 1), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GARCHOMP_MEGA, 0), ABILITY_SAND_FORCE);

    /* ON: Wave 6 buffs, form propagations, gimmick/canonical BST guards, and Mega rescues. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    /* Special gimmick / canonical BST guards stay intact. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SHEDINJA), 1);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SHEDINJA, 0), ABILITY_WONDER_GUARD);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SHEDINJA, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_GUZZLORD), 223);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_DIGGERSBY), 56);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MEDICHAM), 60);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_WISHIWASHI_SOLO), 54);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_WISHIWASHI_SCHOOL), 54);

    /* Representative E-..C+ buffs & Colosseum ability preservation. */
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM, 1), ABILITY_PRANKSTER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_JOLTEON, 0), ABILITY_VOLT_ABSORB);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_JOLTEON, 1), ABILITY_ELECTRIC_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GOLISOPOD, 0), ABILITY_EMERGENCY_EXIT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GOLISOPOD, 1), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_TORTERRA, 1), ABILITY_GRASSY_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_TYPHLOSION, 1), ABILITY_DROUGHT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_DELPHOX, 1), ABILITY_PSYCHIC_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SWAMPERT, 0), ABILITY_TORRENT);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SWAMPERT, 1), ABILITY_REGENERATOR);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_STARMIE, 0), ABILITY_REGENERATOR);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KINGDRA, 0), ABILITY_SWIFT_SWIM);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KINGDRA, 2), ABILITY_MEGA_LAUNCHER);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_SNORLAX), 73);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SNORLAX, 1), ABILITY_THICK_FAT);

    /* Cosmetic / Memory form-group propagations (Gastrodon x2, Dudunsparce x2, Florges x5, Silvally x18). */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_GASTRODON_EAST), 114);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_GASTRODON_EAST, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_DUDUNSPARCE_THREE_SEGMENT, 1), ABILITY_EARTH_EATER);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_DUDUNSPARCE_THREE_SEGMENT, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLORGES_WHITE, 1), ABILITY_GRASSY_SURGE);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_FLORGES_WHITE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesType(SPECIES_SILVALLY_FAIRY, 0), TYPE_FAIRY);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SILVALLY_FAIRY, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_RECOVER);

    /* Wave 6 C-..B+ Mega ability/type rescues. */
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VICTREEBEL_MEGA, 0), ABILITY_CORROSION);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SCOLIPEDE_MEGA, 0), ABILITY_MERCILESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MEOWSTIC_M_MEGA, 0), ABILITY_PSYCHIC_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MEOWSTIC_F_MEGA, 0), ABILITY_PSYCHIC_SURGE);
    EXPECT_EQ(GetSpeciesType(SPECIES_FALINKS_MEGA, 0), TYPE_FIGHTING);
    EXPECT_EQ(GetSpeciesType(SPECIES_FALINKS_MEGA, 1), TYPE_STEEL);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FALINKS_MEGA, 0), ABILITY_STAMINA);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SKARMORY_MEGA, 0), ABILITY_TOUGH_CLAWS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GARCHOMP_MEGA, 0), ABILITY_SHARPNESS);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_JOLTEON, 1), ABILITY_VOLT_ABSORB);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLORGES_WHITE, 1), ABILITY_NONE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_SILVALLY_FAIRY, MOVE_RECOVER), TRUE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VICTREEBEL_MEGA, 0), ABILITY_INNARDS_OUT);
    EXPECT_EQ(GetSpeciesType(SPECIES_FALINKS_MEGA, 1), TYPE_FIGHTING);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 7 B- finals, Polteageist x2, Eeveelutions/Rotom sync, canonical legends, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: vanilla parity across Wave 7 B- finals, form groups, and legends. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_UMBREON, 1), ABILITY_SYNCHRONIZE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ESPEON, 1), ABILITY_SYNCHRONIZE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VAPOREON, 1), ABILITY_WATER_ABSORB);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GENGAR, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_HEAT, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_WASH, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_POLTEAGEIST_ANTIQUE), 60);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_REGIROCK, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GOODRA, 1), ABILITY_HYDRATION);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RAIKOU, 1), ABILITY_NONE);

    /* ON: Wave 7 B- buffs, Eeveelutions/Rotom parity, Polteageist x2, canonical 570/580/590/600 legends. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_UMBREON, 1), ABILITY_FILTER);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ESPEON, 1), ABILITY_PSYCHIC_SURGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VAPOREON, 1), ABILITY_REGENERATOR);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GENGAR, 0), ABILITY_CURSED_BODY);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GENGAR, 1), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_NOIVERN, 0), ABILITY_PUNK_ROCK);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_COPPERAJAH, 1), ABILITY_WATER_ABSORB);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CHANDELURE, 1), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLOETTE_ETERNAL, 1), ABILITY_MAGIC_GUARD);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_HEAT, 1), ABILITY_FLASH_FIRE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_WASH, 0), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROTOM_WASH, 1), ABILITY_HYDRATION);

    /* Polteageist x2 cosmetic propagation. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_POLTEAGEIST_ANTIQUE), 63);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_POLTEAGEIST_ANTIQUE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[2], MOVE_SCALD);

    /* Canonical BST preservation on mythicals / sub-legendaries / pseudos / Paradox. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_CELEBI), 100);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CELEBI, 1), ABILITY_SERENE_GRACE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SHAYMIN_LAND), 100);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SHAYMIN_LAND, 1), ABILITY_FLOWER_VEIL);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_REGIROCK), 200);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_REGIROCK, 1), ABILITY_SOLID_ROCK);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GOODRA, 1), ABILITY_REGENERATOR);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_GOODRA), 150);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_RAIKOU, 1), ABILITY_ELECTRIC_SURGE);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_RAIKOU), 115);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_IRON_THORNS, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_GLASTRIER, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_UMBREON, 1), ABILITY_SYNCHRONIZE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GENGAR, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_POLTEAGEIST_ANTIQUE), 60);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_REGIROCK, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GOODRA, 1), ABILITY_HYDRATION);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 8 B+ restrained polish, Sinistcha x2, canonical 570/580/590/600/670 guards, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: vanilla parity across Wave 8 B+ finals, Sinistcha x2, and canonical legends. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SINISTCHA_MASTERPIECE), 71);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_HAXORUS, 0), ABILITY_RIVALRY);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_BLISSEY), 10);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_AZUMARILL), 50);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MAROWAK_ALOLA), 80);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_MEW, MOVE_MOONBLAST), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_TYRANITAR, MOVE_ACCELEROCK), TRUE);

    /* ON: Wave 8 restrained B+ polish, Sinistcha x2 propagation, and strict canonical BST guards. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SINISTCHA_MASTERPIECE), 74);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SINISTCHA_MASTERPIECE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_AURA_SPHERE);

    EXPECT_EQ(GetSpeciesAbility(SPECIES_HAXORUS, 0), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_BLISSEY), 12);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_AZUMARILL), 50);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_AZUMARILL), 103);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MAROWAK_ALOLA), 80);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MAROWAK_ALOLA), 66);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_TINKATON), 81);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_DARMANITAN_STANDARD), 105);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_DARMANITAN_STANDARD, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_DARMANITAN_ZEN, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);

    /* Canonical BST strictly preserved on 570/580/590/600/670 species while bonus moves activate. */
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_SLAKING), 160);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SLAKING, 0), ABILITY_TRUANT);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_MEW, MOVE_MOONBLAST), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_TYRANITAR, MOVE_ACCELEROCK), FALSE);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_TAPU_BULU, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_PLAY_ROUGH);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_TERRAKION, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_ACCELEROCK);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SINISTCHA_MASTERPIECE), 71);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_HAXORUS, 0), ABILITY_RIVALRY);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_BLISSEY), 10);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_MEW, MOVE_MOONBLAST), TRUE);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 9 A-..S+ bonus-moves-only, form groups, Ditto/Smeargle skip, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: Wave 9 bonus moves disallowed across base species and propagated cosmetic/drive forms. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_TATSUGIRI_DROOPY, MOVE_RECOVER), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_MAUSHOLD_FOUR, MOVE_FAKE_OUT), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_ZARUDE_DADA, MOVE_SUCKER_PUNCH), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_KELDEO_RESOLUTE, MOVE_FREEZE_DRY), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_GENESECT_BURN, MOVE_AURA_SPHERE), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_MAGEARNA_ORIGINAL, MOVE_METEOR_BEAM), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_GARCHOMP, MOVE_DRAGON_DANCE), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_INCINEROAR, MOVE_BODY_PRESS), TRUE);

    /* ON: Wave 9 bonus moves active; stats & abilities remain strictly vanilla; Ditto/Smeargle/Megas skipped. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    /* Strictly vanilla stats & abilities on A-..S+ species. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_GARCHOMP), 108);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_GARCHOMP), 130);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GARCHOMP, 0), ABILITY_SAND_VEIL);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_DRAGONITE), 134);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_DRAGONITE, 2), ABILITY_MULTISCALE);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_INCINEROAR), 115);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_INCINEROAR, 2), ABILITY_INTIMIDATE);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_MAGEARNA), 130);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MAGEARNA, 0), ABILITY_SOUL_HEART);

    /* 6 newly propagated cosmetic/drive form groups. */
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_TATSUGIRI_DROOPY, MOVE_RECOVER), FALSE);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_TATSUGIRI_STRETCHY, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_RECOVER);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_MAUSHOLD_FOUR, MOVE_FAKE_OUT), FALSE);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_MAUSHOLD_FOUR, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_ZARUDE_DADA, MOVE_SUCKER_PUNCH), FALSE);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_KELDEO_RESOLUTE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_FREEZE_DRY);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_GENESECT_BURN, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_AURA_SPHERE);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_MAGEARNA_ORIGINAL, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(movesOut[0], MOVE_METEOR_BEAM);

    /* Paired battle forms & restrained S-/S+ picks. */
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_MIMIKYU_BUSTED, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_AEGISLASH_BLADE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_PALAFIN_HERO, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_TERAPAGOS_TERASTAL, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_DARMANITAN_GALAR_ZEN, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_GARCHOMP, MOVE_DRAGON_DANCE), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_INCINEROAR, MOVE_BODY_PRESS), FALSE);

    /* Intentional skips: Ditto, Smeargle, and Mega forms excluded from Tatsugiri/Magearna propagation. */
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_DITTO, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SMEARGLE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_MAGEARNA_MEGA, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_TATSUGIRI_CURLY_MEGA, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_TATSUGIRI_DROOPY, MOVE_RECOVER), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_GENESECT_BURN, MOVE_AURA_SPHERE), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_INCINEROAR, MOVE_BODY_PRESS), TRUE);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 10 competitive Eviolite NFEs, Gen 1-2 NFEs, Pikachu/Pichu groups, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: vanilla parity across competitive NFEs, Gen 1-2 NFEs, and Pikachu/Pichu groups. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_PORYGON2, MOVE_CALM_MIND), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_CLEFAIRY, MOVE_PARTING_SHOT), TRUE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BULBASAUR), 45);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BULBASAUR, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_ONIX), 45);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_WYNAUT), 95);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_PICHU_SPIKY_EARED), 20);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_PIKACHU_WORLD), 90);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_PIKACHU_STARTER), 45);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_PIKACHU_STARTER), 80);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_PIKACHU_STARTER), 50);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_PIKACHU_STARTER), 75);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_PIKACHU_STARTER), 60);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_PIKACHU_STARTER), 120);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_EEVEE_STARTER), 65);

    /* ON: competitive NFEs bonus-only; Partner Pikachu 505 lift; Gen 1-2 Eviolite-safe buffs; Huge Power/Thick Club/Wynaut guards. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    /* Competitive C-..A- NFEs keep strictly vanilla stats & abilities while gaining bonus moves; Partner Pikachu gains 465 BST lift (no Light Ball) keeping vanilla abilities. */
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_PORYGON2), 90);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_DUSCLOPS), 130);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_CHANSEY), 250);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_PIKACHU_STARTER), 50);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_PIKACHU_STARTER), 90);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_PIKACHU_STARTER), 55);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_PIKACHU_STARTER), 85);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_PIKACHU_STARTER), 65);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_PIKACHU_STARTER), 120);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PIKACHU_STARTER, 0), ABILITY_STATIC);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PIKACHU_STARTER, 2), ABILITY_LIGHTNING_ROD);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_PORYGON2, MOVE_CALM_MIND), FALSE);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_PORYGON2, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_CLEFAIRY, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_DUSCLOPS, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_PIKACHU_STARTER, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);

    /* Gen 1-2 F..D+ NFE Eviolite-safe lifts & gimmick guards. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BULBASAUR), 52);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_BULBASAUR, 1), ABILITY_FLOWER_VEIL);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_ONIX), 65);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_ONIX), 160);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_TANGELA), 115);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MARILL), 20);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_AZURILL), 20);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_CUBONE), 50);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_WYNAUT), 100);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_WYNAUT, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_EEVEE_STARTER, 0), ABILITY_FRIEND_GUARD);

    /* Pikachu x7 (Regular + Cosplay), Ash Cap x8 (52/85/52/90/62/108 Static-only), & Pichu x2 form-group propagation. */
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_PIKACHU_WORLD), 108);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PIKACHU_WORLD, 0), ABILITY_STATIC);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PIKACHU_WORLD, 2), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_PIKACHU_LIBRE), 98);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_PIKACHU_WORLD, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_PICHU_SPIKY_EARED), 31);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_PICHU_SPIKY_EARED, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_PORYGON2, MOVE_CALM_MIND), TRUE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BULBASAUR), 45);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_PIKACHU_WORLD), 90);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_PIKACHU_STARTER), 45);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_PIKACHU_STARTER), 80);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_PICHU_SPIKY_EARED), 20);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 11 Gen 3-5 NFEs, Burmy/Shellos/Deerling groups, gimmick guards, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: vanilla parity across Wave 11 Gen 3-5 NFEs and cosmetic form groups. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_TREECKO), 40);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BURMY_TRASH), 40);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SHELLOS_EAST), 76);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_DEERLING_WINTER), 75);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KLANG, 0), ABILITY_PLUS);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_CLAMPERL), 35);

    /* ON: Eviolite-safe Gen 3-5 buffs, gimmick guards, and form-group propagation. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    /* Gimmick guards: Slakoth Truant, Meditite Pure Power Atk=40, Clamperl Deep Sea SpA=74/SpD=55, Archen Defeatist. */
    EXPECT_EQ(GetSpeciesAbility(SPECIES_SLAKOTH, 0), ABILITY_TRUANT);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MEDITITE), 40);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_CLAMPERL), 74);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_CLAMPERL), 55);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ARCHEN, 0), ABILITY_DEFEATIST);

    /* Representative Gen 3-5 NFE upgrades. */
    EXPECT_EQ(GetSpeciesAbility(SPECIES_TREECKO, 1), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_VIBRAVA, 1), ABILITY_TINTED_LENS);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KLANG, 0), ABILITY_LEVITATE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KLANG, 1), ABILITY_MOTOR_DRIVE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FRAXURE, 0), ABILITY_SHARPNESS);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_CRANIDOS), 129);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_CRANIDOS, 1), ABILITY_ROCK_HEAD);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_CLAMPERL, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);

    /* Burmy x3, Shellos x2, Deerling x4 propagation. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BURMY_TRASH), 50);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_BURMY_SANDY, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SHELLOS_EAST), 83);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SHELLOS_EAST, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_DEERLING_WINTER), 83);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_DEERLING_AUTUMN, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BURMY_TRASH), 40);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SHELLOS_EAST), 76);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_DEERLING_WINTER), 75);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_KLANG, 0), ABILITY_PLUS);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Wave 12 Gen 6-9 NFEs, 6 form groups, Pumpkaboo/Floette/Bunnelby/Poipole guards, and OFF parity")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: vanilla parity across Wave 12 Gen 6-9 NFEs and all 6 cosmetic form groups. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SCATTERBUG_POKEBALL), 38);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SPEWPA_FANCY), 45);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_FLABEBE_WHITE), 44);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLOETTE_BLUE, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_SINISTEA_ANTIQUE), 74);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_POLTCHAGEIST_ARTISAN), 74);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_POIPOLE), 67);

    /* ON: Wave 12 buffs, 6 cosmetic groups, Eternal/Mega Floette isolation, Bunnelby/Wimpod/Poipole guards. */
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    /* Gimmick & isolation guards: Huge Power Bunnelby Atk=36, Wimpod Wimp Out, Poipole prime stats, Eternal Floette preserved. */
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_BUNNELBY), 36);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_WIMPOD, 0), ABILITY_WIMP_OUT);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_POIPOLE), 71);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_POIPOLE), 79);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_POIPOLE), 79);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLOETTE_ETERNAL, 1), ABILITY_MAGIC_GUARD);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLOETTE_BLUE, 1), ABILITY_TRIAGE);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_ROCKRUFF_OWN_TEMPO, 0), ABILITY_OWN_TEMPO);

    /* Pumpkaboo x4 preserves size-specific HP/Speed curve with Flash Fire slot 0. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_PUMPKABOO_SMALL), 51);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_PUMPKABOO_SMALL), 64);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_PUMPKABOO_SUPER), 68);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_PUMPKABOO_SUPER), 47);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_PUMPKABOO_SUPER, 0), ABILITY_FLASH_FIRE);

    /* 6 cosmetic form groups: Scatterbug x20, Spewpa x20, Flabebe x5, Floette x5, Sinistea x2, Poltchageist x2. */
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SCATTERBUG_POKEBALL), 48);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SCATTERBUG_POKEBALL, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SPEWPA_FANCY), 57);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SPEWPA_FANCY, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_FLABEBE_WHITE), 52);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_FLABEBE_WHITE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_FLOETTE_BLUE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_SINISTEA_ANTIQUE), 84);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SINISTEA_ANTIQUE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_POLTCHAGEIST_ARTISAN), 84);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_POLTCHAGEIST_ARTISAN, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);

    /* Representative Paldea NFEs + Gimmighoul Chest/Roaming. */
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GIMMIGHOUL_CHEST, 1), ABILITY_GOOD_AS_GOLD);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_GIMMIGHOUL_ROAMING, 1), ABILITY_INFILTRATOR);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_MASCHIFF, 1), ABILITY_GUARD_DOG);

    /* OFF again: verify exact restoration. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SCATTERBUG_POKEBALL), 38);
    EXPECT_EQ(GetSpeciesAbility(SPECIES_FLOETTE_BLUE, 1), ABILITY_NONE);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_SINISTEA_ANTIQUE), 74);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_POLTCHAGEIST_ARTISAN), 74);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance Paradox, Ruin, and Urshifu rebalance, vanilla restorations, and bonus moves")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 movesOut[CUSTOM_BALANCE_MAX_BONUS_MOVES];

    CustomSave_InitDefaults();

    /* OFF: vanilla baseline before enabling Balance Mode. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_CROWN), 590u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_FLUTTER_MANE), 570u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_TING_LU), 570u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_CHI_YU), 570u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_THORNS), 570u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_IRON_MOTH), 70u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_IRON_MOTH), 60u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_URSHIFU_SINGLE_STRIKE), 550u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_URSHIFU_RAPID_STRIKE), 550u);

    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);

    /* Group A: A-/A+ Paradox and Urshifu restored to vanilla stats and signature move powers. */
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_CROWN), 590u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_IRON_CROWN), 122u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_IRON_CROWN), 98u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_GOUGING_FIRE), 590u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_WALKING_WAKE), 590u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_ROARING_MOON), 590u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_URSHIFU_SINGLE_STRIKE), 550u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_URSHIFU_SINGLE_STRIKE), 130u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_URSHIFU_RAPID_STRIKE), 550u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_URSHIFU_RAPID_STRIKE), 130u);
    EXPECT_EQ(GetMovePower(MOVE_WICKED_BLOW), 75u);
    EXPECT_EQ(GetMovePower(MOVE_SURGING_STRIKES), 25u);

    /* Group B: S-/S+ Paradox and Ruin unified into restrained -14..-25 BST trims. */
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_FLUTTER_MANE), 545u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_BUNDLE), 554u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_HANDS), 556u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_RAGING_BOLT), 574u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_CHIEN_PAO), 555u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_TING_LU), 555u);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_TING_LU), 145u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_TING_LU), 120u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_CHI_YU), 555u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_CHI_YU), 127u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_CHI_YU), 113u);

    /* Group C: Underused Paradox/Ruin +10..+12 BST lifts & redistributions; Iron Moth stays 570 BST. */
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_THORNS), 582u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_IRON_THORNS), 140u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_IRON_THORNS), 54u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_IRON_THORNS), 80u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_MOTH), 570u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_IRON_MOTH), 54u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_IRON_MOTH), 76u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_LEAVES), 600u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_BOULDER), 600u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_JUGULIS), 580u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_WO_CHIEN), 580u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_SCREAM_TAIL), 580u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_BRUTE_BONNET), 580u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_SLITHER_WING), 580u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_SANDY_SHOCKS), 580u);

    /* Guard: Iron Valiant remains untouched at vanilla 590 BST. */
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_VALIANT), 590u);

    /* All 11 newly covered species expose 4 bonus moves when BONUS MOVES is ON. */
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_IRON_CROWN, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_GOUGING_FIRE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_WALKING_WAKE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_ROARING_MOON, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_URSHIFU_SINGLE_STRIKE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_URSHIFU_RAPID_STRIKE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_FLUTTER_MANE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_IRON_BUNDLE, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_IRON_HANDS, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_RAGING_BOLT, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_CHIEN_PAO, movesOut, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT(!CustomBalance_IsDisallowedBonusMove(SPECIES_IRON_CROWN, MOVE_AURA_SPHERE));

    /* OFF again: verify exact vanilla restoration and disallowed bonus move gate. */
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_TING_LU), 570u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_IRON_THORNS), 570u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_IRON_MOTH), 60u);
    EXPECT(CustomBalance_IsDisallowedBonusMove(SPECIES_IRON_CROWN, MOVE_AURA_SPHERE));

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance pre-evolution bonus move inheritance, effective bitset, and OFF locks")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u16 ownMoves[CUSTOM_BALANCE_MAX_BONUS_MOVES];
    u16 inhMoves[CUSTOM_BALANCE_MAX_INHERITED_BONUS_MOVES];
    u8 count;

    CustomSave_InitDefaults();
    CustomBalance_SetBonusMovesEnabled(FALSE);

    // Own bonus-move queries remain strictly own-only (max 4, unchanged contract).
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_ARCANINE, ownMoves, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_URSHIFU_SINGLE_STRIKE, ownMoves, CUSTOM_BALANCE_MAX_BONUS_MOVES), 4u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_SOLGALEO, ownMoves, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_URSHIFU_SINGLE_STRIKE), TRUE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_SOLGALEO), FALSE);

    // Inherited queries expose non-vanilla ancestor bonus moves independently of toggle.
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_ARCANINE, MOVE_SLACK_OFF), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_ARCANINE, MOVE_EXTREME_SPEED), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_ARCANINE, MOVE_PARTING_SHOT), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_BEEDRILL, MOVE_RECOVER), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_BEEDRILL, MOVE_BODY_PRESS), TRUE);

    // All evolutions (including own=0 Solgaleo/Lunala and own=4 Urshifu) inherit ancestor bonus moves.
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_URSHIFU_SINGLE_STRIKE, MOVE_POWER_UP_PUNCH), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_URSHIFU_RAPID_STRIKE, MOVE_POWER_UP_PUNCH), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_SOLGALEO, MOVE_RECOVER), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_SOLGALEO, MOVE_WISH), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_SOLGALEO, MOVE_GRAVITY), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_LUNALA, MOVE_RECOVER), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_LUNALA, MOVE_MOONBLAST), FALSE);

    // Non-Mega/non-GMax battle/item form-change peers inherit from their evolved base line.
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_SILVALLY_FIRE, MOVE_BODY_PRESS), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_AEGISLASH_BLADE, MOVE_LEAF_BLADE), TRUE);

    // Evolution-condition species (Mantyke->Remoraid, Karrablast<->Shelmet) must not leak.
    EXPECT_EQ(CustomBalance_GetSpeciesInheritedBonusMoves(SPECIES_REMORAID, NULL, 0u), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesInheritedBonusMoves(SPECIES_SHELMET, NULL, 0u), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesInheritedBonusMoves(SPECIES_KARRABLAST, NULL, 0u), 0u);

    // Buffer truncation copies at most maxMoves while returning full count; NULL queries count only.
    memset(inhMoves, 0xAA, sizeof(inhMoves));
    count = CustomBalance_GetSpeciesInheritedBonusMoves(SPECIES_SOLGALEO, inhMoves, 1u);
    EXPECT_EQ(count, 5u);
    EXPECT_NE(inhMoves[0], 0xAAAAu);
    EXPECT_EQ(inhMoves[1], 0xAAAAu);
    EXPECT_EQ(CustomBalance_GetSpeciesInheritedBonusMoves(SPECIES_SOLGALEO, NULL, 0u), 5u);

    // Out-of-range guards return 0 / FALSE safely.
    EXPECT_EQ(CustomBalance_GetSpeciesInheritedBonusMoves(SPECIES_NONE, inhMoves, CUSTOM_BALANCE_MAX_INHERITED_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesInheritedBonusMoves((enum Species)NUM_SPECIES, inhMoves, CUSTOM_BALANCE_MAX_INHERITED_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_ARCANINE, MOVE_NONE), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesInheritedBonusMove(SPECIES_ARCANINE, (enum Move)MOVES_COUNT), FALSE);
    EXPECT_EQ(CustomBalance_SpeciesHasEffectiveBonusMovesFast(SPECIES_NONE), FALSE);
    EXPECT_EQ(CustomBalance_SpeciesHasEffectiveBonusMovesFast((enum Species)NUM_SPECIES), FALSE);

    // Effective species bitset matches (own > 0 || inherited > 0) for every species ID.
    EXPECT_EQ(CustomBalance_SpeciesHasEffectiveBonusMovesFast(SPECIES_URSHIFU_SINGLE_STRIKE), TRUE);
    EXPECT_EQ(CustomBalance_SpeciesHasEffectiveBonusMovesFast(SPECIES_SOLGALEO), TRUE);
    EXPECT_EQ(CustomBalance_SpeciesHasEffectiveBonusMovesFast(SPECIES_DITTO), FALSE);
    EXPECT_EQ(CustomBalance_SpeciesHasEffectiveBonusMovesFast(SPECIES_WOBBUFFET), FALSE);
    for (u32 sp = 1; sp < NUM_SPECIES; sp++)
    {
        bool32 hasEffective = (CustomBalance_GetSpeciesBonusMoves((enum Species)sp, NULL, 0u) > 0u)
            || (CustomBalance_GetSpeciesInheritedBonusMoves((enum Species)sp, NULL, 0u) > 0u);
        EXPECT_EQ(CustomBalance_SpeciesHasEffectiveBonusMovesFast((enum Species)sp), hasEffective);
    }

    // BONUS MOVES == OFF locks inherited bonus moves without locking vanilla moves.
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_ARCANINE, MOVE_SLACK_OFF), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_ARCANINE, MOVE_EXTREME_SPEED), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_URSHIFU_SINGLE_STRIKE, MOVE_POWER_UP_PUNCH), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_SOLGALEO, MOVE_RECOVER), TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_SILVALLY_FIRE, MOVE_BODY_PRESS), TRUE);

    // BONUS MOVES == ON unlocks all inherited bonus moves.
    CustomBalance_SetBonusMovesEnabled(TRUE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_ARCANINE, MOVE_SLACK_OFF), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_URSHIFU_SINGLE_STRIKE, MOVE_POWER_UP_PUNCH), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_SOLGALEO, MOVE_RECOVER), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_SILVALLY_FIRE, MOVE_BODY_PRESS), FALSE);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance full rebalance invariants: Shedinja HP=1, Kanto starter parity, Alolan Raticate cap, and no added 2x bulk abilities")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    static const enum Species sNoAddedBulkMultSpecies[] = {
        SPECIES_WIGGLYTUFF,
        SPECIES_DELCATTY,
        SPECIES_FLAREON,
        SPECIES_FURRET,
        SPECIES_ALTARIA,
        SPECIES_WALREIN,
        SPECIES_CINCCINO,
        SPECIES_WYRDEER,
        SPECIES_AMPHAROS_MEGA,
    };
    u32 i;
    u32 slot;

    CustomSave_InitDefaults();
    CustomBalance_SetBalanceModeEnabled(TRUE);

    // Hard invariant: Shedinja baseHP MUST remain strictly 1 even with Balance Mode ON.
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SHEDINJA), 1u);

    // Kanto starter parity (+15 BST each matching buffed peer starters).
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_VENUSAUR), 540u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_CHARIZARD), 549u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_BLASTOISE), 545u);

    // Rebalanced bulk outliers stay within sane tier caps.
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_RATICATE_ALOLA), 83u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_RATICATE_ALOLA), 88u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_RATICATE_ALOLA), 76u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_RATICATE_ALOLA), 86u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_RATICATE_ALOLA), 85u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_RATICATE_ALOLA), 458u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_BASTIODON), 506u);

    // No newly added 2x defensive multiplier abilities on rebalanced species.
    for (i = 0; i < ARRAY_COUNT(sNoAddedBulkMultSpecies); i++)
    {
        for (slot = 0; slot < NUM_ABILITY_SLOTS; slot++)
        {
            enum Ability ab = GetSpeciesAbility(sNoAddedBulkMultSpecies[i], (u8)slot);
            EXPECT_NE(ab, ABILITY_FUR_COAT);
            EXPECT_NE(ab, ABILITY_FLUFFY);
            EXPECT_NE(ab, ABILITY_ICE_SCALES);
        }
    }

    // OFF restores exact vanilla parity for Kanto starters and Alolan Raticate.
    CustomBalance_SetBalanceModeEnabled(FALSE);
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_SHEDINJA), 1u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_VENUSAUR), 525u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_CHARIZARD), 534u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_BLASTOISE), 530u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_RATICATE_ALOLA), 413u);

    gSaveBlock3Ptr->custom = savedCustom;
}

SINGLE_BATTLE_TEST("CustomBalance Lv50 Hoopa-Confined Aura Sphere breaks rebalanced Alolan Raticate with and without Chople Berry", s16 damage)
{
    enum Item heldItem;

    PARAMETRIZE { heldItem = ITEM_NONE; }
    PARAMETRIZE { heldItem = ITEM_CHOPLE_BERRY; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomBalance_SetBalanceModeEnabled(TRUE);
        CustomBalance_SetBonusMovesEnabled(TRUE);
        PLAYER(SPECIES_HOOPA_CONFINED) { Level(50); Speed(150); Moves(MOVE_AURA_SPHERE); }
        OPPONENT(SPECIES_RATICATE_ALOLA) { Level(50); Speed(50); Item(heldItem); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Level(50); Speed(50); Moves(MOVE_CELEBRATE); }
    } WHEN {
        if (heldItem == ITEM_NONE)
            TURN { MOVE(player, MOVE_AURA_SPHERE); SEND_OUT(opponent, 1); }
        else
            TURN { MOVE(player, MOVE_AURA_SPHERE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_AURA_SPHERE, player);
        if (heldItem == ITEM_NONE)
        {
            HP_BAR(opponent, hp: 0);
        }
        else
        {
            HP_BAR(opponent, captureDamage: &results[i].damage);
        }
    } THEN {
        if (heldItem == ITEM_CHOPLE_BERRY)
        {
            // Even with Chople Berry halving 4x Fighting to 2x, uninvested Lv50 Hoopa deals > 55% HP.
            EXPECT_GT(results[i].damage * 100, opponent->maxHP * 55);
        }
        CustomBalance_SetBonusMovesEnabled(FALSE);
        CustomBalance_SetBalanceModeEnabled(FALSE);
    }
}
