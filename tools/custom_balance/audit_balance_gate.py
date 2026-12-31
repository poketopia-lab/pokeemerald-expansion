#!/usr/bin/env python3
"""Audit Balance Mode, Passive Abilities, and Colosseum Eviolite budgets.

Reads vanilla species records, Balance Mode overrides, Passive Ability assignments
(curated + auto-assigned), and Colosseum roster sets, then checks every active
species against Lv50 IV31 bulk/offense/speed index caps and hard invariants.

Usage:
  python3 tools/custom_balance/audit_balance_gate.py --repo-root . [--strict | --hard-only]
"""

from __future__ import annotations

import argparse
from collections import Counter
from dataclasses import dataclass
import pathlib
import re
import sys

SCRIPT_DIR = pathlib.Path(__file__).resolve().parent
TOOLS_DIR = SCRIPT_DIR.parent
sys.path.insert(0, str(TOOLS_DIR / "custom_species_rank"))
sys.path.insert(0, str(TOOLS_DIR / "custom_balance"))
sys.path.insert(0, str(TOOLS_DIR / "custom_passive"))

import gen_balance as gb  # noqa: E402
import gen_passive as gp  # noqa: E402
import gen_species_rank as gsr  # noqa: E402

# Reference Lv50 IV31 H0/B0/D0 harmonic combined bulk indices:
#   Arceus (120/120/120) = 27,300
#   Suicune (100/115/115) = 23,625
#   Incineroar (95/90/90) = 18,700
#   Zapdos (90/85/90) = 17,728
ARCEUS_CB = 27300.0
SUICUNE_CB = 23625.0

# 2x-class defense/offense multiplier abilities forbidden from newly stacking on stat buffs.
DEFENSE_MULT_ABILITIES: frozenset[str] = frozenset({
    "ABILITY_FUR_COAT",
    "ABILITY_FLUFFY",
    "ABILITY_ICE_SCALES",
})
OFFENSE_MULT_ABILITIES: frozenset[str] = frozenset({
    "ABILITY_HUGE_POWER",
    "ABILITY_PURE_POWER",
    "ABILITY_WATER_BUBBLE",
})
EXTREME_MULT_ABILITIES: frozenset[str] = DEFENSE_MULT_ABILITIES | OFFENSE_MULT_ABILITIES

# Canonical competitive NFE anchors allowed to keep ITEM_EVIOLITE in NPC pools.
CANONICAL_EVIOLITE_SPECIES: frozenset[str] = frozenset({
    "SPECIES_PORYGON2",
    "SPECIES_DUSCLOPS",
    "SPECIES_CLEFAIRY",
    "SPECIES_CHANSEY",
    "SPECIES_MURKROW",
    "SPECIES_RHYDON",
    "SPECIES_DOUBLADE",
    "SPECIES_CORSOLA_GALAR",
    "SPECIES_GLIGAR",
    "SPECIES_PILOSWINE",
    "SPECIES_BISHARP",
    "SPECIES_DURALUDON",
    "SPECIES_ELECTABUZZ",
    "SPECIES_MAGMAR",
    "SPECIES_SCYTHER",
    "SPECIES_DIPPLIN",
    "SPECIES_TYPE_NULL",
    "SPECIES_URSARING",
    "SPECIES_PRIMEAPE",
    "SPECIES_GURDURR",
    "SPECIES_CHARJABUG",
    "SPECIES_TOGETIC",
    "SPECIES_MISDREAVUS",
    "SPECIES_TANGELA",
    "SPECIES_MAGNETON",
    "SPECIES_GOLBAT",
    "SPECIES_VIGOROTH",
    "SPECIES_FERROSEED",
    "SPECIES_PAWNIARD",
})


@dataclass(frozen=True)
class AuditIssue:
    """Single audit finding emitted by the Balance Mode gate."""

    severity: str  # "HARD" or "CAP"
    code: str
    species: str
    tier: str
    cost: int
    detail: str


def hp50(base: int, ev: int = 0) -> int:
    """Return Lv50 IV31 HP stat for a given base HP and EV."""
    return ((2 * base + 31 + ev // 4) * 50) // 100 + 60


def stat50(base: int, ev: int = 0, nature: float = 1.0) -> int:
    """Return Lv50 IV31 non-HP stat for a given base stat, EV, and nature multiplier."""
    return int((((2 * base + 31 + ev // 4) * 50) // 100 + 5) * nature)


def bulk_indices(h: int, b: int, d: int) -> tuple[int, int, float]:
    """Return (physical bulk H*B, special bulk H*D, harmonic combined bulk CB) at Lv50 H0/B0/D0."""
    hp = hp50(h, 0)
    df = stat50(b, 0)
    sd = stat50(d, 0)
    pb = hp * df
    sb = hp * sd
    cb = (2.0 * hp * df * sd) / (df + sd)
    return pb, sb, cb


def tier_of_cost(cost: int) -> str:
    """Map vanilla Phase A base max cost (1..40) onto F..EX tier label."""
    if cost <= 0:
        return "-"
    if cost <= 2:
        return "F"
    if cost <= 6:
        return "E"
    if cost <= 10:
        return "D"
    if cost <= 14:
        return "C"
    if cost <= 18:
        return "B"
    if cost <= 22:
        return "A"
    if cost <= 26:
        return "S"
    if cost <= 32:
        return "SS"
    return "EX"


def _load_flags_from_species_info(repo_root: pathlib.Path) -> tuple[set[str], set[str], dict[str, list[str]]]:
    """Extract isSubLegendary, isParadox, and direct evolution targets from species_info headers.

    Args:
      repo_root: Repository root path.
    Returns:
      Tuple of (sublegendary symbols, paradox symbols, direct evolution target symbol map).
    """
    subleg: set[str] = set()
    paradox: set[str] = set()
    evos: dict[str, list[str]] = {}
    cur: str | None = None
    for path in sorted((repo_root / "src/data/pokemon/species_info").glob("*.h")):
        for line in path.read_text(encoding="utf-8", errors="ignore").splitlines():
            m = re.match(r"\s*\[(SPECIES_[A-Z0-9_]+)\]\s*=", line)
            if m:
                cur = m.group(1)
                continue
            if cur is None:
                continue
            if ".isSubLegendary" in line and "TRUE" in line:
                subleg.add(cur)
            if ".isParadox" in line and "TRUE" in line:
                paradox.add(cur)
            if "EVOLUTION(" in line or "{EVO_" in line:
                for target in re.findall(r"\{EVO_[A-Z0-9_]+,\s*[^,]+,\s*(SPECIES_[A-Z0-9_]+)", line):
                    if target != "SPECIES_SHEDINJA":
                        evos.setdefault(cur, []).append(target)
    return subleg, paradox, evos


def _load_base_max_cost(repo_root: pathlib.Path) -> dict[str, int]:
    """Parse vanilla sCustomSpeciesBaseMaxCost from generated_species_rank.h."""
    rank_txt = (repo_root / "src/data/custom/generated_species_rank.h").read_text(
        encoding="utf-8", errors="ignore"
    )
    m = re.search(r"sCustomSpeciesBaseMaxCost\[NUM_SPECIES\]\s*=\s*\{(.*?)\};", rank_txt, re.S)
    result: dict[str, int] = {}
    if m:
        for mm in re.finditer(r"\[(SPECIES_[A-Z0-9_]+)\]\s*=\s*(\d+)u?", m.group(1)):
            result[mm.group(1)] = int(mm.group(2))
    return result


def run_audit(repo_root: pathlib.Path) -> tuple[list[AuditIssue], dict[str, int]]:
    """Run all hard-invariant and tier-cap checks across Balance Mode and Passive data.

    Args:
      repo_root: Path to emerald-poketopia repository root.
    Returns:
      Tuple of (all audit issues, summary counter dict).
    Preconditions:
      generated_species_rank.h and generated_learnables.h exist under src/data/custom/.
    Postconditions:
      Read-only; does not mutate repository files.
    """
    meta = gb.load_repo_metadata(repo_root)
    bdata = gb.load_balance_data(repo_root / "tools/custom_balance", meta)
    cpp = gsr.find_cpp()
    records = gsr.extract_species_records(
        cpp, repo_root, meta.species_ids, meta.type_ids, ["-DCUSTOM_SPECIES_RANK=1"]
    )
    excluded_ids, cosmetic_map = gsr.identify_excluded_and_cosmetic_bases(
        records, set(), meta.species_aliases
    )
    base_max_cost = _load_base_max_cost(repo_root)
    subleg_syms, paradox_syms, evo_map = _load_flags_from_species_info(repo_root)

    # Resolve full effective passive table (curated + auto-assigned).
    passive_meta = gp.load_repo_metadata(repo_root)
    passive_overrides = gp.load_passive_overrides(
        repo_root / "tools/custom_passive/passive_overrides.tsv", passive_meta
    )
    passive_assignments = gp.assign_all_passives(passive_meta, passive_overrides)
    passive_by_id = {a.species_id: a for a in passive_assignments}

    ab_name_by_id: dict[int, str] = {}
    for k, v in meta.ability_ids.items():
        if v not in ab_name_by_id or len(k) < len(ab_name_by_id[v]):
            ab_name_by_id[v] = k

    ov_by_id = {o.species_id: o for o in bdata.species_overrides}

    # Precompute Balance Mode stats for all species so NFE evolution checks see post-balance BST.
    bal_stats_by_sym: dict[str, tuple[int, int, int, int, int, int]] = {}
    for sp_id, rec in records.items():
        if sp_id == 0:
            continue
        ov = ov_by_id.get(sp_id)
        if ov:
            bal_stats_by_sym[rec.symbol] = (
                ov.hp if ov.hp else rec.base_hp,
                ov.atk if ov.atk else rec.base_atk,
                ov.defense if ov.defense else rec.base_def,
                ov.spa if ov.spa else rec.base_spa,
                ov.spd if ov.spd else rec.base_spd,
                ov.spe if ov.spe else rec.base_spe,
            )
        else:
            bal_stats_by_sym[rec.symbol] = (
                rec.base_hp, rec.base_atk, rec.base_def,
                rec.base_spa, rec.base_spd, rec.base_spe,
            )

    issues: list[AuditIssue] = []
    stats_summary: Counter[str] = Counter()

    for sp_id, rec in sorted(records.items()):
        # Check ALL species (including battle-only Megas) for newly added 2x multiplier abilities.
        if sp_id == 0:
            continue
        if sp_id in cosmetic_map and cosmetic_map[sp_id] != sp_id:
            continue
        if rec.is_totem or rec.is_gigantamax:
            continue
        if sp_id in excluded_ids and not rec.is_mega:
            continue

        stats_summary["active_dedup"] += 1
        sym = rec.symbol
        v = (rec.base_hp, rec.base_atk, rec.base_def, rec.base_spa, rec.base_spd, rec.base_spe)
        b = bal_stats_by_sym[sym]
        vbst = sum(v)
        bbst = sum(b)
        dbst = bbst - vbst

        v_ab = [
            a if isinstance(a, str) else ab_name_by_id.get(a, "ABILITY_NONE")
            for a in rec.abilities
        ]
        ov = ov_by_id.get(sp_id)
        if ov:
            b_ab = [
                v_ab[i] if (a == "CUSTOM_BALANCE_ABILITY_KEEP" or not a) else a
                for i, a in enumerate(ov.abilities)
            ]
        else:
            b_ab = list(v_ab)

        pa_entry = passive_by_id.get(sp_id)
        pa_sym = pa_entry.passive_ability_symbol if pa_entry else ""
        pa_src = pa_entry.source if pa_entry else ""

        v_ab_set = {a for a in v_ab if a and a != "ABILITY_NONE"}
        b_ab_set = {a for a in b_ab if a and a != "ABILITY_NONE"}
        new_normal_ab = b_ab_set - v_ab_set

        v_pb, v_sb, v_cb = bulk_indices(v[0], v[2], v[4])
        b_pb, b_sb, b_cb = bulk_indices(b[0], b[2], b[4])
        cb_pct = ((b_cb / v_cb) - 1.0) * 100.0 if v_cb > 0 else 0.0
        pb_pct = ((b_pb / v_pb) - 1.0) * 100.0 if v_pb > 0 else 0.0
        sb_pct = ((b_sb / v_sb) - 1.0) * 100.0 if v_sb > 0 else 0.0

        v_off = max(v[1], v[3])
        b_off = max(b[1], b[3])
        d_off = b_off - v_off
        d_spe = b[5] - v[5]

        cost = base_max_cost.get(sym, 0)
        tier = tier_of_cost(cost)
        is_special = (
            rec.is_restricted_legendary
            or rec.is_mythical
            or rec.is_mega
            or rec.is_primal
            or rec.is_ultra_burst
            or (sym in subleg_syms)
            or (sym in paradox_syms)
        )

        # --- HARD INVARIANT 1: HP==1 lock (Shedinja) ---
        if v[0] == 1 and b[0] != 1:
            issues.append(AuditIssue("HARD", "HP1_LOCK", sym, tier, cost, f"HP {v[0]}->{b[0]}"))

        # --- HARD INVARIANT 2: Newly added 2x multiplier abilities in species_overrides ---
        added_mult = sorted(new_normal_ab & EXTREME_MULT_ABILITIES)
        if added_mult:
            issues.append(
                AuditIssue(
                    "HARD", "NEW_MULT_AB", sym, tier, cost,
                    f"newly added {','.join(added_mult)} (H/B/D {v[0]}/{v[2]}/{v[4]}->{b[0]}/{b[2]}/{b[4]}, off {v_off}->{b_off})",
                )
            )

        # --- HARD INVARIANT 3: Passive 2x multiplier double-dipping with stat buff ---
        if pa_sym in EXTREME_MULT_ABILITIES:
            # Allow tiny canonical joke/baby exceptions (Magikarp A=10, Happiny B=5) ONLY if stat unchanged.
            if pa_sym in OFFENSE_MULT_ABILITIES:
                stat_used = b[1] if pa_sym in ("ABILITY_HUGE_POWER", "ABILITY_PURE_POWER") else b[3]
                v_stat_used = v[1] if pa_sym in ("ABILITY_HUGE_POWER", "ABILITY_PURE_POWER") else v[3]
                eff_252 = stat50(stat_used, 252, 1.1) * 2
                if stat_used > v_stat_used + 10 or eff_252 > 220:
                    issues.append(
                        AuditIssue(
                            "HARD", "PASSIVE_OFF_DOUBLE_DIP", sym, tier, cost,
                            f"passive {pa_sym} ({pa_src}) + stat {v_stat_used}->{stat_used} (eff252+={eff_252})",
                        )
                    )
            elif pa_sym in DEFENSE_MULT_ABILITIES:
                eff_def_bulk = b_pb * 2 if pa_sym in ("ABILITY_FUR_COAT", "ABILITY_FLUFFY") else b_sb * 2
                if cb_pct > 10.0 or eff_def_bulk > 26000:
                    issues.append(
                        AuditIssue(
                            "HARD", "PASSIVE_DEF_DOUBLE_DIP", sym, tier, cost,
                            f"passive {pa_sym} ({pa_src}) + cb_pct={cb_pct:+.1f}% effBulk={eff_def_bulk}",
                        )
                    )

        # Skip further stat-cap checks when species has no stat change at all.
        if b == v:
            continue

        # --- HARD INVARIANT 4: Vanilla multiplier-ability holders over-buffed ---
        if v_ab_set & DEFENSE_MULT_ABILITIES:
            if (v_ab_set & {"ABILITY_FUR_COAT", "ABILITY_FLUFFY"}) and pb_pct > 10.0:
                issues.append(
                    AuditIssue(
                        "CAP", "VANILLA_DEF_MULT_BUFF", sym, tier, cost,
                        f"vanilla {sorted(v_ab_set & DEFENSE_MULT_ABILITIES)} PB +{pb_pct:.1f}% (effPB={b_pb*2})",
                    )
                )
            if "ABILITY_ICE_SCALES" in v_ab_set and sb_pct > 10.0:
                issues.append(
                    AuditIssue(
                        "CAP", "VANILLA_DEF_MULT_BUFF", sym, tier, cost,
                        f"vanilla ICE_SCALES SB +{sb_pct:.1f}% (effSB={b_sb*2})",
                    )
                )

        # --- NORMAL FINAL EVOLUTION CAPS ---
        if not rec.can_evolve and not is_special:
            if v_cb < ARCEUS_CB and b_cb >= ARCEUS_CB:
                issues.append(
                    AuditIssue(
                        "HARD", "ARCEUS_BULK_EXCEEDED", sym, tier, cost,
                        f"CB {v_cb:.0f}->{b_cb:.0f} ({cb_pct:+.1f}%) >= Arceus({ARCEUS_CB:.0f})",
                    )
                )
            if cost <= 10 and v_cb < SUICUNE_CB and b_cb >= SUICUNE_CB:
                issues.append(
                    AuditIssue(
                        "HARD", "LOW_COST_SUICUNE_BULK", sym, tier, cost,
                        f"cost={cost} CB {v_cb:.0f}->{b_cb:.0f} >= Suicune({SUICUNE_CB:.0f})",
                    )
                )

            # Tier-indexed ceilings: (max_cb, max_cb_pct, max_dbst, max_doff, max_dspe)
            tier_caps = {
                "F": (16500.0, 45.0, 110, 35, 25),
                "E": (16500.0, 35.0, 80, 28, 18),
                "D": (17800.0, 22.0, 55, 20, 15),
                "C": (19500.0, 15.0, 35, 15, 10),
                "B": (21500.0, 8.0, 15, 10, 8),
                "A": (21500.0, 5.0, 0, 10, 5),
                "S": (21500.0, 5.0, 0, 10, 5),
                "SS": (21500.0, 5.0, 0, 10, 5),
                "EX": (21500.0, 5.0, 0, 10, 5),
            }
            if tier in tier_caps:
                cap_cb, cap_pct, cap_dbst, cap_doff, cap_dspe = tier_caps[tier]
                # If vanilla was already above cap_cb, cap gain at +6% (and never cross Suicune/Arceus).
                eff_cb_limit = max(cap_cb, v_cb * 1.06)
                if b_cb > eff_cb_limit + 1.0:
                    issues.append(
                        AuditIssue(
                            "CAP", "TIER_CB_CAP", sym, tier, cost,
                            f"CB {v_cb:.0f}->{b_cb:.0f} ({cb_pct:+.1f}%) > limit {eff_cb_limit:.0f}",
                        )
                    )
                elif cb_pct > cap_pct + 0.1 and not (vbst < 365 and b_cb <= 15500.0):
                    issues.append(
                        AuditIssue(
                            "CAP", "TIER_CB_PCT_CAP", sym, tier, cost,
                            f"CB +{cb_pct:.1f}% > +{cap_pct:.0f}% ({v_cb:.0f}->{b_cb:.0f})",
                        )
                    )
                if dbst > cap_dbst and not (vbst < 365 and bbst <= 465):
                    issues.append(
                        AuditIssue(
                            "CAP", "TIER_BST_CAP", sym, tier, cost,
                            f"BST {vbst}->{bbst} (+{dbst}) > +{cap_dbst}",
                        )
                    )
                if d_off > cap_doff and not (vbst < 365 and b_off <= 105):
                    issues.append(
                        AuditIssue(
                            "CAP", "TIER_OFF_CAP", sym, tier, cost,
                            f"off {v_off}->{b_off} (+{d_off}) > +{cap_doff}",
                        )
                    )
                if d_spe > cap_dspe and not (vbst < 365 and b[5] <= 100):
                    issues.append(
                        AuditIssue(
                            "CAP", "TIER_SPE_CAP", sym, tier, cost,
                            f"spe {v[5]}->{b[5]} (+{d_spe}) > +{cap_dspe}",
                        )
                    )

        # --- NFE (UNEVOLVED) CAPS (WITH EVIOLITE x1.5 APPROXIMATION) ---
        elif rec.can_evolve:
            evi_v_cb = v_cb * 1.5
            evi_b_cb = b_cb * 1.5
            evi_limit = max(22000.0, evi_v_cb * 1.03)
            if evi_b_cb > evi_limit + 1.0:
                issues.append(
                    AuditIssue(
                        "CAP", "NFE_EVIOLITE_CB_CAP", sym, tier, cost,
                        f"eviCB {evi_v_cb:.0f}->{evi_b_cb:.0f} ({cb_pct:+.1f}%) > {evi_limit:.0f}",
                    )
                )
            # Check strictly below direct evolution Balance BST
            evo_targets = evo_map.get(sym, [])
            for tgt in evo_targets:
                if tgt in bal_stats_by_sym:
                    tgt_bst = sum(bal_stats_by_sym[tgt])
                    if bbst >= tgt_bst - 25:
                        issues.append(
                            AuditIssue(
                                "CAP", "NFE_NEAR_EVO_BST", sym, tier, cost,
                                f"NFE BST {bbst} too close to {tgt} ({tgt_bst})",
                            )
                        )
            if dbst > 45 and vbst >= 250:
                issues.append(
                    AuditIssue(
                        "CAP", "NFE_BST_CAP", sym, tier, cost,
                        f"NFE BST {vbst}->{bbst} (+{dbst}) > +45",
                    )
                )

    # --- COLOSSEUM EVIOLITE ROSTER AUDIT ---
    sets_path = repo_root / "tools/custom_colosseum/rosters_sets.tsv"
    evi_non_canon: Counter[str] = Counter()
    evi_total = 0
    if sets_path.exists():
        with sets_path.open(encoding="utf-8") as f:
            for ln in f:
                if not ln.strip() or ln.startswith("#") or ln.startswith("set_id\t"):
                    continue
                cols = ln.rstrip("\n").split("\t")
                if len(cols) >= 8 and cols[7] == "ITEM_EVIOLITE":
                    evi_total += 1
                    if cols[1] not in CANONICAL_EVIOLITE_SPECIES:
                        evi_non_canon[cols[1]] += 1
    stats_summary["eviolite_sets_total"] = evi_total
    stats_summary["eviolite_non_canon_species"] = len(evi_non_canon)
    stats_summary["eviolite_non_canon_sets"] = sum(evi_non_canon.values())

    return issues, dict(stats_summary)


def main() -> int:
    """CLI entry point for the Balance Mode index and invariant audit gate."""
    parser = argparse.ArgumentParser(description="Audit Balance Mode / Passive index caps.")
    parser.add_argument("--repo-root", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--strict", action="store_true", help="Exit 1 on any HARD or CAP issue.")
    parser.add_argument("--hard-only", action="store_true", help="Exit 1 only on HARD issues.")
    parser.add_argument("--limit", type=int, default=40, help="Max lines per category to print.")
    args = parser.parse_args()

    issues, summary = run_audit(args.repo_root.resolve())
    hard = [i for i in issues if i.severity == "HARD"]
    caps = [i for i in issues if i.severity == "CAP"]

    print(
        f"AUDIT SUMMARY: active_dedup={summary['active_dedup']} | "
        f"HARD={len(hard)} | CAP={len(caps)} | "
        f"eviolite_sets={summary['eviolite_sets_total']} "
        f"(non_canon={summary['eviolite_non_canon_species']} species / {summary['eviolite_non_canon_sets']} sets)"
    )

    by_code = Counter((i.severity, i.code) for i in issues)
    for (sev, code), cnt in sorted(by_code.items()):
        print(f"  [{sev:4s}] {code:26s}: {cnt:4d}")

    if hard:
        print("\n--- HARD ERRORS ---")
        for i in hard:
            print(f"  [{i.code:24s}] {i.species:28s} c={i.cost:2d}({i.tier:2s}) | {i.detail}")

    if caps:
        print(f"\n--- CAP VIOLATIONS (showing up to {args.limit} of {len(caps)}) ---")
        for i in caps[: args.limit]:
            print(f"  [{i.code:24s}] {i.species:28s} c={i.cost:2d}({i.tier:2s}) | {i.detail}")

    if args.hard_only and hard:
        return 1
    if args.strict and (hard or caps):
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
