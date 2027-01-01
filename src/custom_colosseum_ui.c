#include "global.h"
#include "battle.h"
#include "battle_main.h"
#include "battle_setup.h"
#include "battle_transition.h"
#include "event_data.h"
#include "event_object_movement.h"
#include "field_control_avatar.h"
#include "field_effect.h"
#include "field_player_avatar.h"
#include "field_screen_effect.h"
#include "fldeff_misc.h"
#include "main.h"
#include "mirage_tower.h"
#include "overworld.h"
#include "palette.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "script.h"
#include "sound.h"
#include "task.h"
#include "wild_encounter_ow.h"
#include "constants/battle.h"
#include "constants/rgb.h"
#include "constants/songs.h"
#include "constants/trainers.h"
#include "custom/battle_rules.h"
#include "custom/battle_teams.h"
#include "custom/box_ui.h"
#include "custom/colosseum.h"
#include "custom/colosseum_ui.h"
#include "custom/economy.h"
#include "custom/item_ui.h"
#include "custom/mgba_ext.h"
#include "custom/passive.h"
#include "custom/party_picker_ui.h"
#include "custom/poketopia_home.h"
#include "custom/save_data.h"
#if CUSTOM_SUMMARY_HD_UI
#include "custom/summary_ui.h"
#endif
#include "custom/team_preview.h"

extern void CustomHome_SetSparringLastOutcome(u8 outcome);

#if CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

struct ColosseumPartyBackup
{
    bool8 active;
    u8 savedPartyCount;
    struct Pokemon savedParty[PARTY_SIZE];
};

struct ColosseumReturnSelection
{
    bool8 active;
    u8 cupId;
    u8 format;
    u8 rank;
    u8 sheetMode;
    u8 matchFormat;
    u8 entrySource;
    u8 entryIndex;
    u8 cauldronLevel;
};

static EWRAM_DATA struct CustomColosseumUiState sUiState = {0};
static EWRAM_DATA struct ColosseumPartyBackup sPartyBackup = {0};
static EWRAM_DATA struct Pokemon sInspectMons[PARTY_SIZE] = {0};
static EWRAM_DATA struct ColosseumReturnSelection sReturnSelection = {0};

static const u8 sColosseumDefeatText[] = _("What a battle! Well played!");

static void CopyUtf8(u8 *dst, const char *src, u32 maxBytes)
{
    u32 i;

    if (dst == NULL || maxBytes == 0)
        return;
    if (src == NULL)
    {
        dst[0] = 0;
        return;
    }

    for (i = 0; i + 1u < maxBytes && src[i] != '\0'; i++)
        dst[i] = (u8)src[i];
    dst[i] = 0;
}

static void SetStatusText(const char *utf8)
{
    CopyUtf8(sUiState.statusUtf8, utf8, sizeof(sUiState.statusUtf8));
}

/*
 * Appends a NUL-terminated UTF-8 string into dst without exceeding maxBytes.
 */
static u32 AppendUtf8(u8 *dst, u32 pos, u32 maxBytes, const char *src)
{
    if (dst == NULL || src == NULL || maxBytes == 0)
        return pos;

    while (pos + 1u < maxBytes && *src != '\0')
        dst[pos++] = (u8)(*src++);
    if (pos < maxBytes)
        dst[pos] = 0;
    return pos;
}

/*
 * Appends an unsigned decimal integer into dst without libc printf overhead.
 */
static u32 AppendU32(u8 *dst, u32 pos, u32 maxBytes, u32 value)
{
    char digits[12];
    u32 n = 0;

    if (value == 0)
    {
        digits[n++] = '0';
    }
    else
    {
        while (value > 0 && n < sizeof(digits))
        {
            digits[n++] = (char)('0' + (value % 10u));
            value /= 10u;
        }
    }
    while (n > 0 && pos + 1u < maxBytes)
        dst[pos++] = (u8)digits[--n];
    if (pos < maxBytes)
        dst[pos] = 0;
    return pos;
}

/*
 * Formats the live Setup status line describing the highlighted 25%-step
 * intensity, expected opponent rank band, and either unlock hint or start confirmation.
 */
static void SetIntensityStatusText(u8 step, u8 maxUnlocked, bool32 confirmPending)
{
    u8 *dst = sUiState.statusUtf8;
    u32 cap = sizeof(sUiState.statusUtf8);
    u32 pos = 0;
    u16 pct = CustomColosseum_GetIntensityPercent(step);
    u8 effTier = CustomColosseum_GetCupIntensityRankTier((enum CustomColosseumId)sUiState.selectedCup, step);
    const char *range = CustomColosseum_GetIntensityRankRangeUtf8(effTier);

    (void)confirmPending;
    dst[0] = 0;

    pos = AppendUtf8(dst, pos, cap, "本気度");
    pos = AppendU32(dst, pos, cap, pct);
    pos = AppendUtf8(dst, pos, cap, "% 相手目安:");
    pos = AppendUtf8(dst, pos, cap, range);
    if (step == 0u)
    {
        pos = AppendUtf8(dst, pos, cap, " (報酬・経験値0 / 突破用)");
    }
    else if (step == maxUnlocked && maxUnlocked < CUSTOM_COLOSSEUM_CAULDRON_MAX)
    {
        pos = AppendUtf8(dst, pos, cap, " (制覇で");
        pos = AppendU32(dst, pos, cap, CustomColosseum_GetIntensityPercent((u8)(maxUnlocked + 1u)));
        pos = AppendUtf8(dst, pos, cap, "%解放)");
    }
}

/*
 * Synchronizes sUiState.cauldronLevel to the selected cup and format, resetting
 * to the cup's default intensity on cup switches or clamping to unlocked max.
 */
static void SyncCauldronToCupAndFormat(bool32 resetToDefault)
{
    u8 maxUnlocked = CustomColosseum_GetMaxUnlockedIntensityStep(
        (enum CustomColosseumId)sUiState.selectedCup,
        (enum CustomColosseumFormat)sUiState.selectedFormat);

    if (resetToDefault)
    {
        u8 defStep = CustomColosseum_GetDefaultIntensityStep((enum CustomColosseumId)sUiState.selectedCup);
        sUiState.cauldronLevel = (defStep <= maxUnlocked) ? defStep : maxUnlocked;
        sUiState.cauldronSpilled = FALSE;
        sUiState.cauldronSpilledFrom = CUSTOM_COLOSSEUM_CAULDRON_NONE;
    }
    else if (sUiState.cauldronLevel > maxUnlocked)
    {
        sUiState.cauldronLevel = maxUnlocked;
    }
    sUiState.intensityConfirmed = FALSE;
}

static void SyncColosseumUiBgm(bool32 forceRestart);

static void FormatBattleTeamLabel(u8 teamId, u8 *dst, u32 maxBytes)
{
    static const char *const sLabels[CUSTOM_BATTLE_TEAM_COUNT] =
    {
        "バトルチーム 1",
        "バトルチーム 2",
        "バトルチーム 3",
        "バトルチーム 4",
        "バトルチーム 5",
        "バトルチーム 6",
    };

    if (teamId >= CUSTOM_BATTLE_TEAM_COUNT)
        teamId = 0;
    CopyUtf8(dst, sLabels[teamId], maxBytes);
}

/*
 * Maps a battle rule violation code to a concise Japanese UTF-8 message for
 * the HPT7 Colosseum UI status toast.
 *
 * Params:
 *   violation - enum CustomBattleRuleViolation reported by rule validation.
 * Returns:
 *   Static NUL-terminated UTF-8 string; falls back to a generic entry-rule
 *   message for unhandled violation codes.
 * Preconditions:
 *   None (pure switch lookup).
 * Postconditions:
 *   Returned pointer refers to static ROM storage; callers must not modify or free it.
 */
static const char *DescribeRuleViolation(enum CustomBattleRuleViolation violation)
{
    switch (violation)
    {
    case CUSTOM_RULE_ERR_TOO_FEW_MONS:
        return "参加に必要なポケモン数が不足しています";
    case CUSTOM_RULE_ERR_TOO_MANY_MONS:
        return "ポケモン数が上限を超えています";
    case CUSTOM_RULE_ERR_EMPTY_OR_EGG_SLOT:
        return "タマゴまたは空きスロットが含まれます";
    case CUSTOM_RULE_ERR_DUPLICATE_ITEM:
        return "持ち物重複ルールに違反しています";
    case CUSTOM_RULE_ERR_DUPLICATE_SPECIES:
        return "同種ポケモン重複ルールに違反しています";
    case CUSTOM_RULE_ERR_RESTRICTED_LIMIT:
        return "禁止伝説ポケモンの参加上限を超えています";
    case CUSTOM_RULE_ERR_MYTHICAL_DISALLOWED:
        return "幻のポケモンはこのカップに参加できません";
    case CUSTOM_RULE_ERR_SPECIES_COST_EXCEEDED:
        return "単体コスト上限を超えるポケモンが含まれます";
    case CUSTOM_RULE_ERR_COST_LIMIT_EXCEEDED:
        return "合計コスト上限を超えています";
    case CUSTOM_RULE_ERR_DISALLOWED_BONUS_MOVE:
        return "無効な追加タマゴ技を覚えたポケモンが含まれます";
    default:
        return "エントリー条件を満たしていません";
    }
}

static const char *DescribeColosseumError(enum CustomColosseumResult err, const struct CustomBattleRuleResult *ruleResult)
{
    switch (err)
    {
    case CUSTOM_COLOSSEUM_ERR_LOCKED_CUP:
        return "このコロシアムは未解放です（制覇またはBP交換で解放）";
    case CUSTOM_COLOSSEUM_ERR_LOCKED_RANK:
        return "マスターランクはスタンダード制覇で解放されます";
    case CUSTOM_COLOSSEUM_ERR_LOCKED_RENTAL:
        return "このレンタル構築はBP交換で解放できます";
    case CUSTOM_COLOSSEUM_ERR_RENTAL_REQUIRED:
        return "ファクトリーコロシアムはレンタル構築限定です";
    case CUSTOM_COLOSSEUM_ERR_OWN_PARTY_REQUIRED:
        return "この施設は手持ち・バトルチーム限定です";
    case CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION:
        if (ruleResult != NULL)
            return DescribeRuleViolation(ruleResult->violation);
        return "参加ルールに適合していません";
    case CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP:
        return "BPが足りません";
    case CUSTOM_COLOSSEUM_ERR_ALREADY_UNLOCKED:
        return "すでに解放済みです";
    case CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP:
        return "条件未達成のため交換できません";
    case CUSTOM_COLOSSEUM_ERR_LOCKED_CAULDRON:
        return "この本気度は未解放です（1段階手前の制覇で解放）";
    default:
        return "操作を実行できませんでした";
    }
}

/*
 * Returns a specific Japanese progression-gate hint for a locked BP Exchange entry.
 */
static const char *DescribeLockedShopGate(u8 shopId)
{
    const struct CustomColosseumShopDef *shop = CustomColosseum_GetShopDef(shopId);

    if (shop == NULL)
        return DescribeColosseumError(CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP, NULL);

    switch (shop->progressionGate)
    {
    case CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_1:
        return "基本コロシアムを1施設制覇すると解放されます";
    case CUSTOM_COLOSSEUM_SHOP_GATE_CLEAR_2:
        return "基本コロシアムを2施設制覇すると解放されます";
    case CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_OR_3:
        return "キャッスル制覇または基本3施設制覇で解放されます";
    case CUSTOM_COLOSSEUM_SHOP_GATE_CASTLE_CLEAR:
        return "キャッスルコロシアムを制覇すると解放されます";
    default:
        return DescribeColosseumError(CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP, NULL);
    }
}

static void FillPreviewSlotsFromMons(struct CustomMgbaColosseumMonSlot *dst, u8 *outCount, const struct Pokemon *mons, u8 count)
{
    u32 i;

    memset(dst, 0, sizeof(struct CustomMgbaColosseumMonSlot) * PARTY_SIZE);
    if (count > PARTY_SIZE)
        count = PARTY_SIZE;

    for (i = 0; i < count; i++)
    {
        struct Pokemon copy = mons[i];
        dst[i].species = (u16)GetMonData(&copy, MON_DATA_SPECIES);
        dst[i].heldItem = (u16)GetMonData(&copy, MON_DATA_HELD_ITEM);
    }
    *outCount = count;
}

static void FillPreviewSlotsFromSpecs(struct CustomMgbaColosseumMonSlot *dst, u8 *outCount, const struct CustomColosseumMonSpec *specs)
{
    u32 i;

    memset(dst, 0, sizeof(struct CustomMgbaColosseumMonSlot) * PARTY_SIZE);
    for (i = 0; i < PARTY_SIZE; i++)
    {
        dst[i].species = (u16)specs[i].species;
        dst[i].heldItem = (u16)specs[i].heldItem;
    }
    *outCount = PARTY_SIZE;
}

static void RefreshLobbyPreviewAndEligibility(void)
{
    const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef((enum CustomColosseumId)sUiState.selectedCup);
    const struct CustomColosseumOpponentDef *leader;
    enum CustomColosseumId previewLeaderCup = (enum CustomColosseumId)sUiState.selectedCup;
    struct CustomBattleRules rules;
    struct CustomBattleRuleResult ruleResult;
    struct Pokemon tempParty[PARTY_SIZE];
    u8 count = 0;
    bool32 valid = FALSE;

    if (cup == NULL)
        return;

    // Factory forces Rental; all other 7 cups allow own Party, Battle Team, or rule-fitting Rental.
    if (cup->rentalOnly)
    {
        if (sUiState.entrySource != CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        {
            sUiState.ownEntrySource = sUiState.entrySource;
            sUiState.ownEntryIndex = sUiState.entryIndex;
            sUiState.entrySource = CUSTOM_COLOSSEUM_ENTRY_RENTAL;
            sUiState.entryIndex = sUiState.rentalEntryIndex;
            sUiState.autoSwitchedToFactoryRental = TRUE;
        }
        else
        {
            sUiState.rentalEntryIndex = sUiState.entryIndex;
        }
    }
    else
    {
        if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        {
            // Restore remembered own Party/BT if Factory auto-switched to Rental, or if the rental fails cup rules.
            if (sUiState.autoSwitchedToFactoryRental
             || !CustomColosseum_IsRentalUnlocked(sUiState.entryIndex)
             || !CustomColosseum_IsRentalEligibleForCup(sUiState.entryIndex, (enum CustomColosseumId)sUiState.selectedCup))
            {
                sUiState.rentalEntryIndex = sUiState.entryIndex;
                sUiState.entrySource = (sUiState.ownEntrySource == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
                    ? CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM
                    : CUSTOM_COLOSSEUM_ENTRY_PARTY;
                sUiState.entryIndex = (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
                    ? sUiState.ownEntryIndex
                    : 0u;
                sUiState.autoSwitchedToFactoryRental = FALSE;
            }
            else
            {
                sUiState.rentalEntryIndex = sUiState.entryIndex;
            }
        }
        else
        {
            sUiState.ownEntrySource = sUiState.entrySource;
            sUiState.ownEntryIndex = sUiState.entryIndex;
            sUiState.autoSwitchedToFactoryRental = FALSE;
        }
    }

    // Match Factory Leader preview to the selected Rental's rule tier.
    if (cup->rentalOnly && sUiState.entryIndex < CUSTOM_COLOSSEUM_RENTAL_COUNT)
    {
        const struct CustomColosseumRentalDef *rental = CustomColosseum_GetRentalDef(sUiState.entryIndex);
        if (rental != NULL)
        {
            if (rental->restrictedPolicy == CUSTOM_RESTRICTED_UNLIMITED)
                previewLeaderCup = CUSTOM_COLOSSEUM_STARVIEW;
            else if (rental->restrictedPolicy == CUSTOM_RESTRICTED_MAX_2)
                previewLeaderCup = CUSTOM_COLOSSEUM_CASTLE;
        }
    }

    // Populate Leader preview strip for Lobby overview from the live generated Leader pool
    // matching cup, format, rank, and Cauldron intensity (falling back to static defs only if absent).
    {
        struct CustomColosseumMonSpec previewSpecs[PARTY_SIZE];
        const char *leaderName = NULL;
        const char *leaderTheme = NULL;

        if (CustomColosseum_GetLeaderPreviewRoster(
                (enum CustomColosseumId)sUiState.selectedCup,
                previewLeaderCup,
                (enum CustomColosseumFormat)sUiState.selectedFormat,
                (enum CustomColosseumRank)sUiState.selectedRank,
                sUiState.cauldronLevel,
                previewSpecs,
                &leaderName,
                &leaderTheme))
        {
            FillPreviewSlotsFromSpecs(sUiState.oppPreview, &sUiState.oppPreviewCount, previewSpecs);
            CopyUtf8(sUiState.opponentNameUtf8, leaderName, sizeof(sUiState.opponentNameUtf8));
            CopyUtf8(sUiState.opponentThemeUtf8, leaderTheme, sizeof(sUiState.opponentThemeUtf8));
            sUiState.opponentIsLeader = TRUE;
        }
        else
        {
            leader = CustomColosseum_GetLeaderOpponentDefForRank(
                previewLeaderCup,
                (enum CustomColosseumRank)sUiState.selectedRank);
            if (leader != NULL)
            {
                FillPreviewSlotsFromSpecs(sUiState.oppPreview, &sUiState.oppPreviewCount, leader->members);
                CopyUtf8(sUiState.opponentNameUtf8, leader->nameUtf8, sizeof(sUiState.opponentNameUtf8));
                CopyUtf8(sUiState.opponentThemeUtf8, leader->archetypeUtf8, sizeof(sUiState.opponentThemeUtf8));
                sUiState.opponentIsLeader = TRUE;
            }
        }
    }

    // Materialize candidate preview team without mutating player Party or Box storage.
    CustomColosseum_BuildBattleRules((enum CustomColosseumId)sUiState.selectedCup,
                                     (enum CustomColosseumFormat)sUiState.selectedFormat,
                                     &rules);
    {
        struct CustomBattleRuleAudit audit;
        u32 idx;

        memset(&audit, 0, sizeof(audit));
        memset(tempParty, 0, sizeof(tempParty));
        memset(sUiState.lobbySlotNgMask, 0, sizeof(sUiState.lobbySlotNgMask));
        memset(sUiState.lobbySlotDupGroup, 0, sizeof(sUiState.lobbySlotDupGroup));
        sUiState.lobbyPartyNgMask = CUSTOM_PARTY_NG_NONE;
        sUiState.lobbyNgIssueCount = 0;
        sUiState.firstOffendingSlot = CUSTOM_RULE_SLOT_NONE;
        sUiState.restrictedCount = 0;
        sUiState.restrictedCap = 0xFFu;
        sUiState.lobbyOffendingMove = MOVE_NONE;
        sUiState.btHasItemOverride = FALSE;
        for (idx = 0; idx < PARTY_SIZE; idx++)
            sUiState.previewRawSlotMap[idx] = CUSTOM_RULE_SLOT_NONE;

        if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_PARTY)
        {
            u32 i;
            for (i = 0; i < PARTY_SIZE; i++)
            {
                struct Pokemon copy = gParties[B_TRAINER_PLAYER][i];
                if (!GetMonData(&copy, MON_DATA_SANITY_HAS_SPECIES)
                 || GetMonData(&copy, MON_DATA_SPECIES) == SPECIES_NONE)
                    continue;
                sUiState.previewRawSlotMap[count] = (u8)i;
                tempParty[count++] = copy;
            }
            CopyUtf8(sUiState.teamLabelUtf8, "てもちのポケモン", sizeof(sUiState.teamLabelUtf8));
            FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, tempParty, count);
            valid = CustomBattleRules_AuditParty(tempParty, count, &rules, &audit);
        }
        else if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
        {
            u32 m;
            if (sUiState.entryIndex >= CUSTOM_BATTLE_TEAM_COUNT)
                sUiState.entryIndex = 0;
            count = CustomBattleTeams_BuildParty(sUiState.entryIndex, tempParty, PARTY_SIZE, &rules);
            // Map compacted team entries back to Battle Team slot indices for Training jump.
            {
                u8 mapped = 0;
                for (m = 0; m < CUSTOM_BATTLE_TEAM_MEMBER_COUNT && mapped < count; m++)
                {
                    struct CustomBattleTeamSlot slot;
                    if (CustomBattleTeams_TryGetMember(sUiState.entryIndex, (u8)m, &slot))
                    {
                        sUiState.previewRawSlotMap[mapped++] = (u8)m;
                        if (slot.heldItemOverride != ITEM_NONE)
                            sUiState.btHasItemOverride = TRUE;
                    }
                }
            }
            FormatBattleTeamLabel(sUiState.entryIndex, sUiState.teamLabelUtf8, sizeof(sUiState.teamLabelUtf8));
            FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, tempParty, count);
            valid = CustomBattleRules_AuditParty(tempParty, count, &rules, &audit);
        }
        else
        {
            const struct CustomColosseumRentalDef *rental;
            if (sUiState.entryIndex >= CUSTOM_COLOSSEUM_RENTAL_COUNT)
                sUiState.entryIndex = 0;
            rental = CustomColosseum_GetRentalDef(sUiState.entryIndex);
            if (rental != NULL)
            {
                u8 rentalGimmickMask = (cup != NULL && cup->rentalOnly)
                    ? CustomColosseum_GetRentalEffectiveGimmickMask(sUiState.entryIndex)
                    : ((cup != NULL) ? cup->allowedGimmickMask : 0u);
                CopyUtf8(sUiState.teamLabelUtf8, rental->nameUtf8, sizeof(sUiState.teamLabelUtf8));
                count = CustomColosseum_BuildRentalTeam(sUiState.entryIndex, rentalGimmickMask, tempParty);
                FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, tempParty, count);
                if (!CustomColosseum_IsRentalUnlocked(sUiState.entryIndex))
                {
                    valid = FALSE;
                    audit.firstResult.violation = (enum CustomBattleRuleViolation)0xFEu;
                    audit.partyNgMask |= CUSTOM_PARTY_NG_LOCKED_RENTAL;
                    audit.issueCount = 1u;
                }
                else
                {
                    if (cup != NULL && cup->rentalOnly)
                    {
                        rules.restrictedPolicy = rental->restrictedPolicy;
                        if (rules.restrictedPolicy != CUSTOM_RESTRICTED_NONE)
                            rules.maxSpeciesCostQuarter = 0u;
                    }
                    valid = CustomBattleRules_AuditParty(tempParty, count, &rules, &audit);
                }
            }
        }

        // Enforce rental-only facility source restriction (Factory requires Rental teams).
        if (cup != NULL && cup->rentalOnly && sUiState.entrySource != CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        {
            valid = FALSE;
            audit.partyNgMask |= CUSTOM_PARTY_NG_SOURCE_LOCKED;
            if (audit.firstResult.violation == CUSTOM_RULE_OK)
                audit.firstResult.violation = (enum CustomBattleRuleViolation)0xFDu;
            if (audit.issueCount == 0)
                audit.issueCount = 1u;
        }

        // Factor cup & rank unlock checks into live entryValid indicator.
        if (!CustomColosseum_IsCupUnlocked((enum CustomColosseumId)sUiState.selectedCup)
         || !CustomColosseum_IsRankUnlocked((enum CustomColosseumId)sUiState.selectedCup,
                                            (enum CustomColosseumRank)sUiState.selectedRank))
        {
            valid = FALSE;
            audit.firstResult.violation = (enum CustomBattleRuleViolation)0xFFu;
            audit.partyNgMask |= CUSTOM_PARTY_NG_LOCKED_CUP;
            if (audit.issueCount == 0)
                audit.issueCount = 1u;
        }

        memcpy(sUiState.lobbySlotNgMask, audit.slotNgMask, sizeof(sUiState.lobbySlotNgMask));
        memcpy(sUiState.lobbySlotDupGroup, audit.slotDupGroup, sizeof(sUiState.lobbySlotDupGroup));
        sUiState.lobbyPartyNgMask = audit.partyNgMask;
        sUiState.lobbyNgIssueCount = audit.issueCount;
        sUiState.firstOffendingSlot = audit.firstOffendingSlot;
        sUiState.restrictedCount = audit.restrictedCount;
        sUiState.restrictedCap = audit.restrictedCap;
        sUiState.lobbyOffendingMove = (u16)audit.firstBonusMove;
        ruleResult = audit.firstResult;
    }

    sUiState.entryValid = valid ? 1u : 0u;
    sUiState.entryViolation = (u8)ruleResult.violation;
}

