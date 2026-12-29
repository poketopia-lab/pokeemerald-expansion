#include "global.h"
#include "battle_main.h"
#include "caps.h"
#include "config/caps.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "pokemon.h"

/*
 * Quick ability-point spreads for Champions mode (0..32 per stat, total <= 66).
 * Uses designated initializers keyed by enum Stat because STAT_SPEED (3) precedes
 * STAT_SPATK (4) in pokeemerald.
 */
static const u8 sStatPointPresets[CUSTOM_STAT_PRESET_COUNT][NUM_STATS] =
{
    [CUSTOM_STAT_PRESET_CLEAR] = {
        [STAT_HP]    = 0,
        [STAT_ATK]   = 0,
        [STAT_DEF]   = 0,
        [STAT_SPEED] = 0,
        [STAT_SPATK] = 0,
        [STAT_SPDEF] = 0,
    },
    [CUSTOM_STAT_PRESET_ATK_SPE_HP] = {
        [STAT_HP]    = 2,
        [STAT_ATK]   = 32,
        [STAT_DEF]   = 0,
        [STAT_SPEED] = 32,
        [STAT_SPATK] = 0,
        [STAT_SPDEF] = 0,
    },
    [CUSTOM_STAT_PRESET_SPA_SPE_HP] = {
        [STAT_HP]    = 2,
        [STAT_ATK]   = 0,
        [STAT_DEF]   = 0,
        [STAT_SPEED] = 32,
        [STAT_SPATK] = 32,
        [STAT_SPDEF] = 0,
    },
    [CUSTOM_STAT_PRESET_HP_ATK_DEF] = {
        [STAT_HP]    = 32,
        [STAT_ATK]   = 32,
        [STAT_DEF]   = 2,
        [STAT_SPEED] = 0,
        [STAT_SPATK] = 0,
        [STAT_SPDEF] = 0,
    },
    [CUSTOM_STAT_PRESET_HP_SPA_SPD] = {
        [STAT_HP]    = 32,
        [STAT_ATK]   = 0,
        [STAT_DEF]   = 0,
        [STAT_SPEED] = 0,
        [STAT_SPATK] = 32,
        [STAT_SPDEF] = 2,
    },
    [CUSTOM_STAT_PRESET_HP_DEF_SPD] = {
        [STAT_HP]    = 32,
        [STAT_ATK]   = 0,
        [STAT_DEF]   = 32,
        [STAT_SPEED] = 0,
        [STAT_SPATK] = 0,
        [STAT_SPDEF] = 2,
    },
};

/*
 * Validates that mon points to a live, non-egg, non-corrupted Pokemon and returns
 * its species in outSpecies when non-NULL.
 *
 * Reading MON_DATA_SPECIES also runs CalculateBoxMonChecksumDecrypt(), so re-checking
 * MON_DATA_SANITY_IS_BAD_EGG afterward guarantees encrypted substruct integrity before
 * any mutation or personality rewrite.
 */
static bool32 IsEditableMon(struct Pokemon *mon, enum Species *outSpecies)
{
    enum Species species;

    // Reject NULL pointers before dereferencing BoxPokemon metadata.
    if (mon == NULL)
        return FALSE;

    // Reject empty slots, Eggs, and already-flagged Bad Eggs.
    if (!GetMonData(mon, MON_DATA_SANITY_HAS_SPECIES)
     || GetMonData(mon, MON_DATA_SANITY_IS_EGG)
     || GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG))
        return FALSE;

    // Decrypt species to verify substruct checksum and reject invalid species IDs.
    species = GetMonData(mon, MON_DATA_SPECIES);
    if (GetMonData(mon, MON_DATA_SANITY_IS_BAD_EGG)
     || species == SPECIES_NONE
     || species >= NUM_SPECIES)
        return FALSE;

    if (outSpecies != NULL)
        *outSpecies = species;

    // Confirmed valid, decrypted, editable Pokemon.
    return TRUE;
}

static void WriteLevelAndRecalculate(struct Pokemon *mon, enum Species species, u8 level)
{
    u32 exp;

    // Align EXP exactly to the species' growth table threshold so GetLevelFromMonExp() matches level.
    exp = gExperienceTables[gSpeciesInfo[species].growthRate][level];
    SetMonData(mon, MON_DATA_EXP, &exp);
    SetMonData(mon, MON_DATA_LEVEL, &level);
    CalculateMonStats(mon);
}

static u8 GetFirstValidAbilitySlot(enum Species species)
{
    u32 i;

    // Scan normal and hidden slots in order for the first populated ability.
    for (i = 0; i < NUM_ABILITY_SLOTS; i++)
    {
        if (GetSpeciesAbility(species, i) != ABILITY_NONE)
            return i;
    }

    // Fallback to slot 0 if a species somehow defines no abilities.
    return 0;
}

static enum Type GetFirstEditableTeraType(void)
{
    u32 type;

    // Locate the lowest non-special type ID (normally TYPE_NORMAL).
    for (type = TYPE_NORMAL; type < NUMBER_OF_MON_TYPES; type++)
    {
        if (CustomStateEditor_IsEditableTeraType(type))
            return type;
    }

