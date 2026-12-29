#ifndef GUARD_CUSTOM_STATE_EDITOR_H
#define GUARD_CUSTOM_STATE_EDITOR_H

#include "gba/types.h"
#include "constants/pokeball.h"
#include "constants/pokemon.h"
#include "constants/species.h"

struct Pokemon;

/*
 * Champions ability-point stat rules and status-editor core API.
 *
 * Design contract:
 * - Ability points (0..32 per stat, total <= 66) are stored directly in the
 *   existing u8 BoxPokemon EV fields (MON_DATA_HP_EV..MON_DATA_SPDEF_EV) so
 *   SaveBlock1/2/3 and PokemonStorage layouts stay unchanged.
 * - While Champions EV mode is active (CustomSave_IsValid() &&
 *   !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_VANILLA_EV_MODE)), CalculateMonStatsCont
 *   adds a flat +point (clamped to 32 for legacy EVs > 32) before nature
 *   modification on both non-HP stats and HP, across all levels (1..100).
 * - Mode flags use 0 = default ON / 1 = OFF/unlocked semantics in
 *   CustomSaveData.customFlags[] bits 8..10 so SaveBlock3 size (288 B) and
 *   CUSTOM_SAVE_VERSION (4) remain untouched and CustomSave_InitDefaults()
 *   leaves bits 1..127 FALSE.
 * - Gender edits rewrite encrypted substructs via upstream UpdateMonPersonality(),
 *   preserving checksum, shininess, hidden nature, and effective Tera type.
 */

#define CUSTOM_STATE_EDITOR_MAX_STAT_POINTS     32u
#define CUSTOM_STATE_EDITOR_MAX_TOTAL_POINTS    66u
#define CUSTOM_STATE_EDITOR_FIXED_IV            MAX_PER_STAT_IVS
#define CUSTOM_STATE_EDITOR_FIXED_LEVEL         50u
#define CUSTOM_STATE_EDITOR_DYNAMAX_OFF         0u
#define CUSTOM_STATE_EDITOR_DYNAMAX_MAX         MAX_DYNAMAX_LEVEL

/*
 * Runtime EV / ability-point calculation mode (backed by customFlags bit 8).
 * Kept as a runtime enum (never evaluated by preprocessor #if).
 */
enum CustomEvMode
{
    CUSTOM_EV_MODE_CHAMPIONS = 0, /* 0..32 per stat, total <= 66, flat +1/point (default) */
    CUSTOM_EV_MODE_VANILLA = 1,   /* Vanilla 0..252 per stat, total <= 510, (ev / 4) * level / 100 */
};

/*
 * Quick ability-point spread presets for Champions mode (total <= 66).
 */
enum CustomStatPointPreset
{
    CUSTOM_STAT_PRESET_CLEAR = 0,       /* 0 / 0 / 0 / 0 / 0 / 0 (total 0) */
    CUSTOM_STAT_PRESET_ATK_SPE_HP,      /* HP 2, Atk 32, Spe 32 (total 66) */
    CUSTOM_STAT_PRESET_SPA_SPE_HP,      /* HP 2, SpA 32, Spe 32 (total 66) */
    CUSTOM_STAT_PRESET_HP_ATK_DEF,      /* HP 32, Atk 32, Def 2 (total 66) */
    CUSTOM_STAT_PRESET_HP_SPA_SPD,      /* HP 32, SpA 32, SpD 2 (total 66) */
    CUSTOM_STAT_PRESET_HP_DEF_SPD,      /* HP 32, Def 32, SpD 2 (total 66) */
    CUSTOM_STAT_PRESET_COUNT,
};

/*
 * Structured mutation result codes returned by state-editor setters so callers
 * and future HD UI layers can distinguish mode locks, species locks, and bounds errors.
 */
