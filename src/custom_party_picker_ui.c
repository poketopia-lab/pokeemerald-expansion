#include "global.h"
#include "item.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "sound.h"
#include "constants/battle.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/colosseum.h"
#include "custom/mgba_ext.h"
#include "custom/party_picker_ui.h"
#include "custom/save_data.h"
#if CUSTOM_POKETOPIA_HOME
#include "custom/poketopia_home.h"
#endif
#if CUSTOM_SPECIES_RANK
#include "custom/species_rank.h"
#endif

#if CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

static EWRAM_DATA struct CustomPartyPickerState sPickerState = {0};

static void CopyUtf8(u8 *dst, const char *src, u32 maxBytes)
{
    u32 i;

    // Guard against NULL or zero-length destinations.
    if (dst == NULL || maxBytes == 0)
        return;

    // Treat NULL source as an empty NUL-terminated string.
    if (src == NULL)
    {
        dst[0] = 0;
        return;
    }

    // Copy bounded UTF-8 bytes preserving final NUL terminator.
    for (i = 0; i + 1u < maxBytes && src[i] != '\0'; i++)
        dst[i] = (u8)src[i];
    dst[i] = 0;
}

static u32 AppendUtf8(u8 *dst, u32 pos, u32 maxBytes, const char *src)
{
    u32 i;

    // Guard against invalid buffers or exhausted capacity.
    if (dst == NULL || src == NULL || maxBytes == 0 || pos + 1u >= maxBytes)
        return pos;

    // Append source bytes up to maxBytes - 1 and re-terminate.
    for (i = 0; src[i] != '\0' && pos + 1u < maxBytes; i++)
        dst[pos++] = (u8)src[i];
    dst[pos] = 0;
    // Returns updated cursor index right at the NUL terminator.
    return pos;
}

static u32 AppendUint(u8 *dst, u32 pos, u32 maxBytes, u32 value)
{
    char digits[12];
    u32 len = 0;

    // Guard against invalid or full destination buffers.
    if (dst == NULL || maxBytes == 0 || pos + 1u >= maxBytes)
        return pos;

    // Format base-10 digits in reverse order.
    if (value == 0)
    {
        digits[len++] = '0';
    }
    else
    {
        while (value > 0 && len < sizeof(digits))
        {
            digits[len++] = (char)('0' + (value % 10u));
            value /= 10u;
        }
    }

    // Emit digits most-significant first within remaining space.
    while (len > 0 && pos + 1u < maxBytes)
        dst[pos++] = (u8)digits[--len];
    dst[pos] = 0;
    // Returns updated cursor index right at the NUL terminator.
    return pos;
}

static void SetPickerStatus(const char *utf8)
{
    CopyUtf8(sPickerState.statusUtf8, utf8, sizeof(sPickerState.statusUtf8));
}

static void FormatBattleTeamTitle(u8 teamId, u8 *dst, u32 maxBytes)
{
    static const char *const sTeamLabels[CUSTOM_BATTLE_TEAM_COUNT] =
    {
        "バトルチーム 1",
        "バトルチーム 2",
        "バトルチーム 3",
        "バトルチーム 4",
        "バトルチーム 5",
        "バトルチーム 6",
    };

    // Clamp out-of-range team IDs to slot 0 safely.
    if (teamId >= CUSTOM_BATTLE_TEAM_COUNT)
        teamId = 0;

    CopyUtf8(dst, sTeamLabels[teamId], maxBytes);
}

static bool32 AreBattleTeamsUnlocked(void)
{
#if CUSTOM_POKETOPIA_HOME
    u16 unlockedMask = 0;
    CustomHome_ComputeProgression(&unlockedMask, NULL, NULL, NULL, NULL);
    // Returns TRUE once Stage 3, HOME_ALL_UNLOCKED, or SANDBOX_UNLOCK unlocks Battle Teams.
    return (unlockedMask & (1u << CUSTOM_HOME_ITEM_TEAMS)) != 0;
#else
    return TRUE;
#endif
}

static u8 FindShopCursorForRental(u8 rentalId, u8 *outCostBp)
{
    u8 s;

    if (outCostBp != NULL)
        *outCostBp = 0;

    // Scan BP Exchange catalog so unlock costs and shop indices stay single-source.
    for (s = 0; s < CUSTOM_COLOSSEUM_SHOP_COUNT; s++)
    {
        const struct CustomColosseumShopDef *shop = CustomColosseum_GetShopDef(s);
        if (shop != NULL
         && shop->kind == CUSTOM_COLOSSEUM_SHOP_RENTAL
         && shop->targetId == rentalId)
        {
            if (outCostBp != NULL)
            {
                u16 eff = CustomColosseum_GetShopEffectiveCostBp(s);
                *outCostBp = (eff > 0xFFu) ? 0xFFu : (u8)eff;
            }
            // Returns exact BP Shop row index matching this rental team.
            return s;
        }
    }

    // Returns sentinel when rental is unlocked by default (not sold in BP Shop).
    return CUSTOM_PARTY_PICKER_SHOP_NONE;
}

