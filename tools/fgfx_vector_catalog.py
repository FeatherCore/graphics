#!/usr/bin/env python3
"""Generate a Markdown catalog for FGFX shared vector scenes."""

from __future__ import annotations

import argparse
import json
import os
import sys
from collections import Counter
from pathlib import Path

from fgfx_profile_check import (
    CAPABILITY_GROUP_DESCRIPTIONS,
    CAPABILITY_GROUP_ORDER,
    PROFILE_TIER_DESCRIPTIONS,
    TIER_ORDER,
    derive_capability_groups,
    derive_tiers,
)


TOKEN_WORDS = {
    "2d": "2D",
    "3d": "3D",
    "a8": "A8",
    "api": "API",
    "argb": "ARGB",
    "cpu": "CPU",
    "gpu": "GPU",
    "mvp": "MVP",
    "obj": "OBJ",
    "rgb565": "RGB565",
    "rgba": "RGBA",
    "rgba8888": "RGBA8888",
    "u16": "u16",
    "u32": "u32",
    "uv": "UV",
}


def load_vectors(root: Path) -> list[tuple[Path, dict]]:
    # 中文：catalog 的唯一源是 committed vector JSON，不从 golden PPM 反推。
    # EN: The catalog source of truth is committed vector JSON, not generated
    #     golden pixels.
    vectors: list[tuple[Path, dict]] = []
    for path in sorted(root.rglob("*.json")):
        with path.open("r", encoding="utf-8") as f:
            vectors.append((path, json.load(f)))
    return vectors


def load_manifest(path: Path | None) -> dict[str, dict]:
    if path is None:
        return {}
    with path.open("r", encoding="utf-8") as f:
        manifest = json.load(f)
    return {scene["name"]: scene for scene in manifest.get("scenes", [])}


def vector_commands(vector: dict) -> list[dict]:
    if "passes" not in vector:
        return vector.get("commands", [])
    commands: list[dict] = []
    for render_pass in vector.get("passes", []):
        commands.extend(render_pass.get("commands", []))
    return commands


def ordered_unique(values: list[str]) -> list[str]:
    out: list[str] = []
    seen: set[str] = set()
    for value in values:
        if value not in seen:
            out.append(value)
            seen.add(value)
    return out


def scene_phrase(name: str) -> str:
    tokens = name.split("-")
    words = [TOKEN_WORDS.get(token, token) for token in tokens]
    return " ".join(words)


def profile_label(vector: dict) -> str:
    return str(vector.get("profile", "unknown"))


def tier_label(vector: dict) -> str:
    tiers = derive_tiers(vector)
    return ", ".join(tiers) if tiers else "-"


def target_label(vector: dict, manifest_scene: dict | None) -> str:
    target = vector.get("target", {})
    width = target.get("width", manifest_scene.get("width") if manifest_scene else "?")
    height = target.get("height", manifest_scene.get("height") if manifest_scene else "?")
    fmt = target.get("format", "RGBA8888")
    return f"{width}x{height} {fmt}"


def coverage_label(vector: dict) -> str:
    # 中文：这只是人读摘要，不能作为测试覆盖 gate 的来源。
    # EN: This is a human-readable summary and must not become a coverage gate.
    name = str(vector.get("name", "unnamed"))
    phrase = scene_phrase(name)
    traits: list[str] = []
    if "passes" in vector:
        traits.append("ordered multi-pass feedback")
    if vector.get("render_targets"):
        traits.append("render-target resources")
    if vector.get("meshes"):
        traits.append("mesh resources")
    if vector.get("vertex_arrays"):
        traits.append("vertex-array inputs")
    if vector.get("materials"):
        traits.append("fixed-function materials")
    if vector.get("textures"):
        traits.append("texture resources")
    if vector.get("resources"):
        traits.append("2D surface resources")

    if traits:
        return f"Covers {phrase} with {', '.join(traits)}."
    return f"Covers {phrase}."


def data_label(vector: dict) -> str:
    commands = vector_commands(vector)
    ops = ordered_unique([str(command.get("op", "unknown")) for command in commands])
    parts: list[str] = []
    if ops:
        parts.append("ops: " + ", ".join(ops))

    data_counts = []
    for key, label in (
        ("resources", "resources"),
        ("render_targets", "render targets"),
        ("meshes", "meshes"),
        ("textures", "textures"),
        ("materials", "materials"),
        ("vertex_arrays", "vertex arrays"),
    ):
        values = vector.get(key)
        if values:
            data_counts.append(f"{label}: {len(values)}")
    if "passes" in vector:
        data_counts.append(f"passes: {len(vector.get('passes', []))}")
    if data_counts:
        parts.append("; ".join(data_counts))
    return "; ".join(parts) if parts else "-"


def checks_label(vector: dict) -> str:
    checks = vector.get("checks", [])
    counter: Counter[str] = Counter()
    for check in checks:
        if not isinstance(check, dict):
            continue
        if "pixel" in check and "rgba" in check:
            counter["pixel"] += 1
        if "pixel_not" in check and "rgba" in check:
            counter["pixel_not"] += 1
        if "pixel" in check and "approx" in check:
            counter["pixel_approx"] += 1
        if "depth_less_than" in check:
            counter["depth_less_than"] += 1
        if "stencil_equals" in check:
            counter["stencil_equals"] += 1
    if not counter:
        return "-"
    return ", ".join(f"{key}: {counter[key]}" for key in sorted(counter))


def md_cell(value: str) -> str:
    return value.replace("|", "\\|").replace("\n", " ")


def md_link(label: str, path: Path) -> str:
    return f"[{md_cell(label)}]({path.as_posix()})"


