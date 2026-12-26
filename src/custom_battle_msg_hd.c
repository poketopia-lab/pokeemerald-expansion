#include "global.h"
#include "battle.h"
#include "battle_controllers.h"
#include "battle_message.h"
#include "battle_setup.h"
#include "battle_util.h"
#include "battle_z_move.h"
#include "data.h"
#include "main.h"
#include "pokemon.h"
#include "string_util.h"
#include "test_runner.h"
#include "text.h"
#include "constants/battle.h"
#include "constants/battle_string_ids.h"
#include "constants/characters.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "constants/trainers.h"
#include "custom/battle_msg_hd.h"
#include "custom/colosseum.h"
#include "custom/mgba_ext.h"

#if CUSTOM_MGBA_EXT

/* =========================================================================
 * Transient HPTG Battle Message state (EWRAM)
 * ========================================================================= */

struct CustomBattleMsgHdState
{
    bool8 hasPending;
    bool8 isVisible;
    bool8 lastWaitingKey;
    u8 pad;
    struct CustomMgbaBattleMsgPacket pending;
};

static EWRAM_DATA struct CustomBattleMsgHdState sBattleMsg = {0};

static u8 PositionToSlot(enum BattlerPosition pos)
{
    // Canonical 4-slot order matching HPT5/HPT8: [0] P-Left, [1] P-Right, [2] O-Left, [3] O-Right.
    switch (pos)
    {
    case B_POSITION_PLAYER_LEFT:
        return 0u;
    case B_POSITION_PLAYER_RIGHT:
        return 1u;
    case B_POSITION_OPPONENT_LEFT:
        return 2u;
    case B_POSITION_OPPONENT_RIGHT:
        return 3u;
    default:
        return 0xFFu;
    }
}

static u8 BattlerToSlot(enum BattlerId battler)
{
    // Guard out-of-range battlers safely.
    if (battler >= MAX_BATTLERS_COUNT)
        return 0xFFu;

    return PositionToSlot(GetBattlerPosition(battler));
}

static bool32 IsSupportedBattleForHdMsg(void)
{
    // Leave Safari, Catch Tutorial, Pokedude, Recorded, Palace, and First Battle on vanilla GBA text.
    if (!gMain.inBattle)
        return FALSE;
    if (HasAnyBattleFlags(
            BATTLE_TYPE_SAFARI
            | BATTLE_TYPE_CATCH_TUTORIAL
            | BATTLE_TYPE_POKEDUDE
            | BATTLE_TYPE_RECORDED
            | BATTLE_TYPE_PALACE
            | BATTLE_TYPE_FIRST_BATTLE))
        return FALSE;

    return TRUE;
}

static char GbaCharToAscii(u8 ch)
{
    // Convert standard Emerald English GBA character codes to printable ASCII.
    if (ch >= CHAR_0 && ch <= CHAR_9)
        return (char)('0' + (ch - CHAR_0));
    if (ch >= CHAR_A && ch <= CHAR_Z)
        return (char)('A' + (ch - CHAR_A));
    if (ch >= CHAR_a && ch <= CHAR_z)
        return (char)('a' + (ch - CHAR_a));

    switch (ch)
    {
    case CHAR_SPACE:
    case CHAR_NBSP:
    case CHAR_SPACER:            return ' ';
    case CHAR_EXCL_MARK:         return '!';
    case CHAR_QUESTION_MARK:     return '?';
    case CHAR_PERIOD:            return '.';
    case CHAR_COMMA:             return ',';
    case CHAR_HYPHEN:            return '-';
    case CHAR_ELLIPSIS:          return '.';
    case CHAR_SLASH:             return '/';
    case CHAR_COLON:             return ':';
    case CHAR_LEFT_PAREN:        return '(';
    case CHAR_RIGHT_PAREN:       return ')';
    case CHAR_SGL_QUOTE_LEFT:
    case CHAR_SGL_QUOTE_RIGHT:   return '\'';
    case CHAR_DBL_QUOTE_LEFT:
    case CHAR_DBL_QUOTE_RIGHT:   return '"';
    case CHAR_PLUS:              return '+';
    case CHAR_PERCENT:           return '%';
    case CHAR_AMPERSAND:         return '&';
    case CHAR_NEWLINE:
    case CHAR_PROMPT_SCROLL:     return '\n';
    case CHAR_PROMPT_CLEAR:      return '\f';
    default:                     return 0;
    }
}

