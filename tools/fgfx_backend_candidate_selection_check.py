#!/usr/bin/env python3
"""Check the FGFX backend candidate selection preview policy."""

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

# 中文：selection preview 只允许在当前两个 non-submit scaffold 中选择；
# soft/trace 永远是基线，不参与硬件候选比较。
# EN: Selection preview can only choose between the two current non-submit
# scaffolds. soft/trace are baselines and never hardware candidates.
TOP_LEVEL_METRICS = {
    "Scenes": "scene_count",
    "Selected scenes": "selected_scene_count",
    "Blocked scenes": "blocked_scene_count",
    "No-candidate scenes": "no_candidate_scene_count",
    "Selected ready abstract lists": "selected_ready_abstract_list_count",
    "Selected real-submit entries": "selected_real_submit_count",
    "Selected preview errors": "selected_preview_error_count",
    "Selected preview overflows": "selected_preview_overflow_count",
}

ROLE_HEADERS = (
    "Role",
    "Selected floor",
    "Ready abstract-list floor",
    "Dry-run encoded floor",
    "Blocked ceiling",
    "Packet ceiling",
    "Real submit ceiling",
    "Preview overflow ceiling",
)

ROLE_POLICY_FIELDS = {
    "Selected floor": "selected_floor",
    "Ready abstract-list floor": "ready_abstract_floor",
    "Dry-run encoded floor": "dry_run_encoded_floor",
    "Blocked ceiling": "abstract_blocked_ceiling",
    "Packet ceiling": "abstract_packet_ceiling",
    "Real submit ceiling": "real_submit_ceiling",
    "Preview overflow ceiling": "preview_overflow_ceiling",
}

REQUIRED_SELECTION_FIELDS = (
    "version",
    "policy",
    "weighted",
    "scene_count",
    "candidate_roles",
    "baseline_roles",
    "tie_break_order",
    "status_counts",
    "selected_role_counts",
    "primary_reason_counts",
    "selected_scene_count",
    "blocked_scene_count",
    "no_candidate_scene_count",
    "selected_ready_abstract_list_count",
    "selected_real_submit_count",
    "selected_preview_error_count",
    "selected_preview_overflow_count",
    "selected_metric_totals",
    "selected_role_metric_totals",
    "scene_rows",
)

REQUIRED_SCENE_ROW_FIELDS = (
    "scene",
    "profile",
    "status",
    "selected_role",
    "primary_reason",
    "has_ready_abstract_lists",
    "selected_metrics",
    "candidate_roles",
    "excluded_roles",
)

REQUIRED_CANDIDATE_ROW_FIELDS = (
    "role",
    "role_class",
    "inclusion_class",
    "selectable",
    "reason",
    "metrics",
)

REQUIRED_METRIC_FIELDS = (
    "abstract_ready_for_future_submit_count",
    "abstract_blocked_count",
    "abstract_packet_count",
    "dry_run_encoded_count",
    "real_submit_count",
    "preview_overflow",
    "ok",
    "real_submit",
    "candidate_for_hardware_island",
)

def find_top_level_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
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
                label=f"selection policy {metric}",
            )
            for metric in TOP_LEVEL_METRICS
        }
    raise ValueError("missing backend candidate selection top-level policy table")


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
                raise ValueError(f"duplicate selection policy role: {role}")
            policy[role] = {
                field: parse_int_cell(row[column], label=f"{role} {column}")
                for column, field in ROLE_POLICY_FIELDS.items()
            }
        missing = [role for role in CANDIDATE_ROLES if role not in policy]
        if missing:
            raise ValueError(
                "selection role policy missing role(s): " + ", ".join(missing)
            )
        return policy
    raise ValueError("missing backend candidate selection role policy table")


def parse_policy(path: Path) -> dict[str, Any]:
    # 中文：策略文档是人工维护的，checker 只读表并校验 drift，不回写文档。
    # EN: The policy doc is hand-authored; this checker reads tables only and
    # never rewrites policy files.
    tables = parse_markdown_tables(path)
    return {
        "top_level": find_top_level_policy(tables),
        "roles": find_role_policy(tables),
    }


def selection_from_summary(summary: dict[str, Any]) -> dict[str, Any]:
    aggregate = summary.get("aggregate")
    if not isinstance(aggregate, dict):
        raise ValueError("summary missing aggregate object")
    selection = aggregate.get("backend_candidate_selection")
    if not isinstance(selection, dict):
        raise ValueError("summary aggregate missing backend_candidate_selection")
    return selection


def require_int(mapping: dict[str, Any], key: str, label: str) -> tuple[int | None, str | None]:
    value = mapping.get(key)
    if not isinstance(value, int):
        return None, f"{label} missing integer field {key}"
    return value, None


