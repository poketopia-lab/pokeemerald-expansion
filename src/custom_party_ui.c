#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_main.h"
#include "battle_terastal.h"
#include "battle_util.h"
#include "mail.h"
#include "main.h"
#include "menu.h"
#include "move.h"
#include "palette.h"
#include "party_menu.h"
#include "pokemon.h"
#include "sound.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/party_menu.h"
#include "constants/pokemon.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/battle_hud.h"
#include "custom/battle_timer.h"
#include "custom/colosseum.h"
#include "custom/party_ui.h"
#include "custom/pokedex_ui.h"
#include "custom/team_preview.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#if CUSTOM_PASSIVE_ABILITY
#include "custom/passive.h"
#endif

#if CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI

/* =========================================================================
 * Internal Battle-Scoped Opponent Reveal Tracker (EWRAM only, zero SaveBlock)
 * ========================================================================= */

struct CustomPartyOppTrackEntry
{
    u32 personality;
    u32 otId;
    u16 previewSpecies;  /* Base species shown at Team Preview (0 when blind) */
    u16 observedSpecies; /* Live observed species (updates on Mega/form change) */
    u8 basePolicy;       /* Initial TypeDisplayPolicy before send-out */
    u8 observedType1;    /* Public type1 (disclosed on send-out for Arceus/Silvally) */
    u8 observedType2;    /* Public type2 */
    u8 revealFlags;      /* Bitmask of CUSTOM_MGBA_PARTY_OPP_* */
    u8 teraType;         /* Active Tera type when TERA_REVEALED */
    u8 hpFrac;           /* Quantized 0..255 bar (never raw HP) */
    u8 statusAilment;    /* CUSTOM_MGBA_BATTLE_STATUS_* */
    bool8 valid;
    bool8 revealed;
    bool8 fainted;
};

struct CustomPartyOppActiveView
{
    u8 trackerSlot;     /* Index in oppEntries[0..5], or 0xFF if none */
    bool8 isDisguise;   /* TRUE while opponent Illusion disguises this flank */
    u16 visualSpecies;  /* Visual public species for matchup / disguise overlay */
    u8 type1;           /* Effective public type1 for move effectiveness */
    u8 type2;           /* Effective public type2 for move effectiveness */
    u8 policy;          /* Effective public disclosure policy */
    u8 activeGimmick;   /* Active gimmick on this flank (GIMMICK_TERA etc.) */
    u8 hpFrac;          /* Live non-numeric HP bar */
    u8 statusAilment;   /* Live public status */
};

struct CustomPartyUiRuntimeState
{
    bool8 trackerInit;
    u8 oppTrackerMode;   /* enum CustomMgbaPartyOppTrackerMode */
    u8 oppCount;         /* 0..PARTY_SIZE */
    struct CustomPartyOppTrackEntry oppEntries[PARTY_SIZE];
    struct CustomPartyOppActiveView activeOpp[2]; /* [0]=Opp Left, [1]=Opp Right */

    bool8 overlayOwned;  /* TRUE while HPT9 is the active host overlay */
    bool8 hasLastPacket;
    struct CustomMgbaPartyUiPacket lastPacket;
    u16 prevVkeys;
};

static EWRAM_DATA struct CustomPartyUiRuntimeState sPartyUi = {0};

/* =========================================================================
 * Low-level Helpers (Encoding, Identity Matching, Type Effectiveness)
 * ========================================================================= */

static u8 EncodeStatus1(u32 status1)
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

static u8 ComputeHpPercent(u16 hp, u16 maxHp)
{
    u32 pct;

    if (maxHp == 0 || hp == 0)
        return 0;
    pct = ((u32)hp * 100u + (u32)(maxHp / 2u)) / (u32)maxHp;
    if (pct == 0)
        pct = 1;
    if (pct > 100u)
        pct = 100u;
    return (u8)pct;
}

static u8 ComputeHpFrac(u16 hp, u16 maxHp)
{
    u32 frac;

    if (maxHp == 0 || hp == 0)
        return 0;
    frac = ((u32)hp * 255u + (u32)(maxHp / 2u)) / (u32)maxHp;
    if (frac == 0)
        frac = 1;
    if (frac > 255u)
        frac = 255u;
    return (u8)frac;
}

static u8 EncodeGender(u8 rawGender)
{
    if (rawGender == MON_MALE)
        return 1;
    if (rawGender == MON_FEMALE)
        return 2;
    return 0;
}