static void CopyGbaStringToAscii(const u8 *src, u8 *dst, u32 dstSize, u8 *outPages)
{
    u32 out = 0;
    u8 pages = 1u;

    if (dst == NULL || dstSize == 0)
        return;

    dst[0] = '\0';
    if (outPages != NULL)
        *outPages = 1u;
    if (src == NULL)
        return;

    // Strip GBA control codes ({PLAY_SE}, {PAUSE}, {COLOR}, etc.) while keeping clean ASCII text.
    while (*src != EOS && out + 1u < dstSize)
    {
        u8 ch = *src++;
        if (ch == EXT_CTRL_CODE_BEGIN)
        {
            if (*src == EOS)
                break;
            u8 code = *src++;
            u32 skip = GetExtCtrlCodeLength(code);
            // GetExtCtrlCodeLength includes the 2-byte prefix (0xFC + code).
            if (skip > 2u)
            {
                u32 rem = skip - 2u;
                while (rem > 0 && *src != EOS)
                {
                    src++;
                    rem--;
                }
            }
            continue;
        }
        if (ch == PLACEHOLDER_BEGIN)
        {
            if (*src != EOS)
                src++;
            continue;
        }
        if (ch == CHAR_PROMPT_CLEAR)
        {
            // Only count an internal page break if printable text follows.
            if (*src != EOS && out > 0)
            {
                dst[out++] = '\n';
                if (pages < 2u)
                    pages++;
            }
            continue;
        }

        char a = GbaCharToAscii(ch);
        if (a != 0)
        {
            if (a == '\n' && out > 0 && dst[out - 1u] == '\n')
                continue;
            dst[out++] = (u8)a;
        }
    }

    // Trim trailing spaces/newlines cleanly.
    while (out > 0 && (dst[out - 1u] == ' ' || dst[out - 1u] == '\n'))
        out--;
    dst[out] = '\0';

    if (outPages != NULL)
        *outPages = pages;
}

static void CopyUtf8Bounded(const char *src, u8 *dst, u32 dstSize)
{
    u32 i = 0;

    if (dst == NULL || dstSize == 0)
        return;
    dst[0] = '\0';
    if (src == NULL)
        return;

    while (src[i] != '\0' && i + 1u < dstSize)
    {
        dst[i] = (u8)src[i];
        i++;
    }
    dst[i] = '\0';
}

static bool32 GbaStringsEqualCaseInsensitive(const u8 *a, const u8 *b)
{
    u32 i = 0;

    if (a == NULL || b == NULL)
        return FALSE;

    while (a[i] != EOS && b[i] != EOS)
    {
        u8 ca = a[i];
        u8 cb = b[i];
        if (ca >= CHAR_a && ca <= CHAR_z)
            ca = (u8)(ca - CHAR_a + CHAR_A);
        if (cb >= CHAR_a && cb <= CHAR_z)
            cb = (u8)(cb - CHAR_a + CHAR_A);
        if (ca != cb)
            return FALSE;
        i++;
    }
    return a[i] == EOS && b[i] == EOS;
}

static void FillMonEntryFromPokemon(struct Pokemon *mon, enum BattlerId battler, struct CustomMgbaBattleMsgMon *outMon)
{
    enum Species species;
    u8 nick[POKEMON_NAME_LENGTH + 1];
    const u8 *speciesName;

    memset(outMon, 0, sizeof(*outMon));
    if (mon == NULL)
        return;

    species = (enum Species)GetMonData(mon, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES)
        return;

    outMon->species = (u16)species;
    outMon->sideFlags = CUSTOM_MGBA_BMSG_MON_PRESENT;
    if (!IsOnPlayerSide(battler))
    {
        outMon->sideFlags |= CUSTOM_MGBA_BMSG_MON_IS_OPPONENT;
        if (!IsTrainerBattle())
            outMon->sideFlags |= CUSTOM_MGBA_BMSG_MON_IS_WILD;
    }

    // Preserve player custom nicknames while letting default species names resolve via host Japanese TSV.
    GetMonData(mon, MON_DATA_NICKNAME, nick);
    StringGet_Nickname(nick);
    speciesName = GetSpeciesName(species);
    if (!GbaStringsEqualCaseInsensitive(nick, speciesName))
    {
        CopyGbaStringToAscii(nick, outMon->nickUtf8, sizeof(outMon->nickUtf8), NULL);
        if (outMon->nickUtf8[0] != '\0')
            outMon->sideFlags |= CUSTOM_MGBA_BMSG_MON_HAS_CUSTOM_NICK;
    }
}

static void PopulateActiveBattlers(struct CustomMgbaBattleMsgPacket *pkt)
{
    u32 b;

    for (b = 0; b < gBattlersCount && b < MAX_BATTLERS_COUNT; b++)
    {
        u8 slot = BattlerToSlot((enum BattlerId)b);
        struct Pokemon *illusionMon;
        struct Pokemon *mon;

        if (slot >= 4u)
            continue;

        // Always respect Illusion disguise so host never leaks Zoroark/Zorua behind Illusion.
        illusionMon = GetIllusionMonPtr((enum BattlerId)b);
        mon = (illusionMon != NULL) ? illusionMon : GetBattlerMon((enum BattlerId)b);
        FillMonEntryFromPokemon(mon, (enum BattlerId)b, &pkt->battlers[slot]);

        if (gBattleMsgDataPtr != NULL)
            pkt->battlerAbilities[slot] = gBattleMsgDataPtr->abilities[b];
    }
}

