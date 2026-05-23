#!/usr/bin/env python3
"""Unit checks for FGFX abstract command-list drift helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_abstract_command_list_drift_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：fixture 使用最小 sample diag 生成 summary，只测试 drift 逻辑，不生成真实语料。
# EN: Fixtures derive a summary from the minimal sample diag to test drift logic
#     only, not to generate real corpus baselines.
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
    blitter_ready_floor: int = 1,
    blitter_packet_ceiling: int = 2,
    blitter_barrier_ceiling: int = 0,
) -> str:
    return f"""# Test Abstract Command Lists

| Metric | Current |
| --- | ---: |
| Scenes with abstract command-list diagnostics | 1 |
| Lists | 0 |
| Packets | 0 |
| Ready | 0 |
| Blocked | 0 |
| Skipped | 0 |
| Role excluded | 0 |
| Missing upload handle | 0 |
| Barrier required | 0 |
| Capability blocker | 0 |
| Resource-contract blocker | 0 |
| Readback risk | 0 |
| List capacity overflow | 0 |
| Packet capacity overflow | 0 |
| Overflow scenes | 0 |

| Role | Lists | Ready | Blocked | Skipped | Ready for future submit | Packets | Bind target | Bind resource | Barrier packets | Command packets | Missing upload | Barrier required | Capability blocker | Resource-contract blocker | Readback risk | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 1 | 0 | 0 | 1 | 0 | 2 | 1 | 0 | 0 | 1 | 0 | 1 | 0 | 1 | 0 | 0 |
| `blitter2d` | 1 | {blitter_ready_floor} | 0 | 0 | {blitter_ready_floor} | {blitter_packet_ceiling} | 1 | 0 | {blitter_barrier_ceiling} | 1 | 0 | {blitter_barrier_ceiling} | 0 | 0 | 0 | 0 |
| `nemap` | 1 | 1 | 0 | 0 | 1 | 2 | 1 | 0 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_abstract_command_list_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(blitter_ready_floor=2))

    assert (
        policy["top_level"]["Scenes with abstract command-list diagnostics"]
        == 1
    )
    assert policy["top_level"]["Packets"] == 0
    assert policy["roles"]["blitter2d"]["abstract_ready_count"] == 2
    assert policy["roles"]["trace"]["abstract_packet_count"] == 2


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_abstract_command_list_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_candidate_ready_regression() -> None:
    summary = sample_summary()
    policy = parse_policy_text(sample_policy_text(blitter_ready_floor=2))

    errors = fgfx_abstract_command_list_drift_check.validate_summary(
        summary, policy
    )
    assert (
        "blitter2d abstract_ready_count=1 below policy floor 2"
        in errors
    )
    assert (
        "blitter2d abstract_ready_for_future_submit_count=1 "
        "below policy floor 2"
    ) in errors


def test_checker_rejects_soft_trace_ready() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["trace"]["abstract_ready_count"] = 1
    totals["trace"]["abstract_ready_for_future_submit_count"] = 1

    errors = fgfx_abstract_command_list_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "trace abstract_ready_count=1 differs from policy 0"
        in errors
    )
    assert "trace must not have abstract ready lists" in errors
    assert "trace must not have abstract future-submit ready lists" in errors


def test_checker_rejects_blocker_ceiling() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["abstract_barrier_required_count"] = 2
    totals["blitter2d"]["abstract_barrier_count"] = 2

    errors = fgfx_abstract_command_list_drift_check.validate_summary(
        summary,
        parse_policy_text(sample_policy_text(blitter_barrier_ceiling=1)),
    )
    assert (
        "blitter2d abstract_barrier_required_count=2 "
        "above policy ceiling 1"
    ) in errors
    assert (
        "blitter2d abstract_barrier_count=2 above policy ceiling 1"
        in errors
    )


def test_checker_rejects_packet_ceiling_and_overflow() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["abstract_packet_count"] = 3
    totals["blitter2d"]["abstract_packet_overflow_count"] = 1

    errors = fgfx_abstract_command_list_drift_check.validate_summary(
        summary,
        parse_policy_text(sample_policy_text(blitter_packet_ceiling=2)),
    )
    assert (
        "blitter2d abstract_packet_count=3 above policy ceiling 2"
        in errors
    )
    assert (
        "blitter2d abstract_overflow_count=1 above policy ceiling 0"
        in errors
    )

    scene_overflow = copy.deepcopy(sample_summary())
    scene_overflow["aggregate"]["abstract_command_list_overflow_scenes"] = [
        "scene-a"
    ]
    errors = fgfx_abstract_command_list_drift_check.validate_summary(
        scene_overflow, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level abstract_command_list_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors


def test_checker_rejects_missing_schema() -> None:
    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["abstract_command_list_stat_totals"]
    errors = fgfx_abstract_command_list_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert errors == [
        "summary aggregate missing abstract_command_list_stat_totals object"
    ]

    missing_role = copy.deepcopy(sample_summary())
    del missing_role["aggregate"]["backend_preview_role_totals"]["nemap"][
        "abstract_ready_count"
    ]
    errors = fgfx_abstract_command_list_drift_check.validate_summary(
        missing_role, parse_policy_text(sample_policy_text())
    )
    assert "nemap missing abstract_ready_count" in errors


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_candidate_ready_regression()
    test_checker_rejects_soft_trace_ready()
    test_checker_rejects_blocker_ceiling()
    test_checker_rejects_packet_ceiling_and_overflow()
    test_checker_rejects_missing_schema()


if __name__ == "__main__":
    main()