    // Safe fallback to TYPE_NORMAL.
    return TYPE_NORMAL;
}

/* -------------------------------------------------------------------------
 * Runtime mode flags
 * ------------------------------------------------------------------------- */

bool32 CustomStateEditor_IsChampionsEvMode(void)
{
    // Require a validated SaveBlock3 so uninitialized tests stay on vanilla EV math.
    if (!CustomSave_IsValid())
        return FALSE;

    // Bit 8 clear = Champions mode (default ON); bit 8 set = Vanilla EV mode.
    return !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE);
}

enum CustomEvMode CustomStateEditor_GetEvMode(void)
{
    // Map active Champions predicate to the public runtime enum.
    if (CustomStateEditor_IsChampionsEvMode())
        return CUSTOM_EV_MODE_CHAMPIONS;

    // Otherwise Vanilla EV mode applies.
    return CUSTOM_EV_MODE_VANILLA;
}

void CustomStateEditor_SetEvMode(enum CustomEvMode mode)
{
    // Bit 8 uses inverted semantics (0 = Champions default, 1 = Vanilla).
    if (mode == CUSTOM_EV_MODE_VANILLA)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE);
}

enum CustomEvMode CustomStateEditor_ToggleEvMode(void)
{
    enum CustomEvMode next;

    // Flip between Champions and Vanilla modes and persist the bit.
    next = CustomStateEditor_IsChampionsEvMode() ? CUSTOM_EV_MODE_VANILLA : CUSTOM_EV_MODE_CHAMPIONS;
    CustomStateEditor_SetEvMode(next);

    // Return the active mode after toggling.
    return CustomStateEditor_GetEvMode();
}

bool32 CustomStateEditor_IsIvFixedMode(void)
{
    // Uninitialized SaveBlock3 does not enforce mode locks.
    if (!CustomSave_IsValid())
        return FALSE;

    // Bit 9 clear = IVs fixed to 31 (default ON); bit 9 set = free 0..31 editing.
    return !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_IV_UNLOCKED);
}

void CustomStateEditor_SetIvFixedMode(bool32 fixed)
{
    // Persist inverted bit 9 (0 = locked to 31, 1 = unlocked).
    if (fixed)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_IV_UNLOCKED);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_IV_UNLOCKED);
}

bool32 CustomStateEditor_ToggleIvFixedMode(void)
{
    bool32 next;

    // Invert current IV fixed-mode state.
    next = !CustomStateEditor_IsIvFixedMode();
    CustomStateEditor_SetIvFixedMode(next);

    // Return the resulting fixed-mode state.
    return CustomStateEditor_IsIvFixedMode();
}

bool32 CustomStateEditor_IsLevelFixedMode(void)
{
    // Uninitialized SaveBlock3 does not enforce mode locks.
    if (!CustomSave_IsValid())
        return FALSE;

    // Bit 10 clear = Level unified at 50 (default ON); bit 10 set = free editing.
    return !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED);
}

void CustomStateEditor_SetLevelFixedMode(bool32 fixed)
{
    // Persist inverted bit 10 (0 = locked to Lv50, 1 = unlocked).
    if (fixed)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED);
}

bool32 CustomStateEditor_ToggleLevelFixedMode(void)
{
    bool32 next;

    // Invert current Lv50 fixed-mode state.
    next = !CustomStateEditor_IsLevelFixedMode();
    CustomStateEditor_SetLevelFixedMode(next);

    // Return the resulting fixed-mode state.
    return CustomStateEditor_IsLevelFixedMode();
}

/* -------------------------------------------------------------------------
 * Champions stat calculation & EV cap hooks
 * ------------------------------------------------------------------------- */

u8 CustomStateEditor_ClampChampionsEv(s32 rawEv)
{
    // Clamp negative inputs to 0.
    if (rawEv <= 0)
        return 0;

    // Clamp legacy vanilla EVs (> 32) to 32 so existing Pokemon never overflow stats.
    if (rawEv > (s32)CUSTOM_STATE_EDITOR_MAX_STAT_POINTS)
        return CUSTOM_STATE_EDITOR_MAX_STAT_POINTS;

    // In-range ability point [0..32].
    return (u8)rawEv;
}

s32 CustomStateEditor_CalcStat(u8 baseStat, s32 iv, s32 ev, s32 level)
{
    // Champions mode: add flat +1 per ability point (0..32) before nature at any level.
    if (CustomStateEditor_IsChampionsEvMode())
        return (((2 * baseStat + iv) * level) / 100) + 5 + CustomStateEditor_ClampChampionsEv(ev);

    // Vanilla formula preserved verbatim when Vanilla mode is active or SaveBlock3 is invalid.
    return (((2 * baseStat + iv + ev / 4) * level) / 100) + 5;
}

s32 CustomStateEditor_CalcMaxHP(u8 baseHP, s32 iv, s32 ev, s32 level)
{
    // Champions mode: add flat +1 per ability point (0..32) to HP at any level.
    if (CustomStateEditor_IsChampionsEvMode())
        return (((2 * baseHP + iv) * level) / 100) + level + 10 + CustomStateEditor_ClampChampionsEv(ev);

    // Vanilla HP formula preserved verbatim when Vanilla mode is active or SaveBlock3 is invalid.
    return (((2 * baseHP + iv + ev / 4) * level) / 100) + level + 10;
}

