#include "global.h"
#include "bg.h"
#include "event_data.h"
#include "gpu_regs.h"
#include "main.h"
#include "move.h"
#include "palette.h"
#include "pokedex.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "pokemon_summary_screen.h"
#include "scanline_effect.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "task.h"
#include "text.h"
#include "constants/characters.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/mgba_ext.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#if CUSTOM_PASSIVE_ABILITY
#include "custom/passive.h"
#endif
#if CUSTOM_SPECIES_RANK
#include "custom/species_rank.h"
#endif
#include "custom/state_editor.h"
#include "custom/summary_ui.h"

#if CUSTOM_MGBA_EXT && CUSTOM_SUMMARY_HD_UI

static EWRAM_DATA struct CustomSummaryUiState sSummaryState = {0};

static u8 EncodeStatus1Code(u32 status1)
{
    if (status1 & STATUS1_SLEEP)
        return CUSTOM_MGBA_BATTLE_STATUS_SLP;
    if (status1 & STATUS1_TOXIC_POISON)
        return CUSTOM_MGBA_BATTLE_STATUS_TOX;
    if (status1 & STATUS1_POISON)
        return CUSTOM_MGBA_BATTLE_STATUS_PSN;
    if (status1 & STATUS1_BURN)
        return CUSTOM_MGBA_BATTLE_STATUS_BRN;
    if (status1 & STATUS1_PARALYSIS)
        return CUSTOM_MGBA_BATTLE_STATUS_PAR;
    if (status1 & STATUS1_FREEZE)
        return CUSTOM_MGBA_BATTLE_STATUS_FRZ;
    if (status1 & STATUS1_FROSTBITE)
        return CUSTOM_MGBA_BATTLE_STATUS_FRB;
    return CUSTOM_MGBA_BATTLE_STATUS_NONE;
}

static void CopyGbaStringAscii(const u8 *src, u32 maxSrcLen, u8 *dst, u32 dstSize)
{
    u32 i;
    u32 out = 0;

    if (dst == NULL || dstSize == 0)
        return;
    dst[0] = 0;
    if (src == NULL)
        return;

    for (i = 0; i < maxSrcLen && out + 1u < dstSize; i++)
    {
        u8 ch = src[i];
        char ascii = 0;

        if (ch == EOS)
            break;
        if (ch >= CHAR_A && ch <= CHAR_Z)
            ascii = (char)('A' + (ch - CHAR_A));
        else if (ch >= CHAR_a && ch <= CHAR_z)
            ascii = (char)('a' + (ch - CHAR_a));
        else if (ch >= CHAR_0 && ch <= CHAR_9)
            ascii = (char)('0' + (ch - CHAR_0));
        else if (ch == CHAR_SPACE)
            ascii = ' ';
        else if (ch == CHAR_HYPHEN)
            ascii = '-';
        else if (ch == CHAR_PERIOD)
            ascii = '.';
        else if (ch == CHAR_EXCL_MARK)
            ascii = '!';
        else if (ch == CHAR_QUESTION_MARK)
            ascii = '?';
        else if (ch == CHAR_SLASH)
            ascii = '/';
        else if (ch == CHAR_SGL_QUOTE_RIGHT)
            ascii = '\'';

        if (ascii != 0)
            dst[out++] = (u8)ascii;
    }

    dst[out] = 0;
}

static bool32 ReadMonAt(u8 index, struct Pokemon *outMon)
{
    enum Species sp;

    if (!sSummaryState.active || sSummaryState.mons == NULL || index > sSummaryState.maxMonIndex)
        return FALSE;

    if (sSummaryState.isBoxMon)
    {
        const struct BoxPokemon *boxMons = (const struct BoxPokemon *)sSummaryState.mons;
        sp = (enum Species)GetBoxMonData((struct BoxPokemon *)&boxMons[index], MON_DATA_SPECIES);
        if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
            return FALSE;
        if (outMon != NULL)
            BoxMonToMon(&boxMons[index], outMon);
        return TRUE;
    }
    else
    {
        struct Pokemon *party = (struct Pokemon *)sSummaryState.mons;
        sp = (enum Species)GetMonData(&party[index], MON_DATA_SPECIES);
        if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
            return FALSE;
        if (outMon != NULL)
            *outMon = party[index];
        return TRUE;
    }
}

