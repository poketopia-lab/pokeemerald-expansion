#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "battle_ai_switch.h"
#include "battle_ai_util.h"
#include "battle_controllers.h"
#include "battle_gimmick.h"
#include "battle_setup.h"
#include "battle_terastal.h"
#include "battle_util.h"
#include "data.h"
#include "event_data.h"
#include "item.h"
#include "pokemon.h"
#include "random.h"
#include "test_runner.h"
#include "constants/abilities.h"
#include "constants/battle_ai.h"
#include "constants/battle_move_effects.h"
#include "constants/flags.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/abilities.h"
#include "custom/ai_battle.h"
#include "custom/ai_team_select.h"
#include "custom/balance.h"
#include "custom/colosseum.h"
#include "custom/mgba_ext.h"
#include "custom/passive.h"
#include "custom/team_preview.h"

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
        if (party[i].hp == 0 || party[i].maxHP == 0)
            continue;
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
         && !IsBurnImmuneAbility(CustomPassive_AiGetPassive(battler))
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
                        s32 prio = GetBattleMovePriorityInternal(battler, gAiLogicData->abilities[battler], move, CUSTOM_PASSIVE_AI_QUERY());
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

    // 2c. Simple Beam -> ally setup / Stored Power sweeper (normal-only overwrite; skip protected abilities, existing Simple, Good as Gold, and Substitute).
    if (effect == EFFECT_OVERWRITE_ABILITY && GetMoveOverwriteAbility(move) == ABILITY_SIMPLE)
    {
        if (!gBattleMons[battlerDef].volatiles.substitute
         && !IsProtectedAllyAbility(partnerAbility)
         && !AI_HasAbility(battlerDef, ABILITY_SIMPLE)
         && !AI_HasAbility(battlerDef, ABILITY_GOOD_AS_GOLD)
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
    if (effect == EFFECT_BEAT_UP && !IsSubstituteProtectedInternal(battlerAtk, battlerDef, gAiLogicData->abilities[battlerAtk], move, CUSTOM_PASSIVE_AI_QUERY()))
    {
        u32 aliveHits = CountBeatUpHits(battlerAtk);
        if (aliveHits > 0
         && (u32)gAiLogicData->simulatedDmg[battlerAtk][battlerDef][moveIdx].maximum * aliveHits < partnerHp
         && dmgToPartner * aliveHits < (partnerHp * 45u) / 100u
         && !DoesBattlerIgnoreAbilityChecks(battlerAtk, gAiLogicData->abilities[battlerAtk], move))
        {
            if ((AI_HasAbility(battlerDef, ABILITY_STAMINA) && gBattleMons[battlerDef].statStages[STAT_DEF] < MAX_STAT_STAGE)
             || (AI_HasAbility(battlerDef, ABILITY_RATTLED) && gBattleMons[battlerDef].statStages[STAT_SPEED] < MAX_STAT_STAGE)
             || (AI_HasAbility(battlerDef, ABILITY_WEAK_ARMOR)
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
     && !IsSubstituteProtectedInternal(battlerAtk, battlerDef, gAiLogicData->abilities[battlerAtk], move, CUSTOM_PASSIVE_AI_QUERY())
     && (dmgToPartner > 0 || GetMovePower(move) <= 65))
    {
        SetTypeBeforeUsingMoveInternal(move, battlerAtk, gAiLogicData->abilities[battlerAtk], gAiLogicData->holdEffects[battlerAtk], CUSTOM_PASSIVE_AI_QUERY());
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
            if (AI_HasAbility(battlerDef, ABILITY_STEAM_ENGINE)
             && (moveType == TYPE_WATER || moveType == TYPE_FIRE)
             && effectiveness > UQ_4_12(0.0)
             && gBattleMons[battlerDef].statStages[STAT_SPEED] < MAX_STAT_STAGE)
            {
                return baseScore + GOOD_EFFECT + DECENT_EFFECT;
            }

            if (AI_HasAbility(battlerDef, ABILITY_WATER_COMPACTION)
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

/*
 * Computes entry hazard damage (Stealth Rock, Steelsurge, Spikes) for battler's
 * current gBattleMons[battler] / gAiLogicData profile, plus Toxic Spikes exposure.
 */
static u32 ComputeSwitchHazardDamage(enum BattlerId battler, bool32 *outToxicSpikes)
{
    enum HoldEffect holdEffect = gAiLogicData->holdEffects[battler];
    enum BattleSide side = GetBattlerSide(battler);
    bool32 ignoreItem = ((gFieldStatuses & STATUS_FIELD_MAGIC_ROOM) || AI_HasAbility(battler, ABILITY_KLUTZ));
    bool32 hasBoots = (!ignoreItem && holdEffect == HOLD_EFFECT_HEAVY_DUTY_BOOTS);
    u32 maxHp = gBattleMons[battler].maxHP;
    u32 dmg = 0;

    if (outToxicSpikes != NULL)
        *outToxicSpikes = FALSE;

    if (AI_HasAbility(battler, ABILITY_MAGIC_GUARD) || hasBoots)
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
         && !AI_HasAbility(battler, ABILITY_IMMUNITY)
#if CUSTOM_ABILITIES
         && !AI_HasAbility(battler, ABILITY_CUSTOM_VENOM_CLOAK)
#endif
         && !AI_HasAbility(battler, ABILITY_POISON_HEAL)
         && !AI_HasAbility(battler, ABILITY_COMATOSE)
         && !AI_HasAbility(battler, ABILITY_PURIFYING_SALT)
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
    s8 prio;

    if (AI_HasAbility(atk, ABILITY_PRANKSTER)
     || AI_HasAbility(atk, ABILITY_GALE_WINGS)
     || AI_HasAbility(atk, ABILITY_TRIAGE)
     || AI_HasAbility(atk, ABILITY_STALL)
     || AI_HasAbility(atk, ABILITY_MYCELIUM_MIGHT)
     || AI_HasAbility(def, ABILITY_STALL)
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
 * defensive type-absorbing/immunity abilities (normal and AI-known passive) without
 * peeking hidden info.
 */
static uq4_12_t GetFairPlayTypeEffOnDef(enum Type atkType, enum BattlerId defBattler, enum Ability defAbility)
{
    uq4_12_t mod1, mod2;
    u32 combined;
    enum Ability defPassive = CustomPassive_AiGetPassive(defBattler);

    if (atkType == TYPE_NONE || atkType >= NUMBER_OF_MON_TYPES)
        return UQ_4_12(1.0);

    switch (atkType)
    {
    case TYPE_GROUND:
        if (defAbility == ABILITY_LEVITATE || defAbility == ABILITY_EARTH_EATER || defAbility == ABILITY_EELEVATE
         || defPassive == ABILITY_LEVITATE || defPassive == ABILITY_EARTH_EATER || defPassive == ABILITY_EELEVATE
         || CustomAbilities_IsAirborne(defAbility) || CustomAbilities_IsAirborne(defPassive))
            return UQ_4_12(0.0);
        break;
#if CUSTOM_ABILITIES
    case TYPE_POISON:
        if (CustomAbilities_AbsorbsPoison(defAbility) || CustomAbilities_AbsorbsPoison(defPassive))
            return UQ_4_12(0.0);
        break;
#endif
    case TYPE_WATER:
        if (defAbility == ABILITY_WATER_ABSORB || defAbility == ABILITY_STORM_DRAIN || defAbility == ABILITY_DRY_SKIN
         || defPassive == ABILITY_WATER_ABSORB || defPassive == ABILITY_STORM_DRAIN || defPassive == ABILITY_DRY_SKIN)
            return UQ_4_12(0.0);
        break;
    case TYPE_FIRE:
        if (defAbility == ABILITY_FLASH_FIRE || defAbility == ABILITY_WELL_BAKED_BODY
         || defPassive == ABILITY_FLASH_FIRE || defPassive == ABILITY_WELL_BAKED_BODY)
            return UQ_4_12(0.0);
        break;
    case TYPE_ELECTRIC:
        if (defAbility == ABILITY_VOLT_ABSORB || defAbility == ABILITY_LIGHTNING_ROD || defAbility == ABILITY_MOTOR_DRIVE
         || defPassive == ABILITY_VOLT_ABSORB || defPassive == ABILITY_LIGHTNING_ROD || defPassive == ABILITY_MOTOR_DRIVE)
            return UQ_4_12(0.0);
        break;
    case TYPE_GRASS:
        if (defAbility == ABILITY_SAP_SIPPER || defPassive == ABILITY_SAP_SIPPER)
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
    if (combined < UQ_4_12(2.0) && (defAbility == ABILITY_WONDER_GUARD || defPassive == ABILITY_WONDER_GUARD))
        return UQ_4_12(0.0);
    if ((atkType == TYPE_FIRE || atkType == TYPE_ICE) && (defAbility == ABILITY_THICK_FAT || defPassive == ABILITY_THICK_FAT))
        combined >>= 1;
    if (atkType == TYPE_FIRE && (defAbility == ABILITY_WATER_BUBBLE || defPassive == ABILITY_WATER_BUBBLE))
        combined >>= 1;
#if CUSTOM_ABILITIES
    if (atkType == TYPE_FLYING && (defAbility == ABILITY_CUSTOM_TEMPEST_VEIL || defPassive == ABILITY_CUSTOM_TEMPEST_VEIL))
        combined >>= 1;
    if ((atkType == TYPE_DARK || atkType == TYPE_GHOST)
     && (defAbility == ABILITY_CUSTOM_LUNAR_GUARD || defPassive == ABILITY_CUSTOM_LUNAR_GUARD))
        combined = ((u32)combined * (u32)UQ_4_12(0.65)) >> 12;
#endif

    return (uq4_12_t)combined;
}

/*
 * Returns TRUE if an incoming Intimidate safely lowers foe's Attack without
 * triggering Defiant, Competitive, Contrary, or Mirror Armor.
 */
static bool32 CheckIntimidateVsFoe(enum BattlerId foe, bool32 *outBackfires)
{
    enum HoldEffect foeHold = gAiLogicData->holdEffects[foe];

    if (outBackfires != NULL)
        *outBackfires = FALSE;

    if (!IsBattlerAlive(foe)
     || gBattleMons[foe].volatiles.substitute
     || foeHold == HOLD_EFFECT_CLEAR_AMULET
     || (gSideStatuses[GetBattlerSide(foe)] & SIDE_STATUS_MIST))
        return FALSE;

    if (AI_HasAbility(foe, ABILITY_CLEAR_BODY)
     || AI_HasAbility(foe, ABILITY_WHITE_SMOKE)
     || AI_HasAbility(foe, ABILITY_FULL_METAL_BODY)
     || AI_HasAbility(foe, ABILITY_HYPER_CUTTER)
     || AI_HasAbility(foe, ABILITY_INNER_FOCUS)
#if CUSTOM_ABILITIES
     || AI_HasAbility(foe, ABILITY_CUSTOM_IRON_WILL)
#endif
     || AI_HasAbility(foe, ABILITY_OWN_TEMPO)
     || AI_HasAbility(foe, ABILITY_OBLIVIOUS)
     || AI_HasAbility(foe, ABILITY_SCRAPPY))
        return FALSE;

    if (AI_HasAbility(foe, ABILITY_DEFIANT)
     || AI_HasAbility(foe, ABILITY_COMPETITIVE)
     || AI_HasAbility(foe, ABILITY_CONTRARY)
     || AI_HasAbility(foe, ABILITY_MIRROR_ARMOR))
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

            if ((!DoesBattlerIgnoreAbilityChecks(foe, gAiLogicData->abilities[foe], move)
              && GetFairPlayTypeEffOnDef(GetMoveType(move), defBattler, gAiLogicData->abilities[defBattler]) == UQ_4_12(0.0))
             || (IsWindMove(move) && AI_HasSanitizedAbility(foe, defBattler, move, ABILITY_WIND_RIDER)))
            {
                anyBlockedImmune = TRUE;
                continue;
            }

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
            if (moveEff == UQ_4_12(0.0)
             || (IsWindMove(move) && AI_HasSanitizedAbility(foe, defBattler, move, ABILITY_WIND_RIDER)))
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
        u32 baseAtk = GetSpeciesBaseAttack(foeSpecies);
        u32 baseSpA = GetSpeciesBaseSpAttack(foeSpecies);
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
        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;
        if (AI_HasAbility(foe, ABILITY_ARMOR_TAIL)
         || AI_HasAbility(foe, ABILITY_DAZZLING)
         || AI_HasAbility(foe, ABILITY_QUEENLY_MAJESTY))
            return FALSE;
    }

    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;
        if (!IS_BATTLER_OF_TYPE(foe, TYPE_GHOST)
         && !AI_HasAbility(foe, ABILITY_INNER_FOCUS)
#if CUSTOM_ABILITIES
         && !AI_HasAbility(foe, ABILITY_CUSTOM_IRON_WILL)
#endif
         && !AI_HasAbility(foe, ABILITY_SHIELD_DUST))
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
    enum HoldEffect holdEffect = gAiLogicData->holdEffects[battler];
    u32 limitations = isSwitchInCandidate ? 0u : gAiLogicData->moveLimitations[battler];
    bool32 hasIntimidate = (isSwitchInCandidate && AI_HasAbility(battler, ABILITY_INTIMIDATE));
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
        && (CustomAbilities_AiHasSturdy(battler, gAiLogicData->abilities[battler])
         || (holdEffect == HOLD_EFFECT_FOCUS_SASH
             && !(gFieldStatuses & STATUS_FIELD_MAGIC_ROOM)
             && !AI_HasAbility(battler, ABILITY_KLUTZ))));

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
            u32 foeBaseAtk = GetSpeciesBaseAttack(gBattleMons[foe].species);
            u32 foeBaseSpA = GetSpeciesBaseSpAttack(gBattleMons[foe].species);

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
                && (CustomAbilities_AiHasSturdy(foe, gAiLogicData->abilities[foe])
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
 * Returns TRUE if ability alters or suppresses field weather upon switching in.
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

/*
 * Returns TRUE if ability sets a field terrain upon switching in.
 */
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

/*
 * Evaluates one bench mon already staged inside a save/restore transaction
 * against both alive opposing battlers in Doubles under post-switch weather/terrain.
 */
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

    // Minimal fast staging: read unencrypted gAiPartyData fields when already populated
    // (avoids 3-4 encrypted BoxPokemon GetMonData decryptions per bench candidate).
    {
        enum BattleTrainer trainer = GetBattlerTrainer(battler);
        const struct AiPartyMon *rec = &gAiPartyData->mons[trainer][monIndex];

        memset(dst, 0, sizeof(*dst));
        dst->species = (rec->species != SPECIES_NONE) ? rec->species : GetMonData(mon, MON_DATA_SPECIES);
        dst->item = (rec->species != SPECIES_NONE) ? rec->item : GetMonData(mon, MON_DATA_HELD_ITEM);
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
        if (rec->species != SPECIES_NONE && rec->ability != ABILITY_NONE)
        {
            dst->ability = rec->ability;
#if TESTING
            if (gTestRunnerEnabled && TestRunner_Battle_GetForcedAbility(trainer, monIndex))
                dst->ability = TestRunner_Battle_GetForcedAbility(trainer, monIndex);
#endif
            dst->types[0] = GetSpeciesType(dst->species, 0);
            dst->types[1] = GetSpeciesType(dst->species, 1);
            dst->types[2] = TYPE_MYSTERY;
        }
        else
        {
            CopyMonAbilityAndTypesToBattleMon(battler, mon);
        }
    }
    ability = dst->ability;
    gAiLogicData->abilities[battler] = ability;
    gAiLogicData->items[battler] = dst->item;
    gAiLogicData->holdEffects[battler] = GetItemHoldEffect(dst->item);
    gAiLogicData->moveLimitations[battler] = 0u;
    {
        enum Ability passive = AI_ResolveBenchPassive(battler, monIndex, dst->species, ability, mon);
        CustomPassive_AiSetBattlerPassive(battler, passive);
        gAiLogicData->speedStats[battler] = GetBattlerTotalSpeedStatInternal(
            battler, ability, gAiLogicData->holdEffects[battler], CUSTOM_PASSIVE_AI_QUERY());
        gAiLogicData->switchInCalc = TRUE;

        weather = (IsSwitchinWeatherAbility(ability) || IsSwitchinWeatherAbility(passive)) ? AI_GetSwitchinWeather(battler) : baseWeather;
        terrain = (IsSwitchinTerrainAbility(ability) || IsSwitchinTerrainAbility(passive)) ? AI_GetSwitchinTerrain(battler) : baseTerrain;
    }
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
    enum Ability savedPassive = CustomPassive_AiGetPassive(battler);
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

        if (party[i].hp == 0 || party[i].maxHP == 0)
            continue;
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
        CustomPassive_AiSetBattlerPassive(battler, savedPassive);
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
    enum HoldEffect holdEffect = gAiLogicData->holdEffects[battler];
    bool32 sashOrSturdy = (gBattleMons[battler].hp == gBattleMons[battler].maxHP
        && (CustomAbilities_AiHasSturdy(battler, gAiLogicData->abilities[battler])
         || (holdEffect == HOLD_EFFECT_FOCUS_SASH
             && !(gFieldStatuses & STATUS_FIELD_MAGIC_ROOM)
             && !AI_HasAbility(battler, ABILITY_KLUTZ))));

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
    bool32 hasRegenerator = AI_HasAbility(battler, ABILITY_REGENERATOR);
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
    if (gAiLogicData->aiPredictionInProgress)
        return FALSE;
    if (!(gAiThinkingStruct->aiFlags[battler] & AI_FLAG_SMART_SWITCHING))
        return FALSE;
    if (GetActiveGimmick(battler) == GIMMICK_DYNAMAX)
        return FALSE;
    if (maxHp == 0)
        return FALSE;

    // Only preserve mons with meaningful HP left (>=50%, or >=25% with Regenerator).
    if (curHp < maxHp / 2u && !(hasRegenerator && curHp >= maxHp / 4u))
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
        && hasRegenerator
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
        u32 effectiveReentryHp = hasRegenerator ? ((curHp * 4u) / 3u) : curHp;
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

/*
 * Returns TRUE if ability blocks opposing priority moves targeting the side
 * without disabling the user's own side's priority moves.
 */
static bool32 IsPriorityBlockingAbility(enum Ability ability)
{
    return (ability == ABILITY_ARMOR_TAIL
         || ability == ABILITY_DAZZLING
         || ability == ABILITY_QUEENLY_MAJESTY);
}

/*
 * Maps switch-in weather abilities to their primary B_WEATHER_* bit, or
 * B_WEATHER_NONE for non-weather abilities.
 */
static u32 GetAbilityWeatherBit(enum Ability ability)
{
    switch (ability)
    {
    case ABILITY_DRIZZLE:
    case ABILITY_PRIMORDIAL_SEA:
        return B_WEATHER_RAIN;
    case ABILITY_DROUGHT:
    case ABILITY_DESOLATE_LAND:
    case ABILITY_ORICHALCUM_PULSE:
        return B_WEATHER_SUN;
    case ABILITY_SAND_STREAM:
        return B_WEATHER_SANDSTORM;
    case ABILITY_SNOW_WARNING:
        return B_WEATHER_SNOW;
    default:
        return B_WEATHER_NONE;
    }
}

/*
 * Maps switch-in terrain abilities to their B_TERRAIN_* identifier, or
 * B_TERRAIN_NONE for non-terrain abilities.
 */
static u32 GetAbilityTerrainId(enum Ability ability)
{
    switch (ability)
    {
    case ABILITY_PSYCHIC_SURGE:
        return B_TERRAIN_PSYCHIC;
    case ABILITY_GRASSY_SURGE:
        return B_TERRAIN_GRASSY;
    case ABILITY_ELECTRIC_SURGE:
    case ABILITY_HADRON_ENGINE:
        return B_TERRAIN_ELECTRIC;
    case ABILITY_MISTY_SURGE:
        return B_TERRAIN_MISTY;
    default:
        return B_TERRAIN_NONE;
    }
}

/*
 * Computes effective move priority for battlerAtk under current terrain/HP/ability
 * without running full turn-order simulation.
 */
static s32 GetEffectiveMovePriorityFast(enum BattlerId battlerAtk, enum Move move, u32 terrain)
{
    s32 prio;

    if (move == MOVE_NONE)
        return 0;

    prio = GetMovePriority(move);

    if (AI_HasAbility(battlerAtk, ABILITY_PRANKSTER) && IsBattleMoveStatus(move))
        prio += 1;
    if (AI_HasAbility(battlerAtk, ABILITY_GALE_WINGS)
     && GetMoveType(move) == TYPE_FLYING
     && gBattleMons[battlerAtk].hp == gBattleMons[battlerAtk].maxHP)
        prio += 1;
    if (AI_HasAbility(battlerAtk, ABILITY_TRIAGE) && IsHealingMove(move))
        prio += 3;

    if (move == MOVE_GRASSY_GLIDE && terrain == B_TERRAIN_GRASSY && AI_IsBattlerGrounded(battlerAtk))
        prio += 1;

    return prio;
}

/*
 * Returns TRUE if battler's side already blocks opposing priority moves against
 * battler (via Psychic Terrain when grounded, or an active priority-blocking ally).
 */
static bool32 IsSideProtectedFromPriority(enum BattlerId battler, u32 terrain)
{
    if (terrain == B_TERRAIN_PSYCHIC && AI_IsBattlerGrounded(battler))
        return TRUE;

    for (enum BattlerId ally = 0; ally < gBattlersCount; ally++)
    {
        if (!IsBattlerAlly(ally, battler) || !IsBattlerAlive(ally))
            continue;
        if (IsPriorityBlockingAbility(gAiLogicData->abilities[ally])
         || IsPriorityBlockingAbility(CustomPassive_AiGetPassive(ally)))
            return TRUE;
    }

    return FALSE;
}

/*
 * Returns TRUE if battler can currently be flinched by an opposing Fake Out
 * under the active terrain and side abilities.
 */
static bool32 IsBattlerVulnerableToFakeOut(enum BattlerId battler, u32 terrain)
{
    enum HoldEffect hold;

    if (!IsBattlerAlive(battler))
        return FALSE;
    if (IS_BATTLER_OF_TYPE(battler, TYPE_GHOST))
        return FALSE;
    if (gBattleMons[battler].volatiles.substitute)
        return FALSE;

    hold = gAiLogicData->holdEffects[battler];
    if (AI_HasAbility(battler, ABILITY_INNER_FOCUS)
#if CUSTOM_ABILITIES
     || AI_HasAbility(battler, ABILITY_CUSTOM_IRON_WILL)
#endif
     || AI_HasAbility(battler, ABILITY_SHIELD_DUST))
        return FALSE;
    if (hold == HOLD_EFFECT_COVERT_CLOAK
     && !(gFieldStatuses & STATUS_FIELD_MAGIC_ROOM)
     && !AI_HasAbility(battler, ABILITY_KLUTZ))
        return FALSE;
    if (IsSideProtectedFromPriority(battler, terrain))
        return FALSE;

    return TRUE;
}

/*
 * Returns TRUE if a status move represents high-impact Doubles setup or speed/board
 * control (Trick Room, Tailwind, Redirection, Sleep, Screens, or Stat Setup).
 */
static bool32 IsHighImpactStatusMove(enum Move move)
{
    enum BattleMoveEffects eff;

    if (move == MOVE_NONE || !IsBattleMoveStatus(move))
        return FALSE;

    eff = GetMoveEffect(move);
    if (eff == EFFECT_TRICK_ROOM
     || eff == EFFECT_TAILWIND
     || eff == EFFECT_FOLLOW_ME
     || eff == EFFECT_AURORA_VEIL
     || eff == EFFECT_REFLECT
     || eff == EFFECT_LIGHT_SCREEN
     || eff == EFFECT_YAWN
     || eff == EFFECT_BELLY_DRUM
     || eff == EFFECT_GEOMANCY
     || eff == EFFECT_NO_RETREAT
     || eff == EFFECT_CLANGOROUS_SOUL
     || eff == EFFECT_TIDY_UP
     || eff == EFFECT_GROWTH)
        return TRUE;

    if (GetMoveNonVolatileStatus(move) == MOVE_EFFECT_SLEEP)
        return TRUE;

    if (IsStatRaisingMove(move))
        return TRUE;

    return FALSE;
}

/*
 * Returns TRUE if battler visibly benefits from the active weather (speed/power
 * ability or weather-boosted STAB/move using fair-play GetMovesArray).
 */
static bool32 DoesBattlerBenefitFromWeather(enum BattlerId battler, u32 weather)
{
    enum Move *moves;
    u32 limitations;

    if (weather == B_WEATHER_NONE || !IsBattlerAlive(battler))
        return FALSE;

    if (weather & B_WEATHER_RAIN)
    {
        if (AI_HasAbility(battler, ABILITY_SWIFT_SWIM)
         || AI_HasAbility(battler, ABILITY_RAIN_DISH)
         || AI_HasAbility(battler, ABILITY_DRY_SKIN)
         || AI_HasAbility(battler, ABILITY_HYDRATION))
            return TRUE;
    }
    else if (weather & B_WEATHER_SUN)
    {
        if (AI_HasAbility(battler, ABILITY_CHLOROPHYLL)
         || AI_HasAbility(battler, ABILITY_SOLAR_POWER)
         || AI_HasAbility(battler, ABILITY_ORICHALCUM_PULSE)
         || AI_HasAbility(battler, ABILITY_PROTOSYNTHESIS)
         || AI_HasAbility(battler, ABILITY_FLOWER_GIFT)
#if CUSTOM_ABILITIES
         || AI_HasAbility(battler, ABILITY_CUSTOM_SOLAR_BLOOM)
#endif
         )
            return TRUE;
    }
    else if (weather & B_WEATHER_SANDSTORM)
    {
        if (AI_HasAbility(battler, ABILITY_SAND_RUSH)
         || AI_HasAbility(battler, ABILITY_SAND_FORCE)
         || AI_HasAbility(battler, ABILITY_SAND_VEIL))
            return TRUE;
    }
    else if (weather & B_WEATHER_ICY_ANY)
    {
        if (AI_HasAbility(battler, ABILITY_SLUSH_RUSH)
         || AI_HasAbility(battler, ABILITY_ICE_BODY)
         || AI_HasAbility(battler, ABILITY_SNOW_CLOAK))
            return TRUE;
    }

    moves = GetMovesArray(battler);
    limitations = gAiLogicData->moveLimitations[battler];
    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        enum Move mv = moves[m];
        enum Type mvType;

        if (mv == MOVE_NONE || mv == MOVE_UNAVAILABLE || IsMoveUnusable(m, mv, limitations))
            continue;
        mvType = GetMoveType(mv);
        if ((weather & B_WEATHER_RAIN) && !IsBattleMoveStatus(mv)
         && (mvType == TYPE_WATER || mv == MOVE_HURRICANE || mv == MOVE_THUNDER)
         && GetMovePower(mv) >= 75u)
            return TRUE;
        if ((weather & B_WEATHER_SUN) && !IsBattleMoveStatus(mv)
         && ((mvType == TYPE_FIRE && GetMovePower(mv) >= 75u) || GetMoveEffect(mv) == EFFECT_SOLAR_BEAM))
            return TRUE;
        if ((weather & B_WEATHER_ICY_ANY)
         && (GetMoveEffect(mv) == EFFECT_AURORA_VEIL || mv == MOVE_BLIZZARD))
            return TRUE;
    }

    return FALSE;
}

/*
 * Returns TRUE if battler visibly benefits from the active terrain.
 */
static bool32 DoesBattlerBenefitFromTerrain(enum BattlerId battler, u32 terrain)
{
    enum Move *moves;
    u32 limitations;

    if (terrain == B_TERRAIN_NONE || !IsBattlerAlive(battler))
        return FALSE;

    if (terrain == B_TERRAIN_ELECTRIC
     && (AI_HasAbility(battler, ABILITY_QUARK_DRIVE)
      || AI_HasAbility(battler, ABILITY_HADRON_ENGINE)
      || AI_HasAbility(battler, ABILITY_SURGE_SURFER)))
        return TRUE;

    if (!AI_IsBattlerGrounded(battler))
        return FALSE;

    moves = GetMovesArray(battler);
    limitations = gAiLogicData->moveLimitations[battler];
    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        enum Move mv = moves[m];
        enum Type mvType;

        if (mv == MOVE_NONE || mv == MOVE_UNAVAILABLE || IsMoveUnusable(m, mv, limitations))
            continue;
        if (IsBattleMoveStatus(mv))
            continue;
        mvType = GetMoveType(mv);
        if (terrain == B_TERRAIN_PSYCHIC && (mv == MOVE_EXPANDING_FORCE || (mvType == TYPE_PSYCHIC && GetMovePower(mv) >= 75u)))
            return TRUE;
        if (terrain == B_TERRAIN_GRASSY && (mv == MOVE_GRASSY_GLIDE || (mvType == TYPE_GRASS && GetMovePower(mv) >= 75u)))
            return TRUE;
        if (terrain == B_TERRAIN_ELECTRIC && (mv == MOVE_RISING_VOLTAGE || (mvType == TYPE_ELECTRIC && GetMovePower(mv) >= 75u)))
            return TRUE;
    }

    return FALSE;
}

/*
 * Finds the moveset slot index (0..3) of move on battler, or MAX_MON_MOVES if absent.
 */
static u32 FindBattlerMoveSlot(enum BattlerId battler, enum Move move)
{
    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        if (gBattleMons[battler].moves[m] == move)
            return m;
    }
    return MAX_MON_MOVES;
}

/*
 * Evaluates a single specific bench party slot for battler in Doubles with full
 * save/restore isolation (avoids scanning the entire bench for targeted disruption switches).
 */
static bool32 EvaluateSingleBenchDoublesSlot(
    enum BattlerId battler,
    enum PartySlot slot,
    enum SwitchType switchType,
    struct DoublesSlotEval *outEval)
{
    struct Pokemon *party = GetBattlerParty(battler);
    enum BattlerId battlerIn1 = 0, battlerIn2 = 0;
    enum PartySlot savedPartyIndex;
    u32 savedNotOnField;
    u32 savedAiCalc;
    u32 savedSwitchInCalc;
    enum Ability savedAbility;
    enum Ability savedPassive;
    enum Item savedItem;
    enum HoldEffect savedHoldEffect;
    u32 savedMoveLimits;
    u32 savedSpeed;
    u32 baseWeather;
    u32 baseTerrain;

    if (slot == PARTY_SLOT_NONE || slot >= PARTY_SIZE || outEval == NULL)
        return FALSE;
    if (!IsMonValidAndAliveForBattle(&party[slot]))
        return FALSE;

    GetActiveBattlerIds(battler, &battlerIn1, &battlerIn2);
    if (IsPartyMonOnFieldOrChosenToSwitch(battler, slot, battlerIn1, battlerIn2))
        return FALSE;
    if (IsPartyMonPlannedToBeSwitchedInByPartner(slot, battler))
        return FALSE;
    if (switchType == SWITCH_MID_BATTLE_OPTIONAL && IsAceMon(battler, slot))
        return FALSE;

    savedPartyIndex = gBattlerPartyIndexes[battler];
    savedNotOnField = gBattleStruct->battlerState[battler].notOnField;
    savedAiCalc = gAiLogicData->aiCalcInProgress;
    savedSwitchInCalc = gAiLogicData->switchInCalc;
    savedAbility = gAiLogicData->abilities[battler];
    savedPassive = CustomPassive_AiGetPassive(battler);
    savedItem = gAiLogicData->items[battler];
    savedHoldEffect = gAiLogicData->holdEffects[battler];
    savedMoveLimits = gAiLogicData->moveLimitations[battler];
    savedSpeed = gAiLogicData->speedStats[battler];
    baseWeather = AI_GetWeather();
    baseTerrain = gFieldTimers.terrain;

    sSavedSwitchMon = gBattleMons[battler];
    EvaluateStagedBenchDoublesCandidate(battler, slot, &party[slot], switchType, baseWeather, baseTerrain, outEval);

    gBattleMons[battler] = sSavedSwitchMon;
    gBattlerPartyIndexes[battler] = savedPartyIndex;
    gBattleStruct->battlerState[battler].notOnField = savedNotOnField;
    gAiLogicData->abilities[battler] = savedAbility;
    CustomPassive_AiSetBattlerPassive(battler, savedPassive);
    gAiLogicData->items[battler] = savedItem;
    gAiLogicData->holdEffects[battler] = savedHoldEffect;
    gAiLogicData->moveLimitations[battler] = savedMoveLimits;
    gAiLogicData->speedStats[battler] = savedSpeed;
    gAiLogicData->switchInCalc = savedSwitchInCalc;
    gAiLogicData->aiCalcInProgress = savedAiCalc;

    return TRUE;
}

/*
 * Lightweight, fair-play 2v2 board & bench tactical summary shared across
 * Phase A (team shields, redirection, protect), Phase B (disruption switches &
 * cycle-reload pivots), and Phase C (public opponent bench awareness, lock combos,
 * and anti-overkill/anti-Protect middle-ground targeting).
 * Never inspects the player's queued turn choice.
 */
struct DoublesBoardContext
{
    bool8 foeCanFakeOut[MAX_BATTLERS_COUNT];
    bool8 foeHasSpreadAtk[MAX_BATTLERS_COUNT];
    bool8 foeHasPriorityThreat[MAX_BATTLERS_COUNT];
    bool8 foeHasProtect[MAX_BATTLERS_COUNT];
    bool8 foeHasWideGuard[MAX_BATTLERS_COUNT];
    bool8 foeHasHighImpactStatus[MAX_BATTLERS_COUNT];
    bool8 foeHasTrickRoom[MAX_BATTLERS_COUNT];
    bool8 foeHasSleepOrRedirect[MAX_BATTLERS_COUNT];
    bool8 foeWeatherBenefit[MAX_BATTLERS_COUNT];
    bool8 foeTerrainBenefit[MAX_BATTLERS_COUNT];
    u16 foeMaxSpreadDmgOnSelf[MAX_BATTLERS_COUNT];
    u16 foeMaxSpreadDmgOnPartner[MAX_BATTLERS_COUNT];
    u16 foeMaxPrioDmgOnSelf[MAX_BATTLERS_COUNT];
    u16 foeMaxPrioDmgOnPartner[MAX_BATTLERS_COUNT];
    u16 foeMaxSingleDmgOnPartner[MAX_BATTLERS_COUNT];
    u16 foeWaterDmgOnPartner[MAX_BATTLERS_COUNT];
    u16 foeElectricDmgOnPartner[MAX_BATTLERS_COUNT];
    u8 spreadThreatFoeCount;
    bool8 anyFoeCanFakeOut:1;
    bool8 anyFoeHasPriorityThreat:1;
    bool8 anyFoeWeatherBenefit:1;
    bool8 anyFoeTerrainBenefit:1;
    bool8 anyFoeWaterThreatOnPartner:1;
    bool8 anyFoeElectricThreatOnPartner:1;
    bool8 partnerFacesNonWaterFastOhko:1;
    bool8 partnerFacesNonElecFastOhko:1;
    bool8 hasSelfFastKillOnField:1;
    bool8 ownBenchScanned:1;
    bool8 oppBenchScanned:1;
    bool8 partnerRoleScanned:1;

    enum BattlerId partner;
    bool8 partnerAlive:1;
    bool8 partnerAlreadyChose:1;
    bool8 partnerIsSwitching:1;
    bool8 partnerAlreadyProtecting:1;
    bool8 partnerUsingWideGuard:1;
    bool8 partnerUsingQuickGuard:1;
    bool8 partnerHighValueTurn:1;
    bool8 partnerSettingFieldOrSetup:1;
    bool8 partnerReliesOnPriority:1;
    bool8 partnerVulnerableToFakeOut:1;
    enum Move partnerChosenMove;
    enum BattlerId partnerChosenTarget;

    enum PartySlot selfPriorityBlockSlot;
    enum PartySlot selfPsychicSurgeSlot;
    enum PartySlot selfWeatherCounterSlot;
    enum PartySlot selfTerrainCounterSlot;
    enum PartySlot selfStormDrainSlot;
    enum PartySlot selfLightningRodSlot;
    enum PartySlot selfGhostSlot;

    u32 oppBenchWeatherMask;
    u8 oppBenchTerrainMask;
    bool8 oppBenchHasPriorityBlock:1;
    bool8 oppBenchHasWaterAbsorb:1;
    bool8 oppBenchHasElectricAbsorb:1;
    bool8 oppBenchHasTrueElecAbsorb:1;
    bool8 oppBenchHasFireAbsorb:1;
    bool8 oppBenchHasGroundImmune:1;
    bool8 oppBenchHasGhost:1;
    bool8 oppBenchHasFairy:1;
    enum Move lastPartnerMove;
    enum BattlerId lastPartnerTarget;
    u8 lastPartnerAlreadyChose;
};

/*
 * Applies one publicly known opponent bench ability (normal or revealed passive)
 * into DoublesBoardContext threat flags.
 */
static void RecordPublicOppBenchAbility(struct DoublesBoardContext *ctx, enum Ability publicAbility)
{
    u32 wBit;
    u32 tId;

    if (publicAbility == ABILITY_NONE)
        return;

    wBit = GetAbilityWeatherBit(publicAbility);
    if (wBit != B_WEATHER_NONE)
        ctx->oppBenchWeatherMask |= wBit;

    tId = GetAbilityTerrainId(publicAbility);
    if (tId != B_TERRAIN_NONE)
        ctx->oppBenchTerrainMask |= (u8)(1u << tId);

    if (IsPriorityBlockingAbility(publicAbility) || publicAbility == ABILITY_PSYCHIC_SURGE)
        ctx->oppBenchHasPriorityBlock = TRUE;

    switch (publicAbility)
    {
    case ABILITY_STORM_DRAIN:
    case ABILITY_WATER_ABSORB:
    case ABILITY_DRY_SKIN:
        ctx->oppBenchHasWaterAbsorb = TRUE;
        break;
    case ABILITY_LIGHTNING_ROD:
    case ABILITY_VOLT_ABSORB:
    case ABILITY_MOTOR_DRIVE:
        ctx->oppBenchHasElectricAbsorb = TRUE;
        ctx->oppBenchHasTrueElecAbsorb = TRUE;
        break;
    case ABILITY_FLASH_FIRE:
    case ABILITY_WELL_BAKED_BODY:
        ctx->oppBenchHasFireAbsorb = TRUE;
        break;
    case ABILITY_LEVITATE:
    case ABILITY_EARTH_EATER:
    case ABILITY_EELEVATE:
#if CUSTOM_ABILITIES
    case ABILITY_CUSTOM_TEMPEST_VEIL:
#endif
        ctx->oppBenchHasGroundImmune = TRUE;
        break;
    default:
        break;
    }
}

/*
 * Classifies public ability/type tags of an opposing bench mon into ctx.
 * Only inspects revealed abilities (gAiPartyData / omniscient) or public species types;
 * never peeks hidden abilities or moves of unseen non-omniscient opponent mons.
 */
static void RecordPublicOppBenchMon(struct DoublesBoardContext *ctx, enum Species species, enum Ability publicAbility, enum Ability publicPassive)
{
    enum Type t0, t1;

    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return;

    t0 = GetSpeciesType(species, 0);
    t1 = GetSpeciesType(species, 1);

    if (t0 == TYPE_GHOST || t1 == TYPE_GHOST)
        ctx->oppBenchHasGhost = TRUE;
    if (t0 == TYPE_FAIRY || t1 == TYPE_FAIRY)
        ctx->oppBenchHasFairy = TRUE;
    if (t0 == TYPE_GROUND || t1 == TYPE_GROUND)
        ctx->oppBenchHasElectricAbsorb = TRUE;
    if (t0 == TYPE_FLYING || t1 == TYPE_FLYING)
        ctx->oppBenchHasGroundImmune = TRUE;

    // If ability is unrevealed (e.g. unseen Team Preview mon in non-omniscient mode),
    // only use a species' unique innate ability when it has no alternate abilities.
    if (publicAbility == ABILITY_NONE)
    {
        enum Ability a0 = GetSpeciesAbility(species, 0);
        enum Ability a1 = GetSpeciesAbility(species, 1);
        enum Ability a2 = GetSpeciesAbility(species, 2);

        if (a0 != ABILITY_NONE
         && (a1 == ABILITY_NONE || a1 == a0)
         && (a2 == ABILITY_NONE || a2 == a0))
            publicAbility = a0;
    }

    RecordPublicOppBenchAbility(ctx, publicAbility);
    RecordPublicOppBenchAbility(ctx, publicPassive);
}

/*
 * Per-battler EWRAM cache for DoublesBoardContext so repeated move-score hooks
 * within the same turn/state pay O(1) instead of rescanning parties/moves.
 */
struct DoublesBoardCacheKey
{
    u16 turn;
    u16 weather;
    u8 terrain;
    u8 partnerSwitch;
    u16 activeHpSum;
    u16 speciesHash;
    u32 selfMoveLimits;
};

static EWRAM_DATA struct DoublesBoardContext sBoardCtxCache[MAX_BATTLERS_COUNT];
static EWRAM_DATA struct DoublesBoardCacheKey sBoardCtxKey[MAX_BATTLERS_COUNT];
static EWRAM_DATA u8 sBoardCtxValidMask;

/*
 * Updates only the cheap O(1) partner-decision fields of a cached DoublesBoardContext
 * when turn/field/HP/species are unchanged between ShouldSwitch and ChooseMoveOrAction.
 */
static void RefreshPartnerDecisionInContext(enum BattlerId battler, struct DoublesBoardContext *ctx)
{
    enum BattlerId partner = ctx->partner;
    u32 terrain = gFieldTimers.terrain;
    bool32 alreadyChose;
    enum Move pMove;
    enum BattlerId pTgt;

    if (!ctx->partnerAlive)
        return;

    alreadyChose = (!IsThinkingBeforePartner(battler, partner) && !gAiLogicData->partnerMoveSimulation);
    pMove = gAiLogicData->partnerMove;
    pTgt = alreadyChose ? gAiBattleData->chosenTarget[partner] : MAX_BATTLERS_COUNT;
    if (ctx->lastPartnerMove == pMove
     && ctx->lastPartnerTarget == pTgt
     && ctx->lastPartnerAlreadyChose == (u8)alreadyChose)
        return;

    ctx->lastPartnerMove = pMove;
    ctx->lastPartnerTarget = pTgt;
    ctx->lastPartnerAlreadyChose = (u8)alreadyChose;

    ctx->partnerAlreadyProtecting = FALSE;
    ctx->partnerUsingWideGuard = FALSE;
    ctx->partnerUsingQuickGuard = FALSE;
    ctx->partnerChosenMove = MOVE_NONE;
    ctx->partnerChosenTarget = MAX_BATTLERS_COUNT;
    ctx->partnerAlreadyChose = alreadyChose;
    ctx->partnerIsSwitching = ((gAiLogicData->shouldSwitch & (1u << partner)) != 0);
    ctx->partnerChosenMove = ctx->partnerIsSwitching ? MOVE_NONE : pMove;
    if (ctx->partnerAlreadyChose && !ctx->partnerIsSwitching)
        ctx->partnerChosenTarget = pTgt;

    if (ctx->partnerChosenMove != MOVE_NONE)
    {
        enum BattleMoveEffects pEff = GetMoveEffect(ctx->partnerChosenMove);
        if (pEff == EFFECT_PROTECT)
        {
            enum ProtectMethod pm = GetMoveProtectMethod(ctx->partnerChosenMove);
            if (pm == PROTECT_WIDE_GUARD)
                ctx->partnerUsingWideGuard = TRUE;
            else if (pm == PROTECT_QUICK_GUARD)
                ctx->partnerUsingQuickGuard = TRUE;
            else if (pm != PROTECT_CRAFTY_SHIELD && pm != PROTECT_MAT_BLOCK)
                ctx->partnerAlreadyProtecting = TRUE;
        }
        if (IsHighImpactStatusMove(ctx->partnerChosenMove))
        {
            ctx->partnerHighValueTurn = TRUE;
            ctx->partnerSettingFieldOrSetup = TRUE;
        }
        if (GetEffectiveMovePriorityFast(partner, ctx->partnerChosenMove, terrain) > 0
         && pEff != EFFECT_PROTECT
         && pEff != EFFECT_FOLLOW_ME
         && pEff != EFFECT_HELPING_HAND)
        {
            ctx->partnerReliesOnPriority = TRUE;
        }
    }
}

/*
 * Scans own bench slots lazily for Phase B tactical disruption counters.
 * Called only when an active-field disruption trigger is already present.
 */
static void ScanOwnBenchForContext(enum BattlerId battler, struct DoublesBoardContext *ctx)
{
    struct Pokemon *party;
    s32 lastId;
    enum BattlerId in1 = 0, in2 = 0;
    u32 weather = AI_GetWeather();
    u32 terrain = gFieldTimers.terrain;

    if (ctx->ownBenchScanned)
        return;
    ctx->ownBenchScanned = TRUE;

    party = GetBattlerParty(battler);
    lastId = GetAILastPartyIndex(battler);
    GetActiveBattlerIds(battler, &in1, &in2);

    for (enum PartySlot i = PARTY_SLOT_0; i < lastId && i < PARTY_SIZE; i++)
    {
        enum Ability ab;
        enum Species sp;
        u32 wBit;
        u32 tId;

        if (party[i].hp == 0 || party[i].maxHP == 0)
            continue;
        if (!IsMonValidAndAliveForBattle(&party[i]))
            continue;
        if (IsPartyMonOnFieldOrChosenToSwitch(battler, i, in1, in2))
            continue;
        if (IsPartyMonPlannedToBeSwitchedInByPartner(i, battler))
            continue;
        if (IsAceMon(battler, i))
            continue;
        if (party[i].maxHP == 0 || (party[i].hp * 100u) / party[i].maxHP < 45u)
            continue;

        ab = GetMonAbility(&party[i]);
        sp = GetMonData(&party[i], MON_DATA_SPECIES);
        {
            enum Ability curAb = ab;
            enum Ability passive = AI_ResolveBenchPassive(battler, i, sp, ab, &party[i]);

            for (u32 pass = 0; ; pass++)
            {
                if (ctx->selfPriorityBlockSlot == PARTY_SLOT_NONE && IsPriorityBlockingAbility(curAb))
                    ctx->selfPriorityBlockSlot = i;
                if (ctx->selfPsychicSurgeSlot == PARTY_SLOT_NONE && curAb == ABILITY_PSYCHIC_SURGE)
                    ctx->selfPsychicSurgeSlot = i;

                wBit = GetAbilityWeatherBit(curAb);
                if (ctx->selfWeatherCounterSlot == PARTY_SLOT_NONE
                 && wBit != B_WEATHER_NONE
                 && weather != B_WEATHER_NONE
                 && (wBit & weather) == 0)
                    ctx->selfWeatherCounterSlot = i;

                tId = GetAbilityTerrainId(curAb);
                if (ctx->selfTerrainCounterSlot == PARTY_SLOT_NONE
                 && tId != B_TERRAIN_NONE
                 && terrain != B_TERRAIN_NONE
                 && tId != terrain)
                    ctx->selfTerrainCounterSlot = i;

                if (ctx->selfStormDrainSlot == PARTY_SLOT_NONE && curAb == ABILITY_STORM_DRAIN)
                    ctx->selfStormDrainSlot = i;
                if (ctx->selfLightningRodSlot == PARTY_SLOT_NONE && curAb == ABILITY_LIGHTNING_ROD)
                    ctx->selfLightningRodSlot = i;

                if (pass != 0 || passive == ABILITY_NONE)
                    break;
                curAb = passive;
            }
        }

        if (ctx->selfGhostSlot == PARTY_SLOT_NONE
         && sp != SPECIES_NONE && sp < NUM_SPECIES
         && (GetSpeciesType(sp, 0) == TYPE_GHOST || GetSpeciesType(sp, 1) == TYPE_GHOST))
            ctx->selfGhostSlot = i;
    }
}

/*
 * Scans public opponent bench slots lazily for Phase C bench-threat awareness.
 * Strictly fair-play: uses gAiPartyData revealed/omniscient entries first to
 * avoid encrypted GetMonData calls and never peeks unseen non-omniscient abilities.
 */
static void ScanOppBenchForContext(enum BattlerId battler, struct DoublesBoardContext *ctx)
{
    enum BattlerId sampleFoe = MAX_BATTLERS_COUNT;
    struct Pokemon *oppParty;
    enum BattleTrainer oppTrainer;
    enum BattlerId oppIn1 = 0, oppIn2 = 0;
    bool32 isOmniscient;
    bool32 isAbilityOmni;
    bool32 previewPublic;

    if (ctx->oppBenchScanned)
        return;
    ctx->oppBenchScanned = TRUE;

    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        if (!IsBattlerAlly(foe, battler) && IsBattlerAlive(foe))
        {
            sampleFoe = foe;
            break;
        }
    }
    if (sampleFoe >= gBattlersCount)
        return;

    isOmniscient = ((gAiThinkingStruct->aiFlags[battler] & AI_FLAG_OMNISCIENT) != 0);
    isAbilityOmni = (isOmniscient || (gAiThinkingStruct->aiFlags[battler] & AI_FLAG_ABILITY_OMNISCIENCE) != 0);
    previewPublic = CustomTeamPreview_IsBattleSessionActive();
    oppParty = GetBattlerParty(sampleFoe);
    oppTrainer = GetBattlerTrainer(sampleFoe);
    GetActiveBattlerIds(sampleFoe, &oppIn1, &oppIn2);

    for (enum PartySlot i = PARTY_SLOT_0; i < PARTY_SIZE; i++)
    {
        struct AiPartyMon *rec;
        enum Species sp = SPECIES_NONE;
        enum Ability pubAb = ABILITY_NONE;
        enum Ability pubPassive = ABILITY_NONE;

        if (oppParty[i].hp == 0 || oppParty[i].maxHP == 0)
            continue;
        if (i == gBattlerPartyIndexes[oppIn1] && IsBattlerAlive(oppIn1))
            continue;
        if (IsDoubleBattle() && i == gBattlerPartyIndexes[oppIn2] && IsBattlerAlive(oppIn2))
            continue;

        rec = &gAiPartyData->mons[oppTrainer][i];
        if (rec->wasSentInBattle)
        {
            sp = rec->species;
            pubAb = rec->ability;
            if (CUSTOM_PASSIVE_IS_MAYBE_ON())
            {
                if (isOmniscient || isAbilityOmni)
                    pubPassive = CustomPassive_GetPartySlotPassive(sampleFoe, (u8)i, sp, pubAb);
                else
                    pubPassive = CustomPassive_GetPublicOppPartyPassive(oppTrainer, i, sp, pubAb);
            }
        }
        else if (isOmniscient || isAbilityOmni)
        {
            sp = rec->species;
            pubAb = rec->ability;
            if (sp == SPECIES_NONE)
            {
                sp = GetMonData(&oppParty[i], MON_DATA_SPECIES);
                pubAb = GetMonAbility(&oppParty[i]);
            }
            if (CUSTOM_PASSIVE_IS_MAYBE_ON())
                pubPassive = CustomPassive_GetPartySlotPassive(sampleFoe, (u8)i, sp, pubAb);
        }
        else if (previewPublic || rec->species != SPECIES_NONE)
        {
            sp = (rec->species != SPECIES_NONE) ? rec->species : GetMonData(&oppParty[i], MON_DATA_SPECIES);
            pubAb = ABILITY_NONE;
        }

        if (sp != SPECIES_NONE)
            RecordPublicOppBenchMon(ctx, sp, pubAb, pubPassive);
    }
}

/*
 * Returns TRUE if two DoublesBoardCacheKey snapshots match (field-by-field
 * comparison avoids comparing compiler padding bytes).
 */
static inline bool32 BoardCacheKeysEqual(const struct DoublesBoardCacheKey *a, const struct DoublesBoardCacheKey *b)
{
    return (a->turn == b->turn
         && a->weather == b->weather
         && a->terrain == b->terrain
         && a->partnerSwitch == b->partnerSwitch
         && a->activeHpSum == b->activeHpSum
         && a->speciesHash == b->speciesHash
         && a->selfMoveLimits == b->selfMoveLimits);
}

/*
 * Lazily infers partner's turn value and priority reliance from its moveset
 * when needed by Phase A (Wide Guard / Quick Guard / Follow Me) or Phase B (B1).
 */
static void ScanPartnerRoleForContext(enum BattlerId battler, struct DoublesBoardContext *ctx)
{
    enum BattlerId partner = ctx->partner;
    u32 weather = AI_GetWeather();
    u32 terrain = gFieldTimers.terrain;
    u32 pLim;
    u32 prioAtkCount = 0;
    u32 totalAtkCount = 0;

    if (ctx->partnerRoleScanned)
        return;
    ctx->partnerRoleScanned = TRUE;

    if (!ctx->partnerAlive || ctx->partnerIsSwitching || ctx->partnerAlreadyProtecting)
        return;

    pLim = gAiLogicData->moveLimitations[partner];
    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        enum Move mv = gBattleMons[partner].moves[m];
        enum BattleMoveEffects eff;

        if (mv == MOVE_NONE || gBattleMons[partner].pp[m] == 0 || IsMoveUnusable(m, mv, pLim))
            continue;
        eff = GetMoveEffect(mv);
        if ((eff == EFFECT_TRICK_ROOM && gFieldTimers.trickRoomTimer == 0)
         || (eff == EFFECT_TAILWIND && gSideTimers[GetBattlerSide(partner)].tailwindTimer == 0)
         || (eff == EFFECT_AURORA_VEIL && (weather & B_WEATHER_ICY_ANY) && gSideTimers[GetBattlerSide(partner)].auroraVeilTimer == 0)
         || GetMoveNonVolatileStatus(mv) == MOVE_EFFECT_SLEEP
         || IsStatRaisingMove(mv))
        {
            ctx->partnerHighValueTurn = TRUE;
            ctx->partnerSettingFieldOrSetup = TRUE;
        }
        if (!IsBattleMoveStatus(mv))
        {
            totalAtkCount++;
            if (GetEffectiveMovePriorityFast(partner, mv, terrain) > 0)
                prioAtkCount++;
            for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
            {
                u32 foeHp;
                if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
                    continue;
                foeHp = gBattleMons[foe].hp;
                if (foeHp > 0 && gAiLogicData->simulatedDmg[partner][foe][m].median * 5u >= foeHp * 3u)
                    ctx->partnerHighValueTurn = TRUE;
            }
        }
    }
    if (ctx->partnerChosenMove == MOVE_NONE && totalAtkCount > 0 && prioAtkCount * 2u >= totalAtkCount)
        ctx->partnerReliesOnPriority = TRUE;
}

/*
 * Returns a cached fair-play DoublesBoardContext for battler (recomputing only
 * when turn, field, active mons, or partner switch changed; partner move updates
 * are applied in O(1); zero AI_CalcDamage calls).
 */
static struct DoublesBoardContext *GetDoublesBoardContext(
    enum BattlerId battler,
    bool32 needOwnBench,
    bool32 needOppBench)
{
    struct DoublesBoardCacheKey key = {0};
    struct DoublesBoardContext *ctx;
    u32 weather = AI_GetWeather();
    u32 terrain = gFieldTimers.terrain;
    enum BattlerId partner = GetPartnerBattler(battler);
    bool32 partnerCanBeHit;
    u16 hpSum = 0;
    u16 spHash = 0;

    for (enum BattlerId b = 0; b < gBattlersCount; b++)
    {
        hpSum += gBattleMons[b].hp;
        spHash ^= (u16)(gBattleMons[b].species << (b * 3u));
    }

    key.turn = gBattleTurnCounter;
    key.weather = (u16)weather;
    key.terrain = (u8)terrain;
    key.partnerSwitch = (u8)((gAiLogicData->shouldSwitch & (1u << partner)) != 0);
    key.activeHpSum = hpSum;
    key.speciesHash = spHash;
    key.selfMoveLimits = gAiLogicData->moveLimitations[battler];

    if (gBattleTurnCounter == 0 && (sBoardCtxValidMask & (1u << battler)) && sBoardCtxKey[battler].turn != 0)
        sBoardCtxValidMask = 0;

    ctx = &sBoardCtxCache[battler];
    if ((sBoardCtxValidMask & (1u << battler))
     && sBoardCtxKey[battler].speciesHash != 0
     && BoardCacheKeysEqual(&sBoardCtxKey[battler], &key))
    {
        RefreshPartnerDecisionInContext(battler, ctx);
        if (needOwnBench && !ctx->ownBenchScanned)
            ScanOwnBenchForContext(battler, ctx);
        if (needOppBench && !ctx->oppBenchScanned)
            ScanOppBenchForContext(battler, ctx);
        return ctx;
    }

    memset(ctx, 0, sizeof(*ctx));
    ctx->partner = partner;
    ctx->partnerChosenTarget = MAX_BATTLERS_COUNT;
    ctx->lastPartnerMove = MOVE_NONE;
    ctx->lastPartnerTarget = MAX_BATTLERS_COUNT;
    ctx->lastPartnerAlreadyChose = 0xFFu;
    ctx->selfPriorityBlockSlot = PARTY_SLOT_NONE;
    ctx->selfPsychicSurgeSlot = PARTY_SLOT_NONE;
    ctx->selfWeatherCounterSlot = PARTY_SLOT_NONE;
    ctx->selfTerrainCounterSlot = PARTY_SLOT_NONE;
    ctx->selfStormDrainSlot = PARTY_SLOT_NONE;
    ctx->selfLightningRodSlot = PARTY_SLOT_NONE;
    ctx->selfGhostSlot = PARTY_SLOT_NONE;

    if (!IsDoubleBattle() || !IsBattlerAlive(battler))
        return ctx;

    // 0. Check once whether battler itself has a guaranteed fast KO on either foe (zero divisions).
    {
        u32 lim = gAiLogicData->moveLimitations[battler];
        for (u32 m = 0; m < MAX_MON_MOVES && !ctx->hasSelfFastKillOnField; m++)
        {
            enum Move mv = gBattleMons[battler].moves[m];
            if (mv == MOVE_NONE || gBattleMons[battler].pp[m] == 0 || IsMoveUnusable(m, mv, lim) || IsBattleMoveStatus(mv))
                continue;
            for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
            {
                u32 foeHp;
                if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
                    continue;
                foeHp = gBattleMons[foe].hp;
                if (foeHp > 0
                 && gAiLogicData->simulatedDmg[battler][foe][m].median >= foeHp
                 && IsDoublesMoveFaster(battler, foe, mv))
                {
                    ctx->hasSelfFastKillOnField = TRUE;
                    break;
                }
            }
        }
    }

    // 1. Partner status, chosen move, and vulnerability (full moveset role scan is lazy).
    ctx->partnerAlive = IsBattlerAlive(partner);
    if (ctx->partnerAlive)
    {
        ctx->partnerVulnerableToFakeOut = IsBattlerVulnerableToFakeOut(partner, terrain);
        RefreshPartnerDecisionInContext(battler, ctx);
    }

    partnerCanBeHit = (ctx->partnerAlive && !ctx->partnerAlreadyProtecting && !ctx->partnerIsSwitching);

    // 2. Active opposing foes' threats (zero AI_CalcDamage calls).
    for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
    {
        enum Move *foeMoves;
        u32 foeLim;
        enum Ability foeAb;
        bool32 foeIncap;
        bool32 foeHasRedirectBypass;

        if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
            continue;

        foeAb = gAiLogicData->abilities[foe];
        foeIncap = IsBattlerIncapacitated(foe, foeAb);
        foeHasRedirectBypass = (AI_HasAbility(foe, ABILITY_STALWART) || AI_HasAbility(foe, ABILITY_PROPELLER_TAIL));

        if (weather != B_WEATHER_NONE && DoesBattlerBenefitFromWeather(foe, weather))
        {
            ctx->foeWeatherBenefit[foe] = TRUE;
            ctx->anyFoeWeatherBenefit = TRUE;
        }
        if (terrain != B_TERRAIN_NONE && DoesBattlerBenefitFromTerrain(foe, terrain))
        {
            ctx->foeTerrainBenefit[foe] = TRUE;
            ctx->anyFoeTerrainBenefit = TRUE;
        }

        if (foeIncap)
            continue;

        foeMoves = GetMovesArray(foe);
        foeLim = gAiLogicData->moveLimitations[foe];

        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            enum Move mv = foeMoves[m];
            enum BattleMoveEffects eff;
            enum MoveTarget tgt;
            s32 prio;

            if (mv == MOVE_NONE || mv == MOVE_UNAVAILABLE || IsMoveUnusable(m, mv, foeLim))
                continue;

            eff = GetMoveEffect(mv);

            if (IsBattleMoveStatus(mv))
            {
                // Fresh Protect / Wide Guard availability on foe.
                if (eff == EFFECT_PROTECT)
                {
                    enum ProtectMethod pm = GetMoveProtectMethod(mv);
                    if (pm == PROTECT_WIDE_GUARD)
                        ctx->foeHasWideGuard[foe] = TRUE;
                    else if (pm != PROTECT_QUICK_GUARD
                          && pm != PROTECT_CRAFTY_SHIELD
                          && pm != PROTECT_MAT_BLOCK
                          && gBattleMons[foe].volatiles.consecutiveMoveUses == 0)
                        ctx->foeHasProtect[foe] = TRUE;
                }
                else if (IsHighImpactStatusMove(mv))
                {
                    if (eff == EFFECT_TRICK_ROOM)
                    {
                        if (gFieldTimers.trickRoomTimer == 0)
                        {
                            ctx->foeHasTrickRoom[foe] = TRUE;
                            ctx->foeHasHighImpactStatus[foe] = TRUE;
                        }
                    }
                    else if (eff == EFFECT_TAILWIND)
                    {
                        if (gSideTimers[GetBattlerSide(foe)].tailwindTimer == 0)
                            ctx->foeHasHighImpactStatus[foe] = TRUE;
                    }
                    else
                    {
                        ctx->foeHasHighImpactStatus[foe] = TRUE;
                        if (eff == EFFECT_FOLLOW_ME || GetMoveNonVolatileStatus(mv) == MOVE_EFFECT_SLEEP)
                            ctx->foeHasSleepOrRedirect[foe] = TRUE;
                    }
                }

                if (AI_HasAbility(foe, ABILITY_PRANKSTER))
                {
                    tgt = GetMoveTarget(mv);
                    if (tgt != TARGET_USER && tgt != TARGET_USER_AND_ALLY && tgt != TARGET_ALLY)
                    {
                        ctx->foeHasPriorityThreat[foe] = TRUE;
                        ctx->anyFoeHasPriorityThreat = TRUE;
                    }
                }
                continue;
            }

            // Turn-1 Fake Out detection (strictly visible board + standard move knowledge).
            if (eff == EFFECT_FIRST_TURN_ONLY && IsBattlersFirstTurn(foe))
            {
                ctx->foeCanFakeOut[foe] = TRUE;
                ctx->anyFoeCanFakeOut = TRUE;
            }

            tgt = (mv == MOVE_EXPANDING_FORCE && terrain == B_TERRAIN_PSYCHIC && AI_IsBattlerGrounded(foe))
                ? TARGET_BOTH : GetMoveTarget(mv);
            prio = GetEffectiveMovePriorityFast(foe, mv, terrain);

            // Damaging move threat analysis using precomputed simulatedDmg (zero ARM7TDMI divisions).
            {
                u16 dmgSelf = gAiLogicData->simulatedDmg[foe][battler][m].median;
                u16 dmgPartner = partnerCanBeHit ? gAiLogicData->simulatedDmg[foe][partner][m].median : 0;
                u32 selfHp = gBattleMons[battler].hp;
                u32 partnerHp = partnerCanBeHit ? gBattleMons[partner].hp : 0;
                enum Type mvType = GetMoveType(mv);

                if (partnerCanBeHit && partnerHp > 0
                 && (u32)dmgPartner * 100u >= partnerHp * DOUBLES_SWITCH_FAST_OHKO_PCT
                 && IsDoublesMoveFaster(foe, partner, mv))
                {
                    if (mvType != TYPE_WATER || IsSpreadMove(tgt) || foeHasRedirectBypass || mv == MOVE_SNIPE_SHOT)
                        ctx->partnerFacesNonWaterFastOhko = TRUE;
                    if (mvType != TYPE_ELECTRIC || IsSpreadMove(tgt) || foeHasRedirectBypass || mv == MOVE_SNIPE_SHOT)
                        ctx->partnerFacesNonElecFastOhko = TRUE;
                }

                if (IsSpreadMove(tgt) && (tgt == TARGET_BOTH || tgt == TARGET_FOES_AND_ALLY))
                {
                    if (dmgSelf > ctx->foeMaxSpreadDmgOnSelf[foe])
                        ctx->foeMaxSpreadDmgOnSelf[foe] = dmgSelf;
                    if (dmgPartner > ctx->foeMaxSpreadDmgOnPartner[foe])
                        ctx->foeMaxSpreadDmgOnPartner[foe] = dmgPartner;
                    if ((selfHp > 0 && (u32)dmgSelf * 10u >= selfHp * 3u)
                     || (partnerHp > 0 && (u32)dmgPartner * 10u >= partnerHp * 3u))
                        ctx->foeHasSpreadAtk[foe] = TRUE;
                }
                else if (partnerCanBeHit && !foeHasRedirectBypass && mv != MOVE_SNIPE_SHOT)
                {
                    if (dmgPartner > ctx->foeMaxSingleDmgOnPartner[foe])
                        ctx->foeMaxSingleDmgOnPartner[foe] = dmgPartner;

                    if (mvType == TYPE_WATER && dmgPartner > ctx->foeWaterDmgOnPartner[foe])
                        ctx->foeWaterDmgOnPartner[foe] = dmgPartner;
                    if (mvType == TYPE_ELECTRIC && dmgPartner > ctx->foeElectricDmgOnPartner[foe])
                        ctx->foeElectricDmgOnPartner[foe] = dmgPartner;
                }

                if (prio > 0
                 && ((selfHp > 0 && (u32)dmgSelf * 2u >= selfHp)
                  || (partnerHp > 0 && (u32)dmgPartner * 2u >= partnerHp)))
                {
                    ctx->foeHasPriorityThreat[foe] = TRUE;
                    ctx->anyFoeHasPriorityThreat = TRUE;
                    if (dmgSelf > ctx->foeMaxPrioDmgOnSelf[foe])
                        ctx->foeMaxPrioDmgOnSelf[foe] = dmgSelf;
                    if (dmgPartner > ctx->foeMaxPrioDmgOnPartner[foe])
                        ctx->foeMaxPrioDmgOnPartner[foe] = dmgPartner;
                }
            }
        }

        if (ctx->foeHasSpreadAtk[foe])
            ctx->spreadThreatFoeCount++;
        if (partnerCanBeHit && gBattleMons[partner].hp > 0)
        {
            u32 pHp = gBattleMons[partner].hp;
            if ((u32)ctx->foeWaterDmgOnPartner[foe] * 20u >= pHp * 13u)
                ctx->anyFoeWaterThreatOnPartner = TRUE;
            if ((u32)ctx->foeElectricDmgOnPartner[foe] * 20u >= pHp * 13u)
                ctx->anyFoeElectricThreatOnPartner = TRUE;
        }
    }

    sBoardCtxKey[battler] = key;
    sBoardCtxValidMask |= (u8)(1u << battler);

    if (needOwnBench)
        ScanOwnBenchForContext(battler, ctx);
    if (needOppBench)
        ScanOppBenchForContext(battler, ctx);

    return ctx;
}

/*
 * Returns TRUE if battler can outspeed and flinch an active Fake Out foe itself
 * (so staying in to apply faster Fake Out pressure beats switching out).
 */
static bool32 HasFasterFakeOutPressure(enum BattlerId battler, const struct DoublesBoardContext *ctx)
{
    u32 limitations = gAiLogicData->moveLimitations[battler];

    if (!IsBattlersFirstTurn(battler))
        return FALSE;
    if (!CanFakeOutImpactAnyFoe(battler, gFieldTimers.terrain))
        return FALSE;

    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        enum Move mv = gBattleMons[battler].moves[m];
        if (mv == MOVE_NONE || gBattleMons[battler].pp[m] == 0 || IsMoveUnusable(m, mv, limitations))
            continue;
        if (GetMoveEffect(mv) != EFFECT_FIRST_TURN_ONLY)
            continue;
        for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
        {
            if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe) || !ctx->foeCanFakeOut[foe])
                continue;
            if (IsDoublesMoveFaster(battler, foe, mv))
                return TRUE;
        }
    }

    return FALSE;
}

/*
 * Returns TRUE if battler currently holds a usable Quick Guard move.
 */
static bool32 HasUsableQuickGuard(enum BattlerId battler)
{
    u32 limitations = gAiLogicData->moveLimitations[battler];

    for (u32 m = 0; m < MAX_MON_MOVES; m++)
    {
        enum Move mv = gBattleMons[battler].moves[m];
        if (mv == MOVE_NONE || gBattleMons[battler].pp[m] == 0 || IsMoveUnusable(m, mv, limitations))
            continue;
        if (GetMoveEffect(mv) == EFFECT_PROTECT && GetMoveProtectMethod(mv) == PROTECT_QUICK_GUARD)
            return TRUE;
    }

    return FALSE;
}

/*
 * Returns TRUE if battler has high back-line reload value when pivoting out
 * (Intimidate, Regenerator, Weather/Terrain setter, Priority Blocker, or spent Fake Out).
 */
static bool32 HasBacklineReloadValue(enum BattlerId battler)
{
    enum Ability ab = gAiLogicData->abilities[battler];
    enum Ability passive = CustomPassive_AiGetPassive(battler);
    u32 maxHp = gBattleMons[battler].maxHP;

    if (ab == ABILITY_INTIMIDATE
     || passive == ABILITY_INTIMIDATE
     || IsSwitchinWeatherAbility(ab)
     || IsSwitchinWeatherAbility(passive)
     || IsSwitchinTerrainAbility(ab)
     || IsSwitchinTerrainAbility(passive)
     || IsPriorityBlockingAbility(ab)
     || IsPriorityBlockingAbility(passive))
        return TRUE;

    if (AI_HasAbility(battler, ABILITY_REGENERATOR) && maxHp > 0 && gBattleMons[battler].hp * 4u <= maxHp * 3u)
        return TRUE;

    // A mon that already spent its Turn-1 Fake Out reloads Fake Out by pivoting out.
    if (!IsBattlersFirstTurn(battler))
    {
        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            enum Move mv = gBattleMons[battler].moves[m];
            if (mv != MOVE_NONE && gBattleMons[battler].pp[m] > 0 && GetMoveEffect(mv) == EFFECT_FIRST_TURN_ONLY)
                return TRUE;
        }
    }

    return FALSE;
}