def validate_schema(selection: dict[str, Any]) -> list[str]:
    errors: list[str] = []
    for field in REQUIRED_SELECTION_FIELDS:
        if field not in selection:
            errors.append(f"backend_candidate_selection missing {field}")
    if errors:
        return errors
    if selection.get("version") != 1:
        errors.append("backend_candidate_selection.version must be 1")
    if selection.get("policy") != "raw_metric_selection":
        errors.append(
            "backend_candidate_selection.policy must be raw_metric_selection"
        )
    if selection.get("weighted") is not False:
        errors.append("backend_candidate_selection.weighted must be false")
    if selection.get("candidate_roles") != list(CANDIDATE_ROLES):
        errors.append(
            "backend_candidate_selection.candidate_roles must be "
            + ", ".join(CANDIDATE_ROLES)
        )
    if selection.get("baseline_roles") != list(BASELINE_ROLES):
        errors.append(
            "backend_candidate_selection.baseline_roles must be "
            + ", ".join(BASELINE_ROLES)
        )
    if selection.get("tie_break_order") != ["nemap", "blitter2d"]:
        errors.append("backend_candidate_selection tie_break_order is invalid")

    for field in (
        "status_counts",
        "selected_role_counts",
        "primary_reason_counts",
        "selected_metric_totals",
        "selected_role_metric_totals",
    ):
        if not isinstance(selection.get(field), dict):
            errors.append(f"backend_candidate_selection.{field} must be an object")

    rows = selection.get("scene_rows")
    if not isinstance(rows, list):
        errors.append("backend_candidate_selection.scene_rows must be a list")
        return errors
    if selection.get("scene_count") != len(rows):
        errors.append(
            "backend_candidate_selection.scene_count must match scene_rows length"
        )

    for index, row in enumerate(rows):
        # 中文：逐场景 row 是后续 selected_execution_manifest 的输入，
        # 所以这里先保证候选/基线角色和 tie-break 语义稳定。
        # EN: Per-scene rows feed selected_execution_manifest, so validate role
        # exclusion and tie-break inputs before policy floors/ceilings.
        if not isinstance(row, dict):
            errors.append(f"selection scene row {index} must be an object")
            continue
        for field in REQUIRED_SCENE_ROW_FIELDS:
            if field not in row:
                errors.append(f"selection scene row {index} missing {field}")
        status = row.get("status")
        if status not in {"selected", "blocked", "no_candidate"}:
            errors.append(f"selection scene row {index} has invalid status")
        selected_role = row.get("selected_role")
        if status == "selected" and selected_role not in CANDIDATE_ROLES:
            errors.append(
                f"selection scene row {index} selected_role must be a candidate"
            )
        if status != "selected" and selected_role is not None:
            errors.append(
                f"selection scene row {index} non-selected status must not set role"
            )
        if row.get("excluded_roles") != list(BASELINE_ROLES):
            errors.append(
                f"selection scene row {index} must exclude soft and trace"
            )
        candidate_rows = row.get("candidate_roles")
        if not isinstance(candidate_rows, list):
            errors.append(f"selection scene row {index} candidate_roles invalid")
            continue
        candidate_role_names = [candidate.get("role") for candidate in candidate_rows]
        if candidate_role_names != list(CANDIDATE_ROLES):
            errors.append(
                f"selection scene row {index} candidate_roles must be "
                + ", ".join(CANDIDATE_ROLES)
            )
        for candidate in candidate_rows:
            if not isinstance(candidate, dict):
                errors.append(f"selection scene row {index} candidate invalid")
                continue
            for field in REQUIRED_CANDIDATE_ROW_FIELDS:
                if field not in candidate:
                    errors.append(
                        f"selection scene row {index} candidate missing {field}"
                    )
            metrics = candidate.get("metrics")
            if not isinstance(metrics, dict):
                errors.append(
                    f"selection scene row {index} candidate metrics invalid"
                )
                continue
            for field in REQUIRED_METRIC_FIELDS:
                if field not in metrics:
                    errors.append(
                        f"selection scene row {index} candidate metrics missing {field}"
                    )
    return errors


def validate_hard_gates(selection: dict[str, Any]) -> list[str]:
    errors: list[str] = []
    if int(selection.get("selected_real_submit_count", 0) or 0) != 0:
        errors.append("selection must not choose real-submit entries")
    if int(selection.get("selected_preview_error_count", 0) or 0) != 0:
        errors.append("selection must not choose preview errors")
    if int(selection.get("selected_preview_overflow_count", 0) or 0) != 0:
        errors.append("selection must not choose preview overflows")

    for index, row in enumerate(selection.get("scene_rows", [])):
        if not isinstance(row, dict):
            continue
        selected_role = row.get("selected_role")
        if selected_role in BASELINE_ROLES:
            errors.append(
                f"selection scene row {index} selected baseline role {selected_role}"
            )
        for candidate in row.get("candidate_roles", []):
            if not isinstance(candidate, dict):
                continue
            role = candidate.get("role")
            metrics = candidate.get("metrics", {})
            if role in BASELINE_ROLES:
                errors.append(
                    f"selection scene row {index} contains baseline candidate {role}"
                )
            if bool(metrics.get("real_submit", False)) or int(
                metrics.get("real_submit_count", 0) or 0
            ):
                errors.append(f"{role} selection candidate reports real submit")
            if not bool(metrics.get("ok", False)):
                errors.append(f"{role} selection candidate reports preview error")
            if bool(metrics.get("preview_overflow", False)):
                errors.append(f"{role} selection candidate reports preview overflow")
    return errors