u32 CustomStateEditor_GetMaxPerStatEvs(void)
{
    // Champions caps each stat at 32 points; Vanilla keeps MAX_PER_STAT_EVS (252).
    if (CustomStateEditor_IsChampionsEvMode())
        return CUSTOM_STATE_EDITOR_MAX_STAT_POINTS;

    return MAX_PER_STAT_EVS;
}

u32 CustomStateEditor_GetMaxTotalEvs(void)
{
    // Champions caps total investment at 66 points; Vanilla keeps MAX_TOTAL_EVS (510).
    if (CustomStateEditor_IsChampionsEvMode())
        return CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS;

    return MAX_TOTAL_EVS;
}

u32 CustomStateEditor_GetItemEvCap(bool32 isVitamin)
{
    // In Champions mode both vitamins and wings cap at 32 per stat.
    if (CustomStateEditor_IsChampionsEvMode())
        return CUSTOM_STATE_EDITOR_MAX_STAT_POINTS;

    // In Vanilla mode preserve the upstream vitamin vs wing cap distinction.
    return isVitamin ? EV_ITEM_RAISE_LIMIT : MAX_PER_STAT_EVS;
}

u32 CustomStateEditor_ScaleEvCap(u32 vanillaCap)
{
    // Keep vanilla milestone values untouched outside Champions mode.
    if (!CustomStateEditor_IsChampionsEvMode())
        return vanillaCap;

    // Saturate full or above-max caps directly to 66.
    if (vanillaCap >= MAX_TOTAL_EVS)
        return CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS;

    // Scale badge milestone proportionally into [0, 66].
    return (vanillaCap * CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS) / MAX_TOTAL_EVS;
}

u8 CustomStateEditor_ConvertVanillaEvStat(u8 vanillaEv)
{
    u32 points;

    // Lv50 conversion (0->0, 4->1, 12->2, ..., 252->32) matching 8 EVs per +1 stat after initial 4.
    points = ((u32)vanillaEv + 4u) / 8u;
    if (points > CUSTOM_STATE_EDITOR_MAX_STAT_POINTS)
        points = CUSTOM_STATE_EDITOR_MAX_STAT_POINTS;

    // Converted ability point guaranteed in [0, 32].
    return (u8)points;
}

enum CustomStateEditorResult CustomStateEditor_ConvertVanillaEvsToChampions(struct Pokemon *mon)
{
    u8 converted[NUM_STATS];
    u32 remaining = CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS;
    u32 i;

    // Reject NULL, empty, Egg, or corrupted Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Convert each stat and cap running total at 66 even if legacy mon exceeded 510 total EVs.
    for (i = 0; i < NUM_STATS; i++)
    {
        u8 pt = CustomStateEditor_ConvertVanillaEvStat((u8)GetMonData(mon, MON_DATA_HP_EV + i));
        if (pt > remaining)
            pt = (u8)remaining;
        converted[i] = pt;
        remaining -= pt;
    }

    // Write converted points and recalculate stats.
    for (i = 0; i < NUM_STATS; i++)
        SetMonData(mon, MON_DATA_HP_EV + i, &converted[i]);
    CalculateMonStats(mon);

    // Conversion succeeded and produced a valid Champions spread.
    return CUSTOM_STATE_EDIT_OK;
}

/* -------------------------------------------------------------------------
 * Ability points / EVs
 * ------------------------------------------------------------------------- */

u16 CustomStateEditor_GetEvTotal(struct Pokemon *mon)
{
    u32 i;
    u16 total = 0;

    // Invalid targets report 0 total points.
    if (!IsEditableMon(mon, NULL))
        return 0;

    // Sum all 6 stat EV fields.
    for (i = 0; i < NUM_STATS; i++)
        total += (u16)GetMonData(mon, MON_DATA_HP_EV + i);

    // Total stored points across HP..SpDef.
    return total;
}

u16 CustomStateEditor_GetRemainingEvBudget(struct Pokemon *mon)
{
    u16 total;
    u32 maxTotal;

    // Invalid targets have no editable budget.
    if (!IsEditableMon(mon, NULL))
        return 0;

    // Compute remaining budget saturated at 0 (handles legacy EVs > 66 cleanly).
    total = CustomStateEditor_GetEvTotal(mon);
    maxTotal = CustomStateEditor_GetMaxTotalEvs();
    if (total >= maxTotal)
        return 0;

    // Remaining points available before hitting the total cap.
    return (u16)(maxTotal - total);
}