/*
 * Phase B: Evaluates proactive back-line invalidation switches in Doubles:
 *   B1: Priority-blocker (Armor Tail / Queenly Majesty / Dazzling) or Psychic Surge
 *       switch-in to blank opposing Fake Out / lethal priority while partner acts.
 *   B2: Weather-war re-take switch-in (e.g. Drought into Rain, Drizzle into Sun).
 *   B3: Terrain-war re-take switch-in (e.g. Grassy Surge into Psychic Expanding Force).
 *   B4: Storm Drain / Lightning Rod switch-in redirecting lethal Water/Electric off partner.
 *   B5: Conservative Ghost switch-in dodging Fake Out + heavy second-foe pressure.
 * Gated strictly behind AI_FLAG_SMART_SWITCHING, anti-ping-pong cooldown, no double-switch,
 * and strict 2-foe entry survival checks on the targeted candidate slot only.
 */
static __attribute__((noinline)) bool32 ShouldSwitchForDoublesDisruption(enum BattlerId battler)
{
    struct DoublesBoardContext *ctx;
    struct DoublesSlotEval curEval;
    struct DoublesSlotEval candEval;
    enum PartySlot chosenSlot = PARTY_SLOT_NONE;
    enum BattlerId partner;
    u32 curHp = gBattleMons[battler].hp;
    u32 maxHp = gBattleMons[battler].maxHP;
    u32 curWeather = AI_GetWeather();
    u32 curTerrain = gFieldTimers.terrain;
    bool32 partnerUsesWeather;
    bool32 needB1;
    bool32 needB2;
    bool32 needB3;
    bool32 needB4Water;
    bool32 needB4Elec;
    bool32 needB5;

    if (!IsDoubleBattle())
        return FALSE;
    if (gAiLogicData->aiPredictionInProgress)
        return FALSE;
    if (!(gAiThinkingStruct->aiFlags[battler] & AI_FLAG_SMART_SWITCHING))
        return FALSE;
    if (GetActiveGimmick(battler) == GIMMICK_DYNAMAX)
        return FALSE;
    if (maxHp == 0 || curHp < maxHp / 3u)
        return FALSE;
    if (AnyUsefulStatIsRaised(battler))
        return FALSE;

    // Never double-switch both active slots on the same turn.
    partner = GetPartnerBattler(battler);
    if (BattlersShareParty(battler, partner) && (gAiLogicData->shouldSwitch & (1u << partner)))
        return FALSE;

    // Anti-ping-pong cooldown shared with ShouldSwitchForDoublesBadPosition.
    if (gBattleTurnCounter > 0
     && sLastDoublesVolSwitchTurn[battler] != DOUBLES_SWITCH_TURN_NONE
     && gBattleTurnCounter + 1u <= sLastDoublesVolSwitchTurn[battler] + 1u)
        return FALSE;

    // Avoid yanking a freshly switched-in mon on its very first mid-battle turn.
    if (gBattleTurnCounter > 0 && IsBattlersFirstTurn(battler))
        return FALSE;

    // Cheap pre-check before building DoublesBoardContext: if there is no active weather,
    // no active terrain, and no opposing mon can Fake Out / priority / Water / Electric,
    // no Phase B disruption trigger can fire.
    if (curWeather == B_WEATHER_NONE && curTerrain == B_TERRAIN_NONE)
    {
        bool32 anyPotentialTrigger = FALSE;
        for (enum BattlerId foe = 0; foe < gBattlersCount && !anyPotentialTrigger; foe++)
        {
            enum Move *foeMoves;
            u32 foeLim;
            if (IsBattlerAlly(foe, battler) || !IsBattlerAlive(foe))
                continue;
            if (AI_HasAbility(foe, ABILITY_PRANKSTER))
            {
                anyPotentialTrigger = TRUE;
                break;
            }
            foeMoves = GetMovesArray(foe);
            foeLim = gAiLogicData->moveLimitations[foe];
            for (u32 m = 0; m < MAX_MON_MOVES; m++)
            {
                enum Move mv = foeMoves[m];
                enum Type mvType;
                if (mv == MOVE_NONE || mv == MOVE_UNAVAILABLE || IsMoveUnusable(m, mv, foeLim))
                    continue;
                if (GetMoveEffect(mv) == EFFECT_FIRST_TURN_ONLY && IsBattlersFirstTurn(foe))
                {
                    anyPotentialTrigger = TRUE;
                    break;
                }
                if (!IsBattleMoveStatus(mv))
                {
                    mvType = GetMoveType(mv);
                    if (mvType == TYPE_WATER || mvType == TYPE_ELECTRIC || GetMovePriority(mv) > 0)
                    {
                        anyPotentialTrigger = TRUE;
                        break;
                    }
                }
            }
        }
        if (!anyPotentialTrigger)
            return FALSE;
    }

    // First inspect active-field threats ONLY (0 bench decryptions if no trigger exists).
    ctx = GetDoublesBoardContext(battler, FALSE, FALSE);
    if (ctx->hasSelfFastKillOnField)
        return FALSE;
    if (!ctx->anyFoeCanFakeOut
     && !ctx->anyFoeHasPriorityThreat
     && !ctx->anyFoeWeatherBenefit
     && !ctx->anyFoeTerrainBenefit
     && !ctx->anyFoeWaterThreatOnPartner
     && !ctx->anyFoeElectricThreatOnPartner)
        return FALSE;

    // Only scan own bench and partner role when an active disruption trigger is actually present.
    ctx = GetDoublesBoardContext(battler, TRUE, FALSE);
    if (ctx->anyFoeCanFakeOut || ctx->anyFoeHasPriorityThreat || ctx->anyFoeTerrainBenefit)
        ScanPartnerRoleForContext(battler, ctx);

    // Quick gate: exit immediately with zero bench staging if no matching counter exists.
    needB1 = ((ctx->anyFoeCanFakeOut || ctx->anyFoeHasPriorityThreat)
        && !IsSideProtectedFromPriority(battler, curTerrain)
        && ctx->partnerAlive
        && !ctx->partnerIsSwitching
        && !ctx->partnerAlreadyProtecting
        && ctx->partnerHighValueTurn
        && (ctx->partnerVulnerableToFakeOut || ctx->anyFoeHasPriorityThreat)
        && (ctx->selfPriorityBlockSlot != PARTY_SLOT_NONE
         || (ctx->selfPsychicSurgeSlot != PARTY_SLOT_NONE && !ctx->partnerReliesOnPriority))
        && !HasFasterFakeOutPressure(battler, ctx)
        && !HasUsableQuickGuard(battler));

    partnerUsesWeather = (DoesBattlerBenefitFromWeather(battler, curWeather)
        || (ctx->partnerAlive && DoesBattlerBenefitFromWeather(partner, curWeather)));
    needB2 = (ctx->anyFoeWeatherBenefit
        && !partnerUsesWeather
        && ctx->selfWeatherCounterSlot != PARTY_SLOT_NONE);

    needB3 = (ctx->anyFoeTerrainBenefit
        && !DoesBattlerBenefitFromTerrain(battler, curTerrain)
        && !(ctx->partnerAlive && DoesBattlerBenefitFromTerrain(partner, curTerrain))
        && ctx->selfTerrainCounterSlot != PARTY_SLOT_NONE);

    // Only trigger Storm Drain / Lightning Rod partner-save when partner is not also
    // fast-OHKO'd by an unredirectable move (e.g. Urshifu Close Combat).
    needB4Water = (ctx->anyFoeWaterThreatOnPartner
        && !ctx->partnerFacesNonWaterFastOhko
        && ctx->selfStormDrainSlot != PARTY_SLOT_NONE);
    needB4Elec = (ctx->anyFoeElectricThreatOnPartner
        && !ctx->partnerFacesNonElecFastOhko
        && ctx->selfLightningRodSlot != PARTY_SLOT_NONE);

    needB5 = (ctx->anyFoeCanFakeOut
        && IsBattlerVulnerableToFakeOut(battler, curTerrain)
        && ctx->selfGhostSlot != PARTY_SLOT_NONE
        && !HasFasterFakeOutPressure(battler, ctx)
        && !HasUsableQuickGuard(battler));

    if (!needB1 && !needB2 && !needB3 && !needB4Water && !needB4Elec && !needB5)
        return FALSE;

    // Evaluate active mon once (O(1) precomputed simulatedDmg): never give up a fast OHKO,
    // a fresh Protect+partner-KO stay-in, or an active utility/setter turn.
    EvaluateLoadedDoublesPosition(battler, FALSE, SWITCH_MID_BATTLE_OPTIONAL, NULL, curWeather, curTerrain, &curEval);
    if (curEval.selfFastOhko)
        return FALSE;
    if (ShouldStayInForDoublesUtilityOrProtect(battler, &curEval))
        return FALSE;
    {
        u32 ownHazard = ComputeSwitchHazardDamage(battler, NULL);
        if (ownHazard >= curHp)
            return FALSE;
    }

    // Do not switch out a mon that is itself our active Trick Room / Tailwind setter.
    {
        u32 lim = gAiLogicData->moveLimitations[battler];
        for (u32 m = 0; m < MAX_MON_MOVES; m++)
        {
            enum Move mv = gBattleMons[battler].moves[m];
            enum BattleMoveEffects eff;
            if (mv == MOVE_NONE || gBattleMons[battler].pp[m] == 0 || IsMoveUnusable(m, mv, lim))
                continue;
            eff = GetMoveEffect(mv);
            if ((eff == EFFECT_TRICK_ROOM && gFieldTimers.trickRoomTimer == 0)
             || (eff == EFFECT_TAILWIND && gSideTimers[GetBattlerSide(battler)].tailwindTimer == 0))
                return FALSE;
        }
    }

    // B1: Priority-blocker / Psychic Surge switch-in to protect partner's turn.
    if (needB1)
    {
        // Prefer Armor Tail / Queenly Majesty / Dazzling (never interferes with ally priority).
        if (ctx->selfPriorityBlockSlot != PARTY_SLOT_NONE
         && EvaluateSingleBenchDoublesSlot(battler, ctx->selfPriorityBlockSlot, SWITCH_MID_BATTLE_OPTIONAL, &candEval)
         && candEval.canSurviveEntry && !candEval.foeFastOhko
         && candEval.hpPct >= 45u && candEval.maxFoePct <= 60u && candEval.sumFoePct <= 95u)
        {
            chosenSlot = ctx->selfPriorityBlockSlot;
        }
        else if (ctx->selfPsychicSurgeSlot != PARTY_SLOT_NONE
              && !ctx->partnerReliesOnPriority
              && EvaluateSingleBenchDoublesSlot(battler, ctx->selfPsychicSurgeSlot, SWITCH_MID_BATTLE_OPTIONAL, &candEval)
              && candEval.canSurviveEntry && !candEval.foeFastOhko
              && candEval.hpPct >= 45u && candEval.maxFoePct <= 60u && candEval.sumFoePct <= 95u)
        {
            chosenSlot = ctx->selfPsychicSurgeSlot;
        }
    }

    // B2: Weather-war re-take switch-in (evaluated under the new post-switch weather).
    if (chosenSlot == PARTY_SLOT_NONE && needB2)
    {
        struct Pokemon *party = GetBattlerParty(battler);
        struct Pokemon *candMon = &party[ctx->selfWeatherCounterSlot];
        enum Ability candAb = GetMonAbility(candMon);
        enum Ability candPassive = AI_ResolveBenchPassive(
            battler, ctx->selfWeatherCounterSlot, GetMonData(candMon, MON_DATA_SPECIES), candAb, candMon);
        u32 newWeather = GetAbilityWeatherBit(candAb);
        u32 passiveWeather = GetAbilityWeatherBit(candPassive);
        bool32 hurtsPartner = FALSE;
        bool32 keepSelfForNewWeather = FALSE;

        // Pass 1 (passive) overwrites Pass 0 (normal) on switch-in matching AI_GetSwitchinWeather.
        if (passiveWeather != B_WEATHER_NONE)
            newWeather = passiveWeather;

        // Do not cripple partner's own main Water/Fire offense with opposing weather.
        if (ctx->partnerAlive && !ctx->partnerIsSwitching)
        {
            if ((newWeather & B_WEATHER_SUN) && HasDamagingMoveOfType(partner, TYPE_WATER))
                hurtsPartner = TRUE;
            if ((newWeather & B_WEATHER_RAIN) && HasDamagingMoveOfType(partner, TYPE_FIRE))
                hurtsPartner = TRUE;

            // Keep a mon that abuses the incoming weather (e.g. Chlorophyll) on field so its
            // non-abusing partner switches in the setter instead.
            if (IsThinkingBeforePartner(battler, partner)
             && DoesBattlerBenefitFromWeather(battler, newWeather)
             && !DoesBattlerBenefitFromWeather(partner, newWeather)
             && !AnyUsefulStatIsRaised(partner)
             && gBattleMons[partner].maxHP > 0
             && gBattleMons[partner].hp >= gBattleMons[partner].maxHP / 3u)
                keepSelfForNewWeather = TRUE;
        }

        if (!hurtsPartner
         && !keepSelfForNewWeather
         && EvaluateSingleBenchDoublesSlot(battler, ctx->selfWeatherCounterSlot, SWITCH_MID_BATTLE_OPTIONAL, &candEval)
         && candEval.canSurviveEntry && !candEval.foeFastOhko
         && candEval.hpPct >= 45u && candEval.maxFoePct <= 55u && candEval.sumFoePct <= 90u)
        {
            chosenSlot = ctx->selfWeatherCounterSlot;
        }
    }

    // B3: Terrain-war re-take switch-in (evaluated under the new post-switch terrain).
    if (chosenSlot == PARTY_SLOT_NONE && needB3)
    {
        struct Pokemon *party = GetBattlerParty(battler);
        struct Pokemon *candMon = &party[ctx->selfTerrainCounterSlot];
        enum Ability candAb = GetMonAbility(candMon);
        enum Ability candPassive = AI_ResolveBenchPassive(
            battler, ctx->selfTerrainCounterSlot, GetMonData(candMon, MON_DATA_SPECIES), candAb, candMon);
        u32 newTerrain = GetAbilityTerrainId(candAb);
        u32 passiveTerrain = GetAbilityTerrainId(candPassive);
        bool32 psychicConflict = ((candAb == ABILITY_PSYCHIC_SURGE || candPassive == ABILITY_PSYCHIC_SURGE) && ctx->partnerReliesOnPriority);
        bool32 keepSelfForTerrain = FALSE;

        // Pass 1 (passive) overwrites Pass 0 (normal) on switch-in matching AI_GetSwitchinTerrain.
        if (passiveTerrain != B_TERRAIN_NONE)
            newTerrain = passiveTerrain;

        // Keep Psychic-immune Dark mons or abusers of the incoming terrain on field so
        // the partner switches in the terrain setter instead.
        if (ctx->partnerAlive
         && !ctx->partnerIsSwitching
         && IsThinkingBeforePartner(battler, partner)
         && !AnyUsefulStatIsRaised(partner)
         && gBattleMons[partner].maxHP > 0
         && gBattleMons[partner].hp >= gBattleMons[partner].maxHP / 3u)
        {
            if ((curTerrain == B_TERRAIN_PSYCHIC
              && IS_BATTLER_OF_TYPE(battler, TYPE_DARK)
              && !IS_BATTLER_OF_TYPE(partner, TYPE_DARK))
             || (DoesBattlerBenefitFromTerrain(battler, newTerrain)
              && !DoesBattlerBenefitFromTerrain(partner, newTerrain)))
                keepSelfForTerrain = TRUE;
        }

        if (!psychicConflict
         && !keepSelfForTerrain
         && EvaluateSingleBenchDoublesSlot(battler, ctx->selfTerrainCounterSlot, SWITCH_MID_BATTLE_OPTIONAL, &candEval)
         && candEval.canSurviveEntry && !candEval.foeFastOhko
         && candEval.hpPct >= 45u && candEval.maxFoePct <= 55u && candEval.sumFoePct <= 90u)
        {
            chosenSlot = ctx->selfTerrainCounterSlot;
        }
    }

    // B4: Storm Drain / Lightning Rod redirect switch-in saving partner from heavy Water/Electric.
    if (chosenSlot == PARTY_SLOT_NONE && needB4Water)
    {
        if (EvaluateSingleBenchDoublesSlot(battler, ctx->selfStormDrainSlot, SWITCH_MID_BATTLE_OPTIONAL, &candEval)
         && candEval.canSurviveEntry && !candEval.foeFastOhko
         && candEval.hpPct >= 45u && candEval.maxFoePct <= 55u && candEval.sumFoePct <= 90u)
        {
            chosenSlot = ctx->selfStormDrainSlot;
        }
    }
    if (chosenSlot == PARTY_SLOT_NONE && needB4Elec)
    {
        if (EvaluateSingleBenchDoublesSlot(battler, ctx->selfLightningRodSlot, SWITCH_MID_BATTLE_OPTIONAL, &candEval)
         && candEval.canSurviveEntry && !candEval.foeFastOhko
         && candEval.hpPct >= 45u && candEval.maxFoePct <= 55u && candEval.sumFoePct <= 90u)
        {
            chosenSlot = ctx->selfLightningRodSlot;
        }
    }

    // B5: Conservative Ghost dodge when active mon faces Fake Out + heavy 2nd-foe pressure.
    if (chosenSlot == PARTY_SLOT_NONE && needB5 && curEval.sumFoePct >= 75u && curEval.bestSelfPct < 55u)
    {
        if (EvaluateSingleBenchDoublesSlot(battler, ctx->selfGhostSlot, SWITCH_MID_BATTLE_OPTIONAL, &candEval)
         && candEval.canSurviveEntry && !candEval.foeFastOhko
         && candEval.hpPct >= 50u && candEval.maxFoePct <= 45u && candEval.sumFoePct <= 75u
         && (candEval.bestSelfPct >= 45u || candEval.hasEntryUtility))
        {
            chosenSlot = ctx->selfGhostSlot;
        }
    }

    if (chosenSlot != PARTY_SLOT_NONE)
    {
        gAiLogicData->mostSuitableMonId[battler] = chosenSlot;
        if (!gAiLogicData->aiPredictionInProgress)
            sLastDoublesVolSwitchTurn[battler] = gBattleTurnCounter + 1u;
        return TRUE;
    }

    return FALSE;
}

