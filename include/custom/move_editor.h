#ifndef GUARD_CUSTOM_MOVE_EDITOR_H
#define GUARD_CUSTOM_MOVE_EDITOR_H

#include "gba/types.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"

struct Pokemon;
struct BoxPokemon;

/*
 * All-generation headless move-editor core API (PR #20) backing the 720x480 HD
 * Move Editor (HPT4) and automated unit tests.
 *
 * Design contract:
 * - Candidate learnability merges:
 *     1. Packed all-generation historical pool generated at build time from
 *        tools/learnset_helpers/porymoves_files/*.json (Gen 1..9 + ZA: level-up,
 *        pre-evolution, egg, virtual TM/HM/TR, and tutor moves) with automatic
 *        base-form fallback via formSpeciesIdTable[0] and pre-evolution walking.
 *     2. Live ROM runtime learnsets (GetSpeciesLevelUpLearnset across Lv1..100,
 *        pre-evolution level-up chain, GetSpeciesEggMoves, GetSpeciesTeachableLearnset).
 *     3. Form-specific and fusion signature moves (Rotom appliances, Necrozma/Kyurem/
 *        Calyrex fusions, Keldeo, Meloetta, Rayquaza, Cosplay Pikachu, Crowned forms).
 *     4. All sketchable moves (1..MOVES_COUNT-1 where !IsMoveSketchBanned and PP > 0)
 *        for SPECIES_SMEARGLE, matching engine HandleSetEffectSketch rules.
 * - SaveBlock1/2/3 and PokemonStorage layouts remain completely unchanged (no physical
 *   TM expansion and no extra save bytes).
 * - Move slots are kept strictly left-compacted (no MOVE_NONE gaps before real moves)
 *   and at least one move is always preserved.
 */

#define CUSTOM_MOVE_EDITOR_MAX_PP_BONUS     3u
#define CUSTOM_MOVE_EDITOR_MAX_CANDIDATES   1024u
#define CUSTOM_MOVE_SLOT_NONE               0xFFu

/* Bitmask describing how a species can learn a candidate move. */
#define CUSTOM_MOVE_SRC_LEVEL               (1u << 0)
#define CUSTOM_MOVE_SRC_PRE_EVO             (1u << 1)
#define CUSTOM_MOVE_SRC_EGG                 (1u << 2)
#define CUSTOM_MOVE_SRC_TM                  (1u << 3)
#define CUSTOM_MOVE_SRC_TUTOR               (1u << 4)
#define CUSTOM_MOVE_SRC_SKETCH              (1u << 5)
#define CUSTOM_MOVE_SRC_SPECIAL             (1u << 6)
#define CUSTOM_MOVE_SRC_BONUS               (1u << 7)
#define CUSTOM_MOVE_SRC_ALL                 0xFFu

/*
 * High-level candidate filter categories shared by core queries and HPT4 UI tabs.
 */
enum CustomMoveFilter
{
    CUSTOM_MOVE_FILTER_ALL = 0,       /* All learnable sources combined */
    CUSTOM_MOVE_FILTER_LEVEL = 1,     /* Level-up, pre-evolution, and form-specific moves */
    CUSTOM_MOVE_FILTER_TM_TUTOR = 2,  /* Historical/current TM, tutor, and Sketchable moves */
    CUSTOM_MOVE_FILTER_EGG = 3,       /* Egg moves */
    CUSTOM_MOVE_FILTER_COUNT = 4,
};

/*
 * Structured result codes returned by move-editor mutation helpers so UI layers
 * can display accurate feedback without duplicating validation rules.
 */
enum CustomMoveEditorResult
{
    CUSTOM_MOVE_EDIT_OK = 0,
    CUSTOM_MOVE_EDIT_ERR_INVALID_MON,
    CUSTOM_MOVE_EDIT_ERR_INVALID_SLOT,
    CUSTOM_MOVE_EDIT_ERR_INVALID_MOVE,
    CUSTOM_MOVE_EDIT_ERR_NOT_LEARNABLE,
    CUSTOM_MOVE_EDIT_ERR_DUPLICATE_MOVE,
    CUSTOM_MOVE_EDIT_ERR_LAST_MOVE,
    CUSTOM_MOVE_EDIT_ERR_EMPTY_SLOT,
    CUSTOM_MOVE_EDIT_ERR_OUT_OF_RANGE,
    CUSTOM_MOVE_EDIT_ERR_INSUFFICIENT_BP,
};