static u8 TryDecodeStatusCode(const u8 *raw)
{
    u8 ascii[16];

    CopyGbaStringToAscii(raw, ascii, sizeof(ascii), NULL);
    if (ascii[0] == '\0')
        return 0u;

    // Match GBA status buffer tags ("PSN"/"poison", "PAR"/"paralysis", etc.).
    if (ascii[0] == 'P' && ascii[1] == 'S' && ascii[2] == 'N')
        return 1u; /* どく */
    if (ascii[0] == 'P' && ascii[1] == 'A' && ascii[2] == 'R')
        return 2u; /* まひ */
    if (ascii[0] == 'S' && ascii[1] == 'L' && ascii[2] == 'P')
        return 3u; /* ねむり */
    if (ascii[0] == 'B' && ascii[1] == 'R' && ascii[2] == 'N')
        return 4u; /* やけど */
    if (ascii[0] == 'F' && ascii[1] == 'R' && ascii[2] == 'Z')
        return 5u; /* こおり */
    if (ascii[0] == 'F' && ascii[1] == 'R' && ascii[2] == 'B')
        return 6u; /* しもやけ */
    if (ascii[0] == 'p' && ascii[1] == 'o' && ascii[2] == 'i')
        return 1u;
    if (ascii[0] == 'p' && ascii[1] == 'a' && ascii[2] == 'r')
        return 2u;
    if (ascii[0] == 's' && ascii[1] == 'l' && ascii[2] == 'e')
        return 3u;
    if (ascii[0] == 'b' && ascii[1] == 'u' && ascii[2] == 'r')
        return 4u;
    if (ascii[0] == 'i' && ascii[1] == 'c' && ascii[2] == 'e')
        return 5u;
    if (ascii[0] == 'f' && ascii[1] == 'r' && ascii[2] == 'o')
        return 6u;

    return 0u;
}

static void PopulateMonBuff(enum BattlerId battler, u8 partyId, bool32 withPrefix, struct CustomMgbaBattleMsgBuff *out)
{
    struct Pokemon *party;
    struct Pokemon *mon;
    struct CustomMgbaBattleMsgMon tmp;

    if (battler >= MAX_BATTLERS_COUNT || partyId >= PARTY_SIZE)
        return;

    // Use Illusion-aware active mon when referencing the battler's currently active party slot.
    if (partyId == gBattlerPartyIndexes[battler] && GetIllusionMonPtr(battler) != NULL)
        mon = GetIllusionMonPtr(battler);
    else
    {
        party = GetBattlerParty(battler);
        mon = &party[partyId];
    }

    FillMonEntryFromPokemon(mon, battler, &tmp);
    out->kind = withPrefix ? CUSTOM_MGBA_BMSG_BUFF_MON_PREFIX : CUSTOM_MGBA_BMSG_BUFF_MON_PLAIN;
    out->flags = tmp.sideFlags;
    out->val0 = tmp.species;
    memcpy(out->textUtf8, tmp.nickUtf8, sizeof(tmp.nickUtf8));
    out->textUtf8[sizeof(out->textUtf8) - 1u] = '\0';
}

static void DecodeBattleTextBuff(const u8 *src, struct CustomMgbaBattleMsgBuff *out)
{
    memset(out, 0, sizeof(*out));
    if (src == NULL || src[0] == EOS)
        return;

    // Typed B_BUFF_PLACEHOLDER_BEGIN binary records match ExpandBattleTextBuffPlaceholders().
    if (src[0] == B_BUFF_PLACEHOLDER_BEGIN)
    {
        u8 tag = src[1];
        switch (tag)
        {
        case B_BUFF_STRING:
            out->kind = CUSTOM_MGBA_BMSG_BUFF_STRING;
            out->val0 = T1_READ_16(&src[2]);
            return;
        case B_BUFF_NUMBER:
        {
            u32 val = 0;
            u8 numBytes = src[2];
            if (numBytes == 1u)
                val = src[4];
            else if (numBytes == 2u)
                val = T1_READ_16(&src[4]);
            else if (numBytes == 4u)
                val = T1_READ_32(&src[4]);
            out->kind = CUSTOM_MGBA_BMSG_BUFF_NUMBER;
            out->numVal = (s32)val;
            return;
        }
        case B_BUFF_MOVE:
            out->kind = CUSTOM_MGBA_BMSG_BUFF_MOVE;
            out->val0 = T1_READ_16(&src[2]);
            return;
        case B_BUFF_TYPE:
            out->kind = CUSTOM_MGBA_BMSG_BUFF_TYPE;
            out->val0 = src[2];
            return;
        case B_BUFF_MON_NICK_WITH_PREFIX:
        case B_BUFF_MON_NICK_WITH_PREFIX_LOWER:
            PopulateMonBuff((enum BattlerId)src[2], src[3], TRUE, out);
            return;
        case B_BUFF_STAT:
            out->kind = CUSTOM_MGBA_BMSG_BUFF_STAT;
            out->val0 = src[2];
            return;
        case B_BUFF_SPECIES:
            out->kind = CUSTOM_MGBA_BMSG_BUFF_SPECIES;
            out->val0 = T1_READ_16(&src[2]);
            return;
        case B_BUFF_MON_NICK:
            PopulateMonBuff((enum BattlerId)src[2], src[3], FALSE, out);
            return;
        case B_BUFF_NEGATIVE_FLAVOR:
            out->kind = CUSTOM_MGBA_BMSG_BUFF_FLAVOR;
            out->val0 = src[2];
            return;
        case B_BUFF_ABILITY:
            out->kind = CUSTOM_MGBA_BMSG_BUFF_ABILITY;
            out->val0 = T1_READ_16(&src[2]);
            return;
        case B_BUFF_ITEM:
            out->kind = CUSTOM_MGBA_BMSG_BUFF_ITEM;
            out->val0 = T1_READ_16(&src[2]);
            return;
        default:
            return;
        }
    }

    // Raw text buffer: check status code tags first, then copy cleaned ASCII text.
    {
        u8 statusCode = TryDecodeStatusCode(src);
        if (statusCode != 0u)
        {
            out->kind = CUSTOM_MGBA_BMSG_BUFF_STATUS;
            out->val0 = statusCode;
            return;
        }
    }

    CopyGbaStringToAscii(src, out->textUtf8, sizeof(out->textUtf8), NULL);
    if (out->textUtf8[0] != '\0')
        out->kind = CUSTOM_MGBA_BMSG_BUFF_RAW_TEXT;
}

