#!/usr/bin/env python3
"""Audit Emerald TM, field item, hidden item, and unused event flags.

This read-only inventory tool evaluates `include/constants/flags.h` for the
Emerald target using `arm-none-eabi-cpp`, separates active Emerald maps from
FRLG-only maps via `data/maps/map_groups.json`, checks build constraints in
`asm/macros/map.inc`, and reports reusable flag capacity.

It can also emit a guarded `flag_overrides.h` preview for strictly unreferenced
Emerald `FLAG_ITEM_*` definitions without touching vanilla map files.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path
from typing import Dict, Iterable, List, Optional, Sequence, Set, Tuple

TARGET_CATEGORIES: Tuple[str, ...] = (
    "FLAG_ITEM_",
    "FLAG_HIDDEN_ITEM_",
    "FLAG_RECEIVED_TM_",
)

DEFAULT_CPP_CANDIDATES: Tuple[str, ...] = (
    "arm-none-eabi-cpp",
    "/opt/devkitpro/devkitARM/bin/arm-none-eabi-cpp",
)

# Restrict macro evaluation to integer arithmetic tokens only.
SAFE_INT_EXPR_RE = re.compile(r"^[0-9a-fA-FxXuUlL\s()+\-*/%&|^~<>]+$")
IDENT_RE = re.compile(r"\b[A-Za-z_][A-Za-z0-9_]*\b")
TARGET_TOKEN_RE = re.compile(
    r"\b(FLAG_(?:ITEM|HIDDEN_ITEM|RECEIVED_TM)_[A-Za-z0-9_]+)\b"
)


def find_arm_cpp(explicit_cpp: Optional[str] = None) -> str:
    """Resolve the `arm-none-eabi-cpp` executable path.

    Args:
        explicit_cpp: Optional path passed via CLI `--cpp`.

    Returns:
        Absolute or PATH-resolvable path to `arm-none-eabi-cpp`.

    Raises:
        FileNotFoundError: If no usable `arm-none-eabi-cpp` binary is found.
    """
    # Prefer an explicit CLI override when supplied.
    if explicit_cpp:
        if Path(explicit_cpp).is_file() or shutil.which(explicit_cpp):
            return explicit_cpp
        raise FileNotFoundError(f"Specified preprocessor not found: {explicit_cpp}")

    # Check DEVKITARM environment variable used by the repo Makefile.
    devkitarm = os.environ.get("DEVKITARM")
    if devkitarm:
        candidate = Path(devkitarm) / "bin" / "arm-none-eabi-cpp"
        if candidate.is_file():
            return str(candidate)

    # Fall back to PATH and the standard devkitPro install location.
    for cand in DEFAULT_CPP_CANDIDATES:
        resolved = shutil.which(cand)
        if resolved:
            return resolved
        if Path(cand).is_file():
            return cand

    raise FileNotFoundError(
        "arm-none-eabi-cpp not found. Set DEVKITARM or pass --cpp."
    )


def load_emerald_flag_macros(repo_root: Path, cpp_bin: str) -> Dict[str, str]:
    """Dump preprocessor macro definitions from `include/constants/flags.h`.

    Precondition:
        `repo_root / "include/constants/flags.h"` exists.

    Args:
        repo_root: Repository root directory.
        cpp_bin: Path to `arm-none-eabi-cpp`.

    Returns:
        Mapping of macro name to raw replacement text under `-DEMERALD -DMODERN=1`.

    Raises:
        RuntimeError: If `arm-none-eabi-cpp` exits with a non-zero status.
    """
    cmd = [
        cpp_bin,
        "-DEMERALD",
        "-DMODERN=1",
        "-iquote",
        "include",
        "-dM",
        "include/constants/flags.h",
    ]
    proc = subprocess.run(
        cmd,
        cwd=repo_root,
        capture_output=True,
        text=True,
        check=False,
    )
    # Fail loudly if the header cannot be preprocessed cleanly.
    if proc.returncode != 0:
        raise RuntimeError(
            f"Preprocessor failed ({proc.returncode}): {proc.stderr.strip()}"
        )

    macros: Dict[str, str] = {}
    for line in proc.stdout.splitlines():
        if not line.startswith("#define "):
            continue
        body = line[len("#define ") :]
        parts = body.split(None, 1)
        if len(parts) == 2 and "(" not in parts[0]:
            macros[parts[0]] = parts[1].strip()
    return macros


def evaluate_macro_int(
    expr: str, macros: Dict[str, str], seen: Optional[Set[str]] = None
) -> int:
    """Recursively evaluate an integer C macro expression.

    Args:
        expr: Macro body or symbol name to evaluate.
        macros: Preprocessor macro table from `load_emerald_flag_macros`.
        seen: Internal cycle-detection set.

    Returns:
        Evaluated Python integer value.

    Raises:
        ValueError: If a cyclic reference or non-arithmetic token is encountered.
    """
    visited = set() if seen is None else seen

    def _replace_ident(match: re.Match[str]) -> str:
        token = match.group(0)
        if token in macros:
            # Guard against recursive macro definitions.
            if token in visited:
                raise ValueError(f"Cyclic macro definition detected: {token}")
            return f"({evaluate_macro_int(macros[token], macros, visited | {token})})"
        return token

    expanded = IDENT_RE.sub(_replace_ident, expr)
    # Strip C integer suffixes (e.g. 0x10U) before validating expression safety.
    cleaned = re.sub(r"\b(0[xX][0-9a-fA-F]+|\d+)[uUlL]+\b", r"\1", expanded)
    if not SAFE_INT_EXPR_RE.match(cleaned):
        raise ValueError(f"Unsupported non-integer macro expression: {expr!r} -> {cleaned!r}")
    return int(eval(cleaned, {"__builtins__": {}}, {}))


def load_active_emerald_maps(repo_root: Path) -> Set[str]:
    """Return active Emerald map folder names from `data/maps/map_groups.json`.

    Excludes `*_Frlg` map groups so the result matches Emerald's `mapjson` output
    even on a clean checkout before `data/maps/events.inc` has been generated.

    Args:
        repo_root: Repository root directory.

    Returns:
        Set of active Emerald map directory names.
    """
    mg_path = repo_root / "data/maps/map_groups.json"
    data = json.loads(mg_path.read_text(encoding="utf-8"))
    active: Set[str] = set()
    for group_name in data.get("group_order", []):
        if group_name.endswith("_Frlg"):
            continue
        active.update(data.get(group_name, []))
    return active


def load_item_pockets(repo_root: Path) -> Dict[str, str]:
    """Map `ITEM_*` names (including simple header aliases) to bag pockets.

    Args:
        repo_root: Repository root directory.

    Returns:
        Mapping of `ITEM_*` constant name to `POCKET_*` constant name.
    """
    pockets: Dict[str, str] = {}
    items_info_path = repo_root / "src/data/items.h"
    current_item: Optional[str] = None
    for line in items_info_path.read_text(encoding="utf-8").splitlines():
        item_match = re.match(r"^\s*\[(ITEM_[A-Z0-9_]+)\]\s*=", line)
        if item_match:
            current_item = item_match.group(1)
            continue
        if current_item and ".pocket =" in line:
            pocket_match = re.search(r"POCKET_[A-Z_]+", line)
            if pocket_match:
                pockets[current_item] = pocket_match.group(0)

    # Resolve `#define ITEM_ALIAS ITEM_CANONICAL` and enum `ITEM_ALIAS = ITEM_CANONICAL` aliases.
    items_const_path = repo_root / "include/constants/items.h"
    alias_re = re.compile(
        r"^\s*(?:#define\s+(ITEM_[A-Z0-9_]+)\s+(ITEM_[A-Z0-9_]+)|(ITEM_[A-Z0-9_]+)\s*=\s*(ITEM_[A-Z0-9_]+)\s*,)"
    )
    for line in items_const_path.read_text(encoding="utf-8").splitlines():
        alias_match = alias_re.match(line)
        if alias_match:
            alias_name = alias_match.group(1) or alias_match.group(3)
            target_name = alias_match.group(2) or alias_match.group(4)
            if alias_name and target_name and alias_name not in pockets and target_name in pockets:
                pockets[alias_name] = pockets[target_name]
    return pockets


def list_tracked_files(repo_root: Path, paths: Sequence[str]) -> List[str]:
    """List git-tracked files under the given paths to exclude generated artifacts.

    Args:
        repo_root: Repository root directory.
        paths: Relative directory paths to inspect.

    Returns:
        Sorted list of repository-relative POSIX file paths.

    Raises:
        RuntimeError: If `git ls-files` fails.
    """
    proc = subprocess.run(
        ["git", "ls-files", "--", *paths],
        cwd=repo_root,
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"git ls-files failed: {proc.stderr.strip()}")
    return sorted(line for line in proc.stdout.splitlines() if line)


def check_hidden_item_macro_guard(repo_root: Path) -> Dict[str, object]:
    """Check whether `asm/macros/map.inc` forbids hidden item flags < `FLAG_HIDDEN_ITEMS_START`.

    Args:
        repo_root: Repository root directory.

    Returns:
        Dictionary with `file`, `line`, and `blocks_zero_override` flag.
    """
    macro_path = repo_root / "asm/macros/map.inc"
    for lineno, line in enumerate(
        macro_path.read_text(encoding="utf-8").splitlines(), 1
    ):
        if ".if \\flag < FLAG_HIDDEN_ITEMS_START" in line:
            return {
                "file": "asm/macros/map.inc",
                "line": lineno,
                "blocks_zero_override": True,
            }
    return {
        "file": "asm/macros/map.inc",
        "line": None,
        "blocks_zero_override": False,
    }


def collect_audit(repo_root: Path, cpp_bin: str) -> Dict[str, object]:
    """Run the full Emerald item/TM flag inventory across tracked repository files.

    Args:
        repo_root: Repository root directory.
        cpp_bin: Path to `arm-none-eabi-cpp`.

    Returns:
        Structured dictionary containing counts, ranges, reference breakdowns,
        pocket classifications, constraints, and immediately reusable flag counts.
    """
    macros = load_emerald_flag_macros(repo_root, cpp_bin)
    active_maps = load_active_emerald_maps(repo_root)
    item_pockets = load_item_pockets(repo_root)
    flags_h_lines = (repo_root / "include/constants/flags.h").read_text(
        encoding="utf-8"
    ).splitlines()

    # Collect target definitions declared in include/constants/flags.h.
    defs_by_cat: Dict[str, Dict[str, int]] = {}
    flag_to_cat: Dict[str, str] = {}
    for cat in TARGET_CATEGORIES:
        cat_defs: Dict[str, int] = {}
        pat = re.compile(r"^\s*#define\s+(" + re.escape(cat) + r"[A-Za-z0-9_]+)\b")
        for line in flags_h_lines:
            match = pat.match(line)
            if match:
                name = match.group(1)
                cat_defs[name] = evaluate_macro_int(macros[name], macros)
                flag_to_cat[name] = cat
        defs_by_cat[cat] = cat_defs

    # Collect existing unused non-special Emerald flag slots for capacity context.
    unused_flags: List[Tuple[int, str]] = []
    unused_re = re.compile(r"^\s*#define\s+(FLAG_[A-Za-z0-9_]*UNUSED[A-Za-z0-9_]*)\b")
    special_start = evaluate_macro_int(macros["SPECIAL_FLAGS_START"], macros)
    for line in flags_h_lines:
        match = unused_re.match(line)
        if not match:
            continue
        name = match.group(1)
        val = evaluate_macro_int(macros[name], macros)
        if 0 < val < special_start:
            unused_flags.append((val, name))

    flags_count = evaluate_macro_int(macros["FLAGS_COUNT"], macros)
    num_flag_bytes = (flags_count + 7) // 8

    # Scan tracked files only; skip generated events.inc and flag header definitions.
    tracked_files = list_tracked_files(repo_root, ["data", "src", "include", "test"])

    em_map_refs: Dict[str, Counter[str]] = {c: Counter() for c in TARGET_CATEGORIES}
    em_script_refs: Dict[str, Counter[str]] = {c: Counter() for c in TARGET_CATEGORIES}
    src_refs: Dict[str, Counter[str]] = {c: Counter() for c in TARGET_CATEGORIES}
    test_refs: Dict[str, Counter[str]] = {c: Counter() for c in TARGET_CATEGORIES}
    frlg_map_refs: Dict[str, Counter[str]] = {c: Counter() for c in TARGET_CATEGORIES}
    frlg_script_refs: Dict[str, Counter[str]] = {c: Counter() for c in TARGET_CATEGORIES}

    em_map_files: Dict[str, Set[str]] = {c: set() for c in TARGET_CATEGORIES}
    em_script_files: Dict[str, Set[str]] = {c: set() for c in TARGET_CATEGORIES}
    src_files: Dict[str, Set[str]] = {c: set() for c in TARGET_CATEGORIES}
    frlg_files: Dict[str, Set[str]] = {c: set() for c in TARGET_CATEGORIES}
    src_ref_details: List[Dict[str, object]] = []
    tm_flag_cmds: Dict[str, Counter[str]] = defaultdict(Counter)
    tm_flag_files: Dict[str, Set[str]] = defaultdict(set)

    for rel in tracked_files:
        if rel in ("include/constants/flags.h", "include/constants/flags_frlg.h"):
            continue
        file_path = repo_root / rel
        if not file_path.is_file():
            continue
        text = file_path.read_text(encoding="utf-8", errors="ignore")
        if (
            "FLAG_ITEM_" not in text
            and "FLAG_HIDDEN_ITEM_" not in text
            and "FLAG_RECEIVED_TM_" not in text
        ):
            continue

        for lineno, line in enumerate(text.splitlines(), 1):
            tokens = [tok for tok in TARGET_TOKEN_RE.findall(line) if tok in flag_to_cat]
            if not tokens:
                continue
            for tok in tokens:
                cat = flag_to_cat[tok]
                if rel.startswith("data/maps/"):
                    map_name = rel.split("/")[2]
                    is_emerald = map_name in active_maps
                    if rel.endswith("/map.json"):
                        if is_emerald:
                            em_map_refs[cat][tok] += 1
                            em_map_files[cat].add(rel)
                        else:
                            frlg_map_refs[cat][tok] += 1
                            frlg_files[cat].add(rel)
                    else:
                        if is_emerald:
                            em_script_refs[cat][tok] += 1
                            em_script_files[cat].add(rel)
                            if cat == "FLAG_RECEIVED_TM_":
                                cmd = line.strip().split()[0] if line.strip() else ""
                                tm_flag_cmds[tok][cmd] += 1
                                tm_flag_files[tok].add(rel)
                        else:
                            frlg_script_refs[cat][tok] += 1
                            frlg_files[cat].add(rel)
                elif rel.startswith("data/"):
                    em_script_refs[cat][tok] += 1
                    em_script_files[cat].add(rel)
                elif rel.startswith("src/") or rel.startswith("include/"):
                    src_refs[cat][tok] += 1
                    src_files[cat].add(rel)
                    src_ref_details.append(
                        {"category": cat, "file": rel, "line": lineno, "flag": tok}
                    )
                elif rel.startswith("test/"):
                    test_refs[cat][tok] += 1

    # Classify pocket distribution of active Emerald map item balls and hidden items.
    item_ball_pockets: Counter[str] = Counter()
    hidden_item_pockets: Counter[str] = Counter()
    key_item_events: List[Dict[str, str]] = []
    for map_name in sorted(active_maps):
        map_json = repo_root / "data/maps" / map_name / "map.json"
        if not map_json.is_file():
            continue
        jdata = json.loads(map_json.read_text(encoding="utf-8"))
        for ev in jdata.get("object_events", []):
            fl = ev.get("flag", "")
            if fl in defs_by_cat["FLAG_ITEM_"]:
                item_name = ev.get("trainer_sight_or_berry_tree_id", "")
                pocket = item_pockets.get(item_name, "UNKNOWN")
                item_ball_pockets[pocket] += 1
                if pocket == "POCKET_KEY_ITEMS":
                    key_item_events.append(
                        {"category": "FLAG_ITEM_", "map": map_name, "flag": fl, "item": item_name}
                    )
        for ev in jdata.get("bg_events", []):
            fl = ev.get("flag", "")
            if fl in defs_by_cat["FLAG_HIDDEN_ITEM_"]:
                item_name = ev.get("item", "")
                pocket = item_pockets.get(item_name, "UNKNOWN")
                hidden_item_pockets[pocket] += 1
                if pocket == "POCKET_KEY_ITEMS":
                    key_item_events.append(
                        {
                            "category": "FLAG_HIDDEN_ITEM_",
                            "map": map_name,
                            "flag": fl,
                            "item": item_name,
                        }
                    )

    # Assemble per-category summary.
    categories_out: Dict[str, Dict[str, object]] = {}
    for cat in TARGET_CATEGORIES:
        cat_defs = defs_by_cat[cat]
        nonzero = {k: v for k, v in cat_defs.items() if v != 0}
        zero_stubs = {k: v for k, v in cat_defs.items() if v == 0}
        used_in_em = (
            set(em_map_refs[cat])
            | set(em_script_refs[cat])
            | set(src_refs[cat])
            | set(test_refs[cat])
        )
        unreferenced_nonzero = sorted(
            [{"flag": k, "value": nonzero[k], "hex": hex(nonzero[k])} for k in (set(nonzero) - used_in_em)],
            key=lambda x: x["value"],
        )
        categories_out[cat] = {
            "defined_total": len(cat_defs),
            "emerald_nonzero": len(nonzero),
            "emerald_zero_frlg_stub": len(zero_stubs),
            "emerald_map_json_occurrences": sum(em_map_refs[cat].values()),
            "emerald_map_json_files": len(em_map_files[cat]),
            "emerald_script_occurrences": sum(em_script_refs[cat].values()),
            "emerald_script_files": len(em_script_files[cat]),
            "src_occurrences": sum(src_refs[cat].values()),
            "src_files": sorted(src_files[cat]),
            "test_occurrences": sum(test_refs[cat].values()),
            "frlg_inactive_occurrences": sum(frlg_map_refs[cat].values())
            + sum(frlg_script_refs[cat].values()),
            "frlg_inactive_files": len(frlg_files[cat]),
            "unreferenced_emerald_nonzero": unreferenced_nonzero,
        }

    # Categorize FLAG_RECEIVED_TM_* script roles for planning clarity.
    tm_roles: Dict[str, List[str]] = defaultdict(list)
    for fl in sorted(defs_by_cat["FLAG_RECEIVED_TM_"]):
        cmds = tm_flag_cmds[fl]
        files = sorted(tm_flag_files[fl])
        if any("_Gym/" in f or "_Gym_" in f for f in files):
            tm_roles["gym_leader"].append(fl)
        elif fl == "FLAG_RECEIVED_TM_RETURN":
            tm_roles["story_coupled"].append(fl)
        elif "call_if_set" in cmds:
            tm_roles["npc_visibility_coupled"].append(fl)
        elif set(cmds.keys()) == {"setflag"}:
            tm_roles["write_only"].append(fl)
        else:
            tm_roles["standalone_npc"].append(fl)

    unreferenced_item_flags = categories_out["FLAG_ITEM_"]["unreferenced_emerald_nonzero"]
    return {
        "flags_count": flags_count,
        "num_flag_bytes": num_flag_bytes,
        "active_emerald_maps": len(active_maps),
        "existing_unused_nonzero_flags": len(unused_flags),
        "immediately_reusable_without_map_edits": len(unused_flags)
        + len(unreferenced_item_flags),
        "hidden_item_macro_guard": check_hidden_item_macro_guard(repo_root),
        "categories": categories_out,
        "emerald_item_ball_pockets": dict(item_ball_pockets),
        "emerald_hidden_item_pockets": dict(hidden_item_pockets),
        "key_item_events": key_item_events,
        "src_ref_details": src_ref_details,
        "tm_script_roles": {k: v for k, v in sorted(tm_roles.items())},
    }


def render_unused_flag_overrides(audit: Dict[str, object]) -> str:
    """Render a `#ifndef`-guarded `flag_overrides.h` for strictly unreferenced `FLAG_ITEM_*`.

    Args:
        audit: Output dictionary from `collect_audit`.

    Returns:
        C header content that redirects unreferenced Emerald `FLAG_ITEM_*` macros to `0`.
    """
    unreferenced = audit["categories"]["FLAG_ITEM_"]["unreferenced_emerald_nonzero"]
    lines = [
        "#ifndef GUARD_CUSTOM_FLAG_OVERRIDES_H",
        "#define GUARD_CUSTOM_FLAG_OVERRIDES_H",
        "",
        "/*",
        " * Generated preview by tools/custom_flags/audit_item_flags.py.",
        " * Only includes Emerald FLAG_ITEM_* macros with zero references in active",
        " * Emerald maps, scripts, src/, and test/.",
        " *",
        " * NOTE: Setting flags to 0 does not shrink SaveBlock1.flags[NUM_FLAG_BYTES];",
        " * it only documents retired flag IDs while preserving upstream symbol names.",
        " */",
        "",
    ]
    for entry in unreferenced:
        flag = entry["flag"]
        hex_val = entry["hex"]
        lines.extend(
            [
                f"// Originally {hex_val}; unreferenced in active Emerald maps/scripts/src/test",
                f"#ifndef {flag}",
                f'#error "{flag} was renamed or removed upstream"',
                "#endif",
                f"#undef {flag}",
                f"#define {flag} 0",
                "",
            ]
        )
    lines.append("#endif // GUARD_CUSTOM_FLAG_OVERRIDES_H")
    return "\n".join(lines) + "\n"


def format_text_report(audit: Dict[str, object]) -> str:
    """Format a concise human-readable inventory report.

    Args:
        audit: Output dictionary from `collect_audit`.

    Returns:
        Multi-line summary string.
    """
    lines: List[str] = []
    lines.append("=== Emerald Item & TM Flag Audit ===")
    lines.append(
        f"FLAGS_COUNT={audit['flags_count']} (NUM_FLAG_BYTES={audit['num_flag_bytes']} B), "
        f"active Emerald maps={audit['active_emerald_maps']}"
    )
    lines.append(
        f"Immediately reusable without vanilla map edits: "
        f"{audit['immediately_reusable_without_map_edits']} slots "
        f"(existing FLAG_*UNUSED*={audit['existing_unused_nonzero_flags']} + "
        f"unreferenced FLAG_ITEM_*={len(audit['categories']['FLAG_ITEM_']['unreferenced_emerald_nonzero'])})"
    )
    guard = audit["hidden_item_macro_guard"]
    lines.append(
        f"Hidden item build guard: {guard['file']}:{guard['line']} "
        f"blocks_zero_override={guard['blocks_zero_override']}"
    )
    lines.append("")

    for cat in TARGET_CATEGORIES:
        info = audit["categories"][cat]
        lines.append(f"[{cat}*]")
        lines.append(
            f"  flags.h: total={info['defined_total']}, "
            f"emerald_nonzero={info['emerald_nonzero']}, "
            f"emerald_zero_frlg_stub={info['emerald_zero_frlg_stub']}"
        )
        lines.append(
            f"  Emerald refs: map.json={info['emerald_map_json_occurrences']} ({info['emerald_map_json_files']} files), "
            f"scripts={info['emerald_script_occurrences']} ({info['emerald_script_files']} files), "
            f"src={info['src_occurrences']} ({len(info['src_files'])} files), "
            f"test={info['test_occurrences']}"
        )
        lines.append(
            f"  FRLG inactive refs: {info['frlg_inactive_occurrences']} ({info['frlg_inactive_files']} files)"
        )
        unrefs = info["unreferenced_emerald_nonzero"]
        if unrefs:
            formatted = ", ".join(f"{u['flag']} ({u['hex']})" for u in unrefs)
            lines.append(f"  Unreferenced Emerald nonzero ({len(unrefs)}): {formatted}")

    lines.append("")
    lines.append(f"Emerald FLAG_ITEM_* pockets: {audit['emerald_item_ball_pockets']}")
    lines.append(
        f"Emerald FLAG_HIDDEN_ITEM_* pockets: {audit['emerald_hidden_item_pockets']}"
    )
    lines.append(f"Key item events ({len(audit['key_item_events'])}):")
    for ev in audit["key_item_events"]:
        lines.append(f"  - {ev['category']} {ev['map']}: {ev['flag']} ({ev['item']})")
    lines.append(f"src/ references ({len(audit['src_ref_details'])}):")
    for ref in audit["src_ref_details"]:
        lines.append(f"  - {ref['file']}:{ref['line']} {ref['flag']}")
    lines.append("FLAG_RECEIVED_TM_* script roles:")
    for role, flags in audit["tm_script_roles"].items():
        lines.append(f"  - {role} ({len(flags)}): {', '.join(flags)}")
    return "\n".join(lines)


def run_self_test() -> None:
    """Verify macro evaluator, guard rendering, and safety rejection on synthetic fixtures.

    Raises:
        AssertionError: If any self-test assertion fails.
    """
    sample_macros = {
        "FLAG_HIDDEN_ITEMS_START": "0x1F4",
        "FLAG_HIDDEN_ITEM_A": "(FLAG_HIDDEN_ITEMS_START + 0x05)",
        "FLAG_ZERO_STUB": "0",
        "CYCLE_A": "CYCLE_B",
        "CYCLE_B": "CYCLE_A",
        "UNSAFE_EXPR": "__import__('os').system('echo bad')",
    }
    assert evaluate_macro_int("FLAG_HIDDEN_ITEM_A", sample_macros) == 0x1F9
    assert evaluate_macro_int("FLAG_ZERO_STUB", sample_macros) == 0

    # Ensure cyclic definitions are rejected rather than looping infinitely.
    try:
        evaluate_macro_int("CYCLE_A", sample_macros)
        raise AssertionError("Expected ValueError for cyclic macro")
    except ValueError:
        pass

    # Ensure non-integer expressions cannot pass into eval().
    try:
        evaluate_macro_int("UNSAFE_EXPR", sample_macros)
        raise AssertionError("Expected ValueError for non-integer expression")
    except ValueError:
        pass

    # Verify preview override renderer emits #ifndef -> #error guards.
    fake_audit = {
        "categories": {
            "FLAG_ITEM_": {
                "unreferenced_emerald_nonzero": [
                    {"flag": "FLAG_ITEM_SAMPLE_UNUSED", "value": 0x409, "hex": "0x409"}
                ]
            }
        }
    }
    rendered = render_unused_flag_overrides(fake_audit)
    assert "#ifndef FLAG_ITEM_SAMPLE_UNUSED" in rendered
    assert '#error "FLAG_ITEM_SAMPLE_UNUSED was renamed or removed upstream"' in rendered
    assert "#undef FLAG_ITEM_SAMPLE_UNUSED" in rendered
    assert "#define FLAG_ITEM_SAMPLE_UNUSED 0" in rendered


def parse_args(argv: Optional[Sequence[str]] = None) -> argparse.Namespace:
    """Parse CLI arguments.

    Args:
        argv: Optional argument vector (defaults to `sys.argv[1:]`).

    Returns:
        Parsed argparse namespace.
    """
    parser = argparse.ArgumentParser(
        description="Audit Emerald FLAG_ITEM_*, FLAG_HIDDEN_ITEM_*, and FLAG_RECEIVED_TM_* references."
    )
    parser.add_argument(
        "--repo-root",
        type=Path,
        default=Path(__file__).resolve().parents[2],
        help="Path to the emerald-poketopia repository root.",
    )
    parser.add_argument(
        "--cpp",
        type=str,
        default=None,
        help="Explicit path to arm-none-eabi-cpp.",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="Emit structured JSON instead of text summary.",
    )
    parser.add_argument(
        "--emit-unused-overrides",
        action="store_true",
        help="Print a guarded flag_overrides.h preview for strictly unreferenced Emerald FLAG_ITEM_* flags.",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Run built-in unit checks on the macro evaluator and override renderer, then exit.",
    )
    return parser.parse_args(argv)


def main(argv: Optional[Sequence[str]] = None) -> int:
    """CLI entrypoint.

    Args:
        argv: Optional argument list.

    Returns:
        Process exit code (`0` on success).
    """
    args = parse_args(argv)
    if args.self_test:
        run_self_test()
        print("SELF_TEST: PASS")
        return 0

    cpp_bin = find_arm_cpp(args.cpp)
    audit = collect_audit(args.repo_root, cpp_bin)

    if args.emit_unused_overrides:
        sys.stdout.write(render_unused_flag_overrides(audit))
        return 0

    if args.json:
        print(json.dumps(audit, indent=2, ensure_ascii=False))
    else:
        print(format_text_report(audit))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
