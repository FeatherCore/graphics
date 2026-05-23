#!/usr/bin/env python3
"""Check the FGFX dry-run encode diagnostics drift policy."""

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

# 中文：dry-run encode 只验证“像 command-list 一样可走通”，不生成真实命令。
# EN: Dry-run encode validates command-list-shaped viability only; it emits no
#     real backend commands.
TOP_LEVEL_METRICS = {
    "Scenes with `dry_run_encode`": "dry_run_encode_scene_count",
    "Items": "item_count",
    "Encoded": "encoded_count",
    "Blocked": "blocked_count",
    "Skipped": "skipped_count",
    "Role excluded": "role_excluded_count",
    "Not native": "not_native_count",
    "Cost-policy blocked": "cost_policy_blocked_count",
    "Missing upload handle": "missing_upload_handle_count",
    "Resource requirement blocker": "resource_requirement_blocker_count",
    "Readback risk": "readback_risk_count",
    "Overflow scenes": "dry_run_encode_overflow_scene_count",
}

TOP_LEVEL_ESTIMATE_FIELDS = {
    "Estimated command count": "estimated_command_count",
    "Estimated command bytes": "estimated_command_bytes",
}

# 中文：估算字段只要求存在且为整数，避免把临时 byte/count 估算变成硬 ABI。
# EN: Estimate fields are required integers, but they are not treated as hard
#     ABI-like equality gates by this checker.
TOP_LEVEL_DOCUMENTED_FIELDS = {
    "item_count",
    "encoded_count",
    "blocked_count",
    "skipped_count",
    "role_excluded_count",
    "not_native_count",
    "cost_policy_blocked_count",
    "missing_upload_handle_count",
    "resource_requirement_blocker_count",
    "readback_risk_count",
    "estimated_command_count",
    "estimated_command_bytes",
}

ROLE_HEADERS = (
    "Role",
    "Items",
    "Encoded",
    "Blocked",
    "Skipped",
    "Role excluded",
    "Not native",
    "Missing upload handle",
    "Barrier required",
    "Capability blocker",
    "Readback risk",
    "Overflow",
)

ROLE_POLICY_FIELDS = {
    "Items": "dry_run_item_count",
    "Encoded": "dry_run_encoded_count",
    "Blocked": "dry_run_blocked_count",
    "Skipped": "dry_run_skipped_count",
    "Role excluded": "dry_run_role_excluded_count",
    "Not native": "dry_run_not_native_count",
    "Missing upload handle": "dry_run_missing_upload_handle_count",
    "Barrier required": "dry_run_barrier_required_count",
    "Capability blocker": "dry_run_capability_blocker_count",
    "Readback risk": "dry_run_readback_risk_count",
    "Overflow": "dry_run_item_overflow_count",
}

ROLE_REQUIRED_FIELDS = (
    "dry_run_item_count",
    "dry_run_encoded_count",
    "dry_run_blocked_count",
    "dry_run_skipped_count",
    "dry_run_role_excluded_count",
    "dry_run_not_native_count",
    "dry_run_missing_upload_handle_count",
    "dry_run_barrier_required_count",
    "dry_run_readback_risk_count",
    "dry_run_capability_blocker_count",
    "dry_run_item_overflow_count",
)

ROLE_EXACT_FIELDS = ("dry_run_item_count",)

BASELINE_EXACT_FIELDS = (
    "dry_run_encoded_count",
    "dry_run_blocked_count",
    "dry_run_skipped_count",
    "dry_run_role_excluded_count",
    "dry_run_not_native_count",
    "dry_run_missing_upload_handle_count",
    "dry_run_barrier_required_count",
    "dry_run_capability_blocker_count",
    "dry_run_readback_risk_count",
    "dry_run_item_overflow_count",
)

CANDIDATE_FLOOR_FIELDS = ("dry_run_encoded_count",)
CANDIDATE_CEILING_FIELDS = (
    "dry_run_blocked_count",
    "dry_run_skipped_count",
    "dry_run_missing_upload_handle_count",
    "dry_run_barrier_required_count",
    "dry_run_capability_blocker_count",
    "dry_run_readback_risk_count",
    "dry_run_item_overflow_count",
)


def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    # 中文：文档仍记录估算 baseline；代码只用它确认 schema 完整。
    # EN: The docs record estimate baselines; code uses them to confirm schema
    #     completeness rather than to create new diagnostics.
    required = set(TOP_LEVEL_METRICS) | set(TOP_LEVEL_ESTIMATE_FIELDS)
    for header, rows in tables:
        if not {"Metric", "Count"}.issubset(set(header)):
            continue
        by_metric = {row.get("Metric", ""): row for row in rows}
        if not required.issubset(set(by_metric)):
            continue
        policy = {
            metric: parse_int_cell(
                by_metric[metric]["Count"], label=f"top-level policy {metric}"
            )
            for metric in TOP_LEVEL_METRICS
        }
        for metric in TOP_LEVEL_ESTIMATE_FIELDS:
            policy[metric] = parse_int_cell(
                by_metric[metric]["Count"], label=f"top-level policy {metric}"
            )
        return policy
    raise ValueError("missing top-level dry-run encode drift table")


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
                "dry-run encode role policy missing role(s): " + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend role dry-run encode drift table")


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
    totals = aggregate.get("dry_run_encode_stat_totals")
    if not isinstance(totals, dict):
        return ["summary aggregate missing dry_run_encode_stat_totals object"]

    derived = dict(totals)
    derived["dry_run_encode_scene_count"] = aggregate.get("dry_run_encode_scene_count")
    overflow_scenes = aggregate.get("dry_run_encode_overflow_scenes")
    if not isinstance(overflow_scenes, list):
        errors.append("summary aggregate missing list dry_run_encode_overflow_scenes")
        derived["dry_run_encode_overflow_scene_count"] = None
    else:
        derived["dry_run_encode_overflow_scene_count"] = len(overflow_scenes)

    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(derived, field, "top-level dry-run encode")
        if error:
            errors.append(error)
            continue
        expected = policy[metric]
        if actual != expected:
            errors.append(
                f"top-level {field}={actual} differs from policy {expected}"
            )

    for metric, field in TOP_LEVEL_ESTIMATE_FIELDS.items():
        # 中文：按计划只检查缺失/非整数，不因估算值变化直接失败。
        # EN: Per policy, only missing/non-integer estimates fail here.
        _, error = require_int(derived, field, "top-level dry-run encode")
        if error:
            errors.append(error)

    for field, value in totals.items():
        if not field.endswith("_count"):
            continue
        if field in TOP_LEVEL_DOCUMENTED_FIELDS:
            continue
        actual = int(value or 0)
        if actual != 0:
            errors.append(f"top-level undocumented dry-run encode {field}={actual}")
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
            # 中文：soft/Trace 永远不能出现 encoded hardware candidate。
            # EN: soft/Trace must never report encoded hardware candidates.
            for field in BASELINE_EXACT_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                expected = limits[field]
                if actual != expected:
                    errors.append(
                        f"{role} {field}={actual} differs from policy {expected}"
                    )
            if int(totals.get("dry_run_encoded_count", 0) or 0) != 0:
                errors.append(f"{role} must not have dry-run encoded candidates")
        else:
            # 中文：Blitter2D/NEMAP 是 non-submit scaffold，用 floor/ceiling 防回归。
            # EN: Blitter2D/NEMAP are non-submit scaffolds guarded by floors and
            #     ceilings.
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
        default=Path("docs/FGFX_DRY_RUN_ENCODE_CONTRACT.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if the generated dry-run encode summary violates policy",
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
        print(f"FGFX dry-run encode drift check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    totals = aggregate.get("dry_run_encode_stat_totals", {})
    roles = aggregate.get("backend_preview_role_totals", {})
    print(
        "FGFX dry-run encode drift: "
        f"{aggregate.get('dry_run_encode_scene_count', 0)} scenes, "
        f"{totals.get('item_count', 0)} top-level items"
    )
    for role in EXPECTED_ROLES:
        role_totals = roles.get(role, {})
        print(
            f"  {role}: items={role_totals.get('dry_run_item_count', 0)} "
            f"encoded={role_totals.get('dry_run_encoded_count', 0)} "
            f"blocked={role_totals.get('dry_run_blocked_count', 0)} "
            f"skipped={role_totals.get('dry_run_skipped_count', 0)} "
            f"missing_upload={role_totals.get('dry_run_missing_upload_handle_count', 0)} "
            f"barriers={role_totals.get('dry_run_barrier_required_count', 0)} "
            f"overflows={role_totals.get('dry_run_item_overflow_count', 0)}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
