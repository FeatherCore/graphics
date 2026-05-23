#!/usr/bin/env python3
"""Unit checks for FGFX selected-execution drift helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_golden  # noqa: E402
import fgfx_selected_execution_drift_check  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：selected execution 是最终 advisory handoff，测试必须和 candidate selection 对齐。
# EN: Selected execution is the final advisory handoff, so tests must keep it
#     consistent with candidate selection.
def sample_summary() -> dict:
    scene = {"name": "diagnostic-smoke", "profile": "2d"}
    normalized = fgfx_golden.normalize_diagnostics(diag_samples.sample_diag())
    digest = fgfx_golden.diagnostics_sha256(normalized)
    scene_summary = fgfx_golden.diagnostics_summary(scene, normalized, digest)
    return {
        "version": 1,
        "format": "FGFX generated diagnostics summary",
        "strict": True,
        "scene_count": 1,
        "diagnostics_match": True,
        "aggregate": fgfx_golden.diagnostics_aggregate_summary([scene_summary]),
        "scenes": [scene_summary],
    }


def sample_policy_text(
    *,
    selected_scenes: int = 1,
    nemap_selected: int = 1,
    ready_floor: int = 1,
    execution_unit_floor: int = 1,
    accepted_floor: int = 1,
    blocked_ceiling: int = 0,
    packet_ceiling: int = 2,
    byte_ceiling: int = 32,
    source_blocked_ceiling: int = 0,
    workspace_rows: int = 1,
    workspace_fit: int = 1,
    workspace_blocked_ceiling: int = 0,
    workspace_skipped_ceiling: int = 0,
    workspace_over_budget: int = 0,
    workspace_bridgeable: int = 1,
    workspace_pre_renderable: int = 1,
    workspace_cacheable: int = 0,
    workspace_preserves_island: int = 1,
    workspace_temporary_bytes_ceiling: int = 256,
    workspace_synthetic_composite_ceiling: int = 1,
    workspace_placement_blocked_ceiling: int = 0,
    workspace_temporary_over_budget: int = 0,
    workspace_composite_over_budget: int = 0,
    workspace_overflows: int = 0,
    handoff_baseline_selected: int = 0,
    handoff_candidate_selected: int = 1,
    handoff_real_submit: int = 0,
    handoff_preview_error: int = 0,
    handoff_preview_overflow: int = 0,
    handoff_workspace_overflow: int = 0,
) -> str:
    return f"""# Test Selected Execution

| Metric | Count |
| --- | ---: |
| Scenes | 1 |
| Selected scenes | {selected_scenes} |
| Blocked scenes | 0 |
| No-candidate scenes | 0 |
| Execution units | {execution_unit_floor} |
| Accepted execution units | {accepted_floor} |
| Blocked execution units | {blocked_ceiling} |
| Skipped execution units | 0 |
| Ready for future submit units | {ready_floor} |
| Estimated packet count | {packet_ceiling} |
| Estimated packet bytes | {byte_ceiling} |
| Fallback placement rows | 1 |
| Source-blocked unit blockers | {source_blocked_ceiling} |
| Selected real-submit entries | 0 |
| Selected preview errors | 0 |
| Selected preview overflows | 0 |

| Role | Selected scenes |
| --- | ---: |
| `soft` | 0 |
| `trace` | 0 |
| `blitter2d` | 0 |
| `nemap` | {nemap_selected} |

| Reason | Count |
| --- | ---: |
| `ready_abstract_list` | 1 |
| `no_ready_abstract_list` | 0 |

| Metric | Count |
| --- | ---: |
| Workspace budget rows | {workspace_rows} |
| Fit rows | {workspace_fit} |
| Blocked rows | {workspace_blocked_ceiling} |
| Skipped rows | {workspace_skipped_ceiling} |
| Over-budget rows | {workspace_over_budget} |
| Bridgeable rows | {workspace_bridgeable} |
| Pre-renderable rows | {workspace_pre_renderable} |
| Cacheable rows | {workspace_cacheable} |
| Preserves-island rows | {workspace_preserves_island} |
| Temporary bytes | {workspace_temporary_bytes_ceiling} |
| Synthetic composites | {workspace_synthetic_composite_ceiling} |
| Placement-blocked rows | {workspace_placement_blocked_ceiling} |
| Temporary bytes over budget | {workspace_temporary_over_budget} |
| Synthetic composites over budget | {workspace_composite_over_budget} |
| Selected workspace overflows | {workspace_overflows} |

Future submit handoff freeze baseline:

