#include "global.h"
#include "battle.h"
#include "config_changes.h"
#include "item.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/balance.h"
#if CUSTOM_COLOSSEUM
#include "custom/colosseum.h"
#endif
#include "custom/mgba_ext.h"
#include "custom/passive.h"
#if CUSTOM_BATTLE_TEAM_PREVIEW
#include "custom/team_preview.h"
#endif

#if CUSTOM_MGBA_EXT

static EWRAM_DATA struct CustomMgbaExtPacket sCustomMgbaExtPacket = {0};
static EWRAM_DATA struct CustomMgbaBattleHudPacket sCustomMgbaBattleHudPacket = {0};
static EWRAM_DATA struct CustomMgbaBattleLivePacket sCustomMgbaBattleLivePacket = {0};
static EWRAM_DATA struct CustomMgbaBattleUiPacket sCustomMgbaBattleUiPacket = {0};
static EWRAM_DATA struct CustomMgbaQuestToastPacket sCustomMgbaQuestToastPacket = {0};
static EWRAM_DATA u16 sCustomMgbaAutoToastSeq = 0u;
static EWRAM_DATA struct CustomMgbaBattleMsgPacket sCustomMgbaBattleMsgPacket = {0};

/*
 * Mutually-exclusive 464-byte modal screen / synchronous RPC transfer union.
 * The host snapshots EWRAM synchronously inside the CTRL doorbell write, so
 * sharing one 464-byte transfer slot and one monotonic sequence counter across
 * non-overlapping modal screens reclaims 4,212 B of permanent EWRAM while
 * keeping the aliased header.sequence consistent across GetLast*Packet() reads.
 */
union CustomMgbaModalTransferBuf
{
    struct CustomMgbaTeamEditorPacket editor;
    struct CustomMgbaStatusEditorPacket status;
    struct CustomMgbaMoveEditorPacket move;
    struct CustomMgbaColosseumPacket colosseum;
    struct CustomMgbaPartyUiPacket partyUi;
    struct CustomMgbaScoutPacket scout;
    struct CustomMgbaAiSelectPacket aiSelect;
    struct CustomMgbaHomePacket home;
    struct CustomMgbaBoxUiPacket boxUi;
    struct CustomMgbaQuestUiPacket questUi;
    struct CustomMgbaOptionPacket optionMenu;
    struct CustomMgbaSummaryPacket summaryUi;
    struct CustomMgbaPartyPickerPacket partyPicker;
    struct CustomMgbaPokedexPacket pokedex;
    struct CustomMgbaItemUiPacket itemUi;
};

static EWRAM_DATA union CustomMgbaModalTransferBuf sCustomMgbaModalBuf = {0};
static EWRAM_DATA u32 sSeqModal = 0;
/* Independent 464 B HPTL buffer so async battle AI RPCs never collide with modal/HUD packets. */
static EWRAM_DATA struct CustomMgbaAiBattlePacket sCustomMgbaAiBattleBuf = {0};
static EWRAM_DATA u32 sSeqAiBattle = 0;
static EWRAM_DATA struct CustomMgbaDiagRecord sLastDiagEvent = {0};
#if TESTING
static EWRAM_DATA struct CustomMgbaDiagRecord sDiagEventHistory[CUSTOM_MGBA_DIAG_TEST_HISTORY_CAP] = {0};
static EWRAM_DATA u32 sDiagEventHistoryCount = 0u;
#endif

/* UTF-8 title byte arrays (stored raw to avoid preproc charmap translation). */
static const u8 sPocTitleUtf8[] = {
    /* "ポケトピア対戦施設  選出画面" in UTF-8 (counts are shown dynamically in column headers) */
    0xE3, 0x83, 0x9D, 0xE3, 0x82, 0xB1, 0xE3, 0x83, 0x88, 0xE3, 0x83, 0x94, 0xE3, 0x82, 0xA2,
    0xE5, 0xAF, 0xBE, 0xE6, 0x88, 0xA6, 0xE6, 0x96, 0xBD, 0xE8, 0xA8, 0xAD, 0x20, 0x20,
    0xE9, 0x81, 0xB8, 0xE5, 0x87, 0xBA, 0xE7, 0x94, 0xBB, 0xE9, 0x9D, 0xA2, 0x00
};

static bool32 IsArceusSpecies(enum Species species)
{
    // Arceus Normal (493) or any Plate form in the contiguous Arceus form range.
    if (species == SPECIES_ARCEUS_NORMAL)
        return TRUE;
    if (species >= SPECIES_ARCEUS_FIGHTING && species <= SPECIES_ARCEUS_FAIRY)
        return TRUE;

    return FALSE;
}

static bool32 IsSilvallySpecies(enum Species species)
{
    // Silvally Normal (773) or any Memory form in the contiguous Silvally form range.
    if (species == SPECIES_SILVALLY_NORMAL)
        return TRUE;
    if (species >= SPECIES_SILVALLY_FIGHTING && species <= SPECIES_SILVALLY_FAIRY)
        return TRUE;

    return FALSE;
}

/*
 * Maps a ROM stat index (STAT_ATK..STAT_SPDEF) to the HPT1 UI stat order
 * (1 = Atk, 2 = Def, 3 = SpA, 4 = SpD, 5 = Spe).
 *
 * Params:
 *   stat - ROM stat enum value.
 *
 * Returns:
 *   UI stat index 1..5, or 0 for HP / unknown values.
 */
static u8 RomStatToUiStat(enum Stat stat)
{
    switch (stat)
    {
    case STAT_ATK:   return 1;
    case STAT_DEF:   return 2;
    case STAT_SPATK: return 3;
    case STAT_SPDEF: return 4;
    case STAT_SPEED: return 5;
    default:         return 0;
    }
}

/*
 * Encodes nature up/down stats into CustomMgbaPreviewMon.typeDisplayPolicy bits 2..7.
 *
 * Params:
 *   nature - Effective nature (already mint-resolved by the caller).
 *
 * Returns:
 *   Bitfield to OR into typeDisplayPolicy; 0 for neutral or out-of-range natures.
 */
static u8 PackNatureBits(u32 nature)
{
    u8 up, down;

    // Treat out-of-range values and neutral natures as "no modifier".
    if (nature >= NUM_NATURES || gNaturesInfo[nature].statUp == gNaturesInfo[nature].statDown)
        return 0;

    up = RomStatToUiStat(gNaturesInfo[nature].statUp);
    down = RomStatToUiStat(gNaturesInfo[nature].statDown);

    // Pack both 3-bit fields above the 2-bit disclosure policy.
    return (u8)((up << CUSTOM_MGBA_PREVIEW_NATURE_UP_SHIFT) | (down << CUSTOM_MGBA_PREVIEW_NATURE_DOWN_SHIFT));
}

void CustomMgbaExt_RedactOpponentPreviewMon(struct CustomMgbaPreviewMon *mon)
{
    u8 policy;

    if (mon == NULL || mon->species == SPECIES_NONE)
        return;

    // Keep only the policy bits; opponents never carry nature data.
    policy = CUSTOM_MGBA_PREVIEW_POLICY(mon->typeDisplayPolicy);
    mon->typeDisplayPolicy = policy;

    // Held item, ability, moves, Tera type, and stats stay secret until battle starts.
    mon->item = ITEM_NONE;
    mon->ability = ABILITY_NONE;
    memset(mon->moves, 0, sizeof(mon->moves));
    mon->teraType = TYPE_NONE;
    memset(mon->stats, 0, sizeof(mon->stats));
    mon->selectionOrder = 0;

    // Collapse form-specific species and types so the renderer cannot leak Plate / Memory identity.
    if (policy == TYPE_DISPLAY_HIDDEN)
    {
        mon->species = (u16)GetBaseSpecies(mon->species);
        mon->type1 = TYPE_MYSTERY;
        mon->type2 = TYPE_MYSTERY;
    }
    else if (policy == TYPE_DISPLAY_BASE_ONLY)
    {
        mon->species = (u16)GetBaseSpecies(mon->species);
        mon->type1 = GetSpeciesType(mon->species, 0);
        mon->type2 = GetSpeciesType(mon->species, 1);
    }
}

