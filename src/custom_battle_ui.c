#include "global.h"
#include "battle.h"
#include "battle_controllers.h"
#include "battle_dynamax.h"
#include "battle_gimmick.h"
#include "battle_interface.h"
#include "battle_main.h"
#include "battle_terastal.h"
#include "battle_util.h"
#include "battle_z_move.h"
#include "main.h"
#include "move.h"
#include "palette.h"
#include "pokemon.h"
#include "sound.h"
#include "sprite.h"
#include "test_runner.h"
#include "constants/battle.h"
#include "constants/battle_move_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/battle_hud.h"
#include "custom/battle_timer.h"
#include "custom/battle_ui.h"
#include "custom/colosseum.h"
#include "custom/gimmick_select.h"
#include "custom/save_data.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#if CUSTOM_PASSIVE_ABILITY
#include "custom/passive.h"
#endif
#if CUSTOM_POKEDEX_HD_UI
#include "custom/pokedex_ui.h"
#endif

/* =========================================================================
 * Persistent SaveBlock3 customFlags[] bit accessors (bits 12..14, v5 unchanged)
 * ========================================================================= */

bool32 CustomBattleUi_IsBattleBagEnabled(void)
{
    // Treat uninitialized CustomSaveData as default Battle Mode (Bag OFF).
    if (!CustomSave_IsValid())
        return FALSE;

    // Bit 12 == 1 enables Normal Mode (Bag ON); 0 is default Battle Mode (Bag OFF).
    return CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_BAG_ENABLED);
}

void CustomBattleUi_SetBattleBagEnabled(bool32 enabled)
{
    // Ensure CustomSaveData header exists before mutating persistent flags.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    if (enabled)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BATTLE_BAG_ENABLED);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_BAG_ENABLED);
}

enum CustomSurrenderMode CustomBattleUi_GetSurrenderMode(void)
{
    u32 raw;

    // Uninitialized save defaults to 0 (DIALOG).
    if (!CustomSave_IsValid())
        return CUSTOM_SURRENDER_MODE_DIALOG;

    // Decode 2-bit integer mode from bits 13..14 and clamp reserved value 3 to DIALOG.
    raw = (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SURRENDER_MODE_LO) ? 1u : 0u)
        | (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SURRENDER_MODE_HI) ? 2u : 0u);
    if (raw >= CUSTOM_SURRENDER_MODE_COUNT)
        return CUSTOM_SURRENDER_MODE_DIALOG;

    return (enum CustomSurrenderMode)raw;
}

void CustomBattleUi_SetSurrenderMode(enum CustomSurrenderMode mode)
{
    u32 raw = (u32)mode;

    // Ensure CustomSaveData header exists before mutating persistent flags.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Clamp out-of-range enum values back to default DIALOG (0).
    if (raw >= CUSTOM_SURRENDER_MODE_COUNT)
        raw = CUSTOM_SURRENDER_MODE_DIALOG;

    if (raw & 1u)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_SURRENDER_MODE_LO);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_SURRENDER_MODE_LO);

    if (raw & 2u)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_SURRENDER_MODE_HI);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_SURRENDER_MODE_HI);
}

enum BattlerId CustomBattleUi_GetDefaultDoublesTarget(enum BattlerId battler, enum MoveTarget moveTarget)
{
    enum BattlerId screenLeftFoe;
    enum BattlerId screenRightFoe;

    // Self / user-or-ally moves keep the acting player battler as initial target.
    if (moveTarget == TARGET_USER || moveTarget == TARGET_USER_OR_ALLY)
        return battler;

    // In Doubles, B_POSITION_OPPONENT_RIGHT sits on the player's screen-left (slot 1),
    // while B_POSITION_OPPONENT_LEFT sits on screen-right (slot 2).
    screenLeftFoe = GetBattlerAtPosition(B_POSITION_OPPONENT_RIGHT);
    screenRightFoe = GetBattlerAtPosition(B_POSITION_OPPONENT_LEFT);
    if (screenLeftFoe < gBattlersCount && IsBattlerAlive(screenLeftFoe))
        return screenLeftFoe;
    if (screenRightFoe < gBattlersCount && IsBattlerAlive(screenRightFoe))
        return screenRightFoe;

    // Fall back to screen-left foe when both slots are absent so cursor stays valid.
    return (screenLeftFoe < MAX_BATTLERS_COUNT) ? screenLeftFoe : screenRightFoe;
}

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI

/* =========================================================================
 * Transient HPT8 Battle UI & Surrender state machine (EWRAM)
 * ========================================================================= */

#define CUSTOM_POPUP_SLIDE_IN_FRAMES  12u
#define CUSTOM_POPUP_IDLE_FRAMES      84u
#define CUSTOM_POPUP_SLIDE_OUT_FRAMES 10u

struct CustomBattlePopupRuntime
{
    u16 entryId;
    u8 kind;
    u8 state;
    u8 progress;
    u8 flags;
    u8 timer;
    u8 battlerId;
    bool8 autoDestroy;
};

struct CustomBattleUiState
{
    bool8 surrenderDialogOpen;
    u8 surrenderCursor;            /* enum CustomSurrenderCursor (0=NONE, 1=YES, 2=NO) */
    u8 holdFrames;                 /* 0..CUSTOM_SURRENDER_HOLD_FRAMES */
    bool8 holdRequireRelease;      /* Blocks re-trigger until surrender key released */
    u16 prevVkeys;                 /* Latched host virtual keys for surrender edge detection */
    u16 prevShortcutVkeys;         /* Latched host virtual keys for [X]/[Y] shortcut edges */
    u8 preConfirmedSurrenderMask;  /* Bit per battler that already confirmed surrender in HD UI */
    u8 pendingSurrenderMask;       /* Bit per battler unwinding Move/Target -> Action -> Run */
    u8 logicalHealthboxMask;       /* Bit 0..3 = slot logical healthbox visible while GBA hidden */
    bool8 screenClosed;            /* TRUE after CloseMainBattleScreen() until reshow */
    u8 framePhase;                 /* Active enum CustomMgbaBattleUiPhase observed in CB1 */
    u8 frameBattler;               /* Active player battler observed in CB1 */
    bool8 hasPublished;
    struct CustomBattlePopupRuntime popups[4]; /* [0..1] Player, [2..3] Opponent HD popups */
    struct CustomMgbaBattleUiPacket lastPublished;
};

static EWRAM_DATA struct CustomBattleUiState sBattleUi = {0};

static bool32 IsUnsupportedBattleType(void)
{
    // Leave Safari, Catch Tutorial, Pokedude, Recorded, Palace, and First Battle on vanilla UI.
    return HasAnyBattleFlags(
        BATTLE_TYPE_SAFARI
        | BATTLE_TYPE_CATCH_TUTORIAL
        | BATTLE_TYPE_POKEDUDE
        | BATTLE_TYPE_RECORDED
        | BATTLE_TYPE_PALACE
        | BATTLE_TYPE_FIRST_BATTLE);
}

static enum BattlerPosition SlotToPosition(u8 slot)
{
    // Canonical 4-slot order matching HPT5: [0] P-Left, [1] P-Right, [2] O-Left, [3] O-Right.
    switch (slot)
    {
    case 0:
        return B_POSITION_PLAYER_LEFT;
    case 1:
        return B_POSITION_PLAYER_RIGHT;
    case 2:
        return B_POSITION_OPPONENT_LEFT;
    case 3:
    default:
        return B_POSITION_OPPONENT_RIGHT;
    }
}

static u8 PositionToSlot(enum BattlerPosition pos)
{
    switch (pos)
    {
    case B_POSITION_PLAYER_LEFT:
        return 0;
    case B_POSITION_PLAYER_RIGHT:
        return 1;
    case B_POSITION_OPPONENT_LEFT:
        return 2;
    case B_POSITION_OPPONENT_RIGHT:
        return 3;
    default:
        return 0xFFu;
    }
}

