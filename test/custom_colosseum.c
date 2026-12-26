#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "battle_gimmick.h"
#include "battle_util.h"
#include "data.h"
#include "event_data.h"
#include "item.h"
#include "money.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "string_util.h"
#include "constants/battle.h"
#include "constants/battle_ai.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "constants/trainers.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/owned_items.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "test/test.h"

static void ResetColosseumTestEnv(void)
{
    CustomColosseum_AbortRun();
    CustomSave_InitDefaults();
    ZeroPlayerPartyMons();
    ClearBag();
    memset(gPokemonStoragePtr, 0, sizeof(*gPokemonStoragePtr));
}

static void MakeTestMon(struct Pokemon *mon, enum Species species, enum Item item, u8 level)
{
    CreateMonWithIVs(mon, species, level, 0x12345678u, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    SetMonMoveSlot(mon, MOVE_PROTECT, 0);
    CalculateMonStats(mon);
}

static void VerifyRosterEvBounds(const struct Pokemon *party, u8 count, bool32 championsMode)
{
    u32 i;
    u32 maxPerStat = championsMode ? CUSTOM_STATE_EDITOR_MAX_STAT_POINTS : MAX_PER_STAT_EVS;
    u32 maxTotal = championsMode ? CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS : MAX_TOTAL_EVS;

    for (i = 0; i < count; i++)
    {
        struct Pokemon copy = party[i];
        u32 hp = GetMonData(&copy, MON_DATA_HP_EV);
        u32 atk = GetMonData(&copy, MON_DATA_ATK_EV);
        u32 def = GetMonData(&copy, MON_DATA_DEF_EV);
        u32 spa = GetMonData(&copy, MON_DATA_SPATK_EV);
        u32 spd = GetMonData(&copy, MON_DATA_SPDEF_EV);
        u32 spe = GetMonData(&copy, MON_DATA_SPEED_EV);
        u32 sum = hp + atk + def + spa + spd + spe;

        EXPECT_EQ(GetMonData(&copy, MON_DATA_LEVEL), 50);
        EXPECT_NE(GetMonData(&copy, MON_DATA_MOVE1), MOVE_NONE);
        EXPECT_LE(hp, maxPerStat);
        EXPECT_LE(atk, maxPerStat);
        EXPECT_LE(def, maxPerStat);
        EXPECT_LE(spa, maxPerStat);
        EXPECT_LE(spd, maxPerStat);
        EXPECT_LE(spe, maxPerStat);
        EXPECT_LE(sum, maxTotal);
    }
}

TEST("CustomBattleRules enforces Restricted Legendary and Mythical policies cleanly")
{
    struct Pokemon party[6];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult result;

    EXPECT_EQ(CustomBattleRules_IsRestrictedSpecies(SPECIES_KORAIDON), TRUE);
    EXPECT_EQ(CustomBattleRules_IsRestrictedSpecies(SPECIES_MIRAIDON), TRUE);
    EXPECT_EQ(CustomBattleRules_IsRestrictedSpecies(SPECIES_CALYREX_SHADOW), TRUE);
    EXPECT_EQ(CustomBattleRules_IsRestrictedSpecies(SPECIES_INCINEROAR), FALSE);
    EXPECT_EQ(CustomBattleRules_IsMythicalSpecies(SPECIES_ARCEUS_FAIRY), TRUE);
    EXPECT_EQ(CustomBattleRules_IsMythicalSpecies(SPECIES_MAGEARNA), TRUE);
    EXPECT_EQ(CustomBattleRules_IsMythicalSpecies(SPECIES_KORAIDON), FALSE);

    MakeTestMon(&party[0], SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 50);
    MakeTestMon(&party[1], SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 50);
    MakeTestMon(&party[2], SPECIES_FLUTTER_MANE, ITEM_FOCUS_SASH, 50);
    MakeTestMon(&party[3], SPECIES_KORAIDON, ITEM_CLEAR_AMULET, 50);
    MakeTestMon(&party[4], SPECIES_MIRAIDON, ITEM_CHOICE_SPECS, 50);
    MakeTestMon(&party[5], SPECIES_KYOGRE, ITEM_MYSTIC_WATER, 50);

    EXPECT_EQ(CustomBattleRules_CountRestricted(party, 6), 3);
    EXPECT_EQ(CustomBattleRules_CountMythical(party, 6), 0);

    /* Zero-initialized rules preserve unlimited policy for existing callers */
    memset(&rules, 0, sizeof(rules));
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), TRUE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_OK);

    /* Standard policy rejects the first restricted slot (index 3) */
    rules.restrictedPolicy = CUSTOM_RESTRICTED_NONE;
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), FALSE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_ERR_RESTRICTED_LIMIT);
    EXPECT_EQ(result.slotA, 3);
    EXPECT_EQ(result.dupSpecies, SPECIES_KORAIDON);

    /* GS policy (max 2) rejects 3rd restricted (index 5) and passes with 2 */
    rules.restrictedPolicy = CUSTOM_RESTRICTED_MAX_2;
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), FALSE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_ERR_RESTRICTED_LIMIT);
    EXPECT_EQ(result.slotA, 5);
    EXPECT_EQ(result.dupSpecies, SPECIES_KYOGRE);

    MakeTestMon(&party[5], SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 50);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), TRUE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_OK);

    /* Mythical rejected under Standard, GS, and NO_MYTHICAL, allowed under UNLIMITED */
    MakeTestMon(&party[5], SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE, 50);
    EXPECT_EQ(CustomBattleRules_CountMythical(party, 6), 1);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), FALSE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_ERR_MYTHICAL_DISALLOWED);
    EXPECT_EQ(result.slotA, 5);
    EXPECT_EQ(result.dupSpecies, SPECIES_ARCEUS_FAIRY);

    rules.restrictedPolicy = CUSTOM_RESTRICTED_NO_MYTHICAL;
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), FALSE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_ERR_MYTHICAL_DISALLOWED);

    rules.restrictedPolicy = CUSTOM_RESTRICTED_UNLIMITED;
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), TRUE);
}

