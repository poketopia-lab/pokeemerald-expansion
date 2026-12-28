#!/usr/bin/env python3
"""Validate Colosseum BP Exchange item packs TSV and generate ROM const C header.

Inputs:
  - tools/custom_colosseum/item_packs.tsv (pack_id, item, note)
  - src/data/items.h (used to verify every ITEM_* exists, is eligible, and that
    MEGA_1..MEGA_5 cover 100% of HOLD_EFFECT_MEGA_STONE items, Z_1..Z_3 cover
    100% of HOLD_EFFECT_Z_CRYSTAL items, and BERRIES covers 100% of battle-effect
    POCKET_BERRIES items with zero duplicates and zero omissions)

Output:
  - src/data/custom/generated_item_packs.h (gitignored, ROM const)
"""

from __future__ import annotations

import argparse
from dataclasses import dataclass
import os
import pathlib
import re
import sys
import tempfile

PACK_TSV_HEADER: tuple[str, ...] = ("pack_id", "item", "note")

# Ordered pack IDs matching COLOSSEUM_ITEM_PACK_* indices [0..11].
PACK_ORDER: tuple[str, ...] = (
    "CHOICE",
    "DEFENSE",
    "BERRIES",
    "FIELD",
    "MEGA_1",
    "MEGA_2",
    "MEGA_3",
    "MEGA_4",
    "MEGA_5",
    "Z_1",
    "Z_2",
    "Z_3",
)

MEGA_PACK_IDS: frozenset[str] = frozenset({"MEGA_1", "MEGA_2", "MEGA_3", "MEGA_4", "MEGA_5"})
Z_PACK_IDS: frozenset[str] = frozenset({"Z_1", "Z_2", "Z_3"})

# Item definitions whose entries are gated off on vanilla Emerald or non-battle e-Reader items.
EXCLUDED_BATTLE_BERRIES: frozenset[str] = frozenset({"ITEM_ENIGMA_BERRY_E_READER"})


@dataclass(frozen=True)
class ItemMeta:
    """Minimal item classification parsed directly from src/data/items.h."""

    name: str
    pocket: str
    hold_effect: str
    is_mail: bool


def _parse_items_header(items_h_path: pathlib.Path) -> dict[str, ItemMeta]:
    """Parse src/data/items.h designated initializers into an ItemMeta dictionary.

    Args:
      items_h_path: Path to src/data/items.h.
    Returns:
      Mapping from ITEM_* symbol to ItemMeta.
    Raises:
      FileNotFoundError: If src/data/items.h does not exist.
      ValueError: If no ITEM_* entries could be parsed.
    """
    if not items_h_path.is_file():
        raise FileNotFoundError(f"items.h not found: {items_h_path}")

    text = items_h_path.read_text(encoding="utf-8")
    pat = re.compile(r"\[(ITEM_[A-Z0-9_]+)\]\s*=\s*\{(.*?)\n\s*\},", re.DOTALL)
    items: dict[str, ItemMeta] = {}

    for m in pat.finditer(text):
        sym, body = m.group(1), m.group(2)
        if sym == "ITEM_NONE":
            continue
        pkt_m = re.search(r"\.pocket\s*=\s*(POCKET_[A-Z0-9_]+)", body)
        he_m = re.search(r"\.holdEffect\s*=\s*(HOLD_EFFECT_[A-Z0-9_]+)", body)
        type_m = re.search(r"\.type\s*=\s*(ITEM_USE_[A-Z0-9_]+)", body)
        pocket = pkt_m.group(1) if pkt_m else "POCKET_NONE"
        hold_effect = he_m.group(1) if he_m else "HOLD_EFFECT_NONE"
        is_mail = (type_m is not None and type_m.group(1) == "ITEM_USE_MAIL")
        items[sym] = ItemMeta(name=sym, pocket=pocket, hold_effect=hold_effect, is_mail=is_mail)

    if not items:
        raise ValueError(f"No [ITEM_*] entries parsed from {items_h_path}")
    return items


