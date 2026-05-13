#!/usr/bin/env python3
"""Regression test for the OBJ-to-FGFX vector adapter."""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path


SCENE = "3d-obj-truncated-icosahedron"
BACKGROUND = [8, 10, 14, 255]
BASE_COLOR = [180, 170, 135, 255]
AMBIENT = [32, 32, 32, 255]
LIGHT_DIR = [0.229658, 0.321521, 0.91863]


def run(cmd: list[str]) -> None:
    subprocess.run(cmd, check=True)


def expect(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def load_json(path: Path) -> dict:
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def assert_vector_contract(vector: dict) -> None:
    # 中文：这里检查转换出的 vector schema 稳定性，不比较 golden pixel。
    # EN: This checks converted vector schema stability, not golden pixels.
    source = vector["source"]
    target = vector["target"]
    mesh = vector["meshes"]["obj_mesh"]
    material = vector["materials"]["obj_material"]
    draw = vector["commands"][1]

    expect(vector["name"] == SCENE, "scene name mismatch")
    expect(vector["profile"] == "fgfx-3d", "profile mismatch")
    expect(
        target == {
            "width": 160,
            "height": 160,
            "format": "RGBA8888",
            "depth": True,
        },
        "target mismatch",
    )

    expect(source["kind"] == "wavefront-obj", "source kind mismatch")
    expect(source["path"] == "truncated_icosahedron.obj", "source path mismatch")
    expect(source["obj_vertices"] == 60, "source vertex count mismatch")
    expect(source["obj_faces"] == 32, "source face count mismatch")
    expect(source["generated_vertices"] == 180, "generated vertex count mismatch")
    expect(source["triangles"] == 116, "triangle count mismatch")
    expect(source["max_face_vertices"] == 6, "max face vertex count mismatch")
    expect(source["normal_policy"] == "flat-outward", "normal policy mismatch")
    expect(source["obj_materials"] == ["\u6750\u8d28"], "material record mismatch")
    expect(
        source["mtllibs"] == ["./A6_\u622a\u89d2\u4e8c\u5341\u9762\u4f53.mtl"],
        "mtllib record mismatch",
    )

    expect(material["mode"] == "solid_color", "material mode mismatch")
    expect(material["base_color"] == BASE_COLOR, "material base color mismatch")
    expect(material["shading"] == "lambert", "material shading mismatch")

    expect(mesh["primitive"] == "triangles", "mesh primitive mismatch")
    expect(mesh["index_type"] == "u32", "mesh index type mismatch")
    expect(len(mesh["vertices"]) == 180, "mesh vertex array length mismatch")
    expect(len(mesh["indices"]) == 348, "mesh index array length mismatch")

    expect(
        vector["commands"][0] == {"op": "clear", "color": BACKGROUND, "depth": 1.0},
        "clear command mismatch",
    )
    expect(draw["op"] == "draw_mesh_material", "draw op mismatch")
    expect(draw["material"] == "obj_material", "draw material mismatch")
    expect(draw["mesh"] == "obj_mesh", "draw mesh mismatch")
    expect(draw["ambient_light"] == AMBIENT, "ambient light mismatch")
    expect(draw["lights"][0]["type"] == "directional", "light type mismatch")
    expect(draw["lights"][0]["direction"] == LIGHT_DIR, "light direction mismatch")

    expect(
        vector["checks"] == [
            {"pixel": [5, 5], "rgba": BACKGROUND},
            {"pixel_not": [80, 80], "rgba": BACKGROUND},
            {"depth_less_than": [80, 80, 1.0]},
        ],
        "smoke checks mismatch",
    )


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, required=True)
    parser.add_argument("--work-dir", type=Path, required=True)
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    root = args.root.resolve()
    work_dir = args.work_dir.resolve()
    fixture = root / "tests" / "fixtures" / "obj" / "truncated_icosahedron.obj"
    converter = root / "tools" / "fgfx_obj_to_vector.py"
    codegen = root / "tools" / "fgfx_vector_codegen.py"

    shutil.rmtree(work_dir, ignore_errors=True)
    vector_dir = work_dir / "vectors"
    vector_dir.mkdir(parents=True)
    vector_path = vector_dir / "obj_truncated_icosahedron.json"

    run([
        sys.executable,
        str(converter),
        str(fixture),
        "--output",
        str(vector_path),
        "--name",
        SCENE,
        "--width",
        "160",
        "--height",
        "160",
    ])
    assert_vector_contract(load_json(vector_path))

    generated_dir = work_dir / "generated"
    for lang, suffix in (
        ("clang", "c"),
        ("rust", "rs"),
        ("clang-scenes", "c"),
        ("rust-scenes", "rs"),
    ):
        run([
            sys.executable,
            str(codegen),
            "--lang",
            lang,
            "--input",
            str(vector_dir),
            "--output",
            str(generated_dir / f"{lang}.{suffix}"),
        ])

    print("OBJ vector adapter fixture test passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
