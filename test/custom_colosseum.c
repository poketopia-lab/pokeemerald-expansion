#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "battle_gimmick.h"
#include "battle_message.h"
#include "battle_setup.h"
#include "battle_util.h"
#include "data.h"
#include "event_data.h"
#include "item.h"
#include "money.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "string_util.h"
#include "trainer.h"
#include "constants/battle.h"
#include "constants/battle_ai.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "constants/trainers.h"
#include "custom/balance.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/colosseum.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "custom/species_rank.h"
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

static void SeedValidHandParty(void)
{
    CustomColosseum_BuildRentalTeam(0, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY, gParties[B_TRAINER_PLAYER]);
    CalculatePlayerPartyCount();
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

    /* Mythicals <= S+ (e.g. Mew) allowed under Standard/GS; EX/SS- Mythicals blocked by S+ rank cap or NO_MYTHICAL. */
    MakeTestMon(&party[5], SPECIES_MEW, ITEM_LUM_BERRY, 50);
    EXPECT_EQ(CustomBattleRules_CountMythical(party, 6), 1);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), TRUE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_OK);

    /* Explicit NO_MYTHICAL still rejects all Mythicals. */
    rules.restrictedPolicy = CUSTOM_RESTRICTED_NO_MYTHICAL;
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), FALSE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_ERR_MYTHICAL_DISALLOWED);

    /* Standard cup rules allow S+ Mythicals (Mew, Marshadow) but reject SS-/EX (Arceus) via base rank cap. */
    CustomColosseum_BuildBattleRules(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, &rules);
    EXPECT_EQ(rules.maxSpeciesCostQuarter, CUSTOM_RULE_COST_MAX_BELOW_SS_MINUS);
    MakeTestMon(&party[0], SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 50);
    MakeTestMon(&party[1], SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 50);
    MakeTestMon(&party[2], SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 50);
    MakeTestMon(&party[3], SPECIES_URSHIFU_RAPID_STRIKE, ITEM_CHOICE_SCARF, 50);
    MakeTestMon(&party[4], SPECIES_AMOONGUSS, ITEM_ROCKY_HELMET, 50);
    MakeTestMon(&party[5], SPECIES_MEW, ITEM_LUM_BERRY, 50);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), TRUE);

    MakeTestMon(&party[5], SPECIES_ARCEUS_FAIRY, ITEM_PIXIE_PLATE, 50);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, 6, &rules, &result), FALSE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED);
    EXPECT_EQ(result.slotA, 5);

    rules.restrictedPolicy = CUSTOM_RESTRICTED_UNLIMITED;
    rules.maxSpeciesCostQuarter = 0;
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
    SeedValidHandParty();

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
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_ERR_LOCKED_CUP);
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_ERR_LOCKED_RANK);

    /* Start Gate Colosseum Doubles Standard with own hand Party */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);

    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->runActive, TRUE);
    EXPECT_EQ(run->battleIndex, 0);
    EXPECT_EQ(run->playerRosterCount, PARTY_SIZE);

    /* Battles 1..6: 6 distinct regular trainers, 4-mon Doubles slice; Gate default 100% (1.0x) awards +4 BP each */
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
        EXPECT_EQ(run->lastBattleBpAwarded, 4);
    }

    /* Battle 7: Gate Leader Green, clears cup at 100% (1.0x) for 4 + 24 = 28 BP (total 52 BP) */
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
    EXPECT_EQ(run->lastBattleBpAwarded, 28);
    EXPECT_EQ(run->bpEarnedInRun, 52);
    EXPECT_EQ(CustomColosseum_GetBp(), 52);
    EXPECT_EQ(CustomColosseum_GetLifetimeBp(), 52);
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
    /* 1 clear opens Reverse & Neon (+2), while Survival/Prism (2), Castle (3), Starview (all 8) stay locked. */
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_REVERSE), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_NEON), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_SURVIVAL), FALSE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_PRISM), FALSE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE), FALSE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), FALSE);

    /* 2nd clear unlocks Survival & Prism (+2); 3rd unlocks Castle & retires Castle Pass naturally. */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_SUNSET].doublesClearRank = 1;
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_SURVIVAL), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_PRISM), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE), FALSE);
    EXPECT_EQ(CustomColosseum_IsShopItemPurchased(2), FALSE);

    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_FACTORY].doublesClearRank = 1;
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE), TRUE);
    EXPECT_EQ(CustomColosseum_IsShopItemPurchased(2), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), FALSE);

    /* Clearing Castle alone (4/8 total) does not yet unlock Starview; all 8 other cups are required. */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_CASTLE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    for (round = 0; round < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; round++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_BuildOpponentBattleSlice(oppSlice, PARTY_SIZE), CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), FALSE);
    EXPECT_EQ(CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_CASTLE)->singlesClearRank, 1);
    EXPECT_EQ(CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_CASTLE)->doublesClearRank, 0);

    /* Once Reverse, Survival, Neon, and Prism are also cleared (8/8), Starview opens and its pass retires. */
    CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_REVERSE)->singlesClearRank = 1;
    CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_SURVIVAL)->singlesClearRank = 1;
    CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_NEON)->singlesClearRank = 1;
    CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_PRISM)->singlesClearRank = 1;
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW), TRUE);
    EXPECT_EQ(CustomColosseum_IsShopItemPurchased(3), TRUE);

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

    /* Factory Colosseum remains rental-only; non-Factory cups accept rule-fitting rentals and reject over-tier rentals */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, &ruleResult),
        CUSTOM_COLOSSEUM_ERR_RENTAL_REQUIRED);
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 4, &ruleResult),
        CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION); /* GS rental #5 rejected on Standard-rule Gate */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, &ruleResult),
        CUSTOM_COLOSSEUM_OK); /* Standard rental #1 accepted on Gate */
    CustomColosseum_AbortRun();
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, &ruleResult),
        CUSTOM_COLOSSEUM_OK);
    CustomColosseum_AbortRun();

    /* Gate Colosseum accepts Party entry, normalizes run copy to Lv50, keeps hand Lv75 */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, &ruleResult),
        CUSTOM_COLOSSEUM_OK);
    {
        struct Pokemon runMon0 = CustomColosseum_GetRunState()->playerRoster[0];
        EXPECT_EQ(GetMonData(&runMon0, MON_DATA_LEVEL), 50);
    }
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_LEVEL), 75);

    /* Win 2 rounds at Gate default 100% (+8 BP), then forfeit on Round 3 -> keeps 8 BP, resets streak, no clear */
    for (i = 0; i < 2; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_FORFEITED), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetRunState()->runActive, FALSE);
    EXPECT_EQ(CustomColosseum_GetRunState()->runFailed, TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 8);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalWins, 2);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalLosses, 1);
    EXPECT_EQ(CustomColosseum_GetSaveData()->currentStreak, 0);
    EXPECT_EQ(CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_GATE)->singlesClearRank, 0);
    EXPECT_EQ(CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_GATE)->singlesBestWins, 2);

    /* Locked Rental 3 fails on Factory without BP purchase or Sandbox */
    EXPECT_EQ(CustomColosseum_IsRentalUnlocked(3), FALSE);
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 3, NULL),
        CUSTOM_COLOSSEUM_ERR_LOCKED_RENTAL);

    /* BP Shop: insufficient BP rejected (8 BP < 30 BP Rental), D-tier purchases deduct 2 BP each, then 2 BP < 4 BP Muscle Band */
    EXPECT_EQ(CustomColosseum_PurchaseShopItem(0), CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP); /* Rental 3 (30 BP) */

    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_STICKY_BARB), CUSTOM_COLOSSEUM_OK); /* D tier: 2 BP */
    EXPECT_EQ(CustomColosseum_GetBp(), 6);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_STICKY_BARB), TRUE);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_STICKY_BARB), CUSTOM_COLOSSEUM_ERR_ALREADY_UNLOCKED);

    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_BERSERK_GENE), CUSTOM_COLOSSEUM_OK); /* D tier: 2 BP */
    EXPECT_EQ(CustomColosseum_GetBp(), 4);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_BERSERK_GENE), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_FOCUS_SASH), FALSE);

    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_MICLE_BERRY), CUSTOM_COLOSSEUM_OK); /* D tier: 2 BP */
    EXPECT_EQ(CustomColosseum_GetBp(), 2);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_MUSCLE_BAND), CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP); /* 2 < 4 BP */

    CustomColosseum_AddBp(100);
    EXPECT_EQ(CustomColosseum_GetBp(), 102);

    EXPECT_EQ(CustomColosseum_PurchaseShopItem(0), CUSTOM_COLOSSEUM_OK); /* Rental 3 (30 BP) */
    EXPECT_EQ(CustomColosseum_IsRentalUnlocked(3), TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 72);

    /* ITEM_PACK_FREE (bit 19) zeroes individual battle-item BP cost without affecting Rentals/Passes */
    EXPECT_EQ(CustomColosseum_GetBattleItemEffectiveCostBp(ITEM_MUSCLE_BAND), 4);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK, TRUE);
    EXPECT_EQ(CustomColosseum_GetBattleItemEffectiveCostBp(ITEM_MUSCLE_BAND), 0);
    EXPECT_EQ(CustomColosseum_GetBattleItemEffectiveCostBp(ITEM_AUDINITE), 0);
    EXPECT_EQ(CustomColosseum_GetBattleItemEffectiveCostBp(ITEM_RED_ORB), 0);
    EXPECT_GT(CustomColosseum_GetShopEffectiveCostBp(1), 0);  /* Rental 5 still costs BP */
    EXPECT_GT(CustomColosseum_GetShopEffectiveCostBp(2), 0);  /* Castle Pass still costs BP */
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_MUSCLE_BAND), CUSTOM_COLOSSEUM_OK); /* -> 0 BP */
    EXPECT_EQ(CustomColosseum_GetBp(), 72);
    EXPECT_EQ(CustomColosseum_IsBattleItemOwned(ITEM_MUSCLE_BAND), TRUE);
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
    EXPECT_EQ(CustomColosseum_GetBp(), 72);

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
    SeedValidHandParty();

    /* Outside battle context, all hooks stay completely inactive (vanilla passthrough) */
    EXPECT_EQ(CustomColosseum_IsBattleActive(), FALSE);
    EXPECT(CustomColosseum_GetActiveTrainerStruct() == NULL);
    EXPECT_EQ(CustomColosseum_GetActiveAiFlags(), 0);
    EXPECT_EQ(CustomColosseum_IsGimmickAllowed(GIMMICK_MEGA), TRUE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), FALSE); /* Empty bag -> FALSE outside Colosseum */

    /* Verify unified clean fallback AI flags (HPTL owns strength/policy) */
    stdSinglesAi = CustomColosseum_ComputeAiFlags(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, FALSE);
    masterDoublesLeaderAi = CustomColosseum_ComputeAiFlags(CUSTOM_COLOSSEUM_FORMAT_DOUBLES, CUSTOM_COLOSSEUM_RANK_MASTER, TRUE);
    EXPECT((stdSinglesAi & AI_FLAG_SMART_SWITCHING) != 0);
    EXPECT((stdSinglesAi & AI_FLAG_SMART_TERA) != 0);
    EXPECT((stdSinglesAi & AI_FLAG_KNOW_OPPONENT_PARTY) != 0);
    EXPECT((stdSinglesAi & AI_FLAG_PP_STALL_PREVENTION) != 0);
    EXPECT((stdSinglesAi & AI_FLAG_OMNISCIENT) == 0);
    EXPECT((stdSinglesAi & AI_FLAG_DOUBLE_BATTLE) == 0);
    EXPECT((stdSinglesAi & (AI_FLAG_CONSERVATIVE | AI_FLAG_RANDOMIZE_SWITCHIN | AI_FLAG_PREDICTION | AI_FLAG_ACE_POKEMON)) == 0);
    EXPECT((masterDoublesLeaderAi & AI_FLAG_DOUBLE_BATTLE) != 0);
    EXPECT((masterDoublesLeaderAi & AI_FLAG_DEEP_PARTNER_THINKING) == 0);
    EXPECT((masterDoublesLeaderAi & AI_FLAG_PP_STALL_PREVENTION) != 0);
    EXPECT((masterDoublesLeaderAi & (AI_FLAG_CONSERVATIVE | AI_FLAG_RANDOMIZE_SWITCHIN | AI_FLAG_PREDICTION | AI_FLAG_ACE_POKEMON)) == 0);

    /* Gate Colosseum (No Gimmicks): blocks all gimmicks for player and AI */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    EXPECT_EQ(CustomColosseum_IsBattleActive(), TRUE);
    EXPECT_EQ(CustomColosseum_IsGimmickAllowed(GIMMICK_TERA), FALSE);
    EXPECT_EQ(CustomColosseum_IsGimmickAllowed(GIMMICK_MEGA), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_TERA), FALSE);
    EXPECT_EQ(HasPlayerUnlockedGimmick(GIMMICK_MEGA), FALSE);
    CustomColosseum_EndBattleContext();

    /* Sunset Colosseum (Tera only): lends Tera Orb even with empty bag, blocks Mega/Dmax/Z */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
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
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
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

    /* 1. Unified fallback AI flags omit self-handicapping/buggy flags across all rounds & styles */
    earlyStd = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, CUSTOM_COLOSSEUM_AI_BALANCED);
    midStd = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, 2, CUSTOM_COLOSSEUM_AI_BALANCED);
    lateBulky = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, 4, CUSTOM_COLOSSEUM_AI_BULKY_CYCLE);
    trickRoomEarly = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_DOUBLES, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, CUSTOM_COLOSSEUM_AI_TRICK_ROOM);
    singlesLeader = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX, CUSTOM_COLOSSEUM_AI_BALANCED);
    masterLeaderDbl = CustomColosseum_ComputeAiFlagsForBattle(CUSTOM_COLOSSEUM_FORMAT_DOUBLES, CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX, CUSTOM_COLOSSEUM_AI_SETUP_SWEEP);

    EXPECT_EQ(earlyStd, midStd);
    EXPECT_EQ(earlyStd, lateBulky);
    EXPECT_EQ(earlyStd, singlesLeader);
    EXPECT_EQ(trickRoomEarly, masterLeaderDbl);
    EXPECT((earlyStd & AI_FLAG_SMART_MON_CHOICES) != 0);
    EXPECT((earlyStd & AI_FLAG_SMART_SWITCHING) != 0);
    EXPECT((earlyStd & AI_FLAG_ASSUMPTIONS) != 0);
    EXPECT((earlyStd & AI_FLAG_PP_STALL_PREVENTION) != 0);
    EXPECT((earlyStd & AI_FLAG_OMNISCIENT) == 0);
    EXPECT((lateBulky & AI_FLAG_CONSERVATIVE) == 0);
    EXPECT((singlesLeader & AI_FLAG_ACE_POKEMON) == 0);
    EXPECT((masterLeaderDbl & AI_FLAG_DOUBLE_BATTLE) != 0);
    EXPECT((masterLeaderDbl & AI_FLAG_DEEP_PARTNER_THINKING) == 0);
    EXPECT((masterLeaderDbl & AI_FLAG_RANDOMIZE_SWITCHIN) == 0);
    EXPECT((masterLeaderDbl & AI_FLAG_PREDICTION) == 0);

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
    SeedValidHandParty();
    for (i = 0; i < 6; i++)
    {
        u32 r;
        const struct CustomColosseumRunState *run;
        EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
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

    /* 4. Factory Master Leader (DozoGiri, curated 275% step 11): Doubles keeps [0, 1] lead pair & adapts backline; Singles skips Tatsugiri [1] */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 6, 11u, NULL), CUSTOM_COLOSSEUM_OK);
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

    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 6, 11u, NULL), CUSTOM_COLOSSEUM_OK);
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    {
        const struct CustomColosseumOpponentDef *activeOpp;
        u8 count;
        u32 slot;
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        activeOpp = CustomColosseum_GetActiveOpponentVariantDef();
        EXPECT_NE(activeOpp, NULL);
        /* Singles Master Giovanni drops dead Tatsugiri completely in 1v1 */
        for (slot = 0; slot < PARTY_SIZE; slot++)
        {
            EXPECT_NE(activeOpp->members[slot].species, SPECIES_TATSUGIRI);
            EXPECT_NE(activeOpp->members[slot].species, SPECIES_TATSUGIRI_DROOPY);
            EXPECT_NE(activeOpp->members[slot].species, SPECIES_TATSUGIRI_STRETCHY);
        }
        count = CustomColosseum_SelectOpponentIndices(indices, PARTY_SIZE);
        EXPECT_EQ(count, CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT);
        for (i = 0; i < count; i++)
            EXPECT_LT(indices[i], PARTY_SIZE);
        EXPECT_NE(indices[0], indices[1]);
        EXPECT_NE(indices[1], indices[2]);
        EXPECT_NE(indices[0], indices[2]);
    }

    /* 5. Verify individual BP battle items honor progression gates and grant exact requested items */
    CustomColosseum_AddBp(200);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_AUDINITE), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_AUDINITE), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_GENGARITE), FALSE);
    /* Clear 3 base cups including Castle to unlock Light Clay, Mega 4/5, and Legendary Gear */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank = 1;
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_SUNSET].singlesClearRank = 1;
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_CASTLE].singlesClearRank = 1;
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_LIGHT_CLAY), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LIGHT_CLAY), TRUE);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_GENGARITE), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_GENGARITE), TRUE);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_RED_ORB), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_RED_ORB), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_BLUE_ORB), FALSE); /* Individual purchase grants only Red Orb */

    ResetColosseumTestEnv();
}

