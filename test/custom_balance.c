#include <string.h>
#include "global.h"
#include "battle.h"
#include "battle_util.h"
#include "custom/balance.h"
#include "custom/battle_rules.h"
#include "custom/battle_ui.h"
#include "custom/mgba_ext.h"
#include "custom/move_editor.h"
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
    EXPECT_EQ(CUSTOM_SAVE_VERSION, 6u);
    EXPECT_EQ(sizeof(struct SaveBlock3), 532u);
    EXPECT_EQ(sizeof(struct CustomSaveData), 528u);

    // Fresh defaults leave all bits 24..29 clear so getters return exact vanilla data.
    CustomSave_InitDefaults();
    EXPECT_EQ(CustomBalance_IsStatsTypesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsItemsActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsMovesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0u);
    EXPECT_EQ(CustomBalance_IsStatsTypesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsItemsActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsMovesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActiveFast(), FALSE);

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

    // Invalid CustomSaveData header must fail closed across all getters.
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON);
    gSaveBlock3Ptr->custom.magic = 0;
    EXPECT_EQ(CustomSave_IsValid(), FALSE);
    EXPECT_EQ(CustomBalance_IsStatsTypesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsItemsActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsMovesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), FALSE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0u);
    EXPECT_EQ(CustomBalance_IsStatsTypesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsAbilitiesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsItemsActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsMovesActiveFast(), FALSE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActiveFast(), FALSE);

    // SetBalanceModeEnabled initializes defaults automatically when save is invalid.
    CustomBalance_SetBalanceModeEnabled(TRUE);
    EXPECT_EQ(CustomSave_IsValid(), TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), CUSTOM_BALANCE_MODE_MASK_BALANCE_ALL);
    EXPECT_EQ(CustomBalance_IsBalanceModeActive(), TRUE);
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance mode bitmask independence across bits 24..29")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();

    // Balance setter toggles bits 24..27 together without touching bit 28 or 29.
    CustomBalance_SetBalanceModeEnabled(TRUE);
    EXPECT_EQ(CustomBalance_GetActiveModeMask(), 0x0Fu);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_ABILITIES_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON), TRUE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BONUS_MOVES_ON), FALSE);
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ABILITY_ON), FALSE);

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

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomBalance species stat/type buffs, Paradox nerfs, and Unown-B propagation")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_STATS_TYPES_ON);

    // Butterfree stat buffs with TYPE_NONE keeping vanilla Bug/Flying typing.
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BUTTERFREE), 70u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_BUTTERFREE), 45u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_BUTTERFREE), 60u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_BUTTERFREE), 105u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_BUTTERFREE), 90u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_BUTTERFREE), 95u);
    EXPECT_EQ(GetSpeciesType(SPECIES_BUTTERFREE, 0), TYPE_BUG);
    EXPECT_EQ(GetSpeciesType(SPECIES_BUTTERFREE, 1), TYPE_FLYING);

    // Meganium stat + dual type override (Grass/Fairy).
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_MEGANIUM), 90u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_MEGANIUM), 82u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_MEGANIUM), 105u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_MEGANIUM), 95u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_MEGANIUM), 105u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_MEGANIUM), 83u);
    EXPECT_EQ(GetSpeciesBaseStat(SPECIES_MEGANIUM, STAT_HP), 90u);
    EXPECT_EQ(GetSpeciesBaseStat(SPECIES_MEGANIUM, STAT_SPEED), 83u);
    EXPECT_EQ(GetSpeciesBaseStatTotal(SPECIES_MEGANIUM), 560u);
    EXPECT_EQ(GetSpeciesType(SPECIES_MEGANIUM, 0), TYPE_GRASS);
    EXPECT_EQ(GetSpeciesType(SPECIES_MEGANIUM, 1), TYPE_FAIRY);

    // Paradox nerf: Flutter Mane SpA/SpD/Spe reduced from 135/135/135 to 120/120/125.
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_FLUTTER_MANE), 55u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_FLUTTER_MANE), 120u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_FLUTTER_MANE), 120u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_FLUTTER_MANE), 125u);

    // Unown-B inherits canonical Unown balance stats.
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_UNOWN_B), 72u);
    EXPECT_EQ(GetSpeciesBaseAttack(SPECIES_UNOWN_B), 72u);
    EXPECT_EQ(GetSpeciesBaseDefense(SPECIES_UNOWN_B), 72u);
    EXPECT_EQ(GetSpeciesBaseSpAttack(SPECIES_UNOWN_B), 112u);
    EXPECT_EQ(GetSpeciesBaseSpDefense(SPECIES_UNOWN_B), 72u);
    EXPECT_EQ(GetSpeciesBaseSpeed(SPECIES_UNOWN_B), 82u);

    // Untouched species and out-of-range direct API parameters return vanilla values.
    EXPECT_EQ(GetSpeciesBaseHP(SPECIES_BULBASAUR), gSpeciesInfo[SPECIES_BULBASAUR].baseHP);
    EXPECT_EQ(GetSpeciesType(SPECIES_BULBASAUR, 0), gSpeciesInfo[SPECIES_BULBASAUR].types[0]);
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
    EXPECT_EQ(GetSpeciesAbility(SPECIES_UNOWN_B, 0), ABILITY_LEVITATE);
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

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);

    // Both EFFECT and PARAM overridden on Luck Incense -> Scope Lens behavior.
    EXPECT_EQ(GetItemHoldEffect(ITEM_LUCK_INCENSE), HOLD_EFFECT_SCOPE_LENS);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_LUCK_INCENSE), 0u);

    // PARAM-only override on Wide Lens preserves vanilla holdEffect.
    EXPECT_EQ(GetItemHoldEffect(ITEM_WIDE_LENS), HOLD_EFFECT_WIDE_LENS);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_WIDE_LENS), 15u);
    EXPECT_EQ(GetItemHoldEffectParam(ITEM_SOUL_DEW), 30u);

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

