#include <string.h>
#include "global.h"
#include "custom/species_rank.h"
#include "pokemon.h"
#include "test/test.h"

/*
 * Compares two NUL-terminated strings for exact equality in unit assertions.
 */
static bool32 TestStrEq(const char *actual, const char *expected)
{
    if (actual == NULL || expected == NULL)
        return actual == expected;

    return strcmp(actual, expected) == 0;
}

TEST("CustomSpeciesRank anchor ordering, tier mapping, and out-of-range guards")
{
    u8 cosmog = CustomSpeciesRank_GetCostQuarter(SPECIES_COSMOG);
    u8 calyrex = CustomSpeciesRank_GetCostQuarter(SPECIES_CALYREX);
    u8 phione = CustomSpeciesRank_GetCostQuarter(SPECIES_PHIONE);
    u8 manaphy = CustomSpeciesRank_GetCostQuarter(SPECIES_MANAPHY);
    u8 mew = CustomSpeciesRank_GetCostQuarter(SPECIES_MEW);
    u8 garchomp = CustomSpeciesRank_GetCostQuarter(SPECIES_GARCHOMP);
    u8 flutterMane = CustomSpeciesRank_GetCostQuarter(SPECIES_FLUTTER_MANE);
    u8 necrozmaDuskMane = CustomSpeciesRank_GetCostQuarter(SPECIES_NECROZMA_DUSK_MANE);
    u8 arceus = CustomSpeciesRank_GetCostQuarter(SPECIES_ARCEUS);

    // Strictly ascending baseline ordering across agreed anchor species.
    EXPECT_GT(cosmog, 0);
    EXPECT_LT(cosmog, calyrex);
    EXPECT_LT(calyrex, phione);
    EXPECT_LT(phione, manaphy);
    EXPECT_LT(manaphy, mew);
    EXPECT_LT(mew, garchomp);
    EXPECT_LT(garchomp, flutterMane);
    EXPECT_LT(flutterMane, necrozmaDuskMane);
    EXPECT_LT(necrozmaDuskMane, arceus);
    EXPECT_LE(arceus, CUSTOM_SPECIES_COST_MAX);

    // Calyrex base vs Shadow Rider tier split.
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_CALYREX_SHADOW), CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_CALYREX), CUSTOM_SPECIES_TIER_E);

    // Form progression and Paradox comparison anchors.
    EXPECT_GT(CustomSpeciesRank_GetCostQuarter(SPECIES_NECROZMA_ULTRA), necrozmaDuskMane);
    EXPECT_GT(necrozmaDuskMane, CustomSpeciesRank_GetCostQuarter(SPECIES_NECROZMA));
    EXPECT_GT(flutterMane, CustomSpeciesRank_GetCostQuarter(SPECIES_IRON_THORNS));

    // SPECIES_NONE and out-of-range IDs (including SPECIES_EGG == NUM_SPECIES) fail closed.
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_NONE), 0);
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_NONE), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_GetFlags(SPECIES_NONE), 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_NONE), FALSE);

    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter((enum Species)NUM_SPECIES), 0);
    EXPECT_EQ(CustomSpeciesRank_GetTier((enum Species)NUM_SPECIES), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_GetFlags((enum Species)NUM_SPECIES), 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible((enum Species)NUM_SPECIES), FALSE);

    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter((enum Species)(NUM_SPECIES + 1)), 0);
    EXPECT_EQ(CustomSpeciesRank_GetFlags((enum Species)(NUM_SPECIES + 1)), 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible((enum Species)(NUM_SPECIES + 1)), FALSE);
}

TEST("CustomSpeciesRank tier boundaries and tier labels")
{
    // Exact lower/upper boundaries for all 9 tiers plus 0 and 255 extremes.
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(0), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(1), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(2), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(3), CUSTOM_SPECIES_TIER_E);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(6), CUSTOM_SPECIES_TIER_E);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(7), CUSTOM_SPECIES_TIER_D);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(10), CUSTOM_SPECIES_TIER_D);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(11), CUSTOM_SPECIES_TIER_C);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(14), CUSTOM_SPECIES_TIER_C);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(15), CUSTOM_SPECIES_TIER_B);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(18), CUSTOM_SPECIES_TIER_B);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(19), CUSTOM_SPECIES_TIER_A);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(22), CUSTOM_SPECIES_TIER_A);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(23), CUSTOM_SPECIES_TIER_S);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(26), CUSTOM_SPECIES_TIER_S);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(27), CUSTOM_SPECIES_TIER_SS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(32), CUSTOM_SPECIES_TIER_SS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(33), CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(40), CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(255), CUSTOM_SPECIES_TIER_EX);

    // UTF-8 labels for every valid tier and out-of-range fallback.
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_F), "F"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_E), "E"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_D), "D"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_C), "C"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_B), "B"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_A), "A"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_S), "S"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_SS), "SS"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_EX), "EX"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_COUNT), "?"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8((enum CustomSpeciesTier)99), "?"));
}

TEST("CustomSpeciesRank cost formatting and buffer boundary safety")
{
    char buf[16];
    char small[4];

    CustomSpeciesRank_FormatCostUtf8(0, buf, sizeof(buf));
    EXPECT(TestStrEq(buf, "0"));
    CustomSpeciesRank_FormatCostUtf8(1, buf, sizeof(buf));
    EXPECT(TestStrEq(buf, "0.25"));
    CustomSpeciesRank_FormatCostUtf8(2, buf, sizeof(buf));
    EXPECT(TestStrEq(buf, "0.5"));
    CustomSpeciesRank_FormatCostUtf8(3, buf, sizeof(buf));
    EXPECT(TestStrEq(buf, "0.75"));
    CustomSpeciesRank_FormatCostUtf8(4, buf, sizeof(buf));
    EXPECT(TestStrEq(buf, "1"));
    CustomSpeciesRank_FormatCostUtf8(18, buf, sizeof(buf));
    EXPECT(TestStrEq(buf, "4.5"));
    CustomSpeciesRank_FormatCostUtf8(38, buf, sizeof(buf));
    EXPECT(TestStrEq(buf, "9.5"));
    CustomSpeciesRank_FormatCostUtf8(40, buf, sizeof(buf));
    EXPECT(TestStrEq(buf, "10"));
    CustomSpeciesRank_FormatCostUtf8(255, buf, sizeof(buf));
    EXPECT(TestStrEq(buf, "63.75"));

    // NULL buffer and zero-length buffer must be safe no-ops.
    CustomSpeciesRank_FormatCostUtf8(18, NULL, sizeof(buf));
    memset(small, 0x5A, sizeof(small));
    CustomSpeciesRank_FormatCostUtf8(18, small, 0);
    EXPECT_EQ(small[0], 0x5A);

    // 1-byte buffer receives only NUL without writing past bufSize.
    memset(small, 0x5A, sizeof(small));
    CustomSpeciesRank_FormatCostUtf8(18, small, 1);
    EXPECT_EQ(small[0], '\0');
    EXPECT_EQ(small[1], 0x5A);

    // Truncated buffers remain NUL-terminated and preserve trailing sentinel bytes.
    memset(small, 0x5A, sizeof(small));
    CustomSpeciesRank_FormatCostUtf8(1, small, 3);
    EXPECT(TestStrEq(small, "0."));
    EXPECT_EQ(small[3], 0x5A);

    memset(small, 0x5A, sizeof(small));
    CustomSpeciesRank_FormatCostUtf8(40, small, 2);
    EXPECT(TestStrEq(small, "1"));
    EXPECT_EQ(small[2], 0x5A);
}

TEST("CustomSpeciesRank Scout eligibility and metadata flags")
{
    // Final evolved species are eligible with FINAL_STAGE set.
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_GARCHOMP), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_GARCHOMP) & CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_BUTTERFREE), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_BUTTERFREE) & CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE, 0);

    // Allowlisted pre-evolutions are eligible with PRE_EVO_EXCEPTION set.
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_PIKACHU), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_PIKACHU) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_HAPPINY), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_HAPPINY) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_CHANSEY), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_CHANSEY) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_PORYGON2), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_PORYGON2) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);

    // Ordinary unevolved species are excluded from Scout pools.
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_CATERPIE), FALSE);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_COSMOG), FALSE);

    // Battle-only, Mega, and Primal forms are excluded from Scout pools.
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_RAYQUAZA_MEGA), FALSE);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_NECROZMA_ULTRA), FALSE);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_GROUDON_PRIMAL), FALSE);
}

TEST("CustomSpeciesRank CalcPartyCostQuarter skips empty/egg slots without mutating party")
{
    struct Pokemon party[4];
    struct Pokemon snapshot[4];
    bool8 isEgg = TRUE;
    u16 expected;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_GARCHOMP, 50, 0, OTID_STRUCT_PLAYER_ID);
    // party[1] remains zeroed (empty slot).
    CreateMon(&party[2], SPECIES_PIKACHU, 50, 0, OTID_STRUCT_PLAYER_ID);
    SetMonData(&party[2], MON_DATA_IS_EGG, &isEgg);
    CreateMon(&party[3], SPECIES_FLUTTER_MANE, 50, 0, OTID_STRUCT_PLAYER_ID);

    memcpy(snapshot, party, sizeof(party));
    expected = (u16)(CustomSpeciesRank_GetCostQuarter(SPECIES_GARCHOMP)
                   + CustomSpeciesRank_GetCostQuarter(SPECIES_FLUTTER_MANE));

    // NULL and count == 0 return 0 safely.
    EXPECT_EQ(CustomSpeciesRank_CalcPartyCostQuarter(NULL, 4), 0);
    EXPECT_EQ(CustomSpeciesRank_CalcPartyCostQuarter(party, 0), 0);

    // Mixed party sums only valid non-egg entries and leaves caller storage bit-for-bit intact.
    EXPECT_EQ(CustomSpeciesRank_CalcPartyCostQuarter(party, ARRAY_COUNT(party)), expected);
    EXPECT_EQ(memcmp(party, snapshot, sizeof(party)), 0);
}