static void SyncIntermissionPreviewFromRun(const struct CustomColosseumOpponentDef *opp)
{
    const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
    const struct CustomColosseumOpponentDef *displayOpp = CustomColosseum_GetActiveOpponentVariantDef();

    if (displayOpp == NULL)
        displayOpp = opp;

    // Show player's locked-in 6-Pokemon run roster and upcoming opponent's active variant roster.
    FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, run->playerRoster, run->playerRosterCount);
    FillPreviewSlotsFromMons(sUiState.oppPreview, &sUiState.oppPreviewCount, run->currentOpponentRoster, PARTY_SIZE);
    if (displayOpp != NULL)
    {
        CopyUtf8(sUiState.opponentNameUtf8, displayOpp->nameUtf8, sizeof(sUiState.opponentNameUtf8));
        CopyUtf8(sUiState.opponentThemeUtf8, displayOpp->archetypeUtf8, sizeof(sUiState.opponentThemeUtf8));
        sUiState.opponentIsLeader = displayOpp->isLeader ? 1u : 0u;
    }
}

static void TryStartSelectedCup(void)
{
    struct CustomBattleRuleResult ruleResult;
    enum CustomColosseumResult res;
    const struct CustomColosseumOpponentDef *opp;

    // Record pre-run unlock state so Result screen can celebrate newly earned unlocks.
    sUiState.hadMasterBeforeRun = CustomColosseum_IsRankUnlocked(
        (enum CustomColosseumId)sUiState.selectedCup, CUSTOM_COLOSSEUM_RANK_MASTER) ? TRUE : FALSE;
    sUiState.hadCastleBeforeRun = CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE) ? TRUE : FALSE;
    sUiState.hadStarviewBeforeRun = CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW) ? TRUE : FALSE;
    sUiState.hadReverseBeforeRun = CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_REVERSE) ? TRUE : FALSE;
    sUiState.hadSurvivalBeforeRun = CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_SURVIVAL) ? TRUE : FALSE;
    sUiState.hadNeonBeforeRun = CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_NEON) ? TRUE : FALSE;
    sUiState.hadPrismBeforeRun = CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_PRISM) ? TRUE : FALSE;
    sUiState.newlyUnlockedMask = 0;
    sUiState.lastRunClawedBackCauldron = FALSE;
    sUiState.intensityConfirmed = FALSE;
    sUiState.cauldronSpilled = FALSE;
    sUiState.cauldronSpilledFrom = CUSTOM_COLOSSEUM_CAULDRON_NONE;

    res = CustomColosseum_StartRunWithRules(
        (enum CustomColosseumId)sUiState.selectedCup,
        (enum CustomColosseumFormat)sUiState.selectedFormat,
        (enum CustomColosseumRank)sUiState.selectedRank,
        (enum CustomColosseumEntrySource)sUiState.entrySource,
        sUiState.entryIndex,
        sUiState.cauldronLevel,
        (enum CustomColosseumSheetMode)sUiState.selectedSheetMode,
        (enum CustomColosseumMatchFormat)sUiState.selectedMatchFormat,
        &ruleResult);

    if (res != CUSTOM_COLOSSEUM_OK)
    {
        u16 packed = (u16)((sUiState.selectedCup & 0xFu)
                         | ((sUiState.entrySource & 3u) << 4)
                         | ((sUiState.entryIndex & 0xFu) << 6)
                         | (((u8)ruleResult.violation & 0x3Fu) << 10));
        CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_COLOSSEUM_START_REJECTED, (u8)res, packed);
        SetStatusText(DescribeColosseumError(res, &ruleResult));
        PlaySE(SE_FAILURE);
        sUiState.dirty = TRUE;
        return;
    }

    // Prepare Battle 1/7 opponent and switch HPT7 into Intermission screen.
    opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    {
        const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
        u8 detail = (u8)((sUiState.selectedCup & 0xFu)
                       | ((sUiState.selectedFormat & 1u) << 4)
                       | ((sUiState.selectedRank & 1u) << 5)
                       | ((sUiState.entrySource & 3u) << 6));
        u16 packed = (u16)((sUiState.entryIndex & 0xFu)
                         | ((sUiState.cauldronLevel & 0xFu) << 4)
                         | ((run->activeGimmickMask & 0xFFu) << 8));
        CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_COLOSSEUM_RUN_START, detail, packed);
    }
    SyncIntermissionPreviewFromRun(opp);
    sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION;
    sUiState.retireConfirm = FALSE;
    sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_READY;
    sUiState.intermissionSubCursor = 0;
    sUiState.tradeOppPickedSlot = CUSTOM_COLOSSEUM_NEON_SLOT_NONE;
    sUiState.pendingBattlePreview = FALSE;
    SetStatusText("第1戦の準備が整いました！ Aボタンで選出画面へ");
    PlaySE(SE_SELECT);
    SyncColosseumUiBgm(FALSE);
    sUiState.dirty = TRUE;
}

/*
 * Plays the BGM corresponding to the current HPT7 screen mode:
 * - INTERMISSION: per-facility FRLG intermission track
 * - RESULT (7-win Cup Clear): FRLG Hall of Fame track
 * - LOBBY / Defeat / Opening Result: Poketopia Home/Lobby track
 *
 * Preconditions:
 *   sUiState.screenMode and CustomColosseum_GetRunState() reflect the screen
 *   being entered. No-op when music is globally disabled.
 */
static void SyncColosseumUiBgm(bool32 forceRestart)
{
    const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
    u16 targetSong;

    // Select screen-appropriate track from the centralized BGM lookup table.
    if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION)
    {
        enum CustomColosseumId cupId = run->runActive
            ? (enum CustomColosseumId)run->colosseumId
            : (enum CustomColosseumId)sUiState.selectedCup;
        targetSong = CustomColosseum_GetIntermissionBgm(cupId);
    }
    else if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_RESULT
          && sUiState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE
          && run->runCleared)
    {
        targetSong = CustomColosseum_GetClearResultBgm();
    }
    else
    {
        targetSong = CustomColosseum_GetHomeBgm();
    }

    // Apply track change without glitching an already-playing matching track.
    CustomColosseum_PlayBgmIfChanged(targetSong, forceRestart);
}

static u8 FindFirstEligibleRental(enum CustomColosseumId cupId)
{
    u8 r;

    for (r = 0; r < CUSTOM_COLOSSEUM_RENTAL_COUNT; r++)
    {
        if (CustomColosseum_IsRentalUnlocked(r) && CustomColosseum_IsRentalEligibleForCup(r, cupId))
            return r;
    }
    return 0;
}

/*
 * Cycles sUiState.entrySource / entryIndex across only the entries that pass
 * rule validation for the currently selected cup and format, eliminating dead
 * rows and locked/ineligible rental stops during Setup quick-cycling.
 *
 * Params:
 *   delta - +1 to step forward, -1 to step backward.
 * Preconditions:
 *   sUiState.selectedCup and sUiState.selectedFormat are valid.
 * Postconditions:
 *   Updates sUiState.entrySource / entryIndex when at least one eligible entry
 *   exists; leaves them unchanged if no candidate is eligible.
 */
static bool32 CycleEligibleEntryForCurrentCup(s8 delta)
{
    struct CandidateEntry
    {
        u8 source;
        u8 index;
    };
    const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef((enum CustomColosseumId)sUiState.selectedCup);
    struct CustomBattleRules rules;
    struct Pokemon tempParty[PARTY_SIZE];
    struct CandidateEntry cands[1u + CUSTOM_BATTLE_TEAM_COUNT + CUSTOM_COLOSSEUM_RENTAL_COUNT];
    u8 candCount = 0;
    s32 curPos = -1;
    s32 nextPos;
    u32 i;

    // Guard against invalid cup definition.
    if (cup == NULL)
        return FALSE;

    CustomColosseum_BuildBattleRules((enum CustomColosseumId)sUiState.selectedCup,
                                     (enum CustomColosseumFormat)sUiState.selectedFormat,
                                     &rules);

    // Collect eligible Party and Battle Team entries unless cup is rental-only.
    if (!cup->rentalOnly)
    {
        u8 cnt = CustomPartyPickerUi_MaterializeEntry(
            (enum CustomColosseumId)sUiState.selectedCup,
            (enum CustomColosseumFormat)sUiState.selectedFormat,
            CUSTOM_COLOSSEUM_ENTRY_PARTY,
            0,
            tempParty,
            PARTY_SIZE);
        if (cnt > 0 && CustomBattleRules_ValidateParty(tempParty, cnt, &rules, NULL))
        {
            cands[candCount].source = CUSTOM_COLOSSEUM_ENTRY_PARTY;
            cands[candCount].index = 0;
            candCount++;
        }

        for (i = 0; i < CUSTOM_BATTLE_TEAM_COUNT; i++)
        {
            cnt = CustomBattleTeams_BuildParty((u8)i, tempParty, PARTY_SIZE, &rules);
            if (cnt > 0 && CustomBattleRules_ValidateParty(tempParty, cnt, &rules, NULL))
            {
                cands[candCount].source = CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM;
                cands[candCount].index = (u8)i;
                candCount++;
            }
        }
    }

    // Collect unlocked rule-fitting Rental teams across all 8 cups.
    for (i = 0; i < CUSTOM_COLOSSEUM_RENTAL_COUNT; i++)
    {
        if (CustomColosseum_IsRentalUnlocked((u8)i)
         && CustomColosseum_IsRentalEligibleForCup((u8)i, (enum CustomColosseumId)sUiState.selectedCup))
        {
            cands[candCount].source = CUSTOM_COLOSSEUM_ENTRY_RENTAL;
            cands[candCount].index = (u8)i;
            candCount++;
        }
    }

    // Bail out safely if no candidate passes rules.
    if (candCount == 0)
        return FALSE;

    // Locate current selection inside the eligible ring.
    for (i = 0; i < candCount; i++)
    {
        if (cands[i].source == sUiState.entrySource
         && (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_PARTY || cands[i].index == sUiState.entryIndex))
        {
            curPos = (s32)i;
            break;
        }
    }

    if (curPos < 0)
        nextPos = (delta >= 0) ? 0 : (s32)(candCount - 1u);
    else
        nextPos = (curPos + (s32)candCount + (s32)delta) % (s32)candCount;

    sUiState.entrySource = cands[nextPos].source;
    sUiState.entryIndex = cands[nextPos].index;
    if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
    {
        sUiState.rentalEntryIndex = sUiState.entryIndex;
    }
    else
    {
        sUiState.ownEntrySource = sUiState.entrySource;
        sUiState.ownEntryIndex = sUiState.entryIndex;
    }
    // Returns TRUE once sUiState has been updated to a valid entry.
    return TRUE;
}

static void SaveReturnSelectionForEditJump(u8 source, u8 index)
{
    sReturnSelection.active = TRUE;
    sReturnSelection.cupId = sUiState.selectedCup;
    sReturnSelection.format = sUiState.selectedFormat;
    sReturnSelection.rank = sUiState.selectedRank;
    sReturnSelection.sheetMode = sUiState.selectedSheetMode;
    sReturnSelection.matchFormat = sUiState.selectedMatchFormat;
    sReturnSelection.entrySource = source;
    sReturnSelection.entryIndex = index;
    sReturnSelection.cauldronLevel = sUiState.cauldronLevel;
}

static void OpenPartyPickerOverlay(void)
{
    CustomPartyPickerUi_Init(
        (enum CustomColosseumId)sUiState.selectedCup,
        (enum CustomColosseumFormat)sUiState.selectedFormat,
        (enum CustomColosseumEntrySource)sUiState.entrySource,
        sUiState.entryIndex,
        sUiState.fromHomeHub);
    sUiState.inPartyPicker = TRUE;
    sUiState.dirty = FALSE;
    CustomPartyPickerUi_Publish();
    PlaySE(SE_SELECT);
}

static bool32 OpenInlineSummaryInspect(bool32 returnToPicker)
{
#if CUSTOM_SUMMARY_HD_UI
    u8 count = 0;
    struct CustomMgbaSummaryPacket sumPkt;

    memset(sInspectMons, 0, sizeof(sInspectMons));
    if (returnToPicker)
    {
        count = CustomPartyPickerUi_MaterializeFocusedParty(sInspectMons, PARTY_SIZE);
    }
    else if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION)
    {
        const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
        u32 i;
        count = (run->playerRosterCount <= PARTY_SIZE) ? run->playerRosterCount : PARTY_SIZE;
        for (i = 0; i < count; i++)
            sInspectMons[i] = run->playerRoster[i];
    }
    else
    {
        count = CustomPartyPickerUi_MaterializeEntry(
            (enum CustomColosseumId)sUiState.selectedCup,
            (enum CustomColosseumFormat)sUiState.selectedFormat,
            (enum CustomColosseumEntrySource)sUiState.entrySource,
            sUiState.entryIndex,
            sInspectMons,
            PARTY_SIZE);
    }

    // Refuse inspection cleanly when the target party has no valid mons.
    if (count == 0)
        return FALSE;

    // Launch HPTI in read-only move-lock mode without switching MainCallback2.
    if (!CustomSummaryUi_InitState(SUMMARY_MODE_LOCK_MOVES, sInspectMons, 0, (u8)(count - 1u), NULL))
        return FALSE;

    sUiState.inSummaryInspect = TRUE;
    sUiState.summaryReturnToPicker = returnToPicker ? TRUE : FALSE;
    sUiState.dirty = FALSE;
    CustomSummaryUi_BuildPacket(&sumPkt);
    CustomMgbaExt_PublishSummaryUi(&sumPkt);
    PlaySE(SE_SELECT);
    // Inline HPTI overlay is active; [B] returns directly to HPTJ or HPT7.
    return TRUE;
#else
    (void)returnToPicker;
    return FALSE;
#endif
}

/* =========================================================================
 * Pure state machine API (unit-testable without GPU / tasks)
 * ========================================================================= */

