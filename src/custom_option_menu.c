#include "global.h"
#include "bg.h"
#include "gpu_regs.h"
#include "international_string_util.h"
#include "main.h"
#include "menu.h"
#include "palette.h"
#include "scanline_effect.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "task.h"
#include "text.h"
#include "text_window.h"
#include "window.h"
#include "constants/rgb.h"
#include "constants/songs.h"
#include "gba/m4a_internal.h"
#include "custom/balance.h"
#include "custom/battle_rules.h"
#include "custom/battle_ui.h"
#include "custom/economy.h"
#include "custom/field_qol.h"
#include "custom/option_menu.h"
#include "custom/passive.h"
#include "custom/save_data.h"
#include "custom/state_editor.h"
#include "custom/team_preview.h"

/*
 * Layout geometry (240x160 = 30x20 tiles, 0 VRAM overlap):
 *   Row 0..1  (16px): WIN_HEADER  (BG1, charBase 1, pal 2) — title, category tabs, item counter
 *   Row 2     (8px):  Top border of options frame (BG1, pal 7, live-previewed)
 *   Row 3..14 (96px): WIN_OPTIONS (BG0, charBase 0, pal 1) — 6 visible rows x 16px + scrollbar
 *   Row 15    (8px):  Bottom border of options frame (BG1, pal 7)
 *   Row 16    (8px):  Top border of description frame (BG1, pal 7)
 *   Row 17..18(16px): WIN_DESC    (BG1, charBase 1, pal 1) — focused option description
 *   Row 19    (8px):  Bottom border of description frame (BG1, pal 7)
 *
 * Hardware WIN0 highlight:
 *   WIN0 covers only the active row inside WIN_OPTIONS without CLR blending,
 *   while BLDCNT darkens BG0 outside WIN0. BG1 (header, frames, description)
 *   remains at full brightness.
 */

enum
{
    WIN_HEADER = 0,
    WIN_OPTIONS,
    WIN_DESC,
};

#define FRAME_TILE_BASE   0x1A2
#define TILE_TOP_CORNER_L (FRAME_TILE_BASE + 0)
#define TILE_TOP_EDGE     (FRAME_TILE_BASE + 1)
#define TILE_TOP_CORNER_R (FRAME_TILE_BASE + 2)
#define TILE_LEFT_EDGE    (FRAME_TILE_BASE + 3)
#define TILE_RIGHT_EDGE   (FRAME_TILE_BASE + 5)
#define TILE_BOT_CORNER_L (FRAME_TILE_BASE + 6)
#define TILE_BOT_EDGE     (FRAME_TILE_BASE + 7)
#define TILE_BOT_CORNER_R (FRAME_TILE_BASE + 8)

#define ROW_HEIGHT_PX         16
#define OPTIONS_TOP_PX        24
#define LABEL_X               8
#define CHOICE_LEFT_X         106
#define CHOICE_RIGHT_EDGE_X   194
#define CAROUSEL_LEFT_ARROW_X 104
#define CAROUSEL_RIGHT_ARROW_X 189
#define CAROUSEL_TEXT_LEFT_X  112
#define CAROUSEL_TEXT_WIDTH   76
#define SCROLLBAR_X           201

/* Palette indices for sCustomOptionText_Pal (BG_PLTT_ID(1)) */
#define OPT_COL_BG           1
#define OPT_COL_INK          2
#define OPT_COL_SHADOW       3
#define OPT_COL_ACTIVE       4
#define OPT_COL_ACTIVE_SHAD  5
#define OPT_COL_MUTED        6
#define OPT_COL_MUTED_SHAD   7
#define OPT_COL_TRACK        8
#define OPT_COL_THUMB        9
#define OPT_COL_ACCENT_BAR   10
#define OPT_COL_HINT         11

/* Palette indices for sCustomOptionHeader_Pal (BG_PLTT_ID(2)) */
#define HDR_COL_BG           1
#define HDR_COL_WHITE        2
#define HDR_COL_SHADOW       3
#define HDR_COL_TAB_BG       4
#define HDR_COL_TAB_INK      5
#define HDR_COL_MUTED        6
#define HDR_COL_LINE         7
#define HDR_COL_COUNTER      8

struct CustomOptionMenuState
{
    struct CustomOptionDraft draft;
    enum CustomOptionCategory category;
    s16 cursor;
    s16 scrollOffset;
    u8 itemCount;
    bool8 hdMode;
    bool8 dirty;
};

static EWRAM_DATA struct CustomOptionMenuState sMenuState = {0};

/*
 * Authentic Pokemon Emerald palette derived from summary_screen/tiles.png,
 * party_menu/bg.png, bag/bag.pal, and option_menu_text.pal so the Option Menu
 * matches Overworld, Party, Summary, and Bag screens seamlessly.
 */
static const u16 sCustomOptionBg_Pal[] = { RGB(7, 17, 14) };

static const u16 sCustomOptionText_Pal[16] =
{
    [0]                   = RGB(0, 0, 0),
    [OPT_COL_BG]          = RGB(31, 31, 31),
    [OPT_COL_INK]         = RGB(9, 9, 9),    /* option_menu_text.pal #4A4A4A */
    [OPT_COL_SHADOW]      = RGB(26, 26, 25), /* option_menu_text.pal #D5D5CD */
    [OPT_COL_ACTIVE]      = RGB(31, 6, 3),   /* option_menu_text.pal #FF3118 */
    [OPT_COL_ACTIVE_SHAD] = RGB(31, 17, 16), /* option_menu_text.pal #FF8B83 */
    [OPT_COL_MUTED]       = RGB(15, 18, 16),
    [OPT_COL_MUTED_SHAD]  = RGB(28, 29, 28),
    [OPT_COL_TRACK]       = RGB(26, 28, 27),
    [OPT_COL_THUMB]       = RGB(6, 17, 14),  /* summary_screen #318B73 */
    [OPT_COL_ACCENT_BAR]  = RGB(31, 14, 6),  /* party_menu #FF7331 */
    [OPT_COL_HINT]        = RGB(4, 15, 12),  /* Emerald teal */
};

static const u16 sCustomOptionHeader_Pal[16] =
{
    [0]               = RGB(0, 0, 0),
    [HDR_COL_BG]      = RGB(4, 13, 10),  /* Emerald pine #206A52 */
    [HDR_COL_WHITE]   = RGB(31, 31, 31),
    [HDR_COL_SHADOW]  = RGB(2, 7, 5),
    [HDR_COL_TAB_BG]  = RGB(31, 22, 10), /* option_menu_text #FFB452 */
    [HDR_COL_TAB_INK] = RGB(7, 4, 0),
    [HDR_COL_MUTED]   = RGB(22, 27, 24),
    [HDR_COL_LINE]    = RGB(12, 23, 18), /* summary_screen #62B48B */
    [HDR_COL_COUNTER] = RGB(31, 29, 17), /* summary_screen #FFF6CD */
};

static const u8 sColorLabel[3]       = { OPT_COL_BG, OPT_COL_INK,    OPT_COL_SHADOW };
static const u8 sColorActive[3]      = { OPT_COL_BG, OPT_COL_ACTIVE, OPT_COL_ACTIVE_SHAD };
static const u8 sColorMuted[3]       = { OPT_COL_BG, OPT_COL_MUTED,  OPT_COL_MUTED_SHAD };
static const u8 sColorHint[3]        = { OPT_COL_BG, OPT_COL_HINT,   OPT_COL_SHADOW };

static const u8 sColorHdrTitle[3]    = { TEXT_COLOR_TRANSPARENT, HDR_COL_WHITE,   HDR_COL_SHADOW };
static const u8 sColorHdrTabOn[3]    = { TEXT_COLOR_TRANSPARENT, HDR_COL_TAB_INK, TEXT_COLOR_TRANSPARENT };
static const u8 sColorHdrTabOff[3]   = { TEXT_COLOR_TRANSPARENT, HDR_COL_MUTED,   HDR_COL_SHADOW };
static const u8 sColorHdrCounter[3]  = { TEXT_COLOR_TRANSPARENT, HDR_COL_COUNTER, HDR_COL_SHADOW };

static const struct BgTemplate sCustomOptionBgTemplates[] =
{
    {
        .bg = 1,
        .charBaseIndex = 1,
        .mapBaseIndex = 30,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 0,
        .baseTile = 0,
    },
    {
        .bg = 0,
        .charBaseIndex = 0,
        .mapBaseIndex = 31,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 1,
        .baseTile = 0,
    },
};

static const struct WindowTemplate sCustomOptionWinTemplates[] =
{
    [WIN_HEADER] = {
        .bg = 1,
        .tilemapLeft = 0,
        .tilemapTop = 0,
        .width = 30,
        .height = 2,
        .paletteNum = 2,
        .baseBlock = 1,
    },
    [WIN_OPTIONS] = {
        .bg = 0,
        .tilemapLeft = 2,
        .tilemapTop = 3,
        .width = 26,
        .height = 12,
        .paletteNum = 1,
        .baseBlock = 1,
    },
    [WIN_DESC] = {
        .bg = 1,
        .tilemapLeft = 2,
        .tilemapTop = 17,
        .width = 26,
        .height = 2,
        .paletteNum = 1,
        .baseBlock = 61,
    },
    DUMMY_WIN_TEMPLATE,
};

