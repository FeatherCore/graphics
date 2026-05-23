#!/usr/bin/env python3
"""Check the FGFX fallback-workspace-budget diagnostics drift policy."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

from fgfx_tool_common import (
    count_column,
    parse_int_cell,
    parse_markdown_tables,
    read_json,
)


EXPECTED_ROLES = ("soft", "trace", "blitter2d", "nemap")
BASELINE_ROLES = ("soft", "trace")

# 中文：workspace budget 只统计未来 fallback surface/cache 的临时资源压力。
# EN: Workspace budget tracks future fallback-surface/cache pressure only; it
#     does not allocate memory.
TOP_LEVEL_METRICS = {
    "Scenes with fallback-workspace-budget diagnostics":
        "fallback_workspace_budget_scene_count",
    "Items": "item_count",
    "Fit": "fit_count",
    "Blocked": "blocked_count",
    "Skipped": "skipped_count",
    "Over budget": "over_budget_count",
    "Bridgeable": "bridgeable_count",
    "Pre-renderable": "pre_renderable_count",
    "Cacheable": "cacheable_count",
    "Preserves island": "preserves_island_count",
    "Temporary bytes": "estimated_temporary_bytes",
    "Synthetic composites": "synthetic_composite_count",
    "Ordered direct": "ordered_direct_count",
    "Not workspace candidate": "not_workspace_candidate_count",
    "Placement blocked": "placement_blocked_count",
    "Temporary bytes over budget": "temporary_bytes_over_budget_count",
    "Synthetic composites over budget":
        "synthetic_composite_over_budget_count",
    "Report capacity overflow": "report_capacity_overflow_count",
    "Overflow scenes": "fallback_workspace_budget_overflow_scene_count",
}

TOP_LEVEL_DOCUMENTED_FIELDS = {
    "item_count",
    "fit_count",
    "blocked_count",
    "skipped_count",
    "over_budget_count",
    "bridgeable_count",
    "pre_renderable_count",
    "cacheable_count",
    "preserves_island_count",
    "estimated_temporary_bytes",
    "synthetic_composite_count",
    "ordered_direct_count",
    "not_workspace_candidate_count",
    "placement_blocked_count",
    "temporary_bytes_over_budget_count",
    "synthetic_composite_over_budget_count",
    "report_capacity_overflow_count",
}

ROLE_HEADERS = (
    "Role",
    "Items ceiling",
    "Fit floor",
    "Blocked ceiling",
    "Skipped ceiling",
    "Over-budget ceiling",
    "Bridgeable floor",
    "Pre-renderable floor",
    "Cacheable floor",
    "Preserves-island floor",
    "Temporary-byte ceiling",
    "Synthetic-composite ceiling",
    "Placement-blocked ceiling",
    "Temporary-over-budget ceiling",
    "Composite-over-budget ceiling",
    "Overflow ceiling",
)

ROLE_POLICY_FIELDS = {
    "Items ceiling": "fallback_workspace_budget_item_count",
    "Fit floor": "fallback_workspace_budget_fit_count",
    "Blocked ceiling": "fallback_workspace_budget_blocked_count",
    "Skipped ceiling": "fallback_workspace_budget_skipped_count",
    "Over-budget ceiling": "fallback_workspace_budget_over_budget_count",
    "Bridgeable floor": "fallback_workspace_budget_bridgeable_count",
    "Pre-renderable floor": "fallback_workspace_budget_pre_renderable_count",
    "Cacheable floor": "fallback_workspace_budget_cacheable_count",
    "Preserves-island floor":
        "fallback_workspace_budget_preserves_island_count",
    "Temporary-byte ceiling": "fallback_workspace_budget_temporary_bytes",
    "Synthetic-composite ceiling":
        "fallback_workspace_budget_synthetic_composite_count",
    "Placement-blocked ceiling":
        "fallback_workspace_budget_placement_blocked_count",
    "Temporary-over-budget ceiling":
        "fallback_workspace_budget_temporary_over_budget_count",
    "Composite-over-budget ceiling":
        "fallback_workspace_budget_composite_over_budget_count",
    "Overflow ceiling": "fallback_workspace_budget_report_overflow_count",
}

ROLE_REQUIRED_FIELDS = tuple(ROLE_POLICY_FIELDS.values())

BASELINE_EXACT_FIELDS = ROLE_REQUIRED_FIELDS

CANDIDATE_FLOOR_FIELDS = (
    "fallback_workspace_budget_fit_count",
    "fallback_workspace_budget_bridgeable_count",
    "fallback_workspace_budget_pre_renderable_count",
    "fallback_workspace_budget_cacheable_count",
    "fallback_workspace_budget_preserves_island_count",
)

CANDIDATE_CEILING_FIELDS = (
    "fallback_workspace_budget_item_count",
    "fallback_workspace_budget_blocked_count",
    "fallback_workspace_budget_skipped_count",
    "fallback_workspace_budget_over_budget_count",
    "fallback_workspace_budget_temporary_bytes",
    "fallback_workspace_budget_synthetic_composite_count",
    "fallback_workspace_budget_placement_blocked_count",
    "fallback_workspace_budget_temporary_over_budget_count",
    "fallback_workspace_budget_composite_over_budget_count",
    "fallback_workspace_budget_report_overflow_count",
)

def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    # 中文：soft/Trace 不应产生 workspace budget row，候选后端只做压力预览。
    # EN: soft/Trace should not produce workspace budget rows; candidate roles
    #     expose pressure previews only.
    required = set(TOP_LEVEL_METRICS)
    for header, rows in tables:
        column = count_column(header)
        if "Metric" not in header or column is None:
            continue
        by_metric = {row.get("Metric", ""): row for row in rows}
        if not required.issubset(set(by_metric)):
            continue
        return {
            metric: parse_int_cell(
                by_metric[metric][column],
                label=f"top-level policy {metric}",
            )
            for metric in TOP_LEVEL_METRICS
        }
    raise ValueError("missing top-level fallback-workspace-budget drift table")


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
                "fallback-workspace-budget role policy missing role(s): "
                + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend role fallback-workspace-budget drift table")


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
    totals = aggregate.get("fallback_workspace_budget_stat_totals")
    if not isinstance(totals, dict):
        return [
            "summary aggregate missing "
            "fallback_workspace_budget_stat_totals object"
        ]

    derived = dict(totals)
    derived["fallback_workspace_budget_scene_count"] = aggregate.get(
        "fallback_workspace_budget_scene_count"
    )
    overflow_scenes = aggregate.get("fallback_workspace_budget_overflow_scenes")
    # 中文：over-budget 和 overflow 都是 policy 风险，不触发真实 allocator 行为。
    # EN: Over-budget and overflow are policy risks only; no real allocator
    #     behavior is invoked.
    if not isinstance(overflow_scenes, list):
        errors.append(
            "summary aggregate missing list "
            "fallback_workspace_budget_overflow_scenes"
        )
        derived["fallback_workspace_budget_overflow_scene_count"] = None
    else:
        derived["fallback_workspace_budget_overflow_scene_count"] = len(
            overflow_scenes
        )

    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(
            derived, field, "top-level fallback-workspace-budget"
        )
        if error:
            errors.append(error)
            continue
        expected = policy[metric]
        if actual != expected:
            errors.append(
                f"top-level {field}={actual} differs from policy {expected}"
            )

    for field, value in totals.items():
        if field in TOP_LEVEL_DOCUMENTED_FIELDS:
            continue
        if field.endswith("_count") or field == "estimated_temporary_bytes":
            actual = int(value or 0)
            if actual != 0:
                errors.append(
                    "top-level undocumented fallback-workspace-budget "
                    f"{field}={actual}"
                )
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
        raw_totals = role_totals.get(role, {})
        if not isinstance(raw_totals, dict):
            errors.append(f"role totals for {role} must be an object")
            continue
        for field in ROLE_REQUIRED_FIELDS:
            if field not in raw_totals:
                errors.append(f"{role} missing {field}")

        totals = raw_totals
        limits = policy[role]

        if role in BASELINE_ROLES:
            # 中文：baseline 角色所有 workspace 计数必须严格为 0。
            # EN: Baseline roles must keep all workspace counters exactly zero.
            for field in BASELINE_EXACT_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                expected = limits.get(field, 0)
                if actual != expected:
                    errors.append(
                        f"{role} {field}={actual} differs from policy "
                        f"{expected}"
                    )
            if int(totals.get("fallback_workspace_budget_item_count", 0) or 0) != 0:
                errors.append(
                    f"{role} must not have fallback workspace budget rows"
                )
        else:
            # 中文：候选 bridge/cache 信号用 floor，byte/composite 压力用 ceiling。
            # EN: Candidate bridge/cache signals use floors; byte/composite
            #     pressure uses ceilings.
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
        default=Path("docs/FGFX_FALLBACK_WORKSPACE_BUDGET.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help=(
            "fail if the generated fallback-workspace-budget summary "
            "violates policy"
        ),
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
        print(
            f"FGFX fallback-workspace-budget drift check failed: {exc}",
            file=sys.stderr,
        )
        return 1 if args.check else 0

    totals = aggregate.get("fallback_workspace_budget_stat_totals", {})
    roles = aggregate.get("backend_preview_role_totals", {})
    print(
        "FGFX fallback-workspace-budget drift: "
        f"{aggregate.get('fallback_workspace_budget_scene_count', 0)} scenes, "
        f"{totals.get('item_count', 0)} top-level items, "
        f"{totals.get('over_budget_count', 0)} top-level over-budget rows"
    )
    for role in EXPECTED_ROLES:
        role_totals = roles.get(role, {})
        print(
            f"  {role}: "
            f"items={role_totals.get('fallback_workspace_budget_item_count', 0)} "
            f"fit={role_totals.get('fallback_workspace_budget_fit_count', 0)} "
            f"blocked={role_totals.get('fallback_workspace_budget_blocked_count', 0)} "
            f"skipped={role_totals.get('fallback_workspace_budget_skipped_count', 0)} "
            f"over_budget={role_totals.get('fallback_workspace_budget_over_budget_count', 0)} "
            f"bridgeable={role_totals.get('fallback_workspace_budget_bridgeable_count', 0)} "
            f"cacheable={role_totals.get('fallback_workspace_budget_cacheable_count', 0)} "
            f"temp_bytes={role_totals.get('fallback_workspace_budget_temporary_bytes', 0)} "
            f"overflows={role_totals.get('fallback_workspace_budget_report_overflow_count', 0)}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
