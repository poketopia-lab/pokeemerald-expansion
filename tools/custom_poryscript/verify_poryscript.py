#!/usr/bin/env python3
r"""Lint and verify Poryscript files for emerald-poketopia.

Why this guard exists:
    Poryscript 3.6.1 auto-appends `return` (not `end`) to inline `mapscripts`
    blocks such as `MAP_SCRIPT_ON_TRANSITION { ... }` and inline table entries
    `VAR_X, 0 { ... }`. In pokeemerald-expansion, `ScrCmd_end` clears
    `FLAG_SAFE_FOLLOWER_MOVEMENT` and stops the script cleanly, whereas
    `ScrCmd_return` only pops the script stack. To avoid subtle map-transition
    bugs, inline `mapscripts` blocks are disallowed here: define map script
    tables via `raw \`...\`` or label references (`MAP_SCRIPT_ON_TRANSITION: Label`)
    pointing to explicit `script Label { ... end }` definitions.
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import List, Optional, Sequence

# Detect inline map script blocks like `MAP_SCRIPT_ON_TRANSITION {` or `VAR_TEMP_0, 0 {`.
INLINE_MAPSCRIPT_HEADER_RE = re.compile(r"\bMAP_SCRIPT_[A-Z0-9_]+\s*\{")
INLINE_TABLE_ENTRY_RE = re.compile(r"^\s*[^/\s][^:]*,\s*[^:{]+\{\s*$")


def lint_poryscript_text(text: str, source_name: str = "<stdin>") -> List[str]:
    """Check Poryscript source for disallowed inline `mapscripts` blocks.

    Args:
        text: Full `.pory` file contents.
        source_name: Label used in diagnostic messages.

    Returns:
        List of error messages (empty list means valid).
    """
    errors: List[str] = []
    in_mapscripts = False
    mapscripts_depth = 0
    in_raw = False

    for lineno, raw_line in enumerate(text.splitlines(), 1):
        # Track raw `...` blocks so raw assembly is never falsely linted.
        if "`" in raw_line:
            if raw_line.count("`") % 2 == 1:
                in_raw = not in_raw
            continue
        if in_raw:
            continue

        # Strip single-line comments before syntax checks.
        line = raw_line.split("//", 1)[0].split("#", 1)[0]

        if not in_mapscripts:
            if re.search(r"\bmapscripts\b", line):
                in_mapscripts = True
                mapscripts_depth = line.count("{") - line.count("}")
                if mapscripts_depth <= 0 and "{" in line:
                    in_mapscripts = False
            continue

        # Inside a `mapscripts { ... }` block: forbid nested inline `{ ... }` bodies.
        if INLINE_MAPSCRIPT_HEADER_RE.search(line):
            errors.append(
                f"{source_name}:{lineno}: inline MAP_SCRIPT_* block is forbidden "
                "(Poryscript appends `return` instead of `end`). Use `raw` or "
                "`MAP_SCRIPT_*: Label` with an explicit `script Label { ... end }`."
            )
        elif INLINE_TABLE_ENTRY_RE.match(line):
            errors.append(
                f"{source_name}:{lineno}: inline mapscripts table block is forbidden "
                "(Poryscript appends `return` instead of `end`). Point the table "
                "entry to an explicit `script Label { ... end }` instead."
            )

        mapscripts_depth += line.count("{") - line.count("}")
        if mapscripts_depth <= 0:
            in_mapscripts = False
            mapscripts_depth = 0

    return errors


def find_arm_tool(name: str) -> str:
    """Locate an `arm-none-eabi-*` binary via DEVKITARM, PATH, or standard path.

    Args:
        name: Binary name (e.g. `arm-none-eabi-cpp`, `arm-none-eabi-as`).

    Returns:
        Executable path.

    Raises:
        FileNotFoundError: If the binary cannot be found.
    """
    devkitarm = os.environ.get("DEVKITARM")
    if devkitarm:
        cand = Path(devkitarm) / "bin" / name
        if cand.is_file():
            return str(cand)
    resolved = shutil.which(name)
    if resolved:
        return resolved
    fallback = Path("/opt/devkitpro/devkitARM/bin") / name
    if fallback.is_file():
        return str(fallback)
    raise FileNotFoundError(f"Toolchain binary not found: {name}")


def verify_assembly_compile(repo_root: Path, inc_path: Path) -> None:
    """Assemble a generated `.inc` through preproc -> arm-none-eabi-cpp -> preproc -ie -> arm-none-eabi-as.

    Args:
        repo_root: Repository root directory.
        inc_path: Path to the generated `.inc` script file.

    Raises:
        RuntimeError: If any stage of the GBA assembly pipeline fails.
    """
    cpp_bin = find_arm_tool("arm-none-eabi-cpp")
    as_bin = find_arm_tool("arm-none-eabi-as")
    preproc_bin = str(repo_root / "tools/preproc/preproc")

    rel_inc = inc_path.resolve().relative_to(repo_root.resolve()).as_posix()
    wrapper = f'''#include "config/general.h"
#include "config/battle.h"
#include "config/item.h"
#include "constants/global.h"
#include "constants/flags.h"
#include "constants/vars.h"
#include "constants/event_objects.h"
#include "constants/map_scripts.h"
#include "constants/maps.h"
\t.include "asm/macros.inc"
\t.include "asm/macros/event.inc"
\t.include "constants/constants.inc"
\t.section script_data, "aw", %progbits
\t.include "{rel_inc}"
'''

    with tempfile.TemporaryDirectory() as td:
        s_path = Path(td) / "verify_poryscript.s"
        o_path = Path(td) / "verify_poryscript.o"
        s_path.write_text(wrapper, encoding="utf-8")

        # Run the same 4-stage pipeline as Makefile's data/*.s build rule.
        p1 = subprocess.run(
            [preproc_bin, "-s", str(s_path), "charmap.txt"],
            cwd=repo_root,
            capture_output=True,
            check=False,
        )
        if p1.returncode != 0:
            raise RuntimeError(f"preproc -s failed: {p1.stderr.decode(errors='replace')}")

        p2 = subprocess.run(
            [
                cpp_bin,
                "-iquote",
                "include",
                "-Wno-trigraphs",
                "-DMODERN=1",
                "-DTESTING=0",
                "-DEMERALD",
                "-std=gnu17",
                "-I",
                "include",
                "-",
            ],
            cwd=repo_root,
            input=p1.stdout,
            capture_output=True,
            check=False,
        )
        if p2.returncode != 0:
            raise RuntimeError(f"cpp failed: {p2.stderr.decode(errors='replace')}")

        p3 = subprocess.run(
            [preproc_bin, "-ie", str(s_path), "charmap.txt"],
            cwd=repo_root,
            input=p2.stdout,
            capture_output=True,
            check=False,
        )
        if p3.returncode != 0:
            raise RuntimeError(f"preproc -ie failed: {p3.stderr.decode(errors='replace')}")

        p4 = subprocess.run(
            [
                as_bin,
                "-mcpu=arm7tdmi",
                "-march=armv4t",
                "-meabi=5",
                "--defsym",
                "MODERN=1",
                "--defsym",
                "EMERALD=1",
                "-o",
                str(o_path),
                "-",
            ],
            cwd=repo_root,
            input=p3.stdout,
            capture_output=True,
            check=False,
        )
        if p4.returncode != 0:
            raise RuntimeError(f"arm-none-eabi-as failed: {p4.stderr.decode(errors='replace')}")

        if not o_path.is_file() or o_path.stat().st_size == 0:
            raise RuntimeError("Assembler produced an empty object file.")


def run_self_test(repo_root: Path) -> None:
    """Verify linter rejection/acceptance, Poryscript codegen, and real GBA assembly.

    Args:
        repo_root: Repository root directory.

    Raises:
        AssertionError: If any linter or codegen check fails.
        RuntimeError: If Poryscript or GBA assembly fails.
    """
    # 1. Linter MUST reject inline MAP_SCRIPT_ON_TRANSITION and inline table blocks.
    bad_inline_trans = """
mapscripts BadMap_MapScripts {
    MAP_SCRIPT_ON_TRANSITION {
        setflag(FLAG_TEMP_1)
    }
}
"""
    errs = lint_poryscript_text(bad_inline_trans, "bad_trans.pory")
    assert len(errs) == 1, f"Expected 1 lint error, got: {errs}"

    bad_inline_table = """
mapscripts BadTable_MapScripts {
    MAP_SCRIPT_ON_FRAME_TABLE [
        VAR_TEMP_0, 0 {
            setvar(VAR_TEMP_0, 1)
        }
    ]
}
"""
    errs2 = lint_poryscript_text(bad_inline_table, "bad_table.pory")
    assert len(errs2) == 1, f"Expected 1 lint error, got: {errs2}"

    # 2. Linter MUST accept raw MAP_SCRIPT tables and label-referenced mapscripts.
    good_src = """
raw `
GoodRaw_MapScripts::
\tmap_script MAP_SCRIPT_ON_TRANSITION, GoodRaw_OnTransition
\t.byte 0
`

mapscripts GoodRef_MapScripts {
    MAP_SCRIPT_ON_TRANSITION: GoodRaw_OnTransition
    MAP_SCRIPT_ON_FRAME_TABLE [
        VAR_TEMP_0, 0: GoodRaw_OnTransition
    ]
}

script GoodRaw_OnTransition {
    setflag(FLAG_TEMP_1)
    end
}
"""
    errs3 = lint_poryscript_text(good_src, "good.pory")
    assert errs3 == [], f"Unexpected lint errors on valid sample: {errs3}"

    # 3. Verify sample .pory compiles cleanly, ends with `end` (not `return`), and assembles for GBA.
    sample_pory = repo_root / "data/scripts/custom_poryscript_sample.pory"
    sample_inc = repo_root / "data/scripts/custom_poryscript_sample.inc"
    pory_bin = repo_root / "tools/custom_poryscript/poryscript"
    fc_path = repo_root / "tools/custom_poryscript/font_config.json"
    cc_path = repo_root / "tools/custom_poryscript/command_config.json"

    assert sample_pory.is_file(), f"Missing sample: {sample_pory}"
    assert pory_bin.is_file(), f"Missing poryscript binary: {pory_bin}"

    sample_errs = lint_poryscript_text(
        sample_pory.read_text(encoding="utf-8"), str(sample_pory)
    )
    assert sample_errs == [], f"Sample failed lint: {sample_errs}"

    proc = subprocess.run(
        [
            str(pory_bin),
            "-i",
            str(sample_pory),
            "-o",
            str(sample_inc),
            "-fc",
            str(fc_path),
            "-cc",
            str(cc_path),
            "-lm=false",
        ],
        cwd=repo_root,
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"poryscript failed: {proc.stderr}")

    inc_text = sample_inc.read_text(encoding="utf-8")
    assert "map_script MAP_SCRIPT_ON_TRANSITION, CustomPoryscriptSample_OnTransition" in inc_text
    assert "\tend\n" in inc_text
    # Ensure the OnTransition handler does NOT terminate with `return`.
    trans_match = re.search(
        r"CustomPoryscriptSample_OnTransition::.*?(?:\n\n|\Z)", inc_text, re.DOTALL
    )
    assert trans_match is not None
    assert "\treturn" not in trans_match.group(0), (
        f"OnTransition must end with `end`, not `return`:\n{trans_match.group(0)}"
    )

    verify_assembly_compile(repo_root, sample_inc)


def parse_args(argv: Optional[Sequence[str]] = None) -> argparse.Namespace:
    """Parse CLI arguments."""
    parser = argparse.ArgumentParser(
        description="Lint and verify Poryscript files for emerald-poketopia."
    )
    parser.add_argument(
        "--repo-root",
        type=Path,
        default=Path(__file__).resolve().parents[2],
        help="Path to the emerald-poketopia repository root.",
    )
    parser.add_argument(
        "--lint",
        type=Path,
        default=None,
        help="Lint a single .pory file for disallowed inline mapscripts blocks.",
    )
    parser.add_argument(
        "--self-test",
        action="store_true",
        help="Run linter, Poryscript compile, and GBA assembler verification.",
    )
    return parser.parse_args(argv)


def main(argv: Optional[Sequence[str]] = None) -> int:
    """CLI entrypoint."""
    args = parse_args(argv)
    if args.lint is not None:
        errs = lint_poryscript_text(
            args.lint.read_text(encoding="utf-8"), str(args.lint)
        )
        if errs:
            for err in errs:
                print(err, file=sys.stderr)
            return 1
        return 0

    if args.self_test:
        run_self_test(args.repo_root)
        print("PORYSCRIPT_SELF_TEST: PASS")
        return 0

    print("Specify --lint <file.pory> or --self-test", file=sys.stderr)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