/*
 * Single learnable move candidate returned by CustomMoveEditor_CollectCandidates().
 */
struct CustomMoveCandidate
{
    u16 move;       /* enum Move ID in [1, MOVES_COUNT - 1] */
    u8 sourceMask;  /* Bitmask of CUSTOM_MOVE_SRC_* flags */
    u8 knownSlot;   /* 0..3 if already known on target mon, else CUSTOM_MOVE_SLOT_NONE (0xFF) */
};

STATIC_ASSERT(sizeof(struct CustomMoveCandidate) == 4, CustomMoveCandidateAbiSize);

/* -------------------------------------------------------------------------
 * Eligibility & Candidate Enumeration
 * ------------------------------------------------------------------------- */

/*
 * Maps a high-level filter tab enum to its underlying CUSTOM_MOVE_SRC_* bitmask.
 *
 * Params:
 *   filter - Filter category (out-of-range values fall back to CUSTOM_MOVE_SRC_ALL).
 * Returns:
 *   Non-zero CUSTOM_MOVE_SRC_* bitmask.
 */
u8 CustomMoveEditor_GetFilterMask(enum CustomMoveFilter filter);

/*
 * Reports whether a move is legal for Smeargle to obtain via Sketch under the
 * engine's active B_SKETCH_BANS policy (excludes MOVE_NONE, Z/Max moves, PP == 0,
 * and IsMoveSketchBanned moves such as Struggle, Sketch, Chatter, Revival Blessing, etc.).
 *
 * Params:
 *   move - Candidate enum Move ID.
 * Returns:
 *   TRUE when move is sketchable; FALSE otherwise.
 */
bool32 CustomMoveEditor_IsMoveSketchable(enum Move move);

/*
 * Returns the combined CUSTOM_MOVE_SRC_* bitmask explaining how `species` can
 * learn `move` across all generations, runtime tables, form specials, and
 * Smeargle Sketch eligibility.
 *
 * Params:
 *   species - Species ID (SPECIES_NONE / invalid returns 0).
 *   move    - Move ID (MOVE_NONE / >= MOVES_COUNT returns 0).
 * Returns:
 *   Non-zero bitmask of CUSTOM_MOVE_SRC_* if learnable; 0 if not learnable.
 */
u8 CustomMoveEditor_GetSpeciesMoveSourceMask(enum Species species, enum Move move);

/*
 * Reports whether `species` is allowed to learn `move` under the all-generation
 * move-editor ruleset (including Smeargle sketchable moves and form specials).
 *
 * Params:
 *   species - Species ID.
 *   move    - Move ID.
 * Returns:
 *   TRUE when CustomMoveEditor_GetSpeciesMoveSourceMask(species, move) != 0.
 */
bool32 CustomMoveEditor_CanSpeciesLearnMove(enum Species species, enum Move move);

/*
 * Reports whether `species` can learn `move` using only vanilla learnset layers
 * (all-gen historical pool, runtime level-up/teachable/egg, pre-evolutions,
 * form specials, and Smeargle Sketch), strictly excluding CUSTOM_MOVE_SRC_BONUS
 * even when BONUS MOVES is ON.
 *
 * Params:
 *   species - Species ID (SPECIES_NONE / >= NUM_SPECIES returns FALSE).
 *   move    - Move ID (MOVE_NONE / >= MOVES_COUNT returns FALSE).
 * Returns:
 *   TRUE when learnable without Balance Mode bonus moves; FALSE otherwise.
 */
bool32 CustomMoveEditor_CanSpeciesLearnMoveVanilla(enum Species species, enum Move move);

