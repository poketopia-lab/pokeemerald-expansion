#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_terastal.h"
#include "main.h"
#include "move.h"
#include "palette.h"
#include "pokemon.h"
#include "sound.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/battle_hud.h"

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD

struct CustomBattleHudState
{
    bool8 isOpen;
    u8 focusSlot;
    u8 actingSlot;
    u16 prevVkeys;
};

static EWRAM_DATA struct CustomBattleHudState sBattleHud = {0};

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
        types[0] = gSpeciesInfo[visualSpecies].types[0];
        types[1] = gSpeciesInfo[visualSpecies].types[1];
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
        out->teraType = (u8)((gBattleStruct != NULL) ? GetBattlerTeraType(battler) : TYPE_NONE);

        for (i = 0; i < MAX_MON_MOVES; i++)
        {
            enum Move move = mon->moves[i];
            out->moves[i] = (u16)move;
            out->movePp[i] = mon->pp[i];
            if (slot < 2u && move != MOVE_NONE)
            {
                pkt->playerMoveMaxPp[slot][i] = CalculatePPWithBonus(move, mon->ppBonuses, i);
                pkt->playerMoveTypes[slot][i] = (u8)GetMoveType(move);
            }
        }
    }
    else
    {
        out->hp = 0;
        out->maxHp = 0;
        out->ability = 0;
        out->heldItem = 0;
        for (i = 0; i < MAX_MON_MOVES; i++)
        {
            out->moves[i] = 0;
            out->movePp[i] = 0;
        }
        out->teraType = (activeGimmick == GIMMICK_TERA && gBattleStruct != NULL)
            ? (u8)GetBattlerTeraType(battler)
            : (u8)TYPE_NONE;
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
    u8 mirror = curSlot ^ 2u;
    u8 alt = mirror ^ 1u;

    // Prefer the aligned flank on the opposite side; fall back to the partner flank.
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

static u8 CycleFocusSlot(u8 curSlot, s32 delta)
{
    u32 step;
    u8 next = curSlot;

    // Advance modulo 4 until hitting an occupied battler slot.
    for (step = 0; step < 4u; step++)
    {
        next = (u8)((next + (u8)(4 + delta)) & 3u);
        if (IsSlotPresentNow(next))
            return next;
    }
    return curSlot;
}

void CustomBattleHud_Reset(void)
{
    bool32 wasOpen = sBattleHud.isOpen;

    // Clear state first so re-entrant callers observe the HUD as closed.
    memset(&sBattleHud, 0, sizeof(sBattleHud));
    sBattleHud.actingSlot = 0xFFu;

    // Notify host to drop the HPT5 overlay if it was currently displayed.
    if (wasOpen)
        CustomMgbaExt_HideOverlay();
}

bool32 CustomBattleHud_IsOpen(void)
{
    // Return live active flag for controller gating and tests.
    return sBattleHud.isOpen;
}

void CustomBattleHud_Open(enum BattlerId actingBattler, u16 rawVkeys)
{
    u8 actingSlot = 0xFFu;

    // Resolve acting battler's display slot if valid.
    if (actingBattler < gBattlersCount && actingBattler < MAX_BATTLERS_COUNT)
        actingSlot = PositionToSlot(GetBattlerPosition(actingBattler));

    // Activate HUD focused on the acting battler (falling back to first present slot).
    sBattleHud.isOpen = TRUE;
    sBattleHud.actingSlot = actingSlot;
    sBattleHud.focusSlot = (actingSlot < 4u && IsSlotPresentNow(actingSlot))
        ? actingSlot
        : FindFirstPresentSlot();
    sBattleHud.prevVkeys = rawVkeys;

    // Publish initial live battle snapshot to mGBA host.
    CustomBattleHud_Publish();
}

void CustomBattleHud_BuildPacket(struct CustomMgbaBattleHudPacket *outPkt)
{
    bool32 isDoubles;
    enum BattleWeather weather;
    u8 slot;

    // Guard against NULL destination buffer.
    if (outPkt == NULL)
        return;

    // Zero packet and populate versioned HPT5 header and battle format metadata.
    memset(outPkt, 0, sizeof(*outPkt));
    isDoubles = IsDoubleBattle();
    outPkt->magic = CUSTOM_MGBA_EXT_BATTLE_HUD_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_BATTLE_HUD_V1;
    outPkt->turnNumber = (u16)gBattleResults.battleTurnCounter + 1u;
    outPkt->isDoubles = isDoubles ? 1u : 0u;
    outPkt->actingSlot = sBattleHud.actingSlot;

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

    // Populate active battlers before side summaries so fallback alive counts see them.
    for (slot = 0; slot < 4u; slot++)
    {
        enum BattlerId battler = B_BATTLER_0;
        if (TryResolveSlotBattler(slot, isDoubles, &battler))
            PopulateBattlerView(outPkt, slot, battler);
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

bool32 CustomBattleHud_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newVkeys = (u16)(vkeys & ~sBattleHud.prevVkeys);
    u8 nextFocus;

    // Latch virtual-key edges unconditionally so held keys never double-fire.
    sBattleHud.prevVkeys = vkeys;

    // Ignore input when HUD is not currently open.
    if (!sBattleHud.isOpen)
        return FALSE;

    // Dismiss on B button or [ZL] toggle and restore native GBA battle video.
    if ((newKeys & B_BUTTON) || (newVkeys & CUSTOM_MGBA_VKEY_ZL))
    {
        sBattleHud.isOpen = FALSE;
        CustomMgbaExt_HideOverlay();
        return FALSE;
    }

    // Move battler focus across sides (Left/Right), allies (Up/Down), or cyclically (L/R).
    nextFocus = sBattleHud.focusSlot;
    if (newKeys & (DPAD_LEFT | DPAD_RIGHT))
        nextFocus = MoveFocusAcrossSides(sBattleHud.focusSlot);
    else if (newKeys & (DPAD_UP | DPAD_DOWN))
        nextFocus = MoveFocusWithinSideOrFlip(sBattleHud.focusSlot);
    else if (newKeys & L_BUTTON)
        nextFocus = CycleFocusSlot(sBattleHud.focusSlot, -1);
    else if (newKeys & R_BUTTON)
        nextFocus = CycleFocusSlot(sBattleHud.focusSlot, 1);

    if (nextFocus != sBattleHud.focusSlot)
    {
        sBattleHud.focusSlot = nextFocus;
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

    // When closed, listen only for a clean rising-edge [ZL] outside popups/fades.
    if (!sBattleHud.isOpen)
    {
        u16 newVkeys = (u16)(rawVkeys & ~sBattleHud.prevVkeys);
        sBattleHud.prevVkeys = rawVkeys;

        if ((newVkeys & CUSTOM_MGBA_VKEY_ZL)
         && !gPaletteFade.active
         && !gBattleStruct->ackBallUseBtn
         && !gBattleStruct->descriptionSubmenu)
        {
            CustomBattleHud_Open(battler, rawVkeys);
            PlaySE(SE_SELECT);
            return TRUE;
        }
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
        bool32 stillOpen;

        sBattleHud.actingSlot = PositionToSlot(GetBattlerPosition(battler));
        stillOpen = CustomBattleHud_StepInput(gMain.newKeys, rawVkeys);
        if (!stillOpen || sBattleHud.focusSlot != prevFocus)
            PlaySE(SE_SELECT);
    }

    return TRUE;
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
