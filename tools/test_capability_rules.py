#!/usr/bin/env python3
"""Unit checks for FGFX capability-rule diagnostics helpers."""

from __future__ import annotations

import copy
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_golden  # noqa: E402
import test_golden_diagnostics as diag_samples  # noqa: E402


# 中文：这些测试校验 capability_rules JSON schema/aggregate，不改变 caps 判定。
# EN: These tests validate capability_rules JSON schema/aggregates without
#     changing caps classification.
def assert_raises_value_error(fn) -> None:
    try:
        fn()
    except ValueError:
        return
    raise AssertionError("expected ValueError")


def scene_summary(diag: dict) -> dict:
    # 中文：summary 由 sample diag 派生，保持和 fgfx_golden 聚合逻辑同源。
    # EN: Summary data is derived from sample diagnostics so it shares the
    #     fgfx_golden aggregation path.
    normalized = fgfx_golden.normalize_diagnostics(diag)
    digest = fgfx_golden.diagnostics_sha256(normalized)
    return fgfx_golden.diagnostics_summary(
        {"name": normalized["scene"], "profile": normalized["profile"]},
        normalized,
        digest,
    )


def test_capability_rule_schema_is_required() -> None:
    diag = diag_samples.sample_diag()
    fgfx_golden.validate_diagnostics(diag, "capability-rules")

    missing_top = copy.deepcopy(diag)
    del missing_top["capability_rules"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_top, "missing-top")
    )

    missing_preview = copy.deepcopy(diag)
    del missing_preview["backend_previews"][2]["capability_rules"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(
            missing_preview, "missing-preview"
        )
    )

    bad_item = copy.deepcopy(diag)
    del bad_item["capability_rules"]["rules"][0]["planned_outcome_name"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(bad_item, "bad-item")
    )


def test_capability_rule_summary_and_aggregate() -> None:
    summary = scene_summary(diag_samples.sample_diag())

    assert summary["capability_rules"]["rule_count"] == 1
    assert summary["capability_rules"]["native_supported_count"] == 1
    assert summary["capability_rules"]["no_blocker_count"] == 1
    assert summary["backend_previews"][2]["capability_rule_count"] == 1

    aggregate = fgfx_golden.diagnostics_aggregate_summary([summary])
    assert aggregate["capability_rule_scene_count"] == 1
    assert aggregate["capability_rule_stat_totals"]["rule_count"] == 1
    assert aggregate["capability_rule_overflow_scenes"] == []
    assert (
        aggregate["backend_preview_role_totals"]["blitter2d"][
            "capability_native_supported_count"
        ]
        == 1
    )


def test_scorecard_includes_capability_blockers() -> None:
    diag = diag_samples.sample_diag()
    for preview in diag["backend_previews"]:
        if preview["role"] in ("blitter2d", "nemap"):
            preview["capability_rules"]["op_unsupported_count"] = 2
    summary = scene_summary(diag)
    aggregate = fgfx_golden.diagnostics_aggregate_summary([summary])
    rows = {
        row["role"]: row
        for row in aggregate["backend_candidate_scorecard"]["rows"]
    }

    blockers = rows["blitter2d"]["blockers"]
    assert blockers[0]["kind"] == "capability_op_unsupported"
    assert blockers[0]["count"] == 2
    assert rows["trace"]["blockers"] == []


def main() -> None:
    test_capability_rule_schema_is_required()
    test_capability_rule_summary_and_aggregate()
    test_scorecard_includes_capability_blockers()


if __name__ == "__main__":
    main()
