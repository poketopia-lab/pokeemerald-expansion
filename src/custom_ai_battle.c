#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "battle_ai_switch.h"
#include "battle_ai_util.h"
#include "battle_controllers.h"
#include "battle_gimmick.h"
#include "battle_terastal.h"
#include "battle_util.h"
#include "data.h"
#include "item.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/battle_ai.h"
#include "constants/battle_move_effects.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/ai_battle.h"
#include "custom/ai_team_select.h"
#include "custom/mgba_ext.h"

#define DOUBLES_SWITCH_MAX_FOE_PCT_CAP      200u
#define DOUBLES_SWITCH_FAST_OHKO_PCT        95u
#define DOUBLES_SWITCH_FAST_2HKO_PCT        48u
#define DOUBLES_SWITCH_FAST_OHKO_SAFE_PCT   55u
#define DOUBLES_SWITCH_FAST_OHKO_SAFE_SUM   90u
#define DOUBLES_SWITCH_FAST_OHKO_IMMUNE_PCT 60u
#define DOUBLES_SWITCH_FAST_OHKO_IMMUNE_SUM 95u
#define DOUBLES_SWITCH_FAST_OHKO_MARGIN     55
#define DOUBLES_SWITCH_BAD_SINGLE_PCT       75u
#define DOUBLES_SWITCH_BAD_SUM_PCT          115u
#define DOUBLES_SWITCH_BAD_SAFE_SINGLE_PCT  40u
#define DOUBLES_SWITCH_BAD_SAFE_SUM_PCT     70u
#define DOUBLES_SWITCH_BAD_MARGIN           65
#define DOUBLES_SWITCH_TURN_NONE            0u

struct DoublesSlotEval
{
    u32 entryHp;
    u32 hpPct;
    u32 maxFoePct;
    u32 sumFoePct;
    u32 bestSelfPct;
    u32 bestRawDmg;
    bool32 foeFastOhko;
    bool32 foeFastTwoHko;
    bool32 selfFastOhko;
    bool32 hasImmuneMatch;
    bool32 hasEntryUtility;
    bool32 canSurviveEntry;
    enum BattlerId primaryThreatFoe;
    uq4_12_t worstTypeMatchup;
    s32 score;
};

static EWRAM_DATA struct BattlePokemon sSavedSwitchMon;
static EWRAM_DATA u16 sLastDoublesVolSwitchTurn[MAX_BATTLERS_COUNT];
static EWRAM_DATA u16 sDoublesSwitchLastSeenTurn;

/*
 * Counts usable non-status damaging moves on battler for support-role checks.
 */
static u32 CountUsableAttackMoves(enum BattlerId battler)
{
    u32 count = 0;
    u32 limitations = gAiLogicData->moveLimitations[battler];

    for (u32 i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = gBattleMons[battler].moves[i];
        if (move == MOVE_NONE || gBattleMons[battler].pp[i] == 0)
            continue;
        if (IsMoveUnusable(i, move, limitations) || IsBattleMoveStatus(move))
            continue;
        count++;
    }

    return count;
}

/*
 * Returns TRUE if battler holds a strictly offensive / gimmick-lock item.
 */
static bool32 HasOffensiveOrGimmickItem(enum BattlerId battler)
{
    enum HoldEffect hold = gAiLogicData->holdEffects[battler];
    return (hold == HOLD_EFFECT_CHOICE_BAND
         || hold == HOLD_EFFECT_CHOICE_SPECS
         || hold == HOLD_EFFECT_CHOICE_SCARF
         || hold == HOLD_EFFECT_LIFE_ORB
         || hold == HOLD_EFFECT_MEGA_STONE
         || hold == HOLD_EFFECT_Z_CRYSTAL);
}

/*
 * Classifies passive support mons so they conserve Tera for recommended aces.
 * Strict mode requires <= 1 attack move; plan mode also treats <= 2 attack
 * low-offense supports without offensive/gimmick items as passive.
 */
static bool32 IsPassiveSupport(enum BattlerId battler, bool32 planMode)
{
    u32 atkMoves = CountUsableAttackMoves(battler);
    u32 maxOffense = max(gBattleMons[battler].attack, gBattleMons[battler].spAttack);

    if (atkMoves <= 1)
        return TRUE;
    if (planMode && atkMoves <= 2 && maxOffense < 145 && !HasOffensiveOrGimmickItem(battler))
        return TRUE;

    return FALSE;
}

/*
 * Counts living mons in battler's party (active + bench).
 */
static u32 CountAliveSideMons(enum BattlerId battler)
{
    struct Pokemon *party = GetBattlerParty(battler);
    s32 lastId = GetAILastPartyIndex(battler);
    u32 alive = 0;

    for (enum PartySlot i = PARTY_SLOT_0; i < lastId && i < PARTY_SIZE; i++)
    {
        if (IsMonValidAndAliveForBattle(&party[i]))
            alive++;
    }

    return alive;
}

/*
 * Checks whether a battle-plan party slot index is in bounds and alive.
 */
static bool32 IsPlanSlotAlive(enum BattlerId battler, u8 slot)
{
    struct Pokemon *party = GetBattlerParty(battler);

    if (slot >= PARTY_SIZE || slot == CUSTOM_MGBA_AI_SLOT_NONE)
        return FALSE;

    return IsMonValidAndAliveForBattle(&party[slot]);
}

/*
 * Returns TRUE if battler is a healthy switch candidate different from field.
 */
static bool32 HasHealthyBenchMon(enum BattlerId battler)
{
    struct Pokemon *party = GetBattlerParty(battler);
    s32 lastId = GetAILastPartyIndex(battler);
    enum BattlerId battlerIn1 = 0, battlerIn2 = 0;

    GetActiveBattlerIds(battler, &battlerIn1, &battlerIn2);
    for (enum PartySlot i = PARTY_SLOT_0; i < lastId && i < PARTY_SIZE; i++)
    {
        if (!IsMonValidAndAliveForBattle(&party[i]))
            continue;
        if (IsPartyMonOnFieldOrChosenToSwitch(battler, i, battlerIn1, battlerIn2))
            continue;
        if (IsPartyMonPlannedToBeSwitchedInByPartner(i, battler))
            continue;
        return TRUE;
    }

    return FALSE;
}

/*
 * Returns TRUE if any alive opposing battler has Perish Song active and cannot escape.
 */
static bool32 IsAnyFoePerishTrapped(enum BattlerId battler)
{
    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;
        if (gBattleMons[foe].volatiles.perishSong && IsBattlerTrapped(battler, foe))
            return TRUE;
    }

    return FALSE;
}

/*
 * Returns TRUE if a foe knows a usable burn-inflicting status move.
 */
static bool32 DoesFoeHaveBurnStatusMove(enum BattlerId foe)
{
    u32 limitations = gAiLogicData->moveLimitations[foe];

    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        enum Move move = gBattleMons[foe].moves[m];
        if (move == MOVE_NONE || gBattleMons[foe].pp[m] == 0)
            continue;
        if (IsMoveUnusable(m, move, limitations) || !IsBattleMoveStatus(move))
            continue;
        if (GetMoveNonVolatileStatus(move) == MOVE_EFFECT_BURN)
            return TRUE;
    }

    return FALSE;
}

/*
 * Returns TRUE for high-value ally abilities that Simple Beam must never overwrite.
 */
static bool32 IsProtectedAllyAbility(enum Ability ability)
{
    if (gAbilitiesInfo[ability].cantBeOverwritten)
        return TRUE;

    switch (ability)
    {
    case ABILITY_SIMPLE:
    case ABILITY_HUGE_POWER:
    case ABILITY_PURE_POWER:
    case ABILITY_SHADOW_TAG:
    case ABILITY_COMMANDER:
    case ABILITY_WONDER_GUARD:
    case ABILITY_DISGUISE:
    case ABILITY_ICE_FACE:
    case ABILITY_PROTOSYNTHESIS:
    case ABILITY_QUARK_DRIVE:
    case ABILITY_HADRON_ENGINE:
    case ABILITY_ORICHALCUM_PULSE:
    case ABILITY_PARENTAL_BOND:
    case ABILITY_MULTISCALE:
    case ABILITY_SHADOW_SHIELD:
    case ABILITY_UNAWARE:
    case ABILITY_SPEED_BOOST:
    case ABILITY_CONTRARY:
    case ABILITY_GOOD_AS_GOLD:
    case ABILITY_AS_ONE_ICE_RIDER:
    case ABILITY_AS_ONE_SHADOW_RIDER:
        return TRUE;
    default:
        return FALSE;
    }
}

/*
 * Returns TRUE for abilities that already grant burn immunity or benefit from
 * being burned (so Fire Tera would be wasted against Will-O-Wisp).
 */
static bool32 IsBurnImmuneAbility(enum Ability ability)
{
    switch (ability)
    {
    case ABILITY_THERMAL_EXCHANGE:
    case ABILITY_WATER_VEIL:
    case ABILITY_WATER_BUBBLE:
    case ABILITY_PURIFYING_SALT:
    case ABILITY_COMATOSE:
    case ABILITY_GUTS:
        return TRUE;
    default:
        return FALSE;
    }
}

/*
 * Counts alive, non-egg, non-statused party members contributing Beat Up strikes.
 */
static u32 CountBeatUpHits(enum BattlerId battler)
{
    struct Pokemon *party = GetBattlerParty(battler);
    s32 lastId = GetAILastPartyIndex(battler);
    u32 hits = 0;

    for (enum PartySlot i = PARTY_SLOT_0; i < lastId && i < PARTY_SIZE; i++)
    {
        if (IsMonValidAndAliveForBattle(&party[i])
         && GetMonData(&party[i], MON_DATA_STATUS) == STATUS1_NONE)
            hits++;
    }

    return hits;
}

/*
 * Recomputes gAiLogicData->simulatedDmg[battler][foe][m] assuming no Tera on
 * battler so subsequent move scoring matches a NO_GIMMICK decision.
 */
static void RefreshNoTeraDealtDamage(enum BattlerId battler)
{
    u32 weather = AI_GetWeather();
    u32 aiLimits = gAiLogicData->moveLimitations[battler];
    struct SimulatedDamage noDmg = {0};

    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        struct AiCalcValues calc = {0};

        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;

        calc.gimmickAtk = GIMMICK_NONE;
        calc.gimmickDef = GIMMICK_NONE;
        calc.weather = weather;
        calc.terrain = gFieldTimers.terrain;

        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            calc.move = gBattleMons[battler].moves[m];
            if (calc.move != MOVE_NONE && gBattleMons[battler].pp[m] > 0
             && !IsMoveUnusable(m, calc.move, aiLimits) && !IsBattleMoveStatus(calc.move))
                gAiLogicData->simulatedDmg[battler][foe][m] = AI_CalcDamage(&calc, battler, foe);
            else
                gAiLogicData->simulatedDmg[battler][foe][m] = noDmg;
        }
    }
}

