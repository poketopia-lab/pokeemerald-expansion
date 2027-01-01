#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_terastal.h"
#include "event_data.h"
#include "main.h"
#include "palette.h"
#include "pokemon.h"
#include "sprite.h"
#include "constants/abilities.h"
#include "constants/battle.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/pokemon.h"
#include "constants/species.h"
#include "custom/battle_hud.h"
#include "custom/mgba_ext.h"
#include "custom/save_data.h"
#if CUSTOM_BALANCE
#include "custom/balance.h"
#endif
#if CUSTOM_COLOSSEUM
#include "custom/colosseum.h"
#endif
#include "test/test.h"

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD

static EWRAM_DATA struct BattleStruct sTestBattleStruct = {0};

struct BattleHudTestSavedGlobals
{
    struct BattleStruct *battleStruct;
    u32 battleTypeFlags;
    u8 battlersCount;
    u8 absentBattlerFlags;
    u16 battleWeather;
    u32 fieldStatuses;
    struct FieldTimer fieldTimers;
    u32 sideStatuses[NUM_BATTLE_SIDES];
    struct SideTimer sideTimers[NUM_BATTLE_SIDES];
    u8 battlerPositions[MAX_BATTLERS_COUNT];
    enum PartySlot battlerPartyIndexes[MAX_BATTLERS_COUNT];
    struct BattlePokemon battleMons[MAX_BATTLERS_COUNT];
    u8 battleTurnCounter;
};

static EWRAM_DATA struct BattleHudTestSavedGlobals sSavedGlobals = {0};

static void BeginBattleHudFixture(bool32 isDoubles)
{
    u32 i;

    // Snapshot global battle state so tests never bleed across suite cases.
    sSavedGlobals.battleStruct = gBattleStruct;
    sSavedGlobals.battleTypeFlags = gBattleTypeFlags;
    sSavedGlobals.battlersCount = gBattlersCount;
    sSavedGlobals.absentBattlerFlags = gAbsentBattlerFlags;
    sSavedGlobals.battleWeather = gBattleWeather;
    sSavedGlobals.fieldStatuses = gFieldStatuses;
    sSavedGlobals.fieldTimers = gFieldTimers;
    memcpy(sSavedGlobals.sideStatuses, gSideStatuses, sizeof(gSideStatuses));
    memcpy(sSavedGlobals.sideTimers, gSideTimers, sizeof(gSideTimers));
    memcpy(sSavedGlobals.battlerPositions, gBattlerPositions, sizeof(gBattlerPositions));
    memcpy(sSavedGlobals.battlerPartyIndexes, gBattlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(sSavedGlobals.battleMons, gBattleMons, sizeof(gBattleMons));
    sSavedGlobals.battleTurnCounter = gBattleResults.battleTurnCounter;

    // Initialize clean synthetic battle environment backed by static EWRAM struct.
    memset(&sTestBattleStruct, 0, sizeof(sTestBattleStruct));
    gBattleStruct = &sTestBattleStruct;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | (isDoubles ? BATTLE_TYPE_DOUBLE : 0u);
    gBattlersCount = isDoubles ? 4u : 2u;
    gAbsentBattlerFlags = 0;
    gBattleWeather = B_WEATHER_NONE;
    gFieldStatuses = STATUS_FIELD_NONE;
    memset(&gFieldTimers, 0, sizeof(gFieldTimers));
    memset(gSideStatuses, 0, sizeof(gSideStatuses));
    memset(gSideTimers, 0, sizeof(gSideTimers));
    memset(gBattleMons, 0, sizeof(gBattleMons));
    gBattleResults.battleTurnCounter = 0;
    ZeroPlayerPartyMons();
    ZeroEnemyPartyMons();

    // Map canonical battler IDs to matching positions.
    gBattlerPositions[B_BATTLER_0] = B_POSITION_PLAYER_LEFT;
    gBattlerPositions[B_BATTLER_1] = B_POSITION_OPPONENT_LEFT;
    gBattlerPositions[B_BATTLER_2] = B_POSITION_PLAYER_RIGHT;
    gBattlerPositions[B_BATTLER_3] = B_POSITION_OPPONENT_RIGHT;
    for (i = 0; i < MAX_BATTLERS_COUNT; i++)
        gBattlerPartyIndexes[i] = (enum PartySlot)(i / 2u);

    CustomBattleHud_Reset();
}

static void EndBattleHudFixture(void)
{
    // Restore global battle state verbatim before returning to test runner.
    CustomBattleHud_Reset();
    gBattleStruct = sSavedGlobals.battleStruct;
    gBattleTypeFlags = sSavedGlobals.battleTypeFlags;
    gBattlersCount = sSavedGlobals.battlersCount;
    gAbsentBattlerFlags = sSavedGlobals.absentBattlerFlags;
    gBattleWeather = sSavedGlobals.battleWeather;
    gFieldStatuses = sSavedGlobals.fieldStatuses;
    gFieldTimers = sSavedGlobals.fieldTimers;
    memcpy(gSideStatuses, sSavedGlobals.sideStatuses, sizeof(gSideStatuses));
    memcpy(gSideTimers, sSavedGlobals.sideTimers, sizeof(gSideTimers));
    memcpy(gBattlerPositions, sSavedGlobals.battlerPositions, sizeof(gBattlerPositions));
    memcpy(gBattlerPartyIndexes, sSavedGlobals.battlerPartyIndexes, sizeof(gBattlerPartyIndexes));
    memcpy(gBattleMons, sSavedGlobals.battleMons, sizeof(gBattleMons));
    gBattleResults.battleTurnCounter = sSavedGlobals.battleTurnCounter;
}

static void SeedBattleMon(enum BattlerId battler, enum BattleTrainer trainer, enum PartySlot partySlot, enum Species species, u16 hp, u16 maxHp, enum Ability ability, enum Item item, enum Type teraType, const enum Move moves[4])
{
    struct Pokemon *partyMon = &gParties[trainer][partySlot];
    struct BattlePokemon *bmon = &gBattleMons[battler];
    u32 i;

    // Seed party backing mon and mirror into live gBattleMons[battler].
    CreateMonWithIVs(partyMon, species, 50, 0x12345678u + battler, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
    SetMonData(partyMon, MON_DATA_TERA_TYPE, &teraType);
    SetMonData(partyMon, MON_DATA_HELD_ITEM, &item);
    SetMonData(partyMon, MON_DATA_HP, &hp);
    for (i = 0; i < MAX_MON_MOVES; i++)
        SetMonMoveSlot(partyMon, moves[i], i);

    gBattlerPartyIndexes[battler] = partySlot;
    memset(bmon, 0, sizeof(*bmon));
    bmon->species = species;
    bmon->level = 50;
    bmon->hp = hp;
    bmon->maxHP = maxHp;
    bmon->ability = ability;
    bmon->item = item;
    bmon->types[0] = gSpeciesInfo[species].types[0];
    bmon->types[1] = gSpeciesInfo[species].types[1];
    bmon->types[2] = TYPE_MYSTERY;
    for (i = 0; i < NUM_BATTLE_STATS; i++)
        bmon->statStages[i] = DEFAULT_STAT_STAGE;
    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        bmon->moves[i] = moves[i];
        bmon->pp[i] = (moves[i] != MOVE_NONE) ? GetMovePP(moves[i]) : 0u;
    }
}

TEST("CustomBattleHud: HPT5 packet ABI is exactly 464 B")
{
    EXPECT_EQ(sizeof(struct CustomMgbaBattleSideState), 16u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleMonView), 48u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleHudPacket), 464u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleLiveBadge), 8u);
    EXPECT_EQ(sizeof(struct CustomMgbaBattleLivePacket), 32u);
}

