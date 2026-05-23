#!/usr/bin/env python3
"""Unit checks for FGFX island-resource drift helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_golden  # noqa: E402
import fgfx_island_resource_contract_drift_check  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：island contract fixture 覆盖未来 submit 前置条件，不执行 upload/submit。
# EN: The island-contract fixture covers future submit preconditions; it does
#     not execute upload or submit work.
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
    blitter_contract_floor: int = 1,
    blitter_submit_floor: int = 1,
    blitter_requirement_ceiling: int = 1,
    blitter_upload_ceiling: int = 0,
    blitter_barrier_ceiling: int = 0,
    trace_contracts: int = 1,
    trace_requirements: int = 1,
    trace_submit: int = 1,
    trace_uploads: int = 0,
) -> str:
    return f"""# Test Island Resource Contract

| Metric | Count |
| --- | ---: |
| Scenes with island contract diagnostics | 1 |
| Graph island contract scenes | 0 |
| Top-level soft-oracle island contracts | 0 |
| Top-level copied island requirements | 0 |
| Top-level unassigned requirements | 0 |
| Top-level GPU-read resources | 0 |
| Top-level GPU-write targets | 0 |
| Top-level upload handles | 0 |
| Top-level barriers | 0 |
| Top-level fallback surfaces | 0 |
| Top-level synthetic composites | 0 |
| Top-level readback risks | 0 |
| Top-level submit-precondition-satisfied contracts | 0 |
| Top-level bridge-satisfied contracts | 0 |
| Top-level contract overflow scenes | 0 |
| Top-level requirement overflow scenes | 0 |
| Top-level chain overflow scenes | 0 |
| Top-level source-plan overflow scenes | 0 |
| Top-level fallback-bridge overflow scenes | 0 |

| Role | Contracts | Requirements | Submit preconditions | Upload handles | Barriers | Readback risks | Contract overflow | Requirement overflow | Real submit |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | {trace_contracts} | {trace_requirements} | {trace_submit} | {trace_uploads} | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | {blitter_contract_floor} | {blitter_requirement_ceiling} | {blitter_submit_floor} | {blitter_upload_ceiling} | {blitter_barrier_ceiling} | 0 | 0 | 0 | 0 |
| `nemap` | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_island_resource_contract_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(blitter_contract_floor=2))

    assert policy["top_level"]["Scenes with island contract diagnostics"] == 1
    assert policy["top_level"]["Top-level unassigned requirements"] == 0
    assert (
        policy["roles"]["blitter2d"]["island_resource_contract_count"]
        == 2
    )
    assert (
        policy["roles"]["trace"][
            "island_contract_submit_precondition_satisfied_count"
        ]
        == 1
    )


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_island_resource_contract_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_candidate_contract_regression() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]["blitter2d"]
    totals["island_resource_contract_count"] = 0
    totals["island_contract_submit_precondition_satisfied_count"] = 0

    errors = fgfx_island_resource_contract_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "blitter2d island_resource_contract_count=0 below policy floor 1"
        in errors
    )
    assert (
        "blitter2d island_contract_submit_precondition_satisfied_count=0 "
        "below policy floor 1"
    ) in errors


def test_checker_rejects_soft_real_submit_and_contract() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]["soft"]
    totals["island_resource_contract_count"] = 1
    totals["real_submit_count"] = 1

    errors = fgfx_island_resource_contract_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "soft island_resource_contract_count=1 differs from policy 0"
        in errors
    )
    assert "soft real_submit_count=1 differs from policy 0" in errors
    assert "soft must not report real submit" in errors


def test_checker_rejects_trace_baseline_drift() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]["trace"]
    totals["island_resource_contract_count"] = 0
    totals["island_contract_upload_handle_count"] = 1

    errors = fgfx_island_resource_contract_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "trace island_resource_contract_count=0 differs from policy 1"
        in errors
    )
    assert (
        "trace island_contract_upload_handle_count=1 differs from policy 0"
        in errors
    )


def test_checker_rejects_blocker_ceiling() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]["blitter2d"]
    totals["island_resource_requirement_count"] = 2
    totals["island_contract_upload_handle_count"] = 1
    totals["island_contract_barrier_count"] = 1
    totals["island_contract_readback_risk_count"] = 1

    errors = fgfx_island_resource_contract_drift_check.validate_summary(
        summary,
        parse_policy_text(
            sample_policy_text(
                blitter_requirement_ceiling=1,
                blitter_upload_ceiling=0,
                blitter_barrier_ceiling=0,
            )
        ),
    )
    assert (
        "blitter2d island_resource_requirement_count=2 "
        "above policy ceiling 1"
    ) in errors
    assert (
        "blitter2d island_contract_upload_handle_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d island_contract_barrier_count=1 above policy ceiling 0"
        in errors
    )
    assert (
        "blitter2d island_contract_readback_risk_count=1 "
        "above policy ceiling 0"
    ) in errors


def test_checker_rejects_overflow_scene() -> None:
    summary = sample_summary()
    summary["aggregate"]["island_resource_contract_overflow_scenes"] = [
        "scene-a"
    ]
    summary["aggregate"]["island_resource_contract_requirement_overflow_scenes"] = [
        "scene-a"
    ]
    totals = summary["aggregate"]["backend_preview_role_totals"]["blitter2d"]
    totals["island_contract_overflow_count"] = 1
    totals["island_contract_requirement_overflow_count"] = 1

    errors = fgfx_island_resource_contract_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert "island_resource_contract_overflow_scenes must remain empty" in errors
    assert (
        "top-level island_resource_contract_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors
    assert (
        "blitter2d island_contract_overflow_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d island_contract_requirement_overflow_count=1 "
        "above policy ceiling 0"
    ) in errors


def test_checker_rejects_missing_schema() -> None:
    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["island_resource_contract_stat_totals"]
    errors = fgfx_island_resource_contract_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert (
        "summary aggregate missing island_resource_contract_stat_totals object"
        in errors
    )

    missing_role = copy.deepcopy(sample_summary())
    del missing_role["aggregate"]["backend_preview_role_totals"]["nemap"][
        "island_resource_contract_count"
    ]
    errors = fgfx_island_resource_contract_drift_check.validate_summary(
        missing_role, parse_policy_text(sample_policy_text())
    )
    assert "nemap missing island_resource_contract_count" in errors


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_candidate_contract_regression()
    test_checker_rejects_soft_real_submit_and_contract()
    test_checker_rejects_trace_baseline_drift()
    test_checker_rejects_blocker_ceiling()
    test_checker_rejects_overflow_scene()
    test_checker_rejects_missing_schema()


if __name__ == "__main__":
    main()