enum CustomStateEditorResult
{
    CUSTOM_STATE_EDIT_OK = 0,
    CUSTOM_STATE_EDIT_ERR_INVALID_MON,
    CUSTOM_STATE_EDIT_ERR_INVALID_STAT,
    CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE,
    CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED,
    CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE,
    CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES,
    CUSTOM_STATE_EDIT_ERR_INVALID_VALUE,
    CUSTOM_STATE_EDIT_ERR_INSUFFICIENT_BP,
};

/* -------------------------------------------------------------------------
 * Runtime mode flags (SaveBlock3.custom.customFlags bits 8..10)
 * ------------------------------------------------------------------------- */

/*
 * Reports whether the Champions ability-point stat system is currently active.
 *
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and CUSTOM_SAVE_FLAG_VANILLA_EV_MODE
 *   is clear; FALSE when SaveBlock3 is uninitialized or Vanilla EV mode is selected.
 * Preconditions:
 *   gSaveBlock3Ptr is initialized.
 */
bool32 CustomStateEditor_IsChampionsEvMode(void);

/*
 * Returns the active runtime EV / ability-point calculation mode.
 *
 * Returns:
 *   CUSTOM_EV_MODE_CHAMPIONS when Champions mode is active; CUSTOM_EV_MODE_VANILLA otherwise.
 */
enum CustomEvMode CustomStateEditor_GetEvMode(void);

/*
 * Switches between Champions ability-point mode and Vanilla EV mode without
 * altering SaveBlock3 layout or mutating existing Pokemon EV bytes.
 *
 * Params:
 *   mode - CUSTOM_EV_MODE_CHAMPIONS clears bit 8; CUSTOM_EV_MODE_VANILLA sets bit 8.
 * Preconditions:
 *   CustomSave_InitDefaults() or CustomSave_OnLoad() has initialized SaveBlock3.
 * Postconditions:
 *   CustomStateEditor_GetEvMode() == mode (when CustomSave_IsValid() is TRUE).
 */
void CustomStateEditor_SetEvMode(enum CustomEvMode mode);

/*
 * Toggles the active EV mode between Champions and Vanilla.
 *
 * Returns:
 *   The new enum CustomEvMode after toggling.
 */
enum CustomEvMode CustomStateEditor_ToggleEvMode(void);

/*
 * Reports whether IVs are locked to 31 (fixed mode) in the state editor.
 *
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and CUSTOM_SAVE_FLAG_IV_UNLOCKED is clear;
 *   FALSE when SaveBlock3 is uninitialized or free 0..31 IV editing is unlocked.
 */
bool32 CustomStateEditor_IsIvFixedMode(void);

/*
 * Sets whether IVs are locked to 31 (fixed == TRUE) or freely editable 0..31 (FALSE).
 *
 * Params:
 *   fixed - TRUE clears CUSTOM_SAVE_FLAG_IV_UNLOCKED; FALSE sets it.
 * Postconditions:
 *   CustomStateEditor_IsIvFixedMode() == fixed (when CustomSave_IsValid() is TRUE).
 */
void CustomStateEditor_SetIvFixedMode(bool32 fixed);

/*
 * Toggles IV fixed mode (31-locked vs 0..31 unlocked).
 *
 * Returns:
 *   The new fixed-mode state (TRUE if locked to 31, FALSE if unlocked).
 */
bool32 CustomStateEditor_ToggleIvFixedMode(void);

/*
 * Reports whether Pokemon levels are unified at Lv50 (fixed mode) in the state editor.
 *
 * Returns:
 *   TRUE when CustomSave_IsValid() is TRUE and CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED is clear;
 *   FALSE when SaveBlock3 is uninitialized or free level editing is unlocked.
 */
bool32 CustomStateEditor_IsLevelFixedMode(void);

/*
 * Sets whether level editing is locked to Lv50 (fixed == TRUE) or unlocked (FALSE).
 *
 * Params:
 *   fixed - TRUE clears CUSTOM_SAVE_FLAG_LEVEL_UNLOCKED; FALSE sets it.
 * Postconditions:
 *   CustomStateEditor_IsLevelFixedMode() == fixed (when CustomSave_IsValid() is TRUE).
 */
