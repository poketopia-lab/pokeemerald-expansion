#include "global.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/mgba_ext.h"

#if CUSTOM_MGBA_EXT

static EWRAM_DATA struct CustomMgbaExtPacket sCustomMgbaExtPacket = {0};
static EWRAM_DATA struct CustomMgbaTeamEditorPacket sCustomMgbaEditorPacket = {0};
static EWRAM_DATA struct CustomMgbaStatusEditorPacket sCustomMgbaStatusPacket = {0};
static EWRAM_DATA struct CustomMgbaMoveEditorPacket sCustomMgbaMovePacket = {0};
static EWRAM_DATA struct CustomMgbaBattleHudPacket sCustomMgbaBattleHudPacket = {0};
static EWRAM_DATA struct CustomMgbaBattleLivePacket sCustomMgbaBattleLivePacket = {0};
static EWRAM_DATA struct CustomMgbaColosseumPacket sCustomMgbaColosseumPacket = {0};
static EWRAM_DATA struct CustomMgbaBattleUiPacket sCustomMgbaBattleUiPacket = {0};
static EWRAM_DATA struct CustomMgbaPartyUiPacket sCustomMgbaPartyUiPacket = {0};
static EWRAM_DATA struct CustomMgbaScoutPacket sCustomMgbaScoutPacket = {0};
static EWRAM_DATA struct CustomMgbaAiSelectPacket sCustomMgbaAiSelectPacket = {0};
static EWRAM_DATA struct CustomMgbaHomePacket sCustomMgbaHomePacket = {0};
static EWRAM_DATA struct CustomMgbaBoxUiPacket sCustomMgbaBoxUiPacket = {0};
static EWRAM_DATA struct CustomMgbaQuestUiPacket sCustomMgbaQuestUiPacket = {0};
static EWRAM_DATA struct CustomMgbaQuestToastPacket sCustomMgbaQuestToastPacket = {0};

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
        mon->type1 = gSpeciesInfo[mon->species].types[0];
        mon->type2 = gSpeciesInfo[mon->species].types[1];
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

