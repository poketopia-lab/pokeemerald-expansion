#include "global.h"
#include "text.h"
#include "custom/kanji.h"

#if CUSTOM_FONT_MODE == CUSTOM_FONT_MODE_ROM_KANJI

/* Generated at build time by tools/custom_kanji/gen_kanji.py into build/assets/. */
#include "../build/assets/custom_kanji_glyphs.inc"

/*
 * 12x12 hollow box (with Emerald 1px drop shadow) used if an invalid kanji ID
 * reaches the renderer at runtime, preventing out-of-bounds ROM reads.
 * Each tile is 8 rows of 2bpp big-endian-swapped u16 matching DecompressGlyphTile.
 */
static const u16 sFallbackKanjiGlyph[CUSTOM_KANJI_GLYPH_U16S] = {
    /* Top-left 8x8 (rows 0..7, cols 0..7) */
    0x0000, 0x0000, 0x5555, 0xA84A, 0x004A, 0x004A, 0x004A, 0x004A,
    /* Top-right 8x8 (rows 0..7, cols 8..15) */
    0x0000, 0x0000, 0x0056, 0x006A, 0x006A, 0x006A, 0x006A, 0x006A,
    /* Bottom-left 8x8 (rows 8..15, cols 0..7) */
    0x004A, 0x004A, 0x004A, 0x5555, 0xAAAA, 0x0000, 0x0000, 0x0000,
    /* Bottom-right 8x8 (rows 8..15, cols 8..15) */
    0x006A, 0x006A, 0x006A, 0x0056, 0x00AA, 0x0000, 0x0000, 0x0000,
};

/*
 * PoC verification dialogue: mixes katakana, hiragana, 26 unique kanji,
 * line breaks (\n), and page clear (\p) within the 216x32px message box.
 */
static const u8 sText_KanjiPocMessage[] = _(
    "{JPN}ポケトピア対戦施設へようこそ！\n"
    "漢字表示と改行と影の確認です。\p"
    "選出画面の構築・特性・持ち物も\n"
    "文字化けなしで読めます。\p$");

static u8 GetKanjiHeightForFont(u8 fontId)
{
    // Clamp height to each font's vertical budget so bottom rows never clip or corrupt neighbors.
    switch (fontId)
    {
    case FONT_SMALL:
    case FONT_SMALL_NARROW:
    case FONT_SMALL_NARROWER:
        return 12;
    case FONT_SHORT:
    case FONT_SHORT_COPY_1:
    case FONT_SHORT_COPY_2:
    case FONT_SHORT_COPY_3:
    case FONT_SHORT_NARROW:
    case FONT_SHORT_NARROWER:
        return 14;
    default:
        return 15;
    }
}

u16 CustomKanji_DecodeId(u8 hi, u8 lo)
{
    u32 id;

    // Reject bytes outside the control-code-safe range [0x01, 0xB0].
    if (hi < CUSTOM_KANJI_BYTE_MIN || hi > CUSTOM_KANJI_BYTE_MAX)
        return CUSTOM_KANJI_INVALID_ID;
    if (lo < CUSTOM_KANJI_BYTE_MIN || lo > CUSTOM_KANJI_BYTE_MAX)
        return CUSTOM_KANJI_INVALID_ID;

    // Convert base-176 payload pair to 0-based index and verify table bounds.
    id = ((u32)(hi - CUSTOM_KANJI_BYTE_MIN) * CUSTOM_KANJI_BASE) + (u32)(lo - CUSTOM_KANJI_BYTE_MIN);
    if (id >= sCustomKanjiGlyphCount)
        return CUSTOM_KANJI_INVALID_ID;

    // Valid table index guaranteed < sCustomKanjiGlyphCount.
    return (u16)id;
}

u16 CustomKanji_GetGlyphCount(void)
{
    // Returns compile-time count generated alongside sCustomKanjiGlyphs.
    return sCustomKanjiGlyphCount;
}

void CustomKanji_DecompressGlyph(u8 hi, u8 lo, u8 fontId)
{
    const u16 *glyph;
    u16 id = CustomKanji_DecodeId(hi, lo);

    // Select valid glyph table entry or fall back to visible placeholder box.
    if (id == CUSTOM_KANJI_INVALID_ID)
    {
        glyph = sFallbackKanjiGlyph;
        gCurGlyph.width = 12;
    }
    else
    {
        glyph = &sCustomKanjiGlyphs[(u32)id * CUSTOM_KANJI_GLYPH_U16S];
        gCurGlyph.width = sCustomKanjiGlyphWidths[id];
    }

    // Expand all four 8x8 2bpp tiles into the 16x16 4bpp active glyph buffer.
    DecompressGlyphTile(glyph + 0,  gCurGlyph.gfxBufferTop);
    DecompressGlyphTile(glyph + 8,  gCurGlyph.gfxBufferTop + 8);
    DecompressGlyphTile(glyph + 16, gCurGlyph.gfxBufferBottom);
    DecompressGlyphTile(glyph + 24, gCurGlyph.gfxBufferBottom + 8);
    gCurGlyph.height = GetKanjiHeightForFont(fontId);
}

u32 CustomKanji_GetGlyphWidth(u8 hi, u8 lo, u8 fontId)
{
    u16 id = CustomKanji_DecodeId(hi, lo);

    // Unused until per-font scaled kanji tables exist.
    (void)fontId;

    // Fallback width matches sFallbackKanjiGlyph when ID is invalid.
    if (id == CUSTOM_KANJI_INVALID_ID)
        return 12;

    // Valid glyph advance width in pixels.
    return sCustomKanjiGlyphWidths[id];
}

const u8 *CustomKanji_GetPocMessage(void)
{
    // Returns static ROM string with mixed kana and kanji for PoC verification.
    return sText_KanjiPocMessage;
}

#endif // CUSTOM_FONT_MODE == CUSTOM_FONT_MODE_ROM_KANJI
