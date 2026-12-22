#ifndef GUARD_CUSTOM_KANJI_H
#define GUARD_CUSTOM_KANJI_H

#include "config/text.h"

/*
 * 4-byte extended control sequence for in-ROM kanji:
 *   0xFC (EXT_CTRL_CODE_BEGIN), 0x1D (EXT_CTRL_CODE_KANJI), <hi>, <lo>
 *
 * Byte range invariant for <hi> and <lo>:
 *   Both bytes are encoded in [0x01, 0xB0] (base 176, 30,976 slots max).
 *   This guarantees neither byte can collide with:
 *     - 0x00 (CHAR_SPACE / NUL)
 *     - 0xBB..0xEE (ASCII A-Z / a-z touched by StringCopyUppercase)
 *     - 0xF0..0xFF (control codes, prompts, CHAR_NEWLINE 0xFE, EOS 0xFF)
 */
#define EXT_CTRL_CODE_KANJI         0x1D
#define CUSTOM_KANJI_BYTE_MIN       0x01
#define CUSTOM_KANJI_BYTE_MAX       0xB0
#define CUSTOM_KANJI_BASE           176u
#define CUSTOM_KANJI_GLYPH_U16S     32u
#define CUSTOM_KANJI_INVALID_ID     0xFFFFu

#if CUSTOM_FONT_MODE == CUSTOM_FONT_MODE_ROM_KANJI

/*
 * Decodes a 2-byte kanji payload (<hi>, <lo>) into a 0-based glyph table index.
 *
 * Params:
 *   hi - High payload byte expected in [CUSTOM_KANJI_BYTE_MIN, CUSTOM_KANJI_BYTE_MAX].
 *   lo - Low payload byte expected in [CUSTOM_KANJI_BYTE_MIN, CUSTOM_KANJI_BYTE_MAX].
 * Returns:
 *   0-based kanji glyph index when within bounds; CUSTOM_KANJI_INVALID_ID if either
 *   byte is out of the safe payload range or the decoded ID exceeds the built table.
 * Preconditions: None.
 * Postconditions: Return value < CustomKanji_GetGlyphCount() whenever != CUSTOM_KANJI_INVALID_ID.
 */
u16 CustomKanji_DecodeId(u8 hi, u8 lo);

/*
 * Returns the number of registered kanji glyphs compiled into the current ROM.
 *
 * Returns:
 *   Total glyph count (>= 1 when PoC strings are present; 0 only if no kanji were registered).
 */
u16 CustomKanji_GetGlyphCount(void);

/*
 * Decompresses the 16x16 2bpp kanji glyph for (<hi>, <lo>) into gCurGlyph using
 * the active text printer color lookup table.
 *
 * Params:
 *   hi     - High payload byte of EXT_CTRL_CODE_KANJI.
 *   lo     - Low payload byte of EXT_CTRL_CODE_KANJI.
 *   fontId - Active FONT_* id used to clamp vertical glyph height to window line height.
 * Error / fallback behavior:
 *   If (<hi>, <lo>) does not map to a valid glyph ID, fills gCurGlyph with a visible
 *   hollow fallback box (12x12) instead of reading out of bounds.
 * Preconditions: GenerateFontHalfRowLookupTable has been called for the active text color.
 * Postconditions: gCurGlyph.gfxBufferTop, gCurGlyph.gfxBufferBottom, width, and height are set.
 */
void CustomKanji_DecompressGlyph(u8 hi, u8 lo, u8 fontId);

/*
 * Returns the horizontal pixel advance width for the kanji encoded by (<hi>, <lo>).
 *
 * Params:
 *   hi     - High payload byte of EXT_CTRL_CODE_KANJI.
 *   lo     - Low payload byte of EXT_CTRL_CODE_KANJI.
 *   fontId - Active FONT_* id (reserved for per-font metrics; currently uniform 12-13px).
 * Returns:
 *   Pixel width in [1, 16]; returns fallback width (12) for invalid IDs.
 */
u32 CustomKanji_GetGlyphWidth(u8 hi, u8 lo, u8 fontId);

/*
 * Returns the PoC Japanese dialogue string containing hiragana, katakana, and kanji
 * for mGBA runtime verification in the opening Birch speech dialogue window.
 *
 * Returns:
 *   Pointer to EOS-terminated ROM string encoded with {JPN} and EXT_CTRL_CODE_KANJI.
 */
const u8 *CustomKanji_GetPocMessage(void);

#endif // CUSTOM_FONT_MODE == CUSTOM_FONT_MODE_ROM_KANJI

#endif // GUARD_CUSTOM_KANJI_H