def repo_relative(path: Path, repo_root: Path) -> Path:
    absolute = path if path.is_absolute() else repo_root / path
    return absolute.resolve().relative_to(repo_root)


def markdown_path(repo_path: Path, output_repo_path: Path | None) -> Path:
    if output_repo_path is None:
        return repo_path
    start = output_repo_path.parent
    return Path(os.path.relpath(repo_path, start=start))


def render_catalog(
    vectors_root: Path,
    manifest_path: Path | None,
    repo_root: Path,
    output_repo_path: Path | None,
) -> str:
    # 中文：Markdown 输出是派生文档；真正的语义仍在 vector/manifest。
    # EN: Markdown output is derived documentation; vector/manifest data remains
    #     the semantic source.
    vectors = load_vectors(vectors_root)
    manifest = load_manifest(manifest_path)
    profile_counts = Counter(profile_label(vector) for _, vector in vectors)
    tier_counts = Counter()
    capability_counts = Counter()
    for _, vector in vectors:
        tier_counts.update(derive_tiers(vector))
        capability_counts.update(derive_capability_groups(vector))
    missing_golden = [
        str(vector.get("name", "unnamed"))
        for _, vector in vectors
        if str(vector.get("name", "unnamed")) not in manifest
    ]

    lines: list[str] = [
        "# FGFX Vector Catalog",
        "",
        "This catalog is generated from `tests/vectors/**/*.json` and",
        "`tests/golden/manifest.json`. It describes every committed shared",
        "software-oracle scene at the vector level; pixel correctness remains",
        "defined by the committed golden PPM/hash manifest.",
        "",
        "中文：本目录由共享 vector JSON 和 golden manifest 生成，用于说明",
        "当前提交的软件 oracle 场景；像素正确性仍以已提交的 PPM/hash manifest",
        "为准，而不是由本文档重新定义。",
        "",
        "Regenerate after adding or editing vectors:",
        "",
        "```sh",
        "python3 tools/fgfx_vector_catalog.py \\",
        "  --input tests/vectors \\",
        "  --manifest tests/golden/manifest.json \\",
        "  --output docs/FGFX_VECTOR_CATALOG.md",
        "```",
        "",
        f"Total scenes: {len(vectors)}",
        "",
        "Profile counts:",
        "",
    ]
    for profile, count in sorted(profile_counts.items()):
        lines.append(f"- `{profile}`: {count}")
    lines.extend([
        "",
        "Derived conformance tier counts:",
        "",
    ])
    for tier in TIER_ORDER:
        lines.append(
            f"- `{tier}`: {tier_counts[tier]} - {PROFILE_TIER_DESCRIPTIONS[tier]}"
        )
    lines.extend([
        "",
        "Capability group counts:",
        "",
    ])
    for group in CAPABILITY_GROUP_ORDER:
        lines.append(
            f"- `{group}`: {capability_counts[group]} - {CAPABILITY_GROUP_DESCRIPTIONS[group]}"
        )
    if missing_golden:
        lines.extend([
            "",
            "Scenes missing from the golden manifest:",
            "",
        ])
        for name in missing_golden:
            lines.append(f"- `{name}`")
    lines.extend([
        "",
        "| Scene | Profile | Tiers | Vector | Target | Coverage | Ops/Data | Checks | Golden |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- |",
    ])

    def sort_key(item: tuple[Path, dict]) -> tuple[str, str, str]:
        path, vector = item
        return (profile_label(vector), path.parent.name, str(vector.get("name", "")))

    for path, vector in sorted(vectors, key=sort_key):
        name = str(vector.get("name", path.stem))
        rel_path = repo_relative(path, repo_root)
        manifest_scene = manifest.get(name)
        golden = "-"
        if manifest_scene and manifest_scene.get("ppm"):
            golden_path = Path("tests/golden") / str(manifest_scene["ppm"])
            golden = md_link(str(manifest_scene["ppm"]), markdown_path(golden_path, output_repo_path))
        row = [
            f"`{md_cell(name)}`",
            f"`{md_cell(profile_label(vector))}`",
            md_cell(tier_label(vector)),
            md_link(rel_path.as_posix(), markdown_path(rel_path, output_repo_path)),
            md_cell(target_label(vector, manifest_scene)),
            md_cell(coverage_label(vector)),
            md_cell(data_label(vector)),
            md_cell(checks_label(vector)),
            golden,
        ]
        lines.append("| " + " | ".join(row) + " |")

    lines.append("")
    return "\n".join(lines)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, default=Path("tests/vectors"))
    parser.add_argument("--manifest", type=Path, default=Path("tests/golden/manifest.json"))
    parser.add_argument("--output", type=Path, default=None)
    parser.add_argument("--repo-root", type=Path, default=Path("."))
    parser.add_argument(
        "--check",
        action="store_true",
        help="fail if --output does not already match generated content",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    repo_root = args.repo_root.resolve()
    vectors_root = args.input if args.input.is_absolute() else repo_root / args.input
    manifest_path = args.manifest if args.manifest.is_absolute() else repo_root / args.manifest
    output_path = None
    output_repo_path = None
    if args.output is not None:
        output_path = args.output if args.output.is_absolute() else repo_root / args.output
        output_repo_path = repo_relative(output_path, repo_root)

    content = render_catalog(vectors_root, manifest_path, repo_root, output_repo_path)

    if output_path is None:
        sys.stdout.write(content)
        return 0

    if args.check:
        try:
            old = output_path.read_text(encoding="utf-8")
        except FileNotFoundError:
            print(f"{output_path} does not exist", file=sys.stderr)
            return 1
        if old != content:
            print(f"{output_path} is out of date", file=sys.stderr)
            return 1
        return 0

    output_path.parent.mkdir(parents=True, exist_ok=True)
    output_path.write_text(content, encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
