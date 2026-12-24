#include "global.h"
#include "battle.h"
#include "battle_gimmick.h"
#include "battle_interface.h"
#include "battle_z_move.h"
#include "palette.h"
#include "sprite.h"
#include "constants/rgb.h"
#include "custom/gimmick_select.h"
#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI
#include "custom/battle_ui.h"
#endif

#if CUSTOM_GIMMICK_SELECT

#define SINGLES_CAND_POS_X_OPTIMAL  30
#define SINGLES_CAND_POS_X_PRIORITY 31
#define SINGLES_CAND_POS_X_SLIDE    15
#define SINGLES_CAND_POS_Y_DIFF     (-5)

#define DOUBLES_CAND_POS_X_OPTIMAL  30
#define DOUBLES_CAND_POS_X_PRIORITY 31
#define DOUBLES_CAND_POS_X_SLIDE    15
#define DOUBLES_CAND_POS_Y_DIFF     (-2)

/* Sprite data slots for multi-candidate trigger sprites. */
#define tBattler     data[0]
#define tHide        data[1]
#define tSlotIndex   data[2]
#define tTotalCount  data[3]
#define tFocused     data[4]

struct MultiGimmickTriggerState
{
    bool8 active;
    u8 battler;
    u8 mask;
    u8 count;
    u8 gimmicks[CUSTOM_GIMMICK_MAX_CANDIDATES];
    u8 spriteIds[CUSTOM_GIMMICK_MAX_CANDIDATES];
};

static EWRAM_DATA struct MultiGimmickTriggerState sMulti = {0};

static const struct OamData sOamData_CandTrigger =
{
    .y = 0,
    .affineMode = 0,
    .objMode = 0,
    .mosaic = 0,
    .bpp = 0,
    .shape = ST_OAM_SQUARE,
    .x = 0,
    .matrixNum = 0,
    .size = 2,
    .tileNum = 0,
    .priority = 1,
    .paletteNum = 0,
    .affineParam = 0,
};

static const union AnimCmd sAnim_CandTriggerOff[] =
{
    ANIMCMD_FRAME(0, 0),
    ANIMCMD_END
};

static const union AnimCmd sAnim_CandTriggerOn[] =
{
    ANIMCMD_FRAME(16, 0),
    ANIMCMD_END
};

static const union AnimCmd *const sAnimTable_CandTrigger[] =
{
    sAnim_CandTriggerOff,
    sAnim_CandTriggerOn,
};

static void SpriteCb_CustomGimmickCandidate(struct Sprite *sprite);

/*
 * Computes the unique tile/palette tag reserved for candidate slotIndex.
 *
 * Params:
 *   slotIndex - Candidate slot index (0..CUSTOM_GIMMICK_MAX_CANDIDATES - 1).
 *
 * Returns:
 *   Unique tag in CUSTOM_GIMMICK_TRIGGER_TAG_BASE range.
 */
static u16 GetCandidateTag(u8 slotIndex)
{
    return (u16)(CUSTOM_GIMMICK_TRIGGER_TAG_BASE + slotIndex);
}

/*
 * Computes the horizontal target offset from the healthbox center so the
 * ordered candidate row stays fixed right-aligned beside the healthbox.
 *
 * Params:
 *   slotIndex  - Candidate slot index (0 = leftmost).
 *   totalCount - Total number of displayed candidates.
 *   xOptimal   - Baseline vanilla trigger offset from healthbox center.
 *   xHealthbox - Current healthbox sprite X coordinate.
 *
 * Returns:
 *   Target screen X coordinate, clamped within visible screen bounds.
 */
static s32 ComputeCandidateTargetX(s32 slotIndex, s32 totalCount, s32 xOptimal, s32 xHealthbox)
{
    s32 fromRight = (totalCount - 1) - slotIndex;
    s32 targetX = xHealthbox - xOptimal - (fromRight * CUSTOM_GIMMICK_TRIGGER_STEP_X);

    // Keep leftmost icons inside the 240px screen even if >3 gimmicks ever coexist.
    if (targetX < CUSTOM_GIMMICK_TRIGGER_MIN_X)
        targetX = CUSTOM_GIMMICK_TRIGGER_MIN_X;

    return targetX;
}

/*
 * Writes a candidate trigger's palette into OBJ palette memory either at full
 * brightness (focused and usable) or dimmed (~62.5%) for unfocused/unavailable.
 *
 * Params:
 *   slotIndex - Candidate slot index whose tag is loaded.
 *   gimmick   - Gimmick providing the source RGB555 trigger palette.
 *   bright    - TRUE for full brightness, FALSE for dimmed appearance.
 */