static u8 ComputeEffectivenessTier(enum StringID stringID)
{
    uq4_12_t eff = UQ_4_12(1.0);
    uq4_12_t eff2 = UQ_4_12(1.0);

    // Map pokeemerald-expansion's storedTypeEffectiveness onto Pokémon Champions 4-tier wording.
    switch (stringID)
    {
    case STRINGID_SUPEREFFECTIVE:
        if (gBattlerTarget < MAX_BATTLERS_COUNT)
            eff = gSpecialStatuses[gBattlerTarget].storedTypeEffectiveness;
        return (eff >= UQ_4_12(4.0)) ? CUSTOM_MGBA_BMSG_EFF_SUPER_4X : CUSTOM_MGBA_BMSG_EFF_SUPER_2X;

    case STRINGID_SUPEREFFECTIVEONDEF:
        if (gBattleScripting.battler < MAX_BATTLERS_COUNT)
            eff = gSpecialStatuses[gBattleScripting.battler].storedTypeEffectiveness;
        return (eff >= UQ_4_12(4.0)) ? CUSTOM_MGBA_BMSG_EFF_SUPER_4X : CUSTOM_MGBA_BMSG_EFF_SUPER_2X;

    case STRINGID_SUPEREFFECTIVETWOFOES:
        if (gBattleScripting.battler < MAX_BATTLERS_COUNT)
        {
            enum BattlerId partner = GetPartnerBattler(gBattleScripting.battler);
            eff = gSpecialStatuses[gBattleScripting.battler].storedTypeEffectiveness;
            if (partner < MAX_BATTLERS_COUNT)
                eff2 = gSpecialStatuses[partner].storedTypeEffectiveness;
        }
        return (eff >= UQ_4_12(4.0) && eff2 >= UQ_4_12(4.0))
            ? CUSTOM_MGBA_BMSG_EFF_SUPER_4X
            : CUSTOM_MGBA_BMSG_EFF_SUPER_2X;

    case STRINGID_NOTVERYEFFECTIVE:
        if (gBattlerTarget < MAX_BATTLERS_COUNT)
            eff = gSpecialStatuses[gBattlerTarget].storedTypeEffectiveness;
        return (eff > 0 && eff <= UQ_4_12(0.25)) ? CUSTOM_MGBA_BMSG_EFF_NVE_QUARTER : CUSTOM_MGBA_BMSG_EFF_NVE_HALF;

    case STRINGID_NOTVERYEFFECTIVEONDEF:
        if (gBattleScripting.battler < MAX_BATTLERS_COUNT)
            eff = gSpecialStatuses[gBattleScripting.battler].storedTypeEffectiveness;
        return (eff > 0 && eff <= UQ_4_12(0.25)) ? CUSTOM_MGBA_BMSG_EFF_NVE_QUARTER : CUSTOM_MGBA_BMSG_EFF_NVE_HALF;

    case STRINGID_NOTVERYEFFECTIVETWOFOES:
        if (gBattleScripting.battler < MAX_BATTLERS_COUNT)
        {
            enum BattlerId partner = GetPartnerBattler(gBattleScripting.battler);
            eff = gSpecialStatuses[gBattleScripting.battler].storedTypeEffectiveness;
            if (partner < MAX_BATTLERS_COUNT)
                eff2 = gSpecialStatuses[partner].storedTypeEffectiveness;
        }
        return (eff > 0 && eff <= UQ_4_12(0.25) && eff2 > 0 && eff2 <= UQ_4_12(0.25))
            ? CUSTOM_MGBA_BMSG_EFF_NVE_QUARTER
            : CUSTOM_MGBA_BMSG_EFF_NVE_HALF;

    case STRINGID_EXTREMELYEFFECTIVE:
    case STRINGID_EXTREMELYEFFECTIVEONDEF:
    case STRINGID_EXTREMELYEFFECTIVETWOFOES:
        return CUSTOM_MGBA_BMSG_EFF_SUPER_4X;

    case STRINGID_MOSTLYINEFFECTIVE:
    case STRINGID_MOSTLYINEFFECTIVEONDEF:
    case STRINGID_MOSTLYINEFFECTIVETWOFOES:
        return CUSTOM_MGBA_BMSG_EFF_NVE_QUARTER;

    default:
        return CUSTOM_MGBA_BMSG_EFF_NONE;
    }
}

