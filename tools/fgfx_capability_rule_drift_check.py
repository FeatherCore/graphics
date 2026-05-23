#!/usr/bin/env python3
"""Check the FGFX capability-rule diagnostics drift policy."""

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

# 中文：capability rules 是“为什么当前 caps 能/不能原生编码”的解释层。
# EN: Capability rules explain current caps decisions; this checker must not
#     infer new caps or alter planner behavior.
TOP_LEVEL_METRICS = {
    "Scenes with capability rules": "capability_rule_scene_count",
    "Capability rules": "rule_count",
    "Native-supported rules": "native_supported_count",
    "Soft-supported rules": "soft_supported_count",
    "State-command rules": "state_command_count",
    "No-blocker rules": "no_blocker_count",
    "Rule overflow scenes": "capability_rule_overflow_scene_count",
    "Source-pass overflow scenes": "capability_rule_source_pass_overflow_scene_count",
}

ROLE_HEADERS = (
    "Role",
    "Rules",
    "Native supported",
    "Soft supported",
    "`op_unsupported`",
    "`state_not_encodable`",
    "`resource_not_encodable`",
    "`three_d_state_unsupported`",
    "`material_unsupported`",
    "`vertex_layout_unsupported`",
    "Rule overflows",
)

BLOCKER_FIELDS = (
    "profile_disabled_count",
    "op_unsupported_count",
    "source_format_unsupported_count",
    "target_format_unsupported_count",
    "blend_mode_unsupported_count",
    "state_not_encodable_count",
    "resource_not_encodable_count",
    "three_d_state_unsupported_count",
    "material_unsupported_count",
    "vertex_layout_unsupported_count",
    "validation_failed_count",
    "texture_feedback_unsupported_count",
    "command_list_unavailable_count",
)

# 中文：baseline 路径的 blocker 必须为 0；候选后端只允许在文档 ceiling 内波动。
# EN: Baseline blockers are exact-zero gates; candidate blockers are bounded by
#     documented ceilings.
ROLE_BLOCKER_COLUMNS = {
    "`op_unsupported`": "capability_op_unsupported_count",
    "`state_not_encodable`": "capability_state_not_encodable_count",
    "`resource_not_encodable`": "capability_resource_not_encodable_count",
    "`three_d_state_unsupported`": "capability_three_d_state_unsupported_count",
    "`material_unsupported`": "capability_material_unsupported_count",
    "`vertex_layout_unsupported`": "capability_vertex_layout_unsupported_count",
}

ROLE_ALL_CAPABILITY_FIELDS = (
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
)


