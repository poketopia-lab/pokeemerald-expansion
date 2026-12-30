#include "global.h"
#include "battle.h"
#include "battle_dynamax.h"
#include "battle_main.h"
#include "battle_z_move.h"
#include "data.h"
#include "event_data.h"
#include "fpmath.h"
#include "main.h"
#include "malloc.h"
#include "move.h"
#include "pokemon.h"
#include "sound.h"
#include "task.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/battle_z_move_effects.h"
#include "constants/form_change_types.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokedex.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/balance.h"
#if CUSTOM_COLOSSEUM
#include "custom/colosseum.h"
#endif
#include "custom/mgba_ext.h"
#include "custom/move_editor.h"
#include "custom/passive.h"
#include "custom/pokedex_ui.h"
#include "custom/poketopia_home.h"
#include "custom/species_rank.h"

#if CUSTOM_POKEDEX_HD_UI && CUSTOM_MGBA_EXT

/* Maximum distinct battle-form catalog entries allocated on heap while HPTK is open. */
#define POKEDEX_MAX_LIST_ENTRIES     1536u
/* Visible form rows per page on Tab 2 (8 rows fit cleanly in y=218..400). */
#define POKEDEX_FORM_PAGE_SIZE       8u
/* Hard cap on dynamically enumerated forms per species (fits comfortably in u8). */
#define POKEDEX_MAX_DYNAMIC_FORMS    200u

/* Smooth live D-Pad repeat timing (tuned slower than vanilla 5-frame repeat). */
#define POKEDEX_REPEAT_INITIAL_DELAY 18u
#define POKEDEX_REPEAT_STEP_DELAY    8u
#define POKEDEX_PAGE_JUMP_STEP       10u

/* Encoded defensive type-effectiveness multipliers (quarter-step fixed scale). */
#define POKEDEX_EFF_IMMUNE           0u  /* 0x    */
#define POKEDEX_EFF_QUARTER          1u  /* 0.25x */
#define POKEDEX_EFF_HALF             2u  /* 0.5x  */
#define POKEDEX_EFF_NEUTRAL          4u  /* 1x    */
#define POKEDEX_EFF_DOUBLE           8u  /* 2x    */
#define POKEDEX_EFF_QUAD             16u /* 4x    */

#define LIST_ITEM_FLAG_OPPONENT      (1u << 0)
#define LIST_ITEM_FLAG_ALLOW_FORMS   (1u << 1)

struct PokedexBattleItem
{
    u16 species;
    u8 flags;
    u8 pad;
};

struct PokedexEvoHistoryFrame
{
    u16 species;
    u16 listCursor;
    u16 listScroll;
    u8 formIndex;
    u8 activeTab;
};

/*
 * Lean EWRAM state (~240 B static). Full NatDex list buffer (2,112 B) is heap-allocated
 * only while FULL / TRAINING_JUMP is open and freed immediately on exit; BATTLE_RESTRICTED
 * uses the fixed 48 B battleList[] with zero heap allocation during combat.
 */
struct PokedexUiState
{
    bool8 active;
    bool8 standaloneFromHome;
    u8 mode;               /* enum CustomMgbaPokedexMode */
    u8 focusPane;          /* enum CustomMgbaPokedexFocusPane */
    u8 activeTab;          /* enum CustomMgbaPokedexTab */
    u8 sortMode;           /* enum CustomMgbaPokedexSortMode */
    u8 rankRuleAxis;       /* enum CustomMgbaPokedexRuleAxis */
    u8 rankGimmickAxis;    /* enum CustomMgbaPokedexGimmickAxis, or 0x80|mask in BATTLE_RESTRICTED */
    u8 battleGimmickMask;  /* Exact allowedGimmickMask locked in BATTLE_RESTRICTED */
    u8 moveFilter;         /* enum CustomMgbaPokedexMoveFilter */
    u8 formIndex;
    u8 formCount;
    u8 formListScroll;     /* Page-aligned top form index on Tab 2 (multiple of POKEDEX_FORM_PAGE_SIZE) */
    bool8 draftDirty;
    bool8 canReturnHome;
    bool8 confirmHomeOpen;
    bool8 confirmHomeYes;  /* FALSE = safe default (No), TRUE = Yes */
    bool8 moveDetailOpen;
    u8 abilityCursor;      /* Active slot index on Tab 0 detail focus (0=Ab1, 1=Ab2, 2=Hidden, 3=Passive) */
    bool8 abilityDetailOpen;
    u8 evoCount;
    u8 evoFormCursor;      /* Cursor across [0 .. evoCount + formCount - 1] on Tab 2 */
    u8 evoHistoryDepth;
    u8 exitResult;         /* enum CustomPokedexExitResult */
    u8 repeatTimer;
    u16 repeatDir;
    u16 prevVkeys;
    u16 listCount;
    u16 listCursor;
    u16 listScroll;
    u16 originSpecies;     /* Edited species in TRAINING_JUMP */
    u16 originBaseSpecies; /* Base species matched in left list for pin display */
    u16 moveCount;
    u16 moveCursor;
    u16 moveScroll;
    u16 cachedMoveSpecies;
    u8 cachedMoveFilter;
    u8 cachedMoveModeMask;
    u16 *heapListSpecies;  /* Heap-allocated base species array (NULL when closed or BATTLE_RESTRICTED) */
    struct PokedexEvoHistoryFrame evoHistory[CUSTOM_POKEDEX_EVO_HISTORY_MAX];
    struct PokedexBattleItem battleList[CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES];
};

static EWRAM_DATA struct PokedexUiState sPokedex = {0};

/* -------------------------------------------------------------------------
 * Species, List Access, Rank, Balance, Form, and Evolution Helpers
 * ------------------------------------------------------------------------- */

static void FreeHeapList(void)
{
    if (sPokedex.heapListSpecies != NULL)
    {
        Free(sPokedex.heapListSpecies);
        sPokedex.heapListSpecies = NULL;
    }
}

/*
 * Reads the species ID at `index` in the active list (heap array in FULL/TRAINING_JUMP,
 * fixed battleList[] in BATTLE_RESTRICTED, or NatDex fallback if heap allocation failed).
 */
