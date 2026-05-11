use super::*;

pub(super) fn fill_rect_state(
    target: &mut Surface,
    state: &SoftState,
    rect: Rect,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    if !state.invertible {
        return;
    }
    let dst = clip_rect_state(state.state.transform.rect_bounds(rect), target, state);
    for y in dst.y..dst.y + dst.h {
        for x in dst.x..dst.x + dst.w {
            let lx = fixed_center_x(state.inverse, x, y);
            let ly = fixed_center_y(state.inverse, x, y);
            if center_inside_rect(lx, ly, rect) {
                write_pixel_state(target, state, x, y, color, blend, AlphaMode::Straight);
            }
        }
    }
    diag.pixels_touched += dst.w.max(0) as u64 * dst.h.max(0) as u64;
}

pub(super) fn clamp_shape_radius(rect: Rect, radius: i32) -> i32 {
    let rect = rect.normalize();
    radius.max(0).min(rect.w.min(rect.h) / 2)
}

pub(super) fn center_inside_rounded_rect(x: i64, y: i64, rect: Rect, radius: i32) -> bool {
    let rect = rect.normalize();
    if rect.is_empty() || !center_inside_rect(x, y, rect) {
        return false;
    }

    let radius = clamp_shape_radius(rect, radius);
    if radius <= 0 {
        return true;
    }

    let left_inner = ((rect.x + radius) as i64) << 16;
    let right_inner = ((rect.x + rect.w - radius) as i64) << 16;
    let top_inner = ((rect.y + radius) as i64) << 16;
    let bottom_inner = ((rect.y + rect.h - radius) as i64) << 16;
    if (x >= left_inner && x < right_inner) || (y >= top_inner && y < bottom_inner) {
        return true;
    }

    let cx = if x < left_inner {
        left_inner
    } else {
        right_inner
    };
    let cy = if y < top_inner {
        top_inner
    } else {
        bottom_inner
    };
    let dx = x - cx;
    let dy = y - cy;
    let r = (radius as i64) << 16;
    dx * dx + dy * dy <= r * r
}

pub(super) fn center_inside_ellipse(x: i64, y: i64, rect: Rect) -> bool {
    let rect = rect.normalize();
    if rect.is_empty() || !center_inside_rect(x, y, rect) {
        return false;
    }

    let rx = rect.w as f64 * 0.5;
    let ry = rect.h as f64 * 0.5;
    if rx <= 0.0 || ry <= 0.0 {
        return false;
    }

    let px = x as f64 / 65_536.0;
    let py = y as f64 / 65_536.0;
    let dx = (px - (rect.x as f64 + rx)) / rx;
    let dy = (py - (rect.y as f64 + ry)) / ry;
    dx * dx + dy * dy <= 1.0
}

pub(super) fn inset_rect(rect: Rect, inset: i32) -> Rect {
    Rect::new(
        rect.x + inset,
        rect.y + inset,
        rect.w - inset * 2,
        rect.h - inset * 2,
    )
    .normalize()
}

pub(super) fn rounded_rect_state(
    target: &mut Surface,
    state: &SoftState,
    rect: Rect,
    radius: i32,
    thickness: i32,
    stroke: bool,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    if !state.invertible {
        return;
    }

    let rect = rect.normalize();
    if rect.is_empty() {
        return;
    }

    let radius = clamp_shape_radius(rect, radius);
    let thickness = thickness.max(1);
    let inner = inset_rect(rect, thickness);
    let inner_radius = (radius - thickness).max(0);
    let dst = clip_rect_state(state.state.transform.rect_bounds(rect), target, state);
    for y in dst.y..dst.y + dst.h {
        for x in dst.x..dst.x + dst.w {
            let lx = fixed_center_x(state.inverse, x, y);
            let ly = fixed_center_y(state.inverse, x, y);
            let mut inside = center_inside_rounded_rect(lx, ly, rect, radius);
            if stroke && inside && !inner.is_empty() {
                inside = !center_inside_rounded_rect(lx, ly, inner, inner_radius);
            }

            if inside {
                write_pixel_state(target, state, x, y, color, blend, AlphaMode::Straight);
            }
        }
    }
    diag.pixels_touched += dst.w.max(0) as u64 * dst.h.max(0) as u64;
}