static bool32 TryResolveSlotBattler(u8 slot, bool32 isDoubles, enum BattlerId *outBattler)
{
    enum BattlerId battler;

    // Right-flank slots do not exist in Singles.
    if (!isDoubles && (slot == 1u || slot == 3u))
        return FALSE;

    battler = GetBattlerAtPosition(SlotToPosition(slot));
    if (battler >= gBattlersCount || battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    if (gAbsentBattlerFlags & (1u << battler))
        return FALSE;
    if (gBattleMons[battler].species == SPECIES_NONE || gBattleMons[battler].species >= NUM_SPECIES)
        return FALSE;

    if (outBattler != NULL)
        *outBattler = battler;
    return TRUE;
}

static u8 EncodeStatus1(u32 status1)
{
    if (status1 & STATUS1_SLEEP)
        return CUSTOM_MGBA_BATTLE_STATUS_SLP;
    if (status1 & STATUS1_TOXIC_POISON)
        return CUSTOM_MGBA_BATTLE_STATUS_TOX;
    if (status1 & STATUS1_POISON)
        return CUSTOM_MGBA_BATTLE_STATUS_PSN;
    if (status1 & STATUS1_BURN)
        return CUSTOM_MGBA_BATTLE_STATUS_BRN;
    if (status1 & STATUS1_PARALYSIS)
        return CUSTOM_MGBA_BATTLE_STATUS_PAR;
    if (status1 & STATUS1_FREEZE)
        return CUSTOM_MGBA_BATTLE_STATUS_FRZ;
    if (status1 & STATUS1_FROSTBITE)
        return CUSTOM_MGBA_BATTLE_STATUS_FRB;
    return CUSTOM_MGBA_BATTLE_STATUS_NONE;
}

static u8 ComputeHpPercent(u16 hp, u16 maxHp)
{
    u32 pct;

    if (hp == 0 || maxHp == 0)
        return 0;
    if (hp >= maxHp)
        return 100u;

    pct = ((u32)hp * 100u) / (u32)maxHp;
    if (pct == 0)
        pct = 1u;
    if (pct > 99u)
        pct = 99u;
    return (u8)pct;
}

static u8 ComputeHpFrac(u16 hp, u16 maxHp)
{
    u32 frac;

    if (hp == 0 || maxHp == 0)
        return 0;
    if (hp >= maxHp)
        return 255u;

    frac = ((u32)hp * 255u) / (u32)maxHp;
    if (frac == 0)
        frac = 1u;
    if (frac > 254u)
        frac = 254u;
    return (u8)frac;
}

static u8 ClampU8(u32 value)
{
    return (value > 255u) ? 255u : (u8)value;
}

static s8 RelativeStatStage(s8 rawStage)
{
    s32 rel = (s32)rawStage - (s32)DEFAULT_STAT_STAGE;

    if (rel < -6)
        rel = -6;
    else if (rel > 6)
        rel = 6;
    return (s8)rel;
}

/*
 * Applies fair-play duration masking matching vanilla Battle Info and HPT5 so
 * opponent extender items (Weather Rocks, Terrain Extender, Light Clay) never
 * leak before the effect persists past baseTotal turns.
 */
static u8 MaskExtendedRemaining(enum BattleSide setterSide, u32 remaining, u32 extendedTotal, u8 baseTotal)
{
    u32 normalizedTotal;
    u32 diff;

    if (remaining == 0)
        return 0;

    normalizedTotal = (extendedTotal >= baseTotal) ? extendedTotal : baseTotal;
    if (setterSide == B_SIDE_PLAYER || normalizedTotal == baseTotal)
        return ClampU8(remaining);

    diff = normalizedTotal - baseTotal;
    if (remaining <= diff)
        return ClampU8(remaining);

    return ClampU8(remaining - diff);
}

static void PopulateFieldAndSideSummary(struct CustomMgbaBattleUiPacket *pkt)
{
    enum BattleWeather weather = GetBattleWeather(gBattleWeather);
    enum BattleSide side;

    // Populate global weather turns with opponent Weather Rock anti-leak masking.
    pkt->weather = (u8)weather;
    if (weather != BATTLE_WEATHER_NONE)
    {
        if (gBattleStruct != NULL && gBattleStruct->weatherDuration > 0)
        {
            pkt->weatherTurns = MaskExtendedRemaining(
                (enum BattleSide)gBattleStruct->weatherSide,
                gBattleStruct->weatherDuration,
                gBattleStruct->weatherDurationTotal,
                5u);
        }
        else
        {
            pkt->weatherTurns = 0xFFu;
        }
    }

    // Populate global terrain turns with opponent Terrain Extender anti-leak masking.
    if (gFieldTimers.terrain != B_TERRAIN_NONE && gFieldTimers.terrain < B_TERRAIN_COUNT)
    {
        pkt->terrain = (u8)gFieldTimers.terrain;
        if (gFieldTimers.terrainTimer > 0)
        {
            pkt->terrainTurns = MaskExtendedRemaining(
                (enum BattleSide)gFieldTimers.terrainSide,
                gFieldTimers.terrainTimer,
                gFieldTimers.terrainTimerTotal,
                5u);
        }
        else
        {
            pkt->terrainTurns = 0xFFu;
        }
    }

    // Populate Trick Room and Gravity countdowns (0xFF = permanent).
    if (gFieldStatuses & STATUS_FIELD_TRICK_ROOM)
        pkt->trickRoomTurns = (gFieldTimers.trickRoomTimer > 0) ? ClampU8(gFieldTimers.trickRoomTimer) : 0xFFu;
    if (gFieldStatuses & STATUS_FIELD_GRAVITY)
        pkt->gravityTurns = (gFieldTimers.gravityTimer > 0) ? ClampU8(gFieldTimers.gravityTimer) : 0xFFu;

    // Populate per-side screens (opponent Light Clay masked), Tailwind, and entry hazards.
    for (side = B_SIDE_PLAYER; side <= B_SIDE_OPPONENT; side++)
    {
        u32 statusMask = gSideStatuses[side];
        const struct SideTimer *timers = &gSideTimers[side];
        u8 hazardFlags = 0;
        u8 extraFlags = 0;

        if (statusMask & SIDE_STATUS_REFLECT)
            pkt->sideReflectTurns[side] = MaskExtendedRemaining(side, timers->reflectTimer, timers->reflectTimerTotal, 5u);
        if (statusMask & SIDE_STATUS_LIGHTSCREEN)
            pkt->sideLightScreenTurns[side] = MaskExtendedRemaining(side, timers->lightscreenTimer, timers->lightscreenTimerTotal, 5u);
        if (statusMask & SIDE_STATUS_AURORA_VEIL)
            pkt->sideAuroraVeilTurns[side] = MaskExtendedRemaining(side, timers->auroraVeilTimer, timers->auroraVeilTimerTotal, 5u);
        if (statusMask & SIDE_STATUS_TAILWIND)
            pkt->sideTailwindTurns[side] = ClampU8(timers->tailwindTimer);
        if (statusMask & SIDE_STATUS_SAFEGUARD)
            extraFlags |= CUSTOM_MGBA_BATTLE_SIDE_EXTRA_SAFEGUARD;
        if (statusMask & SIDE_STATUS_MIST)
            extraFlags |= CUSTOM_MGBA_BATTLE_SIDE_EXTRA_MIST;
        pkt->sideExtraFlags[side] = extraFlags;

        if (gBattleStruct != NULL)
        {
            if (IsHazardOnSide(side, HAZARDS_SPIKES))
                pkt->sideSpikes[side] = ClampU8(timers->spikesAmount);
            if (IsHazardOnSide(side, HAZARDS_TOXIC_SPIKES))
                pkt->sideToxicSpikes[side] = ClampU8(timers->toxicSpikesAmount);
            if (IsHazardOnSide(side, HAZARDS_STEALTH_ROCK))
                hazardFlags |= CUSTOM_MGBA_BATTLE_HAZARD_STEALTH_ROCK;
            if (IsHazardOnSide(side, HAZARDS_STICKY_WEB))
                hazardFlags |= CUSTOM_MGBA_BATTLE_HAZARD_STICKY_WEB;
            if (IsHazardOnSide(side, HAZARDS_STEELSURGE))
                hazardFlags |= CUSTOM_MGBA_BATTLE_HAZARD_STEELSURGE;
        }
        pkt->sideHazardFlags[side] = hazardFlags;
    }
}

/*
 * Checks whether party mon is currently active on the battlefield.
 *
 * Params:
 *   mon              - Pointer to a gParties[] slot.
 *   outMatchedActive - Set TRUE if mon is currently an active non-absent battler.
 *   outBattler       - Optional output set to the matched enum BattlerId.
 * Returns:
 *   TRUE when matched and alive on the field; FALSE otherwise.
 */
static bool32 IsPartyMonCurrentlyActiveAlive(const struct Pokemon *mon, bool32 *outMatchedActive, enum BattlerId *outBattler)
{
    enum BattlerId b;

    for (b = 0; b < gBattlersCount && b < MAX_BATTLERS_COUNT; b++)
    {
        if (gAbsentBattlerFlags & (1u << b))
            continue;
        if (gBattlerPartyIndexes[b] >= PARTY_SIZE)
            continue;
        if (&GetBattlerParty(b)[gBattlerPartyIndexes[b]] == mon)
        {
            *outMatchedActive = TRUE;
            if (outBattler != NULL)
                *outBattler = b;
            return IsBattlerAlive(b);
        }
    }

    *outMatchedActive = FALSE;
    return FALSE;
}

/*
 * Counts alive/total party members and fills 6-slot stadium ball icon states
 * (ALIVE / STATUS / FAINTED / EMPTY) for the given side.
 *
 * Params:
 *   side     - B_SIDE_PLAYER or B_SIDE_OPPONENT.
 *   isWild   - TRUE for wild battles (forces opponent ball states to EMPTY).
 *   outAlive - Receives alive count (clamped to total).
 *   outTotal - Receives non-egg party count.
 *   outBalls - Optional 6-byte output receiving enum CustomMgbaPartyBallState.
 *   pkt      - Partially populated HPT8 packet for synthetic unit-test fallback.
 * Preconditions:
 *   gBattleMons[] and gParties[] reflect current battle state.
 * Postconditions:
 *   outBalls[0..5] contains valid 0..3 values; all 6 opponent entries are 0 in wild battles.
 */
static void PopulateSidePartySummary(enum BattleSide side, bool32 isWild, u8 *outAlive, u8 *outTotal, u8 outBalls[PARTY_SIZE], const struct CustomMgbaBattleUiPacket *pkt)
{
    u32 alive = 0;
    u32 total = 0;
    u32 ballIdx = 0;
    u32 tIdx;
    u32 i;
    enum BattleTrainer trainers[2];
    u32 trainerCount = 1u;
    bool32 hideBalls = (isWild && side == B_SIDE_OPPONENT);

    if (outBalls != NULL)
        memset(outBalls, CUSTOM_MGBA_BALL_EMPTY, PARTY_SIZE);

    if (side == B_SIDE_PLAYER)
    {
        trainers[0] = B_TRAINER_PLAYER;
        if (HasAnyBattleFlags(BATTLE_TYPE_MULTI | BATTLE_TYPE_INGAME_PARTNER))
        {
            trainers[1] = B_TRAINER_PARTNER;
            trainerCount = 2u;
        }
    }
    else
    {
        trainers[0] = B_TRAINER_OPPONENT_A;
        if (HasAnyBattleFlags(BATTLE_TYPE_TWO_OPPONENTS | BATTLE_TYPE_MULTI))
        {
            trainers[1] = B_TRAINER_OPPONENT_B;
            trainerCount = 2u;
        }
    }

    for (tIdx = 0; tIdx < trainerCount; tIdx++)
    {
        struct Pokemon *party = gParties[trainers[tIdx]];
        for (i = 0; i < PARTY_SIZE; i++)
        {
            enum Species species = GetMonData(&party[i], MON_DATA_SPECIES);
            bool32 matchedActive = FALSE;
            enum BattlerId activeBattler = B_BATTLER_0;
            bool32 monAlive;
            u32 status1;

            // Skip empty slots and unhatched eggs.
            if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData(&party[i], MON_DATA_IS_EGG))
                continue;

            total++;
            monAlive = IsPartyMonCurrentlyActiveAlive(&party[i], &matchedActive, &activeBattler);
            if (matchedActive)
            {
                status1 = gBattleMons[activeBattler].status1;
            }
            else
            {
                monAlive = (GetMonData(&party[i], MON_DATA_HP) > 0);
                status1 = GetMonData(&party[i], MON_DATA_STATUS);
            }

            if (monAlive)
                alive++;

            if (outBalls != NULL && !hideBalls && ballIdx < PARTY_SIZE)
            {
                if (!monAlive)
                    outBalls[ballIdx] = CUSTOM_MGBA_BALL_FAINTED;
                else if (status1 != STATUS1_NONE)
                    outBalls[ballIdx] = CUSTOM_MGBA_BALL_STATUS;
                else
                    outBalls[ballIdx] = CUSTOM_MGBA_BALL_ALIVE;
                ballIdx++;
            }
        }
    }

    // Synthetic unit-test fallback when gParties[] is empty but gBattleMons[] is seeded.
    if (total == 0 && pkt != NULL)
    {
        u32 base = (side == B_SIDE_PLAYER) ? 0u : 2u;
        for (i = 0; i < 2u; i++)
        {
            const struct CustomMgbaBattleUiSlot *sv = &pkt->battlers[base + i];
            if (sv->flags & CUSTOM_MGBA_BATTLE_MON_FLAG_PRESENT)
            {
                bool32 slotAlive = (sv->flags & CUSTOM_MGBA_BATTLE_MON_FLAG_ALIVE) != 0;
                total++;
                if (slotAlive)
                    alive++;
                if (outBalls != NULL && !hideBalls && ballIdx < PARTY_SIZE)
                {
                    if (!slotAlive)
                        outBalls[ballIdx] = CUSTOM_MGBA_BALL_FAINTED;
                    else if (sv->status1Code != CUSTOM_MGBA_BATTLE_STATUS_NONE)
                        outBalls[ballIdx] = CUSTOM_MGBA_BALL_STATUS;
                    else
                        outBalls[ballIdx] = CUSTOM_MGBA_BALL_ALIVE;
                    ballIdx++;
                }
            }
        }
    }

    if (total > 12u)
        total = 12u;
    if (alive > total)
        alive = total;
    *outAlive = (u8)alive;
    *outTotal = (u8)total;
}

