#include "global.h"
#include "test/battle.h"
#if CUSTOM_MGBA_EXT
#include "custom/mgba_ext.h"
#endif
#if CUSTOM_BALANCE
#include "custom/balance.h"
#include "custom/save_data.h"
#endif

#if CUSTOM_MGBA_EXT

/*
 * Searches the TESTING diagnostic event history for the first record matching
 * eventId starting at startIdx, or returns NULL when none matches.
 */
static const struct CustomMgbaDiagRecord *FindDiagEventFrom(enum CustomMgbaDiagEvent eventId, u32 startIdx, u32 *outIdx)
{
    u32 i;
    u32 count = CustomMgbaExt_GetDiagEventHistoryCount();

    for (i = startIdx; i < count; i++)
    {
        const struct CustomMgbaDiagRecord *rec = CustomMgbaExt_GetDiagEventHistoryAt(i);
        if (rec != NULL && rec->eventId == (u8)eventId)
        {
            if (outIdx != NULL)
                *outIdx = i;
            return rec;
        }
    }
    return NULL;
}

SINGLE_BATTLE_TEST("CustomBattleLog emits start rules, Berserk Gene confusion set, and confusion roll")
{
    bool32 balanceItemsOn;
    bool32 selfHit;

    PARAMETRIZE { balanceItemsOn = FALSE; selfHit = TRUE; }
    PARAMETRIZE { balanceItemsOn = TRUE;  selfHit = FALSE; }

    GIVEN {
        CustomMgbaExt_ClearLastDiagEvent();
#if CUSTOM_BALANCE
        CustomSave_InitDefaults();
        if (balanceItemsOn)
            CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);
        else
            CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BALANCE_ITEMS_ON);
#endif
        PLAYER(SPECIES_WOBBUFFET) { Item(ITEM_BERSERK_GENE); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, WITH_RNG(RNG_CONFUSION, selfHit)); }
    } SCENE {
        ANIMATION(ANIM_TYPE_STATUS, B_ANIM_STATUS_CONFUSION, player);
    } THEN {
        const struct CustomMgbaDiagRecord *rulesRec = FindDiagEventFrom(CUSTOM_MGBA_DIAG_BATTLE_START_RULES, 0, NULL);
        const struct CustomMgbaDiagRecord *setRec = FindDiagEventFrom(CUSTOM_MGBA_DIAG_BATTLE_CONFUSION_SET, 0, NULL);
        const struct CustomMgbaDiagRecord *rollRec = FindDiagEventFrom(CUSTOM_MGBA_DIAG_BATTLE_CONFUSION_ROLL, 0, NULL);

        EXPECT(rulesRec != NULL);
        EXPECT_EQ((rulesRec->arg1 >> 5) & 1u, 1u); // confusion33
        EXPECT_EQ((rulesRec->arg1 >> 9) & 1u, balanceItemsOn ? 1u : 0u); // berserkSoftened

        EXPECT(setRec != NULL);
        EXPECT_EQ((setRec->detail >> 2) & 7u, CUSTOM_MGBA_BATTLE_CONFUSION_SRC_BERSERK_GENE);
        EXPECT_EQ((setRec->arg1 >> 5) & 0x7FFu, (u32)ITEM_BERSERK_GENE);
        if (balanceItemsOn)
        {
            u32 initTimer = setRec->arg1 & 0x1Fu;
            EXPECT_GE(initTimer, 2u);
            EXPECT_LE(initTimer, (u32)B_CONFUSION_TURNS);
        }
        else
        {
            EXPECT_EQ(setRec->arg1 & 0x1Fu, (u32)PERMANENT_VOLATILE);
        }

        EXPECT(rollRec != NULL);
        EXPECT_EQ((rollRec->detail >> 2) & 1u, selfHit ? 1u : 0u);
        EXPECT_EQ((rollRec->detail >> 3) & 1u, balanceItemsOn ? 0u : 1u); // isPermanent
        EXPECT_EQ((rollRec->detail >> 4) & 1u, 0u); // snappedOut
        EXPECT_EQ((rollRec->arg1 >> 5) & 0x7Fu, 33u); // chancePct

#if CUSTOM_BALANCE
        CustomSave_InitDefaults();
#endif
        CustomMgbaExt_ClearLastDiagEvent();
    }
}

SINGLE_BATTLE_TEST("CustomBattleLog emits paralysis roll for both move and full-para outcomes")
{
    bool32 fullPara;

    PARAMETRIZE { fullPara = TRUE; }
    PARAMETRIZE { fullPara = FALSE; }

    GIVEN {
        CustomMgbaExt_ClearLastDiagEvent();
        WITH_CONFIG(B_PARALYSIS_CHANCE, GEN_CHAMPIONS);
        PLAYER(SPECIES_WOBBUFFET) { Status1(STATUS1_PARALYSIS); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, WITH_RNG(RNG_PARALYSIS, fullPara)); }
    } SCENE {
        if (fullPara)
            MESSAGE("Wobbuffet couldn't move because it's paralyzed!");
        else
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
    } THEN {
        const struct CustomMgbaDiagRecord *rec = FindDiagEventFrom(CUSTOM_MGBA_DIAG_BATTLE_PARALYSIS_ROLL, 0, NULL);

        EXPECT(rec != NULL);
        EXPECT_EQ((rec->detail >> 2) & 1u, fullPara ? 1u : 0u);
        EXPECT_EQ(rec->arg1, 25u); // 12.5% in 0.5% units
        CustomMgbaExt_ClearLastDiagEvent();
    }
}

SINGLE_BATTLE_TEST("CustomBattleLog emits freeze roll and Champions 3rd-attempt forced thaw")
{
    GIVEN {
        CustomMgbaExt_ClearLastDiagEvent();
        WITH_CONFIG(B_FREEZE_TURNS, GEN_CHAMPIONS);
        PLAYER(SPECIES_WOBBUFFET) { Status1(STATUS1_FREEZE); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, WITH_RNG(RNG_FROZEN, FALSE)); }
        TURN { MOVE(player, MOVE_CELEBRATE, WITH_RNG(RNG_FROZEN, FALSE)); }
        TURN { MOVE(player, MOVE_CELEBRATE, WITH_RNG(RNG_FROZEN, FALSE)); }
    } SCENE {
        MESSAGE("Wobbuffet is frozen solid!");
        MESSAGE("Wobbuffet is frozen solid!");
        MESSAGE("Wobbuffet thawed out!");
    } THEN {
        u32 idx0 = 0, idx1 = 0, idx2 = 0;
        const struct CustomMgbaDiagRecord *r0 = FindDiagEventFrom(CUSTOM_MGBA_DIAG_BATTLE_FREEZE_ROLL, 0, &idx0);
        const struct CustomMgbaDiagRecord *r1 = FindDiagEventFrom(CUSTOM_MGBA_DIAG_BATTLE_FREEZE_ROLL, idx0 + 1, &idx1);
        const struct CustomMgbaDiagRecord *r2 = FindDiagEventFrom(CUSTOM_MGBA_DIAG_BATTLE_FREEZE_ROLL, idx1 + 1, &idx2);

        EXPECT(r0 != NULL);
        EXPECT_EQ((r0->detail >> 2) & 1u, 0u); // didThaw=0
        EXPECT_EQ((r0->detail >> 4) & 7u, 0u); // freezeTurnsBefore=0
        EXPECT_EQ(r0->arg1, 25u);

        EXPECT(r1 != NULL);
        EXPECT_EQ((r1->detail >> 2) & 1u, 0u); // didThaw=0
        EXPECT_EQ((r1->detail >> 4) & 7u, 1u); // freezeTurnsBefore=1

        EXPECT(r2 != NULL);
        EXPECT_EQ((r2->detail >> 2) & 1u, 1u); // didThaw=1
        EXPECT_EQ((r2->detail >> 3) & 1u, 1u); // forcedCap=1
        EXPECT_EQ((r2->detail >> 4) & 7u, 2u); // freezeTurnsBefore=2
        CustomMgbaExt_ClearLastDiagEvent();
    }
}

SINGLE_BATTLE_TEST("CustomBattleLog emits sleep set turns under Champions rule")
{
    GIVEN {
        CustomMgbaExt_ClearLastDiagEvent();
        WITH_CONFIG(B_SLEEP_TURNS, GEN_CHAMPIONS);
        PLAYER(SPECIES_WOBBUFFET);
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_SPORE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SPORE, player);
    } THEN {
        const struct CustomMgbaDiagRecord *rec = FindDiagEventFrom(CUSTOM_MGBA_DIAG_BATTLE_SLEEP_SET, 0, NULL);
        u32 turns;

        EXPECT(rec != NULL);
        EXPECT_EQ((rec->detail >> 2) & 7u, CUSTOM_MGBA_BATTLE_SLEEP_SRC_MOVE);
        turns = rec->arg1 & 0xFu;
        EXPECT_GE(turns, 2u);
        EXPECT_LE(turns, 3u);
        EXPECT_EQ((rec->arg1 >> 4) & 1u, 1u); // isChampionsRule
        CustomMgbaExt_ClearLastDiagEvent();
    }
}

#endif // CUSTOM_MGBA_EXT