static u16 ResolveSpecialSubVariant(enum StringID stringID, enum BattlerId battler)
{
    // Mirror the 7 special switch branches in BufferStringBattle() cleanly without touching upstream code.
    switch (stringID)
    {
    case STRINGID_INTROMSG:
        if (IsTrainerBattle())
        {
            if (HasAnyBattleFlags(BATTLE_TYPE_TWO_OPPONENTS | BATTLE_TYPE_MULTI | BATTLE_TYPE_INGAME_PARTNER)
             && !IsMultiVsOneOpponentBattle())
                return CUSTOM_MGBA_BMSG_SUB_INTRO_TWO_TRAINERS_WANT;
            return CUSTOM_MGBA_BMSG_SUB_INTRO_TRAINER1_WANTS;
        }
        if (HasAnyBattleFlags(BATTLE_TYPE_GHOST))
            return CUSTOM_MGBA_BMSG_SUB_INTRO_GHOST_APPEARED;
        if (IsDoubleBattle() && IsMonValidAndAliveForBattle(GetBattlerMon(GetBattlerAtPosition(B_POSITION_OPPONENT_RIGHT))))
            return CUSTOM_MGBA_BMSG_SUB_INTRO_TWO_WILD_APPEARED;
        return CUSTOM_MGBA_BMSG_SUB_INTRO_WILD_APPEARED;

    case STRINGID_INTROSENDOUT:
        if (IsOnPlayerSide(battler))
        {
            if (IsDoubleBattle() && IsMonValidAndAliveForBattle(GetBattlerMon(GetPartnerBattler(battler))))
            {
                if (HasAnyBattleFlags(BATTLE_TYPE_INGAME_PARTNER | BATTLE_TYPE_MULTI))
                    return CUSTOM_MGBA_BMSG_SUB_SENDOUT_PARTNER_AND_PLAYER;
                if (HasAnyBattleFlags(BATTLE_TYPE_RAID))
                    return CUSTOM_MGBA_BMSG_SUB_SENDOUT_PLAYER_BE_CAREFUL;
                return CUSTOM_MGBA_BMSG_SUB_SENDOUT_PLAYER_TWO;
            }
            return CUSTOM_MGBA_BMSG_SUB_SENDOUT_PLAYER_ONE;
        }
        if (IsDoubleBattle() && IsMonValidAndAliveForBattle(GetBattlerMon(GetPartnerBattler(battler))))
        {
            if (HasAnyBattleFlags(BATTLE_TYPE_TWO_OPPONENTS) && !IsMultiVsOneOpponentBattle())
                return CUSTOM_MGBA_BMSG_SUB_SENDOUT_TWO_TRAINERS;
            return CUSTOM_MGBA_BMSG_SUB_SENDOUT_TRAINER1_TWO;
        }
        return CUSTOM_MGBA_BMSG_SUB_SENDOUT_TRAINER1_ONE;

    case STRINGID_RETURNMON:
        if (BattlerIsPlayer(battler) || BattlerIsWally(battler))
        {
            if (gBattleStruct->hpScale == 0u)
                return CUSTOM_MGBA_BMSG_SUB_RETURN_THATS_ENOUGH;
            if (gBattleStruct->hpScale == 1u || IsDoubleBattle())
                return CUSTOM_MGBA_BMSG_SUB_RETURN_COME_BACK;
            if (gBattleStruct->hpScale == 2u)
                return CUSTOM_MGBA_BMSG_SUB_RETURN_OK_COME_BACK;
            return CUSTOM_MGBA_BMSG_SUB_RETURN_GOOD_COME_BACK;
        }
        if (BattlerIsPartner(battler))
            return CUSTOM_MGBA_BMSG_SUB_RETURN_PARTNER;
        if ((GetBattlerPosition(battler) & BIT_FLANK) != B_FLANK_LEFT
         && HasAnyBattleFlags(BATTLE_TYPE_TWO_OPPONENTS))
            return CUSTOM_MGBA_BMSG_SUB_RETURN_TRAINER2;
        return CUSTOM_MGBA_BMSG_SUB_RETURN_TRAINER1;

    case STRINGID_SWITCHINMON:
    {
        enum BattlerId scr = gBattleScripting.battler;
        if (BattlerIsPlayer(scr))
        {
            if (gBattleStruct->hpScale == 0u)
                return CUSTOM_MGBA_BMSG_SUB_SWITCH_PLAYER_GO;
            if (gBattleStruct->hpScale == 1u || IsDoubleBattle())
                return CUSTOM_MGBA_BMSG_SUB_SWITCH_PLAYER_DO_IT;
            if (gBattleStruct->hpScale == 2u)
                return CUSTOM_MGBA_BMSG_SUB_SWITCH_PLAYER_GO_FOR_IT;
            return CUSTOM_MGBA_BMSG_SUB_SWITCH_PLAYER_FOE_WEAK;
        }
        if (BattlerIsPartner(scr))
            return CUSTOM_MGBA_BMSG_SUB_SWITCH_PARTNER;
        if ((GetBattlerPosition(scr) & BIT_FLANK) == B_FLANK_LEFT)
            return CUSTOM_MGBA_BMSG_SUB_SWITCH_TRAINER1_MON1;
        if (HasAnyBattleFlags(BATTLE_TYPE_TWO_OPPONENTS))
            return CUSTOM_MGBA_BMSG_SUB_SWITCH_TRAINER2;
        return CUSTOM_MGBA_BMSG_SUB_SWITCH_TRAINER1_BUFF1;
    }

    case STRINGID_USEDMOVE:
        if (gBattleMsgDataPtr != NULL
         && gBattleMsgDataPtr->currentMove >= MOVES_COUNT
         && !IsZMove(gBattleMsgDataPtr->currentMove)
         && !IsMaxMove(gBattleMsgDataPtr->currentMove))
            return CUSTOM_MGBA_BMSG_SUB_USED_GENERIC_TYPE_MOVE;
        return CUSTOM_MGBA_BMSG_SUB_USED_MOVE;

    case STRINGID_BATTLEEND:
    {
        u8 outcome = gBattleTextBuff1[0];
        if (outcome == B_OUTCOME_LOST || outcome == B_OUTCOME_DREW)
        {
            if (HasAnyBattleFlags(BATTLE_TYPE_MULTI))
                return (outcome == B_OUTCOME_DREW) ? CUSTOM_MGBA_BMSG_SUB_END_DRAW_TWO_TRAINERS : CUSTOM_MGBA_BMSG_SUB_END_LOST_TWO_TRAINERS;
            return (outcome == B_OUTCOME_DREW) ? CUSTOM_MGBA_BMSG_SUB_END_DRAW_TRAINER1 : CUSTOM_MGBA_BMSG_SUB_END_LOST_TRAINER1;
        }
        if (outcome == B_OUTCOME_WON)
            return HasAnyBattleFlags(BATTLE_TYPE_MULTI) ? CUSTOM_MGBA_BMSG_SUB_END_WIN_TWO_TRAINERS : CUSTOM_MGBA_BMSG_SUB_END_WIN_TRAINER1;
        return CUSTOM_MGBA_BMSG_SUB_END_GOT_AWAY;
    }

    case STRINGID_TRAINERSLIDE:
        return CUSTOM_MGBA_BMSG_SUB_TRAINER_SLIDE;

    default:
        return CUSTOM_MGBA_BMSG_SUB_NONE;
    }
}