static u16 GetListSpeciesAt(u16 index)
{
    if (index >= sPokedex.listCount)
        return SPECIES_NONE;
    if (sPokedex.mode == CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
        return (index < CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES) ? sPokedex.battleList[index].species : SPECIES_NONE;
    if (sPokedex.heapListSpecies != NULL)
        return sPokedex.heapListSpecies[index];
    return (u16)NationalPokedexNumToSpecies((enum NationalDexOrder)(index + 1u));
}

/*
 * Reads LIST_ITEM_FLAG_* for entry `index`.
 */
static u8 GetListFlagsAt(u16 index)
{
    if (index >= sPokedex.listCount)
        return 0u;
    if (sPokedex.mode == CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
        return (index < CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES) ? sPokedex.battleList[index].flags : 0u;
    return LIST_ITEM_FLAG_ALLOW_FORMS;
}

/*
 * Resolves the canonical base species ID for any form species via formSpeciesIdTable[0].
 */
static enum Species ResolveBaseSpecies(enum Species species)
{
    const u16 *formTable;

    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return SPECIES_NONE;

    formTable = GetSpeciesFormTable(species);
    if (formTable != NULL && formTable[0] != FORM_SPECIES_END && formTable[0] < NUM_SPECIES)
        return (enum Species)formTable[0];

    return species;
}

/*
 * Returns the canonical visual default form shown in the Pokedex catalog and
 * initially selected for cosmetic-form families whose official representative
 * artwork differs from formSpeciesIdTable[0]:
 *   - Unown    -> SPECIES_UNOWN_F (official Pokedex artwork default)
 *   - Vivillon -> SPECIES_VIVILLON_MEADOW (index 6, pink Meadow pattern)
 */
static enum Species GetPokedexDisplayDefaultSpecies(enum Species baseSpecies)
{
    if (baseSpecies == SPECIES_UNOWN && IsSpeciesEnabled(SPECIES_UNOWN_F))
        return SPECIES_UNOWN_F;
    if (baseSpecies == SPECIES_VIVILLON_ICY_SNOW && IsSpeciesEnabled(SPECIES_VIVILLON_MEADOW))
        return SPECIES_VIVILLON_MEADOW;
    return baseSpecies;
}

/*
 * Returns CustomSpeciesRank flags for display, inheriting base-form Scout
 * eligibility on cosmetic display-default forms (Unown-F, Vivillon-Meadow).
 */
static u8 GetDisplayRankFlags(enum Species species)
{
    enum Species baseSpecies = ResolveBaseSpecies(species);

    if (species == GetPokedexDisplayDefaultSpecies(baseSpecies))
        return CustomSpeciesRank_GetFlags(baseSpecies);
    return CustomSpeciesRank_GetFlags(species);
}

/*
 * Maps an HPTK gimmick selector enum value (or 0x80|mask battle bitmask)
 * to the CustomSpeciesRank gimmick bitmask.
 */
static u8 GetGimmickMaskForAxis(u8 gimmickAxis)
{
    if ((gimmickAxis & 0x80u) != 0u)
        return (u8)(gimmickAxis & 0x7Fu);

    switch (gimmickAxis)
    {
    case CUSTOM_POKEDEX_GIMMICK_MEGA:
        return CUSTOM_SPECIES_RANK_GIMMICK_MEGA;
    case CUSTOM_POKEDEX_GIMMICK_ZMOVE:
        return (u8)(CUSTOM_SPECIES_RANK_GIMMICK_Z | CUSTOM_SPECIES_RANK_GIMMICK_ULTRA);
    case CUSTOM_POKEDEX_GIMMICK_DYNAMAX:
        return CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX;
    case CUSTOM_POKEDEX_GIMMICK_TERA:
        return CUSTOM_SPECIES_RANK_GIMMICK_TERA;
    case CUSTOM_POKEDEX_GIMMICK_NONE:
        return CUSTOM_SPECIES_RANK_GIMMICK_NONE;
    case CUSTOM_POKEDEX_GIMMICK_ALL:
    default:
        return CUSTOM_SPECIES_RANK_GIMMICK_ALL;
    }
}

/*
 * Returns the active gimmick bitmask governing both rank scoring and form visibility.
 */
static u8 GetActiveGimmickMask(void)
{
    return (sPokedex.mode == CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
        ? sPokedex.battleGimmickMask
        : GetGimmickMaskForAxis(sPokedex.rankGimmickAxis);
}

/*
 * Returns TRUE when `sp` can participate under `gMask`.
 * - Mega / Primal require GIMMICK_MEGA
 * - Ultra Burst (Ultra Necrozma) requires GIMMICK_Z | GIMMICK_ULTRA
 * - Gigantamax / Eternamax require GIMMICK_DYNAMAX
 * - Terapagos Stellar & Ogerpon Tera masks require GIMMICK_TERA
 *   (Terapagos Terastal activates via Tera Shift without Terastallization, so it stays visible).
 */
static bool32 IsSpeciesAllowedForGimmickMask(enum Species sp, u8 gMask)
{
    if (sp == SPECIES_NONE || (u32)sp >= NUM_SPECIES)
        return FALSE;

    if (gSpeciesInfo[sp].isMegaEvolution || gSpeciesInfo[sp].isPrimalReversion)
        return (gMask & CUSTOM_SPECIES_RANK_GIMMICK_MEGA) != 0u;

    if (gSpeciesInfo[sp].isUltraBurst)
        return (gMask & (CUSTOM_SPECIES_RANK_GIMMICK_Z | CUSTOM_SPECIES_RANK_GIMMICK_ULTRA)) != 0u;

    if (gSpeciesInfo[sp].isGigantamax || sp == SPECIES_ETERNATUS_ETERNAMAX)
        return (gMask & CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX) != 0u;

    if (sp == SPECIES_TERAPAGOS_STELLAR
     || sp == SPECIES_OGERPON_TEAL_TERA
     || sp == SPECIES_OGERPON_WELLSPRING_TERA
     || sp == SPECIES_OGERPON_HEARTHFLAME_TERA
     || sp == SPECIES_OGERPON_CORNERSTONE_TERA)
        return (gMask & CUSTOM_SPECIES_RANK_GIMMICK_TERA) != 0u;

    return TRUE;
}

/*
 * Picks the narrowest gimmick axis that allows `sp` when opening HPTK directly
 * on a gimmick-locked form (defaults to CUSTOM_POKEDEX_GIMMICK_NONE for normal forms).
 */
static u8 DefaultGimmickAxisForSpecies(enum Species sp)
{
    if (sp == SPECIES_NONE || (u32)sp >= NUM_SPECIES)
        return CUSTOM_POKEDEX_GIMMICK_NONE;
    if (gSpeciesInfo[sp].isMegaEvolution || gSpeciesInfo[sp].isPrimalReversion)
        return CUSTOM_POKEDEX_GIMMICK_MEGA;
    if (gSpeciesInfo[sp].isUltraBurst)
        return CUSTOM_POKEDEX_GIMMICK_ZMOVE;
    if (gSpeciesInfo[sp].isGigantamax || sp == SPECIES_ETERNATUS_ETERNAMAX)
        return CUSTOM_POKEDEX_GIMMICK_DYNAMAX;
    if (sp == SPECIES_TERAPAGOS_STELLAR
     || sp == SPECIES_OGERPON_TEAL_TERA
     || sp == SPECIES_OGERPON_WELLSPRING_TERA
     || sp == SPECIES_OGERPON_HEARTHFLAME_TERA
     || sp == SPECIES_OGERPON_CORNERSTONE_TERA)
        return CUSTOM_POKEDEX_GIMMICK_TERA;
    return CUSTOM_POKEDEX_GIMMICK_NONE;
}

/*
 * Detects the active match's live battle regulation (Singles/Doubles, Normal/Inverse,
 * and allowedGimmickMask from CustomColosseum when active) so BATTLE_RESTRICTED locks
 * every displayed species rank and cost strictly to the current match.
 */
static void ResolveActiveBattleRegulation(u8 *outRuleAxis, u8 *outGimmickAxis, u8 *outGimmickMask)
{
    bool32 isDoubles = ((gBattleTypeFlags & BATTLE_TYPE_DOUBLE) != 0);
    bool32 isInverse = FlagGet(B_FLAG_INVERSE_BATTLE);
    u8 gMask = CUSTOM_SPECIES_RANK_GIMMICK_ALL;
    u8 coreBits = (u8)(CUSTOM_SPECIES_RANK_GIMMICK_MEGA
                     | CUSTOM_SPECIES_RANK_GIMMICK_Z
                     | CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX
                     | CUSTOM_SPECIES_RANK_GIMMICK_TERA);

#if CUSTOM_COLOSSEUM
    if (CustomColosseum_IsBattleActive())
    {
        const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
        if (run != NULL)
            gMask = run->activeGimmickMask;
    }
#endif

    *outRuleAxis = isDoubles
        ? (isInverse ? CUSTOM_POKEDEX_RULE_D_INVERSE : CUSTOM_POKEDEX_RULE_DOUBLES)
        : (isInverse ? CUSTOM_POKEDEX_RULE_S_INVERSE : CUSTOM_POKEDEX_RULE_SINGLES);
    *outGimmickMask = gMask;

    if (gMask == CUSTOM_SPECIES_RANK_GIMMICK_NONE)
        *outGimmickAxis = CUSTOM_POKEDEX_GIMMICK_NONE;
    else if (gMask == CUSTOM_SPECIES_RANK_GIMMICK_MEGA)
        *outGimmickAxis = CUSTOM_POKEDEX_GIMMICK_MEGA;
    else if (gMask == CUSTOM_SPECIES_RANK_GIMMICK_Z
          || gMask == (u8)(CUSTOM_SPECIES_RANK_GIMMICK_Z | CUSTOM_SPECIES_RANK_GIMMICK_ULTRA))
        *outGimmickAxis = CUSTOM_POKEDEX_GIMMICK_ZMOVE;
    else if (gMask == CUSTOM_SPECIES_RANK_GIMMICK_DYNAMAX)
        *outGimmickAxis = CUSTOM_POKEDEX_GIMMICK_DYNAMAX;
    else if (gMask == CUSTOM_SPECIES_RANK_GIMMICK_TERA)
        *outGimmickAxis = CUSTOM_POKEDEX_GIMMICK_TERA;
    else if ((gMask & coreBits) == coreBits)
        *outGimmickAxis = CUSTOM_POKEDEX_GIMMICK_ALL;
    else
        *outGimmickAxis = (u8)(0x80u | (gMask & 0x7Fu));
}

/*
 * Queries the quarter-point species rank cost for a specific HPTK (format x gimmick) context.
 * For ANCHOR format, returns max(Singles, Doubles) under the requested gimmick mask.
 */
static u8 GetCostForRuleAxis(enum Species species, u8 ruleAxis, u8 gimmickAxis)
{
    u8 gMask;

    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return 0u;

    gMask = (sPokedex.mode == CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
        ? sPokedex.battleGimmickMask
        : GetGimmickMaskForAxis(gimmickAxis);
    switch (ruleAxis)
    {
    case CUSTOM_POKEDEX_RULE_SINGLES:
        return CustomSpeciesRank_GetCostQuarterForContext(species, FALSE, FALSE, gMask);
    case CUSTOM_POKEDEX_RULE_DOUBLES:
        return CustomSpeciesRank_GetCostQuarterForContext(species, TRUE, FALSE, gMask);
    case CUSTOM_POKEDEX_RULE_S_INVERSE:
        return CustomSpeciesRank_GetCostQuarterForContext(species, FALSE, TRUE, gMask);
    case CUSTOM_POKEDEX_RULE_D_INVERSE:
        return CustomSpeciesRank_GetCostQuarterForContext(species, TRUE, TRUE, gMask);
    case CUSTOM_POKEDEX_RULE_ANCHOR:
    default:
    {
        u8 cs, cd;
        if (gMask == CUSTOM_SPECIES_RANK_GIMMICK_NONE)
            return CustomSpeciesRank_GetBaseCostQuarter(species);
        cs = CustomSpeciesRank_GetCostQuarterForContext(species, FALSE, FALSE, gMask);
        cd = CustomSpeciesRank_GetCostQuarterForContext(species, TRUE, FALSE, gMask);
        return (cs >= cd) ? cs : cd;
    }
    }
}

/*
 * Computes the effective Base Stat Total (BST) of `species` under active Balance options.
 */
static u16 ComputeEffectiveBst(enum Species species)
{
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return 0u;

    return (u16)(GetSpeciesBaseHP(species)
               + GetSpeciesBaseAttack(species)
               + GetSpeciesBaseDefense(species)
               + GetSpeciesBaseSpAttack(species)
               + GetSpeciesBaseSpDefense(species)
               + GetSpeciesBaseSpeed(species));
}

/*
 * Computes the per-category active Balance modification bitmask (CUSTOM_POKEDEX_MOD_*)
 * for `species` under the currently enabled option toggles.
 *
 * Params:
 *   species - Species ID to inspect.
 * Returns:
 *   Bitmask of CUSTOM_POKEDEX_MOD_* bits; 0 when `species` is invalid or has no
 *   active balance modifications under current options.
 */
static u8 GetActiveBalanceModMask(enum Species species)
{
    u8 mask = 0u;
    u32 i;

    // Invalid or out-of-range species has no modifications.
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return 0u;

#if CUSTOM_BALANCE
    // Stats and Types are governed by the Balance Stats/Types toggle.
    if (CustomBalance_IsStatsTypesActive())
    {
        if (GetSpeciesBaseHP(species) != gSpeciesInfo[species].baseHP
         || GetSpeciesBaseAttack(species) != gSpeciesInfo[species].baseAttack
         || GetSpeciesBaseDefense(species) != gSpeciesInfo[species].baseDefense
         || GetSpeciesBaseSpAttack(species) != gSpeciesInfo[species].baseSpAttack
         || GetSpeciesBaseSpDefense(species) != gSpeciesInfo[species].baseSpDefense
         || GetSpeciesBaseSpeed(species) != gSpeciesInfo[species].baseSpeed)
            mask |= CUSTOM_POKEDEX_MOD_STATS;

        if (GetSpeciesType(species, 0) != gSpeciesInfo[species].types[0]
         || GetSpeciesType(species, 1) != gSpeciesInfo[species].types[1])
            mask |= CUSTOM_POKEDEX_MOD_TYPES;
    }

    // Ability slot overrides and species form-change table overrides share the Balance Abilities toggle.
    if (CustomBalance_IsAbilitiesActive())
    {
        for (i = 0; i < NUM_ABILITY_SLOTS; i++)
        {
            if (GetSpeciesAbility(species, (u8)i) != gSpeciesInfo[species].abilities[i])
            {
                mask |= CUSTOM_POKEDEX_MOD_ABILITIES;
                break;
            }
        }
        if (CustomBalance_GetSpeciesFormChanges(species, gSpeciesInfo[species].formChangeTable)
         != gSpeciesInfo[species].formChangeTable)
            mask |= CUSTOM_POKEDEX_MOD_FORM_CHANGE;
    }

    // Bonus learnset additions (own or inherited from a pre-evolution) follow the Bonus Moves toggle.
    if (CustomBalance_IsBonusMovesActive() && CustomBalance_SpeciesHasEffectiveBonusMovesFast(species))
        mask |= CUSTOM_POKEDEX_MOD_BONUS_MOVES;
#else
    (void)i;
#endif

    // Non-zero only when at least one active balance layer modifies this species.
    return mask;
}

/*
 * Reports whether a vanilla ability's runtime battle specification is modified
 * for `species` under currently active Balance Abilities or Champions options.
 * Newly added custom abilities (ABILITY_CUSTOM_*) are intentionally excluded
 * because they have no vanilla baseline to differ from.
 *
 * Params:
 *   species - Species owning the ability (used for species-scoped Zen Mode).
 *   ability - Ability enum to inspect.
 * Returns:
 *   TRUE when a vanilla ability has an active spec override; FALSE otherwise.
 */
static bool32 IsVanillaAbilitySpecModified(enum Species species, enum Ability ability)
{
    // Empty slot has no specification.
    if (ability == ABILITY_NONE)
        return FALSE;

    // Newly added custom abilities are not vanilla-modified abilities.
#ifdef ABILITY_CUSTOM_FIRST
    if (ability >= ABILITY_CUSTOM_FIRST)
        return FALSE;
#endif

#if CUSTOM_BALANCE
    // Balance Abilities spec overrides (Forecast priority, Victory Star acc/crit, Standard Darmanitan Zen Mode).
    if (CustomBalance_IsAbilitiesActive())
    {
        if (ability == ABILITY_FORECAST || ability == ABILITY_VICTORY_STAR)
            return TRUE;
#if P_FAMILY_DARUMAKA
        if (ability == ABILITY_ZEN_MODE
         && (species == SPECIES_DARMANITAN_STANDARD || species == SPECIES_DARMANITAN_ZEN))
            return TRUE;
#endif
    }

    // Champions Mode upstream GEN_CHAMPIONS ability spec overrides + 2.0x Toxic Boost.
    if (CustomBalance_IsChampionsModeActive())
    {
        switch (ability)
        {
        case ABILITY_RUN_AWAY:
        case ABILITY_SHEER_FORCE:
        case ABILITY_TOXIC_BOOST:
        case ABILITY_WIMP_OUT:
        case ABILITY_EMERGENCY_EXIT:
        case ABILITY_UNSEEN_FIST:
        case ABILITY_PIERCING_DRILL:
            return TRUE;
        default:
            break;
        }
    }
#else
    (void)species;
#endif

    // Unmodified vanilla ability under current toggles.
    return FALSE;
}

/*
 * Resolves the effective ability ID displayed in Tab 0 slot `slot`
 * (0 = Ability 1, 1 = Ability 2, 2 = Hidden, 3 = Passive when Passive option is ON).
 *
 * Params:
 *   species - Species currently displayed in the right pane.
 *   slot    - Slot index in [0..3].
 * Returns:
 *   Effective Ability enum for the slot, or ABILITY_NONE when empty/disabled/invalid.
 */
static enum Ability GetTab0AbilityAtSlot(enum Species species, u8 slot)
{
    // Invalid species cannot expose any ability slot.
    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return ABILITY_NONE;

    // Normal and hidden ability slots (0..2).
    if (slot < NUM_ABILITY_SLOTS)
        return GetSpeciesAbility(species, slot);

    // Passive ability slot (3) is focusable strictly when Passive option is ON.
    if (slot == NUM_ABILITY_SLOTS)
    {
#if CUSTOM_PASSIVE_ABILITY
        if (CustomPassive_IsEnabled())
            return CustomPassive_GetSpeciesPassive(species);
#endif
        return ABILITY_NONE;
    }

    // Out-of-range slot index.
    return ABILITY_NONE;
}

/*
 * Finds the first populated Tab 0 ability slot for `species` (preferring Ability 1).
 *
 * Params:
 *   species - Species to inspect.
 * Returns:
 *   Slot index [0..3], or 0xFF when no ability slot is populated.
 */
static u8 FindFirstValidTab0Ability(enum Species species)
{
    u8 slot;

    for (slot = 0u; slot <= NUM_ABILITY_SLOTS; slot++)
    {
        if (GetTab0AbilityAtSlot(species, slot) != ABILITY_NONE)
            return slot;
    }

    // No focusable ability slot exists for this species.
    return 0xFFu;
}

/*
 * Steps the Tab 0 ability cursor forward (+1) or backward (-1), skipping empty
 * slots and wrapping across populated slots [0..3].
 *
 * Params:
 *   species - Species currently displayed.
 *   current - Current cursor slot [0..3].
 *   delta   - Step direction (+1 for down, -1 for up).
 * Returns:
 *   Next valid slot index, or `current` if fewer than 2 slots are populated.
 */
static u8 StepTab0AbilityCursor(enum Species species, u8 current, s32 delta)
{
    u8 stepCount = (u8)(NUM_ABILITY_SLOTS + 1u);
    u8 idx = (current < stepCount) ? current : 0u;
    u8 tries;

    // Zero delta leaves cursor unchanged.
    if (delta == 0)
        return idx;

    for (tries = 0u; tries < stepCount; tries++)
    {
        idx = (delta > 0)
            ? (u8)((idx + 1u) % stepCount)
            : (u8)((idx == 0u) ? (stepCount - 1u) : (idx - 1u));
        if (GetTab0AbilityAtSlot(species, idx) != ABILITY_NONE)
            return idx;
    }

    // Fallback when no populated slot was found.
    return current;
}

/*
 * Looks up the trigger item (Mega Stone, Rusted Sword/Shield, Orb, etc.) for `formSpecies`
 * inside `baseSpecies`'s formChangeTable.
 */
static enum Item FindFormTriggerItem(enum Species baseSpecies, enum Species formSpecies)
{
    const struct FormChange *changes;
    u32 i;

    if (baseSpecies == SPECIES_NONE || formSpecies == SPECIES_NONE || baseSpecies == formSpecies)
        return ITEM_NONE;

    changes = GetSpeciesFormChanges(baseSpecies);
    if (changes == NULL)
        return ITEM_NONE;

    for (i = 0; changes[i].method != FORM_CHANGE_TERMINATOR; i++)
    {
        if (changes[i].targetSpecies != formSpecies)
            continue;

        switch (changes[i].method)
        {
        case FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM:
        case FORM_CHANGE_BATTLE_PRIMAL_REVERSION:
        case FORM_CHANGE_BATTLE_ULTRA_BURST:
        case FORM_CHANGE_BEGIN_BATTLE:
        case FORM_CHANGE_ITEM_HOLD:
        case FORM_CHANGE_ITEM_USE:
            if (changes[i].param1 > ITEM_NONE && changes[i].param1 < ITEMS_COUNT)
                return (enum Item)changes[i].param1;
            break;
        default:
            break;
        }
    }

    return ITEM_NONE;
}

/*
 * Classifies a form species into enum CustomMgbaPokedexFormKind for badge rendering.
 */
static u8 ClassifyFormKind(enum Species baseSpecies, enum Species formSpecies)
{
    const struct FormChange *changes;
    u32 i;

    if (formSpecies == GetPokedexDisplayDefaultSpecies(baseSpecies))
        return CUSTOM_POKEDEX_FORM_BASE;
    if (gSpeciesInfo[formSpecies].isMegaEvolution
     || gSpeciesInfo[formSpecies].isPrimalReversion
     || gSpeciesInfo[formSpecies].isUltraBurst)
        return CUSTOM_POKEDEX_FORM_MEGA;
    if (gSpeciesInfo[formSpecies].isGigantamax)
        return CUSTOM_POKEDEX_FORM_GMAX;
    if (gSpeciesInfo[formSpecies].isAlolanForm
     || gSpeciesInfo[formSpecies].isGalarianForm
     || gSpeciesInfo[formSpecies].isHisuianForm
     || gSpeciesInfo[formSpecies].isPaldeanForm)
        return CUSTOM_POKEDEX_FORM_REGIONAL;

    changes = GetSpeciesFormChanges(baseSpecies);
    if (changes != NULL)
    {
        for (i = 0; changes[i].method != FORM_CHANGE_TERMINATOR; i++)
        {
            if (changes[i].targetSpecies == formSpecies)
            {
                if (changes[i].method == FORM_CHANGE_BEGIN_BATTLE
                 || changes[i].method == FORM_CHANGE_BATTLE_HP_PERCENT_TURN_END
                 || changes[i].method == FORM_CHANGE_BATTLE_HP_PERCENT_SEND_OUT
                 || changes[i].method == FORM_CHANGE_BATTLE_HP_PERCENT_DURING_MOVE
                 || changes[i].method == FORM_CHANGE_BATTLE_BEFORE_MOVE_CATEGORY
                 || changes[i].method == FORM_CHANGE_BATTLE_BEFORE_MOVE
                 || changes[i].method == FORM_CHANGE_BATTLE_AFTER_MOVE
                 || changes[i].method == FORM_CHANGE_BATTLE_WEATHER
                 || changes[i].method == FORM_CHANGE_BATTLE_SWITCH_IN
                 || changes[i].method == FORM_CHANGE_BATTLE_SWITCH_OUT
                 || changes[i].method == FORM_CHANGE_BATTLE_TURN_END
                 || changes[i].method == FORM_CHANGE_BATTLE_BOND
                 || changes[i].method == FORM_CHANGE_BATTLE_TERASTALLIZATION
                 || changes[i].method == FORM_CHANGE_BATTLE_GIGANTAMAX)
                    return CUSTOM_POKEDEX_FORM_BATTLE;
            }
        }
    }

    return CUSTOM_POKEDEX_FORM_OTHER;
}

/*
 * Populates sPokedex.formSpecies[0..formCount-1] for the currently selected list entry,
 * enforcing the BATTLE_RESTRICTED opponent lock (allowForms == FALSE -> 1 form only).
 */
/*
 * Dynamically enumerates all enabled, gimmick-legal forms for the currently
 * selected list entry without a static 12-entry cap (supports 28 Unown, 18 Arceus,
 * 20 Vivillon, 63 Alcremie, etc. with 0 bytes of extra EWRAM).
 *
 * Params:
 *   targetIdx    - Optional form index to return in `*outSpeciesAt`.
 *   findSpecies  - Optional species ID whose index is written to `*outFoundIdx`.
 *   outSpeciesAt - Receives species ID at `targetIdx` when non-NULL.
 *   outFoundIdx  - Receives index of `findSpecies` (or 0xFF if absent) when non-NULL.
 * Returns:
 *   Total legal form count (>= 1 when list is non-empty, 0 when empty).
 */
static u8 QuerySelectedEntryForms(u8 targetIdx, enum Species findSpecies, u16 *outSpeciesAt, u8 *outFoundIdx)
{
    u16 entrySpecies;
    u8 entryFlags;
    u8 gMask;
    const u16 *formTable;
    u8 count = 0;
    u32 i;

    if (outSpeciesAt != NULL)
        *outSpeciesAt = SPECIES_NONE;
    if (outFoundIdx != NULL)
        *outFoundIdx = 0xFFu;

    if (sPokedex.listCount == 0 || sPokedex.listCursor >= sPokedex.listCount)
        return 0u;

    entrySpecies = GetListSpeciesAt(sPokedex.listCursor);
    entryFlags = GetListFlagsAt(sPokedex.listCursor);
    gMask = GetActiveGimmickMask();

    // Opponent entries in BATTLE_RESTRICTED never expose unrevealed alternate/Mega/G-Max forms.
    if (sPokedex.mode == CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED
     && (entryFlags & LIST_ITEM_FLAG_ALLOW_FORMS) == 0u)
    {
        if (outSpeciesAt != NULL && targetIdx == 0u)
            *outSpeciesAt = entrySpecies;
        if (outFoundIdx != NULL && entrySpecies == (u16)findSpecies)
            *outFoundIdx = 0u;
        return 1u;
    }

    formTable = GetSpeciesFormTable((enum Species)entrySpecies);
    if (formTable == NULL || formTable[0] == FORM_SPECIES_END)
    {
        if (outSpeciesAt != NULL && targetIdx == 0u)
            *outSpeciesAt = entrySpecies;
        if (outFoundIdx != NULL && entrySpecies == (u16)findSpecies)
            *outFoundIdx = 0u;
        return 1u;
    }

    for (i = 0; formTable[i] != FORM_SPECIES_END && count < POKEDEX_MAX_DYNAMIC_FORMS; i++)
    {
        u16 fsp = formTable[i];
        bool32 dup = FALSE;
        u32 prev;

        if (fsp == SPECIES_NONE || fsp >= NUM_SPECIES || !IsSpeciesEnabled((enum Species)fsp) || gSpeciesInfo[fsp].isTotem)
            continue;
        if (fsp != entrySpecies && !IsSpeciesAllowedForGimmickMask((enum Species)fsp, gMask))
            continue;
        for (prev = 0; prev < i; prev++)
        {
            if (formTable[prev] == fsp)
            {
                dup = TRUE;
                break;
            }
        }
        if (dup)
            continue;

        if (outSpeciesAt != NULL && count == targetIdx)
            *outSpeciesAt = fsp;
        if (outFoundIdx != NULL && fsp == (u16)findSpecies && *outFoundIdx == 0xFFu)
            *outFoundIdx = count;
        count++;
    }

    if (count == 0u)
    {
        if (outSpeciesAt != NULL && targetIdx == 0u)
            *outSpeciesAt = entrySpecies;
        if (outFoundIdx != NULL && entrySpecies == (u16)findSpecies)
            *outFoundIdx = 0u;
        return 1u;
    }

    return count;
}

static enum Species GetSelectedEntryFormAt(u8 formIdx)
{
    u16 sp = SPECIES_NONE;

    QuerySelectedEntryForms(formIdx, SPECIES_NONE, &sp, NULL);
    return (enum Species)sp;
}

static void SyncFormListScrollToIndex(u8 formIdx)
{
    if (sPokedex.formCount <= POKEDEX_FORM_PAGE_SIZE)
    {
        sPokedex.formListScroll = 0u;
        return;
    }

    if (formIdx >= sPokedex.formCount)
        formIdx = (u8)(sPokedex.formCount - 1u);

    sPokedex.formListScroll = (u8)((formIdx / POKEDEX_FORM_PAGE_SIZE) * POKEDEX_FORM_PAGE_SIZE);
}

/*
 * Recomputes sPokedex.formCount, formIndex, and formListScroll for the currently
 * selected list entry using the active gimmick-axis filter.
 */
static void RebuildFormListForSelectedEntry(enum Species preferredSpecies)
{
    u8 foundIdx = 0xFFu;
    u8 count = QuerySelectedEntryForms(0u, preferredSpecies, NULL, &foundIdx);

    if (count == 0u)
    {
        sPokedex.formCount = 0u;
        sPokedex.formIndex = 0u;
        sPokedex.formListScroll = 0u;
        return;
    }

    if (foundIdx == 0xFFu)
    {
        u16 entrySpecies = GetListSpeciesAt(sPokedex.listCursor);
        QuerySelectedEntryForms(0u, (enum Species)entrySpecies, NULL, &foundIdx);
    }

    sPokedex.formCount = count;
    sPokedex.formIndex = (foundIdx < count) ? foundIdx : 0u;
    SyncFormListScrollToIndex(sPokedex.formIndex);
}

static enum Species GetCurrentSpecies(void)
{
    if (sPokedex.formCount > 0 && sPokedex.formIndex < sPokedex.formCount)
    {
        enum Species sp = GetSelectedEntryFormAt(sPokedex.formIndex);
        if (sp != SPECIES_NONE)
            return sp;
    }
    if (sPokedex.listCount > 0 && sPokedex.listCursor < sPokedex.listCount)
        return (enum Species)GetListSpeciesAt(sPokedex.listCursor);
    return SPECIES_NONE;
}

static u8 CountEnabledForms(enum Species species)
{
    const u16 *formTable = GetSpeciesFormTable(species);
    u8 gMask = GetActiveGimmickMask();
    u8 count = 0;
    u32 i;

    if (formTable == NULL)
        return 1u;

    for (i = 0; formTable[i] != FORM_SPECIES_END && count < POKEDEX_MAX_DYNAMIC_FORMS; i++)
    {
        u16 fsp = formTable[i];
        if (fsp == SPECIES_NONE || fsp >= NUM_SPECIES || !IsSpeciesEnabled((enum Species)fsp) || gSpeciesInfo[fsp].isTotem)
            continue;
        if (fsp != (u16)species && !IsSpeciesAllowedForGimmickMask((enum Species)fsp, gMask))
            continue;
        count++;
    }
    return (count > 0u) ? count : 1u;
}

/* -------------------------------------------------------------------------
 * Left-List Building and Sorting (Heap-Backed in FULL / TRAINING_JUMP)
 * ------------------------------------------------------------------------- */

static s32 CompareSpeciesIds(u16 a, u16 b, u8 sortMode, u8 ruleAxis, u8 gimmickAxis)
{
    u16 na, nb;

    if (sortMode == CUSTOM_POKEDEX_SORT_RANK_DESC)
    {
        u8 ca = GetCostForRuleAxis((enum Species)a, ruleAxis, gimmickAxis);
        u8 cb = GetCostForRuleAxis((enum Species)b, ruleAxis, gimmickAxis);
        if (ca != cb)
            return (ca > cb) ? -1 : 1;
    }
    else if (sortMode == CUSTOM_POKEDEX_SORT_BST_DESC)
    {
        u16 ba = ComputeEffectiveBst((enum Species)a);
        u16 bb = ComputeEffectiveBst((enum Species)b);
        if (ba != bb)
            return (ba > bb) ? -1 : 1;
    }

    na = gSpeciesInfo[a].natDexNum;
    nb = gSpeciesInfo[b].natDexNum;
    if (na != nb)
        return (na < nb) ? -1 : 1;
    if (a != b)
        return (a < b) ? -1 : 1;
    return 0;
}

static void ClampListScroll(void)
{
    if (sPokedex.listCount == 0)
    {
        sPokedex.listCursor = 0;
        sPokedex.listScroll = 0;
        return;
    }

    if (sPokedex.listCursor >= sPokedex.listCount)
        sPokedex.listCursor = (u16)(sPokedex.listCount - 1u);

    if (sPokedex.listCursor < sPokedex.listScroll)
        sPokedex.listScroll = sPokedex.listCursor;
    else if (sPokedex.listCursor >= sPokedex.listScroll + CUSTOM_MGBA_POKEDEX_LIST_VISIBLE)
        sPokedex.listScroll = (u16)(sPokedex.listCursor - CUSTOM_MGBA_POKEDEX_LIST_VISIBLE + 1u);

    if (sPokedex.listCount <= CUSTOM_MGBA_POKEDEX_LIST_VISIBLE)
        sPokedex.listScroll = 0;
    else if (sPokedex.listScroll > sPokedex.listCount - CUSTOM_MGBA_POKEDEX_LIST_VISIBLE)
        sPokedex.listScroll = (u16)(sPokedex.listCount - CUSTOM_MGBA_POKEDEX_LIST_VISIBLE);
}

static void SortListPreservingSelection(void)
{
    u16 keepSpecies = 0;
    u16 keepFormSpecies = (u16)GetCurrentSpecies();
    u32 gap, i, j;

    // Never re-sort BATTLE_RESTRICTED roster order or NULL heap fallback.
    if (sPokedex.mode == CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED
     || sPokedex.heapListSpecies == NULL
     || sPokedex.listCount <= 1u)
        return;

    if (sPokedex.listCursor < sPokedex.listCount)
        keepSpecies = sPokedex.heapListSpecies[sPokedex.listCursor];

    for (gap = sPokedex.listCount / 2u; gap > 0u; gap /= 2u)
    {
        for (i = gap; i < sPokedex.listCount; i++)
        {
            u16 temp = sPokedex.heapListSpecies[i];
            j = i;
            while (j >= gap
                && CompareSpeciesIds(sPokedex.heapListSpecies[j - gap], temp, sPokedex.sortMode, sPokedex.rankRuleAxis, sPokedex.rankGimmickAxis) > 0)
            {
                sPokedex.heapListSpecies[j] = sPokedex.heapListSpecies[j - gap];
                j -= gap;
            }
            sPokedex.heapListSpecies[j] = temp;
        }
    }

    for (i = 0; i < sPokedex.listCount; i++)
    {
        if (sPokedex.heapListSpecies[i] == keepSpecies)
        {
            sPokedex.listCursor = (u16)i;
            break;
        }
    }

    ClampListScroll();
    RebuildFormListForSelectedEntry((enum Species)keepFormSpecies);
}

static u8 GetFormBattleCategory(enum Species sp)
{
    if (gSpeciesInfo[sp].isMegaEvolution)
        return 1u;
    if (gSpeciesInfo[sp].isPrimalReversion)
        return 2u;
    if (gSpeciesInfo[sp].isUltraBurst)
        return 3u;
    if (gSpeciesInfo[sp].isGigantamax)
        return 4u;
    return 0u;
}

/*
 * Returns TRUE when two forms of the same NatDex species share identical vanilla
 * base stats, types, abilities, and special-form category (pure cosmetic variants).
 */
static bool32 AreFormsBattleIdentical(enum Species a, enum Species b)
{
    const struct SpeciesInfo *ia = &gSpeciesInfo[a];
    const struct SpeciesInfo *ib = &gSpeciesInfo[b];

    if (GetFormBattleCategory(a) != GetFormBattleCategory(b))
        return FALSE;
    if (ia->baseHP != ib->baseHP
     || ia->baseAttack != ib->baseAttack
     || ia->baseDefense != ib->baseDefense
     || ia->baseSpAttack != ib->baseSpAttack
     || ia->baseSpDefense != ib->baseSpDefense
     || ia->baseSpeed != ib->baseSpeed)
        return FALSE;
    if (ia->types[0] != ib->types[0] || ia->types[1] != ib->types[1])
        return FALSE;
    if (ia->abilities[0] != ib->abilities[0]
     || ia->abilities[1] != ib->abilities[1]
     || ia->abilities[2] != ib->abilities[2])
        return FALSE;

    return TRUE;
}

static void BuildFullSpeciesList(void)
{
    u8 seenNatDex[(NATIONAL_DEX_COUNT + 8u) / 8u];
    u16 groupAccepted[32];
    u16 count = 0;
    u32 sp;

    FreeHeapList();
    sPokedex.heapListSpecies = Alloc(POKEDEX_MAX_LIST_ENTRIES * sizeof(u16));
    if (sPokedex.heapListSpecies == NULL)
    {
        // Graceful OOM fallback: index directly by NationalPokedexNumToSpecies(1..NATIONAL_DEX_COUNT).
        sPokedex.listCount = NATIONAL_DEX_COUNT;
        sPokedex.listCursor = 0;
        sPokedex.listScroll = 0;
        return;
    }

    memset(seenNatDex, 0, sizeof(seenNatDex));

    for (sp = 1; sp < NUM_SPECIES && count < POKEDEX_MAX_LIST_ENTRIES; sp++)
    {
        u16 natDex;
        u8 groupCount = 0;
        const u16 *formTable;
        u32 fi;

        if (!IsSpeciesEnabled((enum Species)sp))
            continue;
        if (ResolveBaseSpecies((enum Species)sp) != (enum Species)sp)
            continue;

        natDex = gSpeciesInfo[sp].natDexNum;
        if (natDex == NATIONAL_DEX_NONE || natDex > NATIONAL_DEX_COUNT)
            continue;
        if ((seenNatDex[natDex >> 3] & (1u << (natDex & 7u))) != 0u)
            continue;

        seenNatDex[natDex >> 3] |= (u8)(1u << (natDex & 7u));
        {
            u16 displaySp = (u16)GetPokedexDisplayDefaultSpecies((enum Species)sp);
            sPokedex.heapListSpecies[count++] = displaySp;
            groupAccepted[groupCount++] = displaySp;
        }

        // Arceus Plates and Silvally Memories keep 1 canonical list row (all 18 still browsable via [X]).
        if (natDex == NATIONAL_DEX_ARCEUS || natDex == NATIONAL_DEX_SILVALLY)
            continue;

        // Expand every battle-distinct alternate form (Regional, Mega, Primal, Ultra, G-Max,
        // Bloodmoon, Calyrex Riders, Rotom, Therian, Origin, etc.) while excluding cosmetic variants.
        formTable = GetSpeciesFormTable((enum Species)sp);
        if (formTable == NULL)
            continue;

        for (fi = 0; formTable[fi] != FORM_SPECIES_END && count < POKEDEX_MAX_LIST_ENTRIES; fi++)
        {
            u16 fsp = formTable[fi];
            bool32 dup = FALSE;
            u8 gi;

            if (fsp == SPECIES_NONE || fsp >= NUM_SPECIES || fsp == (u16)sp)
                continue;
            if (!IsSpeciesEnabled((enum Species)fsp) || gSpeciesInfo[fsp].isTotem)
                continue;
            if (!IsSpeciesAllowedForGimmickMask((enum Species)fsp, GetActiveGimmickMask()))
                continue;

            for (gi = 0; gi < groupCount; gi++)
            {
                if (groupAccepted[gi] == fsp || AreFormsBattleIdentical((enum Species)groupAccepted[gi], (enum Species)fsp))
                {
                    dup = TRUE;
                    break;
                }
            }
            if (dup)
                continue;

            sPokedex.heapListSpecies[count++] = fsp;
            if (groupCount < ARRAY_COUNT(groupAccepted))
                groupAccepted[groupCount++] = fsp;
        }
    }

    sPokedex.listCount = count;
    sPokedex.listCursor = 0;
    sPokedex.listScroll = 0;
    SortListPreservingSelection();
}

static bool32 SelectSpeciesInList(enum Species targetSpecies)
{
    enum Species baseSpecies;
    u16 targetNatDex;
    u32 i;

    if (targetSpecies == SPECIES_NONE || (u32)targetSpecies >= NUM_SPECIES || sPokedex.listCount == 0)
        return FALSE;

    // Pass 1: exact species match so distinct forms (Bloodmoon, Mega, Regional, Riders) select their own row.
    for (i = 0; i < sPokedex.listCount; i++)
    {
        if (GetListSpeciesAt((u16)i) == (u16)targetSpecies)
        {
            sPokedex.listCursor = (u16)i;
            ClampListScroll();
            RebuildFormListForSelectedEntry(targetSpecies);
            sPokedex.moveCursor = 0;
            sPokedex.moveScroll = 0;
            sPokedex.evoFormCursor = 0;
            sPokedex.moveDetailOpen = FALSE;
            return TRUE;
        }
    }

    // Pass 2: fallback to base species for cosmetic/plate variants not listed as separate rows.
    baseSpecies = ResolveBaseSpecies(targetSpecies);
    targetNatDex = gSpeciesInfo[targetSpecies].natDexNum;

    if (sPokedex.mode != CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
    {
        for (i = 0; i < sPokedex.listCount; i++)
        {
            u16 rowSp = GetListSpeciesAt((u16)i);
            if (rowSp == (u16)baseSpecies || ResolveBaseSpecies((enum Species)rowSp) == baseSpecies)
            {
                sPokedex.listCursor = (u16)i;
                ClampListScroll();
                RebuildFormListForSelectedEntry(targetSpecies);
                sPokedex.moveCursor = 0;
                sPokedex.moveScroll = 0;
                sPokedex.evoFormCursor = 0;
                sPokedex.moveDetailOpen = FALSE;
                return TRUE;
            }
        }
    }

    if (sPokedex.mode != CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED && targetNatDex != NATIONAL_DEX_NONE)
    {
        for (i = 0; i < sPokedex.listCount; i++)
        {
            u16 rowSp = GetListSpeciesAt((u16)i);
            if (rowSp < NUM_SPECIES && gSpeciesInfo[rowSp].natDexNum == targetNatDex)
            {
                sPokedex.listCursor = (u16)i;
                ClampListScroll();
                RebuildFormListForSelectedEntry(targetSpecies);
                sPokedex.moveCursor = 0;
                sPokedex.moveScroll = 0;
                sPokedex.evoFormCursor = 0;
                sPokedex.moveDetailOpen = FALSE;
                return TRUE;
            }
        }
    }

    return FALSE;
}

/* -------------------------------------------------------------------------
 * Tab 0: Defensive Type Effectiveness Chart
 * ------------------------------------------------------------------------- */

static u8 EncodeTypeMultiplier(uq4_12_t eff)
{
    if (eff == UQ_4_12(0.0))
        return POKEDEX_EFF_IMMUNE;
    if (eff <= UQ_4_12(0.25))
        return POKEDEX_EFF_QUARTER;
    if (eff < UQ_4_12(1.0))
        return POKEDEX_EFF_HALF;
    if (eff == UQ_4_12(1.0))
        return POKEDEX_EFF_NEUTRAL;
    if (eff <= UQ_4_12(2.0))
        return POKEDEX_EFF_DOUBLE;
    return POKEDEX_EFF_QUAD;
}

static void ComputeDefensiveTypeCharts(enum Type type1, enum Type type2,
                                       u8 outNormal[CUSTOM_MGBA_POKEDEX_TYPE_CHART_LEN],
                                       u8 outInverse[CUSTOM_MGBA_POKEDEX_TYPE_CHART_LEN])
{
    u32 atk;

    memset(outNormal, POKEDEX_EFF_NEUTRAL, CUSTOM_MGBA_POKEDEX_TYPE_CHART_LEN);
    memset(outInverse, POKEDEX_EFF_NEUTRAL, CUSTOM_MGBA_POKEDEX_TYPE_CHART_LEN);

    for (atk = TYPE_NORMAL; atk < CUSTOM_MGBA_POKEDEX_TYPE_CHART_LEN && atk < NUMBER_OF_MON_TYPES; atk++)
    {
        uq4_12_t m1, m2, nEff, iEff;
        uq4_12_t im1, im2;

        if (atk == TYPE_MYSTERY)
            continue;

        m1 = (type1 < NUMBER_OF_MON_TYPES) ? gTypeEffectivenessTable[atk][type1] : UQ_4_12(1.0);
        im1 = (m1 == UQ_4_12(0.0) || m1 == UQ_4_12(0.5)) ? UQ_4_12(2.0)
            : (m1 == UQ_4_12(2.0) ? UQ_4_12(0.5) : UQ_4_12(1.0));

        if (type2 != TYPE_NONE && type2 != type1 && type2 < NUMBER_OF_MON_TYPES)
        {
            m2 = gTypeEffectivenessTable[atk][type2];
            im2 = (m2 == UQ_4_12(0.0) || m2 == UQ_4_12(0.5)) ? UQ_4_12(2.0)
                : (m2 == UQ_4_12(2.0) ? UQ_4_12(0.5) : UQ_4_12(1.0));
            nEff = uq4_12_multiply(m1, m2);
            iEff = uq4_12_multiply(im1, im2);
        }
        else
        {
            nEff = m1;
            iEff = im1;
        }

        outNormal[atk] = EncodeTypeMultiplier(nEff);
        outInverse[atk] = EncodeTypeMultiplier(iEff);
    }
}

/* -------------------------------------------------------------------------
 * Tab 1: Windowed Move Queries, Z-Moves, Max/G-Max, Conditional Transforms
 * ------------------------------------------------------------------------- */

static u8 MoveFilterToSourceMask(u8 moveFilter)
{
    switch (moveFilter)
    {
    case CUSTOM_POKEDEX_MFILT_LEVEL:
        return CUSTOM_MOVE_SRC_LEVEL | CUSTOM_MOVE_SRC_PRE_EVO | CUSTOM_MOVE_SRC_SPECIAL;
    case CUSTOM_POKEDEX_MFILT_TM_TUTOR:
        return CUSTOM_MOVE_SRC_TM | CUSTOM_MOVE_SRC_TUTOR | CUSTOM_MOVE_SRC_SKETCH;
    case CUSTOM_POKEDEX_MFILT_EGG:
        return CUSTOM_MOVE_SRC_EGG;
    case CUSTOM_POKEDEX_MFILT_BONUS:
        return CUSTOM_MOVE_SRC_BONUS;
    case CUSTOM_POKEDEX_MFILT_ALL:
    default:
        return CUSTOM_MOVE_SRC_ALL;
    }
}

static u8 FindLevelUpLearnLevel(enum Species species, enum Move move)
{
    const struct LevelUpMove *learnset = GetSpeciesLevelUpLearnset(species);
    u32 i;

    if (learnset == NULL || move == MOVE_NONE)
        return 0u;

    for (i = 0; learnset[i].move != LEVEL_UP_MOVE_END; i++)
    {
        if (learnset[i].move == move)
            return (learnset[i].level <= 100u) ? (u8)learnset[i].level : 100u;
    }

    return 0u;
}

static bool32 LookupConditionalMoveTransform(enum Species baseSpecies,
                                             enum Species curSpecies,
                                             enum Move move,
                                             u16 *outTransformMove,
                                             u16 *outTransformItem,
                                             u16 *outTransformSpecies)
{
    const struct FormChange *tables[2];
    u32 t, i;

    if (outTransformMove != NULL) *outTransformMove = MOVE_NONE;
    if (outTransformItem != NULL) *outTransformItem = ITEM_NONE;
    if (outTransformSpecies != NULL) *outTransformSpecies = SPECIES_NONE;

    if (move == MOVE_NONE)
        return FALSE;

    tables[0] = GetSpeciesFormChanges(baseSpecies);
    tables[1] = (curSpecies != baseSpecies) ? GetSpeciesFormChanges(curSpecies) : NULL;

    for (t = 0; t < 2u; t++)
    {
        const struct FormChange *changes = tables[t];
        if (changes == NULL)
            continue;
        for (i = 0; changes[i].method != FORM_CHANGE_TERMINATOR; i++)
        {
            if (changes[i].method == FORM_CHANGE_BEGIN_BATTLE
             && changes[i].param2 == (u16)move
             && changes[i].param3 > MOVE_NONE && changes[i].param3 < MOVES_COUNT)
            {
                if (outTransformMove != NULL) *outTransformMove = changes[i].param3;
                if (outTransformItem != NULL) *outTransformItem = changes[i].param1;
                if (outTransformSpecies != NULL) *outTransformSpecies = (u16)changes[i].targetSpecies;
                return TRUE;
            }
        }
    }

    return FALSE;
}

static void EnsureMoveCount(enum Species species)
{
    u8 modeMask = 0;
#if CUSTOM_BALANCE
    modeMask = CustomBalance_GetActiveModeMask();
#endif

    if (sPokedex.cachedMoveSpecies == (u16)species
     && sPokedex.cachedMoveFilter == sPokedex.moveFilter
     && sPokedex.cachedMoveModeMask == modeMask)
        return;

    sPokedex.cachedMoveSpecies = (u16)species;
    sPokedex.cachedMoveFilter = sPokedex.moveFilter;
    sPokedex.cachedMoveModeMask = modeMask;

    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
    {
        sPokedex.moveCount = 0;
        sPokedex.moveCursor = 0;
        sPokedex.moveScroll = 0;
        return;
    }

    // Clamp BONUS filter back to ALL whenever Bonus Moves option is OFF.
#if CUSTOM_BALANCE
    if (sPokedex.moveFilter == CUSTOM_POKEDEX_MFILT_BONUS && !CustomBalance_IsBonusMovesActive())
        sPokedex.moveFilter = CUSTOM_POKEDEX_MFILT_ALL;
#else
    if (sPokedex.moveFilter == CUSTOM_POKEDEX_MFILT_BONUS)
        sPokedex.moveFilter = CUSTOM_POKEDEX_MFILT_ALL;
#endif

    sPokedex.moveCount = CustomMoveEditor_CollectSpeciesCandidatesWindow(
        species,
        MoveFilterToSourceMask(sPokedex.moveFilter),
        FALSE,
        0u,
        NULL,
        0u,
        NULL);

    if (sPokedex.moveCursor >= sPokedex.moveCount)
        sPokedex.moveCursor = 0;
    if (sPokedex.moveScroll > sPokedex.moveCursor)
        sPokedex.moveScroll = sPokedex.moveCursor;
}

static void ClampMoveScroll(void)
{
    if (sPokedex.moveCount == 0)
    {
        sPokedex.moveCursor = 0;
        sPokedex.moveScroll = 0;
        return;
    }

    if (sPokedex.moveCursor >= sPokedex.moveCount)
        sPokedex.moveCursor = (u16)(sPokedex.moveCount - 1u);

    if (sPokedex.moveCursor < sPokedex.moveScroll)
        sPokedex.moveScroll = sPokedex.moveCursor;
    else if (sPokedex.moveCursor >= sPokedex.moveScroll + CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE)
        sPokedex.moveScroll = (u16)(sPokedex.moveCursor - CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE + 1u);

    if (sPokedex.moveCount <= CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE)
        sPokedex.moveScroll = 0;
    else if (sPokedex.moveScroll > sPokedex.moveCount - CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE)
        sPokedex.moveScroll = (u16)(sPokedex.moveCount - CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE);
}

static enum Move ResolveSpeciesMaxMove(enum Species curSpecies, enum Move move, enum Type effType, u8 *outPower, bool32 *outIsGMax)
{
    enum Move maxMove = MOVE_NONE;
    bool32 isGMax = FALSE;

    if (outPower != NULL) *outPower = 0u;
    if (outIsGMax != NULL) *outIsGMax = FALSE;

    if (move == MOVE_NONE || move >= MOVES_COUNT)
        return MOVE_NONE;

    if (GetMoveCategory(move) == DAMAGE_CATEGORY_STATUS)
        return MOVE_MAX_GUARD;

    if (gSpeciesInfo[curSpecies].isGigantamax)
    {
        maxMove = GetSpeciesGMaxMoveForType(curSpecies, effType);
        if (maxMove != MOVE_NONE)
            isGMax = TRUE;
    }

    if (maxMove == MOVE_NONE)
    {
        if (effType < NUMBER_OF_MON_TYPES && gTypesInfo[effType].maxMove != MOVE_NONE)
            maxMove = gTypesInfo[effType].maxMove;
        else
            maxMove = gTypesInfo[0].maxMove;
    }

    if (outPower != NULL && maxMove != MOVE_NONE)
        *outPower = (u8)GetMaxMovePower(move, maxMove);
    if (outIsGMax != NULL)
        *outIsGMax = isGMax;

    return maxMove;
}

/* -------------------------------------------------------------------------
 * Tab 2: Evolution Family Collection & History Stack
 * ------------------------------------------------------------------------- */

static void TryAppendEvoEntry(struct CustomMgbaPokedexEvoEntry *outEvos,
                              u8 *ioCount,
                              enum Species sp,
                              u8 relation,
                              u8 ruleAxis)
{
    u8 i;
    u8 cost;
    u8 flags = 0;

    if (*ioCount >= CUSTOM_MGBA_POKEDEX_EVOS_MAX || sp == SPECIES_NONE || (u32)sp >= NUM_SPECIES)
        return;
    if (!IsSpeciesEnabled(sp))
        return;

    if (relation != CUSTOM_POKEDEX_EVO_SELF)
        sp = GetPokedexDisplayDefaultSpecies(sp);

    for (i = 0; i < *ioCount; i++)
    {
        if (outEvos[i].species == (u16)sp)
            return;
    }

    u8 modMask;

    cost = GetCostForRuleAxis(sp, ruleAxis, sPokedex.rankGimmickAxis);
    modMask = GetActiveBalanceModMask(sp);
    if (sPokedex.mode != CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED && relation != CUSTOM_POKEDEX_EVO_SELF)
        flags |= CUSTOM_POKEDEX_EVO_FLAG_JUMPABLE;
    if (modMask != 0u)
        flags |= CUSTOM_POKEDEX_EVO_FLAG_BALANCE_MOD;
    if ((GetDisplayRankFlags(sp) & CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE) != 0u)
        flags |= CUSTOM_POKEDEX_EVO_FLAG_SCOUT_ELIGIBLE;

    outEvos[*ioCount].species = (u16)sp;
    outEvos[*ioCount].natDexNum = gSpeciesInfo[sp].natDexNum;
    outEvos[*ioCount].relation = relation;
    outEvos[*ioCount].costQuarter = cost;
    outEvos[*ioCount].tier = (u8)CustomSpeciesRank_GetTierFromCost(cost);
    outEvos[*ioCount].evoFlags = flags;
    outEvos[*ioCount].type1 = (u8)GetSpeciesType(sp, 0);
    outEvos[*ioCount].type2 = (u8)GetSpeciesType(sp, 1);
    outEvos[*ioCount].modMask = modMask;
    outEvos[*ioCount].reserved = 0;
    (*ioCount)++;
}

static enum Species FindPreEvolution(enum Species species)
{
    u32 sp, e;

    if (species == SPECIES_NONE || (u32)species >= NUM_SPECIES)
        return SPECIES_NONE;

    for (sp = 1; sp < NUM_SPECIES; sp++)
    {
        const struct Evolution *evos;

        if (!IsSpeciesEnabled((enum Species)sp))
            continue;
        evos = GetSpeciesEvolutions((enum Species)sp);
        if (evos == NULL)
            continue;

        for (e = 0; evos[e].method != EVOLUTIONS_END; e++)
        {
            if (evos[e].targetSpecies == species)
                return (enum Species)sp;
        }
    }

    return SPECIES_NONE;
}

static u8 CollectEvolutionFamily(enum Species curSpecies,
                                 struct CustomMgbaPokedexEvoEntry *outEvos,
                                 u8 ruleAxis)
{
    enum Species querySpecies = curSpecies;
    enum Species displaySelf = curSpecies;
    enum Species baseSpecies;
    enum Species pre1, pre2;
    const struct Evolution *evos;
    u8 count = 0;
    u32 i, j;

    if (querySpecies == SPECIES_NONE || (u32)querySpecies >= NUM_SPECIES)
        return 0u;

    baseSpecies = ResolveBaseSpecies(querySpecies);
    if (gSpeciesInfo[querySpecies].isMegaEvolution
     || gSpeciesInfo[querySpecies].isGigantamax
     || gSpeciesInfo[querySpecies].isPrimalReversion
     || gSpeciesInfo[querySpecies].isUltraBurst)
    {
        querySpecies = baseSpecies;
        displaySelf = GetPokedexDisplayDefaultSpecies(baseSpecies);
    }
    else if (querySpecies != baseSpecies && AreFormsBattleIdentical(baseSpecies, querySpecies))
    {
        /* Cosmetic forms (Vivillon-Meadow, Unown-F, etc.) query baseSpecies's evolution chain. */
        querySpecies = baseSpecies;
    }

    pre1 = FindPreEvolution(querySpecies);
    pre2 = (pre1 != SPECIES_NONE) ? FindPreEvolution(pre1) : SPECIES_NONE;

    if (pre2 != SPECIES_NONE)
        TryAppendEvoEntry(outEvos, &count, pre2, CUSTOM_POKEDEX_EVO_PRE_EVO, ruleAxis);
    if (pre1 != SPECIES_NONE)
        TryAppendEvoEntry(outEvos, &count, pre1, CUSTOM_POKEDEX_EVO_PRE_EVO, ruleAxis);

    TryAppendEvoEntry(outEvos, &count, displaySelf, CUSTOM_POKEDEX_EVO_SELF, ruleAxis);

    evos = GetSpeciesEvolutions(querySpecies);
    if (evos != NULL)
    {
        for (i = 0; evos[i].method != EVOLUTIONS_END && count < CUSTOM_MGBA_POKEDEX_EVOS_MAX; i++)
        {
            enum Species target = evos[i].targetSpecies;
            const struct Evolution *nextEvos;

            TryAppendEvoEntry(outEvos, &count, target, CUSTOM_POKEDEX_EVO_STAGE1, ruleAxis);
            nextEvos = GetSpeciesEvolutions(target);
            if (nextEvos != NULL)
            {
                for (j = 0; nextEvos[j].method != EVOLUTIONS_END && count < CUSTOM_MGBA_POKEDEX_EVOS_MAX; j++)
                    TryAppendEvoEntry(outEvos, &count, nextEvos[j].targetSpecies, CUSTOM_POKEDEX_EVO_STAGE2, ruleAxis);
            }
        }
    }

    return count;
}

/* -------------------------------------------------------------------------
 * Packet Assembly (464-byte HPTK v1)
 * ------------------------------------------------------------------------- */

void CustomPokedexUi_BuildPacket(struct CustomMgbaPokedexPacket *outPkt)
{
    enum Species curSpecies;
    enum Species baseSpecies;
    u8 flags = 0;
    u8 balanceMask = 0;
    u32 i;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_POKEDEX_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_POKEDEX_V1;
    outPkt->mode = sPokedex.mode;
    outPkt->focusPane = sPokedex.focusPane;
    outPkt->activeTab = sPokedex.activeTab;
    outPkt->sortMode = sPokedex.sortMode;
    outPkt->rankRuleAxis = sPokedex.rankRuleAxis;
    outPkt->rankGimmickAxis = sPokedex.rankGimmickAxis;
    outPkt->formIndex = sPokedex.formIndex;
    outPkt->totalListCount = sPokedex.listCount;
    outPkt->listCursor = sPokedex.listCursor;
    outPkt->listScroll = sPokedex.listScroll;
    outPkt->originSpecies = sPokedex.originSpecies;

#if CUSTOM_BALANCE
    balanceMask = CustomBalance_GetActiveModeMask();
#endif
    outPkt->balanceModeMask = balanceMask;

    if (sPokedex.draftDirty)
        flags |= CUSTOM_POKEDEX_FLAG_DRAFT_DIRTY;
    if (sPokedex.confirmHomeOpen)
        flags |= CUSTOM_POKEDEX_FLAG_CONFIRM_HOME_OPEN;
    if (sPokedex.confirmHomeYes)
        flags |= CUSTOM_POKEDEX_FLAG_CONFIRM_HOME_YES;
    if (sPokedex.moveDetailOpen)
        flags |= CUSTOM_POKEDEX_FLAG_MOVE_DETAIL_OPEN;
#if CUSTOM_PASSIVE_ABILITY
    if (CustomPassive_IsEnabled())
        flags |= CUSTOM_POKEDEX_FLAG_PASSIVE_TOGGLE_ON;
#endif
    if (sPokedex.canReturnHome && sPokedex.mode == CUSTOM_POKEDEX_MODE_TRAINING_JUMP)
        flags |= CUSTOM_POKEDEX_FLAG_CAN_RETURN_HOME;
    if (sPokedex.evoHistoryDepth > 0u)
        flags |= CUSTOM_POKEDEX_FLAG_HAS_EVO_HISTORY;
    outPkt->flags = flags;

    // Populate visible left-pane rows (up to 10 entries starting at listScroll).
    for (i = 0; i < CUSTOM_MGBA_POKEDEX_LIST_VISIBLE && (sPokedex.listScroll + i) < sPokedex.listCount; i++)
    {
        u16 rowIdx = (u16)(sPokedex.listScroll + i);
        enum Species sp = (enum Species)GetListSpeciesAt(rowIdx);
        u8 itemFlags = GetListFlagsAt(rowIdx);
        struct CustomMgbaPokedexListRow *row = &outPkt->listRows[i];
        u8 cost = GetCostForRuleAxis(sp, sPokedex.rankRuleAxis, sPokedex.rankGimmickAxis);
        u8 modMask = GetActiveBalanceModMask(sp);
        u8 rFlags = 0;
        u8 rkFlags = GetDisplayRankFlags(sp);

        if (sPokedex.mode == CUSTOM_POKEDEX_MODE_TRAINING_JUMP
         && sPokedex.originBaseSpecies != SPECIES_NONE
         && (u16)sp == sPokedex.originBaseSpecies)
            rFlags |= CUSTOM_POKEDEX_ROW_ORIGIN_MON;
        if (modMask != 0u)
            rFlags |= CUSTOM_POKEDEX_ROW_BALANCE_MOD;
        if ((itemFlags & LIST_ITEM_FLAG_OPPONENT) != 0u)
            rFlags |= CUSTOM_POKEDEX_ROW_OPPONENT_SIDE;
        if ((rkFlags & CUSTOM_SPECIES_RANK_FLAG_SCOUT_ELIGIBLE) != 0u)
            rFlags |= CUSTOM_POKEDEX_ROW_SCOUT_ELIGIBLE;
        if ((rkFlags & CUSTOM_SPECIES_RANK_FLAG_PRE_EVO_EXCEPTION) != 0u)
            rFlags |= CUSTOM_POKEDEX_ROW_PRE_EVO_ALLOW;
        if ((itemFlags & LIST_ITEM_FLAG_ALLOW_FORMS) != 0u && CountEnabledForms(sp) > 1u)
            rFlags |= CUSTOM_POKEDEX_ROW_HAS_FORMS;

        row->species = (u16)sp;
        row->natDexNum = (sp < NUM_SPECIES) ? gSpeciesInfo[sp].natDexNum : 0u;
        row->costQuarter = cost;
        row->tier = (u8)CustomSpeciesRank_GetTierFromCost(cost);
        row->rowFlags = rFlags;
        row->modMask = modMask;
        outPkt->listVisibleCount++;
    }

    curSpecies = GetCurrentSpecies();
    if (curSpecies == SPECIES_NONE || (u32)curSpecies >= NUM_SPECIES)
        return;

    baseSpecies = ResolveBaseSpecies(curSpecies);
    outPkt->currentSpecies = (u16)curSpecies;
    outPkt->baseSpecies = (u16)baseSpecies;
    outPkt->natDexNum = gSpeciesInfo[curSpecies].natDexNum;
    outPkt->currentModMask = GetActiveBalanceModMask(curSpecies);

    {
        u8 vanStats[6] = {
            gSpeciesInfo[curSpecies].baseHP,
            gSpeciesInfo[curSpecies].baseAttack,
            gSpeciesInfo[curSpecies].baseDefense,
            gSpeciesInfo[curSpecies].baseSpAttack,
            gSpeciesInfo[curSpecies].baseSpDefense,
            gSpeciesInfo[curSpecies].baseSpeed,
        };
        u8 effStats[6] = {
            (u8)GetSpeciesBaseHP(curSpecies),
            (u8)GetSpeciesBaseAttack(curSpecies),
            (u8)GetSpeciesBaseDefense(curSpecies),
            (u8)GetSpeciesBaseSpAttack(curSpecies),
            (u8)GetSpeciesBaseSpDefense(curSpecies),
            (u8)GetSpeciesBaseSpeed(curSpecies),
        };
        for (i = 0; i < 6u; i++)
        {
            s32 delta = (s32)effStats[i] - (s32)vanStats[i];
            if (delta > 127) delta = 127;
            if (delta < -127) delta = -127;
            outPkt->effStats[i] = effStats[i];
            outPkt->statDeltas[i] = (s8)delta;
        }
    }

    outPkt->effTypes[0] = (u8)GetSpeciesType(curSpecies, 0);
    outPkt->effTypes[1] = (u8)GetSpeciesType(curSpecies, 1);
    outPkt->vanillaTypes[0] = (u8)gSpeciesInfo[curSpecies].types[0];
    outPkt->vanillaTypes[1] = (u8)gSpeciesInfo[curSpecies].types[1];

    for (i = 0; i < NUM_ABILITY_SLOTS; i++)
    {
        enum Ability effAb = GetSpeciesAbility(curSpecies, (u8)i);

        outPkt->effAbilities[i] = (u16)effAb;
        outPkt->vanillaAbilities[i] = (u16)gSpeciesInfo[curSpecies].abilities[i];
        if (IsVanillaAbilitySpecModified(curSpecies, effAb))
            outPkt->abilitySpecModMask |= (u8)(1u << i);
    }

#if CUSTOM_PASSIVE_ABILITY
    outPkt->passiveAbility = (u16)CustomPassive_GetSpeciesPassive(curSpecies);
    outPkt->passiveUnlockCur = CustomPassive_GetSpeciesExp(curSpecies);
    outPkt->passiveUnlockReq = CustomPassive_GetRequiredExp(curSpecies);
    if (CustomPassive_IsEnabled())
    {
        if (CustomPassive_IsSpeciesUnlocked(curSpecies))
            outPkt->flags |= CUSTOM_POKEDEX_FLAG_PASSIVE_UNLOCKED;
        if (IsVanillaAbilitySpecModified(curSpecies, (enum Ability)outPkt->passiveAbility))
            outPkt->abilitySpecModMask |= CUSTOM_POKEDEX_ABSPEC_PASSIVE;
    }
#endif

    // Ensure Tab 0 ability cursor points to a valid slot whenever populated.
    if (GetTab0AbilityAtSlot(curSpecies, sPokedex.abilityCursor) == ABILITY_NONE)
    {
        u8 firstValid = FindFirstValidTab0Ability(curSpecies);
        sPokedex.abilityCursor = (firstValid != 0xFFu) ? firstValid : 0u;
    }
    outPkt->abilityCursor = sPokedex.abilityCursor;
    outPkt->abilityDetailOpen = (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_STATS_ABILITIES && sPokedex.abilityDetailOpen) ? 1u : 0u;

    outPkt->height = gSpeciesInfo[curSpecies].height;
    outPkt->weight = gSpeciesInfo[curSpecies].weight;

    {
        enum Type gmaxType = TYPE_NONE;
        outPkt->gmaxMoveId = (u16)GetSpeciesPrimaryGMaxMove(curSpecies, &gmaxType);
        outPkt->gmaxMoveType = (u8)gmaxType;
    }

    outPkt->formTriggerItem = (u16)FindFormTriggerItem(baseSpecies, curSpecies);
    outPkt->costQuarter = GetCostForRuleAxis(curSpecies, sPokedex.rankRuleAxis, sPokedex.rankGimmickAxis);
    outPkt->tier = (u8)CustomSpeciesRank_GetTierFromCost(outPkt->costQuarter);
    outPkt->rankFlags = GetDisplayRankFlags(curSpecies);
    outPkt->formCount = sPokedex.formCount;
    outPkt->formKind = ClassifyFormKind(baseSpecies, curSpecies);

    for (i = 0; i < CUSTOM_MGBA_POKEDEX_GIMMICK_AXES; i++)
        outPkt->ruleCosts[i] = GetCostForRuleAxis(curSpecies, sPokedex.rankRuleAxis, (u8)i);

    if (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_STATS_ABILITIES)
    {
        ComputeDefensiveTypeCharts((enum Type)outPkt->effTypes[0],
                                   (enum Type)outPkt->effTypes[1],
                                   outPkt->tab.stats.defEffNormal,
                                   outPkt->tab.stats.defEffInverse);
    }
    else if (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_MOVES)
    {
        struct CustomMoveCandidate winMoves[CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE];
        u16 winCount = 0;
        u8 visCount = 0;

        EnsureMoveCount(curSpecies);
        ClampMoveScroll();

        sPokedex.moveCount = CustomMoveEditor_CollectSpeciesCandidatesWindow(
            curSpecies,
            MoveFilterToSourceMask(sPokedex.moveFilter),
            FALSE,
            sPokedex.moveScroll,
            winMoves,
            CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE,
            &winCount);
        ClampMoveScroll();

        outPkt->tab.moves.totalMoves = sPokedex.moveCount;
        outPkt->tab.moves.moveCursor = sPokedex.moveCursor;
        outPkt->tab.moves.moveScroll = sPokedex.moveScroll;
        outPkt->tab.moves.moveFilter = sPokedex.moveFilter;

        for (i = 0; i < winCount && i < CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE; i++)
        {
            const struct CustomMoveCandidate *cand = &winMoves[i];
            struct CustomMgbaPokedexMoveRow *mRow = &outPkt->tab.moves.visibleMoves[i];
            enum Move mv = (enum Move)cand->move;
            enum Type effType = GetMoveType(mv);
            enum DamageCategory cat = GetMoveCategory(mv);
            u32 effPow = GetMovePower(mv);
            u32 effAcc = GetMoveAccuracy(mv);
            u32 effPp = GetMovePP(mv);
            s32 effPrio = GetMovePriority(mv);
            u8 maxPow = 0;
            bool32 isGMax = FALSE;
            enum Move maxMv = ResolveSpeciesMaxMove(curSpecies, mv, effType, &maxPow, &isGMax);
            u8 mFlags = 0;
            u16 trMove = MOVE_NONE;
            enum Item sigZItem = ITEM_NONE;

#if CUSTOM_BALANCE
            if (CustomBalance_IsMoveBalanceModified(mv))
                mFlags |= CUSTOM_POKEDEX_MMOD_BALANCE;
            if (CustomBalance_IsMoveChampionsModified(mv))
                mFlags |= CUSTOM_POKEDEX_MMOD_CHAMPIONS;
#else
            if (effPow != gMovesInfo[mv].power
             || effAcc != gMovesInfo[mv].accuracy
             || effType != gMovesInfo[mv].type
             || effPrio != gMovesInfo[mv].priority)
                mFlags |= CUSTOM_POKEDEX_MMOD_BALANCE;
#endif
            if (LookupConditionalMoveTransform(baseSpecies, curSpecies, mv, &trMove, NULL, NULL))
                mFlags |= CUSTOM_POKEDEX_MMOD_HAS_TRANSFORM;
            if (GetSignatureZMoveForSpeciesMove(curSpecies, mv, &sigZItem) != MOVE_NONE
             || (baseSpecies != curSpecies && GetSignatureZMoveForSpeciesMove(baseSpecies, mv, &sigZItem) != MOVE_NONE))
                mFlags |= CUSTOM_POKEDEX_MMOD_HAS_SIG_ZMOVE;
            if (isGMax)
                mFlags |= CUSTOM_POKEDEX_MMOD_HAS_GMAX;

            mRow->move = (u16)mv;
            mRow->type = (u8)effType;
            /* Normalize ROM DamageCategory (NONE=0, PHYS=1, SPEC=2, STAT=3) to HPTK ABI (0=Phys, 1=Spec, 2=Status). */
            mRow->category = (cat == DAMAGE_CATEGORY_PHYSICAL) ? 0u
                           : ((cat == DAMAGE_CATEGORY_SPECIAL) ? 1u : 2u);
            mRow->power = (effPow <= 255u) ? (u8)effPow : 255u;
            mRow->accuracy = (effAcc <= 100u) ? (u8)effAcc : 100u;
            mRow->basePp = (effPp <= 255u) ? (u8)effPp : 255u;
            mRow->priority = (s8)effPrio;
            mRow->sourceMask = cand->sourceMask;
            mRow->level = FindLevelUpLearnLevel(curSpecies, mv);
            mRow->modFlags = mFlags;
            mRow->zPower = (cat != DAMAGE_CATEGORY_STATUS) ? (u8)GetZMovePower(mv) : 0u;
            mRow->maxMoveId = (u16)maxMv;
            mRow->maxPower = maxPow;
            mRow->zEffect = (cat == DAMAGE_CATEGORY_STATUS) ? (u8)GetMoveZEffect(mv) : (u8)Z_EFFECT_NONE;
            visCount++;
        }
        outPkt->tab.moves.moveVisibleCount = visCount;

        if (visCount > 0u && sPokedex.moveCursor >= sPokedex.moveScroll)
        {
            u16 rel = (u16)(sPokedex.moveCursor - sPokedex.moveScroll);
            if (rel < visCount)
            {
                enum Move selMv = (enum Move)winMoves[rel].move;
                enum Type selEffType = GetMoveType(selMv);
                enum Item sigZItem = ITEM_NONE;
                enum Move sigZMove = GetSignatureZMoveForSpeciesMove(curSpecies, selMv, &sigZItem);

                if (sigZMove == MOVE_NONE && baseSpecies != curSpecies)
                    sigZMove = GetSignatureZMoveForSpeciesMove(baseSpecies, selMv, &sigZItem);

                outPkt->tab.moves.detailSigZMove = (u16)sigZMove;
                outPkt->tab.moves.detailSigZItem = (u16)sigZItem;
                outPkt->tab.moves.detailSigZPower = (sigZMove != MOVE_NONE) ? (u8)GetMovePower(sigZMove) : 0u;
                outPkt->tab.moves.detailZEffect = (GetMoveCategory(selMv) == DAMAGE_CATEGORY_STATUS)
                    ? (u8)GetMoveZEffect(selMv)
                    : (u8)Z_EFFECT_NONE;
                outPkt->tab.moves.detailZTypeMove = (GetMoveCategory(selMv) != DAMAGE_CATEGORY_STATUS && selEffType < NUMBER_OF_MON_TYPES)
                    ? (u16)gTypesInfo[selEffType].zMove
                    : MOVE_NONE;
                outPkt->tab.moves.detailVanillaPower = (gMovesInfo[selMv].power <= 255u) ? (u8)gMovesInfo[selMv].power : 255u;
                outPkt->tab.moves.detailVanillaAcc = (gMovesInfo[selMv].accuracy <= 100u) ? (u8)gMovesInfo[selMv].accuracy : 100u;
                outPkt->tab.moves.detailVanillaPp = (gMovesInfo[selMv].pp <= 255u) ? (u8)gMovesInfo[selMv].pp : 255u;
                outPkt->tab.moves.detailVanillaType = (u8)gMovesInfo[selMv].type;
                outPkt->tab.moves.detailVanillaPriority = (s8)gMovesInfo[selMv].priority;

                if (LookupConditionalMoveTransform(baseSpecies, curSpecies, selMv,
                                                   &outPkt->tab.moves.detailTransformMove,
                                                   &outPkt->tab.moves.detailTransformItem,
                                                   &outPkt->tab.moves.detailTransformSpecies))
                    outPkt->tab.moves.detailTransformFlags = 1u;
            }
        }
    }
    else if (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_EVO_FORMS)
    {
        u8 evoCount = CollectEvolutionFamily(curSpecies, outPkt->tab.evoForms.evos, sPokedex.rankRuleAxis);
        u8 totalItems = (u8)(evoCount + sPokedex.formCount);
        u8 visCount = 0;

        sPokedex.evoCount = evoCount;
        if (totalItems > 0 && sPokedex.evoFormCursor >= totalItems)
            sPokedex.evoFormCursor = (u8)(totalItems - 1u);
        if (sPokedex.formListScroll >= sPokedex.formCount)
            SyncFormListScrollToIndex(sPokedex.formIndex);

        outPkt->tab.evoForms.evoCount = evoCount;
        outPkt->tab.evoForms.detailCursor = sPokedex.evoFormCursor;
        outPkt->tab.evoForms.formListScroll = sPokedex.formListScroll;
        outPkt->tab.evoForms.formListTotal = sPokedex.formCount;

        for (i = 0; i < POKEDEX_FORM_PAGE_SIZE && (sPokedex.formListScroll + i) < sPokedex.formCount; i++)
        {
            u8 absIdx = (u8)(sPokedex.formListScroll + i);
            enum Species fsp = GetSelectedEntryFormAt(absIdx);
            struct CustomMgbaPokedexFormEntry *fEnt = &outPkt->tab.evoForms.forms[i];
            u8 fCost = GetCostForRuleAxis(fsp, sPokedex.rankRuleAxis, sPokedex.rankGimmickAxis);
            u8 fModMask = GetActiveBalanceModMask(fsp);
            u8 fFlags = CUSTOM_POKEDEX_FORM_FLAG_SELECTABLE;
            enum Type gmaxType = TYPE_NONE;

            if (absIdx == sPokedex.formIndex)
                fFlags |= CUSTOM_POKEDEX_FORM_FLAG_ACTIVE;
            if (fModMask != 0u)
                fFlags |= (u8)(CUSTOM_POKEDEX_FORM_FLAG_BALANCE_MOD | ((fModMask & 0x1Fu) << CUSTOM_POKEDEX_FORM_MOD_SHIFT));

            fEnt->species = (u16)fsp;
            fEnt->triggerItem = (u16)FindFormTriggerItem(baseSpecies, fsp);
            fEnt->formKind = ClassifyFormKind(baseSpecies, fsp);
            fEnt->type1 = (u8)GetSpeciesType(fsp, 0);
            fEnt->type2 = (u8)GetSpeciesType(fsp, 1);
            fEnt->costQuarter = fCost;
            fEnt->tier = (u8)CustomSpeciesRank_GetTierFromCost(fCost);
            fEnt->formFlags = fFlags;
            fEnt->gmaxMoveId = (u16)GetSpeciesPrimaryGMaxMove(fsp, &gmaxType);
            visCount++;
        }
        outPkt->tab.evoForms.formListCount = visCount;
    }
}

void CustomPokedexUi_Publish(void)
{
    struct CustomMgbaPokedexPacket pkt;

    CustomPokedexUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishPokedex(&pkt);
}

/* -------------------------------------------------------------------------
 * Input Handlers (Unified Across All 3 Modes)
 * ------------------------------------------------------------------------- */

static bool32 TryEvolutionJump(enum Species targetSpecies)
{
    u16 prevCursor = sPokedex.listCursor;
    u16 prevScroll = sPokedex.listScroll;
    u16 prevSpecies = (u16)GetCurrentSpecies();
    u8 prevForm = sPokedex.formIndex;
    u8 prevTab = sPokedex.activeTab;

    if (sPokedex.mode == CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
        return FALSE;
    if (targetSpecies == SPECIES_NONE || (u16)targetSpecies == prevSpecies)
        return FALSE;
    if (sPokedex.evoHistoryDepth >= CUSTOM_POKEDEX_EVO_HISTORY_MAX)
        return FALSE;

    if (!SelectSpeciesInList(targetSpecies))
        return FALSE;

    sPokedex.evoHistory[sPokedex.evoHistoryDepth].species = prevSpecies;
    sPokedex.evoHistory[sPokedex.evoHistoryDepth].listCursor = prevCursor;
    sPokedex.evoHistory[sPokedex.evoHistoryDepth].listScroll = prevScroll;
    sPokedex.evoHistory[sPokedex.evoHistoryDepth].formIndex = prevForm;
    sPokedex.evoHistory[sPokedex.evoHistoryDepth].activeTab = prevTab;
    sPokedex.evoHistoryDepth++;
    sPokedex.focusPane = CUSTOM_POKEDEX_FOCUS_LIST;
    sPokedex.abilityCursor = 0;
    sPokedex.abilityDetailOpen = FALSE;
    return TRUE;
}

static bool32 TryPopEvolutionHistory(void)
{
    const struct PokedexEvoHistoryFrame *frame;

    if (sPokedex.evoHistoryDepth == 0u)
        return FALSE;

    sPokedex.evoHistoryDepth--;
    frame = &sPokedex.evoHistory[sPokedex.evoHistoryDepth];
    sPokedex.listCursor = frame->listCursor;
    sPokedex.listScroll = frame->listScroll;
    ClampListScroll();
    RebuildFormListForSelectedEntry((enum Species)frame->species);
    if (frame->formIndex < sPokedex.formCount)
        sPokedex.formIndex = frame->formIndex;
    sPokedex.activeTab = frame->activeTab;
    sPokedex.focusPane = CUSTOM_POKEDEX_FOCUS_LIST;
    sPokedex.moveDetailOpen = FALSE;
    sPokedex.abilityCursor = 0;
    sPokedex.abilityDetailOpen = FALSE;
    return TRUE;
}

static bool32 HandleConfirmHomeInput(u16 newKeys)
{
    if (newKeys & (DPAD_LEFT | DPAD_RIGHT | DPAD_UP | DPAD_DOWN))
    {
        sPokedex.confirmHomeYes = !sPokedex.confirmHomeYes;
        PlaySE(SE_SELECT);
        CustomPokedexUi_Publish();
        return TRUE;
    }

    if (newKeys & B_BUTTON)
    {
        sPokedex.confirmHomeOpen = FALSE;
        sPokedex.confirmHomeYes = FALSE;
        PlaySE(SE_SELECT);
        CustomPokedexUi_Publish();
        return TRUE;
    }

    if (newKeys & A_BUTTON)
    {
        bool32 confirmed = sPokedex.confirmHomeYes;
        sPokedex.confirmHomeOpen = FALSE;
        sPokedex.confirmHomeYes = FALSE;
        if (confirmed)
        {
            sPokedex.active = FALSE;
            sPokedex.exitResult = CUSTOM_POKEDEX_EXIT_HOME;
            FreeHeapList();
            PlaySE(SE_PC_OFF);
            return FALSE;
        }
        PlaySE(SE_SELECT);
        CustomPokedexUi_Publish();
        return TRUE;
    }

    return TRUE;
}

static void CycleActiveForm(void)
{
    if (sPokedex.formCount <= 1u)
    {
        PlaySE(SE_BOO);
        return;
    }

    sPokedex.formIndex = (u8)((sPokedex.formIndex + 1u) % sPokedex.formCount);
    SyncFormListScrollToIndex(sPokedex.formIndex);
    sPokedex.moveCursor = 0;
    sPokedex.moveScroll = 0;
    sPokedex.moveDetailOpen = FALSE;
    sPokedex.abilityCursor = 0;
    sPokedex.abilityDetailOpen = FALSE;
    PlaySE(SE_SELECT);
}

static bool32 MoveListCursor(s32 delta)
{
    s32 next;

    if (sPokedex.listCount <= 1u || delta == 0)
        return FALSE;

    next = (s32)sPokedex.listCursor + delta;
    if (next < 0)
        next = (delta == -1) ? (s32)(sPokedex.listCount - 1u) : 0;
    else if (next >= (s32)sPokedex.listCount)
        next = (delta == 1) ? 0 : (s32)(sPokedex.listCount - 1u);

    if ((u16)next == sPokedex.listCursor)
        return FALSE;

    sPokedex.listCursor = (u16)next;
    ClampListScroll();
    RebuildFormListForSelectedEntry((enum Species)GetListSpeciesAt(sPokedex.listCursor));
    sPokedex.moveCursor = 0;
    sPokedex.moveScroll = 0;
    sPokedex.evoFormCursor = 0;
    sPokedex.moveDetailOpen = FALSE;
    sPokedex.abilityCursor = 0;
    sPokedex.abilityDetailOpen = FALSE;
    return TRUE;
}

bool32 CustomPokedexUi_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newVkeys;
    bool32 dirty = FALSE;

    if (!sPokedex.active)
        return FALSE;

    newVkeys = (u16)(vkeys & (u16)(~sPokedex.prevVkeys));
    sPokedex.prevVkeys = vkeys;

    if (sPokedex.confirmHomeOpen)
        return HandleConfirmHomeInput(newKeys);

    if (sPokedex.moveDetailOpen)
    {
        if ((newKeys & (B_BUTTON | A_BUTTON)) || (newVkeys & CUSTOM_MGBA_VKEY_X))
        {
            sPokedex.moveDetailOpen = FALSE;
            PlaySE(SE_SELECT);
            CustomPokedexUi_Publish();
        }
        return TRUE;
    }

    if (sPokedex.abilityDetailOpen)
    {
        // Allow browsing neighboring ability slots directly while modal is open, or dismiss via A/B/X.
        if ((newKeys & (B_BUTTON | A_BUTTON)) || (newVkeys & CUSTOM_MGBA_VKEY_X))
        {
            sPokedex.abilityDetailOpen = FALSE;
            PlaySE(SE_SELECT);
            CustomPokedexUi_Publish();
        }
        else if (newKeys & DPAD_UP)
        {
            u8 nextSlot = StepTab0AbilityCursor(GetCurrentSpecies(), sPokedex.abilityCursor, -1);
            if (nextSlot != sPokedex.abilityCursor)
            {
                sPokedex.abilityCursor = nextSlot;
                PlaySE(SE_SELECT);
                CustomPokedexUi_Publish();
            }
        }
        else if (newKeys & DPAD_DOWN)
        {
            u8 nextSlot = StepTab0AbilityCursor(GetCurrentSpecies(), sPokedex.abilityCursor, 1);
            if (nextSlot != sPokedex.abilityCursor)
            {
                sPokedex.abilityCursor = nextSlot;
                PlaySE(SE_SELECT);
                CustomPokedexUi_Publish();
            }
        }
        return TRUE;
    }

    if ((newKeys & START_BUTTON)
     && sPokedex.mode == CUSTOM_POKEDEX_MODE_TRAINING_JUMP
     && sPokedex.canReturnHome)
    {
        if (sPokedex.draftDirty)
        {
            sPokedex.confirmHomeOpen = TRUE;
            sPokedex.confirmHomeYes = FALSE;
            PlaySE(SE_SELECT);
            CustomPokedexUi_Publish();
            return TRUE;
        }
        sPokedex.active = FALSE;
        sPokedex.exitResult = CUSTOM_POKEDEX_EXIT_HOME;
        FreeHeapList();
        PlaySE(SE_PC_OFF);
        return FALSE;
    }

    if (newKeys & L_BUTTON)
    {
        sPokedex.activeTab = (sPokedex.activeTab == 0u) ? (CUSTOM_POKEDEX_TAB_COUNT - 1u) : (u8)(sPokedex.activeTab - 1u);
        sPokedex.focusPane = CUSTOM_POKEDEX_FOCUS_LIST;
        sPokedex.abilityDetailOpen = FALSE;
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if (newKeys & R_BUTTON)
    {
        sPokedex.activeTab = (u8)((sPokedex.activeTab + 1u) % CUSTOM_POKEDEX_TAB_COUNT);
        sPokedex.focusPane = CUSTOM_POKEDEX_FOCUS_LIST;
        sPokedex.abilityDetailOpen = FALSE;
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_X)
    {
        // While focused on a Tab 0 ability slot, [X] opens Ability Detail (matching status/editor [X] detail muscle memory);
        // everywhere else [X] cycles forms as before.
        if (sPokedex.focusPane == CUSTOM_POKEDEX_FOCUS_DETAIL
         && sPokedex.activeTab == CUSTOM_POKEDEX_TAB_STATS_ABILITIES)
        {
            if (GetTab0AbilityAtSlot(GetCurrentSpecies(), sPokedex.abilityCursor) != ABILITY_NONE)
            {
                sPokedex.abilityDetailOpen = TRUE;
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
            else
            {
                PlaySE(SE_BOO);
            }
        }
        else
        {
            CycleActiveForm();
            dirty = TRUE;
        }
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        if (sPokedex.mode != CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
        {
            sPokedex.rankRuleAxis = (u8)((sPokedex.rankRuleAxis + 1u) % CUSTOM_POKEDEX_RULE_COUNT);
            if (sPokedex.sortMode == CUSTOM_POKEDEX_SORT_RANK_DESC)
                SortListPreservingSelection();
            PlaySE(SE_SELECT);
            dirty = TRUE;
        }
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_ZL)
    {
        if (sPokedex.mode != CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
        {
            enum Species prevSpecies = GetCurrentSpecies();
            sPokedex.rankGimmickAxis = (u8)((sPokedex.rankGimmickAxis + 1u) % CUSTOM_POKEDEX_GIMMICK_COUNT);
            BuildFullSpeciesList();
            if (prevSpecies == SPECIES_NONE || !SelectSpeciesInList(prevSpecies))
                RebuildFormListForSelectedEntry((enum Species)GetListSpeciesAt(0));
            PlaySE(SE_SELECT);
            dirty = TRUE;
        }
    }
    else if ((newVkeys & CUSTOM_MGBA_VKEY_ZR) && sPokedex.activeTab == CUSTOM_POKEDEX_TAB_MOVES)
    {
        u8 filterCount = CUSTOM_POKEDEX_MFILT_BONUS; /* 4 filters when Bonus Moves is OFF */
#if CUSTOM_BALANCE
        if (CustomBalance_IsBonusMovesActive())
            filterCount = CUSTOM_POKEDEX_MFILT_COUNT; /* 5 filters incl. ★新規 when ON */
#endif
        sPokedex.moveFilter = (u8)((sPokedex.moveFilter + 1u) % filterCount);
        sPokedex.moveCursor = 0;
        sPokedex.moveScroll = 0;
        EnsureMoveCount(GetCurrentSpecies());
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if ((newKeys & SELECT_BUTTON) && sPokedex.mode != CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
    {
        sPokedex.sortMode = (u8)((sPokedex.sortMode + 1u) % CUSTOM_POKEDEX_SORT_COUNT);
        SortListPreservingSelection();
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if (sPokedex.focusPane == CUSTOM_POKEDEX_FOCUS_LIST)
    {
        if (newKeys & B_BUTTON)
        {
            if (TryPopEvolutionHistory())
            {
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
            else
            {
                sPokedex.active = FALSE;
                sPokedex.exitResult = CUSTOM_POKEDEX_EXIT_BACK;
                FreeHeapList();
                PlaySE(SE_PC_OFF);
                return FALSE;
            }
        }
        else if (newKeys & A_BUTTON)
        {
            // Each tab enters its own right-pane detail focus without switching tabs.
            if (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_STATS_ABILITIES)
            {
                u8 firstSlot = FindFirstValidTab0Ability(GetCurrentSpecies());
                if (firstSlot != 0xFFu)
                {
                    sPokedex.focusPane = CUSTOM_POKEDEX_FOCUS_DETAIL;
                    sPokedex.abilityCursor = firstSlot;
                    sPokedex.abilityDetailOpen = FALSE;
                    PlaySE(SE_SELECT);
                    dirty = TRUE;
                }
                else
                {
                    PlaySE(SE_BOO);
                }
            }
            else if (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_MOVES)
            {
                EnsureMoveCount(GetCurrentSpecies());
                if (sPokedex.moveCount > 0u)
                {
                    sPokedex.focusPane = CUSTOM_POKEDEX_FOCUS_DETAIL;
                    PlaySE(SE_SELECT);
                    dirty = TRUE;
                }
                else
                {
                    PlaySE(SE_BOO);
                }
            }
            else if (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_EVO_FORMS)
            {
                sPokedex.focusPane = CUSTOM_POKEDEX_FOCUS_DETAIL;
                sPokedex.evoFormCursor = 0;
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
        }
        else if (newKeys & DPAD_UP)
        {
            if (MoveListCursor(-1))
            {
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
        }
        else if (newKeys & DPAD_DOWN)
        {
            if (MoveListCursor(1))
            {
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
        }
        else if ((newKeys & DPAD_LEFT) && sPokedex.mode != CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
        {
            if (MoveListCursor(-(s32)POKEDEX_PAGE_JUMP_STEP))
            {
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
        }
        else if ((newKeys & DPAD_RIGHT) && sPokedex.mode != CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED)
        {
            if (MoveListCursor((s32)POKEDEX_PAGE_JUMP_STEP))
            {
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
        }
    }
    else
    {
        if (newKeys & B_BUTTON)
        {
            sPokedex.focusPane = CUSTOM_POKEDEX_FOCUS_LIST;
            sPokedex.abilityDetailOpen = FALSE;
            PlaySE(SE_SELECT);
            dirty = TRUE;
        }
        else if (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_STATS_ABILITIES)
        {
            enum Species curSp = GetCurrentSpecies();

            if (newKeys & A_BUTTON)
            {
                if (GetTab0AbilityAtSlot(curSp, sPokedex.abilityCursor) != ABILITY_NONE)
                {
                    sPokedex.abilityDetailOpen = TRUE;
                    PlaySE(SE_SELECT);
                    dirty = TRUE;
                }
                else
                {
                    PlaySE(SE_BOO);
                }
            }
            else if (newKeys & DPAD_UP)
            {
                u8 nextSlot = StepTab0AbilityCursor(curSp, sPokedex.abilityCursor, -1);
                if (nextSlot != sPokedex.abilityCursor)
                {
                    sPokedex.abilityCursor = nextSlot;
                    PlaySE(SE_SELECT);
                    dirty = TRUE;
                }
            }
            else if (newKeys & DPAD_DOWN)
            {
                u8 nextSlot = StepTab0AbilityCursor(curSp, sPokedex.abilityCursor, 1);
                if (nextSlot != sPokedex.abilityCursor)
                {
                    sPokedex.abilityCursor = nextSlot;
                    PlaySE(SE_SELECT);
                    dirty = TRUE;
                }
            }
        }
        else if (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_MOVES)
        {
            EnsureMoveCount(GetCurrentSpecies());
            if (newKeys & A_BUTTON)
            {
                if (sPokedex.moveCount > 0u)
                {
                    sPokedex.moveDetailOpen = TRUE;
                    PlaySE(SE_SELECT);
                    dirty = TRUE;
                }
            }
            else if ((newKeys & DPAD_UP) && sPokedex.moveCount > 1u)
            {
                sPokedex.moveCursor = (sPokedex.moveCursor == 0u) ? (u16)(sPokedex.moveCount - 1u) : (u16)(sPokedex.moveCursor - 1u);
                ClampMoveScroll();
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
            else if ((newKeys & DPAD_DOWN) && sPokedex.moveCount > 1u)
            {
                sPokedex.moveCursor = (u16)((sPokedex.moveCursor + 1u) % sPokedex.moveCount);
                ClampMoveScroll();
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
            else if ((newKeys & DPAD_LEFT) && sPokedex.moveCount > 1u)
            {
                sPokedex.moveCursor = (sPokedex.moveCursor > CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE)
                    ? (u16)(sPokedex.moveCursor - CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE)
                    : 0u;
                ClampMoveScroll();
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
            else if ((newKeys & DPAD_RIGHT) && sPokedex.moveCount > 1u)
            {
                u16 next = (u16)(sPokedex.moveCursor + CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE);
                sPokedex.moveCursor = (next < sPokedex.moveCount) ? next : (u16)(sPokedex.moveCount - 1u);
                ClampMoveScroll();
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
        }
        else if (sPokedex.activeTab == CUSTOM_POKEDEX_TAB_EVO_FORMS)
        {
            struct CustomMgbaPokedexEvoEntry evos[CUSTOM_MGBA_POKEDEX_EVOS_MAX];
            u8 evoCount = CollectEvolutionFamily(GetCurrentSpecies(), evos, sPokedex.rankRuleAxis);
            u8 totalItems = (u8)(evoCount + sPokedex.formCount);

            sPokedex.evoCount = evoCount;
            if (totalItems > 0u && sPokedex.evoFormCursor >= totalItems)
                sPokedex.evoFormCursor = (u8)(totalItems - 1u);

            if ((newKeys & DPAD_UP) && totalItems > 1u)
            {
                sPokedex.evoFormCursor = (sPokedex.evoFormCursor == 0u) ? (u8)(totalItems - 1u) : (u8)(sPokedex.evoFormCursor - 1u);
                if (sPokedex.evoFormCursor >= evoCount)
                    SyncFormListScrollToIndex((u8)(sPokedex.evoFormCursor - evoCount));
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
            else if ((newKeys & DPAD_DOWN) && totalItems > 1u)
            {
                sPokedex.evoFormCursor = (u8)((sPokedex.evoFormCursor + 1u) % totalItems);
                if (sPokedex.evoFormCursor >= evoCount)
                    SyncFormListScrollToIndex((u8)(sPokedex.evoFormCursor - evoCount));
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
            else if ((newKeys & (DPAD_LEFT | DPAD_RIGHT)) && sPokedex.formCount > POKEDEX_FORM_PAGE_SIZE)
            {
                u8 totalPages = (u8)((sPokedex.formCount + POKEDEX_FORM_PAGE_SIZE - 1u) / POKEDEX_FORM_PAGE_SIZE);
                u8 curPage = (u8)(sPokedex.formListScroll / POKEDEX_FORM_PAGE_SIZE);
                u8 rowInPage = (sPokedex.evoFormCursor >= evoCount)
                    ? (u8)((sPokedex.evoFormCursor - evoCount) % POKEDEX_FORM_PAGE_SIZE)
                    : 0u;
                u8 nextPage = (newKeys & DPAD_RIGHT)
                    ? (u8)((curPage + 1u) % totalPages)
                    : (u8)((curPage == 0u) ? (totalPages - 1u) : (curPage - 1u));
                u8 targetForm = (u8)(nextPage * POKEDEX_FORM_PAGE_SIZE + rowInPage);

                if (targetForm >= sPokedex.formCount)
                    targetForm = (u8)(sPokedex.formCount - 1u);

                sPokedex.formListScroll = (u8)(nextPage * POKEDEX_FORM_PAGE_SIZE);
                sPokedex.evoFormCursor = (u8)(evoCount + targetForm);
                PlaySE(SE_SELECT);
                dirty = TRUE;
            }
            else if ((newKeys & A_BUTTON) && totalItems > 0u)
            {
                if (sPokedex.evoFormCursor < evoCount)
                {
                    const struct CustomMgbaPokedexEvoEntry *target = &evos[sPokedex.evoFormCursor];
                    if ((target->evoFlags & CUSTOM_POKEDEX_EVO_FLAG_JUMPABLE) != 0u
                     && TryEvolutionJump((enum Species)target->species))
                    {
                        PlaySE(SE_PIN);
                        dirty = TRUE;
                    }
                    else
                    {
                        PlaySE(SE_BOO);
                    }
                }
                else
                {
                    u8 fIdx = (u8)(sPokedex.evoFormCursor - evoCount);
                    if (fIdx < sPokedex.formCount && fIdx != sPokedex.formIndex)
                    {
                        sPokedex.formIndex = fIdx;
                        SyncFormListScrollToIndex(fIdx);
                        sPokedex.moveCursor = 0;
                        sPokedex.moveScroll = 0;
                        sPokedex.abilityCursor = 0;
                        sPokedex.abilityDetailOpen = FALSE;
                        PlaySE(SE_SELECT);
                        dirty = TRUE;
                    }
                }
            }
        }
    }

    if (dirty)
        CustomPokedexUi_Publish();

    return TRUE;
}

u16 CustomPokedexUi_FilterLiveKeys(u16 newKeys, u16 heldKeys)
{
    u16 effectiveKeys = newKeys;
    u16 dirHeld = (u16)(heldKeys & DPAD_ANY);

    if (newKeys & DPAD_ANY)
    {
        sPokedex.repeatDir = (u16)(newKeys & DPAD_ANY);
        sPokedex.repeatTimer = POKEDEX_REPEAT_INITIAL_DELAY;
    }
    else if (dirHeld != 0u && (dirHeld & sPokedex.repeatDir) != 0u)
    {
        if (sPokedex.repeatTimer > 0u)
        {
            sPokedex.repeatTimer--;
        }
        else
        {
            effectiveKeys |= (u16)(dirHeld & sPokedex.repeatDir);
            sPokedex.repeatTimer = POKEDEX_REPEAT_STEP_DELAY;
        }
    }
    else
    {
        sPokedex.repeatDir = 0;
        sPokedex.repeatTimer = 0;
    }

    return effectiveKeys;
}

bool32 CustomPokedexUi_StepLiveFrame(u16 newKeys, u16 heldKeys, u16 vkeys)
{
    return CustomPokedexUi_StepInput(CustomPokedexUi_FilterLiveKeys(newKeys, heldKeys), vkeys);
}

/* -------------------------------------------------------------------------
 * Lifecycle Entry Points (Standalone Home Task & Embedded Sub-Overlays)
 * ------------------------------------------------------------------------- */

static void ResetCommonState(enum CustomMgbaPokedexMode mode, bool32 draftDirty, bool32 canReturnHome, u16 initialVkeys)
{
    FreeHeapList();
    memset(&sPokedex, 0, sizeof(sPokedex));
    sPokedex.active = TRUE;
    sPokedex.mode = (u8)mode;
    sPokedex.focusPane = CUSTOM_POKEDEX_FOCUS_LIST;
    sPokedex.activeTab = CUSTOM_POKEDEX_TAB_STATS_ABILITIES;
    sPokedex.sortMode = CUSTOM_POKEDEX_SORT_NATDEX;
    sPokedex.rankRuleAxis = CUSTOM_POKEDEX_RULE_ANCHOR;
    sPokedex.rankGimmickAxis = CUSTOM_POKEDEX_GIMMICK_NONE;
    sPokedex.moveFilter = CUSTOM_POKEDEX_MFILT_ALL;
    sPokedex.draftDirty = draftDirty ? TRUE : FALSE;
    sPokedex.canReturnHome = canReturnHome ? TRUE : FALSE;
    sPokedex.prevVkeys = initialVkeys;
    sPokedex.exitResult = CUSTOM_POKEDEX_EXIT_NONE;
    sPokedex.cachedMoveSpecies = SPECIES_NONE;
}

bool32 CustomPokedexUi_OpenEmbedded(enum CustomMgbaPokedexMode mode,
                                    enum Species initialSpecies,
                                    bool32 draftDirty,
                                    bool32 canReturnHome,
                                    u16 initialVkeys)
{
    if (mode != CUSTOM_POKEDEX_MODE_FULL && mode != CUSTOM_POKEDEX_MODE_TRAINING_JUMP)
        return FALSE;

    ResetCommonState(mode, draftDirty, canReturnHome, initialVkeys);
    sPokedex.rankGimmickAxis = DefaultGimmickAxisForSpecies(initialSpecies);
    BuildFullSpeciesList();
    if (sPokedex.listCount == 0u)
    {
        FreeHeapList();
        sPokedex.active = FALSE;
        return FALSE;
    }

    if (initialSpecies == SPECIES_NONE || !SelectSpeciesInList(initialSpecies))
        RebuildFormListForSelectedEntry((enum Species)GetListSpeciesAt(0));

    if (mode == CUSTOM_POKEDEX_MODE_TRAINING_JUMP && initialSpecies != SPECIES_NONE && (u32)initialSpecies < NUM_SPECIES)
    {
        sPokedex.originSpecies = (u16)initialSpecies;
        sPokedex.originBaseSpecies = GetListSpeciesAt(sPokedex.listCursor);
    }

    CustomPokedexUi_Publish();
    return TRUE;
}

bool32 CustomPokedexUi_OpenBattleRestricted(const struct CustomPokedexBattleEntry *entries,
                                            u8 entryCount,
                                            u8 initialIndex,
                                            u16 initialVkeys)
{
    u8 count = 0;
    u8 i;

    if (entries == NULL || entryCount == 0u)
        return FALSE;

    ResetCommonState(CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED, FALSE, FALSE, initialVkeys);
    ResolveActiveBattleRegulation(&sPokedex.rankRuleAxis, &sPokedex.rankGimmickAxis, &sPokedex.battleGimmickMask);

    for (i = 0; i < entryCount && count < CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES; i++)
    {
        u16 sp = entries[i].species;
        u8 itemFlags = 0;

        if (sp == SPECIES_NONE || sp >= NUM_SPECIES || !IsSpeciesEnabled((enum Species)sp))
            continue;
        if (entries[i].isOpponent)
            itemFlags |= LIST_ITEM_FLAG_OPPONENT;
        if (entries[i].allowForms)
            itemFlags |= LIST_ITEM_FLAG_ALLOW_FORMS;

        sPokedex.battleList[count].species = sp;
        sPokedex.battleList[count].flags = itemFlags;
        sPokedex.battleList[count].pad = 0;
        count++;
    }

    if (count == 0u)
    {
        sPokedex.active = FALSE;
        return FALSE;
    }

    sPokedex.listCount = count;
    sPokedex.listCursor = (initialIndex < count) ? initialIndex : 0u;
    sPokedex.listScroll = 0u;
    RebuildFormListForSelectedEntry((enum Species)GetListSpeciesAt(sPokedex.listCursor));

    CustomPokedexUi_Publish();
    return TRUE;
}

static void Task_CustomPokedexUi(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();

    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sPokedex.prevVkeys = vkeys;
        return;
    }

    if (!CustomPokedexUi_StepLiveFrame(gMain.newKeys, gMain.heldKeys, vkeys))
    {
        bool8 fromHome = sPokedex.standaloneFromHome;

        sPokedex.standaloneFromHome = FALSE;
        CustomMgbaExt_HideOverlay();
        DestroyTask(taskId);
        if (fromHome)
            CustomHome_OnSubOverlayClosed();
    }
}

bool32 CustomPokedexUi_StartFromHome(void)
{
    u8 taskId;

    if (!CustomMgbaExt_Probe())
        return FALSE;

    if (!CustomPokedexUi_OpenEmbedded(CUSTOM_POKEDEX_MODE_FULL,
                                      SPECIES_NONE,
                                      FALSE,
                                      FALSE,
                                      CustomMgbaExt_ReadVirtualKeys()))
        return FALSE;

    sPokedex.standaloneFromHome = TRUE;
    taskId = CreateTask(Task_CustomPokedexUi, 8);
    gTasks[taskId].data[0] = 1;
    return TRUE;
}

bool32 CustomPokedexUi_IsOpen(void)
{
    return sPokedex.active;
}

enum CustomPokedexExitResult CustomPokedexUi_GetExitResult(void)
{
    return (enum CustomPokedexExitResult)sPokedex.exitResult;
}

bool32 CustomPokedexUi_DidRequestHome(void)
{
    return sPokedex.exitResult == CUSTOM_POKEDEX_EXIT_HOME;
}

void CustomPokedexUi_CloseImmediate(void)
{
    FreeHeapList();
    sPokedex.active = FALSE;
    sPokedex.standaloneFromHome = FALSE;
}

#endif // CUSTOM_POKEDEX_HD_UI && CUSTOM_MGBA_EXT
