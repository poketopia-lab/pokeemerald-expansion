#ifndef GUARD_CUSTOM_COLOSSEUM_H
#define GUARD_CUSTOM_COLOSSEUM_H

#include "global.h"
#include "battle_gimmick.h"
#include "data.h"
#include "pokemon.h"
#include "constants/battle_ai.h"
#include "constants/trainers.h"
#include "custom/battle_rules.h"
#include "custom/save_data.h"

/*
 * Standalone Poketopia Colosseum battle facility core.
 *
 * Architecture & invariants:
 * - Completely isolated from vanilla Battle Frontier (battle_tower.c /
 *   battle_frontier.c remain untouched).
 * - Every Colosseum challenge consists of 7 battles: 6 distinct themed
 *   opponents followed by the Colosseum Leader on Battle 7.
 * - All 5 theme Colosseums support both Singles (6->3) and Doubles (6->4) at
 *   fixed Lv50, with Standard and Master ranks.
 * - Persistent BP, win/loss/streak totals, unlock flags, and 8 per-cup record
 *   slots reside in gSaveBlock3Ptr->custom.colosseum (CustomSaveData v5).
 * - Thin #if CUSTOM_COLOSSEUM battle hooks in data.h, battle_ai_main.c,
 *   battle_gimmick.c, battle_main.c, and battle_script_commands.c activate ONLY
 *   while CustomColosseum_IsBattleActive() is TRUE.
 */

#define CUSTOM_COLOSSEUM_BATTLES_PER_CUP        7u
#define CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP (CUSTOM_COLOSSEUM_BATTLES_PER_CUP - 1u)
#define CUSTOM_COLOSSEUM_LEADER_BATTLE_INDEX    (CUSTOM_COLOSSEUM_BATTLES_PER_CUP - 1u)
#define CUSTOM_COLOSSEUM_SINGLES_PICK_COUNT     3u
#define CUSTOM_COLOSSEUM_DOUBLES_PICK_COUNT     4u
#define CUSTOM_COLOSSEUM_RENTAL_COUNT           8u
#define CUSTOM_COLOSSEUM_REGULAR_POOL_PER_TIER  10u
#define CUSTOM_COLOSSEUM_SHOP_COUNT             9u

/* Gimmick permission bitmasks indexed by (1u << enum Gimmick). */
#define CUSTOM_COLOSSEUM_GIMMICKS_NONE          0u
#define CUSTOM_COLOSSEUM_GIMMICKS_TERA_ONLY     ((u8)(1u << GIMMICK_TERA))
#define CUSTOM_COLOSSEUM_GIMMICKS_ALL           ((u8)((1u << GIMMICK_MEGA) \
                                                    | (1u << GIMMICK_ULTRA_BURST) \
                                                    | (1u << GIMMICK_Z_MOVE) \
                                                    | (1u << GIMMICK_DYNAMAX) \
                                                    | (1u << GIMMICK_TERA)))

/* Unlock bitflags persisted in CustomColosseumSaveData.unlockFlags. */
#define CUSTOM_COLOSSEUM_UNLOCK_RENTAL_3        (1u << 0)
#define CUSTOM_COLOSSEUM_UNLOCK_RENTAL_5        (1u << 1)
#define CUSTOM_COLOSSEUM_UNLOCK_PASS_CASTLE     (1u << 2)
#define CUSTOM_COLOSSEUM_UNLOCK_PASS_STARVIEW   (1u << 3)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_CHOICE     (1u << 4)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_DEFENSE    (1u << 5)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_BERRIES    (1u << 6)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_FIELD      (1u << 7)
#define CUSTOM_COLOSSEUM_UNLOCK_PACK_GIMMICK    (1u << 8)

enum CustomColosseumId
{
    CUSTOM_COLOSSEUM_GATE = 0,     /* Standard (0 Restricted, 0 Mythical, Tera) */
    CUSTOM_COLOSSEUM_SUNSET = 1,   /* Pure Tactics (0 Restricted, 0 Mythical, No Gimmicks) */
    CUSTOM_COLOSSEUM_FACTORY = 2,  /* Rental Only (0 Restricted, 0 Mythical, Tera) */
    CUSTOM_COLOSSEUM_CASTLE = 3,   /* GS Cup (<= 2 Restricted, 0 Mythical, Tera) */
    CUSTOM_COLOSSEUM_STARVIEW = 4, /* Unrestricted All-Gimmicks (Mega/Z/Dmax/Tera/Mythical) */
    CUSTOM_COLOSSEUM_COUNT = 5,
};

