#include "global.h"
#include "battle.h"
#include "battle_controllers.h"
#include "battle_gimmick.h"
#include "battle_terastal.h"
#include "battle_util.h"
#include "event_data.h"
#include "main.h"
#include "move.h"
#include "palette.h"
#include "pokemon.h"
#include "sound.h"
#include "sprite.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/battle_move_effects.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/abilities.h"
#include "custom/ai_battle.h"
#include "custom/battle_hud.h"
#if CUSTOM_BATTLE_HD_UI
#include "custom/battle_ui.h"
#endif
#if CUSTOM_COLOSSEUM
#include "custom/colosseum.h"
#endif
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#if CUSTOM_PASSIVE_ABILITY
#include "custom/passive.h"
#endif
#if CUSTOM_POKEDEX_HD_UI && CUSTOM_PARTY_HD_UI
#include "custom/party_ui.h"
#include "custom/pokedex_ui.h"
#endif

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD

struct CustomBattleHudState
{
    bool8 isOpen;
    bool8 returnToFieldOnB;
    u8 focusSlot;
    u8 actingSlot;
    u8 activePage;
    u16 prevVkeys;
};

/*
 * Isolated player-observed opponent history ledger.
 * Populated strictly from live combat popups/triggers and executed attacks —
 * NEVER copied from gAiPartyData / gBattleHistory omniscient AI structures.
 */
struct CustomBattlePublicLedger
{
    u16 partyAbility[MAX_BATTLE_TRAINERS][PARTY_SIZE];
    u16 partyMoves[MAX_BATTLE_TRAINERS][PARTY_SIZE][MAX_MON_MOVES];
    u16 activeAbility[MAX_BATTLERS_COUNT];
    u16 activeMoves[MAX_BATTLERS_COUNT][MAX_MON_MOVES];
};

struct CustomBattleLiveCache
{
    bool8 hasPublished;
    u8 active;
    u8 isDoubles;
    struct CustomMgbaBattleLiveBadge oppBadges[2];
};

static EWRAM_DATA struct CustomBattleHudState sBattleHud = {0};
static EWRAM_DATA struct CustomBattlePublicLedger sPublicLedger = {0};
static EWRAM_DATA struct CustomBattleLiveCache sLiveCache = {0};

static enum BattlerPosition SlotToPosition(u8 slot)
{
    // Map fixed HPT5 display slots [0..3] to canonical battle positions.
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
    // Inverse mapping from canonical BattlerPosition to fixed HPT5 slot [0..3].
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
    enum BattlerPosition pos;
    enum BattlerId battler;

    // Right-flank slots do not exist in Singles battles.
    if (!isDoubles && (slot == 1u || slot == 3u))
        return FALSE;

