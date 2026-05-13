//! FGFX source note / FGFX 源码说明:
//! Rust software oracle renderer and generated-vector test surface.
//! Rust 软件 oracle 渲染器及生成 vector 测试入口。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::*;

pub(super) const NEAR_CLIP_EPSILON: f32 = 0.000_001;
pub(super) const CLIP_DISTANCE_EPSILON: f32 = 0.000_001;

#[derive(Clone, Copy, Debug)]
pub(super) enum ClipPlane {
    WMin,
    Left,
    Right,
    Bottom,
    Top,
    NearZ,
    FarZ,
}

pub(super) const CLIP_PLANES: [ClipPlane; 7] = [
    ClipPlane::WMin,
    ClipPlane::Left,
    ClipPlane::Right,
    ClipPlane::Bottom,
    ClipPlane::Top,
    ClipPlane::NearZ,
    ClipPlane::FarZ,
];

#[derive(Clone, Copy)]
pub(super) struct ClipVertex {
    pub(super) x: f32,
    pub(super) y: f32,
    pub(super) z: f32,
    pub(super) w: f32,
    pub(super) u: f32,
    pub(super) v: f32,
    pub(super) color: Color,
    pub(super) light: Color,
}

#[derive(Clone, Copy)]
pub(super) struct SoftVertex {
    pub(super) x: f32,
    pub(super) y: f32,
    pub(super) z: f32,
    pub(super) z01: f32,
    pub(super) inv_w: f32,
    pub(super) u: f32,
    pub(super) v: f32,
    pub(super) color: Color,
    pub(super) light: Color,
}

pub(super) fn effective_viewport(target: &Surface, state: &RenderState3d) -> Rect {
    let viewport = if state.viewport.w <= 0 || state.viewport.h <= 0 {
        target.bounds()
    } else {
        Rect::new(
            state.viewport.x,
            state.viewport.y,
            state.viewport.w,
            state.viewport.h,
        )
    };
    clip_rect(viewport, target)
}

pub(super) fn effective_3d_clip(
    target: &Surface,
    state_2d: &SoftState,
    state_3d: &RenderState3d,
) -> Rect {
    effective_viewport(target, state_3d).intersection(state_2d.state.clip)
}

pub(super) fn normalize3(mut x: f32, mut y: f32, mut z: f32) -> (f32, f32, f32) {
    let len = (x * x + y * y + z * z).sqrt();
    if len <= 0.000_001 {
        return (0.0, 0.0, 0.0);
    }
    x /= len;
    y /= len;
    z /= len;
    (x, y, z)
}

pub(super) fn draw_command_state(command: &Command) -> &RenderState3d {
    match command {
        Command::DrawVertices { state, .. }
        | Command::DrawVerticesMaterial { state, .. }
        | Command::DrawVerticesTransform { state, .. }
        | Command::DrawVerticesMaterialTransform { state, .. }
        | Command::DrawVertexArray { state, .. }
        | Command::DrawVertexArrayMaterial { state, .. }
        | Command::DrawVertexArrayTransform { state, .. }
        | Command::DrawVertexArrayMaterialTransform { state, .. } => state,
        _ => unreachable!(),
    }
}

pub(super) fn draw_command_transform(command: &Command) -> Option<&Transform3d> {
    match command {
        Command::DrawVerticesTransform { transform, .. }
        | Command::DrawVerticesMaterialTransform { transform, .. }
        | Command::DrawVertexArrayTransform { transform, .. }
        | Command::DrawVertexArrayMaterialTransform { transform, .. } => Some(transform),
        _ => None,
    }
}

pub(super) fn transform3d_position(transform: &Transform3d, src: &Vertex) -> (f32, f32, f32) {
    let w = if src.w == 0.0 { 1.0 } else { src.w };
    let x = transform.model[0] * src.x
        + transform.model[4] * src.y
        + transform.model[8] * src.z
        + transform.model[12] * w;
    let y = transform.model[1] * src.x
        + transform.model[5] * src.y
        + transform.model[9] * src.z
        + transform.model[13] * w;
    let z = transform.model[2] * src.x
        + transform.model[6] * src.y
        + transform.model[10] * src.z
        + transform.model[14] * w;
    let out_w = transform.model[3] * src.x
        + transform.model[7] * src.y
        + transform.model[11] * src.z
        + transform.model[15] * w;
    if out_w.abs() <= 0.000_001 {
        (x, y, z)
    } else {
        (x / out_w, y / out_w, z / out_w)
    }
}

pub(super) fn transform3d_normal(
    transform: &Transform3d,
    nx: f32,
    ny: f32,
    nz: f32,
) -> (f32, f32, f32) {
    let Some(matrix) = transform.normal_matrix else {
        return (nx, ny, nz);
    };
    (
        matrix[0] * nx + matrix[3] * ny + matrix[6] * nz,
        matrix[1] * nx + matrix[4] * ny + matrix[7] * nz,
        matrix[2] * nx + matrix[5] * ny + matrix[8] * nz,
    )
}

