#!/usr/bin/env python3
"""Check the FGFX selected-execution manifest diagnostics drift policy."""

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
STATUSES = ("selected", "blocked", "no_candidate")

# 中文：selected_execution 是当前最终 handoff 边界；这里的 exact/floor/ceiling
# 直接锁住 “未来 submit 交接” 的稳定性。
# EN: selected_execution is the final current handoff boundary. These
# exact/floor/ceiling tables lock future-submit handoff stability.
TOP_LEVEL_METRICS = {
    "Scenes": "selected_execution_scene_count",
    "Selected scenes": "selected_scene_count",
    "Blocked scenes": "blocked_scene_count",
    "No-candidate scenes": "no_candidate_scene_count",
    "Execution units": "execution_unit_count",
    "Accepted execution units": "accepted_count",
    "Blocked execution units": "blocked_count",
    "Skipped execution units": "skipped_count",
    "Ready for future submit units": "ready_for_future_submit_count",
    "Estimated packet count": "estimated_packet_count",
    "Estimated packet bytes": "estimated_packet_bytes",
    "Fallback placement rows": "fallback_placement_count",
    "Source-blocked unit blockers": "source_blocked_count",
    "Selected real-submit entries": "selected_real_submit_count",
    "Selected preview errors": "selected_preview_error_count",
    "Selected preview overflows": "selected_preview_overflow_count",
}

TOP_LEVEL_EXACT_METRICS = (
    "Scenes",
    "Selected scenes",
    "Blocked scenes",
    "No-candidate scenes",
    "Skipped execution units",
    "Selected real-submit entries",
    "Selected preview errors",
    "Selected preview overflows",
)

TOP_LEVEL_FLOOR_METRICS = (
    "Execution units",
    "Accepted execution units",
    "Ready for future submit units",
)

TOP_LEVEL_CEILING_METRICS = (
    "Blocked execution units",
    "Estimated packet count",
    "Estimated packet bytes",
    "Fallback placement rows",
    "Source-blocked unit blockers",
)

ROLE_HEADERS = ("Role", "Selected scenes")
REASON_HEADERS = ("Reason", "Count")
WORKSPACE_METRICS = {
    "Workspace budget rows": "item_count",
    "Fit rows": "fit_count",
    "Blocked rows": "blocked_count",
    "Skipped rows": "skipped_count",
    "Over-budget rows": "over_budget_count",
    "Bridgeable rows": "bridgeable_count",
    "Pre-renderable rows": "pre_renderable_count",
    "Cacheable rows": "cacheable_count",
    "Preserves-island rows": "preserves_island_count",
    "Temporary bytes": "estimated_temporary_bytes",
    "Synthetic composites": "synthetic_composite_count",
    "Placement-blocked rows": "placement_blocked_count",
    "Temporary bytes over budget": "temporary_bytes_over_budget_count",
    "Synthetic composites over budget":
        "synthetic_composite_over_budget_count",
    "Selected workspace overflows":
        "selected_workspace_overflow_scene_count",
}

WORKSPACE_EXACT_METRICS = (
    "Workspace budget rows",
    "Fit rows",
    "Over-budget rows",
    "Bridgeable rows",
    "Pre-renderable rows",
    "Cacheable rows",
    "Preserves-island rows",
    "Temporary bytes over budget",
    "Synthetic composites over budget",
    "Selected workspace overflows",
)

WORKSPACE_CEILING_METRICS = (
    "Blocked rows",
    "Skipped rows",
    "Temporary bytes",
    "Synthetic composites",
    "Placement-blocked rows",
)

WORKSPACE_OVERFLOW_FIELDS = (
    "source_placement_overflow_count",
    "source_plan_overflow_count",
    "chain_overflow_count",
    "island_overflow_count",
    "requirement_overflow_count",
    "contract_overflow_count",
    "abstract_list_overflow_count",
    "report_capacity_overflow_count",
)