static void CommitPacketToIo(u16 cmd)
{
    // Publish EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaExtPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(sCustomMgbaExtPacket.sequence & 0xFFFFu);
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

void CustomMgbaExt_FillPreviewMonFromPokemon(struct CustomMgbaPreviewMon *outMon, const struct Pokemon *mon, bool32 isOpponent, u8 selectionOrder)
{
    struct Pokemon copy;
    enum Species species;

    if (outMon == NULL)
        return;

    memset(outMon, 0, sizeof(*outMon));
    if (mon == NULL)
        return;

    copy = *mon;
    species = GetMonData(&copy, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData(&copy, MON_DATA_IS_EGG))
        return;

    outMon->species = (u16)species;
    outMon->item = (u16)GetMonData(&copy, MON_DATA_HELD_ITEM);
    outMon->ability = (u16)GetMonAbility(&copy);
    outMon->moves[0] = (u16)GetMonData(&copy, MON_DATA_MOVE1);
    outMon->moves[1] = (u16)GetMonData(&copy, MON_DATA_MOVE2);
    outMon->moves[2] = (u16)GetMonData(&copy, MON_DATA_MOVE3);
    outMon->moves[3] = (u16)GetMonData(&copy, MON_DATA_MOVE4);
    outMon->level = (u8)GetMonData(&copy, MON_DATA_LEVEL);
    outMon->teraType = (u8)GetMonData(&copy, MON_DATA_TERA_TYPE);
    outMon->type1 = gSpeciesInfo[species].types[0];
    outMon->type2 = gSpeciesInfo[species].types[1];
    outMon->typeDisplayPolicy = (u8)(isOpponent ? CustomMgbaExt_GetTypeDisplayPolicy(species) : TYPE_DISPLAY_PUBLIC);
    outMon->selectionOrder = isOpponent ? 0 : selectionOrder;
    outMon->stats[0] = (u16)GetMonData(&copy, MON_DATA_MAX_HP);
    outMon->stats[1] = (u16)GetMonData(&copy, MON_DATA_ATK);
    outMon->stats[2] = (u16)GetMonData(&copy, MON_DATA_DEF);
    outMon->stats[3] = (u16)GetMonData(&copy, MON_DATA_SPATK);
    outMon->stats[4] = (u16)GetMonData(&copy, MON_DATA_SPDEF);
    outMon->stats[5] = (u16)GetMonData(&copy, MON_DATA_SPEED);

    // Opponent entries: strip every hidden field at the source, then apply the type policy.
    if (isOpponent)
    {
        CustomMgbaExt_RedactOpponentPreviewMon(outMon);
        return;
    }

    // Player entries: pack the effective (mint-aware) nature into the spare policy bits.
    outMon->typeDisplayPolicy |= PackNatureBits(GetMonData(&copy, MON_DATA_HIDDEN_NATURE));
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

    for (i = 0; i < PARTY_SIZE; i++)
    {
        u8 order = (playerSelectionOrder != NULL) ? playerSelectionOrder[i] : 0;
        if (playerParty != NULL && i < playerCount)
            CustomMgbaExt_FillPreviewMonFromPokemon(&sCustomMgbaExtPacket.playerParty[i], &playerParty[i], FALSE, order);
        else
            memset(&sCustomMgbaExtPacket.playerParty[i], 0, sizeof(sCustomMgbaExtPacket.playerParty[i]));

        if (opponentParty != NULL && i < opponentCount)
            CustomMgbaExt_FillPreviewMonFromPokemon(&sCustomMgbaExtPacket.opponentParty[i], &opponentParty[i], TRUE, 0);
        else
            memset(&sCustomMgbaExtPacket.opponentParty[i], 0, sizeof(sCustomMgbaExtPacket.opponentParty[i]));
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

    nextSeq = sCustomMgbaEditorPacket.sequence + 1u;
    sCustomMgbaEditorPacket = *pkt;
    sCustomMgbaEditorPacket.magic = CUSTOM_MGBA_EXT_EDITOR_PKT_MAGIC;
    sCustomMgbaEditorPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaEditorPacket.screenId = CUSTOM_MGBA_CMD_TEAM_EDITOR_V1;
    sCustomMgbaEditorPacket.sequence = nextSeq;

    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaEditorPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_TEAM_EDITOR_V1;
}

const struct CustomMgbaTeamEditorPacket *CustomMgbaExt_GetLastEditorPacket(void)
{
    return &sCustomMgbaEditorPacket;
}

void CustomMgbaExt_PublishStatusEditor(const struct CustomMgbaStatusEditorPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPT3 v1 header invariants.
    nextSeq = sCustomMgbaStatusPacket.sequence + 1u;
    sCustomMgbaStatusPacket = *pkt;
    sCustomMgbaStatusPacket.magic = CUSTOM_MGBA_EXT_STATUS_PKT_MAGIC;
    sCustomMgbaStatusPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaStatusPacket.screenId = CUSTOM_MGBA_CMD_STATUS_EDITOR_V1;
    sCustomMgbaStatusPacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaStatusPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_STATUS_EDITOR_V1;
}

const struct CustomMgbaStatusEditorPacket *CustomMgbaExt_GetLastStatusEditorPacket(void)
{
    // Returns static EWRAM HPT3 buffer for host inspection and unit tests.
    return &sCustomMgbaStatusPacket;
}

void CustomMgbaExt_PublishMoveEditor(const struct CustomMgbaMoveEditorPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPT4 v1 header invariants.
    nextSeq = sCustomMgbaMovePacket.sequence + 1u;
    sCustomMgbaMovePacket = *pkt;
    sCustomMgbaMovePacket.magic = CUSTOM_MGBA_EXT_MOVE_PKT_MAGIC;
    sCustomMgbaMovePacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaMovePacket.screenId = CUSTOM_MGBA_CMD_MOVE_EDITOR_V1;
    sCustomMgbaMovePacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaMovePacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_MOVE_EDITOR_V1;
}

const struct CustomMgbaMoveEditorPacket *CustomMgbaExt_GetLastMoveEditorPacket(void)
{
    // Returns static EWRAM HPT4 buffer for host inspection and unit tests.
    return &sCustomMgbaMovePacket;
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
    nextSeq = sCustomMgbaColosseumPacket.sequence + 1u;
    sCustomMgbaColosseumPacket = *pkt;
    sCustomMgbaColosseumPacket.magic = CUSTOM_MGBA_EXT_COLOSSEUM_MAGIC;
    sCustomMgbaColosseumPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaColosseumPacket.screenId = CUSTOM_MGBA_CMD_COLOSSEUM_V1;
    sCustomMgbaColosseumPacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaColosseumPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_COLOSSEUM_V1;
}

const struct CustomMgbaColosseumPacket *CustomMgbaExt_GetLastColosseumPacket(void)
{
    // Returns static EWRAM HPT7 buffer for host inspection and unit tests.
    return &sCustomMgbaColosseumPacket;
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
    nextSeq = sCustomMgbaPartyUiPacket.sequence + 1u;
    sCustomMgbaPartyUiPacket = *pkt;
    sCustomMgbaPartyUiPacket.magic = CUSTOM_MGBA_EXT_PARTY_UI_MAGIC;
    sCustomMgbaPartyUiPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaPartyUiPacket.screenId = CUSTOM_MGBA_CMD_PARTY_UI_V1;
    sCustomMgbaPartyUiPacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaPartyUiPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_PARTY_UI_V1;
}

const struct CustomMgbaPartyUiPacket *CustomMgbaExt_GetLastPartyUiPacket(void)
{
    // Returns static EWRAM HPT9 buffer for host inspection and unit tests.
    return &sCustomMgbaPartyUiPacket;
}

void CustomMgbaExt_PublishScout(const struct CustomMgbaScoutPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPTA v1 header invariants.
    nextSeq = sCustomMgbaScoutPacket.sequence + 1u;
    sCustomMgbaScoutPacket = *pkt;
    sCustomMgbaScoutPacket.magic = CUSTOM_MGBA_EXT_SCOUT_MAGIC;
    sCustomMgbaScoutPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaScoutPacket.screenId = CUSTOM_MGBA_CMD_SCOUT_V1;
    sCustomMgbaScoutPacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaScoutPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_SCOUT_V1;
}

const struct CustomMgbaScoutPacket *CustomMgbaExt_GetLastScoutPacket(void)
{
    // Returns static EWRAM HPTA buffer for host inspection and unit tests.
    return &sCustomMgbaScoutPacket;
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
    nextSeq = sCustomMgbaAiSelectPacket.sequence + 1u;
    sCustomMgbaAiSelectPacket = *req;
    sCustomMgbaAiSelectPacket.magic = CUSTOM_MGBA_EXT_AI_SELECT_MAGIC;
    sCustomMgbaAiSelectPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaAiSelectPacket.commandId = CUSTOM_MGBA_CMD_AI_SELECT_V1;
    sCustomMgbaAiSelectPacket.sequence = nextSeq;
    sCustomMgbaAiSelectPacket.outStatus = CUSTOM_MGBA_AI_SELECT_STATUS_PENDING;
    sCustomMgbaAiSelectPacket.outCount = 0u;
    memset(sCustomMgbaAiSelectPacket.outIndices, 0, sizeof(sCustomMgbaAiSelectPacket.outIndices));

    // Skip doorbell when host extension is absent so stock mGBA / hardware stays untouched.
    if (!CustomMgbaExt_Probe())
    {
        if (outResp != NULL)
            *outResp = sCustomMgbaAiSelectPacket;
        return FALSE;
    }

    // Compiler barrier ensures every EWRAM write is visible before ringing CTRL,
    // and prevents caching outStatus across the synchronous host write-back.
    __asm__ volatile("" ::: "memory");
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaAiSelectPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_AI_SELECT_V1;
    __asm__ volatile("" ::: "memory");

    status = *(volatile const u8 *)&sCustomMgbaAiSelectPacket.outStatus;
    if (outResp != NULL)
        *outResp = sCustomMgbaAiSelectPacket;

    // Succeed only when the host explicitly wrote CUSTOM_MGBA_AI_SELECT_STATUS_OK.
    return (status == CUSTOM_MGBA_AI_SELECT_STATUS_OK);
}

const struct CustomMgbaAiSelectPacket *CustomMgbaExt_GetLastAiSelectPacket(void)
{
    // Returns static EWRAM HPTB buffer for host inspection and unit tests.
    return &sCustomMgbaAiSelectPacket;
}

void CustomMgbaExt_PublishHome(const struct CustomMgbaHomePacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPTC v1 header invariants.
    nextSeq = sCustomMgbaHomePacket.sequence + 1u;
    sCustomMgbaHomePacket = *pkt;
    sCustomMgbaHomePacket.magic = CUSTOM_MGBA_EXT_HOME_MAGIC;
    sCustomMgbaHomePacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaHomePacket.screenId = CUSTOM_MGBA_CMD_HOME_V1;
    sCustomMgbaHomePacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaHomePacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_HOME_V1;
}

const struct CustomMgbaHomePacket *CustomMgbaExt_GetLastHomePacket(void)
{
    // Returns static EWRAM HPTC buffer for host inspection and unit tests.
    return &sCustomMgbaHomePacket;
}

void CustomMgbaExt_PublishBoxUi(const struct CustomMgbaBoxUiPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPTD v1 header invariants.
    nextSeq = sCustomMgbaBoxUiPacket.sequence + 1u;
    sCustomMgbaBoxUiPacket = *pkt;
    sCustomMgbaBoxUiPacket.magic = CUSTOM_MGBA_EXT_BOX_UI_MAGIC;
    sCustomMgbaBoxUiPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaBoxUiPacket.screenId = CUSTOM_MGBA_CMD_BOX_UI_V1;
    sCustomMgbaBoxUiPacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaBoxUiPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_BOX_UI_V1;
}

const struct CustomMgbaBoxUiPacket *CustomMgbaExt_GetLastBoxUiPacket(void)
{
    // Returns static EWRAM HPTD buffer for host inspection and unit tests.
    return &sCustomMgbaBoxUiPacket;
}

void CustomMgbaExt_PublishQuestUi(const struct CustomMgbaQuestUiPacket *pkt)
{
    u32 nextSeq;

    // Ignore NULL source packets safely without touching EWRAM or I/O.
    if (pkt == NULL)
        return;

    // Copy packet into EWRAM transfer buffer and enforce HPTE v1 header invariants.
    nextSeq = sCustomMgbaQuestUiPacket.sequence + 1u;
    sCustomMgbaQuestUiPacket = *pkt;
    sCustomMgbaQuestUiPacket.magic = CUSTOM_MGBA_EXT_QUEST_UI_MAGIC;
    sCustomMgbaQuestUiPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaQuestUiPacket.screenId = CUSTOM_MGBA_CMD_QUEST_UI_V1;
    sCustomMgbaQuestUiPacket.sequence = nextSeq;

    // Write EWRAM address and sequence before ringing the CTRL doorbell register.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaQuestUiPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = (u16)(nextSeq & 0xFFFFu);
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_QUEST_UI_V1;
}

const struct CustomMgbaQuestUiPacket *CustomMgbaExt_GetLastQuestUiPacket(void)
{
    // Returns static EWRAM HPTE buffer for host inspection and unit tests.
    return &sCustomMgbaQuestUiPacket;
}

void CustomMgbaExt_PublishQuestToast(const struct CustomMgbaQuestToastPacket *pkt)
{
    // Ignore NULL or empty toast batches without disturbing EWRAM or I/O.
    if (pkt == NULL || pkt->count == 0)
        return;

    // Copy 64-byte HPTF toast batch and stamp header invariants (non-modal overlay).
    sCustomMgbaQuestToastPacket = *pkt;
    sCustomMgbaQuestToastPacket.magic = CUSTOM_MGBA_EXT_QUEST_TOAST_MAGIC;
    sCustomMgbaQuestToastPacket.version = CUSTOM_MGBA_EXT_ABI_VERSION;
    sCustomMgbaQuestToastPacket.screenId = CUSTOM_MGBA_CMD_QUEST_TOAST_V1;
    if (sCustomMgbaQuestToastPacket.count > CUSTOM_MGBA_QUEST_TOAST_MAX)
        sCustomMgbaQuestToastPacket.count = CUSTOM_MGBA_QUEST_TOAST_MAX;

    // Ring non-modal HPTF doorbell so host appends batch without altering activeScreen.
    *REG_CUSTOM_MGBA_EXT_PTR = (u32)&sCustomMgbaQuestToastPacket;
    *REG_CUSTOM_MGBA_EXT_SEQ = sCustomMgbaQuestToastPacket.batchSeq;
    *REG_CUSTOM_MGBA_EXT_CTRL = CUSTOM_MGBA_CMD_QUEST_TOAST_V1;
}

const struct CustomMgbaQuestToastPacket *CustomMgbaExt_GetLastQuestToastPacket(void)
{
    // Returns static EWRAM HPTF buffer for host inspection and unit tests.
    return &sCustomMgbaQuestToastPacket;
}

#endif // CUSTOM_MGBA_EXT