/*
 * Collects all learnable move candidates for a BoxPokemon matching `sourceFilterMask`
 * in deterministic move-ID order, tagging moves currently known on `boxMon`.
 *
 * Params:
 *   boxMon           - Target BoxPokemon (NULL/empty/egg/bad egg returns 0).
 *   sourceFilterMask - Bitmask of CUSTOM_MOVE_SRC_* (0 treated as CUSTOM_MOVE_SRC_ALL).
 *   outCandidates    - Optional destination array (NULL allowed for count-only query).
 *   maxCandidates    - Capacity of outCandidates in entries.
 * Returns:
 *   Total number of matching learnable candidates (may exceed maxCandidates; only up
 *   to maxCandidates entries are written to outCandidates).
 */
u16 CustomMoveEditor_CollectBoxCandidates(struct BoxPokemon *boxMon,
                                          u8 sourceFilterMask,
                                          struct CustomMoveCandidate *outCandidates,
                                          u16 maxCandidates);

/*
 * Collects all learnable move candidates for a Party struct Pokemon matching
 * `sourceFilterMask` in deterministic move-ID order.
 *
 * Params:
 *   mon              - Target Pokemon (NULL/empty/egg/bad egg returns 0).
 *   sourceFilterMask - Bitmask of CUSTOM_MOVE_SRC_* (0 treated as CUSTOM_MOVE_SRC_ALL).
 *   outCandidates    - Optional destination array (NULL allowed for count-only query).
 *   maxCandidates    - Capacity of outCandidates in entries.
 * Returns:
 *   Total number of matching learnable candidates.
 */
u16 CustomMoveEditor_CollectCandidates(struct Pokemon *mon,
                                       u8 sourceFilterMask,
                                       struct CustomMoveCandidate *outCandidates,
                                       u16 maxCandidates);

/*
 * Collects all learnable move candidates for a static species ID matching
 * `sourceFilterMask` in deterministic ascending move-ID order (knownSlot is
 * always CUSTOM_MOVE_SLOT_NONE). Used by HPTK Poketopia Pokedex UI.
 *
 * Params:
 *   species          - Species ID (SPECIES_NONE / >= NUM_SPECIES returns 0).
 *   sourceFilterMask - Bitmask of CUSTOM_MOVE_SRC_* (0 treated as CUSTOM_MOVE_SRC_ALL).
 *   outCandidates    - Optional destination array (NULL allowed for count-only query).
 *   maxCandidates    - Capacity of outCandidates in entries.
 * Returns:
 *   Total number of matching learnable candidates.
 */
u16 CustomMoveEditor_CollectSpeciesCandidates(enum Species species,
                                              u8 sourceFilterMask,
                                              struct CustomMoveCandidate *outCandidates,
                                              u16 maxCandidates);

/*
 * Windowed zero-EWRAM variant of CustomMoveEditor_CollectSpeciesCandidates():
 * returns the total matching candidate count and copies only the visible slice
 * [windowStart .. windowStart + windowCap) into `outWindow`. When `bonusFirst`
 * is TRUE, moves carrying CUSTOM_MOVE_SRC_BONUS are ordered before regular moves.
 *
 * Params:
 *   species          - Species ID (invalid returns 0).
 *   sourceFilterMask - Bitmask of CUSTOM_MOVE_SRC_* (0 treated as CUSTOM_MOVE_SRC_ALL).
 *   bonusFirst       - TRUE to list BONUS moves first (used by HPTK ALL filter).
 *   windowStart      - Starting index into the ordered result list.
 *   outWindow        - Optional destination slice buffer (may be NULL).
 *   windowCap        - Capacity of outWindow in entries.
 *   outWindowCount   - Optional pointer receiving number of entries written to outWindow.
 * Returns:
 *   Total number of matching learnable candidates.
 */
u16 CustomMoveEditor_CollectSpeciesCandidatesWindow(enum Species species,
                                                    u8 sourceFilterMask,
                                                    bool32 bonusFirst,
                                                    u16 windowStart,
                                                    struct CustomMoveCandidate *outWindow,
                                                    u16 windowCap,
                                                    u16 *outWindowCount);

/* -------------------------------------------------------------------------
 * Slot Inspection Helpers (Party & BoxPokemon)
 * ------------------------------------------------------------------------- */

/*
 * Counts how many non-MOVE_NONE moves a BoxPokemon currently knows [0..MAX_MON_MOVES].
 *
 * Params:
 *   boxMon - Target BoxPokemon (invalid returns 0).
 * Returns:
 *   Number of occupied move slots in [0, MAX_MON_MOVES].
 */
