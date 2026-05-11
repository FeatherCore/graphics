#!/usr/bin/env python3
"""Update and verify FGFX committed golden images."""

from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
VECTOR_DIR = ROOT / "tests" / "vectors"
GOLDEN_DIR = ROOT / "tests" / "golden"
MANIFEST = GOLDEN_DIR / "manifest.json"
DEFAULT_CHECK_DIR = ROOT / "build" / "golden-check"
MAX_DIAGNOSTIC_DIFFS = 64
DIAGNOSTIC_REQUIRED_TOP_LEVEL = {
    "version": int,
    "scene": str,
    "profile": str,
    "target": dict,
    "implementation": str,
    "plan": dict,
    "events": list,
}
DIAGNOSTIC_REQUIRED_PLAN = {
    "pass_count": int,
    "backend_kind": int,
    "cost": dict,
    "stats": dict,
    "graph_stats": (dict, type(None)),
}
DIAGNOSTIC_REQUIRED_EVENT = {
    "kind": int,
    "kind_name": str,
    "pass_index": int,
    "op_index": int,
    "count": int,
    "command_kind": int,
    "bounds": dict,
    "pass_kind": int,
    "pass_kind_name": str,
    "outcome": int,
    "outcome_name": str,
    "fallback": int,
    "fallback_name": str,
    "barrier": int,
    "barrier_name": str,
    "backend_kind": int,
    "backend_kind_name": str,
    "cost": dict,
    "flags": int,
    "flags_decoded": dict,
}


def scene_file_name(name: str) -> str:
    keep = []
    for ch in f"{name}.ppm":
        if ch.isalnum() or ch in "-_.":
            keep.append(ch)
        else:
            keep.append("_")
    return "".join(keep)


def scene_diag_name(name: str) -> str:
    keep = []
    for ch in f"{name}.diag.json":
        if ch.isalnum() or ch in "-_.":
            keep.append(ch)
        else:
            keep.append("_")
    return "".join(keep)


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_scenes() -> list[dict]:
    scenes: list[dict] = []
    for path in sorted(VECTOR_DIR.rglob("*.json")):
        with path.open("r", encoding="utf-8") as f:
            vector = json.load(f)
        target = vector["target"]
        scenes.append(
            {
                "name": vector.get("name", path.stem),
                "profile": vector.get("profile", "unknown"),
                "width": int(target["width"]),
                "height": int(target["height"]),
                "ppm": scene_file_name(vector.get("name", path.stem)),
            }
        )
    return scenes


def load_manifest() -> dict:
    if not MANIFEST.exists():
        raise SystemExit(f"missing golden manifest: {MANIFEST}")
    with MANIFEST.open("r", encoding="utf-8") as f:
        return json.load(f)


def run_dump(dump_tool: Path, scene: str, ppm_path: Path, raw_path: Path) -> None:
    cmd = [
        str(dump_tool),
        "--scene",
        scene,
        "--dump",
        str(ppm_path),
        "--raw-rgba",
        str(raw_path),
    ]
    subprocess.run(cmd, cwd=ROOT, check=True)


def run_diag(dump_tool: Path, scene: str, diag_path: Path) -> None:
    cmd = [
        str(dump_tool),
        "--scene",
        scene,
        "--diag-json",
        str(diag_path),
    ]
    subprocess.run(cmd, cwd=ROOT, check=True)


def compare_bytes(label: str, a: Path, b: Path) -> None:
    if a.read_bytes() != b.read_bytes():
        raise SystemExit(f"{label} mismatch: {a} != {b}")


def update_golden(c_dump: Path, rust_dump: Path) -> None:
    scenes = load_scenes()
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    manifest_scenes = []

    with tempfile.TemporaryDirectory(prefix="fgfx-golden-") as temp:
        tempdir = Path(temp)
        for scene in scenes:
            name = scene["name"]
            c_ppm = tempdir / "clang" / scene["ppm"]
            c_raw = tempdir / "clang" / f"{name}.rgba"
            r_ppm = tempdir / "rust" / scene["ppm"]
            r_raw = tempdir / "rust" / f"{name}.rgba"

            run_dump(c_dump, name, c_ppm, c_raw)
            run_dump(rust_dump, name, r_ppm, r_raw)
            compare_bytes(f"{name} PPM", c_ppm, r_ppm)
            compare_bytes(f"{name} RGBA8888", c_raw, r_raw)

            golden_ppm = GOLDEN_DIR / scene["ppm"]
            shutil.copyfile(c_ppm, golden_ppm)
            manifest_scenes.append(
                {
                    "name": name,
                    "profile": scene["profile"],
                    "width": scene["width"],
                    "height": scene["height"],
                    "ppm": scene["ppm"],
                    "ppm_sha256": sha256_file(golden_ppm),
                    "rgba8888_sha256": sha256_file(c_raw),
                }
            )

    manifest = {
        "version": 1,
        "format": "FGFX golden PPM/P6 plus raw RGBA8888 SHA256",
        "strict": True,
        "scenes": manifest_scenes,
    }
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Updated {MANIFEST}")