pub(super) fn vertex_light_color(command: &Command, src: &Vertex) -> Color {
    let Some(material) = draw_command_material(command) else {
        return Color::rgba(255, 255, 255, 255);
    };
    if material.shading == MaterialShading::Unlit {
        return Color::rgba(255, 255, 255, 255);
    }

    let state = draw_command_state(command);
    let (mut nx, mut ny, mut nz) = (src.normal_x, src.normal_y, src.normal_z);
    if nx.abs() <= 0.000_001 && ny.abs() <= 0.000_001 && nz.abs() <= 0.000_001 {
        nz = 1.0;
    }
    let (px, py, pz) = if let Some(transform) = draw_command_transform(command) {
        let normal = transform3d_normal(transform, nx, ny, nz);
        nx = normal.0;
        ny = normal.1;
        nz = normal.2;
        transform3d_position(transform, src)
    } else {
        (src.x, src.y, src.z)
    };
    (nx, ny, nz) = normalize3(nx, ny, nz);

    let mut r = state.ambient_light.r as f32 / 255.0;
    let mut g = state.ambient_light.g as f32 / 255.0;
    let mut b = state.ambient_light.b as f32 / 255.0;

    for light in &state.lights {
        let (mut lx, mut ly, mut lz) = (light.x, light.y, light.z);
        let mut attenuation = 1.0;
        if light.kind == LightType::Point {
            let dx = lx - px;
            let dy = ly - py;
            let dz = lz - pz;
            let distance = (dx * dx + dy * dy + dz * dz).sqrt();
            if light.range <= 0.0 || distance >= light.range {
                continue;
            }
            attenuation = 1.0 - distance / light.range;
            lx = dx;
            ly = dy;
            lz = dz;
        }

        let (lx, ly, lz) = normalize3(lx, ly, lz);
        let diffuse = nx * lx + ny * ly + nz * lz;
        if diffuse <= 0.0 {
            continue;
        }

        r += light.color.r as f32 / 255.0 * diffuse * attenuation;
        g += light.color.g as f32 / 255.0 * diffuse * attenuation;
        b += light.color.b as f32 / 255.0 * diffuse * attenuation;
    }

    Color::rgba(
        (r.clamp(0.0, 1.0) * 255.0).round() as u8,
        (g.clamp(0.0, 1.0) * 255.0).round() as u8,
        (b.clamp(0.0, 1.0) * 255.0).round() as u8,
        255,
    )
}

pub(super) fn make_clip_vertex(command: &Command, src: &Vertex) -> ClipVertex {
    let composed_mvp;
    let mvp = match command {
        Command::DrawVertices { mvp, .. }
        | Command::DrawVerticesMaterial { mvp, .. }
        | Command::DrawVertexArray { mvp, .. }
        | Command::DrawVertexArrayMaterial { mvp, .. } => mvp,
        Command::DrawVerticesTransform { transform, .. }
        | Command::DrawVerticesMaterialTransform { transform, .. }
        | Command::DrawVertexArrayTransform { transform, .. }
        | Command::DrawVertexArrayMaterialTransform { transform, .. } => {
            composed_mvp = transform.compose_mvp();
            &composed_mvp
        }
        _ => unreachable!(),
    };
    let w = if src.w == 0.0 { 1.0 } else { src.w };
    ClipVertex {
        x: mvp[0] * src.x + mvp[4] * src.y + mvp[8] * src.z + mvp[12] * w,
        y: mvp[1] * src.x + mvp[5] * src.y + mvp[9] * src.z + mvp[13] * w,
        z: mvp[2] * src.x + mvp[6] * src.y + mvp[10] * src.z + mvp[14] * w,
        w: mvp[3] * src.x + mvp[7] * src.y + mvp[11] * src.z + mvp[15] * w,
        u: src.u,
        v: src.v,
        color: src.color,
        light: vertex_light_color(command, src),
    }
}

pub(super) fn clip_plane_distance(vertex: ClipVertex, plane: ClipPlane) -> f32 {
    match plane {
        ClipPlane::WMin => vertex.w - NEAR_CLIP_EPSILON,
        ClipPlane::Left => vertex.x + vertex.w,
        ClipPlane::Right => vertex.w - vertex.x,
        ClipPlane::Bottom => vertex.y + vertex.w,
        ClipPlane::Top => vertex.w - vertex.y,
        ClipPlane::NearZ => vertex.z + vertex.w,
        ClipPlane::FarZ => vertex.w - vertex.z,
    }
}

pub(super) fn clip_vertex_projectable(vertex: ClipVertex) -> bool {
    vertex.w >= NEAR_CLIP_EPSILON
}

pub(super) fn clip_vertex_inside_plane(vertex: ClipVertex, plane: ClipPlane) -> bool {
    match plane {
        ClipPlane::WMin => clip_vertex_projectable(vertex),
        _ => clip_plane_distance(vertex, plane) >= -CLIP_DISTANCE_EPSILON,
    }
}

