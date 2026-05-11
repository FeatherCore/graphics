#!/usr/bin/env python3
"""Unit checks for fgfx_golden diagnostics artifact helpers."""

from __future__ import annotations

import copy
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import fgfx_golden  # noqa: E402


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
                "pass_index": 0,
                "op_index": 0,
                "count": 1,
                "command_kind": 4,
                "bounds": {"x": 0, "y": 0, "w": 8, "h": 8},
                "pass_kind": 1,
                "outcome": 1,
                "fallback": 0,
                "barrier": 0,
                "backend_kind": 1,
                "cost": {"cpu_cycles": 12, "gpu_cycles": 0},
                "flags": 0,
            },
            {
                "kind": 2,
                "pass_index": 0,
                "op_index": 1,
                "count": 1,
                "command_kind": 5,
                "bounds": {"x": 1, "y": 1, "w": 6, "h": 6},
                "pass_kind": 1,
                "outcome": 1,
                "fallback": 0,
                "barrier": 0,
                "backend_kind": 1,
                "cost": {"cpu_cycles": 3, "gpu_cycles": 0},
                "flags": 8,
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
    assert summary["event_kind_counts"] == {"1": 1, "2": 1}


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


def main() -> None:
    test_normalize_ignores_implementation_only()
    test_validate_diagnostics_schema()
    test_diagnostics_summary_is_stable()
    test_diagnostic_diff_reports_paths()


if __name__ == "__main__":
    main()