/*
 * Recomputes gAiLogicData->simulatedDmg[foe][battler][m] and
 * gAiLogicData->effectiveness[foe][battler][m] assuming no Tera on battler.
 * Mirrors DecideTerastal() so cancelling Tera in Part B never leaves stale
 * Tera-defensive incoming damage or effectiveness values in the AI cache.
 */
static void RefreshNoTeraIncomingDamage(enum BattlerId battler)
{
    u32 weather = AI_GetWeather();
    struct SimulatedDamage noDmg = {0};

    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        struct AiCalcValues calc = {0};
        u32 foeLimits;

        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;

        foeLimits = gAiLogicData->moveLimitations[foe];
        calc.gimmickAtk = gBattleStruct->gimmick.usableGimmick[foe];
        calc.gimmickDef = GIMMICK_NONE;
        calc.weather = weather;
        calc.terrain = gFieldTimers.terrain;

        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            calc.move = gBattleMons[foe].moves[m];
            if (calc.move != MOVE_NONE && gBattleMons[foe].pp[m] > 0
             && !IsMoveUnusable(m, calc.move, foeLimits) && !IsBattleMoveStatus(calc.move))
            {
                gAiLogicData->simulatedDmg[foe][battler][m] = AI_CalcDamage(&calc, foe, battler);
                gAiLogicData->effectiveness[foe][battler][m] = calc.typeEffectiveness;
            }
            else
            {
                gAiLogicData->simulatedDmg[foe][battler][m] = noDmg;
                gAiLogicData->effectiveness[foe][battler][m] = UQ_4_12(0.0);
            }
        }
    }
}

/*
 * Returns TRUE if partner knows a self-setup or Stored Power / Power Trip move
 * that benefits strongly from Simple.
 */
static bool32 PartnerHasSimpleSynergyMove(enum BattlerId partner)
{
    for (u32 i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = gBattleMons[partner].moves[i];
        enum BattleMoveEffects effect;
        if (move == MOVE_NONE || gBattleMons[partner].pp[i] == 0)
            continue;

        effect = GetMoveEffect(move);
        if (effect == EFFECT_STORED_POWER
         || effect == EFFECT_STOCKPILE
         || effect == EFFECT_GEOMANCY
         || effect == EFFECT_TAKE_HEART
         || effect == EFFECT_CLANGOROUS_SOUL
         || effect == EFFECT_STAT_CHANGE_HALF_HP)
            return TRUE;
        // Ghost-type Curse sacrifices HP instead of raising stats.
        if (effect == EFFECT_CURSE && !IS_BATTLER_OF_TYPE(partner, TYPE_GHOST))
            return TRUE;
        if (effect == EFFECT_STAT_CHANGE && IsStatRaisingMove(move))
            return TRUE;
    }

    return FALSE;
}

/*
 * Evaluates 2v2 Tera value for battler and keeps gAiLogicData damage caches
 * consistent with the final USE_GIMMICK / NO_GIMMICK decision.
 * Uses only small stack scalars to stay IWRAM-stack safe.
 */
static void DecideDoublesSmartTera(enum BattlerId battler, u8 teraIntent, bool32 isRecTeraSlot)
{
    u32 hp = gBattleMons[battler].hp;
    u32 aliveSide = CountAliveSideMons(battler);
    bool32 isSupport = IsPassiveSupport(battler, FALSE);
    bool32 canKoNoTera = FALSE;
    bool32 canKoWithTera = FALSE;
    bool32 foeFasterAndOhkosAfterTera = FALSE;
    bool32 burnImmunitySave = FALSE;
    bool32 isPhysical = (gBattleMons[battler].attack >= gBattleMons[battler].spAttack);
    enum Move koUnlockMove = MOVE_NONE;
    s32 koUnlockPriority = -100;
    u32 maxTakenNoTera = 0;
    u32 maxTakenWithTera = 0;
    u32 maxDealtGainPct = 0;
    u32 weather = AI_GetWeather();
    u32 aiLimits = gAiLogicData->moveLimitations[battler];
    enum AIConsiderGimmick res = NO_GIMMICK;

    (void)teraIntent;

    if (hp == 0)
        return;

    // Pass 1: evaluate offensive Tera gain, KO-unlock move, and burn threat.
    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        u32 foeHp;
        struct AiCalcValues calc = {0};
        struct SimulatedDamage dmgNo;
        struct SimulatedDamage dmgTera;

        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;

        foeHp = gBattleMons[foe].hp;

        if (GetBattlerTeraType(battler) == TYPE_FIRE
         && !IS_BATTLER_OF_TYPE(battler, TYPE_FIRE)
         && !IsBurnImmuneAbility(gAiLogicData->abilities[battler])
         && isPhysical
         && gBattleMons[battler].status1 == STATUS1_NONE
         && DoesFoeHaveBurnStatusMove(foe))
            burnImmunitySave = TRUE;

        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            enum Move move = gBattleMons[battler].moves[m];
            if (move != MOVE_NONE && gBattleMons[battler].pp[m] > 0
             && !IsMoveUnusable(m, move, aiLimits) && !IsBattleMoveStatus(move))
            {
                calc.move = move;
                calc.gimmickAtk = GIMMICK_NONE;
                calc.gimmickDef = GIMMICK_NONE;
                calc.weather = weather;
                calc.terrain = gFieldTimers.terrain;
                dmgNo = AI_CalcDamage(&calc, battler, foe);

                calc.gimmickAtk = GIMMICK_TERA;
                dmgTera = AI_CalcDamage(&calc, battler, foe);

                if (dmgNo.median >= foeHp)
                    canKoNoTera = TRUE;
                if (dmgTera.median >= foeHp)
                {
                    canKoWithTera = TRUE;
                    if (dmgNo.median < foeHp)
                    {
                        s32 prio = GetBattleMovePriority(battler, gAiLogicData->abilities[battler], move);
                        if (koUnlockMove == MOVE_NONE || prio > koUnlockPriority)
                        {
                            koUnlockMove = move;
                            koUnlockPriority = prio;
                        }
                    }
                }
                if (foeHp > 0 && dmgTera.median > dmgNo.median)
                {
                    u32 gainPct = ((u32)(dmgTera.median - dmgNo.median) * 100u) / foeHp;
                    if (gainPct > maxDealtGainPct)
                        maxDealtGainPct = gainPct;
                }
            }
        }
    }

    // Pass 2: evaluate incoming damage before/after Tera against koUnlockMove priority.
    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        u32 foeLimits;
        struct AiCalcValues calc = {0};
        struct SimulatedDamage dmgNo;
        struct SimulatedDamage dmgTera;

        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;

        foeLimits = gAiLogicData->moveLimitations[foe];
        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            enum Move move = gBattleMons[foe].moves[m];
            if (move != MOVE_NONE && gBattleMons[foe].pp[m] > 0
             && !IsMoveUnusable(m, move, foeLimits) && !IsBattleMoveStatus(move))
            {
                calc.move = move;
                calc.gimmickAtk = gBattleStruct->gimmick.usableGimmick[foe];
                calc.gimmickDef = GIMMICK_NONE;
                calc.weather = weather;
                calc.terrain = gFieldTimers.terrain;
                dmgNo = AI_CalcDamage(&calc, foe, battler);

                calc.gimmickDef = GIMMICK_TERA;
                dmgTera = AI_CalcDamage(&calc, foe, battler);

                if ((u32)dmgNo.median > maxTakenNoTera)
                    maxTakenNoTera = (u32)dmgNo.median;
                if ((u32)dmgTera.median > maxTakenWithTera)
                    maxTakenWithTera = (u32)dmgTera.median;

                if ((u32)dmgTera.median >= hp
                 && AI_IsFaster(foe, battler, move, koUnlockMove, CONSIDER_PRIORITY))
                    foeFasterAndOhkosAfterTera = TRUE;
            }
        }
    }

    if ((maxTakenNoTera >= (hp * 85u) / 100u
      && maxTakenWithTera < (hp * 70u) / 100u
      && (!isSupport || aliveSide == 1 || isRecTeraSlot))
     || (!canKoNoTera && canKoWithTera && !foeFasterAndOhkosAfterTera && (!isSupport || aliveSide == 1 || isRecTeraSlot))
     || (burnImmunitySave && !isSupport)
     || (aliveSide == 1 && (maxDealtGainPct >= 15u || maxTakenWithTera < maxTakenNoTera)))
    {
        res = USE_GIMMICK;
    }

    // Keep gAiLogicData damage and effectiveness caches aligned with final Tera choice.
    if (res == USE_GIMMICK)
    {
        struct SimulatedDamage noDmg = {0};

        for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
        {
            struct AiCalcValues calc = {0};
            u32 foeLimits;

            if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
                continue;

            foeLimits = gAiLogicData->moveLimitations[foe];
            calc.gimmickAtk = gBattleStruct->gimmick.usableGimmick[foe];
            calc.gimmickDef = GIMMICK_TERA;
            calc.weather = weather;
            calc.terrain = gFieldTimers.terrain;

            for (u32 m = 0; m < MAX_MON_MOVES; m++)
            {
                calc.move = gBattleMons[foe].moves[m];
                if (calc.move != MOVE_NONE && gBattleMons[foe].pp[m] > 0
                 && !IsMoveUnusable(m, calc.move, foeLimits) && !IsBattleMoveStatus(calc.move))
                {
                    gAiLogicData->simulatedDmg[foe][battler][m] = AI_CalcDamage(&calc, foe, battler);
                    gAiLogicData->effectiveness[foe][battler][m] = calc.typeEffectiveness;
                }
                else
                {
                    gAiLogicData->simulatedDmg[foe][battler][m] = noDmg;
                    gAiLogicData->effectiveness[foe][battler][m] = Q_4_12(0.0);
                }
            }
        }
    }
    else
    {
        RefreshNoTeraDealtDamage(battler);
    }

    SetAIUsingGimmick(battler, res);
}