static void CountValidMonsAndOrdinal(u8 *outCount, u8 *outOrdinal)
{
    u32 i;
    u8 count = 0;
    u8 ordinal = 1;

    for (i = 0; i <= (u32)sSummaryState.maxMonIndex; i++)
    {
        if (ReadMonAt((u8)i, NULL))
        {
            count++;
            if (i == sSummaryState.monIndex)
                ordinal = count;
        }
    }

    if (outCount != NULL)
        *outCount = count;
    if (outOrdinal != NULL)
        *outOrdinal = ordinal;
}

static u8 FindNextValidMonIndex(u8 fromIndex, s8 delta)
{
    u32 totalSlots = (u32)sSummaryState.maxMonIndex + 1u;
    u32 step;
    u32 idx = fromIndex;

    if (totalSlots <= 1u)
        return fromIndex;

    for (step = 0; step < totalSlots; step++)
    {
        if (delta > 0)
            idx = (idx + 1u) % totalSlots;
        else
            idx = (idx + totalSlots - 1u) % totalSlots;

        if (ReadMonAt((u8)idx, NULL))
            return (u8)idx;
    }

    return fromIndex;
}

static u8 CountKnownMoves(const struct Pokemon *mon)
{
    u32 i;
    u8 count = 0;

    if (mon == NULL)
        return 0;

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        u16 move = (u16)GetMonData((struct Pokemon *)mon, MON_DATA_MOVE1 + i);
        if (move != MOVE_NONE && move < MOVES_COUNT)
            count++;
    }

    return count;
}

static bool32 CanReorderCurrentMonMoves(const struct Pokemon *mon)
{
    if (sSummaryState.lockMoves || sSummaryState.isBoxMon || mon == NULL)
        return FALSE;
    if (GetMonData((struct Pokemon *)mon, MON_DATA_IS_EGG))
        return FALSE;
    return CountKnownMoves(mon) >= 2u;
}

static void SwapPartyMonMoveSlots(struct Pokemon *mon, u8 slotA, u8 slotB)
{
    u16 moveA, moveB;
    u8 ppA, ppB;
    u8 ppBonuses;
    u8 bonusA, bonusB;

    if (mon == NULL || slotA >= MAX_MON_MOVES || slotB >= MAX_MON_MOVES || slotA == slotB)
        return;

    moveA = (u16)GetMonData(mon, MON_DATA_MOVE1 + slotA);
    moveB = (u16)GetMonData(mon, MON_DATA_MOVE1 + slotB);
    ppA = (u8)GetMonData(mon, MON_DATA_PP1 + slotA);
    ppB = (u8)GetMonData(mon, MON_DATA_PP1 + slotB);
    ppBonuses = (u8)GetMonData(mon, MON_DATA_PP_BONUSES);

    bonusA = (u8)((ppBonuses >> (slotA * 2u)) & 0x03u);
    bonusB = (u8)((ppBonuses >> (slotB * 2u)) & 0x03u);
    ppBonuses &= (u8)~(0x03u << (slotA * 2u));
    ppBonuses &= (u8)~(0x03u << (slotB * 2u));
    ppBonuses |= (u8)(bonusB << (slotA * 2u));
    ppBonuses |= (u8)(bonusA << (slotB * 2u));

    SetMonData(mon, MON_DATA_MOVE1 + slotA, &moveB);
    SetMonData(mon, MON_DATA_MOVE1 + slotB, &moveA);
    SetMonData(mon, MON_DATA_PP1 + slotA, &ppB);
    SetMonData(mon, MON_DATA_PP1 + slotB, &ppA);
    SetMonData(mon, MON_DATA_PP_BONUSES, &ppBonuses);
}

static void PublishCurrentPacket(void)
{
    struct CustomMgbaSummaryPacket pkt;

    CustomSummaryUi_BuildPacket(&pkt);
    CustomMgbaExt_PublishSummaryUi(&pkt);
}