pub(super) fn ellipse_state(
    target: &mut Surface,
    state: &SoftState,
    rect: Rect,
    thickness: i32,
    stroke: bool,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    if !state.invertible {
        return;
    }

    let rect = rect.normalize();
    if rect.is_empty() {
        return;
    }

    let inner = inset_rect(rect, thickness.max(1));
    let dst = clip_rect_state(state.state.transform.rect_bounds(rect), target, state);
    for y in dst.y..dst.y + dst.h {
        for x in dst.x..dst.x + dst.w {
            let lx = fixed_center_x(state.inverse, x, y);
            let ly = fixed_center_y(state.inverse, x, y);
            let mut inside = center_inside_ellipse(lx, ly, rect);
            if stroke && inside && !inner.is_empty() {
                inside = !center_inside_ellipse(lx, ly, inner);
            }

            if inside {
                write_pixel_state(target, state, x, y, color, blend, AlphaMode::Straight);
            }
        }
    }
    diag.pixels_touched += dst.w.max(0) as u64 * dst.h.max(0) as u64;
}

pub(super) fn clamp_corner_radii(rect: Rect, radii: CornerRadii) -> CornerRadii {
    radii.normalized(rect.normalize())
}

pub(super) fn center_inside_rounded_rect_radii(
    x: i64,
    y: i64,
    rect: Rect,
    radii: CornerRadii,
) -> bool {
    let rect = rect.normalize();
    if rect.is_empty() || !center_inside_rect(x, y, rect) {
        return false;
    }

    let radii = clamp_corner_radii(rect, radii);
    let px = fixed_center_to_pixel(x);
    let py = fixed_center_to_pixel(y);
    let (radius, cx, cy) = if px < rect.x + radii.top_left && py < rect.y + radii.top_left {
        (
            radii.top_left,
            ((rect.x + radii.top_left) as i64) << 16,
            ((rect.y + radii.top_left) as i64) << 16,
        )
    } else if px >= rect.x + rect.w - radii.top_right && py < rect.y + radii.top_right {
        (
            radii.top_right,
            ((rect.x + rect.w - radii.top_right) as i64) << 16,
            ((rect.y + radii.top_right) as i64) << 16,
        )
    } else if px >= rect.x + rect.w - radii.bottom_right
        && py >= rect.y + rect.h - radii.bottom_right
    {
        (
            radii.bottom_right,
            ((rect.x + rect.w - radii.bottom_right) as i64) << 16,
            ((rect.y + rect.h - radii.bottom_right) as i64) << 16,
        )
    } else if px < rect.x + radii.bottom_left && py >= rect.y + rect.h - radii.bottom_left {
        (
            radii.bottom_left,
            ((rect.x + radii.bottom_left) as i64) << 16,
            ((rect.y + rect.h - radii.bottom_left) as i64) << 16,
        )
    } else {
        return true;
    };

    if radius <= 0 {
        return true;
    }

    let dx = x - cx;
    let dy = y - cy;
    let r = (radius as i64) << 16;
    dx * dx + dy * dy <= r * r
}

pub(super) fn rounded_rect_radii_state(
    target: &mut Surface,
    state: &SoftState,
    rect: Rect,
    radii: CornerRadii,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    if !state.invertible {
        return;
    }

    let rect = rect.normalize();
    if rect.is_empty() {
        return;
    }

    let radii = clamp_corner_radii(rect, radii);
    let dst = clip_rect_state(state.state.transform.rect_bounds(rect), target, state);
    for y in dst.y..dst.y + dst.h {
        for x in dst.x..dst.x + dst.w {
            let lx = fixed_center_x(state.inverse, x, y);
            let ly = fixed_center_y(state.inverse, x, y);
            if center_inside_rounded_rect_radii(lx, ly, rect, radii) {
                write_pixel_state(target, state, x, y, color, blend, AlphaMode::Straight);
            }
        }
    }
    diag.pixels_touched += dst.w.max(0) as u64 * dst.h.max(0) as u64;
}