TEST("CustomColosseum validates all 8 Rental Teams and all 40 Opponent/Leader Teams in Champions & Vanilla modes")
{
    u32 modePass;
    u32 i;
    u32 tier;
    u32 idx;
    struct Pokemon team[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult result;

    ResetColosseumTestEnv();

    for (modePass = 0; modePass < 2; modePass++)
    {
        bool32 championsMode = (modePass == 0);
        CustomStateEditor_SetEvMode(championsMode ? CUSTOM_EV_MODE_CHAMPIONS : CUSTOM_EV_MODE_VANILLA);

        /* Verify all 8 curated Rental Teams */
        for (i = 0; i < CUSTOM_COLOSSEUM_RENTAL_COUNT; i++)
        {
            const struct CustomColosseumRentalDef *rental = CustomColosseum_GetRentalDef((u8)i);
            enum CustomColosseumId matchingCup = CUSTOM_COLOSSEUM_GATE;

            EXPECT(rental != NULL);
            if (rental->restrictedPolicy == CUSTOM_RESTRICTED_MAX_2)
                matchingCup = CUSTOM_COLOSSEUM_CASTLE;
            else if (rental->restrictedPolicy == CUSTOM_RESTRICTED_UNLIMITED)
                matchingCup = CUSTOM_COLOSSEUM_STARVIEW;

            EXPECT_EQ(CustomColosseum_BuildBattleRules(matchingCup, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, &rules), TRUE);
            EXPECT_EQ(CustomColosseum_BuildRentalTeam((u8)i, CustomColosseum_GetCupDef(matchingCup)->allowedGimmickMask, team), PARTY_SIZE);
            EXPECT_EQ(CustomBattleRules_ValidateParty(team, PARTY_SIZE, &rules, &result), TRUE);
            EXPECT_EQ(result.violation, CUSTOM_RULE_OK);
            VerifyRosterEvBounds(team, PARTY_SIZE, championsMode);
        }

        /* Verify Trick Room Rental 2 Cresselia / Ursaluna / Torkoal get exact 0 Speed IV */
        CustomColosseum_BuildRentalTeam(2, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY, team);
        EXPECT_EQ(GetMonData(&team[0], MON_DATA_SPEED_IV), 0);
        EXPECT_EQ(GetMonData(&team[1], MON_DATA_SPEED_IV), 0);
        EXPECT_EQ(GetMonData(&team[2], MON_DATA_SPEED_IV), 0);
        EXPECT_EQ(GetMonData(&team[4], MON_DATA_SPEED_IV), MAX_PER_STAT_IVS);

        /* Verify all 30 regular opponents across Standard, GS, and Unrestricted tiers */
        for (tier = 0; tier < 3; tier++)
        {
            enum CustomColosseumId cupId = (tier == 0) ? CUSTOM_COLOSSEUM_GATE
                : (tier == 1) ? CUSTOM_COLOSSEUM_CASTLE : CUSTOM_COLOSSEUM_STARVIEW;
            const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef(cupId);

            CustomColosseum_BuildBattleRules(cupId, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, &rules);
            for (idx = 0; idx < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; idx++)
            {
                const struct CustomColosseumOpponentDef *opp = CustomColosseum_GetRegularOpponentDef((u8)tier, (u8)idx);
                u32 m;

                EXPECT(opp != NULL);
                EXPECT_EQ(opp->isLeader, FALSE);
                for (m = 0; m < PARTY_SIZE; m++)
                    CustomColosseum_BuildMonFromSpec(&team[m], &opp->members[m], cup->allowedGimmickMask);

                EXPECT_EQ(CustomBattleRules_ValidateParty(team, PARTY_SIZE, &rules, &result), TRUE);
                EXPECT_EQ(result.violation, CUSTOM_RULE_OK);
                VerifyRosterEvBounds(team, PARTY_SIZE, championsMode);
            }
        }

        /* Verify all 5 Standard Leaders and all 5 Master Leaders (10 leader rosters) */
        for (i = 0; i < CUSTOM_COLOSSEUM_COUNT; i++)
        {
            const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef((enum CustomColosseumId)i);
            u32 r;

            EXPECT(cup != NULL);
            CustomColosseum_BuildBattleRules((enum CustomColosseumId)i, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, &rules);
            for (r = 0; r < CUSTOM_COLOSSEUM_RANK_COUNT; r++)
            {
                const struct CustomColosseumOpponentDef *leader = CustomColosseum_GetLeaderOpponentDefForRank(
                    (enum CustomColosseumId)i,
                    (enum CustomColosseumRank)r);
                u32 m;

                EXPECT(leader != NULL);
                EXPECT_EQ(leader->isLeader, TRUE);
                for (m = 0; m < PARTY_SIZE; m++)
                    CustomColosseum_BuildMonFromSpec(&team[m], &leader->members[m], cup->allowedGimmickMask);

                EXPECT_EQ(CustomBattleRules_ValidateParty(team, PARTY_SIZE, &rules, &result), TRUE);
                EXPECT_EQ(result.violation, CUSTOM_RULE_OK);
                VerifyRosterEvBounds(team, PARTY_SIZE, championsMode);
            }
        }
    }

    ResetColosseumTestEnv();
}

TEST("CustomColosseum runs a full 7-battle cup, prevents duplicate opponents, awards BP, and unlocks Master & Castle")
{
    const struct CustomColosseumRunState *run;
    const struct CustomColosseumCupRecord *rec;
    const struct CustomColosseumOpponentDef *seen[CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP];
    struct Pokemon oppRoster[PARTY_SIZE];
    struct Pokemon oppSlice[PARTY_SIZE];
    u8 oppCount = 0;
    u32 round;
    u32 prev;

    ResetColosseumTestEnv();

    /* Initial unlock state: Gate/Sunset/Factory open, Castle/Starview & Master locked */
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_GATE), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_SUNSET), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_FACTORY), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE), FALSE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), FALSE);
    EXPECT_EQ(CustomColosseum_IsRankUnlocked(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_STANDARD), TRUE);
    EXPECT_EQ(CustomColosseum_IsRankUnlocked(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_MASTER), FALSE);

    /* Reject locked Castle cup & locked Master rank before progression */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_CASTLE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 4, NULL), CUSTOM_COLOSSEUM_ERR_LOCKED_CUP);
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, NULL), CUSTOM_COLOSSEUM_ERR_LOCKED_RANK);

    /* Start Gate Colosseum Doubles Standard with Rental 0 */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, NULL), CUSTOM_COLOSSEUM_OK);

    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->runActive, TRUE);
    EXPECT_EQ(run->battleIndex, 0);
    EXPECT_EQ(run->playerRosterCount, PARTY_SIZE);

    /* Battles 1..6: 6 distinct regular trainers sampled from 10-trainer pool, 4-mon Doubles slice, +2 BP each */
    for (round = 0; round < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; round++)
    {
        const struct CustomColosseumOpponentDef *opp = CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);

        EXPECT(opp != NULL);
        EXPECT_EQ(opp->isLeader, FALSE);
        EXPECT_EQ(oppCount, PARTY_SIZE);
        for (prev = 0; prev < round; prev++)
            EXPECT(seen[prev] != opp);
        seen[round] = opp;

        EXPECT_EQ(CustomColosseum_BuildOpponentBattleSlice(oppSlice, PARTY_SIZE), CUSTOM_COLOSSEUM_DOUBLES_PICK_COUNT);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        EXPECT_EQ(run->runActive, TRUE);
        EXPECT_EQ(run->battleIndex, round + 1);
        EXPECT_EQ(run->lastBattleBpAwarded, 2);
    }

    /* Battle 7: Gate Leader Val, clears cup for +2 + 20 = 22 BP (total 34 BP) */
    {
        const struct CustomColosseumOpponentDef *leader = CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
        EXPECT(leader != NULL);
        EXPECT_EQ(leader->isLeader, TRUE);
        EXPECT_EQ(leader, CustomColosseum_GetLeaderOpponentDef(CUSTOM_COLOSSEUM_GATE));
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }

    EXPECT_EQ(run->runActive, FALSE);
    EXPECT_EQ(run->runCleared, TRUE);
    EXPECT_EQ(run->battlesWonInRun, 7);
    EXPECT_EQ(run->lastBattleBpAwarded, 22);
    EXPECT_EQ(run->bpEarnedInRun, 34);
    EXPECT_EQ(CustomColosseum_GetBp(), 34);
    EXPECT_EQ(CustomColosseum_GetLifetimeBp(), 34);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalWins, 7);
    EXPECT_EQ(CustomColosseum_GetSaveData()->currentStreak, 7);

    /* Verify independent Singles vs Doubles record fields and unlocked progression */
    rec = CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_GATE);
    EXPECT_EQ(rec->doublesClearRank, 1);
    EXPECT_EQ(rec->doublesClears, 1);
    EXPECT_EQ(rec->doublesBestWins, 7);
    EXPECT_EQ(rec->singlesClearRank, 0);
    EXPECT_EQ(rec->singlesClears, 0);
    EXPECT_EQ(CustomColosseum_IsRankUnlocked(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_MASTER), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), FALSE);

    /* Clearing Castle unlocks Starview */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_CASTLE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 4, NULL), CUSTOM_COLOSSEUM_OK);
    for (round = 0; round < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; round++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_BuildOpponentBattleSlice(oppSlice, PARTY_SIZE), CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), TRUE);
    EXPECT_EQ(CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_CASTLE)->singlesClearRank, 1);
    EXPECT_EQ(CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_CASTLE)->doublesClearRank, 0);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum handles mid-run losses, Factory rental-only, BP shop unlocks, and Sandbox mode")
{
    struct CustomBattleRuleResult ruleResult;
    u32 i;

    ResetColosseumTestEnv();

    /* Build a valid 6-mon hand party (Lv75) to test Party entry and non-mutation */
    {
        const struct CustomColosseumRentalDef *r0 = CustomColosseum_GetRentalDef(0);
        for (i = 0; i < PARTY_SIZE; i++)
            MakeTestMon(&gParties[B_TRAINER_PLAYER][i], r0->members[i].species, r0->members[i].heldItem, 75);
        CalculatePlayerPartyCount();
    }

    /* Factory Colosseum rejects non-rental entries */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, &ruleResult),
        CUSTOM_COLOSSEUM_ERR_RENTAL_REQUIRED);

    /* Gate Colosseum accepts Party entry, normalizes run copy to Lv50, keeps hand Lv75 */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, &ruleResult),
        CUSTOM_COLOSSEUM_OK);
    {
        struct Pokemon runMon0 = CustomColosseum_GetRunState()->playerRoster[0];
        EXPECT_EQ(GetMonData(&runMon0, MON_DATA_LEVEL), 50);
    }
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_LEVEL), 75);

    /* Win 2 rounds (+4 BP), then forfeit on Round 3 -> keeps 4 BP, resets streak, no clear */
    for (i = 0; i < 2; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_FORFEITED), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetRunState()->runActive, FALSE);
    EXPECT_EQ(CustomColosseum_GetRunState()->runFailed, TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 4);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalWins, 2);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalLosses, 1);
    EXPECT_EQ(CustomColosseum_GetSaveData()->currentStreak, 0);
    EXPECT_EQ(CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_GATE)->singlesClearRank, 0);
    EXPECT_EQ(CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_GATE)->singlesBestWins, 2);

    /* Locked Rental 3 fails without BP purchase or Sandbox */
    EXPECT_EQ(CustomColosseum_IsRentalUnlocked(3), FALSE);
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 3, NULL),
        CUSTOM_COLOSSEUM_ERR_LOCKED_RENTAL);

    /* BP Shop: insufficient BP rejected, valid purchase deducts BP & grants item pack / rental */
    EXPECT_EQ(CustomColosseum_PurchaseShopItem(0), CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP);
    CustomColosseum_AddBp(100);
    EXPECT_EQ(CustomColosseum_GetBp(), 104);

    EXPECT_EQ(CustomColosseum_PurchaseShopItem(0), CUSTOM_COLOSSEUM_OK); /* Choice & Offense Pack (15 BP) */
    EXPECT_EQ(CustomColosseum_GetBp(), 89);
    EXPECT_EQ(CustomColosseum_IsShopItemPurchased(0), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_CHOICE_BAND), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_CHOICE_SCARF), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_FOCUS_SASH), TRUE);
    EXPECT_EQ(CustomColosseum_PurchaseShopItem(0), CUSTOM_COLOSSEUM_ERR_ALREADY_UNLOCKED);

    EXPECT_EQ(CustomColosseum_PurchaseShopItem(5), CUSTOM_COLOSSEUM_OK); /* Rental 3 (20 BP) */
    EXPECT_EQ(CustomColosseum_IsRentalUnlocked(3), TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 69);

    /* ITEM_PACK_FREE (bit 19) zeroes Item Pack BP cost without affecting Rentals/Passes */
    EXPECT_EQ(CustomColosseum_GetShopEffectiveCostBp(1), 15);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK, TRUE);
    EXPECT_EQ(CustomColosseum_GetShopEffectiveCostBp(1), 0);
    EXPECT_GT(CustomColosseum_GetShopEffectiveCostBp(6), 0); /* Rental still costs BP */
    EXPECT_EQ(CustomColosseum_PurchaseShopItem(1), CUSTOM_COLOSSEUM_OK); /* Defense Pack -> 0 BP */
    EXPECT_EQ(CustomColosseum_GetBp(), 69);
    EXPECT_EQ(CustomColosseum_IsShopItemPurchased(1), TRUE);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK, FALSE);

    /* Sandbox ON unlocks Castle, Starview, Master Rank, and Rental 5 without spending BP */
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), FALSE);
    EXPECT_EQ(CustomColosseum_IsRentalUnlocked(5), FALSE);
    CustomColosseum_SetSandboxUnlocked(TRUE);
    EXPECT_EQ(CustomColosseum_IsSandboxUnlocked(), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), TRUE);
    EXPECT_EQ(CustomColosseum_IsRankUnlocked(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_RANK_MASTER), TRUE);
    EXPECT_EQ(CustomColosseum_IsRentalUnlocked(5), TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 69);

    /* Disabling Sandbox restores earned unlock state cleanly */
    CustomColosseum_SetSandboxUnlocked(FALSE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), FALSE);
    EXPECT_EQ(CustomColosseum_IsRentalUnlocked(5), FALSE);
    EXPECT_EQ(CustomColosseum_IsRentalUnlocked(3), TRUE);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum battle hooks control Trainer metadata, tiered AI flags, and per-cup gimmick gating")
{
    u64 stdSinglesAi;
    u64 masterDoublesLeaderAi;
    const struct Trainer *tr;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);

    /* Outside battle context, all hooks stay completely inactive (vanilla passthrough) */
    EXPECT_EQ(CustomColosseum_IsBattleActive(), FALSE);
    EXPECT(CustomColosseum_GetActiveTrainerStruct() == NULL);
    EXPECT_EQ(CustomColosseum_GetActiveAiFlags(), 0);
    EXPECT_EQ(CustomColosseum_IsGimmickAllowed(GIMMICK_MEGA), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), FALSE); /* Empty bag -> FALSE outside Colosseum */

    /* Verify tiered AI flag escalation */
    stdSinglesAi = CustomColosseum_ComputeAiFlags(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, FALSE);
    masterDoublesLeaderAi = CustomColosseum_ComputeAiFlags(CUSTOM_COLOSSEUM_FORMAT_DOUBLES, CUSTOM_COLOSSEUM_RANK_MASTER, TRUE);
    EXPECT((stdSinglesAi & AI_FLAG_SMART_SWITCHING) != 0);
    EXPECT((stdSinglesAi & AI_FLAG_SMART_TERA) != 0);
    EXPECT((stdSinglesAi & AI_FLAG_KNOW_OPPONENT_PARTY) != 0);
    EXPECT((stdSinglesAi & AI_FLAG_OMNISCIENT) == 0);
    EXPECT((stdSinglesAi & AI_FLAG_DOUBLE_BATTLE) == 0);
    EXPECT((masterDoublesLeaderAi & AI_FLAG_DOUBLE_BATTLE) != 0);
    EXPECT((masterDoublesLeaderAi & AI_FLAG_DEEP_PARTNER_THINKING) == 0);
    EXPECT((masterDoublesLeaderAi & AI_FLAG_POWERFUL_STATUS) != 0);
    EXPECT((masterDoublesLeaderAi & AI_FLAG_PP_STALL_PREVENTION) != 0);
    EXPECT((masterDoublesLeaderAi & AI_FLAG_PREDICTION) != 0);

    /* Sunset Colosseum (No Gimmicks): blocks all gimmicks for player and AI */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    EXPECT_EQ(CustomColosseum_IsBattleActive(), TRUE);
    EXPECT_EQ(CustomColosseum_IsGimmickAllowed(GIMMICK_TERA), FALSE);
    EXPECT_EQ(CustomColosseum_IsGimmickAllowed(GIMMICK_MEGA), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_MEGA), FALSE);
    CustomColosseum_EndBattleContext();

    /* Gate Colosseum (Tera only): lends Tera Orb even with empty bag, blocks Mega/Dmax/Z */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_MEGA), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_DYNAMAX), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_Z_MOVE), FALSE);

    /* Verify GetTrainerStructFromId() & GetAiFlags() hook activation */
    {
        u16 savedOpponentA = TRAINER_BATTLE_PARAM.opponentA;
        u32 savedBattleTypeFlags = gBattleTypeFlags;

        tr = GetTrainerStructFromId(TRAINER_STEVEN);
        EXPECT_EQ(tr, CustomColosseum_GetActiveTrainerStruct());
        EXPECT_EQ((u32)tr->battleType, TRAINER_BATTLE_TYPE_DOUBLES);
        EXPECT_EQ(tr->items[0], ITEM_NONE);
        TRAINER_BATTLE_PARAM.opponentA = TRAINER_STEVEN;
        gBattleTypeFlags = BATTLE_TYPE_TRAINER | BATTLE_TYPE_DOUBLE;
        EXPECT_EQ(GetAiFlags(TRAINER_STEVEN, B_BATTLER_1), CustomColosseum_GetActiveAiFlags());
        TRAINER_BATTLE_PARAM.opponentA = savedOpponentA;
        gBattleTypeFlags = savedBattleTypeFlags;
    }
    /* Early-game 0-badge Lv50 Rental/Battle Team Pokemon must always obey inside Colosseum */
    FlagClear(FLAG_BADGE01_GET);
    FlagClear(FLAG_BADGE08_GET);
    gBattlerAttacker = B_BATTLER_0;
    gBattleMons[B_BATTLER_0].level = 50;
    gBattleMons[B_BATTLER_0].metLevel = 50;
    gBattleMons[B_BATTLER_0].otId = 0xDEADBEEFu;
    EXPECT_EQ(GetAttackerObedienceForAction(), OBEYS);
    CustomColosseum_EndBattleContext();
    EXPECT(GetTrainerStructFromId(TRAINER_STEVEN) != CustomColosseum_GetActiveTrainerStruct());

    /* Starview Colosseum (All Gimmicks): lends all 5 gimmicks even with empty bag */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 5, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_MEGA), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_ULTRA_BURST), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_Z_MOVE), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_DYNAMAX), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), TRUE);
    CustomColosseum_EndBattleContext();

    ResetColosseumTestEnv();
}

