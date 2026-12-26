#include <string.h>
#include "global.h"
#include "custom/battle_rules.h"
#include "custom/colosseum.h"
#include "custom/species_rank.h"
#include "custom/team_preview.h"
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

TEST("CustomSpeciesRank propagated Plate, cosmetic, and Tera/Stellar form ranks match bases")
{
    u8 arceusBase = CustomSpeciesRank_GetCostQuarter(SPECIES_ARCEUS_NORMAL);
    struct Pokemon party[1];
    struct CustomBattleRules rules = {
        .maxSpeciesCostQuarter = 32,
    };
    struct CustomBattleRuleResult res;

    // Arceus Plate forms inherit Normal base override (38 / EX) and cannot bypass EX caps.
    EXPECT_EQ(arceusBase, 38);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_ARCEUS_FAIRY), arceusBase);
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_ARCEUS_FAIRY), CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_ARCEUS_GHOST), arceusBase);
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_ARCEUS_GHOST), CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_ARCEUS_FAIRY), FALSE);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_ARCEUS_GHOST), FALSE);

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_ARCEUS_FAIRY, 50, 0, OTID_STRUCT_PLAYER_ID);
    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED);
    EXPECT_EQ(res.slotA, 0);
    EXPECT_EQ(res.dupSpecies, SPECIES_ARCEUS_FAIRY);
    EXPECT_EQ(res.offendingCostQuarter, 38);
    EXPECT_EQ(res.totalCostQuarter, 38);

    // Cosmetic duplicates inherit their overridden anchor cost and tier.
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_UNOWN), 1);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_UNOWN_B), CustomSpeciesRank_GetCostQuarter(SPECIES_UNOWN));
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_UNOWN_B), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_UNOWN_B), FALSE);

    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_MAGEARNA), 26);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_MAGEARNA_ORIGINAL), CustomSpeciesRank_GetCostQuarter(SPECIES_MAGEARNA));
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_MAGEARNA_ORIGINAL), CUSTOM_SPECIES_TIER_S);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_MAGEARNA_ORIGINAL), FALSE);

    // Battle-only Tera and Terapagos forms never score below their respective base forms.
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_TEAL_TERA), CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_TEAL));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_WELLSPRING_TERA), CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_WELLSPRING));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_HEARTHFLAME_TERA), CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_HEARTHFLAME));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_CORNERSTONE_TERA), CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_CORNERSTONE));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_TERASTAL), CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_NORMAL));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_STELLAR), CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_NORMAL));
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

TEST("CustomSpeciesRank CustomBattleRules zero-initialized rules allow unlimited cost and report totalCostQuarter")
{
    struct Pokemon party[3];
    struct CustomBattleRules rules = { 0 };
    struct CustomBattleRuleResult res;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_ARCEUS, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_MIRAIDON, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_KORAIDON, 50, 0, OTID_STRUCT_PLAYER_ID);

    // Pre-fill result so the test also verifies InitRuleResult() zeroes new cost fields.
    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, 114);
    EXPECT_EQ(res.offendingCostQuarter, 0);
}

TEST("CustomSpeciesRank CustomBattleRules enforces maxTotalCostQuarter at exact boundary and rejects excess")
{
    struct Pokemon party[4];
    struct CustomBattleRules rules = {
        .maxTotalCostQuarter = 40,
    };
    struct CustomBattleRuleResult res;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_ARCEUS, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_CATERPIE, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_LEDYBA, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[3], SPECIES_CHERRIM, 50, 0, OTID_STRUCT_PLAYER_ID);

    // 38 + 1 + 1 == 40 passes at the exact inclusive cap.
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 3, &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, 40);
    EXPECT_EQ(res.offendingCostQuarter, 0);

    // Adding Cherrim (4) pushes total to 44 > 40 and fails with COST_LIMIT_EXCEEDED.
    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 4, &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_COST_LIMIT_EXCEEDED);
    EXPECT_EQ(res.slotA, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.slotB, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.dupItem, ITEM_NONE);
    EXPECT_EQ(res.dupSpecies, SPECIES_NONE);
    EXPECT_EQ(res.totalCostQuarter, 44);
    EXPECT_EQ(res.offendingCostQuarter, 0);
}