void CustomStateEditor_SetLevelFixedMode(bool32 fixed);

/*
 * Toggles Lv50 fixed mode (Lv50-locked vs free editing).
 *
 * Returns:
 *   The new fixed-mode state (TRUE if locked to Lv50, FALSE if unlocked).
 */
bool32 CustomStateEditor_ToggleLevelFixedMode(void);

/* -------------------------------------------------------------------------
 * Champions stat calculation & EV cap hooks (called by pokemon.c / caps.c / field_specials.c)
 * ------------------------------------------------------------------------- */

/*
 * Clamps a raw stored EV value into the Champions per-stat point range [0, 32].
 *
 * Params:
 *   rawEv - Stored EV byte (may exceed 32 on legacy or vanilla-trained Pokemon).
 * Returns:
 *   0 if rawEv <= 0, 32 if rawEv > 32, otherwise rawEv.
 */
u8 CustomStateEditor_ClampChampionsEv(s32 rawEv);

/*
 * Computes an un-natured non-HP stat value for CalculateMonStatsCont().
 *
 * Params:
 *   baseStat - Species base stat (Atk/Def/SpA/SpD/Spe).
 *   iv       - Effective stat IV (31 when hyper-trained).
 *   ev       - Stored EV / ability-point byte.
 *   level    - Pokemon level [1..100].
 * Returns:
 *   In Champions mode: (((2 * baseStat + iv) * level) / 100) + 5 + clamp(ev, 0, 32).
 *   In Vanilla mode:   (((2 * baseStat + iv + ev / 4) * level) / 100) + 5.
 */
s32 CustomStateEditor_CalcStat(u8 baseStat, s32 iv, s32 ev, s32 level);

/*
 * Computes max HP (excluding Shedinja special handling) for CalculateMonStatsCont().
 *
 * Params:
 *   baseHP - Species base HP stat.
 *   iv     - Effective HP IV (31 when hyper-trained).
 *   ev     - Stored HP EV / ability-point byte.
 *   level  - Pokemon level [1..100].
 * Returns:
 *   In Champions mode: (((2 * baseHP + iv) * level) / 100) + level + 10 + clamp(ev, 0, 32).
 *   In Vanilla mode:   (((2 * baseHP + iv + ev / 4) * level) / 100) + level + 10.
 */
s32 CustomStateEditor_CalcMaxHP(u8 baseHP, s32 iv, s32 ev, s32 level);

/*
 * Returns the active per-stat EV / ability-point upper bound.
 *
 * Returns:
 *   32 in Champions mode; MAX_PER_STAT_EVS (252) in Vanilla mode.
 */
u32 CustomStateEditor_GetMaxPerStatEvs(void);

/*
 * Returns the active total EV / ability-point upper bound across all 6 stats.
 *
 * Returns:
 *   66 in Champions mode; MAX_TOTAL_EVS (510) in Vanilla mode.
 */
u32 CustomStateEditor_GetMaxTotalEvs(void);

/*
 * Returns the active per-stat EV cap for EV-raising items (vitamins and wings).
 *
 * Params:
 *   isVitamin - TRUE when ITEM10_IS_VITAMIN is set; FALSE for wings/feathers.
 * Returns:
 *   32 in Champions mode; EV_ITEM_RAISE_LIMIT or MAX_PER_STAT_EVS in Vanilla mode.
 */
u32 CustomStateEditor_GetItemEvCap(bool32 isVitamin);

/*
 * Scales a vanilla milestone EV cap (from sEvCapFlagMap) into the active mode's budget.
 *
 * Params:
 *   vanillaCap - Milestone cap in [0, MAX_TOTAL_EVS].
 * Returns:
 *   vanillaCap unchanged in Vanilla mode; proportional value clamped to [0, 66]
 *   in Champions mode.
 */