static void CopyUtf8Bounded(u8 *dst, const u8 *src, u32 maxBytes)
{
    u32 i;

    // Guard against zero-length destination buffers.
    if (maxBytes == 0)
        return;

    // Copy raw UTF-8 bytes up to NUL or maxBytes - 1.
    for (i = 0; i + 1 < maxBytes && src[i] != 0; i++)
        dst[i] = src[i];
    dst[i] = 0;
}

/*
 * Synchronizes the live Balance/Bonus/Passive mode bitmask into the host-visible
 * extension register immediately before ringing the CTRL doorbell.
 *
 * Preconditions:
 *   SaveBlock3 pointers are initialized when CUSTOM_BALANCE is enabled.
 * Postconditions:
 *   REG_CUSTOM_MGBA_EXT_MODE holds bits 0..5 of CustomBalance_GetActiveModeMask()
 *   (or 0 when CUSTOM_BALANCE is compiled out or save data is invalid).
 */
static void SyncHostModeMask(void)
{
#if CUSTOM_BALANCE
    // Publish active runtime mode bits before CTRL snapshots EWRAM on the host.
    *REG_CUSTOM_MGBA_EXT_MODE = (u16)CustomBalance_GetActiveModeMask();
#else
    // Compiled-out Balance Mode always reports 0 so host tables stay vanilla.
    *REG_CUSTOM_MGBA_EXT_MODE = 0u;
#endif
}

static void CommitPacketToIo(u16 cmd)
{
    // Publish EWRAM address, sequence, and live mode mask before ringing CTRL.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaExtPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(sCustomMgbaExtPacket.sequence & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = cmd;
}

bool32 CustomMgbaExt_Probe(void)
{
    // Write probe magic; only a Poketopia-extended mGBA replies with ACK magic.
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_EXT_PROBE_MAGIC;
    return (*REG_CUSTOM_MGBA_EXT_CTRL == CUSTOM_MGBA_EXT_ACK_MAGIC);
}

u16 CustomMgbaExt_ReadVirtualKeys(void)
{
    if (!CustomMgbaExt_Probe())
        return 0;
    return *REG_CUSTOM_MGBA_EXT_VKEYS;
}

void CustomMgbaExt_ResolveOpenSheetTypes(enum Species species, enum Item item, u8 *outType1, u8 *outType2)
{
    u8 t1 = GetSpeciesType(species, 0);
    u8 t2 = GetSpeciesType(species, 1);

    // Under Open Team Sheet, held Plates/Memories expose Arceus and Silvally real types.
    if (item != ITEM_NONE)
    {
        enum HoldEffect holdEffect = GetItemHoldEffect(item);
        if ((IsArceusSpecies(species) && holdEffect == HOLD_EFFECT_PLATE)
         || (IsSilvallySpecies(species) && holdEffect == HOLD_EFFECT_MEMORY))
        {
            u32 sec = GetItemSecondaryId(item);
            if (sec != TYPE_NONE && sec < NUMBER_OF_MON_TYPES)
            {
                t1 = (u8)sec;
                t2 = (u8)sec;
            }
        }
    }

    if (outType1 != NULL)
        *outType1 = t1;
    if (outType2 != NULL)
        *outType2 = t2;
}

void CustomMgbaExt_FillPreviewMonFromPokemonEx(struct CustomMgbaPreviewMon *outMon, const struct Pokemon *mon, bool32 isOpponent, u8 selectionOrder, bool32 openSheet)
{
    struct Pokemon copy;
    enum Species species;
    enum Item item;

    if (outMon == NULL)
        return;

    memset(outMon, 0, sizeof(*outMon));
    if (mon == NULL)
        return;

    copy = *mon;
    species = GetMonData(&copy, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData(&copy, MON_DATA_IS_EGG))
        return;

    item = (enum Item)GetMonData(&copy, MON_DATA_HELD_ITEM);
    outMon->species = (u16)species;
    outMon->item = (u16)item;
    outMon->ability = (u16)GetMonAbility(&copy);
    outMon->moves[0] = (u16)GetMonData(&copy, MON_DATA_MOVE1);
    outMon->moves[1] = (u16)GetMonData(&copy, MON_DATA_MOVE2);
    outMon->moves[2] = (u16)GetMonData(&copy, MON_DATA_MOVE3);
    outMon->moves[3] = (u16)GetMonData(&copy, MON_DATA_MOVE4);
    outMon->level = (u8)GetMonData(&copy, MON_DATA_LEVEL);
    outMon->teraType = (u8)GetMonData(&copy, MON_DATA_TERA_TYPE);
    outMon->type1 = GetSpeciesType(species, 0);
    outMon->type2 = GetSpeciesType(species, 1);
    outMon->typeDisplayPolicy = (u8)((isOpponent && !openSheet) ? CustomMgbaExt_GetTypeDisplayPolicy(species) : TYPE_DISPLAY_PUBLIC);
    outMon->selectionOrder = isOpponent ? 0 : selectionOrder;
    outMon->stats[0] = (u16)GetMonData(&copy, MON_DATA_MAX_HP);
    outMon->stats[1] = (u16)GetMonData(&copy, MON_DATA_ATK);
    outMon->stats[2] = (u16)GetMonData(&copy, MON_DATA_DEF);
    outMon->stats[3] = (u16)GetMonData(&copy, MON_DATA_SPATK);
    outMon->stats[4] = (u16)GetMonData(&copy, MON_DATA_SPDEF);
    outMon->stats[5] = (u16)GetMonData(&copy, MON_DATA_SPEED);

    if (isOpponent)
    {
        if (!openSheet)
        {
            // Closed Sheet: strip every hidden field at the source and apply Arceus/Silvally policy.
            CustomMgbaExt_RedactOpponentPreviewMon(outMon);
            return;
        }

        // Open Sheet: reveal Plate/Memory types, item, ability, moves, Tera, and mint nature,
        // while strictly zeroing stats[6] so EV/IV spreads remain hidden.
        CustomMgbaExt_ResolveOpenSheetTypes(species, item, &outMon->type1, &outMon->type2);
        memset(outMon->stats, 0, sizeof(outMon->stats));
        outMon->typeDisplayPolicy = (u8)(TYPE_DISPLAY_PUBLIC | PackNatureBits(GetMonData(&copy, MON_DATA_HIDDEN_NATURE)));
        return;
    }

    // Player entries: pack the effective (mint-aware) nature into the spare policy bits.
    outMon->typeDisplayPolicy |= PackNatureBits(GetMonData(&copy, MON_DATA_HIDDEN_NATURE));
}

void CustomMgbaExt_FillPreviewMonFromPokemon(struct CustomMgbaPreviewMon *outMon, const struct Pokemon *mon, bool32 isOpponent, u8 selectionOrder)
{
    CustomMgbaExt_FillPreviewMonFromPokemonEx(outMon, mon, isOpponent, selectionOrder, FALSE);
}

