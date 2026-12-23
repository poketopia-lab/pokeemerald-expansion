#!/usr/bin/env python3
"""
Generate the packed all-generation learnable-move table for the custom move editor.

Inputs:
  - tools/learnset_helpers/porymoves_files/*.json (Gen 1..9 + ZA learnset snapshots)
  - include/constants/species.h (canonical SPECIES_* identifiers and alias map)
  - include/constants/moves.h (valid standard MOVE_* constants below MOVES_COUNT_GEN9)

Output:
  - src/data/custom/generated_learnables.h (gitignored, built via Makefile)

Each entry is packed into a single u16:
  bits [10:0]  -> enum Move ID (< 2048)
  bits [15:11] -> 5-bit historical source bitmask:
                  bit 0: Level-up
                  bit 1: Pre-evolution
                  bit 2: Egg move
                  bit 3: TM / HM / TR
                  bit 4: Move Tutor
"""

from __future__ import annotations

import argparse
import json
import os
import pathlib
import re
import sys

SRC_LEVEL = 1 << 0
SRC_PRE_EVO = 1 << 1
SRC_EGG = 1 << 2
SRC_TM = 1 << 3
SRC_TUTOR = 1 << 4

MAX_MOVE_ID = 0x07FF
MAX_POOL_OFFSET = (1 << 20) - 1
MAX_SPECIES_COUNT = (1 << 12) - 1

# Explicit key normalizations for the 5 punctuation / accented keys in porymoves JSONs.
KEY_NORMALIZATION_MAP: dict[str, str] = {
    "FLABÉBÉ": "FLABEBE",
    "FLABÃ©BÃ©": "FLABEBE",
    "MIME JR.": "MIME_JR",
    "MR. MIME": "MR_MIME",
    "MR. RIME": "MR_RIME",
    "PORYGON-Z": "PORYGON_Z",
}


def parse_species_table(species_h_path: pathlib.Path) -> tuple[set[str], dict[str, str]]:
    """
    Parse include/constants/species.h to collect defined SPECIES_* constants and alias links.

    Returns:
      (valid_species, alias_map) where alias_map maps alias -> canonical SPECIES_* target.
    """
    # Guard: fail loudly if the species header is missing.
    if not species_h_path.is_file():
        raise FileNotFoundError(f"species header not found: {species_h_path}")

    text = species_h_path.read_text(encoding="utf-8")
    valid_species = set(re.findall(r"\b(SPECIES_[A-Z0-9_]+)\b", text))

    # Collect both `#define SPECIES_A SPECIES_B` and `SPECIES_A = SPECIES_B` enum aliases.
    raw_aliases: dict[str, str] = {}
    alias_pattern = re.compile(
        r"(?:#define\s+(SPECIES_[A-Z0-9_]+)\s+(SPECIES_[A-Z0-9_]+)"
        r"|\b(SPECIES_[A-Z0-9_]+)\s*=\s*(SPECIES_[A-Z0-9_]+))"
    )
    for match in alias_pattern.finditer(text):
        src = match.group(1) or match.group(3)
        dst = match.group(2) or match.group(4)
        if src != dst and dst in valid_species:
            raw_aliases[src] = dst

    # Flatten transitive alias chains (A -> B -> C becomes A -> C) with cycle guard.
    alias_map: dict[str, str] = {}
    for src in raw_aliases:
        cur = src
        visited: set[str] = set()
        while cur in raw_aliases and cur not in visited:
            visited.add(cur)
            cur = raw_aliases[cur]
        alias_map[src] = cur

    # Return both the full symbol set and the flattened canonical alias lookup.
    return valid_species, alias_map


def parse_standard_moves(moves_h_path: pathlib.Path) -> dict[str, int]:
    """
    Parse include/constants/moves.h to obtain valid standard moves before MOVES_COUNT_GEN9.

    Returns:
      Ordered dict mapping MOVE_* name -> deterministic declaration order index.
    """
    # Guard: require the moves header and MOVES_COUNT_GEN9 boundary marker.
    if not moves_h_path.is_file():
        raise FileNotFoundError(f"moves header not found: {moves_h_path}")

    text = moves_h_path.read_text(encoding="utf-8")
    start = text.index("MOVE_NONE")
    end = text.index("MOVES_COUNT_GEN9")
    chunk = text[start:end]

    # Preserve declaration order so generated per-species slices are stably sorted by move ID.
    move_order: dict[str, int] = {}
    for name in re.findall(r"\b(MOVE_[A-Z0-9_]+)\b", chunk):
        if name == "MOVE_NONE":
            continue
        if name not in move_order:
            move_order[name] = len(move_order) + 1

    # Return move symbol -> declaration ordinal map.
    return move_order


def normalize_species_key(
    raw_key: str,
    valid_species: set[str],
    alias_map: dict[str, str],
) -> str | None:
    """
    Normalize a raw porymoves JSON species key into a canonical SPECIES_* enum identifier.

    Returns:
      Canonical SPECIES_* identifier, or None if the key does not exist in species.h.
    """
    # Apply explicit punctuation / encoding overrides before building the SPECIES_ prefix.
    normalized = KEY_NORMALIZATION_MAP.get(raw_key, raw_key)
    if normalized.startswith("SPECIES_"):
        candidate = normalized
    else:
        candidate = f"SPECIES_{normalized}"

    # Guard: skip unknown keys instead of emitting uncompilable C constants.
    if candidate not in valid_species:
        return None

    # Resolve aliases so designated initializers never trigger -Woverride-init.
    return alias_map.get(candidate, candidate)


def collect_all_learnables(
    porymoves_dir: pathlib.Path,
    valid_species: set[str],
    alias_map: dict[str, str],
    move_order: dict[str, int],
) -> dict[str, dict[str, int]]:
    """
    Aggregate all porymoves JSON files into canonical_species -> {move_const: source_mask}.

    Returns:
      Mapping from canonical SPECIES_* symbol to per-move 5-bit source bitmask.
    """
    # Guard: ensure the input directory exists and contains JSON snapshots.
    json_files = sorted(porymoves_dir.glob("*.json"))
    if not json_files:
        raise FileNotFoundError(f"no porymoves JSON files found in: {porymoves_dir}")

    merged: dict[str, dict[str, int]] = {}
    unmatched_keys: set[str] = set()

    # Merge every game snapshot deterministically in sorted filename order.
    for json_path in json_files:
        payload = json.loads(json_path.read_text(encoding="utf-8", errors="replace"))
        for raw_key, record in payload.items():
            if not isinstance(record, dict):
                continue

            canonical = normalize_species_key(raw_key, valid_species, alias_map)
            if canonical is None:
                unmatched_keys.add(raw_key)
                continue

            species_moves = merged.setdefault(canonical, {})

            # Level-up moves are stored as dicts {"Move": "MOVE_...", "Level": N}.
            for entry in record.get("LevelMoves", []):
                move_name = entry["Move"] if isinstance(entry, dict) else entry
                if move_name in move_order:
                    species_moves[move_name] = species_moves.get(move_name, 0) | SRC_LEVEL

            # Remaining sections are plain lists of MOVE_* strings.
            section_bits = (
                ("PreEvoMoves", SRC_PRE_EVO),
                ("EggMoves", SRC_EGG),
                ("TMMoves", SRC_TM),
                ("TutorMoves", SRC_TUTOR),
            )
            for section_name, bit in section_bits:
                for move_name in record.get(section_name, []):
                    if move_name in move_order:
                        species_moves[move_name] = species_moves.get(move_name, 0) | bit

    # Guard: fail fast if an unexpected porymoves species key cannot be mapped.
    if unmatched_keys:
        raise ValueError(f"unmatched porymoves species keys: {sorted(unmatched_keys)}")

    # Return canonical species -> {move: sourceMask} table.
    return merged


def render_header(
    merged: dict[str, dict[str, int]],
    move_order: dict[str, int],
) -> str:
    """
    Render the C header containing the packed u16 learnable pool and O(1) species span table.

    Returns:
      Complete C header source text.
    """
    pool_exprs: list[str] = []
    span_lines: list[str] = []

    # Sort species alphabetically for deterministic diffs and reproducible builds.
    for species_const in sorted(merged.keys()):
        species_moves = merged[species_const]
        if not species_moves:
            continue

        offset = len(pool_exprs)
        sorted_moves = sorted(species_moves.items(), key=lambda item: move_order[item[0]])
        count = len(sorted_moves)

        # Guard: enforce bitfield packing bounds before emitting C code.
        if count > MAX_SPECIES_COUNT:
            raise ValueError(f"{species_const} move count {count} exceeds 12-bit limit {MAX_SPECIES_COUNT}")
        if offset > MAX_POOL_OFFSET:
            raise ValueError(f"pool offset {offset} exceeds 20-bit limit {MAX_POOL_OFFSET}")

        for move_name, src_mask in sorted_moves:
            pool_exprs.append(f"CUSTOM_LEARNABLE_PACK({move_name}, 0x{src_mask:02X}u)")
        span_lines.append(
            f"    [{species_const}] = {{ .offset = {offset}u, .count = {count}u }},"
        )

    total_entries = len(pool_exprs)
    if total_entries > MAX_POOL_OFFSET:
        raise ValueError(f"total pool entries {total_entries} exceeds 20-bit limit {MAX_POOL_OFFSET}")

    # Format pool rows at 4 entries per line for readable generated C output.
    pool_lines: list[str] = []
    for idx in range(0, total_entries, 4):
        chunk = ", ".join(pool_exprs[idx : idx + 4])
        pool_lines.append(f"    {chunk},")

    lines = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_move_editor/gen_learnables.py from",
        " * tools/learnset_helpers/porymoves_files/*.json.",
        " */",
        "#ifndef GUARD_CUSTOM_GENERATED_LEARNABLES_H",
        "#define GUARD_CUSTOM_GENERATED_LEARNABLES_H",
        "",
        "#include \"constants/moves.h\"",
        "#include \"constants/species.h\"",
        "",
        "#define CUSTOM_LEARNABLE_MOVE_MASK  0x07FFu",
        "#define CUSTOM_LEARNABLE_SRC_SHIFT  11u",
        "#define CUSTOM_LEARNABLE_PACK(moveId, srcMask5) \\",
        "    ((u16)((((u32)(srcMask5) & 0x1Fu) << CUSTOM_LEARNABLE_SRC_SHIFT) | ((u32)(moveId) & CUSTOM_LEARNABLE_MOVE_MASK)))",
        "",
        "STATIC_ASSERT(MOVES_COUNT <= CUSTOM_LEARNABLE_MOVE_MASK, CustomLearnableMoveIdFits11Bits);",
        "",
        "struct CustomLearnableSpan",
        "{",
        "    u32 offset:20;",
        "    u32 count:12;",
        "};",
        "",
        "STATIC_ASSERT(sizeof(struct CustomLearnableSpan) == 4, CustomLearnableSpanSize4B);",
        "",
        f"#define CUSTOM_LEARNABLE_POOL_COUNT {total_entries}u",
        "",
        "static const u16 sCustomLearnablePool[CUSTOM_LEARNABLE_POOL_COUNT] =",
        "{",
        *pool_lines,
        "};",
        "",
        "static const struct CustomLearnableSpan sCustomLearnableSpans[NUM_SPECIES] =",
        "{",
        *span_lines,
        "};",
        "",
        "#endif // GUARD_CUSTOM_GENERATED_LEARNABLES_H",
        "",
    ]

    # Return rendered header string with trailing newline.
    return "\n".join(lines)


def write_atomic_if_changed(output_path: pathlib.Path, content: str) -> bool:
    """
    Write generated header atomically, skipping rewrite when bytes are identical
    so incremental Make builds do not recompile unchanged targets needlessly.

    Returns:
      TRUE when output_path was created or updated; FALSE when already up to date.
    """
    output_path.parent.mkdir(parents=True, exist_ok=True)
    if output_path.is_file() and output_path.read_text(encoding="utf-8") == content:
        return False

    tmp_path = output_path.with_suffix(f"{output_path.suffix}.tmp.{os.getpid()}")
    tmp_path.write_text(content, encoding="utf-8")
    os.replace(tmp_path, output_path)
    return True


def main() -> int:
    """
    CLI entry point invoked by Makefile to regenerate generated_learnables.h.

    Returns:
      0 on success.
    """
    parser = argparse.ArgumentParser(description="Generate all-gen custom learnable move table.")
    parser.add_argument(
        "--porymoves-dir",
        type=pathlib.Path,
        default=pathlib.Path("tools/learnset_helpers/porymoves_files"),
    )
    parser.add_argument(
        "--species-header",
        type=pathlib.Path,
        default=pathlib.Path("include/constants/species.h"),
    )
    parser.add_argument(
        "--moves-header",
        type=pathlib.Path,
        default=pathlib.Path("include/constants/moves.h"),
    )
    parser.add_argument(
        "--output",
        type=pathlib.Path,
        default=pathlib.Path("src/data/custom/generated_learnables.h"),
    )
    args = parser.parse_args()

    valid_species, alias_map = parse_species_table(args.species_header)
    move_order = parse_standard_moves(args.moves_header)
    merged = collect_all_learnables(args.porymoves_dir, valid_species, alias_map, move_order)
    header_text = render_header(merged, move_order)
    write_atomic_if_changed(args.output, header_text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
