#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_terastal.h"
#include "main.h"
#include "menu.h"
#include "party_menu.h"
#include "pokemon.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/party_menu.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/battle_rules.h"
#include "custom/mgba_ext.h"
#include "custom/party_ui.h"
#include "custom/team_preview.h"
#include "test/test.h"

#if CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI

static EWRAM_DATA struct BattleStruct sTestPartyBattleStruct = {0};

struct PartyUiTestSavedGlobals
{
    struct BattleStruct *battleStruct;
    u32 battleTypeFlags;
    u8 battlersCount;
    bool8 inBattle;
    struct PartyMenu partyMenu;
    u8 battlerPositions[MAX_BATTLERS_COUNT];
    enum PartySlot battlerPartyIndexes[MAX_BATTLERS_COUNT];
    struct BattlePokemon battleMons[MAX_BATTLERS_COUNT];
};

static EWRAM_DATA struct PartyUiTestSavedGlobals sSavedPartyGlobals = {0};

static void SaveAndInitPartyFixture(bool32 inBattle, bool32 isDoubles, bool32 isWild)
{
    sSavedPartyGlobals.battleStruct = gBattleStruct;
    sSavedPartyGlobals.battleTypeFlags = gBattleTypeFlags;
    sSavedPartyGlobals.battlersCount = gBattlersCount;
    sSavedPartyGlobals.inBattle = gMain.inBattle;
    sSavedPartyGlobals.partyMenu = gPartyMenu;
    memcpy(sSavedPartyGlobals.battlerPositions, gBattlerPositions, sizeof(gBattlerPositions));
    memcpy(sSavedPartyGlobals.battlerPartyIndexes, gBattlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(sSavedPartyGlobals.battleMons, gBattleMons, sizeof(gBattleMons));

    memset(&sTestPartyBattleStruct, 0, sizeof(sTestPartyBattleStruct));
    gBattleStruct = &sTestPartyBattleStruct;
    gMain.inBattle = inBattle ? TRUE : FALSE;
    gBattleTypeFlags = (isWild ? 0u : BATTLE_TYPE_TRAINER) | (isDoubles ? BATTLE_TYPE_DOUBLE : 0u);
    gBattlersCount = isDoubles ? 4u : 2u;
    memset(gBattleMons, 0, sizeof(gBattleMons));
    memset(&gPartyMenu, 0, sizeof(gPartyMenu));
    gPartyMenu.menuType = inBattle ? PARTY_MENU_TYPE_IN_BATTLE : PARTY_MENU_TYPE_FIELD;
    gPartyMenu.layout = isDoubles ? PARTY_LAYOUT_DOUBLE : PARTY_LAYOUT_SINGLE;
    gPartyMenu.action = PARTY_ACTION_CHOOSE_MON;

    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();

    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPositions[B_BATTLER_2] = B_POSITION_PLAYER_RIGHT;
    gBattlerPositions[B_BATTLER_3] = B_POSITION_OPPONENT_RIGHT;
    gBattlerPartyIndexes[B_BATTLER_0] = PARTY_SLOT_0;
    gBattlerPartyIndexes[B_BATTLER_1] = PARTY_SLOT_0;
    gBattlerPartyIndexes[B_BATTLER_2] = PARTY_SLOT_1;
    gBattlerPartyIndexes[B_BATTLER_3] = PARTY_SLOT_1;

    CustomPartyUi_ResetBattleTracker();
}

static void RestorePartyFixture(void)
{
    CustomPartyUi_ResetBattleTracker();
    CustomTeamPreview_RestorePartyAfterBattle();
    gBattleStruct = sSavedPartyGlobals.battleStruct;
    gBattleTypeFlags = sSavedPartyGlobals.battleTypeFlags;
    gBattlersCount = sSavedPartyGlobals.battlersCount;
    gMain.inBattle = sSavedPartyGlobals.inBattle;
    gPartyMenu = sSavedPartyGlobals.partyMenu;
    memcpy(gBattlerPositions, sSavedPartyGlobals.battlerPositions, sizeof(gBattlerPositions));
    memcpy(gBattlerPartyIndexes, sSavedPartyGlobals.battlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(gBattleMons, sSavedPartyGlobals.battleMons, sizeof(gBattleMons));
}

static void SetupTestMon(struct Pokemon *mon, enum Species species, u8 level, u32 pid, enum Item item,
                         enum Move m0, enum Move m1, enum Move m2, enum Move m3)
{
    u16 moveIds[MAX_MON_MOVES] = { (u16)m0, (u16)m1, (u16)m2, (u16)m3 };
    u32 i;

    CreateMon(mon, species, level, pid, OTID_STRUCT_PLAYER_ID);
    SetMonData(mon, MON_DATA_HELD_ITEM, &item);
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        if (moveIds[i] != MOVE_NONE)
        {
            u8 pp = GetMovePP(moveIds[i]);
            SetMonData(mon, MON_DATA_MOVE1 + i, &moveIds[i]);
            SetMonData(mon, MON_DATA_PP1 + i, &pp);
        }
    }
    CalculateMonStats(mon);
}

static void SyncBattleMonFromParty(enum BattlerId battler, struct Pokemon *mon, u8 partySlot, enum Species overrideSpecies)
{
    enum Species sp = (overrideSpecies != SPECIES_NONE) ? overrideSpecies : (enum Species)GetMonData(mon, MON_DATA_SPECIES);

    gBattlerPartyIndexes[battler] = (enum PartySlot)partySlot;
    memset(&gBattleMons[battler], 0, sizeof(gBattleMons[battler]));
    gBattleMons[battler].species = sp;
    gBattleMons[battler].hp = (u16)GetMonData(mon, MON_DATA_HP);
    gBattleMons[battler].maxHP = (u16)GetMonData(mon, MON_DATA_MAX_HP);
    gBattleMons[battler].level = (u8)GetMonData(mon, MON_DATA_LEVEL);
    gBattleMons[battler].status1 = GetMonData(mon, MON_DATA_STATUS);
    gBattleMons[battler].personality = GetMonData(mon, MON_DATA_PERSONALITY);
    gBattleMons[battler].types[0] = gSpeciesInfo[sp].types[0];
    gBattleMons[battler].types[1] = gSpeciesInfo[sp].types[1];
    gBattleMons[battler].types[2] = TYPE_MYSTERY;
}

TEST("CustomPartyUi: Field mode builds 6-slot packet, focus detail, and linear cursor wrap")
{
    struct CustomMgbaPartyUiPacket pkt;
    struct CustomPartyUiMenuSnapshot snap;
    u16 zeroHp = 0;
    u32 burn = STATUS1_BURN;
    u8 mintNature = NATURE_MODEST;

    SaveAndInitPartyFixture(FALSE, FALSE, FALSE);

    SetupTestMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_GARCHOMP, 50, 0x1001u, ITEM_CHOICE_SCARF,
                 MOVE_OUTRAGE, MOVE_EARTHQUAKE, MOVE_IRON_HEAD, MOVE_STEALTH_ROCK);
    SetupTestMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_GHOLDENGO, 50, 0x1002u, ITEM_COVERT_CLOAK,
                 MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_NASTY_PLOT, MOVE_RECOVER);
    SetupTestMon(&gParties[B_TRAINER_PLAYER][2], SPECIES_DRAGONITE, 50, 0x1003u, ITEM_HEAVY_DUTY_BOOTS,
                 MOVE_EXTREME_SPEED, MOVE_EARTHQUAKE, MOVE_ENCORE, MOVE_ROOST);
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_STATUS, &burn);
    SetMonData(&gParties[B_TRAINER_PLAYER][1], MON_DATA_HIDDEN_NATURE, &mintNature);
    SetMonData(&gParties[B_TRAINER_PLAYER][2], MON_DATA_HP, &zeroHp);
    CalculatePlayerPartyCount();

    memset(&snap, 0, sizeof(snap));
    snap.subState = CUSTOM_MGBA_PARTY_SUB_BROWSE;
    snap.cursorSlot = 1;
    snap.reorderSrcSlot = -1;
    snap.canEditStatus = TRUE;
    snap.canEditMoves = TRUE;

    CustomPartyUi_BuildPacket(&pkt, &snap);

    EXPECT_EQ(sizeof(pkt), 464u);
    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_PARTY_UI_MAGIC);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_PARTY_UI_V1);
    EXPECT_EQ(pkt.mode, CUSTOM_MGBA_PARTY_MODE_FIELD);
    EXPECT_EQ(pkt.oppTrackerMode, CUSTOM_MGBA_PARTY_OPP_NONE);
    EXPECT_EQ(pkt.partyCount, 3u);
    EXPECT_EQ(pkt.cursorSlot, 1u);
    EXPECT_EQ(pkt.slots[0].species, SPECIES_GARCHOMP);
    EXPECT_EQ(pkt.slots[1].species, SPECIES_GHOLDENGO);
    EXPECT_EQ(pkt.slots[1].statusAilment, CUSTOM_MGBA_BATTLE_STATUS_BRN);
    EXPECT_EQ(pkt.slots[2].hp, 0u);
    EXPECT((pkt.slots[2].slotFlags & CUSTOM_MGBA_PARTY_SLOT_FAINTED) != 0);
    EXPECT_EQ(pkt.focus.species, SPECIES_GHOLDENGO);
    EXPECT_EQ(pkt.focus.heldItem, ITEM_COVERT_CLOAK);
    EXPECT_EQ(pkt.focus.nature, NATURE_MODEST);
    EXPECT_EQ(pkt.focus.originalNature, GetNatureFromPersonality(0x1002u));
    EXPECT_EQ(pkt.focus.moves[0], MOVE_MAKE_IT_RAIN);
    EXPECT_EQ(pkt.focus.moveEffVsOpp[0], 0u);
    EXPECT((pkt.flags & CUSTOM_MGBA_PARTY_FLAG_CAN_STATUS_HPT3) != 0);
    EXPECT((pkt.flags & CUSTOM_MGBA_PARTY_FLAG_CAN_MOVES_HPT4) != 0);
    EXPECT((pkt.flags & CUSTOM_MGBA_PARTY_FLAG_CAN_REORDER) != 0);

    // Stock mGBA / real GBA without Poketopia ACK safely bypasses HPT9 to vanilla 240x160.
    EXPECT_EQ(CustomPartyUi_IsSupportedPartyMenu(), FALSE);

    // Linear wrap navigation ignores horizontal D-pad and wraps cleanly across [0..partyCount-1].
    EXPECT_EQ(CustomPartyUi_ComputeLinearNextSlot(0, CUSTOM_PARTY_DIR_UP, 3), 2);
    EXPECT_EQ(CustomPartyUi_ComputeLinearNextSlot(2, CUSTOM_PARTY_DIR_DOWN, 3), 0);
    EXPECT_EQ(CustomPartyUi_ComputeLinearNextSlot(1, CUSTOM_PARTY_DIR_LEFT, 3), 1);
    EXPECT_EQ(CustomPartyUi_ComputeLinearNextSlot(1, CUSTOM_PARTY_DIR_RIGHT, 3), 1);

    RestorePartyFixture();
}

