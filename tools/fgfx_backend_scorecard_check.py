#!/usr/bin/env python3
"""Check the FGFX backend candidate scorecard policy."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

from fgfx_tool_common import (
    parse_int_cell,
    parse_markdown_tables,
    read_json,
)


EXPECTED_ROLES = ("soft", "trace", "blitter2d", "nemap")
BASELINE_ROLES = ("soft", "trace")
CANDIDATE_ROLES = ("blitter2d", "nemap")

# 中文：scorecard v1 只做 raw metrics + hard gates，不做加权排名。
# EN: Scorecard v1 is raw metrics plus hard gates, not weighted ranking.
POLICY_HEADERS = (
    "Role",
    "Preview floor",
    "Native island floor",
    "Submit candidate floor",
    "Software fallback ceiling",
    "Barrier blocker ceiling",
    "Upload requirement ceiling",
    "Readback risk ceiling",
    "Unsupported ceiling",
)

REQUIRED_ROW_FIELDS = (
    "role",
    "role_class",
    "inclusion_class",
    "included_in_hardware_candidate_score",
    "draws_pixels",
    "encodes_commands",
    "records_diagnostics",
    "candidate_for_hardware_island",
    "preview_count",
    "ok_count",
    "real_submit_count",
    "chain_count",
    "native_hardware_count",
    "candidate_native_hardware_count",
    "diagnostic_native_hardware_count",
    "software_fallback_count",
    "software_op_count",
    "unsupported_count",
    "island_count",
    "native_island_count",
    "candidate_native_island_count",
    "diagnostic_native_island_count",
    "bridged_island_count",
    "readiness_item_count",
    "submit_candidate_count",
    "candidate_submit_count",
    "diagnostic_submit_count",
    "needs_upload_handle_count",
    "needs_barrier_count",
    "readback_risk_count",
    "resource_requirement_count",
    "gpu_read_resource_count",
    "gpu_write_target_count",
    "upload_handle_count",
    "resource_barrier_count",
    "resource_requirement_overflow_count",
    "capability_rule_count",
    "capability_native_supported_count",
    "capability_soft_supported_count",
    "capability_op_unsupported_count",
    "capability_state_not_encodable_count",
    "capability_resource_not_encodable_count",
    "capability_three_d_state_unsupported_count",
    "capability_material_unsupported_count",
    "capability_vertex_layout_unsupported_count",
    "capability_rule_overflow_count",
    "cost_policy_decision_count",
    "cost_policy_accepted_count",
    "cost_policy_blocked_count",
    "cost_policy_missing_upload_handle_count",
    "cost_policy_barrier_required_count",
    "cost_policy_readback_risk_count",
    "cost_policy_decision_overflow_count",
    "ratios",
    "blockers",
)


def find_table(
    tables: list[tuple[list[str], list[dict[str, str]]]],
    required_headers: tuple[str, ...],
) -> list[dict[str, str]]:
    required = set(required_headers)
    for header, rows in tables:
        if required.issubset(set(header)):
            return rows
    raise ValueError(
        "missing Markdown table with headers: " + ", ".join(required_headers)
    )


def parse_policy(path: Path) -> dict[str, dict[str, int]]:
    # 中文：policy 表只列候选 scaffold 的 floor/ceiling；soft/Trace 由 hard gate 排除。
    # EN: Policy tables only cover candidate scaffold floors/ceilings; soft/Trace
    #     are excluded by hard gates.
    rows = find_table(parse_markdown_tables(path), POLICY_HEADERS)
    policy: dict[str, dict[str, int]] = {}
    for row in rows:
        role = row["Role"].strip("` ")
        if role in policy:
            raise ValueError(f"duplicate policy row for role: {role}")
        policy[role] = {
            "preview_floor": parse_int_cell(
                row["Preview floor"], label=f"policy row {role}: Preview floor"
            ),
            "native_island_floor": parse_int_cell(
                row["Native island floor"],
                label=f"policy row {role}: Native island floor",
            ),
            "submit_candidate_floor": parse_int_cell(
                row["Submit candidate floor"],
                label=f"policy row {role}: Submit candidate floor",
            ),
            "software_fallback_ceiling": parse_int_cell(
                row["Software fallback ceiling"],
                label=f"policy row {role}: Software fallback ceiling",
            ),
            "barrier_blocker_ceiling": parse_int_cell(
                row["Barrier blocker ceiling"],
                label=f"policy row {role}: Barrier blocker ceiling",
            ),
            "upload_requirement_ceiling": parse_int_cell(
                row["Upload requirement ceiling"],
                label=f"policy row {role}: Upload requirement ceiling",
            ),
            "readback_risk_ceiling": parse_int_cell(
                row["Readback risk ceiling"],
                label=f"policy row {role}: Readback risk ceiling",
            ),
            "unsupported_ceiling": parse_int_cell(
                row["Unsupported ceiling"],
                label=f"policy row {role}: Unsupported ceiling",
            ),
        }
    missing = [role for role in CANDIDATE_ROLES if role not in policy]
    if missing:
        raise ValueError(
            "candidate policy table is missing role(s): " + ", ".join(missing)
        )
    return policy


def scorecard_from_summary(summary: dict[str, Any]) -> dict[str, Any]:
    aggregate = summary.get("aggregate")
    if not isinstance(aggregate, dict):
        raise ValueError("summary missing aggregate object")
    scorecard = aggregate.get("backend_candidate_scorecard")
    if not isinstance(scorecard, dict):
        raise ValueError("summary aggregate missing backend_candidate_scorecard")
    return scorecard


def row_map(scorecard: dict[str, Any]) -> dict[str, dict[str, Any]]:
    rows = scorecard.get("rows")
    if not isinstance(rows, list):
        raise ValueError("backend_candidate_scorecard.rows must be a list")
    mapped: dict[str, dict[str, Any]] = {}
    for index, row in enumerate(rows):
        if not isinstance(row, dict):
            raise ValueError(f"scorecard row {index} must be an object")
        role = row.get("role")
        if not isinstance(role, str):
            raise ValueError(f"scorecard row {index} missing string role")
        if role in mapped:
            raise ValueError(f"duplicate scorecard row for role: {role}")
        mapped[role] = row
    return mapped


def validate_schema(scorecard: dict[str, Any]) -> list[str]:
    errors: list[str] = []
    if scorecard.get("version") != 1:
        errors.append("backend_candidate_scorecard.version must be 1")
    if scorecard.get("policy") != "raw_gates":
        errors.append("backend_candidate_scorecard.policy must be raw_gates")
    if scorecard.get("weighted") is not False:
        errors.append("backend_candidate_scorecard.weighted must be false")
    if scorecard.get("candidate_roles") != list(CANDIDATE_ROLES):
        errors.append(
            "backend_candidate_scorecard.candidate_roles must be "
            + ", ".join(CANDIDATE_ROLES)
        )
    if scorecard.get("baseline_roles") != list(BASELINE_ROLES):
        errors.append(
            "backend_candidate_scorecard.baseline_roles must be "
            + ", ".join(BASELINE_ROLES)
        )
    gates = scorecard.get("hard_gates")
    if not isinstance(gates, dict):
        errors.append("backend_candidate_scorecard.hard_gates must be an object")
    else:
        for field in (
            "preview_error_scene_count",
            "preview_overflow_scene_count",
            "preview_real_submit_scene_count",
            "trace_submit_candidate_count",
            "trace_candidate_for_hardware_island",
            "soft_candidate_for_hardware_island",
            "passed",
        ):
            if field not in gates:
                errors.append(f"hard_gates missing {field}")

    try:
        rows = row_map(scorecard)
    except ValueError as exc:
        return errors + [str(exc)]
    missing_roles = [role for role in EXPECTED_ROLES if role not in rows]
    extra_roles = [role for role in rows if role not in EXPECTED_ROLES]
    if missing_roles:
        errors.append("scorecard missing role(s): " + ", ".join(missing_roles))
    if extra_roles:
        errors.append("scorecard has unexpected role(s): " + ", ".join(extra_roles))
    for role, row in rows.items():
        for field in REQUIRED_ROW_FIELDS:
            if field not in row:
                errors.append(f"scorecard row {role} missing {field}")
        ratios = row.get("ratios")
        if not isinstance(ratios, dict):
            errors.append(f"scorecard row {role} ratios must be an object")
        blockers = row.get("blockers")
        if not isinstance(blockers, list):
            errors.append(f"scorecard row {role} blockers must be a list")
    return errors


def validate_hard_gates(scorecard: dict[str, Any]) -> list[str]:
    errors: list[str] = []
    rows = row_map(scorecard)
    gates = scorecard.get("hard_gates", {})
    # 中文：这些 gate 是“不能进入硬件候选”的绝对条件。
    # EN: These gates are absolute conditions for excluding hardware candidates.
    if gates.get("preview_error_scene_count") != 0:
        errors.append("backend preview errors are present")
    if gates.get("preview_overflow_scene_count") != 0:
        errors.append("backend preview overflows are present")
    if gates.get("preview_real_submit_scene_count") != 0:
        errors.append("backend preview real submit entries are present")
    if gates.get("trace_submit_candidate_count") != 0:
        errors.append("Trace must not report submit candidates")
    if gates.get("trace_candidate_for_hardware_island") is not False:
        errors.append("Trace must not be a hardware candidate")
    if gates.get("soft_candidate_for_hardware_island") is not False:
        errors.append("soft must not be a hardware candidate")
    if gates.get("passed") is not True:
        errors.append("scorecard hard_gates.passed must be true")

    soft = rows.get("soft", {})
    trace = rows.get("trace", {})
    for role in BASELINE_ROLES:
        row = rows.get(role, {})
        if row.get("included_in_hardware_candidate_score") is not False:
            errors.append(f"{role} must be excluded from hardware scoring")
        if row.get("candidate_for_hardware_island") is not False:
            errors.append(f"{role} must not be a hardware island candidate")
        if int(row.get("real_submit_count", 0) or 0) != 0:
            errors.append(f"{role} real_submit_count must be zero")
    if soft.get("inclusion_class") != "software_oracle_baseline":
        errors.append("soft inclusion_class must be software_oracle_baseline")
    if soft.get("draws_pixels") is not True:
        errors.append("soft must be marked as drawing pixels")
    if trace.get("inclusion_class") != "diagnostics_recorder_baseline":
        errors.append("trace inclusion_class must be diagnostics_recorder_baseline")
    if trace.get("records_diagnostics") is not True:
        errors.append("trace must be marked as recording diagnostics")
    if int(trace.get("submit_candidate_count", 0) or 0) != 0:
        errors.append("trace submit_candidate_count must be zero")

    for role in CANDIDATE_ROLES:
        # 中文：候选仍必须是 non-submit scaffold，不能因为分数进入 real-submit。
        # EN: Candidates must remain non-submit scaffolds; scorecard inclusion
        #     never enables real submit.
        row = rows.get(role, {})
        if row.get("included_in_hardware_candidate_score") is not True:
            errors.append(f"{role} must be included in hardware scoring")
        if row.get("inclusion_class") != "hardware_candidate_scaffold":
            errors.append(f"{role} inclusion_class must be hardware_candidate_scaffold")
        if row.get("candidate_for_hardware_island") is not True:
            errors.append(f"{role} must be a hardware island candidate")
        if row.get("encodes_commands") is not True:
            errors.append(f"{role} must be marked as encoding commands")
        if int(row.get("real_submit_count", 0) or 0) != 0:
            errors.append(f"{role} real_submit_count must be zero")
        if int(row.get("ok_count", 0) or 0) != int(row.get("preview_count", 0) or 0):
            errors.append(f"{role} ok_count must match preview_count")
    return errors


def validate_policy(
    scorecard: dict[str, Any],
    policy: dict[str, dict[str, int]],
) -> list[str]:
    errors: list[str] = []
    rows = row_map(scorecard)
    for role in CANDIDATE_ROLES:
        row = rows[role]
        limits = policy[role]
        checks = (
            ("preview_count", ">=", "preview_floor"),
            ("candidate_native_island_count", ">=", "native_island_floor"),
            ("candidate_submit_count", ">=", "submit_candidate_floor"),
            ("software_fallback_count", "<=", "software_fallback_ceiling"),
            ("needs_barrier_count", "<=", "barrier_blocker_ceiling"),
            ("needs_upload_handle_count", "<=", "upload_requirement_ceiling"),
            ("readback_risk_count", "<=", "readback_risk_ceiling"),
            ("unsupported_count", "<=", "unsupported_ceiling"),
        )
        for field, op, policy_field in checks:
            value = int(row.get(field, 0) or 0)
            expected = int(limits[policy_field])
            if op == ">=" and value < expected:
                errors.append(
                    f"{role} {field}={value} below policy floor {expected}"
                )
            if op == "<=" and value > expected:
                errors.append(
                    f"{role} {field}={value} above policy ceiling {expected}"
                )
    return errors


def validate_summary(summary: dict[str, Any], policy: dict[str, dict[str, int]]) -> list[str]:
    try:
        scorecard = scorecard_from_summary(summary)
    except ValueError as exc:
        return [str(exc)]
    errors = validate_schema(scorecard)
    if errors:
        return errors
    errors.extend(validate_hard_gates(scorecard))
    errors.extend(validate_policy(scorecard, policy))
    return errors


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path("."))
    parser.add_argument(
        "--summary-json",
        type=Path,
        default=Path("build/golden-check/diagnostics.summary.json"),
    )
    parser.add_argument(
        "--policy-md",
        type=Path,
        default=Path("docs/FGFX_BACKEND_CANDIDATE_SCORECARD.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if the scorecard violates the current policy",
    )
    return parser.parse_args()


def resolve_path(repo_root: Path, path: Path) -> Path:
    return path if path.is_absolute() else repo_root / path


def main() -> int:
    args = parse_args()
    repo_root = args.repo_root.resolve()
    summary_path = resolve_path(repo_root, args.summary_json)
    policy_path = resolve_path(repo_root, args.policy_md)

    try:
        summary = read_json(summary_path)
        policy = parse_policy(policy_path)
        scorecard = scorecard_from_summary(summary)
        rows = row_map(scorecard)
        errors = validate_summary(summary, policy)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"FGFX backend scorecard check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    print(
        "FGFX backend candidate scorecard: "
        f"{scorecard.get('scene_count', 0)} scenes, "
        f"policy={scorecard.get('policy')}, weighted={scorecard.get('weighted')}"
    )
    for role in EXPECTED_ROLES:
        row = rows.get(role, {})
        print(
            f"  {role}: {row.get('inclusion_class')} "
            f"previews={row.get('preview_count', 0)} "
            f"native_islands={row.get('candidate_native_island_count', 0)} "
            f"submit_candidates={row.get('candidate_submit_count', 0)} "
            f"fallbacks={row.get('software_fallback_count', 0)} "
            f"barriers={row.get('needs_barrier_count', 0)} "
            f"real_submit={row.get('real_submit_count', 0)}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