static bool32 IsOpponentIllusionActive(enum BattlerId battler)
{
    // Treat active Illusion on an opponent battler as concealed identity.
    if (gBattleStruct == NULL || battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    return (gBattleStruct->illusion[battler].state == ILLUSION_ON
         && gBattleStruct->illusion[battler].mon != NULL);
}

static bool32 IsPartyPacketPayloadEqual(const struct CustomMgbaPartyUiPacket *a,
                                        const struct CustomMgbaPartyUiPacket *b)
{
    // Compare everything after the 12-byte header (magic/version/screenId/sequence).
    return (memcmp(&a->active, &b->active,
                   sizeof(struct CustomMgbaPartyUiPacket) - offsetof(struct CustomMgbaPartyUiPacket, active)) == 0);
}

static bool32 IsUnsupportedBattleType(void)
{
    static const u32 sUnsupported = BATTLE_TYPE_LINK
        | BATTLE_TYPE_RECORDED
        | BATTLE_TYPE_RECORDED_LINK
        | BATTLE_TYPE_MULTI
        | BATTLE_TYPE_INGAME_PARTNER
        | BATTLE_TYPE_FIRST_BATTLE
        | BATTLE_TYPE_SAFARI
        | BATTLE_TYPE_CATCH_TUTORIAL
        | BATTLE_TYPE_POKEDUDE
        | BATTLE_TYPE_RAID;

    return ((gBattleTypeFlags & sUnsupported) != 0);
}

static void SeedPreviewTypes(enum Species species, u8 policy, u8 *outType1, u8 *outType2)
{
    if (policy == TYPE_DISPLAY_HIDDEN)
    {
        *outType1 = TYPE_MYSTERY;
        *outType2 = TYPE_MYSTERY;
    }
    else if (policy == TYPE_DISPLAY_BASE_ONLY)
    {
        *outType1 = TYPE_NORMAL;
        *outType2 = TYPE_NORMAL;
    }
    else if (species != SPECIES_NONE && species < NUM_SPECIES)
    {
        *outType1 = GetSpeciesType(species, 0);
        *outType2 = GetSpeciesType(species, 1);
    }
    else
    {
        *outType1 = TYPE_NONE;
        *outType2 = TYPE_NONE;
    }
}

static void InitTrackerFromRoster(const struct Pokemon *roster, u8 maxCount, u8 trackerMode)
{
    u32 i;
    u8 count = 0;

    memset(sPartyUi.oppEntries, 0, sizeof(sPartyUi.oppEntries));
    sPartyUi.oppTrackerMode = trackerMode;
    sPartyUi.oppCount = 0;

    if (roster == NULL || maxCount == 0)
        return;

    if (maxCount > PARTY_SIZE)
        maxCount = PARTY_SIZE;

    for (i = 0; i < maxCount; i++)
    {
        enum Species sp = (enum Species)GetMonData((struct Pokemon *)&roster[i], MON_DATA_SPECIES);
        bool32 isEgg = GetMonData((struct Pokemon *)&roster[i], MON_DATA_IS_EGG);
        struct CustomPartyOppTrackEntry *e;
        u8 policy;

        if (sp == SPECIES_NONE || sp >= NUM_SPECIES || isEgg)
            continue;

        e = &sPartyUi.oppEntries[count];
        e->valid = TRUE;
        e->personality = GetMonData((struct Pokemon *)&roster[i], MON_DATA_PERSONALITY);
        e->otId = GetMonData((struct Pokemon *)&roster[i], MON_DATA_OT_ID);
        {
            bool32 openSheet = FALSE;
#if CUSTOM_COLOSSEUM
            openSheet = CustomColosseum_IsActiveBattleOpenSheet();
#endif
            policy = openSheet ? (u8)TYPE_DISPLAY_PUBLIC : (u8)CustomMgbaExt_GetTypeDisplayPolicy(sp);
            e->basePolicy = policy;

            if (trackerMode == CUSTOM_MGBA_PARTY_OPP_PREVIEW_6)
            {
                e->previewSpecies = (u16)sp;
                if (openSheet)
                {
                    u16 heldItem = (u16)GetMonData((struct Pokemon *)&roster[i], MON_DATA_HELD_ITEM);
                    CustomMgbaExt_ResolveOpenSheetTypes(sp, heldItem, &e->observedType1, &e->observedType2);
                }
                else
                {
                    SeedPreviewTypes(sp, policy, &e->observedType1, &e->observedType2);
                }
            }
            else if (trackerMode == CUSTOM_MGBA_PARTY_OPP_WILD_1)
            {
                e->previewSpecies = (u16)sp;
                e->observedSpecies = (u16)sp;
                e->revealed = TRUE;
                SeedPreviewTypes(sp, TYPE_DISPLAY_PUBLIC, &e->observedType1, &e->observedType2);
            }
            else
            {
                // Overworld trainer without Team Preview: conceal species/types until sent out.
                e->previewSpecies = SPECIES_NONE;
                e->observedType1 = TYPE_NONE;
                e->observedType2 = TYPE_NONE;
            }
        }
        count++;
    }

    sPartyUi.oppCount = count;
    sPartyUi.trackerInit = (count > 0);
}

static void EnsureBattleTrackerInitialized(void)
{
    const struct CustomColosseumRunState *colRun;
    const struct CustomTeamPreviewState *prevState;

    // Already initialized for this battle.
    if (sPartyUi.trackerInit)
        return;

    // Wild battle tracks only the single wild opponent.
    if ((gBattleTypeFlags & BATTLE_TYPE_TRAINER) == 0)
    {
        InitTrackerFromRoster(gParties[B_TRAINER_OPPONENT_A], 1, CUSTOM_MGBA_PARTY_OPP_WILD_1);
        return;
    }

    // Colosseum battle uses the full 6-mon preview roster (battle slice is 3 or 4 mons).
    colRun = CustomColosseum_GetRunState();
    if (colRun != NULL && colRun->battleContextActive)
    {
        InitTrackerFromRoster(colRun->currentOpponentRoster, PARTY_SIZE, CUSTOM_MGBA_PARTY_OPP_PREVIEW_6);
        if (sPartyUi.trackerInit)
            return;
    }

    // Standalone Team Preview session also retains the full 6-mon opponent roster.
    prevState = CustomTeamPreview_GetState();
    if (CustomTeamPreview_IsBattleSessionActive() && prevState != NULL && prevState->opponentCount > 0)
    {
        InitTrackerFromRoster(prevState->opponentParty, prevState->opponentCount, CUSTOM_MGBA_PARTY_OPP_PREVIEW_6);
        if (sPartyUi.trackerInit)
            return;
    }

    // Standard trainer battle without Team Preview: keep unseen slots blind ('?').
    InitTrackerFromRoster(gParties[B_TRAINER_OPPONENT_A], PARTY_SIZE, CUSTOM_MGBA_PARTY_OPP_TRAINER_BLIND);
}

static u8 MatchOpponentMonToTrackerSlot(struct Pokemon *mon, u8 fallbackPartyIdx)
{
    u32 i;
    u32 pid;
    u32 otId;
    enum Species sp;

    if (mon == NULL || sPartyUi.oppCount == 0)
        return 0xFF;

    pid = GetMonData(mon, MON_DATA_PERSONALITY);
    otId = GetMonData(mon, MON_DATA_OT_ID);
    sp = (enum Species)GetMonData(mon, MON_DATA_SPECIES);

    // Primary match: exact personality + OT ID survives Mega Evolution and Colosseum slicing.
    for (i = 0; i < sPartyUi.oppCount; i++)
    {
        if (sPartyUi.oppEntries[i].valid
         && sPartyUi.oppEntries[i].personality == pid
         && sPartyUi.oppEntries[i].otId == otId)
            return (u8)i;
    }

    // Secondary match for blind/wild trainers where index maps 1:1 to enemy party.
    if (sPartyUi.oppTrackerMode != CUSTOM_MGBA_PARTY_OPP_PREVIEW_6
     && fallbackPartyIdx < sPartyUi.oppCount
     && sPartyUi.oppEntries[fallbackPartyIdx].valid)
        return fallbackPartyIdx;

    // Fallback for synthetic test rosters that construct duplicate zero PIDs: match preview species.
    for (i = 0; i < sPartyUi.oppCount; i++)
    {
        if (sPartyUi.oppEntries[i].valid
         && sPartyUi.oppEntries[i].previewSpecies == (u16)sp)
            return (u8)i;
    }

    return 0xFF;
}

static enum CustomMgbaTypeEffCode ComputePublicTypeEff(enum Move move,
                                                       enum Type moveType,
                                                       const struct CustomPartyOppActiveView *foe)
{
    enum Type defTypes[2];
    uq4_12_t totalMod = UQ_4_12(1.0);
    u32 i;

    // Status moves, absent foes, or concealed types never emit effectiveness badges.
    if (move == MOVE_NONE || GetMoveCategory(move) == DAMAGE_CATEGORY_STATUS)
        return CUSTOM_MGBA_EFF_NONE;
    if (foe == NULL || foe->visualSpecies == SPECIES_NONE)
        return CUSTOM_MGBA_EFF_NONE;
    if (foe->policy != TYPE_DISPLAY_PUBLIC)
        return CUSTOM_MGBA_EFF_NONE;

    if (moveType == TYPE_STELLAR)
        return (foe->activeGimmick == GIMMICK_TERA) ? CUSTOM_MGBA_EFF_SUPER : CUSTOM_MGBA_EFF_NEUTRAL;

    defTypes[0] = (enum Type)foe->type1;
    defTypes[1] = (enum Type)foe->type2;

    for (i = 0; i < 2u; i++)
    {
        enum Type t = defTypes[i];
        uq4_12_t mod;

        if (t == TYPE_NONE || t == TYPE_MYSTERY || t >= NUMBER_OF_MON_TYPES)
            continue;
        if (i == 1u && defTypes[0] == t)
            continue;

        mod = GetTypeModifier(moveType, t);
        if (move == MOVE_FREEZE_DRY && t == TYPE_WATER)
            mod = UQ_4_12(2.0);
        else if (move == MOVE_THOUSAND_ARROWS && t == TYPE_FLYING)
            mod = UQ_4_12(1.0);
        if (move == MOVE_FLYING_PRESS)
            mod = uq4_12_multiply(mod, GetTypeModifier(TYPE_FLYING, t));

        totalMod = uq4_12_multiply(totalMod, mod);
    }

    if (totalMod == UQ_4_12(0.0))
        return CUSTOM_MGBA_EFF_IMMUNE;
    if (totalMod <= UQ_4_12(0.25))
        return CUSTOM_MGBA_EFF_QUARTER;
    if (totalMod < UQ_4_12(1.0))
        return CUSTOM_MGBA_EFF_HALF;
    if (totalMod == UQ_4_12(1.0))
        return CUSTOM_MGBA_EFF_NEUTRAL;
    if (totalMod >= UQ_4_12(4.0))
        return CUSTOM_MGBA_EFF_QUAD;
    return CUSTOM_MGBA_EFF_SUPER;
}

/* =========================================================================
 * Public Battle Reveal Observer API
 * ========================================================================= */

void CustomPartyUi_ResetBattleTracker(void)
{
    memset(&sPartyUi, 0, sizeof(sPartyUi));
    sPartyUi.activeOpp[0].trackerSlot = 0xFF;
    sPartyUi.activeOpp[1].trackerSlot = 0xFF;
}

void CustomPartyUi_ObserveLiveBattle(void)
{
    u32 flank;
    u32 i;
    bool32 isDoubles;

    // Only track standard Singles/Doubles battles while battle data exists.
    if (!gMain.inBattle || IsUnsupportedBattleType())
        return;

    EnsureBattleTrackerInitialized();
    if (!sPartyUi.trackerInit)
        return;

    isDoubles = ((gBattleTypeFlags & BATTLE_TYPE_DOUBLE) != 0);
    memset(sPartyUi.activeOpp, 0, sizeof(sPartyUi.activeOpp));
    sPartyUi.activeOpp[0].trackerSlot = 0xFF;
    sPartyUi.activeOpp[1].trackerSlot = 0xFF;

    // Observe active opponent battlers (Left, and Right in Doubles).
    for (flank = 0; flank < (isDoubles ? 2u : 1u); flank++)
    {
        u32 pos = (flank == 0u) ? B_POSITION_OPPONENT_LEFT : B_POSITION_OPPONENT_RIGHT;
        enum BattlerId battler = GetBattlerAtPosition(pos);
        const struct BattlePokemon *bmon;
        enum Species obsSpecies;
        enum Gimmick gimmick = GIMMICK_NONE;
        struct CustomPartyOppActiveView *act = &sPartyUi.activeOpp[flank];

        if (battler >= gBattlersCount || battler >= MAX_BATTLERS_COUNT)
            continue;
        bmon = &gBattleMons[battler];
        if (bmon->species == SPECIES_NONE || bmon->species >= NUM_SPECIES)
            continue;

        if (gBattleStruct != NULL)
            gimmick = GetActiveGimmick(battler);

        // Opponent Illusion active: show visual disguise only without revealing true Zoroark slot.
        if (IsOpponentIllusionActive(battler))
        {
            struct Pokemon *illusMon = gBattleStruct->illusion[battler].mon;
            enum Species illusSp = (enum Species)GetMonData(illusMon, MON_DATA_SPECIES);
            u8 illusSlot = MatchOpponentMonToTrackerSlot(illusMon, 0xFF);
            u8 policy = (u8)CustomMgbaExt_GetTypeDisplayPolicy(illusSp);

            if (bmon->hp > 0 && illusSp != SPECIES_NONE && illusSp < NUM_SPECIES)
            {
                act->trackerSlot = illusSlot;
                act->isDisguise = TRUE;
                act->visualSpecies = (u16)illusSp;
                act->activeGimmick = (u8)gimmick;
                act->hpFrac = ComputeHpFrac(bmon->hp, bmon->maxHP);
                act->statusAilment = EncodeStatus1(bmon->status1);
                if (gimmick == GIMMICK_TERA)
                {
                    enum Type teraT = GetBattlerTeraType(battler);
                    act->type1 = (u8)teraT;
                    act->type2 = (u8)teraT;
                    act->policy = TYPE_DISPLAY_PUBLIC;
                }
                else if (policy == TYPE_DISPLAY_HIDDEN || policy == TYPE_DISPLAY_BASE_ONLY)
                {
                    // Even a disguised Arceus/Silvally reveals its species base types on appearance.
                    act->type1 = GetSpeciesType(illusSp, 0);
                    act->type2 = GetSpeciesType(illusSp, 1);
                    act->policy = TYPE_DISPLAY_PUBLIC;
                }
                else
                {
                    act->type1 = GetSpeciesType(illusSp, 0);
                    act->type2 = GetSpeciesType(illusSp, 1);
                    act->policy = TYPE_DISPLAY_PUBLIC;
                }
            }
            continue;
        }

        // True un-disguised opponent on field: match back to its 6-slot tracker entry.
        {
            u8 oppPartyIdx = gBattlerPartyIndexes[battler];
            struct Pokemon *partyMon = (oppPartyIdx < PARTY_SIZE) ? &gParties[B_TRAINER_OPPONENT_A][oppPartyIdx] : NULL;
            u8 slot = MatchOpponentMonToTrackerSlot(partyMon, oppPartyIdx);
            enum Type types[3];

            if (slot >= sPartyUi.oppCount)
                continue;

            obsSpecies = bmon->species;
            if (gBattleStruct != NULL)
            {
                GetBattlerTypes(battler, FALSE, types);
            }
            else
            {
                types[0] = bmon->types[0];
                types[1] = bmon->types[1];
                types[2] = TYPE_MYSTERY;
            }

            {
                struct CustomPartyOppTrackEntry *e = &sPartyUi.oppEntries[slot];
                e->revealed = TRUE;
                e->observedSpecies = (u16)obsSpecies;
                e->observedType1 = (u8)types[0];
                e->observedType2 = (u8)types[1];
                e->hpFrac = ComputeHpFrac(bmon->hp, bmon->maxHP);
                e->statusAilment = EncodeStatus1(bmon->status1);
                e->fainted = (bmon->hp == 0) ? TRUE : FALSE;

                // Record Mega Evolution once Mega form or active Mega gimmick is observed.
                if (gSpeciesInfo[obsSpecies].isMegaEvolution || gimmick == GIMMICK_MEGA)
                    e->revealFlags |= CUSTOM_MGBA_PARTY_OPP_MEGA_REVEALED;

                // Per user design: Arceus / Silvally disclose their live type upon entering battle.
                if (e->basePolicy == TYPE_DISPLAY_HIDDEN || e->basePolicy == TYPE_DISPLAY_BASE_ONLY)
                    e->revealFlags |= CUSTOM_MGBA_PARTY_OPP_TYPE_FORM_REVEALED;

                if (gimmick == GIMMICK_TERA)
                {
                    e->revealFlags |= CUSTOM_MGBA_PARTY_OPP_TERA_REVEALED;
                    e->teraType = (u8)GetBattlerTeraType(battler);
                }
                else if (gimmick == GIMMICK_DYNAMAX)
                {
                    e->revealFlags |= CUSTOM_MGBA_PARTY_OPP_DYNAMAX_REVEALED;
                }

                if (bmon->hp > 0)
                {
                    act->trackerSlot = slot;
                    act->isDisguise = FALSE;
                    act->visualSpecies = e->observedSpecies;
                    act->type1 = e->observedType1;
                    act->type2 = e->observedType2;
                    act->policy = TYPE_DISPLAY_PUBLIC;
                    act->activeGimmick = (u8)gimmick;
                    act->hpFrac = e->hpFrac;
                    act->statusAilment = e->statusAilment;
                }
            }
        }
    }

    // Keep fainted/status state synchronized for already-revealed benched opponents only.
    for (i = 0; i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_OPPONENT_A][i];
        enum Species sp = (enum Species)GetMonData(mon, MON_DATA_SPECIES);
        u8 slot;

        if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
            continue;
        slot = MatchOpponentMonToTrackerSlot(mon, (u8)i);
        if (slot < sPartyUi.oppCount && sPartyUi.oppEntries[slot].revealed)
        {
            u16 hp = (u16)GetMonData(mon, MON_DATA_HP);
            u16 maxHp = (u16)GetMonData(mon, MON_DATA_MAX_HP);
            bool32 isActiveNow = (sPartyUi.activeOpp[0].trackerSlot == slot && !sPartyUi.activeOpp[0].isDisguise)
                              || (sPartyUi.activeOpp[1].trackerSlot == slot && !sPartyUi.activeOpp[1].isDisguise);
            if (!isActiveNow)
            {
                sPartyUi.oppEntries[slot].hpFrac = ComputeHpFrac(hp, maxHp);
                sPartyUi.oppEntries[slot].statusAilment = EncodeStatus1(GetMonData(mon, MON_DATA_STATUS));
                sPartyUi.oppEntries[slot].fainted = (hp == 0) ? TRUE : FALSE;
            }
        }
    }
}