TEST("CustomColosseum individual battle-item shop enforces progression gates and covers all 353 battle items")
{
    u16 idx;
    u32 megaOwned = 0;
    u32 zOwned = 0;
    u32 berryOwned = 0;
    u32 totalOwned = 0;
    u32 item;

    ResetColosseumTestEnv();
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
    CustomColosseum_AddBp(5000);

    /* Verify rank-tier & catalog lookup APIs */
    EXPECT_EQ(CustomColosseum_GetBattleItemCount(), 353u);
    EXPECT_EQ(CustomColosseum_GetItemRankTier(ITEM_STICKY_BARB), CUSTOM_ITEM_RANK_D);
    EXPECT_EQ(CustomColosseum_GetItemRankTier(ITEM_BUG_MEMORY), CUSTOM_ITEM_RANK_D);
    EXPECT_EQ(CustomColosseum_GetItemRankTier(ITEM_BURN_DRIVE), CUSTOM_ITEM_RANK_D);
    EXPECT_EQ(CustomColosseum_GetItemRankTier(ITEM_MICLE_BERRY), CUSTOM_ITEM_RANK_D);
    EXPECT_EQ(CustomColosseum_GetItemRankTier(ITEM_FOCUS_SASH), CUSTOM_ITEM_RANK_A);
    EXPECT_EQ(CustomColosseum_GetItemRankTier(ITEM_SITRUS_BERRY), CUSTOM_ITEM_RANK_A);
    EXPECT_EQ(CustomColosseum_GetItemRankTier(ITEM_RED_ORB), CUSTOM_ITEM_RANK_EX);
    EXPECT_EQ(CustomColosseum_GetItemRankTier(ITEM_AMULET_COIN), CUSTOM_ITEM_RANK_NONE);
    EXPECT_NE(CustomColosseum_FindBattleItem(ITEM_FOCUS_SASH), NULL);
    EXPECT_NE(CustomColosseum_FindBattleItem(ITEM_RED_ORB), NULL);
    EXPECT_EQ(CustomColosseum_FindBattleItem(ITEM_AMULET_COIN), NULL);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_AMULET_COIN), CUSTOM_COLOSSEUM_ERR_INVALID_ARG);

    /* Fresh save: NONE-gate items unlocked; CLEAR_1 / CLEAR_2 / CASTLE_OR_3 / CASTLE_CLEAR locked */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_STICKY_BARB), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_MUSCLE_BAND), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_EJECT_BUTTON), FALSE); /* CLEAR_1 */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_FOCUS_SASH), FALSE);   /* CLEAR_2 */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_MICLE_BERRY), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_YACHE_BERRY), FALSE);  /* CLEAR_1 */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_SITRUS_BERRY), FALSE); /* CLEAR_2 */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_AUDINITE), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_CHARIZARDITE_X), FALSE); /* CLEAR_1 */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_CHARIZARDITE_Y), FALSE); /* CLEAR_2 */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_MEWTWONITE_Y), FALSE);   /* CASTLE_OR_3 */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_INCINIUM_Z), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_NORMALIUM_Z), FALSE);    /* CLEAR_1 */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_MIMIKIUM_Z), FALSE);     /* CLEAR_2 */
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_RED_ORB), FALSE);        /* CASTLE_CLEAR */

    /* Locked purchase fails without spending BP; ITEM_PACK_FREE does not bypass progression gate */
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_FOCUS_SASH), CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_CHARIZARDITE_X), CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_RED_ORB), CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP);
    EXPECT_EQ(CustomColosseum_GetBp(), 5000);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK, TRUE);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_FOCUS_SASH), CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_RED_ORB), CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK, FALSE);

    /* Early individual purchases deduct exact single-item BP (D=2, C=4) */
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_BERSERK_GENE), CUSTOM_COLOSSEUM_OK); /* 2 BP */
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_SILK_SCARF), CUSTOM_COLOSSEUM_OK);   /* 4 BP */
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_MICLE_BERRY), CUSTOM_COLOSSEUM_OK);  /* 2 BP */
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_AUDINITE), CUSTOM_COLOSSEUM_OK);     /* 2 BP */
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_INCINIUM_Z), CUSTOM_COLOSSEUM_OK);   /* 2 BP */
    EXPECT_EQ(CustomColosseum_GetBp(), 4988);
    EXPECT_EQ(CustomColosseum_CountOwnedBattleItems(), 5u);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_STICKY_BARB), FALSE); /* Only bought items are granted */

    /* Clearing 1 base cup unlocks CLEAR_1 items (Charizard X, Eject Button, Yache, Normalium Z) */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank = 1;
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_EJECT_BUTTON), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_CHARIZARDITE_X), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_FOCUS_SASH), FALSE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_CHARIZARDITE_Y), FALSE);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_CHARIZARDITE_X), CUSTOM_COLOSSEUM_OK); /* B=8 BP */
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_CHARIZARDITE_X), TRUE);

    /* Clearing 2 base cups unlocks CLEAR_2 items (Focus Sash, Sitrus, Charizard Y, Mimikium Z) */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_SUNSET].doublesClearRank = 1;
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_FOCUS_SASH), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_SITRUS_BERRY), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_CHARIZARDITE_Y), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_MEWTWONITE_Y), FALSE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_RED_ORB), FALSE);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_FOCUS_SASH), CUSTOM_COLOSSEUM_OK); /* A=15 BP */
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_SITRUS_BERRY), CUSTOM_COLOSSEUM_OK); /* A=15 BP */

    /* Clearing 3 non-Castle base cups unlocks CASTLE_OR_3 (Mewtwonite Y) but NOT CASTLE_CLEAR (Red Orb) */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_FACTORY].singlesClearRank = 1;
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_MEWTWONITE_Y), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_RED_ORB), FALSE);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_MEWTWONITE_Y), CUSTOM_COLOSSEUM_OK); /* S=25 BP */

    /* Sandbox bypasses CASTLE_CLEAR; disabling restores lock; clearing Castle unlocks Red Orb / Legend Plate */
    CustomColosseum_SetSandboxUnlocked(TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_RED_ORB), TRUE);
    CustomColosseum_SetSandboxUnlocked(FALSE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_RED_ORB), FALSE);
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_CASTLE].singlesClearRank = 1;
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_RED_ORB), TRUE);
    EXPECT_EQ(CustomColosseum_IsBattleItemUnlocked(ITEM_LEGEND_PLATE), TRUE);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_RED_ORB), CUSTOM_COLOSSEUM_OK); /* EX=40 BP */
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_LEGEND_PLATE), CUSTOM_COLOSSEUM_OK); /* EX=40 BP */

    /* Buy every remaining catalog item individually and verify exhaustive 353/92/35/47 coverage */
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK, TRUE);
    for (idx = 0u; idx < CustomColosseum_GetBattleItemCount(); idx++)
    {
        const struct CustomColosseumBattleItemEntry *ent = CustomColosseum_GetBattleItemByIndex(idx);
        EXPECT_NE(ent, NULL);
        if (!CustomColosseum_IsBattleItemOwned((enum Item)ent->item))
            EXPECT_EQ(CustomColosseum_PurchaseBattleItem((enum Item)ent->item), CUSTOM_COLOSSEUM_OK);
    }
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK, FALSE);

    for (item = ITEM_NONE + 1; item < ITEMS_COUNT; item++)
    {
        enum HoldEffect he = GetItemHoldEffect((enum Item)item);
        if (CustomOwnedItems_HasItem((enum Item)item))
            totalOwned++;
        if (he == HOLD_EFFECT_MEGA_STONE)
        {
            EXPECT_EQ(CustomOwnedItems_HasItem((enum Item)item), TRUE);
            megaOwned++;
        }
        else if (he == HOLD_EFFECT_Z_CRYSTAL)
        {
            EXPECT_EQ(CustomOwnedItems_HasItem((enum Item)item), TRUE);
            zOwned++;
        }
        if (GetItemPocket((enum Item)item) == POCKET_BERRIES && he != HOLD_EFFECT_NONE)
        {
            EXPECT_EQ(CustomOwnedItems_HasItem((enum Item)item), TRUE);
            berryOwned++;
        }
    }
    EXPECT_EQ(megaOwned, 92u);
    EXPECT_EQ(zOwned, 35u);
    EXPECT_EQ(berryOwned, 47u);
    EXPECT_EQ(totalOwned, 353u);
    EXPECT_EQ(CustomColosseum_CountOwnedBattleItems(), 353u);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_AMULET_COIN), FALSE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_LUCKY_EGG), FALSE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_EVERSTONE), FALSE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_ENIGMA_BERRY_E_READER), FALSE);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum individual berry purchases honor gates and infinite reuse across party")
{
    struct Pokemon party[2];

    ResetColosseumTestEnv();
    CustomSave_SetOwnedItemsMode(CUSTOM_OWNED_ITEMS_MODE_ON);
    CustomColosseum_AddBp(40);

    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_MICLE_BERRY), CUSTOM_COLOSSEUM_OK); /* D=2 BP */
    EXPECT_EQ(CustomColosseum_GetBp(), 38);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_MICLE_BERRY), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_SITRUS_BERRY), FALSE);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_HABAN_BERRY), CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP);
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_SITRUS_BERRY), CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP);

    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].singlesClearRank = 1;
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_HABAN_BERRY), CUSTOM_COLOSSEUM_OK); /* B=8 BP */
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_HABAN_BERRY), TRUE);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_SITRUS_BERRY), FALSE);

    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_SUNSET].singlesClearRank = 1;
    EXPECT_EQ(CustomColosseum_PurchaseBattleItem(ITEM_FIGY_BERRY), CUSTOM_COLOSSEUM_OK); /* A=15 BP */
    EXPECT_EQ(CustomColosseum_GetBp(), 15);
    EXPECT_EQ(CustomOwnedItems_HasItem(ITEM_FIGY_BERRY), TRUE);

    /* Equip the same purchased berry onto two Pokemon in infinite mode. */
    MakeTestMon(&party[0], SPECIES_INCINEROAR, ITEM_NONE, 50);
    MakeTestMon(&party[1], SPECIES_RILLABOOM, ITEM_NONE, 50);
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&party[0], ITEM_FIGY_BERRY), TRUE);
    EXPECT_EQ(CustomOwnedItems_TryEquipToMon(&party[1], ITEM_FIGY_BERRY), TRUE);
    EXPECT_EQ(GetMonData(&party[0], MON_DATA_HELD_ITEM), ITEM_FIGY_BERRY);
    EXPECT_EQ(GetMonData(&party[1], MON_DATA_HELD_ITEM), ITEM_FIGY_BERRY);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum awards prize money alongside BP on wins and clears")
{
    const struct CustomColosseumRunState *run;
    u32 i;

    ResetColosseumTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    SetMoney(&gSaveBlock1Ptr->money, 0);

    /* Gate Standard at 100% (step 4 = 1.0x): 1,000 yen/win + 5,000 yen clear = 12,000 yen total (plus 52 BP). */
    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, NULL), CUSTOM_COLOSSEUM_OK);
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
    EXPECT_EQ(CustomColosseum_GetBp(), 52u);

    /* Defeat at 100% preserves prior earned prize money while resetting lastBattleMoneyAwarded to 0. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL, NULL), CUSTOM_COLOSSEUM_OK);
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

TEST("CustomColosseum Phase C unlocks Reverse & Neon after 1 cup clear and Survival & Prism after 2 cup clears")
{
    u32 round;

    ResetColosseumTestEnv();

    /* Fresh save: Reverse [5], Survival [6], Neon [7], Prism [8] are all locked. */
    EXPECT_EQ(CUSTOM_COLOSSEUM_COUNT, 9u);
    EXPECT_EQ(CustomColosseum_GetSpecialRule(CUSTOM_COLOSSEUM_REVERSE), CUSTOM_COLOSSEUM_RULE_REVERSE);
    EXPECT_EQ(CustomColosseum_GetSpecialRule(CUSTOM_COLOSSEUM_SURVIVAL), CUSTOM_COLOSSEUM_RULE_SURVIVAL);
    EXPECT_EQ(CustomColosseum_GetSpecialRule(CUSTOM_COLOSSEUM_NEON), CUSTOM_COLOSSEUM_RULE_NEON_TRADE);
    EXPECT_EQ(CustomColosseum_GetSpecialRule(CUSTOM_COLOSSEUM_PRISM), CUSTOM_COLOSSEUM_RULE_NORMAL);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_REVERSE), FALSE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_SURVIVAL), FALSE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_NEON), FALSE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_PRISM), FALSE);

    /* Clear 1 existing cup (Gate) -> Reverse & Neon unlock; Survival & Prism remain locked. */
    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    for (round = 0; round < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; round++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_REVERSE), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_NEON), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_SURVIVAL), FALSE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_PRISM), FALSE);

    /* Clear a 2nd distinct existing cup (Sunset) -> Survival & Prism unlock too. */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    for (round = 0; round < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; round++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_SURVIVAL), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_PRISM), TRUE);

    /* Verify Prism Colosseum allows all 4 gimmicks while enforcing non-restricted policy and persists clear in colosseumExtraCups[0]. */
    EXPECT_EQ(CustomColosseum_GetCupDef(CUSTOM_COLOSSEUM_PRISM)->restrictedPolicy, CUSTOM_RESTRICTED_NONE);
    EXPECT_EQ(CustomColosseum_GetCupDef(CUSTOM_COLOSSEUM_PRISM)->allowedGimmickMask, CUSTOM_COLOSSEUM_GIMMICKS_ALL);
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_PRISM, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    for (round = 0; round < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; round++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_PRISM)->singlesClearRank, 1u);
    EXPECT_EQ(CustomSave_GetColosseumCupRecordConst(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_PRISM)->singlesClears, 1u);

    /* Sandbox unlocks all 9 cups immediately on a brand-new save. */
    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_REVERSE), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_SURVIVAL), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_NEON), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_PRISM), TRUE);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum Reverse Colosseum scopes B_FLAG_INVERSE_BATTLE strictly to active battle context")
{
    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    FlagClear(B_FLAG_INVERSE_BATTLE);

    /* Normal chart before Reverse battle. */
    EXPECT_EQ(FlagGet(B_FLAG_INVERSE_BATTLE), FALSE);
    EXPECT_EQ(GetTypeModifier(TYPE_NORMAL, TYPE_GHOST), UQ_4_12(0.0));
    EXPECT_EQ(GetTypeModifier(TYPE_FIRE, TYPE_WATER), UQ_4_12(0.5));
    EXPECT_EQ(GetTypeModifier(TYPE_WATER, TYPE_FIRE), UQ_4_12(2.0));

    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_REVERSE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);

    /* Before BeginBattleContext(), inverse flag remains OFF. */
    EXPECT_EQ(FlagGet(B_FLAG_INVERSE_BATTLE), FALSE);

    /* Inside Reverse battle context, type chart is inverted. */
    CustomColosseum_BeginBattleContext();
    EXPECT_EQ(FlagGet(B_FLAG_INVERSE_BATTLE), TRUE);
    EXPECT_EQ(GetTypeModifier(TYPE_NORMAL, TYPE_GHOST), UQ_4_12(2.0));
    EXPECT_EQ(GetTypeModifier(TYPE_FIRE, TYPE_WATER), UQ_4_12(2.0));
    EXPECT_EQ(GetTypeModifier(TYPE_WATER, TYPE_FIRE), UQ_4_12(0.5));

    /* EndBattleContext() restores normal chart immediately. */
    CustomColosseum_EndBattleContext();
    EXPECT_EQ(FlagGet(B_FLAG_INVERSE_BATTLE), FALSE);
    EXPECT_EQ(GetTypeModifier(TYPE_NORMAL, TYPE_GHOST), UQ_4_12(0.0));

    /* AbortRun() during active context also clears inverse flag cleanly. */
    CustomColosseum_BeginBattleContext();
    EXPECT_EQ(FlagGet(B_FLAG_INVERSE_BATTLE), TRUE);
    CustomColosseum_AbortRun();
    EXPECT_EQ(FlagGet(B_FLAG_INVERSE_BATTLE), FALSE);

    /* Non-Reverse cups never enable B_FLAG_INVERSE_BATTLE. */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_BeginBattleContext();
    EXPECT_EQ(FlagGet(B_FLAG_INVERSE_BATTLE), FALSE);
    CustomColosseum_EndBattleContext();

    ResetColosseumTestEnv();
}

TEST("CustomColosseum Fiends Cauldron escalates opponent tiers, boosts rewards, keeps on retire, and claws back bonus on defeat")
{
    const struct CustomColosseumRunState *run;
    const struct CustomColosseumOpponentDef *opp;
    const struct CustomColosseumOpponentDef *r4;
    const struct CustomColosseumOpponentDef *r5;
    const struct CustomColosseumOpponentDef *r6;
    u32 round;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SetMoney(&gSaveBlock1Ptr->money, 0);

    /* Verify 25%-step multiplier quarters 0..14 (0%..350%). */
    EXPECT_EQ(CustomColosseum_GetCauldronMultiplierQuarter(0), 0u);
    EXPECT_EQ(CustomColosseum_GetCauldronMultiplierQuarter(2), 2u);
    EXPECT_EQ(CustomColosseum_GetCauldronMultiplierQuarter(4), 4u);
    EXPECT_EQ(CustomColosseum_GetCauldronMultiplierQuarter(10), 10u);
    EXPECT_EQ(CustomColosseum_GetCauldronMultiplierQuarter(14), 14u);
    EXPECT_EQ(CustomColosseum_GetCauldronMultiplierQuarter(99), 14u);

    /* Reject out-of-range cauldron intensity step (> 14). */
    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, CUSTOM_COLOSSEUM_CAULDRON_MAX + 1u, NULL),
        CUSTOM_COLOSSEUM_ERR_INVALID_ARG);

    /* Gate (No Gimmicks) + 350% (step 14 = 3.5x): R1..3 Unrestricted, R4..6 3 distinct cross-cup Master Leaders, R7 Gate Master Leader, gimmicks stay NONE! */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, CUSTOM_COLOSSEUM_CAULDRON_MAX, NULL), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->cauldronLevel, CUSTOM_COLOSSEUM_CAULDRON_MAX);

    /* Round 1 (index 0): Unrestricted opponent while keeping Gate No-Gimmicks mask. */
    opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT(opp != NULL);
    EXPECT_EQ(opp->isLeader, FALSE);
    EXPECT_EQ(run->activeGimmickMask, CUSTOM_COLOSSEUM_GIMMICKS_NONE);
    {
        bool32 inUnrestrictedPool = FALSE;
        u32 idx;
        for (idx = 0; idx < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; idx++)
        {
            if (opp == CustomColosseum_GetRegularOpponentDef(2, (u8)idx))
                inUnrestrictedPool = TRUE;
        }
        EXPECT_EQ(inUnrestrictedPool, TRUE);
    }

    /* Advance through Rounds 1..3 and inspect Rounds 4..6 cross-cup Master Leaders. */
    for (round = 0; round < 3; round++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    r4 = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT(r4 != NULL);
    EXPECT_EQ(r4->isLeader, TRUE);
    EXPECT(r4 != CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_MASTER));
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);

    r5 = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT(r5 != NULL);
    EXPECT_EQ(r5->isLeader, TRUE);
    EXPECT(r5 != r4);
    EXPECT(r5 != CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_MASTER));
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);

    r6 = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT(r6 != NULL);
    EXPECT_EQ(r6->isLeader, TRUE);
    EXPECT(r6 != r4);
    EXPECT(r6 != r5);
    EXPECT(r6 != CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_MASTER));
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);

    /* Round 7: Gate Master Leader even when run rank was Standard! */
    opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(opp, CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_MASTER));
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);

    /* Gate Standard (base 4 BP / 1000 yen per win) with 250% (step 10 = 2.5x -> 10 BP / 2500 yen per win).
     * Win 2 -> voluntary Retire keeps 100% boosted (20 BP, 5000 yen)! */
    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();
    SetMoney(&gSaveBlock1Ptr->money, 0);
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 10u, NULL), CUSTOM_COLOSSEUM_OK);
    for (round = 0; round < 2; round++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_GetBp(), 20u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 5000u);
    EXPECT_EQ(CustomColosseum_RetireRun(), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetRunState()->runActive, FALSE);
    EXPECT_EQ(CustomColosseum_GetBp(), 20u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 5000u);

    /* Same Gate Standard 250% (step 10) run: Win 2 (20 BP / 5000 yen, base 8 BP / 2000 yen), then LOSE Round 3:
     * Cauldron bonus (+12 BP / +3000 yen) clawed back, 100% of 1.0x base (8 BP / 2000 yen) kept! */
    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();
    SetMoney(&gSaveBlock1Ptr->money, 1000);
    CustomColosseum_AddBp(20);
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 10u, NULL), CUSTOM_COLOSSEUM_OK);
    for (round = 0; round < 2; round++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_GetBp(), 40u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 6000u);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_IsMidRunRetryPending(), TRUE);
    EXPECT_EQ(CustomColosseum_GetBp(), 40u);       /* Pending retry holds bonus until finalized */
    EXPECT_EQ(CustomColosseum_FinalizePendingDefeat(), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetBp(), 28u);       /* 20 pre-existing + 8 base 1.0x */
    EXPECT_EQ(CustomEconomy_GetMoney(), 3000u);    /* 1000 pre-existing + 2000 base 1.0x */
    EXPECT_EQ(CustomColosseum_GetRunState()->bpEarnedInRun, 8u);
    EXPECT_EQ(CustomColosseum_GetRunState()->moneyEarnedInRun, 2000u);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum Survival Colosseum carries HP/PP/status across rounds and enforces 2-use supplies")
{
    const struct CustomColosseumRunState *run;
    struct Pokemon postBattle[3];
    u8 picked[3] = { 0, 2, 4 };
    struct Pokemon monCopy;
    u16 maxHp0;
    u16 maxHp2;
    u16 lowHp;
    u16 zeroHp = 0;
    u32 burn = STATUS1_BURN;
    u8 lowPp = 1;
    u8 fullPp0;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();

    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_SURVIVAL, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->survivalHealsLeft, CUSTOM_COLOSSEUM_SURVIVAL_MAX_HEALS);
    EXPECT_EQ(CustomColosseum_GetSurvivalAliveMask(), 0x3Fu);
    EXPECT_EQ(CustomColosseum_GetSurvivalAliveCount(), 6u);

    /* Simulate Battle 1 damage on picked slots [0, 2, 4]:
     * slot 0 -> 20 HP + Burn + 1 PP on move 0; slot 2 -> Fainted (0 HP); slot 4 -> full HP. */
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_RecordSelectedSlots(picked, 3);
    postBattle[0] = run->playerRoster[0];
    postBattle[1] = run->playerRoster[2];
    postBattle[2] = run->playerRoster[4];
    maxHp0 = (u16)GetMonData(&postBattle[0], MON_DATA_MAX_HP);
    maxHp2 = (u16)GetMonData(&postBattle[1], MON_DATA_MAX_HP);
    fullPp0 = (u8)GetMonData(&postBattle[0], MON_DATA_PP1);
    lowHp = 20u;
    SetMonData(&postBattle[0], MON_DATA_HP, &lowHp);
    SetMonData(&postBattle[0], MON_DATA_STATUS, &burn);
    SetMonData(&postBattle[0], MON_DATA_PP1, &lowPp);
    SetMonData(&postBattle[1], MON_DATA_HP, &zeroHp);

    EXPECT_EQ(CustomColosseum_SyncSurvivalPartyAfterBattle(postBattle, 3), TRUE);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);

    /* Verify damage carried over onto playerRoster[0] & [2] while slot [1] stayed untouched. */
    monCopy = run->playerRoster[0];
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_HP), 20u);
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_STATUS), STATUS1_BURN);
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_PP1), 1u);
    monCopy = run->playerRoster[2];
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_HP), 0u);
    EXPECT_EQ(CustomColosseum_GetSurvivalAliveMask(), (u8)(0x3Fu & ~(1u << 2)));
    EXPECT_EQ(CustomColosseum_GetSurvivalAliveCount(), 5u);

    /* Supply #1: HP_HALF heals alive slot 0 (+50% maxHp) without reviving fainted slot 2! */
    EXPECT_EQ(CustomColosseum_ApplySurvivalSupply(CUSTOM_COLOSSEUM_SUPPLY_HP_HALF, 0xFF), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(run->survivalHealsLeft, 1u);
    monCopy = run->playerRoster[0];
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_HP), (u32)(20u + (maxHp0 / 2u)));
    monCopy = run->playerRoster[2];
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_HP), 0u);

    /* Supply #2: REVIVE_ONE revives fainted slot 2 to 50% maxHp. */
    EXPECT_EQ(CustomColosseum_ApplySurvivalSupply(CUSTOM_COLOSSEUM_SUPPLY_REVIVE_ONE, 0xFF), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(run->survivalHealsLeft, 0u);
    monCopy = run->playerRoster[2];
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_HP), (u32)(maxHp2 / 2u));
    EXPECT_EQ(CustomColosseum_GetSurvivalAliveCount(), 6u);

    /* Supply #3 rejected when survivalHealsLeft == 0. */
    EXPECT_NE(CustomColosseum_ApplySurvivalSupply(CUSTOM_COLOSSEUM_SUPPLY_PP_STATUS, 0xFF), CUSTOM_COLOSSEUM_OK);

    /* Test PP_STATUS supply separately on a fresh Survival run. */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_SURVIVAL, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    /* No-op HP_HALF at full HP must fail without consuming a supply charge. */
    EXPECT_NE(CustomColosseum_ApplySurvivalSupply(CUSTOM_COLOSSEUM_SUPPLY_HP_HALF, 0xFF), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetRunState()->survivalHealsLeft, CUSTOM_COLOSSEUM_SURVIVAL_MAX_HEALS);

    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_RecordSelectedSlots(picked, 3);
    EXPECT_EQ(CustomColosseum_SyncSurvivalPartyAfterBattle(postBattle, 3), TRUE);
    EXPECT_EQ(CustomColosseum_ApplySurvivalSupply(CUSTOM_COLOSSEUM_SUPPLY_PP_STATUS, 0xFF), CUSTOM_COLOSSEUM_OK);
    monCopy = CustomColosseum_GetRunState()->playerRoster[0];
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_STATUS), STATUS1_NONE);
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_PP1), fullPp0);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum Neon Colosseum enables 1-for-1 post-win trade with Species & Item Clause safety")
{
    const struct CustomColosseumRunState *run;
    struct Pokemon monCopy;
    u16 origHandSpecies;
    u16 oppSpecies;
    u16 oppItem;
    u8 validOppSlot = 0xFF;
    u8 dupSpeciesOppSlot = 0xFF;
    u8 dupSelfSlot = 0xFF;
    u32 o;
    u32 s;
    bool32 willClear = FALSE;
    bool32 didClear = FALSE;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);

    /* Seed real hand party from Rental 0 so we can assert zero mutation to real party. */
    {
        const struct CustomColosseumRentalDef *r0 = CustomColosseum_GetRentalDef(0);
        for (s = 0; s < PARTY_SIZE; s++)
            MakeTestMon(&gParties[B_TRAINER_PLAYER][s], r0->members[s].species, r0->members[s].heldItem, 50);
        CalculatePlayerPartyCount();
        origHandSpecies = (u16)GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES);
    }

    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_NEON, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    /* Before Round 1 win, no defeated opponent roster is tradeable yet. */
    EXPECT_EQ(run->neonTradeAvailable, FALSE);

    /* Win Round 1 -> lastDefeatedOpponentRoster populated and neonTradeAvailable == TRUE. */
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(run->neonTradeAvailable, TRUE);
    EXPECT_EQ(run->neonTradeDoneThisRound, FALSE);

    /* Find one opponent mon whose species is NOT in our roster, and (if present) one that IS. */
    for (o = 0; o < PARTY_SIZE; o++)
    {
        struct Pokemon om = run->lastDefeatedOpponentRoster[o];
        u16 oDex = SpeciesToNationalPokedexNum(GetMonData(&om, MON_DATA_SPECIES));
        bool32 inSelf = FALSE;
        for (s = 0; s < PARTY_SIZE; s++)
        {
            struct Pokemon sm = run->playerRoster[s];
            if (SpeciesToNationalPokedexNum(GetMonData(&sm, MON_DATA_SPECIES)) == oDex)
            {
                inSelf = TRUE;
                if (dupSpeciesOppSlot == 0xFF)
                {
                    dupSpeciesOppSlot = (u8)o;
                    dupSelfSlot = (u8)s;
                }
            }
        }
        if (!inSelf && validOppSlot == 0xFF)
            validOppSlot = (u8)o;
    }
    EXPECT_NE(validOppSlot, 0xFF);

    /* If opponent shares a species with our slot dupSelfSlot, trading into a DIFFERENT slot is blocked by Species Clause,
     * while replacing dupSelfSlot itself is allowed! */
    if (dupSpeciesOppSlot != 0xFF)
    {
        u8 otherSlot = (u8)((dupSelfSlot + 1u) % PARTY_SIZE);
        EXPECT_EQ(CustomColosseum_CanTradeNeonSlot(dupSpeciesOppSlot, otherSlot, NULL), FALSE);
        EXPECT_EQ(CustomColosseum_ExecuteNeonTrade(dupSpeciesOppSlot, otherSlot, NULL), CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION);
        EXPECT_EQ(CustomColosseum_CanTradeNeonSlot(dupSpeciesOppSlot, dupSelfSlot, NULL), TRUE);
    }

    /* Execute valid 1-for-1 trade into slot 0. */
    monCopy = run->lastDefeatedOpponentRoster[validOppSlot];
    oppSpecies = (u16)GetMonData(&monCopy, MON_DATA_SPECIES);
    oppItem = (u16)GetMonData(&monCopy, MON_DATA_HELD_ITEM);
    EXPECT_EQ(CustomColosseum_CanTradeNeonSlot(validOppSlot, 0, &willClear), TRUE);
    EXPECT_EQ(CustomColosseum_ExecuteNeonTrade(validOppSlot, 0, &didClear), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(didClear, willClear);
    EXPECT_EQ(run->neonTradeDoneThisRound, TRUE);
    EXPECT_EQ(run->neonTradeAvailable, FALSE);

    /* Verify run roster slot 0 became oppSpecies (and item auto-cleared if duplicate), while real hand party is UNTOUCHED! */
    monCopy = run->playerRoster[0];
    EXPECT_EQ(GetMonData(&monCopy, MON_DATA_SPECIES), oppSpecies);
    if (didClear)
        EXPECT_EQ(GetMonData(&monCopy, MON_DATA_HELD_ITEM), ITEM_NONE);
    else
        EXPECT_EQ(GetMonData(&monCopy, MON_DATA_HELD_ITEM), oppItem);
    EXPECT_EQ(GetMonData(&gParties[B_TRAINER_PLAYER][0], MON_DATA_SPECIES), origHandSpecies);

    /* Second trade in the same Intermission round is blocked. */
    EXPECT_NE(CustomColosseum_ExecuteNeonTrade(validOppSlot, 1, NULL), CUSTOM_COLOSSEUM_OK);

    ResetColosseumTestEnv();
}