enum CustomColosseumFormat
{
    CUSTOM_COLOSSEUM_FORMAT_SINGLES = 0, /* 6->3 Singles */
    CUSTOM_COLOSSEUM_FORMAT_DOUBLES = 1, /* 6->4 Doubles */
    CUSTOM_COLOSSEUM_FORMAT_COUNT = 2,
};

enum CustomColosseumRank
{
    CUSTOM_COLOSSEUM_RANK_STANDARD = 0,
    CUSTOM_COLOSSEUM_RANK_MASTER = 1,
    CUSTOM_COLOSSEUM_RANK_COUNT = 2,
};

enum CustomColosseumEntrySource
{
    CUSTOM_COLOSSEUM_ENTRY_PARTY = 0,
    CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM = 1,
    CUSTOM_COLOSSEUM_ENTRY_RENTAL = 2,
    CUSTOM_COLOSSEUM_ENTRY_COUNT = 3,
};

enum CustomColosseumShopKind
{
    CUSTOM_COLOSSEUM_SHOP_ITEM_PACK = 0,
    CUSTOM_COLOSSEUM_SHOP_RENTAL = 1,
    CUSTOM_COLOSSEUM_SHOP_CUP_PASS = 2,
};

enum CustomColosseumAiStyle
{
    CUSTOM_COLOSSEUM_AI_BALANCED = 0,
    CUSTOM_COLOSSEUM_AI_HYPER_OFFENSE = 1,
    CUSTOM_COLOSSEUM_AI_TRICK_ROOM = 2,
    CUSTOM_COLOSSEUM_AI_WEATHER_TERRAIN = 3,
    CUSTOM_COLOSSEUM_AI_BULKY_CYCLE = 4,
    CUSTOM_COLOSSEUM_AI_SETUP_SWEEP = 5,
};

enum CustomColosseumResult
{
    CUSTOM_COLOSSEUM_OK = 0,
    CUSTOM_COLOSSEUM_ERR_INVALID_ARG,
    CUSTOM_COLOSSEUM_ERR_LOCKED_CUP,
    CUSTOM_COLOSSEUM_ERR_LOCKED_RANK,
    CUSTOM_COLOSSEUM_ERR_LOCKED_RENTAL,
    CUSTOM_COLOSSEUM_ERR_RENTAL_REQUIRED,
    CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION,
    CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE,
    CUSTOM_COLOSSEUM_ERR_INSUFFICIENT_BP,
    CUSTOM_COLOSSEUM_ERR_ALREADY_UNLOCKED,
};

/*
 * Compact ROM specification for one competitive Lv50 Pokemon used by Rental
 * Teams and Opponent/Leader rosters.
 *
 * Stat spread `points[6]` uses UI/Champions order: [HP, Atk, Def, SpA, SpD, Spe]
 * with values in [0..32] and total <= 66. Materialization automatically stores
 * raw points under Champions EV mode or converts to legal Vanilla EVs (<= 252
 * per stat, <= 510 total) under Vanilla EV mode.
 */
struct CustomColosseumMonSpec
{
    enum Species species;
    enum Item heldItem;
    u8 abilitySlot;              /* 0, 1, or 2 (Hidden Ability) */
    u8 nature;                   /* NATURE_* (0..24) */
    u8 teraType;                 /* enum Type */
    bool8 ivSpeedZero;           /* TRUE sets Speed IV = 0 for Trick Room sets */
    u8 dynamaxLevel;             /* 0 or 10 */
    bool8 gmaxFactor;            /* TRUE enables Gigantamax factor */
    bool8 isShiny;               /* Visual shiny flag */
    u8 points[6];                /* Champions ability points: HP, Atk, Def, SpA, SpD, Spe */
    enum Move moves[MAX_MON_MOVES];
};

/*
 * Static descriptor for one theme Colosseum cup.
 */
struct CustomColosseumCupDef
{
    enum CustomColosseumId id;
    const char *nameUtf8;
    const char *subtitleUtf8;
    const char *leaderNameUtf8;
    const u8 *leaderGbaName;
    enum TrainerClassID leaderClass;
    enum TrainerPicID leaderPic;
    u8 restrictedPolicy;         /* enum CustomRestrictedPolicy */
    u8 allowedGimmickMask;       /* Bitmask of (1u << enum Gimmick) */
    bool8 rentalOnly;            /* TRUE enforces CUSTOM_COLOSSEUM_ENTRY_RENTAL */
    bool8 defaultUnlocked;       /* TRUE when playable from a brand-new save */
    u32 unlockPassBit;           /* Optional BP unlock pass bit in unlockFlags */
    u8 bpPerWinStandard;
    u8 bpPerWinMaster;
    u8 bpClearStandard;
    u8 bpClearMaster;
    u16 moneyPerWinStandard;
    u16 moneyPerWinMaster;
    u16 moneyClearStandard;
    u16 moneyClearMaster;
};

/*
 * Static descriptor for one built-in 6-Pokemon Rental Team.
 */
struct CustomColosseumRentalDef
{
    u8 id;
    const char *nameUtf8;
    const char *themeUtf8;
    u8 restrictedPolicy;         /* Minimum policy tier required to use this rental */
    u32 unlockFlagBit;           /* 0 = unlocked from start; else unlockFlags bit */
    struct CustomColosseumMonSpec members[PARTY_SIZE];
};

/*
 * Static descriptor for one themed 6-Pokemon Opponent or Leader roster.
 */
struct CustomColosseumOpponentDef
{
    const char *nameUtf8;
    const char *archetypeUtf8;
    const u8 *gbaName;
    enum TrainerClassID trainerClass;
    enum TrainerPicID trainerPic;
    bool8 isLeader;
    u8 aiStyle;                  /* enum CustomColosseumAiStyle */
    u8 doublesCoreCount;         /* 1 or 2: slots locked as opening core in Doubles */
    struct CustomColosseumMonSpec members[PARTY_SIZE];
};

/*
 * Static descriptor for one BP Exchange unlock item.
 */
struct CustomColosseumShopDef
{
    u8 id;
    enum CustomColosseumShopKind kind;
    u16 costBp;
    u32 unlockFlagBit;
    u8 targetId;                 /* Rental ID, Colosseum ID, or internal pack index */
    const char *nameUtf8;
    const char *descUtf8;
};

/*
 * Active 7-battle Colosseum run state stored in EWRAM.
 */
struct CustomColosseumRunState
{
    bool8 runActive;
    bool8 runCleared;
    bool8 runFailed;
    bool8 battleContextActive;
    u8 specialBattleKind;        /* enum CustomMgbaColosseumSpecialKind (0=Normal, 1=Opening, 2=Sparring) */
    u8 colosseumId;              /* enum CustomColosseumId */
    u8 format;                   /* enum CustomColosseumFormat */
    u8 rank;                     /* enum CustomColosseumRank */
    u8 entrySource;              /* enum CustomColosseumEntrySource */
    u8 entryIndex;               /* BattleTeam [0..5] or Rental [0..7] */
    u8 battleIndex;              /* Current round [0..6]; 6 == Colosseum Leader */
    u8 battlesWonInRun;          /* Wins accrued during this challenge [0..7] */
    u16 bpEarnedInRun;           /* Total BP earned so far during this challenge */
    u16 lastBattleBpAwarded;     /* BP awarded by the most recent RecordBattleOutcome() */
    u32 moneyEarnedInRun;        /* Total prize money earned so far during this challenge */
    u32 lastBattleMoneyAwarded;  /* Prize money awarded by the most recent RecordBattleOutcome() */
    u8 playerRosterCount;        /* Valid entries in playerRoster[] */
    u8 opponentOrder[CUSTOM_COLOSSEUM_REGULAR_BATTLES_PER_CUP]; /* 6 unique pool indices drawn from [0..9] */
    u8 activeGimmickMask;        /* Cached allowedGimmickMask for active battle hooks */
    u64 activeAiFlags;           /* Cached u64 AI flags for active battle hooks */
    struct Pokemon playerRoster[PARTY_SIZE];
    struct Pokemon currentOpponentRoster[PARTY_SIZE];
    struct Trainer activeTrainer;/* Synthesized opponent trainer metadata for GetTrainerStructFromId() */
};

/* -------------------------------------------------------------------------
 * Static catalogs & rule construction
 * ------------------------------------------------------------------------- */

/*
 * Returns the static definition for colosseumId, or NULL if out of range.
 */
const struct CustomColosseumCupDef *CustomColosseum_GetCupDef(enum CustomColosseumId colosseumId);

/*
 * Returns the static definition for rentalId in [0, CUSTOM_COLOSSEUM_RENTAL_COUNT),
 * or NULL if out of range.
 */
const struct CustomColosseumRentalDef *CustomColosseum_GetRentalDef(u8 rentalId);

/*
 * Returns the static definition for shopId in [0, CUSTOM_COLOSSEUM_SHOP_COUNT),
 * or NULL if out of range.
 */
const struct CustomColosseumShopDef *CustomColosseum_GetShopDef(u8 shopId);

/*
 * Returns the static opponent roster definition for a regular pool tier
 * (0=Standard, 1=GS, 2=Unrestricted) and index [0..9], or NULL if out of range.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetRegularOpponentDef(u8 tier, u8 index);

/*
 * Returns the static Standard-rank Colosseum Leader roster definition for
 * colosseumId, or NULL if colosseumId is out of range.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetLeaderOpponentDef(enum CustomColosseumId colosseumId);

/*
 * Returns the rank-specific Colosseum Leader roster definition (Standard vs
 * Master upgraded rematch team) for (colosseumId, rank), or NULL if invalid.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetLeaderOpponentDefForRank(enum CustomColosseumId colosseumId, enum CustomColosseumRank rank);

/*
 * Populates outRules with the exact entry clauses (Species/Item/Egg clauses,
 * Lv50 normalization, min/max party size for format, and restrictedPolicy)
 * enforced by (colosseumId, format).
 *
 * Returns:
 *   TRUE if outRules was populated; FALSE if arguments are invalid.
 */
bool32 CustomColosseum_BuildBattleRules(enum CustomColosseumId colosseumId, enum CustomColosseumFormat format, struct CustomBattleRules *outRules);

/*
 * Returns the required Team Preview pick count (3 for Singles, 4 for Doubles).
 */
u8 CustomColosseum_GetPickCount(enum CustomColosseumFormat format);

/*
 * Computes the competitive AI flag bitmask for the given format, rank, and
 * leader flag (compat entry point delegating to ComputeAiFlagsForBattle).
 */
u64 CustomColosseum_ComputeAiFlags(enum CustomColosseumFormat format, enum CustomColosseumRank rank, bool32 isLeader);

/*
 * Computes round-scaled and archetype-tuned AI flags for a Colosseum battle
 * (early rounds use fair baseline scoring; later rounds, Master Rank, and
 * Leaders escalate switching, field-effect priority, deep Doubles partner
 * thinking, Singles ace ordering, and Master Leader prediction).
 */
u64 CustomColosseum_ComputeAiFlagsForBattle(
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    u8 battleIndex,
    enum CustomColosseumAiStyle aiStyle);

/*
 * Computes the external beginner AI flag preset for the Opening Exhibition
 * single battle (no core battle_ai_main.c mutation; avoids smart switching,
 * assumptions, and prediction so first-time players can enjoy a natural win).
 */
u64 CustomColosseum_ComputeAiFlagsForOpening(void);

/*
 * Returns the static 6-mon Welcome Challenger roster used for the Opening
 * Exhibition 3v3 battle (slots 0..2 are sent into battle in order).
 */
const struct CustomColosseumOpponentDef *CustomColosseum_GetOpeningOpponentDef(void);

/*
 * Starts the 1-battle Opening Exhibition in Gate Colosseum (3v3 Singles,
 * external beginner AI preset, zero mutation to SaveBlock3 cup records).
 *
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on success; CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION if
 *   fewer than 3 non-egg player party mons are available.
 */
enum CustomColosseumResult CustomColosseum_StartOpeningExhibition(void);

/*
 * Starts a zero-stakes 1-battle Sparring test match from HPTD using the
 * player's current Party (normalized non-destructively to Lv50) against a
 * Gate Standard opponent on Gate Normal BG. Never mutates BP, money, streak,
 * wins, losses, or cup records.
 *
 * Params:
 *   format - Singles (3v3, needs >= 3 mons) or Doubles (4v4, needs >= 4 mons).
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on success; CUSTOM_COLOSSEUM_ERR_RULE_VIOLATION if
 *   party lacks enough non-egg mons.
 */
enum CustomColosseumResult CustomColosseum_StartSparringBattle(enum CustomColosseumFormat format);

/*
 * Reports active special single-battle mode (0=Normal cup, 1=Opening, 2=Sparring).
 */
u8 CustomColosseum_GetActiveSpecialKind(void);

/*
 * Materializes a single struct CustomColosseumMonSpec into a battle-ready Lv50
 * struct Pokemon, adapting ability points to Champions or Vanilla EV mode and
 * gating AI Tera/Dynamax metadata against allowedGimmickMask.
 *
 * Preconditions:
 *   outMon and spec are non-NULL and spec->species is valid.
 */
void CustomColosseum_BuildMonFromSpec(struct Pokemon *outMon, const struct CustomColosseumMonSpec *spec, u8 allowedGimmickMask);

/*
 * Materializes all 6 members of rentalId into outParty[0..5].
 *
 * Returns:
 *   6 on success; 0 if outParty is NULL or rentalId is out of range.
 */
u8 CustomColosseum_BuildRentalTeam(u8 rentalId, u8 allowedGimmickMask, struct Pokemon *outParty);

/* -------------------------------------------------------------------------
 * Persistent progression, unlocks, BP economy, and Sandbox mode
 * ------------------------------------------------------------------------- */

/*
 * Reports whether Option Menu SANDBOX UNLOCK (customFlags bit 11) is enabled.
 * When TRUE, all cups, ranks, and rentals are playable immediately without
 * altering earned BP or persisted unlockFlags.
 */
bool32 CustomColosseum_IsSandboxUnlocked(void);
void CustomColosseum_SetSandboxUnlocked(bool32 enabled);

/*
 * Reports unlock eligibility for cups, ranks, and rental teams.
 * Returns FALSE for out-of-range IDs.
 */
bool32 CustomColosseum_IsCupUnlocked(enum CustomColosseumId colosseumId);
bool32 CustomColosseum_IsRankUnlocked(enum CustomColosseumId colosseumId, enum CustomColosseumRank rank);
bool32 CustomColosseum_IsRentalUnlocked(u8 rentalId);
bool32 CustomColosseum_IsRentalEligibleForCup(u8 rentalId, enum CustomColosseumId colosseumId);

/*
 * Persistent BP & record accessors backed by gSaveBlock3Ptr->custom.colosseum.
 */
u16 CustomColosseum_GetBp(void);
u32 CustomColosseum_GetLifetimeBp(void);
void CustomColosseum_AddBp(u16 amount);
bool32 CustomColosseum_TrySpendBp(u16 amount);
const struct CustomColosseumSaveData *CustomColosseum_GetSaveData(void);
const struct CustomColosseumCupRecord *CustomColosseum_GetCupRecord(enum CustomColosseumId colosseumId);

/*
 * Returns the effective BP cost for a BP Exchange entry after applying
 * ITEM_PACK_FREE (bit 19) for item packs and SANDBOX_UNLOCK (bit 11).
 *
 * Params:
 *   shopId - Zero-based shop index in [0, CUSTOM_COLOSSEUM_SHOP_COUNT).
 * Returns:
 *   Effective BP cost (0 when free-override applies or shopId is invalid).
 */
u16 CustomColosseum_GetShopEffectiveCostBp(u8 shopId);

/*
 * Purchases a BP Exchange entry (item pack, rental unlock, or cup pass).
 * Item packs route cost/free/balance checks through CustomEconomy so
 * ITEM_PACK_FREE (bit 19) and SANDBOX_UNLOCK (bit 11) apply consistently.
 *
 * Returns:
 *   CUSTOM_COLOSSEUM_OK on purchase (deducts BP, sets unlock bit, grants pack items);
 *   CUSTOM_COLOSSEUM_ERR_INVALID_ARG / ALREADY_UNLOCKED / INSUFFICIENT_BP on failure.
 */
enum CustomColosseumResult CustomColosseum_PurchaseShopItem(u8 shopId);
bool32 CustomColosseum_IsShopItemPurchased(u8 shopId);

/*
 * Backfills missing items in CustomOwnedItems for every item pack whose unlock
 * bit is already set in gSaveBlock3Ptr->custom.colosseum.unlockFlags.
 *
 * Preconditions:
 *   Safe to call on any SaveBlock3 state; no-op when CustomSave_IsValid() is FALSE.
 * Postconditions:
 *   Every item currently defined in an unlocked pack has its ownership bit set.
 *   BP, unlockFlags, and SaveBlock1.bag are never modified.
 */
void CustomColosseum_SyncUnlockedItemPacks(void);

/* -------------------------------------------------------------------------
 * 7-battle challenge state machine & battle-engine hooks
 * ------------------------------------------------------------------------- */

/*
 * Validates eligibility and starts a new 7-battle Colosseum run in EWRAM,
 * snapshotting a non-mutating Lv50 copy of the player's entry party and
 * scheduling 6 unique themed opponents plus the Colosseum Leader on Battle 7.
 *
 * Params:
 *   colosseumId   - Target theme Colosseum [0..CUSTOM_COLOSSEUM_COUNT-1].
 *   format        - Singles (6->3) or Doubles (6->4).
 *   rank          - Standard or Master.
 *   entrySource   - Party, BattleTeam, or Rental.
 *   entryIndex    - BattleTeam ID [0..5] or Rental ID [0..5] (ignored for Party).
 *   outRuleResult - Optional detailed rule violation when RULE_VIOLATION is returned.
 * Returns:
 *   CUSTOM_COLOSSEUM_OK if run is active and ready for Battle 1/7; specific error code otherwise.
 */
enum CustomColosseumResult CustomColosseum_StartRun(
    enum CustomColosseumId colosseumId,
    enum CustomColosseumFormat format,
    enum CustomColosseumRank rank,
    enum CustomColosseumEntrySource entrySource,
    u8 entryIndex,
    struct CustomBattleRuleResult *outRuleResult);

/*
 * Builds the current round's 6-Pokemon opponent roster and refreshes the
 * synthesized activeTrainer / activeAiFlags / activeGimmickMask for battle launch.
 *
 * Params:
 *   outOpponentRoster - Optional buffer receiving up to 6 materialized opponent mons.
 *   outOpponentCount  - Optional output receiving opponent roster count (6).
 * Returns:
 *   Pointer to the active opponent's static definition, or NULL if no run is active.
 */
const struct CustomColosseumOpponentDef *CustomColosseum_PrepareCurrentBattle(
    struct Pokemon *outOpponentRoster,
    u8 *outOpponentCount);

/*
 * Computes the fair matchup-aware opponent team selection indices [0..5] for
 * the active Colosseum battle (3 for Singles, 4 for Doubles), preserving
 * Doubles synergy lead pairs and avoiding pure Doubles-support slots in Singles.
 *
 * Returns:
 *   Number of selected indices written to outIndices (0 if idle or NULL).
 */
u8 CustomColosseum_SelectOpponentIndices(u8 *outIndices, u8 maxOutCount);

/*
 * Selects pickCount (3 for Singles, 4 for Doubles) battle-ready opponent mons
 * from the prepared 6-Pokemon opponent roster into outSlice[0..pickCount-1]
 * using CustomColosseum_SelectOpponentIndices().
 *
 * Returns:
 *   Number of opponent mons written (0 if no run is active or outSlice is NULL).
 */
u8 CustomColosseum_BuildOpponentBattleSlice(struct Pokemon *outSlice, u8 maxOutCount);

/*
 * Records the outcome of the current Colosseum battle (B_OUTCOME_WON vs defeat/forfeit),
 * awards per-battle BP and Battle-7 Clear Bonus BP, updates persistent SaveBlock3
 * records, and advances or concludes the run.
 *
 * Returns:
 *   CUSTOM_COLOSSEUM_OK when processed; CUSTOM_COLOSSEUM_ERR_RUN_NOT_ACTIVE if idle.
 */
enum CustomColosseumResult CustomColosseum_RecordBattleOutcome(u8 battleOutcome);

/*
 * Aborts any active Colosseum run and clears live battle hook state safely.
 */
void CustomColosseum_AbortRun(void);

/*
 * Returns read-only pointer to the EWRAM Colosseum run state.
 */
const struct CustomColosseumRunState *CustomColosseum_GetRunState(void);

/*
 * Brackets live battle execution so thin upstream hooks (trainer struct, AI flags,
 * gimmick gating, bag lock, forfeit, EXP/money suppression) activate ONLY inside
 * an active Colosseum battle.
 */
void CustomColosseum_BeginBattleContext(void);
void CustomColosseum_EndBattleContext(void);

/*
 * Thin battle-engine hook queries (safe no-op defaults outside Colosseum battles).
 */
bool32 CustomColosseum_IsBattleActive(void);
const struct Trainer *CustomColosseum_GetActiveTrainerStruct(void);
u64 CustomColosseum_GetActiveAiFlags(void);
bool32 CustomColosseum_IsGimmickAllowed(enum Gimmick gimmick);

#endif // GUARD_CUSTOM_COLOSSEUM_H
