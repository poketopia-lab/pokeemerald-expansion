#include "global.h"
#include "bg.h"
#include "battle.h"
#include "event_data.h"
#include "field_screen_effect.h"
#include "gpu_regs.h"
#include "item.h"
#include "load_save.h"
#include "mail.h"
#include "main.h"
#include "money.h"
#include "new_game.h"
#include "option_menu.h"
#include "overworld.h"
#include "palette.h"
#include "play_time.h"
#include "pokedex.h"
#include "pokemon.h"
#include "pokemon_storage_system.h"
#include "save.h"
#include "scanline_effect.h"
#include "script_pokemon_util.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "task.h"
#include "text.h"
#include "constants/characters.h"
#include "constants/flags.h"
#include "constants/game_stat.h"
#include "constants/items.h"
#include "constants/map_groups.h"
#include "constants/maps.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/rgb.h"
#include "constants/songs.h"
#include "constants/species.h"
#include "custom/battle_teams.h"
#include "custom/box_ui.h"
#include "custom/colosseum.h"
#include "custom/colosseum_lobby.h"
#include "custom/colosseum_ui.h"
#include "custom/economy.h"
#include "custom/mgba_ext.h"
#include "custom/owned_items.h"
#include "custom/pokedex_ui.h"
#include "custom/poketopia_home.h"
#if CUSTOM_QUEST
#include "custom/quest.h"
#include "custom/quest_ui.h"
#endif
#include "custom/save_data.h"
#include "custom/scout.h"
#include "custom/scout_ui.h"
#include "custom/state_editor_ui.h"
#include "custom/team_editor.h"

#if CUSTOM_POKETOPIA_HOME && CUSTOM_MGBA_EXT

static EWRAM_DATA struct CustomHomeState sHomeState = {0};
static EWRAM_DATA bool8 sLaunchOpeningOnBoot = FALSE;
static EWRAM_DATA u8 sSparringLastOutcome = 0;

/*
 * Default GBA-encoded trainer name used when New Game bypasses Birch speech.
 */
static const u8 sDefaultPoketopiaTrainerName[] = _("POKE");

/*
 * Gen 1 Kanto initial 6-Pokemon Lv50 6V starter party (Red-inspired roster,
 * no held items so BP item-pack progression remains meaningful).
 * Raichu is used rather than itemless Pikachu because HPT3 has no stone
 * evolution and Lightning Rod protects Charizard/Blastoise/Lapras in Doubles.
 */
static const struct CustomColosseumMonSpec sKantoStarterSpecs[CUSTOM_HOME_STARTER_COUNT] =
{
    [0] = {
        .species = SPECIES_RAICHU,
        .heldItem = ITEM_NONE,
        .abilitySlot = 2, /* ABILITY_LIGHTNING_ROD */
        .nature = NATURE_TIMID,
        .teraType = TYPE_FLYING,
        .ivSpeedZero = FALSE,
        .dynamaxLevel = 0,
        .gmaxFactor = FALSE,
        .isShiny = FALSE,
        .points = { 2, 0, 0, 32, 0, 32 },
        .moves = { MOVE_FAKE_OUT, MOVE_THUNDERBOLT, MOVE_VOLT_SWITCH, MOVE_ENCORE },
    },
    [1] = {
        .species = SPECIES_CHARIZARD,
        .heldItem = ITEM_NONE,
        .abilitySlot = 0, /* ABILITY_BLAZE */
        .nature = NATURE_TIMID,
        .teraType = TYPE_FIRE,
        .ivSpeedZero = FALSE,
        .dynamaxLevel = 0,
        .gmaxFactor = FALSE,
        .isShiny = FALSE,
        .points = { 2, 0, 0, 32, 0, 32 },
        .moves = { MOVE_HEAT_WAVE, MOVE_AIR_SLASH, MOVE_TAILWIND, MOVE_PROTECT },
    },
    [2] = {
        .species = SPECIES_VENUSAUR,
        .heldItem = ITEM_NONE,
        .abilitySlot = 0, /* ABILITY_OVERGROW */
        .nature = NATURE_MODEST,
        .teraType = TYPE_WATER,
        .ivSpeedZero = FALSE,
        .dynamaxLevel = 0,
        .gmaxFactor = FALSE,
        .isShiny = FALSE,
        .points = { 32, 0, 0, 32, 2, 0 },
        .moves = { MOVE_GIGA_DRAIN, MOVE_SLUDGE_BOMB, MOVE_SLEEP_POWDER, MOVE_PROTECT },
    },
    [3] = {
        .species = SPECIES_BLASTOISE,
        .heldItem = ITEM_NONE,
        .abilitySlot = 0, /* ABILITY_TORRENT */
        .nature = NATURE_MODEST,
        .teraType = TYPE_GRASS,
        .ivSpeedZero = FALSE,
        .dynamaxLevel = 0,
        .gmaxFactor = FALSE,
        .isShiny = FALSE,
        .points = { 32, 0, 2, 32, 0, 0 },
        .moves = { MOVE_MUDDY_WATER, MOVE_ICE_BEAM, MOVE_FAKE_OUT, MOVE_PROTECT },
    },
    [4] = {
        .species = SPECIES_SNORLAX,
        .heldItem = ITEM_NONE,
        .abilitySlot = 1, /* ABILITY_THICK_FAT */
        .nature = NATURE_ADAMANT,
        .teraType = TYPE_GHOST,
        .ivSpeedZero = FALSE,
        .dynamaxLevel = 0,
        .gmaxFactor = FALSE,
        .isShiny = FALSE,
        .points = { 32, 32, 2, 0, 0, 0 },
        .moves = { MOVE_BODY_SLAM, MOVE_HIGH_HORSEPOWER, MOVE_CRUNCH, MOVE_PROTECT },
    },
    [5] = {
        .species = SPECIES_LAPRAS,
        .heldItem = ITEM_NONE,
        .abilitySlot = 0, /* ABILITY_WATER_ABSORB */
        .nature = NATURE_MODEST,
        .teraType = TYPE_FAIRY,
        .ivSpeedZero = FALSE,
        .dynamaxLevel = 0,
        .gmaxFactor = FALSE,
        .isShiny = FALSE,
        .points = { 32, 0, 0, 32, 2, 0 },
        .moves = { MOVE_FREEZE_DRY, MOVE_HYDRO_PUMP, MOVE_THUNDERBOLT, MOVE_PROTECT },
    },
};

static void Task_PoketopiaHomeMain(u8 taskId);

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

static void SetStatus(enum CustomMgbaHomeStatusCode code, const char *utf8)
{
    sHomeState.statusCode = (u8)code;
    CopyUtf8(sHomeState.statusUtf8, utf8, sizeof(sHomeState.statusUtf8));
}

static void ClearStatus(void)
{
    sHomeState.statusCode = CUSTOM_HOME_STATUS_NONE;
    sHomeState.statusUtf8[0] = 0;
}

/*
 * Decodes SaveBlock2.playerName (GBA charset) into compact UTF-8 ASCII for
 * the HPTC header bar, falling back to "POKE" when empty or non-ASCII only.
 */
static void CopyGbaPlayerNameUtf8(u8 *dst, u32 maxBytes)
{
    u32 i;
    u32 out = 0;

    if (dst == NULL || maxBytes == 0)
        return;

    for (i = 0; i < PLAYER_NAME_LENGTH && out + 1u < maxBytes; i++)
    {
        u8 ch = gSaveBlock2Ptr->playerName[i];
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

        if (ascii != 0)
            dst[out++] = (u8)ascii;
    }

    if (out == 0)
    {
        CopyUtf8(dst, "POKE", maxBytes);
        return;
    }

    dst[out] = 0;
}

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

static u8 ComputeHpPercent(u16 hp, u16 maxHp)
{
    u32 pct;

    if (maxHp == 0 || hp == 0)
        return 0;
    pct = ((u32)hp * 100u) / (u32)maxHp;
    if (pct == 0)
        pct = 1;
    if (pct > 100u)
        pct = 100u;
    return (u8)pct;
}

static u16 CountStoredPcMons(void)
{
    u32 box;
    u32 pos;
    u16 count = 0;

    if (gPokemonStoragePtr == NULL)
        return 0;

    for (box = 0; box < TOTAL_BOXES_COUNT; box++)
    {
        for (pos = 0; pos < IN_BOX_COUNT; pos++)
        {
            u16 species = GetBoxMonData(&gPokemonStoragePtr->boxes[box][pos], MON_DATA_SPECIES);
            if (species != SPECIES_NONE && species < NUM_SPECIES)
                count++;
        }
    }

    return count;
}

static void EnsurePoketopiaLobbyMapLocation(void)
{
    const struct MapHeader *header;

    // Keep SaveBlock1 location and continueGameWarp anchored at PoketopiaLobby
    // so Flash .sav files load cleanly on stock mGBA as well as field transitions.
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_POKETOPIA_LOBBY);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_POKETOPIA_LOBBY);
    gSaveBlock1Ptr->location.warpId = WARP_ID_NONE;
    gSaveBlock1Ptr->location.x = CUSTOM_COLOSSEUM_LOBBY_SPAWN_X;
    gSaveBlock1Ptr->location.y = CUSTOM_COLOSSEUM_LOBBY_SPAWN_Y;
    gSaveBlock1Ptr->pos.x = CUSTOM_COLOSSEUM_LOBBY_SPAWN_X;
    gSaveBlock1Ptr->pos.y = CUSTOM_COLOSSEUM_LOBBY_SPAWN_Y;

    gSaveBlock1Ptr->continueGameWarp.mapGroup = MAP_GROUP(MAP_POKETOPIA_LOBBY);
    gSaveBlock1Ptr->continueGameWarp.mapNum = MAP_NUM(MAP_POKETOPIA_LOBBY);
    gSaveBlock1Ptr->continueGameWarp.warpId = WARP_ID_NONE;
    gSaveBlock1Ptr->continueGameWarp.x = CUSTOM_COLOSSEUM_LOBBY_SPAWN_X;
    gSaveBlock1Ptr->continueGameWarp.y = CUSTOM_COLOSSEUM_LOBBY_SPAWN_Y;
    SetContinueGameWarpStatus();

    CustomColosseumLobby_EnsureValidReturnWarp();

    header = Overworld_GetMapHeaderByGroupAndId(MAP_GROUP(MAP_POKETOPIA_LOBBY), MAP_NUM(MAP_POKETOPIA_LOBBY));
    if (header != NULL)
        gMapHeader = *header;
}

