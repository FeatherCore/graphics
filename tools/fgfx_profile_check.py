#!/usr/bin/env python3
"""Check host-side FGFX vector conformance profile coverage."""

from __future__ import annotations

import argparse
import json
import sys
from collections import Counter
from pathlib import Path
from typing import Any


ALLOWED_PROFILES = ("fgfx-2d", "fgfx-3d")

TIER_ORDER = (
    "fgfx-2d-core",
    "fgfx-2d-advanced",
    "fgfx-3d-core",
    "fgfx-3d-resource-material",
    "fgfx-frame-graph-feedback",
)

PROFILE_TIER_DESCRIPTIONS = {
    "fgfx-2d-core": "2D display-list scenes using the software oracle path.",
    "fgfx-2d-advanced": "2D scenes covering state, layers, paths, masks, resources, shapes, or affine work.",
    "fgfx-3d-core": "3D scenes covering fixed-function primitive rasterization.",
    "fgfx-3d-resource-material": "3D scenes covering meshes, vertex arrays, textures, materials, or resource-backed draws.",
    "fgfx-frame-graph-feedback": "Ordered multi-pass or render-target feedback scenes.",
}

ADVANCED_2D_OPS = {
    "begin_layer",
    "end_layer",
    "push_state",
    "pop_state",
    "clip_rect",
    "set_transform",
    "concat_transform",
    "reset_transform",
    "set_opacity",
    "gradient_rect",
    "mask_blend",
    "blit_affine",
    "fill_path",
    "stroke_path",
    "stroke_path_styled",
    "line_styled",
    "stroke_rect_styled",
    "fill_rounded_rect",
    "stroke_rounded_rect",
    "fill_rounded_rect_radii",
    "stroke_rounded_rect_radii",
    "fill_ellipse",
    "stroke_ellipse",
    "stroke_ellipse_styled",
}

RESOURCE_MATERIAL_3D_OPS = {
    "draw_mesh",
    "draw_mesh_material",
    "draw_vertex_array",
    "draw_vertex_array_material",
}


def load_json(path: Path) -> dict[str, Any]:
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def load_vectors(root: Path) -> list[tuple[Path, dict[str, Any]]]:
    vectors: list[tuple[Path, dict[str, Any]]] = []
    for path in sorted(root.rglob("*.json")):
        vectors.append((path, load_json(path)))
    return vectors


def load_manifest(path: Path) -> dict[str, dict[str, Any]]:
    manifest = load_json(path)
    return {str(scene["name"]): scene for scene in manifest.get("scenes", [])}


def vector_commands(vector: dict[str, Any]) -> list[dict[str, Any]]:
    if "passes" not in vector:
        return list(vector.get("commands", []))
    commands: list[dict[str, Any]] = []
    for render_pass in vector.get("passes", []):
        commands.extend(render_pass.get("commands", []))
    return commands


def has_render_target_reference(value: Any) -> bool:
    if isinstance(value, dict):
        if "render_target" in value:
            return True
        return any(has_render_target_reference(item) for item in value.values())
    if isinstance(value, list):
        return any(has_render_target_reference(item) for item in value)
    return False


def derive_tiers(vector: dict[str, Any]) -> list[str]:
    profile = str(vector.get("profile", ""))
    commands = vector_commands(vector)
    ops = {str(command.get("op", "unknown")) for command in commands}
    tiers: list[str] = []

    if profile == "fgfx-2d":
        tiers.append("fgfx-2d-core")
        if (
            ops & ADVANCED_2D_OPS
            or vector.get("resources")
            or vector.get("render_targets")
            or vector.get("passes")
        ):
            tiers.append("fgfx-2d-advanced")

    if profile == "fgfx-3d":
        tiers.append("fgfx-3d-core")
        if (
            ops & RESOURCE_MATERIAL_3D_OPS
            or vector.get("resources")
            or vector.get("meshes")
            or vector.get("textures")
            or vector.get("materials")
            or vector.get("vertex_arrays")
        ):
            tiers.append("fgfx-3d-resource-material")

    if vector.get("passes") or vector.get("render_targets") or has_render_target_reference(vector):
        tiers.append("fgfx-frame-graph-feedback")

    return [tier for tier in TIER_ORDER if tier in tiers]