def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    # 中文：只解析手写 policy 表，避免 checker 反向生成或“修正”文档。
    # EN: Parse hand-authored policy tables only; the checker never generates
    #     or repairs policy docs.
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
    raise ValueError("missing top-level capability-rule policy table")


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
                "capability_rule_count": parse_int_cell(
                    row["Rules"], label=f"{role} Rules"
                ),
                "capability_native_supported_count": parse_int_cell(
                    row["Native supported"], label=f"{role} Native supported"
                ),
                "capability_soft_supported_count": parse_int_cell(
                    row["Soft supported"], label=f"{role} Soft supported"
                ),
                "capability_rule_overflow_count": parse_int_cell(
                    row["Rule overflows"], label=f"{role} Rule overflows"
                ),
            }
            for column, field in ROLE_BLOCKER_COLUMNS.items():
                policy[role][field] = parse_int_cell(
                    row[column], label=f"{role} {column}"
                )
        missing = [role for role in EXPECTED_ROLES if role not in policy]
        if missing:
            raise ValueError(
                "capability-rule role policy missing role(s): "
                + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend role capability-rule policy table")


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
    totals = aggregate.get("capability_rule_stat_totals")
    if not isinstance(totals, dict):
        return ["summary aggregate missing capability_rule_stat_totals object"]

    derived = dict(totals)
    derived["capability_rule_scene_count"] = aggregate.get(
        "capability_rule_scene_count"
    )
    derived["capability_rule_overflow_scene_count"] = len(
        aggregate.get("capability_rule_overflow_scenes", [])
    )
    derived["capability_rule_source_pass_overflow_scene_count"] = len(
        aggregate.get("capability_rule_source_pass_overflow_scenes", [])
    )

    # 中文：top-level 是执行 soft oracle 路径，应保持全 supported、无 blocker/overflow。
    # EN: The top-level path is the executed soft oracle path, so it should
    #     remain fully supported with no blockers or overflows.
    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(derived, field, "top-level capability rules")
        if error:
            errors.append(error)
            continue
        expected = policy[metric]
        if actual != expected:
            errors.append(
                f"top-level {field}={actual} differs from policy {expected}"
            )

    for field in BLOCKER_FIELDS:
        actual = int(totals.get(field, 0) or 0)
        if actual != 0:
            errors.append(f"top-level {field}={actual} must remain 0")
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

    scene_count = aggregate.get("capability_rule_scene_count")
    for role in EXPECTED_ROLES:
        totals = role_totals.get(role, {})
        if not isinstance(totals, dict):
            errors.append(f"role totals for {role} must be an object")
            continue
        preview_count = int(totals.get("preview_count", 0) or 0)
        if isinstance(scene_count, int) and preview_count != scene_count:
            errors.append(
                f"{role} preview_count={preview_count} differs from "
                f"capability scene count {scene_count}"
            )
        limits = policy[role]
        for field in ROLE_ALL_CAPABILITY_FIELDS:
            if field not in totals:
                errors.append(f"{role} missing {field}")

        rules = int(totals.get("capability_rule_count", 0) or 0)
        expected_rules = limits["capability_rule_count"]
        if rules != expected_rules:
            errors.append(
                f"{role} capability_rule_count={rules} differs from policy "
                f"{expected_rules}"
            )

        native = int(totals.get("capability_native_supported_count", 0) or 0)
        native_limit = limits["capability_native_supported_count"]
        # 中文：候选 scaffold 用 floor 防止能力覆盖无意下降；soft/Trace 用 exact。
        # EN: Candidate scaffolds use floors to catch native-coverage
        #     regressions; soft/Trace baselines use exact counts.
        if role in CANDIDATE_ROLES:
            if native < native_limit:
                errors.append(
                    f"{role} capability_native_supported_count={native} "
                    f"below policy floor {native_limit}"
                )
        elif native != native_limit:
            errors.append(
                f"{role} capability_native_supported_count={native} differs "
                f"from policy {native_limit}"
            )

        soft = int(totals.get("capability_soft_supported_count", 0) or 0)
        expected_soft = limits["capability_soft_supported_count"]
        if soft != expected_soft:
            errors.append(
                f"{role} capability_soft_supported_count={soft} differs from "
                f"policy {expected_soft}"
            )

        overflow = int(totals.get("capability_rule_overflow_count", 0) or 0)
        overflow_limit = limits["capability_rule_overflow_count"]
        if overflow > overflow_limit:
            errors.append(
                f"{role} capability_rule_overflow_count={overflow} above "
                f"policy ceiling {overflow_limit}"
            )

        for field in ROLE_BLOCKER_COLUMNS.values():
            actual = int(totals.get(field, 0) or 0)
            ceiling = limits[field]
            if role in BASELINE_ROLES and actual != 0:
                errors.append(f"{role} {field}={actual} must remain 0")
            elif actual > ceiling:
                errors.append(
                    f"{role} {field}={actual} above policy ceiling {ceiling}"
                )

        documented_blockers = set(ROLE_BLOCKER_COLUMNS.values())
        for field in ROLE_ALL_CAPABILITY_FIELDS:
            if not field.startswith("capability_") or not field.endswith("_count"):
                continue
            if field in documented_blockers:
                continue
            if field in {
                "capability_rule_count",
                "capability_native_supported_count",
                "capability_soft_supported_count",
                "capability_rule_overflow_count",
            }:
                continue
            actual = int(totals.get(field, 0) or 0)
            if actual != 0:
                errors.append(f"{role} undocumented blocker {field}={actual}")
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
        default=Path("docs/FGFX_BACKEND_CAPABILITY_RULES.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if capability-rule diagnostics drift from policy",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    repo_root = args.repo_root.resolve()
    summary_path = args.summary_json
    if not summary_path.is_absolute():
        summary_path = repo_root / summary_path
    policy_path = args.policy_md
    if not policy_path.is_absolute():
        policy_path = repo_root / policy_path

    try:
        summary = read_json(summary_path)
        policy = parse_policy(policy_path)
        errors = validate_summary(summary, policy)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"FGFX capability rule drift check failed: {exc}", file=sys.stderr)
        return 1

    aggregate = aggregate_from_summary(summary)
    totals = aggregate.get("capability_rule_stat_totals", {})
    roles = aggregate.get("backend_preview_role_totals", {})
    print(
        "FGFX capability rule drift: "
        f"{aggregate.get('capability_rule_scene_count', 0)} scenes, "
        f"{totals.get('rule_count', 0)} top-level rules"
    )
    for role in EXPECTED_ROLES:
        role_totals = roles.get(role, {})
        print(
            f"  {role}: rules={role_totals.get('capability_rule_count', 0)} "
            "native_supported="
            f"{role_totals.get('capability_native_supported_count', 0)} "
            f"soft_supported={role_totals.get('capability_soft_supported_count', 0)} "
            f"overflows={role_totals.get('capability_rule_overflow_count', 0)}"
        )

    if errors:
        print("FGFX capability rule drift check failed:", file=sys.stderr)
        for error in errors:
            print(f"  - {error}", file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
