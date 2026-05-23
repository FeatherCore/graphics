#!/usr/bin/env python3
"""Unit checks for FGFX fallback-workspace-budget drift helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_fallback_workspace_budget_drift_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：workspace budget 测试关注临时资源压力，不触发真实 allocator/cache。
# EN: Workspace-budget tests focus on temporary-resource pressure, not real
#     allocator/cache behavior.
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
    blitter_bridgeable_floor: int = 1,
    blitter_item_ceiling: int = 1,
    blitter_blocked_ceiling: int = 0,
    blitter_temp_ceiling: int = 256,
    blitter_composite_ceiling: int = 1,
) -> str:
    return f"""# Test Fallback Workspace Budget

| Metric | Count |
| --- | ---: |
| Scenes with fallback-workspace-budget diagnostics | 1 |
| Items | 0 |
| Fit | 0 |
| Blocked | 0 |
| Skipped | 0 |
| Over budget | 0 |
| Bridgeable | 0 |
| Pre-renderable | 0 |
| Cacheable | 0 |
| Preserves island | 0 |
| Temporary bytes | 0 |
| Synthetic composites | 0 |
| Ordered direct | 0 |
| Not workspace candidate | 0 |
| Placement blocked | 0 |
| Temporary bytes over budget | 0 |
| Synthetic composites over budget | 0 |
| Report capacity overflow | 0 |
| Overflow scenes | 0 |

| Role | Items ceiling | Fit floor | Blocked ceiling | Skipped ceiling | Over-budget ceiling | Bridgeable floor | Pre-renderable floor | Cacheable floor | Preserves-island floor | Temporary-byte ceiling | Synthetic-composite ceiling | Placement-blocked ceiling | Temporary-over-budget ceiling | Composite-over-budget ceiling | Overflow ceiling |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | {blitter_item_ceiling} | 1 | {blitter_blocked_ceiling} | 0 | 0 | {blitter_bridgeable_floor} | 1 | 0 | 1 | {blitter_temp_ceiling} | {blitter_composite_ceiling} | 0 | 0 | 0 | 0 |
| `nemap` | 1 | 1 | 0 | 0 | 0 | 1 | 1 | 0 | 1 | 256 | 1 | 0 | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_fallback_workspace_budget_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(blitter_bridgeable_floor=2))

    assert (
        policy["top_level"][
            "Scenes with fallback-workspace-budget diagnostics"
        ]
        == 1
    )
    assert policy["top_level"]["Temporary bytes"] == 0
    assert (
        policy["roles"]["blitter2d"][
            "fallback_workspace_budget_bridgeable_count"
        ]
        == 2
    )
    assert policy["roles"]["trace"]["fallback_workspace_budget_item_count"] == 0


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_fallback_workspace_budget_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_bridgeable_regression() -> None:
    errors = fgfx_fallback_workspace_budget_drift_check.validate_summary(
        sample_summary(),
        parse_policy_text(sample_policy_text(blitter_bridgeable_floor=2)),
    )
    assert (
        "blitter2d fallback_workspace_budget_bridgeable_count=1 "
        "below policy floor 2"
    ) in errors


def test_checker_rejects_soft_trace_rows() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["trace"]["fallback_workspace_budget_item_count"] = 1
    totals["trace"]["fallback_workspace_budget_blocked_count"] = 1

    errors = fgfx_fallback_workspace_budget_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "trace fallback_workspace_budget_item_count=1 differs from policy 0"
        in errors
    )
    assert "trace must not have fallback workspace budget rows" in errors


def test_checker_rejects_ceiling_failures() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["fallback_workspace_budget_item_count"] = 2
    totals["blitter2d"]["fallback_workspace_budget_blocked_count"] = 1
    totals["blitter2d"]["fallback_workspace_budget_temporary_bytes"] = 300
    totals["blitter2d"][
        "fallback_workspace_budget_synthetic_composite_count"
    ] = 2

    errors = fgfx_fallback_workspace_budget_drift_check.validate_summary(
        summary,
        parse_policy_text(
            sample_policy_text(
                blitter_item_ceiling=1,
                blitter_blocked_ceiling=0,
                blitter_temp_ceiling=256,
                blitter_composite_ceiling=1,
            )
        ),
    )
    assert (
        "blitter2d fallback_workspace_budget_item_count=2 "
        "above policy ceiling 1"
    ) in errors
    assert (
        "blitter2d fallback_workspace_budget_blocked_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d fallback_workspace_budget_temporary_bytes=300 "
        "above policy ceiling 256"
    ) in errors
    assert (
        "blitter2d fallback_workspace_budget_synthetic_composite_count=2 "
        "above policy ceiling 1"
    ) in errors


def test_checker_rejects_over_budget_and_overflow() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["fallback_workspace_budget_over_budget_count"] = 1
    totals["blitter2d"][
        "fallback_workspace_budget_temporary_over_budget_count"
    ] = 1
    totals["blitter2d"][
        "fallback_workspace_budget_composite_over_budget_count"
    ] = 1
    totals["blitter2d"]["fallback_workspace_budget_report_overflow_count"] = 1

    errors = fgfx_fallback_workspace_budget_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "blitter2d fallback_workspace_budget_over_budget_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d fallback_workspace_budget_temporary_over_budget_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d fallback_workspace_budget_composite_over_budget_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d fallback_workspace_budget_report_overflow_count=1 "
        "above policy ceiling 0"
    ) in errors

    scene_overflow = copy.deepcopy(sample_summary())
    scene_overflow["aggregate"]["fallback_workspace_budget_overflow_scenes"] = [
        "scene-a"
    ]
    errors = fgfx_fallback_workspace_budget_drift_check.validate_summary(
        scene_overflow, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level fallback_workspace_budget_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors


def test_checker_rejects_missing_schema() -> None:
    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["fallback_workspace_budget_stat_totals"]
    errors = fgfx_fallback_workspace_budget_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert errors == [
        "summary aggregate missing "
        "fallback_workspace_budget_stat_totals object"
    ]

    missing_role = copy.deepcopy(sample_summary())
    del missing_role["aggregate"]["backend_preview_role_totals"]["nemap"][
        "fallback_workspace_budget_item_count"
    ]
    errors = fgfx_fallback_workspace_budget_drift_check.validate_summary(
        missing_role, parse_policy_text(sample_policy_text())
    )
    assert "nemap missing fallback_workspace_budget_item_count" in errors


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_bridgeable_regression()
    test_checker_rejects_soft_trace_rows()
    test_checker_rejects_ceiling_failures()
    test_checker_rejects_over_budget_and_overflow()
    test_checker_rejects_missing_schema()


if __name__ == "__main__":
    main()