/* =========================================================================
 * Party Menu Support, Navigation, and Packet Builder
 * ========================================================================= */

bool32 CustomPartyUi_IsSupportedPartyMenu(void)
{
    // Strict stock-mGBA / real-hardware bypass.
    if (!CustomMgbaExt_Probe())
        return FALSE;

    // Field Party (Phase 1): single-column overworld party browse & reorder only.
    if (gPartyMenu.menuType == PARTY_MENU_TYPE_FIELD)
    {
        if (gPartyMenu.layout != PARTY_LAYOUT_SINGLE)
            return FALSE;
        if (gPartyMenu.action != PARTY_ACTION_CHOOSE_MON
         && gPartyMenu.action != PARTY_ACTION_SWITCH)
            return FALSE;
        return TRUE;
    }

    // In-Battle Party (Phase 1): Singles/Doubles switch & forced send-out only.
    if (gPartyMenu.menuType == PARTY_MENU_TYPE_IN_BATTLE)
    {
        if (IsUnsupportedBattleType())
            return FALSE;
        if (gPartyMenu.layout != PARTY_LAYOUT_SINGLE
         && gPartyMenu.layout != PARTY_LAYOUT_DOUBLE)
            return FALSE;
        if (gPartyMenu.action != PARTY_ACTION_CHOOSE_MON
         && gPartyMenu.action != PARTY_ACTION_SEND_OUT
         && gPartyMenu.action != PARTY_ACTION_CANT_SWITCH
         && gPartyMenu.action != PARTY_ACTION_ABILITY_PREVENTS)
            return FALSE;
        return TRUE;
    }

    return FALSE;
}

