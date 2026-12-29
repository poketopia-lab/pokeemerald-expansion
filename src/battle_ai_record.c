#include "global.h"
#include "battle.h"
#include "battle_setup.h"
#include "battle_controllers.h"
#include "battle_factory.h"
#include "battle_ai_record.h"
#include "constants/abilities.h"
#include "constants/hold_effects.h"
#include "constants/battle_ai.h"
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
#include "custom/battle_hud.h"
#endif
#if CUSTOM_PASSIVE_ABILITY
#include "custom/passive.h"
#endif
#if CUSTOM_MGBA_EXT
#include "item.h"
#include "custom/ai_battle.h"
#endif

void RecordLastUsedMoveBy(enum BattlerId battlerId, enum Move move)
{
    u8 *index = &gBattleHistory->moveHistoryIndex[battlerId];

    if (++(*index) >= AI_MOVE_HISTORY_COUNT)
        *index = 0;
    gBattleHistory->moveHistory[battlerId][*index] = move;
}

void RecordKnownMove(enum BattlerId battler, enum Move move)
{
    s32 moveIndex;

    for (moveIndex = 0; moveIndex < MAX_MON_MOVES; moveIndex++)
    {
        if (gBattleMons[battler].moves[moveIndex] == move)
            break;
    }

    if (moveIndex < MAX_MON_MOVES && gBattleHistory->usedMoves[battler][moveIndex] == MOVE_NONE)
    {
        gBattleHistory->usedMoves[battler][moveIndex] = move;
        GetRecordedPartyMonData(battler)->moves[moveIndex] = move;
    }
}

void RecordAllMoves(enum BattlerId battler)
{
    memcpy(GetRecordedPartyMonData(battler)->moves, gBattleMons[battler].moves, MAX_MON_MOVES * sizeof(u16));
}

void RecordAbilityBattle(enum BattlerId battlerId, enum Ability abilityId)
{
#if CUSTOM_PASSIVE_ABILITY
    if (CustomPassive_IsPassiveTrigger(battlerId, abilityId))
    {
        CustomPassive_MarkBattlerRevealed(battlerId);
#if CUSTOM_MGBA_EXT
        CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ABILITY_REVEALED, battlerId, gBattlerPartyIndexes[battlerId], abilityId, 1u, 0u);
#endif
        return;
    }
#endif
    gBattleHistory->abilities[battlerId] = abilityId;
    GetRecordedPartyMonData(battlerId)->ability = abilityId;
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
    CustomBattleHud_RecordPublicAbility(battlerId, abilityId);
#endif
#if CUSTOM_MGBA_EXT
    CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ABILITY_REVEALED, battlerId, gBattlerPartyIndexes[battlerId], abilityId, 0u, 0u);
#endif
}

void RecordItemEffectBattle(enum BattlerId battlerId, enum HoldEffect itemEffect)
{
    gBattleHistory->itemEffects[battlerId] = itemEffect;
    GetRecordedPartyMonData(battlerId)->holdEffect = itemEffect;
#if CUSTOM_MGBA_EXT
    if (itemEffect == HOLD_EFFECT_NONE)
    {
        CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ITEM_LOST, battlerId, gBattlerPartyIndexes[battlerId], 0u, 0u, 0u);
    }
    else
    {
        enum Item item = gBattleMons[battlerId].item;
        if (item == ITEM_NONE || GetItemHoldEffect(item) != itemEffect)
            item = (GetItemHoldEffect(gLastUsedItem) == itemEffect) ? gLastUsedItem : ITEM_NONE;
        if (item != ITEM_NONE)
            CustomAiBattle_RecordPublicEvent(CUSTOM_AIB_EVT_ITEM_REVEALED, battlerId, gBattlerPartyIndexes[battlerId], item, 0u, 0u);
    }
#endif
}

void ClearBattlerAbilityHistory(enum BattlerId battlerId)
{
    gBattleHistory->abilities[battlerId] = ABILITY_NONE;
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
    CustomBattleHud_ClearActiveAbility(battlerId);
#endif
#if CUSTOM_PASSIVE_ABILITY
    if (CUSTOM_PASSIVE_IS_MAYBE_ON())
        CustomPassive_ClearBattler(battlerId);
#endif
}

void ClearBattlerMoveHistory(enum BattlerId battlerId)
{
    memset(gBattleHistory->usedMoves[battlerId], 0, sizeof(gBattleHistory->usedMoves[battlerId]));
    memset(gBattleHistory->moveHistory[battlerId], 0, sizeof(gBattleHistory->moveHistory[battlerId]));
    gBattleHistory->moveHistoryIndex[battlerId] = 0;
}

void ClearBattlerItemEffectHistory(enum BattlerId battlerId)
{
    gBattleHistory->itemEffects[battlerId] = HOLD_EFFECT_NONE;
}

struct AiPartyMon *GetRecordedPartyMonData(enum BattlerId battler)
{
    return &gAiPartyData->mons[GetBattlerSide(battler)][gBattlerPartyIndexes[battler]];
}