void CustomColosseumUi_Init(void)
{
    const struct CustomColosseumSaveData *save = CustomColosseum_GetSaveData();

    memset(&sUiState, 0, sizeof(sUiState));
    sUiState.active = TRUE;
    sUiState.dirty = TRUE;
    sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY;
    sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
    sUiState.tradeOppPickedSlot = CUSTOM_COLOSSEUM_NEON_SLOT_NONE;
    sUiState.cauldronSpilledFrom = CUSTOM_COLOSSEUM_CAULDRON_NONE;

    if (sReturnSelection.active)
    {
        // Restore exact cup/format/entry preserved before jumping to HPTD or HPT2.
        sUiState.selectedCup = (sReturnSelection.cupId < CUSTOM_COLOSSEUM_COUNT) ? sReturnSelection.cupId : 0u;
        sUiState.selectedFormat = (sReturnSelection.format < CUSTOM_COLOSSEUM_FORMAT_COUNT) ? sReturnSelection.format : CUSTOM_COLOSSEUM_FORMAT_DOUBLES;
        sUiState.selectedRank = (sReturnSelection.rank < CUSTOM_COLOSSEUM_RANK_COUNT) ? sReturnSelection.rank : CUSTOM_COLOSSEUM_RANK_STANDARD;
        sUiState.selectedSheetMode = (sReturnSelection.sheetMode < CUSTOM_COLOSSEUM_SHEET_COUNT) ? sReturnSelection.sheetMode : (u8)CUSTOM_COLOSSEUM_SHEET_OPEN;
        sUiState.selectedMatchFormat = (sReturnSelection.matchFormat < CUSTOM_COLOSSEUM_MATCH_COUNT) ? sReturnSelection.matchFormat : (u8)CUSTOM_COLOSSEUM_MATCH_LEADER_BO3;
        sUiState.entrySource = (sReturnSelection.entrySource < CUSTOM_COLOSSEUM_ENTRY_COUNT) ? sReturnSelection.entrySource : CUSTOM_COLOSSEUM_ENTRY_RENTAL;
        sUiState.entryIndex = sReturnSelection.entryIndex;
        sUiState.cauldronLevel = (sReturnSelection.cauldronLevel <= CUSTOM_COLOSSEUM_CAULDRON_MAX)
            ? sReturnSelection.cauldronLevel
            : CustomColosseum_GetDefaultIntensityStep((enum CustomColosseumId)sUiState.selectedCup);
        sReturnSelection.active = FALSE;
        SyncCauldronToCupAndFormat(FALSE);
    }
    else
    {
        // Restore last Lobby selectors cleanly from SaveBlock3 v9 (default: Open + Leader BO3).
        sUiState.selectedCup = (save->lastColosseumId < CUSTOM_COLOSSEUM_COUNT) ? save->lastColosseumId : 0u;
        sUiState.selectedFormat = (save->lastFormat < CUSTOM_COLOSSEUM_FORMAT_COUNT) ? save->lastFormat : CUSTOM_COLOSSEUM_FORMAT_DOUBLES;
        sUiState.selectedRank = (save->lastRank < CUSTOM_COLOSSEUM_RANK_COUNT) ? save->lastRank : CUSTOM_COLOSSEUM_RANK_STANDARD;
        sUiState.selectedSheetMode = (u8)CustomColosseum_GetLastSheetMode();
        sUiState.selectedMatchFormat = (u8)CustomColosseum_GetLastMatchFormat();

        sUiState.entrySource = (save->lastEntrySource < CUSTOM_COLOSSEUM_ENTRY_COUNT)
            ? save->lastEntrySource
            : CUSTOM_COLOSSEUM_ENTRY_PARTY;
        if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
            sUiState.entryIndex = FindFirstEligibleRental(CUSTOM_COLOSSEUM_FACTORY);
        else if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
            sUiState.entryIndex = CustomBattleTeams_GetLastViewedTeam();
        SyncCauldronToCupAndFormat(TRUE);
    }
    sUiState.recordFilterCombo = CustomColosseum_GetLastRecordCombo();

    sUiState.ownEntrySource = (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
        ? CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM
        : CUSTOM_COLOSSEUM_ENTRY_PARTY;
    sUiState.ownEntryIndex = (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
        ? sUiState.entryIndex
        : CustomBattleTeams_GetLastViewedTeam();
    sUiState.rentalEntryIndex = (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
        ? sUiState.entryIndex
        : FindFirstEligibleRental(CUSTOM_COLOSSEUM_FACTORY);

    if (!CustomColosseum_IsRankUnlocked((enum CustomColosseumId)sUiState.selectedCup, (enum CustomColosseumRank)sUiState.selectedRank))
        sUiState.selectedRank = CUSTOM_COLOSSEUM_RANK_STANDARD;

    RefreshLobbyPreviewAndEligibility();
    SetStatusText("挑戦するコロシアムを選んでください");
}

static void ResolveTrainingJumpTarget(u8 *outKind, u8 *outBoxId, u8 *outSlot)
{
    u8 offendingIdx = sUiState.firstOffendingSlot;
    u8 rawSlot = CUSTOM_RULE_SLOT_NONE;

    *outKind = 0xFFu;
    *outBoxId = 0;
    *outSlot = 0;

    if (offendingIdx < sUiState.previewCount && offendingIdx < PARTY_SIZE)
        rawSlot = sUiState.previewRawSlotMap[offendingIdx];
    else if (sUiState.previewCount > 0)
        rawSlot = sUiState.previewRawSlotMap[0];

    if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_PARTY)
    {
        if (rawSlot < PARTY_SIZE)
        {
            *outKind = CUSTOM_MGBA_STATUS_SOURCE_PARTY;
            *outBoxId = 0;
            *outSlot = rawSlot;
        }
    }
    else if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM)
    {
        struct CustomBattleTeamSlot slot;
        if (rawSlot < CUSTOM_BATTLE_TEAM_MEMBER_COUNT
         && CustomBattleTeams_TryGetMember(sUiState.entryIndex, rawSlot, &slot)
         && slot.boxId < TOTAL_BOXES_COUNT)
        {
            *outKind = CUSTOM_MGBA_STATUS_SOURCE_BOX;
            *outBoxId = slot.boxId;
            *outSlot = slot.boxPosition;
        }
    }
}

static void ProceedStartValidSelectedCup(void)
{
    // Valid party (and 0% warning confirmed if applicable): auto-save when ON, or ask when OFF.
    if (CustomSave_IsAutosaveEnabled())
    {
        sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_AUTOSAVE_WRITING;
        sUiState.lobbyModalCursor = 0;
        sUiState.pendingPreStartSave = TRUE;
        SetStatusText("オートセーブ中… レポートに かきこんでいます");
        PlaySE(SE_SELECT);
        sUiState.dirty = TRUE;
    }
    else
    {
        sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_CONFIRM;
        sUiState.lobbyModalCursor = 0;
        SetStatusText("参加前にレポートを書きますか？（はい / いいえ / もどる）");
        PlaySE(SE_SELECT);
        sUiState.dirty = TRUE;
    }
}

static void RequestStartSelectedCup(void)
{
    bool32 isFacilityOrUnlockGate;

    // Refresh live multi-slot audit before deciding between NG modal, 0% confirm, save flow, or start.
    RefreshLobbyPreviewAndEligibility();

    if (!sUiState.entryValid)
    {
        isFacilityOrUnlockGate = (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL)
            || ((sUiState.lobbyPartyNgMask & (CUSTOM_PARTY_NG_LOCKED_CUP
                                            | CUSTOM_PARTY_NG_LOCKED_RENTAL
                                            | CUSTOM_PARTY_NG_SOURCE_LOCKED)) != 0);
        if (isFacilityOrUnlockGate)
        {
            TryStartSelectedCup();
            return;
        }

        // Own-party / Battle-Team rule violation: emit rejection diag and open NG Return-to-Training modal.
        {
            u16 packed = (u16)((sUiState.selectedCup & 0xFu)
                             | ((sUiState.entrySource & 3u) << 4)
                             | ((sUiState.entryIndex & 0xFu) << 6)
                             | ((sUiState.entryViolation & 0x3Fu) << 10));
            CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_COLOSSEUM_START_REJECTED,
                                        (u8)CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION,
                                        packed);
        }
        sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NG_RETURN_TRAINING;
        sUiState.lobbyModalCursor = 0;
        SetStatusText(DescribeRuleViolation((enum CustomBattleRuleViolation)sUiState.entryViolation));
        PlaySE(SE_FAILURE);
        sUiState.dirty = TRUE;
        return;
    }

    // At 0% intensity, show an explicit confirmation modal warning that rewards & EXP are 0
    // (safe default cursor 1 = "いいえ", cursor 0 = "はい" for intentional breakthrough runs).
    if (sUiState.cauldronLevel == 0u)
    {
        sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_ZERO_INTENSITY;
        sUiState.lobbyModalCursor = 1u;
        SetStatusText("本気度0%は賞金・BP・パッシブEXPが0（突破記録は残ります）");
        PlaySE(SE_SELECT);
        sUiState.dirty = TRUE;
        return;
    }

    ProceedStartValidSelectedCup();
}

bool32 CustomColosseumUi_HasPendingPreStartSave(void)
{
    return sUiState.pendingPreStartSave ? TRUE : FALSE;
}

void CustomColosseumUi_ApplyPreStartSaveResult(bool32 saveOk)
{
    bool32 wasAutosave = (sUiState.lobbyModalKind == CUSTOM_MGBA_COLOSSEUM_MODAL_AUTOSAVE_WRITING);

    if (!sUiState.pendingPreStartSave)
        return;

    sUiState.pendingPreStartSave = FALSE;

    if (!saveOk)
    {
        sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_ERROR;
        sUiState.lobbyModalCursor = 0;
        SetStatusText("レポートの書きこみに失敗しました（このまま参加 / もどる）");
        PlaySE(SE_FAILURE);
        sUiState.dirty = TRUE;
        return;
    }

    if (wasAutosave)
    {
        // Autosave ON: save succeeded -> enter the 7-battle run immediately.
        sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
        sUiState.lobbyModalCursor = 0;
        TryStartSelectedCup();
        if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION)
            SetStatusText("オートセーブ完了！ 挑戦を開始します（Aで選出画面へ）");
        sUiState.dirty = TRUE;
    }
    else
    {
        // Autosave OFF manual confirm: show "レポートしました" -> [A] starts Colosseum.
        sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_DONE;
        sUiState.lobbyModalCursor = 0;
        SetStatusText("レポートに かきこみました！ [A]でコロシアムへ進みます");
        PlaySE(SE_SAVE);
        sUiState.dirty = TRUE;
    }
}

bool32 CustomColosseumUi_HasPendingPostRunAutosave(void)
{
    return sUiState.pendingPostRunAutosave ? TRUE : FALSE;
}

void CustomColosseumUi_ApplyPostRunSaveResult(bool32 saveOk)
{
    if (!sUiState.pendingPostRunAutosave)
        return;

    sUiState.pendingPostRunAutosave = FALSE;
    sUiState.resultFlags &= (u8)(~CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVING);
    if (saveOk)
    {
        sUiState.resultFlags |= CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVED;
        sUiState.resultFlags &= (u8)(~CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVE_ERR);
    }
    else
    {
        sUiState.resultFlags |= CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVE_ERR;
        sUiState.resultFlags &= (u8)(~CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVED);
        SetStatusText("オートセーブに失敗しました（ホームのレポートから手動保存してください）");
    }
    sUiState.dirty = TRUE;
}

static void MaybeAutoOpenPartyFaqOnFirstSetup(void)
{
    // Show the concise Party/Facility FAQ popup automatically on the player's
    // very first visit to Setup; subsequent views are on-demand via [SELECT].
    if (sUiState.specialBattleKind != CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
        return;
    if (!CustomSave_IsValid() || CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN))
        return;

    sUiState.faqOpen = TRUE;
    sUiState.faqFirstTime = TRUE;
}

