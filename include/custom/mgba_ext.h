#ifndef GUARD_CUSTOM_MGBA_EXT_H
#define GUARD_CUSTOM_MGBA_EXT_H

#include <stddef.h>
#include "config/general.h"
#include "constants/species.h"

struct Pokemon;

/*
 * Unused GBA I/O register block reserved for Poketopia <-> mGBA host extension.
 * Placed at 0x04FFF800..0x04FFF80F directly after mGBA's stock debug registers
 * (0x04FFF600..0x04FFF780) so standard GBA hardware registers (0x04000000..0x040003FE)
 * and EWRAM linker layout (ld_script_modern.ld) remain untouched.
 */
#define REG_CUSTOM_MGBA_EXT_CTRL    ((vu16 *)0x04FFF800)
#define REG_CUSTOM_MGBA_EXT_SEQ     ((vu16 *)0x04FFF802)
#define REG_CUSTOM_MGBA_EXT_PTR     ((vu32 *)0x04FFF804)
#define REG_CUSTOM_MGBA_EXT_VKEYS   ((vu16 *)0x04FFF808)
#define REG_CUSTOM_MGBA_EXT_MODE    ((vu16 *)0x04FFF80A)
#define REG_CUSTOM_MGBA_EXT_DIAG0   ((vu16 *)0x04FFF80C)
#define REG_CUSTOM_MGBA_EXT_DIAG1   ((vu16 *)0x04FFF80E)
/* Read-only host capability bitmask sharing 0x04FFF80E with write-only DIAG1. */
#define REG_CUSTOM_MGBA_EXT_CAPS    ((vu16 *)0x04FFF80E)
#define CUSTOM_MGBA_EXT_CAP_HEADLESS_SYNC (1u << 0)

#define CUSTOM_MGBA_EXT_PROBE_MAGIC       0x5054u /* 'P','T' written by ROM */
#define CUSTOM_MGBA_EXT_ACK_MAGIC         0x4844u /* 'H','D' returned by modified mGBA */
#define CUSTOM_MGBA_EXT_PKT_MAGIC         0x31545048u /* "HPT1" */
#define CUSTOM_MGBA_EXT_EDITOR_PKT_MAGIC  0x32545048u /* "HPT2" */
#define CUSTOM_MGBA_EXT_STATUS_PKT_MAGIC  0x33545048u /* "HPT3" */
#define CUSTOM_MGBA_EXT_MOVE_PKT_MAGIC    0x34545048u /* "HPT4" */
#define CUSTOM_MGBA_EXT_BATTLE_HUD_MAGIC  0x35545048u /* "HPT5" */
#define CUSTOM_MGBA_EXT_BATTLE_LIVE_MAGIC 0x36545048u /* "HPT6" */
#define CUSTOM_MGBA_EXT_COLOSSEUM_MAGIC   0x37545048u /* "HPT7" */
#define CUSTOM_MGBA_EXT_BATTLE_UI_MAGIC   0x38545048u /* "HPT8" */
#define CUSTOM_MGBA_EXT_PARTY_UI_MAGIC    0x39545048u /* "HPT9" */
#define CUSTOM_MGBA_EXT_SCOUT_MAGIC       0x41545048u /* "HPTA" */
#define CUSTOM_MGBA_EXT_AI_SELECT_MAGIC   0x42545048u /* "HPTB" */
#define CUSTOM_MGBA_EXT_HOME_MAGIC        0x43545048u /* "HPTC" */
#define CUSTOM_MGBA_EXT_BOX_UI_MAGIC      0x44545048u /* "HPTD" */
#define CUSTOM_MGBA_EXT_QUEST_UI_MAGIC    0x45545048u /* "HPTE" */
#define CUSTOM_MGBA_EXT_QUEST_TOAST_MAGIC 0x46545048u /* "HPTF" */
#define CUSTOM_MGBA_EXT_BATTLE_MSG_MAGIC  0x47545048u /* "HPTG" */
#define CUSTOM_MGBA_EXT_OPTION_MAGIC      0x48545048u /* "HPTH" */
#define CUSTOM_MGBA_EXT_SUMMARY_MAGIC     0x49545048u /* "HPTI" */
#define CUSTOM_MGBA_EXT_PARTY_PICKER_MAGIC 0x4A545048u /* "HPTJ" */
#define CUSTOM_MGBA_EXT_POKEDEX_MAGIC     0x4B545048u /* "HPTK" */
#define CUSTOM_MGBA_AI_BATTLE_MAGIC       0x4C545048u /* "HPTL" */
#define CUSTOM_MGBA_EXT_ITEM_UI_MAGIC     0x4D545048u /* "HPTM" */
#define CUSTOM_MGBA_EXT_ABI_VERSION       1u

#define CUSTOM_MGBA_CMD_HIDE              0x0000u
#define CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4   0x0001u
#define CUSTOM_MGBA_CMD_TEAM_EDITOR_V1    0x0002u
#define CUSTOM_MGBA_CMD_STATUS_EDITOR_V1  0x0003u
#define CUSTOM_MGBA_CMD_MOVE_EDITOR_V1    0x0004u
#define CUSTOM_MGBA_CMD_BATTLE_HUD_V1     0x0005u
#define CUSTOM_MGBA_CMD_BATTLE_LIVE_V1    0x0006u
#define CUSTOM_MGBA_CMD_COLOSSEUM_V1      0x0007u
#define CUSTOM_MGBA_CMD_BATTLE_UI_V1      0x0008u
#define CUSTOM_MGBA_CMD_PARTY_UI_V1       0x0009u
#define CUSTOM_MGBA_CMD_SCOUT_V1          0x000Au
#define CUSTOM_MGBA_CMD_AI_SELECT_V1      0x000Bu
#define CUSTOM_MGBA_CMD_HOME_V1           0x000Cu
#define CUSTOM_MGBA_CMD_BOX_UI_V1         0x000Du
#define CUSTOM_MGBA_CMD_QUEST_UI_V1       0x000Eu
#define CUSTOM_MGBA_CMD_QUEST_TOAST_V1    0x000Fu
#define CUSTOM_MGBA_CMD_BATTLE_MSG_V1     0x0010u
#define CUSTOM_MGBA_CMD_OPTION_MENU_V1    0x0011u
#define CUSTOM_MGBA_CMD_SUMMARY_UI_V1     0x0012u
#define CUSTOM_MGBA_CMD_PARTY_PICKER_V1   0x0013u
#define CUSTOM_MGBA_CMD_DIAG_EVENT_V1     0x0014u
#define CUSTOM_MGBA_CMD_POKEDEX_V1        0x0015u
#define CUSTOM_MGBA_CMD_AI_BATTLE_V1      0x0016u
#define CUSTOM_MGBA_CMD_ITEM_UI_V1        0x0017u

/*
 * Structured diagnostic event IDs emitted via REG_CUSTOM_MGBA_EXT_DIAG0/DIAG1
 * + CUSTOM_MGBA_CMD_DIAG_EVENT_V1 (0x0014) for host-side play-session JSONL logging.
 * Zero EWRAM transfer buffer overhead; stock mGBA ignores writes safely.
 */
enum CustomMgbaDiagEvent
{
    CUSTOM_MGBA_DIAG_NONE = 0,
    CUSTOM_MGBA_DIAG_PREVIEW_START_REJECTED = 1,
    CUSTOM_MGBA_DIAG_PREVIEW_CONFIRMED = 2,
    CUSTOM_MGBA_DIAG_COLOSSEUM_START_REJECTED = 3,
    CUSTOM_MGBA_DIAG_COLOSSEUM_RUN_START = 4,
    CUSTOM_MGBA_DIAG_COLOSSEUM_BATTLE_RESULT = 5,
    CUSTOM_MGBA_DIAG_PARTY_PICKER_REJECTED = 6,
    CUSTOM_MGBA_DIAG_COLOSSEUM_PREVIEW_INIT_FAIL = 7,
    CUSTOM_MGBA_DIAG_SAVE_STATE = 8,
    CUSTOM_MGBA_DIAG_BATTLE_CONFUSION_ROLL = 9,
    CUSTOM_MGBA_DIAG_BATTLE_CONFUSION_SET = 10,
    CUSTOM_MGBA_DIAG_BATTLE_PARALYSIS_ROLL = 11,
    CUSTOM_MGBA_DIAG_BATTLE_FREEZE_ROLL = 12,
    CUSTOM_MGBA_DIAG_BATTLE_SLEEP_SET = 13,
    CUSTOM_MGBA_DIAG_BATTLE_START_RULES = 14,
};

/* Source identifiers for CUSTOM_MGBA_DIAG_BATTLE_CONFUSION_SET (detail bits 2..4). */
#define CUSTOM_MGBA_BATTLE_CONFUSION_SRC_MOVE         0u
#define CUSTOM_MGBA_BATTLE_CONFUSION_SRC_BERSERK_GENE 1u
#define CUSTOM_MGBA_BATTLE_CONFUSION_SRC_FATIGUE      2u
#define CUSTOM_MGBA_BATTLE_CONFUSION_SRC_BERRY        3u

/* Source identifiers for CUSTOM_MGBA_DIAG_BATTLE_SLEEP_SET (detail bits 2..4). */
#define CUSTOM_MGBA_BATTLE_SLEEP_SRC_MOVE 0u
#define CUSTOM_MGBA_BATTLE_SLEEP_SRC_YAWN 1u
#define CUSTOM_MGBA_BATTLE_SLEEP_SRC_REST 2u

#if TESTING
#define CUSTOM_MGBA_DIAG_TEST_HISTORY_CAP 32u
#endif

/* Detail payloads for CUSTOM_MGBA_DIAG_SAVE_STATE (drives top-right Report icon toast). */
#define CUSTOM_MGBA_SAVE_IND_MANUAL_WRITING 0u
#define CUSTOM_MGBA_SAVE_IND_MANUAL_DONE    1u
#define CUSTOM_MGBA_SAVE_IND_MANUAL_ERROR   2u
#define CUSTOM_MGBA_SAVE_IND_AUTO_WRITING   3u
#define CUSTOM_MGBA_SAVE_IND_AUTO_DONE      4u
#define CUSTOM_MGBA_SAVE_IND_AUTO_ERROR     5u

struct CustomMgbaDiagRecord
{
    u8 eventId;
    u8 detail;
    u16 arg1;
};

#define CUSTOM_MGBA_AI_SELECT_STATUS_PENDING     0u
#define CUSTOM_MGBA_AI_SELECT_STATUS_OK          1u
#define CUSTOM_MGBA_AI_SELECT_STATUS_ERR_INVALID 2u
#define CUSTOM_MGBA_AI_SELECT_STATUS_ERR_NO_DB   3u

#define CUSTOM_MGBA_AI_GIMMICK_MASK_EXPLICIT     (1u << 0)
#define CUSTOM_MGBA_AI_GIMMICK_MEGA              (1u << 1)
#define CUSTOM_MGBA_AI_GIMMICK_ULTRA_BURST       (1u << 2)
#define CUSTOM_MGBA_AI_GIMMICK_Z_MOVE            (1u << 3)
#define CUSTOM_MGBA_AI_GIMMICK_DYNAMAX           (1u << 4)
#define CUSTOM_MGBA_AI_GIMMICK_TERA              (1u << 5)
#define CUSTOM_MGBA_AI_GIMMICK_ALL               0x3Eu

#define CUSTOM_MGBA_AI_SELF_GFLAG_GIGANTAMAX     (1u << 0)
#define CUSTOM_MGBA_AI_SELF_GFLAG_CAN_DYNAMAX    (1u << 1)
#define CUSTOM_MGBA_AI_EXT_FLAG_GIMMICK_PLAN     (1u << 0)
#define CUSTOM_MGBA_AI_SLOT_NONE                 0xFFu

#define CUSTOM_MGBA_AI_TERA_INTENT_AUTO          0u
#define CUSTOM_MGBA_AI_TERA_INTENT_DEFENSIVE     1u
#define CUSTOM_MGBA_AI_TERA_INTENT_OFFENSIVE     2u
#define CUSTOM_MGBA_AI_TERA_INTENT_STATUS        3u

/* Close-margin top-3 selection variety contexts mirrored in mGBA poketopia_ai_select.h. */
#define CUSTOM_MGBA_AI_SELECT_CTX_DETERMINISTIC    0u
#define CUSTOM_MGBA_AI_SELECT_CTX_FIRST_MEETING    1u
#define CUSTOM_MGBA_AI_SELECT_CTX_LOSS_RETRY       2u
#define CUSTOM_MGBA_AI_SELECT_CTX_REMATCH_VARIETY  3u

/* Explicit decoy-mask flag in HPTB 0x130 (bit 7 set = bits 0..5 are explicit decoy mask). */
#define CUSTOM_MGBA_AI_DECOY_MASK_EXPLICIT         0x80u

/* HPTB Open Team Sheet & BO3 context flags (offset 0x131). */
#define CUSTOM_MGBA_AI_SELECT_SHEET_OPEN           (1u << 0)
#define CUSTOM_MGBA_AI_SELECT_SHEET_BO3            (1u << 1)
#define CUSTOM_MGBA_AI_SELECT_SHEET_GAME_SHIFT     2u
#define CUSTOM_MGBA_AI_SELECT_OTS_FLAG_VALID       (1u << 0)
#define CUSTOM_MGBA_AI_SELECT_OTS_FLAG_GMAX        (1u << 1)
#define CUSTOM_MGBA_AI_SELECT_OTS_FLAG_DMAX        (1u << 2)

#define CUSTOM_MGBA_EDITOR_BOX_SLOTS      30u
#define CUSTOM_MGBA_EDITOR_ITEM_VISIBLE   10u
#define CUSTOM_MGBA_MOVE_VISIBLE          10u
#define CUSTOM_MGBA_COLOSSEUM_CUP_COUNT       5u
#define CUSTOM_MGBA_COLOSSEUM_EXTRA_CUP_COUNT 4u
#define CUSTOM_MGBA_COLOSSEUM_TOTAL_CUP_COUNT (CUSTOM_MGBA_COLOSSEUM_CUP_COUNT + CUSTOM_MGBA_COLOSSEUM_EXTRA_CUP_COUNT)
#define CUSTOM_MGBA_COLOSSEUM_SHOP_COUNT      16u
#define CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT 9u
#define CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE  8u

/* Virtual button bitmasks exposed at REG_CUSTOM_MGBA_EXT_VKEYS (0x04FFF808). */
#define CUSTOM_MGBA_VKEY_X                (1u << 0)
#define CUSTOM_MGBA_VKEY_Y                (1u << 1)
#define CUSTOM_MGBA_VKEY_ZL               (1u << 2)
#define CUSTOM_MGBA_VKEY_ZR               (1u << 3)
#define CUSTOM_MGBA_VKEY_SURRENDER        (1u << 4)
#define CUSTOM_MGBA_VKEY_POKEDEX          (1u << 5)

/*
 * Runtime type-disclosure policy for Team Preview (see HD UI design rules).
 * Uses enum because disclosure policy is evaluated at runtime per species/ruleset,
 * never in preprocessor #if directives.
 */
enum TypeDisplayPolicy
{
    TYPE_DISPLAY_PUBLIC = 0,
    TYPE_DISPLAY_BASE_ONLY = 1,
    TYPE_DISPLAY_HIDDEN = 2,
};

enum CustomMgbaDetailTab
{
    CUSTOM_MGBA_TAB_MOVES = 0,
    CUSTOM_MGBA_TAB_STATS = 1,
};

struct CustomMgbaPreviewMon
{
    u16 species;
    u16 item;
    u16 ability;
    u16 moves[4];
    u8 level;
    u8 teraType;
    u8 type1;
    u8 type2;
    u8 typeDisplayPolicy; /* bits 0-1: enum TypeDisplayPolicy; bits 2-4 / 5-7: nature up / down stat (see below) */
    u8 selectionOrder;    /* 0 = unselected, 1..4 = selected slot */
    u16 stats[6];         /* HP, Atk, Def, SpA, SpD, Spe */
};

/*
 * CustomMgbaPreviewMon.typeDisplayPolicy packs the disclosure policy with the
 * player's effective (mint-aware) nature so the 32 B ABI stays unchanged.
 * Nature fields use UI stat order: 0 = neutral, 1 = Atk, 2 = Def, 3 = SpA,
 * 4 = SpD, 5 = Spe. Opponent entries always carry 0 in both nature fields.
 */
#define CUSTOM_MGBA_PREVIEW_POLICY_MASK        0x03u
#define CUSTOM_MGBA_PREVIEW_NATURE_UP_SHIFT    2
#define CUSTOM_MGBA_PREVIEW_NATURE_DOWN_SHIFT  5
#define CUSTOM_MGBA_PREVIEW_NATURE_FIELD_MASK  0x07u
#define CUSTOM_MGBA_PREVIEW_POLICY(packed)     ((u8)((packed) & CUSTOM_MGBA_PREVIEW_POLICY_MASK))
#define CUSTOM_MGBA_PREVIEW_NATURE_UP(packed)  ((u8)(((packed) >> CUSTOM_MGBA_PREVIEW_NATURE_UP_SHIFT) & CUSTOM_MGBA_PREVIEW_NATURE_FIELD_MASK))
#define CUSTOM_MGBA_PREVIEW_NATURE_DOWN(packed) ((u8)(((packed) >> CUSTOM_MGBA_PREVIEW_NATURE_DOWN_SHIFT) & CUSTOM_MGBA_PREVIEW_NATURE_FIELD_MASK))

/*
 * selectionOrder packs the 1-based pick order [0..4] in bits 0..3 and per-mon
 * passive eligibility/unlock badge in bit 7 (player: unlocked & active;
 * opponent: active under Cauldron/Leader rules; exact passive ID stays hidden).
 */
#define CUSTOM_MGBA_PREVIEW_ORDER_MASK         0x0Fu
#define CUSTOM_MGBA_PREVIEW_PASSIVE_FLAG       0x80u

/* Common passive unlock display flags packed in HPT3 / HPT9 / HPTI packets. */
#define CUSTOM_MGBA_PASSIVE_FLAG_UNLOCKED      (1u << 0)
#define CUSTOM_MGBA_PASSIVE_FLAG_ALL_UNLOCKED  (1u << 1)
#define CUSTOM_MGBA_PASSIVE_FLAG_HAS_EXP_META  (1u << 2)

/* Battle-screen passive eligibility flags packed in HPT5 / HPT8 (bits 0..3 = battler 0..3). */
#define CUSTOM_MGBA_PASSIVE_ELIG_VALID         0x80u

/* HPT7 setup passive preview byte (offset 0x037, replaces headerReserved). */
#define CUSTOM_MGBA_COLOSSEUM_PAS_ENABLED      (1u << 0)
#define CUSTOM_MGBA_COLOSSEUM_PAS_EXP_ELIGIBLE (1u << 1)
#define CUSTOM_MGBA_COLOSSEUM_PAS_OPP_ACTIVE   (1u << 2)
#define CUSTOM_MGBA_COLOSSEUM_PAS_ALL_UNLOCKED (1u << 3)
#define CUSTOM_MGBA_COLOSSEUM_PAS_TIER_SHIFT   4u
#define CUSTOM_MGBA_COLOSSEUM_PAS_TIER_MASK    0x70u
#define CUSTOM_MGBA_COLOSSEUM_PAS_TIER_NONE    0u
#define CUSTOM_MGBA_COLOSSEUM_PAS_TIER_LEADER1 1u
#define CUSTOM_MGBA_COLOSSEUM_PAS_TIER_LV1     2u
#define CUSTOM_MGBA_COLOSSEUM_PAS_TIER_LV2     3u
#define CUSTOM_MGBA_COLOSSEUM_PAS_TIER_LV3     4u
#define CUSTOM_MGBA_COLOSSEUM_PAS_TIER_ALL     5u

/* Special HPTF toast category indicating a newly unlocked species passive ability. */
#define CUSTOM_MGBA_TOAST_CAT_PASSIVE_UNLOCK   0xFEu

/* HPT1 preview metadata flags packed inside the tail 8 bytes of the title slot. */
#define CUSTOM_MGBA_PREVIEW_GIMMICK_EXPLICIT      0x80u /* bit 7 set => bits 0..5 carry active gimmick mask */
#define CUSTOM_MGBA_PREVIEW_TIMER_ENABLED         (1u << 0)
#define CUSTOM_MGBA_PREVIEW_TIMER_PAUSED          (1u << 1)
#define CUSTOM_MGBA_PREVIEW_TIMER_WARN            (1u << 2) /* <= 15s remaining */
#define CUSTOM_MGBA_PREVIEW_TIMER_PAUSE_ALLOWED   (1u << 3) /* pause toggle [ZL]/[L+R] is enabled */

/* HPT1 preview round context flags (packed in roundFlags; 0 = non-Colosseum). */
#define CUSTOM_MGBA_PREVIEW_ROUND_ACTIVE          (1u << 0) /* Colosseum run round badge valid */
#define CUSTOM_MGBA_PREVIEW_ROUND_LEADER          (1u << 1) /* Final Leader or Cross-Cup Master Leader */
#define CUSTOM_MGBA_PREVIEW_ROUND_RETRY           (1u << 2) /* Mid-run 1-battle retry (activeBattleIsRetry) */
#define CUSTOM_MGBA_PREVIEW_ROUND_SPECIAL         (1u << 3) /* Non-cup special exhibition (Opening/Sparring) */
#define CUSTOM_MGBA_PREVIEW_ROUND_OPEN_SHEET      (1u << 4) /* Opponent uses Open Team Sheet (no EV/IV stats) */
#define CUSTOM_MGBA_PREVIEW_ROUND_BO3             (1u << 5) /* Active round is Best-of-3 (first to 2 wins) */

/* HPT1 roundReserved (0x04F) bitpacking for BO3 score & sheet mode (464 B ABI unchanged). */
#define CUSTOM_MGBA_PREVIEW_BO3_PWINS_MASK        0x03u
#define CUSTOM_MGBA_PREVIEW_BO3_OWINS_SHIFT       2u
#define CUSTOM_MGBA_PREVIEW_BO3_GAME_SHIFT        4u
#define CUSTOM_MGBA_PREVIEW_SHEET_MODE_SHIFT      6u
#define CUSTOM_MGBA_PREVIEW_PACK_BO3_META(pWins, oWins, gameIdx, sheetMode) \
    ((u8)(((pWins) & 0x03u) \
        | (((oWins) & 0x03u) << CUSTOM_MGBA_PREVIEW_BO3_OWINS_SHIFT) \
        | (((gameIdx) & 0x03u) << CUSTOM_MGBA_PREVIEW_BO3_GAME_SHIFT) \
        | (((sheetMode) & 0x03u) << CUSTOM_MGBA_PREVIEW_SHEET_MODE_SHIFT)))

struct CustomMgbaExtPacket
{
    u32 magic;               /* CUSTOM_MGBA_EXT_PKT_MAGIC ("HPT1") */
    u16 version;             /* CUSTOM_MGBA_EXT_ABI_VERSION */
    u16 screenId;            /* CUSTOM_MGBA_CMD_* */
    u32 sequence;            /* Monotonic update counter */
    u8 focusSide;            /* 0 = player, 1 = opponent */
    u8 focusSlot;            /* 0..5 */
    u8 detailTab;            /* enum CustomMgbaDetailTab */
    u8 pickCount;            /* 4 for 6->4 doubles, 3 for 6->3 singles */
    u8 titleUtf8[56];        /* NUL-terminated UTF-8 title string for host renderer */
    u8 allowedGimmickMask;   /* CUSTOM_MGBA_PREVIEW_GIMMICK_EXPLICIT | active gimmick bitmask */
    u8 previewTimerFlags;    /* Bitmask of CUSTOM_MGBA_PREVIEW_TIMER_* */
    u16 previewTimerTenths;  /* Remaining Team Preview clock in 0.1s [0..1200] */
    u8 roundFlags;           /* Bitmask of CUSTOM_MGBA_PREVIEW_ROUND_* (0 = non-Colosseum) */
    u8 roundNumber;          /* 1-based Colosseum round [1..7] when ROUND_ACTIVE; 0 otherwise */
    u8 roundTotal;           /* Total rounds in run (7) when ROUND_ACTIVE; 0 otherwise */
    u8 roundReserved;        /* Explicit 0 padding keeping 464 B ABI unchanged */
    struct CustomMgbaPreviewMon playerParty[6];
    struct CustomMgbaPreviewMon opponentParty[6];
};

STATIC_ASSERT(sizeof(struct CustomMgbaPreviewMon) == 32, CustomMgbaPreviewMonAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaExtPacket) == 464, CustomMgbaExtPacketAbiSize);

enum CustomMgbaEditorPane
{
    CUSTOM_MGBA_EDITOR_PANE_TEAM = 0,
    CUSTOM_MGBA_EDITOR_PANE_BOX = 1,
    CUSTOM_MGBA_EDITOR_PANE_ITEM_PICKER = 2,
};

/*
 * Shared held-item picker category filter used by both HPT2 (Team Editor
 * item override picker) and HPT3 (Status Editor held-item picker).
 */
enum CustomMgbaItemCategory
{
    CUSTOM_MGBA_ITEM_CAT_ALL = 0,     /* All eligible held items + berries */
    CUSTOM_MGBA_ITEM_CAT_BATTLE = 1,  /* Battle / form held items (non-berry) */
    CUSTOM_MGBA_ITEM_CAT_BERRIES = 2, /* POCKET_BERRIES only */
    CUSTOM_MGBA_ITEM_CAT_COUNT = 3,
};

struct CustomMgbaEditorTeamSlot
{
    u16 species;
    u16 effectiveItem;
    u16 overrideItem;
    u8 level;
    u8 boxId;
    u8 boxPos;
    u8 teraType;
    u8 type1;
    u8 type2;
};

struct CustomMgbaEditorBoxCell
{
    u16 species;
    u16 heldItem;
    u8 teamMask;
    u8 flags; /* bit 0 = isEgg, bit 1 = registered in activeTeam */
    u16 reserved; /* explicit 8-byte stride matching ARM7TDMI struct alignment */
};

struct CustomMgbaTeamEditorPacket
{
    u32 magic;            /* CUSTOM_MGBA_EXT_EDITOR_PKT_MAGIC ("HPT2") */
    u16 version;          /* CUSTOM_MGBA_EXT_ABI_VERSION */
    u16 screenId;         /* CUSTOM_MGBA_CMD_TEAM_EDITOR_V1 */
    u32 sequence;         /* Monotonic update counter */
    u8 activeTeam;        /* 0..5 */
    u8 pane;              /* enum CustomMgbaEditorPane */
    u8 teamCursor;        /* 0..5 */
    u8 boxId;             /* 0..TOTAL_BOXES_COUNT-1 */
    u8 boxCursor;         /* 0..29 */
    u8 swapSourceSlot;    /* 0xFF = none, 0..5 = grabbed slot */
    u8 ruleCode;          /* 0=OK, 1=dupItem, 2=dupSpecies, 3=egg, 4=incomplete */
    u8 ruleSlotA;         /* 0xFF = none, 0..5 */
    u8 ruleSlotB;         /* 0xFF = none, 0..5 */
    u8 boxOccupiedCount;  /* 0..30 */
    u8 teamCounts[6];     /* member count [0..6] per team */
    u16 itemTotalCount;   /* 1 (clear) + eligible owned held items */
    u16 itemCursor;       /* absolute index in [0, itemTotalCount) */
    u16 itemScrollOffset; /* first visible index */
    u8 itemVisibleCount;  /* entries populated in visibleItems[] (0..10) */
    u8 boxCount;          /* TOTAL_BOXES_COUNT (14) */
    u16 visibleItems[CUSTOM_MGBA_EDITOR_ITEM_VISIBLE];
    u8 boxNameUtf8[15];   /* NUL-terminated ASCII box name (GBA max 8 chars + NUL) */
    u8 itemCategory;      /* enum CustomMgbaItemCategory (0=All, 1=Battle, 2=Berries) */
    u8 statusUtf8[48];
    struct CustomMgbaEditorTeamSlot teamSlots[6];
    struct CustomMgbaEditorBoxCell boxCells[CUSTOM_MGBA_EDITOR_BOX_SLOTS];
    struct CustomMgbaPreviewMon focusedMon;
};

STATIC_ASSERT(sizeof(struct CustomMgbaEditorTeamSlot) == 12, CustomMgbaEditorTeamSlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaEditorBoxCell) == 8, CustomMgbaEditorBoxCellAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaTeamEditorPacket) == 464, CustomMgbaTeamEditorPacketAbiSize);

/*
 * Active tab selector inside the 720x480 HD Status Editor (HPT3 v1).
 */
enum CustomMgbaStatusTab
{
    CUSTOM_MGBA_STATUS_TAB_EV = 0,      /* Ability points / EVs (0..32/66 or 0..252/510) */
    CUSTOM_MGBA_STATUS_TAB_IV_LV = 1,   /* IVs (0..31) & Level (mode-locked or free) */
    CUSTOM_MGBA_STATUS_TAB_TRAITS = 2,  /* Hidden nature, ability slot, gender, ball */
    CUSTOM_MGBA_STATUS_TAB_GIMMICK = 3, /* Tera type, Dynamax Lv (0/10), G-Max, friendship */
    CUSTOM_MGBA_STATUS_TAB_COUNT = 4,
};

/*
 * Backing storage container for the Pokemon currently edited in HPT3.
 */
enum CustomMgbaStatusSourceKind
{
    CUSTOM_MGBA_STATUS_SOURCE_PARTY = 0,
    CUSTOM_MGBA_STATUS_SOURCE_BOX = 1,
};

/*
 * 464-byte HPT3 v1 Status Editor packet mirrored identically by
 * mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 *
 * Stat array order matches HPT1 UI display order:
 *   [0] HP, [1] Atk, [2] Def, [3] SpA, [4] SpD, [5] Spe.
 * All multi-byte fields are naturally aligned with explicit trailing padding so
 * ARM7TDMI and host x86_64/ARM64 layouts agree with zero hidden padding.
 */
struct CustomMgbaStatusEditorPacket
{
    /*0x000*/ u32 magic;               /* CUSTOM_MGBA_EXT_STATUS_PKT_MAGIC ("HPT3") */
    /*0x004*/ u16 version;             /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;            /* CUSTOM_MGBA_CMD_STATUS_EDITOR_V1 (0x0003) */
    /*0x008*/ u32 sequence;            /* Monotonic update counter */

    /*0x00C*/ u16 species;             /* Active species ID (0 = none) */
    /*0x00E*/ u16 heldItem;            /* Held item ID (read-only context) */
    /*0x010*/ u16 ability;             /* Active ability ID */
    /*0x012*/ u16 speciesAbilities[3]; /* Species ability IDs for slots 0, 1, 2 (0 = none) */

    /*0x018*/ u16 stats[6];            /* Calculated real stats: HP, Atk, Def, SpA, SpD, Spe */
    /*0x024*/ u16 evTotal;             /* Sum of all 6 ability-point / EV fields */
    /*0x026*/ u16 evMaxPerStat;        /* 32 (Champions) or 252 (Vanilla) */
    /*0x028*/ u16 evMaxTotal;          /* 66 (Champions) or 510 (Vanilla) */
    /*0x02A*/ u16 moves[4];            /* Current 4 moves (read-only context) */

    /*0x032*/ u8 baseStats[6];         /* Species base stats: HP, Atk, Def, SpA, SpD, Spe */
    /*0x038*/ u8 evs[6];               /* Ability points / EVs: HP, Atk, Def, SpA, SpD, Spe */
    /*0x03E*/ u8 ivs[6];               /* IVs (0..31): HP, Atk, Def, SpA, SpD, Spe */

    /*0x044*/ u8 abilitySlot;          /* 0, 1, or 2 (Hidden) */
    /*0x045*/ u8 nature;               /* Active hidden nature (0..24) */
    /*0x046*/ u8 originalNature;       /* Personality nature (0..24) */
    /*0x047*/ u8 ball;                 /* enum PokeBall (BALL_POKE..BALL_CHERISH) */
    /*0x048*/ u8 gender;               /* MON_MALE (0), MON_FEMALE (0xFE), MON_GENDERLESS (0xFF) */
    /*0x049*/ u8 genderLocked;         /* 1 if fixed-gender or genderless species */
    /*0x04A*/ u8 level;                /* 1..100 */
    /*0x04B*/ u8 maxEditableLevel;     /* 50 if levelFixed, else cap/100 */
    /*0x04C*/ u8 teraType;             /* Effective enum Type */
    /*0x04D*/ u8 teraLocked;           /* 1 if species has forceTeraType */
    /*0x04E*/ u8 dynamaxLevel;         /* 0 or 10 */
    /*0x04F*/ u8 gmaxFactor;           /* 0 or 1 */
    /*0x050*/ u8 friendship;           /* 0..255 */
    /*0x051*/ u8 isShiny;              /* 0 or 1 */
    /*0x052*/ u8 type1;                /* Primary species type */
    /*0x053*/ u8 type2;                /* Secondary species type */

    /*0x054*/ u8 evMode;               /* 0 = Champions, 1 = Vanilla */
    /*0x055*/ u8 ivFixed;              /* 1 = IV 31 Lock ON, 0 = Unlocked */
    /*0x056*/ u8 levelFixed;           /* 1 = Lv50 Lock ON, 0 = Unlocked */
    /*0x057*/ u8 activeTab;            /* enum CustomMgbaStatusTab (0..3) */
    /*0x058*/ u8 cursorRow;            /* Focused row inside activeTab */
    /*0x059*/ u8 presetIndex;          /* Active ability-point preset [0..5] */
    /*0x05A*/ u8 sourceKind;           /* enum CustomMgbaStatusSourceKind (0=Party, 1=Box) */
    /*0x05B*/ u8 sourceSlot;           /* Party [0..5] or Box pos [0..29] */
    /*0x05C*/ u8 sourceBoxId;          /* Box ID [0..13], or 0xFF when sourceKind == PARTY */
    /*0x05D*/ u8 targetOrdinal;        /* 1-based ordinal among editable targets in source */
    /*0x05E*/ u8 targetTotal;          /* Total editable targets in source (Party or Box) */
    /*0x05F*/ u8 statusCode;           /* enum CustomStateEditorResult */

