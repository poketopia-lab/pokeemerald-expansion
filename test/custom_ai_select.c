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
#include "custom/mgba_ext.h"
#include "custom/team_preview.h"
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
#endif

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
