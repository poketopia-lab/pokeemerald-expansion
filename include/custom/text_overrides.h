#ifndef GUARD_CUSTOM_TEXT_OVERRIDES_H
#define GUARD_CUSTOM_TEXT_OVERRIDES_H

/*
 * Font rendering mode selector (integer macros for #if evaluation).
 * 0: Vanilla pokeemerald-expansion text rendering.
 * 1: In-ROM custom kanji subset via 4-byte EXT_CTRL_CODE_KANJI sequence.
 * 2: Reserved for mGBA host-side text/UI rendering.
 */
#define CUSTOM_FONT_MODE_VANILLA    0
#define CUSTOM_FONT_MODE_ROM_KANJI  1
#define CUSTOM_FONT_MODE_MGBA_HOST  2

#ifndef CUSTOM_FONT_MODE
#define CUSTOM_FONT_MODE            CUSTOM_FONT_MODE_ROM_KANJI
#endif

#endif // GUARD_CUSTOM_TEXT_OVERRIDES_H