TEST("CustomColosseum scales round/archetype AI, serves Master Leaders, and selects matchup-aware slices")
{
    u64 earlyStd;
    u64 midStd;
    u64 lateBulky;
    u64 trickRoomEarly;
    u64 singlesLeader;
    u64 masterLeaderDbl;
    u8 indices[PARTY_SIZE];
    u32 i;
    bool32 sawExpandedPool = FALSE;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);

    /* 1. Round-by-round & archetype AI flag scaling */
    earlyStd = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, CUSTOM_COLOSSEUM_AI_BALANCED);
    midStd = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, 2, CUSTOM_COLOSSEUM_AI_BALANCED);
    lateBulky = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, 4, CUSTOM_COLOSSEUM_AI_BULKY_CYCLE);
    trickRoomEarly = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_DOUBLES, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, CUSTOM_COLOSSEUM_AI_TRICK_ROOM);
    singlesLeader = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX, CUSTOM_COLOSSEUM_AI_BALANCED);
    masterLeaderDbl = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_DOUBLES, CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX, CUSTOM_COLOSSEUM_AI_SETUP_SWEEP);

    EXPECT((earlyStd & AI_FLAG_SMART_MON_CHOICES) != 0);
    EXPECT((earlyStd & AI_FLAG_SMART_SWITCHING) == 0);
    EXPECT((earlyStd & AI_FLAG_PP_STALL_PREVENTION) == 0);
    EXPECT((earlyStd & AI_FLAG_OMNISCIENT) == 0);

    EXPECT((midStd & AI_FLAG_SMART_SWITCHING) != 0);
    EXPECT((midStd & AI_FLAG_ASSUMPTIONS) != 0);
    EXPECT((lateBulky & AI_FLAG_PP_STALL_PREVENTION) != 0);
    EXPECT((lateBulky & AI_FLAG_CONSERVATIVE) != 0);
    EXPECT((trickRoomEarly & AI_FLAG_POWERFUL_STATUS) != 0);
    EXPECT((singlesLeader & AI_FLAG_ACE_POKEMON) != 0);
    EXPECT((masterLeaderDbl & AI_FLAG_DOUBLE_BATTLE) != 0);
    EXPECT((masterLeaderDbl & AI_FLAG_DEEP_PARTNER_THINKING) == 0);
    EXPECT((masterLeaderDbl & AI_FLAG_POWERFUL_STATUS) != 0);
    EXPECT((masterLeaderDbl & AI_FLAG_PREDICTION) != 0);

    /* 2. Master Rank Battle 7 loads distinct upgraded Master Leader rosters */
    for (i = 0; i < CUSTOM_COLOSSEUM_COUNT; i++)
    {
        const struct CustomColosseumOpponentDef *stdL = CustomColosseum_GetLeaderOpponentDefForRank((enum CustomColosseumId)i, CUSTOM_COLOSSEUM_RANK_STANDARD);
        const struct CustomColosseumOpponentDef *mstL = CustomColosseum_GetLeaderOpponentDefForRank((enum CustomColosseumId)i, CUSTOM_COLOSSEUM_RANK_MASTER);
        EXPECT(stdL != NULL);
        EXPECT(mstL != NULL);
        EXPECT(stdL != mstL);
    }

    /* 3. Expanded 10-trainer pool draws indices >= 6 cleanly across runs */
    for (i = 0; i < 6; i++)
    {
        u32 r;
        const struct CustomColosseumRunState *run;
        EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 6, NULL), CUSTOM_COLOSSEUM_OK);
        run = CustomColosseum_GetRunState();
        for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
        {
            EXPECT_LT(run->opponentOrder[r], CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER);
            if (run->opponentOrder[r] >= 6u)
                sawExpandedPool = TRUE;
        }
        CustomColosseum_AbortRun();
    }
    EXPECT_EQ(sawExpandedPool, TRUE);

    /* 4. Factory Master Leader (DozoGiri): Doubles keeps [0, 1] lead pair & adapts backline; Singles skips Tatsugiri [1] */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 6, NULL), CUSTOM_COLOSSEUM_OK);
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    {
        const struct CustomColosseumOpponentDef *opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        u8 count;
        EXPECT_EQ(opp, CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_RANK_MASTER));
        count = CustomColosseum_SelectOpponentIndices(indices, PARTY_SIZE);
        EXPECT_EQ(count, CUSTOM_COLOSSEUM_DOUBLES_PICK_COUNT);
        EXPECT_EQ(indices[0], 0); /* Dondozo */
        EXPECT_EQ(indices[1], 1); /* Tatsugiri */
        EXPECT_NE(indices[2], indices[3]);
        EXPECT_GE(indices[2], 2);
        EXPECT_GE(indices[3], 2);
        /* Against Snow & Psychic Rental 6 (Alolan Ninetales, Indeedee-F, Armarouge), Kingambit [5] must be brought! */
        EXPECT(indices[2] == 5 || indices[3] == 5);
    }
    CustomColosseum_AbortRun();

    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 6, NULL), CUSTOM_COLOSSEUM_OK);
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    {
        u8 count;
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        count = CustomColosseum_SelectOpponentIndices(indices, PARTY_SIZE);
        EXPECT_EQ(count, CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT);
        /* Singles must NEVER bring Tatsugiri [1] whose Commander is dead in 1v1 */
        for (i = 0; i < count; i++)
        {
            EXPECT_LT(indices[i], PARTY_SIZE);
            EXPECT_NE(indices[i], 1);
        }
        EXPECT_NE(indices[0], indices[1]);
        EXPECT_NE(indices[1], indices[2]);
        EXPECT_NE(indices[0], indices[2]);
    }

    /* 5. Verify expanded BP shop packs grant new Mega Stones & Light Clay */
    CustomColosseum_AddBp(100);
    EXPECT_EQ(CustomColosseum_PurchaseShopItem(1), CUSTOM_COLOSSEUM_OK); /* Defense Pack */
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LIGHT_CLAY), TRUE);
    EXPECT_EQ(CustomColosseum_PurchaseShopItem(4), CUSTOM_COLOSSEUM_OK); /* Gimmick Pack */
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_GENGARITE), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_HEARTHFLAME_MASK), TRUE);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum Berry Pack unlocks all 47 battle-effect berries and backfills prior saves")
{
    u32 item;
    u32 battleBerryCount = 0;
    struct Pokemon party[2];

    ResetColosseumTestEnv();
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);

    /* Simulate a legacy save that bought the old 5-berry pack before expansion. */
    gSaveBlock3Ptr->custom.colosseum.unlockFlags = CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRIES;
    gSaveBlock3Ptr->custom.colosseum.battlePoints = 7;
    CustomOwnedItems_GrantItem(ITEM_SITRUS_BERRY);
    CustomOwnedItems_GrantItem(ITEM_LUM_BERRY);
    CustomOwnedItems_GrantItem(ITEM_YACHE_BERRY);
    CustomOwnedItems_GrantItem(ITEM_SHUCA_BERRY);
    CustomOwnedItems_GrantItem(ITEM_AGUAV_BERRY);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_FIGY_BERRY), FALSE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_SALAC_BERRY), FALSE);

    /* Sync must backfill all battle-effect berries without changing BP or unlockFlags. */
    CustomColosseum_SyncUnlockedItemPacks();
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.battlePoints, 7);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.unlockFlags, CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRIES);

    for (item = ITEM_NONE + 1; item < ITEMS_COUNT; item++)
    {
        if (GetItemPocket((enum Item)item) != POCKET_BERRIES)
            continue;

        if (GetItemHoldEffect((enum Item)item) != HOLD_EFFECT_NONE)
        {
            battleBerryCount++;
            EXPECT_EQ(CustomOwnedItems_HasItem((enum Item)item), TRUE);
        }
        else
        {
            EXPECT_EQ(CustomOwnedItems_HasItem((enum Item)item), FALSE);
        }
    }
    EXPECT_EQ(battleBerryCount, 47);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_ENIGMA_BERRY_E_READER), FALSE);

    /* Equip the same newly backfilled berry onto two Pokemon in infinite mode. */
    MakeTestMon(&party[0], SPECIES_INCINEROAR, ITEM_NONE, 50);
    MakeTestMon(&party[1], SPECIES_RILLABOOM, ITEM_NONE, 50);
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&party[0], ITEM_FIGY_BERRY), TRUE);
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&party[1], ITEM_FIGY_BERRY), TRUE);
    EXPECT_EQ(GetMonData(&party[0], MON_DATA_HELD_ITEM), ITEM_FIGY_BERRY);
    EXPECT_EQ(GetMonData(&party[1], MON_DATA_HELD_ITEM), ITEM_FIGY_BERRY);

    /* Fresh purchase path also grants all 47 berries for 12 BP. */
    ResetColosseumTestEnv();
    CustomColosseum_AddBp(20);
    EXPECT_EQ(CustomColosseum_PurchaseShopItem(2), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetBp(), 8);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_FIGY_BERRY), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_HABAN_BERRY), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_CUSTAP_BERRY), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_MARANGA_BERRY), TRUE);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum awards prize money alongside BP on wins and clears")
{
    const struct CustomColosseumRunState *run;
    u32 i;

    ResetColosseumTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    SetMoney(&gSaveBlock1Ptr->money, 0);

    /* Gate Standard: 1,000 yen/win + 5,000 yen clear = 12,000 yen total (plus 34 BP). */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, NULL), CUSTOM_COLOSSEUM_OK);
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->moneyEarnedInRun, 6000u);
    EXPECT_EQ(run->lastBattleMoneyAwarded, 1000u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 6000u);

    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->runCleared, TRUE);
    EXPECT_EQ(run->lastBattleMoneyAwarded, 6000u);
    EXPECT_EQ(run->moneyEarnedInRun, 12000u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 12000u);
    EXPECT_EQ(CustomColosseum_GetBp(), 34u);

    /* Defeat preserves prior earned prize money while resetting lastBattleMoneyAwarded to 0. */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomEconomy_GetMoney(), 16000u);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->lastBattleMoneyAwarded, 0u);
    EXPECT_EQ(run->moneyEarnedInRun, 4000u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 16000u);

    ResetColosseumTestEnv();
}