TEST("CustomBattleHud: Doubles snapshot encodes field, sides, stats, and redacts opponent secrets")
{
    static const enum Move sP0Moves[4] = { MOVE_COLLISION_COURSE, MOVE_FLARE_BLITZ, MOVE_CLOSE_COMBAT, MOVE_PROTECT };
    static const enum Move sP1Moves[4] = { MOVE_FAKE_OUT, MOVE_PARTING_SHOT, MOVE_FLARE_BLITZ, MOVE_PROTECT };
    static const enum Move sO0Moves[4] = { MOVE_JUDGMENT, MOVE_EXTREME_SPEED, MOVE_RECOVER, MOVE_PROTECT };
    static const enum Move sO1Moves[4] = { MOVE_MOONBLAST, MOVE_SHADOW_BALL, MOVE_ICY_WIND, MOVE_PROTECT };
    struct CustomMgbaBattleHudPacket pkt;

    BeginBattleHudFixture(TRUE);
    gBattleResults.battleTurnCounter = 2; /* Display Turn 3 */

    // Seed 2v2 active battlers plus 1 extra bench mon on each side.
    SeedBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_KORAIDON, 132, 176, ABILITY_ORICHALCUM_PULSE, ITEM_CLEAR_AMULET, TYPE_FIRE, sP0Moves);
    SeedBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_INCINEROAR, 202, 202, ABILITY_INTIMIDATE, ITEM_SITRUS_BERRY, TYPE_GRASS, sP1Moves);
    SeedBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_ARCEUS_FAIRY, 113, 227, ABILITY_MULTITYPE, ITEM_PIXIE_PLATE, TYPE_FAIRY, sO0Moves);
    SeedBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_FLUTTER_MANE, 1, 131, ABILITY_PROTOSYNTHESIS, ITEM_FOCUS_SASH, TYPE_FAIRY, sO1Moves);

    // Add 1 alive bench mon for player (total 3, alive 3) and 1 fainted bench mon for opponent (total 3, alive 2).
    {
        u16 zeroHp = 0;
        CreateMonWithIVs(&gParties[B_TRAINER_PLAYER][2], SPECIES_RILLABOOM, 50, 1, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][2], SPECIES_CHIEN_PAO, 50, 2, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);
        SetMonData(&gParties[B_TRAINER_OPPONENT_A][2], MON_DATA_HP, &zeroHp);
    }

    // Configure global weather (player Sun 6/8), terrain (Grassy 4/5), Trick Room (3), Gravity (4).
    gBattleWeather = B_WEATHER_SUN_NORMAL;
    gBattleStruct->weatherSide = B_SIDE_PLAYER;
    gBattleStruct->weatherDuration = 6;
    gBattleStruct->weatherDurationTotal = 8;
    gFieldTimers.terrain = B_TERRAIN_GRASSY;
    gFieldTimers.terrainSide = B_SIDE_PLAYER;
    gFieldTimers.terrainTimer = 4;
    gFieldTimers.terrainTimerTotal = 5;
    gFieldStatuses = STATUS_FIELD_TRICK_ROOM | STATUS_FIELD_GRAVITY | STATUS_FIELD_ION_DELUGE;
    gFieldTimers.trickRoomTimer = 3;
    gFieldTimers.gravityTimer = 4;

    // Configure side conditions and entry hazards.
    gSideStatuses[B_SIDE_PLAYER] = SIDE_STATUS_TAILWIND | SIDE_STATUS_REFLECT;
    gSideTimers[B_SIDE_PLAYER].tailwindTimer = 3;
    gSideTimers[B_SIDE_PLAYER].reflectTimer = 7;
    gSideTimers[B_SIDE_PLAYER].reflectTimerTotal = 8;
    PushHazardTypeToQueue(B_SIDE_OPPONENT, HAZARDS_STEALTH_ROCK);
    PushHazardTypeToQueue(B_SIDE_OPPONENT, HAZARDS_SPIKES);
    gSideTimers[B_SIDE_OPPONENT].spikesAmount = 2;

    // Configure stat stages, status1, and volatiles.
    gBattleMons[B_BATTLER_0].statStages[STAT_ATK] = DEFAULT_STAT_STAGE + 2;
    gBattleMons[B_BATTLER_0].statStages[STAT_SPEED] = DEFAULT_STAT_STAGE - 1;
    gBattleMons[B_BATTLER_0].status1 = STATUS1_BURN;
    gBattleMons[B_BATTLER_0].volatiles.substitute = 1;
    gBattleMons[B_BATTLER_0].volatiles.tauntTimer = 2;
    gBattleMons[B_BATTLER_1].statStages[STAT_SPATK] = DEFAULT_STAT_STAGE + 1;
    gBattleMons[B_BATTLER_1].volatiles.perishSong = 1;
    gBattleMons[B_BATTLER_1].volatiles.perishSongTimer = 2;
    gBattleMons[B_BATTLER_3].volatiles.paradoxBoostedStat = STAT_SPEED;

    CustomBattleHud_Open(B_BATTLER_0, CUSTOM_MGBA_VKEY_ZL);
    CustomBattleHud_BuildPacket(&pkt);

    // Verify header, format, turn, global weather/terrain/rooms.
    EXPECT_EQ(pkt.magic, CUSTOM_MGBA_EXT_BATTLE_HUD_MAGIC);
    EXPECT_EQ(pkt.version, CUSTOM_MGBA_EXT_ABI_VERSION);
    EXPECT_EQ(pkt.screenId, CUSTOM_MGBA_CMD_BATTLE_HUD_V1);
    EXPECT_EQ(pkt.turnNumber, 3u);
    EXPECT_EQ(pkt.isDoubles, 1u);
    EXPECT_EQ(pkt.focusSlot, 0u);
    EXPECT_EQ(pkt.actingSlot, 0u);
    EXPECT_EQ(pkt.weather, BATTLE_WEATHER_SUN);
    EXPECT_EQ(pkt.weatherTurns, 6u);
    EXPECT_EQ(pkt.weatherTotal, 8u);
    EXPECT_EQ(pkt.terrain, B_TERRAIN_GRASSY);
    EXPECT_EQ(pkt.terrainTurns, 4u);
    EXPECT_EQ(pkt.terrainTotal, 5u);
    EXPECT_EQ(pkt.trickRoomTurns, 3u);
    EXPECT_EQ(pkt.gravityTurns, 4u);
    EXPECT(pkt.fieldFlags & CUSTOM_MGBA_BATTLE_FIELD_ION_DELUGE);

    // Verify side states and remaining party counts.
    EXPECT_EQ(pkt.sides[B_SIDE_PLAYER].tailwindTurns, 3u);
    EXPECT_EQ(pkt.sides[B_SIDE_PLAYER].reflectTurns, 7u);
    EXPECT_EQ(pkt.sides[B_SIDE_PLAYER].reflectTotal, 8u);
    EXPECT_EQ(pkt.sides[B_SIDE_PLAYER].alivePartyCount, 3u);
    EXPECT_EQ((pkt.sides[B_SIDE_PLAYER].hazardFlags >> 4) & 0x0Fu, 3u);
    EXPECT(pkt.sides[B_SIDE_OPPONENT].hazardFlags & CUSTOM_MGBA_BATTLE_HAZARD_STEALTH_ROCK);
    EXPECT_EQ(pkt.sides[B_SIDE_OPPONENT].spikesLayers, 2u);
    EXPECT_EQ(pkt.sides[B_SIDE_OPPONENT].alivePartyCount, 2u);
    EXPECT_EQ((pkt.sides[B_SIDE_OPPONENT].hazardFlags >> 4) & 0x0Fu, 3u);

    // Verify player battler [0] discloses exact HP, ability, item, moves, Tera, stages, volatiles.
    EXPECT_EQ(pkt.battlers[0].species, SPECIES_KORAIDON);
    EXPECT_EQ(pkt.battlers[0].hp, 132u);
    EXPECT_EQ(pkt.battlers[0].maxHp, 176u);
    EXPECT_EQ(pkt.battlers[0].hpPercent, 75u);
    EXPECT_EQ(pkt.battlers[0].ability, ABILITY_ORICHALCUM_PULSE);
    EXPECT_EQ(pkt.battlers[0].heldItem, ITEM_CLEAR_AMULET);
    EXPECT_EQ(pkt.battlers[0].teraType, TYPE_FIRE);
    EXPECT_EQ(pkt.battlers[0].moves[0], MOVE_COLLISION_COURSE);
    EXPECT_EQ(pkt.playerMoveTypes[0][0], TYPE_FIGHTING);
    EXPECT_GT(pkt.playerMoveMaxPp[0][0], 0u);
    EXPECT_EQ(pkt.battlers[0].status1Code, CUSTOM_MGBA_BATTLE_STATUS_BRN);
    EXPECT_EQ(pkt.battlers[0].statStages[0], 2);  /* Atk +2 */
    EXPECT_EQ(pkt.battlers[0].statStages[4], -1); /* Spe -1 */
    EXPECT(pkt.battlers[0].volatileFlags & CUSTOM_MGBA_BATTLE_VOL_SUBSTITUTE);
    EXPECT(pkt.battlers[0].volatileFlags & CUSTOM_MGBA_BATTLE_VOL_TAUNT);
    EXPECT_EQ(pkt.battlers[0].tauntTurns, 2u);

    // Verify opponent battler [2] (Arceus-Fairy, non-Tera) strictly redacts private data and Plate type.
    EXPECT_EQ(pkt.battlers[2].species, SPECIES_ARCEUS_FAIRY);
    EXPECT_EQ(pkt.battlers[2].hp, 0u);
    EXPECT_EQ(pkt.battlers[2].maxHp, 0u);
    EXPECT_EQ(pkt.battlers[2].hpPercent, 49u);
    EXPECT_EQ(pkt.battlers[2].ability, 0u);
    EXPECT_EQ(pkt.battlers[2].heldItem, 0u);
    EXPECT_EQ(pkt.battlers[2].moves[0], 0u);
    EXPECT_EQ(pkt.battlers[2].movePp[0], 0u);
    EXPECT_EQ(pkt.battlers[2].teraType, TYPE_NONE);
    EXPECT_EQ(pkt.battlers[2].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(pkt.battlers[2].type1, TYPE_MYSTERY);
    EXPECT_EQ(pkt.battlers[2].type2, TYPE_MYSTERY);
    EXPECT_EQ(pkt.battlers[2].statStages[2], 1); /* SpA +1 */
    EXPECT_EQ(pkt.battlers[2].perishTurns, 2u);

    // Verify 1 HP living opponent reports hpPercent == 1 (never 0) and exposes sun/terrain Paradox boost.
    EXPECT_EQ(pkt.battlers[3].hpPercent, 1u);
    EXPECT_EQ(pkt.battlers[3].hp, 0u);
    EXPECT_EQ(pkt.battlers[3].teraType, TYPE_NONE);
    EXPECT(pkt.battlers[3].volatileFlags & CUSTOM_MGBA_BATTLE_VOL_BOOSTER_ENERGY);

    EndBattleHudFixture();
}