void CustomAiBattle_DecideGimmick(enum BattlerId battler)
{
    const struct CustomAiBattlePlan *plan;
    bool32 usePlan;
    bool32 isRecTeraSlot = FALSE;
    u8 slot;
    u8 teraIntent = CUSTOM_MGBA_AI_TERA_INTENT_AUTO;

    if (!IsBattlerAlive(battler))
        return;

    plan = CustomAiTeamSelect_GetBattlePlan();
    usePlan = (plan != NULL && plan->valid && !IsOnPlayerSide(battler));
    slot = gBattlerPartyIndexes[battler];

    if (usePlan)
    {
        u32 aliveSide = CountAliveSideMons(battler);
        struct Pokemon *party = GetBattlerParty(battler);

        if (plan->recTeraIntent <= CUSTOM_MGBA_AI_TERA_INTENT_STATUS)
            teraIntent = plan->recTeraIntent;
        isRecTeraSlot = (plan->recTeraSlot < PARTY_SIZE && slot == plan->recTeraSlot);

        // Part A: Multi-gimmick mediation with strict priority Mega > Ultra Burst > Dynamax > Tera.
        if (plan->recMegaSlot < PARTY_SIZE && slot == plan->recMegaSlot
         && CanActivateGimmick(battler, GIMMICK_MEGA))
        {
            gBattleStruct->gimmick.usableGimmick[battler] = GIMMICK_MEGA;
            SetAIUsingGimmick(battler, USE_GIMMICK);
            return;
        }
        if (plan->recZSlot < PARTY_SIZE && slot == plan->recZSlot
         && CanActivateGimmick(battler, GIMMICK_ULTRA_BURST))
        {
            gBattleStruct->gimmick.usableGimmick[battler] = GIMMICK_ULTRA_BURST;
            SetAIUsingGimmick(battler, USE_GIMMICK);
            return;
        }
        if (plan->recDmaxSlot < PARTY_SIZE && slot == plan->recDmaxSlot
         && CanActivateGimmick(battler, GIMMICK_DYNAMAX))
        {
            gBattleStruct->gimmick.usableGimmick[battler] = GIMMICK_DYNAMAX;
            SetAIUsingGimmick(battler, USE_GIMMICK);
            return;
        }

        // Part B: Conserve Dynamax / Tera when a different recommended ace is still alive.
        if (gBattleStruct->gimmick.usableGimmick[battler] == GIMMICK_DYNAMAX
         && plan->recDmaxSlot < PARTY_SIZE
         && slot != plan->recDmaxSlot
         && IsPlanSlotAlive(battler, plan->recDmaxSlot)
         && aliveSide > 1
         && slot < PARTY_SIZE
         && GetMonData(&party[slot], MON_DATA_GIGANTAMAX_FACTOR) == 0)
        {
            SetAIUsingGimmick(battler, NO_GIMMICK);
            return;
        }
        if (gBattleStruct->gimmick.usableGimmick[battler] == GIMMICK_TERA
         && plan->recTeraSlot < PARTY_SIZE
         && slot != plan->recTeraSlot
         && IsPlanSlotAlive(battler, plan->recTeraSlot)
         && aliveSide > 1
         && IsPassiveSupport(battler, TRUE))
        {
            RefreshNoTeraDealtDamage(battler);
            RefreshNoTeraIncomingDamage(battler);
            SetAIUsingGimmick(battler, NO_GIMMICK);
            return;
        }
    }

    // Part C: Doubles Smart Terastallization (fills upstream's Singles-only gap).
    if (IsDoubleBattle()
     && CanTerastallize(battler)
     && gBattleStruct->gimmick.usableGimmick[battler] == GIMMICK_TERA
     && (gAiThinkingStruct->aiFlags[battler] & AI_FLAG_SMART_TERA))
    {
        DecideDoublesSmartTera(battler, teraIntent, isRecTeraSlot);
    }
}

/*
 * Returns TRUE if battlerAtk already has a usable spread move that safely
 * triggers partner's Weakness Policy while damaging at least one foe.
 * Avoids preferring a 0-foe-damage single-target hit over spread moves
 * such as Earthquake or Surf.
 */
static bool32 HasSpreadWeaknessPolicyTrigger(enum BattlerId battlerAtk, enum BattlerId battlerDef)
{
    u32 limitations = gAiLogicData->moveLimitations[battlerAtk];
    u32 partnerHp = gBattleMons[battlerDef].hp;

    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        enum Move move = gBattleMons[battlerAtk].moves[m];
        if (move == MOVE_NONE || gBattleMons[battlerAtk].pp[m] == 0)
            continue;
        if (IsMoveUnusable(m, move, limitations) || IsBattleMoveStatus(move))
            continue;
        if (AI_GetBattlerMoveTargetType(battlerAtk, move) != TARGET_FOES_AND_ALLY)
            continue;
        if (gAiLogicData->effectiveness[battlerAtk][battlerDef][m] < UQ_4_12(2.0))
            continue;
        if (gAiLogicData->simulatedDmg[battlerAtk][battlerDef][m].maximum >= partnerHp)
            continue;

        for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
        {
            if (IsBattlerAlly(foe, battlerAtk) || !IsBattlerAlive(foe))
                continue;
            if (gAiLogicData->effectiveness[battlerAtk][foe][m] > UQ_4_12(0.0))
                return TRUE;
        }
    }

    return FALSE;
}

s32 CustomAiBattle_AdjustPartnerMoveScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score)
{
    u32 moveIdx;
    enum BattleMoveEffects effect;
    enum MoveTarget moveTarget;
    enum Type moveType;
    enum Ability partnerAbility;
    enum HoldEffect partnerHold;
    u32 partnerHp;
    u32 dmgToPartner;
    uq4_12_t effectiveness;
    s32 baseScore;

    if (!IsDoubleBattle() || !IsTargetingPartner(battlerAtk, battlerDef) || !IsBattlerAlive(battlerDef))
        return score;
    if (gBattleStruct->monToSwitchIntoId[battlerDef] != PARTY_SLOT_NONE)
        return score;
    if (GetMoveEffect(gAiLogicData->partnerMove) == EFFECT_PROTECT)
        return score;

    moveIdx = GetMoveIndex(battlerAtk, move);
    if (moveIdx >= MAX_MON_MOVES)
        return score;

    effect = GetMoveEffect(move);
    moveTarget = AI_GetBattlerMoveTargetType(battlerAtk, move);
    partnerAbility = gAiLogicData->abilities[battlerDef];
    partnerHold = gAiLogicData->holdEffects[battlerDef];
    partnerHp = gBattleMons[battlerDef].hp;
    dmgToPartner = gAiLogicData->simulatedDmg[battlerAtk][battlerDef][moveIdx].median;
    effectiveness = gAiLogicData->effectiveness[battlerAtk][battlerDef][moveIdx];
    if (score <= AI_SCORE_DEFAULT - 20)
        return score;
    baseScore = (score >= AI_SCORE_DEFAULT - 15 && score < AI_SCORE_DEFAULT) ? AI_SCORE_DEFAULT : score;

    // 2c. Simple Beam -> ally setup / Stored Power sweeper (skip protected abilities and Substitute).
    if (effect == EFFECT_OVERWRITE_ABILITY && GetMoveOverwriteAbility(move) == ABILITY_SIMPLE)
    {
        if (!gBattleMons[battlerDef].volatiles.substitute
         && !IsProtectedAllyAbility(partnerAbility)
         && PartnerHasSimpleSynergyMove(battlerDef))
            return baseScore + GOOD_EFFECT + DECENT_EFFECT;
        return score;
    }

    if (IsBattleMoveStatus(move) || partnerHp == 0)
        return score;
    if (gAiLogicData->simulatedDmg[battlerAtk][battlerDef][moveIdx].maximum >= partnerHp)
        return score;

    // 2b. Beat Up -> Stamina / Rattled / Weak Armor.
    // Upstream CalcDynamicMoveDamage() (src/battle_ai_util.c:733) overwrites its summed
    // Beat Up median with a single-hit value, so scale conservatively by alive non-statused hits.
    if (effect == EFFECT_BEAT_UP && !IsSubstituteProtected(battlerAtk, battlerDef, gAiLogicData->abilities[battlerAtk], move))
    {
        u32 aliveHits = CountBeatUpHits(battlerAtk);
        if (aliveHits > 0
         && (u32)gAiLogicData->simulatedDmg[battlerAtk][battlerDef][moveIdx].maximum * aliveHits < partnerHp
         && dmgToPartner * aliveHits < (partnerHp * 45u) / 100u
         && !DoesBattlerIgnoreAbilityChecks(battlerAtk, gAiLogicData->abilities[battlerAtk], move))
        {
            if ((partnerAbility == ABILITY_STAMINA && gBattleMons[battlerDef].statStages[STAT_DEF] < MAX_STAT_STAGE)
             || (partnerAbility == ABILITY_RATTLED && gBattleMons[battlerDef].statStages[STAT_SPEED] < MAX_STAT_STAGE)
             || (partnerAbility == ABILITY_WEAK_ARMOR
              && gBattleMons[battlerDef].statStages[STAT_SPEED] < MAX_STAT_STAGE
              && partnerHp > gBattleMons[battlerDef].maxHP / 2))
            {
                return baseScore + DECENT_EFFECT + WEAK_EFFECT;
            }
        }
        return score;
    }

    // 2a. Single-target ally Weakness Policy / Steam Engine / Water Compaction triggers.
    // Spread moves are already scored by upstream AI_DoubleBattle.
    if (!IsSpreadMove(moveTarget) && dmgToPartner < (partnerHp * 35u) / 100u
     && !IsSubstituteProtected(battlerAtk, battlerDef, gAiLogicData->abilities[battlerAtk], move)
     && (dmgToPartner > 0 || GetMovePower(move) <= 65))
    {
        SetTypeBeforeUsingMove(move, battlerAtk, gAiLogicData->abilities[battlerAtk], gAiLogicData->holdEffects[battlerAtk]);
        moveType = GetBattleMoveType(move);

        if (partnerHold == HOLD_EFFECT_WEAKNESS_POLICY
         && effectiveness >= UQ_4_12(2.0)
         && !HasSpreadWeaknessPolicyTrigger(battlerAtk, battlerDef)
         && (gBattleMons[battlerDef].statStages[STAT_ATK] < DEFAULT_STAT_STAGE + 2
          || gBattleMons[battlerDef].statStages[STAT_SPATK] < DEFAULT_STAT_STAGE + 2))
        {
            return baseScore + GOOD_EFFECT + DECENT_EFFECT;
        }

        if (!DoesBattlerIgnoreAbilityChecks(battlerAtk, gAiLogicData->abilities[battlerAtk], move))
        {
            if (partnerAbility == ABILITY_STEAM_ENGINE
             && (moveType == TYPE_WATER || moveType == TYPE_FIRE)
             && effectiveness > UQ_4_12(0.0)
             && gBattleMons[battlerDef].statStages[STAT_SPEED] < MAX_STAT_STAGE)
            {
                return baseScore + GOOD_EFFECT + DECENT_EFFECT;
            }

            if (partnerAbility == ABILITY_WATER_COMPACTION
             && moveType == TYPE_WATER
             && effectiveness > UQ_4_12(0.0)
             && gBattleMons[battlerDef].statStages[STAT_DEF] < MAX_STAT_STAGE)
            {
                return baseScore + GOOD_EFFECT;
            }
        }
    }

    return score;
}

s32 CustomAiBattle_AdjustTacticalMoveScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score)
{
    enum BattleMoveEffects effect;

    if (IsTargetingPartner(battlerAtk, battlerDef) || !IsBattlerAlive(battlerAtk))
        return score;

    if (!IsAnyFoePerishTrapped(battlerAtk))
        return score;

    // Stall only when we survive at least one more turn (perishSongTimer == 0 is lethal).
    if (gBattleMons[battlerAtk].volatiles.perishSong
     && gBattleMons[battlerAtk].volatiles.perishSongTimer == 0)
        return score;

    effect = GetMoveEffect(move);
    if (effect == EFFECT_PROTECT && gBattleMons[battlerAtk].volatiles.consecutiveMoveUses == 0)
        return score + GOOD_EFFECT;
    if (effect == EFFECT_FIRST_TURN_ONLY
     && IsBattlersFirstTurn(battlerAtk)
     && IsBattlerAlive(battlerDef)
     && !IS_BATTLER_OF_TYPE(battlerDef, TYPE_GHOST))
        return score + GOOD_EFFECT;
    if ((effect == EFFECT_HIT_ESCAPE || effect == EFFECT_PARTING_SHOT)
     && HasHealthyBenchMon(battlerAtk))
        return score + DECENT_EFFECT;

    return score;
}

