#include "global.h"
#include "custom/balance.h"
#include "custom/balance.h"
#include "custom/move_editor.h"
#include "custom/save_data.h"
#include "move.h"
#include "pokemon.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "test/test.h"

/*
 * Static EWRAM buffer sized for the full Smeargle sketchable candidate pool
 * (1024 * 4 B = 4 KiB) so unit tests never pressure the GBA IWRAM stack.
 */
static EWRAM_DATA struct CustomMoveCandidate sTestCandidates[CUSTOM_MOVE_EDITOR_MAX_CANDIDATES];

static void MakeTestMon(struct Pokemon *mon, enum Species species, u8 level)
{
    u32 personality = GetMonPersonality(species, MON_GENDER_RANDOM, NATURE_ADAMANT, RANDOM_UNOWN_LETTER);

    CreateMonWithIVs(mon, species, level, personality, OTID_STRUCT_PRESET(0x13572468), MAX_PER_STAT_IVS);
    CalculateMonStats(mon);
}

static bool32 CandidateListContains(const struct CustomMoveCandidate *list, u16 count, enum Move move, u8 *outSourceMask, u8 *outKnownSlot)
{
    u16 i;

    for (i = 0; i < count; i++)
    {
        if (list[i].move == move)
        {
            if (outSourceMask != NULL)
                *outSourceMask = list[i].sourceMask;
            if (outKnownSlot != NULL)
                *outKnownSlot = list[i].knownSlot;
            return TRUE;
        }
    }
    return FALSE;
}

TEST("CustomMoveEditor all-gen pool covers competitive TM, Egg, Level, Pre-Evo, and rejects illegal moves")
{
    struct Pokemon incineroar;
    struct Pokemon koraidon;
    struct Pokemon breloom;
    struct Pokemon ditto;
    struct Pokemon unown;
    u16 totalCount;
    u16 eggCount;
    u8 srcMask = 0;
    u8 knownSlot = CUSTOM_MOVE_SLOT_NONE;

    MakeTestMon(&incineroar, SPECIES_INCINEROAR, 50);
    MakeTestMon(&koraidon, SPECIES_KORAIDON, 50);
    MakeTestMon(&breloom, SPECIES_BRELOOM, 50);
    MakeTestMon(&ditto, SPECIES_DITTO, 50);
    MakeTestMon(&unown, SPECIES_UNOWN, 50);

    /* Incineroar must have Gen 7..9 TM, Tutor, Egg, and Level-up staples. */
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_U_TURN), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_KNOCK_OFF), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_PARTING_SHOT), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_FAKE_OUT), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_WILL_O_WISP), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_FLARE_BLITZ), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_TERA_BLAST), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_HYDRO_PUMP), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_SPORE), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_INCINEROAR, MOVE_STRUGGLE), FALSE);

    /* Koraidon must include Gen 9 TM moves like Scale Shot and U-turn. */
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_KORAIDON, MOVE_COLLISION_COURSE), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_KORAIDON, MOVE_SCALE_SHOT), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_KORAIDON, MOVE_U_TURN), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_KORAIDON, MOVE_SURF), FALSE);

    /* Breloom inherits Shroomish's Spore via pre-evolution regardless of Lv50. */
    EXPECT_NE(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_BRELOOM, MOVE_SPORE) & CUSTOM_MOVE_SRC_PRE_EVO, 0);

    /* Restricted species must not receive universal TMs they cannot legally learn. */
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_DITTO, MOVE_TRANSFORM), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_DITTO, MOVE_TERA_BLAST), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_UNOWN, MOVE_HIDDEN_POWER), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_UNOWN, MOVE_PROTECT), FALSE);

    /* Teach Fake Out in slot 0 and verify CollectCandidates tags knownSlot accurately. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&incineroar, 0, MOVE_FAKE_OUT), CUSTOM_MOVE_EDIT_OK);
    totalCount = CustomMoveEditor_CollectCandidates(&incineroar,
                                                    CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_ALL),
                                                    sTestCandidates,
                                                    CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_GT(totalCount, 90);
    EXPECT_EQ(CandidateListContains(sTestCandidates, totalCount, MOVE_FAKE_OUT, &srcMask, &knownSlot), TRUE);
    EXPECT_NE(srcMask & CUSTOM_MOVE_SRC_EGG, 0);
    EXPECT_EQ(knownSlot, 0);

    /* Egg filter must keep Egg moves like Parting Shot and omit TM-only moves like U-turn. */
    eggCount = CustomMoveEditor_CollectCandidates(&incineroar,
                                                  CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_EGG),
                                                  sTestCandidates,
                                                  CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_GT(eggCount, 0);
    EXPECT_LT(eggCount, totalCount);
    EXPECT_EQ(CandidateListContains(sTestCandidates, eggCount, MOVE_PARTING_SHOT, NULL, NULL), TRUE);
    EXPECT_EQ(CandidateListContains(sTestCandidates, eggCount, MOVE_U_TURN, NULL, NULL), FALSE);
}