def _read_item_packs_tsv(path: pathlib.Path) -> dict[str, list[str]]:
    """Read and structurally validate item_packs.tsv.

    Args:
      path: Path to item_packs.tsv.
    Returns:
      Ordered dict mapping every pack_id in PACK_ORDER to its list of ITEM_* symbols.
    Raises:
      FileNotFoundError: If path does not exist.
      ValueError: On header mismatch, unknown pack_id, malformed row, or duplicate item.
    """
    if not path.is_file():
        raise FileNotFoundError(f"item_packs.tsv not found: {path}")

    packs: dict[str, list[str]] = {pid: [] for pid in PACK_ORDER}
    seen_items: dict[str, str] = {}
    header_seen = False

    for line_no, raw_line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1):
        stripped = raw_line.strip()
        if not stripped or stripped.startswith("#"):
            continue
        cells = raw_line.split("\t")
        if not header_seen:
            actual = tuple(c.strip() for c in cells)
            if actual != PACK_TSV_HEADER:
                raise ValueError(f"{path}:{line_no}: header mismatch, expected {PACK_TSV_HEADER}, got {actual}")
            header_seen = True
            continue
        if len(cells) != len(PACK_TSV_HEADER):
            raise ValueError(f"{path}:{line_no}: expected {len(PACK_TSV_HEADER)} columns, got {len(cells)}")

        pack_id = cells[0].strip()
        item_sym = cells[1].strip()
        if pack_id not in packs:
            raise ValueError(f"{path}:{line_no}: unknown pack_id '{pack_id}'")
        if not re.fullmatch(r"ITEM_[A-Z0-9_]+", item_sym) or item_sym == "ITEM_NONE":
            raise ValueError(f"{path}:{line_no}: invalid item symbol '{item_sym}'")
        if item_sym in seen_items:
            raise ValueError(
                f"{path}:{line_no}: duplicate item '{item_sym}' (already assigned to pack '{seen_items[item_sym]}')"
            )

        seen_items[item_sym] = pack_id
        packs[pack_id].append(item_sym)

    if not header_seen:
        raise ValueError(f"{path}: missing required header {PACK_TSV_HEADER}")

    for pid in PACK_ORDER:
        if not packs[pid]:
            raise ValueError(f"{path}: pack '{pid}' has 0 items")
    return packs


def validate_packs(packs: dict[str, list[str]], items_meta: dict[str, ItemMeta]) -> tuple[int, int, int]:
    """Validate item existence, eligibility, and complete Mega/Z/Berry coverage.

    Args:
      packs: Parsed pack_id -> item list mapping.
      items_meta: Parsed src/data/items.h metadata.
    Returns:
      Tuple (mega_stone_count, z_crystal_count, battle_berry_count).
    Raises:
      ValueError: If any item is unknown, ineligible, misclassified, missing, or duplicated.
    """
    expected_megas = {
        sym for sym, meta in items_meta.items() if meta.hold_effect == "HOLD_EFFECT_MEGA_STONE"
    }
    expected_z = {
        sym for sym, meta in items_meta.items() if meta.hold_effect == "HOLD_EFFECT_Z_CRYSTAL"
    }
    expected_berries = {
        sym
        for sym, meta in items_meta.items()
        if meta.pocket == "POCKET_BERRIES"
        and meta.hold_effect != "HOLD_EFFECT_NONE"
        and sym not in EXCLUDED_BATTLE_BERRIES
    }

    actual_megas: set[str] = set()
    actual_z: set[str] = set()

    for pid, item_list in packs.items():
        for sym in item_list:
            meta = items_meta.get(sym)
            if meta is None:
                raise ValueError(f"Pack '{pid}' references unknown item '{sym}'")
            if meta.pocket == "POCKET_KEY_ITEMS" or meta.is_mail:
                raise ValueError(f"Pack '{pid}' contains ineligible Key/Mail item '{sym}'")

            if meta.hold_effect == "HOLD_EFFECT_MEGA_STONE":
                if pid not in MEGA_PACK_IDS:
                    raise ValueError(f"Mega Stone '{sym}' must belong to MEGA_1..MEGA_5, found in '{pid}'")
                actual_megas.add(sym)
            elif pid in MEGA_PACK_IDS and pid != "MEGA_5":
                raise ValueError(f"Non-Mega Stone '{sym}' is only allowed in MEGA_5, found in '{pid}'")

            if meta.hold_effect == "HOLD_EFFECT_Z_CRYSTAL":
                if pid not in Z_PACK_IDS:
                    raise ValueError(f"Z-Crystal '{sym}' must belong to Z_1..Z_3, found in '{pid}'")
                actual_z.add(sym)
            elif pid in Z_PACK_IDS:
                raise ValueError(f"Non-Z-Crystal '{sym}' placed in Z pack '{pid}'")

    missing_megas = sorted(expected_megas - actual_megas)
    if missing_megas:
        raise ValueError(f"Missing {len(missing_megas)} Mega Stones from MEGA_1..MEGA_5: {missing_megas}")

    missing_z = sorted(expected_z - actual_z)
    if missing_z:
        raise ValueError(f"Missing {len(missing_z)} Z-Crystals from Z_1..Z_3: {missing_z}")

    actual_berries = set(packs["BERRIES"])
    missing_berries = sorted(expected_berries - actual_berries)
    extra_berries = sorted(actual_berries - expected_berries)
    if missing_berries or extra_berries:
        raise ValueError(
            f"BERRIES pack mismatch: missing={missing_berries}, extra={extra_berries}"
        )

    return len(actual_megas), len(actual_z), len(actual_berries)