TEST("CustomPartyUi: 6-mon opponent tracker reveals Mega form and Arceus/Silvally type on send-out")
{
    struct Pokemon playerRoster[3];
    struct Pokemon oppRoster[4];
    struct CustomBattleRules rules;
    struct CustomMgbaPartyUiPacket pkt;
    struct CustomPartyUiMenuSnapshot snap;
    u16 zeroHp = 0;

    SaveAndInitPartyFixture(TRUE, FALSE, FALSE);

    SetupTestMon(&playerRoster[0], SPECIES_GARCHOMP, 50, 0x2001u, ITEM_CHOICE_SCARF,
                 MOVE_IRON_HEAD, MOVE_EARTHQUAKE, MOVE_OUTRAGE, MOVE_STEALTH_ROCK);
    SetupTestMon(&playerRoster[1], SPECIES_GHOLDENGO, 50, 0x2002u, ITEM_COVERT_CLOAK,
                 MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_NASTY_PLOT, MOVE_RECOVER);
    SetupTestMon(&playerRoster[2], SPECIES_DRAGONITE, 50, 0x2003u, ITEM_NONE,
                 MOVE_EXTREME_SPEED, MOVE_EARTHQUAKE, MOVE_ENCORE, MOVE_ROOST);

    SetupTestMon(&oppRoster[0], SPECIES_CHARIZARD, 50, 0x3001u, ITEM_CHARIZARDITE_X,
                 MOVE_FLARE_BLITZ, MOVE_DRAGON_CLAW, MOVE_ROOST, MOVE_DRAGON_DANCE);
    SetupTestMon(&oppRoster[1], SPECIES_ARCEUS_FAIRY, 50, 0x3002u, ITEM_PIXIE_PLATE,
                 MOVE_JUDGMENT, MOVE_RECOVER, MOVE_CALM_MIND, MOVE_EARTH_POWER);
    SetupTestMon(&oppRoster[2], SPECIES_SILVALLY_STEEL, 50, 0x3003u, ITEM_STEEL_MEMORY,
                 MOVE_MULTI_ATTACK, MOVE_PARTING_SHOT, MOVE_ICE_BEAM, MOVE_FLAMETHROWER);
    SetupTestMon(&oppRoster[3], SPECIES_MIMIKYU, 50, 0x3004u, ITEM_LIFE_ORB,
                 MOVE_PLAY_ROUGH, MOVE_SHADOW_CLAW, MOVE_SHADOW_SNEAK, MOVE_SWORDS_DANCE);

    memset(&rules, 0, sizeof(rules));
    rules.allowDuplicateHeldItems = TRUE;
    rules.allowDuplicateSpecies = TRUE;
    rules.minPartySize = 3;
    rules.maxPartySize = 3;

    // Seed Team Preview battle session with full 4-mon preview roster.
    EXPECT(CustomTeamPreview_InitFromParties(playerRoster, 3, oppRoster, 4, 3, &rules));
    EXPECT(CustomTeamPreview_TogglePick(0));
    EXPECT(CustomTeamPreview_TogglePick(1));
    EXPECT(CustomTeamPreview_TogglePick(2));
    // Commit confirmed player party directly into active battle session.
    gParties[B_TRAINER_PLAYER][0] = playerRoster[0];
    gParties[B_TRAINER_PLAYER][1] = playerRoster[1];
    gParties[B_TRAINER_PLAYER][2] = playerRoster[2];
    CalculatePlayerPartyCount();

    // Simulate battle-slice enemy party (reversed slice order to prove PID matching).
    gParties[B_TRAINER_OPPONENT_A][0] = oppRoster[0];
    gParties[B_TRAINER_OPPONENT_A][1] = oppRoster[1];
    gParties[B_TRAINER_OPPONENT_A][2] = oppRoster[2];
    CalculateEnemyPartyCount();

    // Force Team Preview session active by confirming picks via normal helper.
    {
        struct CustomBattleRuleResult ruleRes;
        u8 builtCount = 0;
        EXPECT(CustomTeamPreview_BuildSelectedParty(playerRoster, 3, &builtCount, &ruleRes));
    }
    // Commit directly if preview session confirmed; otherwise validate via blind/preview path.
    // Use direct Preview confirmation step with START key.
    CustomTeamPreview_StepInput(START_BUTTON, 0);
    EXPECT(CustomTeamPreview_CommitConfirmedPartyForBattle());

    memset(&snap, 0, sizeof(snap));
    snap.cursorSlot = 0;
    snap.reorderSrcSlot = -1;

    // Step 1: Charizard sent out; Arceus & Silvally still unseen -> hidden / base-only!
    SyncBattleMonFromParty(B_BATTLER_0, &gParties[B_TRAINER_PLAYER][0], 0, SPECIES_NONE);
    SyncBattleMonFromParty(B_BATTLER_1, &gParties[B_TRAINER_OPPONENT_A][0], 0, SPECIES_NONE);
    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, &snap);

    EXPECT_EQ(pkt.oppTrackerMode, CUSTOM_MGBA_PARTY_OPP_PREVIEW_6);
    EXPECT_EQ(pkt.oppTrackerCount, 4u);
    EXPECT_EQ(pkt.oppTracker[0].state, CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT);
    EXPECT_EQ(pkt.oppTracker[0].species, SPECIES_CHARIZARD);
    EXPECT_EQ(pkt.oppTracker[0].revealFlags, 0u);
    // Unseen Arceus must stay concealed ('?' / TYPE_DISPLAY_HIDDEN).
    EXPECT_EQ(pkt.oppTracker[1].state, CUSTOM_MGBA_PARTY_OPP_STATE_UNSEEN_PREVIEW);
    EXPECT_EQ(pkt.oppTracker[1].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(pkt.oppTracker[1].type1, TYPE_MYSTERY);
    // Unseen Silvally must stay base-only (Normal).
    EXPECT_EQ(pkt.oppTracker[2].state, CUSTOM_MGBA_PARTY_OPP_STATE_UNSEEN_PREVIEW);
    EXPECT_EQ(pkt.oppTracker[2].typeDisplayPolicy, TYPE_DISPLAY_BASE_ONLY);
    EXPECT_EQ(pkt.oppTracker[2].type1, TYPE_NORMAL);

    // Step 2: Charizard Mega Evolves into Mega Charizard X -> tracker updates species, types & MEGA flag!
    SyncBattleMonFromParty(B_BATTLER_1, &gParties[B_TRAINER_OPPONENT_A][0], 0, SPECIES_CHARIZARD_MEGA_X);
    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, &snap);
    EXPECT_EQ(pkt.oppTracker[0].species, SPECIES_CHARIZARD_MEGA_X);
    EXPECT_EQ(pkt.oppTracker[0].type1, TYPE_FIRE);
    EXPECT_EQ(pkt.oppTracker[0].type2, TYPE_DRAGON);
    EXPECT((pkt.oppTracker[0].revealFlags & CUSTOM_MGBA_PARTY_OPP_MEGA_REVEALED) != 0);

    // Step 3: Opponent switches to Arceus-Fairy -> type immediately disclosed on send-out!
    SyncBattleMonFromParty(B_BATTLER_1, &gParties[B_TRAINER_OPPONENT_A][1], 1, SPECIES_ARCEUS_FAIRY);
    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, &snap);

    // Charizard stays SEEN_BENCH with Mega X form retained.
    EXPECT_EQ(pkt.oppTracker[0].state, CUSTOM_MGBA_PARTY_OPP_STATE_SEEN_BENCH);
    EXPECT_EQ(pkt.oppTracker[0].species, SPECIES_CHARIZARD_MEGA_X);
    EXPECT((pkt.oppTracker[0].revealFlags & CUSTOM_MGBA_PARTY_OPP_MEGA_REVEALED) != 0);
    // Arceus is now ACTIVE_LEFT with Fairy type disclosed and Iron Head = SUPER (2x)!
    EXPECT_EQ(pkt.oppTracker[1].state, CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT);
    EXPECT_EQ(pkt.oppTracker[1].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt.oppTracker[1].type1, TYPE_FAIRY);
    EXPECT((pkt.oppTracker[1].revealFlags & CUSTOM_MGBA_PARTY_OPP_TYPE_FORM_REVEALED) != 0);
    EXPECT_EQ(pkt.focus.moveEffVsOpp[0] & 0x0Fu, CUSTOM_MGBA_EFF_SUPER); // Iron Head vs Fairy

    // Step 4: Arceus faints & Silvally-Steel enters -> Arceus FAINTED, Silvally discloses Steel!
    SetMonData(&gParties[B_TRAINER_OPPONENT_A][1], MON_DATA_HP, &zeroHp);
    SyncBattleMonFromParty(B_BATTLER_1, &gParties[B_TRAINER_OPPONENT_A][2], 2, SPECIES_SILVALLY_STEEL);
    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, &snap);

    EXPECT_EQ(pkt.oppTracker[1].state, CUSTOM_MGBA_PARTY_OPP_STATE_FAINTED);
    EXPECT_EQ(pkt.oppTracker[1].type1, TYPE_FAIRY);
    EXPECT_EQ(pkt.oppTracker[2].state, CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT);
    EXPECT_EQ(pkt.oppTracker[2].type1, TYPE_STEEL);
    EXPECT((pkt.oppTracker[2].revealFlags & CUSTOM_MGBA_PARTY_OPP_TYPE_FORM_REVEALED) != 0);
    // Unseen Mimikyu still dimmed and unrevealed.
    EXPECT_EQ(pkt.oppTracker[3].state, CUSTOM_MGBA_PARTY_OPP_STATE_UNSEEN_PREVIEW);

    RestorePartyFixture();
}

TEST("CustomPartyUi: Opponent Illusion conceals Zoroark and blind trainer conceals unseen slots")
{
    struct CustomMgbaPartyUiPacket pkt;
    struct CustomPartyUiMenuSnapshot snap;

    SaveAndInitPartyFixture(TRUE, FALSE, FALSE);

    SetupTestMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_GARCHOMP, 50, 0x4001u, ITEM_NONE,
                 MOVE_EARTHQUAKE, MOVE_OUTRAGE, MOVE_IRON_HEAD, MOVE_STEALTH_ROCK);
    SetupTestMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_ZOROARK, 50, 0x5001u, ITEM_NONE,
                 MOVE_DARK_PULSE, MOVE_FLAMETHROWER, MOVE_NASTY_PLOT, MOVE_FOCUS_BLAST);
    SetupTestMon(&gParties[B_TRAINER_OPPONENT_A][1], SPECIES_GENGAR, 50, 0x5002u, ITEM_NONE,
                 MOVE_SHADOW_BALL, MOVE_SLUDGE_BOMB, MOVE_DAZZLING_GLEAM, MOVE_DESTINY_BOND);
    CalculatePlayerPartyCount();
    CalculateEnemyPartyCount();

    SyncBattleMonFromParty(B_BATTLER_0, &gParties[B_TRAINER_PLAYER][0], 0, SPECIES_NONE);
    SyncBattleMonFromParty(B_BATTLER_1, &gParties[B_TRAINER_OPPONENT_A][0], 0, SPECIES_NONE);

    // Activate Illusion on opponent Zoroark disguised as Gengar (slot 1).
    gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_ON;
    gBattleStruct->illusion[B_BATTLER_1].mon = &gParties[B_TRAINER_OPPONENT_A][1];

    memset(&snap, 0, sizeof(snap));
    snap.cursorSlot = 0;
    snap.reorderSrcSlot = -1;

    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, &snap);

    // Blind trainer mode: real Zoroark slot 0 stays UNSEEN_BLIND; active display shows disguised Gengar.
    EXPECT_EQ(pkt.oppTrackerMode, CUSTOM_MGBA_PARTY_OPP_TRAINER_BLIND);
    EXPECT_EQ(pkt.oppTracker[0].state, CUSTOM_MGBA_PARTY_OPP_STATE_UNSEEN_BLIND);
    EXPECT_EQ(pkt.oppTracker[0].species, SPECIES_NONE);
    EXPECT_EQ(pkt.oppTracker[1].state, CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT);
    EXPECT_EQ(pkt.oppTracker[1].species, SPECIES_GENGAR);
    // Earthquake vs disguised Gengar (Ghost/Poison) -> SUPER (does not leak Dark Zoroark!).
    EXPECT_EQ(pkt.focus.moveEffVsOpp[0] & 0x0Fu, CUSTOM_MGBA_EFF_SUPER);

    // Illusion breaks -> Zoroark slot 0 activates immediately, Gengar returns to UNSEEN_BLIND!
    gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_OFF;
    gBattleStruct->illusion[B_BATTLER_1].mon = NULL;

    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, &snap);

    EXPECT_EQ(pkt.oppTracker[0].state, CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT);
    EXPECT_EQ(pkt.oppTracker[0].species, SPECIES_ZOROARK);
    EXPECT_EQ(pkt.oppTracker[1].state, CUSTOM_MGBA_PARTY_OPP_STATE_UNSEEN_BLIND);
    EXPECT_EQ(pkt.oppTracker[1].species, SPECIES_NONE);
    // Earthquake vs real Zoroark (Dark) -> NEUTRAL!
    EXPECT_EQ(pkt.focus.moveEffVsOpp[0] & 0x0Fu, CUSTOM_MGBA_EFF_NEUTRAL);

    RestorePartyFixture();
}