u32 CustomStateEditor_ScaleEvCap(u32 vanillaCap);

/*
 * Converts a single vanilla EV value (0..252) to its equivalent Lv50 Champions point (0..32).
 *
 * Params:
 *   vanillaEv - Vanilla EV value (0..255).
 * Returns:
 *   (vanillaEv + 4) / 8 clamped to [0, 32] (e.g. 0->0, 4->1, 12->2, 252->32).
 */
u8 CustomStateEditor_ConvertVanillaEvStat(u8 vanillaEv);

/*
 * Converts all 6 EV fields of a legacy vanilla-trained Pokemon into a valid
 * Champions spread (each 0..32, total <= 66) and recalculates its stats.
 *
 * Params:
 *   mon - Target Pokemon to convert in place.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if mon is
 *   NULL, empty, an Egg, or a Bad Egg.
 * Postconditions:
 *   Every stat EV is in [0, 32], total EV <= 66, and stats are recalculated.
 */
enum CustomStateEditorResult CustomStateEditor_ConvertVanillaEvsToChampions(struct Pokemon *mon);

/* -------------------------------------------------------------------------
 * Ability points / EVs
 * ------------------------------------------------------------------------- */

/*
 * Computes the sum of all 6 stored EV / ability-point fields on mon.
 *
 * Params:
 *   mon - Target Pokemon (not mutated; returns 0 if NULL/empty/egg/bad egg).
 * Returns:
 *   Sum of MON_DATA_HP_EV..MON_DATA_SPDEF_EV, or 0 for an invalid Pokemon.
 */
u16 CustomStateEditor_GetEvTotal(struct Pokemon *mon);

/*
 * Returns the remaining EV / ability-point budget under the active mode cap.
 *
 * Params:
 *   mon - Target Pokemon (returns 0 if invalid or already at/above cap).
 * Returns:
 *   maxTotal - currentTotal clamped at 0.
 */
u16 CustomStateEditor_GetRemainingEvBudget(struct Pokemon *mon);

/*
 * Returns the maximum valid value that stat can be set to without exceeding either
 * the per-stat cap or the total budget (given the other 5 stats' current values).
 *
 * Params:
 *   mon  - Target Pokemon.
 *   stat - Stat index in [STAT_HP, NUM_STATS).
 * Returns:
 *   Maximum legal value for stat, or 0 if mon/stat is invalid or budget is exhausted.
 */
u8 CustomStateEditor_GetMaxEditableEvForStat(struct Pokemon *mon, enum Stat stat);

/*
 * Sets a single stat's ability point / EV value after checking active mode limits
 * and recalculates the Pokemon's stats.
 *
 * Params:
 *   mon   - Target Pokemon.
 *   stat  - Stat index in [STAT_HP, NUM_STATS).
 *   value - Desired point/EV value.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON for NULL/empty/egg/bad egg;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_STAT for stat >= NUM_STATS;
 *   CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE if value > CustomStateEditor_GetMaxPerStatEvs();
 *   CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED if otherStatsTotal + value > CustomStateEditor_GetMaxTotalEvs().
 * Postconditions:
 *   On error, mon is not mutated. On OK, stat EV is updated and CalculateMonStats() has run.
 */
enum CustomStateEditorResult CustomStateEditor_SetStatPoint(struct Pokemon *mon, enum Stat stat, u16 value);

/*
 * Atomically validates and sets all 6 ability-point / EV fields, then recalculates stats.
 *
 * Params:
 *   mon    - Target Pokemon.
 *   values - Array of NUM_STATS values indexed by enum Stat (HP, Atk, Def, Spe, SpA, SpD).
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON / CUSTOM_STATE_EDIT_ERR_INVALID_VALUE (NULL values) /
 *   CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE / CUSTOM_STATE_EDIT_ERR_TOTAL_EXCEEDED on failure.
 * Postconditions:
 *   On any error, none of the 6 EV fields are modified.
 */