pub(super) fn stroke_pattern_length(style: StrokeStyle) -> f32 {
    style
        .dash
        .iter()
        .take(style.dash_count)
        .map(|length| *length as f32)
        .sum()
}

pub(super) fn stroke_dash_on(style: StrokeStyle, distance: f32) -> bool {
    if style.dash_count == 0 {
        return true;
    }

    let total = stroke_pattern_length(style);
    if total <= 0.0 {
        return true;
    }

    let mut d = (distance + style.dash_phase as f32) % total;
    if d < 0.0 {
        d += total;
    }

    for (index, length) in style.dash.iter().take(style.dash_count).enumerate() {
        if d < *length as f32 {
            return (index & 1) == 0;
        }
        d -= *length as f32;
    }

    false
}

pub(super) fn stroke_segment_length(a: Point, b: Point) -> f32 {
    let dx = (b.x - a.x) as f32;
    let dy = (b.y - a.y) as f32;
    (dx * dx + dy * dy).sqrt()
}

pub(super) fn stroke_segment_covers(
    px: f32,
    py: f32,
    p0: Point,
    p1: Point,
    style: StrokeStyle,
    cumulative: f32,
) -> bool {
    let vx = (p1.x - p0.x) as f32;
    let vy = (p1.y - p0.y) as f32;
    let len = (vx * vx + vy * vy).sqrt();
    if len <= 0.0 {
        return false;
    }

    let half = style.thickness as f32 * 0.5;
    let mut t = ((px - p0.x as f32) * vx + (py - p0.y as f32) * vy) / len;
    let (nx, ny) = match style.cap {
        StrokeCap::Square => {
            if t < -half || t > len + half {
                return false;
            }
            let clamped = t.clamp(0.0, len);
            (
                p0.x as f32 + clamped * vx / len,
                p0.y as f32 + clamped * vy / len,
            )
        }
        StrokeCap::Round => {
            let clamped = t.clamp(0.0, len);
            (
                p0.x as f32 + clamped * vx / len,
                p0.y as f32 + clamped * vy / len,
            )
        }
        StrokeCap::Butt => {
            if t < 0.0 || t > len {
                return false;
            }
            (p0.x as f32 + t * vx / len, p0.y as f32 + t * vy / len)
        }
    };

    let dx = px - nx;
    let dy = py - ny;
    if (dx * dx + dy * dy).sqrt() > half {
        return false;
    }

    t = t.clamp(0.0, len);
    stroke_dash_on(style, cumulative + t)
}

pub(super) fn transform_point_state(state: Option<&SoftState>, point: Point) -> Point {
    let Some(state) = state else {
        return point;
    };
    let x = (point.x as i64) << 16;
    let y = (point.y as i64) << 16;
    Point {
        x: ((((state.state.transform.m00 as i64 * x) >> 16)
            + ((state.state.transform.m01 as i64 * y) >> 16)
            + state.state.transform.m02 as i64
            + 0x8000)
            >> 16) as i32,
        y: ((((state.state.transform.m10 as i64 * x) >> 16)
            + ((state.state.transform.m11 as i64 * y) >> 16)
            + state.state.transform.m12 as i64
            + 0x8000)
            >> 16) as i32,
    }
}

