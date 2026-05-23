#!/usr/bin/env python3
"""Unit checks for FGFX backend candidate selection helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_backend_candidate_selection_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：selection 测试复用 sample diag，重点验证 tie-break/exclusion 规则。
# EN: Selection tests reuse the sample diag and focus on tie-break/exclusion
#     rules.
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
    nemap_selected_floor: int = 1,
    nemap_packet_ceiling: int = 2,
    selected_scenes: int = 1,
) -> str:
    return f"""# Test Backend Candidate Selection

| Metric | Count |
| --- | ---: |
| Scenes | 1 |
| Selected scenes | {selected_scenes} |
| Blocked scenes | 0 |
| No-candidate scenes | 0 |
| Selected ready abstract lists | 1 |
| Selected real-submit entries | 0 |
| Selected preview errors | 0 |
| Selected preview overflows | 0 |

| Role | Selected floor | Ready abstract-list floor | Dry-run encoded floor | Blocked ceiling | Packet ceiling | Real submit ceiling | Preview overflow ceiling |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `blitter2d` | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `nemap` | {nemap_selected_floor} | 1 | 1 | 0 | {nemap_packet_ceiling} | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_backend_candidate_selection_check.parse_policy(path)


def selection(summary: dict) -> dict:
    return summary["aggregate"]["backend_candidate_selection"]


def test_selection_shape_and_tie_break() -> None:
    summary = sample_summary()
    selected = selection(summary)

    assert selected["policy"] == "raw_metric_selection"
    assert selected["weighted"] is False
    assert selected["candidate_roles"] == ["blitter2d", "nemap"]
    assert selected["baseline_roles"] == ["soft", "trace"]
    assert selected["tie_break_order"] == ["nemap", "blitter2d"]
    assert selected["selected_scene_count"] == 1
    assert selected["blocked_scene_count"] == 0
    assert selected["no_candidate_scene_count"] == 0
    assert selected["selected_role_counts"] == {"blitter2d": 0, "nemap": 1}
    assert selected["selected_real_submit_count"] == 0
    assert selected["selected_preview_error_count"] == 0
    assert selected["selected_preview_overflow_count"] == 0

    row = selected["scene_rows"][0]
    assert row["status"] == "selected"
    assert row["selected_role"] == "nemap"
    assert row["primary_reason"] == "ready_abstract_list"
    assert row["has_ready_abstract_lists"] is True
    assert row["excluded_roles"] == ["soft", "trace"]
    assert [candidate["role"] for candidate in row["candidate_roles"]] == [
        "blitter2d",
        "nemap",
    ]
    assert row["selected_metrics"]["abstract_ready_for_future_submit_count"] == 1
    assert row["selected_metrics"]["dry_run_encoded_count"] == 1
    assert "score" not in selected
    assert "rank" not in selected


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_backend_candidate_selection_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_selected_role_regression() -> None:
    errors = fgfx_backend_candidate_selection_check.validate_summary(
        sample_summary(),
        parse_policy_text(sample_policy_text(nemap_selected_floor=2)),
    )
    assert (
        "nemap selection selected_count=1 below policy floor 2"
        in errors
    )


def test_checker_rejects_soft_trace_selection() -> None:
    summary = sample_summary()
    selected = selection(summary)
    row = selected["scene_rows"][0]
    row["selected_role"] = "trace"
    row["selected_metrics"]["real_submit_count"] = 0

    errors = fgfx_backend_candidate_selection_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert "selection scene row 0 selected_role must be a candidate" in errors


def test_checker_rejects_no_candidate_case() -> None:
    summary = sample_summary()
    selected = selection(summary)
    row = selected["scene_rows"][0]
    row["status"] = "no_candidate"
    row["selected_role"] = None
    row["selected_metrics"] = None
    selected["selected_scene_count"] = 0
    selected["no_candidate_scene_count"] = 1

    errors = fgfx_backend_candidate_selection_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert "selection selected_scene_count=0 differs from policy 1" in errors
    assert "nemap selection selected_count=0 below policy floor 1" in errors


def test_checker_rejects_error_overflow_and_packet_ceiling() -> None:
    summary = sample_summary()
    selected = selection(summary)
    metrics = selected["scene_rows"][0]["selected_metrics"]
    metrics["preview_overflow"] = True
    metrics["abstract_packet_count"] = 3
    selected["selected_preview_overflow_count"] = 1

    errors = fgfx_backend_candidate_selection_check.validate_summary(
        summary,
        parse_policy_text(sample_policy_text(nemap_packet_ceiling=2)),
    )
    assert "selection must not choose preview overflows" in errors
    assert "selection selected_preview_overflow_count=1 differs from policy 0" in errors
    assert (
        "nemap selection abstract_packet_count=3 above policy ceiling 2"
        in errors
    )


def test_checker_rejects_missing_schema() -> None:
    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["backend_candidate_selection"]
    errors = fgfx_backend_candidate_selection_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert errors == ["summary aggregate missing backend_candidate_selection"]

    missing_row = copy.deepcopy(sample_summary())
    del missing_row["aggregate"]["backend_candidate_selection"]["scene_rows"][0][
        "candidate_roles"
    ]
    errors = fgfx_backend_candidate_selection_check.validate_summary(
        missing_row, parse_policy_text(sample_policy_text())
    )
    assert "selection scene row 0 missing candidate_roles" in errors


def main() -> None:
    test_selection_shape_and_tie_break()
    test_checker_accepts_valid_summary()
    test_checker_rejects_selected_role_regression()
    test_checker_rejects_soft_trace_selection()
    test_checker_rejects_no_candidate_case()
    test_checker_rejects_error_overflow_and_packet_ceiling()
    test_checker_rejects_missing_schema()


if __name__ == "__main__":
    main()
