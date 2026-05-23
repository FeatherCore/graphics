#!/usr/bin/env python3
"""Unit checks for FGFX dry-run encode drift helpers."""

from __future__ import annotations

import copy
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_dry_run_encode_drift_check  # noqa: E402
import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：dry-run fixture 不代表真实 command buffer，只验证 encoded/skipped 统计。
# EN: The dry-run fixture is not a real command buffer; it validates
#     encoded/skipped accounting.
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
    totals = summary["aggregate"]["dry_run_encode_stat_totals"]
    totals["barrier_required_count"] = 0
    totals["resource_requirement_blocker_count"] = 0
    roles = summary["aggregate"]["backend_preview_role_totals"]
    for role in ("soft", "trace"):
        roles[role]["dry_run_barrier_required_count"] = 0
    return summary


def sample_policy_text(
    *,
    blitter_encoded_floor: int = 1,
    blitter_barrier_ceiling: int = 0,
) -> str:
    return f"""# Test Dry-Run Encode

| Metric | Count |
| --- | ---: |
| Scenes with `dry_run_encode` | 1 |
| Items | 1 |
| Encoded | 0 |
| Blocked | 0 |
| Skipped | 1 |
| Role excluded | 1 |
| Not native | 1 |
| Cost-policy blocked | 1 |
| Missing upload handle | 0 |
| Resource requirement blocker | 0 |
| Readback risk | 0 |
| Estimated command count | 1 |
| Estimated command bytes | 16 |
| Overflow scenes | 0 |

| Role | Items | Encoded | Blocked | Skipped | Role excluded | Not native | Missing upload handle | Barrier required | Capability blocker | Readback risk | Overflow |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `soft` | 1 | 0 | 0 | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 |
| `trace` | 1 | 0 | 0 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 |
| `blitter2d` | 1 | {blitter_encoded_floor} | 0 | 0 | 0 | 0 | 0 | {blitter_barrier_ceiling} | 0 | 0 | 0 |
| `nemap` | 1 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
"""


def parse_policy_text(text: str) -> dict:
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "policy.md"
        path.write_text(text, encoding="utf-8")
        return fgfx_dry_run_encode_drift_check.parse_policy(path)


def test_policy_parse() -> None:
    policy = parse_policy_text(sample_policy_text(blitter_encoded_floor=2))

    assert policy["top_level"]["Items"] == 1
    assert policy["top_level"]["Estimated command bytes"] == 16
    assert policy["roles"]["blitter2d"]["dry_run_encoded_count"] == 2
    assert policy["roles"]["trace"]["dry_run_item_count"] == 1


def test_checker_accepts_valid_summary() -> None:
    errors = fgfx_dry_run_encode_drift_check.validate_summary(
        sample_summary(), parse_policy_text(sample_policy_text())
    )
    assert errors == []


def test_checker_rejects_candidate_encoded_regression() -> None:
    summary = sample_summary()
    policy = parse_policy_text(sample_policy_text(blitter_encoded_floor=2))

    errors = fgfx_dry_run_encode_drift_check.validate_summary(summary, policy)
    assert (
        "blitter2d dry_run_encoded_count=1 below policy floor 2"
        in errors
    )


def test_checker_rejects_soft_trace_encoded() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["trace"]["dry_run_encoded_count"] = 1

    errors = fgfx_dry_run_encode_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "trace dry_run_encoded_count=1 differs from policy 0"
        in errors
    )
    assert "trace must not have dry-run encoded candidates" in errors


def test_checker_rejects_blocker_ceiling() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["backend_preview_role_totals"]
    totals["blitter2d"]["dry_run_barrier_required_count"] = 2

    errors = fgfx_dry_run_encode_drift_check.validate_summary(
        summary,
        parse_policy_text(sample_policy_text(blitter_barrier_ceiling=1)),
    )
    assert (
        "blitter2d dry_run_barrier_required_count=2 above policy ceiling 1"
        in errors
    )


def test_checker_rejects_overflow_and_missing_schema() -> None:
    summary = sample_summary()
    summary["aggregate"]["dry_run_encode_overflow_scenes"] = ["scene-a"]
    errors = fgfx_dry_run_encode_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert (
        "top-level dry_run_encode_overflow_scene_count=1 "
        "differs from policy 0"
    ) in errors

    missing = copy.deepcopy(sample_summary())
    del missing["aggregate"]["dry_run_encode_stat_totals"]
    errors = fgfx_dry_run_encode_drift_check.validate_summary(
        missing, parse_policy_text(sample_policy_text())
    )
    assert errors == ["summary aggregate missing dry_run_encode_stat_totals object"]


def test_checker_requires_estimate_schema_but_not_estimate_exactness() -> None:
    summary = sample_summary()
    totals = summary["aggregate"]["dry_run_encode_stat_totals"]
    totals["estimated_command_count"] = 99
    errors = fgfx_dry_run_encode_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert errors == []

    del totals["estimated_command_count"]
    errors = fgfx_dry_run_encode_drift_check.validate_summary(
        summary, parse_policy_text(sample_policy_text())
    )
    assert "top-level dry-run encode missing integer field estimated_command_count" in errors


def main() -> None:
    test_policy_parse()
    test_checker_accepts_valid_summary()
    test_checker_rejects_candidate_encoded_regression()
    test_checker_rejects_soft_trace_encoded()
    test_checker_rejects_blocker_ceiling()
    test_checker_rejects_overflow_and_missing_schema()
    test_checker_requires_estimate_schema_but_not_estimate_exactness()


if __name__ == "__main__":
    main()