static bool32 IsKantoTrainerPic(enum TrainerPicID pic)
{
    return (pic == TRAINER_PIC_RED
         || pic == TRAINER_PIC_LEAF
         || (pic >= TRAINER_PIC_POKEMON_RANGER_M_FRLG && pic <= TRAINER_PIC_PAINTER_FRLG));
}

static bool32 IsKantoTrainerClass(enum TrainerClassID cls)
{
    return (cls >= TRAINER_CLASS_YOUNGSTER_FRLG && cls <= TRAINER_CLASS_PAINTER_FRLG);
}

TEST("CustomColosseum Kanto presentation resolves per-cup FRLG BGM and FRLG rosters")
{
    u32 cup;
    u32 tier;
    u32 idx;
    const struct CustomColosseumOpponentDef *opening;

    /* Home, Clear Result, and Victory BGM resolve to FRLG tracks. */
    EXPECT_EQ(CustomColosseum_GetHomeBgm(), MUS_RG_TRAINER_TOWER);
    EXPECT_EQ(CustomColosseum_GetClearResultBgm(), MUS_RG_HALL_OF_FAME);
    EXPECT_EQ(CustomColosseum_GetVictoryBgm(FALSE), MUS_RG_VICTORY_TRAINER);
    EXPECT_EQ(CustomColosseum_GetVictoryBgm(TRUE), MUS_RG_VICTORY_GYM_LEADER);

    /* Per-cup intermission & battle BGM checks across all 8 facilities + escalation. */
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_GATE), MUS_RG_GYM);
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_SUNSET), MUS_RG_ROUTE24);
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_FACTORY), MUS_RG_SILPH);
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_CASTLE), MUS_RG_VICTORY_ROAD);
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_STARVIEW), MUS_RG_SEVII_67);
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_REVERSE), MUS_RG_POKE_TOWER);
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_SURVIVAL), MUS_RG_ROCKET_HIDEOUT);
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_NEON), MUS_RG_GAME_CORNER);
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_PRISM), MUS_RG_SEVII_45);
    EXPECT_EQ(CustomColosseum_GetIntermissionBgm(CUSTOM_COLOSSEUM_COUNT), MUS_RG_TRAINER_TOWER);

    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_TRAINER);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_STANDARD, 6, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_GYM_LEADER);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_MASTER, 6, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_CHAMPION);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_STANDARD, 6, 4, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_GYM_LEADER);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_RANK_STANDARD, 6, 11, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_CHAMPION);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_RANK_STANDARD, 2, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_WILD);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_RANK_MASTER, 6, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_LEGEND);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_CASTLE, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_LEGEND);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_MEWTWO);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_REVERSE, CUSTOM_COLOSSEUM_RANK_STANDARD, 6, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_DEOXYS);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_SURVIVAL, CUSTOM_COLOSSEUM_RANK_STANDARD, 6, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_LEGEND);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_NEON, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_DEOXYS);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_NEON, CUSTOM_COLOSSEUM_RANK_MASTER, 6, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_CHAMPION);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_PRISM, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_GYM_LEADER);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_PRISM, CUSTOM_COLOSSEUM_RANK_STANDARD, 6, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_LEGEND);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_PRISM, CUSTOM_COLOSSEUM_RANK_MASTER, 6, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_CHAMPION);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_RANK_MASTER, 6, 4, CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING), MUS_RG_VS_TRAINER);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_RANK_MASTER, 6, 4, CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING), MUS_RG_VS_TRAINER);
    EXPECT_EQ(CustomColosseum_GetBattleBgm(CUSTOM_COLOSSEUM_COUNT, CUSTOM_COLOSSEUM_RANK_STANDARD, 0, 0, CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE), MUS_RG_VS_TRAINER);

    /* Every cup leader, standard/master leader roster, regular pool trainer, and opening opponent uses FRLG graphics/class + <=10-char GBA name. */
    for (cup = 0; cup < CUSTOM_COLOSSEUM_COUNT; cup++)
    {
        const struct CustomColosseumCupDef *cupDef = CustomColosseum_GetCupDef((enum CustomColosseumId)cup);
        const struct CustomColosseumOpponentDef *stdLeader = CustomColosseum_GetLeaderOpponentDefForRank((enum CustomColosseumId)cup, CUSTOM_COLOSSEUM_RANK_STANDARD);
        const struct CustomColosseumOpponentDef *mstLeader = CustomColosseum_GetLeaderOpponentDefForRank((enum CustomColosseumId)cup, CUSTOM_COLOSSEUM_RANK_MASTER);

        EXPECT_NE(cupDef, NULL);
        EXPECT_NE(stdLeader, NULL);
        EXPECT_NE(mstLeader, NULL);
        EXPECT_EQ(IsKantoTrainerPic(cupDef->leaderPic), TRUE);
        EXPECT_EQ(IsKantoTrainerClass(cupDef->leaderClass), TRUE);
        EXPECT_LE(StringLength(cupDef->leaderGbaName), TRAINER_NAME_LENGTH);
        EXPECT_EQ(stdLeader->trainerPic, cupDef->leaderPic);
        EXPECT_EQ(stdLeader->trainerClass, cupDef->leaderClass);
        EXPECT_EQ(mstLeader->trainerPic, cupDef->leaderPic);
        EXPECT_EQ(mstLeader->trainerClass, cupDef->leaderClass);
    }

    for (tier = 0; tier < 3u; tier++)
    {
        for (idx = 0; idx < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; idx++)
        {
            const struct CustomColosseumOpponentDef *opp = CustomColosseum_GetRegularOpponentDef((u8)tier, (u8)idx);
            EXPECT_NE(opp, NULL);
            EXPECT_EQ(IsKantoTrainerPic(opp->trainerPic), TRUE);
            EXPECT_EQ(IsKantoTrainerClass(opp->trainerClass), TRUE);
            EXPECT_LE(StringLength(opp->gbaName), TRAINER_NAME_LENGTH);
        }
    }

    opening = CustomColosseum_GetOpeningOpponentDef();
    EXPECT_NE(opening, NULL);
    EXPECT_EQ(opening->trainerPic, TRAINER_PIC_YOUNGSTER_FRLG);
    EXPECT_EQ(opening->trainerClass, TRAINER_CLASS_YOUNGSTER_FRLG);
    EXPECT_LE(StringLength(opening->gbaName), TRAINER_NAME_LENGTH);

    /* Kanto player back-pic lookup resolves to Red (male) / Leaf (female). */
    EXPECT_EQ(GetPlayerTrainerPic(MALE, VERSION_FIRE_RED), TRAINER_PIC_RED);
    EXPECT_EQ(GetPlayerTrainerPic(FEMALE, VERSION_FIRE_RED), TRAINER_PIC_LEAF);

    /* Battle intro text uses Colosseum trainer gbaName rather than FRLG rival placeholder ("MAY"/"BRENDAN"). */
    {
        static const u8 sFmt[] = _("{B_TRAINER1_CLASS} {B_TRAINER1_NAME}");
        u8 buf[64];
        u32 r;

        ResetColosseumTestEnv();
        CustomColosseum_SetSandboxUnlocked(TRUE);
        gSaveBlock2Ptr->playerGender = MALE;
        gBattleTypeFlags = BATTLE_TYPE_TRAINER;
        TRAINER_BATTLE_PARAM.opponentA = TRAINER_STEVEN;

        /* Gate Battle 7: TRAINER_CLASS_RIVAL_LATE_FRLG -> "RIVAL GREEN" */
        SeedValidHandParty();
        EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        CustomColosseum_BeginBattleContext();
        BattleStringExpandPlaceholders(sFmt, buf, sizeof(buf));
        EXPECT_EQ(StringCompare(buf, COMPOUND_STRING("RIVAL GREEN")), 0);
        CustomColosseum_EndBattleContext();

        /* Starview Battle 7: TRAINER_CLASS_CHAMPION_FRLG -> "CHAMPION RED" */
        EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        CustomColosseum_BeginBattleContext();
        BattleStringExpandPlaceholders(sFmt, buf, sizeof(buf));
        EXPECT_EQ(StringCompare(buf, COMPOUND_STRING("CHAMPION RED")), 0);
        CustomColosseum_EndBattleContext();

        ResetColosseumTestEnv();
    }
}

TEST("CustomColosseum: Gate Standard introductory intensities enforce itemless 0%, berry-capped 50%, and curated 275%")
{
    struct Pokemon oppRoster[PARTY_SIZE];
    u8 oppCount = 0;
    const struct CustomColosseumOpponentDef *r0;
    const struct CustomColosseumOpponentDef *r1;
    const struct CustomColosseumOpponentDef *r2;
    u32 i;
    u32 r0Items = 0;

    ResetColosseumTestEnv();
    SeedValidHandParty();

    /* 0% (step 0): approachable itemless F-tier synthesis with warmup base descriptors on R1..R2. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 0u, NULL), CUSTOM_COLOSSEUM_OK);
    r0 = CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
    EXPECT(r0 != NULL);
    EXPECT_EQ(oppCount, PARTY_SIZE);
    EXPECT_EQ(r0->isLeader, FALSE);
    EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, TRUE);
    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (GetMonData(&oppRoster[i], MON_DATA_HELD_ITEM) != ITEM_NONE)
            r0Items++;
    }
    EXPECT_EQ(r0Items, 0u);
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; i++)
        EXPECT(r0 != CustomColosseum_GetRegularOpponentDef(0, i));
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);

    r1 = CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
    EXPECT(r1 != NULL);
    EXPECT(r1 != r0);
    EXPECT_EQ(r1->isLeader, FALSE);
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; i++)
        EXPECT(r1 != CustomColosseum_GetRegularOpponentDef(0, i));
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);

    r2 = CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
    EXPECT(r2 != NULL);
    EXPECT(r2 != r0);
    EXPECT(r2 != r1);
    {
        bool32 inRegular = FALSE;
        for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; i++)
        {
            if (r2 == CustomColosseum_GetRegularOpponentDef(0, i))
                inRegular = TRUE;
        }
        EXPECT_EQ(inRegular, TRUE);
    }

    /* Gate default 100% (step 4, calibrated E-tier = 2): dynamic roster caps held items to None / Oran / Sitrus Berry. */
    CustomColosseum_AbortRun();
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetRunState()->cauldronLevel, 4u);
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_GATE, 4u), 2u);
    r0 = CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
    EXPECT(r0 != NULL);
    EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, TRUE);
    for (i = 0; i < PARTY_SIZE; i++)
    {
        enum Item it = (enum Item)GetMonData(&oppRoster[i], MON_DATA_HELD_ITEM);
        EXPECT(it == ITEM_NONE || it == ITEM_ORAN_BERRY || it == ITEM_SITRUS_BERRY);
    }

    /* 275% (step 11) routes directly into curated 3-layer competitive pools on Round 1. */
    CustomColosseum_AbortRun();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
    r0 = CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
    EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, FALSE);
    EXPECT_NE(CustomColosseum_GetActiveRosterPoolIndex(), CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
    {
        bool32 inRegular = FALSE;
        for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; i++)
        {
            if (r0 == CustomColosseum_GetRegularOpponentDef(0, i))
                inRegular = TRUE;
        }
        EXPECT_EQ(inRegular, TRUE);
    }

    ResetColosseumTestEnv();
}

TEST("CustomColosseum enforces strict cup entry split and Factory dynamic rental tier matching")
{
    const struct CustomColosseumOpponentDef *opp;
    u32 cup;
    u32 i;
    bool32 inExpectedPool;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();

    /* Factory stays rental-only; all 7 non-Factory cups accept rule-fitting Rentals and reject over-tier Rentals. */
    for (cup = 0; cup < CUSTOM_COLOSSEUM_COUNT; cup++)
    {
        if (cup == CUSTOM_COLOSSEUM_FACTORY)
        {
            EXPECT_EQ(CustomColosseum_StartRun((enum CustomColosseumId)cup, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
                CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL),
                CUSTOM_COLOSSEUM_ERR_RENTAL_REQUIRED);
            EXPECT_EQ(CustomColosseum_IsRentalEligibleForCup(0, (enum CustomColosseumId)cup), TRUE);
            EXPECT_EQ(CustomColosseum_IsRentalEligibleForCup(4, (enum CustomColosseumId)cup), TRUE);
            EXPECT_EQ(CustomColosseum_IsRentalEligibleForCup(5, (enum CustomColosseumId)cup), TRUE);
        }
        else
        {
            const struct CustomColosseumCupDef *def = CustomColosseum_GetCupDef((enum CustomColosseumId)cup);
            /* Standard Rental #1 (restrictedPolicy=NONE) is eligible across every non-Factory cup. */
            EXPECT_EQ(CustomColosseum_IsRentalEligibleForCup(0, (enum CustomColosseumId)cup), TRUE);
            EXPECT_EQ(CustomColosseum_StartRun((enum CustomColosseumId)cup, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
                CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, NULL),
                CUSTOM_COLOSSEUM_OK);
            CustomColosseum_AbortRun();
            /* GS Rental #5 (index 4, MAX_2) is eligible only on MAX_2 / UNLIMITED cups (Castle / Starview). */
            if (def->restrictedPolicy == CUSTOM_RESTRICTED_NONE)
            {
                EXPECT_EQ(CustomColosseum_IsRentalEligibleForCup(4, (enum CustomColosseumId)cup), FALSE);
                EXPECT_EQ(CustomColosseum_StartRun((enum CustomColosseumId)cup, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
                    CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 4, NULL),
                    CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION);
            }
            else
            {
                EXPECT_EQ(CustomColosseum_IsRentalEligibleForCup(4, (enum CustomColosseumId)cup), TRUE);
            }
        }
    }

    /* Factory + GS Rental #5 (index 4): matches GS opponent pool (tier 1), Tera-only, and GS Leader (Lance). */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 4, NULL), CUSTOM_COLOSSEUM_OK);
    opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_GetRunState()->activeGimmickMask, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY);
    inExpectedPool = FALSE;
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; i++)
        if (opp == CustomColosseum_GetRegularOpponentDef(1, (u8)i))
            inExpectedPool = TRUE;
    EXPECT_EQ(inExpectedPool, TRUE);
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(opp, CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_CASTLE, CUSTOM_COLOSSEUM_RANK_STANDARD));
    CustomColosseum_AbortRun();

    /* Factory + Unrestricted Rental #6 (index 5): matches Unrestricted pool (tier 2), All-Gimmicks, and Red. */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 5, NULL), CUSTOM_COLOSSEUM_OK);
    opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_GetRunState()->activeGimmickMask, CUSTOM_COLOSSEUM_GIMMICKS_ALL);
    inExpectedPool = FALSE;
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; i++)
        if (opp == CustomColosseum_GetRegularOpponentDef(2, (u8)i))
            inExpectedPool = TRUE;
    EXPECT_EQ(inExpectedPool, TRUE);
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(opp, CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_RANK_STANDARD));

    ResetColosseumTestEnv();
}