TEST("CustomMoveEditor handles form fallbacks, form-specific moves, normalized names, and Mew bounds")
{
    struct Pokemon mew;
    u16 fullCount;
    u16 countOnly;
    u16 truncatedCount;

    /* Ogerpon Wellspring falls back to Ogerpon Teal base pool and keeps Ivy Cudgel. */
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_OGERPON_WELLSPRING, MOVE_IVY_CUDGEL), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_OGERPON_WELLSPRING, MOVE_FOLLOW_ME), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_OGERPON_WELLSPRING, MOVE_U_TURN), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_OGERPON_WELLSPRING, MOVE_TERA_BLAST), TRUE);

    /* Rotom-Wash gets Hydro Pump as form-specific move without leaking other Rotom forms' moves. */
    EXPECT_NE(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_ROTOM_WASH, MOVE_HYDRO_PUMP) & CUSTOM_MOVE_SRC_SPECIAL, 0);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_ROTOM_WASH, MOVE_VOLT_SWITCH), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_ROTOM_WASH, MOVE_WILL_O_WISP), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_ROTOM_WASH, MOVE_OVERHEAT), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_ROTOM_WASH, MOVE_LEAF_STORM), FALSE);

    /* Necrozma Dusk Mane inherits base Necrozma learnables and adds Sunsteel Strike. */
    EXPECT_NE(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_NECROZMA_DUSK_MANE, MOVE_SUNSTEEL_STRIKE) & CUSTOM_MOVE_SRC_SPECIAL, 0);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_NECROZMA_DUSK_MANE, MOVE_TRICK_ROOM), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_NECROZMA_DUSK_MANE, MOVE_MOONGEIST_BEAM), FALSE);

    /* Normalized punctuation / accented species keys must resolve cleanly. */
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_PORYGON_Z, MOVE_ICE_BEAM), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_MR_MIME, MOVE_FAKE_OUT), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_MR_RIME, MOVE_FREEZE_DRY), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_MIME_JR, MOVE_ENCORE), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_FLABEBE_RED, MOVE_MOONBLAST), TRUE);

    /* Mew max standard learnset (>370 moves) and count-only / truncated queries. */
    MakeTestMon(&mew, SPECIES_MEW, 50);
    countOnly = CustomMoveEditor_CollectCandidates(&mew, CUSTOM_MOVE_SRC_ALL, NULL, 0);
    fullCount = CustomMoveEditor_CollectCandidates(&mew,
                                                   CUSTOM_MOVE_SRC_ALL,
                                                   sTestCandidates,
                                                   CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_GE(fullCount, 370);
    EXPECT_EQ(countOnly, fullCount);

    /* Sentinel slot past maxCandidates=4 must remain untouched. */
    sTestCandidates[4].move = 0xBEEFu;
    truncatedCount = CustomMoveEditor_CollectCandidates(&mew, CUSTOM_MOVE_SRC_ALL, sTestCandidates, 4);
    EXPECT_EQ(truncatedCount, fullCount);
    EXPECT_EQ(sTestCandidates[4].move, 0xBEEFu);
}

