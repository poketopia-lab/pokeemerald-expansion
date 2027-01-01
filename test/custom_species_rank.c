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

TEST("CustomSpeciesRank Champions-aware anchor ordering, item-lock comparisons, and guards")
{
    u8 cosmog = CustomSpeciesRank_GetCostQuarter(SPECIES_COSMOG);
    u8 calyrex = CustomSpeciesRank_GetCostQuarter(SPECIES_CALYREX);
    u8 phione = CustomSpeciesRank_GetCostQuarter(SPECIES_PHIONE);
    u8 regice = CustomSpeciesRank_GetBaseCostQuarter(SPECIES_REGICE);
    u8 victini = CustomSpeciesRank_GetBaseCostQuarter(SPECIES_VICTINI);
    u8 garchomp = CustomSpeciesRank_GetCostQuarter(SPECIES_GARCHOMP);
    u8 flutterMane = CustomSpeciesRank_GetCostQuarter(SPECIES_FLUTTER_MANE);
    u8 necrozmaDuskMane = CustomSpeciesRank_GetCostQuarter(SPECIES_NECROZMA_DUSK_MANE);
    u8 arceus = CustomSpeciesRank_GetCostQuarter(SPECIES_ARCEUS);

    // Strictly ascending baseline ordering across curated anchor species.
    EXPECT_GT(cosmog, 0);
    EXPECT_LT(cosmog, phione);
    EXPECT_LT(phione, regice);
    EXPECT_LT(regice, victini);
    EXPECT_LT(victini, garchomp);
    EXPECT_LT(garchomp, flutterMane);
    EXPECT_LT(flutterMane, necrozmaDuskMane);
    EXPECT_LT(necrozmaDuskMane, arceus);
    EXPECT_LE(arceus, CUSTOM_SPECIES_COST_MAX);

    // Calyrex base vs Shadow Rider tier split.
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_CALYREX_SHADOW), CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTier(SPECIES_CALYREX), CUSTOM_SPECIES_MACRO_D);
    EXPECT_LT(calyrex, CustomSpeciesRank_GetCostQuarter(SPECIES_CALYREX_SHADOW));

    // Champions-aware & anomaly fixes: Regice > Eelektross, Victini > Zebstrika/Bouffalant,
    // Slaking/Regigigas properly penalized, Wishiwashi-Solo reflects Schooling, Ditto/Smeargle elevated.
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_REGICE, TRUE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_EELEKTROSS, TRUE, FALSE, 0));
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_VICTINI, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_ZEBSTRIKA, FALSE, FALSE, 0));
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_VICTINI, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_BOUFFALANT, FALSE, FALSE, 0));
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SLAKING, FALSE, FALSE, 0), 12u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_WISHIWASHI_SOLO, FALSE, FALSE, 0), 11u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DITTO, FALSE, FALSE, 0), 18u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SMEARGLE, TRUE, FALSE, 0), 20u);

    // Held-item lock opportunity cost: item-free base forms can equal/outrank item-locked forms.
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PALKIA, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PALKIA_ORIGIN, FALSE, FALSE, 0));
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DIALGA, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DIALGA_ORIGIN, FALSE, FALSE, 0));
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GARCHOMP, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GARCHOMP_MEGA, FALSE, FALSE, 0));
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SILVALLY_NORMAL, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SILVALLY_FIRE, FALSE, FALSE, 0));

    // Form progression, no-gimmick anchor, and calibrated meta anchors (Mewtwo, Sylveon, Ting-Lu, Ursaluna, Paradox).
    EXPECT_GT(CustomSpeciesRank_GetCostQuarter(SPECIES_NECROZMA_DUSK_MANE), CustomSpeciesRank_GetCostQuarter(SPECIES_NECROZMA));
    EXPECT_GT(flutterMane, CustomSpeciesRank_GetCostQuarter(SPECIES_IRON_THORNS));
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_MEWTWO), 27u);
    EXPECT_LT(CustomSpeciesRank_GetCostQuarter(SPECIES_MEWTWO), CustomSpeciesRank_GetCostQuarter(SPECIES_MEWTWO_MEGA_X));
    EXPECT_LT(CustomSpeciesRank_GetCostQuarter(SPECIES_MEWTWO_MEGA_X), CustomSpeciesRank_GetCostQuarter(SPECIES_MEWTWO_MEGA_Y));
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MEWTWO, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 26u);
    EXPECT_LT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MEWTWO, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_ALL),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MEWTWO_MEGA_Y, FALSE, FALSE, 0));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SYLVEON, FALSE, FALSE, 0), 18u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SYLVEON, TRUE, FALSE, 0), 19u);
    EXPECT_GT(CustomSpeciesRank_GetCostQuarter(SPECIES_SYLVEON), CustomSpeciesRank_GetCostQuarter(SPECIES_VAPOREON));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_TING_LU), 25u);
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_URSALUNA_BLOODMOON, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_URSALUNA, FALSE, FALSE, 0) + 2u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_CHARIZARD), 13u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_GARCHOMP), 20u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_SHEDINJA), 10u);

    // First-principles Lv50 combat-physics, 4-move-slot build & Doubles 2v2 partner-combo separation.
    EXPECT_GT(CustomSpeciesRank_GetCostQuarter(SPECIES_AGGRON), CustomSpeciesRank_GetCostQuarter(SPECIES_CHARIZARD));
    EXPECT_LE(CustomSpeciesRank_GetCostQuarter(SPECIES_VOLBEAT), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarter(SPECIES_ILLUMISE), 9u);
    EXPECT_LT(CustomSpeciesRank_GetCostQuarter(SPECIES_VOLBEAT), CustomSpeciesRank_GetCostQuarter(SPECIES_CHARIZARD));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_REGIROCK), 15u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_REGISTEEL), 16u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_ENAMORUS_THERIAN), 16u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_MAGNEZONE), 16u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarter(SPECIES_MR_RIME), 12u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarter(SPECIES_UNFEZANT), 12u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_DRACOZOLT), 16u);
    EXPECT_GT(CustomSpeciesRank_GetCostQuarter(SPECIES_DRACOZOLT), CustomSpeciesRank_GetCostQuarter(SPECIES_RHYPERIOR));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_REGIDRAGO), 18u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_ARAQUANID), 16u);
    EXPECT_GT(CustomSpeciesRank_GetCostQuarter(SPECIES_ARAQUANID), CustomSpeciesRank_GetCostQuarter(SPECIES_RHYPERIOR));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_BLASTOISE), 16u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarter(SPECIES_EXEGGUTOR_ALOLA), 11u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_DEOXYS_ATTACK), 24u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_REGIGIGAS, FALSE, FALSE, 0), 10u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_REGIGIGAS, TRUE, FALSE, 0), 18u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_REGIGIGAS, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 23u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SLAKING, FALSE, FALSE, 0), 11u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SLAKING, TRUE, FALSE, 0), 17u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SLAKING, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 22u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_WEEZING_GALAR, TRUE, FALSE, 0), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_WEEZING, TRUE, FALSE, 0), 17u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_ORANGURU, TRUE, FALSE, 0), 13u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TOEDSCRUEL, TRUE, FALSE, 0), 14u);
    // Wave 7/8 full-roster checks: 1-Mega-slot opportunity cost, low-tier rescue, Pyukumuku Singles stall, and Blissey S > D.
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_VENUSAUR_MEGA), 19u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_PYROAR_MEGA), 19u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarter(SPECIES_DARKRAI_MEGA), 17u);
    EXPECT_LT(CustomSpeciesRank_GetCostQuarter(SPECIES_DARKRAI_MEGA), CustomSpeciesRank_GetCostQuarter(SPECIES_DARKRAI));
    EXPECT_LE(CustomSpeciesRank_GetCostQuarter(SPECIES_CLEFABLE_MEGA), 15u);
    EXPECT_LT(CustomSpeciesRank_GetCostQuarter(SPECIES_CLEFABLE_MEGA), CustomSpeciesRank_GetCostQuarter(SPECIES_CLEFABLE));
    EXPECT_LE(CustomSpeciesRank_GetCostQuarter(SPECIES_AUDINO_MEGA), 12u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_APPLETUN), 10u);
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PACHIRISU, TRUE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PACHIRISU, FALSE, FALSE, 0));
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_BLISSEY, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_BLISSEY, TRUE, FALSE, 0));
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PYUKUMUKU, FALSE, FALSE, 0), 11u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PYUKUMUKU, TRUE, FALSE, 0), 5u);
    // Wave 9 Singles defensive wall model & Doubles passive-wall separation.
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_ALOMOMOLA, FALSE, FALSE, 0), 17u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_ALOMOMOLA, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_ALOMOMOLA, TRUE, FALSE, 0) + 4u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_BLISSEY, FALSE, FALSE, 0), 17u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SKARMORY, FALSE, FALSE, 0), 18u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_QUAGSIRE, FALSE, FALSE, 0), 14u);
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_QUAGSIRE, FALSE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_QUAGSIRE, TRUE, FALSE, 0));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_UMBREON, FALSE, FALSE, 0), 15u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SLOWBRO, FALSE, FALSE, 0), 16u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MANTINE, FALSE, FALSE, 0), 13u);

    // SPECIES_NONE and out-of-range IDs (including SPECIES_EGG == NUM_SPECIES) fail closed.
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_NONE), 0);
    EXPECT_EQ(CustomSpeciesRank_GetBaseCostQuarter(SPECIES_NONE), 0);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_NONE, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_ALL), 0);
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_NONE), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTier(SPECIES_NONE), CUSTOM_SPECIES_MACRO_F);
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