u8 CustomStateEditor_GetMaxEditableEvForStat(struct Pokemon *mon, enum Stat stat)
{
    u32 i;
    u32 otherTotal = 0;
    u32 maxTotal;
    u32 maxPerStat;
    u32 remaining;

    // Reject invalid mon or non-base stat index.
    if (!IsEditableMon(mon, NULL) || stat >= NUM_STATS)
        return 0;

    // Sum the other 5 stats to determine remaining total budget for this stat.
    for (i = 0; i < NUM_STATS; i++)
    {
        if (i != (u32)stat)
            otherTotal += GetMonData(mon, MON_DATA_HP_EV + i);
    }

    maxTotal = CustomStateEditor_GetMaxTotalEvs();
    maxPerStat = CustomStateEditor_GetMaxPerStatEvs();
    remaining = (otherTotal >= maxTotal) ? 0 : (maxTotal - otherTotal);

    // Return the tighter of the remaining total budget and the per-stat cap.
    return (u8)(remaining < maxPerStat ? remaining : maxPerStat);
}

enum CustomStateEditorResult CustomStateEditor_SetStatPoint(struct Pokemon *mon, enum Stat stat, u16 value)
{
    u32 i;
    u32 otherTotal = 0;
    u32 maxPerStat;
    u32 maxTotal;
    u8 value8;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Guard invalid stat index (only STAT_HP..STAT_SPDEF are editable).
    if (stat >= NUM_STATS)
        return CUSTOM_STATE_EDIT_ERR_INVALID_STAT;

    // Guard per-stat upper bound (32 in Champions, 252 in Vanilla).
    maxPerStat = CustomStateEditor_GetMaxPerStatEvs();
    if (value > maxPerStat)
        return CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE;

    // Guard total budget across all 6 stats (66 in Champions, 510 in Vanilla).
    maxTotal = CustomStateEditor_GetMaxTotalEvs();
    for (i = 0; i < NUM_STATS; i++)
    {
        if (i != (u32)stat)
            otherTotal += GetMonData(mon, MON_DATA_HP_EV + i);
    }
    if (otherTotal + value > maxTotal)
        return CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED;

    // Persist new ability point / EV and recalculate live stats.
    value8 = (u8)value;
    SetMonData(mon, MON_DATA_HP_EV + stat, &value8);
    CalculateMonStats(mon);