bool32 CustomSummaryUi_IsSupportedMode(u8 mode)
{
    switch (mode)
    {
    case SUMMARY_MODE_NORMAL:
    case SUMMARY_MODE_LOCK_MOVES:
    case SUMMARY_MODE_BOX:
    case SUMMARY_MODE_BOX_CURSOR:
        return TRUE;
    default:
        return FALSE;
    }
}

bool32 CustomSummaryUi_InitState(u8 mode, void *mons, u8 monIndex, u8 maxMonIndex, void (*callback)(void))
{
    u8 validCount = 0;

    if (!CustomSummaryUi_IsSupportedMode(mode))
        return FALSE;

    memset(&sSummaryState, 0, sizeof(sSummaryState));
    sSummaryState.mode = mode;
    sSummaryState.exitCallback = callback;
    sSummaryState.page = CUSTOM_MGBA_SUMMARY_PAGE_INFO;
    sSummaryState.moveCursor = 0;
    sSummaryState.swapSrcSlot = 0xFFu;

    if (monIndex == PC_MON_CHOSEN)
    {
        sSummaryState.mons = GetBoxedMonPtr(gSpecialVar_MonBoxId, 0);
        sSummaryState.monIndex = gSpecialVar_MonBoxPos;
        sSummaryState.maxMonIndex = IN_BOX_COUNT - 1u;
        sSummaryState.isBoxMon = TRUE;
    }
    else
    {
        if (mons == NULL)
            return FALSE;
        sSummaryState.mons = mons;
        sSummaryState.monIndex = monIndex;
        sSummaryState.maxMonIndex = maxMonIndex;
        sSummaryState.isBoxMon = (mode == SUMMARY_MODE_BOX || mode == SUMMARY_MODE_BOX_CURSOR);
    }

    sSummaryState.lockMoves = (mode == SUMMARY_MODE_LOCK_MOVES || sSummaryState.isBoxMon);
    sSummaryState.active = TRUE;

    if (sSummaryState.monIndex > sSummaryState.maxMonIndex)
        sSummaryState.monIndex = 0;

    CountValidMonsAndOrdinal(&validCount, NULL);
    if (validCount == 0)
    {
        sSummaryState.active = FALSE;
        return FALSE;
    }

    if (!ReadMonAt(sSummaryState.monIndex, NULL))
        sSummaryState.monIndex = FindNextValidMonIndex(sSummaryState.monIndex, 1);

    gLastViewedMonIndex = sSummaryState.monIndex;
    return TRUE;
}

const struct CustomSummaryUiState *CustomSummaryUi_GetState(void)
{
    return &sSummaryState;
}