TEST("CustomColosseum tracks persistent selection variety across first run, defeat retry, home reentry, and post-clear rematch")
{
    u8 ctx = 0xFFu;
    u32 seed1 = 0u;
    u32 seed2 = 0u;
    u32 i;
    const struct CustomColosseumCupRecord *rec;

    ResetColosseumTestEnv();
    SeedValidHandParty();

    // Idle state resolves to DETERMINISTIC / 0.
    CustomColosseum_ResolveSelectionVariety(&ctx, &seed1);
    EXPECT_EQ(ctx, CUSTOM_MGBA_AI_SELECT_CTX_DETERMINISTIC);
    EXPECT_EQ(seed1, 0u);

    // 1. Fresh Gate Singles run starts as FIRST_MEETING with a non-zero seed.
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_ResolveSelectionVariety(&ctx, &seed1);
    EXPECT_EQ(ctx, CUSTOM_MGBA_AI_SELECT_CTX_FIRST_MEETING);
    EXPECT(seed1 != 0u);

    // 2. Finalized defeat sets Singles attempts & LAST_LOST without touching Doubles; re-entering Gate Singles resolves as LOSS_RETRY.
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_FinalizePendingDefeat(), CUSTOM_COLOSSEUM_OK);
    rec = CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_GATE);
    EXPECT_EQ(rec->singlesAttempts, 1u);
    EXPECT_EQ(rec->doublesAttempts, 0u);
    EXPECT((rec->flags & CUSTOM_COLOSSEUM_CUP_FLAG_SINGLES_LAST_LOST) != 0u);
    EXPECT((rec->flags & CUSTOM_COLOSSEUM_CUP_FLAG_DOUBLES_LAST_LOST) == 0u);

    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_ResolveSelectionVariety(&ctx, &seed2);
    EXPECT_EQ(ctx, CUSTOM_MGBA_AI_SELECT_CTX_LOSS_RETRY);
    EXPECT(seed2 != 0u);
    EXPECT(seed2 != seed1);

    // 3. Clearing all 7 battles clears LAST_LOST and promotes subsequent Gate Singles runs to REMATCH_VARIETY.
    for (i = 0; i < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    rec = CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_GATE);
    EXPECT_EQ(rec->singlesClears, 1u);
    EXPECT((rec->flags & CUSTOM_COLOSSEUM_CUP_FLAG_SINGLES_LAST_LOST) == 0u);

    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_ResolveSelectionVariety(&ctx, &seed1);
    EXPECT_EQ(ctx, CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY);
    CustomColosseum_AbortRun();

    // 4. Gate Doubles remains an independent FIRST_MEETING until attempted.
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_ResolveSelectionVariety(&ctx, &seed1);
    EXPECT_EQ(ctx, CUSTOM_MGBA_AI_SELECT_CTX_FIRST_MEETING);

    ResetColosseumTestEnv();
}

static bool32 TestUtf8StringsEqual(const char *a, const char *b)
{
    if (a == NULL || b == NULL)
        return a == b;
    while (*a != '\0' && *b != '\0')
    {
        if (*a != *b)
            return FALSE;
        a++;
        b++;
    }
    return (*a == *b);
}

static u32 TestCountSharedNatDex(const struct CustomColosseumOpponentDef *a, const struct CustomColosseumOpponentDef *b)
{
    u32 i;
    u32 j;
    u32 shared = 0u;

    for (i = 0; i < PARTY_SIZE; i++)
    {
        u16 dexA = SpeciesToNationalPokedexNum(a->members[i].species);
        for (j = 0; j < PARTY_SIZE; j++)
        {
            if (dexA == SpeciesToNationalPokedexNum(b->members[j].species))
            {
                shared++;
                break;
            }
        }
    }
    return shared;
}

static void ValidateVariantSetForTier(
    const struct CustomColosseumOpponentDef *base,
    enum CustomColosseumId ruleCup,
    u8 gimmickMask)
{
    const struct CustomColosseumOpponentDef *v1;
    const struct CustomColosseumOpponentDef *v2;
    struct CustomBattleRules rules;
    struct Pokemon party[PARTY_SIZE];
    u32 v;
    u32 m;

    v1 = CustomColosseum_GetOpponentVariantDef(base, 1u);
    v2 = CustomColosseum_GetOpponentVariantDef(base, 2u);
    EXPECT_NE(v1, NULL);
    EXPECT_NE(v2, NULL);
    EXPECT(v1 != base);
    EXPECT(v2 != base);
    EXPECT(v1 != v2);

    /* Distinct Japanese theme names across Pattern A / B / C. */
    EXPECT_EQ(TestUtf8StringsEqual(base->archetypeUtf8, v1->archetypeUtf8), FALSE);
    EXPECT_EQ(TestUtf8StringsEqual(base->archetypeUtf8, v2->archetypeUtf8), FALSE);
    EXPECT_EQ(TestUtf8StringsEqual(v1->archetypeUtf8, v2->archetypeUtf8), FALSE);

    /* Aggressive distinctness: <= 1 overlapping National Dex species across A/B, A/C, B/C. */
    EXPECT_LE(TestCountSharedNatDex(base, v1), 1u);
    EXPECT_LE(TestCountSharedNatDex(base, v2), 1u);
    EXPECT_LE(TestCountSharedNatDex(v1, v2), 1u);

    EXPECT_EQ(CustomColosseum_BuildBattleRules(ruleCup, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, &rules), TRUE);

    for (v = 1u; v <= 2u; v++)
    {
        const struct CustomColosseumOpponentDef *cur = (v == 1u) ? v1 : v2;

        EXPECT_EQ(TestUtf8StringsEqual(cur->nameUtf8, base->nameUtf8), TRUE);
        EXPECT_EQ(cur->trainerClass, base->trainerClass);
        EXPECT_EQ(cur->trainerPic, base->trainerPic);
        EXPECT_EQ(cur->isLeader, base->isLeader);

        /* Validate materialized team under both Champions and Vanilla EV modes. */
        CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_CHAMPIONS);
        memset(party, 0, sizeof(party));
        for (m = 0; m < PARTY_SIZE; m++)
            CustomColosseum_BuildMonFromSpec(&party[m], &cur->members[m], gimmickMask);
        EXPECT_EQ(CustomBattleRules_ValidateParty(party, PARTY_SIZE, &rules, NULL), TRUE);
        VerifyRosterEvBounds(party, PARTY_SIZE, TRUE);

        CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_VANILLA);
        memset(party, 0, sizeof(party));
        for (m = 0; m < PARTY_SIZE; m++)
            CustomColosseum_BuildMonFromSpec(&party[m], &cur->members[m], gimmickMask);
        EXPECT_EQ(CustomBattleRules_ValidateParty(party, PARTY_SIZE, &rules, NULL), TRUE);
        VerifyRosterEvBounds(party, PARTY_SIZE, FALSE);
    }

    CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_CHAMPIONS);
}

TEST("CustomColosseum enforces boss roster policy flags across regular NPCs, fixed bosses, exception bosses, and intro trainers")
{
    u32 tier;
    u32 idx;
    u32 cup;
    u32 rank;
    const struct CustomColosseumOpponentDef *opening;
    const struct CustomColosseumOpponentDef *warmup0;
    const struct CustomColosseumOpponentDef *warmup1;

    ResetColosseumTestEnv();

    EXPECT_EQ(CustomColosseum_OpponentAllowsRosterVariants(NULL), FALSE);
    EXPECT_EQ(CustomColosseum_GetOpponentVariantCount(NULL), 0u);
    EXPECT_EQ(CustomColosseum_GetOpponentVariantDef(NULL, 0u), NULL);
    EXPECT_EQ(CustomColosseum_GetActiveOpponentVariantDef(), NULL);
    EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), 0u);

    /* All 30 regular opponents vary across 3 patterns by default (AUTO && !isLeader). */
    for (tier = 0; tier < 3u; tier++)
    {
        for (idx = 0; idx < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; idx++)
        {
            const struct CustomColosseumOpponentDef *base = CustomColosseum_GetRegularOpponentDef((u8)tier, (u8)idx);

            EXPECT_NE(base, NULL);
            EXPECT_EQ(base->isLeader, FALSE);
            EXPECT_EQ(CustomColosseum_OpponentAllowsRosterVariants(base), TRUE);
            EXPECT_EQ(CustomColosseum_GetOpponentVariantCount(base), CUSTOM_COLOSSEUM_ROSTER_VARIANT_COUNT);
            EXPECT_EQ(CustomColosseum_GetOpponentVariantDef(base, 0u), base);
            EXPECT_NE(CustomColosseum_GetOpponentVariantDef(base, 1u), NULL);
            EXPECT_NE(CustomColosseum_GetOpponentVariantDef(base, 2u), NULL);
            EXPECT_EQ(CustomColosseum_GetOpponentVariantDef(base, 3u), NULL);
        }
    }

    /* All 8 Colosseum Leaders (Standard and Master, including Factory Giovanni and Starview Red) stay strictly FIXED. */
    for (cup = 0; cup < CUSTOM_COLOSSEUM_COUNT; cup++)
    {
        for (rank = 0; rank < CUSTOM_COLOSSEUM_RANK_COUNT; rank++)
        {
            const struct CustomColosseumOpponentDef *leader = CustomColosseum_GetLeaderOpponentDefForRank(
                (enum CustomColosseumId)cup, (enum CustomColosseumRank)rank);

            EXPECT_NE(leader, NULL);
            EXPECT_EQ(leader->isLeader, TRUE);
            EXPECT_NE(leader->rosterPolicy, CUSTOM_COLOSSEUM_ROSTER_VARIANT_POOL);
            EXPECT_EQ(CustomColosseum_OpponentAllowsRosterVariants(leader), FALSE);
            EXPECT_EQ(CustomColosseum_GetOpponentVariantCount(leader), 1u);
            EXPECT_EQ(CustomColosseum_GetOpponentVariantDef(leader, 0u), leader);
            EXPECT_EQ(CustomColosseum_GetOpponentVariantDef(leader, 1u), NULL);
            EXPECT_EQ(CustomColosseum_GetOpponentVariantDef(leader, 2u), NULL);
        }
    }

    /* Opening Exhibition and Gate Warmup challengers are explicitly FIXED despite !isLeader. */
    opening = CustomColosseum_GetOpeningOpponentDef();
    EXPECT_NE(opening, NULL);
    EXPECT_EQ(opening->isLeader, FALSE);
    EXPECT_EQ(opening->rosterPolicy, CUSTOM_COLOSSEUM_ROSTER_FIXED);
    EXPECT_EQ(CustomColosseum_OpponentAllowsRosterVariants(opening), FALSE);
    EXPECT_EQ(CustomColosseum_GetOpponentVariantCount(opening), 1u);
    EXPECT_EQ(CustomColosseum_GetOpponentVariantDef(opening, 1u), NULL);

    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 0u, NULL), CUSTOM_COLOSSEUM_OK);
    warmup0 = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(warmup0->rosterPolicy, CUSTOM_COLOSSEUM_ROSTER_FIXED);
    EXPECT_EQ(CustomColosseum_OpponentAllowsRosterVariants(warmup0), FALSE);
    EXPECT_EQ(CustomColosseum_GetOpponentVariantCount(warmup0), 1u);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    warmup1 = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(warmup1->rosterPolicy, CUSTOM_COLOSSEUM_ROSTER_FIXED);
    EXPECT_EQ(CustomColosseum_OpponentAllowsRosterVariants(warmup1), FALSE);
    EXPECT_EQ(CustomColosseum_GetOpponentVariantCount(warmup1), 1u);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum validates all 68 generated opponent variant rosters under Champions and Vanilla EV rules")
{
    u32 idx;

    ResetColosseumTestEnv();

    for (idx = 0; idx < CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER; idx++)
    {
        ValidateVariantSetForTier(CustomColosseum_GetRegularOpponentDef(0u, (u8)idx),
            CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY);
        ValidateVariantSetForTier(CustomColosseum_GetRegularOpponentDef(1u, (u8)idx),
            CUSTOM_COLOSSEUM_CASTLE, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY);
        ValidateVariantSetForTier(CustomColosseum_GetRegularOpponentDef(2u, (u8)idx),
            CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_GIMMICKS_ALL);
    }

    ResetColosseumTestEnv();
}

TEST("CustomColosseum varies regular rosters across retries and rematches while keeping all 8 bosses fixed")
{
    struct Pokemon rosterA[PARTY_SIZE];
    struct Pokemon rosterB[PARTY_SIZE];
    const struct CustomColosseumOpponentDef *baseOpp;
    const struct CustomColosseumOpponentDef *varOpp;
    enum Species factorySpecies0 = SPECIES_NONE;
    enum Species starviewSpecies0 = SPECIES_NONE;
    u8 count = 0;
    u8 regularMask = 0u;
    u8 fixedBossMask = 0u;
    u8 factoryBossMask = 0u;
    u8 starviewBossMask = 0u;
    u32 runIdx;
    u32 r;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();

    /* 1. Fresh Sunset Singles run (FIRST_MEETING, curated 275% step 11) starts on canonical Pattern A (variant 0) and stays stable on re-prepare. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
    baseOpp = CustomColosseum_PrepareCurrentBattle(rosterA, &count);
    varOpp = CustomColosseum_GetActiveOpponentVariantDef();
    EXPECT_NE(baseOpp, NULL);
    EXPECT_NE(varOpp, NULL);
    EXPECT_EQ(count, PARTY_SIZE);
    EXPECT_NE(CustomColosseum_GetActiveRosterPoolIndex(), CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
    EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), 0u);
    EXPECT_EQ(GetMonData(&rosterA[0], MON_DATA_SPECIES), varOpp->members[0].species);

    /* Calling PrepareCurrentBattle twice on the same round must never re-roll the opponent mid-round. */
    EXPECT_EQ(CustomColosseum_PrepareCurrentBattle(rosterB, &count), baseOpp);
    EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), 0u);
    EXPECT_EQ(GetMonData(&rosterB[0], MON_DATA_SPECIES), GetMonData(&rosterA[0], MON_DATA_SPECIES));

    /* Lose Round 1 and finalize defeat to enter LOSS_RETRY state for Sunset Singles. */
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_FinalizePendingDefeat(), CUSTOM_COLOSSEUM_OK);

    /* 2. Retries across regular Sunset Singles opponents hit all 3 archetypes (0, 1, 2) while keeping base pointer identity. */
    for (runIdx = 0; runIdx < 24u; runIdx++)
    {
        u8 vIdx;
        u16 poolIdx;
        u16 comboMask;

        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        baseOpp = CustomColosseum_PrepareCurrentBattle(rosterA, &count);
        varOpp = CustomColosseum_GetActiveOpponentVariantDef();
        vIdx = CustomColosseum_GetActiveVariantIndex();
        poolIdx = CustomColosseum_GetActiveRosterPoolIndex();
        comboMask = CustomColosseum_GetActiveRosterComboMask();

        EXPECT_NE(baseOpp, NULL);
        EXPECT_NE(varOpp, NULL);
        EXPECT_NE(poolIdx, CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
        EXPECT_LT(vIdx, 6u);
        EXPECT_EQ(GetMonData(&rosterA[0], MON_DATA_SPECIES), varOpp->members[0].species);

        /* Re-preparing the same round keeps the exact same archetype, pool, combo, and species. */
        EXPECT_EQ(CustomColosseum_PrepareCurrentBattle(rosterB, &count), baseOpp);
        EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), vIdx);
        EXPECT_EQ(CustomColosseum_GetActiveRosterPoolIndex(), poolIdx);
        EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), comboMask);
        EXPECT_EQ(GetMonData(&rosterB[0], MON_DATA_SPECIES), varOpp->members[0].species);

        regularMask |= (u8)(1u << vIdx);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
        EXPECT_EQ(CustomColosseum_FinalizePendingDefeat(), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(regularMask & 0x7u, 0x7u);

    /* 3. Fixed boss (Sunset Leader Brock) always stays locked across repeated post-clear rematches. */
    for (runIdx = 0; runIdx < 8u; runIdx++)
    {
        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
        baseOpp = CustomColosseum_PrepareCurrentBattle(rosterA, &count);
        varOpp = CustomColosseum_GetActiveOpponentVariantDef();
        EXPECT_EQ(baseOpp, CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_RANK_STANDARD));
        EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), 0u);
        EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), 0x003Fu);
        EXPECT_EQ(GetMonData(&rosterA[0], MON_DATA_SPECIES), varOpp->members[0].species);
        fixedBossMask |= (u8)(1u << CustomColosseum_GetActiveVariantIndex());
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(fixedBossMask, 0x1u);

    /* 4. Factory Leader Giovanni is unified to strictly FIXED across repeated rematches. */
    for (runIdx = 0; runIdx < 12u; runIdx++)
    {
        u8 vIdx;

        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
        baseOpp = CustomColosseum_PrepareCurrentBattle(rosterA, &count);
        varOpp = CustomColosseum_GetActiveOpponentVariantDef();
        vIdx = CustomColosseum_GetActiveVariantIndex();

        EXPECT_EQ(baseOpp, CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_RANK_STANDARD));
        EXPECT_EQ(vIdx, 0u);
        EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), 0x003Fu);
        EXPECT_EQ(GetMonData(&rosterA[0], MON_DATA_SPECIES), varOpp->members[0].species);
        if (factorySpecies0 == SPECIES_NONE)
            factorySpecies0 = (enum Species)GetMonData(&rosterA[0], MON_DATA_SPECIES);
        else
            EXPECT_EQ((enum Species)GetMonData(&rosterA[0], MON_DATA_SPECIES), factorySpecies0);
        factoryBossMask |= (u8)(1u << vIdx);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(factoryBossMask, 0x1u);

    /* 5. Starview Master Red is unified to strictly FIXED across repeated rematches. */
    for (runIdx = 0; runIdx < 12u; runIdx++)
    {
        u8 vIdx;

        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
        baseOpp = CustomColosseum_PrepareCurrentBattle(rosterA, &count);
        varOpp = CustomColosseum_GetActiveOpponentVariantDef();
        vIdx = CustomColosseum_GetActiveVariantIndex();

        EXPECT_EQ(baseOpp, CustomColosseum_GetLeaderOpponentDefForRank(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_RANK_MASTER));
        EXPECT_EQ(vIdx, 0u);
        EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), 0x003Fu);
        EXPECT_EQ(GetMonData(&rosterA[0], MON_DATA_SPECIES), varOpp->members[0].species);
        if (starviewSpecies0 == SPECIES_NONE)
            starviewSpecies0 = (enum Species)GetMonData(&rosterA[0], MON_DATA_SPECIES);
        else
            EXPECT_EQ((enum Species)GetMonData(&rosterA[0], MON_DATA_SPECIES), starviewSpecies0);
        starviewBossMask |= (u8)(1u << vIdx);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(starviewBossMask, 0x1u);

    ResetColosseumTestEnv();
}

#if CUSTOM_PASSIVE_ABILITY
TEST("CustomColosseum awards passive EXP only to selected own mons, excludes Rentals/Factory/Neon-traded, and enforces opponent Cauldron masks")
{
    static const u8 sPick012[3] = { 0, 1, 2 };
    u32 i;
    enum Species sp0, sp1, sp2, sp3;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    // Keep Sandbox OFF while testing individual EXP unlocking, unlock Starview directly via clear flags.
    CustomColosseum_SetSandboxUnlocked(FALSE);
    CustomPassive_SetEnabled(TRUE);

    // Seed 6 distinct low/mid species in player party (slots 0..2 will be selected, slots 3..5 benched).
    {
        static const enum Species sTeam[PARTY_SIZE] = {
            SPECIES_MAGIKARP, SPECIES_BUTTERFREE, SPECIES_PIKACHU,
            SPECIES_RAICHU, SPECIES_CHARIZARD, SPECIES_GARCHOMP
        };
        for (i = 0; i < PARTY_SIZE; i++)
            MakeTestMon(&gParties[B_TRAINER_PLAYER][i], sTeam[i], ITEM_NONE, 50);
        CalculatePlayerPartyCount();
    }
    sp0 = SPECIES_MAGIKARP;
    sp1 = SPECIES_BUTTERFREE;
    sp2 = SPECIES_PIKACHU;
    sp3 = SPECIES_RAICHU;

    // 1. Gate Colosseum with own Party + 175% (step 7 = passive tier 2): only selected slots 0..2 gain EXP; benched slots 3..5 gain 0.
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_GATE].maxClearedIntensityPacked = 7u; /* step 6 cleared -> unlocks step 7 */
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_FACTORY].maxClearedIntensityPacked = 7u;
    {
        struct Pokemon oppSlice[PARTY_SIZE];
        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 7u, NULL), CUSTOM_COLOSSEUM_OK);
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        // 175% (step 7) opponent mask must be non-zero on Battle 1.
        EXPECT_NE(CustomColosseum_GetRunState()->oppPassiveEligibleMask, 0u);
        CustomColosseum_RecordSelectedSlots(sPick012, 3);
        EXPECT_EQ(CustomColosseum_BuildOpponentBattleSlice(oppSlice, 3), 3u);
        CustomColosseum_BeginBattleContext();
        EXPECT_EQ(CustomPassive_IsBattleOppMaskEnforced(), TRUE);
        EXPECT_NE(CustomPassive_GetBattleOppEligibleMask(), 0u);
        CustomColosseum_EndBattleContext();
    }

    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomPassive_IsBattleOppMaskEnforced(), FALSE);
    EXPECT_GT(CustomColosseum_GetRunState()->lastBattlePassiveExpGained, 0u);
    EXPECT_EQ(CustomPassive_GetSpeciesExp(sp0), CustomColosseum_GetRunState()->lastBattlePassiveExpGained);
    EXPECT_EQ(CustomPassive_GetSpeciesExp(sp1), CustomColosseum_GetRunState()->lastBattlePassiveExpGained);
    EXPECT_EQ(CustomPassive_GetSpeciesExp(sp2), CustomColosseum_GetRunState()->lastBattlePassiveExpGained);
    EXPECT_EQ(CustomPassive_GetSpeciesExp(sp3), 0u); /* Benched slot 3 never receives EXP */

    // Magikarp (tier F, req=4) unlocks immediately under low-cost vs Gate 175% gain -> HPTF toast fired.
    if (CustomPassive_IsSpeciesUnlocked(sp0))
    {
        EXPECT_GE(CustomColosseum_GetRunState()->lastBattlePassiveUnlockedCount, 1u);
#if CUSTOM_MGBA_EXT
        EXPECT_EQ(CustomMgbaExt_GetLastQuestToastPacket()->categories[0], CUSTOM_MGBA_TOAST_CAT_PASSIVE_UNLOCK);
        EXPECT_EQ(CustomMgbaExt_GetLastQuestToastPacket()->rewardBp[0], (u16)sp0);
#endif
    }
    CustomColosseum_AbortRun();

    // 2. Gate Colosseum with Rental #1: succeeds, awards 0 passive EXP even on win.
    {
        u8 expBefore = CustomPassive_GetSpeciesExp(CustomColosseum_GetRentalDef(0)->members[0].species);
        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 7u, NULL), CUSTOM_COLOSSEUM_OK);
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        CustomColosseum_RecordSelectedSlots(sPick012, 3);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        EXPECT_EQ(CustomColosseum_GetRunState()->lastBattlePassiveExpGained, 0u);
        EXPECT_EQ(CustomPassive_GetSpeciesExp(CustomColosseum_GetRentalDef(0)->members[0].species), expBefore);
        CustomColosseum_AbortRun();
    }

    // 3. Factory Colosseum: awards 0 passive EXP even on win.
    {
        u8 expBefore = CustomPassive_GetSpeciesExp(CustomColosseum_GetRentalDef(0)->members[0].species);
        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_FACTORY, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 7u, NULL), CUSTOM_COLOSSEUM_OK);
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        CustomColosseum_RecordSelectedSlots(sPick012, 3);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        EXPECT_EQ(CustomColosseum_GetRunState()->lastBattlePassiveExpGained, 0u);
        EXPECT_EQ(CustomPassive_GetSpeciesExp(CustomColosseum_GetRentalDef(0)->members[0].species), expBefore);
        CustomColosseum_AbortRun();
    }

    // 4. Starview Master Leader at Cauldron Lv.0: ALL 6 opponent slots passive-eligible!
    gSaveBlock3Ptr->custom.colosseum.unlockFlags |= CUSTOM_COLOSSEUM_UNLOCK_PASS_STARVIEW;
    gSaveBlock3Ptr->custom.colosseum.cups[CUSTOM_COLOSSEUM_STARVIEW].doublesClearRank = 1u;
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_STARVIEW, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 0, NULL), CUSTOM_COLOSSEUM_OK);
    for (i = 0; i < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_GetRunState()->oppPassiveEligibleMask, 0u);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_GetRunState()->oppPassiveEligibleMask, 0x3Fu);
    CustomColosseum_AbortRun();

    ResetColosseumTestEnv();
}
#endif