def check_golden(dump_tool: Path, out_dir: Path) -> dict:
    manifest = load_manifest()
    scenes = manifest.get("scenes", [])
    vector_names = [scene["name"] for scene in load_scenes()]
    manifest_names = [scene["name"] for scene in scenes]

    if vector_names != manifest_names:
        raise SystemExit(
            "golden manifest scene list does not match tests/vectors; "
            "run tools/fgfx_golden.py update after intentional vector changes"
        )

    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    actual_scenes = []
    for scene in scenes:
        name = scene["name"]
        ppm = out_dir / scene["ppm"]
        raw = out_dir / f"{name}.rgba"
        golden_ppm = GOLDEN_DIR / scene["ppm"]

        if not golden_ppm.exists():
            raise SystemExit(f"missing golden PPM: {golden_ppm}")

        run_dump(dump_tool, name, ppm, raw)
        if sha256_file(golden_ppm) != scene["ppm_sha256"]:
            raise SystemExit(f"committed golden PPM hash mismatch: {golden_ppm}")
        if sha256_file(ppm) != scene["ppm_sha256"]:
            raise SystemExit(f"{name} PPM does not match committed golden")
        if sha256_file(raw) != scene["rgba8888_sha256"]:
            raise SystemExit(f"{name} RGBA8888 does not match committed golden")

        actual_scenes.append(
            {
                "name": name,
                "profile": scene["profile"],
                "width": scene["width"],
                "height": scene["height"],
                "ppm": scene["ppm"],
                "ppm_sha256": sha256_file(ppm),
                "rgba8888_sha256": sha256_file(raw),
            }
        )

    actual_manifest = {
        "version": manifest.get("version", 1),
        "format": manifest.get("format"),
        "strict": True,
        "scenes": actual_scenes,
    }
    (out_dir / "manifest.actual.json").write_text(
        json.dumps(actual_manifest, indent=2) + "\n", encoding="utf-8"
    )

    if actual_manifest.get("scenes") != scenes:
        raise SystemExit("actual generated manifest does not match committed golden manifest")

    print(f"Golden check passed for {len(scenes)} scenes")
    print(f"Rendered check artifacts: {out_dir}")
    print(f"Actual manifest: {out_dir / 'manifest.actual.json'}")
    return actual_manifest


def write_compare_manifest(out_dir: Path, clang_actual: dict,
                           rust_actual: dict) -> None:
    manifest = load_manifest()
    committed_scenes = manifest.get("scenes", [])
    clang_scenes = clang_actual.get("scenes", [])
    rust_scenes = rust_actual.get("scenes", [])

    if clang_scenes != rust_scenes:
        raise SystemExit("Clang/C and Rust actual manifests do not match")

    if clang_scenes != committed_scenes:
        raise SystemExit("actual manifests do not match committed golden manifest")

    compare_scenes = []
    for committed, clang_scene, rust_scene in zip(
            committed_scenes, clang_scenes, rust_scenes):
        ppm_match = (
            committed["ppm_sha256"] ==
            clang_scene["ppm_sha256"] ==
            rust_scene["ppm_sha256"]
        )
        rgba_match = (
            committed["rgba8888_sha256"] ==
            clang_scene["rgba8888_sha256"] ==
            rust_scene["rgba8888_sha256"]
        )
        compare_scenes.append(
            {
                "name": committed["name"],
                "profile": committed["profile"],
                "width": committed["width"],
                "height": committed["height"],
                "ppm": committed["ppm"],
                "committed_ppm_sha256": committed["ppm_sha256"],
                "clang_ppm_sha256": clang_scene["ppm_sha256"],
                "rust_ppm_sha256": rust_scene["ppm_sha256"],
                "committed_rgba8888_sha256": committed["rgba8888_sha256"],
                "clang_rgba8888_sha256": clang_scene["rgba8888_sha256"],
                "rust_rgba8888_sha256": rust_scene["rgba8888_sha256"],
                "ppm_match": ppm_match,
                "rgba8888_match": rgba_match,
            }
        )

    compare = {
        "version": manifest.get("version", 1),
        "format": "FGFX golden C/Rust artifact comparison",
        "strict": True,
        "committed_manifest_sha256": sha256_file(MANIFEST),
        "scene_count": len(compare_scenes),
        "clang_matches_rust": clang_scenes == rust_scenes,
        "actual_matches_committed": clang_scenes == committed_scenes,
        "scenes": compare_scenes,
    }

    out_dir.mkdir(parents=True, exist_ok=True)
    compare_path = out_dir / "manifest.compare.json"
    compare_path.write_text(
        json.dumps(compare, indent=2) + "\n", encoding="utf-8"
    )
    print(f"Golden check-all passed for {len(compare_scenes)} scenes")
    print(f"Compare manifest: {compare_path}")