/*
 * Slow path of CustomAiBattle_AdjustTacticalMoveScore for Doubles moves that
 * require full DoublesBoardContext evaluation (shields, Follow Me, pivots, Feint,
 * Taunt, Encore, Weather/Solar Beam). Kept noinline so plain moves pay minimal
 * prologue/stack overhead.
 */
static __attribute__((noinline)) s32 AdjustDoublesTacticalMoveScoreSlow(
    enum BattlerId battlerAtk,
    enum BattlerId battlerDef,
    enum Move move,
    enum BattleMoveEffects effect,
    bool32 isStatusMove,
    u32 moveSlot,
    u32 selfMedDmg,
    u32 defCurHp,
    bool32 selfMoveIsKo,
    s32 score)
{
    struct DoublesBoardContext *ctx;
    u32 terrain = gFieldTimers.terrain;
    bool32 hasSelfFastKillOnField;

    ctx = GetDoublesBoardContext(battlerAtk, FALSE, FALSE);
    hasSelfFastKillOnField = ctx->hasSelfFastKillOnField;

    // =========================================================================
    // Phase A: Team Shields (Wide Guard / Quick Guard), Redirection & Protect
    // =========================================================================
    if (effect == EFFECT_PROTECT)
    {
        enum ProtectMethod pm = GetMoveProtectMethod(move);

        if (pm == PROTECT_WIDE_GUARD)
        {
            u32 maxSpreadSelf = 0;
            u32 maxSpreadPartner = 0;
            u32 selfHp = gBattleMons[battlerAtk].hp;
            u32 partnerHp = ctx->partnerAlive ? gBattleMons[ctx->partner].hp : 0;

            if (ctx->partnerUsingWideGuard)
                return score - 10;

            for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
            {
                if (IsBattlerAlly(foe, battlerAtk) || !IsBattlerAlive(foe))
                    continue;
                if (selfHp > 0 && ctx->foeMaxSpreadDmgOnSelf[foe] > 0)
                {
                    u32 pct = ((u32)ctx->foeMaxSpreadDmgOnSelf[foe] * 100u) / selfHp;
                    if (pct > maxSpreadSelf)
                        maxSpreadSelf = pct;
                }
                if (partnerHp > 0 && ctx->foeMaxSpreadDmgOnPartner[foe] > 0)
                {
                    u32 pct = ((u32)ctx->foeMaxSpreadDmgOnPartner[foe] * 100u) / partnerHp;
                    if (pct > maxSpreadPartner)
                        maxSpreadPartner = pct;
                }
            }

            if (ctx->spreadThreatFoeCount >= 2u && !hasSelfFastKillOnField)
            {
                // Restore upstream's single-foe -10 penalty when both foes threaten spread moves.
                s32 base = (score <= AI_SCORE_DEFAULT - 8 && score >= AI_SCORE_DEFAULT - 15) ? AI_SCORE_DEFAULT : score;
                return max(score, base + GOOD_EFFECT + DECENT_EFFECT);
            }
            if (ctx->spreadThreatFoeCount >= 1u
             && !hasSelfFastKillOnField
             && !ctx->partnerAlreadyProtecting
             && (maxSpreadSelf >= 65u || maxSpreadPartner >= 65u || (maxSpreadSelf + maxSpreadPartner) >= 110u))
            {
                s32 base = (score <= AI_SCORE_DEFAULT - 8 && score >= AI_SCORE_DEFAULT - 15) ? AI_SCORE_DEFAULT : score;
                s32 bonus;
                ScanPartnerRoleForContext(battlerAtk, ctx);
                bonus = (maxSpreadPartner >= 95u || ctx->partnerSettingFieldOrSetup) ? BEST_EFFECT : GOOD_EFFECT;
                return max(score, base + bonus);
            }
            return score;
        }

        if (pm == PROTECT_QUICK_GUARD)
        {
            bool32 heavyPrioThreat = FALSE;
            bool32 blocksRelevantFakeOut;
            u32 selfHp = gBattleMons[battlerAtk].hp;
            u32 partnerHp = ctx->partnerAlive ? gBattleMons[ctx->partner].hp : 0;

            if (ctx->partnerUsingQuickGuard)
                return score - 10;

            for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
            {
                if (IsBattlerAlly(foe, battlerAtk) || !IsBattlerAlive(foe))
                    continue;
                if ((selfHp > 0 && (u32)ctx->foeMaxPrioDmgOnSelf[foe] * 2u >= selfHp)
                 || (partnerHp > 0 && (u32)ctx->foeMaxPrioDmgOnPartner[foe] * 2u >= partnerHp))
                    heavyPrioThreat = TRUE;
            }

            blocksRelevantFakeOut = (ctx->anyFoeCanFakeOut
                && ((ctx->partnerAlive && !ctx->partnerIsSwitching && !ctx->partnerAlreadyProtecting && ctx->partnerVulnerableToFakeOut)
                 || IsBattlerVulnerableToFakeOut(battlerAtk, terrain)));

            if (!hasSelfFastKillOnField && (blocksRelevantFakeOut || (heavyPrioThreat && !IsSideProtectedFromPriority(battlerAtk, terrain))))
            {
                s32 base = (score <= AI_SCORE_DEFAULT - 8 && score >= AI_SCORE_DEFAULT - 15) ? AI_SCORE_DEFAULT : score;
                s32 bonus;
                ScanPartnerRoleForContext(battlerAtk, ctx);
                bonus = (blocksRelevantFakeOut && ctx->partnerSettingFieldOrSetup)
                    ? (GOOD_EFFECT + DECENT_EFFECT)
                    : (GOOD_EFFECT + WEAK_EFFECT);
                return max(score, base + bonus);
            }
            return score;
        }

        // Standard single-target Protect / Detect / King's Shield / Spiky Shield / etc.
        if (pm != PROTECT_CRAFTY_SHIELD && pm != PROTECT_MAT_BLOCK)
        {
            // Prevent accidental Double Protect (hands opponent free setup/Tailwind/Trick Room).
            if (ctx->partnerAlreadyProtecting)
                return score - GOOD_EFFECT - DECENT_EFFECT;

            if (gBattleMons[battlerAtk].volatiles.consecutiveMoveUses == 0 && !hasSelfFastKillOnField)
            {
                // Synergy with PR #53 stay-in guard: if active mon stayed in facing a fast OHKO
                // while partner threatens a KO on that threat foe, strongly prefer Protect.
                bool32 fastOhkoWithPartnerKo = FALSE;
                bool32 heavySecondFoeThreat = FALSE;
                u32 selfHp = gBattleMons[battlerAtk].hp;

                for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
                {
                    u32 foeHp;
                    u32 maxDmg = 0;
                    bool32 foeFaster = FALSE;

                    if (IsBattlerAlly(foe, battlerAtk) || !IsBattlerAlive(foe))
                        continue;

                    {
                        enum Move *foeMoves = GetMovesArray(foe);
                        u32 foeLim = gAiLogicData->moveLimitations[foe];
                        for (u32 m = 0; m < MAX_MON_MOVES; m++)
                        {
                            enum Move mv = foeMoves[m];
                            u32 dmg;
                            if (mv == MOVE_NONE || mv == MOVE_UNAVAILABLE || IsMoveUnusable(m, mv, foeLim) || IsBattleMoveStatus(mv))
                                continue;
                            dmg = gAiLogicData->simulatedDmg[foe][battlerAtk][m].median;
                            if (dmg > maxDmg)
                                maxDmg = dmg;
                            if (selfHp > 0 && dmg * 100u >= selfHp * DOUBLES_SWITCH_FAST_OHKO_PCT && IsDoublesMoveFaster(foe, battlerAtk, mv))
                                foeFaster = TRUE;
                        }
                    }

                    if (selfHp > 0 && maxDmg * 4u >= selfHp * 3u)
                        heavySecondFoeThreat = TRUE;

                    foeHp = gBattleMons[foe].hp;
                    if (foeFaster && ctx->partnerAlive && !ctx->partnerIsSwitching && !ctx->partnerAlreadyProtecting
                     && !IsBattlerIncapacitated(ctx->partner, gAiLogicData->abilities[ctx->partner])
                     && foeHp > 0 && GetBestDmgFromBattler(ctx->partner, foe, AI_ATTACKING) * 100u >= foeHp * 90u
                     && (gAiLogicData->speedStats[ctx->partner] > gAiLogicData->speedStats[foe]
                      || (ctx->partnerAlreadyChose && ctx->partnerChosenTarget == foe)))
                    {
                        fastOhkoWithPartnerKo = TRUE;
                    }
                }

                if (fastOhkoWithPartnerKo)
                    return score + GOOD_EFFECT;

                // Anti-Fake-Out single Protect only when opposing board also threatens heavy damage (>=75%).
                if (ctx->anyFoeCanFakeOut
                 && heavySecondFoeThreat
                 && IsBattlerVulnerableToFakeOut(battlerAtk, terrain)
                 && !HasFasterFakeOutPressure(battlerAtk, ctx)
                 && ctx->partnerAlive && !ctx->partnerIsSwitching && !ctx->partnerAlreadyProtecting)
                {
                    return score + DECENT_EFFECT;
                }
            }
            else if (gBattleMons[battlerAtk].volatiles.consecutiveMoveUses == 1 && !hasSelfFastKillOnField)
            {
                // Conditional 2x Protect in ROM fallback: permit when stalling active opposing
                // Tailwind / Trick Room / Weather / Terrain / Perish Song / toxic/burn chip,
                // avoiding certain wipe, or preserving positioning while a critically low partner faints.
                u32 oppSide = B_SIDE_PLAYER;
                bool32 hasTimerOrChip = (gSideTimers[oppSide].tailwindTimer > 0)
                    || (gFieldStatuses & STATUS_FIELD_TRICK_ROOM)
                    || (gBattleWeather != 0)
                    || (terrain != 0)
                    || (gBattleMons[battlerAtk].volatiles.perishSong);
                bool32 partnerFaintingSetup = ctx->partnerAlive
                    && !ctx->partnerIsSwitching
                    && (gBattleMons[ctx->partner].hp * 3u <= gBattleMons[ctx->partner].maxHP)
                    && CountUsablePartyMons(battlerAtk) > 0;
                if (hasTimerOrChip || partnerFaintingSetup)
                    return score + DECENT_EFFECT;
            }
        }
        return score;
    }

    // Turn-1-capable Follow Me / Rage Powder partner protection.
    if (effect == EFFECT_FOLLOW_ME)
    {
        u32 maxSingleDmgOnPartner = 0;
        u32 partnerHp;
        bool32 anyFoeAffectedByPowder = FALSE;
        bool32 selfHasStrongAtk = FALSE;

        if (!ctx->partnerAlive || ctx->partnerIsSwitching || ctx->partnerAlreadyProtecting)
            return score;
        partnerHp = gBattleMons[ctx->partner].hp;
        if (partnerHp == 0)
            return score;

        for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
        {
            u32 foeHp;
            if (IsBattlerAlly(foe, battlerAtk) || !IsBattlerAlive(foe))
                continue;
            if (!IsPowderMove(move)
             || IsAffectedByPowderMoveInternal(foe, gAiLogicData->abilities[foe], gAiLogicData->holdEffects[foe], CUSTOM_PASSIVE_AI_QUERY()))
                anyFoeAffectedByPowder = TRUE;
            if (ctx->foeMaxSingleDmgOnPartner[foe] > maxSingleDmgOnPartner)
                maxSingleDmgOnPartner = ctx->foeMaxSingleDmgOnPartner[foe];
            foeHp = gBattleMons[foe].hp;
            if (foeHp > 0 && GetBestDmgFromBattler(battlerAtk, foe, AI_ATTACKING) * 20u >= foeHp * 13u)
                selfHasStrongAtk = TRUE;
        }

        if (IsPowderMove(move) && !anyFoeAffectedByPowder)
            return score - 10;

        // Penalize Follow Me when opposing threats are purely spread moves (cannot be redirected).
        if (maxSingleDmgOnPartner * 4u < partnerHp
         && !(ctx->anyFoeCanFakeOut && ctx->partnerVulnerableToFakeOut)
         && ctx->spreadThreatFoeCount > 0)
            return score - GOOD_EFFECT;

        if (!hasSelfFastKillOnField)
            ScanPartnerRoleForContext(battlerAtk, ctx);

        if (!hasSelfFastKillOnField)
        {
            if (ctx->partnerSettingFieldOrSetup
             && (maxSingleDmgOnPartner * 20u >= partnerHp * 9u
              || (ctx->anyFoeCanFakeOut && ctx->partnerVulnerableToFakeOut)))
            {
                return max(score, AI_SCORE_DEFAULT + BEST_EFFECT);
            }
            if (ctx->partnerHighValueTurn
             && maxSingleDmgOnPartner * 5u >= partnerHp * 4u
             && (!selfHasStrongAtk || maxSingleDmgOnPartner >= partnerHp))
            {
                return max(score, AI_SCORE_DEFAULT + GOOD_EFFECT);
            }
        }
        return score;
    }

    // =========================================================================
    // Phase B: Back-line Reload Pivoting (U-turn / Volt Switch / Parting Shot)
    // =========================================================================
    if ((effect == EFFECT_HIT_ESCAPE || effect == EFFECT_PARTING_SHOT || effect == EFFECT_WEATHER_AND_SWITCH)
     && (gAiThinkingStruct->aiFlags[battlerAtk] & AI_FLAG_SMART_SWITCHING)
     && (gBattleTurnCounter == 0 || !IsBattlersFirstTurn(battlerAtk))
     && HasHealthyBenchMon(battlerAtk)
     && !AnyUsefulStatIsRaised(battlerAtk)
     && !ctx->partnerIsSwitching
     && !hasSelfFastKillOnField
     && HasBacklineReloadValue(battlerAtk))
    {
        bool32 safeTarget = TRUE;
        bool32 hasStrongDirectAtk = FALSE;
        u32 lim = gAiLogicData->moveLimitations[battlerAtk];

        // Do not give up a strong direct attack (>=45% HP) just to reload-pivot.
        for (u32 m = 0; m < MAX_MON_MOVES && !hasStrongDirectAtk; m++)
        {
            enum Move mv = gBattleMons[battlerAtk].moves[m];
            enum BattleMoveEffects mvEff;
            if (mv == MOVE_NONE || gBattleMons[battlerAtk].pp[m] == 0 || IsMoveUnusable(m, mv, lim) || IsBattleMoveStatus(mv))
                continue;
            mvEff = GetMoveEffect(mv);
            if (mvEff == EFFECT_HIT_ESCAPE || mvEff == EFFECT_WEATHER_AND_SWITCH)
                continue;
            for (enum BattlerId foe = 0; foe < gBattlersCount; foe++)
            {
                u32 foeHp;
                if (IsBattlerAlly(foe, battlerAtk) || !IsBattlerAlive(foe))
                    continue;
                foeHp = gBattleMons[foe].hp;
                if (foeHp > 0 && (u32)gAiLogicData->simulatedDmg[battlerAtk][foe][m].median * 20u >= foeHp * 9u)
                {
                    hasStrongDirectAtk = TRUE;
                    break;
                }
            }
        }
        if (hasStrongDirectAtk)
            safeTarget = FALSE;

        if (effect == EFFECT_PARTING_SHOT)
        {
            enum HoldEffect defHold = gAiLogicData->holdEffects[battlerDef];
            if (AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_DEFIANT)
             || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_COMPETITIVE)
             || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_CONTRARY)
             || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_MIRROR_ARMOR)
             || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_GOOD_AS_GOLD)
             || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_CLEAR_BODY)
             || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_WHITE_SMOKE)
             || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_FULL_METAL_BODY)
             || defHold == HOLD_EFFECT_CLEAR_AMULET
             || gBattleMons[battlerDef].volatiles.substitute)
                safeTarget = FALSE;
        }
        else if (effect == EFFECT_HIT_ESCAPE)
        {
            if (moveSlot >= MAX_MON_MOVES || gAiLogicData->effectiveness[battlerAtk][battlerDef][moveSlot] == UQ_4_12(0.0))
                safeTarget = FALSE;
        }

        if (safeTarget)
        {
            bool32 isSlowPivot = !IsDoublesMoveFaster(battlerAtk, battlerDef, move);
            score += isSlowPivot ? GOOD_EFFECT : DECENT_EFFECT;
        }
    }

    // =========================================================================
    // Phase C: Proactive Lock Combos, Opponent Bench Awareness & Middle-Ground
    // =========================================================================

    // C1. Feint + Partner KO / Wide Guard break coordination.
    if (MoveHasAdditionalEffect(move, MOVE_EFFECT_FEINT)
     && (ctx->foeHasProtect[battlerDef] || ctx->foeHasWideGuard[battlerDef])
     && ctx->partnerAlive && !ctx->partnerIsSwitching && !ctx->partnerAlreadyProtecting
     && !hasSelfFastKillOnField)
    {
        u32 foeHp = gBattleMons[battlerDef].hp;
        bool32 partnerUsesSpreadIntoWideGuard = (ctx->foeHasWideGuard[battlerDef]
            && ctx->partnerChosenMove != MOVE_NONE
            && !IsBattleMoveStatus(ctx->partnerChosenMove)
            && IsSpreadMove(AI_GetBattlerMoveTargetType(ctx->partner, ctx->partnerChosenMove)));
        bool32 partnerBypassesProtect = (ctx->partnerChosenMove != MOVE_NONE
            && (AI_CanContactBypassProtect(ctx->partner, battlerDef, ctx->partnerChosenMove)
             || MoveHasAdditionalEffect(ctx->partnerChosenMove, MOVE_EFFECT_FEINT)));
        bool32 partnerTargetsOther = (ctx->partnerAlreadyChose
            && ctx->partnerChosenTarget < gBattlersCount
            && ctx->partnerChosenTarget != battlerDef);
        bool32 partnerThreatensBig = (!partnerBypassesProtect
            && !partnerTargetsOther
            && foeHp > 0
            && GetBestDmgFromBattler(ctx->partner, battlerDef, AI_ATTACKING) * 100u >= foeHp * 65u);

        if (partnerThreatensBig || partnerUsesSpreadIntoWideGuard)
        {
            // Restore upstream ShouldAvoidRedundantTarget WORST_EFFECT (-10) penalty on Feint
            // when partner's KO attack would otherwise be blocked by Protect.
            s32 base = (score <= AI_SCORE_DEFAULT - 8 && score >= AI_SCORE_DEFAULT - 15) ? AI_SCORE_DEFAULT : score;
            return max(score, base + GOOD_EFFECT + DECENT_EFFECT);
        }
    }

    // C2. Fast Taunt against high-impact status / Trick Room / Sleep / Redirect setters.
    if (effect == EFFECT_TAUNT
     && gBattleMons[battlerDef].volatiles.tauntTimer == 0
     && ctx->foeHasHighImpactStatus[battlerDef]
     && !hasSelfFastKillOnField
     && IsDoublesMoveFaster(battlerAtk, battlerDef, move))
    {
        enum HoldEffect defHold = gAiLogicData->holdEffects[battlerDef];
        bool32 blocked = (AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_OBLIVIOUS)
            || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_AROMA_VEIL)
            || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_GOOD_AS_GOLD)
            || defHold == HOLD_EFFECT_MENTAL_HERB
            || (AI_HasAbility(battlerAtk, ABILITY_PRANKSTER) && IS_BATTLER_OF_TYPE(battlerDef, TYPE_DARK)));
        bool32 preferOwnTailwind = FALSE;

        // Do not delay setting our own Tailwind just to Taunt a non-Trick-Room status move.
        if (!blocked && !ctx->foeHasTrickRoom[battlerDef]
         && gSideTimers[GetBattlerSide(battlerAtk)].tailwindTimer == 0)
        {
            u32 lim = gAiLogicData->moveLimitations[battlerAtk];
            for (u32 m = 0; m < MAX_MON_MOVES; m++)
            {
                enum Move mv = gBattleMons[battlerAtk].moves[m];
                if (mv != MOVE_NONE && gBattleMons[battlerAtk].pp[m] > 0
                 && !IsMoveUnusable(m, mv, lim) && GetMoveEffect(mv) == EFFECT_TAILWIND)
                {
                    preferOwnTailwind = TRUE;
                    break;
                }
            }
        }

        if (!blocked && !preferOwnTailwind)
        {
            s32 bonus = (ctx->foeHasTrickRoom[battlerDef] || ctx->foeHasSleepOrRedirect[battlerDef])
                ? GOOD_EFFECT : DECENT_EFFECT;
            score += bonus;
        }
    }

    // C3. Fast Encore locking foe into Protect or spent Fake Out (forces switch).
    if (effect == EFFECT_ENCORE
     && gBattleMons[battlerDef].volatiles.encoreTimer == 0
     && GetActiveGimmick(battlerDef) != GIMMICK_DYNAMAX
     && !hasSelfFastKillOnField
     && IsDoublesMoveFaster(battlerAtk, battlerDef, move))
    {
        enum Move lastMv = gAiLogicData->lastUsedMove[battlerDef];
        enum BattleMoveEffects lastEff = (lastMv != MOVE_NONE) ? GetMoveEffect(lastMv) : EFFECT_HIT;
        enum HoldEffect defHold = gAiLogicData->holdEffects[battlerDef];
        bool32 blocked = (AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_AROMA_VEIL)
            || AI_HasSanitizedAbility(battlerAtk, battlerDef, move, ABILITY_GOOD_AS_GOLD)
            || defHold == HOLD_EFFECT_MENTAL_HERB
            || (AI_HasAbility(battlerAtk, ABILITY_PRANKSTER) && IS_BATTLER_OF_TYPE(battlerDef, TYPE_DARK)));
        bool32 preferOwnTailwind = FALSE;

        if (!blocked && gSideTimers[GetBattlerSide(battlerAtk)].tailwindTimer == 0)
        {
            u32 lim = gAiLogicData->moveLimitations[battlerAtk];
            for (u32 m = 0; m < MAX_MON_MOVES; m++)
            {
                enum Move mv = gBattleMons[battlerAtk].moves[m];
                if (mv != MOVE_NONE && gBattleMons[battlerAtk].pp[m] > 0
                 && !IsMoveUnusable(m, mv, lim) && GetMoveEffect(mv) == EFFECT_TAILWIND)
                {
                    preferOwnTailwind = TRUE;
                    break;
                }
            }
        }

        if (!blocked && !preferOwnTailwind && (lastEff == EFFECT_PROTECT || lastEff == EFFECT_FIRST_TURN_ONLY))
            score += DECENT_EFFECT;
    }

    // C4. Public opponent bench awareness (non-KO moves only: never sabotage a real KO).
    if (!selfMoveIsKo && !gAiLogicData->partnerMoveSimulation)
    {
        bool32 isSingleDmg = (!isStatusMove
            && !IsSpreadMove(GetMoveTarget(move))
            && !MoveHasAdditionalEffect(move, MOVE_EFFECT_FEINT));
        enum Type mvType = isSingleDmg ? GetMoveType(move) : TYPE_NONE;
        bool32 typeHasBenchCounter = (mvType == TYPE_WATER || mvType == TYPE_ELECTRIC
            || mvType == TYPE_FIRE || mvType == TYPE_GROUND
            || mvType == TYPE_NORMAL || mvType == TYPE_FIGHTING || mvType == TYPE_DRAGON);
        bool32 lowDmgPrio = (isSingleDmg
            && effect != EFFECT_FIRST_TURN_ONLY
            && GetEffectiveMovePriorityFast(battlerAtk, move, terrain) > 0
            && defCurHp > 0 && selfMedDmg * 20u < defCurHp * 9u);
        bool32 needsOppBench = (typeHasBenchCounter
            || lowDmgPrio
            || effect == EFFECT_WEATHER
            || (effect == EFFECT_SOLAR_BEAM && gAiLogicData->holdEffects[battlerAtk] != HOLD_EFFECT_POWER_HERB));

        if (needsOppBench)
            ctx = GetDoublesBoardContext(battlerAtk, FALSE, TRUE);

        if (typeHasBenchCounter)
        {
            bool32 isChoice = HasChoiceEffect(battlerAtk);
            bool32 oppBenchTrueAbsorb = ((mvType == TYPE_WATER && ctx->oppBenchHasWaterAbsorb)
                || (mvType == TYPE_ELECTRIC && ctx->oppBenchHasTrueElecAbsorb)
                || (mvType == TYPE_FIRE && ctx->oppBenchHasFireAbsorb));
            bool32 oppBenchChoiceBlock = (oppBenchTrueAbsorb
                || (mvType == TYPE_ELECTRIC && ctx->oppBenchHasElectricAbsorb)
                || (mvType == TYPE_GROUND && ctx->oppBenchHasGroundImmune)
                || ((mvType == TYPE_NORMAL || mvType == TYPE_FIGHTING) && ctx->oppBenchHasGhost)
                || (mvType == TYPE_DRAGON && ctx->oppBenchHasFairy));

            if (isChoice && oppBenchChoiceBlock)
                score -= DECENT_EFFECT;
            else if (!isChoice && oppBenchTrueAbsorb)
                score -= WEAK_EFFECT;
        }

        // Gentle discount for low-damage priority pokes when opponent shows a back-line priority blocker.
        if (lowDmgPrio && ctx->oppBenchHasPriorityBlock)
            score -= WEAK_EFFECT;

        // Discount manual weather / un-herbed Solar Beam only when opponent shows a genuinely
        // opposing weather setter in the back (e.g. Rain/Sand/Snow vs Solar Beam, not Sun vs Sun).
        if (needsOppBench && ctx->oppBenchWeatherMask != B_WEATHER_NONE)
        {
            if (effect == EFFECT_WEATHER)
            {
                enum BattleWeather bw = GetMoveWeatherType(move);
                u32 moveWeatherBit = B_WEATHER_NONE;
                if (bw == BATTLE_WEATHER_RAIN || bw == BATTLE_WEATHER_RAIN_PRIMAL || bw == BATTLE_WEATHER_RAIN_DOWNPOUR)
                    moveWeatherBit = B_WEATHER_RAIN;
                else if (bw == BATTLE_WEATHER_SUN || bw == BATTLE_WEATHER_SUN_PRIMAL)
                    moveWeatherBit = B_WEATHER_SUN;
                else if (bw == BATTLE_WEATHER_SANDSTORM)
                    moveWeatherBit = B_WEATHER_SANDSTORM;
                else if (bw == BATTLE_WEATHER_HAIL || bw == BATTLE_WEATHER_SNOW)
                    moveWeatherBit = B_WEATHER_SNOW;

                if (moveWeatherBit == B_WEATHER_NONE || (ctx->oppBenchWeatherMask & ~moveWeatherBit) != 0)
                    score -= WEAK_EFFECT;
            }
            else if (effect == EFFECT_SOLAR_BEAM
                  && gAiLogicData->holdEffects[battlerAtk] != HOLD_EFFECT_POWER_HERB
                  && (ctx->oppBenchWeatherMask & ~B_WEATHER_SUN) != 0)
            {
                score -= WEAK_EFFECT;
            }
        }
    }

    // C5. Middle-ground targeting: avoid piling a 2nd single-target attack onto a foe
    // that partner already KOs (overkill) or heavily pressures while foe has fresh Protect,
    // whenever the second opposing foe is alive and meaningfully hittable.
    if (GetConfig(AI_DOUBLE_TARGET_COORDINATION)
     && ctx->partnerAlreadyChose
     && !ctx->partnerIsSwitching
     && !IsBattlerIncapacitated(ctx->partner, gAiLogicData->abilities[ctx->partner])
     && ctx->partnerChosenTarget == battlerDef
     && ctx->partnerChosenMove != MOVE_NONE
     && !IsBattleMoveStatus(ctx->partnerChosenMove)
     && !IsSpreadMove(AI_GetBattlerMoveTargetType(ctx->partner, ctx->partnerChosenMove))
     && !IsBattleMoveStatus(move)
     && !IsSpreadMove(AI_GetBattlerMoveTargetType(battlerAtk, move))
     && !MoveHasAdditionalEffect(move, MOVE_EFFECT_FEINT))
    {
        enum BattlerId otherFoe = GetPartnerBattler(battlerDef);
        if (IsBattlerAlive(otherFoe) && !IsBattlerAlly(otherFoe, battlerAtk))
        {
            u32 pSlot = FindBattlerMoveSlot(ctx->partner, ctx->partnerChosenMove);
            u32 defHp = gBattleMons[battlerDef].hp;
            u32 partnerDmgOnDef = (pSlot < MAX_MON_MOVES) ? gAiLogicData->simulatedDmg[ctx->partner][battlerDef][pSlot].median : 0;
            u32 otherHp = gBattleMons[otherFoe].hp;
            u32 bestOtherDmg = (otherHp > 0) ? GetBestDmgFromBattler(battlerAtk, otherFoe, AI_ATTACKING) : 0;

            if (otherHp > 0 && defHp > 0)
            {
                bool32 partnerMovesFirstOrSurvives = (IsDoublesMoveFaster(ctx->partner, battlerDef, ctx->partnerChosenMove)
                    || (gBattleMons[ctx->partner].hp > 0
                     && GetBestDmgFromBattler(battlerDef, ctx->partner, AI_DEFENDING) < gBattleMons[ctx->partner].hp));

                if (partnerMovesFirstOrSurvives
                 && bestOtherDmg * 10u >= otherHp * 3u
                 && partnerDmgOnDef * 20u >= defHp * 19u)
                    score -= GOOD_EFFECT;
                else if (ctx->foeHasProtect[battlerDef]
                      && bestOtherDmg * 20u >= otherHp * 9u
                      && partnerDmgOnDef * 5u >= defHp * 3u)
                    score -= WEAK_EFFECT;
            }
        }
    }

    return score;
}

