#include "global.h"
#include "battle.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/ai_team_select.h"
#include "custom/battle_rules.h"
#include "custom/colosseum.h"
#include "custom/mgba_ext.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "custom/team_preview.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#include "battle_util.h"
#include "item.h"
#include "test/test.h"

static void SeedMon(struct Pokemon *mon, enum Species species, enum Item item, enum Move m0, enum Move m1, enum Move m2, enum Move m3)
{
    CreateMonWithIVs(mon, species, 50, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    SetMonMoveSlot(mon, m0, 0);
    SetMonMoveSlot(mon, m1, 1);
    SetMonMoveSlot(mon, m2, 2);
    SetMonMoveSlot(mon, m3, 3);
    CalculateMonStats(mon);
}

TEST("CustomAiTeamSelect computes symmetric target pick counts and validates indices")
{
    // Opponent rosters with >= 4 mons trim to 3 (Singles) or 4 (Doubles).
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(6, FALSE, TRUE), 3);
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(5, FALSE, TRUE), 3);
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(4, FALSE, TRUE), 3);
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(6, TRUE, TRUE), 4);
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(5, TRUE, TRUE), 4);
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(4, TRUE, TRUE), 4);

    // Rosters with < 4 mons keep all members intact and only optimize order.
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(3, FALSE, TRUE), 3);
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(2, FALSE, TRUE), 2);
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(3, TRUE, TRUE), 3);
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(1, TRUE, TRUE), 1);
    EXPECT_EQ(CustomAiTeamSelect_ComputeTargetPickCount(0, TRUE, TRUE), 0);

    // Index validator rejects NULL, duplicates, out-of-range, and count mismatch.
    {
        u8 valid[4] = { 2, 0, 5, 1 };
        u8 dup[4] = { 2, 0, 2, 1 };
        u8 oob[3] = { 0, 1, 6 };

        EXPECT_EQ(CustomAiTeamSelect_ValidateIndices(valid, 4, 4, 6), TRUE);
        EXPECT_EQ(CustomAiTeamSelect_ValidateIndices(valid, 4, 3, 6), FALSE);
        EXPECT_EQ(CustomAiTeamSelect_ValidateIndices(dup, 4, 4, 6), FALSE);
        EXPECT_EQ(CustomAiTeamSelect_ValidateIndices(oob, 3, 3, 6), FALSE);
        EXPECT_EQ(CustomAiTeamSelect_ValidateIndices(NULL, 3, 3, 6), FALSE);
    }
}

#if CUSTOM_MGBA_EXT
TEST("CustomAiTeamSelect HPTB packet enforces 464B ABI and redacts Arceus/Silvally hidden types")
{
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    struct CustomMgbaAiSelectPacket pkt;

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));

    SeedMon(&selfParty[0], SPECIES_WHIMSICOTT, ITEM_FOCUS_SASH, MOVE_BEAT_UP, MOVE_TAILWIND, MOVE_MOONBLAST, MOVE_PROTECT);
    SeedMon(&selfParty[1], SPECIES_TERRAKION, ITEM_LIFE_ORB, MOVE_ROCK_SLIDE, MOVE_CLOSE_COMBAT, MOVE_SACRED_SWORD, MOVE_PROTECT);

    // Opponent holds Fire Plate Arceus (HIDDEN policy) + Water Memory Silvally (BASE_ONLY) + normal Dragonite.
    SeedMon(&oppParty[0], SPECIES_ARCEUS_FIRE, ITEM_FLAME_PLATE, MOVE_JUDGMENT, MOVE_RECOVER, MOVE_CALM_MIND, MOVE_PROTECT);
    SeedMon(&oppParty[1], SPECIES_SILVALLY_WATER, ITEM_WATER_MEMORY, MOVE_MULTI_ATTACK, MOVE_PARTING_SHOT, MOVE_PROTECT, MOVE_ICE_BEAM);
    SeedMon(&oppParty[2], SPECIES_DRAGONITE, ITEM_CHOICE_BAND, MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_FIRE_PUNCH);

    EXPECT_EQ(sizeof(struct CustomMgbaAiSelectSelfMon), 32u);
    EXPECT_EQ(sizeof(struct CustomMgbaAiSelectOppMon), 8u);
    EXPECT_EQ(sizeof(struct CustomMgbaAiSelectPacket), 464u);

    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 2, oppParty, 3, TRUE, 2, 0x03u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_AI_SELECT_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.commandId, CUSTOM_MGBA_CMD_AI_SELECT_V1);
    EXPECT_EQ(pkt.selfCount, 2u);
    EXPECT_EQ(pkt.oppCount, 3u);
    EXPECT_EQ(pkt.pickCount, 2u);

    // Self party retains full data for AI reasoning.
    EXPECT_EQ(pkt.selfParty[0].species, SPECIES_WHIMSICOTT);
    EXPECT_EQ(pkt.selfParty[0].item, ITEM_FOCUS_SASH);
    EXPECT_EQ(pkt.selfParty[0].moves[0], MOVE_BEAT_UP);

    // Arceus Plate form must collapse to base species with neutral TYPE_NONE and TYPE_DISPLAY_HIDDEN.
    EXPECT_EQ(pkt.oppParty[0].species, SPECIES_ARCEUS_NORMAL);
    EXPECT_EQ(pkt.oppParty[0].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(pkt.oppParty[0].type1, TYPE_NONE);
    EXPECT_EQ(pkt.oppParty[0].type2, TYPE_NONE);

    // Silvally Memory form collapses to base Normal species/types under BASE_ONLY policy.
    EXPECT_EQ(pkt.oppParty[1].species, SPECIES_SILVALLY_NORMAL);
    EXPECT_EQ(pkt.oppParty[1].typeDisplayPolicy, TYPE_DISPLAY_BASE_ONLY);
    EXPECT_EQ(pkt.oppParty[1].type1, TYPE_NORMAL);
    EXPECT_EQ(pkt.oppParty[1].type2, TYPE_NORMAL);

    // Public species discloses normal types directly.
    EXPECT_EQ(pkt.oppParty[2].species, SPECIES_DRAGONITE);
    EXPECT_EQ(pkt.oppParty[2].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt.oppParty[2].type1, TYPE_DRAGON);
    EXPECT_EQ(pkt.oppParty[2].type2, TYPE_FLYING);
}

