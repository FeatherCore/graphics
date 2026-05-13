#!/usr/bin/env python3
"""Convert a small Wavefront OBJ mesh into an FGFX 3D vector JSON scene."""

from __future__ import annotations

import argparse
import json
import math
import re
import sys
from dataclasses import dataclass
from pathlib import Path


Vec3 = tuple[float, float, float]
Color = tuple[int, int, int, int]


@dataclass(frozen=True)
class ObjFace:
    vertices: list[int]
    material: str | None


@dataclass(frozen=True)
class ObjMesh:
    vertices: list[Vec3]
    faces: list[ObjFace]
    mtllibs: list[str]
    objects: list[str]
    groups: list[str]


def parse_color(value: str) -> Color:
    parts = [part.strip() for part in value.split(",")]
    if len(parts) not in (3, 4):
        raise argparse.ArgumentTypeError("color must be R,G,B or R,G,B,A")
    vals = [int(part, 0) for part in parts]
    if len(vals) == 3:
        vals.append(255)
    if any(v < 0 or v > 255 for v in vals):
        raise argparse.ArgumentTypeError("color channels must be in 0..255")
    return (vals[0], vals[1], vals[2], vals[3])


def parse_vec3(value: str) -> Vec3:
    parts = [part.strip() for part in value.split(",")]
    if len(parts) != 3:
        raise argparse.ArgumentTypeError("vector must be X,Y,Z")
    return (float(parts[0]), float(parts[1]), float(parts[2]))


def slugify(value: str) -> str:
    value = value.lower()
    value = re.sub(r"[^0-9a-zA-Z]+", "-", value)
    value = value.strip("-")
    if not value:
        return "model"
    if value[0].isdigit():
        return f"obj-{value}"
    return value


def resolve_obj_index(token: str, vertex_count: int, line_no: int) -> int:
    raw = token.split("/", 1)[0]
    if not raw:
        raise ValueError(f"line {line_no}: face vertex is missing position index")
    index = int(raw)
    if index > 0:
        resolved = index - 1
    else:
        resolved = vertex_count + index
    if resolved < 0 or resolved >= vertex_count:
        raise ValueError(f"line {line_no}: vertex index {index} is out of range")
    return resolved


def parse_obj(path: Path) -> ObjMesh:
    # 中文：这是刻意很小的 OBJ 子集转换器；忽略 vt/vn/s/l 不代表 renderer 不支持。
    # EN: This intentionally supports a small OBJ subset; ignoring vt/vn/s/l
    #     here is not a renderer capability statement.
    vertices: list[Vec3] = []
    faces: list[ObjFace] = []
    mtllibs: list[str] = []
    objects: list[str] = []
    groups: list[str] = []
    current_material: str | None = None

    with path.open("r", encoding="utf-8-sig") as f:
        for line_no, line in enumerate(f, start=1):
            stripped = line.strip()
            if not stripped or stripped.startswith("#"):
                continue
            fields = stripped.split()
            op = fields[0]
            if op == "v":
                if len(fields) < 4:
                    raise ValueError(f"line {line_no}: vertex needs x y z")
                vertices.append((float(fields[1]), float(fields[2]), float(fields[3])))
            elif op == "f":
                if len(fields) < 4:
                    raise ValueError(f"line {line_no}: face needs at least 3 vertices")
                indices = [
                    resolve_obj_index(token, len(vertices), line_no)
                    for token in fields[1:]
                ]
                faces.append(ObjFace(indices, current_material))
            elif op == "mtllib":
                mtllibs.extend(fields[1:])
            elif op == "usemtl":
                current_material = " ".join(fields[1:]) if len(fields) > 1 else None
            elif op == "o":
                if len(fields) > 1:
                    objects.append(" ".join(fields[1:]))
            elif op == "g":
                if len(fields) > 1:
                    groups.append(" ".join(fields[1:]))
            elif op in ("vt", "vn", "s", "l"):
                # Texture coordinates, authored normals, smoothing groups, and
                # lines are accepted syntactically, but this v1 converter emits
                # flat shaded triangle meshes from polygon faces only.
                continue
            else:
                continue

    if not vertices:
        raise ValueError("OBJ has no vertices")
    if not faces:
        raise ValueError("OBJ has no polygon faces")
    return ObjMesh(vertices, faces, mtllibs, objects, groups)


def sub(a: Vec3, b: Vec3) -> Vec3:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def dot(a: Vec3, b: Vec3) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a: Vec3, b: Vec3) -> Vec3:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def length(v: Vec3) -> float:
    return math.sqrt(dot(v, v))


def normalize(v: Vec3) -> Vec3:
    mag = length(v)
    if mag <= 1.0e-12:
        return (0.0, 0.0, 1.0)
    return (v[0] / mag, v[1] / mag, v[2] / mag)


def face_normal(points: list[Vec3], center: Vec3, flip_outward: bool) -> Vec3:
    normal = (0.0, 0.0, 0.0)
    for i in range(1, len(points) - 1):
        normal = cross(sub(points[i], points[0]), sub(points[i + 1], points[0]))
        if length(normal) > 1.0e-12:
            break
    normal = normalize(normal)
    if flip_outward:
        centroid = (
            sum(p[0] for p in points) / len(points),
            sum(p[1] for p in points) / len(points),
            sum(p[2] for p in points) / len(points),
        )
        if dot(normal, sub(centroid, center)) < 0.0:
            normal = (-normal[0], -normal[1], -normal[2])
    return normal


def rotation_matrix(rx_deg: float, ry_deg: float, rz_deg: float) -> list[list[float]]:
    rx = math.radians(rx_deg)
    ry = math.radians(ry_deg)
    rz = math.radians(rz_deg)
    cx, sx = math.cos(rx), math.sin(rx)
    cy, sy = math.cos(ry), math.sin(ry)
    cz, sz = math.cos(rz), math.sin(rz)

    mx = [
        [1.0, 0.0, 0.0],
        [0.0, cx, -sx],
        [0.0, sx, cx],
    ]
    my = [
        [cy, 0.0, sy],
        [0.0, 1.0, 0.0],
        [-sy, 0.0, cy],
    ]
    mz = [
        [cz, -sz, 0.0],
        [sz, cz, 0.0],
        [0.0, 0.0, 1.0],
    ]
    return mat3_mul(mz, mat3_mul(my, mx))


def mat3_mul(a: list[list[float]], b: list[list[float]]) -> list[list[float]]:
    return [
        [
            sum(a[row][k] * b[k][col] for k in range(3))
            for col in range(3)
        ]
        for row in range(3)
    ]


def mat3_apply(m: list[list[float]], v: Vec3) -> Vec3:
    return (
        m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2],
        m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2],
        m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2],
    )


def round_float(value: float) -> float:
    if abs(value) < 0.0000005:
        return 0.0
    return round(value, 6)


def build_vector(
    mesh: ObjMesh,
    *,
    source_path: Path,
    source_path_mode: str,
    name: str,
    width: int,
    height: int,
    fit: float,
    rotate: Vec3,
    color: Color,
    background: Color,
    ambient: Color,
    light_dir: Vec3,
    shading: str,
    flip_normals_outward: bool,
    smoke_checks: bool,
) -> dict:
    # 中文：生成的是软件 oracle vector 场景，不导入外部材质或贴图语义。
    # EN: The output is a software-oracle vector scene; external material/texture
    #     semantics are not imported.
    mins = [min(v[i] for v in mesh.vertices) for i in range(3)]
    maxs = [max(v[i] for v in mesh.vertices) for i in range(3)]
    center = tuple((mins[i] + maxs[i]) * 0.5 for i in range(3))
    centered = [sub(v, center) for v in mesh.vertices]
    rot = rotation_matrix(*rotate)
    rotated = [mat3_apply(rot, v) for v in centered]
    radius = max(length(v) for v in rotated)
    if radius <= 1.0e-12:
        raise ValueError("OBJ vertices collapse to a single point")
    scale = fit / radius
    positions = [
        (v[0] * scale, v[1] * scale, v[2] * scale)
        for v in rotated
    ]
    object_center = (0.0, 0.0, 0.0)

    vertices: list[list[object]] = []
    indices: list[int] = []
    triangles = 0
    max_face_vertices = 0
    materials = sorted({face.material for face in mesh.faces if face.material})
    if source_path_mode == "none":
        source_ref = None
    elif source_path_mode == "absolute":
        source_ref = str(source_path)
    else:
        source_ref = source_path.name

    for face in mesh.faces:
        # 中文：多边形按 fan triangulation 稳定展开，便于 golden 可重复。
        # EN: Polygons are expanded with stable fan triangulation for repeatable
        #     goldens.
        if len(face.vertices) < 3:
            continue
        points = [positions[index] for index in face.vertices]
        normal = face_normal(points, object_center, flip_normals_outward)
        base = len(vertices)
        for point in points:
            vertices.append([
                round_float(point[0]),
                round_float(point[1]),
                round_float(point[2]),
                1.0,
                0.0,
                0.0,
                list(color),
                [
                    round_float(normal[0]),
                    round_float(normal[1]),
                    round_float(normal[2]),
                ],
            ])
        for i in range(1, len(points) - 1):
            indices.extend([base, base + i, base + i + 1])
            triangles += 1
        max_face_vertices = max(max_face_vertices, len(points))

    if not indices:
        raise ValueError("OBJ produced no triangles")

    checks: list[dict] = []
    if smoke_checks:
        checks = [
            {"pixel": [5, 5], "rgba": list(background)},
            {
                "pixel_not": [width // 2, height // 2],
                "rgba": list(background),
            },
            {"depth_less_than": [width // 2, height // 2, 1.0]},
        ]

    vector = {
        "name": name,
        "profile": "fgfx-3d",
        "source": {
            "kind": "wavefront-obj",
            "obj_vertices": len(mesh.vertices),
            "obj_faces": len(mesh.faces),
            "obj_materials": materials,
            "mtllibs": mesh.mtllibs,
            "generated_vertices": len(vertices),
            "triangles": triangles,
            "max_face_vertices": max_face_vertices,
            "normal_policy": (
                "flat-outward" if flip_normals_outward else "flat-authored-winding"
            ),
        },
        "target": {
            "width": width,
            "height": height,
            "format": "RGBA8888",
            "depth": True,
        },
        "materials": {
            "obj_material": {
                "mode": "solid_color",
                "base_color": list(color),
                "shading": shading,
            }
        },
        "meshes": {
            "obj_mesh": {
                "primitive": "triangles",
                "index_type": "u32",
                "vertices": vertices,
                "indices": indices,
            }
        },
        "commands": [
            {
                "op": "clear",
                "color": list(background),
                "depth": 1.0,
            },
            {
                "op": "draw_mesh_material",
                "mesh": "obj_mesh",
                "material": "obj_material",
                "mvp": "identity",
                "cull": "none",
                "depth_func": "less",
                "depth_write": True,
                "blend": "replace",
                "ambient_light": list(ambient),
                "lights": [
                    {
                        "type": "directional",
                        "direction": [
                            round_float(light_dir[0]),
                            round_float(light_dir[1]),
                            round_float(light_dir[2]),
                        ],
                        "color": [255, 255, 255, 255],
                    }
                ],
            },
        ],
        "checks": checks,
    }
    if source_ref is not None:
        vector["source"]["path"] = source_ref
    return vector


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Convert a Wavefront OBJ polygon mesh to an FGFX 3D vector JSON scene."
    )
    parser.add_argument("obj", type=Path, help="input Wavefront OBJ file")
    parser.add_argument(
        "-o", "--output", type=Path, required=True, help="output vector JSON path"
    )
    parser.add_argument("--name", help="vector scene name")
    parser.add_argument(
        "--source-path",
        choices=("basename", "absolute", "none"),
        default="basename",
        help="how to record the OBJ source path in generated metadata",
    )
    parser.add_argument("--width", type=int, default=128, help="target width")
    parser.add_argument("--height", type=int, default=128, help="target height")
    parser.add_argument(
        "--fit",
        type=float,
        default=0.82,
        help="normalized object radius in clip space",
    )
    parser.add_argument(
        "--rotate-deg",
        type=parse_vec3,
        default=(18.0, -28.0, 0.0),
        metavar="X,Y,Z",
        help="pre-normalization Euler rotation in degrees",
    )
    parser.add_argument(
        "--color",
        type=parse_color,
        default=(180, 170, 135, 255),
        metavar="R,G,B,A",
        help="solid material color",
    )
    parser.add_argument(
        "--background",
        type=parse_color,
        default=(8, 10, 14, 255),
        metavar="R,G,B,A",
        help="clear color",
    )
    parser.add_argument(
        "--ambient",
        type=parse_color,
        default=(32, 32, 32, 255),
        metavar="R,G,B,A",
        help="ambient light color",
    )
    parser.add_argument(
        "--light-dir",
        type=parse_vec3,
        default=(0.25, 0.35, 1.0),
        metavar="X,Y,Z",
        help="directional light vector",
    )
    parser.add_argument(
        "--shading",
        choices=("unlit", "lambert"),
        default="lambert",
        help="FGFX material shading mode",
    )
    parser.add_argument(
        "--keep-authored-winding-normals",
        action="store_true",
        help="do not flip generated face normals away from object center",
    )
    parser.add_argument(
        "--no-smoke-checks",
        action="store_true",
        help="omit generated corner/background, center pixel, and depth checks",
    )
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if args.width <= 0 or args.height <= 0:
        print("width and height must be positive", file=sys.stderr)
        return 2
    if args.fit <= 0.0 or args.fit > 1.0:
        print("fit must be in the range (0, 1]", file=sys.stderr)
        return 2

    try:
        mesh = parse_obj(args.obj)
        name = args.name or f"3d-obj-{slugify(args.obj.stem)}"
        vector = build_vector(
            mesh,
            source_path=args.obj,
            source_path_mode=args.source_path,
            name=name,
            width=args.width,
            height=args.height,
            fit=args.fit,
            rotate=args.rotate_deg,
            color=args.color,
            background=args.background,
            ambient=args.ambient,
            light_dir=normalize(args.light_dir),
            shading=args.shading,
            flip_normals_outward=not args.keep_authored_winding_normals,
            smoke_checks=not args.no_smoke_checks,
        )
        if args.output.parent:
            args.output.parent.mkdir(parents=True, exist_ok=True)
        with args.output.open("w", encoding="utf-8") as f:
            json.dump(vector, f, indent=2)
            f.write("\n")
    except (OSError, ValueError) as err:
        print(f"fgfx_obj_to_vector: {err}", file=sys.stderr)
        return 1

    source = vector["source"]
    print(
        "Converted "
        f"{source['obj_vertices']} OBJ vertices, {source['obj_faces']} faces "
        f"({source['triangles']} triangles) -> "
        f"{source['generated_vertices']} FGFX vertices"
    )
    print(f"Wrote {args.output}")
    if source["mtllibs"]:
        print("Note: mtllib references are recorded but not loaded in this v1 converter.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
