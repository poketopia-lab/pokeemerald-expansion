#ifndef GUARD_CUSTOM_MGBA_EXT_H
#define GUARD_CUSTOM_MGBA_EXT_H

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

#define CUSTOM_MGBA_EXT_PROBE_MAGIC       0x5054u /* 'P','T' written by ROM */
#define CUSTOM_MGBA_EXT_ACK_MAGIC         0x4844u /* 'H','D' returned by modified mGBA */
#define CUSTOM_MGBA_EXT_PKT_MAGIC         0x31545048u /* "HPT1" */
#define CUSTOM_MGBA_EXT_EDITOR_PKT_MAGIC  0x32545048u /* "HPT2" */
#define CUSTOM_MGBA_EXT_ABI_VERSION       1u

#define CUSTOM_MGBA_CMD_HIDE              0x0000u
#define CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4   0x0001u
#define CUSTOM_MGBA_CMD_TEAM_EDITOR_V1    0x0002u

#define CUSTOM_MGBA_EDITOR_BOX_SLOTS      30u
#define CUSTOM_MGBA_EDITOR_ITEM_VISIBLE   10u

/* Virtual button bitmasks exposed at REG_CUSTOM_MGBA_EXT_VKEYS (0x04FFF808). */
#define CUSTOM_MGBA_VKEY_X                (1u << 0)
#define CUSTOM_MGBA_VKEY_Y                (1u << 1)
#define CUSTOM_MGBA_VKEY_ZL               (1u << 2)
#define CUSTOM_MGBA_VKEY_ZR               (1u << 3)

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
    u8 typeDisplayPolicy; /* enum TypeDisplayPolicy */
    u8 selectionOrder;    /* 0 = unselected, 1..4 = selected slot */
    u16 stats[6];         /* HP, Atk, Def, SpA, SpD, Spe */
};

struct CustomMgbaExtPacket
{
    u32 magic;            /* CUSTOM_MGBA_EXT_PKT_MAGIC ("HPT1") */
    u16 version;          /* CUSTOM_MGBA_EXT_ABI_VERSION */
    u16 screenId;         /* CUSTOM_MGBA_CMD_* */
    u32 sequence;         /* Monotonic update counter */
    u8 focusSide;         /* 0 = player, 1 = opponent */
    u8 focusSlot;         /* 0..5 */
    u8 detailTab;         /* enum CustomMgbaDetailTab */
    u8 pickCount;         /* 4 for 6->4 doubles, 3 for 6->3 singles */
    u8 titleUtf8[64];     /* NUL-terminated UTF-8 title string for host renderer */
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
    u8 boxNameUtf8[16];
    u8 statusUtf8[48];
    struct CustomMgbaEditorTeamSlot teamSlots[6];
    struct CustomMgbaEditorBoxCell boxCells[CUSTOM_MGBA_EDITOR_BOX_SLOTS];
    struct CustomMgbaPreviewMon focusedMon;
};

STATIC_ASSERT(sizeof(struct CustomMgbaEditorTeamSlot) == 12, CustomMgbaEditorTeamSlotAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaEditorBoxCell) == 8, CustomMgbaEditorBoxCellAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaTeamEditorPacket) == 464, CustomMgbaTeamEditorPacketAbiSize);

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

#endif // CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_MGBA_EXT_H
