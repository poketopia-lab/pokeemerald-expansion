#!/usr/bin/env python3
"""Build-time kanji auto-detector, boundary checker, and 2bpp glyph generator.

Scans allowed custom text sources for Japanese kanji (and fullwidth JP punctuation
absent from base charmap.txt), enforces a kanji-prohibition boundary on fixed-size
name/save/link tables, and generates:
  1. build/assets/charmap_kanji.txt       (base charmap + FC 1D <hi> <lo> mappings)
  2. build/assets/custom_kanji_glyphs.inc (16x16 2bpp tile data + pixel widths)

No third-party font binary or pre-extracted glyph asset is committed to the repo;
glyphs are rasterized locally at build time from a system open-source font.
"""

from __future__ import annotations

import argparse
import glob
import os
import re
import sys
from pathlib import Path
from typing import Iterable

from PIL import Image, ImageDraw, ImageFont

EXT_CTRL_BEGIN = 0xFC
EXT_CTRL_KANJI = 0x1D
BYTE_MIN = 0x01
BASE = 176  # 0x01..0xB0 avoids 0x00, ASCII A-Z/a-z (0xBB..0xEE), and 0xF0..0xFF.
MAX_KANJI = BASE * BASE  # 30,976 slots

DEFAULT_ALLOWED_GLOBS = (
    "src/custom_*.c",
    "test/custom_*.c",
    "data/scripts/custom_*.inc",
    "data/text/custom_*.inc",
)

# Fixed-size save/link/name/EasyChat sources where 4-byte kanji must never appear.
DEFAULT_PROHIBITED_GLOBS = (
    "src/data/pokemon/species_info/*.h",
    "src/data/easy_chat/*.h",
    "src/naming_screen.c",
    "src/quickstart.c",
    "src/pokemon_storage_system.c",
)

DEFAULT_FONT_CANDIDATES = (
    "/usr/share/fonts/opentype/ipaexfont-gothic/ipaexg.ttf",
    "/usr/share/fonts/opentype/ipafont-gothic/ipag.ttf",
    "/usr/share/fonts/truetype/fonts-japanese-gothic.ttf",
)

# Match C/asm string literals (handles escaped quotes).
STRING_LITERAL_RE = re.compile(r'"((?:[^"\\]|\\.)*)"')
# Match single-character entries in base charmap.txt, e.g. 'あ' = 01
CHARMAP_CHAR_RE = re.compile(r"^\s*'(.)'\s*=", re.MULTILINE)


def is_kanji(ch: str) -> bool:
    """Return True if ch is a CJK Unified Ideograph or CJK compatibility ideograph.

    Args:
        ch: Single Unicode character.

    Returns:
        True for kanji codepoints; False otherwise.
    """
    cp = ord(ch)
    return (
        0x4E00 <= cp <= 0x9FFF
        or 0x3400 <= cp <= 0x4DBF
        or 0xF900 <= cp <= 0xFAFF
        or ch == "々"
    )


def is_extra_jp_symbol(ch: str) -> bool:
    """Return True for common JP punctuation not mapped in upstream charmap.txt.

    Args:
        ch: Single Unicode character.

    Returns:
        True for supported extra punctuation; False otherwise.
    """
    return ch in {"、", "・", "「", "」", "『", "』", "（", "）", "〜", "％"}


def strip_c_and_asm_comments(text: str, is_inc: bool) -> str:
    """Remove comments before scanning string literals to avoid false positives.

    Args:
        text: File content as UTF-8 text.
        is_inc: True for gas/preproc .inc files where '@' starts line comments.

    Returns:
        Text with comment contents replaced by spaces (preserving line numbers).
    """
    # Replace /* ... */ preserving newlines so line numbers stay accurate.
    def _keep_newlines(match: re.Match[str]) -> str:
        return "\n" * match.group(0).count("\n")

    if not is_inc:
        text = re.sub(r"/\*.*?\*/", _keep_newlines, text, flags=re.DOTALL)
        text = re.sub(r"//[^\n]*", "", text)
    else:
        # Remove @ comments outside quotes on each line.
        out_lines = []
        for line in text.splitlines():
            in_quote = False
            escaped = False
            cut = len(line)
            for idx, c in enumerate(line):
                if escaped:
                    escaped = False
                    continue
                if c == "\\":
                    escaped = True
                    continue
                if c == '"':
                    in_quote = not in_quote
                elif c == "@" and not in_quote:
                    cut = idx
                    break
            out_lines.append(line[:cut])
        text = "\n".join(out_lines)
    return text