    /*0x060*/ u8 statusUtf8[48];       /* NUL-terminated UTF-8 feedback/error toast */
    /*0x090*/ u8 itemPickerActive;     /* 0 = 4-tab status view, 1 = Held Item Picker active */
    /*0x091*/ u8 itemCategory;         /* enum CustomMgbaItemCategory (0=All, 1=Battle, 2=Berries) */
    /*0x092*/ u8 itemVisibleCount;     /* Populated entries in visibleItems[] (0..10) */
    /*0x093*/ u8 itemReserved;         /* Explicit alignment padding (0) */
    /*0x094*/ u16 itemTotalCount;      /* 1 (ITEM_NONE unequip) + eligible owned items in category */
    /*0x096*/ u16 itemCursor;          /* Absolute index in [0, itemTotalCount) */
    /*0x098*/ u16 itemScrollOffset;    /* First visible index in visibleItems[] */
    /*0x09A*/ u16 visibleItems[CUSTOM_MGBA_EDITOR_ITEM_VISIBLE]; /* 10 visible item IDs (0=remove) */
    /*0x0AE*/ u16 itemReserved2;       /* Explicit 4-byte alignment padding (0) */
    /*0x0B0*/ u16 pendingBpCost;       /* Effective diff BP cost to commit draft (0 when free or clean) */
    /*0x0B2*/ u16 playerBp;            /* Current SaveBlock3 BP balance (0..9999) */
    /*0x0B4*/ u16 rawBpCost;           /* Unadjusted diff BP cost before free-flag override */
    /*0x0B6*/ u8 draftDirty;           /* 1 when working draft differs from session snapshot */
    /*0x0B7*/ u8 billingDialog;        /* 0 = none, 1 = commit/discard confirmation modal open */
    /*0x0B8*/ u8 billingCursor;        /* 0 = Commit, 1 = Discard, 2 = Continue editing */
    /*0x0B9*/ u8 editFreeFlag;         /* 1 when STATE_EDIT_FREE or SANDBOX_UNLOCK is active */
    /*0x0BA*/ u8 statePendingBp;       /* Effective BP from status edits (clamped 0..255) */
    /*0x0BB*/ u8 movePendingBp;        /* Effective BP from move edits (clamped 0..255) */
    /*0x0BC*/ u8 dirtyScopeMask;       /* Bitmask: bit0=stateDirty, bit1=moveDirty, bit2=stateFree, bit3=moveFree */
    /*0x0BD*/ u8 billingReserved[3];   /* Explicit 4-byte alignment padding (0) */
    /*0x0C0*/ u8 balanceModeMask;      /* CustomBalance_GetActiveModeMask() (bits 0..5) */
    /*0x0C1*/ u8 passiveFlags;         /* CUSTOM_MGBA_PASSIVE_FLAG_* (unlocked / allUnlocked / hasExpMeta) */
    /*0x0C2*/ u16 passiveAbility;      /* Species passive ability (shown even when locked if bit 29 ON) */
    /*0x0C4*/ u8 passiveExp;           /* Current 6-bit passive unlock EXP [0..63] */
    /*0x0C5*/ u8 passiveExpReq;        /* Required passive unlock EXP [4..60] */
    /*0x0C6*/ u8 reserved[266];        /* Explicit zero-filled padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaStatusEditorPacket) == 464, CustomMgbaStatusEditorPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaStatusEditorPacket, passiveAbility) == 0x0C2, CustomMgbaStatusEditorPassiveOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaStatusEditorPacket, passiveExp) == 0x0C4, CustomMgbaStatusEditorPassiveExpOffset);

/*
 * Active focus pane inside the 720x480 HD Move Editor (HPT4 v1).
 */
enum CustomMgbaMovePane
{
    CUSTOM_MGBA_MOVE_PANE_SLOTS = 0,      /* Left pane: Pokemon's 4 active move slots */
    CUSTOM_MGBA_MOVE_PANE_CANDIDATES = 1, /* Right pane: Scrollable all-gen learnable list */
};

/*
 * Candidate sort order inside the 720x480 HD Move Editor (HPT4 v1).
 */
enum CustomMgbaMoveSort
{
    CUSTOM_MGBA_MOVE_SORT_DEFAULT = 0,  /* Deterministic Move ID order */
    CUSTOM_MGBA_MOVE_SORT_POWER = 1,    /* Base power descending, then accuracy desc */
    CUSTOM_MGBA_MOVE_SORT_TYPE = 2,     /* Move type ascending, then base power desc */
    CUSTOM_MGBA_MOVE_SORT_CATEGORY = 3, /* Physical -> Special -> Status, power desc */
    CUSTOM_MGBA_MOVE_SORT_COUNT = 4,
};

/*
 * Damage category sub-filter inside the 720x480 HD Move Editor (HPT4 v1).
 */
enum CustomMgbaMoveCatFilter
{
    CUSTOM_MGBA_MOVE_CAT_ALL = 0,       /* All damage categories */
    CUSTOM_MGBA_MOVE_CAT_PHYSICAL = 1,  /* Physical moves only */
    CUSTOM_MGBA_MOVE_CAT_SPECIAL = 2,   /* Special moves only */
    CUSTOM_MGBA_MOVE_CAT_STATUS = 3,    /* Status moves only */
    CUSTOM_MGBA_MOVE_CAT_COUNT = 4,
};

/* HPT4 per-slot display flags (CustomMgbaMoveSlotView.flags). */
#define CUSTOM_MGBA_MOVE_SLOT_FLAG_DISALLOWED_BONUS (1u << 0)

/*
 * 12-byte view of one active move slot in HPT4 (naturally 2-byte aligned).
 */
struct CustomMgbaMoveSlotView
{
    u16 move;      /* enum Move (0 = empty) */
    u16 power;     /* Base power (0 = variable / status) */
    u8 type;       /* enum Type */
    u8 category;   /* enum DamageCategory (1=Physical, 2=Special, 3=Status) */
    u8 accuracy;   /* Accuracy 1..100, or 0 for guaranteed-hit / N/A */
    u8 pp;         /* Current PP */
    u8 maxPp;      /* Effective maximum PP including PP Up bonuses */
    u8 ppBonus;    /* PP Up count in [0..3] (3 = PP Max) */
    s8 priority;   /* Move priority in [-7..+5] */
    u8 flags;      /* CUSTOM_MGBA_MOVE_SLOT_FLAG_* */
};

/*
 * 12-byte view of one visible learnable candidate row in HPT4 (naturally 2-byte aligned).
 */
struct CustomMgbaMoveCandidateView
{
    u16 move;       /* enum Move ID */
    u16 power;      /* Base power (0 = variable / status) */
    u8 type;        /* enum Type */
    u8 category;    /* enum DamageCategory (1=Physical, 2=Special, 3=Status) */
    u8 accuracy;    /* Accuracy 1..100, or 0 for guaranteed-hit / N/A */
    u8 basePp;      /* Unboosted base PP */
    u8 sourceMask;  /* Bitmask of CUSTOM_MOVE_SRC_* flags */
    u8 knownSlot;   /* 0..3 if currently known on target mon, else 0xFF */
    s8 priority;    /* Move priority in [-7..+5] */
    u8 reserved;    /* Explicit alignment padding (0) */
};

/*
 * 464-byte HPT4 v1 Move Editor packet mirrored symmetrically by
 * mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 *
 * Stat array order matches HPT1/HPT3 UI display order:
 *   [0] HP, [1] Atk, [2] Def, [3] SpA, [4] SpD, [5] Spe.
 * All multi-byte fields are naturally aligned with explicit trailing padding so
 * ARM7TDMI and host x86_64/ARM64 layouts agree with zero hidden padding.
 */
struct CustomMgbaMoveEditorPacket
{
    /*0x000*/ u32 magic;               /* CUSTOM_MGBA_EXT_MOVE_PKT_MAGIC ("HPT4") */
    /*0x004*/ u16 version;             /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;            /* CUSTOM_MGBA_CMD_MOVE_EDITOR_V1 (0x0004) */
    /*0x008*/ u32 sequence;            /* Monotonic update counter */

    /*0x00C*/ u16 species;             /* Active species ID (0 = none) */
    /*0x00E*/ u16 heldItem;            /* Held item ID (context) */
    /*0x010*/ u16 ability;             /* Active ability ID (context) */
    /*0x012*/ u8 level;                /* 1..100 */
    /*0x013*/ u8 gender;               /* MON_MALE (0), MON_FEMALE (0xFE), MON_GENDERLESS (0xFF) */
    /*0x014*/ u8 isShiny;              /* 0 or 1 */
    /*0x015*/ u8 type1;                /* Primary species type */
    /*0x016*/ u8 type2;                /* Secondary species type */
    /*0x017*/ u8 teraType;             /* Effective enum Type */

    /*0x018*/ u16 candidateTotal;      /* Total candidates under activeFilter */
    /*0x01A*/ u16 candidateCursor;     /* Absolute cursor in [0, candidateTotal) */
    /*0x01C*/ u16 candidateScroll;     /* First visible candidate index */
    /*0x01E*/ u16 allCandidateTotal;   /* Total learnable candidates across all sources */

    /*0x020*/ u8 candidateVisibleCount;/* Populated entries in visibleCandidates[] (0..10) */
    /*0x021*/ u8 pane;                 /* enum CustomMgbaMovePane (0=Slots, 1=Candidates) */
    /*0x022*/ u8 slotCursor;           /* Focused move slot [0..3] */
    /*0x023*/ u8 swapSourceSlot;       /* 0xFF = none, 0..3 = grabbed slot */
    /*0x024*/ u8 activeFilter;         /* enum CustomMoveFilter (0..3) */
    /*0x025*/ u8 moveCount;            /* Known non-empty moves [0..4] */
    /*0x026*/ u8 sourceKind;           /* enum CustomMgbaStatusSourceKind (0=Party, 1=Box) */
    /*0x027*/ u8 sourceSlot;           /* Party [0..5] or Box pos [0..29] */
    /*0x028*/ u8 sourceBoxId;          /* Box ID [0..13], or 0xFF for Party */
    /*0x029*/ u8 targetOrdinal;        /* 1-based ordinal among editable targets in source */
    /*0x02A*/ u8 targetTotal;          /* Total editable targets in source */
    /*0x02B*/ u8 statusCode;           /* enum CustomMoveEditorResult */
    /*0x02C*/ u8 nature;               /* Active hidden nature (0..24) */
    /*0x02D*/ u8 abilitySlot;          /* 0, 1, or 2 (Hidden) */
    /*0x02E*/ u16 headerReserved;      /* Explicit alignment padding (0) */

    /*0x030*/ u16 stats[6];            /* Real stats [HP, Atk, Def, SpA, SpD, Spe] */
    /*0x03C*/ u8 statusUtf8[48];       /* NUL-terminated UTF-8 feedback/error toast */
    /*0x06C*/ struct CustomMgbaMoveSlotView slots[4];
    /*0x09C*/ struct CustomMgbaMoveCandidateView visibleCandidates[CUSTOM_MGBA_MOVE_VISIBLE];
    /*0x114*/ u8 sortMode;             /* enum CustomMgbaMoveSort (0..3) */
    /*0x115*/ u8 categoryFilter;       /* enum CustomMgbaMoveCatFilter (0..3) */
    /*0x116*/ u8 stabOnly;             /* 0 = all types, 1 = matches type1/type2/teraType */
    /*0x117*/ u8 hasForgetEntry;       /* 1 = candidate index 0 is virtual "forget move" row */
    /*0x118*/ u8 detailOpen;           /* 0 = normal editor, 1 = Champions move detail modal */
    /*0x119*/ u8 detailPage;           /* 0 = page 1, 1 = page 2 (host clamps to totalPages) */
    /*0x11A*/ u16 pendingBpCost;       /* Effective diff BP cost to commit draft (0 when free or clean) */
    /*0x11C*/ u16 playerBp;            /* Current SaveBlock3 BP balance (0..9999) */
    /*0x11E*/ u16 rawBpCost;           /* Unadjusted diff BP cost before free-flag override */
    /*0x120*/ u8 draftDirty;           /* 1 when working draft differs from session snapshot */
    /*0x121*/ u8 billingDialog;        /* 0 = none, 1 = commit/discard confirmation modal open */
    /*0x122*/ u8 billingCursor;        /* 0 = Commit, 1 = Discard, 2 = Continue editing */
    /*0x123*/ u8 editFreeFlag;         /* 1 when MOVE_EDIT_FREE or SANDBOX_UNLOCK is active */
    /*0x124*/ u8 statePendingBp;       /* Effective BP from status edits (clamped 0..255) */
    /*0x125*/ u8 movePendingBp;        /* Effective BP from move edits (clamped 0..255) */
    /*0x126*/ u8 dirtyScopeMask;       /* Bitmask: bit0=stateDirty, bit1=moveDirty, bit2=stateFree, bit3=moveFree */
    /*0x127*/ u8 billingReserved;      /* Explicit alignment padding (0) */
    /*0x128*/ u8 balanceModeMask;      /* CustomBalance_GetActiveModeMask() (bits 0..5) */
    /*0x129*/ u8 disallowedBonusMask;  /* Bit i == 1 if slots[i] is a disallowed bonus move */
    /*0x12A*/ u8 reserved[166];        /* Explicit zero-filled padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaMoveSlotView) == 12, CustomMgbaMoveSlotViewAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaMoveCandidateView) == 12, CustomMgbaMoveCandidateViewAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaMoveEditorPacket) == 464, CustomMgbaMoveEditorPacketAbiSize);

/*
 * Compact non-volatile status codes for the 720x480 Battle Field HUD (HPT5 v1).
 */
enum CustomMgbaBattleStatus1
{
    CUSTOM_MGBA_BATTLE_STATUS_NONE = 0,
    CUSTOM_MGBA_BATTLE_STATUS_SLP  = 1,
    CUSTOM_MGBA_BATTLE_STATUS_PSN  = 2,
    CUSTOM_MGBA_BATTLE_STATUS_TOX  = 3,
    CUSTOM_MGBA_BATTLE_STATUS_BRN  = 4,
    CUSTOM_MGBA_BATTLE_STATUS_PAR  = 5,
    CUSTOM_MGBA_BATTLE_STATUS_FRZ  = 6,
    CUSTOM_MGBA_BATTLE_STATUS_FRB  = 7,
};

/* Global field extra flags (CustomMgbaBattleHudPacket.fieldFlags). */
#define CUSTOM_MGBA_BATTLE_FIELD_ION_DELUGE       (1u << 0)
#define CUSTOM_MGBA_BATTLE_FIELD_NEUTRALIZING_GAS (1u << 1)
#define CUSTOM_MGBA_BATTLE_FIELD_WEATHER_PERM     (1u << 2)
#define CUSTOM_MGBA_BATTLE_FIELD_TERRAIN_PERM     (1u << 3)
#define CUSTOM_MGBA_BATTLE_FIELD_TRICK_ROOM_PERM  (1u << 4)
#define CUSTOM_MGBA_BATTLE_FIELD_GRAVITY_PERM     (1u << 5)
#define CUSTOM_MGBA_BATTLE_FIELD_MAGIC_ROOM_PERM  (1u << 6)
#define CUSTOM_MGBA_BATTLE_FIELD_WONDER_ROOM_PERM (1u << 7)

/* Side entry hazard flags (low nibble of CustomMgbaBattleSideState.hazardFlags; high nibble = totalPartyCount). */
#define CUSTOM_MGBA_BATTLE_HAZARD_STEALTH_ROCK    (1u << 0)
#define CUSTOM_MGBA_BATTLE_HAZARD_STICKY_WEB      (1u << 1)
#define CUSTOM_MGBA_BATTLE_HAZARD_STEELSURGE      (1u << 2)

/* Public per-battler volatile bitflags (CustomMgbaBattleMonView.volatileFlags). */
#define CUSTOM_MGBA_BATTLE_VOL_SUBSTITUTE         (1u << 0)
#define CUSTOM_MGBA_BATTLE_VOL_CONFUSED           (1u << 1)
#define CUSTOM_MGBA_BATTLE_VOL_LEECH_SEED         (1u << 2)
#define CUSTOM_MGBA_BATTLE_VOL_TAUNT              (1u << 3)
#define CUSTOM_MGBA_BATTLE_VOL_ENCORE             (1u << 4)
#define CUSTOM_MGBA_BATTLE_VOL_TORMENT            (1u << 5)
#define CUSTOM_MGBA_BATTLE_VOL_DISABLED           (1u << 6)
#define CUSTOM_MGBA_BATTLE_VOL_YAWN               (1u << 7)
#define CUSTOM_MGBA_BATTLE_VOL_PERISH_SONG        (1u << 8)
#define CUSTOM_MGBA_BATTLE_VOL_CURSED             (1u << 9)
#define CUSTOM_MGBA_BATTLE_VOL_INFATUATED         (1u << 10)
#define CUSTOM_MGBA_BATTLE_VOL_TRAPPED            (1u << 11)
#define CUSTOM_MGBA_BATTLE_VOL_HEAL_BLOCK         (1u << 12)
#define CUSTOM_MGBA_BATTLE_VOL_THROAT_CHOP        (1u << 13)
#define CUSTOM_MGBA_BATTLE_VOL_AQUA_RING          (1u << 14)
#define CUSTOM_MGBA_BATTLE_VOL_INGRAIN            (1u << 15)
#define CUSTOM_MGBA_BATTLE_VOL_MAGNET_RISE        (1u << 16)
#define CUSTOM_MGBA_BATTLE_VOL_GASTRO_ACID        (1u << 17)
#define CUSTOM_MGBA_BATTLE_VOL_SALT_CURE          (1u << 18)
#define CUSTOM_MGBA_BATTLE_VOL_FOCUS_ENERGY       (1u << 19)
#define CUSTOM_MGBA_BATTLE_VOL_DESTINY_BOND       (1u << 20)
#define CUSTOM_MGBA_BATTLE_VOL_CHARGE             (1u << 21)
#define CUSTOM_MGBA_BATTLE_VOL_FLASH_FIRE         (1u << 22)
#define CUSTOM_MGBA_BATTLE_VOL_UNBURDEN           (1u << 23)
#define CUSTOM_MGBA_BATTLE_VOL_BOOSTER_ENERGY     (1u << 24)
#define CUSTOM_MGBA_BATTLE_VOL_SMACK_DOWN         (1u << 25)
#define CUSTOM_MGBA_BATTLE_VOL_EMBARGO            (1u << 26)
#define CUSTOM_MGBA_BATTLE_VOL_TELEKINESIS        (1u << 27)
#define CUSTOM_MGBA_BATTLE_VOL_IMPRISON           (1u << 28)
#define CUSTOM_MGBA_BATTLE_VOL_RUIN_AURA          (1u << 29)
#define CUSTOM_MGBA_BATTLE_VOL_GLAIVE_RUSH        (1u << 30)
#define CUSTOM_MGBA_BATTLE_VOL_SYRUP_BOMB         (1u << 31)

/* Per-battler visibility & status flags (CustomMgbaBattleMonView.flags). */
#define CUSTOM_MGBA_BATTLE_MON_FLAG_PRESENT       (1u << 0)
#define CUSTOM_MGBA_BATTLE_MON_FLAG_ALIVE         (1u << 1)
#define CUSTOM_MGBA_BATTLE_MON_FLAG_OPPONENT      (1u << 2)
#define CUSTOM_MGBA_BATTLE_MON_FLAG_SHINY         (1u << 3)
#define CUSTOM_MGBA_BATTLE_MON_FLAG_ACTING        (1u << 4)
#define CUSTOM_MGBA_BATTLE_MON_FLAG_TRANSFORMED   (1u << 5)
#define CUSTOM_MGBA_BATTLE_MON_FLAG_SEMI_INVULN   (1u << 6)

/*
 * 16-byte per-side field condition summary for HPT5 (2-byte aligned).
 */
struct CustomMgbaBattleSideState
{
    /*0x00*/ u16 sideStatusMask;    /* Active SIDE_STATUS_* bits (0..10) */
    /*0x02*/ u8 reflectTurns;       /* Remaining turns (masked for opponent Light Clay) */
    /*0x03*/ u8 reflectTotal;       /* Displayed total (5/8, or 0 if permanent) */
    /*0x04*/ u8 lightScreenTurns;   /* Remaining turns (masked for opponent Light Clay) */
    /*0x05*/ u8 lightScreenTotal;   /* Displayed total (5/8, or 0 if permanent) */
    /*0x06*/ u8 auroraVeilTurns;    /* Remaining turns (masked for opponent Light Clay) */
    /*0x07*/ u8 auroraVeilTotal;    /* Displayed total (5/8, or 0 if permanent) */
    /*0x08*/ u8 tailwindTurns;      /* Remaining Tailwind turns (0 if inactive/permanent) */
    /*0x09*/ u8 safeguardTurns;     /* Remaining Safeguard turns */
    /*0x0A*/ u8 mistTurns;          /* Remaining Mist turns */
    /*0x0B*/ u8 pledgeTurns;        /* Remaining Pledge turns */
    /*0x0C*/ u8 spikesLayers;       /* Spikes layers [0..3] */
    /*0x0D*/ u8 toxicSpikesLayers;  /* Toxic Spikes layers [0..2] */
    /*0x0E*/ u8 hazardFlags;        /* Low nibble: CUSTOM_MGBA_BATTLE_HAZARD_*; High nibble: totalPartyCount */
    /*0x0F*/ u8 alivePartyCount;    /* Remaining non-fainted mons on this side */
};

/*
 * 48-byte active battler snapshot for HPT5 (4-byte aligned).
 * Hidden opponent info (raw HP, ability, item, moves, PP, unrevealed Tera) is
 * strictly zeroed by ROM before writing to EWRAM.
 * statStages[] order: [0]Atk, [1]Def, [2]SpA, [3]SpD, [4]Spe, [5]Acc, [6]Eva.
 */
struct CustomMgbaBattleMonView
{
    /*0x00*/ u32 volatileFlags;     /* Bitmask of CUSTOM_MGBA_BATTLE_VOL_* */
    /*0x04*/ u16 species;           /* Visual species (respects Illusion; 0 = empty) */
    /*0x06*/ u16 hp;                /* Player exact HP; ALWAYS 0 for opponent */
    /*0x08*/ u16 maxHp;             /* Player exact Max HP; ALWAYS 0 for opponent */
    /*0x0A*/ u16 ability;           /* Player active ability; ALWAYS 0 for opponent */
    /*0x0C*/ u16 heldItem;          /* Player held item; ALWAYS 0 for opponent */
    /*0x0E*/ u16 moves[4];          /* Player moves; ALWAYS 0 for opponent */
    /*0x16*/ u8 movePp[4];          /* Player current PP; ALWAYS 0 for opponent */
    /*0x1A*/ u8 hpPercent;          /* 0..100 (minimum 1 while alive) */
    /*0x1B*/ u8 level;              /* 1..100 */
    /*0x1C*/ u8 status1Code;        /* enum CustomMgbaBattleStatus1 (0..7) */
    /*0x1D*/ u8 type1;              /* Effective type 1 */
    /*0x1E*/ u8 type2;              /* Effective type 2 */
    /*0x1F*/ u8 type3;              /* 3rd type (Trick-or-Treat / Forest's Curse), else TYPE_MYSTERY/0 */
    /*0x20*/ u8 teraType;           /* Player effective Tera; Opponent ONLY if Terastallized, else 0 */
    /*0x21*/ u8 activeGimmick;      /* enum Gimmick (0..5) */
    /*0x22*/ u8 typeDisplayPolicy;  /* enum TypeDisplayPolicy (0..2) */
    /*0x23*/ u8 flags;              /* Bitmask of CUSTOM_MGBA_BATTLE_MON_FLAG_* */
    /*0x24*/ s8 statStages[7];      /* Relative stages [-6..+6]: Atk, Def, SpA, SpD, Spe, Acc, Eva */
    /*0x2B*/ u8 perishTurns;        /* Perish Song remaining turns */
    /*0x2C*/ u8 tauntTurns;         /* Taunt remaining turns */
    /*0x2D*/ u8 encoreTurns;        /* Encore remaining turns */
    /*0x2E*/ u8 wishTurns;          /* Wish remaining turns */
    /*0x2F*/ u8 futureSightTurns;   /* Future Sight / Doom Desire remaining turns */
};

/*
 * 464-byte HPT5 v1 In-Battle Field State HUD packet mirrored symmetrically by
 * mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 *
 * Fixed battler slot layout:
 *   [0] Player Left  (Singles Player)
 *   [1] Player Right (Doubles Player ally; empty in Singles)
 *   [2] Opponent Left (Singles Opponent)
 *   [3] Opponent Right (Doubles Opponent ally; empty in Singles)
 */
enum CustomMgbaBattleHudPage
{
    CUSTOM_MGBA_BATTLE_HUD_PAGE_FIELD = 0,  /* Page 0: Global field, both sides walls/hazards, 4-mon quick bar */
    CUSTOM_MGBA_BATTLE_HUD_PAGE_DETAIL = 1, /* Page 1: 4-battler inspector, stats, volatiles, moves & matchups */
    CUSTOM_MGBA_BATTLE_HUD_PAGE_COUNT = 2,
};

struct CustomMgbaBattleHudPacket
{
    /*0x000*/ u32 magic;               /* CUSTOM_MGBA_EXT_BATTLE_HUD_MAGIC ("HPT5") */
    /*0x004*/ u16 version;             /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;            /* CUSTOM_MGBA_CMD_BATTLE_HUD_V1 (0x0005) */
    /*0x008*/ u32 sequence;            /* Monotonic update counter */

    /*0x00C*/ u16 turnNumber;          /* 1-based current battle turn */
    /*0x00E*/ u8 isDoubles;            /* 0 = Singles, 1 = Doubles */
    /*0x00F*/ u8 focusSlot;            /* Highlighted slot in battlers[0..3] */
    /*0x010*/ u8 actingSlot;           /* Currently acting player slot [0..1], or 0xFF */
    /*0x011*/ u8 weather;              /* enum BattleWeather (0..10) */
    /*0x012*/ u8 weatherTurns;         /* Remaining weather turns (masked for opponent Rock) */
    /*0x013*/ u8 weatherTotal;         /* Displayed weather total (5/8, or 0 if permanent) */
    /*0x014*/ u8 terrain;              /* enum BattleTerrain (0..4) */
    /*0x015*/ u8 terrainTurns;         /* Remaining terrain turns (masked for opponent Extender) */
    /*0x016*/ u8 terrainTotal;         /* Displayed terrain total (5/8, or 0 if permanent) */
    /*0x017*/ u8 trickRoomTurns;       /* Remaining Trick Room turns */
    /*0x018*/ u8 gravityTurns;         /* Remaining Gravity turns */
    /*0x019*/ u8 magicRoomTurns;       /* Remaining Magic Room turns */
    /*0x01A*/ u8 wonderRoomTurns;      /* Remaining Wonder Room turns */
    /*0x01B*/ u8 mudSportTurns;        /* Remaining Mud Sport turns */
    /*0x01C*/ u8 waterSportTurns;      /* Remaining Water Sport turns */
    /*0x01D*/ u8 fairyLockTurns;       /* Remaining Fairy Lock turns */
    /*0x01E*/ u8 fieldFlags;           /* Bitmask of CUSTOM_MGBA_BATTLE_FIELD_* */
    /*0x01F*/ u8 activePage;           /* enum CustomMgbaBattleHudPage (0=Field, 1=Mon Detail) */

    /*0x020*/ struct CustomMgbaBattleSideState sides[2];   /* [0] Player, [1] Opponent */
    /*0x040*/ struct CustomMgbaBattleMonView battlers[4];  /* [0..1] Player, [2..3] Opponent */
    /*0x100*/ u8 playerMoveMaxPp[2][4];                    /* Max PP for battlers[0..1] */
    /*0x108*/ u8 playerMoveTypes[2][4];                    /* Move types for battlers[0..1] */
    /*0x110*/ u16 playerMovePower[2][4];                   /* Base power for battlers[0..1] (0/1 = variable/status) */
    /*0x120*/ u8 playerMoveCategory[2][4];                 /* enum DamageCategory for battlers[0..1] */
    /*0x128*/ u8 playerMoveEffVsOpp[2][4];                 /* Packed public type matchup: lo=vs Opp0, hi=vs Opp1 (0..6) */
    /*0x130*/ u16 oppKnownAbility[2];                      /* Strictly player-observed opponent ability (0=unrevealed) */
    /*0x134*/ u16 oppKnownMoves[2][4];                     /* Strictly player-observed opponent moves (0=unknown) */
    /*0x144*/ u8 oppKnownMoveTypes[2][4];                  /* Move types for oppKnownMoves[0..1][0..3] */
    /*0x14C*/ u8 balanceModeMask;                          /* CustomBalance_GetActiveModeMask() (bits 0..6) */
    /*0x14D*/ u8 passiveEligibleMask;                      /* bits 0..3 = battler 0..3 passive-eligible; bit 7 = valid */
    /*0x14E*/ u16 battlerPassiveAbilities[4];              /* [0..1] Player, [2..3] Opponent (public/redacted) */
    /*0x156*/ u8 reserved[122];                            /* Explicit zero-filled padding to exact 464 B */
};

/*
 * Packed 4-bit public type-matchup codes stored in playerMoveEffVsOpp[slot][move]
 * and HPT8 CustomMgbaBattleUiMove effVsOpp0 / effVsOpp1 / effVsAlly.
 * Computed strictly from public types (including 3rd type from Trick-or-Treat /
 * Forest's Curse), public field/item effects (such as unpopped Air Balloon), and
 * strictly player-observed abilities (never leaks unrevealed opponent abilities,
 * Plates, Memories, Illusion, or unrevealed Tera).
 */
enum CustomMgbaTypeEffCode
{
    CUSTOM_MGBA_EFF_NONE = 0,     /* Status move, empty target, or hidden/masked foe type */
    CUSTOM_MGBA_EFF_IMMUNE = 1,   /* 0x (type immunity, revealed ability immunity, or unpopped Air Balloon) */
    CUSTOM_MGBA_EFF_QUARTER = 2,  /* 0.25x */
    CUSTOM_MGBA_EFF_HALF = 3,     /* 0.5x */
    CUSTOM_MGBA_EFF_NEUTRAL = 4,  /* 1x */
    CUSTOM_MGBA_EFF_SUPER = 5,    /* 2x */
    CUSTOM_MGBA_EFF_QUAD = 6,     /* 4x */
    CUSTOM_MGBA_EFF_OCTUPLE = 7,  /* 8x (e.g. 3-type Trick-or-Treat / Forest's Curse / Tar Shot stack) */
    CUSTOM_MGBA_EFF_EIGHTH = 8,   /* 0.125x (1/8x triple resistance / ability stack) */
};

/*
 * 8-byte live opponent HP percentage badge descriptor for HPT6 (2-byte aligned).
 * Never carries raw HP/MaxHP; exposes only Champions-style integer percentage
 * and live GBA healthbox sprite coordinates for 3x overlay anchoring.
 */
struct CustomMgbaBattleLiveBadge
{
    /*0x00*/ u8 visible;   /* 1 = draw live % badge on 3x Doubles battle frame */
    /*0x01*/ u8 hpPercent; /* 0..100 (100 full, 1..99 damaged, 0 fainted) */
    /*0x02*/ s16 gbaX;     /* Live GBA healthbox left-sprite center X */
    /*0x04*/ s16 gbaY;     /* Live GBA healthbox left-sprite center Y */
    /*0x06*/ u16 reserved; /* Explicit alignment padding (0) */
};

/*
 * 32-byte HPT6 v1 non-modal live battle HUD packet mirrored symmetrically by
 * mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaBattleLivePacket
{
    /*0x00*/ u32 magic;    /* CUSTOM_MGBA_EXT_BATTLE_LIVE_MAGIC ("HPT6") */
    /*0x04*/ u16 version;  /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x06*/ u16 screenId; /* CUSTOM_MGBA_CMD_BATTLE_LIVE_V1 (0x0006) */
    /*0x08*/ u32 sequence; /* Monotonic update counter */
    /*0x0C*/ u8 active;    /* 1 = live battle HUD active, 0 = inactive */
    /*0x0D*/ u8 isDoubles; /* 1 = Doubles battle, 0 = Singles */
    /*0x0E*/ u16 reserved; /* Explicit alignment padding (0) */
    /*0x10*/ struct CustomMgbaBattleLiveBadge oppBadges[2]; /* [0]=Opp Left, [1]=Opp Right */
};

STATIC_ASSERT(sizeof(struct CustomMgbaBattleSideState) == 16, CustomMgbaBattleSideStateAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaBattleMonView) == 48, CustomMgbaBattleMonViewAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaBattleHudPacket) == 464, CustomMgbaBattleHudPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaBattleHudPacket, battlerPassiveAbilities) == 0x14E, CustomMgbaBattleHudPassiveOffset);
STATIC_ASSERT(sizeof(struct CustomMgbaBattleLiveBadge) == 8, CustomMgbaBattleLiveBadgeAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaBattleLivePacket) == 32, CustomMgbaBattleLivePacketAbiSize);

/*
 * Screen mode selector for the 720x480 HD Poketopia Colosseum UI (HPT7 v1).
 */
enum CustomMgbaColosseumMode
{
    CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY = 0,        /* 4-tab Lobby: Cups / Setup / BP Shop / Records */
    CUSTOM_MGBA_COLOSSEUM_MODE_INTERMISSION = 1, /* 7-battle challenge progress & next opponent */
    CUSTOM_MGBA_COLOSSEUM_MODE_RESULT = 2,       /* Cup clear celebration or run ended summary */
};

/*
 * Lobby tab selector inside HPT7 v1 when screenMode == CUSTOM_MGBA_COLOSSEUM_MODE_LOBBY.
 */