def normalize_diagnostics(diag: dict) -> dict:
    normalized = json.loads(json.dumps(diag, sort_keys=True))
    normalized.pop("implementation", None)
    return normalized


def diagnostics_sha256(diag: dict) -> str:
    return hashlib.sha256(
        json.dumps(diag, sort_keys=True).encode("utf-8")
    ).hexdigest()


def _diagnostic_type_name(expected_type) -> str:
    if isinstance(expected_type, tuple):
        return " or ".join(typ.__name__ for typ in expected_type)
    return expected_type.__name__


def _diagnostic_type_matches(value, expected_type) -> bool:
    return isinstance(value, expected_type)


def validate_diagnostics(diag: dict, label: str) -> None:
    for key, expected_type in DIAGNOSTIC_REQUIRED_TOP_LEVEL.items():
        if key not in diag:
            raise ValueError(f"{label}: missing diagnostics field {key}")
        if not _diagnostic_type_matches(diag[key], expected_type):
            actual_type = type(diag[key]).__name__
            raise ValueError(
                f"{label}: diagnostics field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )

    plan = diag["plan"]
    for key, expected_type in DIAGNOSTIC_REQUIRED_PLAN.items():
        if key not in plan:
            raise ValueError(f"{label}: missing diagnostics plan field {key}")
        if not _diagnostic_type_matches(plan[key], expected_type):
            actual_type = type(plan[key]).__name__
            raise ValueError(
                f"{label}: diagnostics plan field {key} must be "
                f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
            )

    for index, event in enumerate(diag["events"]):
        if not isinstance(event, dict):
            actual_type = type(event).__name__
            raise ValueError(
                f"{label}: diagnostics event {index} must be dict, "
                f"got {actual_type}"
            )
        for key, expected_type in DIAGNOSTIC_REQUIRED_EVENT.items():
            if key not in event:
                raise ValueError(
                    f"{label}: missing diagnostics event {index} field {key}"
                )
            if not _diagnostic_type_matches(event[key], expected_type):
                actual_type = type(event[key]).__name__
                raise ValueError(
                    f"{label}: diagnostics event {index} field {key} must be "
                    f"{_diagnostic_type_name(expected_type)}, got {actual_type}"
                )


def diagnostics_summary(scene: dict, normalized: dict,
                        normalized_sha256: str) -> dict:
    events = normalized.get("events", [])
    event_kind_counts: dict[str, int] = {}
    flag_counts: dict[str, int] = {}
    for event in events:
        kind = str(event.get("kind_name", event["kind"]))
        event_kind_counts[kind] = event_kind_counts.get(kind, 0) + 1
        decoded = event.get("flags_decoded", {})
        for key, value in decoded.items():
            if isinstance(value, bool) and value:
                flag_counts[key] = flag_counts.get(key, 0) + 1

    plan = normalized.get("plan", {})
    return {
        "name": scene["name"],
        "profile": scene["profile"],
        "target": normalized.get("target"),
        "normalized_sha256": normalized_sha256,
        "plan": {
            "pass_count": plan.get("pass_count"),
            "backend_kind": plan.get("backend_kind"),
            "cost": plan.get("cost"),
            "stats": plan.get("stats", {}),
            "graph_stats": plan.get("graph_stats") or {},
        },
        "event_count": len(events),
        "event_kind_counts": dict(sorted(event_kind_counts.items())),
        "flag_counts": dict(sorted(flag_counts.items())),
    }


def _add_numeric_totals(totals: dict, values: dict) -> None:
    for key, value in values.items():
        if isinstance(value, bool):
            continue
        if isinstance(value, (int, float)):
            totals[key] = totals.get(key, 0) + value


def _has_overflow_values(values: dict) -> bool:
    return any(
        key.endswith("_overflow") and value is True
        for key, value in values.items()
    )


def diagnostics_aggregate_summary(summary_scenes: list[dict]) -> dict:
    profiles: dict[str, int] = {}
    event_kind_totals: dict[str, int] = {}
    flag_totals: dict[str, int] = {}
    plan_stat_totals: dict[str, int | float] = {}
    graph_stat_totals: dict[str, int | float] = {}
    fallback_scenes: list[str] = []
    resource_hazard_scenes: list[str] = []
    overflow_scenes: list[str] = []
    max_event_count = 0
    max_event_scene = None

    for scene in summary_scenes:
        name = scene["name"]
        profile = scene["profile"]
        profiles[profile] = profiles.get(profile, 0) + 1

        for key, value in scene.get("event_kind_counts", {}).items():
            event_kind_totals[key] = event_kind_totals.get(key, 0) + value
        for key, value in scene.get("flag_counts", {}).items():
            flag_totals[key] = flag_totals.get(key, 0) + value

        plan = scene.get("plan", {})
        stats = plan.get("stats", {})
        graph_stats = plan.get("graph_stats", {})
        _add_numeric_totals(plan_stat_totals, stats)
        _add_numeric_totals(graph_stat_totals, graph_stats)

        event_kinds = scene.get("event_kind_counts", {})
        if (
            stats.get("fallback_independent", 0)
            or stats.get("fallback_ordered_direct", 0)
            or stats.get("fallback_surface_count", 0)
            or graph_stats.get("fallback_surface_count", 0)
            or event_kinds.get("fallback_surface", 0)
            or event_kinds.get("synthetic_composite", 0)
        ):
            fallback_scenes.append(name)

        if (
            graph_stats.get("hazard_count", 0)
            or graph_stats.get("same_pass_feedback_count", 0)
            or graph_stats.get("future_feedback_count", 0)
            or graph_stats.get("stale_feedback_count", 0)
            or graph_stats.get("anonymous_feedback_count", 0)
            or event_kinds.get("resource_hazard", 0)
        ):
            resource_hazard_scenes.append(name)

        if (
            _has_overflow_values(stats)
            or _has_overflow_values(graph_stats)
            or event_kinds.get("overflow", 0)
            or any("overflow" in key for key in scene.get("flag_counts", {}))
        ):
            overflow_scenes.append(name)

        event_count = int(scene.get("event_count", 0))
        if event_count > max_event_count:
            max_event_count = event_count
            max_event_scene = name

    return {
        "profiles": dict(sorted(profiles.items())),
        "event_kind_totals": dict(sorted(event_kind_totals.items())),
        "flag_totals": dict(sorted(flag_totals.items())),
        "plan_stat_totals": dict(sorted(plan_stat_totals.items())),
        "graph_stat_totals": dict(sorted(graph_stat_totals.items())),
        "fallback_scenes": fallback_scenes,
        "resource_hazard_scenes": resource_hazard_scenes,
        "overflow_scenes": overflow_scenes,
        "max_event_count": max_event_count,
        "max_event_scene": max_event_scene,
    }


def _compact_diagnostic_value(value):
    if isinstance(value, dict):
        return {"type": "object", "keys": sorted(value.keys())}
    if isinstance(value, list):
        return {"type": "array", "len": len(value)}
    return value


def _diagnostic_event_context(root: dict, path: str) -> dict:
    marker = "$.events["
    start = path.find(marker)
    if start < 0:
        return {}
    index_start = start + len(marker)
    index_end = path.find("]", index_start)
    if index_end < 0:
        return {}
    try:
        event_index = int(path[index_start:index_end])
    except ValueError:
        return {}
    events = root.get("events", [])
    if event_index < 0 or event_index >= len(events):
        return {"event_index": event_index}
    event = events[event_index]
    if not isinstance(event, dict):
        return {"event_index": event_index}
    return {
        "event_index": event_index,
        "event_kind": event.get("kind"),
        "event_kind_name": event.get("kind_name"),
        "pass_index": event.get("pass_index"),
        "op_index": event.get("op_index"),
        "command_kind": event.get("command_kind"),
    }


def diff_diagnostics(clang_value, rust_value, path: str = "$",
                     max_diffs: int = MAX_DIAGNOSTIC_DIFFS) -> list[dict]:
    diffs: list[dict] = []
    clang_root = clang_value if isinstance(clang_value, dict) else {}
    rust_root = rust_value if isinstance(rust_value, dict) else {}

    def append_diff(current_path: str, mismatch: str, clang, rust) -> None:
        context = (
            _diagnostic_event_context(clang_root, current_path)
            or _diagnostic_event_context(rust_root, current_path)
        )
        diff = {
            "path": current_path,
            "type": mismatch,
            "mismatch": mismatch,
            "clang": _compact_diagnostic_value(clang),
            "rust": _compact_diagnostic_value(rust),
            "clang_type": type(clang).__name__,
            "rust_type": type(rust).__name__,
        }
        if context:
            diff["context"] = context
        diffs.append(diff)

    def walk(a, b, current_path: str) -> None:
        if len(diffs) >= max_diffs:
            return
        if type(a) is not type(b):
            append_diff(current_path, "type_mismatch", a, b)
            return
        if isinstance(a, dict):
            keys = sorted(set(a.keys()) | set(b.keys()))
            for key in keys:
                child_path = f"{current_path}.{key}"
                if key not in a:
                    append_diff(child_path, "missing_from_clang",
                                "<missing>", b[key])
                elif key not in b:
                    append_diff(child_path, "missing_from_rust",
                                a[key], "<missing>")
                else:
                    walk(a[key], b[key], child_path)
                if len(diffs) >= max_diffs:
                    return
            return
        if isinstance(a, list):
            length = max(len(a), len(b))
            for index in range(length):
                child_path = f"{current_path}[{index}]"
                if index >= len(a):
                    append_diff(child_path, "missing_from_clang",
                                "<missing>", b[index])
                elif index >= len(b):
                    append_diff(child_path, "missing_from_rust",
                                a[index], "<missing>")
                else:
                    walk(a[index], b[index], child_path)
                if len(diffs) >= max_diffs:
                    return
            return
        if a != b:
            append_diff(current_path, "value_mismatch", a, b)

    walk(clang_value, rust_value, path)
    return diffs


def write_diagnostic_diff(out_dir: Path, scene: dict, clang_normalized: dict,
                          rust_normalized: dict) -> Path:
    diff = {
        "version": 1,
        "format": "FGFX generated diagnostics normalized diff",
        "strict": True,
        "scene": scene["name"],
        "profile": scene["profile"],
        "clang_normalized_sha256": diagnostics_sha256(clang_normalized),
        "rust_normalized_sha256": diagnostics_sha256(rust_normalized),
        "max_diffs": MAX_DIAGNOSTIC_DIFFS,
        "diffs": diff_diagnostics(clang_normalized, rust_normalized),
    }
    path = out_dir / "diagnostics.diff.json"
    path.write_text(json.dumps(diff, indent=2) + "\n", encoding="utf-8")
    return path


def check_diagnostics(c_dump: Path, rust_dump: Path, out_dir: Path) -> None:
    manifest = load_manifest()
    scenes = manifest.get("scenes", [])
    clang_dir = out_dir / "clang"
    rust_dir = out_dir / "rust"
    compare_scenes = []
    summary_scenes = []

    clang_dir.mkdir(parents=True, exist_ok=True)
    rust_dir.mkdir(parents=True, exist_ok=True)

    for scene in scenes:
        name = scene["name"]
        diag_name = scene_diag_name(name)
        c_diag = clang_dir / diag_name
        r_diag = rust_dir / diag_name

        run_diag(c_dump, name, c_diag)
        run_diag(rust_dump, name, r_diag)

        with c_diag.open("r", encoding="utf-8") as f:
            clang_json = json.load(f)
        with r_diag.open("r", encoding="utf-8") as f:
            rust_json = json.load(f)

        try:
            validate_diagnostics(clang_json, f"{name} clang")
            validate_diagnostics(rust_json, f"{name} rust")
        except ValueError as exc:
            raise SystemExit(str(exc)) from exc

        clang_normalized = normalize_diagnostics(clang_json)
        rust_normalized = normalize_diagnostics(rust_json)
        normalized_sha256 = diagnostics_sha256(clang_normalized)
        diagnostics_match = clang_normalized == rust_normalized
        if not diagnostics_match:
            diff_path = write_diagnostic_diff(
                out_dir, scene, clang_normalized, rust_normalized
            )
            raise SystemExit(
                f"{name} diagnostics do not match; diff: {diff_path}"
            )

        compare_scenes.append(
            {
                "name": name,
                "profile": scene["profile"],
                "diag_json": diag_name,
                "clang_diag_sha256": sha256_file(c_diag),
                "rust_diag_sha256": sha256_file(r_diag),
                "normalized_sha256": normalized_sha256,
                "diagnostics_match": diagnostics_match,
            }
        )
        summary_scenes.append(
            diagnostics_summary(scene, clang_normalized, normalized_sha256)
        )

    compare = {
        "version": 1,
        "format": "FGFX generated diagnostics C/Rust normalized comparison",
        "strict": True,
        "scene_count": len(compare_scenes),
        "diagnostics_match": all(
            scene["diagnostics_match"] for scene in compare_scenes
        ),
        "scenes": compare_scenes,
    }
    compare_path = out_dir / "diagnostics.compare.json"
    compare_path.write_text(
        json.dumps(compare, indent=2) + "\n", encoding="utf-8"
    )
    summary = {
        "version": 1,
        "format": "FGFX generated diagnostics summary",
        "strict": True,
        "scene_count": len(summary_scenes),
        "diagnostics_match": compare["diagnostics_match"],
        "aggregate": diagnostics_aggregate_summary(summary_scenes),
        "scenes": summary_scenes,
    }
    summary_path = out_dir / "diagnostics.summary.json"
    summary_path.write_text(
        json.dumps(summary, indent=2) + "\n", encoding="utf-8"
    )
    print(f"Diagnostics check passed for {len(compare_scenes)} scenes")
    print(f"Diagnostics compare manifest: {compare_path}")
    print(f"Diagnostics summary: {summary_path}")


def check_all(c_dump: Path, rust_dump: Path, out_dir: Path,
              diag: bool = False) -> None:
    if out_dir.exists():
        compare_path = out_dir / "manifest.compare.json"
        if compare_path.exists():
            compare_path.unlink()

    clang_actual = check_golden(c_dump, out_dir / "clang")
    rust_actual = check_golden(rust_dump, out_dir / "rust")
    write_compare_manifest(out_dir, clang_actual, rust_actual)
    if diag:
        check_diagnostics(c_dump, rust_dump, out_dir)


def existing_tool(path: str) -> Path:
    tool = (ROOT / path).resolve() if not Path(path).is_absolute() else Path(path)
    if not tool.exists():
        raise argparse.ArgumentTypeError(f"tool does not exist: {tool}")
    return tool


def main() -> None:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="cmd", required=True)

    update = sub.add_parser("update")
    update.add_argument("--c-dump", type=existing_tool, required=True)
    update.add_argument("--rust-dump", type=existing_tool, required=True)

    check_c = sub.add_parser("check-c")
    check_c.add_argument("--dump", type=existing_tool, required=True)
    check_c.add_argument("--out-dir", type=Path,
                         default=DEFAULT_CHECK_DIR / "clang")

    check_rust = sub.add_parser("check-rust")
    check_rust.add_argument("--dump", type=existing_tool, required=True)
    check_rust.add_argument("--out-dir", type=Path,
                            default=DEFAULT_CHECK_DIR / "rust")

    check_all_cmd = sub.add_parser("check-all")
    check_all_cmd.add_argument("--c-dump", type=existing_tool, required=True)
    check_all_cmd.add_argument("--rust-dump", type=existing_tool,
                               required=True)
    check_all_cmd.add_argument("--out-dir", type=Path,
                               default=DEFAULT_CHECK_DIR)
    check_all_cmd.add_argument("--diag", action="store_true")

    args = parser.parse_args()
    if args.cmd == "update":
        update_golden(args.c_dump, args.rust_dump)
    elif args.cmd in {"check-c", "check-rust"}:
        out_dir = args.out_dir
        if not out_dir.is_absolute():
            out_dir = ROOT / out_dir
        check_golden(args.dump, out_dir)
    elif args.cmd == "check-all":
        out_dir = args.out_dir
        if not out_dir.is_absolute():
            out_dir = ROOT / out_dir
        check_all(args.c_dump, args.rust_dump, out_dir, args.diag)


if __name__ == "__main__":
    main()