TEST("CustomSpeciesRank 16 fine tiers, 9 macro tiers, and UTF-8 labels")
{
    // Exact lower/upper boundaries for all 16 fine tiers plus 0 and 255 extremes.
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(0), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(1), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(2), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(3), CUSTOM_SPECIES_TIER_E_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(4), CUSTOM_SPECIES_TIER_E_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(5), CUSTOM_SPECIES_TIER_E_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(6), CUSTOM_SPECIES_TIER_E_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(7), CUSTOM_SPECIES_TIER_D_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(8), CUSTOM_SPECIES_TIER_D_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(9), CUSTOM_SPECIES_TIER_D_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(10), CUSTOM_SPECIES_TIER_D_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(11), CUSTOM_SPECIES_TIER_C_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(12), CUSTOM_SPECIES_TIER_C_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(13), CUSTOM_SPECIES_TIER_C_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(14), CUSTOM_SPECIES_TIER_C_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(15), CUSTOM_SPECIES_TIER_B_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(16), CUSTOM_SPECIES_TIER_B_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(17), CUSTOM_SPECIES_TIER_B_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(18), CUSTOM_SPECIES_TIER_B_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(19), CUSTOM_SPECIES_TIER_A_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(20), CUSTOM_SPECIES_TIER_A_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(21), CUSTOM_SPECIES_TIER_A_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(22), CUSTOM_SPECIES_TIER_A_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(23), CUSTOM_SPECIES_TIER_S_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(24), CUSTOM_SPECIES_TIER_S_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(25), CUSTOM_SPECIES_TIER_S_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(26), CUSTOM_SPECIES_TIER_S_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(27), CUSTOM_SPECIES_TIER_SS_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(29), CUSTOM_SPECIES_TIER_SS_MINUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(30), CUSTOM_SPECIES_TIER_SS_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(32), CUSTOM_SPECIES_TIER_SS_PLUS);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(33), CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(40), CUSTOM_SPECIES_TIER_EX);
    EXPECT_EQ(CustomSpeciesRank_GetTierFromCost(255), CUSTOM_SPECIES_TIER_EX);

    // Macro bucket mapping agrees with fine tier boundaries.
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromCost(2), CUSTOM_SPECIES_MACRO_F);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromCost(3), CUSTOM_SPECIES_MACRO_E);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromCost(6), CUSTOM_SPECIES_MACRO_E);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromCost(14), CUSTOM_SPECIES_MACRO_C);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromCost(15), CUSTOM_SPECIES_MACRO_B);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromCost(26), CUSTOM_SPECIES_MACRO_S);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromCost(32), CUSTOM_SPECIES_MACRO_SS);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromCost(33), CUSTOM_SPECIES_MACRO_EX);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromTier(CUSTOM_SPECIES_TIER_A_PLUS), CUSTOM_SPECIES_MACRO_A);
    EXPECT_EQ(CustomSpeciesRank_GetMacroTierFromTier(CUSTOM_SPECIES_TIER_COUNT), CUSTOM_SPECIES_MACRO_F);

    // UTF-8 labels for 16 fine tiers, 9 macro tiers, and out-of-range fallback.
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_F), "F"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_E_MINUS), "E-"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_E_PLUS), "E+"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_B_PLUS), "B+"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_S_MINUS), "S-"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_SS_PLUS), "SS+"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_EX), "EX"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8(CUSTOM_SPECIES_TIER_COUNT), "?"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetTierLabelUtf8((enum CustomSpeciesTier)99), "?"));

    EXPECT(TestStrEq(CustomSpeciesRank_GetMacroTierLabelUtf8(CUSTOM_SPECIES_MACRO_F), "F"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetMacroTierLabelUtf8(CUSTOM_SPECIES_MACRO_C), "C"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetMacroTierLabelUtf8(CUSTOM_SPECIES_MACRO_EX), "EX"));
    EXPECT(TestStrEq(CustomSpeciesRank_GetMacroTierLabelUtf8(CUSTOM_SPECIES_MACRO_COUNT), "?"));
}