    // Stat updated and stats recalculated.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_SetAllStatPoints(struct Pokemon *mon, const u8 values[NUM_STATS])
{
    u32 i;
    u32 total = 0;
    u32 maxPerStat;
    u32 maxTotal;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Guard NULL input array.
    if (values == NULL)
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Validate all 6 entries atomically before mutating mon.
    maxPerStat = CustomStateEditor_GetMaxPerStatEvs();
    maxTotal = CustomStateEditor_GetMaxTotalEvs();
    for (i = 0; i < NUM_STATS; i++)
    {
        if (values[i] > maxPerStat)
            return CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE;
        total += values[i];
    }
    if (total > maxTotal)
        return CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED;

    // Commit all 6 values and recalculate stats once.
    for (i = 0; i < NUM_STATS; i++)
    {
        u8 v = values[i];
        SetMonData(mon, MON_DATA_HP_EV + i, &v);
    }
    CalculateMonStats(mon);

    // Atomic 6-stat update succeeded.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_ClearAllStatPoints(struct Pokemon *mon)
{
    // Reuse the zero preset for atomic 6-stat clear and recalculation.
    return CustomStateEditor_SetAllStatPoints(mon, sStatPointPresets[CUSTOM_STAT_PRESET_CLEAR]);
}

bool32 CustomStateEditor_GetStatPointPreset(enum CustomStatPointPreset preset, u8 outValues[NUM_STATS])
{
    u32 i;

    // Reject out-of-range preset IDs or NULL destination buffer.
    if (preset >= CUSTOM_STAT_PRESET_COUNT || outValues == NULL)
        return FALSE;

    // Copy preset spread indexed by enum Stat.
    for (i = 0; i < NUM_STATS; i++)
        outValues[i] = sStatPointPresets[preset][i];

    // Valid preset copied.
    return TRUE;
}

enum CustomStateEditorResult CustomStateEditor_ApplyStatPointPreset(struct Pokemon *mon, enum CustomStatPointPreset preset)
{
    // Guard invalid preset ID before touching mon.
    if (preset >= CUSTOM_STAT_PRESET_COUNT)
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Apply preset atomically via SetAllStatPoints (verifies mon and active caps).
    return CustomStateEditor_SetAllStatPoints(mon, sStatPointPresets[preset]);
}

/* -------------------------------------------------------------------------
 * Individual Values (IVs) & Level
 * ------------------------------------------------------------------------- */

enum CustomStateEditorResult CustomStateEditor_SetIv(struct Pokemon *mon, enum Stat stat, u8 iv)
{
    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Guard invalid stat index.
    if (stat >= NUM_STATS)
        return CUSTOM_STATE_EDIT_ERR_INVALID_STAT;

    // Reject direct IV edits while IV-31 fixed mode is ON.
    if (CustomStateEditor_IsIvFixedMode())
        return CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE;

    // Guard IV upper bound (31).
    if (iv > MAX_PER_STAT_IVS)
        return CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE;

    // Write IV and recalculate live stats.
    SetMonData(mon, MON_DATA_HP_IV + stat, &iv);
    CalculateMonStats(mon);

    // IV updated and stats recalculated.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_SetAllIvs(struct Pokemon *mon, const u8 ivs[NUM_STATS])
{
    u32 i;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Guard NULL input array.
    if (ivs == NULL)
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Reject direct IV edits while IV-31 fixed mode is ON.
    if (CustomStateEditor_IsIvFixedMode())
        return CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE;

    // Validate all 6 IVs before mutating mon.
    for (i = 0; i < NUM_STATS; i++)
    {
        if (ivs[i] > MAX_PER_STAT_IVS)
            return CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE;
    }

    // Write all 6 IVs and recalculate stats once.
    for (i = 0; i < NUM_STATS; i++)
    {
        u8 v = ivs[i];
        SetMonData(mon, MON_DATA_HP_IV + i, &v);
    }
    CalculateMonStats(mon);

    // All 6 IVs updated cleanly.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_EnforceFixedIvs(struct Pokemon *mon)
{
    u32 i;
    u8 fixedIv = CUSTOM_STATE_EDITOR_FIXED_IV;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Force all 6 IVs to 31 and recalculate stats.
    for (i = 0; i < NUM_STATS; i++)
        SetMonData(mon, MON_DATA_HP_IV + i, &fixedIv);
    CalculateMonStats(mon);

    // All 6 IVs are now 31.
    return CUSTOM_STATE_EDIT_OK;
}

u8 CustomStateEditor_GetMaxEditableLevel(void)
{
    u32 cap;

    // When Lv50 unified mode is ON, the editable level ceiling is fixed at 50.
    if (CustomStateEditor_IsLevelFixedMode())
        return CUSTOM_STATE_EDITOR_FIXED_LEVEL;

    // Respect configured level cap (returns MAX_LEVEL == 100 under LEVEL_CAP_NONE).
    cap = GetCurrentLevelCap();
    if (cap < MIN_LEVEL)
        return MIN_LEVEL;
    if (cap > MAX_LEVEL)
        return MAX_LEVEL;

    // Clamped level ceiling in [1, 100].
    return (u8)cap;
}

enum CustomStateEditorResult CustomStateEditor_SetLevel(struct Pokemon *mon, u8 level)
{
    enum Species species;
    u8 maxLevel;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, &species))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Reject direct level edits while Lv50 unified mode is ON.
    if (CustomStateEditor_IsLevelFixedMode())
        return CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE;

    // Guard level bounds [MIN_LEVEL, maxEditableLevel].
    maxLevel = CustomStateEditor_GetMaxEditableLevel();
    if (level < MIN_LEVEL || level > maxLevel)
        return CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE;

    // Update EXP, cached level, and stats consistently.
    WriteLevelAndRecalculate(mon, species, level);

    // Level updated and stats recalculated.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_EnforceFixedLevel(struct Pokemon *mon)
{
    enum Species species;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, &species))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Normalize EXP and level to Lv50 and recalculate stats.
    WriteLevelAndRecalculate(mon, species, CUSTOM_STATE_EDITOR_FIXED_LEVEL);

    // Pokemon is now normalized to Lv50.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_EnforceModeConstraints(struct Pokemon *mon)
{
    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Apply each active fixed-mode lock without altering unlocked attributes.
    if (CustomStateEditor_IsIvFixedMode())
        CustomStateEditor_EnforceFixedIvs(mon);
    if (CustomStateEditor_IsLevelFixedMode())
        CustomStateEditor_EnforceFixedLevel(mon);

    // Active mode constraints enforced.
    return CUSTOM_STATE_EDIT_OK;
}

/* -------------------------------------------------------------------------
 * Dynamax, Gigantamax, Terastal, Friendship
 * ------------------------------------------------------------------------- */

enum CustomStateEditorResult CustomStateEditor_SetDynamaxLevel(struct Pokemon *mon, u8 level)
{
    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Only binary 0 or 10 is permitted; intermediate values 1..9 are strictly rejected.
    if (level != CUSTOM_STATE_EDITOR_DYNAMAX_OFF && level != CUSTOM_STATE_EDITOR_DYNAMAX_MAX)
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Write validated Dynamax level.
    SetMonData(mon, MON_DATA_DYNAMAX_LEVEL, &level);

    // Dynamax level set to 0 or 10.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_ToggleDynamaxLevel(struct Pokemon *mon)
{
    u8 current;
    u8 next;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Snap any non-10 value to 10, and 10 back to 0.
    current = (u8)GetMonData(mon, MON_DATA_DYNAMAX_LEVEL);
    next = (current >= CUSTOM_STATE_EDITOR_DYNAMAX_MAX)
         ? CUSTOM_STATE_EDITOR_DYNAMAX_OFF
         : CUSTOM_STATE_EDITOR_DYNAMAX_MAX;

    // Commit binary Dynamax toggle.
    return CustomStateEditor_SetDynamaxLevel(mon, next);
}

enum CustomStateEditorResult CustomStateEditor_SetGigantamaxFactor(struct Pokemon *mon, bool32 enabled)
{
    u8 flag;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Normalize boolean to 0/1 bitfield value and write.
    flag = enabled ? TRUE : FALSE;
    SetMonData(mon, MON_DATA_GIGANTAMAX_FACTOR, &flag);

    // Gigantamax factor updated.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_ToggleGigantamaxFactor(struct Pokemon *mon)
{
    bool32 current;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Invert MON_DATA_GIGANTAMAX_FACTOR.
    current = GetMonData(mon, MON_DATA_GIGANTAMAX_FACTOR) != 0;
    return CustomStateEditor_SetGigantamaxFactor(mon, !current);
}

bool32 CustomStateEditor_IsEditableTeraType(enum Type type)
{
    // Exclude out-of-range IDs and special-case types (TYPE_NONE, TYPE_MYSTERY, TYPE_STELLAR).
    return type < NUMBER_OF_MON_TYPES && !gTypesInfo[type].isSpecialCaseType;
}

bool32 CustomStateEditor_CanEditTeraType(enum Species species)
{
    species = SanitizeSpeciesId(species);

    // SPECIES_NONE cannot be edited.
    if (species == SPECIES_NONE)
        return FALSE;

    // Species with a non-zero forceTeraType (e.g. Ogerpon masks, Terapagos) are locked.
    return gSpeciesInfo[species].forceTeraType == TYPE_NONE;
}

enum Type CustomStateEditor_GetNextTeraType(enum Type currentType, s8 delta)
{
    s32 type = currentType;
    s32 step;
    u32 i;

    // Normalize invalid/special starting types to the first standard type.
    if (!CustomStateEditor_IsEditableTeraType(currentType))
        type = GetFirstEditableTeraType();

    // Zero delta simply returns the normalized editable type.
    if (delta == 0)
        return (enum Type)type;

    // Step one unit at a time across [TYPE_NORMAL..NUMBER_OF_MON_TYPES-1], skipping special types.
    step = (delta > 0) ? 1 : -1;
    for (i = 0; i < NUMBER_OF_MON_TYPES; i++)
    {
        type += step;
        if (type < TYPE_NORMAL)
            type = NUMBER_OF_MON_TYPES - 1;
        else if (type >= NUMBER_OF_MON_TYPES)
            type = TYPE_NORMAL;

        if (CustomStateEditor_IsEditableTeraType((enum Type)type))
            return (enum Type)type;
    }

    // Fallback to the normalized starting type.
    return GetFirstEditableTeraType();
}

enum CustomStateEditorResult CustomStateEditor_SetTeraType(struct Pokemon *mon, enum Type teraType)
{
    enum Species species;
    u8 type8;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, &species))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Reject species whose Tera type is forced by species data (e.g. Ogerpon, Terapagos).
    if (!CustomStateEditor_CanEditTeraType(species))
        return CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES;

    // Reject special-case types (TYPE_NONE, TYPE_MYSTERY, TYPE_STELLAR) and out-of-range IDs.
    if (!CustomStateEditor_IsEditableTeraType(teraType))
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Write validated Tera type.
    type8 = (u8)teraType;
    SetMonData(mon, MON_DATA_TERA_TYPE, &type8);

    // Tera type updated.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_SetFriendship(struct Pokemon *mon, u16 friendship)
{
    u8 value8;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Guard friendship upper bound (255).
    if (friendship > MAX_FRIENDSHIP)
        return CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE;

    // Write friendship and recalculate stats (for B_FRIENDSHIP_BOOST consistency).
    value8 = (u8)friendship;
    SetMonData(mon, MON_DATA_FRIENDSHIP, &value8);
    CalculateMonStats(mon);

    // Friendship updated cleanly.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_SetFriendshipMin(struct Pokemon *mon)
{
    // Quick setter for 0 friendship.
    return CustomStateEditor_SetFriendship(mon, 0);
}

enum CustomStateEditorResult CustomStateEditor_SetFriendshipMax(struct Pokemon *mon)
{
    // Quick setter for 255 (MAX_FRIENDSHIP).
    return CustomStateEditor_SetFriendship(mon, MAX_FRIENDSHIP);
}

/* -------------------------------------------------------------------------
 * Hidden Nature, Ability Slot, Ball, Gender
 * ------------------------------------------------------------------------- */

u8 CustomStateEditor_GetNextNature(u8 currentNature, s8 delta)
{
    // Clamp corrupted nature input into [0, NUM_NATURES - 1].
    if (currentNature >= NUM_NATURES)
        currentNature = 0;

    // Step forward or backward with wrap-around.
    if (delta > 0)
        return (currentNature + 1u >= NUM_NATURES) ? 0u : (u8)(currentNature + 1u);
    if (delta < 0)
        return (currentNature == 0u) ? (u8)(NUM_NATURES - 1u) : (u8)(currentNature - 1u);

    // Zero delta returns normalized currentNature.
    return currentNature;
}

enum CustomStateEditorResult CustomStateEditor_SetHiddenNature(struct Pokemon *mon, u8 nature)
{
    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Guard nature ID range [0, NUM_NATURES - 1].
    if (nature >= NUM_NATURES)
        return CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE;

    // Update Mint/hidden nature and recalculate stats immediately.
    SetMonData(mon, MON_DATA_HIDDEN_NATURE, &nature);
    CalculateMonStats(mon);

    // Hidden nature updated and stats recalculated.
    return CUSTOM_STATE_EDIT_OK;
}

bool32 CustomStateEditor_IsValidAbilitySlot(enum Species species, u8 slot)
{
    species = SanitizeSpeciesId(species);

    // Reject SPECIES_NONE or out-of-range slot indices.
    if (species == SPECIES_NONE || slot >= NUM_ABILITY_SLOTS)
        return FALSE;

    // Slot is selectable only when the species defines a real ability (not ABILITY_NONE).
    return GetSpeciesAbility(species, slot) != ABILITY_NONE;
}

u8 CustomStateEditor_GetNextValidAbilitySlot(enum Species species, u8 currentSlot, s8 delta)
{
    s32 slot;
    s32 step;
    u32 i;

    species = SanitizeSpeciesId(species);
    if (species == SPECIES_NONE)
        return 0;

    // Normalize starting slot if out of range or pointing to ABILITY_NONE.
    if (!CustomStateEditor_IsValidAbilitySlot(species, currentSlot))
        currentSlot = GetFirstValidAbilitySlot(species);

    // Zero delta simply returns the normalized valid slot.
    if (delta == 0)
        return currentSlot;

    // Scan across NUM_ABILITY_SLOTS skipping any ABILITY_NONE holes.
    slot = currentSlot;
    step = (delta > 0) ? 1 : -1;
    for (i = 0; i < NUM_ABILITY_SLOTS; i++)
    {
        slot += step;
        if (slot < 0)
            slot = NUM_ABILITY_SLOTS - 1;
        else if (slot >= NUM_ABILITY_SLOTS)
            slot = 0;

        if (GetSpeciesAbility(species, (u8)slot) != ABILITY_NONE)
            return (u8)slot;
    }

    // Single-ability species stay on currentSlot.
    return currentSlot;
}

enum CustomStateEditorResult CustomStateEditor_SetAbilitySlot(struct Pokemon *mon, u8 slot)
{
    enum Species species;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, &species))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Guard slot index range [0, NUM_ABILITY_SLOTS - 1].
    if (slot >= NUM_ABILITY_SLOTS)
        return CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE;

    // Reject slots whose species ability is ABILITY_NONE.
    if (GetSpeciesAbility(species, slot) == ABILITY_NONE)
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Commit valid ability slot.
    SetMonData(mon, MON_DATA_ABILITY_NUM, &slot);

    // Ability slot updated.
    return CUSTOM_STATE_EDIT_OK;
}

bool32 CustomStateEditor_IsEditableBall(enum PokeBall ball)
{
    // Permit standard caught balls [BALL_POKE..POKEBALL_COUNT-1], excluding BALL_STRANGE (0).
    return ball >= BALL_POKE && ball < POKEBALL_COUNT;
}

enum PokeBall CustomStateEditor_GetNextBall(enum PokeBall currentBall, s8 delta)
{
    // Normalize out-of-range or BALL_STRANGE inputs to BALL_POKE.
    if (!CustomStateEditor_IsEditableBall(currentBall))
        currentBall = BALL_POKE;

    // Step forward or backward across [BALL_POKE, POKEBALL_COUNT - 1].
    if (delta > 0)
        return (currentBall + 1 >= POKEBALL_COUNT) ? BALL_POKE : (enum PokeBall)(currentBall + 1);
    if (delta < 0)
        return (currentBall <= BALL_POKE) ? (enum PokeBall)(POKEBALL_COUNT - 1) : (enum PokeBall)(currentBall - 1);

    // Zero delta returns normalized ball.
    return currentBall;
}

enum CustomStateEditorResult CustomStateEditor_SetBall(struct Pokemon *mon, enum PokeBall ball)
{
    u8 ball8;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, NULL))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Reject BALL_STRANGE (0) and out-of-range ball IDs.
    if (!CustomStateEditor_IsEditableBall(ball))
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Commit Poke Ball ID.
    ball8 = (u8)ball;
    SetMonData(mon, MON_DATA_POKEBALL, &ball8);