TEST("CustomColosseum Plan B Vanilla EV conversion preserves primary 252 EVs across specs and all 8 rentals")
{
    static const struct CustomColosseumMonSpec sFastSpecialSpec = {
        .species = SPECIES_FLUTTER_MANE,
        .heldItem = ITEM_FOCUS_SASH,
        .abilitySlot = 0,
        .nature = NATURE_TIMID,
        .teraType = TYPE_FAIRY,
        .ivSpeedZero = FALSE,
        .dynamaxLevel = 0,
        .gmaxFactor = FALSE,
        .isShiny = FALSE,
        .points = { 2, 0, 0, 32, 0, 32 },
        .moves = { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT },
    };
    struct Pokemon mon;
    struct Pokemon rentalParty[PARTY_SIZE];
    u32 r;
    u32 m;

    ResetColosseumTestEnv();
    CustomStateEditor_SetEvMode(CUSTOM_EV_MODE_VANILLA);

    // {2,0,0,32,0,32} must allocate SpA=252 and Spe=252 first, trimming HP to 6 (total 510).
    CustomColosseum_BuildMonFromSpec(&mon, &sFastSpecialSpec, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_SPATK_EV), 252u);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_SPEED_EV), 252u);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_HP_EV), 6u);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_ATK_EV), 0u);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DEF_EV), 0u);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_SPDEF_EV), 0u);

    // Every 32-point primary investment across all 8 curated rentals must reach 252 EV under Vanilla mode.
    for (r = 0; r < CUSTOM_COLOSSEUM_RENTAL_COUNT; r++)
    {
        const struct CustomColosseumRentalDef *rental = CustomColosseum_GetRentalDef((u8)r);

        EXPECT_EQ(CustomColosseum_BuildRentalTeam((u8)r, CUSTOM_COLOSSEUM_GIMMICKS_ALL, rentalParty), PARTY_SIZE);
        for (m = 0; m < PARTY_SIZE; m++)
        {
            u32 evs[6] = {
                GetMonData(&rentalParty[m], MON_DATA_HP_EV),
                GetMonData(&rentalParty[m], MON_DATA_ATK_EV),
                GetMonData(&rentalParty[m], MON_DATA_DEF_EV),
                GetMonData(&rentalParty[m], MON_DATA_SPATK_EV),
                GetMonData(&rentalParty[m], MON_DATA_SPDEF_EV),
                GetMonData(&rentalParty[m], MON_DATA_SPEED_EV),
            };
            u32 sum = evs[0] + evs[1] + evs[2] + evs[3] + evs[4] + evs[5];
            u32 s;

            EXPECT_LE(sum, MAX_TOTAL_EVS);
            for (s = 0; s < 6u; s++)
            {
                if (rental->members[m].points[s] == 32u)
                    EXPECT_EQ(evs[s], 252u);
            }
        }
    }

    ResetColosseumTestEnv();
}

TEST("CustomColosseum Priority 3 Doubles synthesizes unique trainers, clauses, retry variation, fixed leaders, and overlays")
{
    static const enum CustomColosseumId sPriorityCups[3] = {
        CUSTOM_COLOSSEUM_GATE,
        CUSTOM_COLOSSEUM_SUNSET,
        CUSTOM_COLOSSEUM_REVERSE,
    };
    struct Pokemon rosterA[PARTY_SIZE];
    struct Pokemon rosterB[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult ruleRes;
    u8 oppCount = 0;
    u32 c;
    u32 r;
    u32 prev;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();

    // 1. All 3 Priority Doubles cups at curated 275% (step 11): 6 distinct trainers in R1..6, valid clauses, fixed R7 Leaders.
    for (c = 0; c < ARRAY_COUNT(sPriorityCups); c++)
    {
        enum CustomColosseumId cupId = sPriorityCups[c];
        const char *seenNames[CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP];

        EXPECT_EQ(CustomColosseum_BuildBattleRules(cupId, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, &rules), TRUE);
        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(cupId, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);

        for (r = 0; r < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; r++)
        {
            const struct CustomColosseumOpponentDef *baseOpp = CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
            const struct CustomColosseumOpponentDef *activeOpp = CustomColosseum_GetActiveOpponentVariantDef();
            u16 poolIdx = CustomColosseum_GetActiveRosterPoolIndex();
            u16 comboMask = CustomColosseum_GetActiveRosterComboMask();

            EXPECT_NE(baseOpp, NULL);
            EXPECT_NE(activeOpp, NULL);
            EXPECT_EQ(oppCount, PARTY_SIZE);
            EXPECT_NE(poolIdx, CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
            EXPECT_NE(comboMask, 0u);
            EXPECT_EQ(CustomBattleRules_ValidateParty(rosterA, PARTY_SIZE, &rules, &ruleRes), TRUE);
            EXPECT_EQ(ruleRes.violation, CUSTOM_RULE_OK);

            // Idempotency: re-preparing the same round must yield identical pool, combo, and species.
            EXPECT_EQ(CustomColosseum_PrepareCurrentBattle(rosterB, &oppCount), baseOpp);
            EXPECT_EQ(CustomColosseum_GetActiveRosterPoolIndex(), poolIdx);
            EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), comboMask);
            EXPECT_EQ(GetMonData(&rosterB[0], MON_DATA_SPECIES), GetMonData(&rosterA[0], MON_DATA_SPECIES));

            if (r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP)
            {
                EXPECT_EQ(activeOpp->isLeader, FALSE);
                for (prev = 0; prev < r; prev++)
                    EXPECT(strcmp(seenNames[prev], activeOpp->nameUtf8) != 0);
                seenNames[r] = activeOpp->nameUtf8;
            }
            else
            {
                EXPECT_EQ(activeOpp->isLeader, TRUE);
                EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), 0u);
            }

            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
    }

    // 2. Retries/rematches rotate archetypes & combos for Sunset Doubles regular trainers while keeping Leader Brock fixed.
    {
        u16 firstCombo = 0u;
        u8 variantMask = 0u;
        bool32 sawDistinctCombo = FALSE;
        enum Species leaderSpecies0 = SPECIES_NONE;
        u32 runIdx;

        for (runIdx = 0; runIdx < 18u; runIdx++)
        {
            u16 comboMask;
            u8 vIdx;

            EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
                CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
            CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
            comboMask = CustomColosseum_GetActiveRosterComboMask();
            vIdx = CustomColosseum_GetActiveVariantIndex();
            variantMask |= (u8)(1u << vIdx);
            if (runIdx == 0u)
                firstCombo = comboMask;
            else if (comboMask != firstCombo)
                sawDistinctCombo = TRUE;

            if (runIdx < 4u)
            {
                for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
                {
                    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
                    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
                }
                CustomColosseum_PrepareCurrentBattle(rosterB, &oppCount);
                EXPECT_EQ(CustomColosseum_GetActiveOpponentVariantDef()->isLeader, TRUE);
                EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), 0x003Fu);
                if (leaderSpecies0 == SPECIES_NONE)
                    leaderSpecies0 = (enum Species)GetMonData(&rosterB[0], MON_DATA_SPECIES);
                else
                    EXPECT_EQ((enum Species)GetMonData(&rosterB[0], MON_DATA_SPECIES), leaderSpecies0);
                EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
            }
            else
            {
                EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
                EXPECT_EQ(CustomColosseum_FinalizePendingDefeat(), CUSTOM_COLOSSEUM_OK);
            }
        }
        EXPECT_EQ(variantMask & 0x07u, 0x07u);
        EXPECT_EQ(sawDistinctCombo, TRUE);
    }

    // 3. Conditional overlays on Reverse Standard Leader (Sabrina's Regice slot 3):
    //    Base -> BAL_ABILITY (abilitySlot 1: Filter) -> BONUS (Freeze-Dry + Recover).
    {
        const struct CustomColosseumOpponentDef *sabrinaBase;
        const struct CustomColosseumOpponentDef *sabrinaBal;
        const struct CustomColosseumOpponentDef *sabrinaBonus;

        CustomBalance_SetBalanceModeEnabled(FALSE);
        CustomBalance_SetBonusMovesEnabled(FALSE);
        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_REVERSE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }

        // Base (Balance OFF, Bonus OFF): Regice uses abilitySlot 0 and standard moves.
        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        sabrinaBase = CustomColosseum_GetActiveOpponentVariantDef();
        EXPECT_EQ(sabrinaBase->members[3].species, SPECIES_REGICE);
        EXPECT_EQ(sabrinaBase->members[3].abilitySlot, 0u);
        EXPECT_NE(GetMonData(&rosterA[3], MON_DATA_MOVE2), MOVE_RECOVER);

        // Enable BAL_ABILITY: Regice switches to abilitySlot 1 (Filter).
        CustomBalance_SetAbilitiesEnabled(TRUE);
        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        sabrinaBal = CustomColosseum_GetActiveOpponentVariantDef();
        EXPECT_EQ(sabrinaBal->members[3].species, SPECIES_REGICE);
        EXPECT_EQ(sabrinaBal->members[3].abilitySlot, 1u);
        EXPECT_NE(GetMonData(&rosterA[3], MON_DATA_MOVE2), MOVE_RECOVER);

        // Also enable BONUS: Regice gains Freeze-Dry + Recover while keeping Filter.
        CustomBalance_SetBonusMovesEnabled(TRUE);
        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        sabrinaBonus = CustomColosseum_GetActiveOpponentVariantDef();
        EXPECT_EQ(sabrinaBonus->members[3].abilitySlot, 1u);
        EXPECT_EQ(GetMonData(&rosterA[3], MON_DATA_MOVE1), MOVE_FREEZE_DRY);
        EXPECT_EQ(GetMonData(&rosterA[3], MON_DATA_MOVE2), MOVE_RECOVER);
        CustomColosseum_AbortRun();
    }

#if CUSTOM_PASSIVE_ABILITY
    // 4. Mode-exclusive PASSIVE&CAULDRON>=3 pool & Pass-2 PASSIVE_SLOT_ACTIVE overlay on Gate Doubles Early Misty.
    {
        bool32 sawPassiveSpecialPool = FALSE;
        bool32 sawPass2BasculinOverlay = FALSE;
        u32 tries;

        // First verify PASSIVE&CAULDRON>=3 (300%, step 12) unlocks Misty's mode-exclusive Drizzle Basculin pool on Sunset (Tera-only).
        ResetColosseumTestEnv();
        CustomColosseum_SetSandboxUnlocked(TRUE);
        SeedValidHandParty();
        CustomPassive_SetEnabled(TRUE);
        for (tries = 0; tries < 24u && !sawPassiveSpecialPool; tries++)
        {
            EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
                CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 12u, NULL), CUSTOM_COLOSSEUM_OK);
            for (r = 0; r < 3u; r++)
            {
                const struct CustomColosseumOpponentDef *activeOpp;

                CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
                activeOpp = CustomColosseum_GetActiveOpponentVariantDef();
                if (activeOpp->trainerClass != TRAINER_CLASS_LEADER_FRLG
                 && activeOpp->members[0].species == SPECIES_BASCULIN_RED_STRIPED)
                {
                    sawPassiveSpecialPool = TRUE;
                    break;
                }
                EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
            }
            CustomColosseum_AbortRun();
        }
        EXPECT_EQ(sawPassiveSpecialPool, TRUE);

        // Next verify Pass-2 PASSIVE_SLOT_ACTIVE overlay on gate_d_early_misty_a (Sunset 275% step 11 keeps R1..3 in GATE_STD, FIRST_MEETING -> archetype 0).
        for (tries = 0; tries < 24u && !sawPass2BasculinOverlay; tries++)
        {
            ResetColosseumTestEnv();
            CustomColosseum_SetSandboxUnlocked(TRUE);
            SeedValidHandParty();
            CustomPassive_SetEnabled(TRUE);
            EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
                CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
            for (r = 0; r < 3u; r++)
            {
                const struct CustomColosseumOpponentDef *activeOpp;

                CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
                activeOpp = CustomColosseum_GetActiveOpponentVariantDef();
                if (activeOpp->trainerClass != TRAINER_CLASS_LEADER_FRLG
                 && activeOpp->members[1].species == SPECIES_BASCULIN_RED_STRIPED
                 && (CustomColosseum_GetRunState()->oppPassiveEligibleMask & (1u << 1)) != 0u)
                {
                    // Pass 2 fired: Basculin swapped from Choice Band -> Mystic Water + Protect!
                    EXPECT_EQ(GetMonData(&rosterA[1], MON_DATA_HELD_ITEM), ITEM_MYSTIC_WATER);
                    EXPECT_EQ(GetMonData(&rosterA[1], MON_DATA_MOVE4), MOVE_PROTECT);

                    // Turning Passive OFF and re-preparing reverts cleanly to Pass 1 Choice Band set!
                    CustomPassive_SetEnabled(FALSE);
                    CustomColosseum_PrepareCurrentBattle(rosterB, &oppCount);
                    EXPECT_EQ(GetMonData(&rosterB[1], MON_DATA_HELD_ITEM), ITEM_CHOICE_BAND);
                    EXPECT_EQ(GetMonData(&rosterB[1], MON_DATA_MOVE4), MOVE_FLIP_TURN);
                    sawPass2BasculinOverlay = TRUE;
                    break;
                }
                EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
            }
            CustomColosseum_AbortRun();
        }
        EXPECT_EQ(sawPass2BasculinOverlay, TRUE);
    }
#endif

    ResetColosseumTestEnv();
}

TEST("CustomColosseum Phase 4 covers all 8 cups in Singles and Doubles, Factory tier routing, clauses, and Pass-2 overlays")
{
    struct Pokemon rosterA[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult ruleRes;
    u8 oppCount = 0;
    u32 cup;
    u32 fmt;
    u32 r;
    u32 prev;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();

    // 1. All 8 Colosseums x BOTH Singles and Doubles (16 runs): synthesized pools, unique trainers, valid rules, fixed R7 leaders.
    for (cup = 0; cup < CUSTOM_COLOSSEUM_COUNT; cup++)
    {
        for (fmt = 0; fmt < CUSTOM_COLOSSEUM_FORMAT_COUNT; fmt++)
        {
            const char *seenNames[CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP];
            enum CustomColosseumEntrySource entrySrc = (cup == CUSTOM_COLOSSEUM_FACTORY)
                ? CUSTOM_COLOSSEUM_ENTRY_RENTAL
                : CUSTOM_COLOSSEUM_ENTRY_PARTY;

            EXPECT_EQ(CustomColosseum_BuildBattleRules((enum CustomColosseumId)cup, (enum CustomColosseumFormat)fmt, &rules), TRUE);
            EXPECT_EQ(CustomColosseum_StartRunWithCauldron((enum CustomColosseumId)cup, (enum CustomColosseumFormat)fmt,
                CUSTOM_COLOSSEUM_RANK_STANDARD, entrySrc, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);

            for (r = 0; r < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; r++)
            {
                const struct CustomColosseumOpponentDef *baseOpp = CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
                const struct CustomColosseumOpponentDef *activeOpp = CustomColosseum_GetActiveOpponentVariantDef();
                u16 poolIdx = CustomColosseum_GetActiveRosterPoolIndex();
                u16 comboMask = CustomColosseum_GetActiveRosterComboMask();

                EXPECT_NE(baseOpp, NULL);
                EXPECT_NE(activeOpp, NULL);
                EXPECT_EQ(oppCount, PARTY_SIZE);
                EXPECT_NE(poolIdx, CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
                EXPECT_NE(comboMask, 0u);
                EXPECT_EQ(CustomBattleRules_ValidateParty(rosterA, PARTY_SIZE, &rules, &ruleRes), TRUE);
                EXPECT_EQ(ruleRes.violation, CUSTOM_RULE_OK);

                if (r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP)
                {
                    EXPECT_EQ(activeOpp->isLeader, FALSE);
                    for (prev = 0; prev < r; prev++)
                        EXPECT(strcmp(seenNames[prev], activeOpp->nameUtf8) != 0);
                    seenNames[r] = activeOpp->nameUtf8;
                }
                else
                {
                    EXPECT_EQ(activeOpp->isLeader, TRUE);
                    EXPECT_EQ(comboMask, 0x003Fu);
                    EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), 0u);
                }

                EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
            }
        }
    }

    // 2. Factory dynamic Rental tier routing in BOTH Singles & Doubles (Rental 0 -> Giovanni, Rental 4 -> Castle Lance, Rental 5 -> Starview Red).
    for (fmt = 0; fmt < CUSTOM_COLOSSEUM_FORMAT_COUNT; fmt++)
    {
        static const u8 sTierRentals[3] = { 0u, 4u, 5u };
        static const enum CustomColosseumId sExpectedLeaderCup[3] = {
            CUSTOM_COLOSSEUM_FACTORY,
            CUSTOM_COLOSSEUM_CASTLE,
            CUSTOM_COLOSSEUM_STARVIEW,
        };
        u32 t;

        for (t = 0; t < 3u; t++)
        {
            const struct CustomColosseumOpponentDef *baseOpp;
            const struct CustomColosseumOpponentDef *activeOpp;

            EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_FACTORY, (enum CustomColosseumFormat)fmt,
                CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, sTierRentals[t], 11u, NULL), CUSTOM_COLOSSEUM_OK);
            EXPECT_EQ(CustomColosseum_BuildBattleRules(sExpectedLeaderCup[t], (enum CustomColosseumFormat)fmt, &rules), TRUE);

            // Round 1 regular pool synthesizes and obeys target tier rules.
            CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
            EXPECT_NE(CustomColosseum_GetActiveRosterPoolIndex(), CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
            EXPECT_EQ(CustomBattleRules_ValidateParty(rosterA, PARTY_SIZE, &rules, &ruleRes), TRUE);

            for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
            {
                CustomColosseum_PrepareCurrentBattle(NULL, NULL);
                EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
            }
            baseOpp = CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
            activeOpp = CustomColosseum_GetActiveOpponentVariantDef();
            EXPECT_EQ(baseOpp, CustomColosseum_GetLeaderOpponentDefForRank(sExpectedLeaderCup[t], CUSTOM_COLOSSEUM_RANK_STANDARD));
            EXPECT_NE(CustomColosseum_GetActiveRosterPoolIndex(), CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
            EXPECT_EQ(activeOpp->isLeader, TRUE);
            EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), 0x003Fu);
            EXPECT_EQ(CustomBattleRules_ValidateParty(rosterA, PARTY_SIZE, &rules, &ruleRes), TRUE);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
    }

    // 3. Reverse Singles Standard Leader (Sabrina Regice slot 3): BAL_ABILITY -> Filter, BONUS -> Covert Cloak + Freeze-Dry + Recover.
    {
        const struct CustomColosseumOpponentDef *sabrina;

        CustomBalance_SetBalanceModeEnabled(FALSE);
        CustomBalance_SetBonusMovesEnabled(FALSE);
        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_REVERSE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }

        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        sabrina = CustomColosseum_GetActiveOpponentVariantDef();
        EXPECT_EQ(sabrina->members[3].species, SPECIES_REGICE);
        EXPECT_EQ(sabrina->members[3].abilitySlot, 0u);
        EXPECT_EQ(GetMonData(&rosterA[3], MON_DATA_HELD_ITEM), ITEM_ASSAULT_VEST);

        CustomBalance_SetAbilitiesEnabled(TRUE);
        CustomBalance_SetBonusMovesEnabled(TRUE);
        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        sabrina = CustomColosseum_GetActiveOpponentVariantDef();
        EXPECT_EQ(sabrina->members[3].abilitySlot, 1u);
        EXPECT_EQ(GetMonData(&rosterA[3], MON_DATA_HELD_ITEM), ITEM_COVERT_CLOAK);
        EXPECT_EQ(GetMonData(&rosterA[3], MON_DATA_MOVE1), MOVE_FREEZE_DRY);
        EXPECT_EQ(GetMonData(&rosterA[3], MON_DATA_MOVE2), MOVE_RECOVER);
        CustomColosseum_AbortRun();
        CustomBalance_SetBalanceModeEnabled(FALSE);
        CustomBalance_SetBonusMovesEnabled(FALSE);
    }

#if CUSTOM_PASSIVE_ABILITY
    // 4. Starview Master Red (Doubles & Singles) at curated 275% (step 11): 6-slot Passive ON triggers Pass-2 Scorching Sands overlay on Charizard [4].
    for (fmt = 0; fmt < CUSTOM_COLOSSEUM_FORMAT_COUNT; fmt++)
    {
        CustomPassive_SetEnabled(TRUE);
        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_STARVIEW, (enum CustomColosseumFormat)fmt,
            CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }

        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        EXPECT_EQ(CustomColosseum_GetRunState()->oppPassiveEligibleMask, 0x3Fu);
        EXPECT_EQ(GetMonData(&rosterA[4], MON_DATA_SPECIES), SPECIES_CHARIZARD);
        EXPECT_EQ(GetMonData(&rosterA[4], MON_DATA_MOVE3), MOVE_SCORCHING_SANDS);

        // Turning Passive OFF reverts Charizard cleanly to its non-passive moveset.
        CustomPassive_SetEnabled(FALSE);
        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        EXPECT_EQ(CustomColosseum_GetRunState()->oppPassiveEligibleMask, 0u);
        EXPECT_NE(GetMonData(&rosterA[4], MON_DATA_MOVE3), MOVE_SCORCHING_SANDS);
        CustomColosseum_AbortRun();
    }
#endif

    ResetColosseumTestEnv();
}

TEST("CustomColosseum weighted set_id selection varies across fresh saves while preserving Item Clause, idempotency, and fixed bosses")
{
    struct Pokemon rosterA[PARTY_SIZE];
    struct Pokemon rosterB[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult ruleRes;
    u16 firstSetIds[PARTY_SIZE];
    u16 leaderSetIds[PARTY_SIZE];
    bool32 sawDistinctFreshSet = FALSE;
    u8 oppCount = 0;
    u32 runIdx;
    u32 r;
    u32 p;

    // 1. Simulate 24 completely wiped fresh-save runs (FIRST_MEETING every time) in Castle Master Doubles.
    //    Archetype stays canonical Pattern A (0), yet weighted set_id selection must still vary builds
    //    while obeying Item Clause and staying strictly idempotent on repeated PrepareCurrentBattle calls.
    EXPECT_EQ(CustomColosseum_BuildBattleRules(CUSTOM_COLOSSEUM_CASTLE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, &rules), TRUE);
    for (runIdx = 0; runIdx < 24u; runIdx++)
    {
        u32 runSeed;
        u16 runSetIds[PARTY_SIZE];

        ResetColosseumTestEnv();
        CustomColosseum_SetSandboxUnlocked(TRUE);
        SeedValidHandParty();
        // Vary trainer ID as a fresh New Game does on every save wipe.
        gSaveBlock2Ptr->playerTrainerId[0] = (u8)(0x11u + runIdx * 7u);
        gSaveBlock2Ptr->playerTrainerId[1] = (u8)(0x37u + runIdx * 13u);

        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_CASTLE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        runSeed = CustomColosseum_GetRunRosterSeed();
        EXPECT_NE(runSeed, 0u);

        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        EXPECT_EQ(oppCount, PARTY_SIZE);
        EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), 0u);
        EXPECT_EQ(CustomBattleRules_ValidateParty(rosterA, PARTY_SIZE, &rules, &ruleRes), TRUE);
        EXPECT_EQ(ruleRes.violation, CUSTOM_RULE_OK);

        for (p = 0; p < PARTY_SIZE; p++)
        {
            runSetIds[p] = CustomColosseum_GetActiveRosterSetId((u8)p);
            EXPECT_NE(runSetIds[p], CUSTOM_COLOSSEUM_ROSTER_SET_NONE);
        }

        // Mid-round idempotency: re-preparing the same round must produce identical setIds, items, and moves.
        CustomColosseum_PrepareCurrentBattle(rosterB, &oppCount);
        EXPECT_EQ(CustomColosseum_GetRunRosterSeed(), runSeed);
        for (p = 0; p < PARTY_SIZE; p++)
        {
            EXPECT_EQ(CustomColosseum_GetActiveRosterSetId((u8)p), runSetIds[p]);
            EXPECT_EQ(GetMonData(&rosterB[p], MON_DATA_SPECIES), GetMonData(&rosterA[p], MON_DATA_SPECIES));
            EXPECT_EQ(GetMonData(&rosterB[p], MON_DATA_HELD_ITEM), GetMonData(&rosterA[p], MON_DATA_HELD_ITEM));
            EXPECT_EQ(GetMonData(&rosterB[p], MON_DATA_MOVE1), GetMonData(&rosterA[p], MON_DATA_MOVE1));
            EXPECT_EQ(GetMonData(&rosterB[p], MON_DATA_MOVE4), GetMonData(&rosterA[p], MON_DATA_MOVE4));
        }

        if (runIdx == 0u)
        {
            memcpy(firstSetIds, runSetIds, sizeof(firstSetIds));
        }
        else
        {
            for (p = 0; p < PARTY_SIZE; p++)
            {
                if (runSetIds[p] != firstSetIds[p])
                {
                    sawDistinctFreshSet = TRUE;
                    break;
                }
            }
        }
    }
    EXPECT_EQ(sawDistinctFreshSet, TRUE);

    // 2. Fixed Battle 7 Leader (Gate Standard Green) stays 100% identical across fresh saves.
    for (runIdx = 0; runIdx < 6u; runIdx++)
    {
        ResetColosseumTestEnv();
        CustomColosseum_SetSandboxUnlocked(TRUE);
        SeedValidHandParty();
        gSaveBlock2Ptr->playerTrainerId[0] = (u8)(0x55u + runIdx * 11u);

        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
        {
            CustomColosseum_PrepareCurrentBattle(NULL, NULL);
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        EXPECT_EQ(CustomColosseum_GetActiveOpponentVariantDef()->isLeader, TRUE);
        for (p = 0; p < PARTY_SIZE; p++)
        {
            u16 sid = CustomColosseum_GetActiveRosterSetId((u8)p);

            EXPECT_NE(sid, CUSTOM_COLOSSEUM_ROSTER_SET_NONE);
            if (runIdx == 0u)
                leaderSetIds[p] = sid;
            else
                EXPECT_EQ(sid, leaderSetIds[p]);
        }
    }

    ResetColosseumTestEnv();
}

TEST("CustomColosseum 25-percent intensity scale enforces progressive unlocks, 0-percent breakthrough, rank windows, and spillback")
{
    struct Pokemon rosterA[PARTY_SIZE];
    struct Pokemon rosterB[PARTY_SIZE];
    u8 oppCount = 0;
    u8 minQ = 0;
    u8 maxQ = 0;
    u8 clearedStep = 0xFFu;
    u32 r;
    u32 i;
    u32 j;

    ResetColosseumTestEnv();
    SeedValidHandParty();
    SetMoney(&gSaveBlock1Ptr->money, 0);

    /* 1. Verify unified 100% default intensity across all cups, cup-calibrated rank tiers, and spillback math. */
    EXPECT_EQ(CustomColosseum_GetDefaultIntensityStep(CUSTOM_COLOSSEUM_GATE), 4u);     /* 100% (E-..E+) */
    EXPECT_EQ(CustomColosseum_GetDefaultIntensityStep(CUSTOM_COLOSSEUM_SUNSET), 4u);   /* 100% (D-..D+) */
    EXPECT_EQ(CustomColosseum_GetDefaultIntensityStep(CUSTOM_COLOSSEUM_FACTORY), 4u);  /* 100% (C-..C+) */
    EXPECT_EQ(CustomColosseum_GetDefaultIntensityStep(CUSTOM_COLOSSEUM_CASTLE), 4u);   /* 100% (B+..A-) */
    EXPECT_EQ(CustomColosseum_GetDefaultIntensityStep(CUSTOM_COLOSSEUM_STARVIEW), 4u); /* 100% (A-..A+) */
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_GATE, 0u), 0u);
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_GATE, 4u), 2u);
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_SUNSET, 4u), 4u);
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_FACTORY, 4u), 6u);
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_CASTLE, 4u), 9u);
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_STARVIEW, 4u), 10u);
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_STARVIEW, 5u), 11u);
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_GATE, 11u), 11u);
    EXPECT_EQ(CustomColosseum_GetCupIntensityRankTier(CUSTOM_COLOSSEUM_GATE, 14u), 14u);
    EXPECT_EQ(CustomColosseum_GetCupDef(CUSTOM_COLOSSEUM_GATE)->allowedGimmickMask, CUSTOM_COLOSSEUM_GIMMICKS_NONE);
    EXPECT_EQ(CustomColosseum_GetCupDef(CUSTOM_COLOSSEUM_SUNSET)->allowedGimmickMask, CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY);

    for (i = 0; i <= CUSTOM_COLOSSEUM_CAULDRON_MAX; i++)
    {
        EXPECT_EQ(CustomColosseum_GetCauldronMultiplierQuarter((u8)i), i);
        CustomColosseum_GetIntensityRankWindow((u8)i, &minQ, &maxQ);
        EXPECT_GE(minQ, 1u);
        EXPECT_LE(minQ, maxQ);
        EXPECT_LE(maxQ, 40u);
        EXPECT_NE(CustomColosseum_GetIntensityRankRangeUtf8((u8)i), NULL);
    }

    EXPECT_EQ(CustomColosseum_ComputeSpilledIntensityStep(14u), 12u);
    EXPECT_EQ(CustomColosseum_ComputeSpilledIntensityStep(10u), 8u);
    EXPECT_EQ(CustomColosseum_ComputeSpilledIntensityStep(4u), 2u);
    EXPECT_EQ(CustomColosseum_ComputeSpilledIntensityStep(2u), 0u);
    EXPECT_EQ(CustomColosseum_ComputeSpilledIntensityStep(1u), 0u);
    EXPECT_EQ(CustomColosseum_ComputeSpilledIntensityStep(0u), 0u);

    /* 2. Fresh Gate Singles allows 0%..100% (steps 0..4) and rejects 125% (step 5) with ERR_LOCKED_CAULDRON. */
    EXPECT_EQ(CustomColosseum_GetMaxUnlockedIntensityStep(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES), 4u);
    EXPECT_EQ(CustomColosseum_IsIntensityStepUnlocked(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, 0u), TRUE);
    EXPECT_EQ(CustomColosseum_IsIntensityStepUnlocked(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, 4u), TRUE);
    EXPECT_EQ(CustomColosseum_IsIntensityStepUnlocked(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, 5u), FALSE);
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 5u, NULL),
        CUSTOM_COLOSSEUM_ERR_LOCKED_CAULDRON);

    /* 3. Clearing Gate Singles at 0% (step 0): awards 0 BP / 0 money, unlocks cup clear (Master/Castle),
     *    uses itemless F-tier unique NatDex species, and does NOT jump intensity cap beyond default 50%. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 0u, NULL), CUSTOM_COLOSSEUM_OK);
    for (r = 0; r < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; r++)
    {
        CustomColosseum_PrepareCurrentBattle(rosterA, &oppCount);
        EXPECT_EQ(oppCount, PARTY_SIZE);
        EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, TRUE);
        EXPECT_EQ(CustomColosseum_GetActiveRosterPoolIndex(), CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);

        /* Idempotency on re-prepare */
        CustomColosseum_PrepareCurrentBattle(rosterB, &oppCount);
        for (i = 0; i < PARTY_SIZE; i++)
        {
            enum Species sp = (enum Species)GetMonData(&rosterA[i], MON_DATA_SPECIES);
            u16 dexI = SpeciesToNationalPokedexNum(sp);
            EXPECT_EQ((enum Species)GetMonData(&rosterB[i], MON_DATA_SPECIES), sp);
            EXPECT_EQ(GetMonData(&rosterA[i], MON_DATA_HELD_ITEM), ITEM_NONE);
            for (j = i + 1u; j < PARTY_SIZE; j++)
            {
                u16 dexJ = SpeciesToNationalPokedexNum((enum Species)GetMonData(&rosterA[j], MON_DATA_SPECIES));
                EXPECT_NE(dexI, dexJ);
            }
        }
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_GetBp(), 0u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 0u);
    EXPECT_EQ(CustomColosseum_GetCupRecord(CUSTOM_COLOSSEUM_GATE)->singlesClearRank, 1u);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_REVERSE), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_NEON), TRUE);
    EXPECT_EQ(CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE), FALSE);
    EXPECT_EQ(CustomColosseum_HasClearedIntensity(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, &clearedStep), TRUE);
    EXPECT_EQ(clearedStep, 0u);
    EXPECT_EQ(CustomColosseum_GetMaxUnlockedIntensityStep(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES), 4u);
    EXPECT_EQ(CustomColosseum_HasClearedIntensity(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, &clearedStep), FALSE);

    /* 4. Clearing Gate Singles at 100% (step 4) unlocks 125% (step 5) for Singles ONLY (Doubles stays at 100%). */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 4u, NULL), CUSTOM_COLOSSEUM_OK);
    for (r = 0; r < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; r++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_HasClearedIntensity(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, &clearedStep), TRUE);
    EXPECT_EQ(clearedStep, 4u);
    EXPECT_EQ(CustomColosseum_GetMaxUnlockedIntensityStep(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES), 5u);
    EXPECT_EQ(CustomColosseum_GetMaxUnlockedIntensityStep(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES), 4u);

    /* 5. Re-clearing Gate Singles at a lower intensity (0%) never regresses maxCleared or maxUnlocked! */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 0u, NULL), CUSTOM_COLOSSEUM_OK);
    for (r = 0; r < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; r++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_HasClearedIntensity(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES, &clearedStep), TRUE);
    EXPECT_EQ(clearedStep, 4u);
    EXPECT_EQ(CustomColosseum_GetMaxUnlockedIntensityStep(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES), 5u);

    /* 6. Newly unlocked 125% (step 5) now launches cleanly in Singles while Doubles still rejects step 5. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 5u, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_AbortRun();
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 5u, NULL), CUSTOM_COLOSSEUM_ERR_LOCKED_CAULDRON);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum enforces strict NPC Item Clause across all 7 rounds and base S+ Mythical cap")
{
    struct Pokemon oppRoster[PARTY_SIZE];
    struct Pokemon party[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult result;
    u8 oppCount = 0;
    u32 r, i, j;

    ResetColosseumTestEnv();
    SeedValidHandParty();

    /* 1. Standard cup (Sunset 100%, generated/intensity path): zero duplicate non-empty held items in all 7 battles. */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    for (r = 0; r < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; r++)
    {
        CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
        EXPECT_EQ(oppCount, PARTY_SIZE);
        for (i = 0; i < PARTY_SIZE; i++)
        {
            u16 itemI = GetMonData(&oppRoster[i], MON_DATA_HELD_ITEM);
            if (itemI == ITEM_NONE)
                continue;
            for (j = i + 1u; j < PARTY_SIZE; j++)
                EXPECT_NE(itemI, GetMonData(&oppRoster[j], MON_DATA_HELD_ITEM));
        }
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }

    /* 2. GS Cup (Castle 100%, generated 3-layer pool path): zero duplicate non-empty held items in all 7 battles. */
    CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_GATE)->doublesClearRank = 1;
    CustomSave_GetColosseumCupRecordMut(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_FACTORY)->doublesClearRank = 1;
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_CASTLE, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_RENTAL, 4, NULL), CUSTOM_COLOSSEUM_OK);
    for (r = 0; r < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; r++)
    {
        CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
        EXPECT_EQ(oppCount, PARTY_SIZE);
        for (i = 0; i < PARTY_SIZE; i++)
        {
            u16 itemI = GetMonData(&oppRoster[i], MON_DATA_HELD_ITEM);
            if (itemI == ITEM_NONE)
                continue;
            for (j = i + 1u; j < PARTY_SIZE; j++)
                EXPECT_NE(itemI, GetMonData(&oppRoster[j], MON_DATA_HELD_ITEM));
        }
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }

    /* 3. Base S+ cap allows S+ Mythicals (Mew, Marshadow, Magearna) while rejecting SS-/EX (Arceus). */
    EXPECT_EQ(CustomColosseum_BuildBattleRules(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_DOUBLES, &rules), TRUE);
    EXPECT_EQ(rules.maxSpeciesCostQuarter, CUSTOM_RULE_COST_MAX_BELOW_SS_MINUS);
    EXPECT(rules.useBaseSpeciesCap);
    MakeTestMon(&party[0], SPECIES_INCINEROAR, ITEM_SITRUS_BERRY, 50);
    MakeTestMon(&party[1], SPECIES_RILLABOOM, ITEM_ASSAULT_VEST, 50);
    MakeTestMon(&party[2], SPECIES_FLUTTER_MANE, ITEM_BOOSTER_ENERGY, 50);
    MakeTestMon(&party[3], SPECIES_MEW, ITEM_LUM_BERRY, 50);
    MakeTestMon(&party[4], SPECIES_MARSHADOW, ITEM_FOCUS_SASH, 50);
    MakeTestMon(&party[5], SPECIES_MAGEARNA, ITEM_LEFTOVERS, 50);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, PARTY_SIZE, &rules, &result), TRUE);

    MakeTestMon(&party[5], SPECIES_ARCEUS_NORMAL, ITEM_SILK_SCARF, 50);
    EXPECT_EQ(CustomBattleRules_ValidateParty(party, PARTY_SIZE, &rules, &result), FALSE);
    EXPECT_EQ(result.violation, CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED);
    EXPECT_EQ(result.slotA, 5);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum separates R1-5 regular NPCs, R6 Semifinal Leader +1, and R7 fixed@100% vs dynamic+2")
{
    struct Pokemon oppRoster[PARTY_SIZE];
    u8 oppCount = 0;
    const char *seenNames[CUSTOM_COLOSSEUM_BATTLES_PER_CUP];
    u32 r, prev;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();

    /* 1. Sunset 100% (step 4): R1-5 regular non-VIP NPCs, R6 Gym Leader/E4, R7 fixed signature Brock. */
    EXPECT_EQ(CustomColosseum_StartRun(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, NULL), CUSTOM_COLOSSEUM_OK);
    for (r = 0; r < CUSTOM_COLOSSEUM_BATTLES_PER_CUP; r++)
    {
        const struct CustomColosseumOpponentDef *activeOpp;

        CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
        activeOpp = CustomColosseum_GetActiveOpponentVariantDef();
        EXPECT_NE(activeOpp, NULL);
        EXPECT_EQ(oppCount, PARTY_SIZE);
        for (prev = 0; prev < r; prev++)
            EXPECT(strcmp(seenNames[prev], activeOpp->nameUtf8) != 0);
        seenNames[r] = activeOpp->nameUtf8;

        if (r < 5u)
        {
            EXPECT_NE(activeOpp->trainerClass, TRAINER_CLASS_LEADER_FRLG);
            EXPECT_NE(activeOpp->trainerClass, TRAINER_CLASS_ELITE_FOUR_FRLG);
            EXPECT_NE(activeOpp->trainerClass, TRAINER_CLASS_CHAMPION_FRLG);
            EXPECT_NE(activeOpp->trainerClass, TRAINER_CLASS_BOSS_FRLG);
            EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, TRUE);
        }
        else if (r == 5u)
        {
            EXPECT(activeOpp->trainerClass == TRAINER_CLASS_LEADER_FRLG
                || activeOpp->trainerClass == TRAINER_CLASS_ELITE_FOUR_FRLG);
            EXPECT_EQ(activeOpp->isLeader, FALSE);
            EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, TRUE);
        }
        else
        {
            EXPECT_EQ(activeOpp->isLeader, TRUE);
            EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, FALSE);
            EXPECT_NE(CustomColosseum_GetActiveRosterPoolIndex(), CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
        }
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }

    /* 2. Sunset 125% (step 5, non-100% dynamic): R7 Brock draws dynamically at +2 tiers. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 5u, NULL), CUSTOM_COLOSSEUM_OK);
    for (r = 0; r < CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX; r++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
    EXPECT_EQ(CustomColosseum_GetActiveOpponentVariantDef()->isLeader, TRUE);
    EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, TRUE);
    EXPECT_EQ(CustomColosseum_GetActiveRosterPoolIndex(), CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum role-aware fallback item switching avoids duplicates and protects status moves from Assault Vest")
{
    struct CustomColosseumMonSpec spec;
    struct CustomColosseumMonSpec future[PARTY_SIZE];
    enum Item used[PARTY_SIZE] = { 0 };

    // NULL spec guard returns ITEM_NONE safely.
    EXPECT_EQ(CustomColosseum_PickRoleAwareFallbackItem(NULL, used, 0u, NULL, 0u), ITEM_NONE);

    // Physical offense collision (Choice Band) selects physical offense fallback (Clear Amulet -> Life Orb).
    memset(&spec, 0, sizeof(spec));
    spec.species = SPECIES_CHARIZARD;
    spec.heldItem = ITEM_CHOICE_BAND;
    spec.moves[0] = MOVE_FLARE_BLITZ;
    spec.moves[1] = MOVE_DRAGON_CLAW;
    spec.moves[2] = MOVE_EARTHQUAKE;
    spec.moves[3] = MOVE_PROTECT;
    spec.points[1] = 32; // Atk
    used[0] = ITEM_CHOICE_BAND;
    EXPECT_EQ(CustomColosseum_PickRoleAwareFallbackItem(&spec, used, 1u, NULL, 0u), ITEM_CLEAR_AMULET);
    used[1] = ITEM_CLEAR_AMULET;
    EXPECT_EQ(CustomColosseum_PickRoleAwareFallbackItem(&spec, used, 2u, NULL, 0u), ITEM_LIFE_ORB);

    // Special offense collision skips Assault Vest when any status move is present, but allows it on 4-attack sets.
    memset(&spec, 0, sizeof(spec));
    spec.species = SPECIES_VENUSAUR;
    spec.heldItem = ITEM_CHOICE_SPECS;
    spec.moves[0] = MOVE_ENERGY_BALL;
    spec.moves[1] = MOVE_SLUDGE_BOMB;
    spec.moves[2] = MOVE_EARTH_POWER;
    spec.moves[3] = MOVE_PROTECT;
    spec.points[3] = 32; // SpA
    used[0] = ITEM_CHOICE_SPECS;
    used[1] = ITEM_LIFE_ORB;
    used[2] = ITEM_WISE_GLASSES;
    used[3] = ITEM_EXPERT_BELT;
    EXPECT_EQ(CustomColosseum_PickRoleAwareFallbackItem(&spec, used, 4u, NULL, 0u), ITEM_FOCUS_SASH);

    spec.moves[3] = MOVE_WEATHER_BALL;
    EXPECT_EQ(CustomColosseum_PickRoleAwareFallbackItem(&spec, used, 4u, NULL, 0u), ITEM_ASSAULT_VEST);

    // Bulk/support collision (Eviolite) respects both usedItems and upcoming futureMembers slots.
    memset(future, 0, sizeof(future));
    future[1].species = SPECIES_PORYGON2;
    future[1].heldItem = ITEM_EVIOLITE;
    future[1].moves[0] = MOVE_TRICK_ROOM;
    future[1].moves[1] = MOVE_RECOVER;
    future[1].moves[2] = MOVE_ICE_BEAM;
    future[1].moves[3] = MOVE_TRI_ATTACK;
    future[1].points[0] = 32; // HP
    future[2].species = SPECIES_BLASTOISE;
    future[2].heldItem = ITEM_SITRUS_BERRY;
    used[0] = ITEM_EVIOLITE;
    EXPECT_EQ(CustomColosseum_PickRoleAwareFallbackItem(&future[1], used, 1u, future, 1u), ITEM_LEFTOVERS);
}

TEST("CustomColosseum mid-run retry preserves round, opponent, cauldron, halves retry win reward, and spills on second defeat")
{
    struct Pokemon oppBefore[PARTY_SIZE];
    struct Pokemon oppAfter[PARTY_SIZE];
    u8 oppCount = 0;
    u16 poolBefore;
    u16 comboBefore;
    u16 setIdsBefore[PARTY_SIZE];
    u32 i;
    const struct CustomColosseumRunState *run;

    /* 1. Normal Gate Standard (100% = step 4: 4 BP / 1000 yen per win, 24 BP / 5000 yen clear). */
    ResetColosseumTestEnv();
    SeedValidHandParty();
    SetMoney(&gSaveBlock1Ptr->money, 0);
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 4u, NULL), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetRunState()->midRunRetriesLeft, 1u);

    /* Win Round 1 (+4 BP / +1000 yen). */
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetBp(), 4u);
    EXPECT_EQ(CustomEconomy_GetMoney(), 1000u);

    /* Prepare Round 2 and snapshot opponent identity. */
    EXPECT_NE(CustomColosseum_PrepareCurrentBattle(oppBefore, &oppCount), NULL);
    EXPECT_EQ(oppCount, PARTY_SIZE);
    poolBefore = CustomColosseum_GetActiveRosterPoolIndex();
    comboBefore = CustomColosseum_GetActiveRosterComboMask();
    for (i = 0; i < PARTY_SIZE; i++)
        setIdsBefore[i] = CustomColosseum_GetActiveRosterSetId((u8)i);

    /* First defeat pauses in midRunRetryPending without resetting streak or incrementing losses. */
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(CustomColosseum_IsMidRunRetryPending(), TRUE);
    EXPECT_EQ(run->runActive, TRUE);
    EXPECT_EQ(run->runFailed, FALSE);
    EXPECT_EQ(run->battleIndex, 1u);
    EXPECT_EQ(run->midRunRetriesLeft, 1u);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalLosses, 0u);
    EXPECT_EQ(CustomColosseum_GetSaveData()->currentStreak, 1u);

    /* Accepting mid-run retry consumes the single chance and preserves the exact Round 2 opponent. */
    EXPECT_EQ(CustomColosseum_AcceptMidRunRetry(), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_IsMidRunRetryPending(), FALSE);
    EXPECT_EQ(run->midRunRetriesLeft, 0u);
    EXPECT_EQ(run->activeBattleIsRetry, TRUE);
    EXPECT_NE(CustomColosseum_PrepareCurrentBattle(oppAfter, &oppCount), NULL);
    EXPECT_EQ(CustomColosseum_GetActiveRosterPoolIndex(), poolBefore);
    EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), comboBefore);
    for (i = 0; i < PARTY_SIZE; i++)
    {
        EXPECT_EQ(CustomColosseum_GetActiveRosterSetId((u8)i), setIdsBefore[i]);
        EXPECT_EQ(GetMonData(&oppAfter[i], MON_DATA_SPECIES), GetMonData(&oppBefore[i], MON_DATA_SPECIES));
        EXPECT_EQ(GetMonData(&oppAfter[i], MON_DATA_HELD_ITEM), GetMonData(&oppBefore[i], MON_DATA_HELD_ITEM));
    }

    /* Winning the retried Round 2 halves ONLY that battle's BP (4 -> 2) and money (1000 -> 500). */
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(run->lastBattleBpAwarded, 2u);
    EXPECT_EQ(run->lastBattleMoneyAwarded, 500u);
    EXPECT_EQ(run->bpEarnedInRun, 6u);
    EXPECT_EQ(run->moneyEarnedInRun, 1500u);
    EXPECT_EQ(run->battleIndex, 2u);
    EXPECT_EQ(run->activeBattleIsRetry, FALSE);

    /* Subsequent Round 3 win awards full 100% reward again (+4 BP / +1000 yen). */
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(run->lastBattleBpAwarded, 4u);
    EXPECT_EQ(run->lastBattleMoneyAwarded, 1000u);

    /* Second defeat in the same run (midRunRetriesLeft == 0) finalizes immediately. */
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_IsMidRunRetryPending(), FALSE);
    EXPECT_EQ(run->runActive, FALSE);
    EXPECT_EQ(run->runFailed, TRUE);
    EXPECT_EQ(CustomColosseum_GetSaveData()->totalLosses, 1u);
    EXPECT_EQ(CustomColosseum_GetSaveData()->currentStreak, 0u);

    /* 2. Battle 7 (Leader) retry win halves ONLY Battle 7 win reward while keeping full Clear bonus (2 + 24 = 26 BP). */
    ResetColosseumTestEnv();
    SeedValidHandParty();
    SetMoney(&gSaveBlock1Ptr->money, 0);
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 4u, NULL), CUSTOM_COLOSSEUM_OK);
    for (i = 0; i < 6; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_AcceptMidRunRetry(), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->runCleared, TRUE);
    EXPECT_EQ(run->lastBattleBpAwarded, 26u);    /* 4/2 win + 24 clear */
    EXPECT_EQ(run->lastBattleMoneyAwarded, 5500u); /* 1000/2 win + 5000 clear */
    EXPECT_EQ(CustomColosseum_GetBp(), 50u);     /* 6*4 + 26 */

    /* 3. Above 100% Cauldron anti-exploit: losing then accepting retry and retiring BEFORE winning still claws back bonus. */
    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();
    SetMoney(&gSaveBlock1Ptr->money, 0);
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 10u, NULL), CUSTOM_COLOSSEUM_OK);
    for (i = 0; i < 2; i++)
    {
        CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    EXPECT_EQ(CustomColosseum_GetBp(), 20u);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetBp(), 20u); /* Pending retry has not clawed back yet */
    EXPECT_EQ(CustomColosseum_AcceptMidRunRetry(), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_RetireRun(), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetBp(), 8u);  /* Bonus clawed back on post-loss retire */
    EXPECT_EQ(CustomEconomy_GetMoney(), 2000u);

    /* 4. Mid-battle forfeit on first defeat finalizes immediately without offering mid-run retry. */
    ResetColosseumTestEnv();
    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_GATE, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 4u, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_FORFEITED), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_IsMidRunRetryPending(), FALSE);
    EXPECT_EQ(CustomColosseum_GetRunState()->runActive, FALSE);
    EXPECT_EQ(CustomColosseum_GetRunState()->runFailed, TRUE);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum mid-run retry restores Survival pre-battle HP/PP/status and blocks Neon trade exploit")
{
    struct Pokemon postBattle[3];
    u8 selectedSlots[3] = { 0, 1, 2 };
    u32 hpVal;
    u32 statusVal;
    u8 ppVal;
    struct Pokemon checkMon;

    /* Survival: Round 1 ends damaged -> Round 2 ends fainted (loss) -> AcceptMidRunRetry restores pre-Round-2 state. */
    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SURVIVAL, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 4u, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_RecordSelectedSlots(selectedSlots, 3u);
    postBattle[0] = CustomColosseum_GetRunState()->playerRoster[0];
    postBattle[1] = CustomColosseum_GetRunState()->playerRoster[1];
    postBattle[2] = CustomColosseum_GetRunState()->playerRoster[2];
    hpVal = 60u;
    statusVal = STATUS1_BURN;
    ppVal = 5u;
    SetMonData(&postBattle[0], MON_DATA_HP, &hpVal);
    SetMonData(&postBattle[0], MON_DATA_STATUS, &statusVal);
    SetMonData(&postBattle[0], MON_DATA_PP1, &ppVal);
    EXPECT_EQ(CustomColosseum_SyncSurvivalPartyAfterBattle(postBattle, 3u), TRUE);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);

    /* Round 2: slot 0 faints (HP=0, PP1=1) and loses -> AcceptMidRunRetry rolls back to HP=60, BURN, PP1=5. */
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    CustomColosseum_RecordSelectedSlots(selectedSlots, 3u);
    postBattle[0] = CustomColosseum_GetRunState()->playerRoster[0];
    hpVal = 0u;
    statusVal = STATUS1_NONE;
    ppVal = 1u;
    SetMonData(&postBattle[0], MON_DATA_HP, &hpVal);
    SetMonData(&postBattle[0], MON_DATA_STATUS, &statusVal);
    SetMonData(&postBattle[0], MON_DATA_PP1, &ppVal);
    EXPECT_EQ(CustomColosseum_SyncSurvivalPartyAfterBattle(postBattle, 3u), TRUE);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_AcceptMidRunRetry(), CUSTOM_COLOSSEUM_OK);
    checkMon = CustomColosseum_GetRunState()->playerRoster[0];
    EXPECT_EQ(GetMonData(&checkMon, MON_DATA_HP), 60u);
    EXPECT_EQ(GetMonData(&checkMon, MON_DATA_STATUS), STATUS1_BURN);
    EXPECT_EQ(GetMonData(&checkMon, MON_DATA_PP1), 5u);

    /* Neon: skipping Round 1 trade then losing Round 2 must clear neonTradeAvailable on retry. */
    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_NEON, CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 4u, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetRunState()->neonTradeAvailable, TRUE);
    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_AcceptMidRunRetry(), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetRunState()->neonTradeAvailable, FALSE);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum BP rewards scale monotonically across all 9 cups and individual items span 2 to 40 BP")
{
    static const enum CustomColosseumId sProgOrder[CUSTOM_COLOSSEUM_COUNT] = {
        CUSTOM_COLOSSEUM_GATE,
        CUSTOM_COLOSSEUM_SUNSET,
        CUSTOM_COLOSSEUM_FACTORY,
        CUSTOM_COLOSSEUM_REVERSE,
        CUSTOM_COLOSSEUM_NEON,
        CUSTOM_COLOSSEUM_SURVIVAL,
        CUSTOM_COLOSSEUM_PRISM,
        CUSTOM_COLOSSEUM_CASTLE,
        CUSTOM_COLOSSEUM_STARVIEW,
    };
    static const u16 sExpectedStdTotal[CUSTOM_COLOSSEUM_COUNT] = { 52u, 58u, 70u, 77u, 87u, 96u, 109u, 130u, 170u };
    static const u16 sExpectedMstTotal[CUSTOM_COLOSSEUM_COUNT] = { 97u, 116u, 133u, 147u, 160u, 185u, 204u, 246u, 306u };
    u32 i;
    u16 prevStd = 0;
    u16 prevMst = 0;

    ResetColosseumTestEnv();

    /* All 9 cups increase monotonically by progression tier (fixing Castle inversion). */
    for (i = 0; i < CUSTOM_COLOSSEUM_COUNT; i++)
    {
        const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef(sProgOrder[i]);
        u16 stdTotal;
        u16 mstTotal;

        EXPECT_NE(cup, NULL);
        stdTotal = (u16)(cup->bpPerWinStandard * CUSTOM_COLOSSEUM_BATTLES_PER_CUP + cup->bpClearStandard);
        mstTotal = (u16)(cup->bpPerWinMaster * CUSTOM_COLOSSEUM_BATTLES_PER_CUP + cup->bpClearMaster);
        EXPECT_EQ(stdTotal, sExpectedStdTotal[i]);
        EXPECT_EQ(mstTotal, sExpectedMstTotal[i]);
        EXPECT_GT(stdTotal, prevStd);
        EXPECT_GT(mstTotal, prevMst);
        prevStd = stdTotal;
        prevMst = mstTotal;
    }

    /* Non-item BP shop prices (Rentals & Cup Passes) scale with the expanded BP curve. */
    EXPECT_EQ(CustomColosseum_GetShopDef(0)->costBp, 30u);
    EXPECT_EQ(CustomColosseum_GetShopDef(1)->costBp, 50u);
    EXPECT_EQ(CustomColosseum_GetShopDef(2)->costBp, 45u);
    EXPECT_EQ(CustomColosseum_GetShopDef(3)->costBp, 80u);

    /* Individual battle items span D=2, C=4, B=8, A=15, S=25, EX=40 BP. */
    EXPECT_EQ(CustomColosseum_FindBattleItem(ITEM_BIG_ROOT)->costBp, 2u);        /* D */
    EXPECT_EQ(CustomColosseum_FindBattleItem(ITEM_CHARCOAL)->costBp, 4u);        /* C */
    EXPECT_EQ(CustomColosseum_FindBattleItem(ITEM_CLEAR_AMULET)->costBp, 8u);    /* B */
    EXPECT_EQ(CustomColosseum_FindBattleItem(ITEM_CHOICE_SCARF)->costBp, 15u);   /* A */
    EXPECT_EQ(CustomColosseum_FindBattleItem(ITEM_LATIOSITE)->costBp, 25u);      /* S */
    EXPECT_EQ(CustomColosseum_FindBattleItem(ITEM_ADAMANT_ORB)->costBp, 40u);    /* EX */

    ResetColosseumTestEnv();
}

