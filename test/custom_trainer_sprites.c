#include "global.h"
#include "data.h"
#include "trainer.h"
#include "constants/trainers.h"
#include "test/test.h"

#if CUSTOM_TRAINER_SPRITES

TEST("CustomTrainerSprites: all imported front pics are registered and non-NULL")
{
    u32 picId;

    EXPECT_EQ(TRAINER_PIC_COUNT, TRAINER_PIC_CUSTOM_COUNT);
    EXPECT_GT(TRAINER_PIC_CUSTOM_COUNT, TRAINER_PIC_COUNT_VANILLA);
    EXPECT_EQ(TRAINER_PIC_CUSTOM_COUNT - TRAINER_PIC_COUNT_VANILLA, 137);

    for (picId = TRAINER_PIC_CUSTOM_FIRST; picId < TRAINER_PIC_CUSTOM_COUNT; picId++)
    {
        enum TrainerPicID id = (enum TrainerPicID)picId;
        EXPECT_EQ(SanitizeFrontTrainerPic(id), id);
        EXPECT(gTrainerPicInfo[id].frontPic != NULL);
        EXPECT(GetTrainerFrontPicData(id) != NULL);
        EXPECT(GetTrainerFrontPicPalette(id) != NULL);
        EXPECT_EQ(GetTrainerPicTag(id, TRUE), picId);
    }
}

TEST("CustomTrainerSprites: key regional and converted sprites resolve cleanly")
{
    static const enum TrainerPicID sSamplePics[] = {
        TRAINER_PIC_CUSTOM_JOHTO_FALKNER,
        TRAINER_PIC_CUSTOM_JOHTO_WHITNEY,
        TRAINER_PIC_CUSTOM_JOHTO_JASMINE,
        TRAINER_PIC_CUSTOM_JOHTO_MORTY,
        TRAINER_PIC_CUSTOM_JOHTO_KAREN,
        TRAINER_PIC_CUSTOM_JOHTO_RED,
        TRAINER_PIC_CUSTOM_SINNOH_CYNTHIA,
        TRAINER_PIC_CUSTOM_UNOVA_CILAN,
        TRAINER_PIC_CUSTOM_KALOS_DIANTHA,
        TRAINER_PIC_CUSTOM_ALOLA_KUKUI,
        TRAINER_PIC_CUSTOM_GALAR_LEON,
        TRAINER_PIC_CUSTOM_PALDEA_IONO,
        TRAINER_PIC_CUSTOM_RIVAL_SILVER,
        TRAINER_PIC_CUSTOM_TEAM_FLARE_LYSANDRE,
        TRAINER_PIC_CUSTOM_MISC_ETHAN,
        TRAINER_PIC_CUSTOM_MISC_LYRA,
    };
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sSamplePics); i++)
    {
        enum TrainerPicID id = sSamplePics[i];
        EXPECT_GE((u32)id, (u32)TRAINER_PIC_CUSTOM_FIRST);
        EXPECT_LT((u32)id, (u32)TRAINER_PIC_CUSTOM_COUNT);
        EXPECT(GetTrainerFrontPicData(id) != NULL);
        EXPECT(GetTrainerFrontPicPalette(id) != NULL);
    }
}

TEST("CustomTrainerSprites: 8 imported protagonist back pics resolve cleanly")
{
    static const enum TrainerPicID sProtagonistBackPics[] = {
        TRAINER_PIC_CUSTOM_MISC_CALEM,
        TRAINER_PIC_CUSTOM_MISC_DAWN,
        TRAINER_PIC_CUSTOM_MISC_ETHAN,
        TRAINER_PIC_CUSTOM_MISC_HILBERT,
        TRAINER_PIC_CUSTOM_MISC_HILDA,
        TRAINER_PIC_CUSTOM_MISC_LUCAS,
        TRAINER_PIC_CUSTOM_MISC_LYRA,
        TRAINER_PIC_CUSTOM_MISC_SERENA,
    };
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sProtagonistBackPics); i++)
    {
        enum TrainerPicID id = sProtagonistBackPics[i];
        EXPECT_EQ(SanitizeBackTrainerPic(id), id);
        EXPECT(gTrainerPicInfo[id].backPic != NULL);
        EXPECT_EQ(GetTrainerBackPicCoords(id)->y_offset, 5);
        EXPECT(GetTrainerBackPicImage(id)->data != NULL);
        EXPECT(GetTrainerBackPicPalette(id) != NULL);
        EXPECT(GetTrainerBackPicAnims(id) != NULL);
    }
}

#endif // CUSTOM_TRAINER_SPRITES