s8 CustomPartyUi_ComputeLinearNextSlot(s8 curSlot, s8 movementDir, u8 partyCount)
{
    // Guard empty or single-mon party where no cursor movement is possible.
    if (partyCount <= 1)
        return 0;
    if (partyCount > PARTY_SIZE)
        partyCount = PARTY_SIZE;

    // Normalize any out-of-range vanilla CANCEL/CONFIRM slot back into [0, partyCount - 1].
    if (curSlot < 0 || curSlot >= (s8)partyCount)
        return 0;

    if (movementDir == CUSTOM_PARTY_DIR_UP)
        return (curSlot == 0) ? (s8)(partyCount - 1) : (s8)(curSlot - 1);
    if (movementDir == CUSTOM_PARTY_DIR_DOWN)
        return (curSlot >= (s8)(partyCount - 1)) ? 0 : (s8)(curSlot + 1);

    // Ignore horizontal D-pad in vertical 6-slot list layout so cursor never jumps unexpectedly.
    return curSlot;
}

static void PopulatePlayerSlot(struct CustomMgbaPartySlot *out,
                               struct Pokemon *mon,
                               u8 slotIdx,
                               bool32 isBattle,
                               bool32 isDoubles,
                               u8 leftActiveSlot,
                               u8 rightActiveSlot)
{
    enum Species sp;
    bool32 isEgg;
    u16 hp;
    u16 maxHp;
    u16 held;
    u8 flags = 0;

    memset(out, 0, sizeof(*out));
    if (mon == NULL)
        return;

    sp = (enum Species)GetMonData(mon, MON_DATA_SPECIES);
    if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
        return;

    isEgg = GetMonData(mon, MON_DATA_IS_EGG);
    hp = (u16)GetMonData(mon, MON_DATA_HP);
    maxHp = (u16)GetMonData(mon, MON_DATA_MAX_HP);
    held = (u16)GetMonData(mon, MON_DATA_HELD_ITEM);

    out->species = (u16)sp;
    out->heldItem = isEgg ? ITEM_NONE : held;
    out->hp = isEgg ? 0 : hp;
    out->maxHp = isEgg ? 0 : maxHp;
    out->level = isEgg ? 0 : (u8)GetMonData(mon, MON_DATA_LEVEL);
    out->gender = isEgg ? 0 : EncodeGender(GetMonGender(mon));
    out->type1 = isEgg ? TYPE_NONE : GetSpeciesType(sp, 0);
    out->type2 = isEgg ? TYPE_NONE : GetSpeciesType(sp, 1);
    out->statusAilment = isEgg ? CUSTOM_MGBA_BATTLE_STATUS_NONE : EncodeStatus1(GetMonData(mon, MON_DATA_STATUS));
    out->pokeball = (u8)GetMonData(mon, MON_DATA_POKEBALL);
#if CUSTOM_COLOSSEUM
    out->teraType = (isEgg || (isBattle && !CustomColosseum_IsGimmickAllowed(GIMMICK_TERA)))
        ? TYPE_NONE
        : (u8)GetMonData(mon, MON_DATA_TERA_TYPE);
#else
    out->teraType = isEgg ? TYPE_NONE : (u8)GetMonData(mon, MON_DATA_TERA_TYPE);
#endif
    out->hpPercent = isEgg ? 0 : ComputeHpPercent(hp, maxHp);

    if (isEgg)
        flags |= CUSTOM_MGBA_PARTY_SLOT_EGG;
    if (!isEgg && GetMonData(mon, MON_DATA_IS_SHINY))
        flags |= CUSTOM_MGBA_PARTY_SLOT_SHINY;
    if (!isEgg && ItemIsMail(held))
        flags |= CUSTOM_MGBA_PARTY_SLOT_MAIL;
    if (!isEgg && hp == 0)
        flags |= CUSTOM_MGBA_PARTY_SLOT_FAINTED;

    if (isBattle)
    {
        if (slotIdx == leftActiveSlot)
            flags |= CUSTOM_MGBA_PARTY_SLOT_ON_FIELD_LEFT | CUSTOM_MGBA_PARTY_SLOT_CANNOT_SWITCH;
        if (isDoubles && slotIdx == rightActiveSlot)
            flags |= CUSTOM_MGBA_PARTY_SLOT_ON_FIELD_RIGHT | CUSTOM_MGBA_PARTY_SLOT_CANNOT_SWITCH;
        if (isEgg || hp == 0)
            flags |= CUSTOM_MGBA_PARTY_SLOT_CANNOT_SWITCH;
        if (gPartyMenu.action == PARTY_ACTION_CANT_SWITCH || gPartyMenu.action == PARTY_ACTION_ABILITY_PREVENTS)
            flags |= CUSTOM_MGBA_PARTY_SLOT_CANNOT_SWITCH;
    }

    out->slotFlags = flags;
}