static bool32 StepLobbyInput(u16 gbaNewKeys, u16 newVkeys)
{
    // Handle active Lobby Save / NG Return-to-Training modal exclusively.
    if (sUiState.lobbyModalKind != CUSTOM_MGBA_COLOSSEUM_MODAL_NONE)
    {
        switch (sUiState.lobbyModalKind)
        {
        case CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_WRITING:
        case CUSTOM_MGBA_COLOSSEUM_MODAL_AUTOSAVE_WRITING:
            // Block input while deferred 2-frame Flash write is pending.
            return TRUE;

        case CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_CONFIRM:
            if (gbaNewKeys & (DPAD_LEFT | DPAD_UP))
            {
                sUiState.lobbyModalCursor = (u8)((sUiState.lobbyModalCursor + 2u) % 3u);
                PlaySE(SE_SELECT);
                sUiState.dirty = TRUE;
            }
            else if (gbaNewKeys & (DPAD_RIGHT | DPAD_DOWN))
            {
                sUiState.lobbyModalCursor = (u8)((sUiState.lobbyModalCursor + 1u) % 3u);
                PlaySE(SE_SELECT);
                sUiState.dirty = TRUE;
            }
            else if ((gbaNewKeys & B_BUTTON) || ((gbaNewKeys & A_BUTTON) && sUiState.lobbyModalCursor == 2u))
            {
                sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                sUiState.lobbyModalCursor = 0;
                SetStatusText("");
                PlaySE(SE_PC_OFF);
                sUiState.dirty = TRUE;
            }
            else if (gbaNewKeys & A_BUTTON)
            {
                if (sUiState.lobbyModalCursor == 0u)
                {
                    sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_WRITING;
                    sUiState.lobbyModalCursor = 0;
                    sUiState.pendingPreStartSave = TRUE;
                    SetStatusText("レポートに かきこんでいます…");
                    PlaySE(SE_SELECT);
                    sUiState.dirty = TRUE;
                }
                else
                {
                    sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                    sUiState.lobbyModalCursor = 0;
                    TryStartSelectedCup();
                }
            }
            return TRUE;

        case CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_DONE:
            if (gbaNewKeys & (A_BUTTON | START_BUTTON))
            {
                sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                sUiState.lobbyModalCursor = 0;
                TryStartSelectedCup();
            }
            else if (gbaNewKeys & B_BUTTON)
            {
                sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                sUiState.lobbyModalCursor = 0;
                SetStatusText("レポートを保存しました。準備ができたら挑戦できます");
                PlaySE(SE_PC_OFF);
                sUiState.dirty = TRUE;
            }
            return TRUE;

        case CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_ERROR:
            if (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT | DPAD_UP | DPAD_DOWN))
            {
                sUiState.lobbyModalCursor ^= 1u;
                PlaySE(SE_SELECT);
                sUiState.dirty = TRUE;
            }
            else if ((gbaNewKeys & B_BUTTON) || ((gbaNewKeys & A_BUTTON) && sUiState.lobbyModalCursor == 1u))
            {
                sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                sUiState.lobbyModalCursor = 0;
                SetStatusText("");
                PlaySE(SE_PC_OFF);
                sUiState.dirty = TRUE;
            }
            else if (gbaNewKeys & A_BUTTON)
            {
                sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                sUiState.lobbyModalCursor = 0;
                TryStartSelectedCup();
            }
            return TRUE;

        case CUSTOM_MGBA_COLOSSEUM_MODAL_NG_RETURN_TRAINING:
        {
            bool32 canJump = sUiState.fromHomeHub && (sUiState.entrySource != CUSTOM_COLOSSEUM_ENTRY_RENTAL);

            if (canJump && (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT | DPAD_UP | DPAD_DOWN)))
            {
                sUiState.lobbyModalCursor ^= 1u;
                PlaySE(SE_SELECT);
                sUiState.dirty = TRUE;
            }
            else if ((gbaNewKeys & B_BUTTON)
                  || ((gbaNewKeys & A_BUTTON) && (!canJump || sUiState.lobbyModalCursor == 1u)))
            {
                sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                sUiState.lobbyModalCursor = 0;
                PlaySE(SE_PC_OFF);
                sUiState.dirty = TRUE;
            }
            else if (canJump && (gbaNewKeys & A_BUTTON) && sUiState.lobbyModalCursor == 0u)
            {
                // Return directly to HPT3 Training focused on the first offending Pokemon;
                // exiting Training restores this Colosseum Setup tab automatically.
                SaveReturnSelectionForEditJump(sUiState.entrySource, sUiState.entryIndex);
                ResolveTrainingJumpTarget(&sUiState.exitTrainingKind,
                                          &sUiState.exitTrainingBoxId,
                                          &sUiState.exitTrainingSlot);
                sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                sUiState.lobbyModalCursor = 0;
                sUiState.exitAction = CUSTOM_COLOSSEUM_EXIT_TO_TRAINING;
                sUiState.active = FALSE;
                PlaySE(SE_SELECT);
                return FALSE;
            }
            return TRUE;
        }

        case CUSTOM_MGBA_COLOSSEUM_MODAL_ZERO_INTENSITY:
            if (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT | DPAD_UP | DPAD_DOWN))
            {
                sUiState.lobbyModalCursor ^= 1u;
                PlaySE(SE_SELECT);
                sUiState.dirty = TRUE;
            }
            else if ((gbaNewKeys & B_BUTTON)
                  || ((gbaNewKeys & A_BUTTON) && sUiState.lobbyModalCursor != 0u))
            {
                sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                sUiState.lobbyModalCursor = 0;
                SetStatusText("本気度を調整してから挑戦できます");
                PlaySE(SE_PC_OFF);
                sUiState.dirty = TRUE;
            }
            else if (gbaNewKeys & A_BUTTON)
            {
                sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
                sUiState.lobbyModalCursor = 0;
                ProceedStartValidSelectedCup();
            }
            return TRUE;

        default:
            sUiState.lobbyModalKind = CUSTOM_MGBA_COLOSSEUM_MODAL_NONE;
            sUiState.lobbyModalCursor = 0;
            break;
        }
    }

    // Handle active Party/Facility FAQ modal exclusively so background cursors stay frozen.
    if (sUiState.faqOpen)
    {
        if (gbaNewKeys & (A_BUTTON | B_BUTTON | SELECT_BUTTON))
        {
            sUiState.faqOpen = FALSE;
            sUiState.faqFirstTime = FALSE;
            if (CustomSave_IsValid())
                CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN);
            PlaySE((gbaNewKeys & A_BUTTON) ? SE_SELECT : SE_PC_OFF);
            sUiState.dirty = TRUE;
        }
        return TRUE;
    }

    // [SELECT] opens the on-demand Party/Facility FAQ popup on Cups or Setup tabs.
    if ((gbaNewKeys & SELECT_BUTTON)
     && (sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_CUPS
      || sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_SETUP))
    {
        sUiState.faqOpen = TRUE;
        sUiState.faqFirstTime = FALSE;
        PlaySE(SE_SELECT);
        sUiState.dirty = TRUE;
        return TRUE;
    }

    // L / R switch between Lobby tabs only in full Colosseum mode.
    // Direct BP Shop / Records launches and HPTJ [Y] jumps stay locked to their view.
    if (!sUiState.standaloneTabMode && !sUiState.shopReturnToPicker)
    {
        if (gbaNewKeys & L_BUTTON)
        {
            sUiState.activeTab = (u8)((sUiState.activeTab + CUSTOM_MGBA_COLOSSEUM_TAB_COUNT - 1u) % CUSTOM_MGBA_COLOSSEUM_TAB_COUNT);
            if (sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_SETUP)
            {
                sUiState.setupCursor = sUiState.entryValid ? CUSTOM_COLOSSEUM_SETUP_ROW_START : CUSTOM_COLOSSEUM_SETUP_ROW_PARTY;
                MaybeAutoOpenPartyFaqOnFirstSetup();
            }
            else if (sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_SHOP)
            {
                CustomItemUi_InitShop(CUSTOM_ITEM_UI_SHOP_CAT_GENERAL, 0xFFu, FALSE, FALSE);
                sUiState.inItemShop = TRUE;
                PlaySE(SE_SELECT);
                CustomItemUi_Publish();
                sUiState.dirty = FALSE;
                return TRUE;
            }
            SetStatusText("");
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
            return TRUE;
        }
        if (gbaNewKeys & R_BUTTON)
        {
            sUiState.activeTab = (u8)((sUiState.activeTab + 1u) % CUSTOM_MGBA_COLOSSEUM_TAB_COUNT);
            if (sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_SETUP)
            {
                sUiState.setupCursor = sUiState.entryValid ? CUSTOM_COLOSSEUM_SETUP_ROW_START : CUSTOM_COLOSSEUM_SETUP_ROW_PARTY;
                MaybeAutoOpenPartyFaqOnFirstSetup();
            }
            else if (sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_SHOP)
            {
                CustomItemUi_InitShop(CUSTOM_ITEM_UI_SHOP_CAT_GENERAL, 0xFFu, FALSE, FALSE);
                sUiState.inItemShop = TRUE;
                PlaySE(SE_SELECT);
                CustomItemUi_Publish();
                sUiState.dirty = FALSE;
                return TRUE;
            }
            SetStatusText("");
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
            return TRUE;
        }
    }

    switch (sUiState.activeTab)
    {
    case CUSTOM_MGBA_COLOSSEUM_TAB_CUPS:
        if (newVkeys & CUSTOM_MGBA_VKEY_Y)
        {
            OpenPartyPickerOverlay();
            return TRUE;
        }
        if (newVkeys & CUSTOM_MGBA_VKEY_X)
        {
            if (!OpenInlineSummaryInspect(FALSE))
            {
                SetStatusText("詳細を確認できるポケモンがいません");
                PlaySE(SE_FAILURE);
                sUiState.dirty = TRUE;
            }
            return TRUE;
        }
        if (gbaNewKeys & DPAD_UP)
        {
            sUiState.selectedCup = (u8)((sUiState.selectedCup + CUSTOM_COLOSSEUM_COUNT - 1u) % CUSTOM_COLOSSEUM_COUNT);
            if (!CustomColosseum_IsRankUnlocked((enum CustomColosseumId)sUiState.selectedCup, (enum CustomColosseumRank)sUiState.selectedRank))
                sUiState.selectedRank = CUSTOM_COLOSSEUM_RANK_STANDARD;
            if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL
             && !CustomColosseum_IsRentalEligibleForCup(sUiState.entryIndex, (enum CustomColosseumId)sUiState.selectedCup))
                sUiState.entryIndex = FindFirstEligibleRental((enum CustomColosseumId)sUiState.selectedCup);
            SyncCauldronToCupAndFormat(TRUE);
            RefreshLobbyPreviewAndEligibility();
            SetStatusText("");
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & DPAD_DOWN)
        {
            sUiState.selectedCup = (u8)((sUiState.selectedCup + 1u) % CUSTOM_COLOSSEUM_COUNT);
            if (!CustomColosseum_IsRankUnlocked((enum CustomColosseumId)sUiState.selectedCup, (enum CustomColosseumRank)sUiState.selectedRank))
                sUiState.selectedRank = CUSTOM_COLOSSEUM_RANK_STANDARD;
            if (sUiState.entrySource == CUSTOM_COLOSSEUM_ENTRY_RENTAL
             && !CustomColosseum_IsRentalEligibleForCup(sUiState.entryIndex, (enum CustomColosseumId)sUiState.selectedCup))
                sUiState.entryIndex = FindFirstEligibleRental((enum CustomColosseumId)sUiState.selectedCup);
            SyncCauldronToCupAndFormat(TRUE);
            RefreshLobbyPreviewAndEligibility();
            SetStatusText("");
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT))
        {
            sUiState.selectedFormat ^= 1u;
            SyncCauldronToCupAndFormat(FALSE);
            RefreshLobbyPreviewAndEligibility();
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & A_BUTTON)
        {
            if (!CustomColosseum_IsCupUnlocked((enum CustomColosseumId)sUiState.selectedCup))
            {
                SetStatusText(DescribeColosseumError(CUSTOM_COLOSSEUM_ERR_LOCKED_CUP, NULL));
                PlaySE(SE_FAILURE);
            }
            else
            {
                sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_SETUP;
                RefreshLobbyPreviewAndEligibility();
                sUiState.setupCursor = sUiState.entryValid
                    ? CUSTOM_COLOSSEUM_SETUP_ROW_START
                    : CUSTOM_COLOSSEUM_SETUP_ROW_PARTY;
                MaybeAutoOpenPartyFaqOnFirstSetup();
                SetStatusText(sUiState.entryValid
                    ? "ルール・パーティを確認して挑戦開始（Yで一覧 / Xで詳細）"
                    : "参加パーティを選んでください（Aで一覧・詳細確認）");
                PlaySE(SE_SELECT);
            }
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & START_BUTTON)
        {
            RequestStartSelectedCup();
        }
        else if (gbaNewKeys & B_BUTTON)
        {
            sUiState.active = FALSE;
            CustomMgbaExt_HideOverlay();
            PlaySE(SE_PC_OFF);
            return FALSE;
        }
        break;

    case CUSTOM_MGBA_COLOSSEUM_TAB_SETUP:
        if (newVkeys & CUSTOM_MGBA_VKEY_Y)
        {
            OpenPartyPickerOverlay();
            return TRUE;
        }
        if (newVkeys & CUSTOM_MGBA_VKEY_X)
        {
            if (!OpenInlineSummaryInspect(FALSE))
            {
                SetStatusText("詳細を確認できるポケモンがいません");
                PlaySE(SE_FAILURE);
                sUiState.dirty = TRUE;
            }
            return TRUE;
        }
        if (gbaNewKeys & DPAD_UP)
        {
            sUiState.setupCursor = (u8)((sUiState.setupCursor + CUSTOM_COLOSSEUM_SETUP_ROW_COUNT - 1u) % CUSTOM_COLOSSEUM_SETUP_ROW_COUNT);
            sUiState.intensityConfirmed = FALSE;
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & DPAD_DOWN)
        {
            sUiState.setupCursor = (u8)((sUiState.setupCursor + 1u) % CUSTOM_COLOSSEUM_SETUP_ROW_COUNT);
            sUiState.intensityConfirmed = FALSE;
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT))
        {
            s8 delta = (gbaNewKeys & DPAD_RIGHT) ? 1 : -1;

            switch (sUiState.setupCursor)
            {
            case CUSTOM_COLOSSEUM_SETUP_ROW_FORMAT:
                sUiState.selectedFormat ^= 1u;
                SetStatusText("");
                PlaySE(SE_SELECT);
                break;
            case CUSTOM_COLOSSEUM_SETUP_ROW_RANK:
                sUiState.selectedRank ^= 1u;
                if (sUiState.selectedRank == CUSTOM_COLOSSEUM_RANK_MASTER
                 && !CustomColosseum_IsRankUnlocked((enum CustomColosseumId)sUiState.selectedCup, CUSTOM_COLOSSEUM_RANK_MASTER))
                    SetStatusText(DescribeColosseumError(CUSTOM_COLOSSEUM_ERR_LOCKED_RANK, NULL));
                else
                    SetStatusText("");
                PlaySE(SE_SELECT);
                break;
            case CUSTOM_COLOSSEUM_SETUP_ROW_SHEET:
                sUiState.selectedSheetMode = (u8)((sUiState.selectedSheetMode + CUSTOM_COLOSSEUM_SHEET_COUNT + delta) % CUSTOM_COLOSSEUM_SHEET_COUNT);
                if (sUiState.selectedSheetMode == CUSTOM_COLOSSEUM_SHEET_OPEN)
                    SetStatusText("オープン: 能力配分以外（道具/技/特性/性格/テラス/PAS）を公開");
                else if (sUiState.selectedSheetMode == CUSTOM_COLOSSEUM_SHEET_CLOSED)
                    SetStatusText("クローズド: 国内基準（持ち物・技・特性・テラス非公開）");
                else
                    SetStatusText("ハイブリッド: 道中クローズド → リーダー戦のみオープン");
                PlaySE(SE_SELECT);
                break;
            case CUSTOM_COLOSSEUM_SETUP_ROW_MATCH:
                sUiState.selectedMatchFormat = (u8)((sUiState.selectedMatchFormat + CUSTOM_COLOSSEUM_MATCH_COUNT + delta) % CUSTOM_COLOSSEUM_MATCH_COUNT);
                if (sUiState.selectedMatchFormat == CUSTOM_COLOSSEUM_MATCH_LEADER_BO3)
                    SetStatusText("リーダーBO3: 第1〜6戦BO1 / リーダー戦のみ2勝先取");
                else if (sUiState.selectedMatchFormat == CUSTOM_COLOSSEUM_MATCH_BO1)
                    SetStatusText("全戦BO1: 全7戦1本勝負（テンポ最優先）");
                else
                    SetStatusText("全戦BO3: 4連戦短縮（道中3戦＋リーダー、全戦2勝先取）");
                PlaySE(SE_SELECT);
                break;
            case CUSTOM_COLOSSEUM_SETUP_ROW_PARTY:
                if (CycleEligibleEntryForCurrentCup(delta))
                {
                    SetStatusText("出撃可能なパーティを切り替えました（Aで一覧比較・Xで詳細）");
                    PlaySE(SE_SELECT);
                }
                else
                {
                    SetStatusText("切り替え可能なパーティがありません");
                    PlaySE(SE_FAILURE);
                }
                break;
            case CUSTOM_COLOSSEUM_SETUP_ROW_CAULDRON:
            {
                u8 maxUnlocked = CustomColosseum_GetMaxUnlockedIntensityStep(
                    (enum CustomColosseumId)sUiState.selectedCup,
                    (enum CustomColosseumFormat)sUiState.selectedFormat);
                u8 span = (u8)(maxUnlocked + 1u);

                sUiState.cauldronLevel = (u8)((sUiState.cauldronLevel + span + delta) % span);
                sUiState.intensityConfirmed = FALSE;
                sUiState.cauldronSpilled = FALSE;
                sUiState.cauldronSpilledFrom = CUSTOM_COLOSSEUM_CAULDRON_NONE;
                SetIntensityStatusText(sUiState.cauldronLevel, maxUnlocked, FALSE);
                PlaySE(SE_SELECT);
                break;
            }
            default:
                break;
            }
            if (sUiState.setupCursor == CUSTOM_COLOSSEUM_SETUP_ROW_FORMAT)
                SyncCauldronToCupAndFormat(FALSE);
            RefreshLobbyPreviewAndEligibility();
            sUiState.dirty = TRUE;
        }
        else if ((gbaNewKeys & START_BUTTON)
              || ((gbaNewKeys & A_BUTTON) && sUiState.setupCursor == CUSTOM_COLOSSEUM_SETUP_ROW_START))
        {
            // Direct single-press start (0% intensity opens explicit zero-reward confirmation modal).
            RequestStartSelectedCup();
        }
        else if (gbaNewKeys & A_BUTTON)
        {
            // Apply contextual [A] action on each config row instead of jumping to Start.
            switch (sUiState.setupCursor)
            {
            case CUSTOM_COLOSSEUM_SETUP_ROW_FORMAT:
                sUiState.selectedFormat ^= 1u;
                SyncCauldronToCupAndFormat(FALSE);
                SetStatusText("");
                PlaySE(SE_SELECT);
                RefreshLobbyPreviewAndEligibility();
                sUiState.dirty = TRUE;
                break;
            case CUSTOM_COLOSSEUM_SETUP_ROW_RANK:
                sUiState.selectedRank ^= 1u;
                sUiState.intensityConfirmed = FALSE;
                if (sUiState.selectedRank == CUSTOM_COLOSSEUM_RANK_MASTER
                 && !CustomColosseum_IsRankUnlocked((enum CustomColosseumId)sUiState.selectedCup, CUSTOM_COLOSSEUM_RANK_MASTER))
                    SetStatusText(DescribeColosseumError(CUSTOM_COLOSSEUM_ERR_LOCKED_RANK, NULL));
                else
                    SetStatusText("");
                PlaySE(SE_SELECT);
                RefreshLobbyPreviewAndEligibility();
                sUiState.dirty = TRUE;
                break;
            case CUSTOM_COLOSSEUM_SETUP_ROW_SHEET:
                sUiState.selectedSheetMode = (u8)((sUiState.selectedSheetMode + 1u) % CUSTOM_COLOSSEUM_SHEET_COUNT);
                sUiState.intensityConfirmed = FALSE;
                if (sUiState.selectedSheetMode == CUSTOM_COLOSSEUM_SHEET_OPEN)
                    SetStatusText("オープン: 能力配分以外（道具/技/特性/性格/テラス/PAS）を公開");
                else if (sUiState.selectedSheetMode == CUSTOM_COLOSSEUM_SHEET_CLOSED)
                    SetStatusText("クローズド: 国内基準（持ち物・技・特性・テラス非公開）");
                else
                    SetStatusText("ハイブリッド: 道中クローズド → リーダー戦のみオープン");
                PlaySE(SE_SELECT);
                RefreshLobbyPreviewAndEligibility();
                sUiState.dirty = TRUE;
                break;
            case CUSTOM_COLOSSEUM_SETUP_ROW_MATCH:
                sUiState.selectedMatchFormat = (u8)((sUiState.selectedMatchFormat + 1u) % CUSTOM_COLOSSEUM_MATCH_COUNT);
                sUiState.intensityConfirmed = FALSE;
                if (sUiState.selectedMatchFormat == CUSTOM_COLOSSEUM_MATCH_LEADER_BO3)
                    SetStatusText("リーダーBO3: 第1〜6戦BO1 / リーダー戦のみ2勝先取");
                else if (sUiState.selectedMatchFormat == CUSTOM_COLOSSEUM_MATCH_BO1)
                    SetStatusText("全戦BO1: 全7戦1本勝負（テンポ最優先）");
                else
                    SetStatusText("全戦BO3: 4連戦短縮（道中3戦＋リーダー、全戦2勝先取）");
                PlaySE(SE_SELECT);
                RefreshLobbyPreviewAndEligibility();
                sUiState.dirty = TRUE;
                break;
            case CUSTOM_COLOSSEUM_SETUP_ROW_PARTY:
                sUiState.intensityConfirmed = FALSE;
                OpenPartyPickerOverlay();
                return TRUE;
            case CUSTOM_COLOSSEUM_SETUP_ROW_CAULDRON:
            {
                u8 maxUnlocked = CustomColosseum_GetMaxUnlockedIntensityStep(
                    (enum CustomColosseumId)sUiState.selectedCup,
                    (enum CustomColosseumFormat)sUiState.selectedFormat);
                u8 span = (u8)(maxUnlocked + 1u);

                sUiState.cauldronLevel = (u8)((sUiState.cauldronLevel + 1u) % span);
                sUiState.intensityConfirmed = FALSE;
                sUiState.cauldronSpilled = FALSE;
                sUiState.cauldronSpilledFrom = CUSTOM_COLOSSEUM_CAULDRON_NONE;
                SetIntensityStatusText(sUiState.cauldronLevel, maxUnlocked, FALSE);
                PlaySE(SE_SELECT);
                RefreshLobbyPreviewAndEligibility();
                sUiState.dirty = TRUE;
                break;
            }
            default:
                break;
            }
        }
        else if (gbaNewKeys & B_BUTTON)
        {
            if (sUiState.intensityConfirmed)
            {
                u8 maxUnlocked = CustomColosseum_GetMaxUnlockedIntensityStep(
                    (enum CustomColosseumId)sUiState.selectedCup,
                    (enum CustomColosseumFormat)sUiState.selectedFormat);

                sUiState.intensityConfirmed = FALSE;
                SetIntensityStatusText(sUiState.cauldronLevel, maxUnlocked, FALSE);
                PlaySE(SE_PC_OFF);
                sUiState.dirty = TRUE;
            }
            else
            {
                sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
                SetStatusText("");
                PlaySE(SE_PC_OFF);
                sUiState.dirty = TRUE;
            }
        }
        break;

    case CUSTOM_MGBA_COLOSSEUM_TAB_SHOP:
        if (gbaNewKeys & DPAD_UP)
        {
            sUiState.shopCursor = (u8)((sUiState.shopCursor + CUSTOM_COLOSSEUM_SHOP_COUNT - 1u) % CUSTOM_COLOSSEUM_SHOP_COUNT);
            SetStatusText("");
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & DPAD_DOWN)
        {
            sUiState.shopCursor = (u8)((sUiState.shopCursor + 1u) % CUSTOM_COLOSSEUM_SHOP_COUNT);
            SetStatusText("");
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & A_BUTTON)
        {
            enum CustomColosseumResult res = CustomColosseum_PurchaseShopItem(sUiState.shopCursor);
            if (res == CUSTOM_COLOSSEUM_OK)
            {
                RefreshLobbyPreviewAndEligibility();
                SetStatusText("BP交換が完了しました！");
                PlaySE(SE_SHOP);
            }
            else
            {
                if (res == CUSTOM_COLOSSEUM_ERR_LOCKED_SHOP)
                    SetStatusText(DescribeLockedShopGate(sUiState.shopCursor));
                else
                    SetStatusText(DescribeColosseumError(res, NULL));
                PlaySE(SE_FAILURE);
            }
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & B_BUTTON)
        {
            if (sUiState.shopReturnToPicker)
            {
                // Return directly to HPTJ Party Picker on the focused rental with refreshed unlock state.
                sUiState.shopReturnToPicker = FALSE;
                sUiState.activeTab = sUiState.shopReturnTab;
                RefreshLobbyPreviewAndEligibility();
                CustomPartyPickerUi_ResumeFromShop();
                sUiState.inPartyPicker = TRUE;
                sUiState.dirty = FALSE;
                CustomPartyPickerUi_Publish();
                PlaySE(SE_PC_OFF);
                return TRUE;
            }
            if (sUiState.standaloneTabMode)
            {
                // Exit directly back to the caller (Home Hub Prep -> BP Shop or PoketopiaLobby counter).
                sUiState.active = FALSE;
                CustomMgbaExt_HideOverlay();
                PlaySE(SE_PC_OFF);
                return FALSE;
            }
            sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
            SetStatusText("");
            PlaySE(SE_PC_OFF);
            sUiState.dirty = TRUE;
        }
        break;

    case CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS:
    default:
        if (gbaNewKeys & DPAD_UP)
        {
            sUiState.selectedCup = (u8)((sUiState.selectedCup + CUSTOM_COLOSSEUM_COUNT - 1u) % CUSTOM_COLOSSEUM_COUNT);
            RefreshLobbyPreviewAndEligibility();
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & DPAD_DOWN)
        {
            sUiState.selectedCup = (u8)((sUiState.selectedCup + 1u) % CUSTOM_COLOSSEUM_COUNT);
            RefreshLobbyPreviewAndEligibility();
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT))
        {
            // Cycle Records filter across All (0xFF) and all 9 (sheetMode x matchFormat) combinations.
            s8 delta = (gbaNewKeys & DPAD_RIGHT) ? 1 : -1;
            u8 curIdx = (sUiState.recordFilterCombo == CUSTOM_COLOSSEUM_RECORD_COMBO_ALL)
                ? 0u
                : (u8)(sUiState.recordFilterCombo + 1u);
            u8 totalChoices = (u8)(CUSTOM_COLOSSEUM_MODE_COMBO_COUNT + 1u);
            u8 nextIdx = (u8)((curIdx + totalChoices + delta) % totalChoices);

            sUiState.recordFilterCombo = (nextIdx == 0u)
                ? CUSTOM_COLOSSEUM_RECORD_COMBO_ALL
                : (u8)(nextIdx - 1u);
            CustomColosseum_SetLastRecordCombo(sUiState.recordFilterCombo);
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & B_BUTTON)
        {
            if (sUiState.standaloneTabMode)
            {
                // Exit directly back to the caller (Home Hub Other -> Records or PoketopiaLobby counter).
                sUiState.active = FALSE;
                CustomMgbaExt_HideOverlay();
                PlaySE(SE_PC_OFF);
                return FALSE;
            }
            sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
            SetStatusText("");
            PlaySE(SE_PC_OFF);
            sUiState.dirty = TRUE;
        }
        break;
    }

    return TRUE;
}

/*
 * Spills Fiend's Cauldron down 2 steps (-50%, floor 0%) in UI state upon
 * finalized defeat so retries start from a more approachable intensity without
 * reducing persistent unlocked tiers.
 */
static void ApplyUiDefeatCauldronSpill(const struct CustomColosseumRunState *run)
{
    u8 attemptedStep;
    u8 spilledStep;

    if (run == NULL)
        return;

    attemptedStep = run->cauldronLevel;
    spilledStep = CustomColosseum_ComputeSpilledIntensityStep(attemptedStep);
    sUiState.cauldronLevel = spilledStep;
    sUiState.cauldronSpilled = (spilledStep < attemptedStep) ? TRUE : FALSE;
    sUiState.cauldronSpilledFrom = (spilledStep < attemptedStep)
        ? attemptedStep
        : CUSTOM_COLOSSEUM_CAULDRON_NONE;
    sUiState.intensityConfirmed = FALSE;
}

/*
 * Finalizes a pending first-defeat state when the player declines the mid-run
 * retry, recording clawback metadata and spilling Fiend's Cauldron down 2 steps.
 */
static void FinalizeUiPendingMidRunDefeat(void)
{
    const struct CustomColosseumRunState *run;
    bool32 hadCauldronBonusBefore;

    if (!CustomColosseum_IsMidRunRetryPending())
        return;

    run = CustomColosseum_GetRunState();
    hadCauldronBonusBefore = (run->cauldronLevel > CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL)
        && (run->bpEarnedInRun > run->baseBpEarnedInRun || run->moneyEarnedInRun > run->baseMoneyEarnedInRun);

    CustomColosseum_FinalizePendingDefeat();
    sUiState.lastRunClawedBackCauldron = hadCauldronBonusBefore ? TRUE : FALSE;
    ApplyUiDefeatCauldronSpill(CustomColosseum_GetRunState());
}

static void EnterResultAfterVoluntaryRetire(void)
{
    const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
    bool32 wasPostLossRetry = (run->midRunRetryPending || run->activeBattleIsRetry) ? TRUE : FALSE;
    bool32 hadCauldronBonusBefore = (run->cauldronLevel > CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL)
        && (run->bpEarnedInRun > run->baseBpEarnedInRun || run->moneyEarnedInRun > run->baseMoneyEarnedInRun);

    CustomColosseum_RetireRun();
    run = CustomColosseum_GetRunState();
    sUiState.pendingBattlePreview = FALSE;
    sUiState.pendingDirectBattle = FALSE;
    sUiState.inTeamPreview = FALSE;
    sUiState.retireConfirm = FALSE;
    sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_READY;
    sUiState.intermissionSubCursor = 0;
    sUiState.tradeOppPickedSlot = CUSTOM_COLOSSEUM_NEON_SLOT_NONE;
    sUiState.lastRunClawedBackCauldron = (wasPostLossRetry && hadCauldronBonusBefore) ? TRUE : FALSE;
    if (wasPostLossRetry)
        ApplyUiDefeatCauldronSpill(run);
    sUiState.newlyUnlockedMask = 0;
    sUiState.bonusMoneyAwarded = 0;
    sUiState.bonusBpAwarded = 0;

    FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, run->playerRoster, run->playerRosterCount);
    sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_RESULT;
    sUiState.resultActionCount = 4u;
    sUiState.resultActionCursor = 0u;
    sUiState.resultFlags = CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTO_TEAM
                         | (sUiState.fromHomeHub ? CUSTOM_MGBA_COLOSSEUM_RESFLAG_BOX_JUMP : 0u);
    if (CustomSave_IsAutosaveEnabled())
    {
        sUiState.pendingPostRunAutosave = TRUE;
        sUiState.resultFlags |= CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVING;
    }
    if (wasPostLossRetry)
        SetStatusText("再挑戦を取りやめ敗北確定しました（釜 -50%・基本報酬保持）");
    else if (run->cauldronLevel > CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL)
        SetStatusText("途中撤退しました（釜倍率込みのBP・賞金をすべて持ち帰り！）");
    else
        SetStatusText("リタイアしました（獲得済みBP・賞金はすべて持ち帰り！）");
    SyncColosseumUiBgm(FALSE);
    sUiState.dirty = TRUE;
}