| Metric | Count |
| --- | ---: |
| Scenes | 1 |
| Baseline role selected scenes | {handoff_baseline_selected} |
| Candidate role selected scenes | {handoff_candidate_selected} |
| Selected real-submit entries | {handoff_real_submit} |
| Selected preview errors | {handoff_preview_error} |
| Selected preview overflows | {handoff_preview_overflow} |
| Selected workspace overflows | {handoff_workspace_overflow} |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_selected_execution_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(ready_floor=2))

    assert policy["top_level"]["Scenes"] == 1
    assert policy["top_level"]["Ready for future submit units"] == 2
    assert policy["roles"]["nemap"] == 1
    assert policy["reasons"]["ready_abstract_list"] == 1
    assert policy["workspace"]["Workspace budget rows"] == 1
    assert policy["workspace"]["Temporary bytes"] == 256
    assert policy["handoff"]["Candidate role selected scenes"] == 1
    assert policy["handoff"]["Selected real-submit entries"] == 0


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_selected_execution_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_selected_count_regression() -> None:
    summary = sample_summary()
    summary["aggregate"]["selected_execution_status_counts"]["selected"] = 0

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level selected_scene_count=0 differs from policy 1"
        in errors
    )
    assert (
        "selected execution selected_scene_count=0 does not match "
        "backend_candidate_selection 1"
    ) in errors


def test_checker_rejects_selected_role_regression() -> None:
    summary = sample_summary()
    roles = summary["aggregate"]["selected_execution_selected_role_counts"]
    roles["nemap"] = 0
    roles["blitter2d"] = 1

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "blitter2d selected_execution_selected_role_count=1 "
        "differs from policy 0"
    ) in errors
    assert (
        "nemap selected_execution_selected_role_count=0 differs from policy 1"
        in errors
    )


def test_checker_rejects_soft_trace_selection() -> None:
    summary = sample_summary()
    roles = summary["aggregate"]["selected_execution_selected_role_counts"]
    roles["trace"] = 1

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "trace selected_execution_selected_role_count=1 "
        "differs from policy 0"
    ) in errors
    assert "trace must not be selected for execution" in errors
    assert (
        "future submit handoff baseline_role_selected_count=1 "
        "differs from policy 0"
    ) in errors
    assert (
        "future submit handoff candidate_role_selected_count=1 "
        "differs from policy 1"
    ) not in errors


def test_checker_rejects_ready_unit_regression() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["selected_execution_stat_totals"]
    totals["execution_unit_count"] = 0
    totals["accepted_count"] = 0
    totals["ready_for_future_submit_count"] = 0

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level execution_unit_count=0 below policy floor 1"
        in errors
    )
    assert "top-level accepted_count=0 below policy floor 1" in errors
    assert (
        "top-level ready_for_future_submit_count=0 below policy floor 1"
        in errors
    )


def test_checker_rejects_blocker_packet_pressure() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["selected_execution_stat_totals"]
    totals["blocked_count"] = 1
    totals["estimated_packet_count"] = 3
    summary["aggregate"]["selected_execution_unit_blocker_totals"][
        "source_blocked"
    ] = 1

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary,
        parse_policy_text(
            sample_policy_text(
                blocked_ceiling=0,
                packet_ceiling=2,
                source_blocked_ceiling=0,
            )
        ),
    )
    assert "top-level blocked_count=1 above policy ceiling 0" in errors
    assert (
        "top-level estimated_packet_count=3 above policy ceiling 2"
        in errors
    )
    assert "top-level source_blocked_count=1 above policy ceiling 0" in errors


def test_checker_rejects_real_submit_error_overflow() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["selected_execution_stat_totals"]
    totals["selected_real_submit_count"] = 1
    totals["selected_preview_error_count"] = 1
    totals["selected_preview_overflow_count"] = 1
    summary["aggregate"]["selected_execution_real_submit_scenes"] = ["scene-a"]
    summary["aggregate"]["selected_execution_preview_error_scenes"] = ["scene-a"]
    summary["aggregate"]["selected_execution_preview_overflow_scenes"] = [
        "scene-a"
    ]

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level selected_real_submit_count=1 differs from policy 0"
        in errors
    )
    assert (
        "top-level selected_preview_error_count=1 differs from policy 0"
        in errors
    )
    assert (
        "top-level selected_preview_overflow_count=1 differs from policy 0"
        in errors
    )
    assert (
        "future submit handoff selected_real_submit_count=1 "
        "differs from policy 0"
    ) in errors
    assert (
        "future submit handoff selected_preview_error_count=1 "
        "differs from policy 0"
    ) in errors
    assert (
        "future submit handoff selected_preview_overflow_count=1 "
        "differs from policy 0"
    ) in errors
    assert "selected_execution_real_submit_scenes must remain empty" in errors


def test_checker_rejects_missing_handoff_policy() -> None:
    text = sample_policy_text().split(
        "Future submit handoff freeze baseline:"
    )[0]
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        try:
            fgfx_selected_execution_drift_check.parse_policy(path)
        except ValueError as exc:
            assert "missing future submit handoff freeze drift table" in str(exc)
        else:
            raise AssertionError("expected missing handoff policy failure")


def test_checker_rejects_handoff_candidate_regression() -> None:
    summary = sample_summary()
    roles = summary["aggregate"]["selected_execution_selected_role_counts"]
    roles["nemap"] = 0

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "future submit handoff candidate_role_selected_count=0 "
        "differs from policy 1"
    ) in errors


def test_checker_rejects_candidate_selection_mismatch() -> None:
    summary = sample_summary()
    selection = summary["aggregate"]["backend_candidate_selection"]
    selection["selected_scene_count"] = 0
    selection["status_counts"]["selected"] = 0
    selection["selected_role_counts"]["nemap"] = 0
    selection["primary_reason_counts"]["ready_abstract_list"] = 0

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "selected execution selected_scene_count=1 does not match "
        "backend_candidate_selection 0"
    ) in errors
    assert (
        "selected execution role nemap=1 does not match "
        "backend_candidate_selection 0"
    ) in errors
    assert (
        "selected execution reason ready_abstract_list=1 does not match "
        "backend_candidate_selection 0"
    ) in errors


def test_checker_rejects_workspace_schema_gap() -> None:
    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["selected_execution_workspace_budget_stat_totals"]

    errors = fgfx_selected_execution_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert (
        "summary aggregate missing "
        "selected_execution_workspace_budget_stat_totals object"
    ) in errors


def test_checker_rejects_workspace_item_and_pressure_drift() -> None:
    summary = sample_summary()
    totals = summary["aggregate"][
        "selected_execution_workspace_budget_stat_totals"
    ]
    totals["blocked_count"] = 1
    totals["skipped_count"] = 1
    totals["placement_blocked_count"] = 1

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary,
        parse_policy_text(
            sample_policy_text(
                workspace_rows=0,
                workspace_blocked_ceiling=0,
                workspace_skipped_ceiling=0,
                workspace_placement_blocked_ceiling=0,
            )
        ),
    )
    assert (
        "selected workspace item_count=1 differs from policy 0"
        in errors
    )
    assert (
        "selected workspace blocked_count=1 above policy ceiling 0"
        in errors
    )
    assert (
        "selected workspace skipped_count=1 above policy ceiling 0"
        in errors
    )
    assert (
        "selected workspace placement_blocked_count=1 "
        "above policy ceiling 0"
    ) in errors


def test_checker_rejects_workspace_over_budget_and_capacity_pressure() -> None:
    summary = sample_summary()
    totals = summary["aggregate"][
        "selected_execution_workspace_budget_stat_totals"
    ]
    totals["over_budget_count"] = 1
    totals["estimated_temporary_bytes"] = 300
    totals["synthetic_composite_count"] = 2
    totals["temporary_bytes_over_budget_count"] = 1
    totals["synthetic_composite_over_budget_count"] = 1

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary,
        parse_policy_text(
            sample_policy_text(
                workspace_temporary_bytes_ceiling=256,
                workspace_synthetic_composite_ceiling=1,
            )
        ),
    )
    assert (
        "selected workspace over_budget_count=1 differs from policy 0"
        in errors
    )
    assert (
        "selected workspace estimated_temporary_bytes=300 "
        "above policy ceiling 256"
    ) in errors
    assert (
        "selected workspace synthetic_composite_count=2 "
        "above policy ceiling 1"
    ) in errors
    assert (
        "selected workspace temporary_bytes_over_budget_count=1 "
        "differs from policy 0"
    ) in errors
    assert (
        "selected workspace synthetic_composite_over_budget_count=1 "
        "differs from policy 0"
    ) in errors


def test_checker_rejects_workspace_overflows() -> None:
    summary = sample_summary()
    totals = summary["aggregate"][
        "selected_execution_workspace_budget_stat_totals"
    ]
    totals["source_plan_overflow_count"] = 1
    totals["report_capacity_overflow_count"] = 1
    summary["aggregate"][
        "selected_execution_workspace_budget_overflow_scenes"
    ] = ["scene-a"]

    errors = fgfx_selected_execution_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "selected workspace selected_workspace_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors
    assert (
        "future submit handoff selected_workspace_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors
    assert (
        "selected_execution_workspace_budget_overflow_scenes "
        "must remain empty"
    ) in errors
    assert (
        "selected workspace source_plan_overflow_count=1 "
        "differs from policy 0"
    ) in errors
    assert (
        "selected workspace report_capacity_overflow_count=1 "
        "differs from policy 0"
    ) in errors


def test_checker_rejects_missing_schema() -> None:
    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["selected_execution_stat_totals"]
    errors = fgfx_selected_execution_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert (
        "summary aggregate missing selected_execution_stat_totals object"
        in errors
    )

    missing_selection = copy.deepcopy(sample_summary())
    del missing_selection["aggregate"]["backend_candidate_selection"]
    errors = fgfx_selected_execution_drift_check.validate_summary(
        missing_selection, parse_policy_text(sample_policy_text())
    )
    assert "summary aggregate missing backend_candidate_selection object" in errors


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_selected_count_regression()
    test_checker_rejects_selected_role_regression()
    test_checker_rejects_soft_trace_selection()
    test_checker_rejects_ready_unit_regression()
    test_checker_rejects_blocker_packet_pressure()
    test_checker_rejects_real_submit_error_overflow()
    test_checker_rejects_missing_handoff_policy()
    test_checker_rejects_handoff_candidate_regression()
    test_checker_rejects_candidate_selection_mismatch()
    test_checker_rejects_workspace_schema_gap()
    test_checker_rejects_workspace_item_and_pressure_drift()
    test_checker_rejects_workspace_over_budget_and_capacity_pressure()
    test_checker_rejects_workspace_overflows()
    test_checker_rejects_missing_schema()


if __name__ == "__main__":
    main()