/* Static strings */
static const u8 sText_HeaderTitle[]     = _("OPTIONS");
static const u8 sText_TabGame[]         = _("GM");
static const u8 sText_TabUi[]           = _("UI");
static const u8 sText_TabRule[]         = _("RL");
static const u8 sText_TabBoost[]        = _("BST");
static const u8 sText_TabAll[]          = _("ALL");
static const u8 sText_HintL[]           = _("L");
static const u8 sText_HintR[]           = _("R");
static const u8 sText_ArrowLeft[]       = _("<");
static const u8 sText_ArrowRight[]      = _(">");
static const u8 sText_CloseHint[]       = _("A/B");
static const u8 sText_FramePrefix[]     = _("TYPE ");
static const u8 sText_OptPassiveAbility[] = _("PASSIVE ABILITY");
static const u8 sText_DescPassiveAbility[] = _("Enable 2nd species passive ability.");
static const u8 sText_OptPassiveAllUnlocked[] = _("PASSIVE UNLOCK");
static const u8 sText_DescPassiveAllUnlocked[] = _("Unlock all species passives immediately.");

static const u8 *const sTextSpeedChoices[4] =
{
    [OPTIONS_TEXT_SPEED_SLOW]    = COMPOUND_STRING("SLOW"),
    [OPTIONS_TEXT_SPEED_MID]     = COMPOUND_STRING("MID"),
    [OPTIONS_TEXT_SPEED_FAST]    = COMPOUND_STRING("FAST"),
    [OPTIONS_TEXT_SPEED_INSTANT] = COMPOUND_STRING("INSTANT"),
};

static const u8 *const sOnOffChoices[2] =
{
    [0] = COMPOUND_STRING("ON"),
    [1] = COMPOUND_STRING("OFF"),
};

static const u8 *const sSoundChoices[2] =
{
    [OPTIONS_SOUND_MONO]   = COMPOUND_STRING("MONO"),
    [OPTIONS_SOUND_STEREO] = COMPOUND_STRING("STEREO"),
};

static const u8 *const sButtonModeChoices[3] =
{
    [OPTIONS_BUTTON_MODE_NORMAL]     = COMPOUND_STRING("NORMAL"),
    [OPTIONS_BUTTON_MODE_LR]         = COMPOUND_STRING("LR"),
    [OPTIONS_BUTTON_MODE_L_EQUALS_A] = COMPOUND_STRING("L=A"),
};

static const u8 *const sEvModeChoices[2] =
{
    [CUSTOM_EV_MODE_CHAMPIONS] = COMPOUND_STRING("CHAMPIONS"),
    [CUSTOM_EV_MODE_VANILLA]   = COMPOUND_STRING("VANILLA"),
};

static const u8 *const sSurrenderModeChoices[CUSTOM_SURRENDER_MODE_COUNT] =
{
    [CUSTOM_SURRENDER_MODE_DIALOG]      = COMPOUND_STRING("DIALOG"),
    [CUSTOM_SURRENDER_MODE_HOLD]        = COMPOUND_STRING("HOLD"),
    [CUSTOM_SURRENDER_MODE_HOLD_DIALOG] = COMPOUND_STRING("HOLD+DLG"),
};

static const u8 *const sTimerExpiryChoices[2] =
{
    [0] = COMPOUND_STRING("DRAW"),
    [1] = COMPOUND_STRING("TOD"),
};

static const u8 *const sCategoryTabNames[CUSTOM_OPTION_CAT_COUNT] =
{
    [CUSTOM_OPTION_CAT_GAME]  = sText_TabGame,
    [CUSTOM_OPTION_CAT_UI]    = sText_TabUi,
    [CUSTOM_OPTION_CAT_RULE]  = sText_TabRule,
    [CUSTOM_OPTION_CAT_BOOST] = sText_TabBoost,
    [CUSTOM_OPTION_CAT_ALL]   = sText_TabAll,
};

/*
 * Extensible option registry ordered cleanly by category:
 *   GAME (5) -> UI (4) -> RULE (8) -> BOOST (15) -> SAVE & EXIT (1).
 * Numeric enum CustomOptionId values stay unchanged so HPTH ABI tables stay stable.
 */