static void PopulateFocusDetail(struct CustomMgbaPartyFocusDetail *out,
                                struct Pokemon *mon,
                                bool32 isBattle,
                                bool32 isDoubles)
{
    enum Species sp;
    bool32 isEgg;
    u32 i;

    memset(out, 0, sizeof(*out));
    if (mon == NULL)
        return;

    sp = (enum Species)GetMonData(mon, MON_DATA_SPECIES);
    if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
        return;

    isEgg = GetMonData(mon, MON_DATA_IS_EGG);
    out->species = (u16)sp;
    out->isEgg = isEgg ? 1 : 0;
    out->pokeball = (u8)GetMonData(mon, MON_DATA_POKEBALL);
    out->friendship = (u8)GetMonData(mon, MON_DATA_FRIENDSHIP);
    out->personality = GetMonData(mon, MON_DATA_PERSONALITY);

    if (isEgg)
        return;

    out->ability = (u16)GetMonAbility(mon);
    out->heldItem = (u16)GetMonData(mon, MON_DATA_HELD_ITEM);
    out->isShiny = GetMonData(mon, MON_DATA_IS_SHINY) ? 1 : 0;
    out->gender = EncodeGender(GetMonGender(mon));
    out->teraType = (u8)GetMonData(mon, MON_DATA_TERA_TYPE);
    out->nature = (u8)GetMonData(mon, MON_DATA_HIDDEN_NATURE);
    out->originalNature = (u8)GetNatureFromPersonality(out->personality);

    out->stats[0] = (u16)GetMonData(mon, MON_DATA_MAX_HP);
    out->stats[1] = (u16)GetMonData(mon, MON_DATA_ATK);
    out->stats[2] = (u16)GetMonData(mon, MON_DATA_DEF);
    out->stats[3] = (u16)GetMonData(mon, MON_DATA_SPATK);
    out->stats[4] = (u16)GetMonData(mon, MON_DATA_SPDEF);
    out->stats[5] = (u16)GetMonData(mon, MON_DATA_SPEED);

    out->evs[0] = (u8)GetMonData(mon, MON_DATA_HP_EV);
    out->evs[1] = (u8)GetMonData(mon, MON_DATA_ATK_EV);
    out->evs[2] = (u8)GetMonData(mon, MON_DATA_DEF_EV);
    out->evs[3] = (u8)GetMonData(mon, MON_DATA_SPATK_EV);
    out->evs[4] = (u8)GetMonData(mon, MON_DATA_SPDEF_EV);
    out->evs[5] = (u8)GetMonData(mon, MON_DATA_SPEED_EV);

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move mv = (enum Move)GetMonData(mon, MON_DATA_MOVE1 + i);
        enum Type mType;
        u8 ppBonuses = (u8)GetMonData(mon, MON_DATA_PP_BONUSES);

        out->moves[i] = (u16)mv;
        if (mv == MOVE_NONE)
            continue;

        mType = GetMoveType(mv);
        out->movePp[i] = (u8)GetMonData(mon, MON_DATA_PP1 + i);
        out->moveMaxPp[i] = (u8)CalculatePPWithBonus(mv, ppBonuses, i);
        out->moveTypes[i] = (u8)mType;
        out->moveCategories[i] = (u8)GetMoveCategory(mv);
        out->movePower[i] = (u16)GetMovePower(mv);

        if (isBattle)
        {
            u8 effL = (u8)ComputePublicTypeEff(mv, mType, &sPartyUi.activeOpp[0]);
            u8 effR = isDoubles ? (u8)ComputePublicTypeEff(mv, mType, &sPartyUi.activeOpp[1]) : 0u;
            out->moveEffVsOpp[i] = (u8)((effL & 0x0Fu) | ((effR & 0x0Fu) << 4));
        }
    }
}

#if CUSTOM_PASSIVE_ABILITY
/*
 * Resolves a player party slot's effective passive ability for HPT9.
 * Uses live battle passive state for alive on-field battle-ordered slots
 * (`leftActive` / `rightActive`, reflecting Gastro Acid, Neutralizing Gas,
 * form changes, and Transform) and falls back to species table lookup for
 * benched, fainted/absent, or overworld party slots.
 *
 * Params:
 *   slotIdx     - Player party slot index [0..PARTY_SIZE - 1] (battle-ordered in battle).
 *   mon         - Backing struct Pokemon for slotIdx (NULL returns ABILITY_NONE).
 *   isBattle    - TRUE in PARTY_MENU_TYPE_IN_BATTLE, FALSE in field party.
 *   isDoubles   - TRUE when Doubles layout/battle is active.
 *   leftActive  - Battle-ordered slot index for B_POSITION_PLAYER_LEFT (or 0xFF).
 *   rightActive - Battle-ordered slot index for B_POSITION_PLAYER_RIGHT (or 0xFF).
 * Returns:
 *   Effective passive enum Ability, or ABILITY_NONE when Egg/OFF/duplicate/suppressed.
 */
static enum Ability ResolvePlayerPartyPassive(u8 slotIdx,
                                              struct Pokemon *mon,
                                              bool32 isBattle,
                                              bool32 isDoubles,
                                              u8 leftActive,
                                              u8 rightActive)
{
    enum Species sp;

    // Guard NULL pointer, disabled toggle, empty species, or unhatched Egg.
    if (mon == NULL || !CustomPassive_IsEnabled())
        return ABILITY_NONE;
    sp = (enum Species)GetMonData(mon, MON_DATA_SPECIES);
    if (sp == SPECIES_NONE || sp >= NUM_SPECIES || GetMonData(mon, MON_DATA_IS_EGG))
        return ABILITY_NONE;

    // Map battle-ordered active slots (leftActive/rightActive) to live field battlers.
    if (isBattle)
    {
        u32 pos = B_POSITION_ABSENT;

        if (slotIdx == leftActive)
            pos = B_POSITION_PLAYER_LEFT;
        else if (isDoubles && slotIdx == rightActive)
            pos = B_POSITION_PLAYER_RIGHT;

        if (pos != B_POSITION_ABSENT)
        {
            enum BattlerId battler = GetBattlerAtPosition(pos);

            // Use live passive while battler is alive and unlocked on field; locked active mons still expose species passive for EXP display.
            if (battler < gBattlersCount
             && battler < MAX_BATTLERS_COUNT
             && GetBattlerSide(battler) == B_SIDE_PLAYER
             && !(gAbsentBattlerFlags & (1u << battler))
             && gBattleMons[battler].species != SPECIES_NONE
             && gBattleMons[battler].hp > 0)
            {
                enum Ability live = CustomPassive_GetPublicBattlerPassive(battler);
                if (live != ABILITY_NONE || CustomPassive_IsSpeciesUnlocked(sp))
                    return live;
            }
        }
    }

    // Benched, fainted/absent, and overworld party slots resolve from species + normal ability.
    return CustomPassive_GetEffectiveSpeciesPassive(sp, GetMonAbility(mon));
}

/*
 * Resolves a previously seen benched/fainted opponent tracker slot's publicly
 * revealed passive ability without leaking unrevealed slots or Illusion identity.
 *
 * Params:
 *   trackerIdx - Index into sPartyUi.oppEntries[] [0..PARTY_SIZE - 1].
 *   entry      - Revealed tracker entry (non-NULL, entry->revealed == TRUE).
 * Returns:
 *   Effective passive ONLY when the matched opponent party slot's reveal bit
 *   is set in partyRevealedMask; otherwise ABILITY_NONE.
 */
static enum Ability ResolveOpponentBenchedPassive(u8 trackerIdx,
                                                  const struct CustomPartyOppTrackEntry *entry)
{
    static const enum BattleTrainer sOppTrainers[2] = { B_TRAINER_OPPONENT_A, B_TRAINER_OPPONENT_B };
    u32 trainerCount = HasAnyBattleFlags(BATTLE_TYPE_TWO_OPPONENTS | BATTLE_TYPE_MULTI) ? 2u : 1u;
    u32 t;
    u32 p;

    // Guard NULL entry, disabled toggle, or empty observed species.
    if (entry == NULL || !entry->revealed || !CustomPassive_IsEnabled())
        return ABILITY_NONE;
    if (entry->observedSpecies == SPECIES_NONE || entry->observedSpecies >= NUM_SPECIES)
        return ABILITY_NONE;

    // Primary match by personality + OT ID survives Mega Evolution and Colosseum slicing.
    for (t = 0; t < trainerCount; t++)
    {
        enum BattleTrainer trainer = sOppTrainers[t];
        for (p = 0; p < PARTY_SIZE; p++)
        {
            struct Pokemon *mon = &gParties[trainer][p];
            enum Species sp = (enum Species)GetMonData(mon, MON_DATA_SPECIES);

            if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
                continue;
            if (GetMonData(mon, MON_DATA_PERSONALITY) == entry->personality
             && GetMonData(mon, MON_DATA_OT_ID) == entry->otId)
                return CustomPassive_GetPublicOppPartyPassive(trainer, (u8)p, (enum Species)entry->observedSpecies, GetMonAbility(mon));
        }
    }

    // Secondary match for blind/wild trainers where tracker index maps 1:1 to OPPONENT_A.
    if (sPartyUi.oppTrackerMode != CUSTOM_MGBA_PARTY_OPP_PREVIEW_6 && trackerIdx < PARTY_SIZE)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_OPPONENT_A][trackerIdx];
        enum Species sp = (enum Species)GetMonData(mon, MON_DATA_SPECIES);

        if (sp != SPECIES_NONE && sp < NUM_SPECIES)
            return CustomPassive_GetPublicOppPartyPassive(B_TRAINER_OPPONENT_A, trackerIdx, (enum Species)entry->observedSpecies, GetMonAbility(mon));
    }

    return ABILITY_NONE;
}
#endif

static void PopulateOpponentTrackerPacket(struct CustomMgbaPartyUiPacket *pkt, bool32 isDoubles)
{
    u32 i;

    EnsureBattleTrackerInitialized();
    pkt->oppTrackerMode = sPartyUi.oppTrackerMode;
    pkt->oppTrackerCount = sPartyUi.oppCount;
    pkt->activeOppSlots[0] = sPartyUi.activeOpp[0].trackerSlot;
    pkt->activeOppSlots[1] = isDoubles ? sPartyUi.activeOpp[1].trackerSlot : 0xFF;

    for (i = 0; i < sPartyUi.oppCount && i < PARTY_SIZE; i++)
    {
        const struct CustomPartyOppTrackEntry *e = &sPartyUi.oppEntries[i];
        struct CustomMgbaPartyOppSlot *out = &pkt->oppTracker[i];
        bool32 activeLeft = (sPartyUi.activeOpp[0].trackerSlot == i);
        bool32 activeRight = (isDoubles && sPartyUi.activeOpp[1].trackerSlot == i);

        if (!e->valid)
            continue;

        if (activeLeft || activeRight)
        {
            const struct CustomPartyOppActiveView *act = activeLeft ? &sPartyUi.activeOpp[0] : &sPartyUi.activeOpp[1];
            out->species = act->visualSpecies;
            out->state = activeLeft ? CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT
                                    : CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_RIGHT;
            out->type1 = act->type1;
            out->type2 = act->type2;
            out->typeDisplayPolicy = act->policy;
            out->revealFlags = act->isDisguise ? 0u : e->revealFlags;
            out->teraType = (out->revealFlags & CUSTOM_MGBA_PARTY_OPP_TERA_REVEALED) ? e->teraType : 0u;
            out->hpFrac = act->hpFrac;
            out->statusAilment = act->statusAilment;
#if CUSTOM_PASSIVE_ABILITY
            if (!act->isDisguise)
            {
                u32 pos = activeLeft ? B_POSITION_OPPONENT_LEFT : B_POSITION_OPPONENT_RIGHT;
                enum BattlerId oppBattler = GetBattlerAtPosition(pos);
                out->passiveAbility = (u16)CustomPassive_GetPublicBattlerPassive(oppBattler);
            }
#endif
        }
        else if (e->revealed)
        {
            out->species = e->observedSpecies;
            out->state = e->fainted ? CUSTOM_MGBA_PARTY_OPP_STATE_FAINTED
                                    : CUSTOM_MGBA_PARTY_OPP_STATE_SEEN_BENCH;
            out->type1 = e->observedType1;
            out->type2 = e->observedType2;
            out->typeDisplayPolicy = TYPE_DISPLAY_PUBLIC;
            out->revealFlags = e->revealFlags;
            out->teraType = (out->revealFlags & CUSTOM_MGBA_PARTY_OPP_TERA_REVEALED) ? e->teraType : 0u;
            out->hpFrac = e->fainted ? 0u : e->hpFrac;
            out->statusAilment = e->fainted ? CUSTOM_MGBA_BATTLE_STATUS_NONE : e->statusAilment;
#if CUSTOM_PASSIVE_ABILITY
            out->passiveAbility = (u16)ResolveOpponentBenchedPassive((u8)i, e);
#endif
        }
        else if (sPartyUi.oppTrackerMode == CUSTOM_MGBA_PARTY_OPP_PREVIEW_6)
        {
            // Previewed but not yet seen on field: dimmed preview sprite + preview type policy.
            out->species = e->previewSpecies;
            out->state = CUSTOM_MGBA_PARTY_OPP_STATE_UNSEEN_PREVIEW;
            out->type1 = e->observedType1;
            out->type2 = e->observedType2;
            out->typeDisplayPolicy = e->basePolicy;
            out->revealFlags = 0;
            out->teraType = 0;
            out->hpFrac = 0;
            out->statusAilment = CUSTOM_MGBA_BATTLE_STATUS_NONE;
        }
        else
        {
            // Blind overworld trainer slot: conceal completely until sent out.
            out->species = SPECIES_NONE;
            out->state = CUSTOM_MGBA_PARTY_OPP_STATE_UNSEEN_BLIND;
            out->type1 = TYPE_NONE;
            out->type2 = TYPE_NONE;
            out->typeDisplayPolicy = TYPE_DISPLAY_HIDDEN;
            out->revealFlags = 0;
            out->teraType = 0;
            out->hpFrac = 0;
            out->statusAilment = CUSTOM_MGBA_BATTLE_STATUS_NONE;
        }
    }
}

