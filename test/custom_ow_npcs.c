#include "global.h"
#include "event_object_movement.h"
#include "sprite.h"
#include "constants/event_objects.h"
#include "test/test.h"

#if CUSTOM_OVERWORLD_NPCS

TEST("CustomOwNpcs: all 154 imported overworld trainer NPCs are registered")
{
    u32 gfxId;

    EXPECT_EQ(NUM_OBJ_EVENT_GFX - OBJ_EVENT_GFX_CUSTOM_FIRST, OBJ_EVENT_GFX_CUSTOM_COUNT);
    EXPECT_EQ(OBJ_EVENT_GFX_CUSTOM_COUNT, 154);

    for (gfxId = OBJ_EVENT_GFX_CUSTOM_FIRST; gfxId < NUM_OBJ_EVENT_GFX; gfxId++)
    {
        const struct ObjectEventGraphicsInfo *info = GetObjectEventGraphicsInfo(gfxId);
        EXPECT(info != NULL);
        EXPECT_EQ(info->width, 16);
        EXPECT_EQ(info->height, 32);
        EXPECT_EQ(info->size, 256);
        EXPECT_EQ((u32)info->paletteSlot, PALSLOT_NPC_SPECIAL);
        EXPECT(info->images != NULL);
        EXPECT(info->images[0].data != NULL);
        EXPECT_GE(info->paletteTag, OBJ_EVENT_PAL_TAG_CUSTOM_OW_FIRST);
        EXPECT_LE(info->paletteTag, OBJ_EVENT_PAL_TAG_CUSTOM_OW_LAST);
    }
}

TEST("CustomOwNpcs: key regional NPCs resolve graphics info and palettes")
{
    static const u16 sSampleGfx[] = {
        OBJ_EVENT_GFX_CUSTOM_JOHTO_RED,
        OBJ_EVENT_GFX_CUSTOM_KANTO_BLUE,
        OBJ_EVENT_GFX_CUSTOM_SINNOH_CYNTHIA,
        OBJ_EVENT_GFX_CUSTOM_KALOS_DIANTHA,
        OBJ_EVENT_GFX_CUSTOM_ALOLA_KUKUI,
        OBJ_EVENT_GFX_CUSTOM_GALAR_LEON,
        OBJ_EVENT_GFX_CUSTOM_PALDEA_BRASSIUS,
        OBJ_EVENT_GFX_CUSTOM_PALDEA_IONO,
        OBJ_EVENT_GFX_CUSTOM_RIVAL_SILVER,
        OBJ_EVENT_GFX_CUSTOM_TEAM_GALACTIC_CYRUS,
    };
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sSampleGfx); i++)
    {
        const struct ObjectEventGraphicsInfo *info = GetObjectEventGraphicsInfo(sSampleGfx[i]);
        EXPECT(info != NULL);
        EXPECT(info->images != NULL);
        FreeAllSpritePalettes();
        EXPECT_NE(LoadObjectEventPalette(info->paletteTag), 0xFF);
    }
    FreeAllSpritePalettes();
}

#endif // CUSTOM_OVERWORLD_NPCS