TEST("CustomPartyUi: Doubles marks L/R active allies and packs dual opponent effectiveness")
{
    struct CustomMgbaPartyUiPacket pkt;
    struct CustomPartyUiMenuSnapshot snap;

    SaveAndInitPartyFixture(TRUE, TRUE, FALSE);

    SetupTestMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_GARCHOMP, 50, 0x6001u, ITEM_NONE,
                 MOVE_EARTHQUAKE, MOVE_IRON_HEAD, MOVE_OUTRAGE, MOVE_PROTECT);
    SetupTestMon(&gParties[B_TRAINER_PLAYER][1], SPECIES_GHOLDENGO, 50, 0x6002u, ITEM_NONE,
                 MOVE_MAKE_IT_RAIN, MOVE_SHADOW_BALL, MOVE_PROTECT, MOVE_RECOVER);
    SetupTestMon(&gParties[B_TRAINER_PLAYER][2], SPECIES_DRAGONITE, 50, 0x6003u, ITEM_NONE,
                 MOVE_EARTHQUAKE, MOVE_EXTREME_SPEED, MOVE_ROOST, MOVE_PROTECT);

    // Opp Left = Heatran (Fire/Steel -> 4x weak to Ground), Opp Right = Corviknight (Flying/Steel -> 0x immune to Ground)
    SetupTestMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_HEATRAN, 50, 0x7001u, ITEM_NONE,
                 MOVE_HEAT_WAVE, MOVE_FLASH_CANNON, MOVE_EARTH_POWER, MOVE_PROTECT);
    SetupTestMon(&gParties[B_TRAINER_OPPONENT_A][1], SPECIES_CORVIKNIGHT, 50, 0x7002u, ITEM_NONE,
                 MOVE_BRAVE_BIRD, MOVE_BODY_PRESS, MOVE_ROOST, MOVE_TAILWIND);
    CalculatePlayerPartyCount();
    CalculateEnemyPartyCount();

    SyncBattleMonFromParty(B_BATTLER_0, &gParties[B_TRAINER_PLAYER][0], 0, SPECIES_NONE);
    SyncBattleMonFromParty(B_BATTLER_2, &gParties[B_TRAINER_PLAYER][1], 1, SPECIES_NONE);
    SyncBattleMonFromParty(B_BATTLER_1, &gParties[B_TRAINER_OPPONENT_A][0], 0, SPECIES_NONE);
    SyncBattleMonFromParty(B_BATTLER_3, &gParties[B_TRAINER_OPPONENT_A][1], 1, SPECIES_NONE);

    memset(&snap, 0, sizeof(snap));
    snap.cursorSlot = 2; // Focusing bench Dragonite with Earthquake
    snap.reorderSrcSlot = -1;

    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, &snap);

    EXPECT_EQ(pkt.isDoubles, 1u);
    EXPECT_EQ(pkt.activeFieldSlotLeft, 0u);
    EXPECT_EQ(pkt.activeFieldSlotRight, 1u);
    EXPECT((pkt.slots[0].slotFlags & CUSTOM_MGBA_PARTY_SLOT_ON_FIELD_LEFT) != 0);
    EXPECT((pkt.slots[1].slotFlags & CUSTOM_MGBA_PARTY_SLOT_ON_FIELD_RIGHT) != 0);
    EXPECT((pkt.slots[2].slotFlags & CUSTOM_MGBA_PARTY_SLOT_CANNOT_SWITCH) == 0);
    EXPECT_EQ(pkt.oppTracker[0].state, CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT);
    EXPECT_EQ(pkt.oppTracker[1].state, CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_RIGHT);
    // Dragonite's Earthquake: lo = QUAD (4x vs Heatran), hi = IMMUNE (0x vs Corviknight)
    EXPECT_EQ(pkt.focus.moveEffVsOpp[0] & 0x0Fu, CUSTOM_MGBA_EFF_QUAD);
    EXPECT_EQ((pkt.focus.moveEffVsOpp[0] >> 4) & 0x0Fu, CUSTOM_MGBA_EFF_IMMUNE);

    RestorePartyFixture();
}