    // Ball updated.
    return CUSTOM_STATE_EDIT_OK;
}

bool32 CustomStateEditor_CanEditGender(enum Species species)
{
    species = SanitizeSpeciesId(species);

    // SPECIES_NONE cannot switch gender.
    if (species == SPECIES_NONE)
        return FALSE;

    // Lock 100% male, 100% female, and genderless species.
    switch (gSpeciesInfo[species].genderRatio)
    {
    case MON_MALE:
    case MON_FEMALE:
    case MON_GENDERLESS:
        return FALSE;
    default:
        return TRUE;
    }
}

bool32 CustomStateEditor_TryBuildGenderPersonality(struct Pokemon *mon, u8 targetGender, u32 *outPersonality)
{
    enum Species species;
    u32 personality;
    u32 personalityBase;
    u8 currentNature;
    u32 pass;
    u32 i;

    // Guard NULL output, invalid Pokemon, or unsupported target gender.
    if (outPersonality == NULL || !IsEditableMon(mon, &species))
        return FALSE;
    if (targetGender != MON_MALE && targetGender != MON_FEMALE)
        return FALSE;

    // Lock fixed-gender and genderless species.
    if (!CustomStateEditor_CanEditGender(species))
        return FALSE;

    personality = GetMonData(mon, MON_DATA_PERSONALITY);
    personalityBase = personality & 0xFFFFFF00u;
    currentNature = GetNatureFromPersonality(personality);

    // Pass 0 prefers preserving personality%25 nature; Pass 1 falls back to any matching low byte.
    for (pass = 0; pass < 2; pass++)
    {
        for (i = 0; i < 0x100u; i++)
        {
            u32 candidate = personalityBase | i;

            if (GetGenderFromSpeciesAndPersonality(species, candidate) != targetGender)
                continue;
            if (pass == 0 && GetNatureFromPersonality(candidate) != currentNature)
                continue;

            *outPersonality = candidate;
            return TRUE;
        }
    }

    // No candidate low byte matched targetGender.
    return FALSE;
}

