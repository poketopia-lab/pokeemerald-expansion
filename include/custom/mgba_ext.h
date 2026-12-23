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
#define CUSTOM_MGBA_EXT_STATUS_PKT_MAGIC  0x33545048u /* "HPT3" */
#define CUSTOM_MGBA_EXT_MOVE_PKT_MAGIC    0x34545048u /* "HPT4" */
#define CUSTOM_MGBA_EXT_ABI_VERSION       1u

#define CUSTOM_MGBA_CMD_HIDE              0x0000u
#define CUSTOM_MGBA_CMD_TEAM_PREVIEW_V4   0x0001u
#define CUSTOM_MGBA_CMD_TEAM_EDITOR_V1    0x0002u
#define CUSTOM_MGBA_CMD_STATUS_EDITOR_V1  0x0003u
#define CUSTOM_MGBA_CMD_MOVE_EDITOR_V1    0x0004u

#define CUSTOM_MGBA_EDITOR_BOX_SLOTS      30u
#define CUSTOM_MGBA_EDITOR_ITEM_VISIBLE   10u
#define CUSTOM_MGBA_MOVE_VISIBLE          10u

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
    /*0x090*/ u8 reserved[320];        /* Explicit zero-filled padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaStatusEditorPacket) == 464, CustomMgbaStatusEditorPacketAbiSize);

/*
 * Active focus pane inside the 720x480 HD Move Editor (HPT4 v1).
 */
enum CustomMgbaMovePane
{
    CUSTOM_MGBA_MOVE_PANE_SLOTS = 0,      /* Left pane: Pokemon's 4 active move slots */
    CUSTOM_MGBA_MOVE_PANE_CANDIDATES = 1, /* Right pane: Scrollable all-gen learnable list */
};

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
    u8 flags;      /* Reserved for future display flags (0) */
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
    /*0x114*/ u8 reserved[188];        /* Explicit zero-filled padding to exact 464 B */
};

STATIC_ASSERT(sizeof(struct CustomMgbaMoveSlotView) == 12, CustomMgbaMoveSlotViewAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaMoveCandidateView) == 12, CustomMgbaMoveCandidateViewAbiSize);
STATIC_ASSERT(sizeof(struct CustomMgbaMoveEditorPacket) == 464, CustomMgbaMoveEditorPacketAbiSize);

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

#endif // CUSTOM_MGBA_EXT

#endif // GUARD_CUSTOM_MGBA_EXT_H
