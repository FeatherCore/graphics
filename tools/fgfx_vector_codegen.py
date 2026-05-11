#!/usr/bin/env python3
"""Generate FGFX Clang/C and Rust tests/scenes from JSON vector files."""

from __future__ import annotations

import argparse
import json
import re
import struct
from pathlib import Path


def load_vectors(root: Path) -> list[tuple[Path, dict]]:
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
  fgfx_trace_event_t *events;
  size_t event_count;
  size_t event_capacity;
} fgfx_scene_diag_state_t;

static fgfx_scene_diag_state_t fgfx_scene_diag_state;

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
        }
    }
  fgfx_scene_diag_state.graph_stats = storage.plan.stats;
  fgfx_scene_diag_state.has_graph_stats = true;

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
      fprintf(fp, "},\n  \"events\": [");
      for (i = 0; i < fgfx_scene_diag_state.event_count; i++)
        {
          fprintf(fp, "%s\n    ", i == 0 ? "" : ",");
          fgfx_scene_json_event(fp, &fgfx_scene_diag_state.events[i]);
        }
      fprintf(fp, "\n  ]\n}\n");
    }

  free(fgfx_scene_diag_state.events);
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
struct FgfxSceneDiagState {
    implementation: String,
    scene: &'static str,
    profile: &'static str,
    width: u32,
    height: u32,
    stats: FramePlanStats,
    graph_stats: Option<FrameGraphPlanStats>,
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

        for pass_plan in &graph_plan.passes {
            fgfx_scene_stats_add(&mut state.stats, &pass_plan.plan.stats);
            fgfx_scene_cost_add(&mut state.cost, &pass_plan.plan.cost);
            state.backend_kind = pass_plan.plan.backend_kind;
        }
        state.graph_stats = Some(graph_plan.stats.clone());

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
                .unwrap_or_else(|| "null".to_string())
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
