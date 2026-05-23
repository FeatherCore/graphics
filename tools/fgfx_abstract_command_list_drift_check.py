#!/usr/bin/env python3
"""Check the FGFX abstract command-list diagnostics drift policy."""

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
CANDIDATE_ROLES = ("blitter2d", "nemap")

# 中文：top-level 是当前 soft-oracle 执行路径；在未接真实硬件前应保持
# 零 command-list 形状，任何新增 list/packet 都必须显式更新策略。
# EN: Top-level diagnostics represent the executed soft-oracle path. Before
# real hardware exists, it should keep zero command-list shape unless policy is
# intentionally updated.
TOP_LEVEL_METRICS = {
    "Scenes with abstract command-list diagnostics": "abstract_command_list_scene_count",
    "Lists": "list_count",
    "Packets": "packet_count",
    "Ready": "ready_count",
    "Blocked": "blocked_count",
    "Skipped": "skipped_count",
    "Role excluded": "role_excluded_count",
    "Missing upload handle": "missing_upload_handle_count",
    "Barrier required": "barrier_required_count",
    "Capability blocker": "capability_blocker_count",
    "Resource-contract blocker": "resource_contract_blocker_count",
    "Readback risk": "readback_risk_count",
    "List capacity overflow": "list_capacity_overflow_count",
    "Packet capacity overflow": "packet_capacity_overflow_count",
    "Overflow scenes": "abstract_command_list_overflow_scene_count",
}

TOP_LEVEL_DOCUMENTED_FIELDS = {
    "list_count",
    "packet_count",
    "ready_count",
    "blocked_count",
    "skipped_count",
    "ready_for_future_submit_count",
    "bind_target_count",
    "bind_resource_count",
    "barrier_count",
    "command_count",
    "fallback_surface_count",
    "fallback_composite_count",
    "readback_blocker_count",
    "estimated_packet_count",
    "estimated_packet_bytes",
    "role_excluded_count",
    "dry_run_not_encoded_count",
    "missing_upload_handle_count",
    "barrier_required_count",
    "readback_risk_count",
    "fallback_bridge_required_count",
    "capability_blocker_count",
    "resource_contract_blocker_count",
    "command_list_unavailable_count",
    "command_capacity_count",
    "source_overflow_count",
    "list_capacity_overflow_count",
    "packet_capacity_overflow_count",
}

ROLE_HEADERS = (
    "Role",
    "Lists",
    "Ready",
    "Blocked",
    "Skipped",
    "Ready for future submit",
    "Packets",
    "Bind target",
    "Bind resource",
    "Barrier packets",
    "Command packets",
    "Missing upload",
    "Barrier required",
    "Capability blocker",
    "Resource-contract blocker",
    "Readback risk",
    "Overflow",
)

ROLE_POLICY_FIELDS = {
    "Lists": "abstract_list_count",
    "Ready": "abstract_ready_count",
    "Blocked": "abstract_blocked_count",
    "Skipped": "abstract_skipped_count",
    "Ready for future submit": "abstract_ready_for_future_submit_count",
    "Packets": "abstract_packet_count",
    "Bind target": "abstract_bind_target_count",
    "Bind resource": "abstract_bind_resource_count",
    "Barrier packets": "abstract_barrier_count",
    "Command packets": "abstract_command_count",
    "Missing upload": "abstract_missing_upload_handle_count",
    "Barrier required": "abstract_barrier_required_count",
    "Capability blocker": "abstract_capability_blocker_count",
    "Resource-contract blocker": "abstract_resource_contract_blocker_count",
    "Readback risk": "abstract_readback_risk_count",
    "Overflow": "abstract_overflow_count",
}

# 中文：soft/trace 是 baseline，要求 exact；blitter2d/nemap 是候选 scaffold，
# ready 用 floor，blocked/packet/overflow 压力用 ceiling。
# EN: soft/trace are exact baselines. blitter2d/nemap are candidate scaffolds:
# ready counts use floors, while blocked/packet/overflow pressure uses ceilings.
ROLE_REQUIRED_FIELDS = (
    "abstract_list_count",
    "abstract_ready_count",
    "abstract_blocked_count",
    "abstract_skipped_count",
    "abstract_ready_for_future_submit_count",
    "abstract_packet_count",
    "abstract_bind_target_count",
    "abstract_bind_resource_count",
    "abstract_barrier_count",
    "abstract_command_count",
    "abstract_missing_upload_handle_count",
    "abstract_barrier_required_count",
    "abstract_capability_blocker_count",
    "abstract_resource_contract_blocker_count",
    "abstract_readback_risk_count",
    "abstract_list_overflow_count",
    "abstract_packet_overflow_count",
)

BASELINE_EXACT_FIELDS = tuple(
    field for field in ROLE_REQUIRED_FIELDS
    if field not in {"abstract_list_overflow_count", "abstract_packet_overflow_count"}
) + ("abstract_overflow_count",)

CANDIDATE_FLOOR_FIELDS = (
    "abstract_ready_count",
    "abstract_ready_for_future_submit_count",
)

CANDIDATE_CEILING_FIELDS = (
    "abstract_list_count",
    "abstract_blocked_count",
    "abstract_skipped_count",
    "abstract_packet_count",
    "abstract_bind_target_count",
    "abstract_bind_resource_count",
    "abstract_barrier_count",
    "abstract_command_count",
    "abstract_missing_upload_handle_count",
    "abstract_barrier_required_count",
    "abstract_capability_blocker_count",
    "abstract_resource_contract_blocker_count",
    "abstract_readback_risk_count",
    "abstract_overflow_count",
)


def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    # 中文：用列名定位策略表，而不是依赖标题文字，避免文档标题调整破坏 gate。
    # EN: Select policy tables by columns, not headings, so title edits do not
    # break the drift gate.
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
    raise ValueError("missing top-level abstract command-list drift table")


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
                "abstract command-list role policy missing role(s): "
                + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend role abstract command-list drift table")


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
    totals = aggregate.get("abstract_command_list_stat_totals")
    if not isinstance(totals, dict):
        return ["summary aggregate missing abstract_command_list_stat_totals object"]

    derived = dict(totals)
    derived["abstract_command_list_scene_count"] = aggregate.get(
        "abstract_command_list_scene_count"
    )
    overflow_scenes = aggregate.get("abstract_command_list_overflow_scenes")
    if not isinstance(overflow_scenes, list):
        errors.append(
            "summary aggregate missing list abstract_command_list_overflow_scenes"
        )
        derived["abstract_command_list_overflow_scene_count"] = None
    else:
        derived["abstract_command_list_overflow_scene_count"] = len(overflow_scenes)

    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(derived, field, "top-level abstract command-list")
        if error:
            errors.append(error)
            continue
        expected = policy[metric]
        if actual != expected:
            errors.append(
                f"top-level {field}={actual} differs from policy {expected}"
            )

    for field, value in totals.items():
        # 中文：未在文档中列出的新计数字段必须保持 0；这能发现诊断层悄悄扩张。
        # EN: New undocumented count fields must remain zero; this catches
        # silent diagnostic-surface expansion.
        if not field.endswith("_count"):
            continue
        if field in TOP_LEVEL_DOCUMENTED_FIELDS:
            continue
        actual = int(value or 0)
        if actual != 0:
            errors.append(
                f"top-level undocumented abstract command-list {field}={actual}"
            )
    return errors


def role_totals_with_derived(totals: dict[str, Any]) -> dict[str, Any]:
    # 中文：文档策略只暴露一个 overflow 概念，summary 中拆成 list/packet 两类。
    # EN: The policy exposes one overflow concept, while summaries split list
    # and packet overflow. Derive the comparable value here.
    derived = dict(totals)
    derived["abstract_overflow_count"] = int(
        totals.get("abstract_list_overflow_count", 0) or 0
    ) + int(totals.get("abstract_packet_overflow_count", 0) or 0)
    return derived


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

        totals = role_totals_with_derived(raw_totals)
        limits = policy[role]

        if role in BASELINE_ROLES:
            for field in BASELINE_EXACT_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                expected = limits[field]
                if actual != expected:
                    errors.append(
                        f"{role} {field}={actual} differs from policy {expected}"
                    )
            if int(totals.get("abstract_ready_count", 0) or 0) != 0:
                errors.append(f"{role} must not have abstract ready lists")
            if int(totals.get("abstract_ready_for_future_submit_count", 0) or 0) != 0:
                errors.append(
                    f"{role} must not have abstract future-submit ready lists"
                )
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
        default=Path("docs/FGFX_ABSTRACT_COMMAND_LIST_MANIFEST.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if the generated abstract command-list summary violates policy",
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
        print(f"FGFX abstract command-list drift check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    totals = aggregate.get("abstract_command_list_stat_totals", {})
    roles = aggregate.get("backend_preview_role_totals", {})
    print(
        "FGFX abstract command-list drift: "
        f"{aggregate.get('abstract_command_list_scene_count', 0)} scenes, "
        f"{totals.get('list_count', 0)} top-level lists, "
        f"{totals.get('packet_count', 0)} top-level packets"
    )
    for role in EXPECTED_ROLES:
        role_totals = roles.get(role, {})
        overflow = int(role_totals.get("abstract_list_overflow_count", 0) or 0) + int(
            role_totals.get("abstract_packet_overflow_count", 0) or 0
        )
        print(
            f"  {role}: lists={role_totals.get('abstract_list_count', 0)} "
            f"ready={role_totals.get('abstract_ready_count', 0)} "
            f"blocked={role_totals.get('abstract_blocked_count', 0)} "
            f"skipped={role_totals.get('abstract_skipped_count', 0)} "
            f"packets={role_totals.get('abstract_packet_count', 0)} "
            f"missing_upload={role_totals.get('abstract_missing_upload_handle_count', 0)} "
            f"barriers={role_totals.get('abstract_barrier_required_count', 0)} "
            f"overflows={overflow}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
