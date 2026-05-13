#!/usr/bin/env python3
"""Check host-side FGFX vector conformance profile coverage."""

from __future__ import annotations

import argparse
import json
import os
import sys
from collections import Counter
from pathlib import Path
from typing import Any


ALLOWED_PROFILES = ("fgfx-2d", "fgfx-3d")

# 中文：profile/tier/group 都从 vector JSON 派生，是覆盖统计，不是 runtime cap。
# EN: Profiles, tiers, and groups are derived from vector JSON for coverage
#     accounting; they are not runtime capabilities.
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

CAPABILITY_GROUP_ORDER = (
    "fgfx-2d-state",
    "fgfx-2d-raster",
    "fgfx-2d-resources",
    "fgfx-2d-layers",
    "fgfx-3d-primitives",
    "fgfx-3d-depth-stencil",
    "fgfx-3d-resources-materials",
    "fgfx-frame-graph-feedback",
)

CAPABILITY_GROUP_DESCRIPTIONS = {
    "fgfx-2d-state": "2D state stack, clip, transform, and opacity replay.",
    "fgfx-2d-raster": "2D clear, fill, stroke, path, shape, gradient, mask, and blit raster operations.",
    "fgfx-2d-resources": "2D surface, mask, texture-like, and render-target resource usage.",
    "fgfx-2d-layers": "2D offscreen layer begin/end and composite behavior.",
    "fgfx-3d-primitives": "Fixed-function 3D point, line, triangle, strip, mesh, or vertex-array draws.",
    "fgfx-3d-depth-stencil": "3D depth, stencil, color-mask, cull, viewport, and clipping behavior.",
    "fgfx-3d-resources-materials": "3D mesh, vertex-array, texture, material, lighting, and normal data.",
    "fgfx-frame-graph-feedback": "Ordered multi-pass render-target feedback and texture/material feedback.",
}

TIER_CORE_CAPABILITY_GROUPS = {
    "fgfx-2d-core": ("fgfx-2d-raster",),
    "fgfx-2d-advanced": (
        "fgfx-2d-state",
        "fgfx-2d-resources",
        "fgfx-2d-layers",
        "fgfx-frame-graph-feedback",
    ),
    "fgfx-3d-core": ("fgfx-3d-primitives",),
    "fgfx-3d-resource-material": ("fgfx-3d-resources-materials",),
    "fgfx-frame-graph-feedback": ("fgfx-frame-graph-feedback",),
}

STATE_2D_OPS = {
    "push_state",
    "pop_state",
    "clip_rect",
    "set_transform",
    "concat_transform",
    "reset_transform",
    "set_opacity",
}

RASTER_2D_OPS = {
    "clear",
    "fill_rect",
    "stroke_rect",
    "stroke_rect_styled",
    "line",
    "line_styled",
    "gradient_rect",
    "mask_blend",
    "blit",
    "blit_affine",
    "fill_path",
    "stroke_path",
    "stroke_path_styled",
    "fill_rounded_rect",
    "stroke_rounded_rect",
    "fill_rounded_rect_radii",
    "stroke_rounded_rect_radii",
    "fill_ellipse",
    "stroke_ellipse",
    "stroke_ellipse_styled",
}

LAYER_2D_OPS = {
    "begin_layer",
    "end_layer",
}

PRIMITIVE_3D_OPS = {
    "draw_vertices",
    "draw_mesh",
    "draw_mesh_material",
    "draw_vertex_array",
    "draw_vertex_array_material",
}

DEPTH_STENCIL_3D_KEYS = {
    "depth_func",
    "depth_write",
    "depth_range",
    "stencil",
    "stencil_func",
    "stencil_ref",
    "stencil_mask",
    "stencil_op",
    "color_mask",
    "cull",
    "viewport",
    "depth_clip_mode",
    "scissor",
}

RESOURCE_MATERIAL_3D_KEYS = {
    "mesh",
    "material",
    "vertex_array",
    "texture",
    "textures",
    "materials",
    "meshes",
    "vertex_arrays",
    "lights",
    "ambient_light",
    "normal_matrix",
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
    # 中文：frame-graph vector 的 pass 内命令要摊平成同一统计口径。
    # EN: Frame-graph pass commands are flattened so coverage counts share one
    #     accounting path.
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
    # 中文：tier 只描述测试语料覆盖面，避免把单个 vector 解读成完整能力声明。
    # EN: Tiers describe corpus coverage only, not complete capability claims.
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
            or command_has_any_key(commands, RESOURCE_MATERIAL_3D_KEYS)
        ):
            tiers.append("fgfx-3d-resource-material")

    if vector.get("passes") or vector.get("render_targets") or has_render_target_reference(vector):
        tiers.append("fgfx-frame-graph-feedback")

    return [tier for tier in TIER_ORDER if tier in tiers]


def command_has_any_key(commands: list[dict[str, Any]], keys: set[str]) -> bool:
    return any(any(key in command for key in keys) for command in commands)


def derive_capability_groups(vector: dict[str, Any]) -> list[str]:
    # 中文：capability group 用 schema/command 特征推导，新增字段时要同步这里。
    # EN: Capability groups are inferred from schema/command traits; new fields
    #     must update this logic.
    profile = str(vector.get("profile", ""))
    commands = vector_commands(vector)
    ops = {str(command.get("op", "unknown")) for command in commands}
    groups: list[str] = []

    if profile == "fgfx-2d":
        if ops & STATE_2D_OPS:
            groups.append("fgfx-2d-state")
        if ops & RASTER_2D_OPS:
            groups.append("fgfx-2d-raster")
        if vector.get("resources") or vector.get("render_targets"):
            groups.append("fgfx-2d-resources")
        if ops & LAYER_2D_OPS:
            groups.append("fgfx-2d-layers")

    if profile == "fgfx-3d":
        if ops & PRIMITIVE_3D_OPS:
            groups.append("fgfx-3d-primitives")
        if command_has_any_key(commands, DEPTH_STENCIL_3D_KEYS):
            groups.append("fgfx-3d-depth-stencil")
        if (
            ops & RESOURCE_MATERIAL_3D_OPS
            or vector.get("resources")
            or vector.get("meshes")
            or vector.get("textures")
            or vector.get("materials")
            or vector.get("vertex_arrays")
            or command_has_any_key(commands, RESOURCE_MATERIAL_3D_KEYS)
        ):
            groups.append("fgfx-3d-resources-materials")

    if vector.get("passes") or vector.get("render_targets") or has_render_target_reference(vector):
        groups.append("fgfx-frame-graph-feedback")

    return [group for group in CAPABILITY_GROUP_ORDER if group in groups]


def repo_relative(path: Path, repo_root: Path) -> str:
    absolute = path if path.is_absolute() else repo_root / path
    return absolute.resolve().relative_to(repo_root).as_posix()