static void ApplyCandidatePaletteBrightness(u8 slotIndex, enum Gimmick gimmick, bool32 bright)
{
    u16 tag = GetCandidateTag(slotIndex);
    u8 palSlot = IndexOfSpritePaletteTag(tag);
    const u16 *srcPal;
    u32 baseIdx;

    if (palSlot == 0xFF || gimmick <= GIMMICK_NONE || gimmick >= GIMMICKS_COUNT)
        return;

    srcPal = gGimmicksInfo[gimmick].triggerPal->data;
    if (srcPal == NULL)
        return;

    baseIdx = OBJ_PLTT_ID(palSlot);
    // Keep color 0 untouched because GBA treats index 0 as transparent.
    for (u32 i = 1; i < 16; i++)
    {
        u16 color = srcPal[i];
        if (!bright)
        {
            u32 r = (GET_R(color) * 5u) / 8u;
            u32 g = (GET_G(color) * 5u) / 8u;
            u32 b = (GET_B(color) * 5u) / 8u;
            color = RGB(r, g, b);
        }
        gPlttBufferUnfaded[baseIdx + i] = color;
        gPlttBufferFaded[baseIdx + i] = color;
    }
}

/*
 * Slides each candidate trigger sprite smoothly into its fixed horizontal slot
 * beside the battler's healthbox and hides/frees the entire bar when dismissed.
 *
 * Params:
 *   sprite - Candidate trigger sprite owned by sMulti.
 */
static void SpriteCb_CustomGimmickCandidate(struct Sprite *sprite)
{
    s32 xSlide, xPriority, xOptimal, yDiff;
    s32 xHealthbox = gSprites[gHealthboxSpriteIds[sprite->tBattler]].x;
    s32 yHealthbox = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y;
    s32 y2Healthbox = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y2;
    s32 targetX;
    s32 yOffset;

#if CUSTOM_MGBA_EXT && CUSTOM_BATTLE_HD_UI
    if (CustomBattleUi_ShouldHideVanillaHud())
        sprite->invisible = TRUE;
#endif

    if (GetBattlerCoordsIndex(sprite->tBattler) == BATTLE_COORDS_DOUBLES)
    {
        xSlide = DOUBLES_CAND_POS_X_SLIDE;
        xPriority = DOUBLES_CAND_POS_X_PRIORITY;
        xOptimal = DOUBLES_CAND_POS_X_OPTIMAL;
        yDiff = DOUBLES_CAND_POS_Y_DIFF;
    }
    else
    {
        xSlide = SINGLES_CAND_POS_X_SLIDE;
        xPriority = SINGLES_CAND_POS_X_PRIORITY;
        xOptimal = SINGLES_CAND_POS_X_OPTIMAL;
        yDiff = SINGLES_CAND_POS_Y_DIFF;
    }

    yOffset = sprite->tFocused ? CUSTOM_GIMMICK_FOCUS_OFFSET_Y : CUSTOM_GIMMICK_UNFOCUS_OFFSET_Y;

    if (sprite->tHide)
    {
        s32 hideX = xHealthbox - xSlide;

        if (sprite->x < hideX)
            sprite->x += 2;
        if (sprite->x > hideX)
            sprite->x = hideX;

        sprite->oam.priority = (sprite->x >= xHealthbox - xPriority) ? 2 : 1;
        sprite->y = yHealthbox - yDiff + yOffset;
        sprite->y2 = y2Healthbox - yDiff;

        if (sprite->x == hideX)
        {
            // Destroy the whole bar once the leftmost (last-arriving) sprite hides.
            if (sprite->tSlotIndex == 0)
                CustomGimmickSelect_DestroyTriggerSprites();
        }
        return;
    }

    targetX = ComputeCandidateTargetX(sprite->tSlotIndex, sprite->tTotalCount, xOptimal, xHealthbox);
    if (sprite->y != yHealthbox - yDiff + yOffset && sprite->x > xHealthbox - xSlide)
        sprite->x = xHealthbox - xSlide;

    if (sprite->x > targetX)
    {
        sprite->x -= 2;
        if (sprite->x < targetX)
            sprite->x = targetX;
    }
    else if (sprite->x < targetX)
    {
        sprite->x += 2;
        if (sprite->x > targetX)
            sprite->x = targetX;
    }

    sprite->oam.priority = (sprite->x >= xHealthbox - xPriority) ? 2 : 1;
    sprite->y = yHealthbox - yDiff + yOffset;
    sprite->y2 = y2Healthbox - yDiff;
}