static const struct CustomOptionEntry sOptionEntries[CUSTOM_OPT_COUNT] =
{
    /* --- GAME (5): Vanilla SaveBlock2 core settings --- */
    {
        .id = CUSTOM_OPT_TEXT_SPEED,
        .category = CUSTOM_OPTION_CAT_GAME,
        .label = COMPOUND_STRING("TEXT SPEED"),
        .description = COMPOUND_STRING("Message printing speed (incl. Instant)."),
        .choiceCount = 4,
    },
    {
        .id = CUSTOM_OPT_BATTLE_SCENE,
        .category = CUSTOM_OPTION_CAT_GAME,
        .label = COMPOUND_STRING("BATTLE SCENE"),
        .description = COMPOUND_STRING("Toggle move animations during battles."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_SOUND,
        .category = CUSTOM_OPTION_CAT_GAME,
        .label = COMPOUND_STRING("SOUND"),
        .description = COMPOUND_STRING("Choose mono or stereo audio output."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_BUTTON_MODE,
        .category = CUSTOM_OPTION_CAT_GAME,
        .label = COMPOUND_STRING("BUTTON MODE"),
        .description = COMPOUND_STRING("Set L/R shortcut or L=A button mode."),
        .choiceCount = 3,
    },
    {
        .id = CUSTOM_OPT_FRAME_TYPE,
        .category = CUSTOM_OPTION_CAT_GAME,
        .label = COMPOUND_STRING("FRAME"),
        .description = COMPOUND_STRING("Change dialogue and menu border style."),
        .choiceCount = WINDOW_FRAMES_COUNT,
    },

    /* --- PLAY / UI (4): Everyday Poketopia play & UX settings --- */
    {
        .id = CUSTOM_OPT_TEAM_PREVIEW,
        .category = CUSTOM_OPTION_CAT_UI,
        .label = COMPOUND_STRING("TEAM PREVIEW"),
        .description = COMPOUND_STRING("Show 720x480 Team Preview before battles."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_SURRENDER_MODE,
        .category = CUSTOM_OPTION_CAT_UI,
        .label = COMPOUND_STRING("SURRENDER"),
        .description = COMPOUND_STRING("Top-left button: Dialog, Hold, or Hold+Dlg."),
        .choiceCount = CUSTOM_SURRENDER_MODE_COUNT,
    },
    {
        .id = CUSTOM_OPT_BATTLE_TIMER,
        .category = CUSTOM_OPTION_CAT_UI,
        .label = COMPOUND_STRING("BATTLE TIMER"),
        .description = COMPOUND_STRING("60s/turn & 15m total incl. anims."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_BATTLE_TIMER_EXPIRY,
        .category = CUSTOM_OPTION_CAT_UI,
        .label = COMPOUND_STRING("15M EXPIRY"),
        .description = COMPOUND_STRING("15m timeout: Draw rematch or TOD."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_PREVIEW_TIMER,
        .category = CUSTOM_OPTION_CAT_UI,
        .label = COMPOUND_STRING("PREVIEW TIMER"),
        .description = COMPOUND_STRING("120s Team Preview clock (auto-pick on 0s)."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_PREVIEW_TIMER_PAUSE,
        .category = CUSTOM_OPTION_CAT_UI,
        .label = COMPOUND_STRING("TIMER PAUSE"),
        .description = COMPOUND_STRING("Allow pausing Preview Timer (hides board)."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_AUTOSAVE,
        .category = CUSTOM_OPTION_CAT_UI,
        .label = COMPOUND_STRING("AUTO-SAVE"),
        .description = COMPOUND_STRING("Batched auto-save after Training/Scout & Colosseum."),
        .choiceCount = 2,
    },

    /* --- RULE (8): Competitive format & balance regulation toggles --- */
    {
        .id = CUSTOM_OPT_EV_MODE,
        .category = CUSTOM_OPTION_CAT_RULE,
        .label = COMPOUND_STRING("EV SYSTEM"),
        .description = COMPOUND_STRING("Champions 0-32/66 pts or Vanilla EVs."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_CHAMPIONS_MODE,
        .category = CUSTOM_OPTION_CAT_RULE,
        .label = COMPOUND_STRING("CHAMPIONS MODE"),
        .description = COMPOUND_STRING("Fixed 8/12/16/20 PP & Champions move data."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_BALANCE_STATS_TYPES,
        .category = CUSTOM_OPTION_CAT_RULE,
        .label = COMPOUND_STRING("BAL: POKEMON"),
        .description = COMPOUND_STRING("Toggle species base stat and type balance."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_BALANCE_ABILITIES,
        .category = CUSTOM_OPTION_CAT_RULE,
        .label = COMPOUND_STRING("BAL: ABILITY"),
        .description = COMPOUND_STRING("Toggle species ability balance overrides."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_BALANCE_ITEMS,
        .category = CUSTOM_OPTION_CAT_RULE,
        .label = COMPOUND_STRING("BAL: ITEMS"),
        .description = COMPOUND_STRING("Toggle held item balance overrides."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_BALANCE_MOVES,
        .category = CUSTOM_OPTION_CAT_RULE,
        .label = COMPOUND_STRING("BAL: MOVES"),
        .description = COMPOUND_STRING("Toggle move power/acc/PP/priority balance."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_BONUS_MOVES,
        .category = CUSTOM_OPTION_CAT_RULE,
        .label = COMPOUND_STRING("BONUS MOVES"),
        .description = COMPOUND_STRING("Unlock 4 extra egg moves per species."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_PASSIVE_ABILITY,
        .category = CUSTOM_OPTION_CAT_RULE,
        .label = sText_OptPassiveAbility,
        .description = sText_DescPassiveAbility,
        .choiceCount = 2,
    },

    /* --- BOOST (16): Economy freebies, unlocks, assists & convenience boosts --- */
    {
        .id = CUSTOM_OPT_SCOUT_FREE,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("SCOUT FREE"),
        .description = COMPOUND_STRING("Make Gacha and Direct Scout cost 0 Yen."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_MOVE_EDIT_FREE,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("MOVE EDIT FREE"),
        .description = COMPOUND_STRING("Make Move Editor (HPT4) edits cost 0 BP."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_STATE_EDIT_FREE,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("STAT EDIT FREE"),
        .description = COMPOUND_STRING("Make Status Editor (HPT3) edits cost 0 BP."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_ITEM_PACK_FREE,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("ITEM BP FREE"),
        .description = COMPOUND_STRING("Make Colosseum BP item purchases cost 0 BP."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_COLOSSEUM_SANDBOX,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("SANDBOX UNLOCK"),
        .description = COMPOUND_STRING("Unlock all Colosseum cups, ranks & rentals."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_HOME_FULL_MENU,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("HOME FULL MENU"),
        .description = COMPOUND_STRING("Unlock all 10 Home Hub cards immediately."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_PASSIVE_ALL_UNLOCKED,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = sText_OptPassiveAllUnlocked,
        .description = sText_DescPassiveAllUnlocked,
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("SCOUT PRE-EVO"),
        .description = COMPOUND_STRING("Include non-exception pre-evolutions in Scout."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_INFINITE_ITEMS,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("INFINITE ITEMS"),
        .description = COMPOUND_STRING("Keep unlocked items without consuming."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_IV_FIXED,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("IV 31 LOCK"),
        .description = COMPOUND_STRING("Lock all IVs to 31 or allow 0-31 edits."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_LEVEL_FIXED,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("LV50 LOCK"),
        .description = COMPOUND_STRING("Lock battle level to 50 or allow 1-100."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_AFFECTION_ASSIST,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("AFFECTION"),
        .description = COMPOUND_STRING("Enable affection battle bonuses (assist mode)."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_SHIFT_ASSIST,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("SWITCH ASSIST"),
        .description = COMPOUND_STRING("Ask to switch on foe KO (Singles assist)."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_BATTLE_BAG,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("BATTLE BAG"),
        .description = COMPOUND_STRING("OFF: Battle Mode (2-slot); ON: Normal Mode."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_AFTERCARE_HEAL,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("AFTERCARE"),
        .description = COMPOUND_STRING("Auto-heal party after trainer victories."),
        .choiceCount = 2,
    },
    {
        .id = CUSTOM_OPT_NO_ENCOUNTER,
        .category = CUSTOM_OPTION_CAT_BOOST,
        .label = COMPOUND_STRING("NO ENCOUNTER"),
        .description = COMPOUND_STRING("Disable step-based random wild battles."),
        .choiceCount = 2,
    },

    /* --- Trailing Save & Exit row shown in every tab --- */
    {
        .id = CUSTOM_OPT_CLOSE,
        .category = CUSTOM_OPTION_CAT_ALL,
        .label = COMPOUND_STRING("SAVE & EXIT"),
        .description = COMPOUND_STRING("Save changes and close Options (L/R: Tab)."),
        .choiceCount = 0,
    },
};

/* Forward declarations for UI helpers */
static void MainCB2(void);
static void VBlankCB(void);
static void Task_CustomOptionFadeIn(u8 taskId);
static void Task_CustomOptionProcessInput(u8 taskId);
static void Task_CustomOptionSaveAndExit(u8 taskId);
static void Task_CustomOptionFadeOut(u8 taskId);
static void LoadWindowFrameAssets(u8 frameType);
static void DrawBgWindowFrames(void);
static void HighlightVisibleRow(u8 visibleRow);
static void RedrawHeader(void);
static void RedrawOptionsWindow(void);
static void RedrawDescription(void);
static void RedrawAllWindows(void);

/* --------------------------------------------------------------------------
 * Pure state / registry logic (unit-testable without GPU setup)
 * -------------------------------------------------------------------------- */

static bool32 EntryMatchesCategory(const struct CustomOptionEntry *entry, enum CustomOptionCategory category)
{
    if (category == CUSTOM_OPTION_CAT_ALL)
        return TRUE;

    return entry->category == CUSTOM_OPTION_CAT_ALL || entry->category == category;
}

u8 CustomOptionMenu_GetVisibleCount(enum CustomOptionCategory category)
{
    u8 i;
    u8 count = 0;

    // Reject out-of-range category values cleanly.
    if (category >= CUSTOM_OPTION_CAT_COUNT)
        return 0;

    // Count all registry rows visible under the requested tab.
    for (i = 0; i < ARRAY_COUNT(sOptionEntries); i++)
    {
        if (EntryMatchesCategory(&sOptionEntries[i], category))
            count++;
    }

    return count;
}

const struct CustomOptionEntry *CustomOptionMenu_GetEntryAt(enum CustomOptionCategory category, u8 index)
{
    u8 i;
    u8 seen = 0;

    // Reject out-of-range category values cleanly.
    if (category >= CUSTOM_OPTION_CAT_COUNT)
        return NULL;

    // Walk matching rows until the requested visible index is reached.
    for (i = 0; i < ARRAY_COUNT(sOptionEntries); i++)
    {
        if (!EntryMatchesCategory(&sOptionEntries[i], category))
            continue;
        if (seen == index)
            return &sOptionEntries[i];
        seen++;
    }

    return NULL;
}

void CustomOptionMenu_MoveCursor(s16 *cursor, s16 *scrollOffset, u8 itemCount, u8 visibleRows, s8 delta)
{
    s16 nextCursor;
    s16 nextScroll;
    s16 maxScroll;

    // Guard invalid pointers or degenerate geometry.
    if (cursor == NULL || scrollOffset == NULL || itemCount == 0 || visibleRows == 0)
        return;

    maxScroll = (itemCount > visibleRows) ? (s16)(itemCount - visibleRows) : 0;

    // Clamp pre-existing cursor/scroll even when delta == 0.
    nextCursor = *cursor;
    if (nextCursor < 0)
        nextCursor = 0;
    else if (nextCursor >= itemCount)
        nextCursor = itemCount - 1;

    nextScroll = *scrollOffset;
    if (nextScroll < 0)
        nextScroll = 0;
    else if (nextScroll > maxScroll)
        nextScroll = maxScroll;

    // Apply single-step movement with wrap-around at list boundaries.
    if (delta > 0)
    {
        if (nextCursor + 1 < itemCount)
            nextCursor++;
        else
            nextCursor = 0;
    }
    else if (delta < 0)
    {
        if (nextCursor > 0)
            nextCursor--;
        else
            nextCursor = itemCount - 1;
    }

    // Keep the viewport anchored around the new cursor position.
    if (nextCursor < nextScroll)
        nextScroll = nextCursor;
    else if (nextCursor >= nextScroll + visibleRows)
        nextScroll = nextCursor - visibleRows + 1;

    if (nextScroll < 0)
        nextScroll = 0;
    else if (nextScroll > maxScroll)
        nextScroll = maxScroll;

    *cursor = nextCursor;
    *scrollOffset = nextScroll;
}

u8 CustomOptionMenu_StepChoice(u8 current, u8 choiceCount, s8 delta)
{
    // Action rows or single-value items always clamp to 0.
    if (choiceCount <= 1)
        return 0;

    if (current >= choiceCount)
        current %= choiceCount;

    if (delta > 0)
        return (u8)((current + 1u) % choiceCount);
    if (delta < 0)
        return (u8)((current + choiceCount - 1u) % choiceCount);

    return current;
}

void CustomOptionMenu_LoadDraft(struct CustomOptionDraft *draft)
{
    // Guard against NULL output pointer.
    if (draft == NULL)
        return;

    // Ensure CustomSaveData header/defaults exist on cold boot before reading flags.
    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Read vanilla SaveBlock2 options with defensive clamping.
    draft->textSpeed = (gSaveBlock2Ptr->optionsTextSpeed <= OPTIONS_TEXT_SPEED_INSTANT)
        ? gSaveBlock2Ptr->optionsTextSpeed
        : OPTIONS_TEXT_SPEED_FAST;
    draft->battleSceneOff = (gSaveBlock2Ptr->optionsBattleSceneOff != 0) ? 1u : 0u;
    draft->sound = (gSaveBlock2Ptr->optionsSound != 0)
        ? OPTIONS_SOUND_STEREO
        : OPTIONS_SOUND_MONO;
    draft->buttonMode = (gSaveBlock2Ptr->optionsButtonMode <= OPTIONS_BUTTON_MODE_L_EQUALS_A)
        ? gSaveBlock2Ptr->optionsButtonMode
        : OPTIONS_BUTTON_MODE_NORMAL;
    draft->windowFrameType = (gSaveBlock2Ptr->optionsWindowFrameType < WINDOW_FRAMES_COUNT)
        ? gSaveBlock2Ptr->optionsWindowFrameType
        : 0u;

    // Read Poketopia runtime QoL toggles from their canonical getters.
    draft->teamPreviewEnabled = CustomTeamPreview_IsBattleAutoEnabled() ? TRUE : FALSE;
    draft->trainerAftercare = CustomFieldQoL_IsTrainerAftercareEnabled() ? TRUE : FALSE;
    draft->noEncounter = CustomFieldQoL_IsNoEncounterEnabled() ? TRUE : FALSE;
    draft->ownedItemsMode = (CustomSave_GetOwnedItemsMode() != CUSTOM_OWNED_ITEMS_MODE_OFF)
        ? CUSTOM_OWNED_ITEMS_MODE_ON
        : CUSTOM_OWNED_ITEMS_MODE_OFF;
    draft->evMode = (CustomStateEditor_GetEvMode() == CUSTOM_EV_MODE_VANILLA)
        ? CUSTOM_EV_MODE_VANILLA
        : CUSTOM_EV_MODE_CHAMPIONS;
    draft->ivFixed = CustomStateEditor_IsIvFixedMode() ? TRUE : FALSE;
    draft->levelFixed = CustomStateEditor_IsLevelFixedMode() ? TRUE : FALSE;
    draft->colosseumSandbox = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK) ? TRUE : FALSE;
    draft->homeFullMenu = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_HOME_ALL_UNLOCKED) ? TRUE : FALSE;
    draft->battleBagEnabled = CustomBattleUi_IsBattleBagEnabled() ? TRUE : FALSE;
    draft->affectionAssist = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON) ? TRUE : FALSE;
    draft->shiftAssist = CustomBattleRules_IsShiftAssistEnabled() ? TRUE : FALSE;
    draft->surrenderMode = (u8)CustomBattleUi_GetSurrenderMode();
    draft->scoutFree = CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_SCOUT) ? TRUE : FALSE;
    draft->moveEditFree = CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_MOVE_EDIT) ? TRUE : FALSE;
    draft->stateEditFree = CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_STATE_EDIT) ? TRUE : FALSE;
    draft->itemPackFree = CustomEconomy_GetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK) ? TRUE : FALSE;
#if CUSTOM_BALANCE
    draft->championsMode = CustomBalance_IsChampionsModeActive() ? TRUE : FALSE;
    draft->balanceStatsTypes = CustomBalance_IsStatsTypesActive() ? TRUE : FALSE;
    draft->balanceAbilities = CustomBalance_IsAbilitiesActive() ? TRUE : FALSE;
    draft->balanceItems = CustomBalance_IsItemsActive() ? TRUE : FALSE;
    draft->balanceMoves = CustomBalance_IsMovesActive() ? TRUE : FALSE;
    draft->bonusMoves = CustomBalance_IsBonusMovesActive() ? TRUE : FALSE;
#else
    draft->championsMode = FALSE;
    draft->balanceStatsTypes = FALSE;
    draft->balanceAbilities = FALSE;
    draft->balanceItems = FALSE;
    draft->balanceMoves = FALSE;
    draft->bonusMoves = FALSE;
#endif
#if CUSTOM_PASSIVE_ABILITY
    draft->passiveAbility = CustomPassive_IsEnabled() ? TRUE : FALSE;
    draft->passiveAllUnlocked = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PASSIVE_ALL_UNLOCKED) ? TRUE : FALSE;
#else
    draft->passiveAbility = FALSE;
    draft->passiveAllUnlocked = FALSE;
#endif
    draft->battleTimerEnabled = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF) ? FALSE : TRUE;
    draft->battleTimerTod = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_TOD_ON) ? TRUE : FALSE;
    draft->autosaveEnabled = CustomSave_IsAutosaveEnabled() ? TRUE : FALSE;
    draft->previewTimerEnabled = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_OFF) ? FALSE : TRUE;
    draft->previewTimerPauseAllowed = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_NO_PAUSE) ? FALSE : TRUE;
    draft->scoutIncludePreEvo = CustomSave_GetFlag(CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO) ? TRUE : FALSE;
}

void CustomOptionMenu_CommitDraft(const struct CustomOptionDraft *draft)
{
    u8 textSpeed;
    u8 buttonMode;
    u8 frameType;
    u8 sound;

    // Guard against NULL input pointer.
    if (draft == NULL)
        return;

    if (!CustomSave_IsValid())
        CustomSave_InitDefaults();

    // Clamp fields before storing into SaveBlock2 bitfields.
    textSpeed = (draft->textSpeed <= OPTIONS_TEXT_SPEED_INSTANT)
        ? draft->textSpeed
        : OPTIONS_TEXT_SPEED_FAST;
    buttonMode = (draft->buttonMode <= OPTIONS_BUTTON_MODE_L_EQUALS_A)
        ? draft->buttonMode
        : OPTIONS_BUTTON_MODE_NORMAL;
    frameType = (draft->windowFrameType < WINDOW_FRAMES_COUNT)
        ? draft->windowFrameType
        : 0u;
    sound = (draft->sound != 0) ? OPTIONS_SOUND_STEREO : OPTIONS_SOUND_MONO;

    gSaveBlock2Ptr->optionsTextSpeed = textSpeed;
    gSaveBlock2Ptr->optionsBattleSceneOff = (draft->battleSceneOff != 0) ? 1u : 0u;
    gSaveBlock2Ptr->optionsSound = sound;
    gSaveBlock2Ptr->optionsButtonMode = buttonMode;
    gSaveBlock2Ptr->optionsWindowFrameType = frameType;

    // Keep live stereo cry routing aligned with the saved sound option.
    SetPokemonCryStereo(sound);

    // Commit Poketopia runtime toggles via their canonical setters.
    CustomTeamPreview_SetBattleAutoEnabled(draft->teamPreviewEnabled != FALSE);
    CustomFieldQoL_SetTrainerAftercare(draft->trainerAftercare != FALSE);
    CustomFieldQoL_SetNoEncounter(draft->noEncounter != FALSE);
    CustomSave_SetOwnedItemsMode(draft->ownedItemsMode != CUSTOM_OWNED_ITEMS_MODE_OFF
        ? CUSTOM_OWNED_ITEMS_MODE_ON
        : CUSTOM_OWNED_ITEMS_MODE_OFF);
    CustomStateEditor_SetEvMode(draft->evMode == CUSTOM_EV_MODE_VANILLA
        ? CUSTOM_EV_MODE_VANILLA
        : CUSTOM_EV_MODE_CHAMPIONS);
    CustomStateEditor_SetIvFixedMode(draft->ivFixed != FALSE);
    CustomStateEditor_SetLevelFixedMode(draft->levelFixed != FALSE);
    if (draft->colosseumSandbox != FALSE)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK);
    if (draft->homeFullMenu != FALSE)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_HOME_ALL_UNLOCKED);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_HOME_ALL_UNLOCKED);
    CustomBattleUi_SetBattleBagEnabled(draft->battleBagEnabled != FALSE);
    if (draft->affectionAssist != FALSE)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON);
    CustomBattleRules_SetShiftAssistEnabled(draft->shiftAssist != FALSE);
    CustomBattleUi_SetSurrenderMode((enum CustomSurrenderMode)draft->surrenderMode);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_SCOUT, draft->scoutFree != FALSE);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_MOVE_EDIT, draft->moveEditFree != FALSE);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_STATE_EDIT, draft->stateEditFree != FALSE);
    CustomEconomy_SetCategoryFreeFlag(CUSTOM_ECON_CAT_ITEM_PACK, draft->itemPackFree != FALSE);
#if CUSTOM_BALANCE
    {
        // Recalculate party stats and clamp PP when Champions Mode or any core balance bit flips.
        u8 prevRecalc = CustomBalance_GetActiveModeMask() & CUSTOM_BALANCE_MODE_MASK_RECALC_ALL;

        CustomBalance_SetChampionsModeEnabled(draft->championsMode != FALSE);
        CustomBalance_SetStatsTypesEnabled(draft->balanceStatsTypes != FALSE);
        CustomBalance_SetAbilitiesEnabled(draft->balanceAbilities != FALSE);
        CustomBalance_SetItemsEnabled(draft->balanceItems != FALSE);
        CustomBalance_SetMovesEnabled(draft->balanceMoves != FALSE);
        CustomBalance_SetBonusMovesEnabled(draft->bonusMoves != FALSE);
        if ((CustomBalance_GetActiveModeMask() & CUSTOM_BALANCE_MODE_MASK_RECALC_ALL) != prevRecalc)
            CustomBalance_OnModeChanged();
    }
#endif
#if CUSTOM_PASSIVE_ABILITY
    CustomPassive_SetEnabled(draft->passiveAbility != FALSE);
    CustomPassive_SetAllUnlockedMode(draft->passiveAllUnlocked != FALSE);
#endif
    if (draft->battleTimerEnabled != FALSE)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_OFF);
    if (draft->battleTimerTod != FALSE)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_TOD_ON);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_BATTLE_TIMER_TOD_ON);
    CustomSave_SetAutosaveEnabled(draft->autosaveEnabled != FALSE);
    if (draft->previewTimerEnabled != FALSE)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_OFF);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_OFF);
    if (draft->previewTimerPauseAllowed != FALSE)
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_NO_PAUSE);
    else
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_PREVIEW_TIMER_NO_PAUSE);
    if (draft->scoutIncludePreEvo != FALSE)
        CustomSave_SetFlag(CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO);
    else
        CustomSave_ClearFlag(CUSTOM_SAVE_FLAG_SCOUT_INCLUDE_PRE_EVO);
}

u8 CustomOptionMenu_GetDraftChoice(const struct CustomOptionDraft *draft, enum CustomOptionId id)
{
    if (draft == NULL)
        return 0;

    switch (id)
    {
    case CUSTOM_OPT_TEXT_SPEED:
        return draft->textSpeed;
    case CUSTOM_OPT_BATTLE_SCENE:
        return draft->battleSceneOff; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_SOUND:
        return draft->sound;
    case CUSTOM_OPT_BUTTON_MODE:
        return draft->buttonMode;
    case CUSTOM_OPT_FRAME_TYPE:
        return draft->windowFrameType;
    case CUSTOM_OPT_TEAM_PREVIEW:
        return draft->teamPreviewEnabled ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_AFTERCARE_HEAL:
        return draft->trainerAftercare ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_NO_ENCOUNTER:
        return draft->noEncounter ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_INFINITE_ITEMS:
        return (draft->ownedItemsMode != CUSTOM_OWNED_ITEMS_MODE_OFF) ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_EV_MODE:
        return (draft->evMode == CUSTOM_EV_MODE_VANILLA) ? 1u : 0u; /* 0 = CHAMPIONS, 1 = VANILLA */
    case CUSTOM_OPT_IV_FIXED:
        return draft->ivFixed ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_LEVEL_FIXED:
        return draft->levelFixed ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_COLOSSEUM_SANDBOX:
        return draft->colosseumSandbox ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_HOME_FULL_MENU:
        return draft->homeFullMenu ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_BATTLE_BAG:
        return draft->battleBagEnabled ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_AFFECTION_ASSIST:
        return draft->affectionAssist ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_SHIFT_ASSIST:
        return draft->shiftAssist ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_SURRENDER_MODE:
        return (draft->surrenderMode < CUSTOM_SURRENDER_MODE_COUNT)
            ? draft->surrenderMode
            : (u8)CUSTOM_SURRENDER_MODE_DIALOG;
    case CUSTOM_OPT_SCOUT_FREE:
        return draft->scoutFree ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_MOVE_EDIT_FREE:
        return draft->moveEditFree ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_STATE_EDIT_FREE:
        return draft->stateEditFree ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_ITEM_PACK_FREE:
        return draft->itemPackFree ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_CHAMPIONS_MODE:
        return draft->championsMode ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_BALANCE_STATS_TYPES:
        return draft->balanceStatsTypes ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_BALANCE_ABILITIES:
        return draft->balanceAbilities ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_BALANCE_ITEMS:
        return draft->balanceItems ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_BALANCE_MOVES:
        return draft->balanceMoves ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_BONUS_MOVES:
        return draft->bonusMoves ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_PASSIVE_ABILITY:
        return draft->passiveAbility ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_PASSIVE_ALL_UNLOCKED:
        return draft->passiveAllUnlocked ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_BATTLE_TIMER:
        return draft->battleTimerEnabled ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_BATTLE_TIMER_EXPIRY:
        return draft->battleTimerTod ? 1u : 0u; /* 0 = DRAW, 1 = TOD */
    case CUSTOM_OPT_AUTOSAVE:
        return draft->autosaveEnabled ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_PREVIEW_TIMER:
        return draft->previewTimerEnabled ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_PREVIEW_TIMER_PAUSE:
        return draft->previewTimerPauseAllowed ? 0u : 1u; /* 0 = ALLOW, 1 = OFF */
    case CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO:
        return draft->scoutIncludePreEvo ? 0u : 1u; /* 0 = ON, 1 = OFF */
    case CUSTOM_OPT_CLOSE:
    default:
        return 0;
    }
}

void CustomOptionMenu_SetDraftChoice(struct CustomOptionDraft *draft, enum CustomOptionId id, u8 choice)
{
    if (draft == NULL)
        return;

    switch (id)
    {
    case CUSTOM_OPT_TEXT_SPEED:
        draft->textSpeed = (choice <= OPTIONS_TEXT_SPEED_INSTANT) ? choice : OPTIONS_TEXT_SPEED_FAST;
        break;
    case CUSTOM_OPT_BATTLE_SCENE:
        draft->battleSceneOff = (choice != 0) ? 1u : 0u;
        break;
    case CUSTOM_OPT_SOUND:
        draft->sound = (choice != 0) ? OPTIONS_SOUND_STEREO : OPTIONS_SOUND_MONO;
        break;
    case CUSTOM_OPT_BUTTON_MODE:
        draft->buttonMode = (choice <= OPTIONS_BUTTON_MODE_L_EQUALS_A) ? choice : OPTIONS_BUTTON_MODE_NORMAL;
        break;
    case CUSTOM_OPT_FRAME_TYPE:
        draft->windowFrameType = (choice < WINDOW_FRAMES_COUNT) ? choice : 0u;
        break;
    case CUSTOM_OPT_TEAM_PREVIEW:
        draft->teamPreviewEnabled = (choice == 0);
        break;
    case CUSTOM_OPT_AFTERCARE_HEAL:
        draft->trainerAftercare = (choice == 0);
        break;
    case CUSTOM_OPT_NO_ENCOUNTER:
        draft->noEncounter = (choice == 0);
        break;
    case CUSTOM_OPT_INFINITE_ITEMS:
        draft->ownedItemsMode = (choice == 0) ? CUSTOM_OWNED_ITEMS_MODE_ON : CUSTOM_OWNED_ITEMS_MODE_OFF;
        break;
    case CUSTOM_OPT_EV_MODE:
        draft->evMode = (choice != 0) ? CUSTOM_EV_MODE_VANILLA : CUSTOM_EV_MODE_CHAMPIONS;
        break;
    case CUSTOM_OPT_IV_FIXED:
        draft->ivFixed = (choice == 0);
        break;
    case CUSTOM_OPT_LEVEL_FIXED:
        draft->levelFixed = (choice == 0);
        break;
    case CUSTOM_OPT_COLOSSEUM_SANDBOX:
        draft->colosseumSandbox = (choice == 0);
        break;
    case CUSTOM_OPT_HOME_FULL_MENU:
        draft->homeFullMenu = (choice == 0);
        break;
    case CUSTOM_OPT_BATTLE_BAG:
        draft->battleBagEnabled = (choice == 0);
        break;
    case CUSTOM_OPT_AFFECTION_ASSIST:
        draft->affectionAssist = (choice == 0);
        break;
    case CUSTOM_OPT_SHIFT_ASSIST:
        draft->shiftAssist = (choice == 0);
        break;
    case CUSTOM_OPT_SURRENDER_MODE:
        draft->surrenderMode = (choice < CUSTOM_SURRENDER_MODE_COUNT)
            ? choice
            : (u8)CUSTOM_SURRENDER_MODE_DIALOG;
        break;
    case CUSTOM_OPT_SCOUT_FREE:
        draft->scoutFree = (choice == 0);
        break;
    case CUSTOM_OPT_MOVE_EDIT_FREE:
        draft->moveEditFree = (choice == 0);
        break;
    case CUSTOM_OPT_STATE_EDIT_FREE:
        draft->stateEditFree = (choice == 0);
        break;
    case CUSTOM_OPT_ITEM_PACK_FREE:
        draft->itemPackFree = (choice == 0);
        break;
    case CUSTOM_OPT_CHAMPIONS_MODE:
        draft->championsMode = (choice == 0);
        break;
    case CUSTOM_OPT_BALANCE_STATS_TYPES:
        draft->balanceStatsTypes = (choice == 0);
        break;
    case CUSTOM_OPT_BALANCE_ABILITIES:
        draft->balanceAbilities = (choice == 0);
        break;
    case CUSTOM_OPT_BALANCE_ITEMS:
        draft->balanceItems = (choice == 0);
        break;
    case CUSTOM_OPT_BALANCE_MOVES:
        draft->balanceMoves = (choice == 0);
        break;
    case CUSTOM_OPT_BONUS_MOVES:
        draft->bonusMoves = (choice == 0);
        break;
    case CUSTOM_OPT_PASSIVE_ABILITY:
        draft->passiveAbility = (choice == 0);
        break;
    case CUSTOM_OPT_PASSIVE_ALL_UNLOCKED:
        draft->passiveAllUnlocked = (choice == 0);
        break;
    case CUSTOM_OPT_BATTLE_TIMER:
        draft->battleTimerEnabled = (choice == 0);
        break;
    case CUSTOM_OPT_BATTLE_TIMER_EXPIRY:
        draft->battleTimerTod = (choice != 0);
        break;
    case CUSTOM_OPT_AUTOSAVE:
        draft->autosaveEnabled = (choice == 0);
        break;
    case CUSTOM_OPT_PREVIEW_TIMER:
        draft->previewTimerEnabled = (choice == 0);
        break;
    case CUSTOM_OPT_PREVIEW_TIMER_PAUSE:
        draft->previewTimerPauseAllowed = (choice == 0);
        break;
    case CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO:
        draft->scoutIncludePreEvo = (choice == 0);
        break;
    case CUSTOM_OPT_CLOSE:
    default:
        break;
    }
}

/* --------------------------------------------------------------------------
 * GBA UI rendering and input loop
 * -------------------------------------------------------------------------- */

static void MainCB2(void)
{
    RunTasks();
    AnimateSprites();
    BuildOamBuffer();
    UpdatePaletteFade();
}

static void VBlankCB(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

static void LoadWindowFrameAssets(u8 frameType)
{
    const struct TilesPal *frame = GetWindowFrameTilesPal(frameType);

    LoadBgTiles(1, frame->tiles, 0x120, FRAME_TILE_BASE);
    LoadPalette(frame->pal, BG_PLTT_ID(7), PLTT_SIZE_4BPP);
}

static void DrawFrameBox(u8 left, u8 top, u8 innerWidth, u8 innerHeight)
{
    u8 right = left + innerWidth + 1;
    u8 bottom = top + innerHeight + 1;

    FillBgTilemapBufferRect(1, TILE_TOP_CORNER_L, left,     top,    1,          1,           7);
    FillBgTilemapBufferRect(1, TILE_TOP_EDGE,     left + 1, top,    innerWidth, 1,           7);
    FillBgTilemapBufferRect(1, TILE_TOP_CORNER_R, right,    top,    1,          1,           7);
    FillBgTilemapBufferRect(1, TILE_LEFT_EDGE,    left,     top + 1, 1,         innerHeight, 7);
    FillBgTilemapBufferRect(1, TILE_RIGHT_EDGE,   right,    top + 1, 1,         innerHeight, 7);
    FillBgTilemapBufferRect(1, TILE_BOT_CORNER_L, left,     bottom, 1,          1,           7);
    FillBgTilemapBufferRect(1, TILE_BOT_EDGE,     left + 1, bottom, innerWidth, 1,           7);
    FillBgTilemapBufferRect(1, TILE_BOT_CORNER_R, right,    bottom, 1,          1,           7);
}

static void DrawBgWindowFrames(void)
{
    // Options viewport frame: outer rows 2..15, inner rows 3..14 (6 rows x 16px).
    DrawFrameBox(1, 2, 26, 12);
    // Description frame: outer rows 16..19, inner rows 17..18 (16px).
    DrawFrameBox(1, 16, 26, 2);
    CopyBgTilemapBufferToVram(1);
}

static void HighlightVisibleRow(u8 visibleRow)
{
    u8 top = OPTIONS_TOP_PX + visibleRow * ROW_HEIGHT_PX;

    SetGpuReg(REG_OFFSET_WIN0H, WIN_RANGE(16, DISPLAY_WIDTH - 16));
    SetGpuReg(REG_OFFSET_WIN0V, WIN_RANGE(top, top + ROW_HEIGHT_PX));
}

static void FormatFrameLabel(u8 *dst, u8 frameType)
{
    u8 *p = StringCopy(dst, sText_FramePrefix);

    ConvertIntToDecimalStringN(p, frameType + 1, STR_CONV_MODE_LEFT_ALIGN, 2);
}

static void FormatCounterLabel(u8 *dst, u8 currentOneBased, u8 total)
{
    u8 *p = ConvertIntToDecimalStringN(dst, currentOneBased, STR_CONV_MODE_LEFT_ALIGN, 2);

    *p++ = CHAR_SLASH;
    ConvertIntToDecimalStringN(p, total, STR_CONV_MODE_LEFT_ALIGN, 2);
}

static void RedrawHeader(void)
{
    u8 i;
    u16 tabX = 62;
    u8 counterBuf[16];
    u16 counterWidth;

    FillWindowPixelBuffer(WIN_HEADER, PIXEL_FILL(HDR_COL_BG));
    // Crisp 1px separator line along bottom edge of header bar.
    FillWindowPixelRect(WIN_HEADER, HDR_COL_LINE, 0, 15, 240, 1);

    // Title on the left and subtle L/R tab shoulder hints flanking the 5 category pills.
    AddTextPrinterParameterized3(WIN_HEADER, FONT_SMALL, 4, 2, sColorHdrTitle, TEXT_SKIP_DRAW, sText_HeaderTitle);
    AddTextPrinterParameterized3(WIN_HEADER, FONT_SMALL, 48, 2, sColorHdrTabOff, TEXT_SKIP_DRAW, sText_HintL);

    // Compact category tabs (GM / UI / RL / BST / ALL) in the center.
    tabX = 56;
    for (i = 0; i < CUSTOM_OPTION_CAT_COUNT; i++)
    {
        const u8 *tabName = sCategoryTabNames[i];
        u16 textWidth = GetStringWidth(FONT_SMALL, tabName, 0);
        u16 pillWidth = textWidth + 6;

        if (i == sMenuState.category)
        {
            FillWindowPixelRect(WIN_HEADER, HDR_COL_TAB_BG, tabX, 1, pillWidth, 13);
            AddTextPrinterParameterized3(WIN_HEADER, FONT_SMALL, tabX + 3, 2, sColorHdrTabOn, TEXT_SKIP_DRAW, tabName);
        }
        else
        {
            AddTextPrinterParameterized3(WIN_HEADER, FONT_SMALL, tabX + 3, 2, sColorHdrTabOff, TEXT_SKIP_DRAW, tabName);
        }
        tabX += pillWidth + 2;
    }

    AddTextPrinterParameterized3(WIN_HEADER, FONT_SMALL, (u8)(tabX + 1), 2, sColorHdrTabOff, TEXT_SKIP_DRAW, sText_HintR);

    // Current position counter (e.g. "1/11") right-aligned.
    FormatCounterLabel(counterBuf, (u8)(sMenuState.cursor + 1), sMenuState.itemCount);
    counterWidth = GetStringWidth(FONT_SMALL, counterBuf, 0);
    AddTextPrinterParameterized3(WIN_HEADER, FONT_SMALL, (u8)(234 - counterWidth), 2, sColorHdrCounter, TEXT_SKIP_DRAW, counterBuf);

    CopyWindowToVram(WIN_HEADER, COPYWIN_GFX);
}

static void DrawBinaryChoices(u8 y, const u8 *leftText, const u8 *rightText, u8 selected)
{
    u16 rightWidth = GetStringWidth(FONT_NORMAL, rightText, 0);
    u8 rightX = (u8)(CHOICE_RIGHT_EDGE_X - rightWidth);

    AddTextPrinterParameterized3(WIN_OPTIONS, FONT_NORMAL, CHOICE_LEFT_X, y,
        selected == 0 ? sColorActive : sColorMuted, TEXT_SKIP_DRAW, leftText);
    AddTextPrinterParameterized3(WIN_OPTIONS, FONT_NORMAL, rightX, y,
        selected != 0 ? sColorActive : sColorMuted, TEXT_SKIP_DRAW, rightText);
}

static void DrawCarouselChoice(u8 y, const u8 *valueText)
{
    u16 textWidth = GetStringWidth(FONT_NORMAL, valueText, 0);
    u16 centeredX = CAROUSEL_TEXT_LEFT_X;

    if (textWidth < CAROUSEL_TEXT_WIDTH)
        centeredX = (u16)(CAROUSEL_TEXT_LEFT_X + (CAROUSEL_TEXT_WIDTH - textWidth) / 2);

    AddTextPrinterParameterized3(WIN_OPTIONS, FONT_NORMAL, CAROUSEL_LEFT_ARROW_X, y,
        sColorMuted, TEXT_SKIP_DRAW, sText_ArrowLeft);
    AddTextPrinterParameterized3(WIN_OPTIONS, FONT_NORMAL, (u8)centeredX, y,
        sColorActive, TEXT_SKIP_DRAW, valueText);
    AddTextPrinterParameterized3(WIN_OPTIONS, FONT_NORMAL, CAROUSEL_RIGHT_ARROW_X, y,
        sColorMuted, TEXT_SKIP_DRAW, sText_ArrowRight);
}

static void DrawOptionRowValue(const struct CustomOptionEntry *entry, u8 y)
{
    u8 choice = CustomOptionMenu_GetDraftChoice(&sMenuState.draft, entry->id);
    u8 frameBuf[16];

    switch (entry->id)
    {
    case CUSTOM_OPT_TEXT_SPEED:
        DrawCarouselChoice(y, sTextSpeedChoices[choice]);
        break;
    case CUSTOM_OPT_BATTLE_SCENE:
    case CUSTOM_OPT_TEAM_PREVIEW:
    case CUSTOM_OPT_AFTERCARE_HEAL:
    case CUSTOM_OPT_NO_ENCOUNTER:
    case CUSTOM_OPT_INFINITE_ITEMS:
    case CUSTOM_OPT_IV_FIXED:
    case CUSTOM_OPT_LEVEL_FIXED:
    case CUSTOM_OPT_COLOSSEUM_SANDBOX:
    case CUSTOM_OPT_HOME_FULL_MENU:
    case CUSTOM_OPT_BATTLE_BAG:
    case CUSTOM_OPT_AFFECTION_ASSIST:
    case CUSTOM_OPT_SHIFT_ASSIST:
    case CUSTOM_OPT_SCOUT_FREE:
    case CUSTOM_OPT_MOVE_EDIT_FREE:
    case CUSTOM_OPT_STATE_EDIT_FREE:
    case CUSTOM_OPT_ITEM_PACK_FREE:
    case CUSTOM_OPT_CHAMPIONS_MODE:
    case CUSTOM_OPT_BALANCE_STATS_TYPES:
    case CUSTOM_OPT_BALANCE_ABILITIES:
    case CUSTOM_OPT_BALANCE_ITEMS:
    case CUSTOM_OPT_BALANCE_MOVES:
    case CUSTOM_OPT_BONUS_MOVES:
    case CUSTOM_OPT_PASSIVE_ABILITY:
    case CUSTOM_OPT_PASSIVE_ALL_UNLOCKED:
    case CUSTOM_OPT_BATTLE_TIMER:
    case CUSTOM_OPT_AUTOSAVE:
    case CUSTOM_OPT_PREVIEW_TIMER:
    case CUSTOM_OPT_PREVIEW_TIMER_PAUSE:
    case CUSTOM_OPT_SCOUT_INCLUDE_PRE_EVO:
        DrawBinaryChoices(y, sOnOffChoices[0], sOnOffChoices[1], choice);
        break;
    case CUSTOM_OPT_BATTLE_TIMER_EXPIRY:
        DrawBinaryChoices(y, sTimerExpiryChoices[0], sTimerExpiryChoices[1], choice);
        break;
    case CUSTOM_OPT_SURRENDER_MODE:
        DrawCarouselChoice(y, sSurrenderModeChoices[choice]);
        break;
    case CUSTOM_OPT_EV_MODE:
        DrawCarouselChoice(y, sEvModeChoices[choice]);
        break;
    case CUSTOM_OPT_SOUND:
        DrawBinaryChoices(y, sSoundChoices[0], sSoundChoices[1], choice);
        break;
    case CUSTOM_OPT_BUTTON_MODE:
        DrawCarouselChoice(y, sButtonModeChoices[choice]);
        break;
    case CUSTOM_OPT_FRAME_TYPE:
        FormatFrameLabel(frameBuf, choice);
        DrawCarouselChoice(y, frameBuf);
        break;
    case CUSTOM_OPT_CLOSE:
    default:
    {
        u16 hintWidth = GetStringWidth(FONT_SMALL, sText_CloseHint, 0);
        AddTextPrinterParameterized3(WIN_OPTIONS, FONT_SMALL, (u8)(CHOICE_RIGHT_EDGE_X - hintWidth), y + 2,
            sColorHint, TEXT_SKIP_DRAW, sText_CloseHint);
        break;
    }
    }
}

static void DrawScrollbar(void)
{
    const u16 trackTop = 9;
    const u16 trackHeight = 78;
    u16 maxScroll;
    u16 thumbHeight;
    u16 thumbTop;
    u8 upCol;
    u8 downCol;

    // Only show scrollbar and scroll arrows when rows exceed the 6-row viewport.
    if (sMenuState.itemCount <= CUSTOM_OPTION_VISIBLE_ROWS)
        return;

    maxScroll = (u16)(sMenuState.itemCount - CUSTOM_OPTION_VISIBLE_ROWS);
    thumbHeight = (u16)((trackHeight * CUSTOM_OPTION_VISIBLE_ROWS) / sMenuState.itemCount);
    if (thumbHeight < 14)
        thumbHeight = 14;
    if (thumbHeight > trackHeight)
        thumbHeight = trackHeight;

    thumbTop = (u16)(trackTop + ((trackHeight - thumbHeight) * (u16)sMenuState.scrollOffset) / maxScroll);

    // Up arrow (5x3 pixel triangle) highlighted only while rows exist above.
    upCol = (sMenuState.scrollOffset > 0) ? OPT_COL_THUMB : OPT_COL_TRACK;
    FillWindowPixelRect(WIN_OPTIONS, upCol, SCROLLBAR_X + 2, 3, 1, 1);
    FillWindowPixelRect(WIN_OPTIONS, upCol, SCROLLBAR_X + 1, 4, 3, 1);
    FillWindowPixelRect(WIN_OPTIONS, upCol, SCROLLBAR_X + 0, 5, 5, 1);

    // Track and proportional thumb.
    FillWindowPixelRect(WIN_OPTIONS, OPT_COL_TRACK, SCROLLBAR_X + 1, trackTop, 3, trackHeight);
    FillWindowPixelRect(WIN_OPTIONS, OPT_COL_THUMB, SCROLLBAR_X + 0, thumbTop, 5, thumbHeight);

    // Down arrow (5x3 pixel triangle) highlighted only while rows exist below.
    downCol = (sMenuState.scrollOffset < maxScroll) ? OPT_COL_THUMB : OPT_COL_TRACK;
    FillWindowPixelRect(WIN_OPTIONS, downCol, SCROLLBAR_X + 0, 90, 5, 1);
    FillWindowPixelRect(WIN_OPTIONS, downCol, SCROLLBAR_X + 1, 91, 3, 1);
    FillWindowPixelRect(WIN_OPTIONS, downCol, SCROLLBAR_X + 2, 92, 1, 1);
}

static void RedrawOptionsWindow(void)
{
    u8 row;

    FillWindowPixelBuffer(WIN_OPTIONS, PIXEL_FILL(OPT_COL_BG));

    for (row = 0; row < CUSTOM_OPTION_VISIBLE_ROWS; row++)
    {
        u8 itemIndex = (u8)(sMenuState.scrollOffset + row);
        const struct CustomOptionEntry *entry;
        u8 y = (u8)(row * ROW_HEIGHT_PX + 1);

        if (itemIndex >= sMenuState.itemCount)
            break;

        entry = CustomOptionMenu_GetEntryAt(sMenuState.category, itemIndex);
        if (entry == NULL)
            continue;

        // Draw left gold focus bar on the currently selected row.
        if (itemIndex == sMenuState.cursor)
            FillWindowPixelRect(WIN_OPTIONS, OPT_COL_ACCENT_BAR, 1, (u16)(row * ROW_HEIGHT_PX + 2), 3, 12);

        AddTextPrinterParameterized3(WIN_OPTIONS, FONT_NORMAL, LABEL_X, y, sColorLabel, TEXT_SKIP_DRAW, entry->label);
        DrawOptionRowValue(entry, y);
    }

    DrawScrollbar();
    HighlightVisibleRow((u8)(sMenuState.cursor - sMenuState.scrollOffset));
    CopyWindowToVram(WIN_OPTIONS, COPYWIN_GFX);
}

static void RedrawDescription(void)
{
    const struct CustomOptionEntry *entry = CustomOptionMenu_GetEntryAt(sMenuState.category, (u8)sMenuState.cursor);

    FillWindowPixelBuffer(WIN_DESC, PIXEL_FILL(OPT_COL_BG));
    if (entry != NULL && entry->description != NULL)
        AddTextPrinterParameterized3(WIN_DESC, FONT_SMALL, 4, 2, sColorLabel, TEXT_SKIP_DRAW, entry->description);
    CopyWindowToVram(WIN_DESC, COPYWIN_GFX);
}

static void RedrawAllWindows(void)
{
    RedrawHeader();
    RedrawOptionsWindow();
    RedrawDescription();
}

#if CUSTOM_MGBA_EXT
void CustomOptionMenu_BuildHdPacket(struct CustomMgbaOptionPacket *outPkt,
                                    enum CustomOptionCategory category,
                                    s16 cursor,
                                    s16 scrollOffset,
                                    const struct CustomOptionDraft *draft,
                                    bool32 dirty)
{
    u8 itemCount;
    u8 maxScroll;
    u8 i;

    if (outPkt == NULL || draft == NULL)
        return;

    memset(outPkt, 0, sizeof(*outPkt));
    if (category >= CUSTOM_OPTION_CAT_COUNT)
        category = CUSTOM_OPTION_CAT_ALL;

    itemCount = CustomOptionMenu_GetVisibleCount(category);
    if (itemCount > CUSTOM_MGBA_OPTION_MAX_ITEMS)
        itemCount = CUSTOM_MGBA_OPTION_MAX_ITEMS;

    if (itemCount == 0)
    {
        cursor = 0;
        scrollOffset = 0;
    }
    else
    {
        if (cursor < 0)
            cursor = 0;
        else if (cursor >= itemCount)
            cursor = (s16)(itemCount - 1u);

        maxScroll = (itemCount > CUSTOM_MGBA_OPTION_HD_VISIBLE_ROWS)
            ? (u8)(itemCount - CUSTOM_MGBA_OPTION_HD_VISIBLE_ROWS)
            : 0u;
        if (scrollOffset < 0)
            scrollOffset = 0;
        else if (scrollOffset > maxScroll)
            scrollOffset = maxScroll;
    }

    outPkt->magic = CUSTOM_MGBA_EXT_OPTION_MAGIC;
    outPkt->version = CUSTOM_MGBA_EXT_ABI_VERSION;
    outPkt->screenId = CUSTOM_MGBA_CMD_OPTION_MENU_V1;
    outPkt->category = (u8)category;
    outPkt->cursor = (u8)cursor;
    outPkt->scrollOffset = (u8)scrollOffset;
    outPkt->itemCount = itemCount;
    outPkt->visibleRows = CUSTOM_MGBA_OPTION_HD_VISIBLE_ROWS;
    outPkt->windowFrameType = draft->windowFrameType;
    outPkt->flags = dirty ? CUSTOM_MGBA_OPTION_FLAG_DIRTY : 0u;

    for (i = 0; i < itemCount; i++)
    {
        const struct CustomOptionEntry *entry = CustomOptionMenu_GetEntryAt(category, i);
        if (entry == NULL)
            continue;
        outPkt->entryIds[i] = (u8)entry->id;
        outPkt->choices[i] = CustomOptionMenu_GetDraftChoice(draft, entry->id);
        outPkt->choiceCounts[i] = entry->choiceCount;
        outPkt->categories[i] = (u8)entry->category;
    }
}

static void PublishHdOptionIfActive(void)
{
    struct CustomMgbaOptionPacket pkt;

    if (!sMenuState.hdMode)
        return;

    CustomOptionMenu_BuildHdPacket(&pkt, sMenuState.category, sMenuState.cursor,
        sMenuState.scrollOffset, &sMenuState.draft, sMenuState.dirty);
    CustomMgbaExt_PublishOptionMenu(&pkt);
}
#endif

static u8 GetActiveViewportRows(void)
{
#if CUSTOM_MGBA_EXT
    if (sMenuState.hdMode)
        return CUSTOM_MGBA_OPTION_HD_VISIBLE_ROWS;
#endif
    return CUSTOM_OPTION_VISIBLE_ROWS;
}

static void ApplyLivePreview(enum CustomOptionId id)
{
    switch (id)
    {
    case CUSTOM_OPT_SOUND:
        SetPokemonCryStereo(sMenuState.draft.sound);
        break;
    case CUSTOM_OPT_FRAME_TYPE:
#if CUSTOM_MGBA_EXT
        if (!sMenuState.hdMode)
#endif
            LoadWindowFrameAssets(sMenuState.draft.windowFrameType);
        break;
    default:
        break;
    }
}

static void SwitchCategoryTab(s8 delta)
{
    s32 next = (s32)sMenuState.category + delta;

    if (next < 0)
        next = CUSTOM_OPTION_CAT_COUNT - 1;
    else if (next >= CUSTOM_OPTION_CAT_COUNT)
        next = 0;

    sMenuState.category = (enum CustomOptionCategory)next;
    sMenuState.itemCount = CustomOptionMenu_GetVisibleCount(sMenuState.category);
    sMenuState.cursor = 0;
    sMenuState.scrollOffset = 0;

    PlaySE(SE_SELECT);
#if CUSTOM_MGBA_EXT
    if (sMenuState.hdMode)
    {
        PublishHdOptionIfActive();
        return;
    }
#endif
    RedrawAllWindows();
}

static void StepFocusedOption(s8 delta)
{
    const struct CustomOptionEntry *entry = CustomOptionMenu_GetEntryAt(sMenuState.category, (u8)sMenuState.cursor);
    u8 prevChoice;
    u8 nextChoice;

    if (entry == NULL || entry->choiceCount <= 1)
        return;

    prevChoice = CustomOptionMenu_GetDraftChoice(&sMenuState.draft, entry->id);
    nextChoice = CustomOptionMenu_StepChoice(prevChoice, entry->choiceCount, delta);
    if (nextChoice == prevChoice)
        return;

    CustomOptionMenu_SetDraftChoice(&sMenuState.draft, entry->id, nextChoice);
    sMenuState.dirty = TRUE;
    ApplyLivePreview(entry->id);
    PlaySE(SE_SELECT);
#if CUSTOM_MGBA_EXT
    if (sMenuState.hdMode)
    {
        PublishHdOptionIfActive();
        return;
    }
#endif
    RedrawOptionsWindow();
}

void CustomOptionMenu_Init(void)
{
    switch (gMain.state)
    {
    default:
    case 0:
        SetVBlankCallback(NULL);
        gMain.state++;
        break;
    case 1:
        DmaClearLarge16(3, (void *)(VRAM), VRAM_SIZE, 0x1000);
        DmaClear32(3, OAM, OAM_SIZE);
        DmaClear16(3, PLTT, PLTT_SIZE);
        SetGpuReg(REG_OFFSET_DISPCNT, 0);
        ResetBgsAndClearDma3BusyFlags(0);
        InitBgsFromTemplates(0, sCustomOptionBgTemplates, ARRAY_COUNT(sCustomOptionBgTemplates));
        ChangeBgX(0, 0, BG_COORD_SET);
        ChangeBgY(0, 0, BG_COORD_SET);
        ChangeBgX(1, 0, BG_COORD_SET);
        ChangeBgY(1, 0, BG_COORD_SET);
        ChangeBgX(2, 0, BG_COORD_SET);
        ChangeBgY(2, 0, BG_COORD_SET);
        ChangeBgX(3, 0, BG_COORD_SET);
        ChangeBgY(3, 0, BG_COORD_SET);
        InitWindows(sCustomOptionWinTemplates);
        DeactivateAllTextPrinters();
        SetGpuReg(REG_OFFSET_WIN0H, 0);
        SetGpuReg(REG_OFFSET_WIN0V, 0);
        SetGpuReg(REG_OFFSET_WININ, WININ_WIN0_BG0);
        SetGpuReg(REG_OFFSET_WINOUT, WINOUT_WIN01_BG0 | WINOUT_WIN01_BG1 | WINOUT_WIN01_CLR);
        SetGpuReg(REG_OFFSET_BLDCNT, BLDCNT_TGT1_BG0 | BLDCNT_EFFECT_DARKEN);
        SetGpuReg(REG_OFFSET_BLDALPHA, 0);
        SetGpuReg(REG_OFFSET_BLDY, 4);
        SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_WIN0_ON | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP);
        ShowBg(0);
        ShowBg(1);
        gMain.state++;
        break;
    case 2:
        ResetPaletteFade();
        ScanlineEffect_Stop();
        ResetTasks();
        ResetSpriteData();
        memset(&sMenuState, 0, sizeof(sMenuState));
#if CUSTOM_MGBA_EXT
        sMenuState.hdMode = CustomMgbaExt_Probe();
#endif
        CustomOptionMenu_LoadDraft(&sMenuState.draft);
        // Open on the clean GAME tab instead of dumping Boost toggles upfront.
        sMenuState.category = CUSTOM_OPTION_CAT_GAME;
        sMenuState.itemCount = CustomOptionMenu_GetVisibleCount(sMenuState.category);
        sMenuState.cursor = 0;
        sMenuState.scrollOffset = 0;
        gMain.state++;
        break;
    case 3:
#if CUSTOM_MGBA_EXT
        if (sMenuState.hdMode)
        {
            gMain.state++;
            break;
        }
#endif
        LoadWindowFrameAssets(sMenuState.draft.windowFrameType);
        LoadPalette(sCustomOptionBg_Pal, BG_PLTT_ID(0), sizeof(sCustomOptionBg_Pal));
        LoadPalette(sCustomOptionText_Pal, BG_PLTT_ID(1), sizeof(sCustomOptionText_Pal));
        LoadPalette(sCustomOptionHeader_Pal, BG_PLTT_ID(2), sizeof(sCustomOptionHeader_Pal));
        gMain.state++;
        break;
    case 4:
#if CUSTOM_MGBA_EXT
        if (sMenuState.hdMode)
        {
            PublishHdOptionIfActive();
            gMain.state++;
            break;
        }
#endif
        PutWindowTilemap(WIN_HEADER);
        PutWindowTilemap(WIN_OPTIONS);
        PutWindowTilemap(WIN_DESC);
        DrawBgWindowFrames();
        RedrawAllWindows();
        CopyWindowToVram(WIN_HEADER, COPYWIN_FULL);
        CopyWindowToVram(WIN_OPTIONS, COPYWIN_FULL);
        CopyWindowToVram(WIN_DESC, COPYWIN_FULL);
        gMain.state++;
        break;
    case 5:
#if CUSTOM_MGBA_EXT
        if (sMenuState.hdMode)
        {
            CreateTask(Task_CustomOptionProcessInput, 0);
            SetVBlankCallback(VBlankCB);
            SetMainCallback2(MainCB2);
            return;
        }
#endif
        CreateTask(Task_CustomOptionFadeIn, 0);
        BeginNormalPaletteFade(PALETTES_ALL, 0, 16, 0, RGB_BLACK);
        SetVBlankCallback(VBlankCB);
        SetMainCallback2(MainCB2);
        return;
    }
}

static void Task_CustomOptionFadeIn(u8 taskId)
{
    if (!gPaletteFade.active)
        gTasks[taskId].func = Task_CustomOptionProcessInput;
}

static void Task_CustomOptionProcessInput(u8 taskId)
{
    const struct CustomOptionEntry *entry = CustomOptionMenu_GetEntryAt(sMenuState.category, (u8)sMenuState.cursor);

    if (JOY_NEW(B_BUTTON | START_BUTTON))
    {
        PlaySE(SE_SELECT);
        gTasks[taskId].func = Task_CustomOptionSaveAndExit;
        return;
    }

    if (JOY_NEW(A_BUTTON))
    {
        if (entry != NULL && entry->id == CUSTOM_OPT_CLOSE)
        {
            PlaySE(SE_SELECT);
            gTasks[taskId].func = Task_CustomOptionSaveAndExit;
        }
        else
        {
            StepFocusedOption(1);
        }
        return;
    }

    if (JOY_NEW(R_BUTTON))
    {
        SwitchCategoryTab(1);
        return;
    }

    if (JOY_NEW(L_BUTTON))
    {
        SwitchCategoryTab(-1);
        return;
    }

    if (JOY_REPEAT(DPAD_UP))
    {
        CustomOptionMenu_MoveCursor(&sMenuState.cursor, &sMenuState.scrollOffset,
            sMenuState.itemCount, GetActiveViewportRows(), -1);
        PlaySE(SE_SELECT);
#if CUSTOM_MGBA_EXT
        if (sMenuState.hdMode)
            PublishHdOptionIfActive();
        else
#endif
            RedrawAllWindows();
        return;
    }

    if (JOY_REPEAT(DPAD_DOWN))
    {
        CustomOptionMenu_MoveCursor(&sMenuState.cursor, &sMenuState.scrollOffset,
            sMenuState.itemCount, GetActiveViewportRows(), 1);
        PlaySE(SE_SELECT);
#if CUSTOM_MGBA_EXT
        if (sMenuState.hdMode)
            PublishHdOptionIfActive();
        else
#endif
            RedrawAllWindows();
        return;
    }

    if (JOY_REPEAT(DPAD_LEFT))
    {
        StepFocusedOption(-1);
        return;
    }

    if (JOY_REPEAT(DPAD_RIGHT))
    {
        StepFocusedOption(1);
        return;
    }
}

static void Task_CustomOptionSaveAndExit(u8 taskId)
{
    CustomOptionMenu_CommitDraft(&sMenuState.draft);
    if (sMenuState.dirty)
        CustomSave_MarkAutosaveDirty();
#if CUSTOM_MGBA_EXT
    if (sMenuState.hdMode)
    {
        CustomMgbaExt_HideOverlay();
        DestroyTask(taskId);
        FreeAllWindowBuffers();
        SetMainCallback2(gMain.savedCallback);
        return;
    }
#endif
    BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
    gTasks[taskId].func = Task_CustomOptionFadeOut;
}

static void Task_CustomOptionFadeOut(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        DestroyTask(taskId);
        FreeAllWindowBuffers();
        SetMainCallback2(gMain.savedCallback);
    }
}