static u8 ComputeMonGimmickFlags(const struct Pokemon *mon, u8 allowedGimmickMask)
{
    struct Pokemon copy;
    enum Species species;
    enum Item heldItem;
    enum HoldEffect holdEffect;
    u8 flags = 0;
    u32 m;

    // Guard against NULL pointers or empty/egg entries.
    if (mon == NULL)
        return 0;

    copy = *mon;
    species = (enum Species)GetMonData(&copy, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData(&copy, MON_DATA_IS_EGG))
        return 0;

    heldItem = (enum Item)GetMonData(&copy, MON_DATA_HELD_ITEM);
    holdEffect = (heldItem != ITEM_NONE) ? GetItemHoldEffect(heldItem) : HOLD_EFFECT_NONE;

    // Flag Mega Evolution when holding a Mega Stone or Rayquaza knows Dragon Ascent.
    if ((allowedGimmickMask & (1u << GIMMICK_MEGA)) != 0)
    {
        if (holdEffect == HOLD_EFFECT_MEGA_STONE)
        {
            flags |= CUSTOM_MGBA_PICKER_GIMMICK_MEGA;
        }
        else if (species == SPECIES_RAYQUAZA)
        {
            for (m = 0; m < MAX_MON_MOVES; m++)
            {
                if (GetMonData(&copy, MON_DATA_MOVE1 + m) == MOVE_DRAGON_ASCENT)
                {
                    flags |= CUSTOM_MGBA_PICKER_GIMMICK_MEGA;
                    break;
                }
            }
        }
    }

    // Flag Z-Move / Ultra Burst when holding a Z-Crystal.
    if ((allowedGimmickMask & ((1u << GIMMICK_Z_MOVE) | (1u << GIMMICK_ULTRA_BURST))) != 0
     && holdEffect == HOLD_EFFECT_Z_CRYSTAL)
    {
        flags |= CUSTOM_MGBA_PICKER_GIMMICK_Z_MOVE;
    }

    // Flag Dynamax / Gigantamax when allowed and configured on the mon.
    if ((allowedGimmickMask & (1u << GIMMICK_DYNAMAX)) != 0
     && (GetMonData(&copy, MON_DATA_DYNAMAX_LEVEL) > 0 || GetMonData(&copy, MON_DATA_GIGANTAMAX_FACTOR)))
    {
        flags |= CUSTOM_MGBA_PICKER_GIMMICK_DYNAMAX;
    }

    // Flag Terastallization when allowed and a valid Tera Type is assigned.
    if ((allowedGimmickMask & (1u << GIMMICK_TERA)) != 0
     && GetMonData(&copy, MON_DATA_TERA_TYPE) != TYPE_NONE)
    {
        flags |= CUSTOM_MGBA_PICKER_GIMMICK_TERA;
    }

    // Returns bitmask of CUSTOM_MGBA_PICKER_GIMMICK_* usable in this cup.
    return flags;
}

static u8 EvaluateEntryCandidateAudit(
    enum CustomColosseumId cupId,
    enum CustomColosseumFormat format,
    enum CustomColosseumEntrySource source,
    u8 index,
    struct Pokemon *outParty,
    u8 maxCount,
    bool32 *outValid,
    u8 *outViolation,
    u8 *outItemCount,
    struct CustomBattleRuleAudit *outAudit)
{
    const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef(cupId);
    struct CustomBattleRules rules;
    struct CustomBattleRuleAudit audit;
    struct Pokemon tempParty[PARTY_SIZE];
    u8 count = 0;
    u8 itemCount = 0;
    bool32 valid = FALSE;
    u32 i;

    // Initialize outputs conservatively so callers always see deterministic values.
    memset(&audit, 0, sizeof(audit));
    audit.firstOffendingSlot = CUSTOM_RULE_SLOT_NONE;
    audit.restrictedCap = 0xFFu;
    if (outValid != NULL)
        *outValid = FALSE;
    if (outViolation != NULL)
        *outViolation = CUSTOM_RULE_ERR_INVALID_PARTY;
    if (outItemCount != NULL)
        *outItemCount = 0;
    if (outAudit != NULL)
        *outAudit = audit;

    // Reject unknown cup definitions before building rule sets.
    if (cup == NULL)
        return 0;

    CustomColosseum_BuildBattleRules(cupId, format, &rules);
    memset(tempParty, 0, sizeof(tempParty));