/*
 * Computes public move effectiveness for HPT8 Move/Target UI by delegating to
 * the shared fair-play engine in custom_battle_hud.c (or a safe 3-type chart
 * fallback when CUSTOM_BATTLE_HUD is disabled).
 */
static enum CustomMgbaTypeEffCode ComputeBattleUiPublicEff(
    enum BattlerId atkBattler,
    u8 defSlotIdx,
    bool32 isDoubles,
    enum Move move,
    enum Type moveType,
    const struct CustomMgbaBattleUiSlot *defSlot)
{
    enum BattlerId defBattler = B_BATTLER_0;
    bool32 defHidden;

    if (defSlot == NULL || (defSlot->flags & CUSTOM_MGBA_BATTLE_MON_FLAG_PRESENT) == 0 || defSlot->species == SPECIES_NONE)
        return CUSTOM_MGBA_EFF_NONE;
    defHidden = (defSlot->typeDisplayPolicy != TYPE_DISPLAY_PUBLIC);
    if (!TryResolveSlotBattler(defSlotIdx, isDoubles, &defBattler))
        return CUSTOM_MGBA_EFF_NONE;

#if CUSTOM_BATTLE_HUD
    return CustomBattleHud_ComputePublicMoveEff(atkBattler, defBattler, move, moveType, defHidden);
#else
    (void)atkBattler;
    (void)defBattler;
    (void)move;
    (void)moveType;
    (void)defHidden;
    return CUSTOM_MGBA_EFF_NONE;
#endif
}

static enum CustomMgbaBattleUiTargetClass ClassifyMoveTarget(enum MoveTarget target)
{
    switch (target)
    {
    case TARGET_BOTH:
    case TARGET_OPPONENTS_FIELD:
        return CUSTOM_MGBA_TARGET_ALL_FOES;
    case TARGET_FOES_AND_ALLY:
    case TARGET_ALL_BATTLERS:
        return CUSTOM_MGBA_TARGET_ALL_OTHERS;
    case TARGET_USER:
        return CUSTOM_MGBA_TARGET_SELF;
    case TARGET_ALLY:
    case TARGET_USER_OR_ALLY:
    case TARGET_USER_AND_ALLY:
        return CUSTOM_MGBA_TARGET_ALLY_OR_USER;
    case TARGET_FIELD:
        return CUSTOM_MGBA_TARGET_FIELD;
    default:
        return CUSTOM_MGBA_TARGET_SELECTED;
    }
}

static void PopulateBattlerSlot(struct CustomMgbaBattleUiPacket *pkt, u8 slot, enum BattlerId battler)
{
    struct CustomMgbaBattleUiSlot *out = &pkt->battlers[slot];
    const struct BattlePokemon *mon = &gBattleMons[battler];
    bool32 isOpponent = (GetBattlerSide(battler) == B_SIDE_OPPONENT);
    bool32 illusionActive = FALSE;
    enum Species visualSpecies = mon->species;
    enum Gimmick activeGimmick = GIMMICK_NONE;
    enum Type types[3];
    enum TypeDisplayPolicy policy = TYPE_DISPLAY_PUBLIC;
    bool32 isShiny;

    // Resolve opponent Illusion disguise and public active gimmick safely.
    if (gBattleStruct != NULL)
    {
        if (gBattleStruct->illusion[battler].state == ILLUSION_ON && gBattleStruct->illusion[battler].mon != NULL)
        {
            enum Species illus = GetMonData(gBattleStruct->illusion[battler].mon, MON_DATA_SPECIES);
            if (illus != SPECIES_NONE && illus < NUM_SPECIES)
            {
                illusionActive = TRUE;
                visualSpecies = illus;
            }
        }
        activeGimmick = GetActiveGimmick(battler);
    }

    out->species = (u16)visualSpecies;
    out->hpPercent = ComputeHpPercent(mon->hp, mon->maxHP);
    pkt->slotHpFrac[slot] = ComputeHpFrac(mon->hp, mon->maxHP);
    out->level = mon->level;
    out->status1Code = EncodeStatus1(mon->status1);
    out->activeGimmick = (u8)activeGimmick;

    // Resolve public gender while respecting opponent Illusion disguise.
    if (isOpponent && illusionActive)
        pkt->slotGender[slot] = GetMonGender(gBattleStruct->illusion[battler].mon);
    else
        pkt->slotGender[slot] = GetGenderFromSpeciesAndPersonality(visualSpecies, mon->personality);

    // Populate public stat stages in canonical order [Atk, Def, SpA, SpD, Spe, Acc, Eva].
    pkt->statStages[slot][0] = RelativeStatStage(mon->statStages[STAT_ATK]);
    pkt->statStages[slot][1] = RelativeStatStage(mon->statStages[STAT_DEF]);
    pkt->statStages[slot][2] = RelativeStatStage(mon->statStages[STAT_SPATK]);
    pkt->statStages[slot][3] = RelativeStatStage(mon->statStages[STAT_SPDEF]);
    pkt->statStages[slot][4] = RelativeStatStage(mon->statStages[STAT_SPEED]);
    pkt->statStages[slot][5] = RelativeStatStage(mon->statStages[STAT_ACC]);
    pkt->statStages[slot][6] = RelativeStatStage(mon->statStages[STAT_EVASION]);

    out->flags = CUSTOM_MGBA_BATTLE_MON_FLAG_PRESENT;
    if (IsBattlerAlive(battler))
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_ALIVE;
    if (isOpponent)
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_OPPONENT;
    if (pkt->phase != CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE && slot == pkt->actingSlot)
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_ACTING;

    if (isOpponent && illusionActive)
        isShiny = GetMonData(gBattleStruct->illusion[battler].mon, MON_DATA_IS_SHINY);
    else if (mon->volatiles.transformed)
        isShiny = mon->volatiles.isTransformedMonShiny;
    else
        isShiny = mon->isShiny;
    if (isShiny)
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_SHINY;

    // Resolve public types while redacting Illusion, Arceus Plates, and Silvally Memories on opponents.
    if (isOpponent && illusionActive && activeGimmick != GIMMICK_TERA)
    {
        types[0] = GetSpeciesType(visualSpecies, 0);
        types[1] = GetSpeciesType(visualSpecies, 1);
        types[2] = TYPE_MYSTERY;
    }
    else if (gBattleStruct != NULL)
    {
        GetBattlerTypes(battler, FALSE, types);
    }
    else
    {
        types[0] = mon->types[0];
        types[1] = mon->types[1];
        types[2] = mon->types[2];
    }

    if (isOpponent && activeGimmick != GIMMICK_TERA)
    {
        bool32 openSheet = FALSE;
#if CUSTOM_COLOSSEUM
        openSheet = CustomColosseum_IsActiveBattleOpenSheet();
#endif
        if (!openSheet || illusionActive)
        {
            policy = CustomMgbaExt_GetTypeDisplayPolicy(visualSpecies);
            if (policy == TYPE_DISPLAY_HIDDEN)
            {
                types[0] = TYPE_MYSTERY;
                types[1] = TYPE_MYSTERY;
            }
            else if (policy == TYPE_DISPLAY_BASE_ONLY)
            {
                types[0] = TYPE_NORMAL;
                types[1] = TYPE_NORMAL;
            }
        }
    }

    out->type1 = (u8)types[0];
    out->type2 = (u8)types[1];
    out->typeDisplayPolicy = (u8)policy;

    // Strictly redact raw HP, maxHp, heldItem, and unrevealed Tera on opponents.
    if (!isOpponent)
    {
        out->hp = mon->hp;
        out->maxHp = mon->maxHP;
        out->heldItem = (u16)mon->item;
#if CUSTOM_COLOSSEUM
        out->teraType = (u8)((gBattleStruct != NULL && CustomColosseum_IsGimmickAllowed(GIMMICK_TERA))
            ? GetBattlerTeraType(battler)
            : TYPE_NONE);
#else
        out->teraType = (u8)((gBattleStruct != NULL) ? GetBattlerTeraType(battler) : TYPE_NONE);
#endif
    }
    else
    {
        out->hp = 0;
        out->maxHp = 0;
        out->heldItem = 0;
        out->teraType = (activeGimmick == GIMMICK_TERA && gBattleStruct != NULL)
            ? (u8)GetBattlerTeraType(battler)
            : (u8)TYPE_NONE;
    }
}

static enum Type ResolvePlayerMoveDisplayType(enum BattlerId battler, enum Move move, bool32 dynamaxPreview, bool32 teraPreview)
{
    enum Species speciesId = gBattleMons[battler].species;
    enum Type type = GetMoveType(move);
    enum BattleMoveEffects effect = GetMoveEffect(move);

    if (effect == EFFECT_TERA_BLAST)
    {
        if (teraPreview || (gBattleStruct != NULL && GetActiveGimmick(battler) == GIMMICK_TERA))
            type = GetBattlerTeraType(battler);
    }
    else if (effect == EFFECT_IVY_CUDGEL)
    {
        if (speciesId == SPECIES_OGERPON_WELLSPRING || speciesId == SPECIES_OGERPON_WELLSPRING_TERA
         || speciesId == SPECIES_OGERPON_HEARTHFLAME || speciesId == SPECIES_OGERPON_HEARTHFLAME_TERA
         || speciesId == SPECIES_OGERPON_CORNERSTONE || speciesId == SPECIES_OGERPON_CORNERSTONE_TERA)
            type = GetSpeciesType(speciesId, 1);
    }
    else if (GetMoveCategory(move) == DAMAGE_CATEGORY_STATUS && dynamaxPreview)
    {
        type = TYPE_NORMAL;
    }
    else if (effect == EFFECT_TERA_STARSTORM)
    {
        if (speciesId == SPECIES_TERAPAGOS_STELLAR
         || (teraPreview && speciesId == SPECIES_TERAPAGOS_TERASTAL))
            type = TYPE_STELLAR;
    }
    else if (P_SHOW_DYNAMIC_TYPES && gBattleStruct != NULL)
    {
        struct Pokemon *mon = GetBattlerMon(battler);
        if (mon != NULL && GetMonData(mon, MON_DATA_SPECIES) != SPECIES_NONE)
            type = CheckDynamicMoveType(mon, move, battler, MON_IN_BATTLE);
    }

    return type;
}