def render_header(
    packs: dict[str, list[str]],
    mega_count: int,
    z_count: int,
    berry_count: int,
) -> str:
    """Emit deterministic ROM const C tables for Colosseum BP item packs.

    Args:
      packs: Validated pack_id -> item list mapping.
      mega_count: Verified count of Mega Stones across MEGA_1..MEGA_5.
      z_count: Verified count of Z-Crystals across Z_1..Z_3.
      berry_count: Verified count of battle berries in BERRIES.
    Returns:
      Full header text ready to write atomically to generated_item_packs.h.
    """
    pool: list[str] = []
    spans: list[tuple[str, int, int]] = []
    for pid in PACK_ORDER:
        offset = len(pool)
        items = packs[pid]
        pool.extend(items)
        spans.append((pid, offset, len(items)))

    lines: list[str] = [
        "/* AUTO-GENERATED FILE — DO NOT EDIT DIRECTLY.",
        " * Generated by tools/custom_colosseum/gen_item_packs.py from",
        " * tools/custom_colosseum/item_packs.tsv and src/data/items.h.",
        " */",
        "#ifndef GUARD_DATA_CUSTOM_GENERATED_ITEM_PACKS_H",
        "#define GUARD_DATA_CUSTOM_GENERATED_ITEM_PACKS_H",
        "",
        '#include "global.h"',
        '#include "constants/items.h"',
        "",
        f"#define CUSTOM_COLOSSEUM_ITEM_PACK_COUNT         {len(PACK_ORDER)}u",
        f"#define CUSTOM_COLOSSEUM_ITEM_PACK_POOL_COUNT    {len(pool)}u",
        f"#define CUSTOM_COLOSSEUM_MEGA_STONE_PACK_TOTAL   {mega_count}u",
        f"#define CUSTOM_COLOSSEUM_Z_CRYSTAL_PACK_TOTAL    {z_count}u",
        f"#define CUSTOM_COLOSSEUM_BATTLE_BERRY_PACK_TOTAL {berry_count}u",
        "",
    ]

    for idx, pid in enumerate(PACK_ORDER):
        lines.append(f"#define COLOSSEUM_ITEM_PACK_{pid:<8} {idx}u")

    lines.extend([
        "",
        "struct CustomColosseumItemPackSpan",
        "{",
        "    u16 offset;",
        "    u16 count;",
        "};",
        "",
        "static const u16 sCustomColosseumItemPackPool[CUSTOM_COLOSSEUM_ITEM_PACK_POOL_COUNT] =",
        "{",
    ])

    for pid, offset, count in spans:
        lines.append(f"    /* {pid} ({count} items, offset {offset}) */")
        chunk = packs[pid]
        for i in range(0, len(chunk), 4):
            row = ", ".join(chunk[i : i + 4])
            lines.append(f"    {row},")

    lines.extend([
        "};",
        "",
        "static const struct CustomColosseumItemPackSpan sCustomColosseumItemPackSpans[CUSTOM_COLOSSEUM_ITEM_PACK_COUNT] =",
        "{",
    ])

    for pid, offset, count in spans:
        lines.append(
            f"    [COLOSSEUM_ITEM_PACK_{pid}] = {{ .offset = {offset}u, .count = {count}u }},"
        )

    lines.extend([
        "};",
        "",
        "STATIC_ASSERT(ARRAY_COUNT(sCustomColosseumItemPackPool) == CUSTOM_COLOSSEUM_ITEM_PACK_POOL_COUNT,",
        "              CustomColosseumItemPackPoolCountMismatch);",
        "STATIC_ASSERT(ARRAY_COUNT(sCustomColosseumItemPackSpans) == CUSTOM_COLOSSEUM_ITEM_PACK_COUNT,",
        "              CustomColosseumItemPackSpanCountMismatch);",
        "",
        "#endif // GUARD_DATA_CUSTOM_GENERATED_ITEM_PACKS_H",
        "",
    ])
    return "\n".join(lines)


def _atomic_write_if_changed(path: pathlib.Path, content: str) -> bool:
    """Atomically write content only when changed so Make timestamps stay stable.

    Args:
      path: Destination output file path.
      content: New UTF-8 file text.
    Returns:
      True if file was created or updated, False if already identical.
    """
    if path.is_file() and path.read_text(encoding="utf-8") == content:
        return False
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, tmp_name = tempfile.mkstemp(prefix=".gen_item_packs_", dir=str(path.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as f:
            f.write(content)
        os.replace(tmp_name, path)
    except BaseException:
        if os.path.exists(tmp_name):
            os.unlink(tmp_name)
        raise
    return True


def _run_self_test(repo_root: pathlib.Path, tsv_path: pathlib.Path) -> None:
    """Verify positive generation and negative error-detection guards.

    Args:
      repo_root: Repository root containing src/data/items.h.
      tsv_path: Production tools/custom_colosseum/item_packs.tsv path.
    Raises:
      AssertionError: If any validation guard fails to reject malformed input.
    """
    items_meta = _parse_items_header(repo_root / "src" / "data" / "items.h")
    packs = _read_item_packs_tsv(tsv_path)
    mega_c, z_c, berry_c = validate_packs(packs, items_meta)
    assert mega_c == 92, f"Expected 92 Mega Stones, got {mega_c}"
    assert z_c == 35, f"Expected 35 Z-Crystals, got {z_c}"
    assert berry_c == 47, f"Expected 47 Battle Berries, got {berry_c}"

    # Negative 1: missing Mega Stone must fail.
    broken_missing = {k: list(v) for k, v in packs.items()}
    broken_missing["MEGA_1"].remove("ITEM_AUDINITE")
    try:
        validate_packs(broken_missing, items_meta)
        raise AssertionError("Expected missing Mega Stone to raise ValueError")
    except ValueError as exc:
        assert "ITEM_AUDINITE" in str(exc)

    # Negative 2: duplicate item across packs must fail at TSV parse time.
    with tempfile.TemporaryDirectory() as td:
        dup_tsv = pathlib.Path(td) / "dup.tsv"
        raw = tsv_path.read_text(encoding="utf-8") + "\nCHOICE\tITEM_AUDINITE\tdup test\n"
        dup_tsv.write_text(raw, encoding="utf-8")
        try:
            _read_item_packs_tsv(dup_tsv)
            raise AssertionError("Expected duplicate item to raise ValueError")
        except ValueError as exc:
            assert "duplicate" in str(exc)

    # Negative 3: Mega Stone placed outside MEGA_1..MEGA_5 must fail.
    broken_cat = {k: list(v) for k, v in packs.items()}
    broken_cat["MEGA_1"].remove("ITEM_AUDINITE")
    broken_cat["CHOICE"].append("ITEM_AUDINITE")
    try:
        validate_packs(broken_cat, items_meta)
        raise AssertionError("Expected misplaced Mega Stone to raise ValueError")
    except ValueError as exc:
        assert "MEGA_1..MEGA_5" in str(exc)

    # Negative 4: Key Item placed in pack must fail.
    broken_key = {k: list(v) for k, v in packs.items()}
    broken_key["CHOICE"].append("ITEM_OMNI_RING")
    try:
        validate_packs(broken_key, items_meta)
        raise AssertionError("Expected Key Item to raise ValueError")
    except ValueError as exc:
        assert "Key/Mail" in str(exc)

    print(f"gen_item_packs.py --self-test PASS (megas={mega_c}, z={z_c}, berries={berry_c})")


def main(argv: list[str] | None = None) -> int:
    """CLI entrypoint for Colosseum item pack validation and header generation."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--input", type=pathlib.Path, default=None)
    parser.add_argument("--output", type=pathlib.Path, default=None)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args(argv)

    repo_root = args.repo_root.resolve()
    tsv_path = (args.input or (repo_root / "tools" / "custom_colosseum" / "item_packs.tsv")).resolve()

    if args.self_test:
        _run_self_test(repo_root, tsv_path)
        return 0

    output_path = (args.output or (repo_root / "src" / "data" / "custom" / "generated_item_packs.h")).resolve()
    items_meta = _parse_items_header(repo_root / "src" / "data" / "items.h")
    packs = _read_item_packs_tsv(tsv_path)
    mega_c, z_c, berry_c = validate_packs(packs, items_meta)
    header = render_header(packs, mega_c, z_c, berry_c)
    _atomic_write_if_changed(output_path, header)
    return 0


if __name__ == "__main__":
    sys.exit(main())
