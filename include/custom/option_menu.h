#ifndef GUARD_CUSTOM_OPTION_MENU_H
#define GUARD_CUSTOM_OPTION_MENU_H

#include "global.h"
#if CUSTOM_MGBA_EXT
#include "custom/mgba_ext.h"
#endif

/*
 * Vertically scrollable, data-driven Option Menu for Poketopia.
 *
 * Design goals:
 * - Decouples option declarations from fixed GBA screen coordinates so future
 *   settings (databox styles, field-state HUD toggles, button shortcuts) can be
 *   appended to the registry table without rewriting layout or scroll math.
 * - Exposes vanilla SaveBlock2 options (including native OPTIONS_TEXT_SPEED_INSTANT)
 *   alongside Poketopia UI, competitive rule, and boost/assist toggles in a
 *   scrolling viewport with 5 category tabs (GAME / UI / RULE / BOOST / ALL),
 *   scrollbar, and description bar.
 * - Keeps pure scroll, choice-cycling, and draft load/commit helpers public so
 *   automated tests can verify state transitions without driving GPU registers.
 */

#define CUSTOM_OPTION_VISIBLE_ROWS 6u

enum CustomOptionCategory
{
    CUSTOM_OPTION_CAT_GAME = 0,  /* Vanilla SaveBlock2 core game/audio/display settings */
    CUSTOM_OPTION_CAT_UI,        /* Everyday Poketopia play/UI settings */
    CUSTOM_OPTION_CAT_RULE,      /* Competitive battle & balance rule settings */
    CUSTOM_OPTION_CAT_BOOST,     /* Economy freebies, sandbox unlocks, assists & convenience boosts */
    CUSTOM_OPTION_CAT_ALL,       /* All settings grouped by category + SAVE & EXIT */
    CUSTOM_OPTION_CAT_COUNT,
};

enum CustomOptionId
{
    CUSTOM_OPT_TEXT_SPEED = 0,
    CUSTOM_OPT_BATTLE_SCENE,
    CUSTOM_OPT_SOUND,
    CUSTOM_OPT_BUTTON_MODE,
    CUSTOM_OPT_FRAME_TYPE,
    CUSTOM_OPT_TEAM_PREVIEW,
    CUSTOM_OPT_AFTERCARE_HEAL,
    CUSTOM_OPT_NO_ENCOUNTER,
    CUSTOM_OPT_INFINITE_ITEMS,
    CUSTOM_OPT_EV_MODE,
    CUSTOM_OPT_IV_FIXED,
    CUSTOM_OPT_LEVEL_FIXED,
    CUSTOM_OPT_COLOSSEUM_SANDBOX,
    CUSTOM_OPT_HOME_FULL_MENU,
    CUSTOM_OPT_BATTLE_BAG,
    CUSTOM_OPT_AFFECTION_ASSIST,
    CUSTOM_OPT_SHIFT_ASSIST,
    CUSTOM_OPT_SURRENDER_MODE,
    CUSTOM_OPT_SCOUT_FREE,
    CUSTOM_OPT_MOVE_EDIT_FREE,
    CUSTOM_OPT_STATE_EDIT_FREE,
    CUSTOM_OPT_ITEM_PACK_FREE,
    CUSTOM_OPT_CHAMPIONS_MODE,
    CUSTOM_OPT_BALANCE_STATS_TYPES,
    CUSTOM_OPT_BALANCE_ABILITIES,
    CUSTOM_OPT_BALANCE_ITEMS,
    CUSTOM_OPT_BALANCE_MOVES,
    CUSTOM_OPT_BONUS_MOVES,
    CUSTOM_OPT_PASSIVE_ABILITY,
    CUSTOM_OPT_PASSIVE_ALL_UNLOCKED,
    CUSTOM_OPT_BATTLE_TIMER,
    CUSTOM_OPT_AUTOSAVE,
    CUSTOM_OPT_PREVIEW_TIMER,
    CUSTOM_OPT_PREVIEW_TIMER_PAUSE,
    CUSTOM_OPT_BATTLE_TIMER_EXPIRY,
    CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO,
    CUSTOM_OPT_CLOSE,
    CUSTOM_OPT_COUNT,
};

/*
 * Mutable working copy of all Option Menu values edited during a single menu
 * session. Kept intact across category tab switches and written back atomically
 * on save/exit.
 */
