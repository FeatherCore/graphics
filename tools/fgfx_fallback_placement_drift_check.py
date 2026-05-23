#!/usr/bin/env python3
"""Check the FGFX fallback-placement diagnostics drift policy."""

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

# 中文：fallback placement 解释软件兜底能否桥接回硬件 island，不执行兜底。
# EN: Fallback placement explains whether software fallback could bridge back to
#     a hardware island; it does not execute fallback work.
TOP_LEVEL_METRICS = {
    "Scenes with fallback-placement diagnostics": "fallback_placement_scene_count",
    "Placements": "placement_count",
    "Non-fallback chains": "non_fallback_chain_count",
    "Ordered direct": "ordered_direct_count",
    "Independent prerender": "independent_prerender_count",
    "Bridged prerender": "bridged_prerender_count",
    "Cache reuse candidate": "cache_reuse_candidate_count",
    "Blocked": "blocked_count",
    "Bridgeable": "bridgeable_count",
    "Pre-renderable": "pre_renderable_count",
    "Cacheable": "cacheable_count",
    "Preserves island": "preserves_island_count",
    "Estimated temporary bytes": "estimated_temporary_bytes",
    "Synthetic composites": "synthetic_composite_count",
    "Role excluded": "role_excluded_count",
    "Not software fallback": "not_software_fallback_count",
    "Ordered dependency": "ordered_dependency_count",
    "Readback required": "readback_required_count",
    "Missing fallback surface": "missing_fallback_surface_count",
    "Missing synthetic composite": "missing_synthetic_composite_count",
    "Bridge target mismatch": "bridge_target_mismatch_count",
    "Workspace capacity": "workspace_capacity_count",
    "Barrier required": "barrier_required_count",
    "Resource-contract blocker": "resource_contract_blocker_count",
    "Abstract-list not-ready": "abstract_list_not_ready_count",
    "Source-plan overflow": "source_plan_overflow_count",
    "Placement capacity overflow": "placement_capacity_overflow_count",
    "Overflow scenes": "fallback_placement_overflow_scene_count",
}

TOP_LEVEL_DOCUMENTED_FIELDS = {
    "placement_count",
    "non_fallback_chain_count",
    "ordered_direct_count",
    "independent_prerender_count",
    "bridged_prerender_count",
    "cache_reuse_candidate_count",
    "blocked_count",
    "bridgeable_count",
    "pre_renderable_count",
    "cacheable_count",
    "preserves_island_count",
    "estimated_temporary_bytes",
    "synthetic_composite_count",
    "role_excluded_count",
    "not_software_fallback_count",
    "ordered_dependency_count",
    "readback_required_count",
    "missing_fallback_surface_count",
    "missing_synthetic_composite_count",
    "bridge_target_mismatch_count",
    "workspace_capacity_count",
    "barrier_required_count",
    "resource_contract_blocker_count",
    "abstract_list_not_ready_count",
    "source_plan_overflow_count",
    "placement_capacity_overflow_count",
}

ROLE_HEADERS = (
    "Role",
    "Placements ceiling",
    "Ordered direct ceiling",
    "Blocked ceiling",
    "Bridgeable floor",
    "Pre-renderable floor",
    "Cacheable floor",
    "Preserves-island floor",
    "Barrier ceiling",
    "Resource-contract ceiling",
    "Abstract-list-not-ready ceiling",
    "Readback ceiling",
    "Placement overflow ceiling",
    "Source overflow ceiling",
)

ROLE_POLICY_FIELDS = {
    "Placements ceiling": "fallback_placement_count",
    "Ordered direct ceiling": "fallback_placement_ordered_direct_count",
    "Blocked ceiling": "fallback_placement_blocked_count",
    "Bridgeable floor": "fallback_placement_bridgeable_count",
    "Pre-renderable floor": "fallback_placement_pre_renderable_count",
    "Cacheable floor": "fallback_placement_cacheable_count",
    "Preserves-island floor": "fallback_placement_preserves_island_count",
    "Barrier ceiling": "fallback_placement_barrier_required_count",
    "Resource-contract ceiling":
        "fallback_placement_resource_contract_blocker_count",
    "Abstract-list-not-ready ceiling":
        "fallback_placement_abstract_list_not_ready_count",
    "Readback ceiling": "fallback_placement_readback_required_count",
    "Placement overflow ceiling": "fallback_placement_overflow_count",
    "Source overflow ceiling": "fallback_placement_source_plan_overflow_count",
}