TEST("CustomBalance move power, accuracy, PP, type, and priority overrides")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;

    CustomSave_InitDefaults();
    EXPECT_EQ(GetMovePower(MOVE_CUT), 50u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_CUT), 95u);
    EXPECT_EQ(GetMoveType(MOVE_CUT), TYPE_NORMAL);
    EXPECT_EQ(GetMovePriority(MOVE_ROCK_SMASH), 0);
    EXPECT_EQ(GetMovePP(MOVE_SPORE), 15u);
    EXPECT_EQ(GetMovePower(MOVE_MOONBLAST), 95u);
    EXPECT_EQ(GetMovePP(MOVE_MOONBLAST), 15u);

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_MOVES_ON);

    // Cut: power, accuracy, and type overridden; PP and priority kept vanilla.
    EXPECT_EQ(GetMovePower(MOVE_CUT), 70u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_CUT), 100u);
    EXPECT_EQ(GetMoveType(MOVE_CUT), TYPE_GRASS);
    EXPECT_EQ(GetMovePP(MOVE_CUT), gMovesInfo[MOVE_CUT].pp);
    EXPECT_EQ(GetMovePriority(MOVE_CUT), gMovesInfo[MOVE_CUT].priority);

    // Rock Smash: power and priority overridden; accuracy, PP, and type kept vanilla.
    EXPECT_EQ(GetMovePower(MOVE_ROCK_SMASH), 60u);
    EXPECT_EQ(GetMovePriority(MOVE_ROCK_SMASH), 1);
    EXPECT_EQ(GetMoveAccuracy(MOVE_ROCK_SMASH), gMovesInfo[MOVE_ROCK_SMASH].accuracy);
    EXPECT_EQ(GetMovePP(MOVE_ROCK_SMASH), gMovesInfo[MOVE_ROCK_SMASH].pp);
    EXPECT_EQ(GetMoveType(MOVE_ROCK_SMASH), TYPE_FIGHTING);

    // PP / accuracy / nerf checks across Spore, Moonblast, Focus Blast, Surging Strikes.
    EXPECT_EQ(GetMovePP(MOVE_SPORE), 10u);
    EXPECT_EQ(GetMovePower(MOVE_MOONBLAST), 90u);
    EXPECT_EQ(GetMovePP(MOVE_MOONBLAST), 10u);
    EXPECT_EQ(GetMoveAccuracy(MOVE_FOCUS_BLAST), 80u);
    EXPECT_EQ(GetMovePower(MOVE_SURGING_STRIKES), 22u);

    // Untouched move matches gMovesInfo exactly.
    EXPECT_EQ(GetMovePower(MOVE_TACKLE), gMovesInfo[MOVE_TACKLE].power);
    EXPECT_EQ(GetMoveAccuracy(MOVE_TACKLE), gMovesInfo[MOVE_TACKLE].accuracy);
    EXPECT_EQ(GetMovePP(MOVE_TACKLE), gMovesInfo[MOVE_TACKLE].pp);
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

TEST("CustomBalance OnModeChanged and PokemonToBattleMon recalc, 0-HP fainted, and PP clamping")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon savedParty[PARTY_SIZE];
    const u16 moveset[MAX_MON_MOVES] = { MOVE_MOONBLAST, MOVE_SPORE, MOVE_NONE, MOVE_NONE };
    const u8 ppsBase[MAX_MON_MOVES] = { 15, 15, 0, 0 };
    const u8 ppsMaxed[MAX_MON_MOVES] = { 24, 24, 0, 0 };
    const u16 meganiumMoves[MAX_MON_MOVES] = { MOVE_MOONBLAST, MOVE_SPORE, MOVE_PLAY_ROUGH, MOVE_NONE };
    const u8 meganiumPps[MAX_MON_MOVES] = { 15, 15, 10, 0 };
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

    // Build party while Balance Mode is OFF so stats and PP reflect vanilla caps.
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

    // Prepare a separate Meganium before enabling Balance Mode to test PokemonToBattleMon directly.
    SetupTestPartyMon(&meganium, SPECIES_MEGANIUM, 50, meganiumMoves, meganiumPps, 0x00);

    // Turn Balance Mode ON and run OnModeChanged across gParties[B_TRAINER_PLAYER].
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_OnModeChanged();

    // Slot 0: buffed HP stays full, buffed stats rise, Moonblast & Spore PP clamp 15 -> 10.
    EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP), vanillaButterfreeMaxHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP), GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP));
    EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPATK), vanillaButterfreeSpA);
    EXPECT_GT(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPEED), vanillaButterfreeSpe);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE1), MOVE_MOONBLAST);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MOVE2), MOVE_SPORE);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 10u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP2), 10u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP_BONUSES), 0x00u);

    // Slot 1: fainted 0 HP is preserved, maxHP updates, PP Max Moonblast/Spore clamp 24 -> 16.
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HP), 0u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_MAX_HP), GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP));
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_PP1), 16u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_PP2), 16u);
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
    EXPECT_EQ(battleMon.moves[0], MOVE_MOONBLAST);
    EXPECT_EQ(battleMon.pp[0], 10u);
    EXPECT_EQ(battleMon.moves[1], MOVE_SPORE);
    EXPECT_EQ(battleMon.pp[1], 10u);
    EXPECT_EQ(battleMon.moves[2], MOVE_PLAY_ROUGH);
    EXPECT_EQ(battleMon.pp[2], 10u);

    // Turn Balance Mode OFF: stats revert, HP clamps down to vanilla maxHP, fainted stays 0 HP, PP stays 10.
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_OnModeChanged();
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_MAX_HP), vanillaButterfreeMaxHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_HP), vanillaButterfreeMaxHp);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_PP1), 10u);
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
    EXPECT_EQ(moves[0], MOVE_ANCIENT_POWER);
    EXPECT_EQ(moves[1], MOVE_MYSTICAL_FIRE);
    EXPECT_EQ(moves[2], MOVE_PSYSHOCK);
    EXPECT_EQ(moves[3], MOVE_DAZZLING_GLEAM);

    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_UNOWN, MOVE_MYSTICAL_FIRE), TRUE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_UNOWN_B, MOVE_PSYSHOCK), TRUE);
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
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_BULBASAUR, moves, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves(SPECIES_NONE, moves, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_GetSpeciesBonusMoves((enum Species)NUM_SPECIES, moves, CUSTOM_BALANCE_MAX_BONUS_MOVES), 0u);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_BULBASAUR, MOVE_HEAT_WAVE), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_NONE, MOVE_HEAT_WAVE), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove((enum Species)NUM_SPECIES, MOVE_HEAT_WAVE), FALSE);

    // Out-of-range 16-bit move IDs (including Z/Max >= MOVES_COUNT) must return FALSE.
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_CALYREX, (enum Move)MOVES_COUNT), FALSE);
    EXPECT_EQ(CustomBalance_IsSpeciesBonusMove(SPECIES_UNOWN_B, (enum Move)0xFFFFu), FALSE);

    // Inline O(1) ROM bitset must match the bonus-move table across every species ID.
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_UNOWN), TRUE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_UNOWN_B), TRUE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_SPINDA), TRUE);
    EXPECT_EQ(CustomBalance_SpeciesHasBonusMovesFast(SPECIES_METAGROSS), FALSE);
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
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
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
    EXPECT_EQ(pkt.balanceModeMask, 0u);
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
    EXPECT_EQ(pkt.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_BONUS_MOVES);
    EXPECT_EQ(pkt.moves[0].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_NO_PP, 0u);
    EXPECT_EQ(pkt.moves[0].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_DISALLOWED_BONUS, 0u);
    EXPECT_NE(pkt.moves[0].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_ZMOVE_OK, 0u);
    EXPECT_EQ(pkt.moves[1].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_NO_PP, 0u);
    EXPECT_EQ(pkt.moves[1].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_DISALLOWED_BONUS, 0u);
    EXPECT_NE(pkt.moves[1].moveFlags & CUSTOM_MGBA_BATTLE_MOVE_FLAG_ZMOVE_OK, 0u);
#endif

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
    gSaveBlock3Ptr->custom = savedCustom;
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
