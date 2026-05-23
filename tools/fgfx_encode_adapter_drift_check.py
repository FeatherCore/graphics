#!/usr/bin/env python3
"""Check the FGFX abstract encode-adapter diagnostics drift policy."""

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

# 中文：encode_adapter 只是抽象 packet walker，不是 SDK/register/command buffer。
# EN: encode_adapter is an abstract packet walker, not an SDK/register command
#     buffer implementation.
TOP_LEVEL_METRICS = {
    "Scenes with encode-adapter diagnostics": "encode_adapter_scene_count",
    "Items": "item_count",
    "Accepted": "accepted_count",
    "Blocked": "blocked_count",
    "Skipped": "skipped_count",
    "Ready for future submit": "ready_for_future_submit_count",
    "Estimated packet count": "estimated_packet_count",
    "Estimated packet bytes": "estimated_packet_bytes",
    "Source blocked": "source_blocked_count",
    "Source skipped": "source_skipped_count",
    "Missing callback": "missing_callback_count",
    "Command-list unavailable": "command_list_unavailable_count",
    "Adapter rejected": "adapter_rejected_count",
    "Unsupported packet": "unsupported_packet_count",
    "Source overflow": "source_overflow_count",
    "Report capacity overflow": "report_capacity_overflow_count",
    "Overflow scenes": "encode_adapter_overflow_scene_count",
}

TOP_LEVEL_DOCUMENTED_FIELDS = {
    "item_count",
    "accepted_count",
    "blocked_count",
    "skipped_count",
    "ready_for_future_submit_count",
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
    "missing_callback_count",
    "adapter_rejected_count",
    "unsupported_packet_count",
    "command_list_unavailable_count",
    "source_overflow_count",
    "report_capacity_overflow_count",
}

ROLE_HEADERS = (
    "Role",
    "Items",
    "Accepted",
    "Blocked",
    "Skipped",
    "Ready for future submit",
    "Estimated packets",
    "Estimated bytes",
    "Source blocked",
    "Source skipped",
    "Missing callback",
    "Command-list unavailable",
    "Adapter rejected",
    "Unsupported packet",
    "Source overflow",
    "Report capacity overflow",
    "Report overflow",
)

ROLE_POLICY_FIELDS = {
    "Items": "encode_adapter_item_count",
    "Accepted": "encode_adapter_accepted_count",
    "Blocked": "encode_adapter_blocked_count",
    "Skipped": "encode_adapter_skipped_count",
    "Ready for future submit": "encode_adapter_ready_for_future_submit_count",
    "Estimated packets": "encode_adapter_estimated_packet_count",
    "Estimated bytes": "encode_adapter_estimated_packet_bytes",
    "Source blocked": "encode_adapter_source_blocked_count",
    "Source skipped": "encode_adapter_source_skipped_count",
    "Missing callback": "encode_adapter_missing_callback_count",
    "Command-list unavailable": "encode_adapter_command_list_unavailable_count",
    "Adapter rejected": "encode_adapter_adapter_rejected_count",
    "Unsupported packet": "encode_adapter_unsupported_packet_count",
    "Source overflow": "encode_adapter_source_overflow_count",
    "Report capacity overflow": "encode_adapter_report_capacity_overflow_count",
    "Report overflow": "encode_adapter_report_overflow_count",
}

ROLE_REQUIRED_FIELDS = tuple(ROLE_POLICY_FIELDS.values())

BASELINE_EXACT_FIELDS = ROLE_REQUIRED_FIELDS

CANDIDATE_FLOOR_FIELDS = (
    "encode_adapter_accepted_count",
    "encode_adapter_ready_for_future_submit_count",
)

CANDIDATE_CEILING_FIELDS = tuple(
    field for field in ROLE_REQUIRED_FIELDS
    if field not in CANDIDATE_FLOOR_FIELDS
)


def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    # 中文：top-level soft oracle 没有硬件 adapter item，必须保持全 0。
    # EN: The top-level soft oracle path has no hardware adapter items and must
    #     remain all zero.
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
    raise ValueError("missing top-level encode-adapter drift table")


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
                "encode-adapter role policy missing role(s): "
                + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend role encode-adapter drift table")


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
    totals = aggregate.get("encode_adapter_stat_totals")
    if not isinstance(totals, dict):
        return ["summary aggregate missing encode_adapter_stat_totals object"]

    derived = dict(totals)
    derived["encode_adapter_scene_count"] = aggregate.get("encode_adapter_scene_count")
    overflow_scenes = aggregate.get("encode_adapter_overflow_scenes")
    # 中文：adapter overflow 是冻结条件，任何 scene 出现都需要显式更新 policy。
    # EN: Adapter overflow is a freeze-condition violation unless policy is
    #     intentionally updated.
    if not isinstance(overflow_scenes, list):
        errors.append("summary aggregate missing list encode_adapter_overflow_scenes")
        derived["encode_adapter_overflow_scene_count"] = None
    else:
        derived["encode_adapter_overflow_scene_count"] = len(overflow_scenes)

    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(derived, field, "top-level encode-adapter")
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
            errors.append(f"top-level undocumented encode-adapter {field}={actual}")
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
            # 中文：soft/Trace 可以有 skipped baseline 行，但不能 accepted。
            # EN: soft/Trace may have skipped baseline rows, never accepted
            #     hardware-encode rows.
            for field in BASELINE_EXACT_FIELDS:
                actual = int(totals.get(field, 0) or 0)
                expected = limits[field]
                if actual != expected:
                    errors.append(
                        f"{role} {field}={actual} differs from policy {expected}"
                    )
            if int(totals.get("encode_adapter_accepted_count", 0) or 0) != 0:
                errors.append(f"{role} must not have accepted encode-adapter rows")
            if int(totals.get("encode_adapter_ready_for_future_submit_count", 0) or 0) != 0:
                errors.append(
                    f"{role} must not have future-submit ready encode-adapter rows"
                )
        else:
            # 中文：候选 accepted row 只是 non-submit abstract walk，不代表真实命令。
            # EN: Candidate accepted rows are non-submit abstract walks, not real
            #     backend commands.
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
        default=Path("docs/FGFX_ENCODE_ADAPTER_CONTRACT.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if the generated encode-adapter summary violates policy",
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
        print(f"FGFX encode-adapter drift check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    totals = aggregate.get("encode_adapter_stat_totals", {})
    roles = aggregate.get("backend_preview_role_totals", {})
    print(
        "FGFX encode-adapter drift: "
        f"{aggregate.get('encode_adapter_scene_count', 0)} scenes, "
        f"{totals.get('item_count', 0)} top-level items, "
        f"{totals.get('accepted_count', 0)} top-level accepted"
    )
    for role in EXPECTED_ROLES:
        role_totals = roles.get(role, {})
        overflow = int(role_totals.get("encode_adapter_source_overflow_count", 0) or 0)
        overflow += int(
            role_totals.get("encode_adapter_report_capacity_overflow_count", 0) or 0
        )
        overflow += int(role_totals.get("encode_adapter_report_overflow_count", 0) or 0)
        print(
            f"  {role}: items={role_totals.get('encode_adapter_item_count', 0)} "
            f"accepted={role_totals.get('encode_adapter_accepted_count', 0)} "
            f"blocked={role_totals.get('encode_adapter_blocked_count', 0)} "
            f"skipped={role_totals.get('encode_adapter_skipped_count', 0)} "
            f"packets={role_totals.get('encode_adapter_estimated_packet_count', 0)} "
            f"source_blocked={role_totals.get('encode_adapter_source_blocked_count', 0)} "
            f"source_skipped={role_totals.get('encode_adapter_source_skipped_count', 0)} "
            f"overflows={overflow}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