TEST("CustomBattleHud: Opponent Light Clay, Heat Rock, Illusion, and Tera disclosure rules")
{
    static const enum Move sMoves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaBattleHudPacket pkt;

    BeginBattleHudFixture(FALSE);

    SeedBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_INCINEROAR, 202, 202, ABILITY_INTIMIDATE, ITEM_SITRUS_BERRY, TYPE_GRASS, sMoves);
    SeedBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_ZOROARK, 120, 120, ABILITY_ILLUSION, ITEM_FOCUS_SASH, TYPE_GHOST, sMoves);
    CreateMonWithIVs(&gParties[B_TRAINER_OPPONENT_A][1], SPECIES_GARCHOMP, 50, 99, OTID_STRUCT_PLAYER_ID, MAX_PER_STAT_IVS);

    // Disguise opponent Zoroark as Garchomp via Illusion.
    gBattleStruct->illusion[B_BATTLER_1].state = ILLUSION_ON;
    gBattleStruct->illusion[B_BATTLER_1].mon = &gParties[B_TRAINER_OPPONENT_A][1];

    // Opponent sets 8-turn Light Clay Reflect and 8-turn Heat Rock Sun (remaining 7 -> masked to 4/5).
    gSideStatuses[B_SIDE_OPPONENT] = SIDE_STATUS_REFLECT;
    gSideTimers[B_SIDE_OPPONENT].reflectTimer = 7;
    gSideTimers[B_SIDE_OPPONENT].reflectTimerTotal = 8;
    gBattleWeather = B_WEATHER_SUN_NORMAL;
    gBattleStruct->weatherSide = B_SIDE_OPPONENT;
    gBattleStruct->weatherDuration = 7;
    gBattleStruct->weatherDurationTotal = 8;

    CustomBattleHud_BuildPacket(&pkt);

    // Illusion must mask species AND types to Garchomp (Dragon/Ground), never Dark.
    EXPECT_EQ(pkt.isDoubles, 0u);
    EXPECT_EQ(pkt.battlers[1].species, 0u);
    EXPECT_EQ(pkt.battlers[3].species, 0u);
    EXPECT_EQ(pkt.battlers[2].species, SPECIES_GARCHOMP);
    EXPECT_EQ(pkt.battlers[2].type1, TYPE_DRAGON);
    EXPECT_EQ(pkt.battlers[2].type2, TYPE_GROUND);
    EXPECT_EQ(pkt.battlers[2].teraType, TYPE_NONE);

    // Opponent extended durations must be masked to 4/5 while remaining > 3.
    EXPECT_EQ(pkt.sides[B_SIDE_OPPONENT].reflectTurns, 4u);
    EXPECT_EQ(pkt.sides[B_SIDE_OPPONENT].reflectTotal, 5u);
    EXPECT_EQ(pkt.weatherTurns, 4u);
    EXPECT_EQ(pkt.weatherTotal, 5u);

    // Once remaining drops to <= 3 (turn 6), Light Clay / Heat Rock 8-turn extension is publicly revealed.
    gSideTimers[B_SIDE_OPPONENT].reflectTimer = 3;
    gBattleStruct->weatherDuration = 2;
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.sides[B_SIDE_OPPONENT].reflectTurns, 3u);
    EXPECT_EQ(pkt.sides[B_SIDE_OPPONENT].reflectTotal, 8u);
    EXPECT_EQ(pkt.weatherTurns, 2u);
    EXPECT_EQ(pkt.weatherTotal, 8u);

    // Once opponent Terastallizes, Tera type becomes public and overrides hidden policy.
    SetActiveGimmick(B_BATTLER_1, GIMMICK_TERA);
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.battlers[2].activeGimmick, GIMMICK_TERA);
    EXPECT_EQ(pkt.battlers[2].teraType, TYPE_GHOST);
    EXPECT_EQ(pkt.battlers[2].type1, TYPE_GHOST);

    EndBattleHudFixture();
}