void CustomPartyUi_BuildPacket(struct CustomMgbaPartyUiPacket *outPkt,
                               const struct CustomPartyUiMenuSnapshot *snap)
{
    bool32 isBattle;
    bool32 isDoubles;
    bool32 isWild;
    u8 partyCount;
    u8 cursorSlot;
    u8 leftActive = 0xFF;
    u8 rightActive = 0xFF;
    u8 flags = 0;
    u32 i;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_PARTY_UI_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_PARTY_UI_V1;
    outPkt->active = 1;
#if CUSTOM_BALANCE
    outPkt->balanceModeMask = CustomBalance_GetActiveModeMask();
#endif

    isBattle = (gPartyMenu.menuType == PARTY_MENU_TYPE_IN_BATTLE);
    isDoubles = (isBattle && (gPartyMenu.layout == PARTY_LAYOUT_DOUBLE || (gBattleTypeFlags & BATTLE_TYPE_DOUBLE) != 0));
    isWild = (isBattle && (gBattleTypeFlags & BATTLE_TYPE_TRAINER) == 0);

    outPkt->mode = isBattle ? CUSTOM_MGBA_PARTY_MODE_IN_BATTLE : CUSTOM_MGBA_PARTY_MODE_FIELD;
    if (isBattle)
        CustomBattleTimer_GetHudSnapshot(&outPkt->timerTurnTenths, &outPkt->timerTotalSeconds, &outPkt->timerFlags);
    outPkt->subState = (snap != NULL) ? snap->subState : CUSTOM_MGBA_PARTY_SUB_BROWSE;
    outPkt->isDoubles = isDoubles ? 1 : 0;
    outPkt->isWild = isWild ? 1 : 0;

    // Count contiguous valid player party slots (party_menu keeps battle order during IN_BATTLE).
    partyCount = 0;
    for (i = 0; i < PARTY_SIZE; i++)
    {
        enum Species sp = (enum Species)GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES);
        if (sp != SPECIES_NONE && sp < NUM_SPECIES)
            partyCount = (u8)(i + 1);
    }
    outPkt->partyCount = partyCount;

    if (snap != NULL && snap->cursorSlot >= 0 && snap->cursorSlot < (s8)partyCount)
        cursorSlot = (u8)snap->cursorSlot;
    else if (partyCount > 0)
        cursorSlot = 0;
    else
        cursorSlot = 0xFF;

    outPkt->cursorSlot = cursorSlot;
    outPkt->reorderSrcSlot = (snap != NULL && snap->reorderSrcSlot >= 0 && snap->reorderSrcSlot < (s8)partyCount)
        ? (u8)snap->reorderSrcSlot : 0xFF;

    // Identify currently active field slot(s) in battle-ordered party_menu slots.
    if (isBattle && partyCount > 0)
    {
        leftActive = 0;
        outPkt->activeFieldMask |= (1u << 0);
        if (isDoubles && partyCount > 1)
        {
            rightActive = 1;
            outPkt->activeFieldMask |= (1u << 1);
        }
    }
    outPkt->activeFieldSlotLeft = leftActive;
    outPkt->activeFieldSlotRight = rightActive;
    outPkt->activeOppSlots[0] = 0xFF;
    outPkt->activeOppSlots[1] = 0xFF;

    for (i = 0; i < partyCount; i++)
    {
        PopulatePlayerSlot(&outPkt->slots[i],
                           &gParties[B_TRAINER_PLAYER][i],
                           (u8)i,
                           isBattle,
                           isDoubles,
                           leftActive,
                           rightActive);
#if CUSTOM_PASSIVE_ABILITY
        outPkt->partyPassiveAbilities[i] = (u16)ResolvePlayerPartyPassive(
            (u8)i, &gParties[B_TRAINER_PLAYER][i], isBattle, isDoubles, leftActive, rightActive);
        if (CustomPassive_IsEnabled())
        {
            enum Species slotSp = (enum Species)GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES_OR_EGG);
            outPkt->partyPassiveUnlockedMask |= CUSTOM_MGBA_PASSIVE_ELIG_VALID;
            if (slotSp != SPECIES_NONE && slotSp != SPECIES_EGG && CustomPassive_IsSpeciesUnlocked(slotSp))
                outPkt->partyPassiveUnlockedMask |= (u8)(1u << i);
        }
#endif
    }

    if (isBattle)
    {
        PopulateOpponentTrackerPacket(outPkt, isDoubles);
    }
    else
    {
        outPkt->oppTrackerMode = CUSTOM_MGBA_PARTY_OPP_NONE;
        outPkt->oppTrackerCount = 0;
    }

    if (cursorSlot < partyCount)
    {
        PopulateFocusDetail(&outPkt->focus, &gParties[B_TRAINER_PLAYER][cursorSlot], isBattle, isDoubles);
#if CUSTOM_PASSIVE_ABILITY
        outPkt->focus.passiveAbility = outPkt->partyPassiveAbilities[cursorSlot];
        if (outPkt->focus.passiveAbility != ABILITY_NONE)
        {
            enum Species fSp = (enum Species)GetMonData(&gParties[B_TRAINER_PLAYER][cursorSlot], MON_DATA_SPECIES_OR_EGG);
            if (fSp != SPECIES_NONE && fSp != SPECIES_EGG)
            {
                u8 pflags = CUSTOM_MGBA_PASSIVE_FLAG_HAS_EXP_META;
                if (CustomPassive_IsAllUnlockedMode())
                    pflags |= CUSTOM_MGBA_PASSIVE_FLAG_ALL_UNLOCKED | CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED;
                else if (CustomPassive_IsSpeciesUnlocked(fSp))
                    pflags |= CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED;
                outPkt->focus.passiveFlags = pflags;
                outPkt->focus.passiveExp = CustomPassive_GetSpeciesExp(fSp);
                outPkt->focus.passiveExpReq = CustomPassive_GetRequiredExp(fSp);
            }
        }
#endif
    }

    if (snap != NULL)
    {
        u8 actCount = (snap->actionCount > 8u) ? 8u : snap->actionCount;
        outPkt->actionCount = actCount;
        outPkt->actionCursor = (snap->actionCursor < actCount) ? snap->actionCursor : 0u;
        for (i = 0; i < actCount; i++)
        {
            outPkt->actionIds[i] = snap->actionIds[i];
            outPkt->actionMoveIds[i] = snap->actionMoveIds[i];
        }
        outPkt->messageId = snap->messageId;
        outPkt->bannerItemId = snap->bannerItemId;
        outPkt->bannerSpeciesId = snap->bannerSpeciesId;
        if (snap->canEditStatus)
            flags |= CUSTOM_MGBA_PARTY_FLAG_CAN_STATUS_HPT3;
        if (snap->canEditMoves)
            flags |= CUSTOM_MGBA_PARTY_FLAG_CAN_MOVES_HPT4;
        if (snap->yesNoCursorNo)
            flags |= CUSTOM_MGBA_PARTY_FLAG_YESNO_CURSOR_NO;
    }

    if (isBattle)
    {
        if (gPartyMenu.action == PARTY_ACTION_SEND_OUT)
            flags |= CUSTOM_MGBA_PARTY_FLAG_FORCED_SWITCH;
#if CUSTOM_BATTLE_HUD
        flags |= CUSTOM_MGBA_PARTY_FLAG_CAN_HUD_HPT5;
#endif
        if (cursorSlot < partyCount && (outPkt->slots[cursorSlot].slotFlags & CUSTOM_MGBA_PARTY_SLOT_CANNOT_SWITCH))
            flags |= CUSTOM_MGBA_PARTY_FLAG_SWITCH_BLOCKED;
    }
    else if (partyCount >= 2)
    {
        flags |= CUSTOM_MGBA_PARTY_FLAG_CAN_REORDER;
    }

    outPkt->flags = flags;
}

void CustomPartyUi_SyncPartyMenu(const struct CustomPartyUiMenuSnapshot *snap)
{
    struct CustomMgbaPartyUiPacket pkt;

    if (!CustomPartyUi_IsSupportedPartyMenu())
    {
        CustomPartyUi_Hide();
        return;
    }

    // Yield host overlay cleanly whenever HPTK Pokedex or HPT5 Field HUD is temporarily opened over battle party.
#if CUSTOM_POKEDEX_HD_UI
    if (CustomPokedexUi_IsOpen())
    {
        sPartyUi.overlayOwned = FALSE;
        sPartyUi.hasLastPacket = FALSE;
        return;
    }
#endif
#if CUSTOM_BATTLE_HUD
    if (CustomBattleHud_IsOpen())
    {
        sPartyUi.overlayOwned = FALSE;
        sPartyUi.hasLastPacket = FALSE;
        return;
    }
#endif

    // Keep HPT9 visible throughout fade-out so the vanilla English PartyMenu never flashes;
    // release the overlay only once the screen reaches pure black (y >= 15).
    if (gPaletteFade.active && gPaletteFade.yDec == FALSE && gPaletteFade.targetY == 16)
    {
        if (gPaletteFade.y >= 15)
            CustomPartyUi_Hide();
        return;
    }

    CustomPartyUi_BuildPacket(&pkt, snap);
    if (!sPartyUi.overlayOwned || !sPartyUi.hasLastPacket || !IsPartyPacketPayloadEqual(&pkt, &sPartyUi.lastPacket))
    {
        CustomMgbaExt_PublishPartyUi(&pkt);
        sPartyUi.lastPacket = pkt;
        sPartyUi.hasLastPacket = TRUE;
        sPartyUi.overlayOwned = TRUE;
    }
}

