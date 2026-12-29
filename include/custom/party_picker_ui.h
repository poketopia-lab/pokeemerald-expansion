#ifndef GUARD_CUSTOM_PARTY_PICKER_UI_H
#define GUARD_CUSTOM_PARTY_PICKER_UI_H

#include "global.h"
#include "custom/colosseum.h"
#include "custom/mgba_ext.h"

/*
 * 720x480 HD Colosseum Party Picker sub-overlay (HPTJ v1, command 0x0013).
 *
 * Design notes:
 * - Presents Party, Battle Teams 1..6, and Rentals #1..#8 in a single 3-tab
 *   picker with permanent role-difference banners, 6-mon mini icons per row,
 *   ROM-authoritative rental concepts, inline HPTI inspection ([X]), and
 *   round-trip edit/shop shortcuts ([Y]).
 * - Pure state machine (Init / StepInput / BuildPacket / Publish / Materialize)
 *   driven as a zero-fade child mode inside CustomColosseumUi and testable
 *   headlessly without tasks or GPU state.
 */

#define CUSTOM_PARTY_PICKER_VIOLATION_INELIGIBLE_RENTAL 0xFDu
#define CUSTOM_PARTY_PICKER_VIOLATION_LOCKED_RENTAL     0xFEu
#define CUSTOM_PARTY_PICKER_SHOP_NONE                   0xFFu

/*
 * High-level action returned by CustomPartyPickerUi_StepInput() to its host
 * controller (CustomColosseumUi).
 */
enum CustomPartyPickerAction
{
    CUSTOM_PARTY_PICKER_ACTION_STAY = 0,
    CUSTOM_PARTY_PICKER_ACTION_CANCEL,
    CUSTOM_PARTY_PICKER_ACTION_CONFIRM,
    CUSTOM_PARTY_PICKER_ACTION_INSPECT,
    CUSTOM_PARTY_PICKER_ACTION_JUMP_BOX,
    CUSTOM_PARTY_PICKER_ACTION_JUMP_TEAM_EDITOR,
    CUSTOM_PARTY_PICKER_ACTION_JUMP_SHOP,
};

struct CustomPartyPickerState
{
    bool8 active;
    bool8 fromHomeHub;
    bool8 dirty;
    bool8 faqOpen;
    bool8 faqFirstTime;
    u8 cupId;
    u8 format;
    u8 category;          /* enum CustomColosseumEntrySource (0=Party, 1=BT, 2=Rental) */
    u8 listCursor;        /* 0 (Party), 0..5 (BT), or 0..7 (Rental) */
    u8 lastTeamCursor;    /* Preserved BT row across category switches */
    u8 lastRentalCursor;  /* Preserved Rental row across category switches */
    u8 activeSource;      /* Currently equipped entrySource in HPT7 */
    u8 activeIndex;       /* Currently equipped entryIndex in HPT7 */
    u8 shopJumpCursor;    /* Matching BP Shop index when JUMP_SHOP is returned */
    u8 focusedValid;      /* 1 = focused entry passes cupId/format rules */
    u8 focusedViolation;  /* enum CustomBattleRuleViolation or 0xFD/0xFE */
    u8 focusedMonCount;   /* 0..6 */
    u8 focusedItemCount;  /* 0..6 */
    u8 cachedTeamValidMask;                    /* Bit t == 1 if BT t passes current cup rules */
    u8 cachedTeamViol[CUSTOM_BATTLE_TEAM_COUNT]; /* Cached violation code per BT [0..5] */
    u8 statusUtf8[64];
};

#if CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

/*
 * Initializes the Party Picker state for (cupId, format), focusing the player's
 * currently equipped (activeSource, activeIndex). Forces category = Rental on
 * rentalOnly cups such as Factory Colosseum.
 *
 * Params:
 *   cupId        - Target Colosseum cup [0..CUSTOM_COLOSSEUM_COUNT-1].
 *   format       - Target battle format (Singles / Doubles).
 *   activeSource - Currently equipped entry source in HPT7.
 *   activeIndex  - Currently equipped team/rental index in HPT7.
 *   fromHomeHub  - TRUE when HPT7 runs inside CB2_PoketopiaHome (enables [Y] edit jumps).
 * Preconditions:
 *   SaveBlock3, gPokemonStoragePtr, and player party are initialized.
 * Postconditions:
 *   State is active, focused validity is evaluated, and dirty == TRUE.
 */
void CustomPartyPickerUi_Init(
    enum CustomColosseumId cupId,
    enum CustomColosseumFormat format,
    enum CustomColosseumEntrySource activeSource,
    u8 activeIndex,
    bool32 fromHomeHub);

/*
 * Re-activates the Party Picker on the previously focused entry after returning
 * from a BP Exchange jump ([Y] on a locked rental), refreshing unlock status
 * and rule validity so a newly purchased rental can be confirmed immediately.
 *
 * Preconditions:
 *   CustomPartyPickerUi_Init() was previously called in this HPT7 session.
 * Postconditions:
 *   State is active again on the same category/cursor, focusedValid/shopJumpCursor
 *   reflect live SaveBlock3 unlocks, and dirty == TRUE.
 */
void CustomPartyPickerUi_ResumeFromShop(void);

/*
 * Advances the Party Picker state machine by one frame of newly pressed GBA
 * keys and virtual buttons.
 *
 * Params:
 *   gbaNewKeys - Newly pressed GBA key bitmask (gMain.newKeys).
 *   newVkeys   - Rising-edge modified-mGBA virtual button mask (X/Y/ZL/ZR).
 * Returns:
 *   CUSTOM_PARTY_PICKER_ACTION_* telling the host whether to stay, cancel,
 *   apply the confirmed entry, open inline HPTI inspect, or jump to HPTD /
 *   HPT2 / HPT7 BP Shop.
 * Preconditions:
 *   CustomPartyPickerUi_Init() was called.
 * Postconditions:
 *   On CANCEL or CONFIRM, state.active becomes FALSE; on INSPECT, state stays
 *   active so HPTI returns directly to the same row.
 */
enum CustomPartyPickerAction CustomPartyPickerUi_StepInput(u16 gbaNewKeys, u16 newVkeys);

/*
 * Serializes the active Party Picker state, all candidate rows of the current
 * category tab (up to 8 x 6-mon mini icons), and detailed 6-mon metadata of the
 * focused entry into a 464-byte HPTJ v1 packet.
 *
 * Params:
 *   outPkt - Destination 464-byte packet buffer (no-op if NULL).
 * Preconditions:
 *   CustomPartyPickerUi_Init() was called.
 * Postconditions:
 *   outPkt contains NUL-terminated UTF-8 strings and valid ABI headers.
 */
void CustomPartyPickerUi_BuildPacket(struct CustomMgbaPartyPickerPacket *outPkt);

/*
 * Builds and commits the current 464-byte HPTJ v1 packet to modified mGBA.
 */
void CustomPartyPickerUi_Publish(void);

/*
 * Materializes non-mutating Lv50 copies of the currently focused entry into
 * outParty[0..maxCount-1] for inline HPTI Summary inspection.
 *
 * Params:
 *   outParty - Destination array of at least maxCount struct Pokemon.
 *   maxCount - Maximum number of entries to write (clamped to PARTY_SIZE).
 * Returns:
 *   Number of valid Pokemon written [0..PARTY_SIZE]; 0 if outParty is NULL,
 *   maxCount == 0, or the focused entry is empty.
 * Preconditions:
 *   CustomPartyPickerUi_Init() was called.
 * Postconditions:
 *   Real player hand party and PC Box storage are never modified.
 */
u8 CustomPartyPickerUi_MaterializeFocusedParty(struct Pokemon *outParty, u8 maxCount);

/*
 * Materializes non-mutating Lv50 copies of an arbitrary (cupId, format, source,
 * index) entry into outParty[0..maxCount-1]. Shared helper for HPT7 direct [X]
 * summary inspection and HPTJ picker inspection.
 *
 * Returns:
 *   Number of valid Pokemon written [0..PARTY_SIZE]; 0 on invalid arguments or empty entry.
 */
u8 CustomPartyPickerUi_MaterializeEntry(
    enum CustomColosseumId cupId,
    enum CustomColosseumFormat format,
    enum CustomColosseumEntrySource source,
    u8 index,
    struct Pokemon *outParty,
    u8 maxCount);

/*
 * Reads the currently focused selection tuple and optional BP Shop jump index.
 * Any output pointer may be NULL.
 */
void CustomPartyPickerUi_GetSelection(u8 *outSource, u8 *outIndex, u8 *outShopCursor);

/*
 * Returns a read-only pointer to the EWRAM Party Picker state for host
 * inspection and deterministic unit tests.
 */
const struct CustomPartyPickerState *CustomPartyPickerUi_GetState(void);

#endif // CUSTOM_MGBA_EXT && CUSTOM_COLOSSEUM

#endif // GUARD_CUSTOM_PARTY_PICKER_UI_H
