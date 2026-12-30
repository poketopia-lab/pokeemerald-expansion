#include "global.h"
#include "custom/battle_teams.h"
#include "custom/owned_items.h"
#include "item.h"
#include "mail.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"

static struct CustomBattleTeamRegistry *GetRegistry(void)
{
    return &gSaveBlock3Ptr->custom.battleTeams;
}

static bool32 IsTeamAndPositionValid(u8 teamId, u8 teamPosition)
{
    return teamId < CUSTOM_BATTLE_TEAM_COUNT && teamPosition < CUSTOM_BATTLE_TEAM_MEMBER_COUNT;
}

static void ClearSlotRaw(struct CustomBattleTeamSlot *slot)
{
    slot->boxId = CUSTOM_BATTLE_TEAM_SLOT_NONE;
    slot->boxPosition = CUSTOM_BATTLE_TEAM_SLOT_NONE;
    slot->heldItemOverride = ITEM_NONE;
}

void CustomBattleTeams_Reset(void)
{
    struct CustomBattleTeamRegistry *registry = GetRegistry();
    u32 teamId;
    u32 pos;

    // Clear header and stamp every team slot with 0xFF empty markers.
    memset(registry, 0, sizeof(*registry));
    for (teamId = 0; teamId < CUSTOM_BATTLE_TEAM_COUNT; teamId++)
    {
        for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
            ClearSlotRaw(&registry->teams[teamId][pos]);
    }
}

bool32 CustomBattleTeams_CanRegisterBoxSlot(u8 boxId, u8 boxPosition)
{
    // Only valid non-egg Pokemon residing in initialized PC Box storage can be registered.
    return gPokemonStoragePtr != NULL
        && boxId < TOTAL_BOXES_COUNT
        && boxPosition < IN_BOX_COUNT
        && CheckBoxMonSanityAt(boxId, boxPosition);
}

bool32 CustomBattleTeams_TryGetMember(u8 teamId, u8 teamPosition, struct CustomBattleTeamSlot *outSlot)
{
    struct CustomBattleTeamSlot *savedSlot;

    // Reject out-of-range team or member indices.
    if (!IsTeamAndPositionValid(teamId, teamPosition))
        return FALSE;

    savedSlot = &GetRegistry()->teams[teamId][teamPosition];
    // Auto-prune stale references when the underlying Box Pokemon was moved or released.
    if (!CustomBattleTeams_CanRegisterBoxSlot(savedSlot->boxId, savedSlot->boxPosition))
    {
        ClearSlotRaw(savedSlot);
        return FALSE;
    }

    if (outSlot != NULL)
        *outSlot = *savedSlot;

    // Valid registered slot returned.
    return TRUE;
}

u8 CustomBattleTeams_FindSourcePosition(u8 teamId, u8 boxId, u8 boxPosition)
{
    struct CustomBattleTeamSlot slot;
    u32 pos;

    // Guard out-of-range teamId.
    if (teamId >= CUSTOM_BATTLE_TEAM_COUNT)
        return CUSTOM_BATTLE_TEAM_SLOT_NONE;

    for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
    {
        if (CustomBattleTeams_TryGetMember(teamId, pos, &slot)
         && slot.boxId == boxId
         && slot.boxPosition == boxPosition)
            return pos;
    }

    // Source Box slot is not registered in teamId.
    return CUSTOM_BATTLE_TEAM_SLOT_NONE;
}

bool32 CustomBattleTeams_TryRegister(u8 teamId, u8 teamPosition, u8 boxId, u8 boxPosition)
{
    struct CustomBattleTeamRegistry *registry;
    u8 existingPos;

    // Guard invalid team/member indices or empty/egg PC Box slot.
    if (!IsTeamAndPositionValid(teamId, teamPosition)
     || !CustomBattleTeams_CanRegisterBoxSlot(boxId, boxPosition))
        return FALSE;

    // Reject registering the same physical Box slot twice inside the same team.
    existingPos = CustomBattleTeams_FindSourcePosition(teamId, boxId, boxPosition);
    if (existingPos != CUSTOM_BATTLE_TEAM_SLOT_NONE && existingPos != teamPosition)
        return FALSE;

    // Store Box reference with default ITEM_NONE override (uses Box mon's held item).
    registry = GetRegistry();
    registry->teams[teamId][teamPosition].boxId = boxId;
    registry->teams[teamId][teamPosition].boxPosition = boxPosition;
    registry->teams[teamId][teamPosition].heldItemOverride = ITEM_NONE;
    registry->lastViewedTeam = teamId;
    CustomSave_MarkAutosaveDirty();
    return TRUE;
}

bool32 CustomBattleTeams_TrySetHeldItemOverride(u8 teamId, u8 teamPosition, enum Item item)
{
    struct CustomBattleTeamSlot *savedSlot;

    // Require an occupied valid team slot before modifying its override.
    if (!CustomBattleTeams_TryGetMember(teamId, teamPosition, NULL))
        return FALSE;

    savedSlot = &GetRegistry()->teams[teamId][teamPosition];

    // ITEM_NONE clears the per-team override and reverts to the Box Pokemon's item.
    if (item == ITEM_NONE)
    {
        if (savedSlot->heldItemOverride != ITEM_NONE)
            CustomSave_MarkAutosaveDirty();
        savedSlot->heldItemOverride = ITEM_NONE;
        return TRUE;
    }

    // Reject out-of-range, unholdable important/Key items, and Mail.
    if (item >= ITEMS_COUNT || GetItemImportance(item) != 0 || ItemIsMail(item))
        return FALSE;

    // Verify ownership without decrementing SaveBlock1.bag; Item Clause is checked only at battle entry.
    if (CustomOwnedItems_IsManagedItem(item))
    {
        if (!CustomOwnedItems_HasItem(item))
            return FALSE;
    }
    else if (!CheckBagHasItem(item, 1))
    {
        return FALSE;
    }

    savedSlot->heldItemOverride = (u16)item;
    GetRegistry()->lastViewedTeam = teamId;
    CustomSave_MarkAutosaveDirty();
    return TRUE;
}

void CustomBattleTeams_ClearSlot(u8 teamId, u8 teamPosition)
{
    // Ignore out-of-range indices safely.
    if (!IsTeamAndPositionValid(teamId, teamPosition))
        return;

    ClearSlotRaw(&GetRegistry()->teams[teamId][teamPosition]);
    CustomSave_MarkAutosaveDirty();
}

void CustomBattleTeams_ClearTeam(u8 teamId)
{
    u32 pos;

    // Ignore out-of-range teamId safely.
    if (teamId >= CUSTOM_BATTLE_TEAM_COUNT)
        return;

    for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
        ClearSlotRaw(&GetRegistry()->teams[teamId][pos]);
    CustomSave_MarkAutosaveDirty();
}

void CustomBattleTeams_SwapSlots(u8 teamId, u8 firstPosition, u8 secondPosition)
{
    struct CustomBattleTeamSlot temp;
    struct CustomBattleTeamRegistry *registry;

    // Guard invalid indices or no-op self-swap.
    if (!IsTeamAndPositionValid(teamId, firstPosition)
     || !IsTeamAndPositionValid(teamId, secondPosition)
     || firstPosition == secondPosition)
        return;

    // Swap both Box references and heldItemOverride together.
    registry = GetRegistry();
    temp = registry->teams[teamId][firstPosition];
    registry->teams[teamId][firstPosition] = registry->teams[teamId][secondPosition];
    registry->teams[teamId][secondPosition] = temp;
    registry->lastViewedTeam = teamId;
    CustomSave_MarkAutosaveDirty();
}

u8 CustomBattleTeams_GetFirstInvalidPosition(u8 teamId)
{
    u32 pos;

    // Out-of-range teamId has no valid insertion position.
    if (teamId >= CUSTOM_BATTLE_TEAM_COUNT)
        return CUSTOM_BATTLE_TEAM_SLOT_NONE;

    for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
    {
        if (!CustomBattleTeams_TryGetMember(teamId, pos, NULL))
            return pos;
    }

    // All 6 slots are currently occupied and valid.
    return CUSTOM_BATTLE_TEAM_SLOT_NONE;
}

u8 CustomBattleTeams_GetRegisteredCount(u8 teamId)
{
    u32 pos;
    u8 count = 0;

    if (teamId >= CUSTOM_BATTLE_TEAM_COUNT)
        return 0;

    for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
    {
        if (CustomBattleTeams_TryGetMember(teamId, pos, NULL))
            count++;
    }

    // Number of valid non-stale registered members in [0, 6].
    return count;
}

bool32 CustomBattleTeams_IsBoxSlotRegistered(u8 boxId, u8 boxPosition)
{
    return CustomBattleTeams_GetBoxSlotTeamMask(boxId, boxPosition) != 0;
}

u8 CustomBattleTeams_GetBoxSlotTeamMask(u8 boxId, u8 boxPosition)
{
    struct CustomBattleTeamSlot slot;
    u32 teamId;
    u32 pos;
    u8 teamMask = 0;

    for (teamId = 0; teamId < CUSTOM_BATTLE_TEAM_COUNT; teamId++)
    {
        for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
        {
            if (CustomBattleTeams_TryGetMember(teamId, pos, &slot)
             && slot.boxId == boxId
             && slot.boxPosition == boxPosition)
            {
                teamMask |= (u8)(1u << teamId);
                break;
            }
        }
    }

    // Bitmask with bit teamId set for each team referencing (boxId, boxPosition).
    return teamMask;
}

void CustomBattleTeams_BuildBoxSlotTeamMasks(u8 boxId, u8 *teamMasks)
{
    struct CustomBattleTeamRegistry *registry;
    u32 teamId;
    u32 pos;

    // Guard NULL output buffer.
    if (teamMasks == NULL)
        return;

    memset(teamMasks, 0, IN_BOX_COUNT);
    if (boxId >= TOTAL_BOXES_COUNT)
        return;

    registry = GetRegistry();
    for (teamId = 0; teamId < CUSTOM_BATTLE_TEAM_COUNT; teamId++)
    {
        for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
        {
            struct CustomBattleTeamSlot *slot = &registry->teams[teamId][pos];

            if (!CustomBattleTeams_CanRegisterBoxSlot(slot->boxId, slot->boxPosition))
                ClearSlotRaw(slot);
            else if (slot->boxId == boxId)
                teamMasks[slot->boxPosition] |= (u8)(1u << teamId);
        }
    }
}

u8 CustomBattleTeams_GetLastViewedTeam(void)
{
    u8 teamId = GetRegistry()->lastViewedTeam;

    // Clamp defensively in case RAM was partially modified.
    if (teamId >= CUSTOM_BATTLE_TEAM_COUNT)
        return 0;

    return teamId;
}

void CustomBattleTeams_SetLastViewedTeam(u8 teamId)
{
    if (teamId < CUSTOM_BATTLE_TEAM_COUNT)
        GetRegistry()->lastViewedTeam = teamId;
}

u8 CustomBattleTeams_BuildParty(u8 teamId, struct Pokemon *outParty, u8 maxOutCount, const struct CustomBattleRules *rules)
{
    u32 pos;
    u8 built = 0;

    // Guard invalid teamId, NULL output buffer, or zero capacity.
    if (teamId >= CUSTOM_BATTLE_TEAM_COUNT || outParty == NULL || maxOutCount == 0)
        return 0;

    for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT && built < maxOutCount; pos++)
    {
        struct CustomBattleTeamSlot slot;
        struct BoxPokemon *boxMon;

        if (!CustomBattleTeams_TryGetMember(teamId, pos, &slot))
            continue;

        // Materialize battle copy from PC storage without mutating the stored BoxPokemon.
        boxMon = GetBoxedMonPtr(slot.boxId, slot.boxPosition);
        BoxMonToMon(boxMon, &outParty[built]);

        // Apply per-team held-item override when configured (dropping revoked managed items safely).
        if (slot.heldItemOverride != ITEM_NONE && slot.heldItemOverride < ITEMS_COUNT)
        {
            enum Item overrideItem = (enum Item)slot.heldItemOverride;

            if (CustomOwnedItems_IsManagedItem(overrideItem) && !CustomOwnedItems_HasItem(overrideItem))
                overrideItem = ITEM_NONE;

            SetMonData(&outParty[built], MON_DATA_HELD_ITEM, &overrideItem);
        }

        // Apply optional fixed-level normalization (for example Lv50) to the copy only.
        if (rules != NULL && rules->normalizeLevel != 0)
            CustomBattleRules_NormalizeMonLevel(&outParty[built], rules->normalizeLevel);

        built++;
    }

    // Total materialized battle-ready Pokemon written to outParty[0..built-1].
    return built;
}

bool32 CustomBattleTeams_ValidateAndBuildEntryParty(u8 teamId, const struct CustomBattleRules *rules, struct Pokemon *outParty, u8 maxOutCount, u8 *outCount, struct CustomBattleRuleResult *outResult)
{
    u8 built = CustomBattleTeams_BuildParty(teamId, outParty, maxOutCount, rules);

    if (outCount != NULL)
        *outCount = built;

    // Validate materialized party against entry rules (size, eggs, Species Clause, Item Clause).
    return CustomBattleRules_ValidateParty(outParty, built, rules, outResult);
}

void CustomBattleTeams_OnBoxSlotsSwapped(u8 boxA, u8 posA, u8 boxB, u8 posB)
{
    struct CustomBattleTeamRegistry *registry;
    u32 teamId;
    u32 pos;

    if (boxA >= TOTAL_BOXES_COUNT || posA >= IN_BOX_COUNT
     || boxB >= TOTAL_BOXES_COUNT || posB >= IN_BOX_COUNT)
        return;
    if (boxA == boxB && posA == posB)
        return;

    registry = GetRegistry();
    for (teamId = 0; teamId < CUSTOM_BATTLE_TEAM_COUNT; teamId++)
    {
        for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
        {
            struct CustomBattleTeamSlot *slot = &registry->teams[teamId][pos];
            if (slot->boxId == boxA && slot->boxPosition == posA)
            {
                slot->boxId = boxB;
                slot->boxPosition = posB;
            }
            else if (slot->boxId == boxB && slot->boxPosition == posB)
            {
                slot->boxId = boxA;
                slot->boxPosition = posA;
            }
        }
    }
}

void CustomBattleTeams_OnBoxPermuted(u8 boxId, const u8 *oldPosToNewPos)
{
    struct CustomBattleTeamRegistry *registry;
    u32 teamId;
    u32 pos;

    if (boxId >= TOTAL_BOXES_COUNT || oldPosToNewPos == NULL)
        return;

    registry = GetRegistry();
    for (teamId = 0; teamId < CUSTOM_BATTLE_TEAM_COUNT; teamId++)
    {
        for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
        {
            struct CustomBattleTeamSlot *slot = &registry->teams[teamId][pos];
            if (slot->boxId == boxId && slot->boxPosition < IN_BOX_COUNT)
            {
                u8 mapped = oldPosToNewPos[slot->boxPosition];
                if (mapped < IN_BOX_COUNT)
                    slot->boxPosition = mapped;
                else
                    ClearSlotRaw(slot);
            }
        }
    }
}

bool32 CustomBattleTeams_ClearBoxSlotReferences(u8 boxId, u8 boxPosition)
{
    struct CustomBattleTeamRegistry *registry;
    u32 teamId;
    u32 pos;
    bool32 cleared = FALSE;

    if (boxId >= TOTAL_BOXES_COUNT || boxPosition >= IN_BOX_COUNT)
        return FALSE;

    registry = GetRegistry();
    for (teamId = 0; teamId < CUSTOM_BATTLE_TEAM_COUNT; teamId++)
    {
        for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
        {
            struct CustomBattleTeamSlot *slot = &registry->teams[teamId][pos];
            if (slot->boxId == boxId && slot->boxPosition == boxPosition)
            {
                ClearSlotRaw(slot);
                cleared = TRUE;
            }
        }
    }

    return cleared;
}

void CustomBattleTeams_ClearAllHeldItemOverrides(void)
{
    struct CustomBattleTeamRegistry *registry;
    u32 teamId;
    u32 pos;

    registry = GetRegistry();
    // Preserve Box registrations (boxId/boxPosition) and strip only per-team held items.
    for (teamId = 0; teamId < CUSTOM_BATTLE_TEAM_COUNT; teamId++)
    {
        for (pos = 0; pos < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; pos++)
            registry->teams[teamId][pos].heldItemOverride = ITEM_NONE;
    }
}