/* =========================================================================
 * New Game / Continue bootstrap & Kanto starter seeding
 * ========================================================================= */

void CustomHome_ResetPartyToStarters(void)
{
    u32 i;

    // Populate the 6 Lv50 6V Gen 1 Kanto starter Pokemon directly into the party.
    ZeroPlayerPartyMons();
    for (i = 0; i < CUSTOM_HOME_STARTER_COUNT; i++)
    {
        struct Pokemon *dst = &gParties[B_TRAINER_PLAYER][i];
        u16 natDex;

        CustomColosseum_BuildMonFromSpec(dst, &sKantoStarterSpecs[i], CUSTOM_COLOSSEUM_GIMMICKS_ALL);
        natDex = SpeciesToNationalPokedexNum(sKantoStarterSpecs[i].species);
        GetSetPokedexFlag(natDex, FLAG_SET_SEEN);
        GetSetPokedexFlag(natDex, FLAG_SET_CAUGHT);
    }
    CalculatePlayerPartyCount();
}

void CustomHome_ClearPartyHeldItems(void)
{
    u32 i;
    u32 partyCount = CalculatePlayerPartyCount();
    u16 noItem = ITEM_NONE;

    // Strip non-Mail held items while leaving party Pokemon and Mail slots intact.
    for (i = 0; i < partyCount && i < PARTY_SIZE; i++)
    {
        struct Pokemon *mon = &gParties[B_TRAINER_PLAYER][i];
        u16 heldItem = GetMonData(mon, MON_DATA_HELD_ITEM);

        if (heldItem == ITEM_NONE || ItemIsMail((enum Item)heldItem))
            continue;

        SetMonData(mon, MON_DATA_HELD_ITEM, &noItem);
    }
}

void CustomHome_SoftResetKeepQuest(void)
{
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Clear pack unlock bits before wiping ownedItemFlags so EnsureSaveReady() cannot backfill them.
    CustomColosseum_ResetItemPacks();
    CustomOwnedItems_ResetItemsAndBagNonKey();
    CustomBattleTeams_ClearAllHeldItemOverrides();

    // Restore starting dual-currency balances without lowering lifetimeBp or clearing cup/quest history.
    SetMoney(&gSaveBlock1Ptr->money, CUSTOM_HOME_STARTING_MONEY);
    CustomColosseum_SetBp(CUSTOM_HOME_STARTING_BP);
    if (!CheckBagHasItem(ITEM_OMNI_RING, 1))
        AddBagItem(ITEM_OMNI_RING, 1);

    // Repopulate the 6 starter Pokemon so the player is never left softlocked with an empty party.
    CustomHome_ResetPartyToStarters();
}

void CustomHome_InitNewGameData(void)
{
    // Seed SaveBlock2 trainer identity before NewGameInitData() initializes save blocks.
    gSaveBlock2Ptr->playerGender = MALE;
    StringCopy(gSaveBlock2Ptr->playerName, sDefaultPoketopiaTrainerName);

    NewGameInitData();

    // Preserve default trainer identity in case Sav2 fields were reset.
    gSaveBlock2Ptr->playerGender = MALE;
    StringCopy(gSaveBlock2Ptr->playerName, sDefaultPoketopiaTrainerName);

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Anchor save coordinates to PoketopiaLobby and set valid Littleroot return warp.
    SetWarpDestination(
        MAP_GROUP(MAP_POKETOPIA_LOBBY),
        MAP_NUM(MAP_POKETOPIA_LOBBY),
        WARP_ID_NONE,
        CUSTOM_COLOSSEUM_LOBBY_SPAWN_X,
        CUSTOM_COLOSSEUM_LOBBY_SPAWN_Y);
    SetDynamicWarpWithCoords(
        0,
        MAP_GROUP(MAP_LITTLEROOT_TOWN),
        MAP_NUM(MAP_LITTLEROOT_TOWN),
        WARP_ID_NONE,
        CUSTOM_COLOSSEUM_LOBBY_FALLBACK_X,
        CUSTOM_COLOSSEUM_LOBBY_FALLBACK_Y);
    EnsurePoketopiaLobbyMapLocation();

    // Grant starting dual-currency funds, Omni Ring, and field convenience flags.
    SetMoney(&gSaveBlock1Ptr->money, CUSTOM_HOME_STARTING_MONEY);
    CustomColosseum_AddBp(CUSTOM_HOME_STARTING_BP);
    AddBagItem(ITEM_OMNI_RING, 1);
    FlagSet(FLAG_SYS_POKEMON_GET);
    FlagSet(FLAG_SYS_B_DASH);
    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE);

    CustomHome_ResetPartyToStarters();
}

bool32 CustomHome_TryStartNewGame(void)
{
    // Leave stock mGBA / real GBA hardware completely on vanilla Birch intro.
    if (!CustomMgbaExt_Probe())
        return FALSE;

    CustomHome_InitNewGameData();
    PlayTimeCounter_Start();
    CustomHome_Init();
    SetStatus(CUSTOM_HOME_STATUS_OK, "カントー6体・¥12,000・15BPを受け取りました！");
    sLaunchOpeningOnBoot = CustomHome_ShouldStartOpeningExhibition() ? TRUE : FALSE;
    SetMainCallback2(CB2_PoketopiaHome);
    return TRUE;
}

bool32 CustomHome_TryContinueSavedGame(void)
{
    // Only take over Continue on Poketopia-extended mGBA when saved from Home Hub.
    if (!CustomMgbaExt_Probe())
        return FALSE;
    if (!CustomSave_IsValid())
        return FALSE;
    if (!CustomSave_GetFlag(CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE))
        return FALSE;

    CustomColosseum_SyncUnlockedItemPacks();
#if CUSTOM_QUEST
    CustomQuest_BackfillFromExistingSave();
#endif
    PlayTimeCounter_Start();
    EnsurePoketopiaLobbyMapLocation();
    CustomHome_Init();
    SetMainCallback2(CB2_PoketopiaHome);
    return TRUE;
}

bool32 CustomHome_StartFromOverworld(void)
{
    // Refuse when host HD extension is absent or inside restricted link/facility rooms.
    if (!CustomMgbaExt_Probe())
        return FALSE;
    if (!CustomColosseumLobby_IsInLobby() && !CustomColosseumLobby_CanEnterFromCurrentMap())
        return FALSE;

    if (!CustomColosseumLobby_IsInLobby())
        CustomColosseumLobby_PrepareReturnWarp();

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE);
    EnsurePoketopiaLobbyMapLocation();
    CustomHome_Init();
    SetMainCallback2(CB2_PoketopiaHome);
    return TRUE;
}

/* =========================================================================
 * Phase B.5 Staged Home Progression, Clear-Getter Goals & Additive Rating
 * ========================================================================= */

static bool32 IsStarterSpecies(u16 species)
{
    u32 i;
    for (i = 0; i < CUSTOM_HOME_STARTER_COUNT; i++)
    {
        if (sKantoStarterSpecs[i].species == species)
            return TRUE;
    }
    return FALSE;
}

static bool32 HasRecruitedNewMon(u16 pcMonCount)
{
    u32 i;

    if (pcMonCount > 0)
        return TRUE;
    for (i = 0; i < PARTY_SIZE; i++)
    {
        u16 species = GetMonData(&gParties[B_TRAINER_PLAYER][i], MON_DATA_SPECIES);
        if (species != SPECIES_NONE && species < NUM_SPECIES && !IsStarterSpecies(species))
            return TRUE;
    }
    return FALSE;
}

bool32 CustomHome_ShouldStartOpeningExhibition(void)
{
    const struct CustomColosseumSaveData *colSave;

    if (!CustomSave_IsValid())
        return FALSE;
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_ONBOARDING_DONE))
        return FALSE;
    if (CustomSave_GetFlag(CUSTOM_SAVE_FLAG_HOME_ALL_UNLOCKED) || CustomColosseum_IsSandboxUnlocked())
        return FALSE;

    // Existing saves that already have Colosseum history skip the intro automatically.
    colSave = CustomColosseum_GetSaveData();
    if (colSave != NULL
     && (colSave->totalWins > 0 || colSave->totalLosses > 0 || colSave->lifetimeBp > CUSTOM_HOME_STARTING_BP))
        return FALSE;

    return TRUE;
}

void CustomHome_NotifyOpeningComplete(bool32 earnedReward, const char *toastUtf8)
{
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    CustomSave_SetFlag(CUSTOM_SAVE_FLAG_ONBOARDING_DONE);
    if (earnedReward)
        sHomeState.animHintFlags |= CUSTOM_HOME_ANIM_OPENING_REWARD;
    if (toastUtf8 != NULL && toastUtf8[0] != '\0')
        SetStatus(CUSTOM_HOME_STATUS_OK, toastUtf8);
#if CUSTOM_QUEST
    CustomQuest_EvaluateAndNotify();
#endif
}

