#!/usr/bin/env python3
"""Unit checks for fgfx_golden diagnostics artifact helpers."""

from __future__ import annotations

import copy
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_golden  # noqa: E402


def sample_flags_decoded(flags: int, *, resource_kind: int = 0,
                         resource_kind_name: str = "none",
                         resource_anonymous: bool = False,
                         desired_access: int = 0,
                         completed_access: int = 0) -> dict:
    return {
        "raw": flags,
        "plan_dirty_overflow": False,
        "plan_tile_overflow": False,
        "plan_barrier_overflow": False,
        "plan_pass_overflow": False,
        "plan_fallback_surface_overflow": False,
        "plan_synthetic_composite_overflow": False,
        "pass_native": flags & 1 != 0,
        "pass_software": flags & 2 != 0,
        "pass_unsupported": flags & 4 != 0,
        "pass_ordered_direct_software": flags & 8 != 0,
        "pass_independent_prerender": flags & 16 != 0,
        "pass_layer_fallback": flags & 32 != 0,
        "fallback_cache_hint": flags & 0xff,
        "fallback_cache_key_stable": flags & 0x100 != 0,
        "resource_kind": resource_kind,
        "resource_kind_name": resource_kind_name,
        "resource_anonymous": resource_anonymous,
        "desired_access": desired_access,
        "completed_access": completed_access,
    }


def sample_diag(implementation: str = "clang") -> dict:
    return {
        "version": 1,
        "scene": "diagnostic-smoke",
        "profile": "2d",
        "target": {"width": 8, "height": 8, "format": "rgba8888"},
        "implementation": implementation,
        "plan": {
            "pass_count": 1,
            "backend_kind": 1,
            "cost": {"cpu_cycles": 12, "gpu_cycles": 0},
            "stats": {"native": 1, "software": 0},
            "graph_stats": {"barriers": 0, "hazards": 0},
        },
        "events": [
            {
                "kind": 1,
                "kind_name": "frame_end",
                "pass_index": 0,
                "op_index": 0,
                "count": 1,
                "command_kind": 4,
                "bounds": {"x": 0, "y": 0, "w": 8, "h": 8},
                "pass_kind": 1,
                "pass_kind_name": "software",
                "outcome": 1,
                "outcome_name": "decomposed_hardware",
                "fallback": 0,
                "fallback_name": "none",
                "barrier": 0,
                "barrier_name": "wait_gpu",
                "backend_kind": 1,
                "backend_kind_name": "native",
                "cost": {"cpu_cycles": 12, "gpu_cycles": 0},
                "flags": 0,
                "flags_decoded": sample_flags_decoded(0),
            },
            {
                "kind": 4,
                "kind_name": "pass_begin",
                "pass_index": 0,
                "op_index": 1,
                "count": 1,
                "command_kind": 5,
                "bounds": {"x": 1, "y": 1, "w": 6, "h": 6},
                "pass_kind": 1,
                "pass_kind_name": "software",
                "outcome": 1,
                "outcome_name": "decomposed_hardware",
                "fallback": 0,
                "fallback_name": "none",
                "barrier": 0,
                "barrier_name": "wait_gpu",
                "backend_kind": 1,
                "backend_kind_name": "native",
                "cost": {"cpu_cycles": 3, "gpu_cycles": 0},
                "flags": 8,
                "flags_decoded": sample_flags_decoded(8),
            },
        ],
    }


def assert_raises_value_error(fn) -> None:
    try:
        fn()
    except ValueError:
        return
    raise AssertionError("expected ValueError")


def test_normalize_ignores_implementation_only() -> None:
    clang = sample_diag("clang")
    rust = sample_diag("rust")
    assert fgfx_golden.normalize_diagnostics(clang) == (
        fgfx_golden.normalize_diagnostics(rust)
    )

    rust["plan"]["cost"]["cpu_cycles"] = 13
    assert fgfx_golden.normalize_diagnostics(clang) != (
        fgfx_golden.normalize_diagnostics(rust)
    )


def test_validate_diagnostics_schema() -> None:
    diag = sample_diag()
    fgfx_golden.validate_diagnostics(diag, "sample")

    missing_top = copy.deepcopy(diag)
    del missing_top["target"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_top, "missing-top")
    )

    missing_plan = copy.deepcopy(diag)
    del missing_plan["plan"]["stats"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_plan, "missing-plan")
    )

    missing_event = copy.deepcopy(diag)
    del missing_event["events"][0]["flags"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_event, "missing-event")
    )

    missing_decoded = copy.deepcopy(diag)
    del missing_decoded["events"][0]["flags_decoded"]
    assert_raises_value_error(
        lambda: fgfx_golden.validate_diagnostics(missing_decoded, "missing-decoded")
    )


def test_diagnostics_summary_is_stable() -> None:
    scene = {"name": "diagnostic-smoke", "profile": "2d"}
    normalized = fgfx_golden.normalize_diagnostics(sample_diag())
    digest = fgfx_golden.diagnostics_sha256(normalized)
    summary = fgfx_golden.diagnostics_summary(scene, normalized, digest)

    assert summary["name"] == "diagnostic-smoke"
    assert summary["target"]["width"] == 8
    assert summary["normalized_sha256"] == digest
    assert summary["plan"]["pass_count"] == 1
    assert summary["plan"]["stats"]["native"] == 1
    assert summary["plan"]["graph_stats"]["barriers"] == 0
    assert summary["event_count"] == 2
    assert summary["event_kind_counts"] == {"frame_end": 1, "pass_begin": 1}
    assert summary["flag_counts"] == {"pass_ordered_direct_software": 1}

    aggregate = fgfx_golden.diagnostics_aggregate_summary([summary])
    assert aggregate["profiles"] == {"2d": 1}
    assert aggregate["event_kind_totals"] == {"frame_end": 1, "pass_begin": 1}
    assert aggregate["flag_totals"] == {"pass_ordered_direct_software": 1}
    assert aggregate["max_event_count"] == 2
    assert aggregate["max_event_scene"] == "diagnostic-smoke"


def test_diagnostic_diff_reports_paths() -> None:
    clang = fgfx_golden.normalize_diagnostics(sample_diag())
    rust = copy.deepcopy(clang)
    rust["plan"]["cost"]["cpu_cycles"] = 99
    rust["events"][1]["flags"] = 16
    rust["events"].append(copy.deepcopy(rust["events"][0]))

    diffs = fgfx_golden.diff_diagnostics(clang, rust)
    paths = [diff["path"] for diff in diffs]
    assert "$.events[1].flags" in paths
    assert "$.events[2]" in paths
    assert "$.plan.cost.cpu_cycles" in paths
    event_flag_diff = next(
        diff for diff in diffs if diff["path"] == "$.events[1].flags"
    )
    assert event_flag_diff["mismatch"] == "value_mismatch"
    assert event_flag_diff["context"]["event_index"] == 1
    assert event_flag_diff["context"]["event_kind_name"] == "pass_begin"


def main() -> None:
    test_normalize_ignores_implementation_only()
    test_validate_diagnostics_schema()
    test_diagnostics_summary_is_stable()
    test_diagnostic_diff_reports_paths()


if __name__ == "__main__":
    main()