enum CustomStateEditorResult CustomStateEditor_SetAllStatPoints(struct Pokemon *mon, const u8 values[NUM_STATS]);

/*
 * Clears all 6 ability-point / EV fields to 0 and recalculates stats.
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_ClearAllStatPoints(struct Pokemon *mon);

/*
 * Writes a quick Champions ability-point preset (32/32/2 etc.) into outValues.
 *
 * Params:
 *   preset    - Preset ID in [0, CUSTOM_STAT_PRESET_COUNT).
 *   outValues - Destination array of NUM_STATS bytes (indexed by enum Stat).
 * Returns:
 *   TRUE on valid preset and non-NULL outValues; FALSE otherwise.
 */
bool32 CustomStateEditor_GetStatPointPreset(enum CustomStatPointPreset preset, u8 outValues[NUM_STATS]);

/*
 * Applies a quick Champions ability-point preset to mon and recalculates stats.
 *
 * Params:
 *   mon    - Target Pokemon.
 *   preset - Preset ID in [0, CUSTOM_STAT_PRESET_COUNT).
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; error code if mon or preset is invalid.
 */
enum CustomStateEditorResult CustomStateEditor_ApplyStatPointPreset(struct Pokemon *mon, enum CustomStatPointPreset preset);

/* -------------------------------------------------------------------------
 * Individual Values (IVs) & Level (mode-gated)
 * ------------------------------------------------------------------------- */

/*
 * Sets a single stat's IV (0..31) when IV fixed mode is OFF and recalculates stats.
 *
 * Params:
 *   mon  - Target Pokemon.
 *   stat - Stat index in [STAT_HP, NUM_STATS).
 *   iv   - Desired IV in [0, MAX_PER_STAT_IVS].
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE when CustomStateEditor_IsIvFixedMode() is TRUE;
 *   CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE when iv > MAX_PER_STAT_IVS;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON / CUSTOM_STATE_EDIT_ERR_INVALID_STAT on invalid target.
 */
enum CustomStateEditorResult CustomStateEditor_SetIv(struct Pokemon *mon, enum Stat stat, u8 iv);

/*
 * Atomically sets all 6 IVs (0..31) when IV fixed mode is OFF and recalculates stats.
 *
 * Params:
 *   mon - Target Pokemon.
 *   ivs - Array of NUM_STATS IVs indexed by enum Stat.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; error code without mutating mon on failure.
 */
enum CustomStateEditorResult CustomStateEditor_SetAllIvs(struct Pokemon *mon, const u8 ivs[NUM_STATS]);

/*
 * Forces all 6 IVs of mon to 31 (CUSTOM_STATE_EDITOR_FIXED_IV) and recalculates stats.
 * Intended for enforcing IV fixed mode or one-click 6V normalization.
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_EnforceFixedIvs(struct Pokemon *mon);

/*
 * Returns the maximum editable level allowed under current mode and level-cap settings.
 *
 * Returns:
 *   50 when CustomStateEditor_IsLevelFixedMode() is TRUE;
 *   otherwise GetCurrentLevelCap() clamped to [MIN_LEVEL, MAX_LEVEL] (100 when LEVEL_CAP_NONE).
 */
u8 CustomStateEditor_GetMaxEditableLevel(void);

/*
 * Sets mon's level and matching experience threshold when Lv50 fixed mode is OFF,
 * then recalculates stats.
 *
 * Params:
 *   mon   - Target Pokemon.
 *   level - Target level in [MIN_LEVEL, CustomStateEditor_GetMaxEditableLevel()].
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_LOCKED_BY_MODE when CustomStateEditor_IsLevelFixedMode() is TRUE;
 *   CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE when level < MIN_LEVEL or level > maxEditableLevel;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetLevel(struct Pokemon *mon, u8 level);

/*
 * Forces mon to Lv50 (CUSTOM_STATE_EDITOR_FIXED_LEVEL) with exact Lv50 EXP and
 * recalculated stats.
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_EnforceFixedLevel(struct Pokemon *mon);

/*
 * Applies all currently active fixed-mode constraints to mon (forces 6x31 IVs if
 * IV fixed mode is ON; forces Lv50 if level fixed mode is ON).
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_EnforceModeConstraints(struct Pokemon *mon);

/* -------------------------------------------------------------------------
 * Dynamax, Gigantamax, Terastal, Friendship
 * ------------------------------------------------------------------------- */