pub(super) fn clip_plane_enabled(plane: ClipPlane, mode: DepthClipMode) -> bool {
    !matches!(plane, ClipPlane::NearZ | ClipPlane::FarZ) || mode == DepthClipMode::Canonical
}

pub(super) fn clip_vertex_inside_frustum(vertex: ClipVertex, mode: DepthClipMode) -> bool {
    CLIP_PLANES
        .iter()
        .filter(|plane| clip_plane_enabled(**plane, mode))
        .all(|plane| clip_vertex_inside_plane(vertex, *plane))
}

pub(super) fn lerp_clip_vertex(a: ClipVertex, b: ClipVertex, t: f32) -> ClipVertex {
    let lerp_u8 = |left: u8, right: u8| -> u8 {
        (left as f32 + (right as f32 - left as f32) * t)
            .round()
            .clamp(0.0, 255.0) as u8
    };
    ClipVertex {
        x: a.x + (b.x - a.x) * t,
        y: a.y + (b.y - a.y) * t,
        z: a.z + (b.z - a.z) * t,
        w: a.w + (b.w - a.w) * t,
        u: a.u + (b.u - a.u) * t,
        v: a.v + (b.v - a.v) * t,
        color: Color::rgba(
            lerp_u8(a.color.r, b.color.r),
            lerp_u8(a.color.g, b.color.g),
            lerp_u8(a.color.b, b.color.b),
            lerp_u8(a.color.a, b.color.a),
        ),
        light: Color::rgba(
            lerp_u8(a.light.r, b.light.r),
            lerp_u8(a.light.g, b.light.g),
            lerp_u8(a.light.b, b.light.b),
            255,
        ),
    }
}

pub(super) fn project_clip_vertex(
    vertex: ClipVertex,
    target: &Surface,
    state: &RenderState3d,
) -> Option<SoftVertex> {
    let viewport = effective_viewport(target, state);
    if viewport.is_empty() || !clip_vertex_projectable(vertex) {
        return None;
    }

    let inv_w = 1.0 / vertex.w;
    let mut z01 = vertex.z * inv_w * 0.5 + 0.5;
    if state.depth_clip_mode == DepthClipMode::Clamp {
        z01 = z01.clamp(0.0, 1.0);
    }

    Some(SoftVertex {
        x: viewport.x as f32 + (vertex.x * inv_w * 0.5 + 0.5) * (viewport.w - 1) as f32,
        y: viewport.y as f32 + (0.5 - vertex.y * inv_w * 0.5) * (viewport.h - 1) as f32,
        z: state.depth_min + z01 * (state.depth_max - state.depth_min),
        z01,
        inv_w,
        u: vertex.u * inv_w,
        v: vertex.v * inv_w,
        color: vertex.color,
        light: vertex.light,
    })
}

pub(super) fn transform_vertex(
    command: &Command,
    src: &Vertex,
    target: &Surface,
) -> Option<SoftVertex> {
    let state = match command {
        Command::DrawVertices { state, .. }
        | Command::DrawVerticesMaterial { state, .. }
        | Command::DrawVerticesTransform { state, .. }
        | Command::DrawVerticesMaterialTransform { state, .. }
        | Command::DrawVertexArray { state, .. }
        | Command::DrawVertexArrayMaterial { state, .. }
        | Command::DrawVertexArrayTransform { state, .. }
        | Command::DrawVertexArrayMaterialTransform { state, .. } => state,
        _ => unreachable!(),
    };
    let vertex = make_clip_vertex(command, src);
    if !clip_vertex_inside_frustum(vertex, state.depth_clip_mode) {
        return None;
    }
    project_clip_vertex(vertex, target, state)
}

pub(super) fn clip_segment_plane(
    mut a: ClipVertex,
    mut b: ClipVertex,
    plane: ClipPlane,
) -> Option<(ClipVertex, ClipVertex)> {
    let a_in = clip_vertex_inside_plane(a, plane);
    let b_in = clip_vertex_inside_plane(b, plane);
    if !a_in && !b_in {
        return None;
    }
    if a_in && b_in {
        return Some((a, b));
    }
    let da = clip_plane_distance(a, plane);
    let db = clip_plane_distance(b, plane);
    let denom = da - db;
    if denom == 0.0 {
        return None;
    }
    let t = (da / denom).clamp(0.0, 1.0);
    if !a_in {
        a = lerp_clip_vertex(a, b, t);
    } else {
        b = lerp_clip_vertex(a, b, t);
    }
    Some((a, b))
}

pub(super) fn clip_line_frustum(
    mut a: ClipVertex,
    mut b: ClipVertex,
    mode: DepthClipMode,
) -> Option<(ClipVertex, ClipVertex)> {
    for plane in CLIP_PLANES {
        if !clip_plane_enabled(plane, mode) {
            continue;
        }
        let clipped = clip_segment_plane(a, b, plane)?;
        a = clipped.0;
        b = clipped.1;
    }
    Some((a, b))
}