u8 CustomHome_ComputeProgression(u16 *outUnlockedMask,
                                 u8 *outGoalMask,
                                 u8 *outNextGoalId,
                                 u16 *outRating,
                                 u8 *outRankTier)
{
    const struct CustomColosseumSaveData *colSave = CustomColosseum_GetSaveData();
    u16 totalWins = (colSave != NULL) ? colSave->totalWins : 0u;
    u32 lifetimeBp = (colSave != NULL) ? colSave->lifetimeBp : 0u;
    u16 pcMonCount = CountStoredPcMons();
    u16 stdClears = 0;
    u16 masterClears = 0;
    u16 totalClears = 0;
    bool32 gateCleared = FALSE;
    bool32 anyMasterCleared = FALSE;
    bool32 allUnlockedOverride;
    u8 stage;
    u16 unlockedMask;
    u8 goalMask = 0;
    u8 nextGoal = 0xFFu;
    u32 rating32;
    u16 rating;
    u8 rankTier;
    u32 i;

    for (i = 0; i < CUSTOM_COLOSSEUM_COUNT; i++)
    {
        const struct CustomColosseumCupRecord *rec = CustomColosseum_GetCupRecord((enum CustomColosseumId)i);
        if (rec == NULL)
            continue;
        totalClears = (u16)(totalClears + rec->singlesClears + rec->doublesClears);
        if (rec->singlesClearRank >= 1u)
            stdClears++;
        if (rec->doublesClearRank >= 1u)
            stdClears++;
        if (rec->singlesClearRank >= 2u)
        {
            masterClears++;
            anyMasterCleared = TRUE;
        }
        if (rec->doublesClearRank >= 2u)
        {
            masterClears++;
            anyMasterCleared = TRUE;
        }
        if (i == CUSTOM_COLOSSEUM_GATE && (rec->singlesClearRank >= 1u || rec->doublesClearRank >= 1u))
            gateCleared = TRUE;
    }

    // Determine progressive Home Hub stage (1..3); veterans/sandbox override straight to Stage 3.
    allUnlockedOverride = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_HOME_ALL_UNLOCKED)
                       || CustomColosseum_IsSandboxUnlocked();
    if (allUnlockedOverride || totalWins >= 3u || totalClears >= 1u)
        stage = 3u;
    else if (totalWins >= 1u)
        stage = 2u;
    else
        stage = 1u;

    // Build bitmask of unlocked dashboard cards for the current stage:
    // Stage 1 opens the full core gameplay loop (Colosseum / Scout / Training /
    // Organize / BP Shop / Options / Save) immediately after the Opening battle;
    // Records unlocks after 1 win, and Battle Teams / Field unlock at Stage 3.
    unlockedMask = (u16)((1u << CUSTOM_HOME_ITEM_COLOSSEUM)
                       | (1u << CUSTOM_HOME_ITEM_SCOUT)
                       | (1u << CUSTOM_HOME_ITEM_TRAINING)
                       | (1u << CUSTOM_HOME_ITEM_ORGANIZE)
                       | (1u << CUSTOM_HOME_ITEM_SHOP)
                       | (1u << CUSTOM_HOME_ITEM_OPTIONS)
                       | (1u << CUSTOM_HOME_ITEM_SAVE)
                       | (1u << CUSTOM_HOME_ITEM_POKEDEX));
    if (stage >= 2u)
    {
        unlockedMask |= (u16)(1u << CUSTOM_HOME_ITEM_RECORDS);
    }
    if (stage >= 3u)
    {
        unlockedMask |= (u16)((1u << CUSTOM_HOME_ITEM_TEAMS)
                            | (1u << CUSTOM_HOME_ITEM_FIELD));
    }

    // Derive 6-item Clear-Getter objective completion purely from persistent SaveBlock3 state.
    if (!CustomHome_ShouldStartOpeningExhibition())
        goalMask |= CUSTOM_HOME_GOAL_OPENING;
    if (totalWins >= 1u)
        goalMask |= CUSTOM_HOME_GOAL_FIRST_WIN;
    if (gateCleared)
        goalMask |= CUSTOM_HOME_GOAL_GATE_CLEAR;
    if (HasRecruitedNewMon(pcMonCount))
        goalMask |= CUSTOM_HOME_GOAL_FIRST_SCOUT;
    if (CustomColosseum_CountOwnedBattleItems() > 0u)
        goalMask |= CUSTOM_HOME_GOAL_ITEM_PACK;
    if (anyMasterCleared)
        goalMask |= CUSTOM_HOME_GOAL_MASTER_CLEAR;

    for (i = 0; i < CUSTOM_HOME_GOAL_COUNT; i++)
    {
        if ((goalMask & (1u << i)) == 0)
        {
            nextGoal = (u8)i;
            break;
        }
    }

    // Compute monotonic additive Poketopia Rating (never subtracts on losses).
    rating32 = (u32)totalWins * 10u
             + (u32)stdClears * 100u
             + (u32)masterClears * 250u
             + (lifetimeBp / 5u);
    rating = (rating32 > 0xFFFFu) ? 0xFFFFu : (u16)rating32;

    if (rating >= 2000u)
        rankTier = 6u;
    else if (rating >= 1000u)
        rankTier = 5u;
    else if (rating >= 500u)
        rankTier = 4u;
    else if (rating >= 250u)
        rankTier = 3u;
    else if (rating >= 100u)
        rankTier = 2u;
    else if (rating >= 30u)
        rankTier = 1u;
    else
        rankTier = 0u;

    if (outUnlockedMask != NULL)
        *outUnlockedMask = unlockedMask;
    if (outGoalMask != NULL)
        *outGoalMask = goalMask;
    if (outNextGoalId != NULL)
        *outNextGoalId = nextGoal;
    if (outRating != NULL)
        *outRating = rating;
    if (outRankTier != NULL)
        *outRankTier = rankTier;

    return stage;
}

/* =========================================================================
 * Pure HPTC state machine & packet serializer (unit-testable headless)
 * ========================================================================= */

void CustomHome_Init(void)
{
    memset(&sHomeState, 0, sizeof(sHomeState));
    sHomeState.active = TRUE;
    sHomeState.cursor = CUSTOM_HOME_TOP_COLOSSEUM;
    sHomeState.pageMode = CUSTOM_HOME_PAGE_TOP;
    sHomeState.subCursor = 0;
    sHomeState.modalKind = CUSTOM_HOME_MODAL_NONE;
    sHomeState.modalCursor = 0;
    sHomeState.previewSource = 0;
    sHomeState.trainingPickActive = FALSE;
    sHomeState.trainingPickCursor = 0;
    sHomeState.trainingTargetKind = 0xFFu;
    sHomeState.trainingTargetBoxId = 0xFFu;
    sHomeState.trainingTargetSlot = 0;
}

const struct CustomHomeState *CustomHome_GetState(void)
{
    return &sHomeState;
}

u8 CustomHome_ConsumePendingAction(void)
{
    u8 action = sHomeState.pendingAction;
    sHomeState.pendingAction = CUSTOM_HOME_ACTION_NONE;
    return action;
}

/*
 * Maps the active sub-page slot (PREP 0..4 or OTHER 0..3) onto the canonical
 * enum CustomMgbaHomeItem bit index used by unlockedItemsMask and dispatch.
 *
 * Preconditions:
 *   pageMode is CUSTOM_HOME_PAGE_PREP or CUSTOM_HOME_PAGE_OTHER.
 * Returns:
 *   Canonical item ID in [0..9], or CUSTOM_HOME_ITEM_COUNT if out of range.
 */
static u8 ResolveSubPageHomeItem(u8 pageMode, u8 subCursor)
{
    static const u8 sPrepItems[CUSTOM_HOME_PREP_COUNT] =
    {
        CUSTOM_HOME_ITEM_SCOUT,
        CUSTOM_HOME_ITEM_TRAINING,
        CUSTOM_HOME_ITEM_TEAMS,
        CUSTOM_HOME_ITEM_ORGANIZE,
        CUSTOM_HOME_ITEM_SHOP,
        CUSTOM_HOME_ITEM_POKEDEX,
    };
    static const u8 sOtherItems[CUSTOM_HOME_OTHER_COUNT] =
    {
        CUSTOM_HOME_ITEM_RECORDS,
        CUSTOM_HOME_ITEM_OPTIONS,
        CUSTOM_HOME_ITEM_SAVE,
        CUSTOM_HOME_ITEM_FIELD,
    };

    // Guard invalid sub-page or slot bounds before table indexing.
    if (pageMode == CUSTOM_HOME_PAGE_PREP)
        return (subCursor < CUSTOM_HOME_PREP_COUNT) ? sPrepItems[subCursor] : CUSTOM_HOME_ITEM_COUNT;
    if (pageMode == CUSTOM_HOME_PAGE_OTHER)
        return (subCursor < CUSTOM_HOME_OTHER_COUNT) ? sOtherItems[subCursor] : CUSTOM_HOME_ITEM_COUNT;

    // TOP page does not resolve through sub-page lookup tables.
    return CUSTOM_HOME_ITEM_COUNT;
}

/*
 * Applies directional navigation matching the active 2-tier Home Hub layout:
 *   TOP   : Left hero [0] Colosseum <-> Right vertical stack [1] Prep / [2] Quest / [3] Other
 *   PREP  : 5-row vertical list [0..4] (Scout, Training, Battle Teams, Organize, BP Shop)
 *   OTHER : 2x2 grid [0] Records [1] Options / [2] Save [3] Field
 *
 * Preconditions:
 *   sHomeState.active == TRUE and no modal overlay is active.
 * Returns:
 *   TRUE when cursor/subCursor changed (caller must republish HPTC); FALSE otherwise.
 */