u8 CustomMoveEditor_CountBoxMoves(struct BoxPokemon *boxMon);

/*
 * Counts how many non-MOVE_NONE moves a Party Pokemon currently knows [0..MAX_MON_MOVES].
 *
 * Params:
 *   mon - Target Pokemon (invalid returns 0).
 * Returns:
 *   Number of occupied move slots in [0, MAX_MON_MOVES].
 */
u8 CustomMoveEditor_CountMoves(struct Pokemon *mon);

/*
 * Reads the 2-bit PP Up bonus [0..3] for a move slot on a BoxPokemon.
 *
 * Params:
 *   boxMon - Target BoxPokemon.
 *   slot   - Move slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   PP bonus in [0, 3], or 0 if boxMon or slot is invalid.
 */
u8 CustomMoveEditor_GetBoxSlotPpBonus(struct BoxPokemon *boxMon, u8 slot);

/*
 * Reads the 2-bit PP Up bonus [0..3] for a move slot on a Party Pokemon.
 *
 * Params:
 *   mon  - Target Pokemon.
 *   slot - Move slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   PP bonus in [0, 3], or 0 if mon or slot is invalid.
 */
u8 CustomMoveEditor_GetSlotPpBonus(struct Pokemon *mon, u8 slot);

/*
 * Computes the effective maximum PP (including active PP Up bonus) for a BoxPokemon slot.
 *
 * Params:
 *   boxMon - Target BoxPokemon.
 *   slot   - Move slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   Maximum PP for that slot's move, or 0 if invalid or empty.
 */
u8 CustomMoveEditor_GetBoxSlotMaxPp(struct BoxPokemon *boxMon, u8 slot);

/*
 * Computes the effective maximum PP (including active PP Up bonus) for a Party Pokemon slot.
 *
 * Params:
 *   mon  - Target Pokemon.
 *   slot - Move slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   Maximum PP for that slot's move, or 0 if invalid or empty.
 */
u8 CustomMoveEditor_GetSlotMaxPp(struct Pokemon *mon, u8 slot);

/* -------------------------------------------------------------------------
 * Safe Mutations: Move Assignment, Forget, Swap, and PP Max
 * ------------------------------------------------------------------------- */

/*
 * Sets or clears a move slot on a BoxPokemon with learnability, duplicate-move,
 * last-move, and left-compaction guards.
 *
 * Behavior:
 * - move == MOVE_NONE forgets the move at `slot` (rejected if only 1 move remains)
 *   and shifts trailing moves/PP/PP-bonuses left so no MOVE_NONE gap is left behind.
 * - Valid learnable `move` already in `slot` refreshes PP to full without resetting bonus.
 * - Valid learnable `move` replacing a different move resets that slot's PP bonus to 0
 *   and fills current PP to base max PP. If `slot` targets beyond the first empty slot,
 *   the move is placed into the first empty slot to keep moves left-compacted.
 *
 * Params:
 *   boxMon - Target BoxPokemon.
 *   slot   - Move slot index in [0, MAX_MON_MOVES).
 *   move   - Desired enum Move ID, or MOVE_NONE to forget.
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; structured error without mutating boxMon on failure.
 */
enum CustomMoveEditorResult CustomMoveEditor_SetBoxMoveSlot(struct BoxPokemon *boxMon,
                                                            u8 slot,
                                                            enum Move move);

/*
 * Sets or clears a move slot on a Party Pokemon (delegates to SetBoxMoveSlot and
 * keeps stats/data consistent).
 *
 * Params:
 *   mon  - Target Pokemon.
 *   slot - Move slot index in [0, MAX_MON_MOVES).
 *   move - Desired enum Move ID, or MOVE_NONE to forget.
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; structured error without mutating mon on failure.
 */
enum CustomMoveEditorResult CustomMoveEditor_SetMoveSlot(struct Pokemon *mon,
                                                         u8 slot,
                                                         enum Move move);