def repo_relative(path: Path, repo_root: Path) -> str:
    absolute = path if path.is_absolute() else repo_root / path
    return absolute.resolve().relative_to(repo_root).as_posix()


def build_summary(
    vectors: list[tuple[Path, dict[str, Any]]],
    repo_root: Path,
) -> dict[str, Any]:
    profile_counts: Counter[str] = Counter()
    tier_counts: Counter[str] = Counter()
    scenes: list[dict[str, Any]] = []

    for path, vector in vectors:
        name = str(vector.get("name", path.stem))
        profile = str(vector.get("profile", "unknown"))
        tiers = derive_tiers(vector)
        profile_counts[profile] += 1
        tier_counts.update(tiers)
        scenes.append(
            {
                "name": name,
                "profile": profile,
                "tiers": tiers,
                "vector": repo_relative(path, repo_root),
            }
        )

    return {
        "version": 1,
        "format": "FGFX host-side conformance profile summary",
        "scene_count": len(scenes),
        "profile_counts": dict(sorted(profile_counts.items())),
        "tier_counts": {tier: tier_counts[tier] for tier in TIER_ORDER},
        "tiers": [
            {"name": tier, "description": PROFILE_TIER_DESCRIPTIONS[tier]}
            for tier in TIER_ORDER
        ],
        "scenes": scenes,
    }


def validate(
    vectors: list[tuple[Path, dict[str, Any]]],
    manifest: dict[str, dict[str, Any]],
) -> list[str]:
    errors: list[str] = []
    names: set[str] = set()
    tier_counts: Counter[str] = Counter()

    for path, vector in vectors:
        name = str(vector.get("name", path.stem))
        profile = str(vector.get("profile", "unknown"))
        tiers = derive_tiers(vector)

        if name in names:
            errors.append(f"duplicate scene name: {name}")
        names.add(name)

        if profile not in ALLOWED_PROFILES:
            errors.append(
                f"{path}: profile must be one of {', '.join(ALLOWED_PROFILES)}, got {profile!r}"
            )

        if not tiers:
            errors.append(f"{path}: scene does not map to any conformance tier")
        tier_counts.update(tiers)

        manifest_scene = manifest.get(name)
        if manifest_scene is None:
            errors.append(f"{path}: missing scene from golden manifest: {name}")
        elif str(manifest_scene.get("profile", "unknown")) != profile:
            errors.append(
                f"{path}: manifest profile mismatch for {name}: "
                f"{manifest_scene.get('profile')!r} != {profile!r}"
            )

    for tier in TIER_ORDER:
        if tier_counts[tier] == 0:
            errors.append(f"conformance tier has no coverage: {tier}")

    manifest_names = set(manifest)
    extra_manifest = sorted(manifest_names - names)
    for name in extra_manifest:
        errors.append(f"golden manifest scene has no vector: {name}")

    return errors


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path("."))
    parser.add_argument("--input", type=Path, default=Path("tests/vectors"))
    parser.add_argument("--manifest", type=Path, default=Path("tests/golden/manifest.json"))
    parser.add_argument("--summary-json", type=Path, default=None)
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    repo_root = args.repo_root.resolve()
    vectors_root = args.input if args.input.is_absolute() else repo_root / args.input
    manifest_path = args.manifest if args.manifest.is_absolute() else repo_root / args.manifest
    summary_path = None
    if args.summary_json is not None:
        summary_path = (
            args.summary_json
            if args.summary_json.is_absolute()
            else repo_root / args.summary_json
        )

    vectors = load_vectors(vectors_root)
    manifest = load_manifest(manifest_path)
    errors = validate(vectors, manifest)
    summary = build_summary(vectors, repo_root)

    if summary_path is not None:
        summary_path.parent.mkdir(parents=True, exist_ok=True)
        summary_path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")

    print(f"FGFX conformance profile check: {summary['scene_count']} scenes")
    for profile, count in summary["profile_counts"].items():
        print(f"  {profile}: {count}")
    for tier, count in summary["tier_counts"].items():
        print(f"  {tier}: {count}")

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