static bool32 StepIntermissionInput(u16 gbaNewKeys, u16 newVkeys)
{
    const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
    enum CustomColosseumSpecialRule specialRule = CustomColosseum_GetSpecialRule((enum CustomColosseumId)run->colosseumId);

    // Opening Exhibition Intro: [A] launches 3v3 immediately; [START]/[X]/[B] skips to Home.
    if (sUiState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
    {
        if (gbaNewKeys & A_BUTTON)
        {
            sUiState.pendingDirectBattle = TRUE;
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if ((gbaNewKeys & (START_BUTTON | B_BUTTON)) || (newVkeys & CUSTOM_MGBA_VKEY_X))
        {
            CustomColosseum_AbortRun();
            CustomHome_NotifyOpeningComplete(FALSE, "導入戦をスキップ！コロシアムへ挑戦しよう");
            sUiState.specialBattleKind = CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE;
            sUiState.active = FALSE;
            if (!sUiState.fromHomeHub)
                CustomMgbaExt_HideOverlay();
            PlaySE(SE_PC_OFF);
            return FALSE;
        }
        return TRUE;
    }

    // Sub-mode 1: Survival Colosseum 3-option Supply Menu ([Y]).
    if (sUiState.intermissionSubMode == CUSTOM_MGBA_COLOSSEUM_SUB_SURVIVAL_SUPPLY)
    {
        if (gbaNewKeys & DPAD_UP)
        {
            sUiState.intermissionSubCursor = (u8)((sUiState.intermissionSubCursor + CUSTOM_COLOSSEUM_SUPPLY_COUNT - 1u)
                                                  % CUSTOM_COLOSSEUM_SUPPLY_COUNT);
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & DPAD_DOWN)
        {
            sUiState.intermissionSubCursor = (u8)((sUiState.intermissionSubCursor + 1u)
                                                  % CUSTOM_COLOSSEUM_SUPPLY_COUNT);
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & A_BUTTON)
        {
            enum CustomColosseumResult res = CustomColosseum_ApplySurvivalSupply(
                (enum CustomColosseumSupplyKind)sUiState.intermissionSubCursor,
                0xFFu);
            if (res == CUSTOM_COLOSSEUM_OK)
            {
                FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, run->playerRoster, run->playerRosterCount);
                sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_READY;
                SetStatusText("補給を実行しました！ Aボタンで次の試合へ");
                PlaySE(SE_USE_ITEM);
            }
            else
            {
                SetStatusText("その補給の対象ポケモンがいません（回数は未消費）");
                PlaySE(SE_FAILURE);
            }
            sUiState.dirty = TRUE;
        }
        else if ((gbaNewKeys & B_BUTTON) || (newVkeys & CUSTOM_MGBA_VKEY_Y))
        {
            sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_READY;
            SetStatusText("補給メニューを閉じました");
            PlaySE(SE_PC_OFF);
            sUiState.dirty = TRUE;
        }
        return TRUE;
    }

    // Sub-mode 2: Neon Colosseum Trade Step 1 (pick 1 of 6 defeated opponent mons).
    if (sUiState.intermissionSubMode == CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_OPP)
    {
        if (gbaNewKeys & (DPAD_LEFT | DPAD_UP))
        {
            sUiState.intermissionSubCursor = (u8)((sUiState.intermissionSubCursor + PARTY_SIZE - 1u) % PARTY_SIZE);
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & (DPAD_RIGHT | DPAD_DOWN))
        {
            sUiState.intermissionSubCursor = (u8)((sUiState.intermissionSubCursor + 1u) % PARTY_SIZE);
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & A_BUTTON)
        {
            sUiState.tradeOppPickedSlot = sUiState.intermissionSubCursor;
            sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_SELF;
            sUiState.intermissionSubCursor = 0;
            SetStatusText("入れ替える自分のポケモン枠を選んでください（A: 交換 / B: 戻る）");
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if ((gbaNewKeys & B_BUTTON) || (newVkeys & CUSTOM_MGBA_VKEY_Y))
        {
            sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_READY;
            sUiState.tradeOppPickedSlot = CUSTOM_COLOSSEUM_NEON_SLOT_NONE;
            SetStatusText("トレードをキャンセルしました");
            PlaySE(SE_PC_OFF);
            sUiState.dirty = TRUE;
        }
        return TRUE;
    }

    // Sub-mode 3: Neon Colosseum Trade Step 2 (pick 1 of playerRoster slots to swap).
    if (sUiState.intermissionSubMode == CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_SELF)
    {
        u8 selfCount = (run->playerRosterCount > 0 && run->playerRosterCount <= PARTY_SIZE)
            ? run->playerRosterCount
            : PARTY_SIZE;

        if (gbaNewKeys & (DPAD_LEFT | DPAD_UP))
        {
            sUiState.intermissionSubCursor = (u8)((sUiState.intermissionSubCursor + selfCount - 1u) % selfCount);
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & (DPAD_RIGHT | DPAD_DOWN))
        {
            sUiState.intermissionSubCursor = (u8)((sUiState.intermissionSubCursor + 1u) % selfCount);
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & A_BUTTON)
        {
            bool32 clearedDupItem = FALSE;
            enum CustomColosseumResult res = CustomColosseum_ExecuteNeonTrade(
                sUiState.tradeOppPickedSlot,
                sUiState.intermissionSubCursor,
                &clearedDupItem);

            if (res == CUSTOM_COLOSSEUM_OK)
            {
                FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, run->playerRoster, run->playerRosterCount);
                sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_READY;
                sUiState.tradeOppPickedSlot = CUSTOM_COLOSSEUM_NEON_SLOT_NONE;
                if (clearedDupItem)
                    SetStatusText("トレード完了！（重複した持ち物を自動解除しました）");
                else
                    SetStatusText("ネオントレード完了！ 新しいポケモンが参加しました");
                PlaySE(SE_USE_ITEM);
            }
            else
            {
                SetStatusText("同種ポケモンがいるためその枠とは交換できません");
                PlaySE(SE_FAILURE);
            }
            sUiState.dirty = TRUE;
        }
        else if (gbaNewKeys & B_BUTTON)
        {
            sUiState.intermissionSubCursor = (sUiState.tradeOppPickedSlot < PARTY_SIZE) ? sUiState.tradeOppPickedSlot : 0u;
            sUiState.tradeOppPickedSlot = CUSTOM_COLOSSEUM_NEON_SLOT_NONE;
            sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_OPP;
            SetStatusText("獲得したい相手のポケモンを選び直してください");
            PlaySE(SE_PC_OFF);
            sUiState.dirty = TRUE;
        }
        else if (newVkeys & CUSTOM_MGBA_VKEY_Y)
        {
            sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_READY;
            sUiState.tradeOppPickedSlot = CUSTOM_COLOSSEUM_NEON_SLOT_NONE;
            SetStatusText("トレードをキャンセルしました");
            PlaySE(SE_PC_OFF);
            sUiState.dirty = TRUE;
        }
        return TRUE;
    }

    if (sUiState.retireConfirm)
    {
        // Second B confirms voluntary retire (keeps 100% of Cauldron-boosted rewards); A cancels.
        if (gbaNewKeys & B_BUTTON)
        {
            EnterResultAfterVoluntaryRetire();
            PlaySE(SE_PC_OFF);
            return TRUE;
        }
        if (gbaNewKeys & (A_BUTTON | START_BUTTON))
        {
            sUiState.retireConfirm = FALSE;
            SetStatusText("リタイアを取り消しました。Aボタンで選出画面へ");
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
            return TRUE;
        }
        return TRUE;
    }

    // [X] shortcut in Intermission: inspect active run roster via inline HPTI Summary.
    if (newVkeys & CUSTOM_MGBA_VKEY_X)
    {
        if (!OpenInlineSummaryInspect(FALSE))
        {
            SetStatusText("詳細を確認できるポケモンがいません");
            PlaySE(SE_FAILURE);
            sUiState.dirty = TRUE;
        }
        return TRUE;
    }

    // [Y] shortcut in Intermission: Survival Supply or Neon 1-for-1 Trade.
    if (newVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        if (specialRule == CUSTOM_COLOSSEUM_RULE_SURVIVAL)
        {
            if (run->survivalHealsLeft > 0)
            {
                sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_SURVIVAL_SUPPLY;
                sUiState.intermissionSubCursor = 0;
                SetStatusText("補給メニュー：回復項目を選んでください（A: 実行 / B: 戻る）");
                PlaySE(SE_SELECT);
            }
            else
            {
                SetStatusText("この挑戦の補給回数（2回）を使い切りました");
                PlaySE(SE_FAILURE);
            }
            sUiState.dirty = TRUE;
            return TRUE;
        }
        if (specialRule == CUSTOM_COLOSSEUM_RULE_NEON_TRADE)
        {
            if (run->neonTradeAvailable && !run->neonTradeDoneThisRound)
            {
                sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_OPP;
                sUiState.intermissionSubCursor = 0;
                sUiState.tradeOppPickedSlot = CUSTOM_COLOSSEUM_NEON_SLOT_NONE;
                SetStatusText("ネオントレード：直前に倒した相手から1体選んでください");
                PlaySE(SE_SELECT);
            }
            else if (run->neonTradeDoneThisRound)
            {
                SetStatusText("この勝利後のトレードは完了済みです");
                PlaySE(SE_FAILURE);
            }
            else
            {
                SetStatusText("1勝すると相手のポケモンと1体交換できます");
                PlaySE(SE_FAILURE);
            }
            sUiState.dirty = TRUE;
            return TRUE;
        }
    }

    if (gbaNewKeys & (A_BUTTON | START_BUTTON))
    {
        if (specialRule == CUSTOM_COLOSSEUM_RULE_SURVIVAL && CustomColosseum_GetSurvivalAliveCount() == 0)
        {
            SetStatusText("戦闘可能なポケモンがいません（Yで蘇生するかBで撤退）");
            PlaySE(SE_FAILURE);
            sUiState.dirty = TRUE;
            return TRUE;
        }
        sUiState.pendingBattlePreview = TRUE;
        PlaySE(SE_SELECT);
        return TRUE;
    }

    if (gbaNewKeys & B_BUTTON)
    {
        sUiState.retireConfirm = TRUE;
        if (run->cauldronLevel > 0)
            SetStatusText("途中撤退しますか？ 釜倍率込みで持ち帰れます（B: 確定 / A: 戻る）");
        else
            SetStatusText("本当に挑戦をリタイアしますか？（B: 確定 / A: 戻る）");
        PlaySE(SE_SELECT);
        sUiState.dirty = TRUE;
    }

    return TRUE;
}

static bool32 StepResultInput(u16 gbaNewKeys)
{
    // Opening Exhibition Result handling (win -> Home; loss -> 2-option Retry or Home+bonus).
    if (sUiState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
    {
        if (sUiState.resultActionCount == 2u)
        {
            if (gbaNewKeys & (DPAD_LEFT | DPAD_RIGHT | DPAD_UP | DPAD_DOWN))
            {
                sUiState.resultActionCursor ^= 1u;
                PlaySE(SE_SELECT);
                sUiState.dirty = TRUE;
                return TRUE;
            }
            if (gbaNewKeys & B_BUTTON)
            {
                sUiState.resultActionCursor = 1u;
                gbaNewKeys |= A_BUTTON;
            }
            if (gbaNewKeys & (A_BUTTON | START_BUTTON))
            {
                if (sUiState.resultActionCursor == 0u)
                {
                    // Option 0: 1-second immediate retry of the 3v3 Opening Exhibition!
                    if (CustomColosseum_StartOpeningExhibition() == CUSTOM_COLOSSEUM_OK)
                    {
                        const struct CustomColosseumOpponentDef *opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
                        SyncIntermissionPreviewFromRun(opp);
                        sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION;
                        sUiState.resultActionCount = 0;
                        sUiState.resultActionCursor = 0;
                        sUiState.pendingDirectBattle = TRUE;
                        PlaySE(SE_SELECT);
                        return TRUE;
                    }
                }
                // Option 1: Grant participation bonus (+1000 yen / +5 BP) and enter Stage 1 Home!
                CustomEconomy_AddMoney(CUSTOM_HOME_OPENING_LOSE_MONEY);
                CustomColosseum_AddBp(CUSTOM_HOME_OPENING_LOSE_BP);
                CustomHome_NotifyOpeningComplete(TRUE, "参加報酬 +¥1,000 / +5BP 獲得！ホームへ");
                sUiState.specialBattleKind = CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE;
                sUiState.resultActionCount = 0;
                sUiState.active = FALSE;
                if (!sUiState.fromHomeHub)
                    CustomMgbaExt_HideOverlay();
                PlaySE(SE_SELECT);
                return FALSE;
            }
            return TRUE;
        }

        // Opening Win Result: any confirm key advances cleanly into Stage 1 Home Hub.
        if (gbaNewKeys & (A_BUTTON | B_BUTTON | START_BUTTON))
        {
            sUiState.specialBattleKind = CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE;
            sUiState.resultActionCount = 0;
            sUiState.active = FALSE;
            if (!sUiState.fromHomeHub)
                CustomMgbaExt_HideOverlay();
            PlaySE(SE_SELECT);
            return FALSE;
        }
        return TRUE;
    }

    // Standard Colosseum Defeat / Forfeit: 4-option Fast Retry Action Bar (1-3s loop).
    if (sUiState.resultActionCount == 4u)
    {
        if (gbaNewKeys & (DPAD_LEFT | DPAD_UP))
        {
            sUiState.resultActionCursor = (u8)((sUiState.resultActionCursor + 3u) % 4u);
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
            return TRUE;
        }
        if (gbaNewKeys & (DPAD_RIGHT | DPAD_DOWN))
        {
            sUiState.resultActionCursor = (u8)((sUiState.resultActionCursor + 1u) % 4u);
            PlaySE(SE_SELECT);
            sUiState.dirty = TRUE;
            return TRUE;
        }
        if (gbaNewKeys & B_BUTTON)
        {
            bool32 wasMidRunRetry = ((sUiState.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_MIDRUN_RETRY) != 0u);

            if (wasMidRunRetry)
            {
                FinalizeUiPendingMidRunDefeat();
                if (CustomSave_IsAutosaveEnabled())
                    sUiState.pendingPostRunAutosave = TRUE;
            }
            sUiState.resultActionCount = 0;
            sUiState.resultActionCursor = 0;
            sUiState.resultFlags = 0;
            sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY;
            sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
            sUiState.newlyUnlockedMask = 0;
            RefreshLobbyPreviewAndEligibility();
            SetStatusText("挑戦するコロシアムを選んでください");
            PlaySE(SE_PC_OFF);
            SyncColosseumUiBgm(FALSE);
            sUiState.dirty = TRUE;
            return TRUE;
        }
        if (gbaNewKeys & (A_BUTTON | START_BUTTON))
        {
            u8 act = sUiState.resultActionCursor;
            bool32 isMidRunRetry = ((sUiState.resultFlags & CUSTOM_MGBA_COLOSSEUM_RESFLAG_MIDRUN_RETRY) != 0u);

            sUiState.resultActionCount = 0;
            sUiState.resultActionCursor = 0;
            sUiState.resultFlags = 0;
            if (isMidRunRetry)
            {
                if (act == 0u)
                {
                    // [0] Mid-run same-battle retry (1 chance per run, 0.5x win reward, Cauldron preserved).
                    if (CustomColosseum_AcceptMidRunRetry() == CUSTOM_COLOSSEUM_OK)
                    {
                        const struct CustomColosseumOpponentDef *sameOpp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
                        SyncIntermissionPreviewFromRun(sameOpp);
                        sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION;
                        SetStatusText("再挑戦（残0回）！ 同じ相手にもう一度挑めます（報酬半額）");
                        PlaySE(SE_SELECT);
                        SyncColosseumUiBgm(FALSE);
                        sUiState.dirty = TRUE;
                        return TRUE;
                    }
                    // Fall back safely to finalized defeat if core state rejected retry.
                    FinalizeUiPendingMidRunDefeat();
                }
                if (act == 1u)
                {
                    // [1] Decline mid-run retry: spill Fiend's Cauldron (-50%) and restart from Battle 1/7.
                    FinalizeUiPendingMidRunDefeat();
                    TryStartSelectedCup();
                    return TRUE;
                }
                if (act == 2u)
                {
                    // [2] Decline mid-run retry, spill Cauldron, and jump to HPTD Box Organizer.
                    const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef((enum CustomColosseumId)sUiState.selectedCup);
                    u8 retSource = (cup != NULL && cup->rentalOnly)
                        ? CUSTOM_COLOSSEUM_ENTRY_RENTAL
                        : CUSTOM_COLOSSEUM_ENTRY_PARTY;
                    u8 retIndex = (retSource == CUSTOM_COLOSSEUM_ENTRY_RENTAL) ? sUiState.entryIndex : 0u;

                    FinalizeUiPendingMidRunDefeat();
                    if (sUiState.fromHomeHub)
                    {
                        SaveReturnSelectionForEditJump(retSource, retIndex);
                        sUiState.exitAction = CUSTOM_COLOSSEUM_EXIT_TO_BOX_RETRY;
                        sUiState.active = FALSE;
                        PlaySE(SE_SELECT);
                        return FALSE;
                    }
                    if (CustomSave_IsAutosaveEnabled())
                        sUiState.pendingPostRunAutosave = TRUE;
                    sUiState.entrySource = retSource;
                    sUiState.entryIndex = retIndex;
                    sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY;
                    sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_SETUP;
                    RefreshLobbyPreviewAndEligibility();
                    SetStatusText("チームやルールを変更して再挑戦できます");
                    PlaySE(SE_SELECT);
                    SyncColosseumUiBgm(FALSE);
                    sUiState.dirty = TRUE;
                    return TRUE;
                }
                // [3] Decline mid-run retry, spill Cauldron, and return to Lobby.
                FinalizeUiPendingMidRunDefeat();
                if (CustomSave_IsAutosaveEnabled())
                    sUiState.pendingPostRunAutosave = TRUE;
                sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY;
                sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
                sUiState.newlyUnlockedMask = 0;
                RefreshLobbyPreviewAndEligibility();
                SetStatusText("挑戦するコロシアムを選んでください");
                PlaySE(SE_SELECT);
                SyncColosseumUiBgm(FALSE);
                sUiState.dirty = TRUE;
                return TRUE;
            }
            if (act == 0u)
            {
                // [0] Immediate Rematch with identical Cup / Format / Rank / Entry!
                TryStartSelectedCup();
                return TRUE;
            }
            if (act == 1u)
            {
                // [1] Jump directly into HPTD Box Organizer (or Setup tab outside Home),
                // preserving cup/format/rank/cauldron and selecting the edited Party on return.
                const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef((enum CustomColosseumId)sUiState.selectedCup);
                u8 retSource = (cup != NULL && cup->rentalOnly)
                    ? CUSTOM_COLOSSEUM_ENTRY_RENTAL
                    : CUSTOM_COLOSSEUM_ENTRY_PARTY;
                u8 retIndex = (retSource == CUSTOM_COLOSSEUM_ENTRY_RENTAL) ? sUiState.entryIndex : 0u;
                if (sUiState.fromHomeHub)
                {
                    SaveReturnSelectionForEditJump(retSource, retIndex);
                    sUiState.exitAction = CUSTOM_COLOSSEUM_EXIT_TO_BOX_RETRY;
                    sUiState.active = FALSE;
                    PlaySE(SE_SELECT);
                    return FALSE;
                }
                sUiState.entrySource = retSource;
                sUiState.entryIndex = retIndex;
                sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY;
                sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_SETUP;
                RefreshLobbyPreviewAndEligibility();
                SetStatusText("チームやルールを変更して再挑戦できます");
                PlaySE(SE_SELECT);
                SyncColosseumUiBgm(FALSE);
                sUiState.dirty = TRUE;
                return TRUE;
            }
            if (act == 2u)
            {
                // [2] Auto-Team Rematch (next Rental on Factory, balanced Auto-Party otherwise).
                const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef((enum CustomColosseumId)sUiState.selectedCup);
                if (cup != NULL && cup->rentalOnly)
                {
                    u8 nextR = (u8)((sUiState.entryIndex + 1u) % CUSTOM_COLOSSEUM_RENTAL_COUNT);
                    u8 tries;
                    for (tries = 0; tries < CUSTOM_COLOSSEUM_RENTAL_COUNT; tries++)
                    {
                        u8 cand = (u8)((nextR + tries) % CUSTOM_COLOSSEUM_RENTAL_COUNT);
                        if (CustomColosseum_IsRentalUnlocked(cand)
                         && CustomColosseum_IsRentalEligibleForCup(cand, (enum CustomColosseumId)sUiState.selectedCup))
                        {
                            sUiState.entryIndex = cand;
                            break;
                        }
                    }
                    sUiState.entrySource = CUSTOM_COLOSSEUM_ENTRY_RENTAL;
                }
                else
                {
                    CustomBoxUi_AutoBuildParty(CUSTOM_BOX_ASSIST_AUTO_BALANCED);
                    sUiState.entrySource = CUSTOM_COLOSSEUM_ENTRY_PARTY;
                }
                RefreshLobbyPreviewAndEligibility();
                TryStartSelectedCup();
                return TRUE;
            }
            // [3] Back to Lobby / Home
            sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY;
            sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
            sUiState.newlyUnlockedMask = 0;
            RefreshLobbyPreviewAndEligibility();
            SetStatusText("挑戦するコロシアムを選んでください");
            PlaySE(SE_SELECT);
            SyncColosseumUiBgm(FALSE);
            sUiState.dirty = TRUE;
            return TRUE;
        }
        return TRUE;
    }

    if (gbaNewKeys & (A_BUTTON | B_BUTTON | START_BUTTON))
    {
        sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY;
        sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
        sUiState.newlyUnlockedMask = 0;
        RefreshLobbyPreviewAndEligibility();
        SetStatusText("挑戦するコロシアムを選んでください");
        PlaySE(SE_SELECT);
        SyncColosseumUiBgm(FALSE);
        sUiState.dirty = TRUE;
    }

    return TRUE;
}

bool32 CustomColosseumUi_StepInput(u16 gbaNewKeys, u16 vkeysNow)
{
    u16 newVkeys = (u16)(vkeysNow & ~sUiState.prevVkeys);
    bool32 keepRunning = TRUE;

    sUiState.prevVkeys = vkeysNow;
    if (!sUiState.active)
        return FALSE;

#if CUSTOM_SUMMARY_HD_UI
    // Inline HPTI Summary sub-mode: zero-fade 6-mon inspection returning to HPTJ or HPT7.
    if (sUiState.inSummaryInspect)
    {
        if (gbaNewKeys == 0)
            return TRUE;

        if (!CustomSummaryUi_StepInput(gbaNewKeys))
        {
            sUiState.inSummaryInspect = FALSE;
            if (sUiState.summaryReturnToPicker && sUiState.inPartyPicker)
                CustomPartyPickerUi_Publish();
            else
                CustomColosseumUi_Publish();
            sUiState.summaryReturnToPicker = FALSE;
            sUiState.dirty = FALSE;
        }
        else
        {
            struct CustomMgbaSummaryPacket sumPkt;
            CustomSummaryUi_BuildPacket(&sumPkt);
            CustomMgbaExt_PublishSummaryUi(&sumPkt);
        }
        return TRUE;
    }
#endif

    // HPTM Individual BP Exchange sub-mode (353 battle items + 4 rentals/passes).
    if (sUiState.inItemShop)
    {
        enum CustomItemUiAction act = CustomItemUi_StepInput(gbaNewKeys, newVkeys);

        switch (act)
        {
        case CUSTOM_ITEM_UI_ACTION_PURCHASED:
            RefreshLobbyPreviewAndEligibility();
            CustomItemUi_Publish();
            return TRUE;
        case CUSTOM_ITEM_UI_ACTION_EXIT:
            sUiState.inItemShop = FALSE;
            if (sUiState.shopReturnToPicker)
            {
                sUiState.shopReturnToPicker = FALSE;
                sUiState.activeTab = sUiState.shopReturnTab;
                RefreshLobbyPreviewAndEligibility();
                CustomPartyPickerUi_ResumeFromShop();
                sUiState.inPartyPicker = TRUE;
                sUiState.dirty = FALSE;
                CustomPartyPickerUi_Publish();
                PlaySE(SE_PC_OFF);
                return TRUE;
            }
            if (sUiState.standaloneTabMode)
            {
                sUiState.active = FALSE;
                CustomMgbaExt_HideOverlay();
                PlaySE(SE_PC_OFF);
                return FALSE;
            }
            sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
            RefreshLobbyPreviewAndEligibility();
            SetStatusText("");
            CustomColosseumUi_Publish();
            sUiState.dirty = FALSE;
            PlaySE(SE_PC_OFF);
            return TRUE;
        case CUSTOM_ITEM_UI_ACTION_STAY:
        default:
            if (CustomItemUi_GetState()->dirty)
                CustomItemUi_Publish();
            return TRUE;
        }
    }

    // HPTJ Party Picker sub-mode: 3-category comparison, inspect, and edit/shop jump.
    if (sUiState.inPartyPicker)
    {
        enum CustomPartyPickerAction act = CustomPartyPickerUi_StepInput(gbaNewKeys, newVkeys);
        u8 pickedSrc = 0;
        u8 pickedIdx = 0;
        u8 shopIdx = CUSTOM_PARTY_PICKER_SHOP_NONE;

        CustomPartyPickerUi_GetSelection(&pickedSrc, &pickedIdx, &shopIdx);
        switch (act)
        {
        case CUSTOM_PARTY_PICKER_ACTION_STAY:
            if (CustomPartyPickerUi_GetState()->dirty)
                CustomPartyPickerUi_Publish();
            return TRUE;
        case CUSTOM_PARTY_PICKER_ACTION_INSPECT:
            if (!OpenInlineSummaryInspect(TRUE))
                CustomPartyPickerUi_Publish();
            return TRUE;
        case CUSTOM_PARTY_PICKER_ACTION_CONFIRM:
            sUiState.inPartyPicker = FALSE;
            sUiState.entrySource = pickedSrc;
            sUiState.entryIndex = pickedIdx;
            RefreshLobbyPreviewAndEligibility();
            if (sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_SETUP)
                sUiState.setupCursor = sUiState.entryValid ? CUSTOM_COLOSSEUM_SETUP_ROW_START : CUSTOM_COLOSSEUM_SETUP_ROW_PARTY;
            SetStatusText("参加パーティを更新しました");
            CustomColosseumUi_Publish();
            sUiState.dirty = FALSE;
            return TRUE;
        case CUSTOM_PARTY_PICKER_ACTION_CANCEL:
            sUiState.inPartyPicker = FALSE;
            CustomColosseumUi_Publish();
            sUiState.dirty = FALSE;
            return TRUE;
        case CUSTOM_PARTY_PICKER_ACTION_JUMP_BOX:
            sUiState.inPartyPicker = FALSE;
            SaveReturnSelectionForEditJump(CUSTOM_COLOSSEUM_ENTRY_PARTY, 0);
            sUiState.exitAction = CUSTOM_COLOSSEUM_EXIT_TO_BOX_SETUP;
            sUiState.active = FALSE;
            return FALSE;
        case CUSTOM_PARTY_PICKER_ACTION_JUMP_TEAM_EDITOR:
            sUiState.inPartyPicker = FALSE;
            SaveReturnSelectionForEditJump(CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM, pickedIdx);
            sUiState.exitAction = CUSTOM_COLOSSEUM_EXIT_TO_TEAM_EDITOR;
            sUiState.exitTeamId = pickedIdx;
            sUiState.active = FALSE;
            return FALSE;
        case CUSTOM_PARTY_PICKER_ACTION_JUMP_SHOP:
            sUiState.inPartyPicker = FALSE;
            sUiState.shopReturnTab = sUiState.activeTab;
            sUiState.shopReturnToPicker = TRUE;
            sUiState.activeTab = CUSTOM_MGBA_COLOSSEUM_TAB_SHOP;
            if (shopIdx < CUSTOM_COLOSSEUM_SHOP_COUNT)
                sUiState.shopCursor = shopIdx;
            CustomItemUi_InitShop(
                CUSTOM_ITEM_UI_SHOP_CAT_SPECIAL,
                (shopIdx < CUSTOM_COLOSSEUM_SHOP_COUNT) ? shopIdx : 0xFFu,
                FALSE,
                TRUE);
            sUiState.inItemShop = TRUE;
            CustomItemUi_Publish();
            sUiState.dirty = FALSE;
            return TRUE;
        }
        return TRUE;
    }

    switch (sUiState.screenMode)
    {
    case CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY:
        keepRunning = StepLobbyInput(gbaNewKeys, newVkeys);
        break;
    case CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION:
        keepRunning = StepIntermissionInput(gbaNewKeys, newVkeys);
        break;
    case CUSTOM_MGBA_COLOSSEUM_MODE_RESULT:
    default:
        keepRunning = StepResultInput(gbaNewKeys);
        break;
    }

    if (keepRunning && sUiState.dirty && !sUiState.inPartyPicker && !sUiState.inSummaryInspect)
    {
        CustomColosseumUi_Publish();
        sUiState.dirty = FALSE;
    }

    return keepRunning;
}

void CustomColosseumUi_OnBattleFinished(u8 battleOutcome)
{
    const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
    u8 specialKind = CustomColosseum_GetActiveSpecialKind();
    bool32 hadCauldronBonusBefore = (run->cauldronLevel > CUSTOM_COLOSSEUM_CAULDRON_NEUTRAL)
        && (run->bpEarnedInRun > run->baseBpEarnedInRun || run->moneyEarnedInRun > run->baseMoneyEarnedInRun);

    // Record outcome in persistent SaveBlock3 and core run state (no-op for Opening/Sparring stats).
    CustomColosseum_RecordBattleOutcome(battleOutcome);
    run = CustomColosseum_GetRunState();
    {
        u16 packed = (u16)((run->battleIndex & 0xFu)
                         | ((run->colosseumId & 0xFu) << 4)
                         | ((run->battlesWonInRun & 0xFu) << 8)
                         | ((run->runCleared ? 1u : 0u) << 12)
                         | ((run->runFailed ? 1u : 0u) << 13));
        CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_COLOSSEUM_BATTLE_RESULT, battleOutcome, packed);
    }

    sUiState.pendingBattlePreview = FALSE;
    sUiState.pendingDirectBattle = FALSE;
    sUiState.inTeamPreview = FALSE;
    sUiState.retireConfirm = FALSE;
    sUiState.intermissionSubMode = CUSTOM_MGBA_COLOSSEUM_SUB_READY;
    sUiState.intermissionSubCursor = 0;
    sUiState.tradeOppPickedSlot = CUSTOM_COLOSSEUM_NEON_SLOT_NONE;
    sUiState.lastRunClawedBackCauldron = (battleOutcome != B_OUTCOME_WON && hadCauldronBonusBefore) ? TRUE : FALSE;

    // Opening Exhibition 1-battle outcome handling.
    if (specialKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING)
    {
        sUiState.specialBattleKind = CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING;
        FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, run->playerRoster, run->playerRosterCount);
        sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_RESULT;
        sUiState.newlyUnlockedMask = 0;
        sUiState.resultFlags = 0;

        if (battleOutcome == B_OUTCOME_WON)
        {
            CustomEconomy_AddMoney(CUSTOM_HOME_OPENING_WIN_MONEY);
            CustomColosseum_AddBp(CUSTOM_HOME_OPENING_WIN_BP);
            CustomHome_NotifyOpeningComplete(TRUE, "初戦勝利！ +¥3,000 / +10BP 獲得！");
            sUiState.bonusMoneyAwarded = CUSTOM_HOME_OPENING_WIN_MONEY;
            sUiState.bonusBpAwarded = CUSTOM_HOME_OPENING_WIN_BP;
            sUiState.resultActionCount = 0;
            sUiState.resultActionCursor = 0;
            if (CustomSave_IsAutosaveEnabled())
            {
                sUiState.pendingPostRunAutosave = TRUE;
                sUiState.resultFlags |= CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVING;
            }
            SetStatusText("初戦勝利おめでとう！ ボーナス +¥3,000 / +10BP（Aでホームへ）");
        }
        else
        {
            sUiState.bonusMoneyAwarded = CUSTOM_HOME_OPENING_LOSE_MONEY;
            sUiState.bonusBpAwarded = CUSTOM_HOME_OPENING_LOSE_BP;
            sUiState.resultActionCount = 2u;
            sUiState.resultActionCursor = 0u;
            sUiState.resultFlags = CUSTOM_MGBA_COLOSSEUM_RESFLAG_PARTICIPATED;
            if (battleOutcome == B_OUTCOME_DREW)
                SetStatusText("時間切れで引き分け！ 再戦するか、ホームへ進めます");
            else
                SetStatusText("ナイスファイト！ すぐ再戦するか、参加ボーナスをもらってホームへ進めます");
        }
        sUiState.dirty = TRUE;
        return;
    }

    if (CustomColosseum_IsMidRunRetryPending())
    {
        // First non-forfeit defeat: offer 1-shot same-battle retry before spilling
        // Fiend's Cauldron, clawing back >100% bonus, or running post-run autosave.
        FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, run->playerRoster, run->playerRosterCount);
        sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_RESULT;
        sUiState.newlyUnlockedMask = 0;
        sUiState.bonusMoneyAwarded = 0;
        sUiState.bonusBpAwarded = 0;
        sUiState.lastRunClawedBackCauldron = FALSE;
        sUiState.cauldronSpilled = FALSE;
        sUiState.cauldronSpilledFrom = CUSTOM_COLOSSEUM_CAULDRON_NONE;
        sUiState.pendingPostRunAutosave = FALSE;
        sUiState.resultActionCount = 4u;
        sUiState.resultActionCursor = 0u;
        sUiState.resultFlags = CUSTOM_MGBA_COLOSSEUM_RESFLAG_MIDRUN_RETRY
                             | (sUiState.fromHomeHub ? CUSTOM_MGBA_COLOSSEUM_RESFLAG_BOX_JUMP : 0u);
        SetStatusText("惜敗！ この試合だけ1回再挑戦できます（報酬半額・釜維持）");
        sUiState.dirty = TRUE;
        return;
    }

    if (run->runActive)
    {
        // Advance cleanly to next round Intermission (or same-round rematch after a 15m draw).
        const struct CustomColosseumOpponentDef *nextOpp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
        enum CustomColosseumSpecialRule rule = CustomColosseum_GetSpecialRule((enum CustomColosseumId)run->colosseumId);

        SyncIntermissionPreviewFromRun(nextOpp);
        sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION;
        if (battleOutcome == B_OUTCOME_DREW)
        {
            sUiState.lastRunClawedBackCauldron = FALSE;
            SetStatusText("時間切れで引き分け！ 同じ相手と再戦できます（Aで再戦）");
        }
        else if (run->bo3MidSeries)
        {
            sUiState.lastRunClawedBackCauldron = FALSE;
            if (run->bo3PlayerWins == 1u && run->bo3OppWins == 0u)
                SetStatusText("BO3 1勝0敗！ あと1勝で勝利です（Aで第2試合へ）");
            else if (run->bo3PlayerWins == 0u && run->bo3OppWins == 1u)
                SetStatusText("BO3 0勝1敗… まだ続きます！ 選出を変えて第2試合へ（Aで次戦）");
            else
                SetStatusText("BO3 1勝1敗！ 運命の第3試合で決着です（Aで選出画面へ）");
        }
        else if (rule == CUSTOM_COLOSSEUM_RULE_SURVIVAL)
            SetStatusText("勝利！ HP/PPは引き継がれます（Yで補給 / Aで次の試合へ）");
        else if (rule == CUSTOM_COLOSSEUM_RULE_NEON_TRADE && run->neonTradeAvailable)
            SetStatusText("勝利！ Yで直前の相手から1体トレード可能（Aで次の試合へ）");
        else if (CustomColosseum_IsLeaderBattleIndex(run->battleIndex, (enum CustomColosseumMatchFormat)run->matchFormat))
            SetStatusText("勝利！ いよいよ最終戦・コロシアムリーダー戦です！");
        else
            SetStatusText("勝利！ ポケモンを回復しました。次の試合へ進めます");
        sUiState.dirty = TRUE;
        return;
    }

    // Run concluded (7/7 clear or defeat/forfeit): compute newly unlocked milestones.
    sUiState.newlyUnlockedMask = 0;
    if (!sUiState.hadMasterBeforeRun
     && CustomColosseum_IsRankUnlocked((enum CustomColosseumId)run->colosseumId, CUSTOM_COLOSSEUM_RANK_MASTER))
        sUiState.newlyUnlockedMask |= CUSTOM_MGBA_COLOSSEUM_NEW_MASTER;
    if (!sUiState.hadCastleBeforeRun && CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_CASTLE))
        sUiState.newlyUnlockedMask |= CUSTOM_MGBA_COLOSSEUM_NEW_CASTLE;
    if (!sUiState.hadStarviewBeforeRun && CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_STARVIEW))
        sUiState.newlyUnlockedMask |= CUSTOM_MGBA_COLOSSEUM_NEW_STARVIEW;
    if (!sUiState.hadReverseBeforeRun && CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_REVERSE))
        sUiState.newlyUnlockedMask |= CUSTOM_MGBA_COLOSSEUM_NEW_REVERSE;
    if (!sUiState.hadSurvivalBeforeRun && CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_SURVIVAL))
        sUiState.newlyUnlockedMask |= CUSTOM_MGBA_COLOSSEUM_NEW_SURVIVAL;
    if (!sUiState.hadNeonBeforeRun && CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_NEON))
        sUiState.newlyUnlockedMask |= CUSTOM_MGBA_COLOSSEUM_NEW_NEON;
    if (!sUiState.hadPrismBeforeRun && CustomColosseum_IsCupUnlocked(CUSTOM_COLOSSEUM_PRISM))
        sUiState.newlyUnlockedMask |= CUSTOM_MGBA_COLOSSEUM_NEW_PRISM;

    FillPreviewSlotsFromMons(sUiState.previewTeam, &sUiState.previewCount, run->playerRoster, run->playerRosterCount);
    sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_RESULT;
    sUiState.bonusMoneyAwarded = 0;
    sUiState.bonusBpAwarded = 0;
    if (run->runCleared)
    {
        sUiState.resultActionCount = 0;
        sUiState.resultActionCursor = 0;
        sUiState.resultFlags = 0;
        SetStatusText("コロシアム制覇おめでとうございます！");
    }
    else
    {
        // Spill Fiend's Cauldron down 2 steps (-50%, floor 0%) so retries feel more approachable
        // without lowering unlocked progression or labeling the game "Easy".
        u8 attemptedStep = run->cauldronLevel;
        u8 spilledStep;

        ApplyUiDefeatCauldronSpill(run);
        spilledStep = sUiState.cauldronLevel;

        // Enable 4-option 1-3s Defeat Retry Bar (Restart Battle 1 / Box / Auto-Team / Lobby).
        sUiState.resultActionCount = 4u;
        sUiState.resultActionCursor = 0u;
        sUiState.resultFlags = CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTO_TEAM
                             | (sUiState.fromHomeHub ? CUSTOM_MGBA_COLOSSEUM_RESFLAG_BOX_JUMP : 0u);
        if (sUiState.cauldronSpilled)
        {
            u8 *dst = sUiState.statusUtf8;
            u32 cap = sizeof(sUiState.statusUtf8);
            u32 pos = 0;

            dst[0] = 0;
            pos = AppendUtf8(dst, pos, cap, sUiState.lastRunClawedBackCauldron
                ? "惜敗！釜が2段階こぼれました("
                : "釜が2段階こぼれました(");
            pos = AppendU32(dst, pos, cap, CustomColosseum_GetIntensityPercent(attemptedStep));
            pos = AppendUtf8(dst, pos, cap, "%→");
            pos = AppendU32(dst, pos, cap, CustomColosseum_GetIntensityPercent(spilledStep));
            pos = AppendUtf8(dst, pos, cap, "% 目安:");
            pos = AppendUtf8(dst, pos, cap, CustomColosseum_GetIntensityRankRangeUtf8(
                CustomColosseum_GetCupIntensityRankTier((enum CustomColosseumId)run->colosseumId, spilledStep)));
            pos = AppendUtf8(dst, pos, cap, ")");
        }
        else if (battleOutcome == B_OUTCOME_FORFEITED)
            SetStatusText("リタイアしました（獲得済みBP・賞金はすべて持ち帰り！）");
        else
            SetStatusText("惜敗！ 獲得済みBP・賞金はすべて持ち帰り！ すぐ再戦できます");
    }
    if (CustomSave_IsAutosaveEnabled())
    {
        sUiState.pendingPostRunAutosave = TRUE;
        sUiState.resultFlags |= CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVING;
    }
    sUiState.dirty = TRUE;
}

