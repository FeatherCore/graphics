#!/usr/bin/env python3
"""Unit checks for FGFX capability-rule drift policy helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_capability_rule_drift_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：capability drift fixture 锁的是解释层统计，不改 planner/caps。
# EN: The capability drift fixture covers explanation-layer counts only; it
#     does not change planner or caps behavior.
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
    blitter_op_ceiling: int = 0,
) -> str:
    return f"""# Test Capability Rule Policy

| Metric | Count |
| --- | ---: |
| Scenes with capability rules | 1 |
| Capability rules | 1 |
| Native-supported rules | 1 |
| Soft-supported rules | 1 |
| State-command rules | 0 |
| No-blocker rules | 1 |
| Rule overflow scenes | 0 |
| Source-pass overflow scenes | 0 |

| Role | Rules | Native supported | Soft supported | `op_unsupported` | `state_not_encodable` | `resource_not_encodable` | `three_d_state_unsupported` | `material_unsupported` | `vertex_layout_unsupported` | Rule overflows |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 1 | {blitter_native_floor} | 1 | {blitter_op_ceiling} | 0 | 0 | 0 | 0 | 0 | 0 |
| `nemap` | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_capability_rule_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(blitter_native_floor=2))

    assert policy["top_level"]["Capability rules"] == 1
    assert (
        policy["roles"]["blitter2d"]["capability_native_supported_count"]
        == 2
    )
    assert policy["roles"]["trace"]["capability_rule_overflow_count"] == 0


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_capability_rule_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_native_supported_regression() -> None:
    summary = sample_summary()
    policy = parse_policy_text(sample_policy_text(blitter_native_floor=2))

    errors = fgfx_capability_rule_drift_check.validate_summary(summary, policy)
    assert (
        "blitter2d capability_native_supported_count=1 below policy floor 2"
        in errors
    )


def test_checker_rejects_soft_trace_blocker() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["trace"]["capability_op_unsupported_count"] = 1

    errors = fgfx_capability_rule_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert "trace capability_op_unsupported_count=1 must remain 0" in errors


def test_checker_rejects_candidate_blocker_ceiling() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["capability_op_unsupported_count"] = 2

    errors = fgfx_capability_rule_drift_check.validate_summary(
        summary,
        parse_policy_text(sample_policy_text(blitter_op_ceiling=1)),
    )
    assert (
        "blitter2d capability_op_unsupported_count=2 above policy ceiling 1"
        in errors
    )


def test_checker_rejects_overflow_and_missing_schema() -> None:
    summary = sample_summary()
    summary["aggregate"]["capability_rule_overflow_scenes"] = ["scene-a"]
    errors = fgfx_capability_rule_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level capability_rule_overflow_scene_count=1 differs from policy 0"
        in errors
    )

    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["capability_rule_stat_totals"]
    errors = fgfx_capability_rule_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert errors == [
        "summary aggregate missing capability_rule_stat_totals object"
    ]


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_native_supported_regression()
    test_checker_rejects_soft_trace_blocker()
    test_checker_rejects_candidate_blocker_ceiling()
    test_checker_rejects_overflow_and_missing_schema()


if __name__ == "__main__":
    main()