struct CustomOptionDraft
{
    u8 textSpeed;               /* OPTIONS_TEXT_SPEED_SLOW..OPTIONS_TEXT_SPEED_INSTANT (0..3) */
    u8 battleSceneOff;          /* 0 = ON, 1 = OFF */
    u8 sound;                   /* OPTIONS_SOUND_MONO / STEREO (0..1) */
    u8 buttonMode;              /* OPTIONS_BUTTON_MODE_NORMAL / LR / L_EQUALS_A (0..2) */
    u8 windowFrameType;         /* 0..WINDOW_FRAMES_COUNT - 1 */
    bool8 teamPreviewEnabled;   /* TRUE = auto pre-battle HPT1 Team Preview ON */
    bool8 trainerAftercare;     /* TRUE = auto party heal after trainer victories ON */
    bool8 noEncounter;          /* TRUE = step-only wild encounter suppression ON */
    u8 ownedItemsMode;          /* enum CustomOwnedItemsMode (OFF=0 / ON=1) */
    u8 evMode;                  /* enum CustomEvMode (CHAMPIONS=0 / VANILLA=1) */
    bool8 ivFixed;              /* TRUE = IV 31 lock ON (bit 9 clear), FALSE = 0..31 unlocked */
    bool8 levelFixed;           /* TRUE = Lv50 lock ON (bit 10 clear), FALSE = 1..100 unlocked */
    bool8 colosseumSandbox;     /* TRUE = Colosseum all cups/ranks/rentals unlocked (bit 11 set) */
    bool8 homeFullMenu;         /* TRUE = Unlock all 10 Home Hub items immediately (bit 22 set) */
    bool8 battleBagEnabled;     /* FALSE = Battle Mode (Bag OFF default, bit 12 clear), TRUE = Normal Mode */
    bool8 affectionAssist;      /* FALSE = OFF (default, bit 15 clear), TRUE = ON (assist mode) */
    bool8 shiftAssist;          /* FALSE = OFF (default SET, bit 23 clear), TRUE = ON (Singles switch prompt assist) */
    u8 surrenderMode;           /* enum CustomSurrenderMode (0=DIALOG, 1=HOLD, 2=HOLD+DIALOG, bits 13..14) */
    bool8 scoutFree;            /* TRUE = Gacha & Direct Scout cost 0 Yen (bit 16) */
    bool8 moveEditFree;         /* TRUE = HPT4 Move Editor changes cost 0 BP (bit 17) */
    bool8 stateEditFree;        /* TRUE = HPT3 Status Editor changes cost 0 BP (bit 18) */
    bool8 itemPackFree;         /* TRUE = Colosseum BP Item Packs cost 0 BP (bit 19) */
    bool8 championsMode;        /* TRUE = Champions fixed PP & move data ON (bit 31 clear) */
    bool8 balanceStatsTypes;    /* TRUE = Poketopia species base stat & type overrides ON (bit 24) */
    bool8 balanceAbilities;     /* TRUE = Poketopia species ability overrides ON (bit 25) */
    bool8 balanceItems;         /* TRUE = Poketopia held item overrides ON (bit 26) */
    bool8 balanceMoves;         /* TRUE = Poketopia move overrides ON (bit 27) */
    bool8 bonusMoves;           /* TRUE = 4 extra bonus egg moves per species ON (bit 28) */
    bool8 passiveAbility;       /* TRUE = 2nd species passive ability ON (bit 29) */
    bool8 passiveAllUnlocked;   /* TRUE = Unlock all species passives immediately (bit 32) */
    bool8 battleTimerEnabled;      /* TRUE = 60s/turn & 15m total battle timer ON (bit 33 clear) */
    bool8 battleTimerTod;          /* FALSE = 15m expiry Draw/Rematch (bit 37 clear), TRUE = TOD judgment */
    bool8 autosaveEnabled;         /* TRUE = Auto-Save ON for Colosseum/Training/Scout (bit 34 clear) */
    bool8 previewTimerEnabled;     /* TRUE = 120s Team Preview timer ON (bit 35 clear) */
    bool8 previewTimerPauseAllowed;/* TRUE = Team Preview timer pause allowed with hidden screen (bit 36 clear) */
    bool8 scoutIncludePreEvo;      /* FALSE = final-stage + exceptions only (bit 38 clear), TRUE = include all pre-evos */
};

/*
 * Static descriptor for one row in the Option Menu registry.
 * choiceCount == 0 marks an action row (e.g. SAVE & EXIT) rather than a value selector.
 */
struct CustomOptionEntry
{
    enum CustomOptionId id;
    enum CustomOptionCategory category; /* CUSTOM_OPTION_CAT_ALL means shown in every tab */
    const u8 *label;
    const u8 *description;
    u8 choiceCount;
};

/*
 * MainCallback2 entry point delegated from CB2_InitOptionMenu() when
 * CUSTOM_OPTION_MENU is TRUE.
 *
 * Preconditions:
 *   gMain.savedCallback has been set by the caller (Main Menu or Start Menu).
 * Postconditions:
 *   Initializes BGs, windows, palettes, and option draft state, then transitions
 *   to the interactive scrolling Option Menu loop and restores gMain.savedCallback
 *   upon exit.
 */
void CustomOptionMenu_Init(void);

/*
 * Returns the number of entries visible under the requested category tab,
 * always including the trailing CUSTOM_OPT_CLOSE action row.
 * Returns 0 if category >= CUSTOM_OPTION_CAT_COUNT.
 */
u8 CustomOptionMenu_GetVisibleCount(enum CustomOptionCategory category);

/*
 * Returns the registry entry at zero-based position `index` within `category`.
 * Returns NULL when category is invalid or index >= CustomOptionMenu_GetVisibleCount(category).
 */
const struct CustomOptionEntry *CustomOptionMenu_GetEntryAt(enum CustomOptionCategory category, u8 index);

/*
 * Advances a vertical list cursor by `delta` (-1 or +1) with wrap-around at both
 * ends and keeps `scrollOffset` clamped so the cursor stays inside `visibleRows`.
 *
 * Preconditions:
 *   cursor and scrollOffset are non-NULL.
 * Behavior:
 *   No-op when itemCount == 0, visibleRows == 0, or delta == 0.
 *   When itemCount <= visibleRows, scrollOffset is always normalized to 0.
 */
void CustomOptionMenu_MoveCursor(s16 *cursor, s16 *scrollOffset, u8 itemCount, u8 visibleRows, s8 delta);

/*
 * Steps an option choice value in [0, choiceCount - 1] by `delta` with wrap-around.
 * Returns 0 when choiceCount <= 1.
 */
u8 CustomOptionMenu_StepChoice(u8 current, u8 choiceCount, s8 delta);

/*
 * Populates `draft` from live SaveBlock2, SaveBlock1 flags, and CustomSaveData.
 *
 * Behavior:
 *   If CustomSave_IsValid() is FALSE (e.g. cold boot before New Game), calls
 *   CustomSave_InitDefaults() first so custom flags are always read cleanly.
 *   Clamps any out-of-range persisted bitfields into valid menu ranges.
 *   No-op if draft is NULL.
 */
void CustomOptionMenu_LoadDraft(struct CustomOptionDraft *draft);

/*
 * Persists all values in `draft` back into SaveBlock2, SaveBlock1 flags, and
 * CustomSaveData, and applies immediate audio stereo state via SetPokemonCryStereo().
 *
 * Preconditions:
 *   draft is non-NULL; out-of-range fields are clamped before writing.
 */
void CustomOptionMenu_CommitDraft(const struct CustomOptionDraft *draft);

/*
 * Reads the UI choice index [0, choiceCount - 1] for `id` from `draft`.
 * For ON/OFF toggles, choice 0 is always ON and choice 1 is always OFF so
 * left/right direction stays uniform across every boolean option.
 * Returns 0 when draft is NULL or id is an action/unknown entry.
 */
u8 CustomOptionMenu_GetDraftChoice(const struct CustomOptionDraft *draft, enum CustomOptionId id);

/*
 * Writes a UI choice index [0, choiceCount - 1] for `id` into `draft`.
 * No-op when draft is NULL or id has no editable value.
 */
void CustomOptionMenu_SetDraftChoice(struct CustomOptionDraft *draft, enum CustomOptionId id, u8 choice);

#if CUSTOM_MGBA_EXT
/*
 * Populates a 464-byte HPTH v1 packet from the active category tab, cursor,
 * scroll offset, and working option draft for the 720x480 HD Option Menu.
 *
 * Preconditions:
 *   outPkt and draft are non-NULL; out-of-range category/cursor/scroll values
 *   are clamped safely inside the active category bounds.
 */
void CustomOptionMenu_BuildHdPacket(struct CustomMgbaOptionPacket *outPkt,
                                    enum CustomOptionCategory category,
                                    s16 cursor,
                                    s16 scrollOffset,
                                    const struct CustomOptionDraft *draft,
                                    bool32 dirty);
#endif

#endif // GUARD_CUSTOM_OPTION_MENU_H
