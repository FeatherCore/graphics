#!/usr/bin/env python3
"""Generate FGFX Clang/C and Rust tests/scenes from JSON vector files."""

from __future__ import annotations

import argparse
import json
import re
import struct
from pathlib import Path


def load_vectors(root: Path) -> list[tuple[Path, dict]]:
    # 中文：所有生成代码都从 shared vector JSON 派生，避免 C/Rust 场景分叉。
    # EN: All generated code is derived from shared vector JSON so C/Rust scenes
    #     do not drift apart.
    vectors = []
    for path in sorted(root.rglob("*.json")):
        with path.open("r", encoding="utf-8") as f:
            vectors.append((path, json.load(f)))
    return vectors


def ident(name: str) -> str:
    out = re.sub(r"[^0-9A-Za-z_]+", "_", name).strip("_").lower()
    if not out:
        out = "vector"
    if out[0].isdigit():
        out = f"v_{out}"
    return out


def vector_commands(vector: dict) -> list[dict]:
    # 中文：单 pass 与 frame-graph vector 使用同一命令展开逻辑，方便统计/生成一致。
    # EN: Single-pass and frame-graph vectors share one command-flattening path
    #     for consistent generation and accounting.
    if "passes" not in vector:
        return vector.get("commands", [])
    commands: list[dict] = []
    for render_pass in vector.get("passes", []):
        commands.extend(render_pass.get("commands", []))
    return commands


def has_layers(vector: dict) -> bool:
    return any(command.get("op") in ("begin_layer", "end_layer")
               for command in vector_commands(vector))


def pass_has_layers(render_pass: dict) -> bool:
    return any(command.get("op") in ("begin_layer", "end_layer")
               for command in render_pass.get("commands", []))


def color_c(values: list[int]) -> str:
    return f"rgba({values[0]}, {values[1]}, {values[2]}, {values[3]})"


def color_rs(values: list[int]) -> str:
    return f"Color::rgba({values[0]}, {values[1]}, {values[2]}, {values[3]})"


def format_c(value: str) -> str:
    return {
        "RGBA8888": "FGFX_FORMAT_RGBA8888",
        "ARGB8888": "FGFX_FORMAT_ARGB8888",
        "RGB565": "FGFX_FORMAT_RGB565",
        "A8": "FGFX_FORMAT_A8",
    }[value]


def format_rs(value: str) -> str:
    return {
        "RGBA8888": "Format::Rgba8888",
        "ARGB8888": "Format::Argb8888",
        "RGB565": "Format::Rgb565",
        "A8": "Format::A8",
    }[value]


def bpp(value: str) -> int:
    return {
        "RGBA8888": 4,
        "ARGB8888": 4,
        "RGB565": 2,
        "A8": 1,
    }[value]


def rgb565(r: int, g: int, b: int) -> int:
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)


def resource_bytes(resource: dict) -> list[int]:
    # 中文：资源像素在生成阶段按目标 format 固化，golden 不依赖运行时解析。
    # EN: Resource pixels are materialized by format at generation time, so
    #     goldens do not depend on runtime parsing.
    fmt = resource["format"]
    width = int(resource["width"])
    height = int(resource["height"])
    count = width * height

    if "values" in resource:
        values = resource["values"]
        if len(values) != count:
            raise ValueError("resource values length does not match size")
        return [int(v) & 0xFF for v in values]

    pixels = resource.get("pixels")
    if pixels is None:
        pixels = [[0, 0, 0, 0] for _ in range(count)]
    if len(pixels) != count:
        raise ValueError("resource pixels length does not match size")

    out: list[int] = []
    for px in pixels:
        r, g, b, a = [int(v) & 0xFF for v in px]
        if fmt == "RGBA8888":
            out.extend([r, g, b, a])
        elif fmt == "ARGB8888":
            out.extend([a, r, g, b])
        elif fmt == "RGB565":
            packed = rgb565(r, g, b)
            out.extend([packed & 0xFF, (packed >> 8) & 0xFF])
        elif fmt == "A8":
            out.append(a)
        else:
            raise ValueError(f"unsupported resource format {fmt}")
    return out


def bytes_initializer(values: list[int], indent: str) -> list[str]:
    lines = []
    for i in range(0, len(values), 12):
        chunk = ", ".join(f"{v}u" for v in values[i:i + 12])
        lines.append(f"{indent}{chunk},")
    return lines


def resource_var(name: str) -> str:
    return f"res_{ident(name)}"


def mesh_var(name: str) -> str:
    return f"mesh_{ident(name)}"


def vertex_array_var(name: str) -> str:
    return f"va_{ident(name)}"


def texture_var(name: str) -> str:
    return f"tex_{ident(name)}"


def material_var(name: str) -> str:
    return f"mat_{ident(name)}"


def rt_var(name: str) -> str:
    return f"rt_{ident(name)}"


def surface_c(name: str, resources: dict, render_targets: dict) -> str:
    if name in resources:
        return resource_var(name)
    if name in render_targets:
        return rt_var(name)
    raise ValueError(f"unknown surface {name}")


def surface_rs(name: str, resources: dict, render_targets: dict) -> str:
    if name in resources:
        return resource_var(name)
    if name in render_targets:
        return rt_var(name)
    raise ValueError(f"unknown surface {name}")


def blend_c(value: str | None) -> str:
    return {
        None: "FGFX_BLEND_REPLACE",
        "replace": "FGFX_BLEND_REPLACE",
        "src_over": "FGFX_BLEND_SRC_OVER",
        "add": "FGFX_BLEND_ADD",
    }[value]


def blend_rs(value: str | None) -> str:
    return {
        None: "Blend::Replace",
        "replace": "Blend::Replace",
        "src_over": "Blend::SrcOver",
        "add": "Blend::Add",
    }[value]


def stroke_cap_c(value: str | None) -> str:
    return {
        None: "FGFX_STROKE_CAP_BUTT",
        "butt": "FGFX_STROKE_CAP_BUTT",
        "square": "FGFX_STROKE_CAP_SQUARE",
        "round": "FGFX_STROKE_CAP_ROUND",
    }[value]


def stroke_cap_rs(value: str | None) -> str:
    return {
        None: "StrokeCap::Butt",
        "butt": "StrokeCap::Butt",
        "square": "StrokeCap::Square",
        "round": "StrokeCap::Round",
    }[value]


def stroke_join_c(value: str | None) -> str:
    return {
        None: "FGFX_STROKE_JOIN_MITER",
        "miter": "FGFX_STROKE_JOIN_MITER",
        "bevel": "FGFX_STROKE_JOIN_BEVEL",
        "round": "FGFX_STROKE_JOIN_ROUND",
    }[value]


def stroke_join_rs(value: str | None) -> str:
    return {
        None: "StrokeJoin::Miter",
        "miter": "StrokeJoin::Miter",
        "bevel": "StrokeJoin::Bevel",
        "round": "StrokeJoin::Round",
    }[value]


def stroke_style_values(value: dict | None) -> dict:
    style = value or {}
    dash = [int(v) for v in style.get("dash", [])]
    if len(dash) > 16:
        raise ValueError("stroke dash pattern is too long")
    return {
        "thickness": int(style.get("thickness", 1)),
        "cap": style.get("cap"),
        "join": style.get("join"),
        "miter_limit": int(style.get("miter_limit", 4)),
        "dash": dash,
        "dash_phase": int(style.get("dash_phase", 0)),
    }


def stroke_style_c(value: dict | None) -> str:
    style = stroke_style_values(value)
    dash = style["dash"] + [0] * (16 - len(style["dash"]))
    dash_values = ", ".join(str(v) for v in dash)
    return (
        "(fgfx_stroke_style_t){"
        f"{style['thickness']}, {stroke_cap_c(style['cap'])}, "
        f"{stroke_join_c(style['join'])}, {style['miter_limit']}, "
        f"{{{dash_values}}}, {len(style['dash'])}u, {style['dash_phase']}"
        "}"
    )


def stroke_style_rs(value: dict | None) -> str:
    style = stroke_style_values(value)
    dash = style["dash"] + [0] * (16 - len(style["dash"]))
    dash_values = ", ".join(str(v) for v in dash)
    return (
        "StrokeStyle { "
        f"thickness: {style['thickness']}, cap: {stroke_cap_rs(style['cap'])}, "
        f"join: {stroke_join_rs(style['join'])}, miter_limit: {style['miter_limit']}, "
        f"dash: [{dash_values}], dash_count: {len(style['dash'])}, "
        f"dash_phase: {style['dash_phase']} "
        "}"
    )


def corner_radii_values(value) -> list[int]:
    if value is None:
        return [0, 0, 0, 0]
    if isinstance(value, list) and len(value) == 4:
        return [int(v) for v in value]
    if isinstance(value, dict):
        return [
            int(value.get("top_left", 0)),
            int(value.get("top_right", 0)),
            int(value.get("bottom_right", 0)),
            int(value.get("bottom_left", 0)),
        ]
    radius = int(value)
    return [radius, radius, radius, radius]


def corner_radii_c(value) -> str:
    vals = corner_radii_values(value)
    return "(fgfx_corner_radii_t){" + ", ".join(str(v) for v in vals) + "}"


def corner_radii_rs(value) -> str:
    vals = corner_radii_values(value)
    fields = ("top_left", "top_right", "bottom_right", "bottom_left")
    return "CornerRadii { " + ", ".join(f"{k}: {v}" for k, v in zip(fields, vals)) + " }"


def transform_values(value) -> list[int]:
    if value is None or value == "identity":
        return [1 << 16, 0, 0, 0, 1 << 16, 0]
    if isinstance(value, dict):
        return [int(value[k]) for k in ("m00", "m01", "m02", "m10", "m11", "m12")]
    if isinstance(value, list) and len(value) == 6:
        return [int(v) for v in value]
    raise ValueError("transform must be identity, object, or 6-value list")


def transform_c(value) -> str:
    vals = transform_values(value)
    return "{" + ", ".join(str(v) for v in vals) + "}"


def transform_rs(value) -> str:
    vals = transform_values(value)
    keys = ("m00", "m01", "m02", "m10", "m11", "m12")
    fields = ", ".join(f"{k}: {v}" for k, v in zip(keys, vals))
    return f"Transform2d {{ {fields} }}"


def primitive_c(value: str) -> str:
    return {
        "points": "FGFX_PRIMITIVE_POINTS",
        "lines": "FGFX_PRIMITIVE_LINES",
        "triangles": "FGFX_PRIMITIVE_TRIANGLES",
        "triangle_strip": "FGFX_PRIMITIVE_TRIANGLE_STRIP",
    }[value]


def primitive_rs(value: str) -> str:
    return {
        "points": "Primitive::Points",
        "lines": "Primitive::Lines",
        "triangles": "Primitive::Triangles",
        "triangle_strip": "Primitive::TriangleStrip",
    }[value]


def material_mode_c(value: str) -> str:
    return {
        "vertex_color": "FGFX_MATERIAL_VERTEX_COLOR",
        "solid_color": "FGFX_MATERIAL_SOLID_COLOR",
        "textured": "FGFX_MATERIAL_TEXTURED",
        "textured_vertex_color": "FGFX_MATERIAL_TEXTURED_VERTEX_COLOR",
    }[value]


def material_mode_rs(value: str) -> str:
    return {
        "vertex_color": "MaterialMode::VertexColor",
        "solid_color": "MaterialMode::SolidColor",
        "textured": "MaterialMode::Textured",
        "textured_vertex_color": "MaterialMode::TexturedVertexColor",
    }[value]


def material_shading_c(value: str | None) -> str:
    return {
        None: "FGFX_MATERIAL_SHADING_UNLIT",
        "unlit": "FGFX_MATERIAL_SHADING_UNLIT",
        "lambert": "FGFX_MATERIAL_SHADING_LAMBERT",
    }[value]


def material_shading_rs(value: str | None) -> str:
    return {
        None: "MaterialShading::Unlit",
        "unlit": "MaterialShading::Unlit",
        "lambert": "MaterialShading::Lambert",
    }[value]


def light_type_c(value: str) -> str:
    return {
        "directional": "FGFX_LIGHT_DIRECTIONAL",
        "point": "FGFX_LIGHT_POINT",
    }[value]


def light_type_rs(value: str) -> str:
    return {
        "directional": "LightType::Directional",
        "point": "LightType::Point",
    }[value]


def vertex_normal(v) -> list[float]:
    if len(v) > 7:
        return [float(v[7][0]), float(v[7][1]), float(v[7][2])]
    return [0.0, 0.0, 1.0]


def vertex_c(v) -> str:
    c = v[6]
    n = vertex_normal(v)
    return (
        f"{{{v[0]}f, {v[1]}f, {v[2]}f, {v[3]}f, {v[4]}f, {v[5]}f, "
        f"{{{c[0]}, {c[1]}, {c[2]}, {c[3]}}}, "
        f"{n[0]}f, {n[1]}f, {n[2]}f}}"
    )


def vertex_rs(v) -> str:
    c = v[6]
    n = vertex_normal(v)
    return (
        f"Vertex {{ x: {v[0]}f32, y: {v[1]}f32, z: {v[2]}f32, "
        f"w: {v[3]}f32, u: {v[4]}f32, v: {v[5]}f32, color: {color_rs(c)}, "
        f"normal_x: {n[0]}f32, normal_y: {n[1]}f32, normal_z: {n[2]}f32 }}"
    )


def cull_c(value: str | None) -> str:
    return {
        None: "FGFX_CULL_NONE",
        "none": "FGFX_CULL_NONE",
        "back": "FGFX_CULL_BACK",
        "front": "FGFX_CULL_FRONT",
    }[value]


def cull_rs(value: str | None) -> str:
    return {
        None: "Cull::None",
        "none": "Cull::None",
        "back": "Cull::Back",
        "front": "Cull::Front",
    }[value]


def depth_c(value: str | None) -> str:
    return {
        None: "FGFX_DEPTH_ALWAYS",
        "always": "FGFX_DEPTH_ALWAYS",
        "less": "FGFX_DEPTH_LESS",
        "lequal": "FGFX_DEPTH_LEQUAL",
        "equal": "FGFX_DEPTH_EQUAL",
        "not_equal": "FGFX_DEPTH_NOTEQUAL",
        "greater": "FGFX_DEPTH_GREATER",
        "gequal": "FGFX_DEPTH_GEQUAL",
    }[value]


def depth_rs(value: str | None) -> str:
    return {
        None: "DepthFunc::Always",
        "always": "DepthFunc::Always",
        "less": "DepthFunc::Less",
        "lequal": "DepthFunc::LessEqual",
        "equal": "DepthFunc::Equal",
        "not_equal": "DepthFunc::NotEqual",
        "greater": "DepthFunc::Greater",
        "gequal": "DepthFunc::GreaterEqual",
    }[value]


def compare_c(value: str | None) -> str:
    return {
        None: "FGFX_COMPARE_ALWAYS",
        "always": "FGFX_COMPARE_ALWAYS",
        "equal": "FGFX_COMPARE_EQUAL",
        "not_equal": "FGFX_COMPARE_NOTEQUAL",
        "less": "FGFX_COMPARE_LESS",
        "lequal": "FGFX_COMPARE_LEQUAL",
        "greater": "FGFX_COMPARE_GREATER",
        "gequal": "FGFX_COMPARE_GEQUAL",
    }[value]


def compare_rs(value: str | None) -> str:
    return {
        None: "CompareFunc::Always",
        "always": "CompareFunc::Always",
        "equal": "CompareFunc::Equal",
        "not_equal": "CompareFunc::NotEqual",
        "less": "CompareFunc::Less",
        "lequal": "CompareFunc::LessEqual",
        "greater": "CompareFunc::Greater",
        "gequal": "CompareFunc::GreaterEqual",
    }[value]


def stencil_op_c(value: str | None) -> str:
    return {
        None: "FGFX_STENCIL_KEEP",
        "keep": "FGFX_STENCIL_KEEP",
        "zero": "FGFX_STENCIL_ZERO",
        "replace": "FGFX_STENCIL_REPLACE",
        "incr": "FGFX_STENCIL_INCR",
        "decr": "FGFX_STENCIL_DECR",
        "invert": "FGFX_STENCIL_INVERT",
    }[value]


def stencil_op_rs(value: str | None) -> str:
    return {
        None: "StencilOp::Keep",
        "keep": "StencilOp::Keep",
        "zero": "StencilOp::Zero",
        "replace": "StencilOp::Replace",
        "incr": "StencilOp::Incr",
        "decr": "StencilOp::Decr",
        "invert": "StencilOp::Invert",
    }[value]


def color_mask_value(value) -> int:
    if value is None or value == "all":
        return 0x0f
    if value == "none":
        return 0
    bits = 0
    for channel in value:
        bits |= {"r": 1, "g": 2, "b": 4, "a": 8}[channel]
    return bits


def texture_wrap_c(value: str | None) -> str:
    return {
        None: "FGFX_TEXTURE_WRAP_CLAMP",
        "clamp": "FGFX_TEXTURE_WRAP_CLAMP",
        "repeat": "FGFX_TEXTURE_WRAP_REPEAT",
    }[value]


def texture_wrap_rs(value: str | None) -> str:
    return {
        None: "TextureWrap::Clamp",
        "clamp": "TextureWrap::Clamp",
        "repeat": "TextureWrap::Repeat",
    }[value]


def depth_clip_mode_c(value: str | None) -> str:
    return {
        None: "FGFX_DEPTH_CLIP_MODE_CANONICAL",
        "canonical": "FGFX_DEPTH_CLIP_MODE_CANONICAL",
        "clamp": "FGFX_DEPTH_CLIP_MODE_CLAMP",
        "disabled": "FGFX_DEPTH_CLIP_MODE_DISABLED",
    }[value]


def depth_clip_mode_rs(value: str | None) -> str:
    return {
        None: "DepthClipMode::Canonical",
        "canonical": "DepthClipMode::Canonical",
        "clamp": "DepthClipMode::Clamp",
        "disabled": "DepthClipMode::Disabled",
    }[value]


def mvp_values(value) -> list[float]:
    if value is None or value == "identity":
        return [
            1.0, 0.0, 0.0, 0.0,
            0.0, 1.0, 0.0, 0.0,
            0.0, 0.0, 1.0, 0.0,
            0.0, 0.0, 0.0, 1.0,
        ]
    if not isinstance(value, list) or len(value) != 16:
        raise ValueError("mvp must be identity or a 16-number list")
    return [float(v) for v in value]


def mvp_c(lines: list[str], command: dict, idx: int) -> str:
    values = mvp_values(command.get("mvp"))
    if values == mvp_values("identity"):
        return "NULL"
    name = f"mvp_{idx}"
    vals = ", ".join(f"{v}f" for v in values)
    lines.append(f"  float {name}[16] = {{{vals}}};")
    return name


def mvp_rs(command: dict) -> str:
    values = mvp_values(command.get("mvp"))
    if values == mvp_values("identity"):
        return "IDENTITY_MVP"
    vals = ", ".join(f"{v}f32" for v in values)
    return f"[{vals}]"


def matrix3_values(value) -> list[float]:
    if value is None or value == "identity":
        return [
            1.0, 0.0, 0.0,
            0.0, 1.0, 0.0,
            0.0, 0.0, 1.0,
        ]
    if not isinstance(value, list) or len(value) != 9:
        raise ValueError("normal_matrix must be identity or a 9-number list")
    return [float(v) for v in value]


def command_uses_transform3d(command: dict) -> bool:
    return any(key in command for key in ("model", "view", "projection", "normal_matrix"))


def transform3d_c(lines: list[str], command: dict, idx: str | int) -> str:
    model = mvp_values(command.get("model"))
    view = mvp_values(command.get("view"))
    projection = mvp_values(command.get("projection"))
    normal = matrix3_values(command.get("normal_matrix"))
    normal_present = "true" if "normal_matrix" in command else "false"
    name = f"transform3d_{idx}"
    model_vals = ", ".join(f"{v}f" for v in model)
    view_vals = ", ".join(f"{v}f" for v in view)
    projection_vals = ", ".join(f"{v}f" for v in projection)
    normal_vals = ", ".join(f"{v}f" for v in normal)
    lines.append(f"  fgfx_transform3d_t {name} = {{")
    lines.append(f"    {{{model_vals}}},")
    lines.append(f"    {{{view_vals}}},")
    lines.append(f"    {{{projection_vals}}},")
    lines.append(f"    {{{normal_vals}}},")
    lines.append(f"    {normal_present}")
    lines.append("  };")
    return name


def transform3d_rs(command: dict) -> str:
    model = ", ".join(f"{v}f32" for v in mvp_values(command.get("model")))
    view = ", ".join(f"{v}f32" for v in mvp_values(command.get("view")))
    projection = ", ".join(f"{v}f32" for v in mvp_values(command.get("projection")))
    normal = matrix3_values(command.get("normal_matrix"))
    normal_expr = (
        "Some([" + ", ".join(f"{v}f32" for v in normal) + "])"
        if "normal_matrix" in command else "None"
    )
    return (
        "Transform3d { "
        f"model: [{model}], view: [{view}], projection: [{projection}], "
        f"normal_matrix: {normal_expr} "
        "}"
    )


def emit_c_state(lines: list[str], command: dict, name: str) -> str:
    # 中文：C/Rust state emission 必须语义对齐，否则 diagnostics normalized diff 会暴露。
    # EN: C/Rust state emission must stay semantically aligned; normalized
    #     diagnostics will catch drift.
    state = f"state_{name}"
    stencil = command.get("stencil", {})
    lines.append(f"  fgfx_3d_state_t {state} = fgfx_3d_state_default();")
    lines.append(f"  {state}.cull = {cull_c(command.get('cull'))};")
    lines.append(f"  {state}.depth_func = {depth_c(command.get('depth_func'))};")
    lines.append(f"  {state}.depth_write = {'true' if command.get('depth_write', False) else 'false'};")
    lines.append(f"  {state}.blend = {blend_c(command.get('blend'))};")
    lines.append(f"  {state}.color_write_mask = {color_mask_value(command.get('color_write_mask'))}u;")
    if "viewport" in command:
        v = command["viewport"]
        lines.append(f"  {state}.viewport = (fgfx_viewport_t){{{int(v[0])}, {int(v[1])}, {int(v[2])}, {int(v[3])}}};")
    if "depth_range" in command:
        d = command["depth_range"]
        lines.append(f"  {state}.depth_min = {float(d[0])}f;")
        lines.append(f"  {state}.depth_max = {float(d[1])}f;")
    if command.get("depth_clip", False):
        lines.append(f"  {state}.depth_clip = true;")
    if "depth_clip_mode" in command:
        lines.append(f"  {state}.depth_clip_mode = {depth_clip_mode_c(command.get('depth_clip_mode'))};")
    if "ambient_light" in command:
        ambient = command["ambient_light"]
        lines.append(f"  {state}.ambient_light = (fgfx_color_t){{{ambient[0]}, {ambient[1]}, {ambient[2]}, {ambient[3]}}};")
    for light_idx, light in enumerate(command.get("lights", [])):
        pos = light.get("direction", light.get("position", [0.0, 0.0, 1.0]))
        color = light.get("color", [255, 255, 255, 255])
        lines.append(f"  {state}.lights[{light_idx}] = (fgfx_light_t){{{light_type_c(light['type'])}, "
                     f"{{{color[0]}, {color[1]}, {color[2]}, {color[3]}}}, "
                     f"{float(pos[0])}f, {float(pos[1])}f, {float(pos[2])}f, "
                     f"{float(light.get('range', 0.0))}f}};")
    if command.get("lights"):
        lines.append(f"  {state}.light_count = {len(command.get('lights', []))};")
    if "texture_filter" in command:
        lines.append(f"  {state}.sampler.filter = {'FGFX_FILTER_BILINEAR' if command.get('texture_filter') == 'bilinear' else 'FGFX_FILTER_NEAREST'};")
    if "wrap_u" in command:
        lines.append(f"  {state}.sampler.wrap_u = {texture_wrap_c(command.get('wrap_u'))};")
    if "wrap_v" in command:
        lines.append(f"  {state}.sampler.wrap_v = {texture_wrap_c(command.get('wrap_v'))};")
    if stencil:
        lines.append(f"  {state}.stencil.enabled = {'true' if stencil.get('enabled', False) else 'false'};")
        lines.append(f"  {state}.stencil.func = {compare_c(stencil.get('func'))};")
        lines.append(f"  {state}.stencil.reference = {int(stencil.get('reference', 0))}u;")
        lines.append(f"  {state}.stencil.read_mask = {int(stencil.get('read_mask', 255))}u;")
        lines.append(f"  {state}.stencil.write_mask = {int(stencil.get('write_mask', 255))}u;")
        lines.append(f"  {state}.stencil.fail_op = {stencil_op_c(stencil.get('fail_op'))};")
        lines.append(f"  {state}.stencil.depth_fail_op = {stencil_op_c(stencil.get('depth_fail_op'))};")
        lines.append(f"  {state}.stencil.pass_op = {stencil_op_c(stencil.get('pass_op'))};")
    return state


def emit_rs_state(lines: list[str], command: dict, name: str) -> str:
    state = f"state_{name}"
    stencil = command.get("stencil", {})
    lines.append(f"    let mut {state} = RenderState3d::default();")
    lines.append(f"    {state}.cull = {cull_rs(command.get('cull'))};")
    lines.append(f"    {state}.depth_func = {depth_rs(command.get('depth_func'))};")
    lines.append(f"    {state}.depth_write = {'true' if command.get('depth_write', False) else 'false'};")
    lines.append(f"    {state}.blend = {blend_rs(command.get('blend'))};")
    lines.append(f"    {state}.color_write_mask = ColorWriteMask({color_mask_value(command.get('color_write_mask'))});")
    if "viewport" in command:
        v = command["viewport"]
        lines.append(f"    {state}.viewport = Viewport::new({int(v[0])}, {int(v[1])}, {int(v[2])}, {int(v[3])});")
    if "depth_range" in command:
        d = command["depth_range"]
        lines.append(f"    {state}.depth_min = {float(d[0])}f32;")
        lines.append(f"    {state}.depth_max = {float(d[1])}f32;")
    if command.get("depth_clip", False):
        lines.append(f"    {state}.depth_clip = true;")
    if "depth_clip_mode" in command:
        lines.append(f"    {state}.depth_clip_mode = {depth_clip_mode_rs(command.get('depth_clip_mode'))};")
    if "ambient_light" in command:
        lines.append(f"    {state}.ambient_light = {color_rs(command['ambient_light'])};")
    for light in command.get("lights", []):
        pos = light.get("direction", light.get("position", [0.0, 0.0, 1.0]))
        color = light.get("color", [255, 255, 255, 255])
        lines.append(
            f"    {state}.lights.push(Light {{ kind: {light_type_rs(light['type'])}, "
            f"color: {color_rs(color)}, x: {float(pos[0])}f32, y: {float(pos[1])}f32, "
            f"z: {float(pos[2])}f32, range: {float(light.get('range', 0.0))}f32 }});"
        )
    if "texture_filter" in command:
        lines.append(f"    {state}.sampler.filter = {'Filter::Bilinear' if command.get('texture_filter') == 'bilinear' else 'Filter::Nearest'};")
    if "wrap_u" in command:
        lines.append(f"    {state}.sampler.wrap_u = {texture_wrap_rs(command.get('wrap_u'))};")
    if "wrap_v" in command:
        lines.append(f"    {state}.sampler.wrap_v = {texture_wrap_rs(command.get('wrap_v'))};")
    if stencil:
        lines.append(f"    {state}.stencil.enabled = {'true' if stencil.get('enabled', False) else 'false'};")
        lines.append(f"    {state}.stencil.func = {compare_rs(stencil.get('func'))};")
        lines.append(f"    {state}.stencil.reference = {int(stencil.get('reference', 0))};")
        lines.append(f"    {state}.stencil.read_mask = {int(stencil.get('read_mask', 255))};")
        lines.append(f"    {state}.stencil.write_mask = {int(stencil.get('write_mask', 255))};")
        lines.append(f"    {state}.stencil.fail_op = {stencil_op_rs(stencil.get('fail_op'))};")
        lines.append(f"    {state}.stencil.depth_fail_op = {stencil_op_rs(stencil.get('depth_fail_op'))};")
        lines.append(f"    {state}.stencil.pass_op = {stencil_op_rs(stencil.get('pass_op'))};")
    return state


def emit_c_resources(lines: list[str], resources: dict) -> None:
    # 中文：C 资源用 caller-owned surface storage，匹配 FGFX 当前固定容量风格。
    # EN: C resources use caller-owned surface storage, matching FGFX fixed-
    #     capacity conventions.
    for name, resource in resources.items():
        var = resource_var(name)
        data = resource_bytes(resource)
        fmt = resource["format"]
        width = int(resource["width"])
        height = int(resource["height"])
        stride = int(resource.get("stride", width * bpp(fmt)))
        lines.append(f"  uint8_t {var}_pixels[{len(data)}] = {{")
        lines.extend(bytes_initializer(data, "    "))
        lines.append("  };")
        lines.append(
            f"  fgfx_surface_t {var} = {{{width}u, {height}u, {stride}u, "
            f"{format_c(fmt)}, {var}_pixels, NULL, 0, NULL, 0, 0}};"
        )


def emit_c_meshes(lines: list[str], meshes: dict) -> None:
    for name, mesh in meshes.items():
        var = mesh_var(name)
        vertices = mesh["vertices"]
        lines.append(f"  fgfx_vertex_t {var}_vertices[{len(vertices)}] = {{")
        for v in vertices:
            lines.append(f"    {vertex_c(v)},")
        lines.append("  };")
        lines.append(
            f"  fgfx_vertex_buffer_t {var}_vb = {{{var}_vertices, {len(vertices)}, 0, 0, NULL}};"
        )
        indices = mesh.get("indices", [])
        if indices:
            index_type = mesh.get("index_type", "u32")
            c_type = "uint16_t" if index_type == "u16" else "uint32_t"
            enum_type = "FGFX_INDEX_U16" if index_type == "u16" else "FGFX_INDEX_U32"
            values = ", ".join(f"{int(v)}u" for v in indices)
            lines.append(f"  {c_type} {var}_indices[{len(indices)}] = {{{values}}};")
            lines.append(
                f"  fgfx_index_buffer_t {var}_ib = {{{var}_indices, {len(indices)}, {enum_type}, 0, 0, NULL}};"
            )
            index_ptr = f"&{var}_ib"
        else:
            index_ptr = "NULL"
        lines.append(
            f"  fgfx_mesh_t {var} = {{{primitive_c(mesh['primitive'])}, {var}_vb, {index_ptr}, 0, 0, NULL}};"
        )


def vertex_attribute_c(value: str) -> str:
    return {
        "position": "FGFX_VERTEX_ATTR_POSITION",
        "texcoord0": "FGFX_VERTEX_ATTR_TEXCOORD0",
        "color0": "FGFX_VERTEX_ATTR_COLOR0",
        "normal": "FGFX_VERTEX_ATTR_NORMAL",
    }[value]


def vertex_attribute_rs(value: str) -> str:
    return {
        "position": "VertexAttribute::Position",
        "texcoord0": "VertexAttribute::Texcoord0",
        "color0": "VertexAttribute::Color0",
        "normal": "VertexAttribute::Normal",
    }[value]


def vertex_format_c(value: str) -> str:
    return {
        "float2": "FGFX_VERTEX_FORMAT_FLOAT2",
        "float3": "FGFX_VERTEX_FORMAT_FLOAT3",
        "float4": "FGFX_VERTEX_FORMAT_FLOAT4",
        "u8x4_unorm": "FGFX_VERTEX_FORMAT_U8X4_UNORM",
    }[value]


def vertex_format_rs(value: str) -> str:
    return {
        "float2": "VertexFormat::Float2",
        "float3": "VertexFormat::Float3",
        "float4": "VertexFormat::Float4",
        "u8x4_unorm": "VertexFormat::U8x4Unorm",
    }[value]


def vertex_stream_bytes(stream: dict) -> list[int]:
    if "bytes" in stream:
        return [int(v) & 0xff for v in stream["bytes"]]
    if "f32" in stream:
        out: list[int] = []
        for value in stream["f32"]:
            out.extend(struct.pack("<f", float(value)))
        return out
    raise ValueError("vertex stream must provide bytes or f32")


def emit_c_vertex_arrays(lines: list[str], vertex_arrays: dict) -> None:
    for name, array in vertex_arrays.items():
        var = vertex_array_var(name)
        streams = array["streams"]
        attributes = array["attributes"]
        for stream_index, stream in enumerate(streams):
            data = vertex_stream_bytes(stream)
            lines.append(f"  uint8_t {var}_stream_{stream_index}[{len(data)}] = {{")
            lines.extend(bytes_initializer(data, "    "))
            lines.append("  };")
        lines.append(f"  fgfx_vertex_stream_t {var}_streams[{len(streams)}] = {{")
        for stream_index, stream in enumerate(streams):
            lines.append(
                f"    {{{var}_stream_{stream_index}, {int(stream['stride'])}u}},"
            )
        lines.append("  };")
        lines.append(f"  fgfx_vertex_attribute_desc_t {var}_attrs[{len(attributes)}] = {{")
        for attr in attributes:
            stream_index = int(attr.get("stream", attr.get("stream_index", 0)))
            lines.append(
                f"    {{{vertex_attribute_c(attr['attribute'])}, {vertex_format_c(attr['format'])}, "
                f"{stream_index}u, {int(attr.get('offset', 0))}u}},"
            )
        lines.append("  };")
        indices = array.get("indices", [])
        if indices:
            index_type = array.get("index_type", "u32")
            c_type = "uint16_t" if index_type == "u16" else "uint32_t"
            enum_type = "FGFX_INDEX_U16" if index_type == "u16" else "FGFX_INDEX_U32"
            values = ", ".join(f"{int(v)}u" for v in indices)
            lines.append(f"  {c_type} {var}_indices[{len(indices)}] = {{{values}}};")
            lines.append(
                f"  fgfx_index_buffer_t {var}_ib = {{{var}_indices, {len(indices)}, {enum_type}, 0, 0, NULL}};"
            )
            index_ptr = f"&{var}_ib"
        else:
            index_ptr = "NULL"
        lines.append(
            f"  fgfx_vertex_array_t {var} = {{{primitive_c(array['primitive'])}, "
            f"{var}_streams, {len(streams)}, {var}_attrs, {len(attributes)}, "
            f"{int(array['vertex_count'])}, {index_ptr}}};"
        )


def emit_c_textures(lines: list[str], textures: dict) -> None:
    for name, texture in textures.items():
        var = texture_var(name)
        surface = resource_var(texture["surface"])
        lines.append(f"  fgfx_texture_t {var} = {{&{surface}, 0, 0, NULL}};")


def emit_c_materials(lines: list[str], materials: dict, color_fn: str = "rgba") -> None:
    for name, material in materials.items():
        var = material_var(name)
        texture = material.get("texture")
        texture_expr = f"&{texture_var(texture)}" if texture else "NULL"
        base = material.get("base_color", [255, 255, 255, 255])
        lines.append(
            f"  fgfx_material_t {var} = {{{material_mode_c(material['mode'])}, "
            f"{color_fn}({base[0]}, {base[1]}, {base[2]}, {base[3]}), {texture_expr}, "
            f"{{{'FGFX_FILTER_BILINEAR' if material.get('texture_filter') == 'bilinear' else 'FGFX_FILTER_NEAREST'}, "
            f"{texture_wrap_c(material.get('wrap_u'))}, {texture_wrap_c(material.get('wrap_v'))}}}, "
            f"0, 0, NULL, {material_shading_c(material.get('shading'))}}};"
        )


def emit_rs_resources(lines: list[str], resources: dict) -> None:
    for name, resource in resources.items():
        var = resource_var(name)
        data = resource_bytes(resource)
        fmt = resource["format"]
        width = int(resource["width"])
        height = int(resource["height"])
        stride = int(resource.get("stride", width * bpp(fmt)))
        values = ", ".join(f"{v}u8" for v in data)
        lines.append(f"    let {var}_pixels: Vec<u8> = vec![{values}];")
        lines.append(f"    let {var} = Surface {{")
        lines.append(f"        width: {width},")
        lines.append(f"        height: {height},")
        lines.append(f"        stride: {stride},")
        lines.append(f"        format: {format_rs(fmt)},")
        lines.append(f"        pixels: {var}_pixels,")
        lines.append("        depth: None,")
        lines.append("        stencil: None,")
        lines.append("        state: SurfaceState::empty(),")
        lines.append("        resource_id: 0,")
        lines.append("        generation: 0,")
        lines.append("        resource_slot: None,")
        lines.append("    };")


def emit_rs_meshes(lines: list[str], meshes: dict) -> None:
    for name, mesh in meshes.items():
        var = mesh_var(name)
        lines.append(f"    let {var} = Mesh::new(")
        lines.append(f"        {primitive_rs(mesh['primitive'])},")
        lines.append("        vec![")
        for v in mesh["vertices"]:
            lines.append(f"            {vertex_rs(v)},")
        lines.append("        ],")
        indices = mesh.get("indices", [])
        if indices:
            suffix = "u16" if mesh.get("index_type", "u32") == "u16" else "u32"
            ctor = "IndexBuffer::u16" if suffix == "u16" else "IndexBuffer::u32"
            values = ", ".join(f"{int(v)}{suffix}" for v in indices)
            lines.append(f"        Some({ctor}(vec![{values}])),")
        else:
            lines.append("        None,")
        lines.append("    );")


def emit_rs_vertex_arrays(lines: list[str], vertex_arrays: dict) -> None:
    for name, array in vertex_arrays.items():
        var = vertex_array_var(name)
        lines.append(f"    let {var} = VertexArray::new(")
        lines.append(f"        {primitive_rs(array['primitive'])},")
        lines.append("        vec![")
        for stream in array["streams"]:
            data = vertex_stream_bytes(stream)
            values = ", ".join(f"{v}u8" for v in data)
            lines.append(f"            VertexStream::new(vec![{values}], {int(stream['stride'])}),")
        lines.append("        ],")
        lines.append("        vec![")
        for attr in array["attributes"]:
            stream_index = int(attr.get("stream", attr.get("stream_index", 0)))
            lines.append(
                "            VertexAttributeDesc { "
                f"attribute: {vertex_attribute_rs(attr['attribute'])}, "
                f"format: {vertex_format_rs(attr['format'])}, "
                f"stream_index: {stream_index}, offset: {int(attr.get('offset', 0))} "
                "},"
            )
        lines.append("        ],")
        lines.append(f"        {int(array['vertex_count'])},")
        indices = array.get("indices", [])
        if indices:
            suffix = "u16" if array.get("index_type", "u32") == "u16" else "u32"
            ctor = "IndexBuffer::u16" if suffix == "u16" else "IndexBuffer::u32"
            values = ", ".join(f"{int(v)}{suffix}" for v in indices)
            lines.append(f"        Some({ctor}(vec![{values}])),")
        else:
            lines.append("        None,")
        lines.append("    );")


def emit_rs_textures(lines: list[str], textures: dict) -> None:
    for name, texture in textures.items():
        var = texture_var(name)
        surface = resource_var(texture["surface"])
        lines.append(f"    let {var} = Texture::new({surface}.clone());")


def emit_rs_materials(lines: list[str], materials: dict) -> None:
    for name, material in materials.items():
        var = material_var(name)
        texture = material.get("texture")
        texture_expr = f"Some({texture_var(texture)}.clone())" if texture else "None"
        mutability = "mut " if (
            material.get("texture_filter") is not None
            or material.get("wrap_u") is not None
            or material.get("wrap_v") is not None
            or material.get("shading") is not None
        ) else ""
        lines.append(f"    let {mutability}{var} = Material::new(")
        lines.append(f"        {material_mode_rs(material['mode'])},")
        lines.append(f"        {color_rs(material.get('base_color', [255, 255, 255, 255]))},")
        lines.append(f"        {texture_expr},")
        lines.append("    );")
        if material.get("shading") is not None:
            lines.append(f"    {var}.shading = {material_shading_rs(material.get('shading'))};")
        if material.get("texture_filter") is not None:
            lines.append(
                f"    {var}.sampler.filter = "
                f"{'Filter::Bilinear' if material.get('texture_filter') == 'bilinear' else 'Filter::Nearest'};"
            )
        if material.get("wrap_u") is not None:
            lines.append(f"    {var}.sampler.wrap_u = {texture_wrap_rs(material.get('wrap_u'))};")
        if material.get("wrap_v") is not None:
            lines.append(f"    {var}.sampler.wrap_v = {texture_wrap_rs(material.get('wrap_v'))};")


def emit_c_render_target_decls(lines: list[str], render_targets: dict) -> None:
    for name, target in render_targets.items():
        var = rt_var(name)
        width = int(target["width"])
        height = int(target["height"])
        fmt = target.get("format", "RGBA8888")
        has_depth = bool(target.get("depth", False))
        has_stencil = bool(target.get("stencil", False))
        lines.append(f"  uint8_t {var}_pixels[{width}u * {height}u * {bpp(fmt)}u];")
        if has_depth:
            lines.append(f"  float {var}_depth[{width}u * {height}u];")
        if has_stencil:
            lines.append(f"  uint8_t {var}_stencil[{width}u * {height}u];")
        lines.append(f"  fgfx_surface_t {var};")


def emit_c_render_target_inits(lines: list[str], render_targets: dict) -> None:
    for name, target in render_targets.items():
        var = rt_var(name)
        width = int(target["width"])
        height = int(target["height"])
        fmt = target.get("format", "RGBA8888")
        has_depth = bool(target.get("depth", False))
        has_stencil = bool(target.get("stencil", False))
        lines.append(f"  memset({var}_pixels, 0, sizeof({var}_pixels));")
        if has_depth:
            lines.append(f"  for (i = 0; i < {width}u * {height}u; i++)")
            lines.append("    {")
            lines.append(f"      {var}_depth[i] = 1.0f;")
            lines.append("    }")
        if has_stencil:
            lines.append(f"  memset({var}_stencil, 0, sizeof({var}_stencil));")
        lines.append(
            f"  {var} = (fgfx_surface_t){{{width}, {height}, {width * bpp(fmt)}, "
            f"{format_c(fmt)}, {var}_pixels, "
            f"{var + '_depth' if has_depth else 'NULL'}, {width if has_depth else 0}, "
            f"{var + '_stencil' if has_stencil else 'NULL'}, {width if has_stencil else 0}, 0}};"
        )


def emit_rs_render_targets(lines: list[str], render_targets: dict) -> None:
    for name, target in render_targets.items():
        var = rt_var(name)
        width = int(target["width"])
        height = int(target["height"])
        fmt = target.get("format", "RGBA8888")
        lines.append(f"    let mut {var} = Surface::new({width}, {height}, {format_rs(fmt)});")
        if target.get("depth", False):
            lines.append(f"    {var} = {var}.with_depth();")
        if target.get("stencil", False):
            lines.append(f"    {var} = {var}.with_stencil();")


def emit_c_pass_textures(lines: list[str], textures: dict, resources: dict,
                         render_targets: dict, status_mode: bool) -> None:
    for name, texture in textures.items():
        var = texture_var(name)
        if "render_target" in texture:
            target = rt_var(texture["render_target"])
            lines.append(f"  fgfx_texture_t {var};")
            if status_mode:
                lines.append(f"  status = fgfx_texture_from_render_target(&{var}, &{target});")
                lines.append("  if (status != FGFX_OK)")
                lines.append("    {")
                lines.append("      return status;")
                lines.append("    }")
            else:
                lines.append(f"  assert(fgfx_texture_from_render_target(&{var}, &{target}) == FGFX_OK);")
        else:
            surface = surface_c(texture["surface"], resources, render_targets)
            lines.append(f"  fgfx_texture_t {var} = {{&{surface}, 0, 0, NULL}};")


def emit_rs_pass_textures(lines: list[str], textures: dict) -> None:
    for name, texture in textures.items():
        var = texture_var(name)
        if "render_target" in texture:
            target = rt_var(texture["render_target"])
            lines.append(f"    let {var} = Texture::from_render_target(&{target}).unwrap();")
        else:
            surface = resource_var(texture["surface"])
            lines.append(f"    let {var} = Texture::new({surface}.clone());")


def emit_c_multipass_command(lines: list[str], command: dict, idx: str,
                             resources: dict, render_targets: dict,
                             color_fn: str, status_mode: bool,
                             list_var: str = "list") -> None:
    prefix = "  status = " if status_mode else "  assert("
    suffix = ";" if status_mode else " == FGFX_OK);"
    op = command["op"]
    if op == "push_state":
        lines.append(f"{prefix}fgfx_dl_push_state(&{list_var}){suffix}")
    elif op == "pop_state":
        lines.append(f"{prefix}fgfx_dl_pop_state(&{list_var}){suffix}")
    elif op == "clip_rect":
        r = command["rect"]
        lines.append(f"{prefix}fgfx_dl_clip_rect(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}}){suffix}")
    elif op == "set_transform":
        transform = f"state_transform_{idx}"
        lines.append(f"  fgfx_transform2d_t {transform} = {transform_c(command.get('transform'))};")
        lines.append(f"{prefix}fgfx_dl_set_transform(&{list_var}, {transform}){suffix}")
    elif op == "concat_transform":
        transform = f"state_transform_{idx}"
        lines.append(f"  fgfx_transform2d_t {transform} = {transform_c(command.get('transform'))};")
        lines.append(f"{prefix}fgfx_dl_concat_transform(&{list_var}, {transform}){suffix}")
    elif op == "reset_transform":
        lines.append(f"{prefix}fgfx_dl_reset_transform(&{list_var}){suffix}")
    elif op == "set_opacity":
        lines.append(f"{prefix}fgfx_dl_set_opacity(&{list_var}, {int(command['opacity'])}){suffix}")
    elif op == "clear":
        lines.append(f"{prefix}fgfx_dl_clear(&{list_var}, {color_c(command['color']).replace('rgba', color_fn)}){suffix}")
    elif op == "fill_rect":
        r = command["rect"]
        lines.append(f"{prefix}fgfx_dl_fill_rect(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
        lines.append(f"                             {color_c(command['color']).replace('rgba', color_fn)}, {blend_c(command.get('blend'))}){suffix}")
    elif op == "stroke_rect":
        r = command["rect"]
        thickness = int(command.get("thickness", 1))
        lines.append(f"{prefix}fgfx_dl_stroke_rect(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
        lines.append(f"                               {thickness}, {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                               {blend_c(command.get('blend'))}){suffix}")
    elif op == "stroke_rect_styled":
        r = command["rect"]
        style = f"stroke_style_{idx}"
        lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
        lines.append(f"{prefix}fgfx_dl_stroke_rect_styled(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
        lines.append(f"                                      &{style}, {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                                      {blend_c(command.get('blend'))}){suffix}")
    elif op == "fill_rounded_rect":
        r = command["rect"]
        radius = int(command.get("radius", 0))
        lines.append(f"{prefix}fgfx_dl_fill_rounded_rect(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
        lines.append(f"                                         {radius}, {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                                         {blend_c(command.get('blend'))}){suffix}")
    elif op == "stroke_rounded_rect":
        r = command["rect"]
        radius = int(command.get("radius", 0))
        thickness = int(command.get("thickness", 1))
        lines.append(f"{prefix}fgfx_dl_stroke_rounded_rect(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
        lines.append(f"                                           {radius}, {thickness},")
        lines.append(f"                                           {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                                           {blend_c(command.get('blend'))}){suffix}")
    elif op == "fill_ellipse":
        r = command["rect"]
        lines.append(f"{prefix}fgfx_dl_fill_ellipse(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
        lines.append(f"                                   {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                                   {blend_c(command.get('blend'))}){suffix}")
    elif op == "stroke_ellipse":
        r = command["rect"]
        thickness = int(command.get("thickness", 1))
        lines.append(f"{prefix}fgfx_dl_stroke_ellipse(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
        lines.append(f"                                     {thickness}, {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                                     {blend_c(command.get('blend'))}){suffix}")
    elif op == "begin_layer":
        r = command["bounds"]
        lines.append(f"{prefix}fgfx_dl_begin_layer(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
        lines.append(f"                                  {int(command.get('opacity', 255))}, {blend_c(command.get('blend'))}){suffix}")
    elif op == "end_layer":
        lines.append(f"{prefix}fgfx_dl_end_layer(&{list_var}){suffix}")
    elif op == "gradient_rect":
        r = command["rect"]
        vertical = command.get("axis") == "vertical"
        lines.append(f"{prefix}fgfx_dl_gradient_rect(&{list_var}, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
        lines.append(f"                                 {color_c(command['from']).replace('rgba', color_fn)},")
        lines.append(f"                                 {color_c(command['to']).replace('rgba', color_fn)},")
        lines.append(f"                                 {'true' if vertical else 'false'}, {blend_c(command.get('blend'))}){suffix}")
    elif op == "line":
        p0 = command["from"]
        p1 = command["to"]
        lines.append(f"{prefix}fgfx_dl_line(&{list_var}, {p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
        lines.append(f"                        {color_c(command['color']).replace('rgba', color_fn)}, {blend_c(command.get('blend'))}){suffix}")
    elif op == "line_styled":
        p0 = command["from"]
        p1 = command["to"]
        style = f"stroke_style_{idx}"
        lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
        lines.append(f"{prefix}fgfx_dl_line_styled(&{list_var}, {p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
        lines.append(f"                              &{style}, {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                              {blend_c(command.get('blend'))}){suffix}")
    elif op == "fill_path":
        points = command["points"]
        arr = f"points_{idx}"
        lines.append(f"  fgfx_point_t {arr}[{len(points)}] = {{")
        for point in points:
            lines.append(f"    {{{point[0]}, {point[1]}}},")
        lines.append("  };")
        lines.append(f"{prefix}fgfx_dl_fill_path(&{list_var}, {arr}, {len(points)},")
        lines.append(f"                            {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                            {blend_c(command.get('blend'))}){suffix}")
    elif op == "stroke_path":
        points = command["points"]
        arr = f"points_{idx}"
        lines.append(f"  fgfx_point_t {arr}[{len(points)}] = {{")
        for point in points:
            lines.append(f"    {{{point[0]}, {point[1]}}},")
        lines.append("  };")
        lines.append(f"{prefix}fgfx_dl_stroke_path(&{list_var}, {arr}, {len(points)}, {'true' if command.get('closed', False) else 'false'},")
        lines.append(f"                              {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                              {blend_c(command.get('blend'))}){suffix}")
    elif op == "stroke_path_styled":
        points = command["points"]
        arr = f"points_{idx}"
        style = f"stroke_style_{idx}"
        lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
        lines.append(f"  fgfx_point_t {arr}[{len(points)}] = {{")
        for point in points:
            lines.append(f"    {{{point[0]}, {point[1]}}},")
        lines.append("  };")
        lines.append(f"{prefix}fgfx_dl_stroke_path_styled(&{list_var}, {arr}, {len(points)}, {'true' if command.get('closed', False) else 'false'},")
        lines.append(f"                                     &{style}, {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                                     {blend_c(command.get('blend'))}){suffix}")
    elif op == "mask_blend":
        mr = command["mask_rect"]
        dr = command["dst_rect"]
        mask = surface_c(command["mask"], resources, render_targets)
        lines.append(f"{prefix}fgfx_dl_mask_blend(&{list_var}, &{mask}, (fgfx_rect_t){{{mr[0]}, {mr[1]}, {mr[2]}, {mr[3]}}},")
        lines.append(f"                              (fgfx_rect_t){{{dr[0]}, {dr[1]}, {dr[2]}, {dr[3]}}},")
        lines.append(f"                              {color_c(command['color']).replace('rgba', color_fn)},")
        lines.append(f"                              {blend_c(command.get('blend'))}){suffix}")
    elif op == "blit":
        sr = command["src_rect"]
        dr = command["dst_rect"]
        src = surface_c(command["src"], resources, render_targets)
        filter_name = "FGFX_FILTER_BILINEAR" if command.get("filter") == "bilinear" else "FGFX_FILTER_NEAREST"
        alpha = "FGFX_ALPHA_PREMULTIPLIED" if command.get("alpha_mode") == "premultiplied" else "FGFX_ALPHA_STRAIGHT"
        lines.append(f"{prefix}fgfx_dl_blit(&{list_var}, &{src}, (fgfx_rect_t){{{sr[0]}, {sr[1]}, {sr[2]}, {sr[3]}}},")
        lines.append(f"                        (fgfx_rect_t){{{dr[0]}, {dr[1]}, {dr[2]}, {dr[3]}}},")
        lines.append(f"                        {filter_name}, {blend_c(command.get('blend'))}, {alpha}){suffix}")
    elif op == "blit_affine":
        sr = command["src_rect"]
        db = command["dst_bounds"]
        src = surface_c(command["src"], resources, render_targets)
        transform = f"transform_{idx}"
        filter_name = "FGFX_FILTER_BILINEAR" if command.get("filter") == "bilinear" else "FGFX_FILTER_NEAREST"
        alpha = "FGFX_ALPHA_PREMULTIPLIED" if command.get("alpha_mode") == "premultiplied" else "FGFX_ALPHA_STRAIGHT"
        lines.append(f"  fgfx_transform2d_t {transform} = {transform_c(command.get('dst_to_src'))};")
        lines.append(f"{prefix}fgfx_dl_blit_affine(&{list_var}, &{src}, (fgfx_rect_t){{{sr[0]}, {sr[1]}, {sr[2]}, {sr[3]}}},")
        lines.append(f"                               (fgfx_rect_t){{{db[0]}, {db[1]}, {db[2]}, {db[3]}}},")
        lines.append(f"                               {transform}, {filter_name},")
        lines.append(f"                               {blend_c(command.get('blend'))}, {alpha}){suffix}")
    elif op == "draw_vertices":
        vertices = command["vertices"]
        arr = f"vertices_{idx}"
        state = emit_c_state(lines, command, idx)
        indices = command.get("indices", [])
        tex = surface_c(command["texture"], resources, render_targets) if command.get("texture") else "NULL"
        lines.append(f"  fgfx_vertex_t {arr}[{len(vertices)}] = {{")
        for v in vertices:
            lines.append(f"    {vertex_c(v)},")
        lines.append("  };")
        if indices:
            idx_arr = f"indices_{idx}"
            values = ", ".join(f"{int(v)}u" for v in indices)
            lines.append(f"  uint32_t {idx_arr}[{len(indices)}] = {{{values}}};")
        else:
            idx_arr = "NULL"
        if command_uses_transform3d(command):
            transform = transform3d_c(lines, command, idx)
            lines.append(f"{prefix}fgfx_dl_draw_vertices_transform_ex(&{list_var}, {primitive_c(command['primitive'])},")
            lines.append(f"                                               {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
            lines.append(f"                                               {'&' + tex if tex != 'NULL' else 'NULL'}, &{transform}, &{state}){suffix}")
        else:
            mvp = mvp_c(lines, command, idx)
            lines.append(f"{prefix}fgfx_dl_draw_vertices_ex(&{list_var}, {primitive_c(command['primitive'])},")
            lines.append(f"                                     {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
            lines.append(f"                                     {'&' + tex if tex != 'NULL' else 'NULL'}, {mvp}, &{state}){suffix}")
    elif op == "draw_mesh_material":
        state = emit_c_state(lines, command, idx)
        mesh = mesh_var(command["mesh"])
        mat = material_var(command["material"])
        if command_uses_transform3d(command):
            transform = transform3d_c(lines, command, idx)
            lines.append(f"{prefix}fgfx_dl_draw_mesh_material_transform_ex(&{list_var}, &{mesh},")
            lines.append(f"                                                   &{mat}, &{transform}, &{state}){suffix}")
        else:
            mvp = mvp_c(lines, command, idx)
            lines.append(f"{prefix}fgfx_dl_draw_mesh_material_ex(&{list_var}, &{mesh},")
            lines.append(f"                                         &{mat}, {mvp}, &{state}){suffix}")
    elif op == "draw_vertex_array":
        state = emit_c_state(lines, command, idx)
        array = vertex_array_var(command["vertex_array"])
        tex = surface_c(command["texture"], resources, render_targets) if command.get("texture") else "NULL"
        if command_uses_transform3d(command):
            transform = transform3d_c(lines, command, idx)
            lines.append(f"{prefix}fgfx_dl_draw_vertex_array_transform_ex(&{list_var}, &{array},")
            lines.append(f"                                                {'&' + tex if tex != 'NULL' else 'NULL'}, &{transform}, &{state}){suffix}")
        else:
            mvp = mvp_c(lines, command, idx)
            lines.append(f"{prefix}fgfx_dl_draw_vertex_array_ex(&{list_var}, &{array},")
            lines.append(f"                                      {'&' + tex if tex != 'NULL' else 'NULL'}, {mvp}, &{state}){suffix}")
    elif op == "draw_vertex_array_material":
        state = emit_c_state(lines, command, idx)
        array = vertex_array_var(command["vertex_array"])
        mat = material_var(command["material"])
        if command_uses_transform3d(command):
            transform = transform3d_c(lines, command, idx)
            lines.append(f"{prefix}fgfx_dl_draw_vertex_array_material_transform_ex(&{list_var}, &{array},")
            lines.append(f"                                                         &{mat}, &{transform}, &{state}){suffix}")
        else:
            mvp = mvp_c(lines, command, idx)
            lines.append(f"{prefix}fgfx_dl_draw_vertex_array_material_ex(&{list_var}, &{array},")
            lines.append(f"                                               &{mat}, {mvp}, &{state}){suffix}")
    else:
        raise ValueError(f"unsupported multipass op {op}")


def emit_rs_multipass_command(lines: list[str], command: dict, idx: str,
                              resources: dict, render_targets: dict) -> None:
    op = command["op"]
    if op == "push_state":
        lines.append("    list.push_state().unwrap();")
    elif op == "pop_state":
        lines.append("    list.pop_state().unwrap();")
    elif op == "clip_rect":
        r = command["rect"]
        lines.append(f"    list.clip_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }});")
    elif op == "set_transform":
        lines.append(f"    list.set_transform({transform_rs(command.get('transform'))});")
    elif op == "concat_transform":
        lines.append(f"    list.concat_transform({transform_rs(command.get('transform'))});")
    elif op == "reset_transform":
        lines.append("    list.reset_transform();")
    elif op == "set_opacity":
        lines.append(f"    list.set_opacity({int(command['opacity'])});")
    elif op == "clear":
        lines.append(f"    list.clear({color_rs(command['color'])});")
    elif op == "fill_rect":
        r = command["rect"]
        lines.append(f"    list.fill_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
        lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
    elif op == "stroke_rect":
        r = command["rect"]
        thickness = int(command.get("thickness", 1))
        lines.append(f"    list.stroke_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
        lines.append(f"        {thickness}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
    elif op == "stroke_rect_styled":
        r = command["rect"]
        lines.append(f"    list.stroke_rect_styled(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
        lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
        lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
    elif op == "fill_rounded_rect":
        r = command["rect"]
        radius = int(command.get("radius", 0))
        lines.append(f"    list.fill_rounded_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
        lines.append(f"        {radius}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
    elif op == "stroke_rounded_rect":
        r = command["rect"]
        radius = int(command.get("radius", 0))
        thickness = int(command.get("thickness", 1))
        lines.append(f"    list.stroke_rounded_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
        lines.append(f"        {radius}, {thickness}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
    elif op == "fill_ellipse":
        r = command["rect"]
        lines.append(f"    list.fill_ellipse(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
        lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
    elif op == "stroke_ellipse":
        r = command["rect"]
        thickness = int(command.get("thickness", 1))
        lines.append(f"    list.stroke_ellipse(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
        lines.append(f"        {thickness}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
    elif op == "begin_layer":
        r = command["bounds"]
        lines.append(f"    list.begin_layer(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
        lines.append(f"        {int(command.get('opacity', 255))}, {blend_rs(command.get('blend'))}).unwrap();")
    elif op == "end_layer":
        lines.append("    list.end_layer().unwrap();")
    elif op == "gradient_rect":
        r = command["rect"]
        vertical = command.get("axis") == "vertical"
        lines.append("    list.gradient_rect(")
        lines.append(f"        Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
        lines.append(f"        {color_rs(command['from'])}, {color_rs(command['to'])},")
        lines.append(f"        {'true' if vertical else 'false'}, {blend_rs(command.get('blend'))},")
        lines.append("    );")
    elif op == "line":
        p0 = command["from"]
        p1 = command["to"]
        lines.append(f"    list.line({p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
        lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
    elif op == "line_styled":
        p0 = command["from"]
        p1 = command["to"]
        lines.append(f"    list.line_styled({p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
        lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
        lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
    elif op == "fill_path":
        points = ", ".join(f"Point {{ x: {p[0]}, y: {p[1]} }}" for p in command["points"])
        lines.append(f"    list.fill_path(vec![{points}], {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
    elif op == "stroke_path":
        points = ", ".join(f"Point {{ x: {p[0]}, y: {p[1]} }}" for p in command["points"])
        lines.append(f"    list.stroke_path(vec![{points}], {'true' if command.get('closed', False) else 'false'},")
        lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
    elif op == "stroke_path_styled":
        points = ", ".join(f"Point {{ x: {p[0]}, y: {p[1]} }}" for p in command["points"])
        lines.append(f"    list.stroke_path_styled(vec![{points}], {'true' if command.get('closed', False) else 'false'},")
        lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
        lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
    elif op == "mask_blend":
        mr = command["mask_rect"]
        dr = command["dst_rect"]
        mask = surface_rs(command["mask"], resources, render_targets)
        lines.append("    list.mask_blend(")
        lines.append(f"        {mask}.clone(),")
        lines.append(f"        Rect {{ x: {mr[0]}, y: {mr[1]}, w: {mr[2]}, h: {mr[3]} }},")
        lines.append(f"        Rect {{ x: {dr[0]}, y: {dr[1]}, w: {dr[2]}, h: {dr[3]} }},")
        lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))},")
        lines.append("    ).unwrap();")
    elif op == "blit":
        sr = command["src_rect"]
        dr = command["dst_rect"]
        src = surface_rs(command["src"], resources, render_targets)
        filter_name = "Filter::Bilinear" if command.get("filter") == "bilinear" else "Filter::Nearest"
        alpha = "AlphaMode::Premultiplied" if command.get("alpha_mode") == "premultiplied" else "AlphaMode::Straight"
        lines.append("    list.blit(")
        lines.append(f"        {src}.clone(),")
        lines.append(f"        Rect {{ x: {sr[0]}, y: {sr[1]}, w: {sr[2]}, h: {sr[3]} }},")
        lines.append(f"        Rect {{ x: {dr[0]}, y: {dr[1]}, w: {dr[2]}, h: {dr[3]} }},")
        lines.append(f"        {filter_name}, {blend_rs(command.get('blend'))}, {alpha},")
        lines.append("    ).unwrap();")
    elif op == "blit_affine":
        sr = command["src_rect"]
        db = command["dst_bounds"]
        src = surface_rs(command["src"], resources, render_targets)
        filter_name = "Filter::Bilinear" if command.get("filter") == "bilinear" else "Filter::Nearest"
        alpha = "AlphaMode::Premultiplied" if command.get("alpha_mode") == "premultiplied" else "AlphaMode::Straight"
        lines.append("    list.blit_affine(")
        lines.append(f"        {src}.clone(),")
        lines.append(f"        Rect {{ x: {sr[0]}, y: {sr[1]}, w: {sr[2]}, h: {sr[3]} }},")
        lines.append(f"        Rect {{ x: {db[0]}, y: {db[1]}, w: {db[2]}, h: {db[3]} }},")
        lines.append(f"        {transform_rs(command.get('dst_to_src'))},")
        lines.append(f"        {filter_name}, {blend_rs(command.get('blend'))}, {alpha},")
        lines.append("    );")
    elif op == "draw_vertices":
        state = emit_rs_state(lines, command, idx)
        indices = ", ".join(f"{int(v)}u32" for v in command.get("indices", []))
        texture = f"Some({surface_rs(command['texture'], resources, render_targets)}.clone())" if command.get("texture") else "None"
        if command_uses_transform3d(command):
            lines.append("    list.draw_vertices_transform(")
            lines.append(f"        {primitive_rs(command['primitive'])},")
            lines.append("        vec![")
            for v in command["vertices"]:
                lines.append(f"            {vertex_rs(v)},")
            lines.append("        ],")
            lines.append(f"        vec![{indices}],")
            lines.append(f"        {texture},")
            lines.append(f"        {transform3d_rs(command)},")
            lines.append(f"        {state},")
            lines.append("    ).unwrap();")
        else:
            lines.append("    list.draw_vertices(")
            lines.append(f"        {primitive_rs(command['primitive'])},")
            lines.append("        vec![")
            for v in command["vertices"]:
                lines.append(f"            {vertex_rs(v)},")
            lines.append("        ],")
            lines.append(f"        vec![{indices}],")
            lines.append(f"        {texture},")
            lines.append(f"        {mvp_rs(command)},")
            lines.append(f"        {state},")
            lines.append("    ).unwrap();")
    elif op == "draw_mesh_material":
        state = emit_rs_state(lines, command, idx)
        if command_uses_transform3d(command):
            lines.append("    list.draw_mesh_material_transform(")
            lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
            lines.append(f"        {material_var(command['material'])}.clone(),")
            lines.append(f"        {transform3d_rs(command)},")
            lines.append(f"        {state},")
            lines.append("    ).unwrap();")
        else:
            lines.append("    list.draw_mesh_material(")
            lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
            lines.append(f"        {material_var(command['material'])}.clone(),")
            lines.append(f"        {mvp_rs(command)},")
            lines.append(f"        {state},")
            lines.append("    ).unwrap();")
    elif op == "draw_vertex_array":
        state = emit_rs_state(lines, command, idx)
        texture = f"Some({surface_rs(command['texture'], resources, render_targets)}.clone())" if command.get("texture") else "None"
        if command_uses_transform3d(command):
            lines.append("    list.draw_vertex_array_transform(")
            lines.append(f"        {vertex_array_var(command['vertex_array'])}.clone(),")
            lines.append(f"        {texture},")
            lines.append(f"        {transform3d_rs(command)},")
            lines.append(f"        {state},")
            lines.append("    ).unwrap();")
        else:
            lines.append("    list.draw_vertex_array(")
            lines.append(f"        {vertex_array_var(command['vertex_array'])}.clone(),")
            lines.append(f"        {texture},")
            lines.append(f"        {mvp_rs(command)},")
            lines.append(f"        {state},")
            lines.append("    ).unwrap();")
    elif op == "draw_vertex_array_material":
        state = emit_rs_state(lines, command, idx)
        if command_uses_transform3d(command):
            lines.append("    list.draw_vertex_array_material_transform(")
            lines.append(f"        {vertex_array_var(command['vertex_array'])}.clone(),")
            lines.append(f"        {material_var(command['material'])}.clone(),")
            lines.append(f"        {transform3d_rs(command)},")
            lines.append(f"        {state},")
            lines.append("    ).unwrap();")
        else:
            lines.append("    list.draw_vertex_array_material(")
            lines.append(f"        {vertex_array_var(command['vertex_array'])}.clone(),")
            lines.append(f"        {material_var(command['material'])}.clone(),")
            lines.append(f"        {mvp_rs(command)},")
            lines.append(f"        {state},")
            lines.append("    ).unwrap();")
    else:
        raise ValueError(f"unsupported multipass op {op}")


def render_target_capacity(vector: dict) -> int:
    return max(1, len(vector.get("render_targets", {})))


def layer_workspace_bytes_for_target(target: dict) -> int:
    return int(target["width"]) * int(target["height"]) * 4 * 8


def multipass_target_expr(name: str | None, final_name: str, render_targets: dict) -> str:
    if name is None or name == "final" or name == final_name:
        return "target"
    if name in render_targets:
        return rt_var(name)
    raise ValueError(f"unknown pass target {name}")


def emit_c_multipass_body(lines: list[str], vector: dict, status_mode: bool,
                          external_pixels: bool,
                          diag_capture: bool = False) -> None:
    # 中文：multi-pass 生成只构建现有 frame graph，不改变 pass 顺序或 planner 输入。
    # EN: Multi-pass generation builds the existing frame graph only; it does
    #     not reorder passes or change planner inputs.
    target = vector["target"]
    width = int(target["width"])
    height = int(target["height"])
    has_depth = bool(target.get("depth", False))
    has_stencil = bool(target.get("stencil", False))
    resources = vector.get("resources", {})
    meshes = vector.get("meshes", {})
    vertex_arrays = vector.get("vertex_arrays", {})
    render_targets = vector.get("render_targets", {})
    passes = vector["passes"]

    if not external_pixels:
        lines.append(f"  uint8_t pixels[{width}u * {height}u * 4u];")
    if has_depth:
        lines.append(f"  float depth[{width}u * {height}u];")
    if has_stencil:
        lines.append(f"  uint8_t stencil[{width}u * {height}u];")
    emit_c_render_target_decls(lines, render_targets)
    lines.append(f"  fgfx_resource_entry_t rt_entries[{render_target_capacity(vector)}];")
    lines.append("  fgfx_resource_registry_t registry;")
    emit_c_resources(lines, resources)
    emit_c_meshes(lines, meshes)
    emit_c_vertex_arrays(lines, vertex_arrays)
    lines.append("  fgfx_surface_t target;")
    lines.append(f"  fgfx_display_list_t lists[{len(passes)}];")
    lines.append(f"  fgfx_frame_graph_pass_t graph_passes[{len(passes)}];")
    lines.append("  fgfx_frame_graph_t graph;")
    lines.append("  fgfx_context_t ctx;")
    if status_mode:
        lines.append("  fgfx_status_t status;")
    lines.append("  size_t i;")
    max_layer_bytes = max(
        [layer_workspace_bytes_for_target(target)]
        + [layer_workspace_bytes_for_target(rt) for rt in render_targets.values()]
    )
    if has_layers(vector):
        lines.append(f"  uint8_t layer_pixels[{max_layer_bytes}u];")
        lines.append("  fgfx_layer_workspace_t layer_workspace;")
    lines.append("")

    lines.append("  memset(lists, 0, sizeof(lists));")
    lines.append("  memset(graph_passes, 0, sizeof(graph_passes));")
    lines.append("  memset(&graph, 0, sizeof(graph));")
    if status_mode:
        lines.append("  status = FGFX_OK;")
    if external_pixels:
        lines.append("  if (pixels == NULL)")
        lines.append("    {")
        lines.append("      return FGFX_ERR_INVALID;")
        lines.append("    }")
    lines.append(f"  for (i = 0; i < {height}u; i++)")
    lines.append("    {")
    lines.append(f"      memset(pixels + i * {'stride' if external_pixels else str(width * 4)}, 0, {width}u * 4u);")
    lines.append("    }")
    if has_depth:
        lines.append(f"  for (i = 0; i < {width}u * {height}u; i++)")
        lines.append("    {")
        lines.append("      depth[i] = 1.0f;")
        lines.append("    }")
    if has_stencil:
        lines.append("  memset(stencil, 0, sizeof(stencil));")
    emit_c_render_target_inits(lines, render_targets)
    lines.append(f"  target = (fgfx_surface_t){{{width}, {height}, {'stride' if external_pixels else width * 4}, FGFX_FORMAT_RGBA8888, pixels,")
    lines.append(f"                            {'depth' if has_depth else 'NULL'}, {width if has_depth else 0},")
    lines.append(f"                            {'stencil' if has_stencil else 'NULL'}, {width if has_stencil else 0}, 0}};")
    lines.append("  fgfx_resource_registry_init(&registry, rt_entries,")
    lines.append(f"                              sizeof(rt_entries) / sizeof(rt_entries[0]));")
    for rt_name in render_targets:
        rt = rt_var(rt_name)
        if status_mode:
            lines.append(f"  status = fgfx_resource_registry_register_render_target(&registry, &{rt}, 0);")
            lines.append("  if (status != FGFX_OK)")
            lines.append("    {")
            lines.append("      return status;")
            lines.append("    }")
        else:
            lines.append(f"  assert(fgfx_resource_registry_register_render_target(&registry, &{rt}, 0) == FGFX_OK);")
    lines.append("  fgfx_context_init(&ctx);")
    if has_layers(vector):
        lines.append("  fgfx_layer_workspace_init(&layer_workspace, layer_pixels, sizeof(layer_pixels));")

    for pass_index, render_pass in enumerate(passes):
        pass_textures = render_pass.get("textures", {})
        pass_materials = render_pass.get("materials", {})
        emit_c_pass_textures(lines, pass_textures, resources, render_targets, status_mode)
        emit_c_materials(lines, pass_materials, "fgfx_scene_rgba" if status_mode else "rgba")
        commands = render_pass.get("commands", [])
        list_var = f"lists[{pass_index}]"
        if status_mode:
            lines.append(f"  status = fgfx_display_list_init(&{list_var}, {len(commands) + 4});")
            lines.append("  if (status != FGFX_OK)")
            lines.append("    {")
            lines.append("      return status;")
            lines.append("    }")
        else:
            lines.append(f"  assert(fgfx_display_list_init(&{list_var}, {len(commands) + 4}) == FGFX_OK);")
        for idx, command in enumerate(commands):
            emit_c_multipass_command(lines, command, f"{pass_index}_{idx}",
                                     resources, render_targets,
                                     "fgfx_scene_rgba" if status_mode else "rgba",
                                     status_mode, list_var)
            if status_mode:
                lines.append("  if (status != FGFX_OK)")
                lines.append("    {")
                lines.append(f"      fgfx_display_list_deinit(&{list_var});")
                lines.append("      return status;")
                lines.append("    }")
        target_expr = multipass_target_expr(render_pass.get("target"), "final", render_targets)
        lines.append(f"  graph_passes[{pass_index}].name = \"pass_{pass_index}\";")
        lines.append(f"  graph_passes[{pass_index}].target = &{target_expr};")
        lines.append(f"  graph_passes[{pass_index}].list = &{list_var};")
        if pass_has_layers(render_pass):
            lines.append(f"  graph_passes[{pass_index}].layer_workspace = &layer_workspace;")

    lines.append("  graph.passes = graph_passes;")
    lines.append(f"  graph.pass_count = {len(passes)};")
    if diag_capture:
        lines.append("  fgfx_scene_diag_capture_graph(&graph);")
    if status_mode:
        lines.append("  status = fgfx_context_render_frame_graph(&ctx, &graph);")
        lines.append(f"  for (i = 0; i < {len(passes)}; i++)")
        lines.append("    {")
        lines.append("      fgfx_display_list_deinit(&lists[i]);")
        lines.append("    }")
        lines.append("  if (status != FGFX_OK)")
        lines.append("    {")
        lines.append("      return status;")
        lines.append("    }")
    else:
        lines.append("  assert(fgfx_context_render_frame_graph(&ctx, &graph) == FGFX_OK);")
        lines.append(f"  for (i = 0; i < {len(passes)}; i++)")
        lines.append("    {")
        lines.append("      fgfx_display_list_deinit(&lists[i]);")
        lines.append("    }")
        written_targets = {
            multipass_target_expr(render_pass.get("target"), "final", render_targets)
            for render_pass in passes
        }
        for target_expr in sorted(written_targets):
            if target_expr != "target":
                lines.append(f"  assert({target_expr}.generation != 0u);")


def emit_rs_multipass_body(lines: list[str], vector: dict,
                           diag_capture: bool = False) -> None:
    target = vector["target"]
    width = int(target["width"])
    height = int(target["height"])
    resources = vector.get("resources", {})
    meshes = vector.get("meshes", {})
    vertex_arrays = vector.get("vertex_arrays", {})
    render_targets = vector.get("render_targets", {})

    lines.append(f"    let mut target = Surface::new({width}, {height}, Format::Rgba8888);")
    if target.get("depth", False):
        lines.append("    target = target.with_depth();")
    if target.get("stencil", False):
        lines.append("    target = target.with_stencil();")
    emit_rs_resources(lines, resources)
    emit_rs_meshes(lines, meshes)
    emit_rs_vertex_arrays(lines, vertex_arrays)
    emit_rs_render_targets(lines, render_targets)
    lines.append(f"    let mut registry = ResourceRegistry::new({render_target_capacity(vector)});")
    for rt_name in render_targets:
        rt = rt_var(rt_name)
        lines.append(f"    registry.register_render_target(&mut {rt}, 0).unwrap();")
    if has_layers(vector):
        max_layer_bytes = max(
            [layer_workspace_bytes_for_target(target)]
            + [layer_workspace_bytes_for_target(rt) for rt in render_targets.values()]
        )
        lines.append(f"    let mut layer_workspace = LayerWorkspace::new({max_layer_bytes});")

    if diag_capture:
        lines.append("    {")
        for pass_index, render_pass in enumerate(vector["passes"]):
            emit_rs_pass_textures(lines, render_pass.get("textures", {}))
            emit_rs_materials(lines, render_pass.get("materials", {}))
            lines.append("    let mut list = DisplayList::default();")
            for idx, command in enumerate(render_pass.get("commands", [])):
                emit_rs_multipass_command(lines, command, f"{pass_index}_{idx}",
                                          resources, render_targets)
            lines.append(f"    let diag_list_{pass_index} = list;")
        lines.append("    let mut diag_passes = Vec::new();")
        for pass_index, render_pass in enumerate(vector["passes"]):
            target_name = render_pass.get("target")
            target_expr = multipass_target_expr(target_name, "final", render_targets)
            if pass_has_layers(render_pass):
                lines.append(
                    f"    diag_passes.push(FrameGraphPass::new(&mut {target_expr}, diag_list_{pass_index})"
                )
                lines.append("        .with_layer_workspace(&mut layer_workspace));")
            else:
                lines.append(
                    f"    diag_passes.push(FrameGraphPass::new(&mut {target_expr}, diag_list_{pass_index}));"
                )
        lines.append("    let graph = FrameGraph::new(diag_passes);")
        lines.append("    fgfx_scene_diag_capture_graph(&graph);")
        lines.append("    }")

    for pass_index, render_pass in enumerate(vector["passes"]):
        emit_rs_pass_textures(lines, render_pass.get("textures", {}))
        emit_rs_materials(lines, render_pass.get("materials", {}))
        lines.append("    let mut list = DisplayList::default();")
        for idx, command in enumerate(render_pass.get("commands", [])):
            emit_rs_multipass_command(lines, command, f"{pass_index}_{idx}",
                                      resources, render_targets)
        target_name = render_pass.get("target")
        target_expr = multipass_target_expr(target_name, "final", render_targets)
        lines.append("    {")
        if pass_has_layers(render_pass):
            lines.append(f"        let pass = FrameGraphPass::new(&mut {target_expr}, list)")
            lines.append("            .with_layer_workspace(&mut layer_workspace);")
        else:
            lines.append(f"        let pass = FrameGraphPass::new(&mut {target_expr}, list);")
        lines.append("        let mut graph = FrameGraph::new(vec![pass]);")
        lines.append("        SoftBackend.render_frame_graph(&mut graph).unwrap();")
        lines.append("    }")
        if target_expr != "target":
            lines.append(f"    registry.sync_surface(&{target_expr}).unwrap();")


def generate_clang(vectors: list[tuple[Path, dict]], output: Path) -> None:
    # 中文：这是直接 C 单元测试生成，不包含 diagnostics scaffold。
    # EN: This generates direct C unit tests and does not include diagnostics
    #     scaffolding.
    lines = [
        "/* Generated by tools/fgfx_vector_codegen.py. Do not edit. */",
        "",
        "static void fgfx_vec_expect_color(fgfx_color_t got, fgfx_color_t expected)",
        "{",
        "  assert(got.r == expected.r);",
        "  assert(got.g == expected.g);",
        "  assert(got.b == expected.b);",
        "  assert(got.a == expected.a);",
        "}",
        "",
        "static void fgfx_vec_expect_approx(fgfx_color_t got, fgfx_color_t expected, int tol)",
        "{",
        "  assert((got.r > expected.r ? got.r - expected.r : expected.r - got.r) <= tol);",
        "  assert((got.g > expected.g ? got.g - expected.g : expected.g - got.g) <= tol);",
        "  assert((got.b > expected.b ? got.b - expected.b : expected.b - got.b) <= tol);",
        "  assert((got.a > expected.a ? got.a - expected.a : expected.a - got.a) <= tol);",
        "}",
        "",
    ]

    test_names = []
    for path, vector in vectors:
        test = f"fgfx_vector_{ident(vector.get('name', path.stem))}"
        test_names.append(test)
        if "passes" in vector:
            target = vector["target"]
            width = int(target["width"])
            lines.append(f"static void {test}(void)")
            lines.append("{")
            emit_c_multipass_body(lines, vector, False, False)
            for check in vector["checks"]:
                if "pixel" in check:
                    x, y = check["pixel"]
                    if "rgba" in check:
                        lines.append(f"  fgfx_vec_expect_color(pixel(pixels, {width}, {x}, {y}), {color_c(check['rgba'])});")
                    else:
                        tol = int(check.get("tolerance", 0))
                        lines.append(f"  fgfx_vec_expect_approx(pixel(pixels, {width}, {x}, {y}), {color_c(check['approx'])}, {tol});")
                elif "pixel_not" in check:
                    x, y = check["pixel_not"]
                    c = check["rgba"]
                    lines.append("  {")
                    lines.append(f"    fgfx_color_t got = pixel(pixels, {width}, {x}, {y});")
                    lines.append(f"    fgfx_color_t expected = (fgfx_color_t){{{c[0]}, {c[1]}, {c[2]}, {c[3]}}};")
                    lines.append("    assert(got.r != expected.r || got.g != expected.g ||")
                    lines.append("           got.b != expected.b || got.a != expected.a);")
                    lines.append("  }")
                elif "depth_less_than" in check:
                    x, y, value = check["depth_less_than"]
                    lines.append(f"  assert(depth[{y}u * {width}u + {x}u] < {value}f);")
                elif "stencil_equals" in check:
                    x, y, value = check["stencil_equals"]
                    lines.append(f"  assert(stencil[{y}u * {width}u + {x}u] == {int(value)}u);")
                else:
                    raise ValueError(f"unsupported check in {path}: {check}")
            lines.append("}")
            lines.append("")
            continue
        target = vector["target"]
        width = int(target["width"])
        height = int(target["height"])
        has_depth = bool(target.get("depth", False))
        has_stencil = bool(target.get("stencil", False))
        resources = vector.get("resources", {})
        meshes = vector.get("meshes", {})
        vertex_arrays = vector.get("vertex_arrays", {})
        textures = vector.get("textures", {})
        materials = vector.get("materials", {})
        needs_default_mask = any(cmd.get("op") == "mask_blend" and
                                 cmd.get("mask") not in resources
                                 for cmd in vector["commands"])

        lines.append(f"static void {test}(void)")
        lines.append("{")
        lines.append(f"  uint8_t pixels[{width}u * {height}u * 4u];")
        if has_depth:
            lines.append(f"  float depth[{width}u * {height}u];")
        if has_stencil:
            lines.append(f"  uint8_t stencil[{width}u * {height}u];")
        if needs_default_mask:
            lines.append("  uint8_t mask_pixels[8u * 8u];")
            lines.append("  fgfx_surface_t mask;")
        emit_c_resources(lines, resources)
        emit_c_meshes(lines, meshes)
        emit_c_vertex_arrays(lines, vertex_arrays)
        emit_c_textures(lines, textures)
        emit_c_materials(lines, materials)
        lines.append("  fgfx_surface_t target;")
        lines.append("  fgfx_display_list_t list;")
        lines.append("  fgfx_context_t ctx;")
        if has_depth:
            lines.append("  size_t i;")
        lines.append("")
        lines.append("  memset(pixels, 0, sizeof(pixels));")
        if has_depth:
            lines.append("  for (i = 0; i < sizeof(depth) / sizeof(depth[0]); i++)")
            lines.append("    {")
            lines.append("      depth[i] = 1.0f;")
            lines.append("    }")
        if has_stencil:
            lines.append("  memset(stencil, 0, sizeof(stencil));")
        if needs_default_mask:
            lines.append("  memset(mask_pixels, 255, sizeof(mask_pixels));")
            lines.append(f"  mask = (fgfx_surface_t){{{8}, {8}, {8}, FGFX_FORMAT_A8, mask_pixels, NULL, 0, NULL, 0, 0}};")
        lines.append(f"  target = (fgfx_surface_t){{{width}, {height}, {width * 4}, FGFX_FORMAT_RGBA8888, pixels,")
        lines.append(f"                            {'depth' if has_depth else 'NULL'}, {width if has_depth else 0},")
        lines.append(f"                            {'stencil' if has_stencil else 'NULL'}, {width if has_stencil else 0}, 0}};")
        lines.append(f"  assert(fgfx_display_list_init(&list, {len(vector['commands']) + 4}) == FGFX_OK);")

        for idx, command in enumerate(vector["commands"]):
            op = command["op"]
            if op == "push_state":
                lines.append("  assert(fgfx_dl_push_state(&list) == FGFX_OK);")
            elif op == "pop_state":
                lines.append("  assert(fgfx_dl_pop_state(&list) == FGFX_OK);")
            elif op == "clip_rect":
                r = command["rect"]
                lines.append(f"  assert(fgfx_dl_clip_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}}) == FGFX_OK);")
            elif op == "set_transform":
                transform = f"state_transform_{idx}"
                lines.append(f"  fgfx_transform2d_t {transform} = {transform_c(command.get('transform'))};")
                lines.append(f"  assert(fgfx_dl_set_transform(&list, {transform}) == FGFX_OK);")
            elif op == "concat_transform":
                transform = f"state_transform_{idx}"
                lines.append(f"  fgfx_transform2d_t {transform} = {transform_c(command.get('transform'))};")
                lines.append(f"  assert(fgfx_dl_concat_transform(&list, {transform}) == FGFX_OK);")
            elif op == "reset_transform":
                lines.append("  assert(fgfx_dl_reset_transform(&list) == FGFX_OK);")
            elif op == "set_opacity":
                lines.append(f"  assert(fgfx_dl_set_opacity(&list, {int(command['opacity'])}) == FGFX_OK);")
            elif op == "begin_layer":
                r = command["bounds"]
                lines.append(f"  assert(fgfx_dl_begin_layer(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                              {int(command.get('opacity', 255))}, {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "end_layer":
                lines.append("  assert(fgfx_dl_end_layer(&list) == FGFX_OK);")
            elif op == "clear":
                lines.append(f"  assert(fgfx_dl_clear(&list, {color_c(command['color'])}) == FGFX_OK);")
            elif op == "fill_rect":
                r = command["rect"]
                lines.append(f"  assert(fgfx_dl_fill_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                           {color_c(command['color'])}, {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "stroke_rect":
                r = command["rect"]
                thickness = int(command.get("thickness", 1))
                lines.append(f"  assert(fgfx_dl_stroke_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                             {thickness}, {color_c(command['color'])},")
                lines.append(f"                             {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "stroke_rect_styled":
                r = command["rect"]
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  assert(fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                    &{style}, {color_c(command['color'])},")
                lines.append(f"                                    {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "fill_rounded_rect":
                r = command["rect"]
                radius = int(command.get("radius", 0))
                lines.append(f"  assert(fgfx_dl_fill_rounded_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                    {radius}, {color_c(command['color'])},")
                lines.append(f"                                    {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "fill_rounded_rect_radii":
                r = command["rect"]
                lines.append(f"  assert(fgfx_dl_fill_rounded_rect_radii(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                          {corner_radii_c(command.get('corner_radii'))},")
                lines.append(f"                                          {color_c(command['color'])}, {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "stroke_rounded_rect":
                r = command["rect"]
                radius = int(command.get("radius", 0))
                thickness = int(command.get("thickness", 1))
                lines.append(f"  assert(fgfx_dl_stroke_rounded_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                      {radius}, {thickness}, {color_c(command['color'])},")
                lines.append(f"                                      {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "stroke_rounded_rect_radii":
                r = command["rect"]
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  assert(fgfx_dl_stroke_rounded_rect_radii(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                            {corner_radii_c(command.get('corner_radii'))}, &{style},")
                lines.append(f"                                            {color_c(command['color'])}, {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "fill_ellipse":
                r = command["rect"]
                lines.append(f"  assert(fgfx_dl_fill_ellipse(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                              {color_c(command['color'])}, {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "stroke_ellipse":
                r = command["rect"]
                thickness = int(command.get("thickness", 1))
                lines.append(f"  assert(fgfx_dl_stroke_ellipse(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                {thickness}, {color_c(command['color'])},")
                lines.append(f"                                {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "stroke_ellipse_styled":
                r = command["rect"]
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  assert(fgfx_dl_stroke_ellipse_styled(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                      &{style}, {color_c(command['color'])},")
                lines.append(f"                                      {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "line":
                p0 = command["from"]
                p1 = command["to"]
                lines.append(f"  assert(fgfx_dl_line(&list, {p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
                lines.append(f"                       {color_c(command['color'])}, {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "line_styled":
                p0 = command["from"]
                p1 = command["to"]
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  assert(fgfx_dl_line_styled(&list, {p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
                lines.append(f"                             &{style}, {color_c(command['color'])},")
                lines.append(f"                             {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "gradient_rect":
                r = command["rect"]
                vertical = command.get("axis") == "vertical"
                lines.append(f"  assert(fgfx_dl_gradient_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                               {color_c(command['from'])}, {color_c(command['to'])},")
                lines.append(f"                               {'true' if vertical else 'false'}, {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "mask_blend":
                mr = command["mask_rect"]
                dr = command["dst_rect"]
                mask_var = resource_var(command["mask"]) if command.get("mask") in resources else "mask"
                lines.append(f"  assert(fgfx_dl_mask_blend(&list, &{mask_var}, (fgfx_rect_t){{{mr[0]}, {mr[1]}, {mr[2]}, {mr[3]}}},")
                lines.append(f"                            (fgfx_rect_t){{{dr[0]}, {dr[1]}, {dr[2]}, {dr[3]}}},")
                lines.append(f"                            {color_c(command['color'])}, {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "blit":
                sr = command["src_rect"]
                dr = command["dst_rect"]
                src = resource_var(command["src"])
                filter_name = "FGFX_FILTER_BILINEAR" if command.get("filter") == "bilinear" else "FGFX_FILTER_NEAREST"
                alpha = "FGFX_ALPHA_PREMULTIPLIED" if command.get("alpha_mode") == "premultiplied" else "FGFX_ALPHA_STRAIGHT"
                lines.append(f"  assert(fgfx_dl_blit(&list, &{src}, (fgfx_rect_t){{{sr[0]}, {sr[1]}, {sr[2]}, {sr[3]}}},")
                lines.append(f"                      (fgfx_rect_t){{{dr[0]}, {dr[1]}, {dr[2]}, {dr[3]}}},")
                lines.append(f"                      {filter_name}, {blend_c(command.get('blend'))}, {alpha}) == FGFX_OK);")
            elif op == "blit_affine":
                sr = command["src_rect"]
                db = command["dst_bounds"]
                src = resource_var(command["src"])
                transform = f"transform_{idx}"
                filter_name = "FGFX_FILTER_BILINEAR" if command.get("filter") == "bilinear" else "FGFX_FILTER_NEAREST"
                alpha = "FGFX_ALPHA_PREMULTIPLIED" if command.get("alpha_mode") == "premultiplied" else "FGFX_ALPHA_STRAIGHT"
                lines.append(f"  fgfx_transform2d_t {transform} = {transform_c(command.get('dst_to_src'))};")
                lines.append(f"  assert(fgfx_dl_blit_affine(&list, &{src}, (fgfx_rect_t){{{sr[0]}, {sr[1]}, {sr[2]}, {sr[3]}}},")
                lines.append(f"                             (fgfx_rect_t){{{db[0]}, {db[1]}, {db[2]}, {db[3]}}},")
                lines.append(f"                             {transform}, {filter_name},")
                lines.append(f"                             {blend_c(command.get('blend'))}, {alpha}) == FGFX_OK);")
            elif op == "fill_path":
                points = command["points"]
                arr = f"points_{idx}"
                lines.append(f"  fgfx_point_t {arr}[{len(points)}] = {{")
                for point in points:
                    lines.append(f"    {{{point[0]}, {point[1]}}},")
                lines.append("  };")
                lines.append(f"  assert(fgfx_dl_fill_path(&list, {arr}, {len(points)}, {color_c(command['color'])},")
                lines.append(f"                           {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "stroke_path":
                points = command["points"]
                arr = f"points_{idx}"
                lines.append(f"  fgfx_point_t {arr}[{len(points)}] = {{")
                for point in points:
                    lines.append(f"    {{{point[0]}, {point[1]}}},")
                lines.append("  };")
                lines.append(f"  assert(fgfx_dl_stroke_path(&list, {arr}, {len(points)}, {'true' if command.get('closed', False) else 'false'},")
                lines.append(f"                             {color_c(command['color'])}, {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "stroke_path_styled":
                points = command["points"]
                arr = f"points_{idx}"
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  fgfx_point_t {arr}[{len(points)}] = {{")
                for point in points:
                    lines.append(f"    {{{point[0]}, {point[1]}}},")
                lines.append("  };")
                lines.append(f"  assert(fgfx_dl_stroke_path_styled(&list, {arr}, {len(points)}, {'true' if command.get('closed', False) else 'false'},")
                lines.append(f"                                    &{style}, {color_c(command['color'])},")
                lines.append(f"                                    {blend_c(command.get('blend'))}) == FGFX_OK);")
            elif op == "draw_vertices":
                vertices = command["vertices"]
                arr = f"vertices_{idx}"
                state = emit_c_state(lines, command, str(idx))
                indices = command.get("indices", [])
                tex = resource_var(command["texture"]) if command.get("texture") else "NULL"
                lines.append(f"  fgfx_vertex_t {arr}[{len(vertices)}] = {{")
                for v in vertices:
                    lines.append(f"    {vertex_c(v)},")
                lines.append("  };")
                if indices:
                    idx_arr = f"indices_{idx}"
                    values = ", ".join(f"{int(v)}u" for v in indices)
                    lines.append(f"  uint32_t {idx_arr}[{len(indices)}] = {{{values}}};")
                else:
                    idx_arr = "NULL"
                if command_uses_transform3d(command):
                    transform = transform3d_c(lines, command, idx)
                    lines.append(f"  assert(fgfx_dl_draw_vertices_transform_ex(&list, {primitive_c(command['primitive'])},")
                    lines.append(f"                                             {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
                    lines.append(f"                                             {'&' + tex if tex != 'NULL' else 'NULL'}, &{transform}, &{state}) == FGFX_OK);")
                else:
                    mvp = mvp_c(lines, command, idx)
                    lines.append(f"  assert(fgfx_dl_draw_vertices_ex(&list, {primitive_c(command['primitive'])},")
                    lines.append(f"                                   {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
                    lines.append(f"                                   {'&' + tex if tex != 'NULL' else 'NULL'}, {mvp}, &{state}) == FGFX_OK);")
            elif op == "draw_mesh":
                state = emit_c_state(lines, command, str(idx))
                mesh = mesh_var(command["mesh"])
                tex = resource_var(command["texture"]) if command.get("texture") else "NULL"
                if command_uses_transform3d(command):
                    transform = transform3d_c(lines, command, idx)
                    lines.append(f"  assert(fgfx_dl_draw_mesh_transform_ex(&list, &{mesh},")
                    lines.append(f"                                        {'&' + tex if tex != 'NULL' else 'NULL'}, &{transform}, &{state}) == FGFX_OK);")
                else:
                    mvp = mvp_c(lines, command, idx)
                    lines.append(f"  assert(fgfx_dl_draw_mesh_ex(&list, &{mesh},")
                    lines.append(f"                              {'&' + tex if tex != 'NULL' else 'NULL'}, {mvp}, &{state}) == FGFX_OK);")
            elif op == "draw_vertices_material":
                vertices = command["vertices"]
                arr = f"vertices_{idx}"
                state = emit_c_state(lines, command, str(idx))
                indices = command.get("indices", [])
                mat = material_var(command["material"])
                lines.append(f"  fgfx_vertex_t {arr}[{len(vertices)}] = {{")
                for v in vertices:
                    lines.append(f"    {vertex_c(v)},")
                lines.append("  };")
                if indices:
                    idx_arr = f"indices_{idx}"
                    values = ", ".join(f"{int(v)}u" for v in indices)
                    lines.append(f"  uint32_t {idx_arr}[{len(indices)}] = {{{values}}};")
                else:
                    idx_arr = "NULL"
                if command_uses_transform3d(command):
                    transform = transform3d_c(lines, command, idx)
                    lines.append(f"  assert(fgfx_dl_draw_vertices_material_transform_ex(&list, {primitive_c(command['primitive'])},")
                    lines.append(f"                                                      {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
                    lines.append(f"                                                      &{mat}, &{transform}, &{state}) == FGFX_OK);")
                else:
                    mvp = mvp_c(lines, command, idx)
                    lines.append(f"  assert(fgfx_dl_draw_vertices_material_ex(&list, {primitive_c(command['primitive'])},")
                    lines.append(f"                                            {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
                    lines.append(f"                                            &{mat}, {mvp}, &{state}) == FGFX_OK);")
            elif op == "draw_mesh_material":
                state = emit_c_state(lines, command, str(idx))
                mesh = mesh_var(command["mesh"])
                mat = material_var(command["material"])
                if command_uses_transform3d(command):
                    transform = transform3d_c(lines, command, idx)
                    lines.append(f"  assert(fgfx_dl_draw_mesh_material_transform_ex(&list, &{mesh},")
                    lines.append(f"                                                 &{mat}, &{transform}, &{state}) == FGFX_OK);")
                else:
                    mvp = mvp_c(lines, command, idx)
                    lines.append(f"  assert(fgfx_dl_draw_mesh_material_ex(&list, &{mesh},")
                    lines.append(f"                                       &{mat}, {mvp}, &{state}) == FGFX_OK);")
            elif op in ("draw_vertex_array", "draw_vertex_array_material"):
                emit_c_multipass_command(lines, command, str(idx), resources, {},
                                         "rgba", False)
            else:
                raise ValueError(f"unsupported op {op} in {path}")

        lines.append("  fgfx_context_init(&ctx);")
        if has_layers(vector):
            lines.append(f"  uint8_t layer_pixels[{width * height * 4 * 8}];")
            lines.append("  fgfx_layer_workspace_t layer_workspace;")
            lines.append("  fgfx_layer_workspace_init(&layer_workspace, layer_pixels, sizeof(layer_pixels));")
            lines.append("  assert(fgfx_context_render_with_workspace(&ctx, &list, &target,")
            lines.append("                                           &layer_workspace) == FGFX_OK);")
        else:
            lines.append("  assert(fgfx_context_render(&ctx, &list, &target) == FGFX_OK);")
        for check in vector["checks"]:
            if "pixel" in check:
                x, y = check["pixel"]
                if "rgba" in check:
                    lines.append(f"  fgfx_vec_expect_color(pixel(pixels, {width}, {x}, {y}), {color_c(check['rgba'])});")
                else:
                    tol = int(check.get("tolerance", 0))
                    lines.append(f"  fgfx_vec_expect_approx(pixel(pixels, {width}, {x}, {y}), {color_c(check['approx'])}, {tol});")
            elif "pixel_not" in check:
                x, y = check["pixel_not"]
                c = check["rgba"]
                lines.append("  {")
                lines.append(f"    fgfx_color_t got = pixel(pixels, {width}, {x}, {y});")
                lines.append(f"    fgfx_color_t expected = (fgfx_color_t){{{c[0]}, {c[1]}, {c[2]}, {c[3]}}};")
                lines.append("    assert(got.r != expected.r || got.g != expected.g ||")
                lines.append("           got.b != expected.b || got.a != expected.a);")
                lines.append("  }")
            elif "depth_less_than" in check:
                x, y, value = check["depth_less_than"]
                lines.append(f"  assert(depth[{y}u * {width}u + {x}u] < {value}f);")
            elif "stencil_equals" in check:
                x, y, value = check["stencil_equals"]
                lines.append(f"  assert(stencil[{y}u * {width}u + {x}u] == {int(value)}u);")
            else:
                raise ValueError(f"unsupported check in {path}: {check}")
        lines.append("  fgfx_display_list_deinit(&list);")
        lines.append("}")
        lines.append("")

    lines.append("static void fgfx_run_vector_tests(void)")
    lines.append("{")
    for test in test_names:
        lines.append(f"  {test}();")
    lines.append("}")
    lines.append("")
    output.write_text("\n".join(lines), encoding="utf-8")


def generate_rust(vectors: list[tuple[Path, dict]], output: Path) -> None:
    # 中文：Rust 测试与 C 测试共享同一 vector 输入，golden 差异应来自实现而非样例。
    # EN: Rust and C tests share vector input, so golden differences should come
    #     from implementation behavior, not test data.
    lines = [
        "// Generated by tools/fgfx_vector_codegen.py. Do not edit.",
        "",
        "fn fgfx_vec_expect_approx(got: Color, expected: Color, tolerance: u8) {",
        "    assert!(got.r.abs_diff(expected.r) <= tolerance);",
        "    assert!(got.g.abs_diff(expected.g) <= tolerance);",
        "    assert!(got.b.abs_diff(expected.b) <= tolerance);",
        "    assert!(got.a.abs_diff(expected.a) <= tolerance);",
        "}",
        "",
    ]

    for path, vector in vectors:
        test = f"vector_{ident(vector.get('name', path.stem))}"
        if "passes" in vector:
            lines.append("#[test]")
            lines.append(f"fn {test}() {{")
            emit_rs_multipass_body(lines, vector)
            for check in vector["checks"]:
                if "pixel" in check:
                    x, y = check["pixel"]
                    if "rgba" in check:
                        lines.append(f"    assert_eq!(read_pixel(&target, {x}, {y}), {color_rs(check['rgba'])});")
                    else:
                        tol = int(check.get("tolerance", 0))
                        lines.append(f"    fgfx_vec_expect_approx(read_pixel(&target, {x}, {y}), {color_rs(check['approx'])}, {tol});")
                elif "pixel_not" in check:
                    x, y = check["pixel_not"]
                    lines.append(f"    assert_ne!(read_pixel(&target, {x}, {y}), {color_rs(check['rgba'])});")
                elif "depth_less_than" in check:
                    x, y, value = check["depth_less_than"]
                    lines.append(f"    assert!(target.depth.as_ref().unwrap()[{y}usize * {int(vector['target']['width'])}usize + {x}usize] < {value}f32);")
                elif "stencil_equals" in check:
                    x, y, value = check["stencil_equals"]
                    lines.append(f"    assert_eq!(target.stencil.as_ref().unwrap()[{y}usize * {int(vector['target']['width'])}usize + {x}usize], {int(value)}u8);")
                else:
                    raise ValueError(f"unsupported check in {path}: {check}")
            lines.append("}")
            lines.append("")
            continue
        target = vector["target"]
        width = int(target["width"])
        height = int(target["height"])
        has_depth = bool(target.get("depth", False))
        has_stencil = bool(target.get("stencil", False))
        resources = vector.get("resources", {})
        meshes = vector.get("meshes", {})
        vertex_arrays = vector.get("vertex_arrays", {})
        textures = vector.get("textures", {})
        materials = vector.get("materials", {})

        lines.append("#[test]")
        lines.append(f"fn {test}() {{")
        lines.append(f"    let mut target = Surface::new({width}, {height}, Format::Rgba8888);")
        if has_depth:
            lines.append("    target = target.with_depth();")
        if has_stencil:
            lines.append("    target = target.with_stencil();")
        lines.append("    let mut list = DisplayList::default();")
        emit_rs_resources(lines, resources)
        emit_rs_meshes(lines, meshes)
        emit_rs_vertex_arrays(lines, vertex_arrays)
        emit_rs_textures(lines, textures)
        emit_rs_materials(lines, materials)

        for idx, command in enumerate(vector["commands"]):
            op = command["op"]
            if op == "push_state":
                lines.append("    list.push_state().unwrap();")
            elif op == "pop_state":
                lines.append("    list.pop_state().unwrap();")
            elif op == "clip_rect":
                r = command["rect"]
                lines.append(f"    list.clip_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }});")
            elif op == "set_transform":
                lines.append(f"    list.set_transform({transform_rs(command.get('transform'))});")
            elif op == "concat_transform":
                lines.append(f"    list.concat_transform({transform_rs(command.get('transform'))});")
            elif op == "reset_transform":
                lines.append("    list.reset_transform();")
            elif op == "set_opacity":
                lines.append(f"    list.set_opacity({int(command['opacity'])});")
            elif op == "begin_layer":
                r = command["bounds"]
                lines.append(f"    list.begin_layer(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {int(command.get('opacity', 255))}, {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "end_layer":
                lines.append("    list.end_layer().unwrap();")
            elif op == "clear":
                lines.append(f"    list.clear({color_rs(command['color'])});")
            elif op == "fill_rect":
                r = command["rect"]
                lines.append(f"    list.fill_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_rect":
                r = command["rect"]
                thickness = int(command.get("thickness", 1))
                lines.append(f"    list.stroke_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {thickness}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_rect_styled":
                r = command["rect"]
                lines.append(f"    list.stroke_rect_styled(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "fill_rounded_rect":
                r = command["rect"]
                radius = int(command.get("radius", 0))
                lines.append(f"    list.fill_rounded_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {radius}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "fill_rounded_rect_radii":
                r = command["rect"]
                lines.append(f"    list.fill_rounded_rect_radii(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {corner_radii_rs(command.get('corner_radii'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))});")
            elif op == "stroke_rounded_rect":
                r = command["rect"]
                radius = int(command.get("radius", 0))
                thickness = int(command.get("thickness", 1))
                lines.append(f"    list.stroke_rounded_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {radius}, {thickness}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_rounded_rect_radii":
                r = command["rect"]
                lines.append(f"    list.stroke_rounded_rect_radii(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {corner_radii_rs(command.get('corner_radii'))}, {stroke_style_rs(command.get('stroke_style'))},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "fill_ellipse":
                r = command["rect"]
                lines.append(f"    list.fill_ellipse(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_ellipse":
                r = command["rect"]
                thickness = int(command.get("thickness", 1))
                lines.append(f"    list.stroke_ellipse(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {thickness}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_ellipse_styled":
                r = command["rect"]
                lines.append(f"    list.stroke_ellipse_styled(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "line":
                p0 = command["from"]
                p1 = command["to"]
                lines.append(f"    list.line({p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "line_styled":
                p0 = command["from"]
                p1 = command["to"]
                lines.append(f"    list.line_styled({p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
                lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "gradient_rect":
                r = command["rect"]
                vertical = command.get("axis") == "vertical"
                lines.append("    list.gradient_rect(")
                lines.append(f"        Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {color_rs(command['from'])}, {color_rs(command['to'])},")
                lines.append(f"        {'true' if vertical else 'false'}, {blend_rs(command.get('blend'))},")
                lines.append("    );")
            elif op == "mask_blend":
                mr = command["mask_rect"]
                dr = command["dst_rect"]
                if command.get("mask") in resources:
                    mask_expr = f"{resource_var(command['mask'])}.clone()"
                else:
                    mask_expr = "mask"
                    lines.append("    let mut mask = Surface::new(8, 8, Format::A8);")
                    lines.append("    mask.pixels.fill(255);")
                lines.append("    list.mask_blend(")
                lines.append(f"        {mask_expr},")
                lines.append(f"        Rect {{ x: {mr[0]}, y: {mr[1]}, w: {mr[2]}, h: {mr[3]} }},")
                lines.append(f"        Rect {{ x: {dr[0]}, y: {dr[1]}, w: {dr[2]}, h: {dr[3]} }},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))},")
                lines.append("    ).unwrap();")
            elif op == "blit":
                sr = command["src_rect"]
                dr = command["dst_rect"]
                src = resource_var(command["src"])
                filter_name = "Filter::Bilinear" if command.get("filter") == "bilinear" else "Filter::Nearest"
                alpha = "AlphaMode::Premultiplied" if command.get("alpha_mode") == "premultiplied" else "AlphaMode::Straight"
                lines.append("    list.blit(")
                lines.append(f"        {src}.clone(),")
                lines.append(f"        Rect {{ x: {sr[0]}, y: {sr[1]}, w: {sr[2]}, h: {sr[3]} }},")
                lines.append(f"        Rect {{ x: {dr[0]}, y: {dr[1]}, w: {dr[2]}, h: {dr[3]} }},")
                lines.append(f"        {filter_name}, {blend_rs(command.get('blend'))}, {alpha},")
                lines.append("    ).unwrap();")
            elif op == "blit_affine":
                sr = command["src_rect"]
                db = command["dst_bounds"]
                src = resource_var(command["src"])
                filter_name = "Filter::Bilinear" if command.get("filter") == "bilinear" else "Filter::Nearest"
                alpha = "AlphaMode::Premultiplied" if command.get("alpha_mode") == "premultiplied" else "AlphaMode::Straight"
                lines.append("    list.blit_affine(")
                lines.append(f"        {src}.clone(),")
                lines.append(f"        Rect {{ x: {sr[0]}, y: {sr[1]}, w: {sr[2]}, h: {sr[3]} }},")
                lines.append(f"        Rect {{ x: {db[0]}, y: {db[1]}, w: {db[2]}, h: {db[3]} }},")
                lines.append(f"        {transform_rs(command.get('dst_to_src'))},")
                lines.append(f"        {filter_name}, {blend_rs(command.get('blend'))}, {alpha},")
                lines.append("    );")
            elif op == "fill_path":
                points = ", ".join(f"Point {{ x: {p[0]}, y: {p[1]} }}" for p in command["points"])
                lines.append(f"    list.fill_path(vec![{points}], {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_path":
                points = ", ".join(f"Point {{ x: {p[0]}, y: {p[1]} }}" for p in command["points"])
                lines.append(f"    list.stroke_path(vec![{points}], {'true' if command.get('closed', False) else 'false'},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_path_styled":
                points = ", ".join(f"Point {{ x: {p[0]}, y: {p[1]} }}" for p in command["points"])
                lines.append(f"    list.stroke_path_styled(vec![{points}], {'true' if command.get('closed', False) else 'false'},")
                lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "draw_vertices":
                state = emit_rs_state(lines, command, str(idx))
                indices = ", ".join(f"{int(v)}u32" for v in command.get("indices", []))
                texture = f"Some({resource_var(command['texture'])}.clone())" if command.get("texture") else "None"
                if command_uses_transform3d(command):
                    lines.append("    list.draw_vertices_transform(")
                    lines.append(f"        {primitive_rs(command['primitive'])},")
                    lines.append("        vec![")
                    for v in command["vertices"]:
                        lines.append(f"            {vertex_rs(v)},")
                    lines.append("        ],")
                    lines.append(f"        vec![{indices}],")
                    lines.append(f"        {texture},")
                    lines.append(f"        {transform3d_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
                else:
                    lines.append("    list.draw_vertices(")
                    lines.append(f"        {primitive_rs(command['primitive'])},")
                    lines.append("        vec![")
                    for v in command["vertices"]:
                        lines.append(f"            {vertex_rs(v)},")
                    lines.append("        ],")
                    lines.append(f"        vec![{indices}],")
                    lines.append(f"        {texture},")
                    lines.append(f"        {mvp_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
            elif op == "draw_mesh":
                state = emit_rs_state(lines, command, str(idx))
                texture = f"Some({resource_var(command['texture'])}.clone())" if command.get("texture") else "None"
                if command_uses_transform3d(command):
                    lines.append("    list.draw_mesh_transform(")
                    lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
                    lines.append(f"        {texture},")
                    lines.append(f"        {transform3d_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
                else:
                    lines.append("    list.draw_mesh(")
                    lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
                    lines.append(f"        {texture},")
                    lines.append(f"        {mvp_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
            elif op == "draw_vertices_material":
                state = emit_rs_state(lines, command, str(idx))
                indices = ", ".join(f"{int(v)}u32" for v in command.get("indices", []))
                if command_uses_transform3d(command):
                    lines.append("    list.draw_vertices_material_transform(")
                else:
                    lines.append("    list.draw_vertices_material(")
                lines.append(f"        {primitive_rs(command['primitive'])},")
                lines.append("        vec![")
                for v in command["vertices"]:
                    lines.append(f"            {vertex_rs(v)},")
                lines.append("        ],")
                lines.append(f"        vec![{indices}],")
                lines.append(f"        {material_var(command['material'])}.clone(),")
                if command_uses_transform3d(command):
                    lines.append(f"        {transform3d_rs(command)},")
                else:
                    lines.append(f"        {mvp_rs(command)},")
                lines.append(f"        {state},")
                lines.append("    ).unwrap();")
            elif op == "draw_mesh_material":
                state = emit_rs_state(lines, command, str(idx))
                if command_uses_transform3d(command):
                    lines.append("    list.draw_mesh_material_transform(")
                    lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
                    lines.append(f"        {material_var(command['material'])}.clone(),")
                    lines.append(f"        {transform3d_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
                else:
                    lines.append("    list.draw_mesh_material(")
                    lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
                    lines.append(f"        {material_var(command['material'])}.clone(),")
                    lines.append(f"        {mvp_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
            elif op in ("draw_vertex_array", "draw_vertex_array_material"):
                emit_rs_multipass_command(lines, command, str(idx), resources, {})
            else:
                raise ValueError(f"unsupported op {op} in {path}")

        if has_layers(vector):
            lines.append(f"    let mut layer_workspace = LayerWorkspace::new({width * height * 4 * 8});")
            lines.append("    SoftBackend.render_with_workspace(&list, &mut target, &mut layer_workspace).unwrap();")
        else:
            lines.append("    SoftBackend.render(&list, &mut target).unwrap();")
        for check in vector["checks"]:
            if "pixel" in check:
                x, y = check["pixel"]
                if "rgba" in check:
                    lines.append(f"    assert_eq!(read_pixel(&target, {x}, {y}), {color_rs(check['rgba'])});")
                else:
                    tol = int(check.get("tolerance", 0))
                    lines.append(f"    fgfx_vec_expect_approx(read_pixel(&target, {x}, {y}), {color_rs(check['approx'])}, {tol});")
            elif "pixel_not" in check:
                x, y = check["pixel_not"]
                lines.append(f"    assert_ne!(read_pixel(&target, {x}, {y}), {color_rs(check['rgba'])});")
            elif "depth_less_than" in check:
                x, y, value = check["depth_less_than"]
                lines.append(f"    assert!(target.depth.as_ref().unwrap()[{y}usize * {width}usize + {x}usize] < {value}f32);")
            elif "stencil_equals" in check:
                x, y, value = check["stencil_equals"]
                lines.append(f"    assert_eq!(target.stencil.as_ref().unwrap()[{y}usize * {width}usize + {x}usize], {int(value)}u8);")
            else:
                raise ValueError(f"unsupported check in {path}: {check}")
        lines.append("}")
        lines.append("")

    output.write_text("\n".join(lines), encoding="utf-8")


CLANG_SCENE_DIAG_HELPERS = r"""
typedef struct
{
  fgfx_frame_plan_t plan;
  fgfx_region_t dirty;
  fgfx_region_t tiles;
  fgfx_barrier_plan_t barriers;
  fgfx_render_pass_plan_t passes;
  fgfx_fallback_surface_plan_t surfaces;
  fgfx_composite_plan_t composites;
  fgfx_rect_t *dirty_rects;
  fgfx_rect_t *tile_rects;
  fgfx_barrier_op_t *barrier_ops;
  fgfx_render_pass_t *pass_items;
  fgfx_fallback_surface_t *surface_items;
  fgfx_composite_t *composite_items;
} fgfx_scene_plan_storage_t;

typedef struct
{
  uint32_t pass_count;
  fgfx_frame_graph_dependency_t *dependencies;
  size_t dependency_count;
  fgfx_frame_graph_schedule_step_t *steps;
  size_t step_count;
  bool dependency_overflow;
  bool schedule_overflow;
  bool scratch_overflow;
  bool cycle_detected;
} fgfx_scene_schedule_diag_t;

typedef struct
{
  bool graph;
  fgfx_command_chain_t *chains;
  size_t chain_count;
  uint32_t native_hardware_count;
  uint32_t software_fallback_count;
  uint32_t software_op_count;
  uint32_t unsupported_count;
  uint32_t fallback_surface_count;
  uint32_t synthetic_composite_count;
  uint32_t estimated_submit_count;
  uint32_t estimated_context_restart_count;
  bool chain_overflow;
  bool source_pass_overflow;
} fgfx_scene_chain_diag_t;

typedef struct
{
  bool graph;
  fgfx_command_island_t *islands;
  size_t island_count;
  uint32_t native_island_count;
  uint32_t bridged_island_count;
  uint32_t bridged_fallback_count;
  uint32_t fallback_surface_count;
  uint32_t synthetic_composite_count;
  uint32_t barrier_count;
  uint32_t estimated_submit_count;
  uint32_t estimated_context_restart_count;
  bool island_overflow;
  bool chain_overflow;
  bool source_plan_overflow;
  bool fallback_surface_overflow;
  bool synthetic_composite_overflow;
} fgfx_scene_island_diag_t;

typedef struct
{
  bool graph;
  fgfx_command_chain_readiness_t *items;
  size_t item_count;
  uint32_t submit_candidate_count;
  uint32_t fallback_bridgeable_count;
  uint32_t needs_gpu_read_resource_count;
  uint32_t needs_gpu_write_target_count;
  uint32_t needs_upload_handle_count;
  uint32_t needs_barrier_count;
  uint32_t readback_risk_count;
  uint32_t unsupported_break_count;
  uint32_t command_capacity_pressure_count;
  bool readiness_overflow;
  bool chain_overflow;
  bool source_plan_overflow;
} fgfx_scene_chain_readiness_diag_t;

typedef struct
{
  bool graph;
  fgfx_resource_requirement_t *items;
  size_t item_count;
  uint32_t gpu_read_resource_count;
  uint32_t gpu_write_target_count;
  uint32_t upload_handle_count;
  uint32_t barrier_count;
  uint32_t fallback_surface_count;
  uint32_t synthetic_composite_count;
  uint32_t readback_risk_count;
  uint32_t anonymous_count;
  bool requirement_overflow;
  bool readiness_overflow;
  bool chain_overflow;
  bool source_plan_overflow;
  bool fallback_surface_overflow;
  bool synthetic_composite_overflow;
} fgfx_scene_resource_requirement_diag_t;

typedef struct
{
  bool graph;
  fgfx_command_island_resource_contract_t *contracts;
  size_t contract_count;
  fgfx_command_island_resource_requirement_t *requirements;
  size_t requirement_count;
  uint32_t gpu_read_resource_count;
  uint32_t gpu_write_target_count;
  uint32_t upload_handle_count;
  uint32_t barrier_count;
  uint32_t fallback_surface_count;
  uint32_t synthetic_composite_count;
  uint32_t readback_risk_count;
  uint32_t anonymous_count;
  uint32_t bridge_satisfied_count;
  uint32_t submit_precondition_satisfied_count;
  uint32_t unassigned_requirement_count;
  bool contract_overflow;
  bool requirement_overflow;
  bool source_requirement_overflow;
  bool island_overflow;
  bool chain_overflow;
  bool source_plan_overflow;
  bool fallback_bridge_overflow;
} fgfx_scene_island_resource_contract_diag_t;

typedef struct
{
  bool graph;
  fgfx_capability_rule_t *rules;
  size_t rule_count;
  uint32_t native_supported_count;
  uint32_t soft_supported_count;
  uint32_t state_command_count;
  uint32_t planned_native_count;
  uint32_t planned_software_count;
  uint32_t planned_unsupported_count;
  uint32_t no_blocker_count;
  uint32_t profile_disabled_count;
  uint32_t op_unsupported_count;
  uint32_t source_format_unsupported_count;
  uint32_t target_format_unsupported_count;
  uint32_t blend_mode_unsupported_count;
  uint32_t state_not_encodable_count;
  uint32_t resource_not_encodable_count;
  uint32_t three_d_state_unsupported_count;
  uint32_t material_unsupported_count;
  uint32_t vertex_layout_unsupported_count;
  uint32_t validation_failed_count;
  uint32_t texture_feedback_unsupported_count;
  uint32_t command_list_unavailable_count;
  bool rule_overflow;
  bool source_pass_overflow;
} fgfx_scene_capability_rule_diag_t;

typedef struct
{
  bool graph;
  fgfx_cost_policy_decision_t *decisions;
  size_t decision_count;
  uint32_t accepted_count;
  uint32_t blocked_count;
  uint32_t role_excluded_count;
  uint32_t not_native_count;
  uint32_t not_submit_candidate_count;
  uint32_t missing_upload_handle_count;
  uint32_t barrier_required_count;
  uint32_t readback_risk_count;
  uint32_t fallback_bridge_required_count;
  uint32_t cost_submit_count;
  uint32_t cost_context_restart_count;
  uint32_t cost_target_switch_count;
  uint32_t cost_resource_bind_count;
  uint32_t cost_state_change_count;
  uint32_t cost_barrier_cache_ownership_count;
  uint32_t cost_fallback_allocation_count;
  uint32_t cost_fallback_composite_count;
  uint32_t cost_command_capacity_count;
  uint32_t readiness_overflow_count;
  uint32_t resource_requirement_overflow_count;
  uint32_t chain_overflow_count;
  uint32_t source_plan_overflow_count;
  bool decision_overflow;
  bool readiness_overflow;
  bool requirement_overflow;
  bool chain_overflow;
  bool source_plan_overflow;
} fgfx_scene_cost_policy_diag_t;

typedef struct
{
  bool graph;
  fgfx_dry_run_encode_item_t *items;
  size_t item_count;
  uint32_t encoded_count;
  uint32_t blocked_count;
  uint32_t skipped_count;
  uint32_t role_excluded_count;
  uint32_t not_native_count;
  uint32_t cost_policy_blocked_count;
  uint32_t missing_upload_handle_count;
  uint32_t barrier_required_count;
  uint32_t readback_risk_count;
  uint32_t fallback_bridge_required_count;
  uint32_t capability_blocker_count;
  uint32_t resource_requirement_blocker_count;
  uint32_t command_list_unavailable_count;
  uint32_t command_capacity_count;
  uint32_t state_not_encodable_count;
  uint32_t unsupported_op_count;
  uint32_t validation_failed_count;
  uint32_t source_overflow_count;
  uint32_t report_overflow_count;
  uint32_t estimated_command_count;
  uint32_t estimated_command_bytes;
  bool item_overflow;
  bool readiness_overflow;
  bool requirement_overflow;
  bool capability_rule_overflow;
  bool cost_policy_overflow;
  bool chain_overflow;
  bool source_plan_overflow;
} fgfx_scene_dry_run_encode_diag_t;

typedef struct
{
  bool graph;
  fgfx_abstract_command_list_t *lists;
  size_t list_count;
  fgfx_abstract_command_packet_t *packets;
  size_t packet_count;
  uint32_t ready_count;
  uint32_t blocked_count;
  uint32_t skipped_count;
  uint32_t ready_for_future_submit_count;
  uint32_t bind_target_count;
  uint32_t bind_resource_count;
  uint32_t barrier_count;
  uint32_t command_count;
  uint32_t fallback_surface_count;
  uint32_t fallback_composite_count;
  uint32_t readback_blocker_count;
  uint32_t estimated_packet_count;
  uint32_t estimated_packet_bytes;
  uint32_t role_excluded_count;
  uint32_t dry_run_not_encoded_count;
  uint32_t missing_upload_handle_count;
  uint32_t barrier_required_count;
  uint32_t readback_risk_count;
  uint32_t fallback_bridge_required_count;
  uint32_t capability_blocker_count;
  uint32_t resource_contract_blocker_count;
  uint32_t command_list_unavailable_count;
  uint32_t command_capacity_count;
  uint32_t source_overflow_count;
  uint32_t list_capacity_overflow_count;
  uint32_t packet_capacity_overflow_count;
  bool list_overflow;
  bool packet_overflow;
  bool contract_overflow;
  bool dry_run_overflow;
  bool chain_overflow;
  bool source_plan_overflow;
} fgfx_scene_abstract_command_list_diag_t;

typedef struct
{
  bool graph;
  fgfx_command_list_split_segment_t *segments;
  size_t segment_count;
  uint32_t ready_count;
  uint32_t blocked_count;
  uint32_t skipped_count;
  uint32_t ready_for_future_submit_count;
  uint32_t split_count;
  uint32_t continuation_count;
  uint32_t rebind_target_count;
  uint32_t rebind_resources_count;
  uint32_t bind_target_count;
  uint32_t bind_resource_count;
  uint32_t barrier_count;
  uint32_t command_count;
  uint32_t fallback_surface_count;
  uint32_t fallback_composite_count;
  uint32_t readback_blocker_count;
  uint32_t estimated_packet_count;
  uint32_t estimated_packet_bytes;
  uint32_t source_blocked_count;
  uint32_t source_skipped_count;
  uint32_t packet_capacity_split_count;
  uint32_t command_capacity_split_count;
  uint32_t barrier_capacity_split_count;
  uint32_t bind_capacity_split_count;
  uint32_t fallback_bridge_capacity_split_count;
  uint32_t byte_capacity_split_count;
  uint32_t invalid_policy_count;
  uint32_t source_overflow_count;
  uint32_t segment_capacity_overflow_count;
  bool segment_overflow;
  bool source_list_overflow;
  bool source_packet_overflow;
  bool source_contract_overflow;
  bool source_dry_run_overflow;
  bool source_chain_overflow;
  bool source_plan_overflow;
} fgfx_scene_command_list_split_diag_t;

typedef struct
{
  bool graph;
  fgfx_encode_adapter_item_t *items;
  size_t item_count;
  uint32_t accepted_count;
  uint32_t blocked_count;
  uint32_t skipped_count;
  uint32_t ready_for_future_submit_count;
  uint32_t continuation_count;
  uint32_t rebind_target_count;
  uint32_t rebind_resources_count;
  uint32_t bind_target_count;
  uint32_t bind_resource_count;
  uint32_t barrier_count;
  uint32_t command_count;
  uint32_t fallback_surface_count;
  uint32_t fallback_composite_count;
  uint32_t readback_blocker_count;
  uint32_t estimated_packet_count;
  uint32_t estimated_packet_bytes;
  uint32_t source_blocked_count;
  uint32_t source_skipped_count;
  uint32_t missing_callback_count;
  uint32_t adapter_rejected_count;
  uint32_t unsupported_packet_count;
  uint32_t command_list_unavailable_count;
  uint32_t source_overflow_count;
  uint32_t report_capacity_overflow_count;
  bool report_overflow;
  bool source_list_overflow;
  bool source_packet_overflow;
  bool source_contract_overflow;
  bool source_dry_run_overflow;
  bool source_chain_overflow;
  bool source_plan_overflow;
  bool source_split_overflow;
} fgfx_scene_encode_adapter_diag_t;

typedef struct
{
  bool graph;
  fgfx_fallback_placement_t *placements;
  size_t placement_count;
  uint32_t non_fallback_chain_count;
  uint32_t ordered_direct_count;
  uint32_t independent_prerender_count;
  uint32_t bridged_prerender_count;
  uint32_t cache_reuse_candidate_count;
  uint32_t blocked_count;
  uint32_t bridgeable_count;
  uint32_t pre_renderable_count;
  uint32_t cacheable_count;
  uint32_t preserves_island_count;
  uint32_t estimated_temporary_bytes;
  uint32_t synthetic_composite_count;
  uint32_t role_excluded_count;
  uint32_t not_software_fallback_count;
  uint32_t ordered_dependency_count;
  uint32_t readback_required_count;
  uint32_t missing_fallback_surface_count;
  uint32_t missing_synthetic_composite_count;
  uint32_t bridge_target_mismatch_count;
  uint32_t workspace_capacity_count;
  uint32_t barrier_required_count;
  uint32_t resource_contract_blocker_count;
  uint32_t abstract_list_not_ready_count;
  uint32_t source_plan_overflow_count;
  uint32_t placement_capacity_overflow_count;
  bool placement_overflow;
  bool source_plan_overflow;
  bool chain_overflow;
  bool island_overflow;
  bool requirement_overflow;
  bool contract_overflow;
  bool abstract_list_overflow;
} fgfx_scene_fallback_placement_diag_t;

typedef struct
{
  bool graph;
  fgfx_fallback_workspace_budget_item_t *items;
  size_t item_count;
  uint32_t fit_count;
  uint32_t blocked_count;
  uint32_t skipped_count;
  uint32_t over_budget_count;
  uint32_t bridgeable_count;
  uint32_t pre_renderable_count;
  uint32_t cacheable_count;
  uint32_t preserves_island_count;
  uint32_t estimated_temporary_bytes;
  uint32_t synthetic_composite_count;
  uint32_t ordered_direct_count;
  uint32_t not_workspace_candidate_count;
  uint32_t placement_blocked_count;
  uint32_t temporary_bytes_over_budget_count;
  uint32_t synthetic_composite_over_budget_count;
  uint32_t source_placement_overflow_count;
  uint32_t source_plan_overflow_count;
  uint32_t chain_overflow_count;
  uint32_t island_overflow_count;
  uint32_t requirement_overflow_count;
  uint32_t contract_overflow_count;
  uint32_t abstract_list_overflow_count;
  uint32_t report_capacity_overflow_count;
  bool report_overflow;
  bool source_placement_overflow;
  bool source_plan_overflow;
  bool chain_overflow;
  bool island_overflow;
  bool requirement_overflow;
  bool contract_overflow;
  bool abstract_list_overflow;
} fgfx_scene_fallback_workspace_budget_diag_t;

typedef struct
{
  const char *role;
  const char *name;
  const char *role_class;
  bool draws_pixels;
  bool encodes_commands;
  bool records_diagnostics;
  bool candidate_for_hardware_island;
  bool graph;
  bool ok;
  int32_t status;
  uint32_t backend_kind;
  bool has_backend_kind;
  fgfx_frame_plan_stats_t stats;
  fgfx_frame_graph_plan_stats_t graph_stats;
  bool has_graph_stats;
  fgfx_cost_t cost;
  fgfx_scene_chain_diag_t chains;
  fgfx_scene_island_diag_t islands;
  fgfx_scene_chain_readiness_diag_t readiness;
  fgfx_scene_resource_requirement_diag_t requirements;
  fgfx_scene_island_resource_contract_diag_t island_contracts;
  fgfx_scene_capability_rule_diag_t capability_rules;
  fgfx_scene_cost_policy_diag_t cost_policy;
  fgfx_scene_dry_run_encode_diag_t dry_run_encode;
  fgfx_scene_abstract_command_list_diag_t abstract_lists;
  fgfx_scene_command_list_split_diag_t command_list_splits;
  fgfx_scene_encode_adapter_diag_t encode_adapter;
  fgfx_scene_fallback_placement_diag_t fallback_placement;
  fgfx_scene_fallback_workspace_budget_diag_t fallback_workspace_budget;
} fgfx_scene_backend_preview_t;

typedef struct
{
  fgfx_scene_backend_preview_t *items;
  size_t count;
  size_t capacity;
} fgfx_scene_backend_preview_list_t;

typedef struct
{
  FILE *fp;
  const char *scene;
  const char *profile;
  const char *implementation;
  uint32_t width;
  uint32_t height;
  bool active;
  fgfx_status_t status;
  fgfx_frame_plan_stats_t stats;
  fgfx_frame_graph_plan_stats_t graph_stats;
  fgfx_cost_t cost;
  uint32_t backend_kind;
  bool has_graph_stats;
  fgfx_scene_schedule_diag_t schedule;
  bool has_schedule;
  fgfx_scene_chain_diag_t chains;
  bool has_chains;
  fgfx_scene_island_diag_t islands;
  bool has_islands;
  fgfx_scene_chain_readiness_diag_t readiness;
  bool has_readiness;
  fgfx_scene_resource_requirement_diag_t requirements;
  bool has_requirements;
  fgfx_scene_island_resource_contract_diag_t island_contracts;
  bool has_island_contracts;
  fgfx_scene_capability_rule_diag_t capability_rules;
  bool has_capability_rules;
  fgfx_scene_cost_policy_diag_t cost_policy;
  bool has_cost_policy;
  fgfx_scene_dry_run_encode_diag_t dry_run_encode;
  bool has_dry_run_encode;
  fgfx_scene_abstract_command_list_diag_t abstract_lists;
  bool has_abstract_command_lists;
  fgfx_scene_command_list_split_diag_t command_list_splits;
  bool has_command_list_splits;
  fgfx_scene_encode_adapter_diag_t encode_adapter;
  bool has_encode_adapter;
  fgfx_scene_fallback_placement_diag_t fallback_placement;
  bool has_fallback_placement;
  fgfx_scene_fallback_workspace_budget_diag_t fallback_workspace_budget;
  bool has_fallback_workspace_budget;
  fgfx_scene_backend_preview_list_t backend_previews;
  bool has_backend_previews;
  fgfx_trace_event_t *events;
  size_t event_count;
  size_t event_capacity;
} fgfx_scene_diag_state_t;

static fgfx_scene_diag_state_t fgfx_scene_diag_state;

static void fgfx_scene_schedule_diag_clear(
                                      fgfx_scene_schedule_diag_t *schedule)
{
  if (schedule == NULL)
    {
      return;
    }

  free(schedule->dependencies);
  free(schedule->steps);
  memset(schedule, 0, sizeof(*schedule));
}

static void fgfx_scene_chain_diag_clear(fgfx_scene_chain_diag_t *chains)
{
  if (chains == NULL)
    {
      return;
    }

  free(chains->chains);
  memset(chains, 0, sizeof(*chains));
}

static void fgfx_scene_island_diag_clear(fgfx_scene_island_diag_t *islands)
{
  if (islands == NULL)
    {
      return;
    }

  free(islands->islands);
  memset(islands, 0, sizeof(*islands));
}

static void fgfx_scene_chain_readiness_diag_clear(
                              fgfx_scene_chain_readiness_diag_t *readiness)
{
  if (readiness == NULL)
    {
      return;
    }

  free(readiness->items);
  memset(readiness, 0, sizeof(*readiness));
}

static void fgfx_scene_resource_requirement_diag_clear(
                              fgfx_scene_resource_requirement_diag_t *requirements)
{
  if (requirements == NULL)
    {
      return;
    }

  free(requirements->items);
  memset(requirements, 0, sizeof(*requirements));
}

static void fgfx_scene_island_resource_contract_diag_clear(
                              fgfx_scene_island_resource_contract_diag_t
                                *contracts)
{
  if (contracts == NULL)
    {
      return;
    }

  free(contracts->contracts);
  free(contracts->requirements);
  memset(contracts, 0, sizeof(*contracts));
}

static void fgfx_scene_capability_rule_diag_clear(
                              fgfx_scene_capability_rule_diag_t *rules)
{
  if (rules == NULL)
    {
      return;
    }

  free(rules->rules);
  memset(rules, 0, sizeof(*rules));
}

static void fgfx_scene_cost_policy_diag_clear(
                              fgfx_scene_cost_policy_diag_t *policy)
{
  if (policy == NULL)
    {
      return;
    }

  free(policy->decisions);
  memset(policy, 0, sizeof(*policy));
}

static void fgfx_scene_dry_run_encode_diag_clear(
                              fgfx_scene_dry_run_encode_diag_t *dry_run)
{
  if (dry_run == NULL)
    {
      return;
    }

  free(dry_run->items);
  memset(dry_run, 0, sizeof(*dry_run));
}

static void fgfx_scene_abstract_command_list_diag_clear(
                              fgfx_scene_abstract_command_list_diag_t
                                *abstract_lists)
{
  if (abstract_lists == NULL)
    {
      return;
    }

  free(abstract_lists->lists);
  free(abstract_lists->packets);
  memset(abstract_lists, 0, sizeof(*abstract_lists));
}

static void fgfx_scene_command_list_split_diag_clear(
                              fgfx_scene_command_list_split_diag_t *splits)
{
  if (splits == NULL)
    {
      return;
    }

  free(splits->segments);
  memset(splits, 0, sizeof(*splits));
}

static void fgfx_scene_encode_adapter_diag_clear(
                              fgfx_scene_encode_adapter_diag_t *adapter)
{
  if (adapter == NULL)
    {
      return;
    }

  free(adapter->items);
  memset(adapter, 0, sizeof(*adapter));
}

static void fgfx_scene_fallback_placement_diag_clear(
                              fgfx_scene_fallback_placement_diag_t
                                *placements)
{
  if (placements == NULL)
    {
      return;
    }

  free(placements->placements);
  memset(placements, 0, sizeof(*placements));
}

static void fgfx_scene_fallback_workspace_budget_diag_clear(
                              fgfx_scene_fallback_workspace_budget_diag_t
                                *budget)
{
  if (budget == NULL)
    {
      return;
    }

  free(budget->items);
  memset(budget, 0, sizeof(*budget));
}

static void fgfx_scene_backend_preview_list_clear(
                                      fgfx_scene_backend_preview_list_t *list)
{
  size_t i;

  if (list == NULL)
    {
      return;
    }

  for (i = 0; i < list->count; i++)
    {
      fgfx_scene_chain_diag_clear(&list->items[i].chains);
      fgfx_scene_island_diag_clear(&list->items[i].islands);
      fgfx_scene_chain_readiness_diag_clear(&list->items[i].readiness);
      fgfx_scene_resource_requirement_diag_clear(
          &list->items[i].requirements);
      fgfx_scene_island_resource_contract_diag_clear(
          &list->items[i].island_contracts);
      fgfx_scene_capability_rule_diag_clear(
          &list->items[i].capability_rules);
      fgfx_scene_cost_policy_diag_clear(&list->items[i].cost_policy);
      fgfx_scene_dry_run_encode_diag_clear(
          &list->items[i].dry_run_encode);
      fgfx_scene_abstract_command_list_diag_clear(
          &list->items[i].abstract_lists);
      fgfx_scene_command_list_split_diag_clear(
          &list->items[i].command_list_splits);
      fgfx_scene_encode_adapter_diag_clear(
          &list->items[i].encode_adapter);
      fgfx_scene_fallback_placement_diag_clear(
          &list->items[i].fallback_placement);
      fgfx_scene_fallback_workspace_budget_diag_clear(
          &list->items[i].fallback_workspace_budget);
    }

  free(list->items);
  memset(list, 0, sizeof(*list));
}

typedef struct
{
  fgfx_frame_graph_plan_t plan;
  fgfx_frame_graph_pass_plan_t *passes;
  fgfx_scene_plan_storage_t *pass_storage;
  fgfx_frame_graph_hazard_plan_t hazards;
  fgfx_frame_graph_resource_access_t *accesses;
  fgfx_frame_graph_hazard_t *hazard_items;
  fgfx_frame_graph_barrier_plan_t barriers;
  fgfx_frame_graph_resource_transition_t *transitions;
  fgfx_barrier_op_t *barrier_ops;
  size_t pass_count;
} fgfx_scene_graph_plan_storage_t;

static void fgfx_scene_plan_storage_deinit(fgfx_scene_plan_storage_t *storage)
{
  if (storage == NULL)
    {
      return;
    }

  free(storage->dirty_rects);
  free(storage->tile_rects);
  free(storage->barrier_ops);
  free(storage->pass_items);
  free(storage->surface_items);
  free(storage->composite_items);
  memset(storage, 0, sizeof(*storage));
}

static fgfx_status_t fgfx_scene_plan_storage_init(
                                      fgfx_scene_plan_storage_t *storage,
                                      size_t op_capacity)
{
  size_t cap = op_capacity + 32u;
  size_t tile_cap = cap < 256u ? 256u : cap;

  memset(storage, 0, sizeof(*storage));
  storage->dirty_rects = (fgfx_rect_t *)calloc(cap, sizeof(fgfx_rect_t));
  storage->tile_rects = (fgfx_rect_t *)calloc(tile_cap, sizeof(fgfx_rect_t));
  storage->barrier_ops = (fgfx_barrier_op_t *)calloc(cap * 4u,
                                                     sizeof(fgfx_barrier_op_t));
  storage->pass_items = (fgfx_render_pass_t *)calloc(cap,
                                                     sizeof(fgfx_render_pass_t));
  storage->surface_items = (fgfx_fallback_surface_t *)calloc(
                                          cap, sizeof(fgfx_fallback_surface_t));
  storage->composite_items = (fgfx_composite_t *)calloc(
                                          cap, sizeof(fgfx_composite_t));
  if (storage->dirty_rects == NULL || storage->tile_rects == NULL ||
      storage->barrier_ops == NULL || storage->pass_items == NULL ||
      storage->surface_items == NULL || storage->composite_items == NULL)
    {
      fgfx_scene_plan_storage_deinit(storage);
      return FGFX_ERR_NOMEM;
    }

  fgfx_region_init(&storage->dirty, storage->dirty_rects, cap);
  fgfx_region_init(&storage->tiles, storage->tile_rects, tile_cap);
  fgfx_barrier_plan_init(&storage->barriers, storage->barrier_ops, cap * 4u);
  fgfx_render_pass_plan_init(&storage->passes, storage->pass_items, cap);
  fgfx_fallback_surface_plan_init(&storage->surfaces, storage->surface_items,
                                  cap);
  fgfx_composite_plan_init(&storage->composites, storage->composite_items,
                           cap);
  fgfx_frame_plan_init(&storage->plan, &storage->dirty, &storage->tiles,
                       &storage->barriers);
  fgfx_frame_plan_set_pass_plan(&storage->plan, &storage->passes);
  fgfx_frame_plan_set_fallback_plans(&storage->plan, &storage->surfaces,
                                     &storage->composites);
  return FGFX_OK;
}

static void fgfx_scene_graph_plan_storage_deinit(
                                      fgfx_scene_graph_plan_storage_t *storage)
{
  size_t i;

  if (storage == NULL)
    {
      return;
    }

  for (i = 0; i < storage->pass_count; i++)
    {
      fgfx_scene_plan_storage_deinit(&storage->pass_storage[i]);
    }

  free(storage->passes);
  free(storage->pass_storage);
  free(storage->accesses);
  free(storage->hazard_items);
  free(storage->transitions);
  free(storage->barrier_ops);
  memset(storage, 0, sizeof(*storage));
}

static fgfx_status_t fgfx_scene_graph_plan_storage_init(
                                      fgfx_scene_graph_plan_storage_t *storage,
                                      const fgfx_frame_graph_t *graph)
{
  size_t total_ops = 0u;
  size_t access_cap;
  size_t barrier_cap;
  size_t i;

  if (storage == NULL || graph == NULL || graph->passes == NULL ||
      graph->pass_count == 0u)
    {
      return FGFX_ERR_INVALID;
    }

  memset(storage, 0, sizeof(*storage));
  storage->pass_count = graph->pass_count;

  for (i = 0; i < graph->pass_count; i++)
    {
      const fgfx_display_list_t *list = graph->passes[i].list;
      total_ops += list == NULL ? 0u : list->count;
    }

  access_cap = graph->pass_count + total_ops + 32u;
  barrier_cap = access_cap * 4u + graph->pass_count * 2u;
  storage->passes = (fgfx_frame_graph_pass_plan_t *)calloc(
      graph->pass_count, sizeof(fgfx_frame_graph_pass_plan_t));
  storage->pass_storage = (fgfx_scene_plan_storage_t *)calloc(
      graph->pass_count, sizeof(fgfx_scene_plan_storage_t));
  storage->accesses = (fgfx_frame_graph_resource_access_t *)calloc(
      access_cap, sizeof(fgfx_frame_graph_resource_access_t));
  storage->hazard_items = (fgfx_frame_graph_hazard_t *)calloc(
      access_cap, sizeof(fgfx_frame_graph_hazard_t));
  storage->transitions = (fgfx_frame_graph_resource_transition_t *)calloc(
      access_cap, sizeof(fgfx_frame_graph_resource_transition_t));
  storage->barrier_ops = (fgfx_barrier_op_t *)calloc(
      barrier_cap, sizeof(fgfx_barrier_op_t));

  if (storage->passes == NULL || storage->pass_storage == NULL ||
      storage->accesses == NULL || storage->hazard_items == NULL ||
      storage->transitions == NULL || storage->barrier_ops == NULL)
    {
      fgfx_scene_graph_plan_storage_deinit(storage);
      return FGFX_ERR_NOMEM;
    }

  for (i = 0; i < graph->pass_count; i++)
    {
      const fgfx_display_list_t *list = graph->passes[i].list;
      fgfx_status_t status = fgfx_scene_plan_storage_init(
          &storage->pass_storage[i], list == NULL ? 0u : list->count);
      if (status != FGFX_OK)
        {
          fgfx_scene_graph_plan_storage_deinit(storage);
          return status;
        }
      storage->passes[i].plan = &storage->pass_storage[i].plan;
    }

  fgfx_frame_graph_plan_init(&storage->plan, storage->passes,
                             graph->pass_count);
  fgfx_frame_graph_hazard_plan_init(&storage->hazards, storage->accesses,
                                    access_cap, storage->hazard_items,
                                    access_cap);
  fgfx_frame_graph_plan_set_hazard_plan(&storage->plan, &storage->hazards);
  fgfx_frame_graph_barrier_plan_init(&storage->barriers,
                                     storage->transitions, access_cap,
                                     storage->barrier_ops, barrier_cap);
  fgfx_frame_graph_plan_set_barrier_plan(&storage->plan, &storage->barriers);
  return FGFX_OK;
}

static fgfx_status_t fgfx_scene_diag_capture_schedule(
                                      const fgfx_frame_graph_t *graph,
                                      const fgfx_frame_graph_hazard_plan_t *hazards)
{
  fgfx_frame_graph_dependency_t *dependencies = NULL;
  uint32_t *dependency_schedule = NULL;
  fgfx_frame_graph_schedule_step_t *steps = NULL;
  uint32_t *scratch = NULL;
  fgfx_frame_graph_dependency_plan_t dependency_plan;
  fgfx_frame_graph_schedule_plan_t schedule_plan;
  size_t dependency_capacity;
  size_t pass_count;
  fgfx_status_t status;

  if (graph == NULL || hazards == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  dependency_capacity = hazards->access_count;
  pass_count = graph->pass_count;
  if (dependency_capacity > 0u)
    {
      dependencies = (fgfx_frame_graph_dependency_t *)calloc(
          dependency_capacity, sizeof(fgfx_frame_graph_dependency_t));
      if (dependencies == NULL)
        {
          return FGFX_ERR_NOMEM;
        }
    }
  dependency_schedule = (uint32_t *)calloc(pass_count, sizeof(uint32_t));
  steps = (fgfx_frame_graph_schedule_step_t *)calloc(
      pass_count, sizeof(fgfx_frame_graph_schedule_step_t));
  scratch = (uint32_t *)calloc(pass_count, sizeof(uint32_t));
  if (dependency_schedule == NULL || steps == NULL || scratch == NULL)
    {
      free(dependencies);
      free(dependency_schedule);
      free(steps);
      free(scratch);
      return FGFX_ERR_NOMEM;
    }

  fgfx_frame_graph_dependency_plan_init(&dependency_plan, dependencies,
                                        dependency_capacity,
                                        dependency_schedule, pass_count);
  status = fgfx_frame_graph_build_dependencies_prepared(&dependency_plan,
                                                       graph, hazards);
  if (status != FGFX_OK)
    {
      free(dependencies);
      free(dependency_schedule);
      free(steps);
      free(scratch);
      return status;
    }

  fgfx_frame_graph_schedule_plan_init(&schedule_plan, steps, pass_count,
                                      scratch, pass_count);
  status = fgfx_frame_graph_build_schedule_prepared(&schedule_plan, graph,
                                                   &dependency_plan);
  if (status != FGFX_OK)
    {
      free(dependencies);
      free(dependency_schedule);
      free(steps);
      free(scratch);
      return status;
    }

  fgfx_scene_schedule_diag_clear(&fgfx_scene_diag_state.schedule);
  fgfx_scene_diag_state.schedule.pass_count = (uint32_t)pass_count;
  fgfx_scene_diag_state.schedule.dependencies = dependencies;
  fgfx_scene_diag_state.schedule.dependency_count =
    dependency_plan.dependency_count;
  fgfx_scene_diag_state.schedule.steps = steps;
  fgfx_scene_diag_state.schedule.step_count = schedule_plan.step_count;
  fgfx_scene_diag_state.schedule.dependency_overflow =
    schedule_plan.dependency_overflow;
  fgfx_scene_diag_state.schedule.schedule_overflow =
    schedule_plan.schedule_overflow;
  fgfx_scene_diag_state.schedule.scratch_overflow =
    schedule_plan.scratch_overflow;
  fgfx_scene_diag_state.schedule.cycle_detected =
    schedule_plan.cycle_detected;
  fgfx_scene_diag_state.has_schedule = true;

  free(dependency_schedule);
  free(scratch);
  return FGFX_OK;
}

static fgfx_abstract_encode_result_t fgfx_scene_encode_adapter_segment(
                                      fgfx_abstract_encode_adapter_t *adapter,
                                      const fgfx_abstract_command_list_manifest_t
                                        *manifest,
                                      const fgfx_command_list_split_plan_t
                                        *splits,
                                      uint32_t segment_index,
                                      const fgfx_command_list_split_segment_t
                                        *segment);

static fgfx_abstract_encode_result_t fgfx_scene_encode_adapter_packet(
                                      fgfx_abstract_encode_adapter_t *adapter,
                                      const fgfx_abstract_command_list_manifest_t
                                        *manifest,
                                      const fgfx_command_list_split_plan_t
                                        *splits,
                                      uint32_t segment_index,
                                      const fgfx_command_list_split_segment_t
                                        *segment,
                                      uint32_t packet_index,
                                      const fgfx_abstract_command_packet_t
                                        *packet);

static fgfx_status_t fgfx_scene_diag_capture_chains_into(
                                      fgfx_scene_chain_diag_t *chains_diag,
                                      fgfx_scene_island_diag_t *islands_diag,
                                      fgfx_scene_chain_readiness_diag_t *readiness_diag,
                                      fgfx_scene_resource_requirement_diag_t *requirements_diag,
                                      fgfx_scene_island_resource_contract_diag_t *island_contracts_diag,
                                      fgfx_scene_cost_policy_diag_t *cost_policy_diag,
                                      fgfx_scene_dry_run_encode_diag_t *dry_run_diag,
                                      fgfx_scene_abstract_command_list_diag_t *abstract_lists_diag,
                                      fgfx_scene_command_list_split_diag_t *command_list_splits_diag,
                                      fgfx_scene_encode_adapter_diag_t *encode_adapter_diag,
                                      fgfx_scene_fallback_placement_diag_t *fallback_placement_diag,
                                      fgfx_scene_fallback_workspace_budget_diag_t *fallback_workspace_budget_diag,
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_display_list_t *list,
                                      const fgfx_surface_t *target,
                                      uint32_t graph_pass_index,
                                      bool graph,
                                      bool allow_submit_candidates)
{
  fgfx_command_chain_t *storage = NULL;
  fgfx_command_island_t *island_storage = NULL;
  fgfx_command_chain_readiness_t *readiness_storage = NULL;
  fgfx_resource_requirement_t *requirement_storage = NULL;
  fgfx_command_island_resource_contract_t *island_contract_storage = NULL;
  fgfx_command_island_resource_requirement_t *island_contract_req_storage = NULL;
  fgfx_cost_policy_decision_t *policy_storage = NULL;
  fgfx_dry_run_encode_item_t *dry_run_storage = NULL;
  fgfx_abstract_command_list_t *abstract_list_storage = NULL;
  fgfx_abstract_command_packet_t *abstract_packet_storage = NULL;
  fgfx_command_list_split_segment_t *split_storage = NULL;
  fgfx_encode_adapter_item_t *encode_adapter_storage = NULL;
  fgfx_fallback_placement_t *fallback_placement_storage = NULL;
  fgfx_fallback_workspace_budget_item_t *workspace_budget_storage = NULL;
  fgfx_command_chain_t *new_chains;
  fgfx_command_island_t *new_islands;
  fgfx_command_chain_readiness_t *new_readiness;
  fgfx_resource_requirement_t *new_requirements;
  fgfx_command_island_resource_contract_t *new_island_contracts;
  fgfx_command_island_resource_requirement_t *new_island_contract_reqs;
  fgfx_cost_policy_decision_t *new_decisions;
  fgfx_dry_run_encode_item_t *new_dry_run_items;
  fgfx_abstract_command_list_t *new_abstract_lists;
  fgfx_abstract_command_packet_t *new_abstract_packets;
  fgfx_command_list_split_segment_t *new_split_segments;
  fgfx_encode_adapter_item_t *new_encode_items;
  fgfx_fallback_placement_t *new_fallback_placements;
  fgfx_fallback_workspace_budget_item_t *new_workspace_budget_items;
  fgfx_command_chain_plan_t chain_plan;
  fgfx_command_island_plan_t island_plan;
  fgfx_command_chain_readiness_plan_t readiness_plan;
  fgfx_resource_requirement_manifest_t requirement_manifest;
  fgfx_command_island_resource_contract_plan_t island_contract_plan;
  fgfx_cost_policy_report_t policy_report;
  fgfx_capability_rule_t *capability_storage = NULL;
  fgfx_capability_rule_report_t capability_report;
  fgfx_dry_run_encode_report_t dry_run_report;
  fgfx_abstract_command_list_manifest_t abstract_manifest;
  fgfx_command_list_capacity_policy_t split_policy;
  fgfx_command_list_split_plan_t split_plan;
  fgfx_abstract_encode_adapter_t encode_adapter;
  fgfx_encode_adapter_report_t encode_adapter_report;
  fgfx_fallback_placement_plan_t fallback_placement_plan;
  fgfx_fallback_workspace_budget_policy_t workspace_budget_policy;
  fgfx_fallback_workspace_budget_report_t workspace_budget_report;
  fgfx_cost_policy_t policy;
  size_t capacity;
  size_t island_capacity;
  size_t readiness_capacity;
  size_t requirement_capacity;
  size_t island_contract_capacity;
  size_t island_contract_requirement_capacity;
  size_t abstract_list_capacity;
  size_t abstract_packet_capacity;
  size_t split_capacity;
  size_t encode_adapter_capacity;
  size_t fallback_placement_capacity;
  size_t workspace_budget_capacity;
  size_t old_count;
  size_t i;
  fgfx_status_t status;

  if (chains_diag == NULL || islands_diag == NULL ||
      readiness_diag == NULL || requirements_diag == NULL ||
      island_contracts_diag == NULL ||
      cost_policy_diag == NULL || dry_run_diag == NULL ||
      abstract_lists_diag == NULL ||
      command_list_splits_diag == NULL ||
      encode_adapter_diag == NULL ||
      fallback_placement_diag == NULL ||
      fallback_workspace_budget_diag == NULL ||
      plan == NULL || list == NULL || target == NULL ||
      plan->passes == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  chains_diag->graph = chains_diag->graph || graph;
  islands_diag->graph = islands_diag->graph || graph;
  readiness_diag->graph = readiness_diag->graph || graph;
  requirements_diag->graph = requirements_diag->graph || graph;
  island_contracts_diag->graph = island_contracts_diag->graph || graph;
  cost_policy_diag->graph = cost_policy_diag->graph || graph;
  dry_run_diag->graph = dry_run_diag->graph || graph;
  abstract_lists_diag->graph = abstract_lists_diag->graph || graph;
  command_list_splits_diag->graph =
    command_list_splits_diag->graph || graph;
  encode_adapter_diag->graph = encode_adapter_diag->graph || graph;
  fallback_placement_diag->graph = fallback_placement_diag->graph || graph;
  fallback_workspace_budget_diag->graph =
    fallback_workspace_budget_diag->graph || graph;

  capacity = plan->passes->count;
  if (capacity > 0u)
    {
      storage = (fgfx_command_chain_t *)calloc(capacity,
                                               sizeof(fgfx_command_chain_t));
      if (storage == NULL)
        {
          return FGFX_ERR_NOMEM;
        }
    }

  fgfx_command_chain_plan_init(&chain_plan, storage, capacity);
  status = fgfx_frame_plan_build_command_chains_prepared(
      &chain_plan, plan, list, graph_pass_index);
  if (status != FGFX_OK)
    {
      free(storage);
      return status;
    }

  island_capacity = chain_plan.count;
  if (island_capacity > 0u)
    {
      island_storage = (fgfx_command_island_t *)calloc(
          island_capacity, sizeof(fgfx_command_island_t));
      if (island_storage == NULL)
        {
          free(storage);
          return FGFX_ERR_NOMEM;
        }
    }

  fgfx_command_island_plan_init(&island_plan, island_storage,
                                island_capacity);
  status = fgfx_command_chain_plan_build_islands_prepared(
      &island_plan, plan, &chain_plan);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      return status;
    }

  readiness_capacity = chain_plan.count;
  if (readiness_capacity > 0u)
    {
      readiness_storage = (fgfx_command_chain_readiness_t *)calloc(
          readiness_capacity, sizeof(fgfx_command_chain_readiness_t));
      if (readiness_storage == NULL)
        {
          free(storage);
          free(island_storage);
          return FGFX_ERR_NOMEM;
        }
    }

  fgfx_command_chain_readiness_plan_init(&readiness_plan, readiness_storage,
                                         readiness_capacity);
  status = fgfx_command_chain_plan_build_readiness_prepared(
      &readiness_plan, plan, list, &chain_plan, &island_plan);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      return status;
    }

  requirement_capacity = list->count * 8u + chain_plan.count * 5u + 1u;
  if (requirement_capacity > 0u)
    {
      requirement_storage = (fgfx_resource_requirement_t *)calloc(
          requirement_capacity, sizeof(fgfx_resource_requirement_t));
      if (requirement_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          return FGFX_ERR_NOMEM;
        }
    }

  fgfx_resource_requirement_manifest_init(&requirement_manifest,
                                          requirement_storage,
                                          requirement_capacity);
  status = fgfx_command_chain_plan_build_resource_requirements_prepared(
      &requirement_manifest, plan, list, &chain_plan, &island_plan,
      &readiness_plan);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      return status;
    }

  island_contract_capacity = island_plan.count;
  island_contract_requirement_capacity = requirement_manifest.count;
  if (island_contract_capacity > 0u)
    {
      island_contract_storage =
        (fgfx_command_island_resource_contract_t *)calloc(
          island_contract_capacity,
          sizeof(fgfx_command_island_resource_contract_t));
      if (island_contract_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  if (island_contract_requirement_capacity > 0u)
    {
      island_contract_req_storage =
        (fgfx_command_island_resource_requirement_t *)calloc(
          island_contract_requirement_capacity,
          sizeof(fgfx_command_island_resource_requirement_t));
      if (island_contract_req_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(island_contract_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  fgfx_command_island_resource_contract_plan_init(
      &island_contract_plan, island_contract_storage,
      island_contract_capacity, island_contract_req_storage,
      island_contract_requirement_capacity);
  status = fgfx_command_island_plan_build_resource_contracts_prepared(
      &island_contract_plan, &chain_plan, &island_plan,
      &requirement_manifest);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      free(island_contract_storage);
      free(island_contract_req_storage);
      return status;
    }

  if (chain_plan.count > 0u)
    {
      policy_storage = (fgfx_cost_policy_decision_t *)calloc(
          chain_plan.count, sizeof(fgfx_cost_policy_decision_t));
      if (policy_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          return FGFX_ERR_NOMEM;
        }
    }

  policy = fgfx_cost_policy_default_conservative();
  policy.hardware_candidate = allow_submit_candidates;
  fgfx_cost_policy_report_init(&policy_report, policy_storage,
                               chain_plan.count);
  status = fgfx_command_chain_evaluate_cost_policy_prepared(
      &policy_report, &policy, &chain_plan, &island_plan,
      &readiness_plan, &requirement_manifest);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      free(policy_storage);
      return status;
    }

  if (list->count > 0u)
    {
      capability_storage = (fgfx_capability_rule_t *)calloc(
          list->count, sizeof(fgfx_capability_rule_t));
      if (capability_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  fgfx_capability_rule_report_init(&capability_report, capability_storage,
                                   list->count);
  status = fgfx_frame_plan_build_capability_rules_prepared(
      &capability_report, plan, list, target, graph_pass_index);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      free(policy_storage);
      free(capability_storage);
      return status;
    }

  if (chain_plan.count > 0u)
    {
      dry_run_storage = (fgfx_dry_run_encode_item_t *)calloc(
          chain_plan.count, sizeof(fgfx_dry_run_encode_item_t));
      if (dry_run_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  fgfx_dry_run_encode_report_init(&dry_run_report, dry_run_storage,
                                  chain_plan.count);
  status = fgfx_command_chain_dry_run_encode_prepared(
      &dry_run_report, &chain_plan, &island_plan, &readiness_plan,
      &requirement_manifest, &capability_report, &policy_report);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      free(policy_storage);
      free(capability_storage);
      free(dry_run_storage);
      free(abstract_list_storage);
      free(abstract_packet_storage);
      return status;
    }

  abstract_list_capacity = island_contract_plan.count;
  abstract_packet_capacity =
    island_contract_plan.requirement_count + list->count + chain_plan.count + 1u;
  if (abstract_list_capacity > 0u)
    {
      abstract_list_storage = (fgfx_abstract_command_list_t *)calloc(
          abstract_list_capacity, sizeof(fgfx_abstract_command_list_t));
      if (abstract_list_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  if (abstract_packet_capacity > 0u)
    {
      abstract_packet_storage = (fgfx_abstract_command_packet_t *)calloc(
          abstract_packet_capacity, sizeof(fgfx_abstract_command_packet_t));
      if (abstract_packet_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  fgfx_abstract_command_list_manifest_init(
      &abstract_manifest, abstract_list_storage, abstract_list_capacity,
      abstract_packet_storage, abstract_packet_capacity);
  status = fgfx_command_island_plan_build_abstract_command_lists_prepared(
      &abstract_manifest, list, &chain_plan, &island_plan,
      &island_contract_plan, &dry_run_report);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      free(policy_storage);
      free(capability_storage);
      free(dry_run_storage);
      free(abstract_list_storage);
      free(abstract_packet_storage);
      return status;
    }

  split_capacity = abstract_manifest.count + abstract_manifest.packet_count;
  if (split_capacity > 0u)
    {
      split_storage = (fgfx_command_list_split_segment_t *)calloc(
          split_capacity, sizeof(fgfx_command_list_split_segment_t));
      if (split_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  split_policy = fgfx_command_list_capacity_policy_default_conservative();
  fgfx_command_list_split_plan_init(&split_plan, split_storage,
                                    split_capacity);
  status = fgfx_abstract_command_list_manifest_build_capacity_splits_prepared(
      &split_plan, &abstract_manifest, &split_policy);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      free(policy_storage);
      free(capability_storage);
      free(dry_run_storage);
      free(abstract_list_storage);
      free(abstract_packet_storage);
      free(split_storage);
      return status;
    }

  encode_adapter_capacity = split_plan.count;
  if (encode_adapter_capacity > 0u)
    {
      encode_adapter_storage = (fgfx_encode_adapter_item_t *)calloc(
          encode_adapter_capacity, sizeof(fgfx_encode_adapter_item_t));
      if (encode_adapter_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          free(split_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  memset(&encode_adapter, 0, sizeof(encode_adapter));
  encode_adapter.command_list_available = true;
  encode_adapter.segment_begin = fgfx_scene_encode_adapter_segment;
  encode_adapter.packet = fgfx_scene_encode_adapter_packet;
  encode_adapter.segment_end = fgfx_scene_encode_adapter_segment;
  fgfx_encode_adapter_report_init(&encode_adapter_report,
                                  encode_adapter_storage,
                                  encode_adapter_capacity);
  status = fgfx_abstract_command_list_manifest_encode_adapter_prepared(
      &encode_adapter_report, &encode_adapter, &abstract_manifest,
      &split_plan);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      free(policy_storage);
      free(capability_storage);
      free(dry_run_storage);
      free(abstract_list_storage);
      free(abstract_packet_storage);
      free(split_storage);
      free(encode_adapter_storage);
      return status;
    }

  fallback_placement_capacity = chain_plan.software_fallback_count;
  if (fallback_placement_capacity > 0u)
    {
      fallback_placement_storage = (fgfx_fallback_placement_t *)calloc(
          fallback_placement_capacity, sizeof(fgfx_fallback_placement_t));
      if (fallback_placement_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          free(split_storage);
          free(encode_adapter_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  fgfx_fallback_placement_plan_init(&fallback_placement_plan,
                                    fallback_placement_storage,
                                    fallback_placement_capacity);
  status = fgfx_command_chain_plan_build_fallback_placements_prepared(
      &fallback_placement_plan, plan, &chain_plan, &island_plan,
      &requirement_manifest, &island_contract_plan, &abstract_manifest);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      free(policy_storage);
      free(capability_storage);
      free(dry_run_storage);
      free(abstract_list_storage);
      free(abstract_packet_storage);
      free(split_storage);
      free(encode_adapter_storage);
      free(fallback_placement_storage);
      return status;
    }

  workspace_budget_capacity = fallback_placement_plan.count;
  if (workspace_budget_capacity > 0u)
    {
      workspace_budget_storage =
        (fgfx_fallback_workspace_budget_item_t *)calloc(
          workspace_budget_capacity,
          sizeof(fgfx_fallback_workspace_budget_item_t));
      if (workspace_budget_storage == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          free(split_storage);
          free(encode_adapter_storage);
          free(fallback_placement_storage);
          return FGFX_ERR_NOMEM;
        }
    }
  workspace_budget_policy =
    fgfx_fallback_workspace_budget_policy_default_conservative();
  fgfx_fallback_workspace_budget_report_init(
      &workspace_budget_report, workspace_budget_storage,
      workspace_budget_capacity);
  status = fgfx_fallback_placement_plan_build_workspace_budget_prepared(
      &workspace_budget_report, &workspace_budget_policy,
      &fallback_placement_plan);
  if (status != FGFX_OK)
    {
      free(storage);
      free(island_storage);
      free(readiness_storage);
      free(requirement_storage);
      free(policy_storage);
      free(capability_storage);
      free(dry_run_storage);
      free(abstract_list_storage);
      free(abstract_packet_storage);
      free(split_storage);
      free(encode_adapter_storage);
      free(fallback_placement_storage);
      free(workspace_budget_storage);
      return status;
    }

  old_count = chains_diag->chain_count;
  if (chain_plan.count > 0u)
    {
      new_chains = (fgfx_command_chain_t *)realloc(
          chains_diag->chains,
          (old_count + chain_plan.count) * sizeof(fgfx_command_chain_t));
      if (new_chains == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      chains_diag->chains = new_chains;
      for (i = 0; i < chain_plan.count; i++)
        {
          chains_diag->chains[old_count + i] =
            chain_plan.chains[i];
        }
      chains_diag->chain_count += chain_plan.count;
    }

  old_count = islands_diag->island_count;
  if (island_plan.count > 0u)
    {
      new_islands = (fgfx_command_island_t *)realloc(
          islands_diag->islands,
          (old_count + island_plan.count) * sizeof(fgfx_command_island_t));
      if (new_islands == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      islands_diag->islands = new_islands;
      for (i = 0; i < island_plan.count; i++)
        {
          islands_diag->islands[old_count + i] =
            island_plan.islands[i];
        }
      islands_diag->island_count += island_plan.count;
    }

  old_count = readiness_diag->item_count;
  if (readiness_plan.count > 0u)
    {
      new_readiness = (fgfx_command_chain_readiness_t *)realloc(
          readiness_diag->items,
          (old_count + readiness_plan.count) *
            sizeof(fgfx_command_chain_readiness_t));
      if (new_readiness == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      readiness_diag->items = new_readiness;
      for (i = 0; i < readiness_plan.count; i++)
        {
          fgfx_command_chain_readiness_t item = readiness_plan.items[i];
          if (!allow_submit_candidates)
            {
              item.submit_candidate = false;
            }
          readiness_diag->items[old_count + i] = item;
          if (item.submit_candidate)
            {
              readiness_diag->submit_candidate_count++;
            }
          if (item.fallback_bridgeable)
            {
              readiness_diag->fallback_bridgeable_count++;
            }
          if (item.needs_gpu_read_resource)
            {
              readiness_diag->needs_gpu_read_resource_count++;
            }
          if (item.needs_gpu_write_target)
            {
              readiness_diag->needs_gpu_write_target_count++;
            }
          if (item.needs_upload_handle)
            {
              readiness_diag->needs_upload_handle_count++;
            }
          if (item.needs_barrier)
            {
              readiness_diag->needs_barrier_count++;
            }
          if (item.has_readback_risk)
            {
              readiness_diag->readback_risk_count++;
            }
          if (item.break_detail ==
              FGFX_COMMAND_CHAIN_BREAK_DETAIL_UNSUPPORTED_OP)
            {
              readiness_diag->unsupported_break_count++;
            }
          if (item.cost_pressure.command_capacity > 0)
            {
              readiness_diag->command_capacity_pressure_count++;
            }
        }
      readiness_diag->item_count += readiness_plan.count;
    }

  old_count = requirements_diag->item_count;
  if (requirement_manifest.count > 0u)
    {
      new_requirements = (fgfx_resource_requirement_t *)realloc(
          requirements_diag->items,
          (old_count + requirement_manifest.count) *
            sizeof(fgfx_resource_requirement_t));
      if (new_requirements == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      requirements_diag->items = new_requirements;
      for (i = 0; i < requirement_manifest.count; i++)
        {
          requirements_diag->items[old_count + i] =
            requirement_manifest.items[i];
        }
      requirements_diag->item_count += requirement_manifest.count;
    }

  old_count = island_contracts_diag->contract_count;
  if (island_contract_plan.count > 0u)
    {
      new_island_contracts =
        (fgfx_command_island_resource_contract_t *)realloc(
          island_contracts_diag->contracts,
          (old_count + island_contract_plan.count) *
            sizeof(fgfx_command_island_resource_contract_t));
      if (new_island_contracts == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(island_contract_storage);
          free(island_contract_req_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      island_contracts_diag->contracts = new_island_contracts;
      for (i = 0; i < island_contract_plan.count; i++)
        {
          island_contracts_diag->contracts[old_count + i] =
            island_contract_plan.contracts[i];
        }
      island_contracts_diag->contract_count += island_contract_plan.count;
    }

  old_count = island_contracts_diag->requirement_count;
  if (island_contract_plan.requirement_count > 0u)
    {
      new_island_contract_reqs =
        (fgfx_command_island_resource_requirement_t *)realloc(
          island_contracts_diag->requirements,
          (old_count + island_contract_plan.requirement_count) *
            sizeof(fgfx_command_island_resource_requirement_t));
      if (new_island_contract_reqs == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(island_contract_storage);
          free(island_contract_req_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      island_contracts_diag->requirements = new_island_contract_reqs;
      for (i = 0; i < island_contract_plan.requirement_count; i++)
        {
          island_contracts_diag->requirements[old_count + i] =
            island_contract_plan.requirements[i];
        }
      island_contracts_diag->requirement_count +=
        island_contract_plan.requirement_count;
    }

  old_count = cost_policy_diag->decision_count;
  if (policy_report.count > 0u)
    {
      new_decisions = (fgfx_cost_policy_decision_t *)realloc(
          cost_policy_diag->decisions,
          (old_count + policy_report.count) *
            sizeof(fgfx_cost_policy_decision_t));
      if (new_decisions == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      cost_policy_diag->decisions = new_decisions;
      for (i = 0; i < policy_report.count; i++)
        {
          cost_policy_diag->decisions[old_count + i] =
            policy_report.decisions[i];
        }
      cost_policy_diag->decision_count += policy_report.count;
    }

  old_count = dry_run_diag->item_count;
  if (dry_run_report.count > 0u)
    {
      new_dry_run_items = (fgfx_dry_run_encode_item_t *)realloc(
          dry_run_diag->items,
          (old_count + dry_run_report.count) *
            sizeof(fgfx_dry_run_encode_item_t));
      if (new_dry_run_items == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      dry_run_diag->items = new_dry_run_items;
      for (i = 0; i < dry_run_report.count; i++)
        {
          dry_run_diag->items[old_count + i] =
            dry_run_report.items[i];
        }
      dry_run_diag->item_count += dry_run_report.count;
    }

  old_count = abstract_lists_diag->list_count;
  if (abstract_manifest.count > 0u)
    {
      new_abstract_lists = (fgfx_abstract_command_list_t *)realloc(
          abstract_lists_diag->lists,
          (old_count + abstract_manifest.count) *
            sizeof(fgfx_abstract_command_list_t));
      if (new_abstract_lists == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      abstract_lists_diag->lists = new_abstract_lists;
      for (i = 0; i < abstract_manifest.count; i++)
        {
          abstract_lists_diag->lists[old_count + i] =
            abstract_manifest.lists[i];
        }
      abstract_lists_diag->list_count += abstract_manifest.count;
    }

  old_count = abstract_lists_diag->packet_count;
  if (abstract_manifest.packet_count > 0u)
    {
      new_abstract_packets = (fgfx_abstract_command_packet_t *)realloc(
          abstract_lists_diag->packets,
          (old_count + abstract_manifest.packet_count) *
            sizeof(fgfx_abstract_command_packet_t));
      if (new_abstract_packets == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          return FGFX_ERR_NOMEM;
        }
      abstract_lists_diag->packets = new_abstract_packets;
      for (i = 0; i < abstract_manifest.packet_count; i++)
        {
          abstract_lists_diag->packets[old_count + i] =
            abstract_manifest.packets[i];
        }
      abstract_lists_diag->packet_count += abstract_manifest.packet_count;
    }

  old_count = command_list_splits_diag->segment_count;
  if (split_plan.count > 0u)
    {
      new_split_segments = (fgfx_command_list_split_segment_t *)realloc(
          command_list_splits_diag->segments,
          (old_count + split_plan.count) *
            sizeof(fgfx_command_list_split_segment_t));
      if (new_split_segments == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          free(split_storage);
          free(fallback_placement_storage);
          return FGFX_ERR_NOMEM;
        }
      command_list_splits_diag->segments = new_split_segments;
      for (i = 0; i < split_plan.count; i++)
        {
          command_list_splits_diag->segments[old_count + i] =
            split_plan.segments[i];
        }
      command_list_splits_diag->segment_count += split_plan.count;
    }

  old_count = encode_adapter_diag->item_count;
  if (encode_adapter_report.count > 0u)
    {
      new_encode_items = (fgfx_encode_adapter_item_t *)realloc(
          encode_adapter_diag->items,
          (old_count + encode_adapter_report.count) *
            sizeof(fgfx_encode_adapter_item_t));
      if (new_encode_items == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          free(split_storage);
          free(encode_adapter_storage);
          free(fallback_placement_storage);
          return FGFX_ERR_NOMEM;
        }
      encode_adapter_diag->items = new_encode_items;
      for (i = 0; i < encode_adapter_report.count; i++)
        {
          encode_adapter_diag->items[old_count + i] =
            encode_adapter_report.items[i];
        }
      encode_adapter_diag->item_count += encode_adapter_report.count;
    }

  old_count = fallback_placement_diag->placement_count;
  if (fallback_placement_plan.count > 0u)
    {
      new_fallback_placements = (fgfx_fallback_placement_t *)realloc(
          fallback_placement_diag->placements,
          (old_count + fallback_placement_plan.count) *
            sizeof(fgfx_fallback_placement_t));
      if (new_fallback_placements == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          free(fallback_placement_storage);
          return FGFX_ERR_NOMEM;
        }
      fallback_placement_diag->placements = new_fallback_placements;
      for (i = 0; i < fallback_placement_plan.count; i++)
        {
          fallback_placement_diag->placements[old_count + i] =
            fallback_placement_plan.placements[i];
        }
      fallback_placement_diag->placement_count +=
        fallback_placement_plan.count;
    }

  old_count = fallback_workspace_budget_diag->item_count;
  if (workspace_budget_report.count > 0u)
    {
      new_workspace_budget_items =
        (fgfx_fallback_workspace_budget_item_t *)realloc(
          fallback_workspace_budget_diag->items,
          (old_count + workspace_budget_report.count) *
            sizeof(fgfx_fallback_workspace_budget_item_t));
      if (new_workspace_budget_items == NULL)
        {
          free(storage);
          free(island_storage);
          free(readiness_storage);
          free(requirement_storage);
          free(policy_storage);
          free(capability_storage);
          free(dry_run_storage);
          free(abstract_list_storage);
          free(abstract_packet_storage);
          free(split_storage);
          free(encode_adapter_storage);
          free(fallback_placement_storage);
          free(workspace_budget_storage);
          return FGFX_ERR_NOMEM;
        }
      fallback_workspace_budget_diag->items = new_workspace_budget_items;
      for (i = 0; i < workspace_budget_report.count; i++)
        {
          fallback_workspace_budget_diag->items[old_count + i] =
            workspace_budget_report.items[i];
        }
      fallback_workspace_budget_diag->item_count +=
        workspace_budget_report.count;
    }

  chains_diag->native_hardware_count +=
    chain_plan.native_hardware_count;
  chains_diag->software_fallback_count +=
    chain_plan.software_fallback_count;
  chains_diag->software_op_count +=
    chain_plan.software_op_count;
  chains_diag->unsupported_count +=
    chain_plan.unsupported_count;
  chains_diag->fallback_surface_count +=
    chain_plan.fallback_surface_count;
  chains_diag->synthetic_composite_count +=
    chain_plan.synthetic_composite_count;
  chains_diag->estimated_submit_count +=
    chain_plan.estimated_submit_count;
  chains_diag->estimated_context_restart_count +=
    chain_plan.estimated_context_restart_count;
  chains_diag->chain_overflow =
    chains_diag->chain_overflow ||
    chain_plan.chain_overflow;
  chains_diag->source_pass_overflow =
    chains_diag->source_pass_overflow ||
    chain_plan.source_pass_overflow;

  islands_diag->native_island_count +=
    island_plan.native_island_count;
  islands_diag->bridged_island_count +=
    island_plan.bridged_island_count;
  islands_diag->bridged_fallback_count +=
    island_plan.bridged_fallback_count;
  islands_diag->fallback_surface_count +=
    island_plan.fallback_surface_count;
  islands_diag->synthetic_composite_count +=
    island_plan.synthetic_composite_count;
  islands_diag->barrier_count +=
    island_plan.barrier_count;
  islands_diag->estimated_submit_count +=
    island_plan.estimated_submit_count;
  islands_diag->estimated_context_restart_count +=
    island_plan.estimated_context_restart_count;
  islands_diag->island_overflow =
    islands_diag->island_overflow ||
    island_plan.island_overflow;
  islands_diag->chain_overflow =
    islands_diag->chain_overflow ||
    island_plan.chain_overflow;
  islands_diag->source_plan_overflow =
    islands_diag->source_plan_overflow ||
    island_plan.source_plan_overflow;
  islands_diag->fallback_surface_overflow =
    islands_diag->fallback_surface_overflow ||
    island_plan.fallback_surface_overflow;
  islands_diag->synthetic_composite_overflow =
    islands_diag->synthetic_composite_overflow ||
    island_plan.synthetic_composite_overflow;

  readiness_diag->readiness_overflow =
    readiness_diag->readiness_overflow ||
    readiness_plan.readiness_overflow;
  readiness_diag->chain_overflow =
    readiness_diag->chain_overflow ||
    readiness_plan.chain_overflow;
  readiness_diag->source_plan_overflow =
    readiness_diag->source_plan_overflow ||
    readiness_plan.source_plan_overflow;

  requirements_diag->gpu_read_resource_count +=
    requirement_manifest.gpu_read_resource_count;
  requirements_diag->gpu_write_target_count +=
    requirement_manifest.gpu_write_target_count;
  requirements_diag->upload_handle_count +=
    requirement_manifest.upload_handle_count;
  requirements_diag->barrier_count += requirement_manifest.barrier_count;
  requirements_diag->fallback_surface_count +=
    requirement_manifest.fallback_surface_count;
  requirements_diag->synthetic_composite_count +=
    requirement_manifest.synthetic_composite_count;
  requirements_diag->readback_risk_count +=
    requirement_manifest.readback_risk_count;
  requirements_diag->anonymous_count += requirement_manifest.anonymous_count;
  requirements_diag->requirement_overflow =
    requirements_diag->requirement_overflow ||
    requirement_manifest.requirement_overflow;
  requirements_diag->readiness_overflow =
    requirements_diag->readiness_overflow ||
    requirement_manifest.readiness_overflow;
  requirements_diag->chain_overflow =
    requirements_diag->chain_overflow ||
    requirement_manifest.chain_overflow;
  requirements_diag->source_plan_overflow =
    requirements_diag->source_plan_overflow ||
    requirement_manifest.source_plan_overflow;
  requirements_diag->fallback_surface_overflow =
    requirements_diag->fallback_surface_overflow ||
    requirement_manifest.fallback_surface_overflow;
  requirements_diag->synthetic_composite_overflow =
    requirements_diag->synthetic_composite_overflow ||
    requirement_manifest.synthetic_composite_overflow;

  island_contracts_diag->gpu_read_resource_count +=
    island_contract_plan.gpu_read_resource_count;
  island_contracts_diag->gpu_write_target_count +=
    island_contract_plan.gpu_write_target_count;
  island_contracts_diag->upload_handle_count +=
    island_contract_plan.upload_handle_count;
  island_contracts_diag->barrier_count += island_contract_plan.barrier_count;
  island_contracts_diag->fallback_surface_count +=
    island_contract_plan.fallback_surface_count;
  island_contracts_diag->synthetic_composite_count +=
    island_contract_plan.synthetic_composite_count;
  island_contracts_diag->readback_risk_count +=
    island_contract_plan.readback_risk_count;
  island_contracts_diag->anonymous_count +=
    island_contract_plan.anonymous_count;
  island_contracts_diag->bridge_satisfied_count +=
    island_contract_plan.bridge_satisfied_count;
  island_contracts_diag->submit_precondition_satisfied_count +=
    island_contract_plan.submit_precondition_satisfied_count;
  island_contracts_diag->unassigned_requirement_count +=
    island_contract_plan.unassigned_requirement_count;
  island_contracts_diag->contract_overflow =
    island_contracts_diag->contract_overflow ||
    island_contract_plan.contract_overflow;
  island_contracts_diag->requirement_overflow =
    island_contracts_diag->requirement_overflow ||
    island_contract_plan.requirement_overflow;
  island_contracts_diag->source_requirement_overflow =
    island_contracts_diag->source_requirement_overflow ||
    island_contract_plan.source_requirement_overflow;
  island_contracts_diag->island_overflow =
    island_contracts_diag->island_overflow ||
    island_contract_plan.island_overflow;
  island_contracts_diag->chain_overflow =
    island_contracts_diag->chain_overflow ||
    island_contract_plan.chain_overflow;
  island_contracts_diag->source_plan_overflow =
    island_contracts_diag->source_plan_overflow ||
    island_contract_plan.source_plan_overflow;
  island_contracts_diag->fallback_bridge_overflow =
    island_contracts_diag->fallback_bridge_overflow ||
    island_contract_plan.fallback_bridge_overflow;

  cost_policy_diag->accepted_count += policy_report.accepted_count;
  cost_policy_diag->blocked_count += policy_report.blocked_count;
  cost_policy_diag->role_excluded_count += policy_report.role_excluded_count;
  cost_policy_diag->not_native_count += policy_report.not_native_count;
  cost_policy_diag->not_submit_candidate_count +=
    policy_report.not_submit_candidate_count;
  cost_policy_diag->missing_upload_handle_count +=
    policy_report.missing_upload_handle_count;
  cost_policy_diag->barrier_required_count +=
    policy_report.barrier_required_count;
  cost_policy_diag->readback_risk_count += policy_report.readback_risk_count;
  cost_policy_diag->fallback_bridge_required_count +=
    policy_report.fallback_bridge_required_count;
  cost_policy_diag->cost_submit_count += policy_report.cost_submit_count;
  cost_policy_diag->cost_context_restart_count +=
    policy_report.cost_context_restart_count;
  cost_policy_diag->cost_target_switch_count +=
    policy_report.cost_target_switch_count;
  cost_policy_diag->cost_resource_bind_count +=
    policy_report.cost_resource_bind_count;
  cost_policy_diag->cost_state_change_count +=
    policy_report.cost_state_change_count;
  cost_policy_diag->cost_barrier_cache_ownership_count +=
    policy_report.cost_barrier_cache_ownership_count;
  cost_policy_diag->cost_fallback_allocation_count +=
    policy_report.cost_fallback_allocation_count;
  cost_policy_diag->cost_fallback_composite_count +=
    policy_report.cost_fallback_composite_count;
  cost_policy_diag->cost_command_capacity_count +=
    policy_report.cost_command_capacity_count;
  cost_policy_diag->readiness_overflow_count +=
    policy_report.readiness_overflow_count;
  cost_policy_diag->resource_requirement_overflow_count +=
    policy_report.resource_requirement_overflow_count;
  cost_policy_diag->chain_overflow_count += policy_report.chain_overflow_count;
  cost_policy_diag->source_plan_overflow_count +=
    policy_report.source_plan_overflow_count;
  cost_policy_diag->decision_overflow =
    cost_policy_diag->decision_overflow || policy_report.decision_overflow;
  cost_policy_diag->readiness_overflow =
    cost_policy_diag->readiness_overflow || policy_report.readiness_overflow;
  cost_policy_diag->requirement_overflow =
    cost_policy_diag->requirement_overflow ||
    policy_report.requirement_overflow;
  cost_policy_diag->chain_overflow =
    cost_policy_diag->chain_overflow || policy_report.chain_overflow;
  cost_policy_diag->source_plan_overflow =
    cost_policy_diag->source_plan_overflow ||
    policy_report.source_plan_overflow;

  dry_run_diag->encoded_count += dry_run_report.encoded_count;
  dry_run_diag->blocked_count += dry_run_report.blocked_count;
  dry_run_diag->skipped_count += dry_run_report.skipped_count;
  dry_run_diag->role_excluded_count += dry_run_report.role_excluded_count;
  dry_run_diag->not_native_count += dry_run_report.not_native_count;
  dry_run_diag->cost_policy_blocked_count +=
    dry_run_report.cost_policy_blocked_count;
  dry_run_diag->missing_upload_handle_count +=
    dry_run_report.missing_upload_handle_count;
  dry_run_diag->barrier_required_count +=
    dry_run_report.barrier_required_count;
  dry_run_diag->readback_risk_count += dry_run_report.readback_risk_count;
  dry_run_diag->fallback_bridge_required_count +=
    dry_run_report.fallback_bridge_required_count;
  dry_run_diag->capability_blocker_count +=
    dry_run_report.capability_blocker_count;
  dry_run_diag->resource_requirement_blocker_count +=
    dry_run_report.resource_requirement_blocker_count;
  dry_run_diag->command_list_unavailable_count +=
    dry_run_report.command_list_unavailable_count;
  dry_run_diag->command_capacity_count +=
    dry_run_report.command_capacity_count;
  dry_run_diag->state_not_encodable_count +=
    dry_run_report.state_not_encodable_count;
  dry_run_diag->unsupported_op_count += dry_run_report.unsupported_op_count;
  dry_run_diag->validation_failed_count +=
    dry_run_report.validation_failed_count;
  dry_run_diag->source_overflow_count +=
    dry_run_report.source_overflow_count;
  dry_run_diag->report_overflow_count +=
    dry_run_report.report_overflow_count;
  dry_run_diag->estimated_command_count +=
    dry_run_report.estimated_command_count;
  dry_run_diag->estimated_command_bytes +=
    dry_run_report.estimated_command_bytes;
  dry_run_diag->item_overflow =
    dry_run_diag->item_overflow || dry_run_report.item_overflow;
  dry_run_diag->readiness_overflow =
    dry_run_diag->readiness_overflow || dry_run_report.readiness_overflow;
  dry_run_diag->requirement_overflow =
    dry_run_diag->requirement_overflow ||
    dry_run_report.requirement_overflow;
  dry_run_diag->capability_rule_overflow =
    dry_run_diag->capability_rule_overflow ||
    dry_run_report.capability_rule_overflow;
  dry_run_diag->cost_policy_overflow =
    dry_run_diag->cost_policy_overflow ||
    dry_run_report.cost_policy_overflow;
  dry_run_diag->chain_overflow =
    dry_run_diag->chain_overflow || dry_run_report.chain_overflow;
  dry_run_diag->source_plan_overflow =
    dry_run_diag->source_plan_overflow ||
    dry_run_report.source_plan_overflow;

  abstract_lists_diag->ready_count += abstract_manifest.ready_count;
  abstract_lists_diag->blocked_count += abstract_manifest.blocked_count;
  abstract_lists_diag->skipped_count += abstract_manifest.skipped_count;
  abstract_lists_diag->ready_for_future_submit_count +=
    abstract_manifest.ready_for_future_submit_count;
  abstract_lists_diag->bind_target_count += abstract_manifest.bind_target_count;
  abstract_lists_diag->bind_resource_count +=
    abstract_manifest.bind_resource_count;
  abstract_lists_diag->barrier_count += abstract_manifest.barrier_count;
  abstract_lists_diag->command_count += abstract_manifest.command_count;
  abstract_lists_diag->fallback_surface_count +=
    abstract_manifest.fallback_surface_count;
  abstract_lists_diag->fallback_composite_count +=
    abstract_manifest.fallback_composite_count;
  abstract_lists_diag->readback_blocker_count +=
    abstract_manifest.readback_blocker_count;
  abstract_lists_diag->estimated_packet_count +=
    abstract_manifest.estimated_packet_count;
  abstract_lists_diag->estimated_packet_bytes +=
    abstract_manifest.estimated_packet_bytes;
  abstract_lists_diag->role_excluded_count +=
    abstract_manifest.role_excluded_count;
  abstract_lists_diag->dry_run_not_encoded_count +=
    abstract_manifest.dry_run_not_encoded_count;
  abstract_lists_diag->missing_upload_handle_count +=
    abstract_manifest.missing_upload_handle_count;
  abstract_lists_diag->barrier_required_count +=
    abstract_manifest.barrier_required_count;
  abstract_lists_diag->readback_risk_count +=
    abstract_manifest.readback_risk_count;
  abstract_lists_diag->fallback_bridge_required_count +=
    abstract_manifest.fallback_bridge_required_count;
  abstract_lists_diag->capability_blocker_count +=
    abstract_manifest.capability_blocker_count;
  abstract_lists_diag->resource_contract_blocker_count +=
    abstract_manifest.resource_contract_blocker_count;
  abstract_lists_diag->command_list_unavailable_count +=
    abstract_manifest.command_list_unavailable_count;
  abstract_lists_diag->command_capacity_count +=
    abstract_manifest.command_capacity_count;
  abstract_lists_diag->source_overflow_count +=
    abstract_manifest.source_overflow_count;
  abstract_lists_diag->list_capacity_overflow_count +=
    abstract_manifest.list_capacity_overflow_count;
  abstract_lists_diag->packet_capacity_overflow_count +=
    abstract_manifest.packet_capacity_overflow_count;
  abstract_lists_diag->list_overflow =
    abstract_lists_diag->list_overflow || abstract_manifest.list_overflow;
  abstract_lists_diag->packet_overflow =
    abstract_lists_diag->packet_overflow || abstract_manifest.packet_overflow;
  abstract_lists_diag->contract_overflow =
    abstract_lists_diag->contract_overflow ||
    abstract_manifest.contract_overflow;
  abstract_lists_diag->dry_run_overflow =
    abstract_lists_diag->dry_run_overflow ||
    abstract_manifest.dry_run_overflow;
  abstract_lists_diag->chain_overflow =
    abstract_lists_diag->chain_overflow || abstract_manifest.chain_overflow;
  abstract_lists_diag->source_plan_overflow =
    abstract_lists_diag->source_plan_overflow ||
    abstract_manifest.source_plan_overflow;

  command_list_splits_diag->ready_count += split_plan.ready_count;
  command_list_splits_diag->blocked_count += split_plan.blocked_count;
  command_list_splits_diag->skipped_count += split_plan.skipped_count;
  command_list_splits_diag->ready_for_future_submit_count +=
    split_plan.ready_for_future_submit_count;
  command_list_splits_diag->split_count += split_plan.split_count;
  command_list_splits_diag->continuation_count +=
    split_plan.continuation_count;
  command_list_splits_diag->rebind_target_count +=
    split_plan.rebind_target_count;
  command_list_splits_diag->rebind_resources_count +=
    split_plan.rebind_resources_count;
  command_list_splits_diag->bind_target_count +=
    split_plan.bind_target_count;
  command_list_splits_diag->bind_resource_count +=
    split_plan.bind_resource_count;
  command_list_splits_diag->barrier_count += split_plan.barrier_count;
  command_list_splits_diag->command_count += split_plan.command_count;
  command_list_splits_diag->fallback_surface_count +=
    split_plan.fallback_surface_count;
  command_list_splits_diag->fallback_composite_count +=
    split_plan.fallback_composite_count;
  command_list_splits_diag->readback_blocker_count +=
    split_plan.readback_blocker_count;
  command_list_splits_diag->estimated_packet_count +=
    split_plan.estimated_packet_count;
  command_list_splits_diag->estimated_packet_bytes +=
    split_plan.estimated_packet_bytes;
  command_list_splits_diag->source_blocked_count +=
    split_plan.source_blocked_count;
  command_list_splits_diag->source_skipped_count +=
    split_plan.source_skipped_count;
  command_list_splits_diag->packet_capacity_split_count +=
    split_plan.packet_capacity_split_count;
  command_list_splits_diag->command_capacity_split_count +=
    split_plan.command_capacity_split_count;
  command_list_splits_diag->barrier_capacity_split_count +=
    split_plan.barrier_capacity_split_count;
  command_list_splits_diag->bind_capacity_split_count +=
    split_plan.bind_capacity_split_count;
  command_list_splits_diag->fallback_bridge_capacity_split_count +=
    split_plan.fallback_bridge_capacity_split_count;
  command_list_splits_diag->byte_capacity_split_count +=
    split_plan.byte_capacity_split_count;
  command_list_splits_diag->invalid_policy_count +=
    split_plan.invalid_policy_count;
  command_list_splits_diag->source_overflow_count +=
    split_plan.source_overflow_count;
  command_list_splits_diag->segment_capacity_overflow_count +=
    split_plan.segment_capacity_overflow_count;
  command_list_splits_diag->segment_overflow =
    command_list_splits_diag->segment_overflow ||
    split_plan.segment_overflow;
  command_list_splits_diag->source_list_overflow =
    command_list_splits_diag->source_list_overflow ||
    split_plan.source_list_overflow;
  command_list_splits_diag->source_packet_overflow =
    command_list_splits_diag->source_packet_overflow ||
    split_plan.source_packet_overflow;
  command_list_splits_diag->source_contract_overflow =
    command_list_splits_diag->source_contract_overflow ||
    split_plan.source_contract_overflow;
  command_list_splits_diag->source_dry_run_overflow =
    command_list_splits_diag->source_dry_run_overflow ||
    split_plan.source_dry_run_overflow;
  command_list_splits_diag->source_chain_overflow =
    command_list_splits_diag->source_chain_overflow ||
    split_plan.source_chain_overflow;
  command_list_splits_diag->source_plan_overflow =
    command_list_splits_diag->source_plan_overflow ||
    split_plan.source_plan_overflow;

  encode_adapter_diag->accepted_count +=
    encode_adapter_report.accepted_count;
  encode_adapter_diag->blocked_count +=
    encode_adapter_report.blocked_count;
  encode_adapter_diag->skipped_count +=
    encode_adapter_report.skipped_count;
  encode_adapter_diag->ready_for_future_submit_count +=
    encode_adapter_report.ready_for_future_submit_count;
  encode_adapter_diag->continuation_count +=
    encode_adapter_report.continuation_count;
  encode_adapter_diag->rebind_target_count +=
    encode_adapter_report.rebind_target_count;
  encode_adapter_diag->rebind_resources_count +=
    encode_adapter_report.rebind_resources_count;
  encode_adapter_diag->bind_target_count +=
    encode_adapter_report.bind_target_count;
  encode_adapter_diag->bind_resource_count +=
    encode_adapter_report.bind_resource_count;
  encode_adapter_diag->barrier_count += encode_adapter_report.barrier_count;
  encode_adapter_diag->command_count += encode_adapter_report.command_count;
  encode_adapter_diag->fallback_surface_count +=
    encode_adapter_report.fallback_surface_count;
  encode_adapter_diag->fallback_composite_count +=
    encode_adapter_report.fallback_composite_count;
  encode_adapter_diag->readback_blocker_count +=
    encode_adapter_report.readback_blocker_count;
  encode_adapter_diag->estimated_packet_count +=
    encode_adapter_report.estimated_packet_count;
  encode_adapter_diag->estimated_packet_bytes +=
    encode_adapter_report.estimated_packet_bytes;
  encode_adapter_diag->source_blocked_count +=
    encode_adapter_report.source_blocked_count;
  encode_adapter_diag->source_skipped_count +=
    encode_adapter_report.source_skipped_count;
  encode_adapter_diag->missing_callback_count +=
    encode_adapter_report.missing_callback_count;
  encode_adapter_diag->adapter_rejected_count +=
    encode_adapter_report.adapter_rejected_count;
  encode_adapter_diag->unsupported_packet_count +=
    encode_adapter_report.unsupported_packet_count;
  encode_adapter_diag->command_list_unavailable_count +=
    encode_adapter_report.command_list_unavailable_count;
  encode_adapter_diag->source_overflow_count +=
    encode_adapter_report.source_overflow_count;
  encode_adapter_diag->report_capacity_overflow_count +=
    encode_adapter_report.report_capacity_overflow_count;
  encode_adapter_diag->report_overflow =
    encode_adapter_diag->report_overflow ||
    encode_adapter_report.report_overflow;
  encode_adapter_diag->source_list_overflow =
    encode_adapter_diag->source_list_overflow ||
    encode_adapter_report.source_list_overflow;
  encode_adapter_diag->source_packet_overflow =
    encode_adapter_diag->source_packet_overflow ||
    encode_adapter_report.source_packet_overflow;
  encode_adapter_diag->source_contract_overflow =
    encode_adapter_diag->source_contract_overflow ||
    encode_adapter_report.source_contract_overflow;
  encode_adapter_diag->source_dry_run_overflow =
    encode_adapter_diag->source_dry_run_overflow ||
    encode_adapter_report.source_dry_run_overflow;
  encode_adapter_diag->source_chain_overflow =
    encode_adapter_diag->source_chain_overflow ||
    encode_adapter_report.source_chain_overflow;
  encode_adapter_diag->source_plan_overflow =
    encode_adapter_diag->source_plan_overflow ||
    encode_adapter_report.source_plan_overflow;
  encode_adapter_diag->source_split_overflow =
    encode_adapter_diag->source_split_overflow ||
    encode_adapter_report.source_split_overflow;

  fallback_placement_diag->non_fallback_chain_count +=
    fallback_placement_plan.non_fallback_chain_count;
  fallback_placement_diag->ordered_direct_count +=
    fallback_placement_plan.ordered_direct_count;
  fallback_placement_diag->independent_prerender_count +=
    fallback_placement_plan.independent_prerender_count;
  fallback_placement_diag->bridged_prerender_count +=
    fallback_placement_plan.bridged_prerender_count;
  fallback_placement_diag->cache_reuse_candidate_count +=
    fallback_placement_plan.cache_reuse_candidate_count;
  fallback_placement_diag->blocked_count +=
    fallback_placement_plan.blocked_count;
  fallback_placement_diag->bridgeable_count +=
    fallback_placement_plan.bridgeable_count;
  fallback_placement_diag->pre_renderable_count +=
    fallback_placement_plan.pre_renderable_count;
  fallback_placement_diag->cacheable_count +=
    fallback_placement_plan.cacheable_count;
  fallback_placement_diag->preserves_island_count +=
    fallback_placement_plan.preserves_island_count;
  fallback_placement_diag->estimated_temporary_bytes +=
    fallback_placement_plan.estimated_temporary_bytes;
  fallback_placement_diag->synthetic_composite_count +=
    fallback_placement_plan.synthetic_composite_count;
  fallback_placement_diag->role_excluded_count +=
    fallback_placement_plan.role_excluded_count;
  fallback_placement_diag->not_software_fallback_count +=
    fallback_placement_plan.not_software_fallback_count;
  fallback_placement_diag->ordered_dependency_count +=
    fallback_placement_plan.ordered_dependency_count;
  fallback_placement_diag->readback_required_count +=
    fallback_placement_plan.readback_required_count;
  fallback_placement_diag->missing_fallback_surface_count +=
    fallback_placement_plan.missing_fallback_surface_count;
  fallback_placement_diag->missing_synthetic_composite_count +=
    fallback_placement_plan.missing_synthetic_composite_count;
  fallback_placement_diag->bridge_target_mismatch_count +=
    fallback_placement_plan.bridge_target_mismatch_count;
  fallback_placement_diag->workspace_capacity_count +=
    fallback_placement_plan.workspace_capacity_count;
  fallback_placement_diag->barrier_required_count +=
    fallback_placement_plan.barrier_required_count;
  fallback_placement_diag->resource_contract_blocker_count +=
    fallback_placement_plan.resource_contract_blocker_count;
  fallback_placement_diag->abstract_list_not_ready_count +=
    fallback_placement_plan.abstract_list_not_ready_count;
  fallback_placement_diag->source_plan_overflow_count +=
    fallback_placement_plan.source_plan_overflow_count;
  fallback_placement_diag->placement_capacity_overflow_count +=
    fallback_placement_plan.placement_capacity_overflow_count;
  fallback_placement_diag->placement_overflow =
    fallback_placement_diag->placement_overflow ||
    fallback_placement_plan.placement_overflow;
  fallback_placement_diag->source_plan_overflow =
    fallback_placement_diag->source_plan_overflow ||
    fallback_placement_plan.source_plan_overflow;
  fallback_placement_diag->chain_overflow =
    fallback_placement_diag->chain_overflow ||
    fallback_placement_plan.chain_overflow;
  fallback_placement_diag->island_overflow =
    fallback_placement_diag->island_overflow ||
    fallback_placement_plan.island_overflow;
  fallback_placement_diag->requirement_overflow =
    fallback_placement_diag->requirement_overflow ||
    fallback_placement_plan.requirement_overflow;
  fallback_placement_diag->contract_overflow =
    fallback_placement_diag->contract_overflow ||
    fallback_placement_plan.contract_overflow;
  fallback_placement_diag->abstract_list_overflow =
    fallback_placement_diag->abstract_list_overflow ||
    fallback_placement_plan.abstract_list_overflow;

  fallback_workspace_budget_diag->fit_count +=
    workspace_budget_report.fit_count;
  fallback_workspace_budget_diag->blocked_count +=
    workspace_budget_report.blocked_count;
  fallback_workspace_budget_diag->skipped_count +=
    workspace_budget_report.skipped_count;
  fallback_workspace_budget_diag->over_budget_count +=
    workspace_budget_report.over_budget_count;
  fallback_workspace_budget_diag->bridgeable_count +=
    workspace_budget_report.bridgeable_count;
  fallback_workspace_budget_diag->pre_renderable_count +=
    workspace_budget_report.pre_renderable_count;
  fallback_workspace_budget_diag->cacheable_count +=
    workspace_budget_report.cacheable_count;
  fallback_workspace_budget_diag->preserves_island_count +=
    workspace_budget_report.preserves_island_count;
  fallback_workspace_budget_diag->estimated_temporary_bytes +=
    workspace_budget_report.estimated_temporary_bytes;
  fallback_workspace_budget_diag->synthetic_composite_count +=
    workspace_budget_report.synthetic_composite_count;
  fallback_workspace_budget_diag->ordered_direct_count +=
    workspace_budget_report.ordered_direct_count;
  fallback_workspace_budget_diag->not_workspace_candidate_count +=
    workspace_budget_report.not_workspace_candidate_count;
  fallback_workspace_budget_diag->placement_blocked_count +=
    workspace_budget_report.placement_blocked_count;
  fallback_workspace_budget_diag->temporary_bytes_over_budget_count +=
    workspace_budget_report.temporary_bytes_over_budget_count;
  fallback_workspace_budget_diag->synthetic_composite_over_budget_count +=
    workspace_budget_report.synthetic_composite_over_budget_count;
  fallback_workspace_budget_diag->source_placement_overflow_count +=
    workspace_budget_report.source_placement_overflow_count;
  fallback_workspace_budget_diag->source_plan_overflow_count +=
    workspace_budget_report.source_plan_overflow_count;
  fallback_workspace_budget_diag->chain_overflow_count +=
    workspace_budget_report.chain_overflow_count;
  fallback_workspace_budget_diag->island_overflow_count +=
    workspace_budget_report.island_overflow_count;
  fallback_workspace_budget_diag->requirement_overflow_count +=
    workspace_budget_report.requirement_overflow_count;
  fallback_workspace_budget_diag->contract_overflow_count +=
    workspace_budget_report.contract_overflow_count;
  fallback_workspace_budget_diag->abstract_list_overflow_count +=
    workspace_budget_report.abstract_list_overflow_count;
  fallback_workspace_budget_diag->report_capacity_overflow_count +=
    workspace_budget_report.report_capacity_overflow_count;
  fallback_workspace_budget_diag->report_overflow =
    fallback_workspace_budget_diag->report_overflow ||
    workspace_budget_report.report_overflow;
  fallback_workspace_budget_diag->source_placement_overflow =
    fallback_workspace_budget_diag->source_placement_overflow ||
    workspace_budget_report.source_placement_overflow;
  fallback_workspace_budget_diag->source_plan_overflow =
    fallback_workspace_budget_diag->source_plan_overflow ||
    workspace_budget_report.source_plan_overflow;
  fallback_workspace_budget_diag->chain_overflow =
    fallback_workspace_budget_diag->chain_overflow ||
    workspace_budget_report.chain_overflow;
  fallback_workspace_budget_diag->island_overflow =
    fallback_workspace_budget_diag->island_overflow ||
    workspace_budget_report.island_overflow;
  fallback_workspace_budget_diag->requirement_overflow =
    fallback_workspace_budget_diag->requirement_overflow ||
    workspace_budget_report.requirement_overflow;
  fallback_workspace_budget_diag->contract_overflow =
    fallback_workspace_budget_diag->contract_overflow ||
    workspace_budget_report.contract_overflow;
  fallback_workspace_budget_diag->abstract_list_overflow =
    fallback_workspace_budget_diag->abstract_list_overflow ||
    workspace_budget_report.abstract_list_overflow;

  free(storage);
  free(island_storage);
  free(readiness_storage);
  free(requirement_storage);
  free(island_contract_storage);
  free(island_contract_req_storage);
  free(policy_storage);
  free(capability_storage);
  free(dry_run_storage);
  free(abstract_list_storage);
  free(abstract_packet_storage);
  free(split_storage);
  free(encode_adapter_storage);
  free(fallback_placement_storage);
  free(workspace_budget_storage);
  return FGFX_OK;
}

static fgfx_status_t fgfx_scene_diag_capture_chains(
                                      const fgfx_frame_plan_t *plan,
                                      const fgfx_display_list_t *list,
                                      const fgfx_surface_t *target,
                                      uint32_t graph_pass_index,
                                      bool graph)
{
  fgfx_scene_diag_state.has_chains = true;
  fgfx_scene_diag_state.has_islands = true;
  fgfx_scene_diag_state.has_readiness = true;
  fgfx_scene_diag_state.has_requirements = true;
  fgfx_scene_diag_state.has_island_contracts = true;
  fgfx_scene_diag_state.has_cost_policy = true;
  fgfx_scene_diag_state.has_dry_run_encode = true;
  fgfx_scene_diag_state.has_abstract_command_lists = true;
  fgfx_scene_diag_state.has_command_list_splits = true;
  fgfx_scene_diag_state.has_encode_adapter = true;
  fgfx_scene_diag_state.has_fallback_placement = true;
  fgfx_scene_diag_state.has_fallback_workspace_budget = true;
  return fgfx_scene_diag_capture_chains_into(
      &fgfx_scene_diag_state.chains, &fgfx_scene_diag_state.islands,
      &fgfx_scene_diag_state.readiness, &fgfx_scene_diag_state.requirements,
      &fgfx_scene_diag_state.island_contracts,
      &fgfx_scene_diag_state.cost_policy,
      &fgfx_scene_diag_state.dry_run_encode,
      &fgfx_scene_diag_state.abstract_lists,
      &fgfx_scene_diag_state.command_list_splits,
      &fgfx_scene_diag_state.encode_adapter,
      &fgfx_scene_diag_state.fallback_placement,
      &fgfx_scene_diag_state.fallback_workspace_budget,
      plan, list, target, graph_pass_index, graph,
      false);
}

static void fgfx_scene_capability_rule_diag_add_summary(
                              fgfx_scene_capability_rule_diag_t *diag,
                              const fgfx_capability_rule_report_t *report)
{
  diag->native_supported_count += report->native_supported_count;
  diag->soft_supported_count += report->soft_supported_count;
  diag->state_command_count += report->state_command_count;
  diag->planned_native_count += report->planned_native_count;
  diag->planned_software_count += report->planned_software_count;
  diag->planned_unsupported_count += report->planned_unsupported_count;
  diag->no_blocker_count += report->no_blocker_count;
  diag->profile_disabled_count += report->profile_disabled_count;
  diag->op_unsupported_count += report->op_unsupported_count;
  diag->source_format_unsupported_count +=
    report->source_format_unsupported_count;
  diag->target_format_unsupported_count +=
    report->target_format_unsupported_count;
  diag->blend_mode_unsupported_count +=
    report->blend_mode_unsupported_count;
  diag->state_not_encodable_count += report->state_not_encodable_count;
  diag->resource_not_encodable_count += report->resource_not_encodable_count;
  diag->three_d_state_unsupported_count +=
    report->three_d_state_unsupported_count;
  diag->material_unsupported_count += report->material_unsupported_count;
  diag->vertex_layout_unsupported_count +=
    report->vertex_layout_unsupported_count;
  diag->validation_failed_count += report->validation_failed_count;
  diag->texture_feedback_unsupported_count +=
    report->texture_feedback_unsupported_count;
  diag->command_list_unavailable_count +=
    report->command_list_unavailable_count;
  diag->rule_overflow = diag->rule_overflow || report->rule_overflow;
  diag->source_pass_overflow =
    diag->source_pass_overflow || report->source_pass_overflow;
}

static fgfx_status_t fgfx_scene_diag_capture_capability_rules_into(
                              fgfx_scene_capability_rule_diag_t *diag,
                              const fgfx_frame_plan_t *plan,
                              const fgfx_display_list_t *list,
                              const fgfx_surface_t *target,
                              uint32_t graph_pass_index,
                              bool graph)
{
  fgfx_capability_rule_t *storage = NULL;
  fgfx_capability_rule_t *new_rules;
  fgfx_capability_rule_report_t report;
  size_t capacity;
  size_t old_count;
  size_t i;
  fgfx_status_t status;

  if (diag == NULL || plan == NULL || list == NULL || target == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  diag->graph = diag->graph || graph;
  capacity = list->count;
  if (capacity > 0u)
    {
      storage = (fgfx_capability_rule_t *)calloc(
          capacity, sizeof(fgfx_capability_rule_t));
      if (storage == NULL)
        {
          return FGFX_ERR_NOMEM;
        }
    }
  fgfx_capability_rule_report_init(&report, storage, capacity);
  status = fgfx_frame_plan_build_capability_rules_prepared(
      &report, plan, list, target, graph_pass_index);
  if (status != FGFX_OK)
    {
      free(storage);
      return status;
    }

  old_count = diag->rule_count;
  if (report.count > 0u)
    {
      new_rules = (fgfx_capability_rule_t *)realloc(
          diag->rules,
          (old_count + report.count) * sizeof(fgfx_capability_rule_t));
      if (new_rules == NULL)
        {
          free(storage);
          return FGFX_ERR_NOMEM;
        }
      diag->rules = new_rules;
      for (i = 0; i < report.count; i++)
        {
          diag->rules[old_count + i] = report.rules[i];
        }
      diag->rule_count += report.count;
    }
  fgfx_scene_capability_rule_diag_add_summary(diag, &report);
  free(storage);
  return FGFX_OK;
}

static fgfx_status_t fgfx_scene_diag_capture_capability_rules(
                              const fgfx_frame_plan_t *plan,
                              const fgfx_display_list_t *list,
                              const fgfx_surface_t *target,
                              uint32_t graph_pass_index,
                              bool graph)
{
  fgfx_scene_diag_state.has_capability_rules = true;
  return fgfx_scene_diag_capture_capability_rules_into(
      &fgfx_scene_diag_state.capability_rules, plan, list, target,
      graph_pass_index, graph);
}

static void fgfx_scene_diag_cost_add(fgfx_cost_t *dst,
                                     const fgfx_cost_t *src)
{
  dst->cpu_cycles += src->cpu_cycles;
  dst->gpu_cycles += src->gpu_cycles;
  dst->bus_bytes_read += src->bus_bytes_read;
  dst->bus_bytes_written += src->bus_bytes_written;
  dst->submit_count += src->submit_count;
  dst->barrier_count += src->barrier_count;
  dst->temporary_bytes += src->temporary_bytes;
  dst->command_bytes += src->command_bytes;
  dst->cache_flush_bytes += src->cache_flush_bytes;
  dst->cache_invalidate_bytes += src->cache_invalidate_bytes;
  dst->quality_loss += src->quality_loss;
}

static void fgfx_scene_diag_stats_add(fgfx_frame_plan_stats_t *dst,
                                      const fgfx_frame_plan_stats_t *src)
{
  dst->op_count += src->op_count;
  dst->native_ops += src->native_ops;
  dst->soft_ops += src->soft_ops;
  dst->unsupported_ops += src->unsupported_ops;
  dst->pass_count += src->pass_count;
  dst->fallback_independent += src->fallback_independent;
  dst->fallback_ordered_direct += src->fallback_ordered_direct;
  dst->fallback_readback += src->fallback_readback;
  dst->layer_pass_count += src->layer_pass_count;
  dst->layer_fallback_count += src->layer_fallback_count;
  dst->fallback_surface_count += src->fallback_surface_count;
  dst->synthetic_composite_count += src->synthetic_composite_count;
  dst->cacheable_fallback_count += src->cacheable_fallback_count;
  dst->resource_dependent_fallback_count +=
    src->resource_dependent_fallback_count;
  dst->submit_count += src->submit_count;
  dst->barrier_count += src->barrier_count;
  dst->estimated_submit_count += src->estimated_submit_count;
  dst->estimated_barrier_count += src->estimated_barrier_count;
  dst->dirty_overflow = dst->dirty_overflow || src->dirty_overflow;
  dst->tile_overflow = dst->tile_overflow || src->tile_overflow;
  dst->barrier_overflow = dst->barrier_overflow || src->barrier_overflow;
  dst->pass_overflow = dst->pass_overflow || src->pass_overflow;
  dst->fallback_surface_overflow = dst->fallback_surface_overflow ||
                                   src->fallback_surface_overflow;
  dst->synthetic_composite_overflow = dst->synthetic_composite_overflow ||
                                      src->synthetic_composite_overflow;
}

typedef struct
{
  fgfx_backend_t backend;
  fgfx_caps_t caps;
} fgfx_scene_preview_backend_t;

static fgfx_caps_t fgfx_scene_preview_backend_get_caps(
                                      const fgfx_backend_t *backend)
{
  fgfx_caps_t caps;
  const fgfx_scene_preview_backend_t *preview_backend;

  memset(&caps, 0, sizeof(caps));
  if (backend == NULL)
    {
      return caps;
    }

  preview_backend =
    (const fgfx_scene_preview_backend_t *)backend->userdata;
  return preview_backend == NULL ? caps : preview_backend->caps;
}

static fgfx_status_t fgfx_scene_preview_backend_render(
                                      const fgfx_backend_t *backend,
                                      const fgfx_display_list_t *list,
                                      fgfx_surface_t *target,
                                      fgfx_diagnostics_t *diag)
{
  (void)backend;
  (void)list;
  (void)target;
  if (diag != NULL)
    {
      memset(diag, 0, sizeof(*diag));
    }
  return FGFX_ERR_UNSUPPORTED;
}

static fgfx_status_t fgfx_scene_preview_backend_estimate(
                                      const fgfx_backend_t *backend,
                                      const fgfx_display_list_t *list,
                                      const fgfx_surface_t *target,
                                      const fgfx_frame_plan_t *plan,
                                      fgfx_cost_t *cost)
{
  uint64_t dirty_area = 0;
  size_t i;

  (void)backend;
  if (list == NULL || target == NULL || plan == NULL || cost == NULL)
    {
      return FGFX_ERR_INVALID;
    }

  memset(cost, 0, sizeof(*cost));
  if (plan->dirty != NULL)
    {
      for (i = 0; i < plan->dirty->count; i++)
        {
          fgfx_rect_t rect = fgfx_rect_normalize(plan->dirty->rects[i]);
          if (!fgfx_rect_is_empty(rect))
            {
              dirty_area += (uint64_t)rect.w * (uint64_t)rect.h;
            }
        }
    }

  cost->gpu_cycles = (uint64_t)list->count * 32u + dirty_area * 2u;
  cost->bus_bytes_read = dirty_area *
    (target->format == FGFX_FORMAT_RGB565 ? 2u :
     target->format == FGFX_FORMAT_A8 ? 1u : 4u);
  cost->bus_bytes_written = cost->bus_bytes_read;
  cost->submit_count = list->count == 0 ? 0u :
                       plan->passes != NULL && plan->passes->count > 0 ?
                       (uint32_t)plan->passes->count : 1u;
  cost->barrier_count = plan->barriers == NULL ? 0u :
                        (uint32_t)plan->barriers->count;
  cost->command_bytes = (uint32_t)list->count * 16u;
  cost->temporary_bytes = plan->cost.temporary_bytes;
  return FGFX_OK;
}

static void fgfx_scene_preview_backend_init(
                                      fgfx_scene_preview_backend_t *backend,
                                      const char *name,
                                      fgfx_caps_t caps)
{
  if (backend == NULL)
    {
      return;
    }

  memset(backend, 0, sizeof(*backend));
  backend->caps = caps;
  backend->backend.name = name;
  backend->backend.userdata = backend;
  backend->backend.get_caps = fgfx_scene_preview_backend_get_caps;
  backend->backend.render = fgfx_scene_preview_backend_render;
  backend->backend.estimate = fgfx_scene_preview_backend_estimate;
}

static fgfx_caps_t fgfx_scene_preview_blitter2d_caps(void)
{
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.surface_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.texture_formats = caps.surface_formats;
  caps.blend_modes = (1u << FGFX_BLEND_REPLACE) |
                     (1u << FGFX_BLEND_SRC_OVER);
  caps.clip = true;
  caps.clear = true;
  caps.fill_rect = true;
  caps.blit = true;
  caps.filter_nearest = true;
  caps.command_list = true;
  return caps;
}

static fgfx_caps_t fgfx_scene_preview_nemap_caps(void)
{
  fgfx_caps_t caps;

  memset(&caps, 0, sizeof(caps));
  caps.profile_2d = true;
  caps.surface_formats = 1u << FGFX_FORMAT_RGBA8888;
  caps.texture_formats = (1u << FGFX_FORMAT_RGBA8888) |
                         (1u << FGFX_FORMAT_A8);
  caps.blend_modes = (1u << FGFX_BLEND_REPLACE) |
                     (1u << FGFX_BLEND_SRC_OVER) |
                     (1u << FGFX_BLEND_ADD);
  caps.clip = true;
  caps.clear = true;
  caps.fill_rect = true;
  caps.stroke_rect = true;
  caps.line = true;
  caps.blit = true;
  caps.blit_scale = true;
  caps.blit_affine = true;
  caps.filter_nearest = true;
  caps.filter_bilinear = true;
  caps.mask = true;
  caps.gradient = true;
  caps.command_list = true;
  return caps;
}

static void fgfx_scene_backend_preview_set_backend_kind(
                                      fgfx_scene_backend_preview_t *preview,
                                      uint32_t backend_kind)
{
  if (preview == NULL)
    {
      return;
    }

  if (!preview->has_backend_kind)
    {
      preview->backend_kind = backend_kind;
      preview->has_backend_kind = true;
    }
  else if (preview->backend_kind != backend_kind)
    {
      preview->backend_kind = FGFX_PLAN_BACKEND_MIXED;
    }
}

static fgfx_abstract_encode_result_t fgfx_scene_encode_adapter_segment(
                                      fgfx_abstract_encode_adapter_t *adapter,
                                      const fgfx_abstract_command_list_manifest_t
                                        *manifest,
                                      const fgfx_command_list_split_plan_t
                                        *splits,
                                      uint32_t segment_index,
                                      const fgfx_command_list_split_segment_t
                                        *segment)
{
  (void)adapter;
  (void)manifest;
  (void)splits;
  (void)segment_index;
  (void)segment;
  return FGFX_ABSTRACT_ENCODE_CONTINUE;
}

static fgfx_abstract_encode_result_t fgfx_scene_encode_adapter_packet(
                                      fgfx_abstract_encode_adapter_t *adapter,
                                      const fgfx_abstract_command_list_manifest_t
                                        *manifest,
                                      const fgfx_command_list_split_plan_t
                                        *splits,
                                      uint32_t segment_index,
                                      const fgfx_command_list_split_segment_t
                                        *segment,
                                      uint32_t packet_index,
                                      const fgfx_abstract_command_packet_t
                                        *packet)
{
  (void)adapter;
  (void)manifest;
  (void)splits;
  (void)segment_index;
  (void)segment;
  (void)packet_index;
  (void)packet;
  return FGFX_ABSTRACT_ENCODE_CONTINUE;
}

static void fgfx_scene_backend_preview_set_role_semantics(
                                      fgfx_scene_backend_preview_t *preview,
                                      const char *role)
{
  if (preview == NULL)
    {
      return;
    }

  preview->role_class = "unknown";
  if (role != NULL && strcmp(role, "soft") == 0)
    {
      preview->role_class = "software_oracle";
      preview->draws_pixels = true;
    }
  else if (role != NULL && strcmp(role, "trace") == 0)
    {
      preview->role_class = "diagnostics_recorder";
      preview->records_diagnostics = true;
    }
  else if (role != NULL &&
           (strcmp(role, "blitter2d") == 0 || strcmp(role, "nemap") == 0))
    {
      preview->role_class = "command_encoder_scaffold";
      preview->encodes_commands = true;
      preview->candidate_for_hardware_island = true;
    }
}

static fgfx_scene_backend_preview_t *fgfx_scene_backend_preview_append(
                                      const char *role,
                                      const char *name,
                                      bool graph)
{
  fgfx_scene_backend_preview_t *new_items;
  fgfx_scene_backend_preview_t *preview;
  fgfx_scene_backend_preview_list_t *list =
    &fgfx_scene_diag_state.backend_previews;

  if (list->count == list->capacity)
    {
      size_t capacity = list->capacity == 0u ? 4u : list->capacity * 2u;
      new_items = (fgfx_scene_backend_preview_t *)realloc(
          list->items, capacity * sizeof(fgfx_scene_backend_preview_t));
      if (new_items == NULL)
        {
          fgfx_scene_diag_state.status = FGFX_ERR_NOMEM;
          return NULL;
        }
      list->items = new_items;
      list->capacity = capacity;
    }

  preview = &list->items[list->count++];
  memset(preview, 0, sizeof(*preview));
  preview->role = role;
  preview->name = name;
  fgfx_scene_backend_preview_set_role_semantics(preview, role);
  preview->graph = graph;
  preview->status = FGFX_OK;
  preview->ok = true;
  preview->backend_kind = FGFX_PLAN_BACKEND_SOFT;
  preview->chains.graph = graph;
  preview->islands.graph = graph;
  preview->readiness.graph = graph;
  preview->requirements.graph = graph;
  preview->capability_rules.graph = graph;
  preview->cost_policy.graph = graph;
  preview->dry_run_encode.graph = graph;
  preview->abstract_lists.graph = graph;
  preview->command_list_splits.graph = graph;
  preview->encode_adapter.graph = graph;
  fgfx_scene_diag_state.has_backend_previews = true;
  return preview;
}

static fgfx_status_t fgfx_scene_diag_capture_backend_preview_plan(
                                      const char *role,
                                      const char *name,
                                      const fgfx_surface_t *target,
                                      const fgfx_display_list_t *list,
                                      const fgfx_backend_t *backend)
{
  fgfx_scene_backend_preview_t *preview;
  fgfx_scene_plan_storage_t storage;
  fgfx_status_t status;

  preview = fgfx_scene_backend_preview_append(role, name, false);
  if (preview == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  status = fgfx_scene_plan_storage_init(&storage,
                                        list == NULL ? 0u : list->count);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_frame_plan_build(&storage.plan, list, target, backend, NULL);
  preview->status = status;
  preview->ok = status == FGFX_OK;
  if (status == FGFX_OK)
    {
      fgfx_scene_diag_stats_add(&preview->stats, &storage.plan.stats);
      fgfx_scene_diag_cost_add(&preview->cost, &storage.plan.cost);
      fgfx_scene_backend_preview_set_backend_kind(
          preview, (uint32_t)storage.plan.backend_kind);
      status = fgfx_scene_diag_capture_chains_into(
          &preview->chains, &preview->islands, &preview->readiness,
          &preview->requirements, &preview->island_contracts,
          &preview->cost_policy,
          &preview->dry_run_encode,
          &preview->abstract_lists,
          &preview->command_list_splits,
          &preview->encode_adapter,
          &preview->fallback_placement,
          &preview->fallback_workspace_budget,
          &storage.plan, list, target, 0u, false,
          preview->candidate_for_hardware_island);
      if (status == FGFX_OK)
        {
          status = fgfx_scene_diag_capture_capability_rules_into(
              &preview->capability_rules, &storage.plan, list, target, 0u,
              false);
        }
    }
  else if (status != FGFX_ERR_INVALID && status != FGFX_ERR_NOMEM)
    {
      status = FGFX_OK;
    }

  fgfx_scene_plan_storage_deinit(&storage);
  return status;
}

static fgfx_status_t fgfx_scene_diag_capture_backend_preview_graph(
                                      const char *role,
                                      const char *name,
                                      const fgfx_frame_graph_t *graph,
                                      const fgfx_backend_t *backend)
{
  fgfx_scene_backend_preview_t *preview;
  fgfx_scene_graph_plan_storage_t storage;
  fgfx_status_t status;
  size_t i;

  preview = fgfx_scene_backend_preview_append(role, name, true);
  if (preview == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  status = fgfx_scene_graph_plan_storage_init(&storage, graph);
  if (status != FGFX_OK)
    {
      return status;
    }

  status = fgfx_frame_graph_plan_build_prepared(&storage.plan, graph,
                                                backend, NULL);
  preview->status = status;
  preview->ok = status == FGFX_OK;
  if (status == FGFX_OK)
    {
      preview->graph_stats = storage.plan.stats;
      preview->has_graph_stats = true;
      for (i = 0; i < storage.plan.count; i++)
        {
          const fgfx_frame_plan_t *pass_plan = storage.plan.passes[i].plan;
          if (pass_plan != NULL)
            {
              fgfx_scene_diag_stats_add(&preview->stats,
                                        &pass_plan->stats);
              fgfx_scene_diag_cost_add(&preview->cost, &pass_plan->cost);
              fgfx_scene_backend_preview_set_backend_kind(
                  preview, (uint32_t)pass_plan->backend_kind);
              status = fgfx_scene_diag_capture_chains_into(
                  &preview->chains, &preview->islands, &preview->readiness,
                  &preview->requirements, &preview->island_contracts,
                  &preview->cost_policy,
                  &preview->dry_run_encode,
                  &preview->abstract_lists,
                  &preview->command_list_splits,
                  &preview->encode_adapter,
                  &preview->fallback_placement,
                  &preview->fallback_workspace_budget,
                  pass_plan, graph->passes[i].list,
                  graph->passes[i].target, (uint32_t)i, true,
                  preview->candidate_for_hardware_island);
              if (status == FGFX_OK)
                {
                  status = fgfx_scene_diag_capture_capability_rules_into(
                      &preview->capability_rules, pass_plan,
                      graph->passes[i].list, graph->passes[i].target,
                      (uint32_t)i, true);
                }
              if (status != FGFX_OK)
                {
                  break;
                }
            }
        }
    }
  else if (status != FGFX_ERR_INVALID && status != FGFX_ERR_NOMEM)
    {
      status = FGFX_OK;
    }

  fgfx_scene_graph_plan_storage_deinit(&storage);
  return status;
}

static fgfx_status_t fgfx_scene_diag_capture_backend_previews_plan(
                                      const fgfx_surface_t *target,
                                      const fgfx_display_list_t *list)
{
  fgfx_trace_buffer_t trace_buffer;
  fgfx_trace_backend_t trace_backend;
  fgfx_blitter2d_backend_t blitter_backend;
  fgfx_nemap_backend_t nemap_backend;
  fgfx_scene_preview_backend_t trace_preview;
  fgfx_scene_preview_backend_t blitter_preview;
  fgfx_scene_preview_backend_t nemap_preview;
  const fgfx_backend_t *backend;
  fgfx_caps_t caps;
  fgfx_status_t status;

  status = fgfx_scene_diag_capture_backend_preview_plan(
      "soft", "soft reference", target, list, fgfx_soft_backend());
  if (status != FGFX_OK)
    {
      return status;
    }

  caps = fgfx_soft_backend()->get_caps(fgfx_soft_backend());
  fgfx_trace_buffer_init(&trace_buffer, NULL, 0u);
  fgfx_trace_backend_init(&trace_backend, &trace_buffer, caps);
  backend = fgfx_trace_backend_as_backend(&trace_backend);
  caps = backend->get_caps(backend);
  fgfx_scene_preview_backend_init(&trace_preview,
                                  "fgfx-preview-trace-c", caps);
  status = fgfx_scene_diag_capture_backend_preview_plan(
      "trace", "Trace diagnostics", target, list, &trace_preview.backend);
  if (status != FGFX_OK)
    {
      return status;
    }

  fgfx_blitter2d_backend_init(&blitter_backend, NULL,
                              fgfx_scene_preview_blitter2d_caps());
  backend = fgfx_blitter2d_backend_as_backend(&blitter_backend);
  caps = backend->get_caps(backend);
  fgfx_scene_preview_backend_init(&blitter_preview,
                                  "fgfx-preview-blitter2d-c", caps);
  status = fgfx_scene_diag_capture_backend_preview_plan(
      "blitter2d", "Blitter2D-like", target, list,
      &blitter_preview.backend);
  if (status != FGFX_OK)
    {
      return status;
    }

  fgfx_nemap_backend_init(&nemap_backend, NULL,
                         fgfx_scene_preview_nemap_caps());
  backend = fgfx_nemap_backend_as_backend(&nemap_backend);
  caps = backend->get_caps(backend);
  fgfx_scene_preview_backend_init(&nemap_preview,
                                  "fgfx-preview-nemap-c", caps);
  return fgfx_scene_diag_capture_backend_preview_plan(
      "nemap", "nemap", target, list, &nemap_preview.backend);
}

static fgfx_status_t fgfx_scene_diag_capture_backend_previews_graph(
                                      const fgfx_frame_graph_t *graph)
{
  fgfx_trace_buffer_t trace_buffer;
  fgfx_trace_backend_t trace_backend;
  fgfx_blitter2d_backend_t blitter_backend;
  fgfx_nemap_backend_t nemap_backend;
  fgfx_scene_preview_backend_t trace_preview;
  fgfx_scene_preview_backend_t blitter_preview;
  fgfx_scene_preview_backend_t nemap_preview;
  const fgfx_backend_t *backend;
  fgfx_caps_t caps;
  fgfx_status_t status;

  status = fgfx_scene_diag_capture_backend_preview_graph(
      "soft", "soft reference", graph, fgfx_soft_backend());
  if (status != FGFX_OK)
    {
      return status;
    }

  caps = fgfx_soft_backend()->get_caps(fgfx_soft_backend());
  fgfx_trace_buffer_init(&trace_buffer, NULL, 0u);
  fgfx_trace_backend_init(&trace_backend, &trace_buffer, caps);
  backend = fgfx_trace_backend_as_backend(&trace_backend);
  caps = backend->get_caps(backend);
  fgfx_scene_preview_backend_init(&trace_preview,
                                  "fgfx-preview-trace-c", caps);
  status = fgfx_scene_diag_capture_backend_preview_graph(
      "trace", "Trace diagnostics", graph, &trace_preview.backend);
  if (status != FGFX_OK)
    {
      return status;
    }

  fgfx_blitter2d_backend_init(&blitter_backend, NULL,
                              fgfx_scene_preview_blitter2d_caps());
  backend = fgfx_blitter2d_backend_as_backend(&blitter_backend);
  caps = backend->get_caps(backend);
  fgfx_scene_preview_backend_init(&blitter_preview,
                                  "fgfx-preview-blitter2d-c", caps);
  status = fgfx_scene_diag_capture_backend_preview_graph(
      "blitter2d", "Blitter2D-like", graph, &blitter_preview.backend);
  if (status != FGFX_OK)
    {
      return status;
    }

  fgfx_nemap_backend_init(&nemap_backend, NULL,
                         fgfx_scene_preview_nemap_caps());
  backend = fgfx_nemap_backend_as_backend(&nemap_backend);
  caps = backend->get_caps(backend);
  fgfx_scene_preview_backend_init(&nemap_preview,
                                  "fgfx-preview-nemap-c", caps);
  return fgfx_scene_diag_capture_backend_preview_graph(
      "nemap", "nemap", graph, &nemap_preview.backend);
}

static void fgfx_scene_diag_begin(FILE *fp, const char *scene,
                                  const char *profile,
                                  uint32_t width, uint32_t height,
                                  const char *implementation)
{
  memset(&fgfx_scene_diag_state, 0, sizeof(fgfx_scene_diag_state));
  fgfx_scene_diag_state.fp = fp;
  fgfx_scene_diag_state.scene = scene;
  fgfx_scene_diag_state.profile = profile;
  fgfx_scene_diag_state.width = width;
  fgfx_scene_diag_state.height = height;
  fgfx_scene_diag_state.implementation = implementation;
  fgfx_scene_diag_state.active = true;
  fgfx_scene_diag_state.status = FGFX_OK;
  fgfx_scene_diag_state.backend_kind = FGFX_PLAN_BACKEND_SOFT;
  fgfx_scene_diag_state.event_capacity = 8192u;
  fgfx_scene_diag_state.events = (fgfx_trace_event_t *)calloc(
      fgfx_scene_diag_state.event_capacity, sizeof(fgfx_trace_event_t));
  if (fgfx_scene_diag_state.events == NULL)
    {
      fgfx_scene_diag_state.status = FGFX_ERR_NOMEM;
    }
}

static void fgfx_scene_diag_capture_plan(const fgfx_surface_t *target,
                                         const fgfx_display_list_t *list)
{
  fgfx_scene_plan_storage_t storage;
  fgfx_trace_buffer_t trace;
  fgfx_trace_backend_t trace_backend;
  const fgfx_backend_t *backend;
  fgfx_caps_t caps;
  fgfx_status_t status;
  size_t remaining;

  if (!fgfx_scene_diag_state.active ||
      fgfx_scene_diag_state.status != FGFX_OK)
    {
      return;
    }

  status = fgfx_scene_plan_storage_init(&storage,
                                        list == NULL ? 0u : list->count);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
      return;
    }

  backend = fgfx_soft_backend();
  status = fgfx_frame_plan_build(&storage.plan, list, target, backend, NULL);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
      fgfx_scene_plan_storage_deinit(&storage);
      return;
    }

  fgfx_scene_diag_stats_add(&fgfx_scene_diag_state.stats,
                            &storage.plan.stats);
  fgfx_scene_diag_cost_add(&fgfx_scene_diag_state.cost, &storage.plan.cost);
  fgfx_scene_diag_state.backend_kind = (uint32_t)storage.plan.backend_kind;
  status = fgfx_scene_diag_capture_chains(&storage.plan, list, target, 0u,
                                          false);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
      fgfx_scene_plan_storage_deinit(&storage);
      return;
    }

  status = fgfx_scene_diag_capture_capability_rules(&storage.plan, list,
                                                    target, 0u, false);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
      fgfx_scene_plan_storage_deinit(&storage);
      return;
    }

  status = fgfx_scene_diag_capture_backend_previews_plan(target, list);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
      fgfx_scene_plan_storage_deinit(&storage);
      return;
    }

  remaining = fgfx_scene_diag_state.event_capacity -
              fgfx_scene_diag_state.event_count;
  fgfx_trace_buffer_init(&trace,
                         fgfx_scene_diag_state.events +
                         fgfx_scene_diag_state.event_count,
                         remaining);
  caps = backend->get_caps == NULL ? (fgfx_caps_t){0} :
         backend->get_caps(backend);
  fgfx_trace_backend_init(&trace_backend, &trace, caps);
  status = fgfx_trace_encode_plan(&trace_backend, list, target,
                                  &storage.plan);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
    }
  fgfx_scene_diag_state.event_count += trace.count;
  if (trace.overflow)
    {
      fgfx_scene_diag_state.status = FGFX_ERR_OVERFLOW;
    }

  fgfx_scene_plan_storage_deinit(&storage);
}

static void fgfx_scene_diag_capture_graph(const fgfx_frame_graph_t *graph)
{
  fgfx_scene_graph_plan_storage_t storage;
  fgfx_trace_buffer_t trace;
  fgfx_trace_backend_t trace_backend;
  const fgfx_backend_t *backend;
  fgfx_caps_t caps;
  fgfx_status_t status;
  size_t remaining;
  size_t i;

  if (!fgfx_scene_diag_state.active ||
      fgfx_scene_diag_state.status != FGFX_OK || graph == NULL)
    {
      return;
    }

  status = fgfx_scene_graph_plan_storage_init(&storage, graph);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
      return;
    }

  backend = fgfx_soft_backend();
  status = fgfx_frame_graph_plan_build_prepared(&storage.plan, graph, backend,
                                                NULL);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
      fgfx_scene_graph_plan_storage_deinit(&storage);
      return;
    }

  for (i = 0; i < storage.plan.count; i++)
    {
      const fgfx_frame_plan_t *pass_plan = storage.plan.passes[i].plan;
      if (pass_plan != NULL)
        {
          fgfx_scene_diag_stats_add(&fgfx_scene_diag_state.stats,
                                    &pass_plan->stats);
          fgfx_scene_diag_cost_add(&fgfx_scene_diag_state.cost,
                                   &pass_plan->cost);
          fgfx_scene_diag_state.backend_kind =
            (uint32_t)pass_plan->backend_kind;
          status = fgfx_scene_diag_capture_chains(
              pass_plan, graph->passes[i].list, graph->passes[i].target,
              (uint32_t)i, true);
          if (status != FGFX_OK)
            {
              fgfx_scene_diag_state.status = status;
              fgfx_scene_graph_plan_storage_deinit(&storage);
              return;
            }
          status = fgfx_scene_diag_capture_capability_rules(
              pass_plan, graph->passes[i].list, graph->passes[i].target,
              (uint32_t)i, true);
          if (status != FGFX_OK)
            {
              fgfx_scene_diag_state.status = status;
              fgfx_scene_graph_plan_storage_deinit(&storage);
              return;
            }
        }
    }
  fgfx_scene_diag_state.graph_stats = storage.plan.stats;
  fgfx_scene_diag_state.has_graph_stats = true;
  status = fgfx_scene_diag_capture_schedule(graph, &storage.hazards);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
      fgfx_scene_graph_plan_storage_deinit(&storage);
      return;
    }

  status = fgfx_scene_diag_capture_backend_previews_graph(graph);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
      fgfx_scene_graph_plan_storage_deinit(&storage);
      return;
    }

  remaining = fgfx_scene_diag_state.event_capacity -
              fgfx_scene_diag_state.event_count;
  fgfx_trace_buffer_init(&trace,
                         fgfx_scene_diag_state.events +
                         fgfx_scene_diag_state.event_count,
                         remaining);
  caps = backend->get_caps == NULL ? (fgfx_caps_t){0} :
         backend->get_caps(backend);
  fgfx_trace_backend_init(&trace_backend, &trace, caps);
  status = fgfx_trace_encode_frame_graph_plan(&trace_backend, graph,
                                              &storage.plan);
  if (status != FGFX_OK)
    {
      fgfx_scene_diag_state.status = status;
    }
  fgfx_scene_diag_state.event_count += trace.count;
  if (trace.overflow)
    {
      fgfx_scene_diag_state.status = FGFX_ERR_OVERFLOW;
    }

  fgfx_scene_graph_plan_storage_deinit(&storage);
}

static void fgfx_scene_json_cost(FILE *fp, const fgfx_cost_t *cost)
{
  fprintf(fp,
          "{\"cpu_cycles\":%llu,\"gpu_cycles\":%llu,"
          "\"bus_bytes_read\":%llu,\"bus_bytes_written\":%llu,"
          "\"submit_count\":%u,\"barrier_count\":%u,"
          "\"temporary_bytes\":%u,\"command_bytes\":%u,"
          "\"cache_flush_bytes\":%u,\"cache_invalidate_bytes\":%u,"
          "\"quality_loss\":%u}",
          (unsigned long long)cost->cpu_cycles,
          (unsigned long long)cost->gpu_cycles,
          (unsigned long long)cost->bus_bytes_read,
          (unsigned long long)cost->bus_bytes_written,
          cost->submit_count, cost->barrier_count, cost->temporary_bytes,
          cost->command_bytes, cost->cache_flush_bytes,
          cost->cache_invalidate_bytes, cost->quality_loss);
}

static void fgfx_scene_json_rect(FILE *fp, fgfx_rect_t rect)
{
  fprintf(fp, "{\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}",
          rect.x, rect.y, rect.w, rect.h);
}

static void fgfx_scene_json_stats(FILE *fp,
                                  const fgfx_frame_plan_stats_t *stats)
{
  fprintf(fp,
          "{\"op_count\":%u,\"native_ops\":%u,\"soft_ops\":%u,"
          "\"unsupported_ops\":%u,\"pass_count\":%u,"
          "\"fallback_independent\":%u,\"fallback_ordered_direct\":%u,"
          "\"fallback_readback\":%u,\"layer_pass_count\":%u,"
          "\"layer_fallback_count\":%u,\"fallback_surface_count\":%u,"
          "\"synthetic_composite_count\":%u,"
          "\"cacheable_fallback_count\":%u,"
          "\"resource_dependent_fallback_count\":%u,"
          "\"submit_count\":%u,\"barrier_count\":%u,"
          "\"estimated_submit_count\":%u,\"estimated_barrier_count\":%u,"
          "\"dirty_overflow\":%s,\"tile_overflow\":%s,"
          "\"barrier_overflow\":%s,\"pass_overflow\":%s,"
          "\"fallback_surface_overflow\":%s,"
          "\"synthetic_composite_overflow\":%s}",
          stats->op_count, stats->native_ops, stats->soft_ops,
          stats->unsupported_ops, stats->pass_count,
          stats->fallback_independent, stats->fallback_ordered_direct,
          stats->fallback_readback, stats->layer_pass_count,
          stats->layer_fallback_count, stats->fallback_surface_count,
          stats->synthetic_composite_count,
          stats->cacheable_fallback_count,
          stats->resource_dependent_fallback_count,
          stats->submit_count, stats->barrier_count,
          stats->estimated_submit_count, stats->estimated_barrier_count,
          stats->dirty_overflow ? "true" : "false",
          stats->tile_overflow ? "true" : "false",
          stats->barrier_overflow ? "true" : "false",
          stats->pass_overflow ? "true" : "false",
          stats->fallback_surface_overflow ? "true" : "false",
          stats->synthetic_composite_overflow ? "true" : "false");
}

static void fgfx_scene_json_graph_stats(
                                  FILE *fp,
                                  const fgfx_frame_graph_plan_stats_t *stats)
{
  fprintf(fp,
          "{\"pass_count\":%u,\"planned_pass_count\":%u,"
          "\"rendered_pass_count\":%u,\"feedback_read_count\":%u,"
          "\"generation_sync_count\":%u,\"validation_failure_count\":%u,"
          "\"barrier_count\":%u,\"submit_count\":%u,"
          "\"fallback_surface_count\":%u,\"synthetic_composite_count\":%u,"
          "\"resource_read_count\":%u,\"resource_write_count\":%u,"
          "\"same_pass_feedback_count\":%u,\"future_feedback_count\":%u,"
          "\"stale_feedback_count\":%u,\"anonymous_feedback_count\":%u,"
          "\"hazard_count\":%u,\"graph_barrier_count\":%u,"
          "\"resource_transition_count\":%u,\"cost\":",
          stats->pass_count, stats->planned_pass_count,
          stats->rendered_pass_count, stats->feedback_read_count,
          stats->generation_sync_count, stats->validation_failure_count,
          stats->barrier_count, stats->submit_count,
          stats->fallback_surface_count, stats->synthetic_composite_count,
          stats->resource_read_count, stats->resource_write_count,
          stats->same_pass_feedback_count, stats->future_feedback_count,
          stats->stale_feedback_count, stats->anonymous_feedback_count,
          stats->hazard_count, stats->graph_barrier_count,
          stats->resource_transition_count);
  fgfx_scene_json_cost(fp, &stats->cost);
  fprintf(fp,
          ",\"dirty_overflow\":%s,\"tile_overflow\":%s,"
          "\"barrier_overflow\":%s,\"pass_overflow\":%s,"
          "\"fallback_surface_overflow\":%s,"
          "\"synthetic_composite_overflow\":%s,"
          "\"hazard_overflow\":%s,\"graph_barrier_overflow\":%s}",
          stats->dirty_overflow ? "true" : "false",
          stats->tile_overflow ? "true" : "false",
          stats->barrier_overflow ? "true" : "false",
          stats->pass_overflow ? "true" : "false",
          stats->fallback_surface_overflow ? "true" : "false",
          stats->synthetic_composite_overflow ? "true" : "false",
          stats->hazard_overflow ? "true" : "false",
          stats->graph_barrier_overflow ? "true" : "false");
}

static const char *fgfx_scene_fallback_name(uint32_t value);
static const char *fgfx_scene_chain_kind_name(uint32_t value);
static const char *fgfx_scene_chain_break_name(uint32_t value);
static const char *fgfx_scene_chain_break_detail_name(uint32_t value);
static const char *fgfx_scene_island_break_name(uint32_t value);
static const char *fgfx_scene_backend_kind_name(uint32_t value);
static const char *fgfx_scene_status_name(int32_t value);

static void fgfx_scene_json_schedule(
                                  FILE *fp,
                                  const fgfx_scene_schedule_diag_t *schedule)
{
  size_t i;

  fprintf(fp,
          "{\"pass_count\":%u,\"dependency_count\":%u,"
          "\"step_count\":%u,\"dependency_overflow\":%s,"
          "\"schedule_overflow\":%s,\"scratch_overflow\":%s,"
          "\"cycle_detected\":%s,\"dependencies\":[",
          schedule->pass_count, (uint32_t)schedule->dependency_count,
          (uint32_t)schedule->step_count,
          schedule->dependency_overflow ? "true" : "false",
          schedule->schedule_overflow ? "true" : "false",
          schedule->scratch_overflow ? "true" : "false",
          schedule->cycle_detected ? "true" : "false");
  for (i = 0; i < schedule->dependency_count; i++)
    {
      const fgfx_frame_graph_dependency_t *dependency =
        &schedule->dependencies[i];
      fprintf(fp,
              "%s{\"producer_pass_index\":%u,"
              "\"consumer_pass_index\":%u,\"access_index\":%u,"
              "\"command_kind\":%u,\"resource_id\":%llu,"
              "\"generation\":%llu,\"anonymous\":%s}",
              i == 0 ? "" : ",",
              dependency->producer_pass_index,
              dependency->consumer_pass_index,
              dependency->access_index,
              dependency->command_kind,
              (unsigned long long)dependency->resource_id,
              (unsigned long long)dependency->generation,
              dependency->anonymous ? "true" : "false");
    }
  fprintf(fp, "],\"steps\":[");
  for (i = 0; i < schedule->step_count; i++)
    {
      const fgfx_frame_graph_schedule_step_t *step = &schedule->steps[i];
      fprintf(fp,
              "%s{\"pass_index\":%u,\"dependency_count\":%u}",
              i == 0 ? "" : ",", step->pass_index,
              step->dependency_count);
    }
  fprintf(fp, "]}");
}

static void fgfx_scene_json_chains(FILE *fp,
                                   const fgfx_scene_chain_diag_t *chains)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"chain_count\":%u,"
          "\"native_hardware_count\":%u,"
          "\"software_fallback_count\":%u,\"software_op_count\":%u,"
          "\"unsupported_count\":%u,\"fallback_surface_count\":%u,"
          "\"synthetic_composite_count\":%u,"
          "\"estimated_submit_count\":%u,"
          "\"estimated_context_restart_count\":%u,"
          "\"chain_overflow\":%s,\"source_pass_overflow\":%s,"
          "\"items\":[",
          chains->graph ? "true" : "false",
          (uint32_t)chains->chain_count,
          chains->native_hardware_count,
          chains->software_fallback_count,
          chains->software_op_count,
          chains->unsupported_count,
          chains->fallback_surface_count,
          chains->synthetic_composite_count,
          chains->estimated_submit_count,
          chains->estimated_context_restart_count,
          chains->chain_overflow ? "true" : "false",
          chains->source_pass_overflow ? "true" : "false");
  for (i = 0; i < chains->chain_count; i++)
    {
      const fgfx_command_chain_t *chain = &chains->chains[i];
      fprintf(fp,
              "%s{\"graph_pass_index\":%u,\"first_pass\":%u,"
              "\"pass_count\":%u,\"first_op\":%u,\"op_count\":%u,"
              "\"kind\":%u,\"kind_name\":\"%s\","
              "\"break_reason\":%u,\"break_reason_name\":\"%s\","
              "\"fallback\":%u,\"fallback_name\":\"%s\","
              "\"barrier_count\":%u,\"fallback_surface_count\":%u,"
              "\"synthetic_composite_count\":%u,"
              "\"estimated_submit_count\":%u,"
              "\"estimated_context_restart_count\":%u,\"cost\":",
              i == 0 ? "" : ",",
              chain->graph_pass_index,
              chain->first_pass,
              chain->pass_count,
              chain->first_op,
              chain->op_count,
              (uint32_t)chain->kind,
              fgfx_scene_chain_kind_name((uint32_t)chain->kind),
              (uint32_t)chain->break_reason,
              fgfx_scene_chain_break_name((uint32_t)chain->break_reason),
              (uint32_t)chain->fallback,
              fgfx_scene_fallback_name((uint32_t)chain->fallback),
              chain->barrier_count,
              chain->fallback_surface_count,
              chain->synthetic_composite_count,
              chain->estimated_submit_count,
              chain->estimated_context_restart_count);
      fgfx_scene_json_cost(fp, &chain->cost);
      fprintf(fp, "}");
    }
  fprintf(fp, "]}");
}

static void fgfx_scene_json_islands(FILE *fp,
                                    const fgfx_scene_island_diag_t *islands)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"island_count\":%u,"
          "\"native_island_count\":%u,"
          "\"bridged_island_count\":%u,"
          "\"bridged_fallback_count\":%u,"
          "\"fallback_surface_count\":%u,"
          "\"synthetic_composite_count\":%u,"
          "\"barrier_count\":%u,\"estimated_submit_count\":%u,"
          "\"estimated_context_restart_count\":%u,"
          "\"island_overflow\":%s,\"chain_overflow\":%s,"
          "\"source_plan_overflow\":%s,"
          "\"fallback_surface_overflow\":%s,"
          "\"synthetic_composite_overflow\":%s,\"items\":[",
          islands->graph ? "true" : "false",
          (uint32_t)islands->island_count,
          islands->native_island_count,
          islands->bridged_island_count,
          islands->bridged_fallback_count,
          islands->fallback_surface_count,
          islands->synthetic_composite_count,
          islands->barrier_count,
          islands->estimated_submit_count,
          islands->estimated_context_restart_count,
          islands->island_overflow ? "true" : "false",
          islands->chain_overflow ? "true" : "false",
          islands->source_plan_overflow ? "true" : "false",
          islands->fallback_surface_overflow ? "true" : "false",
          islands->synthetic_composite_overflow ? "true" : "false");
  for (i = 0; i < islands->island_count; i++)
    {
      const fgfx_command_island_t *island = &islands->islands[i];
      fprintf(fp,
              "%s{\"graph_pass_index\":%u,\"first_chain\":%u,"
              "\"chain_count\":%u,\"first_pass\":%u,"
              "\"pass_count\":%u,\"first_op\":%u,\"op_count\":%u,"
              "\"native_chain_count\":%u,"
              "\"bridged_fallback_count\":%u,"
              "\"fallback_surface_count\":%u,"
              "\"synthetic_composite_count\":%u,"
              "\"barrier_count\":%u,\"estimated_submit_count\":%u,"
              "\"estimated_context_restart_count\":%u,"
              "\"break_reason\":%u,\"break_reason_name\":\"%s\","
              "\"cost\":",
              i == 0 ? "" : ",",
              island->graph_pass_index,
              island->first_chain,
              island->chain_count,
              island->first_pass,
              island->pass_count,
              island->first_op,
              island->op_count,
              island->native_chain_count,
              island->bridged_fallback_count,
              island->fallback_surface_count,
              island->synthetic_composite_count,
              island->barrier_count,
              island->estimated_submit_count,
              island->estimated_context_restart_count,
              (uint32_t)island->break_reason,
              fgfx_scene_island_break_name((uint32_t)island->break_reason));
      fgfx_scene_json_cost(fp, &island->cost);
      fprintf(fp, "}");
    }
  fprintf(fp, "]}");
}

static void fgfx_scene_json_chain_readiness(
                              FILE *fp,
                              const fgfx_scene_chain_readiness_diag_t *readiness)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"item_count\":%u,"
          "\"submit_candidate_count\":%u,"
          "\"fallback_bridgeable_count\":%u,"
          "\"needs_gpu_read_resource_count\":%u,"
          "\"needs_gpu_write_target_count\":%u,"
          "\"needs_upload_handle_count\":%u,"
          "\"needs_barrier_count\":%u,"
          "\"readback_risk_count\":%u,"
          "\"unsupported_break_count\":%u,"
          "\"command_capacity_pressure_count\":%u,"
          "\"readiness_overflow\":%s,"
          "\"chain_overflow\":%s,\"source_plan_overflow\":%s,"
          "\"items\":[",
          readiness->graph ? "true" : "false",
          (uint32_t)readiness->item_count,
          readiness->submit_candidate_count,
          readiness->fallback_bridgeable_count,
          readiness->needs_gpu_read_resource_count,
          readiness->needs_gpu_write_target_count,
          readiness->needs_upload_handle_count,
          readiness->needs_barrier_count,
          readiness->readback_risk_count,
          readiness->unsupported_break_count,
          readiness->command_capacity_pressure_count,
          readiness->readiness_overflow ? "true" : "false",
          readiness->chain_overflow ? "true" : "false",
          readiness->source_plan_overflow ? "true" : "false");
  for (i = 0; i < readiness->item_count; i++)
    {
      const fgfx_command_chain_readiness_t *item = &readiness->items[i];
      fprintf(fp,
              "%s{\"chain_index\":%u,\"graph_pass_index\":%u,"
              "\"first_pass\":%u,\"pass_count\":%u,"
              "\"first_op\":%u,\"op_count\":%u,"
              "\"kind\":%u,\"kind_name\":\"%s\","
              "\"break_reason\":%u,\"break_reason_name\":\"%s\","
              "\"break_detail\":%u,\"break_detail_name\":\"%s\","
              "\"needs_gpu_read_resource\":%s,"
              "\"needs_gpu_write_target\":%s,"
              "\"needs_upload_handle\":%s,"
              "\"needs_barrier\":%s,\"has_readback_risk\":%s,"
              "\"fallback_bridgeable\":%s,\"submit_candidate\":%s,"
              "\"cost_pressure\":{\"submit\":%u,"
              "\"context_restart\":%u,\"target_switch\":%u,"
              "\"resource_bind\":%u,\"state_change\":%u,"
              "\"barrier_cache_ownership\":%u,"
              "\"fallback_allocation\":%u,"
              "\"fallback_composite\":%u,\"command_capacity\":%u}}",
              i == 0 ? "" : ",",
              item->chain_index,
              item->graph_pass_index,
              item->first_pass,
              item->pass_count,
              item->first_op,
              item->op_count,
              (uint32_t)item->kind,
              fgfx_scene_chain_kind_name((uint32_t)item->kind),
              (uint32_t)item->break_reason,
              fgfx_scene_chain_break_name((uint32_t)item->break_reason),
              (uint32_t)item->break_detail,
              fgfx_scene_chain_break_detail_name(
                  (uint32_t)item->break_detail),
              item->needs_gpu_read_resource ? "true" : "false",
              item->needs_gpu_write_target ? "true" : "false",
              item->needs_upload_handle ? "true" : "false",
              item->needs_barrier ? "true" : "false",
              item->has_readback_risk ? "true" : "false",
              item->fallback_bridgeable ? "true" : "false",
              item->submit_candidate ? "true" : "false",
              item->cost_pressure.submit,
              item->cost_pressure.context_restart,
              item->cost_pressure.target_switch,
              item->cost_pressure.resource_bind,
              item->cost_pressure.state_change,
              item->cost_pressure.barrier_cache_ownership,
              item->cost_pressure.fallback_allocation,
              item->cost_pressure.fallback_composite,
              item->cost_pressure.command_capacity);
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_cost_policy_reason_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_COST_POLICY_REASON_NONE: return "none";
    case FGFX_COST_POLICY_REASON_ROLE_EXCLUDED: return "role_excluded";
    case FGFX_COST_POLICY_REASON_NOT_NATIVE: return "not_native";
    case FGFX_COST_POLICY_REASON_NOT_SUBMIT_CANDIDATE:
      return "not_submit_candidate";
    case FGFX_COST_POLICY_REASON_MISSING_UPLOAD_HANDLE:
      return "missing_upload_handle";
    case FGFX_COST_POLICY_REASON_BARRIER_REQUIRED:
      return "barrier_required";
    case FGFX_COST_POLICY_REASON_READBACK_RISK: return "readback_risk";
    case FGFX_COST_POLICY_REASON_FALLBACK_BRIDGE_REQUIRED:
      return "fallback_bridge_required";
    case FGFX_COST_POLICY_REASON_COST_SUBMIT: return "cost_submit";
    case FGFX_COST_POLICY_REASON_COST_CONTEXT_RESTART:
      return "cost_context_restart";
    case FGFX_COST_POLICY_REASON_COST_TARGET_SWITCH:
      return "cost_target_switch";
    case FGFX_COST_POLICY_REASON_COST_RESOURCE_BIND:
      return "cost_resource_bind";
    case FGFX_COST_POLICY_REASON_COST_STATE_CHANGE:
      return "cost_state_change";
    case FGFX_COST_POLICY_REASON_COST_BARRIER_CACHE_OWNERSHIP:
      return "cost_barrier_cache_ownership";
    case FGFX_COST_POLICY_REASON_COST_FALLBACK_ALLOCATION:
      return "cost_fallback_allocation";
    case FGFX_COST_POLICY_REASON_COST_FALLBACK_COMPOSITE:
      return "cost_fallback_composite";
    case FGFX_COST_POLICY_REASON_COST_COMMAND_CAPACITY:
      return "cost_command_capacity";
    case FGFX_COST_POLICY_REASON_READINESS_OVERFLOW:
      return "readiness_overflow";
    case FGFX_COST_POLICY_REASON_RESOURCE_REQUIREMENT_OVERFLOW:
      return "resource_requirement_overflow";
    case FGFX_COST_POLICY_REASON_CHAIN_OVERFLOW: return "chain_overflow";
    case FGFX_COST_POLICY_REASON_SOURCE_PLAN_OVERFLOW:
      return "source_plan_overflow";
    default:
      return "unknown";
    }
}

static void fgfx_scene_json_cost_policy(
                              FILE *fp,
                              const fgfx_scene_cost_policy_diag_t *policy)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"decision_count\":%u,"
          "\"accepted_count\":%u,\"blocked_count\":%u,"
          "\"role_excluded_count\":%u,\"not_native_count\":%u,"
          "\"not_submit_candidate_count\":%u,"
          "\"missing_upload_handle_count\":%u,"
          "\"barrier_required_count\":%u,"
          "\"readback_risk_count\":%u,"
          "\"fallback_bridge_required_count\":%u,"
          "\"cost_submit_count\":%u,"
          "\"cost_context_restart_count\":%u,"
          "\"cost_target_switch_count\":%u,"
          "\"cost_resource_bind_count\":%u,"
          "\"cost_state_change_count\":%u,"
          "\"cost_barrier_cache_ownership_count\":%u,"
          "\"cost_fallback_allocation_count\":%u,"
          "\"cost_fallback_composite_count\":%u,"
          "\"cost_command_capacity_count\":%u,"
          "\"readiness_overflow_count\":%u,"
          "\"resource_requirement_overflow_count\":%u,"
          "\"chain_overflow_count\":%u,"
          "\"source_plan_overflow_count\":%u,"
          "\"decision_overflow\":%s,"
          "\"readiness_overflow\":%s,"
          "\"requirement_overflow\":%s,"
          "\"chain_overflow\":%s,\"source_plan_overflow\":%s,"
          "\"decisions\":[",
          policy->graph ? "true" : "false",
          (uint32_t)policy->decision_count,
          policy->accepted_count,
          policy->blocked_count,
          policy->role_excluded_count,
          policy->not_native_count,
          policy->not_submit_candidate_count,
          policy->missing_upload_handle_count,
          policy->barrier_required_count,
          policy->readback_risk_count,
          policy->fallback_bridge_required_count,
          policy->cost_submit_count,
          policy->cost_context_restart_count,
          policy->cost_target_switch_count,
          policy->cost_resource_bind_count,
          policy->cost_state_change_count,
          policy->cost_barrier_cache_ownership_count,
          policy->cost_fallback_allocation_count,
          policy->cost_fallback_composite_count,
          policy->cost_command_capacity_count,
          policy->readiness_overflow_count,
          policy->resource_requirement_overflow_count,
          policy->chain_overflow_count,
          policy->source_plan_overflow_count,
          policy->decision_overflow ? "true" : "false",
          policy->readiness_overflow ? "true" : "false",
          policy->requirement_overflow ? "true" : "false",
          policy->chain_overflow ? "true" : "false",
          policy->source_plan_overflow ? "true" : "false");
  for (i = 0; i < policy->decision_count; i++)
    {
      const fgfx_cost_policy_decision_t *decision =
        &policy->decisions[i];
      fprintf(fp,
              "%s{\"chain_index\":%u,\"graph_pass_index\":%u,"
              "\"original_submit_candidate\":%s,"
              "\"accepted\":%s,"
              "\"primary_reason\":%u,"
              "\"primary_reason_name\":\"%s\","
              "\"reason_mask\":%u,"
              "\"needs_upload_handle\":%s,"
              "\"needs_barrier\":%s,"
              "\"has_readback_risk\":%s,"
              "\"fallback_bridgeable\":%s,"
              "\"resource_requirement_count\":%u,"
              "\"cost_pressure\":{\"submit\":%u,"
              "\"context_restart\":%u,\"target_switch\":%u,"
              "\"resource_bind\":%u,\"state_change\":%u,"
              "\"barrier_cache_ownership\":%u,"
              "\"fallback_allocation\":%u,"
              "\"fallback_composite\":%u,\"command_capacity\":%u}}",
              i == 0 ? "" : ",",
              decision->chain_index,
              decision->graph_pass_index,
              decision->original_submit_candidate ? "true" : "false",
              decision->accepted ? "true" : "false",
              (uint32_t)decision->primary_reason,
              fgfx_scene_cost_policy_reason_name(
                  (uint32_t)decision->primary_reason),
              decision->reason_mask,
              decision->needs_upload_handle ? "true" : "false",
              decision->needs_barrier ? "true" : "false",
              decision->has_readback_risk ? "true" : "false",
              decision->fallback_bridgeable ? "true" : "false",
              decision->resource_requirement_count,
              decision->cost_pressure.submit,
              decision->cost_pressure.context_restart,
              decision->cost_pressure.target_switch,
              decision->cost_pressure.resource_bind,
              decision->cost_pressure.state_change,
              decision->cost_pressure.barrier_cache_ownership,
              decision->cost_pressure.fallback_allocation,
              decision->cost_pressure.fallback_composite,
              decision->cost_pressure.command_capacity);
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_dry_run_status_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_DRY_RUN_ENCODE_SKIPPED: return "skipped";
    case FGFX_DRY_RUN_ENCODE_ENCODED: return "encoded";
    case FGFX_DRY_RUN_ENCODE_BLOCKED: return "blocked";
    default:
      return "unknown";
    }
}

static const char *fgfx_scene_dry_run_blocker_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_DRY_RUN_ENCODE_BLOCKER_NONE: return "none";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_ROLE_EXCLUDED:
      return "role_excluded";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_NOT_NATIVE: return "not_native";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_COST_POLICY_BLOCKED:
      return "cost_policy_blocked";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_MISSING_UPLOAD_HANDLE:
      return "missing_upload_handle";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_BARRIER_REQUIRED:
      return "barrier_required";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_READBACK_RISK:
      return "readback_risk";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_FALLBACK_BRIDGE_REQUIRED:
      return "fallback_bridge_required";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_CAPABILITY_BLOCKER:
      return "capability_blocker";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_RESOURCE_REQUIREMENT_BLOCKER:
      return "resource_requirement_blocker";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_COMMAND_LIST_UNAVAILABLE:
      return "command_list_unavailable";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_COMMAND_CAPACITY:
      return "command_capacity";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_STATE_NOT_ENCODABLE:
      return "state_not_encodable";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_UNSUPPORTED_OP:
      return "unsupported_op";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_VALIDATION_FAILED:
      return "validation_failed";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_SOURCE_OVERFLOW:
      return "source_overflow";
    case FGFX_DRY_RUN_ENCODE_BLOCKER_REPORT_OVERFLOW:
      return "report_overflow";
    default:
      return "unknown";
    }
}

static void fgfx_scene_json_dry_run_encode(
                              FILE *fp,
                              const fgfx_scene_dry_run_encode_diag_t *dry_run)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"item_count\":%u,"
          "\"encoded_count\":%u,\"blocked_count\":%u,"
          "\"skipped_count\":%u,\"role_excluded_count\":%u,"
          "\"not_native_count\":%u,"
          "\"cost_policy_blocked_count\":%u,"
          "\"missing_upload_handle_count\":%u,"
          "\"barrier_required_count\":%u,"
          "\"readback_risk_count\":%u,"
          "\"fallback_bridge_required_count\":%u,"
          "\"capability_blocker_count\":%u,"
          "\"resource_requirement_blocker_count\":%u,"
          "\"command_list_unavailable_count\":%u,"
          "\"command_capacity_count\":%u,"
          "\"state_not_encodable_count\":%u,"
          "\"unsupported_op_count\":%u,"
          "\"validation_failed_count\":%u,"
          "\"source_overflow_count\":%u,"
          "\"report_overflow_count\":%u,"
          "\"estimated_command_count\":%u,"
          "\"estimated_command_bytes\":%u,"
          "\"item_overflow\":%s,"
          "\"readiness_overflow\":%s,"
          "\"requirement_overflow\":%s,"
          "\"capability_rule_overflow\":%s,"
          "\"cost_policy_overflow\":%s,"
          "\"chain_overflow\":%s,\"source_plan_overflow\":%s,"
          "\"items\":[",
          dry_run->graph ? "true" : "false",
          (uint32_t)dry_run->item_count,
          dry_run->encoded_count,
          dry_run->blocked_count,
          dry_run->skipped_count,
          dry_run->role_excluded_count,
          dry_run->not_native_count,
          dry_run->cost_policy_blocked_count,
          dry_run->missing_upload_handle_count,
          dry_run->barrier_required_count,
          dry_run->readback_risk_count,
          dry_run->fallback_bridge_required_count,
          dry_run->capability_blocker_count,
          dry_run->resource_requirement_blocker_count,
          dry_run->command_list_unavailable_count,
          dry_run->command_capacity_count,
          dry_run->state_not_encodable_count,
          dry_run->unsupported_op_count,
          dry_run->validation_failed_count,
          dry_run->source_overflow_count,
          dry_run->report_overflow_count,
          dry_run->estimated_command_count,
          dry_run->estimated_command_bytes,
          dry_run->item_overflow ? "true" : "false",
          dry_run->readiness_overflow ? "true" : "false",
          dry_run->requirement_overflow ? "true" : "false",
          dry_run->capability_rule_overflow ? "true" : "false",
          dry_run->cost_policy_overflow ? "true" : "false",
          dry_run->chain_overflow ? "true" : "false",
          dry_run->source_plan_overflow ? "true" : "false");
  for (i = 0; i < dry_run->item_count; i++)
    {
      const fgfx_dry_run_encode_item_t *item = &dry_run->items[i];
      fprintf(fp,
              "%s{\"chain_index\":%u,\"graph_pass_index\":%u,"
              "\"first_pass\":%u,\"pass_count\":%u,"
              "\"first_op\":%u,\"op_count\":%u,"
              "\"status\":%u,\"status_name\":\"%s\","
              "\"primary_blocker\":%u,"
              "\"primary_blocker_name\":\"%s\","
              "\"blocker_mask\":%u,"
              "\"cost_policy_accepted\":%s,"
              "\"cost_policy_reason_mask\":%u,"
              "\"capability_blocker_mask\":%u,"
              "\"resource_requirement_count\":%u,"
              "\"estimated_command_count\":%u,"
              "\"estimated_command_bytes\":%u,"
              "\"cost_pressure\":{\"submit\":%u,"
              "\"context_restart\":%u,\"target_switch\":%u,"
              "\"resource_bind\":%u,\"state_change\":%u,"
              "\"barrier_cache_ownership\":%u,"
              "\"fallback_allocation\":%u,"
              "\"fallback_composite\":%u,\"command_capacity\":%u}}",
              i == 0 ? "" : ",",
              item->chain_index,
              item->graph_pass_index,
              item->first_pass,
              item->pass_count,
              item->first_op,
              item->op_count,
              (uint32_t)item->status,
              fgfx_scene_dry_run_status_name((uint32_t)item->status),
              (uint32_t)item->primary_blocker,
              fgfx_scene_dry_run_blocker_name(
                  (uint32_t)item->primary_blocker),
              item->blocker_mask,
              item->cost_policy_accepted ? "true" : "false",
              item->cost_policy_reason_mask,
              item->capability_blocker_mask,
              item->resource_requirement_count,
              item->estimated_command_count,
              item->estimated_command_bytes,
              item->cost_pressure.submit,
              item->cost_pressure.context_restart,
              item->cost_pressure.target_switch,
              item->cost_pressure.resource_bind,
              item->cost_pressure.state_change,
              item->cost_pressure.barrier_cache_ownership,
              item->cost_pressure.fallback_allocation,
              item->cost_pressure.fallback_composite,
              item->cost_pressure.command_capacity);
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_abstract_packet_kind_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_ABSTRACT_COMMAND_PACKET_BIND_TARGET: return "bind_target";
    case FGFX_ABSTRACT_COMMAND_PACKET_BIND_RESOURCE: return "bind_resource";
    case FGFX_ABSTRACT_COMMAND_PACKET_BARRIER: return "barrier";
    case FGFX_ABSTRACT_COMMAND_PACKET_COMMAND: return "command";
    case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_SURFACE:
      return "fallback_surface";
    case FGFX_ABSTRACT_COMMAND_PACKET_FALLBACK_COMPOSITE:
      return "fallback_composite";
    case FGFX_ABSTRACT_COMMAND_PACKET_READBACK_BLOCKER:
      return "readback_blocker";
    default: return "unknown";
    }
}

static const char *fgfx_scene_abstract_list_status_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_ABSTRACT_COMMAND_LIST_READY: return "ready";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKED: return "blocked";
    case FGFX_ABSTRACT_COMMAND_LIST_SKIPPED: return "skipped";
    default: return "unknown";
    }
}

static const char *fgfx_scene_abstract_list_blocker_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_NONE: return "none";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_ROLE_EXCLUDED:
      return "role_excluded";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_DRY_RUN_NOT_ENCODED:
      return "dry_run_not_encoded";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_MISSING_UPLOAD_HANDLE:
      return "missing_upload_handle";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_BARRIER_REQUIRED:
      return "barrier_required";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_READBACK_RISK:
      return "readback_risk";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_FALLBACK_BRIDGE_REQUIRED:
      return "fallback_bridge_required";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_CAPABILITY_BLOCKER:
      return "capability_blocker";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_RESOURCE_CONTRACT_BLOCKER:
      return "resource_contract_blocker";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_COMMAND_LIST_UNAVAILABLE:
      return "command_list_unavailable";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_COMMAND_CAPACITY:
      return "command_capacity";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_SOURCE_OVERFLOW:
      return "source_overflow";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_LIST_CAPACITY_OVERFLOW:
      return "list_capacity_overflow";
    case FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_PACKET_CAPACITY_OVERFLOW:
      return "packet_capacity_overflow";
    default: return "unknown";
    }
}

static void fgfx_scene_json_abstract_list_blockers(FILE *fp, uint32_t mask)
{
  uint32_t blocker;
  bool first = true;

  fprintf(fp, "[");
  for (blocker = 1u;
       blocker <= FGFX_ABSTRACT_COMMAND_LIST_BLOCKER_PACKET_CAPACITY_OVERFLOW;
       blocker++)
    {
      if ((mask & (1u << blocker)) != 0u)
        {
          fprintf(fp, "%s\"%s\"", first ? "" : ",",
                  fgfx_scene_abstract_list_blocker_name(blocker));
          first = false;
        }
    }
  fprintf(fp, "]");
}

static void fgfx_scene_json_abstract_command_lists(
                              FILE *fp,
                              const fgfx_scene_abstract_command_list_diag_t
                                *abstract_lists)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"list_count\":%u,"
          "\"packet_count\":%u,"
          "\"ready_count\":%u,\"blocked_count\":%u,"
          "\"skipped_count\":%u,"
          "\"ready_for_future_submit_count\":%u,"
          "\"bind_target_count\":%u,"
          "\"bind_resource_count\":%u,"
          "\"barrier_count\":%u,"
          "\"command_count\":%u,"
          "\"fallback_surface_count\":%u,"
          "\"fallback_composite_count\":%u,"
          "\"readback_blocker_count\":%u,"
          "\"estimated_packet_count\":%u,"
          "\"estimated_packet_bytes\":%u,"
          "\"role_excluded_count\":%u,"
          "\"dry_run_not_encoded_count\":%u,"
          "\"missing_upload_handle_count\":%u,"
          "\"barrier_required_count\":%u,"
          "\"readback_risk_count\":%u,"
          "\"fallback_bridge_required_count\":%u,"
          "\"capability_blocker_count\":%u,"
          "\"resource_contract_blocker_count\":%u,"
          "\"command_list_unavailable_count\":%u,"
          "\"command_capacity_count\":%u,"
          "\"source_overflow_count\":%u,"
          "\"list_capacity_overflow_count\":%u,"
          "\"packet_capacity_overflow_count\":%u,"
          "\"list_overflow\":%s,"
          "\"packet_overflow\":%s,"
          "\"contract_overflow\":%s,"
          "\"dry_run_overflow\":%s,"
          "\"chain_overflow\":%s,"
          "\"source_plan_overflow\":%s,"
          "\"lists\":[",
          abstract_lists->graph ? "true" : "false",
          (uint32_t)abstract_lists->list_count,
          (uint32_t)abstract_lists->packet_count,
          abstract_lists->ready_count,
          abstract_lists->blocked_count,
          abstract_lists->skipped_count,
          abstract_lists->ready_for_future_submit_count,
          abstract_lists->bind_target_count,
          abstract_lists->bind_resource_count,
          abstract_lists->barrier_count,
          abstract_lists->command_count,
          abstract_lists->fallback_surface_count,
          abstract_lists->fallback_composite_count,
          abstract_lists->readback_blocker_count,
          abstract_lists->estimated_packet_count,
          abstract_lists->estimated_packet_bytes,
          abstract_lists->role_excluded_count,
          abstract_lists->dry_run_not_encoded_count,
          abstract_lists->missing_upload_handle_count,
          abstract_lists->barrier_required_count,
          abstract_lists->readback_risk_count,
          abstract_lists->fallback_bridge_required_count,
          abstract_lists->capability_blocker_count,
          abstract_lists->resource_contract_blocker_count,
          abstract_lists->command_list_unavailable_count,
          abstract_lists->command_capacity_count,
          abstract_lists->source_overflow_count,
          abstract_lists->list_capacity_overflow_count,
          abstract_lists->packet_capacity_overflow_count,
          abstract_lists->list_overflow ? "true" : "false",
          abstract_lists->packet_overflow ? "true" : "false",
          abstract_lists->contract_overflow ? "true" : "false",
          abstract_lists->dry_run_overflow ? "true" : "false",
          abstract_lists->chain_overflow ? "true" : "false",
          abstract_lists->source_plan_overflow ? "true" : "false");
  for (i = 0; i < abstract_lists->list_count; i++)
    {
      const fgfx_abstract_command_list_t *list =
        &abstract_lists->lists[i];
      fprintf(fp,
              "%s{\"island_index\":%u,\"graph_pass_index\":%u,"
              "\"first_chain\":%u,\"chain_count\":%u,"
              "\"first_pass\":%u,\"pass_count\":%u,"
              "\"first_op\":%u,\"op_count\":%u,"
              "\"first_packet\":%u,\"packet_count\":%u,"
              "\"status\":%u,\"status_name\":\"%s\","
              "\"primary_blocker\":%u,"
              "\"primary_blocker_name\":\"%s\","
              "\"blocker_mask\":%u,\"blockers\":",
              i == 0 ? "" : ",",
              list->island_index,
              list->graph_pass_index,
              list->first_chain,
              list->chain_count,
              list->first_pass,
              list->pass_count,
              list->first_op,
              list->op_count,
              list->first_packet,
              list->packet_count,
              (uint32_t)list->status,
              fgfx_scene_abstract_list_status_name((uint32_t)list->status),
              (uint32_t)list->primary_blocker,
              fgfx_scene_abstract_list_blocker_name(
                  (uint32_t)list->primary_blocker),
              list->blocker_mask);
      fgfx_scene_json_abstract_list_blockers(fp, list->blocker_mask);
      fprintf(fp,
              ",\"ready_for_future_submit\":%s,"
              "\"bind_target_count\":%u,"
              "\"bind_resource_count\":%u,"
              "\"barrier_count\":%u,"
              "\"command_count\":%u,"
              "\"fallback_surface_count\":%u,"
              "\"fallback_composite_count\":%u,"
              "\"readback_blocker_count\":%u,"
              "\"estimated_packet_count\":%u,"
              "\"estimated_packet_bytes\":%u}",
              list->ready_for_future_submit ? "true" : "false",
              list->bind_target_count,
              list->bind_resource_count,
              list->barrier_count,
              list->command_count,
              list->fallback_surface_count,
              list->fallback_composite_count,
              list->readback_blocker_count,
              list->estimated_packet_count,
              list->estimated_packet_bytes);
    }
  fprintf(fp, "],\"packets\":[");
  for (i = 0; i < abstract_lists->packet_count; i++)
    {
      const fgfx_abstract_command_packet_t *packet =
        &abstract_lists->packets[i];
      fprintf(fp,
              "%s{\"list_index\":%u,\"island_index\":%u,"
              "\"chain_index\":%u,\"graph_pass_index\":%u,"
              "\"pass_index\":%u,\"op_index\":%u,"
              "\"command_kind\":%u,"
              "\"source_requirement_index\":%u,"
              "\"kind\":%u,\"kind_name\":\"%s\","
              "\"resource_id\":%llu,\"generation\":%llu,"
              "\"anonymous\":%s,\"desired_access\":%u,"
              "\"completed_access\":%u}",
              i == 0 ? "" : ",",
              packet->list_index,
              packet->island_index,
              packet->chain_index,
              packet->graph_pass_index,
              packet->pass_index,
              packet->op_index,
              packet->command_kind,
              packet->source_requirement_index,
              (uint32_t)packet->kind,
              fgfx_scene_abstract_packet_kind_name((uint32_t)packet->kind),
              (unsigned long long)packet->resource_id,
              (unsigned long long)packet->generation,
              packet->anonymous ? "true" : "false",
              packet->desired_access,
              packet->completed_access);
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_command_list_split_status_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_COMMAND_LIST_SPLIT_READY: return "ready";
    case FGFX_COMMAND_LIST_SPLIT_BLOCKED: return "blocked";
    case FGFX_COMMAND_LIST_SPLIT_SKIPPED: return "skipped";
    default: return "unknown";
    }
}

static const char *fgfx_scene_command_list_split_reason_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_COMMAND_LIST_SPLIT_REASON_NONE: return "none";
    case FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_BLOCKED:
      return "source_blocked";
    case FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_SKIPPED:
      return "source_skipped";
    case FGFX_COMMAND_LIST_SPLIT_REASON_PACKET_CAPACITY:
      return "packet_capacity";
    case FGFX_COMMAND_LIST_SPLIT_REASON_COMMAND_CAPACITY:
      return "command_capacity";
    case FGFX_COMMAND_LIST_SPLIT_REASON_BARRIER_CAPACITY:
      return "barrier_capacity";
    case FGFX_COMMAND_LIST_SPLIT_REASON_BIND_CAPACITY:
      return "bind_capacity";
    case FGFX_COMMAND_LIST_SPLIT_REASON_FALLBACK_BRIDGE_CAPACITY:
      return "fallback_bridge_capacity";
    case FGFX_COMMAND_LIST_SPLIT_REASON_BYTE_CAPACITY:
      return "byte_capacity";
    case FGFX_COMMAND_LIST_SPLIT_REASON_INVALID_POLICY:
      return "invalid_policy";
    case FGFX_COMMAND_LIST_SPLIT_REASON_SOURCE_OVERFLOW:
      return "source_overflow";
    case FGFX_COMMAND_LIST_SPLIT_REASON_SEGMENT_CAPACITY_OVERFLOW:
      return "segment_capacity_overflow";
    default: return "unknown";
    }
}

static const char *fgfx_scene_command_list_split_blocker_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_COMMAND_LIST_SPLIT_BLOCKER_NONE: return "none";
    case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_BLOCKED:
      return "source_blocked";
    case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_SKIPPED:
      return "source_skipped";
    case FGFX_COMMAND_LIST_SPLIT_BLOCKER_INVALID_POLICY:
      return "invalid_policy";
    case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_OVERFLOW:
      return "source_overflow";
    case FGFX_COMMAND_LIST_SPLIT_BLOCKER_SEGMENT_CAPACITY_OVERFLOW:
      return "segment_capacity_overflow";
    default: return "unknown";
    }
}

static void fgfx_scene_json_command_list_split_blockers(FILE *fp,
                                                        uint32_t mask)
{
  uint32_t blocker;
  bool first = true;

  fprintf(fp, "[");
  for (blocker = FGFX_COMMAND_LIST_SPLIT_BLOCKER_SOURCE_BLOCKED;
       blocker <= FGFX_COMMAND_LIST_SPLIT_BLOCKER_SEGMENT_CAPACITY_OVERFLOW;
       blocker++)
    {
      if ((mask & (1u << blocker)) == 0u)
        {
          continue;
        }
      fprintf(fp, "%s\"%s\"", first ? "" : ",",
              fgfx_scene_command_list_split_blocker_name(blocker));
      first = false;
    }
  fprintf(fp, "]");
}

static void fgfx_scene_json_command_list_splits(
                              FILE *fp,
                              const fgfx_scene_command_list_split_diag_t
                                *splits)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"segment_count\":%u,"
          "\"ready_count\":%u,\"blocked_count\":%u,"
          "\"skipped_count\":%u,"
          "\"ready_for_future_submit_count\":%u,"
          "\"split_count\":%u,\"continuation_count\":%u,"
          "\"rebind_target_count\":%u,"
          "\"rebind_resources_count\":%u,"
          "\"bind_target_count\":%u,"
          "\"bind_resource_count\":%u,"
          "\"barrier_count\":%u,"
          "\"command_count\":%u,"
          "\"fallback_surface_count\":%u,"
          "\"fallback_composite_count\":%u,"
          "\"readback_blocker_count\":%u,"
          "\"estimated_packet_count\":%u,"
          "\"estimated_packet_bytes\":%u,"
          "\"source_blocked_count\":%u,"
          "\"source_skipped_count\":%u,"
          "\"packet_capacity_split_count\":%u,"
          "\"command_capacity_split_count\":%u,"
          "\"barrier_capacity_split_count\":%u,"
          "\"bind_capacity_split_count\":%u,"
          "\"fallback_bridge_capacity_split_count\":%u,"
          "\"byte_capacity_split_count\":%u,"
          "\"invalid_policy_count\":%u,"
          "\"source_overflow_count\":%u,"
          "\"segment_capacity_overflow_count\":%u,"
          "\"segment_overflow\":%s,"
          "\"source_list_overflow\":%s,"
          "\"source_packet_overflow\":%s,"
          "\"source_contract_overflow\":%s,"
          "\"source_dry_run_overflow\":%s,"
          "\"source_chain_overflow\":%s,"
          "\"source_plan_overflow\":%s,"
          "\"segments\":[",
          splits->graph ? "true" : "false",
          (uint32_t)splits->segment_count,
          splits->ready_count,
          splits->blocked_count,
          splits->skipped_count,
          splits->ready_for_future_submit_count,
          splits->split_count,
          splits->continuation_count,
          splits->rebind_target_count,
          splits->rebind_resources_count,
          splits->bind_target_count,
          splits->bind_resource_count,
          splits->barrier_count,
          splits->command_count,
          splits->fallback_surface_count,
          splits->fallback_composite_count,
          splits->readback_blocker_count,
          splits->estimated_packet_count,
          splits->estimated_packet_bytes,
          splits->source_blocked_count,
          splits->source_skipped_count,
          splits->packet_capacity_split_count,
          splits->command_capacity_split_count,
          splits->barrier_capacity_split_count,
          splits->bind_capacity_split_count,
          splits->fallback_bridge_capacity_split_count,
          splits->byte_capacity_split_count,
          splits->invalid_policy_count,
          splits->source_overflow_count,
          splits->segment_capacity_overflow_count,
          splits->segment_overflow ? "true" : "false",
          splits->source_list_overflow ? "true" : "false",
          splits->source_packet_overflow ? "true" : "false",
          splits->source_contract_overflow ? "true" : "false",
          splits->source_dry_run_overflow ? "true" : "false",
          splits->source_chain_overflow ? "true" : "false",
          splits->source_plan_overflow ? "true" : "false");
  for (i = 0; i < splits->segment_count; i++)
    {
      const fgfx_command_list_split_segment_t *segment =
        &splits->segments[i];
      fprintf(fp,
              "%s{\"source_list_index\":%u,"
              "\"island_index\":%u,\"graph_pass_index\":%u,"
              "\"first_chain\":%u,\"chain_count\":%u,"
              "\"first_pass\":%u,\"pass_count\":%u,"
              "\"first_op\":%u,\"op_count\":%u,"
              "\"first_packet\":%u,\"packet_count\":%u,"
              "\"status\":%u,\"status_name\":\"%s\","
              "\"split_reason\":%u,"
              "\"split_reason_name\":\"%s\","
              "\"primary_blocker\":%u,"
              "\"primary_blocker_name\":\"%s\","
              "\"blocker_mask\":%u,\"blockers\":",
              i == 0 ? "" : ",",
              segment->source_list_index,
              segment->island_index,
              segment->graph_pass_index,
              segment->first_chain,
              segment->chain_count,
              segment->first_pass,
              segment->pass_count,
              segment->first_op,
              segment->op_count,
              segment->first_packet,
              segment->packet_count,
              (uint32_t)segment->status,
              fgfx_scene_command_list_split_status_name(
                  (uint32_t)segment->status),
              (uint32_t)segment->split_reason,
              fgfx_scene_command_list_split_reason_name(
                  (uint32_t)segment->split_reason),
              (uint32_t)segment->primary_blocker,
              fgfx_scene_command_list_split_blocker_name(
                  (uint32_t)segment->primary_blocker),
              segment->blocker_mask);
      fgfx_scene_json_command_list_split_blockers(fp,
                                                  segment->blocker_mask);
      fprintf(fp,
              ",\"ready_for_future_submit\":%s,"
              "\"continuation_index\":%u,"
              "\"rebind_target_needed\":%s,"
              "\"rebind_resources_needed\":%s,"
              "\"bind_target_count\":%u,"
              "\"bind_resource_count\":%u,"
              "\"barrier_count\":%u,"
              "\"command_count\":%u,"
              "\"fallback_surface_count\":%u,"
              "\"fallback_composite_count\":%u,"
              "\"readback_blocker_count\":%u,"
              "\"estimated_packet_count\":%u,"
              "\"estimated_packet_bytes\":%u}",
              segment->ready_for_future_submit ? "true" : "false",
              segment->continuation_index,
              segment->rebind_target_needed ? "true" : "false",
              segment->rebind_resources_needed ? "true" : "false",
              segment->bind_target_count,
              segment->bind_resource_count,
              segment->barrier_count,
              segment->command_count,
              segment->fallback_surface_count,
              segment->fallback_composite_count,
              segment->readback_blocker_count,
              segment->estimated_packet_count,
              segment->estimated_packet_bytes);
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_encode_adapter_status_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_ENCODE_ADAPTER_ACCEPTED: return "accepted";
    case FGFX_ENCODE_ADAPTER_BLOCKED: return "blocked";
    case FGFX_ENCODE_ADAPTER_SKIPPED: return "skipped";
    default: return "unknown";
    }
}

static const char *fgfx_scene_encode_adapter_blocker_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_ENCODE_ADAPTER_BLOCKER_NONE: return "none";
    case FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_BLOCKED:
      return "source_blocked";
    case FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_SKIPPED:
      return "source_skipped";
    case FGFX_ENCODE_ADAPTER_BLOCKER_MISSING_CALLBACK:
      return "missing_callback";
    case FGFX_ENCODE_ADAPTER_BLOCKER_ADAPTER_REJECTED:
      return "adapter_rejected";
    case FGFX_ENCODE_ADAPTER_BLOCKER_UNSUPPORTED_PACKET:
      return "unsupported_packet";
    case FGFX_ENCODE_ADAPTER_BLOCKER_COMMAND_LIST_UNAVAILABLE:
      return "command_list_unavailable";
    case FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_OVERFLOW:
      return "source_overflow";
    case FGFX_ENCODE_ADAPTER_BLOCKER_REPORT_CAPACITY_OVERFLOW:
      return "report_capacity_overflow";
    default: return "unknown";
    }
}

static void fgfx_scene_json_encode_adapter_blockers(FILE *fp,
                                                    uint32_t mask)
{
  uint32_t blocker;
  bool first = true;

  fprintf(fp, "[");
  for (blocker = FGFX_ENCODE_ADAPTER_BLOCKER_SOURCE_BLOCKED;
       blocker <= FGFX_ENCODE_ADAPTER_BLOCKER_REPORT_CAPACITY_OVERFLOW;
       blocker++)
    {
      if ((mask & (1u << blocker)) == 0u)
        {
          continue;
        }
      fprintf(fp, "%s\"%s\"", first ? "" : ",",
              fgfx_scene_encode_adapter_blocker_name(blocker));
      first = false;
    }
  fprintf(fp, "]");
}

static void fgfx_scene_json_encode_adapter(
                              FILE *fp,
                              const fgfx_scene_encode_adapter_diag_t
                                *adapter)
{
  size_t i;

  if (adapter == NULL)
    {
      fprintf(fp, "null");
      return;
    }

  fprintf(fp,
          "{\"graph\":%s,\"item_count\":%zu,"
          "\"accepted_count\":%u,\"blocked_count\":%u,"
          "\"skipped_count\":%u,"
          "\"ready_for_future_submit_count\":%u,"
          "\"continuation_count\":%u,"
          "\"rebind_target_count\":%u,"
          "\"rebind_resources_count\":%u,"
          "\"bind_target_count\":%u,\"bind_resource_count\":%u,"
          "\"barrier_count\":%u,\"command_count\":%u,"
          "\"fallback_surface_count\":%u,"
          "\"fallback_composite_count\":%u,"
          "\"readback_blocker_count\":%u,"
          "\"estimated_packet_count\":%u,"
          "\"estimated_packet_bytes\":%u,"
          "\"source_blocked_count\":%u,"
          "\"source_skipped_count\":%u,"
          "\"missing_callback_count\":%u,"
          "\"adapter_rejected_count\":%u,"
          "\"unsupported_packet_count\":%u,"
          "\"command_list_unavailable_count\":%u,"
          "\"source_overflow_count\":%u,"
          "\"report_capacity_overflow_count\":%u,"
          "\"report_overflow\":%s,"
          "\"source_list_overflow\":%s,"
          "\"source_packet_overflow\":%s,"
          "\"source_contract_overflow\":%s,"
          "\"source_dry_run_overflow\":%s,"
          "\"source_chain_overflow\":%s,"
          "\"source_plan_overflow\":%s,"
          "\"source_split_overflow\":%s,"
          "\"items\":[",
          adapter->graph ? "true" : "false",
          adapter->item_count,
          adapter->accepted_count,
          adapter->blocked_count,
          adapter->skipped_count,
          adapter->ready_for_future_submit_count,
          adapter->continuation_count,
          adapter->rebind_target_count,
          adapter->rebind_resources_count,
          adapter->bind_target_count,
          adapter->bind_resource_count,
          adapter->barrier_count,
          adapter->command_count,
          adapter->fallback_surface_count,
          adapter->fallback_composite_count,
          adapter->readback_blocker_count,
          adapter->estimated_packet_count,
          adapter->estimated_packet_bytes,
          adapter->source_blocked_count,
          adapter->source_skipped_count,
          adapter->missing_callback_count,
          adapter->adapter_rejected_count,
          adapter->unsupported_packet_count,
          adapter->command_list_unavailable_count,
          adapter->source_overflow_count,
          adapter->report_capacity_overflow_count,
          adapter->report_overflow ? "true" : "false",
          adapter->source_list_overflow ? "true" : "false",
          adapter->source_packet_overflow ? "true" : "false",
          adapter->source_contract_overflow ? "true" : "false",
          adapter->source_dry_run_overflow ? "true" : "false",
          adapter->source_chain_overflow ? "true" : "false",
          adapter->source_plan_overflow ? "true" : "false",
          adapter->source_split_overflow ? "true" : "false");

  for (i = 0; i < adapter->item_count; i++)
    {
      const fgfx_encode_adapter_item_t *item = &adapter->items[i];
      fprintf(fp,
              "%s{\"source_list_index\":%u,\"segment_index\":%u,"
              "\"island_index\":%u,\"graph_pass_index\":%u,"
              "\"first_chain\":%u,\"chain_count\":%u,"
              "\"first_pass\":%u,\"pass_count\":%u,"
              "\"first_op\":%u,\"op_count\":%u,"
              "\"first_packet\":%u,\"packet_count\":%u,"
              "\"status\":%u,\"status_name\":\"%s\","
              "\"primary_blocker\":%u,"
              "\"primary_blocker_name\":\"%s\","
              "\"blocker_mask\":%u,\"blockers\":",
              i == 0 ? "" : ",",
              item->source_list_index,
              item->segment_index,
              item->island_index,
              item->graph_pass_index,
              item->first_chain,
              item->chain_count,
              item->first_pass,
              item->pass_count,
              item->first_op,
              item->op_count,
              item->first_packet,
              item->packet_count,
              (uint32_t)item->status,
              fgfx_scene_encode_adapter_status_name((uint32_t)item->status),
              (uint32_t)item->primary_blocker,
              fgfx_scene_encode_adapter_blocker_name(
                  (uint32_t)item->primary_blocker),
              item->blocker_mask);
      fgfx_scene_json_encode_adapter_blockers(fp, item->blocker_mask);
      fprintf(fp,
              ",\"ready_for_future_submit\":%s,"
              "\"continuation_index\":%u,"
              "\"rebind_target_needed\":%s,"
              "\"rebind_resources_needed\":%s,"
              "\"bind_target_count\":%u,"
              "\"bind_resource_count\":%u,"
              "\"barrier_count\":%u,\"command_count\":%u,"
              "\"fallback_surface_count\":%u,"
              "\"fallback_composite_count\":%u,"
              "\"readback_blocker_count\":%u,"
              "\"estimated_packet_count\":%u,"
              "\"estimated_packet_bytes\":%u}",
              item->ready_for_future_submit ? "true" : "false",
              item->continuation_index,
              item->rebind_target_needed ? "true" : "false",
              item->rebind_resources_needed ? "true" : "false",
              item->bind_target_count,
              item->bind_resource_count,
              item->barrier_count,
              item->command_count,
              item->fallback_surface_count,
              item->fallback_composite_count,
              item->readback_blocker_count,
              item->estimated_packet_count,
              item->estimated_packet_bytes);
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_fallback_cache_hint_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_FALLBACK_CACHE_NONE: return "none";
    case FGFX_FALLBACK_CACHE_STATIC_COMMAND: return "static_command";
    case FGFX_FALLBACK_CACHE_EXTERNAL_RESOURCE_DEPENDENT:
      return "external_resource_dependent";
    default: return "unknown";
    }
}

static const char *fgfx_scene_fallback_placement_kind_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_FALLBACK_PLACEMENT_NONE: return "none";
    case FGFX_FALLBACK_PLACEMENT_ORDERED_DIRECT:
      return "ordered_direct";
    case FGFX_FALLBACK_PLACEMENT_INDEPENDENT_PRERENDER:
      return "independent_prerender";
    case FGFX_FALLBACK_PLACEMENT_BRIDGED_PRERENDER:
      return "bridged_prerender";
    case FGFX_FALLBACK_PLACEMENT_CACHE_REUSE_CANDIDATE:
      return "cache_reuse_candidate";
    case FGFX_FALLBACK_PLACEMENT_BLOCKED:
      return "blocked";
    default: return "unknown";
    }
}

static const char *fgfx_scene_fallback_placement_blocker_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_NONE: return "none";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_ROLE_EXCLUDED:
      return "role_excluded";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_NOT_SOFTWARE_FALLBACK:
      return "not_software_fallback";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_ORDERED_DEPENDENCY:
      return "ordered_dependency";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_READBACK_REQUIRED:
      return "readback_required";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_MISSING_FALLBACK_SURFACE:
      return "missing_fallback_surface";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_MISSING_SYNTHETIC_COMPOSITE:
      return "missing_synthetic_composite";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_BRIDGE_TARGET_MISMATCH:
      return "bridge_target_mismatch";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_WORKSPACE_CAPACITY:
      return "workspace_capacity";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_BARRIER_REQUIRED:
      return "barrier_required";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_RESOURCE_CONTRACT_BLOCKER:
      return "resource_contract_blocker";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_ABSTRACT_LIST_NOT_READY:
      return "abstract_list_not_ready";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_SOURCE_PLAN_OVERFLOW:
      return "source_plan_overflow";
    case FGFX_FALLBACK_PLACEMENT_BLOCKER_PLACEMENT_CAPACITY_OVERFLOW:
      return "placement_capacity_overflow";
    default: return "unknown";
    }
}

static void fgfx_scene_json_fallback_placement_blockers(FILE *fp,
                                                        uint32_t mask)
{
  uint32_t blocker;
  bool first = true;

  fprintf(fp, "[");
  for (blocker = 1u;
       blocker <= FGFX_FALLBACK_PLACEMENT_BLOCKER_PLACEMENT_CAPACITY_OVERFLOW;
       blocker++)
    {
      if ((mask & (1u << blocker)) != 0u)
        {
          fprintf(fp, "%s\"%s\"", first ? "" : ",",
                  fgfx_scene_fallback_placement_blocker_name(blocker));
          first = false;
        }
    }
  fprintf(fp, "]");
}

static void fgfx_scene_json_fallback_placement(
                              FILE *fp,
                              const fgfx_scene_fallback_placement_diag_t
                                *placements)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"placement_count\":%u,"
          "\"non_fallback_chain_count\":%u,"
          "\"ordered_direct_count\":%u,"
          "\"independent_prerender_count\":%u,"
          "\"bridged_prerender_count\":%u,"
          "\"cache_reuse_candidate_count\":%u,"
          "\"blocked_count\":%u,"
          "\"bridgeable_count\":%u,"
          "\"pre_renderable_count\":%u,"
          "\"cacheable_count\":%u,"
          "\"preserves_island_count\":%u,"
          "\"estimated_temporary_bytes\":%u,"
          "\"synthetic_composite_count\":%u,"
          "\"role_excluded_count\":%u,"
          "\"not_software_fallback_count\":%u,"
          "\"ordered_dependency_count\":%u,"
          "\"readback_required_count\":%u,"
          "\"missing_fallback_surface_count\":%u,"
          "\"missing_synthetic_composite_count\":%u,"
          "\"bridge_target_mismatch_count\":%u,"
          "\"workspace_capacity_count\":%u,"
          "\"barrier_required_count\":%u,"
          "\"resource_contract_blocker_count\":%u,"
          "\"abstract_list_not_ready_count\":%u,"
          "\"source_plan_overflow_count\":%u,"
          "\"placement_capacity_overflow_count\":%u,"
          "\"placement_overflow\":%s,"
          "\"source_plan_overflow\":%s,"
          "\"chain_overflow\":%s,"
          "\"island_overflow\":%s,"
          "\"requirement_overflow\":%s,"
          "\"contract_overflow\":%s,"
          "\"abstract_list_overflow\":%s,"
          "\"placements\":[",
          placements->graph ? "true" : "false",
          (uint32_t)placements->placement_count,
          placements->non_fallback_chain_count,
          placements->ordered_direct_count,
          placements->independent_prerender_count,
          placements->bridged_prerender_count,
          placements->cache_reuse_candidate_count,
          placements->blocked_count,
          placements->bridgeable_count,
          placements->pre_renderable_count,
          placements->cacheable_count,
          placements->preserves_island_count,
          placements->estimated_temporary_bytes,
          placements->synthetic_composite_count,
          placements->role_excluded_count,
          placements->not_software_fallback_count,
          placements->ordered_dependency_count,
          placements->readback_required_count,
          placements->missing_fallback_surface_count,
          placements->missing_synthetic_composite_count,
          placements->bridge_target_mismatch_count,
          placements->workspace_capacity_count,
          placements->barrier_required_count,
          placements->resource_contract_blocker_count,
          placements->abstract_list_not_ready_count,
          placements->source_plan_overflow_count,
          placements->placement_capacity_overflow_count,
          placements->placement_overflow ? "true" : "false",
          placements->source_plan_overflow ? "true" : "false",
          placements->chain_overflow ? "true" : "false",
          placements->island_overflow ? "true" : "false",
          placements->requirement_overflow ? "true" : "false",
          placements->contract_overflow ? "true" : "false",
          placements->abstract_list_overflow ? "true" : "false");
  for (i = 0; i < placements->placement_count; i++)
    {
      const fgfx_fallback_placement_t *placement =
        &placements->placements[i];
      fprintf(fp,
              "%s{\"chain_index\":%u,\"island_index\":%u,"
              "\"graph_pass_index\":%u,"
              "\"first_pass\":%u,\"pass_count\":%u,"
              "\"first_op\":%u,\"op_count\":%u,"
              "\"fallback\":%u,\"fallback_name\":\"%s\","
              "\"fallback_surface_index\":%u,"
              "\"synthetic_composite_index\":%u,"
              "\"cache_hint\":%u,\"cache_hint_name\":\"%s\","
              "\"cache_key_stable\":%s,"
              "\"bridgeable\":%s,\"pre_renderable\":%s,"
              "\"cacheable\":%s,\"preserves_island\":%s,"
              "\"estimated_temporary_bytes\":%u,"
              "\"synthetic_composite_count\":%u,"
              "\"kind\":%u,\"kind_name\":\"%s\","
              "\"primary_blocker\":%u,"
              "\"primary_blocker_name\":\"%s\","
              "\"blocker_mask\":%u,\"blockers\":",
              i == 0 ? "" : ",",
              placement->chain_index,
              placement->island_index,
              placement->graph_pass_index,
              placement->first_pass,
              placement->pass_count,
              placement->first_op,
              placement->op_count,
              (uint32_t)placement->fallback,
              fgfx_scene_fallback_name((uint32_t)placement->fallback),
              placement->fallback_surface_index,
              placement->synthetic_composite_index,
              (uint32_t)placement->cache_hint,
              fgfx_scene_fallback_cache_hint_name(
                  (uint32_t)placement->cache_hint),
              placement->cache_key_stable ? "true" : "false",
              placement->bridgeable ? "true" : "false",
              placement->pre_renderable ? "true" : "false",
              placement->cacheable ? "true" : "false",
              placement->preserves_island ? "true" : "false",
              placement->estimated_temporary_bytes,
              placement->synthetic_composite_count,
              (uint32_t)placement->kind,
              fgfx_scene_fallback_placement_kind_name(
                  (uint32_t)placement->kind),
              (uint32_t)placement->primary_blocker,
              fgfx_scene_fallback_placement_blocker_name(
                  (uint32_t)placement->primary_blocker),
              placement->blocker_mask);
      fgfx_scene_json_fallback_placement_blockers(fp,
                                                  placement->blocker_mask);
      fprintf(fp, "}");
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_fallback_workspace_budget_status_name(
                                      uint32_t value)
{
  switch (value)
    {
    case FGFX_FALLBACK_WORKSPACE_BUDGET_SKIPPED: return "skipped";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_FIT: return "fit";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKED: return "blocked";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_OVER_BUDGET:
      return "over_budget";
    default: return "unknown";
    }
}

static const char *fgfx_scene_fallback_workspace_budget_blocker_name(
                                      uint32_t value)
{
  switch (value)
    {
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_NONE: return "none";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_ORDERED_DIRECT:
      return "ordered_direct";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_NOT_WORKSPACE_CANDIDATE:
      return "not_workspace_candidate";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_PLACEMENT_BLOCKED:
      return "placement_blocked";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_TEMPORARY_BYTES:
      return "temporary_bytes";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_SYNTHETIC_COMPOSITES:
      return "synthetic_composites";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_SOURCE_PLACEMENT_OVERFLOW:
      return "source_placement_overflow";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_SOURCE_PLAN_OVERFLOW:
      return "source_plan_overflow";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_CHAIN_OVERFLOW:
      return "chain_overflow";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_ISLAND_OVERFLOW:
      return "island_overflow";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_REQUIREMENT_OVERFLOW:
      return "requirement_overflow";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_CONTRACT_OVERFLOW:
      return "contract_overflow";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_ABSTRACT_LIST_OVERFLOW:
      return "abstract_list_overflow";
    case FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_REPORT_CAPACITY_OVERFLOW:
      return "report_capacity_overflow";
    default: return "unknown";
    }
}

static void fgfx_scene_json_fallback_workspace_budget_blockers(
                                      FILE *fp,
                                      uint32_t mask)
{
  uint32_t blocker;
  bool first = true;

  fprintf(fp, "[");
  for (blocker = 1u;
       blocker <=
       FGFX_FALLBACK_WORKSPACE_BUDGET_BLOCKER_REPORT_CAPACITY_OVERFLOW;
       blocker++)
    {
      if ((mask & (1u << blocker)) != 0u)
        {
          fprintf(fp, "%s\"%s\"", first ? "" : ",",
                  fgfx_scene_fallback_workspace_budget_blocker_name(
                    blocker));
          first = false;
        }
    }
  fprintf(fp, "]");
}

static void fgfx_scene_json_fallback_workspace_budget(
                              FILE *fp,
                              const fgfx_scene_fallback_workspace_budget_diag_t
                                *budget)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"item_count\":%u,"
          "\"fit_count\":%u,\"blocked_count\":%u,"
          "\"skipped_count\":%u,\"over_budget_count\":%u,"
          "\"bridgeable_count\":%u,\"pre_renderable_count\":%u,"
          "\"cacheable_count\":%u,\"preserves_island_count\":%u,"
          "\"estimated_temporary_bytes\":%u,"
          "\"synthetic_composite_count\":%u,"
          "\"ordered_direct_count\":%u,"
          "\"not_workspace_candidate_count\":%u,"
          "\"placement_blocked_count\":%u,"
          "\"temporary_bytes_over_budget_count\":%u,"
          "\"synthetic_composite_over_budget_count\":%u,"
          "\"source_placement_overflow_count\":%u,"
          "\"source_plan_overflow_count\":%u,"
          "\"chain_overflow_count\":%u,\"island_overflow_count\":%u,"
          "\"requirement_overflow_count\":%u,"
          "\"contract_overflow_count\":%u,"
          "\"abstract_list_overflow_count\":%u,"
          "\"report_capacity_overflow_count\":%u,"
          "\"report_overflow\":%s,"
          "\"source_placement_overflow\":%s,"
          "\"source_plan_overflow\":%s,"
          "\"chain_overflow\":%s,\"island_overflow\":%s,"
          "\"requirement_overflow\":%s,"
          "\"contract_overflow\":%s,"
          "\"abstract_list_overflow\":%s,\"items\":[",
          budget->graph ? "true" : "false",
          (uint32_t)budget->item_count,
          budget->fit_count,
          budget->blocked_count,
          budget->skipped_count,
          budget->over_budget_count,
          budget->bridgeable_count,
          budget->pre_renderable_count,
          budget->cacheable_count,
          budget->preserves_island_count,
          budget->estimated_temporary_bytes,
          budget->synthetic_composite_count,
          budget->ordered_direct_count,
          budget->not_workspace_candidate_count,
          budget->placement_blocked_count,
          budget->temporary_bytes_over_budget_count,
          budget->synthetic_composite_over_budget_count,
          budget->source_placement_overflow_count,
          budget->source_plan_overflow_count,
          budget->chain_overflow_count,
          budget->island_overflow_count,
          budget->requirement_overflow_count,
          budget->contract_overflow_count,
          budget->abstract_list_overflow_count,
          budget->report_capacity_overflow_count,
          budget->report_overflow ? "true" : "false",
          budget->source_placement_overflow ? "true" : "false",
          budget->source_plan_overflow ? "true" : "false",
          budget->chain_overflow ? "true" : "false",
          budget->island_overflow ? "true" : "false",
          budget->requirement_overflow ? "true" : "false",
          budget->contract_overflow ? "true" : "false",
          budget->abstract_list_overflow ? "true" : "false");
  for (i = 0; i < budget->item_count; i++)
    {
      const fgfx_fallback_workspace_budget_item_t *item =
        &budget->items[i];
      fprintf(fp,
              "%s{\"source_placement_index\":%u,"
              "\"chain_index\":%u,\"island_index\":%u,"
              "\"graph_pass_index\":%u,"
              "\"first_pass\":%u,\"pass_count\":%u,"
              "\"first_op\":%u,\"op_count\":%u,"
              "\"fallback\":%u,\"fallback_name\":\"%s\","
              "\"placement_kind\":%u,\"placement_kind_name\":\"%s\","
              "\"placement_primary_blocker\":%u,"
              "\"placement_primary_blocker_name\":\"%s\","
              "\"placement_blocker_mask\":%u,"
              "\"fallback_surface_index\":%u,"
              "\"synthetic_composite_index\":%u,"
              "\"cache_hint\":%u,\"cache_hint_name\":\"%s\","
              "\"cache_key_stable\":%s,"
              "\"bridgeable\":%s,\"pre_renderable\":%s,"
              "\"cacheable\":%s,\"preserves_island\":%s,"
              "\"estimated_temporary_bytes\":%u,"
              "\"synthetic_composite_count\":%u,"
              "\"status\":%u,\"status_name\":\"%s\","
              "\"primary_blocker\":%u,"
              "\"primary_blocker_name\":\"%s\","
              "\"blocker_mask\":%u,\"blockers\":",
              i == 0 ? "" : ",",
              item->source_placement_index,
              item->chain_index,
              item->island_index,
              item->graph_pass_index,
              item->first_pass,
              item->pass_count,
              item->first_op,
              item->op_count,
              (uint32_t)item->fallback,
              fgfx_scene_fallback_name((uint32_t)item->fallback),
              (uint32_t)item->placement_kind,
              fgfx_scene_fallback_placement_kind_name(
                (uint32_t)item->placement_kind),
              (uint32_t)item->placement_primary_blocker,
              fgfx_scene_fallback_placement_blocker_name(
                (uint32_t)item->placement_primary_blocker),
              item->placement_blocker_mask,
              item->fallback_surface_index,
              item->synthetic_composite_index,
              (uint32_t)item->cache_hint,
              fgfx_scene_fallback_cache_hint_name(
                (uint32_t)item->cache_hint),
              item->cache_key_stable ? "true" : "false",
              item->bridgeable ? "true" : "false",
              item->pre_renderable ? "true" : "false",
              item->cacheable ? "true" : "false",
              item->preserves_island ? "true" : "false",
              item->estimated_temporary_bytes,
              item->synthetic_composite_count,
              (uint32_t)item->status,
              fgfx_scene_fallback_workspace_budget_status_name(
                (uint32_t)item->status),
              (uint32_t)item->primary_blocker,
              fgfx_scene_fallback_workspace_budget_blocker_name(
                (uint32_t)item->primary_blocker),
              item->blocker_mask);
      fgfx_scene_json_fallback_workspace_budget_blockers(fp,
                                                         item->blocker_mask);
      fprintf(fp, "}");
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_requirement_kind_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_RESOURCE_REQUIREMENT_GPU_READ_RESOURCE:
      return "gpu_read_resource";
    case FGFX_RESOURCE_REQUIREMENT_GPU_WRITE_TARGET:
      return "gpu_write_target";
    case FGFX_RESOURCE_REQUIREMENT_UPLOAD_HANDLE:
      return "upload_handle";
    case FGFX_RESOURCE_REQUIREMENT_BARRIER:
      return "barrier";
    case FGFX_RESOURCE_REQUIREMENT_FALLBACK_SURFACE:
      return "fallback_surface";
    case FGFX_RESOURCE_REQUIREMENT_SYNTHETIC_COMPOSITE:
      return "synthetic_composite";
    case FGFX_RESOURCE_REQUIREMENT_READBACK_RISK:
      return "readback_risk";
    default:
      return "unknown";
    }
}

static const char *fgfx_scene_outcome_name(uint32_t value);

static const char *fgfx_scene_capability_blocker_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_CAPABILITY_BLOCKER_NONE: return "none";
    case FGFX_CAPABILITY_BLOCKER_PROFILE_DISABLED:
      return "profile_disabled";
    case FGFX_CAPABILITY_BLOCKER_OP_UNSUPPORTED:
      return "op_unsupported";
    case FGFX_CAPABILITY_BLOCKER_SOURCE_FORMAT_UNSUPPORTED:
      return "source_format_unsupported";
    case FGFX_CAPABILITY_BLOCKER_TARGET_FORMAT_UNSUPPORTED:
      return "target_format_unsupported";
    case FGFX_CAPABILITY_BLOCKER_BLEND_MODE_UNSUPPORTED:
      return "blend_mode_unsupported";
    case FGFX_CAPABILITY_BLOCKER_STATE_NOT_ENCODABLE:
      return "state_not_encodable";
    case FGFX_CAPABILITY_BLOCKER_RESOURCE_NOT_ENCODABLE:
      return "resource_not_encodable";
    case FGFX_CAPABILITY_BLOCKER_THREE_D_STATE_UNSUPPORTED:
      return "three_d_state_unsupported";
    case FGFX_CAPABILITY_BLOCKER_MATERIAL_UNSUPPORTED:
      return "material_unsupported";
    case FGFX_CAPABILITY_BLOCKER_VERTEX_LAYOUT_UNSUPPORTED:
      return "vertex_layout_unsupported";
    case FGFX_CAPABILITY_BLOCKER_VALIDATION_FAILED:
      return "validation_failed";
    case FGFX_CAPABILITY_BLOCKER_TEXTURE_FEEDBACK_UNSUPPORTED:
      return "texture_feedback_unsupported";
    case FGFX_CAPABILITY_BLOCKER_COMMAND_LIST_UNAVAILABLE:
      return "command_list_unavailable";
    default:
      return "unknown";
    }
}

static void fgfx_scene_json_capability_rules(
                              FILE *fp,
                              const fgfx_scene_capability_rule_diag_t *rules)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"rule_count\":%u,"
          "\"native_supported_count\":%u,"
          "\"soft_supported_count\":%u,"
          "\"state_command_count\":%u,"
          "\"planned_native_count\":%u,"
          "\"planned_software_count\":%u,"
          "\"planned_unsupported_count\":%u,"
          "\"no_blocker_count\":%u,"
          "\"profile_disabled_count\":%u,"
          "\"op_unsupported_count\":%u,"
          "\"source_format_unsupported_count\":%u,"
          "\"target_format_unsupported_count\":%u,"
          "\"blend_mode_unsupported_count\":%u,"
          "\"state_not_encodable_count\":%u,"
          "\"resource_not_encodable_count\":%u,"
          "\"three_d_state_unsupported_count\":%u,"
          "\"material_unsupported_count\":%u,"
          "\"vertex_layout_unsupported_count\":%u,"
          "\"validation_failed_count\":%u,"
          "\"texture_feedback_unsupported_count\":%u,"
          "\"command_list_unavailable_count\":%u,"
          "\"rule_overflow\":%s,"
          "\"source_pass_overflow\":%s,"
          "\"rules\":[",
          rules->graph ? "true" : "false",
          (uint32_t)rules->rule_count,
          rules->native_supported_count,
          rules->soft_supported_count,
          rules->state_command_count,
          rules->planned_native_count,
          rules->planned_software_count,
          rules->planned_unsupported_count,
          rules->no_blocker_count,
          rules->profile_disabled_count,
          rules->op_unsupported_count,
          rules->source_format_unsupported_count,
          rules->target_format_unsupported_count,
          rules->blend_mode_unsupported_count,
          rules->state_not_encodable_count,
          rules->resource_not_encodable_count,
          rules->three_d_state_unsupported_count,
          rules->material_unsupported_count,
          rules->vertex_layout_unsupported_count,
          rules->validation_failed_count,
          rules->texture_feedback_unsupported_count,
          rules->command_list_unavailable_count,
          rules->rule_overflow ? "true" : "false",
          rules->source_pass_overflow ? "true" : "false");
  for (i = 0; i < rules->rule_count; i++)
    {
      const fgfx_capability_rule_t *rule = &rules->rules[i];
      fprintf(fp,
              "%s{\"graph_pass_index\":%u,\"pass_index\":%u,"
              "\"op_index\":%u,\"command_kind\":%u,"
              "\"planned_outcome\":%u,\"planned_outcome_name\":\"%s\","
              "\"native_supported\":%s,\"soft_supported\":%s,"
              "\"state_command\":%s,\"primary_blocker\":%u,"
              "\"primary_blocker_name\":\"%s\",\"blocker_mask\":%u}",
              i == 0 ? "" : ",",
              rule->graph_pass_index,
              rule->pass_index,
              rule->op_index,
              rule->command_kind,
              (uint32_t)rule->planned_outcome,
              fgfx_scene_outcome_name((uint32_t)rule->planned_outcome),
              rule->native_supported ? "true" : "false",
              rule->soft_supported ? "true" : "false",
              rule->state_command ? "true" : "false",
              (uint32_t)rule->primary_blocker,
              fgfx_scene_capability_blocker_name(
                  (uint32_t)rule->primary_blocker),
              rule->blocker_mask);
    }
  fprintf(fp, "]}");
}

static void fgfx_scene_json_resource_requirements(
                              FILE *fp,
                              const fgfx_scene_resource_requirement_diag_t *requirements)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"item_count\":%u,"
          "\"gpu_read_resource_count\":%u,"
          "\"gpu_write_target_count\":%u,"
          "\"upload_handle_count\":%u,"
          "\"barrier_count\":%u,"
          "\"fallback_surface_count\":%u,"
          "\"synthetic_composite_count\":%u,"
          "\"readback_risk_count\":%u,"
          "\"anonymous_count\":%u,"
          "\"requirement_overflow\":%s,"
          "\"readiness_overflow\":%s,"
          "\"chain_overflow\":%s,"
          "\"source_plan_overflow\":%s,"
          "\"fallback_surface_overflow\":%s,"
          "\"synthetic_composite_overflow\":%s,"
          "\"items\":[",
          requirements->graph ? "true" : "false",
          (uint32_t)requirements->item_count,
          requirements->gpu_read_resource_count,
          requirements->gpu_write_target_count,
          requirements->upload_handle_count,
          requirements->barrier_count,
          requirements->fallback_surface_count,
          requirements->synthetic_composite_count,
          requirements->readback_risk_count,
          requirements->anonymous_count,
          requirements->requirement_overflow ? "true" : "false",
          requirements->readiness_overflow ? "true" : "false",
          requirements->chain_overflow ? "true" : "false",
          requirements->source_plan_overflow ? "true" : "false",
          requirements->fallback_surface_overflow ? "true" : "false",
          requirements->synthetic_composite_overflow ? "true" : "false");
  for (i = 0; i < requirements->item_count; i++)
    {
      const fgfx_resource_requirement_t *item = &requirements->items[i];
      fprintf(fp,
              "%s{\"chain_index\":%u,\"island_index\":%u,"
              "\"graph_pass_index\":%u,\"pass_index\":%u,"
              "\"op_index\":%u,\"command_kind\":%u,"
              "\"kind\":%u,\"kind_name\":\"%s\","
              "\"resource_id\":%llu,\"generation\":%llu,"
              "\"anonymous\":%s,\"desired_access\":%u,"
              "\"completed_access\":%u,\"barrier_count\":%u,"
              "\"fallback_surface_count\":%u,"
              "\"synthetic_composite_count\":%u}",
              i == 0 ? "" : ",",
              item->chain_index,
              item->island_index,
              item->graph_pass_index,
              item->pass_index,
              item->op_index,
              item->command_kind,
              (uint32_t)item->kind,
              fgfx_scene_requirement_kind_name((uint32_t)item->kind),
              (unsigned long long)item->resource_id,
              (unsigned long long)item->generation,
              item->anonymous ? "true" : "false",
              item->desired_access,
              item->completed_access,
              item->barrier_count,
              item->fallback_surface_count,
              item->synthetic_composite_count);
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_island_contract_blocker_name(uint32_t value)
{
  switch (value)
    {
    case 0: return "none";
    case 1: return "missing_upload_handle";
    case 2: return "barrier_required";
    case 3: return "readback_risk";
    case 4: return "missing_fallback_bridge";
    case 5: return "fallback_bridge_overflow";
    case 6: return "requirement_overflow";
    case 7: return "island_overflow";
    case 8: return "chain_overflow";
    case 9: return "source_plan_overflow";
    case 10: return "contract_capacity_overflow";
    case 11: return "requirement_capacity_overflow";
    default: return "unknown";
    }
}

static void fgfx_scene_json_island_contract_blockers(FILE *fp,
                                                     uint32_t mask)
{
  uint32_t blocker;
  bool first = true;

  fprintf(fp, "[");
  for (blocker = 1u; blocker <= 11u; blocker++)
    {
      if ((mask & (1u << blocker)) != 0u)
        {
          fprintf(fp, "%s\"%s\"", first ? "" : ",",
                  fgfx_scene_island_contract_blocker_name(blocker));
          first = false;
        }
    }
  fprintf(fp, "]");
}

static void fgfx_scene_json_island_resource_contracts(
                              FILE *fp,
                              const fgfx_scene_island_resource_contract_diag_t
                                *contracts)
{
  size_t i;

  fprintf(fp,
          "{\"graph\":%s,\"contract_count\":%u,"
          "\"requirement_count\":%u,"
          "\"gpu_read_resource_count\":%u,"
          "\"gpu_write_target_count\":%u,"
          "\"upload_handle_count\":%u,"
          "\"barrier_count\":%u,"
          "\"fallback_surface_count\":%u,"
          "\"synthetic_composite_count\":%u,"
          "\"readback_risk_count\":%u,"
          "\"anonymous_count\":%u,"
          "\"bridge_satisfied_count\":%u,"
          "\"submit_precondition_satisfied_count\":%u,"
          "\"unassigned_requirement_count\":%u,"
          "\"contract_overflow\":%s,"
          "\"requirement_overflow\":%s,"
          "\"source_requirement_overflow\":%s,"
          "\"island_overflow\":%s,"
          "\"chain_overflow\":%s,"
          "\"source_plan_overflow\":%s,"
          "\"fallback_bridge_overflow\":%s,"
          "\"contracts\":[",
          contracts->graph ? "true" : "false",
          (uint32_t)contracts->contract_count,
          (uint32_t)contracts->requirement_count,
          contracts->gpu_read_resource_count,
          contracts->gpu_write_target_count,
          contracts->upload_handle_count,
          contracts->barrier_count,
          contracts->fallback_surface_count,
          contracts->synthetic_composite_count,
          contracts->readback_risk_count,
          contracts->anonymous_count,
          contracts->bridge_satisfied_count,
          contracts->submit_precondition_satisfied_count,
          contracts->unassigned_requirement_count,
          contracts->contract_overflow ? "true" : "false",
          contracts->requirement_overflow ? "true" : "false",
          contracts->source_requirement_overflow ? "true" : "false",
          contracts->island_overflow ? "true" : "false",
          contracts->chain_overflow ? "true" : "false",
          contracts->source_plan_overflow ? "true" : "false",
          contracts->fallback_bridge_overflow ? "true" : "false");
  for (i = 0; i < contracts->contract_count; i++)
    {
      const fgfx_command_island_resource_contract_t *contract =
        &contracts->contracts[i];
      fprintf(fp,
              "%s{\"island_index\":%u,\"graph_pass_index\":%u,"
              "\"first_chain\":%u,\"chain_count\":%u,"
              "\"first_pass\":%u,\"pass_count\":%u,"
              "\"first_op\":%u,\"op_count\":%u,"
              "\"first_requirement\":%u,\"requirement_count\":%u,"
              "\"gpu_read_resource_count\":%u,"
              "\"gpu_write_target_count\":%u,"
              "\"upload_handle_count\":%u,"
              "\"barrier_count\":%u,"
              "\"fallback_surface_count\":%u,"
              "\"synthetic_composite_count\":%u,"
              "\"readback_risk_count\":%u,"
              "\"anonymous_count\":%u,"
              "\"blocker_mask\":%u,\"blockers\":",
              i == 0 ? "" : ",",
              contract->island_index,
              contract->graph_pass_index,
              contract->first_chain,
              contract->chain_count,
              contract->first_pass,
              contract->pass_count,
              contract->first_op,
              contract->op_count,
              contract->first_requirement,
              contract->requirement_count,
              contract->gpu_read_resource_count,
              contract->gpu_write_target_count,
              contract->upload_handle_count,
              contract->barrier_count,
              contract->fallback_surface_count,
              contract->synthetic_composite_count,
              contract->readback_risk_count,
              contract->anonymous_count,
              contract->blocker_mask);
      fgfx_scene_json_island_contract_blockers(fp, contract->blocker_mask);
      fprintf(fp,
              ",\"bridge_satisfied\":%s,"
              "\"submit_precondition_satisfied\":%s}",
              contract->bridge_satisfied ? "true" : "false",
              contract->submit_precondition_satisfied ? "true" : "false");
    }
  fprintf(fp, "],\"requirements\":[");
  for (i = 0; i < contracts->requirement_count; i++)
    {
      const fgfx_command_island_resource_requirement_t *item =
        &contracts->requirements[i];
      fprintf(fp,
              "%s{\"source_requirement_index\":%u,"
              "\"island_index\":%u,\"chain_index\":%u,"
              "\"graph_pass_index\":%u,\"pass_index\":%u,"
              "\"op_index\":%u,\"command_kind\":%u,"
              "\"kind\":%u,\"kind_name\":\"%s\","
              "\"resource_id\":%llu,\"generation\":%llu,"
              "\"anonymous\":%s,\"desired_access\":%u,"
              "\"completed_access\":%u,\"barrier_count\":%u,"
              "\"fallback_surface_count\":%u,"
              "\"synthetic_composite_count\":%u}",
              i == 0 ? "" : ",",
              item->source_requirement_index,
              item->island_index,
              item->chain_index,
              item->graph_pass_index,
              item->pass_index,
              item->op_index,
              item->command_kind,
              (uint32_t)item->kind,
              fgfx_scene_requirement_kind_name((uint32_t)item->kind),
              (unsigned long long)item->resource_id,
              (unsigned long long)item->generation,
              item->anonymous ? "true" : "false",
              item->desired_access,
              item->completed_access,
              item->barrier_count,
              item->fallback_surface_count,
              item->synthetic_composite_count);
    }
  fprintf(fp, "]}");
}

static void fgfx_scene_json_backend_previews(
                                      FILE *fp,
                                      const fgfx_scene_backend_preview_list_t *list)
{
  size_t i;

  fprintf(fp, "[");
  if (list != NULL)
    {
      for (i = 0; i < list->count; i++)
        {
          const fgfx_scene_backend_preview_t *preview = &list->items[i];
          fprintf(fp,
                  "%s{\"role\":\"%s\",\"name\":\"%s\","
                  "\"role_class\":\"%s\",\"draws_pixels\":%s,"
                  "\"encodes_commands\":%s,\"records_diagnostics\":%s,"
                  "\"candidate_for_hardware_island\":%s,"
                  "\"graph\":%s,\"ok\":%s,\"status\":%d,"
                  "\"status_name\":\"%s\",\"real_submit\":false,"
                  "\"backend_kind\":%u,\"backend_kind_name\":\"%s\","
                  "\"plan\":{\"pass_count\":%u,\"backend_kind\":%u,"
                  "\"backend_kind_name\":\"%s\",\"cost\":",
                  i == 0 ? "" : ",",
                  preview->role,
                  preview->name,
                  preview->role_class,
                  preview->draws_pixels ? "true" : "false",
                  preview->encodes_commands ? "true" : "false",
                  preview->records_diagnostics ? "true" : "false",
                  preview->candidate_for_hardware_island ? "true" : "false",
                  preview->graph ? "true" : "false",
                  preview->ok ? "true" : "false",
                  preview->status,
                  fgfx_scene_status_name(preview->status),
                  preview->backend_kind,
                  fgfx_scene_backend_kind_name(preview->backend_kind),
                  preview->stats.pass_count,
                  preview->backend_kind,
                  fgfx_scene_backend_kind_name(preview->backend_kind));
          fgfx_scene_json_cost(fp, &preview->cost);
          fprintf(fp, ",\"stats\":");
          fgfx_scene_json_stats(fp, &preview->stats);
          fprintf(fp, ",\"graph_stats\":");
          if (preview->has_graph_stats)
            {
              fgfx_scene_json_graph_stats(fp, &preview->graph_stats);
            }
          else
            {
              fprintf(fp, "null");
            }
          fprintf(fp, "},\"chains\":");
          fgfx_scene_json_chains(fp, &preview->chains);
          fprintf(fp, ",\"islands\":");
          fgfx_scene_json_islands(fp, &preview->islands);
          fprintf(fp, ",\"chain_readiness\":");
          fgfx_scene_json_chain_readiness(fp, &preview->readiness);
          fprintf(fp, ",\"resource_requirements\":");
          fgfx_scene_json_resource_requirements(fp,
                                                &preview->requirements);
          fprintf(fp, ",\"island_resource_contracts\":");
          fgfx_scene_json_island_resource_contracts(
              fp, &preview->island_contracts);
          fprintf(fp, ",\"capability_rules\":");
          fgfx_scene_json_capability_rules(fp,
                                           &preview->capability_rules);
          fprintf(fp, ",\"cost_policy\":");
          fgfx_scene_json_cost_policy(fp, &preview->cost_policy);
          fprintf(fp, ",\"dry_run_encode\":");
          fgfx_scene_json_dry_run_encode(fp, &preview->dry_run_encode);
          fprintf(fp, ",\"abstract_command_lists\":");
          fgfx_scene_json_abstract_command_lists(
              fp, &preview->abstract_lists);
          fprintf(fp, ",\"command_list_splits\":");
          fgfx_scene_json_command_list_splits(
              fp, &preview->command_list_splits);
          fprintf(fp, ",\"encode_adapter\":");
          fgfx_scene_json_encode_adapter(fp, &preview->encode_adapter);
          fprintf(fp, ",\"fallback_placement\":");
          fgfx_scene_json_fallback_placement(
              fp, &preview->fallback_placement);
          fprintf(fp, ",\"fallback_workspace_budget\":");
          fgfx_scene_json_fallback_workspace_budget(
              fp, &preview->fallback_workspace_budget);
          fprintf(fp, "}");
        }
    }
  fprintf(fp, "]");
}

static bool fgfx_scene_selected_role_is_candidate(const char *role)
{
  return strcmp(role, "blitter2d") == 0 || strcmp(role, "nemap") == 0;
}

static int fgfx_scene_selected_role_tie_rank(const char *role)
{
  if (strcmp(role, "nemap") == 0)
    {
      return 0;
    }
  if (strcmp(role, "blitter2d") == 0)
    {
      return 1;
    }
  return 99;
}

static const char *fgfx_scene_selected_inclusion_class(
                                      const fgfx_scene_backend_preview_t *preview)
{
  if (preview->candidate_for_hardware_island)
    {
      return "hardware_candidate_scaffold";
    }
  if (strcmp(preview->role, "soft") == 0 || preview->draws_pixels)
    {
      return "software_oracle_baseline";
    }
  if (strcmp(preview->role, "trace") == 0 || preview->records_diagnostics)
    {
      return "diagnostics_recorder_baseline";
    }
  return "excluded_baseline";
}

static bool fgfx_scene_selected_preview_has_overflow(
                                      const fgfx_scene_backend_preview_t *preview)
{
  return preview->chains.chain_overflow ||
         preview->islands.island_overflow ||
         preview->requirements.requirement_overflow ||
         preview->island_contracts.contract_overflow ||
         preview->island_contracts.requirement_overflow ||
         preview->capability_rules.rule_overflow ||
         preview->cost_policy.decision_overflow ||
         preview->cost_policy.readiness_overflow ||
         preview->cost_policy.requirement_overflow ||
         preview->cost_policy.chain_overflow ||
         preview->cost_policy.source_plan_overflow ||
         preview->dry_run_encode.item_overflow ||
         preview->abstract_lists.list_overflow ||
         preview->abstract_lists.packet_overflow ||
         preview->fallback_placement.placement_overflow ||
         preview->fallback_placement.source_plan_overflow;
}

static const char *fgfx_scene_selected_candidate_reason(
                                      const fgfx_scene_backend_preview_t *preview)
{
  if (!fgfx_scene_selected_role_is_candidate(preview->role))
    {
      return "role_excluded";
    }
  if (!preview->ok)
    {
      return "preview_error";
    }
  if (fgfx_scene_selected_preview_has_overflow(preview))
    {
      return "preview_overflow";
    }
  if (!preview->candidate_for_hardware_island)
    {
      return "not_hardware_candidate";
    }
  if (preview->abstract_lists.ready_for_future_submit_count == 0u)
    {
      return "no_ready_abstract_list";
    }
  return "selectable";
}

static bool fgfx_scene_selected_candidate_better(
                                      const fgfx_scene_backend_preview_t *a,
                                      const fgfx_scene_backend_preview_t *b)
{
  if (a->abstract_lists.ready_for_future_submit_count !=
      b->abstract_lists.ready_for_future_submit_count)
    {
      return a->abstract_lists.ready_for_future_submit_count >
             b->abstract_lists.ready_for_future_submit_count;
    }
  if (a->dry_run_encode.encoded_count != b->dry_run_encode.encoded_count)
    {
      return a->dry_run_encode.encoded_count >
             b->dry_run_encode.encoded_count;
    }
  if (a->abstract_lists.blocked_count != b->abstract_lists.blocked_count)
    {
      return a->abstract_lists.blocked_count <
             b->abstract_lists.blocked_count;
    }
  if (a->abstract_lists.packet_count != b->abstract_lists.packet_count)
    {
      return a->abstract_lists.packet_count <
             b->abstract_lists.packet_count;
    }
  return fgfx_scene_selected_role_tie_rank(a->role) <
         fgfx_scene_selected_role_tie_rank(b->role);
}

static const fgfx_scene_backend_preview_t *fgfx_scene_selected_find_role(
                                      const fgfx_scene_backend_preview_list_t *list,
                                      const char *role,
                                      size_t *index_out)
{
  size_t i;

  if (list == NULL)
    {
      return NULL;
    }
  for (i = 0; i < list->count; i++)
    {
      if (strcmp(list->items[i].role, role) == 0)
        {
          if (index_out != NULL)
            {
              *index_out = i;
            }
          return &list->items[i];
        }
    }
  return NULL;
}

static void fgfx_scene_json_selected_metrics(
                                      FILE *fp,
                                      const fgfx_scene_backend_preview_t *preview)
{
  uint32_t candidate_submit_count =
    preview->candidate_for_hardware_island ?
      preview->readiness.submit_candidate_count : 0u;
  uint32_t candidate_native_island_count =
    preview->candidate_for_hardware_island ?
      preview->islands.native_island_count : 0u;

  fprintf(fp,
          "{\"abstract_ready_for_future_submit_count\":%u,"
          "\"abstract_ready_count\":%u,"
          "\"abstract_blocked_count\":%u,"
          "\"abstract_packet_count\":%zu,"
          "\"dry_run_encoded_count\":%u,"
          "\"dry_run_blocked_count\":%u,"
          "\"dry_run_skipped_count\":%u,"
          "\"cost_policy_accepted_count\":%u,"
          "\"candidate_submit_count\":%u,"
          "\"candidate_native_island_count\":%u,"
          "\"native_island_count\":%u,"
          "\"chain_count\":%zu,"
          "\"real_submit_count\":0,"
          "\"fallback_placement_count\":%zu,"
          "\"fallback_placement_bridged_prerender_count\":%u,"
          "\"fallback_placement_bridgeable_count\":%u,"
          "\"fallback_placement_pre_renderable_count\":%u,"
          "\"fallback_placement_cacheable_count\":%u,"
          "\"fallback_placement_blocked_count\":%u,"
          "\"preview_overflow\":%s,"
          "\"ok\":%s,"
          "\"real_submit\":false,"
          "\"candidate_for_hardware_island\":%s}",
          preview->abstract_lists.ready_for_future_submit_count,
          preview->abstract_lists.ready_count,
          preview->abstract_lists.blocked_count,
          preview->abstract_lists.packet_count,
          preview->dry_run_encode.encoded_count,
          preview->dry_run_encode.blocked_count,
          preview->dry_run_encode.skipped_count,
          preview->cost_policy.accepted_count,
          candidate_submit_count,
          candidate_native_island_count,
          preview->islands.native_island_count,
          preview->chains.chain_count,
          preview->fallback_placement.placement_count,
          preview->fallback_placement.bridged_prerender_count,
          preview->fallback_placement.bridgeable_count,
          preview->fallback_placement.pre_renderable_count,
          preview->fallback_placement.cacheable_count,
          preview->fallback_placement.blocked_count,
          fgfx_scene_selected_preview_has_overflow(preview) ?
            "true" : "false",
          preview->ok ? "true" : "false",
          preview->candidate_for_hardware_island ? "true" : "false");
}

static void fgfx_scene_json_selected_resource_summary(
                                      FILE *fp,
                                      const fgfx_scene_backend_preview_t *preview)
{
  if (preview == NULL)
    {
      fprintf(fp,
              "{\"resource_requirement_count\":0,"
              "\"gpu_read_resource_count\":0,"
              "\"gpu_write_target_count\":0,"
              "\"upload_handle_count\":0,"
              "\"resource_barrier_count\":0,"
              "\"island_resource_contract_count\":0,"
              "\"island_resource_requirement_count\":0,"
              "\"island_contract_submit_precondition_satisfied_count\":0,"
              "\"island_contract_upload_handle_count\":0,"
              "\"island_contract_barrier_count\":0,"
              "\"island_contract_readback_risk_count\":0,"
              "\"abstract_list_count\":0,"
              "\"abstract_ready_for_future_submit_count\":0,"
              "\"command_list_split_segment_count\":0,"
              "\"command_list_split_ready_for_future_submit_count\":0,"
              "\"encode_adapter_item_count\":0,"
              "\"encode_adapter_ready_for_future_submit_count\":0}");
      return;
    }

  fprintf(fp,
          "{\"resource_requirement_count\":%zu,"
          "\"gpu_read_resource_count\":%u,"
          "\"gpu_write_target_count\":%u,"
          "\"upload_handle_count\":%u,"
          "\"resource_barrier_count\":%u,"
          "\"island_resource_contract_count\":%zu,"
          "\"island_resource_requirement_count\":%zu,"
          "\"island_contract_submit_precondition_satisfied_count\":%u,"
          "\"island_contract_upload_handle_count\":%u,"
          "\"island_contract_barrier_count\":%u,"
          "\"island_contract_readback_risk_count\":%u,"
          "\"abstract_list_count\":%zu,"
          "\"abstract_ready_for_future_submit_count\":%u,"
          "\"command_list_split_segment_count\":%zu,"
          "\"command_list_split_ready_for_future_submit_count\":%u,"
          "\"encode_adapter_item_count\":%zu,"
          "\"encode_adapter_ready_for_future_submit_count\":%u}",
          preview->requirements.item_count,
          preview->requirements.gpu_read_resource_count,
          preview->requirements.gpu_write_target_count,
          preview->requirements.upload_handle_count,
          preview->requirements.barrier_count,
          preview->island_contracts.contract_count,
          preview->island_contracts.requirement_count,
          preview->island_contracts.submit_precondition_satisfied_count,
          preview->island_contracts.upload_handle_count,
          preview->island_contracts.barrier_count,
          preview->island_contracts.readback_risk_count,
          preview->abstract_lists.list_count,
          preview->abstract_lists.ready_for_future_submit_count,
          preview->command_list_splits.segment_count,
          preview->command_list_splits.ready_for_future_submit_count,
          preview->encode_adapter.item_count,
          preview->encode_adapter.ready_for_future_submit_count);
}

static void fgfx_scene_json_selected_fallback_summary(
                                      FILE *fp,
                                      const fgfx_scene_backend_preview_t *preview)
{
  const fgfx_scene_fallback_placement_diag_t *placement;

  if (preview == NULL)
    {
      fprintf(fp,
              "{\"placement_count\":0,\"ordered_direct_count\":0,"
              "\"independent_prerender_count\":0,"
              "\"bridged_prerender_count\":0,"
              "\"cache_reuse_candidate_count\":0,\"blocked_count\":0,"
              "\"bridgeable_count\":0,\"pre_renderable_count\":0,"
              "\"cacheable_count\":0,\"preserves_island_count\":0,"
              "\"estimated_temporary_bytes\":0,"
              "\"synthetic_composite_count\":0}");
      return;
    }

  placement = &preview->fallback_placement;
  fprintf(fp,
          "{\"placement_count\":%zu,\"ordered_direct_count\":%u,"
          "\"independent_prerender_count\":%u,"
          "\"bridged_prerender_count\":%u,"
          "\"cache_reuse_candidate_count\":%u,\"blocked_count\":%u,"
          "\"bridgeable_count\":%u,\"pre_renderable_count\":%u,"
          "\"cacheable_count\":%u,\"preserves_island_count\":%u,"
          "\"estimated_temporary_bytes\":%u,"
          "\"synthetic_composite_count\":%u}",
          placement->placement_count,
          placement->ordered_direct_count,
          placement->independent_prerender_count,
          placement->bridged_prerender_count,
          placement->cache_reuse_candidate_count,
          placement->blocked_count,
          placement->bridgeable_count,
          placement->pre_renderable_count,
          placement->cacheable_count,
          placement->preserves_island_count,
          placement->estimated_temporary_bytes,
          placement->synthetic_composite_count);
}

static void fgfx_scene_json_selected_workspace_budget_summary(
                                      FILE *fp,
                                      const fgfx_scene_backend_preview_t *preview)
{
  const fgfx_scene_fallback_workspace_budget_diag_t *budget;

  if (preview == NULL)
    {
      fprintf(fp,
              "{\"item_count\":0,\"fit_count\":0,\"blocked_count\":0,"
              "\"skipped_count\":0,\"over_budget_count\":0,"
              "\"bridgeable_count\":0,\"pre_renderable_count\":0,"
              "\"cacheable_count\":0,\"preserves_island_count\":0,"
              "\"estimated_temporary_bytes\":0,"
              "\"synthetic_composite_count\":0,"
              "\"placement_blocked_count\":0,"
              "\"temporary_bytes_over_budget_count\":0,"
              "\"synthetic_composite_over_budget_count\":0,"
              "\"source_placement_overflow_count\":0,"
              "\"source_plan_overflow_count\":0,"
              "\"chain_overflow_count\":0,\"island_overflow_count\":0,"
              "\"requirement_overflow_count\":0,"
              "\"contract_overflow_count\":0,"
              "\"abstract_list_overflow_count\":0,"
              "\"report_capacity_overflow_count\":0,"
              "\"report_overflow\":false,"
              "\"source_placement_overflow\":false,"
              "\"source_plan_overflow\":false,"
              "\"chain_overflow\":false,\"island_overflow\":false,"
              "\"requirement_overflow\":false,"
              "\"contract_overflow\":false,"
              "\"abstract_list_overflow\":false}");
      return;
    }

  budget = &preview->fallback_workspace_budget;
  fprintf(fp,
          "{\"item_count\":%zu,\"fit_count\":%u,\"blocked_count\":%u,"
          "\"skipped_count\":%u,\"over_budget_count\":%u,"
          "\"bridgeable_count\":%u,\"pre_renderable_count\":%u,"
          "\"cacheable_count\":%u,\"preserves_island_count\":%u,"
          "\"estimated_temporary_bytes\":%u,"
          "\"synthetic_composite_count\":%u,"
          "\"placement_blocked_count\":%u,"
          "\"temporary_bytes_over_budget_count\":%u,"
          "\"synthetic_composite_over_budget_count\":%u,"
          "\"source_placement_overflow_count\":%u,"
          "\"source_plan_overflow_count\":%u,"
          "\"chain_overflow_count\":%u,\"island_overflow_count\":%u,"
          "\"requirement_overflow_count\":%u,"
          "\"contract_overflow_count\":%u,"
          "\"abstract_list_overflow_count\":%u,"
          "\"report_capacity_overflow_count\":%u,"
          "\"report_overflow\":%s,"
          "\"source_placement_overflow\":%s,"
          "\"source_plan_overflow\":%s,"
          "\"chain_overflow\":%s,\"island_overflow\":%s,"
          "\"requirement_overflow\":%s,"
          "\"contract_overflow\":%s,"
          "\"abstract_list_overflow\":%s}",
          budget->item_count,
          budget->fit_count,
          budget->blocked_count,
          budget->skipped_count,
          budget->over_budget_count,
          budget->bridgeable_count,
          budget->pre_renderable_count,
          budget->cacheable_count,
          budget->preserves_island_count,
          budget->estimated_temporary_bytes,
          budget->synthetic_composite_count,
          budget->placement_blocked_count,
          budget->temporary_bytes_over_budget_count,
          budget->synthetic_composite_over_budget_count,
          budget->source_placement_overflow_count,
          budget->source_plan_overflow_count,
          budget->chain_overflow_count,
          budget->island_overflow_count,
          budget->requirement_overflow_count,
          budget->contract_overflow_count,
          budget->abstract_list_overflow_count,
          budget->report_capacity_overflow_count,
          budget->report_overflow ? "true" : "false",
          budget->source_placement_overflow ? "true" : "false",
          budget->source_plan_overflow ? "true" : "false",
          budget->chain_overflow ? "true" : "false",
          budget->island_overflow ? "true" : "false",
          budget->requirement_overflow ? "true" : "false",
          budget->contract_overflow ? "true" : "false",
          budget->abstract_list_overflow ? "true" : "false");
}

static void fgfx_scene_json_selected_execution_manifest(
                                      FILE *fp,
                                      const fgfx_scene_backend_preview_list_t *list)
{
  const char *candidate_roles[2] = {"blitter2d", "nemap"};
  const char *baseline_roles[2] = {"soft", "trace"};
  const fgfx_scene_backend_preview_t *selected = NULL;
  size_t selected_index = (size_t)-1;
  const char *status = "no_candidate";
  const char *primary_reason = "no_candidate_role";
  bool has_candidate = false;
  size_t role_index;
  size_t i;

  for (role_index = 0; role_index < 2; role_index++)
    {
      size_t preview_index = 0u;
      const fgfx_scene_backend_preview_t *candidate =
        fgfx_scene_selected_find_role(list, candidate_roles[role_index],
                                      &preview_index);
      if (candidate == NULL)
        {
          continue;
        }
      has_candidate = true;
      if (strcmp(fgfx_scene_selected_candidate_reason(candidate),
                 "selectable") != 0)
        {
          continue;
        }
      if (selected == NULL ||
          fgfx_scene_selected_candidate_better(candidate, selected))
        {
          selected = candidate;
          selected_index = preview_index;
        }
    }

  if (selected != NULL)
    {
      status = "selected";
      primary_reason = "ready_abstract_list";
    }
  else if (has_candidate)
    {
      static const char *priority[] = {
        "preview_error",
        "real_submit_enabled",
        "preview_overflow",
        "not_hardware_candidate",
        "no_ready_abstract_list"
      };
      size_t priority_index;
      status = "blocked";
      primary_reason = "no_selectable_candidate";
      for (priority_index = 0; priority_index < 5; priority_index++)
        {
          for (role_index = 0; role_index < 2; role_index++)
            {
              const fgfx_scene_backend_preview_t *candidate =
                fgfx_scene_selected_find_role(list, candidate_roles[role_index],
                                              NULL);
              if (candidate != NULL &&
                  strcmp(fgfx_scene_selected_candidate_reason(candidate),
                         priority[priority_index]) == 0)
                {
                  primary_reason = priority[priority_index];
                  priority_index = 5;
                  break;
                }
            }
        }
    }

  fprintf(fp,
          "{\"version\":1,\"policy\":\"raw_metric_selection\","
          "\"weighted\":false,"
          "\"candidate_role_names\":[\"blitter2d\",\"nemap\"],"
          "\"baseline_role_names\":[\"soft\",\"trace\"],"
          "\"tie_break_order\":[\"nemap\",\"blitter2d\"],"
          "\"status\":\"%s\",",
          status);
  if (selected != NULL)
    {
      fprintf(fp, "\"selected_role\":\"%s\",", selected->role);
    }
  else
    {
      fprintf(fp, "\"selected_role\":null,");
    }
  fprintf(fp,
          "\"selected_preview_index\":%d,"
          "\"primary_reason\":\"%s\","
          "\"has_ready_abstract_lists\":%s,"
          "\"selected_real_submit\":false,"
          "\"selected_preview_error\":%s,"
          "\"selected_preview_overflow\":%s,"
          "\"selected_metrics\":",
          selected == NULL ? -1 : (int)selected_index,
          primary_reason,
          selected != NULL &&
            selected->abstract_lists.ready_for_future_submit_count > 0u ?
            "true" : "false",
          selected != NULL && !selected->ok ? "true" : "false",
          selected != NULL && fgfx_scene_selected_preview_has_overflow(selected) ?
            "true" : "false");
  if (selected != NULL)
    {
      fgfx_scene_json_selected_metrics(fp, selected);
    }
  else
    {
      fprintf(fp, "null");
    }

  fprintf(fp, ",\"candidate_roles\":[");
  for (role_index = 0; role_index < 2; role_index++)
    {
      size_t preview_index = 0u;
      const fgfx_scene_backend_preview_t *candidate =
        fgfx_scene_selected_find_role(list, candidate_roles[role_index],
                                      &preview_index);
      if (candidate == NULL)
        {
          continue;
        }
      fprintf(fp,
              "%s{\"role\":\"%s\",\"preview_index\":%zu,"
              "\"role_class\":\"%s\",\"inclusion_class\":\"%s\","
              "\"selectable\":%s,\"reason\":\"%s\",\"metrics\":",
              role_index == 0 ? "" : ",",
              candidate->role,
              preview_index,
              candidate->role_class,
              fgfx_scene_selected_inclusion_class(candidate),
              strcmp(fgfx_scene_selected_candidate_reason(candidate),
                     "selectable") == 0 ? "true" : "false",
              fgfx_scene_selected_candidate_reason(candidate));
      fgfx_scene_json_selected_metrics(fp, candidate);
      fprintf(fp, "}");
    }
  fprintf(fp, "],\"excluded_roles\":[");
  for (role_index = 0; role_index < 2; role_index++)
    {
      size_t preview_index = 0u;
      const fgfx_scene_backend_preview_t *baseline =
        fgfx_scene_selected_find_role(list, baseline_roles[role_index],
                                      &preview_index);
      if (baseline == NULL)
        {
          continue;
        }
      fprintf(fp, "%s{\"role\":\"%s\",\"preview_index\":%zu}",
              role_index == 0 ? "" : ",",
              baseline->role,
              preview_index);
    }

  fprintf(fp, "],\"resource_summary\":");
  fgfx_scene_json_selected_resource_summary(fp, selected);
  fprintf(fp, ",\"fallback_summary\":");
  fgfx_scene_json_selected_fallback_summary(fp, selected);
  fprintf(fp, ",\"workspace_budget_summary\":");
  fgfx_scene_json_selected_workspace_budget_summary(fp, selected);

  fprintf(fp,
          ",\"execution_unit_count\":%zu,"
          "\"accepted_count\":%u,\"blocked_count\":%u,\"skipped_count\":%u,"
          "\"ready_for_future_submit_count\":%u,"
          "\"estimated_packet_count\":%u,\"estimated_packet_bytes\":%u,"
          "\"execution_units\":[",
          selected == NULL ? 0u : selected->encode_adapter.item_count,
          selected == NULL ? 0u : selected->encode_adapter.accepted_count,
          selected == NULL ? 0u : selected->encode_adapter.blocked_count,
          selected == NULL ? 0u : selected->encode_adapter.skipped_count,
          selected == NULL ? 0u :
            selected->encode_adapter.ready_for_future_submit_count,
          selected == NULL ? 0u : selected->encode_adapter.estimated_packet_count,
          selected == NULL ? 0u : selected->encode_adapter.estimated_packet_bytes);
  if (selected != NULL)
    {
      for (i = 0; i < selected->encode_adapter.item_count; i++)
        {
          const fgfx_encode_adapter_item_t *item =
            &selected->encode_adapter.items[i];
          fprintf(fp,
                  "%s{\"unit_index\":%zu,\"source_preview_index\":%zu,"
                  "\"source_role\":\"%s\","
                  "\"source_list_index\":%u,\"segment_index\":%u,"
                  "\"island_index\":%u,\"graph_pass_index\":%u,"
                  "\"first_chain\":%u,\"chain_count\":%u,"
                  "\"first_pass\":%u,\"pass_count\":%u,"
                  "\"first_op\":%u,\"op_count\":%u,"
                  "\"first_packet\":%u,\"packet_count\":%u,"
                  "\"status\":%u,\"status_name\":\"%s\","
                  "\"primary_blocker\":%u,"
                  "\"primary_blocker_name\":\"%s\","
                  "\"blocker_mask\":%u,\"blockers\":",
                  i == 0 ? "" : ",",
                  i,
                  selected_index,
                  selected->role,
                  item->source_list_index,
                  item->segment_index,
                  item->island_index,
                  item->graph_pass_index,
                  item->first_chain,
                  item->chain_count,
                  item->first_pass,
                  item->pass_count,
                  item->first_op,
                  item->op_count,
                  item->first_packet,
                  item->packet_count,
                  (uint32_t)item->status,
                  fgfx_scene_encode_adapter_status_name((uint32_t)item->status),
                  (uint32_t)item->primary_blocker,
                  fgfx_scene_encode_adapter_blocker_name(
                      (uint32_t)item->primary_blocker),
                  item->blocker_mask);
          fgfx_scene_json_encode_adapter_blockers(fp, item->blocker_mask);
          fprintf(fp,
                  ",\"ready_for_future_submit\":%s,"
                  "\"continuation_index\":%u,"
                  "\"rebind_target_needed\":%s,"
                  "\"rebind_resources_needed\":%s,"
                  "\"bind_target_count\":%u,\"bind_resource_count\":%u,"
                  "\"barrier_count\":%u,\"command_count\":%u,"
                  "\"fallback_surface_count\":%u,"
                  "\"fallback_composite_count\":%u,"
                  "\"readback_blocker_count\":%u,"
                  "\"estimated_packet_count\":%u,"
                  "\"estimated_packet_bytes\":%u}",
                  item->ready_for_future_submit ? "true" : "false",
                  item->continuation_index,
                  item->rebind_target_needed ? "true" : "false",
                  item->rebind_resources_needed ? "true" : "false",
                  item->bind_target_count,
                  item->bind_resource_count,
                  item->barrier_count,
                  item->command_count,
                  item->fallback_surface_count,
                  item->fallback_composite_count,
                  item->readback_blocker_count,
                  item->estimated_packet_count,
                  item->estimated_packet_bytes);
        }
    }
  fprintf(fp, "],\"fallback_placement_count\":%zu,\"fallback_placements\":[",
          selected == NULL ? 0u : selected->fallback_placement.placement_count);
  if (selected != NULL)
    {
      for (i = 0; i < selected->fallback_placement.placement_count; i++)
        {
          const fgfx_fallback_placement_t *placement =
            &selected->fallback_placement.placements[i];
          fprintf(fp,
                  "%s{\"placement_index\":%zu,"
                  "\"source_preview_index\":%zu,\"source_role\":\"%s\","
                  "\"chain_index\":%u,\"island_index\":%u,"
                  "\"graph_pass_index\":%u,"
                  "\"first_pass\":%u,\"pass_count\":%u,"
                  "\"first_op\":%u,\"op_count\":%u,"
                  "\"fallback\":%u,\"fallback_name\":\"%s\","
                  "\"fallback_surface_index\":%u,"
                  "\"synthetic_composite_index\":%u,"
                  "\"cache_hint\":%u,\"cache_hint_name\":\"%s\","
                  "\"cache_key_stable\":%s,"
                  "\"bridgeable\":%s,\"pre_renderable\":%s,"
                  "\"cacheable\":%s,\"preserves_island\":%s,"
                  "\"estimated_temporary_bytes\":%u,"
                  "\"synthetic_composite_count\":%u,"
                  "\"kind\":%u,\"kind_name\":\"%s\","
                  "\"primary_blocker\":%u,"
                  "\"primary_blocker_name\":\"%s\","
                  "\"blocker_mask\":%u,\"blockers\":",
                  i == 0 ? "" : ",",
                  i,
                  selected_index,
                  selected->role,
                  placement->chain_index,
                  placement->island_index,
                  placement->graph_pass_index,
                  placement->first_pass,
                  placement->pass_count,
                  placement->first_op,
                  placement->op_count,
                  (uint32_t)placement->fallback,
                  fgfx_scene_fallback_name((uint32_t)placement->fallback),
                  placement->fallback_surface_index,
                  placement->synthetic_composite_index,
                  (uint32_t)placement->cache_hint,
                  fgfx_scene_fallback_cache_hint_name(
                      (uint32_t)placement->cache_hint),
                  placement->cache_key_stable ? "true" : "false",
                  placement->bridgeable ? "true" : "false",
                  placement->pre_renderable ? "true" : "false",
                  placement->cacheable ? "true" : "false",
                  placement->preserves_island ? "true" : "false",
                  placement->estimated_temporary_bytes,
                  placement->synthetic_composite_count,
                  (uint32_t)placement->kind,
                  fgfx_scene_fallback_placement_kind_name(
                      (uint32_t)placement->kind),
                  (uint32_t)placement->primary_blocker,
                  fgfx_scene_fallback_placement_blocker_name(
                      (uint32_t)placement->primary_blocker),
                  placement->blocker_mask);
          fgfx_scene_json_fallback_placement_blockers(
              fp, placement->blocker_mask);
          fprintf(fp, "}");
        }
    }
  fprintf(fp, "]}");
}

static const char *fgfx_scene_status_name(int32_t value)
{
  switch (value)
    {
    case FGFX_OK: return "ok";
    case FGFX_ERR_INVALID: return "invalid";
    case FGFX_ERR_NOMEM: return "no_mem";
    case FGFX_ERR_UNSUPPORTED: return "unsupported";
    case FGFX_ERR_OVERFLOW: return "overflow";
    default: return "unknown";
    }
}

static const char *fgfx_scene_trace_kind_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_TRACE_FRAME_BEGIN: return "frame_begin";
    case FGFX_TRACE_FRAME_END: return "frame_end";
    case FGFX_TRACE_CAPS: return "caps";
    case FGFX_TRACE_PLAN_SUMMARY: return "plan_summary";
    case FGFX_TRACE_PASS_BEGIN: return "pass_begin";
    case FGFX_TRACE_PASS_END: return "pass_end";
    case FGFX_TRACE_BARRIER: return "barrier";
    case FGFX_TRACE_OP_ENCODE: return "op_encode";
    case FGFX_TRACE_FALLBACK_SURFACE: return "fallback_surface";
    case FGFX_TRACE_SYNTHETIC_COMPOSITE: return "synthetic_composite";
    case FGFX_TRACE_UNSUPPORTED_OP: return "unsupported_op";
    case FGFX_TRACE_OVERFLOW: return "overflow";
    case FGFX_TRACE_RESOURCE_ACCESS: return "resource_access";
    case FGFX_TRACE_RESOURCE_HAZARD: return "resource_hazard";
    case FGFX_TRACE_RESOURCE_TRANSITION: return "resource_transition";
    default: return "unknown";
    }
}

static const char *fgfx_scene_pass_kind_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_RENDER_PASS_NATIVE: return "native";
    case FGFX_RENDER_PASS_SOFTWARE: return "software";
    case FGFX_RENDER_PASS_UNSUPPORTED: return "unsupported";
    default: return "unknown";
    }
}

static const char *fgfx_scene_outcome_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_PLAN_OUTCOME_NATIVE_HARDWARE: return "native_hardware";
    case FGFX_PLAN_OUTCOME_DECOMPOSED_HARDWARE: return "decomposed_hardware";
    case FGFX_PLAN_OUTCOME_CONVERT_THEN_HARDWARE: return "convert_then_hardware";
    case FGFX_PLAN_OUTCOME_SOFTWARE_FALLBACK: return "software_fallback";
    case FGFX_PLAN_OUTCOME_SOFTWARE_OP: return "software_op";
    case FGFX_PLAN_OUTCOME_UNSUPPORTED: return "unsupported";
    default: return "unknown";
    }
}

static const char *fgfx_scene_fallback_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_FALLBACK_NONE: return "none";
    case FGFX_FALLBACK_ORDERED_DIRECT_SOFTWARE:
      return "ordered_direct_software";
    case FGFX_FALLBACK_INDEPENDENT_PRERENDER:
      return "independent_prerender";
    case FGFX_FALLBACK_READBACK_REQUIRED: return "readback_required";
    default: return "unknown";
    }
}

static const char *fgfx_scene_chain_kind_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_COMMAND_CHAIN_NATIVE_HARDWARE: return "native_hardware";
    case FGFX_COMMAND_CHAIN_SOFTWARE_FALLBACK: return "software_fallback";
    case FGFX_COMMAND_CHAIN_SOFTWARE_OP: return "software_op";
    case FGFX_COMMAND_CHAIN_UNSUPPORTED: return "unsupported";
    default: return "unknown";
    }
}

static const char *fgfx_scene_chain_break_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_COMMAND_CHAIN_BREAK_NONE: return "none";
    case FGFX_COMMAND_CHAIN_BREAK_OUTCOME_CHANGE: return "outcome_change";
    case FGFX_COMMAND_CHAIN_BREAK_FALLBACK_KIND_CHANGE:
      return "fallback_kind_change";
    case FGFX_COMMAND_CHAIN_BREAK_BARRIER_REQUIRED:
      return "barrier_required";
    case FGFX_COMMAND_CHAIN_BREAK_STATE_NOT_ENCODABLE:
      return "state_not_encodable";
    case FGFX_COMMAND_CHAIN_BREAK_SOFTWARE_FALLBACK:
      return "software_fallback";
    case FGFX_COMMAND_CHAIN_BREAK_ORDERED_SOFTWARE:
      return "ordered_software";
    case FGFX_COMMAND_CHAIN_BREAK_UNSUPPORTED: return "unsupported";
    case FGFX_COMMAND_CHAIN_BREAK_SOURCE_PLAN_OVERFLOW:
      return "source_plan_overflow";
    case FGFX_COMMAND_CHAIN_BREAK_CHAIN_CAPACITY_OVERFLOW:
      return "chain_capacity_overflow";
    default: return "unknown";
    }
}

static const char *fgfx_scene_chain_break_detail_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_NONE: return "none";
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_UNSUPPORTED_OP:
      return "unsupported_op";
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_STATE_NOT_ENCODABLE:
      return "state_not_encodable";
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_RESOURCE_GENERATION_MISMATCH:
      return "resource_generation_mismatch";
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_REQUIRES_CPU_READBACK:
      return "requires_cpu_readback";
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_BARRIER_REQUIRED:
      return "barrier_required";
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_TARGET_SWITCH:
      return "target_switch";
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_COMMAND_CAPACITY:
      return "command_capacity";
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_FALLBACK_WORKSPACE_SHORTAGE:
      return "fallback_workspace_shortage";
    case FGFX_COMMAND_CHAIN_BREAK_DETAIL_SEMANTIC_ORDER_DEPENDENCY:
      return "semantic_order_dependency";
    default: return "unknown";
    }
}

static const char *fgfx_scene_island_break_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_COMMAND_ISLAND_BREAK_NONE: return "none";
    case FGFX_COMMAND_ISLAND_BREAK_ORDERED_SOFTWARE:
      return "ordered_software";
    case FGFX_COMMAND_ISLAND_BREAK_READBACK_REQUIRED:
      return "readback_required";
    case FGFX_COMMAND_ISLAND_BREAK_BARRIER_REQUIRED:
      return "barrier_required";
    case FGFX_COMMAND_ISLAND_BREAK_UNSUPPORTED: return "unsupported";
    case FGFX_COMMAND_ISLAND_BREAK_MISSING_BRIDGE:
      return "missing_bridge";
    case FGFX_COMMAND_ISLAND_BREAK_FALLBACK_OVERFLOW:
      return "fallback_overflow";
    case FGFX_COMMAND_ISLAND_BREAK_CHAIN_OVERFLOW: return "chain_overflow";
    case FGFX_COMMAND_ISLAND_BREAK_SOURCE_PLAN_OVERFLOW:
      return "source_plan_overflow";
    case FGFX_COMMAND_ISLAND_BREAK_ISLAND_CAPACITY_OVERFLOW:
      return "island_capacity_overflow";
    default: return "unknown";
    }
}

static const char *fgfx_scene_barrier_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_BARRIER_WAIT_GPU: return "wait_gpu";
    case FGFX_BARRIER_FLUSH_CPU: return "flush_cpu";
    case FGFX_BARRIER_INVALIDATE_CPU: return "invalidate_cpu";
    case FGFX_BARRIER_DISPLAY_SYNC: return "display_sync";
    case FGFX_BARRIER_OWNERSHIP_TRANSFER: return "ownership_transfer";
    default: return "unknown";
    }
}

static const char *fgfx_scene_backend_kind_name(uint32_t value)
{
  switch (value)
    {
    case FGFX_PLAN_BACKEND_SOFT: return "soft";
    case FGFX_PLAN_BACKEND_NATIVE: return "native";
    case FGFX_PLAN_BACKEND_MIXED: return "mixed";
    default: return "unknown";
    }
}

static const char *fgfx_scene_resource_flag_name(uint32_t event_kind,
                                                 uint32_t value)
{
  if (event_kind == FGFX_TRACE_RESOURCE_ACCESS)
    {
      switch (value)
        {
        case FGFX_TRACE_RESOURCE_ACCESS_TARGET_WRITE:
          return "target_write";
        case FGFX_TRACE_RESOURCE_ACCESS_SOURCE_READ:
          return "source_read";
        default:
          return "unknown";
        }
    }
  if (event_kind == FGFX_TRACE_RESOURCE_HAZARD)
    {
      switch (value)
        {
        case FGFX_TRACE_RESOURCE_HAZARD_SAME_PASS_FEEDBACK:
          return "same_pass_feedback";
        case FGFX_TRACE_RESOURCE_HAZARD_FUTURE_PASS_READ:
          return "future_pass_read";
        case FGFX_TRACE_RESOURCE_HAZARD_STALE_GENERATION:
          return "stale_generation";
        case FGFX_TRACE_RESOURCE_HAZARD_OVERFLOW:
          return "overflow";
        default:
          return "unknown";
        }
    }
  return "none";
}

static void fgfx_scene_json_flags_decoded(FILE *fp,
                                          const fgfx_trace_event_t *event)
{
  const uint32_t flags = event->flags;
  const bool is_plan_summary = event->kind == FGFX_TRACE_PLAN_SUMMARY;
  const bool is_pass_begin = event->kind == FGFX_TRACE_PASS_BEGIN;
  const bool is_fallback_surface =
    event->kind == FGFX_TRACE_FALLBACK_SURFACE;
  const bool is_resource_access =
    event->kind == FGFX_TRACE_RESOURCE_ACCESS;
  const bool is_resource_hazard =
    event->kind == FGFX_TRACE_RESOURCE_HAZARD;
  const bool is_resource_transition =
    event->kind == FGFX_TRACE_RESOURCE_TRANSITION;
  const uint32_t resource_kind =
    (is_resource_access || is_resource_hazard) ?
    (flags & FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) : 0u;
  const uint32_t desired_access =
    is_resource_transition ?
    ((flags >> FGFX_TRACE_RESOURCE_FLAG_DESIRED_ACCESS_SHIFT) &
     FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) : 0u;
  const uint32_t completed_access =
    is_resource_transition ?
    ((flags >> FGFX_TRACE_RESOURCE_FLAG_COMPLETED_ACCESS_SHIFT) &
     FGFX_TRACE_RESOURCE_FLAG_KIND_MASK) : 0u;

  fprintf(fp,
          "{\"raw\":%u,"
          "\"plan_dirty_overflow\":%s,"
          "\"plan_tile_overflow\":%s,"
          "\"plan_barrier_overflow\":%s,"
          "\"plan_pass_overflow\":%s,"
          "\"plan_fallback_surface_overflow\":%s,"
          "\"plan_synthetic_composite_overflow\":%s,"
          "\"pass_native\":%s,"
          "\"pass_software\":%s,"
          "\"pass_unsupported\":%s,"
          "\"pass_ordered_direct_software\":%s,"
          "\"pass_independent_prerender\":%s,"
          "\"pass_layer_fallback\":%s,"
          "\"fallback_cache_hint\":%u,"
          "\"fallback_cache_key_stable\":%s,"
          "\"resource_kind\":%u,"
          "\"resource_kind_name\":\"%s\","
          "\"resource_anonymous\":%s,"
          "\"desired_access\":%u,"
          "\"completed_access\":%u}",
          flags,
          is_plan_summary &&
          (flags & FGFX_TRACE_PLAN_FLAG_DIRTY_OVERFLOW) != 0u ?
            "true" : "false",
          is_plan_summary &&
          (flags & FGFX_TRACE_PLAN_FLAG_TILE_OVERFLOW) != 0u ?
            "true" : "false",
          is_plan_summary &&
          (flags & FGFX_TRACE_PLAN_FLAG_BARRIER_OVERFLOW) != 0u ?
            "true" : "false",
          is_plan_summary &&
          (flags & FGFX_TRACE_PLAN_FLAG_PASS_OVERFLOW) != 0u ?
            "true" : "false",
          is_plan_summary &&
          (flags & FGFX_TRACE_PLAN_FLAG_FALLBACK_SURFACE_OVERFLOW) != 0u ?
            "true" : "false",
          is_plan_summary &&
          (flags & FGFX_TRACE_PLAN_FLAG_SYNTHETIC_COMPOSITE_OVERFLOW) != 0u ?
            "true" : "false",
          is_pass_begin &&
          (flags & FGFX_TRACE_PASS_FLAG_NATIVE) != 0u ? "true" : "false",
          is_pass_begin &&
          (flags & FGFX_TRACE_PASS_FLAG_SOFTWARE) != 0u ? "true" : "false",
          is_pass_begin &&
          (flags & FGFX_TRACE_PASS_FLAG_UNSUPPORTED) != 0u ?
            "true" : "false",
          is_pass_begin &&
          (flags & FGFX_TRACE_PASS_FLAG_ORDERED_DIRECT_SOFTWARE) != 0u ?
            "true" : "false",
          is_pass_begin &&
          (flags & FGFX_TRACE_PASS_FLAG_INDEPENDENT_PRERENDER) != 0u ?
            "true" : "false",
          is_pass_begin &&
          (flags & FGFX_TRACE_PASS_FLAG_LAYER_FALLBACK) != 0u ?
            "true" : "false",
          is_fallback_surface ?
            (flags & FGFX_TRACE_FALLBACK_CACHE_HINT_MASK) : 0u,
          is_fallback_surface &&
          (flags & FGFX_TRACE_FALLBACK_CACHE_KEY_STABLE) != 0u ?
            "true" : "false",
          resource_kind,
          fgfx_scene_resource_flag_name((uint32_t)event->kind,
                                        resource_kind),
          (is_resource_access || is_resource_hazard ||
           is_resource_transition) &&
          (flags & FGFX_TRACE_RESOURCE_FLAG_ANONYMOUS) != 0u ?
            "true" : "false",
          desired_access,
          completed_access);
}

static void fgfx_scene_json_event(FILE *fp,
                                  const fgfx_trace_event_t *event)
{
  fprintf(fp,
          "{\"kind\":%u,\"kind_name\":\"%s\","
          "\"pass_index\":%u,\"op_index\":%u,"
          "\"count\":%u,\"command_kind\":%u,\"bounds\":",
          (uint32_t)event->kind,
          fgfx_scene_trace_kind_name((uint32_t)event->kind),
          event->pass_index, event->op_index,
          event->count, event->command_kind);
  fgfx_scene_json_rect(fp, event->bounds);
  fprintf(fp,
          ",\"pass_kind\":%u,\"pass_kind_name\":\"%s\","
          "\"outcome\":%u,\"outcome_name\":\"%s\","
          "\"fallback\":%u,\"fallback_name\":\"%s\","
          "\"barrier\":%u,\"barrier_name\":\"%s\","
          "\"backend_kind\":%u,\"backend_kind_name\":\"%s\","
          "\"cost\":",
          event->pass_kind,
          fgfx_scene_pass_kind_name(event->pass_kind),
          (uint32_t)event->outcome,
          fgfx_scene_outcome_name((uint32_t)event->outcome),
          event->fallback,
          fgfx_scene_fallback_name(event->fallback),
          (uint32_t)event->barrier,
          fgfx_scene_barrier_name((uint32_t)event->barrier),
          event->backend_kind,
          fgfx_scene_backend_kind_name(event->backend_kind));
  fgfx_scene_json_cost(fp, &event->cost);
  fprintf(fp, ",\"flags\":%u,\"flags_decoded\":", event->flags);
  fgfx_scene_json_flags_decoded(fp, event);
  fprintf(fp, "}");
}

static fgfx_status_t fgfx_scene_diag_finish(void)
{
  FILE *fp = fgfx_scene_diag_state.fp;
  size_t i;

  if (fp != NULL)
    {
      fprintf(fp,
              "{\n  \"version\": 1,\n  \"scene\": \"%s\",\n"
              "  \"profile\": \"%s\",\n  \"target\": {\"width\": %u,"
              " \"height\": %u, \"format\": \"RGBA8888\"},\n"
              "  \"implementation\": \"%s\",\n  \"plan\": {"
              "\"pass_count\": %u, \"backend_kind\": %u, \"cost\": ",
              fgfx_scene_diag_state.scene, fgfx_scene_diag_state.profile,
              fgfx_scene_diag_state.width, fgfx_scene_diag_state.height,
              fgfx_scene_diag_state.implementation,
              fgfx_scene_diag_state.stats.pass_count,
              fgfx_scene_diag_state.backend_kind);
      fgfx_scene_json_cost(fp, &fgfx_scene_diag_state.cost);
      fprintf(fp, ", \"stats\": ");
      fgfx_scene_json_stats(fp, &fgfx_scene_diag_state.stats);
      fprintf(fp, ", \"graph_stats\": ");
      if (fgfx_scene_diag_state.has_graph_stats)
        {
          fgfx_scene_json_graph_stats(fp, &fgfx_scene_diag_state.graph_stats);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, "},\n  \"schedule\": ");
      if (fgfx_scene_diag_state.has_schedule)
        {
          fgfx_scene_json_schedule(fp, &fgfx_scene_diag_state.schedule);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"chains\": ");
      if (fgfx_scene_diag_state.has_chains)
        {
          fgfx_scene_json_chains(fp, &fgfx_scene_diag_state.chains);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"islands\": ");
      if (fgfx_scene_diag_state.has_islands)
        {
          fgfx_scene_json_islands(fp, &fgfx_scene_diag_state.islands);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"chain_readiness\": ");
      if (fgfx_scene_diag_state.has_readiness)
        {
          fgfx_scene_json_chain_readiness(
              fp, &fgfx_scene_diag_state.readiness);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"resource_requirements\": ");
      if (fgfx_scene_diag_state.has_requirements)
        {
          fgfx_scene_json_resource_requirements(
              fp, &fgfx_scene_diag_state.requirements);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"island_resource_contracts\": ");
      if (fgfx_scene_diag_state.has_island_contracts)
        {
          fgfx_scene_json_island_resource_contracts(
              fp, &fgfx_scene_diag_state.island_contracts);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"capability_rules\": ");
      if (fgfx_scene_diag_state.has_capability_rules)
        {
          fgfx_scene_json_capability_rules(
              fp, &fgfx_scene_diag_state.capability_rules);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"cost_policy\": ");
      if (fgfx_scene_diag_state.has_cost_policy)
        {
          fgfx_scene_json_cost_policy(
              fp, &fgfx_scene_diag_state.cost_policy);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"dry_run_encode\": ");
      if (fgfx_scene_diag_state.has_dry_run_encode)
        {
          fgfx_scene_json_dry_run_encode(
              fp, &fgfx_scene_diag_state.dry_run_encode);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"abstract_command_lists\": ");
      if (fgfx_scene_diag_state.has_abstract_command_lists)
        {
          fgfx_scene_json_abstract_command_lists(
              fp, &fgfx_scene_diag_state.abstract_lists);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"command_list_splits\": ");
      if (fgfx_scene_diag_state.has_command_list_splits)
        {
          fgfx_scene_json_command_list_splits(
              fp, &fgfx_scene_diag_state.command_list_splits);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"encode_adapter\": ");
      if (fgfx_scene_diag_state.has_encode_adapter)
        {
          fgfx_scene_json_encode_adapter(
              fp, &fgfx_scene_diag_state.encode_adapter);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"fallback_placement\": ");
      if (fgfx_scene_diag_state.has_fallback_placement)
        {
          fgfx_scene_json_fallback_placement(
              fp, &fgfx_scene_diag_state.fallback_placement);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"fallback_workspace_budget\": ");
      if (fgfx_scene_diag_state.has_fallback_workspace_budget)
        {
          fgfx_scene_json_fallback_workspace_budget(
              fp, &fgfx_scene_diag_state.fallback_workspace_budget);
        }
      else
        {
          fprintf(fp, "null");
        }
      fprintf(fp, ",\n  \"selected_execution_manifest\": ");
      if (fgfx_scene_diag_state.has_backend_previews)
        {
          fgfx_scene_json_selected_execution_manifest(
              fp, &fgfx_scene_diag_state.backend_previews);
        }
      else
        {
          fgfx_scene_json_selected_execution_manifest(fp, NULL);
        }
      fprintf(fp, ",\n  \"backend_previews\": ");
      if (fgfx_scene_diag_state.has_backend_previews)
        {
          fgfx_scene_json_backend_previews(
              fp, &fgfx_scene_diag_state.backend_previews);
        }
      else
        {
          fprintf(fp, "[]");
        }
      fprintf(fp, ",\n  \"events\": [");
      for (i = 0; i < fgfx_scene_diag_state.event_count; i++)
        {
          fprintf(fp, "%s\n    ", i == 0 ? "" : ",");
          fgfx_scene_json_event(fp, &fgfx_scene_diag_state.events[i]);
        }
      fprintf(fp, "\n  ]\n}\n");
    }

  free(fgfx_scene_diag_state.events);
  fgfx_scene_schedule_diag_clear(&fgfx_scene_diag_state.schedule);
  fgfx_scene_chain_diag_clear(&fgfx_scene_diag_state.chains);
  fgfx_scene_island_diag_clear(&fgfx_scene_diag_state.islands);
  fgfx_scene_chain_readiness_diag_clear(&fgfx_scene_diag_state.readiness);
  fgfx_scene_resource_requirement_diag_clear(
      &fgfx_scene_diag_state.requirements);
  fgfx_scene_island_resource_contract_diag_clear(
      &fgfx_scene_diag_state.island_contracts);
  fgfx_scene_capability_rule_diag_clear(
      &fgfx_scene_diag_state.capability_rules);
  fgfx_scene_cost_policy_diag_clear(&fgfx_scene_diag_state.cost_policy);
  fgfx_scene_dry_run_encode_diag_clear(
      &fgfx_scene_diag_state.dry_run_encode);
  fgfx_scene_abstract_command_list_diag_clear(
      &fgfx_scene_diag_state.abstract_lists);
  fgfx_scene_command_list_split_diag_clear(
      &fgfx_scene_diag_state.command_list_splits);
  fgfx_scene_encode_adapter_diag_clear(
      &fgfx_scene_diag_state.encode_adapter);
  fgfx_scene_fallback_placement_diag_clear(
      &fgfx_scene_diag_state.fallback_placement);
  fgfx_scene_fallback_workspace_budget_diag_clear(
      &fgfx_scene_diag_state.fallback_workspace_budget);
  fgfx_scene_backend_preview_list_clear(
      &fgfx_scene_diag_state.backend_previews);
  fgfx_scene_diag_state.events = NULL;
  fgfx_scene_diag_state.active = false;
  return fgfx_scene_diag_state.status;
}

static fgfx_status_t fgfx_scene_run_diagnostics(
                                      fgfx_vector_scene_render_fn render,
                                      const char *scene,
                                      const char *profile,
                                      uint32_t width,
                                      uint32_t height,
                                      FILE *fp,
                                      const char *implementation)
{
  uint8_t *pixels = (uint8_t *)malloc((size_t)width * (size_t)height * 4u);
  fgfx_status_t render_status;
  fgfx_status_t diag_status;

  if (pixels == NULL)
    {
      return FGFX_ERR_NOMEM;
    }

  fgfx_scene_diag_begin(fp, scene, profile, width, height, implementation);
  render_status = render(pixels, width * 4u);
  diag_status = fgfx_scene_diag_finish();
  free(pixels);
  return render_status != FGFX_OK ? render_status : diag_status;
}
"""


def generate_clang_scenes(vectors: list[tuple[Path, dict]], output: Path) -> None:
    # 中文：scene dump 生成诊断 JSON 使用的宿主入口，不能调用真实 backend submit。
    # EN: Scene dump generation provides host diagnostics entrypoints and must
    #     not call real backend submit paths.
    lines = [
        "/* Generated by tools/fgfx_vector_codegen.py. Do not edit. */",
        "",
        "typedef fgfx_status_t (*fgfx_vector_scene_render_fn)(uint8_t *pixels, uint32_t stride);",
        "typedef fgfx_status_t (*fgfx_vector_scene_diagnostics_fn)(FILE *fp, const char *implementation);",
        "",
        "typedef struct",
        "{",
        "  const char *name;",
        "  const char *profile;",
        "  uint32_t width;",
        "  uint32_t height;",
        "  fgfx_vector_scene_render_fn render;",
        "  fgfx_vector_scene_diagnostics_fn diagnostics;",
        "} fgfx_vector_scene_info_t;",
        "",
        "static fgfx_color_t fgfx_scene_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a)",
        "{",
        "  fgfx_color_t color = {r, g, b, a};",
        "  return color;",
        "}",
        "",
    ]
    lines.extend(CLANG_SCENE_DIAG_HELPERS.strip().splitlines())
    lines.append("")

    render_names: list[tuple[str, str, str, str, int, int]] = []
    for path, vector in vectors:
        scene_name = vector.get("name", path.stem)
        profile = vector.get("profile", "unknown")
        render = f"fgfx_scene_render_{ident(scene_name)}"
        diag = f"fgfx_scene_diag_{ident(scene_name)}"
        render_names.append((scene_name, profile, render, diag, int(vector["target"]["width"]), int(vector["target"]["height"])))
        if "passes" in vector:
            lines.append(f"static fgfx_status_t {render}(uint8_t *pixels, uint32_t stride)")
            lines.append("{")
            emit_c_multipass_body(lines, vector, True, True, True)
            lines.append("  return FGFX_OK;")
            lines.append("}")
            lines.append("")
            lines.append(f"static fgfx_status_t {diag}(FILE *fp, const char *implementation)")
            lines.append("{")
            lines.append(f"  return fgfx_scene_run_diagnostics({render}, \"{scene_name}\",")
            lines.append(f"                                    \"{profile}\",")
            lines.append(f"                                    {int(vector['target']['width'])}u,")
            lines.append(f"                                    {int(vector['target']['height'])}u,")
            lines.append("                                    fp, implementation);")
            lines.append("}")
            lines.append("")
            continue
        target = vector["target"]
        width = int(target["width"])
        height = int(target["height"])
        has_depth = bool(target.get("depth", False))
        has_stencil = bool(target.get("stencil", False))
        resources = vector.get("resources", {})
        meshes = vector.get("meshes", {})
        vertex_arrays = vector.get("vertex_arrays", {})
        textures = vector.get("textures", {})
        materials = vector.get("materials", {})
        needs_default_mask = any(cmd.get("op") == "mask_blend" and
                                 cmd.get("mask") not in resources
                                 for cmd in vector["commands"])

        lines.append(f"static fgfx_status_t {render}(uint8_t *pixels, uint32_t stride)")
        lines.append("{")
        lines.append("  fgfx_surface_t target;")
        lines.append("  fgfx_display_list_t list;")
        lines.append("  fgfx_context_t ctx;")
        lines.append("  fgfx_status_t status;")
        lines.append("  size_t i;")
        if has_depth:
            lines.append(f"  float *depth = (float *)malloc(sizeof(float) * {width}u * {height}u);")
        else:
            lines.append("  float *depth = NULL;")
        if has_stencil:
            lines.append(f"  uint8_t *stencil = (uint8_t *)malloc({width}u * {height}u);")
        else:
            lines.append("  uint8_t *stencil = NULL;")
        if needs_default_mask:
            lines.append("  uint8_t mask_pixels[8u * 8u];")
            lines.append("  fgfx_surface_t mask;")
        if has_layers(vector):
            lines.append(f"  uint8_t *layer_pixels = (uint8_t *)malloc({width * height * 4 * 8}u);")
            lines.append("  fgfx_layer_workspace_t layer_workspace;")
        else:
            lines.append("  uint8_t *layer_pixels = NULL;")
        emit_c_resources(lines, resources)
        emit_c_meshes(lines, meshes)
        emit_c_vertex_arrays(lines, vertex_arrays)
        emit_c_textures(lines, textures)
        emit_c_materials(lines, materials, "fgfx_scene_rgba")
        lines.append("")
        lines.append("  if (pixels == NULL)")
        lines.append("    {")
        lines.append("      return FGFX_ERR_INVALID;")
        lines.append("    }")
        if has_depth:
            lines.append("  if (depth == NULL)")
            lines.append("    {")
            lines.append("      return FGFX_ERR_NOMEM;")
            lines.append("    }")
        if has_stencil:
            lines.append("  if (stencil == NULL)")
            lines.append("    {")
            if has_depth:
                lines.append("      free(depth);")
            lines.append("      return FGFX_ERR_NOMEM;")
            lines.append("    }")
        lines.append(f"  for (i = 0; i < {height}u; i++)")
        lines.append("    {")
        lines.append(f"      memset(pixels + i * stride, 0, {width}u * 4u);")
        lines.append("    }")
        if has_depth:
            lines.append(f"  for (i = 0; i < {width}u * {height}u; i++)")
            lines.append("    {")
            lines.append("      depth[i] = 1.0f;")
            lines.append("    }")
        if has_stencil:
            lines.append(f"  memset(stencil, 0, {width}u * {height}u);")
        if needs_default_mask:
            lines.append("  memset(mask_pixels, 255, sizeof(mask_pixels));")
            lines.append("  mask = (fgfx_surface_t){8, 8, 8, FGFX_FORMAT_A8, mask_pixels, NULL, 0, NULL, 0, 0};")
        lines.append(f"  target = (fgfx_surface_t){{{width}, {height}, stride, FGFX_FORMAT_RGBA8888, pixels,")
        lines.append(f"                            depth, {width if has_depth else 0},")
        lines.append(f"                            stencil, {width if has_stencil else 0}, 0}};")
        lines.append(f"  status = fgfx_display_list_init(&list, {len(vector['commands']) + 4});")
        lines.append("  if (status != FGFX_OK)")
        lines.append("    {")
        lines.append("      free(depth);")
        lines.append("      free(stencil);")
        lines.append("      return status;")
        lines.append("    }")

        for idx, command in enumerate(vector["commands"]):
            op = command["op"]
            if op == "push_state":
                lines.append("  status = fgfx_dl_push_state(&list);")
            elif op == "pop_state":
                lines.append("  status = fgfx_dl_pop_state(&list);")
            elif op == "clip_rect":
                r = command["rect"]
                lines.append(f"  status = fgfx_dl_clip_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}});")
            elif op == "set_transform":
                transform = f"state_transform_{idx}"
                lines.append(f"  fgfx_transform2d_t {transform} = {transform_c(command.get('transform'))};")
                lines.append(f"  status = fgfx_dl_set_transform(&list, {transform});")
            elif op == "concat_transform":
                transform = f"state_transform_{idx}"
                lines.append(f"  fgfx_transform2d_t {transform} = {transform_c(command.get('transform'))};")
                lines.append(f"  status = fgfx_dl_concat_transform(&list, {transform});")
            elif op == "reset_transform":
                lines.append("  status = fgfx_dl_reset_transform(&list);")
            elif op == "set_opacity":
                lines.append(f"  status = fgfx_dl_set_opacity(&list, {int(command['opacity'])});")
            elif op == "begin_layer":
                r = command["bounds"]
                lines.append(f"  status = fgfx_dl_begin_layer(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                               {int(command.get('opacity', 255))}, {blend_c(command.get('blend'))});")
            elif op == "end_layer":
                lines.append("  status = fgfx_dl_end_layer(&list);")
            elif op == "clear":
                lines.append(f"  status = fgfx_dl_clear(&list, {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')});")
            elif op == "fill_rect":
                r = command["rect"]
                lines.append(f"  status = fgfx_dl_fill_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                             {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')}, {blend_c(command.get('blend'))});")
            elif op == "stroke_rect":
                r = command["rect"]
                thickness = int(command.get("thickness", 1))
                lines.append(f"  status = fgfx_dl_stroke_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                               {thickness}, {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                               {blend_c(command.get('blend'))});")
            elif op == "stroke_rect_styled":
                r = command["rect"]
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  status = fgfx_dl_stroke_rect_styled(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                      &{style}, {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                      {blend_c(command.get('blend'))});")
            elif op == "fill_rounded_rect":
                r = command["rect"]
                radius = int(command.get("radius", 0))
                lines.append(f"  status = fgfx_dl_fill_rounded_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                       {radius}, {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                       {blend_c(command.get('blend'))});")
            elif op == "fill_rounded_rect_radii":
                r = command["rect"]
                lines.append(f"  status = fgfx_dl_fill_rounded_rect_radii(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                             {corner_radii_c(command.get('corner_radii'))},")
                lines.append(f"                                             {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                             {blend_c(command.get('blend'))});")
            elif op == "stroke_rounded_rect":
                r = command["rect"]
                radius = int(command.get("radius", 0))
                thickness = int(command.get("thickness", 1))
                lines.append(f"  status = fgfx_dl_stroke_rounded_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                         {radius}, {thickness}, {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                         {blend_c(command.get('blend'))});")
            elif op == "stroke_rounded_rect_radii":
                r = command["rect"]
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  status = fgfx_dl_stroke_rounded_rect_radii(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                               {corner_radii_c(command.get('corner_radii'))}, &{style},")
                lines.append(f"                                               {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                               {blend_c(command.get('blend'))});")
            elif op == "fill_ellipse":
                r = command["rect"]
                lines.append(f"  status = fgfx_dl_fill_ellipse(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                 {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')}, {blend_c(command.get('blend'))});")
            elif op == "stroke_ellipse":
                r = command["rect"]
                thickness = int(command.get("thickness", 1))
                lines.append(f"  status = fgfx_dl_stroke_ellipse(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                   {thickness}, {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                   {blend_c(command.get('blend'))});")
            elif op == "stroke_ellipse_styled":
                r = command["rect"]
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  status = fgfx_dl_stroke_ellipse_styled(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                         &{style}, {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                         {blend_c(command.get('blend'))});")
            elif op == "line":
                p0 = command["from"]
                p1 = command["to"]
                lines.append(f"  status = fgfx_dl_line(&list, {p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
                lines.append(f"                        {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')}, {blend_c(command.get('blend'))});")
            elif op == "line_styled":
                p0 = command["from"]
                p1 = command["to"]
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  status = fgfx_dl_line_styled(&list, {p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
                lines.append(f"                              &{style}, {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                              {blend_c(command.get('blend'))});")
            elif op == "gradient_rect":
                r = command["rect"]
                vertical = command.get("axis") == "vertical"
                lines.append(f"  status = fgfx_dl_gradient_rect(&list, (fgfx_rect_t){{{r[0]}, {r[1]}, {r[2]}, {r[3]}}},")
                lines.append(f"                                {color_c(command['from']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                {color_c(command['to']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                {'true' if vertical else 'false'}, {blend_c(command.get('blend'))});")
            elif op == "mask_blend":
                mr = command["mask_rect"]
                dr = command["dst_rect"]
                mask_var = resource_var(command["mask"]) if command.get("mask") in resources else "mask"
                lines.append(f"  status = fgfx_dl_mask_blend(&list, &{mask_var}, (fgfx_rect_t){{{mr[0]}, {mr[1]}, {mr[2]}, {mr[3]}}},")
                lines.append(f"                              (fgfx_rect_t){{{dr[0]}, {dr[1]}, {dr[2]}, {dr[3]}}},")
                lines.append(f"                              {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')}, {blend_c(command.get('blend'))});")
            elif op == "blit":
                sr = command["src_rect"]
                dr = command["dst_rect"]
                src = resource_var(command["src"])
                filter_name = "FGFX_FILTER_BILINEAR" if command.get("filter") == "bilinear" else "FGFX_FILTER_NEAREST"
                alpha = "FGFX_ALPHA_PREMULTIPLIED" if command.get("alpha_mode") == "premultiplied" else "FGFX_ALPHA_STRAIGHT"
                lines.append(f"  status = fgfx_dl_blit(&list, &{src}, (fgfx_rect_t){{{sr[0]}, {sr[1]}, {sr[2]}, {sr[3]}}},")
                lines.append(f"                        (fgfx_rect_t){{{dr[0]}, {dr[1]}, {dr[2]}, {dr[3]}}},")
                lines.append(f"                        {filter_name}, {blend_c(command.get('blend'))}, {alpha});")
            elif op == "blit_affine":
                sr = command["src_rect"]
                db = command["dst_bounds"]
                src = resource_var(command["src"])
                transform = f"transform_{idx}"
                filter_name = "FGFX_FILTER_BILINEAR" if command.get("filter") == "bilinear" else "FGFX_FILTER_NEAREST"
                alpha = "FGFX_ALPHA_PREMULTIPLIED" if command.get("alpha_mode") == "premultiplied" else "FGFX_ALPHA_STRAIGHT"
                lines.append(f"  fgfx_transform2d_t {transform} = {transform_c(command.get('dst_to_src'))};")
                lines.append(f"  status = fgfx_dl_blit_affine(&list, &{src}, (fgfx_rect_t){{{sr[0]}, {sr[1]}, {sr[2]}, {sr[3]}}},")
                lines.append(f"                               (fgfx_rect_t){{{db[0]}, {db[1]}, {db[2]}, {db[3]}}},")
                lines.append(f"                               {transform}, {filter_name},")
                lines.append(f"                               {blend_c(command.get('blend'))}, {alpha});")
            elif op == "fill_path":
                points = command["points"]
                arr = f"points_{idx}"
                lines.append(f"  fgfx_point_t {arr}[{len(points)}] = {{")
                for point in points:
                    lines.append(f"    {{{point[0]}, {point[1]}}},")
                lines.append("  };")
                lines.append(f"  status = fgfx_dl_fill_path(&list, {arr}, {len(points)},")
                lines.append(f"                            {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                            {blend_c(command.get('blend'))});")
            elif op == "stroke_path":
                points = command["points"]
                arr = f"points_{idx}"
                lines.append(f"  fgfx_point_t {arr}[{len(points)}] = {{")
                for point in points:
                    lines.append(f"    {{{point[0]}, {point[1]}}},")
                lines.append("  };")
                lines.append(f"  status = fgfx_dl_stroke_path(&list, {arr}, {len(points)}, {'true' if command.get('closed', False) else 'false'},")
                lines.append(f"                              {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                              {blend_c(command.get('blend'))});")
            elif op == "stroke_path_styled":
                points = command["points"]
                arr = f"points_{idx}"
                style = f"stroke_style_{idx}"
                lines.append(f"  fgfx_stroke_style_t {style} = {stroke_style_c(command.get('stroke_style'))};")
                lines.append(f"  fgfx_point_t {arr}[{len(points)}] = {{")
                for point in points:
                    lines.append(f"    {{{point[0]}, {point[1]}}},")
                lines.append("  };")
                lines.append(f"  status = fgfx_dl_stroke_path_styled(&list, {arr}, {len(points)}, {'true' if command.get('closed', False) else 'false'},")
                lines.append(f"                                     &{style}, {color_c(command['color']).replace('rgba', 'fgfx_scene_rgba')},")
                lines.append(f"                                     {blend_c(command.get('blend'))});")
            elif op == "draw_vertices":
                vertices = command["vertices"]
                arr = f"vertices_{idx}"
                state = emit_c_state(lines, command, str(idx))
                indices = command.get("indices", [])
                tex = resource_var(command["texture"]) if command.get("texture") else "NULL"
                lines.append(f"  fgfx_vertex_t {arr}[{len(vertices)}] = {{")
                for v in vertices:
                    lines.append(f"    {vertex_c(v)},")
                lines.append("  };")
                if indices:
                    idx_arr = f"indices_{idx}"
                    values = ", ".join(f"{int(v)}u" for v in indices)
                    lines.append(f"  uint32_t {idx_arr}[{len(indices)}] = {{{values}}};")
                else:
                    idx_arr = "NULL"
                if command_uses_transform3d(command):
                    transform = transform3d_c(lines, command, idx)
                    lines.append(f"  status = fgfx_dl_draw_vertices_transform_ex(&list, {primitive_c(command['primitive'])},")
                    lines.append(f"                                                {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
                    lines.append(f"                                                {'&' + tex if tex != 'NULL' else 'NULL'}, &{transform}, &{state});")
                else:
                    mvp = mvp_c(lines, command, idx)
                    lines.append(f"  status = fgfx_dl_draw_vertices_ex(&list, {primitive_c(command['primitive'])},")
                    lines.append(f"                                      {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
                    lines.append(f"                                      {'&' + tex if tex != 'NULL' else 'NULL'}, {mvp}, &{state});")
            elif op == "draw_mesh":
                state = emit_c_state(lines, command, str(idx))
                mesh = mesh_var(command["mesh"])
                tex = resource_var(command["texture"]) if command.get("texture") else "NULL"
                if command_uses_transform3d(command):
                    transform = transform3d_c(lines, command, idx)
                    lines.append(f"  status = fgfx_dl_draw_mesh_transform_ex(&list, &{mesh},")
                    lines.append(f"                                          {'&' + tex if tex != 'NULL' else 'NULL'}, &{transform}, &{state});")
                else:
                    mvp = mvp_c(lines, command, idx)
                    lines.append(f"  status = fgfx_dl_draw_mesh_ex(&list, &{mesh},")
                    lines.append(f"                                {'&' + tex if tex != 'NULL' else 'NULL'}, {mvp}, &{state});")
            elif op == "draw_vertices_material":
                vertices = command["vertices"]
                arr = f"vertices_{idx}"
                state = emit_c_state(lines, command, str(idx))
                indices = command.get("indices", [])
                mat = material_var(command["material"])
                lines.append(f"  fgfx_vertex_t {arr}[{len(vertices)}] = {{")
                for v in vertices:
                    lines.append(f"    {vertex_c(v)},")
                lines.append("  };")
                if indices:
                    idx_arr = f"indices_{idx}"
                    values = ", ".join(f"{int(v)}u" for v in indices)
                    lines.append(f"  uint32_t {idx_arr}[{len(indices)}] = {{{values}}};")
                else:
                    idx_arr = "NULL"
                if command_uses_transform3d(command):
                    transform = transform3d_c(lines, command, idx)
                    lines.append(f"  status = fgfx_dl_draw_vertices_material_transform_ex(&list, {primitive_c(command['primitive'])},")
                    lines.append(f"                                                          {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
                    lines.append(f"                                                          &{mat}, &{transform}, &{state});")
                else:
                    mvp = mvp_c(lines, command, idx)
                    lines.append(f"  status = fgfx_dl_draw_vertices_material_ex(&list, {primitive_c(command['primitive'])},")
                    lines.append(f"                                                {arr}, {len(vertices)}, {idx_arr}, {len(indices)},")
                    lines.append(f"                                                &{mat}, {mvp}, &{state});")
            elif op == "draw_mesh_material":
                state = emit_c_state(lines, command, str(idx))
                mesh = mesh_var(command["mesh"])
                mat = material_var(command["material"])
                if command_uses_transform3d(command):
                    transform = transform3d_c(lines, command, idx)
                    lines.append(f"  status = fgfx_dl_draw_mesh_material_transform_ex(&list, &{mesh},")
                    lines.append(f"                                                   &{mat}, &{transform}, &{state});")
                else:
                    mvp = mvp_c(lines, command, idx)
                    lines.append(f"  status = fgfx_dl_draw_mesh_material_ex(&list, &{mesh},")
                    lines.append(f"                                         &{mat}, {mvp}, &{state});")
            elif op in ("draw_vertex_array", "draw_vertex_array_material"):
                emit_c_multipass_command(lines, command, str(idx), resources, {},
                                         "fgfx_scene_rgba", True)
            else:
                raise ValueError(f"unsupported op {op} in {path}")
            lines.append("  if (status != FGFX_OK)")
            lines.append("    {")
            lines.append("      fgfx_display_list_deinit(&list);")
            lines.append("      free(depth);")
            lines.append("      free(stencil);")
            lines.append("      free(layer_pixels);")
            lines.append("      return status;")
            lines.append("    }")

        lines.append("  fgfx_context_init(&ctx);")
        lines.append("  fgfx_scene_diag_capture_plan(&target, &list);")
        if has_layers(vector):
            lines.append("  if (layer_pixels == NULL)")
            lines.append("    {")
            lines.append("      status = FGFX_ERR_NOMEM;")
            lines.append("    }")
            lines.append("  else")
            lines.append("    {")
            lines.append(f"      fgfx_layer_workspace_init(&layer_workspace, layer_pixels, {width * height * 4 * 8}u);")
            lines.append("      status = fgfx_context_render_with_workspace(&ctx, &list, &target,")
            lines.append("                                               &layer_workspace);")
            lines.append("    }")
        else:
            lines.append("  status = fgfx_context_render(&ctx, &list, &target);")
        lines.append("  fgfx_display_list_deinit(&list);")
        lines.append("  free(depth);")
        lines.append("  free(stencil);")
        lines.append("  free(layer_pixels);")
        lines.append("  return status;")
        lines.append("}")
        lines.append("")
        lines.append(f"static fgfx_status_t {diag}(FILE *fp, const char *implementation)")
        lines.append("{")
        lines.append(f"  return fgfx_scene_run_diagnostics({render}, \"{scene_name}\",")
        lines.append(f"                                    \"{profile}\",")
        lines.append(f"                                    {width}u, {height}u,")
        lines.append("                                    fp, implementation);")
        lines.append("}")
        lines.append("")

    lines.append("static const fgfx_vector_scene_info_t fgfx_vector_scene_table[] =")
    lines.append("{")
    for name, profile, render, diag, width, height in render_names:
        lines.append(f"  {{\"{name}\", \"{profile}\", {width}u, {height}u, {render}, {diag}}},")
    lines.append("};")
    lines.append("")
    lines.append("static size_t fgfx_vector_scene_count(void)")
    lines.append("{")
    lines.append("  return sizeof(fgfx_vector_scene_table) / sizeof(fgfx_vector_scene_table[0]);")
    lines.append("}")
    lines.append("")
    lines.append("static const fgfx_vector_scene_info_t *fgfx_vector_scene_info(size_t index)")
    lines.append("{")
    lines.append("  return index < fgfx_vector_scene_count() ? &fgfx_vector_scene_table[index] : NULL;")
    lines.append("}")
    lines.append("")
    lines.append("static int fgfx_vector_scene_find(const char *name)")
    lines.append("{")
    lines.append("  size_t i;")
    lines.append("  if (name == NULL)")
    lines.append("    {")
    lines.append("      return -1;")
    lines.append("    }")
    lines.append("  for (i = 0; i < fgfx_vector_scene_count(); i++)")
    lines.append("    {")
    lines.append("      if (strcmp(fgfx_vector_scene_table[i].name, name) == 0)")
    lines.append("        {")
    lines.append("          return (int)i;")
    lines.append("        }")
    lines.append("    }")
    lines.append("  return -1;")
    lines.append("}")
    lines.append("")
    lines.append("static fgfx_status_t fgfx_vector_scene_render(size_t index, uint8_t *pixels, uint32_t stride)")
    lines.append("{")
    lines.append("  const fgfx_vector_scene_info_t *info = fgfx_vector_scene_info(index);")
    lines.append("  return info == NULL ? FGFX_ERR_INVALID : info->render(pixels, stride);")
    lines.append("}")
    lines.append("")
    lines.append("static fgfx_status_t fgfx_vector_scene_diagnostics(size_t index, FILE *fp, const char *implementation)")
    lines.append("{")
    lines.append("  const fgfx_vector_scene_info_t *info = fgfx_vector_scene_info(index);")
    lines.append("  return info == NULL ? FGFX_ERR_INVALID : info->diagnostics(fp, implementation);")
    lines.append("}")
    lines.append("")
    output.write_text("\n".join(lines), encoding="utf-8")


RUST_SCENE_DIAG_HELPERS = r"""
#[derive(Clone, Debug)]
struct FgfxSceneScheduleDiag {
    pass_count: u32,
    dependencies: Vec<FrameGraphDependency>,
    steps: Vec<FrameGraphScheduleStep>,
    dependency_overflow: bool,
    schedule_overflow: bool,
    scratch_overflow: bool,
    cycle_detected: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneChainDiag {
    graph: bool,
    chains: Vec<CommandChain>,
    native_hardware_count: u32,
    software_fallback_count: u32,
    software_op_count: u32,
    unsupported_count: u32,
    fallback_surface_count: u32,
    synthetic_composite_count: u32,
    estimated_submit_count: u32,
    estimated_context_restart_count: u32,
    chain_overflow: bool,
    source_pass_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneIslandDiag {
    graph: bool,
    islands: Vec<CommandIsland>,
    native_island_count: u32,
    bridged_island_count: u32,
    bridged_fallback_count: u32,
    fallback_surface_count: u32,
    synthetic_composite_count: u32,
    barrier_count: u32,
    estimated_submit_count: u32,
    estimated_context_restart_count: u32,
    island_overflow: bool,
    chain_overflow: bool,
    source_plan_overflow: bool,
    fallback_surface_overflow: bool,
    synthetic_composite_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneChainReadinessDiag {
    graph: bool,
    items: Vec<CommandChainReadiness>,
    submit_candidate_count: u32,
    fallback_bridgeable_count: u32,
    needs_gpu_read_resource_count: u32,
    needs_gpu_write_target_count: u32,
    needs_upload_handle_count: u32,
    needs_barrier_count: u32,
    readback_risk_count: u32,
    unsupported_break_count: u32,
    command_capacity_pressure_count: u32,
    readiness_overflow: bool,
    chain_overflow: bool,
    source_plan_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneResourceRequirementDiag {
    graph: bool,
    items: Vec<ResourceRequirement>,
    gpu_read_resource_count: u32,
    gpu_write_target_count: u32,
    upload_handle_count: u32,
    barrier_count: u32,
    fallback_surface_count: u32,
    synthetic_composite_count: u32,
    readback_risk_count: u32,
    anonymous_count: u32,
    requirement_overflow: bool,
    readiness_overflow: bool,
    chain_overflow: bool,
    source_plan_overflow: bool,
    fallback_surface_overflow: bool,
    synthetic_composite_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneIslandResourceContractDiag {
    graph: bool,
    contracts: Vec<CommandIslandResourceContract>,
    requirements: Vec<CommandIslandResourceRequirement>,
    gpu_read_resource_count: u32,
    gpu_write_target_count: u32,
    upload_handle_count: u32,
    barrier_count: u32,
    fallback_surface_count: u32,
    synthetic_composite_count: u32,
    readback_risk_count: u32,
    anonymous_count: u32,
    bridge_satisfied_count: u32,
    submit_precondition_satisfied_count: u32,
    unassigned_requirement_count: u32,
    contract_overflow: bool,
    requirement_overflow: bool,
    source_requirement_overflow: bool,
    island_overflow: bool,
    chain_overflow: bool,
    source_plan_overflow: bool,
    fallback_bridge_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneCapabilityRuleDiag {
    graph: bool,
    rules: Vec<CapabilityRule>,
    native_supported_count: u32,
    soft_supported_count: u32,
    state_command_count: u32,
    planned_native_count: u32,
    planned_software_count: u32,
    planned_unsupported_count: u32,
    no_blocker_count: u32,
    profile_disabled_count: u32,
    op_unsupported_count: u32,
    source_format_unsupported_count: u32,
    target_format_unsupported_count: u32,
    blend_mode_unsupported_count: u32,
    state_not_encodable_count: u32,
    resource_not_encodable_count: u32,
    three_d_state_unsupported_count: u32,
    material_unsupported_count: u32,
    vertex_layout_unsupported_count: u32,
    validation_failed_count: u32,
    texture_feedback_unsupported_count: u32,
    command_list_unavailable_count: u32,
    rule_overflow: bool,
    source_pass_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneCostPolicyDiag {
    graph: bool,
    decisions: Vec<CostPolicyDecision>,
    accepted_count: u32,
    blocked_count: u32,
    role_excluded_count: u32,
    not_native_count: u32,
    not_submit_candidate_count: u32,
    missing_upload_handle_count: u32,
    barrier_required_count: u32,
    readback_risk_count: u32,
    fallback_bridge_required_count: u32,
    cost_submit_count: u32,
    cost_context_restart_count: u32,
    cost_target_switch_count: u32,
    cost_resource_bind_count: u32,
    cost_state_change_count: u32,
    cost_barrier_cache_ownership_count: u32,
    cost_fallback_allocation_count: u32,
    cost_fallback_composite_count: u32,
    cost_command_capacity_count: u32,
    readiness_overflow_count: u32,
    resource_requirement_overflow_count: u32,
    chain_overflow_count: u32,
    source_plan_overflow_count: u32,
    decision_overflow: bool,
    readiness_overflow: bool,
    requirement_overflow: bool,
    chain_overflow: bool,
    source_plan_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneDryRunEncodeDiag {
    graph: bool,
    items: Vec<DryRunEncodeItem>,
    encoded_count: u32,
    blocked_count: u32,
    skipped_count: u32,
    role_excluded_count: u32,
    not_native_count: u32,
    cost_policy_blocked_count: u32,
    missing_upload_handle_count: u32,
    barrier_required_count: u32,
    readback_risk_count: u32,
    fallback_bridge_required_count: u32,
    capability_blocker_count: u32,
    resource_requirement_blocker_count: u32,
    command_list_unavailable_count: u32,
    command_capacity_count: u32,
    state_not_encodable_count: u32,
    unsupported_op_count: u32,
    validation_failed_count: u32,
    source_overflow_count: u32,
    report_overflow_count: u32,
    estimated_command_count: u32,
    estimated_command_bytes: u32,
    item_overflow: bool,
    readiness_overflow: bool,
    requirement_overflow: bool,
    capability_rule_overflow: bool,
    cost_policy_overflow: bool,
    chain_overflow: bool,
    source_plan_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneAbstractCommandListDiag {
    graph: bool,
    lists: Vec<AbstractCommandList>,
    packets: Vec<AbstractCommandPacket>,
    ready_count: u32,
    blocked_count: u32,
    skipped_count: u32,
    ready_for_future_submit_count: u32,
    bind_target_count: u32,
    bind_resource_count: u32,
    barrier_count: u32,
    command_count: u32,
    fallback_surface_count: u32,
    fallback_composite_count: u32,
    readback_blocker_count: u32,
    estimated_packet_count: u32,
    estimated_packet_bytes: u32,
    role_excluded_count: u32,
    dry_run_not_encoded_count: u32,
    missing_upload_handle_count: u32,
    barrier_required_count: u32,
    readback_risk_count: u32,
    fallback_bridge_required_count: u32,
    capability_blocker_count: u32,
    resource_contract_blocker_count: u32,
    command_list_unavailable_count: u32,
    command_capacity_count: u32,
    source_overflow_count: u32,
    list_capacity_overflow_count: u32,
    packet_capacity_overflow_count: u32,
    list_overflow: bool,
    packet_overflow: bool,
    contract_overflow: bool,
    dry_run_overflow: bool,
    chain_overflow: bool,
    source_plan_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneCommandListSplitDiag {
    graph: bool,
    segments: Vec<CommandListSplitSegment>,
    ready_count: u32,
    blocked_count: u32,
    skipped_count: u32,
    ready_for_future_submit_count: u32,
    split_count: u32,
    continuation_count: u32,
    rebind_target_count: u32,
    rebind_resources_count: u32,
    bind_target_count: u32,
    bind_resource_count: u32,
    barrier_count: u32,
    command_count: u32,
    fallback_surface_count: u32,
    fallback_composite_count: u32,
    readback_blocker_count: u32,
    estimated_packet_count: u32,
    estimated_packet_bytes: u32,
    source_blocked_count: u32,
    source_skipped_count: u32,
    packet_capacity_split_count: u32,
    command_capacity_split_count: u32,
    barrier_capacity_split_count: u32,
    bind_capacity_split_count: u32,
    fallback_bridge_capacity_split_count: u32,
    byte_capacity_split_count: u32,
    invalid_policy_count: u32,
    source_overflow_count: u32,
    segment_capacity_overflow_count: u32,
    segment_overflow: bool,
    source_list_overflow: bool,
    source_packet_overflow: bool,
    source_contract_overflow: bool,
    source_dry_run_overflow: bool,
    source_chain_overflow: bool,
    source_plan_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneEncodeAdapterDiag {
    graph: bool,
    items: Vec<EncodeAdapterItem>,
    accepted_count: u32,
    blocked_count: u32,
    skipped_count: u32,
    ready_for_future_submit_count: u32,
    continuation_count: u32,
    rebind_target_count: u32,
    rebind_resources_count: u32,
    bind_target_count: u32,
    bind_resource_count: u32,
    barrier_count: u32,
    command_count: u32,
    fallback_surface_count: u32,
    fallback_composite_count: u32,
    readback_blocker_count: u32,
    estimated_packet_count: u32,
    estimated_packet_bytes: u32,
    source_blocked_count: u32,
    source_skipped_count: u32,
    missing_callback_count: u32,
    adapter_rejected_count: u32,
    unsupported_packet_count: u32,
    command_list_unavailable_count: u32,
    source_overflow_count: u32,
    report_capacity_overflow_count: u32,
    report_overflow: bool,
    source_list_overflow: bool,
    source_packet_overflow: bool,
    source_contract_overflow: bool,
    source_dry_run_overflow: bool,
    source_chain_overflow: bool,
    source_plan_overflow: bool,
    source_split_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneFallbackPlacementDiag {
    graph: bool,
    placements: Vec<FallbackPlacement>,
    non_fallback_chain_count: u32,
    ordered_direct_count: u32,
    independent_prerender_count: u32,
    bridged_prerender_count: u32,
    cache_reuse_candidate_count: u32,
    blocked_count: u32,
    bridgeable_count: u32,
    pre_renderable_count: u32,
    cacheable_count: u32,
    preserves_island_count: u32,
    estimated_temporary_bytes: u32,
    synthetic_composite_count: u32,
    role_excluded_count: u32,
    not_software_fallback_count: u32,
    ordered_dependency_count: u32,
    readback_required_count: u32,
    missing_fallback_surface_count: u32,
    missing_synthetic_composite_count: u32,
    bridge_target_mismatch_count: u32,
    workspace_capacity_count: u32,
    barrier_required_count: u32,
    resource_contract_blocker_count: u32,
    abstract_list_not_ready_count: u32,
    source_plan_overflow_count: u32,
    placement_capacity_overflow_count: u32,
    placement_overflow: bool,
    source_plan_overflow: bool,
    chain_overflow: bool,
    island_overflow: bool,
    requirement_overflow: bool,
    contract_overflow: bool,
    abstract_list_overflow: bool,
}

#[derive(Clone, Debug, Default)]
struct FgfxSceneFallbackWorkspaceBudgetDiag {
    graph: bool,
    items: Vec<FallbackWorkspaceBudgetItem>,
    fit_count: u32,
    blocked_count: u32,
    skipped_count: u32,
    over_budget_count: u32,
    bridgeable_count: u32,
    pre_renderable_count: u32,
    cacheable_count: u32,
    preserves_island_count: u32,
    estimated_temporary_bytes: u32,
    synthetic_composite_count: u32,
    ordered_direct_count: u32,
    not_workspace_candidate_count: u32,
    placement_blocked_count: u32,
    temporary_bytes_over_budget_count: u32,
    synthetic_composite_over_budget_count: u32,
    source_placement_overflow_count: u32,
    source_plan_overflow_count: u32,
    chain_overflow_count: u32,
    island_overflow_count: u32,
    requirement_overflow_count: u32,
    contract_overflow_count: u32,
    abstract_list_overflow_count: u32,
    report_capacity_overflow_count: u32,
    report_overflow: bool,
    source_placement_overflow: bool,
    source_plan_overflow: bool,
    chain_overflow: bool,
    island_overflow: bool,
    requirement_overflow: bool,
    contract_overflow: bool,
    abstract_list_overflow: bool,
}

#[derive(Clone, Debug)]
struct FgfxSceneBackendPreview {
    role: &'static str,
    name: &'static str,
    role_class: &'static str,
    draws_pixels: bool,
    encodes_commands: bool,
    records_diagnostics: bool,
    candidate_for_hardware_island: bool,
    graph: bool,
    ok: bool,
    status: i32,
    backend_kind: PlannedBackend,
    has_backend_kind: bool,
    stats: FramePlanStats,
    graph_stats: Option<FrameGraphPlanStats>,
    cost: CostEstimate,
    chains: FgfxSceneChainDiag,
    islands: FgfxSceneIslandDiag,
    readiness: FgfxSceneChainReadinessDiag,
    requirements: FgfxSceneResourceRequirementDiag,
    island_contracts: FgfxSceneIslandResourceContractDiag,
    capability_rules: FgfxSceneCapabilityRuleDiag,
    cost_policy: FgfxSceneCostPolicyDiag,
    dry_run_encode: FgfxSceneDryRunEncodeDiag,
    abstract_lists: FgfxSceneAbstractCommandListDiag,
    command_list_splits: FgfxSceneCommandListSplitDiag,
    encode_adapter: FgfxSceneEncodeAdapterDiag,
    fallback_placement: FgfxSceneFallbackPlacementDiag,
    fallback_workspace_budget: FgfxSceneFallbackWorkspaceBudgetDiag,
}

#[derive(Clone, Debug)]
struct FgfxSceneDiagState {
    implementation: String,
    scene: &'static str,
    profile: &'static str,
    width: u32,
    height: u32,
    stats: FramePlanStats,
    graph_stats: Option<FrameGraphPlanStats>,
    schedule: Option<FgfxSceneScheduleDiag>,
    chains: Option<FgfxSceneChainDiag>,
    islands: Option<FgfxSceneIslandDiag>,
    readiness: Option<FgfxSceneChainReadinessDiag>,
    requirements: Option<FgfxSceneResourceRequirementDiag>,
    island_contracts: Option<FgfxSceneIslandResourceContractDiag>,
    capability_rules: Option<FgfxSceneCapabilityRuleDiag>,
    cost_policy: Option<FgfxSceneCostPolicyDiag>,
    dry_run_encode: Option<FgfxSceneDryRunEncodeDiag>,
    abstract_lists: Option<FgfxSceneAbstractCommandListDiag>,
    command_list_splits: Option<FgfxSceneCommandListSplitDiag>,
    encode_adapter: Option<FgfxSceneEncodeAdapterDiag>,
    fallback_placement: Option<FgfxSceneFallbackPlacementDiag>,
    fallback_workspace_budget: Option<FgfxSceneFallbackWorkspaceBudgetDiag>,
    backend_previews: Vec<FgfxSceneBackendPreview>,
    cost: CostEstimate,
    backend_kind: PlannedBackend,
    events: Vec<TraceEvent>,
    error: Option<String>,
}

thread_local! {
    static FGFX_SCENE_DIAG_STATE: std::cell::RefCell<Option<FgfxSceneDiagState>> =
        std::cell::RefCell::new(None);
}

fn fgfx_scene_diag_begin(
    implementation: &str,
    scene: &'static str,
    profile: &'static str,
    width: u32,
    height: u32,
) {
    FGFX_SCENE_DIAG_STATE.with(|state| {
        *state.borrow_mut() = Some(FgfxSceneDiagState {
            implementation: implementation.to_string(),
            scene,
            profile,
            width,
            height,
            stats: FramePlanStats::default(),
            graph_stats: None,
            schedule: None,
            chains: None,
            islands: None,
            readiness: None,
            requirements: None,
            island_contracts: None,
            capability_rules: None,
            cost_policy: None,
            dry_run_encode: None,
            abstract_lists: None,
            command_list_splits: None,
            encode_adapter: None,
            fallback_placement: None,
            fallback_workspace_budget: None,
            backend_previews: Vec::new(),
            cost: CostEstimate::default(),
            backend_kind: PlannedBackend::Soft,
            events: Vec::new(),
            error: None,
        });
    });
}

fn fgfx_scene_cost_add(dst: &mut CostEstimate, src: &CostEstimate) {
    dst.cpu_cycles += src.cpu_cycles;
    dst.gpu_cycles += src.gpu_cycles;
    dst.bus_bytes_read += src.bus_bytes_read;
    dst.bus_bytes_written += src.bus_bytes_written;
    dst.submit_count += src.submit_count;
    dst.barrier_count += src.barrier_count;
    dst.temporary_bytes += src.temporary_bytes;
    dst.command_bytes += src.command_bytes;
    dst.cache_flush_bytes += src.cache_flush_bytes;
    dst.cache_invalidate_bytes += src.cache_invalidate_bytes;
    dst.quality_loss += src.quality_loss;
}

fn fgfx_scene_stats_add(dst: &mut FramePlanStats, src: &FramePlanStats) {
    dst.op_count += src.op_count;
    dst.native_ops += src.native_ops;
    dst.soft_ops += src.soft_ops;
    dst.unsupported_ops += src.unsupported_ops;
    dst.pass_count += src.pass_count;
    dst.fallback_independent += src.fallback_independent;
    dst.fallback_ordered_direct += src.fallback_ordered_direct;
    dst.fallback_readback += src.fallback_readback;
    dst.layer_pass_count += src.layer_pass_count;
    dst.layer_fallback_count += src.layer_fallback_count;
    dst.cacheable_fallback_count += src.cacheable_fallback_count;
    dst.resource_dependent_fallback_count += src.resource_dependent_fallback_count;
    dst.submit_count += src.submit_count;
    dst.barrier_count += src.barrier_count;
    dst.estimated_submit_count += src.estimated_submit_count;
    dst.estimated_barrier_count += src.estimated_barrier_count;
    dst.dirty_overflow |= src.dirty_overflow;
    dst.tile_overflow |= src.tile_overflow;
    dst.barrier_overflow |= src.barrier_overflow;
    dst.pass_overflow |= src.pass_overflow;
    dst.fallback_surface_count += src.fallback_surface_count;
    dst.synthetic_composite_count += src.synthetic_composite_count;
    dst.fallback_surface_overflow |= src.fallback_surface_overflow;
    dst.synthetic_composite_overflow |= src.synthetic_composite_overflow;
}

#[derive(Clone, Debug)]
struct FgfxScenePreviewBackend {
    name: &'static str,
    caps: Caps,
}

impl Backend for FgfxScenePreviewBackend {
    fn name(&self) -> &'static str {
        self.name
    }

    fn caps(&self) -> Caps {
        self.caps.clone()
    }

    fn estimate(&self, list: &DisplayList, target: &Surface, plan: &FramePlan) -> CostEstimate {
        let dirty_area = plan
            .dirty
            .rects
            .iter()
            .map(|rect| {
                let rect = rect.normalize();
                if rect.is_empty() {
                    0
                } else {
                    rect.w as u64 * rect.h as u64
                }
            })
            .sum::<u64>();
        let dirty_bytes = dirty_area * target.format.bytes_per_pixel() as u64;

        CostEstimate {
            gpu_cycles: list.commands.len() as u64 * 32 + dirty_area * 2,
            bus_bytes_read: dirty_bytes,
            bus_bytes_written: dirty_bytes,
            submit_count: if list.commands.is_empty() {
                0
            } else {
                plan.passes.len().max(1) as u32
            },
            barrier_count: plan.barriers.ops.len() as u32,
            temporary_bytes: plan.cost.temporary_bytes,
            command_bytes: list.commands.len() as u32 * 16,
            ..CostEstimate::default()
        }
    }

    fn render(&self, _list: &DisplayList, _target: &mut Surface) -> FgfxResult<Diagnostics> {
        Err(FgfxError::unsupported("backend preview does not render"))
    }
}

#[derive(Default)]
struct FgfxSceneNoopEncodeAdapter;

impl AbstractEncodeAdapter for FgfxSceneNoopEncodeAdapter {}

fn fgfx_scene_backend_preview_new(
    role: &'static str,
    name: &'static str,
    graph: bool,
) -> FgfxSceneBackendPreview {
    let (
        role_class,
        draws_pixels,
        encodes_commands,
        records_diagnostics,
        candidate_for_hardware_island,
    ) = fgfx_scene_backend_preview_semantics(role);
    FgfxSceneBackendPreview {
        role,
        name,
        role_class,
        draws_pixels,
        encodes_commands,
        records_diagnostics,
        candidate_for_hardware_island,
        graph,
        ok: true,
        status: 0,
        backend_kind: PlannedBackend::Soft,
        has_backend_kind: false,
        stats: FramePlanStats::default(),
        graph_stats: None,
        cost: CostEstimate::default(),
        chains: FgfxSceneChainDiag {
            graph,
            ..FgfxSceneChainDiag::default()
        },
        islands: FgfxSceneIslandDiag {
            graph,
            ..FgfxSceneIslandDiag::default()
        },
        readiness: FgfxSceneChainReadinessDiag {
            graph,
            ..FgfxSceneChainReadinessDiag::default()
        },
        requirements: FgfxSceneResourceRequirementDiag {
            graph,
            ..FgfxSceneResourceRequirementDiag::default()
        },
        island_contracts: FgfxSceneIslandResourceContractDiag {
            graph,
            ..FgfxSceneIslandResourceContractDiag::default()
        },
        capability_rules: FgfxSceneCapabilityRuleDiag {
            graph,
            ..FgfxSceneCapabilityRuleDiag::default()
        },
        cost_policy: FgfxSceneCostPolicyDiag {
            graph,
            ..FgfxSceneCostPolicyDiag::default()
        },
        dry_run_encode: FgfxSceneDryRunEncodeDiag {
            graph,
            ..FgfxSceneDryRunEncodeDiag::default()
        },
        abstract_lists: FgfxSceneAbstractCommandListDiag {
            graph,
            ..FgfxSceneAbstractCommandListDiag::default()
        },
        command_list_splits: FgfxSceneCommandListSplitDiag {
            graph,
            ..FgfxSceneCommandListSplitDiag::default()
        },
        encode_adapter: FgfxSceneEncodeAdapterDiag {
            graph,
            ..FgfxSceneEncodeAdapterDiag::default()
        },
        fallback_placement: FgfxSceneFallbackPlacementDiag {
            graph,
            ..FgfxSceneFallbackPlacementDiag::default()
        },
        fallback_workspace_budget: FgfxSceneFallbackWorkspaceBudgetDiag {
            graph,
            ..FgfxSceneFallbackWorkspaceBudgetDiag::default()
        },
    }
}

fn fgfx_scene_backend_preview_semantics(
    role: &str,
) -> (&'static str, bool, bool, bool, bool) {
    match role {
        "soft" => ("software_oracle", true, false, false, false),
        "trace" => ("diagnostics_recorder", false, false, true, false),
        "blitter2d" | "nemap" => (
            "command_encoder_scaffold",
            false,
            true,
            false,
            true,
        ),
        _ => ("unknown", false, false, false, false),
    }
}

fn fgfx_scene_backend_preview_set_backend_kind(
    preview: &mut FgfxSceneBackendPreview,
    backend_kind: PlannedBackend,
) {
    if !preview.has_backend_kind {
        preview.backend_kind = backend_kind;
        preview.has_backend_kind = true;
    } else if preview.backend_kind != backend_kind {
        preview.backend_kind = PlannedBackend::Mixed;
    }
}

fn fgfx_scene_dependencies_from_hazards(
    pass_count: usize,
    hazards: &FrameGraphHazardReport,
) -> Result<FrameGraphDependencyPlan, String> {
    if !hazards.hazards.is_empty() {
        return Err("frame graph hazards must be resolved before schedule diagnostics".to_string());
    }
    if hazards.overflow {
        return Err("frame graph hazard storage overflow".to_string());
    }
    if pass_count > u32::MAX as usize {
        return Err("frame graph schedule pass overflow".to_string());
    }

    let mut dependencies = FrameGraphDependencyPlan::new(hazards.accesses.len(), pass_count);
    for (access_index, access) in hazards.accesses.iter().enumerate() {
        if access.kind != FrameGraphAccessKind::SourceRead {
            continue;
        }
        let Some(producer_pass_index) = access.target_pass_index else {
            continue;
        };
        dependencies.dependencies.push(FrameGraphDependency {
            producer_pass_index,
            consumer_pass_index: access.pass_index,
            access_index: access_index as u32,
            command_kind: access.command_kind,
            resource_id: access.resource_id,
            generation: access.generation,
            anonymous: access.anonymous,
        });
    }
    dependencies.schedule.extend(0..pass_count as u32);
    Ok(dependencies)
}

fn fgfx_scene_diag_capture_chains_into(
    chains: &mut FgfxSceneChainDiag,
    islands: &mut FgfxSceneIslandDiag,
    readiness: &mut FgfxSceneChainReadinessDiag,
    requirements: &mut FgfxSceneResourceRequirementDiag,
    island_contracts: &mut FgfxSceneIslandResourceContractDiag,
    cost_policy: &mut FgfxSceneCostPolicyDiag,
    dry_run_encode: &mut FgfxSceneDryRunEncodeDiag,
    abstract_lists: &mut FgfxSceneAbstractCommandListDiag,
    command_list_splits: &mut FgfxSceneCommandListSplitDiag,
    encode_adapter: &mut FgfxSceneEncodeAdapterDiag,
    fallback_placement: &mut FgfxSceneFallbackPlacementDiag,
    fallback_workspace_budget: &mut FgfxSceneFallbackWorkspaceBudgetDiag,
    list: &DisplayList,
    plan: &FramePlan,
    target: &Surface,
    graph_pass_index: u32,
    graph: bool,
    allow_submit_candidates: bool,
) -> Result<(), String> {
    let mut chain_plan = list
        .build_command_chains_prepared(plan)
        .map_err(|error| error.to_string())?;
    for chain in &mut chain_plan.chains {
        chain.graph_pass_index = graph_pass_index;
    }
    let island_plan = chain_plan
        .build_islands_prepared(plan)
        .map_err(|error| error.to_string())?;
    let mut readiness_plan = chain_plan
        .build_readiness_prepared(plan, list, &island_plan)
        .map_err(|error| error.to_string())?;
    let requirement_manifest = chain_plan
        .build_resource_requirements_prepared(plan, list, &island_plan, &readiness_plan)
        .map_err(|error| error.to_string())?;
    let island_contract_plan = island_plan
        .build_resource_contracts_prepared(&chain_plan, &requirement_manifest)
        .map_err(|error| error.to_string())?;
    let mut policy = CostPolicy::conservative_default();
    policy.hardware_candidate = allow_submit_candidates;
    let policy_report = chain_plan
        .evaluate_cost_policy_prepared(&island_plan, &readiness_plan, &requirement_manifest, &policy)
        .map_err(|error| error.to_string())?;
    let capability_report = list
        .build_capability_rules_prepared(plan, target, graph_pass_index)
        .map_err(|error| error.to_string())?;
    let dry_run_report = chain_plan
        .dry_run_encode_prepared(
            &island_plan,
            &readiness_plan,
            &requirement_manifest,
            &capability_report,
            &policy_report,
        )
        .map_err(|error| error.to_string())?;
    let abstract_manifest = island_plan
        .build_abstract_command_lists_prepared(
            list,
            &chain_plan,
            &island_contract_plan,
            &dry_run_report,
        )
        .map_err(|error| error.to_string())?;
    let split_policy = CommandListCapacityPolicy::conservative_default();
    let split_plan = abstract_manifest
        .build_capacity_splits_prepared(&split_policy)
        .map_err(|error| error.to_string())?;
    let mut adapter = FgfxSceneNoopEncodeAdapter;
    let encode_adapter_report = abstract_manifest
        .encode_adapter_prepared(&split_plan, &mut adapter)
        .map_err(|error| error.to_string())?;
    let fallback_placement_plan = chain_plan
        .build_fallback_placements_prepared(
            plan,
            &island_plan,
            &requirement_manifest,
            &island_contract_plan,
            &abstract_manifest,
        )
        .map_err(|error| error.to_string())?;
    let workspace_budget_policy = FallbackWorkspaceBudgetPolicy::conservative_default();
    let workspace_budget_report = fallback_placement_plan
        .build_workspace_budget_prepared(&workspace_budget_policy)
        .map_err(|error| error.to_string())?;

    chains.graph |= graph;
    chains.native_hardware_count += chain_plan.native_hardware_count;
    chains.software_fallback_count += chain_plan.software_fallback_count;
    chains.software_op_count += chain_plan.software_op_count;
    chains.unsupported_count += chain_plan.unsupported_count;
    chains.fallback_surface_count += chain_plan.fallback_surface_count;
    chains.synthetic_composite_count += chain_plan.synthetic_composite_count;
    chains.estimated_submit_count += chain_plan.estimated_submit_count;
    chains.estimated_context_restart_count += chain_plan.estimated_context_restart_count;
    chains.chain_overflow |= chain_plan.chain_overflow;
    chains.source_pass_overflow |= chain_plan.source_pass_overflow;
    chains.chains.extend(chain_plan.chains);

    islands.graph |= graph;
    islands.native_island_count += island_plan.native_island_count;
    islands.bridged_island_count += island_plan.bridged_island_count;
    islands.bridged_fallback_count += island_plan.bridged_fallback_count;
    islands.fallback_surface_count += island_plan.fallback_surface_count;
    islands.synthetic_composite_count += island_plan.synthetic_composite_count;
    islands.barrier_count += island_plan.barrier_count;
    islands.estimated_submit_count += island_plan.estimated_submit_count;
    islands.estimated_context_restart_count += island_plan.estimated_context_restart_count;
    islands.island_overflow |= island_plan.island_overflow;
    islands.chain_overflow |= island_plan.chain_overflow;
    islands.source_plan_overflow |= island_plan.source_plan_overflow;
    islands.fallback_surface_overflow |= island_plan.fallback_surface_overflow;
    islands.synthetic_composite_overflow |= island_plan.synthetic_composite_overflow;
    islands.islands.extend(island_plan.islands);

    readiness.graph |= graph;
    readiness.readiness_overflow |= readiness_plan.readiness_overflow;
    readiness.chain_overflow |= readiness_plan.chain_overflow;
    readiness.source_plan_overflow |= readiness_plan.source_plan_overflow;
    for mut item in readiness_plan.items.drain(..) {
        if !allow_submit_candidates {
            item.submit_candidate = false;
        }
        if item.submit_candidate {
            readiness.submit_candidate_count += 1;
        }
        if item.fallback_bridgeable {
            readiness.fallback_bridgeable_count += 1;
        }
        if item.needs_gpu_read_resource {
            readiness.needs_gpu_read_resource_count += 1;
        }
        if item.needs_gpu_write_target {
            readiness.needs_gpu_write_target_count += 1;
        }
        if item.needs_upload_handle {
            readiness.needs_upload_handle_count += 1;
        }
        if item.needs_barrier {
            readiness.needs_barrier_count += 1;
        }
        if item.has_readback_risk {
            readiness.readback_risk_count += 1;
        }
        if item.break_detail == CommandChainBreakDetail::UnsupportedOp {
            readiness.unsupported_break_count += 1;
        }
        if item.cost_pressure.command_capacity > 0 {
            readiness.command_capacity_pressure_count += 1;
        }
        readiness.items.push(item);
    }

    requirements.graph |= graph;
    requirements.gpu_read_resource_count += requirement_manifest.gpu_read_resource_count;
    requirements.gpu_write_target_count += requirement_manifest.gpu_write_target_count;
    requirements.upload_handle_count += requirement_manifest.upload_handle_count;
    requirements.barrier_count += requirement_manifest.barrier_count;
    requirements.fallback_surface_count += requirement_manifest.fallback_surface_count;
    requirements.synthetic_composite_count += requirement_manifest.synthetic_composite_count;
    requirements.readback_risk_count += requirement_manifest.readback_risk_count;
    requirements.anonymous_count += requirement_manifest.anonymous_count;
    requirements.requirement_overflow |= requirement_manifest.requirement_overflow;
    requirements.readiness_overflow |= requirement_manifest.readiness_overflow;
    requirements.chain_overflow |= requirement_manifest.chain_overflow;
    requirements.source_plan_overflow |= requirement_manifest.source_plan_overflow;
    requirements.fallback_surface_overflow |= requirement_manifest.fallback_surface_overflow;
    requirements.synthetic_composite_overflow |= requirement_manifest.synthetic_composite_overflow;
    requirements.items.extend(requirement_manifest.items);

    island_contracts.graph |= graph;
    island_contracts.gpu_read_resource_count += island_contract_plan.gpu_read_resource_count;
    island_contracts.gpu_write_target_count += island_contract_plan.gpu_write_target_count;
    island_contracts.upload_handle_count += island_contract_plan.upload_handle_count;
    island_contracts.barrier_count += island_contract_plan.barrier_count;
    island_contracts.fallback_surface_count += island_contract_plan.fallback_surface_count;
    island_contracts.synthetic_composite_count += island_contract_plan.synthetic_composite_count;
    island_contracts.readback_risk_count += island_contract_plan.readback_risk_count;
    island_contracts.anonymous_count += island_contract_plan.anonymous_count;
    island_contracts.bridge_satisfied_count += island_contract_plan.bridge_satisfied_count;
    island_contracts.submit_precondition_satisfied_count +=
        island_contract_plan.submit_precondition_satisfied_count;
    island_contracts.unassigned_requirement_count +=
        island_contract_plan.unassigned_requirement_count;
    island_contracts.contract_overflow |= island_contract_plan.contract_overflow;
    island_contracts.requirement_overflow |= island_contract_plan.requirement_overflow;
    island_contracts.source_requirement_overflow |=
        island_contract_plan.source_requirement_overflow;
    island_contracts.island_overflow |= island_contract_plan.island_overflow;
    island_contracts.chain_overflow |= island_contract_plan.chain_overflow;
    island_contracts.source_plan_overflow |= island_contract_plan.source_plan_overflow;
    island_contracts.fallback_bridge_overflow |= island_contract_plan.fallback_bridge_overflow;
    island_contracts.contracts.extend(island_contract_plan.contracts);
    island_contracts.requirements.extend(island_contract_plan.requirements);

    cost_policy.graph |= graph;
    cost_policy.accepted_count += policy_report.accepted_count;
    cost_policy.blocked_count += policy_report.blocked_count;
    cost_policy.role_excluded_count += policy_report.role_excluded_count;
    cost_policy.not_native_count += policy_report.not_native_count;
    cost_policy.not_submit_candidate_count += policy_report.not_submit_candidate_count;
    cost_policy.missing_upload_handle_count += policy_report.missing_upload_handle_count;
    cost_policy.barrier_required_count += policy_report.barrier_required_count;
    cost_policy.readback_risk_count += policy_report.readback_risk_count;
    cost_policy.fallback_bridge_required_count += policy_report.fallback_bridge_required_count;
    cost_policy.cost_submit_count += policy_report.cost_submit_count;
    cost_policy.cost_context_restart_count += policy_report.cost_context_restart_count;
    cost_policy.cost_target_switch_count += policy_report.cost_target_switch_count;
    cost_policy.cost_resource_bind_count += policy_report.cost_resource_bind_count;
    cost_policy.cost_state_change_count += policy_report.cost_state_change_count;
    cost_policy.cost_barrier_cache_ownership_count +=
        policy_report.cost_barrier_cache_ownership_count;
    cost_policy.cost_fallback_allocation_count += policy_report.cost_fallback_allocation_count;
    cost_policy.cost_fallback_composite_count += policy_report.cost_fallback_composite_count;
    cost_policy.cost_command_capacity_count += policy_report.cost_command_capacity_count;
    cost_policy.readiness_overflow_count += policy_report.readiness_overflow_count;
    cost_policy.resource_requirement_overflow_count +=
        policy_report.resource_requirement_overflow_count;
    cost_policy.chain_overflow_count += policy_report.chain_overflow_count;
    cost_policy.source_plan_overflow_count += policy_report.source_plan_overflow_count;
    cost_policy.decision_overflow |= policy_report.decision_overflow;
    cost_policy.readiness_overflow |= policy_report.readiness_overflow;
    cost_policy.requirement_overflow |= policy_report.requirement_overflow;
    cost_policy.chain_overflow |= policy_report.chain_overflow;
    cost_policy.source_plan_overflow |= policy_report.source_plan_overflow;
    cost_policy.decisions.extend(policy_report.decisions);

    dry_run_encode.graph |= graph;
    dry_run_encode.encoded_count += dry_run_report.encoded_count;
    dry_run_encode.blocked_count += dry_run_report.blocked_count;
    dry_run_encode.skipped_count += dry_run_report.skipped_count;
    dry_run_encode.role_excluded_count += dry_run_report.role_excluded_count;
    dry_run_encode.not_native_count += dry_run_report.not_native_count;
    dry_run_encode.cost_policy_blocked_count += dry_run_report.cost_policy_blocked_count;
    dry_run_encode.missing_upload_handle_count += dry_run_report.missing_upload_handle_count;
    dry_run_encode.barrier_required_count += dry_run_report.barrier_required_count;
    dry_run_encode.readback_risk_count += dry_run_report.readback_risk_count;
    dry_run_encode.fallback_bridge_required_count +=
        dry_run_report.fallback_bridge_required_count;
    dry_run_encode.capability_blocker_count += dry_run_report.capability_blocker_count;
    dry_run_encode.resource_requirement_blocker_count +=
        dry_run_report.resource_requirement_blocker_count;
    dry_run_encode.command_list_unavailable_count +=
        dry_run_report.command_list_unavailable_count;
    dry_run_encode.command_capacity_count += dry_run_report.command_capacity_count;
    dry_run_encode.state_not_encodable_count += dry_run_report.state_not_encodable_count;
    dry_run_encode.unsupported_op_count += dry_run_report.unsupported_op_count;
    dry_run_encode.validation_failed_count += dry_run_report.validation_failed_count;
    dry_run_encode.source_overflow_count += dry_run_report.source_overflow_count;
    dry_run_encode.report_overflow_count += dry_run_report.report_overflow_count;
    dry_run_encode.estimated_command_count += dry_run_report.estimated_command_count;
    dry_run_encode.estimated_command_bytes += dry_run_report.estimated_command_bytes;
    dry_run_encode.item_overflow |= dry_run_report.item_overflow;
    dry_run_encode.readiness_overflow |= dry_run_report.readiness_overflow;
    dry_run_encode.requirement_overflow |= dry_run_report.requirement_overflow;
    dry_run_encode.capability_rule_overflow |= dry_run_report.capability_rule_overflow;
    dry_run_encode.cost_policy_overflow |= dry_run_report.cost_policy_overflow;
    dry_run_encode.chain_overflow |= dry_run_report.chain_overflow;
    dry_run_encode.source_plan_overflow |= dry_run_report.source_plan_overflow;
    dry_run_encode.items.extend(dry_run_report.items);

    abstract_lists.graph |= graph;
    abstract_lists.ready_count += abstract_manifest.ready_count;
    abstract_lists.blocked_count += abstract_manifest.blocked_count;
    abstract_lists.skipped_count += abstract_manifest.skipped_count;
    abstract_lists.ready_for_future_submit_count +=
        abstract_manifest.ready_for_future_submit_count;
    abstract_lists.bind_target_count += abstract_manifest.bind_target_count;
    abstract_lists.bind_resource_count += abstract_manifest.bind_resource_count;
    abstract_lists.barrier_count += abstract_manifest.barrier_count;
    abstract_lists.command_count += abstract_manifest.command_count;
    abstract_lists.fallback_surface_count += abstract_manifest.fallback_surface_count;
    abstract_lists.fallback_composite_count += abstract_manifest.fallback_composite_count;
    abstract_lists.readback_blocker_count += abstract_manifest.readback_blocker_count;
    abstract_lists.estimated_packet_count += abstract_manifest.estimated_packet_count;
    abstract_lists.estimated_packet_bytes += abstract_manifest.estimated_packet_bytes;
    abstract_lists.role_excluded_count += abstract_manifest.role_excluded_count;
    abstract_lists.dry_run_not_encoded_count += abstract_manifest.dry_run_not_encoded_count;
    abstract_lists.missing_upload_handle_count += abstract_manifest.missing_upload_handle_count;
    abstract_lists.barrier_required_count += abstract_manifest.barrier_required_count;
    abstract_lists.readback_risk_count += abstract_manifest.readback_risk_count;
    abstract_lists.fallback_bridge_required_count +=
        abstract_manifest.fallback_bridge_required_count;
    abstract_lists.capability_blocker_count += abstract_manifest.capability_blocker_count;
    abstract_lists.resource_contract_blocker_count +=
        abstract_manifest.resource_contract_blocker_count;
    abstract_lists.command_list_unavailable_count +=
        abstract_manifest.command_list_unavailable_count;
    abstract_lists.command_capacity_count += abstract_manifest.command_capacity_count;
    abstract_lists.source_overflow_count += abstract_manifest.source_overflow_count;
    abstract_lists.list_capacity_overflow_count +=
        abstract_manifest.list_capacity_overflow_count;
    abstract_lists.packet_capacity_overflow_count +=
        abstract_manifest.packet_capacity_overflow_count;
    abstract_lists.list_overflow |= abstract_manifest.list_overflow;
    abstract_lists.packet_overflow |= abstract_manifest.packet_overflow;
    abstract_lists.contract_overflow |= abstract_manifest.contract_overflow;
    abstract_lists.dry_run_overflow |= abstract_manifest.dry_run_overflow;
    abstract_lists.chain_overflow |= abstract_manifest.chain_overflow;
    abstract_lists.source_plan_overflow |= abstract_manifest.source_plan_overflow;
    abstract_lists.lists.extend(abstract_manifest.lists);
    abstract_lists.packets.extend(abstract_manifest.packets);

    command_list_splits.graph |= graph;
    command_list_splits.ready_count += split_plan.ready_count;
    command_list_splits.blocked_count += split_plan.blocked_count;
    command_list_splits.skipped_count += split_plan.skipped_count;
    command_list_splits.ready_for_future_submit_count +=
        split_plan.ready_for_future_submit_count;
    command_list_splits.split_count += split_plan.split_count;
    command_list_splits.continuation_count += split_plan.continuation_count;
    command_list_splits.rebind_target_count += split_plan.rebind_target_count;
    command_list_splits.rebind_resources_count += split_plan.rebind_resources_count;
    command_list_splits.bind_target_count += split_plan.bind_target_count;
    command_list_splits.bind_resource_count += split_plan.bind_resource_count;
    command_list_splits.barrier_count += split_plan.barrier_count;
    command_list_splits.command_count += split_plan.command_count;
    command_list_splits.fallback_surface_count += split_plan.fallback_surface_count;
    command_list_splits.fallback_composite_count += split_plan.fallback_composite_count;
    command_list_splits.readback_blocker_count += split_plan.readback_blocker_count;
    command_list_splits.estimated_packet_count += split_plan.estimated_packet_count;
    command_list_splits.estimated_packet_bytes += split_plan.estimated_packet_bytes;
    command_list_splits.source_blocked_count += split_plan.source_blocked_count;
    command_list_splits.source_skipped_count += split_plan.source_skipped_count;
    command_list_splits.packet_capacity_split_count += split_plan.packet_capacity_split_count;
    command_list_splits.command_capacity_split_count += split_plan.command_capacity_split_count;
    command_list_splits.barrier_capacity_split_count += split_plan.barrier_capacity_split_count;
    command_list_splits.bind_capacity_split_count += split_plan.bind_capacity_split_count;
    command_list_splits.fallback_bridge_capacity_split_count +=
        split_plan.fallback_bridge_capacity_split_count;
    command_list_splits.byte_capacity_split_count += split_plan.byte_capacity_split_count;
    command_list_splits.invalid_policy_count += split_plan.invalid_policy_count;
    command_list_splits.source_overflow_count += split_plan.source_overflow_count;
    command_list_splits.segment_capacity_overflow_count +=
        split_plan.segment_capacity_overflow_count;
    command_list_splits.segment_overflow |= split_plan.segment_overflow;
    command_list_splits.source_list_overflow |= split_plan.source_list_overflow;
    command_list_splits.source_packet_overflow |= split_plan.source_packet_overflow;
    command_list_splits.source_contract_overflow |= split_plan.source_contract_overflow;
    command_list_splits.source_dry_run_overflow |= split_plan.source_dry_run_overflow;
    command_list_splits.source_chain_overflow |= split_plan.source_chain_overflow;
    command_list_splits.source_plan_overflow |= split_plan.source_plan_overflow;
    command_list_splits.segments.extend(split_plan.segments);

    encode_adapter.graph |= graph;
    encode_adapter.accepted_count += encode_adapter_report.accepted_count;
    encode_adapter.blocked_count += encode_adapter_report.blocked_count;
    encode_adapter.skipped_count += encode_adapter_report.skipped_count;
    encode_adapter.ready_for_future_submit_count +=
        encode_adapter_report.ready_for_future_submit_count;
    encode_adapter.continuation_count += encode_adapter_report.continuation_count;
    encode_adapter.rebind_target_count += encode_adapter_report.rebind_target_count;
    encode_adapter.rebind_resources_count += encode_adapter_report.rebind_resources_count;
    encode_adapter.bind_target_count += encode_adapter_report.bind_target_count;
    encode_adapter.bind_resource_count += encode_adapter_report.bind_resource_count;
    encode_adapter.barrier_count += encode_adapter_report.barrier_count;
    encode_adapter.command_count += encode_adapter_report.command_count;
    encode_adapter.fallback_surface_count += encode_adapter_report.fallback_surface_count;
    encode_adapter.fallback_composite_count += encode_adapter_report.fallback_composite_count;
    encode_adapter.readback_blocker_count += encode_adapter_report.readback_blocker_count;
    encode_adapter.estimated_packet_count += encode_adapter_report.estimated_packet_count;
    encode_adapter.estimated_packet_bytes += encode_adapter_report.estimated_packet_bytes;
    encode_adapter.source_blocked_count += encode_adapter_report.source_blocked_count;
    encode_adapter.source_skipped_count += encode_adapter_report.source_skipped_count;
    encode_adapter.missing_callback_count += encode_adapter_report.missing_callback_count;
    encode_adapter.adapter_rejected_count += encode_adapter_report.adapter_rejected_count;
    encode_adapter.unsupported_packet_count += encode_adapter_report.unsupported_packet_count;
    encode_adapter.command_list_unavailable_count +=
        encode_adapter_report.command_list_unavailable_count;
    encode_adapter.source_overflow_count += encode_adapter_report.source_overflow_count;
    encode_adapter.report_capacity_overflow_count +=
        encode_adapter_report.report_capacity_overflow_count;
    encode_adapter.report_overflow |= encode_adapter_report.report_overflow;
    encode_adapter.source_list_overflow |= encode_adapter_report.source_list_overflow;
    encode_adapter.source_packet_overflow |= encode_adapter_report.source_packet_overflow;
    encode_adapter.source_contract_overflow |= encode_adapter_report.source_contract_overflow;
    encode_adapter.source_dry_run_overflow |= encode_adapter_report.source_dry_run_overflow;
    encode_adapter.source_chain_overflow |= encode_adapter_report.source_chain_overflow;
    encode_adapter.source_plan_overflow |= encode_adapter_report.source_plan_overflow;
    encode_adapter.source_split_overflow |= encode_adapter_report.source_split_overflow;
    encode_adapter.items.extend(encode_adapter_report.items);

    fallback_placement.graph |= graph;
    fallback_placement.non_fallback_chain_count +=
        fallback_placement_plan.non_fallback_chain_count;
    fallback_placement.ordered_direct_count += fallback_placement_plan.ordered_direct_count;
    fallback_placement.independent_prerender_count +=
        fallback_placement_plan.independent_prerender_count;
    fallback_placement.bridged_prerender_count +=
        fallback_placement_plan.bridged_prerender_count;
    fallback_placement.cache_reuse_candidate_count +=
        fallback_placement_plan.cache_reuse_candidate_count;
    fallback_placement.blocked_count += fallback_placement_plan.blocked_count;
    fallback_placement.bridgeable_count += fallback_placement_plan.bridgeable_count;
    fallback_placement.pre_renderable_count += fallback_placement_plan.pre_renderable_count;
    fallback_placement.cacheable_count += fallback_placement_plan.cacheable_count;
    fallback_placement.preserves_island_count += fallback_placement_plan.preserves_island_count;
    fallback_placement.estimated_temporary_bytes +=
        fallback_placement_plan.estimated_temporary_bytes;
    fallback_placement.synthetic_composite_count +=
        fallback_placement_plan.synthetic_composite_count;
    fallback_placement.role_excluded_count += fallback_placement_plan.role_excluded_count;
    fallback_placement.not_software_fallback_count +=
        fallback_placement_plan.not_software_fallback_count;
    fallback_placement.ordered_dependency_count +=
        fallback_placement_plan.ordered_dependency_count;
    fallback_placement.readback_required_count += fallback_placement_plan.readback_required_count;
    fallback_placement.missing_fallback_surface_count +=
        fallback_placement_plan.missing_fallback_surface_count;
    fallback_placement.missing_synthetic_composite_count +=
        fallback_placement_plan.missing_synthetic_composite_count;
    fallback_placement.bridge_target_mismatch_count +=
        fallback_placement_plan.bridge_target_mismatch_count;
    fallback_placement.workspace_capacity_count +=
        fallback_placement_plan.workspace_capacity_count;
    fallback_placement.barrier_required_count +=
        fallback_placement_plan.barrier_required_count;
    fallback_placement.resource_contract_blocker_count +=
        fallback_placement_plan.resource_contract_blocker_count;
    fallback_placement.abstract_list_not_ready_count +=
        fallback_placement_plan.abstract_list_not_ready_count;
    fallback_placement.source_plan_overflow_count +=
        fallback_placement_plan.source_plan_overflow_count;
    fallback_placement.placement_capacity_overflow_count +=
        fallback_placement_plan.placement_capacity_overflow_count;
    fallback_placement.placement_overflow |= fallback_placement_plan.placement_overflow;
    fallback_placement.source_plan_overflow |= fallback_placement_plan.source_plan_overflow;
    fallback_placement.chain_overflow |= fallback_placement_plan.chain_overflow;
    fallback_placement.island_overflow |= fallback_placement_plan.island_overflow;
    fallback_placement.requirement_overflow |= fallback_placement_plan.requirement_overflow;
    fallback_placement.contract_overflow |= fallback_placement_plan.contract_overflow;
    fallback_placement.abstract_list_overflow |= fallback_placement_plan.abstract_list_overflow;
    fallback_placement
        .placements
        .extend(fallback_placement_plan.placements);

    fallback_workspace_budget.graph |= graph;
    fallback_workspace_budget.fit_count += workspace_budget_report.fit_count;
    fallback_workspace_budget.blocked_count += workspace_budget_report.blocked_count;
    fallback_workspace_budget.skipped_count += workspace_budget_report.skipped_count;
    fallback_workspace_budget.over_budget_count += workspace_budget_report.over_budget_count;
    fallback_workspace_budget.bridgeable_count += workspace_budget_report.bridgeable_count;
    fallback_workspace_budget.pre_renderable_count += workspace_budget_report.pre_renderable_count;
    fallback_workspace_budget.cacheable_count += workspace_budget_report.cacheable_count;
    fallback_workspace_budget.preserves_island_count += workspace_budget_report.preserves_island_count;
    fallback_workspace_budget.estimated_temporary_bytes +=
        workspace_budget_report.estimated_temporary_bytes;
    fallback_workspace_budget.synthetic_composite_count +=
        workspace_budget_report.synthetic_composite_count;
    fallback_workspace_budget.ordered_direct_count +=
        workspace_budget_report.ordered_direct_count;
    fallback_workspace_budget.not_workspace_candidate_count +=
        workspace_budget_report.not_workspace_candidate_count;
    fallback_workspace_budget.placement_blocked_count +=
        workspace_budget_report.placement_blocked_count;
    fallback_workspace_budget.temporary_bytes_over_budget_count +=
        workspace_budget_report.temporary_bytes_over_budget_count;
    fallback_workspace_budget.synthetic_composite_over_budget_count +=
        workspace_budget_report.synthetic_composite_over_budget_count;
    fallback_workspace_budget.source_placement_overflow_count +=
        workspace_budget_report.source_placement_overflow_count;
    fallback_workspace_budget.source_plan_overflow_count +=
        workspace_budget_report.source_plan_overflow_count;
    fallback_workspace_budget.chain_overflow_count += workspace_budget_report.chain_overflow_count;
    fallback_workspace_budget.island_overflow_count += workspace_budget_report.island_overflow_count;
    fallback_workspace_budget.requirement_overflow_count +=
        workspace_budget_report.requirement_overflow_count;
    fallback_workspace_budget.contract_overflow_count +=
        workspace_budget_report.contract_overflow_count;
    fallback_workspace_budget.abstract_list_overflow_count +=
        workspace_budget_report.abstract_list_overflow_count;
    fallback_workspace_budget.report_capacity_overflow_count +=
        workspace_budget_report.report_capacity_overflow_count;
    fallback_workspace_budget.report_overflow |= workspace_budget_report.report_overflow;
    fallback_workspace_budget.source_placement_overflow |=
        workspace_budget_report.source_placement_overflow;
    fallback_workspace_budget.source_plan_overflow |= workspace_budget_report.source_plan_overflow;
    fallback_workspace_budget.chain_overflow |= workspace_budget_report.chain_overflow;
    fallback_workspace_budget.island_overflow |= workspace_budget_report.island_overflow;
    fallback_workspace_budget.requirement_overflow |= workspace_budget_report.requirement_overflow;
    fallback_workspace_budget.contract_overflow |= workspace_budget_report.contract_overflow;
    fallback_workspace_budget.abstract_list_overflow |=
        workspace_budget_report.abstract_list_overflow;
    fallback_workspace_budget.items.extend(workspace_budget_report.items);
    Ok(())
}

fn fgfx_scene_diag_capture_chains(
    state: &mut FgfxSceneDiagState,
    list: &DisplayList,
    plan: &FramePlan,
    target: &Surface,
    graph_pass_index: u32,
    graph: bool,
) -> Result<(), String> {
    let mut chains = state.chains.take().unwrap_or_default();
    let mut islands = state.islands.take().unwrap_or_default();
    let mut readiness = state.readiness.take().unwrap_or_default();
    let mut requirements = state.requirements.take().unwrap_or_default();
    let mut island_contracts = state.island_contracts.take().unwrap_or_default();
    let mut cost_policy = state.cost_policy.take().unwrap_or_default();
    let mut dry_run_encode = state.dry_run_encode.take().unwrap_or_default();
    let mut abstract_lists = state.abstract_lists.take().unwrap_or_default();
    let mut command_list_splits = state.command_list_splits.take().unwrap_or_default();
    let mut encode_adapter = state.encode_adapter.take().unwrap_or_default();
    let mut fallback_placement = state.fallback_placement.take().unwrap_or_default();
    let mut fallback_workspace_budget = state
        .fallback_workspace_budget
        .take()
        .unwrap_or_default();
    fgfx_scene_diag_capture_chains_into(
        &mut chains,
        &mut islands,
        &mut readiness,
        &mut requirements,
        &mut island_contracts,
        &mut cost_policy,
        &mut dry_run_encode,
        &mut abstract_lists,
        &mut command_list_splits,
        &mut encode_adapter,
        &mut fallback_placement,
        &mut fallback_workspace_budget,
        list,
        plan,
        target,
        graph_pass_index,
        graph,
        false,
    )?;
    state.chains = Some(chains);
    state.islands = Some(islands);
    state.readiness = Some(readiness);
    state.requirements = Some(requirements);
    state.island_contracts = Some(island_contracts);
    state.cost_policy = Some(cost_policy);
    state.dry_run_encode = Some(dry_run_encode);
    state.abstract_lists = Some(abstract_lists);
    state.command_list_splits = Some(command_list_splits);
    state.encode_adapter = Some(encode_adapter);
    state.fallback_placement = Some(fallback_placement);
    state.fallback_workspace_budget = Some(fallback_workspace_budget);
    Ok(())
}

fn fgfx_scene_capability_rule_diag_add_summary(
    diag: &mut FgfxSceneCapabilityRuleDiag,
    report: &CapabilityRuleReport,
) {
    diag.native_supported_count += report.native_supported_count;
    diag.soft_supported_count += report.soft_supported_count;
    diag.state_command_count += report.state_command_count;
    diag.planned_native_count += report.planned_native_count;
    diag.planned_software_count += report.planned_software_count;
    diag.planned_unsupported_count += report.planned_unsupported_count;
    diag.no_blocker_count += report.no_blocker_count;
    diag.profile_disabled_count += report.profile_disabled_count;
    diag.op_unsupported_count += report.op_unsupported_count;
    diag.source_format_unsupported_count += report.source_format_unsupported_count;
    diag.target_format_unsupported_count += report.target_format_unsupported_count;
    diag.blend_mode_unsupported_count += report.blend_mode_unsupported_count;
    diag.state_not_encodable_count += report.state_not_encodable_count;
    diag.resource_not_encodable_count += report.resource_not_encodable_count;
    diag.three_d_state_unsupported_count += report.three_d_state_unsupported_count;
    diag.material_unsupported_count += report.material_unsupported_count;
    diag.vertex_layout_unsupported_count += report.vertex_layout_unsupported_count;
    diag.validation_failed_count += report.validation_failed_count;
    diag.texture_feedback_unsupported_count += report.texture_feedback_unsupported_count;
    diag.command_list_unavailable_count += report.command_list_unavailable_count;
    diag.rule_overflow |= report.rule_overflow;
    diag.source_pass_overflow |= report.source_pass_overflow;
}

fn fgfx_scene_diag_capture_capability_rules_into(
    diag: &mut FgfxSceneCapabilityRuleDiag,
    list: &DisplayList,
    plan: &FramePlan,
    target: &Surface,
    graph_pass_index: u32,
    graph: bool,
) -> Result<(), String> {
    let report = list
        .build_capability_rules_prepared(plan, target, graph_pass_index)
        .map_err(|error| error.to_string())?;
    diag.graph |= graph;
    fgfx_scene_capability_rule_diag_add_summary(diag, &report);
    diag.rules.extend(report.rules);
    Ok(())
}

fn fgfx_scene_diag_capture_capability_rules(
    state: &mut FgfxSceneDiagState,
    list: &DisplayList,
    plan: &FramePlan,
    target: &Surface,
    graph_pass_index: u32,
    graph: bool,
) -> Result<(), String> {
    let mut rules = state.capability_rules.take().unwrap_or_default();
    fgfx_scene_diag_capture_capability_rules_into(
        &mut rules,
        list,
        plan,
        target,
        graph_pass_index,
        graph,
    )?;
    state.capability_rules = Some(rules);
    Ok(())
}

fn fgfx_scene_status_code(error: &FgfxError) -> i32 {
    error.status.c_code()
}

fn fgfx_scene_diag_capture_backend_preview_plan<B: Backend + ?Sized>(
    role: &'static str,
    name: &'static str,
    target: &Surface,
    list: &DisplayList,
    backend: &B,
) -> Result<FgfxSceneBackendPreview, String> {
    let mut preview = fgfx_scene_backend_preview_new(role, name, false);
    let plan = list.plan_for_backend(
        target,
        backend,
        TilePolicy::default(),
        FramePlanLimits::default(),
    );
    fgfx_scene_stats_add(&mut preview.stats, &plan.stats);
    fgfx_scene_cost_add(&mut preview.cost, &plan.cost);
    fgfx_scene_backend_preview_set_backend_kind(&mut preview, plan.backend_kind);
    fgfx_scene_diag_capture_chains_into(
        &mut preview.chains,
        &mut preview.islands,
        &mut preview.readiness,
        &mut preview.requirements,
        &mut preview.island_contracts,
        &mut preview.cost_policy,
        &mut preview.dry_run_encode,
        &mut preview.abstract_lists,
        &mut preview.command_list_splits,
        &mut preview.encode_adapter,
        &mut preview.fallback_placement,
        &mut preview.fallback_workspace_budget,
        list,
        &plan,
        target,
        0,
        false,
        preview.candidate_for_hardware_island,
    )?;
    fgfx_scene_diag_capture_capability_rules_into(
        &mut preview.capability_rules,
        list,
        &plan,
        target,
        0,
        false,
    )?;
    Ok(preview)
}

fn fgfx_scene_diag_capture_backend_preview_graph<B: Backend + ?Sized>(
    role: &'static str,
    name: &'static str,
    graph: &FrameGraph<'_>,
    backend: &B,
) -> Result<FgfxSceneBackendPreview, String> {
    let mut preview = fgfx_scene_backend_preview_new(role, name, true);
    let graph_plan = match graph.plan_for_backend_prepared(
        backend,
        TilePolicy::default(),
        FramePlanLimits::default(),
    ) {
        Ok(plan) => plan,
        Err(error) => {
            preview.ok = false;
            preview.status = fgfx_scene_status_code(&error);
            return Ok(preview);
        }
    };

    preview.graph_stats = Some(graph_plan.stats.clone());
    for (pass_index, pass_plan) in graph_plan.passes.iter().enumerate() {
        fgfx_scene_stats_add(&mut preview.stats, &pass_plan.plan.stats);
        fgfx_scene_cost_add(&mut preview.cost, &pass_plan.plan.cost);
        fgfx_scene_backend_preview_set_backend_kind(
            &mut preview,
            pass_plan.plan.backend_kind,
        );
        fgfx_scene_diag_capture_chains_into(
            &mut preview.chains,
            &mut preview.islands,
            &mut preview.readiness,
            &mut preview.requirements,
            &mut preview.island_contracts,
            &mut preview.cost_policy,
            &mut preview.dry_run_encode,
            &mut preview.abstract_lists,
            &mut preview.command_list_splits,
            &mut preview.encode_adapter,
            &mut preview.fallback_placement,
            &mut preview.fallback_workspace_budget,
            &graph.passes[pass_index].list,
            &pass_plan.plan,
            graph.passes[pass_index].target.surface_ref(),
            pass_index as u32,
            true,
            preview.candidate_for_hardware_island,
        )?;
        fgfx_scene_diag_capture_capability_rules_into(
            &mut preview.capability_rules,
            &graph.passes[pass_index].list,
            &pass_plan.plan,
            graph.passes[pass_index].target.surface_ref(),
            pass_index as u32,
            true,
        )?;
    }

    Ok(preview)
}

fn fgfx_scene_diag_capture_backend_previews_plan(
    state: &mut FgfxSceneDiagState,
    target: &Surface,
    list: &DisplayList,
) -> Result<(), String> {
    let trace_backend = TraceBackend::new(SoftBackend.caps());
    let trace_preview = FgfxScenePreviewBackend {
        name: "fgfx-preview-trace-rust",
        caps: trace_backend.caps(),
    };
    let blitter_caps = Blitter2dBackend::dma2d_like().caps();
    let blitter_preview = FgfxScenePreviewBackend {
        name: "fgfx-preview-blitter2d-rust",
        caps: blitter_caps,
    };
    let nemap_caps = NemapBackend::gfx_like().caps();
    let nemap_preview = FgfxScenePreviewBackend {
        name: "fgfx-preview-nemap-rust",
        caps: nemap_caps,
    };

    state.backend_previews.push(fgfx_scene_diag_capture_backend_preview_plan(
        "soft",
        "soft reference",
        target,
        list,
        &SoftBackend,
    )?);
    state.backend_previews.push(fgfx_scene_diag_capture_backend_preview_plan(
        "trace",
        "Trace diagnostics",
        target,
        list,
        &trace_preview,
    )?);
    state.backend_previews.push(fgfx_scene_diag_capture_backend_preview_plan(
        "blitter2d",
        "Blitter2D-like",
        target,
        list,
        &blitter_preview,
    )?);
    state.backend_previews.push(fgfx_scene_diag_capture_backend_preview_plan(
        "nemap",
        "nemap",
        target,
        list,
        &nemap_preview,
    )?);
    Ok(())
}

fn fgfx_scene_diag_capture_backend_previews_graph(
    state: &mut FgfxSceneDiagState,
    graph: &FrameGraph<'_>,
) -> Result<(), String> {
    let trace_backend = TraceBackend::new(SoftBackend.caps());
    let trace_preview = FgfxScenePreviewBackend {
        name: "fgfx-preview-trace-rust",
        caps: trace_backend.caps(),
    };
    let blitter_caps = Blitter2dBackend::dma2d_like().caps();
    let blitter_preview = FgfxScenePreviewBackend {
        name: "fgfx-preview-blitter2d-rust",
        caps: blitter_caps,
    };
    let nemap_caps = NemapBackend::gfx_like().caps();
    let nemap_preview = FgfxScenePreviewBackend {
        name: "fgfx-preview-nemap-rust",
        caps: nemap_caps,
    };

    state.backend_previews.push(fgfx_scene_diag_capture_backend_preview_graph(
        "soft",
        "soft reference",
        graph,
        &SoftBackend,
    )?);
    state.backend_previews.push(fgfx_scene_diag_capture_backend_preview_graph(
        "trace",
        "Trace diagnostics",
        graph,
        &trace_preview,
    )?);
    state.backend_previews.push(fgfx_scene_diag_capture_backend_preview_graph(
        "blitter2d",
        "Blitter2D-like",
        graph,
        &blitter_preview,
    )?);
    state.backend_previews.push(fgfx_scene_diag_capture_backend_preview_graph(
        "nemap",
        "nemap",
        graph,
        &nemap_preview,
    )?);
    Ok(())
}

fn fgfx_scene_diag_capture_plan(target: &Surface, list: &DisplayList) {
    FGFX_SCENE_DIAG_STATE.with(|cell| {
        let mut slot = cell.borrow_mut();
        let Some(state) = slot.as_mut() else {
            return;
        };
        if state.error.is_some() {
            return;
        }

        let plan = list.plan_for_backend(
            target,
            &SoftBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        );
        fgfx_scene_stats_add(&mut state.stats, &plan.stats);
        fgfx_scene_cost_add(&mut state.cost, &plan.cost);
        state.backend_kind = plan.backend_kind;
        if let Err(error) = fgfx_scene_diag_capture_chains(state, list, &plan, target, 0, false) {
            state.error = Some(error);
            return;
        }
        if let Err(error) =
            fgfx_scene_diag_capture_capability_rules(state, list, &plan, target, 0, false)
        {
            state.error = Some(error);
            return;
        }
        if let Err(error) = fgfx_scene_diag_capture_backend_previews_plan(state, target, list) {
            state.error = Some(error);
            return;
        }

        let trace_backend = TraceBackend::new(SoftBackend.caps());
        let mut trace = TraceLog::new(8192);
        if let Err(error) = trace_backend.encode_plan(list, target, &plan, &mut trace) {
            state.error = Some(error.to_string());
            return;
        }
        state.events.extend(trace.events);
    });
}

fn fgfx_scene_diag_capture_graph(graph: &FrameGraph<'_>) {
    FGFX_SCENE_DIAG_STATE.with(|cell| {
        let mut slot = cell.borrow_mut();
        let Some(state) = slot.as_mut() else {
            return;
        };
        if state.error.is_some() {
            return;
        }

        let graph_plan = match graph.plan_for_backend_prepared(
            &SoftBackend,
            TilePolicy::default(),
            FramePlanLimits::default(),
        ) {
            Ok(plan) => plan,
            Err(error) => {
                state.error = Some(error.to_string());
                return;
            }
        };

        for (pass_index, pass_plan) in graph_plan.passes.iter().enumerate() {
            fgfx_scene_stats_add(&mut state.stats, &pass_plan.plan.stats);
            fgfx_scene_cost_add(&mut state.cost, &pass_plan.plan.cost);
            state.backend_kind = pass_plan.plan.backend_kind;
            if let Err(error) = fgfx_scene_diag_capture_chains(
                state,
                &graph.passes[pass_index].list,
                &pass_plan.plan,
                graph.passes[pass_index].target.surface_ref(),
                pass_index as u32,
                true,
            ) {
                state.error = Some(error);
                return;
            }
            if let Err(error) = fgfx_scene_diag_capture_capability_rules(
                state,
                &graph.passes[pass_index].list,
                &pass_plan.plan,
                graph.passes[pass_index].target.surface_ref(),
                pass_index as u32,
                true,
            ) {
                state.error = Some(error);
                return;
            }
        }
        state.graph_stats = Some(graph_plan.stats.clone());

        let dependencies = match fgfx_scene_dependencies_from_hazards(
            graph_plan.passes.len(),
            &graph_plan.hazards,
        ) {
            Ok(dependencies) => dependencies,
            Err(error) => {
                state.error = Some(error);
                return;
            }
        };
        let schedule = match graph.build_schedule_prepared(&dependencies) {
            Ok(schedule) => schedule,
            Err(error) => {
                state.error = Some(error.to_string());
                return;
            }
        };
        state.schedule = Some(FgfxSceneScheduleDiag {
            pass_count: graph_plan.passes.len() as u32,
            dependencies: dependencies.dependencies,
            steps: schedule.steps,
            dependency_overflow: schedule.dependency_overflow,
            schedule_overflow: schedule.schedule_overflow,
            scratch_overflow: schedule.scratch_overflow,
            cycle_detected: schedule.cycle_detected,
        });
        if let Err(error) = fgfx_scene_diag_capture_backend_previews_graph(state, graph) {
            state.error = Some(error);
            return;
        }

        let trace_backend = TraceBackend::new(SoftBackend.caps());
        let mut trace = TraceLog::new(8192);
        if let Err(error) = trace_backend.encode_frame_graph_plan(
            graph,
            &graph_plan,
            &mut trace,
        ) {
            state.error = Some(error.to_string());
            return;
        }
        state.events.extend(trace.events);
    });
}

fn fgfx_backend_kind_id(kind: PlannedBackend) -> u32 {
    match kind {
        PlannedBackend::Soft => 0,
        PlannedBackend::Native => 1,
        PlannedBackend::Mixed => 2,
    }
}

fn fgfx_plan_outcome_id(outcome: PlanOutcome) -> u32 {
    match outcome {
        PlanOutcome::NativeHardware => 0,
        PlanOutcome::DecomposedHardware => 1,
        PlanOutcome::ConvertThenHardware => 2,
        PlanOutcome::SoftwareFallback => 3,
        PlanOutcome::SoftwareOp => 4,
        PlanOutcome::Unsupported => 5,
    }
}

fn fgfx_render_pass_kind_id(kind: RenderPassKind) -> u32 {
    match kind {
        RenderPassKind::Native => 0,
        RenderPassKind::Software => 1,
        RenderPassKind::Unsupported => 2,
    }
}

fn fgfx_fallback_kind_id(kind: FallbackKind) -> u32 {
    match kind {
        FallbackKind::None => 0,
        FallbackKind::OrderedDirectSoftware => 1,
        FallbackKind::IndependentPrerender => 2,
        FallbackKind::ReadbackRequired => 3,
    }
}

fn fgfx_command_chain_kind_id(kind: CommandChainKind) -> u32 {
    match kind {
        CommandChainKind::NativeHardware => 0,
        CommandChainKind::SoftwareFallback => 1,
        CommandChainKind::SoftwareOp => 2,
        CommandChainKind::Unsupported => 3,
    }
}

fn fgfx_command_chain_break_id(reason: CommandChainBreakReason) -> u32 {
    match reason {
        CommandChainBreakReason::None => 0,
        CommandChainBreakReason::OutcomeChange => 1,
        CommandChainBreakReason::FallbackKindChange => 2,
        CommandChainBreakReason::BarrierRequired => 3,
        CommandChainBreakReason::StateNotEncodable => 4,
        CommandChainBreakReason::SoftwareFallback => 5,
        CommandChainBreakReason::OrderedSoftware => 6,
        CommandChainBreakReason::Unsupported => 7,
        CommandChainBreakReason::SourcePlanOverflow => 8,
        CommandChainBreakReason::ChainCapacityOverflow => 9,
    }
}

fn fgfx_command_chain_break_detail_id(detail: CommandChainBreakDetail) -> u32 {
    match detail {
        CommandChainBreakDetail::None => 0,
        CommandChainBreakDetail::UnsupportedOp => 1,
        CommandChainBreakDetail::StateNotEncodable => 2,
        CommandChainBreakDetail::ResourceGenerationMismatch => 3,
        CommandChainBreakDetail::RequiresCpuReadback => 4,
        CommandChainBreakDetail::BarrierRequired => 5,
        CommandChainBreakDetail::TargetSwitch => 6,
        CommandChainBreakDetail::CommandCapacity => 7,
        CommandChainBreakDetail::FallbackWorkspaceShortage => 8,
        CommandChainBreakDetail::SemanticOrderDependency => 9,
    }
}

fn fgfx_command_island_break_id(reason: CommandIslandBreakReason) -> u32 {
    match reason {
        CommandIslandBreakReason::None => 0,
        CommandIslandBreakReason::OrderedSoftware => 1,
        CommandIslandBreakReason::ReadbackRequired => 2,
        CommandIslandBreakReason::BarrierRequired => 3,
        CommandIslandBreakReason::Unsupported => 4,
        CommandIslandBreakReason::MissingBridge => 5,
        CommandIslandBreakReason::FallbackOverflow => 6,
        CommandIslandBreakReason::ChainOverflow => 7,
        CommandIslandBreakReason::SourcePlanOverflow => 8,
        CommandIslandBreakReason::IslandCapacityOverflow => 9,
    }
}

fn fgfx_barrier_id(barrier: BarrierOp) -> u32 {
    match barrier {
        BarrierOp::WaitGpu => 0,
        BarrierOp::FlushCpu => 1,
        BarrierOp::InvalidateCpu => 2,
        BarrierOp::DisplaySync => 3,
        BarrierOp::OwnershipTransfer => 4,
    }
}

fn fgfx_trace_kind_id(kind: TraceEventKind) -> u32 {
    match kind {
        TraceEventKind::FrameBegin => 0,
        TraceEventKind::FrameEnd => 1,
        TraceEventKind::Caps => 2,
        TraceEventKind::PlanSummary => 3,
        TraceEventKind::PassBegin => 4,
        TraceEventKind::PassEnd => 5,
        TraceEventKind::Barrier => 6,
        TraceEventKind::OpEncode => 7,
        TraceEventKind::FallbackSurface => 8,
        TraceEventKind::SyntheticComposite => 9,
        TraceEventKind::UnsupportedOp => 10,
        TraceEventKind::Overflow => 11,
        TraceEventKind::ResourceAccess => 12,
        TraceEventKind::ResourceHazard => 13,
        TraceEventKind::ResourceTransition => 14,
    }
}

fn fgfx_trace_kind_name_id(value: u32) -> &'static str {
    match value {
        0 => "frame_begin",
        1 => "frame_end",
        2 => "caps",
        3 => "plan_summary",
        4 => "pass_begin",
        5 => "pass_end",
        6 => "barrier",
        7 => "op_encode",
        8 => "fallback_surface",
        9 => "synthetic_composite",
        10 => "unsupported_op",
        11 => "overflow",
        12 => "resource_access",
        13 => "resource_hazard",
        14 => "resource_transition",
        _ => "unknown",
    }
}

fn fgfx_pass_kind_name_id(value: u32) -> &'static str {
    match value {
        0 => "native",
        1 => "software",
        2 => "unsupported",
        _ => "unknown",
    }
}

fn fgfx_outcome_name_id(value: u32) -> &'static str {
    match value {
        0 => "native_hardware",
        1 => "decomposed_hardware",
        2 => "convert_then_hardware",
        3 => "software_fallback",
        4 => "software_op",
        5 => "unsupported",
        _ => "unknown",
    }
}

fn fgfx_fallback_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "ordered_direct_software",
        2 => "independent_prerender",
        3 => "readback_required",
        _ => "unknown",
    }
}

fn fgfx_command_chain_kind_name_id(value: u32) -> &'static str {
    match value {
        0 => "native_hardware",
        1 => "software_fallback",
        2 => "software_op",
        3 => "unsupported",
        _ => "unknown",
    }
}

fn fgfx_command_chain_break_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "outcome_change",
        2 => "fallback_kind_change",
        3 => "barrier_required",
        4 => "state_not_encodable",
        5 => "software_fallback",
        6 => "ordered_software",
        7 => "unsupported",
        8 => "source_plan_overflow",
        9 => "chain_capacity_overflow",
        _ => "unknown",
    }
}

fn fgfx_command_chain_break_detail_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "unsupported_op",
        2 => "state_not_encodable",
        3 => "resource_generation_mismatch",
        4 => "requires_cpu_readback",
        5 => "barrier_required",
        6 => "target_switch",
        7 => "command_capacity",
        8 => "fallback_workspace_shortage",
        9 => "semantic_order_dependency",
        _ => "unknown",
    }
}

fn fgfx_command_island_break_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "ordered_software",
        2 => "readback_required",
        3 => "barrier_required",
        4 => "unsupported",
        5 => "missing_bridge",
        6 => "fallback_overflow",
        7 => "chain_overflow",
        8 => "source_plan_overflow",
        9 => "island_capacity_overflow",
        _ => "unknown",
    }
}

fn fgfx_barrier_name_id(value: u32) -> &'static str {
    match value {
        0 => "wait_gpu",
        1 => "flush_cpu",
        2 => "invalidate_cpu",
        3 => "display_sync",
        4 => "ownership_transfer",
        _ => "unknown",
    }
}

fn fgfx_backend_kind_name_id(value: u32) -> &'static str {
    match value {
        0 => "soft",
        1 => "native",
        2 => "mixed",
        _ => "unknown",
    }
}

fn fgfx_resource_flag_name(kind: TraceEventKind, value: u32) -> &'static str {
    match kind {
        TraceEventKind::ResourceAccess => match value {
            TRACE_RESOURCE_ACCESS_TARGET_WRITE => "target_write",
            TRACE_RESOURCE_ACCESS_SOURCE_READ => "source_read",
            _ => "unknown",
        },
        TraceEventKind::ResourceHazard => match value {
            TRACE_RESOURCE_HAZARD_SAME_PASS_FEEDBACK => "same_pass_feedback",
            TRACE_RESOURCE_HAZARD_FUTURE_PASS_READ => "future_pass_read",
            TRACE_RESOURCE_HAZARD_STALE_GENERATION => "stale_generation",
            TRACE_RESOURCE_HAZARD_OVERFLOW => "overflow",
            _ => "unknown",
        },
        _ => "none",
    }
}

fn fgfx_json_flags_decoded(kind: TraceEventKind, flags: u32) -> String {
    let is_plan_summary = kind == TraceEventKind::PlanSummary;
    let is_pass_begin = kind == TraceEventKind::PassBegin;
    let is_fallback_surface = kind == TraceEventKind::FallbackSurface;
    let is_resource_access = kind == TraceEventKind::ResourceAccess;
    let is_resource_hazard = kind == TraceEventKind::ResourceHazard;
    let is_resource_transition = kind == TraceEventKind::ResourceTransition;
    let resource_kind = if is_resource_access || is_resource_hazard {
        flags & TRACE_RESOURCE_FLAG_KIND_MASK
    } else {
        0
    };
    let desired_access = if is_resource_transition {
        (flags >> TRACE_RESOURCE_FLAG_DESIRED_ACCESS_SHIFT) & TRACE_RESOURCE_FLAG_KIND_MASK
    } else {
        0
    };
    let completed_access = if is_resource_transition {
        (flags >> TRACE_RESOURCE_FLAG_COMPLETED_ACCESS_SHIFT) & TRACE_RESOURCE_FLAG_KIND_MASK
    } else {
        0
    };
    format!(
        "{{\"raw\":{},\"plan_dirty_overflow\":{},\"plan_tile_overflow\":{},\
         \"plan_barrier_overflow\":{},\"plan_pass_overflow\":{},\
         \"plan_fallback_surface_overflow\":{},\
         \"plan_synthetic_composite_overflow\":{},\"pass_native\":{},\
         \"pass_software\":{},\"pass_unsupported\":{},\
         \"pass_ordered_direct_software\":{},\"pass_independent_prerender\":{},\
         \"pass_layer_fallback\":{},\"fallback_cache_hint\":{},\
         \"fallback_cache_key_stable\":{},\"resource_kind\":{},\
         \"resource_kind_name\":\"{}\",\"resource_anonymous\":{},\
         \"desired_access\":{},\"completed_access\":{}}}",
        flags,
        is_plan_summary && flags & TRACE_PLAN_FLAG_DIRTY_OVERFLOW != 0,
        is_plan_summary && flags & TRACE_PLAN_FLAG_TILE_OVERFLOW != 0,
        is_plan_summary && flags & TRACE_PLAN_FLAG_BARRIER_OVERFLOW != 0,
        is_plan_summary && flags & TRACE_PLAN_FLAG_PASS_OVERFLOW != 0,
        is_plan_summary && flags & TRACE_PLAN_FLAG_FALLBACK_SURFACE_OVERFLOW != 0,
        is_plan_summary && flags & TRACE_PLAN_FLAG_SYNTHETIC_COMPOSITE_OVERFLOW != 0,
        is_pass_begin && flags & TRACE_PASS_FLAG_NATIVE != 0,
        is_pass_begin && flags & TRACE_PASS_FLAG_SOFTWARE != 0,
        is_pass_begin && flags & TRACE_PASS_FLAG_UNSUPPORTED != 0,
        is_pass_begin && flags & TRACE_PASS_FLAG_ORDERED_DIRECT_SOFTWARE != 0,
        is_pass_begin && flags & TRACE_PASS_FLAG_INDEPENDENT_PRERENDER != 0,
        is_pass_begin && flags & TRACE_PASS_FLAG_LAYER_FALLBACK != 0,
        if is_fallback_surface {
            flags & TRACE_FALLBACK_CACHE_HINT_MASK
        } else {
            0
        },
        is_fallback_surface && flags & TRACE_FALLBACK_CACHE_KEY_STABLE != 0,
        resource_kind,
        fgfx_resource_flag_name(kind, resource_kind),
        (is_resource_access || is_resource_hazard || is_resource_transition)
            && flags & TRACE_RESOURCE_FLAG_ANONYMOUS != 0,
        desired_access,
        completed_access
    )
}

fn fgfx_json_cost(cost: &CostEstimate) -> String {
    format!(
        "{{\"cpu_cycles\":{},\"gpu_cycles\":{},\"bus_bytes_read\":{},\
         \"bus_bytes_written\":{},\"submit_count\":{},\"barrier_count\":{},\
         \"temporary_bytes\":{},\"command_bytes\":{},\"cache_flush_bytes\":{},\
         \"cache_invalidate_bytes\":{},\"quality_loss\":{}}}",
        cost.cpu_cycles,
        cost.gpu_cycles,
        cost.bus_bytes_read,
        cost.bus_bytes_written,
        cost.submit_count,
        cost.barrier_count,
        cost.temporary_bytes,
        cost.command_bytes,
        cost.cache_flush_bytes,
        cost.cache_invalidate_bytes,
        cost.quality_loss
    )
}

fn fgfx_json_rect(rect: Rect) -> String {
    format!(
        "{{\"x\":{},\"y\":{},\"w\":{},\"h\":{}}}",
        rect.x, rect.y, rect.w, rect.h
    )
}

fn fgfx_json_stats(stats: &FramePlanStats) -> String {
    format!(
        "{{\"op_count\":{},\"native_ops\":{},\"soft_ops\":{},\
         \"unsupported_ops\":{},\"pass_count\":{},\"fallback_independent\":{},\
         \"fallback_ordered_direct\":{},\"fallback_readback\":{},\
         \"layer_pass_count\":{},\"layer_fallback_count\":{},\
         \"fallback_surface_count\":{},\"synthetic_composite_count\":{},\
         \"cacheable_fallback_count\":{},\"resource_dependent_fallback_count\":{},\
         \"submit_count\":{},\"barrier_count\":{},\"estimated_submit_count\":{},\
         \"estimated_barrier_count\":{},\"dirty_overflow\":{},\
         \"tile_overflow\":{},\"barrier_overflow\":{},\"pass_overflow\":{},\
         \"fallback_surface_overflow\":{},\"synthetic_composite_overflow\":{}}}",
        stats.op_count,
        stats.native_ops,
        stats.soft_ops,
        stats.unsupported_ops,
        stats.pass_count,
        stats.fallback_independent,
        stats.fallback_ordered_direct,
        stats.fallback_readback,
        stats.layer_pass_count,
        stats.layer_fallback_count,
        stats.fallback_surface_count,
        stats.synthetic_composite_count,
        stats.cacheable_fallback_count,
        stats.resource_dependent_fallback_count,
        stats.submit_count,
        stats.barrier_count,
        stats.estimated_submit_count,
        stats.estimated_barrier_count,
        stats.dirty_overflow,
        stats.tile_overflow,
        stats.barrier_overflow,
        stats.pass_overflow,
        stats.fallback_surface_overflow,
        stats.synthetic_composite_overflow
    )
}

fn fgfx_json_graph_stats(stats: &FrameGraphPlanStats) -> String {
    format!(
        "{{\"pass_count\":{},\"planned_pass_count\":{},\"rendered_pass_count\":{},\
         \"feedback_read_count\":{},\"generation_sync_count\":{},\
         \"validation_failure_count\":{},\"barrier_count\":{},\"submit_count\":{},\
         \"fallback_surface_count\":{},\"synthetic_composite_count\":{},\
         \"resource_read_count\":{},\"resource_write_count\":{},\
         \"same_pass_feedback_count\":{},\"future_feedback_count\":{},\
         \"stale_feedback_count\":{},\"anonymous_feedback_count\":{},\
         \"hazard_count\":{},\"graph_barrier_count\":{},\
         \"resource_transition_count\":{},\"cost\":{},\"dirty_overflow\":{},\
         \"tile_overflow\":{},\"barrier_overflow\":{},\"pass_overflow\":{},\
         \"fallback_surface_overflow\":{},\"synthetic_composite_overflow\":{},\
         \"hazard_overflow\":{},\"graph_barrier_overflow\":{}}}",
        stats.pass_count,
        stats.planned_pass_count,
        stats.rendered_pass_count,
        stats.feedback_read_count,
        stats.generation_sync_count,
        stats.validation_failure_count,
        stats.barrier_count,
        stats.submit_count,
        stats.fallback_surface_count,
        stats.synthetic_composite_count,
        stats.resource_read_count,
        stats.resource_write_count,
        stats.same_pass_feedback_count,
        stats.future_feedback_count,
        stats.stale_feedback_count,
        stats.anonymous_feedback_count,
        stats.hazard_count,
        stats.graph_barrier_count,
        stats.resource_transition_count,
        fgfx_json_cost(&stats.cost),
        stats.dirty_overflow,
        stats.tile_overflow,
        stats.barrier_overflow,
        stats.pass_overflow,
        stats.fallback_surface_overflow,
        stats.synthetic_composite_overflow,
        stats.hazard_overflow,
        stats.graph_barrier_overflow
    )
}

fn fgfx_json_schedule(schedule: &FgfxSceneScheduleDiag) -> String {
    let dependencies = schedule
        .dependencies
        .iter()
        .map(|dependency| {
            format!(
                "{{\"producer_pass_index\":{},\"consumer_pass_index\":{},\
                 \"access_index\":{},\"command_kind\":{},\"resource_id\":{},\
                 \"generation\":{},\"anonymous\":{}}}",
                dependency.producer_pass_index,
                dependency.consumer_pass_index,
                dependency.access_index,
                dependency.command_kind,
                dependency.resource_id,
                dependency.generation,
                dependency.anonymous
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    let steps = schedule
        .steps
        .iter()
        .map(|step| {
            format!(
                "{{\"pass_index\":{},\"dependency_count\":{}}}",
                step.pass_index, step.dependency_count
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"pass_count\":{},\"dependency_count\":{},\"step_count\":{},\
         \"dependency_overflow\":{},\"schedule_overflow\":{},\
         \"scratch_overflow\":{},\"cycle_detected\":{},\
         \"dependencies\":[{}],\"steps\":[{}]}}",
        schedule.pass_count,
        schedule.dependencies.len(),
        schedule.steps.len(),
        schedule.dependency_overflow,
        schedule.schedule_overflow,
        schedule.scratch_overflow,
        schedule.cycle_detected,
        dependencies,
        steps
    )
}

fn fgfx_json_chains(chains: &FgfxSceneChainDiag) -> String {
    let items = chains
        .chains
        .iter()
        .map(|chain| {
            let kind = fgfx_command_chain_kind_id(chain.kind);
            let break_reason = fgfx_command_chain_break_id(chain.break_reason);
            let fallback = fgfx_fallback_kind_id(chain.fallback);
            format!(
                "{{\"graph_pass_index\":{},\"first_pass\":{},\"pass_count\":{},\
                 \"first_op\":{},\"op_count\":{},\"kind\":{},\"kind_name\":\"{}\",\
                 \"break_reason\":{},\"break_reason_name\":\"{}\",\
                 \"fallback\":{},\"fallback_name\":\"{}\",\"barrier_count\":{},\
                 \"fallback_surface_count\":{},\"synthetic_composite_count\":{},\
                 \"estimated_submit_count\":{},\"estimated_context_restart_count\":{},\
                 \"cost\":{}}}",
                chain.graph_pass_index,
                chain.first_pass,
                chain.pass_count,
                chain.first_op,
                chain.op_count,
                kind,
                fgfx_command_chain_kind_name_id(kind),
                break_reason,
                fgfx_command_chain_break_name_id(break_reason),
                fallback,
                fgfx_fallback_name_id(fallback),
                chain.barrier_count,
                chain.fallback_surface_count,
                chain.synthetic_composite_count,
                chain.estimated_submit_count,
                chain.estimated_context_restart_count,
                fgfx_json_cost(&chain.cost)
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"chain_count\":{},\"native_hardware_count\":{},\
         \"software_fallback_count\":{},\"software_op_count\":{},\
         \"unsupported_count\":{},\"fallback_surface_count\":{},\
         \"synthetic_composite_count\":{},\"estimated_submit_count\":{},\
         \"estimated_context_restart_count\":{},\"chain_overflow\":{},\
         \"source_pass_overflow\":{},\"items\":[{}]}}",
        chains.graph,
        chains.chains.len(),
        chains.native_hardware_count,
        chains.software_fallback_count,
        chains.software_op_count,
        chains.unsupported_count,
        chains.fallback_surface_count,
        chains.synthetic_composite_count,
        chains.estimated_submit_count,
        chains.estimated_context_restart_count,
        chains.chain_overflow,
        chains.source_pass_overflow,
        items
    )
}

fn fgfx_json_islands(islands: &FgfxSceneIslandDiag) -> String {
    let items = islands
        .islands
        .iter()
        .map(|island| {
            let break_reason = fgfx_command_island_break_id(island.break_reason);
            format!(
                "{{\"graph_pass_index\":{},\"first_chain\":{},\"chain_count\":{},\
                 \"first_pass\":{},\"pass_count\":{},\"first_op\":{},\"op_count\":{},\
                 \"native_chain_count\":{},\"bridged_fallback_count\":{},\
                 \"fallback_surface_count\":{},\"synthetic_composite_count\":{},\
                 \"barrier_count\":{},\"estimated_submit_count\":{},\
                 \"estimated_context_restart_count\":{},\"break_reason\":{},\
                 \"break_reason_name\":\"{}\",\"cost\":{}}}",
                island.graph_pass_index,
                island.first_chain,
                island.chain_count,
                island.first_pass,
                island.pass_count,
                island.first_op,
                island.op_count,
                island.native_chain_count,
                island.bridged_fallback_count,
                island.fallback_surface_count,
                island.synthetic_composite_count,
                island.barrier_count,
                island.estimated_submit_count,
                island.estimated_context_restart_count,
                break_reason,
                fgfx_command_island_break_name_id(break_reason),
                fgfx_json_cost(&island.cost)
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"island_count\":{},\"native_island_count\":{},\
         \"bridged_island_count\":{},\"bridged_fallback_count\":{},\
         \"fallback_surface_count\":{},\"synthetic_composite_count\":{},\
         \"barrier_count\":{},\"estimated_submit_count\":{},\
         \"estimated_context_restart_count\":{},\"island_overflow\":{},\
         \"chain_overflow\":{},\"source_plan_overflow\":{},\
         \"fallback_surface_overflow\":{},\"synthetic_composite_overflow\":{},\
         \"items\":[{}]}}",
        islands.graph,
        islands.islands.len(),
        islands.native_island_count,
        islands.bridged_island_count,
        islands.bridged_fallback_count,
        islands.fallback_surface_count,
        islands.synthetic_composite_count,
        islands.barrier_count,
        islands.estimated_submit_count,
        islands.estimated_context_restart_count,
        islands.island_overflow,
        islands.chain_overflow,
        islands.source_plan_overflow,
        islands.fallback_surface_overflow,
        islands.synthetic_composite_overflow,
        items
    )
}

fn fgfx_json_chain_readiness(readiness: &FgfxSceneChainReadinessDiag) -> String {
    let items = readiness
        .items
        .iter()
        .map(|item| {
            let kind = fgfx_command_chain_kind_id(item.kind);
            let break_reason = fgfx_command_chain_break_id(item.break_reason);
            let break_detail = fgfx_command_chain_break_detail_id(item.break_detail);
            format!(
                "{{\"chain_index\":{},\"graph_pass_index\":{},\"first_pass\":{},\
                 \"pass_count\":{},\"first_op\":{},\"op_count\":{},\
                 \"kind\":{},\"kind_name\":\"{}\",\
                 \"break_reason\":{},\"break_reason_name\":\"{}\",\
                 \"break_detail\":{},\"break_detail_name\":\"{}\",\
                 \"needs_gpu_read_resource\":{},\"needs_gpu_write_target\":{},\
                 \"needs_upload_handle\":{},\"needs_barrier\":{},\
                 \"has_readback_risk\":{},\"fallback_bridgeable\":{},\
                 \"submit_candidate\":{},\"cost_pressure\":{{\"submit\":{},\
                 \"context_restart\":{},\"target_switch\":{},\
                 \"resource_bind\":{},\"state_change\":{},\
                 \"barrier_cache_ownership\":{},\"fallback_allocation\":{},\
                 \"fallback_composite\":{},\"command_capacity\":{}}}}}",
                item.chain_index,
                item.graph_pass_index,
                item.first_pass,
                item.pass_count,
                item.first_op,
                item.op_count,
                kind,
                fgfx_command_chain_kind_name_id(kind),
                break_reason,
                fgfx_command_chain_break_name_id(break_reason),
                break_detail,
                fgfx_command_chain_break_detail_name_id(break_detail),
                item.needs_gpu_read_resource,
                item.needs_gpu_write_target,
                item.needs_upload_handle,
                item.needs_barrier,
                item.has_readback_risk,
                item.fallback_bridgeable,
                item.submit_candidate,
                item.cost_pressure.submit,
                item.cost_pressure.context_restart,
                item.cost_pressure.target_switch,
                item.cost_pressure.resource_bind,
                item.cost_pressure.state_change,
                item.cost_pressure.barrier_cache_ownership,
                item.cost_pressure.fallback_allocation,
                item.cost_pressure.fallback_composite,
                item.cost_pressure.command_capacity
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"item_count\":{},\"submit_candidate_count\":{},\
         \"fallback_bridgeable_count\":{},\"needs_gpu_read_resource_count\":{},\
         \"needs_gpu_write_target_count\":{},\"needs_upload_handle_count\":{},\
         \"needs_barrier_count\":{},\"readback_risk_count\":{},\
         \"unsupported_break_count\":{},\"command_capacity_pressure_count\":{},\
         \"readiness_overflow\":{},\"chain_overflow\":{},\
         \"source_plan_overflow\":{},\"items\":[{}]}}",
        readiness.graph,
        readiness.items.len(),
        readiness.submit_candidate_count,
        readiness.fallback_bridgeable_count,
        readiness.needs_gpu_read_resource_count,
        readiness.needs_gpu_write_target_count,
        readiness.needs_upload_handle_count,
        readiness.needs_barrier_count,
        readiness.readback_risk_count,
        readiness.unsupported_break_count,
        readiness.command_capacity_pressure_count,
        readiness.readiness_overflow,
        readiness.chain_overflow,
        readiness.source_plan_overflow,
        items
    )
}

fn fgfx_cost_policy_reason_id(reason: CostPolicyReason) -> u32 {
    match reason {
        CostPolicyReason::None => 0,
        CostPolicyReason::RoleExcluded => 1,
        CostPolicyReason::NotNative => 2,
        CostPolicyReason::NotSubmitCandidate => 3,
        CostPolicyReason::MissingUploadHandle => 4,
        CostPolicyReason::BarrierRequired => 5,
        CostPolicyReason::ReadbackRisk => 6,
        CostPolicyReason::FallbackBridgeRequired => 7,
        CostPolicyReason::CostSubmit => 8,
        CostPolicyReason::CostContextRestart => 9,
        CostPolicyReason::CostTargetSwitch => 10,
        CostPolicyReason::CostResourceBind => 11,
        CostPolicyReason::CostStateChange => 12,
        CostPolicyReason::CostBarrierCacheOwnership => 13,
        CostPolicyReason::CostFallbackAllocation => 14,
        CostPolicyReason::CostFallbackComposite => 15,
        CostPolicyReason::CostCommandCapacity => 16,
        CostPolicyReason::ReadinessOverflow => 17,
        CostPolicyReason::ResourceRequirementOverflow => 18,
        CostPolicyReason::ChainOverflow => 19,
        CostPolicyReason::SourcePlanOverflow => 20,
    }
}

fn fgfx_cost_policy_reason_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "role_excluded",
        2 => "not_native",
        3 => "not_submit_candidate",
        4 => "missing_upload_handle",
        5 => "barrier_required",
        6 => "readback_risk",
        7 => "fallback_bridge_required",
        8 => "cost_submit",
        9 => "cost_context_restart",
        10 => "cost_target_switch",
        11 => "cost_resource_bind",
        12 => "cost_state_change",
        13 => "cost_barrier_cache_ownership",
        14 => "cost_fallback_allocation",
        15 => "cost_fallback_composite",
        16 => "cost_command_capacity",
        17 => "readiness_overflow",
        18 => "resource_requirement_overflow",
        19 => "chain_overflow",
        20 => "source_plan_overflow",
        _ => "unknown",
    }
}

fn fgfx_json_cost_policy(policy: &FgfxSceneCostPolicyDiag) -> String {
    let items = policy
        .decisions
        .iter()
        .map(|decision| {
            let reason = fgfx_cost_policy_reason_id(decision.primary_reason);
            format!(
                "{{\"chain_index\":{},\"graph_pass_index\":{},\
                 \"original_submit_candidate\":{},\"accepted\":{},\
                 \"primary_reason\":{},\"primary_reason_name\":\"{}\",\
                 \"reason_mask\":{},\"needs_upload_handle\":{},\
                 \"needs_barrier\":{},\"has_readback_risk\":{},\
                 \"fallback_bridgeable\":{},\"resource_requirement_count\":{},\
                 \"cost_pressure\":{{\"submit\":{},\"context_restart\":{},\
                 \"target_switch\":{},\"resource_bind\":{},\
                 \"state_change\":{},\"barrier_cache_ownership\":{},\
                 \"fallback_allocation\":{},\"fallback_composite\":{},\
                 \"command_capacity\":{}}}}}",
                decision.chain_index,
                decision.graph_pass_index,
                decision.original_submit_candidate,
                decision.accepted,
                reason,
                fgfx_cost_policy_reason_name_id(reason),
                decision.reason_mask,
                decision.needs_upload_handle,
                decision.needs_barrier,
                decision.has_readback_risk,
                decision.fallback_bridgeable,
                decision.resource_requirement_count,
                decision.cost_pressure.submit,
                decision.cost_pressure.context_restart,
                decision.cost_pressure.target_switch,
                decision.cost_pressure.resource_bind,
                decision.cost_pressure.state_change,
                decision.cost_pressure.barrier_cache_ownership,
                decision.cost_pressure.fallback_allocation,
                decision.cost_pressure.fallback_composite,
                decision.cost_pressure.command_capacity
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"decision_count\":{},\"accepted_count\":{},\
         \"blocked_count\":{},\"role_excluded_count\":{},\
         \"not_native_count\":{},\"not_submit_candidate_count\":{},\
         \"missing_upload_handle_count\":{},\"barrier_required_count\":{},\
         \"readback_risk_count\":{},\"fallback_bridge_required_count\":{},\
         \"cost_submit_count\":{},\"cost_context_restart_count\":{},\
         \"cost_target_switch_count\":{},\"cost_resource_bind_count\":{},\
         \"cost_state_change_count\":{},\"cost_barrier_cache_ownership_count\":{},\
         \"cost_fallback_allocation_count\":{},\"cost_fallback_composite_count\":{},\
         \"cost_command_capacity_count\":{},\"readiness_overflow_count\":{},\
         \"resource_requirement_overflow_count\":{},\"chain_overflow_count\":{},\
         \"source_plan_overflow_count\":{},\"decision_overflow\":{},\
         \"readiness_overflow\":{},\"requirement_overflow\":{},\
         \"chain_overflow\":{},\"source_plan_overflow\":{},\"decisions\":[{}]}}",
        policy.graph,
        policy.decisions.len(),
        policy.accepted_count,
        policy.blocked_count,
        policy.role_excluded_count,
        policy.not_native_count,
        policy.not_submit_candidate_count,
        policy.missing_upload_handle_count,
        policy.barrier_required_count,
        policy.readback_risk_count,
        policy.fallback_bridge_required_count,
        policy.cost_submit_count,
        policy.cost_context_restart_count,
        policy.cost_target_switch_count,
        policy.cost_resource_bind_count,
        policy.cost_state_change_count,
        policy.cost_barrier_cache_ownership_count,
        policy.cost_fallback_allocation_count,
        policy.cost_fallback_composite_count,
        policy.cost_command_capacity_count,
        policy.readiness_overflow_count,
        policy.resource_requirement_overflow_count,
        policy.chain_overflow_count,
        policy.source_plan_overflow_count,
        policy.decision_overflow,
        policy.readiness_overflow,
        policy.requirement_overflow,
        policy.chain_overflow,
        policy.source_plan_overflow,
        items
    )
}

fn fgfx_dry_run_encode_status_id(status: DryRunEncodeStatus) -> u32 {
    match status {
        DryRunEncodeStatus::Skipped => 0,
        DryRunEncodeStatus::Encoded => 1,
        DryRunEncodeStatus::Blocked => 2,
    }
}

fn fgfx_dry_run_encode_status_name_id(value: u32) -> &'static str {
    match value {
        0 => "skipped",
        1 => "encoded",
        2 => "blocked",
        _ => "unknown",
    }
}

fn fgfx_dry_run_encode_blocker_id(blocker: DryRunEncodeBlocker) -> u32 {
    match blocker {
        DryRunEncodeBlocker::None => 0,
        DryRunEncodeBlocker::RoleExcluded => 1,
        DryRunEncodeBlocker::NotNative => 2,
        DryRunEncodeBlocker::CostPolicyBlocked => 3,
        DryRunEncodeBlocker::MissingUploadHandle => 4,
        DryRunEncodeBlocker::BarrierRequired => 5,
        DryRunEncodeBlocker::ReadbackRisk => 6,
        DryRunEncodeBlocker::FallbackBridgeRequired => 7,
        DryRunEncodeBlocker::CapabilityBlocker => 8,
        DryRunEncodeBlocker::ResourceRequirementBlocker => 9,
        DryRunEncodeBlocker::CommandListUnavailable => 10,
        DryRunEncodeBlocker::CommandCapacity => 11,
        DryRunEncodeBlocker::StateNotEncodable => 12,
        DryRunEncodeBlocker::UnsupportedOp => 13,
        DryRunEncodeBlocker::ValidationFailed => 14,
        DryRunEncodeBlocker::SourceOverflow => 15,
        DryRunEncodeBlocker::ReportOverflow => 16,
    }
}

fn fgfx_dry_run_encode_blocker_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "role_excluded",
        2 => "not_native",
        3 => "cost_policy_blocked",
        4 => "missing_upload_handle",
        5 => "barrier_required",
        6 => "readback_risk",
        7 => "fallback_bridge_required",
        8 => "capability_blocker",
        9 => "resource_requirement_blocker",
        10 => "command_list_unavailable",
        11 => "command_capacity",
        12 => "state_not_encodable",
        13 => "unsupported_op",
        14 => "validation_failed",
        15 => "source_overflow",
        16 => "report_overflow",
        _ => "unknown",
    }
}

fn fgfx_json_dry_run_encode(dry_run: &FgfxSceneDryRunEncodeDiag) -> String {
    let items = dry_run
        .items
        .iter()
        .map(|item| {
            let status = fgfx_dry_run_encode_status_id(item.status);
            let blocker = fgfx_dry_run_encode_blocker_id(item.primary_blocker);
            format!(
                "{{\"chain_index\":{},\"graph_pass_index\":{},\
                 \"first_pass\":{},\"pass_count\":{},\
                 \"first_op\":{},\"op_count\":{},\
                 \"status\":{},\"status_name\":\"{}\",\
                 \"primary_blocker\":{},\"primary_blocker_name\":\"{}\",\
                 \"blocker_mask\":{},\"cost_policy_accepted\":{},\
                 \"cost_policy_reason_mask\":{},\
                 \"capability_blocker_mask\":{},\
                 \"resource_requirement_count\":{},\
                 \"estimated_command_count\":{},\
                 \"estimated_command_bytes\":{},\
                 \"cost_pressure\":{{\"submit\":{},\"context_restart\":{},\
                 \"target_switch\":{},\"resource_bind\":{},\
                 \"state_change\":{},\"barrier_cache_ownership\":{},\
                 \"fallback_allocation\":{},\"fallback_composite\":{},\
                 \"command_capacity\":{}}}}}",
                item.chain_index,
                item.graph_pass_index,
                item.first_pass,
                item.pass_count,
                item.first_op,
                item.op_count,
                status,
                fgfx_dry_run_encode_status_name_id(status),
                blocker,
                fgfx_dry_run_encode_blocker_name_id(blocker),
                item.blocker_mask,
                item.cost_policy_accepted,
                item.cost_policy_reason_mask,
                item.capability_blocker_mask,
                item.resource_requirement_count,
                item.estimated_command_count,
                item.estimated_command_bytes,
                item.cost_pressure.submit,
                item.cost_pressure.context_restart,
                item.cost_pressure.target_switch,
                item.cost_pressure.resource_bind,
                item.cost_pressure.state_change,
                item.cost_pressure.barrier_cache_ownership,
                item.cost_pressure.fallback_allocation,
                item.cost_pressure.fallback_composite,
                item.cost_pressure.command_capacity
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"item_count\":{},\"encoded_count\":{},\
         \"blocked_count\":{},\"skipped_count\":{},\
         \"role_excluded_count\":{},\"not_native_count\":{},\
         \"cost_policy_blocked_count\":{},\
         \"missing_upload_handle_count\":{},\
         \"barrier_required_count\":{},\"readback_risk_count\":{},\
         \"fallback_bridge_required_count\":{},\
         \"capability_blocker_count\":{},\
         \"resource_requirement_blocker_count\":{},\
         \"command_list_unavailable_count\":{},\
         \"command_capacity_count\":{},\
         \"state_not_encodable_count\":{},\
         \"unsupported_op_count\":{},\"validation_failed_count\":{},\
         \"source_overflow_count\":{},\"report_overflow_count\":{},\
         \"estimated_command_count\":{},\"estimated_command_bytes\":{},\
         \"item_overflow\":{},\"readiness_overflow\":{},\
         \"requirement_overflow\":{},\"capability_rule_overflow\":{},\
         \"cost_policy_overflow\":{},\"chain_overflow\":{},\
         \"source_plan_overflow\":{},\"items\":[{}]}}",
        dry_run.graph,
        dry_run.items.len(),
        dry_run.encoded_count,
        dry_run.blocked_count,
        dry_run.skipped_count,
        dry_run.role_excluded_count,
        dry_run.not_native_count,
        dry_run.cost_policy_blocked_count,
        dry_run.missing_upload_handle_count,
        dry_run.barrier_required_count,
        dry_run.readback_risk_count,
        dry_run.fallback_bridge_required_count,
        dry_run.capability_blocker_count,
        dry_run.resource_requirement_blocker_count,
        dry_run.command_list_unavailable_count,
        dry_run.command_capacity_count,
        dry_run.state_not_encodable_count,
        dry_run.unsupported_op_count,
        dry_run.validation_failed_count,
        dry_run.source_overflow_count,
        dry_run.report_overflow_count,
        dry_run.estimated_command_count,
        dry_run.estimated_command_bytes,
        dry_run.item_overflow,
        dry_run.readiness_overflow,
        dry_run.requirement_overflow,
        dry_run.capability_rule_overflow,
        dry_run.cost_policy_overflow,
        dry_run.chain_overflow,
        dry_run.source_plan_overflow,
        items
    )
}

fn fgfx_abstract_packet_kind_id(kind: AbstractCommandPacketKind) -> u32 {
    match kind {
        AbstractCommandPacketKind::BindTarget => 0,
        AbstractCommandPacketKind::BindResource => 1,
        AbstractCommandPacketKind::Barrier => 2,
        AbstractCommandPacketKind::Command => 3,
        AbstractCommandPacketKind::FallbackSurface => 4,
        AbstractCommandPacketKind::FallbackComposite => 5,
        AbstractCommandPacketKind::ReadbackBlocker => 6,
    }
}

fn fgfx_abstract_packet_kind_name_id(value: u32) -> &'static str {
    match value {
        0 => "bind_target",
        1 => "bind_resource",
        2 => "barrier",
        3 => "command",
        4 => "fallback_surface",
        5 => "fallback_composite",
        6 => "readback_blocker",
        _ => "unknown",
    }
}

fn fgfx_abstract_list_status_id(status: AbstractCommandListStatus) -> u32 {
    match status {
        AbstractCommandListStatus::Ready => 0,
        AbstractCommandListStatus::Blocked => 1,
        AbstractCommandListStatus::Skipped => 2,
    }
}

fn fgfx_abstract_list_status_name_id(value: u32) -> &'static str {
    match value {
        0 => "ready",
        1 => "blocked",
        2 => "skipped",
        _ => "unknown",
    }
}

fn fgfx_abstract_list_blocker_id(blocker: AbstractCommandListBlocker) -> u32 {
    match blocker {
        AbstractCommandListBlocker::None => 0,
        AbstractCommandListBlocker::RoleExcluded => 1,
        AbstractCommandListBlocker::DryRunNotEncoded => 2,
        AbstractCommandListBlocker::MissingUploadHandle => 3,
        AbstractCommandListBlocker::BarrierRequired => 4,
        AbstractCommandListBlocker::ReadbackRisk => 5,
        AbstractCommandListBlocker::FallbackBridgeRequired => 6,
        AbstractCommandListBlocker::CapabilityBlocker => 7,
        AbstractCommandListBlocker::ResourceContractBlocker => 8,
        AbstractCommandListBlocker::CommandListUnavailable => 9,
        AbstractCommandListBlocker::CommandCapacity => 10,
        AbstractCommandListBlocker::SourceOverflow => 11,
        AbstractCommandListBlocker::ListCapacityOverflow => 12,
        AbstractCommandListBlocker::PacketCapacityOverflow => 13,
    }
}

fn fgfx_abstract_list_blocker_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "role_excluded",
        2 => "dry_run_not_encoded",
        3 => "missing_upload_handle",
        4 => "barrier_required",
        5 => "readback_risk",
        6 => "fallback_bridge_required",
        7 => "capability_blocker",
        8 => "resource_contract_blocker",
        9 => "command_list_unavailable",
        10 => "command_capacity",
        11 => "source_overflow",
        12 => "list_capacity_overflow",
        13 => "packet_capacity_overflow",
        _ => "unknown",
    }
}

fn fgfx_json_abstract_list_blockers(mask: u32) -> String {
    let items = (1u32..=13)
        .filter(|blocker| (mask & (1u32 << blocker)) != 0)
        .map(|blocker| format!("\"{}\"", fgfx_abstract_list_blocker_name_id(blocker)))
        .collect::<Vec<_>>()
        .join(",");
    format!("[{}]", items)
}

fn fgfx_json_abstract_command_lists(
    abstract_lists: &FgfxSceneAbstractCommandListDiag,
) -> String {
    let list_items = abstract_lists
        .lists
        .iter()
        .map(|list| {
            let status = fgfx_abstract_list_status_id(list.status);
            let blocker = fgfx_abstract_list_blocker_id(list.primary_blocker);
            format!(
                "{{\"island_index\":{},\"graph_pass_index\":{},\
                 \"first_chain\":{},\"chain_count\":{},\
                 \"first_pass\":{},\"pass_count\":{},\
                 \"first_op\":{},\"op_count\":{},\
                 \"first_packet\":{},\"packet_count\":{},\
                 \"status\":{},\"status_name\":\"{}\",\
                 \"primary_blocker\":{},\"primary_blocker_name\":\"{}\",\
                 \"blocker_mask\":{},\"blockers\":{},\
                 \"ready_for_future_submit\":{},\
                 \"bind_target_count\":{},\"bind_resource_count\":{},\
                 \"barrier_count\":{},\"command_count\":{},\
                 \"fallback_surface_count\":{},\"fallback_composite_count\":{},\
                 \"readback_blocker_count\":{},\
                 \"estimated_packet_count\":{},\"estimated_packet_bytes\":{}}}",
                list.island_index,
                list.graph_pass_index,
                list.first_chain,
                list.chain_count,
                list.first_pass,
                list.pass_count,
                list.first_op,
                list.op_count,
                list.first_packet,
                list.packet_count,
                status,
                fgfx_abstract_list_status_name_id(status),
                blocker,
                fgfx_abstract_list_blocker_name_id(blocker),
                list.blocker_mask,
                fgfx_json_abstract_list_blockers(list.blocker_mask),
                list.ready_for_future_submit,
                list.bind_target_count,
                list.bind_resource_count,
                list.barrier_count,
                list.command_count,
                list.fallback_surface_count,
                list.fallback_composite_count,
                list.readback_blocker_count,
                list.estimated_packet_count,
                list.estimated_packet_bytes
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    let packet_items = abstract_lists
        .packets
        .iter()
        .map(|packet| {
            let kind = fgfx_abstract_packet_kind_id(packet.kind);
            format!(
                "{{\"list_index\":{},\"island_index\":{},\
                 \"chain_index\":{},\"graph_pass_index\":{},\
                 \"pass_index\":{},\"op_index\":{},\
                 \"command_kind\":{},\"source_requirement_index\":{},\
                 \"kind\":{},\"kind_name\":\"{}\",\
                 \"resource_id\":{},\"generation\":{},\"anonymous\":{},\
                 \"desired_access\":{},\"completed_access\":{}}}",
                packet.list_index,
                packet.island_index,
                packet.chain_index,
                packet.graph_pass_index,
                packet.pass_index,
                packet.op_index,
                packet.command_kind,
                packet.source_requirement_index,
                kind,
                fgfx_abstract_packet_kind_name_id(kind),
                packet.resource_id,
                packet.generation,
                packet.anonymous,
                packet.desired_access.0,
                packet.completed_access.0
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"list_count\":{},\"packet_count\":{},\
         \"ready_count\":{},\"blocked_count\":{},\"skipped_count\":{},\
         \"ready_for_future_submit_count\":{},\
         \"bind_target_count\":{},\"bind_resource_count\":{},\
         \"barrier_count\":{},\"command_count\":{},\
         \"fallback_surface_count\":{},\"fallback_composite_count\":{},\
         \"readback_blocker_count\":{},\
         \"estimated_packet_count\":{},\"estimated_packet_bytes\":{},\
         \"role_excluded_count\":{},\"dry_run_not_encoded_count\":{},\
         \"missing_upload_handle_count\":{},\"barrier_required_count\":{},\
         \"readback_risk_count\":{},\"fallback_bridge_required_count\":{},\
         \"capability_blocker_count\":{},\
         \"resource_contract_blocker_count\":{},\
         \"command_list_unavailable_count\":{},\
         \"command_capacity_count\":{},\"source_overflow_count\":{},\
         \"list_capacity_overflow_count\":{},\
         \"packet_capacity_overflow_count\":{},\
         \"list_overflow\":{},\"packet_overflow\":{},\
         \"contract_overflow\":{},\"dry_run_overflow\":{},\
         \"chain_overflow\":{},\"source_plan_overflow\":{},\
         \"lists\":[{}],\"packets\":[{}]}}",
        abstract_lists.graph,
        abstract_lists.lists.len(),
        abstract_lists.packets.len(),
        abstract_lists.ready_count,
        abstract_lists.blocked_count,
        abstract_lists.skipped_count,
        abstract_lists.ready_for_future_submit_count,
        abstract_lists.bind_target_count,
        abstract_lists.bind_resource_count,
        abstract_lists.barrier_count,
        abstract_lists.command_count,
        abstract_lists.fallback_surface_count,
        abstract_lists.fallback_composite_count,
        abstract_lists.readback_blocker_count,
        abstract_lists.estimated_packet_count,
        abstract_lists.estimated_packet_bytes,
        abstract_lists.role_excluded_count,
        abstract_lists.dry_run_not_encoded_count,
        abstract_lists.missing_upload_handle_count,
        abstract_lists.barrier_required_count,
        abstract_lists.readback_risk_count,
        abstract_lists.fallback_bridge_required_count,
        abstract_lists.capability_blocker_count,
        abstract_lists.resource_contract_blocker_count,
        abstract_lists.command_list_unavailable_count,
        abstract_lists.command_capacity_count,
        abstract_lists.source_overflow_count,
        abstract_lists.list_capacity_overflow_count,
        abstract_lists.packet_capacity_overflow_count,
        abstract_lists.list_overflow,
        abstract_lists.packet_overflow,
        abstract_lists.contract_overflow,
        abstract_lists.dry_run_overflow,
        abstract_lists.chain_overflow,
        abstract_lists.source_plan_overflow,
        list_items,
        packet_items
    )
}

fn fgfx_command_list_split_status_id(status: CommandListSplitStatus) -> u32 {
    match status {
        CommandListSplitStatus::Ready => 0,
        CommandListSplitStatus::Blocked => 1,
        CommandListSplitStatus::Skipped => 2,
    }
}

fn fgfx_command_list_split_status_name_id(value: u32) -> &'static str {
    match value {
        0 => "ready",
        1 => "blocked",
        2 => "skipped",
        _ => "unknown",
    }
}

fn fgfx_command_list_split_reason_id(reason: CommandListSplitReason) -> u32 {
    match reason {
        CommandListSplitReason::None => 0,
        CommandListSplitReason::SourceBlocked => 1,
        CommandListSplitReason::SourceSkipped => 2,
        CommandListSplitReason::PacketCapacity => 3,
        CommandListSplitReason::CommandCapacity => 4,
        CommandListSplitReason::BarrierCapacity => 5,
        CommandListSplitReason::BindCapacity => 6,
        CommandListSplitReason::FallbackBridgeCapacity => 7,
        CommandListSplitReason::ByteCapacity => 8,
        CommandListSplitReason::InvalidPolicy => 9,
        CommandListSplitReason::SourceOverflow => 10,
        CommandListSplitReason::SegmentCapacityOverflow => 11,
    }
}

fn fgfx_command_list_split_reason_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "source_blocked",
        2 => "source_skipped",
        3 => "packet_capacity",
        4 => "command_capacity",
        5 => "barrier_capacity",
        6 => "bind_capacity",
        7 => "fallback_bridge_capacity",
        8 => "byte_capacity",
        9 => "invalid_policy",
        10 => "source_overflow",
        11 => "segment_capacity_overflow",
        _ => "unknown",
    }
}

fn fgfx_command_list_split_blocker_id(blocker: CommandListSplitBlocker) -> u32 {
    match blocker {
        CommandListSplitBlocker::None => 0,
        CommandListSplitBlocker::SourceBlocked => 1,
        CommandListSplitBlocker::SourceSkipped => 2,
        CommandListSplitBlocker::InvalidPolicy => 3,
        CommandListSplitBlocker::SourceOverflow => 4,
        CommandListSplitBlocker::SegmentCapacityOverflow => 5,
    }
}

fn fgfx_command_list_split_blocker_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "source_blocked",
        2 => "source_skipped",
        3 => "invalid_policy",
        4 => "source_overflow",
        5 => "segment_capacity_overflow",
        _ => "unknown",
    }
}

fn fgfx_json_command_list_split_blockers(mask: u32) -> String {
    let items = (1u32..=5)
        .filter(|blocker| (mask & (1u32 << blocker)) != 0)
        .map(|blocker| format!("\"{}\"", fgfx_command_list_split_blocker_name_id(blocker)))
        .collect::<Vec<_>>()
        .join(",");
    format!("[{}]", items)
}

fn fgfx_json_command_list_splits(splits: &FgfxSceneCommandListSplitDiag) -> String {
    let segment_items = splits
        .segments
        .iter()
        .map(|segment| {
            let status = fgfx_command_list_split_status_id(segment.status);
            let reason = fgfx_command_list_split_reason_id(segment.split_reason);
            let blocker = fgfx_command_list_split_blocker_id(segment.primary_blocker);
            format!(
                "{{\"source_list_index\":{},\"island_index\":{},\
                 \"graph_pass_index\":{},\"first_chain\":{},\
                 \"chain_count\":{},\"first_pass\":{},\"pass_count\":{},\
                 \"first_op\":{},\"op_count\":{},\
                 \"first_packet\":{},\"packet_count\":{},\
                 \"status\":{},\"status_name\":\"{}\",\
                 \"split_reason\":{},\"split_reason_name\":\"{}\",\
                 \"primary_blocker\":{},\"primary_blocker_name\":\"{}\",\
                 \"blocker_mask\":{},\"blockers\":{},\
                 \"ready_for_future_submit\":{},\
                 \"continuation_index\":{},\"rebind_target_needed\":{},\
                 \"rebind_resources_needed\":{},\
                 \"bind_target_count\":{},\"bind_resource_count\":{},\
                 \"barrier_count\":{},\"command_count\":{},\
                 \"fallback_surface_count\":{},\"fallback_composite_count\":{},\
                 \"readback_blocker_count\":{},\
                 \"estimated_packet_count\":{},\"estimated_packet_bytes\":{}}}",
                segment.source_list_index,
                segment.island_index,
                segment.graph_pass_index,
                segment.first_chain,
                segment.chain_count,
                segment.first_pass,
                segment.pass_count,
                segment.first_op,
                segment.op_count,
                segment.first_packet,
                segment.packet_count,
                status,
                fgfx_command_list_split_status_name_id(status),
                reason,
                fgfx_command_list_split_reason_name_id(reason),
                blocker,
                fgfx_command_list_split_blocker_name_id(blocker),
                segment.blocker_mask,
                fgfx_json_command_list_split_blockers(segment.blocker_mask),
                segment.ready_for_future_submit,
                segment.continuation_index,
                segment.rebind_target_needed,
                segment.rebind_resources_needed,
                segment.bind_target_count,
                segment.bind_resource_count,
                segment.barrier_count,
                segment.command_count,
                segment.fallback_surface_count,
                segment.fallback_composite_count,
                segment.readback_blocker_count,
                segment.estimated_packet_count,
                segment.estimated_packet_bytes
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"segment_count\":{},\
         \"ready_count\":{},\"blocked_count\":{},\"skipped_count\":{},\
         \"ready_for_future_submit_count\":{},\
         \"split_count\":{},\"continuation_count\":{},\
         \"rebind_target_count\":{},\"rebind_resources_count\":{},\
         \"bind_target_count\":{},\"bind_resource_count\":{},\
         \"barrier_count\":{},\"command_count\":{},\
         \"fallback_surface_count\":{},\"fallback_composite_count\":{},\
         \"readback_blocker_count\":{},\
         \"estimated_packet_count\":{},\"estimated_packet_bytes\":{},\
         \"source_blocked_count\":{},\"source_skipped_count\":{},\
         \"packet_capacity_split_count\":{},\
         \"command_capacity_split_count\":{},\
         \"barrier_capacity_split_count\":{},\
         \"bind_capacity_split_count\":{},\
         \"fallback_bridge_capacity_split_count\":{},\
         \"byte_capacity_split_count\":{},\
         \"invalid_policy_count\":{},\"source_overflow_count\":{},\
         \"segment_capacity_overflow_count\":{},\
         \"segment_overflow\":{},\"source_list_overflow\":{},\
         \"source_packet_overflow\":{},\"source_contract_overflow\":{},\
         \"source_dry_run_overflow\":{},\"source_chain_overflow\":{},\
         \"source_plan_overflow\":{},\"segments\":[{}]}}",
        splits.graph,
        splits.segments.len(),
        splits.ready_count,
        splits.blocked_count,
        splits.skipped_count,
        splits.ready_for_future_submit_count,
        splits.split_count,
        splits.continuation_count,
        splits.rebind_target_count,
        splits.rebind_resources_count,
        splits.bind_target_count,
        splits.bind_resource_count,
        splits.barrier_count,
        splits.command_count,
        splits.fallback_surface_count,
        splits.fallback_composite_count,
        splits.readback_blocker_count,
        splits.estimated_packet_count,
        splits.estimated_packet_bytes,
        splits.source_blocked_count,
        splits.source_skipped_count,
        splits.packet_capacity_split_count,
        splits.command_capacity_split_count,
        splits.barrier_capacity_split_count,
        splits.bind_capacity_split_count,
        splits.fallback_bridge_capacity_split_count,
        splits.byte_capacity_split_count,
        splits.invalid_policy_count,
        splits.source_overflow_count,
        splits.segment_capacity_overflow_count,
        splits.segment_overflow,
        splits.source_list_overflow,
        splits.source_packet_overflow,
        splits.source_contract_overflow,
        splits.source_dry_run_overflow,
        splits.source_chain_overflow,
        splits.source_plan_overflow,
        segment_items
    )
}

fn fgfx_encode_adapter_status_id(status: EncodeAdapterStatus) -> u32 {
    match status {
        EncodeAdapterStatus::Accepted => 0,
        EncodeAdapterStatus::Blocked => 1,
        EncodeAdapterStatus::Skipped => 2,
    }
}

fn fgfx_encode_adapter_status_name_id(value: u32) -> &'static str {
    match value {
        0 => "accepted",
        1 => "blocked",
        2 => "skipped",
        _ => "unknown",
    }
}

fn fgfx_encode_adapter_blocker_id(blocker: EncodeAdapterBlocker) -> u32 {
    match blocker {
        EncodeAdapterBlocker::None => 0,
        EncodeAdapterBlocker::SourceBlocked => 1,
        EncodeAdapterBlocker::SourceSkipped => 2,
        EncodeAdapterBlocker::MissingCallback => 3,
        EncodeAdapterBlocker::AdapterRejected => 4,
        EncodeAdapterBlocker::UnsupportedPacket => 5,
        EncodeAdapterBlocker::CommandListUnavailable => 6,
        EncodeAdapterBlocker::SourceOverflow => 7,
        EncodeAdapterBlocker::ReportCapacityOverflow => 8,
    }
}

fn fgfx_encode_adapter_blocker_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "source_blocked",
        2 => "source_skipped",
        3 => "missing_callback",
        4 => "adapter_rejected",
        5 => "unsupported_packet",
        6 => "command_list_unavailable",
        7 => "source_overflow",
        8 => "report_capacity_overflow",
        _ => "unknown",
    }
}

fn fgfx_json_encode_adapter_blockers(mask: u32) -> String {
    let items = (1u32..=8)
        .filter(|blocker| (mask & (1u32 << blocker)) != 0)
        .map(|blocker| format!("\"{}\"", fgfx_encode_adapter_blocker_name_id(blocker)))
        .collect::<Vec<_>>()
        .join(",");
    format!("[{}]", items)
}

fn fgfx_json_encode_adapter(adapter: &FgfxSceneEncodeAdapterDiag) -> String {
    let item_json = adapter
        .items
        .iter()
        .map(|item| {
            let status = fgfx_encode_adapter_status_id(item.status);
            let blocker = fgfx_encode_adapter_blocker_id(item.primary_blocker);
            format!(
                "{{\"source_list_index\":{},\"segment_index\":{},\
                 \"island_index\":{},\"graph_pass_index\":{},\
                 \"first_chain\":{},\"chain_count\":{},\
                 \"first_pass\":{},\"pass_count\":{},\
                 \"first_op\":{},\"op_count\":{},\
                 \"first_packet\":{},\"packet_count\":{},\
                 \"status\":{},\"status_name\":\"{}\",\
                 \"primary_blocker\":{},\"primary_blocker_name\":\"{}\",\
                 \"blocker_mask\":{},\"blockers\":{},\
                 \"ready_for_future_submit\":{},\
                 \"continuation_index\":{},\"rebind_target_needed\":{},\
                 \"rebind_resources_needed\":{},\
                 \"bind_target_count\":{},\"bind_resource_count\":{},\
                 \"barrier_count\":{},\"command_count\":{},\
                 \"fallback_surface_count\":{},\"fallback_composite_count\":{},\
                 \"readback_blocker_count\":{},\
                 \"estimated_packet_count\":{},\"estimated_packet_bytes\":{}}}",
                item.source_list_index,
                item.segment_index,
                item.island_index,
                item.graph_pass_index,
                item.first_chain,
                item.chain_count,
                item.first_pass,
                item.pass_count,
                item.first_op,
                item.op_count,
                item.first_packet,
                item.packet_count,
                status,
                fgfx_encode_adapter_status_name_id(status),
                blocker,
                fgfx_encode_adapter_blocker_name_id(blocker),
                item.blocker_mask,
                fgfx_json_encode_adapter_blockers(item.blocker_mask),
                item.ready_for_future_submit,
                item.continuation_index,
                item.rebind_target_needed,
                item.rebind_resources_needed,
                item.bind_target_count,
                item.bind_resource_count,
                item.barrier_count,
                item.command_count,
                item.fallback_surface_count,
                item.fallback_composite_count,
                item.readback_blocker_count,
                item.estimated_packet_count,
                item.estimated_packet_bytes
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"item_count\":{},\
         \"accepted_count\":{},\"blocked_count\":{},\"skipped_count\":{},\
         \"ready_for_future_submit_count\":{},\
         \"continuation_count\":{},\"rebind_target_count\":{},\
         \"rebind_resources_count\":{},\
         \"bind_target_count\":{},\"bind_resource_count\":{},\
         \"barrier_count\":{},\"command_count\":{},\
         \"fallback_surface_count\":{},\"fallback_composite_count\":{},\
         \"readback_blocker_count\":{},\
         \"estimated_packet_count\":{},\"estimated_packet_bytes\":{},\
         \"source_blocked_count\":{},\"source_skipped_count\":{},\
         \"missing_callback_count\":{},\"adapter_rejected_count\":{},\
         \"unsupported_packet_count\":{},\
         \"command_list_unavailable_count\":{},\
         \"source_overflow_count\":{},\
         \"report_capacity_overflow_count\":{},\
         \"report_overflow\":{},\"source_list_overflow\":{},\
         \"source_packet_overflow\":{},\"source_contract_overflow\":{},\
         \"source_dry_run_overflow\":{},\"source_chain_overflow\":{},\
         \"source_plan_overflow\":{},\"source_split_overflow\":{},\
         \"items\":[{}]}}",
        adapter.graph,
        adapter.items.len(),
        adapter.accepted_count,
        adapter.blocked_count,
        adapter.skipped_count,
        adapter.ready_for_future_submit_count,
        adapter.continuation_count,
        adapter.rebind_target_count,
        adapter.rebind_resources_count,
        adapter.bind_target_count,
        adapter.bind_resource_count,
        adapter.barrier_count,
        adapter.command_count,
        adapter.fallback_surface_count,
        adapter.fallback_composite_count,
        adapter.readback_blocker_count,
        adapter.estimated_packet_count,
        adapter.estimated_packet_bytes,
        adapter.source_blocked_count,
        adapter.source_skipped_count,
        adapter.missing_callback_count,
        adapter.adapter_rejected_count,
        adapter.unsupported_packet_count,
        adapter.command_list_unavailable_count,
        adapter.source_overflow_count,
        adapter.report_capacity_overflow_count,
        adapter.report_overflow,
        adapter.source_list_overflow,
        adapter.source_packet_overflow,
        adapter.source_contract_overflow,
        adapter.source_dry_run_overflow,
        adapter.source_chain_overflow,
        adapter.source_plan_overflow,
        adapter.source_split_overflow,
        item_json
    )
}

fn fgfx_fallback_cache_hint_id(hint: FallbackCacheHint) -> u32 {
    match hint {
        FallbackCacheHint::None => 0,
        FallbackCacheHint::StaticCommand => 1,
        FallbackCacheHint::ExternalResourceDependent => 2,
    }
}

fn fgfx_fallback_cache_hint_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "static_command",
        2 => "external_resource_dependent",
        _ => "unknown",
    }
}

fn fgfx_fallback_placement_kind_id(kind: FallbackPlacementKind) -> u32 {
    match kind {
        FallbackPlacementKind::None => 0,
        FallbackPlacementKind::OrderedDirect => 1,
        FallbackPlacementKind::IndependentPrerender => 2,
        FallbackPlacementKind::BridgedPrerender => 3,
        FallbackPlacementKind::CacheReuseCandidate => 4,
        FallbackPlacementKind::Blocked => 5,
    }
}

fn fgfx_fallback_placement_kind_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "ordered_direct",
        2 => "independent_prerender",
        3 => "bridged_prerender",
        4 => "cache_reuse_candidate",
        5 => "blocked",
        _ => "unknown",
    }
}

fn fgfx_fallback_placement_blocker_id(blocker: FallbackPlacementBlocker) -> u32 {
    match blocker {
        FallbackPlacementBlocker::None => 0,
        FallbackPlacementBlocker::RoleExcluded => 1,
        FallbackPlacementBlocker::NotSoftwareFallback => 2,
        FallbackPlacementBlocker::OrderedDependency => 3,
        FallbackPlacementBlocker::ReadbackRequired => 4,
        FallbackPlacementBlocker::MissingFallbackSurface => 5,
        FallbackPlacementBlocker::MissingSyntheticComposite => 6,
        FallbackPlacementBlocker::BridgeTargetMismatch => 7,
        FallbackPlacementBlocker::WorkspaceCapacity => 8,
        FallbackPlacementBlocker::BarrierRequired => 9,
        FallbackPlacementBlocker::ResourceContractBlocker => 10,
        FallbackPlacementBlocker::AbstractListNotReady => 11,
        FallbackPlacementBlocker::SourcePlanOverflow => 12,
        FallbackPlacementBlocker::PlacementCapacityOverflow => 13,
    }
}

fn fgfx_fallback_placement_blocker_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "role_excluded",
        2 => "not_software_fallback",
        3 => "ordered_dependency",
        4 => "readback_required",
        5 => "missing_fallback_surface",
        6 => "missing_synthetic_composite",
        7 => "bridge_target_mismatch",
        8 => "workspace_capacity",
        9 => "barrier_required",
        10 => "resource_contract_blocker",
        11 => "abstract_list_not_ready",
        12 => "source_plan_overflow",
        13 => "placement_capacity_overflow",
        _ => "unknown",
    }
}

fn fgfx_json_fallback_placement_blockers(mask: u32) -> String {
    let items = (1u32..=13)
        .filter(|blocker| (mask & (1u32 << blocker)) != 0)
        .map(|blocker| {
            format!(
                "\"{}\"",
                fgfx_fallback_placement_blocker_name_id(blocker)
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!("[{}]", items)
}

fn fgfx_json_fallback_placement(placements: &FgfxSceneFallbackPlacementDiag) -> String {
    let items = placements
        .placements
        .iter()
        .map(|placement| {
            let fallback = fgfx_fallback_kind_id(placement.fallback);
            let cache_hint = fgfx_fallback_cache_hint_id(placement.cache_hint);
            let kind = fgfx_fallback_placement_kind_id(placement.kind);
            let blocker = fgfx_fallback_placement_blocker_id(placement.primary_blocker);
            format!(
                "{{\"chain_index\":{},\"island_index\":{},\
                 \"graph_pass_index\":{},\"first_pass\":{},\
                 \"pass_count\":{},\"first_op\":{},\"op_count\":{},\
                 \"fallback\":{},\"fallback_name\":\"{}\",\
                 \"fallback_surface_index\":{},\
                 \"synthetic_composite_index\":{},\
                 \"cache_hint\":{},\"cache_hint_name\":\"{}\",\
                 \"cache_key_stable\":{},\"bridgeable\":{},\
                 \"pre_renderable\":{},\"cacheable\":{},\
                 \"preserves_island\":{},\
                 \"estimated_temporary_bytes\":{},\
                 \"synthetic_composite_count\":{},\
                 \"kind\":{},\"kind_name\":\"{}\",\
                 \"primary_blocker\":{},\"primary_blocker_name\":\"{}\",\
                 \"blocker_mask\":{},\"blockers\":{}}}",
                placement.chain_index,
                placement.island_index,
                placement.graph_pass_index,
                placement.first_pass,
                placement.pass_count,
                placement.first_op,
                placement.op_count,
                fallback,
                fgfx_fallback_name_id(fallback),
                placement.fallback_surface_index,
                placement.synthetic_composite_index,
                cache_hint,
                fgfx_fallback_cache_hint_name_id(cache_hint),
                placement.cache_key_stable,
                placement.bridgeable,
                placement.pre_renderable,
                placement.cacheable,
                placement.preserves_island,
                placement.estimated_temporary_bytes,
                placement.synthetic_composite_count,
                kind,
                fgfx_fallback_placement_kind_name_id(kind),
                blocker,
                fgfx_fallback_placement_blocker_name_id(blocker),
                placement.blocker_mask,
                fgfx_json_fallback_placement_blockers(placement.blocker_mask)
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"placement_count\":{},\
         \"non_fallback_chain_count\":{},\
         \"ordered_direct_count\":{},\
         \"independent_prerender_count\":{},\
         \"bridged_prerender_count\":{},\
         \"cache_reuse_candidate_count\":{},\"blocked_count\":{},\
         \"bridgeable_count\":{},\"pre_renderable_count\":{},\
         \"cacheable_count\":{},\"preserves_island_count\":{},\
         \"estimated_temporary_bytes\":{},\
         \"synthetic_composite_count\":{},\
         \"role_excluded_count\":{},\"not_software_fallback_count\":{},\
         \"ordered_dependency_count\":{},\"readback_required_count\":{},\
         \"missing_fallback_surface_count\":{},\
         \"missing_synthetic_composite_count\":{},\
         \"bridge_target_mismatch_count\":{},\
         \"workspace_capacity_count\":{},\"barrier_required_count\":{},\
         \"resource_contract_blocker_count\":{},\
         \"abstract_list_not_ready_count\":{},\
         \"source_plan_overflow_count\":{},\
         \"placement_capacity_overflow_count\":{},\
         \"placement_overflow\":{},\"source_plan_overflow\":{},\
         \"chain_overflow\":{},\"island_overflow\":{},\
         \"requirement_overflow\":{},\"contract_overflow\":{},\
         \"abstract_list_overflow\":{},\"placements\":[{}]}}",
        placements.graph,
        placements.placements.len(),
        placements.non_fallback_chain_count,
        placements.ordered_direct_count,
        placements.independent_prerender_count,
        placements.bridged_prerender_count,
        placements.cache_reuse_candidate_count,
        placements.blocked_count,
        placements.bridgeable_count,
        placements.pre_renderable_count,
        placements.cacheable_count,
        placements.preserves_island_count,
        placements.estimated_temporary_bytes,
        placements.synthetic_composite_count,
        placements.role_excluded_count,
        placements.not_software_fallback_count,
        placements.ordered_dependency_count,
        placements.readback_required_count,
        placements.missing_fallback_surface_count,
        placements.missing_synthetic_composite_count,
        placements.bridge_target_mismatch_count,
        placements.workspace_capacity_count,
        placements.barrier_required_count,
        placements.resource_contract_blocker_count,
        placements.abstract_list_not_ready_count,
        placements.source_plan_overflow_count,
        placements.placement_capacity_overflow_count,
        placements.placement_overflow,
        placements.source_plan_overflow,
        placements.chain_overflow,
        placements.island_overflow,
        placements.requirement_overflow,
        placements.contract_overflow,
        placements.abstract_list_overflow,
        items
    )
}

fn fgfx_fallback_workspace_budget_status_id(status: FallbackWorkspaceBudgetStatus) -> u32 {
    match status {
        FallbackWorkspaceBudgetStatus::Skipped => 0,
        FallbackWorkspaceBudgetStatus::Fit => 1,
        FallbackWorkspaceBudgetStatus::Blocked => 2,
        FallbackWorkspaceBudgetStatus::OverBudget => 3,
    }
}

fn fgfx_fallback_workspace_budget_status_name_id(value: u32) -> &'static str {
    match value {
        0 => "skipped",
        1 => "fit",
        2 => "blocked",
        3 => "over_budget",
        _ => "unknown",
    }
}

fn fgfx_fallback_workspace_budget_blocker_id(
    blocker: FallbackWorkspaceBudgetBlocker,
) -> u32 {
    match blocker {
        FallbackWorkspaceBudgetBlocker::None => 0,
        FallbackWorkspaceBudgetBlocker::OrderedDirect => 1,
        FallbackWorkspaceBudgetBlocker::NotWorkspaceCandidate => 2,
        FallbackWorkspaceBudgetBlocker::PlacementBlocked => 3,
        FallbackWorkspaceBudgetBlocker::TemporaryBytes => 4,
        FallbackWorkspaceBudgetBlocker::SyntheticComposites => 5,
        FallbackWorkspaceBudgetBlocker::SourcePlacementOverflow => 6,
        FallbackWorkspaceBudgetBlocker::SourcePlanOverflow => 7,
        FallbackWorkspaceBudgetBlocker::ChainOverflow => 8,
        FallbackWorkspaceBudgetBlocker::IslandOverflow => 9,
        FallbackWorkspaceBudgetBlocker::RequirementOverflow => 10,
        FallbackWorkspaceBudgetBlocker::ContractOverflow => 11,
        FallbackWorkspaceBudgetBlocker::AbstractListOverflow => 12,
        FallbackWorkspaceBudgetBlocker::ReportCapacityOverflow => 13,
    }
}

fn fgfx_fallback_workspace_budget_blocker_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "ordered_direct",
        2 => "not_workspace_candidate",
        3 => "placement_blocked",
        4 => "temporary_bytes",
        5 => "synthetic_composites",
        6 => "source_placement_overflow",
        7 => "source_plan_overflow",
        8 => "chain_overflow",
        9 => "island_overflow",
        10 => "requirement_overflow",
        11 => "contract_overflow",
        12 => "abstract_list_overflow",
        13 => "report_capacity_overflow",
        _ => "unknown",
    }
}

fn fgfx_json_fallback_workspace_budget_blockers(mask: u32) -> String {
    let items = (1u32..=13)
        .filter(|blocker| (mask & (1u32 << blocker)) != 0)
        .map(|blocker| {
            format!(
                "\"{}\"",
                fgfx_fallback_workspace_budget_blocker_name_id(blocker)
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!("[{}]", items)
}

fn fgfx_json_fallback_workspace_budget(
    budget: &FgfxSceneFallbackWorkspaceBudgetDiag,
) -> String {
    let items = budget
        .items
        .iter()
        .map(|item| {
            let fallback = fgfx_fallback_kind_id(item.fallback);
            let placement_kind = fgfx_fallback_placement_kind_id(item.placement_kind);
            let placement_blocker =
                fgfx_fallback_placement_blocker_id(item.placement_primary_blocker);
            let cache_hint = fgfx_fallback_cache_hint_id(item.cache_hint);
            let status = fgfx_fallback_workspace_budget_status_id(item.status);
            let blocker =
                fgfx_fallback_workspace_budget_blocker_id(item.primary_blocker);
            format!(
                "{{\"source_placement_index\":{},\"chain_index\":{},\
                 \"island_index\":{},\"graph_pass_index\":{},\
                 \"first_pass\":{},\"pass_count\":{},\
                 \"first_op\":{},\"op_count\":{},\
                 \"fallback\":{},\"fallback_name\":\"{}\",\
                 \"placement_kind\":{},\"placement_kind_name\":\"{}\",\
                 \"placement_primary_blocker\":{},\
                 \"placement_primary_blocker_name\":\"{}\",\
                 \"placement_blocker_mask\":{},\
                 \"fallback_surface_index\":{},\
                 \"synthetic_composite_index\":{},\
                 \"cache_hint\":{},\"cache_hint_name\":\"{}\",\
                 \"cache_key_stable\":{},\"bridgeable\":{},\
                 \"pre_renderable\":{},\"cacheable\":{},\
                 \"preserves_island\":{},\
                 \"estimated_temporary_bytes\":{},\
                 \"synthetic_composite_count\":{},\
                 \"status\":{},\"status_name\":\"{}\",\
                 \"primary_blocker\":{},\"primary_blocker_name\":\"{}\",\
                 \"blocker_mask\":{},\"blockers\":{}}}",
                item.source_placement_index,
                item.chain_index,
                item.island_index,
                item.graph_pass_index,
                item.first_pass,
                item.pass_count,
                item.first_op,
                item.op_count,
                fallback,
                fgfx_fallback_name_id(fallback),
                placement_kind,
                fgfx_fallback_placement_kind_name_id(placement_kind),
                placement_blocker,
                fgfx_fallback_placement_blocker_name_id(placement_blocker),
                item.placement_blocker_mask,
                item.fallback_surface_index,
                item.synthetic_composite_index,
                cache_hint,
                fgfx_fallback_cache_hint_name_id(cache_hint),
                item.cache_key_stable,
                item.bridgeable,
                item.pre_renderable,
                item.cacheable,
                item.preserves_island,
                item.estimated_temporary_bytes,
                item.synthetic_composite_count,
                status,
                fgfx_fallback_workspace_budget_status_name_id(status),
                blocker,
                fgfx_fallback_workspace_budget_blocker_name_id(blocker),
                item.blocker_mask,
                fgfx_json_fallback_workspace_budget_blockers(item.blocker_mask)
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"item_count\":{},\
         \"fit_count\":{},\"blocked_count\":{},\
         \"skipped_count\":{},\"over_budget_count\":{},\
         \"bridgeable_count\":{},\"pre_renderable_count\":{},\
         \"cacheable_count\":{},\"preserves_island_count\":{},\
         \"estimated_temporary_bytes\":{},\
         \"synthetic_composite_count\":{},\
         \"ordered_direct_count\":{},\
         \"not_workspace_candidate_count\":{},\
         \"placement_blocked_count\":{},\
         \"temporary_bytes_over_budget_count\":{},\
         \"synthetic_composite_over_budget_count\":{},\
         \"source_placement_overflow_count\":{},\
         \"source_plan_overflow_count\":{},\
         \"chain_overflow_count\":{},\"island_overflow_count\":{},\
         \"requirement_overflow_count\":{},\
         \"contract_overflow_count\":{},\
         \"abstract_list_overflow_count\":{},\
         \"report_capacity_overflow_count\":{},\
         \"report_overflow\":{},\"source_placement_overflow\":{},\
         \"source_plan_overflow\":{},\"chain_overflow\":{},\
         \"island_overflow\":{},\"requirement_overflow\":{},\
         \"contract_overflow\":{},\"abstract_list_overflow\":{},\
         \"items\":[{}]}}",
        budget.graph,
        budget.items.len(),
        budget.fit_count,
        budget.blocked_count,
        budget.skipped_count,
        budget.over_budget_count,
        budget.bridgeable_count,
        budget.pre_renderable_count,
        budget.cacheable_count,
        budget.preserves_island_count,
        budget.estimated_temporary_bytes,
        budget.synthetic_composite_count,
        budget.ordered_direct_count,
        budget.not_workspace_candidate_count,
        budget.placement_blocked_count,
        budget.temporary_bytes_over_budget_count,
        budget.synthetic_composite_over_budget_count,
        budget.source_placement_overflow_count,
        budget.source_plan_overflow_count,
        budget.chain_overflow_count,
        budget.island_overflow_count,
        budget.requirement_overflow_count,
        budget.contract_overflow_count,
        budget.abstract_list_overflow_count,
        budget.report_capacity_overflow_count,
        budget.report_overflow,
        budget.source_placement_overflow,
        budget.source_plan_overflow,
        budget.chain_overflow,
        budget.island_overflow,
        budget.requirement_overflow,
        budget.contract_overflow,
        budget.abstract_list_overflow,
        items
    )
}

fn fgfx_resource_requirement_kind_id(kind: ResourceRequirementKind) -> u32 {
    match kind {
        ResourceRequirementKind::GpuReadResource => 0,
        ResourceRequirementKind::GpuWriteTarget => 1,
        ResourceRequirementKind::UploadHandle => 2,
        ResourceRequirementKind::Barrier => 3,
        ResourceRequirementKind::FallbackSurface => 4,
        ResourceRequirementKind::SyntheticComposite => 5,
        ResourceRequirementKind::ReadbackRisk => 6,
    }
}

fn fgfx_resource_requirement_kind_name_id(value: u32) -> &'static str {
    match value {
        0 => "gpu_read_resource",
        1 => "gpu_write_target",
        2 => "upload_handle",
        3 => "barrier",
        4 => "fallback_surface",
        5 => "synthetic_composite",
        6 => "readback_risk",
        _ => "unknown",
    }
}

fn fgfx_capability_blocker_id(blocker: CapabilityBlocker) -> u32 {
    match blocker {
        CapabilityBlocker::None => 0,
        CapabilityBlocker::ProfileDisabled => 1,
        CapabilityBlocker::OpUnsupported => 2,
        CapabilityBlocker::SourceFormatUnsupported => 3,
        CapabilityBlocker::TargetFormatUnsupported => 4,
        CapabilityBlocker::BlendModeUnsupported => 5,
        CapabilityBlocker::StateNotEncodable => 6,
        CapabilityBlocker::ResourceNotEncodable => 7,
        CapabilityBlocker::ThreeDStateUnsupported => 8,
        CapabilityBlocker::MaterialUnsupported => 9,
        CapabilityBlocker::VertexLayoutUnsupported => 10,
        CapabilityBlocker::ValidationFailed => 11,
        CapabilityBlocker::TextureFeedbackUnsupported => 12,
        CapabilityBlocker::CommandListUnavailable => 13,
    }
}

fn fgfx_capability_blocker_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "profile_disabled",
        2 => "op_unsupported",
        3 => "source_format_unsupported",
        4 => "target_format_unsupported",
        5 => "blend_mode_unsupported",
        6 => "state_not_encodable",
        7 => "resource_not_encodable",
        8 => "three_d_state_unsupported",
        9 => "material_unsupported",
        10 => "vertex_layout_unsupported",
        11 => "validation_failed",
        12 => "texture_feedback_unsupported",
        13 => "command_list_unavailable",
        _ => "unknown",
    }
}

fn fgfx_json_capability_rules(rules: &FgfxSceneCapabilityRuleDiag) -> String {
    let items = rules
        .rules
        .iter()
        .map(|rule| {
            let outcome = fgfx_plan_outcome_id(rule.planned_outcome);
            let blocker = fgfx_capability_blocker_id(rule.primary_blocker);
            format!(
                "{{\"graph_pass_index\":{},\"pass_index\":{},\
                 \"op_index\":{},\"command_kind\":{},\
                 \"planned_outcome\":{},\"planned_outcome_name\":\"{}\",\
                 \"native_supported\":{},\"soft_supported\":{},\
                 \"state_command\":{},\"primary_blocker\":{},\
                 \"primary_blocker_name\":\"{}\",\"blocker_mask\":{}}}",
                rule.graph_pass_index,
                rule.pass_index,
                rule.op_index,
                rule.command_kind,
                outcome,
                fgfx_outcome_name_id(outcome),
                rule.native_supported,
                rule.soft_supported,
                rule.state_command,
                blocker,
                fgfx_capability_blocker_name_id(blocker),
                rule.blocker_mask
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"rule_count\":{},\"native_supported_count\":{},\
         \"soft_supported_count\":{},\"state_command_count\":{},\
         \"planned_native_count\":{},\"planned_software_count\":{},\
         \"planned_unsupported_count\":{},\"no_blocker_count\":{},\
         \"profile_disabled_count\":{},\"op_unsupported_count\":{},\
         \"source_format_unsupported_count\":{},\
         \"target_format_unsupported_count\":{},\
         \"blend_mode_unsupported_count\":{},\
         \"state_not_encodable_count\":{},\
         \"resource_not_encodable_count\":{},\
         \"three_d_state_unsupported_count\":{},\
         \"material_unsupported_count\":{},\
         \"vertex_layout_unsupported_count\":{},\
         \"validation_failed_count\":{},\
         \"texture_feedback_unsupported_count\":{},\
         \"command_list_unavailable_count\":{},\
         \"rule_overflow\":{},\"source_pass_overflow\":{},\
         \"rules\":[{}]}}",
        rules.graph,
        rules.rules.len(),
        rules.native_supported_count,
        rules.soft_supported_count,
        rules.state_command_count,
        rules.planned_native_count,
        rules.planned_software_count,
        rules.planned_unsupported_count,
        rules.no_blocker_count,
        rules.profile_disabled_count,
        rules.op_unsupported_count,
        rules.source_format_unsupported_count,
        rules.target_format_unsupported_count,
        rules.blend_mode_unsupported_count,
        rules.state_not_encodable_count,
        rules.resource_not_encodable_count,
        rules.three_d_state_unsupported_count,
        rules.material_unsupported_count,
        rules.vertex_layout_unsupported_count,
        rules.validation_failed_count,
        rules.texture_feedback_unsupported_count,
        rules.command_list_unavailable_count,
        rules.rule_overflow,
        rules.source_pass_overflow,
        items
    )
}

fn fgfx_json_resource_requirements(requirements: &FgfxSceneResourceRequirementDiag) -> String {
    let items = requirements
        .items
        .iter()
        .map(|item| {
            let kind = fgfx_resource_requirement_kind_id(item.kind);
            format!(
                "{{\"chain_index\":{},\"island_index\":{},\
                 \"graph_pass_index\":{},\"pass_index\":{},\
                 \"op_index\":{},\"command_kind\":{},\
                 \"kind\":{},\"kind_name\":\"{}\",\
                 \"resource_id\":{},\"generation\":{},\"anonymous\":{},\
                 \"desired_access\":{},\"completed_access\":{},\
                 \"barrier_count\":{},\"fallback_surface_count\":{},\
                 \"synthetic_composite_count\":{}}}",
                item.chain_index,
                item.island_index,
                item.graph_pass_index,
                item.pass_index,
                item.op_index,
                item.command_kind,
                kind,
                fgfx_resource_requirement_kind_name_id(kind),
                item.resource_id,
                item.generation,
                item.anonymous,
                item.desired_access.0,
                item.completed_access.0,
                item.barrier_count,
                item.fallback_surface_count,
                item.synthetic_composite_count
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"item_count\":{},\
         \"gpu_read_resource_count\":{},\"gpu_write_target_count\":{},\
         \"upload_handle_count\":{},\"barrier_count\":{},\
         \"fallback_surface_count\":{},\"synthetic_composite_count\":{},\
         \"readback_risk_count\":{},\"anonymous_count\":{},\
         \"requirement_overflow\":{},\"readiness_overflow\":{},\
         \"chain_overflow\":{},\"source_plan_overflow\":{},\
         \"fallback_surface_overflow\":{},\"synthetic_composite_overflow\":{},\
         \"items\":[{}]}}",
        requirements.graph,
        requirements.items.len(),
        requirements.gpu_read_resource_count,
        requirements.gpu_write_target_count,
        requirements.upload_handle_count,
        requirements.barrier_count,
        requirements.fallback_surface_count,
        requirements.synthetic_composite_count,
        requirements.readback_risk_count,
        requirements.anonymous_count,
        requirements.requirement_overflow,
        requirements.readiness_overflow,
        requirements.chain_overflow,
        requirements.source_plan_overflow,
        requirements.fallback_surface_overflow,
        requirements.synthetic_composite_overflow,
        items
    )
}

fn fgfx_island_contract_blocker_name_id(value: u32) -> &'static str {
    match value {
        0 => "none",
        1 => "missing_upload_handle",
        2 => "barrier_required",
        3 => "readback_risk",
        4 => "missing_fallback_bridge",
        5 => "fallback_bridge_overflow",
        6 => "requirement_overflow",
        7 => "island_overflow",
        8 => "chain_overflow",
        9 => "source_plan_overflow",
        10 => "contract_capacity_overflow",
        11 => "requirement_capacity_overflow",
        _ => "unknown",
    }
}

fn fgfx_json_island_contract_blockers(mask: u32) -> String {
    let items = (1u32..=11)
        .filter(|blocker| (mask & (1u32 << blocker)) != 0)
        .map(|blocker| format!("\"{}\"", fgfx_island_contract_blocker_name_id(blocker)))
        .collect::<Vec<_>>()
        .join(",");
    format!("[{}]", items)
}

fn fgfx_json_island_resource_contracts(
    contracts: &FgfxSceneIslandResourceContractDiag,
) -> String {
    let contract_items = contracts
        .contracts
        .iter()
        .map(|contract| {
            format!(
                "{{\"island_index\":{},\"graph_pass_index\":{},\
                 \"first_chain\":{},\"chain_count\":{},\
                 \"first_pass\":{},\"pass_count\":{},\
                 \"first_op\":{},\"op_count\":{},\
                 \"first_requirement\":{},\"requirement_count\":{},\
                 \"gpu_read_resource_count\":{},\"gpu_write_target_count\":{},\
                 \"upload_handle_count\":{},\"barrier_count\":{},\
                 \"fallback_surface_count\":{},\"synthetic_composite_count\":{},\
                 \"readback_risk_count\":{},\"anonymous_count\":{},\
                 \"blocker_mask\":{},\"blockers\":{},\
                 \"bridge_satisfied\":{},\"submit_precondition_satisfied\":{}}}",
                contract.island_index,
                contract.graph_pass_index,
                contract.first_chain,
                contract.chain_count,
                contract.first_pass,
                contract.pass_count,
                contract.first_op,
                contract.op_count,
                contract.first_requirement,
                contract.requirement_count,
                contract.gpu_read_resource_count,
                contract.gpu_write_target_count,
                contract.upload_handle_count,
                contract.barrier_count,
                contract.fallback_surface_count,
                contract.synthetic_composite_count,
                contract.readback_risk_count,
                contract.anonymous_count,
                contract.blocker_mask,
                fgfx_json_island_contract_blockers(contract.blocker_mask),
                contract.bridge_satisfied,
                contract.submit_precondition_satisfied,
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    let requirement_items = contracts
        .requirements
        .iter()
        .map(|item| {
            let kind = fgfx_resource_requirement_kind_id(item.kind);
            format!(
                "{{\"source_requirement_index\":{},\"island_index\":{},\
                 \"chain_index\":{},\"graph_pass_index\":{},\
                 \"pass_index\":{},\"op_index\":{},\"command_kind\":{},\
                 \"kind\":{},\"kind_name\":\"{}\",\
                 \"resource_id\":{},\"generation\":{},\"anonymous\":{},\
                 \"desired_access\":{},\"completed_access\":{},\
                 \"barrier_count\":{},\"fallback_surface_count\":{},\
                 \"synthetic_composite_count\":{}}}",
                item.source_requirement_index,
                item.island_index,
                item.chain_index,
                item.graph_pass_index,
                item.pass_index,
                item.op_index,
                item.command_kind,
                kind,
                fgfx_resource_requirement_kind_name_id(kind),
                item.resource_id,
                item.generation,
                item.anonymous,
                item.desired_access.0,
                item.completed_access.0,
                item.barrier_count,
                item.fallback_surface_count,
                item.synthetic_composite_count
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!(
        "{{\"graph\":{},\"contract_count\":{},\"requirement_count\":{},\
         \"gpu_read_resource_count\":{},\"gpu_write_target_count\":{},\
         \"upload_handle_count\":{},\"barrier_count\":{},\
         \"fallback_surface_count\":{},\"synthetic_composite_count\":{},\
         \"readback_risk_count\":{},\"anonymous_count\":{},\
         \"bridge_satisfied_count\":{},\
         \"submit_precondition_satisfied_count\":{},\
         \"unassigned_requirement_count\":{},\
         \"contract_overflow\":{},\"requirement_overflow\":{},\
         \"source_requirement_overflow\":{},\"island_overflow\":{},\
         \"chain_overflow\":{},\"source_plan_overflow\":{},\
         \"fallback_bridge_overflow\":{},\"contracts\":[{}],\
         \"requirements\":[{}]}}",
        contracts.graph,
        contracts.contracts.len(),
        contracts.requirements.len(),
        contracts.gpu_read_resource_count,
        contracts.gpu_write_target_count,
        contracts.upload_handle_count,
        contracts.barrier_count,
        contracts.fallback_surface_count,
        contracts.synthetic_composite_count,
        contracts.readback_risk_count,
        contracts.anonymous_count,
        contracts.bridge_satisfied_count,
        contracts.submit_precondition_satisfied_count,
        contracts.unassigned_requirement_count,
        contracts.contract_overflow,
        contracts.requirement_overflow,
        contracts.source_requirement_overflow,
        contracts.island_overflow,
        contracts.chain_overflow,
        contracts.source_plan_overflow,
        contracts.fallback_bridge_overflow,
        contract_items,
        requirement_items
    )
}

fn fgfx_status_name_id(status: i32) -> &'static str {
    match status {
        0 => "ok",
        -1 => "invalid",
        -2 => "no_mem",
        -3 => "unsupported",
        -4 => "overflow",
        _ => "unknown",
    }
}

fn fgfx_selected_role_is_candidate(role: &str) -> bool {
    role == "blitter2d" || role == "nemap"
}

fn fgfx_selected_role_tie_rank(role: &str) -> i32 {
    match role {
        "nemap" => 0,
        "blitter2d" => 1,
        _ => 99,
    }
}

fn fgfx_selected_inclusion_class(preview: &FgfxSceneBackendPreview) -> &'static str {
    if preview.candidate_for_hardware_island {
        "hardware_candidate_scaffold"
    } else if preview.role == "soft" || preview.draws_pixels {
        "software_oracle_baseline"
    } else if preview.role == "trace" || preview.records_diagnostics {
        "diagnostics_recorder_baseline"
    } else {
        "excluded_baseline"
    }
}

fn fgfx_selected_preview_has_overflow(preview: &FgfxSceneBackendPreview) -> bool {
    preview.chains.chain_overflow
        || preview.islands.island_overflow
        || preview.requirements.requirement_overflow
        || preview.island_contracts.contract_overflow
        || preview.island_contracts.requirement_overflow
        || preview.capability_rules.rule_overflow
        || preview.cost_policy.decision_overflow
        || preview.cost_policy.readiness_overflow
        || preview.cost_policy.requirement_overflow
        || preview.cost_policy.chain_overflow
        || preview.cost_policy.source_plan_overflow
        || preview.dry_run_encode.item_overflow
        || preview.abstract_lists.list_overflow
        || preview.abstract_lists.packet_overflow
        || preview.fallback_placement.placement_overflow
        || preview.fallback_placement.source_plan_overflow
}

fn fgfx_selected_candidate_reason(preview: &FgfxSceneBackendPreview) -> &'static str {
    if !fgfx_selected_role_is_candidate(preview.role) {
        "role_excluded"
    } else if !preview.ok {
        "preview_error"
    } else if fgfx_selected_preview_has_overflow(preview) {
        "preview_overflow"
    } else if !preview.candidate_for_hardware_island {
        "not_hardware_candidate"
    } else if preview.abstract_lists.ready_for_future_submit_count == 0 {
        "no_ready_abstract_list"
    } else {
        "selectable"
    }
}

fn fgfx_selected_candidate_better(
    a: &FgfxSceneBackendPreview,
    b: &FgfxSceneBackendPreview,
) -> bool {
    if a.abstract_lists.ready_for_future_submit_count
        != b.abstract_lists.ready_for_future_submit_count
    {
        return a.abstract_lists.ready_for_future_submit_count
            > b.abstract_lists.ready_for_future_submit_count;
    }
    if a.dry_run_encode.encoded_count != b.dry_run_encode.encoded_count {
        return a.dry_run_encode.encoded_count > b.dry_run_encode.encoded_count;
    }
    if a.abstract_lists.blocked_count != b.abstract_lists.blocked_count {
        return a.abstract_lists.blocked_count < b.abstract_lists.blocked_count;
    }
    if a.abstract_lists.packets.len() != b.abstract_lists.packets.len() {
        return a.abstract_lists.packets.len() < b.abstract_lists.packets.len();
    }
    fgfx_selected_role_tie_rank(a.role) < fgfx_selected_role_tie_rank(b.role)
}

fn fgfx_selected_find_role<'a>(
    previews: &'a [FgfxSceneBackendPreview],
    role: &str,
) -> Option<(usize, &'a FgfxSceneBackendPreview)> {
    previews
        .iter()
        .enumerate()
        .find(|(_, preview)| preview.role == role)
}

fn fgfx_json_selected_metrics(preview: &FgfxSceneBackendPreview) -> String {
    let candidate_submit_count = if preview.candidate_for_hardware_island {
        preview.readiness.submit_candidate_count
    } else {
        0
    };
    let candidate_native_island_count = if preview.candidate_for_hardware_island {
        preview.islands.native_island_count
    } else {
        0
    };
    format!(
        "{{\"abstract_ready_for_future_submit_count\":{},\
         \"abstract_ready_count\":{},\"abstract_blocked_count\":{},\
         \"abstract_packet_count\":{},\"dry_run_encoded_count\":{},\
         \"dry_run_blocked_count\":{},\"dry_run_skipped_count\":{},\
         \"cost_policy_accepted_count\":{},\"candidate_submit_count\":{},\
         \"candidate_native_island_count\":{},\"native_island_count\":{},\
         \"chain_count\":{},\"real_submit_count\":0,\
         \"fallback_placement_count\":{},\
         \"fallback_placement_bridged_prerender_count\":{},\
         \"fallback_placement_bridgeable_count\":{},\
         \"fallback_placement_pre_renderable_count\":{},\
         \"fallback_placement_cacheable_count\":{},\
         \"fallback_placement_blocked_count\":{},\
         \"preview_overflow\":{},\"ok\":{},\"real_submit\":false,\
         \"candidate_for_hardware_island\":{}}}",
        preview.abstract_lists.ready_for_future_submit_count,
        preview.abstract_lists.ready_count,
        preview.abstract_lists.blocked_count,
        preview.abstract_lists.packets.len(),
        preview.dry_run_encode.encoded_count,
        preview.dry_run_encode.blocked_count,
        preview.dry_run_encode.skipped_count,
        preview.cost_policy.accepted_count,
        candidate_submit_count,
        candidate_native_island_count,
        preview.islands.native_island_count,
        preview.chains.chains.len(),
        preview.fallback_placement.placements.len(),
        preview.fallback_placement.bridged_prerender_count,
        preview.fallback_placement.bridgeable_count,
        preview.fallback_placement.pre_renderable_count,
        preview.fallback_placement.cacheable_count,
        preview.fallback_placement.blocked_count,
        fgfx_selected_preview_has_overflow(preview),
        preview.ok,
        preview.candidate_for_hardware_island
    )
}

fn fgfx_json_selected_resource_summary(
    preview: Option<&FgfxSceneBackendPreview>,
) -> String {
    let Some(preview) = preview else {
        return "{\"resource_requirement_count\":0,\"gpu_read_resource_count\":0,\
                \"gpu_write_target_count\":0,\"upload_handle_count\":0,\
                \"resource_barrier_count\":0,\
                \"island_resource_contract_count\":0,\
                \"island_resource_requirement_count\":0,\
                \"island_contract_submit_precondition_satisfied_count\":0,\
                \"island_contract_upload_handle_count\":0,\
                \"island_contract_barrier_count\":0,\
                \"island_contract_readback_risk_count\":0,\
                \"abstract_list_count\":0,\
                \"abstract_ready_for_future_submit_count\":0,\
                \"command_list_split_segment_count\":0,\
                \"command_list_split_ready_for_future_submit_count\":0,\
                \"encode_adapter_item_count\":0,\
                \"encode_adapter_ready_for_future_submit_count\":0}"
            .to_string();
    };
    format!(
        "{{\"resource_requirement_count\":{},\"gpu_read_resource_count\":{},\
         \"gpu_write_target_count\":{},\"upload_handle_count\":{},\
         \"resource_barrier_count\":{},\
         \"island_resource_contract_count\":{},\
         \"island_resource_requirement_count\":{},\
         \"island_contract_submit_precondition_satisfied_count\":{},\
         \"island_contract_upload_handle_count\":{},\
         \"island_contract_barrier_count\":{},\
         \"island_contract_readback_risk_count\":{},\
         \"abstract_list_count\":{},\
         \"abstract_ready_for_future_submit_count\":{},\
         \"command_list_split_segment_count\":{},\
         \"command_list_split_ready_for_future_submit_count\":{},\
         \"encode_adapter_item_count\":{},\
         \"encode_adapter_ready_for_future_submit_count\":{}}}",
        preview.requirements.items.len(),
        preview.requirements.gpu_read_resource_count,
        preview.requirements.gpu_write_target_count,
        preview.requirements.upload_handle_count,
        preview.requirements.barrier_count,
        preview.island_contracts.contracts.len(),
        preview.island_contracts.requirements.len(),
        preview.island_contracts.submit_precondition_satisfied_count,
        preview.island_contracts.upload_handle_count,
        preview.island_contracts.barrier_count,
        preview.island_contracts.readback_risk_count,
        preview.abstract_lists.lists.len(),
        preview.abstract_lists.ready_for_future_submit_count,
        preview.command_list_splits.segments.len(),
        preview.command_list_splits.ready_for_future_submit_count,
        preview.encode_adapter.items.len(),
        preview.encode_adapter.ready_for_future_submit_count
    )
}

fn fgfx_json_selected_fallback_summary(
    preview: Option<&FgfxSceneBackendPreview>,
) -> String {
    let Some(preview) = preview else {
        return "{\"placement_count\":0,\"ordered_direct_count\":0,\
                \"independent_prerender_count\":0,\
                \"bridged_prerender_count\":0,\
                \"cache_reuse_candidate_count\":0,\"blocked_count\":0,\
                \"bridgeable_count\":0,\"pre_renderable_count\":0,\
                \"cacheable_count\":0,\"preserves_island_count\":0,\
                \"estimated_temporary_bytes\":0,\
                \"synthetic_composite_count\":0}"
            .to_string();
    };
    let placement = &preview.fallback_placement;
    format!(
        "{{\"placement_count\":{},\"ordered_direct_count\":{},\
         \"independent_prerender_count\":{},\"bridged_prerender_count\":{},\
         \"cache_reuse_candidate_count\":{},\"blocked_count\":{},\
         \"bridgeable_count\":{},\"pre_renderable_count\":{},\
         \"cacheable_count\":{},\"preserves_island_count\":{},\
         \"estimated_temporary_bytes\":{},\"synthetic_composite_count\":{}}}",
        placement.placements.len(),
        placement.ordered_direct_count,
        placement.independent_prerender_count,
        placement.bridged_prerender_count,
        placement.cache_reuse_candidate_count,
        placement.blocked_count,
        placement.bridgeable_count,
        placement.pre_renderable_count,
        placement.cacheable_count,
        placement.preserves_island_count,
        placement.estimated_temporary_bytes,
        placement.synthetic_composite_count
    )
}

fn fgfx_json_selected_workspace_budget_summary(
    preview: Option<&FgfxSceneBackendPreview>,
) -> String {
    let Some(preview) = preview else {
        return "{\"item_count\":0,\"fit_count\":0,\"blocked_count\":0,\
                \"skipped_count\":0,\"over_budget_count\":0,\
                \"bridgeable_count\":0,\"pre_renderable_count\":0,\
                \"cacheable_count\":0,\"preserves_island_count\":0,\
                \"estimated_temporary_bytes\":0,\
                \"synthetic_composite_count\":0,\
                \"placement_blocked_count\":0,\
                \"temporary_bytes_over_budget_count\":0,\
                \"synthetic_composite_over_budget_count\":0,\
                \"source_placement_overflow_count\":0,\
                \"source_plan_overflow_count\":0,\
                \"chain_overflow_count\":0,\"island_overflow_count\":0,\
                \"requirement_overflow_count\":0,\
                \"contract_overflow_count\":0,\
                \"abstract_list_overflow_count\":0,\
                \"report_capacity_overflow_count\":0,\
                \"report_overflow\":false,\
                \"source_placement_overflow\":false,\
                \"source_plan_overflow\":false,\
                \"chain_overflow\":false,\"island_overflow\":false,\
                \"requirement_overflow\":false,\
                \"contract_overflow\":false,\
                \"abstract_list_overflow\":false}"
            .to_string();
    };
    let budget = &preview.fallback_workspace_budget;
    format!(
        "{{\"item_count\":{},\"fit_count\":{},\"blocked_count\":{},\
         \"skipped_count\":{},\"over_budget_count\":{},\
         \"bridgeable_count\":{},\"pre_renderable_count\":{},\
         \"cacheable_count\":{},\"preserves_island_count\":{},\
         \"estimated_temporary_bytes\":{},\
         \"synthetic_composite_count\":{},\
         \"placement_blocked_count\":{},\
         \"temporary_bytes_over_budget_count\":{},\
         \"synthetic_composite_over_budget_count\":{},\
         \"source_placement_overflow_count\":{},\
         \"source_plan_overflow_count\":{},\
         \"chain_overflow_count\":{},\"island_overflow_count\":{},\
         \"requirement_overflow_count\":{},\
         \"contract_overflow_count\":{},\
         \"abstract_list_overflow_count\":{},\
         \"report_capacity_overflow_count\":{},\
         \"report_overflow\":{},\"source_placement_overflow\":{},\
         \"source_plan_overflow\":{},\"chain_overflow\":{},\
         \"island_overflow\":{},\"requirement_overflow\":{},\
         \"contract_overflow\":{},\"abstract_list_overflow\":{}}}",
        budget.items.len(),
        budget.fit_count,
        budget.blocked_count,
        budget.skipped_count,
        budget.over_budget_count,
        budget.bridgeable_count,
        budget.pre_renderable_count,
        budget.cacheable_count,
        budget.preserves_island_count,
        budget.estimated_temporary_bytes,
        budget.synthetic_composite_count,
        budget.placement_blocked_count,
        budget.temporary_bytes_over_budget_count,
        budget.synthetic_composite_over_budget_count,
        budget.source_placement_overflow_count,
        budget.source_plan_overflow_count,
        budget.chain_overflow_count,
        budget.island_overflow_count,
        budget.requirement_overflow_count,
        budget.contract_overflow_count,
        budget.abstract_list_overflow_count,
        budget.report_capacity_overflow_count,
        budget.report_overflow,
        budget.source_placement_overflow,
        budget.source_plan_overflow,
        budget.chain_overflow,
        budget.island_overflow,
        budget.requirement_overflow,
        budget.contract_overflow,
        budget.abstract_list_overflow
    )
}

fn fgfx_json_selected_execution_manifest(previews: &[FgfxSceneBackendPreview]) -> String {
    let candidate_roles = ["blitter2d", "nemap"];
    let baseline_roles = ["soft", "trace"];
    let mut selected: Option<(usize, &FgfxSceneBackendPreview)> = None;
    let mut has_candidate = false;
    for role in candidate_roles {
        let Some((index, preview)) = fgfx_selected_find_role(previews, role) else {
            continue;
        };
        has_candidate = true;
        if fgfx_selected_candidate_reason(preview) != "selectable" {
            continue;
        }
        if selected
            .map(|(_, current)| fgfx_selected_candidate_better(preview, current))
            .unwrap_or(true)
        {
            selected = Some((index, preview));
        }
    }

    let (status, primary_reason) = if selected.is_some() {
        ("selected", "ready_abstract_list")
    } else if has_candidate {
        let mut reason = "no_selectable_candidate";
        for candidate_reason in [
            "preview_error",
            "real_submit_enabled",
            "preview_overflow",
            "not_hardware_candidate",
            "no_ready_abstract_list",
        ] {
            if candidate_roles.iter().any(|role| {
                fgfx_selected_find_role(previews, role)
                    .map(|(_, preview)| fgfx_selected_candidate_reason(preview) == candidate_reason)
                    .unwrap_or(false)
            }) {
                reason = candidate_reason;
                break;
            }
        }
        ("blocked", reason)
    } else {
        ("no_candidate", "no_candidate_role")
    };

    let selected_role_json = selected
        .map(|(_, preview)| format!("\"{}\"", preview.role))
        .unwrap_or_else(|| "null".to_string());
    let selected_preview_index: i32 = selected
        .map(|(index, _)| index as i32)
        .unwrap_or(-1);
    let selected_metrics = selected
        .map(|(_, preview)| fgfx_json_selected_metrics(preview))
        .unwrap_or_else(|| "null".to_string());
    let has_ready = selected
        .map(|(_, preview)| preview.abstract_lists.ready_for_future_submit_count > 0)
        .unwrap_or(false);
    let selected_preview_error = selected
        .map(|(_, preview)| !preview.ok)
        .unwrap_or(false);
    let selected_preview_overflow = selected
        .map(|(_, preview)| fgfx_selected_preview_has_overflow(preview))
        .unwrap_or(false);

    let candidate_items = candidate_roles
        .iter()
        .filter_map(|role| fgfx_selected_find_role(previews, role))
        .map(|(index, preview)| {
            let reason = fgfx_selected_candidate_reason(preview);
            format!(
                "{{\"role\":\"{}\",\"preview_index\":{},\
                 \"role_class\":\"{}\",\"inclusion_class\":\"{}\",\
                 \"selectable\":{},\"reason\":\"{}\",\"metrics\":{}}}",
                preview.role,
                index,
                preview.role_class,
                fgfx_selected_inclusion_class(preview),
                reason == "selectable",
                reason,
                fgfx_json_selected_metrics(preview)
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    let excluded_items = baseline_roles
        .iter()
        .filter_map(|role| fgfx_selected_find_role(previews, role))
        .map(|(index, preview)| {
            format!(
                "{{\"role\":\"{}\",\"preview_index\":{}}}",
                preview.role, index
            )
        })
        .collect::<Vec<_>>()
        .join(",");

    let unit_items = selected
        .map(|(preview_index, preview)| {
            preview
                .encode_adapter
                .items
                .iter()
                .enumerate()
                .map(|(unit_index, item)| {
                    let status = fgfx_encode_adapter_status_id(item.status);
                    let blocker = fgfx_encode_adapter_blocker_id(item.primary_blocker);
                    format!(
                        "{{\"unit_index\":{},\"source_preview_index\":{},\
                         \"source_role\":\"{}\",\
                         \"source_list_index\":{},\"segment_index\":{},\
                         \"island_index\":{},\"graph_pass_index\":{},\
                         \"first_chain\":{},\"chain_count\":{},\
                         \"first_pass\":{},\"pass_count\":{},\
                         \"first_op\":{},\"op_count\":{},\
                         \"first_packet\":{},\"packet_count\":{},\
                         \"status\":{},\"status_name\":\"{}\",\
                         \"primary_blocker\":{},\"primary_blocker_name\":\"{}\",\
                         \"blocker_mask\":{},\"blockers\":{},\
                         \"ready_for_future_submit\":{},\
                         \"continuation_index\":{},\
                         \"rebind_target_needed\":{},\
                         \"rebind_resources_needed\":{},\
                         \"bind_target_count\":{},\"bind_resource_count\":{},\
                         \"barrier_count\":{},\"command_count\":{},\
                         \"fallback_surface_count\":{},\
                         \"fallback_composite_count\":{},\
                         \"readback_blocker_count\":{},\
                         \"estimated_packet_count\":{},\
                         \"estimated_packet_bytes\":{}}}",
                        unit_index,
                        preview_index,
                        preview.role,
                        item.source_list_index,
                        item.segment_index,
                        item.island_index,
                        item.graph_pass_index,
                        item.first_chain,
                        item.chain_count,
                        item.first_pass,
                        item.pass_count,
                        item.first_op,
                        item.op_count,
                        item.first_packet,
                        item.packet_count,
                        status,
                        fgfx_encode_adapter_status_name_id(status),
                        blocker,
                        fgfx_encode_adapter_blocker_name_id(blocker),
                        item.blocker_mask,
                        fgfx_json_encode_adapter_blockers(item.blocker_mask),
                        item.ready_for_future_submit,
                        item.continuation_index,
                        item.rebind_target_needed,
                        item.rebind_resources_needed,
                        item.bind_target_count,
                        item.bind_resource_count,
                        item.barrier_count,
                        item.command_count,
                        item.fallback_surface_count,
                        item.fallback_composite_count,
                        item.readback_blocker_count,
                        item.estimated_packet_count,
                        item.estimated_packet_bytes
                    )
                })
                .collect::<Vec<_>>()
                .join(",")
        })
        .unwrap_or_default();

    let fallback_items = selected
        .map(|(preview_index, preview)| {
            preview
                .fallback_placement
                .placements
                .iter()
                .enumerate()
                .map(|(placement_index, placement)| {
                    let fallback = fgfx_fallback_kind_id(placement.fallback);
                    let cache_hint = fgfx_fallback_cache_hint_id(placement.cache_hint);
                    let kind = fgfx_fallback_placement_kind_id(placement.kind);
                    let blocker =
                        fgfx_fallback_placement_blocker_id(placement.primary_blocker);
                    format!(
                        "{{\"placement_index\":{},\"source_preview_index\":{},\
                         \"source_role\":\"{}\",\
                         \"chain_index\":{},\"island_index\":{},\
                         \"graph_pass_index\":{},\"first_pass\":{},\
                         \"pass_count\":{},\"first_op\":{},\"op_count\":{},\
                         \"fallback\":{},\"fallback_name\":\"{}\",\
                         \"fallback_surface_index\":{},\
                         \"synthetic_composite_index\":{},\
                         \"cache_hint\":{},\"cache_hint_name\":\"{}\",\
                         \"cache_key_stable\":{},\"bridgeable\":{},\
                         \"pre_renderable\":{},\"cacheable\":{},\
                         \"preserves_island\":{},\
                         \"estimated_temporary_bytes\":{},\
                         \"synthetic_composite_count\":{},\
                         \"kind\":{},\"kind_name\":\"{}\",\
                         \"primary_blocker\":{},\"primary_blocker_name\":\"{}\",\
                         \"blocker_mask\":{},\"blockers\":{}}}",
                        placement_index,
                        preview_index,
                        preview.role,
                        placement.chain_index,
                        placement.island_index,
                        placement.graph_pass_index,
                        placement.first_pass,
                        placement.pass_count,
                        placement.first_op,
                        placement.op_count,
                        fallback,
                        fgfx_fallback_name_id(fallback),
                        placement.fallback_surface_index,
                        placement.synthetic_composite_index,
                        cache_hint,
                        fgfx_fallback_cache_hint_name_id(cache_hint),
                        placement.cache_key_stable,
                        placement.bridgeable,
                        placement.pre_renderable,
                        placement.cacheable,
                        placement.preserves_island,
                        placement.estimated_temporary_bytes,
                        placement.synthetic_composite_count,
                        kind,
                        fgfx_fallback_placement_kind_name_id(kind),
                        blocker,
                        fgfx_fallback_placement_blocker_name_id(blocker),
                        placement.blocker_mask,
                        fgfx_json_fallback_placement_blockers(placement.blocker_mask)
                    )
                })
                .collect::<Vec<_>>()
                .join(",")
        })
        .unwrap_or_default();

    let selected_preview = selected.map(|(_, preview)| preview);
    let adapter = selected_preview.map(|preview| &preview.encode_adapter);
    format!(
        "{{\"version\":1,\"policy\":\"raw_metric_selection\",\
         \"weighted\":false,\
         \"candidate_role_names\":[\"blitter2d\",\"nemap\"],\
         \"baseline_role_names\":[\"soft\",\"trace\"],\
         \"tie_break_order\":[\"nemap\",\"blitter2d\"],\
         \"status\":\"{}\",\"selected_role\":{},\
         \"selected_preview_index\":{},\"primary_reason\":\"{}\",\
         \"has_ready_abstract_lists\":{},\
         \"selected_real_submit\":false,\
         \"selected_preview_error\":{},\
         \"selected_preview_overflow\":{},\
         \"selected_metrics\":{},\"candidate_roles\":[{}],\
         \"excluded_roles\":[{}],\"resource_summary\":{},\
         \"fallback_summary\":{},\"workspace_budget_summary\":{},\
         \"execution_unit_count\":{},\"accepted_count\":{},\
         \"blocked_count\":{},\"skipped_count\":{},\
         \"ready_for_future_submit_count\":{},\
         \"estimated_packet_count\":{},\"estimated_packet_bytes\":{},\
         \"execution_units\":[{}],\
         \"fallback_placement_count\":{},\"fallback_placements\":[{}]}}",
        status,
        selected_role_json,
        selected_preview_index,
        primary_reason,
        has_ready,
        selected_preview_error,
        selected_preview_overflow,
        selected_metrics,
        candidate_items,
        excluded_items,
        fgfx_json_selected_resource_summary(selected_preview),
        fgfx_json_selected_fallback_summary(selected_preview),
        fgfx_json_selected_workspace_budget_summary(selected_preview),
        adapter.map(|adapter| adapter.items.len()).unwrap_or(0),
        adapter.map(|adapter| adapter.accepted_count).unwrap_or(0),
        adapter.map(|adapter| adapter.blocked_count).unwrap_or(0),
        adapter.map(|adapter| adapter.skipped_count).unwrap_or(0),
        adapter
            .map(|adapter| adapter.ready_for_future_submit_count)
            .unwrap_or(0),
        adapter
            .map(|adapter| adapter.estimated_packet_count)
            .unwrap_or(0),
        adapter
            .map(|adapter| adapter.estimated_packet_bytes)
            .unwrap_or(0),
        unit_items,
        selected_preview
            .map(|preview| preview.fallback_placement.placements.len())
            .unwrap_or(0),
        fallback_items
    )
}

fn fgfx_json_backend_previews(previews: &[FgfxSceneBackendPreview]) -> String {
    let items = previews
        .iter()
        .map(|preview| {
            let backend_kind = fgfx_backend_kind_id(preview.backend_kind);
            let graph_stats = preview
                .graph_stats
                .as_ref()
                .map(fgfx_json_graph_stats)
                .unwrap_or_else(|| "null".to_string());
            format!(
                "{{\"role\":\"{}\",\"name\":\"{}\",\"role_class\":\"{}\",\
                 \"draws_pixels\":{},\"encodes_commands\":{},\
                 \"records_diagnostics\":{},\"candidate_for_hardware_island\":{},\
                 \"graph\":{},\"ok\":{},\
                 \"status\":{},\"status_name\":\"{}\",\"real_submit\":false,\
                 \"backend_kind\":{},\"backend_kind_name\":\"{}\",\
                 \"plan\":{{\"pass_count\":{},\"backend_kind\":{},\
                 \"backend_kind_name\":\"{}\",\"cost\":{},\"stats\":{},\
                 \"graph_stats\":{}}},\"chains\":{},\"islands\":{},\
                 \"chain_readiness\":{},\"resource_requirements\":{},\
                 \"island_resource_contracts\":{},\
                 \"capability_rules\":{},\"cost_policy\":{},\
                 \"dry_run_encode\":{},\
                 \"abstract_command_lists\":{},\
                 \"command_list_splits\":{},\
                 \"encode_adapter\":{},\
                 \"fallback_placement\":{},\
                 \"fallback_workspace_budget\":{}}}",
                preview.role,
                preview.name,
                preview.role_class,
                preview.draws_pixels,
                preview.encodes_commands,
                preview.records_diagnostics,
                preview.candidate_for_hardware_island,
                preview.graph,
                preview.ok,
                preview.status,
                fgfx_status_name_id(preview.status),
                backend_kind,
                fgfx_backend_kind_name_id(backend_kind),
                preview.stats.pass_count,
                backend_kind,
                fgfx_backend_kind_name_id(backend_kind),
                fgfx_json_cost(&preview.cost),
                fgfx_json_stats(&preview.stats),
                graph_stats,
                fgfx_json_chains(&preview.chains),
                fgfx_json_islands(&preview.islands),
                fgfx_json_chain_readiness(&preview.readiness),
                fgfx_json_resource_requirements(&preview.requirements),
                fgfx_json_island_resource_contracts(&preview.island_contracts),
                fgfx_json_capability_rules(&preview.capability_rules),
                fgfx_json_cost_policy(&preview.cost_policy),
                fgfx_json_dry_run_encode(&preview.dry_run_encode),
                fgfx_json_abstract_command_lists(&preview.abstract_lists),
                fgfx_json_command_list_splits(&preview.command_list_splits),
                fgfx_json_encode_adapter(&preview.encode_adapter),
                fgfx_json_fallback_placement(&preview.fallback_placement),
                fgfx_json_fallback_workspace_budget(
                    &preview.fallback_workspace_budget
                )
            )
        })
        .collect::<Vec<_>>()
        .join(",");
    format!("[{}]", items)
}

fn fgfx_json_event(event: &TraceEvent) -> String {
    let kind = fgfx_trace_kind_id(event.kind);
    let pass_kind = event.pass_kind.map(fgfx_render_pass_kind_id).unwrap_or(0);
    let outcome = event.outcome.map(fgfx_plan_outcome_id).unwrap_or(0);
    let fallback = event.fallback.map(fgfx_fallback_kind_id).unwrap_or(0);
    let barrier = event.barrier.map(fgfx_barrier_id).unwrap_or(0);
    let backend_kind = fgfx_backend_kind_id(event.backend_kind);
    format!(
        "{{\"kind\":{},\"kind_name\":\"{}\",\"pass_index\":{},\"op_index\":{},\
         \"count\":{},\"command_kind\":{},\"bounds\":{},\"pass_kind\":{},\
         \"pass_kind_name\":\"{}\",\"outcome\":{},\"outcome_name\":\"{}\",\
         \"fallback\":{},\"fallback_name\":\"{}\",\"barrier\":{},\
         \"barrier_name\":\"{}\",\"backend_kind\":{},\"backend_kind_name\":\"{}\",\
         \"cost\":{},\"flags\":{},\"flags_decoded\":{}}}",
        kind,
        fgfx_trace_kind_name_id(kind),
        event.pass_index,
        event.op_index,
        event.count,
        event.command_kind,
        fgfx_json_rect(event.bounds),
        pass_kind,
        fgfx_pass_kind_name_id(pass_kind),
        outcome,
        fgfx_outcome_name_id(outcome),
        fallback,
        fgfx_fallback_name_id(fallback),
        barrier,
        fgfx_barrier_name_id(barrier),
        backend_kind,
        fgfx_backend_kind_name_id(backend_kind),
        fgfx_json_cost(&event.cost),
        event.flags,
        fgfx_json_flags_decoded(event.kind, event.flags)
    )
}

fn fgfx_scene_diag_finish() -> Result<String, String> {
    FGFX_SCENE_DIAG_STATE.with(|cell| {
        let Some(state) = cell.borrow_mut().take() else {
            return Err("diagnostics were not initialized".to_string());
        };
        if let Some(error) = state.error {
            return Err(error);
        }

        let mut json = format!(
            "{{\n  \"version\": 1,\n  \"scene\": \"{}\",\n  \"profile\": \"{}\",\
             \n  \"target\": {{\"width\": {}, \"height\": {}, \"format\": \"RGBA8888\"}},\
             \n  \"implementation\": \"{}\",\n  \"plan\": {{\"pass_count\": {}, \
             \"backend_kind\": {}, \"cost\": {}, \"stats\": {}, \"graph_stats\": {}}},\
             \n  \"schedule\": {},\
             \n  \"chains\": {},\
             \n  \"islands\": {},\
             \n  \"chain_readiness\": {},\
             \n  \"resource_requirements\": {},\
             \n  \"island_resource_contracts\": {},\
             \n  \"capability_rules\": {},\
             \n  \"cost_policy\": {},\
             \n  \"dry_run_encode\": {},\
             \n  \"abstract_command_lists\": {},\
             \n  \"command_list_splits\": {},\
             \n  \"encode_adapter\": {},\
             \n  \"fallback_placement\": {},\
             \n  \"fallback_workspace_budget\": {},\
             \n  \"selected_execution_manifest\": {},\
             \n  \"backend_previews\": {},\
             \n  \"events\": [",
            state.scene,
            state.profile,
            state.width,
            state.height,
            state.implementation,
            state.stats.pass_count,
            fgfx_backend_kind_id(state.backend_kind),
            fgfx_json_cost(&state.cost),
            fgfx_json_stats(&state.stats),
            state
                .graph_stats
                .as_ref()
                .map(fgfx_json_graph_stats)
                .unwrap_or_else(|| "null".to_string()),
            state
                .schedule
                .as_ref()
                .map(fgfx_json_schedule)
                .unwrap_or_else(|| "null".to_string()),
            state
                .chains
                .as_ref()
                .map(fgfx_json_chains)
                .unwrap_or_else(|| "null".to_string()),
            state
                .islands
                .as_ref()
                .map(fgfx_json_islands)
                .unwrap_or_else(|| "null".to_string()),
            state
                .readiness
                .as_ref()
                .map(fgfx_json_chain_readiness)
                .unwrap_or_else(|| "null".to_string()),
            state
                .requirements
                .as_ref()
                .map(fgfx_json_resource_requirements)
                .unwrap_or_else(|| "null".to_string()),
            state
                .island_contracts
                .as_ref()
                .map(fgfx_json_island_resource_contracts)
                .unwrap_or_else(|| "null".to_string()),
            state
                .capability_rules
                .as_ref()
                .map(fgfx_json_capability_rules)
                .unwrap_or_else(|| "null".to_string()),
            state
                .cost_policy
                .as_ref()
                .map(fgfx_json_cost_policy)
                .unwrap_or_else(|| "null".to_string()),
            state
                .dry_run_encode
                .as_ref()
                .map(fgfx_json_dry_run_encode)
                .unwrap_or_else(|| "null".to_string()),
            state
                .abstract_lists
                .as_ref()
                .map(fgfx_json_abstract_command_lists)
                .unwrap_or_else(|| "null".to_string()),
            state
                .command_list_splits
                .as_ref()
                .map(fgfx_json_command_list_splits)
                .unwrap_or_else(|| "null".to_string()),
            state
                .encode_adapter
                .as_ref()
                .map(fgfx_json_encode_adapter)
                .unwrap_or_else(|| "null".to_string()),
            state
                .fallback_placement
                .as_ref()
                .map(fgfx_json_fallback_placement)
                .unwrap_or_else(|| "null".to_string()),
            state
                .fallback_workspace_budget
                .as_ref()
                .map(fgfx_json_fallback_workspace_budget)
                .unwrap_or_else(|| "null".to_string()),
            fgfx_json_selected_execution_manifest(&state.backend_previews),
            fgfx_json_backend_previews(&state.backend_previews)
        );
        for (index, event) in state.events.iter().enumerate() {
            if index != 0 {
                json.push(',');
            }
            json.push_str("\n    ");
            json.push_str(&fgfx_json_event(event));
        }
        json.push_str("\n  ]\n}\n");
        Ok(json)
    })
}

fn fgfx_scene_run_diagnostics(
    render: fn() -> Surface,
    implementation: &str,
    scene: &'static str,
    profile: &'static str,
    width: u32,
    height: u32,
) -> Result<String, String> {
    fgfx_scene_diag_begin(implementation, scene, profile, width, height);
    let _ = render();
    fgfx_scene_diag_finish()
}
"""


def generate_rust_scenes(vectors: list[tuple[Path, dict]], output: Path) -> None:
    # 中文：Rust scene dump 必须与 C dump 输出 normalized-identical JSON。
    # EN: Rust scene dumps must produce JSON that normalizes identically with C
    #     dumps.
    lines = [
        "// Generated by tools/fgfx_vector_codegen.py. Do not edit.",
        "",
        "use fgfx_diagnostics::*;",
        "",
        "pub struct VectorScene {",
        "    pub name: &'static str,",
        "    pub profile: &'static str,",
        "    pub width: u32,",
        "    pub height: u32,",
        "    pub render: fn() -> Surface,",
        "    pub diagnostics: fn(&str) -> Result<String, String>,",
        "}",
        "",
    ]
    lines.extend(RUST_SCENE_DIAG_HELPERS.strip().splitlines())
    lines.append("")

    render_names: list[tuple[str, str, str, str, int, int]] = []
    for path, vector in vectors:
        scene_name = vector.get("name", path.stem)
        profile = vector.get("profile", "unknown")
        render = f"render_{ident(scene_name)}"
        diag = f"diagnostics_{ident(scene_name)}"
        render_names.append((scene_name, profile, render, diag, int(vector["target"]["width"]), int(vector["target"]["height"])))
        if "passes" in vector:
            lines.append(f"fn {render}() -> Surface {{")
            emit_rs_multipass_body(lines, vector, diag_capture=True)
            lines.append("    target")
            lines.append("}")
            lines.append("")
            lines.append(f"fn {diag}(implementation: &str) -> Result<String, String> {{")
            lines.append(f"    fgfx_scene_run_diagnostics({render}, implementation, \"{scene_name}\",")
            lines.append(f"        \"{profile}\", {int(vector['target']['width'])}, {int(vector['target']['height'])})")
            lines.append("}")
            lines.append("")
            continue
        target = vector["target"]
        width = int(target["width"])
        height = int(target["height"])
        has_depth = bool(target.get("depth", False))
        has_stencil = bool(target.get("stencil", False))
        resources = vector.get("resources", {})
        meshes = vector.get("meshes", {})
        vertex_arrays = vector.get("vertex_arrays", {})
        textures = vector.get("textures", {})
        materials = vector.get("materials", {})

        lines.append(f"fn {render}() -> Surface {{")
        lines.append(f"    let mut target = Surface::new({width}, {height}, Format::Rgba8888);")
        if has_depth:
            lines.append("    target = target.with_depth();")
        if has_stencil:
            lines.append("    target = target.with_stencil();")
        lines.append("    let mut list = DisplayList::default();")
        emit_rs_resources(lines, resources)
        emit_rs_meshes(lines, meshes)
        emit_rs_vertex_arrays(lines, vertex_arrays)
        emit_rs_textures(lines, textures)
        emit_rs_materials(lines, materials)

        for idx, command in enumerate(vector["commands"]):
            op = command["op"]
            if op == "push_state":
                lines.append("    list.push_state().unwrap();")
            elif op == "pop_state":
                lines.append("    list.pop_state().unwrap();")
            elif op == "clip_rect":
                r = command["rect"]
                lines.append(f"    list.clip_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }});")
            elif op == "set_transform":
                lines.append(f"    list.set_transform({transform_rs(command.get('transform'))});")
            elif op == "concat_transform":
                lines.append(f"    list.concat_transform({transform_rs(command.get('transform'))});")
            elif op == "reset_transform":
                lines.append("    list.reset_transform();")
            elif op == "set_opacity":
                lines.append(f"    list.set_opacity({int(command['opacity'])});")
            elif op == "begin_layer":
                r = command["bounds"]
                lines.append(f"    list.begin_layer(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {int(command.get('opacity', 255))}, {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "end_layer":
                lines.append("    list.end_layer().unwrap();")
            elif op == "clear":
                lines.append(f"    list.clear({color_rs(command['color'])});")
            elif op == "fill_rect":
                r = command["rect"]
                lines.append(f"    list.fill_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_rect":
                r = command["rect"]
                thickness = int(command.get("thickness", 1))
                lines.append(f"    list.stroke_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {thickness}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_rect_styled":
                r = command["rect"]
                lines.append(f"    list.stroke_rect_styled(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "fill_rounded_rect":
                r = command["rect"]
                radius = int(command.get("radius", 0))
                lines.append(f"    list.fill_rounded_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {radius}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "fill_rounded_rect_radii":
                r = command["rect"]
                lines.append(f"    list.fill_rounded_rect_radii(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {corner_radii_rs(command.get('corner_radii'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))});")
            elif op == "stroke_rounded_rect":
                r = command["rect"]
                radius = int(command.get("radius", 0))
                thickness = int(command.get("thickness", 1))
                lines.append(f"    list.stroke_rounded_rect(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {radius}, {thickness}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_rounded_rect_radii":
                r = command["rect"]
                lines.append(f"    list.stroke_rounded_rect_radii(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {corner_radii_rs(command.get('corner_radii'))}, {stroke_style_rs(command.get('stroke_style'))},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "fill_ellipse":
                r = command["rect"]
                lines.append(f"    list.fill_ellipse(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_ellipse":
                r = command["rect"]
                thickness = int(command.get("thickness", 1))
                lines.append(f"    list.stroke_ellipse(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {thickness}, {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_ellipse_styled":
                r = command["rect"]
                lines.append(f"    list.stroke_ellipse_styled(Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "line":
                p0 = command["from"]
                p1 = command["to"]
                lines.append(f"    list.line({p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "line_styled":
                p0 = command["from"]
                p1 = command["to"]
                lines.append(f"    list.line_styled({p0[0]}, {p0[1]}, {p1[0]}, {p1[1]},")
                lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "gradient_rect":
                r = command["rect"]
                vertical = command.get("axis") == "vertical"
                lines.append("    list.gradient_rect(")
                lines.append(f"        Rect {{ x: {r[0]}, y: {r[1]}, w: {r[2]}, h: {r[3]} }},")
                lines.append(f"        {color_rs(command['from'])}, {color_rs(command['to'])},")
                lines.append(f"        {'true' if vertical else 'false'}, {blend_rs(command.get('blend'))},")
                lines.append("    );")
            elif op == "mask_blend":
                mr = command["mask_rect"]
                dr = command["dst_rect"]
                if command.get("mask") in resources:
                    mask_expr = f"{resource_var(command['mask'])}.clone()"
                else:
                    mask_expr = f"mask_{idx}"
                    lines.append(f"    let mut mask_{idx} = Surface::new(8, 8, Format::A8);")
                    lines.append(f"    mask_{idx}.pixels.fill(255);")
                lines.append("    list.mask_blend(")
                lines.append(f"        {mask_expr},")
                lines.append(f"        Rect {{ x: {mr[0]}, y: {mr[1]}, w: {mr[2]}, h: {mr[3]} }},")
                lines.append(f"        Rect {{ x: {dr[0]}, y: {dr[1]}, w: {dr[2]}, h: {dr[3]} }},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))},")
                lines.append("    ).unwrap();")
            elif op == "blit":
                sr = command["src_rect"]
                dr = command["dst_rect"]
                src = resource_var(command["src"])
                filter_name = "Filter::Bilinear" if command.get("filter") == "bilinear" else "Filter::Nearest"
                alpha = "AlphaMode::Premultiplied" if command.get("alpha_mode") == "premultiplied" else "AlphaMode::Straight"
                lines.append("    list.blit(")
                lines.append(f"        {src}.clone(),")
                lines.append(f"        Rect {{ x: {sr[0]}, y: {sr[1]}, w: {sr[2]}, h: {sr[3]} }},")
                lines.append(f"        Rect {{ x: {dr[0]}, y: {dr[1]}, w: {dr[2]}, h: {dr[3]} }},")
                lines.append(f"        {filter_name}, {blend_rs(command.get('blend'))}, {alpha},")
                lines.append("    ).unwrap();")
            elif op == "blit_affine":
                sr = command["src_rect"]
                db = command["dst_bounds"]
                src = resource_var(command["src"])
                filter_name = "Filter::Bilinear" if command.get("filter") == "bilinear" else "Filter::Nearest"
                alpha = "AlphaMode::Premultiplied" if command.get("alpha_mode") == "premultiplied" else "AlphaMode::Straight"
                lines.append("    list.blit_affine(")
                lines.append(f"        {src}.clone(),")
                lines.append(f"        Rect {{ x: {sr[0]}, y: {sr[1]}, w: {sr[2]}, h: {sr[3]} }},")
                lines.append(f"        Rect {{ x: {db[0]}, y: {db[1]}, w: {db[2]}, h: {db[3]} }},")
                lines.append(f"        {transform_rs(command.get('dst_to_src'))},")
                lines.append(f"        {filter_name}, {blend_rs(command.get('blend'))}, {alpha},")
                lines.append("    );")
            elif op == "fill_path":
                points = ", ".join(f"Point {{ x: {p[0]}, y: {p[1]} }}" for p in command["points"])
                lines.append(f"    list.fill_path(vec![{points}], {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_path":
                points = ", ".join(f"Point {{ x: {p[0]}, y: {p[1]} }}" for p in command["points"])
                lines.append(f"    list.stroke_path(vec![{points}], {'true' if command.get('closed', False) else 'false'},")
                lines.append(f"        {color_rs(command['color'])}, {blend_rs(command.get('blend'))});")
            elif op == "stroke_path_styled":
                points = ", ".join(f"Point {{ x: {p[0]}, y: {p[1]} }}" for p in command["points"])
                lines.append(f"    list.stroke_path_styled(vec![{points}], {'true' if command.get('closed', False) else 'false'},")
                lines.append(f"        {stroke_style_rs(command.get('stroke_style'))}, {color_rs(command['color'])},")
                lines.append(f"        {blend_rs(command.get('blend'))}).unwrap();")
            elif op == "draw_vertices":
                state = emit_rs_state(lines, command, str(idx))
                indices = ", ".join(f"{int(v)}u32" for v in command.get("indices", []))
                texture = f"Some({resource_var(command['texture'])}.clone())" if command.get("texture") else "None"
                if command_uses_transform3d(command):
                    lines.append("    list.draw_vertices_transform(")
                    lines.append(f"        {primitive_rs(command['primitive'])},")
                    lines.append("        vec![")
                    for v in command["vertices"]:
                        lines.append(f"            {vertex_rs(v)},")
                    lines.append("        ],")
                    lines.append(f"        vec![{indices}],")
                    lines.append(f"        {texture},")
                    lines.append(f"        {transform3d_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
                else:
                    lines.append("    list.draw_vertices(")
                    lines.append(f"        {primitive_rs(command['primitive'])},")
                    lines.append("        vec![")
                    for v in command["vertices"]:
                        lines.append(f"            {vertex_rs(v)},")
                    lines.append("        ],")
                    lines.append(f"        vec![{indices}],")
                    lines.append(f"        {texture},")
                    lines.append(f"        {mvp_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
            elif op == "draw_mesh":
                state = emit_rs_state(lines, command, str(idx))
                texture = f"Some({resource_var(command['texture'])}.clone())" if command.get("texture") else "None"
                if command_uses_transform3d(command):
                    lines.append("    list.draw_mesh_transform(")
                    lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
                    lines.append(f"        {texture},")
                    lines.append(f"        {transform3d_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
                else:
                    lines.append("    list.draw_mesh(")
                    lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
                    lines.append(f"        {texture},")
                    lines.append(f"        {mvp_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
            elif op == "draw_vertices_material":
                state = emit_rs_state(lines, command, str(idx))
                indices = ", ".join(f"{int(v)}u32" for v in command.get("indices", []))
                if command_uses_transform3d(command):
                    lines.append("    list.draw_vertices_material_transform(")
                else:
                    lines.append("    list.draw_vertices_material(")
                lines.append(f"        {primitive_rs(command['primitive'])},")
                lines.append("        vec![")
                for v in command["vertices"]:
                    lines.append(f"            {vertex_rs(v)},")
                lines.append("        ],")
                lines.append(f"        vec![{indices}],")
                lines.append(f"        {material_var(command['material'])}.clone(),")
                if command_uses_transform3d(command):
                    lines.append(f"        {transform3d_rs(command)},")
                else:
                    lines.append(f"        {mvp_rs(command)},")
                lines.append(f"        {state},")
                lines.append("    ).unwrap();")
            elif op == "draw_mesh_material":
                state = emit_rs_state(lines, command, str(idx))
                if command_uses_transform3d(command):
                    lines.append("    list.draw_mesh_material_transform(")
                    lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
                    lines.append(f"        {material_var(command['material'])}.clone(),")
                    lines.append(f"        {transform3d_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
                else:
                    lines.append("    list.draw_mesh_material(")
                    lines.append(f"        {mesh_var(command['mesh'])}.clone(),")
                    lines.append(f"        {material_var(command['material'])}.clone(),")
                    lines.append(f"        {mvp_rs(command)},")
                    lines.append(f"        {state},")
                    lines.append("    ).unwrap();")
            elif op in ("draw_vertex_array", "draw_vertex_array_material"):
                emit_rs_multipass_command(lines, command, str(idx), resources, {})
            else:
                raise ValueError(f"unsupported op {op} in {path}")

        if has_layers(vector):
            lines.append(f"    let mut layer_workspace = LayerWorkspace::new({width * height * 4 * 8});")
            lines.append("    fgfx_scene_diag_capture_plan(&target, &list);")
            lines.append("    SoftBackend.render_with_workspace(&list, &mut target, &mut layer_workspace).unwrap();")
        else:
            lines.append("    fgfx_scene_diag_capture_plan(&target, &list);")
            lines.append("    SoftBackend.render(&list, &mut target).unwrap();")
        lines.append("    target")
        lines.append("}")
        lines.append("")
        lines.append(f"fn {diag}(implementation: &str) -> Result<String, String> {{")
        lines.append(f"    fgfx_scene_run_diagnostics({render}, implementation, \"{scene_name}\",")
        lines.append(f"        \"{profile}\", {width}, {height})")
        lines.append("}")
        lines.append("")

    lines.append("pub static VECTOR_SCENES: &[VectorScene] = &[")
    for name, profile, render, diag, width, height in render_names:
        lines.append(f"    VectorScene {{ name: \"{name}\", profile: \"{profile}\", width: {width}, height: {height}, render: {render}, diagnostics: {diag} }},")
    lines.append("];")
    lines.append("")
    lines.append("pub fn find_scene(name: &str) -> Option<usize> {")
    lines.append("    VECTOR_SCENES.iter().position(|scene| scene.name == name)")
    lines.append("}")
    lines.append("")
    output.write_text("\n".join(lines), encoding="utf-8")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--lang", choices=["clang", "rust", "clang-scenes", "rust-scenes"], required=True)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()

    vectors = load_vectors(args.input)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    if args.lang == "clang":
        generate_clang(vectors, args.output)
    elif args.lang == "rust":
        generate_rust(vectors, args.output)
    elif args.lang == "clang-scenes":
        generate_clang_scenes(vectors, args.output)
    else:
        generate_rust_scenes(vectors, args.output)


if __name__ == "__main__":
    main()