/*
 * Swaps two occupied move slots on a BoxPokemon, preserving each move's current PP
 * and 2-bit PP Up bonus. Rejects swaps involving empty slots so no gap is created.
 *
 * Params:
 *   boxMon - Target BoxPokemon.
 *   slotA  - First slot index in [0, MAX_MON_MOVES).
 *   slotB  - Second slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; structured error without mutating boxMon on failure.
 */
enum CustomMoveEditorResult CustomMoveEditor_SwapBoxMoveSlots(struct BoxPokemon *boxMon,
                                                              u8 slotA,
                                                              u8 slotB);

/*
 * Swaps two occupied move slots on a Party Pokemon, preserving PP and PP Up bonuses.
 *
 * Params:
 *   mon   - Target Pokemon.
 *   slotA - First slot index in [0, MAX_MON_MOVES).
 *   slotB - Second slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; structured error without mutating mon on failure.
 */
enum CustomMoveEditorResult CustomMoveEditor_SwapMoveSlots(struct Pokemon *mon,
                                                           u8 slotA,
                                                           u8 slotB);

/*
 * Sets a BoxPokemon move slot's PP Up bonus explicitly in [0..3] and synchronizes
 * that slot's current PP to the new maximum PP.
 *
 * Params:
 *   boxMon - Target BoxPokemon.
 *   slot   - Occupied move slot index in [0, MAX_MON_MOVES).
 *   bonus  - Desired PP Up count in [0, CUSTOM_MOVE_EDITOR_MAX_PP_BONUS].
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; error code without mutating boxMon on failure.
 */
enum CustomMoveEditorResult CustomMoveEditor_SetBoxSlotPpBonus(struct BoxPokemon *boxMon,
                                                               u8 slot,
                                                               u8 bonus);

/*
 * Sets a Party Pokemon move slot's PP Up bonus explicitly in [0..3] and fills PP to max.
 *
 * Params:
 *   mon   - Target Pokemon.
 *   slot  - Occupied move slot index in [0, MAX_MON_MOVES).
 *   bonus - Desired PP Up count in [0, CUSTOM_MOVE_EDITOR_MAX_PP_BONUS].
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; error code without mutating mon on failure.
 */
enum CustomMoveEditorResult CustomMoveEditor_SetSlotPpBonus(struct Pokemon *mon,
                                                            u8 slot,
                                                            u8 bonus);

/*
 * Toggles a BoxPokemon move slot's PP bonus between 0 (base PP) and 3 (PP Max)
 * and synchronizes current PP to the new maximum.
 *
 * Params:
 *   boxMon - Target BoxPokemon.
 *   slot   - Occupied move slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; error code without mutating boxMon on failure.
 */
enum CustomMoveEditorResult CustomMoveEditor_ToggleBoxSlotPpMax(struct BoxPokemon *boxMon,
                                                                u8 slot);

/*
 * Toggles a Party Pokemon move slot's PP bonus between 0 (base PP) and 3 (PP Max)
 * and synchronizes current PP to the new maximum.
 *
 * Params:
 *   mon  - Target Pokemon.
 *   slot - Occupied move slot index in [0, MAX_MON_MOVES).
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; error code without mutating mon on failure.
 */
enum CustomMoveEditorResult CustomMoveEditor_ToggleSlotPpMax(struct Pokemon *mon,
                                                             u8 slot);

/*
 * Maximizes PP bonuses (3) and restores current PP to max on every occupied move
 * slot of a BoxPokemon (empty slots keep bonus 0 and PP 0).
 *
 * Params:
 *   boxMon - Target BoxPokemon.
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; CUSTOM_MOVE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomMoveEditorResult CustomMoveEditor_MaxAllBoxPp(struct BoxPokemon *boxMon);

/*
 * Maximizes PP bonuses (3) and restores current PP to max on every occupied move
 * slot of a Party Pokemon.
 *
 * Params:
 *   mon - Target Pokemon.
 * Returns:
 *   CUSTOM_MOVE_EDIT_OK on success; CUSTOM_MOVE_EDIT_ERR_INVALID_MON if invalid.
 */
enum CustomMoveEditorResult CustomMoveEditor_MaxAllPp(struct Pokemon *mon);

#endif // GUARD_CUSTOM_MOVE_EDITOR_H