/*
 * Sets mon's Dynamax level strictly to 0 or 10 (intermediate values 1..9 are rejected).
 *
 * Params:
 *   mon   - Target Pokemon.
 *   level - Must be CUSTOM_STATE_EDITOR_DYNAMAX_OFF (0) or CUSTOM_STATE_EDITOR_DYNAMAX_MAX (10).
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_VALUE for any level other than 0 or 10;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetDynamaxLevel(struct Pokemon *mon, u8 level);

/*
 * Toggles mon's Dynamax level strictly between 0 and 10.
 * Any non-10 starting value snaps cleanly to 10; 10 snaps to 0.
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_ToggleDynamaxLevel(struct Pokemon *mon);

/*
 * Sets mon's Gigantamax factor (MON_DATA_GIGANTAMAX_FACTOR) ON or OFF.
 *
 * Params:
 *   mon     - Target Pokemon.
 *   enabled - TRUE sets factor to 1; FALSE clears factor to 0.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetGigantamaxFactor(struct Pokemon *mon, bool32 enabled);

/*
 * Toggles mon's Gigantamax factor between ON and OFF.
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_ToggleGigantamaxFactor(struct Pokemon *mon);

/*
 * Reports whether type is a selectable Tera type (excludes special-case types
 * such as TYPE_NONE, TYPE_MYSTERY, and TYPE_STELLAR).
 *
 * Params:
 *   type - Candidate enum Type value.
 * Returns:
 *   TRUE for the 18 standard types; FALSE for special-case or out-of-range types.
 */
bool32 CustomStateEditor_IsEditableTeraType(enum Type type);

/*
 * Reports whether a species allows editing its Tera type (FALSE for forced-Tera
 * species such as Ogerpon masks and Terapagos).
 *
 * Params:
 *   species - Species ID.
 * Returns:
 *   TRUE when species is valid and gSpeciesInfo[species].forceTeraType == TYPE_NONE.
 */
bool32 CustomStateEditor_CanEditTeraType(enum Species species);

/*
 * Steps to the next or previous selectable Tera type, wrapping around the 18 standard types.
 *
 * Params:
 *   currentType - Starting enum Type.
 *   delta       - Positive to step forward, negative to step backward, 0 to normalize.
 * Returns:
 *   A valid editable enum Type.
 */
enum Type CustomStateEditor_GetNextTeraType(enum Type currentType, s8 delta);

/*
 * Sets mon's Tera type after enforcing species forceTeraType locks and special-type exclusions.
 *
 * Params:
 *   mon      - Target Pokemon.
 *   teraType - Desired enum Type.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES if species has a forced Tera type;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_VALUE if teraType is special-case or out of range;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON if mon is invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetTeraType(struct Pokemon *mon, enum Type teraType);

/*
 * Sets mon's friendship in [0, 255] and recalculates stats.
 *
 * Params:
 *   mon        - Target Pokemon.
 *   friendship - Desired friendship value (u16 so values > 255 are caught explicitly).
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE when friendship > MAX_FRIENDSHIP (255);
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON if mon is invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetFriendship(struct Pokemon *mon, u16 friendship);

/*
 * Quick helper setting mon's friendship to 0 (e.g. Frustration builds).
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetFriendshipMin(struct Pokemon *mon);

/*
 * Quick helper setting mon's friendship to 255 (MAX_FRIENDSHIP, e.g. Return builds).
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; CUSTOM_STATE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetFriendshipMax(struct Pokemon *mon);

/* -------------------------------------------------------------------------
 * Core traits ported from old status editor: Hidden Nature, Ability, Ball, Gender
 * ------------------------------------------------------------------------- */

