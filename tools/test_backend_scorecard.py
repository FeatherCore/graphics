#!/usr/bin/env python3
"""Unit checks for FGFX backend candidate scorecard helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_backend_scorecard_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：scorecard fixture 是合成 summary，用于验证 raw-gate 解析和硬门禁。
# EN: The scorecard fixture is synthetic summary data for raw-gate parsing and
#     hard-gate checks.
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
    blitter_native_floor: int = 1,
    nemap_barrier_ceiling: int = 1,
) -> str:
    return f"""# Test Scorecard Policy

| Role | Preview floor | Native island floor | Submit candidate floor | Software fallback ceiling | Barrier blocker ceiling | Upload requirement ceiling | Readback risk ceiling | Unsupported ceiling |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `blitter2d` | 1 | {blitter_native_floor} | 1 | 0 | 1 | 0 | 0 | 0 |
| `nemap` | 1 | 1 | 1 | 0 | {nemap_barrier_ceiling} | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_backend_scorecard_check.parse_policy(path)


def test_scorecard_summary_shape() -> None:
    summary = sample_summary()
    scorecard = summary["aggregate"]["backend_candidate_scorecard"]
    assert scorecard["policy"] == "raw_gates"
    assert scorecard["weighted"] is False
    assert scorecard["candidate_roles"] == ["blitter2d", "nemap"]
    assert scorecard["baseline_roles"] == ["soft", "trace"]
    assert "score" not in scorecard
    assert "rank" not in scorecard

    rows = fgfx_backend_scorecard_check.row_map(scorecard)
    assert rows["soft"]["inclusion_class"] == "software_oracle_baseline"
    assert rows["soft"]["included_in_hardware_candidate_score"] is False
    assert rows["trace"]["inclusion_class"] == "diagnostics_recorder_baseline"
    assert rows["trace"]["submit_candidate_count"] == 0
    assert rows["trace"]["blockers"] == []
    assert rows["blitter2d"]["inclusion_class"] == "hardware_candidate_scaffold"
    assert rows["blitter2d"]["candidate_submit_count"] == 1
    assert rows["blitter2d"]["capability_rule_count"] == 1
    assert rows["blitter2d"]["capability_native_supported_count"] == 1
    assert rows["blitter2d"]["cost_policy_accepted_count"] == 1
    assert rows["blitter2d"]["dry_run_encoded_count"] == 1
    assert rows["blitter2d"]["fallback_workspace_budget_item_count"] == 1
    assert rows["blitter2d"]["fallback_workspace_budget_fit_count"] == 1
    assert rows["blitter2d"]["fallback_workspace_budget_temporary_bytes"] == 256
    assert (
        rows["blitter2d"]["fallback_workspace_budget_synthetic_composite_count"]
        == 1
    )
    assert rows["blitter2d"]["blockers"][0]["kind"] == "needs_barrier"
    assert (
        rows["blitter2d"]["ratios"]["submit_candidates_per_1000_scenes"]
        == 1000
    )
    assert (
        rows["blitter2d"]["ratios"][
            "native_supported_per_1000_capability_rules"
        ]
        == 1000
    )
    assert rows["blitter2d"]["ratios"]["dry_run_encoded_per_1000_items"] == 1000


def test_scorecard_checker_accepts_valid_summary() -> None:
    summary = sample_summary()
    policy = parse_policy_text(sample_policy_text())
    assert fgfx_backend_scorecard_check.validate_summary(summary, policy) == []


def test_scorecard_checker_rejects_trace_submit_candidate() -> None:
    summary = sample_summary()
    scorecard = summary["aggregate"]["backend_candidate_scorecard"]
    rows = fgfx_backend_scorecard_check.row_map(scorecard)
    rows["trace"]["submit_candidate_count"] = 1
    scorecard["hard_gates"]["trace_submit_candidate_count"] = 1
    scorecard["hard_gates"]["passed"] = False

    errors = fgfx_backend_scorecard_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert "Trace must not report submit candidates" in errors
    assert "scorecard hard_gates.passed must be true" in errors


def test_scorecard_checker_reports_policy_drift() -> None:
    summary = sample_summary()
    policy = parse_policy_text(sample_policy_text(blitter_native_floor=2))
    errors = fgfx_backend_scorecard_check.validate_summary(summary, policy)
    assert (
        "blitter2d candidate_native_island_count=1 below policy floor 2"
        in errors
    )

    barrier_policy = parse_policy_text(sample_policy_text(nemap_barrier_ceiling=0))
    barrier_errors = fgfx_backend_scorecard_check.validate_summary(
        summary, barrier_policy
    )
    assert "nemap needs_barrier_count=1 above policy ceiling 0" in barrier_errors


def test_scorecard_checker_requires_scorecard() -> None:
    summary = copy.deepcopy(sample_summary())
    del summary["aggregate"]["backend_candidate_scorecard"]
    errors = fgfx_backend_scorecard_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert errors == ["summary aggregate missing backend_candidate_scorecard"]


def main() -> None:
    test_scorecard_summary_shape()
    test_scorecard_checker_accepts_valid_summary()
    test_scorecard_checker_rejects_trace_submit_candidate()
    test_scorecard_checker_reports_policy_drift()
    test_scorecard_checker_requires_scorecard()


if __name__ == "__main__":
    main()