    // Materialize non-mutating Lv50 copies according to entry source.
    if (source == CUSTOM_COLOSSEUM_ENTRY_PARTY)
    {
        for (i = 0; i < PARTY_SIZE; i++)
        {
            struct Pokemon copy = gParties[B_TRAINER_PLAYER][i];
            if (!GetMonData(&copy, MON_DATA_SANITY_HAS_SPECIES)
             || GetMonData(&copy, MON_DATA_SPECIES) == SPECIES_NONE)
                continue;
            if (!GetMonData(&copy, MON_DATA_IS_EGG))
                CustomBattleRules_NormalizeMonLevel(&copy, rules.normalizeLevel);
            tempParty[count++] = copy;
        }
        valid = CustomBattleRules_AuditParty(tempParty, count, &rules, &audit);
        if (cup->rentalOnly)
        {
            valid = FALSE;
            audit.partyNgMask |= CUSTOM_PARTY_NG_SOURCE_LOCKED;
            if (audit.issueCount == 0)
                audit.issueCount = 1u;
        }
    }
    else if (source == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
    {
        if (index < CUSTOM_BATTLE_TEAM_COUNT)
        {
            count = CustomBattleTeams_BuildParty(index, tempParty, PARTY_SIZE, &rules);
            valid = CustomBattleRules_AuditParty(tempParty, count, &rules, &audit);
            if (cup->rentalOnly)
            {
                valid = FALSE;
                audit.partyNgMask |= CUSTOM_PARTY_NG_SOURCE_LOCKED;
                if (audit.issueCount == 0)
                    audit.issueCount = 1u;
            }
        }
        else
        {
            audit.firstResult.violation = CUSTOM_RULE_ERR_INVALID_PARTY;
            audit.issueCount = 1u;
        }
    }
    else if (source == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
    {
        if (index < CUSTOM_COLOSSEUM_RENTAL_COUNT)
        {
            const struct CustomColosseumRentalDef *rental = CustomColosseum_GetRentalDef(index);
            u8 rentalGimmickMask = CustomColosseum_GetRentalEffectiveGimmickMask(index);

            count = CustomColosseum_BuildRentalTeam(index, rentalGimmickMask, tempParty);
            if (!CustomColosseum_IsRentalUnlocked(index))
            {
                valid = FALSE;
                audit.firstResult.violation = (enum CustomBattleRuleViolation)CUSTOM_PARTY_PICKER_VIOLATION_LOCKED_RENTAL;
                audit.partyNgMask |= CUSTOM_PARTY_NG_LOCKED_RENTAL;
                audit.issueCount = 1u;
            }
            else if (!CustomColosseum_IsRentalEligibleForCup(index, cupId))
            {
                valid = FALSE;
                audit.firstResult.violation = (enum CustomBattleRuleViolation)CUSTOM_PARTY_PICKER_VIOLATION_INELIGIBLE_RENTAL;
                audit.partyNgMask |= CUSTOM_PARTY_NG_LOCKED_RENTAL;
                audit.issueCount = 1u;
            }
            else
            {
                if (cup->rentalOnly && rental != NULL)
                {
                    rules.restrictedPolicy = rental->restrictedPolicy;
                    if (rules.restrictedPolicy != CUSTOM_RESTRICTED_NONE)
                        rules.maxSpeciesCostQuarter = 0u;
                }
                valid = CustomBattleRules_AuditParty(tempParty, count, &rules, &audit);
            }
        }
        else
        {
            audit.firstResult.violation = CUSTOM_RULE_ERR_INVALID_PARTY;
            audit.issueCount = 1u;
        }
    }

    // Count equipped held items and optionally copy materialized mons out.
    for (i = 0; i < count; i++)
    {
        if (GetMonData(&tempParty[i], MON_DATA_HELD_ITEM) != ITEM_NONE)
            itemCount++;
        if (outParty != NULL && i < maxCount)
            outParty[i] = tempParty[i];
    }

    if (outValid != NULL)
        *outValid = valid;
    if (outViolation != NULL)
        *outViolation = (u8)audit.firstResult.violation;
    if (outItemCount != NULL)
        *outItemCount = itemCount;
    if (outAudit != NULL)
        *outAudit = audit;

    // Returns total valid Pokemon materialized into tempParty (0..PARTY_SIZE).
    return count;
}

static u8 EvaluateEntryCandidate(
    enum CustomColosseumId cupId,
    enum CustomColosseumFormat format,
    enum CustomColosseumEntrySource source,
    u8 index,
    struct Pokemon *outParty,
    u8 maxCount,
    bool32 *outValid,
    u8 *outViolation,
    u8 *outItemCount)
{
    return EvaluateEntryCandidateAudit(
        cupId, format, source, index, outParty, maxCount, outValid, outViolation, outItemCount, NULL);
}

static u8 GetRowCountForCategory(u8 category)
{
    if (category == CUSTOM_COLOSSEUM_ENTRY_PARTY)
        return 1u;
    if (category == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
        return CUSTOM_BATTLE_TEAM_COUNT;
    return CUSTOM_COLOSSEUM_RENTAL_COUNT;
}

static void RefreshFocusedSummary(void)
{
    bool32 valid = FALSE;
    u8 violation = CUSTOM_RULE_OK;
    u8 itemCount = 0;
    u8 count;

    // Re-evaluate focused candidate validity and held-item counts cleanly.
    count = EvaluateEntryCandidate(
        (enum CustomColosseumId)sPickerState.cupId,
        (enum CustomColosseumFormat)sPickerState.format,
        (enum CustomColosseumEntrySource)sPickerState.category,
        sPickerState.listCursor,
        NULL,
        0,
        &valid,
        &violation,
        &itemCount);

    sPickerState.focusedValid = valid ? 1u : 0u;
    sPickerState.focusedViolation = violation;
    sPickerState.focusedMonCount = count;
    sPickerState.focusedItemCount = itemCount;
    sPickerState.shopJumpCursor = CUSTOM_PARTY_PICKER_SHOP_NONE;

    // Cache matching BP Shop cursor whenever focusing a locked rental.
    if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_RENTAL
     && !CustomColosseum_IsRentalUnlocked(sPickerState.listCursor))
    {
        sPickerState.shopJumpCursor = FindShopCursorForRental(sPickerState.listCursor, NULL);
    }
}

static const char *DescribePickerRejection(u8 category, u8 violation)
{
    if (violation == CUSTOM_PARTY_PICKER_VIOLATION_LOCKED_RENTAL)
        return "未解放です（[Y]でBP交換を開く）";
    if (violation == CUSTOM_PARTY_PICKER_VIOLATION_INELIGIBLE_RENTAL)
        return "このカップでは使用不可（上位カップ対応）";
    if (category == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM && sPickerState.focusedMonCount == 0)
        return "未登録です（[Y]でチーム編成を開く）";

    switch ((enum CustomBattleRuleViolation)violation)
    {
    case CUSTOM_RULE_ERR_TOO_FEW_MONS:
        return "参加に必要なポケモン数が不足しています";
    case CUSTOM_RULE_ERR_DUPLICATE_ITEM:
        return "持ち物が重複しているため参加できません";
    case CUSTOM_RULE_ERR_DUPLICATE_SPECIES:
        return "同じポケモンが重複しているため参加できません";
    case CUSTOM_RULE_ERR_RESTRICTED_LIMIT:
        return "禁止伝説ポケモンの参加上限を超えています";
    case CUSTOM_RULE_ERR_MYTHICAL_DISALLOWED:
        return "幻のポケモンはこのカップに参加できません";
    case CUSTOM_RULE_ERR_EMPTY_OR_EGG_SLOT:
        return "タマゴまたは空き枠が含まれています";
    case CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED:
        return "単体コスト上限を超えるポケモンが含まれています";
    case CUSTOM_RULE_ERR_COST_LIMIT_EXCEEDED:
        return "合計コスト上限を超えています";
    case CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE:
        return "無効な追加タマゴ技を覚えたポケモンが含まれます";
    default:
        return "このカップの参加条件を満たしていません";
    }
}

/* =========================================================================
 * Public API
 * ========================================================================= */

void CustomPartyPickerUi_Init(
    enum CustomColosseumId cupId,
    enum CustomColosseumFormat format,
    enum CustomColosseumEntrySource activeSource,
    u8 activeIndex,
    bool32 fromHomeHub)
{
    const struct CustomColosseumCupDef *cup;

    // Clamp out-of-range inputs cleanly before initializing state.
    if (cupId >= CUSTOM_COLOSSEUM_COUNT)
        cupId = CUSTOM_COLOSSEUM_GATE;
    if (format >= CUSTOM_COLOSSEUM_FORMAT_COUNT)
        format = CUSTOM_COLOSSEUM_FORMAT_DOUBLES;
    if (activeSource >= CUSTOM_COLOSSEUM_ENTRY_COUNT)
        activeSource = CUSTOM_COLOSSEUM_ENTRY_RENTAL;

    cup = CustomColosseum_GetCupDef(cupId);

    memset(&sPickerState, 0, sizeof(sPickerState));
    sPickerState.active = TRUE;
    sPickerState.fromHomeHub = fromHomeHub ? TRUE : FALSE;
    sPickerState.dirty = TRUE;
    sPickerState.cupId = (u8)cupId;
    sPickerState.format = (u8)format;
    sPickerState.activeSource = (u8)activeSource;
    sPickerState.activeIndex = activeIndex;
    sPickerState.shopJumpCursor = CUSTOM_PARTY_PICKER_SHOP_NONE;

    // Seed per-category cursors from current HPT7 selection and Battle Team memory.
    sPickerState.lastTeamCursor = (activeSource == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM && activeIndex < CUSTOM_BATTLE_TEAM_COUNT)
        ? activeIndex
        : CustomBattleTeams_GetLastViewedTeam();
    if (sPickerState.lastTeamCursor >= CUSTOM_BATTLE_TEAM_COUNT)
        sPickerState.lastTeamCursor = 0;

    sPickerState.lastRentalCursor = (activeSource == CUSTOM_COLOSSEUM_ENTRY_RENTAL && activeIndex < CUSTOM_COLOSSEUM_RENTAL_COUNT)
        ? activeIndex
        : 0u;

    // Force Rental tab on Factory; allow all 3 tabs (Party / Battle Team / Rental) on all other 7 cups.
    if (cup != NULL && cup->rentalOnly)
    {
        sPickerState.category = CUSTOM_COLOSSEUM_ENTRY_RENTAL;
        sPickerState.listCursor = sPickerState.lastRentalCursor;
    }
    else if (activeSource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
    {
        sPickerState.category = CUSTOM_COLOSSEUM_ENTRY_RENTAL;
        sPickerState.listCursor = sPickerState.lastRentalCursor;
    }
    else if (activeSource == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
    {
        sPickerState.category = CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM;
        sPickerState.listCursor = sPickerState.lastTeamCursor;
    }
    else
    {
        sPickerState.category = CUSTOM_COLOSSEUM_ENTRY_PARTY;
        sPickerState.listCursor = 0;
    }

    // Auto-open the mandatory one-time FAQ guide on first visit for this save.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();
    if (!CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN))
    {
        sPickerState.faqOpen = TRUE;
        sPickerState.faqFirstTime = TRUE;
    }

    RefreshFocusedSummary();
    /* Pre-evaluate Battle Team validity once at Init so [UP/DOWN] stays zero-lag (<1 frame). */
    sPickerState.cachedTeamValidMask = 0;
    {
        u32 t;
        for (t = 0; t < CUSTOM_BATTLE_TEAM_COUNT; t++)
        {
            bool32 tValid = FALSE;
            u8 tViol = CUSTOM_RULE_ERR_TOO_FEW_MONS;
            if (CustomBattleTeams_GetRegisteredCount((u8)t) > 0)
            {
                EvaluateEntryCandidate(cupId, format, CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM,
                    (u8)t, NULL, 0, &tValid, &tViol, NULL);
            }
            if (tValid)
                sPickerState.cachedTeamValidMask |= (u8)(1u << t);
            sPickerState.cachedTeamViol[t] = tViol;
        }
    }
    SetPickerStatus("");
}

void CustomPartyPickerUi_ResumeFromShop(void)
{
    bool32 wasLockedRental = (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_RENTAL
                           && sPickerState.shopJumpCursor != CUSTOM_PARTY_PICKER_SHOP_NONE);

    // Re-activate preserved picker cursor and recompute unlock/rule status after BP Shop.
    sPickerState.active = TRUE;
    sPickerState.faqOpen = FALSE;
    sPickerState.faqFirstTime = FALSE;
    RefreshFocusedSummary();
    if (wasLockedRental && sPickerState.focusedValid)
        SetPickerStatus("レンタル構築を解放しました！ [A]で選択できます");
    else
        SetPickerStatus("");
    sPickerState.dirty = TRUE;
}

enum CustomPartyPickerAction CustomPartyPickerUi_StepInput(u16 gbaNewKeys, u16 newVkeys)
{
    const struct CustomColosseumCupDef *cup;
    u8 rowCount;

    // Ignore inputs while picker is inactive.
    if (!sPickerState.active)
        return CUSTOM_PARTY_PICKER_ACTION_CANCEL;

    cup = CustomColosseum_GetCupDef((enum CustomColosseumId)sPickerState.cupId);
    rowCount = GetRowCountForCategory(sPickerState.category);

    // Handle active FAQ popup modal exclusively so background cursors stay frozen.
    if (sPickerState.faqOpen)
    {
        if (gbaNewKeys & (A_BUTTON | B_BUTTON | SELECT_BUTTON))
        {
            sPickerState.faqOpen = FALSE;
            sPickerState.faqFirstTime = FALSE;
            if (CustomSave_IsValid())
                CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
            PlaySE((gbaNewKeys & A_BUTTON) ? SE_SELECT : SE_PC_OFF);
            sPickerState.dirty = TRUE;
        }
        return CUSTOM_PARTY_PICKER_ACTION_STAY;
    }

    // [SELECT] opens the on-demand Party & Facility FAQ modal anytime.
    if (gbaNewKeys & SELECT_BUTTON)
    {
        sPickerState.faqOpen = TRUE;
        sPickerState.faqFirstTime = FALSE;
        PlaySE(SE_SELECT);
        sPickerState.dirty = TRUE;
        return CUSTOM_PARTY_PICKER_ACTION_STAY;
    }

    // [B] cancels without changing HPT7's currently equipped entry.
    if (gbaNewKeys & B_BUTTON)
    {
        sPickerState.active = FALSE;
        PlaySE(SE_PC_OFF);
        // Caller immediately republishes HPT7.
        return CUSTOM_PARTY_PICKER_ACTION_CANCEL;
    }

    // [L]/[R] or [LEFT]/[RIGHT] switch between allowed categories for this cup.
    if (gbaNewKeys & (L_BUTTON | R_BUTTON | DPAD_LEFT | DPAD_RIGHT))
    {
        if (cup != NULL && cup->rentalOnly)
        {
            SetPickerStatus("ファクトリーはレンタル構築限定です");
            PlaySE(SE_FAILURE);
            sPickerState.dirty = TRUE;
            return CUSTOM_PARTY_PICKER_ACTION_STAY;
        }

        if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
            sPickerState.lastTeamCursor = sPickerState.listCursor;
        else if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
            sPickerState.lastRentalCursor = sPickerState.listCursor;

        // Non-Factory cups allow all 3 categories: Party -> Battle Team -> Rental.
        {
            s8 dir = (gbaNewKeys & (R_BUTTON | DPAD_RIGHT)) ? 1 : -1;
            sPickerState.category = (u8)((sPickerState.category + CUSTOM_COLOSSEUM_ENTRY_COUNT + dir) % CUSTOM_COLOSSEUM_ENTRY_COUNT);
        }
        if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_PARTY)
            sPickerState.listCursor = 0u;
        else if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
            sPickerState.listCursor = sPickerState.lastTeamCursor;
        else
            sPickerState.listCursor = sPickerState.lastRentalCursor;

        RefreshFocusedSummary();
        SetPickerStatus("");
        PlaySE(SE_SELECT);
        sPickerState.dirty = TRUE;
        return CUSTOM_PARTY_PICKER_ACTION_STAY;
    }

    // [UP]/[DOWN] navigate rows within Battle Team (6) or Rental (8) lists.
    if ((gbaNewKeys & (DPAD_UP | DPAD_DOWN)) && rowCount > 1u)
    {
        s8 delta = (gbaNewKeys & DPAD_DOWN) ? 1 : -1;
        sPickerState.listCursor = (u8)((sPickerState.listCursor + rowCount + delta) % rowCount);
        if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
            sPickerState.lastTeamCursor = sPickerState.listCursor;
        else if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
            sPickerState.lastRentalCursor = sPickerState.listCursor;

        RefreshFocusedSummary();
        SetPickerStatus("");
        PlaySE(SE_SELECT);
        sPickerState.dirty = TRUE;
        return CUSTOM_PARTY_PICKER_ACTION_STAY;
    }

    // [X] inspects the focused party's 6 Lv50 copies via inline HPTI Summary.
    if (newVkeys & CUSTOM_MGBA_VKEY_X)
    {
        if (sPickerState.focusedMonCount == 0)
        {
            SetPickerStatus("詳細を確認できるポケモンがいません");
            PlaySE(SE_FAILURE);
            sPickerState.dirty = TRUE;
            return CUSTOM_PARTY_PICKER_ACTION_STAY;
        }
        PlaySE(SE_SELECT);
        // Keep picker active so closing HPTI returns straight to this row.
        return CUSTOM_PARTY_PICKER_ACTION_INSPECT;
    }

    // [Y] triggers contextual round-trip editing (HPTD / HPT2) or BP Shop jump.
    if (newVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_PARTY)
        {
            if (!sPickerState.fromHomeHub)
            {
                SetPickerStatus("ホーム経由時にポケモン整理へ移動できます");
                PlaySE(SE_FAILURE);
                sPickerState.dirty = TRUE;
                return CUSTOM_PARTY_PICKER_ACTION_STAY;
            }
            sPickerState.active = FALSE;
            PlaySE(SE_SELECT);
            return CUSTOM_PARTY_PICKER_ACTION_JUMP_BOX;
        }
        if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
        {
            if (!sPickerState.fromHomeHub)
            {
                SetPickerStatus("ホーム経由時にチーム編成へ移動できます");
                PlaySE(SE_FAILURE);
                sPickerState.dirty = TRUE;
                return CUSTOM_PARTY_PICKER_ACTION_STAY;
            }
            if (!AreBattleTeamsUnlocked())
            {
                SetPickerStatus("チーム編成は3勝または初制覇で解放");
                PlaySE(SE_FAILURE);
                sPickerState.dirty = TRUE;
                return CUSTOM_PARTY_PICKER_ACTION_STAY;
            }
            sPickerState.active = FALSE;
            PlaySE(SE_SELECT);
            return CUSTOM_PARTY_PICKER_ACTION_JUMP_TEAM_EDITOR;
        }
        if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_RENTAL
         && sPickerState.shopJumpCursor != CUSTOM_PARTY_PICKER_SHOP_NONE)
        {
            sPickerState.active = FALSE;
            PlaySE(SE_SELECT);
            return CUSTOM_PARTY_PICKER_ACTION_JUMP_SHOP;
        }
        SetPickerStatus("レンタルは固定編成（[X]で技・特性を確認）");
        PlaySE(SE_FAILURE);
        sPickerState.dirty = TRUE;
        return CUSTOM_PARTY_PICKER_ACTION_STAY;
    }