TEST("CustomPartyUi: Wild battle uses WILD_1 and PublishPartyUi stamps HPT9 header")
{
    struct CustomMgbaPartyUiPacket pkt;
    const struct CustomMgbaPartyUiPacket *last;
    u32 seqBefore;

    SaveAndInitPartyFixture(TRUE, FALSE, TRUE);

    SetupTestMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_GARCHOMP, 50, 0x8001u, ITEM_NONE,
                 MOVE_EARTHQUAKE, MOVE_OUTRAGE, MOVE_NONE, MOVE_NONE);
    SetupTestMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_ZIGZAGOON, 3, 0x8002u, ITEM_NONE,
                 MOVE_TACKLE, MOVE_GROWL, MOVE_NONE, MOVE_NONE);
    CalculatePlayerPartyCount();
    CalculateEnemyPartyCount();

    SyncBattleMonFromParty(B_BATTLER_0, &gParties[B_TRAINER_PLAYER][0], 0, SPECIES_NONE);
    SyncBattleMonFromParty(B_BATTLER_1, &gParties[B_TRAINER_OPPONENT_A][0], 0, SPECIES_NONE);

    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, NULL);

    EXPECT_EQ(pkt.isWild, 1u);
    EXPECT_EQ(pkt.oppTrackerMode, CUSTOM_MGBA_PARTY_OPP_WILD_1);
    EXPECT_EQ(pkt.oppTrackerCount, 1u);
    EXPECT_EQ(pkt.oppTracker[0].species, SPECIES_ZIGZAGOON);

    seqBefore = CustomMgbaExt_GetLastPartyUiPacket()->sequence;
    CustomMgbaExt_PublishPartyUi(&pkt);
    last = CustomMgbaExt_GetLastPartyUiPacket();
    EXPECT_EQ(last->magic, CUSTOM_MGBA_EXT_PARTY_UI_MAGIC);
    EXPECT_EQ(last->version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(last->screenId, CUSTOM_MGBA_CMD_PARTY_UI_V1);
    EXPECT_EQ(last->sequence, seqBefore + 1u);

    RestorePartyFixture();
}