pub(super) fn clip_polygon_plane(input: &[ClipVertex], plane: ClipPlane) -> Vec<ClipVertex> {
    let mut output = Vec::with_capacity(4);
    for i in 0..input.len() {
        let current = input[i];
        let next = input[(i + 1) % input.len()];
        let current_in = clip_vertex_inside_plane(current, plane);
        let next_in = clip_vertex_inside_plane(next, plane);
        if current_in && next_in {
            output.push(next);
        } else if current_in && !next_in {
            let da = clip_plane_distance(current, plane);
            let db = clip_plane_distance(next, plane);
            let t = if da == db {
                0.0
            } else {
                (da / (da - db)).clamp(0.0, 1.0)
            };
            output.push(lerp_clip_vertex(current, next, t));
        } else if !current_in && next_in {
            let da = clip_plane_distance(current, plane);
            let db = clip_plane_distance(next, plane);
            let t = if da == db {
                0.0
            } else {
                (da / (da - db)).clamp(0.0, 1.0)
            };
            output.push(lerp_clip_vertex(current, next, t));
            output.push(next);
        }
    }
    output
}

pub(super) fn clip_triangle_frustum(
    input: [ClipVertex; 3],
    mode: DepthClipMode,
) -> Vec<ClipVertex> {
    if input
        .iter()
        .all(|vertex| clip_vertex_inside_frustum(*vertex, mode))
    {
        return input.to_vec();
    }

    let mut output = input.to_vec();
    for plane in CLIP_PLANES {
        if !clip_plane_enabled(plane, mode) {
            continue;
        }
        output = clip_polygon_plane(&output, plane);
        if output.len() < 3 {
            return Vec::new();
        }
    }
    output
}

pub(super) fn edge(ax: f32, ay: f32, bx: f32, by: f32, px: f32, py: f32) -> f32 {
    (px - ax) * (by - ay) - (py - ay) * (bx - ax)
}

pub(super) fn depth_pass(target: &Surface, x: i32, y: i32, z: f32, func: DepthFunc) -> bool {
    let Some(depth) = &target.depth else {
        return true;
    };
    let current = depth[y as usize * target.width as usize + x as usize];
    match func {
        DepthFunc::Always => true,
        DepthFunc::Less => z < current,
        DepthFunc::LessEqual => z <= current,
        DepthFunc::Equal => (z - current).abs() <= 0.000_001,
        DepthFunc::NotEqual => (z - current).abs() > 0.000_001,
        DepthFunc::Greater => z > current,
        DepthFunc::GreaterEqual => z >= current,
    }
}

pub(super) fn write_depth(target: &mut Surface, x: i32, y: i32, z: f32) {
    if let Some(depth) = &mut target.depth {
        depth[y as usize * target.width as usize + x as usize] = z;
    }
}

pub(super) fn compare_u8(left: u8, right: u8, func: CompareFunc) -> bool {
    match func {
        CompareFunc::Always => true,
        CompareFunc::Equal => left == right,
        CompareFunc::NotEqual => left != right,
        CompareFunc::Less => left < right,
        CompareFunc::LessEqual => left <= right,
        CompareFunc::Greater => left > right,
        CompareFunc::GreaterEqual => left >= right,
    }
}

pub(super) fn stencil_pass(target: &Surface, x: i32, y: i32, state: &StencilState) -> bool {
    if !state.enabled {
        return true;
    }

    let Some(stencil) = &target.stencil else {
        return true;
    };

    let current = stencil[y as usize * target.width as usize + x as usize] & state.read_mask;
    let reference = state.reference & state.read_mask;
    compare_u8(reference, current, state.func)
}

pub(super) fn stencil_apply_op(current: u8, reference: u8, write_mask: u8, op: StencilOp) -> u8 {
    let value = match op {
        StencilOp::Keep => current,
        StencilOp::Zero => 0,
        StencilOp::Replace => reference,
        StencilOp::Incr => current.saturating_add(1),
        StencilOp::Decr => current.saturating_sub(1),
        StencilOp::Invert => !current,
    };

    (current & !write_mask) | (value & write_mask)
}

pub(super) fn stencil_update(
    target: &mut Surface,
    x: i32,
    y: i32,
    state: &StencilState,
    op: StencilOp,
) {
    if !state.enabled {
        return;
    }

    let Some(stencil) = &mut target.stencil else {
        return;
    };

    let idx = y as usize * target.width as usize + x as usize;
    stencil[idx] = stencil_apply_op(stencil[idx], state.reference, state.write_mask, op);
}