TEST("CustomBattleHud: D-Pad / L / R navigation and B / ZL dismissal")
{
    static const enum Move sMoves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    const struct CustomMgbaBattleHudPacket *last;

    BeginBattleHudFixture(TRUE);
    SeedBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_KORAIDON, 176, 176, ABILITY_ORICHALCUM_PULSE, ITEM_NONE, TYPE_FIRE, sMoves);
    SeedBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_INCINEROAR, 202, 202, ABILITY_INTIMIDATE, ITEM_NONE, TYPE_GRASS, sMoves);
    SeedBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_MIRAIDON, 176, 176, ABILITY_HADRON_ENGINE, ITEM_NONE, TYPE_ELECTRIC, sMoves);
    SeedBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_FLUTTER_MANE, 131, 131, ABILITY_PROTOSYNTHESIS, ITEM_NONE, TYPE_FAIRY, sMoves);

    // Open defaults to Page 0 (Field State) focused on acting battler 0 (Player Left).
    CustomBattleHud_Open(B_BATTLER_0, CUSTOM_MGBA_VKEY_ZL);
    EXPECT(CustomBattleHud_IsOpen());
    last = CustomMgbaExt_GetLastBattleHudPacket();
    EXPECT_EQ(last->focusSlot, 0u);
    EXPECT_EQ(last->activePage, CUSTOM_MGBA_BATTLE_HUD_PAGE_FIELD);

    // Holding ZL on the next frame must NOT close the HUD (edge-triggered).
    EXPECT(CustomBattleHud_StepInput(0, CUSTOM_MGBA_VKEY_ZL));
    EXPECT(CustomBattleHud_IsOpen());

    // On Page 0 (Field State), [LEFT/RIGHT] moves horizontally along [0, 1, 2, 3],
    // [A] drills down into Page 1 (Mon Detail) on that battler, and [B] returns to Page 0.
    EXPECT(CustomBattleHud_StepInput(DPAD_RIGHT, 0));
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->focusSlot, 1u);
    EXPECT(CustomBattleHud_StepInput(A_BUTTON, 0));
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->activePage, CUSTOM_MGBA_BATTLE_HUD_PAGE_DETAIL);
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->focusSlot, 1u);
    EXPECT(CustomBattleHud_StepInput(B_BUTTON, 0));
    EXPECT(CustomBattleHud_IsOpen());
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->activePage, CUSTOM_MGBA_BATTLE_HUD_PAGE_FIELD);
    EXPECT(CustomBattleHud_StepInput(DPAD_LEFT, 0));
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->focusSlot, 0u);

    // Release ZL: [R] switches to Page 1 (Mon Detail), D-Pad moves focus across screen-aligned rows
    // (Player Top 0 <-> Opp Top/Screen-Left 3, Player Bottom 1 <-> Opp Bottom/Screen-Right 2).
    EXPECT(CustomBattleHud_StepInput(R_BUTTON, 0));
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->activePage, CUSTOM_MGBA_BATTLE_HUD_PAGE_DETAIL);
    EXPECT(CustomBattleHud_StepInput(DPAD_RIGHT, 0));
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->focusSlot, 3u);
    EXPECT(CustomBattleHud_StepInput(DPAD_DOWN, 0));
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->focusSlot, 2u);
    EXPECT(CustomBattleHud_StepInput(DPAD_LEFT, 0));
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->focusSlot, 1u);
    EXPECT(CustomBattleHud_StepInput(L_BUTTON, 0));
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->activePage, CUSTOM_MGBA_BATTLE_HUD_PAGE_FIELD);

    // Switch back to Detail page before dismissing via rising-edge ZL (remembers page within battle).
    EXPECT(CustomBattleHud_StepInput(R_BUTTON, 0));
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->activePage, CUSTOM_MGBA_BATTLE_HUD_PAGE_DETAIL);
    EXPECT(!CustomBattleHud_StepInput(0, CUSTOM_MGBA_VKEY_ZL));
    EXPECT(!CustomBattleHud_IsOpen());
    EXPECT_EQ(CustomMgbaExt_GetLastPacket()->screenId, CUSTOM_MGBA_CMD_HIDE);

    // Re-open on Player Right retains last viewed page; dismiss via B button; Reset clears page to 0.
    CustomBattleHud_Open(B_BATTLER_2, 0);
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->focusSlot, 1u);
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->activePage, CUSTOM_MGBA_BATTLE_HUD_PAGE_DETAIL);
    EXPECT(!CustomBattleHud_StepInput(B_BUTTON, 0));
    EXPECT(!CustomBattleHud_IsOpen());
    EXPECT_EQ(CustomMgbaExt_GetLastPacket()->screenId, CUSTOM_MGBA_CMD_HIDE);

    // Action-select [L] shortcut opens directly on Page 1 (Detail) and dismisses cleanly on B.
    CustomBattleHud_Reset();
    CustomBattleHud_OpenOnPage(B_BATTLER_0, 0, CUSTOM_MGBA_BATTLE_HUD_PAGE_DETAIL);
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->activePage, CUSTOM_MGBA_BATTLE_HUD_PAGE_DETAIL);
    EXPECT(!CustomBattleHud_StepInput(B_BUTTON, 0));
    EXPECT(!CustomBattleHud_IsOpen());

    CustomBattleHud_Reset();
    CustomBattleHud_Open(B_BATTLER_0, 0);
    EXPECT_EQ(CustomMgbaExt_GetLastBattleHudPacket()->activePage, CUSTOM_MGBA_BATTLE_HUD_PAGE_FIELD);
    EXPECT(!CustomBattleHud_StepInput(B_BUTTON, 0));

    EndBattleHudFixture();
}

