#!/usr/bin/env python3
"""Check the FGFX cost-policy diagnostics drift policy."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

from fgfx_tool_common import parse_int_cell, parse_markdown_tables, read_json


EXPECTED_ROLES = ("soft", "trace", "blitter2d", "nemap")
BASELINE_ROLES = ("soft", "trace")
CANDIDATE_ROLES = ("blitter2d", "nemap")

# 中文：cost_policy 是 advisory gate，不代表真实 submit 或运行时 backend 选择。
# EN: Cost policy is advisory diagnostics only, not real submission or runtime
#     backend selection.
TOP_LEVEL_METRICS = {
    "Scenes with `cost_policy`": "cost_policy_scene_count",
    "Decisions": "decision_count",
    "Accepted": "accepted_count",
    "Blocked": "blocked_count",
    "Role excluded": "role_excluded_count",
    "Not native": "not_native_count",
    "Not submit candidate": "not_submit_candidate_count",
    "Missing upload handle": "missing_upload_handle_count",
    "Cost resource bind": "cost_resource_bind_count",
    "Readback risk": "readback_risk_count",
    "Decision overflow": "cost_policy_decision_overflow_scene_count",
    "Readiness overflow": "cost_policy_readiness_overflow_scene_count",
    "Requirement overflow": "cost_policy_requirement_overflow_scene_count",
    "Chain overflow": "cost_policy_chain_overflow_scene_count",
    "Source-plan overflow": "cost_policy_source_plan_overflow_scene_count",
}

TOP_LEVEL_DOCUMENTED_FIELDS = {
    "decision_count",
    "accepted_count",
    "blocked_count",
    "role_excluded_count",
    "not_native_count",
    "not_submit_candidate_count",
    "missing_upload_handle_count",
    "cost_resource_bind_count",
    "readback_risk_count",
}

ROLE_HEADERS = (
    "Role",
    "Decisions",
    "Accepted",
    "Blocked",
    "Role excluded",
    "Not native",
    "Not submit candidate",
    "Missing upload handle",
    "Barrier required",
    "Fallback bridge required",
    "Overflow",
)

ROLE_POLICY_FIELDS = {
    "Decisions": "cost_policy_decision_count",
    "Accepted": "cost_policy_accepted_count",
    "Blocked": "cost_policy_blocked_count",
    "Role excluded": "cost_policy_role_excluded_count",
    "Not native": "cost_policy_not_native_count",
    "Not submit candidate": "cost_policy_not_submit_candidate_count",
    "Missing upload handle": "cost_policy_missing_upload_handle_count",
    "Barrier required": "cost_policy_barrier_required_count",
    "Fallback bridge required": "cost_policy_fallback_bridge_required_count",
    "Overflow": "cost_policy_decision_overflow_count",
}

ROLE_REQUIRED_FIELDS = (
    "cost_policy_decision_count",
    "cost_policy_accepted_count",
    "cost_policy_blocked_count",
    "cost_policy_role_excluded_count",
    "cost_policy_not_native_count",
    "cost_policy_not_submit_candidate_count",
    "cost_policy_missing_upload_handle_count",
    "cost_policy_barrier_required_count",
    "cost_policy_readback_risk_count",
    "cost_policy_fallback_bridge_required_count",
    "cost_policy_cost_command_capacity_count",
    "cost_policy_decision_overflow_count",
)

ROLE_EXACT_FIELDS = (
    "cost_policy_decision_count",
    "cost_policy_role_excluded_count",
)

BASELINE_EXACT_FIELDS = (
    "cost_policy_accepted_count",
    "cost_policy_blocked_count",
    "cost_policy_not_native_count",
    "cost_policy_not_submit_candidate_count",
    "cost_policy_missing_upload_handle_count",
    "cost_policy_barrier_required_count",
    "cost_policy_fallback_bridge_required_count",
    "cost_policy_decision_overflow_count",
)

CANDIDATE_FLOOR_FIELDS = ("cost_policy_accepted_count",)
CANDIDATE_CEILING_FIELDS = (
    "cost_policy_blocked_count",
    "cost_policy_missing_upload_handle_count",
    "cost_policy_barrier_required_count",
    "cost_policy_fallback_bridge_required_count",
    "cost_policy_decision_overflow_count",
)

# 中文：这些 blocker 在当前 conservative policy 下必须保持 0，否则说明语义风险变大。
# EN: These blockers must stay zero under the current conservative policy; any
#     nonzero value signals increased semantic risk.
ROLE_ZERO_CEILING_FIELDS = (
    "cost_policy_readback_risk_count",
    "cost_policy_cost_command_capacity_count",
)


def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    # 中文：policy 从文档表读取，代码只做 drift check，不负责更新基线。
    # EN: Policy comes from Markdown tables; this script checks drift but never
    #     updates the baseline.
    required = set(TOP_LEVEL_METRICS)
    for header, rows in tables:
        if not {"Metric", "Count"}.issubset(set(header)):
            continue
        by_metric = {row.get("Metric", ""): row for row in rows}
        if not required.issubset(set(by_metric)):
            continue
        return {
            metric: parse_int_cell(
                by_metric[metric]["Count"], label=f"top-level policy {metric}"
            )
            for metric in TOP_LEVEL_METRICS
        }
    raise ValueError("missing top-level cost-policy drift table")


def find_role_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, dict[str, int]]:
    required = set(ROLE_HEADERS)
    for header, rows in tables:
        if not required.issubset(set(header)):
            continue
        policy: dict[str, dict[str, int]] = {}
        for row in rows:
            role = row["Role"].strip("` ")
            if role in policy:
                raise ValueError(f"duplicate role policy row: {role}")
            policy[role] = {
                field: parse_int_cell(row[column], label=f"{role} {column}")
                for column, field in ROLE_POLICY_FIELDS.items()
            }
        missing = [role for role in EXPECTED_ROLES if role not in policy]
        if missing:
            raise ValueError(
                "cost-policy role policy missing role(s): " + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend role cost-policy drift table")


def parse_policy(path: Path) -> dict[str, Any]:
    tables = parse_markdown_tables(path)
    return {
        "top_level": find_top_level_policy(tables),
        "roles": find_role_policy(tables),
    }


def aggregate_from_summary(summary: dict[str, Any]) -> dict[str, Any]:
    aggregate = summary.get("aggregate")
    if not isinstance(aggregate, dict):
        raise ValueError("summary missing aggregate object")
    return aggregate


def require_int(mapping: dict[str, Any], key: str, label: str) -> tuple[int | None, str | None]:
    value = mapping.get(key)
    if not isinstance(value, int):
        return None, f"{label} missing integer field {key}"
    return value, None


def validate_top_level(aggregate: dict[str, Any], policy: dict[str, int]) -> list[str]:
    errors: list[str] = []
    totals = aggregate.get("cost_policy_stat_totals")
    if not isinstance(totals, dict):
        return ["summary aggregate missing cost_policy_stat_totals object"]

    derived = dict(totals)
    derived["cost_policy_scene_count"] = aggregate.get("cost_policy_scene_count")
    overflow_lists = {
        "cost_policy_decision_overflow_scene_count": "cost_policy_decision_overflow_scenes",
        "cost_policy_readiness_overflow_scene_count": "cost_policy_readiness_overflow_scenes",
        "cost_policy_requirement_overflow_scene_count": "cost_policy_requirement_overflow_scenes",
        "cost_policy_chain_overflow_scene_count": "cost_policy_chain_overflow_scenes",
        "cost_policy_source_plan_overflow_scene_count": "cost_policy_source_plan_overflow_scenes",
    }
    # 中文：overflow 以 scene list 派生，确保 summary 的 “0 overflow” 可审计。
    # EN: Overflow counts are derived from scene lists so zero-overflow claims
    #     remain auditable.
    for field, list_name in overflow_lists.items():
        scenes = aggregate.get(list_name)
        if not isinstance(scenes, list):
            errors.append(f"summary aggregate missing list {list_name}")
            derived[field] = None
        else:
            derived[field] = len(scenes)

    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(derived, field, "top-level cost policy")
        if error:
            errors.append(error)
            continue
        expected = policy[metric]
        if actual != expected:
            errors.append(
                f"top-level {field}={actual} differs from policy {expected}"
            )

    for field, value in totals.items():
        if not field.endswith("_count"):
            continue
        if field in TOP_LEVEL_DOCUMENTED_FIELDS:
            continue
        actual = int(value or 0)
        if actual != 0:
            errors.append(f"top-level undocumented cost-policy {field}={actual}")
    return errors


def validate_roles(
    aggregate: dict[str, Any],
    policy: dict[str, dict[str, int]],
) -> list[str]:
    errors: list[str] = []
    role_totals = aggregate.get("backend_preview_role_totals")
    if not isinstance(role_totals, dict):
        return ["summary aggregate missing backend_preview_role_totals object"]

    missing = [role for role in EXPECTED_ROLES if role not in role_totals]
    if missing:
        errors.append("missing backend preview role(s): " + ", ".join(missing))
        return errors

    for role in EXPECTED_ROLES:
        totals = role_totals.get(role, {})
        if not isinstance(totals, dict):
            errors.append(f"role totals for {role} must be an object")
            continue
        for field in ROLE_REQUIRED_FIELDS:
            if field not in totals:
                errors.append(f"{role} missing {field}")

        limits = policy[role]
        for field in ROLE_EXACT_FIELDS:
            actual = int(totals.get(field, 0) or 0)
            expected = limits[field]
            if actual != expected:
                errors.append(
                    f"{role} {field}={actual} differs from policy {expected}"
                )

        if role in BASELINE_ROLES:
            # 中文：soft/Trace 是 baseline，不能被 cost policy 接受为硬件候选。
            # EN: soft/Trace are baselines and must never become hardware-
            #     accepted cost-policy candidates.
            for field in BASELINE_EXACT_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                expected = limits[field]
                if actual != expected:
                    errors.append(
                        f"{role} {field}={actual} differs from policy {expected}"
                    )
            if int(totals.get("cost_policy_accepted_count", 0) or 0) != 0:
                errors.append(f"{role} must not have cost-policy accepted decisions")
        else:
            # 中文：候选后端用 accepted floor 和 blocker ceiling 锁住当前可交付压力。
            # EN: Candidate roles use accepted floors and blocker ceilings to
            #     lock current handoff pressure.
            for field in CANDIDATE_FLOOR_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                floor = limits[field]
                if actual < floor:
                    errors.append(
                        f"{role} {field}={actual} below policy floor {floor}"
                    )
            for field in CANDIDATE_CEILING_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                ceiling = limits[field]
                if actual > ceiling:
                    errors.append(
                        f"{role} {field}={actual} above policy ceiling {ceiling}"
                    )

        for field in ROLE_ZERO_CEILING_FIELDS:
            actual = int(totals.get(field, 0) or 0)
            if actual != 0:
                errors.append(f"{role} {field}={actual} must remain 0")
    return errors


def validate_summary(summary: dict[str, Any], policy: dict[str, Any]) -> list[str]:
    try:
        aggregate = aggregate_from_summary(summary)
    except ValueError as exc:
        return [str(exc)]
    errors = validate_top_level(aggregate, policy["top_level"])
    errors.extend(validate_roles(aggregate, policy["roles"]))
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
        default=Path("docs/FGFX_COST_POLICY_INTERFACE.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if the generated cost-policy summary violates policy",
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
        aggregate = aggregate_from_summary(summary)
        errors = validate_summary(summary, policy)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"FGFX cost policy drift check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    totals = aggregate.get("cost_policy_stat_totals", {})
    roles = aggregate.get("backend_preview_role_totals", {})
    print(
        "FGFX cost policy drift: "
        f"{aggregate.get('cost_policy_scene_count', 0)} scenes, "
        f"{totals.get('decision_count', 0)} top-level decisions"
    )
    for role in EXPECTED_ROLES:
        role_totals = roles.get(role, {})
        print(
            f"  {role}: decisions={role_totals.get('cost_policy_decision_count', 0)} "
            f"accepted={role_totals.get('cost_policy_accepted_count', 0)} "
            f"blocked={role_totals.get('cost_policy_blocked_count', 0)} "
            f"missing_upload={role_totals.get('cost_policy_missing_upload_handle_count', 0)} "
            f"barriers={role_totals.get('cost_policy_barrier_required_count', 0)} "
            f"overflows={role_totals.get('cost_policy_decision_overflow_count', 0)}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