ROLE_REQUIRED_FIELDS = (
    "fallback_placement_count",
    "fallback_placement_ordered_direct_count",
    "fallback_placement_independent_prerender_count",
    "fallback_placement_bridged_prerender_count",
    "fallback_placement_cache_reuse_candidate_count",
    "fallback_placement_blocked_count",
    "fallback_placement_bridgeable_count",
    "fallback_placement_pre_renderable_count",
    "fallback_placement_cacheable_count",
    "fallback_placement_preserves_island_count",
    "fallback_placement_barrier_required_count",
    "fallback_placement_readback_required_count",
    "fallback_placement_resource_contract_blocker_count",
    "fallback_placement_abstract_list_not_ready_count",
    "fallback_placement_overflow_count",
    "fallback_placement_source_plan_overflow_count",
)

BASELINE_EXACT_FIELDS = ROLE_REQUIRED_FIELDS

CANDIDATE_FLOOR_FIELDS = (
    "fallback_placement_bridgeable_count",
    "fallback_placement_pre_renderable_count",
    "fallback_placement_cacheable_count",
    "fallback_placement_preserves_island_count",
)

CANDIDATE_CEILING_FIELDS = (
    "fallback_placement_count",
    "fallback_placement_ordered_direct_count",
    "fallback_placement_blocked_count",
    "fallback_placement_barrier_required_count",
    "fallback_placement_resource_contract_blocker_count",
    "fallback_placement_abstract_list_not_ready_count",
    "fallback_placement_readback_required_count",
    "fallback_placement_overflow_count",
    "fallback_placement_source_plan_overflow_count",
)


def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    # 中文：top-level soft oracle 没有硬件 fallback placement 行，基线应为 0。
    # EN: The top-level soft oracle path has no hardware fallback-placement rows.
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
    raise ValueError("missing top-level fallback-placement drift table")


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
                "fallback-placement role policy missing role(s): "
                + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend role fallback-placement drift table")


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
    totals = aggregate.get("fallback_placement_stat_totals")
    if not isinstance(totals, dict):
        return ["summary aggregate missing fallback_placement_stat_totals object"]

    derived = dict(totals)
    derived["fallback_placement_scene_count"] = aggregate.get(
        "fallback_placement_scene_count"
    )
    overflow_scenes = aggregate.get("fallback_placement_overflow_scenes")
    # 中文：overflow scene list 用于定位是哪一个 vector 打破了 placement 容量。
    # EN: The overflow scene list locates the vector that broke placement
    #     capacity.
    if not isinstance(overflow_scenes, list):
        errors.append("summary aggregate missing list fallback_placement_overflow_scenes")
        derived["fallback_placement_overflow_scene_count"] = None
    else:
        derived["fallback_placement_overflow_scene_count"] = len(overflow_scenes)

    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(derived, field, "top-level fallback-placement")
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
                    f"top-level undocumented fallback-placement {field}={actual}"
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
            for field in BASELINE_EXACT_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                expected = limits.get(field, 0)
                if actual != expected:
                    errors.append(
                        f"{role} {field}={actual} differs from policy {expected}"
                    )
            if int(totals.get("fallback_placement_count", 0) or 0) != 0:
                errors.append(f"{role} must not have fallback placement rows")
        else:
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
        default=Path("docs/FGFX_FALLBACK_PLACEMENT_POLICY.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if the generated fallback-placement summary violates policy",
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
        print(f"FGFX fallback-placement drift check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    totals = aggregate.get("fallback_placement_stat_totals", {})
    roles = aggregate.get("backend_preview_role_totals", {})
    print(
        "FGFX fallback-placement drift: "
        f"{aggregate.get('fallback_placement_scene_count', 0)} scenes, "
        f"{totals.get('placement_count', 0)} top-level placements, "
        f"{totals.get('non_fallback_chain_count', 0)} top-level non-fallback chains"
    )
    for role in EXPECTED_ROLES:
        role_totals = roles.get(role, {})
        overflow = int(
            role_totals.get("fallback_placement_overflow_count", 0) or 0
        ) + int(
            role_totals.get("fallback_placement_source_plan_overflow_count", 0)
            or 0
        )
        print(
            f"  {role}: placements={role_totals.get('fallback_placement_count', 0)} "
            f"ordered={role_totals.get('fallback_placement_ordered_direct_count', 0)} "
            f"blocked={role_totals.get('fallback_placement_blocked_count', 0)} "
            f"bridgeable={role_totals.get('fallback_placement_bridgeable_count', 0)} "
            f"cacheable={role_totals.get('fallback_placement_cacheable_count', 0)} "
            f"barriers={role_totals.get('fallback_placement_barrier_required_count', 0)} "
            f"overflows={overflow}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