enum CustomStateEditorResult CustomStateEditor_SetGender(struct Pokemon *mon, u8 targetGender)
{
    enum Species species;
    u32 newPersonality;

    // Guard invalid/corrupted target Pokemon (IsEditableMon verifies checksum first).
    if (!IsEditableMon(mon, &species))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Lock fixed-gender (100% male / 100% female) and genderless species.
    if (!CustomStateEditor_CanEditGender(species))
        return CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES;

    // Only MON_MALE and MON_FEMALE are valid target genders for dual-gender species.
    if (targetGender != MON_MALE && targetGender != MON_FEMALE)
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Already at target gender; succeed without rewriting personality.
    if (GetMonGender(mon) == targetGender)
        return CUSTOM_STATE_EDIT_OK;

    // Build a low-byte-adjusted personality matching targetGender.
    if (!CustomStateEditor_TryBuildGenderPersonality(mon, targetGender, &newPersonality))
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Upstream UpdateMonPersonality() reorders and re-encrypts all 4 substructs,
    // recomputes checksum, and preserves MON_DATA_IS_SHINY / HIDDEN_NATURE / TERA_TYPE.
    UpdateMonPersonality(&mon->box, newPersonality);
    CalculateMonStats(mon);

    // Gender updated with encrypted substructs, shininess, and hidden nature preserved.
    return CUSTOM_STATE_EDIT_OK;
}