TEST("CustomAiTeamSelect HPTB v1.1 sets allowedGimmickMask and self gimmickFlags while honoring Colosseum runActive")
{
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    struct CustomMgbaAiSelectPacket pkt;
    u8 gmax = 1;
    u8 dmaxOk = 10;
    u8 dmaxBlock = BLOCK_AI_DYNAMAX;
    bool32 hadOmniRing = CheckBagHasItem(ITEM_OMNI_RING, 1);

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();

    SeedMon(&selfParty[0], SPECIES_LAPRAS, ITEM_LIGHT_CLAY, MOVE_FREEZE_DRY, MOVE_HYDRO_PUMP, MOVE_THUNDER, MOVE_PROTECT);
    SetMonData(&selfParty[0], MON_DATA_GIGANTAMAX_FACTOR, &gmax);
    SetMonData(&selfParty[0], MON_DATA_DYNAMAX_LEVEL, &dmaxOk);

    SeedMon(&selfParty[1], SPECIES_DRAGONITE, ITEM_CHOICE_BAND, MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_FIRE_PUNCH);
    SetMonData(&selfParty[1], MON_DATA_DYNAMAX_LEVEL, &dmaxBlock);

    SeedMon(&oppParty[0], SPECIES_ARCEUS_FIRE, ITEM_FLAME_PLATE, MOVE_JUDGMENT, MOVE_RECOVER, MOVE_CALM_MIND, MOVE_PROTECT);

    if (!hadOmniRing)
        EXPECT_EQ(AddBagItem(ITEM_OMNI_RING, 1), TRUE);

    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 2, oppParty, 1, TRUE, 2, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.allowedGimmickMask, (u8)(CUSTOM_MGBA_AI_GIMMICK_MASK_EXPLICIT | CUSTOM_MGBA_AI_GIMMICK_ALL));
    EXPECT_EQ(pkt.selfParty[0].gimmickFlags, (u8)(CUSTOM_MGBA_AI_SELF_GFLAG_GIGANTAMAX | CUSTOM_MGBA_AI_SELF_GFLAG_CAN_DYNAMAX));
    EXPECT_EQ(pkt.selfParty[1].gimmickFlags, 0u);
    EXPECT_EQ(pkt.oppParty[0].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);

    // During Colosseum Team Preview, runActive is TRUE while battleContextActive is FALSE;
    // allowedGimmickMask must still obey the cup's restriction (Sunset = Tera only, own party).
    CustomColosseum_BuildRentalTeam(0, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY, gParties[B_TRAINER_PLAYER]);
    CalculatePlayerPartyCount();
    EXPECT_EQ(CustomColosseum_StartRun(
                  CUSTOM_COLOSSEUM_SUNSET,
                  CUSTOM_COLOSSEUM_FORMAT_SINGLES,
                  CUSTOM_COLOSSEUM_RANK_STANDARD,
                  CUSTOM_COLOSSEUM_ENTRY_PARTY,
                  0,
                  NULL),
              CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_IsBattleActive(), FALSE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 2, oppParty, 1, FALSE, 2, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.allowedGimmickMask, (u8)(CUSTOM_MGBA_AI_GIMMICK_MASK_EXPLICIT | CUSTOM_MGBA_AI_GIMMICK_TERA));
    EXPECT_EQ(pkt.selfParty[0].gimmickFlags, CUSTOM_MGBA_AI_SELF_GFLAG_GIGANTAMAX);

    CustomColosseum_AbortRun();
    if (!hadOmniRing)
        RemoveBagItem(ITEM_OMNI_RING, 1);
}
#endif

TEST("CustomAiTeamSelect ROM fallback populates battle plan and ResetBattlePlan clears it")
{
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    struct CustomAiTeamSelectDiag diag;
    const struct CustomAiBattlePlan *plan;
    u8 gmax = 1;
    u8 dmaxOk = 10;
    u8 teraType = TYPE_NORMAL;
    u8 count;
    bool32 hadOmniRing = CheckBagHasItem(ITEM_OMNI_RING, 1);

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    if (!hadOmniRing)
        EXPECT_EQ(AddBagItem(ITEM_OMNI_RING, 1), TRUE);

    SeedMon(&selfParty[0], SPECIES_CHARIZARD, ITEM_CHARIZARDITE_X, MOVE_FLARE_BLITZ, MOVE_DRAGON_CLAW, MOVE_EARTHQUAKE, MOVE_DRAGON_DANCE);
    SeedMon(&selfParty[1], SPECIES_LAPRAS, ITEM_LIGHT_CLAY, MOVE_FREEZE_DRY, MOVE_HYDRO_PUMP, MOVE_THUNDER, MOVE_PROTECT);
    SetMonData(&selfParty[1], MON_DATA_GIGANTAMAX_FACTOR, &gmax);
    SetMonData(&selfParty[1], MON_DATA_DYNAMAX_LEVEL, &dmaxOk);
    SeedMon(&selfParty[2], SPECIES_NECROZMA_DUSK_MANE, ITEM_ULTRANECROZIUM_Z, MOVE_PHOTON_GEYSER, MOVE_SUNSTEEL_STRIKE, MOVE_EARTHQUAKE, MOVE_PROTECT);
    SeedMon(&selfParty[3], SPECIES_DRAGONITE, ITEM_CHOICE_BAND, MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_FIRE_PUNCH);
    SetMonData(&selfParty[3], MON_DATA_TERA_TYPE, &teraType);

    SeedMon(&oppParty[0], SPECIES_PELIPPER, ITEM_DAMP_ROCK, MOVE_SCALD, MOVE_HURRICANE, MOVE_TAILWIND, MOVE_PROTECT);
    SeedMon(&oppParty[1], SPECIES_SWAMPERT, ITEM_LEFTOVERS, MOVE_EARTHQUAKE, MOVE_LIQUIDATION, MOVE_ICE_PUNCH, MOVE_PROTECT);
    SeedMon(&oppParty[2], SPECIES_CORVIKNIGHT, ITEM_ROCKY_HELMET, MOVE_BRAVE_BIRD, MOVE_BODY_PRESS, MOVE_ROOST, MOVE_PROTECT);

    count = CustomAiTeamSelect_ApplyToParty(selfParty, 4, oppParty, 3, TRUE, 4, 0u, FALSE, &diag);
    EXPECT_EQ(count, 4u);

    plan = CustomAiTeamSelect_GetBattlePlan();
    EXPECT(plan != NULL);
    EXPECT_EQ(plan->valid, TRUE);
    EXPECT_EQ(plan->allowedGimmickMask, (u8)(CUSTOM_MGBA_AI_GIMMICK_MASK_EXPLICIT | CUSTOM_MGBA_AI_GIMMICK_ALL));
    EXPECT_EQ(plan->activeComboMask, 0u);
    EXPECT(plan->recMegaSlot < count);
    EXPECT_EQ(GetMonData(&selfParty[plan->recMegaSlot], MON_DATA_HELD_ITEM), ITEM_CHARIZARDITE_X);
    EXPECT(plan->recDmaxSlot < count);
    EXPECT_EQ(GetMonData(&selfParty[plan->recDmaxSlot], MON_DATA_SPECIES), SPECIES_LAPRAS);
    EXPECT(plan->recZSlot < count);
    EXPECT_EQ(GetMonData(&selfParty[plan->recZSlot], MON_DATA_HELD_ITEM), ITEM_ULTRANECROZIUM_Z);
    EXPECT(plan->recTeraSlot < count);

    CustomAiTeamSelect_ResetBattlePlan();
    plan = CustomAiTeamSelect_GetBattlePlan();
    EXPECT_EQ(plan->valid, FALSE);
    EXPECT_EQ(plan->recMegaSlot, CUSTOM_MGBA_AI_SLOT_NONE);
    EXPECT_EQ(plan->recDmaxSlot, CUSTOM_MGBA_AI_SLOT_NONE);
    EXPECT_EQ(plan->recTeraSlot, CUSTOM_MGBA_AI_SLOT_NONE);
    EXPECT_EQ(plan->recZSlot, CUSTOM_MGBA_AI_SLOT_NONE);

    if (!hadOmniRing)
        RemoveBagItem(ITEM_OMNI_RING, 1);
}