TEST("CustomSpeciesRank multi-rule context resolver handles Inverse, Dynamax, Tera, and Mega exceptions")
{
    struct Pokemon party[1];
    struct CustomBattleRules rules = {
        .maxSpeciesCostQuarter = 18,
        .useContextCost = TRUE,
        .isDoublesRule = FALSE,
        .isInverseRule = TRUE,
        .allowedGimmickMask = CUSTOM_SPECIES_RANK_GIMMICK_TERA,
    };
    struct CustomBattleRuleResult res;

    // Auto-computed Electric/Flying and Hustle Dynamax surges (Kilowattrel, Durant, Dracozolt, Flapple)
    // evaluated strictly per single ability (no Hustle+Sand Rush or Shadow Tag+Competitive stacking),
    // plus dominant-ability baselines (Sableye/Klefki Prankster, Cinderace Libero) and battle-form linking.
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_KILOWATTREL, FALSE, FALSE, 0), 14u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_KILOWATTREL, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DURANT, FALSE, FALSE, 0), 14u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DURANT, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DRACOZOLT, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 20u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_LILLIGANT_HISUI, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 21u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GOTHITELLE, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GOTHITELLE, TRUE, FALSE, 0));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SABLEYE, TRUE, FALSE, 0), 12u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_KLEFKI, FALSE, FALSE, 0), 14u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_CINDERACE, FALSE, FALSE, 0), 18u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_FLAPPLE, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 13u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_MINIOR_METEOR_RED), 14u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MINIOR_METEOR_RED, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 17u);

    // Dynamax held-item meta (Steam Engine + WP Coalossal Singles vs Doubles, bulky WP Tyranitar/Metagross/Rhyperior/Glastrier)
    // and anti-phazing / fixed-damage regressions (Skarmory/Hippowdon/Ting-Lu/Blissey/Wobbuffet drop under Dynamax-only).
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_COALOSSAL, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 15u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_COALOSSAL, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 22u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TYRANITAR, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 22u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_METAGROSS, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 21u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_RHYPERIOR, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 19u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GLASTRIER, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 17u);
    EXPECT_LT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SKARMORY, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SKARMORY, FALSE, FALSE, 0));
    EXPECT_LT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_HIPPOWDON, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_HIPPOWDON, FALSE, FALSE, 0));
    EXPECT_LT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TING_LU, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TING_LU, FALSE, FALSE, 0));
    EXPECT_LT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_BLISSEY, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_BLISSEY, FALSE, FALSE, 0));
    EXPECT_LT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_WOBBUFFET, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_WOBBUFFET, FALSE, FALSE, 0));

    // Signature Z-Moves, ROM Z_EFFECT_* status combos (Z-Hypnosis Xurkitree, Z-Rain Dance Manaphy),
    // 2-turn Z (Freeze Shock Kyurem-Black), and regular Type-Z (Victini, Tapu Koko, Garchomp),
    // while niche signature-Z (Decidueye) stays balanced and Pikachu stays Light-Ball-restrained.
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_INCINEROAR, FALSE, FALSE, 0), 16u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_INCINEROAR, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 21u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_INCINEROAR, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 26u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DECIDUEYE, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 16u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MIMIKYU_DISGUISED, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 23u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_XURKITREE, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 23u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_VICTINI, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 20u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_KYUREM_BLACK, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 33u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TAPU_KOKO, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 24u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PIKACHU, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PIKACHU, FALSE, FALSE, 0));

    // Meta-relative held-item-aware Mega evaluation across all 4 base contexts (S/D x Normal/Inverse):
    // standalone Mega/Primal/Ultra/Tera-only forms hold their own ranks while base forms are scored on
    // regular held items (Ditto/Pelipper/Tapu Lele/Garchomp/Ferrothorn rise; Toxapex/Blissey/Audino drop).
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_KANGASKHAN, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 12u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_KANGASKHAN_MEGA, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 24u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_KANGASKHAN_MEGA, TRUE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 28u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MAWILE, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 9u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MAWILE_MEGA, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 22u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MAWILE_MEGA, FALSE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 17u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_CHARIZARD, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 12u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_CHARIZARD_MEGA_Y, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 24u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_CHARIZARD, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA | CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GENGAR, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 15u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GENGAR_MEGA, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 26u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SABLEYE, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 10u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SABLEYE_MEGA, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 20u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_ZYGARDE_50_POWER_CONSTRUCT, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 28u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_ZYGARDE_MEGA, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 37u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GROUDON, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 32u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GROUDON_PRIMAL, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 37u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_AUDINO, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 10u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DITTO, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 21u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DITTO, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 15u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DITTO, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z | CUSTOM_SPECIES_RANK_GIMMICK_ULTRA), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PELIPPER, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 22u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PELIPPER, TRUE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GARCHOMP, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 21u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TAPU_LELE, FALSE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 21u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TOXAPEX, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 17u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TOXAPEX, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 17u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TOXAPEX, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 17u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TOXAPEX, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 18u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TERAPAGOS_STELLAR, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_ALL), 35u);

    // Context-separated 4x4 Dynamax & Z-Move checks: Cobalion Beat Up Doubles-only, phazer regression
    // Singles-only, Coalossal Inverse Doubles, Incineroar Inverse Z, and Snorlax Inverse Normal Z.
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_COBALION, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_COBALION, FALSE, FALSE, 0));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_COBALION, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_COBALION, TRUE, FALSE, 0) + 4u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_COALOSSAL, FALSE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 14u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_COALOSSAL, TRUE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SKARMORY, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SKARMORY, TRUE, FALSE, 0));
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TING_LU, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TING_LU, TRUE, FALSE, 0));
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_INCINEROAR, FALSE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_INCINEROAR, TRUE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_Z), 23u);
    EXPECT_GT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SNORLAX, FALSE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_Z),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SNORLAX, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z));

    // Inverse Battle flips Ferrothorn down and Regice up; standalone Mega forms reflect Inverse cleanly.
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_FERROTHORN, FALSE, FALSE, 0), 20u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_FERROTHORN, FALSE, TRUE, 0), 13u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_FERROTHORN, FALSE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 15u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_REGICE, FALSE, FALSE, 0), 13u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_REGICE, FALSE, TRUE, 0), 18u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MAWILE_MEGA, TRUE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 18u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_KANGASKHAN_MEGA, FALSE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 27u);

    // Shedinja splits sharply between Normal+Tera (25 S / 24 D), Inverse+Tera (17 S / 16 D), and Inverse+None (5).
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SHEDINJA, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 25u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SHEDINJA, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 24u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SHEDINJA, FALSE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 17u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SHEDINJA, TRUE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 16u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SHEDINJA, FALSE, TRUE, 0), 5u);

    // Defensive-first 1-Tera-per-team Terastallization synergies and S/D + Normal/Inverse separation:
    // Normal Tera Ghost blanks Shadow Tag/Fake Out/Seismic Toss, while Inverse removes Tera Ghost drops
    // and intensifies Tera Grass counterplay (Amoonguss drops -1 in Inverse Doubles).
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_HEATRAN, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 24u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SERPERIOR, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GOODRA_HISUI, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 22u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_ORTHWORM, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 14u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_COMFEY, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 15u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PAWMOT, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 18u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TORKOAL, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA), 24u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_WOBBUFFET, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_WOBBUFFET, FALSE, FALSE, 0) - 2u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_WOBBUFFET, FALSE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_WOBBUFFET, FALSE, TRUE, 0) - 1u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SMEARGLE, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SMEARGLE, TRUE, FALSE, 0) - 2u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GOTHITELLE, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GOTHITELLE, TRUE, FALSE, 0) - 1u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GOTHITELLE, TRUE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GOTHITELLE, TRUE, TRUE, 0));
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_AMBIPOM, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_AMBIPOM, FALSE, FALSE, 0) - 1u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_HITMONCHAN, FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_HITMONCHAN, FALSE, FALSE, 0));
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_HITMONCHAN, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_HITMONCHAN, TRUE, FALSE, 0) - 1u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SABLEYE, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SABLEYE, TRUE, FALSE, 0) - 1u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_AMOONGUSS, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_AMOONGUSS, TRUE, FALSE, 0));
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_AMOONGUSS, TRUE, TRUE, CUSTOM_SPECIES_RANK_GIMMICK_TERA),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_AMOONGUSS, TRUE, TRUE, 0) - 1u);

    // Context-aware CustomBattleRules_ValidateParty enforces Shedinja cap by active rule context.
    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_SHEDINJA, 50, 0, OTID_STRUCT_PLAYER_ID);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 1, &rules, &res), TRUE);
    EXPECT_EQ(res.totalCostQuarter, 17u);

    rules.isInverseRule = FALSE;
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 1, &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED);
    EXPECT_EQ(res.offendingCostQuarter, 25u);
}