/*
 * Finds the slot index of gimmick inside the active multi-candidate bar.
 *
 * Params:
 *   gimmick - Gimmick to locate.
 *
 * Returns:
 *   Slot index (0..sMulti.count - 1), or 0xFF when absent.
 */
static u8 FindActiveSlotForGimmick(enum Gimmick gimmick)
{
    for (u8 i = 0; i < sMulti.count; i++)
    {
        if (sMulti.gimmicks[i] == gimmick)
            return i;
    }
    return 0xFF;
}

u8 CustomGimmickSelect_GetMask(enum BattlerId battler)
{
    if (gBattleStruct == NULL || battler >= MAX_BATTLERS_COUNT)
        return 0;

    return gBattleStruct->gimmick.usableGimmickMask[battler];
}

u8 CustomGimmickSelect_GetCandidateCount(enum BattlerId battler)
{
    u8 mask = CustomGimmickSelect_GetMask(battler);
    u8 count = 0;

    for (u32 g = GIMMICK_MEGA; g < GIMMICKS_COUNT; g++)
    {
        if (mask & (1u << g))
            count++;
    }

    return count;
}

bool32 CustomGimmickSelect_HasMultiple(enum BattlerId battler)
{
    return CustomGimmickSelect_GetCandidateCount(battler) >= 2;
}

enum Gimmick CustomGimmickSelect_GetCandidateAt(enum BattlerId battler, u8 slotIndex)
{
    u8 mask = CustomGimmickSelect_GetMask(battler);
    u8 seen = 0;

    for (u32 g = GIMMICK_MEGA; g < GIMMICKS_COUNT; g++)
    {
        if (!(mask & (1u << g)))
            continue;
        if (seen == slotIndex)
            return (enum Gimmick)g;
        seen++;
    }

    return GIMMICK_NONE;
}

bool32 CustomGimmickSelect_SetSelected(enum BattlerId battler, enum Gimmick targetGimmick, enum Move *moves, bool32 *outNeedsReload)
{
    u8 mask;
    enum Gimmick prevGimmick;

    if (outNeedsReload != NULL)
        *outNeedsReload = FALSE;

    // Validate caller inputs and verify targetGimmick is currently usable.
    if (gBattleStruct == NULL || battler >= MAX_BATTLERS_COUNT)
        return FALSE;
    if (targetGimmick <= GIMMICK_NONE || targetGimmick >= GIMMICKS_COUNT)
        return FALSE;

    mask = gBattleStruct->gimmick.usableGimmickMask[battler];
    if (!(mask & (1u << targetGimmick)))
        return FALSE;

    prevGimmick = (enum Gimmick)gBattleStruct->gimmick.usableGimmick[battler];
    if (prevGimmick == targetGimmick)
        return FALSE;

    // Disarm selection before switching so the player explicitly confirms with START.
    gBattleStruct->gimmick.playerSelect = FALSE;

    // Clean up Z-Move preview state when leaving Z-Move mode.
    if (prevGimmick == GIMMICK_Z_MOVE)
    {
        gBattleStruct->zmove.viable = FALSE;
        if (gBattleStruct->zmove.viewing)
        {
            gBattleStruct->zmove.viewing = FALSE;
            if (outNeedsReload != NULL)
                *outNeedsReload = TRUE;
        }
    }

    gBattleStruct->gimmick.usableGimmick[battler] = targetGimmick;

    // Recompute Z-Move viability whenever switching onto Z-Move (e.g. Ultra Necrozma).
    if (targetGimmick == GIMMICK_Z_MOVE && moves != NULL)
    {
        AssignUsableZMoves(battler, moves);
        gBattleStruct->zmove.viable = (gBattleStruct->zmove.possibleZMoves[battler] & (1u << gMoveSelectionCursor[battler])) != 0;
    }

    if (sMulti.active && sMulti.battler == battler)
    {
        u8 slot = FindActiveSlotForGimmick(targetGimmick);
        if (slot != 0xFF)
            gBattleStruct->gimmick.triggerSpriteId = sMulti.spriteIds[slot];
        CustomGimmickSelect_RefreshTriggerSprites(battler);
    }

    return TRUE;
}

bool32 CustomGimmickSelect_Cycle(enum BattlerId battler, enum Move *moves, s8 delta, bool32 *outNeedsReload)
{
    u8 count = CustomGimmickSelect_GetCandidateCount(battler);
    enum Gimmick current;
    s32 curIdx = -1;
    s32 nextIdx;
    enum Gimmick nextGimmick;

    if (outNeedsReload != NULL)
        *outNeedsReload = FALSE;

    // Nothing to cycle when zero or one gimmick is usable.
    if (count < 2 || delta == 0)
        return FALSE;

    current = (enum Gimmick)gBattleStruct->gimmick.usableGimmick[battler];
    for (u8 i = 0; i < count; i++)
    {
        if (CustomGimmickSelect_GetCandidateAt(battler, i) == current)
        {
            curIdx = i;
            break;
        }
    }

    if (curIdx < 0)
        nextIdx = 0;
    else if (delta > 0)
        nextIdx = (curIdx + 1) % count;
    else
        nextIdx = (curIdx + count - 1) % count;

    nextGimmick = CustomGimmickSelect_GetCandidateAt(battler, (u8)nextIdx);
    return CustomGimmickSelect_SetSelected(battler, nextGimmick, moves, outNeedsReload);
}

bool32 CustomGimmickSelect_CreateTriggerSprites(enum BattlerId battler)
{
    u8 mask;
    u8 count;
    s32 xSlide, yDiff;
    u8 focusedSlot = 0;

    if (gBattleStruct == NULL || !IsOnPlayerSide(battler))
        return FALSE;

    mask = CustomGimmickSelect_GetMask(battler);
    count = CustomGimmickSelect_GetCandidateCount(battler);

    // Delegate single-gimmick battlers to the unmodified vanilla trigger sprite.
    if (count < 2)
    {
        if (sMulti.active)
            CustomGimmickSelect_DestroyTriggerSprites();
        return FALSE;
    }

    // Reuse existing candidate sprites when returning to the same battler/mask.
    if (sMulti.active && sMulti.battler == battler && sMulti.mask == mask)
    {
        for (u8 i = 0; i < sMulti.count; i++)
        {
            if (sMulti.spriteIds[i] != 0xFF)
                gSprites[sMulti.spriteIds[i]].tHide = FALSE;
        }
        CustomGimmickSelect_RefreshTriggerSprites(battler);
        return TRUE;
    }

    // Rebuild cleanly when switching battlers or candidate masks.
    CustomGimmickSelect_DestroyTriggerSprites();

    if (GetBattlerCoordsIndex(battler) == BATTLE_COORDS_DOUBLES)
    {
        xSlide = DOUBLES_CAND_POS_X_SLIDE;
        yDiff = DOUBLES_CAND_POS_Y_DIFF;
    }
    else
    {
        xSlide = SINGLES_CAND_POS_X_SLIDE;
        yDiff = SINGLES_CAND_POS_Y_DIFF;
    }

    sMulti.active = TRUE;
    sMulti.battler = battler;
    sMulti.mask = mask;
    sMulti.count = 0;

    for (u8 i = 0; i < CUSTOM_GIMMICK_MAX_CANDIDATES; i++)
        sMulti.spriteIds[i] = 0xFF;

    for (u32 g = GIMMICK_MEGA; g < GIMMICKS_COUNT && sMulti.count < CUSTOM_GIMMICK_MAX_CANDIDATES; g++)
    {
        enum Gimmick gimmick = (enum Gimmick)g;
        const struct GimmickInfo *info;
        u8 slot;
        u16 tag;
        struct SpriteSheet sheet;
        struct SpritePalette pal;
        struct SpriteTemplate tmpl;
        u8 spriteId;

        if (!(mask & (1u << g)))
            continue;

        info = &gGimmicksInfo[gimmick];
        if (info->triggerSheet == NULL || info->triggerPal == NULL || HasTrainerUsedGimmick(battler, gimmick))
            continue;

        slot = sMulti.count;
        tag = GetCandidateTag(slot);

        sheet.data = info->triggerSheet->data;
        sheet.size = info->triggerSheet->size;
        sheet.tag = tag;

        pal.data = info->triggerPal->data;
        pal.tag = tag;

        tmpl.tileTag = tag;
        tmpl.paletteTag = tag;
        tmpl.oam = &sOamData_CandTrigger;
        tmpl.anims = sAnimTable_CandTrigger;
        tmpl.images = NULL;
        tmpl.affineAnims = gDummySpriteAffineAnimTable;
        tmpl.callback = SpriteCb_CustomGimmickCandidate;

        LoadSpritePalette(&pal);
        if (GetSpriteTileStartByTag(tag) == 0xFFFF)
            LoadSpriteSheet(&sheet);

        spriteId = CreateSprite(&tmpl,
                                gSprites[gHealthboxSpriteIds[battler]].x - xSlide,
                                gSprites[gHealthboxSpriteIds[battler]].y - yDiff,
                                0);
        if (spriteId >= MAX_SPRITES)
            continue;

        gSprites[spriteId].tBattler = battler;
        gSprites[spriteId].tHide = FALSE;
        gSprites[spriteId].tSlotIndex = slot;
        gSprites[spriteId].tFocused = FALSE;

        sMulti.gimmicks[slot] = gimmick;
        sMulti.spriteIds[slot] = spriteId;
        if (gimmick == gBattleStruct->gimmick.usableGimmick[battler])
            focusedSlot = slot;
        sMulti.count++;
    }

    if (sMulti.count == 0)
    {
        CustomGimmickSelect_DestroyTriggerSprites();
        return FALSE;
    }

    for (u8 i = 0; i < sMulti.count; i++)
        gSprites[sMulti.spriteIds[i]].tTotalCount = sMulti.count;

    gBattleStruct->gimmick.triggerSpriteId = sMulti.spriteIds[focusedSlot];
    CustomGimmickSelect_RefreshTriggerSprites(battler);
    return TRUE;
}

void CustomGimmickSelect_RefreshTriggerSprites(enum BattlerId battler)
{
    enum Gimmick selected;

    if (!sMulti.active || sMulti.battler != battler || gBattleStruct == NULL)
        return;

    selected = (enum Gimmick)gBattleStruct->gimmick.usableGimmick[battler];
    for (u8 i = 0; i < sMulti.count; i++)
    {
        u8 spriteId = sMulti.spriteIds[i];
        enum Gimmick gimmick = (enum Gimmick)sMulti.gimmicks[i];
        bool32 isFocused = (gimmick == selected);
        bool32 zBlocked = (gimmick == GIMMICK_Z_MOVE && !gBattleStruct->zmove.viable);
        bool32 bright = isFocused && !zBlocked;
        u32 animId = (isFocused && gBattleStruct->gimmick.playerSelect && !zBlocked) ? 1 : 0;

        if (spriteId == 0xFF)
            continue;

        gSprites[spriteId].tFocused = isFocused;
        gSprites[spriteId].subpriority = isFocused ? 0 : 1;
        StartSpriteAnim(&gSprites[spriteId], animId);
        ApplyCandidatePaletteBrightness(i, gimmick, bright);

        if (isFocused)
            gBattleStruct->gimmick.triggerSpriteId = spriteId;
    }
}

bool32 CustomGimmickSelect_AreTriggerSpritesActive(void)
{
    return sMulti.active;
}

bool32 CustomGimmickSelect_IsTriggerBarMatchingBattler(enum BattlerId battler)
{
    return sMulti.active && sMulti.battler == battler;
}

bool32 CustomGimmickSelect_ChangeTriggerAnim(u32 spriteId, u32 animId)
{
    if (!sMulti.active)
        return FALSE;

    (void)spriteId;
    (void)animId;
    CustomGimmickSelect_RefreshTriggerSprites((enum BattlerId)sMulti.battler);
    return TRUE;
}

bool32 CustomGimmickSelect_HideTriggerSprites(void)
{
    if (!sMulti.active)
        return FALSE;

    for (u8 i = 0; i < sMulti.count; i++)
    {
        u8 spriteId = sMulti.spriteIds[i];
        if (spriteId != 0xFF)
        {
            StartSpriteAnim(&gSprites[spriteId], 0);
            gSprites[spriteId].tHide = TRUE;
        }
    }

    return TRUE;
}

bool32 CustomGimmickSelect_DestroyTriggerSprites(void)
{
    if (!sMulti.active)
        return FALSE;

    for (u8 i = 0; i < CUSTOM_GIMMICK_MAX_CANDIDATES; i++)
    {
        u16 tag = GetCandidateTag(i);
        u8 spriteId = sMulti.spriteIds[i];

        if (spriteId != 0xFF)
            DestroySprite(&gSprites[spriteId]);
        FreeSpritePaletteByTag(tag);
        FreeSpriteTilesByTag(tag);

        sMulti.spriteIds[i] = 0xFF;
        sMulti.gimmicks[i] = GIMMICK_NONE;
    }

    sMulti.active = FALSE;
    sMulti.battler = 0;
    sMulti.mask = 0;
    sMulti.count = 0;

    if (gBattleStruct != NULL)
        gBattleStruct->gimmick.triggerSpriteId = 0xFF;

    return TRUE;
}

#undef tBattler
#undef tHide
#undef tSlotIndex
#undef tTotalCount
#undef tFocused

#endif // CUSTOM_GIMMICK_SELECT
