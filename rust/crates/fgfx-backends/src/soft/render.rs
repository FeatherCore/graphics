//! FGFX source note / FGFX 源码说明:
//! Rust software oracle renderer and generated-vector test surface.
//! Rust 软件 oracle 渲染器及生成 vector 测试入口。
//! Keep comments focused on invariants; keep behavior changes covered by tests.
//! 注释聚焦不变量；行为变更必须由测试覆盖。

use super::fallback::CacheStoreResult;
use super::frame_graph::{
    add_graph_barrier_stats, add_hazard_stats, add_pass_plan_stats, add_plan_graph_barrier_stats,
    add_plan_hazard_stats,
};
use super::*;

fn pass_can_prerender(list: &DisplayList, pass: &RenderPass) -> bool {
    if pass.op_count != 1 {
        return false;
    }

    match list.commands.get(pass.first_op as usize) {
        Some(Command::GradientRect { .. } | Command::MaskBlend { .. }) => true,
        Some(Command::FillPath { blend, .. } | Command::StrokePath { blend, .. }) => {
            matches!(blend, Blend::SrcOver | Blend::Add)
        }
        Some(Command::BlitAffine { blend, .. }) => matches!(blend, Blend::SrcOver | Blend::Add),
        _ => false,
    }
}

fn pass_is_unsafe_prerender(list: &DisplayList, pass: &RenderPass) -> bool {
    if pass.op_count != 1 {
        return false;
    }

    matches!(
        list.commands.get(pass.first_op as usize),
        Some(
            Command::FillPath {
                blend: Blend::Replace,
                ..
            } | Command::StrokePath {
                blend: Blend::Replace,
                ..
            } | Command::BlitAffine {
                blend: Blend::Replace,
                ..
            }
        )
    )
}

fn pass_is_path_fallback(list: &DisplayList, pass: &RenderPass) -> bool {
    if pass.op_count != 1 {
        return false;
    }

    matches!(
        list.commands.get(pass.first_op as usize),
        Some(Command::FillPath { .. } | Command::StrokePath { .. })
    )
}

fn pass_path_point_bytes(list: &DisplayList, pass: &RenderPass) -> usize {
    if pass.op_count != 1 {
        return 0;
    }

    match list.commands.get(pass.first_op as usize) {
        Some(Command::FillPath { points, .. } | Command::StrokePath { points, .. }) => {
            points.len() * core::mem::size_of::<Point>()
        }
        _ => 0,
    }
}

fn align_up(value: usize, align: usize) -> usize {
    if align <= 1 {
        return value;
    }

    let rem = value % align;
    if rem == 0 {
        value
    } else {
        value + align - rem
    }
}

fn translated_fallback_command(list: &DisplayList, pass: &RenderPass) -> Option<Command> {
    let bounds = pass.bounds.normalize();
    let mut command = list.commands.get(pass.first_op as usize)?.clone();

    match &mut command {
        Command::GradientRect { rect, blend, .. } => {
            rect.x -= bounds.x;
            rect.y -= bounds.y;
            *blend = Blend::Replace;
            Some(command)
        }
        Command::MaskBlend {
            dst_rect, blend, ..
        } => {
            dst_rect.x -= bounds.x;
            dst_rect.y -= bounds.y;
            *blend = Blend::Replace;
            Some(command)
        }
        Command::BlitAffine {
            dst_bounds,
            dst_to_src,
            blend,
            ..
        } => {
            dst_bounds.x -= bounds.x;
            dst_bounds.y -= bounds.y;
            dst_to_src.m02 = (dst_to_src.m02 as i64
                + dst_to_src.m00 as i64 * bounds.x as i64
                + dst_to_src.m01 as i64 * bounds.y as i64) as i32;
            dst_to_src.m12 = (dst_to_src.m12 as i64
                + dst_to_src.m10 as i64 * bounds.x as i64
                + dst_to_src.m11 as i64 * bounds.y as i64) as i32;
            *blend = Blend::Replace;
            Some(command)
        }
        Command::FillPath { points, .. } => {
            for point in points {
                point.x -= bounds.x;
                point.y -= bounds.y;
            }
            Some(command)
        }
        Command::StrokePath { points, .. } => {
            for point in points {
                point.x -= bounds.x;
                point.y -= bounds.y;
            }
            Some(command)
        }
        _ => None,
    }
}