HANDOFF_METRICS = {
    "Scenes": "selected_execution_scene_count",
    "Baseline role selected scenes": "baseline_role_selected_count",
    "Candidate role selected scenes": "candidate_role_selected_count",
    "Selected real-submit entries": "selected_real_submit_count",
    "Selected preview errors": "selected_preview_error_count",
    "Selected preview overflows": "selected_preview_overflow_count",
    "Selected workspace overflows": "selected_workspace_overflow_scene_count",
}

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
                label=f"selected-execution policy {metric}",
            )
            for metric in TOP_LEVEL_METRICS
        }
    raise ValueError("missing selected-execution top-level drift table")


def find_role_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    required = set(ROLE_HEADERS)
    for header, rows in tables:
        if not required.issubset(set(header)):
            continue
        policy: dict[str, int] = {}
        for row in rows:
            role = row["Role"].strip("` ")
            if role in policy:
                raise ValueError(f"duplicate selected-execution role row: {role}")
            policy[role] = parse_int_cell(
                row["Selected scenes"],
                label=f"{role} selected scenes",
            )
        missing = [role for role in EXPECTED_ROLES if role not in policy]
        if missing:
            raise ValueError(
                "selected-execution role policy missing role(s): "
                + ", ".join(missing)
            )
        return policy
    raise ValueError("missing selected-execution role drift table")


def find_reason_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    required = set(REASON_HEADERS)
    for header, rows in tables:
        if not required.issubset(set(header)):
            continue
        policy: dict[str, int] = {}
        for row in rows:
            reason = row["Reason"].strip("` ")
            if reason in policy:
                raise ValueError(
                    f"duplicate selected-execution reason row: {reason}"
                )
            policy[reason] = parse_int_cell(
                row["Count"],
                label=f"{reason} reason count",
            )
        if "ready_abstract_list" in policy and "no_ready_abstract_list" in policy:
            return policy
    raise ValueError("missing selected-execution reason drift table")


def find_workspace_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    required = set(WORKSPACE_METRICS)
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
                label=f"selected workspace policy {metric}",
            )
            for metric in WORKSPACE_METRICS
        }
    raise ValueError("missing selected workspace budget drift table")


def find_handoff_policy(
    tables: list[tuple[list[str], list[dict[str, str]]]]
) -> dict[str, int]:
    required = set(HANDOFF_METRICS)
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
                label=f"future submit handoff policy {metric}",
            )
            for metric in HANDOFF_METRICS
        }
    raise ValueError("missing future submit handoff freeze drift table")