TEST("CustomSpeciesRank CustomBattleRules enforces maxSpeciesCostQuarter and reports offending slot")
{
    struct Pokemon party[3];
    struct CustomBattleRules rules = {
        .maxSpeciesCostQuarter = 14,
    };
    struct CustomBattleRuleResult res;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_MANAPHY, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_PHIONE, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_CHERRIM, 50, 0, OTID_STRUCT_PLAYER_ID);

    // 13 + 6 + 4 == 23, every species <= 14.
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, 23);
    EXPECT_EQ(res.offendingCostQuarter, 0);

    // Replacing slot 1 with Garchomp (21) raises total to 38 and fails per-species cap.
    CreateMon(&party[1], SPECIES_GARCHOMP, 50, 0, OTID_STRUCT_PLAYER_ID);
    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED);
    EXPECT_EQ(res.slotA, 1);
    EXPECT_EQ(res.slotB, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.dupItem, ITEM_NONE);
    EXPECT_EQ(res.dupSpecies, SPECIES_GARCHOMP);
    EXPECT_EQ(res.offendingCostQuarter, 21);
    EXPECT_EQ(res.totalCostQuarter, 38);

    // Exact inclusive per-species boundary: Manaphy (13) passes cap 13.
    rules.maxSpeciesCostQuarter = 13;
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 1, &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, 13);
    EXPECT_EQ(res.offendingCostQuarter, 0);

    // When both species and total caps fail, SPECIES_COST_EXCEEDED takes precedence.
    rules.maxSpeciesCostQuarter = 14;
    rules.maxTotalCostQuarter = 20;
    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED);
    EXPECT_EQ(res.slotA, 1);
    EXPECT_EQ(res.dupSpecies, SPECIES_GARCHOMP);
    EXPECT_EQ(res.offendingCostQuarter, 21);
    EXPECT_EQ(res.totalCostQuarter, 38);
}

TEST("CustomSpeciesRank CustomBattleRules cost checks ignore empty and Egg slots when allowEggs is TRUE")
{
    struct Pokemon party[3];
    struct CustomBattleRules rules = {
        .allowEggs = TRUE,
        .maxTotalCostQuarter = 40,
    };
    struct CustomBattleRuleResult res;
    bool8 isEgg = TRUE;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_ARCEUS, 50, 0, OTID_STRUCT_PLAYER_ID);
    // party[1] remains zeroed (empty slot).
    CreateMon(&party[2], SPECIES_GARCHOMP, 50, 0, OTID_STRUCT_PLAYER_ID);
    SetMonData(&party[2], MON_DATA_IS_EGG, &isEgg);

    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, 38);
    EXPECT_EQ(res.offendingCostQuarter, 0);

    // Egg wrapping high-cost Garchomp (21) does not trigger maxSpeciesCostQuarter (14).
    rules.maxSpeciesCostQuarter = 14;
    rules.maxTotalCostQuarter = 0;
    CreateMon(&party[0], SPECIES_MANAPHY, 50, 0, OTID_STRUCT_PLAYER_ID);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, 13);
    EXPECT_EQ(res.offendingCostQuarter, 0);
}

TEST("CustomSpeciesRank CustomBattleRules cost checks handle NULL outResult on pass and fail")
{
    struct Pokemon party[4];
    struct CustomBattleRules totalRules = {
        .maxTotalCostQuarter = 40,
    };
    struct CustomBattleRules speciesRules = {
        .maxSpeciesCostQuarter = 14,
    };

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_ARCEUS, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_CATERPIE, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_LEDYBA, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[3], SPECIES_CHERRIM, 50, 0, OTID_STRUCT_PLAYER_ID);

    // Total cost pass/fail with NULL outResult.
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 3, &totalRules, NULL), TRUE);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 4, &totalRules, NULL), FALSE);

    // Species cost fail/pass with NULL outResult.
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 3, &speciesRules, NULL), FALSE);
    CreateMon(&party[0], SPECIES_MANAPHY, 50, 0, OTID_STRUCT_PLAYER_ID);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 3, &speciesRules, NULL), TRUE);
}

TEST("CustomSpeciesRank Colosseum and TeamPreview early-return rule results zero-initialize cost fields")
{
    struct CustomBattleRuleResult res;

    // Invalid colosseumId triggers early return before any rule evaluation.
    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_COUNT, 0, 0, 0, 0, 0, &res),
              CUSTOM_COLOSSEUM_ERR_INVALID_ARG);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.slotA, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.slotB, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.dupItem, ITEM_NONE);
    EXPECT_EQ(res.dupSpecies, SPECIES_NONE);
    EXPECT_EQ(res.totalCostQuarter, 0u);
    EXPECT_EQ(res.offendingCostQuarter, 0u);

    // NULL outParty triggers early return with INVALID_PARTY.
    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomTeamPreview_BuildSelectedParty(NULL, 0, NULL, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_INVALID_PARTY);
    EXPECT_EQ(res.slotA, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.slotB, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.dupItem, ITEM_NONE);
    EXPECT_EQ(res.dupSpecies, SPECIES_NONE);
    EXPECT_EQ(res.totalCostQuarter, 0u);
    EXPECT_EQ(res.offendingCostQuarter, 0u);
}