def build_summary(
    vectors: list[tuple[Path, dict[str, Any]]],
    repo_root: Path,
) -> dict[str, Any]:
    profile_counts: Counter[str] = Counter()
    tier_counts: Counter[str] = Counter()
    capability_counts: Counter[str] = Counter()
    tier_capability_counts: dict[str, Counter[str]] = {
        tier: Counter() for tier in TIER_ORDER
    }
    capability_scene_names: dict[str, list[str]] = {
        group: [] for group in CAPABILITY_GROUP_ORDER
    }
    scenes: list[dict[str, Any]] = []

    for path, vector in vectors:
        name = str(vector.get("name", path.stem))
        profile = str(vector.get("profile", "unknown"))
        tiers = derive_tiers(vector)
        capabilities = derive_capability_groups(vector)
        profile_counts[profile] += 1
        tier_counts.update(tiers)
        capability_counts.update(capabilities)
        for tier in tiers:
            tier_capability_counts[tier].update(capabilities)
        for capability in capabilities:
            capability_scene_names[capability].append(name)
        scenes.append(
            {
                "name": name,
                "profile": profile,
                "tiers": tiers,
                "capability_groups": capabilities,
                "vector": repo_relative(path, repo_root),
            }
        )

    empty_capability_groups = [
        group for group in CAPABILITY_GROUP_ORDER if capability_counts[group] == 0
    ]
    missing_core_groups: dict[str, list[str]] = {}
    for tier, core_groups in TIER_CORE_CAPABILITY_GROUPS.items():
        missing = [
            group
            for group in core_groups
            if tier_capability_counts[tier][group] == 0
        ]
        if missing:
            missing_core_groups[tier] = missing

    return {
        "version": 1,
        "format": "FGFX host-side conformance profile matrix",
        "scene_count": len(scenes),
        "profile_counts": dict(sorted(profile_counts.items())),
        "tier_counts": {tier: tier_counts[tier] for tier in TIER_ORDER},
        "capability_group_counts": {
            group: capability_counts[group] for group in CAPABILITY_GROUP_ORDER
        },
        "tier_capability_counts": {
            tier: {
                group: tier_capability_counts[tier][group]
                for group in CAPABILITY_GROUP_ORDER
            }
            for tier in TIER_ORDER
        },
        "capability_group_scenes": capability_scene_names,
        "diagnostics": {
            "empty_capability_groups": empty_capability_groups,
            "missing_core_capability_groups": missing_core_groups,
        },
        "tiers": [
            {"name": tier, "description": PROFILE_TIER_DESCRIPTIONS[tier]}
            for tier in TIER_ORDER
        ],
        "capability_groups": [
            {"name": group, "description": CAPABILITY_GROUP_DESCRIPTIONS[group]}
            for group in CAPABILITY_GROUP_ORDER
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
    capability_counts: Counter[str] = Counter()
    tier_capability_counts: dict[str, Counter[str]] = {
        tier: Counter() for tier in TIER_ORDER
    }

    for path, vector in vectors:
        name = str(vector.get("name", path.stem))
        profile = str(vector.get("profile", "unknown"))
        tiers = derive_tiers(vector)
        capabilities = derive_capability_groups(vector)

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
        if not capabilities:
            errors.append(f"{path}: scene does not map to any capability group")
        capability_counts.update(capabilities)
        for tier in tiers:
            tier_capability_counts[tier].update(capabilities)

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
        core_groups = TIER_CORE_CAPABILITY_GROUPS[tier]
        for group in core_groups:
            if tier_capability_counts[tier][group] == 0:
                errors.append(
                    f"conformance tier {tier} has no core capability coverage: {group}"
                )

    for group in CAPABILITY_GROUP_ORDER:
        if capability_counts[group] == 0:
            errors.append(f"capability group has no coverage: {group}")

    manifest_names = set(manifest)
    extra_manifest = sorted(manifest_names - names)
    for name in extra_manifest:
        errors.append(f"golden manifest scene has no vector: {name}")

    return errors


def md_cell(value: str) -> str:
    return value.replace("|", "\\|").replace("\n", " ")


def markdown_path(repo_path: Path, output_repo_path: Path | None) -> Path:
    if output_repo_path is None:
        return repo_path
    return Path(os.path.relpath(repo_path, start=output_repo_path.parent))


def render_matrix_markdown(
    summary: dict[str, Any],
    output_repo_path: Path | None = None,
) -> str:
    catalog_path = markdown_path(Path("docs/FGFX_VECTOR_CATALOG.md"), output_repo_path)
    profile_path = markdown_path(Path("docs/FGFX_CONFORMANCE_PROFILES.md"), output_repo_path)
    lines: list[str] = [
        "# FGFX Conformance Matrix",
        "",
        "This matrix is generated from `tests/vectors/**/*.json` and",
        "`tests/golden/manifest.json`. It describes host-side corpus coverage",
        "only; it is not a C ABI, Rust API, hardware backend compatibility",
        "promise, or native acceleration claim.",
        "",
        "中文：本矩阵由 `tests/vectors/**/*.json` 和",
        "`tests/golden/manifest.json` 生成，只描述宿主侧软件 oracle 语料覆盖；",
        "它不是 C ABI、Rust API、硬件后端兼容性承诺，也不表示原生加速能力。",
        "",
        "Regenerate after changing vectors or profile rules:",
        "",
        "```sh",
        "python3 tools/fgfx_profile_check.py \\",
        "  --repo-root . \\",
        "  --input tests/vectors \\",
        "  --manifest tests/golden/manifest.json \\",
        "  --summary-json build/profile-check/summary.json \\",
        "  --matrix-md docs/FGFX_CONFORMANCE_MATRIX.md",
        "```",
        "",
        f"Total scenes: {summary['scene_count']}",
        "",
        f"See also [{profile_path.as_posix()}]({profile_path.as_posix()}) and",
        f"[{catalog_path.as_posix()}]({catalog_path.as_posix()}).",
        "",
        "## Top-Level Profiles",
        "",
        "| Profile | Scenes |",
        "| --- | ---: |",
    ]
    for profile, count in summary["profile_counts"].items():
        lines.append(f"| `{md_cell(profile)}` | {count} |")

    lines.extend([
        "",
        "## Derived Tiers",
        "",
        "| Tier | Scenes | Description |",
        "| --- | ---: | --- |",
    ])
    tier_descriptions = {
        item["name"]: item["description"] for item in summary["tiers"]
    }
    for tier in TIER_ORDER:
        lines.append(
            f"| `{tier}` | {summary['tier_counts'][tier]} | "
            f"{md_cell(tier_descriptions[tier])} |"
        )

    lines.extend([
        "",
        "## Capability Groups",
        "",
        "| Capability Group | Scenes | Description |",
        "| --- | ---: | --- |",
    ])
    capability_descriptions = {
        item["name"]: item["description"] for item in summary["capability_groups"]
    }
    for group in CAPABILITY_GROUP_ORDER:
        lines.append(
            f"| `{group}` | {summary['capability_group_counts'][group]} | "
            f"{md_cell(capability_descriptions[group])} |"
        )

    lines.extend([
        "",
        "## Tier Capability Matrix",
        "",
        "| Tier | " + " | ".join(f"`{group}`" for group in CAPABILITY_GROUP_ORDER) + " |",
        "| --- | " + " | ".join("---:" for _ in CAPABILITY_GROUP_ORDER) + " |",
    ])
    for tier in TIER_ORDER:
        counts = summary["tier_capability_counts"][tier]
        lines.append(
            f"| `{tier}` | "
            + " | ".join(str(counts[group]) for group in CAPABILITY_GROUP_ORDER)
            + " |"
        )

    diagnostics = summary["diagnostics"]
    lines.extend([
        "",
        "## Diagnostics",
        "",
    ])
    empty_groups = diagnostics["empty_capability_groups"]
    missing_groups = diagnostics["missing_core_capability_groups"]
    if not empty_groups and not missing_groups:
        lines.append("All defined capability groups and tier core groups have coverage.")
    else:
        if empty_groups:
            lines.append(
                "Empty capability groups: "
                + ", ".join(f"`{group}`" for group in empty_groups)
                + "."
            )
        if missing_groups:
            lines.append("Missing tier core capability groups:")
            for tier, groups in missing_groups.items():
                lines.append(
                    f"- `{tier}`: " + ", ".join(f"`{group}`" for group in groups)
                )

    lines.append("")
    return "\n".join(lines)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path("."))
    parser.add_argument("--input", type=Path, default=Path("tests/vectors"))
    parser.add_argument("--manifest", type=Path, default=Path("tests/golden/manifest.json"))
    parser.add_argument("--summary-json", type=Path, default=None)
    parser.add_argument("--matrix-md", type=Path, default=None)
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if --matrix-md does not already match generated content",
    )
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
    matrix_path = None
    output_repo_path = None
    if args.matrix_md is not None:
        matrix_path = args.matrix_md if args.matrix_md.is_absolute() else repo_root / args.matrix_md
        output_repo_path = Path(repo_relative(matrix_path, repo_root))

    vectors = load_vectors(vectors_root)
    manifest = load_manifest(manifest_path)
    errors = validate(vectors, manifest)
    summary = build_summary(vectors, repo_root)

    if summary_path is not None:
        summary_path.parent.mkdir(parents=True, exist_ok=True)
        summary_path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")

    if matrix_path is not None:
        matrix = render_matrix_markdown(summary, output_repo_path)
        if args.check:
            try:
                old = matrix_path.read_text(encoding="utf-8")
            except FileNotFoundError:
                print(f"{matrix_path} does not exist", file=sys.stderr)
                return 1
            if old != matrix:
                print(f"{matrix_path} is out of date", file=sys.stderr)
                return 1
        else:
            matrix_path.parent.mkdir(parents=True, exist_ok=True)
            matrix_path.write_text(matrix, encoding="utf-8")

    print(f"FGFX conformance profile check: {summary['scene_count']} scenes")
    for profile, count in summary["profile_counts"].items():
        print(f"  {profile}: {count}")
    for tier, count in summary["tier_counts"].items():
        print(f"  {tier}: {count}")
    for group, count in summary["capability_group_counts"].items():
        print(f"  {group}: {count}")

    if errors:
        for error in errors:
            print(error, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