pub(super) fn stroke_polyline_state(
    target: &mut Surface,
    state: &SoftState,
    points: &[Point],
    closed: bool,
    style: StrokeStyle,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    if points.len() < 2 || style.thickness <= 0 {
        return;
    }

    let segment_count = if closed {
        points.len()
    } else {
        points.len() - 1
    };
    if segment_count == 0 || segment_count > 127 {
        return;
    }

    let mut cumulative = vec![0.0f32; segment_count];
    let mut total = 0.0f32;
    for i in 0..segment_count {
        cumulative[i] = total;
        total += stroke_segment_length(points[i], points[(i + 1) % points.len()]);
    }

    let mut min_x = points[0].x;
    let mut max_x = points[0].x;
    let mut min_y = points[0].y;
    let mut max_y = points[0].y;
    for point in &points[1..] {
        min_x = min_x.min(point.x);
        max_x = max_x.max(point.x);
        min_y = min_y.min(point.y);
        max_y = max_y.max(point.y);
    }

    let mut inflate = (style.thickness + 3) / 2;
    if style.cap == StrokeCap::Square {
        inflate += (style.thickness + 1) / 2;
    }

    let bounds = clip_rect_state(
        Rect::new(
            min_x - inflate,
            min_y - inflate,
            max_x - min_x + 1 + inflate * 2,
            max_y - min_y + 1 + inflate * 2,
        ),
        target,
        state,
    );

    for y in bounds.y..bounds.y + bounds.h {
        for x in bounds.x..bounds.x + bounds.w {
            let px = x as f32 + 0.5;
            let py = y as f32 + 0.5;
            let mut hit = false;
            for i in 0..segment_count {
                if stroke_segment_covers(
                    px,
                    py,
                    points[i],
                    points[(i + 1) % points.len()],
                    style,
                    cumulative[i],
                ) {
                    hit = true;
                    break;
                }
            }

            if !hit && closed && style.join != StrokeJoin::Bevel {
                let half = style.thickness as f32 * 0.5;
                for (i, point) in points.iter().enumerate() {
                    let dx = px - point.x as f32;
                    let dy = py - point.y as f32;
                    if (dx * dx + dy * dy).sqrt() <= half
                        && stroke_dash_on(style, cumulative[i % segment_count])
                    {
                        hit = true;
                        break;
                    }
                }
            }

            if hit {
                write_pixel_state(target, state, x, y, color, blend, AlphaMode::Straight);
            }
        }
    }

    diag.pixels_touched += bounds.w.max(0) as u64 * bounds.h.max(0) as u64;
}

pub(super) fn styled_points(points: &[Point], state: &SoftState) -> Option<Vec<Point>> {
    if !state.invertible || points.len() > 128 {
        return None;
    }
    Some(
        points
            .iter()
            .map(|point| transform_point_state(Some(state), *point))
            .collect(),
    )
}

pub(super) fn line_styled_state(
    target: &mut Surface,
    state: &SoftState,
    p0: Point,
    p1: Point,
    style: StrokeStyle,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    let Some(points) = styled_points(&[p0, p1], state) else {
        return;
    };
    stroke_polyline_state(target, state, &points, false, style, color, blend, diag);
}

pub(super) fn stroke_path_styled_state(
    target: &mut Surface,
    state: &SoftState,
    points: &[Point],
    closed: bool,
    style: StrokeStyle,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    let Some(points) = styled_points(points, state) else {
        return;
    };
    stroke_polyline_state(target, state, &points, closed, style, color, blend, diag);
}

pub(super) fn stroke_rect_styled_state(
    target: &mut Surface,
    state: &SoftState,
    rect: Rect,
    style: StrokeStyle,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    let rect = rect.normalize();
    if rect.is_empty() {
        return;
    }
    let points = [
        Point::new(rect.x, rect.y),
        Point::new(rect.x + rect.w, rect.y),
        Point::new(rect.x + rect.w, rect.y + rect.h),
        Point::new(rect.x, rect.y + rect.h),
    ];
    stroke_path_styled_state(target, state, &points, true, style, color, blend, diag);
}

pub(super) fn append_point_unique(points: &mut Vec<Point>, point: Point) {
    if points.last().copied() != Some(point) {
        points.push(point);
    }
}

pub(super) fn append_arc(
    points: &mut Vec<Point>,
    cx: f32,
    cy: f32,
    radius: f32,
    start: f32,
    end: f32,
    steps: i32,
) {
    if radius <= 0.0 {
        return;
    }
    for i in 0..=steps {
        let t = start + (end - start) * (i as f32 / steps as f32);
        append_point_unique(
            points,
            Point::new(
                (cx + t.cos() * radius).round() as i32,
                (cy + t.sin() * radius).round() as i32,
            ),
        );
    }
}