enum CustomMgbaColosseumTab
{
    CUSTOM_MGBA_COLOSSEUM_TAB_CUPS = 0,
    CUSTOM_MGBA_COLOSSEUM_TAB_SETUP = 1,
    CUSTOM_MGBA_COLOSSEUM_TAB_SHOP = 2,
    CUSTOM_MGBA_COLOSSEUM_TAB_RECORDS = 3,
    CUSTOM_MGBA_COLOSSEUM_TAB_COUNT = 4,
};

/* Newly unlocked milestone bits shown on the HPT7 Result screen. */
#define CUSTOM_MGBA_COLOSSEUM_NEW_MASTER   (1u << 0)
#define CUSTOM_MGBA_COLOSSEUM_NEW_CASTLE   (1u << 1)
#define CUSTOM_MGBA_COLOSSEUM_NEW_STARVIEW (1u << 2)
#define CUSTOM_MGBA_COLOSSEUM_NEW_REVERSE  (1u << 3)
#define CUSTOM_MGBA_COLOSSEUM_NEW_SURVIVAL (1u << 4)
#define CUSTOM_MGBA_COLOSSEUM_NEW_NEON     (1u << 5)
#define CUSTOM_MGBA_COLOSSEUM_NEW_PRISM    (1u << 6)

/* HPT7 Phase C Intermission sub-modes (offset 0x1CB). */
enum CustomMgbaColosseumIntermissionSubMode
{
    CUSTOM_MGBA_COLOSSEUM_SUB_READY           = 0,
    CUSTOM_MGBA_COLOSSEUM_SUB_SURVIVAL_SUPPLY = 1,
    CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_OPP   = 2,
    CUSTOM_MGBA_COLOSSEUM_SUB_NEON_PICK_SELF  = 3,
};

/* HPT7 Phase C capability/state flags (offset 0x1CF). */
#define CUSTOM_MGBA_COLOSSEUM_PFLAG_TRADE_AVAILABLE   (1u << 0)
#define CUSTOM_MGBA_COLOSSEUM_PFLAG_TRADE_DONE        (1u << 1)
#define CUSTOM_MGBA_COLOSSEUM_PFLAG_INVERSE_ACTIVE    (1u << 2)
#define CUSTOM_MGBA_COLOSSEUM_PFLAG_CAULDRON_CLAWBACK (1u << 3)
#define CUSTOM_MGBA_COLOSSEUM_PFLAG_FAQ_OPEN          (1u << 4)
#define CUSTOM_MGBA_COLOSSEUM_PFLAG_FAQ_FIRST_TIME    (1u << 5)
#define CUSTOM_MGBA_COLOSSEUM_PFLAG_STANDALONE_TAB    (1u << 6)
#define CUSTOM_MGBA_COLOSSEUM_PFLAG_RETURN_TO_PICKER  (1u << 7)

/* Special single-battle modes hosted through HPT7 v1 (offset 0x1A0). */
enum CustomMgbaColosseumSpecialKind
{
    CUSTOM_MGBA_COLOSSEUM_SPECIAL_NONE     = 0, /* Standard 7-battle Colosseum cup */
    CUSTOM_MGBA_COLOSSEUM_SPECIAL_OPENING  = 1, /* First-boot 3v3 Opening Exhibition */
    CUSTOM_MGBA_COLOSSEUM_SPECIAL_SPARRING = 2, /* Zero-stakes HPTD 1-battle sparring */
};

/* Result/Intro action capability flags (HPT7 offset 0x197 in Result/Intermission). */
#define CUSTOM_MGBA_COLOSSEUM_RESFLAG_SKIPPABLE     (1u << 0)
#define CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTO_TEAM     (1u << 1)
#define CUSTOM_MGBA_COLOSSEUM_RESFLAG_BOX_JUMP      (1u << 2)
#define CUSTOM_MGBA_COLOSSEUM_RESFLAG_PARTICIPATED  (1u << 3)
#define CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVING    (1u << 4)
#define CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVED     (1u << 5)
#define CUSTOM_MGBA_COLOSSEUM_RESFLAG_AUTOSAVE_ERR  (1u << 6)
#define CUSTOM_MGBA_COLOSSEUM_RESFLAG_MIDRUN_RETRY  (1u << 7)

/* Lobby modal overlays hosted through HPT7 v1 (offset 0x1CA when screenMode == LOBBY). */
enum CustomMgbaColosseumLobbyModal
{
    CUSTOM_MGBA_COLOSSEUM_MODAL_NONE               = 0,
    CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_CONFIRM       = 1, /* Autosave OFF: Ask Yes/No/Back before entry */
    CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_WRITING       = 2, /* Manual save in progress (2-frame visual) */
    CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_DONE          = 3, /* Manual save succeeded; [A] starts Colosseum */
    CUSTOM_MGBA_COLOSSEUM_MODAL_SAVE_ERROR         = 4, /* Flash save error; Proceed / Back */
    CUSTOM_MGBA_COLOSSEUM_MODAL_AUTOSAVE_WRITING   = 5, /* Autosave ON: saving automatically before entry */
    CUSTOM_MGBA_COLOSSEUM_MODAL_NG_RETURN_TRAINING = 6, /* Party NG breakdown + return to Training prompt */
    CUSTOM_MGBA_COLOSSEUM_MODAL_ZERO_INTENSITY     = 7, /* 0% intensity warning: 0 BP/Money/EXP confirm */
};

/* Lobby audit capability/meta bits (HPT7 offset 0x197 when screenMode == LOBBY). */
#define CUSTOM_MGBA_COLOSSEUM_LFLAG_AUTOSAVE_ON       (1u << 0)
#define CUSTOM_MGBA_COLOSSEUM_LFLAG_CAN_JUMP_TRAINING (1u << 1)
#define CUSTOM_MGBA_COLOSSEUM_LFLAG_FIRST_NG_SHIFT    2u
#define CUSTOM_MGBA_COLOSSEUM_LFLAG_FIRST_NG_MASK     (0x07u << 2) /* 0..5 = slot, 7 = none */
#define CUSTOM_MGBA_COLOSSEUM_LFLAG_BT_ITEM_OVERRIDE  (1u << 5)

/* Intensity UI state flags (HPT7 offset 0x187). */
#define CUSTOM_MGBA_COLOSSEUM_IFLAG_CONFIRM_PENDING (1u << 0) /* Awaiting second [A] to confirm opponent rank band */
#define CUSTOM_MGBA_COLOSSEUM_IFLAG_SPILLED         (1u << 1) /* Cauldron spilled -2 steps (-50%) after prior defeat */
#define CUSTOM_MGBA_COLOSSEUM_IFLAG_LOCKED          (1u << 2) /* Highlighted intensity step is currently locked */
#define CUSTOM_MGBA_COLOSSEUM_IFLAG_SHEET_SHIFT     3u        /* bits 3..4: enum CustomColosseumSheetMode (0..2) */
#define CUSTOM_MGBA_COLOSSEUM_IFLAG_SHEET_MASK      (0x03u << 3)
#define CUSTOM_MGBA_COLOSSEUM_IFLAG_MATCH_SHIFT     5u        /* bits 5..6: enum CustomColosseumMatchFormat (0..2) */
#define CUSTOM_MGBA_COLOSSEUM_IFLAG_MATCH_MASK      (0x03u << 5)
#define CUSTOM_MGBA_COLOSSEUM_IFLAG_ROUND_OPEN      (1u << 7) /* Intermission next round uses Open Team Sheet */

/*
 * HPT7 economyFlags (0x036) upper 6 bits (bits 0..1 unchanged: ITEM_PACK_FREE, SANDBOX_UNLOCK):
 * - Intermission/Result: bits 2..3 = bo3PlayerWins (0..2), bits 4..5 = bo3OppWins (0..2),
 *   bit 6 = ROUND_BO3 (active round is Best-of-3; game index = pWins + oWins).
 * - Lobby Records tab: bits 2..5 = recordCombo [0..8] when bit 6 == 0, or bit 6 == 1 for ALL.
 */
#define CUSTOM_MGBA_COLOSSEUM_ECON_BO3_PWINS_SHIFT  2u
#define CUSTOM_MGBA_COLOSSEUM_ECON_BO3_OWINS_SHIFT  4u
#define CUSTOM_MGBA_COLOSSEUM_ECON_ROUND_BO3        (1u << 6)
#define CUSTOM_MGBA_COLOSSEUM_ECON_REC_COMBO_SHIFT  2u
#define CUSTOM_MGBA_COLOSSEUM_ECON_REC_COMBO_MASK   (0x0Fu << 2)
#define CUSTOM_MGBA_COLOSSEUM_ECON_REC_ALL          (1u << 6)

/*
 * 12-byte compact per-cup summary serialized into HPT7 v1 (2-byte aligned).
 */
struct CustomMgbaColosseumCupView
{
    /*0x00*/ u8 unlocked;          /* 1 = playable now */
    /*0x01*/ u8 masterUnlocked;    /* 1 = Master rank playable now */
    /*0x02*/ u8 restrictedPolicy;  /* enum CustomRestrictedPolicy (0..3) */
    /*0x03*/ u8 gimmickMask;       /* Allowed gimmick bitmask */
    /*0x04*/ u8 rentalOnly;        /* 1 = rental-only rule (Factory) */
    /*0x05*/ u8 singlesClearRank;  /* 0=none, 1=Standard, 2=Master */
    /*0x06*/ u8 doublesClearRank;  /* 0=none, 1=Standard, 2=Master */
    /*0x07*/ u8 singlesBestWins;   /* Best consecutive Singles wins [0..255] */
    /*0x08*/ u8 doublesBestWins;   /* Best consecutive Doubles wins [0..255] */
    /*0x09*/ u8 bpClearStd;        /* Clear bonus BP (Standard) */
    /*0x0A*/ u16 totalClears;      /* Combined Singles + Doubles full clears */
};

/*
 * 4-byte compact Pokemon preview entry for HPT7 team strips (2-byte aligned).
 */
struct CustomMgbaColosseumMonSlot
{
    /*0x00*/ u16 species;          /* Species ID (0 = empty) */
    /*0x02*/ u16 heldItem;         /* Held item ID (0 = none) */
};

/*
 * 464-byte HPT7 v1 Poketopia Colosseum Lobby / Intermission / Result packet
 * mirrored symmetrically by mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaColosseumPacket
{
    /*0x000*/ u32 magic;               /* CUSTOM_MGBA_EXT_COLOSSEUM_MAGIC ("HPT7") */
    /*0x004*/ u16 version;             /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;            /* CUSTOM_MGBA_CMD_COLOSSEUM_V1 (0x0007) */
    /*0x008*/ u32 sequence;            /* Monotonic update counter */

    /*0x00C*/ u8 screenMode;           /* enum CustomMgbaColosseumMode (0..2) */
    /*0x00D*/ u8 activeTab;            /* enum CustomMgbaColosseumTab (0..3) */
    /*0x00E*/ u8 selectedCup;          /* 0..4 */
    /*0x00F*/ u8 selectedFormat;       /* 0=Singles 6->3, 1=Doubles 6->4 */
    /*0x010*/ u8 selectedRank;         /* 0=Standard, 1=Master */
    /*0x011*/ u8 entrySource;          /* 0=Party, 1=BattleTeam, 2=Rental */
    /*0x012*/ u8 entryIndex;           /* BattleTeam 0..5 or Rental 0..5 */
    /*0x013*/ u8 setupCursor;          /* 0=Format, 1=Rank, 2=Source, 3=Index, 4=Start */
    /*0x014*/ u8 shopCursor;           /* 0..8 */
    /*0x015*/ u8 sandboxUnlocked;      /* 1 = Option Menu SANDBOX UNLOCK ON */
    /*0x016*/ u8 entryValid;           /* 1 = entry satisfies cup rules */
    /*0x017*/ u8 entryViolation;       /* enum CustomBattleRuleViolation (or 0xFF=locked/rentalOnly) */

    /*0x018*/ u16 battlePoints;        /* Current spendable BP */
    /*0x01A*/ u16 totalWins;           /* Lifetime colosseum battle wins */
    /*0x01C*/ u16 totalLosses;         /* Lifetime colosseum battle losses */
    /*0x01E*/ u16 currentStreak;       /* Active cross-battle win streak */
    /*0x020*/ u32 lifetimeBp;          /* Lifetime cumulative BP earned */
    /*0x024*/ u32 shopPurchasedMask;   /* Bit i == 1 if shop item i [0..15] purchased */
    /*0x028*/ u8 rentalUnlockedMask;   /* Bit r == 1 if rental r [0..5] unlocked */
    /*0x029*/ u8 rentalEligibleMask;   /* Bit r == 1 if rental r [0..5] eligible for selectedCup */
    /*0x02A*/ u8 battleIndex;          /* Active round [0..6]; 6 == Leader */
    /*0x02B*/ u8 battlesWonInRun;      /* Wins accrued in active/finished run [0..7] */
    /*0x02C*/ u16 bpEarnedInRun;       /* Total BP earned in active/finished run */
    /*0x02E*/ u16 lastBattleBpAwarded; /* BP awarded from most recent round */
    /*0x030*/ u8 runCleared;           /* 1 = Result screen represents 7/7 victory */
    /*0x031*/ u8 opponentIsLeader;     /* 1 = Next opponent is Colosseum Leader */
    /*0x032*/ u8 previewCount;         /* Populated entries in previewTeam[0..5] */
    /*0x033*/ u8 oppPreviewCount;      /* Populated entries in oppPreview[0..5] */
    /*0x034*/ u8 newlyUnlockedMask;    /* Bitmask of CUSTOM_MGBA_COLOSSEUM_NEW_* */
    /*0x035*/ u8 retireConfirm;        /* 1 = Intermission awaiting second B to forfeit */
    /*0x036*/ u8 economyFlags;         /* bit 0 = ITEM_PACK_FREE, bit 1 = SANDBOX_UNLOCK */
    /*0x037*/ u8 passivePreviewFlags;  /* CUSTOM_MGBA_COLOSSEUM_PAS_* setup passive/EXP badges */

    /*0x038*/ struct CustomMgbaColosseumCupView cups[CUSTOM_MGBA_COLOSSEUM_CUP_COUNT];
    /*0x074*/ struct CustomMgbaColosseumMonSlot previewTeam[6];
    /*0x08C*/ struct CustomMgbaColosseumMonSlot oppPreview[6];
    /*0x0A4*/ u8 opponentNameUtf8[20];  /* NUL-terminated UTF-8 name of leader / next opponent */
    /*0x0B8*/ u8 opponentThemeUtf8[64]; /* NUL-terminated UTF-8 opponent archetype */
    /*0x0F8*/ u8 teamLabelUtf8[48];     /* NUL-terminated UTF-8 entry team / rental title */
    /*0x128*/ u8 statusUtf8[92];        /* NUL-terminated UTF-8 feedback or error toast */
    /*0x184*/ u8 cauldronMaxUnlocked;   /* Max selectable intensity step [0..14] for cup+format */
    /*0x185*/ u8 cauldronDefaultStep;   /* Default intensity step [0..14] for selected cup */
    /*0x186*/ u8 cauldronSpilledFrom;   /* Pre-defeat intensity step [0..14], or 0xFF if none */
    /*0x187*/ u8 intensityUiFlags;      /* CUSTOM_MGBA_COLOSSEUM_IFLAG_* */
    union
    {
        struct
        {
            /*0x188*/ u32 moneyEarnedInRun;       /* Intermission/Result: cumulative prize money */
            /*0x18C*/ u32 lastBattleMoneyAwarded; /* Intermission/Result: most recent round prize money */
            /*0x190*/ u16 bonusMoneyAwarded;      /* Result: Opening win (+3000) or participation (+1000) yen */
            /*0x192*/ u16 bonusBpAwarded;         /* Result: Opening win (+10) or participation (+5) BP */
        };
        struct
        {
            /*0x188*/ u8 lobbySlotNgMask[6];      /* Lobby: per-slot CUSTOM_SLOT_NG_* bitmask */
            /*0x18E*/ u8 lobbySlotDupGroup[6];    /* Lobby: lo4=item dup group [1..7], hi4=species dup group [1..7] */
        };
    };
    /*0x194*/ u8 specialBattleKind;     /* enum CustomMgbaColosseumSpecialKind (0=Normal, 1=Opening, 2=Sparring) */
    union
    {
        struct
        {
            /*0x195*/ u8 resultActionCursor;      /* Result: selected retry/result action [0..3] */
            /*0x196*/ u8 resultActionCount;       /* Result: 0=single OK, 2=Opening loss, 4=Cup defeat retry */
            /*0x197*/ u8 resultFlags;             /* Result: CUSTOM_MGBA_COLOSSEUM_RESFLAG_* */
        } __attribute__((packed));
        struct
        {
            /*0x195*/ u8 lobbyPartyNgMask;        /* Lobby: CUSTOM_PARTY_NG_* party-wide bitmask */
            /*0x196*/ u8 lobbyNgIssueCount;       /* Lobby: total distinct NG rule issues */
            /*0x197*/ u8 lobbyAuditFlags;         /* Lobby: CUSTOM_MGBA_COLOSSEUM_LFLAG_* */
        } __attribute__((packed));
    } __attribute__((packed));
    /*0x198*/ struct CustomMgbaColosseumCupView extraCups[CUSTOM_MGBA_COLOSSEUM_EXTRA_CUP_COUNT]; /* cups[5..8] */
    /*0x1C8*/ u8 specialRuleMode;       /* enum CustomColosseumSpecialRule (0..3) */
    /*0x1C9*/ u8 cauldronLevel;         /* Fiend's Cauldron 25% intensity step [0..14] (0%..350%) */
    union
    {
        struct
        {
            /*0x1CA*/ u8 survivalHealsLeft;       /* Intermission: remaining Survival supply uses [0..2] */
            /*0x1CB*/ u8 intermissionSubMode;     /* Intermission: enum CustomMgbaColosseumIntermissionSubMode */
            /*0x1CC*/ u8 intermissionSubCursor;   /* Intermission: cursor in Supply [0..2] or Neon Trade [0..5] */
            /*0x1CD*/ u8 tradeOppPickedSlot;      /* Intermission: selected defeated opponent slot [0..5], or 0xFF */
            /*0x1CE*/ u8 survivalAliveMask;       /* Intermission: bits 0..5 alive status in Survival */
        } __attribute__((packed));
        struct
        {
            /*0x1CA*/ u8 lobbyModalKind;          /* Lobby: enum CustomMgbaColosseumLobbyModal */
            /*0x1CB*/ u8 lobbyModalCursor;        /* Lobby: active choice inside Lobby modal [0..2] */
            /*0x1CC*/ u8 lobbyOffendingMoveLo;    /* Lobby: LE16 low byte of first disallowed bonus move */
            /*0x1CD*/ u8 lobbyOffendingMoveHi;    /* Lobby: LE16 high byte of first disallowed bonus move */
            /*0x1CE*/ u8 lobbyRestrictedMeta;     /* Lobby: lo4=restrictedCount, hi4=restrictedCap (15=unlimited) */
        } __attribute__((packed));
    } __attribute__((packed));
    /*0x1CF*/ u8 phaseCFlags;           /* CUSTOM_MGBA_COLOSSEUM_PFLAG_* */
};

STATIC_ASSERT(sizeof(struct CustomMgbaColosseumCupView) == 12, CustomMgbaColosseumCupViewAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaColosseumMonSlot) == 4, CustomMgbaColosseumMonSlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaColosseumPacket) == 464, CustomMgbaColosseumPacketAbiSize);

/*
 * Active command phase for the 720x480 HD Battle Command UI (HPT8 v1).
 */
enum CustomMgbaBattleUiPhase
{
    CUSTOM_MGBA_BATTLE_UI_PHASE_NONE = 0,
    CUSTOM_MGBA_BATTLE_UI_PHASE_ACTION = 1,
    CUSTOM_MGBA_BATTLE_UI_PHASE_MOVE = 2,
    CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_SINGLE = 3,
    CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_MULTI = 4,
    CUSTOM_MGBA_BATTLE_UI_PHASE_TARGET_ALL_FIELD = 5,
    CUSTOM_MGBA_BATTLE_UI_PHASE_LIVE = 6,
};

/*
 * Compact move target class for HPT8 move cards (avoids exposing raw enum values).
 */
enum CustomMgbaBattleUiTargetClass
{
    CUSTOM_MGBA_TARGET_SELECTED = 0,
    CUSTOM_MGBA_TARGET_ALL_FOES = 1,
    CUSTOM_MGBA_TARGET_ALL_OTHERS = 2,
    CUSTOM_MGBA_TARGET_SELF = 3,
    CUSTOM_MGBA_TARGET_ALLY_OR_USER = 4,
    CUSTOM_MGBA_TARGET_FIELD = 5,
};

/*
 * Compact per-slot party status icon state for the HPT8 top stadium bar.
 */
enum CustomMgbaPartyBallState
{
    CUSTOM_MGBA_BALL_EMPTY = 0,   /* Unused party slot (or hidden wild opponent slot) */
    CUSTOM_MGBA_BALL_ALIVE = 1,   /* Healthy non-statused party member */
    CUSTOM_MGBA_BALL_STATUS = 2,  /* Alive party member with non-volatile status1 */
    CUSTOM_MGBA_BALL_FAINTED = 3, /* Fainted party member (HP == 0) */
};

/* HPT8 header uiFlags bitmasks. */
#define CUSTOM_MGBA_BATTLE_UI_FLAG_CAN_FORFEIT    (1u << 0)
#define CUSTOM_MGBA_BATTLE_UI_FLAG_IS_COLOSSEUM   (1u << 1)
#define CUSTOM_MGBA_BATTLE_UI_FLAG_IS_FRONTIER    (1u << 2)
#define CUSTOM_MGBA_BATTLE_UI_FLAG_LAST_BALL_OK   (1u << 3)
#define CUSTOM_MGBA_BATTLE_UI_FLAG_DOING_ANIM     (1u << 4)
#define CUSTOM_MGBA_BATTLE_UI_FLAG_FADING         (1u << 5)

/* HPT8 sideExtraFlags bitmasks (per side). */
#define CUSTOM_MGBA_BATTLE_SIDE_EXTRA_SAFEGUARD   (1u << 0)
#define CUSTOM_MGBA_BATTLE_SIDE_EXTRA_MIST        (1u << 1)

/* HPT8 per-move display flag bitmasks (CustomMgbaBattleUiMove.moveFlags). */
#define CUSTOM_MGBA_BATTLE_MOVE_FLAG_NO_PP        (1u << 0)
#define CUSTOM_MGBA_BATTLE_MOVE_FLAG_ZMOVE_OK     (1u << 1)
#define CUSTOM_MGBA_BATTLE_MOVE_FLAG_STAB         (1u << 2)
#define CUSTOM_MGBA_BATTLE_MOVE_FLAG_DISALLOWED_BONUS (1u << 3)

/* HPT8 HD Ability / Item popup slot constants (CustomMgbaBattlePopupSlot). */
#define CUSTOM_MGBA_BATTLE_POPUP_NONE             0u
#define CUSTOM_MGBA_BATTLE_POPUP_ABILITY          1u
#define CUSTOM_MGBA_BATTLE_POPUP_ITEM             2u

#define CUSTOM_MGBA_BATTLE_POPUP_STATE_HIDDEN     0u
#define CUSTOM_MGBA_BATTLE_POPUP_STATE_SLIDE_IN   1u
#define CUSTOM_MGBA_BATTLE_POPUP_STATE_IDLE       2u
#define CUSTOM_MGBA_BATTLE_POPUP_STATE_SLIDE_OUT  3u

#define CUSTOM_MGBA_BATTLE_POPUP_FLAG_UPDATED     (1u << 0)

/*
 * 8-byte HD battle Ability / Item popup slot for HPT8 (4-byte aligned on ARM & x86-64).
 * Replaces vanilla GBA English ability/item sprite popups on Poketopia mGBA.
 */
struct CustomMgbaBattlePopupSlot
{
    /*0x00*/ u16 entryId;   /* enum Ability or enum Item */
    /*0x02*/ u8 kind;       /* CUSTOM_MGBA_BATTLE_POPUP_* */
    /*0x03*/ u8 state;      /* CUSTOM_MGBA_BATTLE_POPUP_STATE_* */
    /*0x04*/ u8 progress;   /* 0..100 slide-in / slide-out progress */
    /*0x05*/ u8 flags;      /* CUSTOM_MGBA_BATTLE_POPUP_FLAG_* */
    /*0x06*/ u8 reserved[2];/* Explicit 4-byte alignment padding (0) */
};

/*
 * 20-byte active battler slot for HPT8 (4-byte aligned).
 * Hidden opponent fields (hp, maxHp, heldItem, unrevealed teraType, Illusion
 * real species, Arceus/Silvally hidden types) are strictly redacted by ROM.
 */
struct CustomMgbaBattleUiSlot
{
    /*0x00*/ u16 species;          /* Visual species (respects opponent Illusion; 0 = empty) */
    /*0x02*/ u16 hp;               /* Player exact HP; ALWAYS 0 for opponent */
    /*0x04*/ u16 maxHp;            /* Player exact Max HP; ALWAYS 0 for opponent */
    /*0x06*/ u16 heldItem;         /* Player held item; ALWAYS 0 for opponent */
    /*0x08*/ u8 hpPercent;         /* 0..100 (minimum 1 while alive) */
    /*0x09*/ u8 level;             /* 1..100 */
    /*0x0A*/ u8 status1Code;       /* enum CustomMgbaBattleStatus1 (0..7) */
    /*0x0B*/ u8 type1;             /* Public effective type 1 */
    /*0x0C*/ u8 type2;             /* Public effective type 2 */
    /*0x0D*/ u8 typeDisplayPolicy; /* enum TypeDisplayPolicy (0..2) */
    /*0x0E*/ u8 activeGimmick;     /* Public active enum Gimmick (0..5) */
    /*0x0F*/ u8 teraType;          /* Player Tera; Opponent ONLY if Terastallized, else 0 */
    /*0x10*/ u8 flags;             /* CUSTOM_MGBA_BATTLE_MON_FLAG_* */
    /*0x11*/ u8 reserved[3];       /* Explicit 4-byte alignment padding */
};

/*
 * 16-byte player move card entry for HPT8 (2-byte aligned).
 */
struct CustomMgbaBattleUiMove
{
    /*0x00*/ u16 move;             /* Display move ID (Max Move / Z-Move / base move) */
    /*0x02*/ u16 baseMove;         /* Original base move ID (0 = empty) */
    /*0x04*/ u16 power;            /* Effective displayed power (0/1 = --) */
    /*0x06*/ u8 type;              /* Dynamic displayed enum Type */
    /*0x07*/ u8 category;          /* enum DamageCategory (1=Physical, 2=Special, 3=Status) */
    /*0x08*/ u8 accuracy;          /* Accuracy 1..100, or 0 for guaranteed/-- */
    /*0x09*/ u8 pp;                /* Current PP */
    /*0x0A*/ u8 maxPp;             /* Effective Max PP */
    /*0x0B*/ u8 targetClass;       /* enum CustomMgbaBattleUiTargetClass */
    /*0x0C*/ u8 effVsOpp0;         /* enum CustomMgbaTypeEffCode vs Opp Left (0 if hidden/status) */
    /*0x0D*/ u8 effVsOpp1;         /* enum CustomMgbaTypeEffCode vs Opp Right (0 if Singles/hidden) */
    /*0x0E*/ u8 moveFlags;         /* CUSTOM_MGBA_BATTLE_MOVE_FLAG_* */
    /*0x0F*/ u8 effVsAlly;         /* enum CustomMgbaTypeEffCode vs Doubles ally (0 in Singles/status) */
};

/*
 * 464-byte HPT8 v1 720x480 HD Battle Command UI & Surrender Dialog packet
 * mirrored symmetrically by mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaBattleUiPacket
{
    /*0x000*/ u32 magic;               /* CUSTOM_MGBA_EXT_BATTLE_UI_MAGIC ("HPT8") */
    /*0x004*/ u16 version;             /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;            /* CUSTOM_MGBA_CMD_BATTLE_UI_V1 (0x0008) */
    /*0x008*/ u32 sequence;            /* Monotonic update counter */

    /*0x00C*/ u8 active;               /* 1 = render HD battle UI over live 3x arena, 0 = hidden */
    /*0x00D*/ u8 phase;                /* enum CustomMgbaBattleUiPhase */
    /*0x00E*/ u8 isDoubles;            /* 0 = Singles, 1 = Doubles */
    /*0x00F*/ u8 isWild;               /* 1 = wild battle, 0 = trainer/colosseum/frontier */
    /*0x010*/ u8 bagEnabled;           /* 0 = Battle Mode (default), 1 = Normal Mode (Bag ON) */
    /*0x011*/ u8 canCancelPartner;     /* 1 = Doubles 2nd battler can B-cancel partner */
    /*0x012*/ u8 actionCursor;         /* 0=FIGHT, 1=BAG, 2=POKEMON, 3=RUN */
    /*0x013*/ u8 moveCursor;           /* 0..3 */
    /*0x014*/ u8 moveCount;            /* 1..4 non-empty moves */
    /*0x015*/ u8 actingSlot;           /* 0 = Player Left, 1 = Player Right */
    /*0x016*/ u8 targetMask;           /* Bit i == 1 if battlers[i] is targeted */
    /*0x017*/ u8 primaryTargetSlot;    /* Focused target slot [0..3], or 0xFF */
    /*0x018*/ u8 surrenderMode;        /* 0=DIALOG, 1=HOLD, 2=HOLD+DIALOG */
    /*0x019*/ u8 surrenderDialogOpen;  /* 0 = closed, 1 = confirm dialog open */
    /*0x01A*/ u8 surrenderCursor;      /* 0 = unselected, 1 = YES (left), 2 = NO (right) */
    /*0x01B*/ u8 surrenderHoldPct;     /* 0..100 live hold gauge percentage */

    /*0x01C*/ u16 turnNumber;          /* 1-based current battle turn */
    /*0x01E*/ u8 playerAliveCount;     /* Remaining alive player party mons */
    /*0x01F*/ u8 playerTotalCount;     /* Total player party mons */
    /*0x020*/ u8 oppAliveCount;        /* Remaining alive opponent party mons */
    /*0x021*/ u8 oppTotalCount;        /* Total opponent party mons */
    /*0x022*/ u8 weather;              /* enum BattleWeather (public) */
    /*0x023*/ u8 terrain;              /* enum BattleTerrain (public) */
    /*0x024*/ u8 usableGimmickMask;    /* Bitmask (1u << enum Gimmick) of all usable candidates */
    /*0x025*/ u8 selectedGimmick;      /* Currently focused enum Gimmick candidate */
    /*0x026*/ u8 gimmickArmed;         /* 1 = START toggle armed ON */
    /*0x027*/ u8 zmoveViable;          /* 1 = focused move can fire Z-Move */
    /*0x028*/ u8 zmoveViewing;         /* 1 = viewing Z-Move preview */
    /*0x029*/ u8 actingTeraType;       /* Player acting battler's Tera type */
    /*0x02A*/ u8 uiFlags;              /* CUSTOM_MGBA_BATTLE_UI_FLAG_* */
    /*0x02B*/ u8 headerReserved;       /* Explicit alignment padding (0) */
    /*0x02C*/ u16 lastUsedBallItem;    /* Quick-throw ball item when bagEnabled && isWild, else 0 */
    /*0x02E*/ u16 headerReserved2;     /* Explicit alignment padding (0) */

    /*0x030*/ struct CustomMgbaBattleUiSlot battlers[4]; /* [0..1] Player, [2..3] Opponent */
    /*0x080*/ struct CustomMgbaBattleUiMove moves[4];    /* Acting player's 4 moves */
    /*0x0C0*/ u8 promptUtf8[64];                         /* Optional NUL-terminated UTF-8 status line */
    /*0x100*/ u16 actingAbility;                         /* Acting player effective ability ID (0 in LIVE) */
    /*0x102*/ u8 slotHudVisibleMask;                     /* Bit i = slot i HD healthbar visible */
    /*0x103*/ u8 slotActionDoneMask;                     /* Bit 0..1 = player slot locked command (Doubles) */
    /*0x104*/ u8 weatherTurns;                           /* Masked remaining turns (0xFF = permanent) */
    /*0x105*/ u8 terrainTurns;                           /* Masked remaining turns (0xFF = permanent) */
    /*0x106*/ u8 trickRoomTurns;                         /* Remaining Trick Room turns (0xFF = permanent) */
    /*0x107*/ u8 gravityTurns;                           /* Remaining Gravity turns (0xFF = permanent) */
    /*0x108*/ u8 sideReflectTurns[2];                    /* Masked remaining Reflect turns [0=P, 1=O] */
    /*0x10A*/ u8 sideLightScreenTurns[2];                /* Masked remaining Light Screen turns [0=P, 1=O] */
    /*0x10C*/ u8 sideAuroraVeilTurns[2];                 /* Masked remaining Aurora Veil turns [0=P, 1=O] */
    /*0x10E*/ u8 sideTailwindTurns[2];                   /* Remaining Tailwind turns [0=P, 1=O] */
    /*0x110*/ u8 sideHazardFlags[2];                     /* CUSTOM_MGBA_BATTLE_HAZARD_* bits [0=P, 1=O] */
    /*0x112*/ u8 sideSpikes[2];                          /* Spikes layers 0..3 [0=P, 1=O] */
    /*0x114*/ u8 sideToxicSpikes[2];                     /* Toxic Spikes layers 0..2 [0=P, 1=O] */
    /*0x116*/ u8 sideExtraFlags[2];                      /* CUSTOM_MGBA_BATTLE_SIDE_EXTRA_* [0=P, 1=O] */
    /*0x118*/ u8 slotGender[4];                          /* MON_MALE/FEMALE/GENDERLESS (respects Illusion) */
    /*0x11C*/ u8 slotHpFrac[4];                          /* 0..255 quantized HP fraction (never raw opp HP) */
    /*0x120*/ s8 statStages[4][7];                       /* Relative [-6..+6] Atk/Def/SpA/SpD/Spe/Acc/Eva */
    /*0x13C*/ u8 playerBallState[6];                     /* enum CustomMgbaPartyBallState (0..3) */
    /*0x142*/ u8 oppBallState[6];                        /* enum CustomMgbaPartyBallState (0..3; 0 in wild) */
    /*0x148*/ u8 onboardingTipId;                        /* 0=none, 1=Turn1 matchup+Tera, 2=Turn2+ ZL/Switch, 3=Sparring */
    /*0x149*/ u8 battleBannerFlags;                      /* bit0=Opening, bit1=Sparring, bit2..5=Phase C rules/cauldron */
    /*0x14A*/ u8 cauldronLevel;                          /* Active Fiend's Cauldron level [0..4] (0 when off) */
    /*0x14B*/ u8 moveDetailOpen;                         /* 1 = [L] HD Japanese Move Detail panel open */
    /*0x14C*/ struct CustomMgbaBattlePopupSlot popups[4];/* [0..1] Player, [2..3] Opponent HD popups (32 B) */
    /*0x16C*/ u8 balanceModeMask;                        /* CustomBalance_GetActiveModeMask() (bits 0..6) */
    /*0x16D*/ u8 passiveEligibleMask;                    /* bits 0..3 = battler 0..3 passive-eligible; bit 7 = valid */
    /*0x16E*/ u16 actingPassiveAbility;                  /* Acting player public passive (0 in LIVE / OFF) */
    /*0x170*/ u16 battlerPassiveAbilities[4];            /* [0..1] Player, [2..3] Opponent (public/redacted) */
    /*0x178*/ u16 timerTurnTenths;                       /* Remaining turn clock in tenths [0..600] */
    /*0x17A*/ u16 timerTotalSeconds;                     /* Remaining match clock in seconds [0..900] */
    /*0x17C*/ u8 timerFlags;                             /* CUSTOM_BTIMER_HUD_* bitmask */
    /*0x17D*/ u8 timerReserved[3];                       /* Explicit padding to 0x180 */
    /*0x180*/ u8 reserved[80];                           /* Explicit zero-filled padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaBattleUiSlot) == 20, CustomMgbaBattleUiSlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaBattleUiMove) == 16, CustomMgbaBattleUiMoveAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaBattlePopupSlot) == 8, CustomMgbaBattlePopupSlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaBattleUiPacket) == 464, CustomMgbaBattleUiPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaBattleUiPacket, actingPassiveAbility) == 0x16E, CustomMgbaBattleUiActingPassiveOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaBattleUiPacket, battlerPassiveAbilities) == 0x170, CustomMgbaBattleUiBattlerPassivesOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaBattleUiPacket, timerTurnTenths) == 0x178, CustomMgbaBattleUiTimerTurnOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaBattleUiPacket, timerTotalSeconds) == 0x17A, CustomMgbaBattleUiTimerTotalOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaBattleUiPacket, timerFlags) == 0x17C, CustomMgbaBattleUiTimerFlagsOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaBattleUiPacket, reserved) == 0x180, CustomMgbaBattleUiReservedOffset);

/*
 * Sort modes for the Direct Scout catalog list (HPTA v1).
 * Kept outside #if CUSTOM_MGBA_EXT because custom_scout.c and generated
 * catalog sort tables compile under #if CUSTOM_SCOUT independently.
 */