static u8 ComputeTargetMask(enum BattlerId battler, enum CustomMgbaBattleUiPhase phase, enum Move move, u8 *outPrimarySlot)
{
    u8 mask = 0;
    u8 slot;

    *outPrimarySlot = 0xFFu;

    if (phase == CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE)
    {
        if (gMultiUsePlayerCursor < gBattlersCount && gMultiUsePlayerCursor < MAX_BATTLERS_COUNT)
        {
            u8 tSlot = PositionToSlot(GetBattlerPosition(gMultiUsePlayerCursor));
            if (tSlot < 4u)
            {
                mask |= (u8)(1u << tSlot);
                *outPrimarySlot = tSlot;
            }
        }
        return mask;
    }

    if (phase == CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_ALL_FIELD)
    {
        for (slot = 0; slot < 4u; slot++)
        {
            enum BattlerId b = B_BATTLER_0;
            if (TryResolveSlotBattler(slot, TRUE, &b) && IsBattlerAlive(b))
                mask |= (u8)(1u << slot);
        }
        return mask;
    }

    if (phase == CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_MULTI)
    {
        enum MoveTarget moveTarget = GetBattlerMoveSelectionTargetType(battler, move);
        if (moveTarget == TARGET_USER_AND_ALLY)
        {
            mask = (1u << 0) | (1u << 1);
        }
        else if (moveTarget == TARGET_FOES_AND_ALLY)
        {
            u8 selfSlot = PositionToSlot(GetBattlerPosition(battler));
            mask = (u8)(0x0Fu & ~(1u << selfSlot));
        }
        else
        {
            mask = (1u << 2) | (1u << 3);
        }
        // Keep only alive occupied targets in the highlight mask.
        for (slot = 0; slot < 4u; slot++)
        {
            enum BattlerId b = B_BATTLER_0;
            if (!TryResolveSlotBattler(slot, TRUE, &b) || !IsBattlerAlive(b))
                mask &= (u8)~(1u << slot);
        }
        return mask;
    }

    return 0;
}

static void PublishInactivePacketIfNeeded(void)
{
    if (!sBattleUi.hasPublished || sBattleUi.lastPublished.active == 0)
        return;

    if (CustomMgbaExt_Probe())
    {
        struct CustomMgbaBattleUiPacket emptyPkt;
        memset(&emptyPkt, 0, sizeof(emptyPkt));
        CustomMgbaExt_PublishBattleUi(&emptyPkt);
        sBattleUi.lastPublished = emptyPkt;
    }
    else
    {
        sBattleUi.lastPublished.active = 0;
    }
}

void CustomBattleUi_Reset(void)
{
    bool32 wasActive = (sBattleUi.hasPublished && sBattleUi.lastPublished.active != 0);

    // Clear all transient dialog, hold, pending surrender, and publish cache state.
    memset(&sBattleUi, 0, sizeof(sBattleUi));

    if (wasActive && CustomMgbaExt_Probe())
    {
        struct CustomMgbaBattleUiPacket emptyPkt;
        memset(&emptyPkt, 0, sizeof(emptyPkt));
        CustomMgbaExt_PublishBattleUi(&emptyPkt);
    }
}

bool32 CustomBattleUi_IsSurrenderDialogOpen(void)
{
    return sBattleUi.surrenderDialogOpen ? TRUE : FALSE;
}

enum CustomSurrenderCursor CustomBattleUi_GetSurrenderCursor(void)
{
    return (enum CustomSurrenderCursor)sBattleUi.surrenderCursor;
}

u8 CustomBattleUi_GetSurrenderHoldPercent(void)
{
    u32 pct;

    if (sBattleUi.holdFrames == 0)
        return 0;
    if (sBattleUi.holdFrames >= CUSTOM_SURRENDER_HOLD_FRAMES)
        return 100u;

    pct = ((u32)sBattleUi.holdFrames * 100u) / CUSTOM_SURRENDER_HOLD_FRAMES;
    if (pct == 0)
        pct = 1u;
    return (u8)pct;
}

bool32 CustomBattleUi_ConsumePreConfirmedSurrender(enum BattlerId battler)
{
    u8 bit;

    if (battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    bit = (u8)(1u << battler);
    if ((sBattleUi.preConfirmedSurrenderMask & bit) == 0)
        return FALSE;

    sBattleUi.preConfirmedSurrenderMask &= (u8)~bit;
    return TRUE;
}

bool32 CustomBattleUi_CanUseBagInCurrentBattle(void)
{
    // On stock mGBA / real GBA, never hide the vanilla Bag menu.
    if (!CustomMgbaExt_Probe())
        return TRUE;

    return CustomBattleUi_IsBattleBagEnabled();
}

bool32 CustomBattleUi_CanForfeitInCurrentBattle(void)
{
    if (!IsTrainerBattle())
        return TRUE;
    if (HasAnyBattleFlags(BATTLE_TYPE_FRONTIER | BATTLE_TYPE_TRAINER_HILL))
        return TRUE;
#if CUSTOM_COLOSSEUM
    if (CustomColosseum_IsBattleActive())
        return TRUE;
#endif
    return CanPlayerForfeitNormalTrainerBattle();
}

bool32 CustomBattleUi_ShouldHideVanillaHud(void)
{
    if (!CustomMgbaExt_Probe())
        return FALSE;
    if (!gMain.inBattle || IsUnsupportedBattleType())
        return FALSE;
    return TRUE;
}

void CustomBattleUi_NotifyHealthboxVisibility(enum BattlerId battler, bool32 visible)
{
    u8 slot;

    if (battler >= MAX_BATTLERS_COUNT)
        return;

    slot = PositionToSlot(GetBattlerPosition(battler));
    if (slot >= 4u)
        return;

    if (visible)
    {
        sBattleUi.screenClosed = FALSE;
        sBattleUi.logicalHealthboxMask |= (u8)(1u << slot);
    }
    else
    {
        sBattleUi.logicalHealthboxMask &= (u8)~(1u << slot);
    }
}

void CustomBattleUi_OnCloseBattleScreen(void)
{
    sBattleUi.screenClosed = TRUE;
    sBattleUi.logicalHealthboxMask = 0;
    sBattleUi.framePhase = CUSTOM_MGBA_BATTLE_UI_PHASE_NONE;
    CustomBattleUi_CancelSurrenderHoldAndLatchKeys(CustomMgbaExt_ReadVirtualKeys());
    PublishInactivePacketIfNeeded();
}

u8 CustomBattleUi_GetLogicalHealthboxMask(void)
{
    return sBattleUi.logicalHealthboxMask;
}

bool32 CustomBattleUi_StepActionShortcut(u16 vkeys, bool32 bagEnabled, u8 *outAction)
{
    u16 rising = (u16)(vkeys & ~sBattleUi.prevShortcutVkeys);

    if (outAction != NULL)
        *outAction = B_ACTION_NONE;

    // Always latch shortcut virtual keys so held keys never double-fire.
    sBattleUi.prevShortcutVkeys = vkeys;

    // [Y] opens Party switch immediately in both Battle Mode and Normal Mode.
    if (rising & CUSTOM_MGBA_VKEY_Y)
    {
        if (outAction != NULL)
            *outAction = B_ACTION_SWITCH;
        return TRUE;
    }

    // [X] opens Bag strictly when Bag is enabled (Normal Mode); ignored in Battle Mode.
    if (bagEnabled && (rising & CUSTOM_MGBA_VKEY_X))
    {
        if (outAction != NULL)
            *outAction = B_ACTION_USE_ITEM;
        return TRUE;
    }

    return FALSE;
}

/*
 * Merges standard gamepad [SELECT] into the Surrender trigger bit alongside
 * legacy keyboard [F]/L3 (CUSTOM_MGBA_VKEY_SURRENDER), while yielding [L+SELECT]
 * to the battle debug menu when DEBUG_BATTLE_MENU is compiled ON.
 */
static u16 MergeSelectIntoSurrenderVkeys(u16 rawVkeys)
{
#if DEBUG_BATTLE_MENU == TRUE
    if ((gMain.heldKeys & (L_BUTTON | SELECT_BUTTON)) == (L_BUTTON | SELECT_BUTTON))
        return rawVkeys;
#endif
    if (gMain.heldKeys & SELECT_BUTTON)
        rawVkeys |= CUSTOM_MGBA_VKEY_SURRENDER;
    return rawVkeys;
}

void CustomBattleUi_CancelSurrenderHoldAndLatchKeys(u16 rawVkeys)
{
    sBattleUi.surrenderDialogOpen = FALSE;
    sBattleUi.surrenderCursor = CUSTOM_SURRENDER_CURSOR_NONE;
    sBattleUi.holdFrames = 0;
    sBattleUi.holdRequireRelease = ((rawVkeys & CUSTOM_MGBA_VKEY_SURRENDER) != 0);
    sBattleUi.prevVkeys = rawVkeys;
    sBattleUi.prevShortcutVkeys = rawVkeys;
}

bool32 CustomBattleUi_StepSurrenderInput(u16 newKeys, u16 vkeys, bool32 *outConfirmedSurrender, u16 *outSeId)
{
    enum CustomSurrenderMode mode = CustomBattleUi_GetSurrenderMode();
    bool32 held = (vkeys & CUSTOM_MGBA_VKEY_SURRENDER) != 0;
    bool32 rising = ((vkeys & ~sBattleUi.prevVkeys) & CUSTOM_MGBA_VKEY_SURRENDER) != 0;

    if (outConfirmedSurrender != NULL)
        *outConfirmedSurrender = FALSE;
    if (outSeId != NULL)
        *outSeId = 0;

    // Non-forfeitable battles must never open the surrender dialog or charge the hold gauge.
    if (!CustomBattleUi_CanForfeitInCurrentBattle())
    {
        CustomBattleUi_CancelSurrenderHoldAndLatchKeys(vkeys);
        return FALSE;
    }

    // Always latch virtual keys so rising-edge detection never double-fires.
    sBattleUi.prevVkeys = vkeys;

    // Modal confirmation dialog owns all inputs while open.
    if (sBattleUi.surrenderDialogOpen)
    {
        sBattleUi.holdFrames = 0;

        if (newKeys & B_BUTTON)
        {
            sBattleUi.surrenderDialogOpen = FALSE;
            sBattleUi.surrenderCursor = CUSTOM_SURRENDER_CURSOR_NONE;
            if (outSeId != NULL)
                *outSeId = SE_SELECT;
            return TRUE;
        }

        // Fixed button layout: Left = YES (1), Right = NO (2).
        if (newKeys & DPAD_LEFT)
        {
            if (sBattleUi.surrenderCursor != CUSTOM_SURRENDER_CURSOR_YES)
            {
                sBattleUi.surrenderCursor = CUSTOM_SURRENDER_CURSOR_YES;
                if (outSeId != NULL)
                    *outSeId = SE_SELECT;
            }
            return TRUE;
        }

        if (newKeys & DPAD_RIGHT)
        {
            if (sBattleUi.surrenderCursor != CUSTOM_SURRENDER_CURSOR_NO)
            {
                sBattleUi.surrenderCursor = CUSTOM_SURRENDER_CURSOR_NO;
                if (outSeId != NULL)
                    *outSeId = SE_SELECT;
            }
            return TRUE;
        }

        if (newKeys & A_BUTTON)
        {
            // Unselected state (0): A must NEVER trigger surrender or cancel.
            if (sBattleUi.surrenderCursor == CUSTOM_SURRENDER_CURSOR_NONE)
            {
                if (outSeId != NULL)
                    *outSeId = SE_BOO;
                return TRUE;
            }

            if (sBattleUi.surrenderCursor == CUSTOM_SURRENDER_CURSOR_YES)
            {
                sBattleUi.surrenderDialogOpen = FALSE;
                sBattleUi.surrenderCursor = CUSTOM_SURRENDER_CURSOR_NONE;
                if (outConfirmedSurrender != NULL)
                    *outConfirmedSurrender = TRUE;
                if (outSeId != NULL)
                    *outSeId = SE_SELECT;
                return TRUE;
            }

            // Right = NO (2): cancel cleanly and return to command menu.
            sBattleUi.surrenderDialogOpen = FALSE;
            sBattleUi.surrenderCursor = CUSTOM_SURRENDER_CURSOR_NONE;
            if (outSeId != NULL)
                *outSeId = SE_SELECT;
            return TRUE;
        }

        return TRUE;
    }

    // Dialog is closed: evaluate mode-specific trigger (0=DIALOG, 1=HOLD, 2=HOLD+DIALOG).
    if (mode == CUSTOM_SURRENDER_MODE_DIALOG)
    {
        sBattleUi.holdFrames = 0;
        sBattleUi.holdRequireRelease = FALSE;
        if (rising)
        {
            sBattleUi.surrenderDialogOpen = TRUE;
            sBattleUi.surrenderCursor = CUSTOM_SURRENDER_CURSOR_NONE;
            if (outSeId != NULL)
                *outSeId = SE_SELECT;
            return TRUE;
        }
        return FALSE;
    }

    // HOLD (1) or HOLD + DIALOG (2): charge gauge while key is continuously held.
    if (!held)
    {
        sBattleUi.holdFrames = 0;
        sBattleUi.holdRequireRelease = FALSE;
        return FALSE;
    }

    if (sBattleUi.holdRequireRelease)
        return FALSE;

    if (sBattleUi.holdFrames < CUSTOM_SURRENDER_HOLD_FRAMES)
        sBattleUi.holdFrames++;

    if (sBattleUi.holdFrames >= CUSTOM_SURRENDER_HOLD_FRAMES)
    {
        sBattleUi.holdFrames = 0;
        sBattleUi.holdRequireRelease = TRUE;
        if (mode == CUSTOM_SURRENDER_MODE_HOLD)
        {
            if (outConfirmedSurrender != NULL)
                *outConfirmedSurrender = TRUE;
            if (outSeId != NULL)
                *outSeId = SE_SELECT;
            return TRUE;
        }

        // Mode 2 (HOLD + DIALOG): open confirmation dialog starting at unselected 0.
        sBattleUi.surrenderDialogOpen = TRUE;
        sBattleUi.surrenderCursor = CUSTOM_SURRENDER_CURSOR_NONE;
        if (outSeId != NULL)
            *outSeId = SE_SELECT;
        return TRUE;
    }

    // Consume battle buttons while actively charging the hold gauge.
    return TRUE;
}

bool32 CustomBattleUi_StepActionCursor(u8 *cursor, u16 newKeys, bool32 bagEnabled, bool32 isWild)
{
    u8 cur;
    u8 next;

    // Guard NULL cursor pointer.
    if (cursor == NULL)
        return FALSE;

    cur = *cursor;

    // Battle Mode (Bag OFF): [Ctr-Bot: 2=POKEMON] [Right: 0=FIGHT].
    // Accept both vertical (DOWN/UP) and horizontal (LEFT/RIGHT) transitions so
    // pressing DOWN from FIGHT always reaches POKEMON, matching modern Pokemon UI muscle memory.
    if (!bagEnabled)
    {
        // Normalize stale hidden-slot cursors (BAG/RUN/out-of-range) back to FIGHT.
        if (cur != 0u && cur != 2u)
        {
            *cursor = 0u;
            return TRUE;
        }

        next = cur;
        if (newKeys & (DPAD_LEFT | DPAD_DOWN))
            next = 2u;
        else if (newKeys & (DPAD_RIGHT | DPAD_UP))
            next = 0u;

        // Commit only when the slot actually changed so caller SE fires on real movement.
        if (next != cur)
        {
            *cursor = next;
            return TRUE;
        }
        return FALSE;
    }

    // Normal Mode Trainer Battle (Bag ON, !isWild):
    //   [Top-Left: Context]   [Ctr-Top: 1=BAG]       [Right: 0=FIGHT]
    //   [Bot-Left: Cancel]    [Ctr-Bot: 2=POKEMON]   [Right: 0=FIGHT]
    // RUN (3) is top-left L3/F only.
    if (!isWild)
    {
        // Normalize RUN or out-of-range cursor back to FIGHT in trainer battles.
        if (cur >= 3u)
        {
            *cursor = 0u;
            return TRUE;
        }

        next = cur;
        if (newKeys & DPAD_LEFT)
        {
            if (cur == 0u)
                next = 1u;
        }
        else if (newKeys & DPAD_RIGHT)
        {
            if (cur == 1u || cur == 2u)
                next = 0u;
        }
        else if (newKeys & DPAD_DOWN)
        {
            if (cur == 0u || cur == 1u)
                next = 2u;
        }
        else if (newKeys & DPAD_UP)
        {
            if (cur == 2u)
                next = 1u;
        }

        // Commit only when the slot actually changed.
        if (next != cur)
        {
            *cursor = next;
            return TRUE;
        }
        return FALSE;
    }

    // Normal Mode Wild Battle (Bag ON, isWild):
    //   [Top-Left: Context]   [Ctr-Top: 1=BAG]       [Right: 0=FIGHT]
    //   [Bot-Left: 3=RUN]     [Ctr-Bot: 2=POKEMON]   [Right: 0=FIGHT]
    if (cur > 3u)
    {
        *cursor = 0u;
        return TRUE;
    }

    next = cur;
    if (newKeys & DPAD_LEFT)
    {
        if (cur == 0u)
            next = 1u;
        else if (cur == 1u || cur == 2u)
            next = 3u;
    }
    else if (newKeys & DPAD_RIGHT)
    {
        if (cur == 3u)
            next = 2u;
        else if (cur == 1u || cur == 2u)
            next = 0u;
    }
    else if (newKeys & DPAD_DOWN)
    {
        if (cur == 0u || cur == 1u)
            next = 2u;
    }
    else if (newKeys & DPAD_UP)
    {
        if (cur == 2u || cur == 3u)
            next = 1u;
    }

    // Commit only when the slot actually changed.
    if (next != cur)
    {
        *cursor = next;
        return TRUE;
    }
    return FALSE;
}

/*
 * Serializes the live HPT8 Battle Command UI state, balance mode mask, and
 * per-move flags into a 464-byte host packet.
 *
 * Params:
 *   outPkt  - Destination buffer; no-op when NULL.
 *   battler - Acting battler ID (ignored when phase == LIVE).
 *   phase   - Active HPT8 UI phase.
 * Preconditions:
 *   Battle globals and SaveBlock3 pointers are initialized.
 * Postconditions:
 *   Disallowed bonus moves set both NO_PP and DISALLOWED_BONUS while clearing
 *   ZMOVE_OK and leaving stored PP intact.
 */
void CustomBattleUi_BuildPacket(struct CustomMgbaBattleUiPacket *outPkt, enum BattlerId battler, enum CustomMgbaBattleUiPhase phase)
{
    bool32 isDoubles;
    bool32 isWild;
    bool32 bagEnabled;
    u8 slot;
    u8 actingSlot = 0;
    u32 i;
    bool32 dynamaxPreview = FALSE;
    bool32 teraPreview = FALSE;

    // Guard NULL destination buffer.
    if (outPkt == NULL)
        return;

    // Zero packet and stamp HPT8 v1 header invariants.
    memset(outPkt, 0, sizeof(*outPkt));
    isDoubles = IsDoubleBattle();
    isWild = !IsTrainerBattle();
    bagEnabled = CustomBattleUi_IsBattleBagEnabled();

    outPkt->magic = CUSTOM_MGBA_EXT_BATTLE_UI_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_BATTLE_UI_V1;
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#endif
    outPkt->active = (phase != CUSTOM_MGBA_BATTLE_UI_PHASE_NONE) ? 1u : 0u;
    outPkt->phase = (u8)phase;
    outPkt->isDoubles = isDoubles ? 1u : 0u;
    outPkt->isWild = isWild ? 1u : 0u;
    outPkt->bagEnabled = bagEnabled ? 1u : 0u;
    outPkt->turnNumber = (u16)gBattleResults.battleTurnCounter + 1u;
    // Export live player battle timer snapshot; dirty-check covers the full 464 B packet.
    CustomBattleTimer_GetHudSnapshot(&outPkt->timerTurnTenths, &outPkt->timerTotalSeconds, &outPkt->timerFlags);

    // Populate weather/terrain/rooms/gravity and per-side screens/hazards with fair-play masking.
    PopulateFieldAndSideSummary(outPkt);

    if (phase != CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE
     && battler < gBattlersCount
     && battler < MAX_BATTLERS_COUNT)
    {
        u8 posSlot = PositionToSlot(GetBattlerPosition(battler));
        if (posSlot < 2u)
            actingSlot = posSlot;

        outPkt->actionCursor = gActionSelectionCursor[battler];
        outPkt->moveCursor = (u8)gMoveSelectionCursor[battler];

        if (GetBattlerSide(battler) == B_SIDE_PLAYER)
        {
            outPkt->actingAbility = (u16)((gBattleStruct != NULL) ? GetBattlerAbility(battler) : gBattleMons[battler].ability);
#if CUSTOM_PASSIVE_ABILITY
            outPkt->actingPassiveAbility = (u16)CustomPassive_GetPublicBattlerPassive(battler);
#endif
        }

        if (isDoubles
         && GetBattlerPosition(battler) == B_POSITION_PLAYER_RIGHT
         && !(gAbsentBattlerFlags & (1u << GetBattlerAtPosition(B_POSITION_PLAYER_LEFT)))
         && !HasAnyBattleFlags(BATTLE_TYPE_MULTI))
        {
            outPkt->canCancelPartner = 1u;
            outPkt->slotActionDoneMask |= (1u << 0);
        }
    }
    else if (phase == CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE)
    {
        actingSlot = 0xFFu;
    }

    outPkt->actingSlot = actingSlot;
    outPkt->primaryTargetSlot = 0xFFu;
    outPkt->surrenderMode = (u8)CustomBattleUi_GetSurrenderMode();
    outPkt->surrenderDialogOpen = (phase != CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE && sBattleUi.surrenderDialogOpen) ? 1u : 0u;
    outPkt->surrenderCursor = sBattleUi.surrenderCursor;
    outPkt->surrenderHoldPct = (phase != CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE) ? CustomBattleUi_GetSurrenderHoldPercent() : 0u;

    if (CustomBattleUi_CanForfeitInCurrentBattle())
        outPkt->uiFlags |= CUSTOM_MGBA_BATTLE_UI_FLAG_CAN_FORFEIT;
#if CUSTOM_COLOSSEUM
    if (CustomColosseum_IsBattleActive())
    {
        u8 specialKind = CustomColosseum_GetActiveSpecialKind();
        outPkt->uiFlags |= CUSTOM_MGBA_BATTLE_UI_FLAG_IS_COLOSSEUM;
        if (specialKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
        {
            outPkt->battleBannerFlags |= CUSTOM_MGBA_BATTLE_BANNER_OPENING;
            outPkt->onboardingTipId = (outPkt->turnNumber <= 1u) ? 1u : 2u;
        }
        else if (specialKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING)
        {
            outPkt->battleBannerFlags |= CUSTOM_MGBA_BATTLE_BANNER_SPARRING;
            outPkt->onboardingTipId = 3u;
        }
        else
        {
            const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
            enum CustomColosseumSpecialRule rule = CustomColosseum_GetSpecialRule((enum CustomColosseumId)run->colosseumId);

            if (rule == CUSTOM_COLOSSEUM_RULE_REVERSE)
                outPkt->battleBannerFlags |= CUSTOM_MGBA_BATTLE_BANNER_REVERSE;
            else if (rule == CUSTOM_COLOSSEUM_RULE_SURVIVAL)
                outPkt->battleBannerFlags |= CUSTOM_MGBA_BATTLE_BANNER_SURVIVAL;
            else if (rule == CUSTOM_COLOSSEUM_RULE_NEON_TRADE)
                outPkt->battleBannerFlags |= CUSTOM_MGBA_BATTLE_BANNER_NEON;

            if (run->cauldronLevel > 0)
            {
                outPkt->battleBannerFlags |= CUSTOM_MGBA_BATTLE_BANNER_CAULDRON;
                outPkt->cauldronLevel = run->cauldronLevel;
            }
        }
    }
#endif
    if (HasAnyBattleFlags(BATTLE_TYPE_FRONTIER))
        outPkt->uiFlags |= CUSTOM_MGBA_BATTLE_UI_FLAG_IS_FRONTIER;
    if (bagEnabled && isWild && B_LAST_USED_BALL == TRUE && CanThrowLastUsedBall())
    {
        outPkt->uiFlags |= CUSTOM_MGBA_BATTLE_UI_FLAG_LAST_BALL_OK;
        outPkt->lastUsedBallItem = (u16)gBallToDisplay;
    }
    if (gDoingBattleAnim)
        outPkt->uiFlags |= CUSTOM_MGBA_BATTLE_UI_FLAG_DOING_ANIM;
    if (gPaletteFade.active)
        outPkt->uiFlags |= CUSTOM_MGBA_BATTLE_UI_FLAG_FADING;

    // Populate 4 field battler slots with strict opponent hidden-info redaction.
    {
        u8 presentMask = 0;
        for (slot = 0; slot < 4u; slot++)
        {
            enum BattlerId b = B_BATTLER_0;
            if (TryResolveSlotBattler(slot, isDoubles, &b))
            {
                PopulateBattlerSlot(outPkt, slot, b);
#if CUSTOM_PASSIVE_ABILITY
                outPkt->battlerPassiveAbilities[slot] = (u16)CustomPassive_GetPublicBattlerPassive(b);
                if (CustomPassive_IsEnabled())
                {
                    outPkt->passiveEligibleMask |= CUSTOM_MGBA_PASSIVE_ELIG_VALID;
                    if (CustomPassive_IsBattlerPassiveEligible(b))
                        outPkt->passiveEligibleMask |= (u8)(1u << slot);
                }
#endif
                presentMask |= (u8)(1u << slot);
            }
        }

        // Apply logical healthbox mask when driven by live battle hooks; fall back to present slots in synthetic unit tests.
        if (sBattleUi.logicalHealthboxMask != 0)
            outPkt->slotHudVisibleMask = (u8)(sBattleUi.logicalHealthboxMask & presentMask);
        else if (phase != CUSTOM_MGBA_BATTLE_UI_PHASE_NONE && !CustomBattleUi_HasActivePopups())
            outPkt->slotHudVisibleMask = presentMask;
    }

    // Export [L] Move Detail modal open state strictly during Move Select.
    outPkt->moveDetailOpen = (phase == CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE
                           && gBattleStruct != NULL
                           && gBattleStruct->descriptionSubmenu) ? 1u : 0u;

    // Export up to 4 simultaneous HD Ability/Item popups into HPT8.
    for (slot = 0; slot < 4u; slot++)
    {
        outPkt->popups[slot].entryId = sBattleUi.popups[slot].entryId;
        outPkt->popups[slot].kind = sBattleUi.popups[slot].kind;
        outPkt->popups[slot].state = sBattleUi.popups[slot].state;
        outPkt->popups[slot].progress = sBattleUi.popups[slot].progress;
        outPkt->popups[slot].flags = sBattleUi.popups[slot].flags;
        outPkt->popups[slot].reserved[0] = 0u;
        outPkt->popups[slot].reserved[1] = 0u;
    }

    // Count remaining alive party members and populate 6-slot ball states (opp hidden in wild).
    PopulateSidePartySummary(B_SIDE_PLAYER, isWild, &outPkt->playerAliveCount, &outPkt->playerTotalCount, outPkt->playerBallState, outPkt);
    PopulateSidePartySummary(B_SIDE_OPPONENT, isWild, &outPkt->oppAliveCount, &outPkt->oppTotalCount, outPkt->oppBallState, outPkt);

    // Populate multi-gimmick candidate state and acting player's 4 moves during command phases.
    if (phase != CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE
     && phase != CUSTOM_MGBA_BATTLE_UI_PHASE_NONE
     && battler < gBattlersCount
     && battler < MAX_BATTLERS_COUNT)
    {
        const struct BattlePokemon *mon = &gBattleMons[battler];
        enum Move selectedMove = MOVE_NONE;

        if (gBattleStruct != NULL)
        {
#if CUSTOM_GIMMICK_SELECT
            outPkt->usableGimmickMask = CustomGimmickSelect_GetMask(battler);
#else
            if (gBattleStruct->gimmick.usableGimmick[battler] != GIMMICK_NONE)
                outPkt->usableGimmickMask = (u8)(1u << gBattleStruct->gimmick.usableGimmick[battler]);
#endif
            outPkt->selectedGimmick = (u8)gBattleStruct->gimmick.usableGimmick[battler];
            outPkt->gimmickArmed = gBattleStruct->gimmick.playerSelect ? 1u : 0u;
            outPkt->zmoveViable = gBattleStruct->zmove.viable ? 1u : 0u;
            outPkt->zmoveViewing = gBattleStruct->zmove.viewing ? 1u : 0u;
            outPkt->actingTeraType = (u8)GetBattlerTeraType(battler);

            dynamaxPreview = (GetActiveGimmick(battler) == GIMMICK_DYNAMAX)
                || IsGimmickSelected(battler, GIMMICK_DYNAMAX);
            teraPreview = IsGimmickSelected(battler, GIMMICK_TERA);
        }

        for (i = 0; i < MAX_MON_MOVES; i++)
        {
            enum Move baseMove = mon->moves[i];
            enum Move dispMove = baseMove;
            enum Type mvType;
            enum DamageCategory cat;
            u16 pwr;
            u8 acc;
            u8 maxPp;
            enum MoveTarget mTarget;
            u8 mvFlags = 0;
            bool32 disallowedBonus = FALSE;

            if (baseMove == MOVE_NONE)
                continue;

            outPkt->moveCount++;
            maxPp = CalculatePPWithBonus(baseMove, mon->ppBonuses, i);
            mvType = ResolvePlayerMoveDisplayType(battler, baseMove, dynamaxPreview, teraPreview);
            cat = GetMoveCategory(baseMove);
            pwr = (u16)GetMovePower(baseMove);
            acc = (u8)GetMoveAccuracy(baseMove);
            mTarget = GetBattlerMoveSelectionTargetType(battler, baseMove);

            if (dynamaxPreview)
            {
                dispMove = GetMaxMove(battler, baseMove);
                pwr = (cat == DAMAGE_CATEGORY_STATUS) ? 0u : (u16)GetMaxMovePower(baseMove, dispMove);
                acc = 0u;
                mTarget = GetMoveTarget(dispMove);
            }
            else if (outPkt->zmoveViewing && i == outPkt->moveCursor && gBattleStruct != NULL)
            {
                enum Move zMove = GetUsableZMove(battler, baseMove);
                if (zMove != MOVE_NONE)
                {
                    dispMove = zMove;
                    if (cat != DAMAGE_CATEGORY_STATUS)
                    {
                        pwr = (u16)GetZMovePower(baseMove);
                        acc = 0u;
                        mTarget = TARGET_SELECTED;
                    }
                }
            }

#if CUSTOM_BALANCE
            disallowedBonus = CustomBalance_IsDisallowedBonusMove(mon->species, baseMove);
#endif
            if (mon->pp[i] == 0 || disallowedBonus)
                mvFlags |= CUSTOM_MGBA_BATTLE_MOVE_FLAG_NO_PP;
            if (disallowedBonus)
                mvFlags |= CUSTOM_MGBA_BATTLE_MOVE_FLAG_DISALLOWED_BONUS;
            if (!disallowedBonus
             && gBattleStruct != NULL
             && (gBattleStruct->zmove.possibleZMoves[battler] & (1u << i)))
                mvFlags |= CUSTOM_MGBA_BATTLE_MOVE_FLAG_ZMOVE_OK;
            if (cat != DAMAGE_CATEGORY_STATUS
             && (mvType == outPkt->battlers[actingSlot].type1
              || mvType == outPkt->battlers[actingSlot].type2
              || (teraPreview && mvType == outPkt->actingTeraType)))
            {
                mvFlags |= CUSTOM_MGBA_BATTLE_MOVE_FLAG_STAB;
            }

            outPkt->moves[i].move = (u16)dispMove;
            outPkt->moves[i].baseMove = (u16)baseMove;
            outPkt->moves[i].power = pwr;
            outPkt->moves[i].type = (u8)mvType;
            outPkt->moves[i].category = (u8)cat;
            outPkt->moves[i].accuracy = acc;
            outPkt->moves[i].pp = mon->pp[i];
            outPkt->moves[i].maxPp = maxPp;
            outPkt->moves[i].targetClass = (u8)ClassifyMoveTarget(mTarget);
            outPkt->moves[i].effVsOpp0 = (u8)ComputeBattleUiPublicEff(battler, 2u, isDoubles, baseMove, mvType, &outPkt->battlers[2]);
            outPkt->moves[i].effVsOpp1 = isDoubles
                ? (u8)ComputeBattleUiPublicEff(battler, 3u, TRUE, baseMove, mvType, &outPkt->battlers[3])
                : (u8)CUSTOM_MGBA_EFF_NONE;
            outPkt->moves[i].moveFlags = mvFlags;
            outPkt->moves[i].effVsAlly = (isDoubles && actingSlot < 2u)
                ? (u8)ComputeBattleUiPublicEff(battler, (u8)(actingSlot ^ 1u), TRUE, baseMove, mvType, &outPkt->battlers[actingSlot ^ 1u])
                : (u8)CUSTOM_MGBA_EFF_NONE;
        }

        if (outPkt->moveCursor < MAX_MON_MOVES)
            selectedMove = mon->moves[outPkt->moveCursor];

        if (phase == CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE
         || phase == CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_MULTI
         || phase == CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_ALL_FIELD)
        {
            outPkt->targetMask = ComputeTargetMask(battler, phase, selectedMove, &outPkt->primaryTargetSlot);
        }
    }
}

static void EmitPreConfirmedSurrenderFromAction(enum BattlerId battler)
{
    // Mark pre-confirmed so battle_main.c skips the duplicate vanilla YES/NO forfeit prompt.
    if (battler < MAX_BATTLERS_COUNT)
        sBattleUi.preConfirmedSurrenderMask |= (u8)(1u << battler);

    sBattleUi.framePhase = CUSTOM_MGBA_BATTLE_UI_PHASE_NONE;
    PublishInactivePacketIfNeeded();
    TryHideLastUsedBallAndBattleInfoMenu();
    BtlController_EmitTwoReturnValues(battler, B_COMM_TO_ENGINE, B_ACTION_RUN, 0);
    BtlController_Complete(battler);
}

static void CancelMoveOrTargetForPendingSurrender(enum BattlerId battler, enum CustomMgbaBattleUiPhase phase)
{
    enum BattlerId i;

    if (battler < MAX_BATTLERS_COUNT)
        sBattleUi.pendingSurrenderMask |= (u8)(1u << battler);

    // Cleanly restore any bouncing/target sprites before returning to Action Select.
    if (phase != CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE)
    {
        for (i = 0; i < gBattlersCount && i < MAX_BATTLERS_COUNT; i++)
        {
            if (gBattlerSpriteIds[i] < MAX_SPRITES && gSprites[gBattlerSpriteIds[i]].inUse)
                gSprites[gBattlerSpriteIds[i]].callback = SpriteCB_HideAsMoveTarget;
            EndBounceEffect(i, BOUNCE_HEALTHBOX);
        }
    }

    if (gBattleStruct != NULL)
    {
        gBattleStruct->gimmick.playerSelect = FALSE;
        gBattleStruct->zmove.viewing = FALSE;
    }

    sBattleUi.framePhase = CUSTOM_MGBA_BATTLE_UI_PHASE_NONE;
    PublishInactivePacketIfNeeded();
    HideGimmickTriggerSprite();
    TryToHideMoveInfoWindow();
    TryHideLastUsedBallAndBattleInfoMenu();
    BtlController_EmitTwoReturnValues(battler, B_COMM_TO_ENGINE, B_ACTION_EXEC_SCRIPT, 0xFFFF);
    BtlController_Complete(battler);
}

bool32 CustomBattleUi_TryHandleActionInput(enum BattlerId battler)
{
    bool32 bagEnabled;
    bool32 isWild;
    bool32 confirmedSurrender = FALSE;
    u16 seId = 0;
    u16 rawVkeys;

    // Complete bypass on stock mGBA / real GBA and unsupported special battle types.
    if (!CustomMgbaExt_Probe())
        return FALSE;
    if (gBattleStruct == NULL || IsUnsupportedBattleType())
        return FALSE;
    if (CustomBattleHud_IsOpen()
#if CUSTOM_POKEDEX_HD_UI
        || CustomPokedexUi_IsOpen()
#endif
    )
    {
        // Prevent stale holdFrames or rising-edge misfires while HPT5/HPTK owns input.
        CustomBattleUi_CancelSurrenderHoldAndLatchKeys(MergeSelectIntoSurrenderVkeys(CustomMgbaExt_ReadVirtualKeys()));
        return FALSE;
    }

    // Complete deferred surrender requested from Move or Target Select immediately.
    if (battler < MAX_BATTLERS_COUNT && (sBattleUi.pendingSurrenderMask & (1u << battler)))
    {
        sBattleUi.pendingSurrenderMask &= (u8)~(1u << battler);
        EmitPreConfirmedSurrenderFromAction(battler);
        return TRUE;
    }

    bagEnabled = CustomBattleUi_IsBattleBagEnabled();
    isWild = !IsTrainerBattle();

    // Record live Action Select phase for BattleMainCB2() HPT8 synchronization.
    sBattleUi.framePhase = CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION;
    sBattleUi.frameBattler = (u8)battler;

    // Normalize cursor before any button fires so Battle Mode never targets hidden Bag/Run.
    {
        u8 prevCursor = gActionSelectionCursor[battler];
        if (CustomBattleUi_StepActionCursor(&gActionSelectionCursor[battler], 0, bagEnabled, isWild))
        {
            ActionSelectionDestroyCursorAt(prevCursor);
            ActionSelectionCreateCursorAt(gActionSelectionCursor[battler], 0);
        }
    }

    // Handle top-left Surrender button ([SELECT] or legacy [F]/L3) and modal confirmation dialog first.
    rawVkeys = CustomMgbaExt_ReadVirtualKeys();
    {
        u16 surrVkeys = MergeSelectIntoSurrenderVkeys(rawVkeys);
        if (!CustomBattleUi_CanForfeitInCurrentBattle() || gPaletteFade.active || gBattleStruct->ackBallUseBtn)
        {
            CustomBattleUi_CancelSurrenderHoldAndLatchKeys(surrVkeys);
        }
        else
        {
            bool32 consumed = CustomBattleUi_StepSurrenderInput(gMain.newKeys, surrVkeys, &confirmedSurrender, &seId);
            if (seId != 0)
                PlaySE(seId);
            if (confirmedSurrender)
            {
                sBattleUi.prevShortcutVkeys = rawVkeys;
                EmitPreConfirmedSurrenderFromAction(battler);
                return TRUE;
            }
            if (consumed)
            {
                sBattleUi.prevShortcutVkeys = rawVkeys;
                return TRUE;
            }
        }
    }

    // Direct 1-button shortcuts: [Y] -> Pokemon Switch, [X] -> Bag (Normal Mode only).
    if (!gPaletteFade.active && !gBattleStruct->ackBallUseBtn)
    {
        u8 shortcutAction = B_ACTION_NONE;
        if (CustomBattleUi_StepActionShortcut(rawVkeys, bagEnabled, &shortcutAction))
        {
            u8 targetCursor = (shortcutAction == B_ACTION_SWITCH) ? 2u : 1u;
            u8 prevCursor = gActionSelectionCursor[battler];
            if (prevCursor != targetCursor)
            {
                ActionSelectionDestroyCursorAt(prevCursor);
                gActionSelectionCursor[battler] = targetCursor;
                ActionSelectionCreateCursorAt(targetCursor, 0);
            }
            PlaySE(SE_SELECT);
            TryHideLastUsedBallAndBattleInfoMenu();
            BtlController_EmitTwoReturnValues(battler, B_COMM_TO_ENGINE, shortcutAction, 0);
            BtlController_Complete(battler);
            return TRUE;
        }
    }
    else
    {
        sBattleUi.prevShortcutVkeys = rawVkeys;
    }

    // Block R quick-ball shortcut in Battle Mode (Bag OFF) to keep Bag strictly disabled.
    if (!bagEnabled && B_LAST_USED_BALL == TRUE && JOY_NEW(B_LAST_USED_BALL_BUTTON))
        return TRUE;

    // Drive layout-matched D-Pad navigation for Battle Mode (2-slot) / Normal Mode (3/4-slot).
    if (!gBattleStruct->ackBallUseBtn && JOY_NEW(DPAD_ANY))
    {
        u8 prevCursor = gActionSelectionCursor[battler];
        if (CustomBattleUi_StepActionCursor(&gActionSelectionCursor[battler], gMain.newKeys, bagEnabled, isWild))
        {
            PlaySE(SE_SELECT);
            ActionSelectionDestroyCursorAt(prevCursor);
            ActionSelectionCreateCursorAt(gActionSelectionCursor[battler], 0);
        }
        return TRUE;
    }

    return FALSE;
}

bool32 CustomBattleUi_TryHandleMoveOrTargetInput(enum BattlerId battler, enum CustomMgbaBattleUiPhase phase)
{
    bool32 confirmedSurrender = FALSE;
    u16 seId = 0;
    u16 rawVkeys;

    // Complete bypass on stock mGBA / real GBA and unsupported special battle types.
    if (!CustomMgbaExt_Probe())
        return FALSE;
    if (gBattleStruct == NULL || IsUnsupportedBattleType())
        return FALSE;
    if (CustomBattleHud_IsOpen()
#if CUSTOM_POKEDEX_HD_UI
        || CustomPokedexUi_IsOpen()
#endif
    )
    {
        // Prevent stale holdFrames or rising-edge misfires while HPT5/HPTK owns input.
        CustomBattleUi_CancelSurrenderHoldAndLatchKeys(MergeSelectIntoSurrenderVkeys(CustomMgbaExt_ReadVirtualKeys()));
        return FALSE;
    }

    // Record live Move / Target phase for BattleMainCB2() HPT8 synchronization.
    sBattleUi.framePhase = (u8)phase;
    sBattleUi.frameBattler = (u8)battler;

    // Handle top-left Surrender button ([SELECT] or legacy [F]/L3) and modal confirmation dialog.
    rawVkeys = CustomMgbaExt_ReadVirtualKeys();
    sBattleUi.prevShortcutVkeys = rawVkeys;
    {
        u16 surrVkeys = MergeSelectIntoSurrenderVkeys(rawVkeys);
        if (!CustomBattleUi_CanForfeitInCurrentBattle() || gPaletteFade.active || gBattleStruct->descriptionSubmenu)
        {
            CustomBattleUi_CancelSurrenderHoldAndLatchKeys(surrVkeys);
        }
        else
        {
            bool32 consumed = CustomBattleUi_StepSurrenderInput(gMain.newKeys, surrVkeys, &confirmedSurrender, &seId);
            if (seId != 0)
                PlaySE(seId);
            if (confirmedSurrender)
            {
                CancelMoveOrTargetForPendingSurrender(battler, phase);
                return TRUE;
            }
            if (consumed)
                return TRUE;
        }
    }

    return FALSE;
}

void CustomBattleUi_ResetInputForTimerExpiry(enum BattlerId battler)
{
    if (battler < MAX_BATTLERS_COUNT)
        sBattleUi.pendingSurrenderMask &= (u8)~(1u << battler);

    sBattleUi.framePhase = CUSTOM_MGBA_BATTLE_UI_PHASE_NONE;
    CustomBattleUi_CancelSurrenderHoldAndLatchKeys(MergeSelectIntoSurrenderVkeys(CustomMgbaExt_ReadVirtualKeys()));
    PublishInactivePacketIfNeeded();
}

void CustomBattleUi_SyncOverlay(void)
{
    struct CustomMgbaBattleUiPacket pkt;
    enum CustomMgbaBattleUiPhase cmdPhase;
    enum CustomMgbaBattleUiPhase effectivePhase = CUSTOM_MGBA_BATTLE_UI_PHASE_NONE;
    enum BattlerId battler;
    bool32 inLiveBattle;
    bool32 canShowCommand;
    bool32 canShowLive;

    // Complete no-op on stock mGBA / real GBA hardware.
    if (!CustomMgbaExt_Probe())
        return;

    cmdPhase = (enum CustomMgbaBattleUiPhase)sBattleUi.framePhase;
    battler = (enum BattlerId)sBattleUi.frameBattler;
    sBattleUi.framePhase = CUSTOM_MGBA_BATTLE_UI_PHASE_NONE;

    inLiveBattle = gMain.inBattle
        && gMain.callback2 == BattleMainCB2
        && !sBattleUi.screenClosed
        && !CustomBattleHud_IsOpen()
#if CUSTOM_POKEDEX_HD_UI
        && !CustomPokedexUi_IsOpen()
#endif
        && !IsUnsupportedBattleType()
        && gBattleStruct != NULL;

    // Advance active HD Ability/Item popups every live battle frame so battle scripts waiting
    // on IsAnyAbilityPopUpActive() always unblock cleanly across fades and animations.
    if (inLiveBattle && CustomBattleUi_HasActivePopups())
    {
        u16 popupSe = 0;
        CustomBattleUi_TickPopups(gBattleScripting.fixedPopup, &popupSe);
        if (popupSe != 0)
            PlaySE(popupSe);
    }

    canShowCommand = inLiveBattle
        && (cmdPhase != CUSTOM_MGBA_BATTLE_UI_PHASE_NONE)
        && !gPaletteFade.active
        && !gDoingBattleAnim
        && !gBattleStruct->ackBallUseBtn
        && battler < gBattlersCount
        && battler < MAX_BATTLERS_COUNT
        && IsBattleControllerActiveOnLocal(battler);

    // Keep HD healthbar plates and popups continuously visible across LIVE turns & move animations,
    // hiding cleanly only during full-screen fades (outside move anims) or before send-out.
    canShowLive = inLiveBattle
        && (gDoingBattleAnim || !gPaletteFade.active)
        && (sBattleUi.logicalHealthboxMask != 0 || CustomBattleUi_HasActivePopups());

    if (canShowCommand)
    {
        effectivePhase = cmdPhase;
    }
    else if (canShowLive)
    {
        effectivePhase = CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE;
        CustomBattleUi_CancelSurrenderHoldAndLatchKeys(MergeSelectIntoSurrenderVkeys(CustomMgbaExt_ReadVirtualKeys()));
    }
    else
    {
        // Reset hold progress and latch virtual keys whenever HPT8 yields to HPT5, fades, or submenus.
        CustomBattleUi_CancelSurrenderHoldAndLatchKeys(MergeSelectIntoSurrenderVkeys(CustomMgbaExt_ReadVirtualKeys()));
        PublishInactivePacketIfNeeded();
        return;
    }

    CustomBattleUi_BuildPacket(&pkt, battler, effectivePhase);

    // Dirty-check payload (excluding monotonic sequence) so idle frames avoid redundant I/O.
    if (sBattleUi.hasPublished)
    {
        struct CustomMgbaBattleUiPacket prevCmp = sBattleUi.lastPublished;
        prevCmp.sequence = pkt.sequence;
        if (memcmp(&prevCmp, &pkt, sizeof(pkt)) == 0)
            return;
    }

    CustomMgbaExt_PublishBattleUi(&pkt);
    sBattleUi.lastPublished = *CustomMgbaExt_GetLastBattleUiPacket();
    sBattleUi.hasPublished = TRUE;
}

bool32 CustomBattleUi_ShouldSkipVanillaPartySummary(void)
{
    // Only suppress GBA's 6-ball summary bar on live Poketopia mGBA outside test runner.
    if (gTestRunnerEnabled)
        return FALSE;

    return CustomBattleUi_ShouldHideVanillaHud();
}

bool32 CustomBattleUi_BeginPopupSlot(enum BattlerId battler, u8 kind, u16 entryId)
{
    u8 slot;

    // Guard invalid battler, missing battle struct, unknown kind, or empty ID.
    if (gBattleStruct == NULL || battler >= MAX_BATTLERS_COUNT || entryId == 0u)
        return FALSE;
    if (kind != CUSTOM_MGBA_BATTLE_POPUP_ABILITY && kind != CUSTOM_MGBA_BATTLE_POPUP_ITEM)
        return FALSE;

    slot = PositionToSlot(GetBattlerPosition(battler));
    if (slot >= 4u)
        return FALSE;

    // Initialize slot popup in SLIDE_IN and keep battle_script_commands wait flag synced.
    sBattleUi.popups[slot].entryId = entryId;
    sBattleUi.popups[slot].kind = kind;
    sBattleUi.popups[slot].state = CUSTOM_MGBA_BATTLE_POPUP_STATE_SLIDE_IN;
    sBattleUi.popups[slot].progress = 0u;
    sBattleUi.popups[slot].flags = 0u;
    sBattleUi.popups[slot].timer = 0u;
    sBattleUi.popups[slot].battlerId = (u8)battler;
    sBattleUi.popups[slot].autoDestroy = FALSE;
    gBattleStruct->battlerState[battler].activeAbilityPopUps = TRUE;
    return TRUE;
}

bool32 CustomBattleUi_UpdatePopupSlot(enum BattlerId battler, u16 entryId)
{
    u8 slot;

    // Reject updates when battler is out of range or has no active HD popup.
    if (battler >= MAX_BATTLERS_COUNT || entryId == 0u)
        return FALSE;

    slot = PositionToSlot(GetBattlerPosition(battler));
    if (slot >= 4u || sBattleUi.popups[slot].state == CUSTOM_MGBA_BATTLE_POPUP_STATE_HIDDEN)
        return FALSE;

    // Swap entry ID in place (e.g. Trace / Mummy / Receiver) and mark update flash bit.
    sBattleUi.popups[slot].entryId = entryId;
    sBattleUi.popups[slot].flags |= CUSTOM_MGBA_BATTLE_POPUP_FLAG_UPDATED;
    return TRUE;
}

bool32 CustomBattleUi_RequestDestroyPopupSlot(enum BattlerId battler)
{
    u8 slot;

    // Ignore when no HD popup owns this battler.
    if (battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    slot = PositionToSlot(GetBattlerPosition(battler));
    if (slot >= 4u || sBattleUi.popups[slot].state == CUSTOM_MGBA_BATTLE_POPUP_STATE_HIDDEN)
        return FALSE;

    // Signal immediate slide-out on next tick (honors DestroyAbilityPopUp for fixedPopup).
    sBattleUi.popups[slot].autoDestroy = TRUE;
    return TRUE;
}

void CustomBattleUi_TickPopups(bool32 fixedPopup, u16 *outSeId)
{
    u8 slot;

    if (outSeId != NULL)
        *outSeId = 0u;

    for (slot = 0; slot < 4u; slot++)
    {
        struct CustomBattlePopupRuntime *p = &sBattleUi.popups[slot];

        if (p->state == CUSTOM_MGBA_BATTLE_POPUP_STATE_HIDDEN)
            continue;

        if (p->state == CUSTOM_MGBA_BATTLE_POPUP_STATE_SLIDE_IN)
        {
            p->timer++;
            if (p->timer == 4u && outSeId != NULL && *outSeId == 0u)
                *outSeId = SE_BALL_TRAY_ENTER;

            if (p->timer >= CUSTOM_POPUP_SLIDE_IN_FRAMES)
            {
                p->state = CUSTOM_MGBA_BATTLE_POPUP_STATE_IDLE;
                p->progress = 100u;
                p->timer = CUSTOM_POPUP_IDLE_FRAMES;
            }
            else
            {
                p->progress = (u8)((p->timer * 100u) / CUSTOM_POPUP_SLIDE_IN_FRAMES);
            }
        }
        else if (p->state == CUSTOM_MGBA_BATTLE_POPUP_STATE_IDLE)
        {
            p->progress = 100u;
            if (p->timer == 0u || p->autoDestroy)
            {
                p->state = CUSTOM_MGBA_BATTLE_POPUP_STATE_SLIDE_OUT;
                p->timer = 0u;
            }
            else if (!fixedPopup)
            {
                p->timer--;
            }
        }
        else if (p->state == CUSTOM_MGBA_BATTLE_POPUP_STATE_SLIDE_OUT)
        {
            p->timer++;
            if (p->timer >= CUSTOM_POPUP_SLIDE_OUT_FRAMES)
            {
                if (gBattleStruct != NULL && p->battlerId < MAX_BATTLERS_COUNT)
                    gBattleStruct->battlerState[p->battlerId].activeAbilityPopUps = FALSE;
                memset(p, 0, sizeof(*p));
            }
            else
            {
                p->progress = (u8)(100u - ((p->timer * 100u) / CUSTOM_POPUP_SLIDE_OUT_FRAMES));
            }
        }
    }
}

bool32 CustomBattleUi_HasActivePopups(void)
{
    u8 slot;

    for (slot = 0; slot < 4u; slot++)
    {
        if (sBattleUi.popups[slot].state != CUSTOM_MGBA_BATTLE_POPUP_STATE_HIDDEN)
            return TRUE;
    }

    return FALSE;
}

bool32 CustomBattleUi_StartAbilityPopUp(enum BattlerId battler, enum Ability ability)
{
    // Leave stock mGBA and test runner on vanilla GBA popup sprites.
    if (gTestRunnerEnabled || !CustomBattleUi_ShouldHideVanillaHud())
        return FALSE;

    return CustomBattleUi_BeginPopupSlot(battler, CUSTOM_MGBA_BATTLE_POPUP_ABILITY, (u16)ability);
}

bool32 CustomBattleUi_UpdateAbilityPopUp(enum BattlerId battler, enum Ability ability)
{
    if (gTestRunnerEnabled || !CustomBattleUi_ShouldHideVanillaHud())
        return FALSE;

    return CustomBattleUi_UpdatePopupSlot(battler, (u16)ability);
}

bool32 CustomBattleUi_StartItemPopUp(enum BattlerId battler, enum Item item)
{
    if (gTestRunnerEnabled || !CustomBattleUi_ShouldHideVanillaHud())
        return FALSE;

    return CustomBattleUi_BeginPopupSlot(battler, CUSTOM_MGBA_BATTLE_POPUP_ITEM, (u16)item);
}

bool32 CustomBattleUi_DestroyPopUp(enum BattlerId battler)
{
    if (gTestRunnerEnabled || !CustomBattleUi_ShouldHideVanillaHud())
        return FALSE;

    return CustomBattleUi_RequestDestroyPopupSlot(battler);
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI
