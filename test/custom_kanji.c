#include "global.h"
#include "string_util.h"
#include "text.h"
#include "custom/kanji.h"
#include "test/test.h"

#if CUSTOM_FONT_MODE == CUSTOM_FONT_MODE_ROM_KANJI

TEST("Custom kanji EXT_CTRL_CODE_KANJI length and safe byte encoding")
{
    const u8 *poc = CustomKanji_GetPocMessage();
    u32 kanjiSeen = 0;

    EXPECT_EQ(GetExtCtrlCodeLength(EXT_CTRL_CODE_KANJI), 3);
    EXPECT_GE(CustomKanji_GetGlyphCount(), 20);

    for (u32 i = 0; poc[i] != EOS; )
    {
        if (poc[i] == EXT_CTRL_CODE_BEGIN)
        {
            u8 code = poc[i + 1];
            if (code == EXT_CTRL_CODE_KANJI)
            {
                u8 hi = poc[i + 2];
                u8 lo = poc[i + 3];

                // Verify payload bytes stay inside control-code-safe and case-safe range.
                EXPECT_GE(hi, CUSTOM_KANJI_BYTE_MIN);
                EXPECT_LE(hi, CUSTOM_KANJI_BYTE_MAX);
                EXPECT_GE(lo, CUSTOM_KANJI_BYTE_MIN);
                EXPECT_LE(lo, CUSTOM_KANJI_BYTE_MAX);
                EXPECT_NE(CustomKanji_DecodeId(hi, lo), CUSTOM_KANJI_INVALID_ID);
                kanjiSeen++;
            }
            i += 1 + GetExtCtrlCodeLength(code);
        }
        else
        {
            i++;
        }
    }

    EXPECT_GE(kanjiSeen, 20);
}

TEST("Custom kanji survives StringExpandPlaceholders and measures within dialogue box")
{
    u8 expanded[256];
    static const u8 templateStr[] = _("{JPN}{STR_VAR_1}の対戦施設へようこそ！");

    StringCopy(gStringVar1, COMPOUND_STRING("ポケトピア"));
    StringExpandPlaceholders(expanded, templateStr);

    // Every line (between \n / \p) of the PoC dialogue must fit inside the 216px message window.
    for (u32 line = 1; line <= 4; line++)
    {
        s32 w = GetStringLineWidth(FONT_NORMAL, CustomKanji_GetPocMessage(), 0, line, 128);
        EXPECT_GT(w, 80);
        EXPECT_LE(w, 216);
    }
    EXPECT_GT(GetStringWidth(FONT_NORMAL, expanded, 0), 80);
    EXPECT_LE(GetStringWidth(FONT_NORMAL, expanded, 0), 216);
}

TEST("Custom kanji StripExtCtrlCodes and StringCompareWithoutExtCtrlCodes stay synchronized")
{
    u8 buf[64];
    static const u8 withKanji[] = _("{JPN}あ漢字い$");
    static const u8 kanaOnly[]  = _("{JPN}あい$");

    EXPECT_EQ(StringCompareWithoutExtCtrlCodes(withKanji, kanaOnly), 0);

    StringCopy(buf, withKanji);
    StripExtCtrlCodes(buf);
    EXPECT_EQ(buf[0], 0x01); // あ
    EXPECT_EQ(buf[1], 0x02); // い
    EXPECT_EQ(buf[2], EOS);
}

TEST("Custom kanji decompression renders pixels and rejects invalid IDs safely")
{
    static const u8 sampleKanji[] = _("戦");
    union TextColor color = {
        .background = 1,
        .foreground = 2,
        .shadow = 3,
        .accent = 1,
    };
    u32 nonBgWords = 0;

    EXPECT_EQ(sampleKanji[0], EXT_CTRL_CODE_BEGIN);
    EXPECT_EQ(sampleKanji[1], EXT_CTRL_CODE_KANJI);

    GenerateFontHalfRowLookupTable(color);
    CustomKanji_DecompressGlyph(sampleKanji[2], sampleKanji[3], FONT_NORMAL);

    EXPECT_GE(gCurGlyph.width, 12);
    EXPECT_LE(gCurGlyph.width, 14);
    EXPECT_EQ(gCurGlyph.height, 15);

    for (u32 i = 0; i < 16; i++)
    {
        if (gCurGlyph.gfxBufferTop[i] != 0x11111111)
            nonBgWords++;
        if (gCurGlyph.gfxBufferBottom[i] != 0x11111111)
            nonBgWords++;
    }
    EXPECT_GT(nonBgWords, 4);

    // Out-of-range payloads must clamp cleanly to the fallback box without crashing.
    EXPECT_EQ(CustomKanji_DecodeId(0xFF, 0x01), CUSTOM_KANJI_INVALID_ID);
    EXPECT_EQ(CustomKanji_DecodeId(0xB0, 0xB0), CUSTOM_KANJI_INVALID_ID);
    EXPECT_EQ(CustomKanji_GetGlyphWidth(0xFF, 0xFF, FONT_NORMAL), 12);
    CustomKanji_DecompressGlyph(0xFF, 0xFF, FONT_SMALL);
    EXPECT_EQ(gCurGlyph.width, 12);
    EXPECT_EQ(gCurGlyph.height, 12);
}

#endif // CUSTOM_FONT_MODE == CUSTOM_FONT_MODE_ROM_KANJI