void CustomColosseumUi_BuildPacket(struct CustomMgbaColosseumPacket *outPkt)
{
    const struct CustomColosseumSaveData *save;
    const struct CustomColosseumRunState *run;
    u32 i;

    if (outPkt == NULL)
        return;

    save = CustomColosseum_GetSaveData();
    run = CustomColosseum_GetRunState();

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_COLOSSEUM_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_COLOSSEUM_V1;

    outPkt->screenMode = sUiState.screenMode;
    outPkt->activeTab = sUiState.activeTab;
    outPkt->selectedCup = sUiState.selectedCup;
    outPkt->selectedFormat = sUiState.selectedFormat;
    outPkt->selectedRank = sUiState.selectedRank;
    outPkt->entrySource = sUiState.entrySource;
    outPkt->entryIndex = sUiState.entryIndex;
    outPkt->setupCursor = sUiState.setupCursor;
    outPkt->shopCursor = sUiState.shopCursor;
    outPkt->sandboxUnlocked = CustomColosseum_IsSandboxUnlocked() ? 1u : 0u;
#if CUSTOM_ECONOMY
    outPkt->economyFlags = (u8)((CustomEconomy_IsCategoryFree(CUSTOM_ECON_CAT_ITEM_PACK) ? (1u << 0) : 0u)
                              | (CustomEconomy_IsSandboxAllFree() ? (1u << 1) : 0u));
#endif
    if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY
     && sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS)
    {
        if (sUiState.recordFilterCombo == CUSTOM_COLOSSEUM_RECORD_COMBO_ALL)
            outPkt->economyFlags |= CUSTOM_MGBA_COLOSSEUM_ECON_REC_ALL;
        else
            outPkt->economyFlags |= (u8)((sUiState.recordFilterCombo & 0x0Fu) << CUSTOM_MGBA_COLOSSEUM_ECON_REC_COMBO_SHIFT);
    }
    else if (sUiState.screenMode != CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY
          && sUiState.specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
    {
        outPkt->economyFlags |= (u8)(((run->bo3PlayerWins & 0x03u) << CUSTOM_MGBA_COLOSSEUM_ECON_BO3_PWINS_SHIFT)
                                   | ((run->bo3OppWins & 0x03u) << CUSTOM_MGBA_COLOSSEUM_ECON_BO3_OWINS_SHIFT));
        if (CustomColosseum_IsCurrentRoundBo3())
            outPkt->economyFlags |= CUSTOM_MGBA_COLOSSEUM_ECON_ROUND_BO3;
    }
    outPkt->entryValid = sUiState.entryValid;
    outPkt->entryViolation = sUiState.entryViolation;

    // Populate HPT7 setup passive preview flags (offset 0x037).
    {
        const struct CustomColosseumCupDef *selCup = CustomColosseum_GetCupDef((enum CustomColosseumId)sUiState.selectedCup);
        u8 pflags = 0u;

        if (CustomPassive_IsEnabled())
        {
            u8 tier = CUSTOM_MGBA_COLOSSEUM_PAS_TIER_NONE;
            u8 activeCauldron = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
                ? sUiState.cauldronLevel
                : run->cauldronLevel;
            u8 activeCupId = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
                ? sUiState.selectedCup
                : run->colosseumId;
            u8 activeRank = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
                ? sUiState.selectedRank
                : run->rank;
            u8 activeEntrySrc = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
                ? sUiState.entrySource
                : run->entrySource;

            pflags |= CUSTOM_MGBA_COLOSSEUM_PAS_ENABLED;
            if (CustomPassive_IsAllUnlockedMode())
                pflags |= CUSTOM_MGBA_COLOSSEUM_PAS_ALL_UNLOCKED;
            else if (selCup != NULL && !selCup->rentalOnly && activeEntrySrc != CUSTOM_COLOSSEUM_ENTRY_RENTAL && activeCauldron > 0u)
                pflags |= CUSTOM_MGBA_COLOSSEUM_PAS_EXP_ELIGIBLE;

            if (activeCauldron >= 11u)
                tier = CUSTOM_MGBA_COLOSSEUM_PAS_TIER_ALL;
            else if (activeCauldron >= 9u)
                tier = CUSTOM_MGBA_COLOSSEUM_PAS_TIER_LV3;
            else if (activeCauldron >= 7u)
                tier = CUSTOM_MGBA_COLOSSEUM_PAS_TIER_LV2;
            else if (activeCauldron >= 5u)
                tier = CUSTOM_MGBA_COLOSSEUM_PAS_TIER_LV1;
            else if (activeCupId == CUSTOM_COLOSSEUM_STARVIEW && activeRank == CUSTOM_COLOSSEUM_RANK_MASTER)
                tier = CUSTOM_MGBA_COLOSSEUM_PAS_TIER_ALL;
            else if (activeRank == CUSTOM_COLOSSEUM_RANK_MASTER)
                tier = CUSTOM_MGBA_COLOSSEUM_PAS_TIER_LV2;
            else
                tier = CUSTOM_MGBA_COLOSSEUM_PAS_TIER_LEADER1;

            if (tier != CUSTOM_MGBA_COLOSSEUM_PAS_TIER_NONE)
                pflags |= CUSTOM_MGBA_COLOSSEUM_PAS_OPP_ACTIVE;
            pflags |= (u8)((tier << CUSTOM_MGBA_COLOSSEUM_PAS_TIER_SHIFT) & CUSTOM_MGBA_COLOSSEUM_PAS_TIER_MASK);
        }
        outPkt->passivePreviewFlags = pflags;
    }

    outPkt->battlePoints = save->battlePoints;
    outPkt->totalWins = save->totalWins;
    outPkt->totalLosses = save->totalLosses;
    outPkt->currentStreak = save->currentStreak;
    outPkt->lifetimeBp = save->lifetimeBp;

    for (i = 0; i < CUSTOM_COLOSSEUM_SHOP_COUNT; i++)
    {
        if (CustomColosseum_IsShopItemPurchased((u8)i))
            outPkt->shopPurchasedMask |= (1u << i);
    }
    for (i = 0; i < CUSTOM_COLOSSEUM_RENTAL_COUNT; i++)
    {
        if (CustomColosseum_IsRentalUnlocked((u8)i))
            outPkt->rentalUnlockedMask |= (u8)(1u << i);
        if (CustomColosseum_IsRentalEligibleForCup((u8)i, (enum CustomColosseumId)sUiState.selectedCup))
            outPkt->rentalEligibleMask |= (u8)(1u << i);
    }

    outPkt->battleIndex = run->battleIndex;
    outPkt->battlesWonInRun = run->battlesWonInRun;
    outPkt->bpEarnedInRun = run->bpEarnedInRun;
    outPkt->lastBattleBpAwarded = run->lastBattleBpAwarded;
    outPkt->specialBattleKind = sUiState.specialBattleKind;
    if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
    {
        u8 firstSlotBits = (sUiState.firstOffendingSlot < PARTY_SIZE)
            ? sUiState.firstOffendingSlot
            : 7u;
        u8 lflags = (u8)((CustomSave_IsAutosaveEnabled() ? CUSTOM_MGBA_COLOSSEUM_LFLAG_AUTOSAVE_ON : 0u)
                       | ((sUiState.fromHomeHub && sUiState.entrySource != CUSTOM_COLOSSEUM_ENTRY_RENTAL)
                           ? CUSTOM_MGBA_COLOSSEUM_LFLAG_CAN_JUMP_TRAINING : 0u)
                       | ((firstSlotBits & 0x07u) << CUSTOM_MGBA_COLOSSEUM_LFLAG_FIRST_NG_SHIFT)
                       | (sUiState.btHasItemOverride ? CUSTOM_MGBA_COLOSSEUM_LFLAG_BT_ITEM_OVERRIDE : 0u));

        memcpy(outPkt->lobbySlotNgMask, sUiState.lobbySlotNgMask, sizeof(outPkt->lobbySlotNgMask));
        memcpy(outPkt->lobbySlotDupGroup, sUiState.lobbySlotDupGroup, sizeof(outPkt->lobbySlotDupGroup));
        outPkt->lobbyPartyNgMask = sUiState.lobbyPartyNgMask;
        outPkt->lobbyNgIssueCount = sUiState.lobbyNgIssueCount;
        outPkt->lobbyAuditFlags = lflags;
    }
    else
    {
        outPkt->moneyEarnedInRun = run->moneyEarnedInRun;
        outPkt->lastBattleMoneyAwarded = run->lastBattleMoneyAwarded;
        outPkt->bonusMoneyAwarded = sUiState.bonusMoneyAwarded;
        outPkt->bonusBpAwarded = sUiState.bonusBpAwarded;
        outPkt->resultActionCursor = sUiState.resultActionCursor;
        outPkt->resultActionCount = sUiState.resultActionCount;
        outPkt->resultFlags = sUiState.resultFlags;
    }
    outPkt->runCleared = run->runCleared ? 1u : 0u;
    outPkt->opponentIsLeader = sUiState.opponentIsLeader;
    outPkt->previewCount = sUiState.previewCount;
    outPkt->oppPreviewCount = sUiState.oppPreviewCount;
    outPkt->newlyUnlockedMask = sUiState.newlyUnlockedMask;
    outPkt->retireConfirm = sUiState.retireConfirm ? 1u : 0u;

    for (i = 0; i < CUSTOM_COLOSSEUM_COUNT; i++)
    {
        const struct CustomColosseumCupDef *cup = CustomColosseum_GetCupDef((enum CustomColosseumId)i);
        const struct CustomColosseumCupRecord *rec = CustomColosseum_GetCupRecord((enum CustomColosseumId)i);
        const struct CustomColosseumModeCupRecord *modeRec = CustomColosseum_GetModeCupRecord((enum CustomColosseumId)i);
        struct CustomMgbaColosseumCupView *dst = (i < CUSTOM_MGBA_COLOSSEUM_CUP_COUNT)
            ? &outPkt->cups[i]
            : &outPkt->extraCups[i - CUSTOM_MGBA_COLOSSEUM_CUP_COUNT];
        u32 totalClears = (u32)rec->singlesClears + (u32)rec->doublesClears;
        bool32 filterModeRecords = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY
                                 && sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS
                                 && sUiState.recordFilterCombo < CUSTOM_COLOSSEUM_MODE_COMBO_COUNT
                                 && modeRec != NULL);

        dst->unlocked = CustomColosseum_IsCupUnlocked((enum CustomColosseumId)i) ? 1u : 0u;
        dst->masterUnlocked = CustomColosseum_IsRankUnlocked((enum CustomColosseumId)i, CUSTOM_COLOSSEUM_RANK_MASTER) ? 1u : 0u;
        dst->restrictedPolicy = cup->restrictedPolicy;
        dst->gimmickMask = cup->allowedGimmickMask;
        dst->rentalOnly = cup->rentalOnly ? 1u : 0u;
        if (filterModeRecords)
        {
            u8 fSheet = (u8)(sUiState.recordFilterCombo / CUSTOM_COLOSSEUM_MODE_MATCH_COUNT);
            u8 fMatch = (u8)(sUiState.recordFilterCombo % CUSTOM_COLOSSEUM_MODE_MATCH_COUNT);
            dst->singlesClearRank = CustomSave_GetColosseumModeClearRank(modeRec, FALSE, fSheet, fMatch);
            dst->doublesClearRank = CustomSave_GetColosseumModeClearRank(modeRec, TRUE, fSheet, fMatch);
            if (fSheet == CUSTOM_COLOSSEUM_SHEET_OPEN)
            {
                u32 otsClears = (u32)modeRec->otsSinglesClears + (u32)modeRec->otsDoublesClears;
                dst->singlesBestWins = modeRec->otsSinglesBestWins;
                dst->doublesBestWins = modeRec->otsDoublesBestWins;
                dst->totalClears = (otsClears > 0xFFFFu) ? 0xFFFFu : (u16)otsClears;
            }
            else
            {
                dst->singlesBestWins = rec->singlesBestWins;
                dst->doublesBestWins = rec->doublesBestWins;
                dst->totalClears = (totalClears > 0xFFFFu) ? 0xFFFFu : (u16)totalClears;
            }
        }
        else
        {
            dst->singlesClearRank = rec->singlesClearRank;
            dst->doublesClearRank = rec->doublesClearRank;
            dst->singlesBestWins = rec->singlesBestWins;
            dst->doublesBestWins = rec->doublesBestWins;
            dst->totalClears = (totalClears > 0xFFFFu) ? 0xFFFFu : (u16)totalClears;
        }
        dst->bpClearStd = cup->bpClearStandard;
    }

    memcpy(outPkt->previewTeam, sUiState.previewTeam, sizeof(outPkt->previewTeam));
    if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION
     && (sUiState.intermissionSubMode == CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_OPP
      || sUiState.intermissionSubMode == CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_SELF))
    {
        // Expose the just-defeated opponent's 6 mons directly during Neon Trade selection.
        u8 tradeOppCnt = 0;
        FillPreviewSlotsFromMons(outPkt->oppPreview, &tradeOppCnt, run->lastDefeatedOpponentRoster, PARTY_SIZE);
        outPkt->oppPreviewCount = tradeOppCnt;
    }
    else
    {
        bool32 showOppOpenSheet = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION
                                && CustomColosseum_IsCurrentRoundOpenSheet());
        memcpy(outPkt->oppPreview, sUiState.oppPreview, sizeof(outPkt->oppPreview));
        if (!showOppOpenSheet)
        {
            // Keep Closed Sheet opponent items strictly concealed in EWRAM during Intermission.
            for (i = 0; i < PARTY_SIZE; i++)
                outPkt->oppPreview[i].heldItem = ITEM_NONE;
        }
    }
    memcpy(outPkt->opponentNameUtf8, sUiState.opponentNameUtf8, sizeof(outPkt->opponentNameUtf8));
    memcpy(outPkt->opponentThemeUtf8, sUiState.opponentThemeUtf8, sizeof(outPkt->opponentThemeUtf8));
    memcpy(outPkt->teamLabelUtf8, sUiState.teamLabelUtf8, sizeof(outPkt->teamLabelUtf8));
    memcpy(outPkt->statusUtf8, sUiState.statusUtf8, sizeof(outPkt->statusUtf8));

    // Intensity progression & confirmation metadata (HPT7 0x184..0x187).
    {
        enum CustomColosseumId activeCup = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
            ? (enum CustomColosseumId)sUiState.selectedCup
            : (enum CustomColosseumId)run->colosseumId;
        enum CustomColosseumFormat activeFmt = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
            ? (enum CustomColosseumFormat)sUiState.selectedFormat
            : (enum CustomColosseumFormat)run->format;
        u8 activeStep = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
            ? sUiState.cauldronLevel
            : run->cauldronLevel;
        u8 maxUnlocked = CustomColosseum_GetMaxUnlockedIntensityStep(activeCup, activeFmt);
        u8 iflags = 0u;

        outPkt->cauldronMaxUnlocked = maxUnlocked;
        outPkt->cauldronDefaultStep = CustomColosseum_GetDefaultIntensityStep(activeCup);
        outPkt->cauldronSpilledFrom = sUiState.cauldronSpilled
            ? sUiState.cauldronSpilledFrom
            : CUSTOM_COLOSSEUM_CAULDRON_NONE;
        if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY && sUiState.intensityConfirmed)
            iflags |= CUSTOM_MGBA_COLOSSEUM_IFLAG_CONFIRM_PENDING;
        if (sUiState.cauldronSpilled)
            iflags |= CUSTOM_MGBA_COLOSSEUM_IFLAG_SPILLED;
        if (activeStep > maxUnlocked)
            iflags |= CUSTOM_MGBA_COLOSSEUM_IFLAG_LOCKED;
        {
            u8 effSheet = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
                ? sUiState.selectedSheetMode
                : run->sheetMode;
            u8 effMatch = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
                ? sUiState.selectedMatchFormat
                : run->matchFormat;

            iflags |= (u8)(((effSheet & 0x03u) << CUSTOM_MGBA_COLOSSEUM_IFLAG_SHEET_SHIFT)
                         | ((effMatch & 0x03u) << CUSTOM_MGBA_COLOSSEUM_IFLAG_MATCH_SHIFT));
            if (sUiState.screenMode != CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY
             && CustomColosseum_IsCurrentRoundOpenSheet())
                iflags |= CUSTOM_MGBA_COLOSSEUM_IFLAG_ROUND_OPEN;
        }
        outPkt->intensityUiFlags = iflags;
    }

    // Phase C tail fields (0x1C8..0x1CF).
    {
        enum CustomColosseumId activeCup = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
            ? (enum CustomColosseumId)sUiState.selectedCup
            : (enum CustomColosseumId)run->colosseumId;
        enum CustomColosseumSpecialRule rule = CustomColosseum_GetSpecialRule(activeCup);

        outPkt->specialRuleMode = (u8)rule;
        outPkt->cauldronLevel = (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
            ? sUiState.cauldronLevel
            : run->cauldronLevel;
        if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY)
        {
            u8 rCount = (sUiState.restrictedCount > 15u) ? 15u : sUiState.restrictedCount;
            u8 rCap = (sUiState.restrictedCap == 0xFFu) ? 15u : ((sUiState.restrictedCap > 14u) ? 14u : sUiState.restrictedCap);

            outPkt->lobbyModalKind = sUiState.lobbyModalKind;
            outPkt->lobbyModalCursor = sUiState.lobbyModalCursor;
            outPkt->lobbyOffendingMoveLo = (u8)(sUiState.lobbyOffendingMove & 0xFFu);
            outPkt->lobbyOffendingMoveHi = (u8)((sUiState.lobbyOffendingMove >> 8) & 0xFFu);
            outPkt->lobbyRestrictedMeta = (u8)((rCount & 0x0Fu) | ((rCap & 0x0Fu) << 4));
        }
        else
        {
            outPkt->survivalHealsLeft = run->survivalHealsLeft;
            outPkt->intermissionSubMode = sUiState.intermissionSubMode;
            outPkt->intermissionSubCursor = sUiState.intermissionSubCursor;
            outPkt->tradeOppPickedSlot = sUiState.tradeOppPickedSlot;
            outPkt->survivalAliveMask = (rule == CUSTOM_COLOSSEUM_RULE_SURVIVAL && run->runActive)
                ? CustomColosseum_GetSurvivalAliveMask()
                : 0x3Fu;
        }
        outPkt->phaseCFlags = 0;
        if (run->neonTradeAvailable)
            outPkt->phaseCFlags |= CUSTOM_MGBA_COLOSSEUM_PFLAG_TRADE_AVAILABLE;
        if (run->neonTradeDoneThisRound)
            outPkt->phaseCFlags |= CUSTOM_MGBA_COLOSSEUM_PFLAG_TRADE_DONE;
        if (rule == CUSTOM_COLOSSEUM_RULE_REVERSE)
            outPkt->phaseCFlags |= CUSTOM_MGBA_COLOSSEUM_PFLAG_INVERSE_ACTIVE;
        if (sUiState.lastRunClawedBackCauldron)
            outPkt->phaseCFlags |= CUSTOM_MGBA_COLOSSEUM_PFLAG_CAULDRON_CLAWBACK;
        if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY && sUiState.faqOpen)
        {
            outPkt->phaseCFlags |= CUSTOM_MGBA_COLOSSEUM_PFLAG_FAQ_OPEN;
            if (sUiState.faqFirstTime)
                outPkt->phaseCFlags |= CUSTOM_MGBA_COLOSSEUM_PFLAG_FAQ_FIRST_TIME;
        }
        if (sUiState.screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY
         && (sUiState.standaloneTabMode || sUiState.shopReturnToPicker))
        {
            outPkt->phaseCFlags |= CUSTOM_MGBA_COLOSSEUM_PFLAG_STANDALONE_TAB;
            if (sUiState.shopReturnToPicker)
                outPkt->phaseCFlags |= CUSTOM_MGBA_COLOSSEUM_PFLAG_RETURN_TO_PICKER;
        }
    }
}

void CustomColosseumUi_Publish(void)
{
    struct CustomMgbaColosseumPacket pkt;

    if (sUiState.inItemShop)
    {
        CustomItemUi_Publish();
        return;
    }

    CustomColosseumUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishColosseum(&pkt);
}

const struct CustomColosseumUiState *CustomColosseumUi_GetState(void)
{
    return &sUiState;
}

/* =========================================================================
 * Live overworld runner, HPT1 Team Preview handoff, and real GBA battles
 * ========================================================================= */

static void Task_CustomColosseumUi(u8 taskId);

static void BackupRealPlayerParty(void)
{
    u32 i;

    memset(&sPartyBackup, 0, sizeof(sPartyBackup));
    CalculatePlayerPartyCount();
    sPartyBackup.savedPartyCount = gPartiesCount[B_TRAINER_PLAYER];
    if (sPartyBackup.savedPartyCount > PARTY_SIZE)
        sPartyBackup.savedPartyCount = PARTY_SIZE;
    for (i = 0; i < PARTY_SIZE; i++)
        sPartyBackup.savedParty[i] = gParties[B_TRAINER_PLAYER][i];
    sPartyBackup.active = TRUE;
}

static void RestoreRealPlayerParty(void)
{
    u32 i;

    if (!sPartyBackup.active)
        return;

    ZeroPlayerPartyMons();
    for (i = 0; i < sPartyBackup.savedPartyCount && i < PARTY_SIZE; i++)
        gParties[B_TRAINER_PLAYER][i] = sPartyBackup.savedParty[i];
    gPartiesCount[B_TRAINER_PLAYER] = sPartyBackup.savedPartyCount;
    memset(&sPartyBackup, 0, sizeof(sPartyBackup));
}

static void FieldCB_ResumeColosseumUi(void)
{
    u8 taskId;

    FadeInFromBlack();
    LockPlayerFieldControls();
    FreezeObjectEvents();
    StopPlayerAvatar();
    SyncColosseumUiBgm(FALSE);
    CustomColosseumUi_Publish();
    sUiState.dirty = FALSE;
    taskId = CreateTask(Task_CustomColosseumUi, 8);
    gTasks[taskId].data[0] = 1;
}

static void FieldCB_ResumeBoxAfterSparring(void)
{
    FadeInFromBlack();
    LockPlayerFieldControls();
    FreezeObjectEvents();
    StopPlayerAvatar();
    CustomBoxUi_ResumeAfterSparring(gBattleOutcome);
}