TEST("CustomMoveEditor exposes all Sketchable moves for Smeargle while enforcing Sketch ban list")
{
    struct Pokemon smeargle;
    u16 allCount;
    u16 levelCount;
    u8 srcMask = 0;

    MakeTestMon(&smeargle, SPECIES_SMEARGLE, 50);

    /* Smeargle retains Sketch as a Level move and gains Sketchable moves under SKETCH source. */
    EXPECT_NE(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_SMEARGLE, MOVE_SKETCH) & CUSTOM_MOVE_SRC_LEVEL, 0);
    EXPECT_EQ(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_SMEARGLE, MOVE_SKETCH) & CUSTOM_MOVE_SRC_SKETCH, 0);
    EXPECT_NE(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_SMEARGLE, MOVE_SPORE) & CUSTOM_MOVE_SRC_SKETCH, 0);
    EXPECT_NE(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_SMEARGLE, MOVE_FOLLOW_ME) & CUSTOM_MOVE_SRC_SKETCH, 0);
    EXPECT_NE(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_SMEARGLE, MOVE_DECORATE) & CUSTOM_MOVE_SRC_SKETCH, 0);
    EXPECT_NE(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_SMEARGLE, MOVE_FAKE_OUT) & CUSTOM_MOVE_SRC_SKETCH, 0);

    /* Official Gen 9 Sketch-banned moves plus Z/Max moves must be rejected. */
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SMEARGLE, MOVE_STRUGGLE), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SMEARGLE, MOVE_CHATTER), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SMEARGLE, MOVE_DARK_VOID), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SMEARGLE, MOVE_HYPERSPACE_FURY), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SMEARGLE, MOVE_REVIVAL_BLESSING), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SMEARGLE, MOVE_TERA_STARSTORM), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SMEARGLE, MOVE_BLAZING_TORQUE), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SMEARGLE, FIRST_Z_MOVE), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SMEARGLE, FIRST_MAX_MOVE), FALSE);

    /* Full Sketchable pool (>800 moves) must fit inside CUSTOM_MOVE_EDITOR_MAX_CANDIDATES. */
    allCount = CustomMoveEditor_CollectCandidates(&smeargle,
                                                  CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_ALL),
                                                  sTestCandidates,
                                                  CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_GT(allCount, 800);
    EXPECT_LE(allCount, CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_EQ(CandidateListContains(sTestCandidates, allCount, MOVE_SPORE, &srcMask, NULL), TRUE);
    EXPECT_NE(srcMask & CUSTOM_MOVE_SRC_SKETCH, 0);
    EXPECT_EQ(CandidateListContains(sTestCandidates, allCount, MOVE_DARK_VOID, NULL, NULL), FALSE);

    /* Level filter on Smeargle isolates Sketch itself cleanly. */
    levelCount = CustomMoveEditor_CollectCandidates(&smeargle,
                                                    CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_LEVEL),
                                                    sTestCandidates,
                                                    CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_EQ(levelCount, 1);
    EXPECT_EQ(sTestCandidates[0].move, MOVE_SKETCH);

    /* Assign a full 4-move competitive Smeargle set and maximize all PP. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&smeargle, 0, MOVE_SPORE), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&smeargle, 1, MOVE_FOLLOW_ME), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&smeargle, 2, MOVE_FAKE_OUT), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&smeargle, 3, MOVE_DECORATE), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&smeargle, 3, MOVE_DARK_VOID), CUSTOM_MOVE_EDIT_ERR_NOT_LEARNABLE);
    EXPECT_EQ(GetMonData(&smeargle, MON_DATA_MOVE4), MOVE_DECORATE);
    EXPECT_EQ(CustomMoveEditor_MaxAllPp(&smeargle), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&smeargle, 0), 3);
    EXPECT_EQ(GetMonData(&smeargle, MON_DATA_PP1), CustomMoveEditor_GetSlotMaxPp(&smeargle, 0));
}

TEST("CustomMoveEditor enforces duplicate, last-move, compaction, swap, and PP Max invariants")
{
    struct Pokemon mon;
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    u8 basePpFlare;
    u8 maxPpFlare;

    CustomSave_InitDefaults();
    CustomBalance_SetChampionsModeEnabled(FALSE);
    MakeTestMon(&mon, SPECIES_INCINEROAR, 50);

    /* Set a known 4-move competitive Incineroar loadout. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 0, MOVE_FAKE_OUT), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 1, MOVE_FLARE_BLITZ), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 2, MOVE_KNOCK_OFF), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 3, MOVE_PARTING_SHOT), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_CountMoves(&mon), 4);

    /* Duplicate across slots is rejected without mutation. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 2, MOVE_FAKE_OUT), CUSTOM_MOVE_EDIT_ERR_DUPLICATE_MOVE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE3), MOVE_KNOCK_OFF);

    /* Unlearnable move is rejected without mutation. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 1, MOVE_HYDRO_PUMP), CUSTOM_MOVE_EDIT_ERR_NOT_LEARNABLE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE2), MOVE_FLARE_BLITZ);

    /* Toggle PP Max on slot 1 (Flare Blitz: base 15 -> max 24 -> base 15 -> max 24). */
    basePpFlare = GetMovePP(MOVE_FLARE_BLITZ);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&mon, 1), 0);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_PP2), basePpFlare);

    EXPECT_EQ(CustomMoveEditor_ToggleSlotPpMax(&mon, 1), CUSTOM_MOVE_EDIT_OK);
    maxPpFlare = CustomMoveEditor_GetSlotMaxPp(&mon, 1);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&mon, 1), 3);
    EXPECT_GT(maxPpFlare, basePpFlare);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_PP2), maxPpFlare);

    /* Re-applying the same move to slot 1 preserves its PP Max bonus. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 1, MOVE_FLARE_BLITZ), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&mon, 1), 3);

    /* Give slot 3 bonus=2, then swap slot 1 and slot 3 and confirm bonuses follow moves. */
    EXPECT_EQ(CustomMoveEditor_SetSlotPpBonus(&mon, 3, 2), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetSlotPpBonus(&mon, 3, 4), CUSTOM_MOVE_EDIT_ERR_OUT_OF_RANGE);
    EXPECT_EQ(CustomMoveEditor_SwapMoveSlots(&mon, 1, 3), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE2), MOVE_PARTING_SHOT);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&mon, 1), 2);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE4), MOVE_FLARE_BLITZ);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&mon, 3), 3);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_PP4), maxPpFlare);

    /* Forget slot 1 (Parting Shot): slots 2 and 3 must shift left with bonuses intact. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 1, MOVE_NONE), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_CountMoves(&mon), 3);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE1), MOVE_FAKE_OUT);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE2), MOVE_KNOCK_OFF);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE3), MOVE_FLARE_BLITZ);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&mon, 2), 3);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE4), MOVE_NONE);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&mon, 3), 0);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_PP4), 0);

    /* Empty slot rejects swap and PP Max toggle. */
    EXPECT_EQ(CustomMoveEditor_SwapMoveSlots(&mon, 0, 3), CUSTOM_MOVE_EDIT_ERR_EMPTY_SLOT);
    EXPECT_EQ(CustomMoveEditor_ToggleSlotPpMax(&mon, 3), CUSTOM_MOVE_EDIT_ERR_EMPTY_SLOT);

    /* Replacing slot 2 with a different move (U-turn) resets slot 2 bonus back to 0. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 2, MOVE_U_TURN), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&mon, 2), 0);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_PP3), GetMovePP(MOVE_U_TURN));

    /* Forget down to 1 move, then verify last-move guard blocks clearing slot 0. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 2, MOVE_NONE), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 1, MOVE_NONE), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_CountMoves(&mon), 1);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 0, MOVE_NONE), CUSTOM_MOVE_EDIT_ERR_LAST_MOVE);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE1), MOVE_FAKE_OUT);

    /* Writing to slot 3 while only 1 move exists compacts into slot 1 with zero gaps. */
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&mon, 3, MOVE_PROTECT), CUSTOM_MOVE_EDIT_OK);
    gSaveBlock3Ptr->custom = savedCustom;
    EXPECT_EQ(CustomMoveEditor_CountMoves(&mon), 2);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE2), MOVE_PROTECT);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE4), MOVE_NONE);
}

TEST("CustomMoveEditor supports direct BoxPokemon edits and rejects invalid or Egg targets")
{
    struct Pokemon srcMon;
    struct Pokemon restoredMon;
    struct BoxPokemon boxMon;
    struct Pokemon emptyMon;
    struct Pokemon eggMon;
    bool32 isEgg = TRUE;

    MakeTestMon(&srcMon, SPECIES_KORAIDON, 50);
    boxMon = srcMon.box;

    /* Mutate BoxPokemon directly and verify persistence through BoxMonToMon. */
    EXPECT_EQ(CustomMoveEditor_SetBoxMoveSlot(&boxMon, 0, MOVE_COLLISION_COURSE), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetBoxMoveSlot(&boxMon, 1, MOVE_SCALE_SHOT), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetBoxMoveSlot(&boxMon, 2, MOVE_FLARE_BLITZ), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_SetBoxMoveSlot(&boxMon, 3, MOVE_PROTECT), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomMoveEditor_MaxAllBoxPp(&boxMon), CUSTOM_MOVE_EDIT_OK);

    BoxMonToMon(&boxMon, &restoredMon);
    EXPECT_EQ(GetMonData(&restoredMon, MON_DATA_MOVE1), MOVE_COLLISION_COURSE);
    EXPECT_EQ(GetMonData(&restoredMon, MON_DATA_MOVE2), MOVE_SCALE_SHOT);
    EXPECT_EQ(GetMonData(&restoredMon, MON_DATA_MOVE3), MOVE_FLARE_BLITZ);
    EXPECT_EQ(GetMonData(&restoredMon, MON_DATA_MOVE4), MOVE_PROTECT);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&restoredMon, 0), 3);
    EXPECT_EQ(CustomMoveEditor_GetSlotPpBonus(&restoredMon, 3), 3);
    EXPECT_EQ(GetMonData(&restoredMon, MON_DATA_PP2), CustomMoveEditor_GetSlotMaxPp(&restoredMon, 1));

    /* Invalid targets (NULL, zeroed/empty mon, Egg, out-of-range slot) fail cleanly. */
    ZeroMonData(&emptyMon);
    MakeTestMon(&eggMon, SPECIES_INCINEROAR, 1);
    SetMonData(&eggMon, MON_DATA_IS_EGG, &isEgg);

    EXPECT_EQ(CustomMoveEditor_CollectCandidates(NULL, CUSTOM_MOVE_SRC_ALL, NULL, 0), 0);
    EXPECT_EQ(CustomMoveEditor_CollectCandidates(&emptyMon, CUSTOM_MOVE_SRC_ALL, NULL, 0), 0);
    EXPECT_EQ(CustomMoveEditor_CollectCandidates(&eggMon, CUSTOM_MOVE_SRC_ALL, NULL, 0), 0);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(NULL, 0, MOVE_PROTECT), CUSTOM_MOVE_EDIT_ERR_INVALID_MON);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&emptyMon, 0, MOVE_PROTECT), CUSTOM_MOVE_EDIT_ERR_INVALID_MON);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&eggMon, 0, MOVE_PROTECT), CUSTOM_MOVE_EDIT_ERR_INVALID_MON);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&restoredMon, 4, MOVE_PROTECT), CUSTOM_MOVE_EDIT_ERR_INVALID_SLOT);
}

TEST("CustomMoveEditor gates CUSTOM_MOVE_SRC_BONUS by BONUS MOVES and keeps vanilla check pure")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon ledian;
    u16 eggCount;
    u16 allCount;
    u8 srcMask = 0;
    u8 ppBefore;

    CustomSave_InitDefaults();
    MakeTestMon(&ledian, SPECIES_LEDIAN, 50);

    // Filter mask includes CUSTOM_MOVE_SRC_BONUS inside Egg and All filters.
    EXPECT_EQ(CUSTOM_MOVE_SRC_BONUS, (1u << 7));
    EXPECT_EQ(CUSTOM_MOVE_SRC_ALL, 0xFFu);
    EXPECT_EQ(CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_EGG), CUSTOM_MOVE_SRC_EGG | CUSTOM_MOVE_SRC_BONUS);

    // OFF: Ledian bonus moves are hidden, unlearnable, and absent from Egg/All filters.
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);
    EXPECT_EQ(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_LEDIAN, MOVE_VICTORY_DANCE), 0u);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_LEDIAN, MOVE_VICTORY_DANCE), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMoveVanilla(SPECIES_LEDIAN, MOVE_VICTORY_DANCE), FALSE);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&ledian, 0, MOVE_VICTORY_DANCE), CUSTOM_MOVE_EDIT_ERR_NOT_LEARNABLE);

    eggCount = CustomMoveEditor_CollectCandidates(&ledian,
                                                  CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_EGG),
                                                  sTestCandidates,
                                                  CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_EQ(CandidateListContains(sTestCandidates, eggCount, MOVE_VICTORY_DANCE, NULL, NULL), FALSE);

    allCount = CustomMoveEditor_CollectCandidates(&ledian,
                                                  CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_ALL),
                                                  sTestCandidates,
                                                  CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_EQ(CandidateListContains(sTestCandidates, allCount, MOVE_VICTORY_DANCE, NULL, NULL), FALSE);

    // ON: all 4 bonus moves appear with CUSTOM_MOVE_SRC_BONUS in both Egg and All filters.
    CustomBalance_SetBonusMovesEnabled(TRUE);
    EXPECT_NE(CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_LEDIAN, MOVE_VICTORY_DANCE) & CUSTOM_MOVE_SRC_BONUS, 0u);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_LEDIAN, MOVE_VICTORY_DANCE), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMoveVanilla(SPECIES_LEDIAN, MOVE_VICTORY_DANCE), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMoveVanilla(SPECIES_INCINEROAR, MOVE_PARTING_SHOT), TRUE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMoveVanilla(SPECIES_NONE, MOVE_TACKLE), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMoveVanilla(SPECIES_LEDIAN, MOVE_NONE), FALSE);

    eggCount = CustomMoveEditor_CollectCandidates(&ledian,
                                                  CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_EGG),
                                                  sTestCandidates,
                                                  CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_EQ(CandidateListContains(sTestCandidates, eggCount, MOVE_VICTORY_DANCE, &srcMask, NULL), TRUE);
    EXPECT_NE(srcMask & CUSTOM_MOVE_SRC_BONUS, 0u);
    EXPECT_EQ(CandidateListContains(sTestCandidates, eggCount, MOVE_ICE_SPINNER, NULL, NULL), TRUE);
    EXPECT_EQ(CandidateListContains(sTestCandidates, eggCount, MOVE_CLOSE_COMBAT, NULL, NULL), TRUE);
    EXPECT_EQ(CandidateListContains(sTestCandidates, eggCount, MOVE_METEOR_MASH, NULL, NULL), TRUE);

    allCount = CustomMoveEditor_CollectCandidates(&ledian,
                                                  CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_ALL),
                                                  sTestCandidates,
                                                  CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_EQ(CandidateListContains(sTestCandidates, allCount, MOVE_VICTORY_DANCE, &srcMask, NULL), TRUE);
    EXPECT_NE(srcMask & CUSTOM_MOVE_SRC_BONUS, 0u);

    // Teach bonus move while ON, then turn OFF: move ID and PP must stay completely intact.
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&ledian, 0, MOVE_VICTORY_DANCE), CUSTOM_MOVE_EDIT_OK);
    ppBefore = GetMonData(&ledian, MON_DATA_PP1);
    EXPECT_GT(ppBefore, 0u);

    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetMonData(&ledian, MON_DATA_MOVE1), MOVE_VICTORY_DANCE);
    EXPECT_EQ(GetMonData(&ledian, MON_DATA_PP1), ppBefore);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_LEDIAN, MOVE_VICTORY_DANCE), FALSE);

    gSaveBlock3Ptr->custom = savedCustom;
}

TEST("CustomMoveEditor exposes all Partner and Cosplay moves on Partner Pikachu and Partner Eevee")
{
    static const u16 sPikaPartnerMoves[] = {
        MOVE_ZIPPY_ZAP, MOVE_SPLISHY_SPLASH, MOVE_FLOATY_FALL, MOVE_PIKA_PAPOW,
        MOVE_METEOR_MASH, MOVE_ICICLE_CRASH, MOVE_DRAINING_KISS, MOVE_ELECTRIC_TERRAIN, MOVE_FLYING_PRESS,
        MOVE_VOLT_TACKLE,
    };
    static const u16 sEeveePartnerMoves[] = {
        MOVE_BOUNCY_BUBBLE, MOVE_BUZZY_BUZZ, MOVE_SIZZLY_SLIDE, MOVE_GLITZY_GLOW,
        MOVE_BADDY_BAD, MOVE_SAPPY_SEED, MOVE_FREEZY_FROST, MOVE_SPARKLY_SWIRL, MOVE_VEEVEE_VOLLEY,
        MOVE_LAST_RESORT,
    };
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sPikaPartnerMoves); i++)
        EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_PIKACHU_STARTER, sPikaPartnerMoves[i]), TRUE);

    for (i = 0; i < ARRAY_COUNT(sEeveePartnerMoves); i++)
        EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_EEVEE_STARTER, sEeveePartnerMoves[i]), TRUE);

    // Regular Pikachu should not gain Partner Pikachu's signature moves.
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_PIKACHU, MOVE_ZIPPY_ZAP), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_EEVEE, MOVE_BOUNCY_BUBBLE), FALSE);
}

