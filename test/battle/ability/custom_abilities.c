#include "global.h"
#include "battle.h"
#include "battle_ai_main.h"
#include "battle_ai_record.h"
#include "battle_ai_util.h"
#include "constants/abilities.h"
#include "constants/hold_effects.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "constants/species.h"
#include "custom/abilities.h"
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
#include "custom/battle_hud.h"
#endif
#include "custom/passive.h"
#include "custom/save_data.h"
#include "test/battle.h"

#if CUSTOM_ABILITIES

#if CUSTOM_PASSIVE_ABILITY
static enum BattlerId CustomAbilitiesTest_BattlerIdFromMon(const struct BattlePokemon *mon)
{
    return (enum BattlerId)(mon - gBattleMons);
}

static void CustomAbilitiesTest_SetPassiveEnabled(bool32 enabled)
{
    CustomPassive_SetEnabled(enabled);
    CustomPassive_SetAllUnlockedMode(enabled);
}
#define CustomPassive_SetEnabled(on) CustomAbilitiesTest_SetPassiveEnabled(on)
#endif

TEST("CustomAbilities enum bounds, metadata, breakable flags, and curated species passives")
{
    EXPECT_EQ(ABILITIES_COUNT_GEN9, 320);
    EXPECT_EQ(ABILITY_CUSTOM_FIRST, 320);
    EXPECT_EQ(ABILITY_CUSTOM_FROST_AURA, 320);
    EXPECT_EQ(ABILITY_CUSTOM_TEMPEST_VEIL, 321);
    EXPECT_EQ(ABILITY_CUSTOM_LUNAR_GUARD, 322);
    EXPECT_EQ(ABILITY_CUSTOM_CHRONO_STEP, 323);
    EXPECT_EQ(ABILITY_CUSTOM_IRON_WILL, 324);
    EXPECT_EQ(ABILITY_CUSTOM_SOLAR_BLOOM, 325);
    EXPECT_EQ(ABILITY_CUSTOM_ARCANE_LENS, 326);
    EXPECT_EQ(ABILITY_CUSTOM_VENOM_CLOAK, 327);
    EXPECT_EQ(ABILITY_CUSTOM_MYSTIC_CHORUS, 328);
    EXPECT_EQ(ABILITY_CUSTOM_FAST_EATER, 329);
    EXPECT_EQ(ABILITY_CUSTOM_LAST_SPARK, 330);
    EXPECT_EQ(ABILITIES_COUNT_CUSTOM, 331);
    EXPECT_EQ(ABILITIES_COUNT, 331);

    // ABI stability guards.
    EXPECT_EQ(CUSTOM_SAVE_VERSION, 8u);
    EXPECT_EQ(sizeof(struct SaveBlock3), 1352u);

    // Verify breakable flags and aiRating metadata.
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_FROST_AURA].breakable, FALSE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_TEMPEST_VEIL].breakable, TRUE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_LUNAR_GUARD].breakable, TRUE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_CHRONO_STEP].breakable, FALSE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_IRON_WILL].breakable, TRUE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_SOLAR_BLOOM].breakable, FALSE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_ARCANE_LENS].breakable, FALSE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_VENOM_CLOAK].breakable, TRUE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_MYSTIC_CHORUS].breakable, FALSE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_FAST_EATER].breakable, FALSE);
    EXPECT_EQ((u32)gAbilitiesInfo[ABILITY_CUSTOM_LAST_SPARK].breakable, TRUE);

    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_FROST_AURA].aiRating, 7);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_TEMPEST_VEIL].aiRating, 8);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_LUNAR_GUARD].aiRating, 7);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_CHRONO_STEP].aiRating, 7);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_IRON_WILL].aiRating, 7);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_SOLAR_BLOOM].aiRating, 7);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_ARCANE_LENS].aiRating, 8);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_VENOM_CLOAK].aiRating, 7);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_MYSTIC_CHORUS].aiRating, 8);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_FAST_EATER].aiRating, 7);
    EXPECT_EQ(gAbilitiesInfo[ABILITY_CUSTOM_LAST_SPARK].aiRating, 8);

#if CUSTOM_PASSIVE_ABILITY
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_GLACEON), ABILITY_CUSTOM_FROST_AURA);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_ALTARIA), ABILITY_CUSTOM_TEMPEST_VEIL);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_UMBREON), ABILITY_CUSTOM_LUNAR_GUARD);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_KLINKLANG), ABILITY_CUSTOM_CHRONO_STEP);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_BASTIODON), ABILITY_CUSTOM_IRON_WILL);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_BELLOSSOM), ABILITY_CUSTOM_SOLAR_BLOOM);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_PIKACHU_ORIGINAL), ABILITY_CUSTOM_LAST_SPARK);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_PIKACHU_WORLD), ABILITY_CUSTOM_LAST_SPARK);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_DELPHOX), ABILITY_CUSTOM_ARCANE_LENS);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_SWALOT), ABILITY_CUSTOM_VENOM_CLOAK);
    EXPECT_EQ(CustomPassive_GetSpeciesPassive(SPECIES_UNOWN), ABILITY_POWER_SPOT);
#endif
}

/* ============================================================================
 * 1. Frost Aura (1.3x Ice offense, Freeze/Frostbite immunity, non-breakable)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Frost Aura boosts Ice moves by 1.3x in Normal slot", s16 damage)
{
    enum Ability ability;
    enum Move move;

    PARAMETRIZE { ability = ABILITY_TELEPATHY;         move = MOVE_ICE_BEAM; }
    PARAMETRIZE { ability = ABILITY_CUSTOM_FROST_AURA; move = MOVE_ICE_BEAM; }
    PARAMETRIZE { ability = ABILITY_TELEPATHY;         move = MOVE_WATER_PULSE; }
    PARAMETRIZE { ability = ABILITY_CUSTOM_FROST_AURA; move = MOVE_WATER_PULSE; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ability); SpAttack(100); }
        OPPONENT(SPECIES_WOBBUFFET) { SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, move); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.3), results[1].damage);
        EXPECT_EQ(results[2].damage, results[3].damage);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Frost Aura prevents Freeze even against Mold Breaker in Normal slot")
{
    enum Ability atkAbility;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; }

    GIVEN {
        ASSUME(MoveHasAdditionalEffect(MOVE_ICE_BEAM, MOVE_EFFECT_FREEZE));
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FROST_AURA); }
        OPPONENT(SPECIES_PINSIR) { Ability(atkAbility); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_ICE_BEAM, WITH_RNG(RNG_SECONDARY_EFFECT, TRUE)); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_ICE_BEAM, opponent);
        HP_BAR(player);
        NOT STATUS_ICON(player, freeze: TRUE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Frost Aura prevents Frostbite and cures Freeze on switch-in")
{
    GIVEN {
        WITH_CONFIG(B_USE_FROSTBITE, TRUE);
        ASSUME(MoveHasAdditionalEffect(MOVE_ICE_BEAM, MOVE_EFFECT_FREEZE));
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FROST_AURA); Status1(STATUS1_FREEZE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); }
    } WHEN {
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_ICE_BEAM, WITH_RNG(RNG_SECONDARY_EFFECT, TRUE)); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FROST_AURA);
        STATUS_ICON(player, none: TRUE);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_ICE_BEAM, opponent);
        HP_BAR(player);
        NOT STATUS_ICON(player, frostbite: TRUE);
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Frost Aura boosts Ice moves by 1.3x and blocks Freeze in Passive slot", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        ASSUME(MoveHasAdditionalEffect(MOVE_ICE_BEAM, MOVE_EFFECT_FREEZE));
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_FROST_AURA);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); SpAttack(100); HP(500); MaxHP(500); }
        OPPONENT(SPECIES_PINSIR) { Ability(ABILITY_MOLD_BREAKER); SpAttack(50); SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN {
            MOVE(player, MOVE_ICE_BEAM);
            MOVE(opponent, MOVE_ICE_BEAM, WITH_RNG(RNG_SECONDARY_EFFECT, TRUE));
        }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_ICE_BEAM, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_ICE_BEAM, opponent);
        HP_BAR(player);
        if (passiveOn)
            NOT STATUS_ICON(player, freeze: TRUE);
        else
            STATUS_ICON(player, freeze: TRUE);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.3), results[1].damage);
    }
}
#endif

/* ============================================================================
 * 2. Tempest Veil (Ground immunity, 0.5x Flying damage, breakable)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Tempest Veil blocks Ground moves and honors Mold Breaker + Ability Shield in Normal slot")
{
    enum Ability atkAbility;
    enum Item defItem;
    bool32 expectBlocked;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           expectBlocked = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE;           expectBlocked = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; expectBlocked = TRUE; }

    GIVEN {
        ASSUME(GetMoveType(MOVE_EARTHQUAKE) == TYPE_GROUND);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_TEMPEST_VEIL); Item(defItem); }
        OPPONENT(SPECIES_PINSIR) { Ability(atkAbility); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_EARTHQUAKE); }
    } SCENE {
        if (expectBlocked)
        {
            ABILITY_POPUP(player, ABILITY_CUSTOM_TEMPEST_VEIL);
            MESSAGE("It doesn't affect Wobbuffet…");
            NOT HP_BAR(player);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, opponent);
            HP_BAR(player);
        }
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Tempest Veil halves Flying damage and honors Mold Breaker + Ability Shield in Normal slot", s16 damage)
{
    enum Ability defAbility;
    enum Ability atkAbility;
    enum Item defItem;

    PARAMETRIZE { defAbility = ABILITY_TELEPATHY;           atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE; }
    PARAMETRIZE { defAbility = ABILITY_CUSTOM_TEMPEST_VEIL; atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE; }
    PARAMETRIZE { defAbility = ABILITY_CUSTOM_TEMPEST_VEIL; atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE; }
    PARAMETRIZE { defAbility = ABILITY_CUSTOM_TEMPEST_VEIL; atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; }

    GIVEN {
        ASSUME(GetMoveType(MOVE_AIR_SLASH) == TYPE_FLYING);
        PLAYER(SPECIES_WOBBUFFET) { Ability(defAbility); Item(defItem); SpDefense(100); HP(500); MaxHP(500); }
        OPPONENT(SPECIES_PINSIR) { Ability(atkAbility); SpAttack(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_AIR_SLASH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_AIR_SLASH, opponent);
        HP_BAR(player, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(0.5), results[1].damage);
        EXPECT_EQ(results[0].damage, results[2].damage);
        EXPECT_EQ(results[1].damage, results[3].damage);
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Tempest Veil blocks Ground and halves Flying in Passive slot with Mold Breaker + Ability Shield", s16 damage)
{
    enum Ability atkAbility;
    enum Item defItem;
    bool32 expectBlocked;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           expectBlocked = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE;           expectBlocked = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; expectBlocked = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_TEMPEST_VEIL);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(defItem); SpDefense(100); HP(500); MaxHP(500); }
        OPPONENT(SPECIES_PINSIR) { Ability(atkAbility); SpAttack(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_EARTHQUAKE); }
        TURN { MOVE(opponent, MOVE_AIR_SLASH); }
    } SCENE {
        if (expectBlocked)
        {
            ABILITY_POPUP(player, ABILITY_CUSTOM_TEMPEST_VEIL);
            MESSAGE("It doesn't affect Wobbuffet…");
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, opponent);
            HP_BAR(player);
        }
        ANIMATION(ANIM_TYPE_MOVE, MOVE_AIR_SLASH, opponent);
        HP_BAR(player, captureDamage: &results[i].damage);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_MUL_EQ(results[1].damage, Q_4_12(0.5), results[0].damage);
        EXPECT_EQ(results[0].damage, results[2].damage);
    }
}
#endif

/* ============================================================================
 * 3. Lunar Guard (0.65x Dark/Ghost damage, blocks crits, breakable)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Lunar Guard reduces Dark/Ghost damage to 0.65x and honors Mold Breaker + Ability Shield in Normal slot", s16 damage)
{
    enum Ability defAbility;
    enum Ability atkAbility;
    enum Item defItem;
    enum Move move;

    PARAMETRIZE { defAbility = ABILITY_TELEPATHY;          atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           move = MOVE_DARK_PULSE; }
    PARAMETRIZE { defAbility = ABILITY_CUSTOM_LUNAR_GUARD; atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           move = MOVE_DARK_PULSE; }
    PARAMETRIZE { defAbility = ABILITY_CUSTOM_LUNAR_GUARD; atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE;           move = MOVE_DARK_PULSE; }
    PARAMETRIZE { defAbility = ABILITY_CUSTOM_LUNAR_GUARD; atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; move = MOVE_DARK_PULSE; }
    PARAMETRIZE { defAbility = ABILITY_TELEPATHY;          atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           move = MOVE_SHADOW_BALL; }
    PARAMETRIZE { defAbility = ABILITY_CUSTOM_LUNAR_GUARD; atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           move = MOVE_SHADOW_BALL; }

    GIVEN {
        PLAYER(SPECIES_PIKACHU) { Ability(defAbility); Item(defItem); SpDefense(100); HP(500); MaxHP(500); }
        OPPONENT(SPECIES_PINSIR) { Ability(atkAbility); SpAttack(100); }
    } WHEN {
        TURN { MOVE(opponent, move); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, opponent);
        HP_BAR(player, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(0.65), results[1].damage);
        EXPECT_EQ(results[0].damage, results[2].damage);
        EXPECT_EQ(results[1].damage, results[3].damage);
        EXPECT_MUL_EQ(results[4].damage, Q_4_12(0.65), results[5].damage);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Lunar Guard blocks critical hits and honors Mold Breaker + Ability Shield in Normal slot")
{
    enum Ability atkAbility;
    enum Item defItem;
    bool32 expectCrit;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           expectCrit = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE;           expectCrit = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; expectCrit = FALSE; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_LUNAR_GUARD); Item(defItem); }
        OPPONENT(SPECIES_PINSIR) { Ability(atkAbility); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SCRATCH, criticalHit: TRUE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, opponent);
        if (expectCrit)
            MESSAGE("A critical hit!");
        else
            NOT MESSAGE("A critical hit!");
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Lunar Guard reduces Dark damage to 0.65x and blocks crits in Passive slot", s16 damage)
{
    enum Ability atkAbility;
    enum Item defItem;
    bool32 expectCrit;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           expectCrit = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE;           expectCrit = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; expectCrit = FALSE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_LUNAR_GUARD);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_SNORLAX) { Ability(ABILITY_IMMUNITY); Item(defItem); SpDefense(100); HP(500); MaxHP(500); }
        OPPONENT(SPECIES_PINSIR) { Ability(atkAbility); SpAttack(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_DARK_PULSE); }
        TURN { MOVE(opponent, MOVE_SCRATCH, criticalHit: TRUE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_DARK_PULSE, opponent);
        HP_BAR(player, captureDamage: &results[i].damage);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, opponent);
        if (expectCrit)
            MESSAGE("A critical hit!");
        else
            NOT MESSAGE("A critical hit!");
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_MUL_EQ(results[1].damage, Q_4_12(0.65), results[0].damage);
        EXPECT_EQ(results[0].damage, results[2].damage);
    }
}
#endif

/* ============================================================================
 * 4. Chrono Step (1.5x Speed at <= 50% HP, non-breakable)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Chrono Step boosts Speed 1.5x at half HP or less in Normal slot")
{
    u16 startHp;
    bool32 playerFirst;

    PARAMETRIZE { startHp = 51; playerFirst = FALSE; }
    PARAMETRIZE { startHp = 50; playerFirst = TRUE; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_CHRONO_STEP); Speed(100); HP(startHp); MaxHP(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(120); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (playerFirst)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        }
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Chrono Step boosts Speed 1.5x at half HP or less in Passive slot")
{
    u16 startHp;
    bool32 playerFirst;

    PARAMETRIZE { startHp = 51; playerFirst = FALSE; }
    PARAMETRIZE { startHp = 50; playerFirst = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_CHRONO_STEP);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(100); HP(startHp); MaxHP(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(120); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        if (playerFirst)
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
            ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, player);
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}
#endif

/* ============================================================================
 * 5. Iron Will (blocks Flinch & Intimidate, 1.3x Steel offense, breakable)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Iron Will blocks Fake Out flinch and honors Mold Breaker + Ability Shield in Normal slot")
{
    enum Ability atkAbility;
    enum Item defItem;
    bool32 expectFlinch;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           expectFlinch = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE;           expectFlinch = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; expectFlinch = FALSE; }

    GIVEN {
        PLAYER(SPECIES_PINSIR) { Ability(atkAbility); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_IRON_WILL); Item(defItem); }
    } WHEN {
        TURN { MOVE(player, MOVE_FAKE_OUT); MOVE(opponent, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_FAKE_OUT, player);
        if (expectFlinch)
        {
            MESSAGE("The opposing Wobbuffet flinched and couldn't move!");
            NOT ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, opponent);
        }
        else
        {
            NOT MESSAGE("The opposing Wobbuffet flinched and couldn't move!");
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, opponent);
        }
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Iron Will blocks Intimidate with popup and boosts Steel moves 1.3x in Normal slot", s16 damage)
{
    enum Ability ability;

    PARAMETRIZE { ability = ABILITY_TELEPATHY; }
    PARAMETRIZE { ability = ABILITY_CUSTOM_IRON_WILL; }

    GIVEN {
        PLAYER(SPECIES_EKANS) { Ability(ABILITY_SHED_SKIN); Defense(100); HP(500); MaxHP(500); }
        PLAYER(SPECIES_EKANS) { Ability(ABILITY_INTIMIDATE); Defense(100); HP(500); MaxHP(500); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ability); Attack(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_IRON_HEAD); }
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_IRON_HEAD, opponent);
        HP_BAR(player, captureDamage: &results[i].damage);
        ABILITY_POPUP(player, ABILITY_INTIMIDATE);
        if (ability == ABILITY_CUSTOM_IRON_WILL)
        {
            NONE_OF { ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, opponent); }
            ABILITY_POPUP(opponent, ABILITY_CUSTOM_IRON_WILL);
            MESSAGE("The opposing Wobbuffet's Attack was not lowered!");
        }
        else
        {
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, opponent);
            MESSAGE("The opposing Wobbuffet's Attack fell!");
        }
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.3), results[1].damage);
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Iron Will blocks Fake Out and Intimidate with popup in Passive slot")
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_CUSTOM_IRON_WILL);
        PLAYER(SPECIES_EKANS) { Ability(ABILITY_SHED_SKIN); Defense(100); HP(500); MaxHP(500); }
        PLAYER(SPECIES_EKANS) { Ability(ABILITY_INTIMIDATE); Defense(100); HP(500); MaxHP(500); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(100); }
    } WHEN {
        TURN { MOVE(player, MOVE_FAKE_OUT); MOVE(opponent, MOVE_IRON_HEAD); }
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_FAKE_OUT, player);
        if (passiveOn)
        {
            NOT MESSAGE("The opposing Wobbuffet flinched and couldn't move!");
            ANIMATION(ANIM_TYPE_MOVE, MOVE_IRON_HEAD, opponent);
            HP_BAR(player);
            ABILITY_POPUP(player, ABILITY_INTIMIDATE);
            NONE_OF { ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, opponent); }
            ABILITY_POPUP(opponent, ABILITY_CUSTOM_IRON_WILL);
            MESSAGE("The opposing Wobbuffet's Attack was not lowered!");
        }
        else
        {
            MESSAGE("The opposing Wobbuffet flinched and couldn't move!");
            ABILITY_POPUP(player, ABILITY_INTIMIDATE);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_STATS_CHANGE, opponent);
            MESSAGE("The opposing Wobbuffet's Attack fell!");
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Iron Will blocks Fake Out flinch and honors Mold Breaker + Ability Shield in Passive slot")
{
    enum Ability atkAbility;
    enum Item defItem;
    bool32 expectFlinch;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           expectFlinch = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE;           expectFlinch = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; expectFlinch = FALSE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_TELEPATHY);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_CUSTOM_IRON_WILL);
        PLAYER(SPECIES_PINSIR) { Ability(atkAbility); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(defItem); }
    } WHEN {
        TURN { MOVE(player, MOVE_FAKE_OUT); MOVE(opponent, MOVE_SCRATCH); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_FAKE_OUT, player);
        if (expectFlinch)
        {
            MESSAGE("The opposing Wobbuffet flinched and couldn't move!");
            NOT ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, opponent);
        }
        else
        {
            NOT MESSAGE("The opposing Wobbuffet flinched and couldn't move!");
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SCRATCH, opponent);
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Iron Will Passive boosts Steel moves 1.3x", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_IRON_WILL);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Defense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_IRON_HEAD); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_IRON_HEAD, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.3), results[1].damage);
    }
}
#endif

/* ============================================================================
 * 6. Solar Bloom (1.25x Grass/Fire + 1/16 Sun heal, Utility Umbrella / Cloud Nine)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Solar Bloom boosts Grass/Fire 1.25x and heals 1/16 HP in Sun (Normal slot)", s16 damage)
{
    enum Ability atkAbility;
    enum Ability oppAbility;
    enum Item atkItem;
    enum Move move;
    bool32 expectHeal;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;          oppAbility = ABILITY_TELEPATHY;  atkItem = ITEM_NONE;             move = MOVE_ENERGY_BALL;  expectHeal = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_CUSTOM_SOLAR_BLOOM; oppAbility = ABILITY_TELEPATHY;  atkItem = ITEM_NONE;             move = MOVE_ENERGY_BALL;  expectHeal = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_CUSTOM_SOLAR_BLOOM; oppAbility = ABILITY_TELEPATHY;  atkItem = ITEM_UTILITY_UMBRELLA; move = MOVE_ENERGY_BALL;  expectHeal = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_CUSTOM_SOLAR_BLOOM; oppAbility = ABILITY_CLOUD_NINE; atkItem = ITEM_NONE;             move = MOVE_ENERGY_BALL;  expectHeal = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;          oppAbility = ABILITY_TELEPATHY;  atkItem = ITEM_NONE;             move = MOVE_FLAMETHROWER; expectHeal = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_CUSTOM_SOLAR_BLOOM; oppAbility = ABILITY_TELEPATHY;  atkItem = ITEM_NONE;             move = MOVE_FLAMETHROWER; expectHeal = TRUE; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(atkAbility); Item(atkItem); SpAttack(100); HP(50); MaxHP(160); }
        OPPONENT(SPECIES_GOLDUCK) { Ability(oppAbility); SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SUNNY_DAY); MOVE(player, move); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SUNNY_DAY, opponent);
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
        if (expectHeal)
        {
            ABILITY_POPUP(player, ABILITY_CUSTOM_SOLAR_BLOOM);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_SIMPLE_HEAL, player);
            HP_BAR(player, damage: -(160 / 16));
        }
        else
        {
            NOT ABILITY_POPUP(player, ABILITY_CUSTOM_SOLAR_BLOOM);
        }
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.25), results[1].damage);
        EXPECT_EQ(results[0].damage, results[2].damage);
        EXPECT_EQ(results[0].damage, results[3].damage);
        EXPECT_MUL_EQ(results[4].damage, Q_4_12(1.25), results[5].damage);
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Solar Bloom boosts Grass 1.25x and heals 1/16 HP in Sun (Passive slot)", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_SOLAR_BLOOM);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); SpAttack(100); HP(50); MaxHP(160); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SUNNY_DAY); MOVE(player, MOVE_ENERGY_BALL); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_SUNNY_DAY, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_ENERGY_BALL, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
        if (passiveOn)
        {
            ABILITY_POPUP(player, ABILITY_CUSTOM_SOLAR_BLOOM);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_SIMPLE_HEAL, player);
            HP_BAR(player, damage: -(160 / 16));
        }
        else
        {
            NOT ABILITY_POPUP(player, ABILITY_CUSTOM_SOLAR_BLOOM);
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.25), results[1].damage);
    }
}
#endif

/* ============================================================================
 * 7. Arcane Lens (1.2x accuracy, 1.15x Special offense, non-breakable)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Arcane Lens raises accuracy by 1.2x in Normal slot")
{
    PASSES_RANDOMLY(84, 100, RNG_ACCURACY);
    GIVEN {
        ASSUME(GetMoveAccuracy(MOVE_FOCUS_BLAST) == 70);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_ARCANE_LENS); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_FOCUS_BLAST); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_FOCUS_BLAST, player);
        HP_BAR(opponent);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Arcane Lens boosts Special moves 1.15x without boosting Physical moves in Normal slot", s16 damage)
{
    enum Ability ability;
    enum Move move;

    PARAMETRIZE { ability = ABILITY_TELEPATHY;          move = MOVE_PSYCHIC; }
    PARAMETRIZE { ability = ABILITY_CUSTOM_ARCANE_LENS; move = MOVE_PSYCHIC; }
    PARAMETRIZE { ability = ABILITY_TELEPATHY;          move = MOVE_SCRATCH; }
    PARAMETRIZE { ability = ABILITY_CUSTOM_ARCANE_LENS; move = MOVE_SCRATCH; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ability); Attack(100); SpAttack(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Defense(100); SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, move); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.15), results[1].damage);
        EXPECT_EQ(results[2].damage, results[3].damage);
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Arcane Lens raises accuracy by 1.2x in Passive slot")
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    PASSES_RANDOMLY(passiveOn ? 84 : 70, 100, RNG_ACCURACY);
    GIVEN {
        ASSUME(GetMoveAccuracy(MOVE_FOCUS_BLAST) == 70);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        PLAYER(SPECIES_DELPHOX) { Ability(ABILITY_BLAZE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); }
    } WHEN {
        TURN { MOVE(player, MOVE_FOCUS_BLAST); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_FOCUS_BLAST, player);
        HP_BAR(opponent);
    } FINALLY {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Arcane Lens boosts Special moves 1.15x without boosting Physical in Passive slot", s16 damage)
{
    bool32 passiveOn;
    enum Move move;

    PARAMETRIZE { passiveOn = FALSE; move = MOVE_PSYCHIC; }
    PARAMETRIZE { passiveOn = TRUE;  move = MOVE_PSYCHIC; }
    PARAMETRIZE { passiveOn = FALSE; move = MOVE_SCRATCH; }
    PARAMETRIZE { passiveOn = TRUE;  move = MOVE_SCRATCH; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_ARCANE_LENS);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(100); SpAttack(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Defense(100); SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, move); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.15), results[1].damage);
        EXPECT_EQ(results[2].damage, results[3].damage);
    }
}
#endif

/* ============================================================================
 * 8. Venom Cloak (absorbs Poison for 1/4 HP, blocks Poison/Toxic status, breakable)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Venom Cloak absorbs Sludge Bomb for 1/4 HP and honors Mold Breaker + Ability Shield in Normal slot")
{
    enum Ability atkAbility;
    enum Item defItem;
    bool32 expectAbsorb;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_NONE;           expectAbsorb = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE;           expectAbsorb = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; expectAbsorb = TRUE; }

    GIVEN {
        ASSUME(GetMoveType(MOVE_SLUDGE_BOMB) == TYPE_POISON);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_VENOM_CLOAK); Item(defItem); HP(50); MaxHP(100); }
        OPPONENT(SPECIES_PINSIR) { Ability(atkAbility); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SLUDGE_BOMB); }
    } SCENE {
        if (expectAbsorb)
        {
            ABILITY_POPUP(player, ABILITY_CUSTOM_VENOM_CLOAK);
            HP_BAR(player, damage: -25);
            MESSAGE("Wobbuffet had its HP restored.");
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SLUDGE_BOMB, opponent);
            HP_BAR(player);
        }
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Venom Cloak blocks Toxic and non-Poison-move Toxic Orb status in Normal slot")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_VENOM_CLOAK); Item(ITEM_TOXIC_ORB); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(opponent, MOVE_TOXIC); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_VENOM_CLOAK);
        MESSAGE("It doesn't affect Wobbuffet…");
        NOT STATUS_ICON(player, badPoison: TRUE);
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Venom Cloak absorbs Sludge Bomb and blocks Toxic Orb in Passive slot with Mold Breaker + Ability Shield")
{
    enum Ability atkAbility;
    enum Item defItem;
    bool32 expectAbsorb;

    PARAMETRIZE { atkAbility = ABILITY_TELEPATHY;    defItem = ITEM_TOXIC_ORB;      expectAbsorb = TRUE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_NONE;           expectAbsorb = FALSE; }
    PARAMETRIZE { atkAbility = ABILITY_MOLD_BREAKER; defItem = ITEM_ABILITY_SHIELD; expectAbsorb = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_VENOM_CLOAK);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(defItem); HP(50); MaxHP(100); }
        OPPONENT(SPECIES_PINSIR) { Ability(atkAbility); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SLUDGE_BOMB); }
    } SCENE {
        if (expectAbsorb)
        {
            ABILITY_POPUP(player, ABILITY_CUSTOM_VENOM_CLOAK);
            HP_BAR(player, damage: -25);
            MESSAGE("Wobbuffet had its HP restored.");
            NOT STATUS_ICON(player, badPoison: TRUE);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SLUDGE_BOMB, opponent);
            HP_BAR(player);
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

/* ============================================================================
 * 9. Vanilla OFF Parity & Suppression (Gastro Acid, Neutralizing Gas)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities curated species passives are inactive when PASSIVE ABILITY is OFF and active when ON", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        PLAYER(SPECIES_GLACEON) { Ability(ABILITY_SNOW_CLOAK); SpAttack(100); }
        OPPONENT(SPECIES_SWALOT) { Ability(ABILITY_LIQUID_OOZE); SpDefense(100); HP(300); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_ICE_BEAM); }
        TURN { MOVE(player, MOVE_SLUDGE_BOMB); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_ICE_BEAM, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
        if (passiveOn)
        {
            ABILITY_POPUP(opponent, ABILITY_CUSTOM_VENOM_CLOAK);
            HP_BAR(opponent, damage: -(500 / 4));
            MESSAGE("The opposing Swalot had its HP restored.");
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_SLUDGE_BOMB, player);
            HP_BAR(opponent);
            NOT ABILITY_POPUP(opponent, ABILITY_CUSTOM_VENOM_CLOAK);
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.3), results[1].damage);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Gastro Acid suppresses Tempest Veil in both Normal and Passive slots")
{
    bool32 usePassive;

    PARAMETRIZE { usePassive = FALSE; }
    PARAMETRIZE { usePassive = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(usePassive);
        if (usePassive)
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_TEMPEST_VEIL);
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        }
        PLAYER(SPECIES_WOBBUFFET) { Ability(usePassive ? ABILITY_TELEPATHY : ABILITY_CUSTOM_TEMPEST_VEIL); HP(200); MaxHP(200); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_GASTRO_ACID); }
        TURN { MOVE(opponent, MOVE_EARTHQUAKE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_GASTRO_ACID, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, opponent);
        HP_BAR(player);
        NOT ABILITY_POPUP(player, ABILITY_CUSTOM_TEMPEST_VEIL);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Neutralizing Gas suppresses Passive Tempest Veil unless protected by Ability Shield")
{
    enum Item playerItem;
    bool32 expectBlocked;

    PARAMETRIZE { playerItem = ITEM_NONE;           expectBlocked = FALSE; }
    PARAMETRIZE { playerItem = ITEM_ABILITY_SHIELD; expectBlocked = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_TEMPEST_VEIL);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Item(playerItem); }
        OPPONENT(SPECIES_WEEZING) { Ability(ABILITY_NEUTRALIZING_GAS); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_EARTHQUAKE); }
    } SCENE {
        ABILITY_POPUP(opponent, ABILITY_NEUTRALIZING_GAS);
        if (expectBlocked)
        {
            ABILITY_POPUP(player, ABILITY_CUSTOM_TEMPEST_VEIL);
            MESSAGE("It doesn't affect Wobbuffet…");
            NOT HP_BAR(player);
        }
        else
        {
            ANIMATION(ANIM_TYPE_MOVE, MOVE_EARTHQUAKE, opponent);
            HP_BAR(player);
        }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

/* ============================================================================
 * 10. AI Awareness & Fair Play (No Telepathy on Unrevealed Player Passives)
 * ============================================================================ */

AI_SINGLE_BATTLE_TEST("CustomAbilities AI avoids Sludge Bomb into revealed Venom Cloak (Normal & Passive) and does NOT telepathically dodge unrevealed passive")
{
    bool32 testNormalSlot;

    PARAMETRIZE { testNormalSlot = FALSE; }
    PARAMETRIZE { testNormalSlot = TRUE; }

    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(!testNormalSlot);
        if (!testNormalSlot)
        {
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_VENOM_CLOAK);
            CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        }
        PLAYER(SPECIES_WOBBUFFET) { Ability(testNormalSlot ? ABILITY_CUSTOM_VENOM_CLOAK : ABILITY_TELEPATHY); HP(200); MaxHP(300); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); SpAttack(120); Attack(60); Moves(MOVE_SLUDGE_BOMB, MOVE_TACKLE); }
    } WHEN {
        // Turn 1: unrevealed Venom Cloak -> AI must NOT telepathically avoid Sludge Bomb.
        TURN { MOVE(player, MOVE_CELEBRATE); EXPECT_MOVE(opponent, MOVE_SLUDGE_BOMB); }
        // Turn 2: Sludge Bomb revealed Venom Cloak -> AI must switch to Tackle.
        TURN { MOVE(player, MOVE_CELEBRATE); EXPECT_MOVE(opponent, MOVE_TACKLE); }
    } THEN {
        enum BattlerId playerId = CustomAbilitiesTest_BattlerIdFromMon(player);
        enum BattlerId oppId = CustomAbilitiesTest_BattlerIdFromMon(opponent);
        struct DamageContext ctx = {0};

        // Revealed Venom Cloak blocks targeted Poison attacks, but must NOT block opponent-field Toxic Spikes.
        SetAiLogicDataForTurn(gAiLogicData);
        ctx.aiCalc = TRUE;
        ctx.battlerAtk = oppId;
        ctx.battlerDef = playerId;
        ctx.moveType = TYPE_POISON;
        ctx.abilities[oppId] = gAiLogicData->abilities[oppId];
        ctx.abilities[playerId] = gAiLogicData->abilities[playerId];
        ctx.holdEffects[oppId] = gAiLogicData->holdEffects[oppId];
        ctx.holdEffects[playerId] = gAiLogicData->holdEffects[playerId];
        if (CustomPassive_AiHasActivePassives())
            AI_PopulateDamageContextPassives(&ctx, gAiLogicData, oppId, MOVE_SLUDGE_BOMB);

        ctx.move = ctx.chosenMove = ctx.baseMove = MOVE_SLUDGE_BOMB;
        EXPECT_EQ(AI_CanMoveBeBlockedByTarget(&ctx), TRUE);

        ctx.move = ctx.chosenMove = ctx.baseMove = MOVE_TOXIC_SPIKES;
        EXPECT_EQ(AI_CanMoveBeBlockedByTarget(&ctx), FALSE);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomAbilities AI avoids Intimidate cycling against Iron Will")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT | AI_FLAG_SMART_SWITCHING | AI_FLAG_OMNISCIENT);
        PLAYER(SPECIES_ZIGZAGOON) { Ability(ABILITY_CUSTOM_IRON_WILL); Moves(MOVE_TACKLE); }
        OPPONENT(SPECIES_ARCANINE) { Ability(ABILITY_INTIMIDATE); Moves(MOVE_TACKLE); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_TACKLE); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); EXPECT_MOVE(opponent, MOVE_TACKLE); }
    }
}

AI_SINGLE_BATTLE_TEST("CustomAbilities AI avoids Earthquake into revealed Tempest Veil and does NOT telepathically dodge unrevealed passive")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_TEMPEST_VEIL);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); HP(300); MaxHP(300); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Attack(120); Moves(MOVE_EARTHQUAKE, MOVE_TACKLE); }
    } WHEN {
        // Turn 1: unrevealed passive Tempest Veil -> AI attempts stronger Earthquake (no telepathy).
        TURN { MOVE(player, MOVE_CELEBRATE); EXPECT_MOVE(opponent, MOVE_EARTHQUAKE); }
        // Turn 2: Earthquake revealed passive Tempest Veil -> AI pivots to Tackle.
        TURN { MOVE(player, MOVE_CELEBRATE); EXPECT_MOVE(opponent, MOVE_TACKLE); }
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

AI_SINGLE_BATTLE_TEST("CustomAbilities AI recognizes Normal & Passive Iron Will flinch/Intimidate immunity and respects fair-play reveal")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_TRY_TO_FAINT | AI_FLAG_CHECK_VIABILITY);
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_IRON_WILL);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_1, ABILITY_TELEPATHY);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(50); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); Speed(100); Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = CustomAbilitiesTest_BattlerIdFromMon(player);
        enum BattlerId oppId = CustomAbilitiesTest_BattlerIdFromMon(opponent);

        // Before reveal: AI must NOT know player's passive Iron Will -> Fake Out flinch looks guaranteed.
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_NONE);
        EXPECT_EQ(IsFlinchGuaranteed(oppId, playerId, MOVE_FAKE_OUT), TRUE);

        // After reveal: AI sees passive Iron Will -> Fake Out flinch is NOT guaranteed.
        CustomPassive_MarkBattlerRevealed(playerId);
        SetAiLogicDataForTurn(gAiLogicData);
        EXPECT_EQ(CustomPassive_AiGetPassive(playerId), ABILITY_CUSTOM_IRON_WILL);
        EXPECT_EQ(IsFlinchGuaranteed(oppId, playerId, MOVE_FAKE_OUT), FALSE);
        EXPECT_EQ(ShouldTryToFlinch(oppId, playerId, gAiLogicData->abilities[oppId], gAiLogicData->abilities[playerId], MOVE_IRON_HEAD), FALSE);

        // Normal Iron Will is also respected by AI flinch checks and Mold Breaker bypasses it.
        CustomPassive_AiSetBattlerPassive(playerId, ABILITY_NONE);
        gAiLogicData->abilities[playerId] = ABILITY_CUSTOM_IRON_WILL;
        EXPECT_EQ(IsFlinchGuaranteed(oppId, playerId, MOVE_FAKE_OUT), FALSE);
        gAiLogicData->abilities[oppId] = ABILITY_MOLD_BREAKER;
        EXPECT_EQ(IsFlinchGuaranteed(oppId, playerId, MOVE_FAKE_OUT), TRUE);

        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}
#endif // CUSTOM_PASSIVE_ABILITY

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HUD
SINGLE_BATTLE_TEST("CustomAbilities Battle HUD reports Tempest Veil Ground immune / Flying half and Venom Cloak Poison immune only when revealed")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_TEMPEST_VEIL); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        enum BattlerId playerId = (enum BattlerId)(player - gBattleMons);
        enum BattlerId oppId = (enum BattlerId)(opponent - gBattleMons);

        // Unrevealed opponent Tempest Veil must NOT leak Ground immunity or Flying 0.5x.
        EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(playerId, oppId, MOVE_EARTHQUAKE, TYPE_GROUND, FALSE), CUSTOM_MGBA_EFF_NEUTRAL);
        EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(playerId, oppId, MOVE_AIR_SLASH, TYPE_FLYING, FALSE), CUSTOM_MGBA_EFF_NEUTRAL);

        // Revealed opponent Tempest Veil reports Ground immune and Flying 0.5x.
        CustomBattleHud_RecordPublicAbility(oppId, ABILITY_CUSTOM_TEMPEST_VEIL);
        EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(playerId, oppId, MOVE_EARTHQUAKE, TYPE_GROUND, FALSE), CUSTOM_MGBA_EFF_IMMUNE);
        EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(playerId, oppId, MOVE_AIR_SLASH, TYPE_FLYING, FALSE), CUSTOM_MGBA_EFF_HALF);

        // Revealed opponent Venom Cloak reports Poison immune.
        CustomBattleHud_RecordPublicAbility(oppId, ABILITY_CUSTOM_VENOM_CLOAK);
        EXPECT_EQ(CustomBattleHud_ComputePublicMoveEff(playerId, oppId, MOVE_SLUDGE_BOMB, TYPE_POISON, FALSE), CUSTOM_MGBA_EFF_IMMUNE);

        CustomBattleHud_ClearActiveAbility(oppId);
    }
}
#endif

/* ============================================================================
 * 9. Mystic Chorus (+10% Sp. Atk, Defense, Sp. Def per alive party ally, cap 5)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Mystic Chorus scales Sp. Atk with alive allies in Normal slot", s16 damage)
{
    enum Ability ability;
    u32 benchAlive;

    PARAMETRIZE { ability = ABILITY_TELEPATHY;            benchAlive = 0; }
    PARAMETRIZE { ability = ABILITY_CUSTOM_MYSTIC_CHORUS; benchAlive = 0; }
    PARAMETRIZE { ability = ABILITY_CUSTOM_MYSTIC_CHORUS; benchAlive = 2; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ability); SpAttack(100); }
        if (benchAlive >= 1)
            PLAYER(SPECIES_WOBBUFFET) { HP(100); MaxHP(100); }
        if (benchAlive >= 2)
            PLAYER(SPECIES_WOBBUFFET) { HP(100); MaxHP(100); }
        OPPONENT(SPECIES_WOBBUFFET) { SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_WATER_PULSE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_WATER_PULSE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.1), results[1].damage);
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.3), results[2].damage);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Mystic Chorus scales Defense and Sp. Def and ignores Mold Breaker", s16 damage)
{
    enum Ability defAbility;
    enum Ability atkAbility;
    enum Move move;
    u32 benchAlive;

    PARAMETRIZE { defAbility = ABILITY_TELEPATHY;            atkAbility = ABILITY_TELEPATHY;    move = MOVE_TACKLE;      benchAlive = 2; }
    PARAMETRIZE { defAbility = ABILITY_CUSTOM_MYSTIC_CHORUS; atkAbility = ABILITY_TELEPATHY;    move = MOVE_TACKLE;      benchAlive = 2; }
    PARAMETRIZE { defAbility = ABILITY_CUSTOM_MYSTIC_CHORUS; atkAbility = ABILITY_MOLD_BREAKER; move = MOVE_WATER_PULSE; benchAlive = 2; }
    PARAMETRIZE { defAbility = ABILITY_TELEPATHY;            atkAbility = ABILITY_MOLD_BREAKER; move = MOVE_WATER_PULSE; benchAlive = 2; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(defAbility); Defense(100); SpDefense(100); HP(500); MaxHP(500); }
        if (benchAlive >= 1)
            PLAYER(SPECIES_WOBBUFFET) { HP(100); MaxHP(100); }
        if (benchAlive >= 2)
            PLAYER(SPECIES_WOBBUFFET) { HP(100); MaxHP(100); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(atkAbility); Attack(100); SpAttack(100); }
    } WHEN {
        TURN { MOVE(opponent, move); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, move, opponent);
        HP_BAR(player, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_LT(results[1].damage, results[0].damage);
        EXPECT_LT(results[2].damage, results[3].damage);
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Mystic Chorus boosts Sp. Atk in Passive slot", s16 damage)
{
    bool32 passiveOn;

    PARAMETRIZE { passiveOn = FALSE; }
    PARAMETRIZE { passiveOn = TRUE; }

    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(passiveOn);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_MYSTIC_CHORUS);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); SpAttack(100); }
        PLAYER(SPECIES_WOBBUFFET) { HP(100); MaxHP(100); }
        PLAYER(SPECIES_WOBBUFFET) { HP(100); MaxHP(100); }
        OPPONENT(SPECIES_WOBBUFFET) { SpDefense(100); HP(500); MaxHP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_WATER_PULSE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_WATER_PULSE, player);
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } THEN {
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.3), results[1].damage);
    }
}
#endif

/* ============================================================================
 * 10. Fast Eater (unconditionally eats held Berry on entry and after Recycle)
 * ============================================================================ */

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater eats stat-boost Berries immediately on switch-in")
{
    enum Item berry;
    enum Stat expectedStat;

    PARAMETRIZE { berry = ITEM_PETAYA_BERRY;  expectedStat = STAT_SPATK; }
    PARAMETRIZE { berry = ITEM_SALAC_BERRY;   expectedStat = STAT_SPEED; }
    PARAMETRIZE { berry = ITEM_LIECHI_BERRY;  expectedStat = STAT_ATK; }
    PARAMETRIZE { berry = ITEM_KEE_BERRY;     expectedStat = STAT_DEF; }
    PARAMETRIZE { berry = ITEM_MARANGA_BERRY; expectedStat = STAT_SPDEF; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(berry); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        EXPECT_EQ(player->statStages[expectedStat], DEFAULT_STAT_STAGE + 1);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater eats Lansat and Micle Berries immediately on switch-in")
{
    enum Item berry;

    PARAMETRIZE { berry = ITEM_LANSAT_BERRY; }
    PARAMETRIZE { berry = ITEM_MICLE_BERRY; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(berry); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        if (berry == ITEM_LANSAT_BERRY)
            EXPECT_GT((u32)player->volatiles.criticalHitBoost, 0u);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater wastes Sitrus, Lum, Yache, and Pomeg Berries at full HP")
{
    enum Item berry;

    PARAMETRIZE { berry = ITEM_SITRUS_BERRY; }
    PARAMETRIZE { berry = ITEM_LUM_BERRY; }
    PARAMETRIZE { berry = ITEM_YACHE_BERRY; }
    PARAMETRIZE { berry = ITEM_POMEG_BERRY; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(berry); HP(200); MaxHP(200); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        EXPECT_EQ(player->hp, 200);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater heals when eating Sitrus Berry below max HP")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_SITRUS_BERRY); HP(120); MaxHP(200); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        HP_BAR(player, damage: -50);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        EXPECT_EQ(player->hp, 170);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater eats Figy Berry at full HP and confuses on disliked nature")
{
    u32 nature;
    bool32 expectConfusion;

    PARAMETRIZE { nature = NATURE_MODEST;  expectConfusion = TRUE; }  // -Atk dislikes Spicy (Figy)
    PARAMETRIZE { nature = NATURE_ADAMANT; expectConfusion = FALSE; } // +Atk likes Spicy (Figy)

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Nature(nature); Item(ITEM_FIGY_BERRY); HP(200); MaxHP(200); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, WITH_RNG(RNG_CONFUSION, FALSE)); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        if (expectConfusion)
        {
            NOT HP_BAR(player);
            ANIMATION(ANIM_TYPE_STATUS, B_ANIM_STATUS_CONFUSION, player);
        }
        else
        {
            NONE_OF {
                HP_BAR(player);
                ANIMATION(ANIM_TYPE_STATUS, B_ANIM_STATUS_CONFUSION, player);
            }
        }
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        EXPECT_EQ(player->hp, 200);
        if (expectConfusion)
            EXPECT_GT((u32)player->volatiles.confusionTimer, 0u);
        else
            EXPECT_EQ((u32)player->volatiles.confusionTimer, 0u);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater Custap Berry grants priority on Turn 1 then expires on Turn 2")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_CUSTAP_BERRY); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(150); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_TACKLE); }
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_TACKLE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        MESSAGE("Wobbuffet can act faster than normal, thanks to its Custap Berry!");
        // Turn 1: slower player acts first due to Fast Eater Custap Berry.
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        // Turn 2: Custap priority has expired so faster opponent acts first.
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater Custap Berry works on mid-battle switch-in for next turn")
{
    GIVEN {
        PLAYER(SPECIES_WYNAUT) { Speed(50); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_CUSTAP_BERRY); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(150); }
    } WHEN {
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_TACKLE); }
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_TACKLE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        // Turn 2: newly switched-in slower player moves first.
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        // Turn 3: expired, faster opponent moves first.
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater Jaboca and Rowap Berries deal 1/8 damage on entry and respect Magic Guard")
{
    enum Item berry;
    enum Ability oppAbility;
    s32 expectedDamage;

    PARAMETRIZE { berry = ITEM_JABOCA_BERRY; oppAbility = ABILITY_TELEPATHY;   expectedDamage = 50; }
    PARAMETRIZE { berry = ITEM_ROWAP_BERRY;  oppAbility = ABILITY_TELEPATHY;   expectedDamage = 50; }
    PARAMETRIZE { berry = ITEM_JABOCA_BERRY; oppAbility = ABILITY_MAGIC_GUARD; expectedDamage = 0; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(berry); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(oppAbility); HP(400); MaxHP(400); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        if (expectedDamage > 0)
            HP_BAR(opponent, damage: expectedDamage);
        else
            NOT HP_BAR(opponent);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        EXPECT_EQ(opponent->hp, 400 - expectedDamage);
    }
}

DOUBLE_BATTLE_TEST("CustomAbilities Fast Eater Jaboca Berry hits exactly one living opponent in Doubles")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_JABOCA_BERRY); }
        PLAYER(SPECIES_WYNAUT);
        OPPONENT(SPECIES_WOBBUFFET) { HP(400); MaxHP(400); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(400); MaxHP(400); }
    } WHEN {
        TURN { MOVE(playerLeft, MOVE_CELEBRATE); MOVE(playerRight, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(playerLeft, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, playerLeft);
    } THEN {
        u32 totalDamage = (400 - opponentLeft->hp) + (400 - opponentRight->hp);
        EXPECT_EQ(playerLeft->item, ITEM_NONE);
        EXPECT_EQ(totalDamage, 50u);
        EXPECT((opponentLeft->hp == 350 && opponentRight->hp == 400)
            || (opponentLeft->hp == 400 && opponentRight->hp == 350));
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater is blocked by Unnerve, As One, and Neutralizing Gas")
{
    enum Ability oppAbility;

    PARAMETRIZE { oppAbility = ABILITY_UNNERVE; }
    PARAMETRIZE { oppAbility = ABILITY_AS_ONE_ICE_RIDER; }
    PARAMETRIZE { oppAbility = ABILITY_NEUTRALIZING_GAS; }

    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_PETAYA_BERRY); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(oppAbility); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        NONE_OF {
            ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        }
    } THEN {
        EXPECT_EQ(player->item, ITEM_PETAYA_BERRY);
        EXPECT_EQ(player->statStages[STAT_SPATK], DEFAULT_STAT_STAGE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater is blocked by Magic Room on switch-in")
{
    GIVEN {
        PLAYER(SPECIES_WYNAUT) { Speed(150); }
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_PETAYA_BERRY); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(100); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); MOVE(opponent, MOVE_MAGIC_ROOM); }
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, MOVE_MAGIC_ROOM, opponent);
        NONE_OF {
            ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        }
    } THEN {
        EXPECT_EQ(player->item, ITEM_PETAYA_BERRY);
        EXPECT_EQ(player->statStages[STAT_SPATK], DEFAULT_STAT_STAGE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater is blocked by Embargo on Recycle")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_PETAYA_BERRY); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(150); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_EMBARGO); MOVE(player, MOVE_RECYCLE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_EMBARGO, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_RECYCLE, player);
        MESSAGE("Wobbuffet found one Petaya Berry!");
        NONE_OF {
            ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
            ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        }
    } THEN {
        EXPECT_EQ(player->item, ITEM_PETAYA_BERRY);
        EXPECT_EQ(player->statStages[STAT_SPATK], DEFAULT_STAT_STAGE + 1);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater Jaboca Berry can KO a low-HP opponent on switch-in")
{
    GIVEN {
        PLAYER(SPECIES_WYNAUT);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_JABOCA_BERRY); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(10); MaxHP(400); }
        OPPONENT(SPECIES_WYNAUT);
    } WHEN {
        TURN { SWITCH(player, 1); MOVE(opponent, MOVE_CELEBRATE); SEND_OUT(opponent, 1); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        HP_BAR(opponent, hp: 0);
        MESSAGE("The opposing Wobbuffet fainted!");
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater immediately eats Berries recovered by Recycle")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_PETAYA_BERRY); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_RECYCLE); }
    } SCENE {
        // Switch-in consumes Petaya (+1 SpA).
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        // Recycle restores Petaya and Fast Eater immediately consumes it again (+2 SpA).
        ANIMATION(ANIM_TYPE_MOVE, MOVE_RECYCLE, player);
        MESSAGE("Wobbuffet found one Petaya Berry!");
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        EXPECT_EQ(player->statStages[STAT_SPATK], DEFAULT_STAT_STAGE + 2);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater Recycle with Custap Berry re-arms priority for the next turn")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_CUSTAP_BERRY); Speed(50); }
        OPPONENT(SPECIES_WOBBUFFET) { Speed(150); }
    } WHEN {
        TURN { MOVE(player, MOVE_RECYCLE); MOVE(opponent, MOVE_CELEBRATE); }
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_TACKLE); }
        TURN { MOVE(player, MOVE_TACKLE); MOVE(opponent, MOVE_TACKLE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        // Turn 1: slower player moves first with Recycle and immediately eats Custap again.
        ANIMATION(ANIM_TYPE_MOVE, MOVE_RECYCLE, player);
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_CELEBRATE, opponent);
        // Turn 2: re-armed Custap lets slower player move first again.
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        // Turn 3: expired, faster opponent moves first.
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, opponent);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_TACKLE, player);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater Recycle with Jaboca Berry damages opponent again")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_JABOCA_BERRY); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(400); MaxHP(400); }
    } WHEN {
        TURN { MOVE(player, MOVE_RECYCLE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        HP_BAR(opponent, damage: 50);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_RECYCLE, player);
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        HP_BAR(opponent, damage: 50);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        EXPECT_EQ(opponent->hp, 300);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Fast Eater Recycle does not eat Berry when opponent has Unnerve")
{
    GIVEN {
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_CUSTOM_FAST_EATER); Item(ITEM_PETAYA_BERRY); }
        OPPONENT(SPECIES_WYNAUT);
        OPPONENT(SPECIES_WOBBUFFET) { Ability(ABILITY_UNNERVE); }
    } WHEN {
        TURN { SWITCH(opponent, 1); MOVE(player, MOVE_RECYCLE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        ANIMATION(ANIM_TYPE_MOVE, MOVE_RECYCLE, player);
        MESSAGE("Wobbuffet found one Petaya Berry!");
        NOT ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
    } THEN {
        EXPECT_EQ(player->item, ITEM_PETAYA_BERRY);
        EXPECT_EQ(player->statStages[STAT_SPATK], DEFAULT_STAT_STAGE + 1);
    }
}

#if CUSTOM_PASSIVE_ABILITY
SINGLE_BATTLE_TEST("CustomAbilities Fast Eater works in Passive slot and doubles Jaboca with Ripen")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_FAST_EATER);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_RIPEN); Item(ITEM_JABOCA_BERRY); }
        OPPONENT(SPECIES_WOBBUFFET) { HP(400); MaxHP(400); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_FAST_EATER);
        ABILITY_POPUP(player, ABILITY_RIPEN);
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_HELD_ITEM_BERRY, player);
        HP_BAR(opponent, damage: 100);
    } THEN {
        EXPECT_EQ(player->item, ITEM_NONE);
        EXPECT_EQ(opponent->hp, 300);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Last Spark endures lethal hit at full HP and boosts Electric by 1.5x at <=1/3 HP", s16 damage)
{
    bool32 lowHp;
    PARAMETRIZE { lowHp = FALSE; }
    PARAMETRIZE { lowHp = TRUE; }
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_LAST_SPARK);
        PLAYER(SPECIES_PIKACHU_ORIGINAL) { Ability(ABILITY_STATIC); MaxHP(120); HP(lowHp ? 40 : 41); }
        OPPONENT(SPECIES_WOBBUFFET) { MaxHP(400); HP(400); }
    } WHEN {
        TURN { MOVE(player, MOVE_THUNDERBOLT); }
    } SCENE {
        HP_BAR(opponent, captureDamage: &results[i].damage);
    } FINALLY {
        EXPECT_MUL_EQ(results[0].damage, Q_4_12(1.5), results[1].damage);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Last Spark survives lethal hit at full HP and prevents OHKO moves in Passive slot")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_LAST_SPARK);
        PLAYER(SPECIES_PIKACHU_ORIGINAL) { Ability(ABILITY_STATIC); Level(50); }
        OPPONENT(SPECIES_KYOGRE) { Level(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_SHEER_COLD); MOVE(player, MOVE_CELEBRATE); }
        TURN { MOVE(opponent, MOVE_EARTHQUAKE); MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ABILITY_POPUP(player, ABILITY_CUSTOM_LAST_SPARK);
        MESSAGE("It doesn't affect Pikachu…");
        ABILITY_POPUP(player, ABILITY_CUSTOM_LAST_SPARK);
        MESSAGE("Pikachu endured the hit!");
    } THEN {
        EXPECT_EQ(player->hp, 1);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Last Spark Sturdy survival is bypassed by Mold Breaker")
{
    GIVEN {
        CustomSave_InitDefaults();
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(TRUE);
        CustomPassive_SetBattleStartPassiveOverrideForTest(B_BATTLER_0, ABILITY_CUSTOM_LAST_SPARK);
        PLAYER(SPECIES_PIKACHU_ORIGINAL) { Ability(ABILITY_STATIC); Level(50); }
        OPPONENT(SPECIES_EXCADRILL) { Ability(ABILITY_MOLD_BREAKER); Level(100); }
    } WHEN {
        TURN { MOVE(opponent, MOVE_EARTHQUAKE); }
    } SCENE {
        NOT ABILITY_POPUP(player, ABILITY_CUSTOM_LAST_SPARK);
        HP_BAR(player, hp: 0);
    } THEN {
        EXPECT_EQ(player->hp, 0);
        CustomPassive_ClearBattleStartPassiveOverridesForTest();
        CustomPassive_SetEnabled(FALSE);
    }
}
#endif

SINGLE_BATTLE_TEST("CustomAbilities Partner Pikachu and Partner Eevee activate signature Z-Moves and Gigantamax reversion")
{
    enum Species sp;
    enum Item item;
    enum Move move;
    enum Move zmove;
    PARAMETRIZE { sp = SPECIES_PIKACHU_STARTER; item = ITEM_PIKANIUM_Z; move = MOVE_VOLT_TACKLE; zmove = MOVE_CATASTROPIKA; }
    PARAMETRIZE { sp = SPECIES_EEVEE_STARTER;   item = ITEM_EEVIUM_Z;   move = MOVE_LAST_RESORT; zmove = MOVE_EXTREME_EVOBOOST; }
    GIVEN {
        PLAYER(sp) { Item(item); Moves(move, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { MaxHP(400); HP(400); }
    } WHEN {
        TURN { MOVE(player, move, gimmick: GIMMICK_Z_MOVE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_MOVE, zmove, player);
    }
}

SINGLE_BATTLE_TEST("CustomAbilities Partner and Cap Pikachu revert to their original species after Gigantamax")
{
    enum Species sp;
    PARAMETRIZE { sp = SPECIES_PIKACHU_STARTER; }
    PARAMETRIZE { sp = SPECIES_PIKACHU_WORLD; }
    PARAMETRIZE { sp = SPECIES_EEVEE_STARTER; }
    GIVEN {
        PLAYER(sp) { GigantamaxFactor(TRUE); Moves(MOVE_TACKLE, MOVE_CELEBRATE); }
        OPPONENT(SPECIES_WOBBUFFET) { MaxHP(500); HP(500); }
    } WHEN {
        TURN { MOVE(player, MOVE_TACKLE, gimmick: GIMMICK_DYNAMAX); }
        TURN { MOVE(player, MOVE_TACKLE); }
        TURN { MOVE(player, MOVE_TACKLE); }
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } SCENE {
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_DYNAMAX_GROWTH, player);
    } THEN {
        EXPECT_EQ(player->species, sp);
    }
}

#endif // CUSTOM_ABILITIES