void CustomMgbaExt_PublishTeamPreviewFromParties(const struct Pokemon *playerParty, u8 playerCount, const struct Pokemon *opponentParty, u8 opponentCount, const u8 *playerSelectionOrder, u8 focusSide, u8 focusSlot, enum CustomMgbaDetailTab tab, u8 pickCount, const u8 *titleUtf8)
{
    u32 i;
    const u8 *resolvedTitle;

    if (playerCount > PARTY_SIZE)
        playerCount = PARTY_SIZE;
    if (opponentCount > PARTY_SIZE)
        opponentCount = PARTY_SIZE;
    if (focusSide > 1)
        focusSide = 0;
    if (focusSlot >= PARTY_SIZE)
        focusSlot = PARTY_SIZE - 1;
    if (pickCount == 0 || pickCount > PARTY_SIZE)
        pickCount = 4;

    resolvedTitle = titleUtf8;
    if (resolvedTitle == NULL)
        resolvedTitle = sPocTitleUtf8;

    sCustomMgbaExtPacket.magic = CUSTOM_MGBA_EXT_PKT_MAGIC;
    sCustomMgbaExtPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaExtPacket.screenId = CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4;
    sCustomMgbaExtPacket.sequence++;
    sCustomMgbaExtPacket.focusSide = focusSide;
    sCustomMgbaExtPacket.focusSlot = focusSlot;
    sCustomMgbaExtPacket.detailTab = (u8)tab;
    sCustomMgbaExtPacket.pickCount = pickCount;
    CopyUtf8Bounded(sCustomMgbaExtPacket.titleUtf8, resolvedTitle, sizeof(sCustomMgbaExtPacket.titleUtf8));
    sCustomMgbaExtPacket.allowedGimmickMask = 0u;
    sCustomMgbaExtPacket.previewTimerFlags = 0u;
    sCustomMgbaExtPacket.previewTimerTenths = 0u;
    sCustomMgbaExtPacket.roundFlags = 0u;
    sCustomMgbaExtPacket.roundNumber = 0u;
    sCustomMgbaExtPacket.roundTotal = 0u;
    sCustomMgbaExtPacket.roundReserved = 0u;

    {
        bool32 openSheet = FALSE;
#if CUSTOM_COLOSSEUM
        const struct CustomColosseumRunState *run = CustomColosseum_GetRunState();
        if (run != NULL && run->runActive)
        {
            sCustomMgbaExtPacket.allowedGimmickMask = (u8)(CUSTOM_MGBA_PREVIEW_GIMMICK_EXPLICIT | (run->activeGimmickMask & 0x7Fu));
            // Populate Colosseum round/sheet/BO3 metadata; keep Opening/Sparring distinct.
            if (run->specialBattleKind == CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE)
            {
                const struct CustomColosseumOpponentDef *activeOpp = CustomColosseum_GetActiveOpponentVariantDef();
                u8 flags = CUSTOM_MGBA_PREVIEW_ROUND_ACTIVE;

                openSheet = CustomColosseum_IsCurrentRoundOpenSheet();
                if (CustomColosseum_IsLeaderBattleIndex(
                        run->battleIndex,
                        (enum CustomColosseumMatchFormat)run->matchFormat)
                 || (activeOpp != NULL && activeOpp->isLeader))
                    flags |= CUSTOM_MGBA_PREVIEW_ROUND_LEADER;
                if (run->activeBattleIsRetry)
                    flags |= CUSTOM_MGBA_PREVIEW_ROUND_RETRY;
                if (openSheet)
                    flags |= CUSTOM_MGBA_PREVIEW_ROUND_OPEN_SHEET;
                if (CustomColosseum_IsCurrentRoundBo3())
                    flags |= CUSTOM_MGBA_PREVIEW_ROUND_BO3;

                sCustomMgbaExtPacket.roundFlags = flags;
                sCustomMgbaExtPacket.roundNumber = (u8)(run->battleIndex + 1u);
                sCustomMgbaExtPacket.roundTotal = CustomColosseum_GetTotalBattlesInRun();
                sCustomMgbaExtPacket.roundReserved = CUSTOM_MGBA_PREVIEW_PACK_BO3_META(
                    run->bo3PlayerWins,
                    run->bo3OppWins,
                    run->bo3GameIndex,
                    run->sheetMode);
            }
            else
            {
                sCustomMgbaExtPacket.roundFlags = CUSTOM_MGBA_PREVIEW_ROUND_SPECIAL;
            }
        }
#endif
#if CUSTOM_BATTLE_TEAM_PREVIEW
        CustomTeamPreview_GetTimerHudSnapshot(&sCustomMgbaExtPacket.previewTimerTenths, &sCustomMgbaExtPacket.previewTimerFlags);
#endif

        {
            u8 playerPassiveMask = CustomPassive_ComputePlayerEligibleMask(playerParty, playerCount);
            u8 oppPassiveMask = 0u;

            if (CustomPassive_IsEnabled())
            {
#if CUSTOM_COLOSSEUM
                if (run != NULL && run->runActive)
                    oppPassiveMask = run->oppPassiveEligibleMask;
                else
#endif
                if (CustomPassive_IsAllUnlockedMode())
                    oppPassiveMask = 0x3Fu;
            }

            for (i = 0; i < PARTY_SIZE; i++)
            {
                u8 order = (playerSelectionOrder != NULL) ? (u8)(playerSelectionOrder[i] & CUSTOM_MGBA_PREVIEW_ORDER_MASK) : 0u;
                if (playerParty != NULL && i < playerCount)
                {
                    CustomMgbaExt_FillPreviewMonFromPokemonEx(&sCustomMgbaExtPacket.playerParty[i], &playerParty[i], FALSE, order, openSheet);
                    if ((playerPassiveMask & (1u << i)) != 0u)
                        sCustomMgbaExtPacket.playerParty[i].selectionOrder |= CUSTOM_MGBA_PREVIEW_PASSIVE_FLAG;
                }
                else
                {
                    memset(&sCustomMgbaExtPacket.playerParty[i], 0, sizeof(sCustomMgbaExtPacket.playerParty[i]));
                }

                if (opponentParty != NULL && i < opponentCount)
                {
                    CustomMgbaExt_FillPreviewMonFromPokemonEx(&sCustomMgbaExtPacket.opponentParty[i], &opponentParty[i], TRUE, 0, openSheet);
                    // Stamp per-mon PAS badge bit (Open Sheet renderer also looks up exact passive name).
                    if (sCustomMgbaExtPacket.opponentParty[i].species != SPECIES_NONE
                     && (oppPassiveMask & (1u << i)) != 0u)
                        sCustomMgbaExtPacket.opponentParty[i].selectionOrder |= CUSTOM_MGBA_PREVIEW_PASSIVE_FLAG;
                }
                else
                {
                    memset(&sCustomMgbaExtPacket.opponentParty[i], 0, sizeof(sCustomMgbaExtPacket.opponentParty[i]));
                }
            }
        }
    }

    CommitPacketToIo(CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4);
}

enum TypeDisplayPolicy CustomMgbaExt_GetTypeDisplayPolicy(enum Species species)
{
    // Hide Arceus type so Plate identity remains part of battle mindgames.
    if (IsArceusSpecies(species))
        return TYPE_DISPLAY_HIDDEN;

    // Show base Normal type only for Silvally so Memory-driven type stays concealed.
    if (IsSilvallySpecies(species))
        return TYPE_DISPLAY_BASE_ONLY;

    // Urshifu styles and all standard species disclose their real types to prevent quiz friction.
    return TYPE_DISPLAY_PUBLIC;
}

