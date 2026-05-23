#!/usr/bin/env python3
"""Unit checks for FGFX cost-policy drift helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_cost_policy_drift_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：cost policy fixture 使用保守默认统计，accepted/blocked 仅是 advisory。
# EN: The cost-policy fixture uses conservative-default counts; accepted/blocked
#     values are advisory only.
def sample_summary() -> dict:
    scene = {"name": "diagnostic-smoke", "profile": "2d"}
    normalized = fgfx_golden.normalize_diagnostics(diag_samples.sample_diag())
    digest = fgfx_golden.diagnostics_sha256(normalized)
    scene_summary = fgfx_golden.diagnostics_summary(scene, normalized, digest)
    summary = {
        "version": 1,
        "format": "FGFX generated diagnostics summary",
        "strict": True,
        "scene_count": 1,
        "diagnostics_match": True,
        "aggregate": fgfx_golden.diagnostics_aggregate_summary([scene_summary]),
        "scenes": [scene_summary],
    }
    totals = summary["aggregate"]["cost_policy_stat_totals"]
    totals["barrier_required_count"] = 0
    totals["cost_barrier_cache_ownership_count"] = 0
    roles = summary["aggregate"]["backend_preview_role_totals"]
    roles["soft"]["cost_policy_barrier_required_count"] = 0
    roles["trace"]["cost_policy_barrier_required_count"] = 0
    return summary


def sample_policy_text(
    *,
    blitter_accepted_floor: int = 1,
    blitter_barrier_ceiling: int = 0,
) -> str:
    return f"""# Test Cost Policy

| Metric | Count |
| --- | ---: |
| Scenes with `cost_policy` | 1 |
| Decisions | 1 |
| Accepted | 0 |
| Blocked | 1 |
| Role excluded | 1 |
| Not native | 1 |
| Not submit candidate | 1 |
| Missing upload handle | 0 |
| Cost resource bind | 0 |
| Readback risk | 0 |
| Decision overflow | 0 |
| Readiness overflow | 0 |
| Requirement overflow | 0 |
| Chain overflow | 0 |
| Source-plan overflow | 0 |

| Role | Decisions | Accepted | Blocked | Role excluded | Not native | Not submit candidate | Missing upload handle | Barrier required | Fallback bridge required | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 1 | 0 | 1 | 1 | 1 | 1 | 0 | 0 | 0 | 0 |
| `trace` | 1 | 0 | 1 | 1 | 0 | 1 | 0 | 0 | 0 | 0 |
| `blitter2d` | 1 | {blitter_accepted_floor} | 0 | 0 | 0 | 0 | 0 | {blitter_barrier_ceiling} | 0 | 0 |
| `nemap` | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_cost_policy_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(blitter_accepted_floor=2))

    assert policy["top_level"]["Decisions"] == 1
    assert (
        policy["roles"]["blitter2d"]["cost_policy_accepted_count"]
        == 2
    )
    assert policy["roles"]["trace"]["cost_policy_decision_count"] == 1


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_cost_policy_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_candidate_accepted_regression() -> None:
    summary = sample_summary()
    policy = parse_policy_text(sample_policy_text(blitter_accepted_floor=2))

    errors = fgfx_cost_policy_drift_check.validate_summary(summary, policy)
    assert (
        "blitter2d cost_policy_accepted_count=1 below policy floor 2"
        in errors
    )


def test_checker_rejects_soft_trace_accepted() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["trace"]["cost_policy_accepted_count"] = 1

    errors = fgfx_cost_policy_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "trace cost_policy_accepted_count=1 differs from policy 0"
        in errors
    )
    assert "trace must not have cost-policy accepted decisions" in errors


def test_checker_rejects_blocker_ceiling() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["cost_policy_barrier_required_count"] = 2

    errors = fgfx_cost_policy_drift_check.validate_summary(
        summary,
        parse_policy_text(sample_policy_text(blitter_barrier_ceiling=1)),
    )
    assert (
        "blitter2d cost_policy_barrier_required_count=2 above policy ceiling 1"
        in errors
    )


def test_checker_rejects_overflow_and_missing_schema() -> None:
    summary = sample_summary()
    summary["aggregate"]["cost_policy_decision_overflow_scenes"] = ["scene-a"]
    errors = fgfx_cost_policy_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level cost_policy_decision_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors

    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["cost_policy_stat_totals"]
    errors = fgfx_cost_policy_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert errors == ["summary aggregate missing cost_policy_stat_totals object"]


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_candidate_accepted_regression()
    test_checker_rejects_soft_trace_accepted()
    test_checker_rejects_blocker_ceiling()
    test_checker_rejects_overflow_and_missing_schema()


if __name__ == "__main__":
    main()
