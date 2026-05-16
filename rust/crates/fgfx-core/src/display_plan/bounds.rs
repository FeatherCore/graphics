use super::*;

// Pure geometry and dirty-bounds analysis for display planning.

pub(super) fn points_bounds(points: &[Point]) -> Rect {
    let Some(first) = points.first() else {
        return Rect::default();
    };
    let mut min_x = first.x;
    let mut min_y = first.y;
    let mut max_x = first.x;
    let mut max_y = first.y;
    for point in &points[1..] {
        min_x = min_x.min(point.x);
        min_y = min_y.min(point.y);
        max_x = max_x.max(point.x);
        max_y = max_y.max(point.y);
    }
    Rect::new(min_x, min_y, max_x - min_x + 1, max_y - min_y + 1)
}

pub(super) fn line_bounds(x0: i32, y0: i32, x1: i32, y1: i32) -> Rect {
    let x = x0.min(x1);
    let y = y0.min(y1);
    Rect::new(x, y, x0.max(x1) - x + 1, y0.max(y1) - y + 1)
}

pub(super) fn inflate_rect(rect: Rect, amount: i32) -> Rect {
    let rect = rect.normalize();
    if rect.is_empty() || amount <= 0 {
        return rect;
    }
    Rect::new(
        rect.x - amount,
        rect.y - amount,
        rect.w + amount * 2,
        rect.h + amount * 2,
    )
}

pub(super) fn stroke_style_inflate(style: StrokeStyle) -> i32 {
    let thickness = style.thickness.max(1);
    let mut inflate = (thickness + 1) / 2;
    if style.cap == StrokeCap::Square {
        inflate += (thickness + 1) / 2;
    }
    inflate
}

pub(super) fn command_dirty_bounds(command: &Command, target: &Surface) -> Rect {
    match command {
        Command::PushState
        | Command::PopState
        | Command::ClipRect { .. }
        | Command::SetTransform { .. }
        | Command::ConcatTransform { .. }
        | Command::ResetTransform
        | Command::SetOpacity { .. }
        | Command::BeginLayer { .. }
        | Command::EndLayer => Rect::default(),
        Command::Clear { .. }
        | Command::DrawVertices { .. }
        | Command::DrawMesh { .. }
        | Command::DrawVerticesMaterial { .. }
        | Command::DrawMeshMaterial { .. }
        | Command::DrawVerticesTransform { .. }
        | Command::DrawMeshTransform { .. }
        | Command::DrawVerticesMaterialTransform { .. }
        | Command::DrawMeshMaterialTransform { .. }
        | Command::DrawVertexArray { .. }
        | Command::DrawVertexArrayMaterial { .. }
        | Command::DrawVertexArrayTransform { .. }
        | Command::DrawVertexArrayMaterialTransform { .. } => target.bounds(),
        Command::FillRect { rect, .. }
        | Command::FillRoundedRect { rect, .. }
        | Command::FillRoundedRectRadii { rect, .. }
        | Command::FillEllipse { rect, .. }
        | Command::GradientRect { rect, .. } => *rect,
        Command::StrokeRect {
            rect, thickness, ..
        } => inflate_rect(*rect, (*thickness + 1) / 2),
        Command::StrokeRectStyled { rect, style, .. } => {
            inflate_rect(*rect, stroke_style_inflate(*style))
        }
        Command::StrokeRoundedRect {
            rect, thickness, ..
        } => inflate_rect(*rect, (*thickness + 1) / 2),
        Command::StrokeRoundedRectRadii { rect, style, .. } => {
            inflate_rect(*rect, stroke_style_inflate(*style))
        }
        Command::StrokeEllipse {
            rect, thickness, ..
        } => inflate_rect(*rect, (*thickness + 1) / 2),
        Command::StrokeEllipseStyled { rect, style, .. } => {
            inflate_rect(*rect, stroke_style_inflate(*style))
        }
        Command::Line { x0, y0, x1, y1, .. } => line_bounds(*x0, *y0, *x1, *y1),
        Command::LineStyled {
            x0,
            y0,
            x1,
            y1,
            style,
            ..
        } => inflate_rect(
            line_bounds(*x0, *y0, *x1, *y1),
            stroke_style_inflate(*style),
        ),
        Command::Blit { dst_rect, .. } | Command::MaskBlend { dst_rect, .. } => *dst_rect,
        Command::BlitAffine { dst_bounds, .. } => *dst_bounds,
        Command::FillPath { points, .. } | Command::StrokePath { points, .. } => {
            points_bounds(points)
        }
        Command::StrokePathStyled { points, style, .. } => {
            inflate_rect(points_bounds(points), stroke_style_inflate(*style))
        }
    }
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

    viewport.intersection(target.bounds())
}

pub(super) fn command_dirty_bounds_state(
    command: &Command,
    target: &Surface,
    state: &PlannerState,
) -> Rect {
    if command_is_state(command) {
        if let Command::BeginLayer { bounds, .. } = command {
            return state
                .state
                .transform
                .rect_bounds(*bounds)
                .intersection(state.state.clip)
                .intersection(target.bounds());
        }
        return Rect::default();
    }
    let mut bounds = command_dirty_bounds(command, target);
    match command {
        Command::Clear { .. } => return bounds.intersection(target.bounds()),
        Command::DrawVertices {
            state: render_state,
            ..
        }
        | Command::DrawMesh {
            state: render_state,
            ..
        }
        | Command::DrawVerticesMaterial {
            state: render_state,
            ..
        }
        | Command::DrawMeshMaterial {
            state: render_state,
            ..
        }
        | Command::DrawVerticesTransform {
            state: render_state,
            ..
        }
        | Command::DrawMeshTransform {
            state: render_state,
            ..
        }
        | Command::DrawVerticesMaterialTransform {
            state: render_state,
            ..
        }
        | Command::DrawMeshMaterialTransform {
            state: render_state,
            ..
        }
        | Command::DrawVertexArray {
            state: render_state,
            ..
        }
        | Command::DrawVertexArrayMaterial {
            state: render_state,
            ..
        }
        | Command::DrawVertexArrayTransform {
            state: render_state,
            ..
        }
        | Command::DrawVertexArrayMaterialTransform {
            state: render_state,
            ..
        } => {
            return bounds
                .intersection(effective_viewport(target, render_state))
                .intersection(state.state.clip)
        }
        _ if command_is_2d_draw(command) => {
            if !state.invertible {
                return Rect::default();
            }
            bounds = state.state.transform.rect_bounds(bounds);
        }
        _ => {}
    }
    bounds
        .intersection(state.state.clip)
        .intersection(target.bounds())
}