/*
 * Steps to the next or previous nature ID wrapping across [0, NUM_NATURES - 1].
 *
 * Params:
 *   currentNature - Starting nature ID.
 *   delta         - Step direction (+1 / -1 / 0).
 * Returns:
 *   Normalized nature ID in [0, NUM_NATURES - 1].
 */
u8 CustomStateEditor_GetNextNature(u8 currentNature, s8 delta);

/*
 * Sets mon's hidden nature (Mint effect, MON_DATA_HIDDEN_NATURE) and recalculates stats
 * without modifying personality or original nature.
 *
 * Params:
 *   mon    - Target Pokemon.
 *   nature - Target nature ID in [0, NUM_NATURES - 1].
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE if nature >= NUM_NATURES;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON if mon is invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetHiddenNature(struct Pokemon *mon, u8 nature);

/*
 * Reports whether ability slot index holds a non-ABILITY_NONE ability for species.
 *
 * Params:
 *   species - Species ID.
 *   slot    - Slot index in [0, NUM_ABILITY_SLOTS).
 * Returns:
 *   TRUE when species is valid, slot < NUM_ABILITY_SLOTS, and ability != ABILITY_NONE.
 */
bool32 CustomStateEditor_IsValidAbilitySlot(enum Species species, u8 slot);

/*
 * Steps to the next or previous non-ABILITY_NONE ability slot for species.
 *
 * Params:
 *   species     - Species ID.
 *   currentSlot - Starting ability slot index.
 *   delta       - Step direction (+1 / -1 / 0).
 * Returns:
 *   A valid ability slot index for species (0 fallback if species has none).
 */
u8 CustomStateEditor_GetNextValidAbilitySlot(enum Species species, u8 currentSlot, s8 delta);

/*
 * Sets mon's ability slot (MON_DATA_ABILITY_NUM), rejecting ABILITY_NONE slots.
 *
 * Params:
 *   mon  - Target Pokemon.
 *   slot - Target slot index in [0, NUM_ABILITY_SLOTS).
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_OUT_OF_RANGE if slot >= NUM_ABILITY_SLOTS;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_VALUE if species has ABILITY_NONE in that slot;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON if mon is invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetAbilitySlot(struct Pokemon *mon, u8 slot);

/*
 * Reports whether ball is an editable Poke Ball ID (BALL_POKE .. POKEBALL_COUNT - 1).
 * Excludes BALL_STRANGE (0) and out-of-range values.
 *
 * Params:
 *   ball - Candidate enum PokeBall.
 * Returns:
 *   TRUE when ball is in [BALL_POKE, POKEBALL_COUNT - 1]; FALSE otherwise.
 */
bool32 CustomStateEditor_IsEditableBall(enum PokeBall ball);

/*
 * Steps to the next or previous editable Poke Ball ID with wrap-around.
 *
 * Params:
 *   currentBall - Starting enum PokeBall.
 *   delta       - Step direction (+1 / -1 / 0).
 * Returns:
 *   Valid editable enum PokeBall in [BALL_POKE, POKEBALL_COUNT - 1].
 */
enum PokeBall CustomStateEditor_GetNextBall(enum PokeBall currentBall, s8 delta);

/*
 * Sets mon's caught ball (MON_DATA_POKEBALL) after validating the ball ID.
 *
 * Params:
 *   mon  - Target Pokemon.
 *   ball - Target enum PokeBall in [BALL_POKE, POKEBALL_COUNT - 1].
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_VALUE if ball is not editable;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON if mon is invalid.
 */
enum CustomStateEditorResult CustomStateEditor_SetBall(struct Pokemon *mon, enum PokeBall ball);