void CustomSummaryUi_BuildPacket(struct CustomMgbaSummaryPacket *outPkt)
{
    struct Pokemon mon;
    enum Species species;
    u32 pid;
    u32 otId;
    u32 exp;
    u8 level;
    u8 birthNature;
    u8 effNature;
    u8 ppBonuses;
    u8 flags = 0;
    u8 monCount = 0;
    u8 monOrdinal = 1;
    u16 evTotal = 0;
    u8 nickBuf[POKEMON_NAME_BUFFER_SIZE];
    u8 otBuf[PLAYER_NAME_LENGTH + 2];
    const struct SpeciesInfo *spInfo;
    u32 i;

    if (outPkt == NULL || !sSummaryState.active)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    if (!ReadMonAt(sSummaryState.monIndex, &mon))
        return;

    CountValidMonsAndOrdinal(&monCount, &monOrdinal);

    species = (enum Species)GetMonData(&mon, MON_DATA_SPECIES);
    spInfo = &gSpeciesInfo[species];
    pid = GetMonData(&mon, MON_DATA_PERSONALITY);
    otId = GetMonData(&mon, MON_DATA_OT_ID);
    exp = GetMonData(&mon, MON_DATA_EXP);
    level = (u8)GetMonData(&mon, MON_DATA_LEVEL);
    birthNature = (u8)GetNatureFromPersonality(pid);
    effNature = (u8)GetMonData(&mon, MON_DATA_HIDDEN_NATURE);
    if (effNature >= NUM_NATURES)
        effNature = birthNature;

    if (sSummaryState.isBoxMon)
        flags |= CUSTOM_MGBA_SUMMARY_FLAG_IS_BOX_MON;
    if (GetMonData(&mon, MON_DATA_IS_EGG))
        flags |= CUSTOM_MGBA_SUMMARY_FLAG_IS_EGG;
    if (GetMonData(&mon, MON_DATA_IS_SHINY))
        flags |= CUSTOM_MGBA_SUMMARY_FLAG_IS_SHINY;
    if (CanReorderCurrentMonMoves(&mon))
        flags |= CUSTOM_MGBA_SUMMARY_FLAG_CAN_REORDER;
    if (CustomStateEditor_IsChampionsEvMode())
        flags |= CUSTOM_MGBA_SUMMARY_FLAG_CHAMPIONS_EV;
    if (CustomStateEditor_IsIvFixedMode())
        flags |= CUSTOM_MGBA_SUMMARY_FLAG_IV_LOCKED;
    if (CustomStateEditor_IsLevelFixedMode())
        flags |= CUSTOM_MGBA_SUMMARY_FLAG_LV_LOCKED;
    if (GetMonData(&mon, MON_DATA_GIGANTAMAX_FACTOR))
        flags |= CUSTOM_MGBA_SUMMARY_FLAG_GMAX_FACTOR;

    outPkt->magic = CUSTOM_MGBA_EXT_SUMMARY_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_SUMMARY_UI_V1;
    outPkt->mode = sSummaryState.mode;
    outPkt->page = sSummaryState.page;
    outPkt->monIndex = sSummaryState.monIndex;
    outPkt->monCount = monCount;
    outPkt->monOrdinal = monOrdinal;
    outPkt->moveCursor = sSummaryState.moveCursor;
    outPkt->swapSrcSlot = sSummaryState.swapSrcSlot;
    outPkt->flags = flags;

    outPkt->species = (u16)species;
    outPkt->heldItem = (u16)GetMonData(&mon, MON_DATA_HELD_ITEM);
    outPkt->abilityId = (u16)GetMonAbility(&mon);
    outPkt->hp = (u16)GetMonData(&mon, MON_DATA_HP);
    outPkt->maxHp = (u16)GetMonData(&mon, MON_DATA_MAX_HP);
    outPkt->dexNum = SpeciesToNationalPokedexNum(species);

    outPkt->personality = pid;
    outPkt->otId = otId;
    outPkt->experience = exp;
    if (level < MAX_LEVEL)
    {
        u32 nextExp = gExperienceTables[spInfo->growthRate][level + 1u];
        outPkt->expToNextLevel = (nextExp > exp) ? (nextExp - exp) : 0u;
    }
    else
    {
        outPkt->expToNextLevel = 0u;
    }

    outPkt->level = level;
    {
        u8 monGender = GetMonGender(&mon);
        if (monGender == MON_MALE)
            outPkt->gender = 1u;
        else if (monGender == MON_FEMALE)
            outPkt->gender = 2u;
        else
            outPkt->gender = 0u;
    }
    outPkt->pokeball = (u8)GetMonData(&mon, MON_DATA_POKEBALL);
    outPkt->type1 = GetSpeciesType(species, 0);
    outPkt->type2 = GetSpeciesType(species, 1);
    outPkt->teraType = (u8)GetMonData(&mon, MON_DATA_TERA_TYPE);
    outPkt->effectiveNature = effNature;
    outPkt->birthNature = birthNature;
    outPkt->abilitySlot = (u8)GetMonData(&mon, MON_DATA_ABILITY_NUM);
    outPkt->friendship = (u8)GetMonData(&mon, MON_DATA_FRIENDSHIP);
    {
        u8 dmLv = (u8)GetMonData(&mon, MON_DATA_DYNAMAX_LEVEL);
        outPkt->dynamaxLevel = (dmLv <= 10u) ? dmLv : 0u;
    }
    outPkt->statusAilment = EncodeStatus1Code(GetMonData(&mon, MON_DATA_STATUS));
    outPkt->metLevel = (u8)GetMonData(&mon, MON_DATA_MET_LEVEL);
    outPkt->metLocation = (u8)GetMonData(&mon, MON_DATA_MET_LOCATION);
    outPkt->moveCount = CountKnownMoves(&mon);

#if CUSTOM_SPECIES_RANK
    outPkt->speciesRankTier = (u8)CustomSpeciesRank_GetTier(species);
    outPkt->speciesCostQuarter = CustomSpeciesRank_GetCostQuarter(species);
#endif
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#endif
#if CUSTOM_PASSIVE_ABILITY
    if (!(flags & CUSTOM_MGBA_SUMMARY_FLAG_IS_EGG))
    {
        outPkt->passiveAbility = (u16)CustomPassive_GetEffectiveSpeciesPassive(species, (enum Ability)outPkt->abilityId);
        if (outPkt->passiveAbility != ABILITY_NONE)
        {
            u8 pflags = CUSTOM_MGBA_PASSIVE_FLAG_HAS_EXP_META;
            if (CustomPassive_IsAllUnlockedMode())
                pflags |= CUSTOM_MGBA_PASSIVE_FLAG_ALL_UNLOCKED | CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED;
            else if (CustomPassive_IsSpeciesUnlocked(species))
                pflags |= CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED;
            outPkt->passiveFlags = pflags;
            outPkt->passiveExp = CustomPassive_GetSpeciesExp(species);
            outPkt->passiveExpReq = CustomPassive_GetRequiredExp(species);
        }
    }
#endif

    outPkt->stats[0] = (u16)GetMonData(&mon, MON_DATA_MAX_HP);
    outPkt->stats[1] = (u16)GetMonData(&mon, MON_DATA_ATK);
    outPkt->stats[2] = (u16)GetMonData(&mon, MON_DATA_DEF);
    outPkt->stats[3] = (u16)GetMonData(&mon, MON_DATA_SPATK);
    outPkt->stats[4] = (u16)GetMonData(&mon, MON_DATA_SPDEF);
    outPkt->stats[5] = (u16)GetMonData(&mon, MON_DATA_SPEED);

    outPkt->baseStats[0] = GetSpeciesBaseHP(species);
    outPkt->baseStats[1] = GetSpeciesBaseAttack(species);
    outPkt->baseStats[2] = GetSpeciesBaseDefense(species);
    outPkt->baseStats[3] = GetSpeciesBaseSpAttack(species);
    outPkt->baseStats[4] = GetSpeciesBaseSpDefense(species);
    outPkt->baseStats[5] = GetSpeciesBaseSpeed(species);

    {
        static const u8 sEvFields[6] = {
            MON_DATA_HP_EV, MON_DATA_ATK_EV, MON_DATA_DEF_EV,
            MON_DATA_SPATK_EV, MON_DATA_SPDEF_EV, MON_DATA_SPEED_EV,
        };
        static const u8 sIvFields[6] = {
            MON_DATA_HP_IV, MON_DATA_ATK_IV, MON_DATA_DEF_IV,
            MON_DATA_SPATK_IV, MON_DATA_SPDEF_IV, MON_DATA_SPEED_IV,
        };
        for (i = 0; i < 6u; i++)
        {
            u8 evVal = (u8)GetMonData(&mon, sEvFields[i]);
            outPkt->evs[i] = evVal;
            outPkt->ivs[i] = (u8)GetMonData(&mon, sIvFields[i]);
            evTotal = (u16)(evTotal + evVal);
        }
    }
    outPkt->evTotal = evTotal;

    ppBonuses = (u8)GetMonData(&mon, MON_DATA_PP_BONUSES);
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move mv = (enum Move)GetMonData(&mon, MON_DATA_MOVE1 + i);
        struct CustomMgbaSummaryMove *outMv = &outPkt->moves[i];

        if (mv == MOVE_NONE || mv >= MOVES_COUNT)
            continue;

        outMv->moveId = (u16)mv;
        outMv->pp = (u8)GetMonData(&mon, MON_DATA_PP1 + i);
        outMv->maxPp = CalculatePPWithBonus(mv, ppBonuses, (enum MoveSlot)i);
        outMv->moveType = (u8)GetMoveType(mv);
        outMv->category = (u8)GetMoveCategory(mv);
        {
            u16 pwr = GetMovePower(mv);
            u16 acc = GetMoveAccuracy(mv);
            outMv->power = (pwr > 255u) ? 255u : (u8)pwr;
            outMv->accuracy = (acc > 100u) ? 100u : (u8)acc;
        }
    }

    /* Emit custom nickname only when renamed away from the default species name. */
    memset(nickBuf, EOS, sizeof(nickBuf));
    GetMonData(&mon, MON_DATA_NICKNAME, nickBuf);
    if (StringCompare(nickBuf, GetSpeciesName(species)) != 0)
        CopyGbaStringAscii(nickBuf, POKEMON_NAME_LENGTH, outPkt->nicknameUtf8, sizeof(outPkt->nicknameUtf8));

    memset(otBuf, EOS, sizeof(otBuf));
    GetMonData(&mon, MON_DATA_OT_NAME, otBuf);
    CopyGbaStringAscii(otBuf, PLAYER_NAME_LENGTH, outPkt->otNameUtf8, sizeof(outPkt->otNameUtf8));
}