pub(super) fn write_fragment_3d(
    target: &mut Surface,
    x: i32,
    y: i32,
    z: f32,
    z01: f32,
    color: Color,
    state: &RenderState3d,
    diag: &mut Diagnostics,
) {
    if state.depth_clip && !(0.0..=1.0).contains(&z01) {
        return;
    }
    if !stencil_pass(target, x, y, &state.stencil) {
        stencil_update(target, x, y, &state.stencil, state.stencil.fail_op);
        return;
    }
    if !depth_pass(target, x, y, z, state.depth_func) {
        stencil_update(target, x, y, &state.stencil, state.stencil.depth_fail_op);
        return;
    }

    write_pixel_masked(target, x, y, color, state.blend, state.color_write_mask);
    if state.depth_write {
        write_depth(target, x, y, z);
    }
    stencil_update(target, x, y, &state.stencil, state.stencil.pass_op);
    diag.pixels_touched += 1;
}

pub(super) fn line_3d_fragment(
    target: &mut Surface,
    clip: Rect,
    mut x0: i32,
    mut y0: i32,
    z0: f32,
    z01_0: f32,
    x1: i32,
    y1: i32,
    z1: f32,
    z01_1: f32,
    color: Color,
    state: &RenderState3d,
    diag: &mut Diagnostics,
) {
    let dx = (x1 - x0).abs();
    let sx = if x0 < x1 { 1 } else { -1 };
    let dy = -(y1 - y0).abs();
    let sy = if y0 < y1 { 1 } else { -1 };
    let mut err = dx + dy;
    let steps = dx.max(-dy).max(1);
    let mut step = 0;

    loop {
        if point_in_rect(x0, y0, clip) {
            let t = step as f32 / steps as f32;
            let z = z0 + (z1 - z0) * t;
            let z01 = z01_0 + (z01_1 - z01_0) * t;
            write_fragment_3d(target, x0, y0, z, z01, color, state, diag);
        }
        if x0 == x1 && y0 == y1 {
            break;
        }

        let e2 = 2 * err;
        if e2 >= dy {
            err += dy;
            x0 += sx;
        }
        if e2 <= dx {
            err += dx;
            y0 += sy;
        }
        step += 1;
    }
}

pub(super) fn shade(command: &Command, tri: &[SoftVertex; 3], w0: f32, w1: f32, w2: f32) -> Color {
    let iw = tri[0].inv_w * w0 + tri[1].inv_w * w1 + tri[2].inv_w * w2;
    let inv_iw = if iw == 0.0 { 1.0 } else { 1.0 / iw };
    let mut color = Color::rgba(
        ((tri[0].color.r as f32 * w0 * tri[0].inv_w
            + tri[1].color.r as f32 * w1 * tri[1].inv_w
            + tri[2].color.r as f32 * w2 * tri[2].inv_w)
            * inv_iw)
            .clamp(0.0, 255.0) as u8,
        ((tri[0].color.g as f32 * w0 * tri[0].inv_w
            + tri[1].color.g as f32 * w1 * tri[1].inv_w
            + tri[2].color.g as f32 * w2 * tri[2].inv_w)
            * inv_iw)
            .clamp(0.0, 255.0) as u8,
        ((tri[0].color.b as f32 * w0 * tri[0].inv_w
            + tri[1].color.b as f32 * w1 * tri[1].inv_w
            + tri[2].color.b as f32 * w2 * tri[2].inv_w)
            * inv_iw)
            .clamp(0.0, 255.0) as u8,
        ((tri[0].color.a as f32 * w0 * tri[0].inv_w
            + tri[1].color.a as f32 * w1 * tri[1].inv_w
            + tri[2].color.a as f32 * w2 * tri[2].inv_w)
            * inv_iw)
            .clamp(0.0, 255.0) as u8,
    );

    let material = draw_command_material(command);
    if let Some(material) = material {
        color = shade_material_color(material, color);
    }

    if material.is_some_and(|material| material.shading == MaterialShading::Lambert) {
        let light = Color::rgba(
            ((tri[0].light.r as f32 * w0 * tri[0].inv_w
                + tri[1].light.r as f32 * w1 * tri[1].inv_w
                + tri[2].light.r as f32 * w2 * tri[2].inv_w)
                * inv_iw)
                .clamp(0.0, 255.0) as u8,
            ((tri[0].light.g as f32 * w0 * tri[0].inv_w
                + tri[1].light.g as f32 * w1 * tri[1].inv_w
                + tri[2].light.g as f32 * w2 * tri[2].inv_w)
                * inv_iw)
                .clamp(0.0, 255.0) as u8,
            ((tri[0].light.b as f32 * w0 * tri[0].inv_w
                + tri[1].light.b as f32 * w1 * tri[1].inv_w
                + tri[2].light.b as f32 * w2 * tri[2].inv_w)
                * inv_iw)
                .clamp(0.0, 255.0) as u8,
            255,
        );
        color.r = ((color.r as u16 * light.r as u16 + 127) / 255) as u8;
        color.g = ((color.g as u16 * light.g as u16 + 127) / 255) as u8;
        color.b = ((color.b as u16 * light.b as u16 + 127) / 255) as u8;
    }

    if let Some((texture, sampler)) = draw_command_texture_and_sampler(command) {
        let u = (tri[0].u * w0 + tri[1].u * w1 + tri[2].u * w2) * inv_iw;
        let v = (tri[0].v * w0 + tri[1].v * w1 + tri[2].v * w2) * inv_iw;
        let tex_u = u * (texture.width - 1) as f32;
        let tex_v = v * (texture.height - 1) as f32;
        let tex = match sampler.filter {
            Filter::Nearest => {
                sample_nearest_sampler(texture, tex_u, tex_v, sampler.wrap_u, sampler.wrap_v)
            }
            Filter::Bilinear => {
                sample_bilinear_sampler(texture, tex_u, tex_v, sampler.wrap_u, sampler.wrap_v)
            }
        };
        color = multiply_color(color, tex);
    }
    color
}

