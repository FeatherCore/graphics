#!/usr/bin/env python3
"""Unit checks for FGFX encode-adapter drift helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_encode_adapter_drift_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：adapter drift 测试锁住抽象 packet walker 结果，不涉及 SDK/register。
# EN: Adapter drift tests lock abstract packet-walker results, not SDK/register
#     behavior.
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
    blitter_accepted_floor: int = 1,
    blitter_item_ceiling: int = 1,
    blitter_blocked_ceiling: int = 0,
    blitter_packet_ceiling: int = 2,
    blitter_source_blocked_ceiling: int = 0,
) -> str:
    return f"""# Test Encode Adapter

| Metric | Count |
| --- | ---: |
| Scenes with encode-adapter diagnostics | 1 |
| Items | 0 |
| Accepted | 0 |
| Blocked | 0 |
| Skipped | 0 |
| Ready for future submit | 0 |
| Estimated packet count | 0 |
| Estimated packet bytes | 0 |
| Source blocked | 0 |
| Source skipped | 0 |
| Missing callback | 0 |
| Command-list unavailable | 0 |
| Adapter rejected | 0 |
| Unsupported packet | 0 |
| Source overflow | 0 |
| Report capacity overflow | 0 |
| Overflow scenes | 0 |

| Role | Items | Accepted | Blocked | Skipped | Ready for future submit | Estimated packets | Estimated bytes | Source blocked | Source skipped | Missing callback | Command-list unavailable | Adapter rejected | Unsupported packet | Source overflow | Report capacity overflow | Report overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 1 | 0 | 0 | 1 | 0 | 2 | 32 | 0 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | {blitter_item_ceiling} | {blitter_accepted_floor} | {blitter_blocked_ceiling} | 0 | {blitter_accepted_floor} | {blitter_packet_ceiling} | 32 | {blitter_source_blocked_ceiling} | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `nemap` | 1 | 1 | 0 | 0 | 1 | 2 | 32 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_encode_adapter_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(blitter_accepted_floor=2))

    assert policy["top_level"]["Scenes with encode-adapter diagnostics"] == 1
    assert policy["top_level"]["Estimated packet bytes"] == 0
    assert (
        policy["roles"]["blitter2d"]["encode_adapter_accepted_count"]
        == 2
    )
    assert policy["roles"]["trace"]["encode_adapter_skipped_count"] == 1


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_encode_adapter_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_candidate_accepted_regression() -> None:
    errors = fgfx_encode_adapter_drift_check.validate_summary(
        sample_summary(),
        parse_policy_text(sample_policy_text(blitter_accepted_floor=2)),
    )
    assert (
        "blitter2d encode_adapter_accepted_count=1 "
        "below policy floor 2"
    ) in errors
    assert (
        "blitter2d encode_adapter_ready_for_future_submit_count=1 "
        "below policy floor 2"
    ) in errors


def test_checker_rejects_soft_trace_accepted() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["trace"]["encode_adapter_accepted_count"] = 1
    totals["trace"]["encode_adapter_ready_for_future_submit_count"] = 1

    errors = fgfx_encode_adapter_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "trace encode_adapter_accepted_count=1 differs from policy 0"
        in errors
    )
    assert "trace must not have accepted encode-adapter rows" in errors
    assert (
        "trace must not have future-submit ready encode-adapter rows"
        in errors
    )


def test_checker_rejects_blocker_ceiling() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["encode_adapter_blocked_count"] = 1
    totals["blitter2d"]["encode_adapter_source_blocked_count"] = 1

    errors = fgfx_encode_adapter_drift_check.validate_summary(
        summary,
        parse_policy_text(
            sample_policy_text(
                blitter_blocked_ceiling=0,
                blitter_source_blocked_ceiling=0,
            )
        ),
    )
    assert (
        "blitter2d encode_adapter_blocked_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d encode_adapter_source_blocked_count=1 "
        "above policy ceiling 0"
    ) in errors


def test_checker_rejects_packet_ceiling_and_overflow() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["encode_adapter_estimated_packet_count"] = 3
    totals["blitter2d"]["encode_adapter_source_overflow_count"] = 1
    totals["blitter2d"]["encode_adapter_report_capacity_overflow_count"] = 1

    errors = fgfx_encode_adapter_drift_check.validate_summary(
        summary,
        parse_policy_text(sample_policy_text(blitter_packet_ceiling=2)),
    )
    assert (
        "blitter2d encode_adapter_estimated_packet_count=3 "
        "above policy ceiling 2"
    ) in errors
    assert (
        "blitter2d encode_adapter_source_overflow_count=1 "
        "above policy ceiling 0"
    ) in errors
    assert (
        "blitter2d encode_adapter_report_capacity_overflow_count=1 "
        "above policy ceiling 0"
    ) in errors

    scene_overflow = copy.deepcopy(sample_summary())
    scene_overflow["aggregate"]["encode_adapter_overflow_scenes"] = ["scene-a"]
    errors = fgfx_encode_adapter_drift_check.validate_summary(
        scene_overflow, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level encode_adapter_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors


def test_checker_rejects_missing_schema() -> None:
    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["encode_adapter_stat_totals"]
    errors = fgfx_encode_adapter_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert errors == [
        "summary aggregate missing encode_adapter_stat_totals object"
    ]

    missing_role = copy.deepcopy(sample_summary())
    del missing_role["aggregate"]["backend_preview_role_totals"]["nemap"][
        "encode_adapter_accepted_count"
    ]
    errors = fgfx_encode_adapter_drift_check.validate_summary(
        missing_role, parse_policy_text(sample_policy_text())
    )
    assert "nemap missing encode_adapter_accepted_count" in errors


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_candidate_accepted_regression()
    test_checker_rejects_soft_trace_accepted()
    test_checker_rejects_blocker_ceiling()
    test_checker_rejects_packet_ceiling_and_overflow()
    test_checker_rejects_missing_schema()


if __name__ == "__main__":
    main()