TEST("CustomColosseum multi-archetype trainers reach archetypeIdx >= 3 on non-first runs while keeping first-meeting canonical")
{
    struct Pokemon rosterA[PARTY_SIZE];
    struct Pokemon rosterB[PARTY_SIZE];
    u8 count = 0;
    u32 runIdx;
    u8 seenMask = 0;

    ResetColosseumTestEnv();
    CustomColosseum_SetSandboxUnlocked(TRUE);
    SeedValidHandParty();

    /* First-meeting run on Survival Master (where trainers have 4 archetypes 0..3) stays at archetype 0. */
    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SURVIVAL, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
    EXPECT_NE(CustomColosseum_PrepareCurrentBattle(rosterA, &count), NULL);
    EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), 0u);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_FinalizePendingDefeat(), CUSTOM_COLOSSEUM_OK);

    /* Subsequent runs must reach archetypeIdx 3 as well as 0..2, and stay deterministic on re-prepare. */
    for (runIdx = 0; runIdx < 48u; runIdx++)
    {
        u8 vIdx;
        u16 poolIdx;
        u16 comboMask;

        EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_SURVIVAL, CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_MASTER, CUSTOM_COLOSSEUM_ENTRY_PARTY, 0, 11u, NULL), CUSTOM_COLOSSEUM_OK);
        EXPECT_NE(CustomColosseum_PrepareCurrentBattle(rosterA, &count), NULL);
        vIdx = CustomColosseum_GetActiveVariantIndex();
        poolIdx = CustomColosseum_GetActiveRosterPoolIndex();
        comboMask = CustomColosseum_GetActiveRosterComboMask();
        EXPECT_NE(poolIdx, CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
        EXPECT_LT(vIdx, 6u);

        EXPECT_NE(CustomColosseum_PrepareCurrentBattle(rosterB, &count), NULL);
        EXPECT_EQ(CustomColosseum_GetActiveVariantIndex(), vIdx);
        EXPECT_EQ(CustomColosseum_GetActiveRosterPoolIndex(), poolIdx);
        EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), comboMask);

        seenMask |= (u8)(1u << vIdx);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
        EXPECT_EQ(CustomColosseum_FinalizePendingDefeat(), CUSTOM_COLOSSEUM_OK);
    }

    EXPECT_NE(seenMask & (1u << 3), 0u);
    EXPECT_EQ(seenMask & 0x7u, 0x7u);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum: B_OUTCOME_DREW triggers clean same-battle rematch preserving retries, Cauldron, opponent, and Survival HP")
{
    struct Pokemon rosterBefore[PARTY_SIZE];
    struct Pokemon rosterAfter[PARTY_SIZE];
    struct Pokemon damagedSlice[PARTY_SIZE];
    const struct CustomColosseumRunState *run;
    u8 countBefore = 0;
    u8 countAfter = 0;
    u8 selectedSlots[3] = { 0, 1, 2 };
    u16 origHp0;
    u16 lowHp = 10;
    u32 i;

    ResetColosseumTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    SeedValidHandParty();

    EXPECT_EQ(CustomColosseum_StartRunWithCauldron(
        CUSTOM_COLOSSEUM_SURVIVAL,
        CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_PARTY,
        0,
        4u,
        NULL), CUSTOM_COLOSSEUM_OK);

    EXPECT_NE(CustomColosseum_PrepareCurrentBattle(rosterBefore, &countBefore), NULL);
    EXPECT_EQ(countBefore, PARTY_SIZE);

    run = CustomColosseum_GetRunState();
    origHp0 = GetMonData((struct Pokemon *)&run->playerRoster[0], MON_DATA_HP);
    EXPECT(origHp0 > lowHp);

    // Simulate entering Battle 1 in Survival, taking damage, then ending in 15-minute B_OUTCOME_DREW.
    CustomColosseum_RecordSelectedSlots(selectedSlots, 3u);
    for (i = 0; i < 3u; i++)
        damagedSlice[i] = run->playerRoster[i];
    SetMonData(&damagedSlice[0], MON_DATA_HP, &lowHp);
    CustomColosseum_SyncSurvivalPartyAfterBattle(damagedSlice, 3u);
    EXPECT_EQ(GetMonData((struct Pokemon *)&run->playerRoster[0], MON_DATA_HP), lowHp);

    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_DREW), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->runActive, TRUE);
    EXPECT_EQ(run->midRunRetryPending, FALSE);
    EXPECT_EQ(run->midRunRetriesLeft, 1u);
    EXPECT_EQ(run->activeBattleIsRetry, FALSE);
    EXPECT_EQ(run->activeBattleIsDrawRematch, TRUE);
    EXPECT_EQ(run->battleIndex, 0u);
    EXPECT_EQ(run->cauldronLevel, 4u);
    EXPECT_EQ(run->battlesWonInRun, 0u);
    EXPECT_EQ(gSaveBlock3Ptr->custom.colosseum.totalLosses, 0u);
    // Survival HP must be restored cleanly to pre-battle snapshot.
    EXPECT_EQ(GetMonData((struct Pokemon *)&run->playerRoster[0], MON_DATA_HP), origHp0);

    // Re-preparing the round preserves the exact same 6-mon opponent roster.
    EXPECT_NE(CustomColosseum_PrepareCurrentBattle(rosterAfter, &countAfter), NULL);
    EXPECT_EQ(countAfter, PARTY_SIZE);
    for (i = 0; i < PARTY_SIZE; i++)
        EXPECT_EQ(GetMonData(&rosterAfter[i], MON_DATA_SPECIES), GetMonData(&rosterBefore[i], MON_DATA_SPECIES));

    // Winning the draw rematch clears activeBattleIsDrawRematch and awards full (non-halved) BP.
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->activeBattleIsDrawRematch, FALSE);
    EXPECT_EQ(run->battleIndex, 1u);
    EXPECT_EQ(run->battlesWonInRun, 1u);
    EXPECT_EQ(run->midRunRetriesLeft, 1u);
    EXPECT(run->lastBattleBpAwarded > 0u);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum: BO3 2-win progression, forfeit scoop, draw rematch, retry reset, Survival snap, Neon gate, and FULL_BO3 4-round")
{
    struct Pokemon oppBefore[PARTY_SIZE];
    struct Pokemon oppAfter[PARTY_SIZE];
    struct Pokemon damagedSlice[PARTY_SIZE];
    const struct CustomColosseumRunState *run;
    const struct CustomColosseumModeCupRecord *modeRec;
    u8 oppCount = 0;
    u8 picked[3] = { 0, 1, 2 };
    u16 origHp0;
    u16 lowHp = 12;
    u32 i;
    u32 round;

    /* 1. OPEN + FULL_BO3 (4-round) in Survival: verify 4 rounds, BO3 1-0 -> 1-1 -> 2-1, Survival snapshot restored mid-series, and 4/4 clear. */
    ResetColosseumTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_GetTotalBattlesForMatchFormat(CUSTOM_COLOSSEUM_MATCH_BO1), 7u);
    EXPECT_EQ(CustomColosseum_GetTotalBattlesForMatchFormat(CUSTOM_COLOSSEUM_MATCH_LEADER_BO3), 7u);
    EXPECT_EQ(CustomColosseum_GetTotalBattlesForMatchFormat(CUSTOM_COLOSSEUM_MATCH_FULL_BO3), 4u);

    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_SURVIVAL,
        CUSTOM_COLOSSEUM_FORMAT_SINGLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_PARTY,
        0,
        4u,
        CUSTOM_COLOSSEUM_SHEET_OPEN,
        CUSTOM_COLOSSEUM_MATCH_FULL_BO3,
        NULL), CUSTOM_COLOSSEUM_OK);

    EXPECT(CustomColosseum_IsCurrentRoundOpenSheet());
    EXPECT(CustomColosseum_IsCurrentRoundBo3());
    EXPECT_NE(CustomColosseum_PrepareCurrentBattle(oppBefore, &oppCount), NULL);
    run = CustomColosseum_GetRunState();
    origHp0 = GetMonData((struct Pokemon *)&run->playerRoster[0], MON_DATA_HP);

    /* Game 1 win (1-0) stays on battleIndex 0, restores Survival HP snap, keeps same 6-mon opponent. */
    CustomColosseum_RecordSelectedSlots(picked, 3);
    for (i = 0; i < 3; i++)
        damagedSlice[i] = run->playerRoster[i];
    SetMonData(&damagedSlice[0], MON_DATA_HP, &lowHp);
    CustomColosseum_SyncSurvivalPartyAfterBattle(damagedSlice, 3);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->battleIndex, 0u);
    EXPECT_EQ(run->bo3PlayerWins, 1u);
    EXPECT_EQ(run->bo3OppWins, 0u);
    EXPECT_EQ(run->bo3MidSeries, TRUE);
    EXPECT_EQ(GetMonData((struct Pokemon *)&run->playerRoster[0], MON_DATA_HP), origHp0);
    EXPECT_NE(CustomColosseum_PrepareCurrentBattle(oppAfter, &oppCount), NULL);
    for (i = 0; i < PARTY_SIZE; i++)
        EXPECT_EQ(GetMonData(&oppAfter[i], MON_DATA_SPECIES), GetMonData(&oppBefore[i], MON_DATA_SPECIES));

    /* Game 2 forfeit scoop (1-1) stays in series (bo3OppWins was 0) instead of failing the run! */
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_PLAYER_TELEPORTED), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->runActive, TRUE);
    EXPECT_EQ(run->midRunRetryPending, FALSE);
    EXPECT_EQ(run->bo3PlayerWins, 1u);
    EXPECT_EQ(run->bo3OppWins, 1u);
    EXPECT_EQ(run->bo3MidSeries, TRUE);

    /* Game 3 15m draw keeps score at 1-1 without advancing or consuming retry. */
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_DREW), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->bo3PlayerWins, 1u);
    EXPECT_EQ(run->bo3OppWins, 1u);
    EXPECT_EQ(run->activeBattleIsDrawRematch, TRUE);

    /* Game 3 win (2-1) advances to battleIndex 1, resets BO3 counters, increments bo3SeriesWon. */
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->battleIndex, 1u);
    EXPECT_EQ(run->battlesWonInRun, 1u);
    EXPECT_EQ(run->bo3PlayerWins, 0u);
    EXPECT_EQ(run->bo3OppWins, 0u);
    EXPECT_EQ(run->bo3MidSeries, FALSE);

    /* Finish remaining 3 rounds (battleIndex 1, 2, 3=Leader) to clear FULL_BO3 in 4 rounds! */
    for (round = 1u; round < 4u; round++)
    {
        EXPECT_NE(CustomColosseum_PrepareCurrentBattle(NULL, NULL), NULL);
        EXPECT_EQ(CustomColosseum_IsLeaderBattleIndex((u8)round, CUSTOM_COLOSSEUM_MATCH_FULL_BO3), (round == 3u) ? TRUE : FALSE);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
    }
    run = CustomColosseum_GetRunState();
    EXPECT_EQ(run->runCleared, TRUE);
    EXPECT_EQ(run->battlesWonInRun, 4u);
    modeRec = CustomSave_GetColosseumModeCupRecordConst(&gSaveBlock3Ptr->custom, CUSTOM_COLOSSEUM_SURVIVAL);
    EXPECT(modeRec != NULL);
    EXPECT_EQ(CustomSave_GetColosseumModeClearRank(modeRec, FALSE, CUSTOM_COLOSSEUM_SHEET_OPEN, CUSTOM_COLOSSEUM_MATCH_FULL_BO3), 1u);
    EXPECT_EQ(modeRec->bo3SeriesWon, 4u);
    EXPECT_EQ(modeRec->otsSinglesClears, 1u);

    /* 2. HYBRID + LEADER_BO3 in Neon: R1..R6 Closed BO1, R7 Leader Open BO3; Neon trade blocked mid-series, enabled on series win; 0-2 triggers mid-run retry reset to 0-0. */
    ResetColosseumTestEnv();
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    SeedValidHandParty();
    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_NEON,
        CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
        CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_PARTY,
        0,
        4u,
        CUSTOM_COLOSSEUM_SHEET_HYBRID,
        CUSTOM_COLOSSEUM_MATCH_LEADER_BO3,
        NULL), CUSTOM_COLOSSEUM_OK);

    for (round = 0; round < CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX; round++)
    {
        EXPECT_EQ(CustomColosseum_IsCurrentRoundOpenSheet(), FALSE);
        EXPECT_EQ(CustomColosseum_IsCurrentRoundBo3(), FALSE);
        EXPECT_NE(CustomColosseum_PrepareCurrentBattle(NULL, NULL), NULL);
        EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        EXPECT_EQ(CustomColosseum_GetRunState()->neonTradeAvailable, TRUE);
    }

    /* Round 7 Leader switches to OPEN + BO3. */
    EXPECT_EQ(CustomColosseum_IsCurrentRoundOpenSheet(), TRUE);
    EXPECT_EQ(CustomColosseum_IsCurrentRoundBo3(), TRUE);
    EXPECT_NE(CustomColosseum_PrepareCurrentBattle(NULL, NULL), NULL);

    /* Losing Game 1 -> 0-1 mid-series (no retry modal yet); losing Game 2 -> 0-2 triggers mid-run retry; Accept resets BO3 to 0-0. */
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_IsMidRunRetryPending(), FALSE);
    EXPECT_EQ(CustomColosseum_GetRunState()->bo3OppWins, 1u);
    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_LOST), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_IsMidRunRetryPending(), TRUE);
    EXPECT_EQ(CustomColosseum_AcceptMidRunRetry(), CUSTOM_COLOSSEUM_OK);
    EXPECT_EQ(CustomColosseum_GetRunState()->bo3PlayerWins, 0u);
    EXPECT_EQ(CustomColosseum_GetRunState()->bo3OppWins, 0u);
    EXPECT_EQ(CustomColosseum_GetRunState()->bo3MidSeries, FALSE);
    EXPECT_EQ(CustomColosseum_GetRunState()->battleIndex, CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum: CTS and OTS sheet pools and sets are strictly filtered by active sheet mode")
{
    const struct CustomColosseumRunState *run;
    u32 trial;
    u32 round;
    bool32 sawOtsPoolInOts = FALSE;
    bool32 sawCtsPoolInCts = FALSE;

    /* Run Sunset Doubles Master (uses COLOSSEUM_POOL_GROUP_GATE_STD for regular rounds) at cauldron 11
     * (tier > 10 -> SelectGeneratedRosterPool MASTER band) across Rounds 0..5 under OPEN vs CLOSED sheet modes. */
    for (trial = 0; trial < 6u; trial++)
    {
        ResetColosseumTestEnv();
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
        SeedValidHandParty();
        EXPECT_EQ(CustomColosseum_StartRunWithRules(
            CUSTOM_COLOSSEUM_SUNSET,
            CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_MASTER,
            CUSTOM_COLOSSEUM_ENTRY_PARTY,
            0,
            11u,
            CUSTOM_COLOSSEUM_SHEET_OPEN,
            CUSTOM_COLOSSEUM_MATCH_BO1,
            NULL), CUSTOM_COLOSSEUM_OK);

        for (round = 0; round < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; round++)
        {
            u32 i;
            const struct CustomColosseumOpponentDef *activeOpp;
            EXPECT_NE(CustomColosseum_PrepareCurrentBattle(NULL, NULL), NULL);
            run = CustomColosseum_GetRunState();
            activeOpp = &run->activeSynthOppDef;
            EXPECT_NE(activeOpp->archetypeUtf8, NULL);
            /* Dedicated CTS-only pool (997) must never appear in OPEN sheet. */
            EXPECT_NE(run->activeRosterPoolIdx, 997u);
            EXPECT_EQ(strstr(activeOpp->archetypeUtf8, "CTS"), NULL);
            for (i = 0; i < PARTY_SIZE; i++)
            {
                u16 sp = (u16)GetMonData((struct Pokemon *)&run->currentOpponentRoster[i], MON_DATA_SPECIES);
                /* Dedicated CTS-only Hisuian Zoroark Illusion showcase set must never appear in OPEN sheet. */
                EXPECT_NE(sp, SPECIES_ZOROARK_HISUI);
            }
            if (run->activeRosterPoolIdx == 996u && strstr(activeOpp->archetypeUtf8, "OTS") != NULL)
                sawOtsPoolInOts = TRUE;
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
    }

    for (trial = 0; trial < 6u; trial++)
    {
        ResetColosseumTestEnv();
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
        SeedValidHandParty();
        EXPECT_EQ(CustomColosseum_StartRunWithRules(
            CUSTOM_COLOSSEUM_SUNSET,
            CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
            CUSTOM_COLOSSEUM_RANK_MASTER,
            CUSTOM_COLOSSEUM_ENTRY_PARTY,
            0,
            11u,
            CUSTOM_COLOSSEUM_SHEET_CLOSED,
            CUSTOM_COLOSSEUM_MATCH_BO1,
            NULL), CUSTOM_COLOSSEUM_OK);

        for (round = 0; round < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; round++)
        {
            u32 i;
            const struct CustomColosseumOpponentDef *activeOpp;
            EXPECT_NE(CustomColosseum_PrepareCurrentBattle(NULL, NULL), NULL);
            run = CustomColosseum_GetRunState();
            activeOpp = &run->activeSynthOppDef;
            EXPECT_NE(activeOpp->archetypeUtf8, NULL);
            /* Dedicated OTS-only pool (996) must never appear in CLOSED sheet. */
            EXPECT_NE(run->activeRosterPoolIdx, 996u);
            EXPECT_EQ(strstr(activeOpp->archetypeUtf8, "OTS"), NULL);
            for (i = 0; i < PARTY_SIZE; i++)
            {
                u16 sp = (u16)GetMonData((struct Pokemon *)&run->currentOpponentRoster[i], MON_DATA_SPECIES);
                if (run->activeRosterPoolIdx == 997u && sp == SPECIES_ZOROARK_HISUI && strstr(activeOpp->archetypeUtf8, "CTS") != NULL)
                    sawCtsPoolInCts = TRUE;
            }
            EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
        }
    }
    EXPECT_EQ(sawOtsPoolInOts, TRUE);
    EXPECT_EQ(sawCtsPoolInCts, TRUE);

    ResetColosseumTestEnv();
}

TEST("CustomColosseum: 100% baseline fixed Leaders stay +1..+2 tiers above each cup window while 275% preserves peak Leaders")
{
    /* Expected 6-mon quarter-cost sums [minSum..maxSum] and per-mon cap for all 9 cups at 100% (step 4). */
    static const struct
    {
        u16 stdMinSum;
        u16 stdMaxSum;
        u8  stdMaxMon;
        u16 mstMinSum;
        u16 mstMaxSum;
        u8  mstMaxMon;
    } sLeader100Bounds[CUSTOM_COLOSSEUM_COUNT] = {
        [CUSTOM_COLOSSEUM_GATE]     = {  45u,  56u, 10u,  54u,  64u, 12u },
        [CUSTOM_COLOSSEUM_SUNSET]   = {  69u,  78u, 14u,  78u,  88u, 16u },
        [CUSTOM_COLOSSEUM_FACTORY]  = {  93u, 102u, 18u, 102u, 112u, 20u },
        [CUSTOM_COLOSSEUM_CASTLE]   = { 132u, 147u, 28u, 144u, 159u, 30u },
        [CUSTOM_COLOSSEUM_STARVIEW] = { 159u, 174u, 32u, 171u, 186u, 34u },
        [CUSTOM_COLOSSEUM_REVERSE]  = {  81u,  90u, 16u,  90u, 100u, 18u },
        [CUSTOM_COLOSSEUM_SURVIVAL] = {  93u, 102u, 18u, 102u, 112u, 20u },
        [CUSTOM_COLOSSEUM_NEON]     = {  93u, 102u, 18u, 102u, 112u, 20u },
        [CUSTOM_COLOSSEUM_PRISM]    = { 114u, 126u, 22u, 123u, 135u, 24u },
    };
    struct Pokemon oppRoster[PARTY_SIZE];
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult ruleRes;
    u8 oppCount = 0;
    u32 cup;
    u32 fmt;
    u32 rank;
    u32 r;
    u32 m;

    for (cup = 0; cup < CUSTOM_COLOSSEUM_COUNT; cup++)
    {
        const struct CustomColosseumCupDef *cupDef = CustomColosseum_GetCupDef((enum CustomColosseumId)cup);
        enum CustomColosseumEntrySource entrySrc = cupDef->rentalOnly
            ? CUSTOM_COLOSSEUM_ENTRY_RENTAL
            : CUSTOM_COLOSSEUM_ENTRY_PARTY;
        bool32 isInverse = (cupDef->specialRule == CUSTOM_COLOSSEUM_RULE_REVERSE);

        for (fmt = 0; fmt < CUSTOM_COLOSSEUM_FORMAT_COUNT; fmt++)
        {
            bool32 isDoubles = (fmt == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);

            for (rank = 0; rank < CUSTOM_COLOSSEUM_RANK_COUNT; rank++)
            {
                const struct CustomColosseumOpponentDef *activeOpp;
                u16 poolIdx100;
                u16 poolIdx275;
                u16 sumQ = 0;
                u8 maxQ = 0;
                u16 minSum = (rank == CUSTOM_COLOSSEUM_RANK_MASTER)
                    ? sLeader100Bounds[cup].mstMinSum
                    : sLeader100Bounds[cup].stdMinSum;
                u16 maxSum = (rank == CUSTOM_COLOSSEUM_RANK_MASTER)
                    ? sLeader100Bounds[cup].mstMaxSum
                    : sLeader100Bounds[cup].stdMaxSum;
                u8 capQ = (rank == CUSTOM_COLOSSEUM_RANK_MASTER)
                    ? sLeader100Bounds[cup].mstMaxMon
                    : sLeader100Bounds[cup].stdMaxMon;

                ResetColosseumTestEnv();
                CustomColosseum_SetSandboxUnlocked(TRUE);
                SeedValidHandParty();
                EXPECT_EQ(CustomColosseum_BuildBattleRules((enum CustomColosseumId)cup, (enum CustomColosseumFormat)fmt, &rules), TRUE);

                /* 1. Baseline 100% (step 4) Battle 7 uses dedicated LEADER_100_* fixed pool. */
                EXPECT_EQ(CustomColosseum_StartRunWithCauldron((enum CustomColosseumId)cup,
                    (enum CustomColosseumFormat)fmt,
                    (enum CustomColosseumRank)rank,
                    entrySrc,
                    0,
                    CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL,
                    NULL), CUSTOM_COLOSSEUM_OK);
                for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
                {
                    if (cup == CUSTOM_COLOSSEUM_GATE && fmt == CUSTOM_COLOSSEUM_FORMAT_SINGLES
                     && rank == CUSTOM_COLOSSEUM_RANK_STANDARD && r == 0u)
                    {
                        EXPECT_NE(CustomColosseum_PrepareCurrentBattle(NULL, NULL), NULL);
                        EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, TRUE);
                    }
                    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
                }

                EXPECT_NE(CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount), NULL);
                EXPECT_EQ(oppCount, PARTY_SIZE);
                EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, FALSE);
                poolIdx100 = CustomColosseum_GetActiveRosterPoolIndex();
                EXPECT_NE(poolIdx100, CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
                EXPECT_EQ(CustomColosseum_GetActiveRosterComboMask(), 0x003Fu);
                activeOpp = CustomColosseum_GetActiveOpponentVariantDef();
                EXPECT_NE(activeOpp, NULL);
                EXPECT_EQ(activeOpp->isLeader, TRUE);
                EXPECT_EQ(CustomBattleRules_ValidateParty(oppRoster, PARTY_SIZE, &rules, &ruleRes), TRUE);

                for (m = 0; m < PARTY_SIZE; m++)
                {
                    u8 q = CustomSpeciesRank_GetMonCostQuarterForContext(
                        &oppRoster[m], isDoubles, isInverse, cupDef->allowedGimmickMask);
                    EXPECT_GT(q, 0u);
                    EXPECT_LE(q, capQ);
                    sumQ = (u16)(sumQ + q);
                    if (q > maxQ)
                        maxQ = q;
                }
                EXPECT_GE(sumQ, minSum);
                EXPECT_LE(sumQ, maxSum);
                EXPECT_LE(maxQ, capQ);
                CustomColosseum_AbortRun();

                /* 2. Curated 275% (step 11) Battle 7 preserves the separate high-tier LEADER_STD / LEADER_MST pool. */
                EXPECT_EQ(CustomColosseum_StartRunWithCauldron((enum CustomColosseumId)cup,
                    (enum CustomColosseumFormat)fmt,
                    (enum CustomColosseumRank)rank,
                    entrySrc,
                    0,
                    11u,
                    NULL), CUSTOM_COLOSSEUM_OK);
                for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
                    EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);

                EXPECT_NE(CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount), NULL);
                poolIdx275 = CustomColosseum_GetActiveRosterPoolIndex();
                EXPECT_NE(poolIdx275, CUSTOM_COLOSSEUM_ROSTER_POOL_NONE);
                EXPECT_NE(poolIdx275, poolIdx100);
                if (cup == CUSTOM_COLOSSEUM_GATE)
                {
                    u16 sum275 = CustomSpeciesRank_CalcPartyCostQuarterForContext(
                        oppRoster, PARTY_SIZE, isDoubles, isInverse, cupDef->allowedGimmickMask);
                    EXPECT_GE(sum275, 120u); /* Peak Gate Green (avg >= 20Q) preserved at 275%+ */
                }
                CustomColosseum_AbortRun();
            }
        }
    }

    /* 3. Factory 100% rental tier routing still resolves Giovanni / Lance / Red on LEADER_100_STD pools. */
    {
        static const u8 sTierRentals[3] = { 0u, 4u, 5u };
        static const enum CustomColosseumId sExpectedLeaderCup[3] = {
            CUSTOM_COLOSSEUM_FACTORY,
            CUSTOM_COLOSSEUM_CASTLE,
            CUSTOM_COLOSSEUM_STARVIEW,
        };
        u32 t;

        for (t = 0; t < 3u; t++)
        {
            const struct CustomColosseumOpponentDef *baseOpp;
            const struct CustomColosseumCupDef *expCup = CustomColosseum_GetCupDef(sExpectedLeaderCup[t]);
            u16 sumQ = 0;

            ResetColosseumTestEnv();
            CustomColosseum_SetSandboxUnlocked(TRUE);
            EXPECT_EQ(CustomColosseum_StartRunWithCauldron(CUSTOM_COLOSSEUM_FACTORY,
                CUSTOM_COLOSSEUM_FORMAT_DOUBLES,
                CUSTOM_COLOSSEUM_RANK_STANDARD,
                CUSTOM_COLOSSEUM_ENTRY_RENTAL,
                sTierRentals[t],
                CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL,
                NULL), CUSTOM_COLOSSEUM_OK);
            for (r = 0; r < CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP; r++)
                EXPECT_EQ(CustomColosseum_RecordBattleOutcome(B_OUTCOME_WON), CUSTOM_COLOSSEUM_OK);
            baseOpp = CustomColosseum_PrepareCurrentBattle(oppRoster, &oppCount);
            EXPECT_EQ(baseOpp, CustomColosseum_GetLeaderOpponentDefForRank(sExpectedLeaderCup[t], CUSTOM_COLOSSEUM_RANK_STANDARD));
            EXPECT_EQ(CustomColosseum_GetRunState()->usedIntensityDynamicRoster, FALSE);
            for (m = 0; m < PARTY_SIZE; m++)
            {
                u8 q = CustomSpeciesRank_GetMonCostQuarterForContext(
                    &oppRoster[m], TRUE, FALSE, expCup->allowedGimmickMask);
                EXPECT_LE(q, sLeader100Bounds[sExpectedLeaderCup[t]].stdMaxMon);
                sumQ = (u16)(sumQ + q);
            }
            EXPECT_GE(sumQ, sLeader100Bounds[sExpectedLeaderCup[t]].stdMinSum);
            EXPECT_LE(sumQ, sLeader100Bounds[sExpectedLeaderCup[t]].stdMaxSum);
        }
    }

    ResetColosseumTestEnv();
}