impl Backend for SoftBackend {
    fn name(&self) -> &'static str {
        "fgfx-backends-soft-rust"
    }

    fn planned_backend(&self) -> PlannedBackend {
        PlannedBackend::Soft
    }

    fn caps(&self) -> Caps {
        Caps::soft_reference()
    }

    fn estimate(&self, list: &DisplayList, target: &Surface, plan: &FramePlan) -> CostEstimate {
        CostEstimate::soft_reference(list, target, plan)
    }

    fn render(&self, list: &DisplayList, target: &mut Surface) -> FgfxResult<Diagnostics> {
        if list
            .commands
            .iter()
            .any(|command| matches!(command, Command::BeginLayer { .. } | Command::EndLayer))
        {
            return Err(FgfxError::no_mem("layer workspace required"));
        }

        if !target.is_valid() {
            return Err(FgfxError::invalid("invalid target surface"));
        }

        let mut barrier_plan = BarrierPlan::new(4);
        target.prepare(SurfaceState::CPU_WRITE, &mut barrier_plan);

        let mut diag = Diagnostics::default();
        let mut render_state = SoftState::new(target);
        let mut state_stack = Vec::new();
        for command in &list.commands {
            if is_state_command(command) {
                render_state.apply(command, target, &mut state_stack)?;
                continue;
            }
            diag.op_count += 1;
            diag.soft_ops += 1;
            match command {
                Command::PushState
                | Command::PopState
                | Command::ClipRect { .. }
                | Command::SetTransform { .. }
                | Command::ConcatTransform { .. }
                | Command::ResetTransform
                | Command::SetOpacity { .. }
                | Command::BeginLayer { .. }
                | Command::EndLayer => {}
                Command::Clear { color } => {
                    for y in 0..target.height as i32 {
                        for x in 0..target.width as i32 {
                            write_pixel_raw(target, x, y, *color);
                        }
                    }
                    if let Some(depth) = &mut target.depth {
                        depth.fill(1.0);
                    }
                    if let Some(stencil) = &mut target.stencil {
                        stencil.fill(0);
                    }
                    diag.pixels_touched += target.width as u64 * target.height as u64;
                }
                Command::FillRect { rect, color, blend } => {
                    fill_rect_state(target, &render_state, *rect, *color, *blend, &mut diag)
                }
                Command::StrokeRect {
                    rect,
                    thickness,
                    color,
                    blend,
                } => {
                    let t = (*thickness).max(1);
                    fill_rect_state(
                        target,
                        &render_state,
                        Rect {
                            x: rect.x,
                            y: rect.y,
                            w: rect.w,
                            h: t,
                        },
                        *color,
                        *blend,
                        &mut diag,
                    );
                    fill_rect_state(
                        target,
                        &render_state,
                        Rect {
                            x: rect.x,
                            y: rect.y + rect.h - t,
                            w: rect.w,
                            h: t,
                        },
                        *color,
                        *blend,
                        &mut diag,
                    );
                    fill_rect_state(
                        target,
                        &render_state,
                        Rect {
                            x: rect.x,
                            y: rect.y,
                            w: t,
                            h: rect.h,
                        },
                        *color,
                        *blend,
                        &mut diag,
                    );
                    fill_rect_state(
                        target,
                        &render_state,
                        Rect {
                            x: rect.x + rect.w - t,
                            y: rect.y,
                            w: t,
                            h: rect.h,
                        },
                        *color,
                        *blend,
                        &mut diag,
                    );
                }
                Command::StrokeRectStyled {
                    rect,
                    style,
                    color,
                    blend,
                } => stroke_rect_styled_state(
                    target,
                    &render_state,
                    *rect,
                    *style,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::FillRoundedRect {
                    rect,
                    radius,
                    color,
                    blend,
                } => rounded_rect_state(
                    target,
                    &render_state,
                    *rect,
                    *radius,
                    0,
                    false,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::FillRoundedRectRadii {
                    rect,
                    radii,
                    color,
                    blend,
                } => rounded_rect_radii_state(
                    target,
                    &render_state,
                    *rect,
                    *radii,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::StrokeRoundedRect {
                    rect,
                    radius,
                    thickness,
                    color,
                    blend,
                } => rounded_rect_state(
                    target,
                    &render_state,
                    *rect,
                    *radius,
                    *thickness,
                    true,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::StrokeRoundedRectRadii {
                    rect,
                    radii,
                    style,
                    color,
                    blend,
                } => stroke_rounded_rect_radii_styled_state(
                    target,
                    &render_state,
                    *rect,
                    *radii,
                    *style,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::FillEllipse { rect, color, blend } => ellipse_state(
                    target,
                    &render_state,
                    *rect,
                    0,
                    false,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::StrokeEllipse {
                    rect,
                    thickness,
                    color,
                    blend,
                } => ellipse_state(
                    target,
                    &render_state,
                    *rect,
                    *thickness,
                    true,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::StrokeEllipseStyled {
                    rect,
                    style,
                    color,
                    blend,
                } => stroke_ellipse_styled_state(
                    target,
                    &render_state,
                    *rect,
                    *style,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::Line {
                    x0,
                    y0,
                    x1,
                    y1,
                    color,
                    blend,
                } => line_state(
                    target,
                    &render_state,
                    *x0,
                    *y0,
                    *x1,
                    *y1,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::LineStyled {
                    x0,
                    y0,
                    x1,
                    y1,
                    style,
                    color,
                    blend,
                } => line_styled_state(
                    target,
                    &render_state,
                    Point::new(*x0, *y0),
                    Point::new(*x1, *y1),
                    *style,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::GradientRect {
                    rect,
                    c0,
                    c1,
                    vertical,
                    blend,
                } => {
                    if !render_state.invertible {
                        continue;
                    }
                    let clipped = clip_rect_state(
                        render_state.state.transform.rect_bounds(*rect),
                        target,
                        &render_state,
                    );
                    for y in clipped.y..clipped.y + clipped.h {
                        for x in clipped.x..clipped.x + clipped.w {
                            let lx = fixed_center_x(render_state.inverse, x, y);
                            let ly = fixed_center_y(render_state.inverse, x, y);
                            if !center_inside_rect(lx, ly, *rect) {
                                continue;
                            }
                            let px = fixed_center_to_pixel(lx);
                            let py = fixed_center_to_pixel(ly);
                            let num = if *vertical { py - rect.y } else { px - rect.x };
                            let den = if *vertical { rect.h - 1 } else { rect.w - 1 };
                            write_pixel_state(
                                target,
                                &render_state,
                                x,
                                y,
                                lerp_color(*c0, *c1, num, den),
                                *blend,
                                AlphaMode::Straight,
                            );
                        }
                    }
                    diag.pixels_touched += clipped.w as u64 * clipped.h as u64;
                }
                Command::Blit {
                    src,
                    src_rect,
                    dst_rect,
                    filter,
                    blend,
                    alpha_mode,
                } => {
                    if !render_state.invertible {
                        continue;
                    }
                    let dst = clip_rect_state(
                        render_state.state.transform.rect_bounds(*dst_rect),
                        target,
                        &render_state,
                    );
                    let sx_scale = src_rect.w as f32 / dst_rect.w as f32;
                    let sy_scale = src_rect.h as f32 / dst_rect.h as f32;
                    for y in dst.y..dst.y + dst.h {
                        for x in dst.x..dst.x + dst.w {
                            let lx = fixed_center_x(render_state.inverse, x, y);
                            let ly = fixed_center_y(render_state.inverse, x, y);
                            if !center_inside_rect(lx, ly, *dst_rect) {
                                continue;
                            }
                            let sx = src_rect.x as f32
                                + ((lx - ((dst_rect.x as i64) << 16)) as f32 / 65536.0) * sx_scale
                                - 0.5;
                            let sy = src_rect.y as f32
                                + ((ly - ((dst_rect.y as i64) << 16)) as f32 / 65536.0) * sy_scale
                                - 0.5;
                            let color = sample(src, sx, sy, *filter);
                            write_pixel_state(
                                target,
                                &render_state,
                                x,
                                y,
                                color,
                                *blend,
                                *alpha_mode,
                            );
                        }
                    }
                    diag.pixels_touched += dst.w as u64 * dst.h as u64;
                }
                Command::BlitAffine {
                    src,
                    src_rect,
                    dst_bounds,
                    dst_to_src,
                    filter,
                    blend,
                    alpha_mode,
                } => {
                    if !render_state.invertible {
                        continue;
                    }
                    let dst = clip_rect_state(
                        render_state.state.transform.rect_bounds(*dst_bounds),
                        target,
                        &render_state,
                    );
                    for y in dst.y..dst.y + dst.h {
                        for x in dst.x..dst.x + dst.w {
                            let local_x = fixed_center_x(render_state.inverse, x, y);
                            let local_y = fixed_center_y(render_state.inverse, x, y);
                            if !center_inside_rect(local_x, local_y, *dst_bounds) {
                                continue;
                            }
                            let sx_center = ((dst_to_src.m00 as i64 * local_x) >> 16)
                                + ((dst_to_src.m01 as i64 * local_y) >> 16)
                                + dst_to_src.m02 as i64;
                            let sy_center = ((dst_to_src.m10 as i64 * local_x) >> 16)
                                + ((dst_to_src.m11 as i64 * local_y) >> 16)
                                + dst_to_src.m12 as i64;
                            if !center_inside_rect(sx_center, sy_center, *src_rect) {
                                continue;
                            }

                            let sx = (sx_center - 0x8000) as f32 / 65536.0;
                            let sy = (sy_center - 0x8000) as f32 / 65536.0;
                            let color = sample(src, sx, sy, *filter);
                            write_pixel_state(
                                target,
                                &render_state,
                                x,
                                y,
                                color,
                                *blend,
                                *alpha_mode,
                            );
                        }
                    }
                    diag.pixels_touched += dst.w as u64 * dst.h as u64;
                }
                Command::MaskBlend {
                    mask,
                    mask_rect,
                    dst_rect,
                    color,
                    blend,
                } => {
                    if !render_state.invertible {
                        continue;
                    }
                    let dst = clip_rect_state(
                        render_state.state.transform.rect_bounds(*dst_rect),
                        target,
                        &render_state,
                    );
                    let sx_scale = mask_rect.w as f32 / dst_rect.w as f32;
                    let sy_scale = mask_rect.h as f32 / dst_rect.h as f32;
                    for y in dst.y..dst.y + dst.h {
                        for x in dst.x..dst.x + dst.w {
                            let lx = fixed_center_x(render_state.inverse, x, y);
                            let ly = fixed_center_y(render_state.inverse, x, y);
                            if !center_inside_rect(lx, ly, *dst_rect) {
                                continue;
                            }
                            let px = fixed_center_to_pixel(lx);
                            let py = fixed_center_to_pixel(ly);
                            let sx = mask_rect.x as f32 + (px - dst_rect.x) as f32 * sx_scale;
                            let sy = mask_rect.y as f32 + (py - dst_rect.y) as f32 * sy_scale;
                            let mask = sample_nearest(mask, sx, sy);
                            let mut color = *color;
                            color.a = ((color.a as u16 * mask.a as u16 + 127) / 255) as u8;
                            write_pixel_state(
                                target,
                                &render_state,
                                x,
                                y,
                                color,
                                *blend,
                                AlphaMode::Straight,
                            );
                        }
                    }
                    diag.pixels_touched += dst.w as u64 * dst.h as u64;
                }
                Command::FillPath {
                    points,
                    color,
                    blend,
                } => {
                    if !render_state.invertible {
                        continue;
                    }
                    let transformed: Vec<Point> = points
                        .iter()
                        .map(|point| {
                            let x = (point.x as i64) << 16;
                            let y = (point.y as i64) << 16;
                            Point {
                                x: ((((render_state.state.transform.m00 as i64 * x) >> 16)
                                    + ((render_state.state.transform.m01 as i64 * y) >> 16)
                                    + render_state.state.transform.m02 as i64
                                    + 0x8000)
                                    >> 16) as i32,
                                y: ((((render_state.state.transform.m10 as i64 * x) >> 16)
                                    + ((render_state.state.transform.m11 as i64 * y) >> 16)
                                    + render_state.state.transform.m12 as i64
                                    + 0x8000)
                                    >> 16) as i32,
                            }
                        })
                        .collect();
                    fill_path(
                        target,
                        Some(&render_state),
                        &transformed,
                        *color,
                        *blend,
                        &mut diag,
                    )
                }
                Command::StrokePath {
                    points,
                    closed,
                    color,
                    blend,
                } => {
                    if !render_state.invertible {
                        continue;
                    }
                    for pair in points.windows(2) {
                        line_state(
                            target,
                            &render_state,
                            pair[0].x,
                            pair[0].y,
                            pair[1].x,
                            pair[1].y,
                            *color,
                            *blend,
                            &mut diag,
                        );
                    }
                    if *closed && points.len() > 1 {
                        let first = points[0];
                        let last = points[points.len() - 1];
                        line_state(
                            target,
                            &render_state,
                            last.x,
                            last.y,
                            first.x,
                            first.y,
                            *color,
                            *blend,
                            &mut diag,
                        );
                    }
                }
                Command::StrokePathStyled {
                    points,
                    closed,
                    style,
                    color,
                    blend,
                } => stroke_path_styled_state(
                    target,
                    &render_state,
                    points,
                    *closed,
                    *style,
                    *color,
                    *blend,
                    &mut diag,
                ),
                Command::DrawVertices {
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
                } => {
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
                                let Some(v) = transform_vertex(command, &vertices[idx], target)
                                else {
                                    continue;
                                };
                                if state.depth_clip && !(0.0..=1.0).contains(&v.z01) {
                                    continue;
                                }
                                let x = v.x.round() as i32;
                                let y = v.y.round() as i32;
                                let clip = effective_3d_clip(target, &render_state, state);
                                if point_in_rect(x, y, clip) {
                                    write_fragment_3d(
                                        target, x, y, v.z, v.z01, v.color, state, &mut diag,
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
                                        && (!(0.0..=1.0).contains(&va.z01)
                                            || !(0.0..=1.0).contains(&vb.z01))
                                    {
                                        i += 2;
                                        continue;
                                    }
                                    line_3d_fragment(
                                        target,
                                        effective_3d_clip(target, &render_state, state),
                                        va.x.round() as i32,
                                        va.y.round() as i32,
                                        va.z,
                                        va.z01,
                                        vb.x.round() as i32,
                                        vb.y.round() as i32,
                                        vb.z,
                                        vb.z01,
                                        va.color,
                                        state,
                                        &mut diag,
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
                                        effective_3d_clip(target, &render_state, state),
                                        command,
                                        fetch_index(indices, i),
                                        fetch_index(indices, i + 1),
                                        fetch_index(indices, i + 2),
                                        &mut diag,
                                    );
                                } else {
                                    draw_triangle(
                                        target,
                                        effective_3d_clip(target, &render_state, state),
                                        command,
                                        fetch_index(indices, i + 1),
                                        fetch_index(indices, i),
                                        fetch_index(indices, i + 2),
                                        &mut diag,
                                    );
                                }
                            }
                        }
                        Primitive::Triangles => {
                            let mut i = 0;
                            while i + 2 < count {
                                draw_triangle(
                                    target,
                                    effective_3d_clip(target, &render_state, state),
                                    command,
                                    fetch_index(indices, i),
                                    fetch_index(indices, i + 1),
                                    fetch_index(indices, i + 2),
                                    &mut diag,
                                );
                                i += 3;
                            }
                        }
                    }
                }
                Command::DrawMesh {
                    mesh,
                    texture,
                    mvp,
                    state,
                } => {
                    let command = mesh.as_draw_vertices(texture.clone(), *mvp, state.clone());
                    render_draw_vertices_command(target, &render_state, &command, &mut diag);
                }
                Command::DrawVerticesMaterial { .. } => {
                    render_draw_vertices_command(target, &render_state, command, &mut diag);
                }
                Command::DrawVertexArray { .. }
                | Command::DrawVertexArrayMaterial { .. }
                | Command::DrawVertexArrayTransform { .. }
                | Command::DrawVertexArrayMaterialTransform { .. } => {
                    render_draw_vertices_command(target, &render_state, command, &mut diag);
                }
                Command::DrawMeshTransform {
                    mesh,
                    texture,
                    transform,
                    state,
                } => {
                    let command = Command::DrawVerticesTransform {
                        primitive: mesh.primitive,
                        vertices: mesh.vertex_buffer.vertices.clone(),
                        indices: mesh
                            .index_buffer
                            .as_ref()
                            .map(|indices| indices.to_u32_vec())
                            .unwrap_or_default(),
                        texture: texture.clone(),
                        transform: transform.clone(),
                        state: state.clone(),
                    };
                    render_draw_vertices_command(target, &render_state, &command, &mut diag);
                }
                Command::DrawVerticesMaterialTransform { .. } => {
                    render_draw_vertices_command(target, &render_state, command, &mut diag);
                }
                Command::DrawMeshMaterial {
                    mesh,
                    material,
                    mvp,
                    state,
                } => {
                    let command =
                        mesh.as_draw_vertices_material(material.clone(), *mvp, state.clone());
                    render_draw_vertices_command(target, &render_state, &command, &mut diag);
                }
                Command::DrawMeshMaterialTransform {
                    mesh,
                    material,
                    transform,
                    state,
                } => {
                    let command = Command::DrawVerticesMaterialTransform {
                        primitive: mesh.primitive,
                        vertices: mesh.vertex_buffer.vertices.clone(),
                        indices: mesh
                            .index_buffer
                            .as_ref()
                            .map(|indices| indices.to_u32_vec())
                            .unwrap_or_default(),
                        material: material.clone(),
                        transform: transform.clone(),
                        state: state.clone(),
                    };
                    render_draw_vertices_command(target, &render_state, &command, &mut diag);
                }
            }
        }

        target.commit(SurfaceState::CPU_WRITE);
        Ok(diag)
    }
}

impl SoftBackend {
    fn render_chunk_with_state(
        &self,
        commands: &mut Vec<Command>,
        state: SoftState,
        target: &mut Surface,
    ) -> FgfxResult<Diagnostics> {
        if commands.is_empty() {
            return Ok(Diagnostics::default());
        }

        let mut chunk_commands = layer_state_prefix(&state, target.bounds());
        chunk_commands.extend(core::mem::take(commands));
        self.render(
            &DisplayList {
                commands: chunk_commands,
            },
            target,
        )
    }

    pub fn render_with_workspace(
        &self,
        list: &DisplayList,
        target: &mut Surface,
        workspace: &mut LayerWorkspace,
    ) -> FgfxResult<Diagnostics> {
        if !list
            .commands
            .iter()
            .any(|command| matches!(command, Command::BeginLayer { .. } | Command::EndLayer))
        {
            return self.render(list, target);
        }

        if !target.is_valid() {
            return Err(FgfxError::invalid("invalid target surface"));
        }

        let mut diag = Diagnostics::default();
        let mut pending: Vec<Command> = Vec::new();
        let mut pending_state: Option<SoftState> = None;
        let mut current_state = SoftState::new(target);
        let mut current_stack = Vec::new();
        let mut index = 0usize;

        while index < list.commands.len() {
            match &list.commands[index] {
                Command::BeginLayer { opacity, blend, .. } => {
                    if let Some(state) = pending_state.take() {
                        let chunk_diag =
                            self.render_chunk_with_state(&mut pending, state, target)?;
                        diag.op_count += chunk_diag.op_count;
                        diag.soft_ops += chunk_diag.soft_ops;
                        diag.unsupported_ops += chunk_diag.unsupported_ops;
                        diag.pixels_touched += chunk_diag.pixels_touched;
                    }
                    let layer_state = current_state;
                    pending.clear();

                    let end = find_matching_layer_end(&list.commands, index)?;
                    let bounds =
                        layer_bounds_for_command_state(&list.commands[index], target, &layer_state);
                    if !bounds.is_empty() {
                        let bytes =
                            bounds.w as usize * bounds.h as usize * target.format.bytes_per_pixel();
                        let mark = workspace.reserve(bytes)?;
                        let mut layer =
                            Surface::new(bounds.w as u32, bounds.h as u32, target.format);
                        let mut inner_commands = Vec::new();
                        inner_commands.extend(layer_state_prefix(&layer_state, bounds));
                        for inner in &list.commands[index + 1..end] {
                            inner_commands.push(inner.clone());
                        }
                        let inner = DisplayList {
                            commands: inner_commands,
                        };
                        let inner_diag =
                            self.render_with_workspace(&inner, &mut layer, workspace)?;
                        diag.op_count += inner_diag.op_count;
                        diag.soft_ops += inner_diag.soft_ops;
                        diag.unsupported_ops += inner_diag.unsupported_ops;
                        diag.pixels_touched += inner_diag.pixels_touched;
                        composite_layer(target, &layer, bounds, *opacity, *blend);
                        workspace.rewind(mark);
                    }
                    index = end + 1;
                }
                Command::EndLayer => return Err(FgfxError::invalid("layer stack underflow")),
                command => {
                    if is_state_command(command) {
                        if let Some(state) = pending_state.take() {
                            let chunk_diag =
                                self.render_chunk_with_state(&mut pending, state, target)?;
                            diag.op_count += chunk_diag.op_count;
                            diag.soft_ops += chunk_diag.soft_ops;
                            diag.unsupported_ops += chunk_diag.unsupported_ops;
                            diag.pixels_touched += chunk_diag.pixels_touched;
                        }
                        current_state.apply(command, target, &mut current_stack)?;
                    } else {
                        if pending_state.is_none() {
                            pending_state = Some(current_state);
                        }
                        pending.push(command.clone());
                    }
                    index += 1;
                }
            }
        }

        if let Some(state) = pending_state {
            let chunk_diag = self.render_chunk_with_state(&mut pending, state, target)?;
            diag.op_count += chunk_diag.op_count;
            diag.soft_ops += chunk_diag.soft_ops;
            diag.unsupported_ops += chunk_diag.unsupported_ops;
            diag.pixels_touched += chunk_diag.pixels_touched;
        }

        target.commit(SurfaceState::CPU_WRITE);
        Ok(diag)
    }

    pub fn render_frame_graph(&self, graph: &mut FrameGraph<'_>) -> FgfxResult<FrameGraphStats> {
        graph.stats = FrameGraphStats::default();
        if graph.passes.is_empty() {
            graph.stats.validation_failure_count += 1;
            return Err(FgfxError::invalid("frame graph has no passes"));
        }
        graph.stats.pass_count = graph.passes.len() as u32;

        for index in 0..graph.passes.len() {
            if let Some(mut prepare) = graph.passes[index].prepare.take() {
                if let Err(err) = prepare(&mut graph.passes[index]) {
                    graph.passes[index].prepare = Some(prepare);
                    graph.stats.validation_failure_count += 1;
                    return Err(err);
                }
                graph.passes[index].prepare = Some(prepare);
            }

            if let Err(err) = graph.validate_pass(index) {
                graph.stats.validation_failure_count += 1;
                return Err(err);
            }
            let (_, hazard_stats) = graph.analyze_hazards_range(index, 1).map_err(|err| {
                graph.stats.validation_failure_count += 1;
                err
            })?;
            add_hazard_stats(&mut graph.stats, &hazard_stats);

            let list = graph.passes[index].list.clone();
            let mut layer_workspace = graph.passes[index].layer_workspace.take();
            let render_result = {
                let target = graph.passes[index].target.surface_mut();
                if let Some(workspace) = layer_workspace.as_deref_mut() {
                    self.render_with_workspace(&list, target, workspace)
                } else {
                    self.render(&list, target)
                }
            };
            graph.passes[index].layer_workspace = layer_workspace;
            render_result?;

            graph.stats.rendered_pass_count += 1;
            if graph.passes[index]
                .target
                .surface_ref()
                .has_resource_identity()
            {
                graph.stats.generation_sync_count += 1;
            }

            if let Some(mut complete) = graph.passes[index].complete.take() {
                if let Err(err) = complete(&mut graph.passes[index]) {
                    graph.passes[index].complete = Some(complete);
                    return Err(err);
                }
                graph.passes[index].complete = Some(complete);
            }
        }

        Ok(graph.stats.clone())
    }

    pub fn render_frame_graph_with_workspace(
        &self,
        graph: &mut FrameGraph<'_>,
    ) -> FgfxResult<FrameGraphStats> {
        self.render_frame_graph(graph)
    }

    pub fn render_frame_graph_planned<B: Backend + ?Sized>(
        &self,
        graph: &mut FrameGraph<'_>,
        planning_backend: &B,
        policy: TilePolicy,
        limits: FramePlanLimits,
    ) -> FgfxResult<FrameGraphPlan> {
        graph.stats = FrameGraphStats::default();
        if graph.passes.is_empty() {
            graph.stats.validation_failure_count += 1;
            return Err(FgfxError::invalid("frame graph has no passes"));
        }

        graph.stats.pass_count = graph.passes.len() as u32;
        let mut graph_plan = FrameGraphPlan {
            passes: Vec::with_capacity(graph.passes.len()),
            hazards: FrameGraphHazardReport::default(),
            graph_barriers: FrameGraphBarrierPlan::default(),
            stats: FrameGraphPlanStats {
                pass_count: graph.passes.len() as u32,
                ..FrameGraphPlanStats::default()
            },
        };

        for index in 0..graph.passes.len() {
            if let Some(mut prepare) = graph.passes[index].prepare.take() {
                if let Err(err) = prepare(&mut graph.passes[index]) {
                    graph.passes[index].prepare = Some(prepare);
                    graph.stats.validation_failure_count += 1;
                    graph_plan.stats.validation_failure_count += 1;
                    return Err(err);
                }
                graph.passes[index].prepare = Some(prepare);
            }

            if let Err(err) = graph.validate_pass(index) {
                graph.stats.validation_failure_count += 1;
                graph_plan.stats.validation_failure_count += 1;
                return Err(err);
            }

            let (_, hazard_stats) = graph.analyze_hazards_range(index, 1).map_err(|err| {
                graph.stats.validation_failure_count += 1;
                graph_plan.stats.validation_failure_count += 1;
                err
            })?;
            add_hazard_stats(&mut graph.stats, &hazard_stats);
            add_plan_hazard_stats(&mut graph_plan.stats, &hazard_stats);

            let pass_plan = {
                let pass = &graph.passes[index];
                pass.list.plan_for_backend(
                    pass.target.surface_ref(),
                    planning_backend,
                    policy,
                    limits,
                )
            };
            graph_plan.stats.planned_pass_count += 1;
            add_pass_plan_stats(&mut graph_plan.stats, &pass_plan);
            graph_plan
                .passes
                .push(FrameGraphPassPlan { plan: pass_plan });

            let list = graph.passes[index].list.clone();
            let mut layer_workspace = graph.passes[index].layer_workspace.take();
            let render_result = {
                let target = graph.passes[index].target.surface_mut();
                if let Some(workspace) = layer_workspace.as_deref_mut() {
                    self.render_with_workspace(&list, target, workspace)
                } else {
                    self.render(&list, target)
                }
            };
            graph.passes[index].layer_workspace = layer_workspace;
            render_result?;

            graph.stats.rendered_pass_count += 1;
            graph_plan.stats.rendered_pass_count += 1;
            if graph.passes[index]
                .target
                .surface_ref()
                .has_resource_identity()
            {
                graph.stats.generation_sync_count += 1;
                graph_plan.stats.generation_sync_count += 1;
            }

            if let Some(mut complete) = graph.passes[index].complete.take() {
                if let Err(err) = complete(&mut graph.passes[index]) {
                    graph.passes[index].complete = Some(complete);
                    return Err(err);
                }
                graph.passes[index].complete = Some(complete);
            }
        }

        graph_plan.hazards = graph.analyze_hazards_prepared().map_err(|err| {
            graph_plan.stats.validation_failure_count += 1;
            err
        })?;
        graph_plan.graph_barriers = graph.build_barriers_from_hazards(
            &graph_plan.passes,
            &graph_plan.hazards,
            graph_plan.hazards.accesses.len(),
            graph_plan
                .hazards
                .accesses
                .len()
                .saturating_mul(4)
                .saturating_add(graph.passes.len().saturating_mul(2)),
        )?;
        add_graph_barrier_stats(&mut graph.stats, &graph_plan.graph_barriers);
        add_plan_graph_barrier_stats(&mut graph_plan.stats, &graph_plan.graph_barriers);

        Ok(graph_plan)
    }

    fn render_range(
        &self,
        list: &DisplayList,
        first: u32,
        count: u32,
        target: &mut Surface,
    ) -> FgfxResult<Diagnostics> {
        let first = first as usize;
        let count = count as usize;
        let end = first
            .checked_add(count)
            .ok_or_else(|| FgfxError::invalid("invalid command range"))?;
        if first > list.commands.len() || end > list.commands.len() {
            return Err(FgfxError::invalid("invalid command range"));
        }

        let mut commands: Vec<Command> = list.commands[..first]
            .iter()
            .filter(|command| is_state_command(command))
            .cloned()
            .collect();
        commands.extend_from_slice(&list.commands[first..end]);
        let sublist = DisplayList { commands };
        self.render(&sublist, target)
    }

    fn execute_independent_fallback(
        &self,
        list: &DisplayList,
        target: &mut Surface,
        plan: &FramePlan,
        pass_index: usize,
        pass: &RenderPass,
        scratch_limit: usize,
        stats: &mut ExecutorStats,
        mut cache: Option<&mut FallbackCache>,
    ) -> FgfxResult<()> {
        let Some(surface) = plan
            .fallback_surfaces
            .iter()
            .find(|surface| surface.producer_pass_index == pass_index as u32)
        else {
            stats.fallback_downgrades += 1;
            stats.ordered_direct_passes += 1;
            self.render_range(list, pass.first_op, pass.op_count, target)?;
            return Ok(());
        };

        let Some(composite) = plan
            .synthetic_composites
            .iter()
            .find(|composite| composite.source_surface_id == surface.id)
        else {
            stats.fallback_downgrades += 1;
            stats.ordered_direct_passes += 1;
            self.render_range(list, pass.first_op, pass.op_count, target)?;
            return Ok(());
        };

        if FallbackCache::cacheable_surface(surface) {
            if let Some(cache) = cache.as_deref_mut() {
                if let Some(temp) = cache.lookup(surface) {
                    let composite_list = DisplayList {
                        commands: vec![Command::Blit {
                            src: temp,
                            src_rect: Rect::new(
                                0,
                                0,
                                surface.bounds.normalize().w,
                                surface.bounds.normalize().h,
                            ),
                            dst_rect: composite.target_bounds,
                            filter: Filter::Nearest,
                            blend: composite.blend,
                            alpha_mode: AlphaMode::Straight,
                        }],
                    };
                    self.render(&composite_list, target)?;
                    stats.cache_hits += 1;
                    stats.cache_bytes_used = cache.bytes_used();
                    stats.independent_fallback_passes += 1;
                    return Ok(());
                }

                stats.cache_misses += 1;
            }
        }

        if !pass_can_prerender(list, pass) {
            stats.fallback_downgrades += 1;
            if pass_is_unsafe_prerender(list, pass) {
                stats.downgraded_unsafe_fallbacks += 1;
            }
            stats.ordered_direct_passes += 1;
            self.render_range(list, pass.first_op, pass.op_count, target)?;
            return Ok(());
        }

        let point_bytes = pass_path_point_bytes(list, pass);
        let scratch_needed = align_up(
            surface.estimated_bytes as usize,
            core::mem::size_of::<Point>(),
        ) + point_bytes;
        if scratch_needed > scratch_limit {
            stats.fallback_downgrades += 1;
            stats.scratch_downgrades += 1;
            stats.ordered_direct_passes += 1;
            self.render_range(list, pass.first_op, pass.op_count, target)?;
            return Ok(());
        }

        let Some(translated) = translated_fallback_command(list, pass) else {
            stats.fallback_downgrades += 1;
            stats.ordered_direct_passes += 1;
            self.render_range(list, pass.first_op, pass.op_count, target)?;
            return Ok(());
        };

        let bounds = surface.bounds.normalize();
        if bounds.is_empty() {
            return Err(FgfxError::invalid("invalid fallback bounds"));
        }

        let mut temp = Surface {
            width: bounds.w as u32,
            height: bounds.h as u32,
            stride: surface.stride,
            format: surface.format,
            pixels: vec![0; surface.estimated_bytes as usize],
            depth: None,
            stencil: None,
            state: SurfaceState::empty(),
            resource_id: 0,
            generation: 0,
            resource_slot: None,
        };
        let temp_list = DisplayList {
            commands: vec![translated],
        };
        self.render(&temp_list, &mut temp)?;
        if pass_is_path_fallback(list, pass) && composite.blend == Blend::SrcOver {
            unpremultiply_surface(&mut temp);
        }

        if FallbackCache::cacheable_surface(surface) {
            if let Some(cache) = cache.as_deref_mut() {
                match cache.store(surface, &temp.pixels) {
                    CacheStoreResult::Stored => stats.cache_stores += 1,
                    CacheStoreResult::StoredWithEviction => {
                        stats.cache_stores += 1;
                        stats.cache_evictions += 1;
                    }
                    CacheStoreResult::PolicyBypass => stats.cache_policy_bypasses += 1,
                    CacheStoreResult::PolicyReject => {
                        stats.cache_policy_rejects += 1;
                        stats.cache_store_failures += 1;
                    }
                    CacheStoreResult::PolicyPinnedSkip => {
                        stats.cache_policy_pinned_skips += 1;
                        stats.cache_store_failures += 1;
                    }
                    CacheStoreResult::PolicyBudgetFailure => {
                        stats.cache_policy_budget_failures += 1;
                        stats.cache_store_failures += 1;
                    }
                    CacheStoreResult::Failed => stats.cache_store_failures += 1,
                }
                stats.cache_bytes_used = cache.bytes_used();
            }
        }

        let composite_list = DisplayList {
            commands: vec![Command::Blit {
                src: temp,
                src_rect: Rect::new(0, 0, bounds.w, bounds.h),
                dst_rect: composite.target_bounds,
                filter: Filter::Nearest,
                blend: composite.blend,
                alpha_mode: AlphaMode::Straight,
            }],
        };
        self.render(&composite_list, target)?;

        stats.independent_fallback_passes += 1;
        stats.temporary_bytes_used += surface.estimated_bytes;
        stats.high_watermark = stats.high_watermark.max(scratch_needed);
        if pass_is_path_fallback(list, pass) {
            stats.executed_path_fallbacks += 1;
        }
        Ok(())
    }

    pub fn render_planned(
        &self,
        list: &DisplayList,
        target: &mut Surface,
        plan: &FramePlan,
        scratch_limit: usize,
    ) -> Result<ExecutorStats, PlannedRenderError> {
        self.render_planned_inner(list, target, plan, scratch_limit, None, None)
    }

    pub fn render_planned_with_cache(
        &self,
        list: &DisplayList,
        target: &mut Surface,
        plan: &FramePlan,
        scratch_limit: usize,
        cache: &mut FallbackCache,
    ) -> Result<ExecutorStats, PlannedRenderError> {
        self.render_planned_inner(list, target, plan, scratch_limit, Some(cache), None)
    }

    pub fn render_planned_with_workspace(
        &self,
        list: &DisplayList,
        target: &mut Surface,
        plan: &FramePlan,
        scratch_limit: usize,
        layer_workspace: &mut LayerWorkspace,
    ) -> Result<ExecutorStats, PlannedRenderError> {
        self.render_planned_inner(
            list,
            target,
            plan,
            scratch_limit,
            None,
            Some(layer_workspace),
        )
    }

    fn render_planned_inner(
        &self,
        list: &DisplayList,
        target: &mut Surface,
        plan: &FramePlan,
        scratch_limit: usize,
        mut cache: Option<&mut FallbackCache>,
        layer_workspace: Option<&mut LayerWorkspace>,
    ) -> Result<ExecutorStats, PlannedRenderError> {
        if !target.is_valid() {
            return Err(PlannedRenderError {
                error: FgfxError::invalid("invalid target surface"),
                stats: ExecutorStats::default(),
            });
        }

        let mut stats = ExecutorStats::default();
        if let Some(cache) = cache.as_deref_mut() {
            cache.begin_frame();
            stats.cache_bytes_used = cache.bytes_used();
        }

        if list
            .commands
            .iter()
            .any(|command| matches!(command, Command::BeginLayer { .. } | Command::EndLayer))
        {
            let mut stats = stats;
            stats.layer_passes = plan.stats.layer_pass_count;
            stats.layer_fallback_passes = plan.stats.layer_fallback_count;
            stats.ordered_direct_passes += plan.stats.layer_fallback_count;
            let Some(layer_workspace) = layer_workspace else {
                return Err(PlannedRenderError {
                    error: FgfxError::no_mem("layer workspace required"),
                    stats,
                });
            };
            self.render_with_workspace(list, target, layer_workspace)
                .map_err(|error| PlannedRenderError {
                    error,
                    stats: stats.clone(),
                })?;
            return Ok(stats);
        }

        let mut barrier_plan = BarrierPlan::new(4);
        target.prepare(SurfaceState::CPU_WRITE, &mut barrier_plan);

        for (pass_index, pass) in plan.passes.iter().enumerate() {
            match pass.kind {
                RenderPassKind::Native => {
                    stats.native_soft_emulated_passes += 1;
                    self.render_range(list, pass.first_op, pass.op_count, target)
                        .map_err(|error| PlannedRenderError {
                            error,
                            stats: stats.clone(),
                        })?;
                }
                RenderPassKind::Software => {
                    if pass.fallback == FallbackKind::IndependentPrerender {
                        self.execute_independent_fallback(
                            list,
                            target,
                            plan,
                            pass_index,
                            pass,
                            scratch_limit,
                            &mut stats,
                            cache.as_deref_mut(),
                        )
                        .map_err(|error| PlannedRenderError {
                            error,
                            stats: stats.clone(),
                        })?;
                    } else {
                        stats.ordered_direct_passes += 1;
                        self.render_range(list, pass.first_op, pass.op_count, target)
                            .map_err(|error| PlannedRenderError {
                                error,
                                stats: stats.clone(),
                            })?;
                    }
                }
                RenderPassKind::Unsupported => {
                    stats.unsupported_passes += 1;
                    return Err(PlannedRenderError {
                        error: FgfxError::unsupported("unsupported render pass"),
                        stats,
                    });
                }
            }
        }

        target.commit(SurfaceState::CPU_WRITE);
        Ok(stats)
    }
}