bool32 CustomSummaryUi_StepInput(u16 newKeys)
{
    struct Pokemon mon;
    u8 moveCount;

    if (!sSummaryState.active)
        return FALSE;

    if (!ReadMonAt(sSummaryState.monIndex, &mon))
    {
        sSummaryState.active = FALSE;
        return FALSE;
    }

    moveCount = CountKnownMoves(&mon);
    if (moveCount > 0 && sSummaryState.moveCursor >= moveCount)
        sSummaryState.moveCursor = (u8)(moveCount - 1u);

    /* [B] cancels active move swap first; otherwise exits cleanly. */
    if (newKeys & B_BUTTON)
    {
        if (sSummaryState.swapSrcSlot != 0xFFu)
        {
            sSummaryState.swapSrcSlot = 0xFFu;
            PlaySE(SE_SELECT);
            return TRUE;
        }
        gLastViewedMonIndex = sSummaryState.monIndex;
        sSummaryState.active = FALSE;
        PlaySE(SE_SELECT);
        return FALSE;
    }

    /* [L]/[R]/[LEFT]/[RIGHT] toggle between Page 0 (Info/Stats) and Page 1 (Moves). */
    if (newKeys & (L_BUTTON | R_BUTTON | DPAD_LEFT | DPAD_RIGHT))
    {
        sSummaryState.page ^= 1u;
        sSummaryState.swapSrcSlot = 0xFFu;
        if (sSummaryState.moveCursor >= moveCount && moveCount > 0)
            sSummaryState.moveCursor = 0;
        PlaySE(SE_SELECT);
        return TRUE;
    }

    if (sSummaryState.page == CUSTOM_MGBA_SUMMARY_PAGE_INFO)
    {
        if (newKeys & DPAD_UP)
        {
            u8 prev = FindNextValidMonIndex(sSummaryState.monIndex, -1);
            if (prev != sSummaryState.monIndex)
            {
                sSummaryState.monIndex = prev;
                sSummaryState.moveCursor = 0;
                sSummaryState.swapSrcSlot = 0xFFu;
                gLastViewedMonIndex = prev;
                PlaySE(SE_SELECT);
            }
            return TRUE;
        }
        if (newKeys & DPAD_DOWN)
        {
            u8 next = FindNextValidMonIndex(sSummaryState.monIndex, 1);
            if (next != sSummaryState.monIndex)
            {
                sSummaryState.monIndex = next;
                sSummaryState.moveCursor = 0;
                sSummaryState.swapSrcSlot = 0xFFu;
                gLastViewedMonIndex = next;
                PlaySE(SE_SELECT);
            }
            return TRUE;
        }
    }
    else /* CUSTOM_MGBA_SUMMARY_PAGE_MOVES */
    {
        if (moveCount > 1u && (newKeys & DPAD_UP))
        {
            sSummaryState.moveCursor = (sSummaryState.moveCursor == 0)
                ? (u8)(moveCount - 1u)
                : (u8)(sSummaryState.moveCursor - 1u);
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (moveCount > 1u && (newKeys & DPAD_DOWN))
        {
            sSummaryState.moveCursor = (u8)((sSummaryState.moveCursor + 1u) % moveCount);
            PlaySE(SE_SELECT);
            return TRUE;
        }
        if (newKeys & A_BUTTON)
        {
            if (!CanReorderCurrentMonMoves(&mon))
            {
                PlaySE(SE_BOO);
                return TRUE;
            }
            if (sSummaryState.swapSrcSlot == 0xFFu)
            {
                sSummaryState.swapSrcSlot = sSummaryState.moveCursor;
                PlaySE(SE_SELECT);
            }
            else if (sSummaryState.swapSrcSlot == sSummaryState.moveCursor)
            {
                sSummaryState.swapSrcSlot = 0xFFu;
                PlaySE(SE_SELECT);
            }
            else
            {
                struct Pokemon *party = (struct Pokemon *)sSummaryState.mons;
                SwapPartyMonMoveSlots(&party[sSummaryState.monIndex],
                    sSummaryState.swapSrcSlot, sSummaryState.moveCursor);
                sSummaryState.swapSrcSlot = 0xFFu;
                PlaySE(SE_SELECT);
            }
            return TRUE;
        }
    }

    return TRUE;
}

/* =========================================================================
 * Standalone zero-fade 720x480 MainCallback2 driver
 * ========================================================================= */

static void VBlankCB_CustomSummaryUi(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

static void CB2_CustomSummaryUiMain(void)
{
    RunTasks();
    AnimateSprites();
    BuildOamBuffer();
    UpdatePaletteFade();
}

static void Task_CustomSummaryUiLoop(u8 taskId)
{
    u16 keys = gMain.newKeys;
    u8 prevMon = sSummaryState.monIndex;

    if (gMain.newAndRepeatedKeys & (DPAD_UP | DPAD_DOWN))
        keys |= (gMain.newAndRepeatedKeys & (DPAD_UP | DPAD_DOWN));

    if (keys == 0)
        return;

    if (!CustomSummaryUi_StepInput(keys))
    {
        void (*exitCb)(void) = sSummaryState.exitCallback;
        if (exitCb == gInitialSummaryScreenCallback)
            gInitialSummaryScreenCallback = NULL;
        CustomMgbaExt_HideOverlay();
        DestroyTask(taskId);
        if (exitCb != NULL)
            SetMainCallback2(exitCb);
        return;
    }

    if (sSummaryState.monIndex != prevMon)
    {
        struct Pokemon mon;
        if (ReadMonAt(sSummaryState.monIndex, &mon) && !GetMonData(&mon, MON_DATA_IS_EGG))
            PlayCry_Normal((enum Species)GetMonData(&mon, MON_DATA_SPECIES), 0);
    }

    PublishCurrentPacket();
}

static void CB2_CustomSummaryUiInit(void)
{
    struct Pokemon mon;

    SetVBlankCallback(NULL);
    ResetSpriteData();
    ResetTasks();
    ResetPaletteFade();
    ScanlineEffect_Stop();
    SetGpuReg(REG_OFFSET_DISPCNT, 0);

    PublishCurrentPacket();
    if (ReadMonAt(sSummaryState.monIndex, &mon) && !GetMonData(&mon, MON_DATA_IS_EGG))
        PlayCry_Normal((enum Species)GetMonData(&mon, MON_DATA_SPECIES), 0);

    CreateTask(Task_CustomSummaryUiLoop, 0);
    SetVBlankCallback(VBlankCB_CustomSummaryUi);
    SetMainCallback2(CB2_CustomSummaryUiMain);
}

bool32 CustomSummaryUi_TryStart(u8 mode, void *mons, u8 monIndex, u8 maxMonIndex, void (*callback)(void))
{
    // Preserve exact vanilla 240x160 summary screen on stock mGBA / test runner.
    if (!CustomMgbaExt_Probe())
        return FALSE;

    if (!CustomSummaryUi_InitState(mode, mons, monIndex, maxMonIndex, callback))
        return FALSE;

    if (gInitialSummaryScreenCallback == NULL)
        gInitialSummaryScreenCallback = callback;

    SetMainCallback2(CB2_CustomSummaryUiInit);
    return TRUE;
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_SUMMARY_HD_UI