pub(super) fn rounded_rect_radii_points(rect: Rect, radii: CornerRadii) -> Vec<Point> {
    let pi = core::f32::consts::PI;
    let rect = rect.normalize();
    let radii = clamp_corner_radii(rect, radii);
    let mut points = Vec::with_capacity(64);
    append_point_unique(&mut points, Point::new(rect.x + radii.top_left, rect.y));
    append_point_unique(
        &mut points,
        Point::new(rect.x + rect.w - radii.top_right, rect.y),
    );
    append_arc(
        &mut points,
        (rect.x + rect.w - radii.top_right) as f32,
        (rect.y + radii.top_right) as f32,
        radii.top_right as f32,
        -pi * 0.5,
        0.0,
        5,
    );
    append_point_unique(
        &mut points,
        Point::new(rect.x + rect.w, rect.y + rect.h - radii.bottom_right),
    );
    append_arc(
        &mut points,
        (rect.x + rect.w - radii.bottom_right) as f32,
        (rect.y + rect.h - radii.bottom_right) as f32,
        radii.bottom_right as f32,
        0.0,
        pi * 0.5,
        5,
    );
    append_point_unique(
        &mut points,
        Point::new(rect.x + radii.bottom_left, rect.y + rect.h),
    );
    append_arc(
        &mut points,
        (rect.x + radii.bottom_left) as f32,
        (rect.y + rect.h - radii.bottom_left) as f32,
        radii.bottom_left as f32,
        pi * 0.5,
        pi,
        5,
    );
    append_point_unique(&mut points, Point::new(rect.x, rect.y + radii.top_left));
    append_arc(
        &mut points,
        (rect.x + radii.top_left) as f32,
        (rect.y + radii.top_left) as f32,
        radii.top_left as f32,
        pi,
        pi * 1.5,
        5,
    );
    points
}

pub(super) fn stroke_rounded_rect_radii_styled_state(
    target: &mut Surface,
    state: &SoftState,
    rect: Rect,
    radii: CornerRadii,
    style: StrokeStyle,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    let rect = rect.normalize();
    if rect.is_empty() {
        return;
    }
    let points = rounded_rect_radii_points(rect, radii);
    stroke_path_styled_state(target, state, &points, true, style, color, blend, diag);
}

pub(super) fn stroke_ellipse_styled_state(
    target: &mut Surface,
    state: &SoftState,
    rect: Rect,
    style: StrokeStyle,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    let rect = rect.normalize();
    if rect.is_empty() {
        return;
    }
    let pi = core::f32::consts::PI;
    let cx = rect.x as f32 + rect.w as f32 * 0.5;
    let cy = rect.y as f32 + rect.h as f32 * 0.5;
    let rx = rect.w as f32 * 0.5;
    let ry = rect.h as f32 * 0.5;
    let mut points = Vec::with_capacity(64);
    for i in 0..40 {
        let t = i as f32 / 40.0 * 2.0 * pi;
        append_point_unique(
            &mut points,
            Point::new(
                (cx + t.cos() * rx).round() as i32,
                (cy + t.sin() * ry).round() as i32,
            ),
        );
    }
    stroke_path_styled_state(target, state, &points, true, style, color, blend, diag);
}

pub(super) fn line_3d(
    target: &mut Surface,
    clip: Rect,
    mut x0: i32,
    mut y0: i32,
    x1: i32,
    y1: i32,
    color: Color,
    blend: Blend,
    mask: ColorWriteMask,
    diag: &mut Diagnostics,
) {
    let dx = (x1 - x0).abs();
    let sx = if x0 < x1 { 1 } else { -1 };
    let dy = -(y1 - y0).abs();
    let sy = if y0 < y1 { 1 } else { -1 };
    let mut err = dx + dy;

    loop {
        if point_in_rect(x0, y0, clip) {
            write_pixel_masked(target, x0, y0, color, blend, mask);
            diag.pixels_touched += 1;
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
    }
}

pub(super) fn line_state(
    target: &mut Surface,
    state: &SoftState,
    x0: i32,
    y0: i32,
    x1: i32,
    y1: i32,
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    let transform_point = |x: i32, y: i32| -> (i32, i32) {
        let fx = (x as i64) << 16;
        let fy = (y as i64) << 16;
        (
            ((((state.state.transform.m00 as i64 * fx) >> 16)
                + ((state.state.transform.m01 as i64 * fy) >> 16)
                + state.state.transform.m02 as i64
                + 0x8000)
                >> 16) as i32,
            ((((state.state.transform.m10 as i64 * fx) >> 16)
                + ((state.state.transform.m11 as i64 * fy) >> 16)
                + state.state.transform.m12 as i64
                + 0x8000)
                >> 16) as i32,
        )
    };
    let (x0, y0) = transform_point(x0, y0);
    let (x1, y1) = transform_point(x1, y1);
    let mut x0 = x0;
    let mut y0 = y0;
    let dx = (x1 - x0).abs();
    let sx = if x0 < x1 { 1 } else { -1 };
    let dy = -(y1 - y0).abs();
    let sy = if y0 < y1 { 1 } else { -1 };
    let mut err = dx + dy;
    loop {
        if point_in_rect(x0, y0, state.state.clip) {
            write_pixel_state(target, state, x0, y0, color, blend, AlphaMode::Straight);
            diag.pixels_touched += 1;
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
    }
}

pub(super) fn lerp_color(a: Color, b: Color, num: i32, den: i32) -> Color {
    if den <= 0 {
        return a;
    }
    Color::rgba(
        clamp_u8((a.r as i32 * (den - num) + b.r as i32 * num) / den),
        clamp_u8((a.g as i32 * (den - num) + b.g as i32 * num) / den),
        clamp_u8((a.b as i32 * (den - num) + b.b as i32 * num) / den),
        clamp_u8((a.a as i32 * (den - num) + b.a as i32 * num) / den),
    )
}

pub(super) fn sample_nearest(surface: &Surface, u: f32, v: f32) -> Color {
    let x = (u + 0.5).floor() as i32;
    let y = (v + 0.5).floor() as i32;
    read_pixel(
        surface,
        x.clamp(0, surface.width as i32 - 1),
        y.clamp(0, surface.height as i32 - 1),
    )
}

pub(super) fn sample_bilinear(surface: &Surface, u: f32, v: f32) -> Color {
    let x0 = u.floor();
    let y0 = v.floor();
    let fx = u - x0;
    let fy = v - y0;
    let c00 = sample_nearest(surface, x0, y0);
    let c10 = sample_nearest(surface, x0 + 1.0, y0);
    let c01 = sample_nearest(surface, x0, y0 + 1.0);
    let c11 = sample_nearest(surface, x0 + 1.0, y0 + 1.0);
    let mix = |a: u8, b: u8, c: u8, d: u8| {
        ((1.0 - fy) * ((1.0 - fx) * a as f32 + fx * b as f32)
            + fy * ((1.0 - fx) * c as f32 + fx * d as f32))
            .clamp(0.0, 255.0) as u8
    };
    Color::rgba(
        mix(c00.r, c10.r, c01.r, c11.r),
        mix(c00.g, c10.g, c01.g, c11.g),
        mix(c00.b, c10.b, c01.b, c11.b),
        mix(c00.a, c10.a, c01.a, c11.a),
    )
}

pub(super) fn sample(surface: &Surface, u: f32, v: f32, filter: Filter) -> Color {
    match filter {
        Filter::Nearest => sample_nearest(surface, u, v),
        Filter::Bilinear => sample_bilinear(surface, u, v),
    }
}

pub(super) fn wrap_coord(coord: i32, size: i32, wrap: TextureWrap) -> i32 {
    if size <= 0 {
        return 0;
    }
    match wrap {
        TextureWrap::Repeat => coord.rem_euclid(size),
        TextureWrap::Clamp => coord.clamp(0, size - 1),
    }
}

pub(super) fn sample_nearest_sampler(
    surface: &Surface,
    u: f32,
    v: f32,
    wrap_u: TextureWrap,
    wrap_v: TextureWrap,
) -> Color {
    let x = wrap_coord((u + 0.5).floor() as i32, surface.width as i32, wrap_u);
    let y = wrap_coord((v + 0.5).floor() as i32, surface.height as i32, wrap_v);
    read_pixel(surface, x, y)
}

pub(super) fn sample_bilinear_sampler(
    surface: &Surface,
    u: f32,
    v: f32,
    wrap_u: TextureWrap,
    wrap_v: TextureWrap,
) -> Color {
    let x0 = u.floor();
    let y0 = v.floor();
    let fx = u - x0;
    let fy = v - y0;
    let c00 = sample_nearest_sampler(surface, x0, y0, wrap_u, wrap_v);
    let c10 = sample_nearest_sampler(surface, x0 + 1.0, y0, wrap_u, wrap_v);
    let c01 = sample_nearest_sampler(surface, x0, y0 + 1.0, wrap_u, wrap_v);
    let c11 = sample_nearest_sampler(surface, x0 + 1.0, y0 + 1.0, wrap_u, wrap_v);
    let mix = |a: u8, b: u8, c: u8, d: u8| {
        ((1.0 - fy) * ((1.0 - fx) * a as f32 + fx * b as f32)
            + fy * ((1.0 - fx) * c as f32 + fx * d as f32))
            .clamp(0.0, 255.0) as u8
    };
    Color::rgba(
        mix(c00.r, c10.r, c01.r, c11.r),
        mix(c00.g, c10.g, c01.g, c11.g),
        mix(c00.b, c10.b, c01.b, c11.b),
        mix(c00.a, c10.a, c01.a, c11.a),
    )
}

pub(super) fn center_inside_rect(sx_center: i64, sy_center: i64, rect: Rect) -> bool {
    let min_x = (rect.x as i64) << 16;
    let min_y = (rect.y as i64) << 16;
    let max_x = ((rect.x + rect.w) as i64) << 16;
    let max_y = ((rect.y + rect.h) as i64) << 16;

    sx_center >= min_x && sx_center < max_x && sy_center >= min_y && sy_center < max_y
}

pub(super) fn point_in_path(points: &[Point], x: i32, y: i32) -> bool {
    let mut inside = false;
    let px = x as f32 + 0.5;
    let py = y as f32 + 0.5;
    let mut j = points.len() - 1;

    for i in 0..points.len() {
        let yi = points[i].y as f32;
        let yj = points[j].y as f32;
        let xi = points[i].x as f32;
        let xj = points[j].x as f32;
        if (yi > py) != (yj > py) && px < (xj - xi) * (py - yi) / (yj - yi) + xi {
            inside = !inside;
        }
        j = i;
    }

    inside
}

pub(super) fn fill_path(
    target: &mut Surface,
    state: Option<&SoftState>,
    points: &[Point],
    color: Color,
    blend: Blend,
    diag: &mut Diagnostics,
) {
    if points.len() < 3 {
        return;
    }

    let min_x = points.iter().map(|p| p.x).min().unwrap();
    let max_x = points.iter().map(|p| p.x).max().unwrap();
    let min_y = points.iter().map(|p| p.y).min().unwrap();
    let max_y = points.iter().map(|p| p.y).max().unwrap();
    let mut bounds = clip_rect(
        Rect {
            x: min_x,
            y: min_y,
            w: max_x - min_x + 1,
            h: max_y - min_y + 1,
        },
        target,
    );
    if let Some(state) = state {
        bounds = bounds.intersection(state.state.clip);
    }

    for y in bounds.y..bounds.y + bounds.h {
        for x in bounds.x..bounds.x + bounds.w {
            if point_in_path(points, x, y) {
                if let Some(state) = state {
                    write_pixel_state(target, state, x, y, color, blend, AlphaMode::Straight);
                } else {
                    write_pixel(target, x, y, color, blend, AlphaMode::Straight);
                }
                diag.pixels_touched += 1;
            }
        }
    }
}