void CustomMgbaExt_PublishTeamPreviewDemo(u8 focusSide, u8 focusSlot, enum CustomMgbaDetailTab tab)
{
    static const struct CustomMgbaPreviewMon sDemoPlayer[6] = {
        {
            .species = SPECIES_KORAIDON,
            .item = ITEM_CLEAR_AMULET,
            .ability = ABILITY_ORICHALCUM_PULSE,
            .moves = { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_FIRE,
            .type1 = TYPE_FIGHTING,
            .type2 = TYPE_DRAGON,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 1,
            .stats = { 176, 187, 135, 94, 120, 205 },
        },
        {
            .species = SPECIES_FLUTTER_MANE,
            .item = ITEM_FOCUS_SASH,
            .ability = ABILITY_PROTOSYNTHESIS,
            .moves = { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_FAIRY,
            .type1 = TYPE_GHOST,
            .type2 = TYPE_FAIRY,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 2,
            .stats = { 131, 67, 75, 187, 155, 205 },
        },
        {
            .species = SPECIES_INCINEROAR,
            .item = ITEM_SITRUS_BERRY,
            .ability = ABILITY_INTIMIDATE,
            .moves = { MOVE_FAKE_OUT, MOVE_FLARE_BLITZ, MOVE_PARTING_SHOT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_GRASS,
            .type1 = TYPE_FIRE,
            .type2 = TYPE_DARK,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 0,
            .stats = { 202, 136, 130, 90, 136, 80 },
        },
        {
            .species = SPECIES_RILLABOOM,
            .item = ITEM_ASSAULT_VEST,
            .ability = ABILITY_GRASSY_SURGE,
            .moves = { MOVE_FAKE_OUT, MOVE_PROTECT, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_FIRE,
            .type1 = TYPE_GRASS,
            .type2 = TYPE_GRASS,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 0,
            .stats = { 207, 176, 110, 72, 102, 105 },
        },
        {
            .species = SPECIES_URSHIFU_RAPID_STRIKE,
            .item = ITEM_CHOICE_SCARF,
            .ability = ABILITY_UNSEEN_FIST,
            .moves = { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_WATER,
            .type1 = TYPE_FIGHTING,
            .type2 = TYPE_WATER,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 0,
            .stats = { 176, 182, 120, 74, 80, 163 },
        },
        {
            .species = SPECIES_AMOONGUSS,
            .item = ITEM_ROCKY_HELMET,
            .ability = ABILITY_REGENERATOR,
            .moves = { MOVE_PROTECT, MOVE_PROTECT, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_WATER,
            .type1 = TYPE_GRASS,
            .type2 = TYPE_POISON,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 0,
            .stats = { 221, 94, 134, 105, 101, 31 },
        },
    };

    static const struct CustomMgbaPreviewMon sDemoOpponent[6] = {
        {
            .species = SPECIES_ARCEUS_FAIRY,
            .item = ITEM_PIXIE_PLATE,
            .ability = ABILITY_MULTITYPE,
            .moves = { MOVE_JUDGMENT, MOVE_EXTREME_SPEED, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_FAIRY,
            .type1 = TYPE_FAIRY,
            .type2 = TYPE_FAIRY,
            .typeDisplayPolicy = TYPE_DISPLAY_HIDDEN,
            .selectionOrder = 0,
            .stats = { 227, 140, 140, 172, 140, 156 },
        },
        {
            .species = SPECIES_URSHIFU_RAPID_STRIKE,
            .item = ITEM_FOCUS_SASH,
            .ability = ABILITY_UNSEEN_FIST,
            .moves = { MOVE_SURGING_STRIKES, MOVE_CLOSE_COMBAT, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_WATER,
            .type1 = TYPE_FIGHTING,
            .type2 = TYPE_WATER,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 0,
            .stats = { 176, 182, 120, 74, 80, 163 },
        },
        {
            .species = SPECIES_URSHIFU_SINGLE_STRIKE,
            .item = ITEM_CHOICE_BAND,
            .ability = ABILITY_UNSEEN_FIST,
            .moves = { MOVE_WICKED_BLOW, MOVE_CLOSE_COMBAT, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_DARK,
            .type1 = TYPE_FIGHTING,
            .type2 = TYPE_DARK,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 0,
            .stats = { 176, 182, 120, 74, 80, 163 },
        },
        {
            .species = SPECIES_MIRAIDON,
            .item = ITEM_CHOICE_SPECS,
            .ability = ABILITY_HADRON_ENGINE,
            .moves = { MOVE_PROTECT, MOVE_PROTECT, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_ELECTRIC,
            .type1 = TYPE_ELECTRIC,
            .type2 = TYPE_DRAGON,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 0,
            .stats = { 176, 94, 120, 187, 135, 205 },
        },
        {
            .species = SPECIES_SILVALLY_FAIRY,
            .item = ITEM_FAIRY_MEMORY,
            .ability = ABILITY_RKS_SYSTEM,
            .moves = { MOVE_PARTING_SHOT, MOVE_PROTECT, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_NORMAL,
            .type1 = TYPE_FAIRY,
            .type2 = TYPE_FAIRY,
            .typeDisplayPolicy = TYPE_DISPLAY_BASE_ONLY,
            .selectionOrder = 0,
            .stats = { 170, 115, 115, 115, 115, 147 },
        },
        {
            .species = SPECIES_CHIEN_PAO,
            .item = ITEM_FOCUS_SASH,
            .ability = ABILITY_SWORD_OF_RUIN,
            .moves = { MOVE_PROTECT, MOVE_PROTECT, MOVE_PROTECT, MOVE_PROTECT },
            .level = 50,
            .teraType = TYPE_GHOST,
            .type1 = TYPE_DARK,
            .type2 = TYPE_ICE,
            .typeDisplayPolicy = TYPE_DISPLAY_PUBLIC,
            .selectionOrder = 0,
            .stats = { 155, 172, 100, 99, 85, 205 },
        },
    };

    // Clamp caller indices so the host never receives out-of-bounds slot selectors.
    if (focusSide > 1)
        focusSide = 0;
    if (focusSlot > 5)
        focusSlot = 5;

    // Populate versioned header and UTF-8 title.
    sCustomMgbaExtPacket.magic = CUSTOM_MGBA_EXT_PKT_MAGIC;
    sCustomMgbaExtPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaExtPacket.screenId = CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4;
    sCustomMgbaExtPacket.sequence++;
    sCustomMgbaExtPacket.focusSide = focusSide;
    sCustomMgbaExtPacket.focusSlot = focusSlot;
    sCustomMgbaExtPacket.detailTab = (u8)tab;
    sCustomMgbaExtPacket.pickCount = 4;
    CopyUtf8Bounded(sCustomMgbaExtPacket.titleUtf8, sPocTitleUtf8, sizeof(sCustomMgbaExtPacket.titleUtf8));
    // Clear live-battle metadata so demo packets never retain stale timer or Colosseum round flags.
    sCustomMgbaExtPacket.allowedGimmickMask = 0u;
    sCustomMgbaExtPacket.previewTimerFlags = 0u;
    sCustomMgbaExtPacket.previewTimerTenths = 0u;
    sCustomMgbaExtPacket.roundFlags = 0u;
    sCustomMgbaExtPacket.roundNumber = 0u;
    sCustomMgbaExtPacket.roundTotal = 0u;
    sCustomMgbaExtPacket.roundReserved = 0u;

    // Populate player and opponent parties, applying runtime type-disclosure policy to opponent slots.
    for (u32 i = 0; i < 6; i++)
    {
        sCustomMgbaExtPacket.playerParty[i] = sDemoPlayer[i];
        sCustomMgbaExtPacket.opponentParty[i] = sDemoOpponent[i];
        sCustomMgbaExtPacket.opponentParty[i].typeDisplayPolicy =
            (u8)CustomMgbaExt_GetTypeDisplayPolicy(sDemoOpponent[i].species);
        CustomMgbaExt_RedactOpponentPreviewMon(&sCustomMgbaExtPacket.opponentParty[i]);
    }

    // Ring unused I/O doorbell register to notify host.
    CommitPacketToIo(CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4);
}

void CustomMgbaExt_HideOverlay(void)
{
    // Clear active screen ID and commit hide command to host.
    sCustomMgbaExtPacket.screenId = CUSTOM_MGBA_CMD_HIDE;
    sCustomMgbaExtPacket.sequence++;
    CommitPacketToIo(CUSTOM_MGBA_CMD_HIDE);
}

const struct CustomMgbaExtPacket *CustomMgbaExt_GetLastPacket(void)
{
    // Returns pointer to static EWRAM buffer populated by PublishTeamPreviewDemo / HideOverlay.
    return &sCustomMgbaExtPacket;
}

void CustomMgbaExt_PublishTeamEditor(const struct CustomMgbaTeamEditorPacket *pkt)
{
    u32 nextSeq;

    if (pkt == NULL)
        return;

    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.editor = *pkt;
    sCustomMgbaModalBuf.editor.magic = CUSTOM_MGBA_EXT_EDITOR_PKT_MAGIC;
    sCustomMgbaModalBuf.editor.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.editor.screenId = CUSTOM_MGBA_CMD_TEAM_EDITOR_V1;
    sCustomMgbaModalBuf.editor.sequence = nextSeq;

    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.editor;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_TEAM_EDITOR_V1;
}

const struct CustomMgbaTeamEditorPacket *CustomMgbaExt_GetLastEditorPacket(void)
{
    return &sCustomMgbaModalBuf.editor;
}

void CustomMgbaExt_PublishStatusEditor(const struct CustomMgbaStatusEditorPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPT3 v1 header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.status = *pkt;
    sCustomMgbaModalBuf.status.magic = CUSTOM_MGBA_EXT_STATUS_PKT_MAGIC;
    sCustomMgbaModalBuf.status.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.status.screenId = CUSTOM_MGBA_CMD_STATUS_EDITOR_V1;
    sCustomMgbaModalBuf.status.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.status;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_STATUS_EDITOR_V1;
}

const struct CustomMgbaStatusEditorPacket *CustomMgbaExt_GetLastStatusEditorPacket(void)
{
    // Returns static EWRAM HPT3 buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.status;
}

void CustomMgbaExt_PublishMoveEditor(const struct CustomMgbaMoveEditorPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPT4 v1 header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.move = *pkt;
    sCustomMgbaModalBuf.move.magic = CUSTOM_MGBA_EXT_MOVE_PKT_MAGIC;
    sCustomMgbaModalBuf.move.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.move.screenId = CUSTOM_MGBA_CMD_MOVE_EDITOR_V1;
    sCustomMgbaModalBuf.move.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.move;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_MOVE_EDITOR_V1;
}

const struct CustomMgbaMoveEditorPacket *CustomMgbaExt_GetLastMoveEditorPacket(void)
{
    // Returns static EWRAM HPT4 buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.move;
}

void CustomMgbaExt_PublishBattleHud(const struct CustomMgbaBattleHudPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPT5 v1 header invariants.
    nextSeq = sCustomMgbaBattleHudPacket.sequence + 1u;
    sCustomMgbaBattleHudPacket = *pkt;
    sCustomMgbaBattleHudPacket.magic = CUSTOM_MGBA_EXT_BATTLE_HUD_MAGIC;
    sCustomMgbaBattleHudPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaBattleHudPacket.screenId = CUSTOM_MGBA_CMD_BATTLE_HUD_V1;
    sCustomMgbaBattleHudPacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaBattleHudPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_BATTLE_HUD_V1;
}

const struct CustomMgbaBattleHudPacket *CustomMgbaExt_GetLastBattleHudPacket(void)
{
    // Returns static EWRAM HPT5 buffer for host inspection and unit tests.
    return &sCustomMgbaBattleHudPacket;
}

void CustomMgbaExt_PublishBattleLive(const struct CustomMgbaBattleLivePacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPT6 v1 header invariants.
    nextSeq = sCustomMgbaBattleLivePacket.sequence + 1u;
    sCustomMgbaBattleLivePacket = *pkt;
    sCustomMgbaBattleLivePacket.magic = CUSTOM_MGBA_EXT_BATTLE_LIVE_MAGIC;
    sCustomMgbaBattleLivePacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaBattleLivePacket.screenId = CUSTOM_MGBA_CMD_BATTLE_LIVE_V1;
    sCustomMgbaBattleLivePacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaBattleLivePacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_BATTLE_LIVE_V1;
}

const struct CustomMgbaBattleLivePacket *CustomMgbaExt_GetLastBattleLivePacket(void)
{
    // Returns static EWRAM HPT6 buffer for host inspection and unit tests.
    return &sCustomMgbaBattleLivePacket;
}

void CustomMgbaExt_PublishColosseum(const struct CustomMgbaColosseumPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPT7 v1 header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.colosseum = *pkt;
    sCustomMgbaModalBuf.colosseum.magic = CUSTOM_MGBA_EXT_COLOSSEUM_MAGIC;
    sCustomMgbaModalBuf.colosseum.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.colosseum.screenId = CUSTOM_MGBA_CMD_COLOSSEUM_V1;
    sCustomMgbaModalBuf.colosseum.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.colosseum;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_COLOSSEUM_V1;
}

const struct CustomMgbaColosseumPacket *CustomMgbaExt_GetLastColosseumPacket(void)
{
    // Returns static EWRAM HPT7 buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.colosseum;
}

void CustomMgbaExt_PublishBattleUi(const struct CustomMgbaBattleUiPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPT8 v1 header invariants.
    nextSeq = sCustomMgbaBattleUiPacket.sequence + 1u;
    sCustomMgbaBattleUiPacket = *pkt;
    sCustomMgbaBattleUiPacket.magic = CUSTOM_MGBA_EXT_BATTLE_UI_MAGIC;
    sCustomMgbaBattleUiPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaBattleUiPacket.screenId = CUSTOM_MGBA_CMD_BATTLE_UI_V1;
    sCustomMgbaBattleUiPacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaBattleUiPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_BATTLE_UI_V1;
}

const struct CustomMgbaBattleUiPacket *CustomMgbaExt_GetLastBattleUiPacket(void)
{
    // Returns static EWRAM HPT8 buffer for host inspection and unit tests.
    return &sCustomMgbaBattleUiPacket;
}

void CustomMgbaExt_PublishPartyUi(const struct CustomMgbaPartyUiPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPT9 v1 header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.partyUi = *pkt;
    sCustomMgbaModalBuf.partyUi.magic = CUSTOM_MGBA_EXT_PARTY_UI_MAGIC;
    sCustomMgbaModalBuf.partyUi.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.partyUi.screenId = CUSTOM_MGBA_CMD_PARTY_UI_V1;
    sCustomMgbaModalBuf.partyUi.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.partyUi;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_PARTY_UI_V1;
}

const struct CustomMgbaPartyUiPacket *CustomMgbaExt_GetLastPartyUiPacket(void)
{
    // Returns static EWRAM HPT9 buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.partyUi;
}

void CustomMgbaExt_PublishScout(const struct CustomMgbaScoutPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPTA v1 header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.scout = *pkt;
    sCustomMgbaModalBuf.scout.magic = CUSTOM_MGBA_EXT_SCOUT_MAGIC;
    sCustomMgbaModalBuf.scout.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.scout.screenId = CUSTOM_MGBA_CMD_SCOUT_V1;
    sCustomMgbaModalBuf.scout.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.scout;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_SCOUT_V1;
}

const struct CustomMgbaScoutPacket *CustomMgbaExt_GetLastScoutPacket(void)
{
    // Returns static EWRAM HPTA buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.scout;
}

bool32 CustomMgbaExt_RequestAiTeamSelect(const struct CustomMgbaAiSelectPacket *req,
                                         struct CustomMgbaAiSelectPacket *outResp)
{
    u32 nextSeq;
    u8 status;

    // Guard against NULL request or non-extended emulator/hardware.
    if (req == NULL)
        return FALSE;

    // Copy request into static EWRAM transfer buffer and enforce HPTB v1 header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.aiSelect = *req;
    sCustomMgbaModalBuf.aiSelect.magic = CUSTOM_MGBA_EXT_AI_SELECT_MAGIC;
    sCustomMgbaModalBuf.aiSelect.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.aiSelect.commandId = CUSTOM_MGBA_CMD_AI_SELECT_V1;
    sCustomMgbaModalBuf.aiSelect.sequence = nextSeq;
    sCustomMgbaModalBuf.aiSelect.outStatus = CUSTOM_MGBA_AI_SELECT_STATUS_PENDING;
    sCustomMgbaModalBuf.aiSelect.outCount = 0u;
    memset(sCustomMgbaModalBuf.aiSelect.outIndices, 0, sizeof(sCustomMgbaModalBuf.aiSelect.outIndices));

    // Skip doorbell when host extension is absent so stock mGBA / hardware stays untouched.
    if (!CustomMgbaExt_Probe())
    {
        if (outResp != NULL)
            *outResp = sCustomMgbaModalBuf.aiSelect;
        return FALSE;
    }

    // Compiler barrier ensures every EWRAM write is visible before ringing CTRL,
    // and prevents caching outStatus across the synchronous host write-back.
    __asm__ volatile("" ::: "memory");
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.aiSelect;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_AI_SELECT_V1;
    __asm__ volatile("" ::: "memory");

    status = *(volatile const u8 *)&sCustomMgbaModalBuf.aiSelect.outStatus;
    if (outResp != NULL)
        *outResp = sCustomMgbaModalBuf.aiSelect;

    // Succeed only when the host explicitly wrote CUSTOM_MGBA_AI_SELECT_STATUS_OK.
    return (status == CUSTOM_MGBA_AI_SELECT_STATUS_OK);
}

const struct CustomMgbaAiSelectPacket *CustomMgbaExt_GetLastAiSelectPacket(void)
{
    // Returns static EWRAM HPTB buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.aiSelect;
}

void CustomMgbaExt_PublishHome(const struct CustomMgbaHomePacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPTC v1 header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.home = *pkt;
    sCustomMgbaModalBuf.home.magic = CUSTOM_MGBA_EXT_HOME_MAGIC;
    sCustomMgbaModalBuf.home.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.home.screenId = CUSTOM_MGBA_CMD_HOME_V1;
    sCustomMgbaModalBuf.home.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.home;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_HOME_V1;
}

const struct CustomMgbaHomePacket *CustomMgbaExt_GetLastHomePacket(void)
{
    // Returns static EWRAM HPTC buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.home;
}

void CustomMgbaExt_PublishBoxUi(const struct CustomMgbaBoxUiPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPTD v1 header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.boxUi = *pkt;
    sCustomMgbaModalBuf.boxUi.magic = CUSTOM_MGBA_EXT_BOX_UI_MAGIC;
    sCustomMgbaModalBuf.boxUi.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.boxUi.screenId = CUSTOM_MGBA_CMD_BOX_UI_V1;
    sCustomMgbaModalBuf.boxUi.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.boxUi;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_BOX_UI_V1;
}

const struct CustomMgbaBoxUiPacket *CustomMgbaExt_GetLastBoxUiPacket(void)
{
    // Returns static EWRAM HPTD buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.boxUi;
}

void CustomMgbaExt_PublishQuestUi(const struct CustomMgbaQuestUiPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPTE v1 header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.questUi = *pkt;
    sCustomMgbaModalBuf.questUi.magic = CUSTOM_MGBA_EXT_QUEST_UI_MAGIC;
    sCustomMgbaModalBuf.questUi.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.questUi.screenId = CUSTOM_MGBA_CMD_QUEST_UI_V1;
    sCustomMgbaModalBuf.questUi.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.questUi;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_QUEST_UI_V1;
}

const struct CustomMgbaQuestUiPacket *CustomMgbaExt_GetLastQuestUiPacket(void)
{
    // Returns static EWRAM HPTE buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.questUi;
}

void CustomMgbaExt_PublishQuestToast(const struct CustomMgbaQuestToastPacket *pkt)
{
    // Ignore NULL or empty toast batches without disturbing EWRAM or I/O.
    if (pkt == NULL || pkt->count == 0)
        return;

    // Copy 64-byte HPTF toast batch and stamp header invariants (non-modal overlay).
    sCustomMgbaQuestToastPacket = *pkt;
    if (sCustomMgbaQuestToastPacket.batchSeq == 0u)
    {
        // Auto-allocate high-bit batchSeq so passive unlock toasts never collide with quest batchSeq 1..N.
        sCustomMgbaAutoToastSeq++;
        if (sCustomMgbaAutoToastSeq == 0u)
            sCustomMgbaAutoToastSeq = 1u;
        sCustomMgbaQuestToastPacket.batchSeq = (u16)(0x8000u | (sCustomMgbaAutoToastSeq & 0x7FFFu));
    }
    sCustomMgbaQuestToastPacket.magic = CUSTOM_MGBA_EXT_QUEST_TOAST_MAGIC;
    sCustomMgbaQuestToastPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaQuestToastPacket.screenId = CUSTOM_MGBA_CMD_QUEST_TOAST_V1;
    if (sCustomMgbaQuestToastPacket.count > CUSTOM_MGBA_QUEST_TOAST_MAX)
        sCustomMgbaQuestToastPacket.count = CUSTOM_MGBA_QUEST_TOAST_MAX;

    // Ring non-modal HPTF doorbell so host appends batch without altering activeScreen.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaQuestToastPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = sCustomMgbaQuestToastPacket.batchSeq;
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_QUEST_TOAST_V1;
}

const struct CustomMgbaQuestToastPacket *CustomMgbaExt_GetLastQuestToastPacket(void)
{
    // Returns static EWRAM HPTF buffer for host inspection and unit tests.
    return &sCustomMgbaQuestToastPacket;
}

void CustomMgbaExt_PublishBattleMsg(const struct CustomMgbaBattleMsgPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy 464-byte HPTG packet into EWRAM transfer buffer and enforce invariants.
    nextSeq = sCustomMgbaBattleMsgPacket.sequence + 1u;
    sCustomMgbaBattleMsgPacket = *pkt;
    sCustomMgbaBattleMsgPacket.magic = CUSTOM_MGBA_EXT_BATTLE_MSG_MAGIC;
    sCustomMgbaBattleMsgPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaBattleMsgPacket.screenId = CUSTOM_MGBA_CMD_BATTLE_MSG_V1;
    sCustomMgbaBattleMsgPacket.sequence = nextSeq;

    // Ring non-modal HPTG doorbell so host renders Japanese battle narration cleanly.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaBattleMsgPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_BATTLE_MSG_V1;
}

const struct CustomMgbaBattleMsgPacket *CustomMgbaExt_GetLastBattleMsgPacket(void)
{
    // Returns static EWRAM HPTG buffer for host inspection and unit tests.
    return &sCustomMgbaBattleMsgPacket;
}

void CustomMgbaExt_PublishOptionMenu(const struct CustomMgbaOptionPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy 464-byte HPTH packet into shared modal EWRAM union and stamp header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.optionMenu = *pkt;
    sCustomMgbaModalBuf.optionMenu.magic = CUSTOM_MGBA_EXT_OPTION_MAGIC;
    sCustomMgbaModalBuf.optionMenu.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.optionMenu.screenId = CUSTOM_MGBA_CMD_OPTION_MENU_V1;
    sCustomMgbaModalBuf.optionMenu.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the HPTH CTRL doorbell.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.optionMenu;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_OPTION_MENU_V1;
}

const struct CustomMgbaOptionPacket *CustomMgbaExt_GetLastOptionPacket(void)
{
    // Returns static EWRAM HPTH buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.optionMenu;
}

void CustomMgbaExt_PublishSummaryUi(const struct CustomMgbaSummaryPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy 464-byte HPTI packet into shared modal EWRAM union and stamp header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.summaryUi = *pkt;
    sCustomMgbaModalBuf.summaryUi.magic = CUSTOM_MGBA_EXT_SUMMARY_MAGIC;
    sCustomMgbaModalBuf.summaryUi.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.summaryUi.screenId = CUSTOM_MGBA_CMD_SUMMARY_UI_V1;
    sCustomMgbaModalBuf.summaryUi.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the HPTI CTRL doorbell.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.summaryUi;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_SUMMARY_UI_V1;
}

const struct CustomMgbaSummaryPacket *CustomMgbaExt_GetLastSummaryPacket(void)
{
    // Returns static EWRAM HPTI buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.summaryUi;
}

/*
 * Copies a populated 464-byte HPTJ Party Picker packet into the shared modal
 * EWRAM union and commits it to the Poketopia mGBA host.
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 * Preconditions:
 *   None (safe to call on stock mGBA; I/O writes are ignored when unprobed).
 * Postconditions:
 *   sCustomMgbaModalBuf.partyPicker holds the stamped packet with incremented sequence.
 */
void CustomMgbaExt_PublishPartyPicker(const struct CustomMgbaPartyPickerPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy 464-byte HPTJ packet into shared modal EWRAM union and stamp header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.partyPicker = *pkt;
    sCustomMgbaModalBuf.partyPicker.magic = CUSTOM_MGBA_EXT_PARTY_PICKER_MAGIC;
    sCustomMgbaModalBuf.partyPicker.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.partyPicker.screenId = CUSTOM_MGBA_CMD_PARTY_PICKER_V1;
    sCustomMgbaModalBuf.partyPicker.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the HPTJ CTRL doorbell.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.partyPicker;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_PARTY_PICKER_V1;
}

/*
 * Returns a read-only pointer to the most recently published HPTJ packet.
 *
 * Postconditions:
 *   Returned pointer aliases static EWRAM modal buffer (valid until next modal publish).
 */
const struct CustomMgbaPartyPickerPacket *CustomMgbaExt_GetLastPartyPickerPacket(void)
{
    // Returns static EWRAM HPTJ buffer for host inspection and unit tests.
    return &sCustomMgbaModalBuf.partyPicker;
}

void CustomMgbaExt_EmitDiagEvent(enum CustomMgbaDiagEvent eventId, u8 detail, u16 arg1)
{
    // Always record the latest payload in EWRAM so headless unit tests can assert on it.
    sLastDiagEvent.eventId = (u8)eventId;
    sLastDiagEvent.detail = detail;
    sLastDiagEvent.arg1 = arg1;
#if TESTING
    // Retain chronological event history in TESTING builds so multi-event turns can be asserted.
    if (sDiagEventHistoryCount < CUSTOM_MGBA_DIAG_TEST_HISTORY_CAP)
    {
        sDiagEventHistory[sDiagEventHistoryCount] = sLastDiagEvent;
        sDiagEventHistoryCount++;
    }
#endif

    // Emit host register doorbell only when Poketopia-extended mGBA is attached.
    if (!CustomMgbaExt_Probe())
        return;

    *REG_CUSTOM_MGBA_EXT_DIAG0 = (u16)(((u16)detail << 8) | (u8)eventId);
    *REG_CUSTOM_MGBA_EXT_DIAG1 = arg1;
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_DIAG_EVENT_V1;
}

const struct CustomMgbaDiagRecord *CustomMgbaExt_GetLastDiagEvent(void)
{
    // Returns cached 4-byte diagnostic record for unit test verification.
    return &sLastDiagEvent;
}

void CustomMgbaExt_ClearLastDiagEvent(void)
{
    memset(&sLastDiagEvent, 0, sizeof(sLastDiagEvent));
#if TESTING
    memset(sDiagEventHistory, 0, sizeof(sDiagEventHistory));
    sDiagEventHistoryCount = 0u;
#endif
}

#if TESTING
u32 CustomMgbaExt_GetDiagEventHistoryCount(void)
{
    // Returns recorded count up to CUSTOM_MGBA_DIAG_TEST_HISTORY_CAP.
    return sDiagEventHistoryCount;
}

const struct CustomMgbaDiagRecord *CustomMgbaExt_GetDiagEventHistoryAt(u32 index)
{
    // Guard out-of-range indices safely for test callers.
    if (index >= sDiagEventHistoryCount)
        return NULL;

    return &sDiagEventHistory[index];
}
#endif

void CustomMgbaExt_EmitBattleStartRules(void)
{
    u8 modeMask = 0u;
    u8 detail;
    u16 arg1 = 0u;
    bool32 isDoubles = IsDoubleBattle();
    bool32 isColosseum = FALSE;
    u8 cupId = 0u;
    bool32 berserkSoftened = FALSE;

    // Collect active runtime balance/Champions mode bits and Colosseum context.
#if CUSTOM_BALANCE
    modeMask = CustomBalance_GetActiveModeMask();
    berserkSoftened = CustomBalance_IsItemsActive()
                   && GetItemHoldEffectParam(ITEM_BERSERK_GENE) != 0u;
#endif
#if CUSTOM_COLOSSEUM
    isColosseum = CustomColosseum_IsBattleActive();
    if (isColosseum)
        cupId = CustomColosseum_GetRunState()->colosseumId;
#endif

    // Pack modeMask (bits 0..6) + doubles flag (bit 7) into detail.
    detail = (u8)((modeMask & 0x7Fu) | (isDoubles ? 0x80u : 0u));

    // Pack facility context and effective status-rule toggles into arg1.
    if (isColosseum)
        arg1 |= (1u << 0);
    arg1 |= (u16)((cupId & 0xFu) << 1);
    if (GetConfig(B_CONFUSION_SELF_DMG_CHANCE) >= GEN_7)
        arg1 |= (1u << 5);
    if (GetConfig(B_PARALYSIS_CHANCE) >= GEN_CHAMPIONS)
        arg1 |= (1u << 6);
    if (GetConfig(B_SLEEP_TURNS) >= GEN_CHAMPIONS)
        arg1 |= (1u << 7);
    if (GetConfig(B_FREEZE_TURNS) >= GEN_CHAMPIONS)
        arg1 |= (1u << 8);
    if (berserkSoftened)
        arg1 |= (1u << 9);

    CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_BATTLE_START_RULES, detail, arg1);
}

void CustomMgbaExt_EmitBattleConfusionSet(u8 battler, u8 source, u8 initialTimer, u16 sourceId)
{
    u8 clampedTimer = (initialTimer > 31u) ? 31u : initialTimer;
    u8 detail = (u8)((battler & 0x3u) | ((source & 0x7u) << 2));
    u16 arg1 = (u16)((clampedTimer & 0x1Fu) | ((sourceId & 0x7FFu) << 5));

    CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_BATTLE_CONFUSION_SET, detail, arg1);
}

void CustomMgbaExt_EmitBattleConfusionRoll(
    u8 battler,
    bool32 didSelfHit,
    bool32 isPermanent,
    bool32 snappedOut,
    u8 timerAfter,
    u8 chancePct)
{
    u8 clampedTimer = (timerAfter > 31u) ? 31u : timerAfter;
    u8 clampedChance = (chancePct > 127u) ? 127u : chancePct;
    u8 detail = (u8)((battler & 0x3u)
        | (didSelfHit ? 0x04u : 0u)
        | (isPermanent ? 0x08u : 0u)
        | (snappedOut ? 0x10u : 0u));
    u16 arg1 = (u16)((clampedTimer & 0x1Fu) | ((clampedChance & 0x7Fu) << 5));

    CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_BATTLE_CONFUSION_ROLL, detail, arg1);
}

void CustomMgbaExt_EmitBattleParalysisRoll(u8 battler, bool32 fullyParalyzed, u8 chanceX2)
{
    u8 detail = (u8)((battler & 0x3u) | (fullyParalyzed ? 0x04u : 0u));

    CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_BATTLE_PARALYSIS_ROLL, detail, (u16)chanceX2);
}

void CustomMgbaExt_EmitBattleFreezeRoll(
    u8 battler,
    bool32 didThaw,
    bool32 forcedCap,
    u8 freezeTurnsBefore,
    u8 chancePct)
{
    u8 clampedTurns = (freezeTurnsBefore > 7u) ? 7u : freezeTurnsBefore;
    u8 detail = (u8)((battler & 0x3u)
        | (didThaw ? 0x04u : 0u)
        | (forcedCap ? 0x08u : 0u)
        | ((clampedTurns & 0x7u) << 4));

    CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_BATTLE_FREEZE_ROLL, detail, (u16)chancePct);
}

void CustomMgbaExt_EmitBattleSleepSet(u8 battler, u8 source, u8 sleepTurns, bool32 isChampionsRule)
{
    u8 detail = (u8)((battler & 0x3u) | ((source & 0x7u) << 2));
    u16 arg1 = (u16)((sleepTurns & 0xFu) | (isChampionsRule ? 0x10u : 0u));

    CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_BATTLE_SLEEP_SET, detail, arg1);
}

void CustomMgbaExt_PublishPokedex(const struct CustomMgbaPokedexPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or host I/O.
    if (pkt == NULL)
        return;

    // Copy 464-byte HPTK packet into shared modal EWRAM union and stamp header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.pokedex = *pkt;
    sCustomMgbaModalBuf.pokedex.magic = CUSTOM_MGBA_EXT_POKEDEX_MAGIC;
    sCustomMgbaModalBuf.pokedex.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.pokedex.screenId = CUSTOM_MGBA_CMD_POKEDEX_V1;
    sCustomMgbaModalBuf.pokedex.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the HPTK CTRL doorbell.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.pokedex;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_POKEDEX_V1;
}

const struct CustomMgbaPokedexPacket *CustomMgbaExt_GetLastPokedexPacket(void)
{
    // Returns cached 464-byte HPTK packet in shared modal EWRAM buffer.
    return &sCustomMgbaModalBuf.pokedex;
}

void CustomMgbaExt_PublishItemUi(const struct CustomMgbaItemUiPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or host I/O.
    if (pkt == NULL)
        return;

    // Copy 464-byte HPTM packet into shared modal EWRAM union and stamp header invariants.
    nextSeq = ++sSeqModal;
    sCustomMgbaModalBuf.itemUi = *pkt;
    sCustomMgbaModalBuf.itemUi.magic = CUSTOM_MGBA_EXT_ITEM_UI_MAGIC;
    sCustomMgbaModalBuf.itemUi.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaModalBuf.itemUi.screenId = CUSTOM_MGBA_CMD_ITEM_UI_V1;
    sCustomMgbaModalBuf.itemUi.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the HPTM CTRL doorbell.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaModalBuf.itemUi;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_ITEM_UI_V1;
}

const struct CustomMgbaItemUiPacket *CustomMgbaExt_GetLastItemUiPacket(void)
{
    // Returns cached 464-byte HPTM packet in shared modal EWRAM buffer.
    return &sCustomMgbaModalBuf.itemUi;
}

/*
 * Returns the dedicated static EWRAM HPTL transfer buffer.
 * Postconditions: Pointer never aliases sCustomMgbaModalBuf or HUD/message buffers.
 */
struct CustomMgbaAiBattlePacket *CustomMgbaExt_GetAiBattleBuf(void)
{
    return &sCustomMgbaAiBattleBuf;
}

/*
 * Sends a 464-byte HPTL battle AI RPC through the mGBA extension doorbell.
 * Uses sentinel outStatus = 0xFF before ringing CTRL so even an async
 * POKE_AIB_STATUS_PENDING (0) reply is unambiguously recognized as handled.
 */
bool32 CustomMgbaExt_SendAiBattleRpc(struct CustomMgbaAiBattlePacket *pkt)
{
    u32 nextSeq;
    u8 status;
    bool32 handled;

    // Ignore NULL packets cleanly without touching EWRAM or I/O.
    if (pkt == NULL)
        return FALSE;

    // Copy caller-owned packet into EWRAM transfer buffer when not already in place.
    if (pkt != &sCustomMgbaAiBattleBuf)
        sCustomMgbaAiBattleBuf = *pkt;

    // Stamp monotonic HPTL header invariants and clear stale output fields.
    nextSeq = ++sSeqAiBattle;
    sCustomMgbaAiBattleBuf.magic = CUSTOM_MGBA_AI_BATTLE_MAGIC;
    sCustomMgbaAiBattleBuf.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaAiBattleBuf.commandId = CUSTOM_MGBA_CMD_AI_BATTLE_V1;
    sCustomMgbaAiBattleBuf.sequence = nextSeq;
    sCustomMgbaAiBattleBuf.outStatus = 0xFFu;
    memset(sCustomMgbaAiBattleBuf.outDecisions, 0,
           sizeof(struct CustomMgbaAiBattlePacket) - offsetof(struct CustomMgbaAiBattlePacket, outDecisions));

    // Skip doorbell on stock mGBA / real GBA and normalize status to PENDING.
    if (!CustomMgbaExt_Probe())
    {
        sCustomMgbaAiBattleBuf.outStatus = CUSTOM_MGBA_AIB_STATUS_PENDING;
        if (pkt != &sCustomMgbaAiBattleBuf)
            *pkt = sCustomMgbaAiBattleBuf;
        return FALSE;
    }

    // Compiler barrier ensures header/payload writes precede CTRL and prevents caching outStatus.
    __asm__ volatile("" ::: "memory");
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaAiBattleBuf;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    SyncHostModeMask();
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_AI_BATTLE_V1;
    __asm__ volatile("" ::: "memory");

    status = *(volatile const u8 *)&sCustomMgbaAiBattleBuf.outStatus;
    handled = (status != 0xFFu);
    if (!handled)
        sCustomMgbaAiBattleBuf.outStatus = CUSTOM_MGBA_AIB_STATUS_PENDING;

    if (pkt != &sCustomMgbaAiBattleBuf)
        *pkt = sCustomMgbaAiBattleBuf;

    return handled;
}

/*
 * Returns TRUE only when a Poketopia-extended mGBA host is attached and
 * advertises CUSTOM_MGBA_EXT_CAP_HEADLESS_SYNC on REG_CUSTOM_MGBA_EXT_CAPS.
 */
bool32 CustomMgbaExt_IsHeadlessSyncMode(void)
{
    if (!CustomMgbaExt_Probe())
        return FALSE;
    return ((*REG_CUSTOM_MGBA_EXT_CAPS & CUSTOM_MGBA_EXT_CAP_HEADLESS_SYNC) != 0u);
}

void CustomMgbaExt_NotifySaveIndicator(u8 saveIndState)
{
    // Emit structured save state signal (safe no-op on stock mGBA/hardware).
    CustomMgbaExt_EmitDiagEvent(CUSTOM_MGBA_DIAG_SAVE_STATE, saveIndState, 0u);
}

#endif // CUSTOM_MGBA_EXT