    // Resolve the battler occupying this canonical position and verify bounds.
    pos = SlotToPosition(slot);
    battler = GetBattlerAtPosition(pos);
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

static u8 ClampU8(u32 value)
{
    // Saturate wider timer counters to uint8_t ABI width without wraparound.
    return (value > 0xFFu) ? 0xFFu : (u8)value;
}

static bool32 IsOpponentIllusionActive(enum BattlerId battler)
{
    // Treat active Illusion on an opponent battler as concealed identity.
    if (gBattleStruct == NULL || battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    return (GetBattlerSide(battler) == B_SIDE_OPPONENT
         && gBattleStruct->illusion[battler].state == ILLUSION_ON
         && gBattleStruct->illusion[battler].mon != NULL);
}

static void AppendUniqueMove(u16 list[MAX_MON_MOVES], enum Move move)
{
    u32 i;

    // Ignore empty/unavailable sentinel moves.
    if (move == MOVE_NONE || move >= MOVES_COUNT_ALL)
        return;

    // Insert move into first empty slot without duplicating an existing entry.
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        if (list[i] == (u16)move)
            return;
        if (list[i] == MOVE_NONE)
        {
            list[i] = (u16)move;
            return;
        }
    }
}

/*
 * Checks whether a battler currently has a held item effect active without
 * mutating gPotentialItemEffectBattler (respecting Magic Room, Embargo, and Klutz).
 */
static bool32 IsBattlerItemPubliclyActive(enum BattlerId battler, enum Item expectedItem)
{
    const struct BattlePokemon *mon;

    if (battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    if (gBattleStruct != NULL && gBattleStruct->battlerState[battler].notOnField)
        return FALSE;
    mon = &gBattleMons[battler];
    if (mon->item != expectedItem)
        return FALSE;
    if ((gFieldStatuses & STATUS_FIELD_MAGIC_ROOM) || mon->volatiles.embargoTimer > 0)
        return FALSE;
    if (GetBattlerAbilityIgnoreMoldBreaker(battler) == ABILITY_KLUTZ && !mon->volatiles.gastroAcid)
        return FALSE;
    return TRUE;
}

/*
 * Returns the strictly public active ability of battler as known to the player.
 * Player-side abilities are always known; opponent abilities come strictly from
 * sPublicLedger and return ABILITY_NONE while unrevealed, suppressed, or under Illusion.
 */
enum Ability CustomBattleHud_GetPublicObservedAbility(enum BattlerId battler)
{
    const struct BattlePokemon *mon;
    enum BattleTrainer trainer;
    enum PartySlot partySlot;

    if (battler >= MAX_BATTLERS_COUNT)
        return ABILITY_NONE;
    mon = &gBattleMons[battler];
    if (mon->species == SPECIES_NONE || mon->species >= NUM_SPECIES)
        return ABILITY_NONE;

    // Public field/volatile suppression clears active ability on both sides.
    if (mon->volatiles.gastroAcid || (gBattleStruct != NULL && IsNeutralizingGasOnField()))
        return ABILITY_NONE;

    if (GetBattlerSide(battler) == B_SIDE_PLAYER)
        return GetBattlerAbilityIgnoreMoldBreaker(battler);

    // Never expose opponent observed history while an Illusion disguise is active.
    if (IsOpponentIllusionActive(battler))
        return ABILITY_NONE;

#if CUSTOM_COLOSSEUM
    // Open Team Sheet: opponent's non-transformed ability is public from Turn 1.
    if (CustomColosseum_IsActiveBattleOpenSheet() && !mon->volatiles.transformed)
        return GetBattlerAbilityIgnoreMoldBreaker(battler);
#endif

    if (sPublicLedger.activeAbility[battler] != ABILITY_NONE)
        return (enum Ability)sPublicLedger.activeAbility[battler];

    trainer = GetBattlerTrainer(battler);
    partySlot = gBattlerPartyIndexes[battler];
    if (!mon->volatiles.transformed
     && mon->volatiles.overwrittenAbility == ABILITY_NONE
     && trainer < MAX_BATTLE_TRAINERS
     && partySlot < PARTY_SIZE)
    {
        return (enum Ability)sPublicLedger.partyAbility[trainer][partySlot];
    }

    return ABILITY_NONE;
}

/*
 * Computes the fair-play public move effectiveness code (0..8) of atkBattler
 * using move (with displayed moveType) against defBattler.
 * Evaluates all 3 public types (Trick-or-Treat / Forest's Curse), publicly
 * floating unpopped Air Balloon, public grounding/weather/volatile states,
 * Mold Breaker, and strictly revealed defender abilities.
 */
enum CustomMgbaTypeEffCode CustomBattleHud_ComputePublicMoveEff(
    enum BattlerId atkBattler,
    enum BattlerId defBattler,
    enum Move move,
    enum Type moveType,
    bool32 defHiddenType)
{
    const struct BattlePokemon *defMon;
    bool32 defIsOpponent;
    bool32 defIllusion;
    enum Ability atkAbility;
    enum Ability publicDefAbility;
    enum Ability effDefAbility;
    bool32 ignoresDefAbility;
    bool32 publicAirBalloon;
    bool32 publicGroundedForced;
    bool32 publicUngroundedByEffect;
    bool32 publicIsGrounded;
    bool32 defHasRingTarget;
    bool32 ringTargetActive;
    enum Type defTypes[3];
    uq4_12_t totalMod = UQ_4_12(1.0);
    u32 i;
    u32 j;

    // Status moves, invalid/absent targets, and hidden-type opponents report NONE.
    if (move == MOVE_NONE || GetMoveCategory(move) == DAMAGE_CATEGORY_STATUS)
        return CUSTOM_MGBA_EFF_NONE;
    if (atkBattler >= MAX_BATTLERS_COUNT || defBattler >= MAX_BATTLERS_COUNT)
        return CUSTOM_MGBA_EFF_NONE;
    if (gAbsentBattlerFlags & (1u << defBattler))
        return CUSTOM_MGBA_EFF_NONE;
    defMon = &gBattleMons[defBattler];
    if (defMon->species == SPECIES_NONE || defMon->species >= NUM_SPECIES)
        return CUSTOM_MGBA_EFF_NONE;
    if (defHiddenType)
        return CUSTOM_MGBA_EFF_NONE;

    defIsOpponent = (GetBattlerSide(defBattler) == B_SIDE_OPPONENT);
    defIllusion = defIsOpponent && IsOpponentIllusionActive(defBattler);

    // Resolve attacker's own effective ability and Mold Breaker bypass.
    atkAbility = GetBattlerAbilityIgnoreMoldBreaker(atkBattler);
    ignoresDefAbility = IsMoldBreakerTypeAbility(atkBattler, atkAbility, move)
                     || MoveIgnoresTargetAbility(move);
    if (!defIsOpponent && IsBattlerItemPubliclyActive(defBattler, ITEM_ABILITY_SHIELD))
        ignoresDefAbility = FALSE;

    publicDefAbility = CustomBattleHud_GetPublicObservedAbility(defBattler);
    effDefAbility = ignoresDefAbility ? ABILITY_NONE : publicDefAbility;

    // Resolve defender's strictly public types (including 3rd type from Trick-or-Treat / Forest's Curse).
    if (defIllusion && !(gBattleStruct != NULL && GetActiveGimmick(defBattler) == GIMMICK_TERA))
    {
        enum Species visualSpecies = GetMonData(gBattleStruct->illusion[defBattler].mon, MON_DATA_SPECIES);
        defTypes[0] = GetSpeciesType(visualSpecies, 0);
        defTypes[1] = GetSpeciesType(visualSpecies, 1);
        defTypes[2] = defMon->types[2];
    }
    else if (gBattleStruct != NULL)
    {
        GetBattlerTypes(defBattler, FALSE, defTypes);
    }
    else
    {
        defTypes[0] = defMon->types[0];
        defTypes[1] = defMon->types[1];
        defTypes[2] = defMon->types[2];
    }

    // Resolve public grounding state (Air Balloon is announced on entry and cleared once popped).
    publicAirBalloon = IsBattlerItemPubliclyActive(defBattler, ITEM_AIR_BALLOON);
    publicGroundedForced = ((gFieldStatuses & STATUS_FIELD_GRAVITY) != 0)
                        || (B_ROOTED_GROUNDING >= GEN_4 && defMon->volatiles.root)
                        || defMon->volatiles.smackDown
                        || (!defIsOpponent && IsBattlerItemPubliclyActive(defBattler, ITEM_IRON_BALL));
    publicUngroundedByEffect = defMon->volatiles.telekinesis
                            || (defMon->volatiles.magnetRiseTimer > 0)
                            || publicAirBalloon
                            || (effDefAbility == ABILITY_LEVITATE || effDefAbility == ABILITY_EELEVATE
                             || CustomAbilities_IsAirborne(effDefAbility));
    if (publicGroundedForced)
    {
        publicIsGrounded = TRUE;
    }
    else if (publicUngroundedByEffect)
    {
        publicIsGrounded = FALSE;
    }
    else
    {
        bool32 isFlying = (defTypes[0] == TYPE_FLYING || defTypes[1] == TYPE_FLYING || defTypes[2] == TYPE_FLYING);
        publicIsGrounded = !(isFlying && !FlagGet(B_FLAG_INVERSE_BATTLE));
    }

    // 1. Public weather immunities (Desolate Land / Primordial Sea).
    if ((gBattleWeather & B_WEATHER_SUN_PRIMAL) && moveType == TYPE_WATER)
        return CUSTOM_MGBA_EFF_IMMUNE;
    if ((gBattleWeather & B_WEATHER_RAIN_PRIMAL) && moveType == TYPE_FIRE)
        return CUSTOM_MGBA_EFF_IMMUNE;

    // 2. Public/revealed defender ability immunities (skipped while unrevealed or broken by Mold Breaker).
    if (effDefAbility != ABILITY_NONE)
    {
        if (moveType == TYPE_FIRE
         && (effDefAbility == ABILITY_FLASH_FIRE || effDefAbility == ABILITY_WELL_BAKED_BODY))
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (moveType == TYPE_WATER
         && (effDefAbility == ABILITY_WATER_ABSORB || effDefAbility == ABILITY_STORM_DRAIN || effDefAbility == ABILITY_DRY_SKIN))
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (moveType == TYPE_ELECTRIC
         && (effDefAbility == ABILITY_VOLT_ABSORB || effDefAbility == ABILITY_LIGHTNING_ROD || effDefAbility == ABILITY_MOTOR_DRIVE))
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (moveType == TYPE_GRASS && effDefAbility == ABILITY_SAP_SIPPER)
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (moveType == TYPE_GROUND && effDefAbility == ABILITY_EARTH_EATER)
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (moveType == TYPE_POISON && CustomAbilities_AbsorbsPoison(effDefAbility))
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (effDefAbility == ABILITY_SOUNDPROOF && IsSoundMove(move))
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (effDefAbility == ABILITY_BULLETPROOF && IsBallisticMove(move))
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (effDefAbility == ABILITY_WIND_RIDER && IsWindMove(move))
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (effDefAbility == ABILITY_DAMP && IsMoveDampBanned(move))
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (effDefAbility == ABILITY_TELEPATHY && defBattler == GetPartnerBattler(atkBattler))
            return CUSTOM_MGBA_EFF_IMMUNE;
    }

    // 3. Ground immunity via unpopped Air Balloon, revealed Levitate, Magnet Rise, Telekinesis, or ungrounded Flying.
    defHasRingTarget = (!defIsOpponent && IsBattlerItemPubliclyActive(defBattler, ITEM_RING_TARGET));
    ringTargetActive = defHasRingTarget;
#if CUSTOM_BALANCE
    if (!ringTargetActive
     && CustomBalance_IsItemsActive()
     && IsBattlerItemPubliclyActive(atkBattler, ITEM_RING_TARGET)
     && GetItemHoldEffectParam(ITEM_RING_TARGET) != 0u)
    {
        ringTargetActive = TRUE;
    }
#endif
    if (moveType == TYPE_GROUND
     && !publicIsGrounded
     && !MoveIgnoresTypeIfFlyingAndUngrounded(move)
     && !(ringTargetActive && !publicUngroundedByEffect))
    {
        return CUSTOM_MGBA_EFF_IMMUNE;
    }

    // 4. Multiply public type-chart modifiers across all 3 distinct defender types.
    if (moveType == TYPE_STELLAR)
    {
        totalMod = (gBattleStruct != NULL && GetActiveGimmick(defBattler) == GIMMICK_TERA)
            ? UQ_4_12(2.0)
            : UQ_4_12(1.0);
    }
    else
    {
        for (i = 0; i < 3u; i++)
        {
            enum Type t = defTypes[i];
            bool32 duplicate = FALSE;
            uq4_12_t mod;

            if (t == TYPE_NONE || t == TYPE_MYSTERY || t >= NUMBER_OF_MON_TYPES)
                continue;
            for (j = 0; j < i; j++)
            {
                if (defTypes[j] == t)
                {
                    duplicate = TRUE;
                    break;
                }
            }
            if (duplicate)
                continue;

            mod = GetTypeModifier(moveType, t);
            if (mod == UQ_4_12(0.0) && ringTargetActive)
                mod = UQ_4_12(1.0);
            else if ((moveType == TYPE_FIGHTING || moveType == TYPE_NORMAL) && t == TYPE_GHOST
                  && (defMon->volatiles.foresight || atkAbility == ABILITY_SCRAPPY || atkAbility == ABILITY_MINDS_EYE)
                  && mod == UQ_4_12(0.0))
                mod = UQ_4_12(1.0);
            if (moveType == TYPE_PSYCHIC && t == TYPE_DARK && defMon->volatiles.miracleEye && mod == UQ_4_12(0.0))
                mod = UQ_4_12(1.0);
            if (move == MOVE_FREEZE_DRY && t == TYPE_WATER)
                mod = UQ_4_12(2.0);
            else if (move == MOVE_THOUSAND_ARROWS && t == TYPE_FLYING)
                mod = UQ_4_12(1.0);
            else if (moveType == TYPE_GROUND && t == TYPE_FLYING && publicIsGrounded && mod == UQ_4_12(0.0))
                mod = UQ_4_12(1.0);
            if (move == MOVE_FLYING_PRESS)
                mod = uq4_12_multiply(mod, GetTypeModifier(TYPE_FLYING, t));
            if ((gBattleWeather & B_WEATHER_STRONG_WINDS) && t == TYPE_FLYING && mod >= UQ_4_12(2.0))
                mod = UQ_4_12(1.0);

            totalMod = uq4_12_multiply(totalMod, mod);
        }
    }

    // 5. Public volatile & revealed defensive ability effectiveness multipliers.
    if (moveType == TYPE_FIRE && defMon->volatiles.tarShot)
        totalMod = uq4_12_multiply(totalMod, UQ_4_12(2.0));

    if (effDefAbility != ABILITY_NONE)
    {
        if (effDefAbility == ABILITY_WONDER_GUARD && totalMod <= UQ_4_12(1.0))
            return CUSTOM_MGBA_EFF_IMMUNE;
        if (effDefAbility == ABILITY_THICK_FAT && (moveType == TYPE_FIRE || moveType == TYPE_ICE))
            totalMod = uq4_12_multiply(totalMod, UQ_4_12(0.5));
        else if ((effDefAbility == ABILITY_HEATPROOF || effDefAbility == ABILITY_WATER_BUBBLE) && moveType == TYPE_FIRE)
            totalMod = uq4_12_multiply(totalMod, UQ_4_12(0.5));
        else if (effDefAbility == ABILITY_PURIFYING_SALT && moveType == TYPE_GHOST)
            totalMod = uq4_12_multiply(totalMod, UQ_4_12(0.5));
#if CUSTOM_ABILITIES
        else if (effDefAbility == ABILITY_CUSTOM_TEMPEST_VEIL && moveType == TYPE_FLYING)
            totalMod = uq4_12_multiply(totalMod, UQ_4_12(0.5));
#endif
        else if (effDefAbility == ABILITY_FLUFFY && moveType == TYPE_FIRE)
            totalMod = uq4_12_multiply(totalMod, UQ_4_12(2.0));
        else if (effDefAbility == ABILITY_TERA_SHELL && totalMod > UQ_4_12(0.0)
              && defMon->maxHP > 0 && defMon->hp == defMon->maxHP)
            totalMod = UQ_4_12(0.5);
    }

    // 6. Bucket fixed-point multiplier into compact 4-bit UI codes (supporting 1/8x .. 8x).
    if (totalMod == UQ_4_12(0.0))
        return CUSTOM_MGBA_EFF_IMMUNE;
    if (totalMod <= UQ_4_12(0.125))
        return CUSTOM_MGBA_EFF_EIGHTH;
    if (totalMod <= UQ_4_12(0.25))
        return CUSTOM_MGBA_EFF_QUARTER;
    if (totalMod < UQ_4_12(1.0))
        return CUSTOM_MGBA_EFF_HALF;
    if (totalMod == UQ_4_12(1.0))
        return CUSTOM_MGBA_EFF_NEUTRAL;
    if (totalMod >= UQ_4_12(8.0))
        return CUSTOM_MGBA_EFF_OCTUPLE;
    if (totalMod >= UQ_4_12(4.0))
        return CUSTOM_MGBA_EFF_QUAD;
    return CUSTOM_MGBA_EFF_SUPER;
}

/*
 * Applies fair-play duration masking matching vanilla Battle Info rules so
 * opponent-held extender items (Heat/Damp/Smooth/Icy Rock, Terrain Extender,
 * Light Clay) are not leaked until the effect actually persists past baseTotal.
 */
static void MaskExtendedDuration(enum BattleSide setterSide, u32 remaining, u32 extendedTotal, u8 baseTotal, u8 *outRemaining, u8 *outTotal)
{
    u32 normalizedTotal;
    u32 diff;

    // Inactive or permanent timers produce zero turns/total.
    if (remaining == 0)
    {
        *outRemaining = 0;
        *outTotal = 0;
        return;
    }

    normalizedTotal = (extendedTotal >= baseTotal) ? extendedTotal : baseTotal;

    // Player-set effects always disclose exact remaining and extended totals.
    if (setterSide == B_SIDE_PLAYER || normalizedTotal == baseTotal)
    {
        *outRemaining = ClampU8(remaining);
        *outTotal = ClampU8(normalizedTotal);
        return;
    }

    // Opponent-set extended effects hide the extension while remaining > (extended - base).
    diff = normalizedTotal - baseTotal;
    if (remaining <= diff)
    {
        *outRemaining = ClampU8(remaining);
        *outTotal = ClampU8(normalizedTotal);
    }
    else
    {
        *outRemaining = ClampU8(remaining - diff);
        *outTotal = baseTotal;
    }
}

static u8 EncodeStatus1(u32 status1)
{
    // Collapse pokeemerald STATUS1_* bitfield into a compact 0..7 display code.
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

    // Guard fainted or uninitialized maxHP.
    if (hp == 0 || maxHp == 0)
        return 0;
    if (hp >= maxHp)
        return 100u;

    // Keep damaged living battlers strictly within [1..99] so 100% implies full HP.
    pct = ((u32)hp * 100u) / (u32)maxHp;
    if (pct == 0)
        pct = 1u;
    if (pct > 99u)
        pct = 99u;
    return (u8)pct;
}

static s8 RelativeStatStage(s8 rawStage)
{
    s32 rel = (s32)rawStage - (s32)DEFAULT_STAT_STAGE;

    // Clamp to canonical [-6..+6] stage bounds.
    if (rel < -6)
        rel = -6;
    else if (rel > 6)
        rel = 6;
    return (s8)rel;
}

static u32 EncodePublicVolatiles(enum BattlerId battler)
{
    const struct Volatiles *vol = &gBattleMons[battler].volatiles;
    u32 mask = 0;

    // Encode public per-battler volatile states visible during competitive play.
    if (vol->substitute)
        mask |= CUSTOM_MGBA_BATTLE_VOL_SUBSTITUTE;
    if (vol->confusionTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_CONFUSED;
    if (vol->leechSeed > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_LEECH_SEED;
    if (vol->tauntTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_TAUNT;
    if (vol->encoreTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_ENCORE;
    if (vol->torment)
        mask |= CUSTOM_MGBA_BATTLE_VOL_TORMENT;
    if (vol->disableTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_DISABLED;
    if (vol->yawn > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_YAWN;
    if (vol->perishSong)
        mask |= CUSTOM_MGBA_BATTLE_VOL_PERISH_SONG;
    if (vol->cursed)
        mask |= CUSTOM_MGBA_BATTLE_VOL_CURSED;
    if (vol->infatuation > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_INFATUATED;
    if (vol->wrapped || vol->escapePrevention || vol->jawLock > 0 || vol->octolock || vol->noRetreat)
        mask |= CUSTOM_MGBA_BATTLE_VOL_TRAPPED;
    if (vol->healBlockTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_HEAL_BLOCK;
    if (vol->throatChopTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_THROAT_CHOP;
    if (vol->aquaRing)
        mask |= CUSTOM_MGBA_BATTLE_VOL_AQUA_RING;
    if (vol->root)
        mask |= CUSTOM_MGBA_BATTLE_VOL_INGRAIN;
    if (vol->magnetRiseTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_MAGNET_RISE;
    if (vol->gastroAcid)
        mask |= CUSTOM_MGBA_BATTLE_VOL_GASTRO_ACID;
    if (vol->saltCure)
        mask |= CUSTOM_MGBA_BATTLE_VOL_SALT_CURE;
    if (vol->criticalHitBoost != CRIT_BOOST_NONE || vol->laserFocusTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_FOCUS_ENERGY;
    if (vol->destinyBond > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_DESTINY_BOND;
    if (vol->chargeTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_CHARGE;
    if (vol->flashFireBoosted)
        mask |= CUSTOM_MGBA_BATTLE_VOL_FLASH_FIRE;
    if (vol->unburdenActive)
        mask |= CUSTOM_MGBA_BATTLE_VOL_UNBURDEN;
    if (vol->boosterEnergyActivated || vol->paradoxBoostedStat != 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_BOOSTER_ENERGY;
    if (vol->smackDown)
        mask |= CUSTOM_MGBA_BATTLE_VOL_SMACK_DOWN;
    if (vol->embargoTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_EMBARGO;
    if (vol->telekinesis || vol->telekinesisTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_TELEKINESIS;
    if (vol->imprison)
        mask |= CUSTOM_MGBA_BATTLE_VOL_IMPRISON;
    if (vol->vesselOfRuin || vol->swordOfRuin || vol->tabletsOfRuin || vol->beadsOfRuin)
        mask |= CUSTOM_MGBA_BATTLE_VOL_RUIN_AURA;
    if (vol->glaiveRush)
        mask |= CUSTOM_MGBA_BATTLE_VOL_GLAIVE_RUSH;
    if (vol->syrupBomb || vol->syrupBombTimer > 0)
        mask |= CUSTOM_MGBA_BATTLE_VOL_SYRUP_BOMB;

    return mask;
}

static bool32 IsPartyMonCurrentlyActiveAlive(const struct Pokemon *mon, bool32 *outMatchedActive)
{
    enum BattlerId b;

    // Cross-check live gBattleMons[] HP when the party slot is currently on the field.
    for (b = 0; b < gBattlersCount && b < MAX_BATTLERS_COUNT; b++)
    {
        if (gAbsentBattlerFlags & (1u << b))
            continue;
        if (gBattlerPartyIndexes[b] >= PARTY_SIZE)
            continue;
        if (&GetBattlerParty(b)[gBattlerPartyIndexes[b]] == mon)
        {
            *outMatchedActive = TRUE;
            return IsBattlerAlive(b);
        }
    }

    *outMatchedActive = FALSE;
    return FALSE;
}

static void CountTrainerPartyAlive(enum BattleTrainer trainer, u32 *ioAlive, u32 *ioTotal)
{
    u32 i;
    struct Pokemon *party = gParties[trainer];

    // Tally non-empty, non-egg party slots using live field HP for active battlers.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        enum Species species = GetMonData(&party[i], MON_DATA_SPECIES);
        bool32 matchedActive = FALSE;
        bool32 activeAlive;

        if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData(&party[i], MON_DATA_IS_EGG))
            continue;

        (*ioTotal)++;
        activeAlive = IsPartyMonCurrentlyActiveAlive(&party[i], &matchedActive);
        if (matchedActive)
        {
            if (activeAlive)
                (*ioAlive)++;
        }
        else if (GetMonData(&party[i], MON_DATA_HP) > 0)
        {
            (*ioAlive)++;
        }
    }
}

static void PopulateSideState(struct CustomMgbaBattleSideState *outSide, enum BattleSide side, const struct CustomMgbaBattleHudPacket *pkt)
{
    u32 statusMask = gSideStatuses[side];
    const struct SideTimer *timers = &gSideTimers[side];
    u32 pledgeMax = 0;
    u32 alive = 0;
    u32 total = 0;
    u8 hazardFlags = 0;

    // Zero destination before writing active side conditions and hazards.
    memset(outSide, 0, sizeof(*outSide));
    outSide->sideStatusMask = (u16)(statusMask & 0x07FFu);

    // Populate screen durations with opponent Light Clay anti-leak masking.
    if (statusMask & SIDE_STATUS_REFLECT)
        MaskExtendedDuration(side, timers->reflectTimer, timers->reflectTimerTotal, 5u, &outSide->reflectTurns, &outSide->reflectTotal);
    if (statusMask & SIDE_STATUS_LIGHTSCREEN)
        MaskExtendedDuration(side, timers->lightscreenTimer, timers->lightscreenTimerTotal, 5u, &outSide->lightScreenTurns, &outSide->lightScreenTotal);
    if (statusMask & SIDE_STATUS_AURORA_VEIL)
        MaskExtendedDuration(side, timers->auroraVeilTimer, timers->auroraVeilTimerTotal, 5u, &outSide->auroraVeilTurns, &outSide->auroraVeilTotal);

    // Populate fixed-duration side buffs and pledge field effects.
    if (statusMask & SIDE_STATUS_TAILWIND)
        outSide->tailwindTurns = ClampU8(timers->tailwindTimer);
    if (statusMask & SIDE_STATUS_SAFEGUARD)
        outSide->safeguardTurns = ClampU8(timers->safeguardTimer);
    if (statusMask & SIDE_STATUS_MIST)
        outSide->mistTurns = ClampU8(timers->mistTimer);

    if ((statusMask & SIDE_STATUS_RAINBOW) && timers->rainbowTimer > pledgeMax)
        pledgeMax = timers->rainbowTimer;
    if ((statusMask & SIDE_STATUS_SEA_OF_FIRE) && timers->seaOfFireTimer > pledgeMax)
        pledgeMax = timers->seaOfFireTimer;
    if ((statusMask & SIDE_STATUS_SWAMP) && timers->swampTimer > pledgeMax)
        pledgeMax = timers->swampTimer;
    outSide->pledgeTurns = ClampU8(pledgeMax);

    // Populate entry hazards when the battle struct hazard queue is initialized.
    if (gBattleStruct != NULL)
    {
        if (IsHazardOnSide(side, HAZARDS_SPIKES))
            outSide->spikesLayers = timers->spikesAmount;
        if (IsHazardOnSide(side, HAZARDS_TOXIC_SPIKES))
            outSide->toxicSpikesLayers = timers->toxicSpikesAmount;
        if (IsHazardOnSide(side, HAZARDS_STEALTH_ROCK))
            hazardFlags |= CUSTOM_MGBA_BATTLE_HAZARD_STEALTH_ROCK;
        if (IsHazardOnSide(side, HAZARDS_STICKY_WEB))
            hazardFlags |= CUSTOM_MGBA_BATTLE_HAZARD_STICKY_WEB;
        if (IsHazardOnSide(side, HAZARDS_STEELSURGE))
            hazardFlags |= CUSTOM_MGBA_BATTLE_HAZARD_STEELSURGE;
    }

    // Tally remaining alive party members for this side (with synthetic test fallback).
    if (side == B_SIDE_PLAYER)
    {
        CountTrainerPartyAlive(B_TRAINER_PLAYER, &alive, &total);
        if (HasAnyBattleFlags(BATTLE_TYPE_MULTI | BATTLE_TYPE_INGAME_PARTNER))
            CountTrainerPartyAlive(B_TRAINER_PARTNER, &alive, &total);
    }
    else
    {
        CountTrainerPartyAlive(B_TRAINER_OPPONENT_A, &alive, &total);
        if (HasAnyBattleFlags(BATTLE_TYPE_TWO_OPPONENTS | BATTLE_TYPE_MULTI))
            CountTrainerPartyAlive(B_TRAINER_OPPONENT_B, &alive, &total);
    }

    if (total == 0 && pkt != NULL)
    {
        u32 base = (side == B_SIDE_PLAYER) ? 0u : 2u;
        u32 i;
        for (i = 0; i < 2u; i++)
        {
            const struct CustomMgbaBattleMonView *mv = &pkt->battlers[base + i];
            if (mv->flags & CUSTOM_MGBA_BATTLE_MON_FLAG_PRESENT)
            {
                total++;
                if (mv->flags & CUSTOM_MGBA_BATTLE_MON_FLAG_ALIVE)
                    alive++;
            }
        }
    }

    if (total > 15u)
        total = 15u;
    if (alive > total)
        alive = total;
    outSide->hazardFlags = (u8)((hazardFlags & 0x0Fu) | ((total & 0x0Fu) << 4));
    outSide->alivePartyCount = (u8)alive;
}

static void PopulateOpponentPublicMemory(struct CustomMgbaBattleHudPacket *pkt, u8 oppIdx, enum BattlerId battler, bool32 illusionActive)
{
    const struct BattlePokemon *mon = &gBattleMons[battler];
    enum BattleTrainer trainer = GetBattlerTrainer(battler);
    enum PartySlot partySlot = gBattlerPartyIndexes[battler];
    u16 observedAbility = ABILITY_NONE;
    u16 mergedMoves[MAX_MON_MOVES] = {0};
    u32 i;

    // Never expose observed history while an opponent Illusion disguise is active.
    if (illusionActive || oppIdx >= 2u || battler >= MAX_BATTLERS_COUNT)
        return;

    // Open Team Sheet: opponent's ability and all 4 moves are public from Turn 1
    // (while still hiding disguised Illusion identity and EV/IV stats).
#if CUSTOM_COLOSSEUM
    if (CustomColosseum_IsActiveBattleOpenSheet() && !mon->volatiles.transformed)
    {
        observedAbility = (u16)((gBattleStruct != NULL) ? GetBattlerAbilityIgnoreMoldBreaker(battler) : mon->ability);
        pkt->oppKnownAbility[oppIdx] = observedAbility;
        for (i = 0; i < MAX_MON_MOVES; i++)
        {
            enum Move mv = mon->moves[i];
            pkt->oppKnownMoves[oppIdx][i] = (u16)mv;
            pkt->oppKnownMoveTypes[oppIdx][i] = (mv != MOVE_NONE) ? (u8)GetMoveType(mv) : (u8)TYPE_NONE;
        }
        return;
    }
#endif

    // Prefer active-slot observed ability; fall back to party-slot memory when not transformed/suppressed.
    if (sPublicLedger.activeAbility[battler] != ABILITY_NONE)
        observedAbility = sPublicLedger.activeAbility[battler];
    else if (!mon->volatiles.transformed
          && !mon->volatiles.gastroAcid
          && mon->volatiles.overwrittenAbility == ABILITY_NONE
          && trainer < MAX_BATTLE_TRAINERS
          && partySlot < PARTY_SIZE)
        observedAbility = sPublicLedger.partyAbility[trainer][partySlot];

    pkt->oppKnownAbility[oppIdx] = observedAbility;

    // Merge player-observed moves from active slot and (when untransformed) party-slot memory.
    for (i = 0; i < MAX_MON_MOVES; i++)
        AppendUniqueMove(mergedMoves, (enum Move)sPublicLedger.activeMoves[battler][i]);

    if (!mon->volatiles.transformed && trainer < MAX_BATTLE_TRAINERS && partySlot < PARTY_SIZE)
    {
        for (i = 0; i < MAX_MON_MOVES; i++)
            AppendUniqueMove(mergedMoves, (enum Move)sPublicLedger.partyMoves[trainer][partySlot][i]);
    }

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        pkt->oppKnownMoves[oppIdx][i] = mergedMoves[i];
        pkt->oppKnownMoveTypes[oppIdx][i] = (mergedMoves[i] != MOVE_NONE)
            ? (u8)GetMoveType((enum Move)mergedMoves[i])
            : (u8)TYPE_NONE;
    }
}

static void PopulateBattlerView(struct CustomMgbaBattleHudPacket *pkt, u8 slot, enum BattlerId battler)
{
    struct CustomMgbaBattleMonView *out = &pkt->battlers[slot];
    const struct BattlePokemon *mon = &gBattleMons[battler];
    bool32 isOpponent = (GetBattlerSide(battler) == B_SIDE_OPPONENT);
    bool32 illusionActive = FALSE;
    enum Species visualSpecies = mon->species;
    enum Gimmick activeGimmick = GIMMICK_NONE;
    enum Type types[3];
    enum TypeDisplayPolicy policy = TYPE_DISPLAY_PUBLIC;
    bool32 isShiny;
    u32 i;

    // Resolve Illusion disguise and active gimmick safely when gBattleStruct exists.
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

    // Populate common public identity, level, HP percent, and non-volatile status.
    out->species = (u16)visualSpecies;
    out->hpPercent = ComputeHpPercent(mon->hp, mon->maxHP);
    out->level = mon->level;
    out->status1Code = EncodeStatus1(mon->status1);
    out->activeGimmick = (u8)activeGimmick;

    // Resolve public visibility flags (never exposing opponent Illusion state).
    out->flags = CUSTOM_MGBA_BATTLE_MON_FLAG_PRESENT;
    if (IsBattlerAlive(battler))
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_ALIVE;
    if (isOpponent)
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_OPPONENT;
    if (slot == pkt->actingSlot)
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_ACTING;
    if (mon->volatiles.transformed)
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_TRANSFORMED;
    if (mon->volatiles.semiInvulnerable != STATE_NONE)
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_SEMI_INVULN;

    if (isOpponent && illusionActive)
        isShiny = GetMonData(gBattleStruct->illusion[battler].mon, MON_DATA_IS_SHINY);
    else if (mon->volatiles.transformed)
        isShiny = mon->volatiles.isTransformedMonShiny;
    else
        isShiny = mon->isShiny;
    if (isShiny)
        out->flags |= CUSTOM_MGBA_BATTLE_MON_FLAG_SHINY;

    // Resolve effective types while preventing Illusion/Arceus/Silvally leaks on opponents.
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
                types[2] = TYPE_MYSTERY;
            }
            else if (policy == TYPE_DISPLAY_BASE_ONLY)
            {
                types[0] = TYPE_NORMAL;
                types[1] = TYPE_NORMAL;
                types[2] = TYPE_MYSTERY;
            }
        }
    }

    out->type1 = (u8)types[0];
    out->type2 = (u8)types[1];
    out->type3 = (u8)types[2];
    out->typeDisplayPolicy = (u8)policy;

    // Populate stat stages in canonical UI order [Atk, Def, SpA, SpD, Spe, Acc, Eva].
    out->statStages[0] = RelativeStatStage(mon->statStages[STAT_ATK]);
    out->statStages[1] = RelativeStatStage(mon->statStages[STAT_DEF]);
    out->statStages[2] = RelativeStatStage(mon->statStages[STAT_SPATK]);
    out->statStages[3] = RelativeStatStage(mon->statStages[STAT_SPDEF]);
    out->statStages[4] = RelativeStatStage(mon->statStages[STAT_SPEED]);
    out->statStages[5] = RelativeStatStage(mon->statStages[STAT_ACC]);
    out->statStages[6] = RelativeStatStage(mon->statStages[STAT_EVASION]);

    // Populate public volatile bitflags and turn countdowns.
    out->volatileFlags = EncodePublicVolatiles(battler);
    out->perishTurns = mon->volatiles.perishSong ? (u8)mon->volatiles.perishSongTimer : 0u;
    out->tauntTurns = (u8)mon->volatiles.tauntTimer;
    out->encoreTurns = (u8)mon->volatiles.encoreTimer;
    if (gBattleStruct != NULL)
    {
        out->wishTurns = ClampU8(gBattleStruct->wish[battler].counter);
        out->futureSightTurns = ClampU8(gBattleStruct->futureSight[battler].counter);
    }

    // Disclose exact private fields ONLY for player-side battlers; redact opponents strictly.
    if (!isOpponent)
    {
        out->hp = mon->hp;
        out->maxHp = mon->maxHP;
        out->ability = (u16)((gBattleStruct != NULL) ? GetBattlerAbility(battler) : mon->ability);
        out->heldItem = (u16)mon->item;
#if CUSTOM_COLOSSEUM
        out->teraType = (u8)((gBattleStruct != NULL && CustomColosseum_IsGimmickAllowed(GIMMICK_TERA))
            ? GetBattlerTeraType(battler)
            : TYPE_NONE);
#else
        out->teraType = (u8)((gBattleStruct != NULL) ? GetBattlerTeraType(battler) : TYPE_NONE);
#endif

        for (i = 0; i < MAX_MON_MOVES; i++)
        {
            enum Move move = mon->moves[i];
            out->moves[i] = (u16)move;
            out->movePp[i] = mon->pp[i];
            if (slot < 2u && move != MOVE_NONE)
            {
                pkt->playerMoveMaxPp[slot][i] = CalculatePPWithBonus(move, mon->ppBonuses, i);
                pkt->playerMoveTypes[slot][i] = (u8)GetMoveType(move);
                pkt->playerMovePower[slot][i] = (u16)GetMovePower(move);
                pkt->playerMoveCategory[slot][i] = (u8)GetMoveCategory(move);
            }
        }
    }
    else
    {
        bool32 openSheet = FALSE;
#if CUSTOM_COLOSSEUM
        openSheet = CustomColosseum_IsActiveBattleOpenSheet();
#endif
        out->hp = 0;
        out->maxHp = 0;
        out->ability = 0;
        out->heldItem = (openSheet && !illusionActive) ? (u16)mon->item : 0u;
        for (i = 0; i < MAX_MON_MOVES; i++)
        {
            out->moves[i] = 0;
            out->movePp[i] = 0;
        }
        if ((activeGimmick == GIMMICK_TERA || (openSheet && !illusionActive && CustomColosseum_IsGimmickAllowed(GIMMICK_TERA)))
         && gBattleStruct != NULL)
            out->teraType = (u8)GetBattlerTeraType(battler);
        else
            out->teraType = (u8)TYPE_NONE;

        if (slot >= 2u && slot < 4u)
            PopulateOpponentPublicMemory(pkt, (u8)(slot - 2u), battler, illusionActive);
    }
}

static bool32 IsSlotPresentNow(u8 slot)
{
    bool32 isDoubles = IsDoubleBattle();
    return TryResolveSlotBattler(slot, isDoubles, NULL);
}

static u8 FindFirstPresentSlot(void)
{
    u8 slot;

    // Return the lowest occupied HPT5 slot index, defaulting to 0.
    for (slot = 0; slot < 4u; slot++)
    {
        if (IsSlotPresentNow(slot))
            return slot;
    }
    return 0;
}

static u8 MoveFocusAcrossSides(u8 curSlot)
{
    // In Doubles, HPT5 renders Screen-Left Opponent (slot 3) on top and Screen-Right (slot 2)
    // on bottom so top-row [0 <-> 3] and bottom-row [1 <-> 2] align horizontally across columns.
    u8 mirror = IsDoubleBattle() ? (curSlot ^ 3u) : (curSlot ^ 2u);
    u8 alt = mirror ^ 1u;

    // Prefer the aligned visual row on the opposite side; fall back to the partner slot.
    if (IsSlotPresentNow(mirror))
        return mirror;
    if (IsSlotPresentNow(alt))
        return alt;
    return curSlot;
}

static u8 MoveFocusWithinSideOrFlip(u8 curSlot)
{
    u8 partner = curSlot ^ 1u;

    // In Doubles toggle between Left/Right allies; in Singles jump across to the opponent.
    if (IsSlotPresentNow(partner))
        return partner;
    return MoveFocusAcrossSides(curSlot);
}

/*
 * Steps focus along the horizontal 4-slot quick bar on HPT5 Page 0 (`FIELD`),
 * wrapping cleanly across present battlers in left-to-right order [0, 1, 2, 3].
 */
static u8 MoveFocusHorizontalLinear(u8 curSlot, bool32 forward)
{
    u32 step;

    for (step = 1u; step <= 4u; step++)
    {
        u8 cand = forward
            ? (u8)((curSlot + step) & 3u)
            : (u8)((curSlot + 4u - step) & 3u);
        if (IsSlotPresentNow(cand))
            return cand;
    }
    return curSlot;
}

void CustomBattleHud_Reset(void)
{
    bool32 wasOpen = sBattleHud.isOpen;
    bool32 hadLive = sLiveCache.hasPublished && sLiveCache.active;

    // Clear HUD state, player-observed opponent ledger, and live badge cache.
    memset(&sBattleHud, 0, sizeof(sBattleHud));
    sBattleHud.actingSlot = 0xFFu;
    memset(&sPublicLedger, 0, sizeof(sPublicLedger));
    memset(&sLiveCache, 0, sizeof(sLiveCache));

    // Notify host to drop active HPT5 overlay or HPT6 live badges cleanly.
    if (wasOpen)
        CustomMgbaExt_HideOverlay();
    if (hadLive && CustomMgbaExt_Probe())
    {
        struct CustomMgbaBattleLivePacket emptyLive;
        memset(&emptyLive, 0, sizeof(emptyLive));
        CustomMgbaExt_PublishBattleLive(&emptyLive);
    }
}

bool32 CustomBattleHud_IsOpen(void)
{
    // Return live active flag for controller gating and tests.
    return sBattleHud.isOpen;
}

void CustomBattleHud_RecordPublicMove(enum BattlerId battler, enum Move move)
{
    enum BattleTrainer trainer;
    enum PartySlot partySlot;

    // Validate bounds and ignore empty moves or Illusion-disguised opponents.
    if (battler >= MAX_BATTLERS_COUNT || move == MOVE_NONE || move >= MOVES_COUNT_ALL)
        return;
    if (IsOpponentIllusionActive(battler))
        return;

    // Record on active slot and (when untransformed) persist on backing party slot.
    AppendUniqueMove(sPublicLedger.activeMoves[battler], move);
#if CUSTOM_MGBA_EXT
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_MOVE_USED, battler, gBattlerPartyIndexes[battler], move, 0u, 0u);
#endif
    if (!gBattleMons[battler].volatiles.transformed)
    {
        trainer = GetBattlerTrainer(battler);
        partySlot = gBattlerPartyIndexes[battler];
        if (trainer < MAX_BATTLE_TRAINERS && partySlot < PARTY_SIZE)
            AppendUniqueMove(sPublicLedger.partyMoves[trainer][partySlot], move);
    }
}

void CustomBattleHud_RecordPublicAbility(enum BattlerId battler, enum Ability ability)
{
    enum BattleTrainer trainer;
    enum PartySlot partySlot;

    // Validate bounds and ignore empty abilities or Illusion-disguised opponents.
    if (battler >= MAX_BATTLERS_COUNT || ability == ABILITY_NONE || ability >= ABILITIES_COUNT)
        return;
    if (IsOpponentIllusionActive(battler))
        return;

    // Record on active slot and (when unaltered) persist on backing party slot.
    sPublicLedger.activeAbility[battler] = (u16)ability;
    if (!gBattleMons[battler].volatiles.transformed
     && !gBattleMons[battler].volatiles.gastroAcid
     && gBattleMons[battler].volatiles.overwrittenAbility == ABILITY_NONE)
    {
        trainer = GetBattlerTrainer(battler);
        partySlot = gBattlerPartyIndexes[battler];
        if (trainer < MAX_BATTLE_TRAINERS && partySlot < PARTY_SIZE)
            sPublicLedger.partyAbility[trainer][partySlot] = (u16)ability;
    }
}

void CustomBattleHud_ClearActiveAbility(enum BattlerId battler)
{
    // Reset per-field-slot observed ability and active move scratchpad on switch.
    if (battler >= MAX_BATTLERS_COUNT)
        return;
    sPublicLedger.activeAbility[battler] = ABILITY_NONE;
    memset(sPublicLedger.activeMoves[battler], 0, sizeof(sPublicLedger.activeMoves[battler]));
}

void CustomBattleHud_Open(enum BattlerId actingBattler, u16 rawVkeys)
{
    u8 actingSlot = 0xFFu;

    // Resolve acting battler's display slot if valid.
    if (actingBattler < gBattlersCount && actingBattler < MAX_BATTLERS_COUNT)
        actingSlot = PositionToSlot(GetBattlerPosition(actingBattler));

    // Activate HUD focused on the acting battler (falling back to first present slot).
    sBattleHud.isOpen = TRUE;
    sBattleHud.returnToFieldOnB = FALSE;
    sBattleHud.actingSlot = actingSlot;
    sBattleHud.focusSlot = (actingSlot < 4u && IsSlotPresentNow(actingSlot))
        ? actingSlot
        : FindFirstPresentSlot();
    sBattleHud.prevVkeys = rawVkeys;

    // Publish initial live battle snapshot to mGBA host.
    CustomBattleHud_Publish();
}

void CustomBattleHud_OpenOnPage(enum BattlerId actingBattler, u16 rawVkeys, u8 page)
{
    // Pin requested page before opening directly (e.g. Action Select [L] -> Battler Detail).
    if (page < CUSTOM_MGBA_BATTLE_HUD_PAGE_COUNT)
        sBattleHud.activePage = page;
    CustomBattleHud_Open(actingBattler, rawVkeys);
}

/*
 * Serializes the live HPT5 Battle Field HUD state and active balance mode mask
 * into a 464-byte host packet with fair-play opponent redaction.
 *
 * Params:
 *   outPkt - Destination buffer; no-op when NULL.
 * Preconditions:
 *   Active battle globals and SaveBlock3 pointers are initialized.
 * Postconditions:
 *   outPkt is zero-filled before populating header, field timers, battlers,
 *   public type matchups, side states, and balanceModeMask.
 */
void CustomBattleHud_BuildPacket(struct CustomMgbaBattleHudPacket *outPkt)
{
    bool32 isDoubles;
    enum BattleWeather weather;
    u8 slot;
    u32 m;

    // Guard against NULL destination buffer.
    if (outPkt == NULL)
        return;

    // Zero packet and populate versioned HPT5 header and battle format metadata.
    memset(outPkt, 0, sizeof(*outPkt));
    isDoubles = IsDoubleBattle();
    outPkt->magic = CUSTOM_MGBA_EXT_BATTLE_HUD_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_BATTLE_HUD_V1;
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#endif
    outPkt->turnNumber = (u16)gBattleResults.battleTurnCounter + 1u;
    outPkt->isDoubles = isDoubles ? 1u : 0u;
    outPkt->actingSlot = sBattleHud.actingSlot;
    outPkt->activePage = (sBattleHud.activePage < CUSTOM_MGBA_BATTLE_HUD_PAGE_COUNT)
        ? sBattleHud.activePage
        : (u8)CUSTOM_MGBA_BATTLE_HUD_PAGE_FIELD;

    // Ensure focusSlot points at an occupied battler whenever one exists.
    if (sBattleHud.focusSlot < 4u && IsSlotPresentNow(sBattleHud.focusSlot))
        outPkt->focusSlot = sBattleHud.focusSlot;
    else
        outPkt->focusSlot = FindFirstPresentSlot();

    // Populate global weather with opponent Rock anti-leak masking.
    weather = GetBattleWeather(gBattleWeather);
    outPkt->weather = (u8)weather;
    if (weather != BATTLE_WEATHER_NONE)
    {
        if (gBattleStruct != NULL && gBattleStruct->weatherDuration > 0)
        {
            MaskExtendedDuration(
                (enum BattleSide)gBattleStruct->weatherSide,
                gBattleStruct->weatherDuration,
                gBattleStruct->weatherDurationTotal,
                5u,
                &outPkt->weatherTurns,
                &outPkt->weatherTotal);
        }
        else
        {
            outPkt->fieldFlags |= CUSTOM_MGBA_BATTLE_FIELD_WEATHER_PERM;
        }
    }

    // Populate global terrain with opponent Terrain Extender anti-leak masking.
    if (gFieldTimers.terrain != B_TERRAIN_NONE && gFieldTimers.terrain < B_TERRAIN_COUNT)
    {
        outPkt->terrain = (u8)gFieldTimers.terrain;
        if (gFieldTimers.terrainTimer > 0)
        {
            MaskExtendedDuration(
                (enum BattleSide)gFieldTimers.terrainSide,
                gFieldTimers.terrainTimer,
                gFieldTimers.terrainTimerTotal,
                5u,
                &outPkt->terrainTurns,
                &outPkt->terrainTotal);
        }
        else
        {
            outPkt->fieldFlags |= CUSTOM_MGBA_BATTLE_FIELD_TERRAIN_PERM;
        }
    }

    // Populate global rooms, gravity, sports, Fairy Lock, Ion Deluge, and Neutralizing Gas.
    if (gFieldStatuses & STATUS_FIELD_TRICK_ROOM)
    {
        outPkt->trickRoomTurns = gFieldTimers.trickRoomTimer;
        if (outPkt->trickRoomTurns == 0)
            outPkt->fieldFlags |= CUSTOM_MGBA_BATTLE_FIELD_TRICK_ROOM_PERM;
    }
    if (gFieldStatuses & STATUS_FIELD_GRAVITY)
    {
        outPkt->gravityTurns = gFieldTimers.gravityTimer;
        if (outPkt->gravityTurns == 0)
            outPkt->fieldFlags |= CUSTOM_MGBA_BATTLE_FIELD_GRAVITY_PERM;
    }
    if (gFieldStatuses & STATUS_FIELD_MAGIC_ROOM)
    {
        outPkt->magicRoomTurns = gFieldTimers.magicRoomTimer;
        if (outPkt->magicRoomTurns == 0)
            outPkt->fieldFlags |= CUSTOM_MGBA_BATTLE_FIELD_MAGIC_ROOM_PERM;
    }
    if (gFieldStatuses & STATUS_FIELD_WONDER_ROOM)
    {
        outPkt->wonderRoomTurns = gFieldTimers.wonderRoomTimer;
        if (outPkt->wonderRoomTurns == 0)
            outPkt->fieldFlags |= CUSTOM_MGBA_BATTLE_FIELD_WONDER_ROOM_PERM;
    }
    if (gFieldStatuses & STATUS_FIELD_MUDSPORT)
        outPkt->mudSportTurns = gFieldTimers.mudSportTimer;
    if (gFieldStatuses & STATUS_FIELD_WATERSPORT)
        outPkt->waterSportTurns = gFieldTimers.waterSportTimer;
    if (gFieldStatuses & STATUS_FIELD_FAIRY_LOCK)
        outPkt->fairyLockTurns = gFieldTimers.fairyLockTimer;
    if (gFieldStatuses & STATUS_FIELD_ION_DELUGE)
        outPkt->fieldFlags |= CUSTOM_MGBA_BATTLE_FIELD_ION_DELUGE;
    if (gBattleStruct != NULL && IsNeutralizingGasOnField())
        outPkt->fieldFlags |= CUSTOM_MGBA_BATTLE_FIELD_NEUTRALIZING_GAS;

    // Populate active battlers before side summaries and public type matchups.
    for (slot = 0; slot < 4u; slot++)
    {
        enum BattlerId battler = B_BATTLER_0;
        if (TryResolveSlotBattler(slot, isDoubles, &battler))
        {
            PopulateBattlerView(outPkt, slot, battler);
#if CUSTOM_PASSIVE_ABILITY
            outPkt->battlerPassiveAbilities[slot] = (u16)CustomPassive_GetPublicBattlerPassive(battler);
            if (CustomPassive_IsEnabled())
            {
                outPkt->passiveEligibleMask |= CUSTOM_MGBA_PASSIVE_ELIG_VALID;
                if (CustomPassive_IsBattlerPassiveEligible(battler))
                    outPkt->passiveEligibleMask |= (u8)(1u << slot);
            }
#endif
        }
    }

    // Compute public matchups for player moves using the unified fair-play engine.
    {
        enum BattlerId opp0Battler = B_BATTLER_0;
        enum BattlerId opp1Battler = B_BATTLER_0;
        bool32 hasOpp0 = TryResolveSlotBattler(2u, isDoubles, &opp0Battler);
        bool32 hasOpp1 = isDoubles && TryResolveSlotBattler(3u, isDoubles, &opp1Battler);
        bool32 opp0Hidden = (outPkt->battlers[2].typeDisplayPolicy != TYPE_DISPLAY_PUBLIC);
        bool32 opp1Hidden = (outPkt->battlers[3].typeDisplayPolicy != TYPE_DISPLAY_PUBLIC);

        for (slot = 0; slot < 2u; slot++)
        {
            enum BattlerId atkBattler = B_BATTLER_0;
            if ((outPkt->battlers[slot].flags & CUSTOM_MGBA_BATTLE_MON_FLAG_PRESENT) == 0)
                continue;
            if (!TryResolveSlotBattler(slot, isDoubles, &atkBattler))
                continue;
            for (m = 0; m < MAX_MON_MOVES; m++)
            {
                enum Move move = (enum Move)outPkt->battlers[slot].moves[m];
                enum Type mvType = (enum Type)outPkt->playerMoveTypes[slot][m];
                u8 eff0 = hasOpp0
                    ? (u8)CustomBattleHud_ComputePublicMoveEff(atkBattler, opp0Battler, move, mvType, opp0Hidden)
                    : (u8)CUSTOM_MGBA_EFF_NONE;
                u8 eff1 = hasOpp1
                    ? (u8)CustomBattleHud_ComputePublicMoveEff(atkBattler, opp1Battler, move, mvType, opp1Hidden)
                    : (u8)CUSTOM_MGBA_EFF_NONE;
                outPkt->playerMoveEffVsOpp[slot][m] = (u8)((eff0 & 0x0Fu) | ((eff1 & 0x0Fu) << 4));
            }
        }
    }

    // Populate per-side screens, Tailwind, pledges, hazards, and remaining party counts.
    PopulateSideState(&outPkt->sides[B_SIDE_PLAYER], B_SIDE_PLAYER, outPkt);
    PopulateSideState(&outPkt->sides[B_SIDE_OPPONENT], B_SIDE_OPPONENT, outPkt);
}

void CustomBattleHud_Publish(void)
{
    struct CustomMgbaBattleHudPacket pkt;

    // Build fresh live battle snapshot and ring the HPT5 host doorbell.
    CustomBattleHud_BuildPacket(&pkt);
    CustomMgbaExt_PublishBattleHud(&pkt);
}

void CustomBattleHud_BuildLivePacket(struct CustomMgbaBattleLivePacket *outPkt)
{
    bool32 isDoubles;
    u8 k;

    // Guard against NULL destination buffer.
    if (outPkt == NULL)
        return;

    // Zero packet and stamp HPT6 header invariants.
    memset(outPkt, 0, sizeof(*outPkt));
    isDoubles = IsDoubleBattle();
    outPkt->magic = CUSTOM_MGBA_EXT_BATTLE_LIVE_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_BATTLE_LIVE_V1;
    outPkt->isDoubles = isDoubles ? 1u : 0u;

    // Show live Doubles % badges only on settled, unobscured battle frames.
    if (!isDoubles
     || !gMain.inBattle
     || gMain.callback2 != BattleMainCB2
     || gPaletteFade.active
     || gDoingBattleAnim
     || sBattleHud.isOpen
     || gBattleStruct == NULL
     || gBattleSpritesDataPtr == NULL
     || gBattleSpritesDataPtr->battlerData == NULL
     || HasAnyBattleFlags(BATTLE_TYPE_SAFARI | BATTLE_TYPE_CATCH_TUTORIAL | BATTLE_TYPE_POKEDUDE))
    {
        return;
    }

    // Populate visible opponent healthbox badges using live sprite coordinates.
    for (k = 0; k < 2u; k++)
    {
        enum BattlerId battler = B_BATTLER_0;
        u8 hbId;
        s16 sx;
        s16 sy;

        if (!TryResolveSlotBattler((u8)(2u + k), TRUE, &battler))
            continue;
        if (gBattleSpritesDataPtr->battlerData[battler].hpNumbersNoBars)
            continue;

        hbId = gHealthboxSpriteIds[battler];
        if (hbId >= MAX_SPRITES || !gSprites[hbId].inUse || gSprites[hbId].invisible)
            continue;
        if (gSprites[hbId].callback != SpriteCallbackDummy)
            continue;

        sx = (s16)(gSprites[hbId].x + gSprites[hbId].x2);
        sy = (s16)(gSprites[hbId].y + gSprites[hbId].y2);
        if (sx <= 0 || sx >= DISPLAY_WIDTH || sy <= 0 || sy >= DISPLAY_HEIGHT)
            continue;

        outPkt->oppBadges[k].visible = 1u;
        outPkt->oppBadges[k].hpPercent = ComputeHpPercent(gBattleMons[battler].hp, gBattleMons[battler].maxHP);
        outPkt->oppBadges[k].gbaX = sx;
        outPkt->oppBadges[k].gbaY = sy;
        outPkt->active = 1u;
    }
}

void CustomBattleHud_SyncLiveOverlay(void)
{
    struct CustomMgbaBattleLivePacket pkt;

    // Bypass completely on stock mGBA / real GBA hardware.
    if (!CustomMgbaExt_Probe())
        return;

    CustomBattleHud_BuildLivePacket(&pkt);

    // Publish only when badge visibility, percentage, or coordinates changed.
    if (sLiveCache.hasPublished
     && sLiveCache.active == pkt.active
     && sLiveCache.isDoubles == pkt.isDoubles
     && memcmp(sLiveCache.oppBadges, pkt.oppBadges, sizeof(pkt.oppBadges)) == 0)
    {
        return;
    }

    sLiveCache.hasPublished = TRUE;
    sLiveCache.active = pkt.active;
    sLiveCache.isDoubles = pkt.isDoubles;
    memcpy(sLiveCache.oppBadges, pkt.oppBadges, sizeof(pkt.oppBadges));
    CustomMgbaExt_PublishBattleLive(&pkt);
}

bool32 CustomBattleHud_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newVkeys = (u16)(vkeys & ~sBattleHud.prevVkeys);
    u8 nextFocus;
    u8 nextPage;

    // Latch virtual-key edges unconditionally so held keys never double-fire.
    sBattleHud.prevVkeys = vkeys;

    // Ignore input when HUD is not currently open.
    if (!sBattleHud.isOpen)
        return FALSE;

    // Dismiss immediately on [ZL] toggle from either page.
    if (newVkeys & CUSTOM_MGBA_VKEY_ZL)
    {
        sBattleHud.isOpen = FALSE;
        sBattleHud.returnToFieldOnB = FALSE;
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    // [B] returns to Page 0 when drilled down via [A] from Page 0; otherwise closes HPT5.
    if (newKeys & B_BUTTON)
    {
        if (sBattleHud.activePage == CUSTOM_MGBA_BATTLE_HUD_PAGE_DETAIL && sBattleHud.returnToFieldOnB)
        {
            sBattleHud.activePage = CUSTOM_MGBA_BATTLE_HUD_PAGE_FIELD;
            sBattleHud.returnToFieldOnB = FALSE;
            CustomBattleHud_Publish();
            return TRUE;
        }
        sBattleHud.isOpen = FALSE;
        sBattleHud.returnToFieldOnB = FALSE;
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    // [L]/[R] switch overlay page; on Page 0, [A] drills into Page 1 on the focused battler.
    nextFocus = sBattleHud.focusSlot;
    nextPage = sBattleHud.activePage;
    if (newKeys & L_BUTTON)
    {
        nextPage = (u8)((nextPage + CUSTOM_MGBA_BATTLE_HUD_PAGE_COUNT - 1u) % CUSTOM_MGBA_BATTLE_HUD_PAGE_COUNT);
        sBattleHud.returnToFieldOnB = FALSE;
    }
    else if (newKeys & R_BUTTON)
    {
        nextPage = (u8)((nextPage + 1u) % CUSTOM_MGBA_BATTLE_HUD_PAGE_COUNT);
        sBattleHud.returnToFieldOnB = FALSE;
    }
    else if ((newKeys & A_BUTTON) && sBattleHud.activePage == CUSTOM_MGBA_BATTLE_HUD_PAGE_FIELD)
    {
        nextPage = CUSTOM_MGBA_BATTLE_HUD_PAGE_DETAIL;
        sBattleHud.returnToFieldOnB = TRUE;
    }
    else if (sBattleHud.activePage == CUSTOM_MGBA_BATTLE_HUD_PAGE_FIELD)
    {
        // Page 0 displays active battlers in a horizontal 4-slot strip [0, 1, 2, 3].
        if (newKeys & DPAD_RIGHT)
            nextFocus = MoveFocusHorizontalLinear(sBattleHud.focusSlot, TRUE);
        else if (newKeys & DPAD_LEFT)
            nextFocus = MoveFocusHorizontalLinear(sBattleHud.focusSlot, FALSE);
        else if (newKeys & (DPAD_UP | DPAD_DOWN))
            nextFocus = MoveFocusWithinSideOrFlip(sBattleHud.focusSlot);
    }
    else
    {
        // Page 1 displays battlers in a 2x2 grid (Left: Player 0/1, Right: Opponent 3/2).
        if (newKeys & (DPAD_LEFT | DPAD_RIGHT))
            nextFocus = MoveFocusAcrossSides(sBattleHud.focusSlot);
        else if (newKeys & (DPAD_UP | DPAD_DOWN))
            nextFocus = MoveFocusWithinSideOrFlip(sBattleHud.focusSlot);
    }

    if (nextFocus != sBattleHud.focusSlot || nextPage != sBattleHud.activePage)
    {
        sBattleHud.focusSlot = nextFocus;
        sBattleHud.activePage = nextPage;
        CustomBattleHud_Publish();
    }

    // Remain open while inspecting battle field state.
    return TRUE;
}

bool32 CustomBattleHud_TryHandleBattleInput(enum BattlerId battler)
{
    u16 rawVkeys;

    // Bypass completely on stock mGBA / real GBA hardware.
    if (!CustomMgbaExt_Probe())
        return FALSE;

    // Skip special scripted / non-standard battles and uninitialized battle state.
    if (gBattleStruct == NULL
     || HasAnyBattleFlags(BATTLE_TYPE_SAFARI | BATTLE_TYPE_CATCH_TUTORIAL | BATTLE_TYPE_POKEDUDE | BATTLE_TYPE_RECORDED))
        return FALSE;

    rawVkeys = CustomMgbaExt_ReadVirtualKeys();

#if CUSTOM_POKEDEX_HD_UI && CUSTOM_PARTY_HD_UI
    // When BATTLE_RESTRICTED HPTK Pokedex is open directly from battle ([ZR]), consume all inputs until closed.
    if (CustomPokedexUi_IsOpen())
    {
        if (gPaletteFade.active || !IsBattlerAlive(battler))
        {
            CustomPokedexUi_CloseImmediate();
            CustomMgbaExt_HideOverlay();
            sBattleHud.prevVkeys = rawVkeys;
            return FALSE;
        }
        CustomPokedexUi_StepLiveFrame(gMain.newKeys, gMain.heldKeys, rawVkeys);
        sBattleHud.prevVkeys = rawVkeys;
        if (!CustomPokedexUi_IsOpen())
            CustomMgbaExt_HideOverlay();
        return TRUE;
    }
#endif

    // When closed, listen for rising-edge [ZL] (Field HUD) or [ZR] (Direct Battle Pokedex).
    if (!sBattleHud.isOpen)
    {
        u16 newVkeys = (u16)(rawVkeys & ~sBattleHud.prevVkeys);
        sBattleHud.prevVkeys = rawVkeys;

        if ((newVkeys & CUSTOM_MGBA_VKEY_ZL)
         && !gPaletteFade.active
         && !gBattleStruct->ackBallUseBtn
         && !gBattleStruct->descriptionSubmenu
#if CUSTOM_BATTLE_HD_UI
         && !CustomBattleUi_IsSurrenderDialogOpen()
#endif
         )
        {
            CustomBattleHud_Open(battler, rawVkeys);
            PlaySE(SE_SELECT);
            return TRUE;
        }
#if CUSTOM_POKEDEX_HD_UI && CUSTOM_PARTY_HD_UI
        if ((newVkeys & (CUSTOM_MGBA_VKEY_ZR | CUSTOM_MGBA_VKEY_POKEDEX))
         && !gPaletteFade.active
         && !gBattleStruct->ackBallUseBtn
         && !gBattleStruct->descriptionSubmenu
#if CUSTOM_BATTLE_HD_UI
         && !CustomBattleUi_IsSurrenderDialogOpen()
#endif
         )
        {
            u8 focusSlot = (battler < MAX_BATTLERS_COUNT) ? gBattlerPartyIndexes[battler] : 0xFFu;
            if (CustomPartyUi_OpenBattlePokedex(rawVkeys, focusSlot))
                return TRUE;
        }
#endif
        return FALSE;
    }

    // Auto-close safely if battle fades out or the acting battler is no longer alive.
    if (gPaletteFade.active || !IsBattlerAlive(battler))
    {
        CustomBattleHud_Reset();
        return FALSE;
    }

    // Consume all battle controller inputs while open and on the closing frame.
    {
        u8 prevFocus = sBattleHud.focusSlot;
        u8 prevPage = sBattleHud.activePage;
        bool32 stillOpen;

        sBattleHud.actingSlot = PositionToSlot(GetBattlerPosition(battler));
        stillOpen = CustomBattleHud_StepInput(gMain.newKeys, rawVkeys);
        if (!stillOpen || sBattleHud.focusSlot != prevFocus || sBattleHud.activePage != prevPage)
            PlaySE(SE_SELECT);
    }

    return TRUE;
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