enum CustomMgbaScoutDirectSort
{
    CUSTOM_MGBA_SCOUT_SORT_TIER = 0,
    CUSTOM_MGBA_SCOUT_SORT_TYPE = 1,
    CUSTOM_MGBA_SCOUT_SORT_PRICE_ASC = 2,
    CUSTOM_MGBA_SCOUT_SORT_PRICE_DESC = 3,
    CUSTOM_MGBA_SCOUT_SORT_COST_DESC = 4,
    CUSTOM_MGBA_SCOUT_SORT_COST_ASC = 5,
    CUSTOM_MGBA_SCOUT_SORT_COUNT = 6,
};

#if CUSTOM_MGBA_EXT

/*
 * Probes whether a Poketopia-extended mGBA host is attached at REG_CUSTOM_MGBA_EXT_CTRL.
 *
 * Returns:
 *   TRUE if the host echoes CUSTOM_MGBA_EXT_ACK_MAGIC; FALSE on stock mGBA or real GBA.
 * Side effects:
 *   Performs one 16-bit write and one 16-bit read on 0x04FFF800 (harmless open-bus on stock).
 */
bool32 CustomMgbaExt_Probe(void);

/*
 * Reads the live virtual button bitmask from REG_CUSTOM_MGBA_EXT_VKEYS (0x04FFF808).
 *
 * Returns:
 *   Bitmask of CUSTOM_MGBA_VKEY_* bits on modified mGBA, or 0 on stock mGBA / real GBA.
 */
u16 CustomMgbaExt_ReadVirtualKeys(void);

/*
 * Serializes a real struct Pokemon into the 32-byte HPT1 CustomMgbaPreviewMon ABI
 * without mutating the source Pokemon.
 */
void CustomMgbaExt_FillPreviewMonFromPokemon(struct CustomMgbaPreviewMon *outMon, const struct Pokemon *mon, bool32 isOpponent, u8 selectionOrder);

/*
 * Serializes a real struct Pokemon into the 32-byte HPT1 CustomMgbaPreviewMon ABI
 * with explicit Open Team Sheet control. When isOpponent && openSheet, exposes item,
 * ability, 4 moves, Tera type, mint-resolved nature, and Plate/Memory-resolved types
 * while keeping stats[6] strictly zeroed (EV/IV spreads stay hidden).
 */
void CustomMgbaExt_FillPreviewMonFromPokemonEx(struct CustomMgbaPreviewMon *outMon, const struct Pokemon *mon, bool32 isOpponent, u8 selectionOrder, bool32 openSheet);

/*
 * Resolves the effective Open Team Sheet (type1, type2) of a species holding item,
 * reflecting Arceus Plate and Silvally Memory types even when base species is stored.
 */
void CustomMgbaExt_ResolveOpenSheetTypes(enum Species species, enum Item item, u8 *outType1, u8 *outType2);

/*
 * Strips hidden opponent information from an HPT1 preview entry in place.
 *
 * Params:
 *   mon - Preview entry whose typeDisplayPolicy bits 0-1 are already set.
 *
 * Side effects:
 *   Clears item, ability, moves, Tera type, stats, selection order, and nature
 *   bits. TYPE_DISPLAY_HIDDEN collapses species to its base form and types to
 *   TYPE_MYSTERY; TYPE_DISPLAY_BASE_ONLY collapses species and types to the base
 *   form. NULL or empty entries are left untouched.
 */
void CustomMgbaExt_RedactOpponentPreviewMon(struct CustomMgbaPreviewMon *mon);

/*
 * Populates the v4 horizontal Team Preview HPT1 packet from real player/opponent
 * struct Pokemon arrays and commits it to the mGBA host via unused I/O registers.
 */
void CustomMgbaExt_PublishTeamPreviewFromParties(const struct Pokemon *playerParty, u8 playerCount, const struct Pokemon *opponentParty, u8 opponentCount, const u8 *playerSelectionOrder, u8 focusSide, u8 focusSlot, enum CustomMgbaDetailTab tab, u8 pickCount, const u8 *titleUtf8);

/*
 * Resolves the opponent type-disclosure policy for a given species.
 *
 * Params:
 *   species - Species enum value.
 * Returns:
 *   TYPE_DISPLAY_HIDDEN for Arceus forms (protects Plate mindgames),
 *   TYPE_DISPLAY_BASE_ONLY for Silvally forms (hides Memory-induced type change),
 *   TYPE_DISPLAY_PUBLIC for Urshifu and all other species.
 */
enum TypeDisplayPolicy CustomMgbaExt_GetTypeDisplayPolicy(enum Species species);

/*
 * Populates the v4 horizontal 6-vs-6 Team Preview PoC packet in EWRAM and commits it
 * to the host via the unused I/O register pair (REG_CUSTOM_MGBA_EXT_PTR + CTRL).
 *
 * Params:
 *   focusSide - 0 for player party (left), 1 for opponent party (right).
 *   focusSlot - Highlighted slot index [0..5] (clamped to 5 if out of range).
 *   tab       - Active bottom detail tab (CUSTOM_MGBA_TAB_MOVES or CUSTOM_MGBA_TAB_STATS).
 * Preconditions: EWRAM is initialized.
 * Postconditions: sCustomMgbaExtPacket contains valid HPT1 metadata and CTRL doorbell fired.
 */
void CustomMgbaExt_PublishTeamPreviewDemo(u8 focusSide, u8 focusSlot, enum CustomMgbaDetailTab tab);

/*
 * Signals the mGBA host to dismiss any active HD UI overlay and return to 3x GBA video.
 *
 * Postconditions: sCustomMgbaExtPacket.screenId == CUSTOM_MGBA_CMD_HIDE and CTRL doorbell fired.
 */
void CustomMgbaExt_HideOverlay(void);

/*
 * Returns a read-only pointer to the most recently published EWRAM extension packet.
 *
 * Returns:
 *   Non-NULL pointer to static EWRAM packet buffer (valid for inspection and unit tests).
 */
const struct CustomMgbaExtPacket *CustomMgbaExt_GetLastPacket(void);

/*
 * Copies a populated HPT2 Battle Team Editor packet into the static EWRAM
 * transfer buffer, increments its monotonic sequence, and notifies the host.
 * No-op if pkt is NULL.
 */
void CustomMgbaExt_PublishTeamEditor(const struct CustomMgbaTeamEditorPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPT2 Team Editor
 * packet buffer in EWRAM (valid for inspection and unit tests).
 */
const struct CustomMgbaTeamEditorPacket *CustomMgbaExt_GetLastEditorPacket(void);

/*
 * Copies a populated HPT3 Status Editor packet into the static EWRAM transfer
 * buffer, increments its monotonic sequence, stamps header invariants, and rings
 * the host doorbell (CUSTOM_MGBA_CMD_STATUS_EDITOR_V1).
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 * Preconditions:
 *   EWRAM is initialized.
 * Postconditions:
 *   sCustomMgbaStatusPacket holds valid HPT3 v1 metadata and CTRL doorbell fired.
 */
void CustomMgbaExt_PublishStatusEditor(const struct CustomMgbaStatusEditorPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPT3 Status Editor
 * packet buffer in EWRAM (valid for inspection and unit tests).
 *
 * Returns:
 *   Non-NULL pointer to static EWRAM packet buffer.
 */
const struct CustomMgbaStatusEditorPacket *CustomMgbaExt_GetLastStatusEditorPacket(void);

/*
 * Copies a populated HPT4 Move Editor packet into the static EWRAM transfer
 * buffer, increments its monotonic sequence, stamps header invariants, and rings
 * the host doorbell (CUSTOM_MGBA_CMD_MOVE_EDITOR_V1).
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 * Preconditions:
 *   EWRAM is initialized.
 * Postconditions:
 *   sCustomMgbaMovePacket holds valid HPT4 v1 metadata and CTRL doorbell fired.
 */
void CustomMgbaExt_PublishMoveEditor(const struct CustomMgbaMoveEditorPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPT4 Move Editor
 * packet buffer in EWRAM (valid for inspection and unit tests).
 *
 * Returns:
 *   Non-NULL pointer to static EWRAM packet buffer.
 */
const struct CustomMgbaMoveEditorPacket *CustomMgbaExt_GetLastMoveEditorPacket(void);

/*
 * Copies a populated HPT5 Battle Field HUD packet into the static EWRAM transfer
 * buffer, increments its monotonic sequence, stamps header invariants, and rings
 * the host doorbell (CUSTOM_MGBA_CMD_BATTLE_HUD_V1).
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 * Preconditions:
 *   EWRAM is initialized.
 * Postconditions:
 *   sCustomMgbaBattleHudPacket holds valid HPT5 v1 metadata and CTRL doorbell fired.
 */
void CustomMgbaExt_PublishBattleHud(const struct CustomMgbaBattleHudPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPT5 Battle Field
 * HUD packet buffer in EWRAM (valid for inspection and unit tests).
 *
 * Returns:
 *   Non-NULL pointer to static EWRAM packet buffer.
 */
const struct CustomMgbaBattleHudPacket *CustomMgbaExt_GetLastBattleHudPacket(void);

/*
 * Copies a populated 32-byte HPT6 non-modal live battle HUD packet into EWRAM,
 * stamps header invariants, and rings CUSTOM_MGBA_CMD_BATTLE_LIVE_V1.
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 */
void CustomMgbaExt_PublishBattleLive(const struct CustomMgbaBattleLivePacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPT6 live battle
 * packet buffer in EWRAM (valid for inspection and unit tests).
 */
const struct CustomMgbaBattleLivePacket *CustomMgbaExt_GetLastBattleLivePacket(void);

/*
 * Copies a populated 464-byte HPT7 Poketopia Colosseum packet into EWRAM,
 * stamps header invariants, increments sequence, and rings CUSTOM_MGBA_CMD_COLOSSEUM_V1.
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 */
void CustomMgbaExt_PublishColosseum(const struct CustomMgbaColosseumPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPT7 Colosseum
 * packet buffer in EWRAM (valid for inspection and unit tests).
 */
const struct CustomMgbaColosseumPacket *CustomMgbaExt_GetLastColosseumPacket(void);

/*
 * Copies a populated 464-byte HPT8 HD Battle Command UI packet into EWRAM,
 * stamps header invariants, increments sequence, and rings CUSTOM_MGBA_CMD_BATTLE_UI_V1.
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 */
void CustomMgbaExt_PublishBattleUi(const struct CustomMgbaBattleUiPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPT8 Battle UI
 * packet buffer in EWRAM (valid for inspection and unit tests).
 */
const struct CustomMgbaBattleUiPacket *CustomMgbaExt_GetLastBattleUiPacket(void);

/* -------------------------------------------------------------------------
 * HPT9 v1: 720x480 HD Party Screen (Field Emerald + In-Battle Switch Stadium)
 * ------------------------------------------------------------------------- */

enum CustomMgbaPartyMode
{
    CUSTOM_MGBA_PARTY_MODE_FIELD = 0,     /* Overworld Start Menu / Field party (Emerald theme) */
    CUSTOM_MGBA_PARTY_MODE_IN_BATTLE = 1, /* Mid-battle switch / forced send-out (Stadium theme) */
};

enum CustomMgbaPartySubState
{
    CUSTOM_MGBA_PARTY_SUB_BROWSE = 0,      /* Normal 6-slot list navigation */
    CUSTOM_MGBA_PARTY_SUB_ACTION_MENU = 1, /* Main A-button popup over right detail pane */
    CUSTOM_MGBA_PARTY_SUB_REORDER = 2,     /* Picking destination slot to swap order */
    CUSTOM_MGBA_PARTY_SUB_ITEM_MENU = 3,   /* Give / Take / Move / Mail submenu */
    CUSTOM_MGBA_PARTY_SUB_BANNER = 4,      /* Blocking error/status message (e.g. already out) */
    CUSTOM_MGBA_PARTY_SUB_YESNO = 5,       /* Yes/No confirmation prompt (e.g. swap held item) */
};

enum CustomMgbaPartyOppTrackerMode
{
    CUSTOM_MGBA_PARTY_OPP_NONE = 0,          /* Field mode (no opponent strip) */
    CUSTOM_MGBA_PARTY_OPP_PREVIEW_6 = 1,     /* 6-mon preview battle (Colosseum / Team Preview) */
    CUSTOM_MGBA_PARTY_OPP_TRAINER_BLIND = 2, /* Overworld trainer without preview (? until seen) */
    CUSTOM_MGBA_PARTY_OPP_WILD_1 = 3,        /* Wild battle (1 opponent slot only) */
};

enum CustomMgbaPartyOppState
{
    CUSTOM_MGBA_PARTY_OPP_STATE_EMPTY = 0,
    CUSTOM_MGBA_PARTY_OPP_STATE_UNSEEN_PREVIEW = 1, /* Previewed species, dimmed until sent out */
    CUSTOM_MGBA_PARTY_OPP_STATE_UNSEEN_BLIND = 2,   /* Blind trainer slot: '?' Pokeball only */
    CUSTOM_MGBA_PARTY_OPP_STATE_SEEN_BENCH = 3,     /* Previously sent out, currently benched */
    CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_LEFT = 4,    /* Currently on opponent Left (or Singles) */
    CUSTOM_MGBA_PARTY_OPP_STATE_ACTIVE_RIGHT = 5,   /* Currently on opponent Right (Doubles) */
    CUSTOM_MGBA_PARTY_OPP_STATE_FAINTED = 6,        /* Revealed and fainted */
};

enum CustomMgbaPartyActionCode
{
    CUSTOM_MGBA_PARTY_ACT_NONE = 0,
    CUSTOM_MGBA_PARTY_ACT_SUMMARY = 1,
    CUSTOM_MGBA_PARTY_ACT_SWITCH_ORDER = 2,
    CUSTOM_MGBA_PARTY_ACT_SHIFT_IN = 3,
    CUSTOM_MGBA_PARTY_ACT_SEND_OUT = 4,
    CUSTOM_MGBA_PARTY_ACT_ITEM = 5,
    CUSTOM_MGBA_PARTY_ACT_GIVE_ITEM = 6,
    CUSTOM_MGBA_PARTY_ACT_TAKE_ITEM = 7,
    CUSTOM_MGBA_PARTY_ACT_MOVE_ITEM = 8,
    CUSTOM_MGBA_PARTY_ACT_MAIL = 9,
    CUSTOM_MGBA_PARTY_ACT_READ_MAIL = 10,
    CUSTOM_MGBA_PARTY_ACT_TAKE_MAIL = 11,
    CUSTOM_MGBA_PARTY_ACT_CUSTOM_STATUS = 12,
    CUSTOM_MGBA_PARTY_ACT_CUSTOM_MOVES = 13,
    CUSTOM_MGBA_PARTY_ACT_FIELD_MOVE = 14,
    CUSTOM_MGBA_PARTY_ACT_CANCEL = 15,
};

enum CustomMgbaPartyMsgCode
{
    CUSTOM_MGBA_PARTY_MSG_NONE = 0,
    CUSTOM_MGBA_PARTY_MSG_ALREADY_IN_BATTLE = 1,
    CUSTOM_MGBA_PARTY_MSG_NO_ENERGY = 2,
    CUSTOM_MGBA_PARTY_MSG_EGG_CANT_BATTLE = 3,
    CUSTOM_MGBA_PARTY_MSG_CANT_SWITCH_OUT = 4,
    CUSTOM_MGBA_PARTY_MSG_ALREADY_SELECTED = 5,
    CUSTOM_MGBA_PARTY_MSG_MOVE_TO_WHERE = 6,
    CUSTOM_MGBA_PARTY_MSG_TOOK_ITEM = 7,
    CUSTOM_MGBA_PARTY_MSG_NO_HELD_ITEM = 8,
    CUSTOM_MGBA_PARTY_MSG_BAG_FULL = 9,
    CUSTOM_MGBA_PARTY_MSG_ALREADY_HOLDING = 10,
    CUSTOM_MGBA_PARTY_MSG_GENERIC_BUSY = 11,
};

/* CustomMgbaPartyUiPacket.flags bitmasks */
#define CUSTOM_MGBA_PARTY_FLAG_FORCED_SWITCH    (1u << 0) /* Faint/VoltSwitch send-out; B disabled */
#define CUSTOM_MGBA_PARTY_FLAG_CAN_STATUS_HPT3  (1u << 1) /* [ZL] HPT3 available on focused mon */
#define CUSTOM_MGBA_PARTY_FLAG_CAN_MOVES_HPT4   (1u << 2) /* [ZR] HPT4 available on focused mon */
#define CUSTOM_MGBA_PARTY_FLAG_CAN_HUD_HPT5     (1u << 3) /* [ZL] HPT5 Field HUD toggle available */
#define CUSTOM_MGBA_PARTY_FLAG_YESNO_CURSOR_NO  (1u << 4) /* Yes/No highlight on NO (0 = YES) */
#define CUSTOM_MGBA_PARTY_FLAG_SWITCH_BLOCKED   (1u << 5) /* Focused mon cannot switch in right now */
#define CUSTOM_MGBA_PARTY_FLAG_CAN_REORDER      (1u << 6) /* [Y] quick reorder available (>=2 mons) */

/* CustomMgbaPartySlot.slotFlags bitmasks */
#define CUSTOM_MGBA_PARTY_SLOT_EGG              (1u << 0)
#define CUSTOM_MGBA_PARTY_SLOT_SHINY            (1u << 1)
#define CUSTOM_MGBA_PARTY_SLOT_MAIL             (1u << 2)
#define CUSTOM_MGBA_PARTY_SLOT_ON_FIELD_LEFT    (1u << 3)
#define CUSTOM_MGBA_PARTY_SLOT_ON_FIELD_RIGHT   (1u << 4)
#define CUSTOM_MGBA_PARTY_SLOT_CANNOT_SWITCH    (1u << 5)
#define CUSTOM_MGBA_PARTY_SLOT_FAINTED          (1u << 6)
#define CUSTOM_MGBA_PARTY_SLOT_ALREADY_CHOSEN   (1u << 7) /* Doubles: chosen by partner flank */

/* CustomMgbaPartyOppSlot.revealFlags bitmasks */
#define CUSTOM_MGBA_PARTY_OPP_MEGA_REVEALED     (1u << 0) /* Observed Mega form on field */
#define CUSTOM_MGBA_PARTY_OPP_TYPE_FORM_REVEALED (1u << 1) /* Arceus/Silvally type disclosed on send-out */
#define CUSTOM_MGBA_PARTY_OPP_TERA_REVEALED     (1u << 2) /* Observed active Terastallization */
#define CUSTOM_MGBA_PARTY_OPP_DYNAMAX_REVEALED  (1u << 3) /* Observed active Dynamax */

/*
 * 20-byte compact player party row descriptor for HPT9 left list (2-byte aligned).
 */
struct CustomMgbaPartySlot
{
    /*0x00*/ u16 species;      /* SPECIES_NONE (0) when empty */
    /*0x02*/ u16 heldItem;     /* ITEM_NONE (0) when empty */
    /*0x04*/ u16 hp;           /* Current HP */
    /*0x06*/ u16 maxHp;        /* Max HP */
    /*0x08*/ u8 level;         /* 1..100 */
    /*0x09*/ u8 gender;        /* 0 = genderless, 1 = male, 2 = female */
    /*0x0A*/ u8 type1;         /* enum Type */
    /*0x0B*/ u8 type2;         /* enum Type */
    /*0x0C*/ u8 statusAilment; /* CUSTOM_MGBA_BATTLE_STATUS_* */
    /*0x0D*/ u8 pokeball;      /* enum PokeBall (0..27) */
    /*0x0E*/ u8 slotFlags;     /* Bitmask of CUSTOM_MGBA_PARTY_SLOT_* */
    /*0x0F*/ u8 teraType;      /* enum Type (0 = none) */
    /*0x10*/ u8 hpPercent;     /* 0..100 */
    /*0x11*/ u8 reserved[3];   /* Explicit zero padding */
};

/*
 * 96-byte focused player mon detail block for HPT9 right pane (4-byte aligned).
 */
struct CustomMgbaPartyFocusDetail
{
    /*0x00*/ u16 species;
    /*0x02*/ u16 ability;
    /*0x04*/ u16 heldItem;
    /*0x06*/ u16 moves[4];
    /*0x0E*/ u8 movePp[4];
    /*0x12*/ u8 moveMaxPp[4];
    /*0x16*/ u8 moveTypes[4];
    /*0x1A*/ u8 moveCategories[4]; /* enum DamageCategory */
    /*0x1E*/ u8 moveEffVsOpp[4];   /* Packed 4-bit CustomMgbaTypeEffCode: lo=Opp0, hi=Opp1 */
    /*0x22*/ u16 stats[6];         /* [HP, Atk, Def, SpA, SpD, Spe] */
    /*0x2E*/ u8 evs[6];            /* [HP, Atk, Def, SpA, SpD, Spe] */
    /*0x34*/ u8 nature;            /* Effective mint nature (0..24) */
    /*0x35*/ u8 originalNature;    /* Birth nature (0..24) */
    /*0x36*/ u8 teraType;          /* enum Type */
    /*0x37*/ u8 isEgg;             /* 1 if Egg */
    /*0x38*/ u8 isShiny;           /* 1 if shiny */
    /*0x39*/ u8 gender;            /* 0 = none, 1 = male, 2 = female */
    /*0x3A*/ u8 pokeball;          /* enum PokeBall (0..27) */
    /*0x3B*/ u8 friendship;        /* Friendship or egg cycles */
    /*0x3C*/ u16 movePower[4];     /* Base move power (0/1 = status/variable) */
    /*0x44*/ u32 personality;      /* Mon personality (forms / visual consistency) */
    /*0x48*/ u16 passiveAbility;   /* Focused mon species passive when bit 29 ON (0 when Egg/OFF/dup) */
    /*0x4A*/ u8 passiveExp;        /* Current 6-bit passive unlock EXP [0..63] */
    /*0x4B*/ u8 passiveExpReq;     /* Required passive unlock EXP [4..60] */
    /*0x4C*/ u8 passiveFlags;      /* CUSTOM_MGBA_PASSIVE_FLAG_* */
    /*0x4D*/ u8 reserved[19];      /* Explicit zero padding to exact 96 B */
};

/*
 * 12-byte public opponent tracker slot for HPT9 in-battle top strip (2-byte aligned).
 * Never carries opponent raw HP, maxHp, heldItem, unrevealed Tera, or Illusion identity.
 */
struct CustomMgbaPartyOppSlot
{
    /*0x00*/ u16 species;           /* 0 when EMPTY or UNSEEN_BLIND; Mega form once observed */
    /*0x02*/ u8 state;              /* enum CustomMgbaPartyOppState */
    /*0x03*/ u8 type1;              /* Public type1 (TYPE_MYSTERY/0 when concealed) */
    /*0x04*/ u8 type2;              /* Public type2 */
    /*0x05*/ u8 typeDisplayPolicy;  /* enum TypeDisplayPolicy (flips to PUBLIC once sent out) */
    /*0x06*/ u8 revealFlags;        /* Bitmask of CUSTOM_MGBA_PARTY_OPP_* */
    /*0x07*/ u8 teraType;           /* Active Tera type only when TERA_REVEALED, else 0 */
    /*0x08*/ u8 hpFrac;             /* Non-numeric 0..255 bar only when seen/active, else 0 */
    /*0x09*/ u8 statusAilment;      /* Public status only when seen/active, else 0 */
    /*0x0A*/ u16 passiveAbility;    /* Strictly revealed opponent passive (0 when concealed/Illusion) */
};

/*
 * 464-byte symmetric EWRAM packet for HPT9 v1 (720x480 HD Party Screen).
 * Must match mgba-poketopia include/mgba/internal/gba/poketopia_ext.h byte-for-byte.
 */
struct CustomMgbaPartyUiPacket
{
    /*0x000*/ u32 magic;              /* CUSTOM_MGBA_EXT_PARTY_UI_MAGIC ("HPT9") */
    /*0x004*/ u16 version;            /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;           /* CUSTOM_MGBA_CMD_PARTY_UI_V1 (0x0009) */
    /*0x008*/ u32 sequence;           /* Monotonic update counter */
    /*0x00C*/ u8 active;              /* 1 = draw HPT9 overlay, 0 = inactive */
    /*0x00D*/ u8 mode;                /* enum CustomMgbaPartyMode */
    /*0x00E*/ u8 subState;            /* enum CustomMgbaPartySubState */
    /*0x00F*/ u8 partyCount;          /* 0..6 */
    /*0x010*/ u8 cursorSlot;          /* Focused player slot [0..5] (or 0xFF if none) */
    /*0x011*/ u8 reorderSrcSlot;      /* Source slot [0..5] in REORDER subState, else 0xFF */
    /*0x012*/ u8 activeFieldMask;     /* Bitmask of player slots currently on field */
    /*0x013*/ u8 activeFieldSlotLeft; /* Player slot [0..5] on Left flank, or 0xFF */
    /*0x014*/ u8 activeFieldSlotRight;/* Player slot [0..5] on Right flank, or 0xFF */
    /*0x015*/ u8 isDoubles;           /* 0 = Singles / Field, 1 = Doubles */
    /*0x016*/ u8 isWild;              /* 0 = Trainer / Field, 1 = Wild battle */
    /*0x017*/ u8 oppTrackerMode;      /* enum CustomMgbaPartyOppTrackerMode */
    /*0x018*/ u8 oppTrackerCount;     /* Valid slots in oppTracker[0..5] */
    /*0x019*/ u8 activeOppSlots[2];   /* Tracker indices on Opp Left/Right, or 0xFF */
    /*0x01B*/ u8 actionCount;         /* Valid entries in actionIds[0..7] */
    /*0x01C*/ u8 actionCursor;        /* Focused action index in actionIds[] */
    /*0x01D*/ u8 flags;               /* Bitmask of CUSTOM_MGBA_PARTY_FLAG_* */
    /*0x01E*/ u8 messageId;           /* enum CustomMgbaPartyMsgCode */
    /*0x01F*/ u8 headerReserved;      /* Explicit alignment padding (0) */

    /*0x020*/ struct CustomMgbaPartySlot slots[6];      /* 120 B */
    /*0x098*/ struct CustomMgbaPartyFocusDetail focus;  /*  96 B */
    /*0x0F8*/ struct CustomMgbaPartyOppSlot oppTracker[6]; /* 72 B */
    /*0x140*/ u8 actionIds[8];                          /*   8 B */
    /*0x148*/ u16 actionMoveIds[8];                     /*  16 B */
    /*0x158*/ u16 bannerItemId;                         /*   2 B */
    /*0x15A*/ u16 bannerSpeciesId;                      /*   2 B */
    /*0x15C*/ u8 balanceModeMask;                       /* CustomBalance_GetActiveModeMask() (bits 0..6) */
    /*0x15D*/ u8 partyPassiveUnlockedMask;              /* bits 0..5 = player slot unlocked; bit 7 = valid */
    /*0x15E*/ u16 partyPassiveAbilities[6];             /* Player party slots [0..5] effective/public passive */
    /*0x16A*/ u16 timerTurnTenths;                      /* In-battle turn clock in tenths [0..600]; 0 in field */
    /*0x16C*/ u16 timerTotalSeconds;                    /* In-battle match clock in seconds [0..900]; 0 in field */
    /*0x16E*/ u8 timerFlags;                            /* CUSTOM_BTIMER_HUD_* bitmask; 0 in field */
    /*0x16F*/ u8 timerReserved[3];                      /* Explicit padding to 0x172 */
    /*0x172*/ u8 reserved[94];                          /* 94 B padding -> exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaPartySlot) == 20, CustomMgbaPartySlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaPartyFocusDetail) == 96, CustomMgbaPartyFocusDetailAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyFocusDetail, passiveAbility) == 0x48, CustomMgbaPartyFocusPassiveOffset);
STATIC_ASSERT(sizeof(struct CustomMgbaPartyOppSlot) == 12, CustomMgbaPartyOppSlotAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyOppSlot, passiveAbility) == 0x0A, CustomMgbaPartyOppPassiveOffset);
STATIC_ASSERT(sizeof(struct CustomMgbaPartyUiPacket) == 464, CustomMgbaPartyUiPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyUiPacket, balanceModeMask) == 0x15C, CustomMgbaPartyBalanceMaskOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyUiPacket, partyPassiveAbilities) == 0x15E, CustomMgbaPartyPassivesOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyUiPacket, timerTurnTenths) == 0x16A, CustomMgbaPartyTimerTurnOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyUiPacket, timerTotalSeconds) == 0x16C, CustomMgbaPartyTimerTotalOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyUiPacket, timerFlags) == 0x16E, CustomMgbaPartyTimerFlagsOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyUiPacket, reserved) == 0x172, CustomMgbaPartyReservedOffset);

/*
 * Copies a populated 464-byte HPT9 HD Party Screen packet into EWRAM,
 * stamps header invariants, increments sequence, and rings CUSTOM_MGBA_CMD_PARTY_UI_V1.
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 */
void CustomMgbaExt_PublishPartyUi(const struct CustomMgbaPartyUiPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPT9 Party UI
 * packet buffer in EWRAM (valid for inspection and unit tests).
 */
const struct CustomMgbaPartyUiPacket *CustomMgbaExt_GetLastPartyUiPacket(void);

/*
 * Active tab selector inside the 720x480 HD Poketopia Scout UI (HPTA v1).
 */
enum CustomMgbaScoutMode
{
    CUSTOM_MGBA_SCOUT_MODE_GACHA = 0,  /* 9-candidate 3x3 weighted rarity gacha */
    CUSTOM_MGBA_SCOUT_MODE_DIRECT = 1, /* Unlocked catalog direct purchase */
    CUSTOM_MGBA_SCOUT_MODE_COUNT = 2,
};

/*
 * Interactive screen phase inside the 720x480 HD Poketopia Scout UI (HPTA v1).
 */
enum CustomMgbaScoutPhase
{
    CUSTOM_MGBA_SCOUT_PHASE_SETUP = 0,        /* Tier select (Gacha) or Catalog list (Direct) */
    CUSTOM_MGBA_SCOUT_PHASE_PICK9 = 1,        /* 3x3 candidate grid after rolling Gacha */
    CUSTOM_MGBA_SCOUT_PHASE_CONFIRM = 2,      /* Claim Gacha candidate or confirm Direct buy */
    CUSTOM_MGBA_SCOUT_PHASE_RESULT = 3,       /* Granted Pokemon celebration modal */
    CUSTOM_MGBA_SCOUT_PHASE_EXIT_CONFIRM = 4, /* Unclaimed PICK9 leave dialog (no refund) */
};

/*
 * Direct Scout ownership filter states packed in CustomMgbaScoutPacket.directFilterPacked.
 */
enum CustomMgbaScoutOwnedFilter
{
    CUSTOM_MGBA_SCOUT_OWNED_ALL = 0,     /* Show all species regardless of ownership */
    CUSTOM_MGBA_SCOUT_OWNED_UNOWNED = 1, /* Show only unowned species (ownedCount == 0) */
    CUSTOM_MGBA_SCOUT_OWNED_ONLY = 2,    /* Show only already-owned species (ownedCount > 0) */
    CUSTOM_MGBA_SCOUT_OWNED_COUNT = 3,
};

/*
 * Direct Scout evolution-stage filter states packed in CustomMgbaScoutPacket.directFilterPacked.
 * When Option bit 38 (CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO) is OFF, ROM clamps
 * the active filter to FINAL_OR_EXC so non-exception pre-evolutions stay hidden.
 */
enum CustomMgbaScoutEvoFilter
{
    CUSTOM_MGBA_SCOUT_EVO_FINAL_OR_EXC = 0, /* Default: final-stage + allowlisted pre-evo exceptions */
    CUSTOM_MGBA_SCOUT_EVO_ALL = 1,          /* Include all scoutable species (requires Option ON) */
    CUSTOM_MGBA_SCOUT_EVO_PRE_EVO_ONLY = 2, /* Show only non-exception pre-evolutions (requires Option ON) */
    CUSTOM_MGBA_SCOUT_EVO_COUNT = 3,
};

/*
 * Rows inside the Direct Scout [Y] Unified Filter & Sort modal.
 */
enum CustomMgbaScoutFilterModalRow
{
    CUSTOM_MGBA_SCOUT_SF_ROW_SORT = 0,  /* Sort order (6 ROM presets) */
    CUSTOM_MGBA_SCOUT_SF_ROW_RANK = 1,  /* Macro species rank filter (ALL / F..EX) */
    CUSTOM_MGBA_SCOUT_SF_ROW_OWNED = 2, /* Ownership filter (ALL / UNOWNED / OWNED) */
    CUSTOM_MGBA_SCOUT_SF_ROW_EVO = 3,   /* Evolution stage filter (FINAL+EXC / ALL / PRE-EVO; locked when Option OFF) */
    CUSTOM_MGBA_SCOUT_SF_ROW_RESET = 4, /* Reset sort & filters to defaults and close */
    CUSTOM_MGBA_SCOUT_SF_ROW_COUNT = 5,
};

#define CUSTOM_MGBA_SCOUT_ROW_PACK_RARITY_TIER(rarity, tier) \
    ((u8)(((rarity) & 0x0Fu) | (((tier) & 0x0Fu) << 4)))
#define CUSTOM_MGBA_SCOUT_ROW_GET_RARITY(packed) ((u8)((packed) & 0x0Fu))
#define CUSTOM_MGBA_SCOUT_ROW_GET_TIER(packed)   ((u8)(((packed) >> 4) & 0x0Fu))

/* Bit 7 of CustomMgbaScoutPacket.freeFlags carries CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO (bits 0..3 hold economy free mask). */
#define CUSTOM_MGBA_SCOUT_FREE_FLAG_PRE_EVO_POOL (1u << 7)

#define CUSTOM_MGBA_SCOUT_DFILT_OWNED_MASK   0x03u
#define CUSTOM_MGBA_SCOUT_DFILT_MODAL_OPEN   (1u << 2)
#define CUSTOM_MGBA_SCOUT_DFILT_CURSOR_SHIFT 3u
#define CUSTOM_MGBA_SCOUT_DFILT_CURSOR_MASK  (0x07u << CUSTOM_MGBA_SCOUT_DFILT_CURSOR_SHIFT)
#define CUSTOM_MGBA_SCOUT_DFILT_EVO_SHIFT    6u
#define CUSTOM_MGBA_SCOUT_DFILT_EVO_MASK     (0x03u << CUSTOM_MGBA_SCOUT_DFILT_EVO_SHIFT)
#define CUSTOM_MGBA_SCOUT_PACK_DIRECT_FILTER(ownedFlt, modalOpen, modalCur, evoFlt) \
    ((u8)(((ownedFlt) & CUSTOM_MGBA_SCOUT_DFILT_OWNED_MASK) \
        | ((modalOpen) ? CUSTOM_MGBA_SCOUT_DFILT_MODAL_OPEN : 0u) \
        | (((modalCur) & 0x07u) << CUSTOM_MGBA_SCOUT_DFILT_CURSOR_SHIFT) \
        | (((evoFlt) & 0x03u) << CUSTOM_MGBA_SCOUT_DFILT_EVO_SHIFT)))
#define CUSTOM_MGBA_SCOUT_GET_OWNED_FILTER(packed)     ((u8)((packed) & CUSTOM_MGBA_SCOUT_DFILT_OWNED_MASK))
#define CUSTOM_MGBA_SCOUT_IS_FILTER_MODAL_OPEN(packed) (((packed) & CUSTOM_MGBA_SCOUT_DFILT_MODAL_OPEN) != 0u)
#define CUSTOM_MGBA_SCOUT_GET_FILTER_CURSOR(packed)    ((u8)(((packed) & CUSTOM_MGBA_SCOUT_DFILT_CURSOR_MASK) >> CUSTOM_MGBA_SCOUT_DFILT_CURSOR_SHIFT))
#define CUSTOM_MGBA_SCOUT_GET_EVO_FILTER(packed)       ((u8)(((packed) & CUSTOM_MGBA_SCOUT_DFILT_EVO_MASK) >> CUSTOM_MGBA_SCOUT_DFILT_EVO_SHIFT))

/*
 * 16-byte compact Gacha candidate card serialized into HPTA v1 (2-byte aligned).
 */
struct CustomMgbaScoutCard
{
    /*0x00*/ u16 species;    /* Species ID (0 = empty) */
    /*0x02*/ u16 ability;    /* Active ability ID */
    /*0x04*/ u16 ownedCount; /* Exact species owned count in Party + PC (0 = unowned / NEW) */
    /*0x06*/ u16 move0;      /* Primary move ID */
    /*0x08*/ u8 level;       /* 50 */
    /*0x09*/ u8 rarity;      /* enum CustomScoutRarity (0=N, 1=R, 2=SR, 3=UR) */
    /*0x0A*/ u8 type1;       /* Primary species type */
    /*0x0B*/ u8 type2;       /* Secondary species type */
    /*0x0C*/ u8 teraType;    /* Effective enum Type */
    /*0x0D*/ u8 nature;      /* Hidden nature (0..24) */
    /*0x0E*/ u8 isShiny;     /* 0 or 1 */
    /*0x0F*/ u8 flags;       /* bit 0 = claimed, bit 1 = ivSpeedZero */
};

/*
 * 16-byte compact Direct Scout catalog row serialized into HPTA v1 (4-byte aligned).
 */
struct CustomMgbaScoutCatalogRow
{
    /*0x00*/ u32 price;        /* Effective yen price (0 when free) */
    /*0x04*/ u16 species;      /* Species ID */
    /*0x06*/ u16 ability;      /* Default ability ID */
    /*0x08*/ u16 catalogIndex; /* Absolute index in sScoutCatalog */
    /*0x0A*/ u8 rarityAndTier; /* Low nibble = rarity (0..3), high nibble = requiredTier (0..3) */
    /*0x0B*/ u8 ownedCount;    /* Exact species owned count in Party + PC (0..255 saturated) */
    /*0x0C*/ u8 type1;         /* Primary species type */
    /*0x0D*/ u8 type2;         /* Secondary species type */
    /*0x0E*/ u8 unlocked;      /* 1 = unlocked, 0 = locked */
    /*0x0F*/ u8 nature;        /* Default nature (0..24) */
};

/*
 * 464-byte HPTA v1 720x480 HD Poketopia Scout packet mirrored symmetrically by
 * mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaScoutPacket
{
    /*0x000*/ u32 magic;              /* CUSTOM_MGBA_EXT_SCOUT_MAGIC ("HPTA") */
    /*0x004*/ u16 version;            /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;           /* CUSTOM_MGBA_CMD_SCOUT_V1 (0x000A) */
    /*0x008*/ u32 sequence;           /* Monotonic update counter */

    /*0x00C*/ u32 playerMoney;        /* Live decrypted player Money */
    /*0x010*/ u32 activeCost;         /* Effective cost of selected tier or Direct mon */
    /*0x014*/ u32 baseCost;           /* Nominal cost before free-flag override */
    /*0x018*/ u16 playerBp;           /* Live SaveBlock3 BP balance (read-only header info) */
    /*0x01A*/ u16 freeSlots;          /* Open Party + PC storage slots */
    /*0x01C*/ u16 directTotal;        /* Total entries in Direct Scout catalog */
    /*0x01E*/ u16 directCursor;       /* Absolute cursor in [0, directTotal) */
    /*0x020*/ u16 directScroll;       /* First visible row index */
    /*0x022*/ u16 resultSpecies;      /* Species granted on RESULT modal */

    /*0x024*/ u8 mode;                /* enum CustomMgbaScoutMode (0=Gacha, 1=Direct) */
    /*0x025*/ u8 phase;               /* enum CustomMgbaScoutPhase (0..4) */
    /*0x026*/ u8 unlockedTier;        /* Highest unlocked Scout tier [0..3] */
    /*0x027*/ u8 selectedTier;        /* Focused Gacha tier [0..3] */
    /*0x028*/ u8 masterBonusMask;     /* Bit t == 1 if Master clear odds boost tier t */
    /*0x029*/ u8 freeFlags;           /* bits 0..3 effective economy free mask (bit 0 = Scout); bit 7 = pre-evo pool ON */
    /*0x02A*/ u8 sandboxUnlocked;     /* 1 = Sandbox Unlock (bit 11) ON */
    /*0x02B*/ u8 gachaCursor;         /* Focused cell [0..8] in 3x3 PICK9 grid */
    /*0x02C*/ u8 confirmCursor;       /* 0 = NO (safe default for EXIT_CONFIRM), 1 = YES */
    /*0x02D*/ u8 directSortMode;      /* enum CustomMgbaScoutDirectSort (0..5) */
    /*0x02E*/ u8 directVisibleCount;  /* Populated entries in directRows[] (0..8) */
    /*0x02F*/ u8 resultRarity;        /* Granted rarity [0..3] */
    /*0x030*/ u8 resultDest;          /* enum CustomScoutGrantDest (0..2) */
    /*0x031*/ u8 resultBoxId;         /* PC box index (0..13), or 0xFF */
    /*0x032*/ u8 resultBoxPos;        /* PC slot index (0..29), or 0xFF */
    /*0x033*/ u8 statusCode;          /* enum CustomScoutResult */
    /*0x034*/ u8 activeWeights[4];    /* Active % weights [N, R, SR, UR] for selectedTier */

    /*0x038*/ struct CustomMgbaScoutCard candidates[CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT];
    /*0x0C8*/ struct CustomMgbaScoutCatalogRow directRows[CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE];
    /*0x148*/ u8 statusUtf8[64];      /* NUL-terminated UTF-8 feedback or error toast */
    /*0x188*/ u8 directRankFilter;    /* 0 = ALL, 1..9 = CUSTOM_SPECIES_TIER_F..EX + 1 */
    /*0x189*/ u8 balanceModeMask;     /* CustomBalance_GetActiveModeMask() (bits 0..6; bit 6 = Champions) */
    /*0x18A*/ u16 candidatePassiveAbilities[CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT]; /* Effective Gacha passives (0 when OFF) */
    /*0x19C*/ u16 directPassiveAbilities[CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE];     /* Effective Direct passives (0 when OFF) */
    /*0x1AC*/ u16 candidatePassiveUnlockedMask; /* Bit i == 1 if candidates[i] species passive is unlocked */
    /*0x1AE*/ u8 candidateModMasks[CUSTOM_MGBA_SCOUT_CANDIDATE_COUNT];          /* CUSTOM_POKEDEX_MOD_* per Gacha card */
    /*0x1B7*/ u8 directModMasks[CUSTOM_MGBA_SCOUT_DIRECT_VISIBLE];              /* CUSTOM_POKEDEX_MOD_* per Direct row */
    /*0x1BF*/ u8 directPassiveUnlockedMask;     /* Bit i == 1 if directRows[i] species passive is unlocked */
    /*0x1C0*/ u8 focusedEffStats[6];            /* Focused entry effective base stats [HP,Atk,Def,SpA,SpD,Spe] */
    /*0x1C6*/ u8 focusedVanillaStats[6];        /* Focused entry vanilla base stats [HP,Atk,Def,SpA,SpD,Spe] */
    /*0x1CC*/ u8 focusedTeraType;               /* Focused Gacha/Direct entry Tera type (0 when unset) */
    /*0x1CD*/ u8 focusedAbilitySpecModMask;     /* CUSTOM_POKEDEX_ABSPEC_SLOT0 (normal) | _PASSIVE (passive) */
    /*0x1CE*/ u8 focusedPassiveFlags;           /* CUSTOM_MGBA_PASSIVE_FLAG_* for focused entry */
    /*0x1CF*/ u8 directFilterPacked;            /* bits 0..1 ownedFilter, bit 2 [Y] modal open, bits 3..5 cursor, bits 6..7 evoFilter */
};

STATIC_ASSERT(sizeof(struct CustomMgbaScoutCard) == 16, CustomMgbaScoutCardAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaScoutCatalogRow) == 16, CustomMgbaScoutCatalogRowAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaScoutPacket) == 464, CustomMgbaScoutPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, balanceModeMask) == 0x189, CustomMgbaScoutBalanceMaskOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, candidatePassiveAbilities) == 0x18A, CustomMgbaScoutCandPassiveOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, directPassiveAbilities) == 0x19C, CustomMgbaScoutDirectPassiveOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, candidatePassiveUnlockedMask) == 0x1AC, CustomMgbaScoutCandUnlockOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, candidateModMasks) == 0x1AE, CustomMgbaScoutCandModOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, directModMasks) == 0x1B7, CustomMgbaScoutDirectModOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, directPassiveUnlockedMask) == 0x1BF, CustomMgbaScoutDirectUnlockOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, focusedEffStats) == 0x1C0, CustomMgbaScoutFocusEffStatsOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, focusedVanillaStats) == 0x1C6, CustomMgbaScoutFocusVanStatsOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, focusedTeraType) == 0x1CC, CustomMgbaScoutFocusTeraOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, focusedAbilitySpecModMask) == 0x1CD, CustomMgbaScoutFocusAbSpecOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, focusedPassiveFlags) == 0x1CE, CustomMgbaScoutFocusPasFlagsOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaScoutPacket, directFilterPacked) == 0x1CF, CustomMgbaScoutDirectFilterPackedOffset);

/*
 * Copies a populated 464-byte HPTA HD Poketopia Scout packet into EWRAM,
 * stamps header invariants, increments sequence, and rings CUSTOM_MGBA_CMD_SCOUT_V1.
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 */
void CustomMgbaExt_PublishScout(const struct CustomMgbaScoutPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTA Scout
 * packet buffer in EWRAM (valid for inspection and unit tests).
 */
const struct CustomMgbaScoutPacket *CustomMgbaExt_GetLastScoutPacket(void);

/*
 * 8-byte host gimmick plan returned at HPTB v1.1 offset 0x120.
 */
struct CustomMgbaAiGimmickPlan
{
    u8 recMegaSlot;       /* 0..outCount-1 in selected party, or 0xFF */
    u8 recDmaxSlot;       /* 0..outCount-1 in selected party, or 0xFF */
    u8 recTeraSlot;       /* 0..outCount-1 in selected party, or 0xFF */
    u8 recZSlot;          /* 0..outCount-1 in selected party, or 0xFF */
    u8 recTeraIntent;     /* CUSTOM_MGBA_AI_TERA_INTENT_* */
    u8 oppPrimaryMegaIdx; /* 0..5 in oppParty, or 0xFF */
    u8 oppPrimaryDmaxIdx; /* 0..5 in oppParty, or 0xFF */
    u8 oppPrimaryTeraIdx; /* 0..5 in oppParty, or 0xFF */
};

/*
 * 32-byte AI-side full roster slot serialized into HPTB v1.1.
 */
struct CustomMgbaAiSelectSelfMon
{
    /*0x00*/ u16 species;
    /*0x02*/ u16 item;
    /*0x04*/ u16 ability;
    /*0x06*/ u16 moves[4];
    /*0x0E*/ u8 teraType;
    /*0x0F*/ u8 level;
    /*0x10*/ u8 type1;
    /*0x11*/ u8 type2;
    /*0x12*/ u16 stats[6]; /* HP, Atk, Def, SpA, SpD, Spe */
    /*0x1E*/ u8 gimmickFlags; /* CUSTOM_MGBA_AI_SELF_GFLAG_* */
    /*0x1F*/ u8 pad;
};

/*
 * 8-byte opponent public preview slot serialized into HPTB v1.
 * Hidden fields (item, ability, moves, stats, Tera) are intentionally excluded.
 */
struct CustomMgbaAiSelectOppMon
{
    /*0x00*/ u16 species;
    /*0x02*/ u8 type1;
    /*0x03*/ u8 type2;
    /*0x04*/ u8 typeDisplayPolicy; /* enum TypeDisplayPolicy */
    /*0x05*/ u8 level;
    /*0x06*/ u8 pad[2];
};

#define CUSTOM_MGBA_AI_PASSIVE_MASK_EXPLICIT (1u << 7)

/*
 * 464-byte HPTB v1.1 synchronous RPC packet for host-side AI team selection.
 * Mirrored byte-for-byte in mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 * Host writes outStatus..outPlansEvaluated and outExtFlags/outGimmickPlan back
 * into EWRAM synchronously without changing HD overlay visibility or activeScreen.
 */
/*
 * 16-byte Open Team Sheet opponent disclosure slot carried inside HPTB / HPTL
 * strictly when Open Team Sheet rules are active (ZERO EV/IV/stat disclosure).
 */
struct CustomMgbaAiOppOtsMon
{
    /*0x00*/ u16 item;
    /*0x02*/ u16 ability;
    /*0x04*/ u16 moves[4];
    /*0x0C*/ u8 teraType;
    /*0x0D*/ u8 nature;       /* Effective mint-resolved enum Nature (0..24) */
    /*0x0E*/ u8 gimmickFlags; /* bit 0: G-Max factor, bit 1: can Dynamax */
    /*0x0F*/ u8 flags;        /* bit 0: valid OTS entry */
};

struct CustomMgbaAiSelectPacket
{
    /*0x000*/ u32 magic;               /* CUSTOM_MGBA_EXT_AI_SELECT_MAGIC ("HPTB") */
    /*0x004*/ u16 version;             /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 commandId;           /* CUSTOM_MGBA_CMD_AI_SELECT_V1 (0x000B) */
    /*0x008*/ u32 sequence;            /* Monotonic RPC counter */
    /*0x00C*/ u8 format;               /* 0 = Singles, 1 = Doubles */
    /*0x00D*/ u8 selfCount;            /* Valid AI roster entries (1..6) */
    /*0x00E*/ u8 oppCount;             /* Valid opponent preview entries (1..6) */
    /*0x00F*/ u8 pickCount;            /* Desired AI pick count (1..6) */

    /*0x010*/ u8 hintCoreMask;         /* Optional soft hint bitmask for fixed Colosseum cores */
    /*0x011*/ u8 aceReserveLast;       /* Non-zero in Singles to reserve strongest closer last */
    /*0x012*/ u8 outStatus;            /* Host write-back: CUSTOM_MGBA_AI_SELECT_STATUS_* */
    /*0x013*/ u8 outCount;             /* Host write-back: number of selected slots */
    /*0x014*/ u8 outIndices[6];        /* Host write-back: selected indices into selfParty[] */
    /*0x01A*/ u8 allowedGimmickMask;   /* CUSTOM_MGBA_AI_GIMMICK_* bitmask */
    /*0x01B*/ u8 balanceModeMask;      /* CustomBalance_GetActiveModeMask() (bits 0..5) */
    /*0x01C*/ u32 outDetectedSelfCombo;/* Host write-back: detected AI combo bitmask */
    /*0x020*/ u32 outDetectedOppCombo; /* Host write-back: inferred opponent combo bitmask */
    /*0x024*/ s32 outBestScore;        /* Host write-back: rank-1 blended score */
    /*0x028*/ s32 outWorstScore;       /* Host write-back: rank-1 worst-case score */
    /*0x02C*/ u16 outPlansEvaluated;   /* Host write-back: number of plans scored */
    /*0x02E*/ u8 outExtFlags;          /* Host write-back: CUSTOM_MGBA_AI_EXT_FLAG_* */
    /*0x02F*/ u8 selectionContext;     /* CUSTOM_MGBA_AI_SELECT_CTX_* (0 = strict rank-1) */

    /*0x030*/ struct CustomMgbaAiSelectSelfMon selfParty[6];
    /*0x0F0*/ struct CustomMgbaAiSelectOppMon oppParty[6];
    /*0x120*/ struct CustomMgbaAiGimmickPlan outGimmickPlan;
    /*0x128*/ u32 selectionSeed;       /* Non-zero seed for close-margin weighted draw */
    /*0x12C*/ u8 outSelectedRank;      /* Host write-back: selected variant rank (0..2) */
    /*0x12D*/ u8 outVariantCount;      /* Host write-back: eligible close-margin count (1..3) */
    /*0x12E*/ u8 selfPassiveEligibleMask; /* AI-side 6-mon slots eligible for passive evaluation */
    /*0x12F*/ u8 oppPassiveEligibleMask;  /* Player-side 6-mon slots with unlocked passives */
    /*0x130*/ u8 selfDecoyMask;           /* Bit 7: EXPLICIT flag; bits 0..5: bluff/decoy slots */
    /*0x131*/ u8 sheetFlags;              /* CUSTOM_MGBA_AI_SELECT_SHEET_* (0 = Closed BO1) */
    /*0x132*/ u8 bo3PrevOppPickedMask;    /* Publicly observed opp slots brought in prior BO3 game(s) */
    /*0x133*/ u8 bo3PrevOppLeadMask;      /* Publicly observed opp slots led in prior BO3 game */
    /*0x134*/ struct CustomMgbaAiOppOtsMon oppOts[6]; /* Exact OTS slots when SHEET_OPEN set (96 B) */
    /*0x194*/ u8 reservedTail[60];
};

STATIC_ASSERT(sizeof(struct CustomMgbaAiOppOtsMon) == 16, CustomMgbaAiOppOtsMonAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaAiGimmickPlan) == 8, CustomMgbaAiGimmickPlanAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaAiSelectSelfMon) == 32, CustomMgbaAiSelectSelfMonAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaAiSelectOppMon) == 8, CustomMgbaAiSelectOppMonAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaAiSelectPacket) == 464, CustomMgbaAiSelectPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaAiSelectPacket, selectionContext) == 0x02F, CustomMgbaAiSelectCtxOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaAiSelectPacket, selectionSeed) == 0x128, CustomMgbaAiSelectSeedOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaAiSelectPacket, outSelectedRank) == 0x12C, CustomMgbaAiSelectRankOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaAiSelectPacket, outVariantCount) == 0x12D, CustomMgbaAiSelectVariantCountOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaAiSelectPacket, selfPassiveEligibleMask) == 0x12E, CustomMgbaAiSelectPassiveMaskOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaAiSelectPacket, selfDecoyMask) == 0x130, CustomMgbaAiSelectDecoyMaskOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaAiSelectPacket, sheetFlags) == 0x131, CustomMgbaAiSelectSheetFlagsOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaAiSelectPacket, oppOts) == 0x134, CustomMgbaAiSelectOppOtsOffset);

/*
 * Copies req into EWRAM, rings CUSTOM_MGBA_CMD_AI_SELECT_V1 synchronously,
 * and copies the host's updated response back into *outResp when provided.
 *
 * Precondition:
 *   req != NULL.
 * Returns:
 *   TRUE when a Poketopia-extended mGBA responded with CUSTOM_MGBA_AI_SELECT_STATUS_OK;
 *   FALSE on stock mGBA/hardware, NULL req, or host error (caller must fall back).
 */
bool32 CustomMgbaExt_RequestAiTeamSelect(const struct CustomMgbaAiSelectPacket *req,
                                         struct CustomMgbaAiSelectPacket *outResp);

/*
 * Returns a read-only pointer to the EWRAM HPTB packet buffer from the most
 * recent RPC attempt (valid for diagnostics and unit tests).
 */
const struct CustomMgbaAiSelectPacket *CustomMgbaExt_GetLastAiSelectPacket(void);

/*
 * Top-level focus item indices on the 720x480 Poketopia Home Hub (HPTC v1).
 */
enum CustomMgbaHomeItem
{
    CUSTOM_HOME_ITEM_COLOSSEUM = 0,
    CUSTOM_HOME_ITEM_SCOUT     = 1,
    CUSTOM_HOME_ITEM_TRAINING  = 2,
    CUSTOM_HOME_ITEM_TEAMS     = 3,
    CUSTOM_HOME_ITEM_ORGANIZE  = 4,
    CUSTOM_HOME_ITEM_SHOP      = 5,
    CUSTOM_HOME_ITEM_RECORDS   = 6,
    CUSTOM_HOME_ITEM_OPTIONS   = 7,
    CUSTOM_HOME_ITEM_SAVE      = 8,
    CUSTOM_HOME_ITEM_FIELD     = 9,
    CUSTOM_HOME_ITEM_POKEDEX   = 10,
    CUSTOM_HOME_ITEM_COUNT     = 11,
};

/*
 * 2-tier Home Hub page identifier serialized at offset 0x0D3 of HPTC v1.
 * TOP presents 4 primary tiles; PREP and OTHER present focused sub-menus.
 */
enum CustomMgbaHomePageMode
{
    CUSTOM_HOME_PAGE_TOP   = 0,
    CUSTOM_HOME_PAGE_PREP  = 1,
    CUSTOM_HOME_PAGE_OTHER = 2,
    CUSTOM_HOME_PAGE_COUNT = 3,
};

/*
 * Cursor indices for the 4-slot Home Hub TOP page (stored in cursor).
 * Slot 0 matches CUSTOM_HOME_ITEM_COLOSSEUM so A-mash always enters Colosseum.
 */
enum CustomMgbaHomeTopSlot
{
    CUSTOM_HOME_TOP_COLOSSEUM = 0,
    CUSTOM_HOME_TOP_PREP      = 1,
    CUSTOM_HOME_TOP_QUEST     = 2,
    CUSTOM_HOME_TOP_OTHER     = 3,
    CUSTOM_HOME_TOP_COUNT     = 4,
};

/*
 * Cursor indices for the 5-row PREP sub-page (stored in subCursor).
 */
enum CustomMgbaHomePrepSlot
{
    CUSTOM_HOME_PREP_SCOUT    = 0,
    CUSTOM_HOME_PREP_TRAINING = 1,
    CUSTOM_HOME_PREP_TEAMS    = 2,
    CUSTOM_HOME_PREP_ORGANIZE = 3,
    CUSTOM_HOME_PREP_SHOP     = 4,
    CUSTOM_HOME_PREP_POKEDEX  = 5,
    CUSTOM_HOME_PREP_COUNT    = 6,
};

/*
 * Cursor indices for the 2x2 OTHER sub-page (stored in subCursor).
 */
enum CustomMgbaHomeOtherSlot
{
    CUSTOM_HOME_OTHER_RECORDS = 0,
    CUSTOM_HOME_OTHER_OPTIONS = 1,
    CUSTOM_HOME_OTHER_SAVE    = 2,
    CUSTOM_HOME_OTHER_FIELD   = 3,
    CUSTOM_HOME_OTHER_COUNT   = 4,
};

/*
 * Active modal overlay state inside HPTC v1.
 */
enum CustomMgbaHomeModal
{
    CUSTOM_HOME_MODAL_NONE          = 0,
    CUSTOM_HOME_MODAL_SAVE_CONFIRM  = 1, /* 0 = YES (default), 1 = NO; L/R toggles Red/Blue */
    CUSTOM_HOME_MODAL_ORGANIZE_PICK = 2, /* 0 = Party (HPT9), 1 = PC Box */
    CUSTOM_HOME_MODAL_FIELD_CONFIRM = 3, /* 0 = NO (safe default), 1 = YES */
    CUSTOM_HOME_MODAL_SAVE_WRITING  = 4, /* Flash write in progress (inputs locked) */
    CUSTOM_HOME_MODAL_SAVE_DONE     = 5, /* Save succeeded on Report Sheet; A/B returns */
    CUSTOM_HOME_MODAL_SAVE_ERROR    = 6, /* Save failed on Report Sheet; A/B returns */
};

/* HPT8 Phase B.5 / Phase C banner flags (offset 0x149). */
#define CUSTOM_MGBA_BATTLE_BANNER_OPENING   (1u << 0)
#define CUSTOM_MGBA_BATTLE_BANNER_SPARRING  (1u << 1)
#define CUSTOM_MGBA_BATTLE_BANNER_REVERSE   (1u << 2)
#define CUSTOM_MGBA_BATTLE_BANNER_SURVIVAL  (1u << 3)
#define CUSTOM_MGBA_BATTLE_BANNER_NEON      (1u << 4)
#define CUSTOM_MGBA_BATTLE_BANNER_CAULDRON  (1u << 5)

/* HPTC Phase B.5 visual feedback hint bits (offset 0x0CC). */
#define CUSTOM_HOME_ANIM_GOAL_POP           (1u << 0)
#define CUSTOM_HOME_ANIM_OPENING_REWARD     (1u << 1)
#define CUSTOM_HOME_ANIM_STAGE_UNLOCK       (1u << 2)

/* HPTC Clear-Getter 6-objective completion mask bits (offset 0x0C9). */
#define CUSTOM_HOME_GOAL_OPENING            (1u << 0)
#define CUSTOM_HOME_GOAL_FIRST_WIN          (1u << 1)
#define CUSTOM_HOME_GOAL_GATE_CLEAR         (1u << 2)
#define CUSTOM_HOME_GOAL_FIRST_SCOUT        (1u << 3)
#define CUSTOM_HOME_GOAL_ITEM_PACK          (1u << 4)
#define CUSTOM_HOME_GOAL_MASTER_CLEAR       (1u << 5)
#define CUSTOM_HOME_GOAL_COUNT              6u

/*
 * Status toast severity code for HPTC v1.
 */
enum CustomMgbaHomeStatusCode
{
    CUSTOM_HOME_STATUS_NONE = 0,
    CUSTOM_HOME_STATUS_OK   = 1,
    CUSTOM_HOME_STATUS_ERR  = 2,
};

/*
 * 12-byte compact Pokemon preview card slot serialized into HPTC v1 (2-byte aligned).
 */
struct CustomMgbaHomeMonSlot
{
    /*0x00*/ u16 species;      /* Species ID (0 = empty slot) */
    /*0x02*/ u16 heldItem;     /* Effective held item ID (0 = none) */
    /*0x04*/ u8 level;         /* Display level (1..100) */
    /*0x05*/ u8 type1;         /* Primary enum Type */
    /*0x06*/ u8 type2;         /* Secondary enum Type */
    /*0x07*/ u8 teraType;      /* Tera enum Type */
    /*0x08*/ u8 hpPercent;     /* 0..100 (100 for Box/Team preview) */
    /*0x09*/ u8 status1Code;   /* enum CustomMgbaBattleStatus1 (0..7) */
    /*0x0A*/ u8 isShiny;       /* 1 if shiny */
    /*0x0B*/ u8 reserved;      /* Explicit 2-byte alignment padding (0) */
};

/*
 * 464-byte HPTC v1 Poketopia Home Hub dashboard packet mirrored symmetrically
 * by mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaHomePacket
{
    /*0x000*/ u32 magic;                  /* CUSTOM_MGBA_EXT_HOME_MAGIC ("HPTC") */
    /*0x004*/ u16 version;                /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;               /* CUSTOM_MGBA_CMD_HOME_V1 (0x000C) */
    /*0x008*/ u32 sequence;               /* Monotonic update counter */

    /*0x00C*/ u8 cursor;                  /* enum CustomMgbaHomeTopSlot (0..3) */
    /*0x00D*/ u8 modalKind;               /* enum CustomMgbaHomeModal (0..3) */
    /*0x00E*/ u8 modalCursor;             /* 0 or 1 inside active modal */
    /*0x00F*/ u8 previewSource;           /* 0 = Party, 1..6 = Battle Team 1..6 */
    /*0x010*/ u8 previewCount;            /* Populated slots in previewMons[0..5] */
    /*0x011*/ u8 trainerGender;           /* 0 = MALE, 1 = FEMALE */
    /*0x012*/ u8 omniRingOwned;           /* 1 if ITEM_OMNI_RING is in Bag */
    /*0x013*/ u8 sandboxUnlocked;         /* 1 if SANDBOX UNLOCK bit is ON */
    /*0x014*/ u8 freeFlagsMask;           /* bits 0..3: SCOUT/MOVE/STATE/ITEM_PACK */
    /*0x015*/ u8 cupsUnlockedMask;        /* bits 0..4 unlocked Colosseum cups */
    /*0x016*/ u8 cupsClearedStdMask;      /* bits 0..4 Standard-or-higher cleared cups */
    /*0x017*/ u8 cupsClearedMasterMask;   /* bits 0..4 Master-cleared cups */
    /*0x018*/ u8 scoutUnlockedTier;       /* Highest unlocked Scout tier (0..3) */
    /*0x019*/ u8 teamCountConfigured;     /* Number of non-empty Battle Teams (0..6) */
    /*0x01A*/ u8 playTimeMinutes;         /* SaveBlock2 playTimeMinutes (0..59) */
    /*0x01B*/ u8 statusCode;              /* enum CustomMgbaHomeStatusCode */

    /*0x01C*/ u32 playerMoney;            /* Current spendable yen (0..999999) */
    /*0x020*/ u16 playerBp;               /* Current spendable BP (0..9999) */
    /*0x022*/ u16 totalWins;              /* Lifetime Colosseum victories */
    /*0x024*/ u16 currentStreak;          /* Current Colosseum win streak */
    /*0x026*/ u16 totalClears;            /* Combined cup clear count across facilities */
    /*0x028*/ u16 pcMonCount;             /* Total non-empty Pokemon stored in PC Boxes */
    /*0x02A*/ u16 playTimeHours;          /* SaveBlock2 playTimeHours */

    /*0x02C*/ u8 trainerNameUtf8[16];     /* NUL-terminated UTF-8 trainer name */
    /*0x03C*/ u8 statusUtf8[64];          /* NUL-terminated UTF-8 feedback toast */
    /*0x07C*/ struct CustomMgbaHomeMonSlot previewMons[6]; /* 72 B */
    /*0x0C4*/ u16 unlockedItemsMask;      /* bit i == 1 when CUSTOM_HOME_ITEM_i is unlocked (0..9) */
    /*0x0C6*/ u16 poketopiaRating;        /* Monotonic additive rating (never decreases on loss) */
    /*0x0C8*/ u8 homeStage;               /* 1=Opening(4 items), 2=1+ win(8 items), 3=Full(10 items) */
    /*0x0C9*/ u8 goalCompletedMask;       /* bits 0..5: 6-item Clear-Getter completion mask */
    /*0x0CA*/ u8 nextGoalId;              /* Next incomplete goal [0..5], or 0xFF if all done */
    /*0x0CB*/ u8 poketopiaRankTier;       /* 0..6 (Beginner .. Grand Champion) */
    /*0x0CC*/ u8 animHintFlags;           /* CUSTOM_HOME_ANIM_* feedback bits */
    /*0x0CD*/ u8 questCompletedCount;     /* Completed quests [0..50] */
    /*0x0CE*/ u8 questActiveTotal;        /* Active quest catalog count (50) */
    /*0x0CF*/ u8 questClaimableCount;     /* Claimable quest rewards waiting [0..50] */
    /*0x0D0*/ u8 questCompletionPercent;  /* Overall quest completion percentage [0..100] */
    /*0x0D1*/ u8 questFeaturedId;         /* Pinned or recommended quest ID [0..49] or 0xFF */
    /*0x0D2*/ u8 questFeaturedState;      /* enum CustomQuestState of questFeaturedId */
    /*0x0D3*/ u8 pageMode;                /* enum CustomMgbaHomePageMode (0=TOP, 1=PREP, 2=OTHER) */
    /*0x0D4*/ u8 subCursor;               /* Cursor index inside PREP [0..5] or OTHER [0..3] */
    /*0x0D5*/ u8 trainingPickActive;      /* 1 when PREP right-pane 2x3 Training target picker has focus */
    /*0x0D6*/ u8 trainingPickCursor;      /* Focused slot [0..5] inside PREP right-pane 2x3 grid */
    /*0x0D7*/ u8 cupsUnlockedMaskHi;      /* bits 0..7: unlocked status for cups[8..15] */
    /*0x0D8*/ u8 cupsClearedStdMaskHi;    /* bits 0..7: Standard+ cleared status for cups[8..15] */
    /*0x0D9*/ u8 cupsClearedMasterMaskHi; /* bits 0..7: Master cleared status for cups[8..15] */
    /*0x0DA*/ u8 reserved[246];           /* Explicit zero-filled padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaHomeMonSlot) == 12, CustomMgbaHomeMonSlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaHomePacket) == 464, CustomMgbaHomePacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaHomePacket, pageMode) == 0x0D3, CustomMgbaHomePageModeOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaHomePacket, subCursor) == 0x0D4, CustomMgbaHomeSubCursorOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaHomePacket, trainingPickActive) == 0x0D5, CustomMgbaHomeTrainingPickOffset);

/*
 * Copies a populated 464-byte HPTC Poketopia Home Hub packet into EWRAM,
 * stamps header invariants, increments sequence, and rings CUSTOM_MGBA_CMD_HOME_V1.
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 */
void CustomMgbaExt_PublishHome(const struct CustomMgbaHomePacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTC Home Hub
 * packet buffer in EWRAM (valid for inspection and unit tests).
 */
const struct CustomMgbaHomePacket *CustomMgbaExt_GetLastHomePacket(void);

/* -------------------------------------------------------------------------
 * HPTD v1: 720x480 HD Pokemon Box & Party Organizer (Phase B)
 * ------------------------------------------------------------------------- */

enum CustomMgbaBoxPane
{
    CUSTOM_BOX_PANE_BOX   = 0,
    CUSTOM_BOX_PANE_PARTY = 1,
};

enum CustomMgbaBoxModal
{
    CUSTOM_BOX_MODAL_NONE            = 0,
    CUSTOM_BOX_MODAL_ACTION_MENU     = 1, /* 0=Move, 1=Deposit/Withdraw, 2=HPT3, 3=HPT4, 4=Release */
    CUSTOM_BOX_MODAL_SORT_FILTER     = 2, /* 0=Type, 1=Attr, 2=Rank, 3=SortNow, 4=ResetFilter */
    CUSTOM_BOX_MODAL_RELEASE_CONFIRM = 3, /* 0=NO (safe default), 1=YES */
    CUSTOM_BOX_MODAL_ASSIST          = 4, /* 0=BalancedAuto, 1=BstAuto, 2=KantoRecall, 3=Sparring */
};

enum CustomMgbaBoxAssistItem
{
    CUSTOM_BOX_ASSIST_AUTO_BALANCED  = 0,
    CUSTOM_BOX_ASSIST_AUTO_BST       = 1,
    CUSTOM_BOX_ASSIST_KANTO_RECALL   = 2,
    CUSTOM_BOX_ASSIST_SPARRING       = 3,
    CUSTOM_BOX_ASSIST_COUNT          = 4,
};

#define CUSTOM_BOX_ASSIST_FLAG_KANTO_OK    (1u << 0)
#define CUSTOM_BOX_ASSIST_FLAG_SPARRING_OK (1u << 1)

enum CustomMgbaBoxActionItem
{
    CUSTOM_BOX_ACT_MOVE             = 0,
    CUSTOM_BOX_ACT_TRANSFER         = 1,
    CUSTOM_BOX_ACT_STATUS_HPT3      = 2,
    CUSTOM_BOX_ACT_MOVES_HPT4       = 3,
    CUSTOM_BOX_ACT_ITEMS_HPTM       = 4,
    CUSTOM_BOX_ACT_SORT_FILTER      = 5,
    CUSTOM_BOX_ACT_ASSIST           = 6,
    CUSTOM_BOX_ACT_RELEASE          = 7,
    CUSTOM_BOX_ACT_COUNT            = 8,
};

enum CustomMgbaBoxFilterAttr
{
    CUSTOM_BOX_FILTER_ALL           = 0,
    CUSTOM_BOX_FILTER_TEAM          = 1, /* Registered in Battle Team 1..6 */
    CUSTOM_BOX_FILTER_ITEM          = 2, /* Holding an item */
    CUSTOM_BOX_FILTER_SHINY         = 3, /* Shiny */
    CUSTOM_BOX_FILTER_TERA_CUSTOM   = 4, /* Tera type differs from base type1/type2 */
    CUSTOM_BOX_FILTER_SPECIAL       = 5, /* Restricted/Sub-Legendary/Mythical/UB/Paradox */
    CUSTOM_BOX_FILTER_ATTR_COUNT    = 6,
};

enum CustomMgbaBoxSortMode
{
    CUSTOM_BOX_SORT_DEX_ASC         = 0,
    CUSTOM_BOX_SORT_LEVEL_DESC      = 1,
    CUSTOM_BOX_SORT_TYPE            = 2,
    CUSTOM_BOX_SORT_BST_DESC        = 3,
    CUSTOM_BOX_SORT_SHINY_TEAM      = 4,
    CUSTOM_BOX_SORT_COST_DESC       = 5,
    CUSTOM_BOX_SORT_COST_ASC        = 6,
    CUSTOM_BOX_SORT_COUNT           = 7,
};

enum CustomMgbaBoxStatusCode
{
    CUSTOM_BOX_STATUS_NONE = 0,
    CUSTOM_BOX_STATUS_OK   = 1,
    CUSTOM_BOX_STATUS_ERR  = 2,
};

#define CUSTOM_BOX_CELL_FLAG_EGG            (1u << 0)
#define CUSTOM_BOX_CELL_FLAG_SHINY          (1u << 1)
#define CUSTOM_BOX_CELL_FLAG_FILTER_MATCH   (1u << 2)
#define CUSTOM_BOX_CELL_FLAG_HOLDING_SRC    (1u << 3)
#define CUSTOM_BOX_CELL_FLAG_FAINTED        (1u << 4)

#define CUSTOM_BOX_FOCUS_FLAG_EGG           (1u << 0)
#define CUSTOM_BOX_FOCUS_FLAG_SHINY         (1u << 1)
#define CUSTOM_BOX_FOCUS_FLAG_FROM_PARTY    (1u << 2)
#define CUSTOM_BOX_FOCUS_FLAG_CAN_RELEASE   (1u << 3)

/*
 * 8-byte compact slot descriptor for Party [0..5] and active Box [0..29] cells.
 */
struct CustomMgbaBoxCell
{
    /*0x00*/ u16 species;    /* 0 = empty slot */
    /*0x02*/ u16 heldItem;   /* 0 = none */
    /*0x04*/ u8 level;       /* 1..100 */
    /*0x05*/ u8 teamMask;    /* bits 0..5 = registered in Battle Team 1..6 */
    /*0x06*/ u8 flags;       /* bitmask of CUSTOM_BOX_CELL_FLAG_* */
    /*0x07*/ u8 teraType;    /* enum Type */
};

/*
 * 464-byte HPTD v1 720x480 HD Pokemon Box & Party Organizer packet mirrored
 * symmetrically by mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaBoxUiPacket
{
    /*0x000*/ u32 magic;                  /* CUSTOM_MGBA_EXT_BOX_UI_MAGIC ("HPTD") */
    /*0x004*/ u16 version;                /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;               /* CUSTOM_MGBA_CMD_BOX_UI_V1 (0x000D) */
    /*0x008*/ u32 sequence;               /* Monotonic update counter */

    /*0x00C*/ u8 pane;                    /* enum CustomMgbaBoxPane (0=BOX, 1=PARTY) */
    /*0x00D*/ u8 boxId;                   /* Active PC box index [0..13] */
    /*0x00E*/ u8 boxCursor;               /* Active box cursor [0..29] (5x6) */
    /*0x00F*/ u8 partyCursor;             /* Active party cursor [0..5] */
    /*0x010*/ u8 partyCount;              /* Populated party slots [0..6] */
    /*0x011*/ u8 boxCount;                /* TOTAL_BOXES_COUNT (14) */
    /*0x012*/ u8 boxOccupiedCount;        /* Non-empty slots in boxId [0..30] */
    /*0x013*/ u8 boxMatchCount;           /* Filter-matching slots in boxId [0..30] */
    /*0x014*/ u8 modalKind;               /* enum CustomMgbaBoxModal (0..3) */
    /*0x015*/ u8 modalCursor;             /* Focused row/button inside active modal */
    /*0x016*/ u8 holdingActive;           /* 1 while carrying a picked-up Pokemon */
    /*0x017*/ u8 holdingPane;             /* Source pane of carried Pokemon */
    /*0x018*/ u8 holdingBoxId;            /* Source box index (or 0xFF for Party) */
    /*0x019*/ u8 holdingSlot;             /* Source slot index */
    /*0x01A*/ u16 holdingSpecies;         /* Carried Pokemon species ID */
    /*0x01C*/ u8 filterType;              /* 0=ALL, or enum Type (skipping TYPE_MYSTERY) */
    /*0x01D*/ u8 filterAttr;              /* enum CustomMgbaBoxFilterAttr (0..5) */
    /*0x01E*/ u8 sortMode;                /* enum CustomMgbaBoxSortMode (0..6) */
    /*0x01F*/ u8 statusCode;              /* enum CustomMgbaBoxStatusCode */
    /*0x020*/ u16 totalPcMons;            /* Total stored Pokemon across all 14 boxes */
    /*0x022*/ u16 totalMatchedMons;       /* Total filter matches across all boxes + party */

    /*0x024*/ u16 boxMatchMask;           /* Bit b == 1 iff Box b has >= 1 filter match */
    /*0x026*/ u16 holdingHeldItem;        /* Carried Pokemon held item ID */
    /*0x028*/ u8 boxNameUtf8[16];         /* NUL-terminated UTF-8 active box name */
    /*0x038*/ u8 statusUtf8[60];          /* NUL-terminated UTF-8 feedback toast */

    /*0x074*/ struct CustomMgbaBoxCell partyCells[6];                           /* 48 B */
    /*0x0A4*/ struct CustomMgbaBoxCell boxCells[CUSTOM_MGBA_EDITOR_BOX_SLOTS];  /* 240 B */
    /*0x194*/ struct CustomMgbaPreviewMon focusedMon;                           /* 32 B */

    /*0x1B4*/ u8 focusedNature;           /* Effective (mint-resolved) nature [0..24] */
    /*0x1B5*/ u8 focusedGender;           /* 0=M, 1=F, 2=Genderless */
    /*0x1B6*/ u8 focusedBall;             /* Pokeball ID */
    /*0x1B7*/ u8 focusedTeamMask;         /* Battle Team 1..6 bitmask for focused Box mon */
    /*0x1B8*/ u16 focusedEvTotal;         /* Champions ability points (0..66) or EV sum (0..510) */
    /*0x1BA*/ u8 focusedFlags;            /* bitmask of CUSTOM_BOX_FOCUS_FLAG_* */
    /*0x1BB*/ u8 focusedEvMode;           /* 0 = Champions ability pts, 1 = Vanilla EVs */
    /*0x1BC*/ u8 assistCursor;            /* Focused row [0..3] in CUSTOM_BOX_MODAL_ASSIST */
    /*0x1BD*/ u8 sparringFormat;          /* 0 = Singles 3v3, 1 = Doubles 4v4 */
    /*0x1BE*/ u8 assistFlags;             /* CUSTOM_BOX_ASSIST_FLAG_* */
    /*0x1BF*/ u8 filterRank;              /* 0 = ALL, 1..9 = CUSTOM_SPECIES_TIER_F..EX + 1 */
    /*0x1C0*/ u8 balanceModeMask;         /* CustomBalance_GetActiveModeMask() (bits 0..5) */
    /*0x1C1*/ u8 reserved[15];            /* Explicit zero-filled padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaBoxCell) == 8, CustomMgbaBoxCellAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaBoxUiPacket) == 464, CustomMgbaBoxUiPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaBoxUiPacket, balanceModeMask) == 0x1C0, CustomMgbaBoxBalanceMaskOffset);

/*
 * Copies a populated 464-byte HPTD Pokemon Box Organizer packet into EWRAM,
 * stamps header invariants, increments sequence, and rings CUSTOM_MGBA_CMD_BOX_UI_V1.
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 */
void CustomMgbaExt_PublishBoxUi(const struct CustomMgbaBoxUiPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTD Box Organizer
 * packet buffer in EWRAM (valid for inspection and unit tests).
 */
const struct CustomMgbaBoxUiPacket *CustomMgbaExt_GetLastBoxUiPacket(void);

/* -------------------------------------------------------------------------
 * HPTE v1 (0x000E, 464 B): 720x480 HD Poketopia Quest Board & Claim UI
 * HPTF v1 (0x000F, 64 B): Non-blocking top-right cascade quest toast overlay
 * ------------------------------------------------------------------------- */

#define CUSTOM_MGBA_QUEST_UI_VISIBLE_ROWS 7u
#define CUSTOM_MGBA_QUEST_UI_TAB_COUNT    7u
#define CUSTOM_MGBA_QUEST_TOAST_MAX       8u

enum CustomMgbaQuestUiTab
{
    CUSTOM_QUEST_TAB_CLAIMABLE = 0, /* Unclaimed rewards ready to collect */
    CUSTOM_QUEST_TAB_ALL       = 1, /* All active quests */
    CUSTOM_QUEST_TAB_MAIN      = 2, /* Main progression & start-dash */
    CUSTOM_QUEST_TAB_FACILITY  = 3, /* Per-Colosseum Master/Phase C/Cauldron */
    CUSTOM_QUEST_TAB_TRAINING  = 4, /* Scout, HPT3/HPT4, Teams, Box */
    CUSTOM_QUEST_TAB_CHALLENGE = 5, /* Gimmicks, mono-type, Kanto-6 */
    CUSTOM_QUEST_TAB_MILESTONE = 6, /* Completion-rate milestones */
};

enum CustomMgbaQuestUiStatusCode
{
    CUSTOM_QUEST_UI_STATUS_NONE  = 0,
    CUSTOM_QUEST_UI_STATUS_OK    = 1,
    CUSTOM_QUEST_UI_STATUS_ERR   = 2,
    CUSTOM_QUEST_UI_STATUS_CLAIM = 3, /* Reward celebration highlight */
};

/*
 * 12-byte compact row descriptor for visible quest list entries in HPTE.
 */
struct CustomMgbaQuestRow
{
    /*0x00*/ u8 questId;
    /*0x01*/ u8 category;
    /*0x02*/ u8 state;
    /*0x03*/ u8 percent;
    /*0x04*/ u16 currentValue;
    /*0x06*/ u16 targetValue;
    /*0x08*/ u16 rewardBp;
    /*0x0A*/ u8 isPinned;
    /*0x0B*/ u8 hasUnlock;
};

/*
 * 20-byte focused quest detail descriptor for HPTE right-hand panel.
 */
struct CustomMgbaQuestDetail
{
    /*0x00*/ u8 questId;         /* 0..49 or 0xFF when list empty */
    /*0x01*/ u8 category;        /* enum CustomQuestCategory */
    /*0x02*/ u8 state;           /* enum CustomQuestState */
    /*0x03*/ u8 percent;         /* [0..100] */
    /*0x04*/ u8 prereqQuestId;   /* 0..49 or 0xFF */
    /*0x05*/ u8 prereqCompleted; /* 1 if prereq done or none */
    /*0x06*/ u8 isPinned;        /* 1 if pinned to HPTC Home strip */
    /*0x07*/ u8 hasUnlockReward; /* 1 if rewardUnlockBit != 0 */
    /*0x08*/ u16 currentValue;
    /*0x0A*/ u16 targetValue;
    /*0x0C*/ u16 rewardBp;
    /*0x0E*/ u16 rewardMoneyHundred;
    /*0x10*/ u32 rewardUnlockBit;
};

/*
 * 464-byte HPTE v1 720x480 HD Quest Board packet mirrored symmetrically by
 * mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaQuestUiPacket
{
    /*0x000*/ u32 magic;                  /* CUSTOM_MGBA_EXT_QUEST_UI_MAGIC ("HPTE") */
    /*0x004*/ u16 version;                /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;               /* CUSTOM_MGBA_CMD_QUEST_UI_V1 (0x000E) */
    /*0x008*/ u32 sequence;               /* Monotonic update counter */

    /*0x00C*/ u32 playerMoney;            /* Current spendable yen */
    /*0x010*/ u32 lifetimeQuestBp;        /* Cumulative BP claimed from quests */
    /*0x014*/ u32 lifetimeQuestMoney;     /* Cumulative yen claimed from quests */
    /*0x018*/ u16 playerBp;               /* Current spendable BP */
    /*0x01A*/ u16 lastClaimedBp;          /* Most recent claim payout BP */
    /*0x01C*/ u32 lastClaimedMoney;       /* Most recent claim payout yen */

    /*0x020*/ u8 tab;                     /* enum CustomMgbaQuestUiTab (0..6) */
    /*0x021*/ u8 cursor;                  /* Focused index inside current tab */
    /*0x022*/ u8 scrollOffset;            /* First visible row index */
    /*0x023*/ u8 visibleCount;            /* Populated entries in rows[] (0..7) */
    /*0x024*/ u8 filteredTotal;           /* Total quests matching current tab */
    /*0x025*/ u8 totalActiveQuests;       /* Active catalog size (50) */
    /*0x026*/ u8 totalCompleted;          /* Completed quests across catalog */
    /*0x027*/ u8 totalClaimable;          /* Claimable quests ready to collect */
    /*0x028*/ u8 completionPercent;       /* [0..100] overall completion */
    /*0x029*/ u8 pinnedQuestId;           /* Pinned quest ID (0xFF = auto) */
    /*0x02A*/ u8 statusCode;              /* enum CustomMgbaQuestUiStatusCode */
    /*0x02B*/ u8 lastClaimedCount;        /* Number of quests claimed in last action */
    /*0x02C*/ u8 tabCounts[CUSTOM_MGBA_QUEST_UI_TAB_COUNT]; /* Count badge per tab */
    /*0x033*/ u8 pad0;

    /*0x034*/ struct CustomMgbaQuestDetail focused;                        /* 20 B */
    /*0x048*/ struct CustomMgbaQuestRow rows[CUSTOM_MGBA_QUEST_UI_VISIBLE_ROWS]; /* 84 B */
    /*0x09C*/ u8 statusUtf8[64];          /* NUL-terminated UTF-8 status/claim banner */
    /*0x0DC*/ u8 reserved[244];           /* Explicit zero-filled padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaQuestRow) == 12, CustomMgbaQuestRowAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaQuestDetail) == 20, CustomMgbaQuestDetailAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaQuestUiPacket) == 464, CustomMgbaQuestUiPacketAbiSize);

/*
 * 64-byte HPTF v1 non-blocking top-right cascade quest completion toast packet.
 * Ringing CUSTOM_MGBA_CMD_QUEST_TOAST_V1 appends newly completed quests to the
 * host notification ring buffer without altering overlayActive or activeScreen.
 */
struct CustomMgbaQuestToastPacket
{
    /*0x00*/ u32 magic;                                 /* CUSTOM_MGBA_EXT_QUEST_TOAST_MAGIC ("HPTF") */
    /*0x04*/ u16 version;                               /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x06*/ u16 screenId;                              /* CUSTOM_MGBA_CMD_QUEST_TOAST_V1 (0x000F) */
    /*0x08*/ u16 batchSeq;                              /* Monotonic batch ID (deduplicates host enqueue) */
    /*0x0A*/ u8 count;                                  /* Newly completed quests in batch [1..8] */
    /*0x0B*/ u8 totalClaimable;                         /* Current total claimable quests */
    /*0x0C*/ u16 completedCount;                        /* Total completed quests */
    /*0x0E*/ u16 totalActiveQuests;                     /* Active catalog size (50) */
    /*0x10*/ u8 questIds[CUSTOM_MGBA_QUEST_TOAST_MAX];  /* Completed quest IDs */
    /*0x18*/ u8 categories[CUSTOM_MGBA_QUEST_TOAST_MAX];/* Category IDs for color badge */
    /*0x20*/ u16 rewardBp[CUSTOM_MGBA_QUEST_TOAST_MAX]; /* BP reward per quest */
    /*0x30*/ u16 rewardMoneyHundred[CUSTOM_MGBA_QUEST_TOAST_MAX]; /* Yen/100 reward per quest */
};

STATIC_ASSERT(sizeof(struct CustomMgbaQuestToastPacket) == 64, CustomMgbaQuestToastPacketAbiSize);

/*
 * Copies a populated 464-byte HPTE Quest Board packet into EWRAM, stamps
 * header invariants, increments sequence, and rings CUSTOM_MGBA_CMD_QUEST_UI_V1.
 * No-op if pkt is NULL.
 */
void CustomMgbaExt_PublishQuestUi(const struct CustomMgbaQuestUiPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTE packet buffer.
 */
const struct CustomMgbaQuestUiPacket *CustomMgbaExt_GetLastQuestUiPacket(void);

/*
 * Copies a populated 64-byte HPTF non-blocking quest toast batch into EWRAM,
 * stamps header invariants, and rings CUSTOM_MGBA_CMD_QUEST_TOAST_V1 without
 * changing active modal overlay visibility. No-op if pkt is NULL or count == 0.
 */
void CustomMgbaExt_PublishQuestToast(const struct CustomMgbaQuestToastPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTF toast buffer.
 */
const struct CustomMgbaQuestToastPacket *CustomMgbaExt_GetLastQuestToastPacket(void);

/* -------------------------------------------------------------------------
 * HPTG v1: 720x480 HD Japanese Battle Message Box (0x0010, 464 B)
 * Non-modal bottom narration overlay synced to BufferStringBattle / B_WIN_MSG.
 * ------------------------------------------------------------------------- */

#define CUSTOM_MGBA_BMSG_FLAG_IS_DOUBLES      (1u << 0)
#define CUSTOM_MGBA_BMSG_FLAG_IS_WILD         (1u << 1)
#define CUSTOM_MGBA_BMSG_FLAG_IS_COLOSSEUM    (1u << 2)
#define CUSTOM_MGBA_BMSG_FLAG_WAITING_KEY     (1u << 3)
#define CUSTOM_MGBA_BMSG_FLAG_INSTANT_SPEED   (1u << 4)
#define CUSTOM_MGBA_BMSG_FLAG_IS_LINK         (1u << 5)
#define CUSTOM_MGBA_BMSG_FLAG_FALLBACK_ONLY   (1u << 6)
#define CUSTOM_MGBA_BMSG_FLAG_IN_BATTLE       (1u << 7)

#define CUSTOM_MGBA_BMSG_MON_PRESENT          (1u << 0)
#define CUSTOM_MGBA_BMSG_MON_IS_OPPONENT      (1u << 1)
#define CUSTOM_MGBA_BMSG_MON_IS_WILD          (1u << 2)
#define CUSTOM_MGBA_BMSG_MON_HAS_CUSTOM_NICK  (1u << 3)

enum CustomMgbaBattleMsgEffTier
{
    CUSTOM_MGBA_BMSG_EFF_NONE = 0,        /* Normal / non-effectiveness line */
    CUSTOM_MGBA_BMSG_EFF_SUPER_2X = 1,    /* 2x: 効果は ばつぐんだ！ */
    CUSTOM_MGBA_BMSG_EFF_SUPER_4X = 2,    /* 4x+: 効果は 超ばつぐんだ！ (Champions) */
    CUSTOM_MGBA_BMSG_EFF_NVE_HALF = 3,    /* 0.5x: 効果は いまひとつの ようだ…… */
    CUSTOM_MGBA_BMSG_EFF_NVE_QUARTER = 4, /* 0.25x-: 効果は かなり いまひとつの ようだ…… (Champions) */
};

enum CustomMgbaBattleMsgBuffKind
{
    CUSTOM_MGBA_BMSG_BUFF_NONE = 0,
    CUSTOM_MGBA_BMSG_BUFF_STRING = 1,     /* val0 = nested enum StringID */
    CUSTOM_MGBA_BMSG_BUFF_NUMBER = 2,     /* numVal = decimal integer */
    CUSTOM_MGBA_BMSG_BUFF_MOVE = 3,       /* val0 = enum Move */
    CUSTOM_MGBA_BMSG_BUFF_TYPE = 4,       /* val0 = enum Type */
    CUSTOM_MGBA_BMSG_BUFF_MON_PREFIX = 5, /* val0 = species, flags = sideFlags, textUtf8 = custom nick */
    CUSTOM_MGBA_BMSG_BUFF_MON_PLAIN = 6,  /* val0 = species, flags = sideFlags, textUtf8 = custom nick */
    CUSTOM_MGBA_BMSG_BUFF_STAT = 7,       /* val0 = enum Stat (0..7) */
    CUSTOM_MGBA_BMSG_BUFF_SPECIES = 8,    /* val0 = enum Species */
    CUSTOM_MGBA_BMSG_BUFF_FLAVOR = 9,     /* val0 = flavor index (0..4) */
    CUSTOM_MGBA_BMSG_BUFF_ABILITY = 10,   /* val0 = enum Ability */
    CUSTOM_MGBA_BMSG_BUFF_ITEM = 11,      /* val0 = enum Item */
    CUSTOM_MGBA_BMSG_BUFF_STATUS = 12,    /* val0 = status ID (1=PSN..6=FRB) */
    CUSTOM_MGBA_BMSG_BUFF_RAW_TEXT = 13,  /* textUtf8 = NUL-terminated text */
};

enum CustomMgbaBattleMsgSubVariant
{
    CUSTOM_MGBA_BMSG_SUB_NONE = 0,
    CUSTOM_MGBA_BMSG_SUB_INTRO_TRAINER1_WANTS = 1,
    CUSTOM_MGBA_BMSG_SUB_INTRO_TWO_TRAINERS_WANT = 2,
    CUSTOM_MGBA_BMSG_SUB_INTRO_WILD_APPEARED = 3,
    CUSTOM_MGBA_BMSG_SUB_INTRO_TWO_WILD_APPEARED = 4,
    CUSTOM_MGBA_BMSG_SUB_INTRO_GHOST_APPEARED = 5,
    CUSTOM_MGBA_BMSG_SUB_SENDOUT_PLAYER_ONE = 6,
    CUSTOM_MGBA_BMSG_SUB_SENDOUT_PLAYER_TWO = 7,
    CUSTOM_MGBA_BMSG_SUB_SENDOUT_PLAYER_BE_CAREFUL = 8,
    CUSTOM_MGBA_BMSG_SUB_SENDOUT_PARTNER_AND_PLAYER = 9,
    CUSTOM_MGBA_BMSG_SUB_SENDOUT_TRAINER1_ONE = 10,
    CUSTOM_MGBA_BMSG_SUB_SENDOUT_TRAINER1_TWO = 11,
    CUSTOM_MGBA_BMSG_SUB_SENDOUT_TWO_TRAINERS = 12,
    CUSTOM_MGBA_BMSG_SUB_RETURN_THATS_ENOUGH = 13,
    CUSTOM_MGBA_BMSG_SUB_RETURN_COME_BACK = 14,
    CUSTOM_MGBA_BMSG_SUB_RETURN_OK_COME_BACK = 15,
    CUSTOM_MGBA_BMSG_SUB_RETURN_GOOD_COME_BACK = 16,
    CUSTOM_MGBA_BMSG_SUB_RETURN_TRAINER1 = 17,
    CUSTOM_MGBA_BMSG_SUB_RETURN_TRAINER2 = 18,
    CUSTOM_MGBA_BMSG_SUB_RETURN_PARTNER = 19,
    CUSTOM_MGBA_BMSG_SUB_SWITCH_PLAYER_GO = 20,
    CUSTOM_MGBA_BMSG_SUB_SWITCH_PLAYER_DO_IT = 21,
    CUSTOM_MGBA_BMSG_SUB_SWITCH_PLAYER_GO_FOR_IT = 22,
    CUSTOM_MGBA_BMSG_SUB_SWITCH_PLAYER_FOE_WEAK = 23,
    CUSTOM_MGBA_BMSG_SUB_SWITCH_TRAINER1_MON1 = 24,
    CUSTOM_MGBA_BMSG_SUB_SWITCH_TRAINER1_BUFF1 = 25,
    CUSTOM_MGBA_BMSG_SUB_SWITCH_TRAINER2 = 26,
    CUSTOM_MGBA_BMSG_SUB_SWITCH_PARTNER = 27,
    CUSTOM_MGBA_BMSG_SUB_USED_MOVE = 28,
    CUSTOM_MGBA_BMSG_SUB_USED_GENERIC_TYPE_MOVE = 29,
    CUSTOM_MGBA_BMSG_SUB_END_GOT_AWAY = 30,
    CUSTOM_MGBA_BMSG_SUB_END_WILD_FLED = 31,
    CUSTOM_MGBA_BMSG_SUB_END_TWO_WILD_FLED = 32,
    CUSTOM_MGBA_BMSG_SUB_END_WIN_TRAINER1 = 33,
    CUSTOM_MGBA_BMSG_SUB_END_WIN_TWO_TRAINERS = 34,
    CUSTOM_MGBA_BMSG_SUB_END_LOST_TRAINER1 = 35,
    CUSTOM_MGBA_BMSG_SUB_END_LOST_TWO_TRAINERS = 36,
    CUSTOM_MGBA_BMSG_SUB_END_DRAW_TRAINER1 = 37,
    CUSTOM_MGBA_BMSG_SUB_END_DRAW_TWO_TRAINERS = 38,
    CUSTOM_MGBA_BMSG_SUB_TRAINER_SLIDE = 39,
};

struct CustomMgbaBattleMsgMon
{
    /*0x00*/ u16 species;       /* Public species ID (respects Illusion disguise) */
    /*0x02*/ u8 sideFlags;      /* CUSTOM_MGBA_BMSG_MON_* bits */
    /*0x03*/ u8 reserved;
    /*0x04*/ u8 nickUtf8[20];   /* Populated only when custom-nicknamed; empty => host species JP */
};

struct CustomMgbaBattleMsgBuff
{
    /*0x00*/ u8 kind;           /* enum CustomMgbaBattleMsgBuffKind */
    /*0x01*/ u8 flags;          /* sideFlags for MON_PREFIX / MON_PLAIN */
    /*0x02*/ u16 val0;          /* Primary numeric/enum ID */
    /*0x04*/ s32 numVal;        /* Signed integer payload for NUMBER */
    /*0x08*/ u8 textUtf8[24];   /* NUL-terminated custom nick or raw text */
};

/*
 * 464-byte HPTG v1 non-modal battle message packet mirrored symmetrically by
 * mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaBattleMsgPacket
{
    /*0x000*/ u32 magic;                  /* CUSTOM_MGBA_EXT_BATTLE_MSG_MAGIC ("HPTG") */
    /*0x004*/ u16 version;                /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;               /* CUSTOM_MGBA_CMD_BATTLE_MSG_V1 (0x0010) */
    /*0x008*/ u32 sequence;               /* Monotonic update counter */

    /*0x00C*/ u8 visible;                 /* 1 = show HD battle message box, 0 = hidden */
    /*0x00D*/ u8 flags;                   /* CUSTOM_MGBA_BMSG_FLAG_* */
    /*0x00E*/ u8 textSpeed;               /* 0=SLOW, 1=MID, 2=FAST, 3=INSTANT */
    /*0x00F*/ u8 effTier;                 /* enum CustomMgbaBattleMsgEffTier */
    /*0x010*/ u16 stringId;               /* enum StringID or 0xFFFF for non-table */
    /*0x012*/ u16 subVariant;             /* enum CustomMgbaBattleMsgSubVariant */
    /*0x014*/ u8 atkSlot;                 /* 0..3 canonical slot or 0xFF */
    /*0x015*/ u8 defSlot;                 /* 0..3 canonical slot or 0xFF */
    /*0x016*/ u8 effSlot;                 /* 0..3 canonical slot or 0xFF */
    /*0x017*/ u8 scrSlot;                 /* 0..3 canonical slot or 0xFF */
    /*0x018*/ u8 msgSlot;                 /* 0..3 canonical slot or 0xFF */
    /*0x019*/ u8 moveType;                /* gBattleStruct->stringMoveType */
    /*0x01A*/ u16 currentMove;            /* gBattleMsgDataPtr->currentMove */
    /*0x01C*/ u16 lastMove;               /* gBattleMsgDataPtr->originallyUsedMove */
    /*0x01E*/ u16 lastItem;               /* gLastUsedItem */

    /*0x020*/ u16 lastAbility;            /* gLastUsedAbility */
    /*0x022*/ u16 battlerAbilities[4];    /* Canonical slot [0..3] abilities */
    /*0x02A*/ u16 trainer1Class;          /* Opponent A trainer class */
    /*0x02C*/ u16 trainer2Class;          /* Opponent B trainer class */
    /*0x02E*/ u16 partnerClass;           /* In-game partner class */

    /*0x030*/ struct CustomMgbaBattleMsgMon battlers[4]; /* [0..1] Player, [2..3] Opponent (96 B) */
    /*0x090*/ struct CustomMgbaBattleMsgBuff buffs[3];   /* B_BUFF1..3 typed payloads (96 B) */

    /*0x0F0*/ u8 trainer1Utf8[32];        /* Colosseum JP name or Hoenn trainer ASCII */
    /*0x110*/ u8 trainer2Utf8[24];        /* Second opponent or partner name */
    /*0x128*/ u8 playerUtf8[20];          /* Player name */
    /*0x13C*/ u8 fallbackAscii[136];      /* Cleaned ASCII expansion for unknown/slide fallback */
    /*0x1C4*/ u8 pageIndex;               /* 0-based page inside multi-page \p string */
    /*0x1C5*/ u8 totalPages;              /* 1..2 total pages */
    /*0x1C6*/ u8 reserved[10];            /* Zero padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaBattleMsgMon) == 24, CustomMgbaBattleMsgMonAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaBattleMsgBuff) == 32, CustomMgbaBattleMsgBuffAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaBattleMsgPacket) == 464, CustomMgbaBattleMsgPacketAbiSize);

/*
 * Copies a populated 464-byte HPTG battle message packet into EWRAM, stamps
 * header invariants, increments sequence, and rings CUSTOM_MGBA_CMD_BATTLE_MSG_V1
 * without altering modal overlayActive or activeScreen. No-op if pkt is NULL.
 */
void CustomMgbaExt_PublishBattleMsg(const struct CustomMgbaBattleMsgPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTG message buffer.
 */
const struct CustomMgbaBattleMsgPacket *CustomMgbaExt_GetLastBattleMsgPacket(void);

/* =========================================================================
 * HPTH v1 (0x0011) — 720x480 Japanese HD Option Menu Packet (464 B)
 * ========================================================================= */

#define CUSTOM_MGBA_OPTION_MAX_ITEMS        48u
#define CUSTOM_MGBA_OPTION_HD_VISIBLE_ROWS  8u
#define CUSTOM_MGBA_OPTION_FLAG_DIRTY       (1u << 0)

/*
 * 464-byte HPTH v1 modal Option Menu packet mirrored symmetrically by
 * mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaOptionPacket
{
    /*0x000*/ u32 magic;                  /* CUSTOM_MGBA_EXT_OPTION_MAGIC ("HPTH") */
    /*0x004*/ u16 version;                /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;               /* CUSTOM_MGBA_CMD_OPTION_MENU_V1 (0x0011) */
    /*0x008*/ u32 sequence;               /* Monotonic update counter */

    /*0x00C*/ u8 category;                /* enum CustomOptionCategory (0=GAME, 1=UI, 2=RULE, 3=BOOST, 4=ALL) */
    /*0x00D*/ u8 cursor;                  /* Active row index [0..itemCount-1] */
    /*0x00E*/ u8 scrollOffset;            /* Top visible row index */
    /*0x00F*/ u8 itemCount;               /* Total entries in active category (<= 48) */
    /*0x010*/ u8 visibleRows;             /* Viewport row count (8 in HD) */
    /*0x011*/ u8 windowFrameType;         /* Live GBA frame preview index [0..19] */
    /*0x012*/ u8 flags;                   /* CUSTOM_MGBA_OPTION_FLAG_* */
    /*0x013*/ u8 pad0;

    /*0x014*/ u8 entryIds[CUSTOM_MGBA_OPTION_MAX_ITEMS];     /* enum CustomOptionId per row */
    /*0x044*/ u8 choices[CUSTOM_MGBA_OPTION_MAX_ITEMS];      /* Current choice index per row */
    /*0x074*/ u8 choiceCounts[CUSTOM_MGBA_OPTION_MAX_ITEMS]; /* Choice count (0 = SAVE & EXIT) */
    /*0x0A4*/ u8 categories[CUSTOM_MGBA_OPTION_MAX_ITEMS];   /* Entry category per row */

    /*0x0D4*/ u8 reserved[252];           /* Zero padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaOptionPacket) == 464, CustomMgbaOptionPacketAbiSize);

/*
 * Copies a populated 464-byte HPTH packet into the shared modal EWRAM union,
 * stamps header invariants, increments sequence, and rings
 * CUSTOM_MGBA_CMD_OPTION_MENU_V1. No-op if pkt is NULL.
 */
void CustomMgbaExt_PublishOptionMenu(const struct CustomMgbaOptionPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTH buffer.
 */
const struct CustomMgbaOptionPacket *CustomMgbaExt_GetLastOptionPacket(void);

/* =========================================================================
 * HPTI v1 (0x0012) — 720x480 Japanese HD Pokemon Summary Packet (464 B)
 * ========================================================================= */

enum CustomMgbaSummaryPage
{
    CUSTOM_MGBA_SUMMARY_PAGE_INFO  = 0,
    CUSTOM_MGBA_SUMMARY_PAGE_MOVES = 1,
    CUSTOM_MGBA_SUMMARY_PAGE_COUNT = 2,
};

#define CUSTOM_MGBA_SUMMARY_FLAG_IS_BOX_MON   (1u << 0)
#define CUSTOM_MGBA_SUMMARY_FLAG_IS_EGG       (1u << 1)
#define CUSTOM_MGBA_SUMMARY_FLAG_IS_SHINY     (1u << 2)
#define CUSTOM_MGBA_SUMMARY_FLAG_CAN_REORDER  (1u << 3)
#define CUSTOM_MGBA_SUMMARY_FLAG_CHAMPIONS_EV (1u << 4)
#define CUSTOM_MGBA_SUMMARY_FLAG_IV_LOCKED    (1u << 5)
#define CUSTOM_MGBA_SUMMARY_FLAG_LV_LOCKED    (1u << 6)
#define CUSTOM_MGBA_SUMMARY_FLAG_GMAX_FACTOR  (1u << 7)

struct CustomMgbaSummaryMove
{
    /*0x00*/ u16 moveId;
    /*0x02*/ u8 pp;
    /*0x03*/ u8 maxPp;
    /*0x04*/ u8 moveType;
    /*0x05*/ u8 category;        /* 0=Phys, 1=Spec, 2=Status */
    /*0x06*/ u8 power;
    /*0x07*/ u8 accuracy;
};

/*
 * 464-byte HPTI v1 modal Pokemon Summary packet mirrored symmetrically by
 * mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaSummaryPacket
{
    /*0x000*/ u32 magic;                  /* CUSTOM_MGBA_EXT_SUMMARY_MAGIC ("HPTI") */
    /*0x004*/ u16 version;                /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;               /* CUSTOM_MGBA_CMD_SUMMARY_UI_V1 (0x0012) */
    /*0x008*/ u32 sequence;               /* Monotonic update counter */

    /*0x00C*/ u8 mode;                    /* enum PokemonSummaryScreenMode */
    /*0x00D*/ u8 page;                    /* enum CustomMgbaSummaryPage (0..1) */
    /*0x00E*/ u8 monIndex;                /* Active 0-based slot index in mon list */
    /*0x00F*/ u8 monCount;                /* Number of non-empty mons in list */
    /*0x010*/ u8 monOrdinal;              /* 1-based ordinal among non-empty mons */
    /*0x011*/ u8 moveCursor;              /* 0..3 selected move on Page 1 */
    /*0x012*/ u8 swapSrcSlot;             /* 0..3 swap source, or 0xFF when idle */
    /*0x013*/ u8 flags;                   /* CUSTOM_MGBA_SUMMARY_FLAG_* */

    /*0x014*/ u16 species;                /* Species ID */
    /*0x016*/ u16 heldItem;               /* Held Item ID */
    /*0x018*/ u16 abilityId;              /* Active enum Ability ID */
    /*0x01A*/ u16 hp;                     /* Current HP */
    /*0x01C*/ u16 maxHp;                  /* Max HP */
    /*0x01E*/ u16 dexNum;                 /* National Pokedex number */

    /*0x020*/ u32 personality;            /* PID */
    /*0x024*/ u32 otId;                   /* Full OT ID */
    /*0x028*/ u32 experience;             /* Total EXP */
    /*0x02C*/ u32 expToNextLevel;         /* Remaining EXP to next level */

    /*0x030*/ u8 level;                   /* 1..100 */
    /*0x031*/ u8 gender;                  /* 0=Genderless, 1=Male, 2=Female */
    /*0x032*/ u8 pokeball;                /* enum PokeBall */
    /*0x033*/ u8 type1;                   /* enum Type */
    /*0x034*/ u8 type2;                   /* enum Type */
    /*0x035*/ u8 teraType;                /* enum Type */
    /*0x036*/ u8 effectiveNature;         /* Mint-applied effective nature (0..24) */
    /*0x037*/ u8 birthNature;             /* Personality birth nature (0..24) */
    /*0x038*/ u8 abilitySlot;             /* 0, 1, or 2 (Hidden) */
    /*0x039*/ u8 friendship;              /* 0..255 */
    /*0x03A*/ u8 dynamaxLevel;            /* 0..10 */
    /*0x03B*/ u8 statusAilment;           /* CUSTOM_MGBA_BATTLE_STATUS_* */
    /*0x03C*/ u8 metLevel;                /* 0=Hatched, 1..100 */
    /*0x03D*/ u8 metLocation;             /* MAPSEC_* */
    /*0x03E*/ u8 moveCount;               /* 1..4 known moves */
    /*0x03F*/ u8 speciesRankTier;         /* 0..8 (F..EX) */

    /*0x040*/ u16 stats[6];               /* Real stats [HP, Atk, Def, SpA, SpD, Spe] */
    /*0x04C*/ u8 evs[6];                  /* Ability pts (0..32) or Vanilla EVs (0..252) */
    /*0x052*/ u8 ivs[6];                  /* IVs [0..31] */
    /*0x058*/ u8 baseStats[6];            /* Species base stats [HP..Spe] */
    /*0x05E*/ u16 evTotal;                /* Sum of evs[] */

    /*0x060*/ struct CustomMgbaSummaryMove moves[4]; /* 32 B */
    /*0x080*/ u8 nicknameUtf8[24];        /* Custom nickname UTF-8/ASCII (empty if default) */
    /*0x098*/ u8 otNameUtf8[16];          /* OT name UTF-8/ASCII */
    /*0x0A8*/ u8 statusUtf8[64];          /* Optional transient notice */
    /*0x0E8*/ u8 speciesCostQuarter;      /* Relative species cost in 0.25 units */
    /*0x0E9*/ u8 balanceModeMask;         /* CustomBalance_GetActiveModeMask() (bits 0..6) */
    /*0x0EA*/ u16 passiveAbility;         /* Species passive ability when bit 29 ON (0 when Egg/OFF/duplicate) */
    /*0x0EC*/ u8 passiveExp;              /* Current 6-bit passive unlock EXP [0..63] */
    /*0x0ED*/ u8 passiveExpReq;           /* Required passive unlock EXP [4..60] */
    /*0x0EE*/ u8 passiveFlags;            /* CUSTOM_MGBA_PASSIVE_FLAG_* */
    /*0x0EF*/ u8 reserved[225];           /* Zero padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaSummaryMove) == 8, CustomMgbaSummaryMoveAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaSummaryPacket) == 464, CustomMgbaSummaryPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaSummaryPacket, balanceModeMask) == 0x0E9, CustomMgbaSummaryBalanceMaskOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaSummaryPacket, passiveAbility) == 0x0EA, CustomMgbaSummaryPassiveOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaSummaryPacket, passiveExp) == 0x0EC, CustomMgbaSummaryPassiveExpOffset);

/*
 * Copies a populated 464-byte HPTI packet into the shared modal EWRAM union,
 * stamps header invariants, increments sequence, and rings
 * CUSTOM_MGBA_CMD_SUMMARY_UI_V1. No-op if pkt is NULL.
 */
void CustomMgbaExt_PublishSummaryUi(const struct CustomMgbaSummaryPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTI buffer.
 */
const struct CustomMgbaSummaryPacket *CustomMgbaExt_GetLastSummaryPacket(void);

/* =========================================================================
 * HPTJ v1 (0x0013) — 720x480 HD Colosseum Party Picker Packet (464 B)
 * ========================================================================= */

#define CUSTOM_MGBA_PICKER_MAX_ROWS         8u

#define CUSTOM_MGBA_PICKER_FLAG_RENTAL_ONLY (1u << 0)
#define CUSTOM_MGBA_PICKER_FLAG_CAN_EDIT    (1u << 1)
#define CUSTOM_MGBA_PICKER_FLAG_CAN_SHOP    (1u << 2)
#define CUSTOM_MGBA_PICKER_FLAG_CAN_INSPECT (1u << 3)
#define CUSTOM_MGBA_PICKER_FLAG_ACTIVE_EQ   (1u << 4)
#define CUSTOM_MGBA_PICKER_FLAG_OWN_ONLY    (1u << 5)
#define CUSTOM_MGBA_PICKER_FLAG_FAQ_OPEN    (1u << 6)
#define CUSTOM_MGBA_PICKER_FLAG_FAQ_FIRST   (1u << 7)

#define CUSTOM_MGBA_PICKER_ROW_FLAG_VALID       (1u << 0)
#define CUSTOM_MGBA_PICKER_ROW_FLAG_LOCKED      (1u << 1)
#define CUSTOM_MGBA_PICKER_ROW_FLAG_INELIGIBLE  (1u << 2)
#define CUSTOM_MGBA_PICKER_ROW_FLAG_EQUIPPED    (1u << 3)
#define CUSTOM_MGBA_PICKER_ROW_FLAG_EMPTY       (1u << 4)

#define CUSTOM_MGBA_PICKER_GIMMICK_MEGA     (1u << 0)
#define CUSTOM_MGBA_PICKER_GIMMICK_Z_MOVE   (1u << 1)
#define CUSTOM_MGBA_PICKER_GIMMICK_DYNAMAX  (1u << 2)
#define CUSTOM_MGBA_PICKER_GIMMICK_TERA     (1u << 3)

struct CustomMgbaPartyPickerRow
{
    /*0x00*/ u16 species[6];         /* 6-mon mini icon roster (0 = empty) */
    /*0x0C*/ u8 monCount;            /* Valid mon count (0..6) */
    /*0x0D*/ u8 rowFlags;            /* CUSTOM_MGBA_PICKER_ROW_FLAG_* */
    /*0x0E*/ u8 ruleTierOrViolation; /* Rental: restrictedPolicy (0..3); Party/BT: violation */
    /*0x0F*/ u8 bpCostOrItemCount;   /* Rental: BP unlock cost (0 if unlocked); Party/BT: held item count */
};

struct CustomMgbaPartyPickerMon
{
    /*0x00*/ u16 species;            /* Species ID (0 = empty) */
    /*0x02*/ u16 heldItem;           /* Held Item ID */
    /*0x04*/ u8 type1;               /* Effective primary type */
    /*0x05*/ u8 type2;               /* Effective secondary type */
    /*0x06*/ u8 teraType;            /* Tera type */
    /*0x07*/ u8 level;               /* Normalized display level (50) */
    /*0x08*/ u8 gimmickFlags;        /* CUSTOM_MGBA_PICKER_GIMMICK_* */
    /*0x09*/ u8 speciesCostQuarter;  /* Relative species cost in 0.25 units */
    /*0x0A*/ u16 abilityId;          /* Active enum Ability ID */
};

/*
 * 464-byte HPTJ v1 modal Colosseum Party Picker packet mirrored symmetrically
 * by mgba-poketopia include/mgba/internal/gba/poketopia_ext.h.
 */
struct CustomMgbaPartyPickerPacket
{
    /*0x000*/ u32 magic;                  /* CUSTOM_MGBA_EXT_PARTY_PICKER_MAGIC ("HPTJ") */
    /*0x004*/ u16 version;                /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;               /* CUSTOM_MGBA_CMD_PARTY_PICKER_V1 (0x0013) */
    /*0x008*/ u32 sequence;               /* Monotonic update counter */

    /*0x00C*/ u8 cupId;                   /* enum CustomColosseumId (0..7) */
    /*0x00D*/ u8 format;                  /* 0=Singles, 1=Doubles */
    /*0x00E*/ u8 category;                /* 0=Party, 1=BattleTeam, 2=Rental */
    /*0x00F*/ u8 listCursor;              /* Focused row [0..rowCount-1] */
    /*0x010*/ u8 rowCount;                /* 1 (Party), 6 (BattleTeam), or 8 (Rental) */
    /*0x011*/ u8 activeSource;            /* Currently equipped entrySource in HPT7 */
    /*0x012*/ u8 activeIndex;             /* Currently equipped entryIndex in HPT7 */
    /*0x013*/ u8 flags;                   /* CUSTOM_MGBA_PICKER_FLAG_* */

    /*0x014*/ u8 focusedValid;            /* 1 = focused entry passes cup rules */
    /*0x015*/ u8 focusedViolation;        /* enum CustomBattleRuleViolation / 0xFE / 0xFF */
    /*0x016*/ u8 focusedMonCount;         /* 0..6 valid mons in focused entry */
    /*0x017*/ u8 focusedItemCount;        /* 0..6 mons holding items */
    /*0x018*/ u8 teamConfiguredCount;     /* 0..6 non-empty Battle Teams */
    /*0x019*/ u8 rentalUsableCount;       /* 0..8 rentals unlocked & eligible for cupId */
    /*0x01A*/ u8 partyMonCount;           /* 0..6 valid mons in player's hand Party */
    /*0x01B*/ u8 teamsUnlocked;           /* 1 = Battle Team Editor unlocked */

    /*0x01C*/ u16 battlePoints;           /* Current spendable BP */
    /*0x01E*/ u16 totalCostQuarter;       /* Sum of focusedMons[].speciesCostQuarter */

    /*0x020*/ struct CustomMgbaPartyPickerRow rows[CUSTOM_MGBA_PICKER_MAX_ROWS]; /* 128 B */
    /*0x0A0*/ struct CustomMgbaPartyPickerMon focusedMons[6];                     /* 72 B */
    /*0x0E8*/ u8 focusedTitleUtf8[48];    /* ROM-authoritative focused entry title */
    /*0x118*/ u8 conceptUtf8[96];         /* ROM-authoritative concept / role summary */
    /*0x178*/ u8 statusUtf8[64];          /* Transient feedback or rejection toast */
    /*0x1B8*/ u8 focusedSlotNgMask[6];    /* Per-slot CUSTOM_SLOT_NG_* bitmask for focused candidate */
    /*0x1BE*/ u8 focusedSlotDupGroup[6];  /* Per-slot packed dup groups (lo4=item, hi4=species) */
    /*0x1C4*/ u8 focusedPartyNgMask;      /* CUSTOM_PARTY_NG_* bitmask for focused candidate */
    /*0x1C5*/ u8 focusedNgIssueCount;     /* Distinct NG issue count for focused candidate */
    /*0x1C6*/ u16 focusedOffendingMove;   /* First disallowed bonus move ID, or 0 */
    /*0x1C8*/ u8 reserved[8];             /* Explicit zero padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaPartyPickerRow) == 16, CustomMgbaPartyPickerRowAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaPartyPickerMon) == 12, CustomMgbaPartyPickerMonAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaPartyPickerPacket) == 464, CustomMgbaPartyPickerPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyPickerPacket, rows) == 0x020, CustomMgbaPartyPickerRowsOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyPickerPacket, focusedMons) == 0x0A0, CustomMgbaPartyPickerMonsOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyPickerPacket, focusedTitleUtf8) == 0x0E8, CustomMgbaPartyPickerTitleOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyPickerPacket, conceptUtf8) == 0x118, CustomMgbaPartyPickerConceptOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaPartyPickerPacket, statusUtf8) == 0x178, CustomMgbaPartyPickerStatusOffset);

/*
 * Copies a populated 464-byte HPTJ packet into the shared modal EWRAM union,
 * stamps header invariants, increments sequence, and rings
 * CUSTOM_MGBA_CMD_PARTY_PICKER_V1. No-op if pkt is NULL.
 */
void CustomMgbaExt_PublishPartyPicker(const struct CustomMgbaPartyPickerPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTJ buffer.
 */
const struct CustomMgbaPartyPickerPacket *CustomMgbaExt_GetLastPartyPickerPacket(void);

/*
 * Emits a lightweight structured diagnostic event to the Poketopia mGBA host
 * play logger via REG_CUSTOM_MGBA_EXT_DIAG0/DIAG1 and CUSTOM_MGBA_CMD_DIAG_EVENT_V1,
 * and records the payload in a 4-byte EWRAM slot for automated unit tests.
 *
 * Params:
 *   eventId - enum CustomMgbaDiagEvent identifier.
 *   detail  - Event-specific 8-bit reason/violation/outcome code.
 *   arg1    - Event-specific packed 16-bit context fields.
 * Preconditions:
 *   None (no-op on stock mGBA / real GBA for host I/O; always updates test record).
 */
void CustomMgbaExt_EmitDiagEvent(enum CustomMgbaDiagEvent eventId, u8 detail, u16 arg1);

/*
 * Returns a read-only pointer to the most recently emitted diagnostic event record.
 */
const struct CustomMgbaDiagRecord *CustomMgbaExt_GetLastDiagEvent(void);

/*
 * Clears the cached last diagnostic event record (and TESTING history buffer).
 */
void CustomMgbaExt_ClearLastDiagEvent(void);

#if TESTING
/*
 * Returns the number of diagnostic events captured since the last clear
 * (capped at CUSTOM_MGBA_DIAG_TEST_HISTORY_CAP). TESTING builds only.
 */
u32 CustomMgbaExt_GetDiagEventHistoryCount(void);

/*
 * Returns a read-only pointer to the index-th captured diagnostic event in
 * chronological order, or NULL when index >= CustomMgbaExt_GetDiagEventHistoryCount().
 * TESTING builds only.
 */
const struct CustomMgbaDiagRecord *CustomMgbaExt_GetDiagEventHistoryAt(u32 index);
#endif

/*
 * Emits CUSTOM_MGBA_DIAG_BATTLE_START_RULES with active mode/balance/Champions
 * status rule flags at battle initialization.
 *
 * Preconditions:
 *   gBattleTypeFlags is initialized for the incoming battle; SaveBlock3 is mapped.
 * Postconditions:
 *   Emits one 0x0014 doorbell on Poketopia mGBA (no-op on stock mGBA / GBA).
 */
void CustomMgbaExt_EmitBattleStartRules(void);

/*
 * Emits CUSTOM_MGBA_DIAG_BATTLE_CONFUSION_SET when a battler becomes confused.
 *
 * Params:
 *   battler      - Battler slot index [0..3].
 *   source       - CUSTOM_MGBA_BATTLE_CONFUSION_SRC_* identifier [0..7].
 *   initialTimer - Initial confusionTimer value (2..5 or PERMANENT_VOLATILE=16).
 *   sourceId     - Move or Item ID that caused confusion (clamped to 11 bits [0..2047]).
 */
void CustomMgbaExt_EmitBattleConfusionSet(u8 battler, u8 source, u8 initialTimer, u16 sourceId);

/*
 * Emits CUSTOM_MGBA_DIAG_BATTLE_CONFUSION_ROLL on every confusion action check
 * (self-hit, acted normally, or snapped out of confusion).
 *
 * Params:
 *   battler     - Battler slot index [0..3].
 *   didSelfHit  - TRUE when the confusion self-damage roll triggered.
 *   isPermanent - TRUE when confusionTimer was PERMANENT_VOLATILE before decrement.
 *   snappedOut  - TRUE when confusionTimer reached 0 and cleared confusion.
 *   timerAfter  - Remaining confusionTimer after this check (0..16).
 *   chancePct   - Effective self-hit percentage rule used (33 or 50).
 */
void CustomMgbaExt_EmitBattleConfusionRoll(
    u8 battler,
    bool32 didSelfHit,
    bool32 isPermanent,
    bool32 snappedOut,
    u8 timerAfter,
    u8 chancePct);

/*
 * Emits CUSTOM_MGBA_DIAG_BATTLE_PARALYSIS_ROLL on every paralysis immobility check
 * (both fully paralyzed and able to move).
 *
 * Params:
 *   battler        - Battler slot index [0..3].
 *   fullyParalyzed - TRUE when paralysis prevented movement.
 *   chanceX2       - Effective immobility rate in 0.5% units (25 = 12.5%, 50 = 25%).
 */
void CustomMgbaExt_EmitBattleParalysisRoll(u8 battler, bool32 fullyParalyzed, u8 chanceX2);

/*
 * Emits CUSTOM_MGBA_DIAG_BATTLE_FREEZE_ROLL on every freeze thaw check
 * (both stayed frozen and thawed out, including Champions 3rd-attempt forced thaw).
 *
 * Params:
 *   battler           - Battler slot index [0..3].
 *   didThaw           - TRUE when the battler thawed on this check.
 *   forcedCap         - TRUE when thaw occurred due to the freezeTurns cap rather than RNG.
 *   freezeTurnsBefore - Recorded freezeTurns value prior to this check (0..7).
 *   chancePct         - Effective per-attempt thaw probability percentage (25 or 20).
 */
void CustomMgbaExt_EmitBattleFreezeRoll(
    u8 battler,
    bool32 didThaw,
    bool32 forcedCap,
    u8 freezeTurnsBefore,
    u8 chancePct);

/*
 * Emits CUSTOM_MGBA_DIAG_BATTLE_SLEEP_SET when sleep turns are assigned.
 *
 * Params:
 *   battler         - Battler slot index [0..3].
 *   source          - CUSTOM_MGBA_BATTLE_SLEEP_SRC_* identifier [0..7].
 *   sleepTurns      - Raw STATUS1_SLEEP turn counter assigned (e.g. 2..8).
 *   isChampionsRule - TRUE when GEN_CHAMPIONS sleep turn distribution was active.
 */
void CustomMgbaExt_EmitBattleSleepSet(u8 battler, u8 source, u8 sleepTurns, bool32 isChampionsRule);

/*
 * Notifies the Poketopia mGBA host of live Report / Auto-Save state changes
 * (WRITING / DONE / ERROR) to drive the top-right Report icon indicator across
 * all screens without modifying EWRAM overlay packets.
 *
 * Params:
 *   saveIndState - One of CUSTOM_MGBA_SAVE_IND_* (0..5).
 */
void CustomMgbaExt_NotifySaveIndicator(u8 saveIndState);

/* =========================================================================
 * HPTK v1 (0x0015) — 720x480 Unified HD Poketopia Pokedex Packet (464 B)
 * ========================================================================= */

#define CUSTOM_MGBA_POKEDEX_LIST_VISIBLE   10u
#define CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE  8u
#define CUSTOM_MGBA_POKEDEX_EVOS_MAX       8u
#define CUSTOM_MGBA_POKEDEX_FORMS_MAX      12u
#define CUSTOM_MGBA_POKEDEX_RULE_AXES      6u
#define CUSTOM_MGBA_POKEDEX_GIMMICK_AXES   6u
#define CUSTOM_MGBA_POKEDEX_TYPE_CHART_LEN 20u

enum CustomMgbaPokedexMode
{
    CUSTOM_POKEDEX_MODE_FULL              = 0,
    CUSTOM_POKEDEX_MODE_TRAINING_JUMP     = 1,
    CUSTOM_POKEDEX_MODE_BATTLE_RESTRICTED = 2,
    CUSTOM_POKEDEX_MODE_COUNT             = 3,
};

enum CustomMgbaPokedexFocusPane
{
    CUSTOM_POKEDEX_FOCUS_LIST   = 0,
    CUSTOM_POKEDEX_FOCUS_DETAIL = 1,
};

enum CustomMgbaPokedexTab
{
    CUSTOM_POKEDEX_TAB_STATS_ABILITIES = 0,
    CUSTOM_POKEDEX_TAB_MOVES           = 1,
    CUSTOM_POKEDEX_TAB_EVO_FORMS       = 2,
    CUSTOM_POKEDEX_TAB_COUNT           = 3,
};

enum CustomMgbaPokedexSortMode
{
    CUSTOM_POKEDEX_SORT_NATDEX    = 0,
    CUSTOM_POKEDEX_SORT_RANK_DESC = 1,
    CUSTOM_POKEDEX_SORT_BST_DESC  = 2,
    CUSTOM_POKEDEX_SORT_COUNT     = 3,
};

enum CustomMgbaPokedexRuleAxis
{
    CUSTOM_POKEDEX_RULE_ANCHOR     = 0,
    CUSTOM_POKEDEX_RULE_SINGLES    = 1,
    CUSTOM_POKEDEX_RULE_DOUBLES    = 2,
    CUSTOM_POKEDEX_RULE_S_INVERSE  = 3,
    CUSTOM_POKEDEX_RULE_D_INVERSE  = 4,
    CUSTOM_POKEDEX_RULE_COUNT      = 5,
};

enum CustomMgbaPokedexGimmickAxis
{
    CUSTOM_POKEDEX_GIMMICK_ALL     = 0,
    CUSTOM_POKEDEX_GIMMICK_MEGA    = 1,
    CUSTOM_POKEDEX_GIMMICK_ZMOVE   = 2,
    CUSTOM_POKEDEX_GIMMICK_DYNAMAX = 3,
    CUSTOM_POKEDEX_GIMMICK_TERA    = 4,
    CUSTOM_POKEDEX_GIMMICK_NONE    = 5,
    CUSTOM_POKEDEX_GIMMICK_COUNT   = 6,
};

enum CustomMgbaPokedexMoveFilter
{
    CUSTOM_POKEDEX_MFILT_ALL      = 0,
    CUSTOM_POKEDEX_MFILT_LEVEL    = 1,
    CUSTOM_POKEDEX_MFILT_TM_TUTOR = 2,
    CUSTOM_POKEDEX_MFILT_EGG      = 3,
    CUSTOM_POKEDEX_MFILT_BONUS    = 4,
    CUSTOM_POKEDEX_MFILT_COUNT    = 5,
};

enum CustomMgbaPokedexFormKind
{
    CUSTOM_POKEDEX_FORM_BASE     = 0,
    CUSTOM_POKEDEX_FORM_MEGA     = 1,
    CUSTOM_POKEDEX_FORM_GMAX     = 2,
    CUSTOM_POKEDEX_FORM_REGIONAL = 3,
    CUSTOM_POKEDEX_FORM_BATTLE   = 4,
    CUSTOM_POKEDEX_FORM_OTHER    = 5,
};

enum CustomMgbaPokedexEvoRelation
{
    CUSTOM_POKEDEX_EVO_PRE_EVO = 0,
    CUSTOM_POKEDEX_EVO_SELF    = 1,
    CUSTOM_POKEDEX_EVO_STAGE1  = 2,
    CUSTOM_POKEDEX_EVO_STAGE2  = 3,
};

/* Packet-level flags (CustomMgbaPokedexPacket.flags). */
#define CUSTOM_POKEDEX_FLAG_DRAFT_DIRTY        (1u << 0)
#define CUSTOM_POKEDEX_FLAG_CONFIRM_HOME_OPEN  (1u << 1)
#define CUSTOM_POKEDEX_FLAG_CONFIRM_HOME_YES   (1u << 2)
#define CUSTOM_POKEDEX_FLAG_MOVE_DETAIL_OPEN   (1u << 3)
#define CUSTOM_POKEDEX_FLAG_PASSIVE_TOGGLE_ON  (1u << 4)
#define CUSTOM_POKEDEX_FLAG_PASSIVE_UNLOCKED   (1u << 5)
#define CUSTOM_POKEDEX_FLAG_CAN_RETURN_HOME    (1u << 6)
#define CUSTOM_POKEDEX_FLAG_HAS_EVO_HISTORY    (1u << 7)

/* Per-species active Balance modification breakdown bitmask (modMask in listRows, evos, forms, currentModMask). */
#define CUSTOM_POKEDEX_MOD_STATS               (1u << 0) /* Base stat(s) modified by active Balance Stats/Types */
#define CUSTOM_POKEDEX_MOD_TYPES               (1u << 1) /* Type 1 or 2 modified by active Balance Stats/Types */
#define CUSTOM_POKEDEX_MOD_ABILITIES           (1u << 2) /* Ability slot(s) modified by active Balance Abilities */
#define CUSTOM_POKEDEX_MOD_BONUS_MOVES         (1u << 3) /* Bonus learnset move(s) added by active Bonus Moves */
#define CUSTOM_POKEDEX_MOD_FORM_CHANGE         (1u << 4) /* Form-change table modified (e.g. Standard Darmanitan Zen) */

/* Active vanilla-ability spec modification bitmask for Tab 0 slots (CustomMgbaPokedexPacket.abilitySpecModMask). */
#define CUSTOM_POKEDEX_ABSPEC_SLOT0            (1u << 0) /* Ability 1 spec changed from vanilla */
#define CUSTOM_POKEDEX_ABSPEC_SLOT1            (1u << 1) /* Ability 2 spec changed from vanilla */
#define CUSTOM_POKEDEX_ABSPEC_HIDDEN           (1u << 2) /* Hidden ability spec changed from vanilla */
#define CUSTOM_POKEDEX_ABSPEC_PASSIVE          (1u << 3) /* Passive ability spec changed from vanilla (only when passive ON) */

/* Per-row left-list flags (CustomMgbaPokedexListRow.rowFlags). */
#define CUSTOM_POKEDEX_ROW_ORIGIN_MON          (1u << 0)
#define CUSTOM_POKEDEX_ROW_BALANCE_MOD         (1u << 1)
#define CUSTOM_POKEDEX_ROW_OPPONENT_SIDE       (1u << 2)
#define CUSTOM_POKEDEX_ROW_SCOUT_ELIGIBLE      (1u << 3)
#define CUSTOM_POKEDEX_ROW_PRE_EVO_ALLOW       (1u << 4)
#define CUSTOM_POKEDEX_ROW_HAS_FORMS           (1u << 5)

/* Per-move modification flags (CustomMgbaPokedexMoveRow.modFlags). */
#define CUSTOM_POKEDEX_MMOD_BALANCE            (1u << 0)
#define CUSTOM_POKEDEX_MMOD_CHAMPIONS          (1u << 1)
#define CUSTOM_POKEDEX_MMOD_HAS_TRANSFORM      (1u << 2)
#define CUSTOM_POKEDEX_MMOD_HAS_SIG_ZMOVE      (1u << 3)
#define CUSTOM_POKEDEX_MMOD_HAS_GMAX           (1u << 4)

/* Evolution row flags (CustomMgbaPokedexEvoEntry.evoFlags). */
#define CUSTOM_POKEDEX_EVO_FLAG_JUMPABLE       (1u << 0)
#define CUSTOM_POKEDEX_EVO_FLAG_BALANCE_MOD    (1u << 1)
#define CUSTOM_POKEDEX_EVO_FLAG_SCOUT_ELIGIBLE (1u << 2)

/* Form row flags (CustomMgbaPokedexFormEntry.formFlags). Bits 3..7 pack CUSTOM_POKEDEX_MOD_* (5 bits). */
#define CUSTOM_POKEDEX_FORM_FLAG_ACTIVE        (1u << 0)
#define CUSTOM_POKEDEX_FORM_FLAG_BALANCE_MOD   (1u << 1)
#define CUSTOM_POKEDEX_FORM_FLAG_SELECTABLE    (1u << 2)
#define CUSTOM_POKEDEX_FORM_MOD_SHIFT          3u

struct CustomMgbaPokedexListRow
{
    /*0x00*/ u16 species;
    /*0x02*/ u16 natDexNum;
    /*0x04*/ u8 costQuarter;
    /*0x05*/ u8 tier;
    /*0x06*/ u8 rowFlags;
    /*0x07*/ u8 modMask; /* CUSTOM_POKEDEX_MOD_* breakdown (replaces unused type1 byte) */
};

struct CustomMgbaPokedexMoveRow
{
    /*0x00*/ u16 move;
    /*0x02*/ u8 type;
    /*0x03*/ u8 category;
    /*0x04*/ u8 power;
    /*0x05*/ u8 accuracy;
    /*0x06*/ u8 basePp;
    /*0x07*/ s8 priority;
    /*0x08*/ u8 sourceMask;
    /*0x09*/ u8 level;
    /*0x0A*/ u8 modFlags;
    /*0x0B*/ u8 zPower;
    /*0x0C*/ u16 maxMoveId;
    /*0x0E*/ u8 maxPower;
    /*0x0F*/ u8 zEffect;
};

struct CustomMgbaPokedexEvoEntry
{
    /*0x00*/ u16 species;
    /*0x02*/ u16 natDexNum;
    /*0x04*/ u8 relation;
    /*0x05*/ u8 costQuarter;
    /*0x06*/ u8 tier;
    /*0x07*/ u8 evoFlags;
    /*0x08*/ u8 type1;
    /*0x09*/ u8 type2;
    /*0x0A*/ u8 modMask;  /* CUSTOM_POKEDEX_MOD_* breakdown */
    /*0x0B*/ u8 reserved;
};

struct CustomMgbaPokedexFormEntry
{
    /*0x00*/ u16 species;
    /*0x02*/ u16 triggerItem;
    /*0x04*/ u8 formKind;
    /*0x05*/ u8 type1;
    /*0x06*/ u8 type2;
    /*0x07*/ u8 tier;
    /*0x08*/ u8 costQuarter;
    /*0x09*/ u8 formFlags;
    /*0x0A*/ u16 gmaxMoveId;
};

union CustomMgbaPokedexTabPayload
{
    struct
    {
        /*0x00*/ u8 defEffNormal[CUSTOM_MGBA_POKEDEX_TYPE_CHART_LEN];
        /*0x14*/ u8 defEffInverse[CUSTOM_MGBA_POKEDEX_TYPE_CHART_LEN];
        /*0x28*/ u8 pad[208];
    } stats;

    struct
    {
        /*0x00*/ u16 totalMoves;
        /*0x02*/ u16 moveCursor;
        /*0x04*/ u16 moveScroll;
        /*0x06*/ u8 moveVisibleCount;
        /*0x07*/ u8 moveFilter;
        /*0x08*/ struct CustomMgbaPokedexMoveRow visibleMoves[CUSTOM_MGBA_POKEDEX_MOVES_VISIBLE];
        /*0x88*/ u16 detailSigZMove;
        /*0x8A*/ u16 detailSigZItem;
        /*0x8C*/ u16 detailTransformMove;
        /*0x8E*/ u16 detailTransformItem;
        /*0x90*/ u16 detailTransformSpecies;
        /*0x92*/ u8 detailSigZPower;
        /*0x93*/ u8 detailVanillaPower;
        /*0x94*/ u8 detailVanillaAcc;
        /*0x95*/ u8 detailVanillaPp;
        /*0x96*/ u8 detailVanillaType;
        /*0x97*/ s8 detailVanillaPriority;
        /*0x98*/ u8 detailZEffect;
        /*0x99*/ u8 detailTransformFlags;
        /*0x9A*/ u16 detailZTypeMove;
        /*0x9C*/ u8 pad[92];
    } moves;

    struct
    {
        /*0x00*/ u8 evoCount;
        /*0x01*/ u8 detailCursor;
        /*0x02*/ u8 formListCount;
        /*0x03*/ u8 formListScroll;
        /*0x04*/ struct CustomMgbaPokedexEvoEntry evos[CUSTOM_MGBA_POKEDEX_EVOS_MAX];
        /*0x64*/ struct CustomMgbaPokedexFormEntry forms[CUSTOM_MGBA_POKEDEX_FORMS_MAX];
        /*0xF4*/ u8 formListTotal;
        /*0xF5*/ u8 pad[3];
    } evoForms;
};

struct CustomMgbaPokedexPacket
{
    /*0x000*/ u32 magic;                  /* CUSTOM_MGBA_EXT_POKEDEX_MAGIC ("HPTK") */
    /*0x004*/ u16 version;                /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;               /* CUSTOM_MGBA_CMD_POKEDEX_V1 (0x0015) */
    /*0x008*/ u32 sequence;               /* Monotonic packet sequence counter */
    /*0x00C*/ u8 mode;                    /* enum CustomMgbaPokedexMode */
    /*0x00D*/ u8 focusPane;               /* enum CustomMgbaPokedexFocusPane */
    /*0x00E*/ u8 activeTab;               /* enum CustomMgbaPokedexTab */
    /*0x00F*/ u8 sortMode;                /* enum CustomMgbaPokedexSortMode */
    /*0x010*/ u8 rankRuleAxis;            /* enum CustomMgbaPokedexRuleAxis */
    /*0x011*/ u8 flags;                   /* CUSTOM_POKEDEX_FLAG_* bitmask */
    /*0x012*/ u8 balanceModeMask;         /* Active Balance/Bonus/Passive/Champions mask */
    /*0x013*/ u8 formIndex;               /* Active form slot index [0..formCount-1] */
    /*0x014*/ u16 totalListCount;         /* Total entries in left list */
    /*0x016*/ u16 listCursor;             /* Selected entry index in left list */
    /*0x018*/ u16 listScroll;             /* Top visible index in left list */
    /*0x01A*/ u16 originSpecies;          /* Edited species in TRAINING_JUMP, else 0 */
    /*0x01C*/ u16 currentSpecies;         /* Active resolved species (incl. form) */
    /*0x01E*/ u16 natDexNum;              /* National Dex number */

    /*0x020*/ struct CustomMgbaPokedexListRow listRows[CUSTOM_MGBA_POKEDEX_LIST_VISIBLE]; /* 80 B */

    /*0x070*/ u8 effStats[6];             /* Effective H/A/B/C/D/S under active options */
    /*0x076*/ s8 statDeltas[6];           /* Effective - Vanilla (0 when balance stats OFF) */
    /*0x07C*/ u8 effTypes[2];             /* Effective type 1 / 2 */
    /*0x07E*/ u8 vanillaTypes[2];         /* Vanilla type 1 / 2 */
    /*0x080*/ u16 effAbilities[3];        /* Effective ability slots 0/1/hidden */
    /*0x086*/ u16 vanillaAbilities[3];    /* Vanilla ability slots 0/1/hidden */
    /*0x08C*/ u16 passiveAbility;         /* Static ROM passive (always populated for inspection) */
    /*0x08E*/ u16 height;                 /* Decimeters (e.g. 17 = 1.7 m) */
    /*0x090*/ u16 weight;                 /* Hectograms (e.g. 905 = 90.5 kg; 0 = G-Max unknown) */
    /*0x092*/ u16 gmaxMoveId;             /* Species G-Max signature move ID (0 if none) */
    /*0x094*/ u16 formTriggerItem;        /* Required item for active form (Mega stone, etc.) */
    /*0x096*/ u8 costQuarter;             /* Active rule-axis cost (1..40, 0=unranked) */
    /*0x097*/ u8 tier;                    /* Active rule-axis fine tier (0..15) */
    /*0x098*/ u8 rankFlags;               /* CUSTOM_SPECIES_RANK_FLAG_* */
    /*0x099*/ u8 formCount;               /* Total switchable forms for current species */
    /*0x09A*/ u8 formKind;                /* enum CustomMgbaPokedexFormKind */
    /*0x09B*/ u8 gmaxMoveType;            /* Base move type converted to gmaxMoveId */
    /*0x09C*/ u16 baseSpecies;            /* Base species ID (formSpeciesIdTable[0] or self) */
    /*0x09E*/ u8 passiveUnlockCur;        /* Future individual unlock progress (0 in v1) */
    /*0x09F*/ u8 passiveUnlockReq;        /* Future individual unlock requirement (0 in v1) */
    /*0x0A0*/ u8 ruleCosts[CUSTOM_MGBA_POKEDEX_GIMMICK_AXES]; /* Costs for all 6 gimmick axes under active format */
    /*0x0A6*/ u8 listVisibleCount;        /* Valid entries in listRows[0..9] */
    /*0x0A7*/ u8 rankGimmickAxis;         /* enum CustomMgbaPokedexGimmickAxis */

    /*0x0A8*/ union CustomMgbaPokedexTabPayload tab; /* 248 B */
    /*0x1A0*/ u8 currentModMask;          /* CUSTOM_POKEDEX_MOD_* for currentSpecies across all tabs */
    /*0x1A1*/ u8 abilityCursor;           /* Tab 0 detail focus slot (0=Ab1, 1=Ab2, 2=Hidden, 3=Passive) */
    /*0x1A2*/ u8 abilityDetailOpen;       /* 1 when Tab 0 Ability Detail modal is open, else 0 */
    /*0x1A3*/ u8 abilitySpecModMask;      /* CUSTOM_POKEDEX_ABSPEC_* vanilla-ability spec changes active */
    /*0x1A4*/ u8 statusUtf8[44];          /* Optional NUL-terminated UTF-8 status message */
};

STATIC_ASSERT(sizeof(struct CustomMgbaPokedexListRow) == 8, CustomMgbaPokedexListRowAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaPokedexMoveRow) == 16, CustomMgbaPokedexMoveRowAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaPokedexEvoEntry) == 12, CustomMgbaPokedexEvoEntryAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaPokedexFormEntry) == 12, CustomMgbaPokedexFormEntryAbiSize);
STATIC_ASSERT(sizeof(union CustomMgbaPokedexTabPayload) == 248, CustomMgbaPokedexTabPayloadAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaPokedexPacket) == 464, CustomMgbaPokedexPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaPokedexPacket, currentModMask) == 0x1A0, CustomMgbaPokedexCurrentModMaskOffset);

/*
 * Copies a populated 464-byte HPTK Pokedex packet into the shared modal EWRAM
 * union and rings the CUSTOM_MGBA_CMD_POKEDEX_V1 doorbell.
 *
 * Params:
 *   pkt - Source packet (no-op if NULL).
 */
void CustomMgbaExt_PublishPokedex(const struct CustomMgbaPokedexPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTK buffer.
 */
const struct CustomMgbaPokedexPacket *CustomMgbaExt_GetLastPokedexPacket(void);

/* HPTL (0x0016) bidirectional host Battle AI RPC opcodes, modes, and statuses. */
#define CUSTOM_MGBA_AIB_OP_INIT             0u
#define CUSTOM_MGBA_AIB_OP_SYNC_SELF        1u
#define CUSTOM_MGBA_AIB_OP_OBSERVE_EVENTS   2u
#define CUSTOM_MGBA_AIB_OP_THINK_START      3u
#define CUSTOM_MGBA_AIB_OP_THINK_POLL       4u

#define CUSTOM_MGBA_AIB_REQ_ASYNC           0u
#define CUSTOM_MGBA_AIB_REQ_SYNC_BLOCKING   1u

#define CUSTOM_MGBA_AIB_STATUS_PENDING      0u
#define CUSTOM_MGBA_AIB_STATUS_OK           1u
#define CUSTOM_MGBA_AIB_STATUS_TIMEOUT_BEST 2u
#define CUSTOM_MGBA_AIB_STATUS_ERR_INVALID  3u
#define CUSTOM_MGBA_AIB_STATUS_ERR_NO_DB    4u

#define CUSTOM_MGBA_AIB_INIT_FLAG_FAST_HEADLESS (1u << 0)
#define CUSTOM_MGBA_AIB_INIT_FLAG_INVERSE       (1u << 1)
#define CUSTOM_MGBA_AIB_INIT_FLAG_OPEN_SHEET    (1u << 2) /* Symmetric Open Team Sheet (no EV/IV stats) */
#define CUSTOM_MGBA_AIB_INIT_FLAG_BO3_CARRYOVER (1u << 3) /* BO3 Game 2/3: retain prior opp behavior history */

/* Host-side HPTL policy tiers carried in OP_INIT payload.init.difficultyTier (0x00A). */
#define CUSTOM_MGBA_AIB_POLICY_AUTO_MAX         0u /* Legacy/unset -> treated as OPTIMAL on host */
#define CUSTOM_MGBA_AIB_POLICY_OPENING          1u /* Opening Exhibition beginner battle */
#define CUSTOM_MGBA_AIB_POLICY_STANDARD         2u /* Optional moderated tier */
#define CUSTOM_MGBA_AIB_POLICY_OPTIMAL          3u /* Full Expectiminimax+PIMC fair-play strength */

/* Host-side HPTL policy flags carried in OP_INIT payload.init.policyFlags (0x042). */
#define CUSTOM_MGBA_AIB_POLICY_FLAG_NONE        0u /* Strict non-peeking fair-play boundary */

/* Per-mon self sync flags carried in struct CustomMgbaAiBattleSelfMon.monFlags (0x2B). */
#define CUSTOM_MGBA_AIB_SELF_FLAG_GMAX_FACTOR   (1u << 0)

/*
 * 44-byte full-knowledge snapshot of one AI-controlled party member (HPTL).
 * Mirrored byte-for-byte by mGBA struct PoketopiaAiBattleSelfMon.
 */
struct CustomMgbaAiBattleSelfMon
{
    /*0x00*/ u16 species;
    /*0x02*/ u16 item;
    /*0x04*/ u16 ability;
    /*0x06*/ u16 passiveAbility;
    /*0x08*/ u16 moves[4];
    /*0x10*/ u32 status1;
    /*0x14*/ u16 curHp;
    /*0x16*/ u16 maxHp;
    /*0x18*/ u16 stats[5];
    /*0x22*/ u8 pp[4];
    /*0x26*/ u8 level;
    /*0x27*/ u8 teraType;
    /*0x28*/ u8 nature;
    /*0x29*/ u8 gimmickFlags;
    /*0x2A*/ u8 evPreset;
    /*0x2B*/ u8 monFlags;
};

/*
 * 16-byte public battle event pushed to the host belief tracker (HPTL).
 * Mirrored byte-for-byte by mGBA struct PoketopiaAiBattleEvent.
 */
struct CustomMgbaAiBattleEvent
{
    /*0x00*/ u32 eventSeq;
    /*0x04*/ u8 eventType;
    /*0x05*/ u8 battler;
    /*0x06*/ u8 partySlot;
    /*0x07*/ u8 flags;
    /*0x08*/ u16 arg0;
    /*0x0A*/ u16 arg1;
    /*0x0C*/ u16 arg2;
    /*0x0E*/ u16 arg3;
};

/*
 * 48-byte per-battler state snapshot for HPTL THINK requests.
 * Hidden opponent attributes must be zeroed in *_or_0 fields by the caller.
 */
struct CustomMgbaAiBattleActiveSlot
{
    /*0x00*/ u16 species;
    /*0x02*/ u16 ability_or_0;
    /*0x04*/ u16 item_or_0;
    /*0x06*/ u16 passive_or_0;
    /*0x08*/ u16 curHp;
    /*0x0A*/ u16 maxHp;
    /*0x0C*/ u16 substituteHp;
    /*0x0E*/ u16 choicedMove_or_0;
    /*0x10*/ u32 status1;
    /*0x14*/ u32 status2;
    /*0x18*/ u32 status3;
    /*0x1C*/ s8 statStages[7];
    /*0x23*/ u8 partySlot;
    /*0x24*/ u8 hpPct;
    /*0x25*/ u8 activeGimmick;
    /*0x26*/ u8 teraType;
    /*0x27*/ u8 protectStreak;
    /*0x28*/ u8 tauntTurns;
    /*0x29*/ u8 encoreTurns;
    /*0x2A*/ u8 disableTurns;
    /*0x2B*/ u8 hpScaled;
    /*0x2C*/ u8 transformedFlag;
    /*0x2D*/ u8 typeOverride[2];
    /*0x2F*/ u8 pad;
};

/*
 * 8-byte host-computed action choice for one acting slot (HPTL).
 */
struct CustomMgbaAiBattleDecision
{
    /*0x00*/ u8 actionType;
    /*0x01*/ u8 moveSlot;
    /*0x02*/ u8 targetBattler;
    /*0x03*/ u8 switchPartySlot;
    /*0x04*/ u8 gimmickFlags;
    /*0x05*/ u8 reasonCode;
    /*0x06*/ u8 confidence;
    /*0x07*/ u8 pad;
};

/*
 * 464-byte HPTL (0x0016) bidirectional battle AI RPC packet mirrored
 * symmetrically by mGBA include/mgba/internal/gba/poketopia_ext.h.
 * Uses an independent static EWRAM buffer so modal UI packets never collide.
 */
struct CustomMgbaAiBattlePacket
{
    /*0x000*/ u32 magic;     /* CUSTOM_MGBA_AI_BATTLE_MAGIC ("HPTL") */
    /*0x004*/ u16 version;   /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 commandId; /* CUSTOM_MGBA_CMD_AI_BATTLE_V1 (0x0016) */
    /*0x008*/ u32 sequence;  /* Monotonic RPC counter stamped by SendAiBattleRpc */
    /*0x00C*/ u8 opCode;     /* CUSTOM_MGBA_AIB_OP_* */
    /*0x00D*/ u8 reqMode;    /* CUSTOM_MGBA_AIB_REQ_ASYNC or SYNC_BLOCKING */
    /*0x00E*/ u8 outStatus;  /* Host write-back: CUSTOM_MGBA_AIB_STATUS_* */
    /*0x00F*/ u8 hdrFlags;   /* Reserved header flags (0) */

    /*0x010*/ union
    {
        struct
        {
            u32 battleSeed;
            u8 format;
            u8 selfCount;
            u8 oppCount;
            u8 actingSide;
            u8 balanceModeMask;
            u8 allowedGimmickMask;
            u8 difficultyTier;
            u8 initFlags;
            u16 trainerId;
            u16 poolId;
            u16 oppSpecies[6];
            u8 oppLevel[6];
            u8 oppType1[6];
            u8 oppType2[6];
            u8 oppRevealPolicy[6];
            u16 oppPublicPassive[6];
            u8 oppTrainerClass;
            u8 aiStyleHint;
            u8 policyFlags;
            u8 padOtsAlign;
            struct CustomMgbaAiOppOtsMon oppOts[6]; /* 0x044..0x0A3 inside payload.init (96 B) */
            u8 padInit[236];
        } init;

        struct
        {
            u8 slotOffset;
            u8 monCount;
            u8 padSelf[2];
            struct CustomMgbaAiBattleSelfMon mons[6];
            u8 padSelfTail[132];
        } syncSelf;

        struct
        {
            u8 eventCount;
            u8 padObs[3];
            struct CustomMgbaAiBattleEvent events[24];
            u8 padObsTail[12];
        } observe;

        struct
        {
            u16 turnNumber;
            u16 timeBudgetMs;
            u8 promptType;
            u8 activeMask;
            u8 slotOrderNeeded;
            u8 weather;
            u8 weatherTurns;
            u8 terrain;
            u8 terrainTurns;
            u8 trickRoomTurns;
            u8 gravityTurns;
            u8 sideScreens[2][4];
            u8 sideHazards[2];
            u8 padFld;
            struct CustomMgbaAiBattleActiveSlot active[4];
            u8 oppPartyFaintedMask;
            u8 oppPartySeenMask;
            u8 oppGimmickUsedMask;
            u8 selfGimmickUsedMask;
            u8 selfPartyAliveMask;
            u8 selfSwitchForbiddenMask;
            u16 forcedSwitchSlotMask;
            u8 padThink[176];
        } think;

        u8 raw[400];
    } payload;

    /*0x1A0*/ struct CustomMgbaAiBattleDecision outDecisions[2];
    /*0x1B0*/ s32 outBestScore;
    /*0x1B4*/ u32 outNodesEvaluated;
    /*0x1B8*/ u16 outElapsedMs;
    /*0x1BA*/ u8 outSearchDepth;
    /*0x1BB*/ u8 outFallbackUsed;
    /*0x1BC*/ u8 outResultReserved[20];
};

STATIC_ASSERT(sizeof(struct CustomMgbaAiBattleSelfMon) == 44, CustomMgbaAiBattleSelfMonAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaAiBattleEvent) == 16, CustomMgbaAiBattleEventAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaAiBattleActiveSlot) == 48, CustomMgbaAiBattleActiveSlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaAiBattleDecision) == 8, CustomMgbaAiBattleDecisionAbiSize);
STATIC_ASSERT(sizeof(((struct CustomMgbaAiBattlePacket *)0)->payload) == 400, CustomMgbaAiBattlePayloadAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaAiBattlePacket) == 464, CustomMgbaAiBattlePacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaAiBattlePacket, payload) == 0x010, CustomMgbaAiBattlePayloadOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaAiBattlePacket, outDecisions) == 0x1A0, CustomMgbaAiBattleResultOffset);

/*
 * Returns the dedicated 464-byte EWRAM buffer reserved for HPTL battle AI RPCs.
 * Disjoint from sCustomMgbaModalBuf and all persistent HUD/message buffers.
 */
struct CustomMgbaAiBattlePacket *CustomMgbaExt_GetAiBattleBuf(void);

/*
 * Submits an HPTL battle AI RPC synchronously to the mGBA host doorbell.
 * If pkt != CustomMgbaExt_GetAiBattleBuf(), copies pkt in before ringing and
 * copies the updated packet back into *pkt afterwards.
 *
 * Params:
 *   pkt - Request packet (no-op returning FALSE if NULL).
 * Returns:
 *   TRUE when a Poketopia-extended mGBA host responded and updated outStatus;
 *   FALSE on stock mGBA, real hardware, or when the host did not handle 0x0016.
 * Postconditions:
 *   On FALSE, outStatus is normalized to CUSTOM_MGBA_AIB_STATUS_PENDING.
 */
bool32 CustomMgbaExt_SendAiBattleRpc(struct CustomMgbaAiBattlePacket *pkt);

/*
 * Queries whether the attached mGBA host advertises headless synchronous AI mode
 * (POKETOPIA_HEADLESS_SYNC=1 or GBAPoketopiaExtSetHeadlessSyncMode(ext, true)).
 *
 * Returns:
 *   TRUE only when CustomMgbaExt_Probe() succeeds and CUSTOM_MGBA_EXT_CAP_HEADLESS_SYNC
 *   is set in REG_CUSTOM_MGBA_EXT_CAPS; FALSE on stock mGBA or real hardware.
 */
bool32 CustomMgbaExt_IsHeadlessSyncMode(void);

/* =========================================================================
 * HPTM v1 (0x0017) — 720x480 Unified Held-Item & Individual BP Shop UI (464 B)
 *
 * Shared symmetrically with mgba-poketopia include/mgba/internal/gba/poketopia_ext.h
 * for three unified contexts:
 *   0 = BP Exchange Counter (353 individual battle items + 4 rentals/passes)
 *   1 = Training Editor [道具] tab (ZL=能力 / ZR=技 / SELECT=道具)
 *   2 = Battle Team Editor (HPT2) per-team heldItemOverride picker
 * ========================================================================= */

#define CUSTOM_MGBA_ITEM_UI_VISIBLE_ROWS      9u

#define CUSTOM_MGBA_ITEM_UI_MODE_SHOP         0u
#define CUSTOM_MGBA_ITEM_UI_MODE_EQUIP        1u
#define CUSTOM_MGBA_ITEM_UI_MODE_TEAM_OVR     2u

/* Row flags in CustomMgbaItemUiRow.flags */
#define CUSTOM_MGBA_ITEM_ROW_FLAG_NONE        (1u << 0) /* Leading "なし（外す）" row */
#define CUSTOM_MGBA_ITEM_ROW_FLAG_OWNED       (1u << 1) /* Owned in ownedItemFlags / unlockFlags */
#define CUSTOM_MGBA_ITEM_ROW_FLAG_UNLOCKED    (1u << 2) /* Colosseum progression gate satisfied */
#define CUSTOM_MGBA_ITEM_ROW_FLAG_EQUIPPED    (1u << 3) /* Currently equipped on target mon / override */
#define CUSTOM_MGBA_ITEM_ROW_FLAG_NON_ITEM    (1u << 4) /* Non-item shop entry (rental/pass; id=shopId) */
#define CUSTOM_MGBA_ITEM_ROW_FLAG_FREE        (1u << 5) /* Effective cost == 0 (free flag / sandbox) */

/* Header uiFlags bitmasks in CustomMgbaItemUiPacket.uiFlags */
#define CUSTOM_MGBA_ITEM_UI_FLAG_STANDALONE       (1u << 0)
#define CUSTOM_MGBA_ITEM_UI_FLAG_RETURN_TO_PICKER (1u << 1)
#define CUSTOM_MGBA_ITEM_UI_FLAG_SANDBOX          (1u << 2)
#define CUSTOM_MGBA_ITEM_UI_FLAG_ITEM_FREE        (1u << 3)
#define CUSTOM_MGBA_ITEM_UI_FLAG_DETAIL_OPEN      (1u << 4)
#define CUSTOM_MGBA_ITEM_UI_FLAG_CONFIRM_OPEN     (1u << 5)
#define CUSTOM_MGBA_ITEM_UI_FLAG_CONFIRM_YES      (1u << 6)
#define CUSTOM_MGBA_ITEM_UI_FLAG_DRAFT_DIRTY      (1u << 7)

struct CustomMgbaItemUiRow
{
    /*0x00*/ u16 itemOrShopId; /* enum Item ID, or non-item shopId [0..3] when NON_ITEM */
    /*0x02*/ u16 costBp;       /* Effective BP price (0 when free or already owned) */
    /*0x04*/ u8  rankTier;     /* enum CustomItemRankTier (0..6) */
    /*0x05*/ u8  gate;         /* enum CustomColosseumShopGate (0..4) */
    /*0x06*/ u8  category;     /* 0=GENERAL, 1=BERRY, 2=MEGA, 3=Z, 4=LEGEND, 5=SPECIAL */
    /*0x07*/ u8  flags;        /* CUSTOM_MGBA_ITEM_ROW_FLAG_* */
};

struct CustomMgbaItemUiPacket
{
    /*0x000*/ u32 magic;               /* CUSTOM_MGBA_EXT_ITEM_UI_MAGIC ("HPTM") */
    /*0x004*/ u16 version;             /* CUSTOM_MGBA_EXT_ABI_VERSION (1) */
    /*0x006*/ u16 screenId;            /* CUSTOM_MGBA_CMD_ITEM_UI_V1 (0x0017) */
    /*0x008*/ u32 sequence;            /* Monotonic update counter */
    /*0x00C*/ u8  mode;                /* CUSTOM_MGBA_ITEM_UI_MODE_* (0..2) */
    /*0x00D*/ u8  category;            /* Active category tab index [0..5] */
    /*0x00E*/ u8  filterMode;          /* Active filter cycle index */
    /*0x00F*/ u8  rowCount;            /* Populated entries in rows[0..8] */
    /*0x010*/ u16 cursor;              /* Focused index in filtered list */
    /*0x012*/ u16 scrollOffset;        /* First visible index in filtered list */
    /*0x014*/ u16 totalCount;          /* Total entries in current filtered list */
    /*0x016*/ u16 battlePoints;        /* Current spendable BP */
    /*0x018*/ u16 ownedBattleCount;    /* Owned count across 353 competitive items */
    /*0x01A*/ u16 totalBattleCount;    /* Total competitive battle items (353) */
    /*0x01C*/ u16 targetSpecies;       /* Target Pokemon species in EQUIP/TEAM_OVR, else 0 */
    /*0x01E*/ u16 currentHeldItem;     /* Currently held item or team override, else 0 */
    /*0x020*/ u8  targetLevel;         /* Target Pokemon level */
    /*0x021*/ u8  targetType1;         /* Target Pokemon type 1 */
    /*0x022*/ u8  targetType2;         /* Target Pokemon type 2 */
    /*0x023*/ u8  balanceModeMask;     /* CustomBalance_GetActiveModeMask() */
    /*0x024*/ u8  uiFlags;             /* CUSTOM_MGBA_ITEM_UI_FLAG_* */
    /*0x025*/ u8  clearedBaseCups;     /* Base cups cleared [0..5] */
    /*0x026*/ u8  castleCleared;       /* 1 if Castle Colosseum cleared */
    /*0x027*/ u8  teamIndex;           /* Battle team index [0..5] in TEAM_OVR, else 0xFF */
    /*0x028*/ u16 confirmItemId;       /* Item or non-item shopId in purchase confirmation */
    /*0x02A*/ u16 confirmCostBp;       /* Effective BP cost shown in confirmation modal */
    /*0x02C*/ u8  confirmIsNonItem;    /* 1 if confirming rental/pass, 0 if battle item */
    /*0x02D*/ u8  confirmEquipAfter;   /* 1 if buying in EQUIP/TEAM_OVR also equips immediately */
    /*0x02E*/ u16 editorPendingBp;     /* Pending shared editor draft BP (EQUIP mode) */
    /*0x030*/ struct CustomMgbaItemUiRow rows[CUSTOM_MGBA_ITEM_UI_VISIBLE_ROWS]; /* 72 B */
    /*0x078*/ u8  statusUtf8[96];      /* Transient Japanese feedback or error toast */
    /*0x0D8*/ u8  targetNickUtf8[24];  /* Optional target Pokemon custom nickname */
    /*0x0F0*/ u8  sortMode;            /* 0=分類順(effect group), 1=ID順, 2=ランク順 */
    /*0x0F1*/ u8  sortFilterOpen;      /* 1 when unified [Y] Filter/Sort modal is active */
    /*0x0F2*/ u8  sortFilterCursor;    /* Active row [0..3] in [Y] Filter/Sort modal */
    /*0x0F3*/ u8  rowSubGroups[CUSTOM_MGBA_ITEM_UI_VISIBLE_ROWS]; /* enum CustomBattleItemSubGroup per row */
    /*0x0FC*/ u8  reserved[212];       /* Zero-filled to 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaItemUiRow) == 8, CustomMgbaItemUiRowAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaItemUiPacket) == 464, CustomMgbaItemUiPacketAbiSize);
STATIC_ASSERT(offsetof(struct CustomMgbaItemUiPacket, rows) == 0x030, CustomMgbaItemUiRowsOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaItemUiPacket, statusUtf8) == 0x078, CustomMgbaItemUiStatusOffset);
STATIC_ASSERT(offsetof(struct CustomMgbaItemUiPacket, sortMode) == 0x0F0, CustomMgbaItemUiSortModeOffset);

/*
 * Copies a populated 464-byte HPTM packet into the shared modal EWRAM union,
 * stamps header invariants, increments sequence, and rings
 * CUSTOM_MGBA_CMD_ITEM_UI_V1. No-op if pkt is NULL.
 */
void CustomMgbaExt_PublishItemUi(const struct CustomMgbaItemUiPacket *pkt);

/*
 * Returns a read-only pointer to the most recently published HPTM buffer.
 */
const struct CustomMgbaItemUiPacket *CustomMgbaExt_GetLastItemUiPacket(void);

#endif // CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_MGBA_EXT_H
