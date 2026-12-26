#!/usr/bin/env python3
"""Extract quests_ja.tsv from src/custom_quest.c as a single source of truth.

Usage:
    python3 tools/custom_quest/gen_quests_tsv.py --check
    python3 tools/custom_quest/gen_quests_tsv.py --out path/to/quests_ja.tsv
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

CATEGORY_NAMES = {
    "CUSTOM_QUEST_CAT_MAIN": "0",
    "CUSTOM_QUEST_CAT_FACILITY": "1",
    "CUSTOM_QUEST_CAT_TRAINING": "2",
    "CUSTOM_QUEST_CAT_CHALLENGE": "3",
    "CUSTOM_QUEST_CAT_MILESTONE": "4",
}

ENTRY_RE = re.compile(
    r"\{\s*"
    r"\.questId\s*=\s*(\d+)\s*,\s*"
    r"\.category\s*=\s*([A-Z0-9_]+)\s*,\s*"
    r"\.prereqQuestId\s*=\s*([A-Z0-9_]+|\d+)\s*,\s*"
    r".*?\.rewardBp\s*=\s*(\d+)\s*,\s*"
    r"\.rewardMoneyHundred\s*=\s*(\d+)\s*,\s*"
    r".*?\.nameUtf8\s*=\s*\"([^\"]+)\"\s*,\s*"
    r"\.conditionUtf8\s*=\s*\"([^\"]+)\"\s*,\s*"
    r"\.rewardNoteUtf8\s*=\s*\"([^\"]+)\"\s*,",
    re.DOTALL,
)


def parse_quests(source_text: str) -> list[dict[str, str]]:
    """Parse all CustomQuestDef entries from src/custom_quest.c."""
    rows: list[dict[str, str]] = []
    seen_ids: set[int] = set()
    for match in ENTRY_RE.finditer(source_text):
        qid = int(match.group(1))
        cat_sym = match.group(2)
        prereq_raw = match.group(3)
        bp = match.group(4)
        money = str(int(match.group(5)) * 100)
        name = match.group(6)
        cond = match.group(7)
        reward_note = match.group(8)

        if cat_sym not in CATEGORY_NAMES:
            raise ValueError(f"Unknown category symbol {cat_sym} for quest {qid}")
        if qid in seen_ids:
            raise ValueError(f"Duplicate questId {qid}")
        seen_ids.add(qid)

        prereq = "255" if prereq_raw == "CUSTOM_QUEST_ID_NONE" else str(int(prereq_raw))
        for field_name, val in (("name", name), ("condition", cond), ("reward_note", reward_note)):
            if not val or "\t" in val or "\n" in val:
                raise ValueError(f"Invalid {field_name} for quest {qid}: {val!r}")

        rows.append(
            {
                "id": str(qid),
                "category": CATEGORY_NAMES[cat_sym],
                "prereq": prereq,
                "bp": bp,
                "money": money,
                "name": name,
                "condition": cond,
                "reward_note": reward_note,
            }
        )
    return rows


def format_tsv(rows: list[dict[str, str]]) -> str:
    """Serialize parsed quest rows into UTF-8 TSV for mgba-poketopia."""
    lines = ["id\tcategory\tprereq\tbp\tmoney\tname\tcondition\treward_note"]
    for r in rows:
        lines.append(
            "\t".join(
                [
                    r["id"],
                    r["category"],
                    r["prereq"],
                    r["bp"],
                    r["money"],
                    r["name"],
                    r["condition"],
                    r["reward_note"],
                ]
            )
        )
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate or validate quests_ja.tsv from src/custom_quest.c")
    parser.add_argument(
        "--src",
        type=Path,
        default=Path(__file__).resolve().parents[2] / "src" / "custom_quest.c",
        help="Path to src/custom_quest.c",
    )
    parser.add_argument("--out", type=Path, default=None, help="Output TSV file path")
    parser.add_argument("--check", action="store_true", help="Validate 50-quest catalog integrity")
    args = parser.parse_args()

    rows = parse_quests(args.src.read_text(encoding="utf-8"))
    if args.check:
        if len(rows) != 50:
            print(f"FAIL: expected 50 quests, got {len(rows)}", file=sys.stderr)
            return 1
        ids = [int(r["id"]) for r in rows]
        if ids != list(range(50)):
            print(f"FAIL: quest IDs are not contiguous 0..49: {ids}", file=sys.stderr)
            return 1
        print(f"QUEST_TSV_CHECK: PASS ({len(rows)} quests validated)")

    if args.out is not None:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(format_tsv(rows), encoding="utf-8")
        print(f"Wrote {len(rows)} quests to {args.out}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