TEST("CustomMoveEditor inherits pre-evolution bonus moves cleanly under BONUS MOVES toggle")
{
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct Pokemon arcanine;
    struct Pokemon urshifu;
    struct Pokemon solgaleo;
    u16 count;
    u8 srcMask = 0;

    CustomSave_InitDefaults();
    MakeTestMon(&arcanine, SPECIES_ARCANINE, 50);
    MakeTestMon(&urshifu, SPECIES_URSHIFU_SINGLE_STRIKE, 50);
    MakeTestMon(&solgaleo, SPECIES_SOLGALEO, 50);

    // OFF: inherited pre-evo bonus moves are hidden and unlearnable; vanilla remains pure.
    EXPECT_EQ(CustomBalance_IsBonusMovesActive(), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_ARCANINE, MOVE_SLACK_OFF), FALSE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMoveVanilla(SPECIES_ARCANINE, MOVE_SLACK_OFF), FALSE);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&arcanine, 0, MOVE_SLACK_OFF), CUSTOM_MOVE_EDIT_ERR_NOT_LEARNABLE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_URSHIFU_SINGLE_STRIKE, MOVE_POWER_UP_PUNCH), FALSE);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&urshifu, 0, MOVE_POWER_UP_PUNCH), CUSTOM_MOVE_EDIT_ERR_NOT_LEARNABLE);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SOLGALEO, MOVE_RECOVER), FALSE);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&solgaleo, 0, MOVE_RECOVER), CUSTOM_MOVE_EDIT_ERR_NOT_LEARNABLE);

    // ON: inherited pre-evo bonus moves carry CUSTOM_MOVE_SRC_BONUS | CUSTOM_MOVE_SRC_PRE_EVO.
    CustomBalance_SetBonusMovesEnabled(TRUE);
    srcMask = CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_ARCANINE, MOVE_SLACK_OFF);
    EXPECT_EQ(srcMask, (u8)(CUSTOM_MOVE_SRC_BONUS | CUSTOM_MOVE_SRC_PRE_EVO));
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMoveVanilla(SPECIES_ARCANINE, MOVE_SLACK_OFF), FALSE);

    // Own bonus move on evolved species keeps CUSTOM_MOVE_SRC_BONUS without PRE_EVO.
    srcMask = CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_ARCANINE, MOVE_PARTING_SHOT);
    EXPECT_EQ(srcMask, (u8)CUSTOM_MOVE_SRC_BONUS);

    // Pre-evo bonus move already vanilla-learnable on evolved species must NOT gain BONUS flag.
    srcMask = CustomMoveEditor_GetSpeciesMoveSourceMask(SPECIES_ARCANINE, MOVE_EXTREME_SPEED);
    EXPECT_NE(srcMask, 0u);
    EXPECT_EQ(srcMask & CUSTOM_MOVE_SRC_BONUS, 0u);

    // Inherited bonus move appears under ALL, LEVEL (pre-evo), and EGG (bonus) filters.
    count = CustomMoveEditor_CollectCandidates(&arcanine,
                                               CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_LEVEL),
                                               sTestCandidates,
                                               CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_EQ(CandidateListContains(sTestCandidates, count, MOVE_SLACK_OFF, &srcMask, NULL), TRUE);
    EXPECT_EQ(srcMask, (u8)(CUSTOM_MOVE_SRC_BONUS | CUSTOM_MOVE_SRC_PRE_EVO));

    count = CustomMoveEditor_CollectCandidates(&arcanine,
                                               CustomMoveEditor_GetFilterMask(CUSTOM_MOVE_FILTER_EGG),
                                               sTestCandidates,
                                               CUSTOM_MOVE_EDITOR_MAX_CANDIDATES);
    EXPECT_EQ(CandidateListContains(sTestCandidates, count, MOVE_SLACK_OFF, &srcMask, NULL), TRUE);
    EXPECT_EQ(srcMask, (u8)(CUSTOM_MOVE_SRC_BONUS | CUSTOM_MOVE_SRC_PRE_EVO));

    // Evolved species with own bonus moves (Urshifu) and own=0 evolution (Solgaleo) learn inherited
    // pre-evo bonus moves while ON, and keep them locked non-destructively when OFF.
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&urshifu, 0, MOVE_POWER_UP_PUNCH), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_URSHIFU_SINGLE_STRIKE, MOVE_POWER_UP_PUNCH), FALSE);
    EXPECT_EQ(CustomMoveEditor_SetMoveSlot(&solgaleo, 0, MOVE_RECOVER), CUSTOM_MOVE_EDIT_OK);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_SOLGALEO, MOVE_RECOVER), FALSE);

    CustomBalance_SetBonusMovesEnabled(FALSE);
    EXPECT_EQ(GetMonData(&urshifu, MON_DATA_MOVE1), MOVE_POWER_UP_PUNCH);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_URSHIFU_SINGLE_STRIKE, MOVE_POWER_UP_PUNCH), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_URSHIFU_SINGLE_STRIKE, MOVE_POWER_UP_PUNCH), TRUE);
    EXPECT_EQ(GetMonData(&solgaleo, MON_DATA_MOVE1), MOVE_RECOVER);
    EXPECT_EQ(CustomMoveEditor_CanSpeciesLearnMove(SPECIES_SOLGALEO, MOVE_RECOVER), FALSE);
    EXPECT_EQ(CustomBalance_IsDisallowedBonusMove(SPECIES_SOLGALEO, MOVE_RECOVER), TRUE);

    gSaveBlock3Ptr->custom = savedCustom;
}