TEST("CustomSpeciesRank held-item and move-aware resolution bills Mega/Primal/Ultra forms only when equipped")
{
    struct Pokemon party[1];
    struct Pokemon snapshot[1];
    struct CustomBattleRules rules = {
        .maxSpeciesCostQuarter = 14,
        .useContextCost = TRUE,
        .isDoublesRule = FALSE,
        .isInverseRule = FALSE,
        .allowedGimmickMask = CUSTOM_SPECIES_RANK_GIMMICK_MEGA,
    };
    struct CustomBattleRuleResult res;
    u16 item;
    u16 move;

    // 1) Kangaskhan with Choice Band stays non-Mega (12 C-) under Mega rules; Kangaskhanite bills as Mega (24 S-).
    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_KANGASKHAN, 50, 0, OTID_STRUCT_PLAYER_ID);
    item = ITEM_CHOICE_BAND;
    SetMonData(&party[0], MON_DATA_HELD_ITEM, &item);
    memcpy(snapshot, party, sizeof(party));
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_MEGA), SPECIES_KANGASKHAN);
    EXPECT_EQ(CustomSpeciesRank_GetMonCostQuarterForContext(&party[0], FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 12u);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 1, &rules, &res), TRUE);
    EXPECT_EQ(res.totalCostQuarter, 12u);
    EXPECT_EQ(memcmp(party, snapshot, sizeof(party)), 0);

    item = ITEM_KANGASKHANITE;
    SetMonData(&party[0], MON_DATA_HELD_ITEM, &item);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_MEGA), SPECIES_KANGASKHAN_MEGA);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_NONE), SPECIES_KANGASKHAN);
    EXPECT_EQ(CustomSpeciesRank_GetMonCostQuarterForContext(&party[0], FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 24u);
    EXPECT_EQ(CustomSpeciesRank_GetMonCostQuarterForContext(&party[0], TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 25u);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 1, &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED);
    EXPECT_EQ(res.offendingCostQuarter, 24u);

    // 2) Charizard differentiates Heavy-Duty Boots (12), Charizardite X (21), and Charizardite Y (22 S / 24 D).
    CreateMon(&party[0], SPECIES_CHARIZARD, 50, 0, OTID_STRUCT_PLAYER_ID);
    item = ITEM_HEAVY_DUTY_BOOTS;
    SetMonData(&party[0], MON_DATA_HELD_ITEM, &item);
    EXPECT_EQ(CustomSpeciesRank_GetMonCostQuarterForContext(&party[0], FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 12u);
    item = ITEM_CHARIZARDITE_X;
    SetMonData(&party[0], MON_DATA_HELD_ITEM, &item);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_MEGA), SPECIES_CHARIZARD_MEGA_X);
    EXPECT_EQ(CustomSpeciesRank_GetMonCostQuarterForContext(&party[0], FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 21u);
    item = ITEM_CHARIZARDITE_Y;
    SetMonData(&party[0], MON_DATA_HELD_ITEM, &item);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_MEGA), SPECIES_CHARIZARD_MEGA_Y);
    EXPECT_EQ(CustomSpeciesRank_GetMonCostQuarterForContext(&party[0], TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 24u);

    // 3) Rayquaza with Dragon Ascent resolves to Mega Rayquaza (39) under Mega rules only.
    CreateMon(&party[0], SPECIES_RAYQUAZA, 50, 0, OTID_STRUCT_PLAYER_ID);
    move = MOVE_EXTREME_SPEED;
    SetMonData(&party[0], MON_DATA_MOVE1, &move);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_MEGA), SPECIES_RAYQUAZA);
    move = MOVE_DRAGON_ASCENT;
    SetMonData(&party[0], MON_DATA_MOVE2, &move);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_MEGA), SPECIES_RAYQUAZA_MEGA);
    EXPECT_EQ(CustomSpeciesRank_GetMonCostQuarterForContext(&party[0], FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 39u);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_NONE), SPECIES_RAYQUAZA);

    // 4) Necrozma-Dusk-Mane with Ultranecrozium Z resolves to Ultra Necrozma (36) under Z/Ultra rules.
    CreateMon(&party[0], SPECIES_NECROZMA_DUSK_MANE, 50, 0, OTID_STRUCT_PLAYER_ID);
    item = ITEM_LEFTOVERS;
    SetMonData(&party[0], MON_DATA_HELD_ITEM, &item);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_Z | CUSTOM_SPECIES_RANK_GIMMICK_ULTRA), SPECIES_NECROZMA_DUSK_MANE);
    item = ITEM_ULTRANECROZIUM_Z;
    SetMonData(&party[0], MON_DATA_HELD_ITEM, &item);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_Z | CUSTOM_SPECIES_RANK_GIMMICK_ULTRA), SPECIES_NECROZMA_ULTRA);
    EXPECT_EQ(CustomSpeciesRank_GetMonCostQuarterForContext(&party[0], FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_Z | CUSTOM_SPECIES_RANK_GIMMICK_ULTRA), 36u);

    // 5) 2-hop Zygarde-50% Power Construct + Zygardite resolves to Mega Zygarde (37) under Mega rules.
    CreateMon(&party[0], SPECIES_ZYGARDE_50_POWER_CONSTRUCT, 50, 0, OTID_STRUCT_PLAYER_ID);
    item = ITEM_ZYGARDITE;
    SetMonData(&party[0], MON_DATA_HELD_ITEM, &item);
    EXPECT_EQ(CustomSpeciesRank_ResolveMonCostSpecies(&party[0], CUSTOM_SPECIES_RANK_GIMMICK_MEGA), SPECIES_ZYGARDE_MEGA);
    EXPECT_EQ(CustomSpeciesRank_GetMonCostQuarterForContext(&party[0], FALSE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_MEGA), 37u);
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

    CustomSpeciesRank_FormatCostUtf8(18, NULL, sizeof(buf));
    memset(small, 0x5A, sizeof(small));
    CustomSpeciesRank_FormatCostUtf8(18, small, 0);
    EXPECT_EQ(small[0], 0x5A);

    memset(small, 0x5A, sizeof(small));
    CustomSpeciesRank_FormatCostUtf8(18, small, 1);
    EXPECT_EQ(small[0], '\0');
    EXPECT_EQ(small[1], 0x5A);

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
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_GARCHOMP), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_GARCHOMP) & CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_BUTTERFREE), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_BUTTERFREE) & CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE, 0);

    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_PIKACHU), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_PIKACHU) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_HAPPINY), TRUE);
    EXPECT_EQ(CustomSpeciesRank_GetFlags(SPECIES_HAPPINY) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_CHANSEY), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_CHANSEY) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_CLEFAIRY), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_CLEFAIRY) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_MURKROW), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_MURKROW) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_PORYGON2), TRUE);
    EXPECT_NE(CustomSpeciesRank_GetFlags(SPECIES_PORYGON2) & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION, 0);

    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_CATERPIE), TRUE);
    EXPECT_EQ(CustomSpeciesRank_GetFlags(SPECIES_CATERPIE) & CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE, 0);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_COSMOG), TRUE);
    EXPECT_EQ(CustomSpeciesRank_GetFlags(SPECIES_COSMOG) & CUSTOM_SPECIES_RANK_FLAG_FINAL_STAGE, 0);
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

    EXPECT_GE(arceusBase, 38u);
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
    EXPECT_EQ(res.offendingCostQuarter, arceusBase);
    EXPECT_EQ(res.totalCostQuarter, arceusBase);

    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_UNOWN), 1);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_UNOWN_B), CustomSpeciesRank_GetCostQuarter(SPECIES_UNOWN));
    EXPECT_EQ(CustomSpeciesRank_GetTier(SPECIES_UNOWN_B), CUSTOM_SPECIES_TIER_F);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_UNOWN_B), FALSE);

    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_MAGEARNA_ORIGINAL), CustomSpeciesRank_GetCostQuarter(SPECIES_MAGEARNA));
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_MAGEARNA_ORIGINAL), TRUE);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_TATSUGIRI_DROOPY), CustomSpeciesRank_GetCostQuarter(SPECIES_TATSUGIRI_CURLY));
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_TATSUGIRI_DROOPY), TRUE);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_TATSUGIRI_STRETCHY), TRUE);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_DUDUNSPARCE_THREE_SEGMENT), TRUE);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_VIVILLON_POLAR), FALSE);
    EXPECT_EQ(CustomSpeciesRank_IsScoutEligible(SPECIES_PIKACHU_HOENN), FALSE);

    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_TEAL_TERA), CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_TEAL));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_WELLSPRING_TERA), CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_WELLSPRING));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_HEARTHFLAME_TERA), CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_HEARTHFLAME));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_CORNERSTONE_TERA), CustomSpeciesRank_GetCostQuarter(SPECIES_OGERPON_CORNERSTONE));
    EXPECT_GE(CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_TERASTAL), CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_NORMAL));
    EXPECT_GT(CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_STELLAR), CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_NORMAL));
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_NORMAL), 24u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_TERAPAGOS_STELLAR), 36u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarter(SPECIES_ZANGOOSE), 16u);
}

