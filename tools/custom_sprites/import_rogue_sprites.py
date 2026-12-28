#!/usr/bin/env python3
"""Import trainer front sprites from a local Pokabbie/pokeemerald-rogue checkout.

Reads trainer front PNGs from the local Pokabbie/pokeemerald-rogue expansion
branch checkout, excludes sprites already present in this repository by SHA-256
(as well as community/glitch OCs and the RGBA duplicate team/lysandre.png),
normalizes 8bpp/over-16-color PNGs to GBA-compliant 64x64 4bpp indexed PNGs,
and generates the isolated custom header files and provenance TSV.
"""

from __future__ import annotations

import argparse
import hashlib
import re
import shutil
import struct
import subprocess
import zlib
from pathlib import Path

from PIL import Image

REPO_URL = "https://github.com/Pokabbie/pokeemerald-rogue"
EXPECTED_BRANCH = "expansion"
EXCLUDED_TOP_DIRS = frozenset({"community", "glitch"})
EXCLUDED_REL_PATHS = frozenset({"team/lysandre.png"})
EXPECTED_SIZE = (64, 64)
PROTAGONIST_BACK_PICS = ("calem", "dawn", "ethan", "hilbert", "hilda", "lucas", "lyra", "serena")
EXPECTED_BACK_SIZE = (64, 320)


def file_sha256(path: Path) -> str:
    """Return the lowercase hex SHA-256 digest of a regular file."""
    return hashlib.sha256(path.read_bytes()).hexdigest()


def parse_png_header(path: Path) -> tuple[int, int, int, int, list[tuple[int, int, int]]]:
    """Parse PNG IHDR dimensions, bit depth, color type, and PLTE entries.

    Raises ValueError if path is not a valid PNG with an IHDR chunk.
    """
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"Not a PNG file: {path}")
    pos = 8
    width = height = bit_depth = color_type = 0
    palette: list[tuple[int, int, int]] = []
    saw_ihdr = False
    while pos < len(data):
        length, chunk_type = struct.unpack(">I4s", data[pos : pos + 8])
        chunk_data = data[pos + 8 : pos + 8 + length]
        if chunk_type == b"IHDR":
            width, height, bit_depth, color_type = struct.unpack(">IIBB", chunk_data[:10])
            saw_ihdr = True
        elif chunk_type == b"PLTE":
            palette = [
                (chunk_data[i], chunk_data[i + 1], chunk_data[i + 2])
                for i in range(0, len(chunk_data), 3)
            ]
        pos += 12 + length
    if not saw_ihdr:
        raise ValueError(f"Missing IHDR chunk: {path}")
    return width, height, bit_depth, color_type, palette


def write_4bpp_indexed_png(
    dest: Path,
    width: int,
    height: int,
    palette_rgb: list[tuple[int, int, int]],
    indices: list[int],
) -> None:
    """Write a strict 4-bit indexed PNG (color_type=3) compatible with gbagfx.

    Preconditions:
      - len(palette_rgb) is between 1 and 16
      - len(indices) == width * height, each value in 0..len(palette_rgb)-1
      - width is even so 2 pixels pack cleanly per byte
    """
    if not (1 <= len(palette_rgb) <= 16):
        raise ValueError(f"4bpp palette must have 1..16 colors, got {len(palette_rgb)}")
    if width % 2 != 0:
        raise ValueError(f"4bpp PNG width must be even, got {width}")
    if len(indices) != width * height:
        raise ValueError(f"Index count mismatch: {len(indices)} != {width * height}")

    def make_chunk(chunk_type: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(chunk_type + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + chunk_type + payload + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", width, height, 4, 3, 0, 0, 0)
    plte = b"".join(struct.pack("BBB", r, g, b) for r, g, b in palette_rgb)

    rows = bytearray()
    for y in range(height):
        rows.append(0)  # filter type 0 (None)
        row_offset = y * width
        for x in range(0, width, 2):
            hi = indices[row_offset + x]
            lo = indices[row_offset + x + 1]
            if hi > 15 or lo > 15:
                raise ValueError(f"Pixel index out of 4bpp range at ({x}, {y}): {hi}, {lo}")
            rows.append((hi << 4) | lo)

    idat = zlib.compress(bytes(rows), level=9)
    png_bytes = (
        b"\x89PNG\r\n\x1a\n"
        + make_chunk(b"IHDR", ihdr)
        + make_chunk(b"PLTE", plte)
        + make_chunk(b"IDAT", idat)
        + make_chunk(b"IEND", b"")
    )
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(png_bytes)


def normalize_sprite_to_4bpp(src: Path, dest: Path) -> str:
    """Copy or convert src into a verified 64x64 4bpp indexed PNG at dest.

    Returns a short provenance note describing whether the file was copied
    verbatim, repacked losslessly from 8bpp, or quantized to 16 colors.
    """
    width, height, bit_depth, color_type, palette = parse_png_header(src)
    if (width, height) != EXPECTED_SIZE:
        raise ValueError(f"Unexpected dimensions {width}x{height} for {src}")

    if bit_depth == 4 and color_type == 3 and 1 <= len(palette) <= 16:
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dest)
        return "copied_verbatim_4bpp"

    if color_type != 3:
        raise ValueError(f"Unsupported non-indexed color_type={color_type} for {src}")

    with Image.open(src) as img:
        if img.mode != "P":
            raise ValueError(f"Expected palette mode 'P', got {img.mode} for {src}")
        getter = getattr(img, "get_flattened_data", img.getdata)
        raw_indices = list(getter())
        raw_pal = img.getpalette() or []
        full_palette = [
            (raw_pal[i], raw_pal[i + 1], raw_pal[i + 2])
            for i in range(0, len(raw_pal), 3)
        ]

    used_indices = sorted(set(raw_indices))
    if len(used_indices) <= 16 and max(used_indices) < 16:
        write_4bpp_indexed_png(dest, width, height, full_palette[:16], raw_indices)
        return "repacked_8bpp_to_4bpp_lossless"

    # Preserve palette index 0 (GBA transparent background color) and quantize
    # only foreground pixels to at most 15 colors without dithering.
    bg_rgb = full_palette[0]
    fg_coords = [i for i, idx in enumerate(raw_indices) if idx != 0]
    fg_rgbs = [full_palette[raw_indices[i]] for i in fg_coords]
    unique_fg = sorted(set(fg_rgbs))

    if len(unique_fg) <= 15:
        new_palette = [bg_rgb] + unique_fg
        rgb_to_idx = {rgb: idx for idx, rgb in enumerate(new_palette)}
        new_indices = [0 if idx == 0 else rgb_to_idx[full_palette[idx]] for idx in raw_indices]
        write_4bpp_indexed_png(dest, width, height, new_palette, new_indices)
        return f"compacted_8bpp_to_4bpp_{len(new_palette)}colors"

    fg_strip = Image.new("RGB", (len(fg_rgbs), 1))
    fg_strip.putdata(fg_rgbs)
    quantized = fg_strip.quantize(colors=15, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    q_pal_raw = quantized.getpalette() or []
    q_indices = list(quantized.getdata())
    q_colors = [
        (q_pal_raw[i * 3], q_pal_raw[i * 3 + 1], q_pal_raw[i * 3 + 2])
        for i in range(15)
    ]
    new_palette = [bg_rgb] + q_colors
    new_indices = [0] * (width * height)
    for pos_in_fg, img_pos in enumerate(fg_coords):
        new_indices[img_pos] = q_indices[pos_in_fg] + 1
    write_4bpp_indexed_png(dest, width, height, new_palette, new_indices)
    return f"quantized_8bpp_{len(used_indices)}idx_to_4bpp_16colors"


def make_identifiers(region: str, stem: str) -> tuple[str, str]:
    """Build (TRAINER_PIC_CUSTOM_..., Custom...) C identifiers from region and stem."""
    clean_stem = re.sub(r"_front_pic$", "", stem)
    tokens = [region] + [tok for tok in re.split(r"[^a-zA-Z0-9]+", clean_stem) if tok]
    enum_name = "TRAINER_PIC_CUSTOM_" + "_".join(tok.upper() for tok in tokens)
    symbol_name = "Custom" + "".join(tok.capitalize() for tok in tokens)
    return enum_name, symbol_name


def load_jasc_pal(path: Path) -> list[tuple[int, int, int]]:
    """Parse a JASC-PAL file into a list of (R, G, B) tuples."""
    lines = [line.strip() for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]
    if len(lines) < 3 or lines[0] != "JASC-PAL":
        raise ValueError(f"Not a JASC-PAL file: {path}")
    count = int(lines[2])
    colors: list[tuple[int, int, int]] = []
    for line in lines[3 : 3 + count]:
        r, g, b = (int(part) for part in line.split())
        colors.append((r, g, b))
    return colors


def main() -> int:
    """Import sprites, verify 4bpp invariants, and generate headers and sources.tsv."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--rogue-repo",
        type=Path,
        default=Path("/home/jastin/dev/pokeemerald-rogue/10_repo"),
        help="Path to the local Pokabbie/pokeemerald-rogue expansion checkout.",
    )
    parser.add_argument(
        "--repo-root",
        type=Path,
        default=Path(__file__).resolve().parents[2],
        help="Target emerald-poketopia repository root.",
    )
    args = parser.parse_args()

    rogue_repo = args.rogue_repo.resolve()
    repo_root = args.repo_root.resolve()
    if not (rogue_repo / ".git").exists():
        raise RuntimeError(f"Expected git repository at {rogue_repo}")

    commit_sha = subprocess.check_output(
        ["git", "-C", str(rogue_repo), "rev-parse", "HEAD"], text=True
    ).strip()
    branch = subprocess.check_output(
        ["git", "-C", str(rogue_repo), "rev-parse", "--abbrev-ref", "HEAD"], text=True
    ).strip()
    if branch != EXPECTED_BRANCH:
        raise RuntimeError(f"Expected rogue branch '{EXPECTED_BRANCH}', got '{branch}'")

    # Collect existing non-custom front pic hashes in target repo to skip duplicates.
    target_front_dir = repo_root / "graphics/trainers/front_pics"
    existing_hashes: set[str] = set()
    for p in sorted(target_front_dir.rglob("*.png")):
        rel = p.relative_to(target_front_dir).as_posix()
        if rel.startswith("custom/"):
            continue
        existing_hashes.add(file_sha256(p))

    dest_custom_root = target_front_dir / "custom"
    if dest_custom_root.exists():
        shutil.rmtree(dest_custom_root)

    rogue_front_dir = rogue_repo / "graphics/trainers/front_pics"
    rogue_pal_dir = rogue_repo / "graphics/trainers/palettes"

    entries: list[dict[str, str]] = []
    seen_enums: set[str] = set()
    seen_symbols: set[str] = set()
    pal_warnings: list[str] = []

    for src in sorted(rogue_front_dir.rglob("*.png")):
        rel = src.relative_to(rogue_front_dir).as_posix()
        if rel in EXCLUDED_REL_PATHS:
            continue
        parts = rel.split("/")
        if len(parts) > 1 and parts[0] in EXCLUDED_TOP_DIRS:
            continue

        src_hash = file_sha256(src)
        if src_hash in existing_hashes:
            continue
        # Skip sprites whose exact path already exists in target repo (preserve vanilla/FRLG).
        if (target_front_dir / rel).exists():
            continue

        region = parts[0] if len(parts) > 1 else "misc"
        dest_rel = f"graphics/trainers/front_pics/custom/{region}/{src.name}"
        dest = repo_root / dest_rel
        note = normalize_sprite_to_4bpp(src, dest)

        # Post-write strict 4bpp verification.
        w, h, bd, ct, plte = parse_png_header(dest)
        if (w, h) != EXPECTED_SIZE or bd != 4 or ct != 3 or not (1 <= len(plte) <= 16):
            raise RuntimeError(f"Post-write verification failed for {dest}: {w}x{h} {bd}bpp ct={ct} plte={len(plte)}")

        # Cross-check separate johto .pal files if present.
        if region == "johto":
            clean = re.sub(r"_front_pic$", "", src.stem)
            pal_candidates = list((rogue_pal_dir / "johto").glob(f"*{clean}*.pal"))
            if pal_candidates:
                jasc = load_jasc_pal(pal_candidates[0])
                if jasc[: len(plte)] != plte:
                    pal_warnings.append(f"{rel} vs {pal_candidates[0].name}")

        enum_name, symbol_name = make_identifiers(region, src.stem)
        if enum_name in seen_enums or symbol_name in seen_symbols:
            raise RuntimeError(f"Identifier collision: {enum_name} / {symbol_name} from {rel}")
        seen_enums.add(enum_name)
        seen_symbols.add(symbol_name)

        entries.append(
            {
                "enum_name": enum_name,
                "symbol_name": symbol_name,
                "upstream_rel_path": f"graphics/trainers/front_pics/{rel}",
                "dest_rel_path": dest_rel,
                "src_sha256": src_hash,
                "dest_sha256": file_sha256(dest),
                "note": note,
            }
        )

    # Import 8 protagonist 5-frame back pics (64x320 4bpp) matching existing TRAINER_PIC_CUSTOM_MISC_* IDs.
    rogue_back_dir = rogue_repo / "graphics/trainers/back_pics"
    dest_back_root = repo_root / "graphics/trainers/back_pics/custom"
    if dest_back_root.exists():
        shutil.rmtree(dest_back_root)
    dest_back_root.mkdir(parents=True, exist_ok=True)

    back_entries_by_enum: dict[str, dict[str, str]] = {}
    back_entries: list[dict[str, str]] = []
    for name in PROTAGONIST_BACK_PICS:
        src = rogue_back_dir / f"{name}_back_pic.png"
        if not src.is_file():
            raise RuntimeError(f"Missing protagonist back pic: {src}")
        w, h, bd, ct, plte = parse_png_header(src)
        if (w, h) != EXPECTED_BACK_SIZE or bd != 4 or ct != 3 or not (1 <= len(plte) <= 16):
            raise RuntimeError(f"Unexpected back pic format for {src}: {w}x{h} {bd}bpp ct={ct} plte={len(plte)}")
        dest_rel = f"graphics/trainers/back_pics/custom/{name}.png"
        dest = repo_root / dest_rel
        shutil.copy2(src, dest)
        enum_name, symbol_name = make_identifiers("misc", name)
        if enum_name not in seen_enums:
            raise RuntimeError(f"Back pic enum not found in front pics: {enum_name}")
        rec = {
            "enum_name": enum_name,
            "symbol_name": symbol_name,
            "upstream_rel_path": f"graphics/trainers/back_pics/{name}_back_pic.png",
            "dest_rel_path": dest_rel,
            "src_sha256": file_sha256(src),
            "dest_sha256": file_sha256(dest),
            "note": "copied_verbatim_4bpp_back_pic_5f",
        }
        back_entries_by_enum[enum_name] = rec
        back_entries.append(rec)

    # Generate include/custom/trainer_pic_ids.h
    ids_lines = [
        "// Auto-generated by tools/custom_sprites/import_rogue_sprites.py",
        f"// Source: {REPO_URL} ({branch}@{commit_sha})",
        "// Included inside enum TrainerPicID in include/constants/trainers.h.",
        "",
        "    TRAINER_PIC_CUSTOM_FIRST = TRAINER_PIC_COUNT_VANILLA,",
    ]
    for idx, entry in enumerate(entries):
        if idx == 0:
            ids_lines.append(f"    {entry['enum_name']} = TRAINER_PIC_CUSTOM_FIRST,")
        else:
            ids_lines.append(f"    {entry['enum_name']},")
    ids_lines.append("    TRAINER_PIC_CUSTOM_COUNT,")
    (repo_root / "include/custom/trainer_pic_ids.h").write_text(
        "\n".join(ids_lines) + "\n", encoding="utf-8", newline="\n"
    )

    # Generate include/custom/trainer_pic_decls.h
    decls_lines = [
        "// Auto-generated by tools/custom_sprites/import_rogue_sprites.py",
        f"// Source: {REPO_URL} ({branch}@{commit_sha})",
        "// Included in src/data/graphics/trainers.h before gTrainerPicInfo[].",
        "",
    ]
    for entry in entries:
        sym = entry["symbol_name"]
        dp = entry["dest_rel_path"]
        decls_lines.append(f'const u32 gTrainerFrontPic_{sym}[] = INCGFX_U32("{dp}", ".4bpp.smol");')
        decls_lines.append(f'const u16 gTrainerPalette_{sym}[] = INCGFX_U16("{dp}", ".gbapal");')
    decls_lines.append("")
    for rec in back_entries:
        sym = rec["symbol_name"]
        dp = rec["dest_rel_path"]
        decls_lines.append(f'const u8 gTrainerBackPic_{sym}[] = INCGFX_U8("{dp}", ".4bpp");')
        decls_lines.append(f'const u16 gTrainerBackPicPalette_{sym}[] = INCGFX_U16("{dp}", ".gbapal");')
    (repo_root / "include/custom/trainer_pic_decls.h").write_text(
        "\n".join(decls_lines) + "\n", encoding="utf-8", newline="\n"
    )

    # Generate include/custom/trainer_pic_entries.h
    entries_lines = [
        "// Auto-generated by tools/custom_sprites/import_rogue_sprites.py",
        f"// Source: {REPO_URL} ({branch}@{commit_sha})",
        "// Included inside gTrainerPicInfo[] in src/data/graphics/trainers.h.",
        "",
    ]
    for entry in entries:
        sym = entry["symbol_name"]
        entries_lines.extend(
            [
                f"    [{entry['enum_name']}] =",
                "    {",
                f"        .frontPic = TRAINER_FRONT_PIC(gTrainerFrontPic_{sym}, gTrainerPalette_{sym}),",
            ]
        )
        if entry["enum_name"] in back_entries_by_enum:
            entries_lines.append(
                f"        .backPic = TRAINER_BACK_PIC(5, gTrainerBackPic_{sym}, gTrainerBackPicPalette_{sym}, sBackAnims_Kanto),"
            )
        entries_lines.append("    },")
    (repo_root / "include/custom/trainer_pic_entries.h").write_text(
        "\n".join(entries_lines) + "\n", encoding="utf-8", newline="\n"
    )

    # Generate tools/custom_sprites/sources.tsv
    tsv_path = repo_root / "tools/custom_sprites/sources.tsv"
    tsv_lines = [
        "enum_name\tsymbol_name\trepo_url\tbranch\tcommit_sha\tupstream_rel_path\tdest_rel_path\tsrc_sha256\tdest_sha256\tnote"
    ]
    for entry in entries + back_entries:
        tsv_lines.append(
            "\t".join(
                [
                    entry["enum_name"],
                    entry["symbol_name"],
                    REPO_URL,
                    branch,
                    commit_sha,
                    entry["upstream_rel_path"],
                    entry["dest_rel_path"],
                    entry["src_sha256"],
                    entry["dest_sha256"],
                    entry["note"],
                ]
            )
        )
    tsv_path.write_text("\n".join(tsv_lines) + "\n", encoding="utf-8", newline="\n")

    print(f"IMPORTED_COUNT={len(entries)}")
    print(f"SOURCE={REPO_URL}@{branch}:{commit_sha}")
    converted = [e for e in entries if e["note"] != "copied_verbatim_4bpp"]
    print(f"CONVERTED_COUNT={len(converted)}")
    for e in converted:
        print(f"  {e['enum_name']}: {e['dest_rel_path']} ({e['note']})")
    print(f"JOHTO_PAL_MISMATCHES={len(pal_warnings)}")
    for w in pal_warnings:
        print(f"  PAL_DIFF: {w}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