def expand_globs(repo_root: Path, patterns: Iterable[str]) -> list[Path]:
    """Expand relative glob patterns under repo_root in deterministic sorted order.

    Args:
        repo_root: Repository root directory.
        patterns: Relative glob patterns.

    Returns:
        Sorted list of unique existing file Paths.
    """
    found: set[Path] = set()
    for pat in patterns:
        for match in glob.glob(str(repo_root / pat)):
            p = Path(match)
            if p.is_file():
                found.add(p)
    return sorted(found)


def check_prohibited_boundary(paths: Iterable[Path]) -> list[str]:
    """Verify no kanji appears inside string literals of kanji-prohibited files.

    Args:
        paths: Files belonging to the save/nickname/EasyChat/naming boundary.

    Returns:
        List of violation messages ("path:line: char ..."); empty if clean.
    """
    violations: list[str] = []
    for path in paths:
        raw = path.read_text(encoding="utf-8", errors="ignore")
        cleaned = strip_c_and_asm_comments(raw, path.suffix in {".inc", ".s"})
        for lineno, line in enumerate(cleaned.splitlines(), start=1):
            for lit in STRING_LITERAL_RE.findall(line):
                for ch in lit:
                    if is_kanji(ch):
                        violations.append(
                            f"{path}:{lineno}: prohibited kanji '{ch}' (U+{ord(ch):04X}) in fixed-size/save boundary"
                        )
    return violations


def load_base_charmap_chars(charmap_path: Path) -> set[str]:
    """Read characters already mapped in base charmap.txt to avoid duplicate keys.

    Args:
        charmap_path: Path to upstream charmap.txt.

    Returns:
        Set of single characters already defined in charmap.txt.
    """
    text = charmap_path.read_text(encoding="utf-8")
    return set(CHARMAP_CHAR_RE.findall(text))


def collect_used_glyphs(paths: Iterable[Path], base_chars: set[str]) -> list[str]:
    """Collect sorted unique kanji and extra JP punctuation used in allowed sources.

    Args:
        paths: Allowed custom source/script files.
        base_chars: Characters already mapped by base charmap.txt.

    Returns:
        Deterministically sorted list of characters needing EXT_CTRL_CODE_KANJI entries.
    """
    used: set[str] = set()
    for path in paths:
        raw = path.read_text(encoding="utf-8", errors="ignore")
        cleaned = strip_c_and_asm_comments(raw, path.suffix in {".inc", ".s"})
        for lit in STRING_LITERAL_RE.findall(cleaned):
            for ch in lit:
                if ch in base_chars:
                    continue
                if is_kanji(ch) or is_extra_jp_symbol(ch):
                    used.add(ch)
    return sorted(used, key=ord)


def resolve_font_path(explicit_font: str | None) -> Path:
    """Locate an open-source Japanese font file for local glyph rasterization.

    Args:
        explicit_font: CLI --font path, or None to check env/system defaults.

    Returns:
        Existing Path to a TrueType/OpenType font file.

    Raises:
        FileNotFoundError: If no usable font file exists.
    """
    candidates: list[str] = []
    if explicit_font:
        candidates.append(explicit_font)
    env_font = os.environ.get("CUSTOM_KANJI_FONT")
    if env_font:
        candidates.append(env_font)
    candidates.extend(DEFAULT_FONT_CANDIDATES)

    for c in candidates:
        p = Path(c)
        if p.is_file():
            return p
    raise FileNotFoundError(
        "No usable Japanese font found. Set CUSTOM_KANJI_FONT or pass --font "
        f"(checked: {', '.join(candidates)})"
    )


def encode_kanji_id(index: int) -> tuple[int, int]:
    """Encode a 0-based kanji index into control-code-safe (<hi>, <lo>) bytes.

    Args:
        index: 0-based index in [0, MAX_KANJI).

    Returns:
        Tuple (hi, lo) with both values in [0x01, 0xB0].

    Raises:
        ValueError: If index is outside [0, MAX_KANJI).
    """
    if index < 0 or index >= MAX_KANJI:
        raise ValueError(f"Kanji index out of range: {index} (max {MAX_KANJI})")
    hi = BYTE_MIN + (index // BASE)
    lo = BYTE_MIN + (index % BASE)
    return hi, lo


def rasterize_glyph_2bpp(ch: str, font: ImageFont.FreeTypeFont) -> tuple[list[int], int]:
    """Rasterize one character into Emerald's 4-tile 16x16 2bpp u16 layout with shadow.

    Uses monochrome 1-bit rendering at 12px and applies Emerald's exact 3-neighbor
    drop shadow ((x+1, y), (x, y+1), (x+1, y+1)) so glyphs align with FONT_NORMAL
    Japanese kana rows (y=2..13).

    Args:
        ch: Single Unicode character to render.
        font: Loaded Pillow FreeTypeFont (12px).

    Returns:
        Tuple (tile_words, advance_width):
          - tile_words: 32 u16 integers matching DecompressGlyphTile tile order.
          - advance_width: Horizontal pixel width in [8, 14].
    """
    # Render monochrome foreground onto a temporary 16x16 grid.
    canvas = Image.new("L", (16, 16), 0)
    draw = ImageDraw.Draw(canvas)
    draw.fontmode = "1"
    bbox = draw.textbbox((0, 0), ch, font=font)
    gw = max(0, bbox[2] - bbox[0])
    gh = max(0, bbox[3] - bbox[1])

    # Center narrow punctuation (e.g., '・') horizontally; align kanji left at x=0, y=2.
    if ch in {"・", "、"}:
        ox = max(0, (8 - gw) // 2)
        oy = max(1, (12 - gh) // 2 + 1)
    else:
        ox = 0
        oy = max(1, 2 + max(0, (11 - gh) // 2))

    draw.text((ox - bbox[0], oy - bbox[1]), ch, fill=255, font=font)

    # Build 16x16 2bpp index buffer: 0=bg, 1=fg, 2=shadow.
    grid = [[0] * 16 for _ in range(16)]
    max_x = 0
    for y in range(15):
        for x in range(15):
            if canvas.getpixel((x, y)) > 127:
                grid[y][x] = 1
                if x > max_x:
                    max_x = x

    # Add Emerald's 1px right/down/diagonal shadow where pixels are still background.
    for y in range(14):
        for x in range(14):
            if grid[y][x] == 1:
                for dy, dx in ((0, 1), (1, 0), (1, 1)):
                    if grid[y + dy][x + dx] == 0:
                        grid[y + dy][x + dx] = 2

    # Pack 4 tiles of 8x8 into 32 little-endian u16 words (same layout as .latfont).
    tile_words: list[int] = []
    for tile_y in (0, 8):
        for tile_x in (0, 8):
            for row in range(8):
                y = tile_y + row
                p = grid[y][tile_x : tile_x + 8]
                b0 = (p[0] << 6) | (p[1] << 4) | (p[2] << 2) | p[3]
                b1 = (p[4] << 6) | (p[5] << 4) | (p[6] << 2) | p[7]
                # DecompressGlyphTile maps (temp >> 8) to pixels 0..3 and (temp & 0xFF) to 4..7.
                tile_words.append((b0 << 8) | b1)

    # Determine clean advance width (punctuation stays compact; kanji gets 13px).
    if ch in {"・", "、"}:
        advance = max(8, min(10, max_x + 3))
    else:
        advance = max(12, min(14, max_x + 2))
    return tile_words, advance


def write_if_changed(path: Path, content: str) -> bool:
    """Write UTF-8 text to path only if missing or content differs.

    Args:
        path: Output file path.
        content: New file contents.

    Returns:
        True if file was created/updated; False if unchanged.
    """
    path.parent.mkdir(parents=True, exist_ok=True)
    if path.is_file() and path.read_text(encoding="utf-8") == content:
        return False
    path.write_text(content, encoding="utf-8")
    return True


def run_boundary_selftest() -> int:
    """Verify the kanji-prohibition detector rejects a synthetic kanji fixture.

    Returns:
        0 if the self-test detects the injected violation; 1 otherwise.
    """
    import tempfile

    with tempfile.TemporaryDirectory() as tmp:
        bad_file = Path(tmp) / "species_bad.h"
        bad_file.write_text('static const u8 sName[] = _("ピカ漢字");\n', encoding="utf-8")
        violations = check_prohibited_boundary([bad_file])
        if len(violations) != 2:
            print(f"SELFTEST FAILED: expected 2 violations, got {violations}", file=sys.stderr)
            return 1
        good_file = Path(tmp) / "species_good.h"
        good_file.write_text('// コメント内の漢字は無視する\nstatic const u8 sName[] = _("ピカチュウ");\n', encoding="utf-8")
        if check_prohibited_boundary([good_file]):
            print("SELFTEST FAILED: false positive on comment/kana", file=sys.stderr)
            return 1
    print("Kanji boundary checker selftest PASSED (2/2 forbidden kanji caught, 0 false positives).")
    return 0


def main() -> int:
    """CLI entry point for generating charmap_kanji.txt and custom_kanji_glyphs.inc."""
    parser = argparse.ArgumentParser(description="Generate in-ROM kanji charmap and 2bpp glyph table.")
    parser.add_argument("--repo-root", type=Path, default=Path("."), help="Repository root directory")
    parser.add_argument("--base-charmap", type=Path, default=Path("charmap.txt"), help="Upstream charmap.txt path")
    parser.add_argument("--out-charmap", type=Path, default=Path("build/assets/charmap_kanji.txt"))
    parser.add_argument("--out-inc", type=Path, default=Path("build/assets/custom_kanji_glyphs.inc"))
    parser.add_argument("--font", type=str, default=None, help="Open-source TTF/OTF path for 12px rasterization")
    parser.add_argument("--verify-boundary-selftest", action="store_true", help="Run negative/positive boundary self-test")
    args = parser.parse_args()

    if args.verify_boundary_selftest:
        return run_boundary_selftest()

    repo_root = args.repo_root.resolve()
    base_charmap = (repo_root / args.base_charmap).resolve() if not args.base_charmap.is_absolute() else args.base_charmap

    # 1. Enforce kanji-prohibition boundary on fixed-size save/name/EasyChat files.
    prohibited_files = expand_globs(repo_root, DEFAULT_PROHIBITED_GLOBS)
    violations = check_prohibited_boundary(prohibited_files)
    if violations:
        for v in violations[:20]:
            print(f"ERROR: {v}", file=sys.stderr)
        print(f"Kanji boundary check failed with {len(violations)} violation(s).", file=sys.stderr)
        return 1

    # 2. Auto-detect unique kanji in allowed custom sources.
    base_chars = load_base_charmap_chars(base_charmap)
    allowed_files = expand_globs(repo_root, DEFAULT_ALLOWED_GLOBS)
    glyph_chars = collect_used_glyphs(allowed_files, base_chars)

    if len(glyph_chars) > MAX_KANJI:
        print(f"ERROR: Too many unique kanji ({len(glyph_chars)} > {MAX_KANJI}).", file=sys.stderr)
        return 1

    # 3. Rasterize glyphs locally from an open-source system font.
    font_path = resolve_font_path(args.font)
    font = ImageFont.truetype(str(font_path), 12)

    charmap_lines = [
        base_charmap.read_text(encoding="utf-8").rstrip("\n"),
        "",
        "@ Auto-generated by tools/custom_kanji/gen_kanji.py (DO NOT EDIT)",
    ]

    inc_lines = [
        "/* Auto-generated by tools/custom_kanji/gen_kanji.py (DO NOT EDIT) */",
        f"/* Local build font: {font_path.name} (12px monochrome + 1px shadow) */",
        f"static const u16 sCustomKanjiGlyphCount = {len(glyph_chars)};",
        "",
    ]

    glyph_entries: list[str] = []
    width_entries: list[str] = []

    for idx, ch in enumerate(glyph_chars):
        hi, lo = encode_kanji_id(idx)
        charmap_lines.append(
            f"'{ch}' = {EXT_CTRL_BEGIN:02X} {EXT_CTRL_KANJI:02X} {hi:02X} {lo:02X} @ U+{ord(ch):04X} id={idx}"
        )
        words, width = rasterize_glyph_2bpp(ch, font)
        hex_words = ", ".join(f"0x{w:04X}" for w in words)
        glyph_entries.append(f"    /* [{idx:4d}] U+{ord(ch):04X} ({ch}) w={width} */\n    {hex_words},")
        width_entries.append(f"    {width}, /* [{idx:4d}] U+{ord(ch):04X} ({ch}) */")

    if not glyph_entries:
        # Keep C arrays non-empty for strict ISO C compliance when 0 kanji are used.
        glyph_entries.append("    0,")
        width_entries.append("    12,")

    inc_lines.append("static const ALIGNED(4) u16 sCustomKanjiGlyphs[] = {")
    inc_lines.extend(glyph_entries)
    inc_lines.append("};")
    inc_lines.append("")
    inc_lines.append("static const u8 sCustomKanjiGlyphWidths[] = {")
    inc_lines.extend(width_entries)
    inc_lines.append("};")
    inc_lines.append("")

    out_charmap = repo_root / args.out_charmap if not args.out_charmap.is_absolute() else args.out_charmap
    out_inc = repo_root / args.out_inc if not args.out_inc.is_absolute() else args.out_inc

    write_if_changed(out_charmap, "\n".join(charmap_lines) + "\n")
    write_if_changed(out_inc, "\n".join(inc_lines))
    return 0


if __name__ == "__main__":
    sys.exit(main())