void CustomPartyUi_Hide(void)
{
    if (!sPartyUi.overlayOwned)
        return;

    sPartyUi.overlayOwned = FALSE;
    sPartyUi.hasLastPacket = FALSE;
    CustomMgbaExt_HideOverlay();
}

void CustomPartyUi_NotifyYieldedToSubOverlay(void)
{
    sPartyUi.overlayOwned = FALSE;
    sPartyUi.hasLastPacket = FALSE;
}

bool32 CustomPartyUi_OpenBattlePokedex(u16 rawVkeys, u8 focusSlot)
{
#if CUSTOM_POKEDEX_HD_UI
    struct CustomPokedexBattleEntry entries[CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES];
    u8 count = 0;
    u8 initialIdx = 0;
    u32 i;
    bool32 isDoubles = IsDoubleBattle();

    EnsureBattleTrackerInitialized();

    // 1. Player party non-egg Pokemon (form switching allowed for own party).
    for (i = 0; i < gPartiesCount[B_TRAINER_PLAYER] && i < PARTY_SIZE && count < CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES; i++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][i];
        u16 sp;

        if (!GetMonData(mon, MON_DATA_SANITY_HAS_SPECIES) || GetMonData(mon, MON_DATA_IS_EGG))
            continue;
        sp = (u16)GetMonData(mon, MON_DATA_SPECIES);
        if (sp == SPECIES_NONE || sp >= NUM_SPECIES)
            continue;
        if (focusSlot != 0xFFu && i == focusSlot)
            initialIdx = count;
        entries[count].species = sp;
        entries[count].isOpponent = FALSE;
        entries[count].allowForms = TRUE;
        count++;
    }

    // 2. Public opponent tracker entries only (never hidden Illusion species, never UNSEEN_BLIND,
    //    and allowForms = FALSE so unrevealed Mega/G-Max/battle forms are never spoiled).
    for (i = 0; i < sPartyUi.oppCount && i < PARTY_SIZE && count < CUSTOM_POKEDEX_MAX_BATTLE_ENTRIES; i++)
    {
        const struct CustomPartyOppTrackEntry *e = &sPartyUi.oppEntries[i];
        bool32 activeLeft = (sPartyUi.activeOpp[0].trackerSlot == i);
        bool32 activeRight = (isDoubles && sPartyUi.activeOpp[1].trackerSlot == i);
        u16 pubSpecies = SPECIES_NONE;

        if (!e->valid)
            continue;

        if (activeLeft || activeRight)
        {
            const struct CustomPartyOppActiveView *act = activeLeft ? &sPartyUi.activeOpp[0] : &sPartyUi.activeOpp[1];
            pubSpecies = act->visualSpecies;
        }
        else if (e->revealed)
        {
            pubSpecies = e->observedSpecies;
        }
        else if (sPartyUi.oppTrackerMode == CUSTOM_MGBA_PARTY_OPP_PREVIEW_6)
        {
            pubSpecies = e->previewSpecies;
        }

        if (pubSpecies == SPECIES_NONE || pubSpecies >= NUM_SPECIES)
            continue;

        entries[count].species = pubSpecies;
        entries[count].isOpponent = TRUE;
        entries[count].allowForms = FALSE;
        count++;
    }

    if (count > 0 && CustomPokedexUi_OpenBattleRestricted(entries, count, initialIdx, rawVkeys))
    {
        sPartyUi.overlayOwned = FALSE;
        sPartyUi.hasLastPacket = FALSE;
        sPartyUi.prevVkeys = rawVkeys;
        PlaySE(SE_SELECT);
        return TRUE;
    }
#else
    (void)rawVkeys;
    (void)focusSlot;
#endif
    return FALSE;
}

bool32 CustomPartyUi_TryStepBattleHudSubOverlay(u16 rawVkeys)
{
    u16 newVkeys;

    if (!CustomPartyUi_IsSupportedPartyMenu() || gPartyMenu.menuType != PARTY_MENU_TYPE_IN_BATTLE)
        return FALSE;

#if CUSTOM_POKEDEX_HD_UI
    // While HPTK BATTLE_RESTRICTED Pokedex is open, route all input to HPTK and force HPT9 redraw on close.
    if (CustomPokedexUi_IsOpen())
    {
        CustomPokedexUi_StepLiveFrame(gMain.newKeys, gMain.heldKeys, rawVkeys);
        sPartyUi.prevVkeys = rawVkeys;
        if (!CustomPokedexUi_IsOpen())
            sPartyUi.hasLastPacket = FALSE;
        return TRUE;
    }
#endif

#if CUSTOM_BATTLE_HUD
    // While HPT5 Field HUD is open, route all input to HPT5 and force HPT9 redraw upon close.
    if (CustomBattleHud_IsOpen())
    {
        CustomBattleHud_StepInput(gMain.newKeys, rawVkeys);
        sPartyUi.prevVkeys = rawVkeys;
        if (!CustomBattleHud_IsOpen())
            sPartyUi.hasLastPacket = FALSE;
        return TRUE;
    }
#endif

    newVkeys = (u16)(rawVkeys & (u16)(~sPartyUi.prevVkeys));

#if CUSTOM_POKEDEX_HD_UI
    // [START] / [ZR] (or [G]/[R3] fallback) opens BATTLE_RESTRICTED Pokedex from HPT9.
    if ((newVkeys & (CUSTOM_MGBA_VKEY_ZR | CUSTOM_MGBA_VKEY_POKEDEX)) || (gMain.newKeys & START_BUTTON))
    {
        u8 focusSlot = (gPartyMenu.slotId >= 0 && gPartyMenu.slotId < PARTY_SIZE)
            ? (u8)gPartyMenu.slotId
            : 0xFFu;
        if (CustomPartyUi_OpenBattlePokedex(rawVkeys, focusSlot))
            return TRUE;
    }
#endif

#if CUSTOM_BATTLE_HUD
    if (newVkeys & CUSTOM_MGBA_VKEY_ZL)
    {
        enum BattlerId acting = (gBattlerInMenuId < gBattlersCount)
            ? gBattlerInMenuId
            : GetBattlerAtPosition(B_POSITION_PLAYER_LEFT);
        sPartyUi.overlayOwned = FALSE;
        sPartyUi.hasLastPacket = FALSE;
        sPartyUi.prevVkeys = rawVkeys;
        PlaySE(SE_SELECT);
        CustomBattleHud_Open(acting, rawVkeys);
        return TRUE;
    }
#endif
    return FALSE;
}

void CustomPartyUi_LatchVkeys(u16 rawVkeys)
{
    sPartyUi.prevVkeys = rawVkeys;
}

void CustomPartyUi_DismissOverlaysForTimer(void)
{
#if CUSTOM_POKEDEX_HD_UI
    if (CustomPokedexUi_IsOpen())
        CustomPokedexUi_CloseImmediate();
#endif
#if CUSTOM_BATTLE_HUD
    for (u32 i = 0u; i < 2u && CustomBattleHud_IsOpen(); i++)
        CustomBattleHud_StepInput(B_BUTTON, 0);
#endif
    CustomPartyUi_Hide();
}

u16 CustomPartyUi_ConsumeShortcutVkeys(u16 rawVkeys)
{
    u16 rising;

    if (!CustomPartyUi_IsSupportedPartyMenu())
    {
        sPartyUi.prevVkeys = rawVkeys;
        return 0;
    }

    rising = (u16)((rawVkeys & (u16)(~sPartyUi.prevVkeys)) & (CUSTOM_MGBA_VKEY_X | CUSTOM_MGBA_VKEY_Y));
    sPartyUi.prevVkeys = rawVkeys;
    return rising;
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI
