#!/usr/bin/env python3
"""Check the FGFX command-list capacity split diagnostics drift policy."""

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

# 中文：capacity split 是未来 command-list 切分预览，不会拆分真实执行路径。
# EN: Capacity split is a future command-list segmentation preview; it never
#     changes real execution order.
TOP_LEVEL_METRICS = {
    "Scenes with command-list split diagnostics": "command_list_split_scene_count",
    "Segments": "segment_count",
    "Ready": "ready_count",
    "Blocked": "blocked_count",
    "Skipped": "skipped_count",
    "Ready for future submit": "ready_for_future_submit_count",
    "Capacity splits": "split_count",
    "Continuations": "continuation_count",
    "Rebind target": "rebind_target_count",
    "Rebind resources": "rebind_resources_count",
    "Packet capacity splits": "packet_capacity_split_count",
    "Command capacity splits": "command_capacity_split_count",
    "Barrier capacity splits": "barrier_capacity_split_count",
    "Bind capacity splits": "bind_capacity_split_count",
    "Fallback bridge capacity splits": "fallback_bridge_capacity_split_count",
    "Byte capacity splits": "byte_capacity_split_count",
    "Invalid policy": "invalid_policy_count",
    "Source overflow": "source_overflow_count",
    "Segment capacity overflow": "segment_capacity_overflow_count",
    "Overflow scenes": "command_list_split_overflow_scene_count",
}

TOP_LEVEL_DOCUMENTED_FIELDS = {
    "segment_count",
    "ready_count",
    "blocked_count",
    "skipped_count",
    "ready_for_future_submit_count",
    "split_count",
    "continuation_count",
    "rebind_target_count",
    "rebind_resources_count",
    "bind_target_count",
    "bind_resource_count",
    "barrier_count",
    "command_count",
    "fallback_surface_count",
    "fallback_composite_count",
    "readback_blocker_count",
    "estimated_packet_count",
    "estimated_packet_bytes",
    "source_blocked_count",
    "source_skipped_count",
    "packet_capacity_split_count",
    "command_capacity_split_count",
    "barrier_capacity_split_count",
    "bind_capacity_split_count",
    "fallback_bridge_capacity_split_count",
    "byte_capacity_split_count",
    "invalid_policy_count",
    "source_overflow_count",
    "segment_capacity_overflow_count",
}

ROLE_HEADERS = (
    "Role",
    "Segments",
    "Ready",
    "Blocked",
    "Skipped",
    "Ready for future submit",
    "Capacity splits",
    "Continuations",
    "Rebind target",
    "Rebind resources",
    "Packet capacity splits",
    "Invalid policy",
    "Source overflow",
    "Segment capacity overflow",
    "Segment overflow",
)

ROLE_POLICY_FIELDS = {
    "Segments": "command_list_split_segment_count",
    "Ready": "command_list_split_ready_count",
    "Blocked": "command_list_split_blocked_count",
    "Skipped": "command_list_split_skipped_count",
    "Ready for future submit": "command_list_split_ready_for_future_submit_count",
    "Capacity splits": "command_list_split_split_count",
    "Continuations": "command_list_split_continuation_count",
    "Rebind target": "command_list_split_rebind_target_count",
    "Rebind resources": "command_list_split_rebind_resources_count",
    "Packet capacity splits": "command_list_split_packet_capacity_count",
    "Invalid policy": "command_list_split_invalid_policy_count",
    "Source overflow": "command_list_split_source_overflow_count",
    "Segment capacity overflow":
        "command_list_split_segment_capacity_overflow_count",
    "Segment overflow": "command_list_split_segment_overflow_count",
}

ROLE_REQUIRED_FIELDS = tuple(ROLE_POLICY_FIELDS.values())

BASELINE_EXACT_FIELDS = ROLE_REQUIRED_FIELDS

CANDIDATE_FLOOR_FIELDS = (
    "command_list_split_ready_count",
    "command_list_split_ready_for_future_submit_count",
)

CANDIDATE_CEILING_FIELDS = (
    "command_list_split_segment_count",
    "command_list_split_blocked_count",
    "command_list_split_skipped_count",
    "command_list_split_split_count",
    "command_list_split_continuation_count",
    "command_list_split_rebind_target_count",
    "command_list_split_rebind_resources_count",
    "command_list_split_packet_capacity_count",
    "command_list_split_invalid_policy_count",
    "command_list_split_source_overflow_count",
    "command_list_split_segment_capacity_overflow_count",
    "command_list_split_segment_overflow_count",
)


def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    # 中文：当前 conservative 默认策略应让 top-level soft 路径没有 split segment。
    # EN: The current conservative default should leave the top-level soft path
    #     with no split segments.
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
    raise ValueError("missing top-level command-list split drift table")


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
                "command-list split role policy missing role(s): "
                + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend role command-list split drift table")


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


def require_int(
    mapping: dict[str, Any], key: str, label: str
) -> tuple[int | None, str | None]:
    value = mapping.get(key)
    if not isinstance(value, int):
        return None, f"{label} missing integer field {key}"
    return value, None


def validate_top_level(aggregate: dict[str, Any], policy: dict[str, int]) -> list[str]:
    errors: list[str] = []
    totals = aggregate.get("command_list_split_stat_totals")
    if not isinstance(totals, dict):
        return ["summary aggregate missing command_list_split_stat_totals object"]

    derived = dict(totals)
    derived["command_list_split_scene_count"] = aggregate.get(
        "command_list_split_scene_count"
    )
    overflow_scenes = aggregate.get("command_list_split_overflow_scenes")
    # 中文：scene list 是 overflow 的唯一来源，避免 summary count 与明细不一致。
    # EN: The scene list is the source of truth for overflow counts.
    if not isinstance(overflow_scenes, list):
        errors.append(
            "summary aggregate missing list command_list_split_overflow_scenes"
        )
        derived["command_list_split_overflow_scene_count"] = None
    else:
        derived["command_list_split_overflow_scene_count"] = len(overflow_scenes)

    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(derived, field, "top-level command-list split")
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
            errors.append(
                f"top-level undocumented command-list split {field}={actual}"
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
            # 中文：soft/Trace 不允许变成 future-submit ready split segment。
            # EN: soft/Trace must not become future-submit ready split segments.
            for field in BASELINE_EXACT_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                expected = limits[field]
                if actual != expected:
                    errors.append(
                        f"{role} {field}={actual} differs from policy {expected}"
                    )
            if int(totals.get("command_list_split_ready_count", 0) or 0) != 0:
                errors.append(f"{role} must not have ready split segments")
            if (
                int(
                    totals.get(
                        "command_list_split_ready_for_future_submit_count", 0
                    )
                    or 0
                )
                != 0
            ):
                errors.append(
                    f"{role} must not have future-submit ready split segments"
                )
        else:
            # 中文：候选 ready segment 用 floor，split/overflow/blocked 压力用 ceiling。
            # EN: Candidate ready segments use floors; split/overflow/blocker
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
        default=Path("docs/FGFX_COMMAND_LIST_CAPACITY_SPLIT.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if the generated command-list split summary violates policy",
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
        print(f"FGFX command-list split drift check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    totals = aggregate.get("command_list_split_stat_totals", {})
    roles = aggregate.get("backend_preview_role_totals", {})
    print(
        "FGFX command-list split drift: "
        f"{aggregate.get('command_list_split_scene_count', 0)} scenes, "
        f"{totals.get('segment_count', 0)} top-level segments, "
        f"{totals.get('split_count', 0)} top-level capacity splits"
    )
    for role in EXPECTED_ROLES:
        role_totals = roles.get(role, {})
        overflow = int(
            role_totals.get("command_list_split_segment_overflow_count", 0) or 0
        ) + int(
            role_totals.get(
                "command_list_split_segment_capacity_overflow_count", 0
            )
            or 0
        ) + int(
            role_totals.get("command_list_split_source_overflow_count", 0) or 0
        )
        print(
            f"  {role}: segments="
            f"{role_totals.get('command_list_split_segment_count', 0)} "
            f"ready={role_totals.get('command_list_split_ready_count', 0)} "
            f"blocked={role_totals.get('command_list_split_blocked_count', 0)} "
            f"skipped={role_totals.get('command_list_split_skipped_count', 0)} "
            f"splits={role_totals.get('command_list_split_split_count', 0)} "
            f"overflows={overflow}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