/*
 * Computes entry hazard damage (Stealth Rock, Steelsurge, Spikes) for battler's
 * current gBattleMons[battler] / gAiLogicData profile, plus Toxic Spikes exposure.
 */
static u32 ComputeSwitchHazardDamage(enum BattlerId battler, bool32 *outToxicSpikes)
{
    enum Ability ability = gAiLogicData->abilities[battler];
    enum HoldEffect holdEffect = gAiLogicData->holdEffects[battler];
    enum BattleSide side = GetBattlerSide(battler);
    bool32 ignoreItem = ((gFieldStatuses & STATUS_FIELD_MAGIC_ROOM) || ability == ABILITY_KLUTZ);
    bool32 hasBoots = (!ignoreItem && holdEffect == HOLD_EFFECT_HEAVY_DUTY_BOOTS);
    u32 maxHp = gBattleMons[battler].maxHP;
    u32 dmg = 0;

    if (outToxicSpikes != NULL)
        *outToxicSpikes = FALSE;

    if (ability == ABILITY_MAGIC_GUARD || hasBoots)
        return 0;

    if (!IsHazardOnSide(side, HAZARDS_STEALTH_ROCK)
     && !IsHazardOnSide(side, HAZARDS_STEELSURGE)
     && !IsHazardOnSide(side, HAZARDS_SPIKES)
     && !IsHazardOnSide(side, HAZARDS_TOXIC_SPIKES))
        return 0;

    if (IsHazardOnSide(side, HAZARDS_STEALTH_ROCK))
        dmg += (u32)GetStealthHazardDamage(TYPE_SIDE_HAZARD_POINTED_STONES, battler);
    if (IsHazardOnSide(side, HAZARDS_STEELSURGE))
        dmg += (u32)GetStealthHazardDamage(TYPE_SIDE_HAZARD_SHARP_STEEL, battler);

    if (AI_IsBattlerGrounded(battler))
    {
        if (IsHazardOnSide(side, HAZARDS_SPIKES) && gSideTimers[side].spikesAmount > 0)
        {
            u32 layers = gSideTimers[side].spikesAmount;
            u32 denom = (layers >= 3u) ? 4u : ((layers == 2u) ? 6u : 8u);
            u32 spikesDmg = maxHp / denom;
            dmg += (spikesDmg > 0) ? spikesDmg : 1u;
        }

        if (outToxicSpikes != NULL
         && IsHazardOnSide(side, HAZARDS_TOXIC_SPIKES)
         && gBattleMons[battler].status1 == STATUS1_NONE
         && !IS_BATTLER_ANY_TYPE(battler, TYPE_POISON, TYPE_STEEL)
         && ability != ABILITY_IMMUNITY
         && ability != ABILITY_POISON_HEAL
         && ability != ABILITY_COMATOSE
         && ability != ABILITY_PURIFYING_SALT
         && !(gSideStatuses[side] & SIDE_STATUS_SAFEGUARD))
        {
            *outToxicSpikes = TRUE;
        }
    }

    return dmg;
}

/*
 * Fast speed comparison for Doubles switch heuristics: uses precomputed speedStats
 * directly when the move has neutral priority and no priority-shifting ability,
 * falling back to full AI_IsFaster otherwise.
 */
static bool32 IsDoublesMoveFaster(enum BattlerId atk, enum BattlerId def, enum Move move)
{
    enum Ability atkAb = gAiLogicData->abilities[atk];
    s8 prio;

    if (atkAb == ABILITY_PRANKSTER
     || atkAb == ABILITY_GALE_WINGS
     || atkAb == ABILITY_TRIAGE
     || atkAb == ABILITY_STALL
     || atkAb == ABILITY_MYCELIUM_MIGHT
     || gAiLogicData->abilities[def] == ABILITY_STALL
     || gAiLogicData->holdEffects[atk] == HOLD_EFFECT_QUICK_CLAW
     || gAiLogicData->holdEffects[def] == HOLD_EFFECT_QUICK_CLAW)
    {
        return AI_IsFaster(atk, def, move, MOVE_NONE, CONSIDER_PRIORITY);
    }

    prio = GetMovePriority(move);
    if (prio != 0)
        return (prio > 0);

    if (gFieldTimers.trickRoomTimer > 0)
        return gAiLogicData->speedStats[atk] < gAiLogicData->speedStats[def];
    return gAiLogicData->speedStats[atk] > gAiLogicData->speedStats[def];
}

/*
 * Computes dual-type effectiveness of atkType against defBattler, accounting for
 * defensive type-absorbing/immunity abilities without peeking hidden info.
 */
static uq4_12_t GetFairPlayTypeEffOnDef(enum Type atkType, enum BattlerId defBattler, enum Ability defAbility)
{
    uq4_12_t mod1, mod2;
    u32 combined;

    if (atkType == TYPE_NONE || atkType >= NUMBER_OF_MON_TYPES)
        return UQ_4_12(1.0);

    switch (atkType)
    {
    case TYPE_GROUND:
        if (defAbility == ABILITY_LEVITATE || defAbility == ABILITY_EARTH_EATER)
            return UQ_4_12(0.0);
        break;
    case TYPE_WATER:
        if (defAbility == ABILITY_WATER_ABSORB || defAbility == ABILITY_STORM_DRAIN || defAbility == ABILITY_DRY_SKIN)
            return UQ_4_12(0.0);
        break;
    case TYPE_FIRE:
        if (defAbility == ABILITY_FLASH_FIRE || defAbility == ABILITY_WELL_BAKED_BODY)
            return UQ_4_12(0.0);
        break;
    case TYPE_ELECTRIC:
        if (defAbility == ABILITY_VOLT_ABSORB || defAbility == ABILITY_LIGHTNING_ROD || defAbility == ABILITY_MOTOR_DRIVE)
            return UQ_4_12(0.0);
        break;
    case TYPE_GRASS:
        if (defAbility == ABILITY_SAP_SIPPER)
            return UQ_4_12(0.0);
        break;
    default:
        break;
    }

    mod1 = GetTypeModifier(atkType, gBattleMons[defBattler].types[0]);
    if (gBattleMons[defBattler].types[1] != gBattleMons[defBattler].types[0])
        mod2 = GetTypeModifier(atkType, gBattleMons[defBattler].types[1]);
    else
        mod2 = UQ_4_12(1.0);

    combined = ((u32)mod1 * (u32)mod2) >> 12;
    if ((atkType == TYPE_FIRE || atkType == TYPE_ICE) && defAbility == ABILITY_THICK_FAT)
        combined >>= 1;
    if (atkType == TYPE_FIRE && defAbility == ABILITY_WATER_BUBBLE)
        combined >>= 1;

    return (uq4_12_t)combined;
}

/*
 * Returns TRUE if an incoming Intimidate safely lowers foe's Attack without
 * triggering Defiant, Competitive, Contrary, or Mirror Armor.
 */
static bool32 CheckIntimidateVsFoe(enum BattlerId foe, bool32 *outBackfires)
{
    enum Ability foeAbility = gAiLogicData->abilities[foe];
    enum HoldEffect foeHold = gAiLogicData->holdEffects[foe];

    if (outBackfires != NULL)
        *outBackfires = FALSE;

    if (!IsBattlerAlive(foe)
     || gBattleMons[foe].volatiles.substitute
     || foeHold == HOLD_EFFECT_CLEAR_AMULET
     || (gSideStatuses[GetBattlerSide(foe)] & SIDE_STATUS_MIST))
        return FALSE;

    if (foeAbility == ABILITY_CLEAR_BODY
     || foeAbility == ABILITY_WHITE_SMOKE
     || foeAbility == ABILITY_FULL_METAL_BODY
     || foeAbility == ABILITY_HYPER_CUTTER
     || foeAbility == ABILITY_INNER_FOCUS
     || foeAbility == ABILITY_OWN_TEMPO
     || foeAbility == ABILITY_OBLIVIOUS
     || foeAbility == ABILITY_SCRAPPY)
        return FALSE;

    if (foeAbility == ABILITY_DEFIANT
     || foeAbility == ABILITY_COMPETITIVE
     || foeAbility == ABILITY_CONTRARY
     || foeAbility == ABILITY_MIRROR_ARMOR)
    {
        if (outBackfires != NULL)
            *outBackfires = TRUE;
        return FALSE;
    }

    if (gBattleMons[foe].statStages[STAT_ATK] <= DEFAULT_STAT_STAGE - 2)
        return FALSE;

    return TRUE;
}

/*
 * Estimates fair-play incoming threat percentage (0..200) from one alive foe
 * against defBattler using revealed/omniscient moves via GetMovesArray(foe),
 * plus a visible-STAB baseline when fewer than 2 attacking moves are revealed.
 * Never inspects the opponent's queued turn action.
 */
static u32 EstimateFoeThreatPct(
    enum BattlerId foe,
    enum BattlerId defBattler,
    u32 defHp,
    u32 weather,
    u32 terrain,
    bool32 usePrecomputed,
    bool32 applyIntimidateDrop,
    bool32 *outFoeFastOhko,
    bool32 *outFoeFastTwoHko,
    bool32 *outImmuneZero,
    uq4_12_t *outWorstEff,
    bool32 *outHasPhysMove,
    bool32 *outHasEvaluatedThreat)
{
    enum Move *foeMoves = GetMovesArray(foe);
    u32 foeLimits = gAiLogicData->moveLimitations[foe];
    u32 bestPct = 0;
    u32 revealedAtkMoves = 0;
    bool32 anyBlockedImmune = FALSE;
    bool32 foeFastOhko = FALSE;
    bool32 foeFastTwoHko = FALSE;
    bool32 hasPhysMove = FALSE;
    bool32 hasEvaluatedThreat = FALSE;
    uq4_12_t worstEff = UQ_4_12(0.0);

    if (defHp == 0)
        return DOUBLES_SWITCH_MAX_FOE_PCT_CAP;

    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        enum Move move = foeMoves[m];
        u32 medianDmg;
        uq4_12_t moveEff;
        u32 effDmg;
        u32 pct;

        if (move == MOVE_NONE || IsBattleMoveStatus(move))
            continue;
        if (IsMoveUnusable(m, move, foeLimits))
            continue;

        revealedAtkMoves++;
        hasEvaluatedThreat = TRUE;
        if (GetBattleMoveCategory(move) == DAMAGE_CATEGORY_PHYSICAL)
            hasPhysMove = TRUE;

        if (usePrecomputed)
        {
            medianDmg = gAiLogicData->simulatedDmg[foe][defBattler][m].median;
            moveEff = gAiLogicData->effectiveness[foe][defBattler][m];
        }
        else
        {
            struct AiCalcValues calc = {0};
            struct SimulatedDamage dmg;

            calc.move = move;
            calc.gimmickAtk = GIMMICK_NONE;
            calc.gimmickDef = GIMMICK_NONE;
            calc.weather = weather;
            calc.terrain = terrain;

            dmg = AI_CalcDamage(&calc, foe, defBattler);
            medianDmg = dmg.median;
            moveEff = calc.typeEffectiveness;
        }

        if (moveEff > worstEff)
            worstEff = moveEff;

        if (medianDmg == 0)
        {
            if (moveEff == UQ_4_12(0.0))
                anyBlockedImmune = TRUE;
            continue;
        }

        effDmg = medianDmg;
        if (applyIntimidateDrop && GetBattleMoveCategory(move) == DAMAGE_CATEGORY_PHYSICAL)
            effDmg = (effDmg * 2u) / 3u;

        pct = (effDmg * 100u) / defHp;
        if (pct > DOUBLES_SWITCH_MAX_FOE_PCT_CAP)
            pct = DOUBLES_SWITCH_MAX_FOE_PCT_CAP;

        if (pct > bestPct)
            bestPct = pct;

        if (pct >= DOUBLES_SWITCH_FAST_2HKO_PCT
         && IsDoublesMoveFaster(foe, defBattler, move))
        {
            foeFastTwoHko = TRUE;
            if (pct >= DOUBLES_SWITCH_FAST_OHKO_PCT)
            {
                foeFastOhko = TRUE;
                if (!usePrecomputed)
                    break;
            }
        }
    }

    // Fair-play visible-STAB projection only when foe moves are genuinely hidden (non-omniscient Turn 1).
    if (revealedAtkMoves < 2u
     && !IsAiBattlerAware(foe)
     && !IsAiBattlerAware(GetPartnerBattler(foe))
     && !IsAiFlagPresent(AI_FLAG_MOVE_OMNISCIENCE))
    {
        enum Species foeSpecies = gBattleMons[foe].species;
        enum Ability defAbility = gAiLogicData->abilities[defBattler];
        u32 baseAtk = gSpeciesInfo[foeSpecies].baseAttack;
        u32 baseSpA = gSpeciesInfo[foeSpecies].baseSpAttack;
        bool32 foeIsPhys = (baseAtk > baseSpA && baseAtk >= 70u);
        u32 foeOffBase = (baseAtk >= baseSpA) ? baseAtk : baseSpA;
        u32 defBulk = (baseAtk >= baseSpA) ? gBattleMons[defBattler].defense : gBattleMons[defBattler].spDefense;
        u32 ratioPct;

        hasEvaluatedThreat = TRUE;
        if (applyIntimidateDrop && foeIsPhys)
            foeOffBase = (foeOffBase * 2u) / 3u;
        ratioPct = (defBulk > 0) ? ((foeOffBase * 36u) / defBulk) : 45u;
        if (ratioPct < 20u)
            ratioPct = 20u;
        if (ratioPct > 65u)
            ratioPct = 65u;

        for (u32 t = 0; t < 2u; t++)
        {
            enum Type stabType = gBattleMons[foe].types[t];
            uq4_12_t eff;
            u32 estPct;

            if (t == 1u && stabType == gBattleMons[foe].types[0])
                continue;

            eff = GetFairPlayTypeEffOnDef(stabType, defBattler, defAbility);
            if (eff > worstEff)
                worstEff = eff;
            if (eff == UQ_4_12(0.0))
            {
                anyBlockedImmune = TRUE;
                continue;
            }

            estPct = (ratioPct * (u32)eff) >> 12;
            if (estPct > DOUBLES_SWITCH_MAX_FOE_PCT_CAP)
                estPct = DOUBLES_SWITCH_MAX_FOE_PCT_CAP;
            if (estPct > bestPct)
                bestPct = estPct;

            if (estPct >= DOUBLES_SWITCH_FAST_2HKO_PCT
             && gAiLogicData->speedStats[foe] > gAiLogicData->speedStats[defBattler])
            {
                foeFastTwoHko = TRUE;
                if (estPct >= DOUBLES_SWITCH_FAST_OHKO_PCT)
                    foeFastOhko = TRUE;
            }
        }
    }

    if (outFoeFastOhko != NULL)
        *outFoeFastOhko = foeFastOhko;
    if (outFoeFastTwoHko != NULL)
        *outFoeFastTwoHko = foeFastTwoHko;
    if (outImmuneZero != NULL)
        *outImmuneZero = (anyBlockedImmune && bestPct == 0);
    if (outWorstEff != NULL)
        *outWorstEff = worstEff;
    if (outHasPhysMove != NULL)
        *outHasPhysMove = hasPhysMove;
    if (outHasEvaluatedThreat != NULL)
        *outHasEvaluatedThreat = hasEvaluatedThreat;

    return bestPct;
}

/*
 * Returns TRUE if Fake Out can plausibly flinch at least one live opposing battler
 * under the post-switch terrain.
 */
static bool32 CanFakeOutImpactAnyFoe(enum BattlerId battler, u32 terrain)
{
    if (terrain == B_TERRAIN_PSYCHIC)
        return FALSE;

    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        enum Ability foeAb;

        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;
        foeAb = gAiLogicData->abilities[foe];
        if (foeAb == ABILITY_ARMOR_TAIL || foeAb == ABILITY_DAZZLING || foeAb == ABILITY_QUEENLY_MAJESTY)
            return FALSE;
    }

    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        enum Ability foeAb;

        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;
        foeAb = gAiLogicData->abilities[foe];
        if (!IS_BATTLER_OF_TYPE(foe, TYPE_GHOST)
         && foeAb != ABILITY_INNER_FOCUS
         && foeAb != ABILITY_SHIELD_DUST)
            return TRUE;
    }

    return FALSE;
}

/*
 * Scores the currently loaded gBattleMons[battler] against BOTH alive opposing
 * battlers in Doubles. Distinguishes free SWITCH_AFTER_KO entry (where fast-OHKOing
 * a foe neutralizes its slower threat) from mid-battle entry that eats a hit first.
 */
static void EvaluateLoadedDoublesPosition(
    enum BattlerId battler,
    bool32 isSwitchInCandidate,
    enum SwitchType switchType,
    struct Pokemon *benchMon,
    u32 weather,
    u32 terrain,
    struct DoublesSlotEval *outEval)
{
    u32 curHp = gBattleMons[battler].hp;
    u32 maxHp = gBattleMons[battler].maxHP;
    u32 hazardDmg = 0;
    bool32 toxicSpikes = FALSE;
    enum Ability ability = gAiLogicData->abilities[battler];
    enum HoldEffect holdEffect = gAiLogicData->holdEffects[battler];
    u32 limitations = isSwitchInCandidate ? 0u : gAiLogicData->moveLimitations[battler];
    bool32 hasIntimidate = (isSwitchInCandidate && ability == ABILITY_INTIMIDATE);
    bool32 usePrecomputed = (!isSwitchInCandidate && weather == AI_GetWeather() && terrain == gFieldTimers.terrain);
    bool32 isFreeSwitch = (isSwitchInCandidate && switchType == SWITCH_AFTER_KO);
    bool32 anyFoeThreatEval = FALSE;
    bool32 sashOrSturdy;
    u32 foePctBySlot[MAX_BATTLERS_COUNT] = {0};
    bool32 foeFastOhkoBySlot[MAX_BATTLERS_COUNT] = {0};
    bool32 foeFastKoBySelf[MAX_BATTLERS_COUNT] = {0};
    uq4_12_t foeEffBySlot[MAX_BATTLERS_COUNT] = {0};
    u32 effMaxFoePct = 0;
    u32 effSumFoePct = 0;
    bool32 effFoeFastOhko = FALSE;
    uq4_12_t effWorstMatchup = UQ_4_12(0.0);
    s32 score = 0;

    memset(outEval, 0, sizeof(*outEval));
    outEval->primaryThreatFoe = MAX_BATTLERS_COUNT;

    if (curHp == 0 || maxHp == 0)
        return;

    if (isSwitchInCandidate)
        hazardDmg = ComputeSwitchHazardDamage(battler, &toxicSpikes);

    if (hazardDmg >= curHp)
    {
        outEval->canSurviveEntry = FALSE;
        outEval->score = -1000;
        return;
    }

    outEval->entryHp = curHp - hazardDmg;
    outEval->hpPct = (outEval->entryHp * 100u) / maxHp;
    outEval->canSurviveEntry = TRUE;

    sashOrSturdy = (outEval->entryHp == maxHp
        && (ability == ABILITY_STURDY
         || (holdEffect == HOLD_EFFECT_FOCUS_SASH
             && !(gFieldStatuses & STATUS_FIELD_MAGIC_ROOM)
             && ability != ABILITY_KLUTZ)));

    // 1. Defensive threat from BOTH alive foes.
    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        bool32 foeFastOhko = FALSE;
        bool32 foeFastTwoHko = FALSE;
        bool32 foeImmuneZero = FALSE;
        bool32 foeHasPhysMove = FALSE;
        bool32 foeThreatEval = FALSE;
        bool32 intimDrops = FALSE;
        bool32 intimBackfires = FALSE;
        uq4_12_t foeEff = UQ_4_12(0.0);
        u32 foePct;

        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;

        if (hasIntimidate)
            intimDrops = CheckIntimidateVsFoe(foe, &intimBackfires);

        foePct = EstimateFoeThreatPct(
            foe, battler, outEval->entryHp, weather, terrain,
            usePrecomputed, intimDrops, &foeFastOhko, &foeFastTwoHko, &foeImmuneZero, &foeEff,
            &foeHasPhysMove, &foeThreatEval);

        if (hasIntimidate)
        {
            u32 foeBaseAtk = gSpeciesInfo[gBattleMons[foe].species].baseAttack;
            u32 foeBaseSpA = gSpeciesInfo[gBattleMons[foe].species].baseSpAttack;

            if (intimBackfires)
                score -= 55;
            else if (intimDrops && (foeHasPhysMove || (foeBaseAtk > foeBaseSpA && foeBaseAtk >= 70u)))
            {
                score += 28;
                outEval->hasEntryUtility = TRUE;
            }
        }

        if (foeThreatEval)
            anyFoeThreatEval = TRUE;

        foePctBySlot[foe] = foePct;
        foeFastOhkoBySlot[foe] = foeFastOhko;
        foeEffBySlot[foe] = foeEff;

        outEval->sumFoePct += foePct;
        if (foePct > outEval->maxFoePct)
        {
            outEval->maxFoePct = foePct;
            outEval->primaryThreatFoe = foe;
        }
        if (foeFastOhko)
            outEval->foeFastOhko = TRUE;
        if (foeFastTwoHko)
            outEval->foeFastTwoHko = TRUE;
        if (foeImmuneZero)
            outEval->hasImmuneMatch = TRUE;
        if (foeEff > outEval->worstTypeMatchup)
            outEval->worstTypeMatchup = foeEff;

        // Early-exit on SWITCH_MID_BATTLE_OPTIONAL as soon as the bench candidate is
        // disqualified defensively (fast-OHKOd or exceeding voluntary entry damage caps).
        if (isSwitchInCandidate
         && switchType == SWITCH_MID_BATTLE_OPTIONAL
         && (outEval->foeFastOhko
          || outEval->maxFoePct > DOUBLES_SWITCH_FAST_OHKO_IMMUNE_PCT
          || outEval->sumFoePct > DOUBLES_SWITCH_FAST_OHKO_IMMUNE_SUM))
        {
            outEval->score = -500;
            return;
        }
    }

    // Lazily populate moves/PP for bench candidates only after defensive survival passes.
    if (isSwitchInCandidate && benchMon != NULL)
    {
        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            gBattleMons[battler].moves[m] = GetMonData(benchMon, MON_DATA_MOVE1 + m);
            gBattleMons[battler].pp[m] = GetMonData(benchMon, MON_DATA_PP1 + m);
        }
    }

    // 2. Outgoing offensive pressure & speed against BOTH alive foes.
    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        u32 foeHp = gBattleMons[foe].hp;
        u32 bestVsFoePct = 0;
        u32 bestVsFoeDmg = 0;
        bool32 fastOhkoThisFoe = FALSE;

        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe) || foeHp == 0)
            continue;

        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            enum Move move = gBattleMons[battler].moves[m];
            u32 medianDmg;
            u32 pct;

            if (move == MOVE_NONE || gBattleMons[battler].pp[m] == 0)
                continue;
            if (IsMoveUnusable(m, move, limitations) || IsBattleMoveStatus(move))
                continue;

            if (usePrecomputed)
            {
                medianDmg = gAiLogicData->simulatedDmg[battler][foe][m].median;
            }
            else
            {
                struct AiCalcValues calc = {0};
                struct SimulatedDamage dmg;

                calc.move = move;
                calc.gimmickAtk = GIMMICK_NONE;
                calc.gimmickDef = GIMMICK_NONE;
                calc.weather = weather;
                calc.terrain = terrain;

                dmg = AI_CalcDamage(&calc, battler, foe);
                medianDmg = dmg.median;
            }

            if (medianDmg == 0)
                continue;

            if (medianDmg > bestVsFoeDmg)
                bestVsFoeDmg = medianDmg;

            pct = (medianDmg * 100u) / foeHp;
            if (pct > 150u)
                pct = 150u;
            if (pct > bestVsFoePct)
                bestVsFoePct = pct;

            if (medianDmg >= foeHp
             && IsDoublesMoveFaster(battler, foe, move))
            {
                fastOhkoThisFoe = TRUE;
            }
        }

        foeFastKoBySelf[foe] = fastOhkoThisFoe;
        if (bestVsFoeDmg > outEval->bestRawDmg)
            outEval->bestRawDmg = bestVsFoeDmg;
        if (bestVsFoePct > outEval->bestSelfPct)
            outEval->bestSelfPct = bestVsFoePct;

        if (fastOhkoThisFoe)
        {
            outEval->selfFastOhko = TRUE;
            score += isFreeSwitch ? 95 : 65;
        }
        else if (bestVsFoePct >= 100u)
        {
            score += isFreeSwitch ? 55 : 42;
        }
        else if (bestVsFoePct >= 50u)
        {
            score += isFreeSwitch ? 34 : 26;
        }
        else if (bestVsFoePct >= 30u)
        {
            score += isFreeSwitch ? 20 : 16;
        }
        else if (bestVsFoePct > 0u)
        {
            score += 8 + (s32)(bestVsFoePct / 5u);
        }
    }

    // 3. Combine defensive survival & entry utility into unified board score.
    if (isFreeSwitch)
    {
        // On a free post-KO switch, a foe we outspeed and OHKO does not get to hit us first.
        for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
        {
            u32 adjPct;
            bool32 foeSash;

            if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
                continue;

            foeSash = (gBattleMons[foe].hp == gBattleMons[foe].maxHP
                && (gAiLogicData->abilities[foe] == ABILITY_STURDY
                 || gAiLogicData->holdEffects[foe] == HOLD_EFFECT_FOCUS_SASH));

            if (foeFastKoBySelf[foe] && !foeSash)
            {
                adjPct = foePctBySlot[foe] / 4u;
            }
            else
            {
                adjPct = foePctBySlot[foe];
                if (foeFastOhkoBySlot[foe])
                    effFoeFastOhko = TRUE;
                if (foeEffBySlot[foe] > effWorstMatchup)
                    effWorstMatchup = foeEffBySlot[foe];
            }

            effSumFoePct += adjPct;
            if (adjPct > effMaxFoePct)
                effMaxFoePct = adjPct;
        }

        score += 100 - (s32)((effMaxFoePct * 2u) / 3u) - (s32)(effSumFoePct / 4u);

        if (effFoeFastOhko && !sashOrSturdy)
            score -= 85;
        else if (effMaxFoePct >= 100u && !sashOrSturdy)
            score -= 30;
        else if (effFoeFastOhko && sashOrSturdy)
            score -= 15;

        if (effSumFoePct >= 150u)
            score -= 25;
        if (outEval->hasImmuneMatch)
            score += 18;
        if (effWorstMatchup >= UQ_4_12(4.0))
            score -= 36;
        else if (effWorstMatchup >= UQ_4_12(2.0))
            score -= 24;
        else if (anyFoeThreatEval && effWorstMatchup <= UQ_4_12(0.5))
            score += 24;
        if (effMaxFoePct <= 35u && effSumFoePct <= 60u)
            score += 16;
    }
    else
    {
        score += 120 - (s32)outEval->maxFoePct - (s32)(outEval->sumFoePct / 3u);

        if (outEval->maxFoePct >= 100u && !sashOrSturdy)
            score -= 80;
        else if (outEval->maxFoePct >= 100u && sashOrSturdy)
            score -= 25;

        if (outEval->sumFoePct >= 140u)
            score -= 45;
        if (isSwitchInCandidate && outEval->foeFastTwoHko && !sashOrSturdy)
            score -= 35;
        if (outEval->hasImmuneMatch)
            score += 20;
        if (outEval->worstTypeMatchup >= UQ_4_12(4.0))
            score -= 40;
        else if (outEval->worstTypeMatchup >= UQ_4_12(2.0))
            score -= 24;
        else if (anyFoeThreatEval && outEval->worstTypeMatchup <= UQ_4_12(0.5))
            score += 24;
        if (outEval->maxFoePct <= 35u && outEval->sumFoePct <= 60u)
            score += 22;
    }

    if (toxicSpikes)
        score -= 15;

    if (isSwitchInCandidate)
    {
        bool32 hasSupportUtility = outEval->hasEntryUtility;

        // Reward entry weather/terrain override and high-value Doubles support moves.
        if ((weather != AI_GetWeather() && weather != 0)
         || (terrain != gFieldTimers.terrain && terrain != 0))
        {
            score += 20;
            hasSupportUtility = TRUE;
            outEval->hasEntryUtility = TRUE;
        }

        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            enum Move move = gBattleMons[battler].moves[m];
            enum BattleMoveEffects eff;

            if (move == MOVE_NONE || gBattleMons[battler].pp[m] == 0)
                continue;
            eff = GetMoveEffect(move);
            if (eff == EFFECT_FIRST_TURN_ONLY && CanFakeOutImpactAnyFoe(battler, terrain))
            {
                score += 16;
                hasSupportUtility = TRUE;
                outEval->hasEntryUtility = TRUE;
                break;
            }
            if ((eff == EFFECT_TAILWIND && gSideTimers[GetBattlerSide(battler)].tailwindTimer == 0)
             || (eff == EFFECT_TRICK_ROOM && gFieldTimers.trickRoomTimer == 0)
             || eff == EFFECT_FOLLOW_ME
             || eff == EFFECT_HELPING_HAND
             || eff == EFFECT_AURORA_VEIL
             || eff == EFFECT_REFLECT
             || eff == EFFECT_LIGHT_SCREEN)
            {
                score += 12;
                hasSupportUtility = TRUE;
                outEval->hasEntryUtility = TRUE;
                break;
            }
        }

        // Strongly penalize completely walled candidates with 0 damage to either foe
        // and no Doubles utility (e.g., Ghost-only attacker vs Normal foes).
        if (outEval->bestSelfPct == 0 && !hasSupportUtility)
            score -= 120;
    }

    outEval->score = score;
}

/*
 * Evaluates one bench mon already staged inside FindBestDoublesSwitchIn's
 * save/restore transaction against both alive opposing battlers in Doubles.
 */
static bool32 IsSwitchinWeatherAbility(enum Ability ability)
{
    switch (ability)
    {
    case ABILITY_DRIZZLE:
    case ABILITY_DROUGHT:
    case ABILITY_SAND_STREAM:
    case ABILITY_SNOW_WARNING:
    case ABILITY_PRIMORDIAL_SEA:
    case ABILITY_DESOLATE_LAND:
    case ABILITY_DELTA_STREAM:
    case ABILITY_ORICHALCUM_PULSE:
    case ABILITY_CLOUD_NINE:
    case ABILITY_AIR_LOCK:
        return TRUE;
    default:
        return FALSE;
    }
}

static bool32 IsSwitchinTerrainAbility(enum Ability ability)
{
    switch (ability)
    {
    case ABILITY_ELECTRIC_SURGE:
    case ABILITY_HADRON_ENGINE:
    case ABILITY_GRASSY_SURGE:
    case ABILITY_MISTY_SURGE:
    case ABILITY_PSYCHIC_SURGE:
        return TRUE;
    default:
        return FALSE;
    }
}

static void EvaluateStagedBenchDoublesCandidate(
    enum BattlerId battler,
    enum PartySlot monIndex,
    struct Pokemon *mon,
    enum SwitchType switchType,
    u32 baseWeather,
    u32 baseTerrain,
    struct DoublesSlotEval *outEval)
{
    struct BattlePokemon *dst = &gBattleMons[battler];
    enum Ability ability;
    u32 weather;
    u32 terrain;

    // Minimal fast staging: populate only fields needed for defensive evaluation first
    // (avoids ~25 encrypted GetMonData calls per candidate when defensive check early-exits).
    memset(dst, 0, sizeof(*dst));
    dst->species = GetMonData(mon, MON_DATA_SPECIES);
    dst->item = GetMonData(mon, MON_DATA_HELD_ITEM);
    dst->status1 = mon->status;
    dst->level = mon->level;
    dst->hp = mon->hp;
    dst->maxHP = mon->maxHP;
    dst->attack = mon->attack;
    dst->defense = mon->defense;
    dst->speed = mon->speed;
    dst->spAttack = mon->spAttack;
    dst->spDefense = mon->spDefense;
    for (u32 s = 0; s < NUM_BATTLE_STATS; s++)
        dst->statStages[s] = DEFAULT_STAT_STAGE;

    gBattlerPartyIndexes[battler] = monIndex;
    gBattleStruct->battlerState[battler].notOnField = FALSE;
    CopyMonAbilityAndTypesToBattleMon(battler, mon);
    ability = dst->ability;
    gAiLogicData->abilities[battler] = ability;
    gAiLogicData->items[battler] = dst->item;
    gAiLogicData->holdEffects[battler] = GetItemHoldEffect(dst->item);
    gAiLogicData->moveLimitations[battler] = 0u;
    gAiLogicData->speedStats[battler] = GetBattlerTotalSpeedStat(
        battler, ability, gAiLogicData->holdEffects[battler]);
    gAiLogicData->switchInCalc = TRUE;

    weather = IsSwitchinWeatherAbility(ability) ? AI_GetSwitchinWeather(battler) : baseWeather;
    terrain = IsSwitchinTerrainAbility(ability) ? AI_GetSwitchinTerrain(battler) : baseTerrain;
    EvaluateLoadedDoublesPosition(battler, TRUE, switchType, mon, weather, terrain, outEval);
}

/*
 * Finds the best 2-foe-aware bench switch-in for Doubles battles.
 * Preserves upstream Ace-mon reserve ordering and hoists battler/AI save-restore
 * once outside the candidate loop for minimal GBA frame overhead.
 */
static enum PartySlot FindBestDoublesSwitchIn(
    enum BattlerId battler,
    enum SwitchType switchType,
    struct DoublesSlotEval *outBestEval)
{
    struct Pokemon *party = GetBattlerParty(battler);
    s32 lastId = GetAILastPartyIndex(battler);
    enum BattlerId battlerIn1 = 0, battlerIn2 = 0;
    enum PartySlot bestSlot = PARTY_SLOT_NONE;
    enum PartySlot aceFallback = PARTY_SLOT_NONE;
    s32 aceCount = 0;
    struct DoublesSlotEval bestEval = {0};
    s32 bestScore = -10000;
    u32 bestRawDmg = 0;
    u32 bestLevel = 0;
    u32 bestStatTotal = 0;
    bool32 staged = FALSE;
    enum PartySlot savedPartyIndex = gBattlerPartyIndexes[battler];
    u32 savedNotOnField = gBattleStruct->battlerState[battler].notOnField;
    u32 savedAiCalc = gAiLogicData->aiCalcInProgress;
    u32 savedSwitchInCalc = gAiLogicData->switchInCalc;
    enum Ability savedAbility = gAiLogicData->abilities[battler];
    enum Item savedItem = gAiLogicData->items[battler];
    enum HoldEffect savedHoldEffect = gAiLogicData->holdEffects[battler];
    u32 savedMoveLimits = gAiLogicData->moveLimitations[battler];
    u32 savedSpeed = gAiLogicData->speedStats[battler];

    u32 baseWeather = AI_GetWeather();
    u32 baseTerrain = gFieldTimers.terrain;

    GetActiveBattlerIds(battler, &battlerIn1, &battlerIn2);

    for (enum PartySlot i = PARTY_SLOT_0; i < lastId && i < PARTY_SIZE; i++)
    {
        struct DoublesSlotEval candEval;
        u32 candLevel;
        u32 candStatTotal;
        bool32 isBetter = FALSE;

        if (!IsMonValidAndAliveForBattle(&party[i]))
            continue;
        if (IsPartyMonOnFieldOrChosenToSwitch(battler, i, battlerIn1, battlerIn2))
            continue;
        if (IsPartyMonPlannedToBeSwitchedInByPartner(i, battler))
            continue;

        // Match upstream Ace-mon reserve semantics: hold Aces back until only Aces remain.
        if (IsAceMon(battler, i))
        {
            aceFallback = i;
            aceCount++;
            continue;
        }

        if (!staged)
        {
            sSavedSwitchMon = gBattleMons[battler];
            staged = TRUE;
        }

        EvaluateStagedBenchDoublesCandidate(battler, i, &party[i], switchType, baseWeather, baseTerrain, &candEval);
        gBattlerPartyIndexes[battler] = savedPartyIndex;

        if (switchType == SWITCH_MID_BATTLE_OPTIONAL
         && (!candEval.canSurviveEntry || candEval.score <= -500))
            continue;

        candLevel = gBattleMons[battler].level;
        candStatTotal = gBattleMons[battler].maxHP
                      + gBattleMons[battler].attack
                      + gBattleMons[battler].defense
                      + gBattleMons[battler].spAttack
                      + gBattleMons[battler].spDefense
                      + gBattleMons[battler].speed;

        if (bestSlot == PARTY_SLOT_NONE || candEval.score > bestScore)
            isBetter = TRUE;
        else if (candEval.score == bestScore)
        {
            if (candEval.bestRawDmg > bestRawDmg)
                isBetter = TRUE;
            else if (candEval.bestRawDmg == bestRawDmg)
            {
                if (candLevel > bestLevel)
                    isBetter = TRUE;
                else if (candLevel == bestLevel && candStatTotal > bestStatTotal)
                    isBetter = TRUE;
            }
        }

        if (isBetter)
        {
            bestScore = candEval.score;
            bestRawDmg = candEval.bestRawDmg;
            bestLevel = candLevel;
            bestStatTotal = candStatTotal;
            bestSlot = i;
            bestEval = candEval;
        }
    }

    if (staged)
    {
        gBattleMons[battler] = sSavedSwitchMon;
        gBattlerPartyIndexes[battler] = savedPartyIndex;
        gBattleStruct->battlerState[battler].notOnField = savedNotOnField;
        gAiLogicData->abilities[battler] = savedAbility;
        gAiLogicData->items[battler] = savedItem;
        gAiLogicData->holdEffects[battler] = savedHoldEffect;
        gAiLogicData->moveLimitations[battler] = savedMoveLimits;
        gAiLogicData->speedStats[battler] = savedSpeed;
        gAiLogicData->switchInCalc = savedSwitchInCalc;
        gAiLogicData->aiCalcInProgress = savedAiCalc;
    }

    if (bestSlot == PARTY_SLOT_NONE
     && switchType != SWITCH_MID_BATTLE_OPTIONAL
     && aceFallback != PARTY_SLOT_NONE
     && CountUsablePartyMons(battler) <= aceCount)
    {
        bestSlot = aceFallback;
    }

    if (outBestEval != NULL && bestSlot != PARTY_SLOT_NONE)
        *outBestEval = bestEval;

    return bestSlot;
}

/*
 * Returns TRUE if battler has a high-impact active move it should stay in to click
 * (fresh Protect while partner threatens KO on the threat, fast Fake Out / speed
 * control / screen / redirect / safe pivot).
 */
static bool32 ShouldStayInForDoublesUtilityOrProtect(
    enum BattlerId battler,
    const struct DoublesSlotEval *curEval)
{
    u32 limitations = gAiLogicData->moveLimitations[battler];
    enum BattlerId partner = GetPartnerBattler(battler);
    enum BattlerId threatFoe = curEval->primaryThreatFoe;
    bool32 partnerThreatensKo = FALSE;
    enum Ability ability = gAiLogicData->abilities[battler];
    enum HoldEffect holdEffect = gAiLogicData->holdEffects[battler];
    bool32 sashOrSturdy = (gBattleMons[battler].hp == gBattleMons[battler].maxHP
        && (ability == ABILITY_STURDY
         || (holdEffect == HOLD_EFFECT_FOCUS_SASH
             && !(gFieldStatuses & STATUS_FIELD_MAGIC_ROOM)
             && ability != ABILITY_KLUTZ)));

    if (IsBattlerAlive(partner) && threatFoe < gBattlersCount && IsBattlerAlive(threatFoe))
    {
        u32 threatHp = gBattleMons[threatFoe].hp;
        if (threatHp > 0 && GetBestDmgFromBattler(partner, threatFoe, AI_ATTACKING) * 100u >= threatHp * 85u)
            partnerThreatensKo = TRUE;
    }

    // Intact Sash/Sturdy mon with meaningful offense should spend its Sash instead of hard-switching.
    if (sashOrSturdy && curEval->bestSelfPct >= 45u)
        return TRUE;

    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        enum Move move = gBattleMons[battler].moves[m];
        enum BattleMoveEffects eff;
        bool32 outspeedsThreat;

        if (move == MOVE_NONE || gBattleMons[battler].pp[m] == 0)
            continue;
        if (IsMoveUnusable(m, move, limitations))
            continue;

        eff = GetMoveEffect(move);

        if (eff == EFFECT_PROTECT
         && gBattleMons[battler].volatiles.consecutiveMoveUses == 0
         && partnerThreatensKo)
        {
            return TRUE;
        }

        outspeedsThreat = (threatFoe >= gBattlersCount
            || !IsBattlerAlive(threatFoe)
            || sashOrSturdy
            || !curEval->foeFastOhko
            || IsDoublesMoveFaster(battler, threatFoe, move));

        if (!outspeedsThreat)
            continue;

        if (eff == EFFECT_FIRST_TURN_ONLY
         && IsBattlersFirstTurn(battler)
         && CanFakeOutImpactAnyFoe(battler, gFieldTimers.terrain))
            return TRUE;
        if (eff == EFFECT_TAILWIND && gSideTimers[GetBattlerSide(battler)].tailwindTimer == 0)
            return TRUE;
        if (eff == EFFECT_TRICK_ROOM && gFieldTimers.trickRoomTimer == 0)
            return TRUE;
        if (eff == EFFECT_FOLLOW_ME
         || eff == EFFECT_REFLECT
         || eff == EFFECT_LIGHT_SCREEN
         || (eff == EFFECT_AURORA_VEIL && (AI_GetWeather() & B_WEATHER_ICY_ANY)))
            return TRUE;
        // Slower Sleep or pivot moves only hold the mon in when it actually outspeeds or survives the turn.
        if (curEval->sumFoePct >= 105u
         && !sashOrSturdy
         && threatFoe < gBattlersCount
         && IsBattlerAlive(threatFoe)
         && !IsDoublesMoveFaster(battler, threatFoe, move))
            continue;
        if (IsBattleMoveStatus(move) && GetMoveNonVolatileStatus(move) == MOVE_EFFECT_SLEEP)
            return TRUE;
        if ((eff == EFFECT_HIT_ESCAPE || eff == EFFECT_PARTING_SHOT) && HasHealthyBenchMon(battler))
            return TRUE;
    }

    return FALSE;
}

/*
 * Evaluates fair-play Doubles 2v2 bad-matchup voluntary switching.
 * Triggers only when current mon faces severe 2-foe pressure (fast OHKO or
 * high damage with poor progress), has HP worth preserving, has a genuinely
 * 2-foe-safe switch-in with clear board gain, and neither double-switches nor ping-pongs.
 */
static bool32 ShouldSwitchForDoublesBadPosition(enum BattlerId battler)
{
    enum BattlerId partner;
    enum PartySlot bestSlot;
    struct DoublesSlotEval curEval;
    struct DoublesSlotEval switchEval;
    u32 curHp = gBattleMons[battler].hp;
    u32 maxHp = gBattleMons[battler].maxHP;
    enum Ability ability = gAiLogicData->abilities[battler];
    bool32 caseABad;
    bool32 caseBBad;
    bool32 caseCBad;
    bool32 caseDBad;
    bool32 trigger = FALSE;

    // Reset per-battle cooldown tracking cleanly at Turn 0 of each new battle.
    if (gBattleTurnCounter == 0 && sDoublesSwitchLastSeenTurn != 0)
    {
        for (u32 b = 0; b < MAX_BATTLERS_COUNT; b++)
            sLastDoublesVolSwitchTurn[b] = DOUBLES_SWITCH_TURN_NONE;
    }
    sDoublesSwitchLastSeenTurn = gBattleTurnCounter;

    if (!IsDoubleBattle())
        return FALSE;
    if (!(gAiThinkingStruct->aiFlags[battler] & AI_FLAG_SMART_SWITCHING))
        return FALSE;
    if (GetActiveGimmick(battler) == GIMMICK_DYNAMAX)
        return FALSE;
    if (maxHp == 0)
        return FALSE;

    // Only preserve mons with meaningful HP left (>=50%, or >=25% with Regenerator).
    if (curHp < maxHp / 2u && !(ability == ABILITY_REGENERATOR && curHp >= maxHp / 4u))
        return FALSE;

    // Do not throw away active stat boosts.
    if (AnyUsefulStatIsRaised(battler))
        return FALSE;

    // Never double-switch both active slots on the same turn.
    partner = GetPartnerBattler(battler);
    if (BattlersShareParty(battler, partner)
     && (gAiLogicData->shouldSwitch & (1u << partner)))
        return FALSE;

    // Anti-ping-pong cooldown: prevent switching the same slot back-to-back turns
    // (sLastDoublesVolSwitchTurn stores gBattleTurnCounter + 1, with 0 meaning none).
    if (gBattleTurnCounter > 0
     && sLastDoublesVolSwitchTurn[battler] != DOUBLES_SWITCH_TURN_NONE
     && gBattleTurnCounter + 1u <= sLastDoublesVolSwitchTurn[battler] + 1u)
        return FALSE;

    // Fast O(1) evaluation of active mon using precomputed simulatedDmg (0 AI_CalcDamage calls).
    EvaluateLoadedDoublesPosition(battler, FALSE, SWITCH_MID_BATTLE_OPTIONAL, NULL, AI_GetWeather(), gFieldTimers.terrain, &curEval);

    // Stay in if current mon can fast-OHKO a foe itself.
    if (curEval.selfFastOhko)
        return FALSE;

    // Avoid yanking a freshly switched-in mon on its very first active turn unless fast-OHKO'd.
    if (gBattleTurnCounter > 0 && IsBattlersFirstTurn(battler) && !curEval.foeFastOhko)
        return FALSE;

    // Gate bench search strictly behind genuinely endangered active-mon states so safe turns
    // incur zero bench evaluations.
    caseABad = curEval.foeFastOhko;
    caseBBad = (!caseABad
        && (curEval.maxFoePct >= DOUBLES_SWITCH_BAD_SINGLE_PCT
         || curEval.sumFoePct >= DOUBLES_SWITCH_BAD_SUM_PCT
         || curEval.worstTypeMatchup >= UQ_4_12(4.0))
        && curEval.bestSelfPct < 42u);
    caseCBad = (!caseABad && !caseBBad
        && ability == ABILITY_REGENERATOR
        && curHp <= (maxHp * 65u) / 100u
        && (curEval.maxFoePct >= 60u || curEval.sumFoePct >= 95u));
    caseDBad = (!caseABad && !caseBBad && !caseCBad
        && (curEval.maxFoePct >= 65u || curEval.sumFoePct >= 105u)
        && curEval.bestSelfPct < 45u);

    if (!caseABad && !caseBBad && !caseCBad && !caseDBad)
        return FALSE;

    // Do not switch out if battler itself would die to own hazards on re-entry.
    {
        u32 ownHazard = ComputeSwitchHazardDamage(battler, NULL);
        u32 effectiveReentryHp = (ability == ABILITY_REGENERATOR) ? ((curHp * 4u) / 3u) : curHp;
        if (ownHazard >= effectiveReentryHp)
            return FALSE;
    }

    if (ShouldStayInForDoublesUtilityOrProtect(battler, &curEval))
        return FALSE;

    // Select the best 2-foe-safe switch-in specifically for this voluntary escape.
    bestSlot = FindBestDoublesSwitchIn(battler, SWITCH_MID_BATTLE_OPTIONAL, &switchEval);
    if (bestSlot == PARTY_SLOT_NONE || bestSlot >= PARTY_SIZE)
        return FALSE;

    if (!switchEval.canSurviveEntry || switchEval.foeFastOhko)
        return FALSE;

    // Require a healthy bench receiver (or an immunity) with meaningful presence on the board.
    if (switchEval.hpPct < 45u && !switchEval.hasImmuneMatch)
        return FALSE;
    if (switchEval.bestSelfPct < 35u && !switchEval.selfFastOhko && !switchEval.hasEntryUtility)
        return FALSE;
    // Do not hard-switch into a slower 2HKO death trap unless Fake Out / Intimidate / utility
    // cushions it, or we are escaping a guaranteed fast OHKO with a strong counter-threat (>=65%).
    if (switchEval.foeFastTwoHko
     && !switchEval.hasEntryUtility
     && !(curEval.foeFastOhko && switchEval.bestSelfPct >= 65u))
        return FALSE;

    // Case A: Facing a faster/priority OHKO with a genuinely safe bench resist/immune mon.
    if (caseABad)
    {
        u32 safeSingle = switchEval.hasImmuneMatch ? DOUBLES_SWITCH_FAST_OHKO_IMMUNE_PCT : DOUBLES_SWITCH_FAST_OHKO_SAFE_PCT;
        u32 safeSum = switchEval.hasImmuneMatch ? DOUBLES_SWITCH_FAST_OHKO_IMMUNE_SUM : DOUBLES_SWITCH_FAST_OHKO_SAFE_SUM;

        if (switchEval.maxFoePct <= safeSingle
         && switchEval.sumFoePct <= safeSum
         && switchEval.score >= curEval.score + 50)
        {
            trigger = TRUE;
        }
    }
    // Case B: Severe 2-foe pressure (or 4x weak) with weak offense (<42%) into a strong safe counter.
    else if (caseBBad
          && switchEval.maxFoePct <= 42u
          && switchEval.sumFoePct <= 75u
          && (switchEval.bestSelfPct >= 45u || switchEval.selfFastOhko || switchEval.hasEntryUtility)
          && switchEval.score >= curEval.score + 55)
    {
        trigger = TRUE;
    }
    // Case C: Regenerator HP-recovery pivot under pressure into a safe switch-in.
    else if (caseCBad
          && switchEval.maxFoePct <= 48u
          && switchEval.sumFoePct <= 80u
          && switchEval.score >= curEval.score + 35)
    {
        trigger = TRUE;
    }
    // Case D: Safe Intimidate / Fake Out / weather-terrain disruption pivot under heavy threat.
    else if (caseDBad
          && switchEval.hasEntryUtility
          && switchEval.maxFoePct <= 42u
          && switchEval.sumFoePct <= 75u
          && switchEval.score >= curEval.score + 50)
    {
        trigger = TRUE;
    }

    if (trigger)
    {
        gAiLogicData->mostSuitableMonId[battler] = bestSlot;
        if (!gAiLogicData->aiPredictionInProgress)
            sLastDoublesVolSwitchTurn[battler] = gBattleTurnCounter + 1u;
    }

    return trigger;
}

bool32 CustomAiBattle_ShouldSwitchForTactics(enum BattlerId battler)
{
    if (!IsBattlerAlive(battler))
        return FALSE;

    // Final Perish Song turn (timer == 0) while an opposing battler is Perish-trapped:
    // switch out deterministically so the foe faints while our mon survives.
    if (gBattleMons[battler].volatiles.perishSong
     && gBattleMons[battler].volatiles.perishSongTimer == 0
     && gAiLogicData->abilities[battler] != ABILITY_SOUNDPROOF
     && IsAnyFoePerishTrapped(battler)
     && HasHealthyBenchMon(battler))
    {
        return TRUE;
    }

    if (ShouldSwitchForDoublesBadPosition(battler))
        return TRUE;

    return FALSE;
}

enum PartySlot CustomAiBattle_GetPrioritySwitchIn(enum BattlerId battler, enum SwitchType switchType)
{
    enum BattlerId partner;
    enum BattlerId battlerIn1 = 0, battlerIn2 = 0;
    struct Pokemon *party;
    s32 lastId;

    if (!IsDoubleBattle())
        return PARTY_SLOT_NONE;

    // Priority 1: Commander Tatsugiri next to an active Dondozo.
    if (!(switchType == SWITCH_MID_BATTLE_OPTIONAL && gBattleMons[battler].species == SPECIES_DONDOZO))
    {
        partner = GetPartnerBattler(battler);
        if (IsBattlerAlive(partner)
         && gBattleStruct->monToSwitchIntoId[partner] == PARTY_SLOT_NONE
         && GetBattlerTrainer(battler) == GetBattlerTrainer(partner)
         && gBattleMons[partner].species == SPECIES_DONDOZO
         && gBattleStruct->battlerState[partner].commanderSpecies == SPECIES_NONE)
        {
            GetActiveBattlerIds(battler, &battlerIn1, &battlerIn2);
            party = GetBattlerParty(battler);
            lastId = GetAILastPartyIndex(battler);

            for (enum PartySlot i = PARTY_SLOT_0; i < lastId && i < PARTY_SIZE; i++)
            {
                if (!IsMonValidAndAliveForBattle(&party[i]))
                    continue;
                if (IsPartyMonOnFieldOrChosenToSwitch(battler, i, battlerIn1, battlerIn2))
                    continue;
                if (IsPartyMonPlannedToBeSwitchedInByPartner(i, battler))
                    continue;
                if (GetMonAbility(&party[i]) == ABILITY_COMMANDER)
                    return i;
            }
        }
    }

    // Priority 2: 2-foe-aware Doubles switch-in ranking for post-KO and forced pivot switches
    // (voluntary bad-position switches query FindBestDoublesSwitchIn directly so upstream's
    // SWITCH_MID_BATTLE_OPTIONAL triggers stay undisturbed).
    if (switchType != SWITCH_MID_BATTLE_OPTIONAL
     && (gAiThinkingStruct->aiFlags[battler] & AI_FLAG_SMART_MON_CHOICES))
        return FindBestDoublesSwitchIn(battler, switchType, NULL);

    return PARTY_SLOT_NONE;
}