static void CB2_ColosseumBattleReturn(void)
{
    u8 specialKind = CustomColosseum_GetActiveSpecialKind();

    // Survival Colosseum: persist post-battle HP/PP/status back onto run->playerRoster
    // BEFORE RestoreRealPlayerParty() restores the player's untouched real hand!
    if (specialKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
    {
        const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
        if (run->runActive
         && CustomColosseum_GetSpecialRule((enum CustomColosseumId)run->colosseumId) == CUSTOM_COLOSSEUM_RULE_SURVIVAL)
        {
            CustomColosseum_SyncSurvivalPartyAfterBattle(gParties[B_TRAINER_PLAYER], gPartiesCount[B_TRAINER_PLAYER]);
        }
    }

    CustomColosseum_EndBattleContext();
    RestoreRealPlayerParty();

    if (specialKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING)
    {
        CustomColosseum_RecordBattleOutcome(gBattleOutcome);
        CustomHome_SetSparringLastOutcome(gBattleOutcome);
        sUiState.specialBattleKind = CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE;
        if (sUiState.fromHomeHub)
        {
            CB2_PoketopiaHome_ResumeBoxSparring();
            return;
        }
        Overworld_PlaySpecialMapMusic();
        gFieldCallback = FieldCB_ResumeBoxAfterSparring;
        CB2_ReturnToField();
        return;
    }

    CustomColosseumUi_OnBattleFinished(gBattleOutcome);
    if (sUiState.fromHomeHub)
    {
        CB2_PoketopiaHome_ResumeColosseum();
        return;
    }
    Overworld_PlaySpecialMapMusic();
    gFieldCallback = FieldCB_ResumeColosseumUi;
    CB2_ReturnToField();
}

#define tBattleStartState data[0]
#define tBattleTransition data[1]

static void Task_ColosseumBattleStart(u8 taskId)
{
    s16 *data = gTasks[taskId].data;

    if (sUiState.fromHomeHub)
    {
        // Standalone Home Hub path skips all overworld tilemap/sprite transitions.
        switch (tBattleStartState)
        {
        case 0:
            BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
            tBattleStartState++;
            break;
        case 1:
            if (!gPaletteFade.active)
            {
                gMain.savedCallback = CB2_ColosseumBattleReturn;
                SetMainCallback2(CB2_InitBattle);
                DestroyTask(taskId);
            }
            break;
        }
        return;
    }

    switch (tBattleStartState)
    {
    case 0:
        if (!FldEffPoison_IsActive())
        {
            BattleTransition_StartOnField((u8)tBattleTransition);
            ClearMirageTowerPulseBlendEffect();
            tBattleStartState++;
        }
        break;
    case 1:
        if (IsBattleTransitionDone() == TRUE)
        {
            CleanupOverworldWindowsAndTilemaps();
            RestartWildEncounterImmunitySteps();
            ClearPoisonStepCounter();
            DespawnOWEOnBattleStart();
            gMain.savedCallback = CB2_ColosseumBattleReturn;
            SetMainCallback2(CB2_InitBattle);
            DestroyTask(taskId);
        }
        break;
    }
}

#undef tBattleStartState
#undef tBattleTransition

static void LaunchConfirmedColosseumBattle(void)
{
    const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
    const struct CustomTeamPreviewState *preview = CustomTeamPreview_GetState();
    bool32 isDoubles = (run->format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
    u8 mappedSlots[PARTY_SIZE];
    u16 battleBgm;
    u8 oppCount;
    u8 taskId;
    u32 i;

    // Record exact playerRoster[] slot indices chosen in Team Preview (critical for Survival sync).
    memset(mappedSlots, 0, sizeof(mappedSlots));
    for (i = 0; i < preview->builtEntryCount && i < PARTY_SIZE; i++)
    {
        u8 previewIdx = preview->selectedSlots[i];
        mappedSlots[i] = (previewIdx < PARTY_SIZE) ? sUiState.previewSlotMap[previewIdx] : (u8)i;
    }
    CustomColosseum_RecordSelectedSlots(mappedSlots, preview->builtEntryCount);

    // Preserve real player hand party in EWRAM before installing Lv50 picked slice.
    BackupRealPlayerParty();
    ZeroPlayerPartyMons();
    for (i = 0; i < preview->builtEntryCount && i < PARTY_SIZE; i++)
        gParties[B_TRAINER_PLAYER][i] = preview->builtEntryParty[i];
    gPartiesCount[B_TRAINER_PLAYER] = preview->builtEntryCount;

    // Configure opponent battle slice and engage isolated Colosseum battle hooks.
    InitTrainerBattleParameter();
    TRAINER_BATTLE_PARAM.opponentA = TRAINER_STEVEN;
    TRAINER_BATTLE_PARAM.opponentB = 0xFFFF;
    TRAINER_BATTLE_PARAM.defeatTextA = (u8 *)sColosseumDefeatText;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | (isDoubles ? BATTLE_TYPE_DOUBLE : 0u);
    ZeroEnemyPartyMons();
    oppCount = CustomColosseum_BuildOpponentBattleSlice(gParties[B_TRAINER_OPPONENT_A], PARTY_SIZE);
    gPartiesCount[B_TRAINER_OPPONENT_A] = oppCount;
    CalculateEnemyPartyCount();

    CustomColosseum_BeginBattleContext();
    CustomMgbaExt_HideOverlay();

    battleBgm = CustomColosseum_GetBattleBgm(
        (enum CustomColosseumId)run->colosseumId,
        (enum CustomColosseumRank)run->rank,
        run->battleIndex,
        run->cauldronLevel,
        run->specialBattleKind);

    taskId = CreateTask(Task_ColosseumBattleStart, 1);
    gTasks[taskId].data[0] = 0;
    if (sUiState.fromHomeHub)
    {
        // Indoor stadium environment avoids reading uninitialized overworld weather/terrain.
        gBattleEnvironment = BATTLE_ENVIRONMENT_BUILDING;
        gTasks[taskId].data[1] = 0;
        PlayBGM(battleBgm);
    }
    else
    {
        gTasks[taskId].data[1] = GetTrainerBattleTransition();
        PlayMapChosenOrBattleBGM(battleBgm);
    }
}

static void LaunchDirectSpecialBattle(void)
{
    const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
    bool32 isDoubles = (run->format == CUSTOM_COLOSSEUM_FORMAT_DOUBLES);
    u8 pickCount = CustomColosseum_GetPickCount((enum CustomColosseumFormat)run->format);
    u8 oppCount;
    u8 taskId;
    u32 i;

    if (pickCount > run->playerRosterCount)
        pickCount = run->playerRosterCount;

    // Preserve real player hand party and load first pickCount Lv50 mons directly.
    BackupRealPlayerParty();
    ZeroPlayerPartyMons();
    for (i = 0; i < pickCount && i < PARTY_SIZE; i++)
        gParties[B_TRAINER_PLAYER][i] = run->playerRoster[i];
    gPartiesCount[B_TRAINER_PLAYER] = pickCount;

    InitTrainerBattleParameter();
    TRAINER_BATTLE_PARAM.opponentA = TRAINER_STEVEN;
    TRAINER_BATTLE_PARAM.opponentB = 0xFFFF;
    TRAINER_BATTLE_PARAM.defeatTextA = (u8 *)sColosseumDefeatText;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | (isDoubles ? BATTLE_TYPE_DOUBLE : 0u);
    ZeroEnemyPartyMons();
    oppCount = CustomColosseum_BuildOpponentBattleSlice(gParties[B_TRAINER_OPPONENT_A], PARTY_SIZE);
    gPartiesCount[B_TRAINER_OPPONENT_A] = oppCount;
    CalculateEnemyPartyCount();

    CustomColosseum_BeginBattleContext();
    CustomMgbaExt_HideOverlay();

    {
        u16 battleBgm = CustomColosseum_GetBattleBgm(
            (enum CustomColosseumId)run->colosseumId,
            (enum CustomColosseumRank)run->rank,
            run->battleIndex,
            run->cauldronLevel,
            run->specialBattleKind);

        taskId = CreateTask(Task_ColosseumBattleStart, 1);
        gTasks[taskId].data[0] = 0;
        if (sUiState.fromHomeHub)
        {
            gBattleEnvironment = BATTLE_ENVIRONMENT_BUILDING;
            gTasks[taskId].data[1] = 0;
            PlayBGM(battleBgm);
        }
        else
        {
            gTasks[taskId].data[1] = GetTrainerBattleTransition();
            PlayMapChosenOrBattleBGM(battleBgm);
        }
    }
}

static void BeginRoundTeamPreview(void)
{
    const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
    struct CustomBattleRules rules;
    struct Pokemon previewRoster[PARTY_SIZE];
    u8 previewCount = 0;
    u8 pickCount = CustomColosseum_GetPickCount((enum CustomColosseumFormat)run->format);
    enum CustomColosseumSpecialRule rule = CustomColosseum_GetSpecialRule((enum CustomColosseumId)run->colosseumId);
    u8 i;

    // Derive effective preview rules from the active run (rental tier / Neon trade overrides).
    if (!CustomColosseum_BuildActiveRunRules(&rules))
    {
        u16 packed = (u16)((run->colosseumId & 0xFu)
                         | ((run->format & 1u) << 4)
                         | ((run->entrySource & 3u) << 5)
                         | ((run->entryIndex & 0xFu) << 7));
        CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_COLOSSEUM_PREVIEW_INIT_FAIL, 1u, packed);
        sUiState.pendingBattlePreview = FALSE;
        SetStatusText("選出ルールの初期化に失敗しました");
        CustomColosseumUi_Publish();
        return;
    }

    memset(previewRoster, 0, sizeof(previewRoster));
    for (i = 0; i < PARTY_SIZE; i++)
        sUiState.previewSlotMap[i] = i;

    if (rule == CUSTOM_COLOSSEUM_RULE_SURVIVAL)
    {
        // Survival Colosseum exposes only alive (HP > 0) members and scales pickCount down if needed.
        for (i = 0; i < run->playerRosterCount && i < PARTY_SIZE; i++)
        {
            struct Pokemon copy = run->playerRoster[i];
            if (GetMonData(&copy, MON_DATA_HP) > 0)
            {
                sUiState.previewSlotMap[previewCount] = i;
                previewRoster[previewCount++] = copy;
            }
        }
        if (previewCount == 0)
        {
            u16 packed = (u16)((run->colosseumId & 0xFu)
                             | ((run->format & 1u) << 4)
                             | ((run->entrySource & 3u) << 5)
                             | ((run->entryIndex & 0xFu) << 7));
            CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_COLOSSEUM_PREVIEW_INIT_FAIL, 2u, packed);
            sUiState.pendingBattlePreview = FALSE;
            SetStatusText("戦闘可能なポケモンがいません（Yで蘇生するかBで撤退）");
            CustomColosseumUi_Publish();
            return;
        }
        if (pickCount > previewCount)
            pickCount = previewCount;
        rules.minPartySize = pickCount;
        rules.maxPartySize = pickCount;
    }
    else
    {
        previewCount = run->playerRosterCount;
        for (i = 0; i < previewCount && i < PARTY_SIZE; i++)
            previewRoster[i] = run->playerRoster[i];
    }

    if (!CustomTeamPreview_InitFromParties(
            previewRoster,
            previewCount,
            run->currentOpponentRoster,
            PARTY_SIZE,
            pickCount,
            &rules))
    {
        u16 packed = (u16)((run->colosseumId & 0xFu)
                         | ((run->format & 1u) << 4)
                         | ((run->entrySource & 3u) << 5)
                         | ((run->entryIndex & 0xFu) << 7));
        CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_COLOSSEUM_PREVIEW_INIT_FAIL, 3u, packed);
        sUiState.pendingBattlePreview = FALSE;
        SetStatusText("選出画面の初期化に失敗しました");
        CustomColosseumUi_Publish();
        return;
    }

    // Apply persistent 120s Team Preview timer & pause options to Colosseum rounds too.
    CustomTeamPreview_ApplyConfiguredTimer();

    sUiState.pendingBattlePreview = FALSE;
    sUiState.inTeamPreview = TRUE;
    CustomTeamPreview_Publish();
}

bool32 CustomColosseumUi_BeginPendingTeamPreview(void)
{
    // Ignore calls when Intermission has not requested Team Preview transition.
    if (!sUiState.pendingBattlePreview)
        return FALSE;

    // Delegate directly to BeginRoundTeamPreview so live and test paths match verbatim.
    BeginRoundTeamPreview();

    // Returns TRUE iff Team Preview initialized cleanly and entered active state.
    return sUiState.inTeamPreview ? TRUE : FALSE;
}

static void Task_CustomColosseumUi(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();

    // Ignore lingering launch-frame keys before processing player input.
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sUiState.prevVkeys = vkeys;
        return;
    }

    // Deferred 2-frame Flash save for pre-entry manual/auto report and post-run Result autosave.
    if (sUiState.pendingPreStartSave || sUiState.pendingPostRunAutosave)
    {
        bool32 isAutosave = sUiState.pendingPostRunAutosave
            || (sUiState.lobbyModalKind == CUSTOM_MGBA_COLOSSEUM_MODAL_AUTOSAVE_WRITING);

        if (gTasks[taskId].data[1] <= 0)
        {
            gTasks[taskId].data[1] = 2;
            CustomMgbaExt_NotifySaveIndicator(isAutosave
                ? CUSTOM_MGBA_SAVE_IND_AUTO_WRITING
                : CUSTOM_MGBA_SAVE_IND_MANUAL_WRITING);
            CustomColosseumUi_Publish();
            sUiState.dirty = FALSE;
            return;
        }
        gTasks[taskId].data[1]--;
        if (gTasks[taskId].data[1] == 0)
        {
            bool32 saveOk = CustomHome_ExecuteSafeSaveKind(sUiState.fromHomeHub, isAutosave);
            if (sUiState.pendingPreStartSave)
                CustomColosseumUi_ApplyPreStartSaveResult(saveOk);
            else if (sUiState.pendingPostRunAutosave)
                CustomColosseumUi_ApplyPostRunSaveResult(saveOk);
            CustomColosseumUi_Publish();
            sUiState.dirty = FALSE;
        }
        return;
    }

    if (sUiState.inTeamPreview)
    {
        if (!CustomTeamPreview_StepInput(gMain.newKeys, vkeys))
        {
            sUiState.inTeamPreview = FALSE;
            if (CustomTeamPreview_GetState()->confirmed)
            {
                // Confirmation SE (SE_SUCCESS) is already played inside CustomTeamPreview_StepInput().
                DestroyTask(taskId);
                LaunchConfirmedColosseumBattle();
                return;
            }

            // Cancelled Team Preview -> return seamlessly to Intermission screen (SE_PC_OFF played in StepInput).
            CustomColosseumUi_Publish();
            sUiState.dirty = FALSE;
        }
        return;
    }

    {
        u16 stepKeys = gMain.newKeys;
        if ((sUiState.inSummaryInspect || sUiState.inItemShop)
         && (gMain.newAndRepeatedKeys & (DPAD_UP | DPAD_DOWN)))
            stepKeys |= (gMain.newAndRepeatedKeys & (DPAD_UP | DPAD_DOWN));
        if (!CustomColosseumUi_StepInput(stepKeys, vkeys))
        {
            bool8 fromHome = sUiState.fromHomeHub;
            u8 exitAct = sUiState.exitAction;
            u8 exitTeamId = sUiState.exitTeamId;
            u8 exitTrainKind = sUiState.exitTrainingKind;
            u8 exitTrainBox = sUiState.exitTrainingBoxId;
            u8 exitTrainSlot = sUiState.exitTrainingSlot;

            sUiState.fromHomeHub = FALSE;
            sUiState.exitAction = CUSTOM_COLOSSEUM_EXIT_NORMAL;
            sUiState.exitTeamId = 0;
            sUiState.exitTrainingKind = 0xFFu;
            sUiState.exitTrainingBoxId = 0;
            sUiState.exitTrainingSlot = 0;
            DestroyTask(taskId);
            if (fromHome)
            {
                if (exitAct == CUSTOM_COLOSSEUM_EXIT_TO_BOX_RETRY || exitAct == CUSTOM_COLOSSEUM_EXIT_TO_BOX_SETUP)
                    CustomHome_LaunchBoxForColosseumRetry();
                else if (exitAct == CUSTOM_COLOSSEUM_EXIT_TO_TEAM_EDITOR)
                    CustomHome_LaunchTeamEditorForColosseumSetup(exitTeamId);
                else if (exitAct == CUSTOM_COLOSSEUM_EXIT_TO_TRAINING)
                    CustomHome_LaunchTrainingForColosseumSetup(exitTrainKind, exitTrainBox, exitTrainSlot);
                else
                    CustomHome_OnSubOverlayClosed();
                return;
            }
            CustomColosseum_PlayBgmIfChanged(CustomColosseum_GetHomeBgm(), FALSE);
            gSpecialVar_Result = TRUE;
            UnfreezeObjectEvents();
            UnlockPlayerFieldControls();
            ScriptContext_Enable();
            return;
        }
    }

    if (sUiState.pendingDirectBattle)
    {
        sUiState.pendingDirectBattle = FALSE;
        DestroyTask(taskId);
        LaunchDirectSpecialBattle();
        return;
    }

    if (sUiState.pendingBattlePreview)
        CustomColosseumUi_BeginPendingTeamPreview();
}

static void LaunchColosseumUiFromScript(struct ScriptContext *ctx, u8 initialTab)
{
    u8 taskId;

    // Safely bypass on stock mGBA or real GBA where Poketopia HD host is absent.
    if (!CustomMgbaExt_Probe())
    {
        gSpecialVar_Result = FALSE;
        return;
    }

    CustomColosseumUi_InitOnTab(initialTab);
    CustomColosseumUi_Publish();
    sUiState.dirty = FALSE;

    ScriptContext_Stop();
    if (ctx != NULL)
        ctx->waitAfterCallNative = TRUE;
    LockPlayerFieldControls();
    FreezeObjectEvents();
    StopPlayerAvatar();

    gSpecialVar_Result = TRUE;
    taskId = CreateTask(Task_CustomColosseumUi, 8);
    gTasks[taskId].data[0] = 1;
}

void CustomColosseumUi_InitOnTab(u8 initialTab)
{
    CustomColosseumUi_Init();
    // Clamp invalid tab indices back to Tab 0 (Cups) so scripts never emit bad tab IDs.
    if (initialTab < CUSTOM_MGBA_COLOSSEUM_TAB_COUNT)
        sUiState.activeTab = initialTab;

    // Direct entry to BP Shop or Records runs standalone so [B] returns to caller, not Colosseum.
    sUiState.standaloneTabMode = (sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_SHOP
                               || sUiState.activeTab == CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS)
        ? TRUE
        : FALSE;

    // Match the footer status prompt to the tab opened by the lobby counter.
    switch (sUiState.activeTab)
    {
    case CUSTOM_MGBA_COLOSSEUM_TAB_SETUP:
        sUiState.setupCursor = sUiState.entryValid
            ? CUSTOM_COLOSSEUM_SETUP_ROW_START
            : CUSTOM_COLOSSEUM_SETUP_ROW_PARTY;
        MaybeAutoOpenPartyFaqOnFirstSetup();
        SetStatusText(sUiState.entryValid
            ? "ルール・パーティを確認して挑戦開始（Aで変更 / Xで個体詳細）"
            : "参加パーティを選んでください（Aで一覧比較・詳細確認）");
        break;
    case CUSTOM_MGBA_COLOSSEUM_TAB_SHOP:
        CustomItemUi_InitShop(CUSTOM_ITEM_UI_SHOP_CAT_GENERAL, 0xFFu, TRUE, FALSE);
        sUiState.inItemShop = TRUE;
        SetStatusText("解放済みの道具をBPで購入できます");
        break;
    case CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS:
        SetStatusText("各コロシアムの戦績と解放状況を確認できます");
        break;
    default:
        break;
    }
}

void CustomColosseumUi_ScriptLaunch(struct ScriptContext *ctx)
{
    LaunchColosseumUiFromScript(ctx, CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);
}

void CustomColosseumUi_ScriptLaunchTab(struct ScriptContext *ctx)
{
    u8 tab = (gSpecialVar_0x8004 < CUSTOM_MGBA_COLOSSEUM_TAB_COUNT)
        ? (u8)gSpecialVar_0x8004
        : CUSTOM_MGBA_COLOSSEUM_TAB_CUPS;
    LaunchColosseumUiFromScript(ctx, tab);
}

void CustomColosseumUi_StartFromHome(u8 initialTab)
{
    u8 taskId;

    // Preserve Home Hub ownership across the HPT7 session and any 7-battle run.
    CustomColosseumUi_InitOnTab(initialTab);
    sUiState.fromHomeHub = TRUE;
    CustomColosseumUi_Publish();
    sUiState.dirty = FALSE;

    taskId = CreateTask(Task_CustomColosseumUi, 8);
    gTasks[taskId].data[0] = 1;
}

bool32 CustomColosseumUi_InitOpeningExhibition(bool32 fromHomeHub)
{
    const struct CustomColosseumOpponentDef *opp;

    if (CustomColosseum_StartOpeningExhibition() != CUSTOM_COLOSSEUM_OK)
        return FALSE;

    opp = CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    memset(&sUiState, 0, sizeof(sUiState));
    sUiState.active = TRUE;
    sUiState.fromHomeHub = fromHomeHub ? TRUE : FALSE;
    sUiState.dirty = TRUE;
    sUiState.screenMode = CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION;
    sUiState.selectedCup = CUSTOM_COLOSSEUM_GATE;
    sUiState.selectedFormat = CUSTOM_COLOSSEUM_FORMAT_SINGLES;
    sUiState.selectedRank = CUSTOM_COLOSSEUM_RANK_STANDARD;
    sUiState.specialBattleKind = CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING;
    sUiState.resultFlags = CUSTOM_MGBA_COLOSSEUM_RESFLAG_SKIPPABLE;
    CopyUtf8(sUiState.teamLabelUtf8, "カントー先発3体（3v3シングル）", sizeof(sUiState.teamLabelUtf8));
    SyncIntermissionPreviewFromRun(opp);
    sUiState.previewCount = CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT;
    sUiState.oppPreviewCount = CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT;
    SetStatusText("ようこそポケトピアへ！ Aですぐ初戦へ / START・Xでスキップ");
    return TRUE;
}

void CustomColosseumUi_StartOpeningFromHome(void)
{
    u8 taskId;

    if (!CustomColosseumUi_InitOpeningExhibition(TRUE))
    {
        CustomHome_NotifyOpeningComplete(FALSE, "ホームハブへ進みます");
        CustomHome_OnSubOverlayClosed();
        return;
    }

    SyncColosseumUiBgm(FALSE);
    CustomColosseumUi_Publish();
    sUiState.dirty = FALSE;
    taskId = CreateTask(Task_CustomColosseumUi, 8);
    gTasks[taskId].data[0] = 1;
}

bool32 CustomColosseumUi_StartSparringFromBox(enum CustomColosseumFormat format, bool32 fromHomeHub)
{
    if (CustomColosseum_StartSparringBattle(format) != CUSTOM_COLOSSEUM_OK)
        return FALSE;

    CustomColosseum_PrepareCurrentBattle(NULL, NULL);
    memset(&sUiState, 0, sizeof(sUiState));
    sUiState.active = FALSE;
    sUiState.fromHomeHub = fromHomeHub ? TRUE : FALSE;
    sUiState.selectedCup = CUSTOM_COLOSSEUM_GATE;
    sUiState.selectedFormat = (u8)format;
    sUiState.selectedRank = CUSTOM_COLOSSEUM_RANK_STANDARD;
    sUiState.specialBattleKind = CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING;
    LaunchDirectSpecialBattle();
    return TRUE;
}

void CustomColosseumUi_ResumeInHome(void)
{
    u8 taskId;

    // Re-publish updated Intermission/Result state inside standalone CB2_PoketopiaHome.
    sUiState.fromHomeHub = TRUE;
    SyncColosseumUiBgm(TRUE);
    CustomColosseumUi_Publish();
    sUiState.dirty = FALSE;

    taskId = CreateTask(Task_CustomColosseumUi, 8);
    gTasks[taskId].data[0] = 1;
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM
