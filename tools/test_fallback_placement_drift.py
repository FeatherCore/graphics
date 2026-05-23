#!/usr/bin/env python3
"""Unit checks for FGFX fallback-placement drift helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_fallback_placement_drift_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：placement fixture 只模拟 fallback placement summary，不分配 fallback surface。
# EN: The placement fixture simulates fallback-placement summaries only; it does
#     not allocate fallback surfaces.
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
    blitter_placement_ceiling: int = 1,
    blitter_barrier_ceiling: int = 0,
) -> str:
    return f"""# Test Fallback Placement

| Metric | Count |
| --- | ---: |
| Scenes with fallback-placement diagnostics | 1 |
| Placements | 0 |
| Non-fallback chains | 1 |
| Ordered direct | 0 |
| Independent prerender | 0 |
| Bridged prerender | 0 |
| Cache reuse candidate | 0 |
| Blocked | 0 |
| Bridgeable | 0 |
| Pre-renderable | 0 |
| Cacheable | 0 |
| Preserves island | 0 |
| Estimated temporary bytes | 0 |
| Synthetic composites | 0 |
| Role excluded | 0 |
| Not software fallback | 0 |
| Ordered dependency | 0 |
| Readback required | 0 |
| Missing fallback surface | 0 |
| Missing synthetic composite | 0 |
| Bridge target mismatch | 0 |
| Workspace capacity | 0 |
| Barrier required | 0 |
| Resource-contract blocker | 0 |
| Abstract-list not-ready | 0 |
| Source-plan overflow | 0 |
| Placement capacity overflow | 0 |
| Overflow scenes | 0 |

| Role | Placements ceiling | Ordered direct ceiling | Blocked ceiling | Bridgeable floor | Pre-renderable floor | Cacheable floor | Preserves-island floor | Barrier ceiling | Resource-contract ceiling | Abstract-list-not-ready ceiling | Readback ceiling | Placement overflow ceiling | Source overflow ceiling |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | {blitter_placement_ceiling} | 0 | 0 | {blitter_bridgeable_floor} | 1 | 0 | 1 | {blitter_barrier_ceiling} | 0 | 0 | 0 | 0 | 0 |
| `nemap` | 1 | 0 | 0 | 1 | 1 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_fallback_placement_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(blitter_bridgeable_floor=2))

    assert (
        policy["top_level"]["Scenes with fallback-placement diagnostics"]
        == 1
    )
    assert policy["top_level"]["Non-fallback chains"] == 1
    assert policy["roles"]["blitter2d"]["fallback_placement_bridgeable_count"] == 2
    assert policy["roles"]["trace"]["fallback_placement_count"] == 0


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_fallback_placement_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_bridgeable_regression() -> None:
    summary = sample_summary()
    policy = parse_policy_text(sample_policy_text(blitter_bridgeable_floor=2))

    errors = fgfx_fallback_placement_drift_check.validate_summary(
        summary, policy
    )
    assert (
        "blitter2d fallback_placement_bridgeable_count=1 "
        "below policy floor 2"
    ) in errors


def test_checker_rejects_soft_trace_placements() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["trace"]["fallback_placement_count"] = 1
    totals["trace"]["fallback_placement_blocked_count"] = 1

    errors = fgfx_fallback_placement_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "trace fallback_placement_count=1 differs from policy 0"
        in errors
    )
    assert "trace must not have fallback placement rows" in errors


def test_checker_rejects_blocker_ceiling() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["fallback_placement_barrier_required_count"] = 2
    totals["blitter2d"]["fallback_placement_count"] = 2

    errors = fgfx_fallback_placement_drift_check.validate_summary(
        summary,
        parse_policy_text(
            sample_policy_text(
                blitter_placement_ceiling=1,
                blitter_barrier_ceiling=1,
            )
        ),
    )
    assert (
        "blitter2d fallback_placement_barrier_required_count=2 "
        "above policy ceiling 1"
    ) in errors
    assert (
        "blitter2d fallback_placement_count=2 above policy ceiling 1"
        in errors
    )


def test_checker_rejects_overflow_scene() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["fallback_placement_overflow_count"] = 1

    errors = fgfx_fallback_placement_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "blitter2d fallback_placement_overflow_count=1 "
        "above policy ceiling 0"
    ) in errors

    scene_overflow = copy.deepcopy(sample_summary())
    scene_overflow["aggregate"]["fallback_placement_overflow_scenes"] = [
        "scene-a"
    ]
    errors = fgfx_fallback_placement_drift_check.validate_summary(
        scene_overflow, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level fallback_placement_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors


def test_checker_rejects_missing_schema() -> None:
    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["fallback_placement_stat_totals"]
    errors = fgfx_fallback_placement_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert errors == [
        "summary aggregate missing fallback_placement_stat_totals object"
    ]

    missing_role = copy.deepcopy(sample_summary())
    del missing_role["aggregate"]["backend_preview_role_totals"]["nemap"][
        "fallback_placement_count"
    ]
    errors = fgfx_fallback_placement_drift_check.validate_summary(
        missing_role, parse_policy_text(sample_policy_text())
    )
    assert "nemap missing fallback_placement_count" in errors


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_bridgeable_regression()
    test_checker_rejects_soft_trace_placements()
    test_checker_rejects_blocker_ceiling()
    test_checker_rejects_overflow_scene()
    test_checker_rejects_missing_schema()


if __name__ == "__main__":
    main()
