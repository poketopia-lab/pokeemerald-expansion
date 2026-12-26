#ifndef GUARD_CUSTOM_AI_BATTLE_H
#define GUARD_CUSTOM_AI_BATTLE_H

#include "global.h"
#include "battle.h"
#include "battle_ai_switch.h"

/*
 * Coordinates Doubles/Singles gimmick usage (Smart Tera, Dynamax/G-Max,
 * Mega, Z-Move) after upstream DecideTerastal(battler).
 * Respects CustomAiTeamSelect_GetBattlePlan() recommended slots when valid
 * (opponent side only) and evaluates 2v2 defensive/offensive/burn-immunity
 * Tera value in Doubles.
 */
void CustomAiBattle_DecideGimmick(enum BattlerId battler);

/*
 * Adjusts move score when battlerAtk is targeting its own Doubles partner
 * (battlerDef): single-target ally Weakness Policy / Steam Engine / Water
 * Compaction triggers, Beat Up -> Stamina / Rattled / Weak Armor, and
 * Simple Beam -> ally setup / Stored Power sweepers.
 */
s32 CustomAiBattle_AdjustPartnerMoveScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score);

/*
 * Adjusts tactical move score against foes/self (e.g. Perish Trap Protect /
 * Fake Out / Pivot stall turns while an opposing battler is trapped on
 * Perish Song).
 */
s32 CustomAiBattle_AdjustTacticalMoveScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score);

/*
 * Returns TRUE when tactical state demands switching battler out
 * (e.g. own Perish Song is on its final turn before fainting while an
 * opposing battler is Perish-trapped and a healthy bench mon is available).
 */
bool32 CustomAiBattle_ShouldSwitchForTactics(enum BattlerId battler);

/*
 * Returns a high-priority party slot to switch into (or PARTY_SLOT_NONE to
 * fall through to standard upstream scoring), e.g. switching Tatsugiri
 * (ABILITY_COMMANDER) in next to a living un-commandered Dondozo.
 */
enum PartySlot CustomAiBattle_GetPrioritySwitchIn(enum BattlerId battler, enum SwitchType switchType);

#endif // GUARD_CUSTOM_AI_BATTLE_H