TEST("CustomAiTeamSelect ROM fallback excludes G-Max Mega/Z holders and BLOCK_AI_DYNAMAX from recDmaxSlot")
{
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    const struct CustomAiBattlePlan *plan;
#if CUSTOM_MGBA_EXT
    struct CustomMgbaAiSelectPacket pkt;
#endif
    u8 gmax = 1;
    u8 dmaxOk = 10;
    u8 dmaxBlock = BLOCK_AI_DYNAMAX;
    u8 count;
    bool32 hadOmniRing = CheckBagHasItem(ITEM_OMNI_RING, 1);

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    if (!hadOmniRing)
        EXPECT_EQ(AddBagItem(ITEM_OMNI_RING, 1), TRUE);

    SeedMon(&oppParty[0], SPECIES_PELIPPER, ITEM_DAMP_ROCK, MOVE_SCALD, MOVE_HURRICANE, MOVE_TAILWIND, MOVE_PROTECT);

    // Case 1: G-Max Charizard holding a Mega Stone must get recMegaSlot, never recDmaxSlot.
    SeedMon(&selfParty[0], SPECIES_CHARIZARD, ITEM_CHARIZARDITE_Y, MOVE_FLAMETHROWER, MOVE_SOLAR_BEAM, MOVE_AIR_SLASH, MOVE_PROTECT);
    SetMonData(&selfParty[0], MON_DATA_GIGANTAMAX_FACTOR, &gmax);
    SetMonData(&selfParty[0], MON_DATA_DYNAMAX_LEVEL, &dmaxOk);

    count = CustomAiTeamSelect_ApplyToParty(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, NULL);
    EXPECT_EQ(count, 1u);
    plan = CustomAiTeamSelect_GetBattlePlan();
    EXPECT_EQ(plan->recMegaSlot, 0u);
    EXPECT_EQ(plan->recDmaxSlot, CUSTOM_MGBA_AI_SLOT_NONE);

    // Case 2: G-Max Lapras with BLOCK_AI_DYNAMAX must omit CAN_DYNAMAX in HPTB and leave recDmaxSlot unset.
    memset(selfParty, 0, sizeof(selfParty));
    SeedMon(&selfParty[0], SPECIES_LAPRAS, ITEM_LIGHT_CLAY, MOVE_FREEZE_DRY, MOVE_HYDRO_PUMP, MOVE_THUNDER, MOVE_PROTECT);
    SetMonData(&selfParty[0], MON_DATA_GIGANTAMAX_FACTOR, &gmax);
    SetMonData(&selfParty[0], MON_DATA_DYNAMAX_LEVEL, &dmaxBlock);

#if CUSTOM_MGBA_EXT
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.selfParty[0].gimmickFlags & CUSTOM_MGBA_AI_SELF_GFLAG_CAN_DYNAMAX, 0u);
#endif

    count = CustomAiTeamSelect_ApplyToParty(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, NULL);
    EXPECT_EQ(count, 1u);
    plan = CustomAiTeamSelect_GetBattlePlan();
    EXPECT_EQ(plan->recDmaxSlot, CUSTOM_MGBA_AI_SLOT_NONE);

    CustomAiTeamSelect_ResetBattlePlan();
    if (!hadOmniRing)
        RemoveBagItem(ITEM_OMNI_RING, 1);
}

TEST("CustomAiTeamSelect ROM fallback penalizes passive support in Singles")
{
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    u8 count;

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();

    SeedMon(&selfParty[0], SPECIES_DRAGONITE, ITEM_LEFTOVERS, MOVE_PROTECT, MOVE_THUNDER_WAVE, MOVE_ROOST, MOVE_TAILWIND);
    SeedMon(&selfParty[1], SPECIES_DRAGONITE, ITEM_CHOICE_BAND, MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_FIRE_PUNCH);
    SeedMon(&oppParty[0], SPECIES_SNORLAX, ITEM_LEFTOVERS, MOVE_BODY_SLAM, MOVE_CURSE, MOVE_REST, MOVE_EARTHQUAKE);

    count = CustomAiTeamSelect_ApplyToParty(selfParty, 2, oppParty, 1, FALSE, 1, 0u, FALSE, NULL);
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(GetMonData(&selfParty[0], MON_DATA_HELD_ITEM), ITEM_CHOICE_BAND);
}

extern struct BattleStruct gCustomTestBattleStruct;

TEST("CustomAffection: GetBattlerAffectionHearts is default-off and respects CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON")
{
    struct BattleStruct *savedBattleStruct = gBattleStruct;
    struct SpecialStatus savedSpecial = gSpecialStatuses[B_BATTLER_0];
    struct BattlePokemon savedMon = gBattleMons[B_BATTLER_0];
    u8 savedPos = gBattlerPositions[B_BATTLER_0];
    u32 savedFlags = gBattleTypeFlags;
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon mon;
    u8 maxFriendship = MAX_FRIENDSHIP;

    memset(&gCustomTestBattleStruct, 0, sizeof(gCustomTestBattleStruct));
    gBattleStruct = &gCustomTestBattleStruct;
    memset(&gSpecialStatuses[B_BATTLER_0], 0, sizeof(gSpecialStatuses[B_BATTLER_0]));
    memset(&gBattleMons[B_BATTLER_0], 0, sizeof(gBattleMons[B_BATTLER_0]));
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;

    SeedMon(&mon, SPECIES_PIKACHU, ITEM_LIGHT_BALL, MOVE_THUNDERBOLT, MOVE_PROTECT, MOVE_VOLT_SWITCH, MOVE_FAKE_OUT);
    SetMonData(&mon, MON_DATA_FRIENDSHIP, &maxFriendship);
    gBattleMons[B_BATTLER_0].species = SPECIES_PIKACHU;
    gBattleMons[B_BATTLER_0].affectionHearts = GetMonAffectionHearts(&mon);
    EXPECT_EQ(gBattleMons[B_BATTLER_0].affectionHearts, AFFECTION_FIVE_HEARTS);

    // Default save state: flag bit 15 is 0 (OFF) -> returns AFFECTION_NO_HEARTS.
    CustomSave_InitDefaults();
    EXPECT_EQ(CustomSave_GetFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON), FALSE);
    EXPECT_EQ(GetBattlerAffectionHearts(B_BATTLER_0), AFFECTION_NO_HEARTS);

    // Enabling assist flag restores affection hearts.
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON);
    EXPECT_EQ(GetBattlerAffectionHearts(B_BATTLER_0), AFFECTION_FIVE_HEARTS);

    // Invalid save header fails closed to AFFECTION_NO_HEARTS.
    CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON);
    gSaveBlock3Ptr->custom.magic = 0;
    EXPECT_EQ(GetBattlerAffectionHearts(B_BATTLER_0), AFFECTION_NO_HEARTS);

    gBattleStruct = savedBattleStruct;
    gSpecialStatuses[B_BATTLER_0] = savedSpecial;
    gBattleMons[B_BATTLER_0] = savedMon;
    gBattlerPositions[B_BATTLER_0] = savedPos;
    gBattleTypeFlags = savedFlags;
    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomAiTeamSelect ROM fallback avoids Tatsugiri in Singles and trims opponent party safely")
{
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    struct CustomAiTeamSelectDiag diag;
    u8 count;
    u32 i;

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));

    SeedMon(&selfParty[0], SPECIES_TATSUGIRI, ITEM_CHOICE_SCARF, MOVE_MUDDY_WATER, MOVE_DRACO_METEOR, MOVE_ICY_WIND, MOVE_PROTECT);
    SeedMon(&selfParty[1], SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_HIGH_HORSEPOWER, MOVE_U_TURN);
    SeedMon(&selfParty[2], SPECIES_DRAGONITE, ITEM_CHOICE_BAND, MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_FIRE_PUNCH);
    SeedMon(&selfParty[3], SPECIES_GHOLDENGO, ITEM_CHOICE_SPECS, MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_THUNDERBOLT, MOVE_TRICK);
    SeedMon(&selfParty[4], SPECIES_FLUTTER_MANE, ITEM_FOCUS_SASH, MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_DAZZLING_GLEAM, MOVE_PROTECT);
    SeedMon(&selfParty[5], SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT, MOVE_PROTECT);

    SeedMon(&oppParty[0], SPECIES_PELIPPER, ITEM_DAMP_ROCK, MOVE_SCALD, MOVE_HURRICANE, MOVE_TAILWIND, MOVE_PROTECT);
    SeedMon(&oppParty[1], SPECIES_FLOATZEL, ITEM_CHOICE_BAND, MOVE_WAVE_CRASH, MOVE_AQUA_JET, MOVE_ICE_SPINNER, MOVE_CRUNCH);
    SeedMon(&oppParty[2], SPECIES_SWAMPERT, ITEM_LEFTOVERS, MOVE_EARTHQUAKE, MOVE_LIQUIDATION, MOVE_ICE_PUNCH, MOVE_PROTECT);

    count = CustomAiTeamSelect_ApplyToParty(selfParty, 6, oppParty, 3, FALSE, 3, 0u, FALSE, &diag);
    EXPECT_EQ(count, 3u);
    EXPECT_EQ(diag.selectedCount, 3u);

    // Tatsugiri must be excluded in Singles, and trimmed trailing slots must be zeroed.
    for (i = 0; i < 3; i++)
        EXPECT(GetMonData(&selfParty[i], MON_DATA_SPECIES) != SPECIES_TATSUGIRI);
    for (i = 3; i < PARTY_SIZE; i++)
        EXPECT_EQ(GetMonData(&selfParty[i], MON_DATA_SPECIES), SPECIES_NONE);
}