def parse_policy(path: Path, handoff_path: Path | None = None) -> dict[str, Any]:
    # 中文：默认从同一个 selected-execution 文档读取 baseline 和 freeze 表；
    # handoff_path 仅为历史兼容，不鼓励再拆出新的 handoff 文档。
    # EN: By default, read both baseline and freeze tables from the selected
    # execution doc. handoff_path is legacy compatibility, not a new doc split.
    tables = parse_markdown_tables(path)
    handoff_tables = list(tables)
    if handoff_path is not None and handoff_path != path and handoff_path.exists():
        handoff_tables = parse_markdown_tables(handoff_path) + handoff_tables
    return {
        "top_level": find_top_level_policy(tables),
        "roles": find_role_policy(tables),
        "reasons": find_reason_policy(tables),
        "workspace": find_workspace_policy(tables),
        "handoff": find_handoff_policy(handoff_tables),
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


def derived_selected_execution(aggregate: dict[str, Any]) -> tuple[dict[str, int], list[str]]:
    errors: list[str] = []
    totals = aggregate.get("selected_execution_stat_totals")
    if not isinstance(totals, dict):
        return {}, ["summary aggregate missing selected_execution_stat_totals object"]

    status_counts = aggregate.get("selected_execution_status_counts")
    if not isinstance(status_counts, dict):
        errors.append(
            "summary aggregate missing selected_execution_status_counts object"
        )
        status_counts = {}

    blockers = aggregate.get("selected_execution_unit_blocker_totals")
    if not isinstance(blockers, dict):
        errors.append(
            "summary aggregate missing selected_execution_unit_blocker_totals object"
        )
        blockers = {}

    derived = dict(totals)
    # 中文：summary 将场景状态和 blocker 拆在不同 aggregate 字段；这里合成
    # policy 表可直接比较的一行指标。
    # EN: The summary stores scene status and blockers in separate aggregate
    # fields; derive one policy-comparable metric map here.
    derived["selected_execution_scene_count"] = aggregate.get(
        "selected_execution_scene_count"
    )
    derived["selected_scene_count"] = status_counts.get("selected", 0)
    derived["blocked_scene_count"] = status_counts.get("blocked", 0)
    derived["no_candidate_scene_count"] = status_counts.get("no_candidate", 0)
    derived["source_blocked_count"] = blockers.get("source_blocked", 0)
    return derived, errors


def compare_policy_metric(
    *,
    metric: str,
    actual: int,
    expected: int,
) -> str | None:
    field = TOP_LEVEL_METRICS[metric]
    if metric in TOP_LEVEL_EXACT_METRICS:
        if actual != expected:
            return f"top-level {field}={actual} differs from policy {expected}"
    elif metric in TOP_LEVEL_FLOOR_METRICS:
        if actual < expected:
            return f"top-level {field}={actual} below policy floor {expected}"
    elif metric in TOP_LEVEL_CEILING_METRICS:
        if actual > expected:
            return f"top-level {field}={actual} above policy ceiling {expected}"
    else:
        raise AssertionError(f"unclassified selected-execution metric {metric}")
    return None


def validate_top_level(aggregate: dict[str, Any], policy: dict[str, int]) -> list[str]:
    derived, errors = derived_selected_execution(aggregate)
    if not derived:
        return errors

    for metric, field in TOP_LEVEL_METRICS.items():
        actual, error = require_int(derived, field, "top-level selected-execution")
        if error:
            errors.append(error)
            continue
        comparison = compare_policy_metric(
            metric=metric,
            actual=actual,
            expected=policy[metric],
        )
        if comparison:
            errors.append(comparison)

    scenes = aggregate.get("selected_execution_scenes")
    if not isinstance(scenes, list):
        errors.append("summary aggregate missing selected_execution_scenes list")
    else:
        expected = policy["Scenes"]
        if len(scenes) != expected:
            errors.append(
                f"selected_execution_scenes has {len(scenes)} entries, "
                f"expected {expected}"
            )

    for list_name in (
        "selected_execution_real_submit_scenes",
        "selected_execution_preview_error_scenes",
        "selected_execution_preview_overflow_scenes",
    ):
        values = aggregate.get(list_name)
        if not isinstance(values, list):
            errors.append(f"summary aggregate missing {list_name} list")
        elif values:
            errors.append(f"{list_name} must remain empty")
    return errors


def validate_roles(
    aggregate: dict[str, Any],
    policy: dict[str, int],
) -> list[str]:
    errors: list[str] = []
    role_counts = aggregate.get("selected_execution_selected_role_counts")
    if not isinstance(role_counts, dict):
        return [
            "summary aggregate missing selected_execution_selected_role_counts object"
        ]

    for role in EXPECTED_ROLES:
        actual = int(role_counts.get(role, 0) or 0)
        expected = policy[role]
        if actual != expected:
            errors.append(
                f"{role} selected_execution_selected_role_count={actual} "
                f"differs from policy {expected}"
            )
        if role in BASELINE_ROLES and actual != 0:
            errors.append(f"{role} must not be selected for execution")

    unexpected = sorted(set(role_counts) - set(EXPECTED_ROLES))
    if unexpected:
        errors.append(
            "unexpected selected execution role(s): " + ", ".join(unexpected)
        )
    return errors


def validate_reasons(
    aggregate: dict[str, Any],
    policy: dict[str, int],
) -> list[str]:
    errors: list[str] = []
    reasons = aggregate.get("selected_execution_primary_reason_counts")
    if not isinstance(reasons, dict):
        return [
            "summary aggregate missing selected_execution_primary_reason_counts object"
        ]

    for reason, expected in policy.items():
        actual = int(reasons.get(reason, 0) or 0)
        if actual != expected:
            errors.append(
                f"selected execution reason {reason}={actual} "
                f"differs from policy {expected}"
            )
    unexpected = sorted(set(reasons) - set(policy))
    if unexpected:
        errors.append(
            "unexpected selected execution reason(s): " + ", ".join(unexpected)
        )
    return errors


def derived_workspace_budget(aggregate: dict[str, Any]) -> tuple[dict[str, int], list[str]]:
    totals = aggregate.get("selected_execution_workspace_budget_stat_totals")
    if not isinstance(totals, dict):
        return {}, [
            "summary aggregate missing "
            "selected_execution_workspace_budget_stat_totals object"
        ]

    overflow_scenes = aggregate.get(
        "selected_execution_workspace_budget_overflow_scenes"
    )
    errors: list[str] = []
    if not isinstance(overflow_scenes, list):
        errors.append(
            "summary aggregate missing "
            "selected_execution_workspace_budget_overflow_scenes list"
        )
        overflow_scenes = []

    derived = {
        key: int(totals.get(key, 0) or 0)
        for key in set(WORKSPACE_METRICS.values()) | set(WORKSPACE_OVERFLOW_FIELDS)
        if key != "selected_workspace_overflow_scene_count"
    }
    derived["selected_workspace_overflow_scene_count"] = len(overflow_scenes)
    return derived, errors


def compare_workspace_metric(
    *,
    metric: str,
    actual: int,
    expected: int,
) -> str | None:
    field = WORKSPACE_METRICS[metric]
    if metric in WORKSPACE_EXACT_METRICS:
        if actual != expected:
            return (
                f"selected workspace {field}={actual} "
                f"differs from policy {expected}"
            )
    elif metric in WORKSPACE_CEILING_METRICS:
        if actual > expected:
            return (
                f"selected workspace {field}={actual} "
                f"above policy ceiling {expected}"
            )
    else:
        raise AssertionError(f"unclassified selected workspace metric {metric}")
    return None


def validate_workspace_budget(
    aggregate: dict[str, Any],
    policy: dict[str, int],
) -> list[str]:
    derived, errors = derived_workspace_budget(aggregate)
    if not derived:
        return errors

    for metric, field in WORKSPACE_METRICS.items():
        actual, error = require_int(
            derived, field, "selected workspace budget"
        )
        if error:
            errors.append(error)
            continue
        comparison = compare_workspace_metric(
            metric=metric,
            actual=actual,
            expected=policy[metric],
        )
        if comparison:
            errors.append(comparison)

    overflow_scenes = aggregate.get(
        "selected_execution_workspace_budget_overflow_scenes"
    )
    if isinstance(overflow_scenes, list) and overflow_scenes:
        errors.append(
            "selected_execution_workspace_budget_overflow_scenes "
            "must remain empty"
        )

    for field in WORKSPACE_OVERFLOW_FIELDS:
        actual, error = require_int(
            derived, field, "selected workspace budget"
        )
        if error:
            errors.append(error)
        elif actual != 0:
            errors.append(
                f"selected workspace {field}={actual} differs from policy 0"
            )
    return errors


def derived_handoff_freeze(aggregate: dict[str, Any]) -> tuple[dict[str, int], list[str]]:
    errors: list[str] = []
    derived, selected_errors = derived_selected_execution(aggregate)
    errors.extend(selected_errors)
    if not derived:
        return {}, errors

    role_counts = aggregate.get("selected_execution_selected_role_counts")
    if not isinstance(role_counts, dict):
        errors.append(
            "summary aggregate missing selected_execution_selected_role_counts object"
        )
        role_counts = {}

    workspace_derived, workspace_errors = derived_workspace_budget(aggregate)
    errors.extend(workspace_errors)

    freeze = {
        "selected_execution_scene_count":
            int(derived.get("selected_execution_scene_count", 0) or 0),
        "baseline_role_selected_count": sum(
            int(role_counts.get(role, 0) or 0) for role in BASELINE_ROLES
        ),
        "candidate_role_selected_count": sum(
            int(role_counts.get(role, 0) or 0) for role in CANDIDATE_ROLES
        ),
        "selected_real_submit_count":
            int(derived.get("selected_real_submit_count", 0) or 0),
        "selected_preview_error_count":
            int(derived.get("selected_preview_error_count", 0) or 0),
        "selected_preview_overflow_count":
            int(derived.get("selected_preview_overflow_count", 0) or 0),
        "selected_workspace_overflow_scene_count":
            int(workspace_derived.get("selected_workspace_overflow_scene_count", 0)
                or 0),
    }
    return freeze, errors


def validate_handoff_freeze(
    aggregate: dict[str, Any],
    policy: dict[str, int],
) -> list[str]:
    derived, errors = derived_handoff_freeze(aggregate)
    if not derived:
        return errors

    for metric, field in HANDOFF_METRICS.items():
        actual, error = require_int(derived, field, "future submit handoff")
        if error:
            errors.append(error)
            continue
        expected = policy[metric]
        if actual != expected:
            errors.append(
                f"future submit handoff {field}={actual} "
                f"differs from policy {expected}"
            )
    return errors


def validate_candidate_selection_consistency(aggregate: dict[str, Any]) -> list[str]:
    errors: list[str] = []
    selection = aggregate.get("backend_candidate_selection")
    if not isinstance(selection, dict):
        return ["summary aggregate missing backend_candidate_selection object"]

    status_counts = aggregate.get("selected_execution_status_counts")
    role_counts = aggregate.get("selected_execution_selected_role_counts")
    reason_counts = aggregate.get("selected_execution_primary_reason_counts")
    stat_totals = aggregate.get("selected_execution_stat_totals")
    if not isinstance(status_counts, dict):
        status_counts = {}
    if not isinstance(role_counts, dict):
        role_counts = {}
    if not isinstance(reason_counts, dict):
        reason_counts = {}
    if not isinstance(stat_totals, dict):
        stat_totals = {}

    pairs = (
        # 中文：selected_execution_manifest 必须是 candidate_selection 的投影，
        # 不能悄悄使用另一套选择规则。
        # EN: selected_execution_manifest must be a projection of
        # backend_candidate_selection, not a second independent selection policy.
        (
            "scene_count",
            aggregate.get("selected_execution_scene_count"),
            selection.get("scene_count"),
        ),
        (
            "selected_scene_count",
            status_counts.get("selected", 0),
            selection.get("selected_scene_count"),
        ),
        (
            "blocked_scene_count",
            status_counts.get("blocked", 0),
            selection.get("blocked_scene_count"),
        ),
        (
            "no_candidate_scene_count",
            status_counts.get("no_candidate", 0),
            selection.get("no_candidate_scene_count"),
        ),
        (
            "selected_ready_abstract_list_count",
            stat_totals.get("ready_for_future_submit_count"),
            selection.get("selected_ready_abstract_list_count"),
        ),
        (
            "selected_real_submit_count",
            stat_totals.get("selected_real_submit_count"),
            selection.get("selected_real_submit_count"),
        ),
        (
            "selected_preview_error_count",
            stat_totals.get("selected_preview_error_count"),
            selection.get("selected_preview_error_count"),
        ),
        (
            "selected_preview_overflow_count",
            stat_totals.get("selected_preview_overflow_count"),
            selection.get("selected_preview_overflow_count"),
        ),
    )
    for label, left, right in pairs:
        if left != right:
            errors.append(
                f"selected execution {label}={left} does not match "
                f"backend_candidate_selection {right}"
            )

    selection_status = selection.get("status_counts")
    if isinstance(selection_status, dict):
        for status in STATUSES:
            left = int(status_counts.get(status, 0) or 0)
            right = int(selection_status.get(status, 0) or 0)
            if left != right:
                errors.append(
                    f"selected execution status {status}={left} does not "
                    f"match backend_candidate_selection {right}"
                )
    else:
        errors.append("backend_candidate_selection missing status_counts object")

    selection_roles = selection.get("selected_role_counts")
    if isinstance(selection_roles, dict):
        for role in CANDIDATE_ROLES:
            left = int(role_counts.get(role, 0) or 0)
            right = int(selection_roles.get(role, 0) or 0)
            if left != right:
                errors.append(
                    f"selected execution role {role}={left} does not match "
                    f"backend_candidate_selection {right}"
                )
    else:
        errors.append(
            "backend_candidate_selection missing selected_role_counts object"
        )

    selection_reasons = selection.get("primary_reason_counts")
    if isinstance(selection_reasons, dict):
        reason_keys = set(reason_counts) | set(selection_reasons)
        for reason in sorted(reason_keys):
            left = int(reason_counts.get(reason, 0) or 0)
            right = int(selection_reasons.get(reason, 0) or 0)
            if left != right:
                errors.append(
                    f"selected execution reason {reason}={left} does not "
                    f"match backend_candidate_selection {right}"
                )
    else:
        errors.append(
            "backend_candidate_selection missing primary_reason_counts object"
        )
    return errors


def validate_summary(summary: dict[str, Any], policy: dict[str, Any]) -> list[str]:
    try:
        aggregate = aggregate_from_summary(summary)
    except ValueError as exc:
        return [str(exc)]
    errors = validate_top_level(aggregate, policy["top_level"])
    errors.extend(validate_roles(aggregate, policy["roles"]))
    errors.extend(validate_reasons(aggregate, policy["reasons"]))
    errors.extend(validate_workspace_budget(aggregate, policy["workspace"]))
    errors.extend(validate_handoff_freeze(aggregate, policy["handoff"]))
    errors.extend(validate_candidate_selection_consistency(aggregate))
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
        default=Path("docs/FGFX_SELECTED_EXECUTION_MANIFEST.md"),
    )
    parser.add_argument(
        "--handoff-md",
        type=Path,
        default=None,
        help=(
            "optional future submit handoff freeze policy markdown; by "
            "default the freeze table is read from --policy-md"
        ),
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if the generated selected-execution summary violates policy",
    )
    return parser.parse_args()


def resolve_path(repo_root: Path, path: Path) -> Path:
    return path if path.is_absolute() else repo_root / path


def main() -> int:
    args = parse_args()
    repo_root = args.repo_root.resolve()
    summary_path = resolve_path(repo_root, args.summary_json)
    policy_path = resolve_path(repo_root, args.policy_md)
    handoff_path = (
        resolve_path(repo_root, args.handoff_md)
        if args.handoff_md is not None
        else None
    )

    try:
        summary = read_json(summary_path)
        policy = parse_policy(policy_path, handoff_path=handoff_path)
        aggregate = aggregate_from_summary(summary)
        errors = validate_summary(summary, policy)
    except (OSError, ValueError, json.JSONDecodeError) as exc:
        print(f"FGFX selected-execution drift check failed: {exc}", file=sys.stderr)
        return 1 if args.check else 0

    totals = aggregate.get("selected_execution_stat_totals", {})
    workspace = aggregate.get(
        "selected_execution_workspace_budget_stat_totals", {}
    )
    statuses = aggregate.get("selected_execution_status_counts", {})
    roles = aggregate.get("selected_execution_selected_role_counts", {})
    print(
        "FGFX selected-execution drift: "
        f"{aggregate.get('selected_execution_scene_count', 0)} scenes, "
        f"selected={statuses.get('selected', 0)} "
        f"blocked={statuses.get('blocked', 0)} "
        f"units={totals.get('execution_unit_count', 0)} "
        f"ready={totals.get('ready_for_future_submit_count', 0)}"
    )
    print(
        "  selected workspace: "
        f"items={workspace.get('item_count', 0)} "
        f"blocked={workspace.get('blocked_count', 0)} "
        f"skipped={workspace.get('skipped_count', 0)} "
        f"over_budget={workspace.get('over_budget_count', 0)}"
    )
    for role in EXPECTED_ROLES:
        print(f"  {role}: selected={roles.get(role, 0)}")

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
