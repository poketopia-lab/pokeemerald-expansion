#!/usr/bin/env python3
"""Prepare 1x nearest-neighbor transparent PNG sprites from emerald-poketopia graphics/
for the 720x480 mGBA Lua overlay PoC (written to /tmp, never modifying repo assets).
"""

from __future__ import annotations

import argparse
from pathlib import Path
from PIL import Image


def extract_transparent(src: Path, dst: Path, crop_box: tuple[int, int, int, int] | None = None) -> None:
    """Convert palette-indexed GBA PNG to RGBA with palette index 0 transparent."""
    im = Image.open(src)
    if crop_box is not None:
        im = im.crop(crop_box)
    if im.mode == "P":
        rgba = im.convert("RGBA")
        # Treat palette index 0 pixels as fully transparent (GBA hardware convention).
        idx_data = list(im.get_flattened_data() if hasattr(im, "get_flattened_data") else im.getdata())
        rgba_data = list(rgba.get_flattened_data() if hasattr(rgba, "get_flattened_data") else rgba.getdata())
        out_data = [
            (r, g, b, 0) if idx == 0 else (r, g, b, 255)
            for idx, (r, g, b, _) in zip(idx_data, rgba_data)
        ]
        rgba.putdata(out_data)
        im = rgba
    else:
        im = im.convert("RGBA")
    dst.parent.mkdir(parents=True, exist_ok=True)
    im.save(dst)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--repo-root", type=Path, default=Path("."))
    parser.add_argument("--out-dir", type=Path, default=Path("/tmp/poketopia_hd_sprites"))
    args = parser.parse_args()

    gfx = args.repo_root.resolve() / "graphics"
    out = args.out_dir

    # Species ID -> relative icon / front sprite paths
    species_map = {
        1400: ("pokemon/koraidon/icon.png", "pokemon/koraidon/front.png"),
        1379: ("pokemon/flutter_mane/icon.png", "pokemon/flutter_mane/front.png"),
        727:  ("pokemon/incineroar/icon.png", "pokemon/incineroar/anim_front.png"),
        812:  ("pokemon/rillaboom/icon.png", "pokemon/rillaboom/front.png"),
        1230: ("pokemon/urshifu/icon.png", "pokemon/urshifu/rapid_strike/front.png"),
        591:  ("pokemon/amoonguss/icon.png", "pokemon/amoonguss/front.png"),
        1089: ("pokemon/arceus/icon.png", "pokemon/arceus/anim_front.png"),
        892:  ("pokemon/urshifu/icon.png", "pokemon/urshifu/front.png"),
        1401: ("pokemon/miraidon/icon.png", "pokemon/miraidon/front.png"),
        1192: ("pokemon/silvally/icon.png", "pokemon/silvally/front.png"),
        1395: ("pokemon/chien_pao/icon.png", "pokemon/chien_pao/front.png"),
    }

    for sid, (icon_rel, front_rel) in species_map.items():
        icon_src = gfx / icon_rel
        if icon_src.is_file():
            # Frame 0 is top 32x32 of 32x64 icon sheet.
            extract_transparent(icon_src, out / f"icon_{sid}.png", (0, 0, 32, 32))
        front_src = gfx / front_rel
        if front_src.is_file():
            # Frame 0 is top 64x64.
            extract_transparent(front_src, out / f"front_{sid}.png", (0, 0, 64, 64))

    # Type badges (32x16, opaque pill badges)
    type_files = {
        1: "normal.png",
        2: "fight.png",
        3: "flying.png",
        4: "poison.png",
        5: "ground.png",
        6: "rock.png",
        7: "bug.png",
        8: "ghost.png",
        9: "steel.png",
        10: "mystery.png",
        11: "fire.png",
        12: "water.png",
        13: "grass.png",
        14: "electric.png",
        15: "psychic.png",
        16: "ice.png",
        17: "dragon.png",
        18: "dark.png",
        19: "fairy.png",
    }
    for tid, fname in type_files.items():
        p = gfx / "types" / fname
        if p.is_file():
            extract_transparent(p, out / f"type_{tid}.png", (0, 0, 32, 16))

    # Held item icon: 8x8 at (0, 0) in hold_icons.png
    hold_src = gfx / "party_menu/hold_icons.png"
    if hold_src.is_file():
        extract_transparent(hold_src, out / "hold_icon.png", (0, 0, 8, 8))

    print(f"Prepared transparent 1x sprites in {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