TEST("CustomBattleHud: Public move matchups and isolated opponent observed history")
{
    static const enum Move sP0Moves[4] = { MOVE_CLOSE_COMBAT, MOVE_FREEZE_DRY, MOVE_EARTHQUAKE, MOVE_PROTECT };
    static const enum Move sO0Moves[4] = { MOVE_JUDGMENT, MOVE_RECOVER, MOVE_EXTREME_SPEED, MOVE_PROTECT };
    static const enum Move sO1Moves[4] = { MOVE_SCALD, MOVE_DRAGON_PULSE, MOVE_PROTECT, MOVE_NONE };
    struct CustomMgbaBattleHudPacket pkt;

    BeginBattleHudFixture(TRUE);
    SeedBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_KORAIDON, 176, 176, ABILITY_ORICHALCUM_PULSE, ITEM_NONE, TYPE_FIRE, sP0Moves);
    SeedBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_INCINEROAR, 202, 202, ABILITY_INTIMIDATE, ITEM_NONE, TYPE_GRASS, sP0Moves);
    /* Opponent 0: Arceus-Fairy (TYPE_DISPLAY_HIDDEN -> matchup MUST be NONE, never leaking Fairy resistance) */
    SeedBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_ARCEUS_FAIRY, 227, 227, ABILITY_MULTITYPE, ITEM_PIXIE_PLATE, TYPE_FAIRY, sO0Moves);
    /* Opponent 1: Swampert (Water/Ground -> Freeze-Dry 4x, Close Combat 1x, Earthquake 1x, Protect NONE) */
    SeedBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_SWAMPERT, 207, 207, ABILITY_TORRENT, ITEM_LEFTOVERS, TYPE_WATER, sO1Moves);

    /* Before any public observation, opponent known moves & ability MUST be 0. */
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.playerMovePower[0][0], 120u);
    EXPECT_EQ(pkt.playerMoveCategory[0][0], DAMAGE_CATEGORY_PHYSICAL);
    EXPECT_EQ(pkt.playerMovePower[0][1], 70u);
    EXPECT_EQ(pkt.playerMoveCategory[0][1], DAMAGE_CATEGORY_SPECIAL);
    EXPECT_EQ(pkt.playerMoveCategory[0][3], DAMAGE_CATEGORY_STATUS);

    /* Low nibble = vs Opponent 0 (Arceus hidden -> NONE), High nibble = vs Opponent 1 (Swampert). */
    EXPECT_EQ(pkt.playerMoveEffVsOpp[0][0] & 0x0Fu, CUSTOM_MGBA_EFF_NONE);
    EXPECT_EQ((pkt.playerMoveEffVsOpp[0][0] >> 4) & 0x0Fu, CUSTOM_MGBA_EFF_NEUTRAL);
    EXPECT_EQ(pkt.playerMoveEffVsOpp[0][1] & 0x0Fu, CUSTOM_MGBA_EFF_NONE);
    EXPECT_EQ((pkt.playerMoveEffVsOpp[0][1] >> 4) & 0x0Fu, CUSTOM_MGBA_EFF_QUAD); /* Freeze-Dry 4x vs Water/Ground */
    EXPECT_EQ(pkt.playerMoveEffVsOpp[0][3], 0u); /* Status move -> NONE vs both */

    EXPECT_EQ(pkt.oppKnownAbility[0], ABILITY_NONE);
    EXPECT_EQ(pkt.oppKnownAbility[1], ABILITY_NONE);
    EXPECT_EQ(pkt.oppKnownMoves[1][0], MOVE_NONE);

    /* Record public observation for Opponent 1 (Swampert): Torrent + Scald + Protect. */
    CustomBattleHud_RecordPublicAbility(B_BATTLER_3, ABILITY_TORRENT);
    CustomBattleHud_RecordPublicMove(B_BATTLER_3, MOVE_SCALD);
    CustomBattleHud_RecordPublicMove(B_BATTLER_3, MOVE_SCALD); /* Duplicate must not consume slot 1 */
    CustomBattleHud_RecordPublicMove(B_BATTLER_3, MOVE_PROTECT);

    /* Simulate switch-out/in (active slot cleared) — party ledger must retain observed ability & moves! */
    CustomBattleHud_ClearActiveAbility(B_BATTLER_3);
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.oppKnownAbility[1], ABILITY_TORRENT);
    EXPECT_EQ(pkt.oppKnownMoves[1][0], MOVE_SCALD);
    EXPECT_EQ(pkt.oppKnownMoveTypes[1][0], TYPE_WATER);
    EXPECT_EQ(pkt.oppKnownMoves[1][1], MOVE_PROTECT);
    EXPECT_EQ(pkt.oppKnownMoves[1][2], MOVE_NONE);

    /* Disguising Opponent 1 with Illusion must immediately hide observed memory and block new leaks. */
    gBattleStruct->illusion[B_BATTLER_3].state = ILLUSION_ON;
    gBattleStruct->illusion[B_BATTLER_3].mon = &gParties[B_TRAINER_OPPONENT_A][0];
    CustomBattleHud_RecordPublicMove(B_BATTLER_3, MOVE_DRAGON_PULSE);
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.oppKnownAbility[1], ABILITY_NONE);
    EXPECT_EQ(pkt.oppKnownMoves[1][0], MOVE_NONE);

    EndBattleHudFixture();
}