    // [A] or [START] confirms the focused entry when it satisfies cup rules.
    if (gbaNewKeys & (A_BUTTON | START_BUTTON))
    {
        if (!sPickerState.focusedValid)
        {
            u16 packed = (u16)((sPickerState.cupId & 0xFu)
                             | ((sPickerState.category & 3u) << 4)
                             | ((sPickerState.listCursor & 0xFu) << 6));
            CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_PARTY_PICKER_REJECTED, sPickerState.focusedViolation, packed);
            SetPickerStatus(DescribePickerRejection(sPickerState.category, sPickerState.focusedViolation));
            PlaySE(SE_FAILURE);
            sPickerState.dirty = TRUE;
            return CUSTOM_PARTY_PICKER_ACTION_STAY;
        }

        sPickerState.activeSource = sPickerState.category;
        sPickerState.activeIndex = (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_PARTY)
            ? 0u
            : sPickerState.listCursor;
        sPickerState.active = FALSE;
        PlaySE(SE_SELECT);
        // Confirmed valid entry; caller applies selection to HPT7 Setup.
        return CUSTOM_PARTY_PICKER_ACTION_CONFIRM;
    }

    // No state-transition key was pressed; remain on current row.
    return CUSTOM_PARTY_PICKER_ACTION_STAY;
}

