#!/usr/bin/env python3
"""Check the bounded FGFX software-oracle coverage convergence policy."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Any

sys.path.insert(0, str(Path(__file__).resolve().parent))

from fgfx_profile_check import build_summary, load_manifest, load_vectors, validate  # noqa: E402


MIN_SCENES = 169
MAX_SCENES = 180

# 中文：convergence gate 给 vector 增长设边界，避免为了“覆盖更多”无限扩容。
# EN: The convergence gate bounds vector growth so "more coverage" does not
#     become unbounded corpus expansion.
REQUIRED_PROFILES = ("fgfx-2d", "fgfx-3d")
REQUIRED_CAPABILITY_GROUPS = (
    "fgfx-2d-state",
    "fgfx-2d-raster",
    "fgfx-2d-resources",
    "fgfx-2d-layers",
    "fgfx-3d-primitives",
    "fgfx-3d-depth-stencil",
    "fgfx-3d-resources-materials",
    "fgfx-frame-graph-feedback",
)

CAPABILITY_THRESHOLDS = {
    "fgfx-2d-state": 50,
    "fgfx-2d-resources": 50,
    "fgfx-2d-layers": 44,
    "fgfx-3d-resources-materials": 64,
    "fgfx-frame-graph-feedback": 56,
}


def read_summary(path: Path | None) -> dict[str, Any] | None:
    if path is None or not path.exists():
        return None
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def compare_summary(generated: dict[str, Any], supplied: dict[str, Any]) -> list[str]:
    # 中文：允许复用已生成 summary，但必须和当前 vectors/manifest 一致。
    # EN: A pre-generated summary may be reused only if it still matches current
    #     vectors and manifest data.
    errors: list[str] = []
    keys = ("scene_count", "profile_counts", "tier_counts", "capability_group_counts")
    for key in keys:
        if supplied.get(key) != generated.get(key):
            errors.append(f"summary-json mismatch for {key}")
    return errors


def convergence_errors(summary: dict[str, Any]) -> list[str]:
    # 中文：这里只判断“当前范围足够”，不是声明所有绘制组合都穷尽覆盖。
    # EN: This checks "enough for current scope", not exhaustive coverage of all
    #     drawing combinations.
    errors: list[str] = []
    scene_count = int(summary.get("scene_count", 0))
    if scene_count < MIN_SCENES:
        errors.append(f"scene count {scene_count} is below convergence floor {MIN_SCENES}")
    if scene_count > MAX_SCENES:
        errors.append(f"scene count {scene_count} exceeds bounded convergence ceiling {MAX_SCENES}")

    profile_counts = summary.get("profile_counts", {})
    for profile in REQUIRED_PROFILES:
        if int(profile_counts.get(profile, 0)) <= 0:
            errors.append(f"required top-level profile is missing: {profile}")

    capability_counts = summary.get("capability_group_counts", {})
    for group in REQUIRED_CAPABILITY_GROUPS:
        if int(capability_counts.get(group, 0)) <= 0:
            errors.append(f"required capability group is missing: {group}")
    for group, minimum in CAPABILITY_THRESHOLDS.items():
        count = int(capability_counts.get(group, 0))
        if count < minimum:
            errors.append(f"capability group {group} has {count} scenes, below policy floor {minimum}")
    return errors


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path("."))
    parser.add_argument("--input", type=Path, default=Path("tests/vectors"))
    parser.add_argument("--manifest", type=Path, default=Path("tests/golden/manifest.json"))
    parser.add_argument("--summary-json", type=Path, default=None)
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if the current corpus violates the convergence policy",
    )
    return parser.parse_args()


def resolve_path(repo_root: Path, path: Path | None) -> Path | None:
    if path is None:
        return None
    return path if path.is_absolute() else repo_root / path


def main() -> int:
    args = parse_args()
    repo_root = args.repo_root.resolve()
    vectors_root = resolve_path(repo_root, args.input)
    manifest_path = resolve_path(repo_root, args.manifest)
    summary_path = resolve_path(repo_root, args.summary_json)
    assert vectors_root is not None
    assert manifest_path is not None

    vectors = load_vectors(vectors_root)
    manifest = load_manifest(manifest_path)
    generated_summary = build_summary(vectors, repo_root)

    errors = validate(vectors, manifest)
    supplied_summary = read_summary(summary_path)
    if supplied_summary is not None:
        errors.extend(compare_summary(generated_summary, supplied_summary))
        summary = supplied_summary
        summary_source = str(summary_path)
    else:
        summary = generated_summary
        summary_source = "derived from vectors"

    errors.extend(convergence_errors(summary))

    print(f"FGFX coverage convergence check: {summary['scene_count']} scenes ({summary_source})")
    print(f"  policy scene band: {MIN_SCENES}..{MAX_SCENES}")
    for profile in REQUIRED_PROFILES:
        print(f"  {profile}: {summary['profile_counts'].get(profile, 0)}")
    for group, minimum in CAPABILITY_THRESHOLDS.items():
        print(f"  {group}: {summary['capability_group_counts'].get(group, 0)} / >= {minimum}")

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1 if args.check else 0
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