/*
 * Fast-path C4/C5 adjustment for plain single-target damaging moves (kept noinline
 * so CustomAiBattle_AdjustTacticalMoveScore stays tiny on the common path).
 */
static __attribute__((noinline)) s32 AdjustDoublesPlainDamageScore(
    enum BattlerId battlerAtk,
    enum BattlerId battlerDef,
    enum Move move,
    enum BattleMoveEffects effect,
    u32 selfMedDmg,
    u32 defCurHp,
    bool32 selfMoveIsKo,
    s32 score)
{
    enum BattlerId partner = GetPartnerBattler(battlerAtk);
    enum Type mvType = GetMoveType(move);
    u32 terrain = gFieldTimers.terrain;
    bool32 isChoice = HasChoiceEffect(battlerAtk);
    bool32 typeHasBenchCounter = isChoice
        ? (mvType == TYPE_WATER || mvType == TYPE_ELECTRIC
           || mvType == TYPE_FIRE || mvType == TYPE_GROUND
           || mvType == TYPE_NORMAL || mvType == TYPE_FIGHTING || mvType == TYPE_DRAGON)
        : (mvType == TYPE_WATER || mvType == TYPE_ELECTRIC || mvType == TYPE_FIRE);
    bool32 lowDmgPrio = (effect != EFFECT_FIRST_TURN_ONLY
        && (GetMovePriority(move) > 0 || (move == MOVE_GRASSY_GLIDE && terrain == B_TERRAIN_GRASSY))
        && defCurHp > 0 && selfMedDmg * 20u < defCurHp * 9u);

    if (!selfMoveIsKo && (typeHasBenchCounter || lowDmgPrio))
    {
        struct DoublesBoardContext *ctx = &sBoardCtxCache[battlerAtk];
        if (gBattleTurnCounter == 0 && (sBoardCtxValidMask & (1u << battlerAtk)) && sBoardCtxKey[battlerAtk].turn != 0)
            sBoardCtxValidMask = 0;

        if (!(sBoardCtxValidMask & (1u << battlerAtk))
         || sBoardCtxKey[battlerAtk].turn != gBattleTurnCounter
         || !ctx->oppBenchScanned)
        {
            ctx->oppBenchWeatherMask = 0;
            ctx->oppBenchTerrainMask = 0;
            ctx->oppBenchHasPriorityBlock = FALSE;
            ctx->oppBenchHasWaterAbsorb = FALSE;
            ctx->oppBenchHasElectricAbsorb = FALSE;
            ctx->oppBenchHasTrueElecAbsorb = FALSE;
            ctx->oppBenchHasFireAbsorb = FALSE;
            ctx->oppBenchHasGroundImmune = FALSE;
            ctx->oppBenchHasGhost = FALSE;
            ctx->oppBenchHasFairy = FALSE;
            ctx->oppBenchScanned = FALSE;
            ScanOppBenchForContext(battlerAtk, ctx);
            sBoardCtxKey[battlerAtk].turn = gBattleTurnCounter;
            sBoardCtxValidMask |= (u8)(1u << battlerAtk);
            sBoardCtxKey[battlerAtk].speciesHash = 0;
        }

        if (typeHasBenchCounter)
        {
            bool32 oppBenchTrueAbsorb = ((mvType == TYPE_WATER && ctx->oppBenchHasWaterAbsorb)
                || (mvType == TYPE_ELECTRIC && ctx->oppBenchHasTrueElecAbsorb)
                || (mvType == TYPE_FIRE && ctx->oppBenchHasFireAbsorb));
            if (isChoice)
            {
                bool32 oppBenchChoiceBlock = (oppBenchTrueAbsorb
                    || (mvType == TYPE_ELECTRIC && ctx->oppBenchHasElectricAbsorb)
                    || (mvType == TYPE_GROUND && ctx->oppBenchHasGroundImmune)
                    || ((mvType == TYPE_NORMAL || mvType == TYPE_FIGHTING) && ctx->oppBenchHasGhost)
                    || (mvType == TYPE_DRAGON && ctx->oppBenchHasFairy));
                if (oppBenchChoiceBlock)
                    score -= DECENT_EFFECT;
            }
            else if (oppBenchTrueAbsorb)
            {
                score -= WEAK_EFFECT;
            }
        }
        if (lowDmgPrio && ctx->oppBenchHasPriorityBlock)
            score -= WEAK_EFFECT;
    }

    if (GetConfig(AI_DOUBLE_TARGET_COORDINATION)
     && !IsThinkingBeforePartner(battlerAtk, partner)
     && IsBattlerAlive(partner)
     && !(gAiLogicData->shouldSwitch & (1u << partner))
     && !IsBattlerIncapacitated(partner, gAiLogicData->abilities[partner])
     && gAiBattleData->chosenTarget[partner] == battlerDef
     && gAiLogicData->partnerMove != MOVE_NONE
     && !IsBattleMoveStatus(gAiLogicData->partnerMove)
     && !IsSpreadMove(GetMoveTarget(gAiLogicData->partnerMove)))
    {
        enum BattlerId otherFoe = GetPartnerBattler(battlerDef);
        if (IsBattlerAlive(otherFoe) && !IsBattlerAlly(otherFoe, battlerAtk) && defCurHp > 0)
        {
            u32 pSlot = FindBattlerMoveSlot(partner, gAiLogicData->partnerMove);
            u32 partnerDmgOnDef = (pSlot < MAX_MON_MOVES) ? gAiLogicData->simulatedDmg[partner][battlerDef][pSlot].median : 0;
            u32 otherHp = gBattleMons[otherFoe].hp;
            u32 bestOtherDmg = 0;

            if (otherHp > 0 && partnerDmgOnDef * 5u >= defCurHp * 3u)
            {
                u32 lim = gAiLogicData->moveLimitations[battlerAtk];
                for (u32 m = 0; m < MAX_MON_MOVES; m++)
                {
                    enum Move mv = gBattleMons[battlerAtk].moves[m];
                    u32 dmg;
                    if (mv == MOVE_NONE || gBattleMons[battlerAtk].pp[m] == 0 || IsMoveUnusable(m, mv, lim))
                        continue;
                    dmg = gAiLogicData->simulatedDmg[battlerAtk][otherFoe][m].median;
                    if (dmg > bestOtherDmg)
                        bestOtherDmg = dmg;
                }
            }

            if (otherHp > 0 && bestOtherDmg > 0)
            {
                if (bestOtherDmg * 10u >= otherHp * 3u
                 && partnerDmgOnDef * 20u >= defCurHp * 19u
                 && (IsDoublesMoveFaster(partner, battlerDef, gAiLogicData->partnerMove)
                  || (gBattleMons[partner].hp > 0
                   && GetBestDmgFromBattler(battlerDef, partner, AI_DEFENDING) < gBattleMons[partner].hp)))
                {
                    score -= GOOD_EFFECT;
                }
                else if (bestOtherDmg * 20u >= otherHp * 9u
                      && partnerDmgOnDef * 5u >= defCurHp * 3u
                      && gBattleMons[battlerDef].volatiles.consecutiveMoveUses == 0)
                {
                    enum Move *defMoves = GetMovesArray(battlerDef);
                    u32 defLim = gAiLogicData->moveLimitations[battlerDef];
                    for (u32 m = 0; m < MAX_MON_MOVES; m++)
                    {
                        enum Move dmv = defMoves[m];
                        if (dmv != MOVE_NONE && dmv != MOVE_UNAVAILABLE && !IsMoveUnusable(m, dmv, defLim)
                         && GetMoveEffect(dmv) == EFFECT_PROTECT)
                        {
                            enum ProtectMethod pm = GetMoveProtectMethod(dmv);
                            if (pm != PROTECT_WIDE_GUARD && pm != PROTECT_QUICK_GUARD
                             && pm != PROTECT_CRAFTY_SHIELD && pm != PROTECT_MAT_BLOCK)
                            {
                                score -= WEAK_EFFECT;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }

    return score;
}

/*
 * Adjusts tactical move scores against foes/self (Perish Trap stall + Phase A/B/C
 * Doubles tactics). Fast entry wrapper delegates to noinline helpers so unrelated
 * moves pay minimal stack/register overhead.
 */
s32 CustomAiBattle_AdjustTacticalMoveScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score)
{
    enum BattleMoveEffects effect;
    bool32 isStatusMove;
    u32 moveSlot;
    u32 selfMedDmg = 0;
    u32 defCurHp = 0;
    bool32 selfMoveIsKo = FALSE;

    if (IsTargetingPartner(battlerAtk, battlerDef) || !IsBattlerAlive(battlerAtk))
        return score;

    effect = GetMoveEffect(move);

    // 0. Perish Trap stall turns (applies in both Singles and Doubles).
    if ((effect == EFFECT_PROTECT
      || effect == EFFECT_FIRST_TURN_ONLY
      || effect == EFFECT_HIT_ESCAPE
      || effect == EFFECT_PARTING_SHOT)
     && IsAnyFoePerishTrapped(battlerAtk)
     && !(gBattleMons[battlerAtk].volatiles.perishSong && gBattleMons[battlerAtk].volatiles.perishSongTimer == 0))
    {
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
    }

    if (!IsDoubleBattle() || gAiLogicData->aiPredictionInProgress)
        return score;
    if (!(gAiThinkingStruct->aiFlags[battlerAtk] & AI_FLAG_CHECK_VIABILITY))
        return score;

    isStatusMove = IsBattleMoveStatus(move);
    if (isStatusMove)
    {
        if (effect != EFFECT_PROTECT
         && effect != EFFECT_FOLLOW_ME
         && effect != EFFECT_PARTING_SHOT
         && effect != EFFECT_WEATHER_AND_SWITCH
         && effect != EFFECT_TAUNT
         && effect != EFFECT_ENCORE
         && effect != EFFECT_WEATHER)
            return score;
        if (gAiLogicData->partnerMoveSimulation
         && effect != EFFECT_PROTECT
         && effect != EFFECT_FOLLOW_ME)
            return score;
        return AdjustDoublesTacticalMoveScoreSlow(battlerAtk, battlerDef, move, effect, TRUE, MAX_MON_MOVES, 0, 0, FALSE, score);
    }

    if (gAiLogicData->partnerMoveSimulation)
        return score;

    moveSlot = FindBattlerMoveSlot(battlerAtk, move);
    if (moveSlot < MAX_MON_MOVES)
    {
        defCurHp = gBattleMons[battlerDef].hp;
        selfMedDmg = gAiLogicData->simulatedDmg[battlerAtk][battlerDef][moveSlot].median;
        selfMoveIsKo = (defCurHp > 0 && selfMedDmg >= defCurHp);
    }

    if (effect != EFFECT_HIT_ESCAPE
     && effect != EFFECT_WEATHER_AND_SWITCH
     && effect != EFFECT_SOLAR_BEAM
     && !(move == MOVE_FEINT || move == MOVE_HYPERSPACE_FURY || move == MOVE_HYPERSPACE_HOLE))
    {
        enum BattlerId partner;
        enum Type mvType;
        if (IsSpreadMove(GetMoveTarget(move)))
            return score;
        partner = GetPartnerBattler(battlerAtk);
        mvType = GetMoveType(move);
        if ((selfMoveIsKo
          || (!HasChoiceEffect(battlerAtk)
           && mvType != TYPE_WATER && mvType != TYPE_ELECTRIC && mvType != TYPE_FIRE
           && GetMovePriority(move) <= 0
           && move != MOVE_GRASSY_GLIDE))
         && (IsThinkingBeforePartner(battlerAtk, partner)
          || gAiBattleData->chosenTarget[partner] != battlerDef))
            return score;
        return AdjustDoublesPlainDamageScore(battlerAtk, battlerDef, move, effect, selfMedDmg, defCurHp, selfMoveIsKo, score);
    }

    return AdjustDoublesTacticalMoveScoreSlow(battlerAtk, battlerDef, move, effect, FALSE, moveSlot, selfMedDmg, defCurHp, selfMoveIsKo, score);
}

bool32 CustomAiBattle_ShouldSwitchForTactics(enum BattlerId battler)
{
    if (!IsBattlerAlive(battler))
        return FALSE;

    // Final Perish Song turn (timer == 0) while an opposing battler is Perish-trapped:
    // switch out deterministically so the foe faints while our mon survives.
    if (gBattleMons[battler].volatiles.perishSong
     && gBattleMons[battler].volatiles.perishSongTimer == 0
     && !AI_HasAbility(battler, ABILITY_SOUNDPROOF)
     && IsAnyFoePerishTrapped(battler)
     && HasHealthyBenchMon(battler))
    {
        return TRUE;
    }

    if (ShouldSwitchForDoublesBadPosition(battler))
        return TRUE;

    if (ShouldSwitchForDoublesDisruption(battler))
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
                {
                    enum Ability ab = GetMonAbility(&party[i]);
                    enum Ability passive = AI_ResolveBenchPassive(
                        battler, i, GetMonData(&party[i], MON_DATA_SPECIES), ab, &party[i]);
                    if (ab == ABILITY_COMMANDER || passive == ABILITY_COMMANDER)
                        return i;
                }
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

#if CUSTOM_MGBA_EXT

#define CUSTOM_AIB_EVENT_RING_CAP     24u
#define CUSTOM_AIB_MAX_OPPONENT_SLOTS 2u
#define CUSTOM_AIB_DEFAULT_SYNC_MS    2500u
#define CUSTOM_AIB_DEFAULT_ASYNC_MS   5000u

#define AIB_REV_ABILITY   (1u << 0)
#define AIB_REV_ITEM      (1u << 1)
#define AIB_REV_PASSIVE   (1u << 2)
#define AIB_REV_ITEM_LOST (1u << 3)

#define AIB_ACT_MOVE      0u
#define AIB_ACT_SWITCH    1u

/*
 * Compact 10-byte queued observation (re-expanded to 16-byte HPTL wire format
 * on flush) to save 144 B of EWRAM across the 24-entry FIFO ring buffer.
 */
struct CompactAiBattleEvent
{
    u16 arg0;
    u16 arg1;
    u16 arg2;
    u8 eventType;
    u8 battler;
    u8 partySlot;
    u8 flags;
};

/*
 * Compact (~336 B) EWRAM state tracking public observations, queued HPTL
 * events, async VBlank poll state, and cached Doubles partner decisions.
 * Never caches hidden player attributes (moves, unrevealed item/ability/IVs).
 */
struct CustomAiHostBridge
{
    struct CompactAiBattleEvent events[CUSTOM_AIB_EVENT_RING_CAP];
    struct CustomMgbaAiBattleDecision cachedDec[CUSTOM_AIB_MAX_OPPONENT_SLOTS];
    u32 nextEventSeq;
    u16 cachedTurn;
    u16 pollFrames;
    u16 oppRevealedAbility[PARTY_SIZE];
    u16 oppRevealedPassive[PARTY_SIZE];
    u16 oppRevealedItem[PARTY_SIZE];
    u16 oppActiveAbility[2];
    u16 oppActiveItem[2];
    u16 oppActivePassive[2];
    u8 oppActiveRevealFlags[2];
    u8 oppItemLostMask;
    u8 oppPartySeenMask;
    u8 oppPartyFaintedMask;
    u8 oppGimmickUsedMask;
    u8 selfGimmickUsedMask;
    u8 lastObservedSlot[MAX_BATTLERS_COUNT];
    u8 lastObservedAliveMask;
    u8 eventCount;
    u8 eventHead;
    u8 cachedValidMask;
    u8 initialized:1;
    u8 initFailed:1;
    u8 pollActive:1;
    u8 pollDeadlineExpired:1;
    u8 turnAiDeferred:1;
    u8 pollBattler;
    u8 pollPromptType;
    u8 partnerChosenSwitchSlot;
    u16 lastTurnSeen;
    u16 lastPartnerClearTurn;
};

static EWRAM_DATA struct CustomAiHostBridge sHostAiBridge = {0};

static bool32 IsBattlerIllusionActive(enum BattlerId battler)
{
    if (gBattleStruct == NULL || battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    return gBattleStruct->illusion[battler].state == ILLUSION_ON
        && gBattleStruct->illusion[battler].mon != NULL;
}

static u8 GetPublicPartySlot(enum BattlerId battler)
{
    enum BattleTrainer trainer;
    struct Pokemon *party;
    struct Pokemon *illusMon;

    if (battler >= MAX_BATTLERS_COUNT)
        return PARTY_SLOT_NONE;

    if (GetBattlerSide(battler) == B_SIDE_PLAYER && IsBattlerIllusionActive(battler))
    {
        trainer = GetBattlerTrainer(battler);
        if (trainer < MAX_BATTLE_TRAINERS)
        {
            party = gParties[trainer];
            illusMon = gBattleStruct->illusion[battler].mon;
            if (illusMon >= party && illusMon < party + PARTY_SIZE)
                return (u8)(illusMon - party);
        }
    }
    return (u8)gBattlerPartyIndexes[battler];
}

static u8 GetOpponentFlankSlot(enum BattlerId battler)
{
    return (GetBattlerPosition(battler) == B_POSITION_OPPONENT_RIGHT) ? 1u : 0u;
}

static u8 GetPlayerFlankSlot(enum BattlerId battler)
{
    return (GetBattlerPosition(battler) == B_POSITION_PLAYER_RIGHT) ? 1u : 0u;
}

static void ClearPlayerActiveReveals(u8 flank)
{
    if (flank >= 2u)
        return;
    sHostAiBridge.oppActiveAbility[flank] = 0u;
    sHostAiBridge.oppActiveItem[flank] = 0u;
    sHostAiBridge.oppActivePassive[flank] = 0u;
    sHostAiBridge.oppActiveRevealFlags[flank] = 0u;
}

static void ExtractPublicSpeciesTypes(enum Species rawSpecies, u16 *outSpecies, u8 *outType1, u8 *outType2, u8 *outPolicy)
{
    u8 policy = (u8)CustomMgbaExt_GetTypeDisplayPolicy(rawSpecies);

    *outPolicy = policy;
    if (policy == TYPE_DISPLAY_HIDDEN)
    {
        *outSpecies = (u16)GetBaseSpecies(rawSpecies);
        *outType1 = TYPE_NONE;
        *outType2 = TYPE_NONE;
    }
    else if (policy == TYPE_DISPLAY_BASE_ONLY)
    {
        enum Species baseSpecies = GetBaseSpecies(rawSpecies);
        *outSpecies = (u16)baseSpecies;
        *outType1 = GetSpeciesType(baseSpecies, 0);
        *outType2 = GetSpeciesType(baseSpecies, 1);
    }
    else
    {
        *outSpecies = (u16)rawSpecies;
        *outType1 = GetSpeciesType(rawSpecies, 0);
        *outType2 = GetSpeciesType(rawSpecies, 1);
    }
}

static u8 MapWeatherCode(void)
{
    if (gBattleWeather & B_WEATHER_RAIN)
        return 1u;
    if (gBattleWeather & B_WEATHER_SUN)
        return 2u;
    if (gBattleWeather & B_WEATHER_SANDSTORM)
        return 3u;
    if (gBattleWeather & B_WEATHER_ICY_ANY)
        return 4u;
    return 0u;
}

static u8 MapHazardsMask(enum BattleSide side)
{
    u8 mask = 0u;
    if (IsHazardOnSide(side, HAZARDS_STEALTH_ROCK))
        mask |= (1u << 0);
    if (IsHazardOnSide(side, HAZARDS_SPIKES))
        mask |= (1u << 1);
    if (IsHazardOnSide(side, HAZARDS_TOXIC_SPIKES))
        mask |= (1u << 2);
    if (IsHazardOnSide(side, HAZARDS_STICKY_WEB))
        mask |= (1u << 3);
    return mask;
}

static u8 ComputePublicHpPct(u32 curHp, u32 maxHp)
{
    u8 pct;
    if (maxHp == 0u || curHp == 0u)
        return 0u;
    pct = (u8)((curHp * 100u) / maxHp);
    if (pct == 0u)
        pct = 1u;
    if (pct > 100u)
        pct = 100u;
    return pct;
}

static u32 PackPublicVolatileFlags(const struct BattlePokemon *bMon)
{
    u32 flags = 0u;
    if (bMon->volatiles.confusionTimer > 0u)
        flags |= (1u << 0);
    if (bMon->volatiles.flinched)
        flags |= (1u << 1);
    if (bMon->volatiles.wrapped)
        flags |= (1u << 2);
    if (bMon->volatiles.infatuation != 0u)
        flags |= (1u << 3);
    if (bMon->volatiles.substitute)
        flags |= (1u << 4);
    if (bMon->volatiles.leechSeed != 0u)
        flags |= (1u << 5);
    if (bMon->volatiles.perishSong)
        flags |= (1u << 6);
    if (bMon->volatiles.yawn > 0u)
        flags |= (1u << 7);
    if (bMon->volatiles.aquaRing)
        flags |= (1u << 8);
    if (bMon->volatiles.roostActive)
        flags |= (1u << 9);
    flags |= ((u32)(bMon->volatiles.perishSongTimer & 0xFu) << 16);
    return flags;
}

/*
 * Applies fair-play duration masking mirrored from custom_battle_hud.c for the
 * AI perspective: player-set extended durations (Weather Rocks, Terrain Extender,
 * Light Clay) hide bonus turns until remaining <= (extendedTotal - baseTotal).
 */
static u8 MaskExtendedDurationForAi(enum BattleSide setterSide, u32 remaining, u32 extendedTotal, u8 baseTotal)
{
    u32 diff;

    if (remaining == 0u)
        return 0u;

    if (setterSide == B_SIDE_OPPONENT)
        return (remaining > 255u) ? 255u : (u8)remaining;

    if (extendedTotal > baseTotal)
    {
        diff = extendedTotal - baseTotal;
        return (remaining > diff) ? (u8)(remaining - diff) : (u8)remaining;
    }

    /* Defensive cap if an extended timer (> baseTotal) arrives without total set. */
    if (remaining > baseTotal)
        return baseTotal;
    return (u8)remaining;
}

static void ResetHostBridgeState(void)
{
    memset(&sHostAiBridge, 0, sizeof(sHostAiBridge));
    sHostAiBridge.partnerChosenSwitchSlot = PARTY_SLOT_NONE;
    sHostAiBridge.lastPartnerClearTurn = 0xFFFFu;
    for (u32 i = 0; i < MAX_BATTLERS_COUNT; i++)
        sHostAiBridge.lastObservedSlot[i] = PARTY_SLOT_NONE;
}

static void BuildInitPacket(struct CustomMgbaAiBattlePacket *outPkt)
{
    u8 oppLimit;
    u8 oppEnd = 0u;
    u8 selfLimit;
    u8 selfEnd = 0u;
    u8 allowedMask = 0u;
    enum BattlerId oppLeft;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_AI_BATTLE_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->commandId = CUSTOM_MGBA_CMD_AI_BATTLE_V1;
    outPkt->opCode = CUSTOM_MGBA_AIB_OP_INIT;
    outPkt->reqMode = CUSTOM_MGBA_AIB_REQ_SYNC_BLOCKING;

    /* Preserve raw party indices 0..PARTY_SIZE-1 so slot masks align 1:1. */
    selfLimit = gPartiesCount[B_TRAINER_OPPONENT_A];
    if (selfLimit > PARTY_SIZE)
        selfLimit = PARTY_SIZE;
    for (u8 i = 0; i < selfLimit; i++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_OPPONENT_A][i];
        enum Species species = GetMonData(mon, MON_DATA_SPECIES);
        if (species != SPECIES_NONE && species < NUM_SPECIES && !GetMonData(mon, MON_DATA_IS_EGG))
            selfEnd = (u8)(i + 1u);
    }

    outPkt->payload.init.battleSeed = gRngValue.a ^ gRngValue.b ^ gRngValue.c ^ gRngValue.ctr
                                    ^ ((u32)TRAINER_BATTLE_PARAM.opponentA << 16)
                                    ^ gBattleTurnCounter;
    outPkt->payload.init.format = IsDoubleBattle() ? 1u : 0u;
    outPkt->payload.init.selfCount = selfEnd;
    outPkt->payload.init.actingSide = B_SIDE_OPPONENT;
    outPkt->payload.init.balanceModeMask = CustomBalance_GetActiveModeMask();

    oppLeft = GetBattlerAtPosition(B_POSITION_OPPONENT_LEFT);
    if (gBattleStruct != NULL && oppLeft < MAX_BATTLERS_COUNT)
    {
        allowedMask = gBattleStruct->gimmick.usableGimmickMask[oppLeft];
        if (IsDoubleBattle())
        {
            enum BattlerId oppRight = GetBattlerAtPosition(B_POSITION_OPPONENT_RIGHT);
            if (oppRight < MAX_BATTLERS_COUNT)
                allowedMask |= gBattleStruct->gimmick.usableGimmickMask[oppRight];
        }
    }
    outPkt->payload.init.allowedGimmickMask = allowedMask;
#if CUSTOM_COLOSSEUM
    outPkt->payload.init.difficultyTier = CustomColosseum_GetActiveAiPolicy();
    outPkt->payload.init.aiStyleHint = CustomColosseum_GetActiveAiStyle();
#else
    outPkt->payload.init.difficultyTier = CUSTOM_MGBA_AIB_POLICY_AUTO_MAX;
    outPkt->payload.init.aiStyleHint = 0u;
#endif
    outPkt->payload.init.policyFlags = CUSTOM_MGBA_AIB_POLICY_FLAG_NONE;
    outPkt->payload.init.initFlags = CustomMgbaExt_IsHeadlessSyncMode() ? CUSTOM_MGBA_AIB_INIT_FLAG_FAST_HEADLESS : 0u;
    if (FlagGet(B_FLAG_INVERSE_BATTLE))
        outPkt->payload.init.initFlags |= CUSTOM_MGBA_AIB_INIT_FLAG_INVERSE;
    {
        bool32 openSheet = FALSE;
        enum BattlerId playerSideBattler = GetBattlerAtPosition(B_POSITION_PLAYER_LEFT);
        if (playerSideBattler >= MAX_BATTLERS_COUNT)
            playerSideBattler = B_BATTLER_0;
#if CUSTOM_COLOSSEUM
        if (CustomColosseum_IsActiveBattleOpenSheet())
        {
            openSheet = TRUE;
            outPkt->payload.init.initFlags |= CUSTOM_MGBA_AIB_INIT_FLAG_OPEN_SHEET;
        }
        if (CustomColosseum_IsActiveBattleBo3())
        {
            const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
            if (run != NULL && run->bo3GameIndex > 0u)
                outPkt->payload.init.initFlags |= CUSTOM_MGBA_AIB_INIT_FLAG_BO3_CARRYOVER;
        }
#endif
        outPkt->payload.init.trainerId = TRAINER_BATTLE_PARAM.opponentA;
        outPkt->payload.init.poolId = 0u;
        outPkt->payload.init.oppTrainerClass = 0u;

        /* Closed Sheet: strictly preview species, level, and redacted types.
         * Open Sheet: symmetric disclosure of item, ability, 4 moves, Tera, nature,
         * passive, and Plate/Memory types (EV/IV/stats remain strictly hidden). */
        oppLimit = gPartiesCount[B_TRAINER_PLAYER];
        if (oppLimit > PARTY_SIZE)
            oppLimit = PARTY_SIZE;
        for (u8 i = 0; i < oppLimit; i++)
        {
            struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][i];
            enum Species rawSpecies = GetMonData(mon, MON_DATA_SPECIES);
            if (rawSpecies == SPECIES_NONE || rawSpecies >= NUM_SPECIES || GetMonData(mon, MON_DATA_IS_EGG))
                continue;
            if (openSheet)
            {
                enum Item item = (enum Item)GetMonData(mon, MON_DATA_HELD_ITEM);
                enum Ability normalAb = GetMonAbility(mon);
                struct CustomMgbaAiOppOtsMon *ots = &outPkt->payload.init.oppOts[i];
                u8 gflags = 0u;

                outPkt->payload.init.oppSpecies[i] = (u16)rawSpecies;
                outPkt->payload.init.oppRevealPolicy[i] = (u8)TYPE_DISPLAY_PUBLIC;
                CustomMgbaExt_ResolveOpenSheetTypes(
                    rawSpecies,
                    item,
                    &outPkt->payload.init.oppType1[i],
                    &outPkt->payload.init.oppType2[i]);
                outPkt->payload.init.oppLevel[i] = (u8)GetMonData(mon, MON_DATA_LEVEL);
#if CUSTOM_PASSIVE_ABILITY
                outPkt->payload.init.oppPublicPassive[i] = (u16)CustomPassive_GetPartySlotPassive(
                    playerSideBattler, i, rawSpecies, normalAb);
#else
                outPkt->payload.init.oppPublicPassive[i] = 0u;
#endif
                ots->item = (u16)item;
                ots->ability = (u16)normalAb;
                ots->moves[0] = (u16)GetMonData(mon, MON_DATA_MOVE1);
                ots->moves[1] = (u16)GetMonData(mon, MON_DATA_MOVE2);
                ots->moves[2] = (u16)GetMonData(mon, MON_DATA_MOVE3);
                ots->moves[3] = (u16)GetMonData(mon, MON_DATA_MOVE4);
                ots->teraType = (u8)GetMonData(mon, MON_DATA_TERA_TYPE);
                ots->nature = (u8)GetMonData(mon, MON_DATA_HIDDEN_NATURE);
                if (GetMonData(mon, MON_DATA_GIGANTAMAX_FACTOR))
                    gflags |= CUSTOM_MGBA_AI_SELF_GFLAG_GIGANTAMAX;
                if ((allowedMask & (1u << GIMMICK_DYNAMAX)) != 0
                 && GetMonData(mon, MON_DATA_DYNAMAX_LEVEL) != BLOCK_AI_DYNAMAX)
                    gflags |= CUSTOM_MGBA_AI_SELF_GFLAG_CAN_DYNAMAX;
                ots->gimmickFlags = gflags;
                ots->flags = CUSTOM_MGBA_AI_SELECT_OTS_FLAG_VALID;
            }
            else
            {
                ExtractPublicSpeciesTypes(rawSpecies,
                                          &outPkt->payload.init.oppSpecies[i],
                                          &outPkt->payload.init.oppType1[i],
                                          &outPkt->payload.init.oppType2[i],
                                          &outPkt->payload.init.oppRevealPolicy[i]);
                outPkt->payload.init.oppLevel[i] = (u8)GetMonData(mon, MON_DATA_LEVEL);
                /* Closed Sheet: player passive abilities stay hidden until publicly revealed. */
                outPkt->payload.init.oppPublicPassive[i] = 0u;
            }
            oppEnd = (u8)(i + 1u);
        }
        outPkt->payload.init.oppCount = oppEnd;
    }
}

static void BuildSyncSelfPacket(struct CustomMgbaAiBattlePacket *outPkt)
{
    u8 limit = gPartiesCount[B_TRAINER_OPPONENT_A];
    u8 selfEnd = 0u;
    enum BattlerId sideBattler = GetBattlerAtPosition(B_POSITION_OPPONENT_LEFT);

    if (limit > PARTY_SIZE)
        limit = PARTY_SIZE;
    if (sideBattler >= MAX_BATTLERS_COUNT)
        sideBattler = B_BATTLER_1;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_AI_BATTLE_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->commandId = CUSTOM_MGBA_CMD_AI_BATTLE_V1;
    outPkt->opCode = CUSTOM_MGBA_AIB_OP_SYNC_SELF;
    outPkt->reqMode = CUSTOM_MGBA_AIB_REQ_SYNC_BLOCKING;
    outPkt->payload.syncSelf.slotOffset = 0u;

    /* Preserve raw party indices 0..PARTY_SIZE-1; empty/egg holes remain zeroed. */
    for (u8 i = 0; i < limit; i++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_OPPONENT_A][i];
        enum Species species = GetMonData(mon, MON_DATA_SPECIES);
        struct CustomMgbaAiBattleSelfMon *dst;
        enum Ability normalAb;

        if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData(mon, MON_DATA_IS_EGG))
            continue;

        dst = &outPkt->payload.syncSelf.mons[i];
        normalAb = GetMonAbility(mon);
        dst->species = (u16)species;
        dst->item = (u16)GetMonData(mon, MON_DATA_HELD_ITEM);
        dst->ability = (u16)normalAb;
#if CUSTOM_PASSIVE_ABILITY
        dst->passiveAbility = (u16)CustomPassive_GetPartySlotPassive(sideBattler, i, species, normalAb);
#else
        dst->passiveAbility = 0u;
#endif
        dst->moves[0] = (u16)GetMonData(mon, MON_DATA_MOVE1);
        dst->moves[1] = (u16)GetMonData(mon, MON_DATA_MOVE2);
        dst->moves[2] = (u16)GetMonData(mon, MON_DATA_MOVE3);
        dst->moves[3] = (u16)GetMonData(mon, MON_DATA_MOVE4);
        dst->pp[0] = (u8)GetMonData(mon, MON_DATA_PP1);
        dst->pp[1] = (u8)GetMonData(mon, MON_DATA_PP2);
        dst->pp[2] = (u8)GetMonData(mon, MON_DATA_PP3);
        dst->pp[3] = (u8)GetMonData(mon, MON_DATA_PP4);
        dst->status1 = GetMonData(mon, MON_DATA_STATUS);
        dst->curHp = (u16)GetMonData(mon, MON_DATA_HP);
        dst->maxHp = (u16)GetMonData(mon, MON_DATA_MAX_HP);
        dst->stats[0] = (u16)GetMonData(mon, MON_DATA_ATK);
        dst->stats[1] = (u16)GetMonData(mon, MON_DATA_DEF);
        dst->stats[2] = (u16)GetMonData(mon, MON_DATA_SPATK);
        dst->stats[3] = (u16)GetMonData(mon, MON_DATA_SPDEF);
        dst->stats[4] = (u16)GetMonData(mon, MON_DATA_SPEED);
        dst->level = (u8)GetMonData(mon, MON_DATA_LEVEL);
        dst->teraType = (u8)GetMonData(mon, MON_DATA_TERA_TYPE);
        dst->nature = GetNature(mon);
        if (gBattleStruct != NULL && i < PARTY_SIZE)
            dst->gimmickFlags = (u8)gBattleStruct->gimmick.activeGimmick[B_TRAINER_OPPONENT_A][i];
        dst->evPreset = 0u;
        dst->monFlags = GetMonData(mon, MON_DATA_GIGANTAMAX_FACTOR) ? CUSTOM_MGBA_AIB_SELF_FLAG_GMAX_FACTOR : 0u;
        selfEnd = (u8)(i + 1u);
    }
    outPkt->payload.syncSelf.monCount = selfEnd;
}

static void SyncObservedFieldTransitions(void)
{
    u8 aliveNow = 0u;
    u8 count = gBattlersCount;
    if (count > MAX_BATTLERS_COUNT)
        count = MAX_BATTLERS_COUNT;

    for (u8 b = 0; b < count; b++)
    {
        bool32 present = ((gAbsentBattlerFlags & (1u << b)) == 0u) && (gBattleMons[b].hp > 0u);
        u8 pubSlot = GetPublicPartySlot(b);
        u8 prevSlot = sHostAiBridge.lastObservedSlot[b];
        bool32 wasAlive = ((sHostAiBridge.lastObservedAliveMask & (1u << b)) != 0u);

        if (present)
        {
            aliveNow |= (u8)(1u << b);
            if (!wasAlive || prevSlot != pubSlot)
            {
                u16 pubSpecies = (u16)(IsBattlerIllusionActive(b) && GetBattlerSide(b) == B_SIDE_PLAYER
                    ? GetIllusionMonSpecies(b)
                    : gBattleMons[b].species);
                CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_SWITCH_IN, b, pubSlot, pubSpecies, 0u, 0u);
            }
            sHostAiBridge.lastObservedSlot[b] = pubSlot;
        }
        else if (wasAlive)
        {
            CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_FAINTED, b, prevSlot, 0u, 0u, 0u);
            sHostAiBridge.lastObservedSlot[b] = PARTY_SLOT_NONE;
        }
    }
    sHostAiBridge.lastObservedAliveMask = aliveNow;
}

static void FillActiveSlotSnapshot(struct CustomMgbaAiBattleActiveSlot *dst, enum BattlerId battler)
{
    const struct BattlePokemon *bMon = &gBattleMons[battler];
    enum BattleSide side = GetBattlerSide(battler);
    enum Gimmick activeGimmick = (gBattleStruct != NULL) ? GetActiveGimmick(battler) : GIMMICK_NONE;
    u8 pct = ComputePublicHpPct(bMon->hp, bMon->maxHP);

    memset(dst, 0, sizeof(*dst));
    dst->hpPct = pct;
    dst->status1 = bMon->status1;
    dst->status2 = PackPublicVolatileFlags(bMon);
    dst->status3 = 0u;
    /* Map ATK, DEF, SPATK, SPDEF, SPEED, ACC, EVASION as signed offsets [-6..+6]. */
    dst->statStages[0] = (s8)(bMon->statStages[STAT_ATK] - DEFAULT_STAT_STAGE);
    dst->statStages[1] = (s8)(bMon->statStages[STAT_DEF] - DEFAULT_STAT_STAGE);
    dst->statStages[2] = (s8)(bMon->statStages[STAT_SPATK] - DEFAULT_STAT_STAGE);
    dst->statStages[3] = (s8)(bMon->statStages[STAT_SPDEF] - DEFAULT_STAT_STAGE);
    dst->statStages[4] = (s8)(bMon->statStages[STAT_SPEED] - DEFAULT_STAT_STAGE);
    dst->statStages[5] = (s8)(bMon->statStages[STAT_ACC] - DEFAULT_STAT_STAGE);
    dst->statStages[6] = (s8)(bMon->statStages[STAT_EVASION] - DEFAULT_STAT_STAGE);
    dst->activeGimmick = (u8)activeGimmick;
    dst->protectStreak = (u8)bMon->volatiles.consecutiveMoveUses;
    dst->tauntTurns = (u8)bMon->volatiles.tauntTimer;
    dst->encoreTurns = (u8)bMon->volatiles.encoreTimer;
    dst->disableTurns = (u8)bMon->volatiles.disableTimer;
    dst->transformedFlag = bMon->volatiles.transformed ? 1u : 0u;

    if (side == B_SIDE_PLAYER)
    {
        /* Strict non-peeking: scale HP to 0..100, expose only revealed traits. */
        u8 flank = GetPlayerFlankSlot(battler);
        bool32 illusionOn = IsBattlerIllusionActive(battler);
        enum Species visualSpecies = illusionOn ? GetIllusionMonSpecies(battler) : bMon->species;
        u8 pubSlot = GetPublicPartySlot(battler);
        u8 t1 = TYPE_NONE;
        u8 t2 = TYPE_NONE;
        u8 policy = TYPE_DISPLAY_PUBLIC;

        ExtractPublicSpeciesTypes(visualSpecies, &dst->species, &t1, &t2, &policy);
        dst->partySlot = pubSlot;
        dst->curHp = pct;
        dst->maxHp = 100u;
        dst->hpScaled = 1u;
        dst->substituteHp = bMon->volatiles.substitute ? 1u : 0u;
        dst->choicedMove_or_0 = 0u;
        dst->teraType = (activeGimmick == GIMMICK_TERA) ? (u8)GetBattlerTeraType(battler) : (u8)TYPE_NONE;

        if (!illusionOn)
        {
            u8 revFlags = sHostAiBridge.oppActiveRevealFlags[flank];
            if (revFlags & AIB_REV_ABILITY)
                dst->ability_or_0 = sHostAiBridge.oppActiveAbility[flank];
            else if (pubSlot < PARTY_SIZE)
                dst->ability_or_0 = sHostAiBridge.oppRevealedAbility[pubSlot];

            if (revFlags & AIB_REV_PASSIVE)
                dst->passive_or_0 = sHostAiBridge.oppActivePassive[flank];
            else if (pubSlot < PARTY_SIZE)
                dst->passive_or_0 = sHostAiBridge.oppRevealedPassive[pubSlot];

            if (revFlags & AIB_REV_ITEM_LOST)
                dst->item_or_0 = 0u;
            else if (revFlags & AIB_REV_ITEM)
                dst->item_or_0 = sHostAiBridge.oppActiveItem[flank];
            else if (pubSlot < PARTY_SIZE && !(sHostAiBridge.oppItemLostMask & (1u << pubSlot)))
                dst->item_or_0 = sHostAiBridge.oppRevealedItem[pubSlot];
        }

        if (policy == TYPE_DISPLAY_PUBLIC && !illusionOn)
        {
            dst->typeOverride[0] = (u8)bMon->types[0];
            dst->typeOverride[1] = (u8)bMon->types[1];
        }
        else if (activeGimmick == GIMMICK_TERA)
        {
            dst->typeOverride[0] = dst->teraType;
            dst->typeOverride[1] = dst->teraType;
        }
        else
        {
            dst->typeOverride[0] = t1;
            dst->typeOverride[1] = t2;
        }
    }
    else
    {
        /* AI's own slot carries exact known HP, ability, passive, item, and lock. */
        dst->species = (u16)bMon->species;
        dst->ability_or_0 = (u16)bMon->ability;
        dst->item_or_0 = (u16)bMon->item;
#if CUSTOM_PASSIVE_ABILITY
        dst->passive_or_0 = (u16)CustomPassive_GetBattlerPassive(battler);
#else
        dst->passive_or_0 = 0u;
#endif
        dst->curHp = bMon->hp;
        dst->maxHp = bMon->maxHP;
        dst->hpScaled = 0u;
        dst->substituteHp = bMon->volatiles.substitute ? (u16)bMon->volatiles.substituteHP : 0u;
        dst->choicedMove_or_0 = (gBattleStruct != NULL) ? (u16)gBattleStruct->choicedMove[battler] : 0u;
        dst->partySlot = (u8)gBattlerPartyIndexes[battler];
        dst->teraType = (u8)GetBattlerTeraType(battler);
        dst->typeOverride[0] = (u8)bMon->types[0];
        dst->typeOverride[1] = (u8)bMon->types[1];
    }
}

static void BuildThinkPacket(struct CustomMgbaAiBattlePacket *outPkt, enum BattlerId actingBattler, u8 promptType)
{
    u8 activeMask = 0u;
    u8 selfAliveMask = 0u;
    u8 selfLimit;
    u8 oppCount = gBattlersCount;
    bool32 isSync = CustomMgbaExt_IsHeadlessSyncMode();

    if (oppCount > MAX_BATTLERS_COUNT)
        oppCount = MAX_BATTLERS_COUNT;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_AI_BATTLE_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->commandId = CUSTOM_MGBA_CMD_AI_BATTLE_V1;
    outPkt->opCode = CUSTOM_MGBA_AIB_OP_THINK_START;
    outPkt->reqMode = isSync ? CUSTOM_MGBA_AIB_REQ_SYNC_BLOCKING : CUSTOM_MGBA_AIB_REQ_ASYNC;

    outPkt->payload.think.turnNumber = gBattleTurnCounter;
    outPkt->payload.think.timeBudgetMs = isSync ? CUSTOM_AIB_DEFAULT_SYNC_MS : CUSTOM_AIB_DEFAULT_ASYNC_MS;
    outPkt->payload.think.promptType = promptType;
    outPkt->payload.think.weather = MapWeatherCode();
    outPkt->payload.think.weatherTurns = (gBattleStruct != NULL)
        ? MaskExtendedDurationForAi((enum BattleSide)gBattleStruct->weatherSide,
                                    gBattleStruct->weatherDuration,
                                    gBattleStruct->weatherDurationTotal,
                                    5u)
        : 0u;
    outPkt->payload.think.terrain = gFieldTimers.terrain;
    outPkt->payload.think.terrainTurns = MaskExtendedDurationForAi((enum BattleSide)gFieldTimers.terrainSide,
                                                                   gFieldTimers.terrainTimer,
                                                                   gFieldTimers.terrainTimerTotal,
                                                                   5u);
    outPkt->payload.think.trickRoomTurns = gFieldTimers.trickRoomTimer;
    outPkt->payload.think.gravityTurns = gFieldTimers.gravityTimer;

    for (u8 side = 0; side < NUM_BATTLE_SIDES; side++)
    {
        outPkt->payload.think.sideScreens[side][0] = MaskExtendedDurationForAi((enum BattleSide)side,
                                                                               gSideTimers[side].reflectTimer,
                                                                               gSideTimers[side].reflectTimerTotal,
                                                                               5u);
        outPkt->payload.think.sideScreens[side][1] = MaskExtendedDurationForAi((enum BattleSide)side,
                                                                               gSideTimers[side].lightscreenTimer,
                                                                               gSideTimers[side].lightscreenTimerTotal,
                                                                               5u);
        outPkt->payload.think.sideScreens[side][2] = MaskExtendedDurationForAi((enum BattleSide)side,
                                                                               gSideTimers[side].auroraVeilTimer,
                                                                               gSideTimers[side].auroraVeilTimerTotal,
                                                                               5u);
        outPkt->payload.think.sideScreens[side][3] = (u8)gSideTimers[side].tailwindTimer;
        outPkt->payload.think.sideHazards[side] = MapHazardsMask((enum BattleSide)side);
    }

    for (u8 b = 0; b < oppCount; b++)
    {
        enum BattlerPosition pos = GetBattlerPosition(b);
        if ((u32)pos >= (u32)MAX_BATTLERS_COUNT)
            continue;
        if ((gAbsentBattlerFlags & (1u << b)) != 0u || gBattleMons[b].hp == 0u)
            continue;
        activeMask |= (u8)(1u << pos);
        FillActiveSlotSnapshot(&outPkt->payload.think.active[pos], b);
        if (GetBattlerSide(b) == B_SIDE_OPPONENT)
        {
            u8 flank = GetOpponentFlankSlot(b);
            if (promptType == CUSTOM_AIB_PROMPT_ACTION)
                outPkt->payload.think.slotOrderNeeded |= (u8)(1u << flank);
            else if (b == actingBattler)
                outPkt->payload.think.slotOrderNeeded |= (u8)(1u << flank);

            if (promptType == CUSTOM_AIB_PROMPT_ACTION && !IsSwitchinValid(b))
                outPkt->payload.think.selfSwitchForbiddenMask |= (u8)(1u << flank);
        }
    }

    if (promptType != CUSTOM_AIB_PROMPT_ACTION && actingBattler < MAX_BATTLERS_COUNT)
    {
        u8 flank = GetOpponentFlankSlot(actingBattler);
        outPkt->payload.think.slotOrderNeeded = (u8)(1u << flank);
        outPkt->payload.think.forcedSwitchSlotMask = (u16)(1u << flank);
    }

    selfLimit = gPartiesCount[B_TRAINER_OPPONENT_A];
    if (selfLimit > PARTY_SIZE)
        selfLimit = PARTY_SIZE;
    for (u8 i = 0; i < selfLimit; i++)
    {
        if (IsMonValidAndAliveForBattle(&gParties[B_TRAINER_OPPONENT_A][i]))
            selfAliveMask |= (u8)(1u << i);
    }

    outPkt->payload.think.activeMask = activeMask;
    outPkt->payload.think.oppPartyFaintedMask = sHostAiBridge.oppPartyFaintedMask;
    outPkt->payload.think.oppPartySeenMask = sHostAiBridge.oppPartySeenMask;
    outPkt->payload.think.oppGimmickUsedMask = sHostAiBridge.oppGimmickUsedMask;
    outPkt->payload.think.selfGimmickUsedMask = sHostAiBridge.selfGimmickUsedMask;
    outPkt->payload.think.selfPartyAliveMask = selfAliveMask;
}

/*
 * Expands ring entry at logical offset `index` (0 = oldest queued) into the
 * 16-byte HPTL wire event struct without mutating the ring buffer.
 */
static void FillWireObserveEvent(u8 index, struct CustomMgbaAiBattleEvent *dst)
{
    u8 idx = (u8)((sHostAiBridge.eventHead + index) % CUSTOM_AIB_EVENT_RING_CAP);
    const struct CompactAiBattleEvent *src = &sHostAiBridge.events[idx];

    dst->eventSeq = sHostAiBridge.nextEventSeq + index + 1u;
    dst->eventType = src->eventType;
    dst->battler = src->battler;
    dst->partySlot = src->partySlot;
    dst->flags = src->flags;
    dst->arg0 = src->arg0;
    dst->arg1 = src->arg1;
    dst->arg2 = src->arg2;
    dst->arg3 = 0u;
}

static bool32 FlushPendingEvents(void)
{
    struct CustomMgbaAiBattlePacket *pkt;
    u8 sendCount;
    bool32 handled;

    if (sHostAiBridge.eventCount == 0u)
        return TRUE;

    pkt = CustomMgbaExt_GetAiBattleBuf();
    memset(pkt, 0, sizeof(*pkt));
    pkt->opCode = CUSTOM_MGBA_AIB_OP_OBSERVE_EVENTS;
    pkt->reqMode = CUSTOM_MGBA_AIB_REQ_SYNC_BLOCKING;

    sendCount = sHostAiBridge.eventCount;
    if (sendCount > CUSTOM_AIB_EVENT_RING_CAP)
        sendCount = CUSTOM_AIB_EVENT_RING_CAP;

    for (u8 i = 0; i < sendCount; i++)
        FillWireObserveEvent(i, &pkt->payload.observe.events[i]);
    pkt->payload.observe.eventCount = sendCount;

    handled = CustomMgbaExt_SendAiBattleRpc(pkt);
    /* Commit dequeue only after host explicitly acknowledges OK. */
    if (!handled || pkt->outStatus != CUSTOM_MGBA_AIB_STATUS_OK)
        return FALSE;

    sHostAiBridge.nextEventSeq += sendCount;
    sHostAiBridge.eventHead = 0u;
    sHostAiBridge.eventCount = 0u;
    return TRUE;
}

static bool32 EnsureHostInitialized(void)
{
    struct CustomMgbaAiBattlePacket *pkt;

    if (sHostAiBridge.initialized)
        return TRUE;
    if (sHostAiBridge.initFailed)
        return FALSE;

    pkt = CustomMgbaExt_GetAiBattleBuf();
    BuildInitPacket(pkt);
    if (!CustomMgbaExt_SendAiBattleRpc(pkt)
     || pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_ERR_NO_DB
     || pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_ERR_INVALID)
    {
        sHostAiBridge.initFailed = TRUE;
        return FALSE;
    }

    sHostAiBridge.initialized = TRUE;
    return TRUE;
}

static bool32 SyncSelfParty(void)
{
    struct CustomMgbaAiBattlePacket *pkt = CustomMgbaExt_GetAiBattleBuf();
    BuildSyncSelfPacket(pkt);
    if (!CustomMgbaExt_SendAiBattleRpc(pkt))
        return FALSE;
    return pkt->outStatus != CUSTOM_MGBA_AIB_STATUS_ERR_NO_DB
        && pkt->outStatus != CUSTOM_MGBA_AIB_STATUS_ERR_INVALID;
}

static bool32 IsLegalSwitchSlot(enum BattlerId battler, u8 slot, bool32 checkTrapped)
{
    enum BattlerId battler1, battler2;
    s32 lastId = GetAILastPartyIndex(battler);
    enum BattleTrainer trainer = GetBattlerTrainer(battler);

    if (slot >= PARTY_SIZE || (s32)slot >= lastId || trainer >= MAX_BATTLE_TRAINERS)
        return FALSE;
    if (checkTrapped && !IsSwitchinValid(battler))
        return FALSE;
    if (!IsMonValidAndAliveForBattle(&gParties[trainer][slot]))
        return FALSE;

    if (!IsDoubleBattle())
    {
        battler1 = battler2 = GetBattlerAtPosition(B_POSITION_OPPONENT_LEFT);
    }
    else
    {
        battler1 = GetBattlerAtPosition(B_POSITION_OPPONENT_LEFT);
        battler2 = GetBattlerAtPosition(B_POSITION_OPPONENT_RIGHT);
    }

    if (IsPartyMonOnFieldOrChosenToSwitch(battler, (enum PartySlot)slot, battler1, battler2))
        return FALSE;
    if (slot == sHostAiBridge.partnerChosenSwitchSlot)
        return FALSE;
    return TRUE;
}

static bool32 IsLegalMoveDecision(enum BattlerId battler, const struct CustomMgbaAiBattleDecision *dec, enum BattlerId *outTarget)
{
    u32 limitations;
    enum Move move;
    enum MoveTarget targetType;
    enum BattlerId target;

    if (dec->moveSlot >= MAX_MON_MOVES)
        return FALSE;
    move = gBattleMons[battler].moves[dec->moveSlot];
    if (move == MOVE_NONE)
        return FALSE;

    limitations = CheckMoveLimitations(battler, 0u, MOVE_LIMITATIONS_ALL);
    if ((limitations & (1u << dec->moveSlot)) != 0u)
        return FALSE;

    if (dec->targetBattler >= MAX_BATTLERS_COUNT)
        return FALSE;
    target = (enum BattlerId)dec->targetBattler;
    targetType = GetBattlerMoveSelectionTargetType(battler, move);

    if (targetType == TARGET_SELECTED)
    {
        if (target >= gBattlersCount || target == battler || !CanTargetBattler(battler, target, move))
            return FALSE;
    }
    else if (targetType == TARGET_ALLY)
    {
        target = GetPartnerBattler(battler);
        if (target >= gBattlersCount || !CanTargetBattler(battler, target, move))
            return FALSE;
    }
    else if (targetType == TARGET_USER_OR_ALLY)
    {
        if (!IsBattlerAlly(battler, target) || !CanTargetBattler(battler, target, move))
            target = battler;
    }
    else if (targetType == TARGET_USER || targetType == TARGET_ALL_BATTLERS || targetType == TARGET_FIELD)
    {
        target = battler;
    }
    else if (target >= gBattlersCount || !CanTargetBattler(battler, target, move))
    {
        target = GetDefaultSelectionTarget(battler, targetType);
    }

    *outTarget = target;
    return TRUE;
}

static void CacheTurnDecisions(const struct CustomMgbaAiBattlePacket *pkt, u8 promptType)
{
    if (promptType != CUSTOM_AIB_PROMPT_ACTION)
        return;
    sHostAiBridge.cachedTurn = gBattleTurnCounter;
    sHostAiBridge.cachedDec[0] = pkt->outDecisions[0];
    sHostAiBridge.cachedDec[1] = pkt->outDecisions[1];
    sHostAiBridge.cachedValidMask = 0x3u;
}

static bool32 MaybeResetOnNewBattle(void)
{
    if (sHostAiBridge.initialized && gBattleTurnCounter == 0u && sHostAiBridge.lastTurnSeen > 0u)
    {
        ResetHostBridgeState();
        return TRUE;
    }
    sHostAiBridge.lastTurnSeen = gBattleTurnCounter;
    return FALSE;
}

void CustomAiBattle_OnBattleStart(void)
{
    ResetHostBridgeState();
}

void CustomAiBattle_RecordPublicEvent(u8 eventType, enum BattlerId battler, u8 partySlot, u16 arg0, u16 arg1, u16 arg2)
{
    u8 idx;
    u8 flags = 0u;
    struct CompactAiBattleEvent *ev;

    if (eventType == 0u || battler >= MAX_BATTLERS_COUNT)
        return;

    if (eventType == CUSTOM_AIB_EVT_ABILITY_REVEALED)
    {
        if (arg0 == ABILITY_NONE || arg0 >= ABILITIES_COUNT)
            return;
        if ((arg1 & 1u) != 0u)
        {
            if (gBattleMons[battler].volatiles.gastroAcid
             && (!gAbilitiesInfo[arg0].cantBeSuppressed
              || (gBattleMons[battler].volatiles.transformed && arg0 == ABILITY_COMATOSE)))
                return;
            flags |= CUSTOM_AIB_EVENT_FLAG_PASSIVE;
        }
    }

    /* Update local non-peeking reveal state for player-side slots. */
    if (GetBattlerSide(battler) == B_SIDE_PLAYER)
    {
        u8 flank = GetPlayerFlankSlot(battler);
        bool32 illusionOn = IsBattlerIllusionActive(battler);

        /* Under active player Illusion, suppress secret payloads and never enqueue the real partySlot. */
        if (illusionOn)
        {
            if (eventType == CUSTOM_AIB_EVT_MOVE_USED
             || eventType == CUSTOM_AIB_EVT_ABILITY_REVEALED
             || eventType == CUSTOM_AIB_EVT_ITEM_REVEALED
             || eventType == CUSTOM_AIB_EVT_ITEM_LOST
             || eventType == CUSTOM_AIB_EVT_GIMMICK_USED)
            {
                return;
            }
            if (eventType == CUSTOM_AIB_EVT_SWITCH_IN || eventType == CUSTOM_AIB_EVT_FAINTED)
            {
                partySlot = GetPublicPartySlot(battler);
                if (eventType == CUSTOM_AIB_EVT_SWITCH_IN)
                    arg0 = (u16)GetIllusionMonSpecies(battler);
            }
        }

        switch (eventType)
        {
        case CUSTOM_AIB_EVT_SWITCH_IN:
            ClearPlayerActiveReveals(flank);
            if (!illusionOn && partySlot < PARTY_SIZE)
                sHostAiBridge.oppPartySeenMask |= (u8)(1u << partySlot);
            break;
        case CUSTOM_AIB_EVT_ABILITY_REVEALED:
            if (!illusionOn)
            {
                if (flags & CUSTOM_AIB_EVENT_FLAG_PASSIVE)
                {
                    sHostAiBridge.oppActivePassive[flank] = arg0;
                    sHostAiBridge.oppActiveRevealFlags[flank] |= AIB_REV_PASSIVE;
                    /* Skip HPTL enqueue so transient transformed passives never corrupt host party beliefs. */
                    if (gBattleMons[battler].volatiles.transformed)
                        return;
                    if (partySlot < PARTY_SIZE)
                        sHostAiBridge.oppRevealedPassive[partySlot] = arg0;
                }
                else
                {
                    sHostAiBridge.oppActiveAbility[flank] = arg0;
                    sHostAiBridge.oppActiveRevealFlags[flank] |= AIB_REV_ABILITY;
                    /* Skip HPTL enqueue so transformed, suppressed, or overwritten abilities stay transient. */
                    if (gBattleMons[battler].volatiles.transformed
                     || gBattleMons[battler].volatiles.gastroAcid
                     || gBattleMons[battler].volatiles.overwrittenAbility != ABILITY_NONE)
                        return;
                    if (partySlot < PARTY_SIZE)
                        sHostAiBridge.oppRevealedAbility[partySlot] = arg0;
                }
            }
            break;
        case CUSTOM_AIB_EVT_ITEM_REVEALED:
            if (!illusionOn && arg0 != ITEM_NONE)
            {
                sHostAiBridge.oppActiveItem[flank] = arg0;
                sHostAiBridge.oppActiveRevealFlags[flank] |= AIB_REV_ITEM;
                sHostAiBridge.oppActiveRevealFlags[flank] &= (u8)~AIB_REV_ITEM_LOST;
                if (partySlot < PARTY_SIZE)
                {
                    sHostAiBridge.oppRevealedItem[partySlot] = arg0;
                    sHostAiBridge.oppItemLostMask &= (u8)~(1u << partySlot);
                }
            }
            break;
        case CUSTOM_AIB_EVT_ITEM_LOST:
            if (!illusionOn)
            {
                sHostAiBridge.oppActiveItem[flank] = ITEM_NONE;
                sHostAiBridge.oppActiveRevealFlags[flank] &= (u8)~AIB_REV_ITEM;
                sHostAiBridge.oppActiveRevealFlags[flank] |= AIB_REV_ITEM_LOST;
                if (partySlot < PARTY_SIZE)
                {
                    sHostAiBridge.oppRevealedItem[partySlot] = ITEM_NONE;
                    sHostAiBridge.oppItemLostMask |= (u8)(1u << partySlot);
                }
            }
            break;
        case CUSTOM_AIB_EVT_GIMMICK_USED:
            if (!illusionOn && arg0 < 8u)
                sHostAiBridge.oppGimmickUsedMask |= (u8)(1u << arg0);
            break;
        case CUSTOM_AIB_EVT_ILLUSION_BREAK:
            ClearPlayerActiveReveals(flank);
            if (partySlot < PARTY_SIZE)
                sHostAiBridge.oppPartySeenMask |= (u8)(1u << partySlot);
            break;
        case CUSTOM_AIB_EVT_FAINTED:
            ClearPlayerActiveReveals(flank);
            if (!illusionOn && partySlot < PARTY_SIZE)
                sHostAiBridge.oppPartyFaintedMask |= (u8)(1u << partySlot);
            break;
        default:
            break;
        }
    }
    else if (eventType == CUSTOM_AIB_EVT_GIMMICK_USED && arg0 < 8u)
    {
        sHostAiBridge.selfGimmickUsedMask |= (u8)(1u << arg0);
    }

    /* FIFO ring buffer capped at 24 entries; oldest entry overwritten when full. */
    if (sHostAiBridge.eventCount < CUSTOM_AIB_EVENT_RING_CAP)
    {
        idx = (u8)((sHostAiBridge.eventHead + sHostAiBridge.eventCount) % CUSTOM_AIB_EVENT_RING_CAP);
        sHostAiBridge.eventCount++;
    }
    else
    {
        idx = sHostAiBridge.eventHead;
        sHostAiBridge.eventHead = (u8)((sHostAiBridge.eventHead + 1u) % CUSTOM_AIB_EVENT_RING_CAP);
        sHostAiBridge.nextEventSeq++;
    }

    ev = &sHostAiBridge.events[idx];
    ev->eventType = eventType;
    ev->battler = (u8)battler;
    ev->partySlot = partySlot;
    ev->flags = flags;
    ev->arg0 = arg0;
    ev->arg1 = arg1;
    ev->arg2 = arg2;
}

bool32 CustomAiBattle_BuildFallbackDecision(enum BattlerId battler, u8 promptType, struct CustomMgbaAiBattleDecision *outDec)
{
    if (outDec == NULL || battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    memset(outDec, 0, sizeof(*outDec));
    if (promptType == CUSTOM_AIB_PROMPT_ACTION)
    {
        u32 limitations = CheckMoveLimitations(battler, 0u, MOVE_LIMITATIONS_ALL);
        for (u8 slot = 0; slot < MAX_MON_MOVES; slot++)
        {
            enum Move move = gBattleMons[battler].moves[slot];
            if (move == MOVE_NONE || (limitations & (1u << slot)) != 0u)
                continue;
            outDec->actionType = AIB_ACT_MOVE;
            outDec->moveSlot = slot;
            outDec->targetBattler = (u8)GetDefaultSelectionTarget(battler, GetBattlerMoveSelectionTargetType(battler, move));
            outDec->switchPartySlot = PARTY_SLOT_NONE;
            outDec->reasonCode = 0xFEu;
            return TRUE;
        }
        return FALSE;
    }

    for (u8 slot = 0; slot < PARTY_SIZE; slot++)
    {
        if (IsLegalSwitchSlot(battler, slot, FALSE))
        {
            outDec->actionType = AIB_ACT_SWITCH;
            outDec->switchPartySlot = slot;
            outDec->reasonCode = 0xFEu;
            return TRUE;
        }
    }
    return FALSE;
}

bool32 CustomAiBattle_ApplyOpponentDecision(enum BattlerId battler, u8 promptType, const struct CustomMgbaAiBattleDecision *dec)
{
    if (dec == NULL || battler >= MAX_BATTLERS_COUNT)
        return FALSE;

    if (promptType == CUSTOM_AIB_PROMPT_ACTION && dec->actionType == AIB_ACT_MOVE)
    {
        enum BattlerId target = B_BATTLER_0;
        enum Gimmick usableGimmick;

        if (!IsLegalMoveDecision(battler, dec, &target))
            return FALSE;

        usableGimmick = (gBattleStruct != NULL) ? gBattleStruct->gimmick.usableGimmick[battler] : GIMMICK_NONE;
        if (dec->gimmickFlags != 0u
         && usableGimmick != GIMMICK_NONE
         && (dec->gimmickFlags & (1u << usableGimmick)) != 0u
         && !HasTrainerUsedGimmick(battler, usableGimmick))
        {
            SetAIUsingGimmick(battler, USE_GIMMICK);
        }
        else
        {
            SetAIUsingGimmick(battler, NO_GIMMICK);
        }

        gAiBattleData->chosenMoveIndex[battler] = (enum MoveSlot)dec->moveSlot;
        gAiBattleData->chosenTarget[battler] = target;
        BtlController_EmitTwoReturnValues(battler, B_COMM_TO_ENGINE, B_ACTION_USE_MOVE, (u16)(target << 8));
        BtlController_Complete(battler);
        return TRUE;
    }

    if (dec->actionType == AIB_ACT_SWITCH)
    {
        bool32 checkTrapped = (promptType == CUSTOM_AIB_PROMPT_ACTION);
        if (!IsLegalSwitchSlot(battler, dec->switchPartySlot, checkTrapped))
            return FALSE;

        if (promptType == CUSTOM_AIB_PROMPT_ACTION)
        {
            gBattleStruct->AI_monToSwitchIntoId[battler] = (enum PartySlot)dec->switchPartySlot;
            gBattleStruct->monToSwitchIntoId[battler] = (enum PartySlot)dec->switchPartySlot;
            gAiLogicData->monToSwitchInId[battler] = (enum PartySlot)dec->switchPartySlot;
            if (GetOpponentFlankSlot(battler) == 0u)
                sHostAiBridge.partnerChosenSwitchSlot = dec->switchPartySlot;
            SetAIUsingGimmick(battler, NO_GIMMICK);
            BtlController_EmitTwoReturnValues(battler, B_COMM_TO_ENGINE, B_ACTION_SWITCH, 0);
            BtlController_Complete(battler);
            return TRUE;
        }
        else
        {
            gBattleStruct->AI_monToSwitchIntoId[battler] = PARTY_SLOT_NONE;
            gBattleStruct->monToSwitchIntoId[battler] = (enum PartySlot)dec->switchPartySlot;
#if TESTING
            TestRunner_Battle_CheckSwitch(battler, (enum PartySlot)dec->switchPartySlot);
#endif
            BtlController_EmitChosenMonReturnValue(battler, B_COMM_TO_ENGINE, (enum PartySlot)dec->switchPartySlot, NULL);
            BtlController_Complete(battler);
            return TRUE;
        }
    }

    return FALSE;
}

static bool32 StartHostThink(enum BattlerId battler, u8 promptType)
{
    struct CustomMgbaAiBattlePacket *pkt;
    u8 flank = GetOpponentFlankSlot(battler);

    if (!CustomMgbaExt_Probe())
        return FALSE;

    MaybeResetOnNewBattle();
    if (sHostAiBridge.lastPartnerClearTurn != gBattleTurnCounter)
    {
        sHostAiBridge.partnerChosenSwitchSlot = PARTY_SLOT_NONE;
        sHostAiBridge.lastPartnerClearTurn = gBattleTurnCounter;
    }

    if (!EnsureHostInitialized())
        return FALSE;
    if (!SyncSelfParty())
        return FALSE;

    SyncObservedFieldTransitions();
    if (!FlushPendingEvents())
        return FALSE;

    pkt = CustomMgbaExt_GetAiBattleBuf();
    BuildThinkPacket(pkt, battler, promptType);
    if (!CustomMgbaExt_SendAiBattleRpc(pkt))
        return FALSE;

    if (pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_ERR_NO_DB
     || pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_ERR_INVALID)
    {
        return FALSE;
    }

    if (pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_PENDING)
    {
        sHostAiBridge.pollActive = TRUE;
        sHostAiBridge.pollBattler = (u8)battler;
        sHostAiBridge.pollPromptType = promptType;
        sHostAiBridge.pollFrames = 0u;
        return TRUE;
    }

    if (pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_OK
     || pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_TIMEOUT_BEST)
    {
        CacheTurnDecisions(pkt, promptType);
        if (CustomAiBattle_ApplyOpponentDecision(battler, promptType, &pkt->outDecisions[flank]))
        {
            sHostAiBridge.cachedValidMask &= (u8)~(1u << flank);
            return TRUE;
        }
        sHostAiBridge.cachedValidMask &= (u8)~(1u << flank);
        return FALSE;
    }

    return FALSE;
}

bool32 CustomAiBattle_TryStartOpponentAction(enum BattlerId battler)
{
    u8 flank;

    if (!CustomMgbaExt_Probe() || battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    if (!IsTrainerBattle() || HasAnyBattleFlags(BATTLE_TYPE_PALACE | BATTLE_TYPE_MULTI | BATTLE_TYPE_TWO_OPPONENTS))
        return FALSE;

    MaybeResetOnNewBattle();
    if (sHostAiBridge.lastPartnerClearTurn != gBattleTurnCounter)
    {
        sHostAiBridge.partnerChosenSwitchSlot = PARTY_SLOT_NONE;
        sHostAiBridge.lastPartnerClearTurn = gBattleTurnCounter;
    }
    flank = GetOpponentFlankSlot(battler);

    /* Reuse Doubles partner decision computed jointly during Left's think step. */
    if (IsDoubleBattle()
     && flank == 1u
     && sHostAiBridge.cachedTurn == gBattleTurnCounter
     && (sHostAiBridge.cachedValidMask & (1u << 1)) != 0u)
    {
        sHostAiBridge.cachedValidMask &= (u8)~(1u << 1);
        if (CustomAiBattle_ApplyOpponentDecision(battler, CUSTOM_AIB_PROMPT_ACTION, &sHostAiBridge.cachedDec[1]))
            return TRUE;
    }

    return StartHostThink(battler, CUSTOM_AIB_PROMPT_ACTION);
}

bool32 CustomAiBattle_TryStartOpponentSwitch(enum BattlerId battler, u8 promptType)
{
    if (!CustomMgbaExt_Probe() || battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    if (!IsTrainerBattle() || HasAnyBattleFlags(BATTLE_TYPE_PALACE | BATTLE_TYPE_MULTI | BATTLE_TYPE_TWO_OPPONENTS))
        return FALSE;

    return StartHostThink(battler, promptType);
}

bool32 CustomAiBattle_StepOpponentPoll(enum BattlerId battler, u8 promptType, struct CustomMgbaAiBattleDecision *outDec)
{
    struct CustomMgbaAiBattlePacket *pkt;
    u8 flank;

    if (outDec == NULL || battler >= MAX_BATTLERS_COUNT)
    {
        sHostAiBridge.pollActive = FALSE;
        return FALSE;
    }

    if (sHostAiBridge.pollDeadlineExpired || sHostAiBridge.pollFrames >= CUSTOM_AIB_POLL_DEADLINE_FRAMES)
    {
        sHostAiBridge.pollActive = FALSE;
        sHostAiBridge.pollFrames = 0u;
        sHostAiBridge.pollDeadlineExpired = FALSE;
        return CustomAiBattle_BuildFallbackDecision(battler, promptType, outDec);
    }

    sHostAiBridge.pollFrames++;
    pkt = CustomMgbaExt_GetAiBattleBuf();
    memset(pkt, 0, sizeof(*pkt));
    pkt->opCode = CUSTOM_MGBA_AIB_OP_THINK_POLL;
    pkt->reqMode = CUSTOM_MGBA_AIB_REQ_ASYNC;

    if (!CustomMgbaExt_SendAiBattleRpc(pkt)
     || pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_ERR_NO_DB
     || pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_ERR_INVALID)
    {
        sHostAiBridge.pollActive = FALSE;
        sHostAiBridge.pollFrames = 0u;
        return CustomAiBattle_BuildFallbackDecision(battler, promptType, outDec);
    }

    if (pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_PENDING)
    {
        if (sHostAiBridge.pollFrames >= CUSTOM_AIB_POLL_DEADLINE_FRAMES)
        {
            sHostAiBridge.pollActive = FALSE;
            sHostAiBridge.pollFrames = 0u;
            return CustomAiBattle_BuildFallbackDecision(battler, promptType, outDec);
        }
        return FALSE;
    }

    sHostAiBridge.pollActive = FALSE;
    sHostAiBridge.pollFrames = 0u;
    flank = GetOpponentFlankSlot(battler);

    if (pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_OK
     || pkt->outStatus == CUSTOM_MGBA_AIB_STATUS_TIMEOUT_BEST)
    {
        CacheTurnDecisions(pkt, promptType);
        *outDec = pkt->outDecisions[flank];
        sHostAiBridge.cachedValidMask &= (u8)~(1u << flank);
        return TRUE;
    }

    return CustomAiBattle_BuildFallbackDecision(battler, promptType, outDec);
}

static bool32 IsHostAiBattleEligible(void)
{
    if (sHostAiBridge.initFailed)
        return FALSE;
    if (!IsTrainerBattle())
        return FALSE;
    if (HasAnyBattleFlags(BATTLE_TYPE_PALACE
                        | BATTLE_TYPE_MULTI
                        | BATTLE_TYPE_TWO_OPPONENTS
                        | BATTLE_TYPE_INGAME_PARTNER
                        | BATTLE_TYPE_LINK
                        | BATTLE_TYPE_RECORDED
                        | BATTLE_TYPE_RECORDED_LINK
                        | BATTLE_TYPE_SAFARI
                        | BATTLE_TYPE_CATCH_TUTORIAL
                        | BATTLE_TYPE_POKEDUDE
                        | BATTLE_TYPE_RAID))
        return FALSE;
    return TRUE;
}

static bool32 IsBattlerEligibleForHostDefer(enum BattlerId battler)
{
    if (!IsHostAiBattleEligible())
        return FALSE;
    if (battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    if (GetBattlerSide(battler) != B_SIDE_OPPONENT)
        return FALSE;
    if (gBattlerBattleController[battler] != BATTLE_CONTROLLER_OPPONENT)
        return FALSE;
    return TRUE;
}

/*
 * Returns TRUE when host HPTL owns all opponent AI decisions for this battle
 * so SetAiLogicDataForTurn can skip its GBA-CPU damage/prediction pass until a
 * fallback path actually needs it. Always FALSE without Poketopia mGBA.
 */
bool32 CustomAiBattle_ShouldDeferTurnAi(void)
{
    if (!CustomMgbaExt_Probe())
        return FALSE;
    return IsHostAiBattleEligible();
}

/*
 * Returns TRUE when ComputeAiBattlerDecisions(battler) can be skipped at turn
 * start because OpponentHandleChooseAction will delegate battler to host HPTL.
 */
bool32 CustomAiBattle_ShouldDeferRomAi(enum BattlerId battler)
{
    if (!CustomMgbaExt_Probe())
        return FALSE;
    return IsBattlerEligibleForHostDefer(battler);
}

void CustomAiBattle_MarkTurnAiDeferred(bool32 deferred)
{
    sHostAiBridge.turnAiDeferred = deferred ? 1u : 0u;
}

/*
 * Lazily runs BattleAI_PopulateLogicDataForTurn(gAiLogicData) once if the
 * current turn deferred it. Preserves fields cleared/set since turn start
 * (such as ejectButtonSwitch and ejectPackSwitch).
 */
void CustomAiBattle_EnsureTurnAiLogicPopulated(void)
{
    if (!sHostAiBridge.turnAiDeferred || gAiLogicData == NULL)
        return;

    sHostAiBridge.turnAiDeferred = 0u;
    BattleAI_PopulateLogicDataForTurn(gAiLogicData);
}

/*
 * Ensures ROM AI turn logic and per-battler move/switch scoring exist before
 * falling back to AI_TrySwitchOrUseItem(battler).
 */
void CustomAiBattle_EnsureRomAiDecisionComputed(enum BattlerId battler)
{
    if (battler >= MAX_BATTLERS_COUNT || gAiLogicData == NULL)
        return;

    CustomAiBattle_EnsureTurnAiLogicPopulated();
    if (!(gAiLogicData->battlerMovesScored & (1u << battler)))
        ComputeAiBattlerDecisions(battler);
}

bool32 CustomAiBattle_IsPollPending(enum BattlerId battler)
{
    return sHostAiBridge.pollActive && sHostAiBridge.pollBattler == (u8)battler;
}

/*
 * Clears per-battle EWRAM caches (Doubles board-context cache and voluntary
 * switch anti-ping-pong cooldowns) at battle start and teardown so consecutive
 * Turn-0 battles with matching lead pairs never inherit stale bench scan data.
 *
 * Params:
 *   None.
 * Returns:
 *   None.
 */
void CustomAiBattle_ResetBattleState(void)
{
    u32 b;

    sBoardCtxValidMask = 0;
    sDoublesSwitchLastSeenTurn = 0;
    for (b = 0; b < MAX_BATTLERS_COUNT; b++)
        sLastDoublesVolSwitchTurn[b] = DOUBLES_SWITCH_TURN_NONE;
}

void CustomAiBattle_ResetHostBridgeForTest(void)
{
    ResetHostBridgeState();
}

bool32 CustomAiBattle_IsBattleEligibleForHostDeferForTest(enum BattlerId battler)
{
    return IsBattlerEligibleForHostDefer(battler);
}

bool32 CustomAiBattle_IsTurnAiDeferredForTest(void)
{
    return sHostAiBridge.turnAiDeferred != 0u;
}

void CustomAiBattle_BuildInitPacketForTest(struct CustomMgbaAiBattlePacket *outPkt)
{
    if (outPkt != NULL)
        BuildInitPacket(outPkt);
}

void CustomAiBattle_BuildSyncSelfPacketForTest(struct CustomMgbaAiBattlePacket *outPkt)
{
    if (outPkt != NULL)
        BuildSyncSelfPacket(outPkt);
}

void CustomAiBattle_BuildThinkPacketForTest(struct CustomMgbaAiBattlePacket *outPkt, enum BattlerId actingBattler, u8 promptType)
{
    if (outPkt != NULL)
        BuildThinkPacket(outPkt, actingBattler, promptType);
}

u8 CustomAiBattle_GetPendingEventCountForTest(void)
{
    return sHostAiBridge.eventCount;
}

bool32 CustomAiBattle_GetPendingEventForTest(u8 index, struct CustomMgbaAiBattleEvent *outEvent)
{
    if (outEvent == NULL || index >= sHostAiBridge.eventCount)
        return FALSE;

    FillWireObserveEvent(index, outEvent);
    return TRUE;
}

void CustomAiBattle_SetPollDeadlineExpiredForTest(bool32 expired)
{
    sHostAiBridge.pollDeadlineExpired = expired ? 1u : 0u;
    if (expired)
        sHostAiBridge.pollActive = TRUE;
}

#endif // CUSTOM_MGBA_EXT