/*
 * Reports whether a species supports switching gender (FALSE for 100% male,
 * 100% female, and genderless species).
 *
 * Params:
 *   species - Species ID.
 * Returns:
 *   TRUE when species has both male and female individuals; FALSE otherwise.
 */
bool32 CustomStateEditor_CanEditGender(enum Species species);

/*
 * Searches for a personality value matching targetGender while preserving upper 24 bits
 * and preferring the original personality nature so modifier diffs stay minimal.
 *
 * Params:
 *   mon            - Target Pokemon.
 *   targetGender   - MON_MALE or MON_FEMALE.
 *   outPersonality - Destination receiving the candidate 32-bit personality.
 * Returns:
 *   TRUE when a matching personality was found and written to outPersonality; FALSE otherwise.
 */
bool32 CustomStateEditor_TryBuildGenderPersonality(struct Pokemon *mon, u8 targetGender, u32 *outPersonality);

/*
 * Rewrites mon's gender to MON_MALE or MON_FEMALE via UpdateMonPersonality(),
 * keeping encrypted substructs, checksum, shininess, hidden nature, and effective
 * Tera type intact. Locked for fixed-gender and genderless species.
 *
 * Params:
 *   mon          - Target Pokemon.
 *   targetGender - MON_MALE or MON_FEMALE.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success (including no-op when already targetGender);
 *   CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES for fixed-gender or genderless species;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_VALUE if targetGender is not MON_MALE/MON_FEMALE;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON if mon is NULL, empty, an Egg, or a Bad Egg.
 */
enum CustomStateEditorResult CustomStateEditor_SetGender(struct Pokemon *mon, u8 targetGender);

/*
 * Toggles mon's gender between MON_MALE and MON_FEMALE when the species supports it.
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success; error code if invalid or species-locked.
 */
enum CustomStateEditorResult CustomStateEditor_ToggleGender(struct Pokemon *mon);

/*
 * Reports whether `species` is one of the 8 Ash Cap Pikachu forms
 * (SPECIES_PIKACHU_ORIGINAL..SPECIES_PIKACHU_WORLD) eligible for free
 * cosmetic cap switching inside the Status Editor.
 *
 * Params:
 *   species - Species ID to test.
 * Returns:
 *   TRUE for SPECIES_PIKACHU_ORIGINAL..SPECIES_PIKACHU_WORLD; FALSE otherwise.
 */
bool32 CustomStateEditor_CanEditCapForm(enum Species species);

/*
 * Cycles among the 8 Ash Cap Pikachu forms by `delta` steps (wrapping around).
 *
 * Params:
 *   currentSpecies - Current Cap Pikachu species ID.
 *   delta          - Positive steps forward, negative steps backward, 0 returns normalized current.
 * Returns:
 *   Target Cap Pikachu species ID in [SPECIES_PIKACHU_ORIGINAL..SPECIES_PIKACHU_WORLD].
 */
enum Species CustomStateEditor_GetNextCapForm(enum Species currentSpecies, s8 delta);

/*
 * Switches an Ash Cap Pikachu's species ID to another Cap Pikachu form while
 * preserving stats, moves, item, EVs/IVs, Tera type, and friendship.
 *
 * Params:
 *   mon           - Target Pokemon (must currently be a Cap Pikachu form).
 *   targetSpecies - Destination Cap Pikachu form ID.
 * Returns:
 *   CUSTOM_STATE_EDIT_OK on success;
 *   CUSTOM_STATE_EDIT_ERR_LOCKED_BY_SPECIES if mon is not a Cap Pikachu form;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_VALUE if targetSpecies is not a Cap Pikachu form;
 *   CUSTOM_STATE_EDIT_ERR_INVALID_MON if mon is NULL, empty, an Egg, or a Bad Egg.
 */
enum CustomStateEditorResult CustomStateEditor_SetCapForm(struct Pokemon *mon, enum Species targetSpecies);

#endif // GUARD_CUSTOM_STATE_EDITOR_H