static void PopulateTrainerAndPlayerNames(struct CustomMgbaBattleMsgPacket *pkt)
{
    const char *colName = NULL;

    // Player name.
    if (gSaveBlock2Ptr != NULL)
        CopyGbaStringToAscii(gSaveBlock2Ptr->playerName, pkt->playerUtf8, sizeof(pkt->playerUtf8), NULL);

    // Opponent A trainer name & class (prefer Japanese Colosseum name when in Poketopia Colosseum).
#if CUSTOM_COLOSSEUM
    if (CustomColosseum_IsBattleActive())
    {
        pkt->flags |= CUSTOM_MGBA_BMSG_FLAG_IS_COLOSSEUM;
        colName = CustomColosseum_GetActiveTrainerNameUtf8();
    }
#endif

    if (colName != NULL && colName[0] != '\0')
    {
        CopyUtf8Bounded(colName, pkt->trainer1Utf8, sizeof(pkt->trainer1Utf8));
        if (TRAINER_BATTLE_PARAM.opponentA < TRAINERS_COUNT)
            pkt->trainer1Class = (u16)GetTrainerClassFromId(TRAINER_BATTLE_PARAM.opponentA);
    }
    else if (IsTrainerBattle() && TRAINER_BATTLE_PARAM.opponentA < TRAINERS_COUNT)
    {
        pkt->trainer1Class = (u16)GetTrainerClassFromId(TRAINER_BATTLE_PARAM.opponentA);
        CopyGbaStringToAscii(GetTrainerNameFromId(TRAINER_BATTLE_PARAM.opponentA),
                             pkt->trainer1Utf8, sizeof(pkt->trainer1Utf8), NULL);
    }

    if (HasAnyBattleFlags(BATTLE_TYPE_TWO_OPPONENTS)
     && TRAINER_BATTLE_PARAM.opponentB < TRAINERS_COUNT)
    {
        pkt->trainer2Class = (u16)GetTrainerClassFromId(TRAINER_BATTLE_PARAM.opponentB);
        CopyGbaStringToAscii(GetTrainerNameFromId(TRAINER_BATTLE_PARAM.opponentB),
                             pkt->trainer2Utf8, sizeof(pkt->trainer2Utf8), NULL);
    }
}

void CustomBattleMsgHd_Reset(void)
{
    memset(&sBattleMsg, 0, sizeof(sBattleMsg));

    // Clear host HPTG state cleanly only when Poketopia-extended mGBA is attached.
    if (!CustomMgbaExt_Probe())
        return;

    CustomMgbaExt_PublishBattleMsg(&sBattleMsg.pending);
}