enum CustomStateEditorResult CustomStateEditor_ToggleGender(struct Pokemon *mon)
{
    enum Species species;
    u8 targetGender;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, &species))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Lock fixed-gender and genderless species.
    if (!CustomStateEditor_CanEditGender(species))
        return CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES;

    // Flip MON_MALE <-> MON_FEMALE via CustomStateEditor_SetGender().
    targetGender = (GetMonGender(mon) == MON_MALE) ? MON_FEMALE : MON_MALE;
    return CustomStateEditor_SetGender(mon, targetGender);
}

bool32 CustomStateEditor_CanEditCapForm(enum Species species)
{
    species = SanitizeSpeciesId(species);

    // Only the 8 contiguous Ash Cap Pikachu forms support free cap switching.
    return (species >= SPECIES_PIKACHU_ORIGINAL && species <= SPECIES_PIKACHU_WORLD);
}

enum Species CustomStateEditor_GetNextCapForm(enum Species currentSpecies, s8 delta)
{
    const s32 capCount = (s32)(SPECIES_PIKACHU_WORLD - SPECIES_PIKACHU_ORIGINAL + 1);
    s32 idx;

    // Normalize non-Cap species defensively to the first Cap form.
    if (!CustomStateEditor_CanEditCapForm(currentSpecies))
        return SPECIES_PIKACHU_ORIGINAL;

    idx = (s32)(currentSpecies - SPECIES_PIKACHU_ORIGINAL);
    if (delta == 0)
        return (enum Species)(SPECIES_PIKACHU_ORIGINAL + idx);

    idx = (idx + ((delta > 0) ? 1 : -1) + capCount) % capCount;
    return (enum Species)(SPECIES_PIKACHU_ORIGINAL + idx);
}

enum CustomStateEditorResult CustomStateEditor_SetCapForm(struct Pokemon *mon, enum Species targetSpecies)
{
    enum Species curSpecies;
    u16 species16;

    // Guard invalid target Pokemon.
    if (!IsEditableMon(mon, &curSpecies))
        return CUSTOM_STATE_EDIT_ERR_INVALID_MON;

    // Restrict cap switching strictly to Ash Cap Pikachu forms.
    if (!CustomStateEditor_CanEditCapForm(curSpecies))
        return CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES;

    // Reject destination species outside the 8 Cap Pikachu forms.
    if (!CustomStateEditor_CanEditCapForm(targetSpecies))
        return CUSTOM_STATE_EDIT_ERR_INVALID_VALUE;

    // Apply species ID swap while preserving all other mon fields and recalculating stats.
    species16 = (u16)targetSpecies;
    SetMonData(mon, MON_DATA_SPECIES, &species16);
    CalculateMonStats(mon);

    // Cap form updated cleanly.
    return CUSTOM_STATE_EDIT_OK;
}