TEST("CustomBattleHud: HPT6 live Doubles opponent HP% badges follow visibility and START toggle")
{
    static const enum Move sMoves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomMgbaBattleLivePacket live;
    struct BattleSpriteData savedSpriteData;
    struct BattleSpriteData *prevSpriteDataPtr;
    struct BattleSpriteInfo testBattlerData[MAX_BATTLERS_COUNT];
    bool8 prevInBattle = gMain.inBattle;
    MainCallback prevCb2 = gMain.callback2;
    bool8 prevDoingAnim = gDoingBattleAnim;
    u8 prevFadeActive = gPaletteFade.active;
    u8 prevHbIds[MAX_BATTLERS_COUNT];
    struct Sprite prevSprites[2];

    BeginBattleHudFixture(TRUE);
    prevSpriteDataPtr = gBattleSpritesDataPtr;
    memset(&savedSpriteData, 0, sizeof(savedSpriteData));
    memset(testBattlerData, 0, sizeof(testBattlerData));
    savedSpriteData.battlerData = testBattlerData;
    gBattleSpritesDataPtr = &savedSpriteData;
    memcpy(prevHbIds, gHealthboxSpriteIds, sizeof(prevHbIds));
    prevSprites[0] = gSprites[10];
    prevSprites[1] = gSprites[11];

    SeedBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_KORAIDON, 176, 176, ABILITY_ORICHALCUM_PULSE, ITEM_NONE, TYPE_FIRE, sMoves);
    SeedBattleMon(B_BATTLER_2, B_TRAINER_PLAYER, 1, SPECIES_INCINEROAR, 202, 202, ABILITY_INTIMIDATE, ITEM_NONE, TYPE_GRASS, sMoves);
    SeedBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_ARCEUS_FAIRY, 113, 227, ABILITY_MULTITYPE, ITEM_PIXIE_PLATE, TYPE_FAIRY, sMoves);
    SeedBattleMon(B_BATTLER_3, B_TRAINER_OPPONENT_A, 1, SPECIES_FLUTTER_MANE, 1, 131, ABILITY_PROTOSYNTHESIS, ITEM_FOCUS_SASH, TYPE_FAIRY, sMoves);

    gMain.inBattle = TRUE;
    gMain.callback2 = BattleMainCB2;
    gDoingBattleAnim = FALSE;
    gPaletteFade.active = FALSE;
    gHealthboxSpriteIds[B_BATTLER_1] = 10;
    gHealthboxSpriteIds[B_BATTLER_3] = 11;
    memset(&gSprites[10], 0, sizeof(gSprites[10]));
    memset(&gSprites[11], 0, sizeof(gSprites[11]));
    gSprites[10].inUse = TRUE;
    gSprites[10].x = 44;
    gSprites[10].y = 19;
    gSprites[10].callback = SpriteCallbackDummy;
    gSprites[11].inUse = TRUE;
    gSprites[11].x = 32;
    gSprites[11].y = 44;
    gSprites[11].callback = SpriteCallbackDummy;

    /* Settled Doubles battle: both opponent % badges visible with exact coords & clamped %. */
    CustomBattleHud_BuildLivePacket(&live);
    EXPECT_EQ(live.magic, CUSTOM_MGBA_EXT_BATTLE_LIVE_MAGIC);
    EXPECT_EQ(live.active, 1u);
    EXPECT_EQ(live.isDoubles, 1u);
    EXPECT_EQ(live.oppBadges[0].visible, 1u);
    EXPECT_EQ(live.oppBadges[0].hpPercent, 49u);
    EXPECT_EQ(live.oppBadges[0].gbaX, 44);
    EXPECT_EQ(live.oppBadges[0].gbaY, 19);
    EXPECT_EQ(live.oppBadges[1].visible, 1u);
    EXPECT_EQ(live.oppBadges[1].hpPercent, 1u);
    EXPECT_EQ(live.oppBadges[1].gbaX, 32);
    EXPECT_EQ(live.oppBadges[1].gbaY, 44);

    /* Pressing START native HP% toggle (hpNumbersNoBars) hides the corresponding live badge. */
    testBattlerData[B_BATTLER_1].hpNumbersNoBars = 1;
    CustomBattleHud_BuildLivePacket(&live);
    EXPECT_EQ(live.oppBadges[0].visible, 0u);
    EXPECT_EQ(live.oppBadges[1].visible, 1u);
    testBattlerData[B_BATTLER_1].hpNumbersNoBars = 0;

    /* Move animation or palette fade hides all live badges cleanly. */
    gDoingBattleAnim = TRUE;
    CustomBattleHud_BuildLivePacket(&live);
    EXPECT_EQ(live.active, 0u);
    gDoingBattleAnim = FALSE;

    /* Singles battle disables HPT6 live badges because native B_HP_PERCENTAGE_DISPLAY renders below bar. */
    gBattleTypeFlags &= ~BATTLE_TYPE_DOUBLE;
    CustomBattleHud_BuildLivePacket(&live);
    EXPECT_EQ(live.active, 0u);
    EXPECT_EQ(live.isDoubles, 0u);

    gSprites[10] = prevSprites[0];
    gSprites[11] = prevSprites[1];
    memcpy(gHealthboxSpriteIds, prevHbIds, sizeof(prevHbIds));
    gBattleSpritesDataPtr = prevSpriteDataPtr;
    gMain.inBattle = prevInBattle;
    gMain.callback2 = prevCb2;
    gDoingBattleAnim = prevDoingAnim;
    gPaletteFade.active = prevFadeActive;
    EndBattleHudFixture();
}

TEST("CustomBattleHud: Inverse Battle flag inverts public move effectiveness badges cleanly")
{
    static const enum Move sP0Moves[4] = { MOVE_FLAMETHROWER, MOVE_SURF, MOVE_HYPER_VOICE, MOVE_EARTHQUAKE };
    static const enum Move sO0Moves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };

    BeginBattleHudFixture(FALSE);
    FlagClear(B_FLAG_INVERSE_BATTLE);

    /* Player Koraidon attacking Opponent Pelipper (Water/Flying) and Gengar (Ghost/Poison). */
    SeedBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_KORAIDON, 176, 176, ABILITY_ORICHALCUM_PULSE, ITEM_NONE, TYPE_FIRE, sP0Moves);
    SeedBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_PELIPPER, 135, 135, ABILITY_DRIZZLE, ITEM_NONE, TYPE_WATER, sO0Moves);

    /* Normal Battle vs Water/Flying: Fire 0.5x, Ground IMMUNE, Freeze-Dry 4x. */
    EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(B_BATTLER_0, B_BATTLER_1, MOVE_FLAMETHROWER, TYPE_FIRE, FALSE), CUSTOM_MGBA_EFF_HALF);
    EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(B_BATTLER_0, B_BATTLER_1, MOVE_EARTHQUAKE, TYPE_GROUND, FALSE), CUSTOM_MGBA_EFF_IMMUNE);
    EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(B_BATTLER_0, B_BATTLER_1, MOVE_FREEZE_DRY, TYPE_ICE, FALSE), CUSTOM_MGBA_EFF_QUAD);

    /* Inverse Battle vs Water/Flying: Fire 2x (Water resists Fire -> inverted 2x), Ground 2x (Flying immunity inverted & grounded!), Freeze-Dry stays 2x vs Water & 0.5x vs Flying = 1x! */
    FlagSet(B_FLAG_INVERSE_BATTLE);
    EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(B_BATTLER_0, B_BATTLER_1, MOVE_FLAMETHROWER, TYPE_FIRE, FALSE), CUSTOM_MGBA_EFF_SUPER);
    EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(B_BATTLER_0, B_BATTLER_1, MOVE_EARTHQUAKE, TYPE_GROUND, FALSE), CUSTOM_MGBA_EFF_SUPER);
    EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(B_BATTLER_0, B_BATTLER_1, MOVE_FREEZE_DRY, TYPE_ICE, FALSE), CUSTOM_MGBA_EFF_NEUTRAL);

    /* Inverse Battle vs Ghost (Dusknoir): Normal hits for 2x instead of IMMUNE. */
    SeedBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_DUSKNOIR, 150, 150, ABILITY_PRESSURE, ITEM_NONE, TYPE_GHOST, sO0Moves);
    EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(B_BATTLER_0, B_BATTLER_1, MOVE_HYPER_VOICE, TYPE_NORMAL, FALSE), CUSTOM_MGBA_EFF_SUPER);

    /* Clearing B_FLAG_INVERSE_BATTLE restores Normal -> Ghost immunity. */
    FlagClear(B_FLAG_INVERSE_BATTLE);
    EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(B_BATTLER_0, B_BATTLER_1, MOVE_HYPER_VOICE, TYPE_NORMAL, FALSE), CUSTOM_MGBA_EFF_IMMUNE);

    EndBattleHudFixture();
}

#if CUSTOM_BALANCE
TEST("CustomBattleHud HPT5 syncs balanceModeMask for OFF, 0x0F, and 0x1F")
{
    static const enum Move sMoves[4] = { MOVE_PROTECT, MOVE_NONE, MOVE_NONE, MOVE_NONE };
    struct CustomSaveData savedCustom = gSaveBlock3Ptr->custom;
    struct CustomMgbaBattleHudPacket pkt;

    BeginBattleHudFixture(FALSE);
    CustomSave_InitDefaults();
    SeedBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_KORAIDON, 176, 176, ABILITY_ORICHALCUM_PULSE, ITEM_NONE, TYPE_FIRE, sMoves);
    SeedBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_PELIPPER, 135, 135, ABILITY_DRIZZLE, ITEM_NONE, TYPE_WATER, sMoves);

    CustomBalance_SetBalanceModeEnabled(FALSE);
    CustomBalance_SetBonusMovesEnabled(FALSE);
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, CUSTOM_BALANCE_MODE_MASK_CHAMPIONS);

    CustomBalance_SetChampionsModeEnabled(FALSE);
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0u);

    CustomBalance_SetBalanceModeEnabled(TRUE);
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x0Fu);

    CustomBalance_SetBonusMovesEnabled(TRUE);
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.balanceModeMask, 0x1Fu);

    gSaveBlock3Ptr->custom = savedCustom;
    EndBattleHudFixture();
}
#endif // CUSTOM_BALANCE

#if CUSTOM_COLOSSEUM
TEST("CustomBattleHud HPT5 Open Team Sheet exposes opponent item, ability, 4 moves, Tera, and Plate type while redacting raw HP")
{
    static const enum Move sP0Moves[4] = { MOVE_EARTHQUAKE, MOVE_FLAMETHROWER, MOVE_PROTECT, MOVE_NONE };
    static const enum Move sO0Moves[4] = { MOVE_JUDGMENT, MOVE_RECOVER, MOVE_PROTECT, MOVE_ICE_BEAM };
    struct CustomMgbaBattleHudPacket pkt;

    BeginBattleHudFixture(FALSE);
    CustomSave_InitDefaults();
    CustomColosseum_AbortRun();
    SeedBattleMon(B_BATTLER_0, B_TRAINER_PLAYER, 0, SPECIES_GARCHOMP, 183, 183, ABILITY_ROUGH_SKIN, ITEM_LEFTOVERS, TYPE_GROUND, sP0Moves);
    SeedBattleMon(B_BATTLER_1, B_TRAINER_OPPONENT_A, 0, SPECIES_ARCEUS_FIRE, 227, 227, ABILITY_MULTITYPE, ITEM_FLAME_PLATE, TYPE_FAIRY, sO0Moves);
    gBattleMons[B_BATTLER_1].types[0] = TYPE_FIRE;
    gBattleMons[B_BATTLER_1].types[1] = TYPE_FIRE;

    /* 1. CLOSED sheet (Sunset allows Tera): opponent item, ability, moves, Tera, and Arceus Plate type remain hidden. */
    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 4u,
        CUSTOM_COLOSSEUM_SHEET_CLOSED, CUSTOM_COLOSSEUM_MATCH_BO1, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_BeginBattleContext();
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.battlers[2].hp, 0u);
    EXPECT_EQ(pkt.battlers[2].maxHp, 0u);
    EXPECT_EQ(pkt.battlers[2].heldItem, ITEM_NONE);
    EXPECT_EQ(pkt.battlers[2].teraType, TYPE_NONE);
    EXPECT_EQ(pkt.battlers[2].typeDisplayPolicy, TYPE_DISPLAY_HIDDEN);
    EXPECT_EQ(pkt.oppKnownAbility[0], ABILITY_NONE);
    EXPECT_EQ(pkt.oppKnownMoves[0][0], MOVE_NONE);
    CustomColosseum_EndBattleContext();
    CustomColosseum_AbortRun();

    /* 2. OPEN sheet (Sunset allows Tera): opponent item, ability, all 4 moves, Tera, and Fire Plate type are public from Turn 1, while raw HP stays 0. */
    EXPECT_EQ(CustomColosseum_StartRunWithRules(
        CUSTOM_COLOSSEUM_SUNSET, CUSTOM_COLOSSEUM_FORMAT_SINGLES, CUSTOM_COLOSSEUM_RANK_STANDARD,
        CUSTOM_COLOSSEUM_ENTRY_RENTAL, 0, 4u,
        CUSTOM_COLOSSEUM_SHEET_OPEN, CUSTOM_COLOSSEUM_MATCH_LEADER_BO3, NULL), CUSTOM_COLOSSEUM_OK);
    CustomColosseum_BeginBattleContext();
    CustomBattleHud_BuildPacket(&pkt);
    EXPECT_EQ(pkt.battlers[2].hp, 0u);
    EXPECT_EQ(pkt.battlers[2].maxHp, 0u);
    EXPECT_EQ(pkt.battlers[2].heldItem, ITEM_FLAME_PLATE);
    EXPECT_EQ(pkt.battlers[2].teraType, TYPE_FAIRY);
    EXPECT_EQ(pkt.battlers[2].typeDisplayPolicy, TYPE_DISPLAY_PUBLIC);
    EXPECT_EQ(pkt.battlers[2].type1, TYPE_FIRE);
    EXPECT_EQ(pkt.oppKnownAbility[0], ABILITY_MULTITYPE);
    EXPECT_EQ(pkt.oppKnownMoves[0][0], MOVE_JUDGMENT);
    EXPECT_EQ(pkt.oppKnownMoves[0][2], MOVE_PROTECT);
    EXPECT_EQ(CustomBattleHud_GetPublicObservedAbility(B_BATTLER_1), ABILITY_MULTITYPE);
    CustomColosseum_EndBattleContext();
    CustomColosseum_AbortRun();

    EndBattleHudFixture();
}
#endif // CUSTOM_COLOSSEUM

#endif // CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
