#include "global.h"
#include "battle.h"
#include "battle_util.h"
#include "config/battle.h"
#include "config/caps.h"
#include "config/overworld.h"
#include "event_data.h"
#include "constants/battle.h"
#include "constants/flags.h"
#include "constants/items.h"
#include "constants/species.h"
#include "test/battle.h"
#include "test/test.h"

/*
 * Clear all 8 Gym Badge flags so badge-independence tests start from a
 * deterministic 0-badge save state.
 */
static void ClearAllBadges(void)
{
    FlagClear(FLAG_BADGE01_GET);
    FlagClear(FLAG_BADGE02_GET);
    FlagClear(FLAG_BADGE03_GET);
    FlagClear(FLAG_BADGE04_GET);
    FlagClear(FLAG_BADGE05_GET);
    FlagClear(FLAG_BADGE06_GET);
    FlagClear(FLAG_BADGE07_GET);
    FlagClear(FLAG_BADGE08_GET);
}

/*
 * Set all 8 Gym Badge flags to confirm disabled badge boosts remain inactive
 * even on saves that hold every vanilla badge.
 */
static void SetAllBadges(void)
{
    FlagSet(FLAG_BADGE01_GET);
    FlagSet(FLAG_BADGE02_GET);
    FlagSet(FLAG_BADGE03_GET);
    FlagSet(FLAG_BADGE04_GET);
    FlagSet(FLAG_BADGE05_GET);
    FlagSet(FLAG_BADGE06_GET);
    FlagSet(FLAG_BADGE07_GET);
    FlagSet(FLAG_BADGE08_GET);
}

TEST("CustomBadgeObedience keeps badge stat boosts, level caps, and catch malus disabled")
{
    u32 savedBattleTypeFlags = gBattleTypeFlags;
    u8 savedPositions[MAX_BATTLERS_COUNT];

    memcpy(savedPositions, gBattlerPositions, sizeof(gBattlerPositions));

    // Verify compile-time defaults decouple gameplay bonuses from Gym Badges.
    EXPECT_EQ(B_BADGE_BOOST, GEN_9);
    EXPECT_EQ(B_FRIENDSHIP_BOOST, FALSE);
    EXPECT_EQ(B_MISSING_BADGE_CATCH_MALUS, GEN_7);
    EXPECT_EQ(B_EXP_CAP_TYPE, EXP_CAP_NONE);
    EXPECT_EQ(B_LEVEL_CAP_TYPE, LEVEL_CAP_NONE);
    EXPECT_EQ(CUSTOM_DISABLE_OBEDIENCE, TRUE);
    EXPECT_EQ(CUSTOM_FIELD_MOVE_UNLOCK_MODE, CUSTOM_FIELD_MOVE_UNLOCK_KIT_FLAG_ONLY);

    // Even with all 8 Gym Badges set in a normal wild battle, no stat boost applies.
    SetAllBadges();
    gBattleTypeFlags = 0;
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    EXPECT_EQ(ShouldGetStatBadgeBoost(B_FLAG_BADGE_BOOST_ATTACK, B_BATTLER_0), FALSE);
    EXPECT_EQ(ShouldGetStatBadgeBoost(B_FLAG_BADGE_BOOST_DEFENSE, B_BATTLER_0), FALSE);
    EXPECT_EQ(ShouldGetStatBadgeBoost(B_FLAG_BADGE_BOOST_SPEED, B_BATTLER_0), FALSE);
    EXPECT_EQ(ShouldGetStatBadgeBoost(B_FLAG_BADGE_BOOST_SPATK, B_BATTLER_0), FALSE);
    EXPECT_EQ(ShouldGetStatBadgeBoost(B_FLAG_BADGE_BOOST_SPDEF, B_BATTLER_0), FALSE);

    ClearAllBadges();
    gBattleTypeFlags = savedBattleTypeFlags;
    memcpy(gBattlerPositions, savedPositions, sizeof(gBattlerPositions));
}

TEST("CustomBadgeObedience disables disobedience in wild and trainer battles with 0 badges")
{
    u32 savedBattleTypeFlags = gBattleTypeFlags;
    enum BattlerId savedAttacker = gBattlerAttacker;
    struct BattlePokemon savedMon = gBattleMons[B_BATTLER_0];

    ClearAllBadges();
    gBattlerAttacker = B_BATTLER_0;

    // Own-OT Lv50 starter/scouted Pokemon must obey in wild battles with 0 badges.
    gBattleTypeFlags = 0;
    gBattleMons[B_BATTLER_0].level = 50;
    gBattleMons[B_BATTLER_0].metLevel = 50;
    gBattleMons[B_BATTLER_0].otId = READ_OTID_FROM_SAVE;
    EXPECT_EQ(GetAttackerObedienceForAction(), OBEYS);

    // Outsider Lv100 Pokemon must also obey in regular trainer battles with 0 badges.
    gBattleTypeFlags = BATTLE_TYPE_TRAINER;
    gBattleMons[B_BATTLER_0].level = 100;
    gBattleMons[B_BATTLER_0].metLevel = 100;
    gBattleMons[B_BATTLER_0].otId = READ_OTID_FROM_SAVE ^ 0xDEADBEEFu;
    EXPECT_EQ(GetAttackerObedienceForAction(), OBEYS);

    gBattleMons[B_BATTLER_0] = savedMon;
    gBattlerAttacker = savedAttacker;
    gBattleTypeFlags = savedBattleTypeFlags;
}

WILD_BATTLE_TEST("CustomBadgeObedience removes default missing-badge wild catch penalty", u32 recordedOdds)
{
    bool32 hasAllBadges = FALSE;

    PARAMETRIZE { hasAllBadges = FALSE; }
    PARAMETRIZE { hasAllBadges = TRUE; }

    GIVEN {
        if (hasAllBadges)
            SetAllBadges();
        else
            ClearAllBadges();
        PLAYER(SPECIES_WOBBUFFET) { Level(50); }
        OPPONENT(SPECIES_CLEFFA) { Level(50); }
    } WHEN {
        TURN { USE_ITEM(player, ITEM_POKE_BALL); }
    } SCENE {
        CATCHING_CHANCE(&results[i].recordedOdds);
    } FINALLY {
        EXPECT_EQ(results[0].recordedOdds, results[1].recordedOdds);
        ClearAllBadges();
    }
}