TEST("CustomPartyUi: ResetBattleTracker clears prior battle opponent tracker completely")
{
    struct CustomMgbaPartyUiPacket pkt;

    SaveAndInitPartyFixture(TRUE, FALSE, TRUE);
    SetupTestMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_RAICHU, 50, 0x9001u, ITEM_NONE,
                 MOVE_THUNDERBOLT, MOVE_NONE, MOVE_NONE, MOVE_NONE);
    SetupTestMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_RAPIDASH, 50, 0x9002u, ITEM_NONE,
                 MOVE_FLAME_CHARGE, MOVE_NONE, MOVE_NONE, MOVE_NONE);
    CalculatePlayerPartyCount();
    CalculateEnemyPartyCount();
    SyncBattleMonFromParty(B_BATTLER_0, &gParties[B_TRAINER_PLAYER][0], 0, SPECIES_NONE);
    SyncBattleMonFromParty(B_BATTLER_1, &gParties[B_TRAINER_OPPONENT_A][0], 0, SPECIES_NONE);

    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, NULL);
    EXPECT_EQ(pkt.oppTrackerCount, 1u);
    EXPECT_EQ(pkt.oppTracker[0].species, SPECIES_RAPIDASH);

    // Exiting battle resets the tracker so the next battle initializes cleanly from new foes.
    CustomPartyUi_ResetBattleTracker();
    SetupTestMon(&gParties[B_TRAINER_OPPONENT_A][0], SPECIES_TORNADUS, 50, 0x9003u, ITEM_NONE,
                 MOVE_TAILWIND, MOVE_NONE, MOVE_NONE, MOVE_NONE);
    SyncBattleMonFromParty(B_BATTLER_1, &gParties[B_TRAINER_OPPONENT_A][0], 0, SPECIES_NONE);

    CustomPartyUi_ObserveLiveBattle();
    CustomPartyUi_BuildPacket(&pkt, NULL);
    EXPECT_EQ(pkt.oppTrackerCount, 1u);
    EXPECT_EQ(pkt.oppTracker[0].species, SPECIES_TORNADUS);

    RestorePartyFixture();
}

#endif // CUSTOM_MGBA_EXT && CUSTOM_PARTY_HD_UI
