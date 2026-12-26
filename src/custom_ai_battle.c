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
    if (switchType == SWITCH_MID_BATTLE_OPTIONAL && gBattleMons[battler].species == SPECIES_DONDOZO)
        return PARTY_SLOT_NONE;

    partner = GetPartnerBattler(battler);
    if (!IsBattlerAlive(partner)
     || gBattleStruct->monToSwitchIntoId[partner] != PARTY_SLOT_NONE
     || GetBattlerTrainer(battler) != GetBattlerTrainer(partner)
     || gBattleMons[partner].species != SPECIES_DONDOZO
     || gBattleStruct->battlerState[partner].commanderSpecies != SPECIES_NONE)
        return PARTY_SLOT_NONE;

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

    return PARTY_SLOT_NONE;
}