static bool32 StepDashboardNavigation(u16 newKeys)
{
    if (sHomeState.pageMode == CUSTOM_HOME_PAGE_TOP)
    {
        u8 cur = (sHomeState.cursor < CUSTOM_HOME_TOP_COUNT)
            ? sHomeState.cursor
            : CUSTOM_HOME_TOP_COLOSSEUM;
        u8 next = cur;

        // Left hero card steps right onto the top right-column slot; right column steps left back to hero.
        if (newKeys & DPAD_RIGHT)
        {
            if (cur == CUSTOM_HOME_TOP_COLOSSEUM)
                next = CUSTOM_HOME_TOP_PREP;
        }
        else if (newKeys & DPAD_LEFT)
        {
            if (cur != CUSTOM_HOME_TOP_COLOSSEUM)
                next = CUSTOM_HOME_TOP_COLOSSEUM;
        }
        else if (newKeys & DPAD_DOWN)
        {
            if (cur == CUSTOM_HOME_TOP_PREP)
                next = CUSTOM_HOME_TOP_QUEST;
            else if (cur == CUSTOM_HOME_TOP_QUEST)
                next = CUSTOM_HOME_TOP_OTHER;
        }
        else if (newKeys & DPAD_UP)
        {
            if (cur == CUSTOM_HOME_TOP_OTHER)
                next = CUSTOM_HOME_TOP_QUEST;
            else if (cur == CUSTOM_HOME_TOP_QUEST)
                next = CUSTOM_HOME_TOP_PREP;
        }

        if (next != cur)
        {
            sHomeState.cursor = next;
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
        return FALSE;
    }

    if (sHomeState.pageMode == CUSTOM_HOME_PAGE_PREP)
    {
        u8 cur = (sHomeState.subCursor < CUSTOM_HOME_PREP_COUNT) ? sHomeState.subCursor : 0u;
        u8 next = cur;

        // Equal-value 5-row vertical list clamps cleanly at top and bottom.
        if ((newKeys & DPAD_DOWN) && cur + 1u < CUSTOM_HOME_PREP_COUNT)
            next = (u8)(cur + 1u);
        else if ((newKeys & DPAD_UP) && cur > 0u)
            next = (u8)(cur - 1u);

        if (next != cur)
        {
            sHomeState.subCursor = next;
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
        return FALSE;
    }

    if (sHomeState.pageMode == CUSTOM_HOME_PAGE_OTHER)
    {
        u8 cur = (sHomeState.subCursor < CUSTOM_HOME_OTHER_COUNT) ? sHomeState.subCursor : 0u;
        u8 next = cur;

        // 2x2 grid: [0] Records [1] Options / [2] Save [3] Field.
        if (newKeys & DPAD_RIGHT)
        {
            if (cur == CUSTOM_HOME_OTHER_RECORDS)
                next = CUSTOM_HOME_OTHER_OPTIONS;
            else if (cur == CUSTOM_HOME_OTHER_SAVE)
                next = CUSTOM_HOME_OTHER_FIELD;
        }
        else if (newKeys & DPAD_LEFT)
        {
            if (cur == CUSTOM_HOME_OTHER_OPTIONS)
                next = CUSTOM_HOME_OTHER_RECORDS;
            else if (cur == CUSTOM_HOME_OTHER_FIELD)
                next = CUSTOM_HOME_OTHER_SAVE;
        }
        else if (newKeys & DPAD_DOWN)
        {
            if (cur == CUSTOM_HOME_OTHER_RECORDS)
                next = CUSTOM_HOME_OTHER_SAVE;
            else if (cur == CUSTOM_HOME_OTHER_OPTIONS)
                next = CUSTOM_HOME_OTHER_FIELD;
        }
        else if (newKeys & DPAD_UP)
        {
            if (cur == CUSTOM_HOME_OTHER_SAVE)
                next = CUSTOM_HOME_OTHER_RECORDS;
            else if (cur == CUSTOM_HOME_OTHER_FIELD)
                next = CUSTOM_HOME_OTHER_OPTIONS;
        }

        if (next != cur)
        {
            sHomeState.subCursor = next;
            ClearStatus();
            PlaySE(SE_SELECT);
            return TRUE;
        }
        return FALSE;
    }

    return FALSE;
}

/*
 * Queues the runtime action (or modal/error toast) for one canonical Home Hub
 * item after verifying staged unlock and party-presence preconditions.
 *
 * Params:
 *   itemId - Canonical enum CustomMgbaHomeItem index [0..9].
 * Postconditions:
 *   Updates sHomeState.pendingAction, modalKind, or error toast as appropriate.
 */
/*
 * Resolves a Home PREP 2x3 right-pane slot into an editable HPT3 container target.
 *
 * Params:
 *   previewSource - 0 for active Party, 1..6 for Battle Team 1..6.
 *   slotIdx       - Grid slot [0..PARTY_SIZE-1].
 *   outKind       - Optional output container kind (PARTY or BOX).
 *   outBoxId      - Optional output box index (0xFF for Party).
 *   outSlot       - Optional output Party [0..5] or Box [0..29] slot.
 * Returns:
 *   TRUE when the slot holds a non-Egg editable Pokemon; FALSE otherwise.
 */
static bool32 ResolvePreviewTrainingTarget(u8 previewSource, u8 slotIdx, u8 *outKind, u8 *outBoxId, u8 *outSlot)
{
    if (slotIdx >= PARTY_SIZE)
        return FALSE;

    if (previewSource == 0)
    {
        u16 species;
        if (slotIdx >= CalculatePlayerPartyCount())
            return FALSE;
        species = GetMonData(&gParties[B_TRAINER_PLAYER][slotIdx], MON_DATA_SPECIES);
        if (species == SPECIES_NONE || species >= NUM_SPECIES
         || GetMonData(&gParties[B_TRAINER_PLAYER][slotIdx], MON_DATA_IS_EGG))
            return FALSE;
        if (outKind != NULL)
            *outKind = CUSTOM_MGBA_STATUS_SOURCE_PARTY;
        if (outBoxId != NULL)
            *outBoxId = 0xFFu;
        if (outSlot != NULL)
            *outSlot = slotIdx;
        return TRUE;
    }
    else
    {
        struct CustomBattleTeamSlot slot;
        struct BoxPokemon *boxMon;
        u16 species;
        u8 teamId = (u8)(previewSource - 1u);

        if (!CustomBattleTeams_TryGetMember(teamId, slotIdx, &slot))
            return FALSE;
        if (slot.boxId >= TOTAL_BOXES_COUNT || slot.boxPosition >= IN_BOX_COUNT || gPokemonStoragePtr == NULL)
            return FALSE;
        boxMon = &gPokemonStoragePtr->boxes[slot.boxId][slot.boxPosition];
        species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
        if (species == SPECIES_NONE || species >= NUM_SPECIES || GetBoxMonData(boxMon, MON_DATA_IS_EGG))
            return FALSE;
        if (outKind != NULL)
            *outKind = CUSTOM_MGBA_STATUS_SOURCE_BOX;
        if (outBoxId != NULL)
            *outBoxId = slot.boxId;
        if (outSlot != NULL)
            *outSlot = slot.boxPosition;
        return TRUE;
    }
}

/*
 * Finds the first populated, editable slot in the active Home preview source.
 *
 * Params:
 *   previewSource - 0 for Party, 1..6 for Battle Team 1..6.
 *   outSlot       - Optional output receiving the first editable slot [0..5].
 * Returns:
 *   TRUE if at least one editable slot exists; FALSE otherwise.
 */
static bool32 FindFirstEditablePreviewSlot(u8 previewSource, u8 *outSlot)
{
    u8 i;
    for (i = 0; i < PARTY_SIZE; i++)
    {
        if (ResolvePreviewTrainingTarget(previewSource, i, NULL, NULL, NULL))
        {
            if (outSlot != NULL)
                *outSlot = i;
            return TRUE;
        }
    }
    return FALSE;
}

static void OpenModal(enum CustomMgbaHomeModal kind);

static void ActivateCanonicalHomeItem(u8 itemId)
{
    u16 unlockedMask = 0;

    // Guard invalid item IDs before shift/dispatch.
    if (itemId >= CUSTOM_HOME_ITEM_COUNT)
        return;

    CustomHome_ComputeProgression(&unlockedMask, NULL, NULL, NULL, NULL);
    if ((unlockedMask & (1u << itemId)) == 0)
    {
        PlaySE(SE_BOO);
        if (itemId == CUSTOM_HOME_ITEM_TEAMS || itemId == CUSTOM_HOME_ITEM_FIELD)
            SetStatus(CUSTOM_HOME_STATUS_ERR, "コロシアム3勝/初制覇で解放（設定で即開放）");
        else
            SetStatus(CUSTOM_HOME_STATUS_ERR, "コロシアム1勝で解放（設定で即開放可）");
        return;
    }

    switch (itemId)
    {
    case CUSTOM_HOME_ITEM_COLOSSEUM:
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_COLOSSEUM_CUPS;
        break;
    case CUSTOM_HOME_ITEM_SCOUT:
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_SCOUT;
        break;
    case CUSTOM_HOME_ITEM_TRAINING:
        if (CalculatePlayerPartyCount() == 0 && CountStoredPcMons() == 0)
        {
            PlaySE(SE_BOO);
            SetStatus(CUSTOM_HOME_STATUS_ERR, "育成できるポケモンがいません（スカウトで獲得）");
        }
        else
        {
            u8 firstSlot = 0;

            if (FindFirstEditablePreviewSlot(sHomeState.previewSource, &firstSlot))
            {
                PlaySE(SE_SELECT);
                sHomeState.trainingPickActive = TRUE;
                sHomeState.trainingPickCursor = firstSlot;
                ClearStatus();
            }
            else if (sHomeState.previewSource != 0 && FindFirstEditablePreviewSlot(0, &firstSlot))
            {
                PlaySE(SE_SELECT);
                sHomeState.previewSource = 0;
                sHomeState.trainingPickActive = TRUE;
                sHomeState.trainingPickCursor = firstSlot;
                ClearStatus();
            }
            else
            {
                // Party/team preview has no editable mon but PC Box has one: fall back to auto box target.
                PlaySE(SE_SELECT);
                sHomeState.trainingTargetKind = 0xFFu;
                sHomeState.pendingAction = CUSTOM_HOME_ACTION_TRAINING;
            }
        }
        break;
    case CUSTOM_HOME_ITEM_TEAMS:
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_TEAMS;
        break;
    case CUSTOM_HOME_ITEM_ORGANIZE:
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_BOX_HPTD;
        break;
    case CUSTOM_HOME_ITEM_SHOP:
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_COLOSSEUM_SHOP;
        break;
    case CUSTOM_HOME_ITEM_POKEDEX:
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_POKEDEX;
        break;
    case CUSTOM_HOME_ITEM_RECORDS:
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_COLOSSEUM_RECORDS;
        break;
    case CUSTOM_HOME_ITEM_OPTIONS:
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_OPTIONS;
        break;
    case CUSTOM_HOME_ITEM_SAVE:
        OpenModal(CUSTOM_HOME_MODAL_SAVE_CONFIRM);
        break;
    case CUSTOM_HOME_ITEM_FIELD:
        OpenModal(CUSTOM_HOME_MODAL_FIELD_CONFIRM);
        break;
    default:
        break;
    }
}

static void OpenModal(enum CustomMgbaHomeModal kind)
{
    sHomeState.modalKind = (u8)kind;
    // Save (0=YES) and Organize (0=Party) default to primary action; Field defaults to safe NO (0).
    sHomeState.modalCursor = 0;
    ClearStatus();
    PlaySE(SE_SELECT);
}

/*
 * Returns TRUE when modalKind belongs to the full-size Sword & Shield Report Sheet flow.
 */
static bool32 IsSaveReportModal(u8 modalKind)
{
    return (modalKind == CUSTOM_HOME_MODAL_SAVE_CONFIRM
        || modalKind == CUSTOM_HOME_MODAL_SAVE_WRITING
        || modalKind == CUSTOM_HOME_MODAL_SAVE_DONE
        || modalKind == CUSTOM_HOME_MODAL_SAVE_ERROR);
}

void CustomHome_ApplySaveResult(bool32 saveOk)
{
    sHomeState.modalCursor = 0;
    if (saveOk)
    {
        PlaySE(SE_SAVE);
        ClearStatus();
        sHomeState.modalKind = CUSTOM_HOME_MODAL_SAVE_DONE;
    }
    else
    {
        PlaySE(SE_BOO);
        SetStatus(CUSTOM_HOME_STATUS_ERR, "レポートの書きこみに失敗しました（Flash保存エラー）");
        sHomeState.modalKind = CUSTOM_HOME_MODAL_SAVE_ERROR;
    }
}

static bool32 StepModalInput(u16 newKeys)
{
    // Lock all button input while the Report Sheet is waiting on the 128 KiB Flash write.
    if (sHomeState.modalKind == CUSTOM_HOME_MODAL_SAVE_WRITING)
        return FALSE;

    // On Report completion/error, only A or B dismisses the sheet cleanly back to Home.
    if (sHomeState.modalKind == CUSTOM_HOME_MODAL_SAVE_DONE
        || sHomeState.modalKind == CUSTOM_HOME_MODAL_SAVE_ERROR)
    {
        if (newKeys & (A_BUTTON | B_BUTTON))
        {
            sHomeState.modalKind = CUSTOM_HOME_MODAL_NONE;
            sHomeState.modalCursor = 0;
            PlaySE((newKeys & A_BUTTON) ? SE_SELECT : SE_PC_OFF);
            return TRUE;
        }
        return FALSE;
    }

    // In Report confirmation, L/R toggles the FRLG protagonist portrait (Red <-> Blue/Leaf).
    if (sHomeState.modalKind == CUSTOM_HOME_MODAL_SAVE_CONFIRM
        && (newKeys & (L_BUTTON | R_BUTTON)))
    {
        gSaveBlock2Ptr->playerGender = (gSaveBlock2Ptr->playerGender == FEMALE) ? MALE : FEMALE;
        PlaySE(SE_SELECT);
        return TRUE;
    }

    if (newKeys & (DPAD_LEFT | DPAD_RIGHT | DPAD_UP | DPAD_DOWN))
    {
        sHomeState.modalCursor ^= 1u;
        PlaySE(SE_SELECT);
        return TRUE;
    }

    if (newKeys & B_BUTTON)
    {
        sHomeState.modalKind = CUSTOM_HOME_MODAL_NONE;
        sHomeState.modalCursor = 0;
        PlaySE(SE_PC_OFF);
        return TRUE;
    }

    if (newKeys & A_BUTTON)
    {
        u8 kind = sHomeState.modalKind;
        u8 choice = sHomeState.modalCursor;

        sHomeState.modalKind = CUSTOM_HOME_MODAL_NONE;
        sHomeState.modalCursor = 0;

        if (kind == CUSTOM_HOME_MODAL_SAVE_CONFIRM)
        {
            if (choice == 0)
            {
                // Keep the Report Sheet open in WRITING state until ExecuteSaveFromHome completes.
                sHomeState.modalKind = CUSTOM_HOME_MODAL_SAVE_WRITING;
                PlaySE(SE_SELECT);
                sHomeState.pendingAction = CUSTOM_HOME_ACTION_SAVE;
            }
            else
            {
                PlaySE(SE_PC_OFF);
            }
        }
        else if (kind == CUSTOM_HOME_MODAL_ORGANIZE_PICK)
        {
            if (choice == 0)
            {
                if (CalculatePlayerPartyCount() == 0)
                {
                    PlaySE(SE_BOO);
                    SetStatus(CUSTOM_HOME_STATUS_ERR, "手持ちがいません（スカウトか整理で準備）");
                }
                else
                {
                    PlaySE(SE_SELECT);
                    sHomeState.pendingAction = CUSTOM_HOME_ACTION_PARTY_HPT9;
                }
            }
            else
            {
                PlaySE(SE_SELECT);
                sHomeState.pendingAction = CUSTOM_HOME_ACTION_PC_STORAGE;
            }
        }
        else if (kind == CUSTOM_HOME_MODAL_FIELD_CONFIRM)
        {
            // Choice 0 is safe default NO; choice 1 confirms leaving Home Hub for PoketopiaLobby.
            if (choice == 1)
            {
                PlaySE(SE_SELECT);
                sHomeState.pendingAction = CUSTOM_HOME_ACTION_ENTER_FIELD;
            }
            else
            {
                PlaySE(SE_PC_OFF);
            }
        }

        return TRUE;
    }

    return FALSE;
}

bool32 CustomHome_StepInput(u16 newKeys, u16 vkeys)
{
    u16 newVkeys = (u16)(vkeys & ~sHomeState.prevVkeys);
    bool32 dirty = FALSE;

    sHomeState.prevVkeys = vkeys;

    if (!sHomeState.active)
        return FALSE;

    // Route all inputs into the active modal before allowing dashboard navigation.
    if (sHomeState.modalKind != CUSTOM_HOME_MODAL_NONE)
    {
        if (StepModalInput(newKeys))
            CustomHome_Publish();
        return TRUE;
    }

    // Inline right-pane 2x3 Pokemon picker for Home -> PREP -> Training (no Box screen detour).
    if (sHomeState.trainingPickActive)
    {
        u8 cur = (sHomeState.trainingPickCursor < PARTY_SIZE) ? sHomeState.trainingPickCursor : 0u;
        u8 next = cur;

        if (newKeys & (DPAD_LEFT | DPAD_RIGHT))
            next = (u8)(cur ^ 1u);
        else if (newKeys & DPAD_DOWN)
            next = (u8)((cur + 2u) % PARTY_SIZE);
        else if (newKeys & DPAD_UP)
            next = (u8)((cur + PARTY_SIZE - 2u) % PARTY_SIZE);

        if (next != cur)
        {
            sHomeState.trainingPickCursor = next;
            ClearStatus();
            PlaySE(SE_SELECT);
            dirty = TRUE;
        }

        if (newKeys & L_BUTTON)
        {
            sHomeState.previewSource = (sHomeState.previewSource == 0)
                ? CUSTOM_BATTLE_TEAM_COUNT
                : (u8)(sHomeState.previewSource - 1u);
            ClearStatus();
            PlaySE(SE_SELECT);
            dirty = TRUE;
        }
        else if (newKeys & R_BUTTON)
        {
            sHomeState.previewSource = (sHomeState.previewSource >= CUSTOM_BATTLE_TEAM_COUNT)
                ? 0u
                : (u8)(sHomeState.previewSource + 1u);
            ClearStatus();
            PlaySE(SE_SELECT);
            dirty = TRUE;
        }
        else if (newKeys & B_BUTTON)
        {
            sHomeState.trainingPickActive = FALSE;
            ClearStatus();
            PlaySE(SE_PC_OFF);
            // Flush batched Auto-Save once after the player finishes the multi-member Training picker.
            if (CustomSave_IsAutosaveDirty())
                sHomeState.pendingBatchedAutosave = TRUE;
            dirty = TRUE;
        }
        else if (newKeys & A_BUTTON)
        {
            u8 kind = CUSTOM_MGBA_STATUS_SOURCE_PARTY;
            u8 boxId = 0xFFu;
            u8 slot = 0;

            if (ResolvePreviewTrainingTarget(sHomeState.previewSource, sHomeState.trainingPickCursor, &kind, &boxId, &slot))
            {
                PlaySE(SE_SELECT);
                sHomeState.trainingTargetKind = kind;
                sHomeState.trainingTargetBoxId = boxId;
                sHomeState.trainingTargetSlot = slot;
                sHomeState.pendingAction = CUSTOM_HOME_ACTION_TRAINING;
                ClearStatus();
            }
            else
            {
                PlaySE(SE_BOO);
                SetStatus(CUSTOM_HOME_STATUS_ERR, "この枠には育成できるポケモンがいません");
            }
            dirty = TRUE;
        }

        if (dirty)
            CustomHome_Publish();
        return TRUE;
    }

    if (StepDashboardNavigation(newKeys))
        dirty = TRUE;

    // [L]/[R] cycles the left-side 6-mon preview between Party and Battle Teams 1..6.
    if (newKeys & L_BUTTON)
    {
        sHomeState.previewSource = (sHomeState.previewSource == 0)
            ? CUSTOM_BATTLE_TEAM_COUNT
            : (u8)(sHomeState.previewSource - 1u);
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if (newKeys & R_BUTTON)
    {
        sHomeState.previewSource = (sHomeState.previewSource >= CUSTOM_BATTLE_TEAM_COUNT)
            ? 0u
            : (u8)(sHomeState.previewSource + 1u);
        PlaySE(SE_SELECT);
        dirty = TRUE;
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_X)
    {
        // Quick Save shortcut ([X]).
        OpenModal(CUSTOM_HOME_MODAL_SAVE_CONFIRM);
        dirty = TRUE;
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_Y)
    {
        // Instant full party heal shortcut ([Y]).
        if (CalculatePlayerPartyCount() == 0)
        {
            PlaySE(SE_BOO);
            SetStatus(CUSTOM_HOME_STATUS_ERR, "手持ちポケモンがいません");
        }
        else
        {
            HealPlayerParty();
            PlaySE(SE_USE_ITEM);
            SetStatus(CUSTOM_HOME_STATUS_OK, "手持ちポケモンを全回復しました！");
        }
        dirty = TRUE;
    }
    else if (newVkeys & CUSTOM_MGBA_VKEY_ZL)
    {
        // Direct HPTE Quest Board shortcut ([ZL]), always available from Stage 1.
#if CUSTOM_QUEST
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_QUESTS;
        dirty = TRUE;
#endif
    }
    else if (newVkeys & (CUSTOM_MGBA_VKEY_ZR | CUSTOM_MGBA_VKEY_POKEDEX))
    {
        // Poketopia Pokedex shortcut ([ZR] on gamepad, [G]/[R3] fallback) directly into HPTK FULL mode.
#if CUSTOM_POKEDEX_HD_UI
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_POKEDEX;
        dirty = TRUE;
#endif
    }
    else if (newKeys & SELECT_BUTTON)
    {
        // Direct HPT9 Party Screen shortcut ([SELECT]) while [4] launches HPTD directly.
        if (CalculatePlayerPartyCount() == 0)
        {
            PlaySE(SE_BOO);
            SetStatus(CUSTOM_HOME_STATUS_ERR, "手持ちポケモンがいません");
        }
        else
        {
            PlaySE(SE_SELECT);
            sHomeState.pendingAction = CUSTOM_HOME_ACTION_PARTY_HPT9;
        }
        dirty = TRUE;
    }
    else if (newKeys & START_BUTTON)
    {
        // Direct Option Menu shortcut ([START]).
        PlaySE(SE_SELECT);
        sHomeState.pendingAction = CUSTOM_HOME_ACTION_OPTIONS;
        dirty = TRUE;
    }
    else if (newKeys & B_BUTTON)
    {
        // Step back from PREP/OTHER sub-pages to TOP while keeping parent cursor focused.
        if (sHomeState.pageMode == CUSTOM_HOME_PAGE_PREP)
        {
            sHomeState.pageMode = CUSTOM_HOME_PAGE_TOP;
            sHomeState.cursor = CUSTOM_HOME_TOP_PREP;
            ClearStatus();
            PlaySE(SE_PC_OFF);
            dirty = TRUE;
        }
        else if (sHomeState.pageMode == CUSTOM_HOME_PAGE_OTHER)
        {
            sHomeState.pageMode = CUSTOM_HOME_PAGE_TOP;
            sHomeState.cursor = CUSTOM_HOME_TOP_OTHER;
            ClearStatus();
            PlaySE(SE_PC_OFF);
            dirty = TRUE;
        }
    }
    else if (newKeys & A_BUTTON)
    {
        if (sHomeState.pageMode == CUSTOM_HOME_PAGE_TOP)
        {
            switch (sHomeState.cursor)
            {
            case CUSTOM_HOME_TOP_COLOSSEUM:
                ActivateCanonicalHomeItem(CUSTOM_HOME_ITEM_COLOSSEUM);
                break;
            case CUSTOM_HOME_TOP_PREP:
                sHomeState.pageMode = CUSTOM_HOME_PAGE_PREP;
                sHomeState.subCursor = CUSTOM_HOME_PREP_SCOUT;
                ClearStatus();
                PlaySE(SE_SELECT);
                break;
            case CUSTOM_HOME_TOP_QUEST:
#if CUSTOM_QUEST
                PlaySE(SE_SELECT);
                sHomeState.pendingAction = CUSTOM_HOME_ACTION_QUESTS;
#else
                PlaySE(SE_BOO);
                SetStatus(CUSTOM_HOME_STATUS_ERR, "クエスト機能は無効です");
#endif
                break;
            case CUSTOM_HOME_TOP_OTHER:
                sHomeState.pageMode = CUSTOM_HOME_PAGE_OTHER;
                sHomeState.subCursor = CUSTOM_HOME_OTHER_RECORDS;
                ClearStatus();
                PlaySE(SE_SELECT);
                break;
            default:
                break;
            }
            dirty = TRUE;
        }
        else
        {
            u8 itemId = ResolveSubPageHomeItem(sHomeState.pageMode, sHomeState.subCursor);
            ActivateCanonicalHomeItem(itemId);
            dirty = TRUE;
        }
    }

    if (dirty)
        CustomHome_Publish();

    return TRUE;
}

static void FillPreviewSlotFromPartyMon(struct CustomMgbaHomeMonSlot *dst, const struct Pokemon *mon)
{
    u16 species;
    u16 hp;
    u16 maxHp;
    u32 status1;

    memset(dst, 0, sizeof(*dst));
    if (mon == NULL)
        return;

    species = GetMonData((struct Pokemon *)mon, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES || GetMonData((struct Pokemon *)mon, MON_DATA_IS_EGG))
        return;

    hp = GetMonData((struct Pokemon *)mon, MON_DATA_HP);
    maxHp = GetMonData((struct Pokemon *)mon, MON_DATA_MAX_HP);
    status1 = GetMonData((struct Pokemon *)mon, MON_DATA_STATUS);

    dst->species = species;
    dst->heldItem = GetMonData((struct Pokemon *)mon, MON_DATA_HELD_ITEM);
    dst->level = GetMonData((struct Pokemon *)mon, MON_DATA_LEVEL);
    dst->type1 = GetSpeciesType(species, 0);
    dst->type2 = GetSpeciesType(species, 1);
    dst->teraType = GetMonData((struct Pokemon *)mon, MON_DATA_TERA_TYPE);
    dst->hpPercent = ComputeHpPercent(hp, maxHp);
    dst->status1Code = EncodeStatus1Code(status1);
    dst->isShiny = IsMonShiny((struct Pokemon *)mon) ? 1u : 0u;
}

static void FillPreviewSlotFromTeam(struct CustomMgbaHomeMonSlot *dst, u8 teamId, u8 slotIdx)
{
    struct CustomBattleTeamSlot slot;
    struct BoxPokemon *boxMon;
    u16 species;

    memset(dst, 0, sizeof(*dst));
    if (!CustomBattleTeams_TryGetMember(teamId, slotIdx, &slot))
        return;
    if (slot.boxId >= TOTAL_BOXES_COUNT || slot.boxPosition >= IN_BOX_COUNT || gPokemonStoragePtr == NULL)
        return;

    boxMon = &gPokemonStoragePtr->boxes[slot.boxId][slot.boxPosition];
    species = GetBoxMonData(boxMon, MON_DATA_SPECIES);
    if (species == SPECIES_NONE || species >= NUM_SPECIES || GetBoxMonData(boxMon, MON_DATA_IS_EGG))
        return;

    dst->species = species;
    dst->heldItem = (slot.heldItemOverride != ITEM_NONE)
        ? slot.heldItemOverride
        : GetBoxMonData(boxMon, MON_DATA_HELD_ITEM);
    dst->level = 50u;
    dst->type1 = GetSpeciesType(species, 0);
    dst->type2 = GetSpeciesType(species, 1);
    dst->teraType = GetBoxMonData(boxMon, MON_DATA_TERA_TYPE);
    dst->hpPercent = 100u;
    dst->status1Code = CUSTOM_MGBA_BATTLE_STATUS_NONE;
    dst->isShiny = GetBoxMonData(boxMon, MON_DATA_IS_SHINY) ? 1u : 0u;
}

void CustomHome_BuildPacket(struct CustomMgbaHomePacket *outPkt)
{
    const struct CustomColosseumSaveData *colSave;
    u32 i;
    u16 totalClears = 0;
    u8 configuredTeams = 0;
    u8 previewCount = 0;

    if (outPkt == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    outPkt->magic = CUSTOM_MGBA_EXT_HOME_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_HOME_V1;

    outPkt->cursor = sHomeState.cursor;
    outPkt->pageMode = sHomeState.pageMode;
    outPkt->subCursor = sHomeState.subCursor;
    outPkt->trainingPickActive = sHomeState.trainingPickActive ? 1u : 0u;
    outPkt->trainingPickCursor = sHomeState.trainingPickCursor;
    outPkt->modalKind = sHomeState.modalKind;
    outPkt->modalCursor = sHomeState.modalCursor;
    outPkt->previewSource = sHomeState.previewSource;
    outPkt->trainerGender = (gSaveBlock2Ptr->playerGender == FEMALE) ? 1u : 0u;
    outPkt->omniRingOwned = CheckBagHasItem(ITEM_OMNI_RING, 1) ? 1u : 0u;
    outPkt->sandboxUnlocked = CustomColosseum_IsSandboxUnlocked() ? 1u : 0u;
    outPkt->freeFlagsMask = CustomEconomy_GetEffectiveFreeMask();

    colSave = CustomColosseum_GetSaveData();
    for (i = 0; i < CUSTOM_COLOSSEUM_COUNT; i++)
    {
        const struct CustomColosseumCupRecord *rec = CustomColosseum_GetCupRecord((enum CustomColosseumId)i);

        if (CustomColosseum_IsCupUnlocked((enum CustomColosseumId)i))
        {
            if (i < 8u)
                outPkt->cupsUnlockedMask |= (u8)(1u << i);
            else if (i < 16u)
                outPkt->cupsUnlockedMaskHi |= (u8)(1u << (i - 8u));
        }
        if (rec != NULL)
        {
            if (rec->singlesClearRank >= 1u || rec->doublesClearRank >= 1u)
            {
                if (i < 8u)
                    outPkt->cupsClearedStdMask |= (u8)(1u << i);
                else if (i < 16u)
                    outPkt->cupsClearedStdMaskHi |= (u8)(1u << (i - 8u));
            }
            if (rec->singlesClearRank >= 2u || rec->doublesClearRank >= 2u)
            {
                if (i < 8u)
                    outPkt->cupsClearedMasterMask |= (u8)(1u << i);
                else if (i < 16u)
                    outPkt->cupsClearedMasterMaskHi |= (u8)(1u << (i - 8u));
            }
            totalClears = (u16)(totalClears + rec->singlesClears + rec->doublesClears);
        }
    }

    for (i = 0; i < CUSTOM_BATTLE_TEAM_COUNT; i++)
    {
        if (CustomBattleTeams_GetRegisteredCount((u8)i) > 0)
            configuredTeams++;
    }

    outPkt->scoutUnlockedTier = CustomScout_GetUnlockedTier();
    outPkt->teamCountConfigured = configuredTeams;
    outPkt->playTimeMinutes = gSaveBlock2Ptr->playTimeMinutes;
    outPkt->statusCode = sHomeState.statusCode;

    outPkt->playerMoney = CustomEconomy_GetMoney();
    outPkt->playerBp = CustomColosseum_GetBp();
    if (colSave != NULL)
    {
        outPkt->totalWins = colSave->totalWins;
        outPkt->currentStreak = colSave->currentStreak;
    }
    outPkt->totalClears = totalClears;
    outPkt->pcMonCount = CountStoredPcMons();
    outPkt->playTimeHours = gSaveBlock2Ptr->playTimeHours;

    CopyGbaPlayerNameUtf8(outPkt->trainerNameUtf8, sizeof(outPkt->trainerNameUtf8));
    CopyUtf8(outPkt->statusUtf8, (const char *)sHomeState.statusUtf8, sizeof(outPkt->statusUtf8));

    // Report Sheet always snapshots the live player party even when Home previews a Battle Team.
    if (sHomeState.previewSource == 0 || IsSaveReportModal(sHomeState.modalKind))
    {
        u8 partyCount = CalculatePlayerPartyCount();
        for (i = 0; i < partyCount && i < PARTY_SIZE; i++)
        {
            FillPreviewSlotFromPartyMon(&outPkt->previewMons[i], &gParties[B_TRAINER_PLAYER][i]);
            if (outPkt->previewMons[i].species != SPECIES_NONE)
                previewCount++;
        }
    }
    else
    {
        u8 teamId = (u8)(sHomeState.previewSource - 1u);
        for (i = 0; i < PARTY_SIZE; i++)
        {
            FillPreviewSlotFromTeam(&outPkt->previewMons[i], teamId, (u8)i);
            if (outPkt->previewMons[i].species != SPECIES_NONE)
                previewCount++;
        }
    }
    outPkt->previewCount = previewCount;

    // Populate Phase B.5 staged progression, 6-item Clear-Getter, and additive rating.
    outPkt->homeStage = CustomHome_ComputeProgression(
        &outPkt->unlockedItemsMask,
        &outPkt->goalCompletedMask,
        &outPkt->nextGoalId,
        &outPkt->poketopiaRating,
        &outPkt->poketopiaRankTier);
    outPkt->animHintFlags = sHomeState.animHintFlags;
#if CUSTOM_QUEST
    {
        u8 featuredId = CustomQuest_GetRecommendedQuestId();
        outPkt->questCompletedCount = (u8)CustomQuest_CountCompleted();
        outPkt->questActiveTotal = (u8)CustomQuest_GetCount();
        outPkt->questClaimableCount = (u8)CustomQuest_CountClaimable();
        outPkt->questCompletionPercent = CustomQuest_GetCompletionPercent();
        outPkt->questFeaturedId = featuredId;
        outPkt->questFeaturedState = (featuredId != CUSTOM_QUEST_ID_NONE)
            ? (u8)CustomQuest_GetState(featuredId)
            : 0u;
    }
#else
    outPkt->questFeaturedId = 0xFFu;
#endif
}

void CustomHome_Publish(void)
{
    struct CustomMgbaHomePacket pkt;

    CustomHome_BuildPacket(&pkt);
    CustomMgbaExt_PublishHome(&pkt);
}

/* =========================================================================
 * Standalone CB2_PoketopiaHome runtime & sub-screen dispatch
 * ========================================================================= */

static void VBlankCB_PoketopiaHome(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

static void CB2_PoketopiaHomeMain(void)
{
    PlayTimeCounter_Update();
    RunTasks();
    AnimateSprites();
    BuildOamBuffer();
    UpdatePaletteFade();
#if CUSTOM_QUEST
    CustomQuest_TickToastSe();
#endif
}

/*
 * Ensures Poketopia Home BGM is playing without restarting an already active
 * matching track (used when closing sub-overlays that changed BGM).
 */
static void EnsureHomeBgmPlaying(bool32 forceRestart)
{
    CustomColosseum_PlayBgmIfChanged(CustomColosseum_GetHomeBgm(), forceRestart);
}

/*
 * Resets GBA display/task hardware for standalone Home Hub execution and
 * optionally transitions BGM (pass MUS_NONE when the caller sets its own track).
 */
static void InitStandaloneHomeHardwareWithBgm(u16 bgmSong, bool32 forceRestart)
{
    SetVBlankCallback(NULL);
    SetHBlankCallback(NULL);
    SetGpuReg(REG_OFFSET_DISPCNT, 0);
    SetGpuReg(REG_OFFSET_BG0CNT, 0);
    SetGpuReg(REG_OFFSET_BG1CNT, 0);
    SetGpuReg(REG_OFFSET_BG2CNT, 0);
    SetGpuReg(REG_OFFSET_BG3CNT, 0);

    DmaFill16(3, 0, (void *)VRAM, VRAM_SIZE);
    DmaFill32(3, 0, (void *)OAM, OAM_SIZE);
    DmaFill16(3, 0, (void *)(PLTT + 2), PLTT_SIZE - 2);

    ResetPaletteFade();
    ScanlineEffect_Stop();
    ResetTasks();
    ResetSpriteData();
    FreeAllSpritePalettes();
    ResetBgsAndClearDma3BusyFlags(0);
    DeactivateAllTextPrinters();

    EnsurePoketopiaLobbyMapLocation();

    EnableInterrupts(INTR_FLAG_VBLANK);
    SetVBlankCallback(VBlankCB_PoketopiaHome);
    SetMainCallback1(NULL);
    SetMainCallback2(CB2_PoketopiaHomeMain);
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP);

    // Apply requested BGM transition when caller did not defer track selection.
    if (bgmSong != MUS_NONE)
        CustomColosseum_PlayBgmIfChanged(bgmSong, forceRestart);
}

static void InitStandaloneHomeHardware(bool32 restartBgm)
{
    InitStandaloneHomeHardwareWithBgm(CustomColosseum_GetHomeBgm(), restartBgm);
}

bool32 CustomHome_ExecuteSafeSaveKind(bool32 markPoketopiaHomeActive, bool32 isAutosave)
{
    u8 saveStatus;
    bool32 saveOk;

    // Notify host top-right Report indicator before blocking on 128 KiB Flash write.
    CustomMgbaExt_NotifySaveIndicator(isAutosave
        ? CUSTOM_MGBA_SAVE_IND_AUTO_WRITING
        : CUSTOM_MGBA_SAVE_IND_MANUAL_WRITING);

    // Anchor Home Hub boot resumption and Lobby warp only when saving inside standalone Home.
    if (markPoketopiaHomeActive)
    {
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE);
        EnsurePoketopiaLobbyMapLocation();
    }

    IncrementGameStat(GAME_STAT_SAVED_GAME);

    if (gDifferentSaveFile == TRUE)
    {
        saveStatus = TrySavingData(SAVE_OVERWRITE_DIFFERENT_FILE);
        gDifferentSaveFile = FALSE;
    }
    else
    {
        saveStatus = TrySavingData(SAVE_NORMAL);
    }

    saveOk = (saveStatus == SAVE_STATUS_OK);
    // Clear batched Auto-Save dirty flag once any Flash save (manual or automatic) succeeds.
    if (saveOk)
        CustomSave_ClearAutosaveDirty();
    // Notify host top-right Report indicator of completion or error immediately after Flash write.
    CustomMgbaExt_NotifySaveIndicator(saveOk
        ? (isAutosave ? CUSTOM_MGBA_SAVE_IND_AUTO_DONE : CUSTOM_MGBA_SAVE_IND_MANUAL_DONE)
        : (isAutosave ? CUSTOM_MGBA_SAVE_IND_AUTO_ERROR : CUSTOM_MGBA_SAVE_IND_MANUAL_ERROR));
    return saveOk;
}

bool32 CustomHome_ExecuteSafeSave(bool32 markPoketopiaHomeActive)
{
    return CustomHome_ExecuteSafeSaveKind(markPoketopiaHomeActive, FALSE);
}

static void ExecuteSaveFromHome(void)
{
    bool32 saveOk = CustomHome_ExecuteSafeSave(TRUE);

    CustomHome_ApplySaveResult(saveOk);
    CustomHome_Publish();
}

static void DispatchPendingAction(u8 taskId, u8 action)
{
    switch (action)
    {
    case CUSTOM_HOME_ACTION_COLOSSEUM_CUPS:
        sHomeState.subOverlayActive = TRUE;
        DestroyTask(taskId);
        CustomColosseumUi_StartFromHome(CUSTOM_MGBA_COLOSSEUM_TAB_CUPS);
        break;
    case CUSTOM_HOME_ACTION_COLOSSEUM_SHOP:
        sHomeState.subOverlayActive = TRUE;
        DestroyTask(taskId);
        CustomColosseumUi_StartFromHome(CUSTOM_MGBA_COLOSSEUM_TAB_SHOP);
        break;
    case CUSTOM_HOME_ACTION_COLOSSEUM_RECORDS:
        sHomeState.subOverlayActive = TRUE;
        DestroyTask(taskId);
        CustomColosseumUi_StartFromHome(CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS);
        break;
    case CUSTOM_HOME_ACTION_SCOUT:
        sHomeState.subOverlayActive = TRUE;
        DestroyTask(taskId);
        CustomScoutUi_StartFromHome();
        break;
    case CUSTOM_HOME_ACTION_TRAINING:
    {
        bool32 launched = (sHomeState.trainingTargetKind != 0xFFu)
            ? CustomStateEditorUi_StartFromHomeForTarget(
                sHomeState.trainingTargetKind,
                sHomeState.trainingTargetBoxId,
                sHomeState.trainingTargetSlot)
            : CustomStateEditorUi_StartFromHome();
        if (launched)
        {
            sHomeState.subOverlayActive = TRUE;
            DestroyTask(taskId);
        }
        else
        {
            PlaySE(SE_BOO);
            SetStatus(CUSTOM_HOME_STATUS_ERR, "育成できるポケモンがいません");
            CustomHome_Publish();
        }
        break;
    }
    case CUSTOM_HOME_ACTION_TEAMS:
        if (CustomTeamEditor_StartFromHome())
        {
            sHomeState.subOverlayActive = TRUE;
            DestroyTask(taskId);
        }
        break;
    case CUSTOM_HOME_ACTION_BOX_HPTD:
        if (CustomBoxUi_StartFromHome())
        {
            sHomeState.subOverlayActive = TRUE;
            DestroyTask(taskId);
        }
        break;
    case CUSTOM_HOME_ACTION_QUESTS:
#if CUSTOM_QUEST
        if (CustomQuestUi_StartFromHome())
        {
            sHomeState.subOverlayActive = TRUE;
            DestroyTask(taskId);
        }
#endif
        break;
    case CUSTOM_HOME_ACTION_POKEDEX:
#if CUSTOM_POKEDEX_HD_UI
        if (CustomPokedexUi_StartFromHome())
        {
            sHomeState.subOverlayActive = TRUE;
            DestroyTask(taskId);
        }
#endif
        break;
    case CUSTOM_HOME_ACTION_PARTY_HPT9:
        CustomMgbaExt_HideOverlay();
        DestroyTask(taskId);
        SetMainCallback2(CustomHome_EnterPartyMenuDirect);
        break;
    case CUSTOM_HOME_ACTION_PC_STORAGE:
        sHomeState.returningFromStorage = TRUE;
        CustomMgbaExt_HideOverlay();
        DestroyTask(taskId);
        SetMainCallback2(CustomHome_EnterPokeStorageDirect);
        break;
    case CUSTOM_HOME_ACTION_OPTIONS:
        CustomMgbaExt_HideOverlay();
        DestroyTask(taskId);
        gMain.state = 0;
        gMain.savedCallback = CB2_PoketopiaHome;
        SetMainCallback2(CB2_InitOptionMenu);
        break;
    case CUSTOM_HOME_ACTION_SAVE:
        // Render SAVE_WRITING on the Report Sheet for 2 frames before blocking on 128 KiB Flash write.
        sHomeState.modalKind = CUSTOM_HOME_MODAL_SAVE_WRITING;
        sHomeState.modalCursor = 0;
        ClearStatus();
        CustomMgbaExt_NotifySaveIndicator(CUSTOM_MGBA_SAVE_IND_MANUAL_WRITING);
        CustomHome_Publish();
        gTasks[taskId].data[1] = 2;
        break;
    case CUSTOM_HOME_ACTION_ENTER_FIELD:
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_POKETOPIA_HOME_ACTIVE);
        EnsurePoketopiaLobbyMapLocation();
        CustomMgbaExt_HideOverlay();
        sHomeState.active = FALSE;
        DestroyTask(taskId);
        gMain.state = 0;
        SetMainCallback2(CB2_ContinueSavedGame);
        break;
    default:
        break;
    }
}

static void Task_PoketopiaHomeMain(u8 taskId)
{
    u16 vkeys = CustomMgbaExt_ReadVirtualKeys();
    u8 action;

    // Deferred manual Flash save executes once the "Saving..." modal has rendered.
    if (gTasks[taskId].data[1] > 0)
    {
        gTasks[taskId].data[1]--;
        if (gTasks[taskId].data[1] == 0)
            ExecuteSaveFromHome();
        return;
    }

    // Deferred non-modal batched Auto-Save after finishing multi-mon Training, Scout, Box/Team, or BP Shop.
    if (gTasks[taskId].data[2] > 0)
    {
        gTasks[taskId].data[2]--;
        if (gTasks[taskId].data[2] == 0)
        {
            bool32 saveOk = CustomHome_ExecuteSafeSaveKind(TRUE, TRUE);
            if (!saveOk)
                SetStatus(CUSTOM_HOME_STATUS_ERR, "オートセーブに失敗しました（手動でレポートしてください）");
            CustomHome_Publish();
        }
        return;
    }
    if (sHomeState.pendingBatchedAutosave)
    {
        sHomeState.pendingBatchedAutosave = FALSE;
        if (CustomSave_IsAutosaveDirty())
        {
            CustomMgbaExt_NotifySaveIndicator(CUSTOM_MGBA_SAVE_IND_AUTO_WRITING);
            CustomHome_Publish();
            gTasks[taskId].data[2] = 2;
            return;
        }
    }

    // Debounce opening/resume frame so keys held across scene handoff never fire twice.
    if (gTasks[taskId].data[0] != 0)
    {
        gTasks[taskId].data[0] = 0;
        sHomeState.prevVkeys = vkeys;
        return;
    }

    CustomHome_StepInput(gMain.newKeys, vkeys);
    action = CustomHome_ConsumePendingAction();
    if (action != CUSTOM_HOME_ACTION_NONE)
        DispatchPendingAction(taskId, action);
}

void CB2_PoketopiaHome(void)
{
    u8 taskId;

    if (!sHomeState.active)
        CustomHome_Init();

    sHomeState.subOverlayActive = FALSE;
    sHomeState.returningFromStorage = FALSE;
    sHomeState.returnToColosseumSetup = FALSE;
    sHomeState.trainingPickActive = FALSE;
    sHomeState.trainingTargetKind = 0xFFu;
    sHomeState.pendingAction = CUSTOM_HOME_ACTION_NONE;

    // Defer Home BGM on first-boot Opening Exhibition so the facility track starts cleanly once.
    InitStandaloneHomeHardwareWithBgm(
        sLaunchOpeningOnBoot ? MUS_NONE : CustomColosseum_GetHomeBgm(),
        FALSE);

    // Brand-new save launches straight into the skippable 1-battle Opening Exhibition.
    if (sLaunchOpeningOnBoot)
    {
        sLaunchOpeningOnBoot = FALSE;
        sHomeState.subOverlayActive = TRUE;
        CustomColosseumUi_StartOpeningFromHome();
        return;
    }

    CustomHome_Publish();

    taskId = CreateTask(Task_PoketopiaHomeMain, 8);
    gTasks[taskId].data[0] = 1;
    // Returning from Party Menu (HPT9), Option Menu (HPTH), or PC Storage flushes batched Auto-Save once.
    if (CustomSave_IsAutosaveDirty())
        sHomeState.pendingBatchedAutosave = TRUE;
}

void CustomHome_LaunchBoxForColosseumRetry(void)
{
    sHomeState.active = TRUE;
    sHomeState.subOverlayActive = TRUE;
    sHomeState.returnToColosseumSetup = TRUE;
    EnsureHomeBgmPlaying(FALSE);
    if (!CustomBoxUi_StartFromHome())
    {
        sHomeState.returnToColosseumSetup = FALSE;
        CustomColosseumUi_StartFromHome(CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    }
}

/*
 * Launches HPT2 Battle Team Editor directly on `teamId` from HPT7/HPTJ inside
 * CB2_PoketopiaHome and arms returnToColosseumSetup so closing HPT2 returns
 * seamlessly to HPT7 Setup.
 */
void CustomHome_LaunchTeamEditorForColosseumSetup(u8 teamId)
{
    // Preserve Home Hub ownership and schedule direct return to HPT7 Setup on close.
    sHomeState.active = TRUE;
    sHomeState.subOverlayActive = TRUE;
    sHomeState.returnToColosseumSetup = TRUE;
    EnsureHomeBgmPlaying(FALSE);

    // Fall back to HPT7 Setup cleanly if HPT2 cannot open.
    if (!CustomTeamEditor_StartFromHomeOnTeam(teamId))
    {
        sHomeState.returnToColosseumSetup = FALSE;
        CustomColosseumUi_StartFromHome(CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    }
}

void CustomHome_LaunchTrainingForColosseumSetup(u8 sourceKind, u8 sourceBoxId, u8 sourceSlot)
{
    bool32 launched;

    // Preserve Home Hub ownership and schedule direct return to HPT7 Setup on close.
    sHomeState.active = TRUE;
    sHomeState.subOverlayActive = TRUE;
    sHomeState.returnToColosseumSetup = TRUE;
    EnsureHomeBgmPlaying(FALSE);

    launched = (sourceKind != 0xFFu)
        ? CustomStateEditorUi_StartFromHomeForTarget(sourceKind, sourceBoxId, sourceSlot)
        : CustomStateEditorUi_StartFromHome();
    if (!launched)
        launched = CustomStateEditorUi_StartFromHome();

    // Fall back cleanly to HPT7 Setup if no editable Pokemon could be opened.
    if (!launched)
    {
        sHomeState.returnToColosseumSetup = FALSE;
        CustomColosseumUi_StartFromHome(CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
    }
}

void CB2_PoketopiaHome_ResumeBoxSparring(void)
{
    sHomeState.active = TRUE;
    sHomeState.subOverlayActive = TRUE;
    InitStandaloneHomeHardware(TRUE);
    CustomBoxUi_ResumeAfterSparring(sSparringLastOutcome);
}

void CustomHome_SetSparringLastOutcome(u8 outcome)
{
    sSparringLastOutcome = outcome;
}

void CB2_PoketopiaHome_ResumeColosseum(void)
{
    sHomeState.active = TRUE;
    sHomeState.subOverlayActive = TRUE;
    // Defer BGM selection to CustomColosseumUi_ResumeInHome() for facility/Hall-of-Fame tracks.
    InitStandaloneHomeHardwareWithBgm(MUS_NONE, FALSE);
    CustomColosseumUi_ResumeInHome();
}

void CB2_PoketopiaHome_ResumeScout(void)
{
    sHomeState.active = TRUE;
    sHomeState.subOverlayActive = TRUE;
    InitStandaloneHomeHardware(FALSE);
    CustomScoutUi_ResumeInHome();
}

void CustomHome_OnSubOverlayClosed(void)
{
    u8 taskId;

    // Returning from Box opened via HPT7 defeat retry jumps straight back to Colosseum Setup.
    if (sHomeState.returnToColosseumSetup)
    {
        sHomeState.returnToColosseumSetup = FALSE;
        sHomeState.active = TRUE;
        sHomeState.subOverlayActive = TRUE;
        EnsureHomeBgmPlaying(FALSE);
        CustomColosseumUi_StartFromHome(CUSTOM_MGBA_COLOSSEUM_TAB_SETUP);
        return;
    }

    sHomeState.active = TRUE;
    sHomeState.subOverlayActive = FALSE;
    sHomeState.pendingAction = CUSTOM_HOME_ACTION_NONE;
    EnsureHomeBgmPlaying(FALSE);
    CustomHome_Publish();
    sHomeState.animHintFlags = 0;

    taskId = CreateTask(Task_PoketopiaHomeMain, 8);
    gTasks[taskId].data[0] = 1;
    // Flush batched Auto-Save once when returning to Home Hub outside the multi-mon Training picker.
    if (!sHomeState.trainingPickActive && CustomSave_IsAutosaveDirty())
        sHomeState.pendingBatchedAutosave = TRUE;
}

bool32 CustomHome_TryResumeFromStorage(void)
{
    // Leave normal overworld PC exits untouched when not launched from Home Hub.
    if (!sHomeState.returningFromStorage)
        return FALSE;

    sHomeState.returningFromStorage = FALSE;
    SetMainCallback2(CB2_PoketopiaHome);
    return TRUE;
}

#endif // CUSTOM_POKETOPIA_HOME && CUSTOM_MGBA_EXT