void CustomPartyPickerUi_BuildPacket(struct CustomMgbaPartyPickerPacket *outPkt)
{
    const struct CustomColosseumCupDef *cup;
    struct Pokemon focusedMons[PARTY_SIZE];
    u8 rowCount;
    u8 focusedCount = 0;
    bool32 focusedValid = FALSE;
    u8 focusedViolation = CUSTOM_RULE_OK;
    u8 focusedItems = 0;
    u16 totalCostQ = 0;
    u8 teamsConfigured = 0;
    u8 rentalsUsable = 0;
    u8 partyCount = 0;
    bool32 teamsUnlocked;
    u32 i;
    u32 m;

    // Guard against NULL destination buffer.
    if (outPkt == NULL)
        return;

    cup = CustomColosseum_GetCupDef((enum CustomColosseumId)sPickerState.cupId);
    teamsUnlocked = AreBattleTeamsUnlocked();
    rowCount = GetRowCountForCategory(sPickerState.category);

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_PARTY_PICKER_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_PARTY_PICKER_V1;

    outPkt->cupId = sPickerState.cupId;
    outPkt->format = sPickerState.format;
    outPkt->category = sPickerState.category;
    outPkt->listCursor = sPickerState.listCursor;
    outPkt->rowCount = rowCount;
    outPkt->activeSource = sPickerState.activeSource;
    outPkt->activeIndex = sPickerState.activeIndex;
    outPkt->battlePoints = CustomColosseum_GetBp();
    outPkt->teamsUnlocked = teamsUnlocked ? 1u : 0u;

    // Compute tab summary badges across all 3 categories.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Pokemon copy = gParties[B_TRAINER_PLAYER][i];
        if (GetMonData(&copy, MON_DATA_SANITY_HAS_SPECIES)
         && GetMonData(&copy, MON_DATA_SPECIES) != SPECIES_NONE)
            partyCount++;
    }
    for (i = 0; i < CUSTOM_BATTLE_TEAM_COUNT; i++)
    {
        if (CustomBattleTeams_GetRegisteredCount((u8)i) > 0)
            teamsConfigured++;
    }
    for (i = 0; i < CUSTOM_COLOSSEUM_RENTAL_COUNT; i++)
    {
        if (CustomColosseum_IsRentalUnlocked((u8)i)
         && CustomColosseum_IsRentalEligibleForCup((u8)i, (enum CustomColosseumId)sPickerState.cupId))
            rentalsUsable++;
    }
    outPkt->partyMonCount = partyCount;
    outPkt->teamConfiguredCount = teamsConfigured;
    outPkt->rentalUsableCount = rentalsUsable;

    // Populate all candidate rows with zero-lag metadata (only the focused row materializes full Pokemon).
    {
        struct CustomBattleRuleAudit focusedAudit;

        memset(focusedMons, 0, sizeof(focusedMons));
        memset(&focusedAudit, 0, sizeof(focusedAudit));
        focusedCount = EvaluateEntryCandidateAudit(
            (enum CustomColosseumId)sPickerState.cupId,
            (enum CustomColosseumFormat)sPickerState.format,
            (enum CustomColosseumEntrySource)sPickerState.category,
            sPickerState.listCursor,
            focusedMons,
            PARTY_SIZE,
            &focusedValid,
            &focusedViolation,
            &focusedItems,
            &focusedAudit);
        memcpy(outPkt->focusedSlotNgMask, focusedAudit.slotNgMask, sizeof(outPkt->focusedSlotNgMask));
        memcpy(outPkt->focusedSlotDupGroup, focusedAudit.slotDupGroup, sizeof(outPkt->focusedSlotDupGroup));
        outPkt->focusedPartyNgMask = focusedAudit.partyNgMask;
        outPkt->focusedNgIssueCount = focusedAudit.issueCount;
        outPkt->focusedOffendingMove = (u16)focusedAudit.firstBonusMove;
    }

    for (i = 0; i < rowCount && i < CUSTOM_MGBA_PICKER_MAX_ROWS; i++)
    {
        struct CustomMgbaPartyPickerRow *row = &outPkt->rows[i];
        bool32 rowValid = FALSE;
        u8 rowViol = CUSTOM_RULE_OK;
        u8 rowItems = 0;
        u8 cnt = 0;

        if (sPickerState.activeSource == sPickerState.category
         && (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_PARTY || sPickerState.activeIndex == i))
            row->rowFlags |= CUSTOM_MGBA_PICKER_ROW_FLAG_EQUIPPED;

        if (i == sPickerState.listCursor)
        {
            cnt = focusedCount;
            rowValid = focusedValid;
            rowViol = focusedViolation;
            rowItems = focusedItems;
            for (m = 0; m < cnt && m < PARTY_SIZE; m++)
                row->species[m] = (u16)GetMonData(&focusedMons[m], MON_DATA_SPECIES);
        }
        else if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        {
            // Read static sRentalDefs species directly without running 48x CreateMonWithIVs on GBA CPU.
            const struct CustomColosseumRentalDef *rental = CustomColosseum_GetRentalDef((u8)i);
            if (rental != NULL)
            {
                cnt = PARTY_SIZE;
                for (m = 0; m < PARTY_SIZE; m++)
                    row->species[m] = (u16)rental->members[m].species;
                rowValid = CustomColosseum_IsRentalUnlocked((u8)i)
                    && CustomColosseum_IsRentalEligibleForCup((u8)i, (enum CustomColosseumId)sPickerState.cupId);
            }
        }
        else if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
        {
            // Read BoxPokemon species/items directly and reuse Init-cached rule eligibility.
            for (m = 0; m < CUSTOM_BATTLE_TEAM_MEMBER_COUNT; m++)
            {
                struct CustomBattleTeamSlot slot;
                if (CustomBattleTeams_TryGetMember((u8)i, (u8)m, &slot) && gPokemonStoragePtr != NULL)
                {
                    struct BoxPokemon *bm = &gPokemonStoragePtr->boxes[slot.boxId][slot.boxPosition];
                    u16 sp = (u16)GetBoxMonData(bm, MON_DATA_SPECIES);
                    u16 it = (slot.heldItemOverride != ITEM_NONE)
                        ? slot.heldItemOverride
                        : (u16)GetBoxMonData(bm, MON_DATA_HELD_ITEM);
                    if (sp != SPECIES_NONE && sp < NUM_SPECIES)
                    {
                        row->species[cnt++] = sp;
                        if (it != ITEM_NONE)
                            rowItems++;
                    }
                }
            }
            rowValid = ((sPickerState.cachedTeamValidMask & (1u << i)) != 0);
            rowViol = sPickerState.cachedTeamViol[i];
        }

        row->monCount = cnt;
        if (rowValid)
            row->rowFlags |= CUSTOM_MGBA_PICKER_ROW_FLAG_VALID;
        if (cnt == 0)
            row->rowFlags |= CUSTOM_MGBA_PICKER_ROW_FLAG_EMPTY;

        if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        {
            const struct CustomColosseumRentalDef *rental = CustomColosseum_GetRentalDef((u8)i);
            u8 bpCost = 0;

            row->ruleTierOrViolation = (rental != NULL) ? rental->restrictedPolicy : 0u;
            if (!CustomColosseum_IsRentalUnlocked((u8)i))
            {
                row->rowFlags |= CUSTOM_MGBA_PICKER_ROW_FLAG_LOCKED;
                FindShopCursorForRental((u8)i, &bpCost);
                row->bpCostOrItemCount = bpCost;
            }
            if (!CustomColosseum_IsRentalEligibleForCup((u8)i, (enum CustomColosseumId)sPickerState.cupId))
                row->rowFlags |= CUSTOM_MGBA_PICKER_ROW_FLAG_INELIGIBLE;
        }
        else
        {
            row->ruleTierOrViolation = rowViol;
            row->bpCostOrItemCount = rowItems;
        }
    }

    // Populate right-pane focused roster details (types, Tera, items, gimmicks, cost).
    outPkt->focusedValid = focusedValid ? 1u : 0u;
    outPkt->focusedViolation = focusedViolation;
    outPkt->focusedMonCount = focusedCount;
    outPkt->focusedItemCount = focusedItems;

    for (m = 0; m < focusedCount && m < PARTY_SIZE; m++)
    {
        struct CustomMgbaPartyPickerMon *dst = &outPkt->focusedMons[m];
        enum Species sp = (enum Species)GetMonData(&focusedMons[m], MON_DATA_SPECIES);
        u8 gimmickMask = (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
            ? CustomColosseum_GetRentalEffectiveGimmickMask(sPickerState.listCursor)
            : ((cup != NULL) ? cup->allowedGimmickMask : 0u);
        u8 costQ = 0;

        dst->species = (u16)sp;
        dst->heldItem = (u16)GetMonData(&focusedMons[m], MON_DATA_HELD_ITEM);
        dst->type1 = GetSpeciesType(sp, 0);
        dst->type2 = GetSpeciesType(sp, 1);
        dst->teraType = (u8)GetMonData(&focusedMons[m], MON_DATA_TERA_TYPE);
        dst->level = (u8)GetMonData(&focusedMons[m], MON_DATA_LEVEL);
        dst->gimmickFlags = ComputeMonGimmickFlags(&focusedMons[m], gimmickMask);
        dst->abilityId = (u16)GetMonAbility(&focusedMons[m]);
#if CUSTOM_SPECIES_RANK
        costQ = CustomSpeciesRank_GetMonCostQuarterForContext(
            &focusedMons[m],
            (sPickerState.format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES) ? TRUE : FALSE,
            (cup != NULL && cup->specialRule == CUSTOM_COLOSSEUM_RULE_REVERSE) ? TRUE : FALSE,
            gimmickMask);
#endif
        dst->speciesCostQuarter = costQ;
        totalCostQ = (u16)(totalCostQ + costQ);
    }
    outPkt->totalCostQuarter = totalCostQ;

    // Populate ROM-authoritative title and concept description for the focused entry.
    if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_PARTY)
    {
        u32 pos = 0;
        CopyUtf8(outPkt->focusedTitleUtf8, "てもちのポケモン", sizeof(outPkt->focusedTitleUtf8));
        pos = AppendUtf8(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), "手持ち ");
        pos = AppendUint(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), focusedCount);
        pos = AppendUtf8(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), "/6体・持ち物 ");
        pos = AppendUint(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), focusedItems);
        AppendUtf8(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), "/6体（Lv50コピーで対戦）");
    }
    else if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
    {
        FormatBattleTeamTitle(sPickerState.listCursor, outPkt->focusedTitleUtf8, sizeof(outPkt->focusedTitleUtf8));
        if (focusedCount == 0)
        {
            CopyUtf8(outPkt->conceptUtf8, "未登録のプリセット（PCボックスから6体まで登録・持ち物上書き可）",
                     sizeof(outPkt->conceptUtf8));
        }
        else
        {
            u32 pos = 0;
            pos = AppendUtf8(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), "登録 ");
            pos = AppendUint(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), focusedCount);
            pos = AppendUtf8(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), "/6体・持ち物 ");
            pos = AppendUint(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), focusedItems);
            pos = AppendUtf8(outPkt->conceptUtf8, pos, sizeof(outPkt->conceptUtf8), "/6体（PCボックス参照・手持ちと独立）");
        }
    }
    else
    {
        const struct CustomColosseumRentalDef *rental = CustomColosseum_GetRentalDef(sPickerState.listCursor);
        if (rental != NULL)
        {
            CopyUtf8(outPkt->focusedTitleUtf8, rental->nameUtf8, sizeof(outPkt->focusedTitleUtf8));
            CopyUtf8(outPkt->conceptUtf8, rental->themeUtf8, sizeof(outPkt->conceptUtf8));
        }
    }

    // Populate action capability flags for dynamic footer chip guidance.
    // Only Factory locks tabs to Rental-only; all other 7 cups allow own + rule-fitting Rentals.
    if (cup != NULL && cup->rentalOnly)
        outPkt->flags |= CUSTOM_MGBA_PICKER_FLAG_RENTAL_ONLY;
    if (focusedCount > 0)
        outPkt->flags |= CUSTOM_MGBA_PICKER_FLAG_CAN_INSPECT;
    if (sPickerState.fromHomeHub
     && (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_PARTY
      || (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM && teamsUnlocked)))
        outPkt->flags |= CUSTOM_MGBA_PICKER_FLAG_CAN_EDIT;
    if (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_RENTAL
     && sPickerState.shopJumpCursor != CUSTOM_PARTY_PICKER_SHOP_NONE)
        outPkt->flags |= CUSTOM_MGBA_PICKER_FLAG_CAN_SHOP;
    if (sPickerState.activeSource == sPickerState.category
     && (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_PARTY
      || sPickerState.activeIndex == sPickerState.listCursor))
        outPkt->flags |= CUSTOM_MGBA_PICKER_FLAG_ACTIVE_EQ;
    if (sPickerState.faqOpen)
    {
        outPkt->flags |= CUSTOM_MGBA_PICKER_FLAG_FAQ_OPEN;
        if (sPickerState.faqFirstTime)
            outPkt->flags |= CUSTOM_MGBA_PICKER_FLAG_FAQ_FIRST;
    }

    CopyUtf8(outPkt->statusUtf8, (const char *)sPickerState.statusUtf8, sizeof(outPkt->statusUtf8));
}

void CustomPartyPickerUi_Publish(void)
{
    struct CustomMgbaPartyPickerPacket pkt;

    CustomPartyPickerUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishPartyPicker(&pkt);
    sPickerState.dirty = FALSE;
}

u8 CustomPartyPickerUi_MaterializeEntry(
    enum CustomColosseumId cupId,
    enum CustomColosseumFormat format,
    enum CustomColosseumEntrySource source,
    u8 index,
    struct Pokemon *outParty,
    u8 maxCount)
{
    // Guard against invalid destination array or zero capacity.
    if (outParty == NULL || maxCount == 0)
        return 0;

    // Clamped non-mutating Lv50 materialization for inline HPTI Summary inspection.
    if (maxCount > PARTY_SIZE)
        maxCount = PARTY_SIZE;

    return EvaluateEntryCandidate(cupId, format, source, index, outParty, maxCount, NULL, NULL, NULL);
}

u8 CustomPartyPickerUi_MaterializeFocusedParty(struct Pokemon *outParty, u8 maxCount)
{
    // Guard against inactive state or invalid destination array.
    if (!sPickerState.active || outParty == NULL || maxCount == 0)
        return 0;

    return CustomPartyPickerUi_MaterializeEntry(
        (enum CustomColosseumId)sPickerState.cupId,
        (enum CustomColosseumFormat)sPickerState.format,
        (enum CustomColosseumEntrySource)sPickerState.category,
        sPickerState.listCursor,
        outParty,
        maxCount);
}

void CustomPartyPickerUi_GetSelection(u8 *outSource, u8 *outIndex, u8 *outShopCursor)
{
    if (outSource != NULL)
        *outSource = sPickerState.category;
    if (outIndex != NULL)
        *outIndex = (sPickerState.category == CUSTOM_COLOSSEUM_ENTRY_PARTY) ? 0u : sPickerState.listCursor;
    if (outShopCursor != NULL)
        *outShopCursor = sPickerState.shopJumpCursor;
}

const struct CustomPartyPickerState *CustomPartyPickerUi_GetState(void)
{
    // Returns read-only pointer to static EWRAM picker state.
    return &sPickerState;
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM
