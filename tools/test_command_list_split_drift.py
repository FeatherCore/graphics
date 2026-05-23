#!/usr/bin/env python3
"""Unit checks for FGFX command-list split drift helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_command_list_split_drift_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：split drift 测试只检查 capacity split summary 的 floor/ceiling 语义。
# EN: Split drift tests only check floor/ceiling semantics for capacity-split
#     summaries.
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
    blitter_segment_ceiling: int = 1,
    blitter_blocked_ceiling: int = 0,
    blitter_split_ceiling: int = 0,
) -> str:
    return f"""# Test Command-List Splits

| Metric | Current |
| --- | ---: |
| Scenes with command-list split diagnostics | 1 |
| Segments | 0 |
| Ready | 0 |
| Blocked | 0 |
| Skipped | 0 |
| Ready for future submit | 0 |
| Capacity splits | 0 |
| Continuations | 0 |
| Rebind target | 0 |
| Rebind resources | 0 |
| Packet capacity splits | 0 |
| Command capacity splits | 0 |
| Barrier capacity splits | 0 |
| Bind capacity splits | 0 |
| Fallback bridge capacity splits | 0 |
| Byte capacity splits | 0 |
| Invalid policy | 0 |
| Source overflow | 0 |
| Segment capacity overflow | 0 |
| Overflow scenes | 0 |

| Role | Segments | Ready | Blocked | Skipped | Ready for future submit | Capacity splits | Continuations | Rebind target | Rebind resources | Packet capacity splits | Invalid policy | Source overflow | Segment capacity overflow | Segment overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 1 | 0 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | {blitter_segment_ceiling} | {blitter_ready_floor} | {blitter_blocked_ceiling} | 0 | {blitter_ready_floor} | {blitter_split_ceiling} | 0 | 0 | 0 | {blitter_split_ceiling} | 0 | 0 | 0 | 0 |
| `nemap` | 1 | 1 | 0 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_command_list_split_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(blitter_ready_floor=2))

    assert (
        policy["top_level"]["Scenes with command-list split diagnostics"]
        == 1
    )
    assert policy["top_level"]["Capacity splits"] == 0
    assert (
        policy["roles"]["blitter2d"]["command_list_split_ready_count"]
        == 2
    )
    assert (
        policy["roles"]["trace"]["command_list_split_skipped_count"]
        == 1
    )


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_command_list_split_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_candidate_ready_regression() -> None:
    errors = fgfx_command_list_split_drift_check.validate_summary(
        sample_summary(),
        parse_policy_text(sample_policy_text(blitter_ready_floor=2)),
    )
    assert (
        "blitter2d command_list_split_ready_count=1 "
        "below policy floor 2"
    ) in errors
    assert (
        "blitter2d command_list_split_ready_for_future_submit_count=1 "
        "below policy floor 2"
    ) in errors


def test_checker_rejects_soft_trace_ready() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["trace"]["command_list_split_ready_count"] = 1
    totals["trace"]["command_list_split_ready_for_future_submit_count"] = 1

    errors = fgfx_command_list_split_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "trace command_list_split_ready_count=1 differs from policy 0"
        in errors
    )
    assert "trace must not have ready split segments" in errors
    assert "trace must not have future-submit ready split segments" in errors


def test_checker_rejects_blocked_and_segment_ceiling() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["command_list_split_segment_count"] = 2
    totals["blitter2d"]["command_list_split_blocked_count"] = 1

    errors = fgfx_command_list_split_drift_check.validate_summary(
        summary,
        parse_policy_text(
            sample_policy_text(
                blitter_segment_ceiling=1,
                blitter_blocked_ceiling=0,
            )
        ),
    )
    assert (
        "blitter2d command_list_split_segment_count=2 "
        "above policy ceiling 1"
    ) in errors
    assert (
        "blitter2d command_list_split_blocked_count=1 "
        "above policy ceiling 0"
    ) in errors


def test_checker_rejects_split_pressure_and_overflow() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["command_list_split_split_count"] = 1
    totals["blitter2d"]["command_list_split_packet_capacity_count"] = 1
    totals["blitter2d"][
        "command_list_split_segment_capacity_overflow_count"
    ] = 1

    errors = fgfx_command_list_split_drift_check.validate_summary(
        summary,
        parse_policy_text(sample_policy_text(blitter_split_ceiling=0)),
    )
    assert (
        "blitter2d command_list_split_split_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d command_list_split_packet_capacity_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d command_list_split_segment_capacity_overflow_count=1 "
        "above policy ceiling 0"
    ) in errors

    scene_overflow = copy.deepcopy(sample_summary())
    scene_overflow["aggregate"]["command_list_split_overflow_scenes"] = [
        "scene-a"
    ]
    errors = fgfx_command_list_split_drift_check.validate_summary(
        scene_overflow, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level command_list_split_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors


def test_checker_rejects_missing_schema() -> None:
    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["command_list_split_stat_totals"]
    errors = fgfx_command_list_split_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert errors == [
        "summary aggregate missing command_list_split_stat_totals object"
    ]

    missing_role = copy.deepcopy(sample_summary())
    del missing_role["aggregate"]["backend_preview_role_totals"]["nemap"][
        "command_list_split_ready_count"
    ]
    errors = fgfx_command_list_split_drift_check.validate_summary(
        missing_role, parse_policy_text(sample_policy_text())
    )
    assert "nemap missing command_list_split_ready_count" in errors


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_candidate_ready_regression()
    test_checker_rejects_soft_trace_ready()
    test_checker_rejects_blocked_and_segment_ceiling()
    test_checker_rejects_split_pressure_and_overflow()
    test_checker_rejects_missing_schema()


if __name__ == "__main__":
    main()