TEST("CustomSpeciesRank CalcPartyCostQuarter skips empty/egg slots without mutating party")
{
    struct Pokemon party[4];
    struct Pokemon snapshot[4];
    bool8 isEgg = TRUE;
    u16 expected;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_GARCHOMP, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_PIKACHU, 50, 0, OTID_STRUCT_PLAYER_ID);
    SetMonData(&party[2], MON_DATA_IS_EGG, &isEgg);
    CreateMon(&party[3], SPECIES_FLUTTER_MANE, 50, 0, OTID_STRUCT_PLAYER_ID);

    memcpy(snapshot, party, sizeof(party));
    expected = (u16)(CustomSpeciesRank_GetCostQuarter(SPECIES_GARCHOMP)
                   + CustomSpeciesRank_GetCostQuarter(SPECIES_FLUTTER_MANE));

    EXPECT_EQ(CustomSpeciesRank_CalcPartyCostQuarter(NULL, 4), 0);
    EXPECT_EQ(CustomSpeciesRank_CalcPartyCostQuarter(party, 0), 0);
    EXPECT_EQ(CustomSpeciesRank_CalcPartyCostQuarter(party, ARRAY_COUNT(party)), expected);
    EXPECT_EQ(memcmp(party, snapshot, sizeof(party)), 0);
}

