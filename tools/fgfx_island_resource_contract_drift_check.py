#!/usr/bin/env python3
"""Check the FGFX island resource contract diagnostics drift policy."""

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

# 中文：island resource contract 汇总未来 submit 前置资源/同步，不做 upload/submit。
# EN: Island resource contracts summarize future submit preconditions; they do
#     not upload resources or submit work.
TOP_LEVEL_METRICS = {
    "Scenes with island contract diagnostics": "island_resource_contract_scene_count",
    "Graph island contract scenes": "graph_island_resource_contract_scene_count",
    "Top-level soft-oracle island contracts": "contract_count",
    "Top-level copied island requirements": "requirement_count",
    "Top-level unassigned requirements": "unassigned_requirement_count",
    "Top-level GPU-read resources": "gpu_read_resource_count",
    "Top-level GPU-write targets": "gpu_write_target_count",
    "Top-level upload handles": "upload_handle_count",
    "Top-level barriers": "barrier_count",
    "Top-level fallback surfaces": "fallback_surface_count",
    "Top-level synthetic composites": "synthetic_composite_count",
    "Top-level readback risks": "readback_risk_count",
    "Top-level submit-precondition-satisfied contracts":
        "submit_precondition_satisfied_count",
    "Top-level bridge-satisfied contracts": "bridge_satisfied_count",
    "Top-level contract overflow scenes":
        "island_resource_contract_overflow_scene_count",
    "Top-level requirement overflow scenes":
        "island_resource_contract_requirement_overflow_scene_count",
    "Top-level chain overflow scenes":
        "island_resource_contract_chain_overflow_scene_count",
    "Top-level source-plan overflow scenes":
        "island_resource_contract_source_plan_overflow_scene_count",
    "Top-level fallback-bridge overflow scenes":
        "island_resource_contract_fallback_bridge_overflow_scene_count",
}

ROLE_HEADERS = (
    "Role",
    "Contracts",
    "Requirements",
    "Submit preconditions",
    "Upload handles",
    "Barriers",
    "Readback risks",
    "Contract overflow",
    "Requirement overflow",
    "Real submit",
)

ROLE_POLICY_FIELDS = {
    "Contracts": "island_resource_contract_count",
    "Requirements": "island_resource_requirement_count",
    "Submit preconditions": "island_contract_submit_precondition_satisfied_count",
    "Upload handles": "island_contract_upload_handle_count",
    "Barriers": "island_contract_barrier_count",
    "Readback risks": "island_contract_readback_risk_count",
    "Contract overflow": "island_contract_overflow_count",
    "Requirement overflow": "island_contract_requirement_overflow_count",
    "Real submit": "real_submit_count",
}

ROLE_REQUIRED_FIELDS = tuple(ROLE_POLICY_FIELDS.values())
BASELINE_EXACT_FIELDS = ROLE_REQUIRED_FIELDS
CANDIDATE_FLOOR_FIELDS = (
    "island_resource_contract_count",
    "island_contract_submit_precondition_satisfied_count",
)
CANDIDATE_CEILING_FIELDS = tuple(
    field for field in ROLE_REQUIRED_FIELDS
    if field not in CANDIDATE_FLOOR_FIELDS
)


def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    # 中文：文档表是冻结 baseline；checker 只验证 summary 没有漂移。
    # EN: Markdown tables are the frozen baseline; the checker only validates
    #     summary drift.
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
    raise ValueError("missing top-level island-resource drift table")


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
                raise ValueError(f"duplicate island-resource role row: {role}")
            policy[role] = {
                field: parse_int_cell(row[column], label=f"{role} {column}")
                for column, field in ROLE_POLICY_FIELDS.items()
            }
        missing = [role for role in EXPECTED_ROLES if role not in policy]
        if missing:
            raise ValueError(
                "island-resource role policy missing role(s): "
                + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend role island-resource drift table")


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


def derived_top_level(aggregate: dict[str, Any]) -> tuple[dict[str, int], list[str]]:
    errors: list[str] = []
    totals = aggregate.get("island_resource_contract_stat_totals")
    if not isinstance(totals, dict):
        return {}, [
            "summary aggregate missing island_resource_contract_stat_totals object"
        ]

    derived = dict(totals)
    derived["island_resource_contract_scene_count"] = aggregate.get(
        "island_resource_contract_scene_count"
    )

    graph_scenes = aggregate.get("graph_island_resource_contract_scenes")
    if not isinstance(graph_scenes, list):
        errors.append(
            "summary aggregate missing graph_island_resource_contract_scenes list"
        )
        derived["graph_island_resource_contract_scene_count"] = None
    else:
        derived["graph_island_resource_contract_scene_count"] = len(graph_scenes)

    overflow_lists = (
        (
            "island_resource_contract_overflow_scenes",
            "island_resource_contract_overflow_scene_count",
        ),
        (
            "island_resource_contract_requirement_overflow_scenes",
            "island_resource_contract_requirement_overflow_scene_count",
        ),
        (
            "island_resource_contract_chain_overflow_scenes",
            "island_resource_contract_chain_overflow_scene_count",
        ),
        (
            "island_resource_contract_source_plan_overflow_scenes",
            "island_resource_contract_source_plan_overflow_scene_count",
        ),
        (
            "island_resource_contract_fallback_bridge_overflow_scenes",
            "island_resource_contract_fallback_bridge_overflow_scene_count",
        ),
    )
    # 中文：每类 overflow 都保留独立 scene list，便于定位 contract/requirement 来源。
    # EN: Each overflow class keeps its own scene list to locate contract or
    #     requirement pressure.
    for list_name, field in overflow_lists:
        values = aggregate.get(list_name)
        if not isinstance(values, list):
            errors.append(f"summary aggregate missing {list_name} list")
            derived[field] = None
        else:
            derived[field] = len(values)
            if values:
                errors.append(f"{list_name} must remain empty")
    return derived, errors


def validate_top_level(aggregate: dict[str, Any], policy: dict[str, int]) -> list[str]:
    derived, errors = derived_top_level(aggregate)
    if not derived:
        return errors

    scenes = aggregate.get("island_resource_contract_scenes")
    if not isinstance(scenes, list):
        errors.append("summary aggregate missing island_resource_contract_scenes list")
    else:
        expected = policy["Scenes with island contract diagnostics"]
        if len(scenes) != expected:
            errors.append(
                f"island_resource_contract_scenes has {len(scenes)} entries, "
                f"expected {expected}"
            )

    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(derived, field, "top-level island-resource")
        if error:
            errors.append(error)
            continue
        expected = policy[metric]
        if actual != expected:
            errors.append(
                f"top-level {field}={actual} differs from policy {expected}"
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
        totals = role_totals.get(role, {})
        if not isinstance(totals, dict):
            errors.append(f"role totals for {role} must be an object")
            continue
        for field in ROLE_REQUIRED_FIELDS:
            if field not in totals:
                errors.append(f"{role} missing {field}")

        limits = policy[role]
        if role in BASELINE_ROLES:
            # 中文：soft/Trace 可作为诊断 baseline，但不能报告 real submit。
            # EN: soft/Trace may be diagnostics baselines, but must not report
            #     real submit.
            for field in BASELINE_EXACT_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                expected = limits[field]
                if actual != expected:
                    errors.append(
                        f"{role} {field}={actual} differs from policy {expected}"
                    )
        else:
            # 中文：候选 submit-precondition 用 floor，资源/barrier/readback 用 ceiling。
            # EN: Candidate submit preconditions use floors; resource/barrier/
            #     readback pressure uses ceilings.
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

        if int(totals.get("real_submit_count", 0) or 0) != 0:
            errors.append(f"{role} must not report real submit")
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
        default=Path("docs/FGFX_ISLAND_RESOURCE_CONTRACT.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if generated island-resource summary violates policy",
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
        print(f"FGFX island-resource drift check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    totals = aggregate.get("island_resource_contract_stat_totals", {})
    roles = aggregate.get("backend_preview_role_totals", {})
    print(
        "FGFX island-resource drift: "
        f"{aggregate.get('island_resource_contract_scene_count', 0)} scenes, "
        f"top-level contracts={totals.get('contract_count', 0)} "
        f"requirements={totals.get('requirement_count', 0)} "
        f"unassigned={totals.get('unassigned_requirement_count', 0)}"
    )
    for role in EXPECTED_ROLES:
        role_totals = roles.get(role, {})
        overflow = int(role_totals.get("island_contract_overflow_count", 0) or 0)
        overflow += int(
            role_totals.get("island_contract_requirement_overflow_count", 0) or 0
        )
        print(
            f"  {role}: contracts="
            f"{role_totals.get('island_resource_contract_count', 0)} "
            f"requirements="
            f"{role_totals.get('island_resource_requirement_count', 0)} "
            f"submit_ready="
            f"{role_totals.get('island_contract_submit_precondition_satisfied_count', 0)} "
            f"uploads={role_totals.get('island_contract_upload_handle_count', 0)} "
            f"barriers={role_totals.get('island_contract_barrier_count', 0)} "
            f"overflows={overflow}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