pub(super) fn draw_command_material(command: &Command) -> Option<&Material> {
    match command {
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. }
        | Command::DrawVertexArrayMaterial { material, .. }
        | Command::DrawVertexArrayMaterialTransform { material, .. } => Some(material),
        _ => None,
    }
}

pub(super) fn draw_command_texture_and_sampler(
    command: &Command,
) -> Option<(&Surface, SamplerState)> {
    match command {
        Command::DrawVertices {
            texture: Some(texture),
            state,
            ..
        }
        | Command::DrawVerticesTransform {
            texture: Some(texture),
            state,
            ..
        }
        | Command::DrawVertexArray {
            texture: Some(texture),
            state,
            ..
        }
        | Command::DrawVertexArrayTransform {
            texture: Some(texture),
            state,
            ..
        } => Some((texture, state.sampler)),
        Command::DrawVerticesMaterial { material, .. }
        | Command::DrawVerticesMaterialTransform { material, .. }
        | Command::DrawVertexArrayMaterial { material, .. }
        | Command::DrawVertexArrayMaterialTransform { material, .. } => match material.mode {
            MaterialMode::Textured | MaterialMode::TexturedVertexColor => material
                .texture
                .as_ref()
                .and_then(|texture| texture.surface.as_ref())
                .map(|surface| (surface, material.sampler)),
            MaterialMode::VertexColor | MaterialMode::SolidColor => None,
        },
        _ => None,
    }
}

pub(super) fn shade_material_color(material: &Material, vertex_color: Color) -> Color {
    match material.mode {
        MaterialMode::VertexColor => vertex_color,
        MaterialMode::SolidColor | MaterialMode::Textured => material.base_color,
        MaterialMode::TexturedVertexColor => multiply_color(vertex_color, material.base_color),
    }
}

pub(super) fn multiply_color(left: Color, right: Color) -> Color {
    Color::rgba(
        ((left.r as u16 * right.r as u16 + 127) / 255) as u8,
        ((left.g as u16 * right.g as u16 + 127) / 255) as u8,
        ((left.b as u16 * right.b as u16 + 127) / 255) as u8,
        ((left.a as u16 * right.a as u16 + 127) / 255) as u8,
    )
}

pub(super) fn shade_point(command: &Command, vertex: SoftVertex) -> Color {
    let mut color = vertex.color;
    if let Some(material) = draw_command_material(command) {
        color = shade_material_color(material, color);
    }

    if draw_command_material(command)
        .is_some_and(|material| material.shading == MaterialShading::Lambert)
    {
        color.r = ((color.r as u16 * vertex.light.r as u16 + 127) / 255) as u8;
        color.g = ((color.g as u16 * vertex.light.g as u16 + 127) / 255) as u8;
        color.b = ((color.b as u16 * vertex.light.b as u16 + 127) / 255) as u8;
    }

    if let Some((texture, sampler)) = draw_command_texture_and_sampler(command) {
        let inv_iw = if vertex.inv_w == 0.0 {
            1.0
        } else {
            1.0 / vertex.inv_w
        };
        let tex_u = vertex.u * inv_iw * (texture.width - 1) as f32;
        let tex_v = vertex.v * inv_iw * (texture.height - 1) as f32;
        let tex = match sampler.filter {
            Filter::Nearest => {
                sample_nearest_sampler(texture, tex_u, tex_v, sampler.wrap_u, sampler.wrap_v)
            }
            Filter::Bilinear => {
                sample_bilinear_sampler(texture, tex_u, tex_v, sampler.wrap_u, sampler.wrap_v)
            }
        };
        color = multiply_color(color, tex);
    }
    color
}