void CustomBattleMsgHd_BuildPacket(enum StringID stringID, enum BattlerId battler, struct CustomMgbaBattleMsgPacket *outPkt)
{
    u8 pages = 1u;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_BATTLE_MSG_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_BATTLE_MSG_V1;
    outPkt->visible = 1u;
    outPkt->flags = gMain.inBattle ? CUSTOM_MGBA_BMSG_FLAG_IN_BATTLE : 0u;
    if (IsDoubleBattle())
        outPkt->flags |= CUSTOM_MGBA_BMSG_FLAG_IS_DOUBLES;
    if (!IsTrainerBattle())
        outPkt->flags |= CUSTOM_MGBA_BMSG_FLAG_IS_WILD;
    if (HasAnyBattleFlags(BATTLE_TYPE_LINK | BATTLE_TYPE_RECORDED_LINK))
        outPkt->flags |= CUSTOM_MGBA_BMSG_FLAG_IS_LINK;

    if (gSaveBlock2Ptr != NULL)
    {
        outPkt->textSpeed = gSaveBlock2Ptr->optionsTextSpeed;
        if (outPkt->textSpeed >= OPTIONS_TEXT_SPEED_INSTANT)
            outPkt->flags |= CUSTOM_MGBA_BMSG_FLAG_INSTANT_SPEED;
    }

    outPkt->effTier = ComputeEffectivenessTier(stringID);
    outPkt->stringId = (u16)stringID;
    outPkt->subVariant = ResolveSpecialSubVariant(stringID, battler);

    outPkt->atkSlot = BattlerToSlot(gBattlerAttacker);
    outPkt->defSlot = BattlerToSlot(gBattlerTarget);
    outPkt->effSlot = BattlerToSlot(gEffectBattler);
    outPkt->scrSlot = BattlerToSlot(gBattleScripting.battler);
    outPkt->msgSlot = BattlerToSlot(battler);
    outPkt->moveType = (gBattleStruct != NULL) ? (u8)gBattleStruct->stringMoveType : 0u;

    if (gBattleMsgDataPtr != NULL)
    {
        outPkt->currentMove = gBattleMsgDataPtr->currentMove;
        outPkt->lastMove = gBattleMsgDataPtr->originallyUsedMove;
    }
    else
    {
        outPkt->currentMove = gCurrentMove;
        outPkt->lastMove = gCurrentMove;
    }

    outPkt->lastItem = gLastUsedItem;
    outPkt->lastAbility = gLastUsedAbility;

    PopulateActiveBattlers(outPkt);
    DecodeBattleTextBuff(gBattleTextBuff1, &outPkt->buffs[0]);
    DecodeBattleTextBuff(gBattleTextBuff2, &outPkt->buffs[1]);
    DecodeBattleTextBuff(gBattleTextBuff3, &outPkt->buffs[2]);
    PopulateTrainerAndPlayerNames(outPkt);

    // Keep cleaned ASCII expansion for dynamic/unmapped strings (e.g. trainer slides).
    CopyGbaStringToAscii(gDisplayedStringBattle, outPkt->fallbackAscii, sizeof(outPkt->fallbackAscii), &pages);
    outPkt->pageIndex = 0u;
    outPkt->totalPages = pages;
}

void CustomBattleMsgHd_OnBufferString(enum StringID stringID, enum BattlerId battler)
{
    // Stay completely inert on stock mGBA or unsupported tutorial/safari modes.
    if (!CustomMgbaExt_Probe() || !IsSupportedBattleForHdMsg())
        return;

    CustomBattleMsgHd_BuildPacket(stringID, battler, &sBattleMsg.pending);
    sBattleMsg.hasPending = TRUE;
}

void CustomBattleMsgHd_OnPutMsgText(const u8 *text)
{
    // Stay completely inert on stock mGBA or outside supported battles.
    if (!CustomMgbaExt_Probe() || !IsSupportedBattleForHdMsg())
        return;

    // Empty message clears the battle message box (e.g. gText_EmptyString3).
    if (text == NULL || text[0] == EOS)
    {
        CustomBattleMsgHd_Hide();
        return;
    }

    if (text == gDisplayedStringBattle && sBattleMsg.hasPending)
    {
        sBattleMsg.pending.visible = 1u;
        sBattleMsg.isVisible = TRUE;
        sBattleMsg.lastWaitingKey = FALSE;
        CustomMgbaExt_PublishBattleMsg(&sBattleMsg.pending);
        return;
    }

    // Non-BufferStringBattle text printed directly to B_WIN_MSG (e.g. Link Standby).
    {
        struct CustomMgbaBattleMsgPacket fb;
        u8 pages = 1u;

        memset(&fb, 0, sizeof(fb));
        fb.visible = 1u;
        fb.flags = CUSTOM_MGBA_BMSG_FLAG_FALLBACK_ONLY | (gMain.inBattle ? CUSTOM_MGBA_BMSG_FLAG_IN_BATTLE : 0u);
        fb.stringId = 0xFFFFu;
        fb.atkSlot = 0xFFu;
        fb.defSlot = 0xFFu;
        fb.effSlot = 0xFFu;
        fb.scrSlot = 0xFFu;
        fb.msgSlot = 0xFFu;
        if (gSaveBlock2Ptr != NULL)
        {
            fb.textSpeed = gSaveBlock2Ptr->optionsTextSpeed;
            if (fb.textSpeed >= OPTIONS_TEXT_SPEED_INSTANT)
                fb.flags |= CUSTOM_MGBA_BMSG_FLAG_INSTANT_SPEED;
        }
        CopyGbaStringToAscii(text, fb.fallbackAscii, sizeof(fb.fallbackAscii), &pages);
        fb.totalPages = pages;
        if (fb.fallbackAscii[0] == '\0')
        {
            CustomBattleMsgHd_Hide();
            return;
        }
        sBattleMsg.pending = fb;
        sBattleMsg.hasPending = FALSE;
        sBattleMsg.isVisible = TRUE;
        sBattleMsg.lastWaitingKey = FALSE;
        CustomMgbaExt_PublishBattleMsg(&sBattleMsg.pending);
    }
}