TEST("CustomTeamPreview opponent selection trims 5-mon Singles trainer to 3 and keeps 3-mon trainer at 3")
{
    struct Pokemon savedPlayer[PARTY_SIZE];
    struct Pokemon savedEnemy[PARTY_SIZE];
    u8 savedPlayerCount = gPartiesCount[B_TRAINER_PLAYER];
    u8 savedEnemyCount = gPartiesCount[B_TRAINER_OPPONENT_A];
    u32 savedFlags = gBattleTypeFlags;
    struct Pokemon pl[PARTY_SIZE];
    struct Pokemon opp[PARTY_SIZE];
    struct CustomBattleRules rules;
    u8 applied;

    memcpy(savedPlayer, gParties[B_TRAINER_PLAYER], sizeof(savedPlayer));
    memcpy(savedEnemy, gParties[B_TRAINER_OPPONENT_A], sizeof(savedEnemy));

    memset(pl, 0, sizeof(pl));
    memset(opp, 0, sizeof(opp));
    SeedMon(&pl[0], SPECIES_FLUTTER_MANE, ITEM_FOCUS_SASH, MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_PROTECT, MOVE_ICY_WIND);
    SeedMon(&pl[1], SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, MOVE_WOOD_HAMMER, MOVE_GRASSY_GLIDE, MOVE_FAKE_OUT, MOVE_U_TURN);
    SeedMon(&pl[2], SPECIES_DRAGONITE, ITEM_CHOICE_BAND, MOVE_EXTREME_SPEED, MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_FIRE_PUNCH);

    SeedMon(&opp[0], SPECIES_TATSUGIRI, ITEM_NONE, MOVE_MUDDY_WATER, MOVE_DRACO_METEOR, MOVE_PROTECT, MOVE_ICY_WIND);
    SeedMon(&opp[1], SPECIES_GHOLDENGO, ITEM_NONE, MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_THUNDERBOLT, MOVE_PROTECT);
    SeedMon(&opp[2], SPECIES_INCINEROAR, ITEM_NONE, MOVE_FLARE_BLITZ, MOVE_KNOCK_OFF, MOVE_PARTING_SHOT, MOVE_PROTECT);
    SeedMon(&opp[3], SPECIES_TYRANITAR, ITEM_NONE, MOVE_ROCK_SLIDE, MOVE_CRUNCH, MOVE_LOW_KICK, MOVE_PROTECT);
    SeedMon(&opp[4], SPECIES_CORVIKNIGHT, ITEM_NONE, MOVE_BRAVE_BIRD, MOVE_BODY_PRESS, MOVE_ROOST, MOVE_PROTECT);

    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = TRUE;
    rules.allowDuplicateSpecies = TRUE;
    rules.minPartySize = 3;
    rules.maxPartySize = 3;

    // 5-mon opponent in Singles -> trims to 3 while preserving original 5-mon preview snapshot.
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    EXPECT_EQ(CustomTeamPreview_InitFromParties(pl, 3, opp, 5, 3, &rules), TRUE);
    applied = CustomTeamPreview_CommitOpponentSelectionForBattle();
    EXPECT_EQ(applied, 3u);
    EXPECT_EQ(gPartiesCount[B_TRAINER_OPPONENT_A], 3u);
    EXPECT_EQ(CustomTeamPreview_GetState()->opponentCount, 5u);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_OPPONENT_A][3], MON_DATA_SPECIES), SPECIES_NONE);

    // 3-mon opponent in Singles -> keeps all 3 mons intact.
    EXPECT_EQ(CustomTeamPreview_InitFromParties(pl, 3, opp, 3, 3, &rules), TRUE);
    applied = CustomTeamPreview_CommitOpponentSelectionForBattle();
    EXPECT_EQ(applied, 3u);
    EXPECT_EQ(gPartiesCount[B_TRAINER_OPPONENT_A], 3u);

    // Restore global parties and flags cleanly.
    memcpy(gParties[B_TRAINER_PLAYER], savedPlayer, sizeof(savedPlayer));
    memcpy(gParties[B_TRAINER_OPPONENT_A], savedEnemy, sizeof(savedEnemy));
    gPartiesCount[B_TRAINER_PLAYER] = savedPlayerCount;
    gPartiesCount[B_TRAINER_OPPONENT_A] = savedEnemyCount;
    gBattleTypeFlags = savedFlags;
}

#if CUSTOM_MGBA_EXT && CUSTOM_BALANCE
TEST("CustomAiTeamSelect HPTB syncs balanceModeMask and balanced Ledian types")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    struct CustomMgbaAiSelectPacket pkt;

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    CustomSave_InitDefaults();
    SeedMon(&selfParty[0], SPECIES_LEDIAN, ITEM_NONE, MOVE_BUG_BUZZ, MOVE_ROCK_SMASH, MOVE_PROTECT, MOVE_TAILWIND);
    SeedMon(&oppParty[0], SPECIES_LEDIAN, ITEM_NONE, MOVE_BUG_BUZZ, MOVE_ROCK_SMASH, MOVE_PROTECT, MOVE_TAILWIND);

    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.balanceModeMask, 0u);
    EXPECT_EQ(pkt.selfParty[0].type1, TYPE_BUG);
    EXPECT_EQ(pkt.selfParty[0].type2, TYPE_FLYING);
    EXPECT_EQ(pkt.oppParty[0].type1, TYPE_BUG);
    EXPECT_EQ(pkt.oppParty[0].type2, TYPE_FLYING);

    CustomBalance_SetBalanceModeEnabled(TRUE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.balanceModeMask, 0x0Fu);
    EXPECT_EQ(pkt.selfParty[0].type1, TYPE_BUG);
    EXPECT_EQ(pkt.selfParty[0].type2, TYPE_FIGHTING);
    EXPECT_EQ(pkt.oppParty[0].type1, TYPE_BUG);
    EXPECT_EQ(pkt.oppParty[0].type2, TYPE_FIGHTING);

    CustomBalance_SetBonusMovesEnabled(TRUE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.balanceModeMask, 0x1Fu);

    CustomBalance_SetChampionsModeEnabled(TRUE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.balanceModeMask, 0x1Fu | CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);

    gSaveBlock3Ptr->custom = savedCustom;
}
#endif // CUSTOM_MGBA_EXT && CUSTOM_BALANCE

#if CUSTOM_MGBA_EXT && CUSTOM_PASSIVE_ABILITY
TEST("CustomAiTeamSelect HPTB sets balanceModeMask bit 5 iff CustomPassive is enabled")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    struct CustomMgbaAiSelectPacket pkt;

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    CustomSave_InitDefaults();
    SeedMon(&selfParty[0], SPECIES_RAICHU, ITEM_NONE, MOVE_THUNDERBOLT, MOVE_GRASS_KNOT, MOVE_PROTECT, MOVE_FAKE_OUT);
    SeedMon(&oppParty[0], SPECIES_DUGTRIO, ITEM_NONE, MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_SUCKER_PUNCH, MOVE_PROTECT);

#if CUSTOM_BALANCE
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
#endif
    CustomPassive_SetEnabled(FALSE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.balanceModeMask & 0x20u, 0u);

    CustomPassive_SetEnabled(TRUE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.balanceModeMask & 0x20u, 0x20u);

#if CUSTOM_BALANCE
    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBalance_SetBonusMovesEnabled(TRUE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.balanceModeMask, 0x3Fu | CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);
#endif

    CustomPassive_SetEnabled(FALSE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 1, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.balanceModeMask & 0x20u, 0u);

    gSaveBlock3Ptr->custom = savedCustom;
}
#endif // CUSTOM_MGBA_EXT && CUSTOM_PASSIVE_ABILITY

#if CUSTOM_PASSIVE_ABILITY
TEST("CustomAiTeamSelect ROM fallback boosts passive powerhouse, weather setter, and immunity when ON and matches vanilla when OFF")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    u8 count;

    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
#if CUSTOM_BALANCE
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
#endif

    // Case 1: Passive Levitate flips Ground-weak Magneton ahead of higher-BST Arcanine vs Dugtrio only when ON.
    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    SeedMon(&selfParty[0], SPECIES_ARCANINE, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&selfParty[1], SPECIES_MAGNETON, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&oppParty[0], SPECIES_DUGTRIO, ITEM_NONE, MOVE_EARTHQUAKE, MOVE_ROCK_SLIDE, MOVE_SUCKER_PUNCH, MOVE_PROTECT);

    CustomPassive_SetEnabled(FALSE);
    count = CustomAiTeamSelect_ApplyToParty(selfParty, 2, oppParty, 1, FALSE, 1, 0u, FALSE, NULL);
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(GetMonData(&selfParty[0], MON_DATA_SPECIES), SPECIES_ARCANINE);

    memset(selfParty, 0, sizeof(selfParty));
    SeedMon(&selfParty[0], SPECIES_ARCANINE, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&selfParty[1], SPECIES_MAGNETON, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SetAllUnlockedMode(TRUE);
    count = CustomAiTeamSelect_ApplyToParty(selfParty, 2, oppParty, 1, FALSE, 1, 0u, FALSE, NULL);
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(GetMonData(&selfParty[0], MON_DATA_SPECIES), SPECIES_MAGNETON);

    // Case 2: Passive Huge Power (Magikarp, +14) and Drought (Sunkern, +10) beat lead Furret (+0) when ON, while OFF picks Furret first.
    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    SeedMon(&selfParty[0], SPECIES_FURRET, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&selfParty[1], SPECIES_MAGIKARP, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&selfParty[2], SPECIES_SUNKERN, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&oppParty[0], SPECIES_SNORLAX, ITEM_NONE, MOVE_BODY_SLAM, MOVE_CURSE, MOVE_REST, MOVE_EARTHQUAKE);

    CustomPassive_SetEnabled(FALSE);
    count = CustomAiTeamSelect_ApplyToParty(selfParty, 3, oppParty, 1, FALSE, 1, 0u, FALSE, NULL);
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(GetMonData(&selfParty[0], MON_DATA_SPECIES), SPECIES_FURRET);

    memset(selfParty, 0, sizeof(selfParty));
    SeedMon(&selfParty[0], SPECIES_FURRET, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&selfParty[1], SPECIES_MAGIKARP, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&selfParty[2], SPECIES_SUNKERN, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SetAllUnlockedMode(TRUE);
    count = CustomAiTeamSelect_ApplyToParty(selfParty, 3, oppParty, 1, FALSE, 2, 0u, FALSE, NULL);
    EXPECT_EQ(count, 2u);
    EXPECT_EQ(GetMonData(&selfParty[0], MON_DATA_SPECIES), SPECIES_MAGIKARP);
    EXPECT_EQ(GetMonData(&selfParty[1], MON_DATA_SPECIES), SPECIES_SUNKERN);

    CustomPassive_SetAllUnlockedMode(FALSE);
    CustomPassive_SetEnabled(FALSE);
    gSaveBlock3Ptr->custom = savedCustom;
}
#endif // CUSTOM_PASSIVE_ABILITY

#if CUSTOM_BALANCE
TEST("CustomAiTeamSelect ROM fallback GetSpeciesBst reacts to Balance Mode OFF -> ON -> OFF")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    const struct CustomAiBattlePlan *plan;
    u8 indices[PARTY_SIZE];
    u8 count;
    u8 teraType = TYPE_NORMAL;
    u8 dmaxOk = 10;
    bool32 hadOmniRing = CheckBagHasItem(ITEM_OMNI_RING, 1);

    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
#if CUSTOM_PASSIVE_ABILITY
    CustomPassive_SetEnabled(FALSE);
#endif
    if (!hadOmniRing)
        EXPECT_EQ(AddBagItem(ITEM_OMNI_RING, 1), TRUE);

    /* Case 1 (ScoreSelfCandidateFallback): Same-type Grass/Psychic pair in Doubles.
     * Exeggutor BST = 530 (+1), Calyrex vanilla BST = 500 (+0) -> Balance BST = 570 (+6). */
    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    SeedMon(&selfParty[0], SPECIES_EXEGGUTOR, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&selfParty[1], SPECIES_CALYREX, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&oppParty[0], SPECIES_SNORLAX, ITEM_NONE, MOVE_BODY_SLAM, MOVE_CURSE, MOVE_REST, MOVE_EARTHQUAKE);

    CustomBalance_SetBalanceModeEnabled(FALSE);
    count = CustomAiTeamSelect_ChooseIndices(selfParty, 2, oppParty, 1, TRUE, 1, 0u, FALSE, indices, PARTY_SIZE, NULL);
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(indices[0], 0u); /* Exeggutor (530 > 500) */

    CustomBalance_SetBalanceModeEnabled(TRUE);
    count = CustomAiTeamSelect_ChooseIndices(selfParty, 2, oppParty, 1, TRUE, 1, 0u, FALSE, indices, PARTY_SIZE, NULL);
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(indices[0], 1u); /* Calyrex (570 > 530) */

    CustomBalance_SetBalanceModeEnabled(FALSE);
    count = CustomAiTeamSelect_ChooseIndices(selfParty, 2, oppParty, 1, TRUE, 1, 0u, FALSE, indices, PARTY_SIZE, NULL);
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(indices[0], 0u); /* Back to vanilla Exeggutor */

    /* Case 2 (PopulateFallbackBattlePlan): Golbat (BST 455) vs Parasect (vanilla 405 -> Balance 510).
     * Pass NULL oppRoster so deterministic order [0, 1] isolates PopulateFallbackBattlePlan's BST comparison. */
    memset(selfParty, 0, sizeof(selfParty));
    SeedMon(&selfParty[0], SPECIES_GOLBAT, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SeedMon(&selfParty[1], SPECIES_PARASECT, ITEM_NONE, MOVE_BODY_SLAM, MOVE_SWIFT, MOVE_QUICK_ATTACK, MOVE_PROTECT);
    SetMonData(&selfParty[0], MON_DATA_TERA_TYPE, &teraType);
    SetMonData(&selfParty[1], MON_DATA_TERA_TYPE, &teraType);
    SetMonData(&selfParty[0], MON_DATA_DYNAMAX_LEVEL, &dmaxOk);
    SetMonData(&selfParty[1], MON_DATA_DYNAMAX_LEVEL, &dmaxOk);

    CustomBalance_SetBalanceModeEnabled(FALSE);
    count = CustomAiTeamSelect_ChooseIndices(selfParty, 2, NULL, 0, TRUE, 2, 0u, FALSE, indices, PARTY_SIZE, NULL);
    EXPECT_EQ(count, 2u);
    plan = CustomAiTeamSelect_GetBattlePlan();
    EXPECT_EQ(plan->valid, TRUE);
    EXPECT_EQ(plan->recTeraSlot, 0u);
    EXPECT_EQ(plan->recDmaxSlot, 0u);

    CustomBalance_SetBalanceModeEnabled(TRUE);
    count = CustomAiTeamSelect_ChooseIndices(selfParty, 2, NULL, 0, TRUE, 2, 0u, FALSE, indices, PARTY_SIZE, NULL);
    EXPECT_EQ(count, 2u);
    plan = CustomAiTeamSelect_GetBattlePlan();
    EXPECT_EQ(plan->valid, TRUE);
    EXPECT_EQ(plan->recTeraSlot, 1u);
    EXPECT_EQ(plan->recDmaxSlot, 1u);

    CustomBalance_SetBalanceModeEnabled(FALSE);
    count = CustomAiTeamSelect_ChooseIndices(selfParty, 2, NULL, 0, TRUE, 2, 0u, FALSE, indices, PARTY_SIZE, NULL);
    EXPECT_EQ(count, 2u);
    plan = CustomAiTeamSelect_GetBattlePlan();
    EXPECT_EQ(plan->valid, TRUE);
    EXPECT_EQ(plan->recTeraSlot, 0u);
    EXPECT_EQ(plan->recDmaxSlot, 0u);

    if (!hadOmniRing)
        RemoveBagItem(ITEM_OMNI_RING, 1);
    CustomAiTeamSelect_ResetBattlePlan();
    gSaveBlock3Ptr->custom = savedCustom;
}
#endif // CUSTOM_BALANCE

#if CUSTOM_MGBA_EXT
TEST("CustomAiTeamSelect BuildPacketWithVariety stamps HPTB context/seed while keeping 464B ABI")
{
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    struct CustomMgbaAiSelectPacket pkt;

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    SeedMon(&selfParty[0], SPECIES_CHARIZARD, ITEM_NONE, MOVE_FLAMETHROWER, MOVE_AIR_SLASH, MOVE_PROTECT, MOVE_NONE);
    SeedMon(&selfParty[1], SPECIES_BLASTOISE, ITEM_NONE, MOVE_SURF, MOVE_ICE_BEAM, MOVE_PROTECT, MOVE_NONE);
    SeedMon(&oppParty[0], SPECIES_SNORLAX, ITEM_NONE, MOVE_BODY_SLAM, MOVE_EARTHQUAKE, MOVE_PROTECT, MOVE_NONE);

    // Default BuildPacket stays strictly deterministic (ctx=0, seed=0).
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 2, oppParty, 1, FALSE, 2, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.selectionContext, CUSTOM_MGBA_AI_SELECT_CTX_DETERMINISTIC);
    EXPECT_EQ(pkt.selectionSeed, 0u);

    // BuildPacketWithVariety propagates context and non-zero seed at exact HPTB offsets.
    EXPECT_EQ(CustomAiTeamSelect_BuildPacketWithVariety(
                  selfParty, 2, oppParty, 1, FALSE, 2, 0u, FALSE,
                  CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY, 0x12345678u, &pkt),
              TRUE);
    EXPECT_EQ(pkt.selectionContext, CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY);
    EXPECT_EQ(pkt.selectionSeed, 0x12345678u);
}
#endif

TEST("CustomAiTeamSelect ROM fallback ChooseIndicesWithVariety varies close leads on rematch and locks first meeting")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    u8 indices[PARTY_SIZE];
    struct CustomAiTeamSelectDiag diag;
    u32 seed;
    u32 leadCounts[3] = { 0, 0, 0 };
    u32 retryAlt = 0;
    u32 rematchAlt = 0;

    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();

    // Three nearly-tied Normal-type attackers in Singles so fallback lead scores fall within close margin.
    SeedMon(&selfParty[0], SPECIES_SNORLAX, ITEM_NONE, MOVE_BODY_SLAM, MOVE_EARTHQUAKE, MOVE_CRUNCH, MOVE_PROTECT);
    SeedMon(&selfParty[1], SPECIES_URSARING, ITEM_NONE, MOVE_BODY_SLAM, MOVE_EARTHQUAKE, MOVE_CRUNCH, MOVE_PROTECT);
    SeedMon(&selfParty[2], SPECIES_KANGASKHAN, ITEM_NONE, MOVE_BODY_SLAM, MOVE_EARTHQUAKE, MOVE_CRUNCH, MOVE_PROTECT);
    SeedMon(&selfParty[3], SPECIES_ZIGZAGOON, ITEM_NONE, MOVE_TACKLE, MOVE_GROWL, MOVE_NONE, MOVE_NONE);
    SeedMon(&oppParty[0], SPECIES_MILOTIC, ITEM_NONE, MOVE_SURF, MOVE_ICE_BEAM, MOVE_RECOVER, MOVE_PROTECT);

    // FIRST_MEETING always locks to rank-1 even with non-zero seeds.
    for (seed = 1u; seed <= 20u; seed++)
    {
        EXPECT_EQ(CustomAiTeamSelect_ChooseIndicesWithVariety(
                      selfParty, 4, oppParty, 1, FALSE, 3, 0u, FALSE,
                      CUSTOM_MGBA_AI_SELECT_CTX_FIRST_MEETING, 100u + seed,
                      indices, PARTY_SIZE, &diag),
                  3u);
        EXPECT_EQ(diag.selectedRank, 0u);
        EXPECT(diag.variantCount >= 2u);
    }

    // LOSS_RETRY and REMATCH_VARIETY select multiple distinct leads across seeds, with rematch >= retry alt rate.
    for (seed = 1u; seed <= 60u; seed++)
    {
        EXPECT_EQ(CustomAiTeamSelect_ChooseIndicesWithVariety(
                      selfParty, 4, oppParty, 1, FALSE, 3, 0u, FALSE,
                      CUSTOM_MGBA_AI_SELECT_CTX_LOSS_RETRY, 2000u + seed,
                      indices, PARTY_SIZE, &diag),
                  3u);
        if (diag.selectedRank > 0u)
            retryAlt++;

        EXPECT_EQ(CustomAiTeamSelect_ChooseIndicesWithVariety(
                      selfParty, 4, oppParty, 1, FALSE, 3, 0u, FALSE,
                      CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY, 2000u + seed,
                      indices, PARTY_SIZE, &diag),
                  3u);
        if (diag.selectedRank > 0u)
            rematchAlt++;
        if (indices[0] < 3u)
            leadCounts[indices[0]]++;
    }

    EXPECT(rematchAlt > 0u);
    EXPECT(rematchAlt >= retryAlt);
    EXPECT((leadCounts[0] > 0u) + (leadCounts[1] > 0u) + (leadCounts[2] > 0u) >= 2u);
    CustomAiTeamSelect_ResetBattlePlan();
    gSaveBlock3Ptr->custom = savedCustom;
}

#if CUSTOM_MGBA_EXT && CUSTOM_PASSIVE_ABILITY
TEST("CustomAiTeamSelect stamps explicit HPTB passive eligibility masks for player unlock state")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon selfParty[PARTY_SIZE];
    struct Pokemon oppParty[PARTY_SIZE];
    struct CustomMgbaAiSelectPacket pkt;

    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    memset(selfParty, 0, sizeof(selfParty));
    memset(oppParty, 0, sizeof(oppParty));
    SeedMon(&selfParty[0], SPECIES_RAICHU, ITEM_NONE, MOVE_THUNDERBOLT, MOVE_PROTECT, MOVE_QUICK_ATTACK, MOVE_SWIFT);
    SeedMon(&oppParty[0], SPECIES_RAICHU, ITEM_NONE, MOVE_THUNDERBOLT, MOVE_PROTECT, MOVE_QUICK_ATTACK, MOVE_SWIFT);
    SeedMon(&oppParty[1], SPECIES_CHARIZARD, ITEM_NONE, MOVE_FLAMETHROWER, MOVE_PROTECT, MOVE_AIR_SLASH, MOVE_SWIFT);

    // Bit 29 ON, individual mode, only opp slot 1 (Charizard) unlocked -> opp mask = 0x80 | (1<<1).
    CustomPassive_SetEnabled(TRUE);
    CustomPassive_SetSpeciesExp(SPECIES_CHARIZARD, CustomPassive_GetRequiredExp(SPECIES_CHARIZARD));
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 2, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.selfPassiveEligibleMask, (u8)CUSTOM_MGBA_AI_PASSIVE_MASK_EXPLICIT);
    EXPECT_EQ(pkt.oppPassiveEligibleMask, (u8)(CUSTOM_MGBA_AI_PASSIVE_MASK_EXPLICIT | (1u << 1)));

    // All-unlocked mode enables both AI and player slots.
    CustomPassive_SetAllUnlockedMode(TRUE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfParty, 1, oppParty, 2, FALSE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.selfPassiveEligibleMask, (u8)(CUSTOM_MGBA_AI_PASSIVE_MASK_EXPLICIT | 0x3Fu));
    EXPECT_EQ(pkt.oppPassiveEligibleMask, (u8)(CUSTOM_MGBA_AI_PASSIVE_MASK_EXPLICIT | 0x03u));

    gSaveBlock3Ptr->custom = savedCustom;
}
#endif

#if CUSTOM_MGBA_EXT
TEST("CustomAiTeamSelect stamps HPTB 0x130 selfDecoyMask and applies soft ROM fallback decoy penalty")
{
    struct Pokemon selfBuf[PARTY_SIZE];
    struct Pokemon oppBuf[PARTY_SIZE];
    struct CustomMgbaAiSelectPacket pkt;
    u8 indices[PARTY_SIZE];
    u8 decoyMask = 0u;
    u8 decoySlot = PARTY_SIZE;
    bool32 foundDecoyPool = FALSE;
    u32 tries;
    u32 r;
    u32 i;

    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    CustomColosseum_SetSandboxUnlocked(TRUE);

    // Idle BuildPacket must set EXPLICIT bit (0x80) with zero decoy bits.
    memset(oppBuf, 0, sizeof(oppBuf));
    SeedMon(&oppBuf[0], SPECIES_SNORLAX, ITEM_NONE, MOVE_BODY_SLAM, MOVE_EARTHQUAKE, MOVE_PROTECT, MOVE_NONE);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(oppBuf, 1, oppBuf, 1, TRUE, 1, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.selfDecoyMask, (u8)CUSTOM_MGBA_AI_DECOY_MASK_EXPLICIT);

    // Build Rental 0 directly into gParties[B_TRAINER_PLAYER] to keep GBA test stack compact.
    EXPECT_EQ(CustomColosseum_BuildRentalTeam(0, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY, gParties[B_TRAINER_PLAYER]), PARTY_SIZE);

    for (tries = 0; tries < 24u && !foundDecoyPool; tries++)
    {
        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            decoyMask = CustomColosseum_GetActiveDecoyMask();
            if (decoyMask != 0u)
            {
                foundDecoyPool = TRUE;
                break;
            }
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
        if (!foundDecoyPool)
            CustomColosseum_AbortRun();
    }
    EXPECT_EQ(foundDecoyPool, TRUE);

    for (i = 0; i < PARTY_SIZE; i++)
    {
        if ((decoyMask & (1u << i)) != 0u)
        {
            decoySlot = (u8)i;
            break;
        }
    }
    EXPECT_LT(decoySlot, PARTY_SIZE);

    // HPTB 0x130 must carry EXPLICIT | activeDecoyMask.
    {
        const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
        EXPECT_EQ(CustomAiTeamSelect_BuildPacket(
            run->currentOpponentRoster, PARTY_SIZE,
            run->playerRoster, run->playerRosterCount,
            TRUE, 4, CustomColosseum_GetActiveBattleCoreMask(), FALSE, &pkt), TRUE);
        EXPECT_EQ(pkt.selfDecoyMask, (u8)(CUSTOM_MGBA_AI_DECOY_MASK_EXPLICIT | (decoyMask & 0x3Fu)));
    }

    // Verify ROM fallback soft decoy penalty: identical 6-mon roster where decoySlot is flagged as decoy
    // drops decoySlot on a neutral matchup, while an overwhelmingly favored counter slot STILL gets picked!
    {
        bool32 pickedNeutral = FALSE;
        bool32 pickedCounter = FALSE;

        memset(selfBuf, 0, sizeof(selfBuf));
        memset(oppBuf, 0, sizeof(oppBuf));
        for (i = 0; i < PARTY_SIZE; i++)
            SeedMon(&selfBuf[i], SPECIES_ARCANINE, ITEM_NONE, MOVE_FLAMETHROWER, MOVE_CRUNCH, MOVE_EXTREME_SPEED, MOVE_PROTECT);

        for (i = 0; i < 4u; i++)
            SeedMon(&oppBuf[i], SPECIES_SNORLAX, ITEM_NONE, MOVE_BODY_SLAM, MOVE_EARTHQUAKE, MOVE_PROTECT, MOVE_NONE);

        // Against neutral Snorlax, decoySlot suffers -28 soft penalty and is left off the 4-mon slice.
        EXPECT_EQ(CustomAiTeamSelect_ChooseIndices(selfBuf, PARTY_SIZE, oppBuf, 4, TRUE, 4, 0u, FALSE, indices, PARTY_SIZE, NULL), 4u);
        for (i = 0; i < 4u; i++)
        {
            if (indices[i] == decoySlot)
                pickedNeutral = TRUE;
        }
        EXPECT_EQ(pickedNeutral, FALSE);

        // Replace decoySlot with a Water/Ground Gastrodon against 4x-weak Magcargo opponents:
        // massive type advantage overcomes the -28 soft penalty, so decoySlot IS picked (never 0% banned!).
        SeedMon(&selfBuf[decoySlot], SPECIES_GASTRODON_WEST, ITEM_NONE, MOVE_EARTH_POWER, MOVE_SCALD, MOVE_ICE_BEAM, MOVE_PROTECT);
        for (i = 0; i < 4u; i++)
            SeedMon(&oppBuf[i], SPECIES_MAGCARGO, ITEM_NONE, MOVE_FLAMETHROWER, MOVE_ROCK_SLIDE, MOVE_PROTECT, MOVE_NONE);

        EXPECT_EQ(CustomAiTeamSelect_ChooseIndices(selfBuf, PARTY_SIZE, oppBuf, 4, TRUE, 4, 0u, FALSE, indices, PARTY_SIZE, NULL), 4u);
        for (i = 0; i < 4u; i++)
        {
            if (indices[i] == decoySlot)
                pickedCounter = TRUE;
        }
        EXPECT_EQ(pickedCounter, TRUE);
    }

    CustomColosseum_AbortRun();
    ZeroPlayerPartyMons();
    CustomSave_InitDefaults();
}

TEST("CustomAiTeamSelect HPTB symmetric Open Team Sheet populates oppOts[6] & BO3 masks without EV/stat leaks")
{
    struct CustomMgbaAiSelectPacket pkt;
    struct Pokemon selfBuf[PARTY_SIZE];
    struct Pokemon oppBuf[PARTY_SIZE];
    u8 mintTimid = NATURE_TIMID;
    u8 teraGhost = TYPE_GHOST;
    u8 picked[3] = { 0, 2, 4 };
    u32 i;

    CustomSave_InitDefaults();
    CustomColosseum_AbortRun();
    memset(selfBuf, 0, sizeof(selfBuf));
    memset(oppBuf, 0, sizeof(oppBuf));

    for (i = 0; i < PARTY_SIZE; i++)
    {
        SeedMon(&selfBuf[i], SPECIES_GARCHOMP, ITEM_LEFTOVERS, MOVE_EARTHQUAKE, MOVE_DRAGON_CLAW, MOVE_PROTECT, MOVE_ROCK_SLIDE);
        SeedMon(&oppBuf[i], SPECIES_FLUTTER_MANE, ITEM_FOCUS_SASH, MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT);
    }
    SeedMon(&oppBuf[0], SPECIES_ARCEUS_NORMAL, ITEM_SPLASH_PLATE, MOVE_JUDGMENT, MOVE_RECOVER, MOVE_PROTECT, MOVE_ICE_BEAM);
    SetMonData(&oppBuf[0], MON_DATA_HIDDEN_NATURE, &mintTimid);
    SetMonData(&oppBuf[0], MON_DATA_TERA_TYPE, &teraGhost);
    CalculateMonStats(&oppBuf[0]);

    /* 1. CLOSED sheet: sheetFlags == 0, oppOts zeroed, Arceus type stays hidden. */
    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 4u,
        CUSTOM_COLOSSEUM_SHEET_CLOSED, CUSTOM_COLOSSEUM_MATCH_BO1, NULL), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfBuf, PARTY_SIZE, oppBuf, PARTY_SIZE, FALSE, 3, 0u, FALSE, &pkt), TRUE);
    EXPECT_EQ(pkt.sheetFlags, 0u);
    EXPECT_EQ(pkt.oppOts[0].flags, 0u);
    EXPECT_EQ(pkt.oppOts[0].item, ITEM_NONE);
    EXPECT_EQ(pkt.oppOts[0].moves[0], MOVE_NONE);
    EXPECT_EQ(pkt.oppParty[0].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);
    CustomColosseum_AbortRun();

    /* 2. OPEN + FULL_BO3 sheet (Game 2 after Game 1 win): sheetFlags sets OPEN|BO3, oppOts[0] exposes
     * item/ability/4 moves/Tera/Mint nature + Water Plate type, and bo3PrevOppPickedMask/LeadMask reflect Game 1! */
    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 4u,
        CUSTOM_COLOSSEUM_SHEET_OPEN, CUSTOM_COLOSSEUM_MATCH_FULL_BO3, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_RecordSelectedSlots(picked, 3u);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK); /* Game 1 -> 1-0 */

    EXPECT_EQ(CustomAiTeamSelect_BuildPacket(selfBuf, PARTY_SIZE, oppBuf, PARTY_SIZE, FALSE, 3, 0u, FALSE, &pkt), TRUE);
    EXPECT_NE(pkt.sheetFlags & CUSTOM_MGBA_AI_SELECT_SHEET_OPEN, 0u);
    EXPECT_NE(pkt.sheetFlags & CUSTOM_MGBA_AI_SELECT_SHEET_BO3, 0u);
    EXPECT_EQ(pkt.bo3PrevOppPickedMask, (u8)((1u << 0) | (1u << 2) | (1u << 4)));
    EXPECT_EQ(pkt.bo3PrevOppLeadMask, (u8)(1u << 0));
    EXPECT_NE(pkt.oppOts[0].flags & CUSTOM_MGBA_AI_SELECT_OTS_FLAG_VALID, 0u);
    EXPECT_EQ(pkt.oppOts[0].item, ITEM_SPLASH_PLATE);
    EXPECT_EQ(pkt.oppOts[0].ability, ABILITY_MULTITYPE);
    EXPECT_EQ(pkt.oppOts[0].moves[0], MOVE_JUDGMENT);
    EXPECT_EQ(pkt.oppOts[0].moves[2], MOVE_PROTECT);
    EXPECT_EQ(pkt.oppOts[0].teraType, TYPE_GHOST);
    EXPECT_EQ(pkt.oppOts[0].nature, NATURE_TIMID);
    EXPECT_EQ(pkt.oppParty[0].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt.oppParty[0].type1, TYPE_WATER);
    EXPECT_EQ(pkt.oppParty[0].type2, TYPE_WATER);

    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
}
#endif