pub(super) fn raster_triangle(
    target: &mut Surface,
    clip: Rect,
    command: &Command,
    tri: [SoftVertex; 3],
    diag: &mut Diagnostics,
) {
    let state = match command {
        Command::DrawVertices { state, .. }
        | Command::DrawVerticesMaterial { state, .. }
        | Command::DrawVerticesTransform { state, .. }
        | Command::DrawVerticesMaterialTransform { state, .. }
        | Command::DrawVertexArray { state, .. }
        | Command::DrawVertexArrayMaterial { state, .. }
        | Command::DrawVertexArrayTransform { state, .. }
        | Command::DrawVertexArrayMaterialTransform { state, .. } => state,
        _ => return,
    };

    let area = edge(tri[0].x, tri[0].y, tri[1].x, tri[1].y, tri[2].x, tri[2].y);
    if area == 0.0 {
        return;
    }
    if (state.cull == Cull::Back && area < 0.0) || (state.cull == Cull::Front && area > 0.0) {
        return;
    }

    let min_x = tri
        .iter()
        .map(|v| v.x)
        .fold(f32::INFINITY, f32::min)
        .floor()
        .max(clip.x as f32)
        .max(0.0) as i32;
    let max_x = tri
        .iter()
        .map(|v| v.x)
        .fold(f32::NEG_INFINITY, f32::max)
        .ceil()
        .min((clip.x + clip.w - 1) as f32)
        .min((target.width - 1) as f32) as i32;
    let min_y = tri
        .iter()
        .map(|v| v.y)
        .fold(f32::INFINITY, f32::min)
        .floor()
        .max(clip.y as f32)
        .max(0.0) as i32;
    let max_y = tri
        .iter()
        .map(|v| v.y)
        .fold(f32::NEG_INFINITY, f32::max)
        .ceil()
        .min((clip.y + clip.h - 1) as f32)
        .min((target.height - 1) as f32) as i32;

    for y in min_y..=max_y {
        for x in min_x..=max_x {
            let px = x as f32 + 0.5;
            let py = y as f32 + 0.5;
            let w0 = edge(tri[1].x, tri[1].y, tri[2].x, tri[2].y, px, py) / area;
            let w1 = edge(tri[2].x, tri[2].y, tri[0].x, tri[0].y, px, py) / area;
            let w2 = edge(tri[0].x, tri[0].y, tri[1].x, tri[1].y, px, py) / area;
            if w0 < 0.0 || w1 < 0.0 || w2 < 0.0 {
                continue;
            }
            let z01 = tri[0].z01 * w0 + tri[1].z01 * w1 + tri[2].z01 * w2;
            if state.depth_clip && !(0.0..=1.0).contains(&z01) {
                continue;
            }
            let z = tri[0].z * w0 + tri[1].z * w1 + tri[2].z * w2;
            let color = shade(command, &tri, w0, w1, w2);
            write_fragment_3d(target, x, y, z, z01, color, state, diag);
        }
    }
}

pub(super) fn draw_triangle(
    target: &mut Surface,
    clip: Rect,
    command: &Command,
    i0: usize,
    i1: usize,
    i2: usize,
    diag: &mut Diagnostics,
) {
    let (vertices, state) = match command {
        Command::DrawVertices {
            vertices, state, ..
        }
        | Command::DrawVerticesMaterial {
            vertices, state, ..
        }
        | Command::DrawVerticesTransform {
            vertices, state, ..
        }
        | Command::DrawVerticesMaterialTransform {
            vertices, state, ..
        } => (vertices, state),
        _ => return,
    };

    if i0 >= vertices.len() || i1 >= vertices.len() || i2 >= vertices.len() {
        return;
    }

    let clipped = clip_triangle_frustum(
        [
            make_clip_vertex(command, &vertices[i0]),
            make_clip_vertex(command, &vertices[i1]),
            make_clip_vertex(command, &vertices[i2]),
        ],
        state.depth_clip_mode,
    );
    if clipped.len() < 3 {
        return;
    }

    for i in 1..clipped.len() - 1 {
        let Some(v0) = project_clip_vertex(clipped[0], target, state) else {
            continue;
        };
        let Some(v1) = project_clip_vertex(clipped[i], target, state) else {
            continue;
        };
        let Some(v2) = project_clip_vertex(clipped[i + 1], target, state) else {
            continue;
        };
        raster_triangle(target, clip, command, [v0, v1, v2], diag);
    }
}

pub(super) fn fetch_index(indices: &[u32], i: usize) -> usize {
    if indices.is_empty() {
        i
    } else {
        indices[i] as usize
    }
}