void CustomBattleMsgHd_Tick(void)
{
    bool8 waiting;

    if (!sBattleMsg.isVisible || !CustomMgbaExt_Probe())
        return;

    // Show the ▼ advance marker when GBA's B_WIN_MSG text printer finished typing or awaits \p / key press.
    waiting = !IsTextPrinterActiveOnWindow(B_WIN_MSG)
           || IsTextPrinterWaitingForInputOnWindow(B_WIN_MSG);
    if (waiting != sBattleMsg.lastWaitingKey)
    {
        sBattleMsg.lastWaitingKey = waiting;
        if (waiting)
            sBattleMsg.pending.flags |= CUSTOM_MGBA_BMSG_FLAG_WAITING_KEY;
        else
            sBattleMsg.pending.flags &= ~CUSTOM_MGBA_BMSG_FLAG_WAITING_KEY;
        CustomMgbaExt_PublishBattleMsg(&sBattleMsg.pending);
    }
}

void CustomBattleMsgHd_Hide(void)
{
    bool32 wasVisible = sBattleMsg.isVisible;

    sBattleMsg.isVisible = FALSE;
    sBattleMsg.hasPending = FALSE;
    sBattleMsg.lastWaitingKey = FALSE;

    if (!wasVisible || !CustomMgbaExt_Probe())
        return;

    sBattleMsg.pending.visible = 0u;
    sBattleMsg.pending.flags = gMain.inBattle ? CUSTOM_MGBA_BMSG_FLAG_IN_BATTLE : 0u;
    CustomMgbaExt_PublishBattleMsg(&sBattleMsg.pending);
}

void CustomBattleMsgHd_ExitBattle(void)
{
    memset(&sBattleMsg, 0, sizeof(sBattleMsg));

    if (!CustomMgbaExt_Probe())
        return;

    // Publish visible=0 and IN_BATTLE=0 so the host drops the bottom tray and resets battleLog.
    CustomMgbaExt_PublishBattleMsg(&sBattleMsg.pending);
}

bool32 CustomBattleMsgHd_ShouldUseHeadlessPrinter(void)
{
    // Never suppress GBA text rendering on stock mGBA, outside battle, or inside test runner.
    if (gTestRunnerEnabled || !CustomMgbaExt_Probe())
        return FALSE;

    return IsSupportedBattleForHdMsg();
}

bool32 CustomBattleMsgHd_IsReplaceableBattleWindow(u8 windowId)
{
    // Windows completely replaced by 720x480 HPT8 / HPTG; keep YESNO / LEVEL_UP / VS / OAK_OLD_MAN intact.
    switch (windowId)
    {
    case B_WIN_MSG:
    case B_WIN_ACTION_PROMPT:
    case B_WIN_ACTION_MENU:
    case B_WIN_MOVE_NAME_1:
    case B_WIN_MOVE_NAME_2:
    case B_WIN_MOVE_NAME_3:
    case B_WIN_MOVE_NAME_4:
    case B_WIN_PP:
    case B_WIN_DUMMY:
    case B_WIN_PP_REMAINING:
    case B_WIN_MOVE_TYPE:
    case B_WIN_SWITCH_PROMPT:
    case B_WIN_MOVE_DESCRIPTION:
        return TRUE;
    default:
        return FALSE;
    }
}

bool32 CustomBattleMsgHd_ShouldSkipVanillaBattleWindow(u8 windowId)
{
    if (!CustomBattleMsgHd_ShouldUseHeadlessPrinter())
        return FALSE;

    return CustomBattleMsgHd_IsReplaceableBattleWindow(windowId);
}

u16 CustomBattleMsgHd_ComputeFastWaitFrames(u16 requestedFrames, u16 currentElapsed, u16 newKeys, u16 heldKeys)
{
    u16 capped = (requestedFrames > 36u) ? 36u : requestedFrames;

    // Allow A/B skip once the minimum readability floor (8 frames ~= 133ms) has passed.
    if (currentElapsed >= 8u && ((newKeys | heldKeys) & (A_BUTTON | B_BUTTON)) != 0u)
        return (u16)(currentElapsed + 1u);

    return capped;
}

u16 CustomBattleMsgHd_ResolveWaitMessageFrames(u16 requestedFrames, u16 currentElapsed, u16 newKeys, u16 heldKeys)
{
    if (!CustomBattleMsgHd_ShouldUseHeadlessPrinter())
        return requestedFrames;

    return CustomBattleMsgHd_ComputeFastWaitFrames(requestedFrames, currentElapsed, newKeys, heldKeys);
}

#endif // CUSTOM_MGBA_EXT