TEST("CustomSpeciesRank CustomBattleRules zero-initialized rules allow unlimited cost and report totalCostQuarter")
{
    struct Pokemon party[3];
    struct CustomBattleRules rules = { 0 };
    struct CustomBattleRuleResult res;
    u16 expected;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_ARCEUS, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_MIRAIDON, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_KORAIDON, 50, 0, OTID_STRUCT_PLAYER_ID);
    expected = (u16)(CustomSpeciesRank_GetCostQuarter(SPECIES_ARCEUS)
                   + CustomSpeciesRank_GetCostQuarter(SPECIES_MIRAIDON)
                   + CustomSpeciesRank_GetCostQuarter(SPECIES_KORAIDON));

    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, expected);
    EXPECT_EQ(res.offendingCostQuarter, 0);
}

TEST("CustomSpeciesRank CustomBattleRules enforces maxTotalCostQuarter at exact boundary and rejects excess")
{
    struct Pokemon party[4];
    u8 arceusCost = CustomSpeciesRank_GetCostQuarter(SPECIES_ARCEUS);
    u8 cherrimCost = CustomSpeciesRank_GetCostQuarter(SPECIES_CHERRIM);
    struct CustomBattleRules rules = {
        .maxTotalCostQuarter = (u16)(arceusCost + 2u),
    };
    struct CustomBattleRuleResult res;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_ARCEUS, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_CATERPIE, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_LEDYBA, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[3], SPECIES_CHERRIM, 50, 0, OTID_STRUCT_PLAYER_ID);

    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 3, &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, (u16)(arceusCost + 2u));
    EXPECT_EQ(res.offendingCostQuarter, 0);

    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 4, &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_COST_LIMIT_EXCEEDED);
    EXPECT_EQ(res.slotA, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.slotB, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.dupItem, ITEM_NONE);
    EXPECT_EQ(res.dupSpecies, SPECIES_NONE);
    EXPECT_EQ(res.totalCostQuarter, (u16)(arceusCost + 2u + cherrimCost));
    EXPECT_EQ(res.offendingCostQuarter, 0);
}

TEST("CustomSpeciesRank CustomBattleRules enforces maxSpeciesCostQuarter and reports offending slot")
{
    struct Pokemon party[3];
    u8 wishiwashiCost = CustomSpeciesRank_GetCostQuarter(SPECIES_WISHIWASHI_SOLO);
    u8 phioneCost = CustomSpeciesRank_GetCostQuarter(SPECIES_PHIONE);
    u8 cherrimCost = CustomSpeciesRank_GetCostQuarter(SPECIES_CHERRIM);
    u8 garchompCost = CustomSpeciesRank_GetCostQuarter(SPECIES_GARCHOMP);
    struct CustomBattleRules rules = {
        .maxSpeciesCostQuarter = 14,
    };
    struct CustomBattleRuleResult res;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_WISHIWASHI_SOLO, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_PHIONE, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_CHERRIM, 50, 0, OTID_STRUCT_PLAYER_ID);

    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, (u16)(wishiwashiCost + phioneCost + cherrimCost));
    EXPECT_EQ(res.offendingCostQuarter, 0);

    CreateMon(&party[1], SPECIES_GARCHOMP, 50, 0, OTID_STRUCT_PLAYER_ID);
    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED);
    EXPECT_EQ(res.slotA, 1);
    EXPECT_EQ(res.slotB, CUSTOM_RULE_SLOT_NONE);
    EXPECT_EQ(res.dupItem, ITEM_NONE);
    EXPECT_EQ(res.dupSpecies, SPECIES_GARCHOMP);
    EXPECT_EQ(res.offendingCostQuarter, garchompCost);
    EXPECT_EQ(res.totalCostQuarter, (u16)(wishiwashiCost + garchompCost + cherrimCost));

    rules.maxSpeciesCostQuarter = wishiwashiCost;
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 1, &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, wishiwashiCost);
    EXPECT_EQ(res.offendingCostQuarter, 0);

    rules.maxSpeciesCostQuarter = 14;
    rules.maxTotalCostQuarter = 20;
    memset(&res, 0xAA, sizeof(res));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), FALSE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED);
    EXPECT_EQ(res.slotA, 1);
    EXPECT_EQ(res.dupSpecies, SPECIES_GARCHOMP);
    EXPECT_EQ(res.offendingCostQuarter, garchompCost);
}

TEST("CustomSpeciesRank CustomBattleRules cost checks ignore empty and Egg slots when allowEggs is TRUE")
{
    struct Pokemon party[3];
    u8 arceusCost = CustomSpeciesRank_GetCostQuarter(SPECIES_ARCEUS);
    u8 wishiwashiCost = CustomSpeciesRank_GetCostQuarter(SPECIES_WISHIWASHI_SOLO);
    struct CustomBattleRules rules = {
        .allowEggs = TRUE,
        .maxTotalCostQuarter = (u16)(arceusCost + 2u),
    };
    struct CustomBattleRuleResult res;
    bool8 isEgg = TRUE;

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_ARCEUS, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_GARCHOMP, 50, 0, OTID_STRUCT_PLAYER_ID);
    SetMonData(&party[2], MON_DATA_IS_EGG, &isEgg);

    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, arceusCost);
    EXPECT_EQ(res.offendingCostQuarter, 0);

    rules.maxSpeciesCostQuarter = 14;
    rules.maxTotalCostQuarter = 0;
    CreateMon(&party[0], SPECIES_WISHIWASHI_SOLO, 50, 0, OTID_STRUCT_PLAYER_ID);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, ARRAY_COUNT(party), &rules, &res), TRUE);
    EXPECT_EQ(res.violation, CUSTOM_RULE_OK);
    EXPECT_EQ(res.totalCostQuarter, wishiwashiCost);
    EXPECT_EQ(res.offendingCostQuarter, 0);
}

TEST("CustomSpeciesRank CustomBattleRules cost checks handle NULL outResult on pass and fail")
{
    struct Pokemon party[4];
    u8 arceusCost = CustomSpeciesRank_GetCostQuarter(SPECIES_ARCEUS);
    struct CustomBattleRules totalRules = {
        .maxTotalCostQuarter = (u16)(arceusCost + 2u),
    };
    struct CustomBattleRules speciesRules = {
        .maxSpeciesCostQuarter = 14,
    };

    memset(party, 0, sizeof(party));
    CreateMon(&party[0], SPECIES_ARCEUS, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[1], SPECIES_CATERPIE, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[2], SPECIES_LEDYBA, 50, 0, OTID_STRUCT_PLAYER_ID);
    CreateMon(&party[3], SPECIES_CHERRIM, 50, 0, OTID_STRUCT_PLAYER_ID);

    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 3, &totalRules, NULL), TRUE);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 4, &totalRules, NULL), FALSE);

    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 3, &speciesRules, NULL), FALSE);
    CreateMon(&party[0], SPECIES_WISHIWASHI_SOLO, 50, 0, OTID_STRUCT_PLAYER_ID);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 3, &speciesRules, NULL), TRUE);
}

TEST("CustomSpeciesRank Colosseum and TeamPreview early-return rule results zero-initialize cost fields")
{
    struct CustomBattleRuleResult res;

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

TEST("CustomSpeciesRank calibrated base ranks keep unproven synergies and pre-evolutions in check")
{
    // Final-stage calibration: Weather Rush + After You, bare Intimidate, mismatched Moxie/Competitive/Hustle,
    // and Shiinotic Spore/Strength Sap support anchor.
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_STOUTLAND, TRUE, FALSE, 0), 12u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MABOSSTIFF, TRUE, FALSE, 0), 12u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_BOLTUND, TRUE, FALSE, 0), 10u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PYROAR, FALSE, FALSE, 0), 12u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TOGEKISS, TRUE, FALSE, 0), 15u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TOGEKISS, TRUE, FALSE, CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX), 19u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SHIINOTIC, FALSE, FALSE, 0), 8u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_SHIINOTIC, TRUE, FALSE, 0), 10u);

    // Pre-evolution calibration: Clamperl stays below its evolutions; unplayed mid-stages stay <= 9 in Doubles;
    // curated proven VGC pre-evolutions retain their anchors.
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_CLAMPERL, FALSE, FALSE, 0), 9u);
    EXPECT_EQ(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_CLAMPERL, TRUE, FALSE, 0), 8u);
    EXPECT_LT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_CLAMPERL, TRUE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GOREBYSS, TRUE, FALSE, 0));
    EXPECT_LT(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_CLAMPERL, TRUE, FALSE, 0),
              CustomSpeciesRank_GetCostQuarterForContext(SPECIES_HUNTAIL, TRUE, FALSE, 0));
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TOGETIC, TRUE, FALSE, 0), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MORGREM, TRUE, FALSE, 0), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_LAIRON, TRUE, FALSE, 0), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_METANG, TRUE, FALSE, 0), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_RABOOT, TRUE, FALSE, 0), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_THWACKEY, TRUE, FALSE, 0), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TORRACAT, TRUE, FALSE, 0), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_KADABRA, TRUE, FALSE, 0), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_GOTHORITA, TRUE, FALSE, 0), 9u);
    EXPECT_LE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_TINKATUFF, TRUE, FALSE, 0), 9u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_PORYGON2, TRUE, FALSE, 0), 20u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_CLEFAIRY, TRUE, FALSE, 0), 18u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_DUSCLOPS, TRUE, FALSE, 0), 18u);
    EXPECT_GE(CustomSpeciesRank_GetCostQuarterForContext(SPECIES_MURKROW, TRUE, FALSE, 0), 17u);
}
