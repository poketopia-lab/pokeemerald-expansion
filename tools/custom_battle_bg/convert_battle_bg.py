#!/usr/bin/env python3
"""
Convert high-resolution battle arena artwork into GBA pokeemerald-expansion
battle_environment assets:
  - tiles.png   : 4bpp indexed PNG (128px wide, <= 511 unique tiles)
  - map.bin     : 4096-byte 64x32 GBA tilemap (SB0 30x14 + shake rows 30..31 + SB1 intro extension)
  - palette.pal : 48-color JASC-PAL (BG_PLTT_ID 2, 3, 4; RGB555-snapped)
  - leader.pal  : Theme-tuned 48-color JASC-PAL for Battle 7 Leader matches

Design constraints:
  - Visible battle arena is 240x112 px (30x14 = 420 8x8 tiles).
  - GBA BG3 VRAM (BG_CHAR_ADDR(2)..BG_SCREEN_ADDR(24)) and MAX_DECOMPRESSION_BUFFER_SIZE
    (0x4000 bytes) cap unique tiles at 511 (tile 0 reserved blank).
  - Default 2-palette mode uses BG_PLTT_ID(2..3) (30 opaque colors) so BG_PLTT_ID(4)
    stays dedicated to BattleIntroSlide3's translucent sweep overlay.
"""

import argparse
import colorsys
import math
import os
import struct
from PIL import Image, ImageEnhance
import numpy as np


def snap_rgb555(r: float, g: float, b: float) -> tuple[int, int, int]:
    """Snap 8-bit RGB to GBA 15-bit RGB555 (5 bits per channel, scaled to 0..248)."""
    r5 = min(31, max(0, (int(round(r)) + 4) >> 3))
    g5 = min(31, max(0, (int(round(g)) + 4) >> 3))
    b5 = min(31, max(0, (int(round(b)) + 4) >> 3))
    return (r5 << 3, g5 << 3, b5 << 3)


def crop_and_resize(
    im: Image.Image,
    target_w: int = 240,
    target_h: int = 112,
    sharpen: float = 1.15,
    y_bias: float = 0.65,
) -> Image.Image:
    """Crop source image to exact 15:7 (240x112) aspect ratio and downscale."""
    im = im.convert("RGB")
    w, h = im.size
    target_ar = target_w / target_h
    cur_ar = w / h

    # Match target aspect ratio while biasing vertical crop so bottom pads stay intact.
    if cur_ar > target_ar:
        new_w = int(round(h * target_ar))
        left = (w - new_w) // 2
        im = im.crop((left, 0, left + new_w, h))
    elif cur_ar < target_ar:
        new_h = int(round(w / target_ar))
        top = int(round((h - new_h) * y_bias))
        top = max(0, min(h - new_h, top))
        im = im.crop((0, top, w, top + new_h))

    im = im.resize((target_w, target_h), Image.Resampling.LANCZOS)
    if sharpen and sharpen != 1.0:
        im = ImageEnhance.Sharpness(im).enhance(sharpen)
    return im


def weighted_rgb_dist2(pixels: np.ndarray, palette: np.ndarray) -> np.ndarray:
    """Compute perceptual RGB squared distance (weights 2, 4, 3) against palette."""
    diff = pixels[..., None, :] - palette[None, :, :]
    return (2.0 * diff[..., 0] ** 2) + (4.0 * diff[..., 1] ** 2) + (3.0 * diff[..., 2] ** 2)


def median_cut_palette(rgb_array: np.ndarray, n_colors: int = 15) -> list[tuple[int, int, int]]:
    """Initialize n_colors RGB555-snapped palette entries via PIL median cut."""
    # Empty cluster fallback
    if len(rgb_array) == 0:
        return [(0, 0, 0)] * n_colors

    n = len(rgb_array)
    side = int(math.ceil(math.sqrt(n)))
    padded = np.zeros((side * side, 3), dtype=np.uint8)
    padded[:n] = rgb_array
    tmp = Image.fromarray(padded.reshape((side, side, 3)), mode="RGB")
    q = tmp.quantize(colors=n_colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    raw_pal = q.getpalette()[: n_colors * 3]

    cols = []
    seen = set()
    for i in range(0, len(raw_pal), 3):
        c = snap_rgb555(raw_pal[i], raw_pal[i + 1], raw_pal[i + 2])
        if c not in seen:
            seen.add(c)
            cols.append(c)
    while len(cols) < n_colors:
        cols.append(cols[-1] if cols else (0, 0, 0))
    return cols[:n_colors]


def refine_palette_kmeans(
    rgb_array: np.ndarray, init_cols: list[tuple[int, int, int]], iters: int = 6
) -> list[tuple[int, int, int]]:
    """Refine a 15-color palette in RGB555 space using weighted k-means."""
    if len(rgb_array) == 0:
        return init_cols
    pts = rgb_array.astype(np.float32)
    centers = np.array(init_cols, dtype=np.float32)
    k = len(centers)
    for _ in range(iters):
        labels = np.argmin(weighted_rgb_dist2(pts, centers), axis=1)
        new_centers = centers.copy()
        for ci in range(k):
            mask = labels == ci
            if np.any(mask):
                mean_c = pts[mask].mean(axis=0)
                new_centers[ci] = snap_rgb555(mean_c[0], mean_c[1], mean_c[2])
        if np.array_equal(new_centers, centers):
            break
        centers = new_centers
    return [tuple(int(v) for v in c) for c in centers]


def optimize_tile_palettes(
    im_rgb: Image.Image,
    num_palettes: int = 2,
    em_iters: int = 14,
    dither_strength: float = 0.14,
):
    """
    Assign each of the 30x14 (420) 8x8 tiles to one of `num_palettes` 15-color banks
    and jointly refine banks via coordinate descent (EM).

    Returns:
      (palettes, tile_bank_assign[14,30], tile_indices[14,30,8,8], rmse)
    """
    arr = np.array(im_rgb, dtype=np.uint8)
    h, w, _ = arr.shape
    if (w, h) != (240, 112):
        raise ValueError(f"Expected 240x112 RGB image, got {w}x{h}")

    tx_cnt, ty_cnt = w // 8, h // 8
    tiles_rgb = np.zeros((ty_cnt * tx_cnt, 64, 3), dtype=np.uint8)
    tile_rows = np.zeros(ty_cnt * tx_cnt, dtype=np.int32)
    idx = 0
    for ty in range(ty_cnt):
        for tx in range(tx_cnt):
            tiles_rgb[idx] = arr[ty * 8 : (ty + 1) * 8, tx * 8 : (tx + 1) * 8, :].reshape(64, 3)
            tile_rows[idx] = ty
            idx += 1

    # Seed vertical split (sky/upper architecture vs lower arena floor)
    if num_palettes == 1:
        assign = np.zeros(len(tiles_rgb), dtype=np.int32)
    elif num_palettes == 2:
        assign = (tile_rows >= 6).astype(np.int32)
    else:
        assign = np.minimum(num_palettes - 1, (tile_rows * num_palettes) // ty_cnt).astype(np.int32)

    palettes = []
    for p in range(num_palettes):
        pts = tiles_rgb[assign == p].reshape(-1, 3)
        pal = refine_palette_kmeans(pts, median_cut_palette(pts, 15), iters=6)
        palettes.append(pal)

    # Coordinate descent: best bank per tile -> refit each bank
    tiles_f = tiles_rgb.astype(np.float32)
    for it in range(em_iters):
        pal_arrs = [np.array(p, dtype=np.float32) for p in palettes]
        errors = np.zeros((len(tiles_rgb), num_palettes), dtype=np.float64)
        for p in range(num_palettes):
            errors[:, p] = weighted_rgb_dist2(tiles_f, pal_arrs[p]).min(axis=2).sum(axis=1)
        new_assign = np.argmin(errors, axis=1)
        changed = int(np.sum(new_assign != assign))
        assign = new_assign
        for p in range(num_palettes):
            mask = assign == p
            if np.any(mask):
                pts = tiles_rgb[mask].reshape(-1, 3)
                seed = median_cut_palette(pts, 15) if it < 4 else palettes[p]
                palettes[p] = refine_palette_kmeans(pts, seed, iters=5)
        if changed == 0 and it >= 4:
            break

    # Sort bank entries dark -> bright for deterministic, readable JASC-PAL files
    for p in range(num_palettes):
        palettes[p] = sorted(
            palettes[p],
            key=lambda c: 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2],
        )

    # Quantize every tile into indices 1..15 with light Bayer 2x2 ordered dithering
    bayer2 = np.array([[-0.5, 0.25], [0.5, -0.25]], dtype=np.float32)
    bayer8 = np.tile(bayer2, (4, 4)).reshape(64, 1) * (24.0 * dither_strength)

    tile_indices = np.zeros((ty_cnt * tx_cnt, 8, 8), dtype=np.uint8)
    total_mse = 0.0
    for i in range(len(tiles_rgb)):
        p = int(assign[i])
        pal_f = np.array(palettes[p], dtype=np.float32)
        best = np.argmin(weighted_rgb_dist2(tiles_f[i] + bayer8, pal_f), axis=1)
        tile_indices[i] = (best + 1).reshape(8, 8).astype(np.uint8)
        total_mse += float(np.mean((tiles_f[i] - pal_f[best]) ** 2))

    rmse = math.sqrt(total_mse / len(tiles_rgb))
    return palettes, assign.reshape(ty_cnt, tx_cnt), tile_indices.reshape(ty_cnt, tx_cnt, 8, 8), rmse


def build_gba_tileset_and_map(
    tile_indices: np.ndarray, tile_pal_assign: np.ndarray, pal_bank_offset: int = 2
):
    """
    Deduplicate 8x8 tiles across H/V flips and pack a 4096-byte 64x32 GBA tilemap.

    Layout invariants:
      - Tile 0 is reserved blank (transparent).
      - SB0 rows 0..13, cols 0..29 hold the visible 240x112 arena.
      - SB0 cols 30..31 and SB1 rows 0..13 extend edge columns seamlessly so
        BattleIntroSlide3 split-scroll and horizontal shakes never expose blank tiles.
      - SB0/SB1 rows 30..31 duplicate row 0 so upward camera shakes wrap cleanly.
    """
    ty_cnt, tx_cnt = tile_pal_assign.shape
    blank = tuple([0] * 64)
    unique_tiles = [blank]
    tile_lookup = {blank: (0, 0, 0)}

    def register_tile(grid_8x8: np.ndarray) -> tuple[int, int, int]:
        t0 = tuple(int(v) for v in grid_8x8.reshape(64))
        if t0 in tile_lookup:
            return tile_lookup[t0]
        tid = len(unique_tiles)
        unique_tiles.append(t0)
        variants = (
            (grid_8x8, 0, 0),
            (grid_8x8[:, ::-1], 1, 0),
            (grid_8x8[::-1, :], 0, 1),
            (grid_8x8[::-1, ::-1], 1, 1),
        )
        for g, hf, vf in variants:
            key = tuple(int(v) for v in g.reshape(64))
            if key not in tile_lookup:
                tile_lookup[key] = (tid, hf, vf)
        return (tid, 0, 0)

    def make_entry(tid: int, hf: int, vf: int, pal_slot: int) -> int:
        return (pal_slot << 12) | (vf << 11) | (hf << 10) | (tid & 0x3FF)

    sb0 = [[0] * 32 for _ in range(32)]
    sb1 = [[0] * 32 for _ in range(32)]

    for r in range(ty_cnt):
        for c in range(tx_cnt):
            tid, hf, vf = register_tile(tile_indices[r, c])
            pal_slot = pal_bank_offset + int(tile_pal_assign[r, c])
            sb0[r][c] = make_entry(tid, hf, vf, pal_slot)
        sb0[r][30] = sb0[r][29]
        sb0[r][31] = sb0[r][29]

    # Seamless outer-edge extension in SB1 for BattleIntroSlide3 split scrolling
    for r in range(ty_cnt):
        for c in range(32):
            src_c = (29 - (c % 4)) if c < 16 else ((31 - c) % 4)
            sb1[r][c] = sb0[r][src_c]

    # Top shake wraparound rows 30..31
    for r_margin in (30, 31):
        for c in range(32):
            sb0[r_margin][c] = sb0[0][c]
            sb1[r_margin][c] = sb1[0][c]

    if len(unique_tiles) >= 512:
        raise ValueError(
            f"Tile count {len(unique_tiles)} exceeds GBA 511-tile VRAM/decompression limit"
        )

    map_entries = []
    for sb in (sb0, sb1):
        for r in range(32):
            map_entries.extend(sb[r])
    map_bytes = struct.pack(f"<{len(map_entries)}H", *map_entries)
    assert len(map_bytes) == 4096
    return unique_tiles, map_bytes


def write_tiles_png(
    unique_tiles: list[tuple[int, ...]],
    pal0_colors: list[tuple[int, int, int]],
    out_path: str,
) -> None:
    """Write 4bpp indexed PNG (128px wide = 16 tiles/row) compatible with gbagfx."""
    cols_per_row = 16
    tile_rows = (len(unique_tiles) + cols_per_row - 1) // cols_per_row
    im = Image.new("P", (cols_per_row * 8, tile_rows * 8), 0)

    flat_pal = [0, 0, 0]
    for r, g, b in pal0_colors[:15]:
        flat_pal.extend([r, g, b])
    while len(flat_pal) < 48:
        flat_pal.extend([0, 0, 0])
    im.putpalette(flat_pal)

    px = im.load()
    for tid, tdata in enumerate(unique_tiles):
        tx = tid % cols_per_row
        ty = tid // cols_per_row
        for y in range(8):
            for x in range(8):
                px[tx * 8 + x, ty * 8 + y] = tdata[y * 8 + x]
    im.save(out_path, format="PNG", bits=4)


def make_intro_slide_palette(base_pal_colors: list[tuple[int, int, int]]) -> list[tuple[int, int, int]]:
    """Build 16-entry bank 4 palette for BattleIntroSlide3 translucent sweep."""
    bright = base_pal_colors[-1] if base_pal_colors else (240, 200, 160)
    mid = base_pal_colors[len(base_pal_colors) // 2] if base_pal_colors else (160, 120, 96)
    dark = base_pal_colors[1] if len(base_pal_colors) > 1 else (48, 32, 32)
    pal4 = [(0, 0, 0)]
    for i in range(1, 16):
        t = i / 15.0
        if t < 0.5:
            u = t * 2.0
            rgb = [dark[k] * (1.0 - u) + mid[k] * u for k in range(3)]
        else:
            u = (t - 0.5) * 2.0
            rgb = [mid[k] * (1.0 - u) + bright[k] * u for k in range(3)]
        pal4.append(snap_rgb555(*rgb))
    return pal4


def write_jasc_pal48(pal_banks_16: list[list[tuple[int, int, int]]], out_path: str) -> None:
    """Write 48-color JASC-PAL file (BG_PLTT_ID 2, 3, 4)."""
    lines = ["JASC-PAL", "0100", "48"]
    for b in range(3):
        bank = pal_banks_16[b]
        if len(bank) != 16:
            raise ValueError(f"Palette bank {b} has {len(bank)} entries; expected 16")
        for r, g, bv in bank:
            sr, sg, sb = snap_rgb555(r, g, bv)
            lines.append(f"{sr} {sg} {sb}")
    with open(out_path, "w", newline="\r\n") as f:
        f.write("\n".join(lines) + "\n")


def _smoothstep(edge0: float, edge1: float, x: float) -> float:
    """C1-smooth interpolation from 0 to 1 between edge0 and edge1."""
    if edge1 <= edge0:
        return 1.0 if x >= edge1 else 0.0
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def _grade_rgb_smooth(
    r: int,
    g: int,
    b: int,
    shadow_mult: tuple[float, float, float],
    mid_mult: tuple[float, float, float],
    high_mult: tuple[float, float, float],
    gamma: float = 1.0,
    sat_scale: float = 1.0,
    shadow_lift: tuple[float, float, float] = (0.0, 0.0, 0.0),
) -> tuple[int, int, int]:
    """
    Apply a continuous, cliff-free 3-way lighting grade (shadows/midtones/highlights)
    so smooth pixel-art tonal ramps never tear or produce speckled dithering.
    """
    rf, gf, bf = r / 255.0, g / 255.0, b / 255.0
    lum = 0.299 * rf + 0.587 * gf + 0.114 * bf

    # Smooth monotonic weights across shadows, midtones, and highlights
    w_high = _smoothstep(0.45, 0.92, lum)
    w_shad = 1.0 - _smoothstep(0.08, 0.55, lum)
    w_mid = max(0.0, 1.0 - w_high - w_shad)
    w_sum = w_shad + w_mid + w_high
    w_shad /= w_sum
    w_mid /= w_sum
    w_high /= w_sum

    # Apply gamma curve, then smooth 3-way multiplicative tint and subtle shadow lift
    rg = pow(max(0.0, rf), gamma)
    gg = pow(max(0.0, gf), gamma)
    bg = pow(max(0.0, bf), gamma)

    mr = w_shad * shadow_mult[0] + w_mid * mid_mult[0] + w_high * high_mult[0]
    mg = w_shad * shadow_mult[1] + w_mid * mid_mult[1] + w_high * high_mult[1]
    mb = w_shad * shadow_mult[2] + w_mid * mid_mult[2] + w_high * high_mult[2]

    nr = rg * mr + w_shad * shadow_lift[0]
    ng = gg * mg + w_shad * shadow_lift[1]
    nb = bg * mb + w_shad * shadow_lift[2]

    # Smooth global saturation adjustment around luminance
    if sat_scale != 1.0:
        nl = 0.299 * nr + 0.587 * ng + 0.114 * nb
        nr = nl + (nr - nl) * sat_scale
        ng = nl + (ng - nl) * sat_scale
        nb = nl + (nb - nl) * sat_scale

    nr = max(0.0, min(1.0, nr))
    ng = max(0.0, min(1.0, ng))
    nb = max(0.0, min(1.0, nb))
    return snap_rgb555(nr * 255.0, ng * 255.0, nb * 255.0)


def transform_leader_palette(
    pal_banks_16: list[list[tuple[int, int, int]]], preset: str
) -> list[list[tuple[int, int, int]]]:
    """
    Derive a mood-shifted Battle 7 Leader 48-color palette sharing the exact same
    tiles.png and map.bin (0 additional tiles, 96 bytes compiled .gbapal).

    All active Colosseum presets use smooth continuous color grading across both
    palette banks so tile gradients and sprite contrast stay clean without banding.
    """
    out_banks = []
    for b_idx, bank in enumerate(pal_banks_16):
        new_bank = [(0, 0, 0)]
        for ci in range(1, 16):
            r, g, b = bank[ci]

            if preset == "gate_night":
                # Daytime purple-white stadium -> sleek floodlit evening championship
                # Smoothly cools sky/stands into deep twilight indigo while keeping pads & purple court crisp
                h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
                sky_w = _smoothstep(0.50, 0.56, h) * (1.0 - _smoothstep(0.64, 0.70, h)) * _smoothstep(0.18, 0.42, s)
                gr, gg, gb = _grade_rgb_smooth(
                    r, g, b,
                    shadow_mult=(0.74, 0.70, 0.92),
                    mid_mult=(0.82, 0.79, 0.96),
                    high_mult=(0.94, 0.93, 1.00),
                    gamma=1.24,
                    sat_scale=1.08,
                    shadow_lift=(0.01, 0.01, 0.04),
                )
                # Smoothly deepen daytime cyan-blue sky toward night-stadium royal indigo
                if sky_w > 0.0:
                    nr = gr * (1.0 - 0.42 * sky_w)
                    ng = gg * (1.0 - 0.48 * sky_w)
                    nb = gb * (1.0 - 0.16 * sky_w)
                    new_bank.append(snap_rgb555(nr, ng, nb))
                else:
                    new_bank.append((gr, gg, gb))
                continue

            elif preset == "sunset_twilight":
                # Natural late-golden-hour deepening: warm burnt-amber dusk without
                # overcooked neon crimson or unnatural purple-blue shadows.
                new_bank.append(
                    _grade_rgb_smooth(
                        r, g, b,
                        shadow_mult=(0.82, 0.68, 0.70),
                        mid_mult=(0.94, 0.78, 0.67),
                        high_mult=(1.02, 0.89, 0.76),
                        gamma=1.18,
                        sat_scale=1.08,
                        shadow_lift=(0.02, 0.00, 0.02),
                    )
                )
                continue

            elif preset == "factory_overdrive":
                # Cohesive deep midnight-steel high-tension lighting: preserves the
                # clean steel hall identity and smooth floor spread with zero orange mud.
                new_bank.append(
                    _grade_rgb_smooth(
                        r, g, b,
                        shadow_mult=(0.74, 0.78, 0.94),
                        mid_mult=(0.79, 0.84, 0.98),
                        high_mult=(0.93, 0.98, 1.05),
                        gamma=1.24,
                        sat_scale=1.14,
                        shadow_lift=(0.00, 0.01, 0.04),
                    )
                )
                continue

            elif preset == "castle_royal":
                # Smooth evening royal palace lighting: deepens marble and gothic arches
                # monotonically into stately twilight lavender-slate with zero color cliffs.
                new_bank.append(
                    _grade_rgb_smooth(
                        r, g, b,
                        shadow_mult=(0.74, 0.69, 0.88),
                        mid_mult=(0.82, 0.78, 0.92),
                        high_mult=(0.95, 0.92, 0.96),
                        gamma=1.26,
                        sat_scale=1.05,
                        shadow_lift=(0.02, 0.01, 0.04),
                    )
                )
                continue

            elif preset == "starview_aurora":
                h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
                # Midnight indigo & cyan nebula -> astral emerald-magenta aurora climax
                if 0.44 <= h <= 0.58 and s > 0.22 and v > 0.30:
                    h2 = 0.42
                    s2 = min(1.0, s * 1.28 + 0.10)
                    v2 = min(1.0, v * 1.12)
                elif 0.58 < h <= 0.80 and s > 0.25:
                    h2 = min(0.84, h + 0.09)
                    s2 = min(1.0, s * 1.18 + 0.08)
                    v2 = max(0.10, v * 0.86)
                elif 0.08 <= h <= 0.18 and s > 0.22:
                    h2 = 0.125
                    s2 = min(1.0, s * 1.25 + 0.08)
                    v2 = min(1.0, v * 1.08)
                else:
                    h2 = 0.82
                    s2 = min(0.45, s * 0.95 + 0.10)
                    v2 = max(0.12, v * 0.90)
            else:
                h, s, v = colorsys.rgb_to_hsv(r / 255.0, g / 255.0, b / 255.0)
                h2, s2, v2 = h, min(1.0, s * 1.15), max(0.12, v * 0.78)

            nr, ng, nb = colorsys.hsv_to_rgb(h2, s2, v2)
            new_bank.append(snap_rgb555(nr * 255.0, ng * 255.0, nb * 255.0))
        out_banks.append(new_bank)
    return out_banks


def decode_gba_bg(tiles_png_path: str, map_bin_path: str, pal_path: str) -> Image.Image:
    """Strictly decode GBA tiles.png + map.bin + JASC-PAL into a 240x112 RGB image."""
    tiles_im = Image.open(tiles_png_path)
    if tiles_im.mode != "P":
        raise ValueError(f"Expected indexed tiles.png, got {tiles_im.mode}")
    w, h = tiles_im.size
    tx_cnt, ty_cnt = w // 8, h // 8
    px = tiles_im.load()
    tiles = [
        [[px[tx * 8 + x, ty * 8 + y] & 0xF for x in range(8)] for y in range(8)]
        for ty in range(ty_cnt)
        for tx in range(tx_cnt)
    ]

    lines = [l.strip() for l in open(pal_path) if l.strip()]
    if lines[0] != "JASC-PAL":
        raise ValueError(f"Invalid JASC-PAL header in {pal_path}")
    n = int(lines[2])
    pal = [tuple(map(int, l.split())) for l in lines[3 : 3 + n]]
    while len(pal) < 48:
        pal.append((0, 0, 0))

    entries = struct.unpack("<2048H", open(map_bin_path, "rb").read())
    im = Image.new("RGB", (240, 112), pal[0])
    out_px = im.load()
    for r in range(14):
        for c in range(30):
            e = entries[r * 32 + c]
            tid = e & 0x3FF
            hf = bool(e & 0x400)
            vf = bool(e & 0x800)
            bank = ((e >> 12) & 0xF) - 2
            if bank < 0 or bank > 2 or tid >= len(tiles):
                continue
            t = tiles[tid]
            for y in range(8):
                sy = 7 - y if vf else y
                for x in range(8):
                    sx = 7 - x if hf else x
                    ci = t[sy][sx]
                    out_px[c * 8 + x, r * 8 + y] = pal[0] if ci == 0 else pal[bank * 16 + ci]
    return im


def main() -> None:
    ap = argparse.ArgumentParser(description="Convert artwork to pokeemerald-expansion battle_environment GBA assets")
    ap.add_argument("--input", required=True, help="Source RGB image path")
    ap.add_argument("--outdir", required=True, help="Destination asset directory")
    ap.add_argument("--palettes", type=int, default=2, choices=[1, 2, 3], help="Number of 15-color BG banks (default: 2)")
    ap.add_argument("--dither", type=float, default=0.14, help="Ordered Bayer 2x2 dither strength (0.0..0.35)")
    ap.add_argument("--sharpen", type=float, default=1.15, help="Post-resize sharpness factor")
    ap.add_argument("--y-bias", type=float, default=0.70, help="Vertical crop bias (0=top, 0.5=center, 1=bottom)")
    ap.add_argument(
        "--leader-preset",
        default="sunset_twilight",
        choices=["gate_night", "sunset_twilight", "factory_overdrive", "castle_royal", "starview_aurora"],
    )
    ap.add_argument("--preview-dir", default="", help="Optional directory to write decoded 1x/3x PNG previews")
    args = ap.parse_args()

    os.makedirs(args.outdir, exist_ok=True)
    raw = Image.open(args.input)
    resized = crop_and_resize(raw, 240, 112, sharpen=args.sharpen, y_bias=args.y_bias)

    palettes, assign, tile_indices, rmse = optimize_tile_palettes(
        resized, num_palettes=args.palettes, dither_strength=args.dither
    )
    unique_tiles, map_bytes = build_gba_tileset_and_map(tile_indices, assign, pal_bank_offset=2)

    pal_banks_16 = [[(0, 0, 0)] + palettes[p] for p in range(args.palettes)]
    while len(pal_banks_16) < 3:
        if len(pal_banks_16) == 2:
            pal_banks_16.append(make_intro_slide_palette(palettes[0]))
        else:
            pal_banks_16.append([(0, 0, 0)] + palettes[0])

    tiles_png = os.path.join(args.outdir, "tiles.png")
    map_bin = os.path.join(args.outdir, "map.bin")
    pal_file = os.path.join(args.outdir, "palette.pal")
    leader_pal_file = os.path.join(args.outdir, "leader.pal")

    write_tiles_png(unique_tiles, palettes[0], tiles_png)
    with open(map_bin, "wb") as f:
        f.write(map_bytes)
    write_jasc_pal48(pal_banks_16, pal_file)
    write_jasc_pal48(transform_leader_palette(pal_banks_16, preset=args.leader_preset), leader_pal_file)

    # Always run strict GBA decode self-check
    decoded_normal = decode_gba_bg(tiles_png, map_bin, pal_file)
    decoded_leader = decode_gba_bg(tiles_png, map_bin, leader_pal_file)

    if args.preview_dir:
        os.makedirs(args.preview_dir, exist_ok=True)
        decoded_normal.save(os.path.join(args.preview_dir, "normal_1x.png"))
        decoded_leader.save(os.path.join(args.preview_dir, "leader_1x.png"))

    bank_counts = {p: int(np.sum(assign == p)) for p in range(args.palettes)}
    print(
        f"OK {os.path.basename(args.outdir)}: tiles={len(unique_tiles)}/511 "
        f"banks={bank_counts} rmse={rmse:.2f} preset={args.leader_preset}"
    )


if __name__ == "__main__":
    main()