pub(super) fn render_draw_vertices_command(
    target: &mut Surface,
    render_state: &SoftState,
    command: &Command,
    diag: &mut Diagnostics,
) {
    let (primitive, vertices, indices, state) = match command {
        Command::DrawVertices {
            primitive,
            vertices,
            indices,
            state,
            ..
        }
        | Command::DrawVerticesMaterial {
            primitive,
            vertices,
            indices,
            state,
            ..
        }
        | Command::DrawVerticesTransform {
            primitive,
            vertices,
            indices,
            state,
            ..
        }
        | Command::DrawVerticesMaterialTransform {
            primitive,
            vertices,
            indices,
            state,
            ..
        } => (primitive, vertices, indices, state),
        Command::DrawVertexArray { array, .. }
        | Command::DrawVertexArrayMaterial { array, .. }
        | Command::DrawVertexArrayTransform { array, .. }
        | Command::DrawVertexArrayMaterialTransform { array, .. } => {
            let Ok(vertices) = array.decode_vertices() else {
                return;
            };
            let indices = array.indices_u32();
            let command = match command {
                Command::DrawVertexArray {
                    texture,
                    mvp,
                    state,
                    ..
                } => Command::DrawVertices {
                    primitive: array.primitive,
                    vertices,
                    indices,
                    texture: texture.clone(),
                    mvp: *mvp,
                    state: state.clone(),
                },
                Command::DrawVertexArrayMaterial {
                    material,
                    mvp,
                    state,
                    ..
                } => Command::DrawVerticesMaterial {
                    primitive: array.primitive,
                    vertices,
                    indices,
                    material: material.clone(),
                    mvp: *mvp,
                    state: state.clone(),
                },
                Command::DrawVertexArrayTransform {
                    texture,
                    transform,
                    state,
                    ..
                } => Command::DrawVerticesTransform {
                    primitive: array.primitive,
                    vertices,
                    indices,
                    texture: texture.clone(),
                    transform: transform.clone(),
                    state: state.clone(),
                },
                Command::DrawVertexArrayMaterialTransform {
                    material,
                    transform,
                    state,
                    ..
                } => Command::DrawVerticesMaterialTransform {
                    primitive: array.primitive,
                    vertices,
                    indices,
                    material: material.clone(),
                    transform: transform.clone(),
                    state: state.clone(),
                },
                _ => unreachable!(),
            };
            render_draw_vertices_command(target, render_state, &command, diag);
            return;
        }
        _ => return,
    };

    let count = if indices.is_empty() {
        vertices.len()
    } else {
        indices.len()
    };
    match primitive {
        Primitive::Points => {
            for i in 0..count {
                let idx = fetch_index(indices, i);
                if idx >= vertices.len() {
                    continue;
                }
                let Some(v) = transform_vertex(command, &vertices[idx], target) else {
                    continue;
                };
                if state.depth_clip && !(0.0..=1.0).contains(&v.z01) {
                    continue;
                }
                let x = v.x.round() as i32;
                let y = v.y.round() as i32;
                let clip = effective_3d_clip(target, render_state, state);
                if point_in_rect(x, y, clip) {
                    write_fragment_3d(
                        target,
                        x,
                        y,
                        v.z,
                        v.z01,
                        shade_point(command, v),
                        state,
                        diag,
                    );
                }
            }
        }
        Primitive::Lines => {
            let mut i = 0;
            while i + 1 < count {
                let a = fetch_index(indices, i);
                let b = fetch_index(indices, i + 1);
                if a < vertices.len() && b < vertices.len() {
                    let Some((ca, cb)) = clip_line_frustum(
                        make_clip_vertex(command, &vertices[a]),
                        make_clip_vertex(command, &vertices[b]),
                        state.depth_clip_mode,
                    ) else {
                        i += 2;
                        continue;
                    };
                    let Some(va) = project_clip_vertex(ca, target, state) else {
                        i += 2;
                        continue;
                    };
                    let Some(vb) = project_clip_vertex(cb, target, state) else {
                        i += 2;
                        continue;
                    };
                    if state.depth_clip
                        && (!(0.0..=1.0).contains(&va.z01) || !(0.0..=1.0).contains(&vb.z01))
                    {
                        i += 2;
                        continue;
                    }
                    line_3d_fragment(
                        target,
                        effective_3d_clip(target, render_state, state),
                        va.x.round() as i32,
                        va.y.round() as i32,
                        va.z,
                        va.z01,
                        vb.x.round() as i32,
                        vb.y.round() as i32,
                        vb.z,
                        vb.z01,
                        shade_point(command, va),
                        state,
                        diag,
                    );
                }
                i += 2;
            }
        }
        Primitive::TriangleStrip => {
            for i in 0..count.saturating_sub(2) {
                if i & 1 == 0 {
                    draw_triangle(
                        target,
                        effective_3d_clip(target, render_state, state),
                        command,
                        fetch_index(indices, i),
                        fetch_index(indices, i + 1),
                        fetch_index(indices, i + 2),
                        diag,
                    );
                } else {
                    draw_triangle(
                        target,
                        effective_3d_clip(target, render_state, state),
                        command,
                        fetch_index(indices, i + 1),
                        fetch_index(indices, i),
                        fetch_index(indices, i + 2),
                        diag,
                    );
                }
            }
        }
        Primitive::Triangles => {
            let mut i = 0;
            while i + 2 < count {
                draw_triangle(
                    target,
                    effective_3d_clip(target, render_state, state),
                    command,
                    fetch_index(indices, i),
                    fetch_index(indices, i + 1),
                    fetch_index(indices, i + 2),
                    diag,
                );
                i += 3;
            }
        }
    }
}