def role_selection_totals(selection: dict[str, Any]) -> dict[str, dict[str, int]]:
    # 中文：按 selected role 重新聚合，而不是信任 summary 里的派生 totals；
    # 这样能发现 scene_rows 与 aggregate 之间的 drift。
    # EN: Re-aggregate from selected scene rows instead of trusting derived
    # totals, catching drift between scene_rows and aggregate fields.
    totals = {
        role: {
            "selected_count": 0,
            "ready_abstract_count": 0,
            "dry_run_encoded_count": 0,
            "abstract_blocked_count": 0,
            "abstract_packet_count": 0,
            "real_submit_count": 0,
            "preview_overflow_count": 0,
        }
        for role in CANDIDATE_ROLES
    }
    for row in selection.get("scene_rows", []):
        if not isinstance(row, dict) or row.get("status") != "selected":
            continue
        role = row.get("selected_role")
        if role not in totals:
            continue
        metrics = row.get("selected_metrics")
        if not isinstance(metrics, dict):
            metrics = {}
        totals[role]["selected_count"] += 1
        totals[role]["ready_abstract_count"] += int(
            metrics.get("abstract_ready_for_future_submit_count", 0) or 0
        )
        totals[role]["dry_run_encoded_count"] += int(
            metrics.get("dry_run_encoded_count", 0) or 0
        )
        totals[role]["abstract_blocked_count"] += int(
            metrics.get("abstract_blocked_count", 0) or 0
        )
        totals[role]["abstract_packet_count"] += int(
            metrics.get("abstract_packet_count", 0) or 0
        )
        totals[role]["real_submit_count"] += int(
            metrics.get("real_submit_count", 0) or 0
        )
        totals[role]["preview_overflow_count"] += int(
            bool(metrics.get("preview_overflow", False))
        )
    return totals


def validate_policy(selection: dict[str, Any], policy: dict[str, Any]) -> list[str]:
    errors: list[str] = []
    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(selection, field, "backend selection")
        if error:
            errors.append(error)
            continue
        expected = policy["top_level"][metric]
        if actual != expected:
            errors.append(f"selection {field}={actual} differs from policy {expected}")

    role_totals = role_selection_totals(selection)
    for role in CANDIDATE_ROLES:
        # 中文：正向能力用 floor 防止无意回退；阻塞/压力用 ceiling 防止膨胀。
        # EN: Positive capability uses floors to catch regressions; blocker and
        # pressure metrics use ceilings to catch growth.
        totals = role_totals[role]
        limits = policy["roles"][role]
        checks = (
            ("selected_count", ">=", "selected_floor"),
            ("ready_abstract_count", ">=", "ready_abstract_floor"),
            ("dry_run_encoded_count", ">=", "dry_run_encoded_floor"),
            ("abstract_blocked_count", "<=", "abstract_blocked_ceiling"),
            ("abstract_packet_count", "<=", "abstract_packet_ceiling"),
            ("real_submit_count", "<=", "real_submit_ceiling"),
            ("preview_overflow_count", "<=", "preview_overflow_ceiling"),
        )
        for field, op, policy_field in checks:
            value = totals[field]
            expected = limits[policy_field]
            if op == ">=" and value < expected:
                errors.append(
                    f"{role} selection {field}={value} below policy floor {expected}"
                )
            if op == "<=" and value > expected:
                errors.append(
                    f"{role} selection {field}={value} above policy ceiling {expected}"
                )
    return errors


def validate_summary(summary: dict[str, Any], policy: dict[str, Any]) -> list[str]:
    try:
        selection = selection_from_summary(summary)
    except ValueError as exc:
        return [str(exc)]
    errors = validate_schema(selection)
    if errors:
        return errors
    errors.extend(validate_hard_gates(selection))
    errors.extend(validate_policy(selection, policy))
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
        default=Path("docs/FGFX_BACKEND_CANDIDATE_SELECTION.md"),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if backend candidate selection violates current policy",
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
        selection = selection_from_summary(summary)
        errors = validate_summary(summary, policy)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"FGFX backend candidate selection check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    role_totals = role_selection_totals(selection)
    print(
        "FGFX backend candidate selection: "
        f"{selection.get('scene_count', 0)} scenes, "
        f"selected={selection.get('selected_scene_count', 0)}, "
        f"blocked={selection.get('blocked_scene_count', 0)}, "
        f"no_candidate={selection.get('no_candidate_scene_count', 0)}"
    )
    for role in CANDIDATE_ROLES:
        totals = role_totals.get(role, {})
        print(
            f"  {role}: selected={totals.get('selected_count', 0)} "
            f"ready={totals.get('ready_abstract_count', 0)} "
            f"dry_run_encoded={totals.get('dry_run_encoded_count', 0)} "
            f"blocked={totals.get('abstract_blocked_count', 0)} "
            f"packets={totals.get('abstract_packet_count', 0)}"
        )

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
